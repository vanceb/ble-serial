/**
 * Nordic UART Service (NUS) Implementation
 */

#include "nus_service.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "services/gatt/ble_svc_gatt.h"
#include "esp_log.h"

static const char *TAG = "NUS";

/* NUS Service UUID: 6E400001-B5A3-F393-E0A9-E50E24DCCA9E */
const ble_uuid128_t nus_service_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x40, 0x6e);

/* NUS RX Characteristic UUID: 6E400002-B5A3-F393-E0A9-E50E24DCCA9E */
static const ble_uuid128_t nus_rx_chr_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x02, 0x00, 0x40, 0x6e);

/* NUS TX Characteristic UUID: 6E400003-B5A3-F393-E0A9-E50E24DCCA9E */
static const ble_uuid128_t nus_tx_chr_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x03, 0x00, 0x40, 0x6e);

/* Characteristic value handles */
static uint16_t nus_tx_handle;

/* User callback for received data */
static nus_rx_callback_t user_rx_callback = NULL;

/* GATT characteristic access callback */
static int nus_chr_access(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    switch (ctxt->op) {
    case BLE_GATT_ACCESS_OP_WRITE_CHR:
        /* RX characteristic written - client sent data */
        ESP_LOGI(TAG, "RX data received, len=%d", OS_MBUF_PKTLEN(ctxt->om));

        if (user_rx_callback) {
            /* Copy data from mbuf chain */
            uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
            uint8_t data[512];

            if (len > sizeof(data)) {
                ESP_LOGW(TAG, "RX data too large, truncating");
                len = sizeof(data);
            }

            os_mbuf_copydata(ctxt->om, 0, len, data);
            user_rx_callback(conn_handle, data, len);
        }
        return 0;

    case BLE_GATT_ACCESS_OP_READ_CHR:
        /* TX characteristic read (not typically used for NUS) */
        ESP_LOGI(TAG, "TX characteristic read");
        return 0;

    default:
        ESP_LOGW(TAG, "Unexpected GATT access op: %d", ctxt->op);
        return BLE_ATT_ERR_UNLIKELY;
    }
}

/* GATT service definition */
static const struct ble_gatt_svc_def nus_gatt_svcs[] = {
    {
        /* NUS Service */
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &nus_service_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                /* RX Characteristic - client writes to this */
                .uuid = &nus_rx_chr_uuid.u,
                .access_cb = nus_chr_access,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {
                /* TX Characteristic - server notifies on this */
                .uuid = &nus_tx_chr_uuid.u,
                .access_cb = nus_chr_access,
                .flags = BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &nus_tx_handle,
            },
            {
                0, /* No more characteristics */
            }
        },
    },
    {
        0, /* No more services */
    },
};

int nus_service_init(nus_rx_callback_t rx_callback)
{
    int rc;

    user_rx_callback = rx_callback;

    /* Register the NUS GATT service */
    rc = ble_gatts_count_cfg(nus_gatt_svcs);
    if (rc != 0) {
        ESP_LOGE(TAG, "Failed to count GATT config; rc=%d", rc);
        return rc;
    }

    rc = ble_gatts_add_svcs(nus_gatt_svcs);
    if (rc != 0) {
        ESP_LOGE(TAG, "Failed to add NUS service; rc=%d", rc);
        return rc;
    }

    ESP_LOGI(TAG, "NUS service registered (TX handle: %d)", nus_tx_handle);
    return 0;
}

int nus_send(uint16_t conn_handle, const uint8_t *data, uint16_t len)
{
    struct os_mbuf *om;

    /* Allocate mbuf for notification */
    om = ble_hs_mbuf_from_flat(data, len);
    if (om == NULL) {
        ESP_LOGE(TAG, "Failed to allocate mbuf");
        return BLE_HS_ENOMEM;
    }

    /* Send notification */
    int rc = ble_gattc_notify_custom(conn_handle, nus_tx_handle, om);
    if (rc != 0) {
        ESP_LOGE(TAG, "Failed to send notification; rc=%d", rc);
        return rc;
    }

    ESP_LOGD(TAG, "Sent %d bytes via NUS TX", len);
    return 0;
}
