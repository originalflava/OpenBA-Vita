// ============================================================================
// tests/unit/ext_leaf_lod_proxy_test.cpp -- ext.leaf_lod_proxy's far trees (src/ext/leaf_lod/proxy_build.h)
// ============================================================================
// A made-up tree (a four-sided trunk and leaf cards, no game data): few cards, larger and inside the crown; a
// three-sided trunk turned the way the tree's own is; another list copied as it was.
// ============================================================================
#include "unit.h"
#include "ext/leaf_lod/proxy_build.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

namespace LL = Ext::LeafLod;

struct Mesh {
    std::vector<uint8_t>  vertices;
    std::vector<uint16_t> indices;
};

void AddVertex(Mesh& m, float x, float y, float z, int16_t cornerX, int16_t cornerY) {
    uint8_t v[LL::kStride] = {};
    const int16_t p[3] = {static_cast<int16_t>(std::lround(x * 512.0f)), static_cast<int16_t>(std::lround(y * 512.0f)),
                          static_cast<int16_t>(std::lround(z * 512.0f))};
    std::memcpy(v, p, sizeof(p));
    const int16_t c[2] = {cornerX, cornerY};
    std::memcpy(v + LL::kCornerAt, c, sizeof(c));
    m.vertices.insert(m.vertices.end(), v, v + LL::kStride);
}

void AddQuadIndices(Mesh& m, int a, int b, int c, int d) {
    const int order[6] = {a, b, c, a, c, d};
    for (const int i : order) m.indices.push_back(static_cast<uint16_t>(i));
}

// A trunk of half width 0.2 up to height 3 with its sides turned outward (counterclockwise) or inward, and 24
// cards on two rings around height 5.
Mesh Tree(bool outward) {
    Mesh m;
    for (int end = 0; end < 2; ++end) {
        for (int i = 0; i < 4; ++i) {
            const float a = 1.5707963f * static_cast<float>(i);
            AddVertex(m, 0.2f * std::cos(a), 0.2f * std::sin(a), end == 0 ? 0.0f : 3.0f, 0, 0);
        }
    }
    for (int i = 0; i < 4; ++i) {
        const int n = (i + 1) % 4;
        if (outward) {
            AddQuadIndices(m, i, n, 4 + n, 4 + i);
        } else {
            AddQuadIndices(m, i, 4 + i, 4 + n, n);
        }
    }
    for (int i = 0; i < 24; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / 12.0f;
        const float r = i < 12 ? 2.0f : 1.2f;
        const float z = i < 12 ? 4.5f : 5.5f;
        const int first = static_cast<int>(m.vertices.size() / LL::kStride);
        const int16_t c = 4000;
        const int16_t n = -4000;
        AddVertex(m, r * std::cos(a), r * std::sin(a), z, n, n);
        AddVertex(m, r * std::cos(a), r * std::sin(a), z, c, n);
        AddVertex(m, r * std::cos(a), r * std::sin(a), z, c, c);
        AddVertex(m, r * std::cos(a), r * std::sin(a), z, n, c);
        AddQuadIndices(m, first, first + 1, first + 2, first + 3);
    }
    return m;
}

LL::Reduced Proxy(const Mesh& m, bool canopy) {
    LL::List l;
    l.vertexCount = static_cast<int32_t>(m.vertices.size() / LL::kStride);
    l.indexCount = static_cast<int32_t>(m.indices.size());
    l.canopy = canopy;
    const LL::Plan plan = LL::Analyse(m.vertices.data(), m.vertices.size(), m.indices.data(), m.indices.size(), {l});
    return LL::BuildProxy(plan, m.vertices.data(), m.vertices.size(), m.indices.data());
}

void Vertex(const LL::Reduced& r, int v, float* p, int16_t* corner) {
    int16_t s[3];
    std::memcpy(s, r.vertices.data() + static_cast<size_t>(v) * LL::kStride, sizeof(s));
    for (int i = 0; i < 3; ++i) p[i] = static_cast<float>(s[i]) / 512.0f;
    std::memcpy(corner, r.vertices.data() + static_cast<size_t>(v) * LL::kStride + LL::kCornerAt, sizeof(int16_t) * 2);
}

// The level part of a triangle's normal against the way out from the z axis.
float Outward(const LL::Reduced& r, int triangle) {
    float p[3][3];
    int16_t c[2];
    for (int k = 0; k < 3; ++k) Vertex(r, r.indices[static_cast<size_t>(triangle) * 3 + k], p[k], c);
    const float nx = (p[1][1] - p[0][1]) * (p[2][2] - p[0][2]) - (p[1][2] - p[0][2]) * (p[2][1] - p[0][1]);
    const float ny = (p[1][2] - p[0][2]) * (p[2][0] - p[0][0]) - (p[1][0] - p[0][0]) * (p[2][2] - p[0][2]);
    return nx * (p[0][0] + p[1][0] + p[2][0]) + ny * (p[0][1] + p[1][1] + p[2][1]);
}

}  // namespace

UNIT_TEST(ext_leaf_lod_proxy_is_small_and_covers_the_crown) {
    const LL::Reduced r = Proxy(Tree(true), true);
    CHECK_EQ(r.drawn, LL::kProxyCards);
    CHECK_EQ(static_cast<int>(r.vertices.size() / LL::kStride), 6 + 4 * LL::kProxyCards);
    CHECK_EQ(static_cast<int>(r.indices.size()), 3 * (6 + 2 * LL::kProxyCards));
    CHECK_EQ(r.lists[0].vertexCount, 6 + 4 * LL::kProxyCards);
    for (int v = 6; v < r.lists[0].vertexCount; ++v) {
        float p[3];
        int16_t corner[2];
        Vertex(r, v, p, corner);
        CHECK(std::sqrt(p[0] * p[0] + p[1] * p[1]) <= 2.01f);
        CHECK(p[2] >= 4.4f && p[2] <= 5.6f);
        // Larger than the tree's own cards; how much, by how many of them a group has (kCover).
        CHECK(std::abs(corner[0]) > 3000 && std::abs(corner[0]) <= 12000);
    }
}

UNIT_TEST(ext_leaf_lod_proxy_trunk_turns_as_the_trees) {
    const LL::Reduced out = Proxy(Tree(true), true);
    const LL::Reduced in = Proxy(Tree(false), true);
    for (int t = 0; t < 6; ++t) {
        CHECK(Outward(out, t) > 0.0f);
        CHECK(Outward(in, t) < 0.0f);
    }
}

UNIT_TEST(ext_leaf_lod_proxy_only_in_leaf) {
    CHECK(!LL::InLeaf(0.0f));
    CHECK(LL::InLeaf(3.0f));
    CHECK(!LL::InLeaf(6.5f));
    CHECK(!LL::InLeaf(11.0f));
}

UNIT_TEST(ext_leaf_lod_proxy_copies_other_lists) {
    const Mesh m = Tree(true);
    const LL::Reduced r = Proxy(m, false);
    CHECK_EQ(r.drawn, 0);
    CHECK_EQ(r.indices.size(), m.indices.size());
    CHECK_EQ(r.vertices.size(), m.vertices.size());
}
