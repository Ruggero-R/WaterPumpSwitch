#include "Control.h"

#include <cctype>
#include <string>

namespace water_pump {

namespace {

void advanceLocalCalendar(CalendarClock& clock, uint8_t days) {
    for (uint8_t index = 0; index < days; ++index) {
        const uint8_t month_lengths[] = {
            31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
        };
        uint8_t days_in_month = month_lengths[clock.month - 1];
        if (clock.month == 2 &&
            (clock.year % 400 == 0 ||
             (clock.year % 4 == 0 && clock.year % 100 != 0))) {
            days_in_month = 29;
        }
        ++clock.day;
        clock.weekday =
            static_cast<uint8_t>((clock.weekday + 1) % 7);
        if (clock.day > days_in_month) {
            clock.day = 1;
            ++clock.month;
            if (clock.month > 12) {
                clock.month = 1;
                ++clock.year;
            }
        }
    }
    clock.minute_of_day = 0;
}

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

GigaClockCorrectionState::GigaClockCorrectionState()
    : status(ClockCorrectionStatus::unconfirmed),
      sent_elapsed_ms(0) {}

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
    bool saw_clock_status = false;
    bool saw_next_present = false;
    bool saw_next_year = false;
    bool saw_next_month = false;
    bool saw_next_day = false;
    bool saw_next_weekday = false;
    bool saw_next_minute = false;
    bool saw_next_relay = false;
    StatusSnapshot parsed = {
        RelayCommand::off,
        RecoveryFaultStatus::none,
        PumpOperationConfirmation::unconfirmed,
        ClockDisplayStatus::untrusted,
        {false, {0, 0, 0, 0, 0}, RelayCommand::off}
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
        } else if (key == "next_present") {
            if (saw_next_present) {
                return false;
            }
            if (response.compare(position, 4, "true") == 0) {
                parsed.next_transition.has_transition = true;
                position += 4;
            } else if (response.compare(position, 5, "false") == 0) {
                parsed.next_transition.has_transition = false;
                position += 5;
            } else {
                return false;
            }
            saw_next_present = true;
        } else if (key == "next_year" ||
                   key == "next_month" ||
                   key == "next_day" ||
                   key == "next_weekday" ||
                   key == "next_minute") {
            uint32_t value = 0;
            bool saw_digit = false;
            while (position < response.size() &&
                   isdigit(static_cast<unsigned char>(response[position]))) {
                saw_digit = true;
                value = value * 10 +
                    static_cast<uint32_t>(response[position++] - '0');
            }
            if (!saw_digit) {
                return false;
            }
            if (key == "next_year") {
                parsed.next_transition.clock.year =
                    static_cast<uint16_t>(value);
                saw_next_year = true;
            } else if (key == "next_month") {
                parsed.next_transition.clock.month =
                    static_cast<uint8_t>(value);
                saw_next_month = true;
            } else if (key == "next_day") {
                parsed.next_transition.clock.day =
                    static_cast<uint8_t>(value);
                saw_next_day = true;
            } else if (key == "next_weekday") {
                parsed.next_transition.clock.weekday =
                    static_cast<uint8_t>(value);
                saw_next_weekday = true;
            } else {
                parsed.next_transition.clock.minute_of_day =
                    static_cast<uint16_t>(value);
                saw_next_minute = true;
            }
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
            } else if (key == "clock_status") {
                if (saw_clock_status ||
                    (value != "TRUSTED" && value != "UNTRUSTED")) {
                    return false;
                }
                parsed.clock_status =
                    value == "TRUSTED"
                        ? ClockDisplayStatus::trusted
                        : ClockDisplayStatus::untrusted;
                saw_clock_status = true;
            } else if (key == "next_relay") {
                if (value != "ON" && value != "OFF") {
                    return false;
                }
                parsed.next_transition.relay_command =
                    value == "ON" ? RelayCommand::on : RelayCommand::off;
                saw_next_relay = true;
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
        !saw_clock_status || !saw_next_present ||
        position != response.size()) {
        return false;
    }
    if (parsed.next_transition.has_transition &&
        (!saw_next_year || !saw_next_month || !saw_next_day ||
         !saw_next_weekday || !saw_next_minute || !saw_next_relay)) {
        return false;
    }
    if (parsed.next_transition.has_transition) {
        const CalendarClock& next = parsed.next_transition.clock;
        if (next.year < 2026 || next.year > 2100 ||
            next.month == 0 || next.month > 12 ||
            next.day == 0 || next.weekday > 6 ||
            next.minute_of_day >= 1440) {
            return false;
        }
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

bool parseClockCorrectionResponseV2(
    const char* frame,
    uint16_t length,
    ClockCorrectionStatus& result) {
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
    bool saw_type = false;
    bool saw_result = false;
    ClockCorrectionStatus parsed = ClockCorrectionStatus::unconfirmed;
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
        } else if (key == "type") {
            if (saw_type || position >= response.size() ||
                response[position++] != '"') {
                return false;
            }
            const size_t start = position;
            const size_t end = response.find('"', start);
            if (end == std::string::npos ||
                response.substr(start, end - start) != "confirm_time_ack") {
                return false;
            }
            saw_type = true;
            position = end + 1;
        } else if (key == "result") {
            if (saw_result || position >= response.size() ||
                response[position++] != '"') {
                return false;
            }
            const size_t start = position;
            const size_t end = response.find('"', start);
            if (end == std::string::npos) {
                return false;
            }
            const std::string value =
                response.substr(start, end - start);
            if (value == "APPLIED") {
                parsed = ClockCorrectionStatus::applied;
            } else if (value == "REJECTED") {
                parsed = ClockCorrectionStatus::rejected;
            } else {
                return false;
            }
            saw_result = true;
            position = end + 1;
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
    if (!saw_version || !saw_type || !saw_result ||
        position != response.size()) {
        return false;
    }
    result = parsed;
    return true;
}

void submitGigaClockCorrection(
    GigaClockCorrectionState& state,
    uint32_t elapsed_ms) {
    state.status = ClockCorrectionStatus::unconfirmed;
    state.sent_elapsed_ms = elapsed_ms;
}

ClockCorrectionStatus refreshGigaClockCorrection(
    GigaClockCorrectionState& state,
    uint32_t elapsed_ms) {
    if (state.status == ClockCorrectionStatus::unconfirmed &&
        elapsed_ms - state.sent_elapsed_ms >= 5000) {
        state.status = ClockCorrectionStatus::unconfirmed;
    }
    return state.status;
}

void acknowledgeGigaClockCorrection(
    GigaClockCorrectionState& state,
    ClockCorrectionStatus result) {
    state.status = result;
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
    if (!trusted.owner_confirmed && trusted.year == 0) {
        return owner_confirmed
            ? ClockTrustStatus::trusted
            : ClockTrustStatus::regressed;
    }
    if (clockRegressesFrom(clock, trusted)) {
        return ClockTrustStatus::regressed;
    }
    return ClockTrustStatus::trusted;
}

NextScheduleTransition findNextScheduleTransition(
    const ScheduleState& schedule,
    const CalendarClock& clock) {
    NextScheduleTransition next = {
        false,
        {0, 0, 0, 0, 0},
        RelayCommand::off
    };
    if (!schedule.configured ||
        !isValidCalendarDate(clock) ||
        !isValidScheduleRequest(schedule.accepted_request)) {
        return next;
    }

    const ScheduleRequest& request = schedule.accepted_request;
    CalendarClock transition = clock;
    transition.minute_of_day = 0;

    if (clock.weekday == request.weekday) {
        if (clock.minute_of_day < request.start_minute) {
            transition.minute_of_day = request.start_minute;
            next.has_transition = true;
            next.clock = transition;
            next.relay_command = RelayCommand::on;
            return next;
        }
        if (clock.minute_of_day < request.end_minute) {
            if (request.end_minute == 1440) {
                advanceLocalCalendar(transition, 1);
            } else {
                transition.minute_of_day = request.end_minute;
            }
            next.has_transition = true;
            next.clock = transition;
            next.relay_command = RelayCommand::off;
            return next;
        }
    }

    uint8_t days = static_cast<uint8_t>(
        (request.weekday + 7 - clock.weekday) % 7);
    if (days == 0) {
        days = 7;
    }
    advanceLocalCalendar(transition, days);
    transition.minute_of_day = request.start_minute;
    next.has_transition = true;
    next.clock = transition;
    next.relay_command = RelayCommand::on;
    return next;
}

}
