// ============================================================================
// src/platform/vita/launch_vita.cpp -- the launch file and the Vita's settings defaults (NOT RETAIL)
// ============================================================================
// launch_vita.h has the rules. No POSIX twin: a Vita file with no twin of the same name is added
// (src/platform/vita/README.md).
// ============================================================================

#include "launch_vita.h"
#include "platform/android/phone_seed.h"   // MissingSeedLines: the phone's rule, header-only and pure

#include "bench.h"        // src/diag: the benchmark's next run
#include "bench_runs.h"

#include <psp2/appmgr.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <dirent.h>
#include <sys/stat.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace Platform {
namespace Vita {

namespace {

// The player's file first, so a launch file can be added or changed without reinstalling the VPK.
const char* const kLaunchFiles[] = {
    "ux0:data/OpenBA/launch.txt",
    "app0:launch.txt",
};

const char kSettingsDir[] = "ux0:data/OpenBA/Documents/Banished";
const char kSettingsPath[] = "ux0:data/OpenBA/Documents/Banished/settings.cfg";

// The Vita defaults (the phone's, docs/android/README.md, for a device that is smaller still): no
// MSAA, shadows off (Shadow Quality = None) and the smallest sun map should they be turned on; the
// graphics extensions that cost time on every frame off (ambient occlusion, depth of field, the
// better trees, water, clouds and terrain, the larger shadow map);
// the wider zoom, the camera angle and the fog distance off, as on a phone; the shadow map on
// alternate frames and the water's reflection on every 8th while the view is still, the reflection at
// retail's low detail (only the objects of detail id 0, cull.cpp); the frame rate held to 30; the
// textures loaded at Quarter (drop 2: the first town ran the 112 MB of video memory and the 244 MB of
// user memory out at Half under VkVita, docs/VITA_LIMITS.md §3). No release check: the Vita build has
// no network (net_vita.cpp). Each one is a row of Options and stays the player's.
const char kVitaSettings[] =
    "GameEdgeScroll=false\n"
    "VideoMultisample=0\n"
    "VideoShadowScalar=2\n"
    "VideoShaderDetail=0\n"
    "VideoReflectionDetail=0\n"
    "ext.ambient_occlusion=0\n"
    "ext.depth_of_field=0\n"
    "ext.better_trees=0\n"
    "ext.better_water=0\n"
    "ext.better_clouds=0\n"
    "ext.fancy_terrain=0\n"
    "ext.max_shadow_res=0\n"
    "ext.better_camera=0\n"
    "ext.camera_angle=0\n"
    "ext.no_fog=0\n"
    "ext.staggered_passes=1\n"
    "ext.staggered_passes_reflection=8\n"
    "ext.fps_cap=1\n"
    "ext.fps_cap_rate=30\n"
    "ext.texture_quality=1\n"
    "ext.texture_quality_drop=2\n"
    "ext.lod_distance=1\n"
    "ext.lod_distance_percent=50\n"
    "ext.water_cull=1\n"
    "ext.touch_pan=1\n"
    "ext.gamepad=1\n"
    "ext.scene_scale=1\n"
    "ext.scene_scale_percent=75\n"
    "ext.winter_ice=0\n"
    "ext.map_edge_fade=0\n"
    "ext.upload_swap=1\n"
    "ext.clean_list=1\n"
    "ext.render_pipe_steady=1\n"
    "ext.staggered_passes_sky=1\n"
    "ext.leaf_lod=1\n"
    "ext.leaf_lod_start=12\n"
    "ext.leaf_lod_end=45\n"
    "ext.leaf_lod_pine_percent=45\n"
    "ext.leaf_lod_proxy=60\n"
    "ext.lod_distance_clutter=80\n"
    "ext.once_a_frame=1\n"
    "ext.place_marks=1\n"
    "ext.touch_pan_confirm=1\n"
    "ext.half_shaders=1\n"
    "ext.light_terrain=1\n"
    "ext.terrain_lod=1\n"
    "ext.terrain_late_leaves=1\n"
    "ext.simple_water=1\n"
    "ext.scene_scale_auto=60\n"
    "ext.texture_quality_focus_mb=24\n"
    "ext.color_boost=1\n"
    "ext.color_boost_level=1\n"
    "ext.fast_shaders=1\n"
    "ext.direct_textures=1\n"
    "ext.draw_cache=1\n"
    "ext.spare_memory=1\n"
    "ext.thread_cores=1\n"
    "ext.grounded_light=1\n"
    "ext.scene_scale_sharpen=1\n"
    "ext.place_snap=1\n"
    "ext.alert_cycle=1\n"
    "ext.inspect_badge=1\n"
    "ext.panel_dock=1\n"
    "ext.show_grid=1\n"
    "ext.show_grid_placing=1\n"
    "ext.dynamic_professions=1\n"
    "ext.building_finder=1\n"
    "ext.item_limits=1\n"
    "ext.phone_menu=1\n"
    "ext.phone_menu_safe_margin=0\n"
    "ext.update_check=0\n";

// A default changed after players had the older one: rewritten once (the marker file records the
// revision done), then the player's again; a file at an older revision gets only the newer rows.
// Revision 2: texture_quality_drop 1 -> 2. Revision 3: shadows off (retail's Options > Shadow
// Quality = None, VideoShaderDetail=0: no sun-map pass, no casters, the unshadowed pixel programs;
// docs/android/P8_SHADOWS_RELEASE.md) and the smallest sun map should they be turned back on (the
// quitfix run drew a 1024x1024 sun map every frame at 2.2 fps, docs/VITA_LIMITS.md). Revision 4: the
// water's reflection at low detail and on every 8th frame of a still view (its scene was one of the
// town frame's three, docs/VITA_LIMITS.md). Revision 5: meshes take their lighter detail levels at half
// retail's distances (ext.lod_distance; the nodrain run's main view drew ~222k triangles). Revision 6:
// water out of view is not drawn (ext.water_cull: the flipcopy run copied every town frame for a river
// off the screen) and a finger dragged over the map moves it (ext.touch_pan). Revision 7: the town is drawn at
// 720x408 under a full-size interface (ext.scene_scale: the round1 run's pixel half took 40 to 185 ms a frame), the
// ice picture off (ext.winter_ice draws every river twice; people still walk on ice) and the buttons work
// (ext.gamepad). Revision 8: the video settings back to the fast ones once (the round2 run's player had tried 4x
// multisampling with full-size shadows: 6 fps, docs/VITA_LIMITS.md) and the windows' controls the size of a finger
// (ext.phone_menu, without its inset: the Vita's screen has square corners). Revision 9 (the round4 run,
// docs/VITA_LIMITS.md): the map's rim fade off (this path does not draw it), the minimap's pictures sent without a
// GPU wait (ext.upload_swap), only the changed objects cleaned (ext.clean_list), the overlap's steadier switch, a
// sky-only reflection held while the view moves, and lighter trees from the zoom the game is played at, pines too.
// Revision 10 (docs/VITA_LIMITS.md, Round 6): the round's shader, water, far detail, texture and touch rows.
// Revision 11 (Round 7): the renderer's own savings, the light at the walls, the pad's helpers, and four windows
// that were waiting in the Extensions list. L held while the game starts puts its keys back (kRound7Off).
// The marker is beside settings.cfg: at its old place, between the logs, it was taken off the card with them and
// every revision ran again over the player's own choices.
const int  kSeedRevision = 11;
const char kSeedRevisionPath[] = "ux0:data/OpenBA/Documents/Banished/settings_seed_rev.txt";
const char kOldSeedRevisionPath[] = "ux0:data/OpenBA/settings_seed_rev.txt";
const char kRevision8Key[] = "ext.phone_menu_safe_margin=";   // a settings.cfg with it has had revision 8
struct RevisedKey {
    int         revision;
    const char* key;
    const char* value;
};
const RevisedKey kRevisedKeys[] = {
    { 2, "ext.texture_quality_drop", "2" },
    { 3, "VideoShaderDetail",        "0" },
    { 3, "VideoShadowScalar",        "2" },
    { 4, "VideoReflectionDetail",    "0" },
    { 4, "ext.staggered_passes_reflection", "8" },
    { 5, "ext.lod_distance",         "1" },
    { 5, "ext.lod_distance_percent", "50" },
    { 6, "ext.water_cull",           "1" },
    { 6, "ext.touch_pan",            "1" },
    { 7, "ext.scene_scale",          "1" },
    { 7, "ext.scene_scale_percent",  "75" },
    { 7, "ext.winter_ice",           "0" },
    { 7, "ext.gamepad",              "1" },
    { 8, "VideoMultisample",         "0" },
    { 8, "VideoTextureFilter",       "0" },
    { 8, "VideoShadowScalar",        "2" },
    { 8, "VideoShaderDetail",        "0" },
    { 8, "VideoReflectionDetail",    "0" },
    { 8, "VideoVSync",               "true" },
    { 8, "ext.phone_menu",           "1" },
    { 8, "ext.phone_menu_safe_margin", "0" },
    { 9, "ext.map_edge_fade",        "0" },
    { 9, "ext.upload_swap",          "1" },
    { 9, "ext.clean_list",           "1" },
    { 9, "ext.render_pipe_steady",   "1" },
    { 9, "ext.staggered_passes_sky", "1" },
    { 9, "ext.leaf_lod_start",       "12" },
    { 9, "ext.leaf_lod_end",         "45" },
    { 9, "ext.leaf_lod_pine_percent", "45" },
    { 10, "ext.once_a_frame",        "1" },
    { 10, "ext.place_marks",         "1" },
    { 10, "ext.touch_pan_confirm",   "1" },
    { 10, "ext.half_shaders",        "1" },
    { 10, "ext.light_terrain",       "1" },
    { 10, "ext.terrain_lod",         "1" },
    { 10, "ext.terrain_late_leaves", "1" },
    { 10, "ext.simple_water",        "1" },
    { 10, "ext.leaf_lod_proxy",      "80" },
    { 10, "ext.lod_distance_clutter", "80" },
    { 10, "ext.scene_scale_auto",    "60" },
    { 10, "ext.texture_quality_focus_mb", "8" },
    { 10, "ext.color_boost",         "1" },
    { 10, "ext.color_boost_level",   "1" },
    { 11, "ext.leaf_lod_proxy",      "60" },
    { 11, "ext.texture_quality_focus_mb", "24" },
    { 11, "ext.fast_shaders",        "1" },
    { 11, "ext.direct_textures",     "1" },
    { 11, "ext.draw_cache",          "1" },
    { 11, "ext.spare_memory",        "1" },
    { 11, "ext.thread_cores",        "1" },
    { 11, "ext.grounded_light",      "1" },
    { 11, "ext.scene_scale_sharpen", "1" },
    { 11, "ext.place_snap",          "1" },
    { 11, "ext.alert_cycle",         "1" },
    { 11, "ext.inspect_badge",       "1" },
    { 11, "ext.panel_dock",          "1" },
    { 11, "ext.show_grid",           "1" },
    { 11, "ext.show_grid_placing",   "1" },
    { 11, "ext.dynamic_professions", "1" },
    { 11, "ext.building_finder",     "1" },
    { 11, "ext.item_limits",         "1" },
};
const int kRound7 = 11;

// The safe start: revision 11's keys as they were before it, and the two of the round that ship off.
struct OldValue {
    const char* key;
    const char* value;
};
const OldValue kRound7Off[] = {
    { "ext.leaf_lod_proxy",      "80" },
    { "ext.texture_quality_focus_mb", "8" },
    { "ext.fast_shaders",        "0" },
    { "ext.direct_textures",     "0" },
    { "ext.draw_cache",          "0" },
    { "ext.spare_memory",        "0" },
    { "ext.thread_cores",        "0" },
    { "ext.grounded_light",      "0" },
    { "ext.scene_scale_sharpen", "0" },
    { "ext.place_snap",          "0" },
    { "ext.alert_cycle",         "0" },
    { "ext.inspect_badge",       "0" },
    { "ext.panel_dock",          "0" },
    { "ext.show_grid",           "0" },
    { "ext.show_grid_placing",   "0" },
    { "ext.dynamic_professions", "0" },
    { "ext.building_finder",     "0" },
    { "ext.item_limits",         "0" },
    { "ext.scene_msaa",          "0" },
    { "ext.auto_builders",       "0" },
};

// The benchmark (src/diag/bench.h): the number of the run to come, there only between two launches of ours, and the
// player's settings while it lasts.
const char kBenchNextPath[] = "ux0:data/OpenBA/bench_next.txt";
const char kBenchKeptPath[] = "ux0:data/OpenBA/Documents/Banished/settings_before_bench.cfg";
const char kBenchResults[] = "ux0:data/OpenBA/bench.txt";

// What was done, for LogLaunchNotes: EnterRunDirectory runs before the log files are open.
std::string g_launchNote;
std::string g_settingsNote;
std::string g_revisedNote;
std::string g_heldNote;

bool ReadWholeFile(const char* path, std::string* out) {
    FILE* f = std::fopen(path, "rb");
    if (f == nullptr) return false;
    char buf[4096];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        out->append(buf, n);
    }
    std::fclose(f);
    return true;
}

bool WriteWholeFile(const char* path, const std::string& text) {
    FILE* f = std::fopen(path, "wb");
    if (f == nullptr) return false;
    const bool whole = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    return std::fclose(f) == 0 && whole;
}

// Every `key=` line of a settings.cfg gets the value; one is added when it has none.
void SetLine(std::string& text, const char* key, const std::string& value) {
    const std::string prefix = std::string(key) + "=";
    const std::string line = prefix + value;
    size_t at = 0;
    bool found = false;
    while ((at = text.find(prefix, at)) != std::string::npos) {
        if (at != 0 && text[at - 1] != '\n') {
            at += prefix.size();
            continue;
        }
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        text.replace(at, end - at, line);
        found = true;
        at += line.size();
    }
    if (found) return;
    if (!text.empty() && text.back() != '\n') text += '\n';
    text += line + "\n";
}

constexpr uint32_t kLeft = SCE_CTRL_LTRIGGER | SCE_CTRL_L1;
constexpr uint32_t kRight = SCE_CTRL_RTRIGGER | SCE_CTRL_R1;

uint32_t ShouldersNow() {
    SceCtrlData data;
    std::memset(&data, 0, sizeof(data));
    if (sceCtrlPeekBufferPositive(0, &data, 1) <= 0) return 0;
    return data.buttons & (kLeft | kRight);
}

// L and R held while the game starts. The system can hand the buttons over late (a Round 7 start with R held saw
// none in its first moments), so it looks for a second, and a little longer for the other one once one is down.
uint32_t HeldButtons() {
    constexpr int kStepMs = 16;
    uint32_t held = 0;
    int left = 1000;
    while (left > 0) {
        const uint32_t now = ShouldersNow();
        if (held == 0 && now != 0) left = 200;
        held |= now;
        sceKernelDelayThread(kStepMs * 1000);
        left -= kStepMs;
    }
    return held;
}

// Whether this start has had its answer from the buttons, so that WatchHeldButtons leaves it alone.
bool g_startDecided = false;

std::string Trim(const std::string& s) {
    size_t b = 0;
    size_t e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r')) --e;
    return s.substr(b, e - b);
}

}  // namespace

