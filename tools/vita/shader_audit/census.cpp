// ============================================================================
// tools/vita/shader_audit/census.cpp -- the Vita shader census chain (census.h)
// ============================================================================
// NOT RETAIL. docs/PORTING_VITA_TASKS.md V1-2.
// ============================================================================
#include "census.h"

#include "shader_convert.h"
#include "spirv_legalize.h"
#include "vkv_spirv.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

using namespace VideoVulkan::Shaders;

namespace VitaCensus {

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

// One permutation down the chain.
void RunPermutation(const uint8_t* blob, size_t size, Row* row, Summary* sum, const Hooks& hooks, bool* counted) {
    std::string why;
    Stage s = Stage::Vertex;
    if (!StageOfDxbc(blob, size, &s, &why)) {
        row->result = "stage_fail";
        row->reason = why;
        sum->failures["stage: " + why]++;
        return;
    }
    const int si = static_cast<int>(s);
    row->stage = StageName(s);
    if (!counted[si]) {
        counted[si] = true;
        sum->programs[si]++;
    }
    sum->permutations[si]++;

    std::vector<uint32_t> spirv;
    ShaderReflection refl;
    ConvertOptions options;
    options.combineSamplers = true;   // as the backend converts every game program
    std::vector<uint32_t> original;   // the desktop module, before the Vita rewrites (V1-2b's reference)
    if (!ConvertDxbc(blob, size, s, &spirv, &refl, &why, options)) {
        row->result = "convert_fail";
        row->reason = why;
    } else if ((original = spirv, !DowngradeSpirv(&spirv, &why))) {
        row->result = "downgrade_fail";
        row->reason = why;
    } else if (!LowerBaseInstance(&spirv, &row->baseInstanceLoads, &why)) {
        row->result = "rewrite_fail";
        row->reason = why;
    } else if (!MergePackedVaryings(&spirv, &row->packedMerged, &why)) {
        row->result = "rewrite_fail";
        row->reason = why;
    } else {
        row->varyings = Varyings(refl, s);
        row->spirvWords = spirv.size();
        TranslateLog log;
        VkvSpirvResult r;
        const VkvSpirvStage vs = s == Stage::Vertex ? VKV_SPIRV_VERTEX : VKV_SPIRV_FRAGMENT;
        if (vkv_spirv_translate(spirv.data(), spirv.size(), vs, OnTranslatorLog, &log, &r) != 0) {
            row->result = "translate_fail";
            row->reason = log.firstError.empty() ? "translator failed without a message" : log.firstError;
        } else {
            row->result = "ok";
            row->texUnits = r.texCount;
            row->uniforms = r.uniCount;
            row->uniformBytes = UniformBytesEstimate(r);
            row->cgBytes = r.cg != nullptr ? std::strlen(r.cg) : 0;
            if (hooks.translated && r.cg != nullptr) {
                Translation t;
                t.vertex = s == Stage::Vertex;
                t.original = &original;
                t.lowered = &spirv;
                t.refl = &refl;
                t.result = &r;
                hooks.translated(*row, t);
            }
            vkv_spirv_free(&r);
        }
        row->warnings = static_cast<unsigned>(log.warnings.size());
        for (const std::string& w : log.warnings)
            sum->warnings[w]++;
    }
    if (row->result != "ok") sum->failures[row->result + ": " + row->reason]++;
    if (!row->compile.empty() && row->compile != "ok") sum->failures["compile: " + row->compileError]++;
    sum->byResult[si][row->result]++;
    if (!row->compile.empty()) sum->byResult[si]["compile_" + row->compile]++;
    sum->maxVaryings[si] = std::max(sum->maxVaryings[si], row->varyings);
    sum->maxTexUnits[si] = std::max(sum->maxTexUnits[si], row->texUnits);
    sum->maxUniformBytes[si] = std::max(sum->maxUniformBytes[si], row->uniformBytes);
}

}  // namespace

Summary& CurrentSummary() {
    static Summary s;
    return s;
}

