#include "pgp_ui.h"

pgp_ui_color_t pgp_ui_connection_color(pgp_online_status_t status)
{
    switch (status) {
        case PGP_STATUS_PAIRED:
            return PGP_UI_COLOR_GREEN;
        case PGP_STATUS_CONNECTED:
            return PGP_UI_COLOR_CYAN;
        case PGP_STATUS_ADV:
            return PGP_UI_COLOR_ORANGE;
        case PGP_STATUS_DISCONNECTED:
        case PGP_STATUS_UNKNOWN:
        default:
            return PGP_UI_COLOR_RED;
    }
}

pgp_ui_activity_t pgp_ui_idle_activity(pgp_online_status_t status)
{
    switch (status) {
        case PGP_STATUS_PAIRED:
            return {"PAIRED", PGP_UI_COLOR_GREEN};
        case PGP_STATUS_CONNECTED:
            return {"CONNECTED", PGP_UI_COLOR_CYAN};
        case PGP_STATUS_ADV:
            return {"ADVERTISING", PGP_UI_COLOR_ORANGE};
        case PGP_STATUS_DISCONNECTED:
        case PGP_STATUS_UNKNOWN:
        default:
            return {"DISCONNECTED", PGP_UI_COLOR_RED};
    }
}

bool pgp_ui_is_connected(pgp_online_status_t status)
{
    return status == PGP_STATUS_CONNECTED || status == PGP_STATUS_PAIRED;
}

pgp_ui_activity_t pgp_ui_event_activity(pgp_ui_event_t evt,
                                        uint8_t frame,
                                        pgp_online_status_t status)
{
    switch (evt) {
        case UI_EVT_CONNECTING:
            if (frame == 0) {
                return {"CONNECTING.", PGP_UI_COLOR_ORANGE};
            }
            if (frame == 1) {
                return {"CONNECTING..", PGP_UI_COLOR_ORANGE};
            }
            return {"CONNECTING...", PGP_UI_COLOR_ORANGE};
        case UI_EVT_CATCHING:
            if (frame == 0) {
                return {"CATCHING.", PGP_UI_COLOR_GREENYELLOW};
            }
            if (frame == 1) {
                return {"CATCHING..", PGP_UI_COLOR_GREENYELLOW};
            }
            return {"CATCHING...", PGP_UI_COLOR_GREENYELLOW};
        default:
            return pgp_ui_idle_activity(status);
    }
}

pgp_ui_color_t pgp_ui_battery_bar_color(uint8_t percent)
{
    if (percent <= 20) {
        return PGP_UI_COLOR_RED;
    }
    if (percent <= 50) {
        return PGP_UI_COLOR_ORANGE;
    }
    return PGP_UI_COLOR_GREEN;
}

uint16_t pgp_ui_battery_bar_fill_width(uint8_t percent)
{
    uint16_t clamped = (percent > 100) ? 100u : (uint16_t)percent;
    return (uint16_t)((clamped * PGP_UI_BAT_BAR_INNER_W + 50u) / 100u);
}

#ifdef ESP_PLATFORM
#include "pgp_battery.h"

#include <stdio.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_log.h"

#ifdef CONFIG_TFT_PREDEFINED_DISPLAY_TYPE
#include "tftspi.h"
#include "tft.h"
#endif

#define UI_TAG              "PGP_UI"
#define BATTERY_REFRESH_MS  5000

#ifdef PIN_NUM_BCKL
#define PGP_BCKL_PIN        ((gpio_num_t)PIN_NUM_BCKL)
#define PGP_BCKL_ON         PIN_BCKL_ON
#define PGP_BCKL_OFF        PIN_BCKL_OFF
#else
#define PGP_BCKL_PIN        GPIO_NUM_4
#define PGP_BCKL_ON         1
#define PGP_BCKL_OFF        0
#endif

static volatile pgp_online_status_t online_status = PGP_STATUS_DISCONNECTED;
static volatile bool auto_catch_enabled = true;
static volatile bool backlight_on = true;
static QueueHandle_t ui_evt_queue = NULL;
static pgp_battery_level_cb_t battery_level_cb = NULL;

void pgp_ui_set_online_status(pgp_online_status_t status)
{
    online_status = status;
}

pgp_online_status_t pgp_ui_get_online_status(void)
{
    return online_status;
}

void pgp_ui_set_auto_catch(bool enabled)
{
    auto_catch_enabled = enabled;
}

bool pgp_ui_get_auto_catch(void)
{
    return auto_catch_enabled;
}

void pgp_ui_set_backlight(bool on)
{
    backlight_on = on;
    if ((int)PGP_BCKL_PIN >= 0) {
        gpio_set_level(PGP_BCKL_PIN, on ? PGP_BCKL_ON : PGP_BCKL_OFF);
    }
}

