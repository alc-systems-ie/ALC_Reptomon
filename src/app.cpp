#include <zephyr/kernel.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/logging/log.h>

#include "app.hpp"

LOG_MODULE_REGISTER(app, LOG_LEVEL_INF);

namespace alc {

App::App(Config& config, Climate& climate, Battery& battery, Ble& ble)
  : m_config(config)
  , m_climate(climate)
  , m_battery(battery)
  , m_ble(ble)
{
}

int App::Init()
{
  // Take initial readings.
  takeSample();
  m_latest_battery = m_battery.Read();

  int result { m_ble.StartBeacon() };
  if (result < 0) {
    LOG_ERR("Beacon start failed: %d!", result);
    return result;
  }

  m_ble.UpdateBeaconPayload(m_latest_climate, m_latest_battery);

  LOG_INF("App initialised — beacon active, hub_mode=%d",
    static_cast<int>(m_config.Get().hub_mode));
  return 0;
}

void App::Run()
{
  while (true) {
    k_sleep(K_SECONDS(M_TICK_INTERVAL_S));

    // Check button press.
    if (m_button_pressed) {
      m_button_pressed = false;
      enterSetupMode();
    }

    m_sample_elapsed_s += M_TICK_INTERVAL_S;
    m_hub_elapsed_s += M_TICK_INTERVAL_S;
    m_battery_elapsed_s += M_TICK_INTERVAL_S;

    // Increment sample age for beacon freshness indicator.
    if (m_sample_age_s < 255) {
      m_sample_age_s++;
      m_ble.UpdateSampleAge(m_sample_age_s);
    }

    // Hub window timeout — non-blocking 1s tick.
    if (m_hub_window_active) {
      m_hub_window_elapsed_s++;
      if (m_hub_window_elapsed_s >= M_HUB_WINDOW_DURATION_S) {
        m_ble.StopHubWindow();
        m_reading_count = 0;
        m_hub_window_active = false;
        LOG_INF("Hub window closed.");
      }
      continue; // Skip other timing during hub window.
    }

    // Climate sample every 2 minutes.
    if (m_sample_elapsed_s >= M_SAMPLE_INTERVAL_S) {
      m_sample_elapsed_s = 0;
      takeSample();
      m_ble.UpdateBeaconPayload(m_latest_climate, m_latest_battery);

      if (m_config.Get().hub_mode) {
        bufferReading();
      }
    }

    // Battery read every 6 hours.
    if (m_battery_elapsed_s >= M_BATTERY_INTERVAL_S) {
      m_battery_elapsed_s = 0;
      m_latest_battery = m_battery.Read();
      m_ble.UpdateBeaconPayload(m_latest_climate, m_latest_battery);
    }

    // Hub window every 15 minutes (only if hub mode enabled).
    if (m_config.Get().hub_mode && m_hub_elapsed_s >= M_HUB_WINDOW_INTERVAL_S) {
      m_hub_elapsed_s = 0;
      LOG_INF("Hub window — starting connectable advertising.");
      m_ble.SetSensorBuffer(m_reading_buffer, m_reading_timestamps,
        m_reading_count);
      m_ble.StartHubWindow();
      m_hub_window_active = true;
      m_hub_window_elapsed_s = 0;
    }
  }
}

void App::OnButtonPress()
{
  m_button_pressed = true;
}

void App::takeSample()
{
  m_latest_climate = m_climate.Read();
  m_sample_age_s = 0;
}

void App::bufferReading()
{
  if (m_reading_count >= M_MAX_BUFFERED_READINGS) {
    // Shift buffer — drop oldest reading.
    for (uint8_t i { 0 }; i < M_MAX_BUFFERED_READINGS - 1; i++) {
      m_reading_buffer[i] = m_reading_buffer[i + 1];
    }
    m_reading_count = M_MAX_BUFFERED_READINGS - 1;
    // Recalculate timestamps relative to first entry.
    uint16_t base { m_reading_timestamps[1] };
    for (uint8_t i { 0 }; i < m_reading_count; i++) {
      m_reading_timestamps[i] = m_reading_timestamps[i + 1] - base;
    }
  }

  m_reading_buffer[m_reading_count] = m_latest_climate;
  m_reading_timestamps[m_reading_count] = static_cast<uint16_t>(m_buffer_time_s);
  m_reading_count++;
  m_buffer_time_s += M_SAMPLE_INTERVAL_S;
}

void App::enterSetupMode()
{
  LOG_INF("Entering setup mode.");
  m_ble.StopHubWindow();
  m_hub_window_active = false;
  m_ble.StopBeacon();
  m_ble.StartSetupMode();

  // Wait until disconnect triggers reboot (handled in BLE disconnect callback).
  while (true) {
    k_sleep(K_FOREVER);
  }
}

} // namespace alc
