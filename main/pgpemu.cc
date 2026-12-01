#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/uart.h"
#include "esp_system.h"
#include "esp_mac.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_bt.h"
#include "esp_bt_defs.h"
#include "esp_gatt_defs.h"
#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_bt_main.h"
#include "esp_gatt_common_api.h"

#include "pgpemu.h"
#include "pgp_ble_names.h"
#include "pgp_battery.h"
#include "pgp_buttons.h"
#include "pgp_display.h"
#include "pgp_protocol.h"
#include "pgp_ui.h"
#include "secrets.h"

#define GATTS_TABLE_TAG         "PGPEMU"
#define EX_UART_NUM             UART_NUM_0

#define PROFILE_NUM             1
#define PROFILE_APP_IDX         0
#define ESP_APP_ID              0x55
#define PGP_DEVICE_NAME         "Pokemon GO Plus"

#define BATTERY_INST_ID         0
#define LED_BUTTON_INST_ID      1
#define CERT_INST_ID            2

#define MAX_VALUE_LENGTH        500
#define PREPARE_BUF_MAX_SIZE    1024
#define CHAR_DECLARATION_SIZE   (sizeof(uint8_t))

#define ADV_CONFIG_FLAG         (1 << 0)
#define SCAN_RSP_CONFIG_FLAG    (1 << 1)

#define AUTO_BTN_DELAY_MS       150
#define AUTO_BTN_HOLD_MS        200

#define BUF_SIZE                (1024)
#define RD_BUF_SIZE             (BUF_SIZE)

static uint8_t adv_config_done = 0;

static uint16_t battery_handle_table[BATTERY_LAST_IDX];
static uint16_t led_button_handle_table[LED_BUTTON_LAST_IDX];
static uint16_t certificate_handle_table[CERT_LAST_IDX];

static uint16_t last_conn_id = 0;
static esp_gatt_if_t last_if = 0;

// In ESP32, bt_mac is base_mac + 2
static uint8_t mac[6];
static uint8_t bt_mac[6];

static volatile bool battery_notify_enabled = false;
static volatile bool button_notify_enabled = false;
static uint8_t battery_char_value[1] = {0x60};

static QueueHandle_t button_queue = NULL;
static QueueHandle_t uart0_queue = NULL;
static const char *UART_TAG = "uart_events";

typedef struct {
    uint16_t handle;
    uint8_t *prepare_buf;
    int      prepare_len;
} prepare_type_env_t;

static prepare_type_env_t prepare_write_env;

static uint8_t raw_adv_data[] = {
    /* flags */
    0x02, 0x01, 0x06,
    /* device name */
    0x10, 0x09, 'P', 'o', 'k', 'e', 'm', 'o', 'n', ' ', 'G', 'O', ' ', 'P', 'l', 'u', 's',
    0x06, 0x20, 0x62, 0x04, 0xC5, 0x21, 0x00
};

static uint8_t raw_scan_rsp_data[] = {
    /* flags */
    0x02, 0x01, 0x06,
    /* tx power */
    0x02, 0x0a, 0xeb,
    /* service uuid */
    0x03, 0x03, 0xFF, 0x00
};

static esp_ble_adv_params_t adv_params = {
    .adv_int_min       = 0x20,
    .adv_int_max       = 0x40,
    .adv_type          = ADV_TYPE_IND,
    .own_addr_type     = BLE_ADDR_TYPE_PUBLIC,
    .peer_addr         = { 0 },
    .peer_addr_type    = BLE_ADDR_TYPE_PUBLIC,
    .channel_map       = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

struct gatts_profile_inst {
    esp_gatts_cb_t gatts_cb;
    uint16_t gatts_if;
    uint16_t app_id;
    uint16_t conn_id;
    uint16_t service_handle;
    esp_gatt_srvc_id_t service_id;
    uint16_t char_handle;
    esp_bt_uuid_t char_uuid;
    esp_gatt_perm_t perm;
    esp_gatt_char_prop_t property;
    uint16_t descr_handle;
    esp_bt_uuid_t descr_uuid;
};

static void gatts_profile_event_handler(esp_gatts_cb_event_t event,
                                        esp_gatt_if_t gatts_if,
                                        esp_ble_gatts_cb_param_t *param);

static struct gatts_profile_inst pgp_profile_tab[PROFILE_NUM];

static void init_pgp(void)
{
    memset(&pgp_profile_tab, 0, sizeof(pgp_profile_tab));
    pgp_profile_tab[PROFILE_APP_IDX].gatts_cb = gatts_profile_event_handler;
    pgp_profile_tab[PROFILE_APP_IDX].gatts_if = ESP_GATT_IF_NONE;
}

static const uint16_t primary_service_uuid         = ESP_GATT_UUID_PRI_SERVICE;
static const uint16_t character_declaration_uuid   = ESP_GATT_UUID_CHAR_DECLARE;
static const uint16_t character_client_config_uuid = ESP_GATT_UUID_CHAR_CLIENT_CONFIG;
static const uint8_t char_prop_read                = ESP_GATT_CHAR_PROP_BIT_READ;
static const uint8_t char_prop_write               = ESP_GATT_CHAR_PROP_BIT_WRITE;
static const uint8_t char_prop_read_notify         = ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY;
static const uint8_t char_prop_notify              = ESP_GATT_CHAR_PROP_BIT_NOTIFY;
static const uint8_t dummy_value[2]                = {0x00, 0x00};

static const uint16_t GATTS_SERVICE_UUID_BATTERY      = 0x180f;
static const uint16_t GATTS_CHAR_UUID_BATTERY_LEVEL   = 0x2a19;

static const esp_gatts_attr_db_t gatt_db_battery[BATTERY_LAST_IDX] = {
    [IDX_BATTERY_SVC] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&primary_service_uuid, ESP_GATT_PERM_READ,
      sizeof(uint16_t), sizeof(GATTS_SERVICE_UUID_BATTERY), (uint8_t *)&GATTS_SERVICE_UUID_BATTERY}},

    [IDX_CHAR_BATTERY_LEVEL] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ,
      CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE, (uint8_t *)&char_prop_read_notify}},

    [IDX_CHAR_BATTERY_LEVEL_VAL] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&GATTS_CHAR_UUID_BATTERY_LEVEL, ESP_GATT_PERM_READ,
      MAX_VALUE_LENGTH, sizeof(battery_char_value), (uint8_t *)battery_char_value}},

    [IDX_CHAR_BATTERY_LEVEL_CFG] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_client_config_uuid, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
      sizeof(uint16_t), sizeof(dummy_value), (uint8_t *)dummy_value}},
};

