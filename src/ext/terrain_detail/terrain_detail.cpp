// ============================================================================
// src/ext/terrain_detail/terrain_detail.cpp -- terrain_detail.h: the chunk table, the index lists, the draw
// ============================================================================
// NOT RETAIL. docs/VITA_LIMITS.md.
// ============================================================================

// The runtime type headers first, as geometry_draw.cpp has them (Volume.h's `struct Box` before anything
// reaches <windows.h>).
#include "Game/WorldGeometry.h"
#include "graphics/Geometry.h"
#include "graphics/Camera.h"
#include "video/Context.h"
#include "video/Buffers.h"
#include "math/Math.h"

#include "ext/registry.h"
#include "ext/terrain_detail/terrain_detail.h"
#include "ext/terrain_detail/terrain_detail_rules.h"
#include "light_terrain/light_terrain_backend.h"   // the pixel program's copies
#include "light_terrain/light_terrain_rewrite.h"   // LightTerrain::kNoSnow ...

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <new>
#include <vector>

namespace Ext {
namespace TerrainDetail {

namespace {

constexpr float kHeightUnit = 1.0f / 256.0f;   // WorldGeometry::_heights
// Half the lines of the picture MaxPixels is about (the Vita's).
constexpr float kHalfLines = 272.0f;
// Cliffs whose chunk is farther than this read one cliff picture instead of three.
constexpr float kFarCliffDistance = 50.0f;

using Clock = std::chrono::steady_clock;
// A resting camera's levels are chosen again this often: a road may have been laid meanwhile.
constexpr std::chrono::milliseconds kChooseAgain{100};

struct Chunk {
    Errors  errors;
    uint8_t flags = kHasCliff | kHasSnow;
};

// What is known of one geometry's chunks. The game has at most two geometries alive (the menu's and the town's).
struct Table {
    const WorldGeometry* owner = nullptr;
    bool                 stale = true;
    int32_t              side  = 0;
    std::vector<Chunk>   chunks;
    std::vector<int32_t> changed;   // chunks to measure again
    // The levels of the view below: every draw of a frame with the same camera shares them.
    float                eye[3] = { 0.0f, 0.0f, 0.0f };
    float                focal  = 0.0f;
    Clock::time_point    chosen;
    std::vector<uint8_t> levels;
    std::vector<uint8_t> under;     // a road or a decal lies on the chunk
};

// The index lists of the coarser and the stitched chunks, for one chunk size.
struct List {
    int32_t first = 0;
    int32_t count = 0;
};
struct Lists {
    Video::IndexBuffer* ib     = nullptr;   // raw storage + Video_IndexBuffer_Ctor; never `delete`d
    int32_t             cells  = 0;
    int32_t             copies = 0;         // the unstitched coarse lists are repeated for this many chunks
    bool                ready  = false;
    List                of[kLevels][16];
};

constexpr int kTables = 4;
std::mutex g_mutex;
Table      g_tables[kTables];
Lists      g_lists;

Table* Find(const WorldGeometry& geo) {
    for (Table& t : g_tables) {
        if (t.owner == &geo) return &t;
    }
    return nullptr;
}

Table* FindOrTake(const WorldGeometry& geo) {
    if (Table* const t = Find(geo)) return t;
    Table* const t = [] {
        for (Table& candidate : g_tables) {
            if (candidate.owner == nullptr) return &candidate;
        }
        return static_cast<Table*>(nullptr);
    }();
    if (t == nullptr) return nullptr;
    *t = Table();
    t->owner = &geo;
    return t;
}

void Measure(const WorldGeometry& geo, int32_t side, int32_t index, Chunk& chunk) {
    const int32_t cells  = geo._chunkSize;
    const int32_t x0     = (index % side) * cells;
    const int32_t y0     = (index / side) * cells;
    const int32_t stride = geo._heightRowStride;
    const int16_t* heights = geo._heights.data;
    const int32_t last = stride - 1;
    chunk.errors = MeasureChunk(cells, [&](int x, int y) {
        const int32_t c = std::min(std::max(x0 + x, 0), last);
        const int32_t r = std::min(std::max(y0 + y, 0), last);
        return static_cast<float>(heights[static_cast<size_t>(r) * static_cast<size_t>(stride) + static_cast<size_t>(c)]) *
               kHeightUnit;
    });
    chunk.flags = geo._heightBytes != nullptr ? FlagsOf(geo._heightBytes, geo._gridSize, x0, y0, cells)
                                              : static_cast<uint8_t>(kHasCliff | kHasSnow);
}

void MeasureAll(const WorldGeometry& geo, Table& t) {
    t.side = geo._gridSize / geo._chunkSize;
    const size_t count = static_cast<size_t>(t.side) * static_cast<size_t>(t.side);
    t.chunks.assign(count, Chunk());
    t.changed.clear();
    t.levels.clear();
    int flat = 0;
    int coarse[kLevels] = {};   // chunks that take each level 90 units away on the Vita's screen, no road counted
    for (size_t i = 0; i < count; ++i) {
        Measure(geo, t.side, static_cast<int32_t>(i), t.chunks[i]);
        if ((t.chunks[i].flags & kHasCliff) == 0) ++flat;
        ++coarse[LevelFor(t.chunks[i].errors, 90.0f, 2.0f * kHalfLines, false)];
    }
    t.stale = false;
    std::fprintf(stderr, "[TerrainDetail] %d chunks measured, %d without cliff; levels at 90: %d %d %d %d\n",
                 static_cast<int>(count), flat, coarse[0], coarse[1], coarse[2], coarse[3]);
}

// Marks the chunks a list of road or decal meshes touches (their boxes are in vertices, ends included).
void MarkUnder(const GeometryBatchArray& batches, int32_t cells, int32_t side, std::vector<uint8_t>& under) {
    for (int32_t i = 0; i < batches._size; ++i) {
        const GeometryBatch& b = batches._data[i];
        if (b.material == nullptr) continue;
        const int32_t x0 = std::max(b.minX / cells, 0);
        const int32_t y0 = std::max(b.minY / cells, 0);
        const int32_t x1 = std::min(b.maxX / cells, side - 1);
        const int32_t y1 = std::min(b.maxY / cells, side - 1);
        for (int32_t y = y0; y <= y1; ++y) {
            for (int32_t x = x0; x <= x1; ++x) under[static_cast<size_t>(y * side + x)] = 1;
        }
    }
}

float DistanceTo(const WorldGeometry& geo, const Table& t, int32_t index) {
    const float cells = static_cast<float>(geo._chunkSize);
    const float half  = static_cast<float>(geo._gridSize >> 1);
    const float x0 = static_cast<float>(index % t.side) * cells - half;
    const float y0 = static_cast<float>(index / t.side) * cells - half;
    const Errors& e = t.chunks[static_cast<size_t>(index)].errors;
    const float dx = std::max(std::max(x0 - t.eye[0], t.eye[0] - (x0 + cells)), 0.0f);
    const float dy = std::max(std::max(y0 - t.eye[1], t.eye[1] - (y0 + cells)), 0.0f);
    const float dz = std::max(std::max(e.low - t.eye[2], t.eye[2] - e.high), 0.0f);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// The levels of every chunk for `camera`, unless they are the ones in place.
void ChooseLevels(const WorldGeometry& geo, Table& t, const Graphics::Camera& camera) {
    const Math::Vector3& eye = camera._cameraToWorld.translation;
    const float focal = Ext().terrain_lod ? std::fabs(camera._projection.m[5]) * kHalfLines : 0.0f;
    const Clock::time_point now = Clock::now();
    if (t.levels.size() == t.chunks.size() && t.focal == focal && t.eye[0] == eye.x && t.eye[1] == eye.y &&
        t.eye[2] == eye.z && now - t.chosen < kChooseAgain) {
        return;
    }
    t.chosen = now;
    t.focal  = focal;
    t.eye[0] = eye.x;
    t.eye[1] = eye.y;
    t.eye[2] = eye.z;
    const size_t count = t.chunks.size();
    t.levels.assign(count, 0);
    if (!(focal > 0.0f)) return;
    t.under.assign(count, 0);
    MarkUnder(geo._decals, geo._chunkSize, t.side, t.under);
    MarkUnder(geo._roadBatches, geo._chunkSize, t.side, t.under);
    for (size_t i = 0; i < count; ++i) {
        const float distance = DistanceTo(geo, t, static_cast<int32_t>(i));
        t.levels[i] = static_cast<uint8_t>(LevelFor(t.chunks[i].errors, distance, focal, t.under[i] != 0));
    }
    Relax(t.levels.data(), t.side);
}

// Under g_mutex, on the drawing thread: the coarse index lists for chunks of `cells`.
bool EnsureLists(int32_t cells, int32_t vertsPerChunk) {
    if (g_lists.ready && g_lists.cells == cells) return true;
    if (cells < 8 || cells % 8 != 0) return false;
    Lists& l = g_lists;
    l.ready  = false;
    l.cells  = cells;
    l.copies = std::min(16, 0x10000 / vertsPerChunk);
    std::vector<uint16_t> indices;
    for (int level = 0; level < kLevels; ++level) {
        for (unsigned stitch = 0; stitch < 16; ++stitch) {
            List& list = l.of[level][stitch];
            list = List();
            if (level == 0 && stitch == 0) continue;              // terrain_batch's own buffer
            if (level == kLevels - 1 && stitch != 0) continue;   // nothing is coarser
            list.first = static_cast<int32_t>(indices.size());
            FillLevel(cells, level, stitch, 0, indices);
            list.count = static_cast<int32_t>(indices.size()) - list.first;
            for (int copy = 1; stitch == 0 && copy < l.copies; ++copy) {
                FillLevel(cells, level, 0, copy * vertsPerChunk, indices);
            }
        }
    }
    if (l.ib == nullptr) {
        void* mem = ::operator new(sizeof(Video::IndexBuffer));
        l.ib = new (mem) Video::IndexBuffer;
        Video_IndexBuffer_Ctor(l.ib);
    }
    if (l.ib->platformData == nullptr) return false;
    const int bytes = static_cast<int>(indices.size() * sizeof(uint16_t));
    if (!l.ib->Create(bytes, false, indices.data())) {
        std::fprintf(stderr, "[TerrainDetail] index lists (%d bytes) not created; the full mesh is drawn\n", bytes);
        return false;
    }
    l.ready = true;
    return true;
}

void Bind(Video::Context& context, const Video::IndexBuffer* ib) {
    if (context._indexBuffer == ib && context._indexOffset == 0) return;
    context._dirty |= RtVideo::kDirtyIndexBuffer;
    context._indexBuffer = ib;
    context._indexOffset = 0;
}

struct Piece {
    uint8_t  level   = 0;
    unsigned stitch  = 0;
    unsigned variant = 0;
    bool operator==(const Piece& o) const {
        return level == o.level && stitch == o.stitch && variant == o.variant;
    }
};

}  // namespace

bool Enabled() {
    return Ext().terrain_lod || Ext().light_terrain;
}

bool Draw(const WorldGeometry& geo, Video::Context& context, const Graphics::Camera& camera, int32_t row, int32_t col,
          int32_t len, const Video::IndexBuffer* runs) {
    if (geo._chunkSize <= 0 || geo._heights.data == nullptr) return false;
    const std::lock_guard<std::mutex> lock(g_mutex);
    Table* const t = FindOrTake(geo);
    if (t == nullptr) return false;
    if (t->stale) MeasureAll(geo, *t);
    for (const int32_t index : t->changed) {
        if (index >= 0 && index < static_cast<int32_t>(t->chunks.size())) {
            Measure(geo, t->side, index, t->chunks[static_cast<size_t>(index)]);
        }
        t->levels.clear();   // chosen again
    }
    t->changed.clear();
    if (row < 0 || col < 0 || row >= t->side || col + len > t->side) return false;

    ChooseLevels(geo, *t, camera);
    const int32_t vertsPerChunk = geo._chunkIndexStride;
    const int32_t fullIndices   = geo._chunkSize * geo._chunkSize * 6;
    const bool lists = Ext().terrain_lod && EnsureLists(geo._chunkSize, vertsPerChunk);
    const bool light = Ext().light_terrain;
    const bool snowing = context._userPosition.x > 0.0f;   // the ground's snow cover (WeatherSimulation::DrawUpdate)

    auto pieceOf = [&](int32_t x) {
        const int32_t index = row * t->side + x;
        const Chunk& chunk = t->chunks[static_cast<size_t>(index)];
        Piece p;
        if (lists) {
            p.level  = t->levels[static_cast<size_t>(index)];
            p.stitch = StitchOf(t->levels.data(), t->side, x, row);
        }
        if (light) {
            if (!snowing && (chunk.flags & kHasSnow) == 0) p.variant |= LightTerrain::kNoSnow;
            if ((chunk.flags & kHasCliff) == 0) {
                p.variant |= LightTerrain::kNoCliff;
            } else if (DistanceTo(geo, *t, index) > kFarCliffDistance) {
                p.variant |= LightTerrain::kFarCliff;
            }
        }
        return p;
    };

    int32_t x = col;
    const int32_t end = col + len;
    while (x < end) {
        const Piece p = pieceOf(x);
        int32_t n = 1;
        const int32_t most = p.stitch != 0 ? 1 : (p.level == 0 ? len : g_lists.copies);
        while (x + n < end && n < most && pieceOf(x + n) == p) ++n;

        LightTerrainBackend::SetVariant(p.variant);
        const int32_t base = (row * t->side + x) * vertsPerChunk;
        if (p.level == 0 && p.stitch == 0) {
            Bind(context, runs);
            context.DrawIndexed(0, base, n * vertsPerChunk, 0, n * fullIndices, 1);
        } else {
            const List& list = g_lists.of[p.level][p.stitch];
            Bind(context, g_lists.ib);
            context.DrawIndexed(0, base, n * vertsPerChunk, list.first, n * list.count, 1);
        }
        x += n;
    }
    LightTerrainBackend::SetVariant(0);
    return true;
}

void MeshBuilt(const WorldGeometry& geo) {
    const std::lock_guard<std::mutex> lock(g_mutex);
    if (Table* const t = Find(geo)) t->stale = true;
}

void ChunkChanged(const WorldGeometry& geo, int32_t chunk) {
    const std::lock_guard<std::mutex> lock(g_mutex);
    Table* const t = Find(geo);
    if (t != nullptr && !t->stale) t->changed.push_back(chunk);
}

void OnVideoError() {
    const std::lock_guard<std::mutex> lock(g_mutex);
    if (g_lists.ib == nullptr) return;
    g_lists.ready = false;
    g_lists.ib->PlatformDestruct();
    ::operator delete(static_cast<void*>(g_lists.ib));   // no ~IndexBuffer: it would unlink again
    g_lists.ib = nullptr;
}

void Forget(const WorldGeometry& geo) {
    const std::lock_guard<std::mutex> lock(g_mutex);
    if (Table* const t = Find(geo)) *t = Table();
}

}  // namespace TerrainDetail
}  // namespace Ext
