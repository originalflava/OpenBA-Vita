// ============================================================================
// tests/unit/vita/unit_vita_start.cpp -- `unit` as a PS Vita app (docs/PORTING_VITA_TASKS.md V2-17)
// ============================================================================
// NOT RETAIL. Linked into `unit` only in a VitaSDK build with OPENBA_VITA_UNIT_VPK (CMakeLists.txt),
// which also makes OpenBAUnit.vpk (title OPBA00003, the same extended memory mode as the game) and links
// with --wrap=main, so __wrap_main below runs first on the main thread and then calls tests/unit/main.cpp.
//
// A Vita app gets no command line and its stdout goes nowhere, so:
//   - newlib's heap and the main thread's stack are the game's (src/platform/vita/app_vita.cpp, which
//     `unit` does not link);
//   - a constructor makes ux0:data/OpenBA, changes into it (drive-less paths resolve there, as in the
//     game: src/platform/vita/README.md, Paths) and starts the keep-awake / heartbeat thread;
//   - __wrap_main sends stdout to ux0:data/OpenBA/unit.log and stderr to unit_stderr.log, unbuffered,
//     in main as the game does (src/app/main.cpp): done from a constructor, on the device both files
//     stayed empty though every call returned;
//   - free main memory, CDRAM and PHYCONT are logged at start and at exit (U4, design §19);
//   - unit_boot.txt gets each start-up step and a heartbeat, written with sceIo directly (no stdio).
// ============================================================================

#include "unit.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>

#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" {
unsigned int _newlib_heap_size_user = 96u * 1024u * 1024u;
unsigned int sceUserMainThreadStackSize = 4u * 1024u * 1024u;
int __real_main(int argc, char** argv);
int __wrap_main(int argc, char** argv);
}

namespace {

constexpr const char* kRunDirectory = "ux0:data/OpenBA";
constexpr const char* kBootTrail = "ux0:data/OpenBA/unit_boot.txt";

// The heartbeat thread's priority: 64 is the highest a user thread may take. It sleeps between ticks, so
// it costs the tests nothing, and no busy worker can starve it (the second device run: at the default
// priority it stopped inside a parallel test and the Vita slept).
constexpr int kHeartbeatPriority = 64;

void Mark(const char* step, bool first = false) {
    const int flags = SCE_O_WRONLY | SCE_O_CREAT | (first ? SCE_O_TRUNC : SCE_O_APPEND);
    const SceUID fd = sceIoOpen(kBootTrail, flags, 0666);
    if (fd < 0) return;
    sceIoWrite(fd, step, std::strlen(step));
    sceIoWrite(fd, "\n", 1);
    sceIoClose(fd);
}

void LogFreeMemory(const char* when) {
    SceKernelFreeMemorySizeInfo info;
    std::memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    char line[200];
    const int rc = sceKernelGetFreeMemorySize(&info);
    if (rc < 0) {
        std::snprintf(line, sizeof(line), "[Memory] %s: sceKernelGetFreeMemorySize failed 0x%08X", when,
                      static_cast<unsigned>(rc));
    } else {
        std::snprintf(line, sizeof(line),
                      "[Memory] %s: user %.1f MB, cdram %.1f MB, phycont %.1f MB free (newlib heap %u MB)", when,
                      info.size_user / 1048576.0, info.size_cdram / 1048576.0, info.size_phycont / 1048576.0,
                      _newlib_heap_size_user >> 20);
    }
    std::printf("%s\n", line);
    Mark(line);
}

// Every 5 s a power tick, as the game's (src/platform/vita/app_vita.cpp): without it the screen turns off
// and the Vita suspends the app mid-run. Every 30 s, which test is running and for how long the run has
// gone: a hung test shows as the same name line after line. A kernel thread, not a pthread: it starts in
// a constructor, before the pthread layer's own constructors may have run. unit::Current() is read
// without a lock; a stale or null name only makes one line less exact.
int Heartbeat(SceSize, void*) {
    for (unsigned tick = 1;; ++tick) {
        sceKernelDelayThread(5u * 1000u * 1000u);
        sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
        if (tick % 6 != 0) continue;
        const char* name = unit::Current();
        char line[256];
        std::snprintf(line, sizeof(line), "heartbeat: %llu s, in %s",
                      static_cast<unsigned long long>(sceKernelGetProcessTimeWide() / 1000000u),
                      name ? name : "(between tests)");
        Mark(line);
    }
    return 0;
}

void AtExit() {
    LogFreeMemory("at exit");
    Mark("exit: unit returned from main");
}

__attribute__((constructor(101))) void StartUnitOnVita() {
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(kRunDirectory, 0777);
    Mark("start: constructor entered", true);
    chdir(kRunDirectory);
    const SceUID beat =
        sceKernelCreateThread("unit heartbeat", Heartbeat, kHeartbeatPriority, 0x4000, 0, 0, nullptr);
    const int started = beat >= 0 ? sceKernelStartThread(beat, 0, nullptr) : beat;
    char line[96];
    std::snprintf(line, sizeof(line), "start: chdir done; heartbeat thread 0x%08X, start 0x%08X",
                  static_cast<unsigned>(beat), static_cast<unsigned>(started));
    Mark(line);
}

}  // namespace

int __wrap_main(int argc, char** argv) {
    Mark("main: entered");
    // stderr: freopen works (the third device run wrote unit_stderr.log). stdout: freopen returned the
    // stream and printf returned its count, yet unit.log stayed empty, so stdout is a new stream of its own
    // (newlib's stdout is the thread's _REENT->_stdout, an lvalue; the tests print on this thread).
    FILE* err = std::freopen("ux0:data/OpenBA/unit_stderr.log", "w", stderr);
    FILE* out = std::fopen("ux0:data/OpenBA/unit.log", "w");
    if (out) stdout = out;
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    const int n = std::printf("OpenBA unit tests on the PS Vita (V2-17)\n");
    SceIoStat st;
    std::memset(&st, 0, sizeof(st));
    const int statRc = sceIoGetstat("ux0:data/OpenBA/unit.log", &st);
    char line[160];
    std::snprintf(line, sizeof(line),
                  "main: stdout %s, stderr %s, first printf returned %d, ferror %d, unit.log now %lld bytes (stat 0x%08X)",
                  out ? "opened" : "FAILED", err ? "reopened" : "FAILED", n, std::ferror(stdout),
                  static_cast<long long>(st.st_size), static_cast<unsigned>(statRc));
    Mark(line);
    LogFreeMemory("at start");
    std::atexit(AtExit);
    Mark("main: running the tests (one line per test in unit.log)");
    return __real_main(argc, argv);
}
