// ============================================================================
// tests/unit/ext_water_cull_test.cpp -- ext.water_cull's row and the boxes of a water range
// ============================================================================
// The registry row (class A, OFF by default) and src/ext/water_cull/water_cull_math.h: a box per
// kTrianglesPerBox triangles that holds every vertex they use, in world units. The frustum test itself is
// the engine's (frustum_cull tests).
// ============================================================================
#include "unit.h"
#include "ext/registry.h"
#include "ext/water_cull/water_cull_math.h"

#include <cstdint>
#include <vector>

using Ext::WaterCull::AppendRangeBoxes;
using Ext::WaterCull::kPad;
using Ext::WaterCull::kTrianglesPerBox;
using Ext::WaterCull::WaterBox;

namespace {

// A strip along x, one tile a quad, 2 tiles wide, after `lead` vertices of another range.
struct Strip {
    std::vector<int16_t> positions;   // x, y, z, 0
    std::vector<uint16_t> indices;
    int32_t vertices = 0;
};

void Vertex(Strip& s, float x, float y) {
    s.positions.push_back(static_cast<int16_t>(x * 48.0f));
    s.positions.push_back(static_cast<int16_t>(y * 48.0f));
    s.positions.push_back(-192);   // the water's height, -0.75
    s.positions.push_back(0);
    ++s.vertices;
}

Strip MakeStrip(int32_t quads, int32_t lead) {
    Strip s;
    for (int32_t i = 0; i < lead; ++i) Vertex(s, -300.0f, -300.0f);
    for (int32_t i = 0; i <= quads; ++i) {
        Vertex(s, static_cast<float>(i), 0.0f);
        Vertex(s, static_cast<float>(i), 2.0f);
    }
    for (int32_t i = 0; i < quads; ++i) {
        const uint16_t a = static_cast<uint16_t>(i * 2);
        const uint16_t quad[6] = { a, static_cast<uint16_t>(a + 1), static_cast<uint16_t>(a + 3),
                                   a, static_cast<uint16_t>(a + 3), static_cast<uint16_t>(a + 2) };
        s.indices.insert(s.indices.end(), quad, quad + 6);
    }
    return s;
}

}  // namespace

UNIT_TEST(ext_water_cull_registry_row) {
    const Ext::Entry* e = Ext::FindEntry("water_cull");
    CHECK(e != nullptr);
    if (e == nullptr) return;
    CHECK(e->tier == Ext::Tier::Extension);
    CHECK(e->cls == Ext::Class::A);
    CHECK(!e->defaultOn);
    CHECK(e->formatVersion == 0);
}

UNIT_TEST(ext_water_cull_boxes_follow_the_river) {
    const int32_t quads = 100;   // 200 triangles
    const Strip s = MakeStrip(quads, 3);
    std::vector<WaterBox> boxes;
    CHECK(AppendRangeBoxes(s.positions.data(), 4, s.vertices, s.indices.data(),
                           static_cast<int32_t>(s.indices.size()), 0, 3, quads * 6, boxes));
    CHECK(boxes.size() == 4);   // 64 + 64 + 64 + 8 triangles
    if (boxes.size() != 4) return;
    const float tilesPerBox = static_cast<float>(kTrianglesPerBox / 2);
    for (size_t i = 0; i < boxes.size(); ++i) {
        const float from = static_cast<float>(i) * tilesPerBox;
        const float to = i == 3 ? 100.0f : from + tilesPerBox;
        CHECK(boxes[i].min[0] == from - kPad);
        CHECK(boxes[i].max[0] == to + kPad);
        CHECK(boxes[i].min[1] == 0.0f - kPad);
        CHECK(boxes[i].max[1] == 2.0f + kPad);
        CHECK(boxes[i].min[2] == -0.75f - kPad);
        CHECK(boxes[i].max[2] == -0.75f + kPad);
    }
}

UNIT_TEST(ext_water_cull_bad_range_makes_no_box) {
    const Strip s = MakeStrip(10, 0);
    const int32_t indexTotal = static_cast<int32_t>(s.indices.size());
    std::vector<WaterBox> boxes(1);
    CHECK(!AppendRangeBoxes(s.positions.data(), 4, s.vertices, s.indices.data(), indexTotal, 0, 5, 60, boxes));
    CHECK(!AppendRangeBoxes(s.positions.data(), 4, s.vertices, s.indices.data(), indexTotal, 6, 0, 60, boxes));
    CHECK(!AppendRangeBoxes(s.positions.data(), 4, s.vertices, s.indices.data(), indexTotal, -1, 0, 6, boxes));
    CHECK(!AppendRangeBoxes(nullptr, 4, 0, nullptr, 0, 0, 0, 0, boxes));
    CHECK(boxes.size() == 1);   // nothing appended
    // An empty range is fine and has no box: never visible.
    CHECK(AppendRangeBoxes(s.positions.data(), 4, s.vertices, s.indices.data(), indexTotal, 0, 0, 0, boxes));
    CHECK(boxes.size() == 1);
}
