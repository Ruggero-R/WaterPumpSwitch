#include "TouchUi.h"

#include <cassert>

using namespace water_pump;

namespace {

int clamp(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

int wrap(int value, int change, int count)
{
    return (value + change + count) % count;
}

}

void TouchUi::target(Rect bounds, Action action, int argument)
{
    if (target_count_ >= sizeof(targets_) / sizeof(targets_[0]))
    {
        Serial.println("Touchscreen target limit exceeded");
        assert(false);
        return;
    }
    targets_[target_count_++] = {bounds, action, argument};
}

void TouchUi::press(int x, int y)
{
    message_[0] = '\0';
    redraw_ = true;
    for (uint8_t i = 0; i < target_count_; ++i)
    {
        const Target &control = targets_[i];
        const Rect &bounds = control.bounds;
        if (x >= bounds.x && x < bounds.x + bounds.width &&
            y >= bounds.y && y < bounds.y + bounds.height)
        {
            activate(control.action, control.argument);
            return;
        }
    }
}

void TouchUi::activate(Action action, int argument)
{
    switch (action)
    {
    case Action::back:
    case Action::cancel:
        switch (page_)
        {
        case Page::schedule:
            if (dirty_schedule_)
                message("Salva o rileggi per annullare le modifiche.");
            else
                page_ = Page::home;
            break;
        case Page::clock:
        case Page::period:
            if (action == Action::cancel && second_step_)
            {
                second_step_ = false;
                break;
            }
            if (page_ == Page::clock)
                page_ = Page::home;
            else
            {
                if (period_index_ >= day_.period_count)
                    period_index_ = 0;
                page_ = Page::schedule;
            }
            break;
        case Page::confirm_initialize:
            schedule_loaded_ = false;
            page_ = Page::home;
            break;
        case Page::copy:
        case Page::confirm_save:
            page_ = Page::schedule;
            break;
        case Page::confirm_clock:
            page_ = Page::clock;
            break;
        case Page::confirm_override:
            page_ = Page::override;
            break;
        case Page::home:
        case Page::override:
            page_ = Page::home;
            break;
        }
        break;
    case Action::home:
        schedule_loaded_ = false;
        page_ = Page::home;
        break;
    case Action::schedule:
        if (snapshot_.bypass_status != MaintenanceBypassStatus::none)
            message("Esclusione manutenzione: programmazione non disponibile.");
        else
        {
            page_ = Page::schedule;
            openDay(weekday_);
        }
        break;
    case Action::manual:
        if (snapshot_.bypass_status == MaintenanceBypassStatus::active)
            message("Esclusione manutenzione: comando manuale non disponibile.");
        else if (!overrideAvailable())
            message("Servono stato Opta aggiornato, orologio e programmazione validi.");
        else
        {
            const bool active = snapshot_.override_type != ManualOverrideType::none;
            override_mode_ = active ? snapshot_.override_mode : OverrideMode::force_on;
            override_type_ = active ? snapshot_.override_type : ManualOverrideType::duration;
            override_minutes_ = 60;
            override_end_minute_ = (snapshot_.current_clock.minute_of_day + 60) % minutes_per_day;
            page_ = Page::override;
        }
        break;
    case Action::clock:
        second_step_ = false;
        page_ = Page::clock;
        break;
    case Action::acknowledge_bypass:
        send("{\"v\":2,\"type\":\"acknowledge_bypass\"}", Pending::acknowledge_bypass);
        break;
    case Action::read_day:
        if (dirty_schedule_)
            message("Salva o rileggi per annullare le modifiche.");
        else
            openDay(argument);
        break;
    case Action::reload:
        openDay(weekday_);
        break;
    case Action::period:
        // First tap selects, a tap on the selected row edits it.
        if (argument == period_index_)
        {
            period_ = day_.periods[period_index_];
            second_step_ = false;
            page_ = Page::period;
        }
        else
            period_index_ = argument;
        break;
    case Action::add_period:
        if (day_.period_count == max_periods_per_weekday)
            message("Sono consentite al massimo quattro fasce al giorno.");
        else
        {
            period_index_ = day_.period_count;
            period_ = {480, 540};
            second_step_ = false;
            page_ = Page::period;
        }
        break;
    case Action::remove_period:
        if (period_index_ < day_.period_count)
        {
            for (uint8_t i = period_index_ + 1; i < day_.period_count; ++i)
                day_.periods[i - 1] = day_.periods[i];
            --day_.period_count;
            if (period_index_ >= day_.period_count)
                period_index_ = 0;
            dirty_schedule_ = true;
        }
        break;
    case Action::copy:
        if (!schedule_loaded_)
            break;
        if (dirty_schedule_ || !schedule_configured_)
            message("Salva la giornata prima di copiarla.");
        else
        {
            copy_targets_ = 0;
            page_ = Page::copy;
        }
        break;
    case Action::save:
        if (!schedule_loaded_)
            break;
        if (dirty_schedule_)
            page_ = Page::confirm_save;
        else
            message("Nessuna modifica da salvare.");
        break;
    case Action::first_step:
    case Action::second_step:
        second_step_ = action == Action::second_step;
        break;
    case Action::adjust_period:
    {
        uint16_t &value = second_step_ ? period_.end_minute : period_.start_minute;
        value = clamp(value + argument, 0, second_step_ ? minutes_per_day : minutes_per_day - 1);
        break;
    }
    case Action::toggle_copy:
        copy_targets_ ^= static_cast<uint8_t>(1u << argument);
        break;
    case Action::adjust_date:
    {
        const int change = argument < 0 ? -1 : 1;
        switch (argument * change)
        {
        case 1:
            clock_.day = 1 + wrap(clock_.day - 1, change, 31);
            break;
        case 2:
            clock_.month = 1 + wrap(clock_.month - 1, change, 12);
            break;
        case 3:
            clock_.year = clamp(clock_.year + change, first_control_year, last_control_year);
            break;
        }
        break;
    }
    case Action::adjust_time:
    {
        const int change = argument < 0 ? -1 : 1;
        int hour = clock_.minute_of_day / 60;
        int minute = clock_.minute_of_day % 60;
        if (argument * change == 1)
            hour = wrap(hour, change, 24);
        else
            minute = wrap(minute, change, 60);
        clock_.minute_of_day = hour * 60 + minute;
        break;
    }
    case Action::force_on:
    case Action::force_off:
        override_mode_ = action == Action::force_on ? OverrideMode::force_on : OverrideMode::force_off;
        break;
    case Action::duration:
    case Action::end_time:
        override_type_ = action == Action::duration ? ManualOverrideType::duration : ManualOverrideType::end_time;
        break;
    case Action::adjust_duration:
        override_minutes_ = clamp(override_minutes_ + argument, 5, minutes_per_day);
        break;
    case Action::duration_preset:
        override_minutes_ = argument;
        break;
    case Action::adjust_end_time:
        override_end_minute_ = wrap(override_end_minute_, argument, minutes_per_day);
        break;
    case Action::cancel_override:
        send("{\"v\":2,\"type\":\"cancel_override\"}", Pending::cancel_override);
        break;
    case Action::initialize:
        page_ = Page::schedule;
        dirty_schedule_ = true;
        period_index_ = 0;
        message("Nuova programmazione: aggiungi una fascia o salva vuoto.");
        break;
    case Action::confirm:
        switch (page_)
        {
        case Page::period:
        {
            if (!second_step_)
            {
                second_step_ = true;
                break;
            }
            ScheduleRequest candidate = day_;
            candidate.periods[period_index_] = period_;
            if (period_index_ == candidate.period_count)
                ++candidate.period_count;
            ScheduleState validation;
            if (submitScheduleRequest(validation, candidate) != ScheduleRequestStatus::accepted)
                message("Inizio e fine devono differire; fascia di 24 ore non valida.", Tone::error);
            else
            {
                day_ = candidate;
                dirty_schedule_ = true;
                page_ = Page::schedule;
            }
            break;
        }
        case Page::clock:
            if (!isValidCalendarDate(clock_))
                message("Inserisci una data valida tra il 2026 e il 2100.");
            else if (!second_step_)
                second_step_ = true;
            else
                page_ = Page::confirm_clock;
            break;
        case Page::copy:
            sendCopy();
            break;
        case Page::override:
            sendOverride(Pending::override_preview);
            break;
        case Page::confirm_save:
            sendSave();
            break;
        case Page::confirm_clock:
            sendClock();
            break;
        case Page::confirm_override:
            sendOverride(Pending::override);
            break;
        default:
            break;
        }
        break;
    }
}
