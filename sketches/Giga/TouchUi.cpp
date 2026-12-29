#include "TouchUi.h"

#include <cstdio>
#include <cstring>

using namespace water_pump;

namespace {

const uint16_t background = 0x0841;
const uint16_t panel = 0x18e3;
const uint16_t accent = 0x04f7;
const uint16_t white = 0xffff;
const uint16_t muted = 0xbdf7;
const uint16_t warning = 0xfd20;
const uint32_t touch_release_ms = 100;
const char* const weekdays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

bool inside(int x, int y, int left, int top, int width, int height) {
    return x >= left && x < left + width && y >= top && y < top + height;
}

void text(GigaDisplay_GFX& display, int x, int y, const char* value,
          uint8_t size = 2, uint16_t color = white) {
    display.setTextColor(color);
    display.setTextSize(size);
    display.setCursor(x, y);
    display.print(value);
}

void button(GigaDisplay_GFX& display, int x, int y, int width, int height,
            const char* label, bool selected = false) {
    display.fillRoundRect(x, y, width, height, 7, selected ? accent : panel);
    display.drawRoundRect(x, y, width, height, 7, selected ? accent : muted);
    text(display, x + 12, y + (height - 16) / 2, label, 2,
         selected ? background : white);
}

bool validDate(const CalendarClock& clock) {
    if (clock.year < 2026 || clock.year > 2100 || clock.month < 1 ||
        clock.month > 12 || clock.day < 1 || clock.minute_of_day >= 1440) {
        return false;
    }
    const uint8_t lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    uint8_t days = lengths[clock.month - 1];
    if (clock.month == 2 &&
        (clock.year % 400 == 0 || (clock.year % 4 == 0 && clock.year % 100 != 0))) {
        ++days;
    }
    return clock.day <= days;
}

uint8_t weekdayOf(uint16_t year, uint8_t month, uint8_t day) {
    const uint8_t offsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (month < 3) {
        --year;
    }
    return static_cast<uint8_t>(
        (year + year / 4 - year / 100 + year / 400 + offsets[month - 1] + day) % 7);
}

uint16_t adjustMinute(uint16_t value, int amount, uint16_t maximum) {
    const int adjusted = static_cast<int>(value) + amount;
    return static_cast<uint16_t>(
        adjusted < 0 ? 0 : adjusted > maximum ? maximum : adjusted);
}

}

TouchUi::TouchUi(SendRequest send)
    : send_(send), page_(Page::home), pending_(Pending::none), pending_id_(0),
      late_id_(0), late_kind_(Pending::none), sent_ms_(0), now_ms_(0),
      last_touch_ms_(0),
      touch_ready_(false), touching_(false), redraw_(true),
      schedule_loaded_(false), schedule_configured_(false),
      dirty_schedule_(false), weekday_(1), period_index_(0), copy_targets_(0),
      clock_field_(0), day_{}, period_{}, clock_{2026, 1, 1, 4, 720},
      status_(), snapshot_{RelayCommand::off, RecoveryFaultStatus::none,
          PumpOperationConfirmation::unconfirmed, ClockDisplayStatus::untrusted,
          {false, {0, 0, 0, 0, 0}, RelayCommand::off}}, message_{} {}

void TouchUi::begin() {
    display_.begin();
    display_.setRotation(1);
    touch_ready_ = touch_.begin();
    if (!touch_ready_) {
        Serial.println("Touch controller initialization failed");
        message("Touch unavailable. Check the Display Shield.");
    }
    draw();
}

void TouchUi::message(const char* value) {
    snprintf(message_, sizeof(message_), "%s", value);
    redraw_ = true;
}