void ApplyLaunchFile() {
    std::string text;
    const char* used = nullptr;
    for (const char* path : kLaunchFiles) {
        if (ReadWholeFile(path, &text)) {
            used = path;
            break;
        }
    }
    if (used == nullptr) {
        g_launchNote = "no launch file (ux0:data/OpenBA/launch.txt, app0:launch.txt)";
        return;
    }
    std::string set;
    std::string kept;
    std::string skipped;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        const std::string line = Trim(text.substr(start, end - start));
        start = end + 1;
        if (line.empty() || line[0] == '#') continue;
        const size_t eq = line.find('=');
        const std::string key = Trim(line.substr(0, eq == std::string::npos ? line.size() : eq));
        if (eq == std::string::npos || key.compare(0, 9, "BANISHED_") != 0 || key.size() == 9) {
            skipped += skipped.empty() ? key : " " + key;
            continue;
        }
        const std::string value = Trim(line.substr(eq + 1));
        if (std::getenv(key.c_str()) != nullptr) {
            kept += kept.empty() ? key : " " + key;
            continue;
        }
        setenv(key.c_str(), value.c_str(), 0);
        set += (set.empty() ? "" : " ") + key + "=" + value;
    }
    g_launchNote = std::string(used) + ": " + (set.empty() ? "nothing set" : set);
    if (!kept.empty()) g_launchNote += "; already set, kept: " + kept;
    if (!skipped.empty()) g_launchNote += "; not a BANISHED_ flag, skipped: " + skipped;
}

