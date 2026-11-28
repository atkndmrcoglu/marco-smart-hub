#include "wifi_api.h"
#include "device_state.h"
#include "ble_provisioning.h"
#include "audio_out.h"
#include "led_controller.h"
#include <ESPmDNS.h>
#include <Preferences.h>

static Preferences wifiPrefs;

WifiApi& WifiApi::getInstance() {
    static WifiApi instance;
    return instance;
}

WifiApi::WifiApi()
    : _httpServer(HTTP_REST_PORT),
      _wsServer(WEBSOCKET_PORT),
      _connected(false),
      _currentSsid("") {}

void WifiApi::init() {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false); // Low-latency responsiveness

    setupRestServer();
    setupWebSocket();

    // Register callback so any local or voice changes broadcast over WebSocket immediately
    DeviceState::getInstance().registerCallback([this](const DeviceState&) {
        broadcastState();
    });

    connectFromSavedCredentials();
}

void WifiApi::connectFromSavedCredentials() {
    wifiPrefs.begin(NVS_NAMESPACE_CONFIG, true);
    String ssid = wifiPrefs.getString(NVS_KEY_WIFI_SSID, "");
    String pass = wifiPrefs.getString(NVS_KEY_WIFI_PASS, "");
    wifiPrefs.end();

    if (ssid.length() > 0) {
        log_i("Found saved Wi-Fi credentials for SSID: \"%s\". Connecting...", ssid.c_str());
        connect(ssid, pass);
    } else {
        log_i("No Wi-Fi credentials found. Entering BLE Pairing Mode.");
        DeviceState::getInstance().setVisualState(VisualState::BLE_PAIRING);
    }
}

bool WifiApi::connect(const String& ssid, const String& password, uint32_t timeoutMs) {
    _currentSsid = ssid;
    WiFi.disconnect(true);
    vTaskDelay(pdMS_TO_TICKS(100));

    log_i("Connecting to Wi-Fi SSID: %s", ssid.c_str());
    WiFi.begin(ssid.c_str(), password.c_str());

    uint32_t startMs = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - startMs < timeoutMs)) {
        vTaskDelay(pdMS_TO_TICKS(300));
    }

    if (WiFi.status() == WL_CONNECTED) {
        _connected = true;
        String ipStr = WiFi.localIP().toString();
        int rssi = WiFi.RSSI();
        log_i("Wi-Fi Connected! IP: %s, RSSI: %d dBm", ipStr.c_str(), rssi);

        // Setup mDNS responder
        if (MDNS.begin(MDNS_HOST_NAME)) {
            MDNS.addService("http", "tcp", HTTP_REST_PORT);
            MDNS.addService("ws", "tcp", WEBSOCKET_PORT);
            log_i("mDNS responder started: %s.local", MDNS_HOST_NAME);
        }

        // Update Device State & notify BLE app
        DeviceState::getInstance().setWifiStatus(true, ipStr, ssid, rssi);

        JsonDocument doc;
        doc["status"] = "connected";
        doc["ip"] = ipStr;
        doc["ssid"] = ssid;
        doc["rssi"] = rssi;
        String resp;
        serializeJson(doc, resp);
        BleProvisioning::getInstance().notifyWifiStatus(resp);

        _httpServer.begin();
        _wsServer.begin();

        AudioOut::getInstance().playChime(ChimeType::CONFIRMATION);
        return true;
    } else {
        _connected = false;
        log_w("Wi-Fi connection timed out or failed!");
        DeviceState::getInstance().setWifiStatus(false, "0.0.0.0", ssid, 0);

        JsonDocument doc;
        doc["status"] = "failed";
        doc["error"] = "Connection timed out";
        String resp;
        serializeJson(doc, resp);
        BleProvisioning::getInstance().notifyWifiStatus(resp);

        DeviceState::getInstance().setVisualState(VisualState::BLE_PAIRING);
        return false;
    }
}

bool WifiApi::isConnected() const {
    return _connected && (WiFi.status() == WL_CONNECTED);
}

void WifiApi::loop() {
    if (_connected) {
        _httpServer.handleClient();
        _wsServer.loop();
    }
}

void WifiApi::broadcastState() {
    if (_connected && _wsServer.connectedClients() > 0) {
        String stateJson = DeviceState::getInstance().toJson();
        _wsServer.broadcastTXT(stateJson);
    }
}

void WifiApi::setupWebSocket() {
    _wsServer.onEvent([this](uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
        onWebSocketEvent(num, type, payload, length);
    });
}

