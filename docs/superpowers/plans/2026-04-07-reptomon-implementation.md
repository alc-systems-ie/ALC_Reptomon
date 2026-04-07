# Reptomon Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a BLE sensor beacon that broadcasts BME688 temperature/humidity readings via non-connectable advertising, with optional authenticated hub connections for server-side data collection.

**Architecture:** Five modules (main, app, climate, battery, ble) with dual BLE advertising sets — Set 1 for continuous non-connectable beacon, Set 2 for periodic connectable hub windows. Config persists to flash via Zephyr settings/NVS. Button triggers setup mode for phone provisioning.

**Tech Stack:** Nordic NCS v3.2.4, Zephyr RTOS, C++20, nRF5340 (Thingy:53), BLE extended advertising, PSA Crypto (HMAC-SHA256), Zephyr sensor API (BME688), Zephyr settings subsystem (NVS).

**Testing approach:** This is bare-metal embedded firmware with no host-side unit test framework. Each task is verified by building (`west build`), flashing (`west flash`), and checking behaviour via RTT logs and the nRF Connect mobile app. Each task produces a buildable, flashable firmware.

**Spec:** `docs/superpowers/specs/2026-04-07-reptomon-design.md`

---

## File Structure

| File | Responsibility | Created In |
|------|---------------|------------|
| `CMakeLists.txt` | Build config — sources list | Task 1 |
| `prj.conf` | Kconfig — BLE, sensors, crypto, settings | Task 1 |
| `boards/thingy53_nrf5340_cpuapp.overlay` | Button alias (BME688 already in base DTS) | Task 1 |
| `src/main.cpp` | Boot, init modules, button GPIO, enter mode | Task 1, updated Task 7 |
| `src/climate.hpp` / `src/climate.cpp` | BME688 forced reads via Zephyr sensor API | Task 2 |
| `src/battery.hpp` / `src/battery.cpp` | Dummy SoC + voltage (nPM2100 later) | Task 3 |
| `src/ble.hpp` / `src/ble.cpp` | All BLE — beacon adv, setup mode, GATT, hub window | Task 4, extended Tasks 7-10 |
| `src/app.hpp` / `src/app.cpp` | Orchestration — timers, mode management, state machine | Task 8 |

---

### Task 1: Project Scaffolding

**Files:**
- Modify: `CMakeLists.txt`
- Modify: `prj.conf`
- Create: `boards/thingy53_nrf5340_cpuapp.overlay`
- Modify: `src/main.cpp`

- [ ] **Step 1: Update CMakeLists.txt**

```cmake
cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(alc_reptomon)

target_sources(app PRIVATE
  src/main.cpp
)
```

Sources will be added incrementally as modules are created in later tasks.

- [ ] **Step 2: Rewrite prj.conf**

```ini
# C++
CONFIG_CPP=y
CONFIG_STD_CPP20=y

# Application
CONFIG_MAIN_STACK_SIZE=4096
CONFIG_SYSTEM_WORKQUEUE_STACK_SIZE=4096
CONFIG_HEAP_MEM_POOL_SIZE=8192

# Bluetooth
CONFIG_BT=y
CONFIG_BT_PERIPHERAL=y
CONFIG_BT_DEVICE_NAME="Reptomon"
CONFIG_BT_DEVICE_APPEARANCE=0
CONFIG_BT_MAX_CONN=1
CONFIG_BT_MAX_PAIRED=1

# Extended advertising (dual advertising sets).
CONFIG_BT_EXT_ADV=y
CONFIG_BT_CTLR_ADV_SET=3

# ATT MTU — Auth Response is 53 bytes, needs MTU > 56 (3-byte ATT header).
CONFIG_BT_L2CAP_TX_MTU=64
CONFIG_BT_BUF_ACL_TX_SIZE=68
CONFIG_BT_BUF_ACL_RX_SIZE=68
CONFIG_BT_GATT_AUTO_UPDATE_MTU=y

# BLE Filter Accept List (FAL) — restrict connections to authenticated hubs.
CONFIG_BT_FILTER_ACCEPT_LIST=y
CONFIG_BT_CTLR_FAL_SIZE=4

# PSA Crypto for HMAC-SHA256 (Nordic security backend).
CONFIG_NRF_SECURITY=y
CONFIG_PSA_WANT_ALG_HMAC=y
CONFIG_PSA_WANT_ALG_SHA_256=y
CONFIG_PSA_CRYPTO_DRIVER_OBERON=y

# GPIO and I2C (BME688 on i2c1)
CONFIG_GPIO=y
CONFIG_I2C=y

# Sensor API (BME688 via Zephyr driver)
CONFIG_SENSOR=y

# Config persistence (NVS on internal flash)
CONFIG_SETTINGS=y
CONFIG_NVS=y
CONFIG_FLASH=y
CONFIG_FLASH_MAP=y

# Logging (RTT for development, disable for field)
CONFIG_LOG=y
CONFIG_USE_SEGGER_RTT=y
CONFIG_LOG_BACKEND_RTT=y
CONFIG_LOG_BACKEND_UART=n

# MCUboot (J-Link flashing for development — no BLE DFU).
CONFIG_BOOTLOADER_MCUBOOT=y
```

Note: `CONFIG_BT_CTLR_ADV_SET=3` — one for beacon (Set 1), one for hub window (Set 2), one spare for setup mode. The controller needs at least N+1 sets where N is the number of concurrent sets you want.

- [ ] **Step 3: Create board overlay**

Create `boards/thingy53_nrf5340_cpuapp.overlay`:

```dts
/ {
	aliases {
		setup-button = &button0;
	};
};
```

The BME688 (`bme688@76` on `&i2c1`) is already defined in the Thingy:53 base DTS (`thingy53_nrf5340_common.dtsi`). The button `button0` is at `&gpio1 14` with `GPIO_PULL_UP | GPIO_ACTIVE_LOW`. We add an alias for semantic clarity.

- [ ] **Step 4: Write minimal main.cpp**

```cpp
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

int main()
{
	LOG_INF("Reptomon v0.1.0 boot.");
	return 0;
}
```

- [ ] **Step 5: Build**

Run: `west build -b thingy53/nrf5340/cpuapp -p auto`
Expected: Build succeeds with no errors.

- [ ] **Step 6: Flash and verify**

Run: `west flash`
Expected: RTT log shows `Reptomon v0.1.0 boot.`

- [ ] **Step 7: Commit**

```bash
git add CMakeLists.txt prj.conf boards/ src/main.cpp
git commit -m "feat: project scaffolding — build config, overlay, minimal boot"
```

---

### Task 2: Climate Module

**Files:**
- Create: `src/climate.hpp`
- Create: `src/climate.cpp`
- Modify: `CMakeLists.txt` (add source)
- Modify: `src/main.cpp` (call Climate::Init and Climate::Read)

- [ ] **Step 1: Write climate.hpp**

```cpp
#pragma once

#include <cstdint>

namespace alc {

struct ClimateReading {
	int16_t temp_cx100;
	uint16_t humidity_pctx100;
};

class Climate
{
public:
	int Init();
	ClimateReading Read();

private:
	const struct device* m_dev { nullptr };
};

} // namespace alc
```

- [ ] **Step 2: Write climate.cpp**

```cpp
#include <zephyr/drivers/sensor.h>
#include <zephyr/logging/log.h>

#include "climate.hpp"

LOG_MODULE_REGISTER(climate, LOG_LEVEL_INF);

namespace alc {

namespace {
constexpr int16_t M_ERROR_VALUE { -9999 };
} // namespace

int Climate::Init()
{
	m_dev = DEVICE_DT_GET(DT_NODELABEL(bme688));
	if (!device_is_ready(m_dev)) {
		LOG_ERR("BME688 not ready!");
		return -ENODEV;
	}

	LOG_INF("BME688 initialised.");
	return 0;
}

ClimateReading Climate::Read()
{
	ClimateReading reading { M_ERROR_VALUE, 0 };

	int result { sensor_sample_fetch(m_dev) };
	if (result < 0) {
		LOG_ERR("BME688 fetch failed: %d!", result);
		return reading;
	}

	struct sensor_value temp;
	struct sensor_value humidity;

	result = sensor_channel_get(m_dev, SENSOR_CHAN_AMBIENT_TEMP, &temp);
	if (result < 0) {
		LOG_ERR("BME688 temp read failed: %d!", result);
		return reading;
	}

	result = sensor_channel_get(m_dev, SENSOR_CHAN_HUMIDITY, &humidity);
	if (result < 0) {
		LOG_ERR("BME688 humidity read failed: %d!", result);
		return reading;
	}

	// sensor_value: val1 = integer part, val2 = fractional in millionths.
	// Convert to cx100: 25.37°C → 2537.
	reading.temp_cx100 = static_cast<int16_t>(temp.val1 * 100 + temp.val2 / 10000);
	reading.humidity_pctx100 = static_cast<uint16_t>(humidity.val1 * 100 + humidity.val2 / 10000);

	LOG_INF("Climate: %d.%02d C, %u.%02u %%RH",
		reading.temp_cx100 / 100, abs(reading.temp_cx100 % 100),
		reading.humidity_pctx100 / 100, reading.humidity_pctx100 % 100);

	return reading;
}

} // namespace alc
```