// UUIDs in reversed byte order
static uint8_t GATTS_SERVICE_UUID_LED_BUTTON[ESP_UUID_LEN_128]   = {0xeb, 0x9a, 0x93, 0xb9, 0xb5, 0x82, 0x4c, 0x5c, 0xa3, 0x63, 0xcb, 0x67, 0x62, 0x4, 0xc5, 0x21};
static uint8_t GATTS_CHAR_UUID_LED[ESP_UUID_LEN_128]             = {0xec, 0x9a, 0x93, 0xb9, 0xb5, 0x82, 0x4c, 0x5c, 0xa3, 0x63, 0xcb, 0x67, 0x62, 0x4, 0xc5, 0x21};
static uint8_t GATTS_CHAR_UUID_BUTTON[ESP_UUID_LEN_128]          = {0xed, 0x9a, 0x93, 0xb9, 0xb5, 0x82, 0x4c, 0x5c, 0xa3, 0x63, 0xcb, 0x67, 0x62, 0x4, 0xc5, 0x21};
static uint8_t GATTS_CHAR_UUID_UNKNOWN[ESP_UUID_LEN_128]         = {0xee, 0x9a, 0x93, 0xb9, 0xb5, 0x82, 0x4c, 0x5c, 0xa3, 0x63, 0xcb, 0x67, 0x62, 0x4, 0xc5, 0x21};
static uint8_t GATTS_CHAR_UUID_UPDATE_REQUEST[ESP_UUID_LEN_128]  = {0xef, 0x9a, 0x93, 0xb9, 0xb5, 0x82, 0x4c, 0x5c, 0xa3, 0x63, 0xcb, 0x67, 0x62, 0x4, 0xc5, 0x21};
static uint8_t GATTS_CHAR_UUID_FW_VERSION[ESP_UUID_LEN_128]      = {0xf0, 0x9a, 0x93, 0xb9, 0xb5, 0x82, 0x4c, 0x5c, 0xa3, 0x63, 0xcb, 0x67, 0x62, 0x4, 0xc5, 0x21};

static const uint8_t led_char_value[100] = { 0 };
static const uint8_t button_value[2] = { 0 };

static uint8_t GATTS_SERVICE_UUID_CERTIFICATE[ESP_UUID_LEN_128]      = {0x37, 0x8e, 0xd, 0xef, 0x8e, 0x8b, 0x7f, 0xab, 0x33, 0x44, 0x89, 0x5b, 0x9, 0x77, 0xe8, 0xbb};
static uint8_t GATTS_CHAR_UUID_CENTRAL_TO_SFIDA[ESP_UUID_LEN_128]    = {0x38, 0x8e, 0xd, 0xef, 0x8e, 0x8b, 0x7f, 0xab, 0x33, 0x44, 0x89, 0x5b, 0x9, 0x77, 0xe8, 0xbb};
static uint8_t GATTS_CHAR_UUID_SFIDA_COMMANDS[ESP_UUID_LEN_128]      = {0x39, 0x8e, 0xd, 0xef, 0x8e, 0x8b, 0x7f, 0xab, 0x33, 0x44, 0x89, 0x5b, 0x9, 0x77, 0xe8, 0xbb};
static uint8_t GATTS_CHAR_UUID_SFIDA_TO_CENTRAL[ESP_UUID_LEN_128]    = {0x3a, 0x8e, 0xd, 0xef, 0x8e, 0x8b, 0x7f, 0xab, 0x33, 0x44, 0x89, 0x5b, 0x9, 0x77, 0xe8, 0xbb};

static const esp_gatts_attr_db_t gatt_db_led_button[LED_BUTTON_LAST_IDX] = {
    [IDX_LED_BUTTON_SVC] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&primary_service_uuid, ESP_GATT_PERM_READ,
       ESP_UUID_LEN_128, ESP_UUID_LEN_128, (uint8_t *)&GATTS_SERVICE_UUID_LED_BUTTON}},

    [IDX_CHAR_LED] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ,
      CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE, (uint8_t *)&char_prop_write}},
    [IDX_CHAR_LED_VAL] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_128, (uint8_t *)&GATTS_CHAR_UUID_LED, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
      MAX_VALUE_LENGTH, sizeof(led_char_value), (uint8_t *)led_char_value}},

    [IDX_CHAR_BUTTON] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ,
      CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE, (uint8_t *)&char_prop_notify}},
    [IDX_CHAR_BUTTON_VAL] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_128, (uint8_t *)&GATTS_CHAR_UUID_BUTTON, ESP_GATT_PERM_READ,
      MAX_VALUE_LENGTH, sizeof(button_value), (uint8_t *)button_value}},
    [IDX_CHAR_BUTTON_CFG] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_client_config_uuid, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
      sizeof(uint16_t), sizeof(dummy_value), (uint8_t *)dummy_value}},

    [IDX_CHAR_UNKNOWN] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ,
      CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE, (uint8_t *)&char_prop_write}},
    [IDX_CHAR_UNKNOWN_VAL] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_128, (uint8_t *)&GATTS_CHAR_UUID_UNKNOWN, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
      MAX_VALUE_LENGTH, sizeof(led_char_value), (uint8_t *)led_char_value}},

    [IDX_CHAR_UPDATE_REQUEST] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ,
      CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE, (uint8_t *)&char_prop_write}},
    [IDX_CHAR_UPDATE_REQUEST_VAL] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_128, (uint8_t *)&GATTS_CHAR_UUID_UPDATE_REQUEST, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
      MAX_VALUE_LENGTH, sizeof(led_char_value), (uint8_t *)led_char_value}},

    [IDX_CHAR_FW_VERSION] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ,
      CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE, (uint8_t *)&char_prop_read}},
    [IDX_CHAR_FW_VERSION_VAL] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_128, (uint8_t *)&GATTS_CHAR_UUID_FW_VERSION, ESP_GATT_PERM_READ,
      MAX_VALUE_LENGTH, sizeof(led_char_value), (uint8_t *)led_char_value}},
};

static const esp_gatts_attr_db_t gatt_db_certificate[CERT_LAST_IDX] = {
    [IDX_CERT_SVC] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&primary_service_uuid, ESP_GATT_PERM_READ,
       ESP_UUID_LEN_128, ESP_UUID_LEN_128, (uint8_t *)&GATTS_SERVICE_UUID_CERTIFICATE}},

    [IDX_CHAR_CENTRAL_TO_SFIDA] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ,
      CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE, (uint8_t *)&char_prop_write}},
    [IDX_CHAR_CENTRAL_TO_SFIDA_VAL] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_128, (uint8_t *)&GATTS_CHAR_UUID_CENTRAL_TO_SFIDA, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
      MAX_VALUE_LENGTH, sizeof(led_char_value), (uint8_t *)led_char_value}},

    [IDX_CHAR_SFIDA_COMMANDS] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ,
      CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE, (uint8_t *)&char_prop_notify}},
    [IDX_CHAR_SFIDA_COMMANDS_VAL] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_128, (uint8_t *)&GATTS_CHAR_UUID_SFIDA_COMMANDS, ESP_GATT_PERM_READ,
      MAX_VALUE_LENGTH, sizeof(led_char_value), (uint8_t *)led_char_value}},
    [IDX_CHAR_SFIDA_COMMANDS_CFG] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_client_config_uuid, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
      sizeof(uint16_t), sizeof(dummy_value), (uint8_t *)dummy_value}},

    [IDX_CHAR_SFIDA_TO_CENTRAL] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ,
      CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE, (uint8_t *)&char_prop_read}},
    [IDX_CHAR_SFIDA_TO_CENTRAL_VAL] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_128, (uint8_t *)&GATTS_CHAR_UUID_SFIDA_TO_CENTRAL, ESP_GATT_PERM_READ,
      MAX_VALUE_LENGTH, sizeof(pgp_cert_buffer), (uint8_t *)pgp_cert_buffer}},
};

