# Reptomon Design Specification

**Date:** 2026-04-07
**Status:** Draft
**Platform:** Nordic NCS v3.2.4, C++20
**Dev board:** Thingy:53 (nRF5340)
**Production target:** nRF54L05

## Overview

Reptomon is a battery-powered BLE sensor beacon for monitoring reptile enclosures. It measures temperature and humidity via a BME688 sensor and broadcasts readings continuously for passive phone scanning. An optional hub integration mode enables periodic authenticated connections for server-side storage, historical data, and trend analysis.

The device is a spin-off from the ALC Room Master, using the Carefree infrastructure during development. It differs from the Room Master in two key ways: it monitors only temperature and humidity (no sound or light), and it supports two operating variants — standalone phone beacon and hub-integrated.

### Target Market

- Reptile keepers wanting continuous enclosure monitoring without in-vivarium displays.
- Pet shops and collectors needing historical data and alerting across multiple enclosures via hub integration.

### Key Differentiators

- No display — small form factor, long battery life, flexible placement.
- Phone reads data passively from BLE advertising — no connection or pairing required.
- Optional hub upgrade path — user can start phone-only and add a hub later.

## Architecture

### Module Structure

| Module | Files | Responsibility |
|--------|-------|----------------|
| **Main** | `main.cpp` | Boot, button GPIO init, enter setup mode or normal operation |
| **App** | `app.cpp`, `app.hpp` | Orchestration — 2-min sample cycle, 15-min hub window scheduling, mode management |
| **Climate** | `climate.cpp`, `climate.hpp` | BME688 forced-mode reads via Zephyr sensor API. Returns temp (°C×100) and humidity (%×100) |
| **BLE** | `ble.cpp`, `ble.hpp` | Beacon advertising (Set 1), hub connectable window (Set 2), setup mode, GATT service, HMAC-SHA256 auth |
| **Battery** | `battery.cpp`, `battery.hpp` | Dummy SoC + voltage for Thingy:53 dev. nPM2100 fuel gauge on production board |

### Data Flow

```
┌──────────┐    button IRQ     ┌──────────┐
│  main    │──────────────────→│   app    │
│          │   boot + init     │          │
└──────────┘                   └────┬─────┘
                                    │
                    ┌───────────────┼───────────────┐
                    │               │               │
               ┌────▼────┐   ┌─────▼─────┐   ┌─────▼─────┐
               │ climate │   │    ble    │   │  battery  │
               │ BME688  │   │ Adv+GATT │   │  (dummy)  │
               └─────────┘   └───────────┘   └───────────┘
```

### Module APIs

**Climate:**
- `Init() → int`
- `Read() → ClimateReading { temp_cx100, humidity_pctx100 }`

**Battery:**
- `Init() → int`
- `Read() → BatteryReading { soc_pct, voltage_mv }`

**BLE:**
- `Init(config) → int`
- `StartBeacon() → int`
- `StopBeacon() → int`
- `UpdateBeaconPayload(ClimateReading, BatteryReading) → int`
- `StartSetupMode() → int`
- `StartHubWindow() → int`
- `StopHubWindow() → int`
- `SetSensorBuffer(readings[], count) → void`
- `RegisterConfigCallback(fn) → void`

**App:**
- `Init() → int`
- `Run() → void` (main loop, never returns)
- `OnButtonPress() → void` (ISR-safe, sets flag)

## Operating Modes

### Setup Mode

Entered by button press (any time) or on first boot (no config stored).

1. Stop all normal advertising.
2. Start a single connectable advertising set with device name "Reptomon-Setup".
3. Phone app connects, discovers GATT config service, writes: device name (user-chosen), hub mode on/off.
4. Config stored to flash (Zephyr `settings` subsystem, NVS backend).
5. On disconnect, device reboots into normal operation with new config.

### Normal Mode — Beacon Only (hub mode off)

Simplest operating mode. Two timers:

- **Every 2 min:** BME688 forced read → update advertising payload.
- **Always:** Advertising Set 1 (non-connectable, 1s interval).

No connections, no hub windows. Lowest power.

### Normal Mode — Beacon + Hub (hub mode on)

Adds the hub connection window:

- **Every 2 min:** BME688 forced read → update advertising payload, buffer reading.
- **Always:** Advertising Set 1 (non-connectable, 1s interval).
- **Every 15 min:** Start Advertising Set 2 (connectable, 30s window). Hub connects, authenticates, pulls buffered readings, disconnects. Or window times out, Set 2 stops.

