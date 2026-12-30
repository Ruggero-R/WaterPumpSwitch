#include <unity.h>

#include "boards/GigaAdapter.h"
#include "boards/OptaAdapter.h"

using namespace water_pump;

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

namespace {

ScheduleRequest onePeriod(
    uint8_t weekday,
    uint16_t start_minute,
    uint16_t end_minute) {
    ScheduleRequest request = {};
    request.weekday = weekday;
    request.period_count = 1;
    request.periods[0] = {start_minute, end_minute};
    return request;
}

ScheduleState oneDaySchedule(
    uint8_t weekday,
    uint16_t start_minute,
    uint16_t end_minute) {
    ScheduleState schedule;
    submitScheduleRequest(
        schedule, onePeriod(weekday, start_minute, end_minute));
    return schedule;
}

void testScheduleIsActiveAtStartAndInactiveAtEnd() {
    ScheduleState schedule;
    const ScheduleRequest request = onePeriod(2, 540, 600);
    TEST_ASSERT_EQUAL_INT(
        ScheduleRequestStatus::accepted,
        submitScheduleRequest(schedule, request));

    DecisionContext context = {
        true,
        schedule,
        {ClockStatus::valid, 2, 540},
        OverrideMode::none
    };
    const Decision decision = evaluate(context);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, decision.command);
    TEST_ASSERT_EQUAL_INT(
        PumpOperationConfirmation::unconfirmed,
        decision.pump_operation);

    context.clock.minute_of_day = 600;
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, evaluate(context).command);
}

void testRejectedRequestPreservesAcceptedSchedule() {
    ScheduleState schedule;
    const ScheduleRequest accepted = onePeriod(1, 480, 540);
    TEST_ASSERT_EQUAL_INT(
        ScheduleRequestStatus::accepted,
        submitScheduleRequest(schedule, accepted));

    const ScheduleRequest rejected = onePeriod(1, 700, 700);
    TEST_ASSERT_EQUAL_INT(
        ScheduleRequestStatus::rejected_invalid_interval,
        submitScheduleRequest(schedule, rejected));
    TEST_ASSERT_EQUAL_UINT8(1, schedule.weekdays[1].period_count);
    TEST_ASSERT_EQUAL_UINT16(
        480, schedule.weekdays[1].periods[0].start_minute);
    TEST_ASSERT_EQUAL_UINT16(
        540, schedule.weekdays[1].periods[0].end_minute);
}

void testMultiplePeriodsDeduplicateAndOverlapAsOneUnion() {
    ScheduleState schedule;
    ScheduleRequest request = {};
    request.weekday = 1;
    request.period_count = 4;
    request.periods[0] = {600, 660};
    request.periods[1] = {540, 630};
    request.periods[2] = {600, 660};
    request.periods[3] = {900, 960};
    TEST_ASSERT_EQUAL_INT(
        ScheduleRequestStatus::accepted,
        submitScheduleRequest(schedule, request));
    TEST_ASSERT_EQUAL_UINT8(3, schedule.weekdays[1].period_count);

    DecisionContext context = {
        true, schedule, {ClockStatus::valid, 1, 650}, OverrideMode::none
    };
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, evaluate(context).command);
    TEST_ASSERT_EQUAL_INT(
        RelayCommand::off,
        evaluate({true, schedule, {ClockStatus::valid, 1, 660},
                  OverrideMode::none}).command);

    NextScheduleTransition next =
        findNextScheduleTransition(schedule, {2026, 12, 28, 1, 650});
    TEST_ASSERT_TRUE(next.has_transition);
    TEST_ASSERT_EQUAL_UINT16(660, next.clock.minute_of_day);
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, next.relay_command);
}

void testOvernightPeriodIncludesNextDayAndWrapsSundayToMonday() {
    ScheduleState schedule;
    TEST_ASSERT_EQUAL_INT(
        ScheduleRequestStatus::accepted,
        submitScheduleRequest(schedule, onePeriod(6, 1380, 60)));

    TEST_ASSERT_EQUAL_INT(
        RelayCommand::on,
        evaluate({true, schedule, {ClockStatus::valid, 6, 1439},
                  OverrideMode::none}).command);
    TEST_ASSERT_EQUAL_INT(
        RelayCommand::on,
        evaluate({true, schedule, {ClockStatus::valid, 0, 30},
                  OverrideMode::none}).command);
    TEST_ASSERT_EQUAL_INT(
        RelayCommand::off,
        evaluate({true, schedule, {ClockStatus::valid, 0, 60},
                  OverrideMode::none}).command);

    const NextScheduleTransition next =
        findNextScheduleTransition(schedule, {2026, 12, 28, 0, 30});
    TEST_ASSERT_TRUE(next.has_transition);
    TEST_ASSERT_EQUAL_UINT8(0, next.clock.weekday);
    TEST_ASSERT_EQUAL_UINT16(60, next.clock.minute_of_day);
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, next.relay_command);
}

