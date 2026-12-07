#pragma once

#include <Arduino.h>
#include <FastLED.h>
#include "config.h"
#include "device_state.h"

class LedController {
public:
    static LedController& getInstance();

    void init();
    void startTask();

    void triggerVisualState(VisualState state, uint32_t durationMs = 0);
    void setCustomColor(uint8_t r, uint8_t g, uint8_t b);
    void setBrightness(uint8_t brightness);
    void setMode(LedAnimationMode mode);

    // Helpers for voice & app integration
    void setHexColor(const String& hex);

private:
    LedController();
    static void ledTaskWrapper(void* param);
    void runLedLoop();

    // 1-Meter Addressable LED Animations on GPIO 10
    void renderBlePairing(uint32_t frame);
    void renderIdleBreathing(uint32_t frame);
    void renderWakeWordChase(uint32_t frame);
    void renderProcessingSweep(uint32_t frame);
    void renderSiriSpeaking(uint32_t frame);
    void renderCommandExecuted(uint32_t frame);
    void renderErrorAlert(uint32_t frame);
    void renderCustom(uint32_t frame);

    // Modular effect primitives
    void renderChaseEffect(uint32_t frame, CRGB color, uint8_t trailLength, int speed);

    CRGB _leds[LED_COUNT];
    TaskHandle_t _taskHandle;
    uint8_t _globalBrightness;
};
