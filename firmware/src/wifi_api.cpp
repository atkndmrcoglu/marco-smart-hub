#include "wifi_api.h"
#include "device_state.h"
#include "ble_provisioning.h"
#include "audio_out.h"
#include "airplay_receiver.h"
#include "led_controller.h"
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_wifi.h>
#include <vector>

static Preferences wifiPrefs;

WifiApi& WifiApi::getInstance() {
    static WifiApi instance;
    return instance;
}

WifiApi::WifiApi()
    : _httpServer(HTTP_REST_PORT),
      _wsServer(WEBSOCKET_PORT),
      _connected(false),
      _apActive(false),
      _serversStarted(false),
      _pendingConnect(false),
      _pendingScan(false),
      _pendingSsid(""),
      _pendingPass(""),
      _savedSsid(""),
      _savedPass(""),
      _currentSsid(""),
      _lastReconnectCheckMs(0) {}

void WifiApi::init() {
    // Keep WIFI_PS_MIN_MODEM enabled so ESP32-C6 single 2.4GHz RF radio shares
    // time slots cleanly between Wi-Fi and Bluetooth LE!
    WiFi.persistent(true);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(WIFI_PS_MIN_MODEM);
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    WiFi.setAutoReconnect(true);

    setupRestServer();
    setupWebSocket();

    _httpServer.begin();
    _wsServer.begin();
    _serversStarted = true;

    DeviceState::getInstance().registerCallback([this](const DeviceState&) {
        broadcastState();
    });

    connectFromSavedCredentials();
}

void WifiApi::startSetupAccessPoint() {
    if (_apActive) return;
    WiFi.mode(WIFI_AP_STA);
    WiFi.setSleep(WIFI_PS_MIN_MODEM);
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);

    bool ok = WiFi.softAP(BLE_DEVICE_NAME);
    if (ok) {
        _apActive = true;
        String apIp = WiFi.softAPIP().toString();
        log_i("Wi-Fi Setup AP started: SSID=\"%s\", IP=%s", BLE_DEVICE_NAME, apIp.c_str());
        if (!_connected) {
            DeviceState::getInstance().setWifiStatus(false, apIp, BLE_DEVICE_NAME, 0);
        }
    }
    BleProvisioning::getInstance().startAdvertising();
}

void WifiApi::connectFromSavedCredentials() {
    wifiPrefs.begin(NVS_NAMESPACE_CONFIG, true);
    _savedSsid = wifiPrefs.getString(NVS_KEY_WIFI_SSID, "");
    _savedPass = wifiPrefs.getString(NVS_KEY_WIFI_PASS, "");
    wifiPrefs.end();

    if (_savedSsid.length() > 0) {
        log_i("Found saved Home Wi-Fi credentials for SSID: \"%s\". Connecting standalone...", _savedSsid.c_str());
        if (!connect(_savedSsid, _savedPass)) {
            startSetupAccessPoint();
        }
    } else {
        log_i("No saved Wi-Fi credentials found. Starting BLE + Wi-Fi Setup AP Mode.");
        DeviceState::getInstance().setVisualState(VisualState::BLE_PAIRING);
        startSetupAccessPoint();
    }
}

void WifiApi::requestConnect(const String& ssid, const String& password) {
    _pendingSsid = ssid;
    _pendingPass = password;
    _savedSsid = ssid;
    _savedPass = password;
    _pendingConnect = true;
}

void WifiApi::requestWifiScan() {
    _pendingScan = true;
}

