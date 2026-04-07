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