static const char *battery_char_names[] = {
    "BATTERY_SVC",
    "CHAR_BATTERY_LEVEL",
    "CHAR_BATTERY_LEVEL_VAL",
    "CHAR_BATTERY_LEVEL_CFG",
};

static const char *led_button_char_names[] = {
    "LED_BUTTON_SVC",
    "CHAR_LED",
    "CHAR_LED_VAL",
    "CHAR_BUTTON",
    "CHAR_BUTTON_VAL",
    "CHAR_BUTTON_CFG",
    "CHAR_UNKNOWN",
    "CHAR_UNKNOWN_VAL",
    "CHAR_UPDATE_REQUEST",
    "CHAR_UPDATE_REQUEST_VAL",
    "CHAR_FW_VERSION",
    "CHAR_FW_VERSION_VAL"
};

static const char *cert_char_names[] = {
    "CERT_SVC",
    "CHAR_CENTRAL_TO_SFIDA",
    "CHAR_CENTRAL_TO_SFIDA_VAL",
    "CHAR_SFIDA_COMMANDS",
    "CHAR_SFIDA_COMMANDS_VAL",
    "CHAR_SFIDA_COMMANDS_CFG",
    "CHAR_SFIDA_TO_CENTRAL",
    "CHAR_SFIDA_TO_CENTRAL_VAL"
};

static const char *UNKNOWN_HANDLE_NAME = "<UNKNOWN HANDLE NAME>";

static int find_handle_index(uint16_t handle, const uint16_t *handle_table, int count)
{
    for (int i = 0; i < count; i++) {
        if (handle_table[i] == handle) {
            return i;
        }
    }
    return -1;
}

static const char *char_name_from_handle(uint16_t handle)
{
    int idx = find_handle_index(handle, battery_handle_table, BATTERY_LAST_IDX);
    if (idx >= 0) {
        return battery_char_names[idx];
    }
    idx = find_handle_index(handle, led_button_handle_table, LED_BUTTON_LAST_IDX);
    if (idx >= 0) {
        return led_button_char_names[idx];
    }
    idx = find_handle_index(handle, certificate_handle_table, CERT_LAST_IDX);
    if (idx >= 0) {
        return cert_char_names[idx];
    }
    return UNKNOWN_HANDLE_NAME;
}

static void on_battery_level_updated(uint8_t percent)
{
    uint8_t prev = battery_char_value[0];
    battery_char_value[0] = percent;
    if (battery_handle_table[IDX_CHAR_BATTERY_LEVEL_VAL] != 0) {
        esp_ble_gatts_set_attr_value(
            battery_handle_table[IDX_CHAR_BATTERY_LEVEL_VAL],
            sizeof(battery_char_value),
            battery_char_value);
        if (pgp_ui_is_connected(pgp_ui_get_online_status()) &&
            battery_notify_enabled &&
            prev != percent) {
            esp_ble_gatts_send_indicate(
                last_if,
                last_conn_id,
                battery_handle_table[IDX_CHAR_BATTERY_LEVEL_VAL],
                sizeof(battery_char_value),
                battery_char_value,
                false);
        }
    }
}

static void on_manual_button_push(void)
{
    int manual_push = 1;
    if (button_queue != NULL) {
        xQueueSend(button_queue, &manual_push, 0);
    }
}

static void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
        case ESP_GAP_BLE_ADV_DATA_RAW_SET_COMPLETE_EVT:
            adv_config_done &= (~ADV_CONFIG_FLAG);
            if (adv_config_done == 0) {
                esp_ble_gap_start_advertising(&adv_params);
            }
            break;
        case ESP_GAP_BLE_SCAN_RSP_DATA_RAW_SET_COMPLETE_EVT:
            adv_config_done &= (~SCAN_RSP_CONFIG_FLAG);
            if (adv_config_done == 0) {
                esp_ble_gap_start_advertising(&adv_params);
            }
            break;
        case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
            if (param->adv_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
                ESP_LOGE(GATTS_TABLE_TAG, "Could not start Bluetooth advertising: %s",
                         pgp_bt_status_name(param->adv_start_cmpl.status));
            } else {
                ESP_LOGI(GATTS_TABLE_TAG, "Bluetooth advertising started (ready for phone to connect)");
                ESP_LOGI(GATTS_TABLE_TAG, "======================================================");
                pgp_ui_set_online_status(PGP_STATUS_ADV);
                pgp_ui_post_event(UI_EVT_ADV);
            }
            break;
        case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:
            if (param->adv_stop_cmpl.status != ESP_BT_STATUS_SUCCESS) {
                ESP_LOGE(GATTS_TABLE_TAG, "Could not stop Bluetooth advertising: %s",
                         pgp_bt_status_name(param->adv_stop_cmpl.status));
            } else {
                ESP_LOGI(GATTS_TABLE_TAG, "Bluetooth advertising stopped");
            }
            break;
        case ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT:
            if (param->update_conn_params.status != ESP_BT_STATUS_SUCCESS) {
                ESP_LOGW(GATTS_TABLE_TAG, "Bluetooth connection speed update failed: %s",
                         pgp_bt_status_name(param->update_conn_params.status));
            } else {
                ESP_LOGI(GATTS_TABLE_TAG,
                         "Bluetooth connection updated (interval=%.2f ms, latency=%d, timeout=%d ms)",
                         param->update_conn_params.conn_int * 1.25f,
                         param->update_conn_params.latency,
                         param->update_conn_params.timeout * 10);
            }
            break;
        case ESP_GAP_BLE_SEC_REQ_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "Accepting Bluetooth security request from phone");
            esp_ble_gap_security_rsp(param->ble_security.ble_req.bd_addr, true);
            break;
        case ESP_GAP_BLE_NC_REQ_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "Confirming Bluetooth numeric comparison");
            esp_ble_confirm_reply(param->ble_security.ble_req.bd_addr, true);
            break;
        case ESP_GAP_BLE_AUTH_CMPL_EVT:
            if (param->ble_security.auth_cmpl.success) {
                ESP_LOGI(GATTS_TABLE_TAG, "Bluetooth pairing succeeded (%s)",
                         pgp_auth_mode_name(param->ble_security.auth_cmpl.auth_mode));
            } else {
                ESP_LOGE(GATTS_TABLE_TAG,
                         "Bluetooth pairing failed: %s (clearing saved bond and closing connection)",
                         pgp_auth_fail_reason_name(param->ble_security.auth_cmpl.fail_reason));
                esp_ble_remove_bond_device(param->ble_security.auth_cmpl.bd_addr);
                if (pgp_ui_is_connected(pgp_ui_get_online_status()) && last_if != 0) {
                    esp_ble_gatts_close(last_if, last_conn_id);
                }
            }
            break;
        default:
            ESP_LOGD(GATTS_TABLE_TAG, "Bluetooth GAP event: %s (%d)", pgp_gap_event_name(event), event);
            break;
    }
}

