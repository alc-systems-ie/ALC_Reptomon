#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "climate.hpp"
#include "battery.hpp"
#include "ble.hpp"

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

  // Take initial reading and start beacon.
  alc::ClimateReading cr { climate.Read() };
  alc::BatteryReading br { battery.Read() };

  result = ble.StartBeacon();
  if (result < 0) {
    LOG_ERR("Beacon start failed: %d!", result);
    return result;
  }

  ble.UpdateBeaconPayload(cr, br);

  // Temporary: update every 2 minutes.
  while (true) {
    k_sleep(K_SECONDS(120));
    cr = climate.Read();
    ble.UpdateBeaconPayload(cr, br);
  }

  return 0;
}
