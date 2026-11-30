#ifndef __PGP_UI_H__
#define __PGP_UI_H__

#include <stdbool.h>
#include <stdint.h>

enum pgp_online_status_t {
    PGP_STATUS_UNKNOWN,
    PGP_STATUS_CONNECTED,
    PGP_STATUS_DISCONNECTED,
    PGP_STATUS_ADV
};

enum pgp_ui_event_t {
    UI_EVT_REFRESH,
    UI_EVT_CONNECTED,
    UI_EVT_DISCONNECTED,
    UI_EVT_ADV,
    UI_EVT_CONNECTING,
    UI_EVT_CATCHING
};

typedef void (*pgp_battery_level_cb_t)(uint8_t percent);

void pgp_ui_init(pgp_battery_level_cb_t battery_cb);
void pgp_ui_start(void);

void pgp_ui_set_online_status(pgp_online_status_t status);
pgp_online_status_t pgp_ui_get_online_status(void);

void pgp_ui_set_auto_catch(bool enabled);
bool pgp_ui_get_auto_catch(void);

void pgp_ui_set_backlight(bool on);
bool pgp_ui_get_backlight(void);

void pgp_ui_post_event(pgp_ui_event_t evt);

#endif /* __PGP_UI_H__ */