static void pgp_prepare_write_event_env(esp_gatt_if_t gatts_if,
                                        prepare_type_env_t *env,
                                        esp_ble_gatts_cb_param_t *param)
{
    ESP_LOGI(GATTS_TABLE_TAG, "prepare write, handle = %d, value len = %d", param->write.handle, param->write.len);
    esp_gatt_status_t status = ESP_GATT_OK;
    if (param->write.offset > PREPARE_BUF_MAX_SIZE) {
        status = ESP_GATT_INVALID_OFFSET;
    } else if ((param->write.offset + param->write.len) > PREPARE_BUF_MAX_SIZE) {
        status = ESP_GATT_INVALID_ATTR_LEN;
    }
    if (status == ESP_GATT_OK && env->prepare_buf == NULL) {
        env->handle = param->write.handle;
        env->prepare_buf = (uint8_t *)malloc(PREPARE_BUF_MAX_SIZE * sizeof(uint8_t));
        env->prepare_len = 0;
        if (env->prepare_buf == NULL) {
            ESP_LOGE(GATTS_TABLE_TAG, "Out of memory while receiving a long Bluetooth message");
            status = ESP_GATT_NO_RESOURCES;
        }
    }
    if (param->write.need_rsp) {
        esp_gatt_rsp_t *gatt_rsp = (esp_gatt_rsp_t *)malloc(sizeof(esp_gatt_rsp_t));
        if (gatt_rsp != NULL) {
            uint16_t rsp_len = param->write.len;
            if (rsp_len > sizeof(gatt_rsp->attr_value.value)) {
                rsp_len = sizeof(gatt_rsp->attr_value.value);
            }
            gatt_rsp->attr_value.len = rsp_len;
            gatt_rsp->attr_value.handle = param->write.handle;
            gatt_rsp->attr_value.offset = param->write.offset;
            gatt_rsp->attr_value.auth_req = ESP_GATT_AUTH_REQ_NONE;
            if (rsp_len > 0 && param->write.value != NULL) {
                memcpy(gatt_rsp->attr_value.value, param->write.value, rsp_len);
            }
            esp_err_t response_err = esp_ble_gatts_send_response(
                gatts_if, param->write.conn_id, param->write.trans_id, status, gatt_rsp);
            if (response_err != ESP_OK) {
                ESP_LOGE(GATTS_TABLE_TAG, "Failed to send Bluetooth write response: %s",
                         esp_err_to_name(response_err));
            }
            free(gatt_rsp);
        } else {
            ESP_LOGE(GATTS_TABLE_TAG, "Out of memory while preparing Bluetooth write response");
        }
    }
    if (status != ESP_GATT_OK) {
        return;
    }
    memcpy(env->prepare_buf + param->write.offset, param->write.value, param->write.len);
    if (param->write.offset + param->write.len > env->prepare_len) {
        env->prepare_len = param->write.offset + param->write.len;
    }
}

static void handle_led_notify_from_app(const uint8_t *buffer, int len)
{
    if (buffer == NULL || len < 4) {
        ESP_LOGE(GATTS_TABLE_TAG, "Ignored incomplete LED/vibration command from app (%d bytes; expected at least 4)", len);
        return;
    }
    int number_of_patterns = buffer[3] & 0x1f;
    int priority = (buffer[3] >> 5) & 0x7;
    int max_patterns = (len - 4) / 3;
    if (number_of_patterns > max_patterns) {
        ESP_LOGW(GATTS_TABLE_TAG, "App requested %d LED patterns, but packet only contains %d; ignoring extra patterns",
                 number_of_patterns, max_patterns);
        number_of_patterns = max_patterns;
    }

    ESP_LOGI(GATTS_TABLE_TAG, "LED: Pattern Count=%d priority: %d", number_of_patterns, priority);
    for (int i = 0; i < number_of_patterns; i++) {
        const uint8_t *pat = &buffer[4 + 3 * i];
        uint8_t duration = pat[0];
        uint8_t red = pat[1] & 0xf;
        uint8_t green = (pat[1] >> 4) & 0xf;
        uint8_t blue = pat[2] & 0xf;
        ESP_LOGI(GATTS_TABLE_TAG, "*(%d) #%02x%02x%02x", duration, red, green, blue);
    }

    pgp_ui_post_event(UI_EVT_CATCHING);
    if (pgp_ui_get_auto_catch()) {
        ESP_LOGI(GATTS_TABLE_TAG, "Queueing auto-catch button press");
        if (button_queue != NULL && xQueueSend(button_queue, &number_of_patterns, 0) != pdTRUE) {
            ESP_LOGW(GATTS_TABLE_TAG, "Skipped auto-catch press because the button queue is full");
        }
    } else {
        ESP_LOGI(GATTS_TABLE_TAG, "Manual mode active, waiting for user button press");
    }
}

static void handle_protocol_write_and_notify(esp_gatt_if_t gatts_if,
                                             uint16_t conn_id,
                                             const uint8_t *data,
                                             int datalen)
{
    pgp_protocol_handle_write(
        gatts_if,
        conn_id,
        certificate_handle_table[IDX_CHAR_SFIDA_TO_CENTRAL_VAL],
        certificate_handle_table[IDX_CHAR_SFIDA_COMMANDS_VAL],
        data,
        datalen);

    if (pgp_protocol_is_paired() && pgp_ui_get_online_status() != PGP_STATUS_PAIRED) {
        pgp_ui_set_online_status(PGP_STATUS_PAIRED);
        pgp_ui_post_event(UI_EVT_PAIRED);
        ESP_LOGI(GATTS_TABLE_TAG, "Device paired successfully");
    }
}

