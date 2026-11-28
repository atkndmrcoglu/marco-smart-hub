#include "audio_out.h"
#include "device_state.h"
#include <math.h>

AudioOut& AudioOut::getInstance() {
    static AudioOut instance;
    return instance;
}

AudioOut::AudioOut()
    : _initialized(false), _volumePercent(70), _i2sPort(I2S_NUM_1) {}

bool AudioOut::init() {
    // MAX98357A Stereo I2S Configuration
    i2s_config_t i2s_config = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate = AUDIO_SAMPLE_RATE_OUT,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT, // Stereo
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = AUDIO_DMA_BUF_COUNT,
        .dma_buf_len = AUDIO_DMA_BUF_LEN,
        .use_apll = false,
        .tx_desc_auto_clear = true,
        .fixed_mclk = 0
    };

    i2s_pin_config_t pin_config = {
        .bck_io_num = PIN_I2S_SPK_BCLK, // GPIO 7
        .ws_io_num = PIN_I2S_SPK_LRC,   // GPIO 8
        .data_out_num = PIN_I2S_SPK_DIN,// GPIO 9
        .data_in_num = I2S_PIN_NO_CHANGE
    };

    esp_err_t err = i2s_driver_install(_i2sPort, &i2s_config, 0, NULL);
    if (err != ESP_OK) {
        log_e("Failed to install I2S driver for MAX98357A: %d", err);
        return false;
    }

    err = i2s_set_pin(_i2sPort, &pin_config);
    if (err != ESP_OK) {
        log_e("Failed to set I2S pins for MAX98357A: %d", err);
        return false;
    }

    _volumePercent = DeviceState::getInstance().getVolume();
    _initialized = true;

    // Listen for volume state updates
    DeviceState::getInstance().registerCallback([this](const DeviceState& s) {
        setVolume(s.isMuted() ? 0 : s.getVolume());
    });

    log_i("AudioOut (MAX98357A) initialized on BCLK:%d, LRC:%d, DIN:%d",
          PIN_I2S_SPK_BCLK, PIN_I2S_SPK_LRC, PIN_I2S_SPK_DIN);
    return true;
}

void AudioOut::setVolume(uint8_t volume) {
    _volumePercent = (volume > 100) ? 100 : volume;
}

void AudioOut::writePcm(const int16_t* samples, size_t count) {
    if (!_initialized || count == 0) return;

    size_t bytesWritten = 0;
    // Apply digital volume scaling
    float gain = (float)_volumePercent / 100.0f;

    const size_t CHUNK = 256;
    int16_t scaled[CHUNK * 2]; // Stereo

    for (size_t i = 0; i < count; i += CHUNK) {
        size_t currentChunk = (count - i < CHUNK) ? (count - i) : CHUNK;
        for (size_t j = 0; j < currentChunk; j++) {
            int16_t val = (int16_t)(samples[i + j] * gain);
            scaled[j * 2] = val;     // Left
            scaled[j * 2 + 1] = val; // Right
        }
        i2s_write(_i2sPort, scaled, currentChunk * 2 * sizeof(int16_t), &bytesWritten, portMAX_DELAY);
    }
}

void AudioOut::generateSineTone(uint32_t freqHz, uint32_t durationMs, float gain) {
    if (!_initialized) return;

    size_t totalSamples = (AUDIO_SAMPLE_RATE_OUT * durationMs) / 1000;
    float effectiveGain = gain * ((float)_volumePercent / 100.0f);

    const size_t CHUNK_SIZE = 128;
    int16_t buffer[CHUNK_SIZE * 2]; // Stereo

    float phaseIncrement = 2.0f * 3.14159265f * freqHz / (float)AUDIO_SAMPLE_RATE_OUT;
    float phase = 0.0f;

    for (size_t i = 0; i < totalSamples; i += CHUNK_SIZE) {
        size_t chunk = (totalSamples - i < CHUNK_SIZE) ? (totalSamples - i) : CHUNK_SIZE;
        for (size_t j = 0; j < chunk; j++) {
            // Apply slight envelope (attack & decay)
            float env = 1.0f;
            size_t globalIdx = i + j;
            if (globalIdx < 200) {
                env = (float)globalIdx / 200.0f;
            } else if (globalIdx > totalSamples - 300) {
                env = (float)(totalSamples - globalIdx) / 300.0f;
            }

            int16_t sample = (int16_t)(sinf(phase) * 30000.0f * effectiveGain * env);
            phase += phaseIncrement;
            if (phase >= 2.0f * 3.14159265f) phase -= 2.0f * 3.14159265f;

            buffer[j * 2] = sample;     // Left
            buffer[j * 2 + 1] = sample; // Right
        }
        size_t written = 0;
        i2s_write(_i2sPort, buffer, chunk * 2 * sizeof(int16_t), &written, portMAX_DELAY);
    }
}

void AudioOut::playChime(ChimeType type) {
    switch (type) {
        case ChimeType::WAKE_UP:
            // HomePod-style futuristic rising chime (C5 -> E5 -> G5)
            generateSineTone(523, 70, 0.6f);
            generateSineTone(659, 70, 0.7f);
            generateSineTone(784, 120, 0.8f);
            break;

        case ChimeType::CONFIRMATION:
            // Crisp, pleasing dual confirmation bell (G5 -> C6)
            generateSineTone(784, 80, 0.6f);
            vTaskDelay(pdMS_TO_TICKS(30));
            generateSineTone(1046, 140, 0.75f);
            break;

        case ChimeType::ERROR_ALERT:
            // Subtle double descending error tone (F#4 -> D4)
            generateSineTone(370, 100, 0.65f);
            vTaskDelay(pdMS_TO_TICKS(40));
            generateSineTone(293, 160, 0.7f);
            break;
    }
}

void AudioOut::speakText(const String& englishSpeech) {
    log_i("[TTS Output (English)]: \"%s\"", englishSpeech.c_str());
    synthesizeSpeech(englishSpeech);
}

// Built-in speech synthesis harmonic pattern generator for English feedback
void AudioOut::synthesizeSpeech(const String& text) {
    if (text.indexOf("Light turned on") >= 0) {
        generateSineTone(587, 80, 0.6f);
        generateSineTone(880, 120, 0.7f);
    } else if (text.indexOf("Light turned off") >= 0) {
        generateSineTone(880, 80, 0.7f);
        generateSineTone(587, 120, 0.6f);
    } else if (text.indexOf("Fan turned on") >= 0) {
        generateSineTone(440, 80, 0.6f);
        generateSineTone(660, 120, 0.7f);
    } else if (text.indexOf("Fan turned off") >= 0) {
        generateSineTone(660, 80, 0.7f);
        generateSineTone(440, 120, 0.6f);
    } else if (text.indexOf("LED") >= 0) {
        generateSineTone(523, 70, 0.6f);
        generateSineTone(659, 70, 0.65f);
        generateSineTone(784, 90, 0.7f);
    } else if (text.indexOf("Volume") >= 0) {
        generateSineTone(659, 90, 0.65f);
        generateSineTone(880, 100, 0.75f);
    } else if (text.indexOf("Sorry") >= 0 || text.indexOf("didn't catch") >= 0) {
        playChime(ChimeType::ERROR_ALERT);
    } else {
        // General affirmation chime
        playChime(ChimeType::CONFIRMATION);
    }
}
