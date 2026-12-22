// src/diag/vita/boot_state_watchdog_vita.cpp
// The PS Vita twin of src/diag/posix/boot_state_watchdog_posix.cpp (src/platform/vita/README.md has
// the twin rule). It publishes the same file the same way, so tools/boot_state.sh reads a Vita run
// (pulled over FTP) exactly as a Linux one:
//
//   standalone_boot_state.txt, rewritten once a second in the run directory (ux0:data/OpenBA):
//   STATE=<state> pid=<n> uptimeSec=<n> frame=<n> stale=<n> detail=<text>
//
// with the same states, the same frame heartbeat (BootState_MarkFrame), the same two hang budgets
// and the same one-second interval: the constants below stay equal to the Windows file's, which
// tools/boot_state.sh reads.
//
// WHAT DIFFERS FROM LINUX
//  * No per-thread stacks in standalone_hang.log. Linux interrupts every thread with a signal and
//    each one prints its own backtrace(); a Vita user process gets neither signals nor
//    backtrace(). The hang log carries the header (phase, uptime, frame, staleness) and says so; a
//    hung process's stacks come from the system's core dump when it is killed (ux0:data/*.psp2dmp,
//    read with vita-parse-core against the build's ELF).
//  * An unattended HUNG ends the process with a deliberate fault on this thread (Linux: _exit(4)):
//    an exit leaves nothing to read, while a fault makes the system write its core dump, with
//    every thread's registers and stack -- the hung main thread's included. Killing a hung game
//    from the LiveArea writes no dump (seen on the device, 2026-12-16), so without this a hang
//    on the Vita could not be located at all.
//  * The thread is a std::thread (pthread-embedded underneath); sleeps are sceKernelDelayThread.

#include "boot_state_watchdog.h"

#include "options.h"
#include "platform/common/cpu/topology.h"   // CPULIMIT: the [Cpu] facts on the RUNNING line

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#include <unistd.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