static void pgp_exec_write_event_env(esp_gatt_if_t gatts_if,
                                     prepare_type_env_t *env,
                                     esp_ble_gatts_cb_param_t *param)
{
    if (param->exec_write.exec_write_flag == ESP_GATT_PREP_WRITE_EXEC && env->prepare_buf) {
        ESP_LOG_BUFFER_HEX(GATTS_TABLE_TAG, env->prepare_buf, env->prepare_len);
        ESP_LOGI(GATTS_TABLE_TAG, "WRITE EVT");

        if (certificate_handle_table[IDX_CHAR_CENTRAL_TO_SFIDA_VAL] == env->handle) {
            handle_protocol_write_and_notify(
                gatts_if,
                param->exec_write.conn_id,
                env->prepare_buf,
                env->prepare_len);
        } else if (led_button_handle_table[IDX_CHAR_LED_VAL] == env->handle) {
            handle_led_notify_from_app(env->prepare_buf, env->prepare_len);
        }
    } else {
        ESP_LOGI(GATTS_TABLE_TAG, "ESP_GATT_PREP_WRITE_CANCEL");
    }
    if (env->prepare_buf) {
        free(env->prepare_buf);
        env->prepare_buf = NULL;
    }
    env->prepare_len = 0;
}

static void gatts_profile_event_handler(esp_gatts_cb_event_t event,
                                        esp_gatt_if_t gatts_if,
                                        esp_ble_gatts_cb_param_t *param)
{
    switch (event) {
        case ESP_GATTS_REG_EVT: {
            esp_err_t ret = esp_ble_gap_set_device_name(PGP_DEVICE_NAME);
            if (ret) {
                ESP_LOGE(GATTS_TABLE_TAG, "Failed to set Bluetooth device name: %s", esp_err_to_name(ret));
            }
            ret = esp_ble_gap_config_adv_data_raw(raw_adv_data, sizeof(raw_adv_data));
            if (ret) {
                ESP_LOGE(GATTS_TABLE_TAG, "Failed to configure advertising data: %s", esp_err_to_name(ret));
            }
            adv_config_done |= ADV_CONFIG_FLAG;

            ret = esp_ble_gap_config_scan_rsp_data_raw(raw_scan_rsp_data, sizeof(raw_scan_rsp_data));
            if (ret) {
                ESP_LOGE(GATTS_TABLE_TAG, "Failed to configure scan response data: %s", esp_err_to_name(ret));
            }
            adv_config_done |= SCAN_RSP_CONFIG_FLAG;

            ret = esp_ble_gatts_create_attr_tab(gatt_db_battery, gatts_if, BATTERY_LAST_IDX, BATTERY_INST_ID);
            if (ret) {
                ESP_LOGE(GATTS_TABLE_TAG, "Failed to create Battery service table: %s", esp_err_to_name(ret));
            }
            ret = esp_ble_gatts_create_attr_tab(gatt_db_led_button, gatts_if, LED_BUTTON_LAST_IDX, LED_BUTTON_INST_ID);
            if (ret) {
                ESP_LOGE(GATTS_TABLE_TAG, "Failed to create LED/Button service table: %s", esp_err_to_name(ret));
            }
            ret = esp_ble_gatts_create_attr_tab(gatt_db_certificate, gatts_if, CERT_LAST_IDX, CERT_INST_ID);
            if (ret) {
                ESP_LOGE(GATTS_TABLE_TAG, "Failed to create Certificate service table: %s", esp_err_to_name(ret));
            }
            break;
        }
        case ESP_GATTS_READ_EVT:
            if (pgp_protocol_get_state() < 6) {
                pgp_ui_post_event(UI_EVT_CONNECTING);
            }
            ESP_LOGI(GATTS_TABLE_TAG, "Phone read %s (pairing: %s)",
                     char_name_from_handle(param->read.handle),
                     pgp_protocol_state_name(pgp_protocol_get_state()));
            if (pgp_protocol_get_state() == 1) {
                ESP_LOGI(GATTS_TABLE_TAG, "DATA SENT TO APP");
                ESP_LOG_BUFFER_HEX(GATTS_TABLE_TAG, pgp_cert_buffer, 52);
            }
            break;
        case ESP_GATTS_WRITE_EVT:
            if (pgp_protocol_get_state() < 6) {
                pgp_ui_post_event(UI_EVT_CONNECTING);
            }
            ESP_LOGI(GATTS_TABLE_TAG, "Phone wrote %s", char_name_from_handle(param->write.handle));
            if (!param->write.is_prep) {
                ESP_LOGI(GATTS_TABLE_TAG, "Write payload (%d bytes, pairing: %s)",
                         param->write.len, pgp_protocol_state_name(pgp_protocol_get_state()));
                ESP_LOG_BUFFER_HEX(GATTS_TABLE_TAG, param->write.value, param->write.len);

                if (certificate_handle_table[IDX_CHAR_SFIDA_COMMANDS_CFG] == param->write.handle) {
                    if (param->write.len < 2 || param->write.value == NULL) {
                        ESP_LOGE(GATTS_TABLE_TAG, "Phone sent invalid pairing notification setting (%d bytes; expected 2)",
                                 param->write.len);
                    } else {
                        uint16_t descr_value = param->write.value[1] << 8 | param->write.value[0];
                        if (descr_value == 0x0001) {
                            ESP_LOGI(GATTS_TABLE_TAG, "Phone enabled pairing notifications; starting handshake");
                            pgp_protocol_start_pairing(
                                gatts_if,
                                param->write.conn_id,
                                certificate_handle_table[IDX_CHAR_SFIDA_TO_CENTRAL_VAL],
                                certificate_handle_table[IDX_CHAR_SFIDA_COMMANDS_VAL]);
                        } else if (descr_value == 0x0000) {
                            ESP_LOGI(GATTS_TABLE_TAG, "Phone disabled pairing notifications");
                        }
                    }
                } else if (certificate_handle_table[IDX_CHAR_CENTRAL_TO_SFIDA_VAL] == param->write.handle) {
                    ESP_LOGI(GATTS_TABLE_TAG, "Processing pairing write (%d bytes, stage: %s)",
                             param->write.len, pgp_protocol_state_name(pgp_protocol_get_state()));
                    handle_protocol_write_and_notify(
                        gatts_if,
                        param->write.conn_id,
                        param->write.value,
                        param->write.len);
                } else if (led_button_handle_table[IDX_CHAR_LED_VAL] == param->write.handle) {
                    handle_led_notify_from_app(param->write.value, param->write.len);
                } else if (led_button_handle_table[IDX_CHAR_BUTTON_CFG] == param->write.handle) {
                    if (param->write.len >= 2 && param->write.value != NULL) {
                        uint16_t descr_value = param->write.value[1] << 8 | param->write.value[0];
                        button_notify_enabled = (descr_value == 0x0001);
                        ESP_LOGI(GATTS_TABLE_TAG, "Button notifications %s", button_notify_enabled ? "enabled" : "disabled");
                    }
                } else if (battery_handle_table[IDX_CHAR_BATTERY_LEVEL_CFG] == param->write.handle) {
                    if (param->write.len >= 2 && param->write.value != NULL) {
                        uint16_t descr_value = param->write.value[1] << 8 | param->write.value[0];
                        battery_notify_enabled = (descr_value == 0x0001);
                        ESP_LOGI(GATTS_TABLE_TAG, "Battery notifications %s", battery_notify_enabled ? "enabled" : "disabled");
                    }
                } else {
                    ESP_LOGW(GATTS_TABLE_TAG, "Phone wrote to an unexpected characteristic: %s (handle=%d)",
                             char_name_from_handle(param->write.handle), param->write.handle);
                }

                if (param->write.need_rsp) {
                    esp_err_t rsp_err = esp_ble_gatts_send_response(
                        gatts_if, param->write.conn_id, param->write.trans_id, ESP_GATT_OK, NULL);
                    if (rsp_err != ESP_OK) {
                        ESP_LOGE(GATTS_TABLE_TAG, "Failed to acknowledge Bluetooth write: %s",
                                 esp_err_to_name(rsp_err));
                    }
                }
            } else {
                pgp_prepare_write_event_env(gatts_if, &prepare_write_env, param);
            }
            break;
        case ESP_GATTS_EXEC_WRITE_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "ESP_GATTS_EXEC_WRITE_EVT");
            pgp_exec_write_event_env(gatts_if, &prepare_write_env, param);
            break;
        case ESP_GATTS_MTU_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "Bluetooth MTU set to %d bytes", param->mtu.mtu);
            break;
        case ESP_GATTS_CONF_EVT:
            if (param->conf.status != ESP_GATT_OK) {
                ESP_LOGW(GATTS_TABLE_TAG, "Phone did not confirm notification on %s: %s",
                         char_name_from_handle(param->conf.handle),
                         pgp_gatt_status_name(param->conf.status));
            } else {
                ESP_LOGD(GATTS_TABLE_TAG, "Notification confirmed on %s",
                         char_name_from_handle(param->conf.handle));
            }
            break;
        case ESP_GATTS_START_EVT:
            if (param->start.status != ESP_GATT_OK) {
                ESP_LOGE(GATTS_TABLE_TAG, "Failed to start Bluetooth service (handle=%d): %s",
                         param->start.service_handle,
                         pgp_gatt_status_name(param->start.status));
            } else {
                ESP_LOGI(GATTS_TABLE_TAG, "Bluetooth service started (handle=%d)", param->start.service_handle);
            }
            break;
        case ESP_GATTS_CONNECT_EVT: {
            pgp_ui_set_online_status(PGP_STATUS_CONNECTED);
            pgp_ui_post_event(UI_EVT_CONNECTED);
            ESP_LOGI(GATTS_TABLE_TAG, "Bluetooth connected (waiting for pairing, conn_id=%d)", param->connect.conn_id);
            ESP_LOG_BUFFER_HEX(GATTS_TABLE_TAG, param->connect.remote_bda, 6);
            esp_ble_conn_update_params_t conn_params = {};
            memcpy(conn_params.bda, param->connect.remote_bda, sizeof(esp_bd_addr_t));
            conn_params.latency = 0;
            conn_params.max_int = 0x20;    // 40ms
            conn_params.min_int = 0x10;    // 20ms
            conn_params.timeout = 400;     // 4000ms
            esp_ble_gap_update_conn_params(&conn_params);
            last_conn_id = param->connect.conn_id;
            last_if = gatts_if;
            // Do not force peripheral-initiated SMP on connect; respond via ESP_GAP_BLE_SEC_REQ_EVT if the phone requests encryption.
            break;
        }
        case ESP_GATTS_DISCONNECT_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "Phone disconnected: %s",
                     pgp_gatt_conn_reason_name(param->disconnect.reason));
            pgp_ui_set_online_status(PGP_STATUS_DISCONNECTED);
            pgp_protocol_reset();
            battery_notify_enabled = false;
            button_notify_enabled = false;
            if (button_queue != NULL) {
                xQueueReset(button_queue);
            }
            pgp_ui_post_event(UI_EVT_DISCONNECTED);
            esp_ble_gap_start_advertising(&adv_params);
            break;
        case ESP_GATTS_CREAT_ATTR_TAB_EVT: {
            if (param->add_attr_tab.status != ESP_GATT_OK) {
                ESP_LOGE(GATTS_TABLE_TAG, "Failed to create Bluetooth service table: %s",
                         pgp_gatt_status_name(param->add_attr_tab.status));
                break;
            }
            int found = 0;
            if (param->add_attr_tab.svc_uuid.len == ESP_UUID_LEN_16 &&
                param->add_attr_tab.svc_uuid.uuid.uuid16 == GATTS_SERVICE_UUID_BATTERY) {
                memcpy(battery_handle_table, param->add_attr_tab.handles, sizeof(battery_handle_table));
                esp_err_t err = esp_ble_gatts_start_service(battery_handle_table[IDX_BATTERY_SVC]);
                if (err != ESP_OK) {
                    ESP_LOGE(GATTS_TABLE_TAG, "Failed to start Battery service: %s", esp_err_to_name(err));
                }
                ESP_LOGI(GATTS_TABLE_TAG, "Battery service ready (%d handles)", param->add_attr_tab.num_handle);
                found = 1;
            }
            if (param->add_attr_tab.svc_uuid.len == ESP_UUID_LEN_128) {
                if (memcmp(param->add_attr_tab.svc_uuid.uuid.uuid128, GATTS_SERVICE_UUID_LED_BUTTON, ESP_UUID_LEN_128) == 0) {
                    memcpy(led_button_handle_table, param->add_attr_tab.handles, sizeof(led_button_handle_table));
                    esp_err_t err = esp_ble_gatts_start_service(led_button_handle_table[IDX_LED_BUTTON_SVC]);
                    if (err != ESP_OK) {
                        ESP_LOGE(GATTS_TABLE_TAG, "Failed to start LED/Button service: %s", esp_err_to_name(err));
                    }
                    ESP_LOGI(GATTS_TABLE_TAG, "LED/Button service ready (%d handles)", param->add_attr_tab.num_handle);
                    found = 1;
                }
                if (memcmp(param->add_attr_tab.svc_uuid.uuid.uuid128, GATTS_SERVICE_UUID_CERTIFICATE, ESP_UUID_LEN_128) == 0) {
                    memcpy(certificate_handle_table, param->add_attr_tab.handles, sizeof(certificate_handle_table));
                    esp_err_t err = esp_ble_gatts_start_service(certificate_handle_table[IDX_CERT_SVC]);
                    if (err != ESP_OK) {
                        ESP_LOGE(GATTS_TABLE_TAG, "Failed to start Certificate service: %s", esp_err_to_name(err));
                    }
                    ESP_LOGI(GATTS_TABLE_TAG, "Certificate service ready (%d handles)", param->add_attr_tab.num_handle);
                    found = 1;
                }
            }
            if (!found) {
                ESP_LOGW(GATTS_TABLE_TAG, "Created an unrecognized Bluetooth service table");
            }
            break;
        }
        case ESP_GATTS_SET_ATTR_VAL_EVT:
            if (param->set_attr_val.status != ESP_GATT_OK) {
                ESP_LOGE(GATTS_TABLE_TAG, "Failed to update characteristic %s: %s",
                         char_name_from_handle(param->set_attr_val.attr_handle),
                         pgp_gatt_status_name(param->set_attr_val.status));
            } else {
                ESP_LOGD(GATTS_TABLE_TAG, "Characteristic updated: %s",
                         char_name_from_handle(param->set_attr_val.attr_handle));
            }
            break;
        case ESP_GATTS_RESPONSE_EVT:
            if (param->rsp.status != ESP_GATT_OK) {
                ESP_LOGE(GATTS_TABLE_TAG, "Failed to send Bluetooth response for %s: %s",
                         char_name_from_handle(param->rsp.handle),
                         pgp_gatt_status_name(param->rsp.status));
            } else {
                ESP_LOGD(GATTS_TABLE_TAG, "Bluetooth response sent for %s",
                         char_name_from_handle(param->rsp.handle));
            }
            break;
        case ESP_GATTS_CONGEST_EVT:
            if (param->congest.congested) {
                ESP_LOGW(GATTS_TABLE_TAG, "Bluetooth link is busy (congested); notifications may be delayed");
            } else {
                ESP_LOGD(GATTS_TABLE_TAG, "Bluetooth link congestion cleared");
            }
            break;
        case ESP_GATTS_SEND_SERVICE_CHANGE_EVT:
            if (param->service_change.status != ESP_GATT_OK) {
                ESP_LOGW(GATTS_TABLE_TAG, "Failed to notify phone of service change: %s",
                         pgp_gatt_status_name(param->service_change.status));
            }
            break;
        case ESP_GATTS_STOP_EVT:
        case ESP_GATTS_OPEN_EVT:
        case ESP_GATTS_CANCEL_OPEN_EVT:
        case ESP_GATTS_CLOSE_EVT:
        case ESP_GATTS_LISTEN_EVT:
        case ESP_GATTS_UNREG_EVT:
        case ESP_GATTS_DELETE_EVT:
            ESP_LOGD(GATTS_TABLE_TAG, "Bluetooth GATT lifecycle event: %s", pgp_gatts_event_name(event));
            break;
        default:
            ESP_LOGW(GATTS_TABLE_TAG, "Ignored unexpected Bluetooth GATT event: %s (code=%d)",
                     pgp_gatts_event_name(event), event);
            break;
    }
}

