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

struct CalendarClock {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t weekday;
    uint16_t minute_of_day;
};

enum class CommunicationStatus : uint8_t {
    unknown,
    live,
    stale
};

enum class RecoveryFaultStatus : uint8_t {
    none,
    persisted_state_unavailable,
    clock_unavailable,
    invalid_clock,
    invalid_persisted_schedule
};

enum class ClockCorrectionStatus : uint8_t {
    unconfirmed,
    applied,
    rejected
};

enum class ClockDisplayStatus : uint8_t {
    untrusted,
    trusted
};

struct NextScheduleTransition {
    bool has_transition;
    CalendarClock clock;
    RelayCommand relay_command;
};

struct StatusSnapshot {
    RelayCommand relay_command;
    RecoveryFaultStatus fault;
    PumpOperationConfirmation pump_operation;
    ClockDisplayStatus clock_status;
    NextScheduleTransition next_transition;
};

struct GigaClockCorrectionState {
    GigaClockCorrectionState();

    ClockCorrectionStatus status;
    uint32_t sent_elapsed_ms;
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

const uint16_t retained_schedule_format_version = 1;

struct RetainedScheduleSlot {
    uint32_t sequence;
    uint16_t format_version;
    ScheduleRequest schedule;
    uint32_t checksum;
    bool occupied;
};

struct TrustedClockState {
    bool owner_confirmed;
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t weekday;
    uint16_t minute_of_day;
};

enum class ClockTrustStatus : uint8_t {
    trusted,
    invalid_calendar,
    regressed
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

struct GigaStatusState {
    GigaStatusState();

    CommunicationStatus status;
    RelayCommand relay_command;
    bool has_acknowledged_status;
    uint32_t last_valid_response_ms;
};

ScheduleRequestStatus submitScheduleRequest(
    ScheduleState& state,
    const ScheduleRequest& request);

Decision evaluate(const DecisionContext& context);

bool parseStatusResponse(
    const char* frame,
    uint16_t length,
    RelayCommand& command);

bool parseStatusResponseV2(
    const char* frame,
    uint16_t length,
    StatusSnapshot& status);

bool parseClockCorrectionResponseV2(
    const char* frame,
    uint16_t length,
    ClockCorrectionStatus& result);

void submitGigaClockCorrection(
    GigaClockCorrectionState& state,
    uint32_t elapsed_ms);

ClockCorrectionStatus refreshGigaClockCorrection(
    GigaClockCorrectionState& state,
    uint32_t elapsed_ms);

void acknowledgeGigaClockCorrection(
    GigaClockCorrectionState& state,
    ClockCorrectionStatus result);

NextScheduleTransition findNextScheduleTransition(
    const ScheduleState& schedule,
    const CalendarClock& clock);

void acknowledgeGigaStatus(
    GigaStatusState& state,
    RelayCommand command,
    uint32_t elapsed_ms);

CommunicationStatus refreshGigaStatus(
    GigaStatusState& state,
    uint32_t elapsed_ms);

uint32_t reconnectBackoffMs(uint8_t consecutive_failures);

RetainedScheduleSlot makeRetainedScheduleSlot(
    uint32_t sequence,
    const ScheduleRequest& schedule);

bool recoverRetainedSchedule(
    const RetainedScheduleSlot slots[2],
    ScheduleState& schedule);

ClockTrustStatus validateClockTrust(
    const CalendarClock& clock,
    const TrustedClockState& trusted,
    bool owner_confirmed);

}
