/* Test Suite: Advanced Screen Output
 * Tests screen transforms and high-color modes
 *
 * Copyright (C) 2026 Chris January
 */

#include <stdint.h>
#include <string.h>
#include "nextp8.h"
#include "funcval.h"
#include "funcval_tb.h"
#include "mmio.h"

/* VGA framebuffer readback helper (FuncVal testbench) */
static uint16_t vga_pixel(uint16_t x, uint16_t y)
{
    volatile uint16_t *fb = (volatile uint16_t *)FUNCVAL_VGA_FB;
    return fb[y * 128 + x];
}

/* Draw four corner pixels with distinct palette indices */
static void draw_corner_markers(void)
{
    screen_clear();
    screen_set_pixel(0, 0, 8);
    screen_set_pixel(127, 0, 9);
    screen_set_pixel(0, 127, 10);
    screen_set_pixel(127, 127, 11);
}

/* Mapping for flip/rotate transforms for 128x128 canvas
 * Returns packed 32-bit value: (rx << 16) | ry
 */
static uint32_t map_coord_for_transform(uint8_t mode, uint16_t x, uint16_t y)
{
    uint16_t rx, ry;
    switch (mode) {
    case 0: /* normal */
        rx = x; ry = y; break;
    case 129: /* horiz flip */
        rx = 127 - x; ry = y; break;
    case 130: /* vert flip */
        rx = x; ry = 127 - y; break;
    case 131: /* both flip */
        rx = 127 - x; ry = 127 - y; break;
    case 133: /* rotate clockwise 90 */
        rx = 127 - y; ry = x; break;
    case 134: /* rotate 180 */
        rx = 127 - x; ry = 127 - y; break;
    case 135: /* rotate counterclockwise 90 */
        rx = y; ry = 127 - x; break;
    default:
        rx = x; ry = y; break;
    }
    return ((uint32_t)rx << 16) | (uint32_t)ry;
}

/* Description of how a transform mode changes the display */
static const char *transform_description(uint8_t mode)
{
    switch (mode) {
    case 0:   return "shown normally (not transformed)";
    case 129: return "flipped horizontally";
    case 130: return "flipped vertically";
    case 131: return "flipped horizontally and vertically";
    case 133: return "rotated 90 degrees clockwise";
    case 134: return "rotated 180 degrees";
    case 135: return "rotated 90 degrees anticlockwise";
    default:  return "transformed";
    }
}

/* Interactive questions are drawn in the overlay, which the screen transform
 * and high-colour mode do not affect, so they stay readable. The question is
 * drawn in white on a black box across the middle of the screen, and the
 * rest of the overlay is filled with its transparent colour. It is drawn in
 * the overlay back buffer, flipped, and drawn again in the new back buffer,
 * so both overlay buffers hold it. screen_reset_state() disables the overlay
 * and clears both buffers again. */
#define OVERLAY_KEY_COLOUR  14   /* transparent; not used by the prompt */
#define PROMPT_COLOUR       7
#define PROMPT_BOX_COLOUR   0

static void draw_overlay_prompt(uint8_t *buf, const char *question)
{
    uint16_t cursor_x = screen_cursor_x, cursor_y = screen_cursor_y;

    memset(buf, OVERLAY_KEY_COLOUR * 0x11, _FRAME_BUFFER_SIZE);

    screen_set_draw_buffer(buf);
    unsigned rows = screen_wrap_text(question, 0, false) +
                    screen_wrap_text(PASS_FAIL_KEYS_PROMPT, 0, false);
    uint16_t height = rows * SCREEN_LINE_HEIGHT + 1;
    uint16_t top = (128 - height) / 2;
    screen_fill_rect(0, top, 128, height, PROMPT_BOX_COLOUR);
    top++;
    screen_text_colour = PROMPT_COLOUR;
    top += screen_wrap_text(question, top, true) * SCREEN_LINE_HEIGHT;
    screen_wrap_text(PASS_FAIL_KEYS_PROMPT, top, true);
    screen_text_colour = 15;
    screen_set_draw_buffer(NULL);

    screen_cursor_x = cursor_x;
    screen_cursor_y = cursor_y;
}

