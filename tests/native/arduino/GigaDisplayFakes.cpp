#include "Arduino_GigaDisplayTouch.h"
#include "Arduino_GigaDisplay_GFX.h"

bool fake_touch_pressed = false;
GDTpoint_t fake_touch_point = {};
std::string fake_display_text;
uint16_t fake_display_text_color = 0;
std::vector<FakeDisplayText> fake_display_text_items;
