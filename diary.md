# Reptomon Development Diary

## 2026-04-07 — Project Kickoff and PoC Implementation

### What we set out to do

Build a proof-of-concept BLE sensor beacon for monitoring reptile enclosures. The device reads temperature and humidity from a BME688 sensor and broadcasts the readings via BLE advertising so that any phone in proximity can see them without connecting. Optionally, the device can connect to an ALC Hub every 15 minutes to forward buffered readings to a server for historical storage.

This is a spin-off from the ALC Room Master project, stripped down to just temperature and humidity (no sound, no light), with a new dual-mode BLE architecture designed for long battery life on a coin cell.

### Design decisions

We brainstormed the architecture and landed on **dual BLE advertising sets**:

- **Set 1** — a non-connectable beacon that continuously broadcasts sensor data in the manufacturer-specific advertising payload. Any phone passively scanning sees the readings without connecting or pairing.
- **Set 2** — a periodic connectable window (30 seconds every 15 minutes) for hub connections. The hub authenticates via HMAC-SHA256 challenge/response and pulls buffered readings.

A physical **button** triggers setup mode, where the device advertises as connectable ("Reptomon-Setup") and accepts configuration writes from a phone app — device name and hub mode on/off. Config is persisted to flash via Zephyr's NVS settings subsystem.

The device samples the BME688 every 2 minutes and reads battery every 6 hours. For development on the Thingy:53, battery is a dummy module returning hardcoded CR2032 mid-life values. Production will use the nPM2100 fuel gauge on an nRF54L05 board.

### What we built

Six modules implemented across 11 incremental tasks:

| Module | What it does |
|--------|-------------|
| Climate | BME688 temperature and humidity via Zephyr sensor API |
| Battery | Dummy 85% / 2950 mV (placeholder for nPM2100) |
| BLE | Beacon advertising, setup mode, GATT service, HMAC auth, hub window |
| Config | Device name, hub mode, HMAC key — persisted to NVS flash |
| App | 1-second tick loop managing all timing and mode transitions |
| Main | Boot, button GPIO, init, first-boot setup mode detection |

### Issues encountered and resolved

1. **Empty network core** — The Thingy:53 defaults to `empty_net_core` in sysbuild, which has no BLE controller. BLE init failed with `-EAGAIN`. Fixed by adding `sysbuild.conf` with `SB_CONFIG_NETCORE_IPC_RADIO=y`.

2. **Extended advertising invisible to phones** — Using `BT_LE_ADV_OPT_EXT_ADV` made the advertising use extended PDUs on the secondary PHY, which iPhones don't scan by default. Fixed by removing the flag — the extended advertising API works fine with legacy PDU format.

3. **Extended advertising controller support** — The ipc_radio net core image didn't have extended advertising enabled. The controller reported "does not support LE_READ_MAX_ADV_DATA_LEN". Fixed by adding `sysbuild/ipc_radio/prj.conf` with `CONFIG_BT_CTLR_ADV_EXT=y`.

4. **Bool logging garbage** — Zephyr's `cbprintf` reads 4 bytes for `%d` but `bool` is 1 byte on ARM, producing garbage log values. Fixed by casting to `int` in all LOG macros.

5. **BT_DATA_BYTES compound literal** — The C99 compound literal in `BT_DATA_BYTES` triggers GCC warnings in C++. Replaced with a static `uint8_t` array.

6. **GATT service C linkage** — `BT_GATT_SERVICE_DEFINE` and `BT_CONN_CB_DEFINE` create linker section entries requiring C linkage. Moved them to an `extern "C"` block outside the `namespace alc` scope, with C wrapper functions delegating to static class methods.

### Hardware verification

Flashed to Thingy:53 and verified with nRF Connect on iPhone:

- Device boots, detects first boot, enters setup mode
- "Reptomon-Setup" appears in nRF Connect scanner
- Connected and wrote config (name "Reptomon", hub_mode off)
- Device rebooted into beacon mode
- Beacon visible with manufacturer-specific data decoding correctly:
  - Temperature: ~28°C (matches RTT log)
  - Humidity: ~37% (matches RTT log)
  - Battery: 85% / 2950 mV (dummy values)
  - Sample age: incrementing each second, resets on new reading

