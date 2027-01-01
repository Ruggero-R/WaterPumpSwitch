#include <unity.h>

#include <ctime>

#include "WiFi.h"
#include "WiFiUdp.h"
#include "../../sketches/Opta/RetainedStorageDetail.h"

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

void runFakeWifiAttempt() {
    attemptWifiConnection();
}

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

namespace {

using namespace water_pump::opta_retained::detail;

ScheduleState scheduleWithPeriod(
    uint8_t weekday,
    uint16_t start_minute,
    uint16_t end_minute) {
    ScheduleState schedule;
    ScheduleRequest request = {};
    request.weekday = weekday;
    request.period_count = 1;
    request.periods[0] = {start_minute, end_minute};
    submitScheduleRequest(schedule, request);
    return schedule;
}

LegacyRetainedScheduleSlot legacySlot(
    uint32_t sequence,
    uint8_t weekday,
    uint16_t start_minute,
    uint16_t end_minute) {
    LegacyRetainedScheduleSlot slot = {};
    slot.sequence = sequence;
    slot.format_version = 1;
    slot.schedule = {weekday, start_minute, end_minute};
    slot.occupied = 1;
    uint32_t checksum = 2166136261u;
    const uint32_t values[] = {
        slot.sequence,
        slot.format_version,
        slot.schedule.weekday,
        slot.schedule.start_minute,
        slot.schedule.end_minute
    };
    for (uint8_t index = 0; index < 5; ++index) {
        for (uint8_t byte = 0; byte < 4; ++byte) {
            checksum ^= (values[index] >> (byte * 8)) & 0xff;
            checksum *= 16777619u;
        }
    }
    slot.checksum = checksum;
    return slot;
}

void resetOptaState() {
    fakeNetwork = FakeNetwork();
    fake_rtc_time = 0;
    retained_slots[0] = {};
    retained_slots[1] = {};
    retained_schedule = ScheduleState();
    confirmed_clock = {0, 0, 0, 0, 0};
    trusted_clock = {false, 0, 0, 0, 0, 0};
    clock_confirmed = false;
    retained_clock_storage_ready = true;
    manual_override = {};
    opta_bypass_status = MaintenanceBypassStatus::none;
    schedule_migrated_from_legacy = false;
    migrated_legacy_schedule = ScheduleState();
    migrated_legacy_sequence = 0;
    opta_relay_command = RelayCommand::off;
    opta_recovery_fault = RecoveryFaultStatus::persisted_state_unavailable;
    opta_switching_fault = SwitchingFaultStatus::none;
    opta_bypass_button_pressed = false;
    opta_bypass_press_started_ms = 0;
    opta_bypass_long_press_active = false;
    opta_bypass_status = MaintenanceBypassStatus::none;
    request_length = 0;
    request_overflow = false;
}

void testConnectsToRouterAndRetriesWithoutBlockingControl() {
    resetOptaState();
    fakeNetwork.access_point_available = false;
    fakeNetwork.wifi_auto_complete = false;
    setup();

    retained_schedule = scheduleWithPeriod(1, 600, 602);
    confirmed_clock = {2026, 12, 28, 1, 600};
    trusted_clock = {true, 2026, 12, 28, 1, 599};
    clock_confirmed = true;
    tm local_time = {};
    local_time.tm_year = 126;
    local_time.tm_mon = 11;
    local_time.tm_mday = 28;
    local_time.tm_hour = 10;
    local_time.tm_isdst = -1;
    fake_rtc_time = mktime(&local_time);
    loop();
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, opta_relay_command);
    TEST_ASSERT_FALSE(fakeNetwork.server_started);
    TEST_ASSERT_EQUAL_INT(0, fakeNetwork.wifi_attempts);

