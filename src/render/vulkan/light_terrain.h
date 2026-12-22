#pragma once
// ============================================================================
// src/render/vulkan/light_terrain.h -- ext.light_terrain: the ground program's copies, on Vulkan
// ============================================================================
// NOT RETAIL. src/render/common/light_terrain/light_terrain_rewrite.h makes the copies' byte code from the
// user's own program; this keeps them, one set per bound program, made the first time a draw asks.
// ============================================================================
#include "pipelines.h"

namespace VideoVulkan {
namespace LightTerrainCopies {

// The entry IssueDraw uses for `ps`: the copy the thread's SetVariant asks for, or `ps` itself (variant 0, a
// program that is not the ground's, a copy that could not be made). The copy lives until Shutdown.
const ShaderEntry* Choose(const ShaderEntry* ps);

// Device shutdown: every copy is released.
void Shutdown();

}  // namespace LightTerrainCopies
}  // namespace VideoVulkan
