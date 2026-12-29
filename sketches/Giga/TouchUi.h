#pragma once

#include <Arduino_GigaDisplay_GFX.h>
#include <Arduino_GigaDisplayTouch.h>
#include <control/Control.h>

class TouchUi {
public:
    enum class SendResult : uint8_t { sent, not_sent, unconfirmed };
    typedef SendResult (*SendRequest)(const char*, uint32_t&);

    explicit TouchUi(SendRequest send);
    void begin();
    void tick(uint32_t now);
    void setStatus(
        const water_pump::GigaStatusState& status,
        const water_pump::StatusSnapshot& snapshot);
    void response(uint32_t id, const char* frame, uint16_t length);
    void invalidateSchedule();

private:
    enum class Page : uint8_t {
        home, schedule, period, copy, clock, confirm_save, confirm_copy,
        confirm_clock, confirm_initialize, override, confirm_override
    };
    enum class Pending : uint8_t {
        none, read_day, save, copy, clock, override_preview, override,
        cancel_override, acknowledge_bypass
    };

    void draw();
    void press(int x, int y);
    void openDay(uint8_t weekday);
    void sendSave();
    void sendCopy();
    void sendClock();
    void sendOverridePreview();
    void sendOverride();
    void sendOverrideRequest(bool preview);
    void sendCancelOverride();
    void sendAcknowledgeBypass();
    bool send(const char* payload, Pending kind);
    void message(const char* text);

    GigaDisplay_GFX display_;
    Arduino_GigaDisplayTouch touch_;
    SendRequest send_;
    Page page_;
    Pending pending_;
    uint32_t pending_id_;
    uint32_t late_id_;
    Pending late_kind_;
    uint32_t sent_ms_;
    uint32_t now_ms_;
    uint32_t last_touch_ms_;
    bool touch_ready_;
    bool touching_;
    bool redraw_;
    bool schedule_loaded_;
    bool schedule_configured_;
    bool dirty_schedule_;
    uint8_t weekday_;
    uint8_t period_index_;
    uint8_t copy_targets_;
    uint8_t clock_field_;
    water_pump::OverrideMode override_mode_;
    water_pump::ManualOverrideType override_type_;
    uint16_t override_minutes_;
    uint16_t override_end_minute_;
    water_pump::CalendarClock override_base_;
    water_pump::CalendarClock override_preview_;
    water_pump::ScheduleRequest day_;
    water_pump::SchedulePeriod period_;
    water_pump::CalendarClock clock_;
    water_pump::GigaStatusState status_;
    water_pump::StatusSnapshot snapshot_;
    char message_[96];
};
