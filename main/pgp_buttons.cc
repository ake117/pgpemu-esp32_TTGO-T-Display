#include "pgp_buttons.h"
#include "pgp_ui.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_log.h"

#define BTN_TAG                 "PGP_BTN"
#define GPIO_INPUT_IO_0         GPIO_NUM_0
#define GPIO_INPUT_IO_1         GPIO_NUM_35
#define ESP_INTR_FLAG_DEFAULT   0

#define BUTTON_DEBOUNCE_MS      50
#define BUTTON_LONG_PRESS_MS    800

static xQueueHandle gpio_evt_queue = NULL;
static pgp_manual_push_cb_t manual_push_callback = NULL;

static void IRAM_ATTR gpio_isr_handler(void *arg)
{
    uint32_t gpio_num = (uint32_t)arg;
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xQueueSendFromISR(gpio_evt_queue, &gpio_num, &xHigherPriorityTaskWoken);
    if (xHigherPriorityTaskWoken) {
        portYIELD_FROM_ISR();
    }
}

static void button_control_task(void *arg)
{
    (void)arg;
    uint32_t io_num;
    TickType_t btn1_last_tick = 0;
    TickType_t btn2_press_tick = 0;
    bool btn2_pressed = false;
    const TickType_t debounce_ticks = pdMS_TO_TICKS(BUTTON_DEBOUNCE_MS);
    const TickType_t long_press_ticks = pdMS_TO_TICKS(BUTTON_LONG_PRESS_MS);

    for (;;) {
        if (xQueueReceive(gpio_evt_queue, &io_num, portMAX_DELAY)) {
            TickType_t now = xTaskGetTickCount();

            if (io_num == GPIO_INPUT_IO_0) {
                int level = gpio_get_level(GPIO_INPUT_IO_0);
                if ((now - btn1_last_tick) < debounce_ticks) {
                    continue;
                }
                btn1_last_tick = now;
                if (level == 0) {
                    bool next_bckl = !pgp_ui_get_backlight();
                    pgp_ui_set_backlight(next_bckl);
                    ESP_LOGI(BTN_TAG, "Button 1: Backlight %s", next_bckl ? "ON" : "OFF");
                    if (next_bckl) {
                        pgp_ui_post_event(UI_EVT_REFRESH);
                    }
                }
            } else if (io_num == GPIO_INPUT_IO_1) {
                int level = gpio_get_level(GPIO_INPUT_IO_1);
                if (level == 0) {
                    if (!btn2_pressed) {
                        btn2_pressed = true;
                        btn2_press_tick = now;
                    }
                } else if (btn2_pressed) {
                    TickType_t held = now - btn2_press_tick;
                    btn2_pressed = false;
                    if (held < debounce_ticks) {
                        continue;
                    }
                    if (held >= long_press_ticks) {
                        bool next_mode = !pgp_ui_get_auto_catch();
                        pgp_ui_set_auto_catch(next_mode);
                        ESP_LOGI(BTN_TAG, "Button 2 (long): Mode -> %s", next_mode ? "AUTO" : "MANUAL");
                        pgp_ui_post_event(UI_EVT_REFRESH);
                    } else {
                        ESP_LOGI(BTN_TAG, "Button 2 (short): Manual push button");
                        if (manual_push_callback != NULL) {
                            manual_push_callback();
                        }
                    }
                }
            }
        }
    }
}

void pgp_buttons_init(pgp_manual_push_cb_t manual_push_cb)
{
    manual_push_callback = manual_push_cb;

    gpio_config_t io_conf = {};

    // Button 1 (GPIO0, supports internal pull-up)
    io_conf.intr_type = GPIO_INTR_ANYEDGE;
    io_conf.pin_bit_mask = (1ULL << GPIO_INPUT_IO_0);
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pull_up_en = GPIO_PULLUP_ENABLE;
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    gpio_config(&io_conf);

    // Button 2 (GPIO35, input-only pin without internal pull-up/down)
    io_conf.pin_bit_mask = (1ULL << GPIO_INPUT_IO_1);
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE;
    gpio_config(&io_conf);

    gpio_evt_queue = xQueueCreate(10, sizeof(uint32_t));
    xTaskCreate(button_control_task, "Button Control", 2048, NULL, 5, NULL);

    gpio_install_isr_service(ESP_INTR_FLAG_DEFAULT);
    gpio_isr_handler_add(GPIO_INPUT_IO_0, gpio_isr_handler, (void *)GPIO_INPUT_IO_0);
    gpio_isr_handler_add(GPIO_INPUT_IO_1, gpio_isr_handler, (void *)GPIO_INPUT_IO_1);
}
