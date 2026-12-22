// ============================================================================
// src/ext/simple_water/simple_water.cpp -- simple_water.h
// ============================================================================
#include "ext/simple_water/simple_water.h"

#include "ext/registry.h"
#include "simple_water/simple_water_backend.h"

namespace Ext {
namespace SimpleWater {

bool SkipFrameCopy() {
    const bool on = Ext().simple_water && !Ext().better_water && !Ext().winter_ice;
    return SimpleWaterBackend::BeginWater(on);
}

}  // namespace SimpleWater
}  // namespace Ext
