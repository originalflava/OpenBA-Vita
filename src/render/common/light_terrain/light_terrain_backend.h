#pragma once

#include "render_impl.h"   // BANISHED_RENDER_IMPL_BEGIN / _END (several backends in one exe)
// ============================================================================
// src/render/common/light_terrain/light_terrain_backend.h -- ext.light_terrain's render side, as the extension
// sees it (docs/VITA_LIMITS.md)
// ============================================================================
// NOT RETAIL. The extension (src/ext/terrain_detail/terrain_detail.cpp) knows which chunks of ground have no
// cliff and no snow; the backend draws those with a copy of the ground's pixel program that does not read them
// (light_terrain_rewrite.h). Vulkan does; DX11 and Metal ignore the call and draw the program itself, the same
// picture at the full cost.
// ============================================================================

namespace LightTerrainBackend {
BANISHED_RENDER_IMPL_BEGIN

// The calling (draw) thread's next draws may use the copy for `variant` (LightTerrain::kNoSnow | ...); 0 = the
// program itself. A bound program that is not the ground's is not affected.
void SetVariant(unsigned variant);

BANISHED_RENDER_IMPL_END
}  // namespace LightTerrainBackend
