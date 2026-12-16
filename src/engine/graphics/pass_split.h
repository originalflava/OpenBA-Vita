#pragma once
// ============================================================================
// src/engine/graphics/pass_split.h -- the per-scene-group CPU split (NOT RETAIL)
// ============================================================================
// Issue #253: stress-harness counters only, identical output. ext.render_pipe's two
// loops (src/ext/render_pipe/passes.cpp) time each scene group of pass 1 and each entry's
// shadow-map and light loops of pass 2; SunLight::AddDrawItems (wave28_lane_partsys.cpp)
// times its own share, which runs inside the main group's globals walk and is moved from
// that group's slot to the shadow slot. The stress harness sets g_on when it is enabled
// and prints the slots on its [Stress::pipe] line once per window; with g_on clear every
// call is one branch and reads no clock. Like SkinMemo's counters, the engine does not
// include the harness.
// ============================================================================

#include <atomic>
#include <cstdint>

#include "platform_time.h"   // Platform::PerfCounter

namespace PassSplit {

enum Slot : int {
    kP1Main = 0,   // pass 1, the scene entry with shader 0 (less the sun's share)
    kP1Shadow,     // pass 1, SunLight::AddDrawItems (the shadow group's gather)
    kP1Refl,       // pass 1, the scene entry with shader 2 (the reflection)
    kP2Shadow,     // pass 2, every entry's DrawShadowMap loop
    kP2Refl,       // pass 2, the reflection entry's light loops
    kP2Main,       // pass 2, the main entry's light loops (with the AO seam)
    // INVESTIGATION (Vita draw cost, 2026-12-16; delete with the investigation): the render-pipe
    // emit's stages after pass 2 (render_pipe.cpp's Ops, per emit) and GameUpdateLoop::Update's
    // PostSim steps (gameupdateloop.cpp, per Update call), printed on [Stress::split].
    kEmGate,       // the emit's Gate: the replayed frames and the wait for the steps
    kEmSaveLoad,   // step 8, the save-load screen
    kEmTool,       // step 11, the tool's draw
    kEmUI,         // step 12, the interface's draw
    kEmTail,       // post-draw callbacks, Released, EndCommands, Finish (Present)
    kPsMusic,      // PostSim step 7, MusicPlayer::Update
    kPsWorldGeo,   // step 8, WorldGeometry::Update
    kPsUI,         // step 9, UI::UserInterface::Update
    kPsTool,       // step 10, the tool manager
    kPsAudio,      // step 12, Audio::Scene::Update
    kPsClean,      // step 15, Graphics::Scene::Clean
    kSlots
};

// Plain counts beside the ticks (INVESTIGATION, as above).
enum Count : int {
    kCDraws = 0,   // Context::_drawsSubmitted at the end of each emit
    kCTriangles,   // Context::_trianglesSubmitted, likewise
    kCPostSims,    // PostSim phases run (the kPs* slots' divisor)
    kCounts
};

inline int g_on = 0;                          // set by the stress harness
inline std::atomic<int64_t> g_ticks[kSlots];  // performance-counter ticks, taken per window
inline std::atomic<int64_t> g_counts[kCounts];
inline int g_p1Group = -1;                    // main thread: the open pass-1 slot, -1 outside pass 1

// The scene entry's slot, or -1 for an entry that is neither main nor reflection.
inline int P1Slot(int32_t shader) {
    if (shader == 0) return kP1Main;
    if (shader == 2) return kP1Refl;
    return -1;
}
inline int P2Slot(int32_t shader) {
    if (shader == 0) return kP2Main;
    if (shader == 2) return kP2Refl;
    return -1;
}

// 0 when the split is off.
inline int64_t Begin() {
    if (g_on == 0) return 0;
    int64_t t = 0;
    Platform::PerfCounter(&t);
    return t;
}

inline void End(int slot, int64_t t0) {
    if (t0 == 0 || slot < 0) return;
    int64_t t = 0;
    Platform::PerfCounter(&t);
    g_ticks[slot].fetch_add(t - t0, std::memory_order_relaxed);
}

// A span timed from construction to destruction (a function with several returns).
struct Scope {
    int     slot;
    int64_t t0;
    explicit Scope(int s) : slot(s), t0(Begin()) {}
    ~Scope() { End(slot, t0); }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};

inline void Add(int count, int64_t n) {
    if (g_on == 0) return;
    g_counts[count].fetch_add(n, std::memory_order_relaxed);
}

// SunLight::AddDrawItems' span: counted only inside a timed pass-1 group, and moved out
// of that group's slot.
inline void EndSun(int64_t t0) {
    if (t0 == 0 || g_p1Group < 0) return;
    int64_t t = 0;
    Platform::PerfCounter(&t);
    g_ticks[kP1Shadow].fetch_add(t - t0, std::memory_order_relaxed);
    g_ticks[g_p1Group].fetch_sub(t - t0, std::memory_order_relaxed);
}

}  // namespace PassSplit
