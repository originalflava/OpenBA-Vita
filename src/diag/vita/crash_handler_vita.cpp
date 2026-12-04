// src/diag/vita/crash_handler_vita.cpp
// The PS Vita twin of src/diag/posix/crash_handler_posix.cpp (src/diag/crash_handler.h).
//
// WHAT THE VITA HAS. A user process gets no POSIX signals: a fault (data abort, prefetch abort,
// undefined instruction) ends the process in the kernel, which writes a core dump
// (ux0:data/*.psp2dmp; vita-parse-core reads it against the build's ELF, which keeps the link
// addresses). So there is no SIGSEGV handler to install, and CrashHandler_Install only says where
// to look. What the C++ runtime reports itself is still caught here, with the Linux exit codes:
//   std::terminate()            "=== STANDALONE std::terminate() ===", exit 5
//   a pure virtual call         "=== STANDALONE PURE-VIRTUAL CALL ===", exit 4
// both written to standalone_crash.log in the run directory (ux0:data/OpenBA), the file the triage
// tools read first. No stack walk: there is no backtrace() (the core dump has the stacks).

#include "crash_handler.h"

#include <psp2/kernel/processmgr.h>

#include <cstdio>
#include <cstring>
#include <exception>

namespace {

FILE* g_crashLog = nullptr;

void OpenCrashLog() {
    if (g_crashLog != nullptr) return;   // idempotent
    g_crashLog = std::fopen("standalone_crash.log", "w");
}

void CrashLogRaw(const char* msg) {
    if (g_crashLog == nullptr || msg == nullptr) return;
    std::fputs(msg, g_crashLog);
    std::fflush(g_crashLog);
}

void FlushAndExit(int code) {
    if (g_crashLog != nullptr) std::fflush(g_crashLog);
    std::fflush(stderr);
    std::fflush(stdout);
    sceKernelExitProcess(code);
    for (;;) {
    }
}

void LogPureVirtualCall(const char* tag, void* retAddr) {
    OpenCrashLog();
    char line[160];
    CrashLogRaw("\n=== STANDALONE PURE-VIRTUAL CALL ===\n");
    std::snprintf(line, sizeof(line), "Tag:            %s\n", tag);
    CrashLogRaw(line);
    std::snprintf(line, sizeof(line), "Return address: %p  (an ELF address: addr2line against the build)\n",
                  retAddr);
    CrashLogRaw(line);
    CrashLogRaw("=== END PURE-VIRTUAL ===\n");
    FlushAndExit(4);
}

void TerminateHandler() {
    OpenCrashLog();
    CrashLogRaw("\n=== STANDALONE std::terminate() ===\n");
    CrashLogRaw("No stack walk on the PS Vita: read the system's core dump if one was written.\n");
    CrashLogRaw("=== END terminate ===\n");
    FlushAndExit(5);
}

}  // namespace

extern "C" void __cxa_pure_virtual() {
    LogPureVirtualCall("__cxa_pure_virtual", __builtin_return_address(0));
}

extern "C" void _purecall() {
    LogPureVirtualCall("_purecall", __builtin_return_address(0));
}

// ============================================================
// The entry points (src/diag/crash_handler.h)
// ============================================================
void CrashHandler_Install() {
    std::fprintf(stderr, "[CrashHandler] PS Vita: no signal handler (none exists for a user process); a "
                         "fault leaves a core dump in ux0:data/ (vita-parse-core)\n");
    std::fflush(stderr);
}

void CrashHandler_OpenLog() { OpenCrashLog(); }

void CrashHandler_InstallTerminate() { std::set_terminate(TerminateHandler); }