void TouchUi::setStatus(const GigaStatusState& status, const StatusSnapshot& snapshot) {
    const NextScheduleTransition& a = snapshot_.next_transition;
    const NextScheduleTransition& b = snapshot.next_transition;
    if (status_.status != status.status ||
        status_.has_acknowledged_status != status.has_acknowledged_status ||
        status_.relay_command != status.relay_command ||
        snapshot_.fault != snapshot.fault ||
        snapshot_.pump_operation != snapshot.pump_operation ||
        snapshot_.clock_status != snapshot.clock_status ||
        a.has_transition != b.has_transition ||
        (b.has_transition &&
         (a.clock.year != b.clock.year || a.clock.month != b.clock.month ||
          a.clock.day != b.clock.day || a.clock.minute_of_day != b.clock.minute_of_day ||
          a.relay_command != b.relay_command))) {
        redraw_ = true;
    }
    if (status.status != CommunicationStatus::live &&
        status_.status == CommunicationStatus::live) {
        invalidateSchedule();
    }
    status_ = status;
    snapshot_ = snapshot;
}

void TouchUi::invalidateSchedule() {
    if (pending_ == Pending::read_day) {
        pending_ = Pending::none;
    }
    schedule_loaded_ = false;
    dirty_schedule_ = false;
    if (page_ == Page::period || page_ == Page::copy ||
        page_ == Page::confirm_save || page_ == Page::confirm_copy ||
        page_ == Page::confirm_initialize) {
        page_ = Page::schedule;
    }
    message("Schedule needs a fresh read from Opta.");
}

bool TouchUi::send(const char* payload, Pending kind) {
    if (pending_ != Pending::none) {
        message("Waiting for Opta. No request sent.");
        return false;
    }
    if (status_.status != CommunicationStatus::live) {
        message("Not connected. No request sent.");
        return false;
    }
    const SendResult result = send_(payload, pending_id_);
    if (result == SendResult::not_sent) {
        message("Not connected. No request sent.");
        return false;
    }
    pending_ = kind;
    sent_ms_ = now_ms_;
    message(result == SendResult::sent
        ? "Waiting for Opta..." : "Send failed. Result unconfirmed.");
    return true;
}

void TouchUi::openDay(uint8_t weekday) {
    char request[80];
    snprintf(request, sizeof(request),
             "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":%u}", weekday);
    if (send(request, Pending::read_day)) {
        weekday_ = weekday;
        schedule_loaded_ = false;
        dirty_schedule_ = false;
        page_ = Page::schedule;
    }
}

void TouchUi::sendSave() {
    ScheduleState validation;
    if (!schedule_loaded_ ||
        submitScheduleRequest(validation, day_) != ScheduleRequestStatus::accepted) {
        message("Invalid period. Check start and end times.");
        return;
    }
    char frame[200];
    int used = snprintf(frame, sizeof(frame),
        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":%u,\"periods\":[", weekday_);
    for (uint8_t i = 0; i < day_.period_count; ++i) {
        const SchedulePeriod& p = day_.periods[i];
        used += snprintf(frame + used, sizeof(frame) - used,
            "%s[\"%02u:%02u\",\"%02u:%02u\"]", i ? "," : "",
            p.start_minute / 60, p.start_minute % 60,
            p.end_minute / 60, p.end_minute % 60);
    }
    snprintf(frame + used, sizeof(frame) - used, "]}");
    if (send(frame, Pending::save)) {
        schedule_loaded_ = false;
        dirty_schedule_ = false;
        page_ = Page::schedule;
    }
}

void TouchUi::sendCopy() {
    if (!schedule_loaded_ || copy_targets_ == 0) {
        message("Select at least one destination.");
        return;
    }
    char frame[120];
    int used = snprintf(frame, sizeof(frame),
        "{\"v\":2,\"type\":\"schedule_copy\",\"source_weekday\":%u,"
        "\"target_weekdays\":[", weekday_);
    bool first = true;
    for (uint8_t i = 0; i < 7; ++i) {
        if (copy_targets_ & (1u << i)) {
            used += snprintf(frame + used, sizeof(frame) - used, "%s%u", first ? "" : ",", i);
            first = false;
        }
    }
    snprintf(frame + used, sizeof(frame) - used, "]}");
    if (send(frame, Pending::copy)) {
        schedule_loaded_ = false;
        page_ = Page::schedule;
    }
}

