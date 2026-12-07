#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include "config.h"

class WifiApi {
public:
    static WifiApi& getInstance();

    void init();
    void loop();
    void startSetupAccessPoint();
    void connectFromSavedCredentials();
    void requestConnect(const String& ssid, const String& password);
    void requestWifiScan();
    bool connect(const String& ssid, const String& password, uint32_t timeoutMs = 15000);
    bool isConnected() const;

    void broadcastState();

private:
    WifiApi();
    void setupRestServer();
    void setupWebSocket();
    String scanNetworksJson();

    // REST handlers
    void handleRootPortal();
    void handleGetStatus();
    void handlePostControl();
    void handleGetWifiScan();
    void handlePostWifiConfigure();
    void handleGetMusicPresets();
    void handlePostMusic();
    void handlePostReset();
    void handlePostTest();
    void handleNotFound();

    // WebSocket handler
    void onWebSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length);

    WebServer _httpServer;
    WebSocketsServer _wsServer;
    bool _connected;
    bool _apActive;
    bool _serversStarted;
    bool _pendingConnect;
    bool _pendingScan;
    String _pendingSsid;
    String _pendingPass;
    String _savedSsid;
    String _savedPass;
    String _currentSsid;
    uint32_t _lastReconnectCheckMs;
};