    runFakeWifiAttempt();
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Opta Wi-Fi connection failed; retrying"));
    fakeNetwork.now_ms = 4999;
    loop();
    TEST_ASSERT_EQUAL_INT(1, fakeNetwork.wifi_attempts);
    fakeNetwork.now_ms = 5000;
    loop();
    TEST_ASSERT_EQUAL_INT(1, fakeNetwork.wifi_attempts);
    fakeNetwork.access_point_available = true;
    runFakeWifiAttempt();
    loop();
    TEST_ASSERT_TRUE(fakeNetwork.server_started);
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.serial_output.find("Opta Wi-Fi connected, IP: 192.168.1.50"));

    fakeNetwork.wifi_status = WL_DISCONNECTED;
    loop();
    TEST_ASSERT_FALSE(fakeNetwork.server_started);
    runFakeWifiAttempt();
    loop();
    TEST_ASSERT_TRUE(fakeNetwork.server_started);
}

void testStatusServerHandlesFragmentedFramesAndIdleClients() {
    resetOptaState();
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
        "{\"v\":2,\"relay_command\":\"OFF\",\"fault\":\"PERSISTED_STATE_UNAVAILABLE\",\"switching_fault\":\"NONE\",\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"UNTRUSTED\",\"next_present\":false,\"current_present\":false,\"override_type\":\"NONE\",\"override_mode\":\"NONE\"}",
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
        "{\"v\":2,\"relay_command\":\"OFF\",\"fault\":\"PERSISTED_STATE_UNAVAILABLE\",\"switching_fault\":\"NONE\",\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"UNTRUSTED\",\"next_present\":false,\"current_present\":false,\"override_type\":\"NONE\",\"override_mode\":\"NONE\"}",
        fakeNetwork.request.c_str());
}

void testOwnerClockCorrectionReturnsAppliedOrRejected() {
    resetOptaState();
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
    resetOptaState();
    retained_slots[0] =
        makeRetainedScheduleSlot(1, scheduleWithPeriod(1, 600, 602));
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

void testInjectedSwitchingFaultPreservesRelayCommandAndIsReported() {
    resetOptaState();
    retained_slots[0] =
        makeRetainedScheduleSlot(1, scheduleWithPeriod(1, 600, 602));
    setup();

    fakeNetwork.incoming_client = true;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":12,\"day\":28,\"weekday\":1,\"minute\":600}\n";
    loop();
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, opta_relay_command);

    opta_switching_fault = SwitchingFaultStatus::active;
    fake_rtc_time += 180;
    loop();

    TEST_ASSERT_EQUAL_INT(RelayCommand::on, opta_relay_command);
    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"relay_command\":\"ON\""));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"switching_fault\":\"ACTIVE\""));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"pump_operation\":\"UNCONFIRMED\""));
}

void testExtendedStatusWithSwitchingFaultIsComplete() {
    resetOptaState();
    setup();
    retained_schedule = scheduleWithPeriod(0, 0, 1);
    confirmed_clock = {2100, 12, 31, 5, 1439};
    clock_confirmed = true;
    manual_override = {
        true,
        OverrideMode::force_off,
        ManualOverrideType::end_time,
        0,
        0,
        {2100, 12, 31, 5, 1439}
    };
    opta_recovery_fault = RecoveryFaultStatus::none;
    opta_relay_command = RelayCommand::on;
    opta_switching_fault = SwitchingFaultStatus::active;
    opta_bypass_status = MaintenanceBypassStatus::removal_pending_ack;

    fakeNetwork.incoming_client = true;
    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}\n";
    loop();

    TEST_ASSERT_TRUE(fakeNetwork.request.size() > 512);
    TEST_ASSERT_EQUAL_INT('}', fakeNetwork.request.back());
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"switching_fault\":\"ACTIVE\""));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"bypass_status\":\"REMOVAL_PENDING_ACK\""));
}

