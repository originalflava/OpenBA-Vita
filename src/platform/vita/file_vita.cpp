// ============================================================================
// src/platform/vita/file_vita.cpp -- Platform:: files and directories on the PS Vita
// ============================================================================
// The Vita twin of src/platform/posix/file_posix.cpp (src/platform/vita/README.md): it replaces
// that file whole. Every body keeps the Win32 primitive's result shape (BOOL as 1 / 0, DWORD
// counts, 32-bit seek results) because the ported callers test them retail's way, as there.
//
// THE CALLS are sceIo's, not newlib's: vita_file.h says why (64-bit seeks) and how paths get
// their device. The handle is the SceUID + 1 (vita_file.h).
//
// What differs from POSIX, and why:
//   FindFirst       sceIoDopen / sceIoDread, whose entries carry their stat: no stat per name.
//                   Sorted and matched as on POSIX (the NTFS order, '.' and '..' first; sceIoDread
//                   lists neither, so none is added).
//   File times      SceIoStat's SceDateTime, read as UTC [H: the Vita stamps files in UTC; a save's
//                   listed time is off by the time zone if not]. FILETIME as everywhere.
//   FileMove        fails when the destination exists, as MoveFileW; sceIoRename, else copy +
//                   remove (F.1 of plans/THREADS.md, as on POSIX).
//   FileReplace     sceIoRename fails on an existing destination: remove it, then rename. Not
//                   atomic: a crash between the two leaves only the new file's temporary name
//                   (newlib's own rename does the same, sys/vita/syscalls.c _rename_r).
//   FileCreateTemp  <run directory>/tmp/<3 chars of prefix><n>.tmp, exclusive create: no mkstemp
//                   in newlib's Vita port, and the run directory's drive keeps the move a rename.
//   ExecutablePath  the run directory's "OpenBA" (vita_paths.h kExecutablePath): the engine finds
//                   WinData/ beside it, as beside OpenBA.exe.
//   FormatLocalDateTime  newlib's localtime_r + strftime, as on POSIX.
// ============================================================================

#include "platform_file.h"
#include "vita_file.h"

#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>

#include <time.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "platform_time.h"   // FileTimeFromUnix

