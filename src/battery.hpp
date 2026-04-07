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
