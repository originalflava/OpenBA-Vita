#pragma once
// ============================================================================
// src/diag/bench.h -- the benchmark that runs by itself (NOT RETAIL)
// ============================================================================
// BANISHED_BENCH=<run> (bench_runs.h), set by the Vita's launch when R is held while the game starts
// (src/platform/vita/launch_vita.h) or by hand elsewhere. The newest save is loaded by BANISHED_AUTOLOAD, the
// town rests until its pictures are in, and the frame times are measured. The results go to stderr and to the end
// of BANISHED_BENCH_FILE. Then the platform's Next starts the following run; without one the game just goes on.

namespace Bench {

// Once a drawn frame of the town, beside the frame cap (GameUpdateLoop::Draw, ext.render_pipe). Main thread.
void FrameDrawn();

// Starts the game again for `run`, or as usual for a run past the last. Does not come back when it works.
void SetNext(void (*next)(int run));

}  // namespace Bench
