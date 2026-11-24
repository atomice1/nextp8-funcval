/* Test Suite: Overlay Control and VRAM
 * Tests overlay buffer management and transparency control
 *
 * Copyright (C) 2026 Chris January
 */

#include <stdbool.h>
#include <stdint.h>
#include "nextp8.h"
#include "funcval.h"
#include "funcval_tb.h"
#include "mmio.h"

#define PALETTE_BACK_BASE  0xc08000
#define PALETTE_FRONT_BASE 0xc08010

#define COLOR_RED_IDX   8
#define COLOR_GREEN_IDX 11
#define COLOR_BLUE_IDX  12
#define COLOR_WHITE_IDX 7

#define COLOR_RED_RGB   0x0F04
#define COLOR_GREEN_RGB 0x00E3
#define COLOR_BLUE_RGB  0x02AF
#define COLOR_WHITE_RGB 0x0FFE

static const uint8_t bar_colors[4] = {
    COLOR_RED_IDX,
    COLOR_GREEN_IDX,
    COLOR_BLUE_IDX,
    COLOR_WHITE_IDX
};

static uint16_t expected_rgb_for_index(uint8_t idx)
{
    switch (idx) {
    case COLOR_RED_IDX:
        return COLOR_RED_RGB;
    case COLOR_GREEN_IDX:
        return COLOR_GREEN_RGB;
    case COLOR_BLUE_IDX:
        return COLOR_BLUE_RGB;
    case COLOR_WHITE_IDX:
        return COLOR_WHITE_RGB;
    default:
        return 0x0000;
    }
}

static void overlay_set_control(uint8_t key_color, bool enable)
{
    MMIO_REG8(_OVERLAY_CONTROL) = (enable ? _OVERLAY_ENABLE_BIT : 0) | (key_color & _OVERLAY_TRANSPARENT_MASK);
}

static uint16_t read_vga_pixel(uint16_t x, uint16_t y)
{
    volatile uint16_t *fb = (volatile uint16_t *)FUNCVAL_VGA_FB;
    return fb[y * 128 + x];
}

static void clear_buffer(uint8_t *buf)
{
    for (int i = 0; i < _FRAME_BUFFER_SIZE; i++) {
        buf[i] = 0x00;
    }
}

static void draw_horizontal_bars(uint8_t *buf)
{
    for (int bar = 0; bar < 4; bar++) {
        uint8_t color = bar_colors[bar];
        uint8_t color_byte = (uint8_t)((color << 4) | color);
        int y_start = bar * 32;
        int y_end = y_start + 32;
        for (int y = y_start; y < y_end; y++) {
            uint8_t *row = buf + (y * 64);
            for (int i = 0; i < 64; i++) {
                row[i] = color_byte;
            }
        }
    }
}

/* Draw four vertical bars on the screen layer. They are drawn in the screen
 * library's off-screen buffer, which screen_flip() copies to the back buffer
 * at every flip, so they stay on screen while test output is printed. */
static void draw_screen_vertical_bars(void)
{
    screen_clear();
    for (int bar = 0; bar < 4; bar++) {
        screen_fill_rect(bar * 32, 0, 32, 128, bar_colors[bar]);
    }
}

/* Show an overlay: draw it in the overlay back buffer, flip, then draw it
 * again in the new overlay back buffer, so that both overlay buffers hold it
 * and it is retained whenever the screen is flipped. The screen layer (the
 * off-screen buffer) is flipped along with it. Returns once the VGA model
 * has captured a complete frame. */
static void show_overlay(void (*draw)(uint8_t *buf))
{
    for (int pass = 0; pass < 2; pass++) {
        clear_buffer((uint8_t *)_OVERLAY_BACK_BUFFER_BASE);
        if (draw)
            draw((uint8_t *)_OVERLAY_BACK_BUFFER_BASE);
        screen_flip();
    }

    /* screen_flip() returns the moment vsync N fires (VFRONT toggles).
     * The VGA model hasn't captured the new frame yet at that instant.
     * First wait_vsync() consumes vsync N; second waits for vsync N+1
     * at which point the model has captured a complete new frame. */
    wait_vsync();
    wait_vsync();
}

/* Interactive questions are drawn in the overlay, since the opaque overlay
 * bars would hide them on the screen layer. They are drawn at the bottom of
 * the screen, over the white bar, in dark blue (an opaque colour in every
 * scenario), without a background so the bar shows around the text. */
#define PROMPT_COLOUR       1
#define PROMPT_LINE_CHARS   31   /* < 32 so the cursor never wraps or scrolls */
#define PROMPT_LINE_HEIGHT  6

static const char prompt_keys[] = "Press Z if correct, X if not";
static void (*prompt_draw)(uint8_t *buf);
static const char *prompt_question;

/* Lay out the question and then the key prompt as screen lines, starting at
 * pixel row top: each is reflowed (runs of spaces and line breaks become one
 * space) and word-wrapped to PROMPT_LINE_CHARS characters. Draws the lines
 * if draw is set. Returns the number of lines. */
