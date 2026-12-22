// ============================================================================
// src/ext/place_marks/place_marks.cpp -- NOT RETAIL. ext.place_marks (place_marks.h has the contract)
// ============================================================================

#include "ext/place_marks/place_marks.h"
#include "ext/place_marks/place_marks_math.h"

#include "ext/touch_mode/touch_math.h"          // FingerDragToWorld
#include "ext/touch_pan/touch_pan.h"            // PointerIsFinger
#include "ext/touch_pan/touch_pan_math.h"       // kGhostReachFraction

#include "video/Context.h"
#include "math/Math.h"
#include "Entity/ComponentEntity.h"   // the tools' InternalPtr<ComponentEntity>
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"
#include "Game/PlayerController.h"
#include "Game/WorldGeometry.h"
#include "Player/Tool.h"
#include "Player/exe_bodies.h"   // PlayerRay_ScreenToCell_101270

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Ext {
namespace PlaceMarks {

namespace {

constexpr uint32_t kGameRed = 0xffff0000u;     // the overlay's own colours (tool_base_tilerender.cpp)
constexpr uint32_t kGameGreen = 0xff00ff00u;
constexpr int32_t kVerticesPerDraw = 6 * 4096;
constexpr float kFingerReach = 1.25f;          // of a fingertip: just outside it

// The heightmap between its points, as the overlay's quads lie on it.
class Ground {
public:
    explicit Ground(const WorldGeometry& world)
        : _base((world._gridSize - world._mapSize) >> 1), _dim(world._heightRowStride), _heights(world._heights.data) {}

    float operator()(float x, float y) const {
        const float cx = std::floor(x);
        const float cy = std::floor(y);
        const int32_t c = static_cast<int32_t>(cx);
        const int32_t r = static_cast<int32_t>(cy);
        const float fx = x - cx;
        const float fy = y - cy;
        const float low = At(c, r) * (1.0f - fx) + At(c + 1, r) * fx;
        const float high = At(c, r + 1) * (1.0f - fx) + At(c + 1, r + 1) * fx;
        return low * (1.0f - fy) + high * fy;
    }

private:
    float At(int32_t col, int32_t row) const {
        const int32_t c = std::clamp(_base + col, 0, _dim - 1);
        const int32_t r = std::clamp(_base + row, 0, _dim - 1);
        return static_cast<float>(_heights[static_cast<int64_t>(_dim) * r + c]) * (1.0f / 256.0f);
    }

    int32_t _base;
    int32_t _dim;
    const int16_t* _heights;
};

// How far a fingertip reaches over the ground at this zoom, in tiles.
float FingerReach(const GameUpdateLoop& game) {
    if (!TouchPan::PointerIsFinger() || game.m_playerController == nullptr) return 0.0f;
    float x = 0.0f;
    float y = 0.0f;
    TouchMode::FingerDragToWorld(1.0f, 0.0f, 0.0f, game.m_playerController->distance, x, y);
    return std::sqrt(x * x + y * y) * TouchPan::kGhostReachFraction * kFingerReach;
}

}  // namespace

void Draw(Video::Context& context, const ToolTileRecord* records, int count) {
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    if (game == nullptr || game->m_game == nullptr || game->m_worldGeometry == nullptr) return;
    const WorldGeometry& world = *game->m_worldGeometry;
    if (world._heights.data == nullptr || world._heightRowStride <= 0) return;

    static std::vector<Tile> tiles;
    static std::vector<ShowGrid::LineVertex> vertices;
    tiles.clear();
    bool allRoad = true;
    for (int i = 0; i < count; ++i) {
        const ToolTileRecord& record = records[i];
        // Only what is placed: the tutorial's yellow place, a removal's own picture and the like stay as they are.
        if (record.color != kGameRed && record.color != kGameGreen) return;
        Tile tile;
        tile.col = record.col;
        tile.row = record.row;
        tile.blocked = record.color == kGameRed;
        tile.door = record.variant == 1 || record.variant == 2;
        allRoad = allRoad && tile.door;
        tiles.push_back(tile);
    }
    Request request;
    request.reach = FingerReach(*game);
    if (allRoad && count > 1) {
        const int32_t cell = PlayerRay_ScreenToCell_101270(nullptr);
        request.aroundEnd = cell >= 0;
        request.brackets = cell >= 0;
        if (cell >= 0) {
            request.endCol = cell % game->m_game->size;
            request.endRow = cell / game->m_game->size;
        }
    }
    const float origin = static_cast<float>(((world._gridSize - world._mapSize) >> 1) - (world._gridSize >> 1));
    Build(tiles, request, origin, Ground(world), vertices);

    const int32_t total = static_cast<int32_t>(vertices.size());
    for (int32_t first = 0; first < total; first += kVerticesPerDraw) {
        const int32_t n = std::min(total - first, kVerticesPerDraw);
        if (!context.BeginVertices(n, sizeof(ShowGrid::LineVertex))) return;
        for (int32_t i = first; i < first + n; ++i) context.AddVertex(&vertices[i]);
        context.EndVertices(0);
    }
}

}  // namespace PlaceMarks
}  // namespace Ext
