#pragma once

#include <cstdint>

#include <zephyr/device.h>

namespace alc {

struct BatteryReading {
	uint8_t soc_pct;
	uint16_t voltage_mv;
};

class Battery
{
public:
	int Init();
	BatteryReading Read() const;

private:
	const struct device* m_fg { nullptr };
};

} // namespace alc
