#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <functional>
#include <vector>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// Visual / Voice States for WS2812B Addressable LED Strip (~1m on GPIO 10)
enum class VisualState {
    BLE_PAIRING,        // Smooth undulating violet/blue dual-wave
    IDLE_LISTENING,     // Subtle dim breathing standby glow (or off)
    WAKE_WORD_DETECTED, // Siri multi-color aurora swirl
    PROCESSING_COMMAND, // Siri thinking cyan/magenta/amber shimmer
    SIRI_SPEAKING,      // Siri speaking dynamic multi-color wave
    COMMAND_EXECUTED,   // Brief emerald green confirmation flash
    ERROR_UNRECOGNIZED, // Brief ruby red alert pulse
    CUSTOM_COLOR        // User defined solid / animation
};

// LED Animation Modes (when not overridden by transient visual states)
enum class LedAnimationMode {
    SOLID,
    BREATHE,
    CHASE,
    RAINBOW,
    PULSE,
    OFF
};

// Global thread-safe device state model
class DeviceState {
public:
    static DeviceState& getInstance();

    void init();
    void flushNvsIfDirty();

    // Getters
    bool isLightOn() const;
    bool isFanOn() const;
    uint8_t getVolume() const;
    bool isMuted() const;
    void getLedColor(uint8_t& r, uint8_t& g, uint8_t& b) const;
    uint8_t getLedBrightness() const;
    LedAnimationMode getLedMode() const;
    VisualState getVisualState() const;
    String getVoiceFeedback() const;
    bool isWifiConnected() const;
    String getIpAddress() const;
    String getWifiSsid() const;
    int getWifiRssi() const;
    bool isBleConnected() const;
    bool isMusicPlaying() const;
    String getMusicTitle() const;
    String getMusicUrl() const;
    int getMusicPreset() const;

    // Setters
    void setLight(bool state, bool notify = true);
    void setFan(bool state, bool notify = true);
    void setVolume(uint8_t volume, bool notify = true);
    void setMuted(bool mute, bool notify = true);
    void setLedColor(uint8_t r, uint8_t g, uint8_t b, bool notify = true);
    void setLedBrightness(uint8_t brightness, bool notify = true);
    void setLedMode(LedAnimationMode mode, bool notify = true);
    void setVisualState(VisualState state, uint32_t durationMs = 0);
    void setVoiceFeedback(const String& feedback);
    void setWifiStatus(bool connected, const String& ip = "", const String& ssid = "", int rssi = 0);
    void setBleConnected(bool connected);
    void setMusicState(bool playing, const String& title = "", const String& url = "", int preset = -1, bool notify = true);

    // Serialization
    String toJson() const;
    bool updateFromJson(const String& jsonStr);

    // Observers
    using StateChangeCallback = std::function<void(const DeviceState&)>;
    void registerCallback(StateChangeCallback cb);

private:
    DeviceState();
    ~DeviceState() = default;
    DeviceState(const DeviceState&) = delete;
    DeviceState& operator=(const DeviceState&) = delete;

    void notifyObservers();
    void markNvsDirty();
    void saveToNvs();
    void loadFromNvs();

    mutable SemaphoreHandle_t _mutex;
    bool _nvsDirty;
    uint32_t _lastNvsChangeMs;

    bool _lightOn;
    bool _fanOn;
    uint8_t _volume; // 0 - 100
    bool _isMuted;
    uint8_t _ledR;
    uint8_t _ledG;
    uint8_t _ledB;
    uint8_t _ledBrightness; // 0 - 255
    LedAnimationMode _ledMode;
    bool _userCustomizedLed;
    VisualState _visualState;
    uint32_t _visualStateExpiryMs;
    String _voiceFeedback;

    bool _wifiConnected;
    String _ipAddress;
    String _wifiSsid;
    int _wifiRssi;
    bool _bleConnected;

    bool _musicPlaying;
    String _musicTitle;
    String _musicUrl;
    int _musicPreset;

    std::vector<StateChangeCallback> _callbacks;
};
