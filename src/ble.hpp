#pragma once

#include <cstdint>

#include <zephyr/bluetooth/bluetooth.h>

#include "climate.hpp"
#include "battery.hpp"

namespace alc {

// Advertising payload — manufacturer-specific data.
struct __packed BeaconPayload {
  uint16_t company_id;
  uint8_t device_type;
  uint8_t fw_version;
  int16_t temp_cx100;
  uint16_t humidity_pctx100;
  uint8_t battery_soc;
  uint16_t battery_mv;
  uint8_t sample_age_s;
};

class Ble
{
public:
  int Init();
  int StartBeacon();
  int StopBeacon();
  int UpdateBeaconPayload(const ClimateReading& climate, const BatteryReading& battery);

private:
  struct bt_le_ext_adv* m_beacon_adv { nullptr };
  BeaconPayload m_beacon_data {};

  int createBeaconAdv();
  int updateAdvData();
};

} // namespace alc