namespace Platform {

using Vita::FromUid;
using Vita::NativePath;
using Vita::Uid;

namespace {

constexpr uint32_t kFileAttributeNormal   = 0x80u;           // FILE_ATTRIBUTE_NORMAL
constexpr uint32_t kFileAttributeReadOnly = 0x01u;           // FILE_ATTRIBUTE_READONLY
constexpr uint32_t kInvalidSetFilePointer = 0xFFFFFFFFu;     // INVALID_SET_FILE_POINTER
constexpr uint32_t kInvalidFileSize       = 0xFFFFFFFFu;     // INVALID_FILE_SIZE
constexpr SceMode  kFileMode              = 0666;
constexpr SceMode  kDirMode               = 0777;

// Days from 1970-01-01 to y-m-d in the proleptic Gregorian calendar (H. Hinnant's days_from_civil).
int64_t DaysFromCivil(int64_t y, unsigned m, unsigned d) {
    y -= m <= 2 ? 1 : 0;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

uint64_t FileTimeOf(const SceDateTime& t) {
    if (t.year == 0) return FileTimeFromUnix(0, 0);
    const int64_t days = DaysFromCivil(t.year, t.month, t.day);
    const int64_t seconds = days * 86400 + t.hour * 3600 + t.minute * 60 + t.second;
    return FileTimeFromUnix(seconds, t.microsecond * 1000u);
}

uint32_t AttributesOf(const SceIoStat& st) {
    if (SCE_S_ISDIR(st.st_mode)) return kFileAttributeDirectory;
    return (st.st_mode & SCE_S_IWUSR) ? kFileAttributeNormal : kFileAttributeReadOnly;
}

// sceIoRead / sceIoWrite until `bytes` or end of file: ReadFile on a disk file returns a short count
// only at the end.
int32_t ReadAll(SceUID fd, void* dst, uint32_t bytes, uint32_t* got) {
    uint8_t* p = static_cast<uint8_t*>(dst);  // CAST-OK: byte_io
    uint32_t done = 0;
    while (done < bytes) {
        const SceSSize n = sceIoRead(fd, p + done, bytes - done);
        if (n < 0) {
            *got = done;
            return 0;
        }
        if (n == 0) break;
        done += static_cast<uint32_t>(n);
    }
    *got = done;
    return 1;
}

int32_t WriteAll(SceUID fd, const void* src, uint32_t bytes, uint32_t* written) {
    const uint8_t* p = static_cast<const uint8_t*>(src);  // CAST-OK: byte_io
    uint32_t done = 0;
    while (done < bytes) {
        const SceSSize n = sceIoWrite(fd, p + done, bytes - done);
        if (n <= 0) {
            *written = done;
            return 0;
        }
        done += static_cast<uint32_t>(n);
    }
    *written = done;
    return 1;
}

bool Exists(const std::string& native) {
    SceIoStat st;
    return sceIoGetstat(native.c_str(), &st) >= 0;
}

// F.1: MoveFileW's copy half. The destination must not exist (checked by the caller); the source is
// removed only once the copy is complete.
bool CopyThenRemove(const std::string& from, const std::string& to) {
    const SceUID in = sceIoOpen(from.c_str(), SCE_O_RDONLY, 0);
    if (in < 0) return false;
    SceIoStat st;
    if (sceIoGetstatByFd(in, &st) < 0 || SCE_S_ISDIR(st.st_mode)) {
        sceIoClose(in);
        return false;
    }
    const SceUID out = sceIoOpen(to.c_str(), SCE_O_WRONLY | SCE_O_CREAT | SCE_O_EXCL, kFileMode);
    if (out < 0) {
        sceIoClose(in);
        return false;
    }
    bool ok = true;
    std::vector<char> buf(65536);
    for (;;) {
        const SceSSize n = sceIoRead(in, buf.data(), static_cast<SceSize>(buf.size()));
        if (n < 0) {
            ok = false;
            break;
        }
        if (n == 0) break;
        uint32_t written = 0;
        if (!WriteAll(out, buf.data(), static_cast<uint32_t>(n), &written)) {
            ok = false;
            break;
        }
    }
    if (ok && sceIoSyncByFd(out, 0) < 0) ok = false;
    sceIoClose(in);
    if (sceIoClose(out) < 0) ok = false;
    if (!ok) {
        sceIoRemove(to.c_str());
        return false;
    }
    sceIoRemove(from.c_str());
    return true;
}

// ---- FindFirst / FindNext -----------------------------------------------------

// FsRtlIsNameInExpression's everyday subset, ASCII case-folded: '*' any run, '?' one character.
// "*.*" matches every name, as on Windows. (file_posix.cpp's matcher, unchanged.)
char16_t Upper(char16_t c) { return (c >= u'a' && c <= u'z') ? static_cast<char16_t>(c - 32) : c; }

bool Match(const char16_t* pat, const char16_t* name) {
    const char16_t* starPat = nullptr;
    const char16_t* starName = nullptr;
    while (*name != 0) {
        if (*pat == u'*') {
            starPat = ++pat;
            starName = name;
        } else if (*pat == u'?' || (*pat != 0 && Upper(*pat) == Upper(*name))) {
            ++pat;
            ++name;
        } else if (starPat != nullptr) {
            pat = starPat;
            name = ++starName;
        } else {
            return false;
        }
    }
    while (*pat == u'*') ++pat;
    return *pat == 0;
}

// NTFS returns a directory's entries in its upcase-table order: compare the upper-cased UTF-16
// units. ASCII is folded here; that covers every name the game writes (packages, mods, saves).
bool NtfsLess(const std::u16string& a, const std::u16string& b) {
    const size_t n = a.size() < b.size() ? a.size() : b.size();
    for (size_t i = 0; i < n; ++i) {
        const char16_t x = Upper(a[i]);
        const char16_t y = Upper(b[i]);
        if (x != y) return x < y;
    }
    return a.size() < b.size();
}

}  // namespace

struct FindObject {
    std::vector<FindData> entries;
    size_t next;
};

namespace {

void Fill(FindData* out, const std::u16string& name, const SceIoStat& st) {
    std::memset(out, 0, sizeof(*out));
    out->attributes = AttributesOf(st);
    const uint64_t ft = FileTimeOf(st.st_mtime);
    out->lastWriteTime[0] = static_cast<uint32_t>(ft);
    out->lastWriteTime[1] = static_cast<uint32_t>(ft >> 32);
    out->creationTime[0] = out->lastAccessTime[0] = out->lastWriteTime[0];
    out->creationTime[1] = out->lastAccessTime[1] = out->lastWriteTime[1];
    const uint64_t size = SCE_S_ISDIR(st.st_mode) ? 0u : static_cast<uint64_t>(st.st_size);
    out->sizeLow = static_cast<uint32_t>(size);
    out->sizeHigh = static_cast<uint32_t>(size >> 32);
    Posix::CopyOut(name, out->name, kMaxPath);
}

struct Listed {
    std::u16string name;
    SceIoStat stat;
};

}  // namespace

FindHandle FindFirst(const PathChar* pattern, FindData* out) {
    // Split "dir\pattern" at the last separator (either spelling).
    const size_t len = Posix::PathLength(pattern);
    size_t cut = len;
    while (cut > 0 && pattern[cut - 1] != u'\\' && pattern[cut - 1] != u'/') --cut;
    const std::string dir = NativePath(cut == 0 ? std::string(".") : Posix::Utf16ToUtf8(pattern, cut, true));
    std::u16string glob(pattern + cut, pattern + len);
    if (glob == u"*.*") glob = u"*";

    const SceUID d = sceIoDopen(dir.c_str());
    if (d < 0) return kInvalidFindHandle;
    std::vector<Listed> listed;
    SceIoDirent entry;
    for (;;) {
        std::memset(&entry, 0, sizeof(entry));
        if (sceIoDread(d, &entry) <= 0) break;
        const std::u16string name = Posix::Utf8ToUtf16(entry.d_name, std::strlen(entry.d_name));
        if (Match(glob.c_str(), name.c_str())) listed.push_back(Listed{name, entry.d_stat});
    }
    sceIoDclose(d);
    // The upcase order ('.' and '..' first where a device lists them).
    std::sort(listed.begin(), listed.end(), [](const Listed& a, const Listed& b) {
        const int ra = a.name == u"." ? 0 : a.name == u".." ? 1 : 2;
        const int rb = b.name == u"." ? 0 : b.name == u".." ? 1 : 2;
        if (ra != rb) return ra < rb;
        return NtfsLess(a.name, b.name);
    });
    if (listed.empty()) return kInvalidFindHandle;   // ERROR_FILE_NOT_FOUND

    FindObject* f = new FindObject();
    f->next = 0;
    f->entries.resize(listed.size());
    for (size_t i = 0; i < listed.size(); ++i) Fill(&f->entries[i], listed[i].name, listed[i].stat);
    *out = f->entries[f->next++];
    return f;
}

int32_t FindNext(FindHandle h, FindData* out) {
    if (h->next >= h->entries.size()) return 0;   // ERROR_NO_MORE_FILES
    *out = h->entries[h->next++];
    return 1;
}

int32_t FindClose(FindHandle h) {
    delete h;
    return 1;
}

// ---- files -------------------------------------------------------------------

FileHandle FileOpenRead(const PathChar* path) {
    return FromUid(sceIoOpen(NativePath(path).c_str(), SCE_O_RDONLY, 0));
}

// GetTempPathW + GetTempFileNameW + CreateFileW(CREATE_ALWAYS, share 0): an exclusive create in the
// run directory's tmp/ with the prefix's first three characters and a counter, as GetTempFileNameW
// names its files. The name written to `outPath` is the engine's (drive-less) spelling.
FileHandle FileCreateTemp(const PathChar* prefix, PathChar* outPath) {
    sceIoMkdir((std::string(Vita::kRunDrive) + Vita::kTempPath).c_str(), kDirMode);   // may exist
    const size_t plen = Posix::PathLength(prefix);
    const std::string head = std::string(Vita::kTempPath) + "/" +
                             Posix::Utf16ToUtf8(prefix, plen < 3 ? plen : 3, false);
    static uint32_t s_counter = 0;
    for (int attempt = 0; attempt < 0x10000; ++attempt) {
        const uint32_t n = (__atomic_add_fetch(&s_counter, 1u, __ATOMIC_RELAXED)) & 0xFFFFu;
        char suffix[16];
        std::snprintf(suffix, sizeof(suffix), "%X.tmp", static_cast<unsigned>(n));
        const std::string name = head + suffix;
        const SceUID fd = sceIoOpen(NativePath(name).c_str(), SCE_O_RDWR | SCE_O_CREAT | SCE_O_EXCL, kFileMode);
        if (fd >= 0) {
            Posix::CopyOut(Posix::Utf8ToUtf16(name.c_str(), name.size()), outPath, kMaxPath);
            return FromUid(fd);
        }
    }
    Posix::CopyOut(std::u16string(), outPath, kMaxPath);
    return kInvalidFileHandle;
}

int32_t FileRead(FileHandle h, void* dst, uint32_t bytes, uint32_t* got) {
    return ReadAll(Uid(h), dst, bytes, got);
}

int32_t FileWrite(FileHandle h, const void* src, uint32_t bytes, uint32_t* written) {
    return WriteAll(Uid(h), src, bytes, written);
}

uint32_t FileSeek32(FileHandle h, int32_t pos) {
    const SceOff r = sceIoLseek(Uid(h), static_cast<SceOff>(pos), SCE_SEEK_SET);
    return r < 0 ? kInvalidSetFilePointer : static_cast<uint32_t>(r);
}

uint32_t FileSize(FileHandle h) {
    SceIoStat st;
    if (sceIoGetstatByFd(Uid(h), &st) < 0) return kInvalidFileSize;
    return static_cast<uint32_t>(st.st_size);
}

// fix.large_packages (NOT RETAIL, docs/extensions/handins/LARGEPKM.md): sceIoLseek takes a 64-bit SceOff.
int32_t FileSeek64(FileHandle h, int64_t pos) {
    if (pos < 0) return 0;
    return sceIoLseek(Uid(h), static_cast<SceOff>(pos), SCE_SEEK_SET) == static_cast<SceOff>(pos) ? 1 : 0;
}

int64_t FileSize64(FileHandle h) {
    SceIoStat st;
    if (sceIoGetstatByFd(Uid(h), &st) < 0) return -1;
    return static_cast<int64_t>(st.st_size);
}

int32_t FileClose(FileHandle h) { return sceIoClose(Uid(h)) >= 0 ? 1 : 0; }

int32_t FileLastWrite(FileHandle h, uint64_t* fileTime) {
    SceIoStat st;
    if (sceIoGetstatByFd(Uid(h), &st) < 0) return 0;
    *fileTime = FileTimeOf(st.st_mtime);
    return 1;
}

int32_t FileDelete(const PathChar* path) { return sceIoRemove(NativePath(path).c_str()) >= 0 ? 1 : 0; }

// MoveFileW: fails when the destination exists, and moves across devices by copying (F.1).
int32_t FileMove(const PathChar* from, const PathChar* to) {
    const std::string src = NativePath(from);
    const std::string dst = NativePath(to);
    if (Exists(dst)) return 0;   // ERROR_ALREADY_EXISTS
    if (sceIoRename(src.c_str(), dst.c_str()) >= 0) return 1;
    return CopyThenRemove(src, dst) ? 1 : 0;
}

int32_t DirCreate(const PathChar* path) { return sceIoMkdir(NativePath(path).c_str(), kDirMode) >= 0 ? 1 : 0; }

FileHandle FileOpenReadShared(const PathChar* path) {
    return FromUid(sceIoOpen(NativePath(path).c_str(), SCE_O_RDONLY, 0));
}

FileHandle FileCreateWrite(const PathChar* path) {
    return FromUid(sceIoOpen(NativePath(path).c_str(), SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, kFileMode));
}

int32_t FileFlush(FileHandle h) { return sceIoSyncByFd(Uid(h), 0) >= 0 ? 1 : 0; }

// MoveFileExW(REPLACE_EXISTING | WRITE_THROUGH) without COPY_ALLOWED: the banner says why it is a
// remove, then a rename (the data was synced by FileFlush).
int32_t FileReplace(const PathChar* from, const PathChar* to) {
    const std::string src = NativePath(from);
    const std::string dst = NativePath(to);
    if (Exists(dst) && sceIoRemove(dst.c_str()) < 0) return 0;
    return sceIoRename(src.c_str(), dst.c_str()) >= 0 ? 1 : 0;
}

// ---- E.6: paths --------------------------------------------------------------

uint32_t PathAttributes(const PathChar* path) {
    SceIoStat st;
    if (sceIoGetstat(NativePath(path).c_str(), &st) < 0) return kInvalidPathAttributes;
    return AttributesOf(st);
}

// GetModuleFileNameW(NULL, buf, size): vita_paths.h's stand-in, truncated as GetModuleFileNameW
// truncates; the units written.
uint32_t ExecutablePath(PathChar* buf, uint32_t size) {
    const char* exe = Vita::kExecutablePath;
    return Posix::CopyOut(Posix::Utf8ToUtf16(exe, std::strlen(exe)), buf, size);
}

// ---- E.7: the local date / time of a FILETIME ----------------------------------

// localtime_r + strftime("%x" / "%H:%M"), as on POSIX. A failed conversion yields the empty string.
void FormatLocalDateTime(const uint32_t* fileTime, bool timePart, PathChar* out) {
    const uint64_t ft = (static_cast<uint64_t>(fileTime[1]) << 32) | fileTime[0];
    const int64_t unixSeconds = static_cast<int64_t>(ft / 10000000u) - kFileTimeUnixEpochSeconds;
    const time_t t = static_cast<time_t>(unixSeconds);
    struct tm tmv;
    char text[kDateTimeChars];
    size_t n = 0;
    if (::localtime_r(&t, &tmv) != nullptr)
        n = ::strftime(text, sizeof(text), timePart ? "%H:%M" : "%x", &tmv);
    Posix::CopyOut(Posix::Utf8ToUtf16(text, n), out, kDateTimeChars);
}

}  // namespace Platform
