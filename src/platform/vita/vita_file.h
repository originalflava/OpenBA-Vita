#pragma once
// ============================================================================
// src/platform/vita/vita_file.h -- the file handle and the device path on the PS Vita (NOT RETAIL)
// ============================================================================
// Shared by file_vita.cpp and file_rw_vita.cpp, which hand each other's handles to one another
// (the derived-data cache opens with FileOpenExclusive and reads with FileRead).
//
// THE HANDLE is the sceIo file's SceUID + 1 in the pointer slot. A valid SceUID is positive, so the
// slot is never 0 and never -1, the two values every opener's caller rejects
// (`LEA RAX,[h-1] ; CMP RAX,-3`), as fd + 1 is on POSIX.
//
// WHY sceIo AND NOT newlib. newlib's off_t is 32-bit on the Vita and its lseek is sceIoLseek32
// (vitasdk/newlib 2e42829, sys/vita/syscalls.c _lseek_r), so a seek past 2 GiB fails;
// fix.large_packages (FileSeek64 / FileSize64) needs sceIoLseek's 64-bit SceOff.
//
// THE PATH. sceIo knows no working directory. An engine path arrives drive-less ("/data/OpenBA/..."
// once posix_path.h has turned '\' into '/'; vita_paths.h says why) or relative to the run
// directory; NativePath gives it its device: kRunDrive + "/data/..." or kRunDirectory + "/" + rel.
// A path that already names a device ("app0:...", "ux0:...") is left alone.
// ============================================================================

#include <psp2/types.h>

#include <cstdint>
#include <cstring>
#include <string>

#include "platform_file.h"
#include "platform/posix/posix_path.h"
#include "vita_paths.h"

namespace Platform {
namespace Vita {

inline FileHandle FromUid(SceUID uid) {
    if (uid < 0) return kInvalidFileHandle;
    return reinterpret_cast<FileHandle>(static_cast<uintptr_t>(uid) + 1u);  // CAST-OK: ptr_int
}

inline SceUID Uid(FileHandle h) {
    return static_cast<SceUID>(reinterpret_cast<uintptr_t>(h) - 1u);  // CAST-OK: ptr_int
}

// True when `p` names a device ("ux0:", "app0:"): a ':' before the first '/'.
inline bool HasDevice(const std::string& p) {
    const size_t colon = p.find(':');
    return colon != std::string::npos && p.find('/') > colon;
}

// A UTF-8 path with '/' separators, given its device.
inline std::string NativePath(const std::string& p) {
    if (HasDevice(p)) return p;
    if (!p.empty() && p[0] == '/') return std::string(kRunDrive) + p;
    return std::string(kRunDirectory) + "/" + p;
}

// An engine path (PathChar, '\' separators) as a device path.
inline std::string NativePath(const PathChar* path) {
    return NativePath(Posix::ToNative(path));
}

}  // namespace Vita
}  // namespace Platform
