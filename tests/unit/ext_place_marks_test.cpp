// ============================================================================
// tests/unit/ext_place_marks_test.cpp -- ext.place_marks' lines (place_marks_math.h)
// ============================================================================
#include "unit.h"
#include "ext/place_marks/place_marks_math.h"
#include "ext/registry.h"

#include <algorithm>
#include <vector>

using Ext::PlaceMarks::Build;
using Ext::PlaceMarks::Request;
using Ext::PlaceMarks::Tile;
using Ext::ShowGrid::LineVertex;

namespace {

float Flat(float, float) {
    return 0.0f;
}

std::vector<Tile> House() {
    std::vector<Tile> tiles;
    for (int32_t row = 0; row < 3; ++row) {
        for (int32_t col = 0; col < 2; ++col) {
            Tile t;
            t.col = 10 + col;
            t.row = 20 + row;
            t.door = row == 0;
            tiles.push_back(t);
        }
    }
    return tiles;
}

size_t Count(const std::vector<LineVertex>& v, uint32_t color) {
    return static_cast<size_t>(std::count_if(v.begin(), v.end(), [&](const LineVertex& p) { return p.color == color; }));
}

}  // namespace

UNIT_TEST(ext_place_marks_registry_row) {
    const Ext::Entry* e = Ext::FindEntry("place_marks");
    CHECK(e != nullptr);
    if (e == nullptr) return;
    CHECK(e->cls == Ext::Class::A);
    CHECK(!e->defaultOn);
}

UNIT_TEST(ext_place_marks_every_edge_once) {
    std::vector<LineVertex> out;
    Request request;
    request.brackets = false;
    std::vector<Tile> tiles = House();
    for (Tile& t : tiles) t.door = false;
    Build(tiles, request, 0.0f, Flat, out);
    CHECK(out.size() == 17u * 6u);   // 2 x 3 tiles: 3 * 3 + 2 * 4 edges
    CHECK(Count(out, Ext::PlaceMarks::kFree) == out.size());
    tiles[0].blocked = true;   // a corner tile: its own four edges
    Build(tiles, request, 0.0f, Flat, out);
    CHECK(Count(out, Ext::PlaceMarks::kBlocked) == 4u * 6u);
}

UNIT_TEST(ext_place_marks_arrow_points_out_of_the_door) {
    std::vector<LineVertex> out;
    Request request;
    request.brackets = false;
    Build(House(), request, 0.0f, Flat, out);
    CHECK(Count(out, Ext::PlaceMarks::kBracket) == 3u);
    float tip = 100.0f;
    for (const LineVertex& v : out) {
        if (v.color == Ext::PlaceMarks::kBracket) tip = std::min(tip, v.y);
    }
    CHECK(tip < 20.0f);   // past the door's row
}

UNIT_TEST(ext_place_marks_wound_as_the_game_winds_its_tiles) {
    std::vector<LineVertex> out;
    Build(House(), Request(), 0.0f, Flat, out);
    int32_t wrong = 0;
    for (size_t i = 0; i + 2 < out.size(); i += 3) {
        const LineVertex* v = &out[i];
        const float cross = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[1].y - v[0].y) * (v[2].x - v[0].x);
        if (cross >= 0.0f) ++wrong;
    }
    CHECK(wrong == 0);
}

UNIT_TEST(ext_place_marks_brackets_stand_around_a_finger) {
    std::vector<LineVertex> out;
    Request request;
    request.reach = 5.0f;
    std::vector<Tile> tiles(1);
    Build(tiles, request, 0.0f, Flat, out);
    float left = 0.0f;
    float right = 0.0f;
    for (const LineVertex& v : out) {
        left = std::min(left, v.x);
        right = std::max(right, v.x);
    }
    CHECK(left < -4.5f);
    CHECK(right > 5.5f);
}

UNIT_TEST(ext_place_marks_large_area_keeps_its_outline_alone) {
    std::vector<LineVertex> out;
    Request request;
    request.brackets = false;
    std::vector<Tile> tiles;
    for (int32_t i = 0; i < 40 * 40; ++i) {
        Tile t;
        t.col = i % 40;
        t.row = i / 40;
        tiles.push_back(t);
    }
    Build(tiles, request, 0.0f, Flat, out);
    CHECK(out.size() == 160u * 6u);
}