void testWeekdayEditAndCopyReplaceCompleteSetsOnly() {
    ScheduleState schedule;
    ScheduleRequest monday = {};
    monday.weekday = 1;
    monday.period_count = 2;
    monday.periods[0] = {480, 540};
    monday.periods[1] = {600, 660};
    submitScheduleRequest(schedule, monday);
    submitScheduleRequest(schedule, onePeriod(2, 700, 800));
    submitScheduleRequest(schedule, onePeriod(3, 900, 1000));

    ScheduleRequest clear_tuesday = {};
    clear_tuesday.weekday = 2;
    TEST_ASSERT_EQUAL_INT(
        ScheduleRequestStatus::accepted,
        submitScheduleRequest(schedule, clear_tuesday));
    TEST_ASSERT_EQUAL_UINT8(0, schedule.weekdays[2].period_count);
    TEST_ASSERT_EQUAL_UINT8(2, schedule.weekdays[1].period_count);
    TEST_ASSERT_EQUAL_UINT8(1, schedule.weekdays[3].period_count);

    const uint8_t targets[] = {2, 3};
    TEST_ASSERT_EQUAL_INT(
        ScheduleRequestStatus::accepted,
        copyScheduleWeekdays(schedule, 1, targets, 2));
    TEST_ASSERT_EQUAL_INT(
        ScheduleRequestStatus::rejected_invalid_targets,
        copyScheduleWeekdays(schedule, 1, targets, 8));
    TEST_ASSERT_EQUAL_UINT8(2, schedule.weekdays[2].period_count);
    TEST_ASSERT_EQUAL_UINT16(
        600, schedule.weekdays[3].periods[1].start_minute);
    TEST_ASSERT_EQUAL_UINT8(0, schedule.weekdays[4].period_count);
}

void testInvalidPeriodAndCapacityLeaveWeekdayUnchanged() {
    ScheduleState schedule;
    submitScheduleRequest(schedule, onePeriod(1, 480, 540));
    TEST_ASSERT_EQUAL_INT(
        ScheduleRequestStatus::rejected_invalid_interval,
        submitScheduleRequest(schedule, onePeriod(1, 600, 600)));

    ScheduleRequest too_many = {};
    too_many.weekday = 1;
    too_many.period_count = max_periods_per_weekday + 1;
    TEST_ASSERT_EQUAL_INT(
        ScheduleRequestStatus::rejected_too_many_periods,
        submitScheduleRequest(schedule, too_many));

    TEST_ASSERT_EQUAL_UINT8(1, schedule.weekdays[1].period_count);
    TEST_ASSERT_EQUAL_UINT16(
        480, schedule.weekdays[1].periods[0].start_minute);
}

void testOverrideTakesPrecedenceOverSchedule() {
    ScheduleState schedule;
    const ScheduleRequest request = onePeriod(2, 540, 600);
    submitScheduleRequest(schedule, request);

    DecisionContext context = {
        true,
        schedule,
        {ClockStatus::valid, 2, 550},
        OverrideMode::force_off
    };
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, evaluate(context).command);

    context.override_mode = OverrideMode::force_on;
    context.clock.minute_of_day = 700;
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, evaluate(context).command);
}

void testMaintenanceBypassAndRemovalAcknowledgementProtectRelayCommand() {
    ScheduleState schedule;
    const ScheduleRequest request = onePeriod(2, 540, 600);
    submitScheduleRequest(schedule, request);

    DecisionContext context = {
        true,
        schedule,
        {ClockStatus::valid, 2, 550},
        OverrideMode::force_on,
        MaintenanceBypassStatus::active,
        RelayCommand::off
    };
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, evaluate(context).command);

    context.bypass_status = MaintenanceBypassStatus::removal_pending_ack;
    context.override_mode = OverrideMode::force_off;
    context.last_relay_command = RelayCommand::on;
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, evaluate(context).command);

    context.bypass_status = MaintenanceBypassStatus::none;
    context.clock.minute_of_day = 700;
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, evaluate(context).command);
}

void testSwitchingFaultPreservesLastRelayCommand() {
    DecisionContext context = {
        true,
        oneDaySchedule(2, 540, 600),
        {ClockStatus::valid, 2, 550},
        OverrideMode::none,
        MaintenanceBypassStatus::none,
        RelayCommand::off,
        SwitchingFaultStatus::active
    };

    Decision decision = evaluate(context);
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, decision.command);
    TEST_ASSERT_EQUAL_INT(
        SwitchingFaultStatus::active, decision.switching_fault);
    TEST_ASSERT_EQUAL_INT(
        PumpOperationConfirmation::unconfirmed, decision.pump_operation);

    context.persisted_state_available = false;
    decision = evaluate(context);
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, decision.command);
    TEST_ASSERT_EQUAL_INT(
        SwitchingFaultStatus::active, decision.switching_fault);

    context.clock.minute_of_day = 700;
    context.persisted_state_available = true;
    context.last_relay_command = RelayCommand::on;
    decision = evaluate(context);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, decision.command);
    TEST_ASSERT_EQUAL_INT(
        SwitchingFaultStatus::active, decision.switching_fault);
    TEST_ASSERT_EQUAL_INT(
        PumpOperationConfirmation::unconfirmed, decision.pump_operation);
}

