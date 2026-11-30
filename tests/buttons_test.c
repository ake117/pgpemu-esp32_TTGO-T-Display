#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pgp_buttons.h"

#ifndef ESP_PLATFORM

static int g_checks_run = 0;
static int g_checks_failed = 0;

#define CHECK_EQ_ACT(actual, expected) do { \
    pgp_button_action_t _a = (actual); \
    pgp_button_action_t _e = (expected); \
    g_checks_run++; \
    if (_a != _e) { \
        g_checks_failed++; \
        fprintf(stderr, "FAIL %s:%d: %s == %d (expected %d)\n", \
                __FILE__, __LINE__, #actual, (int)_a, (int)_e); \
    } \
} while (0)

#define CHECK(expr) do { \
    g_checks_run++; \
    if (!(expr)) { \
        g_checks_failed++; \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
    } \
} while (0)

/*
 * Contract for pure button debounce / short-press / long-press state machine:
 *
 * Buttons are active-low: level == 0 means pressed, level != 0 means released.
 * Constants: PGP_BTN_DEBOUNCE_MS = 50, PGP_BTN_LONG_PRESS_MS = 800.
 *
 * 1. pgp_buttons_state_init(state):
 *    - Safe no-op when state == NULL.
 *    - Zeroes all fields (btn1_last_ms = 0, btn1_has_event = false,
 *      btn2_press_ms = 0, btn2_pressed = false).
 *
 * 2. pgp_buttons_process_edge(state, button, level, now_ms):
 *    - Returns PGP_BTN_ACTION_NONE when state == NULL or button is invalid.
 *    - All elapsed calculations use unsigned 32-bit subtraction
 *      (uint32_t)(now_ms - prev_ms) so uint32_t wraparound is handled cleanly.
 *
 * 3. PGP_BTN_1 (backlight toggle):
 *    - If btn1_has_event && (uint32_t)(now_ms - btn1_last_ms) < 50:
 *      ignore edge (do NOT update btn1_last_ms) and return PGP_BTN_ACTION_NONE.
 *    - Otherwise: record btn1_last_ms = now_ms, btn1_has_event = true.
 *      Return PGP_BTN_ACTION_TOGGLE_BACKLIGHT if level == 0, else NONE.
 *    - First press works even at now_ms == 0 or now_ms < 50 (boot-time press).
 *
 * 4. PGP_BTN_2 (manual push / mode toggle):
 *    - On level == 0 (press): if !btn2_pressed, set btn2_pressed = true and
 *      btn2_press_ms = now_ms. Duplicate level == 0 while already pressed
 *      preserves the original btn2_press_ms. Returns PGP_BTN_ACTION_NONE.
 *    - On level != 0 (release): if !btn2_pressed, return PGP_BTN_ACTION_NONE.
 *      Otherwise set btn2_pressed = false, compute held = (uint32_t)(now_ms - btn2_press_ms):
 *        held < 50   -> PGP_BTN_ACTION_NONE (bounce)
 *        held >= 800 -> PGP_BTN_ACTION_TOGGLE_MODE
 *        otherwise   -> PGP_BTN_ACTION_MANUAL_PUSH
 */