void testNextTransitionAtMidnightUsesNextDate() {
    resetOptaState();
    retained_slots[0] =
        makeRetainedScheduleSlot(1, scheduleWithPeriod(1, 1380, 1440));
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

void testManualOverrideApplyReplaceCancelAndExpire() {
    resetOptaState();
    retained_slots[0] =
        makeRetainedScheduleSlot(1, scheduleWithPeriod(1, 600, 700));
    setup();

    fakeNetwork.incoming_client = true;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":12,\"day\":28,\"weekday\":1,\"minute\":610}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"confirm_time_ack\",\"result\":\"APPLIED\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, opta_relay_command);

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"preview_override\",\"mode\":\"OFF\","
        "\"kind\":\"DURATION\",\"minutes\":5,\"expected_year\":2026,"
        "\"expected_month\":12,\"expected_day\":28,"
        "\"expected_minute\":610}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"override_preview\",\"result\":\"READY\","
        "\"end_year\":2026,\"end_month\":12,\"end_day\":28,"
        "\"end_weekday\":1,\"end_minute\":615}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_FALSE(manual_override.active);

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"manual_override\",\"mode\":\"OFF\","
        "\"kind\":\"DURATION\",\"minutes\":5,\"expected_year\":2026,"
        "\"expected_month\":12,\"expected_day\":28,"
        "\"expected_minute\":610,\"expected_end_year\":2026,"
        "\"expected_end_month\":12,\"expected_end_day\":28,"
        "\"expected_end_minute\":620}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"override_ack\",\"result\":\"REJECTED\","
        "\"reason\":\"preview_mismatch\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_FALSE(manual_override.active);

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"manual_override\",\"mode\":\"OFF\","
        "\"kind\":\"DURATION\",\"minutes\":5,\"expected_year\":2026,"
        "\"expected_month\":12,\"expected_day\":28,"
        "\"expected_minute\":610,\"expected_end_year\":2026,"
        "\"expected_end_month\":12,\"expected_end_day\":28,"
        "\"expected_end_minute\":615}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"override_ack\",\"result\":\"APPLIED\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_EQUAL_INT(OverrideMode::force_off, manual_override.mode);
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, opta_relay_command);

    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos, fakeNetwork.request.find("\"override_type\":\"DURATION\""));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos, fakeNetwork.request.find("\"override_mode\":\"OFF\""));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos, fakeNetwork.request.find("\"override_minute\":615"));

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"manual_override\",\"mode\":\"ON\","
        "\"kind\":\"DURATION\",\"minutes\":60,\"expected_year\":2026,"
        "\"expected_month\":12,\"expected_day\":28,"
        "\"expected_minute\":609}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"override_ack\",\"result\":\"REJECTED\","
        "\"reason\":\"clock_changed\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_EQUAL_INT(OverrideMode::force_off, manual_override.mode);

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"manual_override\",\"mode\":\"ON\","
        "\"kind\":\"DURATION\",\"minutes\":7,\"expected_year\":2026,"
        "\"expected_month\":12,\"expected_day\":28,"
        "\"expected_minute\":610}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"override_ack\",\"result\":\"REJECTED\","
        "\"reason\":\"invalid_request\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_EQUAL_INT(OverrideMode::force_off, manual_override.mode);

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"manual_override\",\"mode\":\"ON\","
        "\"kind\":\"END_TIME\",\"end_minute\":660,"
        "\"expected_year\":2026,\"expected_month\":12,"
        "\"expected_day\":28,\"expected_minute\":610,"
        "\"expected_end_year\":2026,\"expected_end_month\":12,"
        "\"expected_end_day\":28,\"expected_end_minute\":660}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"override_ack\",\"result\":\"APPLIED\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_EQUAL_INT(OverrideMode::force_on, manual_override.mode);
    TEST_ASSERT_EQUAL_INT(ManualOverrideType::end_time, manual_override.type);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, opta_relay_command);

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"cancel_override\"}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"override_ack\",\"result\":\"APPLIED\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_FALSE(manual_override.active);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, opta_relay_command);

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"manual_override\",\"mode\":\"OFF\","
        "\"kind\":\"DURATION\",\"minutes\":5,\"expected_year\":2026,"
        "\"expected_month\":12,\"expected_day\":28,"
        "\"expected_minute\":610}\n";
    loop();
    TEST_ASSERT_TRUE(manual_override.active);
    fakeNetwork.now_ms += 300000;
    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}\n";
    loop();
    TEST_ASSERT_FALSE(manual_override.active);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, opta_relay_command);
}

