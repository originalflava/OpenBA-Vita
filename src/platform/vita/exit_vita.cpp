// ============================================================================
// src/platform/vita/exit_vita.cpp -- the process ends with its heap whole (NOT RETAIL)
// ============================================================================
// No POSIX twin: linked with -Wl,--wrap=_exit (CMakeLists.txt, the Vita link lines).
//
// newlib's _exit frees its heap, then calls sceKernelExitProcess. The game's idle workers still run in between:
// one that woke for its 100 ms re-read (sync_vita.cpp) locked a pthread mutex that lived in the freed heap, and the
// round3 run left a core dump at a clean quit (docs/VITA_LIMITS.md). The kernel stops the threads and takes all the
// memory back itself; exit() has run the destructors and flushed stdio before it comes here.
// ============================================================================

#include <psp2/kernel/processmgr.h>

extern "C" {

[[noreturn]] void __wrap__exit(int code) {
    sceKernelExitProcess(code);
    for (;;) {
    }
}

}  // extern "C"
