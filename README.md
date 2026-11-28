# Marco - HomePod Mini Smart Home Hub & Voice Companion

**Marco** is a smart home hub and speaker inspired by the Apple HomePod Mini, powered by an **ESP32-C6 (RISC-V 160MHz)** microcontroller, and paired with a cross-platform **Flutter (BLoC architecture)** mobile application for Android and iOS.

---

## 1. System Architecture & Features

```
               ┌────────────────────────────────────────────────────────┐
               │                  Flutter Mobile App                     │
               │   (BLE Provisioning Wizard + Real-time Dashboard)      │
               └───────────────▲────────────────────────▲───────────────┘
                               │                        │
                   Local Wi-Fi │ (WebSocket / REST)     │ Bluetooth Low Energy
                               ▼                        ▼ (GATT Fallback)
   ┌────────────────────────────────────────────────────────────────────────┐
   │                          ESP32-C6 Smart Hub                            │
   │  ┌─────────────────────────┐             ┌──────────────────────────┐  │
   │  │   2.4GHz RF Coexistence │             │    FreeRTOS Scheduler    │  │
   │  │    (Wi-Fi 6 + BLE 5.0)  │             │   (RISC-V Core @ 160MHz) │  │
   │  └─────────────────────────┘             └──────────────────────────┘  │
   │                                                                        │
   │  ┌──────────────────┐  ┌──────────────────┐  ┌──────────────────────┐  │
   │  │   INMP441 I2S    │  │  Dual MAX98357A  │  │  WS2812B 1m Strip    │  │
   │  │   Microphone     │  │   Dual 4Ω 3W     │  │   (~60 LEDs / m)     │  │
   │  │  "Hey Marco" VAD │  │ Stereo Amplifiers│  │  Multi-Zone Effects  │  │
   │  └──────────────────┘  └──────────────────┘  └──────────────────────┘  │
   │                                                                        │
   │  ┌──────────────────────────────────────────────────────────────────┐  │
   │  │              2-Channel 5V Relay Module (Light & Fan)             │  │
   │  └──────────────────────────────────────────────────────────────────┘  │
   └────────────────────────────────────────────────────────────────────────┘
```

### Key Highlights
- **Strictly English-Only Voice Engine:** Wake word engine continuously listens in low power and activates ONLY on `"Hey Marco"` (also tolerates phonetic English variation `"Hey Marko"`). Intent parsing and TTS responses are strictly English. Turkish speech is completely ignored and filtered out.
- **Dedicated Modular ~1m Addressable LED Strip (`GPIO 10`):** Features fluid, non-blocking animations for BLE pairing, standby listening, fast wake-word chase, amber processing sweep, and green/red outcome flashes, plus full user customization (solid, breathing, chase, rainbow, pulse, off).
- **Dual Connectivity & Local Fallback:** Primary control is executed via low-latency WebSocket / HTTP REST over local Wi-Fi. When Wi-Fi is offline or during onboarding, the app operates seamlessly over Bluetooth Low Energy (BLE GATT).
- **BLE Provisioning Flow:** Advertises as `"Marco-Hub-Setup"`, transfers Wi-Fi credentials over secure GATT characteristics, stores them into NVS, and notifies the mobile app with the assigned IP address.
- **Coexistence & Safe Power Management:** Tuned for ESP32-C6 single-radio Wi-Fi 6 + Bluetooth 5.0 coexistence, with software-level current limiting for 5V USB-C supplies.

---

## 2. Hardware Bill of Materials (BOM) & Pinout

