#pragma once

#include <ctime>
#include "WiFi.h"

extern time_t fake_rtc_time;
void runFakeWifiAttempt();

inline void set_time(time_t value) { fake_rtc_time = value; }

const int osOK = 0;
const int osPriorityNormal = 0;
const uint32_t osFlagsErrorTimeout = 0xFFFFFFFEU;

namespace mbed {
inline void (*callback(void (*function)()))() { return function; }
}

namespace rtos {
class Thread {
public:
    Thread(int, int) {}
    int start(void (*)()) { return osOK; }
};

class EventFlags {
public:
    uint32_t set(uint32_t flags) {
        if (fakeNetwork.wifi_auto_complete) {
            runFakeWifiAttempt();
        }
        return flags;
    }
    uint32_t wait_any(uint32_t flags, uint32_t = 0) { return flags; }
};
}