// The kRevisedKeys lines of an existing settings.cfg set to their new values, once per revision.
static std::string ReviseSettings() {
    std::string text;
    if (!ReadWholeFile(kSettingsPath, &text)) text.clear();
    std::string mark;
    int had = 0;
    if (ReadWholeFile(kSeedRevisionPath, &mark) || ReadWholeFile(kOldSeedRevisionPath, &mark)) {
        had = std::atoi(mark.c_str());
    } else if (text.find(kRevision8Key) != std::string::npos) {
        had = 8;   // the old marker went out with the logs; this file has had revision 8's rows
    }
    if (had >= kSeedRevision) return "";
    std::string done;
    for (const RevisedKey& kv : kRevisedKeys) {
        if (kv.revision <= had) continue;
        SetLine(text, kv.key, kv.value);
        done += (done.empty() ? "" : " ") + std::string(kv.key) + "=" + kv.value;
    }
    if (!WriteWholeFile(kSettingsPath, text)) return std::string("cannot rewrite ") + kSettingsPath;
    FILE* m = std::fopen(kSeedRevisionPath, "wb");
    if (m != nullptr) {
        std::fprintf(m, "%d\n", kSeedRevision);
        std::fclose(m);
    }
    return "revision " + std::to_string(kSeedRevision) + " set " + done;
}

