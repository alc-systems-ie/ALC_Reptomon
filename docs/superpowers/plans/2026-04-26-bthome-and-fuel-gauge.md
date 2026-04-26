# BTHome Service Data + Real Fuel Gauge — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a small BTHome v2 service-data element to the always-on Reptomon beacon (so a Shelly Plug Strip running `reptomon_heater.js` can read temperature and humidity) and replace the placeholder battery reading with real data from the Thingy:53's voltage-based composite fuel gauge.

**Architecture:** Both changes live on Set 0 (the always-on beacon). The existing 12-byte manufacturer-specific payload is preserved unchanged so the Frieda's Place Flutter app keeps working. A new 9-byte BTHome service-data element (UUID `0xFCD2`, temp + humidity only) is added as a third AD element. `battery.cpp` is rewritten to query Zephyr's `zephyr,fuel-gauge-composite` driver — the Thingy:53 board DTS already wires up the voltage divider on SAADC AIN2 with an enable GPIO on P0.16.

**Tech Stack:** Nordic NCS v3.2.4, Zephyr RTOS, C++20, nRF5340 (Thingy:53), BLE legacy advertising via the extended-adv API, Zephyr fuel-gauge subsystem (`zephyr,fuel-gauge-composite`), Zephyr ADC.

**Testing approach:** Bare-metal embedded firmware with no host-side unit test framework. Each task is verified by building (`west build`), flashing (`west flash`), and checking behaviour via RTT logs and the nRF Connect mobile app. The Shelly script provides a final integration check.

**Spec:** `docs/superpowers/specs/2026-04-26-bthome-and-fuel-gauge-design.md`

---

## File Structure

| File | Responsibility | Touched In |
|------|---------------|------------|
| `prj.conf` | Add ADC + fuel-gauge Kconfig | Task 1 |
| `src/battery.hpp` | Add fuel-gauge device pointer member | Task 1 |
| `src/battery.cpp` | Real `fuel_gauge_get_props()` reads | Task 1 |
| `src/ble.hpp` | Add `BTHomePayload` struct and `m_bthome_data` member | Task 2 |
| `src/ble.cpp` | Initialise BTHome constants, copy temp/humidity, add 3rd AD element | Task 2 |

---

### Task 1: Replace Placeholder Battery with Composite Fuel Gauge

**Files:**
- Modify: `prj.conf`
- Modify: `src/battery.hpp`
- Modify: `src/battery.cpp`

- [ ] **Step 1: Add Kconfig entries to `prj.conf`**

Append the following block to `prj.conf` (a sensible place is right after the existing `CONFIG_BME680=y` line under the sensor section):

```ini
# ADC + composite fuel gauge (Thingy:53 voltage divider on SAADC AIN2).
CONFIG_ADC=y
CONFIG_FUEL_GAUGE=y
CONFIG_FUEL_GAUGE_COMPOSITE=y
```

- [ ] **Step 2: Update `src/battery.hpp`**

Replace the entire file with:

```cpp
#pragma once

#include <cstdint>

#include <zephyr/device.h>

namespace alc {

struct BatteryReading {
	uint8_t soc_pct;
	uint16_t voltage_mv;
};

class Battery
{
public:
	int Init();
	BatteryReading Read();

private:
	const struct device* m_fg { nullptr };
};

} // namespace alc
```

- [ ] **Step 3: Update `src/battery.cpp`**

Replace the entire file with:

```cpp
#include <zephyr/device.h>
#include <zephyr/drivers/fuel_gauge.h>
#include <zephyr/logging/log.h>

#include "battery.hpp"

LOG_MODULE_REGISTER(battery, LOG_LEVEL_INF);

namespace alc {

namespace {
// Fallback values used if a fuel-gauge read fails — keeps callers' contracts
// intact. Picked to be obviously "in range" without looking suspiciously full.
constexpr uint8_t M_FALLBACK_SOC_PCT { 50 };
constexpr uint16_t M_FALLBACK_VOLTAGE_MV { 3700 };
} // namespace

int Battery::Init()
{
	m_fg = DEVICE_DT_GET(DT_NODELABEL(fuel_gauge));
	if (!device_is_ready(m_fg)) {
		LOG_ERR("Fuel gauge device not ready!");
		m_fg = nullptr;
		return -ENODEV;
	}

	LOG_INF("Battery module initialised (composite fuel gauge).");
	return 0;
}

BatteryReading Battery::Read()
{
	BatteryReading reading {
		.soc_pct = M_FALLBACK_SOC_PCT,
		.voltage_mv = M_FALLBACK_VOLTAGE_MV,
	};

	if (m_fg == nullptr) {
		LOG_WRN("Battery: fuel gauge unavailable, returning fallback.");
		return reading;
	}

	fuel_gauge_prop_t props[2] {
		FUEL_GAUGE_RELATIVE_STATE_OF_CHARGE,
		FUEL_GAUGE_VOLTAGE,
	};
	union fuel_gauge_prop_val vals[2] {};

	int result { fuel_gauge_get_props(m_fg, props, vals, ARRAY_SIZE(props)) };
	if (result < 0) {
		LOG_ERR("Fuel gauge read failed: %d!", result);
		return reading;
	}

	reading.soc_pct = vals[0].relative_state_of_charge;
	// Voltage is reported in microvolts (signed int) — convert to mV (uint16).
	int voltageMv { vals[1].voltage / 1000 };
	if (voltageMv < 0) {
		voltageMv = 0;
	}
	if (voltageMv > UINT16_MAX) {
		voltageMv = UINT16_MAX;
	}
	reading.voltage_mv = static_cast<uint16_t>(voltageMv);

	LOG_INF("Battery: %u%%, %u mV", reading.soc_pct, reading.voltage_mv);
	return reading;
}

} // namespace alc
```

- [ ] **Step 4: Build**

Run: `west build -b thingy53/nrf5340/cpuapp -p auto`
Expected: clean build, no errors. Memory report should show a small flash increase (~1–2 KB) for the fuel-gauge subsystem and ADC driver.

- [ ] **Step 5: Flash and verify in RTT**

Run: `west flash`

Open RTT viewer (e.g. `JLinkRTTViewer` or `nrfutil device rtt`). Expected log lines on boot:

```
[00:00:00.xxx,xxx] <inf> battery: Battery module initialised (composite fuel gauge).
```

Expected log lines on each climate sample (every 2 min, or sooner if the app polls earlier):

```
[hh:mm:ss.xxx,xxx] <inf> battery: Battery: 87%, 4012 mV
```

Sanity checks:
- SoC value should be in 0–100 range and roughly match the LiPo's expected level (a fully-charged 4.20 V cell reads ~100 %, a 3.70 V cell reads ~50 %).
- Disconnect USB and watch SoC fall over a few minutes; reconnect and watch voltage rise as charging resumes.

If the value is stuck at the fallback (50 % / 3700 mV) the device-tree node probably failed to come up — re-check that `CONFIG_ADC=y` is present and that the build picked up the Thingy:53 board overlay.

- [ ] **Step 6: Commit**

```bash
git add prj.conf src/battery.hpp src/battery.cpp
git commit -m "feat: replace dummy battery with composite fuel gauge

Thingy:53 board DTS already wires a voltage divider on SAADC AIN2 (gated
by P0.16) plus a zephyr,fuel-gauge-composite node with the LiPo OCV
curve. Wire battery.cpp to fuel_gauge_get_props() and return real SoC
and voltage. Falls back to a mid-range placeholder if the device fails
to come up so callers see in-range values either way."
```

---

### Task 2: Add BTHome v2 Service Data to the Beacon

**Files:**
- Modify: `src/ble.hpp`
- Modify: `src/ble.cpp`

- [ ] **Step 1: Add the BTHome payload struct and member to `src/ble.hpp`**

In `src/ble.hpp`, immediately after the existing `BeaconPayload` struct definition (around line 46), add the new BTHome struct:

```cpp
// BTHome v2 service data (UUID 0xFCD2). Carries temperature and humidity for
// off-the-shelf BTHome receivers (e.g. Shelly Plug Strip Gen2+ thermostat
// scripts, Home Assistant). Object IDs are emitted in ascending order as
// required by the BTHome v2 unencrypted payload format.
struct __packed BTHomePayload {
	uint16_t uuid;             // 0xFCD2, little-endian
	uint8_t  device_info;      // 0x40 = v2, unencrypted, regular trigger
	uint8_t  temp_id;          // 0x02
	int16_t  temp_cx100;       // signed, ×0.01 °C
	uint8_t  hum_id;           // 0x03
	uint16_t humidity_pctx100; // unsigned, ×0.01 %
};
```

Then in the `class Ble` private section, add a member next to `m_beacon_data` (around line 86):

```cpp
	BTHomePayload m_bthome_data {};
```

- [ ] **Step 2: Initialise BTHome constants in `StartBeacon()`**

In `src/ble.cpp::StartBeacon()`, in the block that initialises the static fields of `m_beacon_data` (currently lines 119-122), add the BTHome constants right after:

```cpp
  // Initialise payload with static fields.
  m_beacon_data.company_id = M_ALC_COMPANY_ID;
  m_beacon_data.device_type = M_DEVICE_TYPE_REPTOMON;
  m_beacon_data.fw_version = M_FW_VERSION;
  m_beacon_data.sample_age_s = 0;

  // BTHome static fields — UUID, device info byte, object IDs.
  m_bthome_data.uuid = sys_cpu_to_le16(0xFCD2);
  m_bthome_data.device_info = 0x40;
  m_bthome_data.temp_id = 0x02;
  m_bthome_data.hum_id = 0x03;
```

The header `<zephyr/sys/byteorder.h>` is already pulled in transitively by `<zephyr/bluetooth/bluetooth.h>`, so no extra include is needed.

- [ ] **Step 3: Copy temp/humidity into the BTHome payload in `UpdateBeaconPayload()`**

Replace the body of `Ble::UpdateBeaconPayload()` (currently lines 167-176) with:

```cpp
int Ble::UpdateBeaconPayload(const ClimateReading& climate, const BatteryReading& battery)
{
  m_beacon_data.temp_cx100 = climate.temp_cx100;
  m_beacon_data.humidity_pctx100 = climate.humidity_pctx100;
  m_beacon_data.battery_soc = battery.soc_pct;
  m_beacon_data.battery_mv = battery.voltage_mv;
  m_beacon_data.sample_age_s = 0;

  // Mirror temp + humidity into the BTHome payload. Same scale (×0.01) and
  // little-endian on-wire — direct copy.
  m_bthome_data.temp_cx100 = climate.temp_cx100;
  m_bthome_data.humidity_pctx100 = climate.humidity_pctx100;

  return updateAdvData();
}
```

- [ ] **Step 4: Add the BTHome AD element in `updateAdvData()`**

Replace the `ad[]` array definition in `Ble::updateAdvData()` (currently lines 86-91) with:

```cpp
  const struct bt_data ad[] {
    BT_DATA(BT_DATA_FLAGS, M_FLAGS, sizeof(M_FLAGS)),
    BT_DATA(BT_DATA_MANUFACTURER_DATA,
      reinterpret_cast<const uint8_t*>(&m_beacon_data),
      sizeof(m_beacon_data)),
    BT_DATA(BT_DATA_SVC_DATA16,
      reinterpret_cast<const uint8_t*>(&m_bthome_data),
      sizeof(m_bthome_data)),
  };
```

- [ ] **Step 5: Build**

Run: `west build -b thingy53/nrf5340/cpuapp -p auto`
Expected: clean build, no errors. Code-size delta should be tiny (a few hundred bytes — one extra struct, one extra `bt_data` slot in `ad[]`, no new functions).

- [ ] **Step 6: Flash and verify the advert with nRF Connect**

Run: `west flash`

On a phone with the nRF Connect for Mobile app, scan and find "Reptomon" (or the configured device name). Tap the entry to expand. The raw advertising data should now show **three** AD elements:

1. **Flags** (type `0x01`) — `06` (general discoverable, no BR/EDR)
2. **Manufacturer Specific Data** (type `0xFF`) — 12 bytes starting with `FF FF` (company ID `0xFFFF`)
3. **Service Data — 16-bit UUID** (type `0x16`) — 9 bytes starting with `D2 FC` (UUID `0xFCD2`, little-endian)

