#include <unity.h>

#include "WiFi.h"
#include "Arduino_GigaDisplayTouch.h"
#include "../../sketches/Giga/TouchUi.h"

FakeNetwork fakeNetwork;
FakeSerial Serial;
FakeWiFi WiFi;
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

water_pump::StatusSnapshot live(
    TouchUi& ui,
    bool with_override = false,
    water_pump::RecoveryFaultStatus fault =
        water_pump::RecoveryFaultStatus::none,
    water_pump::SwitchingFaultStatus switching_fault =
        water_pump::SwitchingFaultStatus::none) {
    water_pump::GigaStatusState state;
    water_pump::acknowledgeGigaStatus(state, water_pump::RelayCommand::off, 0);
    water_pump::StatusSnapshot snapshot = {
        water_pump::RelayCommand::off, fault,
        water_pump::PumpOperationConfirmation::unconfirmed,
        water_pump::ClockDisplayStatus::trusted,
        water_pump::MaintenanceBypassStatus::none,
        {false, {0, 0, 0, 0, 0}, water_pump::RelayCommand::off}
    };
    snapshot.switching_fault = switching_fault;
    snapshot.has_current_clock = true;
    snapshot.current_clock = {2026, 12, 28, 1, 600};
    if (with_override) {
        snapshot.override_type = water_pump::ManualOverrideType::duration;
        snapshot.override_mode = water_pump::OverrideMode::force_on;
        snapshot.override_end = {2026, 12, 28, 1, 660};
    }
    ui.setStatus(state, snapshot);
    return snapshot;
}

extern "C" void setUp(void) {
    sent_frame.clear();
    sent_id = 0;
    test_now = 0;
    fake_touch_pressed = false;
    fake_display_text.clear();
    fake_display_text_color = 0;
    send_result = TouchUi::SendResult::sent;
}
extern "C" void tearDown(void) {}

namespace {

const FakeDisplayText* displayText(const char* value) {
    for (const FakeDisplayText& item : fake_display_text_items) {
        if (item.value == value) return &item;
    }
    return nullptr;
}

bool hasDisplayText(const char* value) {
    return displayText(value) != nullptr;
}

void assertTextFits() {
    for (const FakeDisplayText& item : fake_display_text_items) {
        TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(18, item.x, item.value.c_str());
        TEST_ASSERT_LESS_OR_EQUAL_INT_MESSAGE(782, item.x + item.width, item.value.c_str());
        TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(18, item.y, item.value.c_str());
        TEST_ASSERT_LESS_OR_EQUAL_INT_MESSAGE(462, item.y + item.height, item.value.c_str());
    }
}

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
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos, fake_display_text.find("Programma"));
    const size_t monday = fake_display_text.find("Lun");
    const size_t tuesday = fake_display_text.find("Mar");
    const size_t sunday = fake_display_text.find("Dom");
    TEST_ASSERT_TRUE(monday < tuesday && tuesday < sunday);
    reply(ui, sent_id,
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":[]}");
    fake_touch_pressed = false;
    ui.tick(test_now += 150);
    tap(ui, 150, 100);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":2}",
        sent_frame.c_str());
}

void testStitchHomeSeparatesRelayCommandAndPumpConfirmation() {
    TouchUi ui(sendRequest);
    ui.begin();
    TEST_ASSERT_TRUE(hasDisplayText("SCONOSCIUTO"));
    TEST_ASSERT_TRUE(hasDisplayText("Opta assente"));
    TEST_ASSERT_FALSE(hasDisplayText("Confermato Opta"));
    assertTextFits();

    live(ui);
    ui.tick(++test_now);

    TEST_ASSERT_TRUE(hasDisplayText("Acqua Calda"));
    TEST_ASSERT_TRUE(hasDisplayText("Rele Opta"));
    TEST_ASSERT_TRUE(hasDisplayText("OFF"));
    TEST_ASSERT_TRUE(hasDisplayText("Nessun cambio programmato"));
    TEST_ASSERT_TRUE(hasDisplayText("Confermato Opta"));
    TEST_ASSERT_TRUE(hasDisplayText("Pompa: non confermata"));
    const auto* clock = displayText("10:00");
    const auto* date = displayText("Lun 28/12");
    TEST_ASSERT_NOT_NULL(clock);
    TEST_ASSERT_NOT_NULL(date);
    TEST_ASSERT_GREATER_THAN(514, clock->x);
    TEST_ASSERT_GREATER_THAN(16, clock->height);
    TEST_ASSERT_GREATER_THAN(clock->x + clock->width, date->x);
    TEST_ASSERT_LESS_THAN(752, date->x + date->width);
    const auto* pump = displayText("Pompa: non confermata");
    const auto* relay = displayText("OFF");
    const auto* schedule = displayText("Programmazione");
    TEST_ASSERT_NOT_NULL(schedule);
    TEST_ASSERT_GREATER_THAN(relay->y, pump->y);
    TEST_ASSERT_LESS_THAN(relay->y, schedule->y);
    assertTextFits();
}