void testManualOverrideIsDiscardedByRestart() {
    resetOptaState();
    retained_slots[0] =
        makeRetainedScheduleSlot(1, scheduleWithPeriod(1, 600, 700));
    setup();
    fakeNetwork.incoming_client = true;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":12,\"day\":28,\"weekday\":1,\"minute\":610}\n";
    loop();
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"manual_override\",\"mode\":\"OFF\","
        "\"kind\":\"DURATION\",\"minutes\":60,\"expected_year\":2026,"
        "\"expected_month\":12,\"expected_day\":28,"
        "\"expected_minute\":610}\n";
    loop();
    TEST_ASSERT_TRUE(manual_override.active);

    setup();
    TEST_ASSERT_FALSE(manual_override.active);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, opta_relay_command);
}

void testScheduleEditCopyAndRejectAreAcknowledgedEndToEnd() {
    resetOptaState();
    setup();
    fakeNetwork.incoming_client = true;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":12,\"day\":28,\"weekday\":1,\"minute\":600}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"confirm_time_ack\",\"result\":\"APPLIED\"}",
        fakeNetwork.request.c_str());

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"09:00\",\"10:30\"],[\"10:00\",\"11:00\"],"
        "[\"09:00\",\"10:30\"]]}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"APPLIED\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_EQUAL_UINT8(2, retained_schedule.weekdays[1].period_count);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, opta_relay_command);

    fakeNetwork.response = "{\"v\":2,\"type\":\"get_status\"}\n";
    loop();
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fakeNetwork.request.find("\"next_minute\":660"));

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"schedule_copy\",\"source_weekday\":1,"
        "\"target_weekdays\":[2,3]}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"APPLIED\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_EQUAL_UINT8(2, retained_schedule.weekdays[2].period_count);
    TEST_ASSERT_EQUAL_UINT8(2, retained_schedule.weekdays[3].period_count);
    const uint32_t previous_slot_checksum = retained_slots[0].checksum;
    const uint32_t accepted_slot_checksum = retained_slots[1].checksum;

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"10:00\",\"10:00\"]]}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"REJECTED\","
        "\"reason\":\"invalid_schedule\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_EQUAL_UINT8(2, retained_schedule.weekdays[1].period_count);
    TEST_ASSERT_EQUAL_UINT16(
        540, retained_schedule.weekdays[1].periods[0].start_minute);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, opta_relay_command);
    TEST_ASSERT_EQUAL_UINT32(
        previous_slot_checksum, retained_slots[0].checksum);
    TEST_ASSERT_EQUAL_UINT32(
        accepted_slot_checksum, retained_slots[1].checksum);

    ScheduleState recovered;
    TEST_ASSERT_TRUE(recoverRetainedSchedule(retained_slots, recovered));
    TEST_ASSERT_EQUAL_UINT8(2, recovered.weekdays[3].period_count);
}