void testUnavailableClockAndStateFailOffWithVisibleStatus() {
    DecisionContext context = {
        true,
        ScheduleState(),
        {ClockStatus::unavailable, 2, 550},
        OverrideMode::force_on
    };
    Decision decision = evaluate(context);
    TEST_ASSERT_EQUAL_INT(DecisionStatus::clock_unavailable, decision.status);
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, decision.command);

    context.persisted_state_available = false;
    context.clock.status = ClockStatus::valid;
    decision = evaluate(context);
    TEST_ASSERT_EQUAL_INT(
        DecisionStatus::persisted_state_unavailable,
        decision.status);
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, decision.command);
}

void testControlRecoversWhenClockBecomesAvailable() {
    ScheduleState schedule;
    const ScheduleRequest request = onePeriod(2, 540, 600);
    submitScheduleRequest(schedule, request);

    DecisionContext context = {
        true,
        schedule,
        {ClockStatus::unavailable, 2, 550},
        OverrideMode::none
    };
    TEST_ASSERT_EQUAL_INT(
        DecisionStatus::clock_unavailable,
        evaluate(context).status);

    context.clock.status = ClockStatus::valid;
    const Decision decision = evaluate(context);
    TEST_ASSERT_EQUAL_INT(DecisionStatus::ready, decision.status);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, decision.command);
}

void testInvalidPersistedScheduleIsNotReportedAsReady() {
    ScheduleState schedule;
    schedule.configured = true;
    schedule.weekdays[2].period_count = 1;
    schedule.weekdays[2].periods[0] = {1440, 200};
    const DecisionContext context = {
        true,
        schedule,
        {ClockStatus::valid, 2, 150},
        OverrideMode::none
    };

    const Decision decision = evaluate(context);
    TEST_ASSERT_EQUAL_INT(
        DecisionStatus::invalid_persisted_schedule,
        decision.status);
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, decision.command);
}

void testStatusStartsUnknownAndValidFrameRefreshesLive() {
    GigaStatusState status;
    TEST_ASSERT_EQUAL_INT(
        CommunicationStatus::unknown,
        refreshGigaStatus(status, 0));

    RelayCommand command = RelayCommand::off;
    const char valid_frame[] = "{\"v\":1,\"relay_command\":\"ON\"}\n";
    TEST_ASSERT_TRUE(parseStatusResponse(
        valid_frame, sizeof(valid_frame) - 1, command));
    acknowledgeGigaStatus(status, command, 1000);

    TEST_ASSERT_EQUAL_INT(CommunicationStatus::live, refreshGigaStatus(status, 1000));
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, status.relay_command);
}

void testNextTransitionUsesLocalClockWithoutCatchUp() {
    ScheduleState schedule;
    submitScheduleRequest(schedule, onePeriod(2, 540, 600));

    NextScheduleTransition next = findNextScheduleTransition(
        schedule, {2026, 12, 28, 2, 539});
    TEST_ASSERT_TRUE(next.has_transition);
    TEST_ASSERT_EQUAL_UINT16(540, next.clock.minute_of_day);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, next.relay_command);

    next = findNextScheduleTransition(
        schedule, {2026, 12, 28, 2, 550});
    TEST_ASSERT_EQUAL_UINT16(600, next.clock.minute_of_day);
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, next.relay_command);

    next = findNextScheduleTransition(
        schedule, {2026, 12, 28, 2, 600});
    TEST_ASSERT_EQUAL_UINT8(2, next.clock.weekday);
    TEST_ASSERT_EQUAL_UINT16(540, next.clock.minute_of_day);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, next.relay_command);
}

void testClockCorrectionAcknowledgementAndTimeout() {
    const char applied[] =
        "{\"v\":2,\"type\":\"confirm_time_ack\",\"result\":\"APPLIED\"}";
    ClockCorrectionStatus result = ClockCorrectionStatus::unconfirmed;
    TEST_ASSERT_TRUE(parseClockCorrectionResponseV2(
        applied, sizeof(applied) - 1, result));
    TEST_ASSERT_EQUAL_INT(ClockCorrectionStatus::applied, result);

    const char rejected[] =
        "{\"v\":2,\"type\":\"confirm_time_ack\",\"result\":\"REJECTED\"}";
    TEST_ASSERT_TRUE(parseClockCorrectionResponseV2(
        rejected, sizeof(rejected) - 1, result));
    TEST_ASSERT_EQUAL_INT(ClockCorrectionStatus::rejected, result);

    GigaClockCorrectionState correction;
    submitGigaClockCorrection(correction, 1000);
    TEST_ASSERT_EQUAL_INT(
        ClockCorrectionStatus::unconfirmed,
        refreshGigaClockCorrection(correction, 5999));
    TEST_ASSERT_EQUAL_INT(
        ClockCorrectionStatus::unconfirmed,
        refreshGigaClockCorrection(correction, 6000));

    acknowledgeGigaClockCorrection(
        correction, ClockCorrectionStatus::applied);
    TEST_ASSERT_EQUAL_INT(
        ClockCorrectionStatus::applied,
        correction.status);
}

