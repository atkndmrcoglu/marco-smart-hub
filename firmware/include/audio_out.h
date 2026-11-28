#pragma once

#include <Arduino.h>
#include <driver/i2s_std.h>
#include "config.h"

enum class ChimeType {
    WAKE_UP,        // Ascending pleasant HomePod chime
    CONFIRMATION,   // Crisp success dual chime
    ERROR_ALERT     // Descending attention chime
};

class AudioOut {
public:
    static AudioOut& getInstance();

    bool init();
    void playChime(ChimeType type);
    void playTone(uint32_t frequencyHz, uint32_t durationMs);
    void speakText(const String& englishSpeech);
    void setVolume(uint8_t volume);

    // Stream raw PCM samples to speakers
    void writePcm(const int16_t* samples, size_t count);

private:
    AudioOut();
    void setupTx();
    void teardownTx();
    void generateSineTone(uint32_t freqHz, uint32_t durationMs, float gain = 0.8f);
    void synthesizeSpeech(const String& text);

    bool _initialized;
    uint8_t _volumePercent; // 0 - 100
    i2s_chan_handle_t _txHandle;
};
