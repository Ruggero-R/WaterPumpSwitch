#include <unity.h>

#include "WiFi.h"
#include "Arduino_GigaDisplayTouch.h"
#include "../../sketches/Giga/TouchUi.h"

FakeNetwork fakeNetwork;
FakeSerial Serial;
FakeWiFi WiFi;
bool fake_touch_pressed = false;
GDTpoint_t fake_touch_point = {};
std::string sent_frame;
uint32_t sent_id = 0;
uint32_t test_now = 0;
TouchUi::SendResult send_result = TouchUi::SendResult::sent;

TouchUi::SendResult sendRequest(const char* frame, uint32_t& id) {
    sent_frame = frame;
    id = ++sent_id;
    return send_result;
}

void tap(TouchUi& ui, int x, int y) {
    fake_touch_point = {
        static_cast<uint16_t>(479 - y), static_cast<uint16_t>(x)};
    fake_touch_pressed = true;
    ui.tick(++test_now);
    fake_touch_pressed = false;
    ui.tick(test_now += 150);
}

void reply(TouchUi& ui, uint32_t id, const char* frame) {
    ui.response(id, frame, static_cast<uint16_t>(std::strlen(frame)));
}

void live(TouchUi& ui) {
    water_pump::GigaStatusState state;
    water_pump::acknowledgeGigaStatus(state, water_pump::RelayCommand::off, 0);
    water_pump::StatusSnapshot snapshot = {
        water_pump::RelayCommand::off, water_pump::RecoveryFaultStatus::none,
        water_pump::PumpOperationConfirmation::unconfirmed,
        water_pump::ClockDisplayStatus::trusted,
        {false, {0, 0, 0, 0, 0}, water_pump::RelayCommand::off}
    };
    ui.setStatus(state, snapshot);
}

extern "C" void setUp(void) {
    sent_frame.clear();
    sent_id = 0;
    test_now = 0;
    fake_touch_pressed = false;
    send_result = TouchUi::SendResult::sent;
}
extern "C" void tearDown(void) {}

namespace {

void testLandscapeRawTouchOpensSchedule() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    fake_touch_point = {69, 40};
    fake_touch_pressed = true;
    ui.tick(test_now += 10);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":1}",
        sent_frame.c_str());
}

void testOutOfRangeTouchIsIgnored() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    fake_touch_point = {69, 800};
    fake_touch_pressed = true;
    ui.tick(test_now += 10);
    TEST_ASSERT_EQUAL_UINT32(0, sent_id);
    fake_touch_pressed = false;
    ui.tick(test_now += 150);
    fake_touch_point = {480, 40};
    fake_touch_pressed = true;
    ui.tick(test_now += 10);
    TEST_ASSERT_EQUAL_UINT32(0, sent_id);
}

void testHeldTouchDoesNotConfirmClock() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    fake_touch_point = {69, 300};
    fake_touch_pressed = true;
    ui.tick(test_now += 10);
    fake_touch_pressed = false;
    ui.tick(test_now += 150);
    fake_touch_point = {59, 580};
    fake_touch_pressed = true;
    ui.tick(test_now += 10);
    fake_touch_pressed = false;
    ui.tick(test_now += 20);
    fake_touch_pressed = true;
    ui.tick(test_now += 20);
    TEST_ASSERT_EQUAL_UINT32(0, sent_id);
    fake_touch_pressed = false;
    ui.tick(test_now += 150);
    fake_touch_pressed = true;
    ui.tick(test_now += 10);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":1,\"day\":1,\"weekday\":4,\"minute\":720}",
        sent_frame.c_str());
}

