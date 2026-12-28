#pragma once

#include <ctime>

extern time_t fake_rtc_time;

inline void set_time(time_t value) { fake_rtc_time = value; }
