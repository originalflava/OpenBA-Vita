// ============================================================================
// src/ext/lod_distance/lod_distance.cpp -- NOT RETAIL. ext.lod_distance (lod_distance.h has the contract)
// ============================================================================

#include "ext/lod_distance/lod_distance.h"

#include "ext/registry.h"
#include "graphics/Mesh.h"   // Graphics::MeshInstance::_extLodDistanceSq

#include <cstdio>

namespace Ext {
namespace LodDistance {

void Sync() {
    const float scale = Ext().lod_distance ? DistanceSqScale(Val().lod_distance_percent) : 1.0f;
    if (scale == ::Graphics::MeshInstance::_extLodDistanceSq) return;
    ::Graphics::MeshInstance::_extLodDistanceSq = scale;
    std::fprintf(stderr, "[LodDistance] detail levels switch at %d%% of retail's distances\n",
                 Ext().lod_distance ? Val().lod_distance_percent : 100);
}

}  // namespace LodDistance
}  // namespace Ext
