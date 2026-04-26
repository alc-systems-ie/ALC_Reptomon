#pragma once

#include <cstdint>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>

#include "climate.hpp"
#include "battery.hpp"
#include "config.hpp"

namespace alc {

// Reptomon GATT service UUIDs (128-bit custom base).
#define BT_UUID_REPTOMON_SVC_VAL \
  BT_UUID_128_ENCODE(0x4a1c0000, 0x7265, 0x7074, 0x6f6e, 0x000000000000ULL)
#define BT_UUID_REPTOMON_SVC     BT_UUID_DECLARE_128(BT_UUID_REPTOMON_SVC_VAL)

#define BT_UUID_REPTOMON_CONFIG_VAL \
  BT_UUID_128_ENCODE(0x4a1c0001, 0x7265, 0x7074, 0x6f6e, 0x000000000000ULL)
#define BT_UUID_REPTOMON_CONFIG  BT_UUID_DECLARE_128(BT_UUID_REPTOMON_CONFIG_VAL)

#define BT_UUID_REPTOMON_AUTH_CHALLENGE_VAL \
  BT_UUID_128_ENCODE(0x4a1c0002, 0x7265, 0x7074, 0x6f6e, 0x000000000000ULL)
#define BT_UUID_REPTOMON_AUTH_CHALLENGE BT_UUID_DECLARE_128(BT_UUID_REPTOMON_AUTH_CHALLENGE_VAL)

#define BT_UUID_REPTOMON_AUTH_RESPONSE_VAL \
  BT_UUID_128_ENCODE(0x4a1c0003, 0x7265, 0x7074, 0x6f6e, 0x000000000000ULL)
#define BT_UUID_REPTOMON_AUTH_RESPONSE BT_UUID_DECLARE_128(BT_UUID_REPTOMON_AUTH_RESPONSE_VAL)

#define BT_UUID_REPTOMON_SENSOR_DATA_VAL \
  BT_UUID_128_ENCODE(0x4a1c0004, 0x7265, 0x7074, 0x6f6e, 0x000000000000ULL)
#define BT_UUID_REPTOMON_SENSOR_DATA BT_UUID_DECLARE_128(BT_UUID_REPTOMON_SENSOR_DATA_VAL)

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

// BTHome v2 service data (UUID 0xFCD2). Carries temperature and humidity for
// off-the-shelf BTHome receivers (e.g. Shelly Plug Strip Gen2+ thermostat
// scripts, Home Assistant). Object IDs are emitted in ascending order as
// required by the BTHome v2 unencrypted payload format.
struct __packed BTHomePayload {
  uint16_t uuid;             // 0xFCD2, little-endian
  uint8_t  device_info;      // 0x40 = v2, unencrypted, regular trigger
  uint8_t  temp_id;          // 0x02
  int16_t  temp_cx100;       // signed, ×0.01 °C
  uint8_t  hum_id;           // 0x03
  uint16_t humidity_pctx100; // unsigned, ×0.01 %
};

class Ble
{
public:
  int Init();
  int StartBeacon();
  int StopBeacon();
  int UpdateBeaconPayload(const ClimateReading& climate, const BatteryReading& battery);
  int UpdateSampleAge(uint8_t age_s);

  void SetConfig(Config* config) { m_config = config; }
  int StartSetupMode();
  int StopSetupMode();
  bool IsInSetupMode() const { return m_in_setup_mode; }

  int StartHubWindow();
  int StopHubWindow();
  void SetSensorBuffer(const ClimateReading* readings,
    const uint16_t* timestamps, uint8_t count);

  static Ble* GetInstance() { return s_instance; }

  void ResetAuthState();

  // GATT callbacks — public for C linkage wrappers.
  static ssize_t configRead(struct bt_conn* conn,
    const struct bt_gatt_attr* attr, void* buf,
    uint16_t len, uint16_t offset);
  static ssize_t configWrite(struct bt_conn* conn,
    const struct bt_gatt_attr* attr, const void* buf,
    uint16_t len, uint16_t offset, uint8_t flags);

  // Auth callback — public for C linkage wrapper.
  static ssize_t authChallengeWrite(struct bt_conn* conn,
    const struct bt_gatt_attr* attr, const void* buf,
    uint16_t len, uint16_t offset, uint8_t flags);

private:
  struct bt_le_ext_adv* m_beacon_adv { nullptr };
  BeaconPayload m_beacon_data {};
  BTHomePayload m_bthome_data {};
  Config* m_config { nullptr };
  struct bt_le_ext_adv* m_setup_adv { nullptr };
  bool m_in_setup_mode { false };

  // Auth state.
  struct bt_conn* m_hub_conn { nullptr };
  bool m_authenticated { false };

  // Hub window.
  struct bt_le_ext_adv* m_hub_adv { nullptr };
  static constexpr uint8_t M_MAX_SENSOR_READINGS { 8 };
  ClimateReading m_sensor_readings[M_MAX_SENSOR_READINGS] {};
  uint16_t m_sensor_timestamps[M_MAX_SENSOR_READINGS] {};
  uint8_t m_sensor_count { 0 };

  static Ble* s_instance;

  int createBeaconAdv();
  int updateAdvData();
  int sendSensorData(struct bt_conn* conn);
};

} // namespace alc
