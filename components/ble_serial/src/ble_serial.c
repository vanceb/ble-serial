/**
 * BLE Serial - Main Application
 *
 * Implements a BLE serial interface using Nordic UART Service (NUS) protocol.
 * Provides command execution and optional ESP-IDF log streaming over BLE.
 *
 * Architecture:
 * - BLE peripheral role with NimBLE stack (lighter than Bluedroid)
 * - Legacy advertising for broad device compatibility
 * - Nordic UART Service (NUS) for serial communication
 * - FreeRTOS task-based command processing
 * - Custom vprintf handler for log routing to BLE
 *
 * Key Design Decisions:
 * - NimBLE over Bluedroid: Smaller memory footprint
 * - Legacy advertising: Better compatibility vs extended advertising
 * - Separate NUS and command processor: Clean separation of concerns
 * - NimBLE log filtering: Prevents recursion and reduces BLE terminal noise
 * - 20ms notification delay: Prevents BLE notification queue overflow
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_nimble_hci.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "ble_serial.h"
#include "nus_service.h"
#include "cmd_processor.h"

/* External function from NimBLE store */
void ble_store_config_init(void);

static const char *TAG = "BLE-SERIAL";

/* Current connection handle */
static uint16_t nus_conn_handle = BLE_HS_CONN_HANDLE_NONE;

/* BLE address type - determined at sync */
static uint8_t own_addr_type;

/* Original vprintf handler for chaining */
static vprintf_like_t original_vprintf = NULL;

/* Forward declarations */
static void ble_start_advertising(void);
static int ble_gap_event(struct ble_gap_event *event, void *arg);

/* NUS RX callback - called when data is received */
static void nus_rx_callback(uint16_t conn_handle, const uint8_t *data, uint16_t len)
{
    ESP_LOGD(TAG, "NUS RX: %d bytes", len);

    /* Queue command for processing */
    cmd_processor_queue(conn_handle, data, len);
}

/* GAP event handler */
static int ble_gap_event(struct ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        ESP_LOGI(TAG, "Connection %s; status=%d",
                 event->connect.status == 0 ? "established" : "failed",
                 event->connect.status);

        if (event->connect.status == 0) {
            /* Connection established */
            nus_conn_handle = event->connect.conn_handle;
            cmd_processor_set_conn_handle(event->connect.conn_handle);
        } else {
            /* Connection failed; resume advertising */
            nus_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            cmd_processor_set_conn_handle(BLE_HS_CONN_HANDLE_NONE);
            ble_start_advertising();
        }
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "Disconnected; reason=%d", event->disconnect.reason);
        nus_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        cmd_processor_set_conn_handle(BLE_HS_CONN_HANDLE_NONE);
        /* Resume advertising */
        ble_start_advertising();
        break;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        ESP_LOGI(TAG, "Advertising complete; reason=%d", event->adv_complete.reason);
        break;

    case BLE_GAP_EVENT_SUBSCRIBE:
        ESP_LOGI(TAG, "Subscribe event; attr_handle=%d", event->subscribe.attr_handle);
        break;

    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "MTU update event; conn_handle=%d cid=%d mtu=%d",
                 event->mtu.conn_handle, event->mtu.channel_id, event->mtu.value);
        break;
    }

    return 0;
}

/* Start advertising */
static void ble_start_advertising(void)
{
    struct ble_gap_adv_params adv_params;
    struct ble_hs_adv_fields fields;
    const char *name;
    int rc;

    /* Stop any previous advertising */
    ble_gap_adv_stop();

    /* Set advertising fields */
    memset(&fields, 0, sizeof(fields));

    /* Set flags */
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;

    /* Include TX power */
    fields.tx_pwr_lvl_is_present = 1;
    fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;

    /* Get device name from GAP service */
    name = ble_svc_gap_device_name();
    fields.name = (uint8_t *)name;
    fields.name_len = strlen(name);
    fields.name_is_complete = 1;

    rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "error setting advertisement data; rc=%d", rc);
        return;
    }

    /* Set scan response with NUS service UUID (128-bit too large for adv data) */
    struct ble_hs_adv_fields rsp_fields;
    memset(&rsp_fields, 0, sizeof(rsp_fields));
    rsp_fields.uuids128 = &nus_service_uuid;
    rsp_fields.num_uuids128 = 1;
    rsp_fields.uuids128_is_complete = 1;

    rc = ble_gap_adv_rsp_set_fields(&rsp_fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "error setting scan response data; rc=%d", rc);
        return;
    }

    /* Set advertising parameters */
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    adv_params.itvl_min = 0;
    adv_params.itvl_max = 0;

    /* Start advertising */
    rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER,
                           &adv_params, ble_gap_event, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "error enabling advertisement; rc=%d", rc);
        return;
    }

    ESP_LOGI(TAG, "Advertising started");
}

/* BLE sync callback */
static void ble_on_sync(void)
{
    int rc;

    ESP_LOGI(TAG, "BLE stack synchronized");

    /* Figure out address to use while advertising */
    rc = ble_hs_util_ensure_addr(0);
    assert(rc == 0);

    /* Get and print our address */
    rc = ble_hs_id_infer_auto(0, &own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "error determining address type; rc=%d", rc);
        return;
    }

    uint8_t addr_val[6] = {0};
    rc = ble_hs_id_copy_addr(own_addr_type, addr_val, NULL);
    ESP_LOGI(TAG, "Device Address: %02x:%02x:%02x:%02x:%02x:%02x",
             addr_val[5], addr_val[4], addr_val[3],
             addr_val[2], addr_val[1], addr_val[0]);

    /* Start advertising */
    ble_start_advertising();
}

