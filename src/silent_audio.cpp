// Audio output that plays nothing but keeps the game's audio clock: every frame the game
// submits (256 samples at 48 kHz, 5.33 ms) is dropped after its playing time, then handed
// back. ReXGlue's NopAudioSystem refuses to create a driver, so the game's XAudio2 setup
// fails and it later calls through a null voice; this one succeeds.

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

#include <rex/audio/audio_driver.h>
#include <rex/audio/audio_system.h>
#include <rex/system/xtypes.h>
#include <rex/thread.h>

namespace aw360 {

namespace {

class SilentDriver : public rex::audio::AudioDriver {
 public:
  SilentDriver(rex::memory::Memory* memory, rex::thread::Semaphore* semaphore)
      : AudioDriver(memory), semaphore_(semaphore), worker_([this] { Run(); }) {}

  ~SilentDriver() override {
    running_ = false;
    worker_.join();
  }

  void SubmitFrame(uint32_t) override { pending_.fetch_add(1, std::memory_order_relaxed); }

 private:
  // One frame "played" per 256 / 48000 s, like a sound card draining its queue.
  void Run() {
    using clock = std::chrono::steady_clock;
    const auto period = std::chrono::nanoseconds(1'000'000'000ull * 256 / 48000);
    auto next = clock::now();
    while (running_) {
      next += period;
      std::this_thread::sleep_until(next);
      if (clock::now() - next > std::chrono::milliseconds(100)) next = clock::now();  // no burst
      uint32_t n = pending_.load(std::memory_order_relaxed);
      if (n && pending_.compare_exchange_strong(n, n - 1)) semaphore_->Release(1, nullptr);
    }
  }

  rex::thread::Semaphore* semaphore_;
  std::atomic<uint32_t> pending_{0};
  std::atomic<bool> running_{true};
  std::thread worker_;
};

class SilentAudioSystem : public rex::audio::AudioSystem {
 public:
  explicit SilentAudioSystem(rex::runtime::FunctionDispatcher* fd) : AudioSystem(fd) {}

 protected:
  rex::X_STATUS CreateDriver(size_t, rex::thread::Semaphore* semaphore,
                        rex::audio::AudioDriver** out_driver) override {
    *out_driver = new SilentDriver(memory(), semaphore);
    return rex::X_STATUS(0);  // X_STATUS_SUCCESS
  }
  void DestroyDriver(rex::audio::AudioDriver* driver) override { delete driver; }
};

}  // namespace

// The silent driver alone, for switch_audio.cpp when audren does not start.
rex::audio::AudioDriver* CreateSilentDriver(rex::memory::Memory* memory,
                                            rex::thread::Semaphore* semaphore) {
  return new SilentDriver(memory, semaphore);
}

std::unique_ptr<rex::system::IAudioSystem> CreateSilentAudio(rex::runtime::FunctionDispatcher* fd) {
  return std::make_unique<SilentAudioSystem>(fd);
}

}  // namespace aw360
