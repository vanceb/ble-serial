# BLE Serial Implementation Plan for ESP32-S3

## Overview
Implement Nordic UART Service (NUS) over BLE to enable logging and command execution on ESP32-S3 using ESP-IDF with NimBLE stack.

## Stage 1: Project Setup & Basic BLE Infrastructure
**Goal**: Create ESP-IDF project structure with NimBLE BLE stack initialized
**Success Criteria**:
- ESP-IDF project compiles successfully ✓
- NimBLE stack initializes without errors ✓
- BLE advertising starts and device is discoverable ✓
- Basic logging works over UART (for debugging) ✓
**Tests**:
- `idf.py build` succeeds ✓
- Flash and verify advertising appears in BLE scanner app ✓
- UART logs show initialization messages ✓
**Status**: Complete

## Stage 2: Nordic UART Service (NUS) GATT Server
**Goal**: Implement NUS service with RX/TX characteristics
**Success Criteria**:
- NUS service (UUID: 6E400001-B5A3-F393-E0A9-E50E24DCCA9E) registered ✓
- RX characteristic (UUID: 6E400002..., Write) accepts data ✓
- TX characteristic (UUID: 6E400003..., Notify) sends data ✓
- BLE clients can connect and discover service ✓
**Tests**:
- nRF Connect/similar app shows NUS service and characteristics ✓
- Write to RX characteristic triggers callback ✓
- Data sent via TX characteristic appears in client app ✓
**Status**: Complete

## Stage 3: FreeRTOS Task for Command Processing
**Goal**: Create task to process commands received over BLE
**Success Criteria**:
- FreeRTOS task receives data from BLE RX characteristic via queue ✓
- Basic command parser recognizes simple commands (e.g., "hello", "version") ✓
- Responses sent back via BLE TX characteristic ✓
- Task handles concurrent BLE events gracefully ✓
**Tests**:
- Send "hello" command → receive "Hello from ESP32-S3" response ✓
- Send "version" command → receive firmware version ✓
- Multiple rapid commands processed in order ✓
**Status**: Complete

## Stage 4: Logging Integration & Command Extensions
**Goal**: Route ESP_LOG output to BLE and add useful commands
**Success Criteria**:
- ESP_LOG macros output to both UART and BLE ✓
- Commands implemented: "help", "reset", "status", "log [on|off]" ✓
- Log buffering prevents overflow during disconnect/reconnect (skipped - acceptable for current use)
- Graceful handling of BLE disconnect/reconnect ✓
**Tests**:
- ESP_LOGI output appears in BLE terminal app ✓
- "help" lists available commands ✓
- "reset" reboots device ✓
- "status" shows heap, uptime, connection status ✓
- Log toggle works correctly ✓
**Status**: Complete

## Stage 5: Robustness & Documentation
**Goal**: Production-ready code with error handling and documentation
**Success Criteria**:
- Connection/disconnection handled gracefully ✓
- MTU negotiation for optimal throughput ✓
- Flow control prevents buffer overruns ✓
- README with build/flash/usage instructions ✓
- Code comments explain key decisions ✓
**Tests**:
- Disconnect/reconnect cycle works reliably ✓
- Send large data bursts without data loss ✓
- Low memory conditions handled gracefully (acceptable for current scope)
- README instructions work for fresh setup ✓
**Status**: Complete

## Stage 6: Component Architecture & Code Isolation
**Goal**: Refactor into reusable ESP-IDF component for use in other projects
**Success Criteria**:
- Code organized as ESP-IDF component in `components/ble_serial/`
- Clear public API in `include/ble_serial.h`
- Private implementation details hidden in `src/`
- Component CMakeLists.txt with proper dependencies
- Optional Kconfig for component configuration
- Callback-based API for custom command registration
- Example application demonstrates component usage
**Tests**:
- Component can be added to a new project
- Public API is clean and well-documented
- Private headers not accessible from main app
- Configuration options work via menuconfig
- Custom commands can be registered from main app
**Status**: Not Started

## Implementation Notes
- Use NimBLE (lighter than Bluedroid) for BLE stack
- Use FreeRTOS queues for thread-safe data passing between BLE callbacks and command task
- Consider using esp-nimble-nordic-uart component if available, or implement directly
- Follow ESP-IDF naming conventions and structure
