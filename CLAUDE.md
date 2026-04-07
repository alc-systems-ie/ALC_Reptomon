# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

ALC Reptomon — a battery-powered BLE sensor beacon for reptile enclosure monitoring. Broadcasts BME688 temperature and humidity readings via non-connectable advertising for passive phone scanning. Optionally connects to an ALC Hub for server-side storage and historical data via authenticated BLE connections (HMAC-SHA256).

**Dev board:** Thingy:53 (`thingy53/nrf5340/cpuapp`)
**Production target:** nRF54L05

## Build Commands

```bash
# Build
west build -b thingy53/nrf5340/cpuapp -p auto

# Flash via J-Link
west flash

# Pristine rebuild
west build -t pristine && west build -b thingy53/nrf5340/cpuapp

# Erase flash (reset to first-boot / setup mode)
nrfjprog --eraseall && west flash
```

## Architecture

### Module Structure

| Module | Files | Role |
|--------|-------|------|
| **Main** | `main.cpp` | Boot, button GPIO, init modules, setup mode on first boot |
| **App** | `app.cpp/hpp` | Orchestration — 2-min sample, 15-min hub window, 6-hour battery, mode management |
| **Climate** | `climate.cpp/hpp` | BME688 temp/humidity via Zephyr sensor API (I2C1, 0x76) |
| **Battery** | `battery.cpp/hpp` | Dummy SoC + voltage (nPM2100 fuel gauge on production board) |
| **BLE** | `ble.cpp/hpp` | Beacon advertising (Set 1), hub window (Set 2), setup mode, GATT service, HMAC auth |
| **Config** | `config.cpp/hpp` | Device name, hub mode, HMAC key — persisted to flash via Zephyr settings/NVS |

### Dual BLE Advertising Sets

- **Set 1 (non-connectable beacon):** Always active. 1s interval. Manufacturer-specific data with temp, humidity, battery, sample age. Phones passively scan.
- **Set 2 (connectable hub window):** 30s every 15 min (hub mode only). Hub connects, authenticates, pulls buffered readings.
- **Setup mode:** Single connectable set ("Reptomon-Setup"). Entered on first boot or button press. Phone writes config, device reboots.

### Operating Modes

```
FIRST_BOOT → SETUP (no config found)
SETUP → NORMAL_BEACON (hub_mode=off) or NORMAL_HUB (hub_mode=on)
NORMAL_* → SETUP (button press)
```

### Hub Authentication Flow

1. Hub connects during 30s window (Advertising Set 2)
2. Hub writes 32-byte challenge to Auth Challenge characteristic
3. Device computes HMAC-SHA256 using shared key (PSA Crypto)
4. Device notifies Auth Response (32B HMAC + 16B name + 1B device type)
5. Device notifies Sensor Data (buffered readings since last connection)

### Advertising Payload (14 bytes manufacturer-specific)

company_id (u16) + device_type (u8) + fw_version (u8) + temp_cx100 (i16) + humidity_pctx100 (u16) + battery_soc (u8) + battery_mv (u16) + sample_age_s (u8)

## Key Configuration

- PSA Crypto (Oberon backend) for HMAC-SHA256
- Extended advertising (`CONFIG_BT_EXT_ADV=y`, `CONFIG_BT_CTLR_ADV_SET=3`)
- BLE FAL for hub filtering
- Settings/NVS for config persistence
- RTT logging (disable `CONFIG_LOG` for production)
- `CONFIG_REBOOT=y` for setup mode disconnect → reboot flow

## C/C++ Linkage Notes

`BT_GATT_SERVICE_DEFINE` and `BT_CONN_CB_DEFINE` require C linkage. They are placed in an `extern "C"` block after `namespace alc` closes in `ble.cpp`. Static UUID instances use `BT_UUID_INIT_128` to avoid compound-literal issues in C++.

## Design Spec

Full design specification: `docs/superpowers/specs/2026-04-07-reptomon-design.md`
Implementation plan: `docs/superpowers/plans/2026-04-07-reptomon-implementation.md`
