// ============================================================================
// tests/unit/decal_vertex_table_test.cpp -- the decal tessellation's shared vertices (Player/decal_vertex_table.h)
// ============================================================================

#include "game/Player/decal_vertex_table.h"
#include "unit.h"

#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

namespace {

struct V {
    int16_t a[4];
    int16_t b[4];
    uint8_t c[4];
};

std::vector<uint8_t> Bytes(const V& v) {
    std::vector<uint8_t> out(sizeof(V));
    std::memcpy(out.data(), &v, sizeof(V));
    return out;
}

}  // namespace

UNIT_TEST(decal_vertex_table_gives_the_first_index_of_each_vertex) {
    DecalVertexTable<V> table(4);   // far too small a guess: it grows
    std::vector<V> pool;
    std::map<std::vector<uint8_t>, int32_t> reference;
    uint32_t seed = 12345;
    for (int32_t i = 0; i < 20000; ++i) {
        seed = seed * 1664525u + 1013904223u;
        V v = {};
        v.a[0] = static_cast<int16_t>((seed >> 8) % 60);
        v.a[1] = static_cast<int16_t>((seed >> 16) % 60);
        v.b[2] = static_cast<int16_t>(-static_cast<int32_t>((seed >> 24) % 2));
        const auto known = reference.find(Bytes(v));
        const int32_t found = table.Find(v, pool.data());
        CHECK_EQ(found, known == reference.end() ? -1 : known->second);
        if (found >= 0) continue;
        reference[Bytes(v)] = static_cast<int32_t>(pool.size());
        pool.push_back(v);
        table.Add(static_cast<int32_t>(pool.size()) - 1, pool.data());
    }
    CHECK(pool.size() > 5000);
}
