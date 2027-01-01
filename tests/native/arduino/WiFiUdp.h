#pragma once
#include "WiFi.h"

class WiFiUDP {
public:
    uint8_t begin(uint16_t) {
        ++fakeNetwork.udp_begins;
        fakeNetwork.udp_open = true;
        return 1;
    }
    void stop() {
        ++fakeNetwork.udp_stops;
        fakeNetwork.udp_open = false;
    }
    int beginPacket(const IPAddress& address, uint16_t port) {
        fakeNetwork.udp_sent_address = address.value;
        fakeNetwork.udp_sent_port = port;
        fakeNetwork.udp_sent_payload.clear();
        return 1;
    }
    size_t write(const uint8_t* data, size_t size) {
        fakeNetwork.udp_sent_payload.append(reinterpret_cast<const char*>(data), size);
        return size;
    }
    int endPacket() {
        ++fakeNetwork.udp_sent_count;
        return 1;
    }
    int parsePacket() {
        if (!fakeNetwork.udp_open || fakeNetwork.udp_incoming.empty()) return 0;
        current_ = fakeNetwork.udp_incoming.front();
        fakeNetwork.udp_incoming.pop_front();
        return static_cast<int>(current_.payload.size());
    }
    int read(char* buffer, size_t size) {
        const size_t count = size < current_.payload.size() ? size : current_.payload.size();
        std::memcpy(buffer, current_.payload.data(), count);
        return static_cast<int>(count);
    }
    IPAddress remoteIP() { return IPAddress(current_.from.c_str()); }

private:
    FakeUdpPacket current_;
};
