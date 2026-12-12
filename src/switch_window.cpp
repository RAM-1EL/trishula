// The Switch's screen for ReXGlue's presenter: a WindowedAppContext whose "UI thread" is
// the NRO's main loop, and one 1280x720 Window whose surface is libounce's default NWindow
// (VK_NN_vi_surface, OunceVK). No overlays: the presenter paints the game's frames straight
// from the GPU thread, the main loop only runs the queued UI calls and repaints on request.

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include <switch.h>

#include <rex/logging.h>
#include <rex/ui/surface_switch.h>
#include <rex/ui/vulkan/instance.h>
#include <rex/ui/window.h>
#include <rex/ui/windowed_app_context.h>

// OunceVK's entry points (libvulkan.a); ReXGlue's headers are built with VK_NO_PROTOTYPES.
extern "C" {
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance, const char*);
VKAPI_ATTR void VKAPI_CALL vkDestroyInstance(VkInstance, const VkAllocationCallbacks*);
}

namespace aw360 {

namespace {

class SwitchAppContext final : public rex::ui::WindowedAppContext {
 public:
  // Called by the main loop, which is the UI thread (it built this object).
  void Pump() { ExecutePendingFunctionsFromUIThread(); }

 protected:
  void NotifyUILoopOfPendingFunctions() override {}  // the main loop pumps every frame
  void PlatformQuitFromUIThread() override {}
};

class SwitchWindow final : public rex::ui::Window {
 public:
  // AW360_WINDOW=1080 (env.txt): a 1920x1080 window and swapchain, for MANTRA_RENDER_SCALE=1.5
  // (else a 1080p render is scaled back down to 720p). Default 1280x720.
  static uint32_t Width() { return Is1080() ? 1920 : 1280; }
  static uint32_t Height() { return Is1080() ? 1080 : 720; }
  static bool Is1080() {
    static const bool on = [] {
      const char* v = std::getenv("AW360_WINDOW");
      return v && std::strcmp(v, "1080") == 0;
    }();
    return on;
  }

  explicit SwitchWindow(rex::ui::WindowedAppContext& ctx) : Window(ctx, "aw360", Width(), Height()) {}
  ~SwitchWindow() override { EnterDestructor(); }

  void PaintIfRequested() {
    if (paint_requested_.exchange(false, std::memory_order_acq_rel)) OnPaint();
  }

 protected:
  bool OpenImpl() override {
    WindowDestructionReceiver destruction_receiver(this);
    OnActualSizeUpdate(Width(), Height(), destruction_receiver);
    return true;
  }
  void RequestCloseImpl() override {}
  std::unique_ptr<rex::ui::Surface> CreateSurfaceImpl(rex::ui::Surface::TypeFlags allowed) override {
    if (!(allowed & rex::ui::Surface::kTypeFlag_ViNN)) {
      REXLOG_ERROR("aw360: the presenter does not take a VK_NN_vi_surface");
      return nullptr;
    }
    if (Is1080()) nwindowSetDimensions(nwindowGetDefault(), Width(), Height());
    return std::make_unique<rex::ui::ViSurface>(nwindowGetDefault(), Width(), Height());
  }
  void RequestPaintImpl() override { paint_requested_.store(true, std::memory_order_release); }

 private:
  std::atomic<bool> paint_requested_{false};
};

SwitchAppContext* g_ctx;
SwitchWindow* g_window;

}  // namespace


// OunceVK is linked in statically: ReXGlue takes its entry points instead of dlopen'ing a loader.
void SetupVulkanLoader() {
  rex::ui::vulkan::VulkanInstance::SetLoaderOverride(vkGetInstanceProcAddr, vkDestroyInstance);
}

rex::ui::WindowedAppContext* CreateAppContext() {
  g_ctx = new SwitchAppContext();
  return g_ctx;
}

// After GraphicsSystem::SetupPresentation: opens the window and hands it the presenter,
// which connects to the surface and paints from then on.
bool OpenWindow(rex::ui::Presenter* presenter) {
  g_window = new SwitchWindow(*g_ctx);
  if (!g_window->Open()) return false;
  g_window->SetPresenter(presenter);
  return true;
}

// Every main-loop iteration.
void PumpUI() {
  if (g_ctx) g_ctx->Pump();
  if (g_window) g_window->PaintIfRequested();
}

}  // namespace aw360

// ---- frame counter (L3 + R3), drawn by the presenter as filled rectangles ----------------

namespace {
std::atomic<bool> g_overlay_on{false};
std::atomic<int> g_overlay_tenths{0};  // frames per second x 10

// 3x5 digits, one row per 3 bits (top row first, high bit left).
constexpr uint8_t kGlyphs[10][5] = {
    {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
    {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
constexpr int kCell = 5, kX = 16, kY = 16, kPad = 6;
}  // namespace

namespace aw360 {
void OverlayToggle() { g_overlay_on.store(!g_overlay_on.load()); }
void OverlaySetFps(double fps) { g_overlay_tenths.store(int(fps * 10.0 + 0.5)); }
}  // namespace aw360

extern "C" int aw360_overlay_rects(int layer, VkClearRect* rects, int max, float color[4]) {
  if (!g_overlay_on.load(std::memory_order_relaxed)) return 0;
  int tenths = std::min(g_overlay_tenths.load(std::memory_order_relaxed), 9999);
  // "NN.N": digits, then a dot, then the tenth.
  int digits[4], count = 0;
  int whole = tenths / 10;
  if (whole >= 100) digits[count++] = whole / 100 % 10;
  if (whole >= 10) digits[count++] = whole / 10 % 10;
  digits[count++] = whole % 10;
  digits[count++] = tenths % 10;
  const int glyph_w = 3 * kCell, gap = kCell, dot_w = kCell + gap;
  const int width = count * (glyph_w + gap) - gap + dot_w;
  auto rect = [&](int x, int y, int w, int h) -> VkClearRect {
    VkClearRect r{};
    r.rect.offset = {x, y};
    r.rect.extent = {uint32_t(w), uint32_t(h)};
    r.layerCount = 1;
    return r;
  };
  if (layer == 0) {
    color[0] = color[1] = color[2] = 0.0f;
    color[3] = 1.0f;
    rects[0] = rect(kX - kPad, kY - kPad, width + 2 * kPad, 5 * kCell + 2 * kPad);
    return 1;
  }
  // Green from 29.5 up, yellow from 25, red below.
  const bool full = tenths >= 295, ok = tenths >= 250;
  color[0] = full ? 0.2f : 1.0f;
  color[1] = full || ok ? 1.0f : 0.25f;
  color[2] = 0.2f;
  color[3] = 1.0f;
  int n = 0, x = kX;
  for (int i = 0; i < count && n < max; ++i) {
    if (i == count - 1) {  // the dot before the tenth
      rects[n++] = rect(x, kY + 4 * kCell, kCell, kCell);
      x += dot_w;
    }
    for (int row = 0; row < 5; ++row)
      for (int col = 0; col < 3; ++col)
        if ((kGlyphs[digits[i]][row] >> (2 - col) & 1) && n < max)
          rects[n++] = rect(x + col * kCell, kY + row * kCell, kCell, kCell);
    x += glyph_w + gap;
  }
  return n;
}
