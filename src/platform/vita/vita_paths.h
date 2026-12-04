#pragma once
// ============================================================================
// src/platform/vita/vita_paths.h -- where OpenBA lives on a PS Vita (NOT RETAIL)
// ============================================================================
// docs/PORTING_VITA_DESIGN.md Appendix B.3. Everything the player owns or the game writes is
// under one data folder on the memory card:
//
//   ux0:data/OpenBA/                      the run directory (Platform::App::EnterRunDirectory)
//   ux0:data/OpenBA/WinData/*.pkg         the player's own retail packages (never in the VPK)
//   ux0:data/OpenBA/Documents/Banished/   settings.cfg and Save/ (Platform::DocumentsDir)
//   ux0:data/OpenBA/standalone_*.log      the logs and the boot state, as beside OpenBA.exe
//   app0:                                 the VPK: eboot.bin, sce_sys/, the fonts and licences
//
// THE ENGINE SEES DRIVE-LESS PATHS. System::Filename treats a ':' near the front of a path as a
// drive or package marker, and "ux0:" puts one at index 3. VitaSDK's newlib resolves a path that
// starts with '/' against the drive of its working directory (vitasdk/newlib 2e42829,
// newlib/libc/sys/vita/fs.c __realpath: "absolute path without drive"), and chdir() sets that
// directory. So EnterRunDirectory changes into kRunDirectory first, and every path the platform
// layer hands the engine is kRootPath-based ("/data/OpenBA/..."): Linux-shaped, no ':' at all.
// Only the twins below spell a drive, and only for files outside the run directory's drive.
// ============================================================================

namespace Platform {
namespace Vita {

// The run directory with its drive: the one chdir() target.
constexpr const char kRunDirectory[] = "ux0:data/OpenBA";
// Its drive. sceIo* calls take full device paths and know no working directory, so file_vita.cpp
// spells a drive-less engine path ("/data/...") as kRunDrive + path (NativePath there).
constexpr const char kRunDrive[] = "ux0:";
// The same directory as the engine sees it, once the working directory is on ux0:.
constexpr const char kRootPath[] = "/data/OpenBA";
// The "executable" the engine's paths are derived from: IO::FileSystem::SetupDirectories strips
// the file name and finds WinData/ beside it, as beside OpenBA.exe on Windows. The file itself is
// app0:eboot.bin; nothing opens this path.
constexpr const char kExecutablePath[] = "/data/OpenBA/OpenBA";
// The documents directory: settings.cfg and Save/ go under <here>/Banished/.
constexpr const char kDocumentsPath[] = "/data/OpenBA/Documents";
// Temporary files: inside the run directory, so a save's move after writing is a same-device rename.
constexpr const char kTempPath[] = "/data/OpenBA/tmp";
// The fonts shipped in the VPK (FrancophilSans, and anything else under app0:fonts/).
constexpr const char kFontDirectory[] = "app0:fonts/";

}  // namespace Vita
}  // namespace Platform