// The app starts itself again. When the system refuses, bench_next.txt stays for the player's own next start.
static void StartAgain() {
    std::fflush(stderr);
    const int rc = sceAppMgrLoadExec("app0:eboot.bin", nullptr, nullptr);
    std::fprintf(stderr, "[Vita] the game cannot start itself again: 0x%08X\n", static_cast<unsigned>(rc));
    std::fflush(stderr);
}

// The next run of the benchmark.
static void StartBenchRun(int run) {
    if (run <= Bench::kStartCount) WriteWholeFile(kBenchNextPath, std::to_string(run) + "\n");
    StartAgain();
}

static bool HasSave() {
    DIR* dir = opendir("ux0:data/OpenBA/Documents/Banished/Save");
    if (dir == nullptr) return false;
    bool found = false;
    while (const dirent* e = readdir(dir)) {
        const size_t length = std::strlen(e->d_name);
        if (length > 4 && std::strcmp(e->d_name + length - 4, ".sav") == 0) found = true;
    }
    closedir(dir);
    return found;
}

// settings.cfg for one run, from the player's own.
static void PrepareBenchRun(int run) {
    std::string text;
    if (!ReadWholeFile(kBenchKeptPath, &text)) {
        if (!ReadWholeFile(kSettingsPath, &text) || !WriteWholeFile(kBenchKeptPath, text)) return;
    }
    for (const Bench::Fixed& f : Bench::kFixed) SetLine(text, f.key, f.value);
    if (run >= 1 && run <= Bench::kStartCount) {
        const Bench::Change& c = Bench::kStart[run - 1];
        SetLine(text, (std::string("ext.") + c.key).c_str(), std::to_string(c.value));
    }
    if (!WriteWholeFile(kSettingsPath, text)) return;
    setenv("BANISHED_BENCH", std::to_string(run).c_str(), 1);
    setenv("BANISHED_BENCH_FILE", kBenchResults, 1);
    if (HasSave()) {
        setenv("BANISHED_AUTOLOAD", "newest", 1);   // a name no save has: the first of the list, which is the newest
    } else {
        setenv("BANISHED_AUTOSTART", "1", 1);
        setenv("BANISHED_SEED", "31337", 1);
        setenv("BANISHED_CAMERA_PIN", "town,45", 1);
    }
    setenv("BANISHED_FORCE_SPEED", "1", 1);
    Bench::SetNext(StartBenchRun);
    g_heldNote = "benchmark, run " + std::to_string(run) + " of " + std::to_string(Bench::kStartCount);
}

