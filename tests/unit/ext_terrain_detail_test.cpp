// ============================================================================
// tests/unit/ext_terrain_detail_test.cpp -- ext.terrain_lod's levels and seams, ext.light_terrain's flags
// ============================================================================
#include "unit.h"
#include "ext/terrain_detail/terrain_detail_rules.h"

#include <cstdint>
#include <vector>

namespace {

using namespace Ext::TerrainDetail;

constexpr int kCells = 32;

}  // namespace

UNIT_TEST(ext_terrain_detail_flat_and_tilted_ground_has_no_error) {
    const Errors flat = MeasureChunk(kCells, [](int, int) { return 1.5f; });
    CHECK(flat.at[1] == 0.0f);
    CHECK(flat.at[2] == 0.0f);
    CHECK(flat.low == 1.5f);
    CHECK(flat.high == 1.5f);
    const Errors tilted = MeasureChunk(kCells, [](int x, int y) {
        return 0.25f * static_cast<float>(x) - 0.5f * static_cast<float>(y);
    });
    CHECK(tilted.at[2] < 1e-4f);
}

UNIT_TEST(ext_terrain_detail_a_bump_counts_at_its_height) {
    // One vertex the coarser grids do not have stands up by 0.5.
    const Errors e = MeasureChunk(kCells, [](int x, int y) { return x == 5 && y == 7 ? 0.5f : 0.0f; });
    CHECK(e.at[1] >= 0.5f);
    CHECK(e.at[2] >= e.at[1]);
    CHECK(LevelFor(e, 10.0f, 600.0f, false) == 0);
    CHECK(LevelFor(e, 1.0e6f, 600.0f, false) == kLevels - 1);
    CHECK(LevelFor(e, 1.0e6f, 600.0f, true) == 0);   // a road lies on it
}

UNIT_TEST(ext_terrain_detail_neighbours_differ_by_one_level) {
    std::vector<uint8_t> levels(25, 2);
    levels[12] = 0;
    Relax(levels.data(), 5);
    CHECK(levels[12] == 0);
    CHECK(levels[11] == 1);
    CHECK(levels[7] == 1);
    CHECK(levels[6] == 2);
    CHECK(levels[10] == 2);
    CHECK(StitchOf(levels.data(), 5, 2, 2) == (kLowX | kHighX | kLowY | kHighY));
    CHECK(StitchOf(levels.data(), 5, 1, 2) == (kLowX | kLowY | kHighY));
    CHECK(StitchOf(levels.data(), 5, 0, 0) == 0u);
}

// Every list covers the chunk once: its triangles all wind the game's way and their areas add up to it, and a
// stitched side has only the vertices of the coarser neighbour.
UNIT_TEST(ext_terrain_detail_index_lists_cover_the_chunk) {
    for (int level = 0; level < kLevels; ++level) {
        for (unsigned stitch = 0; stitch < 16; ++stitch) {
            if (level == kLevels - 1 && stitch != 0) continue;
            std::vector<uint16_t> list;
            FillLevel(kCells, level, stitch, 0, list);
            CHECK(list.size() % 3 == 0);
            if (stitch == 0) {
                const size_t side = static_cast<size_t>(kCells >> level);
                CHECK(list.size() == side * side * 6);
            }
            int twiceArea = 0;
            bool sameWay = true;
            for (size_t i = 0; i + 2 < list.size(); i += 3) {
                int x[3];
                int y[3];
                for (size_t k = 0; k < 3; ++k) {
                    x[k] = list[i + k] % (kCells + 1);
                    y[k] = list[i + k] / (kCells + 1);
                }
                const int area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
                if (area >= 0) sameWay = false;
                twiceArea -= area;
            }
            CHECK(sameWay);
            CHECK(twiceArea == 2 * kCells * kCells);
            const int coarse = 2 << level;
            bool shared = true;
            for (const uint16_t v : list) {
                const int x = v % (kCells + 1);
                const int y = v / (kCells + 1);
                if (x == 0 && (stitch & kLowX) != 0 && y % coarse != 0) shared = false;
                if (x == kCells && (stitch & kHighX) != 0 && y % coarse != 0) shared = false;
                if (y == 0 && (stitch & kLowY) != 0 && x % coarse != 0) shared = false;
                if (y == kCells && (stitch & kHighY) != 0 && x % coarse != 0) shared = false;
            }
            CHECK(shared);
        }
    }
}

UNIT_TEST(ext_terrain_detail_flags_see_one_texel_past_the_chunk) {
    constexpr int kDim = 64;
    std::vector<uint8_t> bytes(static_cast<size_t>(kDim * kDim * 4), 0);
    CHECK(FlagsOf(bytes.data(), kDim, 0, 0, kCells) == 0);
    bytes[(5 * kDim + 32) * 4 + 1] = 8;   // too faint to see
    CHECK(FlagsOf(bytes.data(), kDim, 32, 0, kCells) == 0);
    bytes[(5 * kDim + 32) * 4 + 1] = 9;   // cliff in the first column of the second chunk
    CHECK(FlagsOf(bytes.data(), kDim, 0, 0, kCells) == kHasCliff);
    CHECK(FlagsOf(bytes.data(), kDim, 32, 0, kCells) == kHasCliff);
    CHECK(FlagsOf(bytes.data(), kDim, 0, 32, kCells) == 0);
    bytes[(40 * kDim + 10) * 4 + 3] = 9;
    CHECK(FlagsOf(bytes.data(), kDim, 0, 32, kCells) == kHasSnow);
}

UNIT_TEST(ext_terrain_detail_the_limit_grows_with_the_distance) {
    CHECK(MaxPixels(10.0f) == kNearPixels);
    CHECK(MaxPixels(kNearDistance) == kNearPixels);
    CHECK(MaxPixels(1000.0f) == kMostPixels);
    Errors bumpy;   // the median chunk of a game's map
    bumpy.at[1] = 0.6f;
    bumpy.at[2] = 1.4f;
    bumpy.at[3] = 2.7f;
    CHECK(LevelFor(bumpy, 40.0f, 544.0f, false) == 0);
    CHECK(LevelFor(bumpy, 90.0f, 544.0f, false) == 1);
    CHECK(LevelFor(bumpy, 140.0f, 544.0f, false) == 2);
    CHECK(LevelFor(bumpy, 140.0f, 544.0f, true) == 0);
}