- [ ] **Step 3: Add source to CMakeLists.txt**

Add `src/climate.cpp` to `target_sources`:

```cmake
target_sources(app PRIVATE
  src/main.cpp
  src/climate.cpp
)
```

- [ ] **Step 4: Update main.cpp to test climate**

```cpp
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "climate.hpp"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

int main()
{
	LOG_INF("Reptomon v0.1.0 boot.");

	alc::Climate climate;
	int result { climate.Init() };
	if (result < 0) {
		LOG_ERR("Climate init failed: %d!", result);
		return result;
	}

	while (true) {
		alc::ClimateReading reading { climate.Read() };
		k_sleep(K_SECONDS(5));
	}

	return 0;
}
```

- [ ] **Step 5: Build**

Run: `west build -b thingy53/nrf5340/cpuapp -p auto`
Expected: Build succeeds.

- [ ] **Step 6: Flash and verify**

Run: `west flash`
Expected: RTT log shows `BME688 initialised.` followed by periodic `Climate: XX.XX C, XX.XX %RH` lines every 5 seconds.

- [ ] **Step 7: Commit**

```bash
git add src/climate.hpp src/climate.cpp CMakeLists.txt src/main.cpp
git commit -m "feat: climate module — BME688 temp/humidity via Zephyr sensor API"
```

---

### Task 3: Battery Module

**Files:**
- Create: `src/battery.hpp`
- Create: `src/battery.cpp`
- Modify: `CMakeLists.txt` (add source)
- Modify: `src/main.cpp` (call Battery::Init and Battery::Read)

- [ ] **Step 1: Write battery.hpp**

```cpp
#pragma once

#include <cstdint>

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
};

} // namespace alc
```

- [ ] **Step 2: Write battery.cpp**

```cpp
#include <zephyr/logging/log.h>

#include "battery.hpp"

LOG_MODULE_REGISTER(battery, LOG_LEVEL_INF);

namespace alc {

namespace {
// Dummy mid-life CR2032 values for Thingy:53 development.
// Replace with nPM2100 fuel gauge reads on production board.
constexpr uint8_t M_DUMMY_SOC_PCT { 85 };
constexpr uint16_t M_DUMMY_VOLTAGE_MV { 2950 };
} // namespace

int Battery::Init()
{
	LOG_INF("Battery module initialised (dummy).");
	return 0;
}

BatteryReading Battery::Read()
{
	BatteryReading reading {
		.soc_pct = M_DUMMY_SOC_PCT,
		.voltage_mv = M_DUMMY_VOLTAGE_MV,
	};

	LOG_INF("Battery: %u%%, %u mV (dummy)", reading.soc_pct, reading.voltage_mv);
	return reading;
}

} // namespace alc
```

- [ ] **Step 3: Add source to CMakeLists.txt**

```cmake
target_sources(app PRIVATE
  src/main.cpp
  src/climate.cpp
  src/battery.cpp
)
```

- [ ] **Step 4: Update main.cpp to test battery**

```cpp
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "climate.hpp"
#include "battery.hpp"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

int main()
{
	LOG_INF("Reptomon v0.1.0 boot.");

	alc::Climate climate;
	int result { climate.Init() };
	if (result < 0) {
		LOG_ERR("Climate init failed: %d!", result);
		return result;
	}

	alc::Battery battery;
	result = battery.Init();
	if (result < 0) {
		LOG_ERR("Battery init failed: %d!", result);
		return result;
	}

	while (true) {
		alc::ClimateReading cr { climate.Read() };
		alc::BatteryReading br { battery.Read() };
		k_sleep(K_SECONDS(5));
	}

	return 0;
}
```

- [ ] **Step 5: Build**

Run: `west build -b thingy53/nrf5340/cpuapp -p auto`
Expected: Build succeeds.

- [ ] **Step 6: Flash and verify**

Run: `west flash`
Expected: RTT log shows `Battery module initialised (dummy).` and periodic `Battery: 85%, 2950 mV (dummy)` lines alongside climate readings.

- [ ] **Step 7: Commit**

```bash
git add src/battery.hpp src/battery.cpp CMakeLists.txt src/main.cpp
git commit -m "feat: battery module — dummy SoC and voltage for Thingy:53 dev"
```

---

### Task 4: BLE Beacon (Non-Connectable Advertising)

**Files:**
- Create: `src/ble.hpp`
- Create: `src/ble.cpp`
- Modify: `CMakeLists.txt` (add source)
- Modify: `src/main.cpp` (init BLE, start beacon with hardcoded data)

- [ ] **Step 1: Write ble.hpp**

```cpp
#pragma once

#include <cstdint>

#include <zephyr/bluetooth/bluetooth.h>

#include "climate.hpp"
#include "battery.hpp"

namespace alc {

// Advertising payload — manufacturer-specific data.
struct __packed BeaconPayload {
	uint16_t company_id;
	uint8_t device_type;
	uint8_t fw_version;
	int16_t temp_cx100;
	uint16_t humidity_pctx100;
	uint8_t battery_soc;
	uint16_t battery_mv;
	uint8_t sample_age_s;
};

class Ble
{
public:
	int Init();
	int StartBeacon();
	int StopBeacon();
	int UpdateBeaconPayload(const ClimateReading& climate, const BatteryReading& battery);

private:
	struct bt_le_ext_adv* m_beacon_adv { nullptr };
	BeaconPayload m_beacon_data {};

	int createBeaconAdv();
	int updateAdvData();
};

} // namespace alc
```

- [ ] **Step 2: Write ble.cpp**

```cpp
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gap.h>
#include <zephyr/logging/log.h>

#include "ble.hpp"

LOG_MODULE_REGISTER(ble, LOG_LEVEL_INF);

namespace alc {

namespace {
// ALC company ID — use 0xFFFF (test ID) until SIG registration.
constexpr uint16_t M_ALC_COMPANY_ID { 0xFFFF };

// Device type identifier for Reptomon.
constexpr uint8_t M_DEVICE_TYPE_REPTOMON { 0x02 };

// Firmware version: major in high nibble, minor in low nibble.
constexpr uint8_t M_FW_VERSION { 0x01 }; // v0.1

// Beacon advertising interval: 1 second (1600 × 0.625ms).
constexpr uint32_t M_BEACON_ADV_INTERVAL { 1600 };

// Scan response: device name.
const struct bt_data s_scan_response[] {
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};
} // namespace

int Ble::Init()
{
	int result { bt_enable(nullptr) };
	if (result < 0) {
		LOG_ERR("BLE enable failed: %d!", result);
		return result;
	}

	LOG_INF("BLE initialised.");
	return 0;
}

int Ble::createBeaconAdv()
{
	struct bt_le_adv_param param {
		.id = BT_ID_DEFAULT,
		.sid = 0,
		.secondary_max_skip = 0,
		.options = BT_LE_ADV_OPT_EXT_ADV | BT_LE_ADV_OPT_USE_IDENTITY,
		.interval_min = M_BEACON_ADV_INTERVAL,
		.interval_max = M_BEACON_ADV_INTERVAL,
		.peer = nullptr,
	};

	int result { bt_le_ext_adv_create(&param, nullptr, &m_beacon_adv) };
	if (result < 0) {
		LOG_ERR("Beacon adv create failed: %d!", result);
		return result;
	}

	return 0;
}

int Ble::updateAdvData()
{
	const struct bt_data ad[] {
		BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR),
		BT_DATA(BT_DATA_MANUFACTURER_DATA,
			reinterpret_cast<const uint8_t*>(&m_beacon_data),
			sizeof(m_beacon_data)),
	};

	int result { bt_le_ext_adv_set_data(m_beacon_adv, ad, ARRAY_SIZE(ad),
		s_scan_response, ARRAY_SIZE(s_scan_response)) };
	if (result < 0) {
		LOG_ERR("Beacon adv data set failed: %d!", result);
		return result;
	}

	return 0;
}

int Ble::StartBeacon()
{
	int result { createBeaconAdv() };
	if (result < 0) {
		return result;
	}

	// Initialise payload with static fields.
	m_beacon_data.company_id = M_ALC_COMPANY_ID;
	m_beacon_data.device_type = M_DEVICE_TYPE_REPTOMON;
	m_beacon_data.fw_version = M_FW_VERSION;
	m_beacon_data.sample_age_s = 0;

	result = updateAdvData();
	if (result < 0) {
		return result;
	}

	struct bt_le_ext_adv_start_param start_param {
		.timeout = 0,
		.num_events = 0,
	};

	result = bt_le_ext_adv_start(m_beacon_adv, &start_param);
	if (result < 0) {
		LOG_ERR("Beacon adv start failed: %d!", result);
		return result;
	}

	LOG_INF("Beacon advertising started.");
	return 0;
}

int Ble::StopBeacon()
{
	if (m_beacon_adv == nullptr) {
		return 0;
	}

	int result { bt_le_ext_adv_stop(m_beacon_adv) };
	if (result < 0) {
		LOG_ERR("Beacon adv stop failed: %d!", result);
		return result;
	}

	result = bt_le_ext_adv_delete(m_beacon_adv);
	if (result < 0) {
		LOG_ERR("Beacon adv delete failed: %d!", result);
		return result;
	}

	m_beacon_adv = nullptr;
	LOG_INF("Beacon advertising stopped.");
	return 0;
}

int Ble::UpdateBeaconPayload(const ClimateReading& climate, const BatteryReading& battery)
{
	m_beacon_data.temp_cx100 = climate.temp_cx100;
	m_beacon_data.humidity_pctx100 = climate.humidity_pctx100;
	m_beacon_data.battery_soc = battery.soc_pct;
	m_beacon_data.battery_mv = battery.voltage_mv;
	m_beacon_data.sample_age_s = 0;

	return updateAdvData();
}

} // namespace alc
```

