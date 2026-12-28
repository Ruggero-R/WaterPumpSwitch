#include <unity.h>

#include <ctime>

#include "WiFi.h"

FakeNetwork fakeNetwork;
FakeSerial Serial;
FakeWiFi WiFi;
time_t fake_rtc_time = 0;

time_t fakeTime(time_t* result) {
    if (result != nullptr) {
        *result = fake_rtc_time;
    }
    return fake_rtc_time;
}

#define time fakeTime
#include "../../sketches/Opta/Opta.ino"
#undef time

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

void testScheduleTracksRtcWithoutConnectedClient() {
    fakeNetwork = FakeNetwork();
    retained_slots[0] = makeRetainedScheduleSlot(1, {1, 600, 602});
    setup();

    fakeNetwork.incoming_client = true;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":12,\"day\":28,\"weekday\":1,\"minute\":599}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"confirm_time_ack\",\"result\":\"APPLIED\"}",
        fakeNetwork.request.c_str());

    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"relay_command\":\"OFF\""));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"next_minute\":600"));

    fakeNetwork.tcp_connected = false;
    fake_rtc_time += 60;
    loop();

    fakeNetwork.incoming_client = true;
    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"relay_command\":\"ON\""));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"next_minute\":602"));

    fake_rtc_time += 180;
    loop();
    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"relay_command\":\"OFF\""));

    fake_rtc_time -= 180;
    loop();
    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"relay_command\":\"ON\""));

    fake_rtc_time = 0;
    loop();
    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"fault\":\"INVALID_CLOCK\""));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"relay_command\":\"ON\""));

    fakeNetwork = FakeNetwork();
    setup();
    fakeNetwork.incoming_client = true;
    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"clock_status\":\"UNTRUSTED\""));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"relay_command\":\"OFF\""));
}

void testNextTransitionAtMidnightUsesNextDate() {
    fakeNetwork = FakeNetwork();
    retained_slots[0] = makeRetainedScheduleSlot(1, {1, 1380, 1440});
    setup();

    fakeNetwork.incoming_client = true;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":12,\"day\":28,\"weekday\":1,\"minute\":1439}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"confirm_time_ack\",\"result\":\"APPLIED\"}",
        fakeNetwork.request.c_str());

    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"next_day\":29"));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"next_minute\":0"));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"next_relay\":\"OFF\""));
}

}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testStartsAccessPointAtStaticAddress);
    RUN_TEST(testOwnerClockCorrectionReturnsAppliedOrRejected);
    RUN_TEST(testScheduleTracksRtcWithoutConnectedClient);
    RUN_TEST(testNextTransitionAtMidnightUsesNextDate);
    return UNITY_END();
}
