#include "pgp_battery.h"

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_adc/adc_oneshot.h"
#include "driver/gpio.h"

#define BATTERY_ADC_UNIT        ADC_UNIT_1
#define BATTERY_ADC_CHANNEL     ADC_CHANNEL_6
#define BATTERY_ADC_EN_PIN      GPIO_NUM_14
#define BATTERY_ADC_SAMPLES     16

static adc_oneshot_unit_handle_t adc1_handle = NULL;

void pgp_battery_init(void)
{
    adc_oneshot_unit_init_cfg_t init_cfg = {};
    init_cfg.unit_id = BATTERY_ADC_UNIT;
    init_cfg.clk_src = ADC_RTC_CLK_SRC_DEFAULT;
    init_cfg.ulp_mode = ADC_ULP_MODE_DISABLE;
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_cfg, &adc1_handle));

    adc_oneshot_chan_cfg_t chan_cfg = {};
    chan_cfg.atten = ADC_ATTEN_DB_12;
    chan_cfg.bitwidth = ADC_BITWIDTH_12;
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc1_handle, BATTERY_ADC_CHANNEL, &chan_cfg));

    gpio_config_t adc_en_conf = {};
    adc_en_conf.pin_bit_mask = (1ULL << BATTERY_ADC_EN_PIN);
    adc_en_conf.mode = GPIO_MODE_OUTPUT;
    adc_en_conf.pull_up_en = GPIO_PULLUP_DISABLE;
    adc_en_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    adc_en_conf.intr_type = GPIO_INTR_DISABLE;
    gpio_config(&adc_en_conf);
    gpio_set_level(BATTERY_ADC_EN_PIN, 0);
}

float pgp_battery_read_voltage(void)
{
    if (adc1_handle == NULL) {
        return 0.0f;
    }

    gpio_set_level(BATTERY_ADC_EN_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(10));

    int sum = 0;
    int valid_samples = 0;
    for (int i = 0; i < BATTERY_ADC_SAMPLES; i++) {
        int raw = 0;
        if (adc_oneshot_read(adc1_handle, BATTERY_ADC_CHANNEL, &raw) == ESP_OK) {
            sum += raw;
            valid_samples++;
        }
    }
    gpio_set_level(BATTERY_ADC_EN_PIN, 0);

    if (valid_samples == 0) {
        return 0.0f;
    }
    float avg_raw = (float)sum / (float)valid_samples;
    // TTGO T-Display voltage divider (1/2) with ADC_ATTEN_DB_12 and 1.1V ref factor
    return (avg_raw / 4095.0f) * 2.0f * 3.3f * 1.1f;
}
#endif /* ESP_PLATFORM */

uint8_t pgp_battery_voltage_to_percent(float voltage)
{
    // 1S LiPo piecewise-linear discharge curve (voltage -> percent)
    static const struct {
        float voltage;
        uint8_t percent;
    } curve[] = {
        {3.30f,   0},
        {3.50f,   5},
        {3.60f,  10},
        {3.70f,  20},
        {3.75f,  30},
        {3.80f,  45},
        {3.85f,  60},
        {3.90f,  70},
        {3.95f,  80},
        {4.00f,  85},
        {4.10f,  93},
        {4.20f, 100},
    };
    const int points = sizeof(curve) / sizeof(curve[0]);

    if (voltage != voltage) {
        return 0; // NaN
    }
    if (voltage <= curve[0].voltage) {
        return 0; // includes -INFINITY
    }
    if (voltage >= curve[points - 1].voltage) {
        return 100; // includes +INFINITY
    }

    for (int i = 0; i < points - 1; i++) {
        if (voltage <= curve[i + 1].voltage) {
            float span = curve[i + 1].voltage - curve[i].voltage;
            float t = (voltage - curve[i].voltage) / span;
            float percent = curve[i].percent +
                t * (curve[i + 1].percent - curve[i].percent);
            return (uint8_t)(percent + 0.5f);
        }
    }
    return 100;
}
