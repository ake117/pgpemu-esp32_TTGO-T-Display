#ifndef __MOCK_ESP_LOG_H__
#define __MOCK_ESP_LOG_H__

#include <stddef.h>
#include <stdint.h>

#define ESP_LOGI(tag, fmt, ...) ((void)(tag))
#define ESP_LOGE(tag, fmt, ...) ((void)(tag))
#define ESP_LOGW(tag, fmt, ...) ((void)(tag))
#define ESP_LOGD(tag, fmt, ...) ((void)(tag))

static inline void esp_log_buffer_hex(const char *tag, const void *buffer, uint16_t buff_len)
{
    (void)tag;
    if (buff_len > 0) {
        volatile uint8_t sink = ((const uint8_t *)buffer)[0];
        (void)sink;
    }
}

#define ESP_LOG_BUFFER_HEX(tag, buffer, buff_len) esp_log_buffer_hex((tag), (buffer), (buff_len))

#endif /* __MOCK_ESP_LOG_H__ */
