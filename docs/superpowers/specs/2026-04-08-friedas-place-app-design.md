# Frieda's Place — Flutter App Design Specification

**Date:** 2026-04-08
**Status:** Draft
**Platform:** Flutter (iOS, Dart)
**Project location:** `/Users/andy/nordic/ncs/v3.2.4/alc_reptomon_app/`

## Overview

Frieda's Place is a minimal Flutter app for passively reading Reptomon BLE sensor beacons. It scans for nearby Reptomon devices, decodes the manufacturer-specific advertising payload, and displays temperature, humidity, battery, and signal strength on a dashboard. No login, no backend, no pairing — just open and see.

### Purpose

Allow reptile keepers to see live enclosure conditions on their phone by simply opening the app. The Reptomon device broadcasts continuously; the phone just listens.

## Screens

### Splash Screen

- **Duration:** 2-3 seconds, then auto-navigates to Dashboard
- **Background:** Dark jungle gradient (linear gradient from `#0d1f0d` through `#1a3a1a` to `#2d5a2d`)
- **Content:** Turtle-leaf logo (PNG asset, white rounded-square container with drop shadow) centred, "Frieda's" in italic light weight above "PLACE" in bold, green accent line below
- **Logo file:** `assets/logo.png` (provided by user, green turtle with leaf shell on transparent background)
- **No user interaction** — purely branding

### Dashboard Screen

- **Background:** Dark jungle green (`#1a2e1a`)
- **App bar:** None — full-screen immersive

#### States

**Scanning (no devices found):**
- Centred text "Scanning for devices..." with a subtle pulsing animation
- BLE scan runs continuously in the background

**Single device:**
- Full-screen dashboard with the device name at top ("Vivarium Left" or "Reptomon" default)
- "Last update: Xs ago" subtitle derived from `sampleAgeS` field

**Hero cards (stacked vertically, equal weight):**

| Card | Content | Format |
|------|---------|--------|
| Temperature | `tempCx100 / 100` (floor) | `28°C` — large white number, green label above |
| Humidity | `humidityPctx100 / 100` (floor) | `36%` — large white number, green label above |

Both cards: dark tile background (`#2a3e2a`), 14px rounded corners, 24px padding, 56px font size for the number, 13px uppercase green label.

**Status bar (two compact tiles, side by side):**

| Tile | Content |
|------|---------|
| Battery | `batterySoc` as percentage + progress bar (green fill on dark track) |
| Signal | RSSI in dBm from scan result + qualitative label (Strong/Good/Weak/Poor) |

RSSI thresholds: > -50 Strong, > -70 Good, > -85 Weak, else Poor.

**Multiple devices:**
- Scrollable `ListView` of device cards
- Each card is the same layout but slightly more compact (40px number font, 12px padding)
- Cards separated by 12px gap

#### Device Expiry

If a device's `lastSeen` timestamp is older than 10 seconds, remove it from the list. This handles the case where a Reptomon is taken out of range.

## BLE Integration

### Scanning

- Use `flutter_blue_plus` package
- Start scanning on Dashboard mount with `allowDuplicates: true` (need continuous updates)
- Filter scan results by manufacturer-specific data presence
- Stop scanning on Dashboard dispose

### Payload Parsing

The Reptomon advertising payload is 14 bytes of manufacturer-specific data (AD type 0xFF):

| Offset | Field | Type | Bytes |
|--------|-------|------|-------|
| 0 | company_id | uint16 LE | 2 |
| 2 | device_type | uint8 | 1 |
| 3 | fw_version | uint8 | 1 |
| 4 | temp_cx100 | int16 LE | 2 |
| 6 | humidity_pctx100 | uint16 LE | 2 |
| 8 | battery_soc | uint8 | 1 |
| 9 | battery_mv | uint16 LE | 2 |
| 11 | sample_age_s | uint8 | 1 |

**Total: 12 bytes payload + 2 bytes company ID = 14 bytes**

**Filter:** `company_id == 0xFFFF` and `device_type == 0x02`

