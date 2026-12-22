// ============================================================================
// src/render/vulkan/vk_window_vita.cpp -- vk_window.h on the PS Vita, through VkVita
// ============================================================================
// NOT RETAIL. Replaces vk_window_sdl.cpp in a VitaSDK build (backend.cmake). VkVita
// (third_party/vkvita) is a static library that implements the vk* functions on sceGxm: there is
// no loader to open, its own vkGetInstanceProcAddr resolves every entry point, and the surface is
// the whole screen, 960x544, from vkvCreateDisplaySurface (VkVita's README, "Using VkVita"). Only
// VK_KHR_surface is asked for: vkvCreateDisplaySurface needs no other instance extension.
// ============================================================================

#include "vk_window.h"

#include "ext/registry.h"   // ext.half_shaders

#include <vkvita/vkvita.h>

#include <cstdio>

// VkVita's entry point: the C symbol, declared here because vk_api.h compiles the Vulkan headers
// with VK_NO_PROTOTYPES (the backend's own function pointers are VideoVulkan:: variables).
extern "C" VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance instance, const char* name);

namespace VideoVulkan {

bool WindowLoadVulkan(PFN_vkGetInstanceProcAddr* gipa, std::string* why) {
    (void)why;
    // VkVita's settings, before vkCreateInstance reads them: its log beside OpenBA's (the player sends one
    // folder), its setup and unsupported-feature lines on, and the compiled shaders kept in
    // ux0:data/OpenBA/gxp so the second boot does not compile them again (VkVita README, "Debug Flags",
    // "Compatibility Flags"). ux0:data/OpenBA/vkvita.txt, in VkVita's config-file form, overrides these
    // without a rebuild.
    VkvConfig config;
    vkvGetDefaultConfig(&config);
    // `profile`: one line every 300 frames (fps, GPU wait, CDRAM / RAM in use). Not `validation`: its
    // errors are not rate-limited, one file write per bad draw per frame.
    config.debugFlags = VKV_DEBUG_LOG_INFO | VKV_DEBUG_LOG_UNSUPPORTED | VKV_DEBUG_PROFILE;
    config.profileInterval = 300;
    config.compatFlags |= VKV_COMPAT_SHADER_CACHE;
    config.logPath = "ux0:data/OpenBA/vkvita.log";
    config.shaderDir = "ux0:data/OpenBA/gxp";
    // GXM keeps a frame's transformed geometry in this buffer, and draws the frame in several slower parts
    // when it fills. The default is 16 MB; a view of 428k vertices went from ~20 to 66-83 ms of vertex time
    // (docs/VITA_LIMITS.md, round4 run). It is video memory, of which that town left 22 MB: 24 MB here keeps
    // ~14 free. vkvita.txt can try more in main memory: parameter_buffer_kb=32768, parameter_buffer_lpddr=1.
    config.parameterBufferSize = 24u * 1024 * 1024;
    // ext.half_shaders: colours in 16 bits, texture coordinates in 32 (vkvita_patches/0014). From settings.cfg:
    // the video starts before Ext::InitFromSettings.
    config.halfFragments = Ext::ResolveFromSettings().ext.half_shaders ? 1u : 0u;
    std::fprintf(stderr, "[Vulkan] pixel shaders in %s precision\n", config.halfFragments != 0 ? "half" : "full");
    vkvSetConfig(&config);
    vkvLoadConfigFile("ux0:data/OpenBA/vkvita.txt");
    *gipa = &::vkGetInstanceProcAddr;
    return true;
}

bool WindowInstanceExtensions(std::vector<const char*>* extensions, std::string* why) {
    (void)why;
    extensions->push_back(VK_KHR_SURFACE_EXTENSION_NAME);
    return true;
}

bool WindowCreateSurface(SDL_Window* window, VkInstance instance, VkSurfaceKHR* surface, std::string* why) {
    (void)window;
    const VkResult rc = vkvCreateDisplaySurface(instance, surface);
    if (rc != VK_SUCCESS) {
        *surface = VK_NULL_HANDLE;
        *why = "vkvCreateDisplaySurface failed (VkResult " + std::to_string(static_cast<int>(rc)) + ")";
        return false;
    }
    return true;
}

bool WindowShowsCursor() {
    return false;
}

bool WindowOffersMultisample() {
    return false;
}

bool WindowGpuTimes(float* pixelMs, float* triangleMs) {
    static uint32_t s_seen = 0;   // the drawing thread's
    uint32_t sample = 0;
    vkvGetGpuTimes(triangleMs, pixelMs, &sample);
    if (sample == s_seen) return false;
    s_seen = sample;
    return true;
}

}  // namespace VideoVulkan
