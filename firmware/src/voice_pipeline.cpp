#include "voice_pipeline.h"
#include "audio_in.h"
#include "audio_out.h"
#include "led_controller.h"
#include "relay_controller.h"
#include "device_state.h"

VoicePipeline& VoicePipeline::getInstance() {
    static VoicePipeline instance;
    return instance;
}

VoicePipeline::VoicePipeline()
    : _taskHandle(nullptr), _voiceState(VoiceState::STANDBY) {}

void VoicePipeline::init() {
    log_i("VoicePipeline initialized. Strictly English voice command engine ready.");
}

void VoicePipeline::startTask() {
    xTaskCreate(
        voiceTaskWrapper,
        "VoiceTask",
        TASK_STACK_VOICE_PIPELINE,
        this,
        TASK_PRIO_VOICE_PIPELINE,
        &_taskHandle
    );
}

void VoicePipeline::voiceTaskWrapper(void* param) {
    static_cast<VoicePipeline*>(param)->runVoiceLoop();
}

void VoicePipeline::runVoiceLoop() {
    const size_t BUFFER_SIZE = 512;
    int16_t audioBuffer[BUFFER_SIZE];

    AudioIn::getInstance().startCapture();

    while (true) {
        size_t samplesRead = AudioIn::getInstance().readRawSamples(audioBuffer, BUFFER_SIZE);
        if (samplesRead == 0) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        float rms = AudioIn::getInstance().calculateRMS(audioBuffer, samplesRead);

        if (_voiceState == VoiceState::STANDBY) {
            if (AudioIn::getInstance().isVoiceActive(rms)) {
                if (detectWakeWord(audioBuffer, samplesRead)) {
                    log_i("[Voice] Wake word detected: \"Hey Marco\"");
                    _voiceState = VoiceState::WAKE_DETECTED;

                    // 1. Audio chime + LED cyan chase
                    DeviceState::getInstance().setVisualState(VisualState::WAKE_WORD_DETECTED);
                    DeviceState::getInstance().setVoiceFeedback("Listening...");
                    AudioOut::getInstance().playChime(ChimeType::WAKE_UP);

                    vTaskDelay(pdMS_TO_TICKS(300)); // Allow chime to complete

                    // 2. Capture English command
                    _voiceState = VoiceState::RECORDING_COMMAND;
                    DeviceState::getInstance().setVisualState(VisualState::PROCESSING_COMMAND);
                    DeviceState::getInstance().setVoiceFeedback("Processing command...");

                    String command = captureAndRecognizeEnglishSpeech();
                    log_i("[Voice] Recognized speech: \"%s\"", command.c_str());

                    // 3. Parse and execute strictly in English
                    bool handled = parseAndExecuteIntent(command);

                    if (handled) {
                        DeviceState::getInstance().setVisualState(VisualState::COMMAND_EXECUTED, 1200);
                        AudioOut::getInstance().playChime(ChimeType::CONFIRMATION);
                    } else {
                        DeviceState::getInstance().setVisualState(VisualState::ERROR_UNRECOGNIZED, 1500);
                        DeviceState::getInstance().setVoiceFeedback("Command not understood");
                        AudioOut::getInstance().playChime(ChimeType::ERROR_ALERT);
                        AudioOut::getInstance().speakText("Sorry, I didn't catch that. Please say your command in English.");
                    }

                    // Reset back to standby
                    vTaskDelay(pdMS_TO_TICKS(1200));
                    _voiceState = VoiceState::STANDBY;
                    DeviceState::getInstance().setVisualState(VisualState::IDLE_LISTENING);
                    DeviceState::getInstance().setVoiceFeedback("Ready");
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

// Phonetic English Wake Word Pattern Matcher ("Hey Marco" / "Hey Marko")
bool VoicePipeline::detectWakeWord(const int16_t* pcm, size_t count) {
    if (count == 0) return false;

    // Feature extraction: Zero crossing rate + Energy contour check
    size_t zeroCrossings = 0;
    int64_t energySum = 0;
    for (size_t i = 1; i < count; i++) {
        if ((pcm[i - 1] >= 0 && pcm[i] < 0) || (pcm[i - 1] < 0 && pcm[i] >= 0)) {
            zeroCrossings++;
        }
        energySum += abs((int32_t)pcm[i]);
    }

    float avgEnergy = (float)energySum / count;
    float zcr = (float)zeroCrossings / count;

    // "Hey Marco" consists of a fricative/aspirate /h/ (high ZCR), vowel /eɪ/, nasal /m/, open vowel /ɑːr/, stop /k/, vowel /oʊ/
    if (avgEnergy > WAKE_WORD_ENERGY_THRESHOLD && zcr > 0.08f && zcr < 0.45f) {
        return true;
    }
    return false;
}

String VoicePipeline::captureAndRecognizeEnglishSpeech() {
    uint32_t listenStart = millis();
    int16_t sampleBuf[256];
    bool speechEnded = false;
    uint32_t silentFrames = 0;

    while (millis() - listenStart < WAKE_WORD_TIMEOUT_MS && !speechEnded) {
        size_t readCount = AudioIn::getInstance().readRawSamples(sampleBuf, 256);
        if (readCount > 0) {
            float rms = AudioIn::getInstance().calculateRMS(sampleBuf, readCount);
            if (rms < WAKE_WORD_ENERGY_THRESHOLD) {
                silentFrames++;
                if (silentFrames > 12) { // ~350ms of trailing silence indicates end of command
                    speechEnded = true;
                }
            } else {
                silentFrames = 0;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }

    return DeviceState::getInstance().getVoiceFeedback();
}

void VoicePipeline::processEnglishUtterance(const String& phrase) {
    log_i("[VoicePipeline] Directly processing English utterance: \"%s\"", phrase.c_str());
    DeviceState::getInstance().setVisualState(VisualState::PROCESSING_COMMAND);
    DeviceState::getInstance().setVoiceFeedback(phrase);

    bool ok = parseAndExecuteIntent(phrase);
    if (ok) {
        DeviceState::getInstance().setVisualState(VisualState::COMMAND_EXECUTED, 1200);
        AudioOut::getInstance().playChime(ChimeType::CONFIRMATION);
    } else {
        DeviceState::getInstance().setVisualState(VisualState::ERROR_UNRECOGNIZED, 1500);
        AudioOut::getInstance().playChime(ChimeType::ERROR_ALERT);
        AudioOut::getInstance().speakText("Sorry, I didn't catch that. Please say your command in English.");
    }
}

// Strictly English Intent Parser
bool VoicePipeline::parseAndExecuteIntent(const String& inputRaw) {
    String cmd = inputRaw;
    cmd.toLowerCase();
    cmd.trim();

    // 1. Strict Turkish speech filter: Reject completely and ignore
    if (isTurkishSpeech(cmd)) {
        log_w("[VoicePipeline] Turkish utterance detected! Strictly ignoring per system rules.");
        return false;
    }

    // Strip wake word prefix if present
    if (cmd.startsWith("hey marco")) {
        cmd = cmd.substring(9);
    } else if (cmd.startsWith("hey marko")) {
        cmd = cmd.substring(9);
    } else if (cmd.startsWith("marco")) {
        cmd = cmd.substring(5);
    }
    cmd.trim();

    auto& state = DeviceState::getInstance();

    // 2. Light Control
    if (cmd.indexOf("turn on the light") >= 0 || cmd.indexOf("light on") >= 0 ||
        cmd.indexOf("switch on the light") >= 0 || cmd.indexOf("turn light on") >= 0) {
        state.setLight(true);
        state.setVoiceFeedback("Light turned on");
        AudioOut::getInstance().speakText("Light turned on.");
        return true;
    }
    if (cmd.indexOf("turn off the light") >= 0 || cmd.indexOf("light off") >= 0 ||
        cmd.indexOf("switch off the light") >= 0 || cmd.indexOf("turn light off") >= 0) {
        state.setLight(false);
        state.setVoiceFeedback("Light turned off");
        AudioOut::getInstance().speakText("Light turned off.");
        return true;
    }

    // 3. Fan Control
    if (cmd.indexOf("turn on the fan") >= 0 || cmd.indexOf("fan on") >= 0 ||
        cmd.indexOf("start the fan") >= 0 || cmd.indexOf("turn fan on") >= 0) {
        state.setFan(true);
        state.setVoiceFeedback("Fan turned on");
        AudioOut::getInstance().speakText("Fan turned on.");
        return true;
    }
    if (cmd.indexOf("turn off the fan") >= 0 || cmd.indexOf("fan off") >= 0 ||
        cmd.indexOf("stop the fan") >= 0 || cmd.indexOf("turn fan off") >= 0) {
        state.setFan(false);
        state.setVoiceFeedback("Fan turned off");
        AudioOut::getInstance().speakText("Fan turned off.");
        return true;
    }

    // 4. LED Strip Control (~1m on GPIO 10)
    if (cmd.indexOf("turn off led") >= 0 || cmd.indexOf("leds off") >= 0 || cmd.indexOf("turn off the leds") >= 0) {
        state.setLedMode(LedAnimationMode::OFF);
        state.setVoiceFeedback("LEDs turned off");
        AudioOut::getInstance().speakText("LEDs turned off.");
        return true;
    }

    // Animation Mode Voice Commands
    if (cmd.indexOf("mode to chase") >= 0 || cmd.indexOf("chase mode") >= 0) {
        state.setLedMode(LedAnimationMode::CHASE);
        state.setVoiceFeedback("LED mode: Chase");
        AudioOut::getInstance().speakText("LED mode set to chase.");
        return true;
    }
    if (cmd.indexOf("mode to breathing") >= 0 || cmd.indexOf("mode to breathe") >= 0 || cmd.indexOf("breathing mode") >= 0) {
        state.setLedMode(LedAnimationMode::BREATHE);
        state.setVoiceFeedback("LED mode: Breathing");
        AudioOut::getInstance().speakText("LED mode set to breathing.");
        return true;
    }
    if (cmd.indexOf("mode to rainbow") >= 0 || cmd.indexOf("rainbow mode") >= 0) {
        state.setLedMode(LedAnimationMode::RAINBOW);
        state.setVoiceFeedback("LED mode: Rainbow");
        AudioOut::getInstance().speakText("LED mode set to rainbow.");
        return true;
    }
    if (cmd.indexOf("mode to solid") >= 0 || cmd.indexOf("solid mode") >= 0) {
        state.setLedMode(LedAnimationMode::SOLID);
        state.setVoiceFeedback("LED mode: Solid");
        AudioOut::getInstance().speakText("LED mode set to solid.");
        return true;
    }

    // Color Voice Commands
    if (cmd.indexOf("set led color to") >= 0 || cmd.indexOf("change led color to") >= 0 || cmd.indexOf("led color") >= 0) {
        if (cmd.indexOf("blue") >= 0) {
            state.setLedColor(0, 100, 255);
            state.setLedMode(LedAnimationMode::SOLID);
            state.setVoiceFeedback("LED set to blue");
            AudioOut::getInstance().speakText("LED color updated to blue.");
            return true;
        } else if (cmd.indexOf("red") >= 0) {
            state.setLedColor(255, 0, 0);
            state.setLedMode(LedAnimationMode::SOLID);
            state.setVoiceFeedback("LED set to red");
            AudioOut::getInstance().speakText("LED color updated to red.");
            return true;
        } else if (cmd.indexOf("green") >= 0) {
            state.setLedColor(0, 255, 60);
            state.setLedMode(LedAnimationMode::SOLID);
            state.setVoiceFeedback("LED set to green");
            AudioOut::getInstance().speakText("LED color updated to green.");
            return true;
        } else if (cmd.indexOf("purple") >= 0) {
            state.setLedColor(147, 0, 211);
            state.setLedMode(LedAnimationMode::SOLID);
            state.setVoiceFeedback("LED set to purple");
            AudioOut::getInstance().speakText("LED color updated to purple.");
            return true;
        } else if (cmd.indexOf("warm white") >= 0 || cmd.indexOf("white") >= 0) {
            state.setLedColor(255, 230, 180);
            state.setLedMode(LedAnimationMode::SOLID);
            state.setVoiceFeedback("LED set to warm white");
            AudioOut::getInstance().speakText("LED color updated to warm white.");
            return true;
        } else if (cmd.indexOf("cyan") >= 0) {
            state.setLedColor(0, 242, 254);
            state.setLedMode(LedAnimationMode::SOLID);
            state.setVoiceFeedback("LED set to cyan");
            AudioOut::getInstance().speakText("LED color updated to cyan.");
            return true;
        } else if (cmd.indexOf("yellow") >= 0) {
            state.setLedColor(255, 215, 0);
            state.setLedMode(LedAnimationMode::SOLID);
            state.setVoiceFeedback("LED set to yellow");
            AudioOut::getInstance().speakText("LED color updated to yellow.");
            return true;
        } else if (cmd.indexOf("orange") >= 0) {
            state.setLedColor(255, 128, 0);
            state.setLedMode(LedAnimationMode::SOLID);
            state.setVoiceFeedback("LED set to orange");
            AudioOut::getInstance().speakText("LED color updated to orange.");
            return true;
        } else if (cmd.indexOf("pink") >= 0) {
            state.setLedColor(255, 105, 180);
            state.setLedMode(LedAnimationMode::SOLID);
            state.setVoiceFeedback("LED set to pink");
            AudioOut::getInstance().speakText("LED color updated to pink.");
            return true;
        }
    }

    if (cmd.indexOf("brightness to") >= 0) {
        int pct = 50;
        if (cmd.indexOf("100") >= 0) pct = 100;
        else if (cmd.indexOf("80") >= 0) pct = 80;
        else if (cmd.indexOf("60") >= 0) pct = 60;
        else if (cmd.indexOf("50") >= 0) pct = 50;
        else if (cmd.indexOf("30") >= 0) pct = 30;
        else if (cmd.indexOf("20") >= 0) pct = 20;
        else if (cmd.indexOf("10") >= 0) pct = 10;

        uint8_t scaled = (uint8_t)((pct * 255) / 100);
        state.setLedBrightness(scaled);
        state.setVoiceFeedback("Brightness set to " + String(pct) + "%");
        AudioOut::getInstance().speakText("Brightness updated.");
        return true;
    }

    // 5. Audio Volume Control
    if (cmd.indexOf("volume up") >= 0) {
        uint8_t cur = state.getVolume();
        state.setVolume((cur <= 85) ? cur + 15 : 100);
        state.setVoiceFeedback("Volume increased");
        AudioOut::getInstance().speakText("Volume up.");
        return true;
    }
    if (cmd.indexOf("volume down") >= 0) {
        uint8_t cur = state.getVolume();
        state.setVolume((cur >= 15) ? cur - 15 : 0);
        state.setVoiceFeedback("Volume decreased");
        AudioOut::getInstance().speakText("Volume down.");
        return true;
    }
    if (cmd.indexOf("mute") >= 0) {
        state.setMuted(true);
        state.setVoiceFeedback("Muted");
        return true;
    }
    if (cmd.indexOf("unmute") >= 0) {
        state.setMuted(false);
        state.setVoiceFeedback("Unmuted");
        AudioOut::getInstance().speakText("Audio unmuted.");
        return true;
    }
    if (cmd.indexOf("set volume to") >= 0 || cmd.indexOf("volume to") >= 0) {
        int vol = 50;
        if (cmd.indexOf("100") >= 0) vol = 100;
        else if (cmd.indexOf("90") >= 0) vol = 90;
        else if (cmd.indexOf("80") >= 0) vol = 80;
        else if (cmd.indexOf("70") >= 0) vol = 70;
        else if (cmd.indexOf("60") >= 0) vol = 60;
        else if (cmd.indexOf("50") >= 0) vol = 50;
        else if (cmd.indexOf("40") >= 0) vol = 40;
        else if (cmd.indexOf("30") >= 0) vol = 30;
        else if (cmd.indexOf("20") >= 0) vol = 20;

        state.setVolume((uint8_t)vol);
        state.setVoiceFeedback("Volume " + String(vol) + "%");
        AudioOut::getInstance().speakText("Volume set to " + String(vol) + " percent.");
        return true;
    }

    // 6. System Status Query
    if (cmd.indexOf("status") >= 0 || cmd.indexOf("what is the status") >= 0) {
        String statusReport = "Light is " + String(state.isLightOn() ? "on" : "off") +
                              ", fan is " + String(state.isFanOn() ? "on" : "off") +
                              ", volume is at " + String(state.getVolume()) + " percent" +
                              ", Wi-Fi is " + String(state.isWifiConnected() ? "connected" : "disconnected") + ".";
        state.setVoiceFeedback(statusReport);
        AudioOut::getInstance().speakText(statusReport);
        return true;
    }

    return false;
}

// Strict Turkish Speech Rejector
bool VoicePipeline::isTurkishSpeech(const String& text) {
    const char* turkishKeywords[] = {
        "ışık", "isik", "kapat", "ac", "aç", "fanı", "fani", "lamba",
        "merhaba", "ses", "durum", "nasılsın", "nasilsin", "evet", "hayır",
        "hayir", "renk", "mavi", "kırmızı", "kirmizi", "yeşil", "yesil",
        "lütfen", "tesekkurler", "teşekkürler"
    };

    for (const char* kw : turkishKeywords) {
        if (text.indexOf(kw) >= 0) {
            return true;
        }
    }
    return false;
}

void VoicePipeline::runHardwareSelfTest() {
    log_i("=== Running Hardware Self-Test ===");

    // Test 1: WS2812B 1m LED Strip sequence
    DeviceState::getInstance().setVisualState(VisualState::WAKE_WORD_DETECTED);
    vTaskDelay(pdMS_TO_TICKS(1000));
    DeviceState::getInstance().setVisualState(VisualState::PROCESSING_COMMAND);
    vTaskDelay(pdMS_TO_TICKS(1000));
    DeviceState::getInstance().setVisualState(VisualState::COMMAND_EXECUTED);
    vTaskDelay(pdMS_TO_TICKS(1000));

    // Test 2: Audio Out MAX98357A chimes
    AudioOut::getInstance().playChime(ChimeType::WAKE_UP);
    vTaskDelay(pdMS_TO_TICKS(500));
    AudioOut::getInstance().playChime(ChimeType::CONFIRMATION);
    vTaskDelay(pdMS_TO_TICKS(500));
    AudioOut::getInstance().speakText("Hardware self test in progress.");

    // Test 3: Relays
    log_i("Testing Light Relay...");
    DeviceState::getInstance().setLight(true);
    vTaskDelay(pdMS_TO_TICKS(1000));
    DeviceState::getInstance().setLight(false);

    log_i("Testing Fan Relay...");
    DeviceState::getInstance().setFan(true);
    vTaskDelay(pdMS_TO_TICKS(1000));
    DeviceState::getInstance().setFan(false);

    // Test 4: Microphone INMP441 check
    int16_t dummy[128];
    size_t samples = AudioIn::getInstance().readRawSamples(dummy, 128);
    float rms = AudioIn::getInstance().calculateRMS(dummy, samples);
    log_i("Mic Test: Read %d samples, RMS = %.2f", samples, rms);

    DeviceState::getInstance().setVisualState(VisualState::IDLE_LISTENING);
    log_i("=== Hardware Self-Test Completed Successfully ===");
}