void testScheduleAcknowledgementParsingIsExplicit() {
    const char applied[] =
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"APPLIED\"}\n";
    ScheduleRequestResult result = ScheduleRequestResult::unconfirmed;
    TEST_ASSERT_TRUE(parseScheduleRequestAckV2(
        applied, sizeof(applied) - 1, result));
    TEST_ASSERT_EQUAL_INT(ScheduleRequestResult::applied, result);

    const char rejected[] =
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"REJECTED\","
        "\"reason\":\"invalid_schedule\"}";
    RequestRejectionReason reason = RequestRejectionReason::none;
    TEST_ASSERT_TRUE(parseScheduleRequestAckV2(
        rejected, sizeof(rejected) - 1, result, &reason));
    TEST_ASSERT_EQUAL_INT(ScheduleRequestResult::rejected, result);
    TEST_ASSERT_EQUAL_INT(RequestRejectionReason::invalid_schedule, reason);
    const char malformed[] =
        "{\"v\":2,\"type\":\"schedule_ack\",\"result\":\"MAYBE\"}";
    TEST_ASSERT_FALSE(parseScheduleRequestAckV2(
        malformed, sizeof(malformed) - 1, result));
}

void testScheduleReadParsingRequiresCompleteValidData() {
    ScheduleRequest request = {};
    bool configured = false;
    const char valid[] =
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":1,"
        "\"configured\":true,\"periods\":[[\"23:00\",\"24:00\"],"
        "[\"08:00\",\"09:00\"]]}";
    TEST_ASSERT_TRUE(parseScheduleDayResponseV2(
        valid, sizeof(valid) - 1, request, configured));
    TEST_ASSERT_TRUE(configured);
    TEST_ASSERT_EQUAL_UINT8(1, request.weekday);
    TEST_ASSERT_EQUAL_UINT8(2, request.period_count);
    TEST_ASSERT_EQUAL_UINT16(1440, request.periods[0].end_minute);
    const char unavailable[] =
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":2,"
        "\"configured\":false,\"periods\":[]}";
    TEST_ASSERT_TRUE(parseScheduleDayResponseV2(
        unavailable, sizeof(unavailable) - 1, request, configured));
    TEST_ASSERT_FALSE(configured);
    const char invalid[] =
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":2,"
        "\"configured\":true,\"periods\":[[\"23:00\",\"24:01\"]]}";
    TEST_ASSERT_FALSE(parseScheduleDayResponseV2(
        invalid, sizeof(invalid) - 1, request, configured));
    TEST_ASSERT_EQUAL_UINT8(2, request.weekday);
    TEST_ASSERT_FALSE(configured);
}

void testStatusRejectsInvalidAndUnsupportedFrames() {
    RelayCommand command = RelayCommand::off;
    const char unsupported[] = "{\"v\":10,\"relay_command\":\"ON\"}\n";
    TEST_ASSERT_FALSE(parseStatusResponse(
        unsupported, sizeof(unsupported) - 1, command));

    const char malformed[] = "{\"v\":1,\"relay_command\":\"BROKEN\"}\n";
    TEST_ASSERT_FALSE(parseStatusResponse(
        malformed, sizeof(malformed) - 1, command));

    const char incomplete[] = "{\"v\":1,\"relay_command\":\"OFF\"";
    TEST_ASSERT_FALSE(parseStatusResponse(
        incomplete, sizeof(incomplete) - 1, command));

    const char duplicate[] =
        "{\"v\":1,\"relay_command\":\"ON\",\"relay_command\":\"OFF\"}\n";
    TEST_ASSERT_FALSE(parseStatusResponse(
        duplicate, sizeof(duplicate) - 1, command));
}

void testStatusBecomesStaleAndRecoversAfterValidResponse() {
    GigaStatusState status;
    acknowledgeGigaStatus(status, RelayCommand::on, 1000);

    TEST_ASSERT_EQUAL_INT(
        CommunicationStatus::live,
        refreshGigaStatus(status, 5999));
    TEST_ASSERT_EQUAL_INT(
        CommunicationStatus::stale,
        refreshGigaStatus(status, 6000));
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, status.relay_command);

    acknowledgeGigaStatus(status, RelayCommand::off, 7000);
    TEST_ASSERT_EQUAL_INT(
        CommunicationStatus::live,
        refreshGigaStatus(status, 7000));
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, status.relay_command);
}

