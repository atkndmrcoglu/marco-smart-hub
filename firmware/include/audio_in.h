#pragma once

#include <Arduino.h>
#include <driver/i2s_std.h>
#include "config.h"

class AudioIn {
public:
    static AudioIn& getInstance();

    bool init();
    void deinit();
    void startCapture();
    void stopCapture();
    bool isCapturing() const { return _isCapturing; }

    // Read audio buffer for wake word / STT processing
    size_t readRawSamples(int16_t* buffer, size_t maxSamples);
    float calculateRMS(const int16_t* buffer, size_t samples);
    bool isVoiceActive(float rms);

private:
    AudioIn();
    bool _initialized;
    bool _isCapturing;
    i2s_chan_handle_t _rxHandle;
};
