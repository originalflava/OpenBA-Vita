#pragma once
// ============================================================================
// src/ext/place_marks/place_marks_math.h -- ext.place_marks' lines (pure, unit-tested)
// ============================================================================
// NOT RETAIL. From the tiles of one of the game's placement overlays: a border around every tile in its colour,
// a stronger one around the whole, brackets at the outside corners and an arrow at the door. Positions are in tiles
// from the map's corner; a tile is one world unit. The lines are the overlay renderer's own triangles.

#include "ext/show_grid/show_grid_math.h"   // LineVertex, kSolidU / V

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Ext {
namespace PlaceMarks {

struct Tile {
    int32_t col = 0;
    int32_t row = 0;
    bool blocked = false;
    bool door = false;   // one of the building's own road tiles
};

constexpr uint32_t kFree = 0xffb4ffb4u;
constexpr uint32_t kBlocked = 0xffff5a46u;
constexpr uint32_t kBracket = 0xffffffffu;
constexpr float kInnerWidth = 0.05f;
constexpr float kOuterWidth = 0.12f;
constexpr float kBracketWidth = 0.18f;
constexpr float kBracketGap = 0.4f;         // from the outline to the brackets
constexpr int32_t kMaxTiles = 1024;         // more: the outline alone
constexpr int32_t kMaxBox = 256 * 256;      // more: nothing

struct Request {
    float reach = 0.0f;       // the brackets stand at least this far from the middle (a fingertip over it), in tiles
    bool brackets = true;     // around all the tiles
    bool aroundEnd = false;   // around one tile alone: a path's end
    int32_t endCol = 0;
    int32_t endRow = 0;
};

namespace detail {

template <class Height>
class Lines {
public:
    Lines(std::vector<ShowGrid::LineVertex>& out, float origin, Height height)
        : _out(out), _origin(origin), _height(height) {}

    void Quad(const float (&x)[4], const float (&y)[4], uint32_t color) {
        Triangle({ x[0], x[1], x[2] }, { y[0], y[1], y[2] }, color);
        Triangle({ x[0], x[2], x[3] }, { y[0], y[2], y[3] }, color);
    }

    // Wound as the game's own tiles are (clockwise in the map's axes): the overlay's state culls the other side.
    void Triangle(const float (&x)[3], const float (&y)[3], uint32_t color) {
        const bool clockwise = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]) < 0.0f;
        Vertex(x[0], y[0], color);
        Vertex(x[clockwise ? 1 : 2], y[clockwise ? 1 : 2], color);
        Vertex(x[clockwise ? 2 : 1], y[clockwise ? 2 : 1], color);
    }

    // A strip along an axis, longer by half its width at both ends, so two of them close a corner.
    void Strip(float x0, float y0, float x1, float y1, float width, uint32_t color) {
        const float h = width * 0.5f;
        const float left = std::min(x0, x1) - h;
        const float right = std::max(x0, x1) + h;
        const float low = std::min(y0, y1) - h;
        const float high = std::max(y0, y1) + h;
        Quad({ left, right, right, left }, { low, low, high, high }, color);
    }

private:
    void Vertex(float x, float y, uint32_t color) {
        ShowGrid::LineVertex v;
        v.x = x + _origin;
        v.y = y + _origin;
        v.z = _height(x, y) + ShowGrid::kLift;
        v.u = ShowGrid::kSolidU;
        v.v = ShowGrid::kSolidV;
        v.color = color;
        _out.push_back(v);
    }

    std::vector<ShowGrid::LineVertex>& _out;
    float _origin;
    Height _height;
};

}  // namespace detail

