#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>

#include "climate.hpp"
#include "battery.hpp"
#include "ble.hpp"
#include "config.hpp"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

namespace {
const struct gpio_dt_spec s_button = GPIO_DT_SPEC_GET(DT_ALIAS(setup_button), gpios);
struct gpio_callback s_button_cb_data;
volatile bool s_button_pressed { false };

void buttonCallback(const struct device* dev, struct gpio_callback* cb, uint32_t pins)
{
  s_button_pressed = true;
}

int initButton()
{
  if (!gpio_is_ready_dt(&s_button)) {
    LOG_ERR("Button GPIO not ready!");
    return -ENODEV;
  }

  int result { gpio_pin_configure_dt(&s_button, GPIO_INPUT) };
  if (result < 0) {
    LOG_ERR("Button configure failed: %d!", result);
    return result;
  }

  result = gpio_pin_interrupt_configure_dt(&s_button, GPIO_INT_EDGE_TO_ACTIVE);
  if (result < 0) {
    LOG_ERR("Button interrupt configure failed: %d!", result);
    return result;
  }

  gpio_init_callback(&s_button_cb_data, buttonCallback, BIT(s_button.pin));
  gpio_add_callback(s_button.port, &s_button_cb_data);

  return 0;
}
} // namespace

int main()
{
  LOG_INF("Reptomon v0.1.0 boot.");

  // Init config first — determines mode.
  alc::Config config;
  int result { config.Init() };
  if (result < 0) {
    LOG_ERR("Config init failed: %d!", result);
    return result;
  }

  result = initButton();
  if (result < 0) {
    LOG_ERR("Button init failed: %d!", result);
    return result;
  }

  // Init hardware modules.
  alc::Climate climate;
  result = climate.Init();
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

  alc::Ble ble;
  result = ble.Init();
  if (result < 0) {
    LOG_ERR("BLE init failed: %d!", result);
    return result;
  }

  ble.SetConfig(&config);

  // First boot → setup mode.
  if (!config.IsProvisioned()) {
    LOG_INF("Not provisioned — entering setup mode.");
    ble.StartSetupMode();
    while (true) {
      k_sleep(K_FOREVER);
    }
  }

  // Normal operation — start beacon.
  alc::ClimateReading cr { climate.Read() };
  alc::BatteryReading br { battery.Read() };

  result = ble.StartBeacon();
  if (result < 0) {
    LOG_ERR("Beacon start failed: %d!", result);
    return result;
  }

  result = ble.UpdateBeaconPayload(cr, br);
  if (result < 0) {
    LOG_ERR("Beacon payload update failed: %d!", result);
  }

  LOG_INF("Normal mode — beacon active, hub_mode=%d", config.Get().hub_mode);

  while (true) {
    // Check for button press → enter setup mode.
    if (s_button_pressed) {
      s_button_pressed = false;
      LOG_INF("Button pressed — entering setup mode.");
      ble.StopBeacon();
      ble.StartSetupMode();

      while (true) {
        k_sleep(K_FOREVER);
      }
    }

    k_sleep(K_SECONDS(120));
    cr = climate.Read();
    result = ble.UpdateBeaconPayload(cr, br);
    if (result < 0) {
      LOG_ERR("Beacon payload update failed: %d!", result);
    }
  }

  return 0;
}
