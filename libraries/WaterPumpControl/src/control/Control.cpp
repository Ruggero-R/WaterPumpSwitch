#include "Control.h"

namespace water_pump {

namespace {

uint8_t daysInMonth(uint16_t year, uint8_t month) {
    const uint8_t month_lengths[] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    const bool leap = year % 400 == 0 || (year % 4 == 0 && year % 100 != 0);
    return month_lengths[month - 1] + (month == 2 && leap);
}

int compareLocalMinute(const CalendarClock& left, const CalendarClock& right) {
    if (left.year != right.year) {
        return static_cast<int>(left.year) - right.year;
    }
    if (left.month != right.month) {
        return left.month - right.month;
    }
    if (left.day != right.day) {
        return left.day - right.day;
    }
    return static_cast<int>(left.minute_of_day) - right.minute_of_day;
}

void advanceLocalCalendar(CalendarClock& clock, uint8_t days) {
    for (uint8_t index = 0; index < days; ++index) {
        ++clock.day;
        clock.weekday =
            static_cast<uint8_t>((clock.weekday + 1) % 7);
        if (clock.day > daysInMonth(clock.year, clock.month)) {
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

void addLocalMinutes(CalendarClock& clock, uint16_t minutes) {
    const uint32_t total =
        static_cast<uint32_t>(clock.minute_of_day) + minutes;
    advanceLocalCalendar(clock, static_cast<uint8_t>(total / minutes_per_day));
    clock.minute_of_day = total % minutes_per_day;
}

bool isValidPeriod(const SchedulePeriod& period) {
    return period.start_minute < minutes_per_day &&
           period.end_minute <= minutes_per_day &&
           period.start_minute != period.end_minute &&
           !(period.start_minute == 0 && period.end_minute == minutes_per_day);
}

constexpr uint16_t minutes_per_week = 7 * minutes_per_day;

uint16_t weekMinute(uint8_t weekday, uint16_t minute) {
    return weekday * minutes_per_day + minute;
}

uint16_t periodEnd(const SchedulePeriod& period) {
    return period.end_minute +
           (period.end_minute < period.start_minute ? minutes_per_day : 0);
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

bool isScheduleActive(const ScheduleState& schedule, uint16_t minute) {
    for (uint8_t start_day = 0; start_day < 7; ++start_day) {
        const uint16_t local = (minute + minutes_per_week -
                                weekMinute(start_day, 0)) % minutes_per_week;
        const ScheduleDay& day = schedule.weekdays[start_day];
        for (uint8_t index = 0; index < day.period_count; ++index) {
            const SchedulePeriod& period = day.periods[index];
            if (local >= period.start_minute && local < periodEnd(period)) {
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

bool isValidCalendarDate(const CalendarClock& clock) {
    return clock.year >= first_control_year &&
           clock.year <= last_control_year &&
           clock.month >= 1 && clock.month <= 12 &&
           clock.day >= 1 && clock.day <= daysInMonth(clock.year, clock.month) &&
           clock.weekday <= 6 && clock.minute_of_day < minutes_per_day;
}

uint8_t weekdayOf(uint16_t year, uint8_t month, uint8_t day) {
    const uint8_t offsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (month < 3) {
        --year;
    }
    return (year + year / 4 - year / 100 + year / 400 +
            offsets[month - 1] + day) % 7;
}

bool sameLocalMinute(const CalendarClock& left, const CalendarClock& right) {
    return compareLocalMinute(left, right) == 0;
}

ScheduleState::ScheduleState()
    : configured(false), weekdays{} {}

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

    if (context.clock.weekday > 6 ||
        context.clock.minute_of_day >= minutes_per_day) {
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
            weekMinute(context.clock.weekday, context.clock.minute_of_day))
            ? RelayCommand::on
            : RelayCommand::off,
        context.switching_fault);
}

bool resolveNextLocalOccurrence(
    const CalendarClock& now,
    uint16_t minute_of_day,
    CalendarClock& end) {
    if (!isValidCalendarDate(now) || minute_of_day >= minutes_per_day) {
        return false;
    }
    end = now;
    if (minute_of_day <= now.minute_of_day) {
        advanceLocalCalendar(end, 1);
        if (end.year > last_control_year) {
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
        minutes < 5 || minutes > minutes_per_day || minutes % 5 != 0 ||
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
    if (replacement.end.year > last_control_year) {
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
        expired = compareLocalMinute(now, state.end) >= 0;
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

    if (elapsed_ms - state.last_valid_response_ms >= status_stale_after_ms) {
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
    const CalendarClock baseline = {
        trusted.year, trusted.month, trusted.day, trusted.weekday,
        trusted.minute_of_day
    };
    if (compareLocalMinute(clock, baseline) < 0) {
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

    const uint16_t week_minute = weekMinute(clock.weekday, clock.minute_of_day);
    uint16_t best_delta = minutes_per_week + 1;
    RelayCommand best_command = RelayCommand::off;

    for (uint8_t weekday = 0; weekday < 7; ++weekday) {
        const ScheduleDay& day = schedule.weekdays[weekday];
        for (uint8_t index = 0; index < day.period_count; ++index) {
            const SchedulePeriod& period = day.periods[index];
            const uint16_t boundaries[] = {
                weekMinute(weekday, period.start_minute),
                weekMinute(weekday, periodEnd(period))
            };
            for (uint16_t end : boundaries) {
                const uint16_t boundary =
                    end % minutes_per_week;
                uint16_t delta = static_cast<uint16_t>(
                    (boundary + minutes_per_week - week_minute) % minutes_per_week);
                if (delta == 0) {
                    delta = minutes_per_week;
                }
                if (delta >= best_delta) {
                    continue;
                }
                const uint16_t before = static_cast<uint16_t>(
                    (boundary + minutes_per_week - 1) % minutes_per_week);
                const bool active_before = isScheduleActive(schedule, before);
                const bool active_at = isScheduleActive(schedule, boundary);
                if (active_before != active_at) {
                    best_delta = delta;
                    best_command = active_at
                        ? RelayCommand::on
                        : RelayCommand::off;
                }
            }
        }
    }

    if (best_delta > minutes_per_week) {
        return next;
    }
    CalendarClock transition = clock;
    addLocalMinutes(transition, best_delta);
    next.has_transition = true;
    next.clock = transition;
    next.relay_command = best_command;
    return next;
}

}
