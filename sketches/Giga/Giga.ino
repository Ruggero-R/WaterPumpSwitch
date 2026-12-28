#include <boards/GigaAdapter.h>
#include <boards/NetworkConfig.h>
#include <WaterPumpCredentials.h>

#include <WiFi.h>
#include <WiFiClient.h>
#include <cstdio>
#include <cstring>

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
char response_frame[256];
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
    {false, {0, 0, 0, 0, 0}, RelayCommand::off}
};
GigaClockCorrectionState giga_clock_correction;
bool giga_clock_correction_requested = false;
ClockCorrectionStatus displayed_correction =
    ClockCorrectionStatus::unconfirmed;
bool giga_clock_correction_timeout_printed = false;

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
    printGigaStatus(CommunicationStatus::unknown);
    status_client.setSocketTimeout(socket_timeout_ms);
    WiFi.begin(SECRET_SSID, SECRET_PASS);
}

void loop() {
    uint32_t now_ms = millis();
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
                }
            }
            if (!is_correction_ack) {
                StatusSnapshot snapshot = {
                    RelayCommand::off,
                    RecoveryFaultStatus::none,
                    PumpOperationConfirmation::unconfirmed,
                    ClockDisplayStatus::untrusted,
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
                        snapshot.fault != giga_status_snapshot.fault ||
                        snapshot.pump_operation != giga_status_snapshot.pump_operation ||
                        snapshot.clock_status != giga_status_snapshot.clock_status ||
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
        } else if (response_length < sizeof(response_frame)) {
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
}
