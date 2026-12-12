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

extern "C" void aw360_boot_mark(const char* what);

// Diagnostic, before ReXGlue's renderer starts: makes a bare 1280x720 swapchain on the
// NWindow with a few sets of device extensions (ReXGlue's device enables more than Vajra's,
// and OunceVK refused ReXGlue's swapchain with VK_ERROR_INITIALIZATION_FAILED). One line per
// try in boot.txt; everything is destroyed again before the real renderer starts.
static void ProbeSwapchains() {
  auto gipa = vkGetInstanceProcAddr;
#define G(name) auto name = reinterpret_cast<PFN_##name>(gipa(inst, #name))
  VkInstance inst = VK_NULL_HANDLE;
  G(vkCreateInstance);
  const char* iext[] = {"VK_KHR_surface", "VK_NN_vi_surface", "VK_KHR_get_physical_device_properties2"};
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_3;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ici.pApplicationInfo = &app;
  ici.enabledExtensionCount = 3;
  ici.ppEnabledExtensionNames = iext;
  char line[256];
  VkResult r = vkCreateInstance(&ici, nullptr, &inst);
  if (r != VK_SUCCESS) {
    snprintf(line, sizeof line, "swapchain probe: instance %d", int(r));
    aw360_boot_mark(line);
    return;
  }
  G(vkEnumeratePhysicalDevices);
  G(vkGetDeviceProcAddr);
  G(vkCreateDevice);
  G(vkCreateViSurfaceNN);
  G(vkDestroySurfaceKHR);
  G(vkEnumerateDeviceExtensionProperties);
  uint32_t n = 1;
  VkPhysicalDevice pd = VK_NULL_HANDLE;
  vkEnumeratePhysicalDevices(inst, &n, &pd);
  uint32_t have_n = 0;
  vkEnumerateDeviceExtensionProperties(pd, nullptr, &have_n, nullptr);
  std::vector<VkExtensionProperties> have(have_n);
  vkEnumerateDeviceExtensionProperties(pd, nullptr, &have_n, have.data());
  auto supported = [&](const char* e) {
    for (auto& h : have)
      if (!strcmp(h.extensionName, e)) return true;
    return false;
  };
  // ReXGlue's device extensions (vulkan_device.cpp), tried one at a time on top of
  // VK_KHR_swapchain, then all together.
  static const char* const kExtra[] = {
      "VK_EXT_image_compression_control", "VK_EXT_robustness2", "VK_EXT_custom_border_color",
      "VK_KHR_sampler_ycbcr_conversion", "VK_EXT_shader_stencil_export", "VK_KHR_image_format_list",
      "VK_EXT_fragment_shader_interlock", "VK_EXT_non_seamless_cube_map", "VK_KHR_spirv_1_4",
      "VK_KHR_swapchain_mutable_format", "VK_EXT_swapchain_maintenance1"};
  const int kCount = int(sizeof kExtra / sizeof kExtra[0]);
  for (int t = -2; t <= kCount; ++t) {
    std::vector<const char*> dext{"VK_KHR_swapchain"};
    const VkFormat format = t == -2 ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_B8G8R8A8_UNORM;
    if (t >= 0 && t < kCount) {
      if (!supported(kExtra[t])) {
        snprintf(line, sizeof line, "swapchain probe: %s not offered", kExtra[t]);
        aw360_boot_mark(line);
        continue;
      }
      dext.push_back(kExtra[t]);
    } else if (t == kCount) {
      for (auto* e : kExtra)
        if (supported(e)) dext.push_back(e);
    }
    float prio = 1.0f;
    VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    q.queueCount = 1;
    q.pQueuePriorities = &prio;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &q;
    dci.enabledExtensionCount = uint32_t(dext.size());
    dci.ppEnabledExtensionNames = dext.data();
    VkDevice dev = VK_NULL_HANDLE;
    VkResult rd = vkCreateDevice(pd, &dci, nullptr, &dev);
    VkResult rs = VK_ERROR_UNKNOWN;
    if (rd == VK_SUCCESS) {
      auto csc = reinterpret_cast<PFN_vkCreateSwapchainKHR>(vkGetDeviceProcAddr(dev, "vkCreateSwapchainKHR"));
      auto dsc = reinterpret_cast<PFN_vkDestroySwapchainKHR>(vkGetDeviceProcAddr(dev, "vkDestroySwapchainKHR"));
      auto dd = reinterpret_cast<PFN_vkDestroyDevice>(vkGetDeviceProcAddr(dev, "vkDestroyDevice"));
      VkViSurfaceCreateInfoNN sci{VK_STRUCTURE_TYPE_VI_SURFACE_CREATE_INFO_NN};
      sci.window = nwindowGetDefault();
      VkSurfaceKHR surf = VK_NULL_HANDLE;
      rs = vkCreateViSurfaceNN(inst, &sci, nullptr, &surf);
      if (rs == VK_SUCCESS) {
        VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        ci.surface = surf;
        ci.minImageCount = 3;
        ci.imageFormat = format;
        ci.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        ci.imageExtent = {1280, 720};
        ci.imageArrayLayers = 1;
        ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
        ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        ci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        ci.clipped = VK_TRUE;
        VkSwapchainKHR sc = VK_NULL_HANDLE;
        rs = csc(dev, &ci, nullptr, &sc);
        if (rs == VK_SUCCESS) dsc(dev, sc, nullptr);
        vkDestroySurfaceKHR(inst, surf, nullptr);
      }
      dd(dev, nullptr);
    }
    snprintf(line, sizeof line, "swapchain probe: %s -> device %d, swapchain %d",
             t == -2 ? "R8G8B8A8, VK_KHR_swapchain only" : t < 0 ? "VK_KHR_swapchain only" : t == kCount ? "all offered" : kExtra[t], int(rd),
             int(rs));
    aw360_boot_mark(line);
  }
  G(vkDestroyInstance);
  vkDestroyInstance(inst, nullptr);
#undef G
}

// OunceVK is linked in statically: ReXGlue takes its entry points instead of dlopen'ing a loader.
void SetupVulkanLoader() {
  ProbeSwapchains();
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
