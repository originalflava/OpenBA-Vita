#pragma once

#include "render_impl.h"   // BANISHED_RENDER_IMPL_BEGIN / _END (several backends in one exe)
// ============================================================================
// src/render/common/simple_water/simple_water_backend.h -- ext.simple_water's render side, as the extension sees
// it (docs/VITA_LIMITS.md)
// ============================================================================
// NOT RETAIL. Vulkan draws the water with a copy of its program (simple_water_rewrite.h) and a blend by the
// picture's own alpha; DX11 and Metal do not, and answer false: the frame is then copied as the game does.
// ============================================================================

namespace SimpleWaterBackend {
BANISHED_RENDER_IMPL_BEGIN

// Asked once a frame, before the water's first draw: `on` is what the frame wants. True when the water that
// follows is blended, so the frame need not be copied for it; false when it needs the copy.
bool BeginWater(bool on);

BANISHED_RENDER_IMPL_END
}  // namespace SimpleWaterBackend
