// ============================================================================
// src/platform/vita/settings_vita.cpp -- the settings seam on the PS Vita
// ============================================================================
// The Vita twin of src/platform/posix/settings_posix.cpp (src/platform/common/platform_settings.h).
//
// DocumentsDir: <run directory>/Documents (vita_paths.h kDocumentsPath), drive-less like every path
// the engine sees. GetSaveDirectory appends "\Banished\Save\" as on Windows, so the save folder
// keeps retail's layout and copies 1:1 to a PC (docs/PORTING_VITA_DESIGN.md Appendix B.3). Linux
// reads the password database for its home; the Vita has none.
//
// ReadWholeFile / WriteFileAtomic: the POSIX bodies over newlib's open / read / write / fsync /
// rename, which resolve the drive-less path against the run directory's drive (vita_paths.h).
// Small files only (settings.cfg), so newlib's 32-bit offsets do not matter here. Its rename
// replaces an existing destination by removing it first (vitasdk/newlib sys/vita/syscalls.c
// _rename_r): not atomic, so a crash between the two leaves settings.cfg.tmp and no settings.cfg,
// and the next boot writes defaults. ALLOCATOR-FREE: std::string and the C library only
// (platform_settings.h).
//
// ReadLegacySettings: there is no legacy store; always false.
// ============================================================================

#include "platform_settings.h"
#include "platform_file.h"                 // EnsureDirChain: WriteFileAtomic's parent directories
#include "platform/posix/posix_path.h"     // Posix::Utf8ToUtf16
#include "vita_paths.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <string>

#include "system/String.h"

namespace {

std::string NativeSlashes(const char* s) {
    std::string out = s;
    for (char& c : out) {
        if (c == '\\') c = '/';
    }
    return out;
}

bool WriteAll(int fd, const char* data, size_t n) {
    while (n > 0) {
        const ssize_t w = ::write(fd, data, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (w == 0) return false;
        data += w;
        n -= static_cast<size_t>(w);
    }
    return true;
}

}  // namespace

namespace Platform {

bool DocumentsDir(std::string& out) {
    out = Vita::kDocumentsPath;
    return true;
}

bool DocumentsDir(System::String& out) {
    std::string dir;
    if (!DocumentsDir(dir))
        return false;
    out = System::String(dir.c_str());
    return true;
}

bool ReadWholeFile(const char* pathUtf8, std::string& out) {
    if (pathUtf8 == nullptr || pathUtf8[0] == 0)
        return false;
    const std::string path = NativeSlashes(pathUtf8);
    const int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0)
        return false;
    std::string data;
    char chunk[16384];
    bool ok = true;
    for (;;) {
        const ssize_t n = ::read(fd, chunk, sizeof(chunk));
        if (n < 0) {
            if (errno == EINTR) continue;
            ok = false;
            break;
        }
        if (n == 0) break;
        data.append(chunk, static_cast<size_t>(n));
    }
    ::close(fd);
    if (!ok)
        return false;
    out.swap(data);
    return true;
}

bool WriteFileAtomic(const char* pathUtf8, const char* data, size_t n) {
    if (pathUtf8 == nullptr || pathUtf8[0] == 0)
        return false;
    const std::string path = NativeSlashes(pathUtf8);
    const std::string tmp = path + ".tmp";
    const size_t cut = path.find_last_of('/');
    if (cut != std::string::npos && cut > 0)
        Platform::EnsureDirChain(Posix::Utf8ToUtf16(path.c_str(), cut).c_str());   // platform_file.h
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
        return false;
    bool ok = WriteAll(fd, data, n);
    if (ok && ::fsync(fd) != 0)
        ok = false;
    if (::close(fd) != 0)
        ok = false;
    if (ok && ::rename(tmp.c_str(), path.c_str()) != 0)
        ok = false;
    if (!ok)
        ::unlink(tmp.c_str());
    return ok;
}

bool ReadLegacySettings(void (*)(void* ctx, const char* key, const char* value), void*) {
    return false;
}

}  // namespace Platform
