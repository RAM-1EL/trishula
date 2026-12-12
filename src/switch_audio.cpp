// Audio output on the Switch 2: the game's frames (256 samples, 6 channels, planar
// big-endian floats, 48 kHz) folded to stereo s16 and played through one audren voice, as
// Vajra does (vajra/switch/sdl3/src/sdl3_switch.c). A mixer thread keeps kBufs wave
// buffers of one frame each queued; each frame it takes back hands one slot back to the
// game (the semaphore), so the game is paced by the DSP like on the console. When the
// game has no frame ready, silence is queued and no slot is released.
// If audren does not start, the silent driver (silent_audio.cpp) takes over.

#include <switch.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <queue>
#include <vector>

#include <rex/audio/audio_driver.h>
#include <rex/audio/audio_system.h>
#include <rex/audio/conversion.h>
#include <rex/audio/downmix.h>
#include <rex/memory.h>
#include <rex/system/xtypes.h>
#include <rex/thread.h>

extern "C" void aw360_boot_mark(const char* what);
extern "C" bool aw360_diag;

namespace aw360 {

rex::audio::AudioDriver* CreateSilentDriver(rex::memory::Memory* memory,
                                            rex::thread::Semaphore* semaphore);

namespace {

constexpr int kRate = 48000;
constexpr int kChannels = 2;
constexpr int kFrameSamples = 256;               // per channel, one guest frame
constexpr int kGuestSamples = kFrameSamples * 6;  // floats per guest frame
constexpr int kBufs = 8;                          // 8 x 5.33 ms = 43 ms of output queued

std::atomic<bool> g_audren_open{false};

class AudrenDriver : public rex::audio::AudioDriver {
 public:
  AudrenDriver(rex::memory::Memory* memory, rex::thread::Semaphore* semaphore)
      : AudioDriver(memory), semaphore_(semaphore) {}

  ~AudrenDriver() override { Close(); }

  bool Open() {
    static const AudioRendererConfig cfg = {
        .output_rate = AudioRendererOutputRate_48kHz,
        .num_voices = 4,
        .num_effects = 0,
        .num_sinks = 1,
        .num_mix_objs = 1,
        .num_mix_buffers = 2,
    };
    static const u8 sink_channels[kChannels] = {0, 1};
    // One renderer per process: a second driver (the game makes one) stays silent.
    if (g_audren_open.exchange(true)) return false;
    Result rc = audrenInitialize(&cfg);
    if (R_FAILED(rc)) {
      Mark("audio: audrenInitialize 0x%x, silent", rc);
      g_audren_open = false;
      return false;
    }
    rc = audrvCreate(&drv_, &cfg, kChannels);
    if (R_FAILED(rc)) {
      Mark("audio: audrvCreate 0x%x, silent", rc);
      audrenExit();
      g_audren_open = false;
      return false;
    }
    const size_t buf_bytes = kFrameSamples * kChannels * sizeof(int16_t);
    pool_bytes_ = (buf_bytes * kBufs + AUDREN_MEMPOOL_ALIGNMENT - 1) &
                  ~size_t(AUDREN_MEMPOOL_ALIGNMENT - 1);
    pool_ = aligned_alloc(AUDREN_MEMPOOL_ALIGNMENT, pool_bytes_);
    if (!pool_) {
      audrvClose(&drv_);
      audrenExit();
      g_audren_open = false;
      return false;
    }
    memset(pool_, 0, pool_bytes_);
    armDCacheFlush(pool_, pool_bytes_);
    const int pool = audrvMemPoolAdd(&drv_, pool_, pool_bytes_);
    audrvMemPoolAttach(&drv_, pool);
    audrvDeviceSinkAdd(&drv_, AUDREN_DEFAULT_DEVICE_NAME, kChannels, sink_channels);
    audrvUpdate(&drv_);
    audrenStartAudioRenderer();
    audrvVoiceInit(&drv_, 0, kChannels, PcmFormat_Int16, kRate);
    audrvVoiceSetDestinationMix(&drv_, 0, AUDREN_FINAL_MIX_ID);
    audrvVoiceSetMixFactor(&drv_, 0, 1.0f, 0, 0);
    audrvVoiceSetMixFactor(&drv_, 0, 0.0f, 0, 1);
    audrvVoiceSetMixFactor(&drv_, 0, 0.0f, 1, 0);
    audrvVoiceSetMixFactor(&drv_, 0, 1.0f, 1, 1);
    audrvVoiceStart(&drv_, 0);
    for (int b = 0; b < kBufs; b++) {
      memset(&wave_[b], 0, sizeof wave_[b]);
      wave_[b].data_raw = pool_;
      wave_[b].size = pool_bytes_;
      wave_[b].start_sample_offset = b * kFrameSamples;
      wave_[b].end_sample_offset = (b + 1) * kFrameSamples;
    }
    running_ = true;
    // Priority 0x20, ahead of the game's threads (0x2C), so the DSP never starves, but on the
    // shared cores 2-5 (switch_platform.cpp's kCoresShared): cores 0 and 1 belong to the
    // game's two heavy threads, which a wake every 5 ms would preempt.
    rc = threadCreate(&thread_, &AudrenDriver::ThreadMain, this, nullptr, 0x10000, 0x20, 3);
    if (R_SUCCEEDED(rc)) svcSetThreadCoreMask(thread_.handle, 3, 0x3C);
    if (R_SUCCEEDED(rc)) rc = threadStart(&thread_);
    if (R_FAILED(rc)) {
      running_ = false;
      Mark("audio: mixer thread 0x%x, silent", rc);
      Close();
      return false;
    }
    Mark("audio: audren open, 48 kHz stereo, %d x %d-sample buffers", kBufs, kFrameSamples);
    return true;
  }

