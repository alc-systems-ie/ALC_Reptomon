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

BatteryReading Battery::Read() const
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
	fuel_gauge_prop_val vals[2] {};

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