void testHomeShowsActualScheduleAndOverrideTimes() {
    using namespace water_pump;
    TouchUi ui(sendRequest);
    ui.begin();
    auto snapshot = live(ui);
    GigaStatusState state;
    acknowledgeGigaStatus(state, RelayCommand::off, test_now);
    snapshot.next_transition = {true, {2026, 12, 31, 4, 720}, RelayCommand::on};
    ui.setStatus(state, snapshot);
    ui.tick(++test_now);
    const auto* relay = displayText("OFF");
    const auto* transition = displayText("fino alle");
    const auto* time = displayText("12:00");
    const auto* date = displayText("Gio 31/12");
    TEST_ASSERT_NOT_NULL(relay);
    TEST_ASSERT_NOT_NULL(transition);
    TEST_ASSERT_NOT_NULL(time);
    TEST_ASSERT_NOT_NULL(date);
    TEST_ASSERT_INT_WITHIN(1, 400, relay->x + relay->width / 2);
    TEST_ASSERT_INT_WITHIN(1, 400, (transition->x + date->x + date->width) / 2);
    TEST_ASSERT_GREATER_THAN(relay->y + relay->height, time->y);
    TEST_ASSERT_GREATER_THAN(transition->x + transition->width, time->x);
    TEST_ASSERT_GREATER_THAN(time->x + time->width, date->x);
    TEST_ASSERT_EQUAL_HEX16(0x020d, time->color);
    TEST_ASSERT_EQUAL_HEX16(0x18e3, date->color);
    TEST_ASSERT_GREATER_THAN(date->height, time->height);
    TEST_ASSERT_GREATER_THAN(27, relay->height);
    TEST_ASSERT_GREATER_THAN(23, time->height);
    TEST_ASSERT_EQUAL_INT(9 * FreeSans12pt7b.average_width, transition->width);

    acknowledgeGigaStatus(state, RelayCommand::on, test_now);
    snapshot.relay_command = RelayCommand::on;
    snapshot.next_transition = {true, {2026, 12, 28, 1, 1350}, RelayCommand::off};
    ui.setStatus(state, snapshot);
    ui.tick(++test_now);
    TEST_ASSERT_TRUE(hasDisplayText("ON"));
    TEST_ASSERT_TRUE(hasDisplayText("fino alle"));
    TEST_ASSERT_TRUE(hasDisplayText("22:30"));
    TEST_ASSERT_TRUE(hasDisplayText("Oggi"));

    snapshot.override_type = ManualOverrideType::duration;
    snapshot.override_mode = OverrideMode::force_on;
    snapshot.override_end = {2026, 12, 29, 2, 360};
    snapshot.pump_operation = PumpOperationConfirmation::confirmed_by_independent_evidence;
    ui.setStatus(state, snapshot);
    ui.tick(++test_now);
    TEST_ASSERT_TRUE(hasDisplayText("Manuale attivo"));
    TEST_ASSERT_TRUE(hasDisplayText("Manuale fino alle"));
    TEST_ASSERT_TRUE(hasDisplayText("06:00"));
    TEST_ASSERT_TRUE(hasDisplayText("Mar 29/12"));
    TEST_ASSERT_TRUE(hasDisplayText("Da programma: OFF Lun 28/12 22:30"));
    TEST_ASSERT_TRUE(hasDisplayText("Pompa: confermata"));
    assertTextFits();

    state.status = CommunicationStatus::stale;
    ui.setStatus(state, snapshot);
    ui.tick(++test_now);
    const auto* stale_time = displayText("06:00?");
    const auto* programmed = displayText("Da programma: OFF Lun 28/12 22:30?");
    const auto* footer = displayText("Stato attuale ignoto - Rileggi prima di modificare");
    TEST_ASSERT_NOT_NULL(stale_time);
    TEST_ASSERT_NOT_NULL(programmed);
    TEST_ASSERT_NOT_NULL(footer);
    TEST_ASSERT_GREATER_THAN(stale_time->y + stale_time->height, programmed->y);
    TEST_ASSERT_GREATER_THAN(programmed->y + programmed->height, footer->y);
    assertTextFits();
}

