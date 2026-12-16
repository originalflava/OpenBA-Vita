// ============================================================================
// tools/vita/shader_audit/shader_compile_vita.cpp -- the console half of the Vita shader census
// ============================================================================
// NOT RETAIL. docs/PORTING_VITA_TASKS.md V1-3 (gate G1): does Sony's runtime compiler accept every
// retail program once census.h's chain has made it Cg? The PC tool (shader_audit.cpp) proves the
// translation; this VPK (tools/vita/shader_audit/vita/CMakeLists.txt, title OPBA00002 "OpenBA Shader
// Test", so it does not replace OpenBA) runs the same chain on the console and hands each Cg program
// to libshacccg.suprx through vitaShaRK, with the options VkVita's vkv_shark_compile uses
// (SHARK_OPT_DEFAULT, no fast math / precision / int).
//
// It reads the player's own data, the same files OpenBA reads: ux0:data/OpenBA/WinData/*.pkg. It
// writes, and nothing else:
//   ux0:data/OpenBA/shader_census.csv   one row per permutation (census.h CsvHeader), compile columns filled
//   ux0:data/OpenBA/shader_census.log   progress every program, then the summary
// The screen stays black while it works; it exits to the LiveArea when done. No compiled program is
// kept: the VPK carries no shader, and the GXP made here is freed at once.
// ============================================================================
#include "census.h"

#include "shader_convert.h"

#include <psp2/gxm.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <vitashark.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// The heap the converter and the package reads use (newlib's malloc: one memblock taken at start),
// and a main stack deep enough for dxbc-spirv's passes. Both read by VitaSDK's start-up code.
extern "C" {
unsigned int _newlib_heap_size_user = 128u * 1024u * 1024u;
unsigned int sceUserMainThreadStackSize = 2u * 1024u * 1024u;
}

