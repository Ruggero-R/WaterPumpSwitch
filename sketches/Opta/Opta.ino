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
SwitchingFaultStatus opta_switching_fault = SwitchingFaultStatus::none;
RetainedScheduleSlot retained_slots[2] = {};
ScheduleState retained_schedule;
CalendarClock confirmed_clock = {0, 0, 0, 0, 0};
TrustedClockState trusted_clock = {false, 0, 0, 0, 0, 0};
bool clock_confirmed = false;
bool retained_clock_storage_ready = true;
ManualOverrideState manual_override = {};
MaintenanceBypassStatus opta_bypass_status =
    MaintenanceBypassStatus::none;
bool opta_bypass_button_pressed = false;
uint32_t opta_bypass_press_started_ms = 0;
bool opta_bypass_long_press_active = false;
bool schedule_migrated_from_legacy = false;
ScheduleState migrated_legacy_schedule;
uint32_t migrated_legacy_sequence = 0;
uint32_t last_client_activity_ms = 0;
char request_frame[384];
size_t request_length = 0;
bool request_overflow = false;
bool ui_request = false;
uint32_t ui_request_id = 0;

struct JsonCursor {
    JsonCursor(const char* input, size_t input_length)
        : text(input), length(input_length), position(0) {}

    void skipWhitespace() {
        while (position < length &&
               (text[position] == ' ' || text[position] == '\t' ||
                text[position] == '\r' || text[position] == '\n')) {
            ++position;
        }
    }

    bool take(char expected) {
        skipWhitespace();
        if (position >= length || text[position] != expected) {
            return false;
        }
        ++position;
        return true;
    }

    bool stringEquals(const char* expected) {
        skipWhitespace();
        if (position >= length || text[position++] != '"') {
            return false;
        }
        const size_t start = position;
        while (position < length && text[position] != '"') {
            if (text[position] == '\\' ||
                static_cast<unsigned char>(text[position]) < 0x20) {
                return false;
            }
            ++position;
        }
        if (position >= length) {
            return false;
        }
        const size_t value_length = position - start;
        ++position;
        return value_length == strlen(expected) &&
               memcmp(text + start, expected, value_length) == 0;
    }

    bool number(uint32_t& value) {
        skipWhitespace();
        if (position >= length || text[position] < '0' ||
            text[position] > '9') {
            return false;
        }
        value = 0;
        do {
            const uint8_t digit =
                static_cast<uint8_t>(text[position++] - '0');
            if (value > (UINT32_MAX - digit) / 10) {
                return false;
            }
            value = value * 10 + digit;
        } while (position < length &&
                 text[position] >= '0' && text[position] <= '9');
        return true;
    }

    bool time(uint16_t& minute, bool allow_end_of_day) {
        skipWhitespace();
        if (position + 7 > length || text[position++] != '"') {
            return false;
        }
        const char* value = text + position;
        if (value[5] != '"' || value[2] != ':' ||
            value[0] < '0' || value[0] > '9' ||
            value[1] < '0' || value[1] > '9' ||
            value[3] < '0' || value[3] > '9' ||
            value[4] < '0' || value[4] > '9') {
            return false;
        }
        const uint8_t hour =
            static_cast<uint8_t>((value[0] - '0') * 10 + value[1] - '0');
        const uint8_t minute_part =
            static_cast<uint8_t>((value[3] - '0') * 10 + value[4] - '0');
        if (minute_part > 59 ||
            hour > 24 ||
            (hour == 24 && (!allow_end_of_day || minute_part != 0))) {
            return false;
        }
        minute = static_cast<uint16_t>(hour * 60 + minute_part);
        position += 6;
        return true;
    }

    bool finished() {
        skipWhitespace();
        return position == length;
    }

    const char* text;
    size_t length;
    size_t position;
};

bool beginScheduleRequest(JsonCursor& json, const char* type) {
    uint32_t version = 0;
    return json.take('{') &&
           json.stringEquals("v") && json.take(':') &&
           json.number(version) && version == 2 &&
           json.take(',') && json.stringEquals("type") &&
           json.take(':') && json.stringEquals(type);
}

bool unwrapUiRequest(char* frame, size_t& length, uint32_t& id) {
    JsonCursor json(frame, length);
    if (!beginScheduleRequest(json, "ui") ||
        !json.take(',') || !json.stringEquals("id") ||
        !json.take(':') || !json.number(id) || id == 0 ||
        !json.take(',') || !json.stringEquals("payload") ||
        !json.take(':')) {
        return false;
    }
    json.skipWhitespace();
    if (json.position >= length || frame[json.position] != '{' ||
        length < json.position + 3 || frame[length - 1] != '}' ||
        frame[length - 2] != '}') {
        return false;
    }
    length -= json.position + 1;
    memmove(frame, frame + json.position, length);
    frame[length] = '\0';
    return true;
}

