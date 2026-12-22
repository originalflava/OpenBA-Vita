// ============================================================================
// src/diag/frame_log.cpp -- DIAGNOSTIC: BANISHED_FRAME_LOG (frame_log.h)
// ============================================================================

#include "diag/frame_log.h"

#include "app/options.h"
#include "platform_time.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>

namespace Diag {
namespace FrameLog {

int32_t g_every = 0;

namespace {

std::atomic<int64_t> g_ticks[kSlots];
int64_t g_from = 0;        // the first frame of this line began here
int32_t g_frames = 0;
double g_distance = 0.0;   // summed
int64_t g_windows = 0;     // summed
int64_t g_walked = 0;      // summed
int64_t g_dirty = 0;       // summed
float g_nearest = 0.0f;
float g_farthest = 0.0f;
double g_slowestMs = 0.0;
int64_t g_before[kSlots] = {};      // g_ticks when the frame began
double g_slowest[kSlots] = {};      // the slowest frame's parts, ms
int64_t g_last = 0;        // the last frame's end
std::atomic<int64_t> g_triangles{ 0 };       // summed
std::atomic<int32_t> g_mostTriangles{ 0 };   // the heaviest frame's, and its vertices
std::atomic<int32_t> g_mostVertices{ 0 };

double Ms(int64_t ticks) {
    static int64_t s_frequency = 0;
    if (s_frequency == 0) Platform::PerfFrequency(&s_frequency);
    return s_frequency > 0 ? 1000.0 * static_cast<double>(ticks) / static_cast<double>(s_frequency) : 0.0;
}

}  // namespace

int64_t Ticks() {
    int64_t t = 0;
    Platform::PerfCounter(&t);
    return t;
}

void Add(Slot slot, int64_t since) {
    g_ticks[slot].fetch_add(Ticks() - since, std::memory_order_relaxed);
}

void CountNodes(int32_t walked, int32_t dirty) {
    g_walked += walked;
    g_dirty += dirty;
}

void CountView(int32_t triangles, int32_t vertices) {
    g_triangles.fetch_add(triangles, std::memory_order_relaxed);
    if (triangles > g_mostTriangles.load(std::memory_order_relaxed)) {
        g_mostTriangles.store(triangles, std::memory_order_relaxed);
        g_mostVertices.store(vertices, std::memory_order_relaxed);
    }
}

void Arm() {
    const char* every = Opt().frameLog;
    g_every = every != nullptr ? static_cast<int32_t>(std::strtol(every, nullptr, 10)) : 0;
}

void EndFrame(float cameraDistance, int32_t openWindows) {
    if (g_every <= 0) return;
    const int64_t now = Ticks();
    if (g_from == 0) {
        // The first frame carries the load: not counted.
        g_from = now;
        g_last = now;
        g_triangles.store(0, std::memory_order_relaxed);
        g_mostTriangles.store(0, std::memory_order_relaxed);
        for (std::atomic<int64_t>& t : g_ticks) t.store(0, std::memory_order_relaxed);
        for (int64_t& t : g_before) t = 0;
        g_walked = 0;
        g_dirty = 0;
        return;
    }
    if (g_frames == 0 || cameraDistance < g_nearest) g_nearest = cameraDistance;
    if (g_frames == 0 || cameraDistance > g_farthest) g_farthest = cameraDistance;
    const double frameMs = Ms(now - g_last);
    const bool slowest = frameMs > g_slowestMs;
    if (slowest) g_slowestMs = frameMs;
    for (int32_t i = 0; i < kSlots; ++i) {
        const int64_t t = g_ticks[i].load(std::memory_order_relaxed);
        if (slowest) g_slowest[i] = Ms(t - g_before[i]);
        g_before[i] = t;
    }
    g_last = now;
    ++g_frames;
    g_distance += cameraDistance;
    g_windows += openWindows;
    if (g_frames < g_every) return;
    const double n = g_frames;
    double ms[kSlots];
    for (int32_t i = 0; i < kSlots; ++i) {
        ms[i] = Ms(g_ticks[i].exchange(0, std::memory_order_relaxed)) / n;
        g_before[i] = 0;
    }
    // "elsewhere" is the part of the slowest frame outside the game's update and draw (the pump, a suspend).
    char worst[160];
    std::snprintf(worst, sizeof(worst),
                  "update %.0f (windows %.0f clean %.0f) draw %.0f (cap %.0f) fence %.0f render thread %.0f elsewhere %.0f",
                  g_slowest[kUpdate], g_slowest[kUIUpdate], g_slowest[kSceneClean], g_slowest[kDraw], g_slowest[kCap],
                  g_slowest[kFence], g_slowest[kEmit], g_slowestMs - g_slowest[kUpdate] - g_slowest[kDraw] - g_slowest[kFence]);
    std::fprintf(stderr,
                 "[FrameLog] %d frames of %.1f ms (slowest %.0f) | update %.1f (windows %.1f clean %.1f) | draw %.1f (cap %.1f) fence %.1f | "
                 "render thread %.1f | scene %.1f windows %.1f | camera %.0f (%.0f to %.0f) | "
                 "triangles %.0fk, most %dk (%dk vertices) | open windows %.1f | clean walks %.0f nodes, %.0f changed | the slowest: %s\n",
                 static_cast<int>(g_frames), Ms(now - g_from) / n, g_slowestMs, ms[kUpdate], ms[kUIUpdate], ms[kSceneClean], ms[kDraw],
                 ms[kCap], ms[kFence], ms[kEmit], ms[kSceneDraw], ms[kUIDraw], g_distance / n, g_nearest, g_farthest,
                 static_cast<double>(g_triangles.exchange(0, std::memory_order_relaxed)) / n / 1000.0,
                 static_cast<int>(g_mostTriangles.exchange(0, std::memory_order_relaxed) / 1000),
                 static_cast<int>(g_mostVertices.load(std::memory_order_relaxed) / 1000), static_cast<double>(g_windows) / n,
                 static_cast<double>(g_walked) / n, static_cast<double>(g_dirty) / n, worst);
    g_walked = 0;
    g_dirty = 0;
    g_from = now;
    g_frames = 0;
    g_distance = 0.0;
    g_windows = 0;
    g_slowestMs = 0.0;
}

}  // namespace FrameLog
}  // namespace Diag
