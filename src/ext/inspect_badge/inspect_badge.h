#pragma once
// ============================================================================
// src/ext/inspect_badge/inspect_badge.h -- ext.inspect_badge (class A, live, default OFF)
// ============================================================================
// NOT RETAIL. With the pad on the map and nothing in hand, the building under the pointer (the middle of the screen
// while the map moves) says its name and what works there or what it lacks on a small sign, and Cross opens its
// panel. ext.gamepad calls it; with no pad there is no sign. Main thread.

namespace Ext {
namespace InspectBadge {

// Once a frame of the town. `look`: the pad is on the map with no tool in hand. (x, y): its pointer, engine pixels.
void Frame(bool look, float x, float y);

// A building's sign shows: Cross means that building.
bool Showing();

}  // namespace InspectBadge
}  // namespace Ext