namespace {

const char* const kDataDir = "ux0:data/OpenBA";
const char* const kWinData = "ux0:data/OpenBA/WinData";

FILE* g_log = nullptr;
std::string g_sharkError;   // the first error vitaShaRK reported for the program being compiled

void Log(const char* fmt, ...) {
    if (g_log == nullptr) return;
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(g_log, fmt, ap);
    va_end(ap);
    std::fflush(g_log);
}

void OnSharkLog(const char* msg, shark_log_level level, int line) {
    if (level != SHARK_LOG_ERROR || !g_sharkError.empty()) return;
    char buf[512];
    std::snprintf(buf, sizeof(buf), "line %d: %s", line, msg != nullptr ? msg : "?");
    g_sharkError = buf;
    for (char& c : g_sharkError) {
        if (c == '\n' || c == '\r') c = ' ';
    }
}

uint64_t NowUs() {
    return static_cast<uint64_t>(sceKernelGetProcessTimeWide());
}

bool Exists(const char* path) {
    SceIoStat st;
    return sceIoGetstat(path, &st) >= 0;
}

std::vector<std::string> Packages() {
    std::vector<std::string> names;
    const SceUID dir = sceIoDopen(kWinData);
    if (dir < 0) return names;
    SceIoDirent entry;
    while (sceIoDread(dir, &entry) > 0) {
        const std::string name = entry.d_name;
        if (SCE_S_ISREG(entry.d_stat.st_mode) && name.size() > 4 && name.compare(name.size() - 4, 4, ".pkg") == 0) {
            names.push_back(name);
        }
    }
    sceIoDclose(dir);
    std::sort(names.begin(), names.end());
    return names;
}

int Run() {
    const char* module = nullptr;
    if (Exists("ur0:data/libshacccg.suprx")) {
        module = "ur0:data/libshacccg.suprx";
    } else if (Exists("ur0:data/external/libshacccg.suprx")) {
        module = "ur0:data/external/libshacccg.suprx";
    }
    Log("OpenBA shader test (V1): dxbc-spirv %s, mapping v%u, VkVita translator, vitaShaRK\n",
        VideoVulkan::Shaders::CompilerCommit(), VideoVulkan::Shaders::kMappingVersion);
    if (module == nullptr) {
        Log("FAIL: libshacccg.suprx is in neither ur0:data/ nor ur0:data/external/\n");
        return 1;
    }
    const int init = shark_init(module);
    if (init < 0) {
        Log("FAIL: shark_init(%s) = 0x%08X\n", module, static_cast<unsigned>(init));
        return 1;
    }
    shark_install_log_cb(OnSharkLog);
    shark_set_warnings_level(SHARK_WARN_SILENT);
    Log("compiler: %s\n", module);

    const std::vector<std::string> packages = Packages();
    if (packages.empty()) {
        Log("FAIL: no *.pkg in %s\n", kWinData);
        shark_end();
        return 1;
    }

    unsigned compiled = 0;
    unsigned failed = 0;
    double compileMsTotal = 0.0;
    std::string lastEntry;
    VitaCensus::Hooks hooks;
    hooks.translated = [&](VitaCensus::Row& row, const VitaCensus::Translation& t) {
        const bool vertex = t.vertex;
        const char* cg = t.result->cg;
        g_sharkError.clear();
        uint32_t size = static_cast<uint32_t>(std::strlen(cg));
        const uint64_t t0 = NowUs();
        SceGxmProgram* program = shark_compile_shader_extended(
            cg, &size, vertex ? SHARK_VERTEX_SHADER : SHARK_FRAGMENT_SHADER, SHARK_OPT_DEFAULT, 0, 0, 0);
        row.compileMs = (NowUs() - t0) / 1000.0;
        compileMsTotal += row.compileMs;
        if (program != nullptr && sceGxmProgramCheck(program) == 0) {
            row.compile = "ok";
            row.gxpBytes = size;
            row.defaultUniformBytes = sceGxmProgramGetDefaultUniformBufferSize(program);
            compiled++;
        } else {
            row.compile = "fail";
            row.compileError = g_sharkError.empty() ? (program != nullptr ? "sceGxmProgramCheck refused the GXP"
                                                                          : "compile failed without a message")
                                                    : g_sharkError;
            failed++;
        }
        shark_clear_output();
    };
    hooks.done = [&](const VitaCensus::Row& row) {
        if (row.entry == lastEntry) return;
        lastEntry = row.entry;
        Log("[%u ok, %u failed] %s %s\n", compiled, failed, row.package.c_str(), row.entry.c_str());
    };

    std::vector<VitaCensus::Row> rows;
    const uint64_t start = NowUs();
    for (const std::string& name : packages) {
        const std::string path = std::string(kWinData) + "/" + name;
        FILE* f = std::fopen(path.c_str(), "rb");
        if (f == nullptr) {
            Log("FAIL package %s: cannot open\n", name.c_str());
            continue;
        }
        const PkgScan::RangeReader read = [f](uint64_t offset, uint32_t size, std::vector<uint8_t>* out) {
            out->resize(size);
            if (std::fseek(f, static_cast<long>(offset), SEEK_SET) != 0) return false;
            return std::fread(out->data(), 1, size, f) == size;
        };
        std::string why;
        if (!VitaCensus::CensusPackage(name, read, hooks, &rows, &why)) {
            Log("FAIL package %s: %s\n", name.c_str(), why.c_str());
        }
        std::fclose(f);
    }
    shark_end();

    const std::string csvPath = std::string(kDataDir) + "/shader_census.csv";
    FILE* csv = std::fopen(csvPath.c_str(), "wb");
    if (csv != nullptr) {
        std::fputs(VitaCensus::CsvHeader().c_str(), csv);
        for (const VitaCensus::Row& r : rows)
            std::fputs(VitaCensus::CsvRow(r).c_str(), csv);
        std::fclose(csv);
    }

    Log("\n=== SUMMARY ===\n%s", VitaCensus::SummaryText(VitaCensus::CurrentSummary(), rows.size()).c_str());
    Log("compiled by libshacccg: %u ok, %u failed, of %u permutations; compile time %.1f s total, %.1f ms mean; "
        "run %.1f s\n",
        compiled, failed, static_cast<unsigned>(rows.size()), compileMsTotal / 1000.0,
        compiled + failed != 0 ? compileMsTotal / (compiled + failed) : 0.0, (NowUs() - start) / 1e6);
    Log("=== END ===\n");
    return failed == 0 && compiled == rows.size() ? 0 : 1;
}

}  // namespace

int main() {
    sceIoMkdir(kDataDir, 0777);
    g_log = std::fopen((std::string(kDataDir) + "/shader_census.log").c_str(), "w");
    const int rc = Run();
    if (g_log != nullptr) std::fclose(g_log);
    sceKernelExitProcess(rc);
    return rc;
}
