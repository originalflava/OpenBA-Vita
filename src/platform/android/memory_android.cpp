// ============================================================================
// src/platform/android/memory_android.cpp -- platform_memory.h on Android
// ============================================================================
// NOT RETAIL. Replaces src/platform/posix/memory_posix.cpp. The total RAM is the kernel's MemTotal
// (sysconf: physical pages times the page size); the verdict is logged once.
// ============================================================================

#include "platform_memory.h"

#include <android/log.h>
#include <sys/mman.h>
#include <unistd.h>

namespace Platform {
namespace Memory {

bool LowMemoryDevice() {
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long pageSize = sysconf(_SC_PAGESIZE);
    const uint64_t total = pages > 0 && pageSize > 0 ? static_cast<uint64_t>(pages) * static_cast<uint64_t>(pageSize) : 0;
    const bool low = IsLowMemory(total);
    static bool logged = false;
    if (!logged) {
        logged = true;
        __android_log_print(ANDROID_LOG_INFO, "OpenBA", "[Memory] total RAM %.2f GiB: %s", static_cast<double>(total) / 1073741824.0,
                            low ? "low memory (textures at Half by default)" : "not low memory");
    }
    return low;
}

// mmap reserves without committing, as on Linux: retail's 512 MB range is retail's.
uint32_t AllocatorRangeMB(uint32_t retailMB) {
    return retailMB;
}

// As memory_posix.cpp: anonymous pages for src/diag/alloc_stats.cpp's tables.
void* MapDiagnosticPages(size_t bytes) {
    void* p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? nullptr : p;
}

}  // namespace Memory
}  // namespace Platform
