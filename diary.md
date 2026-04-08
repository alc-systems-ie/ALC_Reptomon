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
- Flutter phone app for passive scanning and setup provisioning
- Production PCB design
