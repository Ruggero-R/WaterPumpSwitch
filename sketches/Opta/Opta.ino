#include <boards/OptaAdapter.h>
#include <boards/NetworkConfig.h>
#include <WaterPumpCredentials.h>

#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiServer.h>
#include <cstdio>
#include <ctime>
#include <mbed.h>
#ifdef ARDUINO
#include <FlashIAP.h>
#endif

using namespace water_pump;

namespace {

const uint16_t status_port = 8080;
const uint32_t client_idle_timeout_ms = 5000;

WiFiServer status_server(status_port);
WiFiClient status_client;
RelayCommand opta_relay_command = RelayCommand::off;
RecoveryFaultStatus opta_recovery_fault =
    RecoveryFaultStatus::persisted_state_unavailable;
PumpOperationConfirmation opta_pump_operation =
    PumpOperationConfirmation::unconfirmed;
RetainedScheduleSlot retained_slots[2] = {};
ScheduleState retained_schedule;
CalendarClock confirmed_clock = {0, 0, 0, 0, 0};
TrustedClockState trusted_clock = {false, 0, 0, 0, 0, 0};
bool clock_confirmed = false;
uint32_t last_client_activity_ms = 0;
char request_frame[128];
size_t request_length = 0;
bool request_overflow = false;

#ifdef ARDUINO
mbed::FlashIAP retained_flash;

void loadRetainedScheduleSlots() {
    if (retained_flash.init() != 0) {
        return;
    }
    const uint32_t flash_end =
        retained_flash.get_flash_start() + retained_flash.get_flash_size();
    const uint32_t sector_size =
        retained_flash.get_sector_size(flash_end - 1);
    if (sector_size == 0 ||
        flash_end - sector_size + sizeof(retained_slots) > flash_end) {
        retained_flash.deinit();
        return;
    }
    retained_flash.read(
        retained_slots,
        flash_end - sector_size,
        sizeof(retained_slots));
    retained_flash.deinit();
}
#endif

void reevaluateConfirmedClock() {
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
    const Decision decision = evaluate({
        retained_schedule.configured,
        retained_schedule,
        {ClockStatus::valid,
         confirmed_clock.weekday,
         confirmed_clock.minute_of_day},
        OverrideMode::none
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

}

void setup() {
    Serial.begin(115200);
#ifdef ARDUINO
    loadRetainedScheduleSlots();
#endif
    const time_t now = time(NULL);
    const tm* calendar = localtime(&now);
    if (calendar != NULL) {
        confirmed_clock = {
            static_cast<uint16_t>(calendar->tm_year + 1900),
            static_cast<uint8_t>(calendar->tm_mon + 1),
            static_cast<uint8_t>(calendar->tm_mday),
            static_cast<uint8_t>(calendar->tm_wday),
            static_cast<uint16_t>(calendar->tm_hour * 60 +
                                  calendar->tm_min)
        };
        trusted_clock = {
            false,
            confirmed_clock.year,
            confirmed_clock.month,
            confirmed_clock.day,
            confirmed_clock.weekday,
            confirmed_clock.minute_of_day
        };
        if (validateClockTrust(confirmed_clock, trusted_clock, false) ==
            ClockTrustStatus::trusted) {
            clock_confirmed = true;
        }
    }
    if (!recoverRetainedSchedule(retained_slots, retained_schedule)) {
        opta_recovery_fault =
            RecoveryFaultStatus::persisted_state_unavailable;
    } else {
        opta_recovery_fault = RecoveryFaultStatus::clock_unavailable;
    }
    opta_relay_command = RelayCommand::off;
    WiFi.config(network::opta_address, network::opta_netmask, network::opta_address);
    if (WiFi.beginAP(SECRET_SSID, SECRET_PASS) != WL_AP_LISTENING) {
        Serial.println("Failed to start Opta Wi-Fi access point");
        return;
    }
    status_server.begin();
}

void loop() {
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
            if (!request_overflow) {
                request_frame[request_length] = '\0';
                String request(request_frame);
                request.trim();
                if (request == "{\"v\":2,\"type\":\"get_status\"}") {
                    const char* relay =
                        opta_relay_command == RelayCommand::on ? "ON" : "OFF";
                    const char* fault =
                        opta_recovery_fault ==
                                RecoveryFaultStatus::persisted_state_unavailable
                            ? "PERSISTED_STATE_UNAVAILABLE"
                            : opta_recovery_fault ==
                                      RecoveryFaultStatus::clock_unavailable
                                  ? "CLOCK_UNAVAILABLE"
                                  : opta_recovery_fault ==
                                            RecoveryFaultStatus::invalid_clock
                                      ? "INVALID_CLOCK"
                                      : opta_recovery_fault ==
                                                RecoveryFaultStatus::
                                                    invalid_persisted_schedule
                                          ? "INVALID_PERSISTED_SCHEDULE"
                                          : "NONE";
                    char response[160];
                    snprintf(
                        response,
                        sizeof(response),
                        "{\"v\":2,\"relay_command\":\"%s\",\"fault\":\"%s\","
                        "\"pump_operation\":\"UNCONFIRMED\"}",
                        relay,
                        fault);
                    status_client.println(response);
                } else {
                    unsigned int year = 0;
                    unsigned int month = 0;
                    unsigned int day = 0;
                    unsigned int weekday = 0;
                    unsigned int minute = 0;
                    if (sscanf(
                            request.c_str(),
                            "{\"v\":2,\"type\":\"confirm_time\",\"year\":%u,"
                            "\"month\":%u,\"day\":%u,\"weekday\":%u,"
                            "\"minute\":%u}",
                            &year,
                            &month,
                            &day,
                            &weekday,
                            &minute) == 5) {
                        confirmed_clock = {
                            static_cast<uint16_t>(year),
                            static_cast<uint8_t>(month),
                            static_cast<uint8_t>(day),
                            static_cast<uint8_t>(weekday),
                            static_cast<uint16_t>(minute)
                        };
                        trusted_clock = {
                            true,
                            confirmed_clock.year,
                            confirmed_clock.month,
                            confirmed_clock.day,
                            confirmed_clock.weekday,
                            confirmed_clock.minute_of_day
                        };
                        clock_confirmed = true;
                        tm calendar = {};
                        calendar.tm_year =
                            static_cast<int>(confirmed_clock.year) - 1900;
                        calendar.tm_mon =
                            static_cast<int>(confirmed_clock.month) - 1;
                        calendar.tm_mday =
                            confirmed_clock.day;
                        calendar.tm_hour =
                            confirmed_clock.minute_of_day / 60;
                        calendar.tm_min =
                            confirmed_clock.minute_of_day % 60;
                        const time_t epoch = mktime(&calendar);
                        set_time(epoch);
                        reevaluateConfirmedClock();
                    }
                }
            }
            request_length = 0;
            request_overflow = false;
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
