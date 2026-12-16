// ============================================================================
// src/platform/vita/launch_vita.cpp -- the launch file and the Vita's settings defaults (NOT RETAIL)
// ============================================================================
// launch_vita.h has the rules. No POSIX twin: a Vita file with no twin of the same name is added
// (src/platform/vita/README.md).
// ============================================================================

#include "launch_vita.h"
#include "platform/android/phone_seed.h"   // MissingSeedLines: the phone's rule, header-only and pure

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
// MSAA and the smallest sun map; the graphics extensions that cost time on every frame off (ambient
// occlusion, depth of field, the better trees, water, clouds and terrain, the larger shadow map);
// the wider zoom, the camera angle and the fog distance off, as on a phone; the shadow map and the
// water's reflection on alternate frames while the view is still; the frame rate held to 30; the
// textures loaded at Half, as on a low-memory phone (512 MB of main memory). No release check: the
// Vita build has no network (net_vita.cpp). Each one is a row of Options and stays the player's.
const char kVitaSettings[] =
    "GameEdgeScroll=false\n"
    "VideoMultisample=0\n"
    "VideoShadowScalar=2\n"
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
    "ext.fps_cap=1\n"
    "ext.fps_cap_rate=30\n"
    "ext.texture_quality=1\n"
    "ext.texture_quality_drop=1\n"
    "ext.update_check=0\n";

// What was done, for LogLaunchNotes: EnterRunDirectory runs before the log files are open.
std::string g_launchNote;
std::string g_settingsNote;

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

void SeedSettings() {
    mkdir("ux0:data/OpenBA/Documents", 0777);
    mkdir(kSettingsDir, 0777);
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
}

}  // namespace Vita
}  // namespace Platform
