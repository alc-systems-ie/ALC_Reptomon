#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gap.h>
#include <zephyr/logging/log.h>

#include "ble.hpp"

LOG_MODULE_REGISTER(ble, LOG_LEVEL_INF);

namespace alc {

namespace {
// ALC company ID — use 0xFFFF (test ID) until SIG registration.
constexpr uint16_t M_ALC_COMPANY_ID { 0xFFFF };

// Device type identifier for Reptomon.
constexpr uint8_t M_DEVICE_TYPE_REPTOMON { 0x02 };

// Firmware version: major in high nibble, minor in low nibble.
constexpr uint8_t M_FW_VERSION { 0x01 }; // v0.1

// Beacon advertising interval: 1 second (1600 × 0.625ms).
constexpr uint32_t M_BEACON_ADV_INTERVAL { 1600 };

// Scan response: device name.
const struct bt_data s_scan_response[] {
  BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};
} // namespace

int Ble::Init()
{
  int result { bt_enable(nullptr) };
  if (result < 0) {
    LOG_ERR("BLE enable failed: %d!", result);
    return result;
  }

  LOG_INF("BLE initialised.");
  return 0;
}

int Ble::createBeaconAdv()
{
  struct bt_le_adv_param param {
    .id = BT_ID_DEFAULT,
    .sid = 0,
    .secondary_max_skip = 0,
    .options = BT_LE_ADV_OPT_EXT_ADV | BT_LE_ADV_OPT_USE_IDENTITY,
    .interval_min = M_BEACON_ADV_INTERVAL,
    .interval_max = M_BEACON_ADV_INTERVAL,
    .peer = nullptr,
  };

  int result { bt_le_ext_adv_create(&param, nullptr, &m_beacon_adv) };
  if (result < 0) {
    LOG_ERR("Beacon adv create failed: %d!", result);
    return result;
  }

  return 0;
}

int Ble::updateAdvData()
{
  static const uint8_t s_flags[] { BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR };

  const struct bt_data ad[] {
    BT_DATA(BT_DATA_FLAGS, s_flags, sizeof(s_flags)),
    BT_DATA(BT_DATA_MANUFACTURER_DATA,
      reinterpret_cast<const uint8_t*>(&m_beacon_data),
      sizeof(m_beacon_data)),
  };

  int result { bt_le_ext_adv_set_data(m_beacon_adv, ad, ARRAY_SIZE(ad),
    s_scan_response, ARRAY_SIZE(s_scan_response)) };
  if (result < 0) {
    LOG_ERR("Beacon adv data set failed: %d!", result);
    return result;
  }

  return 0;
}

int Ble::StartBeacon()
{
  int result { createBeaconAdv() };
  if (result < 0) {
    return result;
  }

  // Initialise payload with static fields.
  m_beacon_data.company_id = M_ALC_COMPANY_ID;
  m_beacon_data.device_type = M_DEVICE_TYPE_REPTOMON;
  m_beacon_data.fw_version = M_FW_VERSION;
  m_beacon_data.sample_age_s = 0;

  result = updateAdvData();
  if (result < 0) {
    return result;
  }

  struct bt_le_ext_adv_start_param start_param {
    .timeout = 0,
    .num_events = 0,
  };

  result = bt_le_ext_adv_start(m_beacon_adv, &start_param);
  if (result < 0) {
    LOG_ERR("Beacon adv start failed: %d!", result);
    return result;
  }

  LOG_INF("Beacon advertising started.");
  return 0;
}

int Ble::StopBeacon()
{
  if (m_beacon_adv == nullptr) {
    return 0;
  }

  int result { bt_le_ext_adv_stop(m_beacon_adv) };
  if (result < 0) {
    LOG_ERR("Beacon adv stop failed: %d!", result);
    return result;
  }

  result = bt_le_ext_adv_delete(m_beacon_adv);
  if (result < 0) {
    LOG_ERR("Beacon adv delete failed: %d!", result);
    return result;
  }

  m_beacon_adv = nullptr;
  LOG_INF("Beacon advertising stopped.");
  return 0;
}

int Ble::UpdateBeaconPayload(const ClimateReading& climate, const BatteryReading& battery)
{
  m_beacon_data.temp_cx100 = climate.temp_cx100;
  m_beacon_data.humidity_pctx100 = climate.humidity_pctx100;
  m_beacon_data.battery_soc = battery.soc_pct;
  m_beacon_data.battery_mv = battery.voltage_mv;
  m_beacon_data.sample_age_s = 0;

  return updateAdvData();
}

} // namespace alc