void testUntrustedClockIsNotDisplayedAsCurrent() {
    TouchUi ui(sendRequest);
    ui.begin();
    water_pump::GigaStatusState state;
    water_pump::acknowledgeGigaStatus(state, water_pump::RelayCommand::off, 0);
    water_pump::StatusSnapshot snapshot = {
        water_pump::RelayCommand::off,
        water_pump::RecoveryFaultStatus::invalid_clock,
        water_pump::PumpOperationConfirmation::unconfirmed,
        water_pump::ClockDisplayStatus::trusted,
        water_pump::MaintenanceBypassStatus::none,
        {false, {0, 0, 0, 0, 0}, water_pump::RelayCommand::off},
        true, {2026, 12, 28, 1, 600}
    };
    ui.setStatus(state, snapshot);
    fake_display_text.clear();
    ui.tick(++test_now);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, fake_display_text.find("--:--"));
    TEST_ASSERT_TRUE(hasDisplayText("Orologio non affidabile - cambio non disponibile"));
    TEST_ASSERT_TRUE(hasDisplayText("Tocca l'orologio per impostarlo"));
    TEST_ASSERT_NOT_EQUAL(std::string::npos, fake_display_text.find("Orologio non valido"));
    TEST_ASSERT_EQUAL(std::string::npos, fake_display_text.find("10:00"));
    assertTextFits();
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

void testOverrideRequiresAvailableSchedule() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui, false,
        water_pump::RecoveryFaultStatus::persisted_state_unavailable);

    tap(ui, 500, 410);

    TEST_ASSERT_EQUAL_UINT32(0, sent_id);
    TEST_ASSERT_NOT_NULL(std::strstr(
        fake_display_text.c_str(),
        "Servono stato Opta aggiornato, orologio e programmazione validi."));
}

void testHeldTouchDoesNotConfirmClock() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    fake_touch_point = {449, 650};
    fake_touch_pressed = true;
    ui.tick(test_now += 10);
    fake_touch_pressed = false;
    ui.tick(test_now += 150);
    tap(ui, 580, 420);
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
    tap(ui, 35, 150);
    TEST_ASSERT_EQUAL_UINT32(read_id, sent_id);
    reply(ui, read_id, day);
    tap(ui, 35, 150);
    tap(ui, 680, 250);
    tap(ui, 580, 420);
    tap(ui, 580, 420);
    tap(ui, 600, 420);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"08:05\",\"09:00\"]]}", sent_frame.c_str());
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fake_display_text.find("Applicazione in corso..."));
    const uint32_t save_id = sent_id;
    const char* rejected =
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"REJECTED\","
        "\"reason\":\"invalid_schedule\"}";
    reply(ui, save_id + 1, rejected);
    TEST_ASSERT_EQUAL_UINT32(save_id, sent_id);
    reply(ui, save_id, rejected);
    ui.tick(++test_now);
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,         fake_display_text.find("Rifiutato: programmazione non valida."));
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":1}", sent_frame.c_str());
}

void testPeriodEditorSeparatesStartAndEndControls() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 40, 410);
    reply(ui, sent_id,
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":[[\"08:00\",\"09:00\"]]}");
    tap(ui, 35, 150);
    tap(ui, 680, 250);
    tap(ui, 580, 420);
    tap(ui, 80, 250);

    TEST_ASSERT_TRUE(hasDisplayText("1. Inizio (Lun)"));
    TEST_ASSERT_TRUE(hasDisplayText("2. Fine (Mar)"));
    TEST_ASSERT_TRUE(hasDisplayText("08:05"));
    TEST_ASSERT_TRUE(hasDisplayText("08:00"));
    TEST_ASSERT_TRUE(hasDisplayText("Notturna: Lun > Mar"));
    assertTextFits();
    tap(ui, 580, 420);
    tap(ui, 600, 420);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"08:05\",\"08:00\"]]}", sent_frame.c_str());
}

