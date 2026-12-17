// ============================================================================
// src/platform/vita/window_vita.cpp -- Platform::Window hooks on the PS Vita
// ============================================================================
// The Vita twin of src/platform/posix/window_posix.cpp (platform_window_hooks.h). NOT RETAIL.
// The Vita has one screen, 960x544, and no window manager: the game window is that screen, as an
// Android window is the phone's (src/platform/android/window_android.cpp has the same answers).
//   PrepareCreate         full screen at 960x544, with the renderer backend's own window flag
//                         (Render::GraphicsWindowFlags, as the Windows and Darwin twins ask:
//                         0 for the null backend).
//   FixedDisplaySurface   true: retail's Resolution / Refresh rate / Fullscreen rows change nothing
//                         (ext.phone_menu disables them, src/ext/phone_menu/video_rows.cpp).
//   QueryScreenForModes   the one mode.
//   Render scale          1.0, not adjustable [later: a lower internal resolution is a §8 option
//                         of docs/PORTING_VITA_DESIGN.md, measured first].
// ============================================================================

#include "platform_window_hooks.h"
#include "render_backend.h"   // Render::GraphicsWindowFlags

#include <SDL3/SDL_video.h>

namespace Platform {
namespace Window {

namespace {

constexpr int32_t kScreenW = 960;
constexpr int32_t kScreenH = 544;

}  // namespace

uint64_t PrepareCreate(int32_t* width, int32_t* height) {
    *width = kScreenW;
    *height = kScreenH;
    // SDL_WINDOW_VULKAN is dropped: SDL 3.4's Vita video driver has no Vulkan, so the flag would fail the
    // window. The Vulkan backend draws through VkVita, linked in, which owns the display itself
    // (src/render/vulkan/vk_window_vita.cpp, vkvCreateDisplaySurface); the SDL window only carries input.
    return (Render::GraphicsWindowFlags() & ~static_cast<uint64_t>(SDL_WINDOW_VULKAN)) | SDL_WINDOW_FULLSCREEN;
}

void ConfigureBackgroundWindow(SDL_Window* window) {
    (void)window;
}

void FitToUsableScreen(SDL_Window* window, const FrameBorders& frame, int32_t* clientX,
                       int32_t* clientY, int32_t* clientW, int32_t* clientH) {
    (void)window;
    (void)frame;
    (void)clientX;
    (void)clientY;
    (void)clientW;
    (void)clientH;
}

void ApplyInitialWindowGeometry(SDL_Window* window, int savedX, int savedY, int savedPxW,
                                int savedPxH, int videoW, int videoH) {
    (void)window;
    (void)savedX;
    (void)savedY;
    (void)savedPxW;
    (void)savedPxH;
    (void)videoW;
    (void)videoH;
}

void QueryScreenForModes(int* maxW, int* maxH, int* nativeW, int* nativeH) {
    *maxW = kScreenW;
    *maxH = kScreenH;
    *nativeW = kScreenW;
    *nativeH = kScreenH;
}

float RenderScale() {
    return 1.0f;
}

bool RenderScaleAdjustable() {
    return false;
}

void SetRenderScale(int percent) {
    (void)percent;
}

bool FixedDisplaySurface() {
    return true;
}

void SetPreferredFrameRate(float fps) {
    (void)fps;
}

void ReapplyPreferredFrameRate() {
}

}  // namespace Window
}  // namespace Platform