- [ ] **Step 3: Add source to CMakeLists.txt**

```cmake
target_sources(app PRIVATE
  src/main.cpp
  src/climate.cpp
  src/battery.cpp
  src/ble.cpp
)
```

- [ ] **Step 4: Update main.cpp to start beacon**

```cpp
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "climate.hpp"
#include "battery.hpp"
#include "ble.hpp"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

int main()
{
	LOG_INF("Reptomon v0.1.0 boot.");

	alc::Climate climate;
	int result { climate.Init() };
	if (result < 0) {
		LOG_ERR("Climate init failed: %d!", result);
		return result;
	}

	alc::Battery battery;
	result = battery.Init();
	if (result < 0) {
		LOG_ERR("Battery init failed: %d!", result);
		return result;
	}

	alc::Ble ble;
	result = ble.Init();
	if (result < 0) {
		LOG_ERR("BLE init failed: %d!", result);
		return result;
	}

	// Take initial reading and start beacon.
	alc::ClimateReading cr { climate.Read() };
	alc::BatteryReading br { battery.Read() };

	result = ble.StartBeacon();
	if (result < 0) {
		LOG_ERR("Beacon start failed: %d!", result);
		return result;
	}

	ble.UpdateBeaconPayload(cr, br);

	// Temporary: update every 2 minutes.
	while (true) {
		k_sleep(K_SECONDS(120));
		cr = climate.Read();
		ble.UpdateBeaconPayload(cr, br);
	}

	return 0;
}
```

- [ ] **Step 5: Build**

Run: `west build -b thingy53/nrf5340/cpuapp -p auto`
Expected: Build succeeds.

- [ ] **Step 6: Flash and verify**

Run: `west flash`
Expected:
- RTT log shows `Beacon advertising started.`
- Open nRF Connect on iPhone → Scanner tab → filter by "Reptomon"
- Device appears with manufacturer-specific data (14 bytes, hex)
- Data updates every 2 minutes

- [ ] **Step 7: Commit**

```bash
git add src/ble.hpp src/ble.cpp CMakeLists.txt src/main.cpp
git commit -m "feat: BLE beacon — non-connectable advertising with sensor data"
```

---

### Task 5: Config Persistence

**Files:**
- Create: `src/config.hpp`
- Create: `src/config.cpp`
- Modify: `CMakeLists.txt` (add source)
- Modify: `src/main.cpp` (load config at boot, log values)

The config module is separated from BLE because it is used by multiple modules (app reads hub_mode, BLE reads name and key). Keeping it independent avoids circular dependencies.

- [ ] **Step 1: Write config.hpp**

```cpp
#pragma once

#include <cstdint>

namespace alc {

struct DeviceConfig {
	char name[16];
	bool hub_mode;
	uint8_t hub_key[32];
};

class Config
{
public:
	int Init();
	int Save();

	const DeviceConfig& Get() const { return m_config; }
	DeviceConfig& GetMutable() { return m_config; }

	bool IsProvisioned() const { return m_provisioned; }

private:
	DeviceConfig m_config {};
	bool m_provisioned { false };

	static int settingsSet(const char* key, size_t len,
		settings_read_cb read_cb, void* cb_arg);
	static int settingsCommit();
	static Config* s_instance;
};

} // namespace alc
```

- [ ] **Step 2: Write config.cpp**

```cpp
#include <cstring>

#include <zephyr/settings/settings.h>
#include <zephyr/logging/log.h>

#include "config.hpp"

LOG_MODULE_REGISTER(config, LOG_LEVEL_INF);

namespace alc {

Config* Config::s_instance { nullptr };

namespace {
constexpr char M_DEFAULT_NAME[] { "Reptomon" };

struct settings_handler s_settings_handler {
	.name = "reptomon",
	.h_get = nullptr,
	.h_set = Config::settingsSet,
	.h_commit = Config::settingsCommit,
};
} // namespace

int Config::settingsSet(const char* key, size_t len,
	settings_read_cb read_cb, void* cb_arg)
{
	if (s_instance == nullptr) {
		return -ENOENT;
	}

	DeviceConfig& cfg { s_instance->m_config };

	if (strcmp(key, "name") == 0) {
		int ret { read_cb(cb_arg, cfg.name, sizeof(cfg.name)) };
		if (ret < 0) {
			return ret;
		}
		s_instance->m_provisioned = true;
		return 0;
	}

	if (strcmp(key, "hub_mode") == 0) {
		int ret { read_cb(cb_arg, &cfg.hub_mode, sizeof(cfg.hub_mode)) };
		if (ret < 0) {
			return ret;
		}
		return 0;
	}

	if (strcmp(key, "hub_key") == 0) {
		int ret { read_cb(cb_arg, cfg.hub_key, sizeof(cfg.hub_key)) };
		if (ret < 0) {
			return ret;
		}
		return 0;
	}

	return -ENOENT;
}

int Config::settingsCommit()
{
	if (s_instance == nullptr) {
		return 0;
	}

	DeviceConfig& cfg { s_instance->m_config };

	if (s_instance->m_provisioned) {
		LOG_INF("Config loaded: name=\"%s\", hub_mode=%d", cfg.name, cfg.hub_mode);
	} else {
		LOG_INF("No config found — first boot.");
	}

	return 0;
}

int Config::Init()
{
	s_instance = this;

	// Set defaults.
	strncpy(m_config.name, M_DEFAULT_NAME, sizeof(m_config.name));
	m_config.hub_mode = false;
	memset(m_config.hub_key, 0, sizeof(m_config.hub_key));

	int result { settings_subsys_init() };
	if (result < 0) {
		LOG_ERR("Settings subsys init failed: %d!", result);
		return result;
	}

	result = settings_register(&s_settings_handler);
	if (result < 0) {
		LOG_ERR("Settings register failed: %d!", result);
		return result;
	}

	result = settings_load();
	if (result < 0) {
		LOG_ERR("Settings load failed: %d!", result);
		return result;
	}

	return 0;
}

int Config::Save()
{
	int result { settings_save_one("reptomon/name", m_config.name, sizeof(m_config.name)) };
	if (result < 0) {
		LOG_ERR("Save name failed: %d!", result);
		return result;
	}

	result = settings_save_one("reptomon/hub_mode", &m_config.hub_mode, sizeof(m_config.hub_mode));
	if (result < 0) {
		LOG_ERR("Save hub_mode failed: %d!", result);
		return result;
	}

	result = settings_save_one("reptomon/hub_key", m_config.hub_key, sizeof(m_config.hub_key));
	if (result < 0) {
		LOG_ERR("Save hub_key failed: %d!", result);
		return result;
	}

	LOG_INF("Config saved.");
	return 0;
}

} // namespace alc
```

- [ ] **Step 3: Add source to CMakeLists.txt**

```cmake
target_sources(app PRIVATE
  src/main.cpp
  src/climate.cpp
  src/battery.cpp
  src/ble.cpp
  src/config.cpp
)
```

- [ ] **Step 4: Update main.cpp to load config**

