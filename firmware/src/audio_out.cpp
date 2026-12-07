#include "audio_out.h"
#include "audio_in.h"
#include "device_state.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <MP3DecoderHelix.h>
#include <math.h>

using namespace libhelix;

static void onTtsMp3Pcm(MP3FrameInfo& info, short* pcmBuffer, size_t sampleCount, void* ref) {
    (void)ref;
    if (sampleCount == 0 || info.samprate <= 0) return;
    AudioOut::getInstance().updateStreamSampleRate((uint32_t)info.samprate);
    AudioOut::getInstance().writeStreamSamples((const int16_t*)pcmBuffer, sampleCount, (uint8_t)info.nChans);
}

static String urlEncodeText(const String& str) {
    String encoded = "";
    char hexBuf[4];
    for (size_t i = 0; i < str.length(); i++) {
        unsigned char c = (unsigned char)str[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            encoded += (char)c;
        } else if (c == ' ') {
            encoded += '+';
        } else {
            snprintf(hexBuf, sizeof(hexBuf), "%%%02X", c);
            encoded += hexBuf;
        }
    }
    return encoded;
}

AudioOut& AudioOut::getInstance() {
    static AudioOut instance;
    return instance;
}

AudioOut::AudioOut()
    : _initialized(false),
      _streaming(false),
      _volumePercent(70),
      _currentSampleRate(AUDIO_SAMPLE_RATE_OUT),
      _txHandle(nullptr) {
    _mutex = xSemaphoreCreateMutex();
}

bool AudioOut::init() {
    _volumePercent = DeviceState::getInstance().getVolume();
    _initialized = true;

    DeviceState::getInstance().registerCallback([this](const DeviceState& s) {
        setVolume(s.isMuted() ? 0 : s.getVolume());
    });

    log_i("AudioOut (MAX98357A) ready on BCLK:%d, LRC:%d, DIN:%d",
          PIN_I2S_SPK_BCLK, PIN_I2S_SPK_LRC, PIN_I2S_SPK_DIN);
    return true;
}

void AudioOut::setupTxLocked(uint32_t sampleRateHz) {
    AudioIn::getInstance().deinit();

    if (_txHandle) {
        i2s_channel_disable(_txHandle);
        i2s_del_channel(_txHandle);
        _txHandle = nullptr;
    }

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 8;
    chan_cfg.dma_frame_num = 512;
    chan_cfg.auto_clear_after_cb = true;

    esp_err_t err = i2s_new_channel(&chan_cfg, &_txHandle, NULL);
    if (err != ESP_OK) {
        log_e("Failed to create I2S TX channel: %d", err);
        return;
    }

    _currentSampleRate = sampleRateHz;
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sampleRateHz),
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

void AudioOut::teardownTxLocked() {
    if (_txHandle) {
        i2s_channel_disable(_txHandle);
        i2s_del_channel(_txHandle);
        _txHandle = nullptr;
    }

    AudioIn::getInstance().init();
    AudioIn::getInstance().startCapture();
}

bool AudioOut::beginStream(uint32_t sampleRateHz) {
    if (!_initialized) return false;
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _streaming = true;
    setupTxLocked(sampleRateHz);
    bool ok = (_txHandle != nullptr);
    if (!ok) _streaming = false;
    xSemaphoreGive(_mutex);
    return ok;
}

void AudioOut::updateStreamSampleRate(uint32_t sampleRateHz) {
    if (sampleRateHz == 0 || sampleRateHz == _currentSampleRate) return;
    if (_streaming && _txHandle) {
        i2s_channel_disable(_txHandle);
        i2s_std_clk_config_t clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sampleRateHz);
        i2s_channel_reconfig_std_clock(_txHandle, &clk_cfg);
        i2s_channel_enable(_txHandle);
        _currentSampleRate = sampleRateHz;
    }
}

void AudioOut::writeStreamSamples(const int16_t* samples, size_t sampleCount, uint8_t channels) {
    if (!_streaming || !_txHandle || sampleCount == 0) return;

    float gain = (float)_volumePercent / 100.0f;
    gain = gain * gain;

    const size_t CHUNK_FRAMES = 256;
    int16_t stereoBuf[CHUNK_FRAMES * 2];
    size_t written = 0;

    if (channels >= 2) {
        size_t totalFrames = sampleCount / 2;
        for (size_t f = 0; f < totalFrames; f += CHUNK_FRAMES) {
            size_t chunk = (totalFrames - f < CHUNK_FRAMES) ? (totalFrames - f) : CHUNK_FRAMES;
            for (size_t j = 0; j < chunk * 2; j++) {
                stereoBuf[j] = (int16_t)(samples[f * 2 + j] * gain);
            }
            i2s_channel_write(_txHandle, stereoBuf, chunk * 2 * sizeof(int16_t), &written, pdMS_TO_TICKS(500));
        }
    } else {
        for (size_t f = 0; f < sampleCount; f += CHUNK_FRAMES) {
            size_t chunk = (sampleCount - f < CHUNK_FRAMES) ? (sampleCount - f) : CHUNK_FRAMES;
            for (size_t j = 0; j < chunk; j++) {
                int16_t v = (int16_t)(samples[f + j] * gain);
                stereoBuf[j * 2] = v;
                stereoBuf[j * 2 + 1] = v;
            }
            i2s_channel_write(_txHandle, stereoBuf, chunk * 2 * sizeof(int16_t), &written, pdMS_TO_TICKS(500));
        }
    }
}

void AudioOut::endStream() {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    if (_streaming) {
        _streaming = false;
        teardownTxLocked();
    }
    xSemaphoreGive(_mutex);
}

