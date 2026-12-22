// ============================================================================
// src/ext/leaf_lod/proxy_build.cpp -- ext.leaf_lod_proxy (proxy_build.h)
// ============================================================================
// NOT RETAIL.
// ============================================================================
#include "ext/leaf_lod/proxy_build.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace Ext {
namespace LeafLod {

namespace {

using Point = std::array<float, 3>;

Point PositionOf(const uint8_t* vertex) {
    int16_t p[3];
    std::memcpy(p, vertex, sizeof(p));
    return Point{static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])};
}

int16_t Pack(float v) {
    return static_cast<int16_t>(std::clamp(std::lround(v), -32767l, 32767l));
}

void SetPosition(uint8_t* vertex, const Point& p) {
    const int16_t packed[3] = {Pack(p[0]), Pack(p[1]), Pack(p[2])};
    std::memcpy(vertex, packed, sizeof(packed));
}

float DistanceSq(const Point& a, const Point& b) {
    const float dx = a[0] - b[0];
    const float dy = a[1] - b[1];
    const float dz = a[2] - b[2];
    return dx * dx + dy * dy + dz * dz;
}

// One list on its own: its vertices are addressed from 0.
struct Source {
    const uint8_t*  vertices;   // at the list's base vertex
    const uint16_t* indices;    // the list's own
    int32_t         triangles;
};

struct Card {
    Point centre = {0.0f, 0.0f, 0.0f};
    int32_t members = 0;
    int32_t group = 0;
    float size = 0.0f;   // its largest corner weight
};

struct Writer {
    std::vector<uint8_t>  vertices;
    std::vector<uint16_t> indices;

    uint16_t Add(const uint8_t* vertex) {
        const size_t at = vertices.size() / kStride;
        vertices.insert(vertices.end(), vertex, vertex + kStride);
        return static_cast<uint16_t>(at);
    }
    uint8_t* At(uint16_t vertex) { return vertices.data() + static_cast<size_t>(vertex) * kStride; }
};

std::vector<Card> CardsOf(const Source& s, const ListPlan& plan) {
    std::vector<Card> cards(static_cast<size_t>(plan.cards));
    for (int32_t v = 0; v < plan.span; ++v) {
        const int32_t c = plan.cardOf[v];
        if (c < 0) continue;
        const uint8_t* vertex = s.vertices + static_cast<size_t>(v) * kStride;
        const Point p = PositionOf(vertex);
        for (int axis = 0; axis < 3; ++axis) cards[c].centre[axis] += p[axis];
        ++cards[c].members;
        int16_t corner[2];
        std::memcpy(corner, vertex + kCornerAt, sizeof(corner));
        cards[c].size = std::max(cards[c].size, static_cast<float>(std::abs(static_cast<int>(corner[0]))));
        cards[c].size = std::max(cards[c].size, static_cast<float>(std::abs(static_cast<int>(corner[1]))));
    }
    for (Card& c : cards) {
        for (float& axis : c.centre) axis /= static_cast<float>(std::max(c.members, 1));
    }
    return cards;
}

// The groups' centres; every card's group is set.
std::vector<Point> Group(std::vector<Card>& cards) {
    std::vector<Point> centres;
    size_t top = 0;
    for (size_t i = 1; i < cards.size(); ++i) {
        if (cards[i].centre[2] > cards[top].centre[2]) top = i;
    }
    centres.push_back(cards[top].centre);
    while (centres.size() < static_cast<size_t>(kProxyCards)) {
        size_t farthest = 0;
        float most = 0.0f;
        for (size_t i = 0; i < cards.size(); ++i) {
            float nearest = 3.0e38f;
            for (const Point& c : centres) nearest = std::min(nearest, DistanceSq(cards[i].centre, c));
            if (nearest > most) {
                most = nearest;
                farthest = i;
            }
        }
        if (most <= 0.0f) break;
        centres.push_back(cards[farthest].centre);
    }
    for (int round = 0; round < 8; ++round) {
        std::vector<Point> sum(centres.size(), Point{0.0f, 0.0f, 0.0f});
        std::vector<int> count(centres.size(), 0);
        for (Card& card : cards) {
            float nearest = 3.0e38f;
            for (size_t g = 0; g < centres.size(); ++g) {
                const float d = DistanceSq(card.centre, centres[g]);
                if (d >= nearest) continue;
                nearest = d;
                card.group = static_cast<int32_t>(g);
            }
            for (int axis = 0; axis < 3; ++axis) sum[card.group][axis] += card.centre[axis];
            ++count[card.group];
        }
        for (size_t g = 0; g < centres.size(); ++g) {
            if (count[g] == 0) continue;
            for (int axis = 0; axis < 3; ++axis) centres[g][axis] = sum[g][axis] / static_cast<float>(count[g]);
        }
    }
    return centres;
}

