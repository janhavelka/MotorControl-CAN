/** @file EspWatchdog.h
 * @brief Attended SP706 trial hooks shared by Arduino and ESP-IDF.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "HardwareWatchdog.h"

namespace MotorControlCANExample {
/** @param board Wiring, stationary for the lifetime of the returned hooks.
 * @return Trial hooks only when MOTORCONTROLCAN_WATCHDOG_TRIALS is enabled for this build. */
WatchdogTrialHooks espWatchdogTrialHooks(const StopLineBoard& board) noexcept;
} // namespace MotorControlCANExample
