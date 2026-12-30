#include "Control.h"

#include <cctype>
#include <cstdio>
#include <string>

namespace water_pump {

namespace {

bool isValidCalendarDate(const CalendarClock& clock);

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

bool isValidPeriod(const SchedulePeriod& period) {
    return period.start_minute < 1440 &&
           period.end_minute <= 1440 &&
           period.start_minute != period.end_minute &&
           !(period.start_minute == 0 && period.end_minute == 1440);
}

bool isValidSchedule(const ScheduleState& schedule) {
    if (schedule.configured > 1) {
        return false;
    }
    for (uint8_t weekday = 0; weekday < 7; ++weekday) {
        const ScheduleDay& day = schedule.weekdays[weekday];
        if (day.period_count > max_periods_per_weekday) {
            return false;
        }
        for (uint8_t index = 0; index < day.period_count; ++index) {
            if (!isValidPeriod(day.periods[index])) {
                return false;
            }
            for (uint8_t other = 0; other < index; ++other) {
                if (day.periods[index].start_minute ==
                        day.periods[other].start_minute &&
                    day.periods[index].end_minute ==
                        day.periods[other].end_minute) {
                    return false;
                }
            }
        }
    }
    return true;
}

bool isPeriodActive(
    const SchedulePeriod& period,
    uint8_t start_weekday,
    uint8_t weekday,
    uint16_t minute_of_day) {
    if (period.end_minute > period.start_minute) {
        return weekday == start_weekday &&
               minute_of_day >= period.start_minute &&
               minute_of_day < period.end_minute;
    }
    const uint8_t end_weekday =
        static_cast<uint8_t>((start_weekday + 1) % 7);
    return (weekday == start_weekday &&
            minute_of_day >= period.start_minute) ||
           (weekday == end_weekday &&
            minute_of_day < period.end_minute);
}

bool isScheduleActive(
    const ScheduleState& schedule,
    uint8_t weekday,
    uint16_t minute_of_day) {
    for (uint8_t start_day = 0; start_day < 7; ++start_day) {
        const ScheduleDay& day = schedule.weekdays[start_day];
        for (uint8_t index = 0; index < day.period_count; ++index) {
            if (isPeriodActive(
                    day.periods[index], start_day, weekday, minute_of_day)) {
                return true;
            }
        }
    }
    return false;
}

Decision makeDecision(
    DecisionStatus status,
    RelayCommand command,
    SwitchingFaultStatus switching_fault = SwitchingFaultStatus::none) {
    Decision decision = {
        status,
        command,
        PumpOperationConfirmation::unconfirmed,
        switching_fault
    };
    return decision;
}

Decision failOff(
    DecisionStatus status,
    SwitchingFaultStatus switching_fault = SwitchingFaultStatus::none) {
    return makeDecision(status, RelayCommand::off, switching_fault);
}

}

ScheduleState::ScheduleState()
    : configured(false), weekdays{} {}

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

    if (request.period_count > max_periods_per_weekday) {
        return ScheduleRequestStatus::rejected_too_many_periods;
    }

    ScheduleDay replacement = {};
    for (uint8_t index = 0; index < request.period_count; ++index) {
        const SchedulePeriod& period = request.periods[index];
        if (!isValidPeriod(period)) {
            return ScheduleRequestStatus::rejected_invalid_interval;
        }
        bool duplicate = false;
        for (uint8_t previous = 0;
             previous < replacement.period_count;
             ++previous) {
            if (replacement.periods[previous].start_minute ==
                    period.start_minute &&
                replacement.periods[previous].end_minute ==
                    period.end_minute) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            replacement.periods[replacement.period_count++] = period;
        }
    }
    for (uint8_t index = 1; index < replacement.period_count; ++index) {
        const SchedulePeriod period = replacement.periods[index];
        uint8_t position = index;
        while (position > 0 &&
               (replacement.periods[position - 1].start_minute >
                    period.start_minute ||
                (replacement.periods[position - 1].start_minute ==
                     period.start_minute &&
                 replacement.periods[position - 1].end_minute >
                     period.end_minute))) {
            replacement.periods[position] = replacement.periods[position - 1];
            --position;
        }
        replacement.periods[position] = period;
    }

