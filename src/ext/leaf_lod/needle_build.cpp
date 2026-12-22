// ============================================================================
// src/ext/leaf_lod/needle_build.cpp -- ext.leaf_lod_pine_percent's edge collapse (needle_build.h)
// ============================================================================
// NOT RETAIL. No engine types.
// ============================================================================
#include "ext/leaf_lod/needle_build.h"
#include "ext/leaf_lod/leaf_lod_build.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Ext {
namespace LeafLod {

namespace {

constexpr float kNever = 1.0e9f;
constexpr float kTurn  = 0.2f;   // a triangle's normal may not turn past this cosine

// A vertex in position and weighted texture coordinate.
struct Point {
    float at[5];
};

struct Triangle {
    uint16_t v[3];
    bool Has(uint16_t x) const { return v[0] == x || v[1] == x || v[2] == x; }
};

float Dot5(const Point& a, const Point& b) {
    float sum = 0.0f;
    for (int i = 0; i < 5; ++i) sum += a.at[i] * b.at[i];
    return sum;
}

Point Minus(const Point& a, const Point& b) {
    Point r;
    for (int i = 0; i < 5; ++i) r.at[i] = a.at[i] - b.at[i];
    return r;
}

float SegmentDistanceSq(const Point& p, const Point& a, const Point& b) {
    const Point e = Minus(b, a);
    const Point d = Minus(p, a);
    const float length = Dot5(e, e);
    const float t = length > 0.0f ? std::min(1.0f, std::max(0.0f, Dot5(d, e) / length)) : 0.0f;
    Point off;
    for (int i = 0; i < 5; ++i) off.at[i] = d.at[i] - e.at[i] * t;
    return Dot5(off, off);
}

float TriangleDistanceSq(const Point& p, const Point& a, const Point& b, const Point& c) {
    const Point ab = Minus(b, a);
    const Point ac = Minus(c, a);
    const Point ap = Minus(p, a);
    const float d00 = Dot5(ab, ab);
    const float d01 = Dot5(ab, ac);
    const float d11 = Dot5(ac, ac);
    const float d20 = Dot5(ap, ab);
    const float d21 = Dot5(ap, ac);
    const float den = d00 * d11 - d01 * d01;
    if (den > 1.0e-12f) {
        const float s = (d11 * d20 - d01 * d21) / den;
        const float t = (d00 * d21 - d01 * d20) / den;
        if (s >= 0.0f && t >= 0.0f && s + t <= 1.0f) {
            Point off;
            for (int i = 0; i < 5; ++i) off.at[i] = ap.at[i] - ab.at[i] * s - ac.at[i] * t;
            return Dot5(off, off);
        }
    }
    return std::min(SegmentDistanceSq(p, a, b), std::min(SegmentDistanceSq(p, b, c), SegmentDistanceSq(p, c, a)));
}

class Thinner {
public:
    Thinner(const uint8_t* vertices, int32_t vertexCount, const uint16_t* indices, int32_t indexCount, float error)
        : _points(static_cast<size_t>(vertexCount)), _around(_points.size()), _standsFor(_points.size()),
          _limitSq(error * error) {
        for (size_t i = 0; i < _points.size(); ++i) {
            int16_t position[3];
            int16_t uv[2];
            std::memcpy(position, vertices + i * kStride, sizeof(position));
            std::memcpy(uv, vertices + i * kStride + kUvAt, sizeof(uv));
            for (int k = 0; k < 3; ++k) _points[i].at[k] = static_cast<float>(position[k]) / 512.0f;
            for (int k = 0; k < 2; ++k) _points[i].at[3 + k] = static_cast<float>(uv[k]) / 512.0f * kUvWeight;
        }
        for (int32_t i = 0; i + 2 < indexCount; i += 3) {
            const int32_t at = static_cast<int32_t>(_triangles.size());
            const Triangle t{ { indices[i], indices[i + 1], indices[i + 2] } };
            _triangles.push_back(t);
            _alive.push_back(true);
            for (const uint16_t v : t.v) _around[v].push_back(at);
        }
        _count = static_cast<int32_t>(_triangles.size());
        for (const Triangle& t : _triangles) AddEdges(t);
        for (Edge& e : _edges) e.cost = Cost(e.from, e.to);
    }

    int32_t Count() const { return _count; }

    void Append(std::vector<uint16_t>& out) const {
        for (size_t i = 0; i < _triangles.size(); ++i) {
            if (_alive[i]) out.insert(out.end(), _triangles[i].v, _triangles[i].v + 3);
        }
    }

    // One collapse, the cheapest. False: none is left within the cap.
    bool Step() {
        const Edge* best = nullptr;
        for (const Edge& e : _edges) {
            if (best == nullptr || e.cost < best->cost) best = &e;
        }
        if (best == nullptr || best->cost > _limitSq) return false;
        Collapse(best->from, best->to);
        return true;
    }

private:
    struct Edge {
        uint16_t from;
        uint16_t to;
        float    cost;   // squared; kNever: not to be done
    };

    void AddEdge(uint16_t from, uint16_t to) {
        for (const Edge& e : _edges) {
            if (e.from == from && e.to == to) return;
        }
        if (from != to) _edges.push_back(Edge{ from, to, kNever });
    }

    void AddEdges(const Triangle& t) {
        for (int i = 0; i < 3; ++i) {
            AddEdge(t.v[i], t.v[(i + 1) % 3]);
            AddEdge(t.v[(i + 1) % 3], t.v[i]);
        }
    }

