/**
 * BLE Serial Component - Public API
 *
 * A reusable ESP-IDF component that provides BLE serial communication
 * using the Nordic UART Service (NUS) protocol.
 *
 * Features:
 * - BLE serial communication via Nordic UART Service
 * - Command registration and processing
 * - Optional ESP-IDF log streaming to BLE
 * - MTU negotiation and flow control
 *
 * Usage:
 * 1. Call ble_serial_init() with device name
 * 2. Optionally register custom commands
 * 3. Use ble_serial_enable_logging() to stream logs to BLE
 */

#ifndef BLE_SERIAL_H
#define BLE_SERIAL_H

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Command handler callback type
 *
 * @param conn_handle BLE connection handle
 * @param args Command arguments (NULL if no arguments)
 *
 * Example:
 *   void my_cmd_handler(uint16_t conn_handle, const char *args) {
 *       ble_serial_send_response(conn_handle, "Hello!\r\n");
 *   }
 */
typedef void (*ble_serial_cmd_handler_t)(uint16_t conn_handle, const char *args);

/**
 * Initialize the BLE serial component
 *
 * Sets up BLE stack, Nordic UART Service, and command processor.
 * Must be called before any other BLE serial functions.
 *
 * @param device_name BLE device name (max 29 characters, NULL for default "ESP32-S3-Serial")
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if device_name too long
 *     - ESP_FAIL on initialization failure
 */
esp_err_t ble_serial_init(const char *device_name);

/**
 * Register a custom command handler
 *
 * Allows applications to add custom commands beyond the built-in ones.
 * Command names must be unique and are case-sensitive.
 *
 * Built-in commands (cannot be overridden):
 * - hello, version, status, speed, log, reset, help
 *
 * @param cmd_name Command name (alphanumeric, max 31 characters)
 * @param handler Callback function to handle the command
 * @param description Brief description for help text (max 63 characters)
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if parameters invalid
 *     - ESP_ERR_NO_MEM if no space for more commands
 *     - ESP_ERR_INVALID_STATE if command already registered
 */
esp_err_t ble_serial_register_command(const char *cmd_name,
                                       ble_serial_cmd_handler_t handler,
                                       const char *description);

/**
 * Send a response to the connected BLE client
 *
 * Formats and sends a string to the BLE terminal. Automatically handles
 * MTU limitations and applies flow control delay.
 *
 * @param conn_handle BLE connection handle (from command callback)
 * @param format Printf-style format string
 * @param ... Variable arguments for format string
 * @return
 *     - ESP_OK on success
 *     - ESP_ERR_INVALID_ARG if conn_handle invalid
 *     - ESP_FAIL on transmission failure
 */
esp_err_t ble_serial_send_response(uint16_t conn_handle, const char *format, ...);

/**
 * Enable ESP-IDF log streaming to BLE
 *
 * When enabled, all ESP_LOG output will be sent to the BLE terminal
 * in addition to UART. Can be toggled at runtime.
 *
 * @return ESP_OK on success
 */
esp_err_t ble_serial_enable_logging(void);

/**
 * Disable ESP-IDF log streaming to BLE
 *
 * Stops sending ESP_LOG output to BLE. Logs will only go to UART.
 *
 * @return ESP_OK on success
 */
esp_err_t ble_serial_disable_logging(void);

/**
 * Check if BLE logging is currently enabled
 *
 * @return true if logging enabled, false otherwise
 */
bool ble_serial_is_logging_enabled(void);

/**
 * Get current BLE connection status
 *
 * @return true if client connected, false otherwise
 */
bool ble_serial_is_connected(void);

#ifdef __cplusplus
}
#endif

#endif /* BLE_SERIAL_H */
