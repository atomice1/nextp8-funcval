/* Test Suite: HID Input State
 * Interactive monitor showing the live state of the keyboard, joystick and
 * mouse inputs, for checking input hardware by hand:
 *
 * Keyboard
 *   - scancodes (USB HID) of the keys currently held (_KEYBOARD_MATRIX)
 *   - the last 5 key events (presses from _KEYBOARD_MATRIX_LATCHED, which is
 *     then cleared; releases from the change in _KEYBOARD_MATRIX)
 *   - whether the last key pressed/released was on the membrane (built-in)
 *     or PS/2 keyboard (_KEYBOARD_MATRIX bit 0: a membrane key is held)
 * Joysticks 0 and 1
 *   - directions and buttons currently held (_JOYSTICKn)
 *   - the last 5 events (presses from _JOYSTICKn_LATCHED, then cleared)
 * Mouse
 *   - current movement (change in the accumulators since the last frame),
 *     the last non-zero movement and the accumulated x, y, z values
 *   - buttons currently held (_MOUSE_BUTTONS)
 *   - the last 5 button events (presses from _MOUSE_BUTTONS_LATCHED)
 *
 * Press ESC (Break on the membrane keyboard) to exit. On non-interactive
 * platforms the display is refreshed a few times and the test passes.
 *
 * Copyright (C) 2026 Chris January
 */

#include <stdbool.h>
#include <stdint.h>
#include "nextp8.h"
#include "funcval.h"
#include "mmio.h"

#define SCANCODE_ESC        0x29
#define NUM_EVENTS          5
#define NON_INTERACTIVE_FRAMES 3

/* Screen text layout: 3x5 font, 4 x 6 pixel cells, 32 columns x 21 rows */
#define LINE_HEIGHT         6

/* --------------------------------------------------------------------------
 * Small text formatting helpers (the display is redrawn every frame, so it
 * is built with these rather than screen_puts("\n"), which sleeps 100 ms)
 * -------------------------------------------------------------------------- */

static char line_buf[40];
static unsigned line_len;

static void line_start(void)
{
    line_len = 0;
    line_buf[0] = '\0';
}

static void line_add(const char *s)
{
    while (*s && line_len < sizeof(line_buf) - 1)
        line_buf[line_len++] = *s++;
    line_buf[line_len] = '\0';
}

static void line_add_char(char c)
{
    char s[2] = { c, '\0' };
    line_add(s);
}

static void line_add_hex8(uint8_t v)
{
    static const char hex[] = "0123456789ABCDEF";
    line_add_char(hex[v >> 4]);
    line_add_char(hex[v & 0xf]);
}

static void line_add_signed(int32_t v)
{
    char digits[12];
    int n = 0;
    uint32_t u;

    line_add_char(v < 0 ? '-' : '+');
    u = (v < 0) ? (uint32_t)(-v) : (uint32_t)v;
    do {
        digits[n++] = (char)('0' + u % 10);
        u /= 10;
    } while (u && n < (int)sizeof(digits));
    while (n)
        line_add_char(digits[--n]);
}

/* Draw the built line on text row 'row' of the off-screen buffer */
static void line_draw(unsigned row)
{
    screen_cursor_x = 0;
    screen_cursor_y = row * LINE_HEIGHT;
    screen_puts(line_buf);
}

/* --------------------------------------------------------------------------
 * Event history: the last NUM_EVENTS press/release events of one device
 * -------------------------------------------------------------------------- */

struct event {
    bool press;
    uint8_t code;     /* scancode, or bit number for joystick/mouse */
    char source;      /* keyboard only: 'M' membrane, 'P' PS/2 */
};

struct event_history {
    struct event ev[NUM_EVENTS];   /* ev[0] is the most recent */
    unsigned count;
};

static void history_reset(struct event_history *h)
{
    h->count = 0;
}

static void history_add(struct event_history *h, bool press, uint8_t code, char source)
{
    for (int i = NUM_EVENTS - 1; i > 0; i--)
        h->ev[i] = h->ev[i - 1];
    h->ev[0].press = press;
    h->ev[0].code = code;
    h->ev[0].source = source;
    if (h->count < NUM_EVENTS)
        h->count++;
}

/* --------------------------------------------------------------------------
 * Input state
 * -------------------------------------------------------------------------- */

static const char joy_names[8] = { 'U', 'D', 'L', 'R', '1', '2', '6', '7' };
static const char mouse_button_names[8] = { 'L', 'R', 'M', '3', '4', '5', '6', '7' };

static uint8_t kbd_prev[32];
static struct event_history kbd_events;
static char kbd_last_source;      /* 'M', 'P' or 0 for none yet */

static uint8_t joy_prev[2];
static struct event_history joy_events[2];

static int16_t mouse_prev[3];
static int16_t mouse_delta[3];
static int16_t mouse_last_delta[3];
static uint8_t mouse_buttons_prev;
static struct event_history mouse_events;

static bool esc_pressed;

static int16_t read_mouse(int axis)
{
    static const uint32_t regs[3] = { _MOUSE_X, _MOUSE_Y, _MOUSE_Z };
    return (int16_t)MMIO_REG16(regs[axis]);
}