    state.weekdays[request.weekday] = replacement;
    state.configured = true;
    return ScheduleRequestStatus::accepted;
}

ScheduleRequestStatus copyScheduleWeekdays(
    ScheduleState& state,
    uint8_t source_weekday,
    const uint8_t* target_weekdays,
    uint8_t target_count) {
    if (source_weekday > 6) {
        return ScheduleRequestStatus::rejected_invalid_weekday;
    }
    if (target_weekdays == nullptr ||
        target_count == 0 ||
        target_count > 7) {
        return ScheduleRequestStatus::rejected_invalid_targets;
    }
    for (uint8_t index = 0; index < target_count; ++index) {
        if (target_weekdays[index] > 6) {
            return ScheduleRequestStatus::rejected_invalid_weekday;
        }
    }

    ScheduleState replacement = state;
    for (uint8_t index = 0; index < target_count; ++index) {
        replacement.weekdays[target_weekdays[index]] =
            state.weekdays[source_weekday];
    }
    replacement.configured = true;
    state = replacement;
    return ScheduleRequestStatus::accepted;
}

Decision evaluate(const DecisionContext& context) {
    if (context.bypass_status == MaintenanceBypassStatus::active ||
        context.bypass_status ==
            MaintenanceBypassStatus::removal_pending_ack) {
        return makeDecision(DecisionStatus::ready,
                            context.last_relay_command,
                            context.switching_fault);
    }

    if (!context.persisted_state_available) {
        return failOff(
            DecisionStatus::persisted_state_unavailable,
            context.switching_fault);
    }

    if (context.clock.status != ClockStatus::valid) {
        return failOff(DecisionStatus::clock_unavailable,
                       context.switching_fault);
    }

    if (context.clock.weekday > 6 || context.clock.minute_of_day >= 1440) {
        return failOff(DecisionStatus::invalid_clock,
                       context.switching_fault);
    }

    if (context.schedule.configured &&
        !isValidSchedule(context.schedule)) {
        return failOff(DecisionStatus::invalid_persisted_schedule,
                       context.switching_fault);
    }

    if (context.switching_fault == SwitchingFaultStatus::active) {
        return makeDecision(
            DecisionStatus::ready,
            context.last_relay_command,
            context.switching_fault);
    }

    if (context.override_mode == OverrideMode::force_off) {
        return makeDecision(
            DecisionStatus::ready, RelayCommand::off,
            context.switching_fault);
    }

    if (context.override_mode == OverrideMode::force_on) {
        return makeDecision(
            DecisionStatus::ready, RelayCommand::on,
            context.switching_fault);
    }

    if (!context.schedule.configured) {
        return makeDecision(
            DecisionStatus::ready, RelayCommand::off,
            context.switching_fault);
    }

    return makeDecision(
        DecisionStatus::ready,
        isScheduleActive(
            context.schedule,
            context.clock.weekday,
            context.clock.minute_of_day)
            ? RelayCommand::on
            : RelayCommand::off,
        context.switching_fault);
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
    bool saw_current_present = false;
    bool saw_current_year = false;
    bool saw_current_month = false;
    bool saw_current_day = false;
    bool saw_current_weekday = false;
    bool saw_current_minute = false;
    bool saw_override_type = false;
    bool saw_override_mode = false;
    bool saw_override_year = false;
    bool saw_override_month = false;
    bool saw_override_day = false;
    bool saw_override_minute = false;
    bool saw_bypass_status = false;
    bool saw_switching_fault = false;
    StatusSnapshot parsed = {
        RelayCommand::off,
        RecoveryFaultStatus::none,
        PumpOperationConfirmation::unconfirmed,
        ClockDisplayStatus::untrusted,
        MaintenanceBypassStatus::none,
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
        } else if (key == "current_present" ||
                   key == "current_year" ||
                   key == "current_month" ||
                   key == "current_day" ||
                   key == "current_weekday" ||
                   key == "current_minute" ||
                   key == "override_year" ||
                   key == "override_month" ||
                   key == "override_day" ||
                   key == "override_minute" ||
                   key == "next_year" ||
                   key == "next_month" ||
                   key == "next_day" ||
                   key == "next_weekday" ||
                   key == "next_minute") {
            if (key == "current_present") {
                if (saw_current_present) {
                    return false;
                }
                if (response.compare(position, 4, "true") == 0) {
                    parsed.has_current_clock = true;
                    position += 4;
                } else if (response.compare(position, 5, "false") == 0) {
                    parsed.has_current_clock = false;
                    position += 5;
                } else {
                    return false;
                }
                saw_current_present = true;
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
                continue;
            }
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
            if (key == "current_year") {
                parsed.current_clock.year = static_cast<uint16_t>(value);
                saw_current_year = true;
            } else if (key == "current_month") {
                parsed.current_clock.month = static_cast<uint8_t>(value);
                saw_current_month = true;
            } else if (key == "current_day") {
                parsed.current_clock.day = static_cast<uint8_t>(value);
                saw_current_day = true;
            } else if (key == "current_weekday") {
                parsed.current_clock.weekday = static_cast<uint8_t>(value);
                saw_current_weekday = true;
            } else if (key == "current_minute") {
                parsed.current_clock.minute_of_day =
                    static_cast<uint16_t>(value);
                saw_current_minute = true;
            } else if (key == "override_year") {
                parsed.override_end.year = static_cast<uint16_t>(value);
                saw_override_year = true;
            } else if (key == "override_month") {
                parsed.override_end.month = static_cast<uint8_t>(value);
                saw_override_month = true;
            } else if (key == "override_day") {
                parsed.override_end.day = static_cast<uint8_t>(value);
                saw_override_day = true;
            } else if (key == "override_minute") {
                parsed.override_end.minute_of_day =
                    static_cast<uint16_t>(value);
                saw_override_minute = true;
            } else if (key == "next_year") {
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
            if (key == "override_type") {
                if (saw_override_type) {
                    return false;
                }
                if (value == "NONE") {
                    parsed.override_type = ManualOverrideType::none;
                } else if (value == "DURATION") {
                    parsed.override_type = ManualOverrideType::duration;
                } else if (value == "END_TIME") {
                    parsed.override_type = ManualOverrideType::end_time;
                } else {
                    return false;
                }
                saw_override_type = true;
            } else if (key == "override_mode") {
                if (saw_override_mode) {
                    return false;
                }
                if (value == "NONE") {
                    parsed.override_mode = OverrideMode::none;
                } else if (value == "OFF") {
                    parsed.override_mode = OverrideMode::force_off;
                } else if (value == "ON") {
                    parsed.override_mode = OverrideMode::force_on;
                } else {
                    return false;
                }
                saw_override_mode = true;
            } else if (key == "bypass_status" ||
                       key == "maintenance_bypass") {
                if (saw_bypass_status) {
                    return false;
                }
                if (value == "NONE") {
                    parsed.bypass_status = MaintenanceBypassStatus::none;
                } else if (value == "ACTIVE") {
                    parsed.bypass_status = MaintenanceBypassStatus::active;
                } else if (value == "REMOVAL_PENDING_ACK" ||
                           value == "REMOVAL_PENDING") {
                    parsed.bypass_status =
                        MaintenanceBypassStatus::removal_pending_ack;
                } else {
                    return false;
                }
                saw_bypass_status = true;
            } else if (key == "relay_command") {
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
            } else if (key == "switching_fault") {
                if (saw_switching_fault ||
                    (value != "NONE" && value != "ACTIVE")) {
                    return false;
                }
                parsed.switching_fault =
                    value == "ACTIVE"
                        ? SwitchingFaultStatus::active
                        : SwitchingFaultStatus::none;
                saw_switching_fault = true;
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
    if (saw_current_present !=
        (saw_current_year && saw_current_month && saw_current_day &&
         saw_current_weekday && saw_current_minute)) {
        return false;
    }
    if (parsed.has_current_clock &&
        !isValidCalendarDate(parsed.current_clock)) {
        return false;
    }
    if (saw_override_type != saw_override_mode) {
        return false;
    }
    if (parsed.override_type == ManualOverrideType::none) {
        if (parsed.override_mode != OverrideMode::none ||
            saw_override_year || saw_override_month ||
            saw_override_day || saw_override_minute) {
            return false;
        }
    } else if (parsed.override_mode == OverrideMode::none ||
               !saw_override_year || !saw_override_month ||
               !saw_override_day || !saw_override_minute ||
               !isValidCalendarDate(parsed.override_end)) {
        return false;
    }
    status = parsed;
    return true;
}

const char* requestRejectionReasonToken(RequestRejectionReason reason) {
    switch (reason) {
        case RequestRejectionReason::invalid_request:
            return "invalid_request";
        case RequestRejectionReason::invalid_schedule:
            return "invalid_schedule";
        case RequestRejectionReason::too_many_periods:
            return "too_many_periods";
        case RequestRejectionReason::invalid_targets:
            return "invalid_targets";
        case RequestRejectionReason::storage_unavailable:
            return "storage_unavailable";
        case RequestRejectionReason::clock_changed:
            return "clock_changed";
        case RequestRejectionReason::override_unavailable:
            return "override_unavailable";
        case RequestRejectionReason::preview_mismatch:
            return "preview_mismatch";
        case RequestRejectionReason::invalid_override:
            return "invalid_override";
        default:
            return "unknown";
    }
}

namespace {

bool parseRequestAcknowledgement(
    const char* frame,
    uint16_t length,
    const char* type,
    ScheduleRequestResult& result,
    RequestRejectionReason* reason) {
    if (frame == nullptr || length == 0) {
        return false;
    }
    std::string response(frame, length);
    while (!response.empty() &&
           (response.back() == '\n' || response.back() == '\r')) {
        response.pop_back();
    }
    const std::string prefix =
        std::string("{\"v\":2,\"type\":\"") + type +
        "\",\"result\":\"";
    if (response == prefix + "APPLIED\"}") {
        result = ScheduleRequestResult::applied;
        if (reason != nullptr) {
            *reason = RequestRejectionReason::none;
        }
        return true;
    }
    if (response == prefix + "REJECTED\"}") {
        result = ScheduleRequestResult::rejected;
        if (reason != nullptr) {
            *reason = RequestRejectionReason::unknown;
        }
        return true;
    }
    const RequestRejectionReason reasons[] = {
        RequestRejectionReason::invalid_request,
        RequestRejectionReason::invalid_schedule,
        RequestRejectionReason::too_many_periods,
        RequestRejectionReason::invalid_targets,
        RequestRejectionReason::storage_unavailable,
        RequestRejectionReason::clock_changed,
        RequestRejectionReason::override_unavailable,
        RequestRejectionReason::preview_mismatch,
        RequestRejectionReason::invalid_override
    };
    for (size_t index = 0; index < sizeof(reasons) / sizeof(reasons[0]); ++index) {
        const RequestRejectionReason candidate = reasons[index];
        if (response == prefix + "REJECTED\",\"reason\":\"" +
                            requestRejectionReasonToken(candidate) + "\"}") {
            result = ScheduleRequestResult::rejected;
            if (reason != nullptr) {
                *reason = candidate;
            }
            return true;
        }
    }
    return false;
}

}

bool parseManualOverrideAckV2(
    const char* frame,
    uint16_t length,
    ScheduleRequestResult& result,
    RequestRejectionReason* reason) {
    return parseRequestAcknowledgement(
        frame, length, "override_ack", result, reason);
}

bool parseManualOverridePreviewV2(
    const char* frame,
    uint16_t length,
    OverridePreviewResult& result,
    CalendarClock& end) {
    if (frame == nullptr || length == 0) {
        return false;
    }
    std::string response(frame, length);
    while (!response.empty() &&
           (response.back() == '\n' || response.back() == '\r')) {
        response.pop_back();
    }
    if (response ==
        "{\"v\":2,\"type\":\"override_preview\",\"result\":\"REJECTED\"}") {
        result = OverridePreviewResult::rejected;
        return true;
    }
    unsigned int year = 0;
    unsigned int month = 0;
    unsigned int day = 0;
    unsigned int weekday = 0;
    unsigned int minute = 0;
    int consumed = 0;
    if (sscanf(
            response.c_str(),
            "{\"v\":2,\"type\":\"override_preview\",\"result\":\"READY\","
            "\"end_year\":%u,\"end_month\":%u,\"end_day\":%u,"
            "\"end_weekday\":%u,\"end_minute\":%u}%n",
            &year, &month, &day, &weekday, &minute, &consumed) != 5 ||
        consumed != static_cast<int>(response.size())) {
        return false;
    }
    if (year > UINT16_MAX || month > UINT8_MAX ||
        day > UINT8_MAX || weekday > UINT8_MAX ||
        minute >= 1440) {
        return false;
    }
    const CalendarClock parsed = {
        static_cast<uint16_t>(year),
        static_cast<uint8_t>(month),
        static_cast<uint8_t>(day),
        static_cast<uint8_t>(weekday),
        static_cast<uint16_t>(minute)
    };
    if (!isValidCalendarDate(parsed)) {
        return false;
    }
    end = parsed;
    result = OverridePreviewResult::ready;
    return true;
}

void addLocalMinutes(CalendarClock& clock, uint16_t minutes) {
    const uint32_t total =
        static_cast<uint32_t>(clock.minute_of_day) + minutes;
    const uint8_t days = static_cast<uint8_t>(total / 1440);
    advanceLocalCalendar(clock, days);
    clock.minute_of_day = total % 1440;
}

bool resolveNextLocalOccurrence(
    const CalendarClock& now,
    uint16_t minute_of_day,
    CalendarClock& end) {
    if (!isValidCalendarDate(now) || minute_of_day >= 1440) {
        return false;
    }
    end = now;
    if (minute_of_day <= now.minute_of_day) {
        advanceLocalCalendar(end, 1);
        if (end.year > 2100) {
            return false;
        }
    }
    end.minute_of_day = minute_of_day;
    return true;
}

bool setDurationOverride(
    ManualOverrideState& state,
    OverrideMode mode,
    uint16_t minutes,
    uint32_t elapsed_ms,
    const CalendarClock& now) {
    if ((mode != OverrideMode::force_on &&
         mode != OverrideMode::force_off) ||
        minutes < 5 || minutes > 1440 || minutes % 5 != 0 ||
        !isValidCalendarDate(now)) {
        return false;
    }
    ManualOverrideState replacement = {
        true,
        mode,
        ManualOverrideType::duration,
        elapsed_ms,
        static_cast<uint32_t>(minutes) * 60u * 1000u,
        now
    };
    addLocalMinutes(replacement.end, minutes);
    if (replacement.end.year > 2100) {
        return false;
    }
    state = replacement;
    return true;
}

bool setEndTimeOverride(
    ManualOverrideState& state,
    OverrideMode mode,
    uint16_t minute_of_day,
    const CalendarClock& now) {
    if (mode != OverrideMode::force_on &&
        mode != OverrideMode::force_off) {
        return false;
    }
    CalendarClock end = {};
    if (!resolveNextLocalOccurrence(now, minute_of_day, end)) {
        return false;
    }
    state = {
        true,
        mode,
        ManualOverrideType::end_time,
        0,
        0,
        end
    };
    return true;
}

bool refreshManualOverride(
    ManualOverrideState& state,
    uint32_t elapsed_ms,
    const CalendarClock& now) {
    if (!state.active) {
        return false;
    }
    bool expired = false;
    if (state.type == ManualOverrideType::duration) {
        expired =
            elapsed_ms - state.started_elapsed_ms >= state.duration_ms;
    } else if (state.type == ManualOverrideType::end_time &&
               isValidCalendarDate(now)) {
        expired = now.year > state.end.year ||
            (now.year == state.end.year && now.month > state.end.month) ||
            (now.year == state.end.year && now.month == state.end.month &&
             now.day > state.end.day) ||
            (now.year == state.end.year && now.month == state.end.month &&
             now.day == state.end.day &&
             now.minute_of_day >= state.end.minute_of_day);
    }
    if (expired) {
        state = {};
    }
    return expired;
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

bool parseScheduleRequestAckV2(
    const char* frame,
    uint16_t length,
    ScheduleRequestResult& result,
    RequestRejectionReason* reason) {
    return parseRequestAcknowledgement(
        frame, length, "schedule_ack", result, reason);
}

bool parseScheduleDayResponseV2(
    const char* frame,
    uint16_t length,
    ScheduleRequest& request,
    bool& configured) {
    if (frame == nullptr || length == 0) {
        return false;
    }
    const std::string input(frame, length);
    const std::string prefix =
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":";
    if (input.compare(0, prefix.size(), prefix) != 0) {
        return false;
    }
    size_t pos = prefix.size();
    if (pos >= input.size() || input[pos] < '0' || input[pos] > '6') {
        return false;
    }
    ScheduleRequest parsed = {};
    parsed.weekday = static_cast<uint8_t>(input[pos++] - '0');
    const std::string config_prefix = ",\"configured\":";
    if (input.compare(pos, config_prefix.size(), config_prefix) != 0) {
        return false;
    }
    pos += config_prefix.size();
    bool parsed_configured = false;
    if (input.compare(pos, 4, "true") == 0) {
        parsed_configured = true;
        pos += 4;
    } else if (input.compare(pos, 5, "false") == 0) {
        pos += 5;
    } else {
        return false;
    }
    const std::string periods_prefix = ",\"periods\":[";
    if (input.compare(pos, periods_prefix.size(), periods_prefix) != 0) {
        return false;
    }
    pos += periods_prefix.size();
    while (pos < input.size() && input[pos] != ']') {
        if (parsed.period_count == max_periods_per_weekday ||
            (parsed.period_count != 0 &&
             (pos >= input.size() || input[pos++] != ',')) ||
            pos + 17 > input.size() ||
            input[pos] != '[' || input[pos + 1] != '"' ||
            input[pos + 4] != ':' || input[pos + 7] != '"' ||
            input[pos + 8] != ',' || input[pos + 9] != '"' ||
            input[pos + 12] != ':' || input[pos + 15] != '"' ||
            input[pos + 16] != ']') {
            return false;
        }
        const uint8_t offsets[] = {2, 3, 5, 6, 10, 11, 13, 14};
        for (uint8_t offset : offsets) {
            if (input[pos + offset] < '0' || input[pos + offset] > '9') {
                return false;
            }
        }
        const unsigned int start_hour =
            (input[pos + 2] - '0') * 10 + input[pos + 3] - '0';
        const unsigned int start_min =
            (input[pos + 5] - '0') * 10 + input[pos + 6] - '0';
        const unsigned int end_hour =
            (input[pos + 10] - '0') * 10 + input[pos + 11] - '0';
        const unsigned int end_min =
            (input[pos + 13] - '0') * 10 + input[pos + 14] - '0';
        if (start_hour > 23 || start_min > 59 || end_hour > 24 ||
            end_min > 59 || (end_hour == 24 && end_min != 0)) {
            return false;
        }
        parsed.periods[parsed.period_count++] = {
            static_cast<uint16_t>(start_hour * 60 + start_min),
            static_cast<uint16_t>(end_hour * 60 + end_min)
        };
        pos += 17;
    }
    if (input.compare(pos, std::string::npos, "]}") != 0 ||
        (!parsed_configured && parsed.period_count != 0)) {
        return false;
    }
    ScheduleState validated;
    if (submitScheduleRequest(validated, parsed) != ScheduleRequestStatus::accepted ||
        validated.weekdays[parsed.weekday].period_count != parsed.period_count) {
        return false;
    }
    request = parsed;
    configured = parsed_configured;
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
    const ScheduleState& schedule) {
    RetainedScheduleSlot slot = {sequence, retained_schedule_format_version,
                                 schedule, 0, true};
    uint32_t checksum = 2166136261u;
    const auto checksumValue = [&checksum](uint32_t value) {
        for (uint8_t byte = 0; byte < 4; ++byte) {
            checksum ^= (value >> (byte * 8)) & 0xff;
            checksum *= 16777619u;
        }
    };
    checksumValue(sequence);
    checksumValue(retained_schedule_format_version);
    checksumValue(schedule.configured);
    for (uint8_t weekday = 0; weekday < 7; ++weekday) {
        const ScheduleDay& day = schedule.weekdays[weekday];
        checksumValue(day.period_count);
        for (uint8_t index = 0;
             index < day.period_count &&
             index < max_periods_per_weekday;
             ++index) {
            checksumValue(day.periods[index].start_minute);
            checksumValue(day.periods[index].end_minute);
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
        if (slot.occupied != 1 ||
            slot.format_version != retained_schedule_format_version ||
            slot.checksum != calculated.checksum ||
            slot.schedule.configured != 1 ||
            !isValidSchedule(slot.schedule)) {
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
    schedule = slots[newest_index].schedule;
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
        !isValidSchedule(schedule)) {
        return next;
    }

    const uint16_t week_minute =
        static_cast<uint16_t>(clock.weekday * 1440 + clock.minute_of_day);
    const uint16_t week_length = 7 * 1440;
    uint16_t best_delta = week_length + 1;
    RelayCommand best_command = RelayCommand::off;

    for (uint8_t weekday = 0; weekday < 7; ++weekday) {
        const ScheduleDay& day = schedule.weekdays[weekday];
        for (uint8_t index = 0; index < day.period_count; ++index) {
            const SchedulePeriod& period = day.periods[index];
            uint16_t boundaries[2] = {
                static_cast<uint16_t>(weekday * 1440 + period.start_minute),
                static_cast<uint16_t>(
                    weekday * 1440 +
                    (period.end_minute < period.start_minute
                         ? period.end_minute + 1440
                         : period.end_minute))
            };
            for (uint8_t boundary_index = 0;
                 boundary_index < 2;
                 ++boundary_index) {
                const uint16_t boundary =
                    static_cast<uint16_t>(boundaries[boundary_index] % week_length);
                uint16_t delta = static_cast<uint16_t>(
                    (boundary + week_length - week_minute) % week_length);
                if (delta == 0) {
                    delta = week_length;
                }
                if (delta >= best_delta) {
                    continue;
                }
                const uint16_t before = static_cast<uint16_t>(
                    (boundary + week_length - 1) % week_length);
                const bool active_before = isScheduleActive(
                    schedule, before / 1440, before % 1440);
                const bool active_at = isScheduleActive(
                    schedule, boundary / 1440, boundary % 1440);
                if (active_before != active_at) {
                    best_delta = delta;
                    best_command = active_at
                        ? RelayCommand::on
                        : RelayCommand::off;
                }
            }
        }
    }

    if (best_delta > week_length) {
        return next;
    }
    CalendarClock transition = clock;
    const uint16_t transition_minute =
        static_cast<uint16_t>(clock.minute_of_day + best_delta);
    const uint8_t days =
        static_cast<uint8_t>(transition_minute / 1440);
    advanceLocalCalendar(transition, days);
    transition.minute_of_day = transition_minute % 1440;
    next.has_transition = true;
    next.clock = transition;
    next.relay_command = best_command;
    return next;
}

}
