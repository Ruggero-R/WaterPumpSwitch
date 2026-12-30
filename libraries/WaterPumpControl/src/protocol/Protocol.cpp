#include "Protocol.h"
#include "Request.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

namespace water_pump {

namespace {

const struct {
    RequestRejectionReason reason;
    const char* token;
} rejection_reasons[] = {
    {RequestRejectionReason::invalid_request, "invalid_request"},
    {RequestRejectionReason::invalid_schedule, "invalid_schedule"},
    {RequestRejectionReason::too_many_periods, "too_many_periods"},
    {RequestRejectionReason::invalid_targets, "invalid_targets"},
    {RequestRejectionReason::storage_unavailable, "storage_unavailable"},
    {RequestRejectionReason::clock_changed, "clock_changed"},
    {RequestRejectionReason::override_unavailable, "override_unavailable"},
    {RequestRejectionReason::preview_mismatch, "preview_mismatch"},
    {RequestRejectionReason::invalid_override, "invalid_override"}
};

bool tokenEquals(const char* token, size_t length, const char* expected) {
    return length == strlen(expected) && memcmp(token, expected, length) == 0;
}

RequestType requestType(const char* token, size_t length) {
    static const struct {
        const char* name;
        RequestType type;
    } types[] = {
        {"ui", RequestType::ui},
        {"get_status", RequestType::get_status},
        {"get_schedule", RequestType::get_schedule},
        {"schedule_edit", RequestType::schedule_edit},
        {"schedule_copy", RequestType::schedule_copy},
        {"manual_override", RequestType::manual_override},
        {"preview_override", RequestType::preview_override},
        {"cancel_override", RequestType::cancel_override},
        {"confirm_time", RequestType::confirm_time},
        {"maintenance_bypass_feedback", RequestType::bypass_feedback},
        {"bypass_feedback", RequestType::bypass_feedback},
        {"acknowledge_bypass", RequestType::acknowledge_bypass},
        {"bypass_ack", RequestType::acknowledge_bypass},
        {"ack_bypass", RequestType::acknowledge_bypass},
    };
    for (const auto& entry : types) {
        if (tokenEquals(token, length, entry.name))
            return entry.type;
    }
    return RequestType::unknown;
}

bool skipRequestValue(JsonCursor& json, uint8_t array_depth = 0) {
    if (json.take('[')) {
        if (array_depth >= 2)
            return false;
        if (json.take(']'))
            return true;
        do {
            if (!skipRequestValue(json, array_depth + 1))
                return false;
        } while (json.take(','));
        return json.take(']');
    }
    json.skipWhitespace();
    if (json.position < json.length && json.text[json.position] == '"') {
        const char* value;
        size_t length;
        return json.string(value, length);
    }
    uint32_t value;
    return json.number(value) || json.literal("true") || json.literal("false");
}

std::string replyText(const char* frame, uint16_t length) {
    if (!frame || !length)
        return {};
    while (length && (frame[length - 1] == '\r' || frame[length - 1] == '\n'))
        --length;
    return std::string(frame, length);
}

}

RequestType readRequestHeader(JsonCursor& json, uint32_t& version) {
    const char* type;
    size_t length;
    if (!json.take('{') ||
        !json.stringEquals("v") || !json.take(':') || !json.number(version) ||
        !json.take(',') || !json.stringEquals("type") || !json.take(':') ||
        !json.string(type, length)) {
        return RequestType::unknown;
    }
    return requestType(type, length);
}

RequestInspection inspectUnorderedRequest(JsonCursor json) {
    if (!json.take('{'))
        return {};
    RequestInspection result{};
    bool saw_version = false;
    bool saw_type = false;
    bool saw_active = false;
    bool other_fields = false;
    uint32_t version = 0;
    do {
        const char* field;
        size_t length;
        if (!json.string(field, length) || !json.take(':'))
            return {};
        if (tokenEquals(field, length, "v")) {
            if (saw_version || !json.number(version))
                return {};
            saw_version = true;
        } else if (tokenEquals(field, length, "type")) {
            const char* value;
            size_t value_length;
            if (saw_type || !json.string(value, value_length))
                return {};
            result.type = requestType(value, value_length);
            saw_type = true;
        } else if (tokenEquals(field, length, "active")) {
            if (saw_active)
                return {};
            result.bypass_active = json.literal("true");
            if (!result.bypass_active && !json.literal("false"))
                return {};
            saw_active = true;
        } else {
            if (!skipRequestValue(json))
                return {};
            other_fields = true;
        }
    } while (json.take(','));
    if (!json.take('}') || !json.finished())
        return {};
    result.valid_bypass = version == 2 && !other_fields &&
        (result.type == RequestType::bypass_feedback ? saw_active :
         result.type == RequestType::acknowledge_bypass && !saw_active);
    return result;
}

namespace {

class ObjectReader {
public:
    explicit ObjectReader(std::string input) : input_(std::move(input)) {}