**Parsing (Dart):**
```dart
final data = ByteData.sublistView(Uint8List.fromList(rawBytes));
final companyId = data.getUint16(0, Endian.little);
final deviceType = data.getUint8(2);
final fwVersion = data.getUint8(3);
final tempCx100 = data.getInt16(4, Endian.little);
final humidityPctx100 = data.getUint16(6, Endian.little);
final batterySoc = data.getUint8(8);
final batteryMv = data.getUint16(9, Endian.little);
final sampleAgeS = data.getUint8(11);
```

### Data Model

```dart
class ReptomonDevice {
  final String macAddress;
  final String name;        // from scan response (device name)
  final int deviceType;
  final int fwVersion;
  final int tempCx100;
  final int humidityPctx100;
  final int batterySoc;
  final int batteryMv;
  final int sampleAgeS;
  final int rssi;           // from ScanResult.rssi
  final DateTime lastSeen;

  int get tempC => tempCx100 ~/ 100;       // floor division
  int get humidityPct => humidityPctx100 ~/ 100;  // floor division
}
```

### State Management

A single `ReptomonScanner` class extending `ChangeNotifier`:

- Holds `Map<String, ReptomonDevice>` keyed by MAC address
- On each scan result: parse payload, update or insert device, notify listeners
- Periodic timer (1 second): remove devices with `lastSeen` older than 10 seconds, notify if list changed
- Exposed via `ChangeNotifierProvider` at app root

## Theme

### Colours

| Name | Hex | Usage |
|------|-----|-------|
| Background | `#1a2e1a` | Dashboard background |
| Tile | `#2a3e2a` | Card/tile background |
| Accent | `#4CAF50` | Labels, progress bars, accents |
| Label | `#81C784` | Uppercase section labels |
| Text Primary | `#FFFFFF` | Numbers, headings |
| Text Secondary | `#AAAAAA` | Units, subtitles |
| Text Muted | `#666666` | Timestamps, minor info |
| Gradient Start | `#0d1f0d` | Splash gradient |
| Gradient Mid | `#1a3a1a` | Splash gradient |
| Gradient End | `#2d5a2d` | Splash gradient |

### Typography

- **Numbers:** System font, weight 700, 56px (single device) / 40px (list)
- **Units:** System font, weight 400, 28px (single) / 20px (list), colour `#AAAAAA`
- **Labels:** System font, weight 400, 13px, uppercase, letter-spacing 1px, colour `#81C784`
- **Device name:** System font, weight 400, 16px, colour `#4CAF50`

## File Structure

```
alc_reptomon_app/
├── lib/
│   ├── main.dart                    # App entry, theme, routes
│   ├── models/
│   │   └── reptomon_device.dart     # ReptomonDevice data class
│   ├── services/
│   │   └── reptomon_scanner.dart    # BLE scanning + state (ChangeNotifier)
│   ├── screens/
│   │   ├── splash_screen.dart       # Logo + auto-navigate
│   │   └── dashboard_screen.dart    # Device list / single device view
│   └── widgets/
│       ├── device_card.dart         # Single device dashboard layout
│       ├── hero_gauge.dart          # Temperature or humidity hero card
│       └── status_tile.dart         # Battery or signal compact tile
├── assets/
│   └── logo.png                     # Turtle-leaf logo
├── pubspec.yaml
├── ios/                             # Xcode project (auto-generated)
└── android/                         # Gradle project (auto-generated)
```

## Dependencies

```yaml
dependencies:
  flutter:
    sdk: flutter
  flutter_blue_plus: ^1.35.0
  provider: ^6.1.0

dev_dependencies:
  flutter_test:
    sdk: flutter
```

## iOS Permissions

Add to `ios/Runner/Info.plist`:

```xml
<key>NSBluetoothAlwaysUsageDescription</key>
<string>Frieda's Place scans for nearby Reptomon sensors to display temperature and humidity.</string>
<key>NSBluetoothPeripheralUsageDescription</key>
<string>Frieda's Place scans for nearby Reptomon sensors to display temperature and humidity.</string>
```

## Out of Scope

- Android build/testing (works via flutter_blue_plus but not a priority)
- Device setup/provisioning (separate concern, future feature)
- Historical data or charts
- Push notifications or alerts
- User accounts or authentication
- Settings screen
