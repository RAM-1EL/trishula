// Frame-rate limit (Switch): sdmc:/aw360/env.txt AW360_FPS=60 (or 0, no limit). Default 30,
// the game's own limit, and then nothing is hooked.
//
// UE3's loop (sub_829125B8, FEngineLoop::Tick) sleeps each frame until 1 / GetMaxTickRate()
// since the last one. Once GEngine exists its GetMaxTickRate (vtable byte offset 308, the
// same hook as the PC app's src/game/frame_rate.cpp) is wrapped in the function table: a
// wait the game asks for uses the chosen rate. The PC app's script step scaling
// (src/game/script_frame_scale.cpp: QTE gauges, charges written for 30 fps) gets each
// frame's length.
//
// The main loop polls for GEngine (PollFrameRate) instead of a thread of our own: the
// process is near its thread limit (a std::thread here once failed in std::terminate).
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/ppc/func.h>
#include <rex/runtime.h>
#include <rex/system/function_dispatcher.h>
#include <rex/system/xmemory.h>
#include <rex/types.h>

#include "script_frame_scale.h"

namespace aw360 {
namespace {

constexpr uint32_t kGEngine = 0x83295F20;      // UEngine* GEngine
constexpr uint32_t kGetMaxTickRateSlot = 308;  // vtable byte offset

std::atomic<PPCFunc*> g_original{nullptr};
int g_fps = 30;  // 30 = the game's own limit, 60, or 0 = no limit

void GetMaxTickRateHook(PPCContext& ctx, uint8_t* base) {
  using Clock = std::chrono::steady_clock;
  // The frame's length (time since the last call, once per frame) for the script steps.
  static Clock::time_point last_frame;
  const Clock::time_point frame = Clock::now();
  if (last_frame != Clock::time_point{}) {
    asura::game::SetScriptFrameTime(std::chrono::duration<double>(frame - last_frame).count(),
                                    true);
  }
  last_frame = frame;
  if (PPCFunc* original = g_original.load(std::memory_order_relaxed)) original(ctx, base);
  if (ctx.f1.f64 > 0.0) ctx.f1.f64 = g_fps > 0 ? double(g_fps) : 0.0;
}

uint32_t LoadGuest32(rex::memory::Memory* memory, uint32_t address) {
  uint32_t value;
  std::memcpy(&value, memory->TranslateVirtual(address), sizeof(value));
  return rex::byte_swap(value);
}

}  // namespace

// The limit in force, for the frame counter: the game's own 30 until the hook is in.
int FrameRateLimit() { return g_original.load(std::memory_order_relaxed) ? g_fps : 30; }

// Called by the main loop every frame until it returns true (installed, or nothing to do).
bool PollFrameRate(rex::Runtime* runtime) {
  static int tries = 0;
  if (tries == 0) {
    if (const char* v = std::getenv("AW360_FPS")) g_fps = std::atoi(v);
  }
  if (!runtime || g_fps == 30 || ++tries > 60 * 120) return true;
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
    REXLOG_WARN("frame rate: GetMaxTickRate at {:08X} isn't recompiled code", function);
    return true;
  }
  g_original = original;
  dispatcher->SetFunction(function, &GetMaxTickRateHook);
  asura::game::StartScriptFrameScale(runtime);
  REXLOG_INFO("frame rate: GetMaxTickRate at {:08X} wrapped, limit {}", function,
              g_fps > 0 ? std::to_string(g_fps) + " fps" : std::string("none"));
  return true;
}

}  // namespace aw360