bool CensusPackage(const std::string& packageName, const PkgScan::RangeReader& read, const Hooks& hooks,
                   std::vector<Row>* rows, std::string* why) {
    std::vector<PkgScan::Entry> entries;
    if (!PkgScan::ReadPackage(read, &entries, why)) return false;
    Summary& sum = CurrentSummary();
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> plain;
    for (const PkgScan::Entry& e : entries) {
        // Only program resources hold DXBC: skip the rest without reading them (textures, meshes,
        // sounds are most of the 170 MB).
        if (e.name.size() < 4 || e.name.compare(e.name.size() - 4, 4, ".crs") != 0) continue;
        if (!read(e.offset, e.size, &bytes)) continue;
        if (!PkgScan::Decompress(bytes.data(), bytes.size(), &plain)) plain = bytes;
        const auto containers = PkgScan::FindContainers(plain);
        int permutation = 0;
        bool counted[2] = {false, false};
        for (const auto& c : containers) {
            Row row;
            row.package = packageName;
            row.entry = e.name;
            row.permutation = permutation++;
            RunPermutation(plain.data() + c.first, c.second, &row, &sum, hooks, counted);
            if (hooks.done) hooks.done(row);
            rows->push_back(row);
        }
    }
    return true;
}

std::string CsvHeader() {
    return "package,entry,permutation,stage,result,reason,warnings,varyings,tex_units,uniforms,uniform_bytes_est,"
           "base_instance_loads,spirv_words,cg_bytes,compile,compile_error,gxp_bytes,default_uniform_bytes,"
           "compile_ms,packed_merged\n";
}

std::string CsvRow(const Row& r) {
    char ms[32];
    std::snprintf(ms, sizeof(ms), "%.2f", r.compileMs);
    return Csv(r.package) + ',' + Csv(r.entry) + ',' + std::to_string(r.permutation) + ',' + r.stage + ',' +
           r.result + ',' + Csv(r.reason) + ',' + std::to_string(r.warnings) + ',' + std::to_string(r.varyings) +
           ',' + std::to_string(r.texUnits) + ',' + std::to_string(r.uniforms) + ',' +
           std::to_string(r.uniformBytes) + ',' + std::to_string(r.baseInstanceLoads) + ',' +
           std::to_string(r.spirvWords) + ',' + std::to_string(r.cgBytes) + ',' + r.compile + ',' +
           Csv(r.compileError) + ',' + std::to_string(r.gxpBytes) + ',' + std::to_string(r.defaultUniformBytes) +
           ',' + (r.compile.empty() ? std::string() : std::string(ms)) + ',' + std::to_string(r.packedMerged) + '\n';
}

std::string SummaryText(const Summary& s, size_t rows) {
    std::string out;
    char line[512];
    unsigned ok = 0;
    for (int i = 0; i < 2; ++i) {
        std::snprintf(line, sizeof(line), "%-6s programs %u, permutations %u:", StageName(static_cast<Stage>(i)),
                      s.programs[i], s.permutations[i]);
        out += line;
        for (const auto& kv : s.byResult[i]) {
            std::snprintf(line, sizeof(line), " %s %u", kv.first.c_str(), kv.second);
            out += line;
        }
        std::snprintf(line, sizeof(line), " | max varyings %u, max texture units %u, max uniform bytes (est.) %u\n",
                      s.maxVaryings[i], s.maxTexUnits[i], static_cast<unsigned>(s.maxUniformBytes[i]));
        out += line;
        const auto it = s.byResult[i].find("ok");
        if (it != s.byResult[i].end()) ok += it->second;
    }
    std::snprintf(line, sizeof(line), "translated: %u / %u\n", ok, static_cast<unsigned>(rows));
    out += line;
    if (!s.failures.empty()) out += "failures, grouped:\n";
    for (const auto& kv : s.failures) {
        std::snprintf(line, sizeof(line), "  %5u x %s\n", kv.second, kv.first.c_str());
        out += line;
    }
    if (!s.warnings.empty()) out += "translator warnings, grouped:\n";
    for (const auto& kv : s.warnings) {
        std::snprintf(line, sizeof(line), "  %5u x %s\n", kv.second, kv.first.c_str());
        out += line;
    }
    return out;
}

}  // namespace VitaCensus