void TouchUi::sendClock() {
    if (!validDate(clock_)) {
        message("Invalid date or time.");
        return;
    }
    clock_.weekday = weekdayOf(clock_.year, clock_.month, clock_.day);
    char frame[128];
    snprintf(frame, sizeof(frame),
        "{\"v\":2,\"type\":\"confirm_time\",\"year\":%u,\"month\":%u,"
        "\"day\":%u,\"weekday\":%u,\"minute\":%u}",
        clock_.year, clock_.month, clock_.day, clock_.weekday, clock_.minute_of_day);
    if (send(frame, Pending::clock)) {
        page_ = Page::clock;
    }
}

void TouchUi::response(uint32_t id, const char* frame, uint16_t length) {
    if (id == late_id_) {
        ScheduleRequestResult schedule_result = ScheduleRequestResult::unconfirmed;
        ClockCorrectionStatus clock_result = ClockCorrectionStatus::unconfirmed;
        if ((late_kind_ == Pending::save || late_kind_ == Pending::copy) &&
            parseScheduleRequestAckV2(frame, length, schedule_result)) {
            invalidateSchedule();
            message(schedule_result == ScheduleRequestResult::applied
                ? "Earlier request applied. Read the schedule again."
                : "Earlier request rejected. Read the schedule again.");
            late_id_ = 0;
        } else if (late_kind_ == Pending::clock &&
                   parseClockCorrectionResponseV2(frame, length, clock_result)) {
            message(clock_result == ClockCorrectionStatus::applied
                ? "Earlier clock correction applied."
                : "Earlier clock correction rejected.");
            late_id_ = 0;
        }
        return;
    }
    if (pending_ == Pending::none || id != pending_id_) {
        return;
    }
    const Pending completed = pending_;
    pending_ = Pending::none;
    if (completed == Pending::read_day) {
        ScheduleRequest parsed = {};
        bool configured = false;
        if (!parseScheduleDayResponseV2(frame, length, parsed, configured) ||
            parsed.weekday != weekday_) {
            message("Invalid schedule response. Read again.");
            return;
        }
        day_ = parsed;
        schedule_loaded_ = true;
        schedule_configured_ = configured;
        dirty_schedule_ = false;
        if (!configured) {
            page_ = Page::confirm_initialize;
            message("No valid retained schedule is available.");
        } else {
            message("Schedule read from Opta.");
        }
        return;
    }
    ScheduleRequestResult schedule_result = ScheduleRequestResult::unconfirmed;
    ClockCorrectionStatus clock_result = ClockCorrectionStatus::unconfirmed;
    if ((completed == Pending::save || completed == Pending::copy) &&
        parseScheduleRequestAckV2(frame, length, schedule_result)) {
        openDay(weekday_);
        message(schedule_result == ScheduleRequestResult::applied
            ? "Applied. Refreshing schedule."
            : "Rejected. Refreshing schedule.");
    } else if (completed == Pending::clock &&
               parseClockCorrectionResponseV2(frame, length, clock_result)) {
        message(clock_result == ClockCorrectionStatus::applied
            ? "Clock correction applied." : "Clock correction rejected.");
    } else {
        message("Invalid reply. Result is unconfirmed.");
    }
}

void TouchUi::tick(uint32_t now) {
    now_ms_ = now;
    if (pending_ != Pending::none && now - sent_ms_ >= 5000) {
        late_id_ = pending_id_;
        late_kind_ = pending_;
        pending_ = Pending::none;
        if (late_kind_ != Pending::clock) {
            invalidateSchedule();
        }
        message("No acknowledgement. Result unconfirmed.");
    }
    if (touch_ready_) {
        GDTpoint_t points[5];
        const uint8_t count = touch_.getTouchPoints(points);
        if (count > 0) {
            if (count == 1 && !touching_ &&
                points[0].x < 480 && points[0].y < 800) {
                press(points[0].y, 479 - points[0].x);
            }
            touching_ = true;
            last_touch_ms_ = now;
        } else if (touching_ && now - last_touch_ms_ >= touch_release_ms) {
            // The driver also returns zero when no new touch frame is ready.
            touching_ = false;
        }
    }
    if (redraw_) {
        draw();
    }
}

