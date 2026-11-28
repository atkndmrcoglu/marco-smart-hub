#pragma once

#include <Arduino.h>
#include <NimBLEDevice.h>
#include "config.h"

class BleProvisioning {
public:
    static BleProvisioning& getInstance();

    void init();
    void startAdvertising();
    void stopAdvertising();
    bool isConnected() const;

    // Send notifications to connected mobile app
    void notifyWifiStatus(const String& statusJson);
    void notifyDeviceState(const String& stateJson);

    // Factory reset
    void clearCredentialsAndReset();

    // Callbacks from GATT characteristics
    void onSsidReceived(const String& ssid);
    void onPasswordReceived(const String& password);
    void onCommandReceived(const String& command);
    void onStateWriteReceived(const String& json);

private:
    BleProvisioning();
    void setupGattServer();

    NimBLEServer* _bleServer;
    NimBLECharacteristic* _charSsid;
    NimBLECharacteristic* _charPass;
    NimBLECharacteristic* _charWifiStatus;
    NimBLECharacteristic* _charDeviceState;
    NimBLECharacteristic* _charCommand;

    String _stagedSsid;
    String _stagedPassword;
    bool _connected;
};
