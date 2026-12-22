// ============================================================================
// src/ext/grounded_light/grounded_light.cpp -- NOT RETAIL. ext.grounded_light (grounded_light.h)
// ============================================================================
#include "ext/grounded_light/grounded_light.h"
#include "ext/grounded_light/grounded_light_math.h"

#include "ext/registry.h"

#include "video/Device.h"
#include "video/ImageBuffer.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"
#include "Game/WorldGeometry.h"

#include <cstdio>
#include <vector>

namespace Ext {
namespace GroundedLight {

namespace {

constexpr int32_t kRowsPerFrame = 2;
constexpr size_t kShadeByte = 2;   // of the ground picture's four: worldgen.cpp, the occlusion

// All of it is the main thread's.
struct Shade {
    std::vector<uint8_t> covered;   // one byte a map cell, not 0 where a building stands
    int32_t size = 0;
    int32_t row = 0;                // the next one to look over
    bool changed = false;           // since the last upload
    bool uploaded = false;          // the graphics card has our copy
};
Shade g_shade;

void LookOver(const Map& map, int32_t from, int32_t to) {
    for (int32_t row = from; row < to; ++row) {
        const size_t first = static_cast<size_t>(row) * static_cast<size_t>(map.size);
        for (int32_t col = 0; col < map.size; ++col) {
            const size_t cell = first + static_cast<size_t>(col);
            const uint8_t now = map.cells._data[cell].terrainType == PathType::Immovable ? 1 : 0;
            if (g_shade.covered[cell] == now) continue;
            g_shade.covered[cell] = now;
            g_shade.changed = true;
        }
    }
}

bool Upload(WorldGeometry& world, uint8_t* bytes) {
    if (Video::Device::_singleton == nullptr) return false;
    Video::Device::_singleton->Lock();
    world._heightImage->CopyToTexture(bytes, world._gridSize, world._gridSize);
    Video::Device::_singleton->Unlock();
    return true;
}

void UploadShaded(WorldGeometry& world) {
    const int32_t dim = world._gridSize;
    const int32_t border = (dim - world._mapSize) >> 1;
    const std::vector<uint16_t> cover = CoverAround(g_shade.covered, g_shade.size);
    std::vector<uint8_t> bytes(world._heightBytes, world._heightBytes + static_cast<size_t>(dim) * static_cast<size_t>(dim) * 4);
    int32_t shaded = 0;
    for (int32_t row = 0; row < g_shade.size; ++row) {
        if (row + border < 0 || row + border >= dim) continue;
        for (int32_t col = 0; col < g_shade.size; ++col) {
            const uint16_t c = cover[static_cast<size_t>(row) * static_cast<size_t>(g_shade.size) + static_cast<size_t>(col)];
            if (c == 0 || col + border < 0 || col + border >= dim) continue;
            const size_t texel = static_cast<size_t>(row + border) * static_cast<size_t>(dim) + static_cast<size_t>(col + border);
            uint8_t& byte = bytes[texel * 4 + kShadeByte];
            byte = Shaded(byte, c);
            ++shaded;
        }
    }
    if (!Upload(world, bytes.data())) return;
    g_shade.changed = false;
    g_shade.uploaded = true;
    static int s_logged = 0;
    if (s_logged < 20) {
        ++s_logged;
        std::fprintf(stderr, "[GroundedLight] the shade of the buildings: %d cells of the ground\n", static_cast<int>(shaded));
    }
}

}  // namespace

void Frame(GameUpdateLoop& game) {
    WorldGeometry* const world = game.m_worldGeometry;
    const Map* const map = game.m_game;
    if (world == nullptr || map == nullptr || world->_heightImage == nullptr || world->_heightBytes == nullptr ||
        world->_gridSize <= 0 || map->size <= 0 || !Map::CellsCoverSize(map->size, map->cells.GetSize())) {
        return;
    }
    if (!Ext().grounded_light) {
        if (g_shade.uploaded && Upload(*world, world->_heightBytes)) Forget();
        return;
    }
    if (g_shade.size != map->size) {
        // A town just loaded: all of it at once, before its first picture.
        g_shade.size = map->size;
        g_shade.covered.assign(static_cast<size_t>(map->size) * static_cast<size_t>(map->size), 0);
        LookOver(*map, 0, map->size);
        g_shade.changed = true;
        g_shade.row = map->size;
    } else {
        const int32_t to = std::min(g_shade.row + kRowsPerFrame, map->size);
        LookOver(*map, g_shade.row, to);
        g_shade.row = to;
    }
    if (g_shade.row < map->size) return;
    // Only after a whole look over the map: a large building's rows change together.
    g_shade.row = 0;
    if (g_shade.changed) UploadShaded(*world);
}

void GroundUploaded() {
    if (g_shade.uploaded) g_shade.changed = true;
}

void Forget() {
    g_shade = Shade();
}

void Tint(uint32_t& sun, uint32_t& sky) {
    if (!Ext().grounded_light) return;
    sun = Tinted(sun, kWarmSun);
    sky = Tinted(sky, kCoolSky);
}

}  // namespace GroundedLight
}  // namespace Ext
