#include <Arduino.h>
#include <esp_coexist.h>
#include "config.h"
#include "device_state.h"
#include "relay_controller.h"
#include "led_controller.h"
#include "audio_in.h"
#include "audio_out.h"
#include "ble_provisioning.h"
#include "wifi_api.h"
#include "voice_pipeline.h"

// Hardware Factory Reset Button Debounce & Long-Press Detection
static uint32_t buttonPressStartMs = 0;
static bool buttonPressed = false;

void configureRadioCoexistence() {
    // Configure ESP32-C6 2.4GHz RF radio coexistence between Wi-Fi and Bluetooth LE
    esp_coex_preference_set(ESP_COEX_PREFER_BALANCE);
    log_i("ESP32-C6 RF Radio Coexistence set to balanced Wi-Fi / BLE mode");
}

void checkFactoryResetButton() {
    int btnState = digitalRead(PIN_BUTTON_RESET);
    if (btnState == LOW) { // Pressed (active low with internal pull-up)
        if (!buttonPressed) {
            buttonPressed = true;
            buttonPressStartMs = millis();
        } else {
            uint32_t duration = millis() - buttonPressStartMs;
            if (duration > 5000) { // 5-second long press
                log_w("Factory Reset Button held for >5s! Executing reset...");
                AudioOut::getInstance().playChime(ChimeType::ERROR_ALERT);
                DeviceState::getInstance().setVisualState(VisualState::ERROR_UNRECOGNIZED);
                BleProvisioning::getInstance().clearCredentialsAndReset();
            }
        }
    } else {
        buttonPressed = false;
    }
}

void setup() {
    Serial.begin(115200);
    delay(500);

    Serial.println("\n==================================================");
    Serial.println("  MARCO - HomePod Mini Smart Hub (ESP32-C6)");
    Serial.printf("  Firmware Version: %s\n", MARCO_FIRMWARE_VERSION);
    Serial.println("==================================================");

    pinMode(PIN_BUTTON_RESET, INPUT_PULLUP);

    // 1. Initialize Thread-safe Device State
    DeviceState::getInstance().init();

    // 2. Hardware Relays (Light & Fan)
    RelayController::getInstance().init();

    // 3. WS2812B Addressable LED Ring (GPIO 10)
    LedController::getInstance().init();
    LedController::getInstance().startTask();

    // 4. Audio Subsystems (INMP441 Microphone & MAX98357A Amplifiers)
    AudioIn::getInstance().init();
    AudioOut::getInstance().init();

    // 5. Welcome Chime
    AudioOut::getInstance().playChime(ChimeType::WAKE_UP);

    // 6. Radio Coexistence (ESP32-C6 2.4GHz Wi-Fi + BLE 5.0)
    configureRadioCoexistence();

    // 7. Bluetooth Low Energy Provisioning Server
    BleProvisioning::getInstance().init();

    // 8. Wi-Fi & Local REST / WebSocket API
    WifiApi::getInstance().init();

    // 9. Strictly English Voice Pipeline & Wake Word ("Hey Marco")
    VoicePipeline::getInstance().init();
    VoicePipeline::getInstance().startTask();

    Serial.println("Marco Hub initialized and listening.");
}

void loop() {
    // Check factory reset button
    checkFactoryResetButton();

    // Handle Wi-Fi HTTP REST & WebSocket events
    WifiApi::getInstance().loop();

    // Yield to FreeRTOS scheduler
    vTaskDelay(pdMS_TO_TICKS(5));
}
