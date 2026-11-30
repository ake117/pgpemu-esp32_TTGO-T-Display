#ifndef __PGP_BUTTONS_H__
#define __PGP_BUTTONS_H__

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PGP_BTN_DEBOUNCE_MS     50u
#define PGP_BTN_LONG_PRESS_MS   800u

typedef enum {
    PGP_BTN_1 = 1,
    PGP_BTN_2 = 2
} pgp_button_id_t;

typedef enum {
    PGP_BTN_ACTION_NONE = 0,
    PGP_BTN_ACTION_TOGGLE_BACKLIGHT,
    PGP_BTN_ACTION_MANUAL_PUSH,
    PGP_BTN_ACTION_TOGGLE_MODE
} pgp_button_action_t;

typedef struct {
    uint32_t btn1_last_ms;
    bool btn1_has_event;
    uint32_t btn2_press_ms;
    bool btn2_pressed;
} pgp_buttons_state_t;

typedef void (*pgp_manual_push_cb_t)(void);

void pgp_buttons_state_init(pgp_buttons_state_t *state);
pgp_button_action_t pgp_buttons_process_edge(pgp_buttons_state_t *state,
                                             pgp_button_id_t button,
                                             int level,
                                             uint32_t now_ms);

void pgp_buttons_init(pgp_manual_push_cb_t manual_push_cb);

#ifdef __cplusplus
}
#endif

#endif /* __PGP_BUTTONS_H__ */
