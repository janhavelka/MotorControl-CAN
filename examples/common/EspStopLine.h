/** @file EspStopLine.h
 * @brief ESP-IDF GPIO hooks for the example wired stop line, shared by the ESP-IDF and Arduino builds.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "FirmwareProbe.h"
#include "StopLine.h"

namespace MotorControlCANExample {
/** Stop line hooks and timing for one board. */
struct EspStopLine {
    StopLinePins pins;     ///< Hooks with `board` as context; null writeRun when the board has no line.
    StopLineConfig config; ///< Copied pulse half-period and trip gap.
    bool fitted = false;   ///< The board names a RUN pin; with null hooks its facts were refused.
};
/** Build the hooks over the pinned ESP-IDF GPIO driver; no I/O here.
 * The run and pulse hooks latch the level, then enable a push-pull output, as the transceiver silent
 * pin does, so a pin never drives its reset level first; the readback hook enables the input and
 * reads it. Electrical levels map through `board`. Call the hooks only from the owner task.
 * @param board Stationary board facts that outlive the result (they are its context).
 * The readback hook pulls its pin toward the stop level.
 * @return Hooks; all null when runPin is -1, a fitted level is not 0 or 1, or two fitted pins are
 * the same. */
EspStopLine espStopLine(const StopLineBoard& board) noexcept;
} // namespace MotorControlCANExample
