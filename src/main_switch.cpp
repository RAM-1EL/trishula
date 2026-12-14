// aw360 on the Switch 2 (kaiHEN): Asura's Wrath (Xbox 360) through ReXGlue, without a
// renderer yet. The game runs its logic against a GPU that draws nothing; the screen is
// a text console showing the game's frame rate (swaps per second) and the CPU time of its
// busiest threads. Same figures in sdmc:/aw360/cpu.txt.
//
// The user's own game files, extracted from their disc: sdmc:/aw360/game/default.xex ...
// Writes only under sdmc:/aw360/. Quit: hold ZL + ZR + Minus.

#include <switch.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

#include <condition_variable>

#include <spdlog/sinks/base_sink.h>

#include <rex/cvar.h>
#include <rex/kernel/init.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#ifdef AW360_RENDER
extern "C" void mantra_set_render_scale(double factor);
#endif
#include <rex/system/kernel_state.h>
#include <rex/system/xthread.h>

#include <rex/graphics/graphics_system.h>

#include "asurawrath_init.h"

namespace aw360 {
std::unique_ptr<rex::system::IGraphicsSystem> CreateNullGraphics();
std::unique_ptr<rex::system::IInputSystem> CreateSwitchInput(bool tool_mode);
void PublishPad(PadState* pad);
std::unique_ptr<rex::system::IAudioSystem> CreateSilentAudio(rex::runtime::FunctionDispatcher* fd);
bool PollFrameRate(rex::Runtime* runtime);  // switch_frame_rate.cpp (AW360_FPS)
std::unique_ptr<rex::system::IAudioSystem> CreateSwitchAudio(rex::runtime::FunctionDispatcher* fd);
uint64_t SwapCount();
#ifdef AW360_RENDER
std::unique_ptr<rex::system::IGraphicsSystem> CreateMantraGraphics();
uint64_t MantraSwapCount();
void SetupVulkanLoader();
rex::ui::WindowedAppContext* CreateAppContext();
bool OpenWindow(rex::ui::Presenter* presenter);
void PumpUI();
void OverlayToggle();
void OverlaySetFps(double fps);
void OverlaySetInfo(int limit, int height);
bool OverlayOn();
void OverlaySetClocks(int cpu_mhz, int gpu_mhz);
int FrameRateLimit();
#endif
}  // namespace aw360

extern "C" void aw360_boot_mark(const char* what);
static int g_render_height = 720;  // the 3D render height, for the frame counter
extern "C" [[noreturn]] void aw360_fatal(const char* msg);
extern "C" void aw360_thread_report(FILE* out, double window_s);
extern "C" void aw360_prof_start();
// sdmc:/aw360/diag.txt turns the diagnostics on: thread profiler (prof.txt, hitch.txt),
// cpu.txt, mantra's 5 s reports and GPU timings, OunceVK's profile log. Off, nothing is
// written to the SD card during play but aw360.log's rare lines: each periodic write
// stalled the game (hitches of 60-200 ms every 5 and 10 s).
extern "C" bool aw360_diag = false;
extern "C" void aw360_prof_set_swaps(uint64_t (*swaps)());
extern "C" void aw360_prof_hitch_only();
extern "C" void aw360_place_self_shared();
extern "C" void aw360_print_last_files(FILE* out);
extern "C" void aw360_crumbs_dump();

namespace {

// "/aw360" rather than "sdmc:/aw360": std::filesystem treats only paths that start with '/'
// as absolute, and asks for the current directory otherwise (getcwd fails on Horizon). The
// SD card is the default device, so both name the same files.
constexpr const char* kRoot = "/aw360";
PrintConsole* g_con;

// aw360.log: spdlog's file sink writes (and flushes, from info up) on the thread that logs,
// and the SD card is slow; mantra's GPU thread logs a report every 5 s. Lines are queued and
// written by the shared background writer (switch_platform.cpp) every half second; errors
// wake it at once.
extern "C" void aw360_background_add(void (*fn)(void*), void* ctx);
extern "C" void aw360_background_wake();
class QueuedFileSink final : public spdlog::sinks::base_sink<std::mutex> {
 public:
  explicit QueuedFileSink(const std::string& path) : file_(fopen(path.c_str(), "w")) {
    set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] [%n] [t%t] %v");
    aw360_background_add([](void* self) { static_cast<QueuedFileSink*>(self)->Write(); }, this);
  }