/* Log an event to the UART (the screen shows the event history) */
static void log_event(const char *device, bool press, const char *what)
{
    uart_puts(device);
    uart_puts(press ? " press " : " release ");
    uart_puts(what);
    uart_print_crlf();
}

static void inputs_reset(void)
{
    volatile uint8_t *matrix = (volatile uint8_t *)_KEYBOARD_MATRIX;

    clear_latched_keys();
    MMIO_REG8(_MOUSE_BUTTONS_LATCHED) = 0xff;

    for (int i = 0; i < 32; i++)
        kbd_prev[i] = matrix[i];
    history_reset(&kbd_events);
    kbd_last_source = 0;

    joy_prev[0] = MMIO_REG8(_JOYSTICK0);
    joy_prev[1] = MMIO_REG8(_JOYSTICK1);
    history_reset(&joy_events[0]);
    history_reset(&joy_events[1]);

    for (int axis = 0; axis < 3; axis++) {
        mouse_prev[axis] = read_mouse(axis);
        mouse_delta[axis] = 0;
        mouse_last_delta[axis] = 0;
    }
    mouse_buttons_prev = MMIO_REG8(_MOUSE_BUTTONS);
    history_reset(&mouse_events);

    esc_pressed = false;
}

/* Process an 8-bit current/latched register pair: presses come from the
 * latched register (so short presses between polls are not missed), and
 * releases from the change in the current state. A press that was also
 * released between polls is reported as a press and a release. */
static void poll_bits(uint8_t current, uint8_t latched, uint8_t *prev,
                      struct event_history *h, const char *device,
                      const char names[8])
{
    for (int bit = 0; bit < 8; bit++) {
        uint8_t mask = (uint8_t)(1u << bit);
        char what[2] = { names[bit], '\0' };
        if (latched & mask) {
            history_add(h, true, (uint8_t)bit, 0);
            log_event(device, true, what);
            if (!(current & mask)) {
                history_add(h, false, (uint8_t)bit, 0);
                log_event(device, false, what);
            }
        } else if ((*prev & mask) && !(current & mask)) {
            history_add(h, false, (uint8_t)bit, 0);
            log_event(device, false, what);
        }
    }
    *prev = current;
}

static void poll_keyboard(void)
{
    volatile uint8_t *matrix = (volatile uint8_t *)_KEYBOARD_MATRIX;
    volatile uint8_t *latched = (volatile uint8_t *)_KEYBOARD_MATRIX_LATCHED;
    uint8_t cur[32], lat[32];

    for (int i = 0; i < 32; i++) {
        lat[i] = latched[i];
        if (lat[i])
            latched[i] = lat[i];   /* clear the latched bits just read */
        cur[i] = matrix[i];
    }

    /* Bit 0 of the matrix is set while any membrane key is held */
    bool membrane_now = cur[0] & 1;
    bool membrane_prev = kbd_prev[0] & 1;

    for (unsigned code = 1; code < 256; code++) {
        uint8_t mask = (uint8_t)(1u << (code & 7));
        unsigned byte = code >> 3;
        bool held = cur[byte] & mask;
        bool was_held = kbd_prev[byte] & mask;
        char what[3];

        what[0] = "0123456789ABCDEF"[code >> 4];
        what[1] = "0123456789ABCDEF"[code & 0xf];
        what[2] = '\0';

        if (lat[byte] & mask) {
            char source = (membrane_now || membrane_prev) ? 'M' : 'P';
            history_add(&kbd_events, true, (uint8_t)code, source);
            kbd_last_source = source;
            log_event(source == 'M' ? "Membrane key" : "PS/2 key", true, what);
            if (code == SCANCODE_ESC)
                esc_pressed = true;
            if (!held) {
                history_add(&kbd_events, false, (uint8_t)code, source);
                log_event(source == 'M' ? "Membrane key" : "PS/2 key", false, what);
            }
        } else if (was_held && !held) {
            char source = membrane_prev ? 'M' : 'P';
            history_add(&kbd_events, false, (uint8_t)code, source);
            kbd_last_source = source;
            log_event(source == 'M' ? "Membrane key" : "PS/2 key", false, what);
        }
    }

    for (int i = 0; i < 32; i++)
        kbd_prev[i] = cur[i];
}

static void poll_joysticks(void)
{
    uint8_t cur0 = MMIO_REG8(_JOYSTICK0), lat0 = MMIO_REG8(_JOYSTICK0_LATCHED);
    uint8_t cur1 = MMIO_REG8(_JOYSTICK1), lat1 = MMIO_REG8(_JOYSTICK1_LATCHED);

    if (lat0)
        MMIO_REG8(_JOYSTICK0_LATCHED) = lat0;
    if (lat1)
        MMIO_REG8(_JOYSTICK1_LATCHED) = lat1;

    poll_bits(cur0, lat0, &joy_prev[0], &joy_events[0], "Joy0", joy_names);
    poll_bits(cur1, lat1, &joy_prev[1], &joy_events[1], "Joy1", joy_names);
}

