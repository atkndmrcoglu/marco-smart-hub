#include "ble_provisioning.h"
#include "device_state.h"
#include <Preferences.h>

static Preferences blePrefs;

// Server Callbacks
class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* pServer) override {
        log_i("BLE Client connected to Marco Hub");
        DeviceState::getInstance().setBleConnected(true);
    }

    void onDisconnect(NimBLEServer* pServer) override {
        log_i("BLE Client disconnected. Resuming advertising...");
        DeviceState::getInstance().setBleConnected(false);
        NimBLEDevice::startAdvertising();
    }
};

// Characteristic Callbacks
class SsidCallback : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pCharacteristic) override {
        std::string val = pCharacteristic->getValue();
        BleProvisioning::getInstance().onSsidReceived(String(val.c_str()));
    }
};

class PasswordCallback : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pCharacteristic) override {
        std::string val = pCharacteristic->getValue();
        BleProvisioning::getInstance().onPasswordReceived(String(val.c_str()));
    }
};

class CommandCallback : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pCharacteristic) override {
        std::string val = pCharacteristic->getValue();
        BleProvisioning::getInstance().onCommandReceived(String(val.c_str()));
    }
};

class StateCallback : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pCharacteristic) override {
        std::string val = pCharacteristic->getValue();
        BleProvisioning::getInstance().onStateWriteReceived(String(val.c_str()));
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
      _connected(false) {}

void BleProvisioning::init() {
    NimBLEDevice::init(BLE_DEVICE_NAME);
    NimBLEDevice::setPower(ESP_PWR_LVL_P9); // Maximum BLE TX power for reliable range
    NimBLEDevice::setSecurityAuth(true, true, true);

    setupGattServer();
    startAdvertising();

    // Register callback for state notifications over BLE
    DeviceState::getInstance().registerCallback([this](const DeviceState& s) {
        if (_connected && _charDeviceState) {
            String json = s.toJson();
            _charDeviceState->setValue((uint8_t*)json.c_str(), json.length());
            _charDeviceState->notify();
        }
    });

    log_i("BLE Provisioning initialized as \"%s\"", BLE_DEVICE_NAME);
}

void BleProvisioning::setupGattServer() {
    _bleServer = NimBLEDevice::createServer();
    _bleServer->setCallbacks(new ServerCallbacks());

    NimBLEService* service = _bleServer->createService(SERVICE_UUID_MARCO);

    // SSID Characteristic (Read/Write)
    _charSsid = service->createCharacteristic(
        CHAR_UUID_WIFI_SSID,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE
    );
    _charSsid->setCallbacks(new SsidCallback());

    // Password Characteristic (Write Only)
    _charPass = service->createCharacteristic(
        CHAR_UUID_WIFI_PASS,
        NIMBLE_PROPERTY::WRITE
    );
    _charPass->setCallbacks(new PasswordCallback());

    // Wi-Fi Status Characteristic (Read/Notify)
    _charWifiStatus = service->createCharacteristic(
        CHAR_UUID_WIFI_STATUS,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY
    );

    // Real-Time Device State Characteristic (Read/Write/Notify) - BLE Fallback Control
    _charDeviceState = service->createCharacteristic(
        CHAR_UUID_DEVICE_STATE,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::NOTIFY
    );
    _charDeviceState->setCallbacks(new StateCallback());

    // Command Characteristic (Write)
    _charCommand = service->createCharacteristic(
        CHAR_UUID_COMMAND,
        NIMBLE_PROPERTY::WRITE
    );
    _charCommand->setCallbacks(new CommandCallback());

    service->start();
}

void BleProvisioning::startAdvertising() {
    NimBLEAdvertising* pAdvertising = NimBLEDevice::getAdvertising();
    pAdvertising->addServiceUUID(SERVICE_UUID_MARCO);
    pAdvertising->setScanResponse(true);
    pAdvertising->setMinPreferred(0x06); // iPhone connection optimization
    pAdvertising->setMaxPreferred(0x12);
    NimBLEDevice::startAdvertising();
    log_i("BLE Advertising started");
}

void BleProvisioning::stopAdvertising() {
    NimBLEDevice::stopAdvertising();
}

bool BleProvisioning::isConnected() const {
    return _connected;
}

void BleProvisioning::notifyWifiStatus(const String& statusJson) {
    if (_charWifiStatus) {
        _charWifiStatus->setValue((uint8_t*)statusJson.c_str(), statusJson.length());
        _charWifiStatus->notify();
    }
}

void BleProvisioning::notifyDeviceState(const String& stateJson) {
    if (_charDeviceState) {
        _charDeviceState->setValue((uint8_t*)stateJson.c_str(), stateJson.length());
        _charDeviceState->notify();
    }
}

void BleProvisioning::onSsidReceived(const String& ssid) {
    _stagedSsid = ssid;
    _stagedSsid.trim();
    log_i("BLE: Received Wi-Fi SSID: %s", _stagedSsid.c_str());
}

void BleProvisioning::onPasswordReceived(const String& password) {
    _stagedPassword = password;
    log_i("BLE: Received Wi-Fi Password. Storing to NVS...");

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
