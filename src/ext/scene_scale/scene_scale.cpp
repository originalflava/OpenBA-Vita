// ============================================================================
// src/ext/scene_scale/scene_scale.cpp -- NOT RETAIL. ext.scene_scale (scene_scale.h has the contract)
// ============================================================================

#include "ext/scene_scale/scene_scale.h"

#include "ext/registry.h"
#include "ext/town_screenshot/town_screenshot.h"

namespace Ext {
namespace SceneScale {

namespace {

const Backend* g_backend = nullptr;
bool g_open = false;   // the backend took this frame's scene: it is owed interfaceBegins

}  // namespace

void SetBackend(const Backend* backend) {
    g_backend = backend;
    g_open = false;
}

void SceneBegins(bool screenshot) {
    g_open = false;
    if (g_backend == nullptr || !Ext().scene_scale || screenshot) return;
    if (Ext().town_screenshot && TownScreenshot::Active()) return;
    g_open = g_backend->sceneBegins(Val().scene_scale_percent);
}

void InterfaceBegins() {
    if (!g_open) return;
    g_open = false;
    if (g_backend != nullptr) g_backend->interfaceBegins();
}

}  // namespace SceneScale
}  // namespace Ext
