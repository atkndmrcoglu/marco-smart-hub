#include "audio_in.h"
#include <math.h>

AudioIn& AudioIn::getInstance() {
    static AudioIn instance;
    return instance;
}

AudioIn::AudioIn()
    : _initialized(false), _isCapturing(false), _rxHandle(nullptr) {}

bool AudioIn::init() {
    if (_initialized) return true;

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    esp_err_t err = i2s_new_channel(&chan_cfg, NULL, &_rxHandle);
    if (err != ESP_OK) {
        log_e("Failed to allocate I2S RX channel: %d", err);
        return false;
    }

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_SAMPLE_RATE_IN),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)PIN_I2S_MIC_SCK,
            .ws = (gpio_num_t)PIN_I2S_MIC_WS,
            .dout = I2S_GPIO_UNUSED,
            .din = (gpio_num_t)PIN_I2S_MIC_SD,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    err = i2s_channel_init_std_mode(_rxHandle, &std_cfg);
    if (err != ESP_OK) {
        log_e("Failed to init I2S RX std mode: %d", err);
        i2s_del_channel(_rxHandle);
        _rxHandle = nullptr;
        return false;
    }

    _initialized = true;
    log_i("AudioIn (INMP441) initialized on WS:%d, SCK:%d, SD:%d",
          PIN_I2S_MIC_WS, PIN_I2S_MIC_SCK, PIN_I2S_MIC_SD);
    return true;
}

void AudioIn::deinit() {
    if (_rxHandle) {
        if (_isCapturing) {
            i2s_channel_disable(_rxHandle);
            _isCapturing = false;
        }
        i2s_del_channel(_rxHandle);
        _rxHandle = nullptr;
    }
    _initialized = false;
}

void AudioIn::startCapture() {
    if (_initialized && !_isCapturing && _rxHandle) {
        i2s_channel_enable(_rxHandle);
        _isCapturing = true;
    }
}

void AudioIn::stopCapture() {
    if (_initialized && _isCapturing && _rxHandle) {
        i2s_channel_disable(_rxHandle);
        _isCapturing = false;
    }
}

size_t AudioIn::readRawSamples(int16_t* buffer, size_t maxSamples) {
    if (!_initialized || !_isCapturing || !_rxHandle) return 0;
    size_t bytesRead = 0;
    esp_err_t res = i2s_channel_read(_rxHandle, buffer, maxSamples * sizeof(int16_t), &bytesRead, pdMS_TO_TICKS(100));
    if (res != ESP_OK) {
        return 0;
    }
    return bytesRead / sizeof(int16_t);
}

float AudioIn::calculateRMS(const int16_t* buffer, size_t samples) {
    if (samples == 0) return 0.0f;
    int64_t sumSquares = 0;
    for (size_t i = 0; i < samples; i++) {
        sumSquares += (int32_t)buffer[i] * buffer[i];
    }
    return sqrtf((float)sumSquares / samples);
}

bool AudioIn::isVoiceActive(float rms) {
    return rms > WAKE_WORD_ENERGY_THRESHOLD;
}