 protected:
  void sink_it_(const spdlog::details::log_msg& msg) override {
    spdlog::memory_buf_t line;
    formatter_->format(msg, line);
    {
      std::lock_guard<std::mutex> lock(queue_mutex_);
      queue_.append(line.data(), line.size());
    }
    if (msg.level >= spdlog::level::err) aw360_background_wake();
  }
  void flush_() override {}  // the writer flushes after each batch

 private:
  void Write() {  // on the background writer
    {
      std::lock_guard<std::mutex> lock(queue_mutex_);
      batch_.swap(queue_);
    }
    if (!batch_.empty() && file_) {
      fwrite(batch_.data(), 1, batch_.size(), file_);
      fflush(file_);
    }
    batch_.clear();
  }
  FILE* file_;
  std::mutex queue_mutex_;
  std::string queue_, batch_;
};

void show(const char* fmt, ...) {
  char line[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line, sizeof line, fmt, ap);
  va_end(ap);
  if (g_con) {  // the console is closed once Vulkan takes the screen
    printf("%s\n", line);
    consoleUpdate(g_con);
  }
  aw360_boot_mark(line);
}

}  // namespace

int run(int argc, char** argv);

int main(int argc, char** argv) {
  aw360_boot_mark("main reached");
  chdir("sdmc:/");
  try {
    return run(argc, argv);
  } catch (const std::filesystem::filesystem_error& e) {
    char msg[600];
    snprintf(msg, sizeof msg, "filesystem error: %s\n  path1: %s\n  path2: %s\n  code: %d (%s)", e.what(),
             e.path1().string().c_str(), e.path2().string().c_str(), e.code().value(),
             e.code().message().c_str());
    aw360_fatal(msg);
  } catch (const std::exception& e) {
    char msg[600];
    snprintf(msg, sizeof msg, "exception: %s", e.what());
    aw360_fatal(msg);
  }
}

// The text console, for the screens that wait for the user (missing files). With the
// renderer it is never opened otherwise: it draws on the same NWindow as the swapchain, and
// OunceVK refuses the swapchain (VK_ERROR_INITIALIZATION_FAILED) once the console has used it.
void open_console() {
  if (!g_con) g_con = consoleInit(nullptr);
}

