#include "TouchUi.h"

#ifdef ARDUINO
#include <Fonts/FreeMonoBold12pt7b.h>
#include <Fonts/FreeMonoBold18pt7b.h>
#include <Fonts/FreeMonoBold24pt7b.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSans12pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#endif
#include <protocol/Protocol.h>
#include <cstdio>
#include <cstring>

using namespace water_pump;

namespace
{

    uint16_t rgb565(uint8_t red, uint8_t green, uint8_t blue)
    {
        return static_cast<uint16_t>(
            ((red & 0xf8) << 8) | ((green & 0xfc) << 3) | (blue >> 3));
    }

    const uint16_t background = rgb565(242, 243, 248);
    const uint16_t panel = rgb565(255, 255, 255);
    const uint16_t surface_container = rgb565(237, 238, 242);
    const uint16_t primary = rgb565(0, 66, 106);
    const uint16_t primary_container = rgb565(232, 242, 255);
    const uint16_t text_color = rgb565(25, 28, 31);
    const uint16_t muted = rgb565(65, 71, 79);
    const uint16_t outline = rgb565(113, 120, 128);
    const uint16_t outline_variant = rgb565(193, 199, 208);
    const uint16_t success = rgb565(20, 108, 46);
    const uint16_t success_container = rgb565(211, 240, 217);
    const uint16_t on_success_container = rgb565(11, 70, 28);
    const uint16_t warning = rgb565(140, 74, 0);
    const uint16_t warning_container = rgb565(255, 228, 196);
    const uint16_t on_warning_container = rgb565(92, 47, 0);
    const uint16_t error_color = rgb565(186, 26, 26);
    const uint16_t error_container = rgb565(255, 218, 214);
    const uint16_t on_error_container = rgb565(147, 0, 10);
    const uint16_t stale = rgb565(89, 95, 103);
    const uint16_t stale_container = rgb565(225, 226, 231);
    const uint16_t on_stale_container = rgb565(43, 49, 56);
    const uint16_t white = 0xffff;
    const uint32_t touch_release_ms = 100;
    const int duration_presets[] = {30, 60, 120, 240};
    const int end_time_steps[] = {-60, -5, 5, 60};
    const char *const weekdays[] = {
        "Lun", "Mar", "Mer", "Gio", "Ven", "Sab", "Dom"};

    uint8_t weekdayForSlot(uint8_t slot)
    {
        return static_cast<uint8_t>((slot + 1) % 7);
    }

    const char *weekdayName(uint8_t weekday)
    {
        return weekdays[(weekday + 6) % 7];
    }

    const char *const full_weekdays[] = {
        "Domenica", "Lunedi", "Martedi", "Mercoledi", "Giovedi", "Venerdi", "Sabato"};

    enum class Icon
    {
        none,
        calendar,
        clock,
        warning,
        back,
        wifi,
        wifi_off,
        check,
        check_circle,
        bolt,
        add,
        remove,
        copy,
        save,
        heater,
        power,
        edit,
        refresh,
        lock,
        close_circle
    };

    void icon(GigaDisplay_GFX &display, int x, int y, Icon symbol, uint16_t color)
    {
        switch (symbol)
        {
        case Icon::calendar:
            display.drawRoundRect(x + 2, y + 4, 20, 18, 2, color);
            display.drawLine(x + 2, y + 10, x + 21, y + 10, color);
            display.drawLine(x + 7, y + 2, x + 7, y + 7, color);
            display.drawLine(x + 17, y + 2, x + 17, y + 7, color);
            display.fillRect(x + 7, y + 13, 3, 3, color);
            display.fillRect(x + 14, y + 13, 3, 3, color);
            break;
        case Icon::clock:
            display.drawCircle(x + 12, y + 12, 10, color);
            display.drawLine(x + 12, y + 5, x + 12, y + 12, color);
            display.drawLine(x + 12, y + 12, x + 17, y + 15, color);
            break;
        case Icon::warning:
            display.drawLine(x + 12, y + 2, x + 1, y + 21, color);
            display.drawLine(x + 1, y + 21, x + 23, y + 21, color);
            display.drawLine(x + 23, y + 21, x + 12, y + 2, color);
            display.fillRect(x + 11, y + 8, 2, 7, color);
            display.fillRect(x + 11, y + 17, 2, 2, color);
            break;
        case Icon::back:
            display.drawLine(x + 3, y + 12, x + 21, y + 12, color);
            display.drawLine(x + 3, y + 13, x + 21, y + 13, color);
            display.drawLine(x + 3, y + 12, x + 11, y + 4, color);
            display.drawLine(x + 3, y + 13, x + 11, y + 21, color);
            break;
        case Icon::wifi:
        case Icon::wifi_off:
            display.drawLine(x + 2, y + 8, x + 12, y + 3, color);
            display.drawLine(x + 12, y + 3, x + 22, y + 8, color);
            display.drawLine(x + 6, y + 13, x + 12, y + 10, color);
            display.drawLine(x + 12, y + 10, x + 18, y + 13, color);
            display.fillRect(x + 10, y + 17, 5, 5, color);
            if (symbol == Icon::wifi_off)
                display.drawLine(x + 2, y + 2, x + 22, y + 22, color);
            break;
        case Icon::check_circle:
            display.drawCircle(x + 12, y + 12, 10, color);
            display.drawLine(x + 7, y + 12, x + 11, y + 16, color);
            display.drawLine(x + 11, y + 16, x + 17, y + 8, color);
            break;
        case Icon::check:
            display.drawLine(x + 3, y + 12, x + 9, y + 18, color);
            display.drawLine(x + 3, y + 13, x + 9, y + 19, color);
            display.drawLine(x + 9, y + 18, x + 21, y + 5, color);
            display.drawLine(x + 9, y + 19, x + 21, y + 6, color);
            break;
        case Icon::bolt:
            display.drawLine(x + 14, y + 2, x + 5, y + 14, color);
            display.drawLine(x + 5, y + 14, x + 12, y + 14, color);
            display.drawLine(x + 12, y + 14, x + 9, y + 22, color);
            display.drawLine(x + 9, y + 22, x + 20, y + 10, color);
            display.drawLine(x + 20, y + 10, x + 13, y + 10, color);
            display.drawLine(x + 13, y + 10, x + 14, y + 2, color);
            break;
        case Icon::add:
            display.drawLine(x + 12, y + 3, x + 12, y + 21, color);
            display.drawLine(x + 3, y + 12, x + 21, y + 12, color);
            break;
        case Icon::remove:
            display.drawRoundRect(x + 6, y + 6, 12, 16, 1, color);
            display.drawLine(x + 4, y + 5, x + 20, y + 5, color);
            display.drawLine(x + 9, y + 2, x + 15, y + 2, color);
            break;
        case Icon::copy:
            display.drawRoundRect(x + 7, y + 7, 14, 15, 2, color);
            display.drawLine(x + 3, y + 17, x + 3, y + 3, color);
            display.drawLine(x + 3, y + 3, x + 17, y + 3, color);
            break;
        case Icon::save:
            display.drawRoundRect(x + 3, y + 2, 18, 20, 2, color);
            display.drawRoundRect(x + 7, y + 3, 10, 6, 1, color);
            display.drawRoundRect(x + 7, y + 13, 10, 8, 1, color);
            break;
        case Icon::heater:
            display.drawRoundRect(x + 4, y + 2, 16, 20, 3, color);
            display.drawLine(x + 8, y + 7, x + 16, y + 7, color);
            display.drawCircle(x + 12, y + 15, 3, color);
            break;
        case Icon::power:
            display.drawCircle(x + 12, y + 13, 8, color);
            display.fillRect(x + 9, y + 4, 7, 7, panel);
            display.fillRect(x + 11, y + 2, 2, 9, color);
            break;
        case Icon::edit:
            display.drawLine(x + 5, y + 15, x + 16, y + 4, color);
            display.drawLine(x + 16, y + 4, x + 20, y + 8, color);
            display.drawLine(x + 20, y + 8, x + 9, y + 19, color);
            display.drawLine(x + 9, y + 19, x + 4, y + 20, color);
            display.drawLine(x + 4, y + 20, x + 5, y + 15, color);
            break;
        case Icon::refresh:
            display.drawCircle(x + 12, y + 12, 8, color);
            display.drawLine(x + 21, y + 3, x + 21, y + 10, color);
            display.drawLine(x + 21, y + 10, x + 14, y + 10, color);
            break;
        case Icon::lock:
            display.drawRoundRect(x + 7, y + 3, 10, 12, 4, color);
            display.fillRoundRect(x + 4, y + 10, 16, 12, 2, color);
            break;
        case Icon::close_circle:
            display.drawCircle(x + 12, y + 12, 10, color);
            display.drawLine(x + 8, y + 8, x + 16, y + 16, color);
            display.drawLine(x + 8, y + 16, x + 16, y + 8, color);
            break;
        case Icon::none:
            break;
        }
    }

