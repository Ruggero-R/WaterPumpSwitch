#include <boards/GigaAdapter.h>
#include <boards/NetworkConfig.h>
#include <WaterPumpCredentials.h>

#include <WiFi.h>
#include <WiFiClient.h>
#include <cstdio>
#include <cstring>
#ifdef ARDUINO
#include "TouchUi.h"
#endif

using namespace water_pump;

namespace {

const uint16_t status_port = 8080;
const uint32_t poll_interval_ms = 1000;
const uint32_t stale_after_ms = 5000;
const uint32_t socket_timeout_ms = 25;
const char status_request[] = "{\"v\":2,\"type\":\"get_status\"}\n";

IPAddress opta_address(network::opta_address);
WiFiClient status_client;
GigaStatusState giga_status;
uint32_t last_poll_ms = 0;
uint32_t last_reconnect_ms = 0;
uint32_t reconnect_delay_ms = 0;
uint32_t last_connection_response_ms = 0;
uint8_t reconnect_failures = 0;
CommunicationStatus displayed_status = CommunicationStatus::unknown;
char response_frame[640];
size_t response_length = 0;
bool response_overflow = false;
char serial_frame[257];
size_t serial_length = 0;
bool serial_overflow = false;
StatusSnapshot giga_status_snapshot = {
    RelayCommand::off,
    RecoveryFaultStatus::none,
    PumpOperationConfirmation::unconfirmed,
    ClockDisplayStatus::untrusted,
    MaintenanceBypassStatus::none,
    {false, {0, 0, 0, 0, 0}, RelayCommand::off}
};
GigaClockCorrectionState giga_clock_correction;
bool giga_clock_correction_requested = false;
ClockCorrectionStatus displayed_correction =
    ClockCorrectionStatus::unconfirmed;
bool giga_clock_correction_timeout_printed = false;

#ifdef ARDUINO
TouchUi::SendResult sendUiRequest(const char* payload, uint32_t& id);
TouchUi touch_ui(sendUiRequest);
uint32_t next_ui_id = 0;
bool ui_connection_was_connected = false;

TouchUi::SendResult sendUiRequest(const char* payload, uint32_t& id) {
    if (!status_client.connected()) {
        return TouchUi::SendResult::not_sent;
    }
    ++next_ui_id;
    if (next_ui_id == 0) {
        ++next_ui_id;
    }
    char frame[384];
    const int length = snprintf(
        frame, sizeof(frame),
        "{\"v\":2,\"type\":\"ui\",\"id\":%lu,\"payload\":%s}\n",
        static_cast<unsigned long>(next_ui_id), payload);
    if (length < 0 || static_cast<size_t>(length) >= sizeof(frame)) {
        Serial.println("Touchscreen request too long");
        return TouchUi::SendResult::not_sent;
    }
    id = next_ui_id;
    if (status_client.print(frame) != static_cast<size_t>(length)) {
        Serial.println("Failed to send touchscreen request");
        status_client.stop();
        return TouchUi::SendResult::unconfirmed;
    }
    return TouchUi::SendResult::sent;
}
#endif

bool parseUiEnvelope(char* frame, size_t length, uint32_t& id,
                     const char*& payload, uint16_t& payload_length) {
    const char prefix[] = "{\"v\":2,\"type\":\"ui_ack\",\"id\":";
    const char middle[] = ",\"payload\":";
    size_t pos = sizeof(prefix) - 1;
    if (length <= pos || memcmp(frame, prefix, pos) != 0) {
        return false;
    }
    uint32_t parsed = 0;
    bool digit = false;
    while (pos < length && frame[pos] >= '0' && frame[pos] <= '9') {
        const uint8_t value = static_cast<uint8_t>(frame[pos++] - '0');
        if (parsed > (UINT32_MAX - value) / 10) {
            return false;
        }
        parsed = parsed * 10 + value;
        digit = true;
    }
    const size_t middle_length = sizeof(middle) - 1;
    if (!digit || parsed == 0 || pos + middle_length + 3 > length ||
        memcmp(frame + pos, middle, middle_length) != 0 ||
        frame[length - 1] != '}' || frame[length - 2] != '}') {
        return false;
    }
    pos += middle_length;
    if (frame[pos] != '{') {
        return false;
    }
    id = parsed;
    payload = frame + pos;
    payload_length = static_cast<uint16_t>(length - pos - 1);
    return true;
}

void printGigaStatus(CommunicationStatus status) {
    Serial.print("Relay command: ");
    if (!giga_status.has_acknowledged_status) {
        Serial.println("Unknown");
    } else if (giga_status.relay_command == RelayCommand::on) {
        Serial.println("ON");
    } else {
        Serial.println("OFF");
    }

    Serial.print("Communication: ");
    if (status == CommunicationStatus::live) {
        Serial.println("Live");
    } else if (status == CommunicationStatus::stale) {
        Serial.println("Stale");
    } else {
        Serial.println("Unknown");
    }

    Serial.print("Recovery fault: ");
    if (!giga_status.has_acknowledged_status) {
        Serial.println("Unknown");
    } else if (giga_status_snapshot.fault ==
        RecoveryFaultStatus::persisted_state_unavailable) {
        Serial.println("Persisted schedule unavailable");
    } else if (giga_status_snapshot.fault ==
               RecoveryFaultStatus::clock_unavailable) {
        Serial.println("Clock unavailable");
    } else if (giga_status_snapshot.fault ==
               RecoveryFaultStatus::invalid_clock) {
        Serial.println("Invalid clock");
    } else if (giga_status_snapshot.fault ==
               RecoveryFaultStatus::invalid_persisted_schedule) {
        Serial.println("Invalid persisted schedule");
    } else {
        Serial.println("None");
    }

    Serial.print("Switching fault: ");
    if (!giga_status.has_acknowledged_status) {
        Serial.println("Unknown");
    } else {
        Serial.println(
            giga_status_snapshot.switching_fault == SwitchingFaultStatus::active
                ? "Active"
                : "None");
    }

    Serial.print("Pump-operation confirmation: ");
    Serial.println(
        giga_status_snapshot.pump_operation ==
                PumpOperationConfirmation::confirmed_by_independent_evidence
            ? "Confirmed"
            : "Unconfirmed");

    Serial.print("Active clock state: ");
    if (!giga_status.has_acknowledged_status) {
        Serial.println("Unknown");
    } else {
        Serial.println(
            giga_status_snapshot.clock_status == ClockDisplayStatus::trusted
                ? "Trusted"
                : "Untrusted");
    }

    if (!giga_status.has_acknowledged_status) {
        Serial.println("Next schedule transition: Unknown");
    } else if (!giga_status_snapshot.next_transition.has_transition) {
        Serial.println("Next schedule transition: No scheduled transition");
    } else {
        const CalendarClock& next = giga_status_snapshot.next_transition.clock;
        char next_line[96];
        snprintf(
            next_line,
            sizeof(next_line),
            "Next schedule transition: %04u-%02u-%02u %02u:%02u %s",
            next.year,
            next.month,
            next.day,
            next.minute_of_day / 60,
            next.minute_of_day % 60,
            giga_status_snapshot.next_transition.relay_command ==
                    RelayCommand::on
                ? "ON"
                : "OFF");
        Serial.println(next_line);
    }

    if (giga_clock_correction_requested) {
        Serial.print("Clock correction: ");
        if (giga_clock_correction.status == ClockCorrectionStatus::applied) {
            Serial.println("Applied");
        } else if (giga_clock_correction.status ==
                   ClockCorrectionStatus::rejected) {
            Serial.println("Rejected");
        } else {
            Serial.println("Unconfirmed");
        }
    }

    Serial.print("Maintenance bypass: ");
    if (!giga_status.has_acknowledged_status) {
        Serial.println("Unknown");
    } else if (giga_status_snapshot.bypass_status ==
               MaintenanceBypassStatus::active) {
        Serial.println("Active");
    } else if (giga_status_snapshot.bypass_status ==
               MaintenanceBypassStatus::removal_pending_ack) {
        Serial.println("Removal pending acknowledgement");
    } else {
        Serial.println("None");
    }

    Serial.print("Manual override: ");
    if (!giga_status.has_acknowledged_status) {
        Serial.println("Unknown");
    } else if (giga_status_snapshot.override_type == ManualOverrideType::none) {
        Serial.println("None");
    } else {
        const CalendarClock& end = giga_status_snapshot.override_end;
        Serial.print(giga_status_snapshot.override_mode == OverrideMode::force_on
                         ? "ON until "
                         : "OFF until ");
        char override_line[64];
        snprintf(
            override_line, sizeof(override_line),
            "%04u-%02u-%02u %02u:%02u",
            end.year, end.month, end.day,
            end.minute_of_day / 60, end.minute_of_day % 60);
        Serial.println(override_line);
    }
}

void scheduleReconnect(uint32_t now_ms) {
    if (reconnect_failures < 255) {
        ++reconnect_failures;
    }
    last_reconnect_ms = now_ms;
    reconnect_delay_ms = reconnectBackoffMs(reconnect_failures);
}

void reconnectGiga(uint32_t now_ms) {
    if (now_ms - last_reconnect_ms < reconnect_delay_ms) {
        return;
    }

    if (WiFi.status() != WL_CONNECTED) {
        status_client.stop();
        WiFi.begin(SECRET_SSID, SECRET_PASS);
    }

    if (WiFi.status() == WL_CONNECTED) {
        response_length = 0;
        response_overflow = false;
        status_client.connect(opta_address, status_port);
    }

    if (status_client.connected()) {
        last_connection_response_ms = millis();
    } else {
        scheduleReconnect(millis());
    }
}

}

