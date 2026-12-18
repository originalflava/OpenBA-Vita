#pragma once
// ============================================================================
// src/ext/lod_distance/lod_distance.h -- ext.lod_distance (class A, live, default OFF)
// ============================================================================
// NOT RETAIL (docs/VITA_LIMITS.md). Retail picks a mesh's detail level by comparing the camera's distance
// to the instance with each level's switch distance (MeshInstance::AddDrawItems). With the row on, those
// distances are ext.lod_distance_percent of retail's, so buildings, trees and props take their lighter
// levels nearer the camera: fewer triangles a frame on a GPU that is short of them (the Vita's main
// view drew ~222k triangles at 10-13 fps). Every pass uses the same scale (the view, the sun map, the
// reflection). Class A: nothing is saved, live. Off by default; the Vita's first run turns it on at 50
// (src/platform/vita/launch_vita.cpp). Under the faithful profile the row is off: retail's distances.

#include <cstdint>

namespace Ext {
namespace LodDistance {

// (percent / 100)^2, the squared scale the seam applies: 1 at 100 (retail's), clamped to 25..100.
// Inline: the unit test checks it without the engine.
inline float DistanceSqScale(int32_t percent) {
    if (percent < 25) percent = 25;
    if (percent > 100) percent = 100;
    const float share = static_cast<float>(percent) / 100.0f;
    return share * share;
}

// Sets Graphics::MeshInstance::_extLodDistanceSq from the row and ext.lod_distance_percent (1 while the
// row is off). Boot (registry_boot.cpp, after InitFromSettings) and every toggle (SetAndRecord,
// SetValueAndRecord). Main thread.
void Sync();

}  // namespace LodDistance
}  // namespace Ext