Between hub windows, the device buffers up to 8 readings so the hub gets the full history in one notification.

### State Transitions

```
FIRST_BOOT ──→ SETUP (no config found)
SETUP ──→ NORMAL_BEACON (hub mode off, on disconnect)
SETUP ──→ NORMAL_HUB (hub mode on, on disconnect)
NORMAL_BEACON ──→ SETUP (button press)
NORMAL_HUB ──→ SETUP (button press)
```

### Battery Behaviour

No firmware-level low-battery behaviour. The phone app and/or server are responsible for alerting the user when battery state is low or critical based on the advertised `battery_soc` value.

## BLE Advertising

### Dual Advertising Sets

The nRF5340 BLE controller supports multiple concurrent advertising sets via time-division multiplexing.

- **Advertising Set 1 — Non-connectable beacon.** Runs continuously at 1s interval. Manufacturer-specific data carries sensor readings. Any phone passively scanning sees the data without connecting.
- **Advertising Set 2 — Connectable for hub.** Starts for a 30s window every 15 minutes (only when hub mode is enabled). Hub connects, authenticates, retrieves buffered data, disconnects.

### Advertising Payload

Manufacturer-specific data (AD Type 0xFF):

| Field | Type | Description |
|-------|------|-------------|
| `company_id` | `uint16_t` | ALC company ID |
| `device_type` | `uint8_t` | 0x02 = Reptomon |
| `fw_version` | `uint8_t` | Major.minor packed |
| `temp_cx100` | `int16_t` | Temperature °C × 100 |
| `humidity_pctx100` | `uint16_t` | Humidity % × 100 |
| `battery_soc` | `uint8_t` | 0-100% |
| `battery_mv` | `uint16_t` | Battery voltage mV |
| `sample_age_s` | `uint8_t` | Seconds since last BME688 reading (caps at 255) |

**Total:** 14 bytes (12 payload + 2 company ID). Fits comfortably in the 31-byte legacy advertising limit with room for flags and AD headers.

**Scan response:** Contains the user-configured device name (e.g. "Vivarium Left") or "Reptomon" as default.

### Phone App Experience

- User opens app → passive BLE scan picks up advertising data within 1-3 seconds.
- Data staleness: up to 2 minutes (last BME688 sample). `sample_age_s` lets the app display freshness.
- No connection, no pairing required for reading data.
- nRF Connect app (iOS/Android) displays the raw manufacturer-specific data as hex — sufficient for PoC validation.

## GATT Service

Single custom ALC Reptomon service used in both setup mode and hub connections.

### Characteristics

| Characteristic | UUID Suffix | Properties | Used In | Format |
|----------------|-------------|------------|---------|--------|
| **Config** | `0001` | Read, Write | Setup | Device name (16B) + hub_mode (1B) |
| **Auth Challenge** | `0002` | Write | Hub | 32-byte challenge from hub |
| **Auth Response** | `0003` | Notify | Hub | 32-byte HMAC-SHA256 + device ID |
| **Sensor Data** | `0004` | Notify | Hub | Buffered readings (up to 8) |

### Hub Connection Flow

1. Advertising Set 2 starts (connectable, 30s window).
2. Hub connects, MTU exchange (MTU ≥ 64 for auth response).
3. Hub writes 32-byte challenge to Auth Challenge characteristic.
4. Device computes HMAC-SHA256 over challenge using shared secret.
5. Device sends Auth Response notification (32-byte HMAC + device ID).
6. Hub validates response.
7. Device sends Sensor Data notification (all buffered readings).
8. Hub or device disconnects.
9. Advertising Set 2 stops.

### Sensor Data Notification Payload

Header (2 bytes):

| Field | Type | Description |
|-------|------|-------------|
| `reading_count` | `uint8_t` | Number of readings in this notification |
| `sample_interval` | `uint8_t` | Sampling interval in seconds (120) |

Per reading (7 bytes, repeated up to 8 times):

| Field | Type | Description |
|-------|------|-------------|
| `timestamp_offset` | `uint16_t` | Seconds since first reading in buffer |
| `temp_cx100` | `int16_t` | Temperature °C × 100 |
| `humidity_pctx100` | `uint16_t` | Humidity % × 100 |
| `battery_soc` | `uint8_t` | 0-100% |

**Max notification size:** 2 + (8 × 7) = 58 bytes. Fits in a single ATT notification with MTU 64.

### Setup Mode Config Write

Phone app writes to Config characteristic during setup:

| Field | Type | Description |
|-------|------|-------------|
| `device_name` | `char[16]` | User-chosen name, null-terminated |
| `hub_mode` | `uint8_t` | 0 = off, 1 = on |

## Config Persistence

Zephyr `settings` subsystem with NVS backend on internal flash.

| Key | Type | Description |
|-----|------|-------------|
| `reptomon/name` | `char[16]` | Device name |
| `reptomon/hub_mode` | `bool` | Hub window enabled |
| `reptomon/hub_key` | `uint8_t[32]` | HMAC-SHA256 shared secret |

Loaded at boot. Written during setup mode. Survives power cycles.

## Timing

| Event | Interval | Action |
|-------|----------|--------|
| BME688 sample | 2 min | `Climate::Read()` → update beacon payload, buffer reading |
| Hub window | 15 min | `BLE::StartHubWindow()` → 30s connectable → stop |
| Battery read | 6 hours | `Battery::Read()` → update beacon payload |
| Button press | Any time | Enter setup mode, return to normal on disconnect |

## Power Budget (Estimated)

Based on 2-minute BME688 sampling, 1s beacon advertising interval:

| Component | Avg Current |
|-----------|------------|
| nRF5340 idle (System ON, RTC) | ~1.5 µA |
| Non-connectable advertising @ 1s | ~4-5 µA |
| BME688 forced read / 2 min | ~0.9 µA |
| Hub window (30s / 15 min, amortised) | ~0.5 µA |
| **Total** | **~7-8 µA** |

**Battery life estimates:**
- CR2032 (225 mAh): ~3+ years
- CR2477 (1000 mAh): ~14 years (self-discharge limited)

Production power profiling will be done on the nRF54L05 board. These estimates are for architectural validation only.

## Kconfig (prj.conf)

### Retain from Room Master
- `CONFIG_CPP=y`, `CONFIG_STD_CPP20=y`
- `CONFIG_GPIO=y`, `CONFIG_I2C=y`, `CONFIG_SENSOR=y`
- `CONFIG_BT=y`, `CONFIG_BT_PERIPHERAL=y`
- `CONFIG_BT_FILTER_ACCEPT_LIST=y`
- `CONFIG_NRF_SECURITY=y`, `CONFIG_PSA_WANT_ALG_HMAC=y`, `CONFIG_PSA_WANT_ALG_SHA_256=y`
- `CONFIG_LOG=y`, `CONFIG_USE_SEGGER_RTT=y`, `CONFIG_LOG_BACKEND_RTT=y`, `CONFIG_LOG_BACKEND_UART=n`
- `CONFIG_BOOTLOADER_MCUBOOT=y`

### Add
- `CONFIG_BT_EXT_ADV=y` (multiple advertising sets)
- `CONFIG_BT_CTLR_ADV_SET=2` (two concurrent sets)
- `CONFIG_SETTINGS=y`, `CONFIG_NVS=y`, `CONFIG_FLASH=y` (config persistence)

### Remove
- `CONFIG_AUDIO=y`, `CONFIG_AUDIO_DMIC=y` (no sound module)
- `CONFIG_BT_RX_STACK_SIZE=4096` (revert to default — no HMAC in hot path for beacon)

### Update
- `CONFIG_BT_DEVICE_NAME="Reptomon"`

## Board Overlay

Minimal for Thingy:53 — BME688 and I2C already defined in base DTS.

Overlay needs:
- Button GPIO for setup mode trigger (Thingy:53 has a user button available)

## File Tree

```
alc_reptomon/
├── CMakeLists.txt
├── prj.conf
├── CLAUDE.md
├── boards/
│   └── thingy53_nrf5340_cpuapp.overlay
├── src/
│   ├── main.cpp
│   ├── app.cpp
│   ├── app.hpp
│   ├── ble.cpp
│   ├── ble.hpp
│   ├── climate.cpp
│   ├── climate.hpp
│   ├── battery.cpp
│   └── battery.hpp
└── docs/
    └── superpowers/
        └── specs/
            └── 2026-04-07-reptomon-design.md
```

## Future Work (Out of Scope)

- **nRF54L05 production board:** Custom PCB with nPM2100 PMIC, CR2032 holder, BME688, button. Board overlay and battery module swap.
- **Flutter phone app:** Passive BLE scanner with device registration, live readings, setup mode provisioning.
- **Hub firmware (nRF7002 DK):** Bespoke ALC hub based on existing hub family, Wi-Fi forwarding to server.
- **Server/database:** Storage, historical trends, alerting. Separate project.
- **Alert thresholds:** Configurable via setup mode for server-side or app-side alerting.
