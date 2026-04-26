# BTHome Service Data + Real Fuel Gauge — Design Spec

**Date:** 2026-04-26
**Status:** Approved, ready for implementation plan
**Branch:** `feature/reptomon-implementation`

## Overview

Two related changes to the Reptomon firmware, both confined to the always-on
beacon advertising set (Set 0, sid 0):

1. **Add BTHome v2 service data** alongside the existing manufacturer-specific
   data so a Shelly Plug Strip Gen2+ running an off-the-shelf BTHome decoder can
   read temperature and humidity for thermostat control.
2. **Replace the placeholder battery readings** in `battery.cpp` with real
   voltage-based fuel-gauge data using Zephyr's `zephyr,fuel-gauge-composite`
   driver, which is already wired up in the Thingy:53 board DTS.

The Frieda's Place Flutter app (`../alc_reptomon_app`) keeps working unchanged —
the manufacturer-data layout is preserved, and it now sees real battery values.

## Motivation

- The Frieda's Place ecosystem has grown to include a Shelly Plug Strip used as
  a heater controller. Claude wrote a Shelly script (`reptomon_heater.js`) that
  scans for BTHome adverts and runs a hysteresis thermostat against the
  basking-area temperature. Switching the beacon to broadcast BTHome means the
  script works without Shelly-specific manufacturer-data parsing.
- The placeholder battery in `battery.cpp` returns dummy values. The Thingy:53
  has a battery voltage divider on SAADC AIN2 (gated by P0.16) and Zephyr 3.x
  ships a composite fuel gauge driver that maps voltage to SoC via a
  lithium-ion-polymer OCV curve. We get real battery data with ~10 lines of
  code change, no extra hardware.

## Out of Scope

- Hub window (Set 2), setup mode (Set 1), GATT service, HMAC auth — untouched.
- BTHome encryption (AES-CCM) — not needed for this use case.
- Production (nPM2100) fuel gauging — that's a separate hardware integration
  for the production board.

## Advertising Layout

### Byte budget (legacy 31-byte advert)

| AD element | Bytes | Notes |
|---|---|---|
| Flags | 3 | Existing |
| Manufacturer data | 14 | Existing, **unchanged** (12 byte payload + 2 byte header) |
| BTHome service data | 11 | New (2 byte AD header + 9 byte data: UUID + device info + temp + humidity) |
| **Total** | **28 / 31** | Three bytes spare |

The device name continues to ride in the scan response — no change there.

### Manufacturer-specific data (unchanged)

Same 12-byte `BeaconPayload` struct in `ble.hpp`, same field order:

```
company_id  | device_type | fw_version | temp_cx100 | humidity_pctx100 |
battery_soc | battery_mv  | sample_age_s
```

The only behavioural change is that `battery_soc` and `battery_mv` now contain
real values from the fuel gauge instead of placeholders.

### BTHome v2 service data (new)

Service Data UUID: `0xFCD2` (BTHome v2). Data field is 9 bytes:

| Offset | Field | Value | Notes |
|---|---|---|---|
| 0-1 | UUID | `0xFCD2` (LE) | BTHome v2 |
| 2 | Device info | `0x40` | v2, unencrypted, regular interval |
| 3 | Object ID | `0x02` | Temperature |
| 4-5 | Temperature | `i16` ×0.01 °C, little-endian | Same scale as `temp_cx100` — direct copy |
| 6 | Object ID | `0x03` | Humidity |
| 7-8 | Humidity | `u16` ×0.01 %, little-endian | Same scale as `humidity_pctx100` — direct copy |

Object IDs are emitted in **ascending order**, as required by the BTHome v2
spec for unencrypted unencoded payloads, and matching the parser in
`reptomon_heater.js`.

Packet ID and battery percentage are intentionally **not** included in the
BTHome payload. The Shelly thermostat doesn't need either, the script handles
`packetId === null` gracefully, and the relay update is edge-only so duplicate
reads can't cause churn. Keeping the payload minimal leaves headroom in the
31-byte legacy advert budget for future fields if needed.

## Fuel Gauge Integration

### Hardware (already in Thingy:53 board DTS)