void TouchUi::draw() {
    redraw_ = false;
    display_.startBuffering();
    display_.fillScreen(background);
    display_.fillRect(0, 0, 800, 58, panel);
    text(display_, 22, 18, "WATER PUMP", 3);
    const char* link = status_.status == CommunicationStatus::live ? "LIVE" :
        status_.status == CommunicationStatus::stale ? "STALE" : "UNKNOWN";
    text(display_, 650, 22, link, 2,
         status_.status == CommunicationStatus::live ? accent : warning);

    char line[128];
    if (page_ == Page::home) {
        text(display_, 28, 83, "Relay command", 2, muted);
        const char* relay = !status_.has_acknowledged_status ? "UNKNOWN" :
            status_.relay_command == RelayCommand::on ? "ON" : "OFF";
        text(display_, 28, 112, relay, 4);
        text(display_, 28, 159, "Relay command does not confirm pump operation.", 2, muted);
        const char* pump = !status_.has_acknowledged_status ? "Unknown" :
            snapshot_.pump_operation ==
            PumpOperationConfirmation::confirmed_by_independent_evidence
            ? "Confirmed" : "Unconfirmed";
        snprintf(line, sizeof(line), "Pump operation: %s", pump);
        text(display_, 28, 195, line);
        const char* fault = !status_.has_acknowledged_status ? "Unknown" :
            snapshot_.fault == RecoveryFaultStatus::none ? "None" :
            snapshot_.fault == RecoveryFaultStatus::persisted_state_unavailable
                ? "Schedule unavailable" :
            snapshot_.fault == RecoveryFaultStatus::clock_unavailable
                ? "Clock unavailable" :
            snapshot_.fault == RecoveryFaultStatus::invalid_clock
                ? "Invalid clock" : "Invalid schedule";
        snprintf(line, sizeof(line), "Recovery fault: %s", fault);
        text(display_, 28, 230, line, 2,
             snapshot_.fault == RecoveryFaultStatus::none ? white : warning);
        snprintf(line, sizeof(line), "Clock: %s",
            !status_.has_acknowledged_status ? "Unknown" :
            snapshot_.clock_status == ClockDisplayStatus::trusted ? "Trusted" : "Untrusted");
        text(display_, 28, 265, line);
        if (!status_.has_acknowledged_status) {
            snprintf(line, sizeof(line), "Next transition: Unknown");
        } else if (!snapshot_.next_transition.has_transition) {
            snprintf(line, sizeof(line), "Next transition: None available");
        } else {
            const CalendarClock& next = snapshot_.next_transition.clock;
            snprintf(line, sizeof(line), "Next: %04u-%02u-%02u %02u:%02u %s",
                next.year, next.month, next.day, next.minute_of_day / 60,
                next.minute_of_day % 60,
                snapshot_.next_transition.relay_command == RelayCommand::on ? "ON" : "OFF");
        }
        text(display_, 28, 300, line);
        if (status_.status == CommunicationStatus::stale) {
            text(display_, 28, 332, "Values above are last acknowledged, not current.", 2, warning);
        }
        button(display_, 28, 389, 240, 56, "SCHEDULE");
        button(display_, 286, 389, 240, 56, "SET CLOCK");
    } else if (page_ == Page::schedule) {
        text(display_, 24, 76, "Weekly schedule", 3);
        for (uint8_t i = 0; i < 7; ++i) {
            button(display_, 24 + i * 108, 116, 100, 48, weekdays[i], i == weekday_);
        }
        if (!schedule_loaded_) {
            text(display_, 28, 196, "Read this day from the Opta before editing.", 2, muted);
        } else {
            for (uint8_t i = 0; i < day_.period_count; ++i) {
                const SchedulePeriod& p = day_.periods[i];
                snprintf(line, sizeof(line), "%02u:%02u - %02u:%02u%s",
                    p.start_minute / 60, p.start_minute % 60,
                    p.end_minute / 60, p.end_minute % 60,
                    p.end_minute < p.start_minute ? "  NEXT DAY" : "");
                button(display_, 28, 175 + i * 48, 480, 42, line);
                button(display_, 520, 175 + i * 48, 130, 42, "REMOVE");
            }
            if (day_.period_count == 0) {
                text(display_, 28, 195, "No periods for this day.", 2, muted);
            }
            if (dirty_schedule_) {
                text(display_, 28, 371, "Unsaved changes", 2, warning);
            }
        }
        button(display_, 20, 410, 125, 50, "HOME");
        button(display_, 153, 410, 130, 50, "RELOAD");
        button(display_, 291, 410, 120, 50, "ADD");
        button(display_, 419, 410, 120, 50, "COPY");
        button(display_, 547, 410, 120, 50, "SAVE", dirty_schedule_);
    } else if (page_ == Page::period) {
        text(display_, 30, 82, "Edit period", 3);
        text(display_, 32, 132, "Start", 2, muted);
        text(display_, 32, 245, "End (earlier means next day)", 2, muted);
        snprintf(line, sizeof(line), "%02u:%02u",
                 period_.start_minute / 60, period_.start_minute % 60);
        text(display_, 330, 174, line, 4);
        snprintf(line, sizeof(line), "%02u:%02u",
                 period_.end_minute / 60, period_.end_minute % 60);
        text(display_, 330, 287, line, 4);
        for (int row = 0; row < 2; ++row) {
            const int y = row == 0 ? 162 : 275;
            button(display_, 30, y, 95, 55, "-1 H");
            button(display_, 135, y, 95, 55, "-1 M");
            button(display_, 550, y, 95, 55, "+1 M");
            button(display_, 655, y, 95, 55, "+1 H");
        }
        button(display_, 28, 401, 190, 56, "CANCEL");
        button(display_, 570, 401, 190, 56, "USE PERIOD", true);
    } else if (page_ == Page::copy) {
        snprintf(line, sizeof(line), "Copy %s to selected days", weekdays[weekday_]);
        text(display_, 28, 82, line, 3);
        text(display_, 28, 126, "Each selected day will be completely replaced.", 2, warning);
        for (uint8_t i = 0; i < 7; ++i) {
            button(display_, 28 + (i % 4) * 185, 175 + (i / 4) * 76,
                   165, 58, weekdays[i], (copy_targets_ & (1u << i)) != 0);
        }
        button(display_, 28, 401, 190, 56, "CANCEL");
        button(display_, 570, 401, 190, 56, "CONTINUE", true);
    } else if (page_ == Page::clock) {
        text(display_, 28, 82, "Set local date and time", 3);
        text(display_, 28, 126, "Verify date and time; they are not synchronized.", 2, muted);
        const unsigned int fields[] = {
            clock_.year, clock_.month, clock_.day,
            static_cast<unsigned int>(clock_.minute_of_day / 60),
            static_cast<unsigned int>(clock_.minute_of_day % 60)
        };
        const char* labels[] = {"YEAR", "MONTH", "DAY", "HOUR", "MIN"};
        for (uint8_t i = 0; i < 5; ++i) {
            text(display_, 30 + i * 150, 178, labels[i], 2, muted);
            snprintf(line, sizeof(line), i == 0 ? "%04u" : "%02u", fields[i]);
            button(display_, 25 + i * 150, 207, 135, 62, line, i == clock_field_);
        }
        button(display_, 40, 300, 150, 60, "-10");
        button(display_, 220, 300, 150, 60, "-1");
        button(display_, 400, 300, 150, 60, "+1");
        button(display_, 580, 300, 150, 60, "+10");
        button(display_, 28, 401, 190, 56, "HOME");
        button(display_, 570, 401, 190, 56, "CONTINUE", true);
    } else {
        const char* title = page_ == Page::confirm_save ? "Replace this day?" :
            page_ == Page::confirm_copy ? "Replace selected days?" :
            page_ == Page::confirm_clock ? "Confirm local time?" :
            "No valid schedule";
        text(display_, 28, 90, title, 3);
        if (page_ == Page::confirm_initialize) {
            text(display_, 28, 154, "Creating a new schedule may replace unavailable data.", 2, warning);
            text(display_, 28, 190, "Only continue if you intend to initialize it.", 2, warning);
        } else if (page_ == Page::confirm_clock) {
            snprintf(line, sizeof(line), "%04u-%02u-%02u  %02u:%02u",
                clock_.year, clock_.month, clock_.day,
                clock_.minute_of_day / 60, clock_.minute_of_day % 60);
            text(display_, 28, 160, line, 3);
            text(display_, 28, 205, "This changes the Opta's retained clock.", 2, warning);
        } else {
            text(display_, 28, 160, "This changes the retained schedule.", 2, warning);
        }
        button(display_, 28, 401, 190, 56, "CANCEL");
        button(display_, 570, 401, 190, 56, "CONFIRM", true);
    }
    if (message_[0]) {
        display_.fillRect(0, 461, 800, 19, background);
        text(display_, 12, 462, message_, 2, warning);
    }
    display_.endBuffering();
}

