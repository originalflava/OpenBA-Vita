#pragma once
// ============================================================================
// src/ext/terrain_detail/terrain_detail_rules.h -- the pure parts of ext.terrain_lod and ext.light_terrain
// ============================================================================
// NOT RETAIL. docs/VITA_LIMITS.md. Standard C++ only: tests/unit/ext_terrain_detail_test.cpp includes this
// alone.
//
// THE LEVELS (ext.terrain_lod). A chunk of ground is 32 x 32 cells. Level 0 is the game's own mesh, level 1
// uses every 2nd vertex, level 2 every 4th, level 3 every 8th: other index lists over the same vertices, so
// what is kept stays where it was. A chunk's error at a level is how far the coarser surface lies from the full
// one; it takes the coarsest level whose error is under MaxPixels on screen, at any zoom.
//
// THE SEAMS. Neighbours differ by at most one level (Relax), and a chunk beside a coarser one drops the
// vertices of that side the neighbour does not have (the stitch bits): both sides then share every edge and
// no crack can open.
//
// THE FLAGS (ext.light_terrain). What of the ground's picture a chunk can show, from its blend bytes
// (Game/worldgen_cells.cpp): kHasCliff, kHasSnow.
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Ext {
namespace TerrainDetail {

constexpr int kLevels = 4;   // 0 = the game's mesh

// The side bits of a stitch mask: the neighbour on that side is one level coarser.
enum : unsigned { kLowX = 1u, kHighX = 2u, kLowY = 4u, kHighY = 8u };

enum : uint8_t { kHasCliff = 1u, kHasSnow = 2u };

// The most a chunk's surface may move on screen, in pixels of the 544-line picture. The game's ground is bumpy
// (the median chunk's worst vertex moves 0.6 units at level 1, 1.4 at level 2), so a limit near one pixel never
// thins any of it; but a far bump is small beside the trees on it, and roads and decals keep the full surface.
constexpr float kNearPixels = 1.5f;       // up to kNearDistance...
constexpr float kNearDistance = 45.0f;
constexpr float kPixelsPerUnit = 0.1f;    // ...growing by this
constexpr float kMostPixels = 6.0f;       // ...to this
inline float MaxPixels(float distance) {
    return std::min(kMostPixels, kNearPixels + std::max(0.0f, distance - kNearDistance) * kPixelsPerUnit);
}
// Under a road or a decal, whose own mesh lies on the full surface: world units the ground may move.
constexpr float kMaxUnderDecal = 0.02f;
// How much a changed slope (shading) counts as a moved surface, per cell of the level's step.
constexpr float kSlopeWeight = 0.10f;

struct Errors {
    float at[kLevels] = {};                     // world units; never falls with the level
    float low  = 0.0f;                          // the chunk's lowest and highest ground
    float high = 0.0f;
};

// One chunk's errors. `height(x, y)` is the height in world units at a vertex of the chunk, x and y from -1 to
// `cells` + 1 (one past each side, for the slopes).
template <class HeightFn>
Errors MeasureChunk(int cells, HeightFn height) {
    // The heights and the two slopes of the chunk's vertices, read once.
    const size_t row = static_cast<size_t>(cells) + 1;
    std::vector<float> heights(row * row);
    std::vector<float> slopesX(row * row);
    std::vector<float> slopesY(row * row);
    Errors e;
    e.low = e.high = height(0, 0);
    for (int y = 0; y <= cells; ++y) {
        for (int x = 0; x <= cells; ++x) {
            const float h = height(x, y);
            const size_t at = static_cast<size_t>(y) * row + static_cast<size_t>(x);
            heights[at] = h;
            slopesX[at] = (height(x + 1, y) - height(x - 1, y)) * 0.5f;
            slopesY[at] = (height(x, y + 1) - height(x, y - 1)) * 0.5f;
            e.low  = std::min(e.low, h);
            e.high = std::max(e.high, h);
        }
    }
    auto in = [row](const std::vector<float>& values) {
        return [&values, row](int x, int y) {
            return values[static_cast<size_t>(y) * row + static_cast<size_t>(x)];
        };
    };
    const auto full   = in(heights);
    const auto slopeX = in(slopesX);
    const auto slopeY = in(slopesY);
    for (int level = 1; level < kLevels; ++level) {
        const int step = 1 << level;
        float worst = 0.0f;
        float worstSlope = 0.0f;
        for (int y = 0; y <= cells; ++y) {
            for (int x = 0; x <= cells; ++x) {
                const int fx = x % step;
                const int fy = y % step;
                if (fx == 0 && fy == 0) continue;
                const int x0 = std::min(x - fx, cells - step);
                const int y0 = std::min(y - fy, cells - step);
                const float u = static_cast<float>(x - x0) / static_cast<float>(step);
                const float v = static_cast<float>(y - y0) / static_cast<float>(step);
                const bool falling = (((x0 + y0) / step) & 1) == 0;
                // The coarse cell's two triangles (FillLevel), at (u, v).
                auto coarse = [&](auto value) {
                    const float tl = value(x0, y0);
                    const float tr = value(x0 + step, y0);
                    const float bl = value(x0, y0 + step);
                    const float br = value(x0 + step, y0 + step);
                    if (falling) {
                        if (u + v <= 1.0f) return tl + (tr - tl) * u + (bl - tl) * v;
                        return br + (bl - br) * (1.0f - u) + (tr - br) * (1.0f - v);
                    }
                    if (u >= v) return tl + (tr - tl) * u + (br - tr) * v;
                    return tl + (bl - tl) * v + (br - bl) * u;
                };
                worst      = std::max(worst, std::fabs(coarse(full) - full(x, y)));
                worstSlope = std::max(worstSlope, std::fabs(coarse(slopeX) - slopeX(x, y)));
                worstSlope = std::max(worstSlope, std::fabs(coarse(slopeY) - slopeY(x, y)));
            }
        }
        const float shading = worstSlope * kSlopeWeight * static_cast<float>(step);
        e.at[level] = std::max(e.at[level - 1], std::max(worst, shading));
    }
    return e;
}

// The coarsest level whose error stays under MaxPixels at `distance`; `focal` is the pixels a unit covers at
// distance 1. `under` true: a road or a decal lies on the chunk.
inline int LevelFor(const Errors& e, float distance, float focal, bool under) {
    if (distance < 1.0f) distance = 1.0f;
    for (int level = kLevels - 1; level > 0; --level) {
        if (e.at[level] * focal > MaxPixels(distance) * distance) continue;
        if (under && e.at[level] > kMaxUnderDecal) continue;
        return level;
    }
    return 0;
}

// Lowers levels until neighbours differ by at most one. `levels` is side x side, row by row.
inline void Relax(uint8_t* levels, int side) {
    bool changed = true;
    while (changed) {
        changed = false;
        for (int y = 0; y < side; ++y) {
            for (int x = 0; x < side; ++x) {
                uint8_t& own = levels[y * side + x];
                int least = own;
                if (x > 0) least = std::min(least, levels[y * side + x - 1] + 1);
                if (x + 1 < side) least = std::min(least, levels[y * side + x + 1] + 1);
                if (y > 0) least = std::min(least, levels[(y - 1) * side + x] + 1);
                if (y + 1 < side) least = std::min(least, levels[(y + 1) * side + x] + 1);
                if (least == own) continue;
                own = static_cast<uint8_t>(least);
                changed = true;
            }
        }
    }
}

// The sides of chunk (x, y) whose neighbour is coarser.
inline unsigned StitchOf(const uint8_t* levels, int side, int x, int y) {
    const uint8_t own = levels[y * side + x];
    unsigned mask = 0;
    if (x > 0 && levels[y * side + x - 1] > own) mask |= kLowX;
    if (x + 1 < side && levels[y * side + x + 1] > own) mask |= kHighX;
    if (y > 0 && levels[(y - 1) * side + x] > own) mask |= kLowY;
    if (y + 1 < side && levels[(y + 1) * side + x] > own) mask |= kHighY;
    return mask;
}

// Appends the index list of one chunk at `level` with `stitch`, vertex ids `row * (cells + 1) + column +
// offset`: the game's own winding and checkerboard of diagonals (serialize_heightmap_mesh.cpp) on the coarser
// grid. A triangle the stitching flattens is left out.
inline void FillLevel(int cells, int level, unsigned stitch, int offset, std::vector<uint16_t>& out) {
    const int step = 1 << level;
    auto vertex = [&](int x, int y) {
        // A vertex the coarser neighbour does not have moves to the one before it.
        const bool sideY = (y == 0 && (stitch & kLowY) != 0) || (y == cells && (stitch & kHighY) != 0);
        const bool sideX = (x == 0 && (stitch & kLowX) != 0) || (x == cells && (stitch & kHighX) != 0);
        if (sideY && x % (2 * step) != 0) x -= step;
        if (sideX && y % (2 * step) != 0) y -= step;
        return static_cast<uint16_t>(y * (cells + 1) + x + offset);
    };
    auto triangle = [&](uint16_t a, uint16_t b, uint16_t c) {
        if (a == b || b == c || a == c) return;
        out.push_back(a);
        out.push_back(b);
        out.push_back(c);
    };
    for (int y = 0; y < cells; y += step) {
        for (int x = 0; x < cells; x += step) {
            const uint16_t tl = vertex(x, y);
            const uint16_t tr = vertex(x + step, y);
            const uint16_t bl = vertex(x, y + step);
            const uint16_t br = vertex(x + step, y + step);
            // Stitched on both high sides, the last cell's own diagonal would pass through its first corner.
            const bool corner = x + step == cells && y + step == cells;
            const bool turned = corner && (stitch & (kHighX | kHighY)) == (kHighX | kHighY);
            if ((((x + y) / step) & 1) == 0 && !turned) {
                triangle(tl, bl, tr);
                triangle(tr, bl, br);
            } else {
                triangle(tl, br, tr);
                triangle(tl, bl, br);
            }
        }
    }
}

// What a chunk's blend bytes can show: `bytes` is the blend picture, `dim` x `dim` texels of 4 bytes (byte 1 the
// cliff, byte 3 the snow), the chunk starts at texel (x0, y0). One texel around it is read too: the picture is
// filtered. A cliff of up to kFaintCliff (3 % of the colour) counts as none: natural ground is never quite level.
constexpr uint8_t kFaintCliff = 8;
inline uint8_t FlagsOf(const uint8_t* bytes, int dim, int x0, int y0, int cells) {
    uint8_t flags = 0;
    const int xEnd = std::min(x0 + cells + 1, dim);
    const int yEnd = std::min(y0 + cells + 1, dim);
    for (int y = std::max(y0 - 1, 0); y < yEnd; ++y) {
        for (int x = std::max(x0 - 1, 0); x < xEnd; ++x) {
            const uint8_t* texel = bytes + (static_cast<size_t>(y) * static_cast<size_t>(dim) + static_cast<size_t>(x)) * 4;
            if (texel[1] > kFaintCliff) flags |= kHasCliff;
            if (texel[3] != 0) flags |= kHasSnow;
        }
    }
    return flags;
}

}  // namespace TerrainDetail
}  // namespace Ext