void testReconnectBackoffIsBoundedAtFiveSeconds() {
    TEST_ASSERT_EQUAL_UINT32(1000, reconnectBackoffMs(1));
    TEST_ASSERT_EQUAL_UINT32(2000, reconnectBackoffMs(2));
    TEST_ASSERT_EQUAL_UINT32(4000, reconnectBackoffMs(3));
    TEST_ASSERT_EQUAL_UINT32(5000, reconnectBackoffMs(4));
    TEST_ASSERT_EQUAL_UINT32(5000, reconnectBackoffMs(5));
}

void testCommunicationLossDoesNotChangeScheduleOrRelayDecision() {
    ScheduleState schedule;
    submitScheduleRequest(schedule, onePeriod(2, 540, 600));
    DecisionContext context = {
        true,
        schedule,
        {ClockStatus::valid, 2, 550},
        OverrideMode::none
    };
    TEST_ASSERT_EQUAL_INT(RelayCommand::on, evaluate(context).command);

    GigaStatusState status;
    acknowledgeGigaStatus(status, RelayCommand::on, 100);
    TEST_ASSERT_EQUAL_INT(
        CommunicationStatus::stale,
        refreshGigaStatus(status, 5100));

    TEST_ASSERT_EQUAL_INT(RelayCommand::on, evaluate(context).command);
    TEST_ASSERT_EQUAL_UINT8(1, schedule.weekdays[2].period_count);
    TEST_ASSERT_EQUAL_UINT16(
        540, schedule.weekdays[2].periods[0].start_minute);
    TEST_ASSERT_EQUAL_UINT16(
        600, schedule.weekdays[2].periods[0].end_minute);
}

void testRetainedScheduleRecoversNewestValidSlotOnly() {
    const ScheduleState earlier = oneDaySchedule(2, 540, 600);
    const ScheduleState later = oneDaySchedule(3, 700, 800);
    RetainedScheduleSlot slots[2] = {
        makeRetainedScheduleSlot(7, earlier),
        makeRetainedScheduleSlot(9, later)
    };

    ScheduleState schedule;
    TEST_ASSERT_TRUE(recoverRetainedSchedule(slots, schedule));
    TEST_ASSERT_EQUAL_UINT8(1, schedule.weekdays[3].period_count);
    TEST_ASSERT_EQUAL_UINT16(700, schedule.weekdays[3].periods[0].start_minute);
    TEST_ASSERT_EQUAL_UINT16(800, schedule.weekdays[3].periods[0].end_minute);

    slots[1].checksum ^= 1;
    TEST_ASSERT_TRUE(recoverRetainedSchedule(slots, schedule));
    TEST_ASSERT_EQUAL_UINT8(1, schedule.weekdays[2].period_count);
}

void testRetainedSchedulePreservesMultiplePeriodsAcrossAllWeekdays() {
    ScheduleState original;
    ScheduleRequest sunday = {};
    sunday.weekday = 0;
    sunday.period_count = 2;
    sunday.periods[0] = {1320, 60};
    sunday.periods[1] = {600, 720};
    submitScheduleRequest(original, sunday);
    const uint8_t target = 4;
    copyScheduleWeekdays(original, 0, &target, 1);
    RetainedScheduleSlot slots[2] = {
        makeRetainedScheduleSlot(12, original), {}
    };

    ScheduleState restored;
    TEST_ASSERT_TRUE(recoverRetainedSchedule(slots, restored));
    TEST_ASSERT_EQUAL_UINT8(2, restored.weekdays[0].period_count);
    TEST_ASSERT_EQUAL_UINT16(
        600, restored.weekdays[0].periods[0].start_minute);
    TEST_ASSERT_EQUAL_UINT8(2, restored.weekdays[4].period_count);

    slots[0].schedule.weekdays[4].periods[1].end_minute = 721;
    TEST_ASSERT_FALSE(recoverRetainedSchedule(slots, restored));
}

void testRetainedScheduleRejectsMissingInvalidAndUnsupportedSlots() {
    ScheduleState invalid;
    invalid.configured = true;
    invalid.weekdays[1].period_count = 1;
    invalid.weekdays[1].periods[0] = {700, 700};
    RetainedScheduleSlot slots[2] = {
        makeRetainedScheduleSlot(4, invalid), {}
    };
    ScheduleState schedule;

    TEST_ASSERT_FALSE(recoverRetainedSchedule(slots, schedule));

    slots[0] = makeRetainedScheduleSlot(4, oneDaySchedule(1, 100, 200));
    slots[0].format_version = 0;
    TEST_ASSERT_FALSE(recoverRetainedSchedule(slots, schedule));

    slots[0] = makeRetainedScheduleSlot(4, oneDaySchedule(1, 100, 200));
    slots[1] = makeRetainedScheduleSlot(5, invalid);
    TEST_ASSERT_TRUE(recoverRetainedSchedule(slots, schedule));
    TEST_ASSERT_EQUAL_UINT8(1, schedule.weekdays[1].period_count);
}