  void SubmitFrame(uint32_t frame_ptr) override {
    const float* in = memory_->TranslateVirtual<const float*>(frame_ptr);
    std::vector<float> frame;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (!unused_.empty()) {
        frame = std::move(unused_.back());
        unused_.pop_back();
      }
    }
    frame.resize(kGuestSamples);
    memcpy(frame.data(), in, kGuestSamples * sizeof(float));
    std::lock_guard<std::mutex> lock(mutex_);
    queued_.push(std::move(frame));
  }

 private:
  static void Mark(const char* fmt, ...) {
    char line[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    aw360_boot_mark(line);
  }

  static void ThreadMain(void* arg) { static_cast<AudrenDriver*>(arg)->Run(); }

  void Run() {
    float stereo[kFrameSamples * kChannels];
    uint64_t played = 0, silent = 0;
    uint64_t last_report = armTicksToNs(armGetSystemTick());
    while (running_) {
      for (int b = 0; b < kBufs; b++) {
        if (wave_[b].state != AudioDriverWaveBufState_Free &&
            wave_[b].state != AudioDriverWaveBufState_Done) {
          continue;
        }
        std::vector<float> frame;
        {
          std::lock_guard<std::mutex> lock(mutex_);
          if (!queued_.empty()) {
            frame = std::move(queued_.front());
            queued_.pop();
          }
        }
        int16_t* out = reinterpret_cast<int16_t*>(static_cast<uint8_t*>(pool_) +
                                                  size_t(b) * kFrameSamples * kChannels * 2);
        if (frame.empty()) {
          memset(out, 0, kFrameSamples * kChannels * sizeof(int16_t));
          ++silent;
        } else {
          rex::audio::conversion::sequential_6_BE_to_interleaved_2_LE(
              stereo, frame.data(), kFrameSamples, rex::audio::GetStereoFold(),
              rex::audio::GetOutputGain());
          for (int i = 0; i < kFrameSamples * kChannels; i++) {
            const float v = stereo[i] * 32767.0f;
            out[i] = int16_t(v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : int(v));
          }
          {
            std::lock_guard<std::mutex> lock(mutex_);
            unused_.push_back(std::move(frame));
          }
          semaphore_->Release(1, nullptr);
          ++played;
        }
        armDCacheFlush(out, kFrameSamples * kChannels * sizeof(int16_t));
        audrvVoiceAddWaveBuf(&drv_, 0, &wave_[b]);
      }
      audrvUpdate(&drv_);
      audrenWaitFrame();
      const uint64_t now = armTicksToNs(armGetSystemTick());
      if (aw360_diag && now - last_report >= 30'000'000'000ull) {
        Mark("audio: last 30 s %llu frames played, %llu silent (game late)",
             (unsigned long long)played, (unsigned long long)silent);
        played = silent = 0;
        last_report = now;
      }
    }
  }

  void Close() {
    if (running_) {
      running_ = false;
      threadWaitForExit(&thread_);
      threadClose(&thread_);
    }
    if (pool_) {
      audrvClose(&drv_);
      audrenExit();
      free(pool_);
      pool_ = nullptr;
      g_audren_open = false;
    }
  }

  rex::thread::Semaphore* semaphore_;
  ::AudioDriver drv_ = {};  // libnx/libounce audrv (not rex::audio::AudioDriver)
  AudioDriverWaveBuf wave_[kBufs] = {};
  void* pool_ = nullptr;
  size_t pool_bytes_ = 0;
  Thread thread_ = {};
  std::atomic<bool> running_{false};
  std::mutex mutex_;
  std::queue<std::vector<float>> queued_;
  std::vector<std::vector<float>> unused_;
};

class SwitchAudioSystem : public rex::audio::AudioSystem {
 public:
  explicit SwitchAudioSystem(rex::runtime::FunctionDispatcher* fd) : AudioSystem(fd) {}

 protected:
  rex::X_STATUS CreateDriver(size_t, rex::thread::Semaphore* semaphore,
                             rex::audio::AudioDriver** out_driver) override {
    auto driver = std::make_unique<AudrenDriver>(memory(), semaphore);
    if (driver->Open()) {
      *out_driver = driver.release();
    } else {
      *out_driver = CreateSilentDriver(memory(), semaphore);
    }
    return rex::X_STATUS(0);  // X_STATUS_SUCCESS
  }
  void DestroyDriver(rex::audio::AudioDriver* driver) override { delete driver; }
};

}  // namespace

std::unique_ptr<rex::system::IAudioSystem> CreateSwitchAudio(rex::runtime::FunctionDispatcher* fd) {
  return std::make_unique<SwitchAudioSystem>(fd);
}

}  // namespace aw360
