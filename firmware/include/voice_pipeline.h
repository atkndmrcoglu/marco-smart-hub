#pragma once

#include <Arduino.h>
#include "config.h"

enum class VoiceState {
    STANDBY,
    WAKE_DETECTED,
    RECORDING_COMMAND,
    PARSING_INTENT,
    EXECUTING,
    ERROR_REJECTED
};

class VoicePipeline {
public:
    static VoicePipeline& getInstance();

    void init();
    void startTask();

    // Trigger command processing programmatically (e.g. for testing / simulation)
    void processEnglishUtterance(const String& phrase);

    // Hardware self-test
    void runHardwareSelfTest();

private:
    VoicePipeline();
    static void voiceTaskWrapper(void* param);
    void runVoiceLoop();

    bool detectWakeWord(const int16_t* pcm, size_t count);
    String captureAndRecognizeEnglishSpeech();
    bool parseAndExecuteIntent(const String& englishText);

    bool isTurkishSpeech(const String& text);

    TaskHandle_t _taskHandle;
    VoiceState _voiceState;
};
