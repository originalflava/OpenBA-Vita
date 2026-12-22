// ============================================================================
// src/render/vulkan/light_terrain.cpp -- light_terrain.h, LightTerrainBackend::
// ============================================================================
// NOT RETAIL (ext.light_terrain, docs/VITA_LIMITS.md).
// ============================================================================
#include "light_terrain.h"

#include "shader_rewrites.h"   // Rewrites::EntryOf

#include "light_terrain/light_terrain_backend.h"
#include "light_terrain/light_terrain_rewrite.h"

#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace VideoVulkan {
namespace LightTerrainCopies {

namespace {

struct Copies {
    bool                ground = false;                       // the program matched
    bool                tried[LightTerrain::kVariants] = {};
    ShaderEntry*        made[LightTerrain::kVariants] = {};   // one registry reference each
    LightTerrain::Match match;
};

std::mutex g_mutex;
std::unordered_map<uint64_t, Copies> g_copies;   // by the program's registry hash
thread_local unsigned t_variant = 0;

ShaderEntry* Make(const LightTerrain::Match& match, unsigned variant) {
    std::vector<uint8_t> blob;
    std::string why = "its self-check failed";
    ShaderEntry* entry = nullptr;
    if (LightTerrain::Transform(match, variant, &blob)) {
        entry = Rewrites::EntryOf(blob, Shaders::Stage::Pixel, &why);
    }
    std::fprintf(stderr, "[LightTerrain] ground program copy %u%s%s%s: %s\n", variant,
                 (variant & LightTerrain::kNoSnow) != 0 ? " no snow" : "",
                 (variant & LightTerrain::kNoCliff) != 0 ? " no cliff" : "",
                 (variant & LightTerrain::kFarCliff) != 0 ? " far cliff" : "",
                 entry != nullptr ? "made" : why.c_str());
    return entry;
}

}  // namespace

const ShaderEntry* Choose(const ShaderEntry* ps) {
    const unsigned variant = t_variant;
    if (variant == 0 || variant >= LightTerrain::kVariants || ps == nullptr) return ps;
    const std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_copies.find(ps->hash);
    if (it == g_copies.end()) {
        it = g_copies.emplace(ps->hash, Copies()).first;
        LightTerrain::Analyse(ps->dxbc.data(), ps->dxbc.size(), &it->second.match);
        it->second.ground = it->second.match.matched;
    }
    Copies& c = it->second;
    if (!c.ground) return ps;
    if (!c.tried[variant]) {
        c.tried[variant] = true;
        c.made[variant]  = Make(c.match, variant);
    }
    return c.made[variant] != nullptr ? c.made[variant] : ps;
}

void Shutdown() {
    const std::lock_guard<std::mutex> lock(g_mutex);
    for (auto& entry : g_copies) {
        for (ShaderEntry* copy : entry.second.made) ReleaseShader(copy);
    }
    g_copies.clear();
}

}  // namespace LightTerrainCopies
}  // namespace VideoVulkan

namespace LightTerrainBackend {
BANISHED_RENDER_IMPL_BEGIN

void SetVariant(unsigned variant) {
    VideoVulkan::LightTerrainCopies::t_variant = variant;
}

BANISHED_RENDER_IMPL_END
}  // namespace LightTerrainBackend
