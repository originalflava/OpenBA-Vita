// ============================================================================
// src/platform/vita/module_vita.cpp -- platform_module.h on the PS Vita (NOT RETAIL)
// ============================================================================
// Replaces src/platform/posix/module_posix.cpp. The game is one statically linked executable
// (eboot.bin) and newlib has no <dlfcn.h>: there is no module to look up, and no RenderDoc.
//   AcquireProgram  a fixed non-null token, so the interface slots look filled as on every other
//                   platform; Platform::ReleaseLibrary (gfx_vita.cpp) ignores it.
//   FileOf          null: main.cpp's [VideoProbe] prints "active vtable in unknown module".
//   FindLoaded      null: RenderDocIntegration::Init reports the library as not loaded.
// ============================================================================

#include "platform_module.h"

namespace Platform {
namespace Module {

namespace {

char g_programToken;   // its address is the token; never read or written

}  // namespace

void* AcquireProgram() {
    return &g_programToken;
}

const char* FileOf(const void* /*address*/) {
    return nullptr;
}

void* FindLoaded(const char* /*fileName*/) {
    return nullptr;
}

void* Symbol(void* /*module*/, const char* /*symbol*/) {
    return nullptr;
}

}  // namespace Module
}  // namespace Platform