```cpp
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "climate.hpp"
#include "battery.hpp"
#include "ble.hpp"
#include "config.hpp"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

int main()
{
	LOG_INF("Reptomon v0.1.0 boot.");

	alc::Config config;
	int result { config.Init() };
	if (result < 0) {
		LOG_ERR("Config init failed: %d!", result);
		return result;
	}

	LOG_INF("Provisioned: %s, hub_mode: %d",
		config.IsProvisioned() ? "yes" : "no",
		config.Get().hub_mode);

	alc::Climate climate;
	result = climate.Init();
	if (result < 0) {
		LOG_ERR("Climate init failed: %d!", result);
		return result;
	}

	alc::Battery battery;
	result = battery.Init();
	if (result < 0) {
		LOG_ERR("Battery init failed: %d!", result);
		return result;
	}

	alc::Ble ble;
	result = ble.Init();
	if (result < 0) {
		LOG_ERR("BLE init failed: %d!", result);
		return result;
	}

	alc::ClimateReading cr { climate.Read() };
	alc::BatteryReading br { battery.Read() };

	result = ble.StartBeacon();
	if (result < 0) {
		LOG_ERR("Beacon start failed: %d!", result);
		return result;
	}

	ble.UpdateBeaconPayload(cr, br);

	while (true) {
		k_sleep(K_SECONDS(120));
		cr = climate.Read();
		ble.UpdateBeaconPayload(cr, br);
	}

	return 0;
}
```

- [ ] **Step 5: Build**

Run: `west build -b thingy53/nrf5340/cpuapp -p auto`
Expected: Build succeeds.

- [ ] **Step 6: Flash and verify**

Run: `west flash`
Expected: RTT log shows `No config found — first boot.` and `Provisioned: no, hub_mode: 0` on first flash.

- [ ] **Step 7: Commit**

```bash
git add src/config.hpp src/config.cpp CMakeLists.txt src/main.cpp
git commit -m "feat: config persistence — settings subsystem with NVS backend"
```

---

### Task 6: GATT Service Definition

**Files:**
- Modify: `src/ble.hpp` (add GATT UUIDs, config characteristic)
- Modify: `src/ble.cpp` (register GATT service, config write handler)

This task defines the GATT service with the Config characteristic only. Auth and Sensor Data characteristics are added in Tasks 9 and 10.

- [ ] **Step 1: Update ble.hpp — add GATT and config support**

Add to `ble.hpp` after the existing includes:

```cpp
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>

#include "config.hpp"
```

Add the UUID base and characteristic UUIDs before the class definition:

```cpp
// ALC Reptomon GATT service UUID base:
// a1c00000-rep7-0m0n-0000-a1csystems00
// Encoded as 128-bit: 00-systems-a1c-0000-0m0n-rep7-a1c00000
#define BT_UUID_ALC_REPTOMON_BASE \
	BT_UUID_128_ENCODE(0xa1c00000, 0xrep7, 0x0m0n, 0x0000, 0xa1c5y57e)

// For a valid 128-bit UUID, use a generated base:
#define BT_UUID_REPTOMON_SVC_VAL \
	BT_UUID_128_ENCODE(0x4a1c0000, 0x7265, 0x7074, 0x6f6e, 0x000000000000)
#define BT_UUID_REPTOMON_SVC     BT_UUID_DECLARE_128(BT_UUID_REPTOMON_SVC_VAL)

#define BT_UUID_REPTOMON_CONFIG_VAL \
	BT_UUID_128_ENCODE(0x4a1c0001, 0x7265, 0x7074, 0x6f6e, 0x000000000000)
#define BT_UUID_REPTOMON_CONFIG  BT_UUID_DECLARE_128(BT_UUID_REPTOMON_CONFIG_VAL)

#define BT_UUID_REPTOMON_AUTH_CHALLENGE_VAL \
	BT_UUID_128_ENCODE(0x4a1c0002, 0x7265, 0x7074, 0x6f6e, 0x000000000000)
#define BT_UUID_REPTOMON_AUTH_CHALLENGE BT_UUID_DECLARE_128(BT_UUID_REPTOMON_AUTH_CHALLENGE_VAL)

#define BT_UUID_REPTOMON_AUTH_RESPONSE_VAL \
	BT_UUID_128_ENCODE(0x4a1c0003, 0x7265, 0x7074, 0x6f6e, 0x000000000000)
#define BT_UUID_REPTOMON_AUTH_RESPONSE BT_UUID_DECLARE_128(BT_UUID_REPTOMON_AUTH_RESPONSE_VAL)

#define BT_UUID_REPTOMON_SENSOR_DATA_VAL \
	BT_UUID_128_ENCODE(0x4a1c0004, 0x7265, 0x7074, 0x6f6e, 0x000000000000)
#define BT_UUID_REPTOMON_SENSOR_DATA BT_UUID_DECLARE_128(BT_UUID_REPTOMON_SENSOR_DATA_VAL)
```

Add to the `Ble` class — new members and a config pointer:

```cpp
	// Add after existing public methods:
	void SetConfig(Config* config) { m_config = config; }
	int StartSetupMode();
	int StopSetupMode();

	// Add to private section:
	Config* m_config { nullptr };
	struct bt_le_ext_adv* m_setup_adv { nullptr };

	static ssize_t configWrite(struct bt_conn* conn,
		const struct bt_gatt_attr* attr, const void* buf,
		uint16_t len, uint16_t offset, uint8_t flags);
	static ssize_t configRead(struct bt_conn* conn,
		const struct bt_gatt_attr* attr, void* buf,
		uint16_t len, uint16_t offset);
	static Ble* s_instance;
```

- [ ] **Step 2: Update ble.cpp — GATT service and setup mode**

Add the static instance pointer at the top of the namespace:

```cpp
Ble* Ble::s_instance { nullptr };
```

Add the GATT service definition using the Zephyr static macro. Place this in the anonymous namespace area:

```cpp
// Config write payload from phone app.
struct __packed ConfigPayload {
	char name[16];
	uint8_t hub_mode;
};
```

Add the GATT service definition outside the anonymous namespace but inside `alc`:

```cpp
BT_GATT_SERVICE_DEFINE(reptomon_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_REPTOMON_SVC),
	BT_GATT_CHARACTERISTIC(BT_UUID_REPTOMON_CONFIG,
		BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
		BT_GATT_PERM_READ | BT_GATT_PERM_WRITE,
		Ble::configRead, Ble::configWrite, nullptr),
);
```

Note: `BT_GATT_SERVICE_DEFINE` uses C linkage internally, so the callbacks must be accessible. Since they are static class methods, they work directly.

Implement the config callbacks:

```cpp
ssize_t Ble::configRead(struct bt_conn* conn,
	const struct bt_gatt_attr* attr, void* buf,
	uint16_t len, uint16_t offset)
{
	if (s_instance == nullptr || s_instance->m_config == nullptr) {
		return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
	}

	const DeviceConfig& cfg { s_instance->m_config->Get() };
	ConfigPayload payload {};
	memcpy(payload.name, cfg.name, sizeof(payload.name));
	payload.hub_mode = cfg.hub_mode ? 1 : 0;

	return bt_gatt_attr_read(conn, attr, buf, len, offset,
		&payload, sizeof(payload));
}

ssize_t Ble::configWrite(struct bt_conn* conn,
	const struct bt_gatt_attr* attr, const void* buf,
	uint16_t len, uint16_t offset, uint8_t flags)
{
	if (s_instance == nullptr || s_instance->m_config == nullptr) {
		return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
	}

	if (len != sizeof(ConfigPayload)) {
		LOG_ERR("Config write: bad length %u!", len);
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}

	const auto* payload { static_cast<const ConfigPayload*>(buf) };
	DeviceConfig& cfg { s_instance->m_config->GetMutable() };

	memcpy(cfg.name, payload->name, sizeof(cfg.name));
	cfg.name[sizeof(cfg.name) - 1] = '\0'; // Ensure null termination.
	cfg.hub_mode = (payload->hub_mode != 0);

	int result { s_instance->m_config->Save() };
	if (result < 0) {
		LOG_ERR("Config save failed: %d!", result);
		return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
	}

	LOG_INF("Config written: name=\"%s\", hub_mode=%d", cfg.name, cfg.hub_mode);
	return len;
}
```

Update `Ble::Init()` to set the static instance:

```cpp
int Ble::Init()
{
	s_instance = this;

	int result { bt_enable(nullptr) };
	if (result < 0) {
		LOG_ERR("BLE enable failed: %d!", result);
		return result;
	}

	LOG_INF("BLE initialised.");
	return 0;
}
```

Implement setup mode advertising:

```cpp
int Ble::StartSetupMode()
{
	// Stop beacon if running.
	StopBeacon();

	struct bt_le_adv_param param {
		.id = BT_ID_DEFAULT,
		.sid = 1,
		.secondary_max_skip = 0,
		.options = BT_LE_ADV_OPT_CONN | BT_LE_ADV_OPT_EXT_ADV | BT_LE_ADV_OPT_USE_IDENTITY,
		.interval_min = BT_GAP_ADV_FAST_INT_MIN_2,
		.interval_max = BT_GAP_ADV_FAST_INT_MAX_2,
		.peer = nullptr,
	};

	int result { bt_le_ext_adv_create(&param, nullptr, &m_setup_adv) };
	if (result < 0) {
		LOG_ERR("Setup adv create failed: %d!", result);
		return result;
	}

	const struct bt_data ad[] {
		BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR),
	};

	static const char setup_name[] { "Reptomon-Setup" };
	const struct bt_data sd[] {
		BT_DATA(BT_DATA_NAME_COMPLETE, setup_name, sizeof(setup_name) - 1),
	};

	result = bt_le_ext_adv_set_data(m_setup_adv, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
	if (result < 0) {
		LOG_ERR("Setup adv data set failed: %d!", result);
		return result;
	}

	struct bt_le_ext_adv_start_param start_param {
		.timeout = 0,
		.num_events = 0,
	};

	result = bt_le_ext_adv_start(m_setup_adv, &start_param);
	if (result < 0) {
		LOG_ERR("Setup adv start failed: %d!", result);
		return result;
	}

	LOG_INF("Setup mode advertising started.");
	return 0;
}

int Ble::StopSetupMode()
{
	if (m_setup_adv == nullptr) {
		return 0;
	}

	bt_le_ext_adv_stop(m_setup_adv);
	bt_le_ext_adv_delete(m_setup_adv);
	m_setup_adv = nullptr;

	LOG_INF("Setup mode advertising stopped.");
	return 0;
}
```

- [ ] **Step 3: Update main.cpp — wire config to BLE**

Add `ble.SetConfig(&config);` after BLE init in `main.cpp`:

```cpp
	alc::Ble ble;
	result = ble.Init();
	if (result < 0) {
		LOG_ERR("BLE init failed: %d!", result);
		return result;
	}

	ble.SetConfig(&config);
```

- [ ] **Step 4: Build**

Run: `west build -b thingy53/nrf5340/cpuapp -p auto`
Expected: Build succeeds. Note: the `BT_GATT_SERVICE_DEFINE` macro may require the callbacks to have C linkage. If the build fails due to linkage issues, wrap the callbacks with `extern "C"` or move the GATT service definition accordingly. See step 5.

- [ ] **Step 5: Fix C linkage if needed**

If the build fails because `BT_GATT_SERVICE_DEFINE` requires C-compatible function pointers, the GATT service definition and its callback functions need to be in an `extern "C"` block or use free functions that delegate to the class. Wrap as follows in `ble.cpp`:

```cpp
extern "C" {

static ssize_t reptomon_config_read(struct bt_conn* conn,
	const struct bt_gatt_attr* attr, void* buf,
	uint16_t len, uint16_t offset)
{
	return alc::Ble::configRead(conn, attr, buf, len, offset);
}

static ssize_t reptomon_config_write(struct bt_conn* conn,
	const struct bt_gatt_attr* attr, const void* buf,
	uint16_t len, uint16_t offset, uint8_t flags)
{
	return alc::Ble::configWrite(conn, attr, buf, len, offset, flags);
}

BT_GATT_SERVICE_DEFINE(reptomon_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_REPTOMON_SVC),
	BT_GATT_CHARACTERISTIC(BT_UUID_REPTOMON_CONFIG,
		BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
		BT_GATT_PERM_READ | BT_GATT_PERM_WRITE,
		reptomon_config_read, reptomon_config_write, nullptr),
);

} // extern "C"
```

- [ ] **Step 6: Flash and verify**

Run: `west flash`
Expected: RTT log shows `BLE initialised.` Open nRF Connect → device still appears as non-connectable beacon (setup mode is not triggered yet — that comes with the button in Task 7).

- [ ] **Step 7: Commit**

```bash
git add src/ble.hpp src/ble.cpp src/main.cpp
git commit -m "feat: GATT service with config characteristic for setup mode"
```

---

### Task 7: Button & Setup Mode

**Files:**
- Modify: `src/main.cpp` (button GPIO init, ISR, setup mode entry on first boot or button press)
- Modify: `src/ble.hpp` (add disconnect callback)
- Modify: `src/ble.cpp` (handle disconnect in setup mode → reboot)

- [ ] **Step 1: Update main.cpp — button and mode logic**

```cpp
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/logging/log.h>

#include "climate.hpp"
#include "battery.hpp"
#include "ble.hpp"
#include "config.hpp"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

namespace {
const struct gpio_dt_spec s_button { GPIO_DT_SPEC_GET(DT_ALIAS(setup_button), gpios) };
struct gpio_callback s_button_cb_data;
volatile bool s_button_pressed { false };

void buttonCallback(const struct device* dev, struct gpio_callback* cb, uint32_t pins)
{
	s_button_pressed = true;
}

int initButton()
{
	if (!gpio_is_ready_dt(&s_button)) {
		LOG_ERR("Button GPIO not ready!");
		return -ENODEV;
	}

	int result { gpio_pin_configure_dt(&s_button, GPIO_INPUT) };
	if (result < 0) {
		LOG_ERR("Button configure failed: %d!", result);
		return result;
	}

	result = gpio_pin_interrupt_configure_dt(&s_button, GPIO_INT_EDGE_TO_ACTIVE);
	if (result < 0) {
		LOG_ERR("Button interrupt configure failed: %d!", result);
		return result;
	}

	gpio_init_callback(&s_button_cb_data, buttonCallback, BIT(s_button.pin));
	gpio_add_callback(s_button.dt_spec.port, &s_button_cb_data);

	return 0;
}
} // namespace

int main()
{
	LOG_INF("Reptomon v0.1.0 boot.");

	alc::Config config;
	int result { config.Init() };
	if (result < 0) {
		LOG_ERR("Config init failed: %d!", result);
		return result;
	}

	result = initButton();
	if (result < 0) {
		LOG_ERR("Button init failed: %d!", result);
		return result;
	}

	alc::Climate climate;
	result = climate.Init();
	if (result < 0) {
		LOG_ERR("Climate init failed: %d!", result);
		return result;
	}

	alc::Battery battery;
	result = battery.Init();
	if (result < 0) {
		LOG_ERR("Battery init failed: %d!", result);
		return result;
	}

	alc::Ble ble;
	result = ble.Init();
	if (result < 0) {
		LOG_ERR("BLE init failed: %d!", result);
		return result;
	}

	ble.SetConfig(&config);

	// First boot (not provisioned) → enter setup mode.
	if (!config.IsProvisioned()) {
		LOG_INF("Not provisioned — entering setup mode.");
		ble.StartSetupMode();

		// Wait in setup mode until disconnect triggers reboot.
		while (true) {
			k_sleep(K_FOREVER);
		}
	}

	// Normal operation — start beacon.
	alc::ClimateReading cr { climate.Read() };
	alc::BatteryReading br { battery.Read() };

	result = ble.StartBeacon();
	if (result < 0) {
		LOG_ERR("Beacon start failed: %d!", result);
		return result;
	}

	ble.UpdateBeaconPayload(cr, br);
	LOG_INF("Normal mode — beacon active, hub_mode=%d", config.Get().hub_mode);

	while (true) {
		// Check for button press → enter setup mode via reboot.
		if (s_button_pressed) {
			s_button_pressed = false;
			LOG_INF("Button pressed — entering setup mode.");
			// Set a flag in retained memory or settings so next boot enters setup.
			// Simple approach: reboot and check button state at boot.
			// For now: enter setup mode directly.
			ble.StopBeacon();
			ble.StartSetupMode();

			while (true) {
				k_sleep(K_FOREVER);
			}
		}

		k_sleep(K_SECONDS(120));
		cr = climate.Read();
		ble.UpdateBeaconPayload(cr, br);
	}

	return 0;
}
```

- [ ] **Step 2: Update ble.cpp — disconnect handler for setup mode**

Add a connection callback that reboots on disconnect when in setup mode. Add to `ble.cpp`:

```cpp
#include <zephyr/bluetooth/conn.h>
#include <zephyr/sys/reboot.h>
```

Add a flag to track setup mode in the `Ble` class (in `ble.hpp`):

```cpp
	// Add to private:
	bool m_in_setup_mode { false };
```

Add connection callbacks in `ble.cpp`:

```cpp
namespace {

void onConnected(struct bt_conn* conn, uint8_t err)
{
	if (err) {
		LOG_ERR("Connection failed: %u!", err);
		return;
	}

	char addr[BT_ADDR_LE_STR_LEN];
	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));
	LOG_INF("Connected: %s", addr);
}

void onDisconnected(struct bt_conn* conn, uint8_t reason)
{
	LOG_INF("Disconnected (reason %u).", reason);

	if (Ble::s_instance != nullptr && Ble::s_instance->IsInSetupMode()) {
		LOG_INF("Setup complete — rebooting.");
		sys_reboot(SYS_REBOOT_COLD);
	}
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = onConnected,
	.disconnected = onDisconnected,
};

} // namespace
```

