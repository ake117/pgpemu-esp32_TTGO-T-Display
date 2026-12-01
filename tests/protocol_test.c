#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "pgp_cert.h"
#include "pgp_protocol.h"
#include "secrets.h"

#ifndef ESP_PLATFORM

/* Deterministic test credentials for host unit tests */
uint8_t MAC[6] = {0x98, 0xb6, 0xe9, 0x11, 0xe1, 0x46};
uint8_t DEVICE_KEY[16] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f
};
uint8_t BLOB[256] = {0};

/* Mock GATT recorder */
static int mock_attr_calls = 0;
static uint16_t mock_attr_handle = 0;
static uint16_t mock_attr_len = 0;
static uint8_t mock_attr_buf[512];

static int mock_ind_calls = 0;
static esp_gatt_if_t mock_ind_if = 0;
static uint16_t mock_ind_conn_id = 0;
static uint16_t mock_ind_handle = 0;
static uint16_t mock_ind_len = 0;
static uint8_t mock_ind_buf[64];

static void mock_reset(void)
{
    mock_attr_calls = 0;
    mock_attr_handle = 0;
    mock_attr_len = 0;
    memset(mock_attr_buf, 0, sizeof(mock_attr_buf));

    mock_ind_calls = 0;
    mock_ind_if = 0;
    mock_ind_conn_id = 0;
    mock_ind_handle = 0;
    mock_ind_len = 0;
    memset(mock_ind_buf, 0, sizeof(mock_ind_buf));
}

esp_err_t esp_ble_gatts_set_attr_value(uint16_t attr_handle,
                                       uint16_t length,
                                       const uint8_t *value)
{
    mock_attr_calls++;
    mock_attr_handle = attr_handle;
    mock_attr_len = length;
    if (value != NULL && length > 0) {
        size_t copy_len = length < sizeof(mock_attr_buf) ? length : sizeof(mock_attr_buf);
        memcpy(mock_attr_buf, value, copy_len);
    }
    return ESP_OK;
}

esp_err_t esp_ble_gatts_send_indicate(esp_gatt_if_t gatts_if,
                                      uint16_t conn_id,
                                      uint16_t attr_handle,
                                      uint16_t value_len,
                                      uint8_t *value,
                                      bool need_confirm)
{
    (void)need_confirm;
    mock_ind_calls++;
    mock_ind_if = gatts_if;
    mock_ind_conn_id = conn_id;
    mock_ind_handle = attr_handle;
    mock_ind_len = value_len;
    if (value != NULL && value_len > 0) {
        size_t copy_len = value_len < sizeof(mock_ind_buf) ? value_len : sizeof(mock_ind_buf);
        memcpy(mock_ind_buf, value, copy_len);
    }
    return ESP_OK;
}

static int g_checks_run = 0;
static int g_checks_failed = 0;

#define CHECK(expr) do { \
    g_checks_run++; \
    if (!(expr)) { \
        g_checks_failed++; \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
    } \
} while (0)

/*
 * Run a potentially crashing call inside a forked child so NULL-deref bugs on
 * unhardened code fail cleanly without aborting the rest of the test suite.
 */
static int run_no_crash(void (*fn)(void))
{
    fflush(stdout);
    fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        fn();
        _exit(0);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) {
        return 0;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static const esp_gatt_if_t TEST_IF = 3;
static const uint16_t TEST_CONN = 7;
static const uint16_t HANDLE_TO_CENTRAL = 0x0041;
static const uint16_t HANDLE_COMMANDS = 0x0042;

static void extract_session_key_and_mac(const uint8_t cert_buf[378],
                                        uint8_t out_session_key[16],
                                        uint8_t out_bt_addr[6])
{
    const struct challenge_data *challenge = (const struct challenge_data *)cert_buf;
    struct main_challenge_data main_data;
    AES_Context ctx;

    memset(&main_data, 0, sizeof(main_data));
    pgp_aes_setkey(&ctx, DEVICE_KEY);
    pgp_aes_ctr(&ctx, challenge->nonce, challenge->encrypted_main_challenge,
                80, (uint8_t *)&main_data);

    memcpy(out_session_key, main_data.key, 16);
    memcpy(out_bt_addr, main_data.bt_addr, 6);
}

static void enter_state_0(uint8_t out_session_key[16])
{
    uint8_t bt_addr[6];
    pgp_protocol_init(MAC);
    mock_reset();
    pgp_protocol_start_pairing(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS);
    extract_session_key_and_mac(pgp_cert_buffer, out_session_key, bt_addr);
}

static void enter_state_1(uint8_t out_session_key[16])
{
    uint8_t resp20[20];
    memset(resp20, 0x11, sizeof(resp20));
    enter_state_0(out_session_key);
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS,
                              resp20, sizeof(resp20));
}

