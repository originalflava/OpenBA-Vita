// ============================================================================
// src/platform/vita/file_rw_vita.cpp -- Platform::FileOpenExclusive / FileTruncate (NOT RETAIL)
// ============================================================================
// Replaces src/platform/posix/file_rw_posix.cpp (Issue #13, docs/extensions/handins/COMPRESSAO.md:
// the derived-data cache's files). The handle is the sceIo SceUID + 1, as in file_vita.cpp, which
// reads and writes these handles (vita_file.h).
//
// THE LOCK. POSIX takes flock(LOCK_EX | LOCK_NB) so that a second process cannot open the cache
// while one has it. The Vita runs one game at a time and this process opens the lock file once
// (DerivedCache::Open), so the exclusive open is a plain open: a second open of the same path in
// this process would succeed where Linux fails it, and no caller makes one.
// ============================================================================

#include "platform_file.h"
#include "vita_file.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>

#include <cstdio>
#include <cstring>

namespace Platform {

using Vita::FromUid;
using Vita::NativePath;
using Vita::Uid;

namespace {

// Read-write, created when missing. On the device sceIoOpen(SCE_O_RDWR | SCE_O_CREAT) on ux0: answered
// 0x80010016 (EINVAL) for the derived cache's lock, every run: the cache never opened. When that open is
// refused, the file is created write-only and opened again read-write without SCE_O_CREAT. Both codes
// are logged once until the device shows which form ux0: takes.
SceUID OpenReadWriteCreate(const std::string& native) {
    SceUID fd = sceIoOpen(native.c_str(), SCE_O_RDWR | SCE_O_CREAT, 0666);
    if (fd >= 0) return fd;
    const SceUID first = fd;
    const SceUID made = sceIoOpen(native.c_str(), SCE_O_WRONLY | SCE_O_CREAT, 0666);
    if (made >= 0) sceIoClose(made);
    fd = sceIoOpen(native.c_str(), SCE_O_RDWR, 0);
    static bool logged = false;
    if (!logged) {
        logged = true;
        std::fprintf(stderr, "[Vita] %s: sceIoOpen RDWR|CREAT 0x%08x, WRONLY|CREAT 0x%08x, then RDWR 0x%08x\n",
                     native.c_str(), static_cast<unsigned>(first), static_cast<unsigned>(made),
                     static_cast<unsigned>(fd));
    }
    return fd;
}

}  // namespace

FileHandle FileOpenExclusive(const PathChar* path) {
    return FromUid(OpenReadWriteCreate(NativePath(path)));
}

// No posix_fadvise: the sequential-scan hint is dropped.
FileHandle FileOpenWriteShared(const PathChar* path, bool /*sequentialScan*/) {
    return FromUid(OpenReadWriteCreate(NativePath(path)));
}

// ftruncate's twin: the file's size through sceIoChstatByFd(SCE_CST_SIZE).
int32_t FileTruncate(FileHandle h, int64_t size) {
    if (size < 0) return 0;
    SceIoStat st;
    std::memset(&st, 0, sizeof(st));
    st.st_size = static_cast<SceOff>(size);
    return sceIoChstatByFd(Uid(h), &st, SCE_CST_SIZE) >= 0 ? 1 : 0;
}

}  // namespace Platform
