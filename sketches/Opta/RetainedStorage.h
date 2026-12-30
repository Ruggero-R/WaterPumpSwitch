#pragma once

#include <control/Control.h>

namespace water_pump {
namespace opta_retained {

// Recover the clock if valid; return whether a valid schedule was recovered.
bool load(ScheduleState& schedule, TrustedClockState& clock);
bool saveClock(const TrustedClockState& clock);
bool saveSchedule(const ScheduleState& schedule);

}
}
