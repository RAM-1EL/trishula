// Pieces of ReXGlue's UI layer that the kernel references, for a build without a window.
//
// - Display cvars live in ui/window.cpp; xboxkrnl_video reads the guest video mode from
//   them. Same names and defaults (720p, 60 Hz).
// - XAM's message boxes and keyboard run as ImGui dialogs on the UI thread. There is none:
//   CallInUIThreadSynchronous fails, and XAM then answers the guest without a dialog.

#include <functional>

#include <rex/cvar.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/windowed_app_context.h>

#ifndef AW360_RENDER  // with the renderer, ui/window.cpp defines them (same defaults)
REXCVAR_DEFINE_INT32(window_width, 0, "UI/Window", "Window width (unused on Switch)");
REXCVAR_DEFINE_INT32(window_height, 0, "UI/Window", "Window height (unused on Switch)");
REXCVAR_DEFINE_INT32(video_mode_width, 1280, "Display", "Guest video mode width in pixels");
REXCVAR_DEFINE_INT32(video_mode_height, 720, "Display", "Guest video mode height in pixels");
REXCVAR_DEFINE_STRING(resolution, "", "Display", "Resolution preset (unused on Switch)");
REXCVAR_DEFINE_DOUBLE(video_mode_refresh_rate, 60.0, "Display", "Guest video mode refresh rate");
#endif

namespace rex::ui {

#ifndef AW360_RENDER  // with the renderer: the real one; XAM still gets no app context
bool WindowedAppContext::CallInUIThreadSynchronous(std::function<void()>) { return false; }
#endif

ImGuiDialog::ImGuiDialog(ImGuiDrawer* imgui_drawer) : imgui_drawer_(imgui_drawer) {}
ImGuiDialog::~ImGuiDialog() = default;
void ImGuiDialog::Then(rex::thread::Fence* fence) { fence->Signal(); }
void ImGuiDialog::Close() {}

}  // namespace rex::ui

// XAM's dialog classes draw with ImGui; they are never shown (see above), so ImGui itself
// is not linked. These keep the references satisfied and do nothing.
#include <imgui.h>
namespace ImGui {
void SameLine(float, float) {}
void CloseCurrentPopup() {}
bool Button(const char*, const ImVec2&) { return false; }
bool BeginPopupModal(const char*, bool*, ImGuiWindowFlags) { return false; }
void Spacing() {}
void TextWrapped(const char*, ...) {}
void Text(const char*, ...) {}
void SetKeyboardFocusHere(int) {}
void OpenPopup(const char*, ImGuiPopupFlags) {}
void EndPopup() {}
bool InputText(const char*, char*, size_t, ImGuiInputTextFlags, ImGuiInputTextCallback, void*) {
  return false;
}
}  // namespace ImGui

// dlopen is only in libounce's shared build; a static NRO loads no plugin. ReXGlue's
// module loader then reports the library missing.
#include <dlfcn.h>
extern "C" {
void* dlopen(const char*, int) { return nullptr; }
void* dlsym(void*, const char*) { return nullptr; }
int dlclose(void*) { return 0; }
}
