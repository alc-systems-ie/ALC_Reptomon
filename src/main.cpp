#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>

#include "climate.hpp"
#include "battery.hpp"
#include "ble.hpp"
#include "config.hpp"
#include "app.hpp"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

namespace {
const struct gpio_dt_spec s_button = GPIO_DT_SPEC_GET(DT_ALIAS(setup_button), gpios);
struct gpio_callback s_button_cb_data;
alc::App* s_app { nullptr };

void buttonCallback(const struct device* dev, struct gpio_callback* cb, uint32_t pins)
{
  if (s_app != nullptr) {
    s_app->OnButtonPress();
  }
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

  // Normal operation — App handles everything.
  alc::App app(config, climate, battery, ble);
  s_app = &app;

  result = app.Init();
  if (result < 0) {
    LOG_ERR("App init failed: %d!", result);
    return result;
  }

  app.Run(); // Never returns.
  return 0;
}
