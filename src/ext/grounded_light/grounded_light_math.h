#pragma once
// ============================================================================
// src/ext/grounded_light/grounded_light_math.h -- the pure parts of ext.grounded_light (NOT RETAIL)
// ============================================================================
// grounded_light.h has the contract. Standard C++ only: tests/unit/ext_grounded_light_test.cpp.
// ============================================================================
#include <algorithm>
#include <cstdint>
#include <vector>

namespace Ext {
namespace GroundedLight {

// ---- the shade around the buildings ----

// How dark the open sky's light gets under a building's own cells, and how fast it gets there: the ground beside
// a long wall keeps about 60 % of it, one tile further 92 %.
constexpr float kDeepest = 0.75f;
constexpr float kReach = 1.7f;
// The weights a covered cell gives the cells around it, per axis, in sixteenths.
constexpr int kWeight[5] = { 1, 4, 6, 4, 1 };

// How much of its sky each cell of a map `size` cells wide loses to the buildings around it, in 256ths.
// `covered` has one byte a cell, not 0 where a building stands.
inline std::vector<uint16_t> CoverAround(const std::vector<uint8_t>& covered, int32_t size) {
    std::vector<uint16_t> cover(covered.size(), 0);
    for (int32_t row = 0; row < size; ++row) {
        for (int32_t col = 0; col < size; ++col) {
            if (covered[static_cast<size_t>(row) * static_cast<size_t>(size) + static_cast<size_t>(col)] == 0) continue;
            for (int32_t dy = -2; dy <= 2; ++dy) {
                const int32_t y = row + dy;
                if (y < 0 || y >= size) continue;
                for (int32_t dx = -2; dx <= 2; ++dx) {
                    const int32_t x = col + dx;
                    if (x < 0 || x >= size) continue;
                    uint16_t& cell = cover[static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)];
                    cell = static_cast<uint16_t>(cell + kWeight[dy + 2] * kWeight[dx + 2]);
                }
            }
        }
    }
    return cover;
}

// The ground picture's shading byte under that cover.
inline uint8_t Shaded(uint8_t byte, uint16_t cover) {
    const float share = std::min(1.0f, kReach * static_cast<float>(cover) / 256.0f);
    return static_cast<uint8_t>(static_cast<float>(byte) * (1.0f - kDeepest * share) + 0.5f);
}

// ---- the colours of the sun and the sky ----

constexpr float kWarmSun[3] = { 1.06f, 1.02f, 0.91f };
constexpr float kCoolSky[3] = { 0.93f, 0.98f, 1.09f };

// A packed 0xAARRGGBB colour with each channel times its factor.
inline uint32_t Tinted(uint32_t color, const float (&factor)[3]) {
    uint32_t out = color & 0xff000000u;
    for (int i = 0; i < 3; ++i) {
        const int shift = 16 - 8 * i;
        const float channel = static_cast<float>((color >> shift) & 0xffu) * factor[i] + 0.5f;
        out |= static_cast<uint32_t>(std::min(channel, 255.0f)) << shift;
    }
    return out;
}

}  // namespace GroundedLight
}  // namespace Ext