// The player's settings back after a benchmark, whether it came to its end or not.
static void EndBench() {
    std::string text;
    if (!ReadWholeFile(kBenchKeptPath, &text)) return;
    if (WriteWholeFile(kSettingsPath, text)) std::remove(kBenchKeptPath);
    g_heldNote = "the settings from before the benchmark are back. ";
}

// L: a safe start, Round 7's keys off for good. L + R: on again. R: the benchmark. bench_next.txt answers first:
// a run's number, or the buttons WatchHeldButtons saw ("L", "LR").
static void ReadHeldButtons() {
    std::string next;
    const bool ours = ReadWholeFile(kBenchNextPath, &next);
    std::remove(kBenchNextPath);   // a run that dies is not started again
    g_startDecided = ours;
    if (ours && next[0] != 'L') {
        PrepareBenchRun(std::atoi(next.c_str()));
        return;
    }
    EndBench();
    uint32_t held = 0;
    if (ours) {
        held = next.compare(0, 2, "LR") == 0 ? (kLeft | kRight) : kLeft;
    } else {
        held = HeldButtons();
        g_startDecided = held != 0;
    }
    const bool left = (held & kLeft) != 0;
    const bool right = (held & kRight) != 0;
    if (right && !left) {
        PrepareBenchRun(0);
        return;
    }
    std::string text;
    if (!left || !ReadWholeFile(kSettingsPath, &text)) return;
    if (right) {
        for (const RevisedKey& kv : kRevisedKeys) {
            if (kv.revision == kRound7) SetLine(text, kv.key, kv.value);
        }
    } else {
        for (const OldValue& kv : kRound7Off) SetLine(text, kv.key, kv.value);
    }
    if (WriteWholeFile(kSettingsPath, text))
        g_heldNote += right ? "L and R held: Round 7 is on" : "L held: a safe start, Round 7 is off";
}