void setup() {
    Serial.begin(115200);
#ifdef ARDUINO
    touch_ui.begin();
#endif
    printGigaStatus(CommunicationStatus::unknown);
    status_client.setSocketTimeout(socket_timeout_ms);
    WiFi.begin(SECRET_SSID, SECRET_PASS);
}

void loop() {
    uint32_t now_ms = millis();
#ifdef ARDUINO
    if (ui_connection_was_connected && !status_client.connected()) {
        touch_ui.invalidateSchedule();
        ui_connection_was_connected = false;
    }
#endif
    bool serial_confirm_sent = false;
    while (Serial.available()) {
        const int byte = Serial.read();
        if (byte < 0) {
            break;
        }
        if (byte == '\n') {
            if (!serial_overflow) {
                serial_frame[serial_length] = '\n';
                serial_frame[serial_length + 1] = '\0';
                if (status_client.connected()) {
#ifdef ARDUINO
                    if (strstr(serial_frame, "\"type\":\"get_status\"") == nullptr &&
                        strstr(serial_frame, "\"type\":\"get_schedule\"") == nullptr &&
                        strstr(serial_frame, "\"type\":\"manual_override\"") == nullptr &&
                        strstr(serial_frame, "\"type\":\"cancel_override\"") == nullptr) {
                        touch_ui.invalidateSchedule();
                    }
#endif
                    if (status_client.print(serial_frame) != serial_length + 1) {
                        Serial.println("Failed to send serial request");
                        status_client.stop();
                        scheduleReconnect(millis());
                    } else {
                        serial_confirm_sent = true;
                        if (strstr(serial_frame, "\"type\":\"confirm_time\"") != nullptr) {
                            submitGigaClockCorrection(
                                giga_clock_correction, millis());
                            giga_clock_correction_requested = true;
                            giga_clock_correction_timeout_printed = false;
                        }
                    }
                } else {
                    Serial.println("Cannot send serial request: disconnected");
                }
            } else {
                Serial.println("Serial request too long");
            }
            serial_length = 0;
            serial_overflow = false;
        } else if (byte != '\r' && serial_length < sizeof(serial_frame) - 2) {
            serial_frame[serial_length++] = static_cast<char>(byte);
        } else if (byte == '\r') {
            continue;
        } else {
            serial_overflow = true;
        }
    }
    now_ms = millis();
    CommunicationStatus status = refreshGigaStatus(giga_status, now_ms);
    if (status != displayed_status) {
        displayed_status = status;
        printGigaStatus(status);
    }

    if (!status_client.connected()) {
        if (status != CommunicationStatus::live) {
            reconnectGiga(now_ms);
            now_ms = millis();
        }
    } else if (!serial_confirm_sent &&
               now_ms - last_poll_ms >= poll_interval_ms &&
               (status != CommunicationStatus::live ||
                now_ms - giga_status.last_valid_response_ms <
                    stale_after_ms - socket_timeout_ms)) {
        last_poll_ms = now_ms;
        if (status_client.print(status_request) != sizeof(status_request) - 1) {
            Serial.println("Failed to send status request");
            status_client.stop();
            scheduleReconnect(millis());
        }
    }

    while (status_client.available()) {
        const int byte = status_client.read();
        if (byte < 0) {
            break;
        }
        if (byte == '\n') {
            if (response_length > 0 && response_frame[response_length - 1] == '\r') {
                --response_length;
            }
#ifdef ARDUINO
            uint32_t ui_id = 0;
            const char* ui_payload = nullptr;
            uint16_t ui_payload_length = 0;
            if (!response_overflow &&
                parseUiEnvelope(response_frame, response_length, ui_id,
                                ui_payload, ui_payload_length)) {
                touch_ui.response(ui_id, ui_payload, ui_payload_length);
                response_length = 0;
                response_overflow = false;
                continue;
            }
#endif
            ClockCorrectionStatus correction =
                ClockCorrectionStatus::unconfirmed;
            bool is_correction_ack = false;
            if (!response_overflow &&
                parseClockCorrectionResponseV2(
                    response_frame, response_length, correction)) {
                acknowledgeGigaClockCorrection(
                    giga_clock_correction, correction);
                displayed_correction = correction;
                giga_clock_correction_timeout_printed = true;
                is_correction_ack = true;
                printGigaStatus(
                    refreshGigaStatus(giga_status, millis()));
            } else {
                ScheduleRequestResult schedule_result =
                    ScheduleRequestResult::unconfirmed;
                if (!response_overflow &&
                    parseScheduleRequestAckV2(
                        response_frame, response_length, schedule_result)) {
                    Serial.print("Weekly schedule: ");
                    Serial.println(
                        schedule_result == ScheduleRequestResult::applied
                            ? "Applied"
                            : "Rejected");
                } else if (!response_overflow &&
                           parseManualOverrideAckV2(
                               response_frame, response_length,
                               schedule_result)) {
                    Serial.print("Manual override: ");
                    Serial.println(
                        schedule_result == ScheduleRequestResult::applied
                            ? "Applied"
                            : "Rejected");
                } else if (!response_overflow) {
                    ScheduleRequest day = {};
                    bool configured = false;
                    response_frame[response_length] = '\0';
                    if (parseScheduleDayResponseV2(
                            response_frame, response_length, day, configured) ||
                        strcmp(response_frame,
                            "{\"v\":2,\"type\":\"schedule_day\",\"result\":\"REJECTED\"}") == 0) {
                        Serial.println(response_frame);
                    }
                }
            }
            if (!is_correction_ack) {
                StatusSnapshot snapshot = {
                    RelayCommand::off,
                    RecoveryFaultStatus::none,
                    PumpOperationConfirmation::unconfirmed,
                    ClockDisplayStatus::untrusted,
                    MaintenanceBypassStatus::none,
                    {false, {0, 0, 0, 0, 0}, RelayCommand::off}
                };
                if (!response_overflow &&
                    parseStatusResponseV2(
                        response_frame, response_length, snapshot)) {
                    const NextScheduleTransition& next =
                        snapshot.next_transition;
                    const NextScheduleTransition& previous_next =
                        giga_status_snapshot.next_transition;
                    const bool changed =
                        snapshot.relay_command != giga_status_snapshot.relay_command ||
                        snapshot.bypass_status != giga_status_snapshot.bypass_status ||
                        snapshot.fault != giga_status_snapshot.fault ||
                        snapshot.switching_fault !=
                            giga_status_snapshot.switching_fault ||
                        snapshot.pump_operation != giga_status_snapshot.pump_operation ||
                        snapshot.clock_status != giga_status_snapshot.clock_status ||
                        snapshot.override_type != giga_status_snapshot.override_type ||
                        snapshot.override_mode != giga_status_snapshot.override_mode ||
                        snapshot.override_end.year != giga_status_snapshot.override_end.year ||
                        snapshot.override_end.month != giga_status_snapshot.override_end.month ||
                        snapshot.override_end.day != giga_status_snapshot.override_end.day ||
                        snapshot.override_end.minute_of_day !=
                            giga_status_snapshot.override_end.minute_of_day ||
                        snapshot.has_current_clock !=
                            giga_status_snapshot.has_current_clock ||
                        (snapshot.has_current_clock &&
                         (snapshot.current_clock.year !=
                              giga_status_snapshot.current_clock.year ||
                          snapshot.current_clock.month !=
                              giga_status_snapshot.current_clock.month ||
                          snapshot.current_clock.day !=
                              giga_status_snapshot.current_clock.day ||
                          snapshot.current_clock.minute_of_day !=
                              giga_status_snapshot.current_clock.minute_of_day)) ||
                        next.has_transition != previous_next.has_transition ||
                        (next.has_transition &&
                         (next.clock.year != previous_next.clock.year ||
                          next.clock.month != previous_next.clock.month ||
                          next.clock.day != previous_next.clock.day ||
                          next.clock.weekday != previous_next.clock.weekday ||
                          next.clock.minute_of_day != previous_next.clock.minute_of_day ||
                          next.relay_command != previous_next.relay_command));
                    now_ms = millis();
                    giga_status_snapshot = snapshot;
                    acknowledgeGigaStatus(
                        giga_status, snapshot.relay_command, now_ms);
                    last_connection_response_ms = now_ms;
                    reconnect_failures = 0;
                    reconnect_delay_ms = 0;
                    if (changed && displayed_status == CommunicationStatus::live) {
                        printGigaStatus(CommunicationStatus::live);
                    }
                }
            }
            response_length = 0;
            response_overflow = false;
        } else if (response_length < sizeof(response_frame) - 1) {
            response_frame[response_length++] = static_cast<char>(byte);
        } else {
            response_overflow = true;
        }
    }

    now_ms = millis();
    status = refreshGigaStatus(giga_status, now_ms);
    if (status != displayed_status) {
        displayed_status = status;
        printGigaStatus(status);
    }

    if (giga_clock_correction_requested &&
        giga_clock_correction.status ==
            ClockCorrectionStatus::unconfirmed &&
        now_ms - giga_clock_correction.sent_elapsed_ms >= 5000 &&
        !giga_clock_correction_timeout_printed) {
        giga_clock_correction_timeout_printed = true;
        refreshGigaClockCorrection(
            giga_clock_correction, now_ms);
        printGigaStatus(status);
    }

    if (status_client.connected() &&
        now_ms - last_connection_response_ms >= stale_after_ms) {
        status_client.stop();
        scheduleReconnect(millis());
    }
#ifdef ARDUINO
    if (ui_connection_was_connected && !status_client.connected()) {
        touch_ui.invalidateSchedule();
    }
    ui_connection_was_connected = status_client.connected();
    touch_ui.setStatus(giga_status, giga_status_snapshot);
    touch_ui.tick(millis());
#endif
}
