#include "pgp_protocol.h"
#include "pgp_cert.h"

#include <string.h>
#include "esp_log.h"

#define PROTO_TAG "PGP_PROTO"

uint8_t pgp_cert_buffer[378];

static uint8_t proto_bt_mac[6];
static uint8_t session_key[16];
static uint8_t reconnect_challenge[32];
static int has_reconnect_key = 0;
static int cert_state = 0;

static void generate_first_challenge(void)
{
    uint8_t the_challenge[16];
    uint8_t main_nonce[16];
    uint8_t outer_nonce[16];

    pgp_generate_nonce(the_challenge);
    pgp_generate_nonce(main_nonce);
    pgp_generate_nonce(session_key);
    pgp_generate_nonce(outer_nonce);

    pgp_generate_chal_0(proto_bt_mac, the_challenge, main_nonce, session_key, outer_nonce,
                        (struct challenge_data *)pgp_cert_buffer);
}

void pgp_protocol_init(const uint8_t bt_mac[6])
{
    if (bt_mac != NULL) {
        memcpy(proto_bt_mac, bt_mac, sizeof(proto_bt_mac));
    } else {
        memset(proto_bt_mac, 0, sizeof(proto_bt_mac));
    }
    memset(session_key, 0, sizeof(session_key));
    memset(reconnect_challenge, 0, sizeof(reconnect_challenge));
    memset(pgp_cert_buffer, 0, sizeof(pgp_cert_buffer));
    cert_state = 0;
    has_reconnect_key = 0;
}

void pgp_protocol_reset(void)
{
    cert_state = 0;
}

int pgp_protocol_get_state(void)
{
    return cert_state;
}

bool pgp_protocol_is_paired(void)
{
    return cert_state == 6;
}

const char *pgp_protocol_state_name(int state)
{
    switch (state) {
        case 0:  return "Waiting for initial app request";
        case 1:  return "Verifying app challenge #1";
        case 2:  return "Verifying app challenge #2";
        case 3:  return "Waiting for reconnect request";
        case 4:  return "Responding to reconnect challenge";
        case 5:  return "Waiting for reconnect confirmation";
        case 6:  return "Paired and ready";
        default: return "Unknown pairing state";
    }
}

void pgp_protocol_start_pairing(esp_gatt_if_t gatts_if,
                                uint16_t conn_id,
                                uint16_t sfida_to_central_handle,
                                uint16_t sfida_commands_handle)
{
    uint8_t notify_data[4];
    memset(notify_data, 0, sizeof(notify_data));

    if (has_reconnect_key) {
        memset(pgp_cert_buffer, 0, 36);
        pgp_cert_buffer[0] = 3;
        notify_data[0] = 3;

        memcpy(pgp_cert_buffer + 4, reconnect_challenge, 32);
        esp_ble_gatts_set_attr_value(sfida_to_central_handle, 36, pgp_cert_buffer);
        cert_state = 3;
    } else {
        generate_first_challenge();
        esp_ble_gatts_set_attr_value(sfida_to_central_handle, sizeof(pgp_cert_buffer), pgp_cert_buffer);
        cert_state = 0;
    }

    esp_ble_gatts_send_indicate(gatts_if, conn_id, sfida_commands_handle,
                                sizeof(notify_data), notify_data, false);
}

