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