### What's next

- Test button press to re-enter setup mode
- Test hub mode (requires hub firmware on nRF7002 DK)
- Power profiling on production hardware (nRF54L05 + nPM2100)
- Production PCB design

## 2026-04-08 — Frieda's Place App and Hardware Debugging

### What we built

**Frieda's Place** — a Flutter iOS app that passively scans for Reptomon BLE beacons and displays decoded sensor data on a jungle-themed dashboard. Two screens: a splash screen with the turtle-leaf logo and "Frieda's Place" branding, and a dashboard showing temperature, humidity, battery, and signal strength in large readable gauges.

The app was designed with a visual companion tool showing mockup options in the browser. We settled on a stacked hero layout with temperature and humidity as equal-weight cards (whole numbers, rounded down) and a compact status bar for battery and signal.

### Firmware fixes from code review

Before starting the app, we addressed findings from a full code review of the firmware:

- **sample_age_s** was never being incremented — now ticks up each second in the advertising payload
- **Hub window** used a blocking 30-second sleep — replaced with non-blocking 1-second tick loop
- **Beacon scan response** used hardcoded "Reptomon" — now uses the user-configured device name
- **Buffer timestamps** were incorrect after ring-buffer shift — fixed with absolute counter
- **enterSetupMode** didn't stop the hub window — now stops both hub and beacon before entering setup

### Hardware issues encountered

1. **Empty network core** — The Thingy:53 defaults to `empty_net_core` in sysbuild. Added `sysbuild.conf` with `SB_CONFIG_NETCORE_IPC_RADIO=y` to include the BLE controller.

2. **Extended advertising invisible to phones** — `BT_LE_ADV_OPT_EXT_ADV` flag caused extended PDUs that iPhones don't scan by default. Removed the flag — the extended advertising API works with legacy PDU format.

3. **Extended advertising not enabled on controller** — Added `sysbuild/ipc_radio/prj.conf` with `CONFIG_BT_CTLR_ADV_EXT=y` for the net core.

4. **Bool logging garbage** — Zephyr's `%d` reads 4 bytes but `bool` is 1 byte on ARM. Fixed with `static_cast<int>()`.

### App issues encountered

1. **iOS MSD filter** — `MsdFilter(0xFFFF)` in `flutter_blue_plus` prevented iOS from receiving scan results. Removed the filter; the parser validates company ID instead.

2. **Bluetooth not ready** — `startScan` called before iOS Bluetooth manager initialised (`CBManagerStateUnknown`). Fixed by awaiting `BluetoothAdapterState.on` before scanning.

3. **Debug mode restriction** — Flutter debug builds won't launch standalone on iOS. Used `flutter run --release` for standalone testing, `--profile` for debugging.

### End result

Thingy:53 broadcasting live BME688 readings (22°C, 48% RH) → Frieda's Place on iPhone displaying decoded data in real time. Full end-to-end working.

### What's next

- Remove debug logging from scanner before release
- Test button press to re-enter setup mode
- Test hub mode with nRF7002 DK
- Production hardware (nRF54L05 + nPM2100)
- Production PCB design
- App Store submission (when ready)

## 2026-04-26 — BTHome, Real Fuel Gauge, Shelly Thermostat

### What we set out to do

Frieda has wired a Shelly Power Strip Gen4 into Frieda's vivarium to control the heat lamp. Claude.ai wrote a Shelly script (`reptomon_heater.js`) that scans for Reptomon BLE adverts, decodes temperature, and toggles the heater socket against a hysteresis target. To make the script work without a Shelly-specific decoder, we needed Reptomon to broadcast in **BTHome v2** format — the de facto standard for unsolicited BLE sensor adverts (Home Assistant, Shelly, ESPHome). And while we were in the battery module replacing the placeholder, we discovered the Thingy:53 board DTS already wires a voltage divider on SAADC AIN2 with a `zephyr,fuel-gauge-composite` node — so we got real battery readings essentially for free.

### What we built

