/**
 * Command Processor Implementation
 */

#include "cmd_processor.h"
#include "nus_service.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "esp_system.h"
#include "host/ble_hs.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "CMD_PROC";

#define CMD_QUEUE_SIZE 10
#define MAX_CMD_LEN 256

/* Command message structure */
typedef struct {
    uint16_t conn_handle;
    uint16_t len;
    uint8_t data[MAX_CMD_LEN];
} cmd_msg_t;

/* Command queue */
static QueueHandle_t cmd_queue = NULL;

/* BLE logging state */
static bool ble_logging_enabled = false;
static uint16_t log_conn_handle = BLE_HS_CONN_HANDLE_NONE;

/* Custom command registry */
#define MAX_CUSTOM_COMMANDS 128
typedef struct {
    char cmd_name[32];
    cmd_handler_t handler;
    char description[64];
    bool in_use;
} custom_cmd_t;

static custom_cmd_t custom_commands[MAX_CUSTOM_COMMANDS];
static int custom_cmd_count = 0;

/* Forward declarations */
static void cmd_processor_task(void *param);
static void process_command(uint16_t conn_handle, const char *cmd, uint16_t len);
static void send_response(uint16_t conn_handle, const char *fmt, ...);

/* Command handlers */
static void cmd_hello(uint16_t conn_handle);
static void cmd_version(uint16_t conn_handle);
static void cmd_help(uint16_t conn_handle);
static void cmd_status(uint16_t conn_handle);
static void cmd_speed(uint16_t conn_handle);
static void cmd_reset(uint16_t conn_handle);
static void cmd_log(uint16_t conn_handle, const char *arg);

/* Helper functions */
static bool is_builtin_command(const char *cmd_name);
static custom_cmd_t* find_custom_command(const char *cmd_name);

int cmd_processor_init(void)
{
    /* Initialize custom command registry */
    memset(custom_commands, 0, sizeof(custom_commands));
    custom_cmd_count = 0;

    /* Create command queue */
    cmd_queue = xQueueCreate(CMD_QUEUE_SIZE, sizeof(cmd_msg_t));
    if (cmd_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create command queue");
        return -1;
    }

    /* Create command processor task */
    BaseType_t ret = xTaskCreate(cmd_processor_task, "cmd_proc", 4096, NULL, 5, NULL);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create command processor task");
        vQueueDelete(cmd_queue);
        return -1;
    }

    ESP_LOGI(TAG, "Command processor initialized");
    return 0;
}

int cmd_processor_queue(uint16_t conn_handle, const uint8_t *data, uint16_t len)
{
    cmd_msg_t msg;

    if (len > MAX_CMD_LEN) {
        ESP_LOGW(TAG, "Command too long (%d bytes), truncating", len);
        len = MAX_CMD_LEN;
    }

    msg.conn_handle = conn_handle;
    msg.len = len;
    memcpy(msg.data, data, len);

    if (xQueueSend(cmd_queue, &msg, pdMS_TO_TICKS(100)) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to queue command (queue full)");
        return -1;
    }

    return 0;
}

static void cmd_processor_task(void *param)
{
    cmd_msg_t msg;

    ESP_LOGI(TAG, "Command processor task started");

    while (1) {
        /* Wait for commands from queue */
        if (xQueueReceive(cmd_queue, &msg, portMAX_DELAY) == pdTRUE) {
            /* Null-terminate the command */
            char cmd[MAX_CMD_LEN + 1];
            memcpy(cmd, msg.data, msg.len);
            cmd[msg.len] = '\0';

            /* Remove trailing whitespace */
            while (msg.len > 0 && (cmd[msg.len - 1] == '\r' || cmd[msg.len - 1] == '\n' || cmd[msg.len - 1] == ' ')) {
                cmd[--msg.len] = '\0';
            }

            ESP_LOGI(TAG, "Processing command: '%s'", cmd);

            /* Process the command */
            process_command(msg.conn_handle, cmd, msg.len);
        }
    }
}