void testPeriodTabsPreserveEditsAndAllowMidnightEnd() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 40, 410);
    reply(ui, sent_id,
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":[[\"23:00\",\"23:55\"]]}");
    tap(ui, 35, 150);
    tap(ui, 600, 100);
    tap(ui, 680, 250);
    tap(ui, 100, 100);
    tap(ui, 600, 100);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, fake_display_text.find("24:00"));
    tap(ui, 580, 420);
    tap(ui, 600, 420);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"23:00\",\"24:00\"]]}", sent_frame.c_str());
}

void testRemoveDeletesTheSelectedPeriod() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 40, 410);
    reply(ui, sent_id,
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":"
        "[[\"08:00\",\"09:00\"],[\"10:00\",\"11:00\"]]}");
    tap(ui, 35, 210);
    tap(ui, 600, 230);
    tap(ui, 600, 420);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,"
        "\"periods\":[[\"08:00\",\"09:00\"]]}", sent_frame.c_str());
}

void testScheduleShowsFourPeriodsAndReadFeedbackAboveTheFooter() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 40, 410);
    TEST_ASSERT_TRUE(hasDisplayText("In attesa di risposta dall'Opta..."));
    TEST_ASSERT_TRUE(hasDisplayText("Lettura della giornata in corso."));
    TEST_ASSERT_FALSE(hasDisplayText("Salva Lun"));
    reply(ui, sent_id,
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":[[\"06:30\",\"09:00\"],"
        "[\"12:00\",\"13:00\"],[\"17:00\",\"18:00\"],[\"22:30\",\"06:00\"]]}");
    ui.tick(++test_now);
    const auto* period = displayText("22:30 > 06:00");
    const auto* feedback = displayText("Programmazione letta dall'Opta.");
    const auto* save = displayText("Salva Lun");
    TEST_ASSERT_NOT_NULL(period);
    TEST_ASSERT_NOT_NULL(feedback);
    TEST_ASSERT_NOT_NULL(save);
    TEST_ASSERT_TRUE(hasDisplayText("Lun > Mar"));
    TEST_ASSERT_TRUE(hasDisplayText("4 / 4 fasce"));
    TEST_ASSERT_GREATER_THAN(period->y + period->height, feedback->y);
    TEST_ASSERT_GREATER_THAN(feedback->y + feedback->height, save->y);
    assertTextFits();
    tap(ui, 260, 330);
    tap(ui, 260, 330);
    TEST_ASSERT_TRUE(hasDisplayText("Fascia 4 - Lunedi"));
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
    ui.tick(++test_now);
    TEST_ASSERT_TRUE(hasDisplayText("Programmazione non leggibile"));
    TEST_ASSERT_TRUE(hasDisplayText("La scrittura richiede conferma."));
    assertTextFits();
    tap(ui, 600, 420);
    TEST_ASSERT_EQUAL_UINT32(1, sent_id);
    tap(ui, 40, 420);
    reply(ui, sent_id, unavailable);
    tap(ui, 160, 330);
    TEST_ASSERT_EQUAL_UINT32(3, sent_id);
    reply(ui, sent_id, unavailable);
    tap(ui, 600, 320);
    tap(ui, 600, 420);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":1,\"periods\":[]}",
        sent_frame.c_str());
}

void testClockConfirmationComputesWeekday() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 650, 30);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_UINT32(0, sent_id);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_UINT32(0, sent_id);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":1,\"day\":1,\"weekday\":4,\"minute\":720}",
        sent_frame.c_str());
}

void testClockEditorChangesSelectedDateWithoutOverlappingSummary() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 650, 30);
    tap(ui, 180, 310);
    const auto* label = displayText("1. Data");
    const auto* date = displayText("02/01/2026");
    TEST_ASSERT_NOT_NULL(label);
    TEST_ASSERT_NOT_NULL(date);
    TEST_ASSERT_GREATER_THAN(label->x + label->width, date->x);
    assertTextFits();
    tap(ui, 580, 420);
    tap(ui, 580, 420);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":1,\"day\":2,\"weekday\":5,\"minute\":720}",
        sent_frame.c_str());
}

void testClockTabsPreserveDateAndTimeUntilConfirmation() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 650, 30);
    tap(ui, 180, 310);
    tap(ui, 600, 100);
    tap(ui, 650, 310);
    tap(ui, 100, 100);
    tap(ui, 580, 420);
    TEST_ASSERT_NOT_EQUAL(std::string::npos, fake_display_text.find("12:01"));
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_UINT32(0, sent_id);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":2026,"
        "\"month\":1,\"day\":2,\"weekday\":5,\"minute\":721}",
        sent_frame.c_str());
}

