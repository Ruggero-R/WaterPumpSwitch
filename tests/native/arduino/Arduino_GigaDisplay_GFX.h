#pragma once

#include <stdint.h>
#include <string>
#include <vector>

#include "WiFi.h"

extern std::string fake_display_text;
extern uint16_t fake_display_text_color;
struct FakeDisplayText {
    int x;
    int y;
    int size;
    std::string value;
    int width;
    int height;
    uint16_t color;
};
extern std::vector<FakeDisplayText> fake_display_text_items;

struct GFXfont {
    uint8_t average_width;
    uint8_t height;
};
// shortcut: approximate font metrics for native layout checks; verify actual glyphs on the GIGA.
constexpr GFXfont FreeSans9pt7b{8, 15};
constexpr GFXfont FreeSans12pt7b{12, 20};
constexpr GFXfont FreeSansBold9pt7b{9, 15};
constexpr GFXfont FreeSansBold12pt7b{13, 20};
constexpr GFXfont FreeSansBold18pt7b{22, 27};
constexpr GFXfont FreeSansBold24pt7b{29, 36};
constexpr GFXfont FreeMonoBold12pt7b{14, 16};
constexpr GFXfont FreeMonoBold18pt7b{20, 23};
constexpr GFXfont FreeMonoBold24pt7b{27, 31};

class GigaDisplay_GFX {
public:
    void begin() {}
    void setRotation(int) {}
    void startBuffering() {}
    void endBuffering() {}
    void fillScreen(uint16_t) {
        fake_display_text_items.clear();
    }
    void fillRect(int, int, int, int, uint16_t) {}
    void fillRoundRect(int, int, int, int, int, uint16_t) {}
    void drawRoundRect(int, int, int, int, int, uint16_t) {}
    void drawCircle(int, int, int, uint16_t) {}
    void drawLine(int, int, int, int, uint16_t) {}
    void setTextColor(uint16_t color) { fake_display_text_color = color; }
    void setTextSize(int size) { size_ = size; }
    void setFont(const GFXfont* font) { font_ = font; }
    void getTextBounds(const char* value, int16_t x, int16_t y,
                       int16_t* left, int16_t* top, uint16_t* width, uint16_t* height) {
        *height = size_ * (font_ ? font_->height : 8);
        *width = std::char_traits<char>::length(value) * size_ * (font_ ? font_->average_width : 6);
        *left = x;
        *top = font_ ? y - *height : y;
    }
    void setCursor(int x, int y) { x_ = x; y_ = y; }
    void print(const char* value) {
        int16_t left, top;
        uint16_t width, height;
        getTextBounds(value, x_, y_, &left, &top, &width, &height);
        fake_display_text += value;
        fake_display_text_items.push_back({left, top, size_, value, width, height, fake_display_text_color});
    }

private:
    int x_ = 0;
    int y_ = 0;
    int size_ = 1;
    const GFXfont* font_ = nullptr;
};