static void poll_mouse(void)
{
    bool moved = false;

    for (int axis = 0; axis < 3; axis++) {
        int16_t now = read_mouse(axis);
        mouse_delta[axis] = (int16_t)(now - mouse_prev[axis]);
        mouse_prev[axis] = now;
        if (mouse_delta[axis] != 0)
            moved = true;
    }
    if (moved) {
        for (int axis = 0; axis < 3; axis++)
            mouse_last_delta[axis] = mouse_delta[axis];
    }

    uint8_t cur = MMIO_REG8(_MOUSE_BUTTONS);
    uint8_t lat = MMIO_REG8(_MOUSE_BUTTONS_LATCHED);
    if (lat)
        MMIO_REG8(_MOUSE_BUTTONS_LATCHED) = lat;
    poll_bits(cur, lat, &mouse_buttons_prev, &mouse_events, "Mouse button",
              mouse_button_names);
}

/* --------------------------------------------------------------------------
 * Display
 * -------------------------------------------------------------------------- */

static void add_bit_events(const struct event_history *h, const char names[8])
{
    if (h->count == 0)
        line_add(" none");
    for (unsigned i = 0; i < h->count; i++) {
        line_add_char(' ');
        line_add_char(h->ev[i].press ? '+' : '-');
        line_add_char(names[h->ev[i].code & 7]);
    }
}

static void add_held_bits(uint8_t value, const char names[8], int nbits)
{
    for (int bit = 0; bit < nbits; bit++)
        line_add_char((value & (1u << bit)) ? names[bit] : '.');
}

static void add_xyz(const int16_t v[3])
{
    line_add(" x");
    line_add_signed(v[0]);
    line_add(" y");
    line_add_signed(v[1]);
    line_add(" z");
    line_add_signed(v[2]);
}

static void draw_state(void)
{
    unsigned row = 0;

    screen_clear();

    line_start(); line_add("HID INPUTS      ESC/BREAK: EXIT"); line_draw(row++);

    /* Keyboard */
    line_start(); line_add("KBD held:");
    {
        unsigned shown = 0;
        for (unsigned code = 1; code < 256; code++) {
            if (kbd_prev[code >> 3] & (1u << (code & 7))) {
                if (shown == 5) {
                    line_add(" ..");
                    break;
                }
                line_add_char(' ');
                line_add_hex8((uint8_t)code);
                shown++;
            }
        }
        if (shown == 0)
            line_add(" none");
    }
    line_draw(row++);

    line_start(); line_add(" last key from: ");
    line_add(kbd_last_source == 'M' ? "membrane" :
             kbd_last_source == 'P' ? "PS/2" : "-");
    line_draw(row++);

    line_start(); line_add(" ev:");
    if (kbd_events.count == 0)
        line_add(" none");
    for (unsigned i = 0; i < kbd_events.count; i++) {
        line_add_char(' ');
        line_add_char(kbd_events.ev[i].press ? '+' : '-');
        line_add_hex8(kbd_events.ev[i].code);
        line_add_char(kbd_events.ev[i].source);
    }
    line_draw(row++);
    row++;

    /* Joysticks */
    for (int j = 0; j < 2; j++) {
        line_start();
        line_add(j ? "JOY1 held: " : "JOY0 held: ");
        add_held_bits(joy_prev[j], joy_names, 6);
        line_draw(row++);

        line_start(); line_add(" events:");
        add_bit_events(&joy_events[j], joy_names);
        line_draw(row++);
    }
    row++;

    /* Mouse */
    line_start(); line_add("MOUSE now"); add_xyz(mouse_delta); line_draw(row++);
    line_start(); line_add(" last    "); add_xyz(mouse_last_delta); line_draw(row++);
    line_start(); line_add(" acc     "); add_xyz(mouse_prev); line_draw(row++);
    line_start(); line_add(" buttons held: ");
    add_held_bits(mouse_buttons_prev, mouse_button_names, 3);
    line_draw(row++);
    line_start(); line_add(" events:");
    add_bit_events(&mouse_events, mouse_button_names);
    line_draw(row++);

    screen_flip();
}

/* --------------------------------------------------------------------------
 * Test
 * -------------------------------------------------------------------------- */

static int test_hid_input_state(void)
{
    test_puts("  Showing HID input state; press ESC (Break) to exit\n");

    inputs_reset();

    if (!platform_is_interactive) {
        for (int frame = 0; frame < NON_INTERACTIVE_FRAMES; frame++) {
            poll_keyboard();
            poll_joysticks();
            poll_mouse();
            if (platform_is_model || platform_is_spectrum_next)
                draw_state();
        }
        return TEST_PASS;
    }

    /* Polling rate is set by screen_flip(), which waits for the next frame.
     * The monitor runs until ESC, so keep restarting the test watchdog. */
    while (!esc_pressed) {
        watchdog_restart();
        poll_keyboard();
        poll_joysticks();
        poll_mouse();
        draw_state();
    }

    clear_latched_keys();
    screen_clear();
    screen_flip();
    return TEST_PASS;
}

TEST_SUITE(15_hid_inputs,
           hid_input_state);