    int drawText(GigaDisplay_GFX &display, int x, int center_y, const char *value,
                 const GFXfont &font, uint16_t color, int center_width = 0,
                 Icon symbol = Icon::none)
    {
        int16_t left, top;
        uint16_t width, height;
        display.setFont(&font);
        display.setTextSize(1);
        display.getTextBounds(value, 0, 0, &left, &top, &width, &height);
        const int icon_width = symbol == Icon::none ? 0 : *value ? 32 : 24;
        if (center_width)
            x += (center_width - icon_width - width) / 2;
        icon(display, x, center_y - 12, symbol, color);
        x += icon_width;
        if (*value)
        {
            display.setCursor(x - left, center_y - top - height / 2);
            display.setTextColor(color);
            display.print(value);
        }
        display.setFont(nullptr);
        return x + width;
    }

    void card(GigaDisplay_GFX &display, int x, int y, int width, int height,
              uint16_t fill, uint16_t border, bool strong_border = false)
    {
        display.fillRoundRect(x, y, width, height, 10, fill);
        display.drawRoundRect(x, y, width, height, 10, border);
        if (strong_border)
            display.drawRoundRect(x + 1, y + 1, width - 2, height - 2, 9, border);
    }

    void paintButton(GigaDisplay_GFX &display, int x, int y, int width, int height,
                     const char *label, bool selected, Icon symbol,
                     uint16_t accent = primary, bool soft_selected = false)
    {
        const uint16_t fill = selected ? (soft_selected ? primary_container : accent) : panel;
        const uint16_t ink = selected && !soft_selected ? white :
                             accent != primary || selected ? accent : text_color;
        card(display, x, y, width, height, fill,
             selected || accent != primary ? accent : outline, true);
        const bool stepper = (label[0] == '+' || label[0] == '-') && !label[1];
        drawText(display, x, y + height / 2, label,
                 stepper ? FreeSansBold18pt7b : FreeSansBold9pt7b, ink, width, symbol);
    }

    const char *rejectionMessage(RequestRejectionReason reason)
    {
        switch (reason)
        {
        case RequestRejectionReason::invalid_request:
            return "Rifiutato: richiesta non valida.";
        case RequestRejectionReason::invalid_schedule:
            return "Rifiutato: programmazione non valida.";
        case RequestRejectionReason::too_many_periods:
            return "Rifiutato: troppe fasce.";
        case RequestRejectionReason::invalid_targets:
            return "Rifiutato: giorni di destinazione non validi.";
        case RequestRejectionReason::storage_unavailable:
            return "Rifiutato: memoria programmazione non disponibile.";
        case RequestRejectionReason::clock_changed:
            return "Rifiutato: orologio cambiato, verifica e riprova.";
        case RequestRejectionReason::override_unavailable:
            return "Rifiutato: programmazione o orologio non disponibili.";
        case RequestRejectionReason::preview_mismatch:
            return "Rifiutato: anteprima non piu valida.";
        case RequestRejectionReason::invalid_override:
            return "Rifiutato: comando manuale non valido.";
        default:
            return "Rifiutato. Lo stato accettato non e cambiato.";
        }
    }

}

TouchUi::TouchUi(SendRequest send)
    : send_(send), page_(Page::home), sent_ms_(0), now_ms_(0),
      last_touch_ms_(0),
      touch_ready_(false), touching_(false), redraw_(true),
      schedule_loaded_(false), schedule_configured_(false),
      dirty_schedule_(false), second_step_(false),
      weekday_(1), period_index_(0), copy_targets_(0),
      override_mode_(OverrideMode::force_on),
      override_type_(ManualOverrideType::duration), override_minutes_(60),
      override_end_minute_(780), override_base_{},
      override_preview_{}, day_{}, period_{}, clock_{2026, 1, 1, 4, 720},
      status_(), snapshot_{RelayCommand::off, RecoveryFaultStatus::none, PumpOperationConfirmation::unconfirmed, ClockDisplayStatus::untrusted, MaintenanceBypassStatus::none, {false, {0, 0, 0, 0, 0}, RelayCommand::off}}, message_{} {}

void TouchUi::begin()
{
    display_.begin();
    display_.setRotation(1);
    touch_ready_ = touch_.begin();
    if (!touch_ready_)
    {
        Serial.println("Touch controller initialization failed");
        message("Touch non disponibile. Verifica il Display Shield.");
    }
    draw();
}

void TouchUi::message(const char *value, Tone tone)
{
    snprintf(message_, sizeof(message_), "%s", value);
    tone_ = tone;
    redraw_ = true;
}

void TouchUi::setStatus(const GigaStatusState &status, const StatusSnapshot &snapshot)
{
    if (status_.status != status.status ||
        status_.has_acknowledged_status != status.has_acknowledged_status ||
        status_.relay_command != status.relay_command ||
        !sameStatusSnapshot(snapshot_, snapshot))
    {
        redraw_ = true;
    }
    if (status.status != CommunicationStatus::live &&
        status_.status == CommunicationStatus::live)
    {
        invalidateSchedule();
    }
    status_ = status;
    snapshot_ = snapshot;
}

void TouchUi::invalidateSchedule()
{
    if (pending_.kind == Pending::read_day)
    {
        pending_ = {};
    }
    schedule_loaded_ = false;
    dirty_schedule_ = false;
    if (page_ == Page::period || page_ == Page::copy ||
        page_ == Page::confirm_save ||
        page_ == Page::confirm_initialize)
    {
        page_ = Page::schedule;
    }
    message("Rileggi la programmazione dall'Opta.");
}

bool TouchUi::send(const char *payload, Pending kind)
{
    if (pending_.kind != Pending::none)
    {
        message("Attendi l'Opta. Nessuna richiesta inviata.");
        return false;
    }
    if (status_.status != CommunicationStatus::live)
    {
        message("Non connesso. Nessuna richiesta inviata.");
        return false;
    }
    uint32_t id = 0;
    const SendResult result = send_(payload, id);
    if (result == SendResult::not_sent)
    {
        message("Non connesso. Nessuna richiesta inviata.");
        return false;
    }
    pending_ = {kind, id};
    sent_ms_ = now_ms_;
    if (result != SendResult::sent)
    {
        message("Invio non riuscito. Esito non confermato.");
    }
    else if (kind == Pending::save || kind == Pending::copy ||
             kind == Pending::clock || kind == Pending::override ||
             kind == Pending::cancel_override)
    {
        message("Applicazione in corso...", Tone::progress);
    }
    else
    {
        message("In attesa di risposta dall'Opta...", Tone::progress);
    }
    return true;
}

