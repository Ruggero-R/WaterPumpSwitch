#include <boards/OptaAdapter.h>
#include <boards/NetworkConfig.h>
#include <WaterPumpCredentials.h>

#include <WiFi.h>
#include <WiFiClient.h>
#include <WiFiServer.h>
#include <cstdio>
#include <cstring>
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

struct RetainedClockRecord {
    uint32_t magic;
    uint16_t format_version;
    TrustedClockState clock;
    uint32_t checksum;
};

const uint32_t retained_clock_magic = 0x57504354u;
const uint16_t retained_clock_format_version = 1;

uint32_t retainedClockChecksum(const RetainedClockRecord& record) {
    uint32_t checksum = 2166136261u;
    const uint32_t values[] = {
        record.magic,
        record.format_version,
        record.clock.owner_confirmed,
        record.clock.year,
        record.clock.month,
        record.clock.day,
        record.clock.weekday,
        record.clock.minute_of_day
    };
    for (uint8_t index = 0;
         index < sizeof(values) / sizeof(values[0]);
         ++index) {
        for (uint8_t byte = 0; byte < 4; ++byte) {
            checksum ^= (values[index] >> (byte * 8)) & 0xff;
            checksum *= 16777619u;
        }
    }
    return checksum;
}

uint32_t retainedClockAddress(mbed::FlashIAP& flash) {
    const uint32_t flash_end =
        flash.get_flash_start() + flash.get_flash_size();
    const uint32_t last_sector =
        flash.get_sector_size(flash_end - 1);
    if (last_sector == 0 || flash_end - 2 * last_sector < flash.get_flash_start()) {
        return 0;
    }
    return flash_end - 2 * last_sector;
}

void loadRetainedClock() {
    if (retained_flash.init() != 0) {
        return;
    }
    const uint32_t address = retainedClockAddress(retained_flash);
    if (address == 0) {
        retained_flash.deinit();
        return;
    }
    RetainedClockRecord record = {};
    retained_flash.read(&record, address, sizeof(record));
    retained_flash.deinit();
    if (record.magic != retained_clock_magic ||
        record.format_version != retained_clock_format_version ||
        !record.clock.owner_confirmed ||
        record.checksum != retainedClockChecksum(record)) {
        return;
    }
    const CalendarClock clock = {
        record.clock.year,
        record.clock.month,
        record.clock.day,
        record.clock.weekday,
        record.clock.minute_of_day
    };
    if (validateClockTrust(clock, record.clock, true) ==
        ClockTrustStatus::trusted) {
        trusted_clock = record.clock;
    }
}

bool saveRetainedClock(const TrustedClockState& clock) {
    if (retained_flash.init() != 0) {
        return false;
    }
    const uint32_t address = retainedClockAddress(retained_flash);
    if (address == 0) {
        retained_flash.deinit();
        return false;
    }
    RetainedClockRecord record = {
        retained_clock_magic,
        retained_clock_format_version,
        clock,
        0
    };
    record.checksum = retainedClockChecksum(record);
    const uint32_t sector_size =
        retained_flash.get_sector_size(address);
    if (sector_size == 0) {
        retained_flash.deinit();
        return false;
    }
    if (retained_flash.erase(address, sector_size) == 0) {
        if (retained_flash.program(&record, address, sizeof(record)) != 0) {
            retained_flash.deinit();
            return false;
        }
        retained_flash.deinit();
        return true;
    }
    retained_flash.deinit();
    return false;
}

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

}

void setup() {
    Serial.begin(115200);
#ifdef ARDUINO
    loadRetainedScheduleSlots();
    loadRetainedClock();
#endif
    if (!recoverRetainedSchedule(retained_slots, retained_schedule)) {
        opta_recovery_fault =
            RecoveryFaultStatus::persisted_state_unavailable;
    } else {
        opta_recovery_fault = RecoveryFaultStatus::clock_unavailable;
    }
    opta_relay_command = RelayCommand::off;
    clock_confirmed = false;
    refreshClockFromRtc();
    WiFi.config(network::opta_address, network::opta_netmask, network::opta_address);
    if (WiFi.beginAP(SECRET_SSID, SECRET_PASS) != WL_AP_LISTENING) {
        Serial.println("Failed to start Opta Wi-Fi access point");
        return;
    }
    status_server.begin();
}

void loop() {
    refreshClockFromRtc();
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
                    NextScheduleTransition next = {
                        false,
                        {0, 0, 0, 0, 0},
                        RelayCommand::off
                    };
                    if (clock_confirmed) {
                        next = findNextScheduleTransition(
                            retained_schedule,
                            confirmed_clock);
                    }
                    char response[256];
                    snprintf(
                        response,
                        sizeof(response),
                        "{\"v\":2,\"relay_command\":\"%s\",\"fault\":\"%s\","
                        "\"pump_operation\":\"UNCONFIRMED\","
                        "\"clock_status\":\"%s\",\"next_present\":%s",
                        relay,
                        fault,
                        clock_confirmed ? "TRUSTED" : "UNTRUSTED",
                        next.has_transition ? "true" : "false");
                    if (next.has_transition) {
                        char next_fields[160];
                        snprintf(
                            next_fields,
                            sizeof(next_fields),
                            ",\"next_year\":%u,\"next_month\":%u,"
                            "\"next_day\":%u,\"next_weekday\":%u,"
                            "\"next_minute\":%u,\"next_relay\":\"%s\"",
                            next.clock.year,
                            next.clock.month,
                            next.clock.day,
                            next.clock.weekday,
                            next.clock.minute_of_day,
                            next.relay_command == RelayCommand::on
                                ? "ON"
                                : "OFF");
                        strncat(response, next_fields,
                                sizeof(response) - strlen(response) - 1);
                    }
                    strncat(response, "}",
                            sizeof(response) - strlen(response) - 1);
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
                        const CalendarClock candidate = {
                            static_cast<uint16_t>(year),
                            static_cast<uint8_t>(month),
                            static_cast<uint8_t>(day),
                            static_cast<uint8_t>(weekday),
                            static_cast<uint16_t>(minute)
                        };
                        const ClockTrustStatus trust =
                            validateClockTrust(candidate, trusted_clock, true);
                        if (trust == ClockTrustStatus::trusted) {
                            const TrustedClockState candidate_trusted = {
                                true,
                                candidate.year,
                                candidate.month,
                                candidate.day,
                                candidate.weekday,
                                candidate.minute_of_day
                            };
                            bool applied = true;
#ifdef ARDUINO
                            applied = saveRetainedClock(candidate_trusted);
#endif
                            if (!applied) {
                                status_client.println(
                                    "{\"v\":2,\"type\":\"confirm_time_ack\","
                                    "\"result\":\"REJECTED\"}");
                            } else {
                            confirmed_clock = candidate;
                            trusted_clock = candidate_trusted;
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
                            status_client.println(
                                "{\"v\":2,\"type\":\"confirm_time_ack\","
                                "\"result\":\"APPLIED\"}");
                            }
                        } else {
                            status_client.println(
                                "{\"v\":2,\"type\":\"confirm_time_ack\","
                                "\"result\":\"REJECTED\"}");
                        }
                    } else {
                        status_client.println(
                            "{\"v\":2,\"type\":\"confirm_time_ack\","
                            "\"result\":\"REJECTED\"}");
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
