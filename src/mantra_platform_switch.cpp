// The five asura::platform functions the mantra renderer calls, for the Switch.
// The rest of src/platform/ (process control, launcher, desktop integration) is PC-only.

#include <switch.h>
#include <switch2/memory/heap.h>

#include "platform/platform.h"

#include "native_command_processor.h"
#include "native_graphics_system.h"

namespace asura::platform {

// mantra_shaders.mshc and the pipeline cache: built on the PC from the user's own game
// (mantra_shadergen), copied to the SD card.
// "/aw360" and not "sdmc:/aw360": std::filesystem takes only "/..." as absolute (main_switch.cpp).
std::filesystem::path CacheDir() { return "/aw360/cache"; }

void LowerThreadPriority() {}  // mantra's shader workers: the cores are placed by switch_platform

uint64_t ThreadCpuNs() { return 0; }

std::vector<ThreadSample> SampleThreads() { return {}; }

uint64_t AvailableMemoryBytes() {
  // The heap is reserved whole at start-up, so the process's used memory says nothing:
  // what malloc still has free (libounce, a lower bound).
  return heapGetFreeSize();
}

}  // namespace asura::platform

namespace aw360 {

// mantra, linked in (no plugin to load on the Switch).
std::unique_ptr<rex::system::IGraphicsSystem> CreateMantraGraphics() {
  return std::make_unique<rex::graphics::native::NativeGraphicsSystem>();
}

// Frames the game finished, for the frame rate in cpu.txt.
uint64_t MantraSwapCount() {
  return rex::graphics::native::g_guest_swaps.load(std::memory_order_relaxed);
}

}  // namespace aw360

// No RenderDoc on the console: the Vulkan instance asks whether one is attached.
#include <rex/ui/renderdoc_api.h>
namespace rex::ui {
std::unique_ptr<RenderDocAPI> RenderDocAPI::CreateIfConnected() { return nullptr; }
RenderDocAPI::~RenderDocAPI() = default;
}  // namespace rex::ui
