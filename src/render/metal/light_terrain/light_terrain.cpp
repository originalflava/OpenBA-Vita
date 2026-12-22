// ============================================================================
// src/render/metal/light_terrain/light_terrain.cpp -- ext.light_terrain, the Metal side
// ============================================================================
// NOT RETAIL (src/render/common/light_terrain/light_terrain_backend.h): not supported. The ground is drawn by
// its own program, the same picture at the full cost.
// ============================================================================

#include "light_terrain/light_terrain_backend.h"

namespace LightTerrainBackend {

void SetVariant(unsigned variant) {
    (void)variant;
}

}  // namespace LightTerrainBackend
