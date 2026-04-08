# Frieda's Place Flutter App Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a two-screen Flutter app that passively scans for Reptomon BLE beacons and displays decoded temperature, humidity, battery, and signal data on a jungle-themed dashboard.

**Architecture:** Splash screen auto-navigates to a dashboard. `ReptomonScanner` (ChangeNotifier) wraps `flutter_blue_plus` for continuous BLE scanning, parses the 14-byte manufacturer-specific payload, and exposes a map of nearby devices. Three reusable widgets (`DeviceCard`, `HeroGauge`, `StatusTile`) compose the dashboard layout.

**Tech Stack:** Flutter 3.x, Dart, flutter_blue_plus, provider, iOS

**Spec:** `docs/superpowers/specs/2026-04-08-friedas-place-app-design.md`

**Testing approach:** Unit tests for payload parsing. Widget tests for UI components. Integration testing on physical iPhone with Reptomon beacon.

---

## File Structure

| File | Responsibility | Created In |
|------|---------------|------------|
| `pubspec.yaml` | Dependencies, assets | Task 1 |
| `lib/main.dart` | App entry, theme, provider, routes | Task 2 |
| `lib/models/reptomon_device.dart` | Data class + payload parser | Task 3 |
| `test/models/reptomon_device_test.dart` | Unit tests for parsing | Task 3 |
| `lib/services/reptomon_scanner.dart` | BLE scan + state management | Task 4 |
| `lib/widgets/hero_gauge.dart` | Temperature/humidity hero card | Task 5 |
| `lib/widgets/status_tile.dart` | Battery/signal compact tile | Task 5 |
| `lib/widgets/device_card.dart` | Composed device dashboard | Task 5 |
| `lib/screens/splash_screen.dart` | Logo + auto-navigate | Task 6 |
| `lib/screens/dashboard_screen.dart` | Device list / scanning state | Task 7 |
| `assets/logo.png` | Turtle-leaf logo | Task 1 |
| `ios/Runner/Info.plist` | BLE permission strings | Task 8 |

---

### Task 1: Project Scaffolding

**Files:**
- Create: Flutter project at `/Users/andy/nordic/ncs/v3.2.4/alc_reptomon_app/`
- Modify: `pubspec.yaml`
- Create: `assets/logo.png`

- [ ] **Step 1: Create Flutter project**

```bash
cd /Users/andy/nordic/ncs/v3.2.4
flutter create --org ie.alcsystems --project-name friedas_place alc_reptomon_app
```

- [ ] **Step 2: Copy logo asset**

```bash
mkdir -p /Users/andy/nordic/ncs/v3.2.4/alc_reptomon_app/assets
cp "/Users/andy/Desktop/Bildschirmfoto 2026-04-08 um 09.04.47.png" /Users/andy/nordic/ncs/v3.2.4/alc_reptomon_app/assets/logo.png
```

- [ ] **Step 3: Update pubspec.yaml**

Replace the generated `pubspec.yaml` with:

```yaml
name: friedas_place
description: Reptomon BLE sensor beacon viewer for reptile enclosures.
publish_to: 'none'
version: 0.1.0+1

environment:
  sdk: ^3.0.0

dependencies:
  flutter:
    sdk: flutter
  flutter_blue_plus: ^1.35.0
  provider: ^6.1.0

dev_dependencies:
  flutter_test:
    sdk: flutter

flutter:
  uses-material-design: true
  assets:
    - assets/logo.png
```

- [ ] **Step 4: Get dependencies**

```bash
cd /Users/andy/nordic/ncs/v3.2.4/alc_reptomon_app
flutter pub get
```

Expected: Dependencies resolve successfully.

- [ ] **Step 5: Verify build**

```bash
flutter build ios --debug --no-codesign
```

Expected: Build succeeds (ignoring codesign for now).

- [ ] **Step 6: Init git and commit**

```bash
cd /Users/andy/nordic/ncs/v3.2.4/alc_reptomon_app
git init
git add -A
git commit -m "feat: project scaffolding — Flutter project with dependencies"
```