void AudioOut::setVolume(uint8_t volume) {
    _volumePercent = (volume > 100) ? 100 : volume;
}

void AudioOut::writePcm(const int16_t* samples, size_t count) {
    if (!_initialized || count == 0 || _streaming) return;

    xSemaphoreTake(_mutex, portMAX_DELAY);
    setupTxLocked(AUDIO_SAMPLE_RATE_OUT);
    if (_txHandle) {
        size_t bytesWritten = 0;
        float gain = (float)_volumePercent / 100.0f;

        const size_t CHUNK = 256;
        int16_t scaled[CHUNK * 2];
        for (size_t i = 0; i < count; i += CHUNK) {
            size_t currentChunk = (count - i < CHUNK) ? (count - i) : CHUNK;
            for (size_t j = 0; j < currentChunk; j++) {
                int16_t val = (int16_t)(samples[i + j] * gain);
                scaled[j * 2] = val;
                scaled[j * 2 + 1] = val;
            }
            i2s_channel_write(_txHandle, scaled, currentChunk * 2 * sizeof(int16_t), &bytesWritten, portMAX_DELAY);
        }
    }
    teardownTxLocked();
    xSemaphoreGive(_mutex);
}

void AudioOut::generateSineToneLocked(uint32_t freqHz, uint32_t durationMs, float gain) {
    if (!_txHandle) return;

    size_t totalSamples = (AUDIO_SAMPLE_RATE_OUT * durationMs) / 1000;
    float effectiveGain = gain * ((float)_volumePercent / 100.0f);

    const size_t CHUNK_SIZE = 128;
    int16_t buffer[CHUNK_SIZE * 2];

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

            buffer[j * 2] = sample;
            buffer[j * 2 + 1] = sample;
        }
        size_t written = 0;
        i2s_channel_write(_txHandle, buffer, chunk * 2 * sizeof(int16_t), &written, portMAX_DELAY);
    }
}

void AudioOut::playChime(ChimeType type) {
    if (_streaming) return;
    xSemaphoreTake(_mutex, portMAX_DELAY);
    setupTxLocked(AUDIO_SAMPLE_RATE_OUT);
    switch (type) {
        case ChimeType::WAKE_UP:
            generateSineToneLocked(523, 65, 0.6f);
            generateSineToneLocked(659, 65, 0.7f);
            generateSineToneLocked(784, 110, 0.8f);
            break;

        case ChimeType::CONFIRMATION:
            generateSineToneLocked(784, 70, 0.6f);
            vTaskDelay(pdMS_TO_TICKS(25));
            generateSineToneLocked(1046, 120, 0.75f);
            break;

        case ChimeType::ERROR_ALERT:
            generateSineToneLocked(370, 90, 0.65f);
            vTaskDelay(pdMS_TO_TICKS(35));
            generateSineToneLocked(293, 140, 0.7f);
            break;
    }
    teardownTxLocked();
    xSemaphoreGive(_mutex);
}

// Natural Siri-Like Spoken English TTS via HTTPS MP3 Stream + Helix Decoder
void AudioOut::speakText(const String& englishSpeech) {
    log_i("[Siri TTS (English)]: \"%s\"", englishSpeech.c_str());
    if (_streaming || englishSpeech.length() == 0) return;

    // When connected to Home Wi-Fi, stream natural spoken English audio!
    if (WiFi.status() == WL_CONNECTED) {
        String clipped = englishSpeech.substring(0, 190);
        String ttsUrl = "https://translate.google.com/translate_tts?ie=UTF-8&tl=en&client=tw-ob&q=" +
                        urlEncodeText(clipped);

        WiFiClientSecure client;
        client.setInsecure();
        HTTPClient http;
        http.setUserAgent("Mozilla/5.0");
        http.setConnectTimeout(4000);
        http.setTimeout(5000);

        if (http.begin(client, ttsUrl)) {
            int code = http.GET();
            if (code == HTTP_CODE_OK) {
                DeviceState::getInstance().setVisualState(VisualState::SIRI_SPEAKING);
                if (beginStream(24000)) {
                    MP3DecoderHelix mp3(onTtsMp3Pcm);
                    mp3.begin();
                    WiFiClient* stream = http.getStreamPtr();
                    uint8_t buf[512];
                    uint32_t lastReadMs = millis();
                    while (http.connected() && (millis() - lastReadMs < 2500)) {
                        int avail = stream->available();
                        if (avail > 0) {
                            int n = stream->readBytes(buf, avail > (int)sizeof(buf) ? (int)sizeof(buf) : avail);
                            if (n > 0) {
                                mp3.write(buf, n);
                                lastReadMs = millis();
                            }
                        } else if (!stream->connected()) {
                            break;
                        } else {
                            vTaskDelay(pdMS_TO_TICKS(5));
                        }
                    }
                    mp3.end();
                    endStream();
                    http.end();
                    return;
                }
            }
            http.end();
        }
    }

    // Offline chime fallback
    synthesizeSpeech(englishSpeech);
}

void AudioOut::synthesizeSpeech(const String& text) {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    setupTxLocked(AUDIO_SAMPLE_RATE_OUT);
    if (text.indexOf("Sorry") >= 0) {
        generateSineToneLocked(370, 90, 0.65f);
        generateSineToneLocked(293, 140, 0.7f);
    } else {
        generateSineToneLocked(587, 70, 0.6f);
        generateSineToneLocked(880, 110, 0.75f);
    }
    teardownTxLocked();
    xSemaphoreGive(_mutex);
}
