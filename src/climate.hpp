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
