#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gap.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/reboot.h>

#include <string.h>

#include "ble.hpp"

LOG_MODULE_REGISTER(ble, LOG_LEVEL_INF);

namespace alc {

Ble* Ble::s_instance { nullptr };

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
const struct bt_data M_SCAN_RESPONSE[] {
  BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};

// Config characteristic payload — packed for BLE transfer.
struct __packed ConfigPayload {
  char name[16];
  uint8_t hub_mode;
};

// Setup mode advertising name.
constexpr char M_SETUP_ADV_NAME[] { "Reptomon-Setup" };

// Setup mode scan response.
const struct bt_data M_SETUP_SCAN_RESPONSE[] {
  BT_DATA(BT_DATA_NAME_COMPLETE, M_SETUP_ADV_NAME, sizeof(M_SETUP_ADV_NAME) - 1),
};
} // namespace

int Ble::Init()
{
  s_instance = this;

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
  static const uint8_t M_FLAGS[] { BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR };

  const struct bt_data ad[] {
    BT_DATA(BT_DATA_FLAGS, M_FLAGS, sizeof(M_FLAGS)),
    BT_DATA(BT_DATA_MANUFACTURER_DATA,
      reinterpret_cast<const uint8_t*>(&m_beacon_data),
      sizeof(m_beacon_data)),
  };

  int result { bt_le_ext_adv_set_data(m_beacon_adv, ad, ARRAY_SIZE(ad),
    M_SCAN_RESPONSE, ARRAY_SIZE(M_SCAN_RESPONSE)) };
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

ssize_t Ble::configRead(struct bt_conn* conn,
  const struct bt_gatt_attr* attr, void* buf,
  uint16_t len, uint16_t offset)
{
  if (s_instance == nullptr || s_instance->m_config == nullptr) {
    return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
  }

  const DeviceConfig& cfg { s_instance->m_config->Get() };

  ConfigPayload payload {};
  memcpy(payload.name, cfg.name, sizeof(payload.name));
  payload.hub_mode = cfg.hub_mode ? 1 : 0;

  return bt_gatt_attr_read(conn, attr, buf, len, offset,
    &payload, sizeof(payload));
}

ssize_t Ble::configWrite(struct bt_conn* conn,
  const struct bt_gatt_attr* attr, const void* buf,
  uint16_t len, uint16_t offset, uint8_t flags)
{
  if (s_instance == nullptr || s_instance->m_config == nullptr) {
    return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
  }

  if (len != sizeof(ConfigPayload)) {
    LOG_ERR("Config write: bad length %u, expected %u!", len,
      static_cast<unsigned>(sizeof(ConfigPayload)));
    return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
  }

  const auto* payload { static_cast<const ConfigPayload*>(buf) };

  DeviceConfig& cfg { s_instance->m_config->GetMutable() };
  memcpy(cfg.name, payload->name, sizeof(cfg.name));
  // Ensure null termination.
  cfg.name[sizeof(cfg.name) - 1] = '\0';
  cfg.hub_mode = (payload->hub_mode != 0);

  int result { s_instance->m_config->Save() };
  if (result < 0) {
    LOG_ERR("Config save after BLE write failed: %d!", result);
    return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
  }

  LOG_INF("Config updated via BLE: name=\"%s\", hub_mode=%d",
    cfg.name, cfg.hub_mode);

  return len;
}

int Ble::StartSetupMode()
{
  // Stop beacon if running.
  int result { StopBeacon() };
  if (result < 0) {
    return result;
  }

  // Create connectable extended advertising set for setup.
  struct bt_le_adv_param param {
    .id = BT_ID_DEFAULT,
    .sid = 1,
    .secondary_max_skip = 0,
    .options = BT_LE_ADV_OPT_CONN | BT_LE_ADV_OPT_EXT_ADV
      | BT_LE_ADV_OPT_USE_IDENTITY,
    .interval_min = BT_GAP_ADV_FAST_INT_MIN_2,
    .interval_max = BT_GAP_ADV_FAST_INT_MAX_2,
    .peer = nullptr,
  };

  result = bt_le_ext_adv_create(&param, nullptr, &m_setup_adv);
  if (result < 0) {
    LOG_ERR("Setup adv create failed: %d!", result);
    return result;
  }

  // Set advertising and scan response data.
  static const uint8_t M_FLAGS[] { BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR };
  const struct bt_data ad[] {
    BT_DATA(BT_DATA_FLAGS, M_FLAGS, sizeof(M_FLAGS)),
  };

  result = bt_le_ext_adv_set_data(m_setup_adv, ad, ARRAY_SIZE(ad),
    M_SETUP_SCAN_RESPONSE, ARRAY_SIZE(M_SETUP_SCAN_RESPONSE));
  if (result < 0) {
    LOG_ERR("Setup adv data set failed: %d!", result);
    return result;
  }

  // Start advertising with no timeout.
  struct bt_le_ext_adv_start_param start_param {
    .timeout = 0,
    .num_events = 0,
  };

  result = bt_le_ext_adv_start(m_setup_adv, &start_param);
  if (result < 0) {
    LOG_ERR("Setup adv start failed: %d!", result);
    return result;
  }

  m_in_setup_mode = true;
  LOG_INF("Setup mode advertising started.");
  return 0;
}

int Ble::StopSetupMode()
{
  if (m_setup_adv == nullptr) {
    m_in_setup_mode = false;
    return 0;
  }

  int result { bt_le_ext_adv_stop(m_setup_adv) };
  if (result < 0) {
    LOG_ERR("Setup adv stop failed: %d!", result);
    return result;
  }

  result = bt_le_ext_adv_delete(m_setup_adv);
  if (result < 0) {
    LOG_ERR("Setup adv delete failed: %d!", result);
    return result;
  }

  m_setup_adv = nullptr;
  m_in_setup_mode = false;
  LOG_INF("Setup mode advertising stopped.");
  return 0;
}

int Ble::StartHubWindow()
{
  LOG_INF("Hub window start (stub).");
  return 0;
}

int Ble::StopHubWindow()
{
  LOG_INF("Hub window stop (stub).");
  return 0;
}

void Ble::SetSensorBuffer(const ClimateReading* readings,
  const uint16_t* timestamps, uint8_t count)
{
  LOG_INF("Sensor buffer set: %u readings (stub).", count);
}

} // namespace alc

