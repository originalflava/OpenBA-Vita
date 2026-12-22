// ============================================================================
// src/diag/bench.cpp -- NOT RETAIL. bench.h has the contract
// ============================================================================

#include "bench.h"
#include "bench_runs.h"
#include "options.h"

#include "ext/gamepad/gamepad.h"           // Announce
#include "ext/registry.h"
#include "ext/scene_scale/scene_scale.h"   // LastGpuTimes

#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>

namespace Bench {

namespace {

constexpr double kFirstRest = 25.0;   // seconds after the first frame: textures and shaders are still coming in
constexpr double kRest = 2.0;         // after a switch
constexpr double kMeasure = 5.0;
constexpr double kMeasureRun = 20.0;  // the runs that measure one thing

enum class Phase { Off, Rest, Measure, Done };

void (*g_next)(int run) = nullptr;
Phase g_phase = Phase::Off;
bool g_begun = false;
int32_t g_step = 0;            // run 0: 2i the whole, 2i + 1 the live switch i
double g_until = 0.0;
double g_last = 0.0;
Stretch g_stretch;
Stretch g_pixels;
Stretch g_triangles;
int32_t g_kept = 0;            // the live switch's own value
std::string g_words;           // on the screen all the while

double Now() {
    using Clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
}

void Report(const char* format, ...) {
    char line[256];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    std::fprintf(stderr, "[Bench] %s\n", line);
    const char* path = Opt().benchFile;
    std::FILE* f = std::fopen(path != nullptr ? path : "bench.txt", "a");
    if (f == nullptr) return;
    std::fprintf(f, "%s\n", line);
    std::fclose(f);
}

int32_t Set(const Change& change, int32_t value) {
    if (const Ext::ValueKey* key = Ext::FindValueKey(change.key)) {
        const int32_t was = Ext::Value(*key);
        Ext::SetValueAndRecord(*key, value);
        return was;
    }
    const Ext::Entry* entry = Ext::FindEntry(change.key);
    if (entry == nullptr) return value;
    const int32_t was = Ext::Requested(*entry) ? 1 : 0;
    Ext::SetAndRecord(*entry, value != 0);
    return was;
}

bool OnSwitch() {
    return Opt().bench == 0 && (g_step & 1) != 0;
}

std::string NameNow() {
    const int32_t run = Opt().bench;
    if (OnSwitch()) {
        const Change& c = kLive[g_step / 2];
        return std::string(c.key) + "=" + std::to_string(c.value);
    }
    if (run >= 1 && run <= kStartCount) {
        return std::string(kStart[run - 1].key) + "=" + std::to_string(kStart[run - 1].value);
    }
    return "everything on";
}

void Rest(double now, double seconds) {
    g_phase = Phase::Rest;
    g_until = now + seconds;
    const std::string where = Opt().bench == 0
                                  ? std::to_string(g_step + 1) + " of " + std::to_string(2 * kLiveCount + 1)
                                  : NameNow();
    g_words = "Benchmark, part " + std::to_string(Opt().bench + 1) + " of " + std::to_string(kStartCount + 1) + ": " +
              where + ". Please do not touch the buttons";
}

void Finish() {
    g_phase = Phase::Done;
    const int32_t next = Opt().bench + 1;
    if (next > kStartCount) Report("done");
    g_words.clear();
    if (g_next == nullptr) {
        Ext::Gamepad::Announce("The benchmark is done");
        return;
    }
    g_next(next);
    // Still here: the system would not start the game again, so the player does.
    g_words = next > kStartCount ? "The benchmark is done. Please close the game and start it again"
                                 : "Please close the game and start it again for part " + std::to_string(next + 1) +
                                       " of " + std::to_string(kStartCount + 1);
}

}  // namespace

void SetNext(void (*next)(int run)) {
    g_next = next;
}

void FrameDrawn() {
    if (Opt().bench < 0) return;
    if (g_phase == Phase::Done) {
        if (!g_words.empty()) Ext::Gamepad::Announce(g_words);
        return;
    }
    const double now = Now();
    const double ms = (now - g_last) * 1000.0;
    g_last = now;
    if (!g_begun) {
        g_begun = true;
        Rest(now, kFirstRest);
        return;
    }
    if (g_phase == Phase::Measure || g_until - now < kFirstRest - 5.0) Ext::Gamepad::Announce(g_words);
    if (g_phase == Phase::Rest) {
        if (now < g_until) return;
        g_phase = Phase::Measure;
        g_until = now + (Opt().bench == 0 ? kMeasure : kMeasureRun);
        g_stretch.Clear();
        g_pixels.Clear();
        g_triangles.Clear();
        return;
    }
    g_stretch.Add(static_cast<float>(ms));
    float pixels = 0.0f;
    float view = 0.0f;
    float triangles = 0.0f;
    if (Ext::SceneScale::LastGpuTimes(&pixels, &view, &triangles)) {
        g_pixels.Add(pixels);
        g_triangles.Add(triangles);
    }
    if (now < g_until) return;

    const float mean = g_stretch.Mean();
    Report("run %d, %-24s %5.1f fps, %5.1f ms a frame, slow ones %5.1f, GPU pixels %5.1f, triangles %5.1f (%d frames)",
           Opt().bench, NameNow().c_str(), static_cast<double>(mean > 0.0f ? 1000.0f / mean : 0.0f),
           static_cast<double>(mean), static_cast<double>(g_stretch.Slow()), static_cast<double>(g_pixels.Mean()),
           static_cast<double>(g_triangles.Mean()), static_cast<int>(g_stretch.Frames()));
    if (Opt().bench != 0) {
        Finish();
        return;
    }
    if (OnSwitch()) Set(kLive[g_step / 2], g_kept);
    ++g_step;
    if (g_step > 2 * kLiveCount) {
        Finish();
        return;
    }
    if (OnSwitch()) g_kept = Set(kLive[g_step / 2], kLive[g_step / 2].value);
    Rest(now, kRest);
}

}  // namespace Bench
