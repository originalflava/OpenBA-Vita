// ============================================================================
// src/ext/draw_gather/clean_list.h -- ext.clean_list: the nodes Scene::Clean has to look at (pure)
// ============================================================================
// NOT RETAIL (docs/VITA_LIMITS.md, "round4 run"). Standard C++ only: tests/unit/ext_clean_list_test.cpp.
//
// Scene::Clean walks every node of the scene to find the few whose geometry changed: ~25000 nodes for ~60 on
// a small town, 5.5-6.8 ms a frame on the PS Vita, nearly all of it cache misses. With the row on, whoever
// changes a geometry says so (Graphics::Geometry::MarkDirty, into MarkLog), and a pass visits only
//   * the nodes whose geometry was marked since the last pass,
//   * the nodes added since (Graphics::SceneAddLog),
//   * the nodes the last pass left with something still to roll (retail's two-frame flags).
// The order is retail's: ascending node ids, and a node marked while the pass runs is visited in the same
// pass when the walk would still have reached it, in the next one otherwise.
//
// A mark carries the object and the id the object last had. Both may be stale by the time it is read; the
// caller compares the node's live object before it touches anything.
// ============================================================================
#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Ext {
namespace CleanList {

struct Mark {
    const void* object;
    int32_t     id;
};

// The marks, from any thread. Past the capacity only `overflow` is raised: the next pass walks everything.
class MarkLog {
public:
    static constexpr int32_t kCapacity = 8192;

    void Note(const void* object, int32_t id) {
        Lock();
        if (_count.load(std::memory_order_relaxed) < kCapacity) {
            _marks[_count.load(std::memory_order_relaxed)] = Mark{ object, id };
            _count.fetch_add(1, std::memory_order_relaxed);
        } else {
            _overflow = true;
        }
        Unlock();
    }

    bool Pending() const { return _count.load(std::memory_order_relaxed) != 0; }

    // Appends the marks to `out` and empties the log. True: some were lost.
    bool Drain(std::vector<Mark>& out) {
        Lock();
        out.insert(out.end(), _marks, _marks + _count.load(std::memory_order_relaxed));
        const bool overflow = _overflow;
        _count.store(0, std::memory_order_relaxed);
        _overflow = false;
        Unlock();
        return overflow;
    }

private:
    void Lock() {
        while (_lock.test_and_set(std::memory_order_acquire)) {
        }
    }
    void Unlock() { _lock.clear(std::memory_order_release); }

    std::atomic_flag     _lock = ATOMIC_FLAG_INIT;
    std::atomic<int32_t> _count{ 0 };
    bool                 _overflow = false;
    Mark                 _marks[kCapacity];
};

// The node ids due, and one pass over them.
class DueList {
public:
    // `id` is visited by the next pass.
    void Add(int32_t id) { _next.push_back(id); }

    void Clear() {
        _now.clear();
        _next.clear();
    }

    // Everything added so far, sorted, once each; the pass below runs over it.
    void Begin() {
        _now.swap(_next);
        _next.clear();
        std::sort(_now.begin(), _now.end());
        _now.erase(std::unique(_now.begin(), _now.end()), _now.end());
    }

    // Between Begin and Pass.
    bool Has(int32_t id) const { return std::binary_search(_now.begin(), _now.end(), id); }
    void Insert(int32_t id) { InsertAfter(0, id); }

    // visit(id): true when the node is due again next time. more(add) is called after each visit and may call
    // add(id) for nodes marked meanwhile.
    template <class Visit, class More>
    void Pass(Visit&& visit, More&& more) {
        for (size_t k = 0; k < _now.size(); ++k) {
            const int32_t id = _now[k];
            if (visit(id)) _next.push_back(id);
            more([this, k, id](int32_t marked) {
                if (marked > id) {
                    InsertAfter(k + 1, marked);
                } else {
                    _next.push_back(marked);
                }
            });
        }
        _now.clear();
    }

    size_t Waiting() const { return _next.size(); }

private:
    void InsertAfter(size_t from, int32_t id) {
        const auto at = std::lower_bound(_now.begin() + static_cast<std::ptrdiff_t>(from), _now.end(), id);
        if (at == _now.end() || *at != id) _now.insert(at, id);
    }

    std::vector<int32_t> _now;
    std::vector<int32_t> _next;
};

}  // namespace CleanList
}  // namespace Ext
