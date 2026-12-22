#pragma once
// ============================================================================
// src/ext/grounded_light/grounded_light.h -- ext.grounded_light (class A, live, default OFF)
// ============================================================================
// NOT RETAIL (docs/VITA_LIMITS.md, Round 7). Two changes to the light that cost no drawing time:
//
//   the contact shade  The ground's picture holds how much of the open sky each cell sees, made once from the
//                      hills. With the row on, the copy the graphics card has counts the buildings too, so the
//                      ground darkens softly towards their walls. It is made again when a building comes or goes.
//   the two colours    The sun is a little warmer and the sky's light a little cooler: a lit wall and a shaded one
//                      differ in colour, not only in brightness.
//
// WorldGeometry::_heightBytes, which the game saves and ext.terrain_edit reads, stays the game's.
// ============================================================================
#include <cstdint>

class GameUpdateLoop;

namespace Ext {
namespace GroundedLight {

// Once a frame on the main thread, before the frame's draws: looks over two rows of the map.
void Frame(GameUpdateLoop& game);

// The ground's picture was uploaded anew by somebody else: ours goes over it at the next frame.
void GroundUploaded();

// The town goes.
void Forget();

// The month's colours, packed 0xAARRGGBB, as the row wants them (WeatherSimulation::BlendLighting).
void Tint(uint32_t& sun, uint32_t& sky);

}  // namespace GroundedLight
}  // namespace Ext
