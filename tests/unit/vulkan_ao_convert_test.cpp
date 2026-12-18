// ============================================================================
// tests/unit/vulkan_ao_convert_test.cpp -- ext.ambient_occlusion's programs through the Vulkan
// converter (src/render/vulkan/shader_convert.{h,cpp}, P4)
// ============================================================================
// BUILT ONLY WITH THE VULKAN BACKEND (BANISHED_RENDER_BACKEND=vulkan): CMakeLists.txt filters
// tests/unit/vulkan_*_test.cpp out of every other configuration. Runs on any host (no device).
//
// The bytes are OUR OWN: ASSAO's HLSL compiled by tools/ao_shaders.py into
// src/render/common/ao/shaders/*.h (the arrays the DX11 backend creates its shaders from). The Vulkan
// backend converts the same arrays at load (src/render/vulkan/ao/assao_pass.cpp); this test checks the
// conversion and the one binding the AO programs add to the layout: PSPrepareDepthsAndNormals writes
// its normals through the typed UAV u4, which maps to BindingOfUav(4) of the pixel set.
// ============================================================================

#include "unit.h"

#include "render/vulkan/shader_convert.h"

#include "ao/shaders/PSApply.h"
#include "ao/shaders/PSGenerateQ2.h"
#include "ao/shaders/PSPrepareDepthsAndNormals.h"
#include "ao/shaders/PSResolveDepthMS.h"
#include "ao/shaders/VSFullscreen.h"

#include <map>
#include <string>
#include <vector>

using namespace VideoVulkan::Shaders;

namespace {

bool Convert(const uint8_t* blob, size_t size, Stage stage, ShaderReflection* refl) {
    std::vector<uint32_t> spirv;
    std::string why;
    const bool ok = ConvertDxbc(blob, size, stage, &spirv, refl, &why);
    if (!ok) std::fprintf(stderr, "    convert failed: %s\n", why.c_str());
    return ok && !spirv.empty() && spirv[0] == 0x07230203u;   // the SPIR-V magic
}

// The lengths of the module's OpTypeArray types (each OpTypeArray's length is an OpConstant id).
std::vector<uint32_t> ArrayLengths(const std::vector<uint32_t>& spirv) {
    constexpr uint32_t kOpConstant = 43;
    constexpr uint32_t kOpTypeArray = 28;
    std::map<uint32_t, uint32_t> constants;
    std::vector<uint32_t> lengthIds;
    for (size_t at = 5; at < spirv.size();) {
        const uint32_t words = spirv[at] >> 16;
        const uint32_t op = spirv[at] & 0xFFFFu;
        if (words == 0) break;
        if (op == kOpConstant && words == 4) constants[spirv[at + 2]] = spirv[at + 3];
        if (op == kOpTypeArray && words == 4) lengthIds.push_back(spirv[at + 3]);
        at += words;
    }
    std::vector<uint32_t> lengths;
    for (uint32_t id : lengthIds) {
        lengths.push_back(constants.count(id) ? constants[id] : 0u);
    }
    return lengths;
}

bool HasLength(const std::vector<uint32_t>& lengths, uint32_t n) {
    for (uint32_t l : lengths) {
        if (l == n) return true;
    }
    return false;
}

std::vector<uint32_t> ConvertedArrayLengths(uint32_t floor) {
    std::vector<uint32_t> spirv;
    ShaderReflection refl;
    std::string why;
    ConvertOptions options;
    options.dynamicCbvFloor = floor;
    if (!ConvertDxbc(g_ao_PSGenerateQ2, sizeof(g_ao_PSGenerateQ2), Stage::Pixel, &spirv, &refl, &why, options)) {
        std::fprintf(stderr, "    convert failed: %s\n", why.c_str());
        return {};
    }
    return ArrayLengths(spirv);
}

}  // namespace

// ConvertOptions::dynamicCbvFloor (the Vulkan 1.0 path): PSGenerateQ2 declares
// `dcl_constantbuffer CB0[15], dynamicIndexed`, which dxbc-spirv widens to 4096 vec4; with a floor the
// buffer keeps its 15, or the floor when that is larger.
UNIT_TEST(vulkan_dynamic_cbv_floor) {
    const std::vector<uint32_t> plain = ConvertedArrayLengths(0);
    CHECK(HasLength(plain, 4096));
    const std::vector<uint32_t> declared = ConvertedArrayLengths(1);
    CHECK(!declared.empty());
    CHECK(!HasLength(declared, 4096));
    CHECK(HasLength(declared, 15));
    const std::vector<uint32_t> floored = ConvertedArrayLengths(208);
    CHECK(!HasLength(floored, 4096));
    CHECK(HasLength(floored, 208));
}

UNIT_TEST(vulkan_ao_uav_binding_formula) {
    CHECK_EQ(BindingOfUav(0), kBindingsPerSet);
    CHECK_EQ(BindingOfUav(4), kBindingsPerSet + 4);
}

UNIT_TEST(vulkan_ao_normals_uav) {
    ShaderReflection refl;
    CHECK(Convert(g_ao_PSPrepareDepthsAndNormals, sizeof(g_ao_PSPrepareDepthsAndNormals), Stage::Pixel, &refl));
    CHECK_EQ(refl.uavMask, 1u << 4);
    CHECK((refl.textureMask & 1u) != 0);
}

UNIT_TEST(vulkan_ao_programs_convert) {
    ShaderReflection refl;
    CHECK(Convert(g_ao_VSFullscreen, sizeof(g_ao_VSFullscreen), Stage::Vertex, &refl));
    CHECK_EQ(refl.uavMask, 0u);
    CHECK(Convert(g_ao_PSResolveDepthMS, sizeof(g_ao_PSResolveDepthMS), Stage::Pixel, &refl));
    CHECK(Convert(g_ao_PSGenerateQ2, sizeof(g_ao_PSGenerateQ2), Stage::Pixel, &refl));
    CHECK_EQ(refl.uavMask, 0u);
    CHECK(Convert(g_ao_PSApply, sizeof(g_ao_PSApply), Stage::Pixel, &refl));
    // A program fed to the wrong stage is refused, not converted.
    CHECK(!Convert(g_ao_PSApply, sizeof(g_ao_PSApply), Stage::Vertex, &refl));
}

// P8 round 2 (src/render/vulkan/spirv_legalize.h): the Adreno 830 driver refused VSFullscreen's
// OpBitFieldInsert (vkCreateGraphicsPipelines VK_ERROR_UNKNOWN, "Shader compilation failed", so no AO
// on the S25). The converted VSFullscreen holds no OpBitFieldInsert: the shifts and masks instead.
UNIT_TEST(vulkan_ao_bitfield_insert_lowered) {
    std::vector<uint32_t> vs;
    ShaderReflection refl;
    std::string why;
    CHECK(ConvertDxbc(g_ao_VSFullscreen, sizeof(g_ao_VSFullscreen), Stage::Vertex, &vs, &refl, &why));
    std::map<uint32_t, size_t> ops;
    for (size_t at = 5; at < vs.size();) {
        const uint32_t words = vs[at] >> 16;
        if (words == 0) break;
        ++ops[vs[at] & 0xFFFF];
        at += words;
    }
    CHECK_EQ(ops[201], (size_t)0);    // OpBitFieldInsert
    CHECK(ops[196] >= 1);             // OpShiftLeftLogical
    CHECK(ops[197] >= 1);             // OpBitwiseOr
    CHECK(CheckSpirvStructure(vs, &why));
}
