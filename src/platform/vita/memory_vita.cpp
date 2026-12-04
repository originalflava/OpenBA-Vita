// ============================================================================
// src/platform/vita/memory_vita.cpp -- platform_memory.h on the PS Vita
// ============================================================================
// NOT RETAIL. Replaces src/platform/posix/memory_posix.cpp.
//   LowMemoryDevice    always: the application's whole share is ~365 MB in the MEM109 memory mode
//                      (docs/PORTING_VITA_DESIGN.md §10.3), below any desktop's. The phone defaults
//                      that key on it (textures at Half, ext.texture_quality) apply.
//   AllocatorRangeMB   32: a memblock is committed from its first byte (allocator_vita.cpp), so a
//                      512 MB range cannot exist. 32 MB ranges keep the memblock count low.
//   MapDiagnosticPages a memblock of its own, so the diagnostic's tables count against neither
//                      the engine arena nor newlib's heap.
// The free-memory figures the [Memory] lines print come from sceKernelGetFreeMemorySize.
// ============================================================================

#include "platform_memory.h"

#include <psp2/kernel/sysmem.h>

#include <cstdio>
#include <cstring>

namespace Platform {
namespace Memory {

namespace {

constexpr uint32_t kVitaRangeMB = 32;   // docs/PORTING_VITA_DESIGN.md Appendix B.4

}  // namespace

bool LowMemoryDevice() {
    static bool logged = false;
    if (!logged) {
        logged = true;
        SceKernelFreeMemorySizeInfo info;
        std::memset(&info, 0, sizeof(info));
        info.size = sizeof(info);
        if (sceKernelGetFreeMemorySize(&info) >= 0) {
            std::fprintf(stderr, "[Memory] free at boot: user %.1f MB, cdram %.1f MB, phycont %.1f MB: "
                                 "low memory (textures at Half by default)\n",
                         info.size_user / 1048576.0, info.size_cdram / 1048576.0,
                         info.size_phycont / 1048576.0);
        }
    }
    return true;
}

uint32_t AllocatorRangeMB(uint32_t retailMB) {
    return retailMB < kVitaRangeMB ? retailMB : kVitaRangeMB;
}

void* MapDiagnosticPages(size_t bytes) {
    const size_t rounded = (bytes + 4095u) & ~static_cast<size_t>(4095u);
    const SceUID uid = sceKernelAllocMemBlock("OpenBA diag", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,
                                              static_cast<SceSize>(rounded), nullptr);
    if (uid < 0) return nullptr;
    void* base = nullptr;
    if (sceKernelGetMemBlockBase(uid, &base) < 0 || base == nullptr) {
        sceKernelFreeMemBlock(uid);
        return nullptr;
    }
    std::memset(base, 0, rounded);
    return base;   // never returned, as the mmap twin's pages are not
}

}  // namespace Memory
}  // namespace Platform