---

### Task 2: App Entry and Theme

**Files:**
- Create: `lib/main.dart`

- [ ] **Step 1: Write main.dart**

```dart
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:provider/provider.dart';

import 'services/reptomon_scanner.dart';
import 'screens/splash_screen.dart';
import 'screens/dashboard_screen.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  SystemChrome.setSystemUIOverlayStyle(
    const SystemUiOverlayStyle(
      statusBarColor: Colors.transparent,
      statusBarIconBrightness: Brightness.light,
    ),
  );
  runApp(const FriedasPlaceApp());
}

class FriedasPlaceApp extends StatelessWidget {
  const FriedasPlaceApp({super.key});

  @override
  Widget build(BuildContext context) {
    return ChangeNotifierProvider(
      create: (_) => ReptomonScanner(),
      child: MaterialApp(
        title: "Frieda's Place",
        debugShowCheckedModeBanner: false,
        theme: ThemeData(
          scaffoldBackgroundColor: const Color(0xFF1A2E1A),
          colorScheme: const ColorScheme.dark(
            primary: Color(0xFF4CAF50),
            surface: Color(0xFF2A3E2A),
          ),
          fontFamily: '.SF Pro Display',
        ),
        initialRoute: '/',
        routes: {
          '/': (_) => const SplashScreen(),
          '/dashboard': (_) => const DashboardScreen(),
        },
      ),
    );
  }
}
```

Note: `SplashScreen`, `DashboardScreen`, and `ReptomonScanner` don't exist yet. Create placeholder files so the build passes:

- [ ] **Step 2: Create placeholder screens**

`lib/screens/splash_screen.dart`:
```dart
import 'package:flutter/material.dart';

class SplashScreen extends StatelessWidget {
  const SplashScreen({super.key});

  @override
  Widget build(BuildContext context) {
    return const Scaffold(
      body: Center(child: Text('Splash', style: TextStyle(color: Colors.white))),
    );
  }
}
```

`lib/screens/dashboard_screen.dart`:
```dart
import 'package:flutter/material.dart';

class DashboardScreen extends StatelessWidget {
  const DashboardScreen({super.key});

  @override
  Widget build(BuildContext context) {
    return const Scaffold(
      body: Center(child: Text('Dashboard', style: TextStyle(color: Colors.white))),
    );
  }
}
```

- [ ] **Step 3: Create placeholder scanner service**

`lib/services/reptomon_scanner.dart`:
```dart
import 'package:flutter/foundation.dart';

class ReptomonScanner extends ChangeNotifier {
  // Placeholder — implemented in Task 4.
}
```

- [ ] **Step 4: Create directory structure**

```bash
mkdir -p lib/models lib/services lib/screens lib/widgets
```

- [ ] **Step 5: Build and verify**

```bash
flutter build ios --debug --no-codesign
```

Expected: Build succeeds.

- [ ] **Step 6: Commit**

```bash
git add -A
git commit -m "feat: app entry with theme, routes, and provider setup"
```

---

### Task 3: Data Model and Payload Parser

**Files:**
- Create: `lib/models/reptomon_device.dart`
- Create: `test/models/reptomon_device_test.dart`

- [ ] **Step 1: Write the test**

`test/models/reptomon_device_test.dart`:

```dart
import 'dart:typed_data';
import 'package:flutter_test/flutter_test.dart';
import 'package:friedas_place/models/reptomon_device.dart';

void main() {
  group('ReptomonDevice.tryParse', () {
    test('parses valid 12-byte payload correctly', () {
      // company_id: 0xFFFF, device_type: 0x02, fw_version: 0x01
      // temp_cx100: 2834 (0x0B12), humidity_pctx100: 3673 (0x0E59)
      // battery_soc: 85, battery_mv: 2950 (0x0B86), sample_age_s: 5
      final bytes = Uint8List.fromList([
        0xFF, 0xFF, // company_id LE
        0x02,       // device_type
        0x01,       // fw_version
        0x12, 0x0B, // temp_cx100 = 2834 LE
        0x59, 0x0E, // humidity_pctx100 = 3673 LE
        85,         // battery_soc
        0x86, 0x0B, // battery_mv = 2950 LE
        5,          // sample_age_s
      ]);

      final device = ReptomonDevice.tryParse(
        rawBytes: bytes,
        macAddress: 'AA:BB:CC:DD:EE:FF',
        name: 'Vivarium',
        rssi: -42,
      );

      expect(device, isNotNull);
      expect(device!.deviceType, 0x02);
      expect(device.fwVersion, 0x01);
      expect(device.tempCx100, 2834);
      expect(device.humidityPctx100, 3673);
      expect(device.batterySoc, 85);
      expect(device.batteryMv, 2950);
      expect(device.sampleAgeS, 5);
      expect(device.rssi, -42);
      expect(device.name, 'Vivarium');
      expect(device.tempC, 28);       // 2834 ~/ 100
      expect(device.humidityPct, 36); // 3673 ~/ 100
    });

    test('returns null for wrong company_id', () {
      final bytes = Uint8List.fromList([
        0x00, 0x01, // wrong company_id
        0x02, 0x01, 0x12, 0x0B, 0x59, 0x0E, 85, 0x86, 0x0B, 5,
      ]);

      final device = ReptomonDevice.tryParse(
        rawBytes: bytes,
        macAddress: 'AA:BB:CC:DD:EE:FF',
        name: 'Test',
        rssi: -50,
      );

      expect(device, isNull);
    });

    test('returns null for wrong device_type', () {
      final bytes = Uint8List.fromList([
        0xFF, 0xFF,
        0x99,       // wrong device_type
        0x01, 0x12, 0x0B, 0x59, 0x0E, 85, 0x86, 0x0B, 5,
      ]);

      final device = ReptomonDevice.tryParse(
        rawBytes: bytes,
        macAddress: 'AA:BB:CC:DD:EE:FF',
        name: 'Test',
        rssi: -50,
      );

      expect(device, isNull);
    });

    test('returns null for short payload', () {
      final bytes = Uint8List.fromList([0xFF, 0xFF, 0x02]);

      final device = ReptomonDevice.tryParse(
        rawBytes: bytes,
        macAddress: 'AA:BB:CC:DD:EE:FF',
        name: 'Test',
        rssi: -50,
      );

      expect(device, isNull);
    });

    test('handles negative temperature', () {
      // temp_cx100: -500 (0xFE0C in LE = 0x0C, 0xFE)
      final bytes = Uint8List.fromList([
        0xFF, 0xFF, 0x02, 0x01,
        0x0C, 0xFE, // temp_cx100 = -500 LE
        0x59, 0x0E, 85, 0x86, 0x0B, 5,
      ]);

      final device = ReptomonDevice.tryParse(
        rawBytes: bytes,
        macAddress: 'AA:BB:CC:DD:EE:FF',
        name: 'Test',
        rssi: -50,
      );

      expect(device, isNotNull);
      expect(device!.tempCx100, -500);
      expect(device.tempC, -5);
    });

    test('signalQuality returns correct labels', () {
      expect(ReptomonDevice.signalQuality(-42), 'Strong');
      expect(ReptomonDevice.signalQuality(-50), 'Strong');
      expect(ReptomonDevice.signalQuality(-51), 'Good');
      expect(ReptomonDevice.signalQuality(-70), 'Good');
      expect(ReptomonDevice.signalQuality(-71), 'Weak');
      expect(ReptomonDevice.signalQuality(-85), 'Weak');
      expect(ReptomonDevice.signalQuality(-86), 'Poor');
    });
  });
}
```

- [ ] **Step 2: Run tests to verify they fail**

```bash
cd /Users/andy/nordic/ncs/v3.2.4/alc_reptomon_app
flutter test test/models/reptomon_device_test.dart
```

Expected: FAIL — `reptomon_device.dart` doesn't exist yet.