    bool valid() const {
        return input_.size() >= 2 && input_.front() == '{' &&
               input_.back() == '}' && input_.find_first_of("\r\n") == std::string::npos;
    }

    bool readKey(std::string& key) {
        return readString(key) && take(':');
    }

    bool readString(std::string& value) {
        if (!take('"'))
            return false;
        const size_t end = input_.find('"', pos_);
        if (end == std::string::npos)
            return false;
        value = input_.substr(pos_, end - pos_);
        pos_ = end + 1;
        return true;
    }

    bool readBool(bool& value) {
        skipWhitespace();
        if (input_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            value = true;
        } else if (input_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            value = false;
        } else {
            return false;
        }
        return true;
    }

    bool readNumber(uint32_t& value) {
        skipWhitespace();
        const size_t start = pos_;
        value = 0;
        while (pos_ < input_.size() &&
               input_[pos_] >= '0' && input_[pos_] <= '9') {
            const unsigned digit = input_[pos_++] - '0';
            if (value > (UINT32_MAX - digit) / 10)
                return false;
            value = value * 10 + digit;
        }
        return pos_ != start;
    }

    bool take(char expected) {
        skipWhitespace();
        if (pos_ == input_.size() || input_[pos_] != expected)
            return false;
        ++pos_;
        return true;
    }

    bool atEnd() const { return pos_ == input_.size(); }

private:
    void skipWhitespace() {
        while (pos_ < input_.size() && isspace(static_cast<unsigned char>(input_[pos_])))
            ++pos_;
    }

