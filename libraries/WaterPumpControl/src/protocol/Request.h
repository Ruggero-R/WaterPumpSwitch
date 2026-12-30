#pragma once

#include "Protocol.h"

#include <cstring>

namespace water_pump {

struct JsonCursor {
    JsonCursor(const char* input, size_t input_length)
        : text(input), length(input_length), position(0) {}

    void skipWhitespace() {
        while (position < length &&
               (text[position] == ' ' || text[position] == '\t' ||
                text[position] == '\r' || text[position] == '\n')) {
            ++position;
        }
    }

    bool take(char expected) {
        skipWhitespace();
        if (position >= length || text[position] != expected)
            return false;
        ++position;
        return true;
    }

    bool string(const char*& value, size_t& value_length) {
        if (!take('"'))
            return false;
        const size_t start = position;
        while (position < length && text[position] != '"') {
            if (text[position] == '\\' ||
                static_cast<unsigned char>(text[position]) < 0x20) {
                return false;
            }
            ++position;
        }
        if (position == length)
            return false;
        value = text + start;
        value_length = position++ - start;
        return true;
    }

    bool stringEquals(const char* expected) {
        const char* value;
        size_t value_length;
        return string(value, value_length) &&
               value_length == strlen(expected) &&
               memcmp(value, expected, value_length) == 0;
    }

    bool literal(const char* expected) {
        skipWhitespace();
        const size_t size = strlen(expected);
        if (size > length - position ||
            memcmp(text + position, expected, size) != 0) {
            return false;
        }
        position += size;
        return true;
    }

    bool number(uint32_t& value) {
        skipWhitespace();
        if (position >= length || text[position] < '0' ||
            text[position] > '9') {
            return false;
        }
        value = 0;
        do {
            const auto digit = static_cast<uint8_t>(text[position++] - '0');
            if (value > (UINT32_MAX - digit) / 10)
                return false;
            value = value * 10 + digit;
        } while (position < length &&
                 text[position] >= '0' && text[position] <= '9');
        return true;
    }

    bool time(uint16_t& minute, bool allow_end_of_day) {
        const char* value;
        size_t value_length;
        return string(value, value_length) &&
               parseScheduleTime(value, value_length, minute) &&
               (allow_end_of_day || minute < minutes_per_day);
    }

    bool finished() {
        skipWhitespace();
        return position == length;
    }

    const char* text;
    size_t length;
    size_t position;
};

enum class RequestType {
    unknown, ui, get_status, get_schedule, schedule_edit, schedule_copy,
    manual_override, preview_override, cancel_override, confirm_time,
    bypass_feedback, acknowledge_bypass
};

RequestType readRequestHeader(JsonCursor& json, uint32_t& version);

struct RequestInspection {
    RequestType type;
    bool valid_bypass;
    bool bypass_active;
};

RequestInspection inspectUnorderedRequest(JsonCursor json);

}
