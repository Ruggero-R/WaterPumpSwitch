#pragma once
#include "WiFi.h"

class WiFiServer {
public:
    explicit WiFiServer(uint16_t) {}
    void begin() { fakeNetwork.server_started = true; }
    void end() { fakeNetwork.server_started = false; }
    WiFiClient accept() {
        if (fakeNetwork.incoming_client) {
            fakeNetwork.incoming_client = false;
            fakeNetwork.tcp_connected = true;
        }
        return WiFiClient();
    }
};
