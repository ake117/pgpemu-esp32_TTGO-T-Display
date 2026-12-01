#ifndef __PGP_BLE_NAMES_H__
#define __PGP_BLE_NAMES_H__

#include <stdint.h>
#include "driver/uart.h"
#include "esp_bt_defs.h"
#include "esp_gap_ble_api.h"
#include "esp_gatt_defs.h"
#include "esp_gatts_api.h"
#include "esp_idf_version.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Return a plain-English description for an ESP-IDF GATTS callback event. */
static inline const char *pgp_gatts_event_name(esp_gatts_cb_event_t event)
{
    switch (event) {
        case ESP_GATTS_REG_EVT:                 return "GATT app registered";
        case ESP_GATTS_READ_EVT:                return "Phone read characteristic";
        case ESP_GATTS_WRITE_EVT:               return "Phone wrote characteristic";
        case ESP_GATTS_EXEC_WRITE_EVT:          return "Phone finished long write";
        case ESP_GATTS_MTU_EVT:                 return "Bluetooth MTU negotiated";
        case ESP_GATTS_CONF_EVT:                return "Phone confirmed notification";
        case ESP_GATTS_UNREG_EVT:               return "GATT app unregistered";
        case ESP_GATTS_CREATE_EVT:              return "GATT service created";
        case ESP_GATTS_ADD_INCL_SRVC_EVT:       return "Included GATT service added";
        case ESP_GATTS_ADD_CHAR_EVT:            return "GATT characteristic added";
        case ESP_GATTS_ADD_CHAR_DESCR_EVT:      return "GATT descriptor added";
        case ESP_GATTS_DELETE_EVT:              return "GATT service deleted";
        case ESP_GATTS_START_EVT:               return "GATT service started";
        case ESP_GATTS_STOP_EVT:                return "GATT service stopped";
        case ESP_GATTS_CONNECT_EVT:             return "Phone connected";
        case ESP_GATTS_DISCONNECT_EVT:          return "Phone disconnected";
        case ESP_GATTS_OPEN_EVT:                return "GATT peer connection opened";
        case ESP_GATTS_CANCEL_OPEN_EVT:         return "GATT peer connection cancelled";
        case ESP_GATTS_CLOSE_EVT:               return "GATT connection closed";
        case ESP_GATTS_LISTEN_EVT:              return "GATT server listening";
        case ESP_GATTS_CONGEST_EVT:             return "Bluetooth link congestion changed";
        case ESP_GATTS_RESPONSE_EVT:            return "Bluetooth response sent";
        case ESP_GATTS_CREAT_ATTR_TAB_EVT:      return "GATT service table created";
        case ESP_GATTS_SET_ATTR_VAL_EVT:        return "Characteristic value updated";
        case ESP_GATTS_SEND_SERVICE_CHANGE_EVT: return "Service change sent to phone";
        default:                                return "Unknown GATT server event";
    }
}