bool pgp_ui_get_backlight(void)
{
    return backlight_on;
}

void pgp_ui_post_event(pgp_ui_event_t evt)
{
    if (ui_evt_queue != NULL) {
        xQueueSend(ui_evt_queue, &evt, 0);
    }
}

#ifdef CONFIG_TFT_PREDEFINED_DISPLAY_TYPE
static pgp_online_status_t rendered_conn_status = PGP_STATUS_UNKNOWN;

static decltype(tft_fg) tft_color_from_ui(pgp_ui_color_t color)
{
    switch (color) {
        case PGP_UI_COLOR_GREEN:
            return TFT_GREEN;
        case PGP_UI_COLOR_CYAN:
            return TFT_CYAN;
        case PGP_UI_COLOR_ORANGE:
            return TFT_ORANGE;
        case PGP_UI_COLOR_GREENYELLOW:
            return TFT_GREENYELLOW;
        case PGP_UI_COLOR_RED:
        default:
            return TFT_RED;
    }
}

static void tft_draw_connection_status(void)
{
    pgp_online_status_t status = online_status;
    TFT_fillRect(PGP_UI_CONN_REGION_X, PGP_UI_STATUS_Y,
                 PGP_UI_CONN_REGION_W, PGP_UI_ROW_H, TFT_BLACK);
    TFT_fillCircle(PGP_UI_CONN_CIRCLE_X, PGP_UI_CONN_CIRCLE_Y,
                   PGP_UI_CONN_CIRCLE_R,
                   tft_color_from_ui(pgp_ui_connection_color(status)));
    rendered_conn_status = status;
}

static void tft_draw_activity_status(pgp_ui_activity_t activity)
{
    int activity_w = tft_width - PGP_UI_ACTIVITY_REGION_X;
    if (activity_w <= 0) {
        return;
    }
    TFT_fillRect(PGP_UI_ACTIVITY_REGION_X, PGP_UI_STATUS_Y,
                 activity_w, PGP_UI_ROW_H, TFT_BLACK);
    tft_fg = tft_color_from_ui(activity.color);
    TFT_print((char *)activity.text, PGP_UI_ACTIVITY_TEXT_X, PGP_UI_STATUS_Y);
}

static void tft_draw_idle_activity(void)
{
    tft_draw_activity_status(pgp_ui_idle_activity(online_status));
}

