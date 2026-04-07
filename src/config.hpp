#pragma once

#include <cstdint>

#include <zephyr/settings/settings.h>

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

	// Settings callbacks — public for C struct initialisation.
	static int settingsSet(const char* key, size_t len,
		settings_read_cb read_cb, void* cb_arg);
	static int settingsCommit();

private:
	DeviceConfig m_config {};
	bool m_provisioned { false };

	static Config* s_instance;
};

} // namespace alc
