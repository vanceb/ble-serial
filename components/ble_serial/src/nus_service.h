/**
 * Nordic UART Service (NUS) Implementation
 *
 * Provides BLE serial communication using standard NUS UUIDs:
 * - Service: 6E400001-B5A3-F393-E0A9-E50E24DCCA9E
 * - RX Char: 6E400002-B5A3-F393-E0A9-E50E24DCCA9E (Write)
 * - TX Char: 6E400003-B5A3-F393-E0A9-E50E24DCCA9E (Notify)
 */

#ifndef NUS_SERVICE_H
#define NUS_SERVICE_H

#include <stdint.h>
#include "host/ble_uuid.h"

/* NUS Service UUID - exported for advertising */
extern const ble_uuid128_t nus_service_uuid;

/* Callback for received data on RX characteristic */
typedef void (*nus_rx_callback_t)(uint16_t conn_handle, const uint8_t *data, uint16_t len);

/**
 * Initialize the NUS GATT service
 * @param rx_callback Function to call when data is received
 * @return 0 on success, error code otherwise
 */
int nus_service_init(nus_rx_callback_t rx_callback);

/**
 * Send data via NUS TX characteristic (notify)
 * @param conn_handle Connection handle
 * @param data Data buffer to send
 * @param len Length of data (max 244 bytes recommended)
 * @return 0 on success, error code otherwise
 */
int nus_send(uint16_t conn_handle, const uint8_t *data, uint16_t len);

#endif /* NUS_SERVICE_H */