static void process_command(uint16_t conn_handle, const char *cmd, uint16_t len)
{
    if (len == 0) {
        return;
    }

    /* Parse command and arguments */
    char cmd_name[32];
    char cmd_arg[224];  /* Increased to allow longer arguments */
    int tokens = sscanf(cmd, "%31s %223[^\n]", cmd_name, cmd_arg);

    /* Prepare args pointer (NULL if no arguments) */
    const char *args = (tokens >= 2) ? cmd_arg : NULL;

    /* Execute built-in command */
    if (strcmp(cmd_name, "hello") == 0) {
        cmd_hello(conn_handle);
    } else if (strcmp(cmd_name, "version") == 0) {
        cmd_version(conn_handle);
    } else if (strcmp(cmd_name, "help") == 0) {
        cmd_help(conn_handle);
    } else if (strcmp(cmd_name, "status") == 0) {
        cmd_status(conn_handle);
    } else if (strcmp(cmd_name, "speed") == 0) {
        cmd_speed(conn_handle);
    } else if (strcmp(cmd_name, "reset") == 0) {
        cmd_reset(conn_handle);
    } else if (strcmp(cmd_name, "log") == 0) {
        if (tokens >= 2) {
            cmd_log(conn_handle, cmd_arg);
        } else {
            send_response(conn_handle, "Usage: log [on|off]\r\n");
        }
    } else {
        /* Check for custom command */
        custom_cmd_t *custom_cmd = find_custom_command(cmd_name);
        if (custom_cmd != NULL && custom_cmd->handler != NULL) {
            custom_cmd->handler(conn_handle, args);
        } else {
            send_response(conn_handle, "Unknown command: '%s'\r\nType 'help' for available commands.\r\n", cmd_name);
        }
    }
}

