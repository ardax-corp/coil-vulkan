// coil-vulkan C ABI — thin present path. Not HostInvoke. Not a full binding.
#pragma once

#include <stdint.h>

#define COIL_VK_OK 0
#define COIL_VK_ERR_INIT (-1)
#define COIL_VK_ERR_INSTANCE (-2)
#define COIL_VK_ERR_DEVICE (-3)
#define COIL_VK_ERR_SURFACE (-4)
#define COIL_VK_ERR_SWAPCHAIN (-5)
#define COIL_VK_ERR_PRESENT (-6)
#define COIL_VK_ERR_INVALID (-7)
#define COIL_VK_ERR_UNAVAILABLE (-8)

int64_t coil_vk_init(void);
void coil_vk_shutdown(void);
char *coil_vk_last_error(void);
int64_t coil_vk_available(void);

int64_t coil_vk_context_from_sdl(int64_t sdl_win);
void coil_vk_context_free(int64_t ctx);
int64_t coil_vk_width(int64_t ctx);
int64_t coil_vk_height(int64_t ctx);
int64_t coil_vk_clear_present(int64_t ctx, int64_t r, int64_t g, int64_t b, int64_t a);
int64_t coil_vk_rgba_begin(int64_t ctx, int64_t w, int64_t h);
int64_t coil_vk_rgba_push(int64_t ctx, int64_t r, int64_t g, int64_t b, int64_t a);
int64_t coil_vk_rgba_push_n(int64_t ctx, const int64_t *channels, int64_t n);
int64_t coil_vk_rgba_finish(int64_t ctx);
int64_t coil_vk_draw_triangle(int64_t ctx);
int64_t coil_vk_draw_quad(int64_t ctx, int64_t r, int64_t g, int64_t b, int64_t a);
int64_t coil_vk_present_rgba(int64_t ctx, const int64_t *pixels, int64_t n, int64_t w, int64_t h);
int64_t coil_vk_set_present_mode(int64_t ctx, int64_t mode);
int64_t coil_vk_set_vsync(int64_t ctx, int64_t enabled);
int64_t coil_vk_present_mode(int64_t ctx);