void TouchUi::press(int x, int y) {
    message_[0] = '\0';
    redraw_ = true;
    if (page_ == Page::home) {
        if (inside(x, y, 28, 389, 240, 56)) {
            page_ = Page::schedule;
            openDay(weekday_);
        } else if (inside(x, y, 286, 389, 240, 56)) {
            page_ = Page::clock;
        }
        return;
    }
    if (page_ == Page::schedule) {
        for (uint8_t i = 0; i < 7; ++i) {
            if (inside(x, y, 24 + i * 108, 116, 100, 48)) {
                if (dirty_schedule_) {
                    message("Save or reload to discard changes first.");
                } else {
                    openDay(i);
                }
                return;
            }
        }
        if (schedule_loaded_) {
            for (uint8_t i = 0; i < day_.period_count; ++i) {
                if (inside(x, y, 28, 175 + i * 48, 480, 42)) {
                    period_index_ = i;
                    period_ = day_.periods[i];
                    page_ = Page::period;
                    return;
                }
                if (inside(x, y, 520, 175 + i * 48, 130, 42)) {
                    for (uint8_t j = i + 1; j < day_.period_count; ++j) {
                        day_.periods[j - 1] = day_.periods[j];
                    }
                    --day_.period_count;
                    dirty_schedule_ = true;
                    return;
                }
            }
        }
        if (inside(x, y, 20, 410, 125, 50)) {
            if (dirty_schedule_) {
                message("Save or reload to discard changes first.");
            } else {
                page_ = Page::home;
            }
        } else if (inside(x, y, 153, 410, 130, 50)) {
            openDay(weekday_);
        } else if (inside(x, y, 291, 410, 120, 50) && schedule_loaded_) {
            if (day_.period_count == max_periods_per_weekday) {
                message("A day can contain at most four periods.");
            } else {
                period_index_ = day_.period_count;
                period_ = {480, 540};
                page_ = Page::period;
            }
        } else if (inside(x, y, 419, 410, 120, 50) && schedule_loaded_) {
            if (dirty_schedule_ || !schedule_configured_) {
                message("Save the current day before copying.");
            } else {
                copy_targets_ = 0;
                page_ = Page::copy;
            }
        } else if (inside(x, y, 547, 410, 120, 50) && schedule_loaded_) {
            if (!dirty_schedule_) {
                message("There are no changes to save.");
            } else {
                page_ = Page::confirm_save;
            }
        }
        return;
    }
    if (page_ == Page::period) {
        for (uint8_t row = 0; row < 2; ++row) {
            const int top = row == 0 ? 162 : 275;
            uint16_t& value = row == 0 ? period_.start_minute : period_.end_minute;
            const uint16_t limit = row == 0 ? 1439 : 1440;
            if (inside(x, y, 30, top, 95, 55)) value = adjustMinute(value, -60, limit);
            if (inside(x, y, 135, top, 95, 55)) value = adjustMinute(value, -1, limit);
            if (inside(x, y, 550, top, 95, 55)) value = adjustMinute(value, 1, limit);
            if (inside(x, y, 655, top, 95, 55)) value = adjustMinute(value, 60, limit);
        }
        if (inside(x, y, 28, 401, 190, 56)) {
            page_ = Page::schedule;
        } else if (inside(x, y, 570, 401, 190, 56)) {
            ScheduleRequest candidate = day_;
            candidate.periods[period_index_] = period_;
            if (period_index_ == candidate.period_count) ++candidate.period_count;
            ScheduleState validation;
            if (submitScheduleRequest(validation, candidate) != ScheduleRequestStatus::accepted) {
                message("Start and end must differ; full day is not supported.");
            } else {
                day_ = candidate;
                dirty_schedule_ = true;
                page_ = Page::schedule;
            }
        }
        return;
    }
    if (page_ == Page::copy) {
        for (uint8_t i = 0; i < 7; ++i) {
            if (inside(x, y, 28 + (i % 4) * 185, 175 + (i / 4) * 76, 165, 58) &&
                i != weekday_) {
                copy_targets_ ^= static_cast<uint8_t>(1u << i);
                return;
            }
        }
        if (inside(x, y, 28, 401, 190, 56)) page_ = Page::schedule;
        if (inside(x, y, 570, 401, 190, 56)) {
            if (copy_targets_) page_ = Page::confirm_copy;
            else message("Select at least one destination.");
        }
        return;
    }
    if (page_ == Page::clock) {
        for (uint8_t i = 0; i < 5; ++i) {
            if (inside(x, y, 25 + i * 150, 207, 135, 62)) clock_field_ = i;
        }
        const int change = inside(x, y, 40, 300, 150, 60) ? -10 :
            inside(x, y, 220, 300, 150, 60) ? -1 :
            inside(x, y, 400, 300, 150, 60) ? 1 :
            inside(x, y, 580, 300, 150, 60) ? 10 : 0;
        if (change) {
            if (clock_field_ == 0) {
                clock_.year = 2026 + adjustMinute(clock_.year - 2026, change, 74);
            } else if (clock_field_ == 1) {
                clock_.month = 1 + adjustMinute(clock_.month - 1, change, 11);
            } else if (clock_field_ == 2) {
                clock_.day = 1 + adjustMinute(clock_.day - 1, change, 30);
            } else if (clock_field_ == 3) {
                clock_.minute_of_day =
                    adjustMinute(clock_.minute_of_day / 60, change, 23) * 60 +
                    clock_.minute_of_day % 60;
            } else {
                clock_.minute_of_day =
                    clock_.minute_of_day / 60 * 60 +
                    adjustMinute(clock_.minute_of_day % 60, change, 59);
            }
        }
        if (inside(x, y, 28, 401, 190, 56)) page_ = Page::home;
        if (inside(x, y, 570, 401, 190, 56)) {
            if (validDate(clock_)) page_ = Page::confirm_clock;
            else message("Enter a valid date between 2026 and 2100.");
        }
        return;
    }
    if (inside(x, y, 28, 401, 190, 56)) {
        if (page_ == Page::confirm_clock) page_ = Page::clock;
        else if (page_ == Page::confirm_copy) page_ = Page::copy;
        else {
            if (page_ == Page::confirm_initialize) schedule_loaded_ = false;
            page_ = Page::schedule;
        }
    } else if (inside(x, y, 570, 401, 190, 56)) {
        if (page_ == Page::confirm_save) sendSave();
        else if (page_ == Page::confirm_copy) sendCopy();
        else if (page_ == Page::confirm_clock) sendClock();
        else {
            page_ = Page::schedule;
            dirty_schedule_ = true;
            message("New schedule: add a period or clear and save this day.");
        }
    }
}
