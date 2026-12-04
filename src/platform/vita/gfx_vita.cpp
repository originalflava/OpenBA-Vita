// ============================================================================
// src/platform/vita/gfx_vita.cpp -- the PS Vita half of src/platform/common/platform_gfx.h
// ============================================================================
// Replaces src/platform/posix/gfx_posix.cpp. Only ReleaseLibrary lives here, as there. The modules
// it is handed are the interface slots' program token (module_vita.cpp AcquireProgram): no
// dynamic loader exists, so there is nothing to close.
// ============================================================================

#include "platform_gfx.h"

namespace Platform {

void ReleaseLibrary(void* /*module*/) {
}

}  // namespace Platform