int main(void)
{
    pgp_buttons_state_t st;

    /* 1. NULL and init safety */
    pgp_buttons_state_init(NULL);
    CHECK_EQ_ACT(pgp_buttons_process_edge(NULL, PGP_BTN_1, 0, 100), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(NULL, PGP_BTN_2, 0, 100), PGP_BTN_ACTION_NONE);

    memset(&st, 0xA5, sizeof(st));
    pgp_buttons_state_init(&st);
    CHECK(st.btn1_last_ms == 0 && !st.btn1_has_event);
    CHECK(st.btn2_press_ms == 0 && !st.btn2_pressed);

    /* Invalid button ID ignored without changing state */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, (pgp_button_id_t)99, 0, 100), PGP_BTN_ACTION_NONE);
    CHECK(!st.btn1_has_event && !st.btn2_pressed);

    /* 2. Button 1: boot-time press (now_ms < 50), debounce boundary 49 vs 50 */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_1, 0, 10), PGP_BTN_ACTION_TOGGLE_BACKLIGHT);
    /* Bounce at +49 ms (t=59): ignored, must NOT advance btn1_last_ms */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_1, 0, 59), PGP_BTN_ACTION_NONE);
    /* Release at +50 ms from original press (t=60): accepted, updates timestamp, returns NONE */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_1, 1, 60), PGP_BTN_ACTION_NONE);
    /* Re-press at +49 ms from release (t=109): debounced */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_1, 0, 109), PGP_BTN_ACTION_NONE);
    /* Re-press at +50 ms from release (t=110): toggles backlight */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_1, 0, 110), PGP_BTN_ACTION_TOGGLE_BACKLIGHT);

    /* Button 1 at t=0 fresh state */
    pgp_buttons_state_init(&st);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_1, 0, 0), PGP_BTN_ACTION_TOGGLE_BACKLIGHT);

    /* Button 1 uint32_t wraparound across UINT32_MAX */
    pgp_buttons_state_init(&st);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_1, 0, 0xFFFFFFE0u), PGP_BTN_ACTION_TOGGLE_BACKLIGHT);
    /* Elapsed = 0x11 - (-0x20) = 0x31 = 49 ms -> debounced */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_1, 0, 0x00000011u), PGP_BTN_ACTION_NONE);
    /* Elapsed = 0x12 - (-0x20) = 0x32 = 50 ms -> accepted */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_1, 0, 0x00000012u), PGP_BTN_ACTION_TOGGLE_BACKLIGHT);

    /* 3. Button 2: stray release, bounce (<50), short (50..799), long (>=800) */
    pgp_buttons_state_init(&st);
    /* Stray release before press */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 100), PGP_BTN_ACTION_NONE);

    /* Bounce: 0 ms and 49 ms */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 0, 200), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 200), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 0, 300), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 349), PGP_BTN_ACTION_NONE);

    /* Short press exact boundaries: 50 ms and 799 ms */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 0, 1000), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 1050), PGP_BTN_ACTION_MANUAL_PUSH);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 0, 2000), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 2799), PGP_BTN_ACTION_MANUAL_PUSH);

    /* Long press exact boundaries: 800 ms and 2500 ms */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 0, 3000), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 3800), PGP_BTN_ACTION_TOGGLE_MODE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 0, 5000), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 7500), PGP_BTN_ACTION_TOGGLE_MODE);

    /* Duplicate press edge while already held preserves original press timestamp */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 0, 10000), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 0, 10700), PGP_BTN_ACTION_NONE);
    /* Held = 10800 - 10000 = 800 ms (not 100 ms) -> TOGGLE_MODE */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 10800), PGP_BTN_ACTION_TOGGLE_MODE);
    /* Extra release after release is ignored */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 10900), PGP_BTN_ACTION_NONE);

    /* 4. Button 2 uint32_t wraparound across UINT32_MAX */
    pgp_buttons_state_init(&st);
    /* Bounce across wrap (49 ms) */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 0, 0xFFFFFFE0u), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 0x00000011u), PGP_BTN_ACTION_NONE);
    /* Short press across wrap (50 ms) */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 0, 0xFFFFFFE0u), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 0x00000012u), PGP_BTN_ACTION_MANUAL_PUSH);
    /* Short press across wrap (799 ms) */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 0, 0xFFFFFD00u), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 0x0000001Fu), PGP_BTN_ACTION_MANUAL_PUSH);
    /* Long press across wrap (800 ms) */
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 0, 0xFFFFFD00u), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 0x00000020u), PGP_BTN_ACTION_TOGGLE_MODE);

    /* 5. Interleaved Button 1 and Button 2 remain independent */
    pgp_buttons_state_init(&st);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 0, 1000), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_1, 0, 1200), PGP_BTN_ACTION_TOGGLE_BACKLIGHT);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_1, 1, 1260), PGP_BTN_ACTION_NONE);
    CHECK_EQ_ACT(pgp_buttons_process_edge(&st, PGP_BTN_2, 1, 1850), PGP_BTN_ACTION_TOGGLE_MODE);

    printf("%d checks, %d failed\n", g_checks_run, g_checks_failed);
    return g_checks_failed ? 1 : 0;
}

#endif /* !ESP_PLATFORM */