Two firmware features on `feature/reptomon-implementation`:

1. **Real fuel gauge.** Replaced the dummy 85 % / 2950 mV in `battery.cpp` with `fuel_gauge_get_props()` against Zephyr's composite driver. Public `BatteryReading` interface unchanged. Added `CONFIG_ADC=y`, `CONFIG_FUEL_GAUGE=y`, `CONFIG_FUEL_GAUGE_COMPOSITE=y` to `prj.conf`; the board DTS already had everything else.

2. **BTHome v2 service data.** Added a 9-byte service-data AD element (UUID `0xFCD2`) alongside the unchanged 12-byte manufacturer-specific payload. Carries temperature (object ID 0x02) and humidity (object ID 0x03) in the ascending-order layout BTHome v2 requires for unencrypted adverts. Total advert: 28 / 31 bytes (3 spare). Frieda's Place keeps reading the manufacturer data — byte-for-byte identical to before.

The Shelly script `scripts/shelly/reptomon_heater.js` was also committed to the repo so the Reptomon firmware and the script that consumes it are version-controlled together.

### Snags encountered (in order of discovery)

1. **iPhone hides the real BLE address.** Apple anonymises BLE peer addresses at the CoreBluetooth layer, so nRF Connect on iPhone shows a private UUID instead of the actual MAC. The Shelly is a separate central and sees the real address — which the iPhone view doesn't expose. **Fix:** added a `LOG_INF("BLE address: %s", addr_str)` line to `Ble::Init()` so the address shows up in RTT at boot.

2. **Shelly Gen4 BLE Observer disabled by default.** `BLE.Scanner.Start()` returned `null` with no obvious reason in the script log. The actual cause was buried two lines above: `shelly_ejs_ble_scann:97 Duration must span at least 3 intervals` — a hint that the Observer role wasn't even live. **Fix:** enable in Web UI → Bluetooth, or self-enable via `Shelly.call("BLE.SetConfig", {config: {observer: {enable: true}}})` at the top of the script.

3. **`BLE.SetConfig` not in the script namespace.** Direct calls like `BLE.SetConfig({...})` throw `Function "SetConfig" not found!`. The component exists at the device-RPC level but isn't exposed as a script-API method. **Fix:** route through `Shelly.call("BLE.SetConfig", ...)` — the universal RPC dispatch.

4. **`duration_ms: 0` no longer means "continuous" on Gen4 1.7.x.** The old "0 = infinite scan" sentinel was deprecated. Duration now has to be at least 3 × `interval_ms`. **Fix:** use the named constant `BLE.Scanner.INFINITE_SCAN` (= -1 internally).

5. **`JSON.stringify` chokes on binary `service_data`.** When debugging, dumping `result.service_data` through `JSON.stringify` throws `Invalid UTF-8 string` because BTHome bytes (e.g. the device-info `0x40`) aren't valid UTF-8 sequences. **Fix:** hex-encode the bytes via a small helper before stringifying.

6. **The heater was on socket 3, not socket 0.** The script was setting `switch:0` correctly but nothing visible changed because the heat lamp was plugged into outlet 3. The green socket LEDs on the Power Strip are bound to relay state by default, which is how we identified the right outlet — the dark one was `switch:0`, and the heater was on the lit one (`switch:3`). **Fix:** changed `HEATER_RELAY: 0` to `HEATER_RELAY: 3`.

7. **RSSI at the edge of usable range.** First adverts came through at -92 dBm, just within reliable BLE range. After moving the Shelly slightly closer it stabilised at -75 to -87 dBm. Didn't cause missed adverts in practice during the test session, but if `stale data > 180s` events ever appear, that's the signal to move the Shelly or add a USB-powered Plus 1 nearer the enclosure as a BLE bridge.

### End result

Full sensor-to-actuator loop closed end-to-end:

```
BME688 → Reptomon firmware → BTHome 0xFCD2 advert → Shelly scanner →
  decoder → hysteresis (target 20 °C ±0.75) → switch:3 → heat lamp
```

Live telemetry from the script's console at the moment of verification:

```
[reptomon] T=28.71C  RH=36.2%  rssi=-87
[reptomon] heater -> OFF  (above 20.75)
```

Frieda's Place app simultaneously shows live battery percentage that responds to charge/discharge — the real fuel gauge is wired through.

### What's next

- Verify behaviour through a full diurnal cycle (overnight cooling should bring the heater on)
- Merge `feature/reptomon-implementation` into `main`
- Test button press to re-enter setup mode (still pending from day 1)
- Test hub mode with nRF7002 DK
- Production hardware (nRF54L05 + nPM2100 — the latter giving proper coulomb-counted fuel gauging instead of the Thingy:53's voltage-curve approximation)
- Production PCB design
- App Store submission (when ready)

## 2026-11-28 — Frieda Is Toby: App Renamed, New Icon

### What happened

Frieda turned out to be male, so the tortoise is now Toby and the app is now **Toby's Place**. While we were at it, the app got a proper icon. Until now it still had the default Flutter logo, and the green tortoise was only on the splash screen.

All the work is in `alc_reptomon_app`. The firmware is unchanged: the beacon advertises whatever name was written in setup mode, so nothing on the device mentions Frieda.

### What changed

- **Visible name.** "Toby's Place" now appears on the iOS home screen (`CFBundleDisplayName`), in both iOS Bluetooth permission prompts, on the Android launcher label, in the `MaterialApp` title and on the splash screen ("Toby's" over "PLACE"). The root widget is now `TobysPlaceApp`.
- **Identifiers deliberately kept.** The bundle ID stays `ie.alcsystems.friedasPlace`, and the Dart package and Android application ID stay `friedas_place`. Renaming them would make iOS treat it as a new app instead of updating the installed one, and nobody ever sees them.
- **App icon.** It's generated from the tortoise logo screenshot, which is 274 × 224 with a faint grey border. The process:
  1. Cut out just the tortoise.
  2. Build a coverage mask from its distance to white.
  3. Enlarge the mask to fill about 74 % of a 1024 px canvas, then smooth and sharpen its edges.
  4. Redraw it in the logo's own green (#67A84A) on pure white.

  All 20 iOS and Android sizes were generated from that master, and the source and master are kept in `assets/icon/`.

### Snags encountered

1. **Wrong picture first.** The Happy Place artwork from Lyd's Space was briefly applied as the icon before the tortoise screenshot arrived. **Fix:** regenerated from the tortoise and amended the unpushed commit, so the history only shows the final icon.

2. **Unrelated files swept into the rename commit.** `analysis_options.yaml` (analyzer excludes) and `pubspec.lock` already had uncommitted changes, and `git add -A` picked them up. **Fix:** soft reset and re-commit without them, then commit them separately later as their own change.

3. **Flutter rewrote the iOS project during the release build.** Plugins were moved from CocoaPods to Swift Package Manager (`FlutterGeneratedPluginSwiftPackage`), the Embed Pods Frameworks phase was removed, the scheme gained a "Prepare Flutter Framework" pre-action, and the minimum iOS version went from 13.0 to 15.0. **Fix:** committed on its own, since the installed build depends on it. iOS 15 only excludes devices older than an iPhone 6s.

4. **Debug builds fail from the home screen.** This is the same lesson as Lyd's Space: iOS 14+ won't run a Flutter debug build without a debugger. **Fix:** install with `flutter run --release`.

### End result

Toby's Place is installed on Andy's iPhone 12 as a release build and launches cleanly with the tortoise icon. The repo is pushed to `alc-systems-ie/ALC_Reptomon_App`:

```
99e246e Rename app to Toby's Place and use tortoise app icon
6b0333f Exclude platform folders from analysis and refresh pubspec.lock
b39045a Migrate iOS plugins to Swift Package Manager, target iOS 15
```

### What's next

- Earlier diary entries and the April design specs and plans in `docs/superpowers/` still say Frieda. They're left as historical record.
- If the app ever goes to the App Store, decide then whether to change the bundle ID to match the new name. It's free before the first submission and impossible afterwards.
- Get a higher-resolution tortoise to replace the upscaled icon.
