// ============================================================================
// src/render/dx11/simple_water/simple_water.cpp -- ext.simple_water, the DX11 side
// ============================================================================
// NOT RETAIL (src/render/common/simple_water/simple_water_backend.h): not supported. The frame is copied for the
// water as the game does.
// ============================================================================

#include "simple_water/simple_water_backend.h"

namespace SimpleWaterBackend {
BANISHED_RENDER_IMPL_BEGIN

bool BeginWater(bool on) {
    (void)on;
    return false;
}

BANISHED_RENDER_IMPL_END
}  // namespace SimpleWaterBackend
