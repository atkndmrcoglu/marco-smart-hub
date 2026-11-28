#include "audio_in.h"
#include <math.h>

AudioIn& AudioIn::getInstance() {
    static AudioIn instance;
    return instance;
}

AudioIn::AudioIn()
    : _initialized(false), _isCapturing(false), _i2sPort(I2S_NUM_0) {}

bool AudioIn::init() {
    i2s_config_t i2s_config = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
        .sample_rate = AUDIO_SAMPLE_RATE_IN,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = AUDIO_DMA_BUF_COUNT,
        .dma_buf_len = AUDIO_DMA_BUF_LEN,
        .use_apll = false,
        .tx_desc_auto_clear = false,
        .fixed_mclk = 0
    };

    i2s_pin_config_t pin_config = {
        .bck_io_num = PIN_I2S_MIC_SCK, // GPIO 5
        .ws_io_num = PIN_I2S_MIC_WS,   // GPIO 4
        .data_out_num = I2S_PIN_NO_CHANGE,
        .data_in_num = PIN_I2S_MIC_SD  // GPIO 6
    };

    esp_err_t err = i2s_driver_install(_i2sPort, &i2s_config, 0, NULL);
    if (err != ESP_OK) {
        log_e("Failed to install I2S driver for Mic: %d", err);
        return false;
    }

    err = i2s_set_pin(_i2sPort, &pin_config);
    if (err != ESP_OK) {
        log_e("Failed to set I2S pins for Mic: %d", err);
        return false;
    }

    i2s_zero_dma_buffer(_i2sPort);
    _initialized = true;
    log_i("AudioIn (INMP441) initialized on WS:%d, SCK:%d, SD:%d",
          PIN_I2S_MIC_WS, PIN_I2S_MIC_SCK, PIN_I2S_MIC_SD);
    return true;
}

void AudioIn::startCapture() {
    if (_initialized && !_isCapturing) {
        i2s_start(_i2sPort);
        _isCapturing = true;
    }
}

void AudioIn::stopCapture() {
    if (_initialized && _isCapturing) {
        i2s_stop(_i2sPort);
        _isCapturing = false;
    }
}

size_t AudioIn::readRawSamples(int16_t* buffer, size_t maxSamples) {
    if (!_initialized) return 0;
    size_t bytesRead = 0;
    esp_err_t res = i2s_read(_i2sPort, buffer, maxSamples * sizeof(int16_t), &bytesRead, pdMS_TO_TICKS(100));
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