static void enter_state_2(uint8_t out_session_key[16])
{
    uint8_t nonce[16];
    struct next_challenge chal;
    memset(nonce, 0x55, sizeof(nonce));
    enter_state_1(out_session_key);
    pgp_generate_next_chal(0, out_session_key, nonce, &chal);
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS,
                              (const uint8_t *)&chal, sizeof(chal));
}

static void complete_first_pairing(uint8_t out_session_key[16])
{
    uint8_t nonce[16];
    struct next_challenge chal;
    memset(nonce, 0x66, sizeof(nonce));
    enter_state_2(out_session_key);
    pgp_generate_next_chal(0, out_session_key, nonce, &chal);
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS,
                              (const uint8_t *)&chal, sizeof(chal));
}

static void enter_state_3(uint8_t out_session_key[16])
{
    complete_first_pairing(out_session_key);
    pgp_protocol_reset();
    mock_reset();
    pgp_protocol_start_pairing(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS);
}

static void enter_state_4(uint8_t out_session_key[16])
{
    uint8_t resp20[20];
    memset(resp20, 0x22, sizeof(resp20));
    enter_state_3(out_session_key);
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS,
                              resp20, sizeof(resp20));
}

static void enter_state_5(uint8_t out_session_key[16])
{
    uint8_t chal36[36];
    memset(chal36, 0x33, sizeof(chal36));
    enter_state_4(out_session_key);
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS,
                              chal36, sizeof(chal36));
}

/* Forked crash-guard callbacks */
static void fn_init_null(void)
{
    pgp_protocol_init(NULL);
    if (pgp_protocol_get_state() != 0) _exit(2);
    mock_reset();
    pgp_protocol_start_pairing(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS);
    if (pgp_protocol_get_state() != 0 || mock_attr_len != 378) _exit(3);
}

static void fn_null_state0(void)
{
    uint8_t key[16];
    enter_state_0(key);
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, NULL, 20);
    if (pgp_protocol_get_state() != 0 || mock_ind_calls != 0 || mock_attr_calls != 0) _exit(2);
}

static void fn_null_state1(void)
{
    uint8_t key[16];
    enter_state_1(key);
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, NULL, 52);
    if (pgp_protocol_get_state() != 1 || mock_ind_calls != 0 || mock_attr_calls != 0) _exit(2);
}

static void fn_null_state2(void)
{
    uint8_t key[16];
    enter_state_2(key);
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, NULL, 52);
    if (pgp_protocol_get_state() != 2 || mock_ind_calls != 0 || mock_attr_calls != 0) _exit(2);
}

static void fn_null_state3(void)
{
    uint8_t key[16];
    enter_state_3(key);
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, NULL, 20);
    if (pgp_protocol_get_state() != 3 || mock_ind_calls != 0 || mock_attr_calls != 0) _exit(2);
}

static void fn_null_state4(void)
{
    uint8_t key[16];
    enter_state_4(key);
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, NULL, 36);
    if (pgp_protocol_get_state() != 4 || mock_ind_calls != 0 || mock_attr_calls != 0) _exit(2);
}

static void fn_null_state5(void)
{
    uint8_t key[16];
    enter_state_5(key);
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, NULL, 5);
    if (pgp_protocol_get_state() != 5 || mock_ind_calls != 0 || mock_attr_calls != 0) _exit(2);
}

/*
 * Contract for pgp_protocol state machine & boundary hardening:
 *
 * 1. pgp_protocol_init(NULL) must not crash; it must reset state to 0, clear
 *    pgp_cert_buffer and reconnect state/keys so start_pairing runs fresh state 0.
 * 2. pgp_protocol_handle_write(..., data, datalen) must reject data == NULL or
 *    datalen <= 0 in every state without crashing, changing state, or invoking
 *    BLE GATT APIs.
 * 3. Invalid packet lengths in states 0..5 must leave state unchanged with no
 *    BLE GATT calls.
 * 4. Full first-pairing flow (0 -> 1 -> 2 -> 6) and reconnect flow
 *    (reset -> 3 -> 4 -> 5 -> 6) must preserve exact PGP protocol messages,
 *    handles, and AES challenge/reconnect responses.
 * 5. Tampered challenge hashes in states 1 and 2 must reset cert_state to 0
 *    with no BLE GATT calls (and state 2 failure must not enable reconnect).
 * 6. Writes in state 6 (paired) must be ignored safely.
 */
