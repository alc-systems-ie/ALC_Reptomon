#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gap.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/reboot.h>

#include <psa/crypto.h>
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

// BTHome v2 service data UUID (assigned by Bluetooth SIG).
constexpr uint16_t M_BTHOME_UUID { 0xFCD2 };

// BTHome v2 device-info byte: bits 5-7 = version (010 = v2),
// bit 2 = trigger-based (0 = regular), bit 0 = encryption (0 = unencrypted).
constexpr uint8_t M_BTHOME_DEVICE_INFO { 0x40 };

// BTHome object IDs — emitted in ascending order per BTHome v2 spec.
constexpr uint8_t M_BTHOME_TEMP_ID { 0x02 };
constexpr uint8_t M_BTHOME_HUM_ID { 0x03 };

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

  // Log the BLE identity address so the user can match it from a central
  // (e.g. a Shelly script's MAC filter). iOS apps cannot see the real
  // address — Apple anonymises it at the CoreBluetooth layer.
  bt_addr_le_t addr {};
  size_t count { 1 };
  bt_id_get(&addr, &count);
  char addr_str[BT_ADDR_LE_STR_LEN];
  bt_addr_le_to_str(&addr, addr_str, sizeof(addr_str));
  LOG_INF("BLE address: %s", addr_str);

  LOG_INF("BLE initialised.");
  return 0;
}

int Ble::createBeaconAdv()
{
  struct bt_le_adv_param param {
    .id = BT_ID_DEFAULT,
    .sid = 0,
    .secondary_max_skip = 0,
    .options = BT_LE_ADV_OPT_USE_IDENTITY,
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
    BT_DATA(BT_DATA_SVC_DATA16,
      reinterpret_cast<const uint8_t*>(&m_bthome_data),
      sizeof(m_bthome_data)),
  };

  // Use user-configured name if available, otherwise Kconfig default.
  const char* name { (m_config != nullptr) ? m_config->Get().name : CONFIG_BT_DEVICE_NAME };
  uint8_t name_len { static_cast<uint8_t>(strlen(name)) };

  const struct bt_data sd[] {
    BT_DATA(BT_DATA_NAME_COMPLETE, name, name_len),
  };

  int result { bt_le_ext_adv_set_data(m_beacon_adv, ad, ARRAY_SIZE(ad),
    sd, ARRAY_SIZE(sd)) };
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

  // BTHome static fields — UUID, device info byte, object IDs.
  m_bthome_data.uuid = sys_cpu_to_le16(M_BTHOME_UUID);
  m_bthome_data.device_info = M_BTHOME_DEVICE_INFO;
  m_bthome_data.temp_id = M_BTHOME_TEMP_ID;
  m_bthome_data.hum_id = M_BTHOME_HUM_ID;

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

  // Mirror temp + humidity into the BTHome payload. Same scale (×0.01) and
  // little-endian on-wire — direct copy.
  m_bthome_data.temp_cx100 = climate.temp_cx100;
  m_bthome_data.humidity_pctx100 = climate.humidity_pctx100;

  return updateAdvData();
}

int Ble::UpdateSampleAge(uint8_t age_s)
{
  m_beacon_data.sample_age_s = age_s;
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
    cfg.name, static_cast<int>(cfg.hub_mode));

  return len;
}