/** Return a plain-English description for an ESP-IDF GAP BLE callback event. */
static inline const char *pgp_gap_event_name(esp_gap_ble_cb_event_t event)
{
    switch (event) {
        case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:          return "Advertising data ready";
        case ESP_GAP_BLE_SCAN_RSP_DATA_SET_COMPLETE_EVT:     return "Scan response data ready";
        case ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT:        return "Scan parameters ready";
        case ESP_GAP_BLE_SCAN_RESULT_EVT:                    return "Scan result received";
        case ESP_GAP_BLE_ADV_DATA_RAW_SET_COMPLETE_EVT:      return "Raw advertising data ready";
        case ESP_GAP_BLE_SCAN_RSP_DATA_RAW_SET_COMPLETE_EVT: return "Raw scan response data ready";
        case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:             return "Advertising start completed";
        case ESP_GAP_BLE_SCAN_START_COMPLETE_EVT:            return "Scan start completed";
        case ESP_GAP_BLE_AUTH_CMPL_EVT:                      return "Bluetooth pairing/auth completed";
        case ESP_GAP_BLE_KEY_EVT:                            return "Bluetooth pairing key exchanged";
        case ESP_GAP_BLE_SEC_REQ_EVT:                        return "Bluetooth security request received";
        case ESP_GAP_BLE_PASSKEY_NOTIF_EVT:                  return "Passkey notification";
        case ESP_GAP_BLE_PASSKEY_REQ_EVT:                    return "Passkey requested";
        case ESP_GAP_BLE_OOB_REQ_EVT:                        return "Out-of-band pairing requested";
        case ESP_GAP_BLE_LOCAL_IR_EVT:                       return "Local identity root key ready";
        case ESP_GAP_BLE_LOCAL_ER_EVT:                       return "Local encryption root key ready";
        case ESP_GAP_BLE_NC_REQ_EVT:                         return "Numeric comparison requested";
        case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:              return "Advertising stopped";
        case ESP_GAP_BLE_SCAN_STOP_COMPLETE_EVT:             return "Scan stopped";
        case ESP_GAP_BLE_SET_STATIC_RAND_ADDR_EVT:           return "Static random address set";
        case ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT:             return "Connection parameters updated";
        case ESP_GAP_BLE_SET_PKT_LENGTH_COMPLETE_EVT:        return "Packet length updated";
        case ESP_GAP_BLE_SET_LOCAL_PRIVACY_COMPLETE_EVT:     return "Local privacy setting updated";
        case ESP_GAP_BLE_REMOVE_BOND_DEV_COMPLETE_EVT:       return "Bonded device removed";
        case ESP_GAP_BLE_CLEAR_BOND_DEV_COMPLETE_EVT:        return "All bonded devices cleared";
        case ESP_GAP_BLE_GET_BOND_DEV_COMPLETE_EVT:          return "Bonded device list retrieved";
        case ESP_GAP_BLE_READ_RSSI_COMPLETE_EVT:             return "Signal strength (RSSI) read";
        case ESP_GAP_BLE_UPDATE_WHITELIST_COMPLETE_EVT:      return "Whitelist updated";
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
        case ESP_GAP_BLE_PHY_UPDATE_COMPLETE_EVT:            return "Bluetooth PHY speed updated";
        case ESP_GAP_BLE_GET_DEV_NAME_COMPLETE_EVT:          return "Device name retrieved";
#endif
        default:                                             return "Other Bluetooth GAP event";
    }
}