int main(void)
{
    srand(42);

    /* 1. Full first-pairing handshake: 0 -> 1 -> 2 -> 6 */
    uint8_t session_key[16];
    uint8_t bt_addr[6];
    pgp_protocol_init(MAC);
    CHECK(pgp_protocol_get_state() == 0);

    mock_reset();
    pgp_protocol_start_pairing(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS);
    CHECK(pgp_protocol_get_state() == 0);
    CHECK(mock_attr_calls == 1 && mock_attr_handle == HANDLE_TO_CENTRAL && mock_attr_len == 378);
    CHECK(mock_ind_calls == 1 && mock_ind_handle == HANDLE_COMMANDS && mock_ind_len == 4);
    CHECK(mock_ind_buf[0] == 0x00 && mock_ind_buf[1] == 0x00 &&
          mock_ind_buf[2] == 0x00 && mock_ind_buf[3] == 0x00);

    extract_session_key_and_mac(pgp_cert_buffer, session_key, bt_addr);
    CHECK(bt_addr[0] == MAC[5] && bt_addr[1] == MAC[4] && bt_addr[2] == MAC[3] &&
          bt_addr[3] == MAC[2] && bt_addr[4] == MAC[1] && bt_addr[5] == MAC[0]);

    /* Invalid lengths in state 0 */
    uint8_t buf64[64];
    memset(buf64, 0xaa, sizeof(buf64));
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 19);
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 21);
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 0);
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, -1);
    CHECK(pgp_protocol_get_state() == 0 && mock_ind_calls == 0 && mock_attr_calls == 0);

    /* State 0 -> 1 */
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 20);
    CHECK(pgp_protocol_get_state() == 1);
    CHECK(mock_attr_calls == 1 && mock_attr_len == 52 && mock_attr_buf[0] == 0x01);
    CHECK(mock_ind_calls == 1 && mock_ind_len == 4 && mock_ind_buf[0] == 0x01);

    /* Short packet in state 1 */
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 51);
    CHECK(pgp_protocol_get_state() == 1 && mock_ind_calls == 0 && mock_attr_calls == 0);

    /* State 1 -> 2 with valid AES-hashed next_challenge */
    uint8_t nonce1[16];
    struct next_challenge chal1;
    memset(nonce1, 0x42, sizeof(nonce1));
    pgp_generate_next_chal(0, session_key, nonce1, &chal1);
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS,
                              (const uint8_t *)&chal1, sizeof(chal1));
    CHECK(pgp_protocol_get_state() == 2);
    CHECK(mock_attr_calls == 1 && mock_attr_len == 20 && mock_attr_buf[0] == 0x02);
    CHECK(mock_ind_calls == 1 && mock_ind_len == 4 && mock_ind_buf[0] == 0x02);

    /* Short packet in state 2 */
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 51);
    CHECK(pgp_protocol_get_state() == 2 && mock_ind_calls == 0 && mock_attr_calls == 0);

    /* State 2 -> 6 with valid AES-hashed next_challenge */
    uint8_t nonce2[16];
    struct next_challenge chal2;
    memset(nonce2, 0x43, sizeof(nonce2));
    pgp_generate_next_chal(0, session_key, nonce2, &chal2);
    CHECK(!pgp_protocol_is_paired());
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS,
                              (const uint8_t *)&chal2, sizeof(chal2));
    CHECK(pgp_protocol_get_state() == 6 && pgp_protocol_is_paired());
    CHECK(mock_ind_calls == 1 && mock_ind_len == 4 &&
          mock_ind_buf[0] == 0x04 && mock_ind_buf[2] == 0x23);

    /* Writes in state 6 (already paired) are ignored */
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 20);
    CHECK(pgp_protocol_get_state() == 6 && pgp_protocol_is_paired() &&
          mock_ind_calls == 0 && mock_attr_calls == 0);

    /* 2. Full reconnect handshake: reset -> 3 -> 4 -> 5 -> 6 */
    pgp_protocol_reset();
    CHECK(pgp_protocol_get_state() == 0 && !pgp_protocol_is_paired());

    mock_reset();
    pgp_protocol_start_pairing(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS);
    CHECK(pgp_protocol_get_state() == 3);
    CHECK(mock_attr_calls == 1 && mock_attr_len == 36 && mock_attr_buf[0] == 0x03);
    CHECK(mock_ind_calls == 1 && mock_ind_len == 4 && mock_ind_buf[0] == 0x03);

    /* Invalid length in state 3 */
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 19);
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 21);
    CHECK(pgp_protocol_get_state() == 3 && mock_ind_calls == 0 && mock_attr_calls == 0);

    /* State 3 -> 4 */
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 20);
    CHECK(pgp_protocol_get_state() == 4);
    CHECK(mock_ind_calls == 1 && mock_ind_len == 4 &&
          mock_ind_buf[0] == 0x04 && mock_ind_buf[2] == 0x01);

    /* Short packet in state 4 */
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 35);
    CHECK(pgp_protocol_get_state() == 4 && mock_ind_calls == 0 && mock_attr_calls == 0);

    /* State 4 -> 5 and verify AES reconnect response */
    uint8_t recon_req[36];
    memset(recon_req, 0, 4);
    for (int i = 0; i < 32; i++) {
        recon_req[4 + i] = (uint8_t)(0x70 + i);
    }
    uint8_t expected_recon[16];
    pgp_generate_reconnect_response(session_key, recon_req + 4, expected_recon);

    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS,
                              recon_req, sizeof(recon_req));
    CHECK(pgp_protocol_get_state() == 5);
    CHECK(mock_attr_calls == 1 && mock_attr_len == 20 && mock_attr_buf[0] == 0x05);
    CHECK(memcmp(mock_attr_buf + 4, expected_recon, 16) == 0);
    CHECK(mock_ind_calls == 1 && mock_ind_len == 4 && mock_ind_buf[0] == 0x05);

    /* Invalid lengths in state 5 */
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 4);
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 6);
    CHECK(pgp_protocol_get_state() == 5 && mock_ind_calls == 0 && mock_attr_calls == 0);

    /* State 5 -> 6 */
    CHECK(!pgp_protocol_is_paired());
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS, buf64, 5);
    CHECK(pgp_protocol_get_state() == 6 && pgp_protocol_is_paired());
    CHECK(mock_ind_calls == 1 && mock_ind_len == 4 &&
          mock_ind_buf[0] == 0x04 && mock_ind_buf[2] == 0x02);

    /* 3. Tampered challenge hash in state 1 resets state to 0 with no GATT calls */
    enter_state_1(session_key);
    pgp_generate_next_chal(0, session_key, nonce1, &chal1);
    chal1.encrypted_challenge[0] ^= 0xff;
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS,
                              (const uint8_t *)&chal1, sizeof(chal1));
    CHECK(pgp_protocol_get_state() == 0 && mock_ind_calls == 0 && mock_attr_calls == 0);

    /* 4. Tampered challenge hash in state 2 resets state to 0 and does NOT set reconnect key */
    enter_state_2(session_key);
    pgp_generate_next_chal(0, session_key, nonce2, &chal2);
    chal2.encrypted_hash[0] ^= 0x01;
    mock_reset();
    pgp_protocol_handle_write(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS,
                              (const uint8_t *)&chal2, sizeof(chal2));
    CHECK(pgp_protocol_get_state() == 0 && mock_ind_calls == 0 && mock_attr_calls == 0);
    mock_reset();
    pgp_protocol_start_pairing(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS);
    CHECK(pgp_protocol_get_state() == 0 && mock_attr_len == 378);

    /* 5. Re-init clears reconnect state */
    complete_first_pairing(session_key);
    pgp_protocol_init(MAC);
    mock_reset();
    pgp_protocol_start_pairing(TEST_IF, TEST_CONN, HANDLE_TO_CENTRAL, HANDLE_COMMANDS);
    CHECK(pgp_protocol_get_state() == 0 && mock_attr_len == 378);

    /* 6. NULL-pointer safety across init and every handle_write state */
    CHECK(run_no_crash(fn_init_null));
    CHECK(run_no_crash(fn_null_state0));
    CHECK(run_no_crash(fn_null_state1));
    CHECK(run_no_crash(fn_null_state2));
    CHECK(run_no_crash(fn_null_state3));
    CHECK(run_no_crash(fn_null_state4));
    CHECK(run_no_crash(fn_null_state5));

    printf("%d checks, %d failed\n", g_checks_run, g_checks_failed);
    return g_checks_failed ? 1 : 0;
}

#endif /* !ESP_PLATFORM */