static void gatts_event_handler(esp_gatts_cb_event_t event,
                                esp_gatt_if_t gatts_if,
                                esp_ble_gatts_cb_param_t *param)
{
    if (event == ESP_GATTS_REG_EVT) {
        if (param->reg.status == ESP_GATT_OK) {
            pgp_profile_tab[PROFILE_APP_IDX].gatts_if = gatts_if;
        } else {
            ESP_LOGE(GATTS_TABLE_TAG, "Failed to register Bluetooth GATT app (id=0x%04x): %s",
                     param->reg.app_id,
                     pgp_gatt_status_name(param->reg.status));
            return;
        }
    }
    for (int idx = 0; idx < PROFILE_NUM; idx++) {
        if (gatts_if == ESP_GATT_IF_NONE || gatts_if == pgp_profile_tab[idx].gatts_if) {
            if (pgp_profile_tab[idx].gatts_cb) {
                pgp_profile_tab[idx].gatts_cb(event, gatts_if, param);
            }
        }
    }
}

static void auto_button_task(void *pvParameters)
{
    (void)pvParameters;
    ESP_LOGI("BUTTON", "[button task start]");
    while (1) {
        int element;
        if (xQueueReceive(button_queue, &element, portMAX_DELAY)) {
            if (!pgp_ui_is_connected(pgp_ui_get_online_status()) ||
                led_button_handle_table[IDX_CHAR_BUTTON_VAL] == 0) {
                ESP_LOGW("BUTTON", "Skipped button press: phone is not connected");
                continue;
            }
            vTaskDelay(pdMS_TO_TICKS(AUTO_BTN_DELAY_MS));
            if (!pgp_ui_is_connected(pgp_ui_get_online_status())) {
                continue;
            }
            ESP_LOGI("BUTTON", "Sending button press to phone");
            uint8_t press_data[2] = {0x03, 0xff};
            esp_err_t err = esp_ble_gatts_send_indicate(last_if,
                                                        last_conn_id,
                                                        led_button_handle_table[IDX_CHAR_BUTTON_VAL],
                                                        sizeof(press_data), press_data, false);
            if (err != ESP_OK) {
                ESP_LOGW("BUTTON", "Failed to send button press to phone: %s", esp_err_to_name(err));
            }

            vTaskDelay(pdMS_TO_TICKS(AUTO_BTN_HOLD_MS));
            if (!pgp_ui_is_connected(pgp_ui_get_online_status())) {
                continue;
            }
            ESP_LOGI("BUTTON", "Sending button release to phone");
            uint8_t release_data[2] = {0x00, 0x00};
            err = esp_ble_gatts_send_indicate(last_if,
                                              last_conn_id,
                                              led_button_handle_table[IDX_CHAR_BUTTON_VAL],
                                              sizeof(release_data), release_data, false);
            if (err != ESP_OK) {
                ESP_LOGW("BUTTON", "Failed to send button release to phone: %s", esp_err_to_name(err));
            }
        }
    }
}