Add `IsInSetupMode()` to the public interface in `ble.hpp`:

```cpp
	bool IsInSetupMode() const { return m_in_setup_mode; }
```

Set `m_in_setup_mode = true` in `StartSetupMode()` and `false` in `StopSetupMode()`.

- [ ] **Step 3: Build**

Run: `west build -b thingy53/nrf5340/cpuapp -p auto`
Expected: Build succeeds.

- [ ] **Step 4: Flash and verify**

Run: `west flash`
Expected (first boot, no config saved):
- RTT: `Not provisioned — entering setup mode.`
- RTT: `Setup mode advertising started.`
- nRF Connect: device appears as "Reptomon-Setup", connectable
- Connect from nRF Connect → discover service → write 17 bytes to Config characteristic (16-byte name + 1-byte hub_mode)
- On disconnect: RTT shows `Setup complete — rebooting.`
- After reboot: RTT shows `Config loaded: name="..."` and enters normal beacon mode

Press the physical button on Thingy:53:
- RTT: `Button pressed — entering setup mode.`
- Device switches to "Reptomon-Setup" connectable advertising

- [ ] **Step 5: Commit**

```bash
git add src/main.cpp src/ble.hpp src/ble.cpp
git commit -m "feat: button and setup mode — provisioning via GATT config write"
```

---

### Task 8: App Orchestration

**Files:**
- Create: `src/app.hpp`
- Create: `src/app.cpp`
- Modify: `CMakeLists.txt` (add source)
- Modify: `src/main.cpp` (replace inline loop with App::Run)

- [ ] **Step 1: Write app.hpp**

```cpp
#pragma once

#include "climate.hpp"
#include "battery.hpp"
#include "ble.hpp"
#include "config.hpp"

namespace alc {

class App
{
public:
	App(Config& config, Climate& climate, Battery& battery, Ble& ble);

	int Init();
	[[noreturn]] void Run();
	void OnButtonPress();

private:
	Config& m_config;
	Climate& m_climate;
	Battery& m_battery;
	Ble& m_ble;

	ClimateReading m_latest_climate {};
	BatteryReading m_latest_battery {};

	// Hub mode reading buffer (up to 8 readings between hub windows).
	static constexpr uint8_t M_MAX_BUFFERED_READINGS { 8 };
	ClimateReading m_reading_buffer[M_MAX_BUFFERED_READINGS] {};
	uint8_t m_reading_count { 0 };
	uint16_t m_reading_timestamps[M_MAX_BUFFERED_READINGS] {};

	volatile bool m_button_pressed { false };

	// Timing counters.
	uint32_t m_sample_elapsed_s { 0 };
	uint32_t m_hub_elapsed_s { 0 };
	uint32_t m_battery_elapsed_s { 0 };
	uint8_t m_sample_age_s { 0 };

	static constexpr uint32_t M_SAMPLE_INTERVAL_S { 120 };
	static constexpr uint32_t M_HUB_WINDOW_INTERVAL_S { 900 };
	static constexpr uint32_t M_BATTERY_INTERVAL_S { 21600 };
	static constexpr uint32_t M_TICK_INTERVAL_S { 1 };

	void takeSample();
	void bufferReading();
	void enterSetupMode();
};

} // namespace alc
```

- [ ] **Step 2: Write app.cpp**

```cpp
#include <zephyr/kernel.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/logging/log.h>

#include "app.hpp"

LOG_MODULE_REGISTER(app, LOG_LEVEL_INF);

namespace alc {

App::App(Config& config, Climate& climate, Battery& battery, Ble& ble)
	: m_config(config)
	, m_climate(climate)
	, m_battery(battery)
	, m_ble(ble)
{
}

int App::Init()
{
	// Take initial readings.
	takeSample();
	m_latest_battery = m_battery.Read();

	int result { m_ble.StartBeacon() };
	if (result < 0) {
		LOG_ERR("Beacon start failed: %d!", result);
		return result;
	}

	m_ble.UpdateBeaconPayload(m_latest_climate, m_latest_battery);

	LOG_INF("App initialised — beacon active, hub_mode=%d",
		m_config.Get().hub_mode);
	return 0;
}

void App::Run()
{
	while (true) {
		k_sleep(K_SECONDS(M_TICK_INTERVAL_S));

		// Check button press.
		if (m_button_pressed) {
			m_button_pressed = false;
			enterSetupMode();
		}

		m_sample_elapsed_s += M_TICK_INTERVAL_S;
		m_hub_elapsed_s += M_TICK_INTERVAL_S;
		m_battery_elapsed_s += M_TICK_INTERVAL_S;

		// Increment sample age for beacon freshness indicator.
		if (m_sample_age_s < 255) {
			m_sample_age_s++;
		}

		// Climate sample every 2 minutes.
		if (m_sample_elapsed_s >= M_SAMPLE_INTERVAL_S) {
			m_sample_elapsed_s = 0;
			takeSample();
			m_ble.UpdateBeaconPayload(m_latest_climate, m_latest_battery);

			if (m_config.Get().hub_mode) {
				bufferReading();
			}
		}

		// Battery read every 6 hours.
		if (m_battery_elapsed_s >= M_BATTERY_INTERVAL_S) {
			m_battery_elapsed_s = 0;
			m_latest_battery = m_battery.Read();
			m_ble.UpdateBeaconPayload(m_latest_climate, m_latest_battery);
		}

		// Hub window every 15 minutes (only if hub mode enabled).
		if (m_config.Get().hub_mode && m_hub_elapsed_s >= M_HUB_WINDOW_INTERVAL_S) {
			m_hub_elapsed_s = 0;
			LOG_INF("Hub window — starting connectable advertising.");
			m_ble.SetSensorBuffer(m_reading_buffer, m_reading_timestamps,
				m_reading_count);
			m_ble.StartHubWindow();

			// Wait for hub window to complete (30s timeout or connection).
			k_sleep(K_SECONDS(30));
			m_ble.StopHubWindow();

			// Clear buffer after hub window.
			m_reading_count = 0;
			LOG_INF("Hub window closed.");
		}
	}
}

void App::OnButtonPress()
{
	m_button_pressed = true;
}

void App::takeSample()
{
	m_latest_climate = m_climate.Read();
	m_sample_age_s = 0;
}

void App::bufferReading()
{
	if (m_reading_count >= M_MAX_BUFFERED_READINGS) {
		// Shift buffer — drop oldest reading.
		for (uint8_t i { 0 }; i < M_MAX_BUFFERED_READINGS - 1; i++) {
			m_reading_buffer[i] = m_reading_buffer[i + 1];
			m_reading_timestamps[i] = m_reading_timestamps[i + 1];
		}
		m_reading_count = M_MAX_BUFFERED_READINGS - 1;
	}

	m_reading_buffer[m_reading_count] = m_latest_climate;
	m_reading_timestamps[m_reading_count] =
		static_cast<uint16_t>(m_reading_count * M_SAMPLE_INTERVAL_S);
	m_reading_count++;
}

void App::enterSetupMode()
{
	LOG_INF("Entering setup mode.");
	m_ble.StopBeacon();
	m_ble.StartSetupMode();

	// Wait until disconnect triggers reboot (handled in BLE disconnect callback).
	while (true) {
		k_sleep(K_FOREVER);
	}
}

} // namespace alc
```

- [ ] **Step 3: Add source to CMakeLists.txt**

```cmake
target_sources(app PRIVATE
  src/main.cpp
  src/climate.cpp
  src/battery.cpp
  src/ble.cpp
  src/config.cpp
  src/app.cpp
)
```

- [ ] **Step 4: Simplify main.cpp — delegate to App**

