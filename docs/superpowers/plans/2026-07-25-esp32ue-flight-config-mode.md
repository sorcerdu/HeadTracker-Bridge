# ESP32UE Flight/Config Mode Implementation Plan

> **Status: superseded by the implemented startup config-window design.**
> This was an early implementation plan. The current firmware does not use
> a reboot-count trigger to enter config mode. It boots into flight mode while
> opening a 120s config AP window, keeps HTTP alive while the page is active,
> lets ESP-NOW binding start from the Web UI, waits for BLE GATT notifications
> before ESP-NOW forwarding, and throttles ESP-NOW while the config AP is open.

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Original superseded goal:** Make ESP32UE builds default to flight mode, use a quick-reboot config trigger, and fix shared output safety across wired and ESP-NOW outputs.

**Architecture:** Keep the RF-heavy flight path small: BLE + ESP-NOW + wired output run by default, while AP/HTTP only start in config mode. Use pure helper modules for boot-mode and failsafe decisions so the most important behavior can be tested without ESP-IDF.

**Tech Stack:** ESP-IDF via PlatformIO, C, FreeRTOS, NimBLE, ESP-NOW, GPTimer/UART.

---

### Task 1: Test Pure Behavior

**Files:**
- Create: `test/test_boot_mode.c`
- Create: `test/test_output_safety.c`

- [ ] Write tests for quick-reboot mode selection and output failsafe behavior.
- [ ] Run `cc -Wall -Wextra -I main test/test_boot_mode.c main/boot_mode.c -o /tmp/test_boot_mode && /tmp/test_boot_mode` and verify it fails before `main/boot_mode.c` exists.
- [ ] Run `cc -Wall -Wextra -I main test/test_output_safety.c main/output_safety.c -o /tmp/test_output_safety && /tmp/test_output_safety` and verify it fails before `main/output_safety.c` exists.

### Task 2: Implement Boot Mode

**Files:**
- Create: `main/boot_mode.h`
- Create: `main/boot_mode.c`
- Modify: `main/main.c`
- Modify: `main/espnow_backpack.h`
- Modify: `main/espnow_backpack.c`

- [ ] Add `boot_mode_decide()` pure helper.
- [ ] Move quick-reboot counter ownership out of ESP-NOW init and into `app_main()`.
- [ ] Default to flight mode for boot counts 0 and 1; enter config mode on count 2 or higher and reset the counter immediately.
- [ ] In flight mode, reset the counter after 30 seconds.

### Task 3: Implement Shared Output Safety

**Files:**
- Create: `main/output_safety.h`
- Create: `main/output_safety.c`
- Modify: `main/channel_store.h`
- Modify: `main/channel_store.c`
- Modify: `main/main.c`
- Modify: `main/espnow_backpack.c`

- [ ] Add a single snapshot API for channels, data presence, and age.
- [ ] Apply the same stale/failsafe policy to wired outputs and ESP-NOW.
- [ ] ESP-NOW must send centered channels after failsafe timeout instead of repeating stale data.

### Task 4: Split Flight and Config Wi-Fi

**Files:**
- Modify: `main/wifi_ap.h`
- Modify: `main/wifi_ap.c`
- Modify: `main/main.c`
- Modify: `main/ble_client.h`
- Modify: `main/ble_client.c`

- [ ] Change Wi-Fi init to accept `enable_config_ap`.
- [ ] In flight mode, start Wi-Fi as STA only for ESP-NOW and do not start HTTP.
- [ ] In config mode, start APSTA and HTTP server.
- [ ] Only auto-remember newly connected BLE devices in config mode to avoid NVS writes in normal flight.

### Task 5: ESP32UE and Timing Cleanup

**Files:**
- Modify: `platformio.ini`
- Modify: `main/main.c`
- Modify: `main/espnow_backpack.c`
- Modify: `main/ppm_output.c`

- [ ] Add an `esp32ue` PlatformIO environment extending ESP32 WROOM defaults.
- [ ] Pin app-owned real-time tasks to core 1 when more than one FreeRTOS core is available.
- [ ] Replace PPM shared volatile channel reads with a double-buffered pulse table.

### Task 6: Verify

**Files:**
- All modified files.

- [ ] Run native pure C tests.
- [ ] Run `pio run -e esp32ue`.
- [ ] Run `pio run -e esp32c3` if time allows, to make sure the old board remains buildable.
