#pragma once
// ============================================================================
// src/diag/bench_runs.h -- what the benchmark compares (bench.h; pure, unit-tested)
// ============================================================================
// NOT RETAIL. Two kinds. A switch that works at once is turned off and on again in one run. One that is read when
// the game starts gets a run of its own: the platform starts the game again with that one line changed.

#include <algorithm>
#include <cstdint>
#include <vector>

namespace Bench {

struct Change {
    const char* key;     // without `ext.`
    int32_t value;       // while it is measured
};

// Run 0, one after another, each between two stretches with everything as it was.
constexpr Change kLive[] = {
    { "terrain_lod", 0 },    { "leaf_lod", 0 },        { "grounded_light", 0 }, { "color_boost", 0 },
    { "simple_water", 0 },   { "lod_distance", 0 },    { "scene_scale_percent", 60 }, { "scene_scale_percent", 67 },
};
constexpr int32_t kLiveCount = static_cast<int32_t>(sizeof(kLive) / sizeof(kLive[0]));

// Runs 1 to kStartCount.
constexpr Change kStart[] = {
    { "draw_cache", 0 },      { "spare_memory", 0 }, { "thread_cores", 0 }, { "fast_shaders", 0 },
    { "direct_textures", 0 }, { "half_shaders", 0 }, { "scene_msaa", 1 },
};
constexpr int32_t kStartCount = static_cast<int32_t>(sizeof(kStart) / sizeof(kStart[0]));

// For every run: nothing that holds the frame rate or changes the picture's size by itself.
struct Fixed {
    const char* key;
    const char* value;
};
constexpr Fixed kFixed[] = {
    { "VideoVSync", "false" },
    { "ext.fps_cap", "0" },
    { "ext.scene_scale_auto", "0" },
    { "ext.scene_scale_percent", "75" },
};

// The frame times of one stretch, milliseconds.
class Stretch {
public:
    void Add(float ms) { _ms.push_back(ms); }
    void Clear() { _ms.clear(); }
    int32_t Frames() const { return static_cast<int32_t>(_ms.size()); }

    float Mean() const {
        float sum = 0.0f;
        for (const float ms : _ms) sum += ms;
        return _ms.empty() ? 0.0f : sum / static_cast<float>(_ms.size());
    }

    // The frame only one in twenty is slower than.
    float Slow() const {
        if (_ms.empty()) return 0.0f;
        std::vector<float> sorted = _ms;
        std::sort(sorted.begin(), sorted.end());
        return sorted[(sorted.size() - 1) * 95 / 100];
    }

private:
    std::vector<float> _ms;
};

}  // namespace Bench
