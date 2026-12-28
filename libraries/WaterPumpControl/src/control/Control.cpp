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

}