void testClockRejectsInvalidDateBeforeReview() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 650, 30);
    for (int i = 0; i < 30; ++i) tap(ui, 180, 310);
    tap(ui, 440, 310);
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_UINT32(0, sent_id);
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos, fake_display_text.find("Inserisci una data valida"));
}

void testCopyReplacesOnlySelectedDestinationsAfterConfirmation() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 40, 410);
    reply(ui, sent_id,
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":[[\"08:00\",\"09:00\"]]}");
    tap(ui, 40, 420);
    tap(ui, 66, 195); // The source day is not a destination.
    TEST_ASSERT_TRUE(hasDisplayText("Sostituisci 0 giorni"));
    tap(ui, 580, 420);
    TEST_ASSERT_EQUAL_UINT32(1, sent_id);
    tap(ui, 140, 195);
    TEST_ASSERT_TRUE(hasDisplayText("Sostituisci 1 giorno"));
    tap(ui, 250, 195);
    TEST_ASSERT_TRUE(hasDisplayText("Sostituisci 2 giorni"));
    assertTextFits();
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
    tap(ui, 600, 160);
    tap(ui, 580, 420);
    tap(ui, 580, 420);
    tap(ui, 600, 420);
    tap(ui, 580, 420);
    const uint32_t save_id = sent_id;
    ui.tick(test_now += 5001);
    tap(ui, 720, 30);
    const uint32_t new_read_id = sent_id;
    TEST_ASSERT_NOT_EQUAL(save_id, new_read_id);
    reply(ui, save_id,
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"APPLIED\"}");
    reply(ui, new_read_id, day);
    tap(ui, 600, 160);
    TEST_ASSERT_EQUAL_UINT32(new_read_id, sent_id);
}

void testPartialSendRemainsUnconfirmedAndBlocksAnotherRequest() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    send_result = TouchUi::SendResult::unconfirmed;
    tap(ui, 40, 410);
    const uint32_t first_id = sent_id;
    tap(ui, 720, 30);
    TEST_ASSERT_EQUAL_UINT32(first_id, sent_id);
    ui.tick(test_now += 5001);
    send_result = TouchUi::SendResult::sent;
    tap(ui, 720, 30);
    TEST_ASSERT_EQUAL_UINT32(first_id + 1, sent_id);
}

void testDurationOverrideShowsPreviewAndRequiresConfirmation() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 500, 410);
    tap(ui, 550, 100);
    tap(ui, 60, 242);
    tap(ui, 650, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"preview_override\",\"mode\":\"OFF\","
        "\"kind\":\"DURATION\",\"minutes\":30,"
        "\"expected_year\":2026,\"expected_month\":12,"
        "\"expected_day\":28,\"expected_minute\":600}",
        sent_frame.c_str());
    const uint32_t first_preview_id = sent_id;
    reply(ui, first_preview_id,
        "{\"v\":2,\"type\":\"override_preview\",\"result\":\"READY\","
        "\"end_year\":2026,\"end_month\":12,\"end_day\":28,"
        "\"end_weekday\":1,\"end_minute\":630}");
    ui.tick(++test_now);
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos, fake_display_text.find("Fino al 28/12/2026"));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos, fake_display_text.find("alle 10:30"));

    tap(ui, 100, 420);
    TEST_ASSERT_EQUAL_UINT32(first_preview_id, sent_id);
    tap(ui, 650, 420);
    const uint32_t second_preview_id = sent_id;
    reply(ui, second_preview_id,
        "{\"v\":2,\"type\":\"override_preview\",\"result\":\"READY\","
        "\"end_year\":2026,\"end_month\":12,\"end_day\":28,"
        "\"end_weekday\":1,\"end_minute\":630}");
    tap(ui, 650, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"manual_override\",\"mode\":\"OFF\","
        "\"kind\":\"DURATION\",\"minutes\":30,"
        "\"expected_year\":2026,\"expected_month\":12,"
        "\"expected_day\":28,\"expected_minute\":600,"
        "\"expected_end_year\":2026,\"expected_end_month\":12,"
        "\"expected_end_day\":28,\"expected_end_minute\":630}",
        sent_frame.c_str());
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fake_display_text.find("Applicazione in corso..."));
    const uint16_t applying_color = fake_display_text_color;
    reply(ui, sent_id,
        "{\"v\":2,\"type\":\"override_ack\",\"result\":\"APPLIED\"}");
    ui.tick(++test_now);
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos, fake_display_text.find("Comando manuale applicato."));
    const uint16_t applied_color = fake_display_text_color;
    TEST_ASSERT_NOT_EQUAL(applying_color, applied_color);

    live(ui, true);
    tap(ui, 500, 410);
    tap(ui, 650, 420);
    const uint32_t replacement_preview_id = sent_id;
    reply(ui, replacement_preview_id,
        "{\"v\":2,\"type\":\"override_preview\",\"result\":\"READY\","
        "\"end_year\":2026,\"end_month\":12,\"end_day\":28,"
        "\"end_weekday\":1,\"end_minute\":660}");
    tap(ui, 650, 420);
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fake_display_text.find("Applicazione in corso..."));
    reply(ui, sent_id,
        "{\"v\":2,\"type\":\"override_ack\",\"result\":\"REJECTED\","
        "\"reason\":\"preview_mismatch\"}");
    ui.tick(++test_now);
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fake_display_text.find("Rifiutato: anteprima non piu valida."));
    TEST_ASSERT_NOT_EQUAL(applied_color, fake_display_text_color);
}