// `height(x, y)`: the ground at a place of the map, in tiles from its corner. `origin`: that corner in the world.
template <class Height>
void Build(const std::vector<Tile>& tiles, const Request& request, float origin, Height height,
           std::vector<ShowGrid::LineVertex>& out) {
    out.clear();
    if (tiles.empty()) return;
    int32_t col0 = tiles[0].col;
    int32_t col1 = col0;
    int32_t row0 = tiles[0].row;
    int32_t row1 = row0;
    bool blocked = false;
    for (const Tile& t : tiles) {
        col0 = std::min(col0, t.col);
        col1 = std::max(col1, t.col);
        row0 = std::min(row0, t.row);
        row1 = std::max(row1, t.row);
        blocked = blocked || t.blocked;
    }
    const int32_t cols = col1 - col0 + 1;
    const int32_t rows = row1 - row0 + 1;
    if (static_cast<int64_t>(cols) * rows > kMaxBox) return;
    detail::Lines<Height> lines(out, origin, height);

    enum : uint8_t { kNone, kOpen, kShut };
    static std::vector<uint8_t> box;
    box.assign(static_cast<size_t>(cols) * rows, kNone);
    for (const Tile& t : tiles) box[static_cast<size_t>(t.row - row0) * cols + (t.col - col0)] = t.blocked ? kShut : kOpen;
    const auto at = [&](int32_t c, int32_t r) -> uint8_t {
        if (c < 0 || r < 0 || c >= cols || r >= rows) return kNone;
        return box[static_cast<size_t>(r) * cols + c];
    };
    const bool inner = static_cast<int32_t>(tiles.size()) <= kMaxTiles;
    // The edge between two tiles is drawn once; a blocked one gives it its colour.
    const auto edge = [&](uint8_t a, uint8_t b, float x0, float y0, float x1, float y1) {
        if (a == kNone && b == kNone) return;
        const bool outer = a == kNone || b == kNone;
        if (!outer && !inner) return;
        const uint32_t color = a == kShut || b == kShut ? kBlocked : kFree;
        lines.Strip(x0, y0, x1, y1, outer ? kOuterWidth : kInnerWidth, color);
    };
    for (int32_t r = 0; r <= rows; ++r) {
        for (int32_t c = 0; c <= cols; ++c) {
            const float x = static_cast<float>(col0 + c);
            const float y = static_cast<float>(row0 + r);
            edge(at(c, r), at(c - 1, r), x, y, x, y + 1.0f);
            edge(at(c, r), at(c, r - 1), x, y, x + 1.0f, y);
        }
    }

    // The door: an arrow from the building over its road tiles, pointing out.
    float doorX = 0.0f;
    float doorY = 0.0f;
    float houseX = 0.0f;
    float houseY = 0.0f;
    int32_t doors = 0;
    for (const Tile& t : tiles) {
        const float x = static_cast<float>(t.col) + 0.5f;
        const float y = static_cast<float>(t.row) + 0.5f;
        (t.door ? doorX : houseX) += x;
        (t.door ? doorY : houseY) += y;
        doors += t.door ? 1 : 0;
    }
    const int32_t rest = static_cast<int32_t>(tiles.size()) - doors;
    if (doors > 0 && rest > 0) {
        doorX /= static_cast<float>(doors);
        doorY /= static_cast<float>(doors);
        const float dx = doorX - houseX / static_cast<float>(rest);
        const float dy = doorY - houseY / static_cast<float>(rest);
        const bool sideways = std::abs(dx) > std::abs(dy);
        const float ox = sideways ? (dx > 0.0f ? 1.0f : -1.0f) : 0.0f;
        const float oy = sideways ? 0.0f : (dy > 0.0f ? 1.0f : -1.0f);
        const float bx = doorX + ox * 0.6f;
        const float by = doorY + oy * 0.6f;
        lines.Triangle({ bx - oy * 0.7f, bx + oy * 0.7f, bx + ox * 1.0f }, { by - ox * 0.7f, by + ox * 0.7f, by + oy * 1.0f },
                       kBracket);
    }

    if (!request.brackets) return;
    float left = static_cast<float>(col0);
    float right = static_cast<float>(col1 + 1);
    float low = static_cast<float>(row0);
    float high = static_cast<float>(row1 + 1);
    if (request.aroundEnd) {
        left = static_cast<float>(request.endCol);
        right = left + 1.0f;
        low = static_cast<float>(request.endRow);
        high = low + 1.0f;
    }
    const float midX = (left + right) * 0.5f;
    const float midY = (low + high) * 0.5f;
    const float halfX = std::max((right - left) * 0.5f + kBracketGap, request.reach);
    const float halfY = std::max((high - low) * 0.5f + kBracketGap, request.reach);
    const float leg = std::clamp(std::min(halfX, halfY) * 0.5f, 0.5f, 2.0f);
    const uint32_t color = blocked ? kBlocked : kBracket;
    for (const float sx : { -1.0f, 1.0f }) {
        for (const float sy : { -1.0f, 1.0f }) {
            const float x = midX + sx * halfX;
            const float y = midY + sy * halfY;
            lines.Strip(x, y, x - sx * leg, y, kBracketWidth, color);
            lines.Strip(x, y, x, y - sy * leg, kBracketWidth, color);
        }
    }
}

}  // namespace PlaceMarks
}  // namespace Ext
