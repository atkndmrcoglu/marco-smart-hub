#include "device_state.h"
#include "config.h"
#include <Preferences.h>

static Preferences prefs;

DeviceState& DeviceState::getInstance() {
    static DeviceState instance;
    return instance;
}

DeviceState::DeviceState()
    : _lightOn(false),
      _fanOn(false),
      _volume(70),
      _isMuted(false),
      _ledR(0),
      _ledG(242),
      _ledB(254),
      _ledBrightness(LED_DEFAULT_BRIGHTNESS),
      _ledMode(LedAnimationMode::BREATHE),
      _visualState(VisualState::BLE_PAIRING),
      _visualStateExpiryMs(0),
      _voiceFeedback("Ready"),
      _wifiConnected(false),
      _ipAddress("0.0.0.0"),
      _wifiSsid(""),
      _wifiRssi(0),
      _bleConnected(false) {
    _mutex = xSemaphoreCreateMutex();
}

void DeviceState::init() {
    loadFromNvs();
}

void DeviceState::loadFromNvs() {
    prefs.begin(NVS_NAMESPACE_CONFIG, true);
    _lightOn = prefs.getBool(NVS_KEY_LIGHT_STATE, false);
    _fanOn = prefs.getBool(NVS_KEY_FAN_STATE, false);
    _volume = prefs.getUChar(NVS_KEY_VOLUME, 70);
    _ledR = prefs.getUChar(NVS_KEY_LED_R, 0);
    _ledG = prefs.getUChar(NVS_KEY_LED_G, 242);
    _ledB = prefs.getUChar(NVS_KEY_LED_B, 254);
    _ledBrightness = prefs.getUChar(NVS_KEY_LED_BRIGHT, LED_DEFAULT_BRIGHTNESS);
    prefs.end();
}

void DeviceState::saveToNvs() {
    prefs.begin(NVS_NAMESPACE_CONFIG, false);
    prefs.putBool(NVS_KEY_LIGHT_STATE, _lightOn);
    prefs.putBool(NVS_KEY_FAN_STATE, _fanOn);
    prefs.putUChar(NVS_KEY_VOLUME, _volume);
    prefs.putUChar(NVS_KEY_LED_R, _ledR);
    prefs.putUChar(NVS_KEY_LED_G, _ledG);
    prefs.putUChar(NVS_KEY_LED_B, _ledB);
    prefs.putUChar(NVS_KEY_LED_BRIGHT, _ledBrightness);
    prefs.end();
}

bool DeviceState::isLightOn() const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    bool val = _lightOn;
    xSemaphoreGive(_mutex);
    return val;
}

bool DeviceState::isFanOn() const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    bool val = _fanOn;
    xSemaphoreGive(_mutex);
    return val;
}

uint8_t DeviceState::getVolume() const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    uint8_t val = _volume;
    xSemaphoreGive(_mutex);
    return val;
}

bool DeviceState::isMuted() const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    bool val = _isMuted;
    xSemaphoreGive(_mutex);
    return val;
}

void DeviceState::getLedColor(uint8_t& r, uint8_t& g, uint8_t& b) const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    r = _ledR;
    g = _ledG;
    b = _ledB;
    xSemaphoreGive(_mutex);
}

uint8_t DeviceState::getLedBrightness() const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    uint8_t val = _ledBrightness;
    xSemaphoreGive(_mutex);
    return val;
}

LedAnimationMode DeviceState::getLedMode() const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    LedAnimationMode val = _ledMode;
    xSemaphoreGive(_mutex);
    return val;
}

VisualState DeviceState::getVisualState() const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    VisualState val = _visualState;
    if (_visualStateExpiryMs > 0 && millis() > _visualStateExpiryMs) {
        // Expiry reached, revert to idle or pairing
        val = _wifiConnected ? VisualState::IDLE_LISTENING : VisualState::BLE_PAIRING;
    }
    xSemaphoreGive(_mutex);
    return val;
}

String DeviceState::getVoiceFeedback() const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    String val = _voiceFeedback;
    xSemaphoreGive(_mutex);
    return val;
}