static void uart_event_task(void *pvParameters)
{
    (void)pvParameters;
    uart_event_t event;
    uint8_t *dtmp = (uint8_t *)malloc(RD_BUF_SIZE);
    if (dtmp == NULL) {
        ESP_LOGE(UART_TAG, "Out of memory while allocating serial receive buffer");
        vTaskDelete(NULL);
        return;
    }

    for (;;) {
        if (xQueueReceive(uart0_queue, (void *)&event, portMAX_DELAY)) {
            memset(dtmp, 0, RD_BUF_SIZE);
            switch (event.type) {
                case UART_DATA: {
                    ESP_LOGD(UART_TAG, "Serial received %u bytes", (unsigned)event.size);
                    size_t read_len = event.size < RD_BUF_SIZE ? event.size : RD_BUF_SIZE;
                    if (read_len == 0) {
                        break;
                    }
                    uart_read_bytes(EX_UART_NUM, dtmp, read_len, portMAX_DELAY);
                    if (event.size > RD_BUF_SIZE) {
                        ESP_LOGW(UART_TAG, "Serial input exceeded %d bytes; discarding extra data", RD_BUF_SIZE);
                        uart_flush_input(EX_UART_NUM);
                    }
                    uart_write_bytes(EX_UART_NUM, (const char *)dtmp, read_len);
                    if (dtmp[0] == 'q') {
                        ESP_LOGI(UART_TAG, "Manual button press via serial");
                        uint8_t notify_data[2] = {0x03, 0xff};
                        esp_ble_gatts_send_indicate(last_if, last_conn_id,
                                                    led_button_handle_table[IDX_CHAR_BUTTON_VAL],
                                                    sizeof(notify_data), notify_data, false);
                    }
                    if (dtmp[0] == 'w') {
                        ESP_LOGI(UART_TAG, "Manual button release via serial");
                        uint8_t notify_data[2] = {0x00, 0x00};
                        esp_ble_gatts_send_indicate(last_if, last_conn_id,
                                                    led_button_handle_table[IDX_CHAR_BUTTON_VAL],
                                                    sizeof(notify_data), notify_data, false);
                    }
                    break;
                }
                case UART_FIFO_OVF:
                    ESP_LOGW(UART_TAG, "Serial hardware FIFO overflow; cleared input buffer");
                    uart_flush_input(EX_UART_NUM);
                    xQueueReset(uart0_queue);
                    break;
                case UART_BUFFER_FULL:
                    ESP_LOGW(UART_TAG, "Serial ring buffer full; cleared input buffer");
                    uart_flush_input(EX_UART_NUM);
                    xQueueReset(uart0_queue);
                    break;
                case UART_BREAK:
                    ESP_LOGW(UART_TAG, "Serial break signal detected");
                    break;
                case UART_PARITY_ERR:
                    ESP_LOGW(UART_TAG, "Serial parity error");
                    break;
                case UART_FRAME_ERR:
                    ESP_LOGW(UART_TAG, "Serial framing error");
                    break;
                default:
                    ESP_LOGD(UART_TAG, "Serial event: %s (%d)",
                             pgp_uart_event_name(event.type), event.type);
                    break;
            }
        }
    }
    free(dtmp);
    vTaskDelete(NULL);
}

