#pragma once

#include <stdint.h>

#define COIL_VK_EXTENT_UNSPECIFIED 0xFFFFFFFFu

/* 0 on success; COIL_VK_ERR_SWAPCHAIN (-5) if the resolved extent is 0×0. */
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
);

/*
 * Model of the in-flight frame fence.
 * reset_after_wait=1 is the old hang: reset before acquire/begin/submit.
 * Current policy: reset_after_wait=0, restore_on_submit_fail=1.
 * Returns 1 if a later vkWaitForFences(..., UINT64_MAX) can deadlock.
 */
int coil_vk_model_next_wait_hangs(
    int reset_after_wait,
    int acquire_ok,
    int begin_ok,
    int submit_ok,
    int restore_on_submit_fail
);