void testClockTrustRequiresPlausibleCalendarAndNoRegression() {
    TrustedClockState trusted = {
        true,
        2026, 12, 28, 2, 600
    };
    TEST_ASSERT_EQUAL_INT(
        ClockTrustStatus::trusted,
        validateClockTrust(
            {2026, 12, 28, 2, 601},
            trusted,
            false));

    trusted.owner_confirmed = false;
    TEST_ASSERT_EQUAL_INT(
        ClockTrustStatus::invalid_calendar,
        validateClockTrust(
            {2025, 12, 31, 2, 600},
            trusted,
            false));
    TEST_ASSERT_EQUAL_INT(
        ClockTrustStatus::regressed,
        validateClockTrust(
            {2026, 12, 27, 2, 600},
            trusted,
            false));
    TEST_ASSERT_EQUAL_INT(
        ClockTrustStatus::regressed,
        validateClockTrust(
            {2026, 12, 27, 2, 600},
            trusted,
            true));
}

void testStatusProtocolV2KeepsFaultAndPumpConfirmationDistinct() {
    StatusSnapshot status;
    const char valid[] =
        "{\"v\":2,\"relay_command\":\"OFF\",\"fault\":\"CLOCK_UNAVAILABLE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"UNTRUSTED\","
        "\"next_present\":false}\n";
    TEST_ASSERT_TRUE(parseStatusResponseV2(
        valid, sizeof(valid) - 1, status));
    TEST_ASSERT_EQUAL_INT(RelayCommand::off, status.relay_command);
    TEST_ASSERT_EQUAL_INT(
        RecoveryFaultStatus::clock_unavailable,
        status.fault);
    TEST_ASSERT_EQUAL_INT(
        PumpOperationConfirmation::unconfirmed,
        status.pump_operation);
    TEST_ASSERT_EQUAL_INT(
        SwitchingFaultStatus::none, status.switching_fault);
    const char with_next[] =
        "{\"v\":2,\"relay_command\":\"ON\",\"fault\":\"NONE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"TRUSTED\","
        "\"next_present\":true,\"next_year\":2026,\"next_month\":12,"
        "\"next_day\":28,\"next_weekday\":2,\"next_minute\":540,"
        "\"next_relay\":\"ON\"}\n";
    TEST_ASSERT_TRUE(parseStatusResponseV2(
        with_next, sizeof(with_next) - 1, status));
    TEST_ASSERT_EQUAL_INT(
        ClockDisplayStatus::trusted,
        status.clock_status);
    TEST_ASSERT_TRUE(status.next_transition.has_transition);
    TEST_ASSERT_EQUAL_UINT16(
        540, status.next_transition.clock.minute_of_day);

    const char without_pump_confirmation[] =
        "{\"v\":2,\"relay_command\":\"OFF\",\"fault\":\"NONE\"}\n";
    TEST_ASSERT_FALSE(parseStatusResponseV2(
        without_pump_confirmation,
        sizeof(without_pump_confirmation) - 1,
        status));

    const char with_override[] =
        "{\"v\":2,\"relay_command\":\"ON\",\"fault\":\"NONE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"TRUSTED\","
        "\"next_present\":false,\"current_present\":true,"
        "\"current_year\":2026,\"current_month\":12,\"current_day\":28,"
        "\"current_weekday\":1,\"current_minute\":600,"
        "\"override_type\":\"DURATION\",\"override_mode\":\"ON\","
        "\"override_year\":2026,\"override_month\":12,"
        "\"override_day\":28,\"override_minute\":660}\n";
    TEST_ASSERT_TRUE(parseStatusResponseV2(
        with_override, sizeof(with_override) - 1, status));
    TEST_ASSERT_TRUE(status.has_current_clock);
    TEST_ASSERT_EQUAL_UINT16(600, status.current_clock.minute_of_day);
    TEST_ASSERT_EQUAL_INT(
        ManualOverrideType::duration, status.override_type);
    TEST_ASSERT_EQUAL_INT(OverrideMode::force_on, status.override_mode);
    TEST_ASSERT_EQUAL_UINT16(660, status.override_end.minute_of_day);

    const char with_bypass[] =
        "{\"v\":2,\"relay_command\":\"OFF\",\"fault\":\"NONE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"TRUSTED\","
        "\"next_present\":false,\"bypass_status\":\"ACTIVE\"}\n";
    TEST_ASSERT_TRUE(parseStatusResponseV2(
        with_bypass, sizeof(with_bypass) - 1, status));
    TEST_ASSERT_EQUAL_INT(
        MaintenanceBypassStatus::active,
        status.bypass_status);

    const char with_switching_fault[] =
        "{\"v\":2,\"relay_command\":\"ON\",\"fault\":\"NONE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"TRUSTED\","
        "\"next_present\":false,\"switching_fault\":\"ACTIVE\"}\n";
    TEST_ASSERT_TRUE(parseStatusResponseV2(
        with_switching_fault, sizeof(with_switching_fault) - 1, status));
    TEST_ASSERT_EQUAL_INT(
        SwitchingFaultStatus::active, status.switching_fault);

    const char with_invalid_switching_fault[] =
        "{\"v\":2,\"relay_command\":\"ON\",\"fault\":\"NONE\","
        "\"pump_operation\":\"UNCONFIRMED\",\"clock_status\":\"TRUSTED\","
        "\"next_present\":false,\"switching_fault\":\"UNKNOWN\"}\n";
    TEST_ASSERT_FALSE(parseStatusResponseV2(
        with_invalid_switching_fault,
        sizeof(with_invalid_switching_fault) - 1,
        status));
}

