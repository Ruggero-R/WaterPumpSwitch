#include "RetainedStorage.h"

#include <boards/NetworkConfig.h>
#include <control/Control.h>
#include <protocol/Protocol.h>
#include <protocol/Request.h>
#include <WaterPumpCredentials.h>

#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiServer.h>
#include <WiFiUdp.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mbed.h>

using namespace water_pump;

namespace {

const uint32_t client_idle_timeout_ms = 5000;
const uint32_t wifi_retry_delay_ms = 5000;
const int wifi_attempt_idle = -1;
const int wifi_attempt_pending = -2;
const int wifi_worker_failed = -3;

WiFiServer status_server(network::status_port);
WiFiClient status_client;
WiFiUDP announce_udp;
bool announce_open = false;
rtos::Thread wifi_thread(osPriorityNormal, 8192);
rtos::EventFlags wifi_events;
std::atomic<int> wifi_attempt_result(wifi_attempt_idle);
bool wifi_thread_started = false;
bool server_started = false;
uint32_t last_wifi_failure_ms = 0;
RelayCommand opta_relay_command = RelayCommand::off;
RecoveryFaultStatus opta_recovery_fault =
    RecoveryFaultStatus::persisted_state_unavailable;
PumpOperationConfirmation opta_pump_operation =
    PumpOperationConfirmation::unconfirmed;
SwitchingFaultStatus opta_switching_fault = SwitchingFaultStatus::none;
ScheduleState retained_schedule;
CalendarClock confirmed_clock = {0, 0, 0, 0, 0};
TrustedClockState trusted_clock = {false, 0, 0, 0, 0, 0};
bool clock_confirmed = false;
ManualOverrideState manual_override = {};
MaintenanceBypassStatus opta_bypass_status =
    MaintenanceBypassStatus::none;
bool opta_bypass_button_pressed = false;
uint32_t opta_bypass_press_started_ms = 0;
bool opta_bypass_long_press_active = false;
uint32_t last_client_activity_ms = 0;
char request_frame[384];
size_t request_length = 0;
bool request_overflow = false;
uint32_t ui_request_id = 0;

void closeAnnounceSocket() {
    announce_udp.stop();
    announce_open = false;
}

// Runs only on the Wi-Fi worker thread: endPacket() can block for up to 1 s.
void announceOpta() {
    if (WiFi.status() != WL_CONNECTED) {
        return;
    }
    if (!announce_open) {
        announce_open = announce_udp.begin(0) != 0;
        if (!announce_open) {
            closeAnnounceSocket();
            return;
        }
    }
    // shortcut: limited broadcast only reaches the local subnet; use the subnet broadcast if a router drops it
    announce_udp.beginPacket(IPAddress(255, 255, 255, 255), network::discovery_port);
    announce_udp.write(
        reinterpret_cast<const uint8_t*>(network::opta_announce),
        sizeof(network::opta_announce) - 1);
    announce_udp.endPacket();
}

void attemptWifiConnection() {
    if (announce_open) {
        closeAnnounceSocket();
    }
    wifi_attempt_result.store(WiFi.begin(MODEM_SSID, MODEM_PASS));
}

void wifiConnectionWorker() {
    while (true) {
        const uint32_t flags = wifi_events.wait_any(1, network::announce_interval_ms);
        if (flags == osFlagsErrorTimeout) {
            announceOpta();
            continue;
        }
        if (flags & 0x80000000U) {
            wifi_attempt_result.store(wifi_worker_failed);
            return;
        }
        attemptWifiConnection();
    }
}

void startWifiAttempt() {
    wifi_attempt_result.store(wifi_attempt_pending);
    if (wifi_events.set(1) & 0x80000000U) {
        Serial.println("Failed to signal Opta Wi-Fi connection worker");
        wifi_attempt_result.store(wifi_attempt_idle);
        wifi_thread_started = false;
    }
}

bool maintainWifiConnection() {
    if (!wifi_thread_started) {
        return false;
    }

    const int result = wifi_attempt_result.load();
    if (result == wifi_attempt_pending) {
        return false;
    }
    if (result == wifi_worker_failed) {
        Serial.println("Opta Wi-Fi connection worker failed");
        wifi_thread_started = false;
        return false;
    }
    if (result != wifi_attempt_idle) {
        wifi_attempt_result.store(wifi_attempt_idle);
        if (result == WL_CONNECTED) {
            status_server.begin();
            server_started = true;
            Serial.print("Opta Wi-Fi connected, IP: ");
            Serial.println(WiFi.localIP());
        } else {
            last_wifi_failure_ms = millis();
            Serial.println("Opta Wi-Fi connection failed; retrying");
        }
    }
    if (server_started && WiFi.status() != WL_CONNECTED) {
        status_client.stop();
        status_server.end();
        server_started = false;
        last_wifi_failure_ms = millis() - wifi_retry_delay_ms;
        Serial.println("Opta Wi-Fi disconnected; retrying");
    }
    if (!server_started && millis() - last_wifi_failure_ms >= wifi_retry_delay_ms) {
        startWifiAttempt();
    }
    return server_started;
}

bool unwrapUiRequest(JsonCursor& json, uint32_t& id) {
    if (!json.take(',') || !json.stringEquals("id") ||
        !json.take(':') || !json.number(id) || id == 0 ||
        !json.take(',') || !json.stringEquals("payload") ||
        !json.take(':')) {
        return false;
    }
    json.skipWhitespace();
    if (json.length < json.position + 3 || json.text[json.position] != '{' ||
        json.text[json.length - 1] != '}' || json.text[json.length - 2] != '}') {
        return false;
    }
    --json.length;
    return true;
}

void sendResponse(const char* response) {
    if (ui_request_id == 0) {
        status_client.println(response);
        return;
    }
    char wrapped[256];
    const int written = snprintf(
        wrapped, sizeof(wrapped),
        "{\"v\":2,\"type\":\"ui_ack\",\"id\":%lu,\"payload\":%s}",
        static_cast<unsigned long>(ui_request_id), response);
    if (written < 0 || static_cast<size_t>(written) >= sizeof(wrapped)) {
        Serial.println("UI response too long");
        status_client.stop();
        return;
    }
    status_client.println(wrapped);
}

void sendRequestAck(
    const char* type,
    bool applied,
    RequestRejectionReason reason) {
    char response[128];
    if (applied) {
        snprintf(response, sizeof(response),
                 "{\"v\":2,\"type\":\"%s\",\"result\":\"APPLIED\"}",
                 type);
    } else {
        snprintf(response, sizeof(response),
                 "{\"v\":2,\"type\":\"%s\",\"result\":\"REJECTED\","
                 "\"reason\":\"%s\"}",
                 type, requestRejectionReasonToken(reason));
    }
    sendResponse(response);
}

bool parseScheduleRead(JsonCursor& json, uint8_t& weekday) {
    uint32_t value = 0;
    if (!json.take(',') || !json.stringEquals("weekday") ||
        !json.take(':') || !json.number(value) || value > 6 ||
        !json.take('}') || !json.finished()) {
        return false;
    }
    weekday = static_cast<uint8_t>(value);
    return true;
}

bool parseScheduleEdit(
    JsonCursor& json,
    ScheduleRequest& request,
    bool& too_many_periods) {
    uint32_t weekday = 0;
    if (!json.take(',') || !json.stringEquals("weekday") ||
        !json.take(':') || !json.number(weekday) ||
        weekday > UINT8_MAX ||
        !json.take(',') || !json.stringEquals("periods") ||
        !json.take(':') || !json.take('[')) {
        return false;
    }

    request = {};
    request.weekday = static_cast<uint8_t>(weekday);
    too_many_periods = false;
    if (!json.take(']')) {
        do {
            SchedulePeriod period = {};
            if (!json.take('[') || !json.time(period.start_minute, false) ||
                !json.take(',') || !json.time(period.end_minute, true) ||
                !json.take(']')) {
                return false;
            }
            bool duplicate = false;
            for (uint8_t index = 0;
                 index < request.period_count;
                 ++index) {
                if (request.periods[index].start_minute ==
                        period.start_minute &&
                    request.periods[index].end_minute ==
                        period.end_minute) {
                    duplicate = true;
                }
            }
            if (!duplicate) {
                if (request.period_count == max_periods_per_weekday) {
                    too_many_periods = true;
                } else if (!too_many_periods) {
                    request.periods[request.period_count++] = period;
                }
            }
            if (json.take(']')) {
                break;
            }
            if (!json.take(',')) {
                return false;
            }
        } while (true);
    }
    return json.take('}') && json.finished();
}

bool parseScheduleCopy(
    JsonCursor& json,
    uint8_t& source_weekday,
    uint8_t target_weekdays[7],
    uint8_t& target_count) {
    uint32_t source = 0;
    if (!json.take(',') || !json.stringEquals("source_weekday") ||
        !json.take(':') || !json.number(source) ||
        source > UINT8_MAX ||
        !json.take(',') || !json.stringEquals("target_weekdays") ||
        !json.take(':') || !json.take('[')) {
        return false;
    }

    source_weekday = static_cast<uint8_t>(source);
    target_count = 0;
    if (!json.take(']')) {
        do {
            uint32_t target = 0;
            if (!json.number(target) || target > UINT8_MAX) {
                return false;
            }
            bool duplicate = false;
            for (uint8_t index = 0; index < target_count; ++index) {
                duplicate = duplicate ||
                    target_weekdays[index] == static_cast<uint8_t>(target);
            }
            if (!duplicate) {
                if (target_count == 7) {
                    return false;
                }
                target_weekdays[target_count++] =
                    static_cast<uint8_t>(target);
            }
            if (json.take(']')) {
                break;
            }
            if (!json.take(',')) {
                return false;
            }
        } while (true);
    }
    return json.take('}') && json.finished();
}

struct ManualOverrideRequest {
    OverrideMode mode;
    ManualOverrideType type;
    uint16_t minutes;
    uint16_t end_minute;
    CalendarClock expected_clock;
    bool has_expected_end;
    CalendarClock expected_end;
};

bool parseManualOverrideRequest(
    JsonCursor& json,
    ManualOverrideRequest& request) {
    uint32_t value = 0;
    if (!json.take(',') || !json.stringEquals("mode") ||
        !json.take(':')) {
        return false;
    }

    JsonCursor mode_json = json;
    if (mode_json.stringEquals("ON")) {
        request.mode = OverrideMode::force_on;
        json = mode_json;
    } else {
        mode_json = json;
        if (!mode_json.stringEquals("OFF")) {
            return false;
        }
        request.mode = OverrideMode::force_off;
        json = mode_json;
    }
    if (!json.take(',') || !json.stringEquals("kind") ||
        !json.take(':')) {
        return false;
    }

    JsonCursor type_json = json;
    if (type_json.stringEquals("DURATION")) {
        request.type = ManualOverrideType::duration;
        json = type_json;
        if (!json.take(',') || !json.stringEquals("minutes") ||
            !json.take(':') || !json.number(value) ||
            value < 5 || value > 1440 || value % 5 != 0) {
            return false;
        }
        request.minutes = static_cast<uint16_t>(value);
    } else {
        type_json = json;
        if (!type_json.stringEquals("END_TIME")) {
            return false;
        }
        request.type = ManualOverrideType::end_time;
        json = type_json;
        if (!json.take(',') || !json.stringEquals("end_minute") ||
            !json.take(':') || !json.number(value) || value >= 1440) {
            return false;
        }
        request.end_minute = static_cast<uint16_t>(value);
    }

    if (!json.take(',') || !json.stringEquals("expected_year") ||
        !json.take(':') || !json.number(value) || value > UINT16_MAX) {
        return false;
    }
    request.expected_clock.year = static_cast<uint16_t>(value);
    if (!json.take(',') || !json.stringEquals("expected_month") ||
        !json.take(':') || !json.number(value) || value > UINT8_MAX) {
        return false;
    }
    request.expected_clock.month = static_cast<uint8_t>(value);
    if (!json.take(',') || !json.stringEquals("expected_day") ||
        !json.take(':') || !json.number(value) || value > UINT8_MAX) {
        return false;
    }
    request.expected_clock.day = static_cast<uint8_t>(value);
    if (!json.take(',') || !json.stringEquals("expected_minute") ||
        !json.take(':') || !json.number(value) || value >= 1440) {
        return false;
    }
    request.expected_clock.minute_of_day = static_cast<uint16_t>(value);
    request.has_expected_end = false;
    if (json.take('}')) {
        return json.finished();
    }

    if (!json.take(',') || !json.stringEquals("expected_end_year") ||
        !json.take(':') || !json.number(value) || value > UINT16_MAX) {
        return false;
    }
    request.expected_end.year = static_cast<uint16_t>(value);
    if (!json.take(',') || !json.stringEquals("expected_end_month") ||
        !json.take(':') || !json.number(value) || value > UINT8_MAX) {
        return false;
    }
    request.expected_end.month = static_cast<uint8_t>(value);
    if (!json.take(',') || !json.stringEquals("expected_end_day") ||
        !json.take(':') || !json.number(value) || value > UINT8_MAX) {
        return false;
    }
    request.expected_end.day = static_cast<uint8_t>(value);
    if (!json.take(',') || !json.stringEquals("expected_end_minute") ||
        !json.take(':') || !json.number(value) || value >= 1440 ||
        !json.take('}') || !json.finished()) {
        return false;
    }
    request.expected_end.minute_of_day = static_cast<uint16_t>(value);
    request.has_expected_end = true;
    return true;
}

void reevaluateConfirmedClock() {
    if (opta_bypass_status != MaintenanceBypassStatus::none) {
        return;
    }
    if (!clock_confirmed) {
        return;
    }
    const ClockTrustStatus trust =
        validateClockTrust(confirmed_clock, trusted_clock, true);
    if (trust != ClockTrustStatus::trusted) {
        opta_relay_command = RelayCommand::off;
        opta_recovery_fault = RecoveryFaultStatus::invalid_clock;
        return;
    }
    refreshManualOverride(manual_override, millis(), confirmed_clock);
    const Decision decision = evaluate({
        retained_schedule.configured == 1,
        retained_schedule,
        {ClockStatus::valid,
         confirmed_clock.weekday,
         confirmed_clock.minute_of_day},
        manual_override.active ? manual_override.mode : OverrideMode::none,
        opta_bypass_status,
        opta_relay_command,
        opta_switching_fault
    });
    opta_relay_command = decision.command;
    if (decision.status == DecisionStatus::ready) {
        opta_recovery_fault = RecoveryFaultStatus::none;
    } else if (decision.status ==
               DecisionStatus::invalid_persisted_schedule) {
        opta_relay_command = RelayCommand::off;
        opta_recovery_fault =
            RecoveryFaultStatus::invalid_persisted_schedule;
    } else {
        opta_relay_command = RelayCommand::off;
        opta_recovery_fault =
            RecoveryFaultStatus::persisted_state_unavailable;
    }
}

bool manualOverrideAvailable() {
    if (opta_bypass_status != MaintenanceBypassStatus::none) {
        return false;
    }
    return evaluate({
        retained_schedule.configured == 1,
        retained_schedule,
        {ClockStatus::valid, confirmed_clock.weekday,
         confirmed_clock.minute_of_day},
        OverrideMode::none,
        opta_bypass_status,
        opta_relay_command,
        opta_switching_fault
    }).status == DecisionStatus::ready;
}

bool resolveManualOverrideEnd(
    const ManualOverrideRequest& request,
    CalendarClock& end) {
    if (request.type == ManualOverrideType::end_time) {
        return resolveNextLocalOccurrence(
            confirmed_clock, request.end_minute, end);
    }
    if (request.type != ManualOverrideType::duration) {
        return false;
    }
    const time_t end_epoch =
        time(NULL) + static_cast<time_t>(request.minutes) * 60;
    const tm* calendar = localtime(&end_epoch);
    if (calendar == NULL) {
        return false;
    }
    end = {
        static_cast<uint16_t>(calendar->tm_year + 1900),
        static_cast<uint8_t>(calendar->tm_mon + 1),
        static_cast<uint8_t>(calendar->tm_mday),
        static_cast<uint8_t>(calendar->tm_wday),
        static_cast<uint16_t>(calendar->tm_hour * 60 + calendar->tm_min)
    };
    return isValidCalendarDate(end);
}

bool applyManualOverride(
    const ManualOverrideRequest& request,
    RequestRejectionReason& reason) {
    if (!clock_confirmed || !manualOverrideAvailable()) {
        reason = RequestRejectionReason::override_unavailable;
        return false;
    }
    if (!sameLocalMinute(request.expected_clock, confirmed_clock)) {
        reason = RequestRejectionReason::clock_changed;
        return false;
    }

    CalendarClock end = {};
    if (!resolveManualOverrideEnd(request, end)) {
        reason = RequestRejectionReason::invalid_override;
        return false;
    }
    if (request.has_expected_end &&
        !sameLocalMinute(request.expected_end, end)) {
        reason = RequestRejectionReason::preview_mismatch;
        return false;
    }
    ManualOverrideState candidate = manual_override;
    const bool accepted = request.type == ManualOverrideType::duration
        ? setDurationOverride(
              candidate, request.mode, request.minutes,
              millis(), confirmed_clock)
        : request.type == ManualOverrideType::end_time
              ? setEndTimeOverride(
                    candidate, request.mode, request.end_minute,
                    confirmed_clock)
              : false;
    if (!accepted) {
        reason = RequestRejectionReason::invalid_override;
        return false;
    }
    candidate.end = end;
    refreshManualOverride(candidate, millis(), confirmed_clock);
    const Decision decision = evaluate({
        retained_schedule.configured == 1,
        retained_schedule,
        {ClockStatus::valid, confirmed_clock.weekday,
         confirmed_clock.minute_of_day},
        candidate.active ? candidate.mode : OverrideMode::none,
        opta_bypass_status,
        opta_relay_command,
        opta_switching_fault
    });
    if (decision.status != DecisionStatus::ready) {
        reason = RequestRejectionReason::override_unavailable;
        return false;
    }
    manual_override = candidate;
    opta_relay_command = decision.command;
    opta_recovery_fault = RecoveryFaultStatus::none;
    reason = RequestRejectionReason::none;
    return true;
}

void cancelManualOverride() {
    manual_override = {};
    reevaluateConfirmedClock();
}

void refreshClockFromRtc() {
    if (!trusted_clock.owner_confirmed) {
        return;
    }

    const time_t now = time(NULL);
    const tm* calendar = localtime(&now);
    if (calendar == NULL) {
        clock_confirmed = false;
        if (retained_schedule.configured) {
            opta_recovery_fault = RecoveryFaultStatus::clock_unavailable;
        }
        return;
    }
    const CalendarClock current = {
        static_cast<uint16_t>(calendar->tm_year + 1900),
        static_cast<uint8_t>(calendar->tm_mon + 1),
        static_cast<uint8_t>(calendar->tm_mday),
        static_cast<uint8_t>(calendar->tm_wday),
        static_cast<uint16_t>(calendar->tm_hour * 60 + calendar->tm_min)
    };
    if (validateClockTrust(current, trusted_clock, false) !=
        ClockTrustStatus::trusted) {
        clock_confirmed = false;
        if (retained_schedule.configured) {
            opta_recovery_fault = RecoveryFaultStatus::invalid_clock;
        }
        return;
    }

    confirmed_clock = current;
    clock_confirmed = true;
    reevaluateConfirmedClock();
}

bool sameSchedule(const ScheduleState& left, const ScheduleState& right) {
    if (left.configured != right.configured) {
        return false;
    }
    for (uint8_t weekday = 0; weekday < 7; ++weekday) {
        const ScheduleDay& left_day = left.weekdays[weekday];
        const ScheduleDay& right_day = right.weekdays[weekday];
        if (left_day.period_count != right_day.period_count) {
            return false;
        }
        for (uint8_t index = 0; index < left_day.period_count; ++index) {
            if (left_day.periods[index].start_minute !=
                    right_day.periods[index].start_minute ||
                left_day.periods[index].end_minute !=
                    right_day.periods[index].end_minute) {
                return false;
            }
        }
    }
    return true;
}

bool persistAndApplySchedule(
    const ScheduleState& candidate,
    RequestRejectionReason& reason) {
    if (sameSchedule(candidate, retained_schedule)) {
        reason = RequestRejectionReason::none;
        return true;
    }
    if (!opta_retained::saveSchedule(candidate)) {
        reason = RequestRejectionReason::storage_unavailable;
        return false;
    }
    retained_schedule = candidate;
    manual_override = {};
    if (clock_confirmed) {
        reevaluateConfirmedClock();
    }
    reason = RequestRejectionReason::none;
    return true;
}

bool applyScheduleEdit(
    const ScheduleRequest& request,
    bool too_many_periods,
    RequestRejectionReason& reason) {
    if (too_many_periods) {
        reason = RequestRejectionReason::too_many_periods;
        return false;
    }
    ScheduleState candidate = retained_schedule;
    if (submitScheduleRequest(candidate, request) !=
        ScheduleRequestStatus::accepted) {
        reason = RequestRejectionReason::invalid_schedule;
        return false;
    }
    return persistAndApplySchedule(candidate, reason);
}

bool applyScheduleCopy(
    uint8_t source_weekday,
    const uint8_t target_weekdays[7],
    uint8_t target_count,
    RequestRejectionReason& reason) {
    ScheduleState candidate = retained_schedule;
    if (copyScheduleWeekdays(
            candidate,
            source_weekday,
            target_weekdays,
            target_count) != ScheduleRequestStatus::accepted) {
        reason = RequestRejectionReason::invalid_targets;
        return false;
    }
    return persistAndApplySchedule(candidate, reason);
}

bool parseClockCorrectionRequest(JsonCursor& json, CalendarClock& candidate) {
    static const char* const keys[] = {
        "year", "month", "day", "weekday", "minute"
    };
    const uint32_t limits[] = {
        UINT16_MAX, UINT8_MAX, UINT8_MAX, UINT8_MAX, UINT16_MAX
    };
    uint32_t values[5] = {};
    for (size_t i = 0; i < 5; ++i) {
        if (!json.take(',') || !json.stringEquals(keys[i]) ||
            !json.take(':') || !json.number(values[i]) || values[i] > limits[i]) {
            return false;
        }
    }
    if (!json.take('}') || !json.finished()) {
        return false;
    }
    candidate = {
        static_cast<uint16_t>(values[0]),
        static_cast<uint8_t>(values[1]),
        static_cast<uint8_t>(values[2]),
        static_cast<uint8_t>(values[3]),
        static_cast<uint16_t>(values[4])
    };
    return true;
}

bool applyClockCorrection(const CalendarClock& candidate) {
    if (validateClockTrust(candidate, trusted_clock, true) !=
        ClockTrustStatus::trusted) {
        return false;
    }
    const TrustedClockState candidate_trusted = {
        true, candidate.year, candidate.month, candidate.day,
        candidate.weekday, candidate.minute_of_day
    };
    if (!opta_retained::saveClock(candidate_trusted)) {
        return false;
    }

    confirmed_clock = candidate;
    trusted_clock = candidate_trusted;
    clock_confirmed = true;
    tm calendar = {};
    calendar.tm_year = static_cast<int>(confirmed_clock.year) - 1900;
    calendar.tm_mon = static_cast<int>(confirmed_clock.month) - 1;
    calendar.tm_mday = confirmed_clock.day;
    calendar.tm_hour = confirmed_clock.minute_of_day / 60;
    calendar.tm_min = confirmed_clock.minute_of_day % 60;
    set_time(mktime(&calendar));
    reevaluateConfirmedClock();
    return true;
}

void setMaintenanceBypassFeedback(bool active) {
    if (active) {
        opta_bypass_status = MaintenanceBypassStatus::active;
    } else if (opta_bypass_status == MaintenanceBypassStatus::active) {
        opta_bypass_status = MaintenanceBypassStatus::removal_pending_ack;
    }
}

void sendStatusResponse() {
    const char* relay = opta_relay_command == RelayCommand::on ? "ON" : "OFF";
    const char* switching_fault = opta_switching_fault == SwitchingFaultStatus::active
        ? "ACTIVE" : "NONE";
    const char* fault = "NONE";
    switch (opta_recovery_fault) {
    case RecoveryFaultStatus::persisted_state_unavailable:
        fault = "PERSISTED_STATE_UNAVAILABLE";
        break;
    case RecoveryFaultStatus::clock_unavailable:
        fault = "CLOCK_UNAVAILABLE";
        break;
    case RecoveryFaultStatus::invalid_clock:
        fault = "INVALID_CLOCK";
        break;
    case RecoveryFaultStatus::invalid_persisted_schedule:
        fault = "INVALID_PERSISTED_SCHEDULE";
        break;
    case RecoveryFaultStatus::none:
        break;
    }
    const NextScheduleTransition next = clock_confirmed
        ? findNextScheduleTransition(retained_schedule, confirmed_clock)
        : NextScheduleTransition{};
    char response[640];
    snprintf(
        response, sizeof(response),
        "{\"v\":2,\"relay_command\":\"%s\",\"fault\":\"%s\","
        "\"switching_fault\":\"%s\","
        "\"pump_operation\":\"UNCONFIRMED\","
        "\"clock_status\":\"%s\",\"next_present\":%s,"
        "\"current_present\":%s,\"override_type\":\"%s\","
        "\"override_mode\":\"%s\"",
        relay,
        fault,
        switching_fault,
        clock_confirmed ? "TRUSTED" : "UNTRUSTED",
        next.has_transition ? "true" : "false",
        clock_confirmed ? "true" : "false",
        manual_override.type == ManualOverrideType::duration
            ? "DURATION"
            : manual_override.type == ManualOverrideType::end_time
                  ? "END_TIME"
                  : "NONE",
        manual_override.mode == OverrideMode::force_on
            ? "ON"
            : manual_override.mode == OverrideMode::force_off
                  ? "OFF"
                  : "NONE");
    if (clock_confirmed) {
        char current_fields[112];
        snprintf(
            current_fields, sizeof(current_fields),
            ",\"current_year\":%u,\"current_month\":%u,"
            "\"current_day\":%u,\"current_weekday\":%u,\"current_minute\":%u",
            confirmed_clock.year, confirmed_clock.month, confirmed_clock.day,
            confirmed_clock.weekday, confirmed_clock.minute_of_day);
        strncat(response, current_fields, sizeof(response) - strlen(response) - 1);
    }
    if (manual_override.active) {
        char override_fields[112];
        snprintf(
            override_fields, sizeof(override_fields),
            ",\"override_year\":%u,\"override_month\":%u,"
            "\"override_day\":%u,\"override_minute\":%u",
            manual_override.end.year, manual_override.end.month,
            manual_override.end.day, manual_override.end.minute_of_day);
        strncat(response, override_fields, sizeof(response) - strlen(response) - 1);
    }
    if (next.has_transition) {
        char next_fields[160];
        snprintf(
            next_fields, sizeof(next_fields),
            ",\"next_year\":%u,\"next_month\":%u,"
            "\"next_day\":%u,\"next_weekday\":%u,"
            "\"next_minute\":%u,\"next_relay\":\"%s\"",
            next.clock.year, next.clock.month, next.clock.day,
            next.clock.weekday, next.clock.minute_of_day,
            next.relay_command == RelayCommand::on ? "ON" : "OFF");
        strncat(response, next_fields, sizeof(response) - strlen(response) - 1);
    }
    if (opta_bypass_status != MaintenanceBypassStatus::none) {
        const char* bypass_status = opta_bypass_status == MaintenanceBypassStatus::active
            ? "ACTIVE" : "REMOVAL_PENDING_ACK";
        char bypass_fields[48];
        snprintf(bypass_fields, sizeof(bypass_fields),
                 ",\"bypass_status\":\"%s\"", bypass_status);
        strncat(response, bypass_fields, sizeof(response) - strlen(response) - 1);
    }
    strncat(response, "}", sizeof(response) - strlen(response) - 1);
    sendResponse(response);
}

void sendScheduleDay(uint8_t weekday) {
    char response[192];
    size_t used = snprintf(
        response, sizeof(response),
        "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":%u,"
        "\"configured\":%s,\"periods\":[",
        weekday, retained_schedule.configured ? "true" : "false");
    const ScheduleDay& day = retained_schedule.weekdays[weekday];
    for (uint8_t index = 0; index < day.period_count; ++index) {
        const SchedulePeriod& period = day.periods[index];
        used += snprintf(
            response + used, sizeof(response) - used,
            "%s[\"%02u:%02u\",\"%02u:%02u\"]",
            index ? "," : "",
            period.start_minute / 60, period.start_minute % 60,
            period.end_minute / 60, period.end_minute % 60);
    }
    snprintf(response + used, sizeof(response) - used, "]}");
    sendResponse(response);
}

void sendOverridePreview(bool ready, const CalendarClock& end) {
    if (!ready) {
        sendResponse("{\"v\":2,\"type\":\"override_preview\",\"result\":\"REJECTED\"}");
        return;
    }
    char preview[160];
    snprintf(
        preview, sizeof(preview),
        "{\"v\":2,\"type\":\"override_preview\","
        "\"result\":\"READY\",\"end_year\":%u,\"end_month\":%u,\"end_day\":%u,"
        "\"end_weekday\":%u,\"end_minute\":%u}",
        end.year, end.month, end.day, end.weekday, end.minute_of_day);
    sendResponse(preview);
}

bool dispatchRequest(const char* frame, size_t length) {
    JsonCursor json(frame, length);
    JsonCursor payload = json;
    ui_request_id = 0;
    uint32_t version = 0;
    RequestType type = readRequestHeader(json, version);
    if (type == RequestType::ui && version == 2) {
        if (!unwrapUiRequest(json, ui_request_id)) {
            Serial.println("Invalid UI request");
            status_client.stop();
            return false;
        }
        payload = json;
        version = 0;
        type = readRequestHeader(json, version);
    }
    // Classify out-of-order requests for their rejection, not for applying writes.
    const bool v2 = type != RequestType::unknown && version == 2;
    RequestInspection inspection{};
    if (type == RequestType::unknown ||
        type == RequestType::bypass_feedback ||
        type == RequestType::acknowledge_bypass) {
        inspection = inspectUnorderedRequest(payload);
        type = inspection.type;
    }
    switch (type) {
    case RequestType::get_status:
        if (v2 && json.take('}') && json.finished()) {
            sendStatusResponse();
            return true;
        }
        break;
    case RequestType::get_schedule: {
        uint8_t weekday = 0;
        if (v2 && parseScheduleRead(json, weekday)) {
            sendScheduleDay(weekday);
        } else {
            sendResponse("{\"v\":2,\"type\":\"schedule_day\",\"result\":\"REJECTED\"}");
        }
        return true;
    }
    case RequestType::schedule_edit: {
        ScheduleRequest edit = {};
        bool too_many_periods = false;
        RequestRejectionReason reason = RequestRejectionReason::invalid_request;
        const bool applied = v2 && parseScheduleEdit(json, edit, too_many_periods) &&
            applyScheduleEdit(edit, too_many_periods, reason);
        sendRequestAck("schedule_ack", applied, reason);
        return true;
    }
    case RequestType::schedule_copy: {
        uint8_t source_weekday = 0;
        uint8_t target_weekdays[7] = {};
        uint8_t target_count = 0;
        RequestRejectionReason reason = RequestRejectionReason::invalid_request;
        const bool applied = v2 &&
            parseScheduleCopy(json, source_weekday, target_weekdays, target_count) &&
            applyScheduleCopy(source_weekday, target_weekdays, target_count, reason);
        sendRequestAck("schedule_ack", applied, reason);
        return true;
    }
    case RequestType::manual_override: {
        ManualOverrideRequest request = {};
        RequestRejectionReason reason = RequestRejectionReason::invalid_request;
        const bool applied = v2 && parseManualOverrideRequest(json, request) &&
            applyManualOverride(request, reason);
        sendRequestAck("override_ack", applied, reason);
        return true;
    }
    case RequestType::preview_override: {
        ManualOverrideRequest request = {};
        CalendarClock end = {};
        const bool ready = v2 && parseManualOverrideRequest(json, request) &&
            clock_confirmed && sameLocalMinute(request.expected_clock, confirmed_clock) &&
            manualOverrideAvailable() && resolveManualOverrideEnd(request, end);
        sendOverridePreview(ready, end);
        return true;
    }
    case RequestType::cancel_override: {
        const bool parsed = v2 && json.take('}') && json.finished();
        if (parsed) {
            cancelManualOverride();
        }
        sendRequestAck("override_ack", parsed,
                       parsed ? RequestRejectionReason::none
                              : RequestRejectionReason::invalid_request);
        return true;
    }
    case RequestType::confirm_time: {
        CalendarClock candidate = {};
        if (v2 && parseClockCorrectionRequest(json, candidate) &&
            applyClockCorrection(candidate)) {
            sendResponse("{\"v\":2,\"type\":\"confirm_time_ack\",\"result\":\"APPLIED\"}");
            return true;
        }
        break;
    }
    case RequestType::bypass_feedback:
    case RequestType::acknowledge_bypass:
        if (inspection.valid_bypass) {
            if (type == RequestType::bypass_feedback) {
                setMaintenanceBypassFeedback(inspection.bypass_active);
                reevaluateConfirmedClock();
            } else if (opta_bypass_status == MaintenanceBypassStatus::removal_pending_ack) {
                opta_bypass_status = MaintenanceBypassStatus::none;
                reevaluateConfirmedClock();
            }
            sendResponse(bypass_applied_reply);
            return true;
        }
        break;
    case RequestType::unknown:
    case RequestType::ui:
        break;
    }
    sendResponse("{\"v\":2,\"type\":\"confirm_time_ack\",\"result\":\"REJECTED\"}");
    return true;
}

}

