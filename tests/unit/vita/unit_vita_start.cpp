// ============================================================================
// tests/unit/vita/unit_vita_start.cpp -- `unit` as a PS Vita app (docs/PORTING_VITA_TASKS.md V2-17)
// ============================================================================
// NOT RETAIL. Linked into `unit` only in a VitaSDK build with OPENBA_VITA_UNIT_VPK (CMakeLists.txt),
// which also makes OpenBAUnit.vpk (title OPBA00003, the same extended memory mode as the game), defines
// OPENBA_VITA_UNIT_VPK for the hooks in tests/unit/unit.h, and links with --wrap=main, so __wrap_main
// below runs first on the main thread and then calls tests/unit/main.cpp.
//
// A Vita app gets no command line and its stdout goes nowhere, and a device run must stay short, so:
//   - newlib's heap and the main thread's stack are the game's (src/platform/vita/app_vita.cpp, which
//     `unit` does not link); a constructor makes ux0:data/OpenBA and changes into it;
//   - __wrap_main sends stdout to ux0:data/OpenBA/unit.log (a stream of its own: freopen of stdout
//     wrote nothing on the device) and stderr to unit_stderr.log, both unbuffered, as the game does;
//   - every test in a file that starts threads is a skip here (kThreadFiles): the Vita runs equal-
//     priority threads without time slicing and its sched_yield is a 1 ms sleep (V2-18), so those tests
//     run for hours; they are V2-18's to bring back;
//   - a watchdog gives each test 10 s. One that runs longer is logged as TIMEOUT and the app relaunches
//     itself (sceAppMgrLoadExec, argv "--vita-continue"): the next launch appends to the logs, skips the
//     tests unit_series.txt says ran (silently) or timed out (as a skip), and goes on. 25 timeouts end
//     the run. A launch from LiveArea starts a fresh run;
//   - free main memory, CDRAM and PHYCONT are logged at start and at exit (U4, design §19);
//   - unit_boot.txt gets each start-up step and a heartbeat every 30 s, written with sceIo directly.
// ============================================================================

#include "unit.h"

#include <psp2/appmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>

#include <unistd.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>

extern "C" {
unsigned int _newlib_heap_size_user = 96u * 1024u * 1024u;
unsigned int sceUserMainThreadStackSize = 4u * 1024u * 1024u;
int __real_main(int argc, char** argv);
int __wrap_main(int argc, char** argv);
}

