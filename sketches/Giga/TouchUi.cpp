#include "TouchUi.h"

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
    const char *const weekdays[] = {
        "Lun", "Mar", "Mer", "Gio", "Ven", "Sab", "Dom"};

    bool inside(int x, int y, int left, int top, int width, int height)
    {
        return x >= left && x < left + width && y >= top && y < top + height;
    }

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

    void button(GigaDisplay_GFX &display, int x, int y, int width, int height,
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

    uint16_t messageColor(const char *value)
    {
        if (strncmp(value, "Applicazione in corso", 21) == 0)
        {
            return primary;
        }
        if (strstr(value, "applicat") != nullptr ||
            strstr(value, "Applicat") != nullptr)
        {
            return success;
        }
        if (strstr(value, "Rifiut") != nullptr ||
            strstr(value, "rifiut") != nullptr ||
            strstr(value, "non valida") != nullptr)
        {
            return error_color;
        }
        return warning;
    }

    bool validDate(const CalendarClock &clock)
    {
        if (clock.year < 2026 || clock.year > 2100 || clock.month < 1 ||
            clock.month > 12 || clock.day < 1 || clock.minute_of_day >= 1440)
        {
            return false;
        }
        const uint8_t lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        uint8_t days = lengths[clock.month - 1];
        if (clock.month == 2 &&
            (clock.year % 400 == 0 || (clock.year % 4 == 0 && clock.year % 100 != 0)))
        {
            ++days;
        }
        return clock.day <= days;
    }

    bool sameLocalMinute(const CalendarClock &left, const CalendarClock &right)
    {
        return left.year == right.year && left.month == right.month &&
               left.day == right.day &&
               left.minute_of_day == right.minute_of_day;
    }

    uint8_t weekdayOf(uint16_t year, uint8_t month, uint8_t day)
    {
        const uint8_t offsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
        if (month < 3)
        {
            --year;
        }
        return static_cast<uint8_t>(
            (year + year / 4 - year / 100 + year / 400 + offsets[month - 1] + day) % 7);
    }

    uint16_t adjustMinute(uint16_t value, int amount, uint16_t maximum)
    {
        const int adjusted = static_cast<int>(value) + amount;
        return static_cast<uint16_t>(
            adjusted < 0 ? 0 : adjusted > maximum ? maximum
                                                  : adjusted);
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
    : send_(send), page_(Page::home), pending_(Pending::none), pending_id_(0),
      late_id_(0), late_kind_(Pending::none), sent_ms_(0), now_ms_(0),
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

void TouchUi::message(const char *value)
{
    snprintf(message_, sizeof(message_), "%s", value);
    redraw_ = true;
}

void TouchUi::setStatus(const GigaStatusState &status, const StatusSnapshot &snapshot)
{
    const NextScheduleTransition &a = snapshot_.next_transition;
    const NextScheduleTransition &b = snapshot.next_transition;
    if (status_.status != status.status ||
        status_.has_acknowledged_status != status.has_acknowledged_status ||
        status_.relay_command != status.relay_command ||
        snapshot_.bypass_status != snapshot.bypass_status ||
        snapshot_.fault != snapshot.fault ||
        snapshot_.switching_fault != snapshot.switching_fault ||
        snapshot_.pump_operation != snapshot.pump_operation ||
        snapshot_.clock_status != snapshot.clock_status ||
        snapshot_.override_type != snapshot.override_type ||
        snapshot_.override_mode != snapshot.override_mode ||
        snapshot_.override_end.year != snapshot.override_end.year ||
        snapshot_.override_end.month != snapshot.override_end.month ||
        snapshot_.override_end.day != snapshot.override_end.day ||
        snapshot_.override_end.minute_of_day !=
            snapshot.override_end.minute_of_day ||
        snapshot_.has_current_clock != snapshot.has_current_clock ||
        (snapshot.has_current_clock &&
         !sameLocalMinute(snapshot_.current_clock, snapshot.current_clock)) ||
        a.has_transition != b.has_transition ||
        (b.has_transition &&
         (a.clock.year != b.clock.year || a.clock.month != b.clock.month ||
          a.clock.day != b.clock.day || a.clock.minute_of_day != b.clock.minute_of_day ||
          a.relay_command != b.relay_command)))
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
    if (pending_ == Pending::read_day)
    {
        pending_ = Pending::none;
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
    if (pending_ != Pending::none)
    {
        message("Attendi l'Opta. Nessuna richiesta inviata.");
        return false;
    }
    if (status_.status != CommunicationStatus::live)
    {
        message("Non connesso. Nessuna richiesta inviata.");
        return false;
    }
    const SendResult result = send_(payload, pending_id_);
    if (result == SendResult::not_sent)
    {
        message("Non connesso. Nessuna richiesta inviata.");
        return false;
    }
    pending_ = kind;
    sent_ms_ = now_ms_;
    if (result != SendResult::sent)
    {
        message("Invio non riuscito. Esito non confermato.");
    }
    else if (kind == Pending::save || kind == Pending::copy ||
             kind == Pending::clock || kind == Pending::override ||
             kind == Pending::cancel_override)
    {
        message("Applicazione in corso...");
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
        message("Fascia non valida. Verifica l'ora di inizio e fine.");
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
    if (!validDate(clock_))
    {
        message("Data o ora non valida.");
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

void TouchUi::sendOverridePreview()
{
    sendOverrideRequest(true);
}

void TouchUi::sendOverride()
{
    sendOverrideRequest(false);
}

void TouchUi::sendOverrideRequest(bool preview)
{
    if (snapshot_.bypass_status != MaintenanceBypassStatus::none)
    {
        message("Esclusione manutenzione: comando manuale non disponibile.");
        return;
    }
    if (status_.status != CommunicationStatus::live ||
        snapshot_.fault != RecoveryFaultStatus::none ||
        snapshot_.clock_status != ClockDisplayStatus::trusted ||
        !snapshot_.has_current_clock)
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
    const char *type =
        override_type_ == ManualOverrideType::duration
            ? "DURATION"
            : "END_TIME";
    const char *request_type = preview
                                   ? "preview_override"
                                   : "manual_override";
    int written = 0;
    if (override_type_ == ManualOverrideType::duration)
    {
        written = snprintf(
            frame, sizeof(frame),
            "{\"v\":2,\"type\":\"%s\",\"mode\":\"%s\","
            "\"kind\":\"%s\",\"minutes\":%u,"
            "\"expected_year\":%u,\"expected_month\":%u,"
            "\"expected_day\":%u,\"expected_minute\":%u%s",
            request_type, mode, type, override_minutes_, override_base_.year,
            override_base_.month, override_base_.day,
            override_base_.minute_of_day,
            preview ? "}" : "");
    }
    else
    {
        written = snprintf(
            frame, sizeof(frame),
            "{\"v\":2,\"type\":\"%s\",\"mode\":\"%s\","
            "\"kind\":\"%s\",\"end_minute\":%u,"
            "\"expected_year\":%u,\"expected_month\":%u,"
            "\"expected_day\":%u,\"expected_minute\":%u%s",
            request_type, mode, type, override_end_minute_,
            override_base_.year,
            override_base_.month, override_base_.day,
            override_base_.minute_of_day,
            preview ? "}" : "");
    }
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
        written = static_cast<int>(used) + appended;
    }
    if (written < 0 || static_cast<size_t>(written) >= sizeof(frame))
    {
        message("Richiesta manuale troppo lunga.");
        return;
    }
    send(frame, preview ? Pending::override_preview : Pending::override);
}

void TouchUi::sendCancelOverride()
{
    send("{\"v\":2,\"type\":\"cancel_override\"}",
         Pending::cancel_override);
}

void TouchUi::sendAcknowledgeBypass()
{
    send("{\"v\":2,\"type\":\"acknowledge_bypass\"}",
         Pending::acknowledge_bypass);
}

void TouchUi::response(uint32_t id, const char *frame, uint16_t length)
{
    if (id == late_id_)
    {
        ScheduleRequestResult schedule_result = ScheduleRequestResult::unconfirmed;
        ClockCorrectionStatus clock_result = ClockCorrectionStatus::unconfirmed;
        RequestRejectionReason rejection = RequestRejectionReason::unknown;
        if ((late_kind_ == Pending::save || late_kind_ == Pending::copy) &&
            parseScheduleRequestAckV2(
                frame, length, schedule_result, &rejection))
        {
            invalidateSchedule();
            message(schedule_result == ScheduleRequestResult::applied
                        ? "Richiesta precedente applicata. Rileggi la programmazione."
                        : rejectionMessage(rejection));
            late_id_ = 0;
        }
        else if (late_kind_ == Pending::clock &&
                 parseClockCorrectionResponseV2(frame, length, clock_result))
        {
            message(clock_result == ClockCorrectionStatus::applied
                        ? "Correzione orologio precedente applicata."
                        : "Correzione orologio precedente rifiutata.");
            late_id_ = 0;
        }
        else if (late_kind_ == Pending::override_preview)
        {
            message("Anteprima precedente ignorata. Verifica di nuovo.");
            late_id_ = 0;
        }
        else if ((late_kind_ == Pending::override ||
                  late_kind_ == Pending::cancel_override) &&
                 parseManualOverrideAckV2(
                     frame, length, schedule_result, &rejection))
        {
            message(schedule_result == ScheduleRequestResult::applied
                        ? "Richiesta manuale precedente applicata."
                        : rejectionMessage(rejection));
            late_id_ = 0;
        }
        else if (late_kind_ == Pending::acknowledge_bypass &&
                 strstr(frame, "\"type\":\"bypass_ack\"") != nullptr &&
                 strstr(frame, "\"result\":\"APPLIED\"") != nullptr)
        {
            message("Rimozione esclusione precedente confermata.");
            late_id_ = 0;
        }
        return;
    }
    if (pending_ == Pending::none || id != pending_id_)
    {
        return;
    }
    const Pending completed = pending_;
    pending_ = Pending::none;
    if (completed == Pending::read_day)
    {
        ScheduleRequest parsed = {};
        bool configured = false;
        if (!parseScheduleDayResponseV2(frame, length, parsed, configured) ||
            parsed.weekday != weekday_)
        {
            message("Risposta programmazione non valida. Rileggi.");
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
        openDay(weekday_);
        message(schedule_result == ScheduleRequestResult::applied
                    ? "Applicato. Rilettura programmazione."
                    : rejectionMessage(rejection));
    }
    else if (completed == Pending::clock &&
             parseClockCorrectionResponseV2(frame, length, clock_result))
    {
        message(clock_result == ClockCorrectionStatus::applied
                    ? "Correzione orologio applicata."
                    : "Correzione orologio rifiutata.");
    }
    else if (completed == Pending::override_preview)
    {
        OverridePreviewResult preview_result =
            OverridePreviewResult::unconfirmed;
        CalendarClock end = {};
        if (parseManualOverridePreviewV2(
                frame, length, preview_result, end))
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
                message("Anteprima rifiutata. Verifica l'orologio e riprova.");
            }
        }
        else
        {
            page_ = Page::override;
            message("Risposta anteprima non valida. Richiesta manuale invariata.");
        }
    }
    else if ((completed == Pending::override ||
              completed == Pending::cancel_override) &&
             parseManualOverrideAckV2(
                 frame, length, schedule_result, &rejection))
    {
        page_ = Page::home;
        message(schedule_result == ScheduleRequestResult::applied
                    ? completed == Pending::override
                          ? "Comando manuale applicato."
                          : "Comando manuale annullato."
                    : rejectionMessage(rejection));
    }
    else if (completed == Pending::acknowledge_bypass &&
             strstr(frame, "\"type\":\"bypass_ack\"") != nullptr &&
             strstr(frame, "\"result\":\"APPLIED\"") != nullptr)
    {
        message("Rimozione esclusione manutenzione confermata.");
    }
    else
    {
        message("Risposta non valida. Esito non confermato.");
    }
}

void TouchUi::tick(uint32_t now)
{
    now_ms_ = now;
    if (pending_ != Pending::none && now - sent_ms_ >= 5000)
    {
        late_id_ = pending_id_;
        late_kind_ = pending_;
        pending_ = Pending::none;
        if (late_kind_ != Pending::clock)
        {
            invalidateSchedule();
        }
        message("Nessuna conferma. Esito non confermato.");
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
        button(display_, 12, 8, 64, 48, "", false, Icon::back);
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
        card(display_, 528, 6, 260, 52,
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
                button(display_, 250, 300, 300, 60, "Conferma rimozione", true,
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
            text(display_, 320, top + 20,
                 !status_.has_acknowledged_status ? "Nessun dato Opta" : stale_status                                      ? "Stato attuale ignoto"
                                                                     : fault                                               ? "Guasto: ultimo comando"
                                                                     : snapshot_.override_type != ManualOverrideType::none ? "Manuale attivo"
                                                                                                                           : "Da programma",
                 2, ink);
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
        button(display_, 12, 398, 380, 56, "Programma",
               !fault && !bypass, Icon::calendar);
        button(display_, 408, 398, 380, 56, "Manuale", false, Icon::bolt);
    }
    else if (page_ == Page::schedule)
    {
        header("Programma", dirty_schedule_ ? 480 : 640);
        if (dirty_schedule_)
        {
            chip(display_, 640, "Non salvato", warning_container,
                 on_warning_container);
        }
        button(display_, 652, 8, 136, 48, "Rileggi");
        for (uint8_t i = 0; i < 7; ++i)
        {
            button(display_, 12 + i * 112, 72, 104, 52,
                   weekdays[i], weekdayForSlot(i) == weekday_);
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
                card(display_, 12, y, 540, 54,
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
            button(display_, 568, 132, 220, 60, "Aggiungi", false, Icon::add);
            button(display_, 568, 204, 220, 60, "Rimuovi", false, Icon::remove,
                   error_color);
        }
        button(display_, 12, 398, 220, 56, "Copia...", false, Icon::copy);
        snprintf(line, sizeof(line), "Salva %s", weekdayName(weekday_));
        button(display_, 568, 398, 220, 56, line, dirty_schedule_, Icon::save);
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
        button(display_, 20, 76, 370, 56, line, !second_step_,
               Icon::none, primary, true);
        snprintf(line, sizeof(line), "2. Fine (%s)   %02u:%02u",
                 weekdayName(static_cast<uint8_t>(
                     (weekday_ + (overnight ? 1 : 0)) % 7)),
                 period_.end_minute / 60, period_.end_minute % 60);
        button(display_, 410, 76, 370, 56, line, second_step_,
               Icon::none, primary, true);
        card(display_, 20, 144, 760, 196, panel, primary);
        const uint16_t value = second_step_ ? period_.end_minute
                                            : period_.start_minute;
        text(display_, 160, 170, "Ore", 2, muted);
        text(display_, 535, 170, "Minuti", 2, muted);
        button(display_, 56, 220, 72, 60, "-");
        snprintf(line, sizeof(line), "%02u", value / 60);
        text(display_, 156, 234, line, 4, primary);
        button(display_, 240, 220, 72, 60, "+");
        text(display_, 385, 234, ":", 4, muted);
        button(display_, 460, 220, 72, 60, "-");
        snprintf(line, sizeof(line), "%02u", value % 60);
        text(display_, 556, 234, line, 4, primary);
        button(display_, 660, 220, 72, 60, "+");
        text(display_, 24, 362,
             "24:00 valido come fine. Orari uguali o 24 ore: non validi.",
             2, muted);
        button(display_, 28, 398, 190, 56,
               second_step_ ? "Inizio" : "Annulla", false, Icon::back);
        button(display_, 570, 398, 190, 56,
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
            card(display_, x, 140, 100, 112,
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
        button(display_, 28, 398, 190, 56, "Annulla");
        snprintf(line, sizeof(line), "Sostituisci %u giorni", selected_days);
        button(display_, 500, 398, 260, 56, line, true, Icon::none,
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
        button(display_, 20, 76, 370, 56, line, !second_step_,
               Icon::none, primary, true);
        snprintf(line, sizeof(line), "2. Ora   %02u:%02u",
                 clock_.minute_of_day / 60, clock_.minute_of_day % 60);
        button(display_, 410, 76, 370, 56, line, second_step_,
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
            button(display_, x + 42, 284, 64, 60, "-");
            button(display_, x + 140, 284, 64, 60, "+");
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
            button(display_, x + 80, 284, 64, 60, "-");
            button(display_, x + 226, 284, 64, 60, "+");
        }
        // text(display_, 290, 420, "Ora legale manuale", 2, muted);
        button(display_, 28, 398, 190, 56,
               second_step_ ? "Data" : "Annulla", false, Icon::back);
        button(display_, 500, 398, 260, 56,
               second_step_ ? "Conferma orologio" : "Avanti - Ora", true);
    }
    else if (page_ == Page::override)
    {
        const bool active =
            snapshot_.override_type != ManualOverrideType::none;
        header("Manuale", active ? 572 : 788);
        if (active)
        {
            button(display_, 588, 8, 200, 48, "Annulla attiva", false,
                   Icon::none, warning);
        }
        button(display_, 12, 72, 382, 56, "ON",
               override_mode_ == OverrideMode::force_on);
        button(display_, 406, 72, 382, 56, "OFF",
               override_mode_ == OverrideMode::force_off);
        card(display_, 12, 136, 776, 252, panel, outline_variant);
        button(display_, 20, 144, 374, 50, "Durata",
               override_type_ == ManualOverrideType::duration,
               Icon::none, primary, true);
        button(display_, 406, 144, 374, 50, "Ora di fine",
               override_type_ == ManualOverrideType::end_time,
               Icon::none, primary, true);
        const bool duration = override_type_ == ManualOverrideType::duration;
        const uint16_t value = duration ? override_minutes_ : override_end_minute_;
        snprintf(line, sizeof(line), "%02u:%02u", value / 60, value % 60);
        text(display_, 325, 220, line, 5, primary);
        if (duration)
        {
            button(display_, 200, 208, 72, 56, "-");
            button(display_, 528, 208, 72, 56, "+");
        }
        const char *steps[] = {"-1 ora", "-5 min", "+5 min", "+1 ora"};
        const char *shortcuts[] = {"30 min", "1 ora", "2 ore", "4 ore"};
        for (uint8_t i = 0; i < 4; ++i)
        {
            button(display_, 20 + i * 192, 290, 184, 66,
                   duration ? shortcuts[i] : steps[i],
                   duration && override_minutes_ == (i == 0 ? 30 : 60 << (i - 1)));
        }
        button(display_, 28, 398, 190, 56, "Annulla", false, Icon::back);
        button(display_, 500, 398, 288, 56,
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
            button(display_, 32, 316, 336, 56, "Annulla attiva", false,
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
        button(display_, 28, 398, 190, 56, "Annulla");
        button(display_, 500, 398, 288, 56,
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
        button(display_, 32, 308, 336, 58, "Rileggi", true);
        text(display_, 432, 100, "2. Inizializza", 3, on_warning_container);
        text(display_, 432, 156, "Azzera le fasce sull'Opta.", 2,
             on_warning_container);
        text(display_, 432, 224, "Richiede conferma.", 2,
             on_warning_container);
        button(display_, 432, 308, 336, 58, "Inizializza", true, Icon::none,
               error_color);
        text(display_, 24, 418, "Modifica bloccata", 2, muted);
        button(display_, 570, 398, 190, 56, "Home");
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
        button(display_, 28, 398, 190, 56, "Annulla");
        button(display_, 500, 398, 288, 56,
               save ? "Salva giornata" : "Conferma orologio", true);
    }
    if (message_[0])
    {
        const uint16_t color = messageColor(message_);
        display_.fillRect(0, 456, 800, 24,
                          color == primary ? primary_container : color == success   ? success_container
                                                             : color == error_color ? error_container
                                                                                    : warning_container);
        text(display_, 12, 460, message_, 2, color);
    }
    display_.endBuffering();
}

void TouchUi::press(int x, int y)
{
    message_[0] = '\0';
    redraw_ = true;
    const bool back = page_ != Page::home && inside(x, y, 12, 8, 64, 48);
    if (page_ == Page::home)
    {
        if (snapshot_.bypass_status ==
                MaintenanceBypassStatus::removal_pending_ack &&
            inside(x, y, 250, 300, 300, 60))
        {
            sendAcknowledgeBypass();
        }
        else if (inside(x, y, 12, 398, 380, 56))
        {
            if (snapshot_.bypass_status != MaintenanceBypassStatus::none)
            {
                message("Esclusione manutenzione: programmazione non disponibile.");
                return;
            }
            page_ = Page::schedule;
            openDay(weekday_);
        }
        else if (inside(x, y, 408, 398, 380, 56))
        {
            if (snapshot_.bypass_status == MaintenanceBypassStatus::active)
            {
                message("Esclusione manutenzione: comando manuale non disponibile.");
                return;
            }
            if (status_.status != CommunicationStatus::live ||
                snapshot_.fault != RecoveryFaultStatus::none ||
                snapshot_.clock_status != ClockDisplayStatus::trusted ||
                !snapshot_.has_current_clock)
            {
                message("Servono stato Opta aggiornato, orologio e programmazione validi.");
                return;
            }
            override_mode_ =
                snapshot_.override_type != ManualOverrideType::none
                    ? snapshot_.override_mode
                    : OverrideMode::force_on;
            override_type_ =
                snapshot_.override_type != ManualOverrideType::none
                    ? snapshot_.override_type
                    : ManualOverrideType::duration;
            override_minutes_ = 60;
            override_end_minute_ = static_cast<uint16_t>(
                (snapshot_.current_clock.minute_of_day + 60) % 1440);
            page_ = Page::override;
        }
        else if (inside(x, y, 528, 6, 260, 52))
        {
            second_step_ = false;
            page_ = Page::clock;
        }
        return;
    }
    if (page_ == Page::schedule)
    {
        for (uint8_t i = 0; i < 7; ++i)
        {
            if (inside(x, y, 12 + i * 112, 72, 104, 52))
            {
                if (dirty_schedule_)
                {
                    message("Salva o rileggi per annullare le modifiche.");
                }
                else
                {
                    openDay(weekdayForSlot(i));
                }
                return;
            }
        }
        if (schedule_loaded_)
        {
            for (uint8_t i = 0; i < day_.period_count; ++i)
            {
                if (inside(x, y, 12, 132 + i * 60, 540, 54))
                {
                    // First tap selects, a tap on the selected row edits it.
                    if (i == period_index_)
                    {
                        period_ = day_.periods[i];
                        second_step_ = false;
                        page_ = Page::period;
                    }
                    else
                    {
                        period_index_ = i;
                    }
                    return;
                }
            }
        }
        if (back)
        {
            if (dirty_schedule_)
            {
                message("Salva o rileggi per annullare le modifiche.");
            }
            else
            {
                page_ = Page::home;
            }
        }
        else if (inside(x, y, 652, 8, 136, 48))
        {
            openDay(weekday_);
        }
        else if (inside(x, y, 568, 132, 220, 60) && schedule_loaded_)
        {
            if (day_.period_count == max_periods_per_weekday)
            {
                message("Sono consentite al massimo quattro fasce al giorno.");
            }
            else
            {
                period_index_ = day_.period_count;
                period_ = {480, 540};
                second_step_ = false;
                page_ = Page::period;
            }
        }
        else if (inside(x, y, 568, 204, 220, 60) && schedule_loaded_ &&
                 period_index_ < day_.period_count)
        {
            for (uint8_t j = period_index_ + 1; j < day_.period_count; ++j)
            {
                day_.periods[j - 1] = day_.periods[j];
            }
            --day_.period_count;
            if (period_index_ >= day_.period_count)
                period_index_ = 0;
            dirty_schedule_ = true;
        }
        else if (inside(x, y, 12, 398, 220, 56) && schedule_loaded_)
        {
            if (dirty_schedule_ || !schedule_configured_)
            {
                message("Salva la giornata prima di copiarla.");
            }
            else
            {
                copy_targets_ = 0;
                page_ = Page::copy;
            }
        }
        else if (inside(x, y, 568, 398, 220, 56) && schedule_loaded_)
        {
            if (!dirty_schedule_)
            {
                message("Nessuna modifica da salvare.");
            }
            else
            {
                page_ = Page::confirm_save;
            }
        }
        return;
    }
    if (page_ == Page::period)
    {
        uint16_t &value = second_step_ ? period_.end_minute : period_.start_minute;
        const uint16_t limit = second_step_ ? 1440 : 1439;
        if (inside(x, y, 20, 76, 370, 56))
            second_step_ = false;
        else if (inside(x, y, 410, 76, 370, 56))
            second_step_ = true;
        else if (inside(x, y, 56, 220, 72, 60))
            value = adjustMinute(value, -60, limit);
        else if (inside(x, y, 240, 220, 72, 60))
            value = adjustMinute(value, 60, limit);
        else if (inside(x, y, 460, 220, 72, 60))
            value = adjustMinute(value, -5, limit);
        else if (inside(x, y, 660, 220, 72, 60))
            value = adjustMinute(value, 5, limit);
        else if (back)
        {
            if (period_index_ >= day_.period_count)
                period_index_ = 0;
            page_ = Page::schedule;
        }
        else if (inside(x, y, 28, 398, 190, 56))
        {
            if (second_step_)
            {
                second_step_ = false;
            }
            else
            {
                if (period_index_ >= day_.period_count)
                    period_index_ = 0;
                page_ = Page::schedule;
            }
        }
        else if (inside(x, y, 570, 398, 190, 56))
        {
            if (!second_step_)
            {
                second_step_ = true;
                return;
            }
            ScheduleRequest candidate = day_;
            candidate.periods[period_index_] = period_;
            if (period_index_ == candidate.period_count)
                ++candidate.period_count;
            ScheduleState validation;
            if (submitScheduleRequest(validation, candidate) != ScheduleRequestStatus::accepted)
            {
                message("Inizio e fine devono differire; fascia di 24 ore non valida.");
            }
            else
            {
                day_ = candidate;
                dirty_schedule_ = true;
                page_ = Page::schedule;
            }
        }
        return;
    }
    if (page_ == Page::copy)
    {
        for (uint8_t i = 0; i < 7; ++i)
        {
            const uint8_t weekday = weekdayForSlot(i);
            if (inside(x, y, 30 + i * 106, 140, 100, 112) &&
                weekday != weekday_)
            {
                copy_targets_ ^= static_cast<uint8_t>(1u << weekday);
                return;
            }
        }
        if (back || inside(x, y, 28, 398, 190, 56))
        {
            page_ = Page::schedule;
        }
        else if (inside(x, y, 500, 398, 260, 56))
        {
            sendCopy();
        }
        return;
    }
    if (page_ == Page::clock)
    {
        const auto wrap = [](int value, int change, int count)
        {
            return (value + change + count) % count;
        };
        if (inside(x, y, 20, 76, 370, 56))
            second_step_ = false;
        else if (inside(x, y, 410, 76, 370, 56))
            second_step_ = true;
        for (uint8_t i = 0; !second_step_ && i < 3; ++i)
        {
            const int left = 20 + i * 257;
            const int change = inside(x, y, left + 42, 284, 64, 60) ? -1 : inside(x, y, left + 140, 284, 64, 60) ? 1
                                                                                                                 : 0;
            if (!change)
                continue;
            if (i == 0)
            {
                clock_.day = 1 + wrap(clock_.day - 1, change, 31);
            }
            else if (i == 1)
            {
                clock_.month = 1 + wrap(clock_.month - 1, change, 12);
            }
            else
            {
                clock_.year = 2026 + adjustMinute(clock_.year - 2026, change, 74);
            }
        }
        for (uint8_t i = 0; second_step_ && i < 2; ++i)
        {
            const int left = 20 + i * 390;
            const int change = inside(x, y, left + 80, 284, 64, 60) ? -1 : inside(x, y, left + 226, 284, 64, 60) ? 1
                                                                                                                 : 0;
            if (!change)
                continue;
            int hour = clock_.minute_of_day / 60;
            int minute = clock_.minute_of_day % 60;
            if (i == 0)
                hour = wrap(hour, change, 24);
            else
                minute = wrap(minute, change, 60);
            clock_.minute_of_day = static_cast<uint16_t>(hour * 60 + minute);
        }
        if (back)
        {
            page_ = Page::home;
        }
        else if (inside(x, y, 28, 398, 190, 56))
        {
            if (second_step_)
                second_step_ = false;
            else
                page_ = Page::home;
        }
        else if (inside(x, y, 500, 398, 260, 56))
        {
            if (!validDate(clock_))
            {
                message("Inserisci una data valida tra il 2026 e il 2100.");
            }
            else if (!second_step_)
                second_step_ = true;
            else
                page_ = Page::confirm_clock;
        }
        return;
    }
    if (page_ == Page::override)
    {
        const bool duration = override_type_ == ManualOverrideType::duration;
        if (inside(x, y, 12, 72, 382, 56))
        {
            override_mode_ = OverrideMode::force_on;
        }
        else if (inside(x, y, 406, 72, 382, 56))
        {
            override_mode_ = OverrideMode::force_off;
        }
        else if (inside(x, y, 20, 144, 374, 50))
        {
            override_type_ = ManualOverrideType::duration;
        }
        else if (inside(x, y, 406, 144, 374, 50))
        {
            override_type_ = ManualOverrideType::end_time;
        }
        else if (duration && inside(x, y, 200, 208, 72, 56))
        {
            if (override_minutes_ > 5)
                override_minutes_ -= 5;
        }
        else if (duration && inside(x, y, 528, 208, 72, 56))
        {
            if (override_minutes_ < 1440)
                override_minutes_ += 5;
        }
        else if (back || inside(x, y, 28, 398, 190, 56))
        {
            page_ = Page::home;
        }
        else if (snapshot_.override_type != ManualOverrideType::none &&
                 inside(x, y, 588, 8, 200, 48))
        {
            sendCancelOverride();
        }
        else if (inside(x, y, 500, 398, 288, 56))
        {
            if (status_.status != CommunicationStatus::live ||
                snapshot_.fault != RecoveryFaultStatus::none ||
                snapshot_.clock_status != ClockDisplayStatus::trusted ||
                !snapshot_.has_current_clock)
            {
                message("Servono stato Opta aggiornato, orologio e programmazione validi.");
                return;
            }
            sendOverridePreview();
        }
        else
        {
            for (uint8_t i = 0; i < 4; ++i)
            {
                if (inside(x, y, 20 + i * 192, 290, 184, 66))
                {
                    const int steps[] = {-60, -5, 5, 60};
                    if (duration)
                        override_minutes_ = i == 0 ? 30 : 60 << (i - 1);
                    else
                        override_end_minute_ = static_cast<uint16_t>(
                            (override_end_minute_ + 1440 + steps[i]) % 1440);
                }
            }
        }
        return;
    }
    if (page_ == Page::confirm_initialize)
    {
        if (back || inside(x, y, 570, 398, 190, 56))
        {
            schedule_loaded_ = false;
            page_ = Page::home;
        }
        else if (inside(x, y, 32, 308, 336, 58))
        {
            openDay(weekday_);
        }
        else if (inside(x, y, 432, 308, 336, 58))
        {
            page_ = Page::schedule;
            dirty_schedule_ = true;
            period_index_ = 0;
            message("Nuova programmazione: aggiungi una fascia o salva vuoto.");
        }
        return;
    }
    if (back || inside(x, y, 28, 398, 190, 56))
    {
        page_ = page_ == Page::confirm_clock      ? Page::clock
                : page_ == Page::confirm_override ? Page::override
                                                  : Page::schedule;
    }
    else if (page_ == Page::confirm_override &&
             snapshot_.override_type != ManualOverrideType::none &&
             inside(x, y, 32, 316, 336, 56))
    {
        sendCancelOverride();
    }
    else if (inside(x, y, 500, 398, 288, 56))
    {
        if (page_ == Page::confirm_save)
            sendSave();
        else if (page_ == Page::confirm_clock)
            sendClock();
        else
            sendOverride();
    }
}
