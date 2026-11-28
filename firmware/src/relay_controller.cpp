#include "relay_controller.h"
#include "config.h"
#include "device_state.h"

RelayController& RelayController::getInstance() {
    static RelayController instance;
    return instance;
}

RelayController::RelayController()
    : _lightState(false), _fanState(false) {}

void RelayController::init() {
    pinMode(PIN_RELAY_LIGHT, OUTPUT);
    pinMode(PIN_RELAY_FAN, OUTPUT);

    // Initial state from DeviceState (restored from NVS)
    auto& state = DeviceState::getInstance();
    setLight(state.isLightOn());
    setFan(state.isFanOn());

    // Register callback for state synchronization
    DeviceState::getInstance().registerCallback([this](const DeviceState& s) {
        if (s.isLightOn() != _lightState) {
            setLight(s.isLightOn());
        }
        if (s.isFanOn() != _fanState) {
            setFan(s.isFanOn());
        }
    });

    log_i("RelayController initialized. Light PIN: %d, Fan PIN: %d, Active-Low: %d",
          PIN_RELAY_LIGHT, PIN_RELAY_FAN, RELAY_ACTIVE_LOW);
}

void RelayController::applyRelay(uint8_t pin, bool state) {
    if (RELAY_ACTIVE_LOW) {
        digitalWrite(pin, state ? LOW : HIGH);
    } else {
        digitalWrite(pin, state ? HIGH : LOW);
    }
}

void RelayController::setLight(bool on) {
    _lightState = on;
    applyRelay(PIN_RELAY_LIGHT, on);
    log_i("Relay Light set to: %s", on ? "ON" : "OFF");
}

void RelayController::setFan(bool on) {
    _fanState = on;
    applyRelay(PIN_RELAY_FAN, on);
    log_i("Relay Fan set to: %s", on ? "ON" : "OFF");
}

bool RelayController::getLight() const {
    return _lightState;
}

bool RelayController::getFan() const {
    return _fanState;
}