    void Normal(const Triangle& t, float* n) const {
        const Point a = Minus(_points[t.v[1]], _points[t.v[0]]);
        const Point b = Minus(_points[t.v[2]], _points[t.v[0]]);
        n[0] = a.at[1] * b.at[2] - a.at[2] * b.at[1];
        n[1] = a.at[2] * b.at[0] - a.at[0] * b.at[2];
        n[2] = a.at[0] * b.at[1] - a.at[1] * b.at[0];
    }

    bool Turns(const Triangle& before, const Triangle& after) const {
        float a[3];
        float b[3];
        Normal(before, a);
        Normal(after, b);
        const float dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        const float lengths = std::sqrt((a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) *
                                        (b[0] * b[0] + b[1] * b[1] + b[2] * b[2]));
        return dot < kTurn * lengths;
    }

    // How far `p` is from the triangles in _near, no closer than `atLeast` (a smaller answer changes nothing).
    float NearestSq(uint16_t p, float atLeast) const {
        float best = kNever;
        for (const Triangle& t : _near) {
            best = std::min(best, TriangleDistanceSq(_points[p], _points[t.v[0]], _points[t.v[1]], _points[t.v[2]]));
            if (best <= atLeast) return atLeast;
        }
        return best;
    }

    float Cost(uint16_t from, uint16_t to) {
        _near.clear();
        for (const int32_t i : _around[from]) {
            if (_triangles[i].Has(to)) continue;
            Triangle moved = _triangles[i];
            for (uint16_t& v : moved.v) {
                if (v == from) v = to;
            }
            if (Turns(_triangles[i], moved)) return kNever;
            _near.push_back(moved);
        }
        for (const int32_t i : _around[to]) {
            if (!_triangles[i].Has(from)) _near.push_back(_triangles[i]);
        }
        if (_near.empty()) return kNever;
        float worst = NearestSq(from, 0.0f);
        for (const uint16_t p : _standsFor[from]) {
            if (worst > _limitSq) return kNever;
            worst = NearestSq(p, worst);
        }
        return worst > _limitSq ? kNever : worst;
    }

    void Drop(uint16_t vertex, int32_t triangle) {
        std::vector<int32_t>& around = _around[vertex];
        around.erase(std::remove(around.begin(), around.end(), triangle), around.end());
    }

    void Collapse(uint16_t from, uint16_t to) {
        // every vertex around the two: the costs of its edges are worked out again
        std::vector<uint16_t> touched;
        for (const uint16_t end : { from, to }) {
            for (const int32_t i : _around[end]) touched.insert(touched.end(), _triangles[i].v, _triangles[i].v + 3);
        }
        const std::vector<int32_t> mine = _around[from];
        for (const int32_t i : mine) {
            Triangle& t = _triangles[i];
            if (t.Has(to)) {
                for (const uint16_t v : t.v) Drop(v, i);
                _alive[i] = false;
                --_count;
                continue;
            }
            for (uint16_t& v : t.v) {
                if (v == from) v = to;
            }
            _around[to].push_back(i);
        }
        _around[from].clear();
        _standsFor[to].push_back(from);
        _standsFor[to].insert(_standsFor[to].end(), _standsFor[from].begin(), _standsFor[from].end());
        _standsFor[from].clear();

        std::sort(touched.begin(), touched.end());
        const auto isTouched = [&touched](uint16_t v) { return std::binary_search(touched.begin(), touched.end(), v); };
        _edges.erase(std::remove_if(_edges.begin(), _edges.end(),
                                    [&](const Edge& e) { return isTouched(e.from) && isTouched(e.to); }),
                     _edges.end());
        for (size_t k = 0; k < touched.size(); ++k) {
            if (k > 0 && touched[k] == touched[k - 1]) continue;
            for (const int32_t i : _around[touched[k]]) AddEdges(_triangles[i]);
        }
        for (Edge& e : _edges) {
            if (isTouched(e.from) || isTouched(e.to)) e.cost = Cost(e.from, e.to);
        }
    }

    std::vector<Point>                 _points;
    std::vector<Triangle>              _triangles;
    std::vector<bool>                  _alive;
    std::vector<std::vector<int32_t>>  _around;      // by vertex: its living triangles
    std::vector<std::vector<uint16_t>> _standsFor;   // by vertex: the ones moved onto it
    std::vector<Edge>                  _edges;
    std::vector<Triangle>              _near;        // Cost's scratch
    float                              _limitSq;
    int32_t                            _count = 0;
};

}  // namespace

Needles ThinNeedles(const uint8_t* vertices, int32_t vertexCount, const uint16_t* indices, int32_t indexCount,
                    const NeedleLimits& limits, int levels) {
    Needles r;
    if (vertices == nullptr || vertexCount <= 0 || indexCount < 3 || indexCount % 3 != 0 || levels < 1) return r;
    for (int32_t i = 0; i < indexCount; ++i) {
        if (indices[i] >= vertexCount) return r;
    }
    Thinner thinner(vertices, vertexCount, indices, indexCount, limits.error);
    r.before = thinner.Count();
    int32_t placed = -1;
    bool more = true;
    for (int n = 1; n <= levels; ++n) {
        const float progress = static_cast<float>(n) / static_cast<float>(levels);
        const float share = 1.0f - progress * (1.0f - limits.share);
        const int32_t target = static_cast<int32_t>(std::lround(static_cast<float>(r.before) * share));
        while (more && thinner.Count() > target) more = thinner.Step();
        if (thinner.Count() != placed) {
            placed = thinner.Count();
            NeedleLevel level;
            level.startIndex = static_cast<int32_t>(r.indices.size());
            level.indexCount = placed * 3;
            thinner.Append(r.indices);
            r.levels.push_back(level);
        } else {
            r.levels.push_back(r.levels.back());
        }
    }
    r.after = placed;
    return r;
}

}  // namespace LeafLod
}  // namespace Ext