void testScheduleChangeCancelsOverrideOnlyAfterPersistentChange() {
    resetOptaState();
    retained_slots[0] =
        makeRetainedScheduleSlot(1, scheduleWithPeriod(1, 600, 700));
    setup();
    fakeNetwork.incoming_client = true;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":12,\"day\":28,\"weekday\":1,\"minute\":610}\n";
    loop();
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"manual_override\",\"mode\":\"OFF\","
        "\"kind\":\"DURATION\",\"minutes\":5,\"expected_year\":2026,"
        "\"expected_month\":12,\"expected_day\":28,"
        "\"expected_minute\":610}\n";
    loop();
    TEST_ASSERT_TRUE(manual_override.active);
    const uint32_t retained_checksum = retained_slots[0].checksum;

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"10:00\",\"11:40\"]]}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"APPLIED\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_TRUE(manual_override.active);
    TEST_ASSERT_EQUAL_UINT32(retained_checksum, retained_slots[0].checksum);
    TEST_ASSERT_EQUAL_UINT8(0, retained_slots[1].occupied);

    retained_clock_storage_ready = false;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"10:20\",\"11:40\"]]}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"REJECTED\","
        "\"reason\":\"storage_unavailable\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_TRUE(manual_override.active);
    TEST_ASSERT_EQUAL_UINT16(
        600, retained_schedule.weekdays[1].periods[0].start_minute);
    TEST_ASSERT_EQUAL_UINT32(retained_checksum, retained_slots[0].checksum);

    retained_clock_storage_ready = true;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"10:20\",\"11:40\"]]}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"APPLIED\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_FALSE(manual_override.active);
    TEST_ASSERT_EQUAL_UINT16(
        620, retained_schedule.weekdays[1].periods[0].start_minute);
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, opta_relay_command);
}

void testReorderedScheduleEditGetsScheduleRejection() {
    resetOptaState();
    setup();
    fakeNetwork.incoming_client = true;
    fakeNetwork.response =
        "{\"weekday\":1,\"v\":2,\"type\":\"schedule_edit\","
        "\"periods\":[[\"09:00\",\"10:30\"]]}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"REJECTED\","
        "\"reason\":\"invalid_request\"}", fakeNetwork.request.c_str());
    fakeNetwork.response = "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":1}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":false,\"periods\":[]}", fakeNetwork.request.c_str());
}

void testScheduleReadReportsAcceptedDataWithoutChangingIt() {
    resetOptaState();
    setup();
    fakeNetwork.incoming_client = true;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":1}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":false,\"periods\":[]}",
        fakeNetwork.request.c_str());

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"08:00\",\"09:00\"],[\"23:00\",\"24:00\"]]}\n";
    loop();
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":1}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":[[\"08:00\",\"09:00\"],"
        "[\"23:00\",\"24:00\"]]}",
        fakeNetwork.request.c_str());

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":2,"
        "\"periods\":[[\"01:00\",\"02:00\"],[\"03:00\",\"04:00\"],"
        "[\"05:00\",\"06:00\"],[\"23:00\",\"24:00\"]]}\n";
    loop();
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":2}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":2,"
        "\"configured\":true,\"periods\":[[\"01:00\",\"02:00\"],"
        "[\"03:00\",\"04:00\"],[\"05:00\",\"06:00\"],"
        "[\"23:00\",\"24:00\"]]}",
        fakeNetwork.request.c_str());

    const uint32_t checksum = retained_slots[0].checksum;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":7}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_day\",\"result\":\"REJECTED\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_EQUAL_UINT32(checksum, retained_slots[0].checksum);
}

void testUiResponsesCarryRequestIdentityWithoutChangingSerialResponses() {
    resetOptaState();
    setup();
    fakeNetwork.incoming_client = true;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"ui\",\"id\":42,\"payload\":"
        "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":1}}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"ui_ack\",\"id\":42,\"payload\":"
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":false,\"periods\":[]}}",
        fakeNetwork.request.c_str());

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"ui\",\"id\":43,\"payload\":"
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"08:00\",\"09:00\"]]}}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"ui_ack\",\"id\":43,\"payload\":"
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"APPLIED\"}}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_EQUAL_UINT8(1, retained_schedule.weekdays[1].period_count);

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":1}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":[[\"08:00\",\"09:00\"]]}",
        fakeNetwork.request.c_str());

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"ui\",\"id\":0,\"payload\":"
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,\"periods\":[]}}\n";
    loop();
    TEST_ASSERT_FALSE(fakeNetwork.tcp_connected);
    TEST_ASSERT_EQUAL_UINT8(1, retained_schedule.weekdays[1].period_count);
}

