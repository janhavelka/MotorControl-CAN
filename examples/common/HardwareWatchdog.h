/** @file HardwareWatchdog.h
 * @brief Application-owned external watchdog on the wired stop line.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "StopLine.h"

namespace MotorControlCANExample {
/** Board wiring for the stop-line optocoupler and optional watchdog. */
struct StopLineBoard {
    int runPin = -1;     ///< GPIO that energizes the line at runLevel, or -1 when absent.
    int runLevel = -1;   ///< Electrical level (0 or 1) that permits run.
    int pulsePin = -1;   ///< Watchdog WDI output GPIO, or -1 when absent.
    int permitPin = -1;  ///< Optional line-permit input GPIO, or -1 when absent.
    int permitLevel = -1; ///< Electrical level (0 or 1) permitting run.
    uint64_t pulseHalfPeriodUs = 0; ///< Interval between WDI edges in microseconds.
    uint64_t tripGapUs = 0; ///< Maximum service or WDI edge age in microseconds.
};
/** External part actually fitted by the board. */
enum class WatchdogChip : uint8_t {
    NONE,          ///< No declared external watchdog.
    SP706REN_L_TR  ///< MaxLinear SP706REN-L/TR (active-low WDO and RESET).
};
/** Board facts. The stop-line pins and timing describe the same physical circuit. */
struct HardwareWatchdogBoard {
    WatchdogChip chip = WatchdogChip::NONE; ///< Fitted part.
    uint64_t minimumTimeoutUs = 0; ///< Board's guaranteed watchdog timeout floor in microseconds.
    bool resetToEn = false; ///< Active-low RESET drives MCU EN so RUN loses drive on reset.
    bool wdoToMr = false; ///< Active-low WDO also drives this supervisor's MR input.
    bool wdoReadback = false; ///< The stop-line permit input samples WDO.
};
/** Decision inputs sampled by the CAN task after its owner pass. */
struct WatchdogHealth {
    bool serviced = false;     ///< A working controller and a completed owner service.
    uint64_t lastServiceUs = 0; ///< Time of that completed service, in caller microseconds.
    bool stuckChannel = false; ///< An attached channel cannot make progress.
    bool unrecoverableAxis = false; ///< An attached axis has an unrecoverable state.
};
/** Attended physical trial selected by the operator. */
enum class WatchdogTrial : uint8_t {
    RESUME, ///< Ordinary health-gated WDI service. RUN stays at STOP on trial exit.
    HOLD, ///< Stop toggling WDI while its pin remains driven.
    HIGH_IMPEDANCE, ///< Stop RUN, then let WDI float to disable the SP706 timer.
    FREEZE ///< Freeze the CAN task with RUN already high to exercise the hardware gate.
};
/** Board-only trial hooks. A normal firmware build leaves them disabled. */
struct WatchdogTrialHooks {
    void* context = nullptr; ///< Borrowed stationary board wiring.
    bool attended = false; ///< Trial firmware explicitly built for attended tests.
    /** Disconnect WDI from its output driver and internal pulls. */
    MotorControlCAN::Status (*highImpedance)(void*) = nullptr;
    /** Halt the owner without changing either RUN or WDI. Real hardware waits for reset. */
    void (*freeze)(void*) = nullptr;
};
/** Single-owner policy for a physical SP706 and the existing stop line. No CAN command path. */
class HardwareWatchdog {
  public:
    /** @param line Sole writer for RUN and normal WDI. Must outlive this module.
     * @param pins The board facts used to construct that line.
     * @param board Wiring and timing declaration.
     * @param hooks Optional attended trial hooks. */
    HardwareWatchdog(StopLine& line, const StopLineBoard& pins, const HardwareWatchdogBoard& board,
                     const WatchdogTrialHooks& hooks) noexcept;
    HardwareWatchdog(const HardwareWatchdog&) = delete;
    HardwareWatchdog& operator=(const HardwareWatchdog&) = delete;
    /** @return True when the declared circuit, hooks on the line and timing support this part. */
    bool configured() const noexcept;
    /** Write STOP on every boot and invalidate earlier health and pulses.
     * @param nowUs Supplied monotonic time. @param resetReported Platform reported a reset of interest.
     * @return Result of dropping RUN or configuration refusal. */
    MotorControlCAN::Status begin(uint64_t nowUs, bool resetReported) noexcept;
    /** Call on the CAN owner only. A stale service, a stalled channel or a failed axis withholds WDI.
     * After health loss or a trial, qualification restarts only on a newer completed pass.
     * @param nowUs Supplied monotonic time. @param health Observed CAN service and axis health.
     * @return True if the stop line could be serviced (its status records pin failures). */
    bool service(uint64_t nowUs, const WatchdogHealth& health) noexcept;
    /** @param nowUs Supplied time. @return Result of explicit RUN request after healthy WDI edges. */
    MotorControlCAN::Status release(uint64_t nowUs) noexcept;
    /** @param selection Attended test or resumption of WDI. @param nowUs Supplied time.
     * @return Trial result. An actual freeze waits for external hardware or the MCU watchdog. */
    MotorControlCAN::Status trial(WatchdogTrial selection, uint64_t nowUs) noexcept;
    /** @return Board chip, timing and wiring declaration. */
    const HardwareWatchdogBoard& board() const noexcept { return board_; }
    /** @return Board pin and timing declaration. */
    const StopLineBoard& lineBoard() const noexcept { return pins_; }
    /** @return Current trial, RESUME for ordinary service. */
    WatchdogTrial trialMode() const noexcept { return mode_; }
    /** @return Whether begin saw a platform reset indication. */
    bool resetReported() const noexcept { return resetReported_; }
    /** @return True when a dip that the MCU survives has no reset or readback path. */
    bool supplyDipUnobserved() const noexcept { return !board_.resetToEn && !board_.wdoReadback; }
    /** @return True when WDO-to-MR only pulses the line while a frozen MCU holds RUN. */
    bool frozenRunPulse() const noexcept { return board_.wdoToMr && !board_.resetToEn; }

  private:
    bool fresh(uint64_t nowUs) const noexcept;
    StopLine& line_;
    StopLineBoard pins_;
    HardwareWatchdogBoard board_;
    WatchdogTrialHooks hooks_;
    WatchdogTrial mode_ = WatchdogTrial::RESUME;
    WatchdogHealth health_;
    bool begun_ = false, resetReported_ = false;
};
} // namespace MotorControlCANExample