```cpp
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>

#include "climate.hpp"
#include "battery.hpp"
#include "ble.hpp"
#include "config.hpp"
#include "app.hpp"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

namespace {
const struct gpio_dt_spec s_button { GPIO_DT_SPEC_GET(DT_ALIAS(setup_button), gpios) };
struct gpio_callback s_button_cb_data;
alc::App* s_app { nullptr };

void buttonCallback(const struct device* dev, struct gpio_callback* cb, uint32_t pins)
{
	if (s_app != nullptr) {
		s_app->OnButtonPress();
	}
}

int initButton()
{
	if (!gpio_is_ready_dt(&s_button)) {
		LOG_ERR("Button GPIO not ready!");
		return -ENODEV;
	}

	int result { gpio_pin_configure_dt(&s_button, GPIO_INPUT) };
	if (result < 0) {
		LOG_ERR("Button configure failed: %d!", result);
		return result;
	}

	result = gpio_pin_interrupt_configure_dt(&s_button, GPIO_INT_EDGE_TO_ACTIVE);
	if (result < 0) {
		LOG_ERR("Button interrupt configure failed: %d!", result);
		return result;
	}

	gpio_init_callback(&s_button_cb_data, buttonCallback, BIT(s_button.pin));
	gpio_add_callback(s_button.dt_spec.port, &s_button_cb_data);

	return 0;
}
} // namespace

int main()
{
	LOG_INF("Reptomon v0.1.0 boot.");

	// Init config first — determines mode.
	alc::Config config;
	int result { config.Init() };
	if (result < 0) {
		LOG_ERR("Config init failed: %d!", result);
		return result;
	}

	result = initButton();
	if (result < 0) {
		LOG_ERR("Button init failed: %d!", result);
		return result;
	}

	// Init hardware modules.
	alc::Climate climate;
	result = climate.Init();
	if (result < 0) {
		LOG_ERR("Climate init failed: %d!", result);
		return result;
	}

	alc::Battery battery;
	result = battery.Init();
	if (result < 0) {
		LOG_ERR("Battery init failed: %d!", result);
		return result;
	}

	alc::Ble ble;
	result = ble.Init();
	if (result < 0) {
		LOG_ERR("BLE init failed: %d!", result);
		return result;
	}

	ble.SetConfig(&config);

	// First boot → setup mode.
	if (!config.IsProvisioned()) {
		LOG_INF("Not provisioned — entering setup mode.");
		ble.StartSetupMode();
		while (true) {
			k_sleep(K_FOREVER);
		}
	}

	// Normal operation — App handles everything.
	alc::App app(config, climate, battery, ble);
	s_app = &app;

	result = app.Init();
	if (result < 0) {
		LOG_ERR("App init failed: %d!", result);
		return result;
	}

	app.Run(); // Never returns.
	return 0;
}
```

- [ ] **Step 5: Build**

Run: `west build -b thingy53/nrf5340/cpuapp -p auto`
Expected: Build succeeds. Note: `Ble::StartHubWindow`, `Ble::StopHubWindow`, and `Ble::SetSensorBuffer` are called but not yet implemented — add stubs to `ble.cpp` that log and return 0 so the build passes:

```cpp
int Ble::StartHubWindow()
{
	LOG_INF("Hub window start (stub).");
	return 0;
}

int Ble::StopHubWindow()
{
	LOG_INF("Hub window stop (stub).");
	return 0;
}

void Ble::SetSensorBuffer(const ClimateReading* readings,
	const uint16_t* timestamps, uint8_t count)
{
	LOG_INF("Sensor buffer set: %u readings (stub).", count);
}
```

Add corresponding declarations to `ble.hpp`:

```cpp
	int StartHubWindow();
	int StopHubWindow();
	void SetSensorBuffer(const ClimateReading* readings,
		const uint16_t* timestamps, uint8_t count);
```

- [ ] **Step 6: Flash and verify**

