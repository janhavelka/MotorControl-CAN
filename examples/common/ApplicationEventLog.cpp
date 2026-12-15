// SPDX-License-Identifier: MIT
#include "ApplicationEventLog.h"

namespace MotorControlCANExample {
const char* mcuResetReasonName(McuResetReason reason) noexcept {
    switch (reason) {
    case McuResetReason::UNKNOWN: return "unknown";
    case McuResetReason::POWER_ON: return "power_on";
    case McuResetReason::BROWNOUT: return "brownout";
    case McuResetReason::PANIC: return "panic";
    case McuResetReason::TASK_WATCHDOG: return "task_watchdog";
    case McuResetReason::INTERRUPT_WATCHDOG: return "interrupt_watchdog";
    case McuResetReason::SOFTWARE: return "software";
    case McuResetReason::OTHER_WATCHDOG: return "other_watchdog";
    case McuResetReason::OTHER: return "other";
    }
    return "unknown";
}

const char* applicationEventName(ApplicationEventKind kind) noexcept {
    switch (kind) {
    case ApplicationEventKind::RESET: return "reset";
    case ApplicationEventKind::EMCY: return "emcy";
    case ApplicationEventKind::ALARM: return "alarm";
    case ApplicationEventKind::PRESENCE_LOST: return "presence_lost";
    case ApplicationEventKind::PRESENCE_RETURNED: return "presence_returned";
    case ApplicationEventKind::SELF_REPAIR: return "self_repair";
    case ApplicationEventKind::STOP: return "stop";
    case ApplicationEventKind::DRIVE_REBOOT: return "drive_reboot";
    case ApplicationEventKind::STARTUP: return "startup";
    case ApplicationEventKind::LANE_RETURNED: return "lane_returned";
    }
    return "unknown";
}

void ApplicationEventLog::append(ApplicationEventKind kind, uint64_t atUs, uint8_t channel,
                                 uint32_t detail) noexcept {
    ApplicationEvent& entry = events_[(head_ + count_) % APPLICATION_EVENT_CAPACITY];
    entry.kind = kind;
    entry.atUs = atUs;
    entry.channel = channel;
    entry.detail = detail;
    if (count_ < APPLICATION_EVENT_CAPACITY) {
        ++count_;
    } else {
        head_ = (head_ + 1) % APPLICATION_EVENT_CAPACITY;
        if (overwritten_ < UINT32_MAX)
            ++overwritten_;
    }
}

void ApplicationEventLog::recordReset(McuResetReason reason, uint32_t raw, uint64_t atUs) noexcept {
    resetKnown_ = true;
    resetReason_ = reason;
    rawResetReason_ = raw;
    append(ApplicationEventKind::RESET, atUs, APPLICATION_EVENT_BUS, raw);
}

const ApplicationEvent* ApplicationEventLog::event(size_t index) const noexcept {
    return index < count_ ? &events_[(head_ + index) % APPLICATION_EVENT_CAPACITY] : nullptr;
}

void ApplicationEventLog::clear() noexcept {
    count_ = 0;
    head_ = 0;
    overwritten_ = 0;
}

namespace {
void putLe(uint8_t* destination, uint64_t value, size_t size) noexcept {
    for (size_t byte = 0; byte < size; ++byte) {
        destination[byte] = uint8_t(value);
        value >>= 8;
    }
}
} // namespace

ApplicationEventSaveStatus ApplicationEventLog::save(const ApplicationEventStore& store,
                                                      bool everyAxisReleased, bool syncRunning) const noexcept {
    if (!everyAxisReleased)
        return ApplicationEventSaveStatus::NOT_RELEASED;
    if (syncRunning)
        return ApplicationEventSaveStatus::SYNC_RUNNING;
    if (!store.write)
        return ApplicationEventSaveStatus::UNAVAILABLE;
    uint8_t bytes[APPLICATION_EVENT_BYTES] = {'M', 'C', 'L', 'G', 1, uint8_t(count_), uint8_t(resetKnown_),
                                               uint8_t(resetReason_)};
    putLe(bytes + 8, rawResetReason_, 4);
    putLe(bytes + 12, overwritten_, 4);
    for (size_t index = 0; index < count_; ++index) {
        const ApplicationEvent& entry = *event(index);
        uint8_t* destination = bytes + 16 + 14 * index;
        destination[0] = uint8_t(entry.kind);
        destination[1] = entry.channel;
        putLe(destination + 2, entry.detail, 4);
        putLe(destination + 6, entry.atUs, 8);
    }
    return store.write(store.context, bytes, sizeof bytes) ? ApplicationEventSaveStatus::OK
                                                            : ApplicationEventSaveStatus::FAILED;
}
} // namespace MotorControlCANExample
