#pragma once
// ============================================================================
// src/platform/vita/thread_cores_vita.h -- which processor core a thread runs on (NOT RETAIL)
// ============================================================================
// A game may use three cores. By default the system moves every thread between all three, so a worker
// (the path search, the pipeline warm-up, the drawing thread) can sit on the core the game's own thread
// was using. ext.thread_cores gives that thread the first core and every thread made afterwards the other
// two (thread_stack_vita.cpp, which every pthread_create goes through).
// ============================================================================

namespace Platform {

// Called on the game's main thread, before it starts its workers. For the rest of the run.
void PinMainThread();

}  // namespace Platform