- [ ] **Step 3: Write ReptomonDevice**

`lib/models/reptomon_device.dart`:

```dart
import 'dart:typed_data';

class ReptomonDevice {
  final String macAddress;
  final String name;
  final int deviceType;
  final int fwVersion;
  final int tempCx100;
  final int humidityPctx100;
  final int batterySoc;
  final int batteryMv;
  final int sampleAgeS;
  final int rssi;
  final DateTime lastSeen;

  ReptomonDevice({
    required this.macAddress,
    required this.name,
    required this.deviceType,
    required this.fwVersion,
    required this.tempCx100,
    required this.humidityPctx100,
    required this.batterySoc,
    required this.batteryMv,
    required this.sampleAgeS,
    required this.rssi,
    DateTime? lastSeen,
  }) : lastSeen = lastSeen ?? DateTime.now();

  int get tempC => tempCx100 ~/ 100;
  int get humidityPct => humidityPctx100 ~/ 100;

  static const int _companyId = 0xFFFF;
  static const int _deviceTypeReptomon = 0x02;
  static const int _payloadLength = 12;

  static String signalQuality(int rssi) {
    if (rssi > -50) return 'Strong';
    if (rssi > -70) return 'Good';
    if (rssi > -85) return 'Weak';
    return 'Poor';
  }

  /// Parse a Reptomon device from raw manufacturer-specific BLE data.
  /// Returns null if the data is not a valid Reptomon payload.
  static ReptomonDevice? tryParse({
    required Uint8List rawBytes,
    required String macAddress,
    required String name,
    required int rssi,
  }) {
    if (rawBytes.length < _payloadLength) return null;

    final data = ByteData.sublistView(rawBytes);
    final companyId = data.getUint16(0, Endian.little);
    if (companyId != _companyId) return null;

    final deviceType = data.getUint8(2);
    if (deviceType != _deviceTypeReptomon) return null;

    return ReptomonDevice(
      macAddress: macAddress,
      name: name,
      deviceType: deviceType,
      fwVersion: data.getUint8(3),
      tempCx100: data.getInt16(4, Endian.little),
      humidityPctx100: data.getUint16(6, Endian.little),
      batterySoc: data.getUint8(8),
      batteryMv: data.getUint16(9, Endian.little),
      sampleAgeS: data.getUint8(11),
      rssi: rssi,
    );
  }
}
```

- [ ] **Step 4: Run tests to verify they pass**

```bash
flutter test test/models/reptomon_device_test.dart
```

Expected: All 6 tests pass.

- [ ] **Step 5: Commit**

```bash
git add lib/models/reptomon_device.dart test/models/reptomon_device_test.dart
git commit -m "feat: ReptomonDevice data model with payload parser and tests"
```

---

### Task 4: BLE Scanner Service

**Files:**
- Modify: `lib/services/reptomon_scanner.dart`

- [ ] **Step 1: Implement ReptomonScanner**

Replace the placeholder `lib/services/reptomon_scanner.dart`:

```dart
import 'dart:async';

import 'package:flutter/foundation.dart';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';

import '../models/reptomon_device.dart';

class ReptomonScanner extends ChangeNotifier {
  final Map<String, ReptomonDevice> _devices = {};
  StreamSubscription<List<ScanResult>>? _scanSubscription;
  Timer? _expiryTimer;
  bool _isScanning = false;

  static const Duration _expiryDuration = Duration(seconds: 10);
  static const Duration _expiryCheckInterval = Duration(seconds: 1);

  List<ReptomonDevice> get devices => _devices.values.toList();
  bool get isScanning => _isScanning;

  void startScan() {
    if (_isScanning) return;

    _isScanning = true;
    _scanSubscription = FlutterBluePlus.onScanResults.listen(_onScanResults);

    FlutterBluePlus.startScan(
      withMsd: [MsdFilter(0xFFFF)],
      continuousUpdates: true,
      androidScanMode: AndroidScanMode.lowLatency,
    );

    _expiryTimer = Timer.periodic(_expiryCheckInterval, (_) => _removeExpired());
    notifyListeners();
  }

  void stopScan() {
    if (!_isScanning) return;

    FlutterBluePlus.stopScan();
    _scanSubscription?.cancel();
    _scanSubscription = null;
    _expiryTimer?.cancel();
    _expiryTimer = null;
    _isScanning = false;
    notifyListeners();
  }

  void _onScanResults(List<ScanResult> results) {
    bool changed = false;

    for (final result in results) {
      final msd = result.advertisementData.manufacturerData;
      if (msd.isEmpty) continue;

      // flutter_blue_plus returns msd as Map<int, List<int>> keyed by company ID.
      final entry = msd.entries.first;
      // Reconstruct full payload: company_id (2 bytes LE) + data.
      final companyId = entry.key;
      final rawData = entry.value;

      final fullPayload = Uint8List(2 + rawData.length);
      fullPayload[0] = companyId & 0xFF;
      fullPayload[1] = (companyId >> 8) & 0xFF;
      fullPayload.setRange(2, 2 + rawData.length, rawData);

      final device = ReptomonDevice.tryParse(
        rawBytes: fullPayload,
        macAddress: result.device.remoteId.str,
        name: result.advertisementData.advName.isNotEmpty
            ? result.advertisementData.advName
            : 'Reptomon',
        rssi: result.rssi,
      );

      if (device != null) {
        _devices[device.macAddress] = device;
        changed = true;
      }
    }

    if (changed) notifyListeners();
  }

  void _removeExpired() {
    final now = DateTime.now();
    final before = _devices.length;
    _devices.removeWhere(
      (_, device) => now.difference(device.lastSeen) > _expiryDuration,
    );
    if (_devices.length != before) notifyListeners();
  }

  @override
  void dispose() {
    stopScan();
    super.dispose();
  }
}
```

- [ ] **Step 2: Add dart:typed_data import to scanner**

The `Uint8List` usage requires `dart:typed_data`. Add to the imports at the top:

```dart
import 'dart:typed_data';
```

- [ ] **Step 3: Build and verify**

```bash
flutter build ios --debug --no-codesign
```

Expected: Build succeeds.

- [ ] **Step 4: Commit**

```bash
git add lib/services/reptomon_scanner.dart
git commit -m "feat: ReptomonScanner — BLE scanning with payload parsing and device expiry"
```

---

### Task 5: Dashboard Widgets

**Files:**
- Create: `lib/widgets/hero_gauge.dart`
- Create: `lib/widgets/status_tile.dart`
- Create: `lib/widgets/device_card.dart`

- [ ] **Step 1: Write HeroGauge widget**

`lib/widgets/hero_gauge.dart`:

```dart
import 'package:flutter/material.dart';

class HeroGauge extends StatelessWidget {
  final String label;
  final String value;
  final String unit;
  final bool compact;

  const HeroGauge({
    super.key,
    required this.label,
    required this.value,
    required this.unit,
    this.compact = false,
  });

  @override
  Widget build(BuildContext context) {
    final numberSize = compact ? 40.0 : 56.0;
    final unitSize = compact ? 20.0 : 28.0;
    final padding = compact ? 12.0 : 24.0;

    return Container(
      width: double.infinity,
      padding: EdgeInsets.all(padding),
      decoration: BoxDecoration(
        color: const Color(0xFF2A3E2A),
        borderRadius: BorderRadius.circular(14),
      ),
      child: Column(
        children: [
          Text(
            label,
            style: const TextStyle(
              fontSize: 13,
              color: Color(0xFF81C784),
              fontWeight: FontWeight.w400,
              letterSpacing: 1,
            ),
          ),
          const SizedBox(height: 8),
          Row(
            mainAxisAlignment: MainAxisAlignment.center,
            crossAxisAlignment: CrossAxisAlignment.baseline,
            textBaseline: TextBaseline.alphabetic,
            children: [
              Text(
                value,
                style: TextStyle(
                  fontSize: numberSize,
                  fontWeight: FontWeight.w700,
                  color: Colors.white,
                  height: 1,
                ),
              ),
              Text(
                unit,
                style: TextStyle(
                  fontSize: unitSize,
                  fontWeight: FontWeight.w400,
                  color: const Color(0xFFAAAAAA),
                ),
              ),
            ],
          ),
        ],
      ),
    );
  }
}
```