static unsigned layout_prompt(bool draw, uint16_t top)
{
    const char *texts[2] = { prompt_question, prompt_keys };
    unsigned row = 0;

    for (int t = 0; t < 2; t++) {
        char text[128];
        unsigned len = 0;

        /* Reflow */
        for (const char *p = texts[t]; *p && len < sizeof(text) - 1; p++) {
            char c = (*p == '\n') ? ' ' : *p;
            if (c == ' ' && (len == 0 || text[len - 1] == ' '))
                continue;
            text[len++] = c;
        }
        while (len > 0 && text[len - 1] == ' ')
            len--;

        /* Word-wrap */
        const char *p = text;
        while (len > 0) {
            unsigned chunk = len;
            if (chunk > PROMPT_LINE_CHARS) {
                /* Break at the last space that fits, if there is one */
                chunk = PROMPT_LINE_CHARS;
                while (chunk > 0 && p[chunk] != ' ')
                    chunk--;
                if (chunk == 0)
                    chunk = PROMPT_LINE_CHARS;
            }
            if (draw) {
                screen_cursor_x = 0;
                screen_cursor_y = top + row * PROMPT_LINE_HEIGHT;
                for (unsigned i = 0; i < chunk; i++)
                    screen_putchar(p[i]);
            }
            row++;
            p += chunk;
            len -= chunk;
            if (len > 0 && *p == ' ') {
                p++;
                len--;
            }
        }
    }
    return row;
}

/* Overlay draw function: the scenario's overlay plus the prompt */
static void draw_overlay_with_prompt(uint8_t *buf)
{
    uint16_t cursor_x = screen_cursor_x, cursor_y = screen_cursor_y;

    if (prompt_draw)
        prompt_draw(buf);

    screen_set_draw_buffer(buf);
    screen_text_colour = PROMPT_COLOUR;
    layout_prompt(true, 128 - layout_prompt(false, 0) * PROMPT_LINE_HEIGHT);
    screen_text_colour = 15;
    screen_set_draw_buffer(NULL);

    screen_cursor_x = cursor_x;
    screen_cursor_y = cursor_y;
}

/* Ask whether an interactive check passed, showing the question in both
 * overlay buffers along with the overlay drawn by draw. The question goes to
 * the UART too, but not to the screen layer, which shows through the
 * overlay's transparent colour. */
static int ask_overlay_pass_fail(void (*draw)(uint8_t *buf), const char *question)
{
    uart_puts(question);
    uart_print_crlf();
    uart_puts("  ");
    uart_puts(prompt_keys);
    uart_print_crlf();

    prompt_draw = draw;
    prompt_question = question;
    show_overlay(draw_overlay_with_prompt);

    return wait_pass_fail();
}

static int verify_pixel(uint16_t x, uint16_t y, uint16_t expected)
{
    uint16_t got = read_vga_pixel(x, y);
    if (got != expected) {
        test_puts("    Pixel mismatch at (");
        test_print_hex_word(x);
        test_puts(", ");
        test_print_hex_word(y);
        test_puts("): expected 0x");
        test_print_hex_word(expected);
        test_puts(", got 0x");
        test_print_hex_word(got);
        test_print_crlf();
        return 1;
    }
    return 0;
}

/* Scenario 1: Overlay VRAM separate from screen VRAM */
static int test_overlay_buffer_isolation(void)
{
    test_puts("  Scenario 1: buffer isolation... ");

    volatile uint16_t *screen_back = (volatile uint16_t *)_BACK_BUFFER_BASE;
    volatile uint16_t *overlay_back = (volatile uint16_t *)_OVERLAY_BACK_BUFFER_BASE;

    screen_back[0] = 0x1111;
    overlay_back[0] = 0x2222;

    if (screen_back[0] != 0x1111 || overlay_back[0] != 0x2222) {
        test_puts("FAIL");
        test_print_crlf();
        return TEST_FAIL;
    }

    test_puts("PASS");
    test_print_crlf();
    return TEST_PASS;
}

/* Scenario 2: Horizontal bars in overlay back buffer are visible after flip */
static int test_overlay_horizontal_bars(void)
{
    test_puts("  Scenario 2: overlay horizontal bars... ");
    test_print_crlf();

    screen_clear();
    overlay_set_control(0, true);
    show_overlay(draw_horizontal_bars);

    if (platform_has_testbench) {
        int errors = 0;
        errors += verify_pixel(64, 16, expected_rgb_for_index(COLOR_RED_IDX));
        errors += verify_pixel(64, 48, expected_rgb_for_index(COLOR_GREEN_IDX));
        errors += verify_pixel(64, 80, expected_rgb_for_index(COLOR_BLUE_IDX));
        errors += verify_pixel(64, 112, expected_rgb_for_index(COLOR_WHITE_IDX));
        if (errors > 0) {
            test_puts("  FAIL");
            test_print_crlf();
            return TEST_FAIL;
        }
    }
    if (platform_is_interactive) {
        if (ask_overlay_pass_fail(draw_horizontal_bars, "  Does the display show 4 horizontal bars:\n  red, green, blue, white (top to bottom)?") != TEST_PASS)
            return TEST_FAIL;
    }

    test_puts("  PASS");
    test_print_crlf();
    return TEST_PASS;
}

