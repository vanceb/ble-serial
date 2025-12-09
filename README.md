# BLE Serial - ESP32-S3 Nordic UART Service

A Bluetooth Low Energy (BLE) serial interface for ESP32-S3 using the Nordic UART Service (NUS) protocol. Enables command execution and ESP-IDF log streaming over BLE.

## Features

- **Nordic UART Service (NUS)**: Standard BLE serial protocol compatible with nRF Connect and other NUS-compatible apps
- **Command Processor**: FreeRTOS-based command handling with extensible command set
- **BLE Logging**: Stream ESP-IDF logs to BLE terminal (optional, toggled via command)
- **Built-in Commands**:
  - `hello` - Test connectivity
  - `version` - Show firmware and ESP-IDF version
  - `status` - Display heap usage and uptime
  - `speed` - Throughput test (20 messages)
  - `log on/off` - Toggle BLE logging
  - `reset` - Reboot device
  - `help` - List available commands
- **MTU Negotiation**: Supports up to 512-byte MTU for efficient data transfer
- **Clean BLE Output**: NimBLE internal logs filtered from BLE terminal

## Hardware Requirements

- ESP32-S3 development board
- USB cable for flashing and UART monitoring

## Software Requirements

- ESP-IDF v6.1 or later
- Python 3.8+ with ESP-IDF tools installed
- BLE terminal app (recommended: nRF Connect for Mobile)

## Using as a Component in Your Project

The `ble_serial` component can be integrated into any ESP-IDF project:

### Option 1: Copy Component Directory

1. **Copy the component** to your project:
```bash
cp -r components/ble_serial /path/to/your-project/components/
```

2. **Update your main CMakeLists.txt** to include the component:
```cmake
# In your-project/main/CMakeLists.txt
idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES ble_serial   # Add this
)
```

3. **Add required configuration** to your `sdkconfig.defaults`:
```ini
CONFIG_BT_ENABLED=y
CONFIG_BT_NIMBLE_ENABLED=y
CONFIG_BT_BLUEDROID_ENABLED=n
CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=y
CONFIG_BT_NIMBLE_EXT_ADV=n
```

4. **Use in your code**:
```c
#include "ble_serial.h"

void app_main(void)
{
    // Initialize BLE serial with your device name
    ble_serial_init("MyDevice");

    // Optionally register custom commands
    ble_serial_register_command("test", my_handler, "Test command");

    // Your application code...
}
```

### Option 2: Git Submodule (for version control)

Since the component is nested in `components/ble_serial/` within this repo, you need to tell ESP-IDF where to find it:

```bash
# Add entire repo as submodule in external directory
cd your-project
git submodule add https://github.com/vanceb/ble-serial.git external/ble-serial

# Initialize and update
git submodule update --init --recursive
```

Then **add to your project's root CMakeLists.txt** (before `project()`):

```cmake
# In your-project/CMakeLists.txt
cmake_minimum_required(VERSION 3.16)

# Add the component directory from submodule
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/external/ble-serial/components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(your-project-name)
```

Then follow steps 2-4 from Option 1 (CMakeLists.txt and code usage).

### Component Dependencies

The component automatically handles these dependencies:
- `nvs_flash` - For BLE configuration storage
- `bt` - NimBLE Bluetooth stack
- `freertos` - Task management (private dependency)

No additional manual configuration needed.

### Public API Summary

```c
// Initialize (call once in app_main)
esp_err_t ble_serial_init(const char *device_name);

// Register custom commands
esp_err_t ble_serial_register_command(const char *cmd_name,
                                       ble_serial_cmd_handler_t handler,
                                       const char *description);

// Send responses from command handlers
esp_err_t ble_serial_send_response(uint16_t conn_handle, const char *format, ...);

// Control log streaming
esp_err_t ble_serial_enable_logging(void);
esp_err_t ble_serial_disable_logging(void);
bool ble_serial_is_logging_enabled(void);

// Check connection status
bool ble_serial_is_connected(void);
```

See `main/main.c` for complete usage examples.

## Building and Flashing

### Setup ESP-IDF Environment

```bash
# Source ESP-IDF environment (adjust path to your installation)
. $HOME/esp/esp-idf/export.sh
```

### Build

```bash
idf.py build
```

### Flash

```bash
# Auto-detect port and flash
idf.py flash

# Or specify port
idf.py -p /dev/ttyUSB0 flash
```

### Monitor UART

```bash
idf.py monitor

# Or combined flash and monitor
idf.py flash monitor
```

## Usage

### Connecting via BLE

1. **Build and flash** the firmware to your ESP32-S3
2. **Open nRF Connect** (or compatible BLE app) on your phone/tablet
3. **Scan** for BLE devices
4. **Find** device named `ESP32-S3-Serial`
5. **Connect** to the device
6. **Request MTU increase** (optional but recommended):
   - In nRF Connect: tap the menu icon → Request MTU → enter 512
7. **Navigate** to the Nordic UART Service (UUID: 6E400001-...)
8. **Enable notifications** on the TX characteristic (UUID: 6E400003-...)
9. **Send commands** via the RX characteristic (UUID: 6E400002-...)

### Available Commands

| Command | Description | Example |
|---------|-------------|---------|
| `hello` | Test connectivity | Returns greeting message |
| `version` | Show firmware info | Displays firmware and ESP-IDF versions |
| `status` | System information | Shows heap usage, uptime |
| `speed` | Throughput test | Sends 20 test messages with timing |
| `log on` | Enable BLE logging | ESP-IDF logs appear in BLE terminal |
| `log off` | Disable BLE logging | Logs only go to UART |
| `reset` | Reboot device | Device restarts after sending response |
| `help` | List commands | Shows this command list |

