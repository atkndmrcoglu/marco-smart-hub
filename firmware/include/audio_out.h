#pragma once

// Keep this header usable by tooling without the Arduino include paths.
#if __has_include(<Arduino.h>)
#include <Arduino.h>
#else
#include <cstddef>
#include <cstdint>
#include <string>
using String = std::string;
#endif

#if __has_include(<freertos/FreeRTOS.h>)
#include <freertos/FreeRTOS.h>
#endif

#if __has_include(<freertos/semphr.h>)
#include <freertos/semphr.h>
#elif !__has_include(<freertos/FreeRTOS.h>)
// Keep this header usable by tooling that does not have the ESP-IDF
// include paths configured. The real FreeRTOS type is used when available.
using SemaphoreHandle_t = void*;
#endif

#if __has_include(<driver/i2s_std.h>)
#include <driver/i2s_std.h>
#else
// ESP-IDF versions that don't expose the std I2S API can still use this header.
struct i2s_channel_t;
using i2s_chan_handle_t = i2s_channel_t*;
#endif

#if __has_include("config.h")
#include "config.h"
#endif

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
    void speakText(const String& englishSpeech);
    void setVolume(uint8_t volume);

    // Continuous streaming API for Wi-Fi MP3/WAV player
    bool beginStream(uint32_t sampleRateHz);
    void updateStreamSampleRate(uint32_t sampleRateHz);
    void writeStreamSamples(const int16_t* samples, size_t sampleCount, uint8_t channels);
    void endStream();
    bool isStreaming() const { return _streaming; }

    // Stream raw mono PCM samples to speakers (single-shot)
    void writePcm(const int16_t* samples, size_t count);

private:
    AudioOut();
    void setupTxLocked(uint32_t sampleRateHz);
    void teardownTxLocked();
    void generateSineToneLocked(uint32_t freqHz, uint32_t durationMs, float gain = 0.8f);
    void synthesizeSpeech(const String& text);

    bool _initialized;
    volatile bool _streaming;
    volatile uint8_t _volumePercent; // 0 - 100
    uint32_t _currentSampleRate;
    i2s_chan_handle_t _txHandle;
    SemaphoreHandle_t _mutex;
};