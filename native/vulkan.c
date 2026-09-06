#include "vulkan.h"
#include "vk_logic.h"
#include "shaders.inc"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#ifdef __APPLE__
#ifndef VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME
#define VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME "VK_KHR_portability_enumeration"
#endif
#ifndef VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR
#define VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR 0x00000001
#endif
#ifndef VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME
#define VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME "VK_KHR_portability_subset"
#endif
#endif

#define COIL_VK_ERR_BUF 512
#define COIL_VK_FRAMES 2
#define COIL_VK_MAX_EXT 64
#define COIL_VK_MAX_DIM 16384

typedef int64_t (*coil_sdl_i_i)(int64_t);
typedef int64_t (*coil_sdl_i_ii)(int64_t, int64_t);
typedef char *(*coil_sdl_s_ii)(int64_t, int64_t);

static void *g_sdl_lib;
static coil_sdl_i_i p_window_is_vulkan;
static coil_sdl_i_i p_window_width;
static coil_sdl_i_i p_window_height;
static coil_sdl_i_i p_vulkan_ext_count;
static coil_sdl_s_ii p_vulkan_ext_at;
static coil_sdl_i_ii p_vulkan_create_surface;

static void set_err(const char *msg);

#ifdef _WIN32
static void *sdl_sym(const char *name) {
    return (void *)GetProcAddress((HMODULE)g_sdl_lib, name);
}
#else
static void *sdl_sym(const char *name) {
    return dlsym(g_sdl_lib, name);
}
#endif

static int load_sdl(void) {
    if (g_sdl_lib) {
        return 1;
    }
#ifdef _WIN32
    const char *cands[] = {"libsdl.dll", "sdl.dll", NULL};
    for (int i = 0; cands[i]; i++) {
        g_sdl_lib = (void *)LoadLibraryA(cands[i]);
        if (g_sdl_lib) {
            break;
        }
    }
#else
    const char *cands[] = {"libsdl.so", "libsdl.dylib", NULL};
    for (int i = 0; cands[i]; i++) {
        g_sdl_lib = dlopen(cands[i], RTLD_NOW | RTLD_LOCAL);
        if (g_sdl_lib) {
            break;
        }
    }
#endif
    if (!g_sdl_lib) {
        set_err("coil-sdl not loaded (need libsdl on the loader path)");
        return 0;
    }
    p_window_is_vulkan = (coil_sdl_i_i)sdl_sym("coil_sdl_window_is_vulkan");
    p_window_width = (coil_sdl_i_i)sdl_sym("coil_sdl_window_width");
    p_window_height = (coil_sdl_i_i)sdl_sym("coil_sdl_window_height");
    p_vulkan_ext_count = (coil_sdl_i_i)sdl_sym("coil_sdl_vulkan_ext_count");
    p_vulkan_ext_at = (coil_sdl_s_ii)sdl_sym("coil_sdl_vulkan_ext_at");
    p_vulkan_create_surface = (coil_sdl_i_ii)sdl_sym("coil_sdl_vulkan_create_surface");
    if (!p_window_is_vulkan || !p_window_width || !p_window_height ||
        !p_vulkan_ext_count || !p_vulkan_ext_at || !p_vulkan_create_surface) {
        set_err("coil-sdl missing Vulkan WSI symbols (need WSI pin on main)");
        return 0;
    }
    return 1;
}

static int64_t coil_sdl_window_is_vulkan(int64_t win) {
    return p_window_is_vulkan(win);
}
static int64_t coil_sdl_window_width(int64_t win) {
    return p_window_width(win);
}
static int64_t coil_sdl_window_height(int64_t win) {
    return p_window_height(win);
}
static int64_t coil_sdl_vulkan_ext_count(int64_t win) {
    return p_vulkan_ext_count(win);
}
static char *coil_sdl_vulkan_ext_at(int64_t win, int64_t index) {
    return p_vulkan_ext_at(win, index);
}
static int64_t coil_sdl_vulkan_create_surface(int64_t win, int64_t vk_instance) {
    return p_vulkan_create_surface(win, vk_instance);
}

typedef struct {
    VkInstance instance;
    VkSurfaceKHR surface;
    VkPhysicalDevice phys;
    VkDevice device;
    uint32_t qfamily;
    VkQueue queue;
    VkSwapchainKHR swapchain;
    VkFormat format;
    VkColorSpaceKHR color_space;
    VkExtent2D extent;
    uint32_t image_count;
    VkImage *images;
    VkCommandPool pool;
    VkCommandBuffer cmd[COIL_VK_FRAMES];
    VkSemaphore acquire[COIL_VK_FRAMES];
    VkSemaphore render[COIL_VK_FRAMES];
    VkFence fences[COIL_VK_FRAMES];
    uint32_t frame;
    VkBuffer staging;
    VkDeviceMemory staging_mem;
    void *staging_map;
    size_t staging_size;
    uint8_t *stage;
    size_t stage_cap;
    size_t stage_len;
    int stage_w;
    int stage_h;
    VkImage tex;
    VkDeviceMemory tex_mem;
    uint32_t tex_w;
    uint32_t tex_h;
    int can_blit;
    VkFilter blit_filter;
    VkImageView *views;
    VkFramebuffer *framebuffers;
    uint32_t fb_count;
    VkRenderPass render_pass;
    VkPipelineLayout pipe_layout;
    VkPipeline pipe_tri;
    VkPipeline pipe_quad;
    VkFormat pipe_format;
    int64_t sdl_win;
    int present_want;
    VkPresentModeKHR present_mode;
} CoilVkCtx;

static char g_err[COIL_VK_ERR_BUF];
static int g_inited;

static void set_err(const char *msg) {
    if (!msg) {
        g_err[0] = '\0';
        return;
    }
    strncpy(g_err, msg, COIL_VK_ERR_BUF - 1);
    g_err[COIL_VK_ERR_BUF - 1] = '\0';
}

static void set_err_vk(const char *prefix, VkResult r) {
    snprintf(g_err, COIL_VK_ERR_BUF, "%s: vk %d", prefix ? prefix : "vulkan", (int)r);
}

static int clamp_u8(int64_t v) {
    if (v < 0) {
        return 0;
    }
    if (v > 255) {
        return 255;
    }
    return (int)v;
}

static int rgba_need(int64_t w, int64_t h, size_t *need) {
    if (w <= 0 || h <= 0 || w > COIL_VK_MAX_DIM || h > COIL_VK_MAX_DIM) {
        return 0;
    }
    if ((size_t)h != 0 && (size_t)w > (SIZE_MAX / 4u) / (size_t)h) {
        return 0;
    }
    *need = (size_t)w * (size_t)h * 4u;
    return 1;
}

static CoilVkCtx *as_ctx(int64_t handle) {
    if (handle == 0) {
        set_err("invalid context");
        return NULL;
    }
    return (CoilVkCtx *)(uintptr_t)handle;
}

#ifdef __APPLE__
static int contains_name(const char **names, uint32_t n, const char *want) {
    for (uint32_t i = 0; i < n; i++) {
        if (names[i] && strcmp(names[i], want) == 0) {
            return 1;
        }
    }
    return 0;
}
#endif

