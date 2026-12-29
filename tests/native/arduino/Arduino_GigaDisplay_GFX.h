#pragma once

#include <stdint.h>
#include <string>
#include <vector>

#include "WiFi.h"

extern std::string fake_display_text;
extern uint16_t fake_display_text_color;
struct FakeDisplayLine {
    int x;
    int y;
};
extern std::vector<FakeDisplayLine> fake_display_lines;

class GigaDisplay_GFX {
public:
    void begin() {}
    void setRotation(int) {}
    void startBuffering() {}
    void endBuffering() {}
    void fillScreen(uint16_t) { fake_display_lines.clear(); }
    void fillRect(int, int, int, int, uint16_t) {}
    void fillRoundRect(int, int, int, int, int, uint16_t) {}
    void drawRoundRect(int, int, int, int, int, uint16_t) {}
    void drawCircle(int, int, int, uint16_t) {}
    void drawLine(int x, int y, int, int, uint16_t) {
        fake_display_lines.push_back({x, y});
    }
    void setTextColor(uint16_t color) { fake_display_text_color = color; }
    void setTextSize(int) {}
    void setCursor(int, int) {}
    void print(const char* value) { fake_display_text += value; }
};
