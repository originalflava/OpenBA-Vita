#pragma once
// ============================================================================
// src/render/vulkan/simple_water.h -- ext.simple_water: the water program's copy and its blend, on Vulkan
// ============================================================================
// NOT RETAIL. src/render/common/simple_water/simple_water_rewrite.h makes the copy's byte code from the user's
// own program; this keeps it and gives the draw its blend.
// ============================================================================
#include "pipelines.h"

namespace VideoVulkan {
namespace SimpleWaterCopies {

// For IssueDraw, on the drawing thread: while the frame's water is the simple one and `ps` is the water's
// program, the copy, and `state` blends by the destination's alpha. Else `ps`, and `state` as it is.
const ShaderEntry* Choose(const ShaderEntry* ps, StateBlock* state);

// Device shutdown: the copies are released.
void Shutdown();

}  // namespace SimpleWaterCopies
}  // namespace VideoVulkan
