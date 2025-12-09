/**
 * BLE Serial Component - Example Application
 *
 * Demonstrates how to use the ble_serial component in your application.
 */

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "ble_serial.h"

static const char *TAG = "EXAMPLE";

/* Example custom command handler: greet */
static void cmd_greet_handler(uint16_t conn_handle, const char *args)
{
    if (args != NULL && strlen(args) > 0) {
        ble_serial_send_response(conn_handle, "Hello, %s! Nice to meet you.\r\n", args);
    } else {
        ble_serial_send_response(conn_handle, "Hello! Please provide your name: greet <name>\r\n");
    }
}

/* Example custom command handler: uptime */
static void cmd_uptime_handler(uint16_t conn_handle, const char *args)
{
    uint32_t uptime_ms = esp_log_timestamp();
    uint32_t uptime_sec = uptime_ms / 1000;
    uint32_t hours = uptime_sec / 3600;
    uint32_t minutes = (uptime_sec % 3600) / 60;
    uint32_t seconds = uptime_sec % 60;

    ble_serial_send_response(conn_handle, "Uptime: %02lu:%02lu:%02lu\r\n", hours, minutes, seconds);
}

void app_main(void)
{
    ESP_LOGI(TAG, "=== BLE Serial Example Application ===");

    /* Initialize the BLE serial component with custom device name */
    esp_err_t ret = ble_serial_init("MyESP32Device");
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize BLE serial: %d", ret);
        return;
    }

    ESP_LOGI(TAG, "BLE Serial initialized successfully");

    /* Register custom commands */
    ret = ble_serial_register_command("greet", cmd_greet_handler, "Greet someone by name");
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register 'greet' command");
    }

    ret = ble_serial_register_command("uptime", cmd_uptime_handler, "Show formatted uptime");
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register 'uptime' command");
    }

    ESP_LOGI(TAG, "Device is advertising and ready for connection");
    ESP_LOGI(TAG, "Connect with nRF Connect and try commands:");
    ESP_LOGI(TAG, "  - help      : List available commands");
    ESP_LOGI(TAG, "  - status    : Show system status");
    ESP_LOGI(TAG, "  - greet     : Custom command - greet someone");
    ESP_LOGI(TAG, "  - uptime    : Custom command - show uptime");
    ESP_LOGI(TAG, "  - log on    : Enable BLE logging");
    ESP_LOGI(TAG, "  - log off   : Disable BLE logging");

    /* Example: Enable BLE logging programmatically */
    // ble_serial_enable_logging();

    /* Your application code here */
    while (1) {
        /* Check connection status */
        if (ble_serial_is_connected()) {
            ESP_LOGD(TAG, "BLE client connected");
        }

        /* Your periodic tasks */
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}
