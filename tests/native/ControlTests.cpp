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

}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testScheduleIsActiveAtStartAndInactiveAtEnd);
    RUN_TEST(testRejectedRequestPreservesAcceptedSchedule);
    RUN_TEST(testOverrideTakesPrecedenceOverSchedule);
    RUN_TEST(testUnavailableClockAndStateFailOffWithVisibleStatus);
    RUN_TEST(testControlRecoversWhenClockBecomesAvailable);
    RUN_TEST(testInvalidPersistedScheduleIsNotReportedAsReady);
    return UNITY_END();
}