static void init_uart(void)
{
    uart_config_t uart_config = {};
    uart_config.baud_rate = 115200;
    uart_config.data_bits = UART_DATA_8_BITS;
    uart_config.parity = UART_PARITY_DISABLE;
    uart_config.stop_bits = UART_STOP_BITS_1;
    uart_config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart_config.rx_flow_ctrl_thresh = 0;
    uart_param_config(EX_UART_NUM, &uart_config);
    esp_log_level_set(UART_TAG, ESP_LOG_INFO);
    uart_set_pin(EX_UART_NUM, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    uart_driver_install(EX_UART_NUM, BUF_SIZE * 2, BUF_SIZE * 2, 20, &uart0_queue, 0);
}

static void init_base_mac(void)
{
    memcpy(bt_mac, MAC, 6);
    memcpy(mac, MAC, 6);

    int borrow = 2;
    for (int i = 5; i >= 0 && borrow > 0; i--) {
        if (mac[i] >= borrow) {
            mac[i] -= borrow;
            borrow = 0;
        } else {
            mac[i] = (uint8_t)(256 + mac[i] - borrow);
            borrow = 1;
        }
    }

    esp_err_t ret = esp_base_mac_addr_set(mac);
    if (ret != ESP_OK) {
        ESP_LOGE(GATTS_TABLE_TAG, "Failed to set custom Bluetooth MAC address: %s", esp_err_to_name(ret));
    }
}

static void app_main_cc(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    button_queue = xQueueCreate(10, sizeof(int));

    pgp_display_init();
    pgp_battery_init();
    pgp_ui_init(on_battery_level_updated);
    pgp_buttons_init(on_manual_button_push);

    init_pgp();
    init_uart();

    xTaskCreate(uart_event_task, "uart_event_task", 2048, NULL, 12, NULL);
    xTaskCreate(auto_button_task, "auto_button_task", 2048, NULL, 12, NULL);
    pgp_ui_start();

    ESP_ERROR_CHECK(esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT));

    init_base_mac();
    pgp_protocol_init(bt_mac);

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ret = esp_bt_controller_init(&bt_cfg);
    if (ret) {
        ESP_LOGE(GATTS_TABLE_TAG, "Failed to initialize Bluetooth controller: %s", esp_err_to_name(ret));
        return;
    }

    ret = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    if (ret) {
        ESP_LOGE(GATTS_TABLE_TAG, "Failed to enable BLE mode: %s", esp_err_to_name(ret));
        return;
    }

    ret = esp_bluedroid_init();
    if (ret) {
        ESP_LOGE(GATTS_TABLE_TAG, "Failed to initialize Bluedroid stack: %s", esp_err_to_name(ret));
        return;
    }

    ret = esp_bluedroid_enable();
    if (ret) {
        ESP_LOGE(GATTS_TABLE_TAG, "Failed to enable Bluedroid stack: %s", esp_err_to_name(ret));
        return;
    }

    ret = esp_ble_gatts_register_callback(gatts_event_handler);
    if (ret) {
        ESP_LOGE(GATTS_TABLE_TAG, "Failed to register GATT server callback: %s", esp_err_to_name(ret));
        return;
    }

    ret = esp_ble_gap_register_callback(gap_event_handler);
    if (ret) {
        ESP_LOGE(GATTS_TABLE_TAG, "Failed to register Bluetooth GAP callback: %s", esp_err_to_name(ret));
        return;
    }

    ret = esp_ble_gatts_app_register(ESP_APP_ID);
    if (ret) {
        ESP_LOGE(GATTS_TABLE_TAG, "Failed to register GATT server app: %s", esp_err_to_name(ret));
        return;
    }

    esp_ble_auth_req_t auth_req = ESP_LE_AUTH_BOND;
    esp_ble_io_cap_t iocap = ESP_IO_CAP_NONE;
    uint8_t key_size = 16;
    uint8_t init_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    uint8_t rsp_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth_req, sizeof(uint8_t));
    esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &iocap, sizeof(uint8_t));
    esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &key_size, sizeof(uint8_t));
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &init_key, sizeof(uint8_t));
    esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &rsp_key, sizeof(uint8_t));

    esp_err_t local_mtu_ret = esp_ble_gatt_set_local_mtu(500);
    if (local_mtu_ret) {
        ESP_LOGE(GATTS_TABLE_TAG, "Failed to set Bluetooth MTU size: %s", esp_err_to_name(local_mtu_ret));
    }
}

extern "C" {
void app_main(void)
{
    app_main_cc();
}
}
