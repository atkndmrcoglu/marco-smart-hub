#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "config.h"

// Siri-like English voice assistant for MarcoPod.
// - "Hey Marco" on-device: speech onset -> record -> Whisper STT (needs AI key) -> wake word check -> intent
// - iPhone app Siri orb: iOS speech recognition -> voice_utterance -> same intent engine
// - Spoken English replies via natural TTS stream
class VoicePipeline {
public:
    static VoicePipeline& getInstance();

    void init();
    void startTask();

    void queueExternalUtterance(const String& phrase);
    void processEnglishUtterance(const String& phrase);
    void runHardwareSelfTest();

    bool hasApiKey() const { return _apiKey.length() > 10; }
    void setApiKey(const String& key);

private:
    VoicePipeline();
    static void voiceTaskWrapper(void* param);
    void runVoiceLoop();

    bool detectSpeechOnset(const int16_t* pcm, size_t count);
    size_t recordUtterance(int16_t* out8k, size_t maxSamples, const int16_t* firstChunk, size_t firstCount);
    String transcribeWithWhisper(const int16_t* pcm8k, size_t samples);
    bool extractWakeWordCommand(String& text);

    bool parseAndExecuteIntent(const String& englishText);
    String answerGeneralQuestion(const String& question);
    String askLlm(const String& question);
    String lookupWikipedia(const String& question);
    String fetchWeather();
    void respond(const String& text, bool success = true);
    bool isTurkishSpeech(const String& text);

    TaskHandle_t _taskHandle;
    SemaphoreHandle_t _queueMutex;
    String _pendingUtterance;
    volatile bool _hasPending;
    String _apiKey;
    bool _noKeyHintShown;
};
