#include <Arduino.h>
#include <esp_coexist.h>
#include "config.h"
#include "device_state.h"
#include "relay_controller.h"
#include "led_controller.h"
#include "audio_in.h"
#include "audio_out.h"
#include "airplay_receiver.h"
#include "ble_provisioning.h"
#include "wifi_api.h"
#include "voice_pipeline.h"

// Button: short press = AirPlay play/pause (DACP), long press (>5 s) = factory reset
static uint32_t buttonPressStartMs = 0;
static bool buttonPressed = false;

static void checkHardwareButton() {
    if (digitalRead(PIN_BUTTON_RESET) == LOW) {
        if (!buttonPressed) {
            buttonPressed = true;
            buttonPressStartMs = millis();
        } else if (millis() - buttonPressStartMs > 5000) {
            log_w("Factory reset button held >5 s");
            AudioOut::getInstance().playChime(ChimeType::ERROR_ALERT);
            BleProvisioning::getInstance().clearCredentialsAndReset();
        }
    } else if (buttonPressed) {
        uint32_t d = millis() - buttonPressStartMs;
        buttonPressed = false;
        if (d >= 60 && d < 1500) {
            auto& ap = AirPlayReceiver::getInstance();
            ap.sendDacpCommand(ap.isStreaming() ? "pause" : "play");
        }
    }
}

void setup() {
    Serial.begin(115200);
    // Never block on USB-CDC TX when powered from wall adapter / TP4056 without a PC
    Serial.setTxTimeoutMs(0);
    delay(200);
    if (Serial) {
        Serial.println("\n==================================================");
        Serial.println("  MARCOPOD - HomePod-style Smart Speaker (ESP32-C6)");
        Serial.printf("  Firmware Version: %s\n", MARCO_FIRMWARE_VERSION);
        Serial.println("==================================================");
    }

    pinMode(PIN_BUTTON_RESET, INPUT_PULLUP);

    DeviceState::getInstance().init();
    RelayController::getInstance().init();
    LedController::getInstance().init();
    LedController::getInstance().startTask();

    AudioIn::getInstance().init();
    AudioOut::getInstance().init();
    AudioOut::getInstance().playChime(ChimeType::WAKE_UP);

    esp_coex_preference_set(ESP_COEX_PREFER_BALANCE);

    BleProvisioning::getInstance().init();
    VoicePipeline::getInstance().init();
    WifiApi::getInstance().init(); // starts AirPlay receiver once Home Wi-Fi is connected
    VoicePipeline::getInstance().startTask();

    log_i("MarcoPod ready. Free heap: %u bytes", (unsigned)ESP.getFreeHeap());
}

void loop() {
    checkHardwareButton();
    WifiApi::getInstance().loop();
    DeviceState::getInstance().flushNvsIfDirty();
    vTaskDelay(pdMS_TO_TICKS(5));
}
