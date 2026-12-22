#pragma once
// ============================================================================
// src/ext/terrain_detail/terrain_detail.h -- ext.terrain_lod and ext.light_terrain (class A)
// ============================================================================
// NOT RETAIL. docs/VITA_LIMITS.md; the pure rules are terrain_detail_rules.h.
//
// Two rows about the chunks of ground, both live and both on top of ext.terrain_batch's run draw
// (terrain_batch.cpp DrawRun), which hands its run here while either is on:
//
//   terrain_lod     a chunk whose coarser mesh lies within a pixel of the full one draws a quarter or a
//                   sixteenth of the triangles, from the same vertices.
//   light_terrain   a chunk that cannot show cliff or snow is drawn by a copy of the ground's pixel program
//                   that does not read those pictures (src/render/common/light_terrain/); chunks of cliff far
//                   away read one cliff picture instead of three.
//
// The run is cut where the answer changes: one draw call per piece.
//
// Threads: Forget / MeshBuilt / ChunkChanged on the thread that builds the mesh; Draw on the drawing thread.
// ============================================================================

#include <cstdint>

class WorldGeometry;
namespace Graphics { class Camera; }
namespace Video { class Context; class IndexBuffer; }

namespace Ext {
namespace TerrainDetail {

// Either row is on.
bool Enabled();

// Draws chunks (row, col .. col + len - 1). The height image and the vertex buffer are bound; `runs` is
// terrain_batch's buffer (the full mesh's list repeated per chunk). False: nothing drawn (the caller draws).
bool Draw(const WorldGeometry& geo, Video::Context& context, const Graphics::Camera& camera, int32_t row, int32_t col,
          int32_t len, const Video::IndexBuffer* runs);

// The mesh was built (again): what is known of its chunks is measured again at the next draw.
void MeshBuilt(const WorldGeometry& geo);
// One chunk's heights changed (WorldGeometry::RebuildDirtyChunks).
void ChunkChanged(const WorldGeometry& geo, int32_t chunk);
// The device's half of the index lists goes (the device was lost) / the geometry goes.
void OnVideoError();
void Forget(const WorldGeometry& geo);

}  // namespace TerrainDetail
}  // namespace Ext