Run: `west flash`
Expected:
- If provisioned: RTT shows `App initialised — beacon active, hub_mode=X`
- Climate readings logged every 2 minutes
- Battery reads logged every 6 hours (won't see in short test — verify initial read)
- If hub_mode=1: `Hub window start (stub).` every 15 minutes
- Button press → `Entering setup mode.` → "Reptomon-Setup" appears in nRF Connect

- [ ] **Step 7: Commit**

```bash
git add src/app.hpp src/app.cpp src/ble.hpp src/ble.cpp CMakeLists.txt src/main.cpp
git commit -m "feat: app orchestration — 2-min sampling, mode management, button setup"
```

---

### Task 9: Hub GATT Auth (HMAC-SHA256)

**Files:**
- Modify: `src/ble.hpp` (add auth challenge/response members)
- Modify: `src/ble.cpp` (auth characteristic callbacks, PSA Crypto HMAC)

- [ ] **Step 1: Update ble.hpp — add auth members**

Add to private section of `Ble`:

```cpp
	// Auth state.
	struct bt_conn* m_hub_conn { nullptr };
	uint8_t m_auth_challenge[32] {};
	bool m_authenticated { false };

	static ssize_t authChallengeWrite(struct bt_conn* conn,
		const struct bt_gatt_attr* attr, const void* buf,
		uint16_t len, uint16_t offset, uint8_t flags);
```

- [ ] **Step 2: Update ble.cpp — add auth characteristic to GATT service**

Add to includes:

```cpp
#include <psa/crypto.h>
```

Add auth challenge write handler:

```cpp
ssize_t Ble::authChallengeWrite(struct bt_conn* conn,
	const struct bt_gatt_attr* attr, const void* buf,
	uint16_t len, uint16_t offset, uint8_t flags)
{
	if (s_instance == nullptr || s_instance->m_config == nullptr) {
		return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
	}

	if (len != 32) {
		LOG_ERR("Auth challenge: bad length %u!", len);
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}

	memcpy(s_instance->m_auth_challenge, buf, 32);

	const DeviceConfig& cfg { s_instance->m_config->Get() };

	// Compute HMAC-SHA256 over challenge using hub_key.
	psa_status_t status { psa_crypto_init() };
	if (status != PSA_SUCCESS) {
		LOG_ERR("PSA crypto init failed: %d!", status);
		return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
	}

	psa_key_attributes_t key_attr { PSA_KEY_ATTRIBUTES_INIT };
	psa_set_key_usage_flags(&key_attr, PSA_KEY_USAGE_SIGN_MESSAGE);
	psa_set_key_algorithm(&key_attr, PSA_ALG_HMAC(PSA_ALG_SHA_256));
	psa_set_key_type(&key_attr, PSA_KEY_TYPE_HMAC);
	psa_set_key_bits(&key_attr, 256);

	psa_key_id_t key_id;
	status = psa_import_key(&key_attr, cfg.hub_key, sizeof(cfg.hub_key), &key_id);
	if (status != PSA_SUCCESS) {
		LOG_ERR("PSA key import failed: %d!", status);
		return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
	}

	uint8_t hmac[32];
	size_t hmac_len;
	status = psa_mac_compute(key_id, PSA_ALG_HMAC(PSA_ALG_SHA_256),
		s_instance->m_auth_challenge, 32, hmac, sizeof(hmac), &hmac_len);

	psa_destroy_key(key_id);

	if (status != PSA_SUCCESS) {
		LOG_ERR("HMAC compute failed: %d!", status);
		return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
	}

	// Build auth response: HMAC (32 bytes) + device name (16 bytes) + device type (1 byte).
	uint8_t response[49];
	memcpy(response, hmac, 32);
	memcpy(response + 32, cfg.name, 16);
	response[48] = M_DEVICE_TYPE_REPTOMON;

	// Find the Auth Response attribute and notify.
	// The attribute index depends on GATT service layout.
	// Use bt_gatt_notify_uuid for simplicity.
	int result { bt_gatt_notify_uuid(conn, BT_UUID_REPTOMON_AUTH_RESPONSE,
		nullptr, response, sizeof(response)) };
	if (result < 0) {
		LOG_ERR("Auth response notify failed: %d!", result);
		return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
	}

	s_instance->m_authenticated = true;
	s_instance->m_hub_conn = bt_conn_ref(conn);
	LOG_INF("Auth challenge processed — response sent.");

	return len;
}
```

Update the GATT service definition to include auth characteristics:

```cpp
extern "C" {

// ... existing config wrappers ...

static ssize_t reptomon_auth_challenge_write(struct bt_conn* conn,
	const struct bt_gatt_attr* attr, const void* buf,
	uint16_t len, uint16_t offset, uint8_t flags)
{
	return alc::Ble::authChallengeWrite(conn, attr, buf, len, offset, flags);
}

BT_GATT_SERVICE_DEFINE(reptomon_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_REPTOMON_SVC),
	BT_GATT_CHARACTERISTIC(BT_UUID_REPTOMON_CONFIG,
		BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
		BT_GATT_PERM_READ | BT_GATT_PERM_WRITE,
		reptomon_config_read, reptomon_config_write, nullptr),
	BT_GATT_CHARACTERISTIC(BT_UUID_REPTOMON_AUTH_CHALLENGE,
		BT_GATT_CHRC_WRITE,
		BT_GATT_PERM_WRITE,
		nullptr, reptomon_auth_challenge_write, nullptr),
	BT_GATT_CHARACTERISTIC(BT_UUID_REPTOMON_AUTH_RESPONSE,
		BT_GATT_CHRC_NOTIFY,
		BT_GATT_PERM_NONE,
		nullptr, nullptr, nullptr),
	BT_GATT_CCC(nullptr, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
	BT_GATT_CHARACTERISTIC(BT_UUID_REPTOMON_SENSOR_DATA,
		BT_GATT_CHRC_NOTIFY,
		BT_GATT_PERM_NONE,
		nullptr, nullptr, nullptr),
	BT_GATT_CCC(nullptr, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
);

} // extern "C"
```

- [ ] **Step 3: Reset auth state on disconnect**

In the `onDisconnected` callback in `ble.cpp`, add:

```cpp
	if (Ble::s_instance != nullptr) {
		if (Ble::s_instance->m_hub_conn != nullptr) {
			bt_conn_unref(Ble::s_instance->m_hub_conn);
			Ble::s_instance->m_hub_conn = nullptr;
		}
		Ble::s_instance->m_authenticated = false;
	}
```

- [ ] **Step 4: Build**

Run: `west build -b thingy53/nrf5340/cpuapp -p auto`
Expected: Build succeeds.

- [ ] **Step 5: Flash and verify**

Run: `west flash`
Expected: Device boots, GATT service now includes Auth Challenge (write) and Auth Response (notify) characteristics visible in nRF Connect when connected in setup mode.

- [ ] **Step 6: Commit**

```bash
git add src/ble.hpp src/ble.cpp
git commit -m "feat: HMAC-SHA256 auth — challenge/response via PSA Crypto"
```

---

### Task 10: Hub Window & Sensor Data Notification

**Files:**
- Modify: `src/ble.hpp` (add hub window members, sensor buffer)
- Modify: `src/ble.cpp` (implement StartHubWindow, StopHubWindow, SetSensorBuffer, sensor data notify)

- [ ] **Step 1: Update ble.hpp — hub window and sensor buffer**

Replace the stub declarations and add to the `Ble` class:

```cpp
	// Public:
	int StartHubWindow();
	int StopHubWindow();
	void SetSensorBuffer(const ClimateReading* readings,
		const uint16_t* timestamps, uint8_t count);

	// Private:
	struct bt_le_ext_adv* m_hub_adv { nullptr };

	static constexpr uint8_t M_MAX_SENSOR_READINGS { 8 };
	ClimateReading m_sensor_readings[M_MAX_SENSOR_READINGS] {};
	uint16_t m_sensor_timestamps[M_MAX_SENSOR_READINGS] {};
	uint8_t m_sensor_count { 0 };

	int sendSensorData(struct bt_conn* conn);
```

- [ ] **Step 2: Update ble.cpp — implement hub window**

Replace the stub implementations:

```cpp
void Ble::SetSensorBuffer(const ClimateReading* readings,
	const uint16_t* timestamps, uint8_t count)
{
	m_sensor_count = (count > M_MAX_SENSOR_READINGS) ? M_MAX_SENSOR_READINGS : count;
	memcpy(m_sensor_readings, readings, m_sensor_count * sizeof(ClimateReading));
	memcpy(m_sensor_timestamps, timestamps, m_sensor_count * sizeof(uint16_t));
}

int Ble::StartHubWindow()
{
	struct bt_le_adv_param param {
		.id = BT_ID_DEFAULT,
		.sid = 2,
		.secondary_max_skip = 0,
		.options = BT_LE_ADV_OPT_CONN | BT_LE_ADV_OPT_EXT_ADV | BT_LE_ADV_OPT_USE_IDENTITY,
		.interval_min = BT_GAP_ADV_FAST_INT_MIN_2,
		.interval_max = BT_GAP_ADV_FAST_INT_MAX_2,
		.peer = nullptr,
	};

	int result { bt_le_ext_adv_create(&param, nullptr, &m_hub_adv) };
	if (result < 0) {
		LOG_ERR("Hub adv create failed: %d!", result);
		return result;
	}

	const struct bt_data ad[] {
		BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR),
	};

	const struct bt_data sd[] {
		BT_DATA(BT_DATA_NAME_COMPLETE, m_config->Get().name,
			strlen(m_config->Get().name)),
	};

	result = bt_le_ext_adv_set_data(m_hub_adv, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
	if (result < 0) {
		LOG_ERR("Hub adv data set failed: %d!", result);
		return result;
	}

	// 30-second timeout (3000 × 10ms).
	struct bt_le_ext_adv_start_param start_param {
		.timeout = 3000,
		.num_events = 0,
	};

	result = bt_le_ext_adv_start(m_hub_adv, &start_param);
	if (result < 0) {
		LOG_ERR("Hub adv start failed: %d!", result);
		return result;
	}

	LOG_INF("Hub window advertising started (30s).");
	return 0;
}

int Ble::StopHubWindow()
{
	if (m_hub_adv == nullptr) {
		return 0;
	}

	bt_le_ext_adv_stop(m_hub_adv);
	bt_le_ext_adv_delete(m_hub_adv);
	m_hub_adv = nullptr;

	LOG_INF("Hub window advertising stopped.");
	return 0;
}
```

- [ ] **Step 3: Implement sensor data notification**

```cpp
int Ble::sendSensorData(struct bt_conn* conn)
{
	if (m_sensor_count == 0) {
		LOG_INF("No buffered readings to send.");
		return 0;
	}

	// Build notification payload: header (2 bytes) + readings (7 bytes each).
	// Header: reading_count (1), sample_interval (1).
	// Per reading: timestamp_offset (2), temp_cx100 (2), humidity_pctx100 (2), battery_soc (1).
	constexpr uint8_t M_READING_SIZE { 7 };
	constexpr uint8_t M_HEADER_SIZE { 2 };
	uint8_t payload[M_HEADER_SIZE + M_MAX_SENSOR_READINGS * M_READING_SIZE];

	payload[0] = m_sensor_count;
	payload[1] = 120; // Sample interval in seconds.

	for (uint8_t i { 0 }; i < m_sensor_count; i++) {
		uint8_t* p { &payload[M_HEADER_SIZE + i * M_READING_SIZE] };
		memcpy(p, &m_sensor_timestamps[i], sizeof(uint16_t));
		memcpy(p + 2, &m_sensor_readings[i].temp_cx100, sizeof(int16_t));
		memcpy(p + 4, &m_sensor_readings[i].humidity_pctx100, sizeof(uint16_t));
		p[6] = m_beacon_data.battery_soc;
	}

	uint16_t total_len { static_cast<uint16_t>(M_HEADER_SIZE + m_sensor_count * M_READING_SIZE) };

	int result { bt_gatt_notify_uuid(conn, BT_UUID_REPTOMON_SENSOR_DATA,
		nullptr, payload, total_len) };
	if (result < 0) {
		LOG_ERR("Sensor data notify failed: %d!", result);
		return result;
	}

	LOG_INF("Sensor data sent: %u readings, %u bytes.", m_sensor_count, total_len);
	return 0;
}
```

- [ ] **Step 4: Trigger sensor data send after successful auth**

In `authChallengeWrite`, after setting `m_authenticated = true`, add:

```cpp
	// Send buffered sensor data immediately after auth.
	int send_result { s_instance->sendSensorData(conn) };
	if (send_result < 0) {
		LOG_ERR("Sensor data send after auth failed: %d!", send_result);
	}
```

- [ ] **Step 5: Build**

Run: `west build -b thingy53/nrf5340/cpuapp -p auto`
Expected: Build succeeds.

- [ ] **Step 6: Flash and verify**

Run: `west flash`
Expected (with hub_mode=1 provisioned):
- RTT: `Hub window advertising started (30s).` every 15 minutes
- RTT: `Hub window advertising stopped.` after 30 seconds or connection
- When hub connects and writes auth challenge: `Auth challenge processed — response sent.` followed by `Sensor data sent: N readings, XX bytes.`
- Beacon (Set 1) continues uninterrupted during hub window

Verify dual advertising in nRF Connect:
- Non-connectable beacon visible continuously
- During hub window: second connectable entry appears alongside beacon

- [ ] **Step 7: Commit**

```bash
git add src/ble.hpp src/ble.cpp
git commit -m "feat: hub window — Advertising Set 2, buffered sensor data notification"
```

---

### Task 11: Final Integration & CLAUDE.md Update

**Files:**
- Modify: `CLAUDE.md` (update to reflect implemented architecture)
- No code changes — verification only

- [ ] **Step 1: Full system verification**

Flash the device and verify all operating modes:

1. **First boot (erase flash first):** `Not provisioned — entering setup mode.` → "Reptomon-Setup" in nRF Connect → write config → reboot
2. **Beacon-only mode (hub_mode=0):** Non-connectable advertising with sensor data, updates every 2 min. Verify in nRF Connect: manufacturer-specific data visible, 14 bytes.
3. **Hub mode (hub_mode=1):** Beacon + hub window every 15 min. Both advertising sets visible during window.
4. **Button press:** Stops beacon, enters setup mode, write new config, reboot into new mode.
5. **Config persistence:** Power cycle → device loads saved config, enters correct mode.

To erase flash and test first boot:
```bash
nrfjprog --eraseall && west flash
```

- [ ] **Step 2: Update CLAUDE.md**

Update `CLAUDE.md` to reflect the implemented architecture, removing the "Board Overlays Needed" section (now created) and updating the module table to include the Config module.

- [ ] **Step 3: Commit**

```bash
git add CLAUDE.md
git commit -m "docs: update CLAUDE.md to reflect implemented architecture"
```
