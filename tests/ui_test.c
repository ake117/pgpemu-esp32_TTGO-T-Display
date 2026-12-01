#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pgp_ui.h"

#ifndef ESP_PLATFORM

static int g_checks_run = 0;
static int g_checks_failed = 0;

#define CHECK(expr) do { \
    g_checks_run++; \
    if (!(expr)) { \
        g_checks_failed++; \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
    } \
} while (0)

#define CHECK_EQ_COLOR(actual, expected) do { \
    pgp_ui_color_t _a = (actual); \
    pgp_ui_color_t _e = (expected); \
    g_checks_run++; \
    if (_a != _e) { \
        g_checks_failed++; \
        fprintf(stderr, "FAIL %s:%d: %s == %d (expected %d)\n", \
                __FILE__, __LINE__, #actual, (int)_a, (int)_e); \
    } \
} while (0)

#define CHECK_ACTIVITY(act, exp_text, exp_color) do { \
    pgp_ui_activity_t _act = (act); \
    CHECK(_act.text != NULL && strcmp(_act.text, (exp_text)) == 0); \
    CHECK_EQ_COLOR(_act.color, (exp_color)); \
} while (0)

int main(void)
{
    /* 1. Connection indicator circle color mapping */
    CHECK_EQ_COLOR(pgp_ui_connection_color(PGP_STATUS_DISCONNECTED), PGP_UI_COLOR_RED);
    CHECK_EQ_COLOR(pgp_ui_connection_color(PGP_STATUS_ADV), PGP_UI_COLOR_ORANGE);
    CHECK_EQ_COLOR(pgp_ui_connection_color(PGP_STATUS_CONNECTED), PGP_UI_COLOR_CYAN);
    CHECK_EQ_COLOR(pgp_ui_connection_color(PGP_STATUS_PAIRED), PGP_UI_COLOR_GREEN);
    CHECK_EQ_COLOR(pgp_ui_connection_color(PGP_STATUS_UNKNOWN), PGP_UI_COLOR_RED);
    CHECK_EQ_COLOR(pgp_ui_connection_color((pgp_online_status_t)99), PGP_UI_COLOR_RED);

    /* 1b. Connected helper distinguishes link-up states from disconnected/adv */
    CHECK(!pgp_ui_is_connected(PGP_STATUS_DISCONNECTED));
    CHECK(!pgp_ui_is_connected(PGP_STATUS_ADV));
    CHECK(!pgp_ui_is_connected(PGP_STATUS_UNKNOWN));
    CHECK(!pgp_ui_is_connected((pgp_online_status_t)99));
    CHECK(pgp_ui_is_connected(PGP_STATUS_CONNECTED));
    CHECK(pgp_ui_is_connected(PGP_STATUS_PAIRED));

    /* 2. Idle activity text & color mapping */
    CHECK_ACTIVITY(pgp_ui_idle_activity(PGP_STATUS_DISCONNECTED), "DISCONNECTED", PGP_UI_COLOR_RED);
    CHECK_ACTIVITY(pgp_ui_idle_activity(PGP_STATUS_ADV), "ADVERTISING", PGP_UI_COLOR_ORANGE);
    CHECK_ACTIVITY(pgp_ui_idle_activity(PGP_STATUS_CONNECTED), "CONNECTED", PGP_UI_COLOR_CYAN);
    CHECK_ACTIVITY(pgp_ui_idle_activity(PGP_STATUS_PAIRED), "PAIRED", PGP_UI_COLOR_GREEN);
    CHECK_ACTIVITY(pgp_ui_idle_activity(PGP_STATUS_UNKNOWN), "DISCONNECTED", PGP_UI_COLOR_RED);
    CHECK_ACTIVITY(pgp_ui_idle_activity((pgp_online_status_t)99), "DISCONNECTED", PGP_UI_COLOR_RED);

    /* 3. Activity animation frames */
    CHECK_ACTIVITY(pgp_ui_event_activity(UI_EVT_CONNECTING, 0, PGP_STATUS_CONNECTED),
                   "CONNECTING.", PGP_UI_COLOR_ORANGE);
    CHECK_ACTIVITY(pgp_ui_event_activity(UI_EVT_CONNECTING, 1, PGP_STATUS_CONNECTED),
                   "CONNECTING..", PGP_UI_COLOR_ORANGE);
    CHECK_ACTIVITY(pgp_ui_event_activity(UI_EVT_CONNECTING, 2, PGP_STATUS_CONNECTED),
                   "CONNECTING...", PGP_UI_COLOR_ORANGE);
    CHECK_ACTIVITY(pgp_ui_event_activity(UI_EVT_CONNECTING, 5, PGP_STATUS_ADV),
                   "CONNECTING...", PGP_UI_COLOR_ORANGE);

    CHECK_ACTIVITY(pgp_ui_event_activity(UI_EVT_CATCHING, 0, PGP_STATUS_PAIRED),
                   "CATCHING.", PGP_UI_COLOR_GREENYELLOW);
    CHECK_ACTIVITY(pgp_ui_event_activity(UI_EVT_CATCHING, 1, PGP_STATUS_PAIRED),
                   "CATCHING..", PGP_UI_COLOR_GREENYELLOW);
    CHECK_ACTIVITY(pgp_ui_event_activity(UI_EVT_CATCHING, 2, PGP_STATUS_PAIRED),
                   "CATCHING...", PGP_UI_COLOR_GREENYELLOW);
    CHECK_ACTIVITY(pgp_ui_event_activity(UI_EVT_CATCHING, 9, PGP_STATUS_PAIRED),
                   "CATCHING...", PGP_UI_COLOR_GREENYELLOW);

    /* Non-animation events return idle status text */
    CHECK_ACTIVITY(pgp_ui_event_activity(UI_EVT_CONNECTED, 0, PGP_STATUS_CONNECTED),
                   "CONNECTED", PGP_UI_COLOR_CYAN);
    CHECK_ACTIVITY(pgp_ui_event_activity(UI_EVT_PAIRED, 0, PGP_STATUS_PAIRED),
                   "PAIRED", PGP_UI_COLOR_GREEN);
    CHECK_ACTIVITY(pgp_ui_event_activity(UI_EVT_ADV, 0, PGP_STATUS_ADV),
                   "ADVERTISING", PGP_UI_COLOR_ORANGE);
    CHECK_ACTIVITY(pgp_ui_event_activity(UI_EVT_DISCONNECTED, 0, PGP_STATUS_DISCONNECTED),
                   "DISCONNECTED", PGP_UI_COLOR_RED);
    CHECK_ACTIVITY(pgp_ui_event_activity(UI_EVT_REFRESH, 0, PGP_STATUS_PAIRED),
                   "PAIRED", PGP_UI_COLOR_GREEN);

    /* 4. Non-overlapping 4-row layout invariants (240x135 landscape) */
    CHECK(PGP_UI_CONN_CIRCLE_R > 0);
    CHECK(PGP_UI_CONN_CIRCLE_X - PGP_UI_CONN_CIRCLE_R >= PGP_UI_CONN_REGION_X);
    CHECK(PGP_UI_CONN_CIRCLE_X + PGP_UI_CONN_CIRCLE_R < PGP_UI_CONN_REGION_X + PGP_UI_CONN_REGION_W);
    CHECK(PGP_UI_CONN_CIRCLE_Y - PGP_UI_CONN_CIRCLE_R >= PGP_UI_STATUS_Y);
    CHECK(PGP_UI_CONN_CIRCLE_Y + PGP_UI_CONN_CIRCLE_R < PGP_UI_STATUS_Y + PGP_UI_ROW_H);
    CHECK(PGP_UI_CONN_REGION_X + PGP_UI_CONN_REGION_W <= PGP_UI_ACTIVITY_REGION_X);
    CHECK(PGP_UI_ACTIVITY_TEXT_X >= PGP_UI_ACTIVITY_REGION_X);
    CHECK(PGP_UI_ACTIVITY_TEXT_X < 240);

    /* Vertical row ordering and screen height bounds (135px) */
    CHECK(PGP_UI_STATUS_Y + PGP_UI_ROW_H < PGP_UI_MODE_Y);
    CHECK(PGP_UI_MODE_Y + PGP_UI_ROW_H < PGP_UI_BAT_VOLT_Y);
    CHECK(PGP_UI_BAT_VOLT_Y + PGP_UI_ROW_H < PGP_UI_BAT_BAR_ROW_Y);
    CHECK(PGP_UI_BAT_BAR_ROW_Y + PGP_UI_ROW_H <= 135);

    /* Battery bar geometry and "100%" (50px in DejaVuSans18) fit within 240px */
    CHECK(PGP_UI_BAT_BAR_INNER_W > 0 && PGP_UI_BAT_BAR_INNER_H > 0);
    CHECK(PGP_UI_BAT_BAR_Y >= PGP_UI_BAT_BAR_ROW_Y);
    CHECK(PGP_UI_BAT_BAR_Y + PGP_UI_BAT_BAR_H <= PGP_UI_BAT_BAR_ROW_Y + PGP_UI_ROW_H);
    CHECK(PGP_UI_BAT_BAR_X + PGP_UI_BAT_BAR_W + PGP_UI_BAT_BAR_NUB_W < PGP_UI_BAT_PCT_X);
    CHECK(PGP_UI_BAT_PCT_X + 50 <= 240);

    /* 5. Battery bar color thresholds */
    CHECK_EQ_COLOR(pgp_ui_battery_bar_color(0), PGP_UI_COLOR_RED);
    CHECK_EQ_COLOR(pgp_ui_battery_bar_color(20), PGP_UI_COLOR_RED);
    CHECK_EQ_COLOR(pgp_ui_battery_bar_color(21), PGP_UI_COLOR_ORANGE);
    CHECK_EQ_COLOR(pgp_ui_battery_bar_color(50), PGP_UI_COLOR_ORANGE);
    CHECK_EQ_COLOR(pgp_ui_battery_bar_color(51), PGP_UI_COLOR_GREEN);
    CHECK_EQ_COLOR(pgp_ui_battery_bar_color(100), PGP_UI_COLOR_GREEN);
    CHECK_EQ_COLOR(pgp_ui_battery_bar_color(150), PGP_UI_COLOR_GREEN);

    /* 6. Battery bar fill width endpoints, clamping, and monotonicity */
    CHECK(pgp_ui_battery_bar_fill_width(0) == 0);
    CHECK(pgp_ui_battery_bar_fill_width(50) == (PGP_UI_BAT_BAR_INNER_W + 1) / 2);
    CHECK(pgp_ui_battery_bar_fill_width(100) == PGP_UI_BAT_BAR_INNER_W);
    CHECK(pgp_ui_battery_bar_fill_width(200) == PGP_UI_BAT_BAR_INNER_W);
    {
        bool monotonic = true;
        uint16_t prev = pgp_ui_battery_bar_fill_width(0);
        for (uint8_t p = 1; p <= 100; p++) {
            uint16_t cur = pgp_ui_battery_bar_fill_width(p);
            if (cur < prev || cur > PGP_UI_BAT_BAR_INNER_W) {
                monotonic = false;
                break;
            }
            prev = cur;
        }
        CHECK(monotonic);
    }

    printf("%d checks, %d failed\n", g_checks_run, g_checks_failed);
    return g_checks_failed ? 1 : 0;
}

#endif /* !ESP_PLATFORM */