static uint32_t find_memory(VkPhysicalDevice phys, uint32_t type_bits, VkMemoryPropertyFlags flags) {
    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceMemoryProperties(phys, &mem);
    for (uint32_t i = 0; i < mem.memoryTypeCount; i++) {
        if ((type_bits & (1u << i)) && (mem.memoryTypes[i].propertyFlags & flags) == flags) {
            return i;
        }
    }
    return UINT32_MAX;
}

int64_t coil_vk_init(void) {
    g_inited = 1;
    set_err("");
    return COIL_VK_OK;
}

void coil_vk_shutdown(void) {
    g_inited = 0;
    set_err("");
}

char *coil_vk_last_error(void) {
    char *out = (char *)malloc(strlen(g_err) + 1);
    if (!out) {
        return NULL;
    }
    memcpy(out, g_err, strlen(g_err) + 1);
    return out;
}

int64_t coil_vk_available(void) {
    uint32_t n = 0;
    VkResult r = vkEnumerateInstanceExtensionProperties(NULL, &n, NULL);
    if (r != VK_SUCCESS && r != VK_INCOMPLETE) {
        set_err_vk("enumerate instance extensions", r);
        return 0;
    }
    const char *exts[4];
    uint32_t ext_n = 0;
    VkInstanceCreateFlags flags = 0;
#ifdef __APPLE__
    exts[ext_n++] = VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME;
    flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif
    VkApplicationInfo app = {0};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "coil-vulkan";
    app.apiVersion = VK_API_VERSION_1_0;
    VkInstanceCreateInfo ci = {0};
    ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ci.flags = flags;
    ci.pApplicationInfo = &app;
    ci.enabledExtensionCount = ext_n;
    ci.ppEnabledExtensionNames = ext_n ? exts : NULL;
    VkInstance inst = VK_NULL_HANDLE;
    r = vkCreateInstance(&ci, NULL, &inst);
    if (r != VK_SUCCESS) {
        set_err_vk("create instance", r);
        return 0;
    }
    uint32_t devs = 0;
    r = vkEnumeratePhysicalDevices(inst, &devs, NULL);
    vkDestroyInstance(inst, NULL);
    if (r != VK_SUCCESS || devs == 0) {
        set_err("no vulkan physical device");
        return 0;
    }
    set_err("");
    return 1;
}

static void destroy_view_fb_arrays(
    VkDevice device,
    VkImageView *views,
    VkFramebuffer *framebuffers,
    uint32_t n
) {
    if (device && framebuffers) {
        for (uint32_t i = 0; i < n; i++) {
            if (framebuffers[i]) {
                vkDestroyFramebuffer(device, framebuffers[i], NULL);
            }
        }
    }
    free(framebuffers);
    if (device && views) {
        for (uint32_t i = 0; i < n; i++) {
            if (views[i]) {
                vkDestroyImageView(device, views[i], NULL);
            }
        }
    }
    free(views);
}

static void destroy_views_fbs(CoilVkCtx *c) {
    destroy_view_fb_arrays(c->device, c->views, c->framebuffers, c->fb_count);
    c->framebuffers = NULL;
    c->views = NULL;
    c->fb_count = 0;
}

static void destroy_graphics(CoilVkCtx *c) {
    if (!c->device) {
        c->pipe_tri = VK_NULL_HANDLE;
        c->pipe_quad = VK_NULL_HANDLE;
        c->pipe_layout = VK_NULL_HANDLE;
        c->render_pass = VK_NULL_HANDLE;
        c->pipe_format = 0;
        return;
    }
    if (c->pipe_tri) {
        vkDestroyPipeline(c->device, c->pipe_tri, NULL);
        c->pipe_tri = VK_NULL_HANDLE;
    }
    if (c->pipe_quad) {
        vkDestroyPipeline(c->device, c->pipe_quad, NULL);
        c->pipe_quad = VK_NULL_HANDLE;
    }
    if (c->pipe_layout) {
        vkDestroyPipelineLayout(c->device, c->pipe_layout, NULL);
        c->pipe_layout = VK_NULL_HANDLE;
    }
    if (c->render_pass) {
        vkDestroyRenderPass(c->device, c->render_pass, NULL);
        c->render_pass = VK_NULL_HANDLE;
    }
    c->pipe_format = 0;
}

static void destroy_swapchain(CoilVkCtx *c) {
    if (c->device) {
        vkDeviceWaitIdle(c->device);
    }
    destroy_views_fbs(c);
    if (c->images) {
        free(c->images);
        c->images = NULL;
    }
    c->image_count = 0;
    if (c->swapchain && c->device) {
        vkDestroySwapchainKHR(c->device, c->swapchain, NULL);
        c->swapchain = VK_NULL_HANDLE;
    }
}

static void destroy_tex(CoilVkCtx *c) {
    if (c->tex && c->device) {
        vkDestroyImage(c->device, c->tex, NULL);
        c->tex = VK_NULL_HANDLE;
    }
    if (c->tex_mem && c->device) {
        vkFreeMemory(c->device, c->tex_mem, NULL);
        c->tex_mem = VK_NULL_HANDLE;
    }
    c->tex_w = 0;
    c->tex_h = 0;
}

static void destroy_staging(CoilVkCtx *c) {
    if (c->staging_map && c->device) {
        vkUnmapMemory(c->device, c->staging_mem);
        c->staging_map = NULL;
    }
    if (c->staging && c->device) {
        vkDestroyBuffer(c->device, c->staging, NULL);
        c->staging = VK_NULL_HANDLE;
    }
    if (c->staging_mem && c->device) {
        vkFreeMemory(c->device, c->staging_mem, NULL);
        c->staging_mem = VK_NULL_HANDLE;
    }
    c->staging_size = 0;
}

static void destroy_ctx(CoilVkCtx *c) {
    if (!c) {
        return;
    }
    if (c->device) {
        vkDeviceWaitIdle(c->device);
    }
    destroy_staging(c);
    destroy_tex(c);
    destroy_swapchain(c);
    destroy_graphics(c);
    for (int i = 0; i < COIL_VK_FRAMES; i++) {
        if (c->device && c->fences[i]) {
            vkDestroyFence(c->device, c->fences[i], NULL);
        }
        if (c->device && c->acquire[i]) {
            vkDestroySemaphore(c->device, c->acquire[i], NULL);
        }
        if (c->device && c->render[i]) {
            vkDestroySemaphore(c->device, c->render[i], NULL);
        }
    }
    if (c->pool && c->device) {
        vkDestroyCommandPool(c->device, c->pool, NULL);
    }
    if (c->device) {
        vkDestroyDevice(c->device, NULL);
    }
    if (c->surface && c->instance) {
        vkDestroySurfaceKHR(c->instance, c->surface, NULL);
    }
    if (c->instance) {
        vkDestroyInstance(c->instance, NULL);
    }
    free(c->stage);
    free(c);
}

