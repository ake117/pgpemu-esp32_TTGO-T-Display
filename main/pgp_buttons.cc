#include "pgp_buttons.h"

#include <stddef.h>

void pgp_buttons_state_init(pgp_buttons_state_t *state)
{
    if (state == NULL) {
        return;
    }
    state->btn1_last_ms = 0;
    state->btn1_has_event = false;
    state->btn2_press_ms = 0;
    state->btn2_pressed = false;
}

pgp_button_action_t pgp_buttons_process_edge(pgp_buttons_state_t *state,
                                             pgp_button_id_t button,
                                             int level,
                                             uint32_t now_ms)
{
    if (state == NULL) {
        return PGP_BTN_ACTION_NONE;
    }

    if (button == PGP_BTN_1) {
        if (state->btn1_has_event &&
            (uint32_t)(now_ms - state->btn1_last_ms) < PGP_BTN_DEBOUNCE_MS) {
            return PGP_BTN_ACTION_NONE;
        }
        state->btn1_last_ms = now_ms;
        state->btn1_has_event = true;
        return level == 0 ? PGP_BTN_ACTION_TOGGLE_BACKLIGHT : PGP_BTN_ACTION_NONE;
    }

    if (button == PGP_BTN_2) {
        if (level == 0) {
            if (!state->btn2_pressed) {
                state->btn2_pressed = true;
                state->btn2_press_ms = now_ms;
            }
            return PGP_BTN_ACTION_NONE;
        }

        if (!state->btn2_pressed) {
            return PGP_BTN_ACTION_NONE;
        }
        state->btn2_pressed = false;
        uint32_t held = (uint32_t)(now_ms - state->btn2_press_ms);
        if (held < PGP_BTN_DEBOUNCE_MS) {
            return PGP_BTN_ACTION_NONE;
        }
        if (held >= PGP_BTN_LONG_PRESS_MS) {
            return PGP_BTN_ACTION_TOGGLE_MODE;
        }
        return PGP_BTN_ACTION_MANUAL_PUSH;
    }

    return PGP_BTN_ACTION_NONE;
}

#ifdef ESP_PLATFORM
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

static QueueHandle_t gpio_evt_queue = NULL;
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
    pgp_buttons_state_t btn_state;
    pgp_buttons_state_init(&btn_state);

    for (;;) {
        if (xQueueReceive(gpio_evt_queue, &io_num, portMAX_DELAY)) {
            uint32_t now_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
            pgp_button_id_t btn_id;
            int level;

            if (io_num == GPIO_INPUT_IO_0) {
                btn_id = PGP_BTN_1;
                level = gpio_get_level(GPIO_INPUT_IO_0);
            } else if (io_num == GPIO_INPUT_IO_1) {
                btn_id = PGP_BTN_2;
                level = gpio_get_level(GPIO_INPUT_IO_1);
            } else {
                continue;
            }

            pgp_button_action_t action = pgp_buttons_process_edge(&btn_state, btn_id, level, now_ms);
            if (action == PGP_BTN_ACTION_TOGGLE_BACKLIGHT) {
                bool next_bckl = !pgp_ui_get_backlight();
                pgp_ui_set_backlight(next_bckl);
                ESP_LOGI(BTN_TAG, "Button 1: Backlight %s", next_bckl ? "ON" : "OFF");
                if (next_bckl) {
                    pgp_ui_post_event(UI_EVT_REFRESH);
                }
            } else if (action == PGP_BTN_ACTION_TOGGLE_MODE) {
                bool next_mode = !pgp_ui_get_auto_catch();
                pgp_ui_set_auto_catch(next_mode);
                ESP_LOGI(BTN_TAG, "Button 2 (long): Mode -> %s", next_mode ? "AUTO" : "MANUAL");
                pgp_ui_post_event(UI_EVT_REFRESH);
            } else if (action == PGP_BTN_ACTION_MANUAL_PUSH) {
                ESP_LOGI(BTN_TAG, "Button 2 (short): Manual push button");
                if (manual_push_callback != NULL) {
                    manual_push_callback();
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
#endif /* ESP_PLATFORM */
