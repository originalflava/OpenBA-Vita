// ============================================================================
// src/render/vulkan/vk_window_sdl.cpp -- vk_window.h through SDL (every host but the PS Vita)
// ============================================================================
// NOT RETAIL. SDL opens the Vulkan loader (the window is SDL_WINDOW_VULKAN), hands out its
// vkGetInstanceProcAddr, names the instance extensions its window needs and makes the surface.
// ============================================================================

#include "vk_window.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

namespace VideoVulkan {

bool WindowLoadVulkan(PFN_vkGetInstanceProcAddr* gipa, std::string* why) {
    if (!SDL_Vulkan_LoadLibrary(nullptr)) {
        *why = std::string("SDL could not load the Vulkan loader: ") + SDL_GetError();
        return false;
    }
    *gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
    return true;
}

bool WindowInstanceExtensions(std::vector<const char*>* extensions, std::string* why) {
    Uint32 count = 0;
    const char* const* names = SDL_Vulkan_GetInstanceExtensions(&count);
    if (!names) {
        *why = std::string("SDL_Vulkan_GetInstanceExtensions: ") + SDL_GetError();
        return false;
    }
    extensions->insert(extensions->end(), names, names + count);
    return true;
}

bool WindowCreateSurface(SDL_Window* window, VkInstance instance, VkSurfaceKHR* surface, std::string* why) {
    if (!SDL_Vulkan_CreateSurface(window, instance, nullptr, surface)) {
        *surface = VK_NULL_HANDLE;
        *why = std::string("SDL_Vulkan_CreateSurface: ") + SDL_GetError();
        return false;
    }
    return true;
}

bool WindowShowsCursor() {
    return true;
}

bool WindowOffersMultisample() {
    return true;
}

uint32_t WindowSceneSamples() {
    return 1;
}

bool WindowGpuTimes(float* pixelMs, float* viewPixelMs, float* triangleMs) {
    (void)pixelMs;
    (void)viewPixelMs;
    (void)triangleMs;
    return false;
}

}  // namespace VideoVulkan