### Bill of Materials (BOM)
1. **Microcontroller:** ESP32-C6 DevKit (e.g., `ESP32-C6-DevKitC-1` or `ESP32-C6-DevKitM-1`, RISC-V 32-bit @ 160MHz, Wi-Fi 6, BLE 5.0, 4MB / 8MB Flash).
2. **Microphone:** INMP441 Omnidirectional I2S Digital Microphone Module (3.3V logic & power).
3. **Audio Amplifiers:** 2x MAX98357A I2S Class-D Mono Amplifiers (5V VCC, shared I2S clock/data, Left/Right channel select via `SD` pin).
4. **Speakers:** 2x 4Ω 3W 40mm Full-Range Drivers (Stereo).
5. **Addressable LED Strip:** ~1-Meter WS2812B / NeoPixel LED Strip (5V VCC, common GND, Data on `GPIO 10`, typically 60 LEDs/m or 30 LEDs/m).
6. **Relay Module:** 2-Channel 5V Optocoupler Relay Module (Light on `GPIO 2`, Fan on `GPIO 3`, configurable `RELAY_ACTIVE_LOW`).
7. **Power Supply:**
   - **Bench / USB-C Test Setup:** 5V 2.5A–3.0A USB-C power source or breakout adapter.
   - **Optional Future Battery Expansion:** 1S 3.7V 2500–3500mAh LiPo/Li-ion battery paired with an IP5306 or TP4056 + 5V 3A synchronous step-up converter.
8. **Decoupling & Protection:**
   - 1000 µF 6.3V/10V electrolytic capacitor across the 5V LED strip power rail.
   - 330Ω–470Ω resistor on the LED Data line (`GPIO 10`).

---

### ESP32-C6 Exact Pinout Table