// The card nearest its group's centre, moved there and grown over the group.
void WriteGroup(const Source& s, const ListPlan& plan, const std::vector<Card>& cards, int32_t group,
                const Point& centre, Writer* out) {
    int32_t middle = -1;
    float nearest = 3.0e38f;
    float area = 0.0f;
    for (size_t i = 0; i < cards.size(); ++i) {
        if (cards[i].group != group) continue;
        area += cards[i].size * cards[i].size;
        const float d = DistanceSq(cards[i].centre, centre);
        if (d >= nearest) continue;
        nearest = d;
        middle = static_cast<int32_t>(i);
    }
    if (middle < 0) return;
    const Card& card = cards[middle];
    const float own = std::max(card.size, 1.0f);
    const float grow = std::clamp(std::sqrt(area * kCover) / own, 1.0f, kMaxGrow);

    std::vector<int32_t> made(static_cast<size_t>(plan.span), -1);
    for (int32_t t = 0; t < s.triangles; ++t) {
        if (plan.triangleCard[t] != middle) continue;
        for (int k = 0; k < 3; ++k) {
            const int32_t v = s.indices[t * 3 + k];
            if (made[v] < 0) {
                const uint8_t* from = s.vertices + static_cast<size_t>(v) * kStride;
                made[v] = out->Add(from);
                uint8_t* const to = out->At(static_cast<uint16_t>(made[v]));
                Point p = PositionOf(from);
                for (int axis = 0; axis < 3; ++axis) p[axis] += centre[axis] - card.centre[axis];
                SetPosition(to, p);
                int16_t corner[2];
                std::memcpy(corner, from + kCornerAt, sizeof(corner));
                corner[0] = Pack(static_cast<float>(corner[0]) * grow);
                corner[1] = Pack(static_cast<float>(corner[1]) * grow);
                std::memcpy(to + kCornerAt, corner, sizeof(corner));
            }
            out->indices.push_back(static_cast<uint16_t>(made[v]));
        }
    }
}

// Whether the trunk's triangles turn counterclockwise seen from outside, by the most of its area.
bool OutsideIsCounterclockwise(const Source& s, const std::vector<int32_t>& trunk, const Point& foot) {
    double turned = 0.0;
    for (const int32_t t : trunk) {
        const Point a = PositionOf(s.vertices + static_cast<size_t>(s.indices[t * 3 + 0]) * kStride);
        const Point b = PositionOf(s.vertices + static_cast<size_t>(s.indices[t * 3 + 1]) * kStride);
        const Point c = PositionOf(s.vertices + static_cast<size_t>(s.indices[t * 3 + 2]) * kStride);
        // the level part of the triangle's normal against the way out from the trunk's axis
        const float nx = (b[1] - a[1]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[1] - a[1]);
        const float ny = (b[2] - a[2]) * (c[0] - a[0]) - (b[0] - a[0]) * (c[2] - a[2]);
        const float ox = (a[0] + b[0] + c[0]) / 3.0f - foot[0];
        const float oy = (a[1] + b[1] + c[1]) / 3.0f - foot[1];
        turned += static_cast<double>(nx * ox + ny * oy);
    }
    return turned >= 0.0;
}

