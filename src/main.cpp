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
