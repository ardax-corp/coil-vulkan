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

static int mode_available(const int *modes, int n, int mode) {
    int i;
    if (!modes || n <= 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (modes[i] == mode) {
            return 1;
        }
    }
    return 0;
}

static int first_of(const int *modes, int n, const int *pref, int pref_n) {
    int i;
    for (i = 0; i < pref_n; i++) {
        if (mode_available(modes, n, pref[i])) {
            return pref[i];
        }
    }
    if (mode_available(modes, n, COIL_VK_PRESENT_FIFO)) {
        return COIL_VK_PRESENT_FIFO;
    }
    if (modes && n > 0) {
        return modes[0];
    }
    return COIL_VK_PRESENT_FIFO;
}

int coil_vk_pick_present_mode(const int *modes, int n, int want) {
    int pref[3];
    int pref_n = 0;
    if (want == COIL_VK_WANT_VSYNC || want == COIL_VK_WANT_FIFO) {
        pref[pref_n++] = COIL_VK_PRESENT_FIFO;
    } else if (want == COIL_VK_WANT_NO_VSYNC) {
        pref[pref_n++] = COIL_VK_PRESENT_IMMEDIATE;
        pref[pref_n++] = COIL_VK_PRESENT_MAILBOX;
        pref[pref_n++] = COIL_VK_PRESENT_FIFO;
    } else if (want == COIL_VK_WANT_IMMEDIATE) {
        pref[pref_n++] = COIL_VK_PRESENT_IMMEDIATE;
        pref[pref_n++] = COIL_VK_PRESENT_FIFO;
    } else if (want == COIL_VK_WANT_MAILBOX) {
        pref[pref_n++] = COIL_VK_PRESENT_MAILBOX;
        pref[pref_n++] = COIL_VK_PRESENT_FIFO;
    } else {
        pref[pref_n++] = COIL_VK_PRESENT_MAILBOX;
        pref[pref_n++] = COIL_VK_PRESENT_FIFO;
    }
    return first_of(modes, n, pref, pref_n);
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