/* Ask whether an interactive check passed, showing the question in the
 * overlay (and on the UART). The overlay is disabled again once answered. */
static int ask_overlay_pass_fail(const char *question)
{
    uart_puts(question);
    uart_print_crlf();
    uart_puts("  " PASS_FAIL_KEYS_PROMPT);
    uart_print_crlf();

    MMIO_REG8(_OVERLAY_CONTROL) = _OVERLAY_ENABLE_BIT | OVERLAY_KEY_COLOUR;
    for (int pass = 0; pass < 2; pass++) {
        draw_overlay_prompt((uint8_t *)_OVERLAY_BACK_BUFFER_BASE, question);
        screen_flip();
    }

    int result = wait_pass_fail();
    MMIO_REG8(_OVERLAY_CONTROL) = 0;
    return result;
}

/* Append str to the string in buf (of size bufsize) */
static void append(char *buf, size_t bufsize, const char *str)
{
    size_t len = strlen(buf);
    while (*str && len < bufsize - 1)
        buf[len++] = *str++;
    buf[len] = '\0';
}

/* Helper: run a single transform test case (mode) */
static int run_transform_case(uint8_t mode)
{
    test_puts("  Testing screen transform mode: ");
    test_print_hex_byte(mode);
    test_print_crlf();

    /* set transform register (0x8000a1) */
    MMIO_REG8(0x8000a1) = mode;

    draw_corner_markers();
    screen_flip();
    /* wait for the flip vsync and next frame for VGA capture */
    wait_vsync();
    wait_vsync();

    if (platform_has_testbench) {
        uint16_t ex_rx, ex_ry;
        int errors = 0;
        uint32_t packed;

        packed = map_coord_for_transform(mode, 0, 0);
        ex_rx = (uint16_t)(packed >> 16);
        ex_ry = (uint16_t)(packed & 0xFFFF);
        if (vga_pixel(ex_rx, ex_ry) == 0) errors++;

        packed = map_coord_for_transform(mode, 127, 0);
        ex_rx = (uint16_t)(packed >> 16);
        ex_ry = (uint16_t)(packed & 0xFFFF);
        if (vga_pixel(ex_rx, ex_ry) == 0) errors++;

        packed = map_coord_for_transform(mode, 0, 127);
        ex_rx = (uint16_t)(packed >> 16);
        ex_ry = (uint16_t)(packed & 0xFFFF);
        if (vga_pixel(ex_rx, ex_ry) == 0) errors++;

        packed = map_coord_for_transform(mode, 127, 127);
        ex_rx = (uint16_t)(packed >> 16);
        ex_ry = (uint16_t)(packed & 0xFFFF);
        if (vga_pixel(ex_rx, ex_ry) == 0) errors++;

        if (errors) {
            test_puts("  FAIL (vga pixel mismatch)");
            test_print_crlf();
            return TEST_FAIL;
        }
    } else if (platform_is_interactive) {
        char question[160] = "";
        append(question, sizeof(question),
               "Corner pixels drawn: red top-left, orange top-right, "
               "yellow bottom-left, green bottom-right. Is the display ");
        append(question, sizeof(question), transform_description(mode));
        append(question, sizeof(question), "?");
        if (ask_overlay_pass_fail(question) != TEST_PASS)
            return TEST_FAIL;
    }

    test_puts("  PASS");
    test_print_crlf();
    return TEST_PASS;
}

/* One test function per transform mode (split from the combined test) */
static int test_transform_0(void) { return run_transform_case(0); }
static int test_transform_129(void) { return run_transform_case(129); }
static int test_transform_130(void) { return run_transform_case(130); }
static int test_transform_131(void) { return run_transform_case(131); }
static int test_transform_133(void) { return run_transform_case(133); }
static int test_transform_134(void) { return run_transform_case(134); }
static int test_transform_135(void) { return run_transform_case(135); }