void TouchUi::openDay(uint8_t weekday)
{
    char request[80];
    snprintf(request, sizeof(request),
             "{\"v\":2,\"type\":\"get_schedule\",\"weekday\":%u}", weekday);
    if (send(request, Pending::read_day))
    {
        weekday_ = weekday;
        schedule_loaded_ = false;
        dirty_schedule_ = false;
        period_index_ = 0;
        page_ = Page::schedule;
    }
}

void TouchUi::sendSave()
{
    ScheduleState validation;
    if (!schedule_loaded_ ||
        submitScheduleRequest(validation, day_) != ScheduleRequestStatus::accepted)
    {
        message("Fascia non valida. Verifica l'ora di inizio e fine.", Tone::error);
        return;
    }
    char frame[200];
    int used = snprintf(frame, sizeof(frame),
                        "{\"v\":2,\"type\":\"schedule_edit\",\"weekday\":%u,\"periods\":[", weekday_);
    for (uint8_t i = 0; i < day_.period_count; ++i)
    {
        const SchedulePeriod &p = day_.periods[i];
        used += snprintf(frame + used, sizeof(frame) - used,
                         "%s[\"%02u:%02u\",\"%02u:%02u\"]", i ? "," : "",
                         p.start_minute / 60, p.start_minute % 60,
                         p.end_minute / 60, p.end_minute % 60);
    }
    snprintf(frame + used, sizeof(frame) - used, "]}");
    if (send(frame, Pending::save))
    {
        schedule_loaded_ = false;
        dirty_schedule_ = false;
        page_ = Page::schedule;
    }
}

void TouchUi::sendCopy()
{
    if (!schedule_loaded_ || copy_targets_ == 0)
    {
        message("Seleziona almeno un giorno di destinazione.");
        return;
    }
    char frame[120];
    int used = snprintf(frame, sizeof(frame),
                        "{\"v\":2,\"type\":\"schedule_copy\",\"source_weekday\":%u,"
                        "\"target_weekdays\":[",
                        weekday_);
    bool first = true;
    for (uint8_t i = 0; i < 7; ++i)
    {
        if (copy_targets_ & (1u << i))
        {
            used += snprintf(frame + used, sizeof(frame) - used, "%s%u", first ? "" : ",", i);
            first = false;
        }
    }
    snprintf(frame + used, sizeof(frame) - used, "]}");
    if (send(frame, Pending::copy))
    {
        schedule_loaded_ = false;
        page_ = Page::schedule;
    }
}

void TouchUi::sendClock()
{
    if (!isValidCalendarDate(clock_))
    {
        message("Data o ora non valida.", Tone::error);
        return;
    }
    clock_.weekday = weekdayOf(clock_.year, clock_.month, clock_.day);
    char frame[128];
    snprintf(frame, sizeof(frame),
             "{\"v\":2,\"type\":\"confirm_time\",\"year\":%u,\"month\":%u,"
             "\"day\":%u,\"weekday\":%u,\"minute\":%u}",
             clock_.year, clock_.month, clock_.day, clock_.weekday, clock_.minute_of_day);
    if (send(frame, Pending::clock))
    {
        page_ = Page::clock;
    }
}

bool TouchUi::overrideAvailable() const
{
    return status_.status == CommunicationStatus::live &&
           snapshot_.fault == RecoveryFaultStatus::none &&
           snapshot_.clock_status == ClockDisplayStatus::trusted &&
           snapshot_.has_current_clock;
}

void TouchUi::sendOverride(Pending kind)
{
    const bool preview = kind == Pending::override_preview;
    const bool available = overrideAvailable();
    if ((!preview || available) &&
        snapshot_.bypass_status != MaintenanceBypassStatus::none)
    {
        message("Esclusione manutenzione: comando manuale non disponibile.");
        return;
    }
    if (!available)
    {
        message("Servono stato Opta aggiornato, orologio e programmazione validi.");
        return;
    }
    if (preview)
    {
        override_base_ = snapshot_.current_clock;
    }
    else if (!sameLocalMinute(snapshot_.current_clock, override_base_))
    {
        page_ = Page::override;
        message("Orologio cambiato. Verifica di nuovo l'anteprima di fine.");
        return;
    }

    char frame[300];
    const char *mode =
        override_mode_ == OverrideMode::force_on ? "ON" : "OFF";
    const bool duration = override_type_ == ManualOverrideType::duration;
    const int written = snprintf(
        frame, sizeof(frame),
        "{\"v\":2,\"type\":\"%s\",\"mode\":\"%s\","
        "\"kind\":\"%s\",\"%s\":%u,"
        "\"expected_year\":%u,\"expected_month\":%u,"
        "\"expected_day\":%u,\"expected_minute\":%u%s",
        preview ? "preview_override" : "manual_override", mode,
        duration ? "DURATION" : "END_TIME", duration ? "minutes" : "end_minute",
        duration ? override_minutes_ : override_end_minute_,
        override_base_.year, override_base_.month, override_base_.day,
        override_base_.minute_of_day, preview ? "}" : "");
    if (written < 0 || static_cast<size_t>(written) >= sizeof(frame))
    {
        message("Richiesta manuale troppo lunga.");
        return;
    }
    if (!preview)
    {
        const size_t used = static_cast<size_t>(written);
        const int appended = snprintf(
            frame + used, sizeof(frame) - used,
            ",\"expected_end_year\":%u,\"expected_end_month\":%u,"
            "\"expected_end_day\":%u,\"expected_end_minute\":%u}",
            override_preview_.year, override_preview_.month,
            override_preview_.day, override_preview_.minute_of_day);
        if (appended < 0 ||
            static_cast<size_t>(appended) >= sizeof(frame) - used)
        {
            message("Richiesta manuale troppo lunga.");
            return;
        }
    }
    send(frame, kind);
}

