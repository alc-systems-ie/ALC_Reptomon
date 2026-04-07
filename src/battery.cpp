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
