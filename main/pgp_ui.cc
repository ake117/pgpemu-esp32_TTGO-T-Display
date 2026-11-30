#include "pgp_ui.h"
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
static void tft_draw_status_line(const char *text, decltype(tft_fg) color)
{
    const int y = 5;
    const int row_h = 24;
    TFT_fillRect(0, y, tft_width, row_h, TFT_BLACK);
    tft_fg = color;
    TFT_print((char *)text, 5, y);
}

static void tft_draw_online_status(void)
{
    switch (online_status) {
        case PGP_STATUS_CONNECTED:
            tft_draw_status_line("CONNECTED", TFT_GREEN);
            break;
        case PGP_STATUS_ADV:
            tft_draw_status_line("ADVERTISING", TFT_ORANGE);
            break;
        case PGP_STATUS_DISCONNECTED:
        default:
            tft_draw_status_line("DISCONNECTED", TFT_RED);
            break;
    }
}

static void tft_draw_mode_line(void)
{
    const int y = 55;
    const int row_h = 24;
    TFT_fillRect(0, y, tft_width, row_h, TFT_BLACK);
    if (auto_catch_enabled) {
        tft_fg = TFT_GREEN;
        TFT_print((char *)"MODE: AUTO", 5, y);
    } else {
        tft_fg = TFT_YELLOW;
        TFT_print((char *)"MODE: MANUAL", 5, y);
    }
}

static void tft_draw_battery_line(float voltage, uint8_t percent)
{
    char buffer[24];
    const int vy = 105;
    const int row_h = 24;
    TFT_fillRect(0, vy, tft_width, row_h, TFT_BLACK);
    tft_fg = (percent <= 20) ? TFT_RED : TFT_WHITE;
    snprintf(buffer, sizeof(buffer), "BAT: %.2fv (%u%%)", voltage, percent);
    TFT_print(buffer, 5, vy);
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
        tft_draw_online_status();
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
                        tft_draw_online_status();
                        tft_draw_mode_line();
                        tft_draw_battery_line(voltage, percent);
                        break;
                    case UI_EVT_CONNECTED:
                    case UI_EVT_DISCONNECTED:
                    case UI_EVT_ADV:
                        tft_draw_online_status();
                        break;
                    case UI_EVT_CONNECTING:
                        tft_draw_status_line("CONNECTING.", TFT_ORANGE);
                        vTaskDelay(pdMS_TO_TICKS(200));
                        tft_draw_status_line("CONNECTING..", TFT_ORANGE);
                        vTaskDelay(pdMS_TO_TICKS(200));
                        tft_draw_status_line("CONNECTING...", TFT_ORANGE);
                        vTaskDelay(pdMS_TO_TICKS(200));
                        tft_draw_online_status();
                        break;
                    case UI_EVT_CATCHING:
                        tft_draw_status_line("CATCHING.", TFT_GREENYELLOW);
                        vTaskDelay(pdMS_TO_TICKS(200));
                        tft_draw_status_line("CATCHING..", TFT_GREENYELLOW);
                        vTaskDelay(pdMS_TO_TICKS(200));
                        tft_draw_status_line("CATCHING...", TFT_GREENYELLOW);
                        vTaskDelay(pdMS_TO_TICKS(200));
                        tft_draw_online_status();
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