void TouchUi::response(uint32_t id, const char *frame, uint16_t length)
{
    const bool late = late_.kind != Pending::none && id == late_.id;
    if (!late && (pending_.kind == Pending::none || id != pending_.id))
    {
        return;
    }
    const Pending completed = late ? late_.kind : pending_.kind;
    if (!late)
        pending_ = {};
    if (completed == Pending::read_day)
    {
        if (late)
            return;
        ScheduleRequest parsed = {};
        bool configured = false;
        if (!parseScheduleDayResponseV2(frame, length, parsed, configured) ||
            parsed.weekday != weekday_)
        {
            message("Risposta programmazione non valida. Rileggi.", Tone::error);
            return;
        }
        day_ = parsed;
        schedule_loaded_ = true;
        schedule_configured_ = configured;
        dirty_schedule_ = false;
        if (!configured)
        {
            page_ = Page::confirm_initialize;
            message("Nessuna programmazione conservata valida.");
        }
        else
        {
            message("Programmazione letta dall'Opta.", Tone::success);
        }
        return;
    }
    ScheduleRequestResult schedule_result = ScheduleRequestResult::unconfirmed;
    ClockCorrectionStatus clock_result = ClockCorrectionStatus::unconfirmed;
    RequestRejectionReason rejection = RequestRejectionReason::unknown;
    if ((completed == Pending::save || completed == Pending::copy) &&
        parseScheduleRequestAckV2(
            frame, length, schedule_result, &rejection))
    {
        if (late)
            invalidateSchedule();
        else
            openDay(weekday_);
        if (schedule_result == ScheduleRequestResult::applied)
            message(late ? "Richiesta precedente applicata. Rileggi la programmazione."
                         : "Applicato. Rilettura programmazione.", Tone::success);
        else
            message(rejectionMessage(rejection), Tone::error);
    }
    else if (completed == Pending::clock &&
             parseClockCorrectionResponseV2(frame, length, clock_result))
    {
        if (clock_result == ClockCorrectionStatus::applied)
            message(late ? "Correzione orologio precedente applicata."
                         : "Correzione orologio applicata.", Tone::success);
        else
            message(late ? "Correzione orologio precedente rifiutata."
                         : "Correzione orologio rifiutata.", Tone::error);
    }
    else if (completed == Pending::override_preview)
    {
        OverridePreviewResult preview_result =
            OverridePreviewResult::unconfirmed;
        CalendarClock end = {};
        if (late)
        {
            message("Anteprima precedente ignorata. Verifica di nuovo.");
        }
        else if (parseManualOverridePreviewV2(frame, length, preview_result, end))
        {
            if (preview_result == OverridePreviewResult::ready)
            {
                override_preview_ = end;
                page_ = Page::confirm_override;
                message("Verifica l'ora di fine prima di confermare.");
            }
            else
            {
                page_ = Page::override;
                message("Anteprima rifiutata. Verifica l'orologio e riprova.", Tone::error);
            }
        }
        else
        {
            page_ = Page::override;
            message("Risposta anteprima non valida. Richiesta manuale invariata.", Tone::error);
        }
    }
    else if ((completed == Pending::override ||
              completed == Pending::cancel_override) &&
             parseManualOverrideAckV2(
                 frame, length, schedule_result, &rejection))
    {
        if (!late)
            page_ = Page::home;
        if (schedule_result == ScheduleRequestResult::rejected)
            message(rejectionMessage(rejection), Tone::error);
        else if (late)
            message("Richiesta manuale precedente applicata.", Tone::success);
        else if (completed == Pending::override)
            message("Comando manuale applicato.", Tone::success);
        else
            message("Comando manuale annullato.", Tone::success);
    }
    else if (completed == Pending::acknowledge_bypass && parseBypassAckV2(frame, length))
    {
        message(late ? "Rimozione esclusione precedente confermata."
                     : "Rimozione esclusione manutenzione confermata.");
    }
    else
    {
        if (!late)
            message("Risposta non valida. Esito non confermato.", Tone::error);
        return;
    }
    if (late)
        late_ = {};
}

void TouchUi::tick(uint32_t now)
{
    now_ms_ = now;
    if (pending_.kind != Pending::none && now - sent_ms_ >= acknowledgement_timeout_ms)
    {
        late_ = pending_;
        pending_ = {};
        if (late_.kind != Pending::clock)
        {
            invalidateSchedule();
        }
        message("Nessuna conferma. Esito non confermato.");
    }
    if (redraw_)
    {
        draw();
    }
    if (touch_ready_)
    {
        GDTpoint_t points[5];
        const uint8_t count = touch_.getTouchPoints(points);
        if (count > 0)
        {
            if (count == 1 && !touching_ &&
                points[0].x < 480 && points[0].y < 800)
            {
                press(points[0].y, 479 - points[0].x);
            }
            touching_ = true;
            last_touch_ms_ = now;
        }
        else if (touching_ && now - last_touch_ms_ >= touch_release_ms)
        {
            // The driver also returns zero when no new touch frame is ready.
            touching_ = false;
        }
    }
    if (redraw_)
    {
        draw();
    }
}

