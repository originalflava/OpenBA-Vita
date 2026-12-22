// ============================================================================
// src/platform/vita/app_vita.cpp -- Platform::App lifecycle hooks on the PS Vita
// ============================================================================
// The Vita twin of src/platform/posix/app_posix.cpp (src/platform/common/platform_app.h), and the
// process parameters the Vita reads from the executable itself. NOT RETAIL.
//
// PROCESS PARAMETERS (read before main):
//   _newlib_heap_size_user       newlib's malloc heap: one memblock of this size, taken at start
//                                (vitasdk/newlib sys/vita/sbrk.c; 128 MB when unset). The engine's
//                                own arena is NOT in it (allocator_vita.cpp takes its memblocks
//                                separately), so this serves only the C++ runtime, std containers,
//                                SDL and FreeType. 96 MB [H: measure the peak on the device, V3; the
//                                rest of the ~365 MB is the engine's, docs/PORTING_VITA_DESIGN.md
//                                §10.3 and Appendix B.4].
//   sceUserMainThreadStackSize   the main thread's stack (read by vita-elf-create, vita-toolchain
//                                src/vita-elf-create/sce-elf.c). The game loop runs here: 4 MB, as
//                                the deepest desktop frame plus margin [H: measure].
//
// THE HOOKS:
//   EnterRunDirectory  makes ux0:data/OpenBA (and WinData/, Documents/) and changes into it, so
//                      the logs land there and every drive-less path resolves on ux0:
//                      (vita_paths.h). Then the launch file and the settings defaults
//                      (launch_vita.h), before OptionsInit and the settings read. Then the
//                      clocks: 444 / 222 / 222 / 166 MHz (CPU / bus / GPU / GPU crossbar), the
//                      highest the system grants a game without a plugin
//                      (docs/VITA_ECOSYSTEM_RESEARCH.md §CPU); read back and logged once the log
//                      files are open (PreSdlInitHints).
//   PreSdlInitHints    logs the clocks, whether the system shader compiler is installed, and what
//                      the launch file and the settings defaults did.
//   PostSdlInit        starts the power-tick thread: the screen stays on while the game runs, as
//                      a console game's does (sceKernelPowerTick every few seconds; vitaET does
//                      the same per frame).
//   Shutdown           stops it, then the boot-state watchdog (as app_posix.cpp).
//   MissingGameDataHelp  where the player copies the packages: ux0:data/OpenBA/WinData.
// ============================================================================

#include "platform_app.h"
#include "boot_state_watchdog.h"
#include "vita_paths.h"
#include "launch_vita.h"

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>

#include <malloc.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

extern "C" {
unsigned int _newlib_heap_size_user = 96u * 1024u * 1024u;
unsigned int sceUserMainThreadStackSize = 4u * 1024u * 1024u;
}