static int ensure_staging(CoilVkCtx *c, size_t bytes) {
    if (c->staging && c->staging_size >= bytes) {
        return COIL_VK_OK;
    }
    destroy_staging(c);
    VkBufferCreateInfo bi = {0};
    bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bi.size = bytes;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkResult r = vkCreateBuffer(c->device, &bi, NULL, &c->staging);
    if (r != VK_SUCCESS) {
        set_err_vk("CreateBuffer", r);
        return COIL_VK_ERR_PRESENT;
    }
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(c->device, c->staging, &req);
    uint32_t idx = find_memory(
        c->phys,
        req.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );
    if (idx == UINT32_MAX) {
        set_err("no host visible memory");
        return COIL_VK_ERR_PRESENT;
    }
    VkMemoryAllocateInfo ai = {0};
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = idx;
    r = vkAllocateMemory(c->device, &ai, NULL, &c->staging_mem);
    if (r != VK_SUCCESS) {
        set_err_vk("AllocateMemory", r);
        return COIL_VK_ERR_PRESENT;
    }
    r = vkBindBufferMemory(c->device, c->staging, c->staging_mem, 0);
    if (r != VK_SUCCESS) {
        set_err_vk("BindBufferMemory", r);
        return COIL_VK_ERR_PRESENT;
    }
    r = vkMapMemory(c->device, c->staging_mem, 0, req.size, 0, &c->staging_map);
    if (r != VK_SUCCESS) {
        set_err_vk("MapMemory", r);
        return COIL_VK_ERR_PRESENT;
    }
    c->staging_size = bytes;
    return COIL_VK_OK;
}