void pgp_protocol_handle_write(esp_gatt_if_t gatts_if,
                               uint16_t conn_id,
                               uint16_t sfida_to_central_handle,
                               uint16_t sfida_commands_handle,
                               const uint8_t *data,
                               int datalen)
{
    if (data == NULL || datalen <= 0) {
        ESP_LOGE(PROTO_TAG, "Pairing aborted: phone sent empty or invalid data (len=%d) during \"%s\"",
                 datalen, pgp_protocol_state_name(cert_state));
        return;
    }

    switch (cert_state) {
        case 0: {
            if (datalen == 20) {
                uint8_t notify_data[4] = {0x01, 0x00, 0x00, 0x00};
                uint8_t nonce[16];
                pgp_generate_nonce(nonce);

                uint8_t temp[52];
                memset(temp, 0, sizeof(temp));
                struct next_challenge *chal = (struct next_challenge *)temp;
                pgp_generate_next_chal(0, session_key, nonce, chal);
                temp[0] = 0x01;

                memcpy(pgp_cert_buffer, temp, sizeof(temp));
                esp_ble_gatts_set_attr_value(sfida_to_central_handle, sizeof(temp), pgp_cert_buffer);

                cert_state = 1;
                esp_ble_gatts_send_indicate(gatts_if, conn_id, sfida_commands_handle,
                                            sizeof(notify_data), notify_data, false);
            } else {
                ESP_LOGE(PROTO_TAG, "Pairing failed at initial step: expected 20 bytes from app, got %d", datalen);
            }
            break;
        }
        case 1: {
            if (datalen < (int)sizeof(struct next_challenge)) {
                ESP_LOGE(PROTO_TAG, "Pairing failed at challenge #1: expected %d bytes from app, got %d",
                         (int)sizeof(struct next_challenge), datalen);
                break;
            }
            ESP_LOGI(PROTO_TAG, "Received app challenge #1 (%d bytes)", datalen);
            uint8_t temp[20];
            memset(temp, 0, sizeof(temp));
            if (!pgp_decrypt_next(data, session_key, temp + 4)) {
                ESP_LOGE(PROTO_TAG, "Pairing failed: challenge #1 signature mismatch (check MAC, DEVICE_KEY, and BLOB in secrets.c)");
                cert_state = 0;
                break;
            }
            temp[0] = 0x02;
            uint8_t notify_data[4] = {0x02, 0x00, 0x00, 0x00};

            ESP_LOGI(PROTO_TAG, "Sending pairing challenge #2 response");
            ESP_LOG_BUFFER_HEX(PROTO_TAG, temp, sizeof(temp));

            memcpy(pgp_cert_buffer, temp, sizeof(temp));
            esp_ble_gatts_set_attr_value(sfida_to_central_handle, sizeof(temp), pgp_cert_buffer);
            cert_state = 2;
            esp_ble_gatts_send_indicate(gatts_if, conn_id, sfida_commands_handle,
                                        sizeof(notify_data), notify_data, false);
            break;
        }
        case 2: {
            if (datalen < (int)sizeof(struct next_challenge)) {
                ESP_LOGE(PROTO_TAG, "Pairing failed at challenge #2: expected %d bytes from app, got %d",
                         (int)sizeof(struct next_challenge), datalen);
                break;
            }
            ESP_LOGI(PROTO_TAG, "Received app challenge #2 (%d bytes)", datalen);
            uint8_t temp[20];
            memset(temp, 0, sizeof(temp));
            if (!pgp_decrypt_next(data, session_key, temp + 4)) {
                ESP_LOGE(PROTO_TAG, "Pairing failed: challenge #2 signature mismatch (check MAC, DEVICE_KEY, and BLOB in secrets.c)");
                cert_state = 0;
                break;
            }
            ESP_LOG_BUFFER_HEX(PROTO_TAG, temp, sizeof(temp));

            has_reconnect_key = 1;
            pgp_generate_nonce(reconnect_challenge);
            pgp_generate_nonce(reconnect_challenge + 16);

            uint8_t notify_data[4] = {0x04, 0x00, 0x23, 0x00};
            cert_state = 6;
            esp_ble_gatts_send_indicate(gatts_if, conn_id, sfida_commands_handle,
                                        sizeof(notify_data), notify_data, false);
            break;
        }
        case 3: {
            if (datalen == 20) {
                ESP_LOG_BUFFER_HEX(PROTO_TAG, data, datalen);
                uint8_t notify_data[4] = {0x04, 0x00, 0x01, 0x00};
                esp_ble_gatts_send_indicate(gatts_if, conn_id, sfida_commands_handle,
                                            sizeof(notify_data), notify_data, false);
                cert_state = 4;
            } else {
                ESP_LOGE(PROTO_TAG, "Reconnect failed at start: expected 20 bytes from app, got %d", datalen);
            }
            break;
        }
        case 4: {
            if (datalen < 36) {
                ESP_LOGE(PROTO_TAG, "Reconnect failed: expected 36-byte challenge from app, got %d", datalen);
                break;
            }
            memset(pgp_cert_buffer, 0, 4);
            pgp_generate_reconnect_response(session_key, data + 4, pgp_cert_buffer + 4);
            pgp_cert_buffer[0] = 5;

            ESP_LOG_BUFFER_HEX(PROTO_TAG, pgp_cert_buffer, 20);

            uint8_t notify_data[4] = {0x05, 0x00, 0x00, 0x00};
            esp_ble_gatts_set_attr_value(sfida_to_central_handle, 20, pgp_cert_buffer);
            esp_ble_gatts_send_indicate(gatts_if, conn_id, sfida_commands_handle,
                                        sizeof(notify_data), notify_data, false);
            cert_state = 5;
            break;
        }
        case 5: {
            if (datalen == 5) {
                uint8_t notify_data[4] = {0x04, 0x00, 0x02, 0x00};
                esp_ble_gatts_send_indicate(gatts_if, conn_id, sfida_commands_handle,
                                            sizeof(notify_data), notify_data, false);
                cert_state = 6;
            } else {
                ESP_LOGE(PROTO_TAG, "Reconnect failed at confirmation: expected 5 bytes from app, got %d", datalen);
            }
            break;
        }
        default:
            ESP_LOGW(PROTO_TAG, "Ignored unexpected pairing write during \"%s\" (state %d)",
                     pgp_protocol_state_name(cert_state), cert_state);
            break;
    }
}
