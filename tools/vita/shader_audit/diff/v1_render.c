/* tools/vita/shader_audit/diff/v1_render.c -- V1-2b's lavapipe renderer (diff/README.md)
 *
 * NOT RETAIL. Runs one pipeline from a spec file and writes the result as raw floats:
 *   v1_render <spec> <out.raw>
 * Spec lines (v1_diff.py writes them):
 *   vert <spv>                           vertex module
 *   frag <spv>                           fragment module (draw mode)
 *   vbuf <file> <stride>                 vertex buffer, binding 0, per vertex
 *   attr <location> <VkFormat> <offset>  one vertex attribute
 *   vcount <n>                           vertices drawn, one instance, firstInstance 0
 *   xfb <stride>                         transform-feedback mode: points, rasterizer discard; the output
 *                                        is the captured buffer (n * stride bytes) instead of an image
 *   ubo <set> <binding> <file>           uniform buffer
 *   pc <file>                            push constants (128 bytes at most)
 *   tex <set> <binding> <pattern> <2d|cube> <linear|nearest|compare>   combined image sampler, 8x8 RGBA8;
 *                                        compare: nearest with depth compare LESS_OR_EQUAL
 * Draw mode renders a triangle list into a 32 x 32 RGBA32F target cleared to (0.25, 0.5, 0.75, 1) and
 * writes its pixels. Every set 0..3 has a layout, empty where the spec names nothing.
 *
 * The device enables what the desktop modules declare (dxbc-spirv emits VulkanMemoryModel and
 * PhysicalStorageBufferAddresses) and VK_EXT_transform_feedback. */
#include <vulkan/vulkan.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 32
#define H 32
#define SETS 4
#define MAX_RES 64
#define MAX_ATTR 16

#define CHECK(x)                                                         \
    do {                                                                 \
        VkResult r_ = (x);                                               \
        if (r_ != VK_SUCCESS) {                                          \
            fprintf(stderr, "%s failed: %d\n", #x, (int)r_);            \
            exit(1);                                                     \
        }                                                                \
    } while (0)

static VkDevice g_dev;
static VkPhysicalDevice g_pd;
static VkQueue g_queue;
static VkCommandPool g_pool;

static void* ReadFile(const char* path, size_t* size) {
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        perror(path);
        exit(1);
    }
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    void* data = calloc(1, *size + 4);
    if (fread(data, 1, *size, f) != *size) exit(1);
    fclose(f);
    return data;
}

static uint32_t MemoryType(uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(g_pd, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++) {
        if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
    }
    fprintf(stderr, "no memory type\n");
    exit(1);
}

static VkBuffer MakeBuffer(VkDeviceSize size, VkBufferUsageFlags usage, const void* data, VkDeviceMemory* mem) {
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size < 16 ? 16 : size;
    bi.usage = usage;
    VkBuffer buffer;
    CHECK(vkCreateBuffer(g_dev, &bi, NULL, &buffer));
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(g_dev, buffer, &mr);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex =
        MemoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    CHECK(vkAllocateMemory(g_dev, &ai, NULL, mem));
    CHECK(vkBindBufferMemory(g_dev, buffer, *mem, 0));
    void* p;
    CHECK(vkMapMemory(g_dev, *mem, 0, mr.size, 0, &p));
    memset(p, 0, mr.size);
    if (data != NULL) memcpy(p, data, size);
    vkUnmapMemory(g_dev, *mem);
    return buffer;
}

static VkCommandBuffer Begin(void) {
    VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = g_pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VkCommandBuffer cb;
    CHECK(vkAllocateCommandBuffers(g_dev, &ai, &cb));
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    CHECK(vkBeginCommandBuffer(cb, &bi));
    return cb;
}

static void Submit(VkCommandBuffer cb) {
    CHECK(vkEndCommandBuffer(cb));
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cb;
    CHECK(vkQueueSubmit(g_queue, 1, &si, VK_NULL_HANDLE));
    CHECK(vkQueueWaitIdle(g_queue));
}

static void Barrier(VkCommandBuffer cb, VkImage image, uint32_t layers, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.layerCount = layers;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0,
                         NULL, 1, &b);
}

