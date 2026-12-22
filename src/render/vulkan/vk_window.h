#pragma once
// ============================================================================
// src/render/vulkan/vk_window.h -- where the Vulkan implementation and the window's surface come from
// ============================================================================
// NOT RETAIL. Two whole-file twins, picked by backend.cmake:
//   vk_window_sdl.cpp   every host but the PS Vita: SDL opens the Vulkan loader, lists the instance
//                       extensions its window needs and makes the surface (SDL_Vulkan_*).
//   vk_window_vita.cpp  the PS Vita: VkVita is linked in (no loader), its vkGetInstanceProcAddr is
//                       the entry point, and the surface is vkvCreateDisplaySurface (960x544).
//                       SDL 3.4 has no Vulkan on the Vita (docs/PORTING_VITA_TASKS.md V4-2).
// ============================================================================

#include "vk_api.h"

#include <string>
#include <vector>

struct SDL_Window;

namespace VideoVulkan {

// Opens the Vulkan implementation; *gipa is its vkGetInstanceProcAddr.
bool WindowLoadVulkan(PFN_vkGetInstanceProcAddr* gipa, std::string* why);

// Appends the instance extensions a surface on the window needs.
bool WindowInstanceExtensions(std::vector<const char*>* extensions, std::string* why);

// A surface on the window. False with *why when there is none yet (a window coming back from the
// background has no native window for a moment).
bool WindowCreateSurface(SDL_Window* window, VkInstance instance, VkSurfaceKHR* surface, std::string* why);

// Whether the platform draws a mouse cursor over the window. False on the PS Vita, where the game draws its own.
bool WindowShowsCursor();

// Whether Options > Video lists the multisample modes the device has. False on the PS Vita: 4x, with full-size
// shadows, ran the town at 6 fps, and it turns ext.scene_scale off (docs/VITA_LIMITS.md, round2 run).
bool WindowOffersMultisample();

// The samples a pixel of ext.scene_scale's image, which the 3D view is drawn into and the interface is not. More
// than one only where such an image holds the resolved pixels and can be read as it is: VkVita's do (vkv_image.c),
// ext.scene_msaa. 1 elsewhere. The same for the whole run.
uint32_t WindowSceneSamples();

// The GPU's newest measured time a frame, for pixels, for the pixels of the town's view alone and for triangles,
// once per measurement (false in between). The PS Vita's only (vkvita_patches/0015, 0023): false elsewhere.
bool WindowGpuTimes(float* pixelMs, float* viewPixelMs, float* triangleMs);

}  // namespace VideoVulkan