void sendResponse(const char* response) {
    if (!ui_request) {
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

bool parseScheduleRead(
    const char* frame,
    size_t length,
    uint8_t& weekday) {
    JsonCursor json(frame, length);
    uint32_t value = 0;
    if (!beginScheduleRequest(json, "get_schedule") ||
        !json.take(',') || !json.stringEquals("weekday") ||
        !json.take(':') || !json.number(value) || value > 6 ||
        !json.take('}') || !json.finished()) {
        return false;
    }
    weekday = static_cast<uint8_t>(value);
    return true;
}

bool parseScheduleEdit(
    const char* frame,
    size_t length,
    ScheduleRequest& request,
    bool& too_many_periods) {
    JsonCursor json(frame, length);
    uint32_t weekday = 0;
    if (!beginScheduleRequest(json, "schedule_edit") ||
        !json.take(',') || !json.stringEquals("weekday") ||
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
    const char* frame,
    size_t length,
    uint8_t& source_weekday,
    uint8_t target_weekdays[7],
    uint8_t& target_count) {
    JsonCursor json(frame, length);
    uint32_t source = 0;
    if (!beginScheduleRequest(json, "schedule_copy") ||
        !json.take(',') || !json.stringEquals("source_weekday") ||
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
    const char* frame,
    size_t length,
    const char* request_type,
    ManualOverrideRequest& request) {
    JsonCursor json(frame, length);
    uint32_t value = 0;
    if (!beginScheduleRequest(json, request_type) ||
        !json.take(',') || !json.stringEquals("mode") ||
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

bool parseCancelOverrideRequest(const char* frame, size_t length) {
    JsonCursor json(frame, length);
    return beginScheduleRequest(json, "cancel_override") &&
        json.take('}') && json.finished();
}

bool newestRetainedScheduleSlot(
    RetainedScheduleSlot& newest,
    uint8_t& newest_index) {
    bool found = false;
    for (uint8_t index = 0; index < 2; ++index) {
        RetainedScheduleSlot candidate[2] = {
            retained_slots[index], {}
        };
        ScheduleState recovered;
        if (recoverRetainedSchedule(candidate, recovered) &&
            (!found || candidate[0].sequence > newest.sequence)) {
            newest = candidate[0];
            newest_index = index;
            found = true;
        }
    }
    return found;
}

struct LegacyScheduleRequest {
    uint8_t weekday;
    uint16_t start_minute;
    uint16_t end_minute;
};

struct LegacyRetainedScheduleSlot {
    uint32_t sequence;
    uint16_t format_version;
    LegacyScheduleRequest schedule;
    uint32_t checksum;
    uint8_t occupied;
};

static_assert(sizeof(LegacyRetainedScheduleSlot) == 20,
              "Unexpected legacy retained schedule layout");

uint32_t legacyScheduleChecksum(
    const LegacyRetainedScheduleSlot& slot) {
    uint32_t checksum = 2166136261u;
    const uint32_t values[] = {
        slot.sequence,
        slot.format_version,
        slot.schedule.weekday,
        slot.schedule.start_minute,
        slot.schedule.end_minute
    };
    for (uint8_t index = 0; index < 5; ++index) {
        for (uint8_t byte = 0; byte < 4; ++byte) {
            checksum ^= (values[index] >> (byte * 8)) & 0xff;
            checksum *= 16777619u;
        }
    }
    return checksum;
}

bool migrateLegacyScheduleSlots(
    const LegacyRetainedScheduleSlot legacy_slots[2],
    RetainedScheduleSlot migrated_slots[2]) {
    migrated_slots[0] = {};
    migrated_slots[1] = {};
    bool migrated = false;
    for (uint8_t index = 0; index < 2; ++index) {
        const LegacyRetainedScheduleSlot& old_slot = legacy_slots[index];
        if (old_slot.occupied != 1 ||
            old_slot.format_version != 1 ||
            old_slot.checksum != legacyScheduleChecksum(old_slot)) {
            continue;
        }
        ScheduleRequest request = {};
        request.weekday = old_slot.schedule.weekday;
        request.period_count = 1;
        request.periods[0] = {
            old_slot.schedule.start_minute,
            old_slot.schedule.end_minute
        };
        ScheduleState schedule;
        if (submitScheduleRequest(schedule, request) !=
            ScheduleRequestStatus::accepted) {
            continue;
        }
        migrated_slots[index] =
            makeRetainedScheduleSlot(old_slot.sequence, schedule);
        migrated = true;
    }
    return migrated;
}

bool prepareRetainedScheduleSlot(
    const ScheduleState& schedule,
    RetainedScheduleSlot& replacement,
    uint8_t& target_index) {
    RetainedScheduleSlot previous = {};
    uint8_t previous_index = 0;
    const bool has_previous =
        newestRetainedScheduleSlot(previous, previous_index);
    target_index = has_previous
        ? static_cast<uint8_t>(1 - previous_index)
        : schedule_migrated_from_legacy ? 1 : 0;
    if (target_index == 1 && !retained_clock_storage_ready) {
        return false;
    }

    uint32_t sequence = has_previous
        ? previous.sequence + 1
        : schedule_migrated_from_legacy
              ? migrated_legacy_sequence + 1
              : 1;
    replacement = makeRetainedScheduleSlot(sequence, schedule);
    return true;
}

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
    if (last_sector == 0 ||
        flash_end - 3 * last_sector < flash.get_flash_start()) {
        return 0;
    }
    return flash_end - 3 * last_sector;
}

uint32_t legacyRetainedClockAddress(mbed::FlashIAP& flash) {
    const uint32_t flash_end =
        flash.get_flash_start() + flash.get_flash_size();
    const uint32_t last_sector =
        flash.get_sector_size(flash_end - 1);
    if (last_sector == 0 ||
        flash_end - 2 * last_sector < flash.get_flash_start()) {
        return 0;
    }
    return flash_end - 2 * last_sector;
}

uint32_t retainedScheduleAddress(
    mbed::FlashIAP& flash,
    uint8_t slot_index) {
    const uint32_t flash_end =
        flash.get_flash_start() + flash.get_flash_size();
    const uint32_t last_sector =
        flash.get_sector_size(flash_end - 1);
    const uint32_t sectors_from_end =
        static_cast<uint32_t>(slot_index) + 1;
    if (slot_index > 1 ||
        last_sector == 0 ||
        flash_end - (sectors_from_end + 1) * last_sector <
            flash.get_flash_start()) {
        return 0;
    }
    return flash_end - sectors_from_end * last_sector;
}

bool saveRetainedClock(const TrustedClockState& clock);

void loadRetainedClock() {
    retained_clock_storage_ready = false;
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
    const bool current_record_valid =
        record.magic == retained_clock_magic &&
        record.format_version == retained_clock_format_version &&
        record.clock.owner_confirmed &&
        record.checksum == retainedClockChecksum(record);
    if (current_record_valid) {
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
        retained_clock_storage_ready = true;
        retained_flash.deinit();
        return;
    }

    const uint32_t legacy_address =
        legacyRetainedClockAddress(retained_flash);
    RetainedClockRecord legacy_record = {};
    if (legacy_address != 0) {
        retained_flash.read(
            &legacy_record, legacy_address, sizeof(legacy_record));
    }
    retained_flash.deinit();

    if (legacy_record.magic != retained_clock_magic ||
        legacy_record.format_version != retained_clock_format_version ||
        !legacy_record.clock.owner_confirmed ||
        legacy_record.checksum != retainedClockChecksum(legacy_record)) {
        retained_clock_storage_ready = true;
        return;
    }
    const CalendarClock clock = {
        legacy_record.clock.year,
        legacy_record.clock.month,
        legacy_record.clock.day,
        legacy_record.clock.weekday,
        legacy_record.clock.minute_of_day
    };
    if (validateClockTrust(clock, legacy_record.clock, true) ==
        ClockTrustStatus::trusted) {
        trusted_clock = legacy_record.clock;
        retained_clock_storage_ready = saveRetainedClock(trusted_clock);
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
        retained_clock_storage_ready = true;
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
    const uint32_t latest_address =
        retainedScheduleAddress(retained_flash, 0);
    const uint32_t previous_address =
        retainedScheduleAddress(retained_flash, 1);
    if (sector_size == 0 ||
        latest_address == 0 ||
        previous_address == 0 ||
        sizeof(RetainedScheduleSlot) > sector_size) {
        retained_flash.deinit();
        return;
    }
    retained_flash.read(
        &retained_slots[0], latest_address, sizeof(retained_slots[0]));
    retained_flash.read(
        &retained_slots[1], previous_address, sizeof(retained_slots[1]));
    ScheduleState recovered;
    if (recoverRetainedSchedule(retained_slots, recovered)) {
        retained_flash.deinit();
        return;
    }

    if (latest_address != 0) {
        LegacyRetainedScheduleSlot legacy_slots[2] = {};
        RetainedScheduleSlot migrated_slots[2] = {};
        retained_flash.read(
            legacy_slots, latest_address, sizeof(legacy_slots));
        if (migrateLegacyScheduleSlots(legacy_slots, migrated_slots) &&
            recoverRetainedSchedule(migrated_slots, recovered)) {
            migrated_legacy_schedule = recovered;
            schedule_migrated_from_legacy = true;
            migrated_legacy_sequence =
                migrated_slots[0].sequence > migrated_slots[1].sequence
                    ? migrated_slots[0].sequence
                    : migrated_slots[1].sequence;
        }
    }
    retained_flash.deinit();
}

bool persistRetainedSchedule(const ScheduleState& schedule) {
    RetainedScheduleSlot replacement = {};
    uint8_t target_index = 0;
    if (!prepareRetainedScheduleSlot(schedule, replacement, target_index)) {
        return false;
    }

    if (retained_flash.init() != 0) {
        return false;
    }
    const uint32_t address =
        retainedScheduleAddress(retained_flash, target_index);
    if (address == 0) {
        retained_flash.deinit();
        return false;
    }
    const uint32_t sector_size =
        retained_flash.get_sector_size(address);
    if (sector_size == 0 || sizeof(replacement) > sector_size) {
        retained_flash.deinit();
        return false;
    }
    const bool written =
        retained_flash.erase(address, sector_size) == 0 &&
        retained_flash.program(&replacement, address, sizeof(replacement)) == 0;
    RetainedScheduleSlot verified = {};
    if (written) {
        retained_flash.read(&verified, address, sizeof(verified));
    }
    retained_flash.deinit();
    RetainedScheduleSlot candidate[2] = {};
    candidate[target_index] = verified;
    ScheduleState verified_schedule;
    if (!written ||
        !recoverRetainedSchedule(candidate, verified_schedule) ||
        verified.checksum != replacement.checksum) {
        return false;
    }
    retained_slots[target_index] = verified;
    schedule_migrated_from_legacy = false;
    migrated_legacy_sequence = 0;
    return true;
}
#endif

#ifndef ARDUINO
bool persistRetainedSchedule(const ScheduleState& schedule) {
    RetainedScheduleSlot replacement = {};
    uint8_t target_index = 0;
    if (!prepareRetainedScheduleSlot(schedule, replacement, target_index)) {
        return false;
    }
    retained_slots[target_index] = replacement;
    schedule_migrated_from_legacy = false;
    migrated_legacy_sequence = 0;
    return true;
}
#endif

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

bool sameLocalMinute(
    const CalendarClock& left,
    const CalendarClock& right) {
    return left.year == right.year &&
        left.month == right.month &&
        left.day == right.day &&
        left.minute_of_day == right.minute_of_day;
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
    const TrustedClockState no_baseline = {false, 0, 0, 0, 0, 0};
    return validateClockTrust(end, no_baseline, true) ==
        ClockTrustStatus::trusted;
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

bool persistAndApplySchedule(
    const ScheduleState& candidate,
    RequestRejectionReason& reason);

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

bool persistAndApplySchedule(
    const ScheduleState& candidate,
    RequestRejectionReason& reason) {
    if (sameSchedule(candidate, retained_schedule)) {
        reason = RequestRejectionReason::none;
        return true;
    }
    if (!persistRetainedSchedule(candidate)) {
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

}

void setup() {
    Serial.begin(115200);
    manual_override = {};
#ifdef ARDUINO
    pinMode(BTN_USER, INPUT_PULLUP);
#endif
#ifdef ARDUINO
    loadRetainedClock();
    loadRetainedScheduleSlots();
#endif
    if (!recoverRetainedSchedule(retained_slots, retained_schedule)) {
        if (schedule_migrated_from_legacy) {
            retained_schedule = migrated_legacy_schedule;
            opta_recovery_fault = RecoveryFaultStatus::clock_unavailable;
        } else {
            opta_recovery_fault =
                RecoveryFaultStatus::persisted_state_unavailable;
        }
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

void refreshMaintenanceBypassButton(bool pressed, uint32_t now_ms) {
    if (pressed && !opta_bypass_button_pressed) {
        opta_bypass_press_started_ms = now_ms;
        opta_bypass_long_press_active = false;
    }
    if (pressed &&
        !opta_bypass_long_press_active &&
        now_ms - opta_bypass_press_started_ms >= 5000) {
        opta_bypass_status = MaintenanceBypassStatus::active;
        opta_bypass_long_press_active = true;
    }
    if (!pressed &&
        opta_bypass_button_pressed &&
        opta_bypass_long_press_active &&
        opta_bypass_status == MaintenanceBypassStatus::active) {
        opta_bypass_status =
            MaintenanceBypassStatus::removal_pending_ack;
    }
    opta_bypass_button_pressed = pressed;
}

void loop() {
#ifdef ARDUINO
    refreshMaintenanceBypassButton(
        digitalRead(BTN_USER) == LOW, millis());
#endif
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
                ui_request = false;
                ui_request_id = 0;
                if (strncmp(request_frame, "{\"v\":2,\"type\":\"ui\",", 19) == 0) {
                    if (!unwrapUiRequest(request_frame, request_length, ui_request_id)) {
                        Serial.println("Invalid UI request");
                        status_client.stop();
                        request_length = 0;
                        request_overflow = false;
                        return;
                    }
                    ui_request = true;
                }
                String request(request_frame);
                request.trim();
                if (strstr(request.c_str(),
                           "\"type\":\"maintenance_bypass_feedback\"") != nullptr ||
                    strstr(request.c_str(),
                           "\"type\":\"bypass_feedback\"") != nullptr) {
                    const bool active =
                        strstr(request.c_str(), "\"active\":true") != nullptr;
                    if (active) {
                        opta_bypass_status = MaintenanceBypassStatus::active;
                    } else if (opta_bypass_status ==
                               MaintenanceBypassStatus::active) {
                        opta_bypass_status =
                            MaintenanceBypassStatus::removal_pending_ack;
                    }
                    reevaluateConfirmedClock();
                    sendResponse(
                        "{\"v\":2,\"type\":\"bypass_ack\",\"result\":\"APPLIED\"}");
                } else if (strstr(request.c_str(),
                                  "\"type\":\"acknowledge_bypass\"") != nullptr ||
                           strstr(request.c_str(),
                                  "\"type\":\"bypass_ack\"") != nullptr ||
                           strstr(request.c_str(),
                                  "\"type\":\"ack_bypass\"") != nullptr) {
                    if (opta_bypass_status ==
                        MaintenanceBypassStatus::removal_pending_ack) {
                        opta_bypass_status = MaintenanceBypassStatus::none;
                        reevaluateConfirmedClock();
                    }
                    sendResponse(
                        "{\"v\":2,\"type\":\"bypass_ack\",\"result\":\"APPLIED\"}");
                } else if (request == "{\"v\":2,\"type\":\"get_status\"}") {
                    const char* relay =
                        opta_relay_command == RelayCommand::on ? "ON" : "OFF";
                    const char* switching_fault =
                        opta_switching_fault == SwitchingFaultStatus::active
                            ? "ACTIVE"
                            : "NONE";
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
                    char response[640];
                    snprintf(
                        response,
                        sizeof(response),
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
                            "\"current_day\":%u,\"current_weekday\":%u,"
                            "\"current_minute\":%u",
                            confirmed_clock.year, confirmed_clock.month,
                            confirmed_clock.day, confirmed_clock.weekday,
                            confirmed_clock.minute_of_day);
                        strncat(response, current_fields,
                                sizeof(response) - strlen(response) - 1);
                    }
                    if (manual_override.active) {
                        char override_fields[112];
                        snprintf(
                            override_fields, sizeof(override_fields),
                            ",\"override_year\":%u,\"override_month\":%u,"
                            "\"override_day\":%u,\"override_minute\":%u",
                            manual_override.end.year, manual_override.end.month,
                            manual_override.end.day,
                            manual_override.end.minute_of_day);
                        strncat(response, override_fields,
                                sizeof(response) - strlen(response) - 1);
                    }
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
                    if (opta_bypass_status != MaintenanceBypassStatus::none) {
                        const char* bypass_status =
                            opta_bypass_status == MaintenanceBypassStatus::active
                                ? "ACTIVE"
                                : "REMOVAL_PENDING_ACK";
                        char bypass_fields[48];
                        snprintf(
                            bypass_fields,
                            sizeof(bypass_fields),
                            ",\"bypass_status\":\"%s\"",
                            bypass_status);
                        strncat(response, bypass_fields,
                                sizeof(response) - strlen(response) - 1);
                    }
                    strncat(response, "}",
                            sizeof(response) - strlen(response) - 1);
                    sendResponse(response);
                } else if (strstr(request.c_str(), "\"get_schedule\"") != nullptr) {
                    uint8_t weekday = 0;
                    if (!parseScheduleRead(
                            request.c_str(), request.length(), weekday)) {
                        sendResponse(
                            "{\"v\":2,\"type\":\"schedule_day\",\"result\":\"REJECTED\"}");
                    } else {
                        char response[192];
                        size_t used = snprintf(
                            response, sizeof(response),
                            "{\"v\":2,\"type\":\"schedule_day\",\"weekday\":%u,"
                            "\"configured\":%s,\"periods\":[",
                            weekday,
                            retained_schedule.configured ? "true" : "false");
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
                } else if (strstr(request.c_str(), "\"schedule_edit\"") != nullptr) {
                    ScheduleRequest edit = {};
                    bool too_many_periods = false;
                    RequestRejectionReason reason =
                        RequestRejectionReason::invalid_request;
                    const bool parsed = parseScheduleEdit(
                        request.c_str(), request.length(), edit,
                        too_many_periods);
                    const bool applied = parsed &&
                        applyScheduleEdit(edit, too_many_periods, reason);
                    sendRequestAck("schedule_ack", applied, reason);
                } else if (strstr(request.c_str(), "\"schedule_copy\"") != nullptr) {
                    uint8_t source_weekday = 0;
                    uint8_t target_weekdays[7] = {};
                    uint8_t target_count = 0;
                    RequestRejectionReason reason =
                        RequestRejectionReason::invalid_request;
                    const bool parsed = parseScheduleCopy(
                        request.c_str(), request.length(), source_weekday,
                        target_weekdays, target_count);
                    const bool applied = parsed &&
                        applyScheduleCopy(
                            source_weekday, target_weekdays, target_count,
                            reason);
                    sendRequestAck("schedule_ack", applied, reason);
                } else if (strstr(request.c_str(), "\"manual_override\"") != nullptr) {
                    ManualOverrideRequest override_request = {};
                    RequestRejectionReason reason =
                        RequestRejectionReason::invalid_request;
                    const bool applied =
                        parseManualOverrideRequest(
                            request.c_str(), request.length(),
                            "manual_override", override_request) &&
                        applyManualOverride(override_request, reason);
                    sendRequestAck("override_ack", applied, reason);
                } else if (strstr(request.c_str(), "\"preview_override\"") != nullptr) {
                    ManualOverrideRequest override_request = {};
                    CalendarClock end = {};
                    const bool ready =
                        parseManualOverrideRequest(
                            request.c_str(), request.length(),
                            "preview_override", override_request) &&
                        clock_confirmed &&
                        sameLocalMinute(
                            override_request.expected_clock, confirmed_clock) &&
                        manualOverrideAvailable() &&
                        resolveManualOverrideEnd(override_request, end);
                    if (ready) {
                        char preview[160];
                        snprintf(
                            preview, sizeof(preview),
                            "{\"v\":2,\"type\":\"override_preview\","
                            "\"result\":\"READY\",\"end_year\":%u,"
                            "\"end_month\":%u,\"end_day\":%u,"
                            "\"end_weekday\":%u,\"end_minute\":%u}",
                            end.year, end.month, end.day,
                            end.weekday, end.minute_of_day);
                        sendResponse(preview);
                    } else {
                        sendResponse(
                            "{\"v\":2,\"type\":\"override_preview\","
                            "\"result\":\"REJECTED\"}");
                    }
                } else if (strstr(request.c_str(), "\"cancel_override\"") != nullptr) {
                    const bool parsed = parseCancelOverrideRequest(
                        request.c_str(), request.length());
                    if (parsed) {
                        cancelManualOverride();
                    }
                    sendRequestAck(
                        "override_ack", parsed,
                        parsed ? RequestRejectionReason::none
                               : RequestRejectionReason::invalid_request);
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
                                sendResponse(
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
                            sendResponse(
                                "{\"v\":2,\"type\":\"confirm_time_ack\","
                                "\"result\":\"APPLIED\"}");
                            }
                        } else {
                            sendResponse(
                                "{\"v\":2,\"type\":\"confirm_time_ack\","
                                "\"result\":\"REJECTED\"}");
                        }
                    } else {
                        sendResponse(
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
