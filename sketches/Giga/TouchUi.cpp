#include "TouchUi.h"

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

    void text(GigaDisplay_GFX &display, int x, int y, const char *value,
              uint8_t size = 2, uint16_t color = white)
    {
        display.setTextColor(color);
        display.setTextSize(size);
        display.setCursor(x, y);
        display.print(value);
    }

    enum class Icon
    {
        none,
        calendar,
        clock,
        adjust,
        warning,
        back,
        wifi,
        check,
        bolt,
        add,
        remove,
        copy,
        save,
        heater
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
        case Icon::adjust:
            display.drawLine(x + 2, y + 6, x + 21, y + 6, color);
            display.drawLine(x + 2, y + 12, x + 21, y + 12, color);
            display.drawLine(x + 2, y + 18, x + 21, y + 18, color);
            display.fillRect(x + 7, y + 3, 3, 7, color);
            display.fillRect(x + 15, y + 9, 3, 7, color);
            display.fillRect(x + 9, y + 15, 3, 7, color);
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
            display.drawLine(x + 2, y + 8, x + 12, y + 3, color);
            display.drawLine(x + 12, y + 3, x + 22, y + 8, color);
            display.drawLine(x + 6, y + 13, x + 12, y + 10, color);
            display.drawLine(x + 12, y + 10, x + 18, y + 13, color);
            display.fillRect(x + 10, y + 17, 5, 5, color);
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
        case Icon::none:
            break;
        }
    }

    void paintButton(GigaDisplay_GFX &display, int x, int y, int width, int height,
                const char *label, bool selected = false,
                Icon symbol = Icon::none, uint16_t accent = primary,
                bool soft_selected = false)
    {
        const int icon_width = symbol == Icon::none ? 0 : *label ? 32
                                                                 : 24;
        const int length = static_cast<int>(strlen(label));
        const uint8_t size = length * 12 + icon_width > width - 8 ? 1 : 2;
        const int left = x + (width - icon_width - length * 6 * size) / 2;
        const uint16_t ink = selected            ? soft_selected ? primary : white
                             : accent == primary ? text_color
                                                 : accent;
        display.fillRoundRect(
            x, y, width, height, 7,
            selected ? soft_selected ? primary_container : accent : panel);
        display.drawRoundRect(
            x, y, width, height, 7,
            selected || accent != primary ? accent : outline);
        icon(display, left, y + (height - 24) / 2, symbol,
             selected && !soft_selected ? white : accent);
        text(display, left + icon_width, y + (height - 8 * size) / 2, label, size,
             ink);
    }

    void chip(GigaDisplay_GFX &display, int right, const char *label,
              uint16_t fill, uint16_t color)
    {
        const int width = static_cast<int>(strlen(label)) * 12 + 24;
        display.fillRoundRect(right - width, 12, width, 40, 5, fill);
        display.drawRoundRect(right - width, 12, width, 40, 5, color);
        text(display, right - width + 12, 24, label, 2, color);
    }

    void card(GigaDisplay_GFX &display, int x, int y, int width, int height,
              uint16_t fill, uint16_t border)
    {
        display.fillRoundRect(x, y, width, height, 10, fill);
        display.drawRoundRect(x, y, width, height, 10, border);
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
        message("In attesa di risposta dall'Opta...");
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
            message("Programmazione letta dall'Opta.");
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
            message("Comando manuale annullato.");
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
    display_.startBuffering();
    display_.fillScreen(background);
    display_.fillRect(0, 0, 800, 64, panel);
    display_.fillRect(0, 62, 800, 2, outline_variant);
    const bool clock_trusted = status_.has_acknowledged_status &&
                               snapshot_.clock_status == ClockDisplayStatus::trusted &&
                               snapshot_.fault != RecoveryFaultStatus::invalid_clock &&
                               snapshot_.fault != RecoveryFaultStatus::clock_unavailable;
    const bool stale_status = status_.status == CommunicationStatus::stale;
    const bool live_status = status_.status == CommunicationStatus::live;
    // Every page title sits next to a link warning when data is not live.
    const auto header = [&](const char *title, int chip_right)
    {
        button(Action::back, {12, 8, 64, 48}, "", false, Icon::back);
        text(display_, 92, 20, title, 3, text_color);
        if (!live_status)
        {
            chip(display_, chip_right,
                 stale_status ? "Dati vecchi" : "Sconosciuto",
                 stale_status ? stale_container : warning_container,
                 stale_status ? on_stale_container : on_warning_container);
        }
    };
    if (page_ == Page::home)
    {
        const bool bypass =
            snapshot_.bypass_status != MaintenanceBypassStatus::none;
        const bool fault = snapshot_.fault != RecoveryFaultStatus::none;
        const bool switching_fault =
            snapshot_.switching_fault == SwitchingFaultStatus::active;
        icon(display_, 16, 20, bypass ? Icon::warning : Icon::heater,
             bypass ? error_color : primary);
        text(display_, 52, 20, bypass ? "Manutenzione" : "Acqua Calda", 3,
             text_color);
        if (live_status)
        {
            card(display_, 464, 8, 52, 48, success_container, success);
            icon(display_, 478, 20, Icon::wifi, on_success_container);
        }
        else
        {
            chip(display_, 516,
                 stale_status ? "Dati vecchi" : "Sconosciuto",
                 stale_status ? stale_container : warning_container,
                 stale_status ? on_stale_container : on_warning_container);
        }
        const Rect clock_card = {528, 6, 260, 52};
        target(clock_card, Action::clock);
        card(display_, clock_card.x, clock_card.y, clock_card.width, clock_card.height,
             stale_status ? stale_container : clock_trusted ? panel
                                                            : error_container,
             stale_status ? stale : clock_trusted ? success
                                                  : error_color);
        if (snapshot_.has_current_clock && clock_trusted)
        {
            const CalendarClock &now = snapshot_.current_clock;
            icon(display_, 536, 20,
                 stale_status ? Icon::warning : Icon::check,
                 stale_status ? on_stale_container : success);
            snprintf(line, sizeof(line),
                     stale_status ? "%02u:%02u?" : "%02u:%02u",
                     now.minute_of_day / 60, now.minute_of_day % 60);
            text(display_, 566, 20, line, 3,
                 stale_status ? on_stale_container : text_color);
            snprintf(line, sizeof(line), "%s %02u/%02u",
                     weekdayName(weekdayOf(now.year, now.month, now.day)),
                     now.day, now.month);
            text(display_, 674, 24, line, 2,
                 stale_status ? on_stale_container : muted);
        }
        else
        {
            text(display_, 540, 20, "--:--", 3, on_error_container);
            text(display_, 644, 28,
                 clock_trusted ? "NON DISPONIBILE" : "NON AFFIDABILE",
                 1, on_error_container);
        }

        const char *alert = nullptr;
        if (stale_status)
        {
            alert = "Dati vecchi: Opta non risponde. La gestione locale continua.";
        }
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
            const uint16_t ink =
                stale_status ? on_warning_container : on_error_container;
            card(display_, 12, 70, 776, 40,
                 stale_status ? warning_container : error_container,
                 stale_status ? warning : error_color);
            icon(display_, 32, 74, Icon::warning, ink);
            text(display_, 62, 82, alert, 2, ink);
        }
        const int top = alert ? 118 : 76;
        const int height = 386 - top;

        if (bypass)
        {
            const bool active =
                snapshot_.bypass_status == MaintenanceBypassStatus::active;
            const uint16_t ink =
                active ? on_error_container : on_warning_container;
            card(display_, 12, top, 776, height,
                 active ? error_container : warning_container,
                 active ? error_color : warning);
            text(display_, 40, top + 28,
                 active ? "Bypass fisico attivo" : "Bypass rimosso", 4, ink);
            text(display_, 40, top + 86,
                 active ? "Esclusione manutenzione attiva: controllo manuale."
                        : "Conferma per riprendere il controllo automatico.",
                 2, ink);
            if (active)
            {
                text(display_, 40, top + 122, "Nessun comando da touchscreen.",
                     2, ink);
            }
            else
            {
                button(Action::acknowledge_bypass, {250, 300, 300, 60}, "Conferma rimozione", true,
                       Icon::none);
            }
        }
        else
        {
            const uint16_t fill = stale_status ? stale_container : panel;
            const uint16_t border = stale_status ? stale : outline_variant;
            const uint16_t ink = stale_status ? on_stale_container : text_color;
            const uint16_t soft = stale_status ? on_stale_container : muted;
            const bool on = status_.has_acknowledged_status &&
                            status_.relay_command == RelayCommand::on;

            card(display_, 12, top, 776, height, fill, border);
            text(display_, 30, top + 16,
                 stale_status ? "Rele Opta (dato vecchio)" : "Rele Opta", 2,
                 soft);
            const char *relay = !status_.has_acknowledged_status
                                    ? "SCONOSCIUTO"
                                : stale_status ? on ? "ON?" : "OFF?"
                                : on           ? "ON"
                                               : "OFF";
            const uint8_t relay_size = strlen(relay) > 5 ? 3 : 6;
            card(display_, 30, top + 48, 250, 84,
                 on && !stale_status ? success_container : surface_container,
                 on && !stale_status ? success : outline_variant);
            text(display_,
                 155 - static_cast<int>(strlen(relay)) * 3 * relay_size,
                 top + 90 - 4 * relay_size, relay, relay_size,
                 on && !stale_status ? on_success_container : ink);
            const char *command_source =
                !status_.has_acknowledged_status ? "Nessun dato Opta" :
                stale_status ? "Stato attuale ignoto" :
                switching_fault ? "Guasto di commutazione" :
                fault ? "Guasto: ultimo comando" :
                snapshot_.override_type != ManualOverrideType::none ? "Manuale attivo" :
                "Da programma";
            text(display_, 320, top + 20, command_source, 2, ink);
            const bool pump_confirmed =
                snapshot_.pump_operation ==
                PumpOperationConfirmation::confirmed_by_independent_evidence;
            text(display_, 30, top + 150,
                 !status_.has_acknowledged_status ? "Pompa: sconosciuta" : stale_status ? "Pompa: Non aggiornato"
                                                                       : pump_confirmed ? "Pompa: confermata"
                                                                                        : "Pompa: non confermata",
                 2, pump_confirmed && !stale_status ? success : warning);

            text(display_, 320, top + 58, "Prossimo cambio", 2, soft);
            if (!status_.has_acknowledged_status)
            {
                text(display_, 320, top + 84, "Sconosciuto", 2, ink);
            }
            else if (!snapshot_.next_transition.has_transition)
            {
                text(display_, 320, top + 84, "Nessuno", 2, ink);
            }
            else
            {
                const CalendarClock &next = snapshot_.next_transition.clock;
                snprintf(line, sizeof(line), "%s %s %02u/%02u %02u:%02u%s",
                         snapshot_.next_transition.relay_command == RelayCommand::on
                             ? "ON"
                             : "OFF",
                         weekdayName(weekdayOf(next.year, next.month, next.day)),
                         next.day, next.month, next.minute_of_day / 60,
                         next.minute_of_day % 60, stale_status ? "?" : "");
                text(display_, 320, top + 84, line, 2, ink);
            }
            text(display_, 320, top + 122, "Manuale", 2, soft);
            if (!status_.has_acknowledged_status)
            {
                text(display_, 320, top + 148, "Sconosciuto", 2, ink);
            }
            else if (snapshot_.override_type == ManualOverrideType::none)
            {
                text(display_, 320, top + 148, "Nessuna", 2, ink);
            }
            else
            {
                const CalendarClock &end = snapshot_.override_end;
                snprintf(line, sizeof(line), "%s fino %s %02u/%02u %02u:%02u%s",
                         snapshot_.override_mode == OverrideMode::force_on
                             ? "ON"
                             : "OFF",
                         weekdayName(weekdayOf(end.year, end.month, end.day)),
                         end.day, end.month, end.minute_of_day / 60,
                         end.minute_of_day % 60, stale_status ? "?" : "");
                text(display_, 320, top + 148, line, 2,
                     stale_status ? on_stale_container : warning);
            }
        }
        button(Action::schedule, {12, 398, 380, 56}, "Programma",
               !fault && !bypass, Icon::calendar);
        button(Action::manual, {408, 398, 380, 56}, "Manuale", false, Icon::bolt);
    }
    else if (page_ == Page::schedule)
    {
        header("Programma", dirty_schedule_ ? 480 : 640);
        if (dirty_schedule_)
        {
            chip(display_, 640, "Non salvato", warning_container,
                 on_warning_container);
        }
        button(Action::reload, {652, 8, 136, 48}, "Rileggi");
        for (uint8_t i = 0; i < 7; ++i)
        {
            button(Action::read_day, {12 + i * 112, 72, 104, 52},
                   weekdays[i], weekdayForSlot(i) == weekday_,
                   Icon::none, primary, false, weekdayForSlot(i));
        }
        if (!schedule_loaded_)
        {
            text(display_, 24, 160, "Premi Rileggi per leggere il giorno", 2,
                 text_color);
            text(display_, 24, 190, "dall'Opta prima di modificarlo.", 2,
                 muted);
        }
        else
        {
            for (uint8_t i = 0; i < day_.period_count; ++i)
            {
                const SchedulePeriod &p = day_.periods[i];
                const int y = 132 + i * 60;
                const bool selected = i == period_index_;
                const Rect row = {12, y, 540, 54};
                target(row, Action::period, i);
                card(display_, row.x, row.y, row.width, row.height,
                     selected ? primary_container : panel,
                     selected ? primary : outline_variant);
                snprintf(line, sizeof(line), "%02u:%02u > %02u:%02u",
                         p.start_minute / 60, p.start_minute % 60,
                         p.end_minute / 60, p.end_minute % 60);
                text(display_, 30, y + 15, line, 3, text_color);
                if (p.end_minute < p.start_minute)
                {
                    snprintf(line, sizeof(line), "%s > %s",
                             weekdayName(weekday_),
                             weekdayName(static_cast<uint8_t>((weekday_ + 1) % 7)));
                    text(display_, 300, y + 19, line, 2, warning);
                }
                if (selected)
                {
                    text(display_, 450, y + 19, "Tocca", 2, primary);
                }
            }
            if (day_.period_count == 0)
            {
                text(display_, 24, 160, "Nessuna fascia per questo giorno.",
                     2, muted);
            }
            snprintf(line, sizeof(line),
                     "%u / 4 fasce - Sovrapposte = ON unico", day_.period_count);
            text(display_, 24, 376, line, 2, muted);
            button(Action::add_period, {568, 132, 220, 60}, "Aggiungi", false, Icon::add);
            button(Action::remove_period, {568, 204, 220, 60}, "Rimuovi", false, Icon::remove,
                   error_color);
        }
        button(Action::copy, {12, 398, 220, 56}, "Copia...", false, Icon::copy);
        snprintf(line, sizeof(line), "Salva %s", weekdayName(weekday_));
        button(Action::save, {568, 398, 220, 56}, line, dirty_schedule_, Icon::save);
    }
    else if (page_ == Page::period)
    {
        const bool overnight = period_.end_minute < period_.start_minute;
        if (!live_status && overnight)
        {
            snprintf(line, sizeof(line), "Fascia %u", period_index_ + 1);
        }
        else
        {
            snprintf(line, sizeof(line), "Fascia %u - %s", period_index_ + 1,
                     full_weekdays[weekday_ % 7]);
        }
        header(line, overnight ? 530 : 788);
        if (overnight)
        {
            snprintf(line, sizeof(line), "Notturna: %s > %s",
                     weekdayName(weekday_),
                     weekdayName(static_cast<uint8_t>((weekday_ + 1) % 7)));
            chip(display_, 788, line, warning_container, on_warning_container);
        }
        snprintf(line, sizeof(line), "1. Inizio (%s)   %02u:%02u",
                 weekdayName(weekday_),
                 period_.start_minute / 60, period_.start_minute % 60);
        button(Action::first_step, {20, 76, 370, 56}, line, !second_step_,
               Icon::none, primary, true);
        snprintf(line, sizeof(line), "2. Fine (%s)   %02u:%02u",
                 weekdayName(static_cast<uint8_t>(
                     (weekday_ + (overnight ? 1 : 0)) % 7)),
                 period_.end_minute / 60, period_.end_minute % 60);
        button(Action::second_step, {410, 76, 370, 56}, line, second_step_,
               Icon::none, primary, true);
        card(display_, 20, 144, 760, 196, panel, primary);
        const uint16_t value = second_step_ ? period_.end_minute
                                            : period_.start_minute;
        text(display_, 160, 170, "Ore", 2, muted);
        text(display_, 535, 170, "Minuti", 2, muted);
        button(Action::adjust_period, {56, 220, 72, 60}, "-", false, Icon::none, primary, false, -60);
        snprintf(line, sizeof(line), "%02u", value / 60);
        text(display_, 156, 234, line, 4, primary);
        button(Action::adjust_period, {240, 220, 72, 60}, "+", false, Icon::none, primary, false, 60);
        text(display_, 385, 234, ":", 4, muted);
        button(Action::adjust_period, {460, 220, 72, 60}, "-", false, Icon::none, primary, false, -5);
        snprintf(line, sizeof(line), "%02u", value % 60);
        text(display_, 556, 234, line, 4, primary);
        button(Action::adjust_period, {660, 220, 72, 60}, "+", false, Icon::none, primary, false, 5);
        text(display_, 24, 362,
             "24:00 valido come fine. Orari uguali o 24 ore: non validi.",
             2, muted);
        button(Action::cancel, {28, 398, 190, 56},
               second_step_ ? "Inizio" : "Annulla", false, Icon::back);
        button(Action::confirm, {570, 398, 190, 56},
               second_step_ ? "Applica" : "Avanti", true,
               second_step_ ? Icon::check : Icon::none);
    }
    else if (page_ == Page::copy)
    {
        snprintf(line, sizeof(line), "Copia fasce di %s",
                 weekdayName(weekday_));
        header(line, 640);
        snprintf(line, sizeof(line), "%u fasce", day_.period_count);
        chip(display_, 788, line, primary_container, primary);
        text(display_, 30, 100, "Scegli i giorni da sostituire:", 2,
             text_color);
        uint8_t selected_days = 0;
        for (uint8_t i = 0; i < 7; ++i)
        {
            const int x = 30 + i * 106;
            const uint8_t weekday = weekdayForSlot(i);
            const bool source = weekday == weekday_;
            const bool selected = (copy_targets_ & (1u << weekday)) != 0;
            selected_days += selected;
            const Rect day_card = {x, 140, 100, 112};
            if (!source)
            {
                target(day_card, Action::toggle_copy, weekday);
            }
            card(display_, day_card.x, day_card.y, day_card.width, day_card.height,
                 source ? surface_container : selected ? primary_container
                                                       : panel,
                 selected ? primary : outline);
            text(display_, x + 23, 156, weekdays[i], 3, text_color);
            if (source)
            {
                text(display_, x + 20, 214, "Fonte", 2, muted);
            }
            else
            {
                card(display_, x + 34, 204, 32, 32, panel, primary);
                if (selected)
                {
                    icon(display_, x + 38, 208, Icon::check, primary);
                }
            }
        }
        card(display_, 30, 280, 736, 92, warning_container, warning);
        text(display_, 50, 302, "Sostituisce i giorni scelti e annulla", 2,
             on_warning_container);
        text(display_, 50, 334, "l'eventuale comando manuale attivo.", 2,
             on_warning_container);
        button(Action::cancel, {28, 398, 190, 56}, "Annulla");
        snprintf(line, sizeof(line), "Sostituisci %u giorni", selected_days);
        button(Action::confirm, {500, 398, 260, 56}, line, true, Icon::none,
               error_color);
    }
    else if (page_ == Page::clock)
    {
        header("Orologio Opta", 560);
        chip(display_, 788,
             clock_trusted ? "Confermato" : "Non confermato",
             clock_trusted ? success_container : warning_container,
             clock_trusted ? on_success_container : on_warning_container);
        snprintf(line, sizeof(line), "1. Data   %02u/%02u/%04u",
                 clock_.day, clock_.month, clock_.year);
        button(Action::first_step, {20, 76, 370, 56}, line, !second_step_,
               Icon::none, primary, true);
        snprintf(line, sizeof(line), "2. Ora   %02u:%02u",
                 clock_.minute_of_day / 60, clock_.minute_of_day % 60);
        button(Action::second_step, {410, 76, 370, 56}, line, second_step_,
               Icon::none, primary, true);
        const char *date_labels[] = {"Giorno", "Mese", "Anno"};
        const unsigned int date[] = {clock_.day, clock_.month, clock_.year};
        for (uint8_t i = 0; !second_step_ && i < 3; ++i)
        {
            const int x = 20 + i * 257;
            card(display_, x, 144, 246, 224, panel, outline_variant);
            text(display_, x + 18, 160, date_labels[i], 2, muted);
            snprintf(line, sizeof(line), i == 2 ? "%04u" : "%02u", date[i]);
            text(display_, x + 82, 205, line, 4, text_color);
            button(Action::adjust_date, {x + 42, 284, 64, 60}, "-", false, Icon::none, primary, false, -1 - i);
            button(Action::adjust_date, {x + 140, 284, 64, 60}, "+", false, Icon::none, primary, false, 1 + i);
        }
        const unsigned int time[] = {
            static_cast<unsigned int>(clock_.minute_of_day / 60),
            static_cast<unsigned int>(clock_.minute_of_day % 60)};
        for (uint8_t i = 0; second_step_ && i < 2; ++i)
        {
            const int x = 20 + i * 390;
            card(display_, x, 144, 370, 224, panel, outline_variant);
            text(display_, x + 156, 160, i == 0 ? "Ore" : "Minuti", 2, muted);
            snprintf(line, sizeof(line), "%02u", time[i]);
            text(display_, x + 160, 205, line, 4, text_color);
            button(Action::adjust_time, {x + 80, 284, 64, 60}, "-", false, Icon::none, primary, false, -1 - i);
            button(Action::adjust_time, {x + 226, 284, 64, 60}, "+", false, Icon::none, primary, false, 1 + i);
        }
        // text(display_, 290, 420, "Ora legale manuale", 2, muted);
        button(Action::cancel, {28, 398, 190, 56},
               second_step_ ? "Data" : "Annulla", false, Icon::back);
        button(Action::confirm, {500, 398, 260, 56},
               second_step_ ? "Conferma orologio" : "Avanti - Ora", true);
    }
    else if (page_ == Page::override)
    {
        const bool active =
            snapshot_.override_type != ManualOverrideType::none;
        header("Manuale", active ? 572 : 788);
        if (active)
        {
            button(Action::cancel_override, {588, 8, 200, 48}, "Annulla attiva", false,
                   Icon::none, warning);
        }
        button(Action::force_on, {12, 72, 382, 56}, "ON",
               override_mode_ == OverrideMode::force_on);
        button(Action::force_off, {406, 72, 382, 56}, "OFF",
               override_mode_ == OverrideMode::force_off);
        card(display_, 12, 136, 776, 252, panel, outline_variant);
        button(Action::duration, {20, 144, 374, 50}, "Durata",
               override_type_ == ManualOverrideType::duration,
               Icon::none, primary, true);
        button(Action::end_time, {406, 144, 374, 50}, "Ora di fine",
               override_type_ == ManualOverrideType::end_time,
               Icon::none, primary, true);
        const bool duration = override_type_ == ManualOverrideType::duration;
        const uint16_t value = duration ? override_minutes_ : override_end_minute_;
        snprintf(line, sizeof(line), "%02u:%02u", value / 60, value % 60);
        text(display_, 325, 220, line, 5, primary);
        if (duration)
        {
            button(Action::adjust_duration, {200, 208, 72, 56}, "-", false, Icon::none, primary, false, -5);
            button(Action::adjust_duration, {528, 208, 72, 56}, "+", false, Icon::none, primary, false, 5);
        }
        const char *steps[] = {"-1 ora", "-5 min", "+5 min", "+1 ora"};
        const char *shortcuts[] = {"30 min", "1 ora", "2 ore", "4 ore"};
        for (uint8_t i = 0; i < 4; ++i)
        {
            button(duration ? Action::duration_preset : Action::adjust_end_time,
                   {20 + i * 192, 290, 184, 66},
                   duration ? shortcuts[i] : steps[i],
                   duration && override_minutes_ == duration_presets[i],
                   Icon::none, primary, false,
                   duration ? duration_presets[i] : end_time_steps[i]);
        }
        button(Action::cancel, {28, 398, 190, 56}, "Annulla", false, Icon::back);
        button(Action::confirm, {500, 398, 288, 56},
               override_mode_ == OverrideMode::force_on
                   ? "Verifica ON"
                   : "Verifica OFF",
               true, Icon::bolt);
    }
    else if (page_ == Page::confirm_override)
    {
        const bool active =
            snapshot_.override_type != ManualOverrideType::none;
        header(active ? "Manuale gia' attivo" : "conferma",
               active ? 672 : 788);
        if (active)
        {
            chip(display_, 788, "Attiva", warning_container,
                 on_warning_container);
        }
        const uint16_t current_ink =
            active ? on_warning_container : text_color;
        card(display_, 12, 72, 376, 316,
             active ? warning_container : surface_container,
             active ? warning : outline_variant);
        card(display_, 412, 72, 376, 316, panel, primary);
        text(display_, 32, 92, "Attuale sull'Opta", 2, current_ink);
        if (active)
        {
            text(display_, 32, 130,
                 snapshot_.override_mode == OverrideMode::force_on
                     ? "ON"
                     : "OFF",
                 5, current_ink);
            const CalendarClock &active_end = snapshot_.override_end;
            snprintf(line, sizeof(line), "Fino al %02u/%02u/%04u",
                     active_end.day, active_end.month, active_end.year);
            text(display_, 32, 198, line, 2, current_ink);
            snprintf(line, sizeof(line), "alle %02u:%02u",
                     active_end.minute_of_day / 60,
                     active_end.minute_of_day % 60);
            text(display_, 32, 228, line, 3, current_ink);
            button(Action::cancel_override, {32, 316, 336, 56}, "Annulla attiva", false,
                   Icon::none, warning);
        }
        else
        {
            text(display_, 32, 140, "Nessun comando manuale", 2, text_color);
            text(display_, 32, 170, "Segue programma", 2, muted);
        }
        text(display_, 432, 92, "Nuova richiesta", 2, primary);
        text(display_, 432, 130,
             override_mode_ == OverrideMode::force_on ? "ON" : "OFF",
             5, text_color);
        snprintf(line, sizeof(line), "Fino al %02u/%02u/%04u",
                 override_preview_.day, override_preview_.month,
                 override_preview_.year);
        text(display_, 432, 198, line, 2, primary);
        snprintf(line, sizeof(line), "alle %02u:%02u",
                 override_preview_.minute_of_day / 60,
                 override_preview_.minute_of_day % 60);
        text(display_, 432, 228, line, 3, primary);
        text(display_, 432, 276,
             override_type_ == ManualOverrideType::duration
                 ? "Durata trascorsa"
                 : "Ora locale",
             2, muted);
        if (active)
        {
            text(display_, 432, 320, "Sostituisce l'attuale", 2, warning);
        }
        text(display_, 432, 350, "Si azzera al riavvio", 2, warning);
        button(Action::cancel, {28, 398, 190, 56}, "Annulla");
        button(Action::confirm, {500, 398, 288, 56},
               active ? "Sostituisci" : "conferma", true,
               Icon::check, active ? error_color : primary);
    }
    else if (page_ == Page::confirm_initialize)
    {
        header("Programma", 572);
        chip(display_, 788, "Dati non validi", error_container,
             on_error_container);
        card(display_, 12, 76, 376, 306, panel, primary);
        card(display_, 412, 76, 376, 306, warning_container, warning);
        text(display_, 32, 100, "1. Rileggi da Opta", 3, primary);
        text(display_, 32, 156, "Lettura assente o", 2, text_color);
        text(display_, 32, 182, "interrotta.", 2, text_color);
        text(display_, 32, 224, "Ripristina i dati salvati.", 2, muted);
        button(Action::reload, {32, 308, 336, 58}, "Rileggi", true);
        text(display_, 432, 100, "2. Inizializza", 3, on_warning_container);
        text(display_, 432, 156, "Azzera le fasce sull'Opta.", 2,
             on_warning_container);
        text(display_, 432, 224, "Richiede conferma.", 2,
             on_warning_container);
        button(Action::initialize, {432, 308, 336, 58}, "Inizializza", true, Icon::none,
               error_color);
        text(display_, 24, 418, "Modifica bloccata", 2, muted);
        button(Action::home, {570, 398, 190, 56}, "Home");
    }
    else
    {
        const bool save = page_ == Page::confirm_save;
        header(save ? "Sostituisci la giornata?" : "Conferma orologio?", 788);
        card(display_, 12, 76, 776, 306, panel, outline_variant);
        if (save)
        {
            snprintf(line, sizeof(line), "Giornata: %s",
                     full_weekdays[weekday_ % 7]);
            text(display_, 40, 110, line, 3, text_color);
            text(display_, 40, 174,
                 "Tutte le fasce del giorno saranno sostituite.", 2, muted);
            text(display_, 40, 220,
                 "Annulla il manuale attivo.", 2,
                 warning);
        }
        else
        {
            snprintf(line, sizeof(line), "%02u/%02u/%04u  %02u:%02u",
                     clock_.day, clock_.month, clock_.year,
                     clock_.minute_of_day / 60, clock_.minute_of_day % 60);
            text(display_, 40, 110, line, 4, primary);
            text(display_, 40, 190,
                 "L'orologio Opta guida il programma.", 2, muted);
            text(display_, 40, 236,
                 "La conferma puo' cambiare subito il rele'.", 2, warning);
        }
        button(Action::cancel, {28, 398, 190, 56}, "Annulla");
        button(Action::confirm, {500, 398, 288, 56},
               save ? "Salva giornata" : "Conferma orologio", true);
    }
    if (message_[0])
    {
        const uint16_t colors[] = {warning, primary, success, error_color};
        const uint16_t fills[] = {warning_container, primary_container,
                                  success_container, error_container};
        const auto tone = static_cast<uint8_t>(tone_);
        display_.fillRect(0, 456, 800, 24, fills[tone]);
        text(display_, 12, 460, message_, 2, colors[tone]);
    }
    display_.endBuffering();
}
