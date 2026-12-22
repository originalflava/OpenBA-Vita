#pragma once
// ============================================================================
// src/ext/place_snap/place_snap_math.h -- where a building in hand wants to stand (pure, unit-tested)
// ============================================================================
// NOT RETAIL. The building is tried on the tiles around the cursor and in its four turns. A place is worth more when
// the door stands at a road and when a side stands against another building, and less the further it is from the
// cursor. The best place the game allows wins; with nothing near, the building stays under the cursor.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace Ext {
namespace PlaceSnap {

struct Footprint {
    int32_t width = 1;      // unturned
    int32_t height = 1;
    std::string cells;      // MapDescription::_footprint: rows of `width` and a line end; '.' = the door's own road
};

struct Spot {
    int32_t col = 0;        // the tile under the cursor, or the one the building is centred on instead
    int32_t row = 0;
    int32_t rotation = 0;   // 0..3
};

struct Box {
    int32_t col = 0;
    int32_t row = 0;
    int32_t width = 1;
    int32_t height = 1;
};

constexpr int32_t kDoorOnRoad = 40;       // the whole door on a road
constexpr int32_t kDoorAtRoad = 37;       // ... or beside one
constexpr int32_t kWallAtRoad = 12;       // a building with no door of its own: its longest side at a road
constexpr int32_t kWallAtWall = 10;       // a whole side against another building
constexpr int32_t kStep = 4;              // for each tile away from the cursor
constexpr int32_t kTurn = 3;              // for a turn the building does not have yet

// The rectangle a building covers when it is centred on a tile (PlacementTool::GetPlacement's).
inline Box BoxAt(const Footprint& f, const Spot& at) {
    Box b;
    const bool aside = at.rotation == 1 || at.rotation == 3;
    b.width = aside ? f.height : f.width;
    b.height = aside ? f.width : f.height;
    b.col = at.col - (b.width % 2 == 0 ? b.width / 2 - 1 : (b.width - 1) / 2);
    b.row = at.row - (b.height % 2 == 0 ? b.height / 2 - 1 : (b.height - 1) / 2);
    return b;
}

// The character of the footprint at (x, y) of the turned rectangle (Map::FootprintValidity's index).
inline char CellOf(const Footprint& f, const Box& b, int32_t rotation, int32_t x, int32_t y) {
    int32_t column = x;
    int32_t up = b.height - y - 1;
    int32_t stride = b.width;
    if (rotation == 1) {
        column = y;
        up = x;
        stride = b.height;
    } else if (rotation == 2) {
        column = b.width - x - 1;
        up = y;
    } else if (rotation == 3) {
        column = b.height - y - 1;
        up = b.width - x - 1;
        stride = b.height;
    }
    const size_t at = static_cast<size_t>(up * (stride + 1) + column);
    return at < f.cells.size() ? f.cells[at] : '#';
}

// `road(col, row)`: a road tile. `wall(col, row)`: a tile of a building. Both take any tile.
template <class Road, class Wall>
int32_t Worth(const Footprint& f, const Spot& at, Road road, Wall wall, bool* atRoad) {
    const Box b = BoxAt(f, at);
    int32_t doors = 0;
    int32_t doorWorth = 0;
    for (int32_t y = 0; y < b.height; ++y) {
        for (int32_t x = 0; x < b.width; ++x) {
            if (CellOf(f, b, at.rotation, x, y) != '.') continue;
            ++doors;
            const int32_t col = b.col + x;
            const int32_t row = b.row + y;
            if (road(col, row)) {
                doorWorth += kDoorOnRoad;
            } else if ((x == 0 && road(col - 1, row)) || (x == b.width - 1 && road(col + 1, row)) ||
                       (y == 0 && road(col, row - 1)) || (y == b.height - 1 && road(col, row + 1))) {
                doorWorth += kDoorAtRoad;
            }
        }
    }
    int32_t bestWall = 0;
    int32_t bestRoad = 0;
    for (int32_t side = 0; side < 4; ++side) {
        const bool upright = side < 2;
        const int32_t length = upright ? b.height : b.width;
        int32_t walls = 0;
        int32_t roads = 0;
        for (int32_t i = 0; i < length; ++i) {
            const int32_t outside = side % 2 == 0 ? -1 : (upright ? b.width : b.height);
            const int32_t col = b.col + (upright ? outside : i);
            const int32_t row = b.row + (upright ? i : outside);
            walls += wall(col, row) ? 1 : 0;
            roads += road(col, row) ? 1 : 0;
        }
        bestWall = std::max(bestWall, kWallAtWall * walls / length);
        bestRoad = std::max(bestRoad, kWallAtRoad * roads / length);
    }
    const int32_t roadWorth = doors > 0 ? doorWorth / doors : bestRoad;
    *atRoad = roadWorth > 0;
    return roadWorth + bestWall;
}

// `reach`: how many tiles away it may go. `turns`: whether it may turn by itself. `free(box, rotation)`: the game
// allows the place; asked for the promising ones only, the best first.
template <class Road, class Wall, class Free>
Spot Best(const Footprint& f, const Spot& cursor, int32_t reach, bool turns, Road road, Wall wall, Free free) {
    struct Try {
        Spot at;
        int32_t worth = 0;
    };
    std::vector<Try> tries;
    for (int32_t turn = 0; turn < (turns ? 4 : 1); ++turn) {
        for (int32_t dy = -reach; dy <= reach; ++dy) {
            for (int32_t dx = -reach; dx <= reach; ++dx) {
                Try t;
                t.at.col = cursor.col + dx;
                t.at.row = cursor.row + dy;
                t.at.rotation = (cursor.rotation + turn) % 4;
                bool atRoad = false;
                t.worth = Worth(f, t.at, road, wall, &atRoad);
                // It turns for a road alone, and it goes nowhere for nothing.
                if (t.worth == 0 || (turn != 0 && !atRoad)) continue;
                t.worth -= kStep * (std::abs(dx) + std::abs(dy)) + (turn != 0 ? kTurn : 0);
                if (t.worth > 0) tries.push_back(t);
            }
        }
    }
    std::stable_sort(tries.begin(), tries.end(), [](const Try& a, const Try& b) { return a.worth > b.worth; });
    for (const Try& t : tries) {
        if (free(BoxAt(f, t.at), t.at.rotation)) return t.at;
    }
    return cursor;
}

}  // namespace PlaceSnap
}  // namespace Ext