### BLE Logging

By default, ESP-IDF logs only appear on UART. Use `log on` to stream them to BLE:

```
> log on
BLE logging enabled

I (12345) BLE-SERIAL: Initialization complete
I (12346) CMD_PROC: Processing command: 'status'
```

Use `log off` to disable and reduce BLE traffic.

**Note**: UART always shows full logs including NimBLE stack internals. BLE terminal shows clean application logs only.

## Configuration

Default configuration is in `sdkconfig.defaults`:

```ini
# Target device
CONFIG_IDF_TARGET="esp32s3"

# BLE stack (NimBLE)
CONFIG_BT_ENABLED=y
CONFIG_BT_NIMBLE_ENABLED=y
CONFIG_BT_BLUEDROID_ENABLED=n

# BLE role
CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=y

# Use legacy advertising (better compatibility)
CONFIG_BT_NIMBLE_EXT_ADV=n
```

## Architecture

```
┌─────────────────────────────────────────┐
│           BLE Terminal App              │
│         (nRF Connect, etc.)             │
└──────────────┬──────────────────────────┘
               │ BLE (NUS Protocol)
┌──────────────▼──────────────────────────┐
│         ESP32-S3 Firmware               │
│                                         │
│  ┌────────────────────────────────┐    │
│  │   NUS Service (GATT Server)    │    │
│  │  - RX: Receive commands        │    │
│  │  - TX: Send responses/logs     │    │
│  └─────────────┬──────────────────┘    │
│                │                        │
│  ┌─────────────▼──────────────────┐    │
│  │   Command Processor Task       │    │
│  │  - FreeRTOS queue-based        │    │
│  │  - Command parsing/execution   │    │
│  └────────────────────────────────┘    │
│                                         │
│  ┌────────────────────────────────┐    │
│  │   Custom vprintf Handler       │    │
│  │  - Routes ESP_LOG to BLE       │    │
│  │  - Filters NimBLE noise        │    │
│  └────────────────────────────────┘    │
└─────────────────────────────────────────┘
```

## Troubleshooting

### Device not appearing in BLE scan

- Ensure device is powered and firmware flashed successfully
- Check UART output for "Advertising started" message
- Try power cycling the ESP32-S3
- Ensure phone/tablet Bluetooth is enabled

### Cannot connect to device

- Check UART for connection errors
- Try restarting both device and phone
- Ensure no other device is connected

### Truncated responses

- Request MTU increase in your BLE app (512 bytes recommended)
- Check UART logs for "MTU update event" message
- Some older phones may not support larger MTUs

### Logs not appearing in BLE terminal

- Ensure you ran `log on` command
- Verify notifications are enabled on TX characteristic
- Check UART to confirm logs are being generated

### Device resets unexpectedly

- Check UART output for panic/crash messages
- Monitor heap usage with `status` command
- Reduce log verbosity if memory constrained

## File Structure

```
ble-serial/
├── components/
│   └── ble_serial/                  # Reusable BLE Serial component
│       ├── include/
│       │   └── ble_serial.h         # Public API
│       ├── src/
│       │   ├── ble_serial.c         # Component implementation
│       │   ├── nus_service.c        # Nordic UART Service
│       │   ├── nus_service.h
│       │   ├── cmd_processor.c      # Command processing
│       │   └── cmd_processor.h
│       └── CMakeLists.txt
├── main/
│   ├── main.c                       # Example application
│   └── CMakeLists.txt
├── sdkconfig.defaults               # Default configuration
├── CMakeLists.txt                   # Root build config
├── IMPLEMENTATION_PLAN.md           # Development roadmap
└── README.md                        # This file
```

## Development

### Adding Custom Commands

The component supports dynamic command registration. Add commands in your `main.c` after calling `ble_serial_init()`:

```c
#include "ble_serial.h"

/* Define your command handler */
static void cmd_mycommand_handler(uint16_t conn_handle, const char *args)
{
    if (args != NULL) {
        ble_serial_send_response(conn_handle, "You said: %s\r\n", args);
    } else {
        ble_serial_send_response(conn_handle, "Hello from custom command!\r\n");
    }
}

void app_main(void)
{
    /* Initialize BLE serial */
    ble_serial_init("MyDevice");

    /* Register your custom command */
    ble_serial_register_command("mycommand", cmd_mycommand_handler,
                                 "My custom command");

    /* Command is now available and will appear in 'help' output */
}
```

**Features:**
- Up to 128 custom commands can be registered
- Commands automatically appear in `help` output
- Cannot override built-in commands (hello, version, status, speed, log, reset, help)
- Command handlers receive connection handle and optional arguments
- Use `ble_serial_send_response()` to send responses back to the client

**Example handlers** are provided in `main/main.c`:
- `greet` - Greets user by name
- `uptime` - Shows formatted system uptime

### Build Configuration

Modify `sdkconfig` via menuconfig:
```bash
idf.py menuconfig
```

Key settings:
- Component config → Bluetooth → NimBLE Options
- Component config → Log output

## License

This project is provided as-is for educational and development purposes.

## Acknowledgments

- Built with ESP-IDF v6.1
- Uses NimBLE BLE stack
- Implements Nordic UART Service specification