- [ ] **Step 2: Write StatusTile widget**

`lib/widgets/status_tile.dart`:

```dart
import 'package:flutter/material.dart';

class StatusTile extends StatelessWidget {
  final String label;
  final String value;
  final String? subtitle;
  final double? progressValue; // 0.0 to 1.0, null = no progress bar

  const StatusTile({
    super.key,
    required this.label,
    required this.value,
    this.subtitle,
    this.progressValue,
  });

  @override
  Widget build(BuildContext context) {
    return Expanded(
      child: Container(
        padding: const EdgeInsets.all(12),
        decoration: BoxDecoration(
          color: const Color(0xFF2A3E2A),
          borderRadius: BorderRadius.circular(10),
        ),
        child: Column(
          children: [
            Text(
              label,
              style: const TextStyle(
                fontSize: 11,
                color: Color(0xFF81C784),
                fontWeight: FontWeight.w400,
                letterSpacing: 1,
              ),
            ),
            const SizedBox(height: 4),
            Text(
              value,
              style: const TextStyle(
                fontSize: 18,
                fontWeight: FontWeight.w600,
                color: Colors.white,
              ),
            ),
            if (progressValue != null) ...[
              const SizedBox(height: 6),
              FractionallySizedBox(
                widthFactor: 0.7,
                child: ClipRRect(
                  borderRadius: BorderRadius.circular(3),
                  child: LinearProgressIndicator(
                    value: progressValue!,
                    minHeight: 5,
                    backgroundColor: const Color(0xFF444444),
                    valueColor: const AlwaysStoppedAnimation<Color>(
                      Color(0xFF4CAF50),
                    ),
                  ),
                ),
              ),
            ],
            if (subtitle != null) ...[
              const SizedBox(height: 4),
              Text(
                subtitle!,
                style: const TextStyle(
                  fontSize: 10,
                  color: Color(0xFF666666),
                ),
              ),
            ],
          ],
        ),
      ),
    );
  }
}
```

- [ ] **Step 3: Write DeviceCard widget**

`lib/widgets/device_card.dart`:

```dart
import 'package:flutter/material.dart';

import '../models/reptomon_device.dart';
import 'hero_gauge.dart';
import 'status_tile.dart';

class DeviceCard extends StatelessWidget {
  final ReptomonDevice device;
  final bool compact;

  const DeviceCard({
    super.key,
    required this.device,
    this.compact = false,
  });

  @override
  Widget build(BuildContext context) {
    final gap = compact ? 10.0 : 14.0;

    return Padding(
      padding: EdgeInsets.symmetric(horizontal: compact ? 12 : 24),
      child: Column(
        children: [
          // Device name and last update.
          Text(
            device.name,
            style: const TextStyle(
              fontSize: 16,
              color: Color(0xFF4CAF50),
            ),
          ),
          const SizedBox(height: 4),
          Text(
            'Last update: ${device.sampleAgeS}s ago',
            style: const TextStyle(
              fontSize: 11,
              color: Color(0xFF666666),
            ),
          ),
          SizedBox(height: compact ? 12 : 20),

          // Temperature hero.
          HeroGauge(
            label: 'TEMPERATURE',
            value: '${device.tempC}',
            unit: '°C',
            compact: compact,
          ),
          SizedBox(height: gap),

          // Humidity hero.
          HeroGauge(
            label: 'HUMIDITY',
            value: '${device.humidityPct}',
            unit: '%',
            compact: compact,
          ),
          SizedBox(height: gap),

          // Status bar: battery + signal.
          Row(
            children: [
              StatusTile(
                label: 'BATTERY',
                value: '${device.batterySoc}%',
                progressValue: device.batterySoc / 100.0,
              ),
              SizedBox(width: gap),
              StatusTile(
                label: 'SIGNAL',
                value: '${device.rssi} dBm',
                subtitle: ReptomonDevice.signalQuality(device.rssi),
              ),
            ],
          ),
        ],
      ),
    );
  }
}
```

