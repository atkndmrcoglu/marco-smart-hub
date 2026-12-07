#include "ble_provisioning.h"
#include "device_state.h"
#include "wifi_api.h"
#include "voice_pipeline.h"
#include <Preferences.h>

static Preferences blePrefs;

// Server Callbacks
class ServerCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer* pServer) override {
        log_i("BLE Client connected to Marco Hub");
        BleProvisioning::getInstance().setConnected(true);
        DeviceState::getInstance().setBleConnected(true);
        BleProvisioning::getInstance().notifyDeviceState(DeviceState::getInstance().toJson());
    }

    void onDisconnect(BLEServer* pServer) override {
        log_i("BLE Client disconnected. Resuming advertising...");
        BleProvisioning::getInstance().setConnected(false);
        DeviceState::getInstance().setBleConnected(false);
        BleProvisioning::getInstance().startAdvertising();
    }
};

// Characteristic Callbacks
class SsidCallback : public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic* pCharacteristic) override {
        String val = pCharacteristic->getValue();
        BleProvisioning::getInstance().onSsidReceived(val);
    }
};

class PasswordCallback : public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic* pCharacteristic) override {
        String val = pCharacteristic->getValue();
        BleProvisioning::getInstance().onPasswordReceived(val);
    }
};

class CommandCallback : public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic* pCharacteristic) override {
        String val = pCharacteristic->getValue();
        BleProvisioning::getInstance().onCommandReceived(val);
    }
};

class StateCallback : public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic* pCharacteristic) override {
        String val = pCharacteristic->getValue();
        BleProvisioning::getInstance().onStateWriteReceived(val);
    }
};

BleProvisioning& BleProvisioning::getInstance() {
    static BleProvisioning instance;
    return instance;
}

BleProvisioning::BleProvisioning()
    : _bleServer(nullptr),
      _charSsid(nullptr),
      _charPass(nullptr),
      _charWifiStatus(nullptr),
      _charDeviceState(nullptr),
      _charCommand(nullptr),
      _charWifiScan(nullptr),
      _connected(false) {}

void BleProvisioning::init() {
    BLEDevice::init(BLE_DEVICE_NAME);
    BLEDevice::setMTU(517); // Allow full JSON payloads up to 514 bytes without truncation
    BLEDevice::setPower(ESP_PWR_LVL_P9);

    setupGattServer();
    startAdvertising();

    // Register callback for state notifications over BLE
    DeviceState::getInstance().registerCallback([this](const DeviceState& s) {
        if (_charDeviceState) {
            String json = s.toJson();
            _charDeviceState->setValue(json);
            if (_connected) {
                _charDeviceState->notify();
            }
        }
    });

    log_i("BLE Provisioning initialized as \"%s\" (MTU: 517)", BLE_DEVICE_NAME);
}

void BleProvisioning::setupGattServer() {
    _bleServer = BLEDevice::createServer();
    _bleServer->setCallbacks(new ServerCallbacks());

    BLEService* service = _bleServer->createService(BLEUUID(SERVICE_UUID_MARCO), 24);

    // SSID Characteristic (Read/Write)
    _charSsid = service->createCharacteristic(
        CHAR_UUID_WIFI_SSID,
        BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE
    );
    _charSsid->setCallbacks(new SsidCallback());

    // Password Characteristic (Write Only)
    _charPass = service->createCharacteristic(
        CHAR_UUID_WIFI_PASS,
        BLECharacteristic::PROPERTY_WRITE
    );
    _charPass->setCallbacks(new PasswordCallback());

    // Wi-Fi Status Characteristic (Read/Notify)
    _charWifiStatus = service->createCharacteristic(
        CHAR_UUID_WIFI_STATUS,
        BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY
    );
    _charWifiStatus->addDescriptor(new BLE2902());

    // Real-Time Device State Characteristic (Read/Write/Notify) - BLE Fallback Control
    _charDeviceState = service->createCharacteristic(
        CHAR_UUID_DEVICE_STATE,
        BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE |
        BLECharacteristic::PROPERTY_WRITE_NR | BLECharacteristic::PROPERTY_NOTIFY
    );
    _charDeviceState->setCallbacks(new StateCallback());
    _charDeviceState->addDescriptor(new BLE2902());
    _charDeviceState->setValue(DeviceState::getInstance().toJson());

    // Command Characteristic (Write)
    _charCommand = service->createCharacteristic(
        CHAR_UUID_COMMAND,
        BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR
    );
    _charCommand->setCallbacks(new CommandCallback());

    // Wi-Fi Scan Results Characteristic (Read/Notify)
    _charWifiScan = service->createCharacteristic(
        CHAR_UUID_WIFI_SCAN,
        BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY
    );
    _charWifiScan->addDescriptor(new BLE2902());
    _charWifiScan->setValue("{\"networks\":[]}");

    service->start();
}

