// ============================================================================
// src/render/metal/simple_water/simple_water.cpp -- ext.simple_water, the Metal side
// ============================================================================
// NOT RETAIL (src/render/common/simple_water/simple_water_backend.h): not supported. The frame is copied for the
// water as the game does.
// ============================================================================

#include "simple_water/simple_water_backend.h"

namespace SimpleWaterBackend {

bool BeginWater(bool on) {
    (void)on;
    return false;
}

}  // namespace SimpleWaterBackend
