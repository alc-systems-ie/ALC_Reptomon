#pragma once

#include "climate.hpp"
#include "battery.hpp"
#include "ble.hpp"
#include "config.hpp"

namespace alc {

class App
{
public:
  App(Config& config, Climate& climate, Battery& battery, Ble& ble);

  int Init();
  [[noreturn]] void Run();
  void OnButtonPress();

private:
  Config& m_config;
  Climate& m_climate;
  Battery& m_battery;
  Ble& m_ble;

  ClimateReading m_latest_climate {};
  BatteryReading m_latest_battery {};

  // Hub mode reading buffer (up to 8 readings between hub windows).
  static constexpr uint8_t M_MAX_BUFFERED_READINGS { 8 };
  ClimateReading m_reading_buffer[M_MAX_BUFFERED_READINGS] {};
  uint8_t m_reading_count { 0 };
  uint16_t m_reading_timestamps[M_MAX_BUFFERED_READINGS] {};

  volatile bool m_button_pressed { false };

  // Timing counters (seconds).
  uint32_t m_sample_elapsed_s { 0 };
  uint32_t m_hub_elapsed_s { 0 };
  uint32_t m_battery_elapsed_s { 0 };
  uint8_t m_sample_age_s { 0 };
  uint32_t m_buffer_time_s { 0 };

  // Hub window state.
  bool m_hub_window_active { false };
  uint8_t m_hub_window_elapsed_s { 0 };
  static constexpr uint8_t M_HUB_WINDOW_DURATION_S { 30 };

  static constexpr uint32_t M_SAMPLE_INTERVAL_S { 120 };
  static constexpr uint32_t M_HUB_WINDOW_INTERVAL_S { 900 };
  static constexpr uint32_t M_BATTERY_INTERVAL_S { 21600 };
  static constexpr uint32_t M_TICK_INTERVAL_S { 1 };

  void takeSample();
  void bufferReading();
  void enterSetupMode();
};

} // namespace alc