void WifiApi::onWebSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
    switch (type) {
        case WStype_CONNECTED: {
            IPAddress ip = _wsServer.remoteIP(num);
            log_i("[WS] Client #%u connected from %s", num, ip.toString().c_str());
            // Send initial state immediately
            String stateJson = DeviceState::getInstance().toJson();
            _wsServer.sendTXT(num, stateJson);
            break;
        }
        case WStype_DISCONNECTED:
            log_i("[WS] Client #%u disconnected", num);
            break;
        case WStype_TEXT: {
            String incoming = String((char*)payload).substring(0, length);
            log_i("[WS] Incoming text: %s", incoming.c_str());
            DeviceState::getInstance().updateFromJson(incoming);
            break;
        }
        default:
            break;
    }
}

void WifiApi::setupRestServer() {
    // Enable CORS for web/mobile browsers
    _httpServer.enableCORS(true);

    _httpServer.on("/api/status", HTTP_GET, [this]() { handleGetStatus(); });
    _httpServer.on("/api/control", HTTP_POST, [this]() { handlePostControl(); });
    _httpServer.on("/api/wifi/scan", HTTP_GET, [this]() { handleGetWifiScan(); });
    _httpServer.on("/api/wifi/configure", HTTP_POST, [this]() { handlePostWifiConfigure(); });
    _httpServer.on("/api/reset", HTTP_POST, [this]() { handlePostReset(); });
    _httpServer.on("/api/test", HTTP_POST, [this]() { handlePostTest(); });
    _httpServer.onNotFound([this]() { handleNotFound(); });
}

void WifiApi::handleGetStatus() {
    _httpServer.send(200, "application/json", DeviceState::getInstance().toJson());
}

void WifiApi::handlePostControl() {
    if (!_httpServer.hasArg("plain")) {
        _httpServer.send(400, "application/json", "{\"error\":\"Missing JSON body\"}");
        return;
    }
    String body = _httpServer.arg("plain");
    bool success = DeviceState::getInstance().updateFromJson(body);
    if (success) {
        _httpServer.send(200, "application/json", DeviceState::getInstance().toJson());
    } else {
        _httpServer.send(400, "application/json", "{\"error\":\"Invalid JSON format\"}");
    }
}

void WifiApi::handleGetWifiScan() {
    int n = WiFi.scanNetworks();
    JsonDocument doc;
    JsonArray array = doc["networks"].to<JsonArray>();

    for (int i = 0; i < n; ++i) {
        JsonObject net = array.add<JsonObject>();
        net["ssid"] = WiFi.SSID(i);
        net["rssi"] = WiFi.RSSI(i);
        net["secure"] = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
    }

    String resp;
    serializeJson(doc, resp);
    _httpServer.send(200, "application/json", resp);
}

void WifiApi::handlePostWifiConfigure() {
    if (!_httpServer.hasArg("plain")) {
        _httpServer.send(400, "application/json", "{\"error\":\"Missing credentials\"}");
        return;
    }
    JsonDocument doc;
    deserializeJson(doc, _httpServer.arg("plain"));
    String ssid = doc["ssid"] | "";
    String pass = doc["password"] | "";

    if (ssid.length() == 0) {
        _httpServer.send(400, "application/json", "{\"error\":\"SSID cannot be empty\"}");
        return;
    }

    wifiPrefs.begin(NVS_NAMESPACE_CONFIG, false);
    wifiPrefs.putString(NVS_KEY_WIFI_SSID, ssid);
    wifiPrefs.putString(NVS_KEY_WIFI_PASS, pass);
    wifiPrefs.end();

    _httpServer.send(200, "application/json", "{\"status\":\"configured\"}");
    vTaskDelay(pdMS_TO_TICKS(200));
    connect(ssid, pass);
}

void WifiApi::handlePostReset() {
    _httpServer.send(200, "application/json", "{\"status\":\"resetting\"}");
    vTaskDelay(pdMS_TO_TICKS(500));
    BleProvisioning::getInstance().clearCredentialsAndReset();
}

void WifiApi::handlePostTest() {
    _httpServer.send(200, "application/json", "{\"status\":\"test_started\"}");
    // Self-test sequence
    DeviceState::getInstance().setVisualState(VisualState::WAKE_WORD_DETECTED, 1500);
    AudioOut::getInstance().playChime(ChimeType::WAKE_UP);
    DeviceState::getInstance().setLight(true);
    DeviceState::getInstance().setFan(true);
    vTaskDelay(pdMS_TO_TICKS(1500));
    DeviceState::getInstance().setVisualState(VisualState::COMMAND_EXECUTED, 1000);
    AudioOut::getInstance().playChime(ChimeType::CONFIRMATION);
    DeviceState::getInstance().setLight(false);
    DeviceState::getInstance().setFan(false);
}

void WifiApi::handleNotFound() {
    _httpServer.send(404, "application/json", "{\"error\":\"Endpoint not found\"}");
}
