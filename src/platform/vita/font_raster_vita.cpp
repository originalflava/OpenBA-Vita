// ============================================================================
// src/platform/vita/font_raster_vita.cpp -- the PS Vita twin of font_raster_posix.cpp
// ============================================================================
// NOT RETAIL. ext/resources/font_raster.h's contract over FreeType
// (src/platform/common/font_raster_freetype.cpp, KITFREE FREETYPE), as on Linux, macOS and
// Android. It replaces src/platform/posix/font_raster_posix.cpp whole on the Vita
// (src/platform/vita/README.md). One body differs, the face's lookup (FindFaceFile):
//   Linux reads /proc/self/exe and the password database for its font directories; the Vita has
//   neither. The VPK carries the release fonts (tools/release/fonts) under app0:fonts/
//   (vita_paths.h kFontDirectory); a `<face>.ttf` the player puts in the run directory is found
//   second, as one put beside OpenBA.exe is on Windows.
// Absent: "absent", and ext.sharp_ui keeps its retail(...) fallback, as everywhere.
// ============================================================================

#include "ext/resources/font_raster.h"
#include "font_raster_freetype.h"
#include "vita_paths.h"   // Platform::Vita::kFontDirectory, kRootPath

#include <sys/stat.h>

#include <map>
#include <mutex>
#include <string>

namespace Ext {
namespace Resources {

namespace {

std::mutex g_lock;

// Each face's file lookup, run once per process and face (review F-207: one lookup for the first
// face asked answered every later face).
struct FaceLookup {
    std::string path;   // empty when absent
    std::string why;
};
std::map<std::string, FaceLookup> g_faces;

bool IsFile(const std::string& path) {
    struct stat st;
    return ::stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

}  // namespace

namespace FreeTypeRaster {

bool FindFaceFile(const char* face, std::string& path, std::string* why) {
    path.clear();
    if (face == nullptr || *face == 0) {
        if (why) *why = "no face name";
        return false;
    }
    const std::string name = std::string(face) + ".ttf";
    const std::string candidates[] = {
        std::string(Platform::Vita::kFontDirectory) + name,
        std::string(Platform::Vita::kRootPath) + "/" + name,
    };
    std::string tried;
    for (const std::string& candidate : candidates) {
        if (IsFile(candidate)) {
            path = candidate;
            return true;
        }
        if (!tried.empty()) tried += ", ";
        tried += candidate;
    }
    if (why) *why = "no " + name + " (tried " + tried + ")";
    return false;
}

}  // namespace FreeTypeRaster

namespace {

// The face's file, looked up once per face; `why` when absent.
bool FacePath(const char* face, std::string& path, std::string* why) {
    auto found = g_faces.find(face);
    if (found == g_faces.end()) {
        FaceLookup look;
        if (FreeTypeRaster::FindFaceFile(face, look.path, &look.why)) {
            std::string family;
            if (!FreeTypeRaster::FamilyName(look.path.c_str(), family, &look.why)) {
                look.path.clear();
            } else if (family != face) {
                look.why = look.path + " is '" + family + "', not " + face;
                look.path.clear();
            }
        }
        found = g_faces.emplace(face, look).first;
    }
    path = found->second.path;
    if (path.empty() && why) *why = found->second.why;
    return !path.empty();
}

}  // namespace

const char* const* DefaultFaces(size_t& count) {
    static const char* const faces[] = {kGameFace, "Arial", "Helvetica"};
    count = sizeof faces / sizeof faces[0];
    return faces;
}

bool FaceAvailable(const char* face, std::string* why) {
    std::lock_guard<std::mutex> lock(g_lock);
    std::string path;
    return FacePath(face, path, why);
}

bool RasterizeFont(const char* face, int32_t pixelHeight, const int32_t* codepoints,
                   int32_t count, RasterFont& out, std::string* why) {
    out.glyphs.clear();
    out.height = 0;
    out.baseLine = 0;
    std::lock_guard<std::mutex> lock(g_lock);
    std::string path;
    if (!FacePath(face, path, why)) return false;
    return FreeTypeRaster::RasterizeFile(path.c_str(), face, pixelHeight, codepoints, count,
                                         FreeTypeRaster::DefaultOptions(), out, why);
}

}  // namespace Resources
}  // namespace Ext
