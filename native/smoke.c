#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vulkan.h"

static void fail(const char *msg) {
    char *err = coil_vk_last_error();
    fprintf(stderr, "%s: %s\n", msg, err ? err : "");
    free(err);
    exit(1);
}

int main(void) {
    if (coil_vk_init() != 0) {
        fail("init");
    }

    int64_t avail = coil_vk_available();
    printf("available=%lld\n", (long long)avail);
    if (!avail) {
        char *err = coil_vk_last_error();
        printf("skip: no vulkan icd/device (%s)\n", err ? err : "");
        free(err);
        if (coil_vk_context_from_sdl(0) != COIL_VK_ERR_INVALID) {
            fail("invalid window should fail");
        }
        coil_vk_shutdown();
        printf("ok\n");
        return 0;
    }

    if (coil_vk_context_from_sdl(0) != COIL_VK_ERR_INVALID) {
        fail("invalid window should fail");
    }
    if (coil_vk_clear_present(0, 0, 0, 0, 255) != COIL_VK_ERR_INVALID) {
        fail("clear 0");
    }
    if (coil_vk_width(0) != COIL_VK_ERR_INVALID) {
        fail("width 0");
    }
    if (coil_vk_draw_triangle(0) != COIL_VK_ERR_INVALID) {
        fail("draw_triangle 0");
    }
    if (coil_vk_draw_quad(0, 255, 0, 0, 255) != COIL_VK_ERR_INVALID) {
        fail("draw_quad 0");
    }
    if (coil_vk_rgba_begin(0, 4, 4) != COIL_VK_ERR_INVALID) {
        fail("rgba_begin 0");
    }
    if (coil_vk_rgba_finish(0) != COIL_VK_ERR_INVALID) {
        fail("rgba_finish 0");
    }
    if (coil_vk_present_rgba(0, NULL, 0, 4, 4) != COIL_VK_ERR_INVALID) {
        fail("present_rgba 0");
    }
    if (coil_vk_rgba_push_n(0, NULL, 0) != COIL_VK_ERR_INVALID) {
        fail("rgba_push_n 0");
    }
    if (coil_vk_set_present_mode(0, 2) != COIL_VK_ERR_INVALID) {
        fail("set_present_mode 0");
    }
    if (coil_vk_set_vsync(0, 0) != COIL_VK_ERR_INVALID) {
        fail("set_vsync 0");
    }
    if (coil_vk_present_mode(0) != COIL_VK_ERR_INVALID) {
        fail("present_mode 0");
    }

    coil_vk_shutdown();
    printf("ok\n");
    return 0;
}