void testDurationOverrideExpiresByElapsedTimeAcrossRollover() {
    ManualOverrideState state = {};
    const uint32_t started = UINT32_MAX - 1000;
    TEST_ASSERT_TRUE(setDurationOverride(
        state, OverrideMode::force_on, 5, started,
        {2026, 12, 28, 1, 1410}));
    TEST_ASSERT_EQUAL_INT(ManualOverrideType::duration, state.type);
    TEST_ASSERT_EQUAL_INT(RelayCommand::on,
        evaluate({true, ScheduleState(),
                  {ClockStatus::valid, 1, 600}, state.mode}).command);
    TEST_ASSERT_FALSE(refreshManualOverride(
        state, started + 299999u, {2026, 12, 28, 1, 600}));
    TEST_ASSERT_TRUE(refreshManualOverride(
        state, started + 300000u, {2026, 12, 28, 1, 600}));
    TEST_ASSERT_FALSE(state.active);
}

void testEndTimeOverrideUsesNextWallClockOccurrenceAndExpiresAtCrossing() {
    ManualOverrideState state = {};
    const CalendarClock before_end = {2026, 12, 28, 1, 659};
    TEST_ASSERT_TRUE(setEndTimeOverride(
        state, OverrideMode::force_off, 660, before_end));
    TEST_ASSERT_EQUAL_UINT8(28, state.end.day);
    TEST_ASSERT_EQUAL_UINT16(660, state.end.minute_of_day);
    TEST_ASSERT_FALSE(refreshManualOverride(
        state, 0, {2026, 12, 28, 1, 659}));
    TEST_ASSERT_TRUE(refreshManualOverride(
        state, 0, {2026, 12, 28, 1, 660}));
    TEST_ASSERT_FALSE(state.active);

    TEST_ASSERT_TRUE(setEndTimeOverride(
        state, OverrideMode::force_on, 600,
        {2026, 12, 28, 1, 660}));
    TEST_ASSERT_EQUAL_UINT8(29, state.end.day);
    TEST_ASSERT_EQUAL_UINT8(2, state.end.weekday);

    TEST_ASSERT_TRUE(setEndTimeOverride(
        state, OverrideMode::force_on, 90,
        {2026, 11, 1, 0, 89}));
    TEST_ASSERT_EQUAL_UINT8(1, state.end.day);
    TEST_ASSERT_EQUAL_UINT16(90, state.end.minute_of_day);
    TEST_ASSERT_FALSE(refreshManualOverride(
        state, 0, {2026, 11, 1, 0, 60}));
    TEST_ASSERT_FALSE(refreshManualOverride(
        state, 0, {2026, 11, 1, 0, 89}));
    TEST_ASSERT_TRUE(refreshManualOverride(
        state, 0, {2026, 11, 1, 0, 90}));

    TEST_ASSERT_TRUE(setEndTimeOverride(
        state, OverrideMode::force_off, 150,
        {2026, 3, 8, 0, 110}));
    TEST_ASSERT_EQUAL_UINT8(8, state.end.day);
    TEST_ASSERT_EQUAL_UINT16(150, state.end.minute_of_day);
    TEST_ASSERT_TRUE(refreshManualOverride(
        state, 0, {2026, 3, 8, 0, 180}));
}

void testInvalidOverrideRequestsDoNotChangeActiveState() {
    ManualOverrideState state = {};
    TEST_ASSERT_TRUE(setDurationOverride(
        state, OverrideMode::force_on, 60, 10,
        {2026, 12, 28, 1, 600}));
    const ManualOverrideState before = state;
    TEST_ASSERT_FALSE(setDurationOverride(
        state, OverrideMode::force_off, 7, 20,
        {2026, 12, 28, 1, 600}));
    TEST_ASSERT_FALSE(setEndTimeOverride(
        state, OverrideMode::none, 660, {2026, 12, 28, 1, 600}));
    TEST_ASSERT_EQUAL_INT(before.mode, state.mode);
    TEST_ASSERT_EQUAL_UINT32(
        before.started_elapsed_ms, state.started_elapsed_ms);
}

