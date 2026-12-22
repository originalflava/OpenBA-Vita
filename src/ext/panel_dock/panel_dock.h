#pragma once
// ============================================================================
// src/ext/panel_dock/panel_dock.h -- ext.panel_dock (class A, live, default OFF)
// ============================================================================
// NOT RETAIL. Retail keeps the panel of a selected building or person above it, which on a small screen is the
// middle, with the building under it. With the row on the panel stands at the side of the screen the building is
// not on. A pinned panel stays where the player put it, and the panel closes when its building leaves the screen,
// both as in retail (EditTool::Update).

#include <cstdint>

namespace UI { class DialogInstance; }

namespace Ext {
namespace PanelDock {

enum class Side : int32_t { None, Left, Right };

// `at`: the building's middle, 0 the screen's left edge, 1 its right. It changes sides only once the building is
// well on the panel's own, so a view moved a little does not throw the panel across.
constexpr float kLeftEnds = 0.35f;
constexpr float kRightStarts = 0.65f;

inline Side SideFor(float at, Side now) {
    if (now == Side::None) return at < 0.5f ? Side::Right : Side::Left;
    if (at < kLeftEnds) return Side::Right;
    if (at > kRightStarts) return Side::Left;
    return now;
}

// Where EditTool::Update puts the panel this frame. `middle`: of the building, layout units. (x, y): what
// DialogInstance::SetUpperLeft takes, which also keeps the panel on the screen.
void Place(const UI::DialogInstance& dialog, float middle, int32_t height, int32_t* x, int32_t* y);

}  // namespace PanelDock
}  // namespace Ext
