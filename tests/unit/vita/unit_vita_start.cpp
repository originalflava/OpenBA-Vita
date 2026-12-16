// ============================================================================
// tests/unit/vita/unit_vita_start.cpp -- `unit` as a PS Vita app (docs/PORTING_VITA_TASKS.md V2-17)
// ============================================================================
// NOT RETAIL. Linked into `unit` only in a VitaSDK build with OPENBA_VITA_UNIT_VPK (CMakeLists.txt),
// which also makes OpenBAUnit.vpk (title OPBA00003, the same extended memory mode as the game).
//
// A Vita app gets no command line and its stdout goes nowhere, so before main runs this:
//   - sets newlib's heap and the main thread's stack to the game's values (src/platform/vita/app_vita.cpp,
//     which `unit` does not link);
//   - changes into ux0:data/OpenBA, so drive-less paths resolve there as they do in the game
//     (src/platform/vita/README.md, Paths);
//   - sends stdout to ux0:data/OpenBA/unit.log and stderr to unit_stderr.log;
//   - logs free main memory, CDRAM and PHYCONT (U4, design §19), again at exit.
// tests/unit/main.cpp then runs every test and prints its summary; the process exits to LiveArea.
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
}

namespace {

constexpr const char* kRunDirectory = "ux0:data/OpenBA";
constexpr const char* kBootTrail = "ux0:data/OpenBA/unit_boot.txt";

// One line per start-up step, written with sceIo directly (no stdio, no buffer), so a start-up that
// stops before unit.log has a line still says where. The first device run left both logs empty.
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
    const int rc = sceKernelGetFreeMemorySize(&info);
    if (rc < 0) {
        std::printf("[Memory] %s: sceKernelGetFreeMemorySize failed 0x%08X\n", when, static_cast<unsigned>(rc));
    } else {
        std::printf("[Memory] %s: user %.1f MB, cdram %.1f MB, phycont %.1f MB free (newlib heap %u MB)\n", when,
                    info.size_user / 1048576.0, info.size_cdram / 1048576.0, info.size_phycont / 1048576.0,
                    _newlib_heap_size_user >> 20);
    }
    std::fflush(stdout);
}

// Every 5 s a power tick, as the game's (src/platform/vita/app_vita.cpp): without it the screen dims and
// the Vita suspends the app mid-run (the first device run). Every 30 s, which test is running and for how
// long the run has gone (unit_boot.txt): a hung test shows as the same name line after line. A kernel
// thread, not a pthread: it starts in a constructor, before the pthread layer's own constructors may have
// run. unit::Current() is read without a lock; a stale or null name only makes one line less exact.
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
    Mark("start: chdir done");
    std::freopen("ux0:data/OpenBA/unit.log", "w", stdout);
    std::freopen("ux0:data/OpenBA/unit_stderr.log", "w", stderr);
    Mark("start: stdout and stderr reopened");
    // Unbuffered, as the game's own logs (src/app/main.cpp): every line is in the file when printed,
    // and stdio never sizes a buffer for an sceIo file.
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    Mark("start: unbuffered");
    std::printf("OpenBA unit tests on the PS Vita (V2-17)\n");
    Mark("start: first printf done");
    LogFreeMemory("at start");
    Mark("start: free memory logged");
    std::atexit(AtExit);
    const SceUID beat = sceKernelCreateThread("unit heartbeat", Heartbeat, 0x10000100, 0x4000, 0, 0, nullptr);
    if (beat >= 0) sceKernelStartThread(beat, 0, nullptr);
    Mark(beat >= 0 ? "start: heartbeat every 30 s" : "start: no heartbeat (thread create failed)");
    Mark("start: done, the other static constructors and main follow (one line per test in unit.log)");
}

}  // namespace