void WatchHeldButtons() {
    constexpr uint64_t kWatchUs = 25u * 1000u * 1000u;
    constexpr int kHeldSteps = 10;
    static int steps = 0;
    static uint32_t held = 0;
    if (g_startDecided) return;
    if (sceKernelGetProcessTimeWide() > kWatchUs) {
        g_startDecided = true;
        return;
    }
    const uint32_t now = ShouldersNow();
    steps = now != 0 && now == held ? steps + 1 : 0;
    held = now;
    if (steps < kHeldSteps) return;
    g_startDecided = true;
    const bool left = (held & kLeft) != 0;
    const bool right = (held & kRight) != 0;
    const char* const answer = !left ? "0\n" : right ? "LR\n" : "L\n";
    std::fprintf(stderr, "[Vita] start: L or R seen late (0x%X), starting again for it\n", static_cast<unsigned>(held));
    if (WriteWholeFile(kBenchNextPath, answer)) StartAgain();
}

static void SeedMissing();

void SeedSettings() {
    mkdir("ux0:data/OpenBA/Documents", 0777);
    mkdir(kSettingsDir, 0777);
    g_revisedNote = ReviseSettings();
    SeedMissing();
    ReadHeldButtons();
}

static void SeedMissing() {
    std::string existing;
    const bool exists = ReadWholeFile(kSettingsPath, &existing);
    const std::string missing = Android::MissingSeedLines(existing, kVitaSettings);
    if (missing.empty()) {
        g_settingsNote = "every Vita default's key is already in settings.cfg";
        return;
    }
    FILE* out = std::fopen(kSettingsPath, exists ? "ab" : "wb");
    if (out == nullptr) {
        g_settingsNote = std::string("cannot write ") + kSettingsPath;
        return;
    }
    if (!existing.empty() && existing.back() != '\n') std::fputc('\n', out);
    std::fputs(missing.c_str(), out);
    std::fclose(out);
    std::string list;
    for (char c : missing) {
        list += c == '\n' ? ' ' : c;
    }
    g_settingsNote = std::string(exists ? "defaults added to settings.cfg: " : "first run, settings.cfg written: ") +
                     Trim(list);
}

void LogLaunchNotes() {
    std::fprintf(stderr, "[Vita] launch: %s\n", g_launchNote.c_str());
    std::fprintf(stderr, "[Vita] settings: %s\n", g_settingsNote.c_str());
    std::fprintf(stderr, "[Vita] start: %s\n", g_heldNote.empty() ? "neither L nor R held" : g_heldNote.c_str());
    if (!g_revisedNote.empty()) std::fprintf(stderr, "[Vita] settings: %s\n", g_revisedNote.c_str());
}

}  // namespace Vita
}  // namespace Platform
