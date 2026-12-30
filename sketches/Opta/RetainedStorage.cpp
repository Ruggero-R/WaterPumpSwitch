#include "RetainedStorage.h"
#include "RetainedStorageDetail.h"

#ifdef ARDUINO
#include <FlashIAP.h>
#endif

namespace water_pump {
namespace opta_retained {
namespace detail {

static_assert(sizeof(RetainedScheduleSlot) == 144,
              "Unexpected retained schedule layout");

#ifdef ARDUINO
namespace {
#endif
RetainedScheduleSlot retained_slots[2] = {};
bool retained_clock_storage_ready = true;
bool schedule_migrated_from_legacy = false;
ScheduleState migrated_legacy_schedule;
uint32_t migrated_legacy_sequence = 0;
#ifdef ARDUINO
}
#endif

namespace {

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

uint32_t legacyScheduleChecksum(const LegacyRetainedScheduleSlot& slot) {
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
namespace {

mbed::FlashIAP retained_flash;

struct RetainedClockRecord {
    uint32_t magic;
    uint16_t format_version;
    TrustedClockState clock;
    uint32_t checksum;
};

static_assert(sizeof(RetainedClockRecord) == 20,
              "Unexpected retained clock layout");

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

void loadRetainedClock(TrustedClockState& trusted_clock) {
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
        retained_clock_storage_ready = saveClock(trusted_clock);
    }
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
    retained_flash.deinit();
}

}
#endif

}

bool load(ScheduleState& schedule, TrustedClockState& clock) {
    using namespace detail;
#ifdef ARDUINO
    // The legacy clock shares schedule slot 1 until it can be migrated.
    loadRetainedClock(clock);
    loadRetainedScheduleSlots();
#else
    (void)clock;
#endif
    if (recoverRetainedSchedule(retained_slots, schedule)) {
        return true;
    }
    if (!schedule_migrated_from_legacy) {
        return false;
    }
    schedule = migrated_legacy_schedule;
    return true;
}

bool saveClock(const TrustedClockState& clock) {
#ifdef ARDUINO
    using namespace detail;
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
    const bool written =
        retained_flash.erase(address, sector_size) == 0 &&
        retained_flash.program(&record, address, sizeof(record)) == 0;
    retained_flash.deinit();
    if (written) {
        retained_clock_storage_ready = true;
    }
    return written;
#else
    (void)clock;
    return true;
#endif
}

bool saveSchedule(const ScheduleState& schedule) {
    using namespace detail;
    RetainedScheduleSlot replacement = {};
    uint8_t target_index = 0;
    if (!prepareRetainedScheduleSlot(schedule, replacement, target_index)) {
        return false;
    }

#ifdef ARDUINO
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
#else
    retained_slots[target_index] = replacement;
#endif
    schedule_migrated_from_legacy = false;
    migrated_legacy_sequence = 0;
    return true;
}

}
}