void testManualOverrideAcknowledgementParsingIsExplicit() {
    ScheduleRequestResult result = ScheduleRequestResult::unconfirmed;
    RequestRejectionReason reason = RequestRejectionReason::none;
    const char applied[] =
        "{\"v\":2,\"type\":\"override_ack\",\"result\":\"APPLIED\"}\n";
    TEST_ASSERT_TRUE(parseManualOverrideAckV2(
        applied, sizeof(applied) - 1, result));
    TEST_ASSERT_EQUAL_INT(ScheduleRequestResult::applied, result);
    const char rejected[] =
        "{\"v\":2,\"type\":\"override_ack\",\"result\":\"REJECTED\","
        "\"reason\":\"preview_mismatch\"}";
    const char unknown[] =
        "{\"v\":2,\"type\":\"override_ack\",\"result\":\"UNKNOWN\"}";
    TEST_ASSERT_FALSE(parseManualOverrideAckV2(
        unknown, sizeof(unknown) - 1, result));
    TEST_ASSERT_TRUE(parseManualOverrideAckV2(
        rejected, sizeof(rejected) - 1, result, &reason));
    TEST_ASSERT_EQUAL_INT(RequestRejectionReason::preview_mismatch, reason);

    OverridePreviewResult preview = OverridePreviewResult::unconfirmed;
    CalendarClock end = {};
    const char ready[] =
        "{\"v\":2,\"type\":\"override_preview\",\"result\":\"READY\","
        "\"end_year\":2026,\"end_month\":12,\"end_day\":29,"
        "\"end_weekday\":2,\"end_minute\":600}\n";
    TEST_ASSERT_TRUE(parseManualOverridePreviewV2(
        ready, sizeof(ready) - 1, preview, end));
    TEST_ASSERT_EQUAL_INT(OverridePreviewResult::ready, preview);
    TEST_ASSERT_EQUAL_UINT8(29, end.day);
    const char preview_rejected[] =
        "{\"v\":2,\"type\":\"override_preview\",\"result\":\"REJECTED\"}";
    TEST_ASSERT_TRUE(parseManualOverridePreviewV2(
        preview_rejected, sizeof(preview_rejected) - 1, preview, end));
    TEST_ASSERT_EQUAL_INT(OverridePreviewResult::rejected, preview);
}

}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testScheduleIsActiveAtStartAndInactiveAtEnd);
    RUN_TEST(testRejectedRequestPreservesAcceptedSchedule);
    RUN_TEST(testMultiplePeriodsDeduplicateAndOverlapAsOneUnion);
    RUN_TEST(testOvernightPeriodIncludesNextDayAndWrapsSundayToMonday);
    RUN_TEST(testWeekdayEditAndCopyReplaceCompleteSetsOnly);
    RUN_TEST(testInvalidPeriodAndCapacityLeaveWeekdayUnchanged);
    RUN_TEST(testOverrideTakesPrecedenceOverSchedule);
    RUN_TEST(testMaintenanceBypassAndRemovalAcknowledgementProtectRelayCommand);
    RUN_TEST(testSwitchingFaultPreservesLastRelayCommand);
    RUN_TEST(testUnavailableClockAndStateFailOffWithVisibleStatus);
    RUN_TEST(testControlRecoversWhenClockBecomesAvailable);
    RUN_TEST(testInvalidPersistedScheduleIsNotReportedAsReady);
    RUN_TEST(testStatusStartsUnknownAndValidFrameRefreshesLive);
    RUN_TEST(testNextTransitionUsesLocalClockWithoutCatchUp);
    RUN_TEST(testClockCorrectionAcknowledgementAndTimeout);
    RUN_TEST(testScheduleAcknowledgementParsingIsExplicit);
    RUN_TEST(testScheduleReadParsingRequiresCompleteValidData);
    RUN_TEST(testStatusRejectsInvalidAndUnsupportedFrames);
    RUN_TEST(testStatusBecomesStaleAndRecoversAfterValidResponse);
    RUN_TEST(testReconnectBackoffIsBoundedAtFiveSeconds);
    RUN_TEST(testCommunicationLossDoesNotChangeScheduleOrRelayDecision);
    RUN_TEST(testRetainedScheduleRecoversNewestValidSlotOnly);
    RUN_TEST(testRetainedSchedulePreservesMultiplePeriodsAcrossAllWeekdays);
    RUN_TEST(testRetainedScheduleRejectsMissingInvalidAndUnsupportedSlots);
    RUN_TEST(testClockTrustRequiresPlausibleCalendarAndNoRegression);
    RUN_TEST(testStatusProtocolV2KeepsFaultAndPumpConfirmationDistinct);
    RUN_TEST(testDurationOverrideExpiresByElapsedTimeAcrossRollover);
    RUN_TEST(testEndTimeOverrideUsesNextWallClockOccurrenceAndExpiresAtCrossing);
    RUN_TEST(testInvalidOverrideRequestsDoNotChangeActiveState);
    RUN_TEST(testManualOverrideAcknowledgementParsingIsExplicit);
    return UNITY_END();
}