int Ble::StartSetupMode()
{
  // Stop beacon if running.
  int result { StopBeacon() };
  if (result < 0) {
    return result;
  }

  // Create connectable advertising set for setup.
  // Use legacy PDU (no BT_LE_ADV_OPT_EXT_ADV) for maximum phone compatibility.
  struct bt_le_adv_param param {
    .id = BT_ID_DEFAULT,
    .sid = 1,
    .secondary_max_skip = 0,
    .options = BT_LE_ADV_OPT_CONN | BT_LE_ADV_OPT_USE_IDENTITY,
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
  struct bt_le_adv_param param {
    .id = BT_ID_DEFAULT,
    .sid = 2,
    .secondary_max_skip = 0,
    .options = BT_LE_ADV_OPT_CONN | BT_LE_ADV_OPT_EXT_ADV | BT_LE_ADV_OPT_USE_IDENTITY,
    .interval_min = BT_GAP_ADV_FAST_INT_MIN_2,
    .interval_max = BT_GAP_ADV_FAST_INT_MAX_2,
    .peer = nullptr,
  };

  int result { bt_le_ext_adv_create(&param, nullptr, &m_hub_adv) };
  if (result < 0) {
    LOG_ERR("Hub adv create failed: %d!", result);
    return result;
  }

  static const uint8_t M_FLAGS[] { BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR };
  const struct bt_data ad[] {
    BT_DATA(BT_DATA_FLAGS, M_FLAGS, sizeof(M_FLAGS)),
  };

  // Use device name from config in scan response.
  const struct bt_data sd[] {
    BT_DATA(BT_DATA_NAME_COMPLETE, m_config->Get().name,
      static_cast<uint8_t>(strlen(m_config->Get().name))),
  };

  result = bt_le_ext_adv_set_data(m_hub_adv, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
  if (result < 0) {
    LOG_ERR("Hub adv data set failed: %d!", result);
    return result;
  }

  // 30-second timeout (3000 × 10ms).
  struct bt_le_ext_adv_start_param start_param {
    .timeout = 3000,
    .num_events = 0,
  };

  result = bt_le_ext_adv_start(m_hub_adv, &start_param);
  if (result < 0) {
    LOG_ERR("Hub adv start failed: %d!", result);
    return result;
  }

  LOG_INF("Hub window advertising started (30s).");
  return 0;
}

int Ble::StopHubWindow()
{
  if (m_hub_adv == nullptr) {
    return 0;
  }

  bt_le_ext_adv_stop(m_hub_adv);
  bt_le_ext_adv_delete(m_hub_adv);
  m_hub_adv = nullptr;

  LOG_INF("Hub window advertising stopped.");
  return 0;
}

void Ble::SetSensorBuffer(const ClimateReading* readings,
  const uint16_t* timestamps, uint8_t count)
{
  m_sensor_count = (count > M_MAX_SENSOR_READINGS) ? M_MAX_SENSOR_READINGS : count;
  memcpy(m_sensor_readings, readings, m_sensor_count * sizeof(ClimateReading));
  memcpy(m_sensor_timestamps, timestamps, m_sensor_count * sizeof(uint16_t));
}

void Ble::ResetAuthState()
{
  if (m_hub_conn != nullptr) {
    bt_conn_unref(m_hub_conn);
    m_hub_conn = nullptr;
  }
  m_authenticated = false;
}

ssize_t Ble::authChallengeWrite(struct bt_conn* conn,
  const struct bt_gatt_attr* attr, const void* buf,
  uint16_t len, uint16_t offset, uint8_t flags)
{
  if (s_instance == nullptr || s_instance->m_config == nullptr) {
    return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
  }

  constexpr uint16_t M_CHALLENGE_LEN { 32 };
  if (len != M_CHALLENGE_LEN) {
    LOG_ERR("Auth challenge: bad length %u, expected %u!", len, M_CHALLENGE_LEN);
    return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
  }

  const uint8_t* challenge { static_cast<const uint8_t*>(buf) };
  const DeviceConfig& cfg { s_instance->m_config->Get() };

  // Initialise PSA Crypto (idempotent).
  psa_status_t status { psa_crypto_init() };
  if (status != PSA_SUCCESS) {
    LOG_ERR("PSA crypto init failed: %d!", static_cast<int>(status));
    return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
  }

  // Import hub key as PSA HMAC key.
  psa_key_attributes_t key_attr = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_usage_flags(&key_attr, PSA_KEY_USAGE_SIGN_MESSAGE);
  psa_set_key_algorithm(&key_attr, PSA_ALG_HMAC(PSA_ALG_SHA_256));
  psa_set_key_type(&key_attr, PSA_KEY_TYPE_HMAC);
  psa_set_key_bits(&key_attr, 256);

  psa_key_id_t key_id;
  status = psa_import_key(&key_attr, cfg.hub_key, sizeof(cfg.hub_key), &key_id);
  if (status != PSA_SUCCESS) {
    LOG_ERR("PSA key import failed: %d!", static_cast<int>(status));
    return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
  }

  // Compute HMAC-SHA256 over the challenge.
  uint8_t hmac[32];
  size_t hmac_len;
  status = psa_mac_compute(key_id, PSA_ALG_HMAC(PSA_ALG_SHA_256),
    challenge, M_CHALLENGE_LEN, hmac, sizeof(hmac), &hmac_len);

  psa_destroy_key(key_id);

  if (status != PSA_SUCCESS) {
    LOG_ERR("HMAC compute failed: %d!", static_cast<int>(status));
    return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
  }

  // Build auth response: HMAC (32) + device name (16) + device type (1) = 49 bytes.
  constexpr uint8_t M_AUTH_RESPONSE_LEN { 49 };
  uint8_t response[M_AUTH_RESPONSE_LEN];
  memcpy(response, hmac, 32);
  memcpy(response + 32, cfg.name, 16);
  response[48] = M_DEVICE_TYPE_REPTOMON;

  // Send auth response notification.
  int result { bt_gatt_notify_uuid(conn, BT_UUID_REPTOMON_AUTH_RESPONSE,
    nullptr, response, sizeof(response)) };
  if (result < 0) {
    LOG_ERR("Auth response notify failed: %d!", result);
    return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
  }

  // Mark as authenticated and store connection reference.
  s_instance->m_authenticated = true;
  s_instance->m_hub_conn = bt_conn_ref(conn);

  LOG_INF("Hub authenticated, sending sensor data.");

  // Push buffered sensor readings.
  s_instance->sendSensorData(conn);

  return len;
}

int Ble::sendSensorData(struct bt_conn* conn)
{
  // Header: reading_count (u8) + sample_interval (u8) = 2 bytes.
  // Per reading: timestamp_offset (u16) + temp_cx100 (i16) + humidity_pctx100 (u16) + battery_soc (u8) = 7 bytes.
  constexpr uint8_t M_HEADER_LEN { 2 };
  constexpr uint8_t M_READING_LEN { 7 };
  constexpr uint8_t M_SAMPLE_INTERVAL_SECS { 120 };

  uint8_t payload[M_HEADER_LEN + M_READING_LEN * M_MAX_SENSOR_READINGS];
  uint16_t total_len { static_cast<uint16_t>(M_HEADER_LEN + M_READING_LEN * m_sensor_count) };

  // Header.
  payload[0] = m_sensor_count;
  payload[1] = M_SAMPLE_INTERVAL_SECS;

  // Per-reading data.
  for (uint8_t i { 0 }; i < m_sensor_count; ++i) {
    uint16_t pos { static_cast<uint16_t>(M_HEADER_LEN + i * M_READING_LEN) };

    memcpy(&payload[pos], &m_sensor_timestamps[i], sizeof(uint16_t));
    memcpy(&payload[pos + 2], &m_sensor_readings[i].temp_cx100, sizeof(int16_t));
    memcpy(&payload[pos + 4], &m_sensor_readings[i].humidity_pctx100, sizeof(uint16_t));
    payload[pos + 6] = m_beacon_data.battery_soc;
  }

  int result { bt_gatt_notify_uuid(conn, BT_UUID_REPTOMON_SENSOR_DATA,
    nullptr, payload, total_len) };
  if (result < 0) {
    LOG_ERR("Sensor data notify failed: %d!", result);
    return result;
  }

  LOG_INF("Sensor data sent: %u readings, %u bytes.", m_sensor_count, total_len);
  return 0;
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

  // Reset auth state.
  alc::Ble* instance { alc::Ble::GetInstance() };
  if (instance != nullptr) {
    instance->ResetAuthState();
  }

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

static ssize_t reptomon_auth_challenge_write(struct bt_conn* conn,
  const struct bt_gatt_attr* attr, const void* buf,
  uint16_t len, uint16_t offset, uint8_t flags)
{
  return alc::Ble::authChallengeWrite(conn, attr, buf, len, offset, flags);
}

// Static UUID instances to avoid C++ compound-literal temporary issues.
static struct bt_uuid_128 reptomon_svc_uuid = BT_UUID_INIT_128(BT_UUID_REPTOMON_SVC_VAL);
static struct bt_uuid_128 reptomon_config_uuid = BT_UUID_INIT_128(BT_UUID_REPTOMON_CONFIG_VAL);
static struct bt_uuid_128 reptomon_auth_challenge_uuid = BT_UUID_INIT_128(BT_UUID_REPTOMON_AUTH_CHALLENGE_VAL);
static struct bt_uuid_128 reptomon_auth_response_uuid = BT_UUID_INIT_128(BT_UUID_REPTOMON_AUTH_RESPONSE_VAL);
static struct bt_uuid_128 reptomon_sensor_data_uuid = BT_UUID_INIT_128(BT_UUID_REPTOMON_SENSOR_DATA_VAL);

BT_GATT_SERVICE_DEFINE(reptomon_svc,
  BT_GATT_PRIMARY_SERVICE((const struct bt_uuid*)&reptomon_svc_uuid),
  BT_GATT_CHARACTERISTIC((const struct bt_uuid*)&reptomon_config_uuid,
    BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
    BT_GATT_PERM_READ | BT_GATT_PERM_WRITE,
    reptomon_config_read, reptomon_config_write, nullptr),
  BT_GATT_CHARACTERISTIC((const struct bt_uuid*)&reptomon_auth_challenge_uuid,
    BT_GATT_CHRC_WRITE,
    BT_GATT_PERM_WRITE,
    nullptr, reptomon_auth_challenge_write, nullptr),
  BT_GATT_CHARACTERISTIC((const struct bt_uuid*)&reptomon_auth_response_uuid,
    BT_GATT_CHRC_NOTIFY,
    BT_GATT_PERM_NONE,
    nullptr, nullptr, nullptr),
  BT_GATT_CCC(nullptr, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
  BT_GATT_CHARACTERISTIC((const struct bt_uuid*)&reptomon_sensor_data_uuid,
    BT_GATT_CHRC_NOTIFY,
    BT_GATT_PERM_NONE,
    nullptr, nullptr, nullptr),
  BT_GATT_CCC(nullptr, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
);

} // extern "C"