namespace BootState {

namespace {

std::atomic<int>      g_startupComplete{0};
std::atomic<int>      g_quitting{0};
std::atomic<uint32_t> g_frames{0};
// Work that is slow but moving inside one frame (VkVita's runtime Cg compiler, ~1 s a shader: the
// menu's first 3D frame compiled ~20 in a row and tripped the 20 s budget). Not a frame.
std::atomic<uint32_t> g_progress{0};
// One step that is long on its own (one Cg compile ran past 20 s in the first town frame): while a
// thread is inside one, the budget is kHungSlowWorkSec, and the hang log names the step.
std::atomic<int>      g_slowWork{0};
char                  g_slowWhat[96] = "";
std::mutex            g_slowLock;
std::atomic<int>      g_stop{0};
std::thread           g_thread;
uint64_t              g_startMs = 0;

// The same two budgets as src/diag/win/boot_state_watchdog.cpp (tools/boot_state.sh
// reads them from that file).
const unsigned kHungRunningSec  = 20;   // BOOTING/RUNNING: 20s with no new frame
const unsigned kHungSlowWorkSec = 180;  // ... while a slow step (BootState_SlowWorkBegin) is running
// QUITTING: teardown renders no frames at all. Longer than Windows' 45 s: the Vita's
// world teardown of a 150-citizen town (MainLoop::Run's Shutdown + delete) ran past 20 s.
const unsigned kHungQuittingSec = 120;

uint64_t NowMs() {
    return static_cast<uint64_t>(sceKernelGetProcessTimeWide() / 1000u);
}

void WriteStateFile(const char* state, unsigned uptimeSec, unsigned frame,
                    unsigned staleSec, const char* detail) {
    FILE* f = std::fopen("standalone_boot_state.txt", "w");
    if (!f) return;
    std::fprintf(f, "STATE=%s pid=%u uptimeSec=%u frame=%u stale=%u detail=%s\n",
                 state, static_cast<uint32_t>(getpid()), uptimeSec, frame, staleSec,
                 (detail && detail[0]) ? detail : "-");
    std::fclose(f);
}

void WriteHangLog(const char* phase, unsigned uptimeSec, unsigned frame,
                  unsigned staleSec, unsigned budgetSec) {
    FILE* f = std::fopen("standalone_hang.log", "w");
    if (!f) return;
    std::fprintf(f, "=== STANDALONE HANG ===\n");
    std::fprintf(f, "Phase:       %s\n", phase);
    std::fprintf(f, "Pid:         %u\n", static_cast<uint32_t>(getpid()));
    std::fprintf(f, "Uptime:      %us\n", uptimeSec);
    std::fprintf(f, "Frame:       %u  (main-loop iterations completed)\n", frame);
    std::fprintf(f, "Stale:       %us  (budget for this phase: %us)\n", staleSec, budgetSec);
    {
        std::lock_guard<std::mutex> guard(g_slowLock);
        if (g_slowWork.load() > 0) std::fprintf(f, "Inside:      %s\n", g_slowWhat);
    }
    std::fprintf(f, "The frame counter stopped advancing. No thread stacks on the PS Vita: a user\n"
                    "process has no signals to collect them with. An unattended run faults right\n"
                    "after this file for the system's core dump (ux0:data/*.psp2dmp, read with\n"
                    "vita-parse-core); closing the game from the LiveArea writes no dump.\n");
    std::fprintf(f, "\n=== END HANG ===\n");
    std::fclose(f);
}

void WatchdogMain() {
    const char* lastState = BootStateName(BootStateId::None);
    uint32_t    lastFrame    = 0xFFFFFFFFu;
    uint64_t    lastMoveMs   = NowMs();
    uint32_t    lastProgress = 0;
    bool        hungReported = false;

    while (g_stop.load() == 0) {
        const uint64_t now       = NowMs();
        const unsigned uptimeSec = static_cast<unsigned>((now - g_startMs) / 1000);

        const uint32_t frame    = g_frames.load();
        const bool     quitting = g_quitting.load() != 0;

        const uint32_t progress = g_progress.load();
        if (frame != lastFrame || progress != lastProgress) {
            lastFrame    = frame;
            lastProgress = progress;
            lastMoveMs   = now;
            hungReported = false;
        }
        if (quitting && std::strcmp(lastState, BootStateName(BootStateId::Quitting)) != 0 &&
            std::strcmp(lastState, BootStateName(BootStateId::Hung)) != 0) {
            lastMoveMs   = now;
            hungReported = false;
        }
        const unsigned staleSec = static_cast<unsigned>((now - lastMoveMs) / 1000);

        const char* phase = quitting
            ? BootStateName(BootStateId::Quitting)
            : (g_startupComplete.load() ? BootStateName(BootStateId::Running)
                                        : BootStateName(BootStateId::Booting));
        const unsigned budget = quitting ? kHungQuittingSec
                                : (g_slowWork.load() > 0 ? kHungSlowWorkSec : kHungRunningSec);
        const bool hung = staleSec >= budget;
        const char* state = hung ? BootStateName(BootStateId::Hung) : phase;

        WriteStateFile(state, uptimeSec, frame, staleSec, hung ? phase : "-");

        if (hung && !hungReported) {
            hungReported = true;
            std::fprintf(stderr,
                "[BootState] HUNG in %s after %us -- the main loop has not completed a "
                "frame for %us (budget %us, frame=%d). Writing standalone_hang.log.%s\n",
                phase, uptimeSec, staleSec, budget, static_cast<int32_t>(frame),
                Opt().unattendedBoot ? " Unattended run: faulting for a core dump (ux0:data/*.psp2dmp)."
                                     : " Attended run: NOT terminating.");
            std::fflush(stderr);
            WriteHangLog(phase, uptimeSec, frame, staleSec, budget);
            if (Opt().unattendedBoot && Opt().bench < 0) {   // the benchmark loads a player's town, however long
                std::fflush(stdout);
                std::fflush(stderr);
                __builtin_trap();   // the core dump (banner); never returns
            }
        }

        const bool changed = (std::strcmp(state, lastState) != 0);
        if (changed && std::strcmp(state, BootStateName(BootStateId::Running)) == 0) {
            char cpu[192];
            Cpu::Describe(Cpu::Get(), cpu, sizeof(cpu));
            std::fprintf(stderr, "[BootState] RUNNING (Engine::Startup returned at %us) cpu %s\n",
                         uptimeSec, cpu);
            std::fflush(stderr);
        }
        if (changed && std::strcmp(state, BootStateName(BootStateId::Quitting)) == 0) {
            std::fprintf(stderr, "[BootState] QUITTING at %us after %d frames "
                                 "(teardown budget %us)\n",
                         uptimeSec, static_cast<int32_t>(frame), kHungQuittingSec);
            std::fflush(stderr);
        }
        lastState = state;

        // The Windows watchdog's Sleep(1000), in 100 ms steps so Stop() does not wait a second.
        for (int i = 0; i < 10 && g_stop.load() == 0; ++i) sceKernelDelayThread(100 * 1000);
    }
}

// The line Stop() writes: EXITED / clean-shutdown unless SetExitState named another
// (boot_state_watchdog.h).
char g_exitState[32]   = "EXITED";   // BootStateName(BootStateId::Exited)
char g_exitDetail[512] = "clean-shutdown";

}  // namespace

void SetExitState(const char* state, const char* detail) {
    std::snprintf(g_exitState, sizeof(g_exitState), "%s", state);
    std::snprintf(g_exitDetail, sizeof(g_exitDetail), "%s", detail);
    // Published at once as well: a box shown before the process exits must not leave a previous
    // run's line (STALE) or none at all behind while it waits.
    WriteStateFile(g_exitState, 0, 0, 0, g_exitDetail);
}

void Start() {
    if (g_thread.joinable()) return;
    g_startMs = NowMs();
    WriteStateFile(BootStateName(BootStateId::Booting), 0, 0, 0, "-");
    g_stop.store(0);
    g_thread = std::thread(&WatchdogMain);
}

void MarkStartupComplete() {
    g_startupComplete.store(1);
}

void Stop() {
    g_stop.store(1);
    if (g_thread.joinable()) g_thread.join();
    // Before Start() (a boot stopped by the game-data check) there is no uptime to report.
    const unsigned uptimeSec = g_startMs != 0 ? static_cast<unsigned>((NowMs() - g_startMs) / 1000) : 0;
    WriteStateFile(g_exitState, uptimeSec, g_frames.load(), 0, g_exitDetail);
}

}  // namespace BootState

extern "C" void BootState_MarkFrame() {
    BootState::g_frames.fetch_add(1, std::memory_order_relaxed);
}

extern "C" void BootState_MarkProgress() {
    BootState::g_progress.fetch_add(1, std::memory_order_relaxed);
}

extern "C" void BootState_SlowWorkBegin(const char* what) {
    std::lock_guard<std::mutex> guard(BootState::g_slowLock);
    std::snprintf(BootState::g_slowWhat, sizeof(BootState::g_slowWhat), "%s", what);
    BootState::g_slowWork.fetch_add(1);
}

extern "C" void BootState_SlowWorkEnd() {
    BootState::g_slowWork.fetch_sub(1);
    BootState::g_progress.fetch_add(1, std::memory_order_relaxed);
}

extern "C" void BootState_MarkQuitting() {
    BootState::g_quitting.store(1);
}