void TouchUi::drawHome(bool clock_trusted)
{
    const bool acknowledged = status_.has_acknowledged_status;
    const bool live = status_.status == CommunicationStatus::live;
    const bool stale_status = status_.status == CommunicationStatus::stale;
    const bool bypass = snapshot_.bypass_status != MaintenanceBypassStatus::none;
    const bool fault = snapshot_.fault != RecoveryFaultStatus::none;
    const bool switching_fault = snapshot_.switching_fault == SwitchingFaultStatus::active;
    const bool clock_fault = snapshot_.fault == RecoveryFaultStatus::invalid_clock ||
                             snapshot_.fault == RecoveryFaultStatus::clock_unavailable;
    const bool has_clock = clock_trusted && snapshot_.has_current_clock;
    const bool on = status_.relay_command == RelayCommand::on;
    const bool manual = acknowledged && snapshot_.override_type != ManualOverrideType::none;
    const auto label = [&](int x, int y, const char *text, uint16_t ink = muted)
    {
        return drawText(display_, x, y, text, FreeSans9pt7b, ink);
    };
    const auto homeButton = [&](Action action, Rect bounds, const char *text,
                                Icon symbol, bool selected)
    {
        target(bounds, action);
        paintButton(display_, bounds.x, bounds.y, bounds.width, bounds.height,
                    text, selected, symbol);
    };
    char line[80];
    const auto date = [&](const CalendarClock &value)
    {
        snprintf(line, sizeof(line), "%s %02u/%02u",
                 weekdayName(weekdayOf(value.year, value.month, value.day)),
                 value.day, value.month);
    };
    const auto time = [&](const CalendarClock &value)
    {
        snprintf(line, sizeof(line), "%02u:%02u%s",
                 value.minute_of_day / 60, value.minute_of_day % 60,
                 stale_status ? "?" : "");
    };

    icon(display_, 22, 30, bypass ? Icon::warning : Icon::heater,
         stale_status ? stale : (bypass || clock_fault) ? error_color : primary);
    drawText(display_, 58, 42, bypass ? "Manutenzione" : "Acqua Calda",
             FreeSansBold12pt7b, text_color);
    display_.fillRect(18, 78, 764, 1, outline_variant);

    const int clock_x = has_clock && !stale_status ? 514 : 580;
    const Rect clock_card = {clock_x, 18, 782 - clock_x, 48};
    target(clock_card, Action::clock);
    const int link_width = live ? 48 : stale_status ? 92 : 160;
    const int link_x = clock_x - 12 - link_width;
    const uint16_t link_color = live ? success : stale_status ? stale : warning;
    card(display_, link_x, 18, link_width, 48,
         live ? success_container : stale_status ? stale_container : warning_container,
         link_color, true);
    icon(display_, link_x + 12, 30, live ? Icon::wifi : Icon::wifi_off, link_color);
    if (!live)
        label(link_x + 42, 42, stale_status ? "> 5 s" : "Opta assente", link_color);

    const uint16_t clock_ink = stale_status ? on_stale_container
                                           : has_clock ? text_color : on_error_container;
    card(display_, clock_card.x, clock_card.y, clock_card.width, clock_card.height,
         stale_status ? stale_container : has_clock ? panel : error_container,
         stale_status ? stale : has_clock ? success : error_color, true);
    icon(display_, clock_x + 12, 30, !stale_status && has_clock ? Icon::check_circle : Icon::warning,
         !stale_status && has_clock ? success : clock_ink);
    icon(display_, 748, 30, Icon::edit, clock_ink);
    if (has_clock)
    {
        time(snapshot_.current_clock);
        const int right = drawText(display_, clock_x + 40, 42, line, FreeMonoBold18pt7b, clock_ink);
        if (!stale_status)
        {
            date(snapshot_.current_clock);
            label(right + 7, 42, line);
        }
    }
    else
    {
        drawText(display_, clock_x + 40, 42, "--:--", FreeMonoBold18pt7b, clock_ink);
    }

    const char *alert = nullptr;
    if (stale_status)
        alert = "Dati vecchi: Opta non risponde. La gestione locale continua.";
    else if (!bypass)
    {
        switch (snapshot_.fault)
        {
        case RecoveryFaultStatus::none:
            if (switching_fault)
                alert = "Guasto di commutazione: ultimo comando mantenuto.";
            break;
        case RecoveryFaultStatus::invalid_clock:
            alert = "Orologio non valido: conferma data e ora.";
            break;
        case RecoveryFaultStatus::clock_unavailable:
            alert = "Orologio non disponibile: conferma data e ora.";
            break;
        case RecoveryFaultStatus::persisted_state_unavailable:
            alert = "Programmazione non disponibile: verifica le fasce.";
            break;
        default:
            alert = "Programmazione non valida: verifica le fasce.";
            break;
        }
    }
    if (alert)
    {
        const uint16_t ink = stale_status ? on_warning_container : on_error_container;
        card(display_, 18, 87, 764, 42,
             stale_status ? warning_container : error_container,
             stale_status ? warning : error_color, true);
        icon(display_, 34, 96, Icon::warning, ink);
        label(68, 108, alert, ink);
    }

    const int top = alert ? 137 : 91;
    const int bottom = message_[0] ? 351 : 385;
    const int middle = (top + bottom) / 2;
    if (bypass)
    {
        const bool active = snapshot_.bypass_status == MaintenanceBypassStatus::active;
        const uint16_t ink = active ? on_error_container : on_warning_container;
        card(display_, 18, top, 764, bottom - top,
             active ? error_container : warning_container,
             active ? error_color : warning, true);
        icon(display_, 42, top + 30, Icon::warning, ink);
        drawText(display_, 76, top + 42,
                 stale_status ? "Bypass (dato vecchio)" :
                 active ? "Bypass fisico attivo" : "Bypass rimosso",
                 FreeSansBold12pt7b, ink);
        label(42, middle - 12,
              stale_status ? "Stato attuale ignoto. Attendi il collegamento Opta." :
              active ? "Esclusione manutenzione attiva: controllo manuale sul quadro."
                     : "Conferma per riprendere il controllo automatico.", ink);
        if (active || !live)
            drawText(display_, 42, bottom - 36, "Nessun comando da touchscreen.",
                     FreeSansBold9pt7b, ink);
        else
            homeButton(Action::acknowledge_bypass, {42, bottom - 74, 716, 56},
                       "Conferma rimozione", Icon::check_circle, true);
    }
    else
    {
        const bool healthy = live && acknowledged && !fault && !switching_fault;
        const uint16_t ink = stale_status ? on_stale_container : text_color;
        const auto &next = snapshot_.next_transition;
        card(display_, 18, top, 764, bottom - top, stale_status ? stale_container : panel,
             stale_status ? stale : healthy || !acknowledged ? outline_variant : error_color,
             stale_status || fault || switching_fault);
        if (!stale_status)
            icon(display_, 42, top + 28, Icon::power, healthy && on ? success : muted);
        drawText(display_, stale_status ? 42 : 74, top + 40,
                 stale_status ? "Rele Opta (dato vecchio)" : "Rele Opta",
                 FreeSansBold9pt7b, ink);
        if (stale_status || healthy)
        {
            const uint16_t source_ink = stale_status ? ink : manual ? on_warning_container : primary;
            card(display_, 556, top + 23, 202, 34,
                 stale_status ? panel : manual ? warning_container : primary_container,
                 stale_status ? stale : manual ? warning : primary);
            icon(display_, 568, top + 28, manual ? Icon::bolt : Icon::calendar, source_ink);
            drawText(display_, 600, top + 40, manual ? "Manuale attivo" : "Programmazione",
                     FreeSansBold9pt7b, source_ink);
        }
        else if (acknowledged)
            drawText(display_, 522, top + 40,
                     switching_fault ? "Guasto di commutazione" :
                     clock_fault ? "Orologio da impostare" : "Guasto: ultimo comando",
                     FreeSansBold9pt7b, error_color, 236);

        const char *relay = !acknowledged ? "SCONOSCIUTO" :
                            stale_status ? (on ? "ON?" : "OFF?") : on ? "ON" : "OFF";
        const int relay_width = !acknowledged ? 260 : on && !stale_status ? 112 : 144;
        const int relay_x = (800 - relay_width) / 2;
        const int relay_y = middle - 36;
        const int detail_y = middle + (alert && message_[0] ? 23 : 35);
        card(display_, relay_x, relay_y - 35, relay_width, 70,
             stale_status ? panel : healthy && on ? success_container : stale_container,
             stale_status ? stale : healthy && on ? success : outline, true);
        drawText(display_, relay_x, relay_y, relay,
                 acknowledged ? FreeSansBold24pt7b : FreeSansBold18pt7b,
                 healthy && on ? on_success_container : ink, relay_width);

        if (!acknowledged || !clock_trusted || (!manual && !next.has_transition))
        {
            drawText(display_, 18, detail_y, !acknowledged ? "Nessun dato Opta" :
                     !clock_trusted ? "Orologio non affidabile - cambio non disponibile" :
                                      "Nessun cambio programmato", FreeSans12pt7b, ink, 764);
        }
        else
        {
            const CalendarClock &when = manual ? snapshot_.override_end : next.clock;
            const bool next_on = next.relay_command == RelayCommand::on;
            const char *when_label = next_on ? "ON alle" : "OFF alle";
            if (manual)
            {
                const bool force_on = snapshot_.override_mode == OverrideMode::force_on;
                when_label = force_on == on ? "Manuale fino alle" :
                             force_on ? "Manuale ON fino alle" : "Manuale OFF fino alle";
            }
            else if (on != next_on && !fault && !switching_fault)
                when_label = "fino alle";
            const CalendarClock &now = snapshot_.current_clock;
            const bool today = has_clock && when.year == now.year &&
                               when.month == now.month && when.day == now.day;
            time(when);
            char when_time[sizeof(line)];
            snprintf(when_time, sizeof(when_time), "%s", line);
            date(when);
            const char *when_date = today ? "Oggi" : line;
            int16_t left, text_top;
            uint16_t width, height;
            display_.setTextSize(1);
            display_.setFont(&FreeSans12pt7b);
            display_.getTextBounds(when_label, 0, 0, &left, &text_top, &width, &height);
            int total_width = width;
            display_.setFont(&FreeSansBold18pt7b);
            display_.getTextBounds(when_date, 0, 0, &left, &text_top, &width, &height);
            total_width += width + 24;
            display_.setFont(&FreeMonoBold24pt7b);
            display_.getTextBounds(when_time, 0, 0, &left, &text_top, &width, &height);
            total_width += width;
            int x = (800 - total_width) / 2;
            x = drawText(display_, x, detail_y, when_label, FreeSans12pt7b, ink);
            x = drawText(display_, x + 12, detail_y, when_time, FreeMonoBold24pt7b,
                         stale_status ? ink : primary);
            drawText(display_, x + 12, detail_y, when_date, FreeSansBold18pt7b, ink);
            if (manual && next.has_transition)
            {
                snprintf(line, sizeof(line), "Da programma: %s %s %02u/%02u %02u:%02u%s",
                         next.relay_command == RelayCommand::on ? "ON" : "OFF",
                         weekdayName(weekdayOf(next.clock.year, next.clock.month, next.clock.day)),
                         next.clock.day, next.clock.month, next.clock.minute_of_day / 60,
                         next.clock.minute_of_day % 60, stale_status ? "?" : "");
                drawText(display_, 18, detail_y + 31, line, FreeSans9pt7b, ink, 764);
            }
        }

        const int footer_y = bottom - 34;
        if (stale_status)
            label(42, footer_y, "Stato attuale ignoto - Rileggi prima di modificare", ink);
        else if (!acknowledged)
            label(42, footer_y, "Pompa: sconosciuta");
        else
        {
            const bool pump_confirmed = snapshot_.pump_operation ==
                PumpOperationConfirmation::confirmed_by_independent_evidence;
            icon(display_, 42, footer_y - 12, Icon::check_circle, muted);
            const int right = label(74, footer_y, "Confermato Opta");
            label(right + 24, footer_y, pump_confirmed ? "Pompa: confermata" : "Pompa: non confermata",
                  pump_confirmed ? success : warning);
            if (clock_fault)
                label(490, footer_y, "Tocca l'orologio per impostarlo", primary);
        }
    }

    display_.fillRect(18, 397, 764, 1, outline_variant);
    homeButton(Action::schedule, {18, 406, 376, 56}, "Programmazione",
               Icon::calendar, live && !fault && !bypass && !switching_fault);
    homeButton(Action::manual, {406, 406, 376, 56}, "Manuale", Icon::bolt, false);
}

