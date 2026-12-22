#pragma once
// ============================================================================
// src/ext/gamepad/ground.h -- the map's tiles and the screen, for ext.gamepad (NOT RETAIL)
// ============================================================================
// Main thread, inside a game.

#include "math/Math.h"

namespace Ext {
namespace Gamepad {

// The ground under engine pixel (x, y), by the tools' own cursor ray. False: off the map, or no game.
bool GroundAt(float x, float y, Math::Vector3* hit);

// Where a point of the world is on the screen, in engine pixels. False: behind the camera.
bool ScreenOf(const Math::Vector3& point, float* x, float* y);

// The point one tile beside the tile of `from`, to the screen's right (`right` 1 / -1) or up it (`up`): the map's
// own axes, the ones nearest to the screen's. It lies off the tile's middle, clear of the places where a building
// of even or odd width jumps to the next tile. No step: that point of the tile itself.
Math::Vector3 TileBeside(const Math::Vector3& from, int32_t right, int32_t up);

}  // namespace Gamepad
}  // namespace Ext
