#ifndef __MOCK_ESP_GATTS_API_H__
#define __MOCK_ESP_GATTS_API_H__

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint8_t esp_gatt_if_t;
typedef int esp_err_t;

#define ESP_OK 0

esp_err_t esp_ble_gatts_set_attr_value(uint16_t attr_handle,
                                       uint16_t length,
                                       const uint8_t *value);

esp_err_t esp_ble_gatts_send_indicate(esp_gatt_if_t gatts_if,
                                      uint16_t conn_id,
                                      uint16_t attr_handle,
                                      uint16_t value_len,
                                      uint8_t *value,
                                      bool need_confirm);

#ifdef __cplusplus
}
#endif

#endif /* __MOCK_ESP_GATTS_API_H__ */