namespace Platform {

namespace {

constexpr int kArmMHz = 444;
constexpr int kBusMHz = 222;
constexpr int kGpuMHz = 222;
constexpr int kGpuXbarMHz = 166;

// What the clock requests got, read back after setting (logged once the logs are open).
int g_armMHz = 0;
int g_busMHz = 0;
int g_gpuMHz = 0;
int g_gpuXbarMHz = 0;
bool g_runDirectory = false;

std::thread g_powerTick;
std::atomic<bool> g_powerTickStop{false};

// Free memory now (docs/PORTING_VITA_TASKS.md V3: does a map fit): the system's free main memory, CDRAM
// and PHYCONT, which count the engine's memblocks (allocator_vita.cpp) and everything else, and how much of
// newlib's fixed heap is in use (mallinfo: uordblks in use, arena the most it has grown to).
void LogMemory() {
    SceKernelFreeMemorySizeInfo info;
    std::memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (sceKernelGetFreeMemorySize(&info) < 0) return;
    const struct mallinfo heap = mallinfo();
    std::fprintf(stderr,
                 "[Memory] t=%llu s free: user %.1f MB, cdram %.1f MB, phycont %.1f MB | newlib heap in use %.1f of "
                 "%u MB (grown to %.1f)\n",
                 static_cast<unsigned long long>(sceKernelGetProcessTimeWide() / 1000000u), info.size_user / 1048576.0,
                 info.size_cdram / 1048576.0, info.size_phycont / 1048576.0, heap.uordblks / 1048576.0,
                 _newlib_heap_size_user >> 20, heap.arena / 1048576.0);
}

void PowerTickMain() {
    // Every 5 s, in 100 ms steps so Shutdown does not wait long. The default tick resets the
    // system's idle timers (screen dimming, auto-suspend) as input would. Every 10 s a [Memory]
    // line: a wall-clock heartbeat (AGENTS.md §3), the device's free memory through boot and play.
    int elapsedMs = 5000;
    int memoryMs = 10000;
    while (!g_powerTickStop.load()) {
        if (elapsedMs >= 5000) {
            sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
            elapsedMs = 0;
        }
        if (memoryMs >= 10000) {
            LogMemory();
            memoryMs = 0;
        }
        Vita::WatchHeldButtons();
        sceKernelDelayThread(100 * 1000);
        elapsedMs += 100;
        memoryMs += 100;
    }
}

// The system's runtime shader compiler, which a renderer that compiles shaders on the device needs
// (the Vulkan backend through VkVita, docs/PORTING_VITA_DESIGN.md §6). The player installs it; it
// is never in the VPK. Checked in both places the community installers put it.
bool ShaderCompilerPresent() {
    struct stat st;
    return stat("ur0:data/libshacccg.suprx", &st) == 0 || stat("ur0:data/external/libshacccg.suprx", &st) == 0;
}

}  // namespace

namespace App {

void EnterRunDirectory() {
    const std::string dir = Vita::kRunDirectory;
    mkdir(dir.c_str(), 0777);
    mkdir((dir + "/WinData").c_str(), 0777);
    mkdir((dir + "/Documents").c_str(), 0777);
    g_runDirectory = chdir(dir.c_str()) == 0;
    // Before OptionsInit reads the environment and the engine reads settings.cfg (launch_vita.h).
    Vita::ApplyLaunchFile();
    Vita::SeedSettings();

    scePowerSetArmClockFrequency(kArmMHz);
    scePowerSetBusClockFrequency(kBusMHz);
    scePowerSetGpuClockFrequency(kGpuMHz);
    scePowerSetGpuXbarClockFrequency(kGpuXbarMHz);
    g_armMHz = scePowerGetArmClockFrequency();
    g_busMHz = scePowerGetBusClockFrequency();
    g_gpuMHz = scePowerGetGpuClockFrequency();
    g_gpuXbarMHz = scePowerGetGpuXbarClockFrequency();
}

void PreSdlInitHints() {
    if (!g_runDirectory) {
        std::fprintf(stderr, "[Vita] chdir(%s) failed: paths resolve against app0:, the game will not "
                             "find its data\n", Vita::kRunDirectory);
    }
    std::fprintf(stderr, "[Vita] clocks: cpu %d MHz, bus %d, gpu %d, gpu xbar %d (asked %d/%d/%d/%d)\n",
                 g_armMHz, g_busMHz, g_gpuMHz, g_gpuXbarMHz, kArmMHz, kBusMHz, kGpuMHz, kGpuXbarMHz);
    std::fprintf(stderr, "[Vita] libshacccg.suprx (runtime shader compiler): %s\n",
                 ShaderCompilerPresent() ? "installed" : "NOT installed");
    Vita::LogLaunchNotes();
    std::fflush(stderr);
}

void PostSdlInit() {
    if (!g_powerTick.joinable()) {
        g_powerTickStop.store(false);
        g_powerTick = std::thread(&PowerTickMain);
    }
}

void Shutdown() {
    if (g_powerTick.joinable()) {
        g_powerTickStop.store(true);
        g_powerTick.join();
    }
    BootState::Stop();
}

const char* MissingGameDataHelp() {
    return "Copy the WinData folder of your Banished install (its .pkg files are enough) to "
           "ux0:data/OpenBA/WinData on the memory card (VitaShell over USB or FTP), then start "
           "OpenBA again.";
}

// The Vita suspends a game in place and resumes it; it does not kill a suspended game to reclaim
// memory, so no save is asked for. [H: closing the game from the LiveArea while suspended ends it
// without a quit; a save request on that path is later work.]
bool TakeSaveRequest() {
    return false;
}

// No game-files screen: the saves and the packages are folders on the memory card.
bool HasGameFilesScreen() {
    return false;
}

bool OpenGameFilesScreen() {
    return false;
}

}  // namespace App
}  // namespace Platform
