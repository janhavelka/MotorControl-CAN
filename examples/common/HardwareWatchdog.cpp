// SPDX-License-Identifier: MIT
#include "HardwareWatchdog.h"

namespace MotorControlCANExample {
using MotorControlCAN::Err;
using MotorControlCAN::Status;
namespace {
Status refused(const char* reason) {
    return Status(Err::INVALID_CONFIG, 0, reason);
}
} // namespace

HardwareWatchdog::HardwareWatchdog(StopLine& line, const StopLineBoard& pins,
                                   const HardwareWatchdogBoard& board,
                                   const WatchdogTrialHooks& hooks) noexcept
    : line_(line), pins_(pins), board_(board), hooks_(hooks) {}

bool HardwareWatchdog::configured() const noexcept {
    // MaxLinear SP706R/S/T Rev 3.0.2, table 3: 1.00 s minimum for VCC < 3.6 V.
    // A board may choose an earlier conservative trip, never the typical 1.60 s as its floor.
    return board_.chip == WatchdogChip::SP706REN_L_TR &&
           line_.hasWatchdog(pins_.pulseHalfPeriodUs, pins_.tripGapUs, board_.wdoReadback) &&
           pins_.runPin >= 0 && pins_.runLevel == 1 && pins_.pulsePin >= 0 &&
           pins_.pulsePin != pins_.runPin && pins_.permitPin != pins_.runPin &&
           pins_.permitPin != pins_.pulsePin && pins_.pulseHalfPeriodUs > 0 &&
           pins_.tripGapUs > pins_.pulseHalfPeriodUs && pins_.tripGapUs <= board_.minimumTimeoutUs &&
           board_.minimumTimeoutUs <= 1000000 && (!board_.wdoReadback || (pins_.permitPin >= 0 && pins_.permitLevel == 1));
}

Status HardwareWatchdog::begin(uint64_t nowUs, bool resetReported) noexcept {
    resetReported_ = resetReported;
    mode_ = WatchdogTrial::RESUME;
    const Status stopped = line_.begin(nowUs);
    begun_ = configured();
    if (!stopped)
        return stopped;
    return begun_ ? MotorControlCAN::Ok() : refused("external watchdog wiring or timing incomplete");
}

bool HardwareWatchdog::service(uint64_t nowUs, const WatchdogHealth& health) noexcept {
    if (!begun_)
        return false;
    const bool healthy = mode_ == WatchdogTrial::RESUME && health.serviced &&
                         !health.stuckChannel && !health.unrecoverableAxis;
    return line_.serviceOwner(nowUs, health.lastServiceUs, healthy);
}

Status HardwareWatchdog::release(uint64_t nowUs) noexcept {
    if (!begun_ || mode_ != WatchdogTrial::RESUME)
        return refused("watchdog requires recent healthy CAN service and driven WDI");
    if (frozenRunPulse())
        return refused("WDO to MR without RESET to EN cannot hold STOP with RUN frozen");
    return line_.release(nowUs);
}

Status HardwareWatchdog::trial(WatchdogTrial selection, uint64_t nowUs) noexcept {
    if (!begun_ || !hooks_.attended)
        return Status(Err::UNSUPPORTED, 0, "external watchdog trial needs attended firmware");
    switch (selection) {
    case WatchdogTrial::FREEZE: {
        const auto& line = line_.status();
        if (!hooks_.freeze || mode_ != WatchdogTrial::RESUME || frozenRunPulse() ||
            line.state != StopLineState::RELEASED || !line.healthy || nowUs < line.latestUs ||
            nowUs - line.lastServiceUs >= pins_.tripGapUs || nowUs - line.lastPulseUs >= pins_.tripGapUs)
            return refused("freeze trial requires released RUN on a circuit that holds STOP");
        mode_ = selection;
        hooks_.freeze(hooks_.context);
        // A fake or interrupted freeze can return. Latch STOP before touching WDI.
        break;
    }
    case WatchdogTrial::HIGH_IMPEDANCE:
        if (!hooks_.highImpedance)
            return Status(Err::UNSUPPORTED, 0, "no high impedance WDI trial hook");
        break;
    case WatchdogTrial::HOLD:
    case WatchdogTrial::RESUME:
        break;
    default:
        return refused("unknown watchdog trial");
    }
    mode_ = selection;
    // Withdraw normal feeding before removing the pin driver. Signal high-Z only after a
    // successful STOP write: floating WDI clears the chip and lets WDO rise immediately.
    line_.service(nowUs, false);
    const Status stopped = line_.stop(StopLineCause::REQUEST, nowUs);
    if (!stopped || selection != WatchdogTrial::HIGH_IMPEDANCE)
        return stopped;
    return hooks_.highImpedance(hooks_.context);
}
} // namespace MotorControlCANExample