void BleProvisioning::startAdvertising() {
    BLEAdvertising* pAdvertising = BLEDevice::getAdvertising();
    pAdvertising->stop();

    // Keep primary advertisement <= 31 bytes (Flags: 3B + 128-bit UUID: 18B = 21B)
    BLEAdvertisementData advData;
    advData.setFlags(0x06);
    advData.setCompleteServices(BLEUUID(SERVICE_UUID_MARCO));
    pAdvertising->setAdvertisementData(advData);

    // Put full device name "Marco-Hub-Setup" in Scan Response (17B <= 31B)
    BLEAdvertisementData scanRespData;
    scanRespData.setName(BLE_DEVICE_NAME);
    pAdvertising->setScanResponseData(scanRespData);
    pAdvertising->setScanResponse(true);

    BLEDevice::startAdvertising();
    log_i("BLE Advertising started (Name: %s, UUID: %s)", BLE_DEVICE_NAME, SERVICE_UUID_MARCO);
}

void BleProvisioning::stopAdvertising() {
    BLEDevice::getAdvertising()->stop();
}

bool BleProvisioning::isConnected() const {
    return _connected;
}

void BleProvisioning::setConnected(bool connected) {
    _connected = connected;
}

void BleProvisioning::notifyWifiStatus(const String& statusJson) {
    if (_charWifiStatus) {
        _charWifiStatus->setValue(statusJson);
        if (_connected) {
            _charWifiStatus->notify();
        }
    }
}

void BleProvisioning::notifyDeviceState(const String& stateJson) {
    if (_charDeviceState) {
        _charDeviceState->setValue(stateJson);
        if (_connected) {
            _charDeviceState->notify();
        }
    }
}

void BleProvisioning::notifyWifiScan(const String& scanJson) {
    if (_charWifiScan) {
        _charWifiScan->setValue(scanJson);
        if (_connected) {
            _charWifiScan->notify();
        }
    }
}

void BleProvisioning::onSsidReceived(const String& ssid) {
    _stagedSsid = ssid;
    _stagedSsid.trim();
    log_i("BLE: Received Wi-Fi SSID: %s", _stagedSsid.c_str());
}

void BleProvisioning::onPasswordReceived(const String& password) {
    _stagedPassword = password;
    log_i("BLE: Received Wi-Fi Password. Storing to NVS & queueing Wi-Fi connect...");

    blePrefs.begin(NVS_NAMESPACE_CONFIG, false);
    blePrefs.putString(NVS_KEY_WIFI_SSID, _stagedSsid);
    blePrefs.putString(NVS_KEY_WIFI_PASS, _stagedPassword);
    blePrefs.end();

    JsonDocument doc;
    doc["status"] = "credentials_saved";
    doc["ssid"] = _stagedSsid;
    String resp;
    serializeJson(doc, resp);
    notifyWifiStatus(resp);

    if (_stagedSsid.length() > 0) {
        WifiApi::getInstance().requestConnect(_stagedSsid, _stagedPassword);
    }
}

void BleProvisioning::onCommandReceived(const String& command) {
    log_i("BLE Command received: %s", command.c_str());
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, command);
    if (!err) {
        String action = doc["action"] | "";
        if (action == "factory_reset") {
            clearCredentialsAndReset();
        } else if (action == "get_state") {
            notifyDeviceState(DeviceState::getInstance().toJson());
        } else if (action == "wifi_scan") {
            WifiApi::getInstance().requestWifiScan();
        } else if (action == "self_test") {
            VoicePipeline::getInstance().runHardwareSelfTest();
        }
    }
}

void BleProvisioning::onStateWriteReceived(const String& json) {
    log_i("BLE Real-time State Update received: %s", json.c_str());
    DeviceState::getInstance().updateFromJson(json);
}

void BleProvisioning::clearCredentialsAndReset() {
    log_w("Factory Reset requested! Clearing NVS credentials...");
    blePrefs.begin(NVS_NAMESPACE_CONFIG, false);
    blePrefs.clear();
    blePrefs.end();

    JsonDocument doc;
    doc["status"] = "reset_complete";
    String resp;
    serializeJson(doc, resp);
    notifyWifiStatus(resp);

    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
}
