#pragma once
// ============================================================================
// src/ext/water_cull/water_cull_math.h -- ext.water_cull's boxes (pure, unit-tested)
// ============================================================================
// NOT RETAIL (docs/VITA_LIMITS.md). A water range is one river or one lake; a river crosses the whole map,
// so its one box would be in view nearly always. The range's triangles come in order along the river (or
// row by row over a lake), so a box per kTrianglesPerBox of them follows the water closely.

#include <cstdint>
#include <vector>

namespace Ext {
namespace WaterCull {

constexpr int32_t kTrianglesPerBox = 64;
// water_contour_mesh.cpp: position = tile * 48, height * 256.
constexpr float kPosScale = 48.0f;
constexpr float kHeightScale = 256.0f;
// World units added on every side: ext.better_water's bank offsets and the vertices' rounding.
constexpr float kPad = 2.0f;

struct WaterBox {
    float min[3];
    float max[3];
};

// The boxes of one range, appended to `out`: `positions` is the mesh's first vertex, one vertex every
// `strideShorts` int16 values (x, y, z first); the range draws `indexCount` indices from `indexStart`,
// each added to `vertexStart`. False (nothing appended) when an index is outside the arrays: the caller
// then draws the range untested.
inline bool AppendRangeBoxes(const int16_t* positions, int32_t strideShorts, int32_t vertexTotal,
                             const uint16_t* indices, int32_t indexTotal, int32_t indexStart, int32_t vertexStart,
                             int32_t indexCount, std::vector<WaterBox>& out) {
    if (positions == nullptr || indices == nullptr) return false;
    if (indexStart < 0 || vertexStart < 0 || indexCount < 0) return false;
    if (indexStart > indexTotal || indexCount > indexTotal - indexStart) return false;
    const size_t before = out.size();
    for (int32_t from = 0; from < indexCount; from += kTrianglesPerBox * 3) {
        int32_t to = from + kTrianglesPerBox * 3;
        if (to > indexCount) to = indexCount;
        int32_t lo[3] = { INT16_MAX, INT16_MAX, INT16_MAX };
        int32_t hi[3] = { INT16_MIN, INT16_MIN, INT16_MIN };
        for (int32_t i = from; i < to; ++i) {
            const int32_t v = vertexStart + static_cast<int32_t>(indices[indexStart + i]);
            if (v >= vertexTotal) {
                out.resize(before);
                return false;
            }
            const int16_t* p = positions + static_cast<int64_t>(v) * strideShorts;
            for (int32_t a = 0; a < 3; ++a) {
                if (p[a] < lo[a]) lo[a] = p[a];
                if (p[a] > hi[a]) hi[a] = p[a];
            }
        }
        WaterBox box;
        for (int32_t a = 0; a < 3; ++a) {
            const float scale = a == 2 ? kHeightScale : kPosScale;
            box.min[a] = static_cast<float>(lo[a]) / scale - kPad;
            box.max[a] = static_cast<float>(hi[a]) / scale + kPad;
        }
        out.push_back(box);
    }
    return true;
}

}  // namespace WaterCull
}  // namespace Ext
