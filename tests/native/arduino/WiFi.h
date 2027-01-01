#pragma once

#include <cstdint>
#include <cstring>
#include <deque>
#include <string>

const int WL_CONNECTED = 3;
const int WL_DISCONNECTED = 6;
const int WL_AP_LISTENING = 7;
const int WL_AP_FAILED = 9;

struct FakeUdpPacket {
    std::string from;
    std::string payload;
};

struct FakeNetwork {
    uint32_t now_ms = 0;
    bool access_point_available = true;
    bool wifi_auto_complete = true;
    int wifi_status = WL_DISCONNECTED;
    int wifi_attempts = 0;
    uint32_t wifi_begin_duration_ms = 0;
    bool tcp_connected = false;
    bool incoming_client = false;
    uint32_t force_disconnect_at_ms = UINT32_MAX;
    int tcp_attempts = 0;
    uint32_t socket_timeout_ms = 0;
    uint32_t stop_duration_ms = 0;
    uint32_t available_duration_ms = 0;
    uint32_t last_stale_report_ms = 0;
    int max_write_size = -1;
    std::string tcp_address;
    std::string request;
    std::string response;
    std::string serial_output;
    std::string serial_input;
    bool server_started = false;
    bool udp_open = false;
    int udp_begins = 0;
    int udp_stops = 0;
    int udp_sent_count = 0;
    uint16_t udp_sent_port = 0;
    std::string udp_sent_address;
    std::string udp_sent_payload;
    std::deque<FakeUdpPacket> udp_incoming;
};

extern FakeNetwork fakeNetwork;

inline uint32_t millis() {
    return fakeNetwork.now_ms;
}

inline void delay(uint32_t duration_ms) {
    fakeNetwork.now_ms += duration_ms;
    if (fakeNetwork.now_ms >= fakeNetwork.force_disconnect_at_ms) {
        fakeNetwork.tcp_connected = false;
    }
}

class String {
public:
    explicit String(const std::string& value = "") : value_(value) {}

    void trim() {
        const auto first = value_.find_first_not_of(" \t\r\n");
        const auto last = value_.find_last_not_of(" \t\r\n");
        value_ = first == std::string::npos ? "" : value_.substr(first, last - first + 1);
    }

    size_t length() const { return value_.length(); }
    bool operator!=(const char* value) const { return value_ != value; }
    bool operator==(const char* value) const { return value_ == value; }
    const char* c_str() const { return value_.c_str(); }

    void toCharArray(char* output, size_t size) const {
        if (size == 0) return;
        std::strncpy(output, value_.c_str(), size - 1);
        output[size - 1] = '\0';
    }

private:
    std::string value_;
};

class IPAddress {
public:
    IPAddress() : value("0.0.0.0") {}
    explicit IPAddress(const char* address) : value(address) {}
    IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
        : value(std::to_string(a) + "." + std::to_string(b) + "." +
                std::to_string(c) + "." + std::to_string(d)) {}
    bool operator==(const IPAddress& other) const { return value == other.value; }
    bool operator!=(const IPAddress& other) const { return value != other.value; }
    std::string value;
};

class FakeSerial {
public:
    void begin(unsigned long) {}
    int available() const { return fakeNetwork.serial_input.empty() ? 0 : 1; }
    int read() {
        if (fakeNetwork.serial_input.empty()) return -1;
        const char value = fakeNetwork.serial_input.front();
        fakeNetwork.serial_input.erase(0, 1);
        return value;
    }
    void print(const char* value) { fakeNetwork.serial_output += value; }
    void println(const char* value) {
        fakeNetwork.serial_output += value;
        fakeNetwork.serial_output += '\n';
        if (std::strcmp(value, "Stale") == 0) {
            fakeNetwork.last_stale_report_ms = fakeNetwork.now_ms;
        }
    }
    void println(const IPAddress& value) { println(value.value.c_str()); }
};

extern FakeSerial Serial;

class FakeWiFi {
public:
    int status() const { return fakeNetwork.wifi_status; }

    int begin(const char*, const char*) {
        ++fakeNetwork.wifi_attempts;
        fakeNetwork.now_ms += fakeNetwork.wifi_begin_duration_ms;
        fakeNetwork.wifi_status = fakeNetwork.access_point_available
            ? WL_CONNECTED : WL_DISCONNECTED;
        return fakeNetwork.wifi_status;
    }

    IPAddress localIP() const { return IPAddress("192.168.1.50"); }
};

extern FakeWiFi WiFi;

class WiFiClient {
public:
    explicit operator bool() const { return connected(); }
    bool connected() const {
        return fakeNetwork.tcp_connected && fakeNetwork.wifi_status == WL_CONNECTED;
    }

    void stop() {
        fakeNetwork.now_ms += fakeNetwork.stop_duration_ms;
        fakeNetwork.tcp_connected = false;
    }

    bool connect(const IPAddress& address, uint16_t) {
        ++fakeNetwork.tcp_attempts;
        fakeNetwork.tcp_address = address.value;
        fakeNetwork.tcp_connected =
            fakeNetwork.access_point_available && fakeNetwork.wifi_status == WL_CONNECTED;
        return fakeNetwork.tcp_connected;
    }

    void println(const char* value) { fakeNetwork.request = value; }
    size_t print(const char* value) {
        fakeNetwork.request = value;
        if (fakeNetwork.max_write_size >= 0 &&
            static_cast<size_t>(fakeNetwork.max_write_size) < fakeNetwork.request.size()) {
            fakeNetwork.request.resize(static_cast<size_t>(fakeNetwork.max_write_size));
        }
        return fakeNetwork.request.size();
    }
    void setSocketTimeout(uint32_t timeout_ms) {
        fakeNetwork.socket_timeout_ms = timeout_ms;
    }
    int available() const {
        fakeNetwork.now_ms += fakeNetwork.available_duration_ms;
        return fakeNetwork.response.empty() ? 0 : 1;
    }
    int read() {
        if (fakeNetwork.response.empty()) return -1;
        const unsigned char value = fakeNetwork.response.front();
        fakeNetwork.response.erase(0, 1);
        return value;
    }

    String readStringUntil(char) {
        String result(fakeNetwork.response);
        fakeNetwork.response.clear();
        return result;
    }
};
