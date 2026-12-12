// Frame pacing floor for the engine's frame-rate limiter (Switch).
//
// UE3's loop (sub_829125B8, FEngineLoop::Tick) sleeps each frame until 1 / GetMaxTickRate()
// since the last one. With bSmoothFrameRate the rate is the running average of the last
// ~300 frames, clamped to [Min, MaxSmoothedFrameRate] (the game's config: max 30). On the 360
// the game holds 30 fps and the average stays at 30. Here every real stall (a load, a new
// object) pulls the average a little under 30, and the limiter then aims at 34-35 ms a frame:
// out of step with the display's 33.3 ms, it skips a display every few seconds with nothing
// busy (a 66 ms frame, the main thread asleep in the limiter, seen in hitch.txt).
//
// Once GEngine exists its GetMaxTickRate (vtable byte offset 308, the same hook as the PC
// port's src/game/frame_rate.cpp) is wrapped in the function table: a rate the game asks for
// below 30 becomes 30. 0 (no wait) and anything above stay as they are.
// AW360_FPS=60 (or 0, no limit) replaces the game's 30 fps limit, with the PC app's script
// step scaling (src/game/script_frame_scale.cpp: QTE gauges, charges made for 30 fps).
// Off by default: in a fight the game asked for exactly 30 every frame, the floor changed
// nothing. sdmc:/aw360/env.txt AW360_TICK_FLOOR=<fps> turns it on.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>
#include <rex/runtime.h>
#include <rex/system/function_dispatcher.h>
#include <rex/system/xmemory.h>
#include <rex/types.h>

#include "script_frame_scale.h"  // the PC app's per-frame script steps, for 60 fps

namespace aw360 {
namespace {

constexpr uint32_t kGEngine = 0x83295F20;      // UEngine* GEngine
constexpr uint32_t kGetMaxTickRateSlot = 308;  // vtable byte offset

std::atomic<PPCFunc*> g_original{nullptr};
int g_fps = 30;  // AW360_FPS: 30 = the game's own limit, 60, or 0 = no limit
double g_floor = 0.0;  // off: the game asked for 30.00 every frame in a fight (no effect)
std::atomic<uint64_t> g_raised{0}, g_calls{0};

void GetMaxTickRateHook(PPCContext& ctx, uint8_t* base) {
  using Clock = std::chrono::steady_clock;
  if (g_fps != 30) {
    // The frame's length (time since the last call, once per frame) for the script steps
    // written for 30 fps, as the PC app's frame_rate.cpp does.
    static Clock::time_point last_frame;
    const Clock::time_point frame = Clock::now();
    if (last_frame != Clock::time_point{}) {
      asura::game::SetScriptFrameTime(std::chrono::duration<double>(frame - last_frame).count(), true);
    }
    last_frame = frame;
  }
  if (PPCFunc* original = g_original.load(std::memory_order_relaxed)) original(ctx, base);
  g_calls.fetch_add(1, std::memory_order_relaxed);
  const double asked = ctx.f1.f64;
  if (g_fps != 30 && asked > 0.0) ctx.f1.f64 = g_fps > 0 ? double(g_fps) : 0.0;
  if (asked > 0.0 && asked < g_floor) {
    ctx.f1.f64 = g_floor;
    g_raised.fetch_add(1, std::memory_order_relaxed);
  }
  // Once a minute: how often the floor applied, and the last rate asked for.
  static Clock::time_point last_log = Clock::now();
  const Clock::time_point now = Clock::now();
  if (now - last_log >= std::chrono::seconds(60)) {
    last_log = now;
    REXLOG_INFO("tick floor: {} of {} frames raised to {:.0f} fps (last asked {:.2f})",
                g_raised.exchange(0), g_calls.exchange(0), g_floor, asked);
  }
}

uint32_t LoadGuest32(rex::memory::Memory* memory, uint32_t address) {
  uint32_t value;
  std::memcpy(&value, memory->TranslateVirtual(address), sizeof(value));
  return rex::byte_swap(value);
}

}  // namespace

// Called by the main loop every frame until it returns true (installed, or given up). No
// thread of its own: the process is at its thread limit (a std::thread here failed and
// ended in std::terminate).
bool PollTickFloor(rex::Runtime* runtime) {
  static int tries = 0;
  static bool read_env = false;
  if (!read_env) {
    read_env = true;
    if (const char* v = std::getenv("AW360_TICK_FLOOR")) g_floor = std::atof(v);
    if (const char* v = std::getenv("AW360_FPS")) g_fps = std::atoi(v);
  }
  if (!runtime || (g_floor <= 0.0 && g_fps == 30) || ++tries > 60 * 120) return true;
  auto* memory = runtime->memory();
  auto* dispatcher = runtime->function_dispatcher();
  if (!memory || !dispatcher) return true;
  // GEngine is created during the engine's start (a few seconds in).
  const uint32_t engine = LoadGuest32(memory, kGEngine);
  const uint32_t vtable = engine ? LoadGuest32(memory, engine) : 0;
  const uint32_t function = vtable ? LoadGuest32(memory, vtable + kGetMaxTickRateSlot) : 0;
  if (!function) return false;
  PPCFunc* original = dispatcher->GetFunction(function);
  if (!original) {
    REXLOG_WARN("tick floor: GetMaxTickRate at {:08X} isn't recompiled code", function);
    return true;
  }
  g_original = original;
  dispatcher->SetFunction(function, &GetMaxTickRateHook);
  if (g_fps != 30) asura::game::StartScriptFrameScale(runtime);
  REXLOG_INFO("tick floor: GetMaxTickRate at {:08X} wrapped, floor {:.0f} fps, cap {} fps", function,
              g_floor, g_fps);
  return true;
}

}  // namespace aw360
