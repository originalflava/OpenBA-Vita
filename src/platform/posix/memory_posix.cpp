// ============================================================================
// src/platform/posix/memory_posix.cpp -- platform_memory.h on Linux and macOS
// ============================================================================
// NOT RETAIL. Linux and macOS (no darwin twin: CMake builds this file there) keep every desktop
// default. Android replaces this file (src/platform/android/memory_android.cpp).
// ============================================================================

#include "platform_memory.h"

#include <sys/mman.h>

namespace Platform {
namespace Memory {

bool LowMemoryDevice() {
    return false;
}

// mmap reserves without committing: retail's single 512 MB range costs nothing until it is used.
uint32_t AllocatorRangeMB(uint32_t retailMB) {
    return retailMB;
}

// The VirtualAlloc twin src/diag/alloc_stats.cpp used inline (Phase D.4 LINUX-1).
void* MapDiagnosticPages(size_t bytes) {
    void* p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? nullptr : p;
}

}  // namespace Memory
}  // namespace Platform
