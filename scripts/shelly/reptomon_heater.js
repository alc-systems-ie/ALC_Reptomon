// reptomon_heater.js — Shelly Power Strip Gen4 thermostat for Reptomon.
//
// Listens for Reptomon BLE adverts, decodes the BTHome v2 service-data
// element (UUID 0xFCD2) to extract temperature and humidity, and toggles
// a designated socket against a hysteresis target. Edge-only relay
// writes prevent churn when a sample is repeated across adverts.
//
// Verified on:
//   Shelly Power Strip Gen4 (S4PL-00416EU), firmware 1.7.99.
//   Reptomon (Thingy:53), feature/reptomon-implementation branch.
//
// Setup once before first run:
//   - Web UI → Settings → Bluetooth → enable Bluetooth Low Energy.
//   - The line below also self-enables observer mode each time the
//     script starts, so re-flashing the device is forgiving.

Shelly.call("BLE.SetConfig", { config: { observer: { enable: true } } });

let CFG = {
  REPTOMON_MAC:   "d4:07:db:14:97:04",   // Thingy:53 BLE identity address
  HEATER_RELAY:   3,                      // socket index for the heater
  TARGET_C:       20.0,                   // basking-area target
  HYSTERESIS_C:   1.5,                    // off above target+H/2, on below target-H/2
  STALE_MS:       180 * 1000,             // 3 min: no fresh data → fail-safe OFF
  SCAN_DUR_MS:    BLE.Scanner.INFINITE_SCAN,
  SCAN_ACTIVE:    false,                  // passive — Reptomon broadcasts unsolicited
};

let BTHOME_UUID = "fcd2";
let lastPacketId = -1;
let lastSeenMs   = 0;
let heaterOn     = null;   // null = unknown; force a write on first decision

// --- BTHome v2 minimal decoder (handles IDs 0x00, 0x01, 0x02, 0x03) -----------
function decodeBTHome(svcData) {
  let bytes = [];
  for (let i = 0; i < svcData.length; i++) bytes.push(svcData.charCodeAt(i));

  if (bytes.length < 1) return null;
  if ((bytes[0] & 0xE0) !== 0x40) return null;   // BTHome v2, unencrypted

  let out = { tempC: null, humRh: null, packetId: null, battery: null };
  let i = 1;
  while (i < bytes.length) {
    let id = bytes[i++];
    if (id === 0x00 && i + 1 <= bytes.length) {
      out.packetId = bytes[i++];
    } else if (id === 0x01 && i + 1 <= bytes.length) {
      out.battery = bytes[i++];
    } else if (id === 0x02 && i + 2 <= bytes.length) {
      let raw = bytes[i] | (bytes[i+1] << 8);
      if (raw & 0x8000) raw -= 0x10000;
      out.tempC = raw / 100.0;
      i += 2;
    } else if (id === 0x03 && i + 2 <= bytes.length) {
      let raw = bytes[i] | (bytes[i+1] << 8);
      out.humRh = raw / 100.0;
      i += 2;
    } else {
      // Unknown id — without lengths we can't safely skip, so stop.
      break;
    }
  }
  return out;
}

// --- Relay control with edge-only writes -------------------------------------
function setHeater(on, reason) {
  if (heaterOn === on) return;
  heaterOn = on;
  print("[reptomon] heater -> " + (on ? "ON " : "OFF") + "  (" + reason + ")");
  Shelly.call("Switch.Set", { id: CFG.HEATER_RELAY, on: on });
}

// --- Scan callback -----------------------------------------------------------
function onScan(event, result) {
  if (event !== BLE.Scanner.SCAN_RESULT) return;
  if (!result || !result.addr) return;
  if (result.addr !== CFG.REPTOMON_MAC) return;
  if (!result.service_data) return;
  let sd = result.service_data[BTHOME_UUID];
  if (!sd) return;

  let m = decodeBTHome(sd);
  if (!m || m.tempC === null) return;

  if (m.packetId !== null && m.packetId === lastPacketId) return;
  lastPacketId = m.packetId;
  lastSeenMs   = Date.now();

  print("[reptomon] T=" + m.tempC.toFixed(2) + "C  RH=" +
        (m.humRh === null ? "?" : m.humRh.toFixed(1)) + "%  rssi=" + result.rssi);

  let upper = CFG.TARGET_C + CFG.HYSTERESIS_C / 2;
  let lower = CFG.TARGET_C - CFG.HYSTERESIS_C / 2;

  if (m.tempC >= upper)      setHeater(false, "above " + upper.toFixed(2));
  else if (m.tempC <= lower) setHeater(true,  "below " + lower.toFixed(2));
  // else: in deadband — leave heater as-is.
}

// --- Watchdog: no fresh data → fail safe OFF ---------------------------------
Timer.set(30 * 1000, true, function () {
  if (lastSeenMs === 0) return;   // never seen yet — let it warm up
  if (Date.now() - lastSeenMs > CFG.STALE_MS) {
    setHeater(false, "stale data > " + (CFG.STALE_MS / 1000) + "s");
  }
});

// --- Start scanner -----------------------------------------------------------
BLE.Scanner.Subscribe(onScan);
let started = BLE.Scanner.Start({
  duration_ms: CFG.SCAN_DUR_MS,
  active:      CFG.SCAN_ACTIVE,
  interval_ms: 320,
  window_ms:   100,
});
print("[reptomon] scanner started: " + JSON.stringify(started));