void testDurationPresetsAndFiveMinuteControls() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 500, 410);
    TEST_ASSERT_TRUE(hasDisplayText("01:00"));
    TEST_ASSERT_TRUE(hasDisplayText("30 min"));
    TEST_ASSERT_TRUE(hasDisplayText("1 ora"));
    TEST_ASSERT_TRUE(hasDisplayText("2 ore"));
    TEST_ASSERT_TRUE(hasDisplayText("4 ore"));
    tap(ui, 60, 242);
    TEST_ASSERT_TRUE(hasDisplayText("00:30"));
    tap(ui, 250, 242);
    TEST_ASSERT_TRUE(hasDisplayText("01:00"));
    tap(ui, 450, 242);
    TEST_ASSERT_TRUE(hasDisplayText("02:00"));
    tap(ui, 650, 242);
    TEST_ASSERT_TRUE(hasDisplayText("04:00"));
    tap(ui, 60, 242);
    for (int i = 0; i < 7; ++i) tap(ui, 240, 310);
    TEST_ASSERT_TRUE(hasDisplayText("00:05"));
    tap(ui, 560, 310);
    TEST_ASSERT_TRUE(hasDisplayText("00:10"));
    tap(ui, 650, 242);
    for (int i = 0; i < 241; ++i) tap(ui, 560, 310);
    TEST_ASSERT_TRUE(hasDisplayText("24:00"));
    TEST_ASSERT_EQUAL_UINT32(0, sent_id);
    tap(ui, 650, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"preview_override\",\"mode\":\"ON\","
        "\"kind\":\"DURATION\",\"minutes\":1440,"
        "\"expected_year\":2026,\"expected_month\":12,"
        "\"expected_day\":28,\"expected_minute\":600}",
        sent_frame.c_str());
}

void testEndTimeOverridePreviewsNextOccurrenceAndCanBeCancelled() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);
    tap(ui, 500, 410);
    tap(ui, 550, 184);
    tap(ui, 60, 242);
    tap(ui, 60, 242);
    tap(ui, 650, 420);
    const uint32_t preview_id = sent_id;
    reply(ui, preview_id,
        "{\"v\":2,\"type\":\"override_preview\",\"result\":\"READY\","
        "\"end_year\":2026,\"end_month\":12,\"end_day\":29,"
        "\"end_weekday\":2,\"end_minute\":540}");
    ui.tick(++test_now);
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos, fake_display_text.find("Fino al 29/12/2026"));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos, fake_display_text.find("alle 09:00"));
    tap(ui, 650, 420);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"manual_override\",\"mode\":\"ON\","
        "\"kind\":\"END_TIME\",\"end_minute\":540,"
        "\"expected_year\":2026,\"expected_month\":12,"
        "\"expected_day\":28,\"expected_minute\":600,"
        "\"expected_end_year\":2026,\"expected_end_month\":12,"
        "\"expected_end_day\":29,\"expected_end_minute\":540}",
        sent_frame.c_str());
    reply(ui, sent_id,
        "{\"v\":2,\"type\":\"override_ack\",\"result\":\"APPLIED\"}");

    water_pump::GigaStatusState active_status;
    water_pump::acknowledgeGigaStatus(
        active_status, water_pump::RelayCommand::on, test_now);
    ui.setStatus(
        active_status,
        {water_pump::RelayCommand::on, water_pump::RecoveryFaultStatus::none,
         water_pump::PumpOperationConfirmation::unconfirmed,
         water_pump::ClockDisplayStatus::trusted,
         water_pump::MaintenanceBypassStatus::none,
         {false, {0, 0, 0, 0, 0}, water_pump::RelayCommand::off},
         true, {2026, 12, 28, 1, 600},
         water_pump::ManualOverrideType::end_time,
         water_pump::OverrideMode::force_on,
         {2026, 12, 29, 2, 540}});
    tap(ui, 500, 410);
    tap(ui, 650, 30);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"cancel_override\"}", sent_frame.c_str());
    reply(ui, sent_id,
        "{\"v\":2,\"type\":\"override_ack\",\"result\":\"APPLIED\"}");
}