bool DeviceState::isWifiConnected() const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    bool val = _wifiConnected;
    xSemaphoreGive(_mutex);
    return val;
}

String DeviceState::getIpAddress() const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    String val = _ipAddress;
    xSemaphoreGive(_mutex);
    return val;
}

String DeviceState::getWifiSsid() const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    String val = _wifiSsid;
    xSemaphoreGive(_mutex);
    return val;
}

int DeviceState::getWifiRssi() const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    int val = _wifiRssi;
    xSemaphoreGive(_mutex);
    return val;
}

bool DeviceState::isBleConnected() const {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    bool val = _bleConnected;
    xSemaphoreGive(_mutex);
    return val;
}

void DeviceState::setLight(bool state, bool notify) {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    if (_lightOn != state) {
        _lightOn = state;
        xSemaphoreGive(_mutex);
        saveToNvs();
        if (notify) notifyObservers();
    } else {
        xSemaphoreGive(_mutex);
    }
}

void DeviceState::setFan(bool state, bool notify) {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    if (_fanOn != state) {
        _fanOn = state;
        xSemaphoreGive(_mutex);
        saveToNvs();
        if (notify) notifyObservers();
    } else {
        xSemaphoreGive(_mutex);
    }
}

void DeviceState::setVolume(uint8_t volume, bool notify) {
    if (volume > 100) volume = 100;
    xSemaphoreTake(_mutex, portMAX_DELAY);
    if (_volume != volume) {
        _volume = volume;
        xSemaphoreGive(_mutex);
        saveToNvs();
        if (notify) notifyObservers();
    } else {
        xSemaphoreGive(_mutex);
    }
}

void DeviceState::setMuted(bool mute, bool notify) {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    if (_isMuted != mute) {
        _isMuted = mute;
        xSemaphoreGive(_mutex);
        if (notify) notifyObservers();
    } else {
        xSemaphoreGive(_mutex);
    }
}

void DeviceState::setLedColor(uint8_t r, uint8_t g, uint8_t b, bool notify) {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _ledR = r;
    _ledG = g;
    _ledB = b;
    xSemaphoreGive(_mutex);
    saveToNvs();
    if (notify) notifyObservers();
}

void DeviceState::setLedBrightness(uint8_t brightness, bool notify) {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _ledBrightness = brightness;
    xSemaphoreGive(_mutex);
    saveToNvs();
    if (notify) notifyObservers();
}

void DeviceState::setLedMode(LedAnimationMode mode, bool notify) {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _ledMode = mode;
    xSemaphoreGive(_mutex);
    if (notify) notifyObservers();
}

void DeviceState::setVisualState(VisualState state, uint32_t durationMs) {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _visualState = state;
    _visualStateExpiryMs = (durationMs > 0) ? (millis() + durationMs) : 0;
    xSemaphoreGive(_mutex);
}

void DeviceState::setVoiceFeedback(const String& feedback) {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _voiceFeedback = feedback;
    xSemaphoreGive(_mutex);
    notifyObservers();
}

void DeviceState::setWifiStatus(bool connected, const String& ip, const String& ssid, int rssi) {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _wifiConnected = connected;
    _ipAddress = ip;
    _wifiSsid = ssid;
    _wifiRssi = rssi;
    if (_visualState == VisualState::BLE_PAIRING && connected) {
        _visualState = VisualState::IDLE_LISTENING;
    }
    xSemaphoreGive(_mutex);
    notifyObservers();
}

void DeviceState::setBleConnected(bool connected) {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _bleConnected = connected;
    xSemaphoreGive(_mutex);
    notifyObservers();
}

void DeviceState::registerCallback(StateChangeCallback cb) {
    xSemaphoreTake(_mutex, portMAX_DELAY);
    _callbacks.push_back(cb);
    xSemaphoreGive(_mutex);
}

void DeviceState::notifyObservers() {
    std::vector<StateChangeCallback> callbacksCopy;
    xSemaphoreTake(_mutex, portMAX_DELAY);
    callbacksCopy = _callbacks;
    xSemaphoreGive(_mutex);

    for (auto& cb : callbacksCopy) {
        if (cb) cb(*this);
    }
}