void setup() {
    Serial.begin(115200);
    manual_override = {};
#ifdef ARDUINO
    pinMode(BTN_USER, INPUT_PULLUP);
#endif
    opta_recovery_fault = opta_retained::load(retained_schedule, trusted_clock)
        ? RecoveryFaultStatus::clock_unavailable
        : RecoveryFaultStatus::persisted_state_unavailable;
    opta_relay_command = RelayCommand::off;
    clock_confirmed = false;
    refreshClockFromRtc();
    wifi_attempt_result.store(wifi_attempt_idle);
    server_started = false;
    wifi_thread_started = wifi_thread.start(mbed::callback(wifiConnectionWorker)) == osOK;
    if (!wifi_thread_started) {
        Serial.println("Failed to start Opta Wi-Fi connection worker");
        return;
    }
    startWifiAttempt();
}

void refreshMaintenanceBypassButton(bool pressed, uint32_t now_ms) {
    if (pressed && !opta_bypass_button_pressed) {
        opta_bypass_press_started_ms = now_ms;
        opta_bypass_long_press_active = false;
    }
    if (pressed &&
        !opta_bypass_long_press_active &&
        now_ms - opta_bypass_press_started_ms >= 5000) {
        setMaintenanceBypassFeedback(true);
        opta_bypass_long_press_active = true;
    }
    if (!pressed &&
        opta_bypass_button_pressed &&
        opta_bypass_long_press_active) {
        setMaintenanceBypassFeedback(false);
    }
    opta_bypass_button_pressed = pressed;
}

void loop() {
#ifdef ARDUINO
    refreshMaintenanceBypassButton(
        digitalRead(BTN_USER) == LOW, millis());
#endif
    refreshClockFromRtc();
    if (!maintainWifiConnection()) {
        return;
    }
    if (!status_client.connected()) {
        status_client = status_server.accept();
        if (!status_client.connected()) {
            return;
        }
        last_client_activity_ms = millis();
        request_length = 0;
        request_overflow = false;
    }

    size_t bytes_read = 0;
    while (status_client.available() && bytes_read < sizeof(request_frame)) {
        const int byte = status_client.read();
        if (byte < 0) {
            break;
        }
        ++bytes_read;
        last_client_activity_ms = millis();

        if (byte == '\n') {
            const bool keep_reading = request_overflow ||
                dispatchRequest(request_frame, request_length);
            request_length = 0;
            request_overflow = false;
            if (!keep_reading) {
                return;
            }
        } else if (byte != '\0' && request_length < sizeof(request_frame) - 1) {
            request_frame[request_length++] = static_cast<char>(byte);
        } else {
            request_overflow = true;
        }
    }

    if (millis() - last_client_activity_ms >= client_idle_timeout_ms) {
        status_client.stop();
    }
}
