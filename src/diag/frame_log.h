#pragma once
// ============================================================================
// src/diag/frame_log.h -- DIAGNOSTIC: BANISHED_FRAME_LOG=<frames>, the CPU's time a frame in one line
// ============================================================================
// Every <frames> drawn frames of a running game one stderr line says where the CPU's time went, how far the
// camera was and how many windows were open. Unset: each probe is one load and one branch. The Vita's packages
// carry it (packaging/vita/smallmap.txt), because the player's log is all there is to go by. Any thread may add; the main thread writes the line.
// ============================================================================

#include <cstdint>

namespace Diag {
namespace FrameLog {

enum Slot : int32_t {
    kUpdate = 0,    // GameUpdateLoop::Update, whole (the parts below are inside it)
    kUIUpdate,      // the windows: layout and input
    kSceneClean,
    kDraw,          // GameUpdateLoop::Draw or, with ext.render_pipe, its main half, whole (the cap's sleep inside)
    kCap,           // the frame cap's sleep
    kFence,         // ext.render_pipe: the main thread waits for the render thread
    kEmit,          // ext.render_pipe: the render thread's packet, whole
    kSceneDraw,     // the 3D without ext.render_pipe
    kUIDraw,        // the windows, on whichever thread draws them
    kSlots
};

extern int32_t g_every;   // 0 = off

int64_t Ticks();
void Add(Slot slot, int64_t since);

// Graphics::Scene::Clean of the town: the nodes it walked and how many of them had changed. Main thread.
void CountNodes(int32_t walked, int32_t dirty);

// One frame's triangles and vertices, from the thread that draws it.
void CountView(int32_t triangles, int32_t vertices);

// The first probe of a process reads the option.
void Arm();

struct Scope {
    explicit Scope(Slot s) : slot(s), t0(g_every > 0 ? Ticks() : 0) {}
    ~Scope() {
        if (t0 != 0) Add(slot, t0);
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

    Slot slot;
    int64_t t0;
};

// The end of one drawn frame of the game.
void EndFrame(float cameraDistance, int32_t openWindows);

}  // namespace FrameLog
}  // namespace Diag
