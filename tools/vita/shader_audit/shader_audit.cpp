// ============================================================================
// tools/vita/shader_audit/shader_audit.cpp -- vita-shader-audit: Experiment 1's translation census
// ============================================================================
// NOT RETAIL. docs/PORTING_VITA_TASKS.md V1-2 (and the census half of V1-3's gate G1): can every
// retail program reach the PS Vita's shader compiler through the bring-up path?
//
//   vita-shader-audit <game dir> [--csv <file>] [--cg-dir <dir>] [--spv-dir <dir>]
//   (--spv-dir: each module LowerBaseInstance changed, as rewritten, for spirv-val)
//   (tools/vita/shader_audit/build.sh builds it on a Linux host or in Docker)
//
// Every vertex and pixel permutation of the user's install (tools/vulkan/pkg_scan.h, the reader of
// vulkan-shader-check) goes down the chain the VkVita renderer would run at load:
//   1. DXBC -> SPIR-V 1.6: the Vulkan backend's own converter (src/render/vulkan/shader_convert.cpp,
//      combined image samplers on, as for every game program);
//   2. SPIR-V 1.6 -> 1.3: the backend's 1.1 path (spirv_legalize.h DowngradeSpirv), VkVita being a
//      Vulkan 1.0 device;
//   3. the Vulkan 1.0 path's rewrites (spirv_legalize.h LowerBaseInstance: SV_InstanceID's
//      BaseInstance read as 0, which no GXM program can read);
//   4. SPIR-V -> Cg: VkVita's translator (third_party/vkvita_spirv, GPL-3.0-or-later).
// The last step a permutation fails at, and the translator's first error, are its census line.
//
// WHAT IT DOES NOT PROVE. The Cg is not compiled: Sony's compiler (libshacccg.suprx) runs only on
// the console, so a "translated" permutation may still be refused there. --cg-dir writes each Cg
// program to a local folder for that later on-device check. The pixel comparison of V1-2b is not
// done here either. The ext.* DXBC rewrites (shader_rewrites.h) are not census rows: they are
// optional extensions, and an extension the Vita cannot run answers "not supported".
//
// OUTPUT. A summary on stdout (per stage and per result, the failure messages grouped, the
// translator's warnings grouped) and, with --csv, one row per permutation:
//   package,entry,permutation,stage,result,reason,warnings,varyings,tex_units,uniforms,
//   uniform_bytes_est,spirv_words,cg_bytes
// result: ok | stage_fail | convert_fail | downgrade_fail | rewrite_fail | translate_fail. varyings: interpolants
// the program writes (vertex) or reads (pixel), built-ins left out. uniform_bytes_est: per
// constant buffer the highest uniform offset the Cg reads plus 16, summed (an estimate: the
// translator reports offsets, not sizes). Nothing written here goes into the tree: the CSV and the
// Cg are derived from the user's data and stay on the user's machine.
// ============================================================================
#include "shader_convert.h"
#include "spirv_legalize.h"
#include "pkg_scan.h"
#include "vkv_spirv.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace VideoVulkan::Shaders;