static int ensure_tex(CoilVkCtx *c, uint32_t w, uint32_t h) {
    if (c->tex && c->tex_w == w && c->tex_h == h) {
        return COIL_VK_OK;
    }
    destroy_tex(c);
    VkImageCreateInfo ii = {0};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = VK_FORMAT_R8G8B8A8_UNORM;
    ii.extent.width = w;
    ii.extent.height = h;
    ii.extent.depth = 1;
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkResult r = vkCreateImage(c->device, &ii, NULL, &c->tex);
    if (r != VK_SUCCESS) {
        set_err_vk("CreateImage", r);
        return COIL_VK_ERR_PRESENT;
    }
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(c->device, c->tex, &req);
    uint32_t idx = find_memory(c->phys, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (idx == UINT32_MAX) {
        idx = find_memory(c->phys, req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
    }
    if (idx == UINT32_MAX) {
        set_err("no image memory");
        destroy_tex(c);
        return COIL_VK_ERR_PRESENT;
    }
    VkMemoryAllocateInfo ai = {0};
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = idx;
    r = vkAllocateMemory(c->device, &ai, NULL, &c->tex_mem);
    if (r != VK_SUCCESS) {
        set_err_vk("AllocateImageMemory", r);
        destroy_tex(c);
        return COIL_VK_ERR_PRESENT;
    }
    r = vkBindImageMemory(c->device, c->tex, c->tex_mem, 0);
    if (r != VK_SUCCESS) {
        set_err_vk("BindImageMemory", r);
        destroy_tex(c);
        return COIL_VK_ERR_PRESENT;
    }
    c->tex_w = w;
    c->tex_h = h;
    return COIL_VK_OK;
}

static void refresh_blit_caps(CoilVkCtx *c) {
    c->can_blit = 0;
    c->blit_filter = VK_FILTER_NEAREST;
    VkFormatProperties srcp;
    VkFormatProperties dstp;
    vkGetPhysicalDeviceFormatProperties(c->phys, VK_FORMAT_R8G8B8A8_UNORM, &srcp);
    vkGetPhysicalDeviceFormatProperties(c->phys, c->format, &dstp);
    if ((srcp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_SRC_BIT) &&
        (dstp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT)) {
        c->can_blit = 1;
        if (srcp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) {
            c->blit_filter = VK_FILTER_LINEAR;
        }
    }
}

static VkShaderModule make_shader(VkDevice dev, const uint32_t *words, uint32_t nwords) {
    VkShaderModuleCreateInfo ci = {0};
    ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    ci.codeSize = (size_t)nwords * 4u;
    ci.pCode = words;
    VkShaderModule mod = VK_NULL_HANDLE;
    if (vkCreateShaderModule(dev, &ci, NULL, &mod) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return mod;
}

static int create_one_pipeline(
    CoilVkCtx *c,
    VkShaderModule vs,
    VkShaderModule fs,
    VkPipeline *out
) {
    VkPipelineShaderStageCreateInfo stages[2];
    memset(stages, 0, sizeof(stages));
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vs;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fs;
    stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vi = {0};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineInputAssemblyStateCreateInfo ia = {0};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp = {0};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs = {0};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms = {0};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState blend_att = {0};
    blend_att.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb = {0};
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments = &blend_att;
    VkDynamicState dyn_states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn = {0};
    dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dyn_states;

    VkGraphicsPipelineCreateInfo gci = {0};
    gci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gci.stageCount = 2;
    gci.pStages = stages;
    gci.pVertexInputState = &vi;
    gci.pInputAssemblyState = &ia;
    gci.pViewportState = &vp;
    gci.pRasterizationState = &rs;
    gci.pMultisampleState = &ms;
    gci.pColorBlendState = &cb;
    gci.pDynamicState = &dyn;
    gci.layout = c->pipe_layout;
    gci.renderPass = c->render_pass;
    gci.subpass = 0;
    VkResult r = vkCreateGraphicsPipelines(c->device, VK_NULL_HANDLE, 1, &gci, NULL, out);
    if (r != VK_SUCCESS) {
        set_err_vk("CreateGraphicsPipelines", r);
        return COIL_VK_ERR_DEVICE;
    }
    return COIL_VK_OK;
}

static int ensure_graphics(CoilVkCtx *c) {
    if (c->render_pass && c->pipe_tri && c->pipe_quad && c->pipe_format == c->format) {
        return COIL_VK_OK;
    }
    destroy_views_fbs(c);
    destroy_graphics(c);

    VkAttachmentDescription att = {0};
    att.format = c->format;
    att.samples = VK_SAMPLE_COUNT_1_BIT;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    att.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    VkAttachmentReference color_ref = {0};
    color_ref.attachment = 0;
    color_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkSubpassDescription sub = {0};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &color_ref;
    VkSubpassDependency dep = {0};
    dep.srcSubpass = VK_SUBPASS_EXTERNAL;
    dep.dstSubpass = 0;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    VkRenderPassCreateInfo rp = {0};
    rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rp.attachmentCount = 1;
    rp.pAttachments = &att;
    rp.subpassCount = 1;
    rp.pSubpasses = &sub;
    rp.dependencyCount = 1;
    rp.pDependencies = &dep;
    VkResult r = vkCreateRenderPass(c->device, &rp, NULL, &c->render_pass);
    if (r != VK_SUCCESS) {
        set_err_vk("CreateRenderPass", r);
        return COIL_VK_ERR_DEVICE;
    }

    VkPushConstantRange pcr = {0};
    pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    pcr.offset = 0;
    pcr.size = 16;
    VkPipelineLayoutCreateInfo lci = {0};
    lci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    lci.pushConstantRangeCount = 1;
    lci.pPushConstantRanges = &pcr;
    r = vkCreatePipelineLayout(c->device, &lci, NULL, &c->pipe_layout);
    if (r != VK_SUCCESS) {
        set_err_vk("CreatePipelineLayout", r);
        destroy_graphics(c);
        return COIL_VK_ERR_DEVICE;
    }

    VkShaderModule vs_tri = make_shader(c->device, tri_vert_spv, tri_vert_spv_words);
    VkShaderModule vs_quad = make_shader(c->device, quad_vert_spv, quad_vert_spv_words);
    VkShaderModule fs = make_shader(c->device, color_frag_spv, color_frag_spv_words);
    if (!vs_tri || !vs_quad || !fs) {
        set_err("CreateShaderModule");
        if (vs_tri) {
            vkDestroyShaderModule(c->device, vs_tri, NULL);
        }
        if (vs_quad) {
            vkDestroyShaderModule(c->device, vs_quad, NULL);
        }
        if (fs) {
            vkDestroyShaderModule(c->device, fs, NULL);
        }
        destroy_graphics(c);
        return COIL_VK_ERR_DEVICE;
    }
    int rc = create_one_pipeline(c, vs_tri, fs, &c->pipe_tri);
    if (rc == COIL_VK_OK) {
        rc = create_one_pipeline(c, vs_quad, fs, &c->pipe_quad);
    }
    vkDestroyShaderModule(c->device, vs_tri, NULL);
    vkDestroyShaderModule(c->device, vs_quad, NULL);
    vkDestroyShaderModule(c->device, fs, NULL);
    if (rc != COIL_VK_OK) {
        destroy_graphics(c);
        return rc;
    }
    c->pipe_format = c->format;
    return COIL_VK_OK;
}

static int build_views_fbs(
    CoilVkCtx *c,
    VkImage *images,
    uint32_t count,
    VkExtent2D extent,
    VkFormat format,
    VkImageView **out_views,
    VkFramebuffer **out_fbs
) {
    if (!count || !c->render_pass || !images) {
        set_err("no swapchain images");
        return COIL_VK_ERR_SWAPCHAIN;
    }
    VkImageView *views = (VkImageView *)calloc(count, sizeof(VkImageView));
    VkFramebuffer *fbs = (VkFramebuffer *)calloc(count, sizeof(VkFramebuffer));
    if (!views || !fbs) {
        set_err("oom");
        destroy_view_fb_arrays(c->device, views, fbs, count);
        return COIL_VK_ERR_SWAPCHAIN;
    }
    for (uint32_t i = 0; i < count; i++) {
        VkImageViewCreateInfo vi = {0};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = images[i];
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = format;
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        vi.subresourceRange.levelCount = 1;
        vi.subresourceRange.layerCount = 1;
        VkResult r = vkCreateImageView(c->device, &vi, NULL, &views[i]);
        if (r != VK_SUCCESS) {
            set_err_vk("CreateImageView", r);
            destroy_view_fb_arrays(c->device, views, fbs, count);
            return COIL_VK_ERR_SWAPCHAIN;
        }
        VkFramebufferCreateInfo fi = {0};
        fi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fi.renderPass = c->render_pass;
        fi.attachmentCount = 1;
        fi.pAttachments = &views[i];
        fi.width = extent.width;
        fi.height = extent.height;
        fi.layers = 1;
        r = vkCreateFramebuffer(c->device, &fi, NULL, &fbs[i]);
        if (r != VK_SUCCESS) {
            set_err_vk("CreateFramebuffer", r);
            destroy_view_fb_arrays(c->device, views, fbs, count);
            return COIL_VK_ERR_SWAPCHAIN;
        }
    }
    *out_views = views;
    *out_fbs = fbs;
    return COIL_VK_OK;
}

static int create_swapchain(CoilVkCtx *c) {
    if (c->device) {
        vkDeviceWaitIdle(c->device);
    }
    VkSurfaceCapabilitiesKHR caps;
    VkResult r = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(c->phys, c->surface, &caps);
    if (r != VK_SUCCESS) {
        set_err_vk("SurfaceCapabilities", r);
        return COIL_VK_ERR_SWAPCHAIN;
    }
    uint32_t fmt_n = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(c->phys, c->surface, &fmt_n, NULL);
    if (fmt_n == 0) {
        set_err("no surface formats");
        return COIL_VK_ERR_SWAPCHAIN;
    }
    VkSurfaceFormatKHR *fmts = (VkSurfaceFormatKHR *)calloc(fmt_n, sizeof(*fmts));
    if (!fmts) {
        set_err("oom");
        return COIL_VK_ERR_SWAPCHAIN;
    }
    vkGetPhysicalDeviceSurfaceFormatsKHR(c->phys, c->surface, &fmt_n, fmts);
    VkSurfaceFormatKHR chosen = fmts[0];
    for (uint32_t i = 0; i < fmt_n; i++) {
        if (fmts[i].format == VK_FORMAT_B8G8R8A8_UNORM || fmts[i].format == VK_FORMAT_R8G8B8A8_UNORM) {
            chosen = fmts[i];
            if (fmts[i].format == VK_FORMAT_B8G8R8A8_UNORM) {
                break;
            }
        }
    }
    free(fmts);

    VkExtent2D extent;
    if (coil_vk_choose_extent(
            caps.currentExtent.width,
            caps.currentExtent.height,
            caps.minImageExtent.width,
            caps.minImageExtent.height,
            caps.maxImageExtent.width,
            caps.maxImageExtent.height,
            coil_sdl_window_width(c->sdl_win),
            coil_sdl_window_height(c->sdl_win),
            &extent.width,
            &extent.height
        ) != 0) {
        set_err("swapchain extent is 0x0 (minimized or empty WSI)");
        return COIL_VK_ERR_SWAPCHAIN;
    }

    if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
        set_err("surface lacks TRANSFER_DST (clear/rgba present)");
        return COIL_VK_ERR_SWAPCHAIN;
    }

    uint32_t imgs = caps.minImageCount + 1;
    if (caps.maxImageCount && imgs > caps.maxImageCount) {
        imgs = caps.maxImageCount;
    }

    VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
    uint32_t mode_n = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(c->phys, c->surface, &mode_n, NULL);
    if (mode_n) {
        VkPresentModeKHR *modes = (VkPresentModeKHR *)calloc(mode_n, sizeof(*modes));
        if (modes) {
            vkGetPhysicalDeviceSurfacePresentModesKHR(c->phys, c->surface, &mode_n, modes);
            int as_int[16];
            int pn = mode_n > 16 ? 16 : (int)mode_n;
            for (int i = 0; i < pn; i++) {
                as_int[i] = (int)modes[i];
            }
            mode = (VkPresentModeKHR)coil_vk_pick_present_mode(as_int, pn, c->present_want);
            free(modes);
        }
    }
    c->present_mode = mode;

    VkSwapchainCreateInfoKHR sci = {0};
    sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    sci.surface = c->surface;
    sci.minImageCount = imgs;
    sci.imageFormat = chosen.format;
    sci.imageColorSpace = chosen.colorSpace;
    sci.imageExtent = extent;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform = caps.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (!(caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)) {
        sci.compositeAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    }
    sci.presentMode = mode;
    sci.clipped = VK_TRUE;
    sci.oldSwapchain = c->swapchain;
    VkSwapchainKHR next = VK_NULL_HANDLE;
    r = vkCreateSwapchainKHR(c->device, &sci, NULL, &next);
    if (r != VK_SUCCESS) {
        set_err_vk("CreateSwapchain", r);
        return COIL_VK_ERR_SWAPCHAIN;
    }

    uint32_t image_count = 0;
    vkGetSwapchainImagesKHR(c->device, next, &image_count, NULL);
    VkImage *images = (VkImage *)calloc(image_count, sizeof(VkImage));
    if (!images) {
        vkDestroySwapchainKHR(c->device, next, NULL);
        set_err("oom");
        return COIL_VK_ERR_SWAPCHAIN;
    }
    vkGetSwapchainImagesKHR(c->device, next, &image_count, images);

    VkFormat old_format = c->format;
    VkColorSpaceKHR old_cs = c->color_space;
    VkExtent2D old_extent = c->extent;
    c->format = chosen.format;
    c->color_space = chosen.colorSpace;
    c->extent = extent;

    int rc = ensure_graphics(c);
    if (rc != COIL_VK_OK) {
        c->format = old_format;
        c->color_space = old_cs;
        c->extent = old_extent;
        free(images);
        vkDestroySwapchainKHR(c->device, next, NULL);
        return rc;
    }

    VkImageView *views = NULL;
    VkFramebuffer *fbs = NULL;
    rc = build_views_fbs(c, images, image_count, extent, chosen.format, &views, &fbs);
    if (rc != COIL_VK_OK) {
        c->format = old_format;
        c->color_space = old_cs;
        c->extent = old_extent;
        free(images);
        vkDestroySwapchainKHR(c->device, next, NULL);
        return rc;
    }

    destroy_views_fbs(c);
    if (c->swapchain) {
        vkDestroySwapchainKHR(c->device, c->swapchain, NULL);
    }
    free(c->images);
    c->images = images;
    c->image_count = image_count;
    c->swapchain = next;
    c->views = views;
    c->framebuffers = fbs;
    c->fb_count = image_count;
    refresh_blit_caps(c);
    return COIL_VK_OK;
}

static int pick_device(CoilVkCtx *c) {
    uint32_t n = 0;
    VkResult r = vkEnumeratePhysicalDevices(c->instance, &n, NULL);
    if (r != VK_SUCCESS || n == 0) {
        set_err("no physical devices");
        return COIL_VK_ERR_UNAVAILABLE;
    }
    VkPhysicalDevice *devs = (VkPhysicalDevice *)calloc(n, sizeof(*devs));
    if (!devs) {
        set_err("oom");
        return COIL_VK_ERR_DEVICE;
    }
    vkEnumeratePhysicalDevices(c->instance, &n, devs);
    int best = -1;
    uint32_t best_q = 0;
    int best_score = -1;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t qn = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &qn, NULL);
        VkQueueFamilyProperties *qs = (VkQueueFamilyProperties *)calloc(qn, sizeof(*qs));
        if (!qs) {
            continue;
        }
        vkGetPhysicalDeviceQueueFamilyProperties(devs[i], &qn, qs);
        int q = -1;
        for (uint32_t j = 0; j < qn; j++) {
            if (!(qs[j].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
                continue;
            }
            VkBool32 present = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(devs[i], j, c->surface, &present);
            if (present) {
                q = (int)j;
                break;
            }
        }
        free(qs);
        if (q < 0) {
            continue;
        }
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(devs[i], &props);
        int score = 1;
        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
            score = 3;
        } else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
            score = 2;
        }
        if (score > best_score) {
            best_score = score;
            best = (int)i;
            best_q = (uint32_t)q;
        }
    }
    if (best < 0) {
        free(devs);
        set_err("no present-capable device");
        return COIL_VK_ERR_UNAVAILABLE;
    }
    c->phys = devs[best];
    c->qfamily = best_q;
    free(devs);
    return COIL_VK_OK;
}

