#pragma once

#include <string>

#include "WiFi.h"

extern std::string fake_display_text;

class GigaDisplay_GFX {
public:
    void begin() {}
    void setRotation(int) {}
    void startBuffering() {}
    void endBuffering() {}
    void fillScreen(uint16_t) {}
    void fillRect(int, int, int, int, uint16_t) {}
    void fillRoundRect(int, int, int, int, int, uint16_t) {}
    void drawRoundRect(int, int, int, int, int, uint16_t) {}
    void setTextColor(uint16_t) {}
    void setTextSize(int) {}
    void setCursor(int, int) {}
    void print(const char* value) { fake_display_text += value; }
};