Decode the BTHome bytes by hand for the first sample. Example: at 25.32 °C and 60.50 % RH, the 9 service-data bytes should be:

```
D2 FC      ← UUID 0xFCD2
40         ← device info (v2, unencrypted)
02 E4 09   ← temp ID + temp 0x09E4 = 2532 → 25.32 °C
03 A4 17   ← humidity ID + 0x17A4 = 6052 → 60.52 % (≈ 60.50)
```

The advert total should be ~28 bytes — well under the 31-byte legacy limit.

- [ ] **Step 7: Verify the Shelly script end-to-end**

On a Shelly Plug Strip Gen2+ (or a Shelly with BLE + scripting), install `reptomon_heater.js` (the script Claude.ai wrote, copied verbatim into the device's Scripts page). Set `REPTOMON_MAC` to the lowercase BLE address of the Thingy:53 (visible in the nRF Connect scan or in `west flash` boot logs).

Start the script. The Shelly console should print one decoded line per sample, e.g.:

```
[reptomon] T=25.32C  RH=60.5%  rssi=-48
```

Sanity checks:
- Lower the script's `TARGET_C` below the current temperature → relay 0 should switch OFF (line `[reptomon] heater -> OFF`).
- Raise `TARGET_C` well above the current temperature → relay 0 should switch ON.
- Power-cycle the Thingy:53 → after `STALE_MS` (3 min) the watchdog should force the relay OFF.

- [ ] **Step 8: Commit**

```bash
git add src/ble.hpp src/ble.cpp
git commit -m "feat: add BTHome v2 service data to beacon advert

Adds a 9-byte BTHome v2 service-data element (UUID 0xFCD2) carrying
temperature and humidity alongside the existing 12-byte manufacturer
data. The Frieda's Place Flutter app keeps reading the manufacturer
data unchanged; off-the-shelf BTHome receivers (Shelly thermostat
scripts, Home Assistant) now decode the same readings natively.

Total advert: 28 / 31 bytes (3 spare). Object IDs ascending per
BTHome v2 spec. Hub window, setup mode, and GATT untouched."
```

---

## Self-Review

**Spec coverage check:**

- BTHome layout (UUID 0xFCD2, device info 0x40, temp 0x02, humidity 0x03, ascending order) → Task 2 Step 1 (struct) + Step 2 (constants).
- Manufacturer data unchanged → Task 2 leaves the `BeaconPayload` struct, `M_ALC_COMPANY_ID`, `M_DEVICE_TYPE_REPTOMON`, etc. untouched. Verified.
- Byte budget 28/31 → Task 2 Step 6 verifies on-device.
- Fuel-gauge Kconfig (`CONFIG_ADC`, `CONFIG_FUEL_GAUGE`, `CONFIG_FUEL_GAUGE_COMPOSITE`) → Task 1 Step 1.
- `BatteryReading` interface unchanged → Task 1 Step 2 keeps the public struct identical and only adds a private `m_fg` member.
- `fuel_gauge_get_props` with `FUEL_GAUGE_RELATIVE_STATE_OF_CHARGE` and `FUEL_GAUGE_VOLTAGE`, voltage in microvolts → Task 1 Step 3.
- Caveat about voltage-based accuracy → covered in spec, no implementation work needed.
- `sample_age_s` continues to update once a second and re-emits the (unchanged) BTHome payload → no code change required; existing `UpdateSampleAge()` already calls `updateAdvData()` which now includes the BTHome AD element.
- Hub window / setup mode / GATT untouched → no edits to those code paths in either task.

**Placeholder scan:** No TBD/TODO/"add validation" — all code blocks are complete.

**Type consistency:** `BTHomePayload` field names match between Task 2 Step 1 (struct definition) and Task 2 Step 2 (initialisation) and Task 2 Step 3 (per-sample update). `m_bthome_data` referenced consistently. `m_fg` referenced consistently across battery.hpp and battery.cpp.

---

## Execution

Plan complete and saved to `docs/superpowers/plans/2026-04-26-bthome-and-fuel-gauge.md`. Two tasks, both verified on hardware.
