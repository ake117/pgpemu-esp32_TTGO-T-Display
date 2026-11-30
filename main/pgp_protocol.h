#ifndef __PGP_PROTOCOL_H__
#define __PGP_PROTOCOL_H__

#include <stdint.h>
#include "esp_gatts_api.h"

extern uint8_t pgp_cert_buffer[378];

void pgp_protocol_init(const uint8_t bt_mac[6]);
void pgp_protocol_reset(void);
int pgp_protocol_get_state(void);

void pgp_protocol_start_pairing(esp_gatt_if_t gatts_if,
                                uint16_t conn_id,
                                uint16_t sfida_to_central_handle,
                                uint16_t sfida_commands_handle);

void pgp_protocol_handle_write(esp_gatt_if_t gatts_if,
                               uint16_t conn_id,
                               uint16_t sfida_to_central_handle,
                               uint16_t sfida_commands_handle,
                               const uint8_t *data,
                               int datalen);

#endif /* __PGP_PROTOCOL_H__ */
