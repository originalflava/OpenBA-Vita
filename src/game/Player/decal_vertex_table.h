#pragma once
// ============================================================================
// src/game/Player/decal_vertex_table.h -- the vertices a decal's cells share, found by hash
// ============================================================================
// NOT RETAIL'S CONTAINER, the same result. Retail (0x1400ace40) looks each corner up in a balanced tree with one
// allocation a vertex; a work circle of radius 30 is ~2,800 vertices, rebuilt for every cell a building in hand
// moves over, and took 8 to 13 ms on the PS Vita. The tree only answers "has this corner been seen, and at which
// index", so a table that answers the same gives the same vertices and indices in the same order.
// Unit test: tests/unit/decal_vertex_table_test.cpp.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

template <class Vertex>
class DecalVertexTable {
public:
    explicit DecalVertexTable(size_t expected) {
        size_t n = 64;
        while (n < expected * 2) n *= 2;
        _slots.assign(n, -1);
    }

    // The index of `v` among the vertices given so far, or -1. `vertices` holds them in order.
    int32_t Find(const Vertex& v, const Vertex* vertices) {
        _at = Hash(v) & (_slots.size() - 1);
        while (_slots[_at] >= 0) {
            if (std::memcmp(&vertices[_slots[_at]], &v, sizeof(Vertex)) == 0) return _slots[_at];
            _at = (_at + 1) & (_slots.size() - 1);
        }
        return -1;
    }

    // Right after a Find that gave -1: the vertex it looked for is `index`. `vertices` holds it already.
    void Add(int32_t index, const Vertex* vertices) {
        _slots[_at] = index;
        ++_count;
        if (_count * 2 <= _slots.size()) return;
        std::vector<int32_t> old(_slots.size() * 2, -1);
        old.swap(_slots);
        for (const int32_t i : old) {
            if (i < 0) continue;
            size_t at = Hash(vertices[i]) & (_slots.size() - 1);
            while (_slots[at] >= 0) at = (at + 1) & (_slots.size() - 1);
            _slots[at] = i;
        }
    }

private:
    static size_t Hash(const Vertex& v) {
        static_assert(sizeof(Vertex) % 4 == 0, "hashed by dwords");
        uint32_t words[sizeof(Vertex) / 4];
        std::memcpy(words, &v, sizeof(words));
        uint32_t h = 2166136261u;
        for (const uint32_t w : words) h = (h ^ w) * 16777619u ^ (h >> 15);
        return h ^ (h >> 16);
    }

    std::vector<int32_t> _slots;
    size_t _count = 0;
    size_t _at = 0;
};