static VkImage MakeImage(VkFormat format, uint32_t w, uint32_t h, uint32_t layers, VkImageUsageFlags usage,
                         VkImageView* view) {
    VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.flags = layers == 6 ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format;
    ii.extent.width = w;
    ii.extent.height = h;
    ii.extent.depth = 1;
    ii.mipLevels = 1;
    ii.arrayLayers = layers;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = usage;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImage image;
    CHECK(vkCreateImage(g_dev, &ii, NULL, &image));
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(g_dev, image, &mr);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = MemoryType(mr.memoryTypeBits, 0);
    VkDeviceMemory mem;
    CHECK(vkAllocateMemory(g_dev, &ai, NULL, &mem));
    CHECK(vkBindImageMemory(g_dev, image, mem, 0));
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = image;
    vi.viewType = layers == 6 ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vi.subresourceRange.levelCount = 1;
    vi.subresourceRange.layerCount = layers;
    CHECK(vkCreateImageView(g_dev, &vi, NULL, view));
    return image;
}

/* An 8x8 RGBA8 pattern per (pattern, layer): smooth ramps plus a checker, alpha off 1. */
static void Pattern(int pattern, int layer, uint8_t* px) {
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++) {
            uint8_t* o = px + (y * 8 + x) * 4;
            const int p = pattern * 7 + layer * 3;
            const int checker = ((x + y + p) & 1) * 255;
            o[0] = (uint8_t)((x * 32 + p * 40) & 255);
            o[1] = (uint8_t)((y * 32 + p * 70) & 255);
            o[2] = (uint8_t)((p & 1) ? checker : 255 - checker);
            o[3] = (uint8_t)(96 + ((x * 16 + y * 8 + p * 16) & 127));
        }
    }
}

