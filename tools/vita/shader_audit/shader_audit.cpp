// ============================================================================
// tools/vita/shader_audit/shader_audit.cpp -- vita-shader-audit: Experiment 1's translation census (PC)
// ============================================================================
// NOT RETAIL. docs/PORTING_VITA_TASKS.md V1-2 (and the census half of V1-3's gate G1): can every
// retail program reach the PS Vita's shader compiler through the bring-up path?
//
//   vita-shader-audit <game dir> [--csv <file>] [--cg-dir <dir>] [--spv-dir <dir>]
//   (tools/vita/shader_audit/build.sh builds it on a Linux host or in Docker)
//   --cg-dir:  each translated program's Cg, for reading;
//   --spv-dir: each module LowerBaseInstance changed, as rewritten, for spirv-val.
//
// Every vertex and pixel permutation of the user's install (<game dir>/WinData/*.pkg, the top level
// only) goes down census.h's chain. The Cg is not compiled here: Sony's compiler (libshacccg.suprx)
// runs only on the console, which is what shader_compile_vita.cpp (the VPK built by build_vita.sh)
// is for. Not covered either: V1-2b's pixel comparison, and the ext.* DXBC rewrites
// (shader_rewrites.h), which are optional extensions: one the Vita cannot run answers "not supported".
//
// OUTPUT. census.h's summary on stdout and, with --csv, one row per permutation (census.h CsvHeader;
// the compile columns stay empty on the PC). Nothing written here goes into the tree: the CSV, the Cg
// and the SPIR-V are derived from the user's data and stay on the user's machine.
// ============================================================================
#include "census.h"

#include "shader_convert.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

// A path-safe name for the dumps.
std::string FileSafe(const std::string& s) {
    std::string out;
    for (char c : s) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                           c == '-' || c == '.';
        out += plain ? c : '_';
    }
    return out;
}

void Usage() {
    std::fprintf(stderr, "usage: vita-shader-audit <game dir> [--csv <file>] [--cg-dir <dir>] [--spv-dir <dir>]\n");
}

}  // namespace

int main(int argc, char** argv) {
    std::string gameDir;
    std::string csvPath;
    std::string cgDir;
    std::string spvDir;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--csv" && i + 1 < argc) {
            csvPath = argv[++i];
        } else if (arg == "--cg-dir" && i + 1 < argc) {
            cgDir = argv[++i];
        } else if (arg == "--spv-dir" && i + 1 < argc) {
            spvDir = argv[++i];
        } else if (gameDir.empty() && arg.rfind("--", 0) != 0) {
            gameDir = arg;
        } else {
            Usage();
            return 2;
        }
    }
    if (gameDir.empty()) {
        Usage();
        return 2;
    }

    std::error_code ec;
    std::vector<fs::path> packages;
    for (const auto& item : fs::directory_iterator(fs::path(gameDir) / "WinData", ec)) {
        if (item.is_regular_file() && item.path().extension() == ".pkg") packages.push_back(item.path());
    }
    std::sort(packages.begin(), packages.end());
    if (packages.empty()) {
        std::fprintf(stderr, "no WinData/*.pkg under %s\n", gameDir.c_str());
        return 2;
    }
    if (!cgDir.empty()) fs::create_directories(cgDir, ec);
    if (!spvDir.empty()) fs::create_directories(spvDir, ec);

    std::printf("vita-shader-audit: dxbc-spirv %s, mapping v%u, VkVita translator (third_party/vkvita_spirv), "
                "game dir %s\n",
                VideoVulkan::Shaders::CompilerCommit(), VideoVulkan::Shaders::kMappingVersion, gameDir.c_str());

    VitaCensus::Hooks hooks;
    hooks.translated = [&](VitaCensus::Row& row, bool vertex, const std::vector<uint32_t>& spirv, const char* cg) {
        const std::string base = FileSafe(row.package + "_" + row.entry) + "_" + std::to_string(row.permutation);
        if (!cgDir.empty()) {
            std::ofstream out(fs::path(cgDir) / (base + (vertex ? ".vert.cg" : ".frag.cg")),
                              std::ios::binary | std::ios::trunc);
            out << cg;
        }
        if (!spvDir.empty() && row.baseInstanceLoads != 0) {
            std::ofstream out(fs::path(spvDir) / (base + ".spv"), std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(spirv.data()), static_cast<std::streamsize>(spirv.size() * 4));
        }
    };

    std::vector<VitaCensus::Row> rows;
    std::vector<std::string> packageFailures;
    for (const fs::path& package : packages) {
        std::ifstream in(package, std::ios::binary);
        const PkgScan::RangeReader read = [&in](uint64_t offset, uint32_t size, std::vector<uint8_t>* out) {
            out->resize(size);
            in.clear();
            in.seekg(static_cast<std::streamoff>(offset));
            in.read(reinterpret_cast<char*>(out->data()), size);
            return static_cast<uint32_t>(in.gcount()) == size;
        };
        std::string why;
        if (!VitaCensus::CensusPackage(package.filename().string(), read, hooks, &rows, &why)) {
            packageFailures.push_back(package.filename().string() + ": " + why);
        }
    }

    if (!csvPath.empty()) {
        std::ofstream csv(csvPath, std::ios::binary | std::ios::trunc);
        csv << VitaCensus::CsvHeader();
        for (const VitaCensus::Row& r : rows)
            csv << VitaCensus::CsvRow(r);
    }

    std::printf("packages: %zu, permutations seen: %zu\n", packages.size(), rows.size());
    std::fputs(VitaCensus::SummaryText(VitaCensus::CurrentSummary(), rows.size()).c_str(), stdout);
    for (const std::string& f : packageFailures)
        std::printf("FAIL package %s\n", f.c_str());
    size_t ok = 0;
    for (const VitaCensus::Row& r : rows)
        ok += r.result == "ok" ? 1 : 0;
    return (ok == rows.size() && packageFailures.empty()) ? 0 : 1;
}
