#include <stdio.h>
#include <stdint.h>

#include "vk_logic.h"

static int g_fails;

static void expect(int cond, const char *msg) {
    if (!cond) {
        fprintf(stderr, "fail: %s\n", msg);
        g_fails++;
    }
}

int main(void) {
    uint32_t w = 99;
    uint32_t h = 99;

    expect(coil_vk_choose_extent(0, 0, 1, 1, 4096, 4096, 800, 600, &w, &h) == -5, "0x0 current rejects");
    expect(w == 0 && h == 0, "0x0 writes zeros");

    expect(coil_vk_choose_extent(800, 600, 1, 1, 4096, 4096, 1, 1, &w, &h) == 0, "fixed extent ok");
    expect(w == 800 && h == 600, "fixed extent values");

    expect(
        coil_vk_choose_extent(COIL_VK_EXTENT_UNSPECIFIED, COIL_VK_EXTENT_UNSPECIFIED, 1, 1, 4096, 4096, 640, 480, &w, &h) ==
            0,
        "window extent ok"
    );
    expect(w == 640 && h == 480, "window extent values");

    expect(
        coil_vk_choose_extent(COIL_VK_EXTENT_UNSPECIFIED, COIL_VK_EXTENT_UNSPECIFIED, 1, 1, 4096, 4096, 0, 0, &w, &h) == 0,
        "unspecified 0 window clamps to min"
    );
    expect(w == 1 && h == 1, "min clamp");

    expect(
        coil_vk_choose_extent(COIL_VK_EXTENT_UNSPECIFIED, COIL_VK_EXTENT_UNSPECIFIED, 0, 0, 0, 0, 0, 0, &w, &h) == -5,
        "unspecified 0 with min 0 rejects"
    );

    expect(coil_vk_choose_extent(1920, 0, 1, 1, 4096, 4096, 1920, 1080, &w, &h) == -5, "zero height rejects");

    {
        int fifo_only[] = {COIL_VK_PRESENT_FIFO};
        int imm_fifo[] = {COIL_VK_PRESENT_IMMEDIATE, COIL_VK_PRESENT_FIFO};
        int box_fifo[] = {COIL_VK_PRESENT_MAILBOX, COIL_VK_PRESENT_FIFO};
        int all[] = {COIL_VK_PRESENT_IMMEDIATE, COIL_VK_PRESENT_MAILBOX, COIL_VK_PRESENT_FIFO};
        expect(coil_vk_pick_present_mode(fifo_only, 1, COIL_VK_WANT_NO_VSYNC) == COIL_VK_PRESENT_FIFO, "vsync off fifo only");
        expect(coil_vk_pick_present_mode(imm_fifo, 2, COIL_VK_WANT_NO_VSYNC) == COIL_VK_PRESENT_IMMEDIATE, "vsync off immediate");
        expect(coil_vk_pick_present_mode(box_fifo, 2, COIL_VK_WANT_NO_VSYNC) == COIL_VK_PRESENT_MAILBOX, "vsync off mailbox");
        expect(coil_vk_pick_present_mode(all, 3, COIL_VK_WANT_VSYNC) == COIL_VK_PRESENT_FIFO, "vsync on fifo");
        expect(coil_vk_pick_present_mode(all, 3, COIL_VK_WANT_DEFAULT) == COIL_VK_PRESENT_MAILBOX, "default mailbox");
        expect(coil_vk_pick_present_mode(imm_fifo, 2, COIL_VK_WANT_MAILBOX) == COIL_VK_PRESENT_FIFO, "mailbox falls to fifo");
        expect(coil_vk_pick_present_mode(NULL, 0, COIL_VK_WANT_DEFAULT) == COIL_VK_PRESENT_FIFO, "empty modes fifo");
    }

    /* Current policy: reset only before submit; restore fence if submit fails. */
    expect(!coil_vk_model_next_wait_hangs(0, 0, 1, 1, 1), "acquire fail after wait");
    expect(!coil_vk_model_next_wait_hangs(0, 1, 0, 1, 1), "begin fail after acquire");
    expect(!coil_vk_model_next_wait_hangs(0, 1, 1, 0, 1), "submit fail restores fence");
    expect(!coil_vk_model_next_wait_hangs(0, 1, 1, 1, 1), "happy path");

    /* Old policy: reset immediately after wait. */
    expect(coil_vk_model_next_wait_hangs(1, 0, 1, 1, 0), "old: acquire fail hangs");
    expect(coil_vk_model_next_wait_hangs(1, 1, 0, 1, 0), "old: begin fail hangs");
    expect(coil_vk_model_next_wait_hangs(1, 1, 1, 0, 0), "old: submit fail hangs");

    if (g_fails) {
        fprintf(stderr, "%d unit check(s) failed\n", g_fails);
        return 1;
    }
    printf("unit ok\n");
    return 0;
}
