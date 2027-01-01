#include <unity.h>

#include "WiFi.h"
#include "WiFiUdp.h"
#include "Arduino_GigaDisplay_GFX.h"

FakeNetwork fakeNetwork;
FakeSerial Serial;
FakeWiFi WiFi;

#include "../../sketches/Giga/Giga.ino"

extern "C" void setUp(void) {
    fakeNetwork = FakeNetwork();
    opta_discovered = false;
    discovery_open = false;
}
extern "C" void tearDown(void) {}

namespace {

void announceOpta(const char* from, const char* payload = network::opta_announce) {
    fakeNetwork.udp_incoming.push_back({from, payload});
}

void testConnectsToTheAnnouncedOptaAddressOnly() {
    setup();
    fakeNetwork.now_ms = 1000;
    loop();
    TEST_ASSERT_EQUAL_INT(0, fakeNetwork.tcp_attempts);
    TEST_ASSERT_TRUE(fakeNetwork.udp_open);

    announceOpta("192.168.1.3", "{\"v\":2,\"type\":\"opta_announce\"}\n");
    announceOpta("192.168.1.9", "{\"v\":2,\"type\":\"opta_announce\",\"x\":1}");
    announceOpta("192.168.1.8", "{\"v\":2,\"type\":\"other\"}");
    loop();
    TEST_ASSERT_EQUAL_INT(0, fakeNetwork.tcp_attempts);

    announceOpta("192.168.1.3");
    loop();
    TEST_ASSERT_EQUAL_STRING("192.168.1.3", fakeNetwork.tcp_address.c_str());
}

void testRediscoversMovedOptaAfterConnectionLoss() {
    setup();
    announceOpta("192.168.1.3");
    fakeNetwork.now_ms = 1000;
    loop();
    TEST_ASSERT_TRUE(fakeNetwork.tcp_connected);

    announceOpta("192.168.1.7");
    loop();
    TEST_ASSERT_EQUAL_STRING("192.168.1.3", fakeNetwork.tcp_address.c_str());
    TEST_ASSERT_EQUAL_INT(1, fakeNetwork.tcp_attempts);

    fakeNetwork.tcp_connected = false;
    fakeNetwork.access_point_available = false;
    fakeNetwork.wifi_status = WL_DISCONNECTED;
    fakeNetwork.now_ms = 6000;
    loop();
    TEST_ASSERT_FALSE(fakeNetwork.udp_open);

    fakeNetwork.access_point_available = true;
    fakeNetwork.now_ms = 20000;
    loop();
    TEST_ASSERT_EQUAL_STRING("192.168.1.7", fakeNetwork.tcp_address.c_str());
    TEST_ASSERT_TRUE(fakeNetwork.tcp_connected);
    loop();
    TEST_ASSERT_TRUE(fakeNetwork.udp_open);
}

void testReconnectsWifiAndWaitsForAcknowledgedStatus() {
    setup();
    announceOpta("192.168.1.3");
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Recovery fault: Unknown"));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Active clock state: Unknown"));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Next schedule transition: Unknown"));
    fakeNetwork.now_ms = 1000;
    loop();
    TEST_ASSERT_EQUAL_STRING("192.168.1.3", fakeNetwork.tcp_address.c_str());
    TEST_ASSERT_EQUAL_UINT32(25, fakeNetwork.socket_timeout_ms);
    fakeNetwork.response =
        std::string(257, 'x') +
        "{\"v\":2,\"relay_command\":\"ON\",\"fault\":\"NONE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"UNTRUSTED\",\"next_present\":false}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"get_status\"}\n",
        fakeNetwork.request.c_str());
    TEST_ASSERT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Communication: Live"));
    fakeNetwork.response =
        "{\"v\":2,\"relay_command\":\"ON\","
        "\"fault\":\"PERSISTED_STATE_UNAVAILABLE\","
        "\"switching_fault\":\"ACTIVE\","
        "\"pump_operation\":\"UNCONFIRMED\","
        "\"clock_status\":\"UNTRUSTED\",\"next_present\":false}";
    loop();
    TEST_ASSERT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Communication: Live"));
    fakeNetwork.response = "\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(std::string::npos, fakeNetwork.serial_output.find("Communication: Live"));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Recovery fault: Persisted schedule unavailable"));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Switching fault: Active"));

    fakeNetwork.response =
        "{\"v\":2,\"relay_command\":\"ON\",\"fault\":\"NONE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"TRUSTED\","
        "\"next_present\":true,\"next_year\":2026,\"next_month\":12,"
        "\"next_day\":28,\"next_weekday\":1,\"next_minute\":600,"
        "\"next_relay\":\"OFF\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find(
            "Next schedule transition: 2026-12-28 10:00 OFF"));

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

    fakeNetwork.response = "{\"v\":2,\"relay_command\":\"OFF\",\"fault\":\"NONE\",\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"UNTRUSTED\",\"next_present\":false}\n";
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
    fakeNetwork.response =
        "{\"v\":2,\"relay_command\":\"OFF\",\"fault\":\"NONE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"UNTRUSTED\",\"next_present\":false}\n";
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
    fakeNetwork.response =
        "{\"v\":2,\"relay_command\":\"OFF\",\"fault\":\"NONE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"UNTRUSTED\",\"next_present\":false}\n";
    loop();
    TEST_ASSERT_TRUE(fakeNetwork.tcp_connected);

    fakeNetwork.now_ms = 53101;
    fakeNetwork.available_duration_ms = 1;
    fakeNetwork.stop_duration_ms = 1000;
    loop();
    TEST_ASSERT_EQUAL_UINT32(53102, fakeNetwork.last_stale_report_ms);
}

