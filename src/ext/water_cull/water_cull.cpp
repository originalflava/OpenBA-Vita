// ============================================================================
// src/ext/water_cull/water_cull.cpp -- NOT RETAIL. ext.water_cull (water_cull.h has the contract)
// ============================================================================

#include "ext/water_cull/water_cull.h"
#include "ext/water_cull/water_cull_math.h"

#include "Game/WorldGeometry.h"
#include "Game/WorldGeometryElements.h"
#include "ext/registry.h"
#include "volume/Volume.h"
#include "volume/frustum_cull.h"

#include <atomic>
#include <cstddef>
#include <cstdio>
#include <mutex>
#include <vector>

namespace Ext {
namespace WaterCull {

namespace {

static_assert(offsetof(TerrainVertex, position) == 0, "AppendRangeBoxes reads the position at the vertex's start");

// One range's boxes: boxes[first, first + count) of its slot. count < 0: untested, always drawn.
struct Span {
    int32_t first = 0;
    int32_t count = 0;
};

struct Slot {
    const WorldGeometry* owner = nullptr;
    // What the boxes were made from.
    const void* vertices = nullptr;
    const void* indices = nullptr;
    const void* rivers = nullptr;
    const void* lakes = nullptr;
    int32_t vertexCount = 0;
    int32_t indexCount = 0;
    int32_t riverCount = 0;
    int32_t lakeCount = 0;
    std::vector<WaterBox> boxes;
    std::vector<Span> spans[2];   // by Kind
};

// The town's geometry, and the next one while a new game replaces it.
constexpr int32_t kSlots = 4;
Slot g_slots[kSlots];
std::mutex g_mutex;
// Set by the first slot taken: until then Forget returns at once (the faithful path takes no lock).
std::atomic<bool> g_any{false};

bool Same(const Slot& s, const WorldGeometry& geo) {
    return s.vertices == geo._contourVertices.data && s.vertexCount == geo._contourVertices.size &&
           s.indices == geo._contourIndices.data && s.indexCount == geo._contourIndices.size &&
           s.rivers == geo._contourRangesA.data && s.riverCount == geo._contourRangesA.size &&
           s.lakes == geo._contourRangesB.data && s.lakeCount == geo._contourRangesB.size;
}

void AddSpans(Slot& s, const WorldGeometry& geo, const GeometryDrawRange* ranges, int32_t count, Kind kind) {
    std::vector<Span>& spans = s.spans[static_cast<int32_t>(kind)];
    spans.clear();
    const int16_t* positions = s.vertexCount > 0 ? geo._contourVertices.data[0].position : nullptr;
    constexpr int32_t kStrideShorts = static_cast<int32_t>(sizeof(TerrainVertex) / sizeof(int16_t));
    for (int32_t i = 0; i < count; ++i) {
        const int32_t* v = ranges[i].values;   // {index start, vertex start, vertex count, index count}
        Span span;
        span.first = static_cast<int32_t>(s.boxes.size());
        const bool made = AppendRangeBoxes(positions, kStrideShorts, s.vertexCount, geo._contourIndices.data,
                                           s.indexCount, v[0], v[1], v[3], s.boxes);
        span.count = made ? static_cast<int32_t>(s.boxes.size()) - span.first : -1;
        spans.push_back(span);
    }
}

void Build(Slot& s, const WorldGeometry& geo) {
    s.vertices = geo._contourVertices.data;
    s.vertexCount = geo._contourVertices.size;
    s.indices = geo._contourIndices.data;
    s.indexCount = geo._contourIndices.size;
    s.rivers = geo._contourRangesA.data;
    s.riverCount = geo._contourRangesA.size;
    s.lakes = geo._contourRangesB.data;
    s.lakeCount = geo._contourRangesB.size;
    s.boxes.clear();
    AddSpans(s, geo, geo._contourRangesA.data, s.riverCount, Kind::River);
    AddSpans(s, geo, geo._contourRangesB.data, s.lakeCount, Kind::Lake);
    std::fprintf(stderr, "[WaterCull] %d rivers and %d lakes in %d boxes\n", s.riverCount, s.lakeCount,
                 static_cast<int32_t>(s.boxes.size()));
}

// The geometry's slot with its boxes up to date; null when every slot is another geometry's.
Slot* SlotFor(const WorldGeometry& geo) {
    Slot* empty = nullptr;
    for (Slot& s : g_slots) {
        if (s.owner == &geo) {
            if (!Same(s, geo)) Build(s, geo);
            return &s;
        }
        if (s.owner == nullptr && empty == nullptr) empty = &s;
    }
    if (empty == nullptr) return nullptr;
    empty->owner = &geo;
    g_any.store(true, std::memory_order_release);
    Build(*empty, geo);
    return empty;
}

}  // namespace

bool Enabled() {
    return Ext::Ext().water_cull;
}

bool RangeVisible(const WorldGeometry& geo, Kind kind, int32_t index, const FrustumCullPlanes& planes, bool verify) {
    const std::lock_guard<std::mutex> lock(g_mutex);
    const Slot* s = SlotFor(geo);
    if (s == nullptr) return true;
    const std::vector<Span>& spans = s->spans[static_cast<int32_t>(kind)];
    if (index < 0 || index >= static_cast<int32_t>(spans.size())) return true;
    const Span span = spans[static_cast<size_t>(index)];
    if (span.count < 0) return true;
    for (int32_t i = 0; i < span.count; ++i) {
        const WaterBox& b = s->boxes[static_cast<size_t>(span.first + i)];
        const ::Box box = { { b.min[0], b.min[1], b.min[2] }, { b.max[0], b.max[1], b.max[2] } };
        const uint32_t r = FrustumCull_Test(&planes, &box, Bits(FrustumPlanes::All), verify);
        if (r != Bits(FrustumPlanes::Outside)) return true;
    }
    return false;
}

void Forget(const WorldGeometry& geo) {
    if (!g_any.load(std::memory_order_acquire)) return;
    const std::lock_guard<std::mutex> lock(g_mutex);
    for (Slot& s : g_slots) {
        if (s.owner == &geo) s = Slot{};
    }
}

}  // namespace WaterCull
}  // namespace Ext