String WifiApi::scanNetworksJson() {
    log_i("Scanning nearby 2.4 GHz Wi-Fi networks...");
    int n = WiFi.scanNetworks(false, false);
    JsonDocument doc;
    JsonArray array = doc["networks"].to<JsonArray>();

    std::vector<String> seen;
    for (int i = 0; i < n && (int)seen.size() < 10; ++i) {
        String ssid = WiFi.SSID(i);
        ssid.trim();
        if (ssid.length() == 0 || ssid == BLE_DEVICE_NAME) continue;

        bool duplicate = false;
        for (const auto& s : seen) {
            if (s == ssid) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;
        seen.push_back(ssid);

        JsonObject net = array.add<JsonObject>();
        net["ssid"] = ssid;
        net["rssi"] = WiFi.RSSI(i);
        net["secure"] = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
    }
    WiFi.scanDelete();

    String resp;
    serializeJson(doc, resp);
    log_i("Wi-Fi scan found %u unique networks", (unsigned)seen.size());
    return resp;
}

bool WifiApi::connect(const String& ssid, const String& password, uint32_t timeoutMs) {
    _currentSsid = ssid;
    _savedSsid = ssid;
    _savedPass = password;

    WiFi.setSleep(WIFI_PS_MIN_MODEM);
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);

    log_i("Connecting to Home Wi-Fi SSID: \"%s\"...", ssid.c_str());
    WiFi.begin(ssid.c_str(), password.c_str());

    uint32_t startMs = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - startMs < timeoutMs)) {
        _httpServer.handleClient();
        _wsServer.loop();
        vTaskDelay(pdMS_TO_TICKS(250));
    }

    if (WiFi.status() == WL_CONNECTED) {
        _connected = true;
        String ipStr = WiFi.localIP().toString();
        int rssi = WiFi.RSSI();
        log_i("Home Wi-Fi Connected! IP: %s, RSSI: %d dBm", ipStr.c_str(), rssi);

        if (MDNS.begin(MDNS_HOST_NAME)) {
            MDNS.addService("http", "tcp", HTTP_REST_PORT);
            MDNS.addService("ws", "tcp", WEBSOCKET_PORT);
            log_i("mDNS responder started: %s.local", MDNS_HOST_NAME);
        }

        // Start Apple AirPlay (RAOP) speaker receiver for iPhone/Mac streaming
        AirPlayReceiver::getInstance().start(AIRPLAY_SPEAKER_NAME);
        AirPlayReceiver::getInstance().registerMdnsService();

        DeviceState::getInstance().setWifiStatus(true, ipStr, ssid, rssi);

        JsonDocument doc;
        doc["status"] = "connected";
        doc["ip"] = ipStr;
        doc["ssid"] = ssid;
        doc["rssi"] = rssi;
        String resp;
        serializeJson(doc, resp);
        BleProvisioning::getInstance().notifyWifiStatus(resp);

        if (_apActive) {
            // Keep brief grace window so HTTP clients on AP receive response, then switch to STA
            vTaskDelay(pdMS_TO_TICKS(300));
            WiFi.softAPdisconnect(true);
            WiFi.mode(WIFI_STA);
            WiFi.setSleep(WIFI_PS_MIN_MODEM);
            esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
            _apActive = false;
            BleProvisioning::getInstance().startAdvertising();
        }

        AudioOut::getInstance().playChime(ChimeType::CONFIRMATION);
        return true;
    } else {
        _connected = false;
        log_w("Wi-Fi connection timed out or failed for SSID: \"%s\"", ssid.c_str());

        JsonDocument doc;
        doc["status"] = "failed";
        doc["error"] = "Could not connect. Ensure network is 2.4 GHz and password is correct.";
        String resp;
        serializeJson(doc, resp);
        BleProvisioning::getInstance().notifyWifiStatus(resp);

        startSetupAccessPoint();
        return false;
    }
}

bool WifiApi::isConnected() const {
    return _connected && (WiFi.status() == WL_CONNECTED);
}

void WifiApi::loop() {
    if (_pendingScan) {
        _pendingScan = false;
        String scanJson = scanNetworksJson();
        BleProvisioning::getInstance().notifyWifiScan(scanJson);
    }

    if (_pendingConnect) {
        _pendingConnect = false;
        connect(_pendingSsid, _pendingPass);
    }

    // Standalone Phone-Free Auto-Reconnect Watchdog (checks every 20s)
    if (millis() - _lastReconnectCheckMs > 20000) {
        _lastReconnectCheckMs = millis();
        if (_savedSsid.length() > 0) {
            if (WiFi.status() == WL_CONNECTED && !_connected) {
                _connected = true;
                String ipStr = WiFi.localIP().toString();
                DeviceState::getInstance().setWifiStatus(true, ipStr, _savedSsid, WiFi.RSSI());
                MDNS.begin(MDNS_HOST_NAME);
                MDNS.addService("http", "tcp", HTTP_REST_PORT);
                MDNS.addService("ws", "tcp", WEBSOCKET_PORT);
                AirPlayReceiver::getInstance().start(AIRPLAY_SPEAKER_NAME);
                AirPlayReceiver::getInstance().registerMdnsService();
                log_i("Standalone Wi-Fi auto-reconnected! IP: %s", ipStr.c_str());
            } else if (WiFi.status() != WL_CONNECTED) {
                if (_connected) {
                    _connected = false;
                    log_w("Home Wi-Fi signal lost. Attempting automatic background reconnect...");
                }
                WiFi.begin(_savedSsid.c_str(), _savedPass.c_str());
            } else if (_connected) {
                // Keep RSSI fresh
                DeviceState::getInstance().setWifiStatus(true, WiFi.localIP().toString(), _savedSsid, WiFi.RSSI());
            }
        }
    }

    if (_serversStarted) {
        _httpServer.handleClient();
        _wsServer.loop();
    }
}

