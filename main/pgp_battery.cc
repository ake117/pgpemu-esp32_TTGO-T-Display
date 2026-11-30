#include "pgp_battery.h"

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/adc.h"
#include "driver/gpio.h"

#define BATTERY_ADC_CHANNEL     ADC1_CHANNEL_6
#define BATTERY_ADC_EN_PIN      GPIO_NUM_14
#define BATTERY_ADC_SAMPLES     16

void pgp_battery_init(void)
{
    adc1_config_width(ADC_WIDTH_BIT_12);
    adc1_config_channel_atten(BATTERY_ADC_CHANNEL, ADC_ATTEN_DB_11);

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
    gpio_set_level(BATTERY_ADC_EN_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(10));

    int sum = 0;
    for (int i = 0; i < BATTERY_ADC_SAMPLES; i++) {
        sum += adc1_get_raw(BATTERY_ADC_CHANNEL);
    }
    gpio_set_level(BATTERY_ADC_EN_PIN, 0);

    float avg_raw = (float)sum / (float)BATTERY_ADC_SAMPLES;
    // TTGO T-Display voltage divider (1/2) with ADC_ATTEN_DB_11 and 1.1V ref factor
    return (avg_raw / 4095.0f) * 2.0f * 3.3f * 1.1f;
}
#endif /* ESP_PLATFORM */

uint8_t pgp_battery_voltage_to_percent(float voltage)
{
    const float v_min = 3.30f;
    const float v_max = 4.20f;
    if (voltage <= v_min) {
        return 0;
    }
    if (voltage >= v_max) {
        return 100;
    }
    return (uint8_t)(((voltage - v_min) / (v_max - v_min)) * 100.0f + 0.5f);
}
