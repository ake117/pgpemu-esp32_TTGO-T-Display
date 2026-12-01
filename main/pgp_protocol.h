#ifndef __PGP_PROTOCOL_H__
#define __PGP_PROTOCOL_H__

#include <stdbool.h>
#include <stdint.h>
#include "esp_gatts_api.h"

#ifdef __cplusplus
extern "C" {
#endif

extern uint8_t pgp_cert_buffer[378];

void pgp_protocol_init(const uint8_t bt_mac[6]);
void pgp_protocol_reset(void);
int pgp_protocol_get_state(void);
bool pgp_protocol_is_paired(void);
const char *pgp_protocol_state_name(int state);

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

#ifdef __cplusplus
}
#endif

#endif /* __PGP_PROTOCOL_H__ */