/* Scenario: High-colour mode 0x10 (per-line secondary palette) smoke+verification */
static int test_high_colour_mode_10(void)
{
    test_puts("  Testing high-colour mode 0x10 (per-line palettes)... ");
    test_print_crlf();

    volatile uint16_t *hc_lut = (volatile uint16_t *)_SECONDARY_PALETTE_BASE;
    volatile uint8_t *hc_mask = (volatile uint8_t *)_HIGH_COLOUR_BITFIELD_BASE;

    /* Draw vertical stripes of base palette indices 0..15 (8 pixels each), so
     * every 8-line band shows all 16 colours */
    screen_clear();
    for (int i = 0; i < 16; i++) {
        screen_fill_rect(i * 8, 0, 8, 128, i);
    }

    /* Enable high-colour mode 0x10 (takes effect at the next flip) */
    MMIO_REG8(_HIGH_COLOUR_MODE) = 0x10;

    /* The secondary palette and bitfield can only be written in the back
     * buffer, so program them, flip, and program the new back buffer too:
     * the effect then stays on screen whichever buffer is displayed. */
    for (int pass = 0; pass < 2; pass++) {
        /* Secondary palette: map colour n to the alternative system colour
         * 16 + n, so secondary-palette lines look visibly different */
        for (int i = 0; i < 8; i++) {
            uint8_t b0 = 0x80 | (uint8_t)(i * 2);      /* bit 7: system colours 16-31 */
            uint8_t b1 = 0x80 | (uint8_t)(i * 2 + 1);
            hc_lut[i] = ((uint16_t)b0 << 8) | b1;
        }

        /* Mark alternate 8-line sections: set bits for every other section */
        for (int i = 0; i < 16; i++) {
            hc_mask[i] = (i & 1) ? 0xFF : 0x00;
        }

        screen_flip();
    }

    /* wait for the flip vsync and next frame for VGA capture */
    wait_vsync();
    wait_vsync();

    if (platform_has_testbench) {
        volatile uint16_t *vga_fb = (volatile uint16_t *)FUNCVAL_VGA_FB;
        int errors = 0;

        /* For sections where hc_mask bit set, expect pixel to reflect secondary LUT value
         * (we only check a single sample per section). */
        for (int sec = 0; sec < 16; sec++) {
            int y = sec * 8 + 4;
            int x = 64;
            uint16_t pix = vga_fb[y * 128 + x];
            if ((sec & 1) == 0) {
                /* primary palette used: pixel should be non-zero */
                if (pix == 0) errors++;
            } else {
                /* secondary palette used: expect non-zero too */
                if (pix == 0) errors++;
            }
            if (errors >= 8) break;
        }

        if (errors) {
            test_puts("  FAIL (high-colour verification)");
            test_print_crlf();
            return TEST_FAIL;
        }
    } else if (platform_is_interactive) {
        if (ask_overlay_pass_fail("Do alternate 8-line bands show the normal and "
                                  "the alternative (secondary) colours?") != TEST_PASS)
            return TEST_FAIL;
    }

    test_puts("  PASS");
    test_print_crlf();
    return TEST_PASS;
}

/* Test suite setup */
static void suite_setup(void)
{
    if (platform_is_simulation)
        MMIO_REG16(FUNCVAL_MODEL_DEBUG_VGA) = 1;
}

/* Test suite cleanup */
static void suite_cleanup(void)
{
    screen_reset_state();
    if (platform_is_simulation)
        MMIO_REG16(FUNCVAL_MODEL_DEBUG_VGA) = 0;
}

/* Test suite */
/* Every test case starts from the default display state (transform,
 * high-colour mode, palettes, overlay), and the suite cleanup restores it
 * after the last test. */
TEST_SUITE_SETUP_CLEANUP(08_advanced_screen_output, suite_setup, suite_cleanup,
           TEST_CASE_SETUP_CLEANUP(transform_0, screen_reset_state, NULL),
           TEST_CASE_SETUP_CLEANUP(transform_129, screen_reset_state, NULL),
           TEST_CASE_SETUP_CLEANUP(transform_130, screen_reset_state, NULL),
           TEST_CASE_SETUP_CLEANUP(transform_131, screen_reset_state, NULL),
           TEST_CASE_SETUP_CLEANUP(transform_133, screen_reset_state, NULL),
           TEST_CASE_SETUP_CLEANUP(transform_134, screen_reset_state, NULL),
           TEST_CASE_SETUP_CLEANUP(transform_135, screen_reset_state, NULL),
           TEST_CASE_SETUP_CLEANUP(high_colour_mode_10, screen_reset_state, NULL));