/* BLE reset callback */
static void ble_on_reset(int reason)
{
    ESP_LOGE(TAG, "BLE stack reset, reason=%d", reason);
}

/* Custom vprintf handler for routing logs to BLE */
static int ble_vprintf_handler(const char *fmt, va_list args)
{
    static char log_buffer[256];
    static bool in_vprintf = false;
    int len;

    /* Prevent recursion - if we're already in vprintf, use original handler */
    if (in_vprintf) {
        if (original_vprintf) {
            return original_vprintf(fmt, args);
        }
        return 0;
    }

    in_vprintf = true;

    /* Format the log message once */
    va_list args_copy;
    va_copy(args_copy, args);
    len = vsnprintf(log_buffer, sizeof(log_buffer), fmt, args_copy);
    va_end(args_copy);

    /* Send to UART using original handler (always) - proper chaining */
    if (original_vprintf) {
        original_vprintf(fmt, args);
    }

    /* Send to BLE if enabled and connected
     * Skip NimBLE internal logs - these are generated as a side effect
     * of BLE transmission and would create noise on the BLE terminal.
     * UART gets full logs (including NimBLE) for debugging. */
    if (len > 0 && len < sizeof(log_buffer)) {
        if (strstr(log_buffer, "NimBLE:") == NULL) {
            cmd_processor_send_log(log_buffer, len);
        }
    }

    in_vprintf = false;

    return len;
}

/* NimBLE host task */
static void ble_host_task(void *param)
{
    ESP_LOGI(TAG, "BLE Host Task Started");
    nimble_port_run();

    /* This should never return */
    nimble_port_freertos_deinit();
}

/* Initialize BLE */
static esp_err_t ble_init(const char *device_name)
{
    ESP_LOGI(TAG, "Initializing NVS");
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_LOGI(TAG, "Initializing NimBLE");

    /* Initialize NimBLE controller and host */
    ret = nimble_port_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init nimble %d ", ret);
        return ESP_FAIL;
    }

    /* Initialize the NimBLE host configuration */
    ble_hs_cfg.reset_cb = ble_on_reset;
    ble_hs_cfg.sync_cb = ble_on_sync;
    ble_hs_cfg.gatts_register_cb = NULL;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

    /* Set device name */
    const char *name = device_name ? device_name : "ESP32-S3-Serial";
    int rc = ble_svc_gap_device_name_set(name);
    if (rc != 0) {
        ESP_LOGE(TAG, "Failed to set device name; rc=%d", rc);
        return ESP_FAIL;
    }

    /* Initialize mandatory GATT and GAP services */
    ble_svc_gap_init();
    ble_svc_gatt_init();

    /* Initialize NUS (Nordic UART Service) */
    rc = nus_service_init(nus_rx_callback);
    if (rc != 0) {
        ESP_LOGE(TAG, "Failed to init NUS service; rc=%d", rc);
        return ESP_FAIL;
    }

    /* Initialize BLE store configuration */
    ble_store_config_init();

    /* Set preferred MTU to allow larger transfers */
    ble_att_set_preferred_mtu(512);

    /* Start the host task */
    nimble_port_freertos_init(ble_host_task);

    return ESP_OK;
}

/*******************************************************************************
 * Public API Implementation
 ******************************************************************************/

esp_err_t ble_serial_init(const char *device_name)
{
    ESP_LOGI(TAG, "=== BLE Serial Component Initializing ===");
    ESP_LOGI(TAG, "ESP-IDF Version: %s", esp_get_idf_version());

    /* Validate device name length */
    if (device_name && strlen(device_name) > 29) {
        ESP_LOGE(TAG, "Device name too long (max 29 characters)");
        return ESP_ERR_INVALID_ARG;
    }

    /* Initialize command processor */
    if (cmd_processor_init() != 0) {
        ESP_LOGE(TAG, "Failed to initialize command processor");
        return ESP_FAIL;
    }

    /* Save original vprintf handler and install custom handler for BLE output */
    original_vprintf = esp_log_set_vprintf(ble_vprintf_handler);

    /* Initialize BLE */
    esp_err_t ret = ble_init(device_name);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize BLE");
        return ret;
    }

    ESP_LOGI(TAG, "BLE Serial initialization complete");
    return ESP_OK;
}

esp_err_t ble_serial_register_command(const char *cmd_name,
                                       ble_serial_cmd_handler_t handler,
                                       const char *description)
{
    int ret = cmd_processor_register_command(cmd_name, handler, description);
    if (ret == 0) {
        return ESP_OK;
    }
    return ESP_FAIL;
}

esp_err_t ble_serial_send_response(uint16_t conn_handle, const char *format, ...)
{
    char buffer[256];
    va_list args;

    va_start(args, format);
    int len = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    if (len > 0 && len < sizeof(buffer)) {
        int ret = cmd_processor_send_response(conn_handle, "%s", buffer);
        return (ret == 0) ? ESP_OK : ESP_FAIL;
    }

    return ESP_ERR_INVALID_ARG;
}

esp_err_t ble_serial_enable_logging(void)
{
    cmd_processor_enable_logging();
    return ESP_OK;
}

esp_err_t ble_serial_disable_logging(void)
{
    cmd_processor_disable_logging();
    return ESP_OK;
}

bool ble_serial_is_logging_enabled(void)
{
    return cmd_processor_is_logging_enabled();
}

bool ble_serial_is_connected(void)
{
    return (nus_conn_handle != BLE_HS_CONN_HANDLE_NONE);
}