void testStaleStatusTakesPriorityOverNormalSchedule() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);

    water_pump::GigaStatusState state;
    water_pump::acknowledgeGigaStatus(
        state, water_pump::RelayCommand::off, test_now);
    state.status = water_pump::CommunicationStatus::stale;
    water_pump::StatusSnapshot snapshot = {
        water_pump::RelayCommand::off,
        water_pump::RecoveryFaultStatus::none,
        water_pump::PumpOperationConfirmation::confirmed_by_independent_evidence,
        water_pump::ClockDisplayStatus::trusted,
        water_pump::MaintenanceBypassStatus::none,
        {true, {2026, 12, 29, 2, 660}, water_pump::RelayCommand::on},
        true, {2026, 12, 28, 1, 600},
        water_pump::ManualOverrideType::none,
        water_pump::OverrideMode::none,
        {0, 0, 0, 0, 0}
    };
    ui.setStatus(state, snapshot);
    fake_display_text.clear();
    ui.tick(++test_now);
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fake_display_text.find("Stato attuale ignoto"));
    TEST_ASSERT_TRUE(hasDisplayText("OFF?"));
    TEST_ASSERT_TRUE(hasDisplayText("10:00?"));
    TEST_ASSERT_TRUE(hasDisplayText("fino alle"));
    TEST_ASSERT_TRUE(hasDisplayText("11:00?"));
    TEST_ASSERT_TRUE(hasDisplayText("Mar 29/12"));
    TEST_ASSERT_EQUAL_HEX16(displayText("fino alle")->color, displayText("11:00?")->color);
    TEST_ASSERT_FALSE(hasDisplayText("Confermato Opta"));
    TEST_ASSERT_FALSE(hasDisplayText("Pompa: confermata"));
    TEST_ASSERT_TRUE(hasDisplayText("Dati vecchi: Opta non risponde. La gestione locale continua."));
    assertTextFits();
}

void testSwitchingFaultIsVisibleOnHomeScreen() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui, false, water_pump::RecoveryFaultStatus::none,
         water_pump::SwitchingFaultStatus::active);
    ui.tick(++test_now);

    TEST_ASSERT_TRUE(hasDisplayText("Guasto di commutazione: ultimo comando mantenuto."));
    TEST_ASSERT_TRUE(hasDisplayText("Pompa: non confermata"));

    live(ui, false, water_pump::RecoveryFaultStatus::persisted_state_unavailable,
         water_pump::SwitchingFaultStatus::active);
    ui.tick(++test_now);
    TEST_ASSERT_TRUE(hasDisplayText("Programmazione non disponibile: verifica le fasce."));
    TEST_ASSERT_TRUE(hasDisplayText("Guasto di commutazione"));
}

