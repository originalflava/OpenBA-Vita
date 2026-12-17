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

FileHandle FileOpenExclusive(const PathChar* path) {
    const std::string native = NativePath(path);
    const SceUID fd = sceIoOpen(native.c_str(), SCE_O_RDWR | SCE_O_CREAT, 0644);
    // The derived cache's lock has failed on every device run so far ("in use by another instance"
    // with no other instance): its error code, once, until the cause is known.
    static bool logged = false;
    if (fd < 0 && !logged) {
        logged = true;
        std::fprintf(stderr, "[Vita] FileOpenExclusive %s: sceIoOpen 0x%08x\n", native.c_str(),
                     static_cast<unsigned>(fd));
    }
    return FromUid(fd);
}

// No posix_fadvise: the sequential-scan hint is dropped.
FileHandle FileOpenWriteShared(const PathChar* path, bool /*sequentialScan*/) {
    return FromUid(sceIoOpen(NativePath(path).c_str(), SCE_O_RDWR | SCE_O_CREAT, 0644));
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