int64_t coil_vk_context_from_sdl(int64_t sdl_win) {
    if (!g_inited) {
        coil_vk_init();
    }
    if (sdl_win == 0) {
        set_err("invalid sdl window");
        return COIL_VK_ERR_INVALID;
    }
    if (!load_sdl()) {
        return COIL_VK_ERR_UNAVAILABLE;
    }
    if (coil_sdl_window_is_vulkan(sdl_win) != 1) {
        set_err("sdl window is not vulkan");
        return COIL_VK_ERR_UNAVAILABLE;
    }
    int64_t ext_n = coil_sdl_vulkan_ext_count(sdl_win);
    if (ext_n < 0) {
        set_err("sdl vulkan extensions");
        return COIL_VK_ERR_SURFACE;
    }
    const char *exts[COIL_VK_MAX_EXT];
    char *owned[COIL_VK_MAX_EXT];
    uint32_t n = 0;
    memset(owned, 0, sizeof(owned));
    for (int64_t i = 0; i < ext_n && n < COIL_VK_MAX_EXT; i++) {
        char *name = coil_sdl_vulkan_ext_at(sdl_win, i);
        if (!name) {
            continue;
        }
        owned[n] = name;
        exts[n] = name;
        n++;
    }
#ifdef __APPLE__
    if (n < COIL_VK_MAX_EXT && !contains_name(exts, n, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME)) {
        exts[n++] = VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME;
    }
#endif

    CoilVkCtx *c = (CoilVkCtx *)calloc(1, sizeof(*c));
    if (!c) {
        for (uint32_t i = 0; i < n; i++) {
            free(owned[i]);
        }
        set_err("oom");
        return COIL_VK_ERR_INIT;
    }
    c->sdl_win = sdl_win;
    c->present_want = COIL_VK_WANT_DEFAULT;
    c->present_mode = VK_PRESENT_MODE_FIFO_KHR;

    VkApplicationInfo app = {0};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "coil-vulkan";
    app.apiVersion = VK_API_VERSION_1_0;
    VkInstanceCreateInfo ici = {0};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
#ifdef __APPLE__
    ici.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = n;
    ici.ppEnabledExtensionNames = n ? exts : NULL;
    VkResult r = vkCreateInstance(&ici, NULL, &c->instance);
    for (uint32_t i = 0; i < COIL_VK_MAX_EXT; i++) {
        free(owned[i]);
    }
    if (r != VK_SUCCESS) {
        set_err_vk("CreateInstance", r);
        destroy_ctx(c);
        return COIL_VK_ERR_INSTANCE;
    }

    int64_t surf = coil_sdl_vulkan_create_surface(sdl_win, (int64_t)(uint64_t)(uintptr_t)c->instance);
    if (surf == 0) {
        set_err("sdl create surface");
        destroy_ctx(c);
        return COIL_VK_ERR_SURFACE;
    }
    c->surface = (VkSurfaceKHR)(uint64_t)surf;

    int rc = pick_device(c);
    if (rc != COIL_VK_OK) {
        destroy_ctx(c);
        return rc;
    }

    const char *dev_exts[4];
    uint32_t dev_ext_n = 0;
    dev_exts[dev_ext_n++] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
#ifdef __APPLE__
    uint32_t den = 0;
    vkEnumerateDeviceExtensionProperties(c->phys, NULL, &den, NULL);
    if (den) {
        VkExtensionProperties *de = (VkExtensionProperties *)calloc(den, sizeof(*de));
        if (de) {
            vkEnumerateDeviceExtensionProperties(c->phys, NULL, &den, de);
            for (uint32_t i = 0; i < den; i++) {
                if (strcmp(de[i].extensionName, VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME) == 0) {
                    dev_exts[dev_ext_n++] = VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME;
                    break;
                }
            }
            free(de);
        }
    }
#endif

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci = {0};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = c->qfamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;
    VkDeviceCreateInfo dci = {0};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = dev_ext_n;
    dci.ppEnabledExtensionNames = dev_exts;
    r = vkCreateDevice(c->phys, &dci, NULL, &c->device);
    if (r != VK_SUCCESS) {
        set_err_vk("CreateDevice", r);
        destroy_ctx(c);
        return COIL_VK_ERR_DEVICE;
    }
    vkGetDeviceQueue(c->device, c->qfamily, 0, &c->queue);

    VkCommandPoolCreateInfo pci = {0};
    pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = c->qfamily;
    r = vkCreateCommandPool(c->device, &pci, NULL, &c->pool);
    if (r != VK_SUCCESS) {
        set_err_vk("CreateCommandPool", r);
        destroy_ctx(c);
        return COIL_VK_ERR_DEVICE;
    }
    VkCommandBufferAllocateInfo cai = {0};
    cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cai.commandPool = c->pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = COIL_VK_FRAMES;
    r = vkAllocateCommandBuffers(c->device, &cai, c->cmd);
    if (r != VK_SUCCESS) {
        set_err_vk("AllocateCommandBuffers", r);
        destroy_ctx(c);
        return COIL_VK_ERR_DEVICE;
    }
    VkSemaphoreCreateInfo sci = {0};
    sci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkFenceCreateInfo fci = {0};
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (int i = 0; i < COIL_VK_FRAMES; i++) {
        if (vkCreateSemaphore(c->device, &sci, NULL, &c->acquire[i]) != VK_SUCCESS ||
            vkCreateSemaphore(c->device, &sci, NULL, &c->render[i]) != VK_SUCCESS ||
            vkCreateFence(c->device, &fci, NULL, &c->fences[i]) != VK_SUCCESS) {
            set_err("sync objects");
            destroy_ctx(c);
            return COIL_VK_ERR_DEVICE;
        }
    }

    rc = create_swapchain(c);
    if (rc != COIL_VK_OK) {
        destroy_ctx(c);
        return rc;
    }
    set_err("");
    return (int64_t)(uintptr_t)c;
}

