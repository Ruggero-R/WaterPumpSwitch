#pragma once

#include <cstdint>

struct GDTpoint_t {
    uint16_t x;
    uint16_t y;
};

extern bool fake_touch_pressed;
extern GDTpoint_t fake_touch_point;

class Arduino_GigaDisplayTouch {
public:
    bool begin() { return true; }
    uint8_t getTouchPoints(GDTpoint_t* points) {
        if (!fake_touch_pressed) return 0;
        points[0] = fake_touch_point;
        return 1;
    }
};