/* Scenario 3: Overlay key color is transparent over screen bars */
static int test_overlay_key_transparency(void)
{
    test_puts("  Scenario 3: overlay key transparency... ");
    test_print_crlf();

    draw_screen_vertical_bars();
    overlay_set_control(COLOR_GREEN_IDX, true);
    show_overlay(draw_horizontal_bars);

    if (platform_has_testbench) {
        int errors = 0;

        errors += verify_pixel(16, 16, expected_rgb_for_index(COLOR_RED_IDX));
        errors += verify_pixel(48, 16, expected_rgb_for_index(COLOR_RED_IDX));
        errors += verify_pixel(80, 16, expected_rgb_for_index(COLOR_RED_IDX));
        errors += verify_pixel(112, 16, expected_rgb_for_index(COLOR_RED_IDX));

        errors += verify_pixel(16, 48, expected_rgb_for_index(COLOR_RED_IDX));
        errors += verify_pixel(48, 48, expected_rgb_for_index(COLOR_GREEN_IDX));
        errors += verify_pixel(80, 48, expected_rgb_for_index(COLOR_BLUE_IDX));
        errors += verify_pixel(112, 48, expected_rgb_for_index(COLOR_WHITE_IDX));

        errors += verify_pixel(16, 80, expected_rgb_for_index(COLOR_BLUE_IDX));
        errors += verify_pixel(48, 80, expected_rgb_for_index(COLOR_BLUE_IDX));
        errors += verify_pixel(80, 80, expected_rgb_for_index(COLOR_BLUE_IDX));
        errors += verify_pixel(112, 80, expected_rgb_for_index(COLOR_BLUE_IDX));

        if (errors > 0) {
            test_puts("  FAIL");
            test_print_crlf();
            return TEST_FAIL;
        }
    }
    if (platform_is_interactive) {
        if (ask_overlay_pass_fail(draw_horizontal_bars, "  Is the green overlay bar transparent, showing\n  the vertical red/green/blue/white bars beneath?") != TEST_PASS)
            return TEST_FAIL;
    }

    test_puts("  PASS");
    test_print_crlf();
    return TEST_PASS;
}

/* Scenario 4: Overlay bars ignore back palette changes */
static int test_overlay_palette_independence(void)
{
    test_puts("  Scenario 4: overlay ignores back palette... ");
    test_print_crlf();

    screen_clear();
    overlay_set_control(0, true);

    /* Change the screen palette (both the back and front copies, so the
     * change holds whichever buffer is displayed) */
    volatile uint8_t *palette_back = (volatile uint8_t *)PALETTE_BACK_BASE;
    volatile uint8_t *palette_front = (volatile uint8_t *)PALETTE_FRONT_BASE;
    static const uint8_t new_colour[4] = { 0, 1, 2, 3 };
    for (int i = 0; i < 4; i++) {
        palette_back[bar_colors[i]] = new_colour[i];
        palette_front[bar_colors[i]] = new_colour[i];
    }

    show_overlay(draw_horizontal_bars);

    if (platform_has_testbench) {
        int errors = 0;
        errors += verify_pixel(64, 16, expected_rgb_for_index(COLOR_RED_IDX));
        errors += verify_pixel(64, 48, expected_rgb_for_index(COLOR_GREEN_IDX));
        errors += verify_pixel(64, 80, expected_rgb_for_index(COLOR_BLUE_IDX));
        errors += verify_pixel(64, 112, expected_rgb_for_index(COLOR_WHITE_IDX));
        if (errors > 0) {
            test_puts("  FAIL");
            test_print_crlf();
            return TEST_FAIL;
        }
    }
    if (platform_is_interactive) {
        if (ask_overlay_pass_fail(draw_horizontal_bars, "  Are the overlay bars still red, green, blue,\n  white (top to bottom) after the palette change?") != TEST_PASS)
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
/* Every test case disables the overlay and restores the default display
 * state (palettes, overlay buffers) when it finishes, whether it passed or
 * not. */
TEST_SUITE_SETUP_CLEANUP(14_overlay, suite_setup, suite_cleanup,
           TEST_CASE_SETUP_CLEANUP(overlay_buffer_isolation, NULL, screen_reset_state),
           TEST_CASE_SETUP_CLEANUP(overlay_horizontal_bars, NULL, screen_reset_state),
           TEST_CASE_SETUP_CLEANUP(overlay_key_transparency, NULL, screen_reset_state),
           TEST_CASE_SETUP_CLEANUP(overlay_palette_independence, NULL, screen_reset_state));
