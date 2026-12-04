#pragma once
// ============================================================================
// src/platform/common/platform_module.h -- loaded modules, off Windows (NOT RETAIL)
// ============================================================================
// The dynamic-loader questions that shared code asked of <dlfcn.h> in its POSIX arms
// (src/app/video_interface.cpp, src/app/main.cpp, src/diag/renderdoc_integration.cpp). Their
// Windows arms keep their own Win32 calls (LoadLibraryW, GetModuleHandleExW, GetProcAddress), so
// these have POSIX-family bodies only, as Platform::ExitProcess does (platform_os.h):
//   src/platform/posix/module_posix.cpp  Linux, macOS and Android (dlfcn)
//   src/platform/vita/module_vita.cpp    the PS Vita: one statically linked executable and no
//                                        dynamic loader, so there is no module to find
// D4_RULES C1: namespace `Platform`, free functions, NO OS header here.
// ============================================================================

namespace Platform {
namespace Module {

// The main program's own module handle with a reference taken (dlopen(NULL)); never null where the
// platform has one. Video::Device's interface slots hold it as their "DLL" and Shutdown hands each
// slot to Platform::ReleaseLibrary (src/app/video_interface.cpp SentinelModule).
void* AcquireProgram();

// The path of the module that holds `address` (dladdr's dli_fname: the exe or a shared object),
// or null when it is not known. The string belongs to the loader.
const char* FileOf(const void* address);

// An already-loaded library by file name, never loading it (dlopen(RTLD_NOLOAD)); null when it is
// not loaded. A diagnostic's question (RenderDoc's in-app capture).
void* FindLoaded(const char* fileName);

// `symbol` in a module from FindLoaded (dlsym), or null.
void* Symbol(void* module, const char* symbol);

}  // namespace Module
}  // namespace Platform
