# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

ALC Reptomon — a Nordic NCS v3.2.4 C++20 BLE peripheral application for environmental monitoring (sound, light, climate) on the Thingy:53 (nRF5340). Reports sensor data to an ALC Hub via authenticated BLE connections using HMAC-SHA256.

**Target board:** `thingy53/nrf5340/cpuapp`

## Build Commands

```bash
# Build
west build -b thingy53/nrf5340/cpuapp -p auto

# Flash via J-Link
west flash

# Pristine rebuild
west build -t pristine && west build -b thingy53/nrf5340/cpuapp
```

## Architecture

### Module Structure

| Module | File | Role |
|--------|------|------|
| **Main** | `main.cpp` | Boot, init, wake source detection |
| **App** | `app.cpp` / `app.hpp` | Orchestration & 60-second sampling cycle |
| **BLE Auth** | `ble_auth_peripheral.cpp` / `ble_auth_peripheral.hpp` | ALC GATT service v2, HMAC-SHA256 challenge/response, FAL |
| **Sound** | `sound.cpp` / `sound.hpp` | VM3011 PDM mic — 50s capture, RMS, dB conversion |
| **Light** | `light.cpp` / `light.hpp` | BH1749 RGB/IR sensor via I2C (0x38) |
| **Climate** | `climate.cpp` / `climate.hpp` | BME688 temp/humidity via Zephyr sensor API (0x76) |

### Sampling Cycle (60 seconds)

1. Stop BLE advertising
2. 50-second PDM sound capture (16 kHz, 16-bit)
3. Read light (BH1749) and climate (BME688) sensors
4. Start advertising — 10-second connection window for hub exchange
5. Send sensor payload via BLE notification
6. Disconnect (or timeout) → sleep remainder of cycle

### BLE Authentication Flow

- Hub connects and writes a challenge to the Auth characteristic
- Device computes HMAC-SHA256 over challenge using shared secret
- Device sends Auth Response notification (53 bytes, requires MTU > 56)
- Hub validates → device added to Filter Accept List for future connections

### Sensor Payload

56-byte packet sent each cycle: deviceId (32B), deviceName (16B), soundLevelDb (u16), lightLevel (u16), tempCx100 (i16), humidityPctx100 (u16), rssiDbm (i8), txPowerDbm (i8).

## Hardware

- **Microphone:** VM3011 PDM (P0.27 DIN, P1.09 CLK)
- **Light sensor:** BH1749 on I2C1 (0x38)
- **Climate sensor:** BME688 on I2C1 (0x76)
- **Audio clock:** 12.288 MHz hfclkaudio
- **Bootloader:** MCUboot + ipc_radio (network core)

## Key Configuration

- PSA Crypto (Oberon backend) for HMAC-SHA256 — not TF-M
- BLE FAL enabled (`CONFIG_BT_FILTER_ACCEPT_LIST=y`, size 4)
- BLE RX stack bumped to 4096 for HMAC in GATT callback context
- RTT logging (disable `CONFIG_LOG` for production)

## Board Overlays Needed

- `boards/thingy53_nrf5340_cpuapp.overlay` — PDM pinctrl, hfclkaudio clock
- `sysbuild/mcuboot/boards/thingy53_nrf5340_cpuapp.overlay`
- `sysbuild/ipc_radio/boards/thingy53_nrf5340_cpunet.overlay`