void testMaintenanceBypassWarnsAndRequiresAckAfterRemoval() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui);

    water_pump::GigaStatusState state;
    water_pump::acknowledgeGigaStatus(
        state, water_pump::RelayCommand::off, test_now);
    water_pump::StatusSnapshot snapshot = {
        water_pump::RelayCommand::off,
        water_pump::RecoveryFaultStatus::invalid_clock,
        water_pump::PumpOperationConfirmation::unconfirmed,
        water_pump::ClockDisplayStatus::trusted,
        water_pump::MaintenanceBypassStatus::active,
        {false, {0, 0, 0, 0, 0}, water_pump::RelayCommand::off},
        true, {2026, 12, 28, 1, 600},
        water_pump::ManualOverrideType::duration,
        water_pump::OverrideMode::force_on,
        {2026, 12, 28, 1, 660}
    };
    ui.setStatus(state, snapshot);
    ui.tick(++test_now);
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fake_display_text.find("Esclusione manutenzione attiva"));
    TEST_ASSERT_NOT_EQUAL(
        std::string::npos,
        fake_display_text.find("Bypass fisico attivo"));
    TEST_ASSERT_FALSE(hasDisplayText("Conferma rimozione"));

    snapshot.bypass_status =
        water_pump::MaintenanceBypassStatus::removal_pending_ack;
    auto stale = state;
    stale.status = water_pump::CommunicationStatus::stale;
    ui.setStatus(stale, snapshot);
    tap(ui, 400, 320);
    TEST_ASSERT_TRUE(hasDisplayText("Bypass (dato vecchio)"));
    TEST_ASSERT_FALSE(hasDisplayText("Conferma rimozione"));
    TEST_ASSERT_EQUAL_UINT32(0, sent_id);

    ui.setStatus(state, snapshot);
    tap(ui, 400, 320);
    TEST_ASSERT_EQUAL_STRING(
        "{\"v\":2,\"type\":\"acknowledge_bypass\"}",
        sent_frame.c_str());
}

void testDismissedReplacementDoesNotSendOrChangeOverride() {
    TouchUi ui(sendRequest);
    ui.begin();
    live(ui, true);
    tap(ui, 500, 410);
    tap(ui, 650, 420);
    reply(ui, sent_id,
        "{\"v\":2,\"type\":\"override_preview\",\"result\":\"READY\","
        "\"end_year\":2026,\"end_month\":12,\"end_day\":28,"
        "\"end_weekday\":1,\"end_minute\":660}");
    tap(ui, 100, 420);
    TEST_ASSERT_EQUAL_UINT32(1, sent_id);
}

}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testLandscapeRawTouchOpensSchedule);
    RUN_TEST(testStitchHomeSeparatesRelayCommandAndPumpConfirmation);
    RUN_TEST(testHomeShowsActualScheduleAndOverrideTimes);
    RUN_TEST(testUntrustedClockIsNotDisplayedAsCurrent);
    RUN_TEST(testOutOfRangeTouchIsIgnored);
    RUN_TEST(testOverrideRequiresAvailableSchedule);
    RUN_TEST(testHeldTouchDoesNotConfirmClock);
    RUN_TEST(testEditRequiresReadAndMatchingAcknowledgement);
    RUN_TEST(testPeriodEditorSeparatesStartAndEndControls);
    RUN_TEST(testPeriodTabsPreserveEditsAndAllowMidnightEnd);
    RUN_TEST(testRemoveDeletesTheSelectedPeriod);
    RUN_TEST(testScheduleShowsFourPeriodsAndReadFeedbackAboveTheFooter);
    RUN_TEST(testUnconfiguredScheduleNeedsExplicitInitialization);
    RUN_TEST(testClockConfirmationComputesWeekday);
    RUN_TEST(testClockEditorChangesSelectedDateWithoutOverlappingSummary);
    RUN_TEST(testClockTabsPreserveDateAndTimeUntilConfirmation);
    RUN_TEST(testClockRejectsInvalidDateBeforeReview);
    RUN_TEST(testCopyReplacesOnlySelectedDestinationsAfterConfirmation);
    RUN_TEST(testTimeoutAndLateAcknowledgementInvalidateSchedule);
    RUN_TEST(testPartialSendRemainsUnconfirmedAndBlocksAnotherRequest);
    RUN_TEST(testDurationOverrideShowsPreviewAndRequiresConfirmation);
    RUN_TEST(testDurationPresetsAndFiveMinuteControls);
    RUN_TEST(testEndTimeOverridePreviewsNextOccurrenceAndCanBeCancelled);
    RUN_TEST(testStaleStatusTakesPriorityOverNormalSchedule);
    RUN_TEST(testSwitchingFaultIsVisibleOnHomeScreen);
    RUN_TEST(testMaintenanceBypassWarnsAndRequiresAckAfterRemoval);
    RUN_TEST(testDismissedReplacementDoesNotSendOrChangeOverride);
    return UNITY_END();
}
