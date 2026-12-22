#pragma once
// ============================================================================
// src/ext/scene_scale/scene_scale.h -- ext.scene_scale (class A, live, default OFF)
// ============================================================================
// NOT RETAIL (docs/VITA_LIMITS.md). With the row on, a town frame's 3D view is drawn at
// ext.scene_scale_percent (67 or 75) of the frame along each axis into an image of the backend's, and that
// image is stretched over the frame before the interface draws, so dialogs and text keep every pixel. The
// frame copy the water refracts shrinks with it. (VideoRenderScale, the phone's setting, shrinks the
// interface too.) Class A: drawing only, nothing saved, live. The main menu and the loading screens never
// ask for it.
//
// The backend does the work: it registers its two calls while its device is up (SetBackend). A backend that
// registers none draws at full size.

#include <cstdint>

namespace Ext {
namespace SceneScale {

struct Backend {
    // The town's 3D view starts: what is drawn on the main target from here goes to an image `percent` of
    // its size. False, and nothing changed, when this frame cannot (it drew on the main target already, it
    // is multisampled, a pass needs the full-size depth).
    bool (*sceneBegins)(int32_t percent);
    // The 3D view is finished: stretch it over the frame; what follows draws at full size.
    void (*interfaceBegins)();
    // The GPU's newest measured time a frame, for all pixels, for the 3D view's alone and for triangles; true once
    // per measurement. Null or always false where the backend cannot tell them apart: ext.scene_scale_auto then
    // does nothing.
    bool (*gpuTimes)(float* pixelMs, float* viewPixelMs, float* triangleMs);
};

// Null when the device goes. The recording thread is not running.
void SetBackend(const Backend* backend);

// The backend's newest gpuTimes, from any thread, while the row is on. False: never one.
bool LastGpuTimes(float* pixelMs, float* viewPixelMs, float* triangleMs);

// GameUpdateLoop::Draw and ext.render_pipe's emit, on the thread that records the frame. `screenshot`: the
// frame is read back for a save's picture, so it is drawn at full size.
void SceneBegins(bool screenshot);
void InterfaceBegins();

}  // namespace SceneScale
}  // namespace Ext