namespace {

struct TranslateLog {
    std::string firstError;
    std::vector<std::string> warnings;
};

void OnTranslatorLog(VkvSpirvLogLevel level, const char* msg, void* user) {
    TranslateLog* log = static_cast<TranslateLog*>(user);
    if (level == VKV_SPIRV_LOG_ERROR) {
        if (log->firstError.empty()) log->firstError = msg;
    } else if (level == VKV_SPIRV_LOG_WARN) {
        log->warnings.push_back(msg);
    }
}

// A CSV field: quoted when it holds a comma, a quote or a line break.
std::string Csv(const std::string& s) {
    if (s.find_first_of(",\"\n\r") == std::string::npos) return s;
    std::string out = "\"";
    for (char c : s) {
        if (c == '"') out += '"';
        out += (c == '\n' || c == '\r') ? ' ' : c;
    }
    return out + "\"";
}

// A path-safe name for the Cg dump.
std::string FileSafe(const std::string& s) {
    std::string out;
    for (char c : s) {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                           c == '-' || c == '.';
        out += plain ? c : '_';
    }
    return out;
}

// Interpolants: the plain (non built-in) outputs of a vertex program, inputs of a pixel program.
unsigned Varyings(const ShaderReflection& refl, Stage stage) {
    const std::vector<IoElement>& io = stage == Stage::Vertex ? refl.outputs : refl.inputs;
    unsigned n = 0;
    for (const IoElement& e : io) {
        if (e.builtIn == IoElement::kNoBuiltIn) n++;
    }
    return n;
}

uint32_t UniformBytesEstimate(const VkvSpirvResult& r) {
    std::map<std::pair<int32_t, uint32_t>, uint32_t> highest;
    for (uint32_t i = 0; i < r.uniCount; ++i) {
        const VkvSpirvUniform& u = r.unis[i];
        uint32_t& h = highest[{u.set, u.binding}];
        h = std::max(h, u.offset + 16);
    }
    uint32_t sum = 0;
    for (const auto& kv : highest)
        sum += kv.second;
    return sum;
}

struct Row {
    std::string package;
    std::string entry;
    int permutation = 0;
    std::string stage = "?";
    std::string result;
    std::string reason;
    unsigned warnings = 0;
    unsigned varyings = 0;
    unsigned texUnits = 0;
    unsigned uniforms = 0;
    uint32_t uniformBytes = 0;
    size_t spirvWords = 0;
    size_t cgBytes = 0;
};

struct Counts {
    unsigned programs = 0;
    unsigned permutations = 0;
    std::map<std::string, unsigned> byResult;
    unsigned maxVaryings = 0;
    unsigned maxTexUnits = 0;
    uint32_t maxUniformBytes = 0;
};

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
                CompilerCommit(), kMappingVersion, gameDir.c_str());

    std::vector<Row> rows;
    Counts stage[2];
    std::map<std::string, unsigned> failureReasons;
    std::map<std::string, unsigned> warningTexts;
    std::vector<std::string> packageFailures;

    for (const fs::path& package : packages) {
        std::ifstream in(package, std::ios::binary);
        std::vector<uint8_t> data{std::istreambuf_iterator<char>(in), {}};
        std::vector<PkgScan::Entry> entries;
        std::string why;
        if (!PkgScan::ReadPackage(data, &entries, &why)) {
            packageFailures.push_back(package.filename().string() + ": " + why);
            continue;
        }
        std::vector<uint8_t> plain;
        for (const PkgScan::Entry& e : entries) {
            if (static_cast<size_t>(e.offset) + e.size > data.size()) continue;
            const uint8_t* bytes = data.data() + e.offset;
            if (!PkgScan::Decompress(bytes, e.size, &plain)) plain.assign(bytes, bytes + e.size);
            const auto containers = PkgScan::FindContainers(plain);
            if (containers.empty()) continue;
            int permutation = 0;
            bool counted[2] = {false, false};
            for (const auto& c : containers) {
                const uint8_t* blob = plain.data() + c.first;
                Row row;
                row.package = package.filename().string();
                row.entry = e.name;
                row.permutation = permutation++;

                Stage s = Stage::Vertex;
                if (!StageOfDxbc(blob, c.second, &s, &why)) {
                    row.result = "stage_fail";
                    row.reason = why;
                    failureReasons["stage: " + why]++;
                    rows.push_back(row);
                    continue;
                }
                const int si = static_cast<int>(s);
                row.stage = StageName(s);
                if (!counted[si]) {
                    counted[si] = true;
                    stage[si].programs++;
                }
                stage[si].permutations++;

                std::vector<uint32_t> spirv;
                ShaderReflection refl;
                ConvertOptions options;
                options.combineSamplers = true;   // as the backend converts every game program
                if (!ConvertDxbc(blob, c.second, s, &spirv, &refl, &why, options)) {
                    row.result = "convert_fail";
                    row.reason = why;
                } else if (!DowngradeSpirv(&spirv, &why)) {
                    row.result = "downgrade_fail";
                    row.reason = why;
                } else if (uint32_t lowered = 0; !LowerBaseInstance(&spirv, &lowered, &why)) {
                    row.result = "rewrite_fail";
                    row.reason = why;
                } else {
                    if (!spvDir.empty() && lowered != 0) {
                        // The rewritten module, for `spirv-val --target-env vulkan1.0` (build.sh's note).
                        const std::string name = FileSafe(row.package + "_" + row.entry) + "_" +
                                                 std::to_string(row.permutation) + ".spv";
                        std::ofstream out(fs::path(spvDir) / name, std::ios::binary | std::ios::trunc);
                        out.write(reinterpret_cast<const char*>(spirv.data()),
                                  static_cast<std::streamsize>(spirv.size() * 4));
                    }
                    row.varyings = Varyings(refl, s);
                    row.spirvWords = spirv.size();
                    TranslateLog log;
                    VkvSpirvResult r;
                    const VkvSpirvStage vs = s == Stage::Vertex ? VKV_SPIRV_VERTEX : VKV_SPIRV_FRAGMENT;
                    if (vkv_spirv_translate(spirv.data(), spirv.size(), vs, OnTranslatorLog, &log, &r) != 0) {
                        row.result = "translate_fail";
                        row.reason = log.firstError.empty() ? "translator failed without a message" : log.firstError;
                    } else {
                        row.result = "ok";
                        row.texUnits = r.texCount;
                        row.uniforms = r.uniCount;
                        row.uniformBytes = UniformBytesEstimate(r);
                        row.cgBytes = r.cg != nullptr ? std::char_traits<char>::length(r.cg) : 0;
                        if (!cgDir.empty() && r.cg != nullptr) {
                            const std::string name = FileSafe(row.package + "_" + row.entry) + "_" +
                                                     std::to_string(row.permutation) +
                                                     (s == Stage::Vertex ? ".vert.cg" : ".frag.cg");
                            std::ofstream out(fs::path(cgDir) / name, std::ios::binary | std::ios::trunc);
                            out << r.cg;
                        }
                        vkv_spirv_free(&r);
                    }
                    row.warnings = static_cast<unsigned>(log.warnings.size());
                    for (const std::string& w : log.warnings)
                        warningTexts[w]++;
                }
                if (row.result != "ok") failureReasons[row.result + ": " + row.reason]++;
                Counts& t = stage[si];
                t.byResult[row.result]++;
                t.maxVaryings = std::max(t.maxVaryings, row.varyings);
                t.maxTexUnits = std::max(t.maxTexUnits, row.texUnits);
                t.maxUniformBytes = std::max(t.maxUniformBytes, row.uniformBytes);
                rows.push_back(row);
            }
        }
    }

    if (!csvPath.empty()) {
        std::ofstream csv(csvPath, std::ios::binary | std::ios::trunc);
        csv << "package,entry,permutation,stage,result,reason,warnings,varyings,tex_units,uniforms,"
               "uniform_bytes_est,spirv_words,cg_bytes\n";
        for (const Row& r : rows) {
            csv << Csv(r.package) << ',' << Csv(r.entry) << ',' << r.permutation << ',' << r.stage << ',' << r.result
                << ',' << Csv(r.reason) << ',' << r.warnings << ',' << r.varyings << ',' << r.texUnits << ','
                << r.uniforms << ',' << r.uniformBytes << ',' << r.spirvWords << ',' << r.cgBytes << '\n';
        }
    }

    std::printf("packages: %zu, permutations seen: %zu\n", packages.size(), rows.size());
    unsigned okTotal = 0;
    for (int i = 0; i < 2; ++i) {
        const Counts& t = stage[i];
        std::printf("%-6s programs %u, permutations %u:", StageName(static_cast<Stage>(i)), t.programs,
                    t.permutations);
        for (const auto& kv : t.byResult)
            std::printf(" %s %u", kv.first.c_str(), kv.second);
        std::printf(" | max varyings %u, max texture units %u, max uniform bytes (est.) %u\n", t.maxVaryings,
                    t.maxTexUnits, t.maxUniformBytes);
        const auto ok = t.byResult.find("ok");
        if (ok != t.byResult.end()) okTotal += ok->second;
    }
    std::printf("translated: %u / %zu\n", okTotal, rows.size());
    for (const std::string& f : packageFailures)
        std::printf("FAIL package %s\n", f.c_str());
    if (!failureReasons.empty()) std::printf("failures, grouped:\n");
    for (const auto& kv : failureReasons)
        std::printf("  %5u x %s\n", kv.second, kv.first.c_str());
    if (!warningTexts.empty()) std::printf("translator warnings, grouped:\n");
    for (const auto& kv : warningTexts)
        std::printf("  %5u x %s\n", kv.second, kv.first.c_str());
    return (okTotal == rows.size() && packageFailures.empty()) ? 0 : 1;
}