/** Return a plain-English description for an esp_gatt_status_t code. */
static inline const char *pgp_gatt_status_name(esp_gatt_status_t status)
{
    switch (status) {
        case ESP_GATT_OK:                   return "Success";
        case ESP_GATT_INVALID_HANDLE:       return "Invalid GATT attribute handle";
        case ESP_GATT_READ_NOT_PERMIT:      return "Read is not permitted on this characteristic";
        case ESP_GATT_WRITE_NOT_PERMIT:     return "Write is not permitted on this characteristic";
        case ESP_GATT_INVALID_PDU:          return "Malformed Bluetooth GATT packet (invalid PDU)";
        case ESP_GATT_INSUF_AUTHENTICATION: return "Phone has not authenticated/paired yet";
        case ESP_GATT_REQ_NOT_SUPPORTED:    return "GATT request is not supported";
        case ESP_GATT_INVALID_OFFSET:       return "Write offset is out of bounds";
        case ESP_GATT_INSUF_AUTHORIZATION:  return "Phone is not authorized for this action";
        case ESP_GATT_PREPARE_Q_FULL:       return "Too many queued long-write chunks";
        case ESP_GATT_NOT_FOUND:            return "Requested GATT attribute was not found";
        case ESP_GATT_NOT_LONG:             return "Characteristic does not support long writes";
        case ESP_GATT_INSUF_KEY_SIZE:       return "Encryption key is too weak";
        case ESP_GATT_INVALID_ATTR_LEN:     return "Data length is invalid for this characteristic";
        case ESP_GATT_ERR_UNLIKELY:         return "Unexpected Bluetooth stack error";
        case ESP_GATT_INSUF_ENCRYPTION:     return "Bluetooth connection is not encrypted yet";
        case ESP_GATT_UNSUPPORT_GRP_TYPE:   return "Unsupported GATT service group type";
        case ESP_GATT_INSUF_RESOURCE:       return "Insufficient Bluetooth stack resources";
        case ESP_GATT_NO_RESOURCES:         return "Out of memory/resources in GATT server";
        case ESP_GATT_INTERNAL_ERROR:       return "Internal Bluetooth stack error";
        case ESP_GATT_WRONG_STATE:          return "Bluetooth stack is in the wrong state";
        case ESP_GATT_DB_FULL:              return "GATT service database is full";
        case ESP_GATT_BUSY:                 return "Bluetooth stack is busy; try again";
        case ESP_GATT_ERROR:                return "General Bluetooth GATT error";
        case ESP_GATT_CMD_STARTED:          return "GATT command started";
        case ESP_GATT_ILLEGAL_PARAMETER:    return "Invalid parameter passed to GATT";
        case ESP_GATT_PENDING:              return "GATT operation is still pending";
        case ESP_GATT_AUTH_FAIL:            return "Bluetooth authentication failed";
        case ESP_GATT_MORE:                 return "More GATT data available";
        case ESP_GATT_INVALID_CFG:          return "Invalid GATT client configuration";
        case ESP_GATT_SERVICE_STARTED:      return "GATT service already started";
        case ESP_GATT_ENCRYPTED_NO_MITM:    return "Encrypted without MITM protection";
        case ESP_GATT_NOT_ENCRYPTED:        return "Link is not encrypted";
        case ESP_GATT_CONGESTED:            return "Bluetooth link is congested (too much traffic)";
        case ESP_GATT_DUP_REG:              return "GATT app is already registered";
        case ESP_GATT_ALREADY_OPEN:         return "GATT connection is already open";
        case ESP_GATT_CANCEL:               return "GATT operation was cancelled";
        case ESP_GATT_STACK_RSP:            return "Handled by Bluetooth stack";
        case ESP_GATT_APP_RSP:              return "Handled by application";
        case ESP_GATT_UNKNOWN_ERROR:        return "Unknown GATT error";
        case ESP_GATT_CCC_CFG_ERR:          return "Notifications/indications are not enabled by the phone";
        case ESP_GATT_PRC_IN_PROGRESS:      return "Another GATT operation is already in progress";
        case ESP_GATT_OUT_OF_RANGE:         return "Value is out of range";
        default:                            return "Unrecognized GATT status";
    }
}

