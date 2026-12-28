#include "Control.h"

#include <cctype>
#include <string>

namespace water_pump {

namespace {

bool isValidScheduleRequest(const ScheduleRequest& request) {
    return request.weekday <= 6 &&
           request.start_minute < request.end_minute &&
           request.end_minute <= 1440;
}

Decision makeDecision(DecisionStatus status, RelayCommand command) {
    Decision decision = {
        status,
        command,
        PumpOperationConfirmation::unconfirmed
    };
    return decision;
}

Decision failOff(DecisionStatus status) {
    return makeDecision(status, RelayCommand::off);
}

}

ScheduleState::ScheduleState()
    : configured(false), accepted_request{0, 0, 0} {}

GigaStatusState::GigaStatusState()
    : status(CommunicationStatus::unknown),
      relay_command(RelayCommand::off),
      has_acknowledged_status(false),
      last_valid_response_ms(0) {}

ScheduleRequestStatus submitScheduleRequest(
    ScheduleState& state,
    const ScheduleRequest& request) {
    if (request.weekday > 6) {
        return ScheduleRequestStatus::rejected_invalid_weekday;
    }

    if (request.start_minute >= request.end_minute ||
        request.end_minute > 1440) {
        return ScheduleRequestStatus::rejected_invalid_interval;
    }

    state.configured = true;
    state.accepted_request = request;
    return ScheduleRequestStatus::accepted;
}

Decision evaluate(const DecisionContext& context) {
    if (!context.persisted_state_available) {
        return failOff(DecisionStatus::persisted_state_unavailable);
    }

    if (context.clock.status != ClockStatus::valid) {
        return failOff(DecisionStatus::clock_unavailable);
    }

    if (context.clock.weekday > 6 || context.clock.minute_of_day >= 1440) {
        return failOff(DecisionStatus::invalid_clock);
    }

    if (context.schedule.configured &&
        !isValidScheduleRequest(context.schedule.accepted_request)) {
        return failOff(DecisionStatus::invalid_persisted_schedule);
    }

    if (context.override_mode == OverrideMode::force_off) {
        return makeDecision(DecisionStatus::ready, RelayCommand::off);
    }

    if (context.override_mode == OverrideMode::force_on) {
        return makeDecision(DecisionStatus::ready, RelayCommand::on);
    }

    if (!context.schedule.configured) {
        return makeDecision(DecisionStatus::ready, RelayCommand::off);
    }

    const ScheduleRequest& schedule = context.schedule.accepted_request;
    const bool active =
        context.clock.weekday == schedule.weekday &&
        context.clock.minute_of_day >= schedule.start_minute &&
        context.clock.minute_of_day < schedule.end_minute;

    return makeDecision(
        DecisionStatus::ready,
        active ? RelayCommand::on : RelayCommand::off);
}

bool parseStatusResponse(
    const char* frame,
    uint16_t length,
    RelayCommand& command) {
    if (frame == nullptr || length == 0) {
        return false;
    }

    std::string response(frame, length);
    if (!response.empty() && response[response.size() - 1] == '\n') {
        response.erase(response.size() - 1);
    }
    if (!response.empty() && response[response.size() - 1] == '\r') {
        response.erase(response.size() - 1);
    }
    if (response.find('\n') != std::string::npos ||
        response.find('\r') != std::string::npos ||
        response.empty() || response[0] != '{' ||
        response[response.size() - 1] != '}') {
        return false;
    }

    size_t position = 1;
    bool saw_version = false;
    bool saw_relay_command = false;
    RelayCommand parsed_command = RelayCommand::off;

    while (position < response.size() - 1) {
        while (position < response.size() &&
               isspace(static_cast<unsigned char>(response[position]))) {
            ++position;
        }
        if (position >= response.size() || response[position] != '"') {
            return false;
        }

        const size_t key_start = ++position;
        const size_t key_end = response.find('"', key_start);
        if (key_end == std::string::npos) {
            return false;
        }
        const std::string key = response.substr(key_start, key_end - key_start);
        position = key_end + 1;

        while (position < response.size() &&
               isspace(static_cast<unsigned char>(response[position]))) {
            ++position;
        }
        if (position >= response.size() || response[position++] != ':') {
            return false;
        }
        while (position < response.size() &&
               isspace(static_cast<unsigned char>(response[position]))) {
            ++position;
        }

        if (key == "v") {
            if (saw_version ||
                response.compare(position, 1, "1") != 0) {
                return false;
            }
            saw_version = true;
            ++position;
        } else if (key == "relay_command") {
            if (saw_relay_command || position >= response.size() ||
                response[position] != '"') {
                return false;
            }
            ++position;
            const size_t value_start = position;
            const size_t value_end = response.find('"', value_start);
            if (value_end == std::string::npos) {
                return false;
            }
            const std::string value =
                response.substr(value_start, value_end - value_start);
            position = value_end + 1;
            if (value == "ON") {
                parsed_command = RelayCommand::on;
            } else if (value == "OFF") {
                parsed_command = RelayCommand::off;
            } else {
                return false;
            }
            saw_relay_command = true;
        } else {
            return false;
        }

        while (position < response.size() &&
               isspace(static_cast<unsigned char>(response[position]))) {
            ++position;
        }
        if (position < response.size() && response[position] == ',') {
            ++position;
        } else if (position < response.size() &&
                   response[position] == '}') {
            ++position;
            break;
        } else {
            return false;
        }
    }

    while (position < response.size() &&
           isspace(static_cast<unsigned char>(response[position]))) {
        ++position;
    }
    if (!saw_version || !saw_relay_command || position != response.size()) {
        return false;
    }

    command = parsed_command;
    return true;
}

bool parseStatusResponseV2(
    const char* frame,
    uint16_t length,
    StatusSnapshot& status) {
    if (frame == nullptr || length == 0) {
        return false;
    }
    std::string response(frame, length);
    while (!response.empty() &&
           (response[response.size() - 1] == '\n' ||
            response[response.size() - 1] == '\r')) {
        response.erase(response.size() - 1);
    }
    if (response.empty() ||
        response[0] != '{' ||
        response[response.size() - 1] != '}' ||
        response.find('\n') != std::string::npos ||
        response.find('\r') != std::string::npos) {
        return false;
    }

    bool saw_version = false;
    bool saw_relay = false;
    bool saw_fault = false;
    bool saw_pump = false;
    StatusSnapshot parsed = {
        RelayCommand::off,
        RecoveryFaultStatus::none,
        PumpOperationConfirmation::unconfirmed
    };
    size_t position = 1;
    while (position < response.size() - 1) {
        while (position < response.size() &&
               isspace(static_cast<unsigned char>(response[position]))) {
            ++position;
        }
        if (position >= response.size() || response[position++] != '"') {
            return false;
        }
        const size_t key_start = position;
        const size_t key_end = response.find('"', key_start);
        if (key_end == std::string::npos) {
            return false;
        }
        const std::string key =
            response.substr(key_start, key_end - key_start);
        position = key_end + 1;
        while (position < response.size() &&
               isspace(static_cast<unsigned char>(response[position]))) {
            ++position;
        }
        if (position >= response.size() || response[position++] != ':') {
            return false;
        }
        while (position < response.size() &&
               isspace(static_cast<unsigned char>(response[position]))) {
            ++position;
        }

        if (key == "v") {
            if (saw_version || position >= response.size() ||
                response[position] != '2') {
                return false;
            }
            saw_version = true;
            ++position;
        } else {
            if (position >= response.size() || response[position++] != '"') {
                return false;
            }
            const size_t value_start = position;
            const size_t value_end = response.find('"', value_start);
            if (value_end == std::string::npos) {
                return false;
            }
            const std::string value =
                response.substr(value_start, value_end - value_start);
            position = value_end + 1;
            if (key == "relay_command") {
                if (saw_relay || (value != "ON" && value != "OFF")) {
                    return false;
                }
                parsed.relay_command =
                    value == "ON" ? RelayCommand::on : RelayCommand::off;
                saw_relay = true;
            } else if (key == "fault") {
                if (saw_fault) {
                    return false;
                }
                if (value == "NONE") {
                    parsed.fault = RecoveryFaultStatus::none;
                } else if (value == "PERSISTED_STATE_UNAVAILABLE") {
                    parsed.fault =
                        RecoveryFaultStatus::persisted_state_unavailable;
                } else if (value == "CLOCK_UNAVAILABLE") {
                    parsed.fault = RecoveryFaultStatus::clock_unavailable;
                } else if (value == "INVALID_CLOCK") {
                    parsed.fault = RecoveryFaultStatus::invalid_clock;
                } else if (value == "INVALID_PERSISTED_SCHEDULE") {
                    parsed.fault =
                        RecoveryFaultStatus::invalid_persisted_schedule;
                } else {
                    return false;
                }
                saw_fault = true;
            } else if (key == "pump_operation") {
                if (saw_pump ||
                    (value != "UNCONFIRMED" &&
                     value != "CONFIRMED_BY_INDEPENDENT_EVIDENCE")) {
                    return false;
                }
                parsed.pump_operation =
                    value == "CONFIRMED_BY_INDEPENDENT_EVIDENCE"
                        ? PumpOperationConfirmation::
                              confirmed_by_independent_evidence
                        : PumpOperationConfirmation::unconfirmed;
                saw_pump = true;
            } else {
                return false;
            }
        }

        while (position < response.size() &&
               isspace(static_cast<unsigned char>(response[position]))) {
            ++position;
        }
        if (position < response.size() && response[position] == ',') {
            ++position;
        } else if (position < response.size() &&
                   response[position] == '}') {
            ++position;
            break;
        } else {
            return false;
        }
    }
    while (position < response.size() &&
           isspace(static_cast<unsigned char>(response[position]))) {
        ++position;
    }
    if (!saw_version || !saw_relay || !saw_fault || !saw_pump ||
        position != response.size()) {
        return false;
    }
    status = parsed;
    return true;
}

void acknowledgeGigaStatus(
    GigaStatusState& state,
    RelayCommand command,
    uint32_t elapsed_ms) {
    state.status = CommunicationStatus::live;
    state.relay_command = command;
    state.has_acknowledged_status = true;
    state.last_valid_response_ms = elapsed_ms;
}

CommunicationStatus refreshGigaStatus(
    GigaStatusState& state,
    uint32_t elapsed_ms) {
    if (!state.has_acknowledged_status) {
        state.status = CommunicationStatus::unknown;
        return state.status;
    }

    if (elapsed_ms - state.last_valid_response_ms >= 5000) {
        state.status = CommunicationStatus::stale;
    } else {
        state.status = CommunicationStatus::live;
    }
    return state.status;
}

uint32_t reconnectBackoffMs(uint8_t consecutive_failures) {
    if (consecutive_failures == 0) {
        return 1000;
    }

    uint32_t delay = 1000;
    for (uint8_t attempt = 1;
         attempt < consecutive_failures && delay < 5000;
         ++attempt) {
        delay *= 2;
    }
    return delay > 5000 ? 5000 : delay;
}

RetainedScheduleSlot makeRetainedScheduleSlot(
    uint32_t sequence,
    const ScheduleRequest& schedule) {
    RetainedScheduleSlot slot = {sequence, retained_schedule_format_version,
                                 schedule, 0, true};
    uint32_t checksum = 2166136261u;
    const uint32_t values[] = {
        sequence,
        retained_schedule_format_version,
        schedule.weekday,
        schedule.start_minute,
        schedule.end_minute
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

bool recoverRetainedSchedule(
    const RetainedScheduleSlot slots[2],
    ScheduleState& schedule) {
    int newest_index = -1;
    uint32_t newest_sequence = 0;
    for (uint8_t index = 0; index < 2; ++index) {
        const RetainedScheduleSlot& slot = slots[index];
        const RetainedScheduleSlot calculated =
            makeRetainedScheduleSlot(slot.sequence, slot.schedule);
        if (!slot.occupied ||
            slot.format_version != retained_schedule_format_version ||
            slot.checksum != calculated.checksum ||
            slot.schedule.weekday > 6 ||
            slot.schedule.start_minute >= slot.schedule.end_minute ||
            slot.schedule.end_minute > 1440) {
            continue;
        }
        if (newest_index < 0 || slot.sequence > newest_sequence) {
            newest_index = index;
            newest_sequence = slot.sequence;
        }
    }
    if (newest_index < 0) {
        schedule = ScheduleState();
        return false;
    }
    schedule.configured = true;
    schedule.accepted_request = slots[newest_index].schedule;
    return true;
}

namespace {

bool isValidCalendarDate(const CalendarClock& clock) {
    if (clock.year < 2026 || clock.year > 2100 ||
        clock.month == 0 || clock.month > 12 ||
        clock.day == 0 || clock.weekday > 6 ||
        clock.minute_of_day >= 1440) {
        return false;
    }
    const uint8_t month_lengths[] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    uint8_t days = month_lengths[clock.month - 1];
    if (clock.month == 2 &&
        (clock.year % 400 == 0 ||
         (clock.year % 4 == 0 && clock.year % 100 != 0))) {
        days = 29;
    }
    return clock.day <= days;
}

bool clockRegressesFrom(const CalendarClock& clock,
                        const TrustedClockState& trusted) {
    if (trusted.owner_confirmed) {
        return false;
    }
    if (clock.year != trusted.year) {
        return clock.year < trusted.year;
    }
    if (clock.month != trusted.month) {
        return clock.month < trusted.month;
    }
    if (clock.day != trusted.day) {
        return clock.day < trusted.day;
    }
    return clock.minute_of_day < trusted.minute_of_day;
}

}

ClockTrustStatus validateClockTrust(
    const CalendarClock& clock,
    const TrustedClockState& trusted,
    bool owner_confirmed) {
    if (!isValidCalendarDate(clock)) {
        return ClockTrustStatus::invalid_calendar;
    }
    if (owner_confirmed) {
        return ClockTrustStatus::trusted;
    }
    if (clockRegressesFrom(clock, trusted)) {
        return ClockTrustStatus::regressed;
    }
    return ClockTrustStatus::trusted;
}

}
