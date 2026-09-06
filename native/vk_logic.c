#include "vk_logic.h"

int coil_vk_choose_extent(
    uint32_t current_w,
    uint32_t current_h,
    uint32_t min_w,
    uint32_t min_h,
    uint32_t max_w,
    uint32_t max_h,
    int64_t win_w,
    int64_t win_h,
    uint32_t *out_w,
    uint32_t *out_h
) {
    uint32_t w;
    uint32_t h;
    if (current_w != COIL_VK_EXTENT_UNSPECIFIED) {
        w = current_w;
        h = current_h;
    } else {
        w = win_w < 1 ? 0u : (uint32_t)win_w;
        h = win_h < 1 ? 0u : (uint32_t)win_h;
        if (w < min_w) {
            w = min_w;
        }
        if (h < min_h) {
            h = min_h;
        }
        if (max_w && w > max_w) {
            w = max_w;
        }
        if (max_h && h > max_h) {
            h = max_h;
        }
    }
    if (out_w) {
        *out_w = w;
    }
    if (out_h) {
        *out_h = h;
    }
    if (w == 0 || h == 0) {
        return -5;
    }
    return 0;
}

int coil_vk_model_next_wait_hangs(
    int reset_after_wait,
    int acquire_ok,
    int begin_ok,
    int submit_ok,
    int restore_on_submit_fail
) {
    int signaled = 1;
    if (reset_after_wait) {
        signaled = 0;
    }
    if (!acquire_ok || !begin_ok) {
        return signaled ? 0 : 1;
    }
    if (!reset_after_wait) {
        signaled = 0;
    }
    if (!submit_ok) {
        if (restore_on_submit_fail) {
            signaled = 1;
        }
        return signaled ? 0 : 1;
    }
    return 0;
}