All pin assignments are centralized in [`firmware/include/config.h`](file:///Users/atakan/Downloads/homepod/firmware/include/config.h):

| Component | Signal | ESP32-C6 Pin | Voltage / Notes |
| :--- | :--- | :--- | :--- |
| **INMP441 I2S Mic** | `WS` (LRCLK) | `GPIO 4` | 3.3V VCC |
| | `SCK` (BCLK) | `GPIO 5` | |
| | `SD` (Data) | `GPIO 6` | |
| | `L/R` | `GND` | Tied to GND for Left Channel |
| **Dual MAX98357A Amps** | `BCLK` | `GPIO 7` | Shared between Left and Right Amps |
| | `LRC` | `GPIO 8` | Shared between Left and Right Amps |
| | `DIN` | `GPIO 9` | Shared between Left and Right Amps |
| | `SD` / `EN` | `3V3` | Left tied to 3V3; Right tied to 3V3 (Stereo setup) |
| | `VCC` | `5V` | 5V 2A+ Recommended |
| **Speakers** | +/- | Amp Terminals | Dual 4Ω 3W Drivers |
| **WS2812B LED Strip** | `DIN` | `GPIO 10` | 5V VCC, ~1m strip (`LED_COUNT = 60` default) |
| **2-Channel Relay** | `IN1` (Light) | `GPIO 2` | 5V VCC (`RELAY_ACTIVE_LOW = true`) |
| | `IN2` (Fan) | `GPIO 3` | 5V VCC (`RELAY_ACTIVE_LOW = true`) |
| **Factory Reset Button**| `BTN` | `GPIO 0` | Active-Low (hold >5s to clear NVS and restart) |

---

## 3. Dedicated ~1-Meter Addressable LED Strip Programming

The LED subsystem in [`firmware/src/led_controller.cpp`](file:///Users/atakan/Downloads/homepod/firmware/src/led_controller.cpp) is implemented as a dedicated FreeRTOS task running at a non-blocking 50 FPS rate (`TASK_PRIO_LED = 2`), ensuring zero audio stutter or BLE/Wi-Fi latency.

### Power Limiting & Safety
A 1-meter 60-LED WS2812B strip can draw up to ~3.6A at full white (60mA × 60). To prevent brownouts when powered through standard 5V USB-C ports, the controller integrates FastLED's hardware power manager:
```cpp
FastLED.setMaxPowerInVoltsAndMilliamps(5, LED_MAX_CURRENT_MA); // Default: 900 mA
```

### Visual Feedback & Animation States

| Visual State | Behavior Across ~1m Strip | Trigger Condition |
| :--- | :--- | :--- |
| **BLE Pairing Mode** | Smooth undulating violet (`#8A2BE2`) & royal blue (`#1E90FF`) dual-wave propagating continuously across the strip. | Unconfigured hub or factory reset |
| **Standby / Listening** | Subtle ambient low-power breathing glow (low current consumption) or configurable OFF state. | Device idle, listening for wake word |
| **Wake Word Detected** | High-speed multi-head cyan (`#00F2FE`) & electric blue chase sweep traveling rapidly along the strip with quadratic decay trails. | Spoken `"Hey Marco"` or `"Hey Marko"` |
| **Processing Command** | Bidirectional amber (`#FFB347`) / soft white radar sweep smoothly oscillating back and forth across the strip. | Capturing & parsing English intent |
| **Command Executed** | Solid emerald green confirmation wave flash, then cleanly reverting to the user's active mode. | Successful command execution |
| **Error / Speech Rejected** | Brief ruby red alert pulse + error chime, then cleanly reverting to idle. | Non-English speech or unrecognized command |

### Custom Modes (Mobile App & Voice Controlled)
- **`solid`**: All LEDs set to the selected color (custom hex/RGB or voice preset).
- **`breathing`**: Gentle sinusoidal breathing of the selected color.
- **`chase`**: Dynamic multi-comet chase moving along the strip with fading tails.
- **`rainbow`**: Smooth 360-degree color wheel flowing down the 1-meter length.
- **`pulse`**: Rhythmic energetic brightness pulse.
- **`off`**: LEDs turned completely off while preserving listening capability.

---

## 4. Bluetooth Low Energy GATT Specification

- **Device Name:** `Marco-Hub-Setup`
- **Main Service UUID:** `0000FA00-0000-1000-8000-00805F9B34FB`

| Characteristic | UUID | Properties | Purpose |
| :--- | :--- | :--- | :--- |
| **Wi-Fi SSID** | `...FA01...` | Read, Write | Staging target Wi-Fi network SSID |
| **Wi-Fi Password** | `...FA02...` | Write | Staging target Wi-Fi network password & saving to NVS |
| **Wi-Fi Status** | `...FA03...` | Read, Notify | Push notifications for connection status, IP address, and errors |
| **Device State** | `...FA04...` | Read, Write, Notify | Direct JSON telemetry & offline BLE fallback device control |
| **Command** | `...FA05...` | Write | Remote triggers: `{"action":"factory_reset"}`, `{"action":"self_test"}` |

---

## 5. Supported English Voice Commands

| Category | Spoken Command (Strictly English) | Hub Action & TTS Response |
| :--- | :--- | :--- |
| **Light Control** | *"Hey Marco, turn on the light"* / *"Light on"* | Triggers `GPIO 2` Relay (LOW). TTS: *"Light turned on."* |
| | *"Hey Marco, turn off the light"* / *"Light off"* | Releases `GPIO 2` Relay (HIGH). TTS: *"Light turned off."* |
| **Fan Control** | *"Hey Marco, turn on the fan"* / *"Fan on"* | Triggers `GPIO 3` Relay (LOW). TTS: *"Fan turned on."* |
| | *"Hey Marco, turn off the fan"* / *"Fan off"* | Releases `GPIO 3` Relay (HIGH). TTS: *"Fan turned off."* |
| **LED Strip Color** | *"Hey Marco, set LED color to [blue/red/green/purple/warm white/cyan/yellow/orange/pink]"* | Sets solid strip color. TTS: *"LED color updated to [color]."* |
| **LED Strip Mode** | *"Hey Marco, set LED mode to [chase/breathing/rainbow/solid]"* | Switches strip animation mode. TTS: *"LED mode set to [mode]."* |
| | *"Hey Marco, turn off LEDs"* | Turns off strip. TTS: *"LEDs turned off."* |
| **LED Brightness** | *"Hey Marco, set brightness to [50/80/100] percent"* | Scales brightness. TTS: *"Brightness updated."* |
| **Audio Volume** | *"Hey Marco, set volume to [60/80] percent"* | Adjusts digital gain scalar. TTS: *"Volume set to X percent."* |
| | *"Hey Marco, volume up"* / *"Volume down"* | Increments or decrements volume by 15%. |
| | *"Hey Marco, mute"* / *"Unmute"* | Mutes or restores speaker output. |
| **Status Query** | *"Hey Marco, what is the status?"* | Full status report in English (*"Light is on, fan is off..."*). |
| **Non-English / Turkish** | Any non-English phrase (e.g. *"Işığı aç"*, *"Kapat"*, *"Merhaba"*) | **Rejected**. Ruby red alert + TTS: *"Sorry, I didn't catch that. Please say your command in English."* |

---

## 6. Firmware Setup, Build & Flash Instructions

### Prerequisites
1. Install [PlatformIO Core](https://platformio.org/) or the PlatformIO IDE extension in VS Code.
2. Connect your ESP32-C6 board via USB-C.

### Flash Partition Layout (`min_spiffs.csv`)
The project utilizes a custom partition table providing two ~1.9 MB OTA application slots and a SPIFFS storage area for configuration and audio assets:
```csv
# Name,   Type, SubType, Offset,  Size, Flags
nvs,      data, nvs,     0x9000,  0x5000,
otadata,  data, ota,     0xe000,  0x2000,
app0,     app,  ota_0,   0x10000, 0x1E0000,
app1,     app,  ota_1,   0x1F0000,0x1E0000,
spiffs,   data, spiffs,  0x3D0000,0x20000,
coredump, data, coredump,0x3F0000,0x10000,
```

### Build & Upload Commands
```bash
cd firmware

# Build firmware binary
pio run -e esp32-c6-devkitc-1

# Flash firmware to connected ESP32-C6
pio run -e esp32-c6-devkitc-1 --target upload

# Open Serial Monitor (115200 baud)
pio device monitor -b 115200
```

---

## 7. Mobile App Setup & Permissions (Flutter)

The mobile app is written in **Flutter** using the **BLoC (Business Logic Component)** pattern:
- **`BleProvisioningBloc`**: Discovers `"Marco-Hub-Setup"`, connects, lists/accepts Wi-Fi networks, and sends credentials over BLE GATT.
- **`DeviceBloc`**: Real-time hub telemetry and dual connectivity manager (WebSocket over Wi-Fi with instant fallback to direct BLE GATT control).

### Platform Permissions
- **Android (`android/app/src/main/AndroidManifest.xml`)**:
  - `BLUETOOTH_SCAN`, `BLUETOOTH_CONNECT`, `BLUETOOTH_ADVERTISE` (Android 12+)
  - `ACCESS_FINE_LOCATION`, `ACCESS_COARSE_LOCATION` (Android 11 and lower)
  - `INTERNET`, `ACCESS_NETWORK_STATE`, `ACCESS_WIFI_STATE`, `CHANGE_WIFI_STATE`
- **iOS (`ios/Runner/Info.plist`)**:
  - `NSBluetoothAlwaysUsageDescription`
  - `NSBluetoothPeripheralUsageDescription`
  - `NSLocalNetworkUsageDescription`
  - Bonjour services: `_http._tcp`, `_ws._tcp`

### Run & Build Commands
```bash
cd mobile_app

# Install dependencies
flutter pub get

# Run on connected device or simulator
flutter run

# Build Android APK
flutter build apk --release

# Build iOS Archive
flutter build ipa --release
```

---

## 8. Troubleshooting & FAQ

1. **Brownouts or ESP32-C6 restarts when turning on the LED strip:**
   - Addressable LED strips consume substantial current at full white. Ensure `LED_MAX_CURRENT_MA` in `config.h` is set to `900` or lower when running directly off USB-C. For maximum brightness, supply 5V externally directly to the strip's 5V/GND pads with common ground to the ESP32-C6.
2. **I2S Microphone Audio Noise:**
   - Ensure the INMP441 `L/R` pin is firmly soldered/tied to `GND` (Left Channel) and the 3.3V power supply is clean and decoupled.
3. **BLE Provisioning Not Showing Up:**
   - Press and hold the reset button on `GPIO 0` for 5 seconds to wipe NVS credentials and reboot into BLE Setup mode. The LED strip will pulse violet/blue.
4. **Coexistence Performance:**
   - FreeRTOS coexistence preference is pre-configured via `esp_coex_preference_set(ESP_COEX_PREFER_BALANCE)` so that Bluetooth Low Energy advertising/connections and Wi-Fi streaming operate simultaneously without dropped frames.

---

## 9. Repository Layout

```
.
├── README.md                          # Comprehensive documentation & schematics
├── .gitignore                         # Clean gitignore excluding build/cache artifacts
├── firmware/                          # ESP32-C6 C++ Firmware (PlatformIO / Arduino)
│   ├── platformio.ini                 # PlatformIO build configuration
│   ├── min_spiffs.csv                 # Flash partition table
│   ├── include/
│   │   ├── config.h                   # Pinouts, BLE UUIDs, LED_COUNT, NVS keys
│   │   ├── device_state.h             # Thread-safe global state & observer pattern
│   │   ├── audio_in.h                 # INMP441 I2S microphone driver & VAD
│   │   ├── audio_out.h                # MAX98357A stereo amplifier driver & TTS
│   │   ├── led_controller.h           # WS2812B 1m strip animation engine
│   │   ├── relay_controller.h         # Light & Fan 5V relay controller
│   │   ├── ble_provisioning.h         # BLE GATT server ("Marco-Hub-Setup") & NVS
│   │   ├── wifi_api.h                 # HTTP REST + WebSocket server on port 80/81
│   │   └── voice_pipeline.h           # "Hey Marco" Wake word + English NLP parser
│   └── src/
│       ├── main.cpp                   # FreeRTOS setup, coexistence & loop
│       ├── device_state.cpp
│       ├── audio_in.cpp
│       ├── audio_out.cpp
│       ├── led_controller.cpp
│       ├── relay_controller.cpp
│       ├── ble_provisioning.cpp
│       ├── wifi_api.cpp
│       └── voice_pipeline.cpp
└── mobile_app/                        # Flutter Android & iOS Cross-Platform App
    ├── pubspec.yaml                   # Flutter dependencies (BLoC, BLE, WebSocket)
    ├── android/app/src/main/
    │   └── AndroidManifest.xml        # BLE & Local Network permissions
    ├── ios/Runner/
    │   └── Info.plist                 # iOS Bluetooth & Local Network permissions
    └── lib/
        ├── main.dart                  # MultiBlocProvider & App initialization
        ├── constants/
        │   ├── theme.dart             # HomePod dark glassmorphism theme
        │   └── ble_uuids.dart         # BLE GATT UUID definitions
        ├── models/
        │   └── device_state_model.dart# Strongly-typed state model
        ├── blocs/
        │   ├── ble_provisioning/      # BLE Provisioning BLoC (Scan, Pair, Wi-Fi)
        │   └── device/                # Device Control BLoC (Dual-Mode Sync)
        ├── services/
        │   ├── ble_service.dart       # Bluetooth Low Energy client wrapper
        │   └── api_service.dart       # HTTP REST & WebSocket client
        ├── widgets/
        │   ├── status_orb.dart        # HomePod Mini top display animation widget
        │   ├── toggle_card.dart       # Tactile Light/Fan toggle card
        │   ├── slider_tile.dart       # Volume & Brightness sliders
        │   └── connection_badge.dart  # Real-time Wi-Fi / BLE status pill
        └── screens/
            ├── dashboard_screen.dart  # Main hub control dashboard
            ├── provisioning_screen.dart # BLE Onboarding wizard
            └── settings_screen.dart   # Self-test & factory reset controls
```
