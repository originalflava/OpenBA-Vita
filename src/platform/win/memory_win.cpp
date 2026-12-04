// ============================================================================
// src/platform/win/memory_win.cpp -- platform_memory.h on Windows
// ============================================================================
// NOT RETAIL. Windows keeps every desktop default.
// ============================================================================

#include "platform_memory.h"

namespace Platform {
namespace Memory {

bool LowMemoryDevice() {
    return false;
}

// VirtualAlloc reserves without committing: retail's 512 MB range is retail's.
uint32_t AllocatorRangeMB(uint32_t retailMB) {
    return retailMB;
}

}  // namespace Memory
}  // namespace Platform