static void send_response(uint16_t conn_handle, const char *fmt, ...)
{
    char buffer[256];
    va_list args;

    va_start(args, fmt);
    int len = vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);

    if (len > 0 && len < sizeof(buffer)) {
        nus_send(conn_handle, (uint8_t *)buffer, len);

        /* Add delay between notifications to prevent them from being dropped.
         * This is a simple solution that works for most cases.
         *
         * For higher throughput, consider implementing a notification queue with
         * flow control (Option 2):
         * - Queue pending notifications in a FreeRTOS queue
         * - Track notification completion via BLE stack callbacks
         * - Send next notification from queue when previous completes
         * - This eliminates artificial delays and maximizes throughput
         */
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

/* Command: hello */
static void cmd_hello(uint16_t conn_handle)
{
    send_response(conn_handle, "Hello from ESP32-S3!\r\n");
}

/* Command: version */
static void cmd_version(uint16_t conn_handle)
{
    send_response(conn_handle, "Firmware: BLE Serial v1.0\r\nESP-IDF: %s\r\n", esp_get_idf_version());
}

/* Command: help */
static void cmd_help(uint16_t conn_handle)
{
    send_response(conn_handle, "Available commands:\r\n");
    send_response(conn_handle, "  hello        - Say hello\r\n");
    send_response(conn_handle, "  version      - Show firmware version\r\n");
    send_response(conn_handle, "  status       - Show system status\r\n");
    send_response(conn_handle, "  speed        - Test throughput with multiple messages\r\n");
    send_response(conn_handle, "  log [on|off] - Enable/disable BLE logging\r\n");
    send_response(conn_handle, "  reset        - Reboot device\r\n");
    send_response(conn_handle, "  help         - Show this help\r\n");

    /* List custom commands */
    if (custom_cmd_count > 0) {
        send_response(conn_handle, "\r\nCustom commands:\r\n");
        for (int i = 0; i < MAX_CUSTOM_COMMANDS; i++) {
            if (custom_commands[i].in_use) {
                send_response(conn_handle, "  %-12s - %s\r\n",
                             custom_commands[i].cmd_name,
                             custom_commands[i].description);
            }
        }
    }
}

/* Command: status */
static void cmd_status(uint16_t conn_handle)
{
    send_response(conn_handle,
        "=== System Status ===\r\n"
        "Free heap: %lu bytes\r\n"
        "Min free heap: %lu bytes\r\n"
        "Uptime: %lu seconds\r\n",
        esp_get_free_heap_size(),
        esp_get_minimum_free_heap_size(),
        esp_log_timestamp() / 1000);
}

/* Command: speed - Test throughput with multiple rapid messages */
static void cmd_speed(uint16_t conn_handle)
{
    send_response(conn_handle, "=== Speed Test Starting ===\r\n");

    uint32_t start_time = esp_log_timestamp();

    /* Send 20 test messages simulating log output */
    for (int i = 1; i <= 20; i++) {
        send_response(conn_handle, "[%d] Test message %d - timestamp: %lu ms\r\n",
                     i, i, esp_log_timestamp());
    }

    uint32_t end_time = esp_log_timestamp();
    uint32_t duration = end_time - start_time;

    send_response(conn_handle, "=== Speed Test Complete ===\r\n");
    send_response(conn_handle, "Sent 20 messages in %lu ms (avg %lu ms/msg)\r\n",
                 duration, duration / 20);
}

/* Command: reset - Reboot the device */
static void cmd_reset(uint16_t conn_handle)
{
    send_response(conn_handle, "Rebooting device...\r\n");
    vTaskDelay(pdMS_TO_TICKS(100)); /* Give time for message to send */
    esp_restart();
}

/* Command: log - Enable/disable BLE logging */
static void cmd_log(uint16_t conn_handle, const char *arg)
{
    if (strcmp(arg, "on") == 0) {
        ble_logging_enabled = true;
        send_response(conn_handle, "BLE logging enabled\r\n");
    } else if (strcmp(arg, "off") == 0) {
        ble_logging_enabled = false;
        send_response(conn_handle, "BLE logging disabled\r\n");
    } else {
        send_response(conn_handle, "Invalid parameter. Usage: log [on|off]\r\n");
    }
}

/* Helper: Check if command name is a built-in command */
static bool is_builtin_command(const char *cmd_name)
{
    static const char *builtins[] = {
        "hello", "version", "help", "status", "speed", "reset", "log"
    };

    for (int i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++) {
        if (strcmp(cmd_name, builtins[i]) == 0) {
            return true;
        }
    }
    return false;
}

/* Helper: Find custom command by name */
static custom_cmd_t* find_custom_command(const char *cmd_name)
{
    for (int i = 0; i < MAX_CUSTOM_COMMANDS; i++) {
        if (custom_commands[i].in_use &&
            strcmp(custom_commands[i].cmd_name, cmd_name) == 0) {
            return &custom_commands[i];
        }
    }
    return NULL;
}

/* Public API: Register a custom command */
int cmd_processor_register_command(const char *cmd_name,
                                     cmd_handler_t handler,
                                     const char *description)
{
    /* Validate parameters */
    if (cmd_name == NULL || handler == NULL || description == NULL) {
        ESP_LOGE(TAG, "Invalid command parameters");
        return -1;
    }

    if (strlen(cmd_name) == 0 || strlen(cmd_name) >= 32) {
        ESP_LOGE(TAG, "Command name must be 1-31 characters");
        return -1;
    }

    if (strlen(description) >= 64) {
        ESP_LOGE(TAG, "Description must be < 64 characters");
        return -1;
    }

    /* Check if it's a built-in command */
    if (is_builtin_command(cmd_name)) {
        ESP_LOGE(TAG, "Cannot override built-in command: %s", cmd_name);
        return -1;
    }

    /* Check if command already registered */
    if (find_custom_command(cmd_name) != NULL) {
        ESP_LOGE(TAG, "Command already registered: %s", cmd_name);
        return -1;
    }

    /* Find free slot */
    for (int i = 0; i < MAX_CUSTOM_COMMANDS; i++) {
        if (!custom_commands[i].in_use) {
            strncpy(custom_commands[i].cmd_name, cmd_name, sizeof(custom_commands[i].cmd_name) - 1);
            custom_commands[i].cmd_name[sizeof(custom_commands[i].cmd_name) - 1] = '\0';

            custom_commands[i].handler = handler;

            strncpy(custom_commands[i].description, description, sizeof(custom_commands[i].description) - 1);
            custom_commands[i].description[sizeof(custom_commands[i].description) - 1] = '\0';

            custom_commands[i].in_use = true;
            custom_cmd_count++;

            ESP_LOGI(TAG, "Registered custom command: %s", cmd_name);
            return 0;
        }
    }

    ESP_LOGE(TAG, "Command registry full (%d/%d)", custom_cmd_count, MAX_CUSTOM_COMMANDS);
    return -1;
}

/* Public API: Send response wrapper */
int cmd_processor_send_response(uint16_t conn_handle, const char *format, ...)
{
    char buffer[256];
    va_list args;

    va_start(args, format);
    int len = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    if (len > 0 && len < sizeof(buffer)) {
        send_response(conn_handle, "%s", buffer);
        return 0;
    }

    return -1;
}

/* Public API: Set connection handle for logging */
void cmd_processor_set_conn_handle(uint16_t conn_handle)
{
    log_conn_handle = conn_handle;
}

/* Public API: Send log output to BLE if enabled and connected */
void cmd_processor_send_log(const char *log_str, uint16_t len)
{
    /* Only send if logging is enabled and we have an active connection */
    if (ble_logging_enabled && log_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        /* Send without the delay since logs are already rate-limited by the system */
        nus_send(log_conn_handle, (const uint8_t *)log_str, len);
    }
}

/* Public API: Enable BLE logging */
void cmd_processor_enable_logging(void)
{
    ble_logging_enabled = true;
}

/* Public API: Disable BLE logging */
void cmd_processor_disable_logging(void)
{
    ble_logging_enabled = false;
}

/* Public API: Check if BLE logging is enabled */
bool cmd_processor_is_logging_enabled(void)
{
    return ble_logging_enabled;
}