/** Return a plain-English description for an esp_bt_status_t code. */
static inline const char *pgp_bt_status_name(esp_bt_status_t status)
{
    switch (status) {
        case ESP_BT_STATUS_SUCCESS:                   return "Success";
        case ESP_BT_STATUS_FAIL:                      return "Operation failed";
        case ESP_BT_STATUS_NOT_READY:                 return "Bluetooth controller is not ready";
        case ESP_BT_STATUS_NOMEM:                     return "Out of memory in Bluetooth stack";
        case ESP_BT_STATUS_BUSY:                      return "Bluetooth stack is busy";
        case ESP_BT_STATUS_DONE:                      return "Operation already completed";
        case ESP_BT_STATUS_UNSUPPORTED:               return "Feature not supported";
        case ESP_BT_STATUS_PARM_INVALID:              return "Invalid Bluetooth parameter";
        case ESP_BT_STATUS_UNHANDLED:                 return "Request was not handled";
        case ESP_BT_STATUS_AUTH_FAILURE:              return "Bluetooth authentication failed";
        case ESP_BT_STATUS_RMT_DEV_DOWN:              return "Phone is unreachable or turned off Bluetooth";
        case ESP_BT_STATUS_AUTH_REJECTED:             return "Phone rejected authentication";
        case ESP_BT_STATUS_INVALID_STATIC_RAND_ADDR:  return "Invalid static random address";
        case ESP_BT_STATUS_PENDING:                   return "Operation pending";
        case ESP_BT_STATUS_UNACCEPT_CONN_INTERVAL:    return "Phone rejected the requested connection interval";
        case ESP_BT_STATUS_PARAM_OUT_OF_RANGE:        return "Bluetooth parameter out of range";
        case ESP_BT_STATUS_TIMEOUT:                   return "Bluetooth operation timed out";
        case ESP_BT_STATUS_MEMORY_FULL:               return "Bluetooth memory is full";
        case ESP_BT_STATUS_EIR_TOO_LARGE:             return "Advertising data exceeds 31-byte limit";
        case ESP_BT_STATUS_HCI_NO_CONNECTION:         return "No active Bluetooth connection";
        case ESP_BT_STATUS_HCI_HW_FAILURE:            return "Bluetooth radio hardware failure";
        case ESP_BT_STATUS_HCI_PAGE_TIMEOUT:          return "Phone did not respond in time";
        case ESP_BT_STATUS_HCI_AUTH_FAILURE:          return "Bluetooth link authentication failed";
        case ESP_BT_STATUS_HCI_KEY_MISSING:           return "Saved pairing key is missing on phone or ESP32";
        case ESP_BT_STATUS_HCI_CONNECTION_TOUT:       return "Bluetooth connection timed out";
        case ESP_BT_STATUS_HCI_COMMAND_DISALLOWED:    return "Bluetooth command not allowed in current state";
        case ESP_BT_STATUS_HCI_PEER_USER:             return "Phone closed the Bluetooth connection";
        case ESP_BT_STATUS_HCI_PEER_POWER_OFF:        return "Phone turned off Bluetooth or powered down";
        case ESP_BT_STATUS_HCI_CONN_CAUSE_LOCAL_HOST: return "ESP32 closed the Bluetooth connection";
        case ESP_BT_STATUS_HCI_REPEATED_ATTEMPTS:     return "Too many failed pairing attempts; wait before retrying";
        case ESP_BT_STATUS_HCI_PAIRING_NOT_ALLOWED:   return "Pairing is not allowed by the phone";
        case ESP_BT_STATUS_HCI_UNACCEPT_CONN_INTERVAL:return "Unacceptable connection interval";
        case ESP_BT_STATUS_HCI_CONN_TOUT_DUE_TO_MIC_FAILURE: return "Connection dropped due to encryption check failure";
        case ESP_BT_STATUS_HCI_CONN_FAILED_ESTABLISHMENT:    return "Failed to establish Bluetooth connection";
        default:                                      return "Unrecognized Bluetooth status";
    }
}

/** Return a plain-English description for a GATT disconnect reason. */
static inline const char *pgp_gatt_conn_reason_name(esp_gatt_conn_reason_t reason)
{
    switch (reason) {
        case ESP_GATT_CONN_UNKNOWN:              return "Unknown reason";
        case ESP_GATT_CONN_L2C_FAILURE:          return "Bluetooth L2CAP link failure";
        case ESP_GATT_CONN_TIMEOUT:              return "Connection timed out (phone out of range or Bluetooth turned off)";
        case ESP_GATT_CONN_TERMINATE_PEER_USER:  return "Phone closed the connection";
        case ESP_GATT_CONN_TERMINATE_LOCAL_HOST: return "ESP32 closed the connection";
        case ESP_GATT_CONN_FAIL_ESTABLISH:       return "Failed to establish connection with phone";
        case ESP_GATT_CONN_LMP_TIMEOUT:          return "Bluetooth link supervision timed out";
        case ESP_GATT_CONN_CONN_CANCEL:          return "Connection attempt was cancelled";
        case ESP_GATT_CONN_NONE:                 return "No active connection";
        default:                                 return "Unrecognized disconnect reason";
    }
}

/** Return a plain-English description for a BLE pairing/auth mode. */
static inline const char *pgp_auth_mode_name(esp_ble_auth_req_t auth_mode)
{
    switch (auth_mode) {
        case ESP_LE_AUTH_NO_BOND:          return "No bonding";
        case ESP_LE_AUTH_BOND:             return "Bonded";
        case ESP_LE_AUTH_REQ_MITM:         return "MITM protection";
        case ESP_LE_AUTH_REQ_BOND_MITM:    return "Bonded with MITM protection";
        case ESP_LE_AUTH_REQ_SC_ONLY:      return "Secure Connections";
        case ESP_LE_AUTH_REQ_SC_BOND:      return "Secure Connections + Bonded";
        case ESP_LE_AUTH_REQ_SC_MITM:      return "Secure Connections + MITM";
        case ESP_LE_AUTH_REQ_SC_MITM_BOND: return "Secure Connections + Bonded + MITM";
        default:                           return "Custom security mode";
    }
}

