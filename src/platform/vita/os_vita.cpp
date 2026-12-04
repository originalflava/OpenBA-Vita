// ============================================================================
// src/platform/vita/os_vita.cpp -- Platform:: process-level services on the PS Vita
// ============================================================================
// The Vita twin of src/platform/posix/os_posix.cpp (src/platform/vita/README.md). The POSIX bodies
// read /proc/self/maps and walk the dynamic loader's list; the Vita has neither.
//   IsReadablePage / QueryMemoryRegion  diagnostic probes (platform_os.h): "not known". Their
//       callers (the serializer desync trace, force_work, the entity validator, scene_watch) treat
//       an unmapped answer as "do not read", so they stay quiet instead of reading.
//   ExecutableImageBase  0: an address prints as itself, and the symbolising is done offline
//       against the ELF the VPK was made from (vita-elf-create keeps the link addresses).
//   ExitProcess          sceKernelExitProcess after flushing stdio, as _exit there.
// ============================================================================

#include "platform_os.h"

#include <psp2/kernel/processmgr.h>

#include <cstdio>

namespace Platform {

bool IsReadablePage(const void* /*p*/) {
    return false;
}

bool QueryMemoryRegion(const void* /*p*/, MemoryRegion& /*out*/) {
    return false;
}

uintptr_t ExecutableImageBase() {
    return 0;
}

void ExitProcess(uint32_t exitCode) {
    std::fflush(nullptr);
    sceKernelExitProcess(static_cast<int>(exitCode));
    for (;;) {
    }
}

}  // namespace Platform