int run(int argc, char** argv) {
#ifndef AW360_RENDER
  open_console();
#endif
  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  PadState pad;
  padInitializeDefault(&pad);

  show("Trishula 1.2: Asura's Wrath (Xbox 360) on kaiHEN");
  const std::string game = std::string(kRoot) + "/game";
  if (!std::filesystem::exists(game + "/default.xex")) {
    open_console();
    show("Missing %s/default.xex: copy the extracted game there.", game.c_str());
    show("Press + to quit.");
    while (appletMainLoop()) {
      padUpdate(&pad);
      if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
      consoleUpdate(g_con);
    }
    consoleExit(g_con);
    return 0;
  }

  // Settings: sdmc:/aw360/config.toml (ReXGlue cvars), if present.
  rex::cvar::Init(argc, argv);
  const std::string config = std::string(kRoot) + "/config.toml";
  if (std::filesystem::exists(config)) rex::cvar::LoadConfig(config);

  {
    struct stat st;
    aw360_diag = stat("/aw360/diag.txt", &st) == 0;
  }
  rex::LogConfig log;
  const std::string log_path = std::string(kRoot) + "/aw360.log";
  remove(log_path.c_str());  // one run per log
  log.extra_sinks.push_back(std::make_shared<QueuedFileSink>(log_path));
  log.flush_level = spdlog::level::info;
#ifdef AW360_RENDER
  // mantra's 5 s report (frame times, fence waits, draw / resolve / swap time per frame, draw
  // phases, GPU thread load) is at debug level; MANTRA_GPU_PROFILE=pass adds GPU time per
  // render pass (timestamp queries). OunceVK's own profile (submits, waits, acquire, present)
  // goes to sdmc:/config/ouncevk/profile.log once its trigger file exists (SD card only).
  if (aw360_diag) {
    log.category_levels["gpu.mantra"] = spdlog::level::debug;
    setenv("MANTRA_GPU_PROFILE", "pass", 0);
  }
  // sdmc:/aw360/env.txt: one KEY=VALUE per line, for mantra's switches (MANTRA_*) without
  // a rebuild; it wins over the defaults above.
  // env.txt.txt too: Windows hides extensions, so "env.txt" made there often is one.
  FILE* f = fopen("/aw360/env.txt", "r");
  if (!f) f = fopen("/aw360/env.txt.txt", "r");
  if (!f) aw360_boot_mark("env.txt: none");
  if (f) {
    // Forgiving, as it is often written in Notepad: a UTF-8 BOM, spaces around the name and
    // the value, blank lines and # comments are fine.
    auto trim = [](char* t) {
      while (*t == ' ' || *t == '\t') ++t;
      char* end = t + strlen(t);
      while (end > t && (end[-1] == ' ' || end[-1] == '\t')) *--end = 0;
      return t;
    };
    char buf[256];
    bool first = true;
    while (fgets(buf, sizeof buf, f)) {
      buf[strcspn(buf, "\r\n")] = 0;
      char* line = buf;
      if (first && memcmp(line, "\xEF\xBB\xBF", 3) == 0) line += 3;
      first = false;
      line = trim(line);
      if (line[0] == '#') continue;
      if (char* eq = strchr(line, '=')) {
        *eq = 0;
        char* name = trim(line);
        char* value = trim(eq + 1);
        if (!*name) continue;
        setenv(name, value, 1);
        char mark[300];
        snprintf(mark, sizeof mark, "env.txt: %s=%s", name, value);
        aw360_boot_mark(mark);
      }
    }
    fclose(f);
  }
  // Docked at launch: render at 900p, shown at 1080p (the GPU runs faster there, but not
  // 2.25x: full 1080p drops to 15 fps in heavy scenes, 900p holds 30); handheld
  // keeps 720p. Only when env.txt sets neither, and not with AW360_DOCK_1080=0. Read once:
  // moving to or from the dock takes a restart. appletGetOperationMode only reads the
  // mode libounce got from the applet service at start (handheld if it got none).
  {
    const char* dock = getenv("AW360_DOCK_1080");
    const bool docked = appletGetOperationMode() == AppletOperationMode_Console;
    aw360_boot_mark(docked ? "mode: docked" : "mode: handheld");
    if (docked && !(dock && strcmp(dock, "0") == 0) && !getenv("MANTRA_RENDER_SCALE") &&
        !getenv("AW360_WINDOW")) {
      setenv("MANTRA_RENDER_SCALE", "900", 1);
      setenv("AW360_WINDOW", "1080", 1);
      aw360_boot_mark("docked: 900p render, 1080p output");
    }
  }
#ifdef AW360_RENDER
  // mantra reads MANTRA_RENDER_SCALE in a static initializer, before env.txt is read: pass it
  // on explicitly (1.5 or 1080 = a 1080p render; with AW360_WINDOW=1080 shown at 1080p).
  if (const char* v = getenv("MANTRA_RENDER_SCALE"); v && *v) {
    double scale = strtod(v, nullptr);
    if (scale >= 100.0) scale /= 720.0;
    if (scale > 0.0) {
      mantra_set_render_scale(scale);
      g_render_height = int(720.0 * scale + 0.5);
    }
  }
#endif
  if (aw360_diag) {
    mkdir("/config", 0777);
    mkdir("/config/ouncevk", 0777);
    if (FILE* f = fopen("/config/ouncevk/profile-log.txt", "w")) {
      fputs("5000\n", f);  // one line every 5 s
      fclose(f);
    }
  } else {
    remove("/config/ouncevk/profile-log.txt");  // ours (earlier builds): the driver's log off
  }
#endif
  rex::InitLogging(log);
  show("log: %s", log_path.c_str());

  auto runtime = std::make_unique<rex::Runtime>(game, std::string(kRoot) + "/user", std::string(),
                                                std::string(kRoot) + "/cache", std::string());
  rex::RuntimeConfig rc;
#ifdef AW360_RENDER
  // mantra (the PC port's Vulkan renderer) on OunceVK. Its shader cache is built on the PC
  // from the user's own game (Game data > Shaders) and copied to the SD card.
  if (!std::filesystem::exists(std::string(kRoot) + "/cache/mantra_shaders.mshc")) {
    open_console();
    show("Missing %s/cache/mantra_shaders.mshc: copy the PC port's shader cache there.", kRoot);
    show("Press + to quit.");
    while (appletMainLoop()) {
      padUpdate(&pad);
      if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
      consoleUpdate(g_con);
    }
    consoleExit(g_con);
    return 0;
  }
  show("renderer: mantra on OunceVK");
  aw360::SetupVulkanLoader();
  rex::ui::WindowedAppContext* app_context = aw360::CreateAppContext();
  auto graphics = aw360::CreateMantraGraphics();
  auto* gs = static_cast<rex::graphics::GraphicsSystem*>(graphics.get());
  if (XFAILED(gs->SetupPresentation(app_context)) || !aw360::OpenWindow(gs->presenter()))
    aw360_fatal("renderer: Vulkan presentation setup failed (see aw360.log)");
  aw360_boot_mark("renderer: presenter on the screen");
  rc.graphics = std::move(graphics);
#else
  rc.graphics = aw360::CreateNullGraphics();
#endif
  rc.input_factory = [](bool tool_mode) { return aw360::CreateSwitchInput(tool_mode); };
  rc.kernel_init = rex::kernel::InitializeKernel;
  // Silent audio: frames are dropped at playback pace (silent_audio.cpp) and XMA streams
  // consumed without decoding (xma_context_silent.cpp).
#ifdef AW360_AUDIO
  rc.audio_factory = [](rex::runtime::FunctionDispatcher* fd) { return aw360::CreateSwitchAudio(fd); };
#else
  rc.audio_factory = [](rex::runtime::FunctionDispatcher* fd) { return aw360::CreateSilentAudio(fd); };
#endif

  show("runtime setup...");
  auto status = runtime->Setup(PPCImageConfig, std::move(rc));
  if (XFAILED(status)) {
    show("FAIL: runtime setup %08X (see the log)", status);
  } else {
    if (PPCImageConfig.register_modules) PPCImageConfig.register_modules(runtime->kernel_state());
    show("loading game:\\default.xex...");
    status = runtime->LoadXexImage("game:\\default.xex");
    if (XFAILED(status)) show("FAIL: xex load %08X (see the log)", status);
  }

  rex::system::object_ref<rex::system::XThread> main_thread;
  if (XSUCCEEDED(status)) {
    main_thread = runtime->PrepareModuleLaunch();
    if (!main_thread) {
      show("FAIL: module launch");
    } else {
    main_thread->Resume();
      show("game started. Hold ZL + ZR + Minus to quit.");
      aw360_place_self_shared();  // cores 0 and 1 are for the game's two heavy threads
#ifdef AW360_RENDER
      aw360_prof_set_swaps(aw360::MantraSwapCount);  // frames of 60 ms+ -> hitch.txt
#else
      aw360_prof_set_swaps(aw360::SwapCount);
#endif
      {
        // sdmc:/aw360/hitch-only.txt: only the hitch capture (hitch.txt, written after each
        // frame of 60 ms+), no other diagnostic.
        struct stat st;
        const bool hitch_only = !aw360_diag && stat("/aw360/hitch-only.txt", &st) == 0;
        if (hitch_only) aw360_prof_hitch_only();
        if (aw360_diag || hitch_only) aw360_prof_start();  // prof.txt every 10 s (diag)
      }
    }
  }

  // Main loop: pad to the game, figures to the screen and the SD card every 5 s.
  FILE* cpu = aw360_diag ? fopen((std::string(kRoot) + "/cpu.txt").c_str(), "w") : nullptr;
  auto last = std::chrono::steady_clock::now();
#ifdef AW360_RENDER
  auto swap_count = aw360::MantraSwapCount;
#else
  auto swap_count = aw360::SwapCount;
#endif
  uint64_t last_swaps = swap_count();
  int held_frames = 0;
  bool frame_rate_done = !main_thread;  // AW360_FPS: hooks the limiter once GEngine exists
  while (appletMainLoop()) {
    if (!frame_rate_done) frame_rate_done = aw360::PollFrameRate(runtime.get());
    padUpdate(&pad);
    aw360::PublishPad(&pad);
    const uint64_t held = padGetButtons(&pad);
#ifdef AW360_RENDER
    {  // L3 + R3: frame counter on/off; its figure is refreshed every half second
      constexpr uint64_t kBoth = HidNpadButton_StickL | HidNpadButton_StickR;
      static bool both_before = false;
      const bool both = (held & kBoth) == kBoth;
      if (both && !both_before) aw360::OverlayToggle();
      both_before = both;
      static auto fps_last = std::chrono::steady_clock::now();
      static uint64_t fps_swaps = swap_count();
      const auto fps_now = std::chrono::steady_clock::now();
      const double fps_dt = std::chrono::duration<double>(fps_now - fps_last).count();
      if (fps_dt >= 0.5) {
        const uint64_t sw = swap_count();
        aw360::OverlaySetFps(double(sw - fps_swaps) / fps_dt);
        aw360::OverlaySetInfo(aw360::FrameRateLimit(), g_render_height);
        // CPU and GPU clocks for the counter: clkrst read only (GetClockRate; nothing is
        // ever set), opened the first time the counter is shown.
        static int clk_state = 0;  // 0 not tried, 1 open, -1 unavailable
        static ClkrstSession clk_cpu, clk_gpu;
        if (clk_state == 0 && aw360::OverlayOn()) {
          clk_state = -1;
          if (R_SUCCEEDED(clkrstInitialize())) {
            if (R_SUCCEEDED(clkrstOpenSession(&clk_cpu, PcvModuleId_CpuBus, 3))) {
              if (R_SUCCEEDED(clkrstOpenSession(&clk_gpu, PcvModuleId_GPU, 3))) clk_state = 1;
              else clkrstCloseSession(&clk_cpu);
            }
          }
          aw360_boot_mark(clk_state == 1 ? "clocks: readable" : "clocks: not readable");
        }
        if (clk_state == 1 && aw360::OverlayOn()) {
          u32 cpu_hz = 0, gpu_hz = 0;
          clkrstGetClockRate(&clk_cpu, &cpu_hz);
          clkrstGetClockRate(&clk_gpu, &gpu_hz);
          aw360::OverlaySetClocks(int(cpu_hz / 1000000), int(gpu_hz / 1000000));
        }
        fps_swaps = sw;
        fps_last = fps_now;
      }
    }
#endif
    if ((held & HidNpadButton_ZL) && (held & HidNpadButton_ZR) && (held & HidNpadButton_Minus)) {
      if (++held_frames > 60) break;
    } else {
      held_frames = 0;
    }
    auto now = std::chrono::steady_clock::now();
    double dt = std::chrono::duration<double>(now - last).count();
    if (dt >= 5.0 && (aw360_diag || g_con)) {
      uint64_t swaps = swap_count();
      if (g_con) consoleClear();
      printf("aw360 CPU probe (no renderer). Hold ZL + ZR + Minus to quit.\n\n");
      printf("game frames: %.1f / s\n\n", double(swaps - last_swaps) / dt);
      aw360_thread_report(stdout, dt);
      printf("\n");
      aw360_print_last_files(stdout);
      if (cpu) {
        fprintf(cpu, "== %.1f frames/s\n", double(swaps - last_swaps) / dt);
        aw360_thread_report(cpu, -1.0);  // the same window, plus every thread's wait
        fflush(cpu);
      }
      if (g_con) consoleUpdate(g_con);
      last = now;
      last_swaps = swaps;
    } else if (dt >= 5.0) {
      aw360_thread_report(nullptr, dt);  // core placement only, nothing written
      last = now;
      last_swaps = swap_count();
    }
#ifdef AW360_DIAG
    static int frame = 0;
    if (++frame % 6 == 0) aw360_crumbs_dump();  // ~100 ms: what each thread last called
#endif
#ifdef AW360_RENDER
    aw360::PumpUI();  // the presenter's UI-thread calls and repaints
#endif
    svcSleepThread(16'000'000);
  }
  if (cpu) fclose(cpu);
  aw360_boot_mark("quit");
  if (g_con) consoleExit(g_con);
  _Exit(0);  // guest threads are still running: no orderly teardown
}
