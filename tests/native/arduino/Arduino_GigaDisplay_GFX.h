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
struct FakeDisplayText {
    int x;
    int y;
    int size;
    std::string value;
};
extern std::vector<FakeDisplayLine> fake_display_lines;
extern std::vector<FakeDisplayText> fake_display_text_items;

class GigaDisplay_GFX {
public:
    void begin() {}
    void setRotation(int) {}
    void startBuffering() {}
    void endBuffering() {}
    void fillScreen(uint16_t) {
        fake_display_lines.clear();
        fake_display_text_items.clear();
    }
    void fillRect(int, int, int, int, uint16_t) {}
    void fillRoundRect(int, int, int, int, int, uint16_t) {}
    void drawRoundRect(int, int, int, int, int, uint16_t) {}
    void drawCircle(int, int, int, uint16_t) {}
    void drawLine(int x, int y, int, int, uint16_t) {
        fake_display_lines.push_back({x, y});
    }
    void setTextColor(uint16_t color) { fake_display_text_color = color; }
    void setTextSize(int size) { size_ = size; }
    void setCursor(int x, int y) { x_ = x; y_ = y; }
    void print(const char* value) {
        fake_display_text += value;
        fake_display_text_items.push_back({x_, y_, size_, value});
    }

private:
    int x_ = 0;
    int y_ = 0;
    int size_ = 1;
};
