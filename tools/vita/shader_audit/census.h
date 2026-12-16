#pragma once
// ============================================================================
// tools/vita/shader_audit/census.h -- the Vita shader census chain, one package at a time
// ============================================================================
// NOT RETAIL. docs/PORTING_VITA_TASKS.md V1-2. The chain every retail permutation goes down, shared by
// the PC tool (shader_audit.cpp, vita-shader-audit) and the console test (shader_compile_vita.cpp,
// the VPK that hands each Cg program to libshacccg.suprx):
//   1. DXBC -> SPIR-V 1.6: the Vulkan backend's converter (src/render/vulkan/shader_convert.cpp),
//      combined image samplers on, as for every game program;
//   2. SPIR-V 1.6 -> 1.3: the backend's 1.1 path (spirv_legalize.h DowngradeSpirv);
//   3. the Vulkan 1.0 path's rewrites (spirv_legalize.h LowerBaseInstance);
//   4. SPIR-V -> Cg: VkVita's translator (third_party/vkvita_spirv, GPL-3.0-or-later).
// A caller reads the package through a range reader (pkg_scan.h), so the 132 MB data0.pkg is never
// held whole, and gets a hook per translated program (the console test compiles it there).
// ============================================================================
#include "pkg_scan.h"
#include "shader_convert.h"
#include "vkv_spirv.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace VitaCensus {

struct Row {
    std::string package;
    std::string entry;
    int permutation = 0;
    std::string stage = "?";
    // ok | stage_fail | convert_fail | downgrade_fail | rewrite_fail | translate_fail
    std::string result;
    std::string reason;
    unsigned warnings = 0;
    unsigned varyings = 0;            // interpolants written (vertex) / read (pixel), built-ins left out
    unsigned texUnits = 0;
    unsigned uniforms = 0;
    uint32_t uniformBytes = 0;        // per constant buffer the highest offset read + 16, summed (estimate)
    uint32_t baseInstanceLoads = 0;   // LowerBaseInstance's rewrites
    uint32_t packedMerged = 0;        // MergePackedVaryings's merged variables (the last CSV column)
    size_t spirvWords = 0;
    size_t cgBytes = 0;
    // Filled by the console test's hook (empty on the PC): ok | fail.
    std::string compile;
    std::string compileError;
    uint32_t gxpBytes = 0;
    uint32_t defaultUniformBytes = 0;   // sceGxmProgramGetDefaultUniformBufferSize
    double compileMs = 0.0;
};

// What a hook sees of a permutation that translated.
struct Translation {
    bool vertex = false;
    const std::vector<uint32_t>* original = nullptr;   // the converter's SPIR-V 1.6 (the desktop module)
    const std::vector<uint32_t>* lowered = nullptr;    // after the downgrade and rewrites: the translator's input
    const VideoVulkan::Shaders::ShaderReflection* refl = nullptr;
    const VkvSpirvResult* result = nullptr;            // the Cg and its uniform / texture-unit table
};

struct Hooks {
    // A permutation that translated: its row (the hook may fill the compile fields) and the translation.
    std::function<void(Row& row, const Translation& t)> translated;
    // Every row, once final (the console test logs progress from here).
    std::function<void(const Row& row)> done;
};

// Every permutation of every program in one package. False with *why when its directory cannot be
// read (no row then).
bool CensusPackage(const std::string& packageName, const PkgScan::RangeReader& read, const Hooks& hooks,
                   std::vector<Row>* rows, std::string* why);

// The census line the PC tool and the console test both print: per stage, per result, the failure
// reasons and translator warnings grouped.
struct Summary {
    unsigned programs[2] = {0, 0};
    unsigned permutations[2] = {0, 0};
    std::map<std::string, unsigned> byResult[2];
    std::map<std::string, unsigned> failures;
    std::map<std::string, unsigned> warnings;
    unsigned maxVaryings[2] = {0, 0};
    unsigned maxTexUnits[2] = {0, 0};
    uint32_t maxUniformBytes[2] = {0, 0};
};
Summary& CurrentSummary();

// The CSV header and one row (the compile columns are empty on the PC).
std::string CsvHeader();
std::string CsvRow(const Row& row);

// "programs N, permutations N: ok N ..." lines, then the grouped failures and warnings.
std::string SummaryText(const Summary& s, size_t rows);

}  // namespace VitaCensus