void TouchUi::draw()
{
    redraw_ = false;
    target_count_ = 0;
    const auto button = [&](Action action, Rect bounds, const char *label,
                            bool selected = false, Icon symbol = Icon::none,
                            uint16_t accent = primary, bool soft_selected = false,
                            int argument = 0)
    {
        target(bounds, action, argument);
        paintButton(display_, bounds.x, bounds.y, bounds.width, bounds.height,
                    label, selected, symbol, accent, soft_selected);
    };
    char line[128];
    const auto body = [&](int x, int y, const char *value, uint16_t ink = muted,
                          int width = 0)
    {
        drawText(display_, x, y, value, FreeSans9pt7b, ink, width);
    };
    const auto title = [&](int x, int y, const char *value, uint16_t ink = text_color)
    {
        drawText(display_, x, y, value, FreeSansBold12pt7b, ink);
    };
    const auto mono = [&](int x, int y, const char *value, int width = 0,
                          uint16_t ink = primary)
    {
        drawText(display_, x, y, value, FreeMonoBold18pt7b, ink, width);
    };
    const auto badge = [&](Rect bounds, const char *value, uint16_t fill,
                           uint16_t ink, Icon symbol = Icon::none)
    {
        card(display_, bounds.x, bounds.y, bounds.width, bounds.height, fill, ink);
        drawText(display_, bounds.x, bounds.y + bounds.height / 2, value,
                 FreeSansBold9pt7b, ink, bounds.width, symbol);
    };
    const auto tab = [&](Action action, Rect bounds, const char *label,
                         const char *value, bool selected)
    {
        target(bounds, action);
        card(display_, bounds.x, bounds.y, bounds.width, bounds.height,
             selected ? primary_container : panel, selected ? primary : outline, true);
        drawText(display_, bounds.x + 16, bounds.y + 28, label, FreeSansBold9pt7b,
                 selected ? primary : text_color);
        drawText(display_, bounds.x + bounds.width - 162, bounds.y + 28,
                 value, FreeMonoBold12pt7b, selected ? primary : text_color, 152);
    };
    display_.startBuffering();
    display_.fillScreen(background);
    if (page_ != Page::home)
    {
        display_.fillRect(18, 74, 764, 1, outline_variant);
        display_.fillRect(18, 398, 764, 1, outline_variant);
    }
    const bool clock_trusted = status_.has_acknowledged_status &&
                               snapshot_.clock_status == ClockDisplayStatus::trusted &&
                               snapshot_.fault != RecoveryFaultStatus::invalid_clock &&
                               snapshot_.fault != RecoveryFaultStatus::clock_unavailable;
    const bool stale_status = status_.status == CommunicationStatus::stale;
    const bool live_status = status_.status == CommunicationStatus::live;
    const auto header = [&](const char *name, int link_right = 782)
    {
        button(Action::back, {18, 14, 48, 48}, "", false, Icon::back);
        title(82, 38, name);
        if (!live_status)
        {
            badge({link_right - 118, 21, 118, 34},
                 stale_status ? "Dati vecchi" : "Sconosciuto",
                 stale_status ? stale_container : warning_container,
                 stale_status ? on_stale_container : on_warning_container);
        }
    };
    if (page_ == Page::home)
    {
        drawHome(clock_trusted);
    }
    else if (page_ == Page::schedule)
    {
        header("Programmazione", dirty_schedule_ ? 528 : 650);
        if (dirty_schedule_)
        {
            badge({540, 21, 110, 34}, "Non salvato", warning_container, on_warning_container);
        }
        button(Action::reload, {662, 14, 120, 48}, "Rileggi", false, Icon::refresh);
        for (uint8_t i = 0; i < 7; ++i)
        {
            button(Action::read_day, {18 + i * 110, 82, 104, 48},
                   weekdays[i], weekdayForSlot(i) == weekday_,
                   Icon::none, primary, false, weekdayForSlot(i));
        }
        if (!schedule_loaded_)
        {
            card(display_, 18, 136, 764, 218, panel, outline_variant);
            body(36, 170, pending_.kind == Pending::none
                 ? "Premi Rileggi per leggere il giorno dall'Opta prima di modificarlo."
                 : pending_.kind == Pending::read_day ? "Lettura della giornata in corso."
                                                     : "Attendi la conferma dell'Opta.");
        }
        else
        {
            for (uint8_t i = 0; i < day_.period_count; ++i)
            {
                const SchedulePeriod &p = day_.periods[i];
                const int y = 136 + i * 56;
                const bool selected = i == period_index_;
                const Rect row = {18, y, 528, 50};
                target(row, Action::period, i);
                card(display_, row.x, row.y, row.width, row.height,
                     selected ? primary_container : panel,
                     selected ? primary : outline_variant, selected);
                snprintf(line, sizeof(line), "%02u:%02u > %02u:%02u",
                         p.start_minute / 60, p.start_minute % 60,
                         p.end_minute / 60, p.end_minute % 60);
                drawText(display_, 34, y + 25, line, FreeMonoBold12pt7b, text_color);
                if (p.end_minute < p.start_minute)
                {
                    snprintf(line, sizeof(line), "%s > %s",
                             weekdayName(weekday_),
                             weekdayName(static_cast<uint8_t>((weekday_ + 1) % 7)));
                    badge({340, y + 9, 118, 32}, line, warning_container, on_warning_container);
                }
                if (selected)
                {
                    icon(display_, 506, y + 13, Icon::edit, primary);
                }
            }
            if (day_.period_count == 0)
            {
                card(display_, 18, 136, 528, 120, panel, outline_variant);
                body(36, 170, "Nessuna fascia per questo giorno.");
            }
            card(display_, 558, 276, 224, 68, surface_container, outline_variant);
            snprintf(line, sizeof(line), "%u / %u fasce", day_.period_count, max_periods_per_weekday);
            body(558, 297, line, muted, 224);
            body(558, 322, "Sovrapposte = ON unico", muted, 224);
            button(Action::add_period, {558, 136, 224, 56}, "Aggiungi", false, Icon::add);
            button(Action::remove_period, {558, 204, 224, 56}, "Rimuovi", false, Icon::remove,
                   error_color);
        }
        if (schedule_loaded_)
        {
            button(Action::copy, {18, 406, 220, 56}, "Copia...", false, Icon::copy);
            snprintf(line, sizeof(line), "Salva %s", weekdayName(weekday_));
            button(Action::save, {558, 406, 224, 56}, line, dirty_schedule_, Icon::save);
        }
    }
    else if (page_ == Page::period)
    {
        const bool overnight = period_.end_minute < period_.start_minute;
        const uint8_t end_day = (weekday_ + overnight) % 7;
        snprintf(line, sizeof(line), "Fascia %u - %s", period_index_ + 1,
                 full_weekdays[weekday_ % 7]);
        header(line, overnight ? 568 : 782);
        if (overnight)
        {
            snprintf(line, sizeof(line), "Notturna: %s > %s",
                     weekdayName(weekday_), weekdayName(end_day));
            badge({580, 21, 202, 34}, line, warning_container, on_warning_container);
        }
        char label[24];
        snprintf(label, sizeof(label), "1. Inizio (%s)", weekdayName(weekday_));
        snprintf(line, sizeof(line), "%02u:%02u", period_.start_minute / 60, period_.start_minute % 60);
        tab(Action::first_step, {18, 82, 376, 56}, label, line, !second_step_);
        snprintf(label, sizeof(label), "2. Fine (%s)", weekdayName(end_day));
        snprintf(line, sizeof(line), "%02u:%02u", period_.end_minute / 60, period_.end_minute % 60);
        tab(Action::second_step, {406, 82, 376, 56}, label, line, second_step_);
        card(display_, 18, 150, 764, 204, panel, primary, true);
        const uint16_t value = second_step_ ? period_.end_minute
                                            : period_.start_minute;
        body(56, 194, "Ore", muted, 256);
        body(460, 194, "Minuti", muted, 272);
        button(Action::adjust_period, {56, 220, 72, 60}, "-", false, Icon::none, primary, false, -60);
        snprintf(line, sizeof(line), "%02u", value / 60);
        mono(128, 250, line, 112);
        button(Action::adjust_period, {240, 220, 72, 60}, "+", false, Icon::none, primary, false, 60);
        mono(364, 250, ":", 72, muted);
        button(Action::adjust_period, {460, 220, 72, 60}, "-", false, Icon::none, primary, false, -5);
        snprintf(line, sizeof(line), "%02u", value % 60);
        mono(532, 250, line, 128);
        button(Action::adjust_period, {660, 220, 72, 60}, "+", false, Icon::none, primary, false, 5);
        body(18, 324, "24:00 solo come fine. Orari uguali o fascia di 24 ore non validi.",
             muted, 764);
        button(Action::cancel, {18, 406, 190, 56},
               second_step_ ? "Inizio" : "Annulla", false, Icon::back);
        button(Action::confirm, {558, 406, 224, 56},
               second_step_ ? "Applica" : "Avanti", true,
               second_step_ ? Icon::check : Icon::none);
    }
    else if (page_ == Page::copy)
    {
        snprintf(line, sizeof(line), "Copia fasce di %s",
                 weekdayName(weekday_));
        header(line, 634);
        snprintf(line, sizeof(line), "%u fasce", day_.period_count);
        drawText(display_, 646, 38, line, FreeMonoBold12pt7b, primary, 136);
        body(18, 109, "Scegli i giorni da sostituire:", text_color);
        uint8_t selected_days = 0;
        for (uint8_t i = 0; i < 7; ++i)
        {
            const int x = 18 + i * 110;
            const uint8_t weekday = weekdayForSlot(i);
            const bool source = weekday == weekday_;
            const bool selected = (copy_targets_ & (1u << weekday)) != 0;
            selected_days += selected;
            const Rect day_card = {x, 130, 104, 104};
            if (!source)
            {
                target(day_card, Action::toggle_copy, weekday);
            }
            card(display_, day_card.x, day_card.y, day_card.width, day_card.height,
                 source ? stale_container : selected ? primary_container
                                                       : panel,
                 selected ? primary : outline, true);
            drawText(display_, x, 155, weekdays[i], FreeSansBold9pt7b, text_color, 104);
            if (source)
            {
                icon(display_, x + 40, 175, Icon::lock, muted);
                body(x, 216, "Fonte", muted, 104);
            }
            else
            {
                display_.drawRoundRect(x + 39, 180, 26, 26, 4, selected ? primary : outline);
                if (selected)
                {
                    icon(display_, x + 40, 181, Icon::check, primary);
                }
            }
        }
        card(display_, 18, 270, 764, 84, warning_container, warning, true);
        icon(display_, 36, 300, Icon::warning, on_warning_container);
        body(72, 301, "Sostituisce tutte le fasce dei giorni scelti.", on_warning_container);
        body(72, 326, "Se cambia la programmazione, annulla il manuale attivo.", on_warning_container);
        button(Action::cancel, {18, 406, 190, 56}, "Annulla");
        snprintf(line, sizeof(line), selected_days == 1 ? "Sostituisci %u giorno" :
                 "Sostituisci %u giorni", selected_days);
        button(Action::confirm, {500, 406, 282, 56}, line, selected_days != 0, Icon::copy, error_color);
    }
    else if (page_ == Page::clock)
    {
        header("Orologio Opta", 554);
        const bool current = live_status && clock_trusted && snapshot_.has_current_clock;
        badge({566, 21, 216, 34},
              current ? "Opta confermato" : "Non confermato",
              current ? success_container : warning_container,
              current ? on_success_container : on_warning_container,
              current ? Icon::check_circle : Icon::warning);
        snprintf(line, sizeof(line), "%02u/%02u/%04u", clock_.day, clock_.month, clock_.year);
        tab(Action::first_step, {18, 82, 376, 56}, "1. Data", line, !second_step_);
        snprintf(line, sizeof(line), "%02u:%02u", clock_.minute_of_day / 60, clock_.minute_of_day % 60);
        tab(Action::second_step, {406, 82, 376, 56}, "2. Ora", line, second_step_);
        const char *date_labels[] = {"Giorno", "Mese", "Anno"};
        const char *time_labels[] = {"Ore", "Minuti"};
        const unsigned date[] = {clock_.day, clock_.month, clock_.year};
        const unsigned time[] = {clock_.minute_of_day / 60u, clock_.minute_of_day % 60u};
        const int count = second_step_ ? 2 : 3;
        const int width = (764 - (count - 1) * 12) / count;
        const Action adjust = second_step_ ? Action::adjust_time : Action::adjust_date;
        for (int i = 0; i < count; ++i)
        {
            const int x = 18 + i * (width + 12);
            card(display_, x, 150, width, 204, panel, outline_variant);
            body(x, 182, second_step_ ? time_labels[i] : date_labels[i], muted, width);
            snprintf(line, sizeof(line), i == 2 ? "%04u" : "%02u", second_step_ ? time[i] : date[i]);
            mono(x, 235, line, width);
            const int gap = second_step_ ? 80 : 32;
            const int start = x + (width - 128 - gap) / 2;
            button(adjust, {start, 280, 64, 56}, "-", false, Icon::none, primary, false, -1 - i);
            button(adjust, {start + 64 + gap, 280, 64, 56}, "+", false, Icon::none, primary, false, 1 + i);
        }
        body(218, 434, "Ora legale manuale", muted, 270);
        button(Action::cancel, {18, 406, 190, 56},
               second_step_ ? "Data" : "Annulla", false, Icon::back);
        button(Action::confirm, {500, 406, 282, 56},
               second_step_ ? "Verifica orologio" : "Avanti - Ora", true);
    }
    else if (page_ == Page::override)
    {
        const bool active =
            snapshot_.override_type != ManualOverrideType::none;
        header("Manuale", active ? 468 : 782);
        if (active)
        {
            button(Action::cancel_override, {480, 14, 302, 48},
                   "Torna a programmazione", false, Icon::back, warning);
        }
        button(Action::force_on, {18, 82, 376, 56}, "ON",
               override_mode_ == OverrideMode::force_on);
        button(Action::force_off, {406, 82, 376, 56}, "OFF",
               override_mode_ == OverrideMode::force_off);
        card(display_, 18, 148, 764, 206, panel, outline_variant);
        button(Action::duration, {30, 160, 366, 48}, "Durata",
               override_type_ == ManualOverrideType::duration,
               Icon::none, primary, true);
        button(Action::end_time, {404, 160, 366, 48}, "Ora di fine",
               override_type_ == ManualOverrideType::end_time,
               Icon::none, primary, true);
        const bool duration = override_type_ == ManualOverrideType::duration;
        const uint16_t value = duration ? override_minutes_ : override_end_minute_;
        const char *steps[] = {"-1 ora", "-5 min", "+5 min", "+1 ora"};
        const char *shortcuts[] = {"30 min", "1 ora", "2 ore", "4 ore"};
        for (uint8_t i = 0; i < 4; ++i)
        {
            button(duration ? Action::duration_preset : Action::adjust_end_time,
                   {30 + i * 188, 218, 176, 48},
                   duration ? shortcuts[i] : steps[i],
                   duration && override_minutes_ == duration_presets[i],
                   Icon::none, primary, false,
                   duration ? duration_presets[i] : end_time_steps[i]);
        }
        snprintf(line, sizeof(line), "%02u:%02u", value / 60, value % 60);
        mono(270, 310, line, 260);
        if (duration)
        {
            button(Action::adjust_duration, {210, 282, 64, 56}, "-", false, Icon::none, primary, false, -5);
            button(Action::adjust_duration, {526, 282, 64, 56}, "+", false, Icon::none, primary, false, 5);
        }
        button(Action::cancel, {18, 406, 190, 56}, "Annulla");
        button(Action::confirm, {500, 406, 282, 56},
               override_mode_ == OverrideMode::force_on ? "Verifica ON" : "Verifica OFF",
               true, Icon::bolt);
    }
    else if (page_ == Page::confirm_override)
    {
        const bool active =
            snapshot_.override_type != ManualOverrideType::none;
        header(active ? "Manuale gia' attivo" : "Conferma manuale",
               active ? 656 : 782);
        if (active)
        {
            badge({668, 21, 114, 34}, live_status ? "Attivo" : "Ultimo", warning_container,
                  on_warning_container, Icon::bolt);
        }
        const uint16_t current_ink = active ? on_warning_container : text_color;
        card(display_, 18, 86, 376, 268,
             active ? warning_container : surface_container,
             active ? warning : outline_variant, true);
        card(display_, 406, 86, 376, 268, panel, primary, true);
        title(38, 116, live_status ? "Attuale sull'Opta" : "Ultimo dato Opta", current_ink);
        const auto expiry = [&](int x, const CalendarClock &end, uint16_t ink)
        {
            snprintf(line, sizeof(line), "alle %02u:%02u", end.minute_of_day / 60,
                     end.minute_of_day % 60);
            drawText(display_, x, 205, line, FreeMonoBold12pt7b, ink);
            snprintf(line, sizeof(line), "Fino al %02u/%02u/%04u", end.day, end.month, end.year);
            body(x, 233, line, ink);
        };
        if (active)
        {
            drawText(display_, 38, 162, snapshot_.override_mode == OverrideMode::force_on ? "ON" : "OFF",
                     FreeSansBold18pt7b, current_ink);
            expiry(38, snapshot_.override_end, current_ink);
            button(Action::cancel_override, {36, 280, 340, 56}, "Torna a programmazione",
                   false, Icon::back, warning);
        }
        else
        {
            body(38, 160, "Nessun comando manuale", text_color);
            body(38, 189, "Segue la programmazione");
        }
        title(426, 116, "Nuova richiesta", primary);
        drawText(display_, 426, 162, override_mode_ == OverrideMode::force_on ? "ON" : "OFF",
                 FreeSansBold18pt7b, text_color);
        expiry(426, override_preview_, primary);
        body(426, 261, override_type_ == ManualOverrideType::duration ? "Durata trascorsa" : "Ora locale");
        body(426, 320, active ? "Sostituisce l'attuale. Si azzera al riavvio."
                              : "Si azzera al riavvio.");
        button(Action::cancel, {18, 406, 190, 56}, "Annulla");
        button(Action::confirm, {500, 406, 282, 56},
               active ? "Sostituisci" : "Conferma", true,
               Icon::check, active ? error_color : primary);
    }
    else if (page_ == Page::confirm_initialize)
    {
        header("Programmazione non leggibile", 594);
        badge({606, 21, 176, 34}, "Dati non validi", error_container, on_error_container);
        card(display_, 18, 86, 376, 268, panel, primary, true);
        card(display_, 406, 86, 376, 268, warning_container, warning, true);
        icon(display_, 36, 110, Icon::refresh, primary);
        title(68, 122, "1. Rileggi da Opta", primary);
        body(36, 170, "Prova a leggere di nuovo i dati salvati.");
        button(Action::reload, {36, 288, 340, 56}, "Rileggi", true, Icon::refresh);
        icon(display_, 424, 110, Icon::warning, on_warning_container);
        title(456, 122, "2. Inizializza", on_warning_container);
        body(424, 170, "Prepara una programmazione vuota.", on_warning_container);
        body(424, 204, "La scrittura richiede conferma.", on_warning_container);
        button(Action::initialize, {424, 288, 340, 56}, "Inizializza", true,
               Icon::warning, error_color);
        body(18, 434, "Modifica bloccata fino al ripristino");
        button(Action::home, {558, 406, 224, 56}, "Home");
    }
    else
    {
        const bool save = page_ == Page::confirm_save;
        header(save ? "Sostituisci la giornata?" : "Conferma orologio?");
        card(display_, 18, 86, 764, 156, panel, primary, true);
        card(display_, 18, 254, 764, 100, warning_container, warning, true);
        icon(display_, 36, 292, Icon::warning, on_warning_container);
        if (save)
        {
            snprintf(line, sizeof(line), "Giornata: %s", full_weekdays[weekday_ % 7]);
            title(38, 122, line);
            snprintf(line, sizeof(line), "Fasce da salvare: %u", day_.period_count);
            body(38, 177, line);
            body(72, 291, "Tutte le fasce del giorno saranno sostituite.", on_warning_container);
            body(72, 318, "Se cambia la programmazione, annulla il manuale attivo.", on_warning_container);
        }
        else
        {
            snprintf(line, sizeof(line), "%02u/%02u/%04u  %02u:%02u",
                     clock_.day, clock_.month, clock_.year,
                     clock_.minute_of_day / 60, clock_.minute_of_day % 60);
            title(38, 122, "Nuova data e ora locale", primary);
            mono(38, 177, line);
            body(72, 291, "L'orologio Opta guida la programmazione.", on_warning_container);
            body(72, 318, "La conferma puo' cambiare subito il rele'.", on_warning_container);
        }
        button(Action::cancel, {18, 406, 190, 56}, "Annulla");
        button(Action::confirm, {500, 406, 282, 56},
               save ? "Salva giornata" : "Conferma orologio", true,
               save ? Icon::save : Icon::check, save ? error_color : primary);
    }
    if (message_[0])
    {
        const uint16_t borders[] = {warning, primary, success, error_color};
        const uint16_t inks[] = {on_warning_container, primary, on_success_container, on_error_container};
        const uint16_t fills[] = {warning_container, primary_container,
                                  success_container, error_container};
        const Icon symbols[] = {Icon::warning, Icon::clock, Icon::check_circle, Icon::close_circle};
        const auto tone = static_cast<uint8_t>(tone_);
        const int y = page_ == Page::home ? 359 : 361;
        card(display_, 18, y, 764, 32, fills[tone], borders[tone], true);
        drawText(display_, 30, y + 16, message_, FreeSans9pt7b, inks[tone], 0, symbols[tone]);
    }
    display_.endBuffering();
}