void testEditRequiresReadAndMatchingAcknowledgement() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 40, 410);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":1}", sent_frame.c_str());
    const uint32_t read_id = sent_id;
    const char* day =
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":[[\"08:00\",\"09:00\"]]}";
    reply(ui, read_id + 1, day);
    tap(ui, 35, 185);
    TEST_ASSERT_EQUAL_UINT32(read_id, sent_id);
    reply(ui, read_id, day);
    tap(ui, 35, 185);
    tap(ui, 560, 175);
    tap(ui, 580, 420);
    tap(ui, 560, 430);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"08:01\",\"09:00\"]]}", sent_frame.c_str());
    const uint32_t save_id = sent_id;
    const char* applied =
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"APPLIED\"}";
    reply(ui, save_id + 1, applied);
    TEST_ASSERT_EQUAL_UINT32(save_id, sent_id);
    reply(ui, save_id, applied);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":1}", sent_frame.c_str());
}

void testUnconfiguredScheduleNeedsExplicitInitialization() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 40, 410);
    const char* unavailable =
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":false,\"periods\":[]}";
    reply(ui, sent_id, unavailable);
    tap(ui, 40, 420);
    tap(ui, 560, 430);
    TEST_ASSERT_EQUAL_UINT32(1, sent_id);
    tap(ui, 160, 430);
    reply(ui, sent_id, unavailable);
    tap(ui, 580, 420);
    tap(ui, 560, 430);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,\"periods\":[]}",
        sent_frame.c_str());
}

void testClockConfirmationComputesWeekday() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 300, 410);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_UINT32(0, sent_id);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":1,\"day\":1,\"weekday\":4,\"minute\":720}",
        sent_frame.c_str());
}

void testCopyReplacesOnlySelectedDestinationsAfterConfirmation() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 40, 410);
    reply(ui, sent_id,
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":[[\"08:00\",\"09:00\"]]}");
    tap(ui, 430, 430);
    tap(ui, 410, 195);
    tap(ui, 600, 195);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_UINT32(1, sent_id);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_copy\",\"source_weekday\":1,"
        "\"target_weekdays\":[2,3]}", sent_frame.c_str());
}

void testTimeoutAndLateAcknowledgementInvalidateSchedule() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 40, 410);
    const char* day =
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":[]}";
    reply(ui, sent_id, day);
    tap(ui, 300, 430);
    tap(ui, 580, 420);
    tap(ui, 560, 430);
    tap(ui, 580, 420);
    const uint32_t save_id = sent_id;
    ui.tick(test_now += 5001);
    tap(ui, 160, 430);
    const uint32_t new_read_id = sent_id;
    TEST_ASSERT_NOT_EQUAL(save_id, new_read_id);
    reply(ui, save_id,
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"APPLIED\"}");
    reply(ui, new_read_id, day);
    tap(ui, 300, 430);
    TEST_ASSERT_EQUAL_UINT32(new_read_id, sent_id);
}

void testPartialSendRemainsUnconfirmedAndBlocksAnotherRequest() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    send_result = TouchUi::SendResult::unconfirmed;
    tap(ui, 40, 410);
    const uint32_t first_id = sent_id;
    tap(ui, 160, 430);
    TEST_ASSERT_EQUAL_UINT32(first_id, sent_id);
    ui.tick(test_now += 5001);
    send_result = TouchUi::SendResult::sent;
    tap(ui, 160, 430);
    TEST_ASSERT_EQUAL_UINT32(first_id + 1, sent_id);
}

}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testLandscapeRawTouchOpensSchedule);
    RUN_TEST(testOutOfRangeTouchIsIgnored);
    RUN_TEST(testHeldTouchDoesNotConfirmClock);
    RUN_TEST(testEditRequiresReadAndMatchingAcknowledgement);
    RUN_TEST(testUnconfiguredScheduleNeedsExplicitInitialization);
    RUN_TEST(testClockConfirmationComputesWeekday);
    RUN_TEST(testCopyReplacesOnlySelectedDestinationsAfterConfirmation);
    RUN_TEST(testTimeoutAndLateAcknowledgementInvalidateSchedule);
    RUN_TEST(testPartialSendRemainsUnconfirmedAndBlocksAnotherRequest);
    return UNITY_END();
}