void WifiApi::broadcastState() {
    if (_serversStarted && _wsServer.connectedClients() > 0) {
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
    _httpServer.enableCORS(true);

    _httpServer.on("/", HTTP_GET, [this]() { handleRootPortal(); });
    _httpServer.on("/api/status", HTTP_GET, [this]() { handleGetStatus(); });
    _httpServer.on("/api/control", HTTP_POST, [this]() { handlePostControl(); });
    _httpServer.on("/api/wifi/scan", HTTP_GET, [this]() { handleGetWifiScan(); });
    _httpServer.on("/api/wifi/configure", HTTP_POST, [this]() { handlePostWifiConfigure(); });
    _httpServer.on("/api/music/presets", HTTP_GET, [this]() { handleGetMusicPresets(); });
    _httpServer.on("/api/music", HTTP_POST, [this]() { handlePostMusic(); });
    _httpServer.on("/api/reset", HTTP_POST, [this]() { handlePostReset(); });
    _httpServer.on("/api/test", HTTP_POST, [this]() { handlePostTest(); });
    _httpServer.onNotFound([this]() { handleNotFound(); });
}

void WifiApi::handleRootPortal() {
    String html = R"rawliteral(<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Marco Hub Setup</title>
<style>body{background:#090D14;color:#F0F4FC;font-family:-apple-system,sans-serif;padding:24px;max-width:420px;margin:auto}
.card{background:#1A2232;border:1px solid #2A364F;border-radius:18px;padding:20px;margin-top:20px}
input,select{width:100%;box-sizing:border-box;padding:12px;margin:8px 0 16px;border-radius:10px;border:1px solid #2A364F;background:#131924;color:#fff}
button{width:100%;padding:14px;border:0;border-radius:12px;background:#00F2FE;color:#000;font-weight:700;font-size:16px;margin-top:6px}</style>
</head><body><h2>Marco Smart Hub</h2><p>Connect Marco Hub to your 2.4 GHz Home Wi-Fi for standalone operation & music streaming.</p>
<div class="card"><label>2.4 GHz Wi-Fi Network</label><select id="n" onchange="document.getElementById('s').value=this.value"><option value="">Scanning...</option></select>
<input id="s" placeholder="Wi-Fi SSID"><label>Password</label><input id="p" type="password" placeholder="Wi-Fi Password">
<button onclick="save()">Save & Connect Home Wi-Fi</button><p id="m"></p></div>
<script>fetch('/api/wifi/scan').then(r=>r.json()).then(j=>{const sel=document.getElementById('n');sel.innerHTML='<option value="">Select Wi-Fi...</option>';
(j.networks||[]).forEach(x=>{const o=document.createElement('option');o.value=x.ssid;o.text=x.ssid+' ('+x.rssi+' dBm)';sel.appendChild(o);});});
async function save(){document.getElementById('m').innerText='Connecting to Home Wi-Fi...';
const r=await fetch('/api/wifi/configure',{method:'POST',headers:{'Content-Type':'application/json'},
body:JSON.stringify({ssid:document.getElementById('s').value,password:document.getElementById('p').value})});
const j=await r.json();document.getElementById('m').innerText='Saved! Check Marco Hub app once connected.';}</script></body></html>)rawliteral";
    _httpServer.send(200, "text/html", html);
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
    _httpServer.send(200, "application/json", scanNetworksJson());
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
    requestConnect(ssid, pass);
}

void WifiApi::handleGetMusicPresets() {
    JsonDocument doc;
    JsonArray arr = doc["presets"].to<JsonArray>();
    const char* names[] = {"Groove Salad", "Lush Vocals", "Secret Agent", "DEF CON", "Folk Forward"};
    for (int i = 0; i < 5; i++) {
        JsonObject o = arr.add<JsonObject>();
        o["index"] = i;
        o["name"] = names[i];
        o["genre"] = "";
        o["url"] = "";
    }
    String out;
    serializeJson(doc, out);
    _httpServer.send(200, "application/json", out);
}

void WifiApi::handlePostMusic() {
    if (!_httpServer.hasArg("plain")) {
        _httpServer.send(400, "application/json", "{\"error\":\"Missing JSON body\"}");
        return;
    }
    JsonDocument wrapper;
    JsonDocument inner;
    if (deserializeJson(inner, _httpServer.arg("plain"))) {
        _httpServer.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
        return;
    }
    wrapper["music"] = inner;
    String wrappedStr;
    serializeJson(wrapper, wrappedStr);
    DeviceState::getInstance().updateFromJson(wrappedStr);
    _httpServer.send(200, "application/json", DeviceState::getInstance().toJson());
}

void WifiApi::handlePostReset() {
    _httpServer.send(200, "application/json", "{\"status\":\"resetting\"}");
    vTaskDelay(pdMS_TO_TICKS(500));
    BleProvisioning::getInstance().clearCredentialsAndReset();
}

void WifiApi::handlePostTest() {
    _httpServer.send(200, "application/json", "{\"status\":\"test_started\"}");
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