void coil_vk_context_free(int64_t handle) {
    CoilVkCtx *c = as_ctx(handle);
    if (!c) {
        return;
    }
    destroy_ctx(c);
}

int64_t coil_vk_width(int64_t handle) {
    CoilVkCtx *c = as_ctx(handle);
    if (!c) {
        return COIL_VK_ERR_INVALID;
    }
    return (int64_t)c->extent.width;
}

int64_t coil_vk_height(int64_t handle) {
    CoilVkCtx *c = as_ctx(handle);
    if (!c) {
        return COIL_VK_ERR_INVALID;
    }
    return (int64_t)c->extent.height;
}

int64_t coil_vk_present_mode(int64_t handle) {
    CoilVkCtx *c = as_ctx(handle);
    if (!c) {
        return COIL_VK_ERR_INVALID;
    }
    return (int64_t)c->present_mode;
}

int64_t coil_vk_set_present_mode(int64_t handle, int64_t mode) {
    CoilVkCtx *c = as_ctx(handle);
    if (!c) {
        return COIL_VK_ERR_INVALID;
    }
    if (mode == COIL_VK_PRESENT_IMMEDIATE) {
        c->present_want = COIL_VK_WANT_IMMEDIATE;
    } else if (mode == COIL_VK_PRESENT_MAILBOX) {
        c->present_want = COIL_VK_WANT_MAILBOX;
    } else if (mode == COIL_VK_PRESENT_FIFO) {
        c->present_want = COIL_VK_WANT_FIFO;
    } else {
        set_err("unknown present mode");
        return COIL_VK_ERR_INVALID;
    }
    return create_swapchain(c);
}

int64_t coil_vk_set_vsync(int64_t handle, int64_t enabled) {
    CoilVkCtx *c = as_ctx(handle);
    if (!c) {
        return COIL_VK_ERR_INVALID;
    }
    c->present_want = enabled ? COIL_VK_WANT_VSYNC : COIL_VK_WANT_NO_VSYNC;
    return create_swapchain(c);
}

static void barrier_image(
    VkCommandBuffer cmd,
    VkImage image,
    VkImageLayout old_l,
    VkImageLayout new_l,
    VkAccessFlags src_a,
    VkAccessFlags dst_a,
    VkPipelineStageFlags src_s,
    VkPipelineStageFlags dst_s
) {
    VkImageMemoryBarrier b = {0};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = src_a;
    b.dstAccessMask = dst_a;
    b.oldLayout = old_l;
    b.newLayout = new_l;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.layerCount = 1;
    vkCmdPipelineBarrier(cmd, src_s, dst_s, 0, 0, NULL, 0, NULL, 1, &b);
}

static int restore_signaled_fence(CoilVkCtx *c, uint32_t frame) {
    if (c->device && c->fences[frame]) {
        vkDestroyFence(c->device, c->fences[frame], NULL);
        c->fences[frame] = VK_NULL_HANDLE;
    }
    VkFenceCreateInfo fci = {0};
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VkResult r = vkCreateFence(c->device, &fci, NULL, &c->fences[frame]);
    if (r != VK_SUCCESS) {
        set_err_vk("CreateFence", r);
        return COIL_VK_ERR_PRESENT;
    }
    return COIL_VK_OK;
}

static int present_image(CoilVkCtx *c, uint32_t idx, uint32_t frame, VkPipelineStageFlags wait_stage) {
    VkSubmitInfo si = {0};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &c->acquire[frame];
    si.pWaitDstStageMask = &wait_stage;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &c->cmd[frame];
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &c->render[frame];
    VkResult r = vkResetFences(c->device, 1, &c->fences[frame]);
    if (r != VK_SUCCESS) {
        set_err_vk("ResetFences", r);
        return COIL_VK_ERR_PRESENT;
    }
    r = vkQueueSubmit(c->queue, 1, &si, c->fences[frame]);
    if (r != VK_SUCCESS) {
        set_err_vk("QueueSubmit", r);
        restore_signaled_fence(c, frame);
        return COIL_VK_ERR_PRESENT;
    }
    VkPresentInfoKHR pi = {0};
    pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &c->render[frame];
    pi.swapchainCount = 1;
    pi.pSwapchains = &c->swapchain;
    pi.pImageIndices = &idx;
    r = vkQueuePresentKHR(c->queue, &pi);
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) {
        return create_swapchain(c);
    }
    if (r != VK_SUCCESS) {
        set_err_vk("QueuePresent", r);
        return COIL_VK_ERR_PRESENT;
    }
    return COIL_VK_OK;
}