void testLegacyRetainedScheduleMigratesWithoutChangingItsMeaning() {
    LegacyRetainedScheduleSlot old_slots[2] = {
        legacySlot(4, 6, 1380, 1440),
        legacySlot(5, 1, 480, 540)
    };
    old_slots[1].checksum ^= 1;
    RetainedScheduleSlot migrated[2] = {};
    TEST_ASSERT_TRUE(migrateLegacyScheduleSlots(old_slots, migrated));

    ScheduleState recovered;
    TEST_ASSERT_TRUE(recoverRetainedSchedule(migrated, recovered));
    TEST_ASSERT_EQUAL_UINT8(1, recovered.weekdays[6].period_count);
    TEST_ASSERT_EQUAL_UINT16(
        1380, recovered.weekdays[6].periods[0].start_minute);
    TEST_ASSERT_EQUAL_UINT16(
        1440, recovered.weekdays[6].periods[0].end_minute);

    old_slots[0] = legacySlot(4, 6, 700, 700);
    TEST_ASSERT_FALSE(migrateLegacyScheduleSlots(old_slots, migrated));
}

void testUserButtonLongPressActivatesAndReleasePendingAcknowledgement() {
    resetOptaState();
    refreshMaintenanceBypassButton(true, 100);
    TEST_ASSERT_EQUAL_INT(
        MaintenanceBypassStatus::none, opta_bypass_status);
    refreshMaintenanceBypassButton(true, 5099);
    TEST_ASSERT_EQUAL_INT(
        MaintenanceBypassStatus::none, opta_bypass_status);
    refreshMaintenanceBypassButton(true, 5100);
    TEST_ASSERT_EQUAL_INT(
        MaintenanceBypassStatus::active, opta_bypass_status);
    refreshMaintenanceBypassButton(false, 5200);
    TEST_ASSERT_EQUAL_INT(
        MaintenanceBypassStatus::removal_pending_ack, opta_bypass_status);
}

void testMaintenanceBypassRequiresRemovalAcknowledgement() {
    resetOptaState();
    retained_slots[0] =
        makeRetainedScheduleSlot(1, scheduleWithPeriod(1, 540, 600));
    setup();
    fakeNetwork.incoming_client = true;
    fakeNetwork.response =
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":12,\"day\":28,\"weekday\":1,\"minute\":550}\n";
    loop();

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"bypass_feedback\",\"active\":true}\n";
    loop();
    TEST_ASSERT_EQUAL_INT(
        MaintenanceBypassStatus::active, opta_bypass_status);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, opta_relay_command);

    fakeNetwork.response =
        "{\"active\":false,\"v\":2,\"type\":\"bypass_feedback\"}\n";
    loop();
    TEST_ASSERT_EQUAL_INT(
        MaintenanceBypassStatus::removal_pending_ack, opta_bypass_status);

    fakeNetwork.response =
        "{\"v\":2,\"type\":\"acknowledge_bypass\"}\n";
    loop();
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"bypass_ack\",\"result\":\"APPLIED\"}",
        fakeNetwork.request.c_str());
    TEST_ASSERT_EQUAL_INT(
        MaintenanceBypassStatus::none, opta_bypass_status);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, opta_relay_command);
}

