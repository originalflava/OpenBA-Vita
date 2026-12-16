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

#include <psp2/io/stat.h>
#include <psp2/kernel/sysmem.h>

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

void AtExit() {
    LogFreeMemory("at exit");
}

__attribute__((constructor(101))) void StartUnitOnVita() {
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(kRunDirectory, 0777);
    chdir(kRunDirectory);
    std::freopen("ux0:data/OpenBA/unit.log", "w", stdout);
    std::freopen("ux0:data/OpenBA/unit_stderr.log", "w", stderr);
    std::printf("OpenBA unit tests on the PS Vita (V2-17)\n");
    LogFreeMemory("at start");
    std::atexit(AtExit);
}

}  // namespace
