#pragma once
// ============================================================================
// src/ext/water_cull/water_cull.h -- ext.water_cull (class A, live, default OFF)
// ============================================================================
// NOT RETAIL (docs/VITA_LIMITS.md). Retail queues every river and lake of the map each frame, in view or
// not (WorldGeometry::AddDrawItems tests the terrain's chunks and the decals, never the water). Beside the
// vertices, one queued water item makes the renderer end the main pass, copy the frame for the refraction
// and start a second pass. With the row on, a water range none of whose boxes (water_cull_math.h) meets the
// draw group's frustum is not queued: the picture is the same, and a view with no water is one pass.
// Class A: drawing only, nothing saved, live. Off by default (retail's queue); the Vita's first run turns
// it on (src/platform/vita/launch_vita.cpp).

#include <cstdint>

class WorldGeometry;
struct FrustumCullPlanes;

namespace Ext {
namespace WaterCull {

bool Enabled();

enum class Kind : int32_t { River = 0, Lake = 1 };

// True when range `index` of `geo`'s rivers or lakes may be in the frustum (the geometry's own space).
// Its boxes are made at the first question and again when the water arrays changed. True as well when they
// cannot be made. Any thread that gathers draw items.
bool RangeVisible(const WorldGeometry& geo, Kind kind, int32_t index, const FrustumCullPlanes& planes, bool verify);

// `geo` is going away, or its water was made again in place (src/ext/terrain_edit): drop its boxes.
void Forget(const WorldGeometry& geo);

}  // namespace WaterCull
}  // namespace Ext
