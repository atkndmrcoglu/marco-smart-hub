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
    void connectFromSavedCredentials();
    bool connect(const String& ssid, const String& password, uint32_t timeoutMs = 15000);
    bool isConnected() const;

    void broadcastState();

private:
    WifiApi();
    void setupRestServer();
    void setupWebSocket();

    // REST handlers
    void handleGetStatus();
    void handlePostControl();
    void handleGetWifiScan();
    void handlePostWifiConfigure();
    void handlePostReset();
    void handlePostTest();
    void handleNotFound();

    // WebSocket handler
    void onWebSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length);

    WebServer _httpServer;
    WebSocketsServer _wsServer;
    bool _connected;
    String _currentSsid;
};