static int acquire_begin(CoilVkCtx *c, uint32_t *out_idx, uint32_t *out_frame) {
    if (!c->swapchain || c->extent.width == 0 || c->extent.height == 0) {
        set_err("swapchain extent is 0x0 (minimized or empty WSI)");
        return COIL_VK_ERR_SWAPCHAIN;
    }
    uint32_t frame = c->frame % COIL_VK_FRAMES;
    VkResult r = vkWaitForFences(c->device, 1, &c->fences[frame], VK_TRUE, UINT64_MAX);
    if (r != VK_SUCCESS) {
        set_err_vk("WaitForFences", r);
        return COIL_VK_ERR_PRESENT;
    }
    uint32_t idx = 0;
    r = vkAcquireNextImageKHR(c->device, c->swapchain, UINT64_MAX, c->acquire[frame], VK_NULL_HANDLE, &idx);
    if (r == VK_ERROR_OUT_OF_DATE_KHR) {
        int rc = create_swapchain(c);
        if (rc != COIL_VK_OK) {
            return rc;
        }
        r = vkAcquireNextImageKHR(c->device, c->swapchain, UINT64_MAX, c->acquire[frame], VK_NULL_HANDLE, &idx);
    }
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) {
        set_err_vk("AcquireNextImage", r);
        return COIL_VK_ERR_PRESENT;
    }
    vkResetCommandBuffer(c->cmd[frame], 0);
    VkCommandBufferBeginInfo bi = {0};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    r = vkBeginCommandBuffer(c->cmd[frame], &bi);
    if (r != VK_SUCCESS) {
        set_err_vk("BeginCommandBuffer", r);
        return COIL_VK_ERR_PRESENT;
    }
    *out_idx = idx;
    *out_frame = frame;
    c->frame = frame + 1;
    return COIL_VK_OK;
}

int64_t coil_vk_clear_present(int64_t handle, int64_t r, int64_t g, int64_t b, int64_t a) {
    CoilVkCtx *c = as_ctx(handle);
    if (!c) {
        return COIL_VK_ERR_INVALID;
    }
    uint32_t idx = 0;
    uint32_t frame = 0;
    int rc = acquire_begin(c, &idx, &frame);
    if (rc != COIL_VK_OK) {
        return rc;
    }
    VkImage img = c->images[idx];
    barrier_image(
        c->cmd[frame],
        img,
        VK_IMAGE_LAYOUT_UNDEFINED,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        0,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT
    );
    VkClearColorValue color;
    memset(&color, 0, sizeof(color));
    color.float32[0] = (float)clamp_u8(r) / 255.0f;
    color.float32[1] = (float)clamp_u8(g) / 255.0f;
    color.float32[2] = (float)clamp_u8(b) / 255.0f;
    color.float32[3] = (float)clamp_u8(a) / 255.0f;
    VkImageSubresourceRange range = {0};
    range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    range.levelCount = 1;
    range.layerCount = 1;
    vkCmdClearColorImage(c->cmd[frame], img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1, &range);
    barrier_image(
        c->cmd[frame],
        img,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        0,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT
    );
    VkResult vr = vkEndCommandBuffer(c->cmd[frame]);
    if (vr != VK_SUCCESS) {
        set_err_vk("EndCommandBuffer", vr);
        return COIL_VK_ERR_PRESENT;
    }
    return present_image(c, idx, frame, VK_PIPELINE_STAGE_TRANSFER_BIT);
}

int64_t coil_vk_rgba_begin(int64_t handle, int64_t w, int64_t h) {
    CoilVkCtx *c = as_ctx(handle);
    if (!c) {
        return COIL_VK_ERR_INVALID;
    }
    size_t need = 0;
    if (!rgba_need(w, h, &need)) {
        set_err("invalid rgba size");
        return COIL_VK_ERR_INVALID;
    }
    if (c->stage_cap < need) {
        uint8_t *next = (uint8_t *)realloc(c->stage, need);
        if (!next) {
            set_err("oom");
            return COIL_VK_ERR_PRESENT;
        }
        c->stage = next;
        c->stage_cap = need;
    }
    c->stage_len = 0;
    c->stage_w = (int)w;
    c->stage_h = (int)h;
    return COIL_VK_OK;
}

int64_t coil_vk_rgba_push(int64_t handle, int64_t r, int64_t g, int64_t b, int64_t a) {
    CoilVkCtx *c = as_ctx(handle);
    if (!c || !c->stage) {
        set_err("rgba not begun");
        return COIL_VK_ERR_INVALID;
    }
    if (c->stage_len + 4 > (size_t)c->stage_w * (size_t)c->stage_h * 4u) {
        set_err("rgba overflow");
        return COIL_VK_ERR_INVALID;
    }
    c->stage[c->stage_len++] = (uint8_t)clamp_u8(r);
    c->stage[c->stage_len++] = (uint8_t)clamp_u8(g);
    c->stage[c->stage_len++] = (uint8_t)clamp_u8(b);
    c->stage[c->stage_len++] = (uint8_t)clamp_u8(a);
    return COIL_VK_OK;
}

int64_t coil_vk_rgba_push_n(int64_t handle, const int64_t *channels, int64_t n) {
    CoilVkCtx *c = as_ctx(handle);
    if (!c || !c->stage) {
        set_err("rgba not begun");
        return COIL_VK_ERR_INVALID;
    }
    if (!channels || n < 0) {
        set_err("invalid rgba buffer");
        return COIL_VK_ERR_INVALID;
    }
    if (c->stage_len + (size_t)n > (size_t)c->stage_w * (size_t)c->stage_h * 4u) {
        set_err("rgba overflow");
        return COIL_VK_ERR_INVALID;
    }
    for (int64_t i = 0; i < n; i++) {
        c->stage[c->stage_len++] = (uint8_t)clamp_u8(channels[i]);
    }
    return COIL_VK_OK;
}

static void pack_rgba_row(uint8_t *dst, const uint8_t *src, uint32_t copy_w, int swizzle_bgra) {
    for (uint32_t x = 0; x < copy_w; x++) {
        const uint8_t *s = src + (size_t)x * 4u;
        uint8_t *p = dst + (size_t)x * 4u;
        if (swizzle_bgra) {
            p[0] = s[2];
            p[1] = s[1];
            p[2] = s[0];
            p[3] = s[3];
        } else {
            memcpy(p, s, 4);
        }
    }
}

