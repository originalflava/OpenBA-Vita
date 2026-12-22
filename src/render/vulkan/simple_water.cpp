// ============================================================================
// src/render/vulkan/simple_water.cpp -- simple_water.h, SimpleWaterBackend::
// ============================================================================
// NOT RETAIL (ext.simple_water, docs/VITA_LIMITS.md).
// ============================================================================
#include "simple_water.h"

#include "shader_rewrites.h"   // Rewrites::EntryOf

#include "simple_water/simple_water_backend.h"
#include "simple_water/simple_water_rewrite.h"

#include <cstdio>
#include <string>
#include <vector>

namespace VideoVulkan {
namespace SimpleWaterCopies {

namespace {

// All of it is the drawing thread's (Shutdown: the device is idle).
bool g_on = false;       // the frame's water is the simple one
bool g_failed = false;   // a water program had no copy: the frame is copied from now on
std::vector<ShaderEntry*> g_copies;   // one registry reference each

ShaderEntry* Make(const ShaderEntry* ps) {
    std::vector<uint8_t> blob;
    if (!SimpleWater::Transform(ps->dxbc.data(), ps->dxbc.size(), &blob)) return nullptr;
    std::string why;
    ShaderEntry* const entry = Rewrites::EntryOf(blob, Shaders::Stage::Pixel, &why);
    if (entry != nullptr) {
        g_copies.push_back(entry);
    } else {
        g_failed = true;
    }
    std::fprintf(stderr, "[SimpleWater] water program copy: %s\n", entry != nullptr ? "made" : why.c_str());
    return entry;
}

}  // namespace

const ShaderEntry* Choose(const ShaderEntry* ps, StateBlock* state) {
    if (!g_on || ps == nullptr) return ps;
    if (!ps->simpleWaterAsked) {
        ps->simpleWaterAsked = true;
        ps->simpleWater = Make(ps);
    }
    if (ps->simpleWater == nullptr) return ps;
    // The depth in the picture's alpha stays: where a river meets a lake both are drawn by it.
    state->writeMask &= VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
    state->blendEnable = 1;
    state->srcBlend = VK_BLEND_FACTOR_DST_ALPHA;
    state->dstBlend = VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    state->blendOp = VK_BLEND_OP_ADD;
    return ps->simpleWater;
}

void Shutdown() {
    for (ShaderEntry* copy : g_copies) ReleaseShader(copy);
    g_copies.clear();
    g_on = false;
    g_failed = false;
}

}  // namespace SimpleWaterCopies
}  // namespace VideoVulkan

namespace SimpleWaterBackend {
BANISHED_RENDER_IMPL_BEGIN

bool BeginWater(bool on) {
    using namespace VideoVulkan::SimpleWaterCopies;
    g_on = on && !g_failed;
    return g_on;
}

BANISHED_RENDER_IMPL_END
}  // namespace SimpleWaterBackend