// Connection callbacks and GATT service — must have C linkage for linker sections.
extern "C" {

static void reptomon_on_connected(struct bt_conn* conn, uint8_t err)
{
  if (err) {
    LOG_ERR("Connection failed: %u!", err);
    return;
  }
  LOG_INF("BLE connected.");
}

static void reptomon_on_disconnected(struct bt_conn* conn, uint8_t reason)
{
  LOG_INF("BLE disconnected (reason %u).", reason);

  alc::Ble* instance { alc::Ble::GetInstance() };
  if (instance != nullptr && instance->IsInSetupMode()) {
    LOG_INF("Rebooting after setup mode disconnect.");
    sys_reboot(SYS_REBOOT_COLD);
  }
}

BT_CONN_CB_DEFINE(reptomon_conn_cb) = {
  .connected = reptomon_on_connected,
  .disconnected = reptomon_on_disconnected,
};

static ssize_t reptomon_config_read(struct bt_conn* conn,
  const struct bt_gatt_attr* attr, void* buf,
  uint16_t len, uint16_t offset)
{
  return alc::Ble::configRead(conn, attr, buf, len, offset);
}

static ssize_t reptomon_config_write(struct bt_conn* conn,
  const struct bt_gatt_attr* attr, const void* buf,
  uint16_t len, uint16_t offset, uint8_t flags)
{
  return alc::Ble::configWrite(conn, attr, buf, len, offset, flags);
}

// Static UUID instances to avoid C++ compound-literal temporary issues.
static struct bt_uuid_128 reptomon_svc_uuid = BT_UUID_INIT_128(BT_UUID_REPTOMON_SVC_VAL);
static struct bt_uuid_128 reptomon_config_uuid = BT_UUID_INIT_128(BT_UUID_REPTOMON_CONFIG_VAL);

BT_GATT_SERVICE_DEFINE(reptomon_svc,
  BT_GATT_PRIMARY_SERVICE((const struct bt_uuid*)&reptomon_svc_uuid),
  BT_GATT_CHARACTERISTIC((const struct bt_uuid*)&reptomon_config_uuid,
    BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
    BT_GATT_PERM_READ | BT_GATT_PERM_WRITE,
    reptomon_config_read, reptomon_config_write, nullptr),
);

} // extern "C"