- [ ] **Step 4: Build and verify**

```bash
flutter build ios --debug --no-codesign
```

Expected: Build succeeds.

- [ ] **Step 5: Commit**

```bash
git add lib/widgets/
git commit -m "feat: dashboard widgets — HeroGauge, StatusTile, DeviceCard"
```

---

### Task 6: Splash Screen

**Files:**
- Modify: `lib/screens/splash_screen.dart`

- [ ] **Step 1: Implement SplashScreen**

Replace the placeholder `lib/screens/splash_screen.dart`:

```dart
import 'dart:async';

import 'package:flutter/material.dart';

class SplashScreen extends StatefulWidget {
  const SplashScreen({super.key});

  @override
  State<SplashScreen> createState() => _SplashScreenState();
}

class _SplashScreenState extends State<SplashScreen> {
  @override
  void initState() {
    super.initState();
    Timer(const Duration(milliseconds: 2500), () {
      if (mounted) {
        Navigator.of(context).pushReplacementNamed('/dashboard');
      }
    });
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      body: Container(
        decoration: const BoxDecoration(
          gradient: LinearGradient(
            begin: Alignment.topLeft,
            end: Alignment.bottomRight,
            colors: [
              Color(0xFF0D1F0D),
              Color(0xFF1A3A1A),
              Color(0xFF2D5A2D),
              Color(0xFF1A3A1A),
            ],
            stops: [0.0, 0.4, 0.7, 1.0],
          ),
        ),
        child: Center(
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              // Logo in white rounded container.
              Container(
                width: 140,
                height: 140,
                decoration: BoxDecoration(
                  color: Colors.white.withValues(alpha: 0.95),
                  borderRadius: BorderRadius.circular(32),
                  boxShadow: [
                    BoxShadow(
                      color: Colors.black.withValues(alpha: 0.3),
                      blurRadius: 32,
                      offset: const Offset(0, 8),
                    ),
                  ],
                ),
                child: Padding(
                  padding: const EdgeInsets.all(20),
                  child: Image.asset('assets/logo.png'),
                ),
              ),
              const SizedBox(height: 28),

              // App name.
              const Text(
                "Frieda's",
                style: TextStyle(
                  fontSize: 32,
                  fontWeight: FontWeight.w300,
                  fontStyle: FontStyle.italic,
                  color: Colors.white,
                  letterSpacing: 3,
                ),
              ),
              const Text(
                'PLACE',
                style: TextStyle(
                  fontSize: 38,
                  fontWeight: FontWeight.w700,
                  color: Colors.white,
                  letterSpacing: 4,
                ),
              ),

              // Green accent line.
              const SizedBox(height: 16),
              Container(
                width: 50,
                height: 2,
                decoration: BoxDecoration(
                  color: const Color(0xFF5BAE4C),
                  borderRadius: BorderRadius.circular(1),
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }
}
```

- [ ] **Step 2: Build and verify**

```bash
flutter build ios --debug --no-codesign
```

Expected: Build succeeds.

- [ ] **Step 3: Commit**

```bash
git add lib/screens/splash_screen.dart
git commit -m "feat: splash screen — logo, jungle gradient, auto-navigate"
```

---

### Task 7: Dashboard Screen

**Files:**
- Modify: `lib/screens/dashboard_screen.dart`

- [ ] **Step 1: Implement DashboardScreen**

Replace the placeholder `lib/screens/dashboard_screen.dart`:

```dart
import 'package:flutter/material.dart';
import 'package:provider/provider.dart';

import '../services/reptomon_scanner.dart';
import '../widgets/device_card.dart';

class DashboardScreen extends StatefulWidget {
  const DashboardScreen({super.key});

  @override
  State<DashboardScreen> createState() => _DashboardScreenState();
}

class _DashboardScreenState extends State<DashboardScreen> {
  @override
  void initState() {
    super.initState();
    // Start scanning when dashboard mounts.
    WidgetsBinding.instance.addPostFrameCallback((_) {
      context.read<ReptomonScanner>().startScan();
    });
  }

  @override
  void dispose() {
    // Don't stop scanning on dispose — let the scanner manage its own lifecycle.
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      backgroundColor: const Color(0xFF1A2E1A),
      body: SafeArea(
        child: Consumer<ReptomonScanner>(
          builder: (context, scanner, _) {
            final devices = scanner.devices;

            if (devices.isEmpty) {
              return _buildScanningState();
            }

            if (devices.length == 1) {
              return _buildSingleDevice(devices.first);
            }

            return _buildDeviceList(devices);
          },
        ),
      ),
    );
  }

  Widget _buildScanningState() {
    return Center(
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: [
          const SizedBox(
            width: 40,
            height: 40,
            child: CircularProgressIndicator(
              color: Color(0xFF4CAF50),
              strokeWidth: 2,
            ),
          ),
          const SizedBox(height: 20),
          Text(
            'Scanning for devices...',
            style: TextStyle(
              fontSize: 16,
              color: Colors.white.withValues(alpha: 0.6),
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildSingleDevice(device) {
    return Center(
      child: SingleChildScrollView(
        child: Padding(
          padding: const EdgeInsets.symmetric(vertical: 40),
          child: DeviceCard(device: device),
        ),
      ),
    );
  }

  Widget _buildDeviceList(devices) {
    return ListView.separated(
      padding: const EdgeInsets.symmetric(vertical: 20),
      itemCount: devices.length,
      separatorBuilder: (_, __) => const SizedBox(height: 24),
      itemBuilder: (context, index) {
        return DeviceCard(device: devices[index], compact: true);
      },
    );
  }
}
```

- [ ] **Step 2: Build and verify**

```bash
flutter build ios --debug --no-codesign
```

Expected: Build succeeds.

- [ ] **Step 3: Commit**

```bash
git add lib/screens/dashboard_screen.dart
git commit -m "feat: dashboard screen — scanning state, single device, device list"
```

---

### Task 8: iOS Permissions and Final Integration

**Files:**
- Modify: `ios/Runner/Info.plist`

- [ ] **Step 1: Add BLE permission strings**

Open `ios/Runner/Info.plist` and add inside the top-level `<dict>`:

```xml
<key>NSBluetoothAlwaysUsageDescription</key>
<string>Frieda's Place scans for nearby Reptomon sensors to display temperature and humidity.</string>
<key>NSBluetoothPeripheralUsageDescription</key>
<string>Frieda's Place scans for nearby Reptomon sensors to display temperature and humidity.</string>
```

- [ ] **Step 2: Run all tests**

```bash
cd /Users/andy/nordic/ncs/v3.2.4/alc_reptomon_app
flutter test
```

Expected: All tests pass.

- [ ] **Step 3: Full iOS build**

```bash
flutter build ios --debug --no-codesign
```

Expected: Build succeeds.

- [ ] **Step 4: Run on physical iPhone**

Connect iPhone via USB:

```bash
flutter run
```

Expected:
- Splash screen appears with turtle logo and "Frieda's Place"
- After 2.5 seconds, transitions to dashboard
- "Scanning for devices..." appears with spinner
- If Reptomon Thingy:53 is powered on and advertising: device card appears with live temperature and humidity

- [ ] **Step 5: Commit**

```bash
git add ios/Runner/Info.plist
git commit -m "feat: iOS BLE permissions — Bluetooth usage descriptions"
```

- [ ] **Step 6: Push to remote (if repo created)**

```bash
git remote add origin git@github.com:alc-systems-ie/ALC_Reptomon_App.git
git push -u origin main
```
