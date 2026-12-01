#ifndef __PGP_UI_H__
#define __PGP_UI_H__

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PGP_UI_STATUS_Y             6
#define PGP_UI_MODE_Y               38
#define PGP_UI_BAT_VOLT_Y           74
#define PGP_UI_BAT_BAR_ROW_Y        104
#define PGP_UI_ROW_H                22

#define PGP_UI_CONN_REGION_X        0
#define PGP_UI_CONN_REGION_W        26
#define PGP_UI_CONN_CIRCLE_X        13
#define PGP_UI_CONN_CIRCLE_Y        14
#define PGP_UI_CONN_CIRCLE_R        7
#define PGP_UI_ACTIVITY_REGION_X    26
#define PGP_UI_ACTIVITY_TEXT_X      28

#define PGP_UI_BAT_BAR_X            5
#define PGP_UI_BAT_BAR_Y            106
#define PGP_UI_BAT_BAR_W            167
#define PGP_UI_BAT_BAR_H            15
#define PGP_UI_BAT_BAR_PAD          2
#define PGP_UI_BAT_BAR_INNER_W      (PGP_UI_BAT_BAR_W - (PGP_UI_BAT_BAR_PAD * 2))
#define PGP_UI_BAT_BAR_INNER_H      (PGP_UI_BAT_BAR_H - (PGP_UI_BAT_BAR_PAD * 2))
#define PGP_UI_BAT_BAR_NUB_W        3
#define PGP_UI_BAT_BAR_NUB_H        7
#define PGP_UI_BAT_PCT_X            182

typedef enum pgp_online_status_t {
    PGP_STATUS_UNKNOWN,
    PGP_STATUS_CONNECTED,
    PGP_STATUS_PAIRED,
    PGP_STATUS_DISCONNECTED,
    PGP_STATUS_ADV
} pgp_online_status_t;

typedef enum pgp_ui_event_t {
    UI_EVT_REFRESH,
    UI_EVT_CONNECTED,
    UI_EVT_PAIRED,
    UI_EVT_DISCONNECTED,
    UI_EVT_ADV,
    UI_EVT_CONNECTING,
    UI_EVT_CATCHING
} pgp_ui_event_t;

typedef enum pgp_ui_color_t {
    PGP_UI_COLOR_RED = 0,
    PGP_UI_COLOR_ORANGE,
    PGP_UI_COLOR_CYAN,
    PGP_UI_COLOR_GREEN,
    PGP_UI_COLOR_GREENYELLOW
} pgp_ui_color_t;

typedef struct pgp_ui_activity_t {
    const char *text;
    pgp_ui_color_t color;
} pgp_ui_activity_t;

typedef void (*pgp_battery_level_cb_t)(uint8_t percent);

pgp_ui_color_t pgp_ui_connection_color(pgp_online_status_t status);
pgp_ui_activity_t pgp_ui_idle_activity(pgp_online_status_t status);
pgp_ui_activity_t pgp_ui_event_activity(pgp_ui_event_t evt,
                                        uint8_t frame,
                                        pgp_online_status_t status);
pgp_ui_color_t pgp_ui_battery_bar_color(uint8_t percent);
uint16_t pgp_ui_battery_bar_fill_width(uint8_t percent);

void pgp_ui_init(pgp_battery_level_cb_t battery_cb);
void pgp_ui_start(void);

void pgp_ui_set_online_status(pgp_online_status_t status);
pgp_online_status_t pgp_ui_get_online_status(void);
bool pgp_ui_is_connected(pgp_online_status_t status);

void pgp_ui_set_auto_catch(bool enabled);
bool pgp_ui_get_auto_catch(void);

void pgp_ui_set_backlight(bool on);
bool pgp_ui_get_backlight(void);

void pgp_ui_post_event(pgp_ui_event_t evt);

#ifdef __cplusplus
}
#endif

#endif /* __PGP_UI_H__ */