namespace {

constexpr const char* kRunDirectory = "ux0:data/OpenBA";
constexpr const char* kBootTrail = "ux0:data/OpenBA/unit_boot.txt";
constexpr const char* kSeries = "ux0:data/OpenBA/unit_series.txt";   // "D <test>" ran, "T <test>" timed out
constexpr const char* kContinue = "--vita-continue";
constexpr uint64_t kTestLimitUs = 10u * 1000u * 1000u;
constexpr size_t kMaxTimeouts = 25;

// The highest priority a user thread may take: the watchdog sleeps between checks, so it costs the tests
// nothing, and no busy worker can starve it.
constexpr int kWatchdogPriority = 64;

// Test files that start threads (std::thread, the parallel-for pool, the path workers, the render pipe).
const char* const kThreadFiles[] = {
    "diag_posix_crash_handler_test.cpp", "diag_posix_hang_dump_test.cpp", "diag_threads_test.cpp",
    "ext_create_on_demand_test.cpp", "ext_derived_cache_test.cpp", "ext_family_tree_picture_depth_test.cpp",
    "ext_path_workers_test.cpp", "ext_render_pipe_pin_test.cpp", "ext_render_pipe_replay_test.cpp",
    "ext_render_pipe_sent_message_test.cpp", "ext_render_pipe_test.cpp", "ext_share_gpu_data_test.cpp",
    "filename_adjust_hang_test.cpp", "hw_watch_arm_test.cpp", "load_decode_batch_test.cpp",
    "parallel_for_test.cpp", "pathfinder_queue_count_test.cpp", "platform_sync_test.cpp",
    "platform_thread_null_test.cpp", "screen_keyboard_race_test.cpp", "stream_free_wait_test.cpp",
    "thread_stack_test.cpp", "wg_parallel_test.cpp", "worldgen_erosion_par_test.cpp", "xwma_decode_test.cpp",
};

FILE* g_log = nullptr;                          // unit.log, for the watchdog's TIMEOUT line
std::set<std::string> g_ran;                    // from unit_series.txt, read before the tests start
std::set<std::string> g_timedOut;
std::atomic<const char*> g_running{nullptr};    // the test the watchdog times
std::atomic<uint64_t> g_runningSinceUs{0};

uint64_t NowUs() {
    return sceKernelGetProcessTimeWide();
}

void Append(const char* path, const char* text, bool first = false) {
    const int flags = SCE_O_WRONLY | SCE_O_CREAT | (first ? SCE_O_TRUNC : SCE_O_APPEND);
    const SceUID fd = sceIoOpen(path, flags, 0666);
    if (fd < 0) return;
    sceIoWrite(fd, text, std::strlen(text));
    sceIoWrite(fd, "\n", 1);
    sceIoClose(fd);
}

void Mark(const char* step, bool first = false) {
    Append(kBootTrail, step, first);
}

void Series(char kind, const char* test) {
    std::string line(1, kind);
    line += ' ';
    line += test;
    Append(kSeries, line.c_str());
}

void ReadSeries() {
    FILE* f = std::fopen(kSeries, "r");
    if (!f) return;
    char line[512];
    while (std::fgets(line, sizeof(line), f)) {
        size_t n = std::strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r'))
            line[--n] = 0;
        if (n < 3 || line[1] != ' ') continue;
        if (line[0] == 'D') g_ran.insert(line + 2);
        if (line[0] == 'T') g_timedOut.insert(line + 2);
    }
    std::fclose(f);
}

const char* BaseName(const char* path) {
    const char* slash = std::strrchr(path, '/');
    return slash ? slash + 1 : path;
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

// The running test went over its limit: log it, add it to the series, and relaunch without it.
void TimeOut(const char* name) {
    char line[320];
    std::snprintf(line, sizeof(line), "TIMEOUT %s (over %llu s on the Vita): relaunching without it", name,
                  static_cast<unsigned long long>(kTestLimitUs / 1000000u));
    if (g_log) std::fprintf(g_log, "%s\n", line);
    Mark(line);
    Series('T', name);
    if (g_timedOut.size() + 1 >= kMaxTimeouts) {
        if (g_log) std::fprintf(g_log, "STOPPED: %zu tests timed out\n", g_timedOut.size() + 1);
        Mark("stopped: too many timeouts");
        sceKernelExitProcess(0);
    }
    char arg[] = "--vita-continue";
    char* argv[] = {arg, nullptr};
    const int rc = sceAppMgrLoadExec("app0:eboot.bin", argv, nullptr);
    std::snprintf(line, sizeof(line), "relaunch failed 0x%08X: stopping", static_cast<unsigned>(rc));
    if (g_log) std::fprintf(g_log, "%s\n", line);
    Mark(line);
    sceKernelExitProcess(0);
}

// Every second: the running test's time. Every 5 s a power tick, as the game's (app_vita.cpp): without
// it the screen turns off and the Vita suspends the app. Every 30 s a heartbeat line. A kernel thread,
// not a pthread: it starts in a constructor, before the pthread layer's own constructors may have run.
int Watchdog(SceSize, void*) {
    for (unsigned tick = 1;; ++tick) {
        sceKernelDelayThread(1000u * 1000u);
        const char* name = g_running.load();
        if (name && NowUs() - g_runningSinceUs.load() > kTestLimitUs) TimeOut(name);
        if (tick % 5 == 0) sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
        if (tick % 30 != 0) continue;
        char line[256];
        std::snprintf(line, sizeof(line), "heartbeat: %llu s, in %s",
                      static_cast<unsigned long long>(NowUs() / 1000000u), name ? name : "(between tests)");
        Mark(line);
    }
    return 0;
}

// The test that ran before this one finished: record it, so a relaunch does not run it again.
void FinishRunning() {
    if (const char* done = g_running.exchange(nullptr)) Series('D', done);
}

void AtExit() {
    FinishRunning();
    LogFreeMemory("at exit");
    std::printf("[Vita run] tests timed out over all launches: %zu\n", g_timedOut.size());
    for (const std::string& name : g_timedOut)
        std::printf("  TIMEOUT %s\n", name.c_str());
    Mark("exit: unit returned from main");
}

__attribute__((constructor(101))) void StartUnitOnVita() {
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(kRunDirectory, 0777);
    chdir(kRunDirectory);
}

}  // namespace

namespace unit {

bool VitaRanBefore(const Test* t) {
    FinishRunning();
    return g_ran.count(t->name) != 0;
}

const char* VitaSkipReason(const Test* t) {
    FinishRunning();
    if (g_timedOut.count(t->name)) {
        Series('D', t->name);
        return "PS Vita: went over the 10 s per-test limit in an earlier launch of this run";
    }
    const char* file = BaseName(t->file);
    for (const char* threaded : kThreadFiles) {
        if (std::strcmp(file, threaded) == 0) {
            Series('D', t->name);
            return "PS Vita: a test file that starts threads, skipped on the device for now (V2-18)";
        }
    }
    g_runningSinceUs.store(NowUs());
    g_running.store(t->name);
    return nullptr;
}

}  // namespace unit

// printf, puts and putchar, the runner's and the CHECK macros' output, go to unit.log (-Wl,--wrap in
// CMakeLists.txt, this VPK only). Neither freopen of stdout nor `stdout = fopen(...)` put a single line in
// the file on the device (runs 3 and 5, 2026-12-16), while fprintf to an fopen'd FILE works; before
// unit.log is open they go where they always went.
extern "C" {
int __real_printf(const char* fmt, ...);
int __real_puts(const char* s);
int __real_putchar(int c);

int __wrap_printf(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = g_log ? std::vfprintf(g_log, fmt, ap) : std::vprintf(fmt, ap);
    va_end(ap);
    return n;
}

int __wrap_puts(const char* s) {
    if (!g_log) return __real_puts(s);
    return std::fputs(s, g_log) < 0 || std::fputc('\n', g_log) == EOF ? EOF : 1;
}

int __wrap_putchar(int c) {
    return g_log ? std::fputc(c, g_log) : __real_putchar(c);
}
}

int __wrap_main(int argc, char** argv) {
    const bool continuing = argc >= 2 && argv[1] && std::strcmp(argv[1], kContinue) == 0;
    Mark(continuing ? "main: relaunched, continuing the run" : "main: entered, a fresh run", !continuing);
    if (continuing) {
        ReadSeries();
    } else {
        Append(kSeries, "# unit_series.txt: this run's finished (D) and timed-out (T) tests", true);
    }
    const char* mode = continuing ? "a" : "w";
    FILE* err = std::freopen("ux0:data/OpenBA/unit_stderr.log", mode, stderr);
    g_log = std::fopen("ux0:data/OpenBA/unit.log", mode);
    if (g_log) setvbuf(g_log, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    // std::filesystem::temp_directory_path reads TMPDIR and falls back to /tmp, which the Vita does not
    // have: it threw, and settings_store_utf8_path's uncaught exception aborted the whole run (psp2core
    // 2026-12-16, abort under persistence_settings_test.cpp TempDir). The tests' scratch folder is here.
    sceIoMkdir("ux0:data/OpenBA/tmp", 0777);
    setenv("TMPDIR", "ux0:data/OpenBA/tmp", 1);
    if (continuing) {
        std::printf("--- relaunched: %zu tests done before, %zu timed out ---\n", g_ran.size(), g_timedOut.size());
    } else {
        std::printf("OpenBA unit tests on the PS Vita (V2-17): 10 s per test, thread-starting files skipped\n");
    }
    char line[160];
    std::snprintf(line, sizeof(line), "main: unit.log %s, unit_stderr.log %s", g_log ? "open" : "FAILED",
                  err ? "open" : "FAILED");
    Mark(line);
    LogFreeMemory("at start");
    const SceUID dog = sceKernelCreateThread("unit watchdog", Watchdog, kWatchdogPriority, 0x4000, 0, 0, nullptr);
    const int started = dog >= 0 ? sceKernelStartThread(dog, 0, nullptr) : dog;
    std::snprintf(line, sizeof(line), "main: watchdog thread 0x%08X, start 0x%08X", static_cast<unsigned>(dog),
                  static_cast<unsigned>(started));
    Mark(line);
    std::atexit(AtExit);
    Mark("main: running the tests (one line per test in unit.log)");
    char* plain[] = {argv && argc >= 1 ? argv[0] : nullptr, nullptr};
    return __real_main(plain[0] ? 1 : 0, plain);
}
