#pragma once

#include <cstddef>

#include "../control/Control.h"

namespace water_pump {

constexpr uint32_t acknowledgement_timeout_ms = 5000;
constexpr char bypass_applied_reply[] = "{\"v\":2,\"type\":\"bypass_ack\",\"result\":\"APPLIED\"}";

bool sameStatusSnapshot(const StatusSnapshot& left, const StatusSnapshot& right);
bool parseBypassAckV2(const char* frame, uint16_t length);
bool parseScheduleTime(const char* text, std::size_t length, uint16_t& minute);

bool parseScheduleRequestAckV2(
    const char* frame,
    uint16_t length,
    ScheduleRequestResult& result,
    RequestRejectionReason* reason = nullptr);

bool parseScheduleDayResponseV2(
    const char* frame,
    uint16_t length,
    ScheduleRequest& request,
    bool& configured);

bool parseStatusResponse(
    const char* frame,
    uint16_t length,
    RelayCommand& command);

bool parseStatusResponseV2(
    const char* frame,
    uint16_t length,
    StatusSnapshot& status);

bool parseManualOverrideAckV2(
    const char* frame,
    uint16_t length,
    ScheduleRequestResult& result,
    RequestRejectionReason* reason = nullptr);

const char* requestRejectionReasonToken(RequestRejectionReason reason);

bool parseManualOverridePreviewV2(
    const char* frame,
    uint16_t length,
    OverridePreviewResult& result,
    CalendarClock& end);

bool parseClockCorrectionResponseV2(
    const char* frame,
    uint16_t length,
    ClockCorrectionStatus& result);

}
