#include <unity.h>

#include "boards/GigaAdapter.h"
#include "boards/OptaAdapter.h"

using namespace water_pump;

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

namespace {

void testScheduleIsActiveAtStartAndInactiveAtEnd() {
    ScheduleState schedule;
    const ScheduleRequest request = {2, 540, 600};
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
    const ScheduleRequest accepted = {1, 480, 540};
    TEST_ASSERT_EQUAL_INT(
        ScheduleRequestStatus::accepted,
        submitScheduleRequest(schedule, accepted));

    const ScheduleRequest rejected = {1, 700, 600};
    TEST_ASSERT_EQUAL_INT(
        ScheduleRequestStatus::rejected_invalid_interval,
        submitScheduleRequest(schedule, rejected));
    TEST_ASSERT_EQUAL_UINT8(1, schedule.accepted_request.weekday);
    TEST_ASSERT_EQUAL_UINT16(480, schedule.accepted_request.start_minute);
    TEST_ASSERT_EQUAL_UINT16(540, schedule.accepted_request.end_minute);
}

void testOverrideTakesPrecedenceOverSchedule() {
    ScheduleState schedule;
    const ScheduleRequest request = {2, 540, 600};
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
    const ScheduleRequest request = {2, 540, 600};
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
    schedule.accepted_request = {7, 100, 200};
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
    submitScheduleRequest(schedule, {2, 540, 600});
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
    TEST_ASSERT_EQUAL_UINT8(2, schedule.accepted_request.weekday);
    TEST_ASSERT_EQUAL_UINT16(540, schedule.accepted_request.start_minute);
    TEST_ASSERT_EQUAL_UINT16(600, schedule.accepted_request.end_minute);
}

}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testScheduleIsActiveAtStartAndInactiveAtEnd);
    RUN_TEST(testRejectedRequestPreservesAcceptedSchedule);
    RUN_TEST(testOverrideTakesPrecedenceOverSchedule);
    RUN_TEST(testUnavailableClockAndStateFailOffWithVisibleStatus);
    RUN_TEST(testControlRecoversWhenClockBecomesAvailable);
    RUN_TEST(testInvalidPersistedScheduleIsNotReportedAsReady);
    RUN_TEST(testStatusStartsUnknownAndValidFrameRefreshesLive);
    RUN_TEST(testStatusRejectsInvalidAndUnsupportedFrames);
    RUN_TEST(testStatusBecomesStaleAndRecoversAfterValidResponse);
    RUN_TEST(testReconnectBackoffIsBoundedAtFiveSeconds);
    RUN_TEST(testCommunicationLossDoesNotChangeScheduleOrRelayDecision);
    return UNITY_END();
}