void testScheduleReplacementPreparesInactiveSlotAndPreservesLegacyCopy() {
    resetOptaState();
    retained_slots[0] =
        makeRetainedScheduleSlot(10, scheduleWithPeriod(1, 480, 540));
    retained_slots[1] =
        makeRetainedScheduleSlot(9, scheduleWithPeriod(2, 600, 660));
    const uint32_t previous_checksum = retained_slots[0].checksum;

    RetainedScheduleSlot replacement = {};
    uint8_t target_index = 0;
    TEST_ASSERT_TRUE(prepareRetainedScheduleSlot(
        scheduleWithPeriod(1, 500, 550), replacement, target_index));
    TEST_ASSERT_EQUAL_UINT8(1, target_index);
    TEST_ASSERT_EQUAL_UINT32(11, replacement.sequence);
    TEST_ASSERT_EQUAL_UINT32(previous_checksum, retained_slots[0].checksum);

    retained_slots[0] = {};
    retained_slots[1] = {};
    schedule_migrated_from_legacy = true;
    migrated_legacy_sequence = 5;
    retained_clock_storage_ready = false;
    TEST_ASSERT_FALSE(prepareRetainedScheduleSlot(
        scheduleWithPeriod(1, 500, 550), replacement, target_index));
    TEST_ASSERT_TRUE(schedule_migrated_from_legacy);

    retained_clock_storage_ready = true;
    TEST_ASSERT_TRUE(prepareRetainedScheduleSlot(
        scheduleWithPeriod(1, 500, 550), replacement, target_index));
    TEST_ASSERT_EQUAL_UINT8(1, target_index);
    TEST_ASSERT_EQUAL_UINT32(6, replacement.sequence);
}

void testAnnouncesBroadcastOnlyWhileConnectedAndReopensAfterEachWifiAttempt() {
    fakeNetwork = FakeNetwork();
    announce_open = false;

    announceOpta();
    TEST_ASSERT_EQUAL_INT(0, fakeNetwork.udp_sent_count);
    TEST_ASSERT_EQUAL_INT(0, fakeNetwork.udp_begins);

    fakeNetwork.wifi_status = WL_CONNECTED;
    announceOpta();
    announceOpta();
    TEST_ASSERT_EQUAL_INT(2, fakeNetwork.udp_sent_count);
    TEST_ASSERT_EQUAL_INT(1, fakeNetwork.udp_begins);
    TEST_ASSERT_EQUAL_STRING("255.255.255.255", fakeNetwork.udp_sent_address.c_str());
    TEST_ASSERT_EQUAL_UINT16(8081, fakeNetwork.udp_sent_port);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"opta_announce\"}",
        fakeNetwork.udp_sent_payload.c_str());

    attemptWifiConnection();
    TEST_ASSERT_EQUAL_INT(1, fakeNetwork.udp_stops);
    announceOpta();
    TEST_ASSERT_EQUAL_INT(2, fakeNetwork.udp_begins);
}

}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testConnectsToRouterAndRetriesWithoutBlockingControl);
    RUN_TEST(testStatusServerHandlesFragmentedFramesAndIdleClients);
    RUN_TEST(testOwnerClockCorrectionReturnsAppliedOrRejected);
    RUN_TEST(testScheduleTracksRtcWithoutConnectedClient);
    RUN_TEST(testInjectedSwitchingFaultPreservesRelayCommandAndIsReported);
    RUN_TEST(testExtendedStatusWithSwitchingFaultIsComplete);
    RUN_TEST(testNextTransitionAtMidnightUsesNextDate);
    RUN_TEST(testManualOverrideApplyReplaceCancelAndExpire);
    RUN_TEST(testManualOverrideIsDiscardedByRestart);
    RUN_TEST(testScheduleEditCopyAndRejectAreAcknowledgedEndToEnd);
    RUN_TEST(testScheduleChangeCancelsOverrideOnlyAfterPersistentChange);
    RUN_TEST(testReorderedScheduleEditGetsScheduleRejection);
    RUN_TEST(testScheduleReadReportsAcceptedDataWithoutChangingIt);
    RUN_TEST(testUiResponsesCarryRequestIdentityWithoutChangingSerialResponses);
    RUN_TEST(testLegacyRetainedScheduleMigratesWithoutChangingItsMeaning);
    RUN_TEST(testUserButtonLongPressActivatesAndReleasePendingAcknowledgement);
    RUN_TEST(testMaintenanceBypassRequiresRemovalAcknowledgement);
    RUN_TEST(testScheduleReplacementPreparesInactiveSlotAndPreservesLegacyCopy);
    RUN_TEST(testAnnouncesBroadcastOnlyWhileConnectedAndReopensAfterEachWifiAttempt);
    return UNITY_END();
}
