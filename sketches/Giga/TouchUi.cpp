#include "TouchUi.h"

#include <cstdio>
#include <cstring>

using namespace water_pump;

namespace {

uint16_t rgb565(uint8_t red, uint8_t green, uint8_t blue) {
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
const char* const weekdays[] = {
    "Lun", "Mar", "Mer", "Gio", "Ven", "Sab", "Dom"
};

bool inside(int x, int y, int left, int top, int width, int height) {
    return x >= left && x < left + width && y >= top && y < top + height;
}

uint8_t weekdayForSlot(uint8_t slot) {
    return static_cast<uint8_t>((slot + 1) % 7);
}

const char* weekdayName(uint8_t weekday) {
    return weekdays[(weekday + 6) % 7];
}

void text(GigaDisplay_GFX& display, int x, int y, const char* value,
          uint8_t size = 2, uint16_t color = white) {
    display.setTextColor(color);
    display.setTextSize(size);
    display.setCursor(x, y);
    display.print(value);
}

enum class Icon { none, calendar, clock, adjust, warning };

void icon(GigaDisplay_GFX& display, int x, int y, Icon symbol, uint16_t color) {
    switch (symbol) {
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
        case Icon::none:
            break;
    }
}

void button(GigaDisplay_GFX& display, int x, int y, int width, int height,
            const char* label, bool selected = false,
            Icon symbol = Icon::none) {
    const int label_offset = symbol == Icon::none ? 12 : 40;
    const int right_padding = symbol == Icon::none ? 12 : 8;
    const uint8_t size =
        strlen(label) * 12 > static_cast<size_t>(width - label_offset - right_padding)
            ? 1 : 2;
    display.fillRoundRect(
        x, y, width, height, 7, selected ? primary : panel);
    display.drawRoundRect(
        x, y, width, height, 7, selected ? primary : outline);
    icon(display, x + 12, y + (height - 24) / 2, symbol,
         selected ? white : primary);
    text(display, x + label_offset, y + (height - 8 * size) / 2, label, size,
         selected ? white : text_color);
}

void card(GigaDisplay_GFX& display, int x, int y, int width, int height,
          uint16_t fill, uint16_t border) {
    display.fillRoundRect(x, y, width, height, 10, fill);
    display.drawRoundRect(x, y, width, height, 10, border);
}

uint16_t messageColor(const char* value) {
    if (strncmp(value, "Applicazione in corso", 21) == 0) {
        return primary;
    }
    if (strstr(value, "applicat") != nullptr ||
        strstr(value, "Applicat") != nullptr) {
        return success;
    }
    if (strstr(value, "Rifiut") != nullptr ||
        strstr(value, "rifiut") != nullptr ||
        strstr(value, "non valida") != nullptr) {
        return error_color;
    }
    return warning;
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

bool sameLocalMinute(const CalendarClock& left, const CalendarClock& right) {
    return left.year == right.year && left.month == right.month &&
        left.day == right.day &&
        left.minute_of_day == right.minute_of_day;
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

const char* rejectionMessage(RequestRejectionReason reason) {
    switch (reason) {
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
            return "Rifiutato: forzatura non valida.";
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
      dirty_schedule_(false), weekday_(1), period_index_(0), copy_targets_(0),
      clock_field_(0), override_mode_(OverrideMode::force_on),
      override_type_(ManualOverrideType::duration), override_minutes_(60),
      override_end_minute_(780), override_base_{},
      override_preview_{}, day_{}, period_{}, clock_{2026, 1, 1, 4, 720},
      status_(), snapshot_{RelayCommand::off, RecoveryFaultStatus::none,
          PumpOperationConfirmation::unconfirmed, ClockDisplayStatus::untrusted,
          MaintenanceBypassStatus::none,
          {false, {0, 0, 0, 0, 0}, RelayCommand::off}}, message_{} {}

void TouchUi::begin() {
    display_.begin();
    display_.setRotation(1);
    touch_ready_ = touch_.begin();
    if (!touch_ready_) {
        Serial.println("Touch controller initialization failed");
        message("Touch non disponibile. Verifica il Display Shield.");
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
        snapshot_.bypass_status != snapshot.bypass_status ||
        snapshot_.fault != snapshot.fault ||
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
    message("Rileggi la programmazione dall'Opta.");
}

bool TouchUi::send(const char* payload, Pending kind) {
    if (pending_ != Pending::none) {
        message("Attendi l'Opta. Nessuna richiesta inviata.");
        return false;
    }
    if (status_.status != CommunicationStatus::live) {
        message("Non connesso. Nessuna richiesta inviata.");
        return false;
    }
    const SendResult result = send_(payload, pending_id_);
    if (result == SendResult::not_sent) {
        message("Non connesso. Nessuna richiesta inviata.");
        return false;
    }
    pending_ = kind;
    sent_ms_ = now_ms_;
    if (result != SendResult::sent) {
        message("Invio non riuscito. Esito non confermato.");
    } else if (kind == Pending::save || kind == Pending::copy ||
               kind == Pending::clock || kind == Pending::override ||
               kind == Pending::cancel_override) {
        message("Applicazione in corso...");
    } else {
        message("In attesa di risposta dall'Opta...");
    }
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
        message("Fascia non valida. Verifica l'ora di inizio e fine.");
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
        message("Seleziona almeno un giorno di destinazione.");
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
        message("Data o ora non valida.");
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

void TouchUi::sendOverridePreview() {
    sendOverrideRequest(true);
}

void TouchUi::sendOverride() {
    sendOverrideRequest(false);
}

void TouchUi::sendOverrideRequest(bool preview) {
    if (snapshot_.bypass_status != MaintenanceBypassStatus::none) {
        message("Esclusione manutenzione: forzatura non disponibile.");
        return;
    }
    if (status_.status != CommunicationStatus::live ||
        snapshot_.fault != RecoveryFaultStatus::none ||
        snapshot_.clock_status != ClockDisplayStatus::trusted ||
        !snapshot_.has_current_clock) {
        message("Servono stato Opta aggiornato, orologio e programmazione validi.");
        return;
    }
    if (preview) {
        override_base_ = snapshot_.current_clock;
    } else if (!sameLocalMinute(snapshot_.current_clock, override_base_)) {
        page_ = Page::override;
        message("Orologio cambiato. Verifica di nuovo l'anteprima di fine.");
        return;
    }

    char frame[300];
    const char* mode =
        override_mode_ == OverrideMode::force_on ? "ON" : "OFF";
    const char* type =
        override_type_ == ManualOverrideType::duration
            ? "DURATION" : "END_TIME";
    const char* request_type = preview
        ? "preview_override" : "manual_override";
    int written = 0;
    if (override_type_ == ManualOverrideType::duration) {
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
    } else {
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
    if (written < 0 || static_cast<size_t>(written) >= sizeof(frame)) {
        message("Richiesta di forzatura troppo lunga.");
        return;
    }
    if (!preview) {
        const size_t used = static_cast<size_t>(written);
        const int appended = snprintf(
            frame + used, sizeof(frame) - used,
            ",\"expected_end_year\":%u,\"expected_end_month\":%u,"
            "\"expected_end_day\":%u,\"expected_end_minute\":%u}",
            override_preview_.year, override_preview_.month,
            override_preview_.day, override_preview_.minute_of_day);
        if (appended < 0 ||
            static_cast<size_t>(appended) >= sizeof(frame) - used) {
            message("Richiesta di forzatura troppo lunga.");
            return;
        }
        written = static_cast<int>(used) + appended;
    }
    if (written < 0 || static_cast<size_t>(written) >= sizeof(frame)) {
        message("Richiesta di forzatura troppo lunga.");
        return;
    }
    send(frame, preview ? Pending::override_preview : Pending::override);
}

void TouchUi::sendCancelOverride() {
    send("{\"v\":2,\"type\":\"cancel_override\"}",
         Pending::cancel_override);
}

void TouchUi::sendAcknowledgeBypass() {
    send("{\"v\":2,\"type\":\"acknowledge_bypass\"}",
         Pending::acknowledge_bypass);
}

void TouchUi::response(uint32_t id, const char* frame, uint16_t length) {
    if (id == late_id_) {
        ScheduleRequestResult schedule_result = ScheduleRequestResult::unconfirmed;
        ClockCorrectionStatus clock_result = ClockCorrectionStatus::unconfirmed;
        RequestRejectionReason rejection = RequestRejectionReason::unknown;
        if ((late_kind_ == Pending::save || late_kind_ == Pending::copy) &&
            parseScheduleRequestAckV2(
                frame, length, schedule_result, &rejection)) {
            invalidateSchedule();
            message(schedule_result == ScheduleRequestResult::applied
                ? "Richiesta precedente applicata. Rileggi la programmazione."
                : rejectionMessage(rejection));
            late_id_ = 0;
        } else if (late_kind_ == Pending::clock &&
                   parseClockCorrectionResponseV2(frame, length, clock_result)) {
            message(clock_result == ClockCorrectionStatus::applied
                ? "Correzione orologio precedente applicata."
                : "Correzione orologio precedente rifiutata.");
            late_id_ = 0;
        } else if (late_kind_ == Pending::override_preview) {
            message("Anteprima precedente ignorata. Verifica di nuovo.");
            late_id_ = 0;
        } else if ((late_kind_ == Pending::override ||
                    late_kind_ == Pending::cancel_override) &&
                   parseManualOverrideAckV2(
                       frame, length, schedule_result, &rejection)) {
            message(schedule_result == ScheduleRequestResult::applied
                ? "Richiesta di forzatura precedente applicata."
                : rejectionMessage(rejection));
            late_id_ = 0;
        } else if (late_kind_ == Pending::acknowledge_bypass &&
                   strstr(frame, "\"type\":\"bypass_ack\"") != nullptr &&
                   strstr(frame, "\"result\":\"APPLIED\"") != nullptr) {
            message("Rimozione esclusione precedente confermata.");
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
            message("Risposta programmazione non valida. Rileggi.");
            return;
        }
        day_ = parsed;
        schedule_loaded_ = true;
        schedule_configured_ = configured;
        dirty_schedule_ = false;
        if (!configured) {
            page_ = Page::confirm_initialize;
            message("Nessuna programmazione conservata valida.");
        } else {
            message("Programmazione letta dall'Opta.");
        }
        return;
    }
    ScheduleRequestResult schedule_result = ScheduleRequestResult::unconfirmed;
    ClockCorrectionStatus clock_result = ClockCorrectionStatus::unconfirmed;
    RequestRejectionReason rejection = RequestRejectionReason::unknown;
    if ((completed == Pending::save || completed == Pending::copy) &&
        parseScheduleRequestAckV2(
            frame, length, schedule_result, &rejection)) {
        openDay(weekday_);
        message(schedule_result == ScheduleRequestResult::applied
            ? "Applicato. Rilettura programmazione."
            : rejectionMessage(rejection));
    } else if (completed == Pending::clock &&
               parseClockCorrectionResponseV2(frame, length, clock_result)) {
        message(clock_result == ClockCorrectionStatus::applied
            ? "Correzione orologio applicata." : "Correzione orologio rifiutata.");
    } else if (completed == Pending::override_preview) {
        OverridePreviewResult preview_result =
            OverridePreviewResult::unconfirmed;
        CalendarClock end = {};
        if (parseManualOverridePreviewV2(
                frame, length, preview_result, end)) {
            if (preview_result == OverridePreviewResult::ready) {
                override_preview_ = end;
                page_ = Page::confirm_override;
                message("Verifica l'ora di fine prima di confermare.");
            } else {
                page_ = Page::override;
                message("Anteprima rifiutata. Verifica l'orologio e riprova.");
            }
        } else {
            page_ = Page::override;
            message("Risposta anteprima non valida. Forzatura invariata.");
        }
    } else if ((completed == Pending::override ||
                completed == Pending::cancel_override) &&
               parseManualOverrideAckV2(
                   frame, length, schedule_result, &rejection)) {
        page_ = Page::home;
        message(schedule_result == ScheduleRequestResult::applied
            ? completed == Pending::override
                  ? "Forzatura applicata."
                  : "Forzatura annullata."
            : rejectionMessage(rejection));
    } else if (completed == Pending::acknowledge_bypass &&
               strstr(frame, "\"type\":\"bypass_ack\"") != nullptr &&
               strstr(frame, "\"result\":\"APPLIED\"") != nullptr) {
        message("Rimozione esclusione manutenzione confermata.");
    } else {
        message("Risposta non valida. Esito non confermato.");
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
        message("Nessuna conferma. Esito non confermato.");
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
    char line[128];
    display_.startBuffering();
    display_.fillScreen(background);
    display_.fillRect(0, 0, 800, 58, panel);
    display_.fillRect(0, 56, 800, 2, outline_variant);
    text(display_, 20, 10, "Ricircolo Acqua Calda", 3, text_color);
    const char* link = status_.status == CommunicationStatus::live
        ? "IN TEMPO REALE"
        : status_.status == CommunicationStatus::stale
            ? "NON AGGIORNATO (>5 S)"
            : "SCONOSCIUTO";
    const uint16_t link_fill = status_.status == CommunicationStatus::live
        ? success_container : status_.status == CommunicationStatus::stale
            ? stale_container : warning_container;
    const uint16_t link_text = status_.status == CommunicationStatus::live
        ? on_success_container : status_.status == CommunicationStatus::stale
            ? on_stale_container : on_warning_container;
    display_.fillRoundRect(568, 10, 214, 38, 5, link_fill);
    display_.drawRoundRect(568, 10, 214, 38, 5,
        status_.status == CommunicationStatus::live ? success :
        status_.status == CommunicationStatus::stale ? stale : warning);
    text(display_, 580, 21, link, status_.status == CommunicationStatus::stale
        ? 1 : 2, link_text);
    if (snapshot_.has_current_clock) {
        snprintf(line, sizeof(line),
            status_.status == CommunicationStatus::stale
                ? "%02u:%02u?  %02u/%02u/%04u"
                : "%02u:%02u  %02u/%02u/%04u",
            snapshot_.current_clock.minute_of_day / 60,
            snapshot_.current_clock.minute_of_day % 60,
            snapshot_.current_clock.day, snapshot_.current_clock.month,
            snapshot_.current_clock.year);
        text(display_, 20, 38, line, 1, muted);
    }
    if (page_ == Page::home) {
        const bool stale_status =
            status_.status == CommunicationStatus::stale;
        const bool clock_untrusted =
            snapshot_.clock_status != ClockDisplayStatus::trusted ||
            snapshot_.fault == RecoveryFaultStatus::invalid_clock ||
            snapshot_.fault == RecoveryFaultStatus::clock_unavailable;
        const bool bypass =
            snapshot_.bypass_status != MaintenanceBypassStatus::none;
        const uint16_t state_fill = stale_status
            ? stale_container : error_container;
        const uint16_t state_border = stale_status ? stale : error_color;
        const uint16_t state_text = stale_status
            ? on_stale_container : on_error_container;

        if (stale_status) {
            card(display_, 20, 66, 760, 40, warning_container, warning);
            icon(display_, 32, 74, Icon::warning, on_warning_container);
            text(display_, 64, 77,
                 "Collegamento assente: l'Opta continua il controllo locale.",
                 1, on_warning_container);
        } else if (snapshot_.fault != RecoveryFaultStatus::none) {
            card(display_, 20, 66, 760, 40, error_container, error_color);
            icon(display_, 32, 74, Icon::warning, on_error_container);
            text(display_, 64, 77,
                 snapshot_.bypass_status == MaintenanceBypassStatus::active
                    ? "Esclusione manutenzione attiva: nessun comando da touchscreen."
                    :                     clock_untrusted
                    ? "Orologio non affidabile: conferma data e ora sull'Opta."
                    : "Guasto di ripristino: verifica lo stato prima di agire.",
                 1, on_error_container);
        } else if (bypass) {
            card(display_, 20, 66, 760, 40,
                snapshot_.bypass_status == MaintenanceBypassStatus::active
                    ? error_container : warning_container,
                snapshot_.bypass_status == MaintenanceBypassStatus::active
                    ? error_color : warning);
            icon(display_, 32, 74, Icon::warning,
                 snapshot_.bypass_status == MaintenanceBypassStatus::active
                    ? on_error_container : on_warning_container);
            text(display_, 64, 77,
                 snapshot_.bypass_status == MaintenanceBypassStatus::active
                    ? "Esclusione manutenzione attiva: nessun comando da touchscreen."
                    : "Esclusione rimossa: conferma per riprendere il controllo automatico.",
                 1, snapshot_.bypass_status == MaintenanceBypassStatus::active
                    ? on_error_container : on_warning_container);
        }

        card(display_, 20, 116, 365, 250,
             stale_status ? state_fill : panel,
             stale_status ? state_border : outline_variant);
        text(display_, 38, 132,
             stale_status ? "Ultimo comando noto (vecchio)" :
                 "Ultimo comando rele Opta", 2,
             stale_status ? state_text : muted);
        const char* relay =
            bypass ? "BYPASS" : !status_.has_acknowledged_status
                ? "SCONOSCIUTO"
                : stale_status
                    ? status_.relay_command == RelayCommand::on ? "ON?" : "OFF?"
                : status_.relay_command == RelayCommand::on ? "ON" : "OFF";
        text(display_, 38, 158, relay, 4,
             stale_status ? state_text : text_color);
        text(display_, 164, 170,
             !status_.has_acknowledged_status ? "Nessun dato Opta" :
             stale_status ? "Stato attuale ignoto" :
             snapshot_.fault != RecoveryFaultStatus::none
                 ? "Dato non valido" :
             snapshot_.override_type != ManualOverrideType::none
                 ? "Forzatura attiva" : "Da programmazione",
             1, stale_status ? state_text : text_color);
        card(display_, 36, 228, 333, 112,
            stale_status ? panel : surface_container,
            stale_status ? stale : outline_variant);
        text(display_, 50, 242, "Funzionamento pompa:", 2, text_color);
        const bool pump_confirmed =
            snapshot_.pump_operation ==
            PumpOperationConfirmation::confirmed_by_independent_evidence;
        text(display_, 50, 266,
            !status_.has_acknowledged_status ? "Sconosciuto" :
            pump_confirmed ? "Confermato" : "Non confermato",
            2, pump_confirmed ? success : warning);
        text(display_, 50, 312,
             "Il comando rele non verifica il flusso fisico.", 1, muted);

        card(display_, 400, 116, 380, 72,
             stale_status ? stale_container : panel,
             stale_status ? stale : outline_variant);
        text(display_, 416, 128,
             stale_status ? "Prossimo cambio (dato vecchio)" :
                 "Prossimo cambio programmato", 1,
             stale_status ? on_stale_container : muted);
        if (!status_.has_acknowledged_status) {
            text(display_, 416, 150, "Sconosciuto", 2, text_color);
        } else if (!snapshot_.next_transition.has_transition) {
            text(display_, 416, 150, "Nessun cambio disponibile", 2, text_color);
        } else {
            const CalendarClock& next = snapshot_.next_transition.clock;
            snprintf(line, sizeof(line), "%02u:%02u  %s  %02u/%02u/%04u",
                next.minute_of_day / 60, next.minute_of_day % 60,
                snapshot_.next_transition.relay_command == RelayCommand::on
                    ? "ON" : "OFF",
                next.day, next.month, next.year);
            text(display_, 416, 150, line, 2,
                 stale_status ? on_stale_container : primary);
        }

        card(display_, 400, 198, 380, 72,
             stale_status ? stale_container : panel,
             stale_status ? stale : outline_variant);
        text(display_, 416, 210, "Forzatura temporanea", 1,
             stale_status ? on_stale_container : muted);
        if (!status_.has_acknowledged_status) {
            text(display_, 416, 232, "Stato sconosciuto", 2, text_color);
        } else if (snapshot_.override_type == ManualOverrideType::none) {
            text(display_, 416, 232, "Nessuna - segue programmazione", 1,
                 stale_status ? on_stale_container : text_color);
        } else {
            const CalendarClock& end = snapshot_.override_end;
            snprintf(line, sizeof(line), "%s fino alle %02u:%02u  %02u/%02u",
                snapshot_.override_mode == OverrideMode::force_on ? "ON" : "OFF",
                end.minute_of_day / 60, end.minute_of_day % 60,
                end.day, end.month);
            text(display_, 416, 232, line, 2,
                 stale_status ? on_stale_container : warning);
        }

        card(display_, 400, 280, 380, 86,
             stale_status ? stale_container : panel,
             stale_status ? stale : outline_variant);
        text(display_, 416, 292, "Orologio e avvio Opta", 1,
             stale_status ? on_stale_container : muted);
        text(display_, 416, 314,
             !clock_untrusted
                ? "Orologio locale affidabile"
                : "Orologio non affidabile", 2,
             !clock_untrusted
                ? success : error_color);
        const char* fault =
            !status_.has_acknowledged_status ? "Stato sconosciuto" :
            snapshot_.fault == RecoveryFaultStatus::none ? "Nessun guasto" :
            snapshot_.fault == RecoveryFaultStatus::persisted_state_unavailable
                ? "Programmazione non disponibile" :
            snapshot_.fault == RecoveryFaultStatus::clock_unavailable
                ? "Orologio non disponibile" :
            snapshot_.fault == RecoveryFaultStatus::invalid_clock
                ? "Orologio non valido" : "Programmazione non valida";
        text(display_, 416, 340, fault, 1,
             snapshot_.fault == RecoveryFaultStatus::none ? muted : error_color);

        button(display_, 20, 394, 245, 56, "Programmazione", false,
               Icon::calendar);
        button(display_, 278, 394, 245, 56, "Forzatura ON/OFF", false,
               Icon::adjust);
        button(display_, 535, 394, 245, 56,
            snapshot_.bypass_status ==
                    MaintenanceBypassStatus::removal_pending_ack
                ? "Conferma rimozione" : "Imposta orologio",
            snapshot_.fault != RecoveryFaultStatus::none,
            snapshot_.bypass_status == MaintenanceBypassStatus::removal_pending_ack
                ? Icon::warning : Icon::clock);
    } else if (page_ == Page::schedule) {
        icon(display_, 24, 68, Icon::calendar, primary);
        text(display_, 58, 68, "Programmazione settimanale", 3, text_color);
        text(display_, 24, 94, "Max 4 fasce per giorno - Dati letti da Opta",
             1, muted);
        for (uint8_t i = 0; i < 7; ++i) {
            button(display_, 24 + i * 108, 116, 100, 48,
                   weekdays[i], weekdayForSlot(i) == weekday_);
        }
        card(display_, 20, 172, 515, 224, panel, outline_variant);
        card(display_, 548, 172, 232, 224,
             surface_container, outline_variant);
        if (!schedule_loaded_) {
            text(display_, 38, 198, "Leggi il giorno dall'Opta", 2, text_color);
            text(display_, 38, 228,
                 "prima di modificare la programmazione.", 1, muted);
        } else {
            for (uint8_t i = 0; i < day_.period_count; ++i) {
                const SchedulePeriod& p = day_.periods[i];
                snprintf(line, sizeof(line), "Fascia %u  %02u:%02u - %02u:%02u%s",
                    i + 1,
                    p.start_minute / 60, p.start_minute % 60,
                    p.end_minute / 60, p.end_minute % 60,
                    p.end_minute < p.start_minute ? "  NOTTURNA" : "");
                button(display_, 32, 178 + i * 48, 360, 42, line,
                       i == period_index_);
                button(display_, 400, 178 + i * 48, 112, 42, "Rimuovi");
            }
            if (day_.period_count == 0) {
                text(display_, 38, 198, "Nessuna fascia per questo giorno.",
                     2, muted);
            }
            if (dirty_schedule_) {
                text(display_, 38, 370, "Modifiche non salvate", 1, warning);
            }
        }
        text(display_, 564, 190, "Regole fasce", 2, text_color);
        text(display_, 564, 220, "Le fasce sovrapposte", 1, muted);
        text(display_, 564, 240, "si uniscono in una", 1, muted);
        text(display_, 564, 260, "richiesta ON continua.", 1, muted);
        text(display_, 564, 294, "Il salvataggio sostituisce", 1, muted);
        text(display_, 564, 314, "l'intera giornata.", 1, muted);
        button(display_, 20, 410, 125, 50, "Home");
        button(display_, 153, 410, 130, 50, "Rileggi");
        button(display_, 291, 410, 120, 50, "Aggiungi");
        button(display_, 419, 410, 120, 50, "Copia");
        button(display_, 547, 410, 120, 50, "Salva", dirty_schedule_);
    } else if (page_ == Page::period) {
        icon(display_, 30, 72, Icon::clock, primary);
        text(display_, 64, 72, "Modifica fascia oraria", 3, text_color);
        text(display_, 30, 108, "Orario 24 ore - Fine 24:00 consentita",
             1, muted);
        card(display_, 20, 136, 365, 244, panel, outline_variant);
        card(display_, 400, 136, 380, 244,
            period_.end_minute < period_.start_minute
                ? warning_container : panel,
            period_.end_minute < period_.start_minute ? warning : outline_variant);
        text(display_, 40, 148, "Ora di inizio", 2, muted);
        text(display_, 40, 232, "Ora di fine", 2, muted);
        snprintf(line, sizeof(line), "%02u:%02u",
                 period_.start_minute / 60, period_.start_minute % 60);
        text(display_, 300, 174, line, 4, primary);
        snprintf(line, sizeof(line), "%02u:%02u",
                 period_.end_minute / 60, period_.end_minute % 60);
        text(display_, 300, 287, line, 4, primary);
        for (int row = 0; row < 2; ++row) {
            const int y = row == 0 ? 162 : 275;
            button(display_, 30, y, 95, 55, "-1 H");
            button(display_, 135, y, 95, 55, "-5 min");
            button(display_, 550, y, 95, 55, "+5 min");
            button(display_, 655, y, 95, 55, "+1 H");
        }
        text(display_, 420, 324,
             period_.end_minute < period_.start_minute
                ? "La fascia termina il giorno successivo."
                : "Inizio e fine uguali non sono validi.",
             1, period_.end_minute < period_.start_minute
                ? on_warning_container : muted);
        button(display_, 28, 401, 190, 56, "Annulla");
        button(display_, 570, 401, 190, 56, "Applica fascia", true);
    } else if (page_ == Page::copy) {
        snprintf(line, sizeof(line), "Copia programmazione di %s",
                 weekdayName(weekday_));
        icon(display_, 28, 76, Icon::calendar, primary);
        text(display_, 62, 76, line, 3, text_color);
        text(display_, 28, 114,
             "Seleziona i giorni di destinazione da sostituire completamente.",
             1, muted);
        card(display_, 20, 146, 760, 230, panel, outline_variant);
        for (uint8_t i = 0; i < 7; ++i) {
            const int x = 30 + i * 106;
            const uint8_t weekday = weekdayForSlot(i);
            const bool source = weekday == weekday_;
            const bool selected = (copy_targets_ & (1u << weekday)) != 0;
            button(display_, x, 178, 96, 58, weekdays[i],
                   source || selected);
            text(display_, x + 12, 214,
                 source ? "Origine" : selected ? "Selez." : "Escluso",
                 1, source || selected ? white : muted);
        }
        card(display_, 34, 254, 732, 96, warning_container, warning);
        text(display_, 52, 270, "Conferma sostituzione completa", 2,
             on_warning_container);
        text(display_, 52, 302,
             "La copia sostituisce tutte le fasce dei giorni selezionati.",
             1, on_warning_container);
        button(display_, 28, 401, 190, 56, "Annulla");
        button(display_, 570, 401, 190, 56, "Continua", true);
    } else if (page_ == Page::clock) {
        icon(display_, 28, 72, Icon::clock, primary);
        text(display_, 62, 72, "Imposta data e ora locale Opta", 3, text_color);
        text(display_, 28, 108,
             "Formato 24 ore - Ora legale a carico del proprietario",
             1, muted);
        card(display_, 20, 136, 516, 244, panel, outline_variant);
        card(display_, 548, 136, 232, 244, panel, outline_variant);
        const unsigned int fields[] = {
            clock_.year, clock_.month, clock_.day,
            static_cast<unsigned int>(clock_.minute_of_day / 60),
            static_cast<unsigned int>(clock_.minute_of_day % 60)
        };
        const char* labels[] = {"ANNO", "MESE", "GIORNO", "ORE", "MIN"};
        for (uint8_t i = 0; i < 5; ++i) {
            text(display_, 30 + i * 100, 152, labels[i], 1, muted);
            snprintf(line, sizeof(line), i == 0 ? "%04u" : "%02u", fields[i]);
            button(display_, 25 + i * 100, 176, 90, 62, line,
                   i == clock_field_);
        }
        button(display_, 40, 300, 150, 60, "-10");
        button(display_, 220, 300, 150, 60, "-1");
        button(display_, 400, 300, 150, 60, "+1");
        button(display_, 580, 300, 150, 60, "+10");
        text(display_, 566, 158, "Valore da", 1, primary);
        text(display_, 566, 178, "confermare", 1, primary);
        snprintf(line, sizeof(line), "%02u/%02u/%04u",
            clock_.day, clock_.month, clock_.year);
        text(display_, 566, 214, line, 2, text_color);
        snprintf(line, sizeof(line), "%02u:%02u",
            clock_.minute_of_day / 60, clock_.minute_of_day % 60);
        text(display_, 566, 244, line, 3, primary);
        text(display_, 566, 296, "L'orologio Opta", 1, muted);
        text(display_, 566, 316, "e' l'autorita'.", 1, muted);
        text(display_, 566, 340, "La conferma puo'", 1, warning);
        text(display_, 566, 358, "cambiare il rele'.", 1, warning);
        button(display_, 28, 401, 190, 56, "Home");
        button(display_, 570, 401, 190, 56, "Continua", true);
    } else if (page_ == Page::override) {
        icon(display_, 28, 68, Icon::adjust, primary);
        text(display_, 62, 68, "Forzatura temporanea ON / OFF", 3, text_color);
        text(display_, 28, 98,
             "Non modifica la programmazione - Non sopravvive al riavvio Opta",
             1, muted);
        card(display_, 20, 116, 470, 264, panel, outline_variant);
        card(display_, 504, 116, 276, 264, primary_container, primary);
        button(display_, 40, 122, 210, 52, "Richiedi ON",
               override_mode_ == OverrideMode::force_on);
        button(display_, 270, 122, 200, 52, "Richiedi OFF",
               override_mode_ == OverrideMode::force_off);
        button(display_, 40, 188, 210, 50, "Per durata",
               override_type_ == ManualOverrideType::duration);
        button(display_, 270, 188, 200, 50, "Fino a ora locale",
               override_type_ == ManualOverrideType::end_time);
        if (override_type_ == ManualOverrideType::duration) {
            snprintf(line, sizeof(line), "%u min", override_minutes_);
            text(display_, 176, 258, line, 3, primary);
            button(display_, 40, 249, 110, 54, "-5 min");
            button(display_, 342, 249, 110, 54, "+5 min");
            const char* shortcuts[] = {
                "15 min", "30 min", "1 ora", "2 ore", "8 ore", "24 ore"
            };
            for (uint8_t i = 0; i < 6; ++i) {
                button(display_, 32 + i * 72, 326, 66, 44, shortcuts[i],
                       override_minutes_ ==
                           (i == 0 ? 15 : i == 1 ? 30 : i == 2 ? 60 :
                            i == 3 ? 120 : i == 4 ? 480 : 1440));
            }
        } else {
            snprintf(line, sizeof(line), "%02u:%02u",
                     override_end_minute_ / 60,
                     override_end_minute_ % 60);
            text(display_, 176, 258, line, 4, primary);
            button(display_, 40, 249, 110, 54, "-1 ora");
            button(display_, 155, 249, 110, 54, "-5 min");
            button(display_, 270, 249, 100, 54, "+5 min");
            button(display_, 375, 249, 95, 54, "+1 ora");
        }
        text(display_, 524, 140, "Riepilogo", 1, primary);
        text(display_, 524, 166, "calcolato da Opta", 1, primary);
        text(display_, 524, 210, "La durata conta", 1, muted);
        text(display_, 524, 230, "il tempo trascorso;", 1, muted);
        text(display_, 524, 250, "l'ora di fine segue", 1, muted);
        text(display_, 524, 270, "l'orologio locale.", 1, muted);
        text(display_, 524, 320, "Invio con conferma", 1, warning);
        button(display_, 28, 401, 190, 56, "Indietro");
        if (snapshot_.override_type != ManualOverrideType::none) {
            button(display_, 230, 401, 280, 56, "Annulla attiva");
        }
        button(display_, 570, 401, 190, 56, "Invia forzatura", true);
    } else {
        const char* title = page_ == Page::confirm_override
                ? (snapshot_.override_type == ManualOverrideType::none
                       ? "Conferma forzatura?" : "Sostituisci forzatura attiva?")
            : page_ == Page::confirm_save ? "Sostituisci questa giornata?" :
            page_ == Page::confirm_copy ? "Sostituisci giorni selezionati?" :
            page_ == Page::confirm_clock ? "Conferma orologio locale?" :
            "Programmazione non valida";
        const bool caution = page_ == Page::confirm_initialize ||
            page_ == Page::confirm_copy || page_ == Page::confirm_override;
        icon(display_, 28, 72,
             caution ? Icon::warning :
                 page_ == Page::confirm_clock ? Icon::clock : Icon::calendar,
             caution ? warning : primary);
        text(display_, 62, 72, title, 3, text_color);
        card(display_, 20, 126, 760, 250,
             caution ? warning_container : panel,
             caution ? warning : outline_variant);
        if (page_ == Page::confirm_override) {
            card(display_, 32, 140, 350, 220,
                 snapshot_.override_type != ManualOverrideType::none
                    ? warning_container : surface_container,
                 snapshot_.override_type != ManualOverrideType::none
                    ? warning : outline_variant);
            card(display_, 398, 140, 370, 220, panel, primary);
            text(display_, 50, 158, "Attuale sull'Opta", 1,
                 snapshot_.override_type != ManualOverrideType::none
                    ? on_warning_container : muted);
            if (snapshot_.override_type != ManualOverrideType::none) {
                text(display_, 50, 188,
                     snapshot_.override_mode == OverrideMode::force_on
                        ? "ON" : "OFF", 3, on_warning_container);
                const CalendarClock& active_end = snapshot_.override_end;
                snprintf(line, sizeof(line), "Fino al %02u/%02u/%04u",
                    active_end.day, active_end.month, active_end.year);
                text(display_, 50, 232, line, 1, on_warning_container);
                snprintf(line, sizeof(line), "alle %02u:%02u",
                    active_end.minute_of_day / 60,
                    active_end.minute_of_day % 60);
                text(display_, 50, 252, line, 2, on_warning_container);
            } else {
                text(display_, 50, 188, "Nessuna forzatura", 2, text_color);
                text(display_, 50, 226, "Segue programmazione", 1, muted);
            }
            text(display_, 418, 158, "Nuova richiesta", 1, primary);
            text(display_, 418, 188,
                 override_mode_ == OverrideMode::force_on ? "ON" : "OFF",
                 3, text_color);
            snprintf(line, sizeof(line), "Fino al %02u/%02u/%04u",
                override_preview_.day, override_preview_.month,
                override_preview_.year);
            text(display_, 418, 232, line, 1, primary);
            snprintf(line, sizeof(line), "alle %02u:%02u",
                override_preview_.minute_of_day / 60,
                override_preview_.minute_of_day % 60);
            text(display_, 418, 252, line, 2, primary);
            snprintf(line, sizeof(line), "%s",
                override_type_ == ManualOverrideType::duration
                    ? "Durata trascorsa" : "Ora locale");
            text(display_, 418, 294, line, 1, muted);
            text(display_, 418, 322,
                 snapshot_.override_type != ManualOverrideType::none
                    ? "Sostituisce la forzatura attuale."
                    : "Non sopravvive al riavvio Opta.",
                 1, warning);
        } else if (page_ == Page::confirm_copy) {
            text(display_, 42, 152, "Giorni da sostituire:", 2,
                 on_warning_container);
            for (uint8_t i = 0; i < 7; ++i) {
                const uint8_t weekday = weekdayForSlot(i);
                button(display_, 42 + i * 102, 194, 92, 54,
                    weekdays[i], (copy_targets_ & (1u << weekday)) != 0);
            }
            text(display_, 42, 278,
                 "Tutte le fasce di questi giorni saranno sostituite.",
                 1, on_warning_container);
            text(display_, 42, 306,
                 "La modifica annulla un'eventuale forzatura attiva.",
                 1, on_warning_container);
        } else if (page_ == Page::confirm_save) {
            snprintf(line, sizeof(line), "Giornata: %s", weekdayName(weekday_));
            text(display_, 42, 158, line, 2, muted);
            text(display_, 42, 204,
                 "Tutte le fasce del giorno saranno sostituite.", 2, muted);
            text(display_, 42, 250,
                 "La modifica annulla un'eventuale forzatura attiva.",
                 1, warning);
        } else if (page_ == Page::confirm_initialize) {
            text(display_, 42, 158,
                 "Inizializzare puo' sostituire dati non leggibili.", 2,
                 on_warning_container);
            text(display_, 42, 198,
                 "Continua solo se vuoi creare una nuova programmazione.",
                 2, on_warning_container);
            text(display_, 42, 266,
                 "Nessun dato cambia prima della conferma Opta.",
                 1, on_warning_container);
        } else if (page_ == Page::confirm_clock) {
            snprintf(line, sizeof(line), "%02u/%02u/%04u  %02u:%02u",
                clock_.day, clock_.month, clock_.year,
                clock_.minute_of_day / 60, clock_.minute_of_day % 60);
            text(display_, 42, 158, line, 3, primary);
            text(display_, 42, 224,
                 "L'orologio Opta e' l'autorita' per la programmazione.",
                 2, muted);
            text(display_, 42, 266,
                 "La conferma puo' cambiare subito il comando rele'.",
                 1, warning);
        } else {
            text(display_, 42, 158,
                 "Questa azione modifica i dati conservati sull'Opta.",
                 2, caution ? on_warning_container : muted);
            text(display_, 42, 204,
                 "La modifica annulla un'eventuale forzatura attiva.",
                 2, caution ? on_warning_container : muted);
        }
        button(display_, 28, 401, 190, 56, "Annulla");
        button(display_, 570, 401, 190, 56,
            page_ == Page::confirm_initialize ? "Inizializza" :
            page_ == Page::confirm_copy ? "Sostituisci giorni" :
            page_ == Page::confirm_save ? "Salva giornata" :
            page_ == Page::confirm_clock ? "Conferma orologio" :
            "Conferma forzatura", true);
    }
    if (message_[0]) {
        display_.fillRect(0, 456, 800, 24, background);
        text(display_, 12, 458, message_, 1, messageColor(message_));
    }
    display_.endBuffering();
}

void TouchUi::press(int x, int y) {
    message_[0] = '\0';
    redraw_ = true;
    if (page_ == Page::home) {
        if (inside(x, y, 25, 389, 240, 56)) {
            if (snapshot_.bypass_status != MaintenanceBypassStatus::none) {
                message("Esclusione manutenzione: programmazione non disponibile.");
                return;
            }
            page_ = Page::schedule;
            openDay(weekday_);
        } else if (inside(x, y, 280, 389, 240, 56)) {
            if (snapshot_.bypass_status == MaintenanceBypassStatus::active) {
                message("Esclusione manutenzione: forzatura non disponibile.");
                return;
            }
            if (status_.status != CommunicationStatus::live ||
                snapshot_.fault != RecoveryFaultStatus::none ||
                snapshot_.clock_status != ClockDisplayStatus::trusted ||
                !snapshot_.has_current_clock) {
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
        } else if (inside(x, y, 535, 389, 240, 56)) {
            if (snapshot_.bypass_status ==
                MaintenanceBypassStatus::removal_pending_ack) {
                sendAcknowledgeBypass();
                return;
            }
            page_ = Page::clock;
        }
        return;
    }
    if (page_ == Page::schedule) {
        for (uint8_t i = 0; i < 7; ++i) {
            if (inside(x, y, 24 + i * 108, 116, 100, 48)) {
                if (dirty_schedule_) {
                    message("Salva o rileggi per annullare le modifiche.");
                } else {
                    openDay(weekdayForSlot(i));
                }
                return;
            }
        }
        if (schedule_loaded_) {
            for (uint8_t i = 0; i < day_.period_count; ++i) {
                if (inside(x, y, 32, 178 + i * 48, 360, 42)) {
                    period_index_ = i;
                    period_ = day_.periods[i];
                    page_ = Page::period;
                    return;
                }
                if (inside(x, y, 400, 178 + i * 48, 112, 42)) {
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
                message("Salva o rileggi per annullare le modifiche.");
            } else {
                page_ = Page::home;
            }
        } else if (inside(x, y, 153, 410, 130, 50)) {
            openDay(weekday_);
        } else if (inside(x, y, 291, 410, 120, 50) && schedule_loaded_) {
            if (day_.period_count == max_periods_per_weekday) {
                message("Sono consentite al massimo quattro fasce al giorno.");
            } else {
                period_index_ = day_.period_count;
                period_ = {480, 540};
                page_ = Page::period;
            }
        } else if (inside(x, y, 419, 410, 120, 50) && schedule_loaded_) {
            if (dirty_schedule_ || !schedule_configured_) {
                message("Salva la giornata prima di copiarla.");
            } else {
                copy_targets_ = 0;
                page_ = Page::copy;
            }
        } else if (inside(x, y, 547, 410, 120, 50) && schedule_loaded_) {
            if (!dirty_schedule_) {
                message("Nessuna modifica da salvare.");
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
            if (inside(x, y, 135, top, 95, 55)) value = adjustMinute(value, -5, limit);
            if (inside(x, y, 550, top, 95, 55)) value = adjustMinute(value, 5, limit);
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
                message("Inizio e fine devono differire; fascia di 24 ore non valida.");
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
            const uint8_t weekday = weekdayForSlot(i);
            if (inside(x, y, 30 + i * 106, 178, 96, 58) &&
                weekday != weekday_) {
                copy_targets_ ^= static_cast<uint8_t>(1u << weekday);
                return;
            }
        }
        if (inside(x, y, 28, 401, 190, 56)) page_ = Page::schedule;
        if (inside(x, y, 570, 401, 190, 56)) {
            if (copy_targets_) page_ = Page::confirm_copy;
            else message("Seleziona almeno un giorno di destinazione.");
        }
        return;
    }
    if (page_ == Page::clock) {
        for (uint8_t i = 0; i < 5; ++i) {
            if (inside(x, y, 25 + i * 100, 176, 90, 62)) clock_field_ = i;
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
            else             message("Inserisci una data valida tra il 2026 e il 2100.");
        }
        return;
    }
    if (page_ == Page::override) {
        if (inside(x, y, 40, 122, 210, 52)) {
            override_mode_ = OverrideMode::force_on;
        } else if (inside(x, y, 270, 122, 200, 52)) {
            override_mode_ = OverrideMode::force_off;
        } else if (inside(x, y, 40, 188, 210, 50)) {
            override_type_ = ManualOverrideType::duration;
        } else if (inside(x, y, 270, 188, 200, 50)) {
            override_type_ = ManualOverrideType::end_time;
        } else if (override_type_ == ManualOverrideType::duration &&
                   inside(x, y, 40, 249, 110, 54)) {
            if (override_minutes_ > 5) {
                override_minutes_ -= 5;
            }
        } else if (override_type_ == ManualOverrideType::duration &&
                   inside(x, y, 342, 249, 110, 54)) {
            if (override_minutes_ < 1440) {
                override_minutes_ += 5;
            }
        } else if (override_type_ == ManualOverrideType::duration &&
                   inside(x, y, 32, 326, 66, 44)) {
            override_minutes_ = 15;
        } else if (override_type_ == ManualOverrideType::duration &&
                   inside(x, y, 104, 326, 66, 44)) {
            override_minutes_ = 30;
        } else if (override_type_ == ManualOverrideType::duration &&
                   inside(x, y, 176, 326, 66, 44)) {
            override_minutes_ = 60;
        } else if (override_type_ == ManualOverrideType::duration &&
                   inside(x, y, 248, 326, 66, 44)) {
            override_minutes_ = 120;
        } else if (override_type_ == ManualOverrideType::duration &&
                   inside(x, y, 320, 326, 66, 44)) {
            override_minutes_ = 480;
        } else if (override_type_ == ManualOverrideType::duration &&
                   inside(x, y, 392, 326, 66, 44)) {
            override_minutes_ = 1440;
        } else if (override_type_ == ManualOverrideType::end_time &&
                   inside(x, y, 40, 249, 110, 54)) {
            override_end_minute_ = static_cast<uint16_t>(
                (override_end_minute_ + 1440 - 60) % 1440);
        } else if (override_type_ == ManualOverrideType::end_time &&
                   inside(x, y, 155, 249, 110, 54)) {
            override_end_minute_ = static_cast<uint16_t>(
                (override_end_minute_ + 1435) % 1440);
        } else if (override_type_ == ManualOverrideType::end_time &&
                   inside(x, y, 270, 249, 100, 54)) {
            override_end_minute_ = static_cast<uint16_t>(
                (override_end_minute_ + 5) % 1440);
        } else if (override_type_ == ManualOverrideType::end_time &&
                   inside(x, y, 375, 249, 95, 54)) {
            override_end_minute_ = static_cast<uint16_t>(
                (override_end_minute_ + 60) % 1440);
        } else if (inside(x, y, 28, 401, 190, 56)) {
            page_ = Page::home;
        } else if (snapshot_.override_type != ManualOverrideType::none &&
                   inside(x, y, 230, 401, 280, 56)) {
            sendCancelOverride();
        } else if (inside(x, y, 570, 401, 190, 56)) {
            if (status_.status != CommunicationStatus::live ||
                snapshot_.fault != RecoveryFaultStatus::none ||
                snapshot_.clock_status != ClockDisplayStatus::trusted ||
                !snapshot_.has_current_clock) {
                message("Servono stato Opta aggiornato, orologio e programmazione validi.");
                return;
            }
            sendOverridePreview();
        }
        return;
    }
    if (inside(x, y, 28, 401, 190, 56)) {
        if (page_ == Page::confirm_clock) page_ = Page::clock;
        else if (page_ == Page::confirm_copy) page_ = Page::copy;
        else if (page_ == Page::confirm_override) page_ = Page::override;
        else {
            if (page_ == Page::confirm_initialize) schedule_loaded_ = false;
            page_ = Page::schedule;
        }
    } else if (inside(x, y, 570, 401, 190, 56)) {
        if (page_ == Page::confirm_save) sendSave();
        else if (page_ == Page::confirm_copy) sendCopy();
        else if (page_ == Page::confirm_clock) sendClock();
        else if (page_ == Page::confirm_override) sendOverride();
        else {
            page_ = Page::schedule;
            dirty_schedule_ = true;
            message("Nuova programmazione: aggiungi una fascia o salva il giorno vuoto.");
        }
    }
}
