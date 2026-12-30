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

enum class ManualOverrideType : uint8_t {
    none,
    duration,
    end_time
};

enum class OverridePreviewResult : uint8_t {
    unconfirmed,
    ready,
    rejected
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

enum class SwitchingFaultStatus : uint8_t {
    none,
    active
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

enum class MaintenanceBypassStatus : uint8_t {
    none,
    active,
    removal_pending_ack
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
    MaintenanceBypassStatus bypass_status;
    NextScheduleTransition next_transition;
    bool has_current_clock;
    CalendarClock current_clock;
    ManualOverrideType override_type;
    OverrideMode override_mode;
    CalendarClock override_end;
    SwitchingFaultStatus switching_fault;
};

struct SchedulePeriod {
    uint16_t start_minute;
    uint16_t end_minute;
};

const uint8_t max_periods_per_weekday = 4;
const uint16_t retained_schedule_format_version = 2;

struct ScheduleRequest {
    uint8_t weekday;
    uint8_t period_count;
    SchedulePeriod periods[max_periods_per_weekday];
};

struct ScheduleDay {
    uint8_t period_count;
    SchedulePeriod periods[max_periods_per_weekday];
};

struct ScheduleState {
    ScheduleState();

    uint8_t configured;
    ScheduleDay weekdays[7];
};

struct RetainedScheduleSlot {
    uint32_t sequence;
    uint16_t format_version;
    ScheduleState schedule;
    uint32_t checksum;
    uint8_t occupied;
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

enum class ScheduleRequestStatus : uint8_t {
    accepted,
    rejected_invalid_weekday,
    rejected_invalid_interval,
    rejected_too_many_periods,
    rejected_invalid_targets
};

enum class ScheduleRequestResult : uint8_t {
    unconfirmed,
    applied,
    rejected
};

enum class RequestRejectionReason : uint8_t {
    none,
    unknown,
    invalid_request,
    invalid_schedule,
    too_many_periods,
    invalid_targets,
    storage_unavailable,
    clock_changed,
    override_unavailable,
    preview_mismatch,
    invalid_override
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
    MaintenanceBypassStatus bypass_status;
    RelayCommand last_relay_command;
    SwitchingFaultStatus switching_fault;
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
    SwitchingFaultStatus switching_fault;
};

struct ManualOverrideState {
    bool active;
    OverrideMode mode;
    ManualOverrideType type;
    uint32_t started_elapsed_ms;
    uint32_t duration_ms;
    CalendarClock end;
};

struct GigaClockCorrectionState {
    GigaClockCorrectionState();

    ClockCorrectionStatus status;
    uint32_t sent_elapsed_ms;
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

ScheduleRequestStatus copyScheduleWeekdays(
    ScheduleState& state,
    uint8_t source_weekday,
    const uint8_t* target_weekdays,
    uint8_t target_count);

bool parseScheduleRequestAckV2(
    const char* frame,
    uint16_t length,
    ScheduleRequestResult& result,
    RequestRejectionReason* reason = nullptr);

bool parseScheduleDayResponseV2(
    const char* frame,
    uint16_t length,
    ScheduleRequest& request,
    bool& configured);

Decision evaluate(const DecisionContext& context);

bool parseStatusResponse(
    const char* frame,
    uint16_t length,
    RelayCommand& command);

bool parseStatusResponseV2(
    const char* frame,
    uint16_t length,
    StatusSnapshot& status);

bool parseManualOverrideAckV2(
    const char* frame,
    uint16_t length,
    ScheduleRequestResult& result,
    RequestRejectionReason* reason = nullptr);

const char* requestRejectionReasonToken(RequestRejectionReason reason);

bool parseManualOverridePreviewV2(
    const char* frame,
    uint16_t length,
    OverridePreviewResult& result,
    CalendarClock& end);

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

void addLocalMinutes(CalendarClock& clock, uint16_t minutes);

bool resolveNextLocalOccurrence(
    const CalendarClock& now,
    uint16_t minute_of_day,
    CalendarClock& end);

bool setDurationOverride(
    ManualOverrideState& state,
    OverrideMode mode,
    uint16_t minutes,
    uint32_t elapsed_ms,
    const CalendarClock& now);

bool setEndTimeOverride(
    ManualOverrideState& state,
    OverrideMode mode,
    uint16_t minute_of_day,
    const CalendarClock& now);

bool refreshManualOverride(
    ManualOverrideState& state,
    uint32_t elapsed_ms,
    const CalendarClock& now);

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
    const ScheduleState& schedule);

bool recoverRetainedSchedule(
    const RetainedScheduleSlot slots[2],
    ScheduleState& schedule);

ClockTrustStatus validateClockTrust(
    const CalendarClock& clock,
    const TrustedClockState& trusted,
    bool owner_confirmed);

}
