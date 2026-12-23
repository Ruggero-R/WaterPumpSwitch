#pragma once

#include <cstdint>

namespace water_pump {

enum class RelayCommand : uint8_t {
    off,
    on
};

enum class PumpOperationConfirmation : uint8_t {
    unconfirmed,
    confirmed_by_independent_evidence
};

enum class OverrideMode : uint8_t {
    none,
    force_off,
    force_on
};

struct ScheduleRequest {
    uint8_t weekday;
    uint16_t start_minute;
    uint16_t end_minute;
};

struct ScheduleState {
    ScheduleState();

    bool configured;
    ScheduleRequest accepted_request;
};

enum class ScheduleRequestStatus : uint8_t {
    accepted,
    rejected_invalid_weekday,
    rejected_invalid_interval
};

enum class ClockStatus : uint8_t {
    valid,
    unavailable
};

struct ClockSnapshot {
    ClockStatus status;
    uint8_t weekday;
    uint16_t minute_of_day;
};

struct DecisionContext {
    bool persisted_state_available;
    ScheduleState schedule;
    ClockSnapshot clock;
    OverrideMode override_mode;
};

enum class DecisionStatus : uint8_t {
    ready,
    persisted_state_unavailable,
    clock_unavailable,
    invalid_clock,
    invalid_persisted_schedule
};

struct Decision {
    DecisionStatus status;
    RelayCommand command;
    PumpOperationConfirmation pump_operation;
};

ScheduleRequestStatus submitScheduleRequest(
    ScheduleState& state,
    const ScheduleRequest& request);

Decision evaluate(const DecisionContext& context);

}