static void tft_animate_activity(pgp_ui_event_t evt)
{
    for (uint8_t frame = 0; frame < 3; frame++) {
        if (!backlight_on) {
            return;
        }
        tft_draw_activity_status(pgp_ui_event_activity(evt, frame, online_status));
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    if (backlight_on) {
        if (online_status != rendered_conn_status) {
            tft_draw_connection_status();
        }
        tft_draw_idle_activity();
    }
}

static void tft_draw_mode_line(void)
{
    TFT_fillRect(0, PGP_UI_MODE_Y, tft_width, PGP_UI_ROW_H, TFT_BLACK);
    if (auto_catch_enabled) {
        tft_fg = TFT_GREEN;
        TFT_print((char *)"MODE: AUTO", 5, PGP_UI_MODE_Y);
    } else {
        tft_fg = TFT_YELLOW;
        TFT_print((char *)"MODE: MANUAL", 5, PGP_UI_MODE_Y);
    }
}

static void tft_draw_battery_line(float voltage, uint8_t percent)
{
    char buffer[24];
    uint8_t clamped = (percent > 100) ? 100u : percent;
    bool low_bat = (clamped <= 20);
    auto text_color = low_bat ? TFT_RED : TFT_WHITE;
    auto outline_color = low_bat ? TFT_RED : TFT_LIGHTGREY;

    // Row 3: Battery voltage
    TFT_fillRect(0, PGP_UI_BAT_VOLT_Y, tft_width, PGP_UI_ROW_H, TFT_BLACK);
    tft_fg = text_color;
    snprintf(buffer, sizeof(buffer), "BAT: %.2fv", voltage);
    TFT_print(buffer, 5, PGP_UI_BAT_VOLT_Y);

    // Row 4: Battery bar + percentage
    TFT_fillRect(0, PGP_UI_BAT_BAR_ROW_Y, tft_width, PGP_UI_ROW_H, TFT_BLACK);
    TFT_drawRect(PGP_UI_BAT_BAR_X, PGP_UI_BAT_BAR_Y,
                 PGP_UI_BAT_BAR_W, PGP_UI_BAT_BAR_H, outline_color);
    TFT_fillRect(PGP_UI_BAT_BAR_X + PGP_UI_BAT_BAR_W,
                 PGP_UI_BAT_BAR_Y + (PGP_UI_BAT_BAR_H - PGP_UI_BAT_BAR_NUB_H) / 2,
                 PGP_UI_BAT_BAR_NUB_W, PGP_UI_BAT_BAR_NUB_H, outline_color);

    uint16_t fill_w = pgp_ui_battery_bar_fill_width(clamped);
    if (fill_w > 0) {
        TFT_fillRect(PGP_UI_BAT_BAR_X + PGP_UI_BAT_BAR_PAD,
                     PGP_UI_BAT_BAR_Y + PGP_UI_BAT_BAR_PAD,
                     fill_w, PGP_UI_BAT_BAR_INNER_H,
                     tft_color_from_ui(pgp_ui_battery_bar_color(clamped)));
    }

    tft_fg = text_color;
    snprintf(buffer, sizeof(buffer), "%u%%", (unsigned)clamped);
    TFT_print(buffer, PGP_UI_BAT_PCT_X, PGP_UI_BAT_BAR_ROW_Y);
}
#endif

static void ui_task(void *pvParameters)
{
    (void)pvParameters;
    pgp_ui_event_t evt;
    float voltage = pgp_battery_read_voltage();
    uint8_t percent = pgp_battery_voltage_to_percent(voltage);
    if (battery_level_cb != NULL) {
        battery_level_cb(percent);
    }
    TickType_t last_bat_tick = xTaskGetTickCount();
    const TickType_t bat_interval = pdMS_TO_TICKS(BATTERY_REFRESH_MS);

#ifdef CONFIG_TFT_PREDEFINED_DISPLAY_TYPE
    if (backlight_on) {
        tft_draw_connection_status();
        tft_draw_idle_activity();
        tft_draw_mode_line();
        tft_draw_battery_line(voltage, percent);
    }
#endif

    while (1) {
        TickType_t now = xTaskGetTickCount();
        TickType_t elapsed = now - last_bat_tick;
        TickType_t wait_ticks = (elapsed < bat_interval) ? (bat_interval - elapsed) : 0;

        if (xQueueReceive(ui_evt_queue, &evt, wait_ticks) == pdTRUE) {
#ifdef CONFIG_TFT_PREDEFINED_DISPLAY_TYPE
            if (backlight_on) {
                switch (evt) {
                    case UI_EVT_REFRESH:
                        tft_draw_connection_status();
                        tft_draw_idle_activity();
                        tft_draw_mode_line();
                        tft_draw_battery_line(voltage, percent);
                        break;
                    case UI_EVT_CONNECTED:
                    case UI_EVT_PAIRED:
                    case UI_EVT_DISCONNECTED:
                    case UI_EVT_ADV:
                        tft_draw_connection_status();
                        tft_draw_idle_activity();
                        break;
                    case UI_EVT_CONNECTING:
                    case UI_EVT_CATCHING:
                        tft_animate_activity(evt);
                        break;
                    default:
                        break;
                }
            }
#endif
        }

        now = xTaskGetTickCount();
        if ((now - last_bat_tick) >= bat_interval) {
            last_bat_tick = now;
            voltage = pgp_battery_read_voltage();
            percent = pgp_battery_voltage_to_percent(voltage);
            if (battery_level_cb != NULL) {
                battery_level_cb(percent);
            }
            ESP_LOGD(UI_TAG, "Battery: %.2fv (%u%%)", voltage, percent);
#ifdef CONFIG_TFT_PREDEFINED_DISPLAY_TYPE
            if (backlight_on) {
                tft_draw_battery_line(voltage, percent);
            }
#endif
        }
    }
}

void pgp_ui_init(pgp_battery_level_cb_t battery_cb)
{
    battery_level_cb = battery_cb;
    if (ui_evt_queue == NULL) {
        ui_evt_queue = xQueueCreate(16, sizeof(pgp_ui_event_t));
    }

    if ((int)PGP_BCKL_PIN >= 0) {
        gpio_config_t bckl_conf = {};
        bckl_conf.pin_bit_mask = (1ULL << PGP_BCKL_PIN);
        bckl_conf.mode = GPIO_MODE_OUTPUT;
        bckl_conf.pull_up_en = GPIO_PULLUP_DISABLE;
        bckl_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
        bckl_conf.intr_type = GPIO_INTR_DISABLE;
        gpio_config(&bckl_conf);
        pgp_ui_set_backlight(true);
    }
}

void pgp_ui_start(void)
{
    xTaskCreate(ui_task, "status_message", 3072, NULL, 3, NULL);
}
#endif /* ESP_PLATFORM */
