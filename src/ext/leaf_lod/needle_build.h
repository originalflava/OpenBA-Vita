#pragma once
// ============================================================================
// src/ext/leaf_lod/needle_build.h -- ext.leaf_lod_pine_percent: fewer triangles for a tree with no leaf cards
// (docs/extensions/LEAF_LOD.md)
// ============================================================================
// NOT RETAIL. The pure part: tests/unit/ext_leaf_lod_test.cpp runs all of it.
//
// A pine is no canopy of cards but one closed-looking mesh, so leaf_lod_build.h has nothing to take from it.
// Here its triangles are thinned by EDGE COLLAPSE: a vertex is moved onto a neighbour, the two triangles
// between them vanish, and the rest around it stretch over the gap. Only indices change; the vertices stay
// the mesh's own, so one index buffer holds every level.
//
// THE ORDER. Always the collapse that costs least. The cost of a -> b is how far the surface moves: the
// largest distance from a, and from every vertex a already stands for, to the triangles left around b. The
// distance is taken in position and texture coordinate together (kUvWeight), so a collapse that would smear
// the picture over the branches costs too. One that would turn a triangle over is not done.
//
// THE CAP. No collapse past Limits::error is done, whatever share was asked for.
// ============================================================================

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Ext {
namespace LeafLod {

constexpr int   kUvAt     = 8;      // the two int16 texture coordinates' offset in the rigid vertex (/ 512)
constexpr float kUvWeight = 1.5f;   // mesh units one whole texture counts as

struct NeedleLimits {
    float share = 0.45f;   // the share of the triangles the last level keeps
    float error = 0.16f;   // THE CAP, in mesh units (a grown pine is about 8 high)
};

// One level's place in Needles::indices.
struct NeedleLevel {
    int32_t startIndex = 0;
    int32_t indexCount = 0;
};

struct Needles {
    std::vector<uint16_t>    indices;   // the levels, one after another (relative to the list's baseVertex)
    std::vector<NeedleLevel> levels;    // evenly spaced from the mesh's own count to the share's; equal ones share a place
    int32_t before = 0;                 // triangles of the mesh's own list
    int32_t after  = 0;                 // ...and of the last level
};

// The levels of one list: `vertices` starts at the list's base vertex and holds `vertexCount` rigid vertices.
// Empty when the list is not triangles over those vertices.
Needles ThinNeedles(const uint8_t* vertices, int32_t vertexCount, const uint16_t* indices, int32_t indexCount,
                    const NeedleLimits& limits, int levels);

}  // namespace LeafLod
}  // namespace Ext
