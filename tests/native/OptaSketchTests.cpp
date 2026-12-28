#include <unity.h>

#include "WiFi.h"

FakeNetwork fakeNetwork;
FakeSerial Serial;
FakeWiFi WiFi;

#include "../../sketches/Opta/Opta.ino"

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

namespace {

void testStartsAccessPointAtStaticAddress() {
    setup();

    TEST_ASSERT_EQUAL_STRING("192.168.4.1", fakeNetwork.configured_address.c_str());
    TEST_ASSERT_EQUAL_STRING("255.255.255.0", fakeNetwork.configured_netmask.c_str());
    TEST_ASSERT_EQUAL_STRING("192.168.4.1", fakeNetwork.configured_gateway.c_str());
    TEST_ASSERT_TRUE(fakeNetwork.access_point_started);
    TEST_ASSERT_TRUE(fakeNetwork.configured_before_access_point);
    TEST_ASSERT_TRUE(fakeNetwork.server_started);

    fakeNetwork = FakeNetwork();
    fakeNetwork.access_point_result = WL_AP_FAILED;
    setup();
    TEST_ASSERT_FALSE(fakeNetwork.server_started);
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Failed to start Opta Wi-Fi access point"));

    fakeNetwork = FakeNetwork();
    setup();
    fakeNetwork.now_ms = 100;
    fakeNetwork.force_disconnect_at_ms = 110;
    fakeNetwork.incoming_client = true;
    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}";
    loop();
    TEST_ASSERT_TRUE(fakeNetwork.request.empty());

    fakeNetwork.force_disconnect_at_ms = UINT32_MAX;
    fakeNetwork.response = "\n";
    fakeNetwork.now_ms = 200;
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"relay_command\":\"OFF\",\"fault\":\"PERSISTED_STATE_UNAVAILABLE\",\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"UNTRUSTED\",\"next_present\":false}",
        fakeNetwork.request.c_str());

    fakeNetwork.now_ms = 5199;
    loop();
    TEST_ASSERT_TRUE(fakeNetwork.tcp_connected);
    fakeNetwork.now_ms = 5200;
    loop();
    TEST_ASSERT_FALSE(fakeNetwork.tcp_connected);

    fakeNetwork.now_ms = 5201;
    fakeNetwork.incoming_client = true;
    fakeNetwork.request.clear();
    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"relay_command\":\"OFF\",\"fault\":\"PERSISTED_STATE_UNAVAILABLE\",\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"UNTRUSTED\",\"next_present\":false}",
        fakeNetwork.request.c_str());
}

void testOwnerClockCorrectionReturnsAppliedOrRejected() {
    setup();
    fakeNetwork.incoming_client = true;
    fakeNetwork.now_ms = 100;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":12,\"day\":28,\"weekday\":2,\"minute\":550}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"confirm_time_ack\",\"result\":\"APPLIED\"}",
        fakeNetwork.request.c_str());

    fakeNetwork.incoming_client = true;
    fakeNetwork.now_ms = 200;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2025,"
        "\"month\":12,\"day\":28,\"weekday\":2,\"minute\":550}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"confirm_time_ack\",\"result\":\"REJECTED\"}",
        fakeNetwork.request.c_str());
}

}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testStartsAccessPointAtStaticAddress);
    RUN_TEST(testOwnerClockCorrectionReturnsAppliedOrRejected);
    return UNITY_END();
}