void WriteTrunk(const Source& s, const ListPlan& plan, const std::vector<Card>& cards, Writer* out) {
    std::vector<int32_t> trunk;   // triangles
    std::vector<int32_t> used;    // vertices
    for (int32_t t = 0; t < s.triangles; ++t) {
        if (plan.triangleCard[t] >= 0) continue;
        trunk.push_back(t);
        for (int k = 0; k < 3; ++k) used.push_back(s.indices[t * 3 + k]);
    }
    if (trunk.empty() || cards.empty()) return;
    float low = 3.0e38f;
    float high = -3.0e38f;
    for (const int32_t v : used) {
        const float z = PositionOf(s.vertices + static_cast<size_t>(v) * kStride)[2];
        low = std::min(low, z);
        high = std::max(high, z);
    }
    // the foot: the lowest tenth's middle and half width
    Point foot = {0.0f, 0.0f, low};
    int count = 0;
    for (const int32_t v : used) {
        const Point p = PositionOf(s.vertices + static_cast<size_t>(v) * kStride);
        if (p[2] > low + 0.1f * (high - low)) continue;
        foot[0] += p[0];
        foot[1] += p[1];
        ++count;
    }
    foot[0] /= static_cast<float>(std::max(count, 1));
    foot[1] /= static_cast<float>(std::max(count, 1));
    float radius = 0.0f;
    for (const int32_t v : used) {
        const Point p = PositionOf(s.vertices + static_cast<size_t>(v) * kStride);
        if (p[2] > low + 0.1f * (high - low)) continue;
        radius += std::sqrt((p[0] - foot[0]) * (p[0] - foot[0]) + (p[1] - foot[1]) * (p[1] - foot[1]));
    }
    radius /= static_cast<float>(std::max(count, 1));
    Point top = {0.0f, 0.0f, 0.0f};
    for (const Card& c : cards) {
        for (int axis = 0; axis < 3; ++axis) top[axis] += c.centre[axis] / static_cast<float>(cards.size());
    }

    uint16_t ring[2][3];
    for (int end = 0; end < 2; ++end) {
        const Point& centre = end == 0 ? foot : top;
        const float r = end == 0 ? radius : radius * 0.4f;
        for (int side = 0; side < 3; ++side) {
            const float a = 2.0943951f * static_cast<float>(side);   // a third of a turn
            const Point p = {centre[0] + r * std::cos(a), centre[1] + r * std::sin(a), centre[2]};
            int32_t best = used[0];
            float nearest = 3.0e38f;
            for (const int32_t v : used) {
                const float d = DistanceSq(PositionOf(s.vertices + static_cast<size_t>(v) * kStride), p);
                if (d >= nearest) continue;
                nearest = d;
                best = v;
            }
            ring[end][side] = out->Add(s.vertices + static_cast<size_t>(best) * kStride);
            SetPosition(out->At(ring[end][side]), p);
        }
    }
    const bool ccw = OutsideIsCounterclockwise(s, trunk, foot);
    for (int side = 0; side < 3; ++side) {
        const int next = (side + 1) % 3;
        const uint16_t quad[6] = {ring[0][side], ring[0][next], ring[1][next],
                                  ring[0][side], ring[1][next], ring[1][side]};
        for (int t = 0; t < 2; ++t) {
            out->indices.push_back(quad[t * 3]);
            out->indices.push_back(ccw ? quad[t * 3 + 1] : quad[t * 3 + 2]);
            out->indices.push_back(ccw ? quad[t * 3 + 2] : quad[t * 3 + 1]);
        }
    }
}

// A list that is no canopy: its own triangles, its unused vertices left out.
void WriteCopy(const Source& s, int32_t vertexCount, Writer* out) {
    std::vector<int32_t> made(static_cast<size_t>(vertexCount), -1);
    for (int32_t i = 0; i < s.triangles * 3; ++i) {
        const int32_t v = s.indices[i];
        if (made[v] < 0) made[v] = out->Add(s.vertices + static_cast<size_t>(v) * kStride);
        out->indices.push_back(static_cast<uint16_t>(made[v]));
    }
}

}  // namespace

Reduced BuildProxy(const Plan& plan, const uint8_t* vertices, size_t vertexBytes, const uint16_t* indices) {
    Reduced out;
    out.lists = plan.lists;
    const int32_t vertexTotal = static_cast<int32_t>(vertexBytes / kStride);
    for (size_t li = 0; li < plan.lists.size(); ++li) {
        const List& in = plan.lists[li];
        const ListPlan& lp = plan.plans[li];
        List& o = out.lists[li];
        o.baseVertex = static_cast<int32_t>(out.vertices.size() / kStride);
        o.startIndex = static_cast<int32_t>(out.indices.size());
        o.vertexCount = 0;
        o.indexCount = 0;
        if (lp.empty || in.baseVertex < 0 || in.baseVertex >= vertexTotal) continue;
        Source s;
        s.vertices = vertices + static_cast<size_t>(in.baseVertex) * kStride;
        s.indices = indices + in.startIndex;
        s.triangles = in.indexCount / 3;
        Writer w;
        if (lp.copy) {
            int32_t span = 0;
            for (int32_t i = 0; i < s.triangles * 3; ++i) span = std::max(span, static_cast<int32_t>(s.indices[i]) + 1);
            if (in.baseVertex + span > vertexTotal) continue;
            WriteCopy(s, span, &w);
        } else {
            std::vector<Card> cards = CardsOf(s, lp);
            const std::vector<Point> centres = Group(cards);
            WriteTrunk(s, lp, cards, &w);
            for (size_t g = 0; g < centres.size(); ++g) {
                WriteGroup(s, lp, cards, static_cast<int32_t>(g), centres[g], &w);
            }
            out.drawn += static_cast<int>(centres.size());
        }
        o.vertexCount = static_cast<int32_t>(w.vertices.size() / kStride);
        o.indexCount = static_cast<int32_t>(w.indices.size());
        out.vertices.insert(out.vertices.end(), w.vertices.begin(), w.vertices.end());
        out.indices.insert(out.indices.end(), w.indices.begin(), w.indices.end());
    }
    return out;
}

}  // namespace LeafLod
}  // namespace Ext
