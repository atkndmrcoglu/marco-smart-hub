#pragma once

#include <Arduino.h>
#include <driver/i2s.h>
#include "config.h"

class AudioIn {
public:
    static AudioIn& getInstance();

    bool init();
    void startCapture();
    void stopCapture();

    // Read audio buffer for wake word / STT processing
    size_t readRawSamples(int16_t* buffer, size_t maxSamples);
    float calculateRMS(const int16_t* buffer, size_t samples);
    bool isVoiceActive(float rms);

private:
    AudioIn();
    bool _initialized;
    bool _isCapturing;
    i2s_port_t _i2sPort;
};
