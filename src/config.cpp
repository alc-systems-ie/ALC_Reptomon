#include <string.h>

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
		LOG_INF("Config loaded: name=\"%s\", hub_mode=%d", cfg.name, static_cast<int>(cfg.hub_mode));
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