static int present_rgba_bytes(CoilVkCtx *c, const uint8_t *pixels, uint32_t w, uint32_t h) {
    size_t bytes = (size_t)w * (size_t)h * 4u;
    int rc = ensure_staging(c, bytes ? bytes : 4);
    if (rc != COIL_VK_OK) {
        return rc;
    }

    int use_blit = c->can_blit;
    if (use_blit) {
        rc = ensure_tex(c, w, h);
        if (rc != COIL_VK_OK) {
            use_blit = 0;
        }
    }

    uint8_t *dst = (uint8_t *)c->staging_map;
    if (use_blit) {
        memcpy(dst, pixels, bytes);
    } else {
        uint32_t copy_w = w;
        uint32_t copy_h = h;
        if (copy_w > c->extent.width) {
            copy_w = c->extent.width;
        }
        if (copy_h > c->extent.height) {
            copy_h = c->extent.height;
        }
        int bgra = c->format == VK_FORMAT_B8G8R8A8_UNORM || c->format == VK_FORMAT_B8G8R8A8_SRGB;
        for (uint32_t y = 0; y < copy_h; y++) {
            pack_rgba_row(dst + (size_t)y * copy_w * 4u, pixels + (size_t)y * w * 4u, copy_w, bgra);
        }
    }

    uint32_t idx = 0;
    uint32_t frame = 0;
    rc = acquire_begin(c, &idx, &frame);
    if (rc != COIL_VK_OK) {
        return rc;
    }
    VkImage swap = c->images[idx];
    VkCommandBuffer cmd = c->cmd[frame];

    if (use_blit) {
        barrier_image(
            cmd,
            c->tex,
            VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            0,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT
        );
        VkBufferImageCopy region = {0};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent.width = w;
        region.imageExtent.height = h;
        region.imageExtent.depth = 1;
        vkCmdCopyBufferToImage(cmd, c->staging, c->tex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        barrier_image(
            cmd,
            c->tex,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_ACCESS_TRANSFER_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT
        );
        barrier_image(
            cmd,
            swap,
            VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            0,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT
        );
        VkImageBlit blit = {0};
        blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blit.srcSubresource.layerCount = 1;
        blit.srcOffsets[1].x = (int32_t)w;
        blit.srcOffsets[1].y = (int32_t)h;
        blit.srcOffsets[1].z = 1;
        blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blit.dstSubresource.layerCount = 1;
        blit.dstOffsets[1].x = (int32_t)c->extent.width;
        blit.dstOffsets[1].y = (int32_t)c->extent.height;
        blit.dstOffsets[1].z = 1;
        vkCmdBlitImage(
            cmd,
            c->tex,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            swap,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            1,
            &blit,
            c->blit_filter
        );
        barrier_image(
            cmd,
            swap,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            0,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT
        );
    } else {
        uint32_t copy_w = w;
        uint32_t copy_h = h;
        if (copy_w > c->extent.width) {
            copy_w = c->extent.width;
        }
        if (copy_h > c->extent.height) {
            copy_h = c->extent.height;
        }
        barrier_image(
            cmd,
            swap,
            VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            0,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT
        );
        if (copy_w < c->extent.width || copy_h < c->extent.height) {
            VkClearColorValue color;
            memset(&color, 0, sizeof(color));
            VkImageSubresourceRange range = {0};
            range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            range.levelCount = 1;
            range.layerCount = 1;
            vkCmdClearColorImage(cmd, swap, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1, &range);
        }
        VkBufferImageCopy region = {0};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent.width = copy_w;
        region.imageExtent.height = copy_h;
        region.imageExtent.depth = 1;
        vkCmdCopyBufferToImage(cmd, c->staging, swap, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        barrier_image(
            cmd,
            swap,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            0,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT
        );
    }

    VkResult vr = vkEndCommandBuffer(cmd);
    if (vr != VK_SUCCESS) {
        set_err_vk("EndCommandBuffer", vr);
        return COIL_VK_ERR_PRESENT;
    }
    return present_image(c, idx, frame, VK_PIPELINE_STAGE_TRANSFER_BIT);
}

int64_t coil_vk_rgba_finish(int64_t handle) {
    CoilVkCtx *c = as_ctx(handle);
    if (!c || !c->stage) {
        set_err("rgba not begun");
        return COIL_VK_ERR_INVALID;
    }
    size_t need = (size_t)c->stage_w * (size_t)c->stage_h * 4u;
    if (c->stage_len < need) {
        set_err("rgba incomplete");
        return COIL_VK_ERR_INVALID;
    }
    return present_rgba_bytes(c, c->stage, (uint32_t)c->stage_w, (uint32_t)c->stage_h);
}

int64_t coil_vk_present_rgba(int64_t handle, const int64_t *pixels, int64_t n, int64_t w, int64_t h) {
    size_t need = 0;
    if (!pixels || !rgba_need(w, h, &need) || n < (int64_t)need) {
        set_err("invalid rgba buffer");
        return COIL_VK_ERR_INVALID;
    }
    int64_t rc = coil_vk_rgba_begin(handle, w, h);
    if (rc != COIL_VK_OK) {
        return rc;
    }
    rc = coil_vk_rgba_push_n(handle, pixels, (int64_t)need);
    if (rc != COIL_VK_OK) {
        return rc;
    }
    return coil_vk_rgba_finish(handle);
}

static int draw_prim(CoilVkCtx *c, VkPipeline pipe, const float *color4) {
    if (!c->pipe_tri || !c->framebuffers || !c->fb_count) {
        set_err("graphics pipeline not ready");
        return COIL_VK_ERR_PRESENT;
    }
    uint32_t idx = 0;
    uint32_t frame = 0;
    int rc = acquire_begin(c, &idx, &frame);
    if (rc != COIL_VK_OK) {
        return rc;
    }
    if (idx >= c->fb_count) {
        set_err("swapchain image index");
        return COIL_VK_ERR_PRESENT;
    }
    VkCommandBuffer cmd = c->cmd[frame];
    VkClearValue clear;
    memset(&clear, 0, sizeof(clear));
    clear.color.float32[0] = 0.06f;
    clear.color.float32[1] = 0.07f;
    clear.color.float32[2] = 0.10f;
    clear.color.float32[3] = 1.0f;
    VkRenderPassBeginInfo rp = {0};
    rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rp.renderPass = c->render_pass;
    rp.framebuffer = c->framebuffers[idx];
    rp.renderArea.extent = c->extent;
    rp.clearValueCount = 1;
    rp.pClearValues = &clear;
    vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp = {0};
    vp.width = (float)c->extent.width;
    vp.height = (float)c->extent.height;
    vp.minDepth = 0.0f;
    vp.maxDepth = 1.0f;
    VkRect2D scissor = {0};
    scissor.extent = c->extent;
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    if (color4) {
        vkCmdPushConstants(cmd, c->pipe_layout, VK_SHADER_STAGE_VERTEX_BIT, 0, 16, color4);
    }
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRenderPass(cmd);
    VkResult vr = vkEndCommandBuffer(cmd);
    if (vr != VK_SUCCESS) {
        set_err_vk("EndCommandBuffer", vr);
        return COIL_VK_ERR_PRESENT;
    }
    return present_image(c, idx, frame, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
}

int64_t coil_vk_draw_triangle(int64_t handle) {
    CoilVkCtx *c = as_ctx(handle);
    if (!c) {
        return COIL_VK_ERR_INVALID;
    }
    return draw_prim(c, c->pipe_tri, NULL);
}

int64_t coil_vk_draw_quad(int64_t handle, int64_t r, int64_t g, int64_t b, int64_t a) {
    CoilVkCtx *c = as_ctx(handle);
    if (!c) {
        return COIL_VK_ERR_INVALID;
    }
    float color[4] = {
        (float)clamp_u8(r) / 255.0f,
        (float)clamp_u8(g) / 255.0f,
        (float)clamp_u8(b) / 255.0f,
        (float)clamp_u8(a) / 255.0f,
    };
    return draw_prim(c, c->pipe_quad, color);
}