```dts
vbatt: vbatt {
    compatible = "voltage-divider";
    io-channels = <&adc 2>;        // SAADC AIN2
    output-ohms = <180000>;
    full-ohms = <1680000>;          // 1.5 MΩ + 180 kΩ
    power-gpios = <&gpio0 16 0>;    // P0.16 gates the divider
};

fuel_gauge: fuel_gauge {
    compatible = "zephyr,fuel-gauge-composite";
    battery-voltage = <&vbatt>;
    device-chemistry = "lithium-ion-polymer";
    ocv-capacity-table-0 = <BATTERY_OCV_CURVE_LITHIUM_ION_POLYMER_DEFAULT>;
    charge-full-design-microamp-hours = <1350000>;
};
```

### Kconfig additions (`prj.conf`)

```
CONFIG_ADC=y
CONFIG_FUEL_GAUGE=y
CONFIG_FUEL_GAUGE_COMPOSITE=y
```

### `battery.cpp` rewrite

The public interface stays identical:

```cpp
struct BatteryReading {
    uint8_t  soc_pct;
    uint16_t voltage_mv;
};

class Battery {
public:
    int Init();
    BatteryReading Read();
};
```

`Init()` resolves the fuel-gauge device handle via
`DEVICE_DT_GET(DT_NODELABEL(fuel_gauge))` and verifies it's ready.
`Read()` calls `fuel_gauge_get_props()` with
`FUEL_GAUGE_RELATIVE_STATE_OF_CHARGE` (returns 0–100 %) and
`FUEL_GAUGE_VOLTAGE` (returns microvolts; divide by 1000 for mV).

### Caveats

Voltage-based SoC is coarse — typically ±10–15 % accuracy. Voltage sags under
load and recovers when idle. For Reptomon's duty cycle (1 Hz advertising, 2 min
sample period, very low average current) the readings will be stable enough.
Production (nPM2100) will give proper coulomb-counted fuel gauging.

## Implementation Outline

### Files changed

| File | Change |
|---|---|
| `prj.conf` | Add `CONFIG_ADC=y`, `CONFIG_FUEL_GAUGE=y`, `CONFIG_FUEL_GAUGE_COMPOSITE=y` |
| `src/battery.hpp` | Add fuel-gauge device pointer, no public API change |
| `src/battery.cpp` | Replace dummy values with `fuel_gauge_get_props()` |
| `src/ble.hpp` | Add `__packed BTHomePayload` struct (9 bytes including 2-byte UUID prefix and constant tags), add `m_bthome_data` member |
| `src/ble.cpp` | Initialise BTHome constants in `StartBeacon()`, copy temp/humidity in `UpdateBeaconPayload()`, add third `bt_data` element in `updateAdvData()` |

### `BTHomePayload` shape

```cpp
struct __packed BTHomePayload {
    uint16_t uuid;          // 0xFCD2, little-endian
    uint8_t  device_info;   // 0x40
    uint8_t  temp_id;       // 0x02
    int16_t  temp_cx100;
    uint8_t  hum_id;        // 0x03
    uint16_t humidity_pctx100;
};  // 9 bytes total (2 + 1 + 1 + 2 + 1 + 2)
```

The full struct is passed to `BT_DATA(BT_DATA_SVC_DATA16, &m_bthome_data, sizeof(m_bthome_data))`.

### Behavioural notes

- `m_beacon_data.sample_age_s` continues to update every second via
  `UpdateSampleAge()` so the Flutter app can show "data is N seconds old".
  That call now also re-emits the (unchanged) BTHome payload — harmless; the
  Shelly script's edge-only relay write prevents any churn.

## Testing

1. **nRF Connect on phone** — confirm the advert shows both 0xFF (manufacturer)
   and 0x16 (service data, UUID 0xFCD2) AD elements. Decode the BTHome bytes
   manually for the first few packets.
2. **Frieda's Place app** — confirm it still parses the manufacturer data and
   now displays a non-static battery percentage that responds to charge/discharge.
3. **Shelly script** — install `reptomon_heater.js` on a test device, set
   `REPTOMON_MAC` to the Thingy:53 BLE address, watch the script log for
   `T=...C  RH=...%  rssi=...` lines once per sample. Vary the target
   temperature and confirm the relay toggles correctly with hysteresis.
4. **Battery sanity** — leave the Thingy:53 unplugged for a while, confirm SoC
   decreases over time; plug in USB, confirm voltage rises and SoC recovers.
   Compare reported voltage to a multimeter reading at the JST connector.
