#include <unity.h>

#include "WiFi.h"

FakeNetwork fakeNetwork;
FakeSerial Serial;
FakeWiFi WiFi;

#include "../../sketches/Giga/Giga.ino"

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

namespace {

void testReconnectsWifiAndWaitsForAcknowledgedStatus() {
    setup();
    fakeNetwork.now_ms = 1000;
    loop();
    TEST_ASSERT_EQUAL_STRING("192.168.4.1", fakeNetwork.tcp_address.c_str());
    TEST_ASSERT_EQUAL_UINT32(25, fakeNetwork.socket_timeout_ms);
    fakeNetwork.response =
        std::string(129, 'x') + "{\"v\":1,\"relay_command\":\"ON\"}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":1,\"type\":\"get_status\"}\n",
        fakeNetwork.request.c_str());
    TEST_ASSERT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Communication: Live"));
    fakeNetwork.response = "{\"v\":1,\"relay_command\":\"ON\"}";
    loop();
    TEST_ASSERT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Communication: Live"));
    fakeNetwork.response = "\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(std::string::npos, fakeNetwork.serial_output.find("Communication: Live"));

    fakeNetwork.access_point_available = false;
    fakeNetwork.wifi_status = WL_DISCONNECTED;
    fakeNetwork.now_ms = 5999;
    loop();
    TEST_ASSERT_EQUAL_INT(1, fakeNetwork.wifi_attempts);
    TEST_ASSERT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Communication: Stale"));
    fakeNetwork.now_ms = 6000;
    loop();
    TEST_ASSERT_NOT_EQUAL(std::string::npos, fakeNetwork.serial_output.find("Communication: Stale"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, fakeNetwork.serial_output.find("Relay command: ON"));

    const int attempts_before_recovery = fakeNetwork.wifi_attempts;
    fakeNetwork.access_point_available = true;
    fakeNetwork.wifi_begin_duration_ms = 100;
    fakeNetwork.now_ms = 11000;
    loop();
    TEST_ASSERT_GREATER_THAN(attempts_before_recovery, fakeNetwork.wifi_attempts);
    TEST_ASSERT_TRUE(fakeNetwork.tcp_connected);

    const size_t stale_position = fakeNetwork.serial_output.rfind("Communication: Stale");
    TEST_ASSERT_EQUAL(std::string::npos, fakeNetwork.serial_output.find("Communication: Live", stale_position));

    fakeNetwork.response = "{\"v\":1,\"relay_command\":\"OFF\"}\n";
    fakeNetwork.now_ms = 11101;
    loop();
    TEST_ASSERT_NOT_EQUAL(std::string::npos, fakeNetwork.serial_output.find("Communication: Live", stale_position));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, fakeNetwork.serial_output.find("Relay command: OFF", stale_position));

    fakeNetwork.access_point_available = false;
    fakeNetwork.wifi_status = WL_DISCONNECTED;
    fakeNetwork.wifi_begin_duration_ms = 0;
    fakeNetwork.now_ms = 16101;
    loop();
    int attempts = fakeNetwork.wifi_attempts;

    fakeNetwork.now_ms = 17100;
    loop();
    TEST_ASSERT_EQUAL_INT(attempts, fakeNetwork.wifi_attempts);
    fakeNetwork.now_ms = 17101;
    loop();
    TEST_ASSERT_EQUAL_INT(++attempts, fakeNetwork.wifi_attempts);

    fakeNetwork.now_ms = 19100;
    loop();
    TEST_ASSERT_EQUAL_INT(attempts, fakeNetwork.wifi_attempts);
    fakeNetwork.now_ms = 19101;
    loop();
    TEST_ASSERT_EQUAL_INT(++attempts, fakeNetwork.wifi_attempts);

    fakeNetwork.now_ms = 23101;
    loop();
    TEST_ASSERT_EQUAL_INT(++attempts, fakeNetwork.wifi_attempts);
    fakeNetwork.now_ms = 28100;
    loop();
    TEST_ASSERT_EQUAL_INT(attempts, fakeNetwork.wifi_attempts);
    fakeNetwork.now_ms = 28101;
    loop();
    TEST_ASSERT_EQUAL_INT(++attempts, fakeNetwork.wifi_attempts);

    fakeNetwork.access_point_available = true;
    fakeNetwork.now_ms = 33101;
    loop();
    TEST_ASSERT_TRUE(fakeNetwork.tcp_connected);
    fakeNetwork.now_ms = 38100;
    loop();
    TEST_ASSERT_TRUE(fakeNetwork.tcp_connected);
    fakeNetwork.now_ms = 38101;
    loop();
    TEST_ASSERT_FALSE(fakeNetwork.tcp_connected);

    fakeNetwork.now_ms = 43101;
    loop();
    fakeNetwork.response = "{\"v\":1,\"relay_command\":\"OFF\"}\n";
    fakeNetwork.now_ms = 43102;
    loop();
    TEST_ASSERT_TRUE(fakeNetwork.tcp_connected);
    fakeNetwork.max_write_size = 3;
    fakeNetwork.now_ms = 44102;
    loop();
    TEST_ASSERT_FALSE(fakeNetwork.tcp_connected);
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Failed to send status request"));

    fakeNetwork.max_write_size = -1;
    fakeNetwork.now_ms = 48102;
    fakeNetwork.response = "{\"v\":1,\"relay_command\":\"OFF\"}\n";
    loop();
    TEST_ASSERT_TRUE(fakeNetwork.tcp_connected);

    fakeNetwork.now_ms = 53101;
    fakeNetwork.available_duration_ms = 1;
    fakeNetwork.stop_duration_ms = 1000;
    loop();
    TEST_ASSERT_EQUAL_UINT32(53102, fakeNetwork.last_stale_report_ms);
}

}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testReconnectsWifiAndWaitsForAcknowledgedStatus);
    return UNITY_END();
}