static VkImageView Texture(int pattern, uint32_t layers) {
    VkImageView view;
    VkImage image = MakeImage(VK_FORMAT_R8G8B8A8_UNORM, 8, 8, layers,
                              VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, &view);
    uint8_t px[6 * 256];
    for (uint32_t l = 0; l < layers; l++)
        Pattern(pattern, (int)l, px + l * 256);
    VkDeviceMemory mem;
    VkBuffer staging = MakeBuffer(layers * 256, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, px, &mem);
    VkCommandBuffer cb = Begin();
    Barrier(cb, image, layers, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy copy = {0};
    copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.imageSubresource.layerCount = layers;
    copy.imageExtent.width = 8;
    copy.imageExtent.height = 8;
    copy.imageExtent.depth = 1;
    vkCmdCopyBufferToImage(cb, staging, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    Barrier(cb, image, layers, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    Submit(cb);
    return view;
}

static VkShaderModule Shader(const char* path) {
    size_t size;
    void* code = ReadFile(path, &size);
    VkShaderModuleCreateInfo ci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = size;
    ci.pCode = code;
    VkShaderModule module;
    CHECK(vkCreateShaderModule(g_dev, &ci, NULL, &module));
    return module;
}

typedef struct Res {
    int isUbo;
    int set, binding, pattern, cube, nearest;
    char file[512];
} Res;

int main(int argc, char** argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: v1_render <spec> <out.raw>\n");
        return 2;
    }
    char vertPath[512] = "", fragPath[512] = "", vbufPath[512] = "", pcPath[512] = "";
    unsigned vstride = 0, vcount = 0, xfbStride = 0;
    VkVertexInputAttributeDescription attrs[MAX_ATTR];
    uint32_t attrCount = 0;
    Res res[MAX_RES];
    int resCount = 0;

    FILE* spec = fopen(argv[1], "r");
    if (spec == NULL) {
        perror(argv[1]);
        return 1;
    }
    char line[1024];
    while (fgets(line, sizeof(line), spec) != NULL) {
        Res r = {0};
        char kind[16] = "", filter[16] = "";
        unsigned a, b, c;
        if (sscanf(line, "vert %511s", vertPath) == 1) continue;
        if (sscanf(line, "frag %511s", fragPath) == 1) continue;
        if (sscanf(line, "vbuf %511s %u", vbufPath, &vstride) == 2) continue;
        if (sscanf(line, "vcount %u", &vcount) == 1) continue;
        if (sscanf(line, "xfb %u", &xfbStride) == 1) continue;
        if (sscanf(line, "pc %511s", pcPath) == 1) continue;
        if (sscanf(line, "attr %u %u %u", &a, &b, &c) == 3 && attrCount < MAX_ATTR) {
            VkVertexInputAttributeDescription d = {a, 0, (VkFormat)b, c};
            attrs[attrCount++] = d;
            continue;
        }
        if (sscanf(line, "ubo %d %d %511s", &r.set, &r.binding, r.file) == 3) {
            r.isUbo = 1;
        } else if (sscanf(line, "tex %d %d %d %15s %15s", &r.set, &r.binding, &r.pattern, kind, filter) == 5) {
            r.cube = strcmp(kind, "cube") == 0;
            r.nearest = strcmp(filter, "compare") == 0 ? 2 : strcmp(filter, "nearest") == 0;
        } else {
            continue;
        }
        if (resCount < MAX_RES && r.set >= 0 && r.set < SETS) res[resCount++] = r;
    }
    fclose(spec);
    if (vertPath[0] == 0 || vcount == 0 || (xfbStride == 0 && fragPath[0] == 0)) {
        fprintf(stderr, "spec needs vert, vcount and frag or xfb\n");
        return 2;
    }

    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "v1_render";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    VkInstance instance;
    CHECK(vkCreateInstance(&ici, NULL, &instance));
    uint32_t n = 1;
    vkEnumeratePhysicalDevices(instance, &n, &g_pd);

    VkPhysicalDeviceTransformFeedbackFeaturesEXT xfbFeatures = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TRANSFORM_FEEDBACK_FEATURES_EXT};
    xfbFeatures.transformFeedback = VK_TRUE;
    VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    f12.pNext = &xfbFeatures;
    f12.vulkanMemoryModel = VK_TRUE;
    f12.vulkanMemoryModelDeviceScope = VK_TRUE;
    f12.bufferDeviceAddress = VK_TRUE;
    f12.shaderInt8 = VK_TRUE;
    f12.storageBuffer8BitAccess = VK_TRUE;
    f12.uniformAndStorageBuffer8BitAccess = VK_TRUE;
    VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f13.pNext = &f12;
    f13.shaderDemoteToHelperInvocation = VK_TRUE;
    VkPhysicalDeviceFeatures2 features = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
    features.pNext = &f13;
    features.features.shaderInt16 = VK_TRUE;
    features.features.shaderInt64 = VK_TRUE;
    features.features.shaderFloat64 = VK_TRUE;
    features.features.fragmentStoresAndAtomics = VK_TRUE;
    features.features.vertexPipelineStoresAndAtomics = VK_TRUE;

    float priority = 1.0f;
    VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueCount = 1;
    qi.pQueuePriorities = &priority;
    const char* extensions[] = {VK_EXT_TRANSFORM_FEEDBACK_EXTENSION_NAME};
    VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.pNext = &features;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qi;
    dci.enabledExtensionCount = 1;
    dci.ppEnabledExtensionNames = extensions;
    CHECK(vkCreateDevice(g_pd, &dci, NULL, &g_dev));
    vkGetDeviceQueue(g_dev, 0, 0, &g_queue);
    VkCommandPoolCreateInfo pci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    CHECK(vkCreateCommandPool(g_dev, &pci, NULL, &g_pool));

    VkSamplerCreateInfo sci = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = VK_FILTER_LINEAR;
    sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    VkSampler linear, nearest, compare;
    CHECK(vkCreateSampler(g_dev, &sci, NULL, &linear));
    sci.magFilter = VK_FILTER_NEAREST;
    sci.minFilter = VK_FILTER_NEAREST;
    CHECK(vkCreateSampler(g_dev, &sci, NULL, &nearest));
    sci.compareEnable = VK_TRUE;
    sci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    CHECK(vkCreateSampler(g_dev, &sci, NULL, &compare));

    VkDescriptorSetLayout dsl[SETS];
    for (int s = 0; s < SETS; s++) {
        VkDescriptorSetLayoutBinding b[MAX_RES];
        uint32_t count = 0;
        for (int i = 0; i < resCount; i++) {
            if (res[i].set != s) continue;
            VkDescriptorSetLayoutBinding one = {0};
            one.binding = (uint32_t)res[i].binding;
            one.descriptorType =
                res[i].isUbo ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            one.descriptorCount = 1;
            one.stageFlags = VK_SHADER_STAGE_ALL_GRAPHICS;
            b[count++] = one;
        }
        VkDescriptorSetLayoutCreateInfo li = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        li.bindingCount = count;
        li.pBindings = b;
        CHECK(vkCreateDescriptorSetLayout(g_dev, &li, NULL, &dsl[s]));
    }
    VkPushConstantRange pcr = {VK_SHADER_STAGE_ALL_GRAPHICS, 0, 128};
    VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pli.setLayoutCount = SETS;
    pli.pSetLayouts = dsl;
    pli.pushConstantRangeCount = 1;
    pli.pPushConstantRanges = &pcr;
    VkPipelineLayout layout;
    CHECK(vkCreatePipelineLayout(g_dev, &pli, NULL, &layout));

    VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, MAX_RES},
                                     {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MAX_RES}};
    VkDescriptorPoolCreateInfo dpi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets = SETS;
    dpi.poolSizeCount = 2;
    dpi.pPoolSizes = sizes;
    VkDescriptorPool dp;
    CHECK(vkCreateDescriptorPool(g_dev, &dpi, NULL, &dp));
    VkDescriptorSetAllocateInfo dai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dai.descriptorPool = dp;
    dai.descriptorSetCount = SETS;
    dai.pSetLayouts = dsl;
    VkDescriptorSet sets[SETS];
    CHECK(vkAllocateDescriptorSets(g_dev, &dai, sets));
    for (int i = 0; i < resCount; i++) {
        VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = sets[res[i].set];
        w.dstBinding = (uint32_t)res[i].binding;
        w.descriptorCount = 1;
        VkDescriptorBufferInfo bi;
        VkDescriptorImageInfo ii;
        if (res[i].isUbo) {
            size_t size;
            void* data = ReadFile(res[i].file, &size);
            VkDeviceMemory mem;
            bi.buffer = MakeBuffer(size, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, data, &mem);
            bi.offset = 0;
            bi.range = VK_WHOLE_SIZE;
            w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            w.pBufferInfo = &bi;
        } else {
            ii.sampler = res[i].nearest == 2 ? compare : res[i].nearest ? nearest : linear;
            ii.imageView = Texture(res[i].pattern, res[i].cube ? 6 : 1);
            ii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w.pImageInfo = &ii;
        }
        vkUpdateDescriptorSets(g_dev, 1, &w, 0, NULL);
    }

    const int xfb = xfbStride != 0;
    VkImageView targetView = VK_NULL_HANDLE;
    VkImage target = VK_NULL_HANDLE;
    VkAttachmentDescription ad = {0};
    ad.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    ad.samples = VK_SAMPLE_COUNT_1_BIT;
    ad.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    ad.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    ad.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    ad.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    ad.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ad.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    VkAttachmentReference ar = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sd = {0};
    sd.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sd.colorAttachmentCount = xfb ? 0 : 1;
    sd.pColorAttachments = xfb ? NULL : &ar;
    VkRenderPassCreateInfo rpi = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rpi.attachmentCount = xfb ? 0 : 1;
    rpi.pAttachments = &ad;
    rpi.subpassCount = 1;
    rpi.pSubpasses = &sd;
    VkRenderPass rp;
    CHECK(vkCreateRenderPass(g_dev, &rpi, NULL, &rp));
    if (!xfb) {
        target = MakeImage(VK_FORMAT_R32G32B32A32_SFLOAT, W, H, 1,
                           VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, &targetView);
    }
    VkFramebufferCreateInfo fbi = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fbi.renderPass = rp;
    fbi.attachmentCount = xfb ? 0 : 1;
    fbi.pAttachments = &targetView;
    fbi.width = W;
    fbi.height = H;
    fbi.layers = 1;
    VkFramebuffer fb;
    CHECK(vkCreateFramebuffer(g_dev, &fbi, NULL, &fb));

    VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
                                                 {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = Shader(vertPath);
    stages[0].pName = "main";
    uint32_t stageCount = 1;
    if (!xfb) {
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = Shader(fragPath);
        stages[1].pName = "main";
        stageCount = 2;
    }
    VkVertexInputBindingDescription vb = {0, vstride, VK_VERTEX_INPUT_RATE_VERTEX};
    VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = vstride != 0 ? 1 : 0;
    vi.pVertexBindingDescriptions = &vb;
    vi.vertexAttributeDescriptionCount = attrCount;
    vi.pVertexAttributeDescriptions = attrs;
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = xfb ? VK_PRIMITIVE_TOPOLOGY_POINT_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkViewport vp = {0, 0, W, H, 0, 1};
    VkRect2D sc = {{0, 0}, {W, H}};
    VkPipelineViewportStateCreateInfo vs = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vs.viewportCount = 1;
    vs.pViewports = &vp;
    vs.scissorCount = 1;
    vs.pScissors = &sc;
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.lineWidth = 1;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.rasterizerDiscardEnable = xfb ? VK_TRUE : VK_FALSE;
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState cba = {0};
    cba.colorWriteMask = 15;
    VkPipelineColorBlendStateCreateInfo cbs = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cbs.attachmentCount = xfb ? 0 : 1;
    cbs.pAttachments = &cba;
    VkGraphicsPipelineCreateInfo gpi = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gpi.stageCount = stageCount;
    gpi.pStages = stages;
    gpi.pVertexInputState = &vi;
    gpi.pInputAssemblyState = &ia;
    gpi.pViewportState = &vs;
    gpi.pRasterizationState = &rs;
    gpi.pMultisampleState = &ms;
    gpi.pColorBlendState = &cbs;
    gpi.layout = layout;
    gpi.renderPass = rp;
    VkPipeline pipeline;
    CHECK(vkCreateGraphicsPipelines(g_dev, VK_NULL_HANDLE, 1, &gpi, NULL, &pipeline));

    VkBuffer vbuf = VK_NULL_HANDLE;
    if (vbufPath[0] != 0) {
        size_t size;
        void* data = ReadFile(vbufPath, &size);
        VkDeviceMemory mem;
        vbuf = MakeBuffer(size, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, data, &mem);
    }
    const VkDeviceSize outSize = xfb ? (VkDeviceSize)xfbStride * vcount : (VkDeviceSize)W * H * 16;
    VkDeviceMemory outMem;
    VkBuffer outBuf = MakeBuffer(outSize,
                                 xfb ? VK_BUFFER_USAGE_TRANSFORM_FEEDBACK_BUFFER_BIT_EXT
                                     : VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                 NULL, &outMem);

    VkCommandBuffer c = Begin();
    VkClearValue clear;
    clear.color.float32[0] = 0.25f;
    clear.color.float32[1] = 0.5f;
    clear.color.float32[2] = 0.75f;
    clear.color.float32[3] = 1.0f;
    VkRenderPassBeginInfo rbi = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rbi.renderPass = rp;
    rbi.framebuffer = fb;
    rbi.renderArea.extent.width = W;
    rbi.renderArea.extent.height = H;
    rbi.clearValueCount = xfb ? 0 : 1;
    rbi.pClearValues = &clear;
    vkCmdBeginRenderPass(c, &rbi, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, SETS, sets, 0, NULL);
    if (pcPath[0] != 0) {
        size_t size;
        void* data = ReadFile(pcPath, &size);
        vkCmdPushConstants(c, layout, VK_SHADER_STAGE_ALL_GRAPHICS, 0, (uint32_t)(size > 128 ? 128 : size), data);
    }
    if (vbuf != VK_NULL_HANDLE) {
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(c, 0, 1, &vbuf, &offset);
    }
    PFN_vkCmdBindTransformFeedbackBuffersEXT bindXfb = NULL;
    PFN_vkCmdBeginTransformFeedbackEXT beginXfb = NULL;
    PFN_vkCmdEndTransformFeedbackEXT endXfb = NULL;
    if (xfb) {
        bindXfb = (PFN_vkCmdBindTransformFeedbackBuffersEXT)vkGetDeviceProcAddr(g_dev,
                                                                                "vkCmdBindTransformFeedbackBuffersEXT");
        beginXfb = (PFN_vkCmdBeginTransformFeedbackEXT)vkGetDeviceProcAddr(g_dev, "vkCmdBeginTransformFeedbackEXT");
        endXfb = (PFN_vkCmdEndTransformFeedbackEXT)vkGetDeviceProcAddr(g_dev, "vkCmdEndTransformFeedbackEXT");
        VkDeviceSize offset = 0;
        bindXfb(c, 0, 1, &outBuf, &offset, &outSize);
        beginXfb(c, 0, 0, NULL, NULL);
    }
    vkCmdDraw(c, vcount, 1, 0, 0);
    if (xfb) endXfb(c, 0, 0, NULL, NULL);
    vkCmdEndRenderPass(c);
    if (!xfb) {
        VkBufferImageCopy copy = {0};
        copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copy.imageSubresource.layerCount = 1;
        copy.imageExtent.width = W;
        copy.imageExtent.height = H;
        copy.imageExtent.depth = 1;
        vkCmdCopyImageToBuffer(c, target, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, outBuf, 1, &copy);
    } else {
        VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask = VK_ACCESS_TRANSFORM_FEEDBACK_WRITE_BIT_EXT;
        mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_TRANSFORM_FEEDBACK_BIT_EXT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb,
                             0, NULL, 0, NULL);
    }
    Submit(c);
    void* p;
    CHECK(vkMapMemory(g_dev, outMem, 0, outSize, 0, &p));
    FILE* out = fopen(argv[2], "wb");
    if (out == NULL) {
        perror(argv[2]);
        return 1;
    }
    fwrite(p, 1, (size_t)outSize, out);
    fclose(out);
    return 0;
}
