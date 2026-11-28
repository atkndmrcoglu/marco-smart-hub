#include "audio_out.h"
#include "audio_in.h"
#include "device_state.h"
#include <math.h>

AudioOut& AudioOut::getInstance() {
    static AudioOut instance;
    return instance;
}

AudioOut::AudioOut()
    : _initialized(false), _volumePercent(70), _txHandle(nullptr) {}

bool AudioOut::init() {
    _volumePercent = DeviceState::getInstance().getVolume();
    _initialized = true;

    // Listen for volume state updates
    DeviceState::getInstance().registerCallback([this](const DeviceState& s) {
        setVolume(s.isMuted() ? 0 : s.getVolume());
    });

    log_i("AudioOut (MAX98357A) ready on BCLK:%d, LRC:%d, DIN:%d",
          PIN_I2S_SPK_BCLK, PIN_I2S_SPK_LRC, PIN_I2S_SPK_DIN);
    return true;
}

void AudioOut::setupTx() {
    AudioIn::getInstance().deinit();

    if (_txHandle) {
        i2s_channel_disable(_txHandle);
        i2s_del_channel(_txHandle);
        _txHandle = nullptr;
    }

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    esp_err_t err = i2s_new_channel(&chan_cfg, &_txHandle, NULL);
    if (err != ESP_OK) {
        log_e("Failed to create I2S TX channel: %d", err);
        return;
    }

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_SAMPLE_RATE_OUT),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)PIN_I2S_SPK_BCLK,
            .ws = (gpio_num_t)PIN_I2S_SPK_LRC,
            .dout = (gpio_num_t)PIN_I2S_SPK_DIN,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    i2s_channel_init_std_mode(_txHandle, &std_cfg);
    i2s_channel_enable(_txHandle);
}

void AudioOut::teardownTx() {
    if (_txHandle) {
        i2s_channel_disable(_txHandle);
        i2s_del_channel(_txHandle);
        _txHandle = nullptr;
    }

    AudioIn::getInstance().init();
    AudioIn::getInstance().startCapture();
}

void AudioOut::setVolume(uint8_t volume) {
    _volumePercent = (volume > 100) ? 100 : volume;
}

void AudioOut::writePcm(const int16_t* samples, size_t count) {
    if (!_initialized || count == 0) return;

    setupTx();
    if (!_txHandle) return;

    size_t bytesWritten = 0;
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
        i2s_channel_write(_txHandle, scaled, currentChunk * 2 * sizeof(int16_t), &bytesWritten, portMAX_DELAY);
    }

    teardownTx();
}

void AudioOut::generateSineTone(uint32_t freqHz, uint32_t durationMs, float gain) {
    if (!_txHandle) return;

    size_t totalSamples = (AUDIO_SAMPLE_RATE_OUT * durationMs) / 1000;
    float effectiveGain = gain * ((float)_volumePercent / 100.0f);

    const size_t CHUNK_SIZE = 128;
    int16_t buffer[CHUNK_SIZE * 2]; // Stereo

    float phaseIncrement = 2.0f * 3.14159265f * freqHz / (float)AUDIO_SAMPLE_RATE_OUT;
    float phase = 0.0f;

    for (size_t i = 0; i < totalSamples; i += CHUNK_SIZE) {
        size_t chunk = (totalSamples - i < CHUNK_SIZE) ? (totalSamples - i) : CHUNK_SIZE;
        for (size_t j = 0; j < chunk; j++) {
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
        i2s_channel_write(_txHandle, buffer, chunk * 2 * sizeof(int16_t), &written, portMAX_DELAY);
    }
}

void AudioOut::playChime(ChimeType type) {
    setupTx();
    switch (type) {
        case ChimeType::WAKE_UP:
            generateSineTone(523, 70, 0.6f);
            generateSineTone(659, 70, 0.7f);
            generateSineTone(784, 120, 0.8f);
            break;

        case ChimeType::CONFIRMATION:
            generateSineTone(784, 80, 0.6f);
            vTaskDelay(pdMS_TO_TICKS(30));
            generateSineTone(1046, 140, 0.75f);
            break;

        case ChimeType::ERROR_ALERT:
            generateSineTone(370, 100, 0.65f);
            vTaskDelay(pdMS_TO_TICKS(40));
            generateSineTone(293, 160, 0.7f);
            break;
    }
    teardownTx();
}

void AudioOut::speakText(const String& englishSpeech) {
    log_i("[TTS Output (English)]: \"%s\"", englishSpeech.c_str());
    synthesizeSpeech(englishSpeech);
}

void AudioOut::synthesizeSpeech(const String& text) {
    setupTx();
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
    } else {
        generateSineTone(523, 60, 0.5f);
        generateSineTone(784, 100, 0.7f);
    }
    teardownTx();
}