void testOwnerCanSendConfirmedTimeThroughGiga() {
    setup();
    fakeNetwork.now_ms = 1000;
    fakeNetwork.access_point_available = true;
    fakeNetwork.wifi_status = WL_CONNECTED;
    fakeNetwork.tcp_connected = true;
    fakeNetwork.serial_input =
        "{\"v\":2,\"type\" : \"confirm_time\",\"year\":2026,"
        "\"month\":12,\"day\":28,\"weekday\":2,\"minute\":550}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\" : \"confirm_time\",\"year\":2026,"
        "\"month\":12,\"day\":28,\"weekday\":2,\"minute\":550}\n",
        fakeNetwork.request.c_str());

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"confirm_time_ack\",\"result\":\"APPLIED\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Clock correction: Applied"));

    fakeNetwork.serial_output.clear();
    fakeNetwork.now_ms = 1100;
    fakeNetwork.available_duration_ms = 0;
    fakeNetwork.stop_duration_ms = 1000;
    fakeNetwork.wifi_status = WL_CONNECTED;
    fakeNetwork.tcp_connected = true;
    fakeNetwork.max_write_size = 3;
    fakeNetwork.serial_input =
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":12,\"day\":28,\"weekday\":1,\"minute\":551}\n";
    loop();
    TEST_ASSERT_FALSE(fakeNetwork.tcp_connected);
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Failed to send serial request"));
}

void testOwnerCanEditScheduleAndSeeOptaAcknowledgement() {
    fakeNetwork = FakeNetwork();
    setup();
    fakeNetwork.now_ms = 1000;
    fakeNetwork.access_point_available = true;
    fakeNetwork.wifi_status = WL_CONNECTED;
    fakeNetwork.tcp_connected = true;
    fakeNetwork.serial_input =
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"08:00\",\"09:00\"]]}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"08:00\",\"09:00\"]]}\n",
        fakeNetwork.request.c_str());

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"APPLIED\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Weekly schedule: Applied"));

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"REJECTED\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Weekly schedule: Rejected"));
}

void testScheduleReadbackIsPrintedWithSerialLineEndings() {
    fakeNetwork = FakeNetwork();
    setup();
    fakeNetwork.now_ms = 1000;
    fakeNetwork.wifi_status = WL_CONNECTED;
    fakeNetwork.tcp_connected = true;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":[[\"08:00\",\"09:00\"]]}\r\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find(
            "\"configured\":true,\"periods\":[[\"08:00\",\"09:00\"]]}"));
}

