// ============================================================================
// src/ext/panel_dock/panel_dock.cpp -- NOT RETAIL. ext.panel_dock (panel_dock.h has the contract)
// ============================================================================

#include "ext/panel_dock/panel_dock.h"

#include "ui/DialogInstance.h"
#include "ui/UserInterface.h"
#include "video/Device.h"

namespace Ext {
namespace PanelDock {

namespace {

const UI::DialogInstance* g_of = nullptr;   // compared, never read
Side g_side = Side::None;

}  // namespace

void Place(const UI::DialogInstance& dialog, float middle, int32_t height, int32_t* x, int32_t* y) {
    const Video::Device* screen = Video::Device::_singleton;
    const float scale = dialog._ui->_uiScale;
    if (screen == nullptr || scale <= 0.0f || screen->backBufferWidth <= 0) return;
    if (g_of != &dialog) g_side = Side::None;
    g_of = &dialog;
    g_side = SideFor(middle / (static_cast<float>(screen->backBufferWidth) * scale), g_side);
    // Past the edge: SetUpperLeft brings it back to where the whole panel shows.
    *x = g_side == Side::Left ? 0 : screen->backBufferWidth;
    *y = (screen->backBufferHeight - static_cast<int32_t>(static_cast<float>(height) / scale)) / 2;
}

}  // namespace PanelDock
}  // namespace Ext
