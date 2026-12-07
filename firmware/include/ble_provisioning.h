#pragma once

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include "config.h"

class BleProvisioning {
public:
    static BleProvisioning& getInstance();

    void init();
    void startAdvertising();
    void stopAdvertising();
    bool isConnected() const;
    void setConnected(bool connected);

    // Send notifications to connected mobile app
    void notifyWifiStatus(const String& statusJson);
    void notifyDeviceState(const String& stateJson);
    void notifyWifiScan(const String& scanJson);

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

    BLEServer* _bleServer;
    BLECharacteristic* _charSsid;
    BLECharacteristic* _charPass;
    BLECharacteristic* _charWifiStatus;
    BLECharacteristic* _charDeviceState;
    BLECharacteristic* _charCommand;
    BLECharacteristic* _charWifiScan;

    String _stagedSsid;
    String _stagedPassword;
    bool _connected;
};
