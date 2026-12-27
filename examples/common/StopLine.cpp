// SPDX-License-Identifier: MIT
#include "StopLine.h"

namespace MotorControlCANExample {
using MotorControlCAN::Err;
using MotorControlCAN::Status;
namespace {
Status refuse(Err code, StopLineRefusal reason, const char* message) {
    return Status(code, int32_t(reason), message);
}
uint32_t increment(uint32_t value) {
    return value == UINT32_MAX ? value : value + 1;
}
} // namespace

StopLine::StopLine(const StopLinePins& pins, const StopLineConfig& config) noexcept
    : pins_(pins), config_(config) {}

bool StopLine::configured() const noexcept {
    if (!pins_.writeRun)
        return false;
    if (!pins_.writePulse)
        return config_.pulseHalfPeriodUs == 0;
    return config_.pulseHalfPeriodUs && config_.tripGapUs > config_.pulseHalfPeriodUs;
}

void StopLine::invalidateRelease() noexcept {
    if (status_.stopGeneration != UINT64_MAX) ++status_.stopGeneration;
}

void StopLine::noteTime(uint64_t nowUs) noexcept {
    if (!status_.timed || nowUs > status_.latestUs)
        status_.latestUs = nowUs;
    status_.timed = true;
}

Status StopLine::write(bool run, uint64_t nowUs) noexcept {
    if (!run) invalidateRelease(); // Even a failed or repeated STOP supersedes a queued release.
    noteTime(nowUs);
    status_.lastWrite = pins_.writeRun(pins_.context, run);
    if (status_.lastWrite)
        status_.driven = true;
    else
        status_.pulseRun = 0; // RUN may still be high: withhold the pulse so the chip can drop it.
    return status_.lastWrite;
}

uint64_t StopLine::evidenceUs() const noexcept {
    // A delayed GPIO write cannot extend the lifetime of the owner pass.
    if (pins_.writePulse && status_.pulseRun && status_.lastPulseUs < status_.lastServiceUs)
        return status_.lastPulseUs;
    return status_.lastServiceUs;
}

void StopLine::enter(StopLineState state, uint64_t nowUs) noexcept {
    if (status_.state != state) {
        status_.state = state;
        status_.changedUs = nowUs;
    }
}

Status StopLine::begin(uint64_t nowUs) noexcept {
    if (!configured())
        return refuse(Err::INVALID_CONFIG, StopLineRefusal::NOT_CONFIGURED, "stop line hooks or timing incomplete");
    // The clock may restart at boot. The first owner pass may share its timestamp.
    status_.timed = status_.serviced = status_.healthy = false;
    status_.lastServiceUs = nowUs;
    status_.pulseRun = 0;
    status_.permitKnown = status_.permit = false;
    return stop(StopLineCause::BOOT, nowUs);
}

Status StopLine::stop(StopLineCause cause, uint64_t nowUs) noexcept {
    if (!configured())
        return refuse(Err::INVALID_CONFIG, StopLineRefusal::NOT_CONFIGURED, "stop line hooks or timing incomplete");
    if (status_.state == StopLineState::RELEASED)
        status_.cause = cause;
    const Status s = write(false, nowUs);
    enter(s ? StopLineState::STOPPED : StopLineState::UNKNOWN, nowUs);
    return s;
}

void StopLine::trip(StopLineCause cause, uint64_t nowUs) noexcept {
    if (status_.state != StopLineState::RELEASED) {
        invalidateRelease();
        return; // Already latched, or UNKNOWN and rewritten by service(); the first cause is kept.
    }
    status_.trips = increment(status_.trips);
    (void)stop(cause, nowUs);
}

Status StopLine::release(uint64_t nowUs) noexcept {
    if (!configured())
        return refuse(Err::INVALID_CONFIG, StopLineRefusal::NOT_CONFIGURED, "stop line hooks or timing incomplete");
    // A caller cannot rewind a refused request to make expired evidence current.
    noteTime(nowUs);
    if (status_.state != StopLineState::STOPPED || !status_.driven)
        return refuse(Err::INVALID_CONFIG, StopLineRefusal::NOT_STOPPED, "release needs a written stop first");
    if (!status_.serviced || !status_.healthy)
        return refuse(Err::INVALID_CONFIG, StopLineRefusal::UNHEALTHY, "release needs a healthy service");
    if (nowUs < status_.latestUs ||
        (config_.tripGapUs ? nowUs - evidenceUs() >= config_.tripGapUs : nowUs != status_.lastServiceUs))
        return refuse(Err::INVALID_CONFIG, StopLineRefusal::TIME, "earlier than a previous call, or evidence too old");
    if (pins_.writePulse && status_.pulseRun < 3)
        return refuse(Err::INVALID_CONFIG, StopLineRefusal::PULSE, "watchdog pulse has not run two edges");
    if (pins_.readPermit) {
        bool permit = false;
        const Status read = pins_.readPermit(pins_.context, permit);
        status_.permitKnown = bool(read);
        status_.permit = read && permit;
        if (!status_.permit) {
            invalidateRelease();
            return refuse(Err::INVALID_CONFIG, StopLineRefusal::PERMIT, "permit readback does not allow run");
        }
    }
    const Status raised = write(true, nowUs);
    if (raised) {
        enter(StopLineState::RELEASED, nowUs);
        return raised;
    }
    // The RUN level is unknown after the failed write; drop it again and say why. lastWrite keeps
    // that stop write's result; the caller gets the raise failure.
    status_.cause = StopLineCause::OUTPUT_FAILURE;
    status_.state = StopLineState::UNKNOWN;
    status_.changedUs = nowUs;
    if (write(false, nowUs))
        enter(StopLineState::STOPPED, nowUs);
    return raised;
}

bool StopLine::serviceOwner(uint64_t nowUs, uint64_t ownerUs, bool healthy) noexcept {
    healthy = healthy && ownerUs <= nowUs && nowUs >= status_.latestUs;
    if (!config_.tripGapUs)
        return service(nowUs, healthy);
    const uint64_t previous = status_.lastServiceUs;
    const bool recovering = status_.serviced && !status_.healthy;
    const bool current = healthy && nowUs - ownerUs < config_.tripGapUs &&
                         (ownerUs > previous || (ownerUs == previous && !recovering));
    if (!service(nowUs, current, !status_.serviced || ownerUs > previous))
        return false;
    // Keep actual pin times in latestUs and lastPulseUs. A failed pass sets
    // the recovery boundary. A delayed old sample must not move it forward.
    if (current)
        status_.lastServiceUs = ownerUs;
    else if (recovering && healthy)
        status_.lastServiceUs = previous;
    return true;
}

bool StopLine::service(uint64_t nowUs, bool healthy, bool newPass) noexcept {
    if (!configured())
        return false;
    if (status_.timed && nowUs < status_.latestUs) {
        // Time went backward against any earlier call: latch, then start a new time epoch so the
        // line can be qualified again from fresh services and edges.
        status_.pulseRun = 0;
        trip(StopLineCause::TIME, nowUs);
    } else if (status_.serviced && config_.tripGapUs && nowUs - evidenceUs() >= config_.tripGapUs) {
        status_.pulseRun = 0; // The chip may have timed out; count a fresh run of edges.
        trip(StopLineCause::WATCHDOG_GAP, nowUs);
    }
    status_.timed = true;
    status_.latestUs = nowUs;
    status_.serviced = true;
    status_.lastServiceUs = nowUs;
    status_.healthy = healthy;
    if (!healthy) {
        status_.pulseRun = 0; // Withholding the pulse lets the chip drop the line as well.
        trip(StopLineCause::UNHEALTHY, nowUs);
    }
    if (pins_.readPermit) {
        bool permit = false;
        const Status read = pins_.readPermit(pins_.context, permit);
        status_.permitKnown = bool(read);
        status_.permit = read && permit;
        if (!status_.permit)
            trip(StopLineCause::READBACK, nowUs);
    }
    if (status_.state == StopLineState::UNKNOWN) // Keep trying to reach a known stop level.
        (void)stop(status_.cause, nowUs);
    // No pulse while the RUN level is unknown: the chip is the remaining way to drop it.
    if (pins_.writePulse && newPass && healthy && status_.state != StopLineState::UNKNOWN &&
        (status_.pulseRun == 0 || nowUs - status_.lastPulseUs >= config_.pulseHalfPeriodUs)) {
        const bool level = !status_.pulseLevel;
        if (pins_.writePulse(pins_.context, level)) {
            status_.pulseLevel = level;
            status_.lastPulseUs = nowUs;
            status_.pulseRun = increment(status_.pulseRun);
        } else {
            status_.pulseRun = 0; // The pin level is uncertain: the next write is a new baseline.
            trip(StopLineCause::PULSE_FAILURE, nowUs);
        }
    }
    return true;
}

const char* stopLineStateName(StopLineState state) noexcept {
    switch (state) {
    case StopLineState::STOPPED:
        return "stopped";
    case StopLineState::RELEASED:
        return "released";
    case StopLineState::UNKNOWN:
        return "unknown";
    }
    return "invalid";
}

const char* stopLineCauseName(StopLineCause cause) noexcept {
    switch (cause) {
    case StopLineCause::BOOT:
        return "boot";
    case StopLineCause::REQUEST:
        return "request";
    case StopLineCause::GROUP_STOP:
        return "group-stop";
    case StopLineCause::WATCHDOG_GAP:
        return "watchdog-gap";
    case StopLineCause::UNHEALTHY:
        return "unhealthy";
    case StopLineCause::READBACK:
        return "readback";
    case StopLineCause::PULSE_FAILURE:
        return "pulse-failure";
    case StopLineCause::TIME:
        return "time";
    case StopLineCause::OUTPUT_FAILURE:
        return "output-failure";
    }
    return "invalid";
}
} // namespace MotorControlCANExample
