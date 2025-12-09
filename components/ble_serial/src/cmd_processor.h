/**
 * Command Processor
 *
 * Processes commands received over BLE in a dedicated FreeRTOS task
 */

#ifndef CMD_PROCESSOR_H
#define CMD_PROCESSOR_H

#include <stdint.h>
#include <stdbool.h>

/**
 * Initialize command processor task
 * @return 0 on success, error code otherwise
 */
int cmd_processor_init(void);

/**
 * Queue a command for processing
 * Called from BLE RX callback to pass data to processor task
 * @param conn_handle BLE connection handle for sending response
 * @param data Command data
 * @param len Length of command data
 * @return 0 on success, error code otherwise
 */
int cmd_processor_queue(uint16_t conn_handle, const uint8_t *data, uint16_t len);

/**
 * Set the current BLE connection handle for logging
 * @param conn_handle BLE connection handle (or BLE_HS_CONN_HANDLE_NONE if disconnected)
 */
void cmd_processor_set_conn_handle(uint16_t conn_handle);

/**
 * Send log output to BLE if logging is enabled and connected
 * @param log_str Log string to send
 * @param len Length of log string
 */
void cmd_processor_send_log(const char *log_str, uint16_t len);

/**
 * Enable BLE logging
 */
void cmd_processor_enable_logging(void);

/**
 * Disable BLE logging
 */
void cmd_processor_disable_logging(void);

/**
 * Check if BLE logging is enabled
 * @return true if enabled, false otherwise
 */
bool cmd_processor_is_logging_enabled(void);

/**
 * Command handler callback type for custom commands
 */
typedef void (*cmd_handler_t)(uint16_t conn_handle, const char *args);

/**
 * Register a custom command
 * @param cmd_name Command name (alphanumeric, max 31 chars)
 * @param handler Callback function to handle the command
 * @param description Brief description for help text (max 63 chars)
 * @return 0 on success, error code otherwise
 */
int cmd_processor_register_command(const char *cmd_name,
                                     cmd_handler_t handler,
                                     const char *description);

/**
 * Send response to BLE client (wrapper for internal send_response)
 * @param conn_handle BLE connection handle
 * @param format Printf-style format string
 * @param ... Variable arguments
 * @return 0 on success, error code otherwise
 */
int cmd_processor_send_response(uint16_t conn_handle, const char *format, ...);

#endif /* CMD_PROCESSOR_H */
