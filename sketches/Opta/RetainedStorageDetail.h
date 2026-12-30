#pragma once

#include <control/Control.h>

namespace water_pump {
namespace opta_retained {
namespace detail {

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

#ifndef ARDUINO
// Native fixture seam: seed the in-memory records and simulate migration state.
extern RetainedScheduleSlot retained_slots[2];
extern bool retained_clock_storage_ready;
extern bool schedule_migrated_from_legacy;
extern ScheduleState migrated_legacy_schedule;
extern uint32_t migrated_legacy_sequence;

bool migrateLegacyScheduleSlots(
    const LegacyRetainedScheduleSlot legacy_slots[2],
    RetainedScheduleSlot migrated_slots[2]);
bool prepareRetainedScheduleSlot(
    const ScheduleState& schedule,
    RetainedScheduleSlot& replacement,
    uint8_t& target_index);
#endif

}
}
}