void testMaintenanceBypassStatusIsPrintedForActiveAndRemovalPending() {
    fakeNetwork = FakeNetwork();
    setup();
    fakeNetwork.now_ms = 1000;
    fakeNetwork.response =
        "{\"v\":2,\"relay_command\":\"OFF\",\"fault\":\"NONE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"TRUSTED\","
        "\"next_present\":false,\"bypass_status\":\"ACTIVE\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find(
            "Maintenance bypass: Active"));

    fakeNetwork.response =
        "{\"v\":2,\"relay_command\":\"OFF\",\"fault\":\"NONE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"TRUSTED\","
        "\"next_present\":false,"
        "\"bypass_status\":\"REMOVAL_PENDING_ACK\"}\n";
    fakeNetwork.now_ms = 2001;
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find(
            "Maintenance bypass: Removal pending acknowledgement"));
}

void testExtendedStatusWithOverrideFitsReceiveFrame() {
    fakeNetwork = FakeNetwork();
    setup();
    fakeNetwork.now_ms = 1000;
    loop();
    fakeNetwork.response =
        "{\"v\":2,\"relay_command\":\"ON\",\"fault\":\"NONE\","
        "\"switching_fault\":\"ACTIVE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"TRUSTED\","
        "\"next_present\":true,\"next_year\":2026,\"next_month\":12,"
        "\"next_day\":28,\"next_weekday\":1,\"next_minute\":660,"
        "\"next_relay\":\"OFF\",\"current_present\":true,"
        "\"current_year\":2026,\"current_month\":12,\"current_day\":28,"
        "\"current_weekday\":1,\"current_minute\":600,"
        "\"override_type\":\"DURATION\",\"override_mode\":\"ON\","
        "\"override_year\":2026,\"override_month\":12,"
        "\"override_day\":28,\"override_minute\":660,"
        "\"bypass_status\":\"REMOVAL_PENDING_ACK\"}\n";
    TEST_ASSERT_TRUE(fakeNetwork.response.size() > 512);
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find(
            "Manual override: ON until 2026-12-28 11:00"));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Communication: Live"));
}

void testTouchDayReadRequiresMatchingEnvelopeOnTheSocket() {
    fakeNetwork = FakeNetwork();
    setup();
    fakeNetwork.now_ms = 1000;
    fakeNetwork.tcp_connected = true;
    fakeNetwork.response =
        "{\"v\":2,\"relay_command\":\"OFF\",\"fault\":\"NONE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"UNTRUSTED\","
        "\"next_present\":false}\n";
    loop();

    fake_touch_point = {59, 100};
    fake_touch_pressed = true;
    loop();
    fake_touch_pressed = false;
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"ui\",\"id\":1,\"payload\":"
        "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":1}}\n",
        fakeNetwork.request.c_str());

    const std::string day =
        ",\"payload\":{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":[[\"08:00\",\"09:00\"]]}}\n";
    const std::string envelope = "{\"v\":2,\"type\":\"ui_ack\",\"id\":";
    fake_display_text.clear();
    fakeNetwork.response = envelope + "2" + day + envelope + "4294967296" + day;
    loop();
    TEST_ASSERT_EQUAL(std::string::npos, fake_display_text.find("08:00 > 09:00"));

    fakeNetwork.response = envelope + "1" + day;
    loop();
    TEST_ASSERT_NOT_EQUAL(std::string::npos, fake_display_text.find("08:00 > 09:00"));
}

}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testConnectsToTheAnnouncedOptaAddressOnly);
    RUN_TEST(testRediscoversMovedOptaAfterConnectionLoss);
    RUN_TEST(testReconnectsWifiAndWaitsForAcknowledgedStatus);
    RUN_TEST(testOwnerCanSendConfirmedTimeThroughGiga);
    RUN_TEST(testOwnerCanEditScheduleAndSeeOptaAcknowledgement);
    RUN_TEST(testScheduleReadbackIsPrintedWithSerialLineEndings);
    RUN_TEST(testMaintenanceBypassStatusIsPrintedForActiveAndRemovalPending);
    RUN_TEST(testExtendedStatusWithOverrideFitsReceiveFrame);
    RUN_TEST(testTouchDayReadRequiresMatchingEnvelopeOnTheSocket);
    return UNITY_END();
}
