/** @file EspApplicationStore.h
 * @brief Example-owned NVS/Preferences blobs for the axis table and event snapshot.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "AxisSettingsStore.h"
#include "ApplicationEventLog.h"

namespace MotorControlCANExample {
/** Shared ESP-IDF/Arduino implementation. All calls belong to the application owner task. */
class EspApplicationStore {
  public:
    /** Initialize storage before opening CAN. Never erase a partition on failure.
     * @return True when the platform storage is initialized. */
    bool initialize() noexcept;
    /** @return Hooks borrowing this stationary platform store for both axis-table slots. */
    AxisSettingsStorage settings() noexcept;
    /** @return Hook borrowing this stationary platform store for the optional event copy. */
    ApplicationEventStore events() noexcept;
    /** Record the SDK reset reason and original numeric value, without accessing flash.
     * @param log Application history. @param nowUs Supplied processing time in microseconds. */
    static void recordReset(ApplicationEventLog& log, uint64_t nowUs) noexcept;
  private:
    bool initialized_ = false;
    static RecordStoreStatus read(void*, uint8_t, uint8_t*, size_t, size_t&);
    static RecordStoreStatus write(void*, uint8_t, const uint8_t*, size_t);
    static bool writeEvents(void*, const uint8_t*, size_t);
    bool writeBlob(const char*, const uint8_t*, size_t);
};
} // namespace MotorControlCANExample
