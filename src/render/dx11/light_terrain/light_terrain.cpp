// ============================================================================
// src/render/dx11/light_terrain/light_terrain.cpp -- ext.light_terrain, the DX11 side
// ============================================================================
// NOT RETAIL (src/render/common/light_terrain/light_terrain_backend.h): not supported. The ground is drawn by
// its own program, the same picture at the full cost.
// ============================================================================

#include "light_terrain/light_terrain_backend.h"

namespace LightTerrainBackend {
BANISHED_RENDER_IMPL_BEGIN

void SetVariant(unsigned variant) {
    (void)variant;
}

BANISHED_RENDER_IMPL_END
}  // namespace LightTerrainBackend
