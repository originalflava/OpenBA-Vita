#pragma once
// ============================================================================
// src/platform/vita/launch_vita.h -- the launch file and the Vita's settings defaults (NOT RETAIL)
// ============================================================================
// Both run from Platform::App::EnterRunDirectory (app_vita.cpp), after the change into
// ux0:data/OpenBA and before OptionsInit reads the environment. What they did is logged by
// LogLaunchNotes from PreSdlInitHints, once the log files are open.
//
// THE LAUNCH FILE. A Vita process has no environment a launcher fills, as an Android app has none
// (options.h, "ANDROID"). The sanctioned source here is a text file: ux0:data/OpenBA/launch.txt when
// it exists, else app0:launch.txt (a VPK built with OPENBA_VITA_LAUNCH_FILE, CMakeLists.txt). Each
// `BANISHED_<NAME>=<value>` line becomes that environment variable; blank lines and lines starting
// with '#' are skipped, and so is any other key. A variable already set keeps its value. OptionsInit
// then reads the same flags the same way on every platform. No flag is Vita-only.
//
// THE SETTINGS DEFAULTS. The Vita's settings.cfg (ux0:data/OpenBA/Documents/Banished) gets the lines
// of the Vita defaults whose key it does not have, as a phone's does (app_android.cpp, phone_seed.h):
// a key the file has is never touched, so the player's choices in Options stay theirs.
//
// HELD WHILE THE GAME STARTS. L: a safe start, Round 7's rows off until they are turned on again (L + R, or one by
// one in Options > Extensions). R: the benchmark (src/diag/bench.h), which starts the game again for every run and
// puts the settings back at the end; if it is stopped, the next ordinary start does. Read in the first second;
// WatchHeldButtons (the power-tick thread, every 100 ms) also takes them held for a second while the game loads, and
// starts the game again for them.
// ============================================================================

namespace Platform {
namespace Vita {

void ApplyLaunchFile();
void SeedSettings();
void WatchHeldButtons();
void LogLaunchNotes();

}  // namespace Vita
}  // namespace Platform
