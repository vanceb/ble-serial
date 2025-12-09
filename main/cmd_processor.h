/**
 * Command Processor
 *
 * Processes commands received over BLE in a dedicated FreeRTOS task
 */

#ifndef CMD_PROCESSOR_H
#define CMD_PROCESSOR_H

#include <stdint.h>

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

#endif /* CMD_PROCESSOR_H */
