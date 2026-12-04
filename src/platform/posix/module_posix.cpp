// ============================================================================
// src/platform/posix/module_posix.cpp -- platform_module.h over the dynamic loader (NOT RETAIL)
// ============================================================================
// Linux, and (no darwin or android twin: their README's rule adds nothing) macOS and Android.
// The bodies are the calls src/app/video_interface.cpp, src/app/main.cpp and
// src/diag/renderdoc_integration.cpp made in their POSIX arms, moved here unchanged.
// ============================================================================

#include "platform_module.h"

#include <dlfcn.h>

namespace Platform {
namespace Module {

// dlopen(NULL) is the main program's handle with a reference taken, so the Platform::ReleaseLibrary
// (dlclose) that the shutdown makes on every interface slot is a harmless refcount decrement.
void* AcquireProgram() {
    return dlopen(nullptr, RTLD_NOW);
}

const char* FileOf(const void* address) {
    Dl_info info;
    if (dladdr(address, &info) == 0) return nullptr;
    return info.dli_fname;
}

void* FindLoaded(const char* fileName) {
    return dlopen(fileName, RTLD_NOW | RTLD_NOLOAD);
}

void* Symbol(void* module, const char* symbol) {
    return dlsym(module, symbol);
}

}  // namespace Module
}  // namespace Platform
