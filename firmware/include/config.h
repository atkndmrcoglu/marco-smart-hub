#pragma once

#include <Arduino.h>

// ============================================================================
// HARDWARE PIN DEFINITIONS (ESP32-C6)
// ============================================================================

// --- INMP441 I2S Microphone (3.3V) ---
// WS (LRCLK) -> GPIO 4
// SCK (BCLK) -> GPIO 5
// SD (Data)  -> GPIO 6
// L/R tied to GND (Left Channel)
#define PIN_I2S_MIC_WS      4
#define PIN_I2S_MIC_SCK     5
#define PIN_I2S_MIC_SD      6

// --- Dual MAX98357A I2S Amplifiers + Dual 4 Ohm 3W Speakers (5V VCC) ---
// Shared BCLK -> GPIO 7
// Shared LRC  -> GPIO 8
// Shared DIN  -> GPIO 9
// Left Amp SD -> 3V3, Right Amp SD -> 3V3
#define PIN_I2S_SPK_BCLK    7
#define PIN_I2S_SPK_LRC     8
#define PIN_I2S_SPK_DIN     9

// --- WS2812B Addressable LED Strip (~1 Meter on GPIO 10) ---
// DIN -> GPIO 10 (WS2812B / NeoPixel 5V DIN, common GND)
#define PIN_WS2812B_DIN         10
#define LED_COUNT               60     // Default 60 LEDs for 1m strip (change to 30 or custom)
#define NUM_LEDS                LED_COUNT
#define LED_COLOR_ORDER         GRB

// Safe USB-C Power Limiting for LED Strip
// A 1m 60-LED WS2812B strip can draw up to 3.6A at full white (60mA/LED).
// FastLED's power manager safely caps current draw to prevent USB-C port brownout.
#define LED_MAX_CURRENT_MA      900    // Safe current limit for USB-C (5V @ 900mA)
#define LED_DEFAULT_BRIGHTNESS  128    // Default brightness (0-255, 50%)

// --- 2-Channel 5V Relay Module (5V VCC) ---
// IN1 (Light) -> GPIO 2
// IN2 (Fan)   -> GPIO 3
#define PIN_RELAY_LIGHT     2
#define PIN_RELAY_FAN       3
#define RELAY_ACTIVE_LOW    true // Most 5V relay modules trigger on LOW

// --- User / Factory Reset Button ---
// BOOT switch on ESP32-C6 DevKit is on GPIO 9 normally, but here GPIO 9 is I2S SPK DIN.
// We configure GPIO 0 as the hardware Factory Reset button.
#define PIN_BUTTON_RESET    0

// ============================================================================
// AUDIO CONFIGURATION
// ============================================================================
#define AUDIO_SAMPLE_RATE_IN    16000   // 16 kHz for voice recognition
#define AUDIO_SAMPLE_RATE_OUT   24000   // 24 kHz for high-fidelity English TTS playback
#define AUDIO_IN_CHANNELS       1       // Mono
#define AUDIO_OUT_CHANNELS      2       // Stereo (Dual MAX98357A)
#define AUDIO_BITS_PER_SAMPLE   16
#define AUDIO_DMA_BUF_COUNT     8
#define AUDIO_DMA_BUF_LEN       256

// Voice Activation Parameters
#define WAKE_WORD_ENERGY_THRESHOLD 1500  // RMS amplitude threshold
#define WAKE_WORD_TIMEOUT_MS       5000  // Listen window for English command after wake

// ============================================================================
// BLE PROVISIONING & GATT CONFIGURATION
// ============================================================================
#define BLE_DEVICE_NAME             "Marco-Hub-Setup"

// Marco GATT Service UUID (Custom 128-bit)
#define SERVICE_UUID_MARCO          "0000FA00-0000-1000-8000-00805F9B34FB"

// Characteristic UUIDs
#define CHAR_UUID_WIFI_SSID         "0000FA01-0000-1000-8000-00805F9B34FB" // Write/Read SSID
#define CHAR_UUID_WIFI_PASS         "0000FA02-0000-1000-8000-00805F9B34FB" // Write Password
#define CHAR_UUID_WIFI_STATUS       "0000FA03-0000-1000-8000-00805F9B34FB" // Notify IP & status
#define CHAR_UUID_DEVICE_STATE      "0000FA04-0000-1000-8000-00805F9B34FB" // Read/Write/Notify JSON
#define CHAR_UUID_COMMAND           "0000FA05-0000-1000-8000-00805F9B34FB" // Write actions (e.g. reset)

// ============================================================================
// NETWORK & NVS STORAGE KEYS
// ============================================================================
#define NVS_NAMESPACE_CONFIG        "marco_cfg"
#define NVS_KEY_WIFI_SSID           "wifi_ssid"
#define NVS_KEY_WIFI_PASS           "wifi_pass"
#define NVS_KEY_DEVICE_NAME         "dev_name"
#define NVS_KEY_LIGHT_STATE         "st_light"
#define NVS_KEY_FAN_STATE           "st_fan"
#define NVS_KEY_VOLUME              "st_vol"
#define NVS_KEY_LED_R               "st_led_r"
#define NVS_KEY_LED_G               "st_led_g"
#define NVS_KEY_LED_B               "st_led_b"
#define NVS_KEY_LED_BRIGHT          "st_led_br"

#define HTTP_REST_PORT              80
#define WEBSOCKET_PORT              81
#define MDNS_HOST_NAME              "marco-hub"

// ============================================================================
// TASK PRIORITIES & STACK SIZES (FreeRTOS on ESP32-C6 RISC-V Core)
// ============================================================================
#define TASK_STACK_AUDIO_IN         4096
#define TASK_STACK_AUDIO_OUT        4096
#define TASK_STACK_VOICE_PIPELINE   6144
#define TASK_STACK_LED              3072
#define TASK_STACK_NETWORKING       6144

#define TASK_PRIO_AUDIO_IN          5   // High priority for DMA stream
#define TASK_PRIO_AUDIO_OUT         5
#define TASK_PRIO_VOICE_PIPELINE    4
#define TASK_PRIO_LED               2
#define TASK_PRIO_NETWORKING        3