String DeviceState::toJson() const {
    JsonDocument doc;
    xSemaphoreTake(_mutex, portMAX_DELAY);
    doc["light"] = _lightOn;
    doc["fan"] = _fanOn;
    doc["volume"] = _volume;
    doc["muted"] = _isMuted;
    
    JsonObject led = doc["led"].to<JsonObject>();
    led["r"] = _ledR;
    led["g"] = _ledG;
    led["b"] = _ledB;
    led["brightness"] = _ledBrightness;
    led["count"] = LED_COUNT;
    
    switch (_ledMode) {
        case LedAnimationMode::SOLID: led["mode"] = "solid"; break;
        case LedAnimationMode::BREATHE: led["mode"] = "breathing"; break;
        case LedAnimationMode::CHASE: led["mode"] = "chase"; break;
        case LedAnimationMode::RAINBOW: led["mode"] = "rainbow"; break;
        case LedAnimationMode::PULSE: led["mode"] = "pulse"; break;
        case LedAnimationMode::OFF: led["mode"] = "off"; break;
    }

    switch (_visualState) {
        case VisualState::BLE_PAIRING: doc["visual"] = "ble_pairing"; break;
        case VisualState::IDLE_LISTENING: doc["visual"] = "idle_listening"; break;
        case VisualState::WAKE_WORD_DETECTED: doc["visual"] = "wake_word"; break;
        case VisualState::PROCESSING_COMMAND: doc["visual"] = "processing"; break;
        case VisualState::COMMAND_EXECUTED: doc["visual"] = "success"; break;
        case VisualState::ERROR_UNRECOGNIZED: doc["visual"] = "error"; break;
        case VisualState::CUSTOM_COLOR: doc["visual"] = "custom"; break;
    }

    doc["voice_feedback"] = _voiceFeedback;
    doc["wifi_connected"] = _wifiConnected;
    doc["ip"] = _ipAddress;
    doc["ssid"] = _wifiSsid;
    doc["rssi"] = _wifiRssi;
    doc["ble_connected"] = _bleConnected;
    doc["fw_version"] = MARCO_FIRMWARE_VERSION;
    xSemaphoreGive(_mutex);

    String output;
    serializeJson(doc, output);
    return output;
}

bool DeviceState::updateFromJson(const String& jsonStr) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, jsonStr);
    if (err) return false;

    bool changed = false;

    if (doc["light"].is<bool>()) {
        setLight(doc["light"].as<bool>(), false);
        changed = true;
    }
    if (doc["fan"].is<bool>()) {
        setFan(doc["fan"].as<bool>(), false);
        changed = true;
    }
    if (doc["volume"].is<uint8_t>()) {
        setVolume(doc["volume"].as<uint8_t>(), false);
        changed = true;
    }
    if (doc["muted"].is<bool>()) {
        setMuted(doc["muted"].as<bool>(), false);
        changed = true;
    }

    if (doc["led"].is<JsonObject>()) {
        JsonObject led = doc["led"].as<JsonObject>();
        uint8_t r = led["r"] | _ledR;
        uint8_t g = led["g"] | _ledG;
        uint8_t b = led["b"] | _ledB;
        setLedColor(r, g, b, false);

        if (led["brightness"].is<uint8_t>()) {
            setLedBrightness(led["brightness"].as<uint8_t>(), false);
        }

        if (led["mode"].is<String>()) {
            String m = led["mode"].as<String>();
            m.toLowerCase();
            if (m == "solid") setLedMode(LedAnimationMode::SOLID, false);
            else if (m == "breathe" || m == "breathing") setLedMode(LedAnimationMode::BREATHE, false);
            else if (m == "chase") setLedMode(LedAnimationMode::CHASE, false);
            else if (m == "rainbow") setLedMode(LedAnimationMode::RAINBOW, false);
            else if (m == "pulse") setLedMode(LedAnimationMode::PULSE, false);
            else if (m == "off") setLedMode(LedAnimationMode::OFF, false);
        }
        changed = true;
    }

    if (changed) {
        notifyObservers();
    }
    return true;
}