    std::string input_;
    size_t pos_ = 1;
};

}

bool sameStatusSnapshot(const StatusSnapshot& a, const StatusSnapshot& b) {
    const auto& next_a = a.next_transition;
    const auto& next_b = b.next_transition;
    return a.relay_command == b.relay_command && a.fault == b.fault &&
           a.pump_operation == b.pump_operation && a.clock_status == b.clock_status &&
           a.bypass_status == b.bypass_status && a.switching_fault == b.switching_fault &&
           a.override_type == b.override_type && a.override_mode == b.override_mode &&
           sameLocalMinute(a.override_end, b.override_end) &&
           a.has_current_clock == b.has_current_clock &&
           (!a.has_current_clock || sameLocalMinute(a.current_clock, b.current_clock)) &&
           next_a.has_transition == next_b.has_transition &&
           (!next_a.has_transition ||
            (sameLocalMinute(next_a.clock, next_b.clock) &&
             next_a.relay_command == next_b.relay_command));
}

bool parseBypassAckV2(const char* frame, uint16_t length) {
    return frame && length == sizeof(bypass_applied_reply) - 1 &&
           memcmp(frame, bypass_applied_reply, length) == 0;
}

bool parseScheduleTime(const char* text, size_t length, uint16_t& minute) {
    if (!text || length != 5 || text[2] != ':')
        return false;
    const uint8_t digits[] = {0, 1, 3, 4};
    for (uint8_t i : digits) {
        if (text[i] < '0' || text[i] > '9')
            return false;
    }
    const unsigned hours = (text[0] - '0') * 10 + text[1] - '0';
    const unsigned minutes = (text[3] - '0') * 10 + text[4] - '0';
    const unsigned total = hours * 60 + minutes;
    if (minutes >= 60 || total > minutes_per_day)
        return false;
    minute = total;
    return true;
}

bool parseStatusResponse(
    const char* frame,
    uint16_t length,
    RelayCommand& command) {
    if (!frame || !length)
        return false;
    if (frame[length - 1] == '\n')
        --length;
    if (length && frame[length - 1] == '\r')
        --length;
    ObjectReader object(std::string(frame, length));
    if (!object.valid())
        return false;
    bool saw_version = false;
    bool saw_command = false;
    RelayCommand parsed = RelayCommand::off;
    do {
        std::string key;
        if (!object.readKey(key))
            return false;
        if (key == "v" && !saw_version) {
            saw_version = object.take('1');
            if (!saw_version)
                return false;
        } else if (key == "relay_command" && !saw_command) {
            std::string value;
            if (!object.readString(value) || (value != "ON" && value != "OFF"))
                return false;
            parsed = value == "ON" ? RelayCommand::on : RelayCommand::off;
            saw_command = true;
        } else {
            return false;
        }
    } while (object.take(','));
    if (!saw_version || !saw_command || !object.take('}') || !object.atEnd())
        return false;
    command = parsed;
    return true;
}

bool parseStatusResponseV2(
    const char* frame,
    uint16_t length,
    StatusSnapshot& status) {
    ObjectReader object(replyText(frame, length));
    if (!object.valid())
        return false;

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
    do {
        std::string key;
        if (!object.readKey(key))
            return false;

        if (key == "v") {
            if (saw_version || !object.take('2'))
                return false;
            saw_version = true;
        } else if (key == "next_present") {
            if (saw_next_present || !object.readBool(parsed.next_transition.has_transition))
                return false;
            saw_next_present = true;
        } else if (key == "current_present") {
            if (saw_current_present || !object.readBool(parsed.has_current_clock))
                return false;
            saw_current_present = true;
        } else if (key.compare(0, 8, "current_") == 0 ||
                   key.compare(0, 5, "next_") == 0 ||
                   (key.compare(0, 9, "override_") == 0 &&
                    key != "override_type" && key != "override_mode")) {
            if (key == "next_relay") {
                std::string value;
                if (saw_next_relay || !object.readString(value) ||
                    (value != "ON" && value != "OFF"))
                    return false;
                parsed.next_transition.relay_command =
                    value == "ON" ? RelayCommand::on : RelayCommand::off;
                saw_next_relay = true;
                continue;
            }
            uint32_t value = 0;
            if (!object.readNumber(value) || value > UINT16_MAX)
                return false;
            if (key == "current_year") {
                if (saw_current_year)
                    return false;
                parsed.current_clock.year = static_cast<uint16_t>(value);
                saw_current_year = true;
            } else if (key == "current_month") {
                if (saw_current_month || value > UINT8_MAX)
                    return false;
                parsed.current_clock.month = static_cast<uint8_t>(value);
                saw_current_month = true;
            } else if (key == "current_day") {
                if (saw_current_day || value > UINT8_MAX)
                    return false;
                parsed.current_clock.day = static_cast<uint8_t>(value);
                saw_current_day = true;
            } else if (key == "current_weekday") {
                if (saw_current_weekday || value > UINT8_MAX)
                    return false;
                parsed.current_clock.weekday = static_cast<uint8_t>(value);
                saw_current_weekday = true;
            } else if (key == "current_minute") {
                if (saw_current_minute)
                    return false;
                parsed.current_clock.minute_of_day =
                    static_cast<uint16_t>(value);
                saw_current_minute = true;
            } else if (key == "override_year") {
                if (saw_override_year)
                    return false;
                parsed.override_end.year = static_cast<uint16_t>(value);
                saw_override_year = true;
            } else if (key == "override_month") {
                if (saw_override_month || value > UINT8_MAX)
                    return false;
                parsed.override_end.month = static_cast<uint8_t>(value);
                saw_override_month = true;
            } else if (key == "override_day") {
                if (saw_override_day || value > UINT8_MAX)
                    return false;
                parsed.override_end.day = static_cast<uint8_t>(value);
                saw_override_day = true;
            } else if (key == "override_minute") {
                if (saw_override_minute)
                    return false;
                parsed.override_end.minute_of_day =
                    static_cast<uint16_t>(value);
                saw_override_minute = true;
            } else if (key == "next_year") {
                if (saw_next_year)
                    return false;
                parsed.next_transition.clock.year =
                    static_cast<uint16_t>(value);
                saw_next_year = true;
            } else if (key == "next_month") {
                if (saw_next_month || value > UINT8_MAX)
                    return false;
                parsed.next_transition.clock.month =
                    static_cast<uint8_t>(value);
                saw_next_month = true;
            } else if (key == "next_day") {
                if (saw_next_day || value > UINT8_MAX)
                    return false;
                parsed.next_transition.clock.day =
                    static_cast<uint8_t>(value);
                saw_next_day = true;
            } else if (key == "next_weekday") {
                if (saw_next_weekday || value > UINT8_MAX)
                    return false;
                parsed.next_transition.clock.weekday =
                    static_cast<uint8_t>(value);
                saw_next_weekday = true;
            } else if (key == "next_minute" && !saw_next_minute) {
                parsed.next_transition.clock.minute_of_day =
                    static_cast<uint16_t>(value);
                saw_next_minute = true;
            } else {
                return false;
            }
        } else {
            std::string value;
            if (!object.readString(value))
                return false;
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
            } else {
                return false;
            }
        }
    } while (object.take(','));
    if (!saw_version || !saw_relay || !saw_fault || !saw_pump ||
        !saw_clock_status || !saw_next_present || !object.take('}') || !object.atEnd()) {
        return false;
    }
    if (parsed.next_transition.has_transition &&
        (!saw_next_year || !saw_next_month || !saw_next_day ||
         !saw_next_weekday || !saw_next_minute || !saw_next_relay)) {
        return false;
    }
    if (parsed.next_transition.has_transition) {
        const CalendarClock& next = parsed.next_transition.clock;
        if (!isValidCalendarDate(next)) {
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
    for (const auto& entry : rejection_reasons) {
        if (entry.reason == reason)
            return entry.token;
    }
    return "unknown";
}

namespace {

bool parseRequestAcknowledgement(
    const char* frame,
    uint16_t length,
    const char* type,
    ScheduleRequestResult& result,
    RequestRejectionReason* reason) {
    const std::string response = replyText(frame, length);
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
    for (const auto& entry : rejection_reasons) {
        if (response == prefix + "REJECTED\",\"reason\":\"" +
                            entry.token + "\"}") {
            result = ScheduleRequestResult::rejected;
            if (reason != nullptr) {
                *reason = entry.reason;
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
    const std::string response = replyText(frame, length);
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
        minute >= minutes_per_day) {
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

bool parseClockCorrectionResponseV2(
    const char* frame,
    uint16_t length,
    ClockCorrectionStatus& result) {
    ObjectReader object(replyText(frame, length));
    if (!object.valid())
        return false;
    bool saw_version = false;
    bool saw_type = false;
    auto parsed = ClockCorrectionStatus::unconfirmed;
    do {
        std::string key;
        if (!object.readKey(key))
            return false;
        if (key == "v" && !saw_version) {
            saw_version = object.take('2');
            if (!saw_version)
                return false;
        } else if (key == "type" && !saw_type) {
            std::string type;
            if (!object.readString(type) || type != "confirm_time_ack")
                return false;
            saw_type = true;
        } else if (key == "result" && parsed == ClockCorrectionStatus::unconfirmed) {
            std::string value;
            if (!object.readString(value) || (value != "APPLIED" && value != "REJECTED"))
                return false;
            parsed = value == "APPLIED" ? ClockCorrectionStatus::applied
                                        : ClockCorrectionStatus::rejected;
        } else {
            return false;
        }
    } while (object.take(','));
    if (!saw_version || !saw_type || parsed == ClockCorrectionStatus::unconfirmed ||
        !object.take('}') || !object.atEnd()) {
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
            input[pos + 7] != '"' ||
            input[pos + 8] != ',' || input[pos + 9] != '"' ||
            input[pos + 15] != '"' ||
            input[pos + 16] != ']') {
            return false;
        }
        SchedulePeriod period = {};
        if (!parseScheduleTime(input.data() + pos + 2, 5, period.start_minute) ||
            !parseScheduleTime(input.data() + pos + 10, 5, period.end_minute)) {
            return false;
        }
        parsed.periods[parsed.period_count++] = period;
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

}
