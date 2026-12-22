// ============================================================================
// src/ext/place_snap/place_snap.cpp -- NOT RETAIL. ext.place_snap (place_snap.h has the contract)
// ============================================================================

#include "ext/place_snap/place_snap.h"
#include "ext/place_snap/place_snap_math.h"

#include "ext/gamepad/gamepad.h"   // HasPointer

#include "math/Math.h"
#include "Component/CreatePlacedDescription.h"
#include "Component/MapDescription.h"
#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"
#include "Game/PathType.h"
#include "Game/PlayerToolManager.h"
#include "Player/PlacementTool.h"
#include "Player/RotationSetting.h"

#include <chrono>

namespace Ext {
namespace PlaceSnap {

namespace {

constexpr int32_t kFingerReach = 2;
constexpr int32_t kPadReach = 1;          // the D-pad's one tile stays one tile, but for the last
constexpr float kPlacementCode = 1000.0f; // PlacementTool::Update's second range
constexpr double kAgain = 0.5;            // seconds: the map may have changed under the same tile

struct Last {
    const PlacementTool* tool = nullptr;  // compared, never read
    const void* what = nullptr;
    Spot asked;
    Spot answer;
    double at = -1.0;
    bool turned = false;                  // the player has turned it
};
Last g_last;

double Now() {
    using Clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
}

}  // namespace

void Snap(PlacementTool& tool, int32_t& col, int32_t& row) {
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    if (tool.descComponent == nullptr || tool.mapComponent == nullptr || tool.rotationIBP == nullptr) return;
    if (game->m_toolManager == nullptr || game->m_toolManager->tutorialRestricted != 0) return;
    Map* map = game->m_game;
    const CreatePlacedDescription& what = *tool.descComponent;

    Spot cursor;
    cursor.col = col;
    cursor.row = row;
    cursor.rotation = tool.rotationIBP->rotation & 3;
    const bool fresh = g_last.tool != &tool || g_last.what != &what || tool.lastStartCol < 0;
    if (fresh) {
        g_last = Last();
        g_last.tool = &tool;
        g_last.what = &what;
    } else if (cursor.rotation != g_last.answer.rotation) {
        g_last.turned = true;
    }
    const double now = Now();
    const bool same = !fresh && cursor.col == g_last.asked.col && cursor.row == g_last.asked.row &&
                      cursor.rotation == g_last.answer.rotation && now - g_last.at < kAgain;
    if (!same) {
        Footprint footprint;
        footprint.width = what._width;
        footprint.height = what._height;
        if (tool.mapComponent->_footprint._data != nullptr) footprint.cells = tool.mapComponent->_footprint._data;
        const int32_t size = map->size;
        const MapCell* cells = map->cells.GetData();
        const auto type = [size, cells](int32_t c, int32_t r) {
            if (c < 0 || r < 0 || c >= size || r >= size) return PathType::Unusable;
            return cells[size * r + c].terrainType;
        };
        const auto road = [&type](int32_t c, int32_t r) {
            const PathType t = type(c, r);
            return t == PathType::Faster || t == PathType::Fast;
        };
        const auto wall = [&type](int32_t c, int32_t r) { return type(c, r) == PathType::Immovable; };
        const auto free = [&](const Box& b, int32_t rotation) {
            if (b.col < 1 || b.row < 0 || b.col + b.width > size || b.row + b.height > size) return false;
            return static_cast<uint8_t>(map->FootprintValidity(
                       b.col, b.row, b.width, b.height, what._category, &what, &what._name, 0.0f, kPlacementCode, 0.0f,
                       0, &tool.mapComponent->_footprint, rotation * 90, what._created)) != 0;
        };
        const int32_t reach = Gamepad::HasPointer() ? kPadReach : kFingerReach;
        g_last.asked = cursor;
        g_last.answer = Best(footprint, cursor, reach, !g_last.turned, road, wall, free);
        g_last.at = now;
    }
    col = g_last.answer.col;
    row = g_last.answer.row;
    tool.rotationIBP->rotation = g_last.answer.rotation;
}

}  // namespace PlaceSnap
}  // namespace Ext