/** Return a plain-English description for a BLE pairing/auth failure reason. */
static inline const char *pgp_auth_fail_reason_name(uint8_t reason)
{
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
    switch ((esp_ble_auth_fail_rsn_t)reason) {
        case ESP_AUTH_SMP_PASSKEY_FAIL:           return "Passkey entry failed";
        case ESP_AUTH_SMP_OOB_FAIL:               return "Out-of-band pairing data is unavailable";
        case ESP_AUTH_SMP_PAIR_AUTH_FAIL:         return "Phone rejected the pairing security requirements";
        case ESP_AUTH_SMP_CONFIRM_VALUE_FAIL:     return "Pairing confirmation value did not match";
        case ESP_AUTH_SMP_PAIR_NOT_SUPPORT:       return "Phone does not allow pairing";
        case ESP_AUTH_SMP_ENC_KEY_SIZE:           return "Negotiated encryption key size is too short";
        case ESP_AUTH_SMP_INVALID_CMD:            return "Unsupported pairing command received";
        case ESP_AUTH_SMP_UNKNOWN_ERR:            return "Unspecified pairing error";
        case ESP_AUTH_SMP_REPEATED_ATTEMPT:       return "Too many failed pairing attempts; wait a moment and try again";
        case ESP_AUTH_SMP_INVALID_PARAMETERS:     return "Invalid pairing parameters received";
        case ESP_AUTH_SMP_DHKEY_CHK_FAIL:         return "Secure pairing key check failed";
        case ESP_AUTH_SMP_NUM_COMP_FAIL:          return "Numeric comparison did not match";
        case ESP_AUTH_SMP_INTERNAL_ERR:           return "Internal pairing error in Bluetooth stack";
        case ESP_AUTH_SMP_UNKNOWN_IO:             return "Incompatible IO capabilities for pairing";
        case ESP_AUTH_SMP_INIT_FAIL:              return "Could not start Bluetooth pairing";
        case ESP_AUTH_SMP_CONFIRM_FAIL:           return "Pairing confirmation failed";
        case ESP_AUTH_SMP_BUSY:                   return "Another pairing request is already in progress";
        case ESP_AUTH_SMP_ENC_FAIL:               return "Bluetooth controller failed to enable encryption";
        case ESP_AUTH_SMP_RSP_TIMEOUT:            return "Pairing timed out waiting for the phone to respond";
        case ESP_AUTH_SMP_DIV_NOT_AVAIL:          return "Saved encryption key is missing; unpair on phone and retry";
        case ESP_AUTH_SMP_UNSPEC_ERR:             return "Unspecified pairing failure";
        case ESP_AUTH_SMP_CONN_TOUT:              return "Connection timed out during pairing";
        default:                                  return "Other Bluetooth pairing failure";
    }
#else
    (void)reason;
    return "Bluetooth pairing failure";
#endif
}

/** Return a plain-English name for a UART driver event type. */
static inline const char *pgp_uart_event_name(uart_event_type_t type)
{
    switch (type) {
        case UART_DATA:        return "Serial data received";
        case UART_BREAK:       return "Serial break signal";
        case UART_BUFFER_FULL: return "Serial input buffer full";
        case UART_FIFO_OVF:    return "Serial hardware FIFO overflow";
        case UART_FRAME_ERR:   return "Serial framing error";
        case UART_PARITY_ERR:  return "Serial parity error";
        case UART_DATA_BREAK:  return "Serial TX data break";
        case UART_PATTERN_DET: return "Serial pattern detected";
        default:               return "Unknown serial event";
    }
}

#ifdef __cplusplus
}
#endif

#endif /* __PGP_BLE_NAMES_H__ */
