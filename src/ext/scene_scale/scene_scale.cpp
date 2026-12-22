// ============================================================================
// src/ext/scene_scale/scene_scale.cpp -- NOT RETAIL. ext.scene_scale (scene_scale.h has the contract)
// ============================================================================

#include "ext/scene_scale/scene_scale.h"

#include "ext/registry.h"
#include "ext/scene_scale/scene_scale_math.h"
#include "ext/town_screenshot/town_screenshot.h"

#include <atomic>
#include <cstdio>

namespace Ext {
namespace SceneScale {

namespace {

const Backend* g_backend = nullptr;
bool g_open = false;   // the backend took this frame's scene: it is owed interfaceBegins
AutoScale g_auto;      // the recording thread's
std::atomic<float> g_pixelMs{0.0f};      // LastGpuTimes
std::atomic<float> g_viewMs{0.0f};
std::atomic<float> g_triangleMs{0.0f};

// ext.scene_scale_percent, or ext.scene_scale_auto's while the GPU is behind with the pixels.
int32_t PercentNow() {
    const int32_t from = Val().scene_scale_percent;
    const int32_t least = Val().scene_scale_auto;
    float pixelMs = 0.0f;
    float viewMs = 0.0f;
    float triangleMs = 0.0f;
    const bool measured = g_backend->gpuTimes != nullptr && g_backend->gpuTimes(&pixelMs, &viewMs, &triangleMs);
    if (measured) {
        g_pixelMs.store(pixelMs, std::memory_order_relaxed);
        g_viewMs.store(viewMs, std::memory_order_relaxed);
        g_triangleMs.store(triangleMs, std::memory_order_relaxed);
    }
    if (least <= 0) return from;
    if (measured) {
        const int32_t before = g_auto.Percent(from, least);
        g_auto.Measured(pixelMs, viewMs, triangleMs, from, least);
        const int32_t now = g_auto.Percent(from, least);
        // Rare while the view rests (two measurements each way); capped for a camera on the border.
        static int s_logged = 0;
        if (now != before && s_logged < 200) {
            ++s_logged;
            std::fprintf(stderr, "[SceneScale] pixels %.1f ms (the view's %.1f), triangles %.1f ms a frame: %d %%\n",
                         static_cast<double>(pixelMs), static_cast<double>(viewMs), static_cast<double>(triangleMs),
                         static_cast<int>(now));
        }
    }
    return g_auto.Percent(from, least);
}

}  // namespace

void SetBackend(const Backend* backend) {
    g_backend = backend;
    g_open = false;
}

bool LastGpuTimes(float* pixelMs, float* viewPixelMs, float* triangleMs) {
    *pixelMs = g_pixelMs.load(std::memory_order_relaxed);
    *viewPixelMs = g_viewMs.load(std::memory_order_relaxed);
    *triangleMs = g_triangleMs.load(std::memory_order_relaxed);
    return *pixelMs > 0.0f;
}

void SceneBegins(bool screenshot) {
    g_open = false;
    if (g_backend == nullptr || !Ext().scene_scale || screenshot) return;
    if (Ext().town_screenshot && TownScreenshot::Active()) return;
    g_open = g_backend->sceneBegins(PercentNow());
}

void InterfaceBegins() {
    if (!g_open) return;
    g_open = false;
    if (g_backend != nullptr) g_backend->interfaceBegins();
}

}  // namespace SceneScale
}  // namespace Ext
