#include "Control.h"

namespace water_pump {

namespace {

bool isValidScheduleRequest(const ScheduleRequest& request) {
    return request.weekday <= 6 &&
           request.start_minute < request.end_minute &&
           request.end_minute <= 1440;
}

Decision failOff(DecisionStatus status) {
    Decision decision = {status, RelayCommand::off};
    return decision;
}

}

ScheduleState::ScheduleState()
    : configured(false), accepted_request{0, 0, 0} {}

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
        Decision decision = {DecisionStatus::ready, RelayCommand::off};
        return decision;
    }

    if (context.override_mode == OverrideMode::force_on) {
        Decision decision = {DecisionStatus::ready, RelayCommand::on};
        return decision;
    }

    if (!context.schedule.configured) {
        Decision decision = {DecisionStatus::ready, RelayCommand::off};
        return decision;
    }

    const ScheduleRequest& schedule = context.schedule.accepted_request;
    const bool active =
        context.clock.weekday == schedule.weekday &&
        context.clock.minute_of_day >= schedule.start_minute &&
        context.clock.minute_of_day < schedule.end_minute;

    Decision decision = {
        DecisionStatus::ready,
        active ? RelayCommand::on : RelayCommand::off
    };
    return decision;
}

}
