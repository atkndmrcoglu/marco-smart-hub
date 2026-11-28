#pragma once

#include <Arduino.h>

class RelayController {
public:
    static RelayController& getInstance();

    void init();
    void setLight(bool on);
    void setFan(bool on);
    bool getLight() const;
    bool getFan() const;

private:
    RelayController();
    void applyRelay(uint8_t pin, bool state);

    bool _lightState;
    bool _fanState;
};
