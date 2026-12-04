// ============================================================================
// src/platform/vita/file_map_vita.cpp -- Platform::FileMap* on the PS Vita (NOT RETAIL)
// ============================================================================
// Replaces src/platform/posix/file_map_posix.cpp. A user process cannot map a file (newlib has no
// mmap), and mapping a multi-hundred-megabyte package into a 32-bit address space would not be
// wanted anyway. FileMapOpen fails, and each caller takes its handle path, which is retail's:
//   src/engine/io/filesystem_openfile.cpp  PackedMapRead answers "not served", the read goes to
//                                          SetFilePointer + ReadFile
//   src/render/common/create_on_demand/    PackageMaps::Acquire returns null: no on-demand
//   payload.cpp                            creation from a mapped package (the eager path)
//   src/ext/derived_cache/derived_cache.cpp the cache reads its records through the handle
// ============================================================================

#include "platform_file.h"

namespace Platform {

bool FileMapOpen(FileHandle /*h*/, FileMapping* out) {
    *out = FileMapping{};
    return false;
}

void FileMapClose(FileMapping* m) {
    *m = FileMapping{};
}

}  // namespace Platform
