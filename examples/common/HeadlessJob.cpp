// SPDX-License-Identifier: MIT
#include "HeadlessJob.h"
#include <new>

namespace MotorControlCANExample {
namespace {
bool moving(JobAction a) {
    return a == JobAction::MOVE_TO || a == JobAction::MOVE_BY || a == JobAction::VELOCITY;
}
bool refusedBeforeMotion(const CanTerminal& terminal) {
    if (terminal.nativeOperation || terminal.uncertain || terminal.execution != MotorControlCAN::ActionExecution::NOT_TRANSMITTED)
        return false;
    return terminal.outcome == CanOutcome::REFUSED || terminal.outcome == CanOutcome::INHIBITED ||
           terminal.outcome == CanOutcome::EXPIRED || terminal.outcome == CanOutcome::CANCELLED;
}
bool usesAxis(JobAction a) {
    return a != JobAction::DWELL && a != JobAction::OPERATOR_ACK;
}
bool valid(const JobStep& s) {
    if (s.action > JobAction::OPERATOR_ACK || !s.timeoutMs ||
        (usesAxis(s.action) && s.channel >= CAN_RUNTIME_AXES) || (s.background && !moving(s.action)))
        return false;
    switch (s.action) {
    case JobAction::MOVE_TO:
    case JobAction::MOVE_BY: return s.speedRpm > 0;
    case JobAction::VELOCITY: return s.speedRpm && s.durationMs && s.durationMs < s.timeoutMs;
    case JobAction::DWELL: return s.durationMs < s.timeoutMs;
    case JobAction::WAIT_INPUT: return s.inputMask && !(s.inputValue & ~s.inputMask);
    default: return true;
    }
}
uint64_t afterMs(uint64_t now, uint32_t ms) {
    const uint64_t duration = uint64_t(ms) * 1000;
    return UINT64_MAX - now < duration ? UINT64_MAX : now + duration;
}
void settled(JobCommandEvidence& evidence, const CanTerminal& terminal) {
    evidence.nativeOperation = terminal.nativeOperation;
    evidence.completedUs = terminal.completedUs;
    evidence.outcome = terminal.outcome;
    evidence.uncertain = terminal.uncertain;
    evidence.checkedStandstill = terminal.checkedStandstill;
}
} // namespace

const char* jobStateName(JobState state) noexcept {
    static const char* const names[] = {"empty","loaded","running","stopping","waiting","complete"};
    return state <= JobState::COMPLETE ? names[unsigned(state)] : "unknown";
}
const char* jobReasonName(JobReason reason) noexcept {
    static const char* const names[] = {"none","operator_stop","deadline","fault","presence_lost",
        "uncertain","binding_changed","controller_down","command_refused","command_failed","ids_exhausted","clock"};
    return reason <= JobReason::CLOCK ? names[unsigned(reason)] : "unknown";
}
bool HeadlessJob::busy() const noexcept {
    return status_.state == JobState::RUNNING || status_.state == JobState::STOPPING;
}
bool HeadlessJob::holdsNode(unsigned channel) const noexcept {
    return channel < CAN_RUNTIME_AXES && busy() && baseline_.axes[channel].configured;
}
bool HeadlessJob::load(const JobStep* steps, size_t count) noexcept {
    if (busy() || !steps || !count || count > 32)
        return false;
    for (size_t i = 0; i < count; ++i)
        if (!valid(steps[i]))
            return false;
    steps_ = steps;
    count_ = count;
    status_.state = JobState::LOADED;
    status_.stepIndex = 0;
    status_.reason = JobReason::NONE;
    return true;
}
bool HeadlessJob::loadDemo(int32_t first, uint32_t firstRpm, int32_t second, uint32_t secondRpm,
                           uint32_t delayMs) noexcept {
    if (busy() || !firstRpm || firstRpm > INT32_MAX || !secondRpm || secondRpm > INT32_MAX ||
        !delayMs || delayMs >= 60000)
        return false;
    for (uint8_t channel = 0; channel < 2; ++channel) {
        JobStep& move = demo_[channel];
        move.action = JobAction::MOVE_TO;
        move.channel = channel;
        move.targetSteps = channel ? second : first;
        move.speedRpm = static_cast<int32_t>(channel ? secondRpm : firstRpm);
        move.timeoutMs = 60000;
        move.background = true;
    }
    demo_[2].action = JobAction::DWELL;
    demo_[2].durationMs = delayMs;
    demo_[2].timeoutMs = 60000;
    demo_[3].action = JobAction::STOP;
    demo_[3].channel = 0;
    demo_[3].timeoutMs = 5000;
    demoDefined_ = true;
    return reloadDemo();
}
bool HeadlessJob::reloadDemo() noexcept { return demoDefined_ && load(demo_, 4); }

bool HeadlessJob::start(uint64_t now) noexcept {
    if (status_.state != JobState::LOADED || status_.runId == UINT32_MAX || now < lastUs_)
        return false;
    auto& live = baseline_;
    canRuntimeStatus(runtime_, live);
    if (!live.controllerReady || now < live.publishedUs)
        return false;
    for (const auto& axis : live.axes)
        if (axis.configured && axis.fault)
            return false;
    for (size_t i = 0; i < count_; ++i) {
        const JobStep& step = steps_[i];
        if (usesAxis(step.action) && (!live.axes[step.channel].configured ||
            live.axes[step.channel].presenceGate == CanPresenceGate::DISABLED ||
            (live.axes[step.channel].presenceGate == CanPresenceGate::OFFLINE && step.action != JobAction::STOP) ||
            (moving(step.action) && live.axes[step.channel].motionInhibited)))
            return false;
    }
    const uint32_t run = status_.runId + 1;
    new (&status_) JobStatus();
    status_.runId = run;
    status_.state = JobState::RUNNING;
    lastUs_ = now;
    stepOpen_ = operatorAck_ = false;
    return true;
}
bool HeadlessJob::stop(uint64_t now) noexcept {
    if (status_.state != JobState::RUNNING || now < lastUs_)
        return false;
    lastUs_ = now;
    abort(JobReason::OPERATOR_STOP);
    return true;
}
bool HeadlessJob::acknowledge(uint32_t run, uint32_t step) noexcept {
    if (status_.state != JobState::RUNNING || !stepOpen_ || operatorAck_ ||
        status_.runId != run || status_.stepIndex != step || steps_[step].action != JobAction::OPERATOR_ACK)
        return false;
    operatorAck_ = true;
    return true;
}
void HeadlessJob::advance() noexcept {
    ++status_.stepIndex;
    stepOpen_ = operatorAck_ = false;
}
void HeadlessJob::abort(JobReason why) noexcept {
    if (status_.state != JobState::RUNNING)
        return;
    status_.state = JobState::STOPPING;
    status_.reason = why;
    // Withdraw only this job's tickets that still cannot have touched an axis. A
    // pending native operation can already be moving and still needs its urgent stop.
    for (uint8_t lane = 0; lane < CAN_RUNTIME_AXES; ++lane) {
        Pending& motion = motion_[lane];
        if (!motion.id.token)
            continue;
        const bool withdrawn = canRuntimeWithdrawBeforeDispatch(runtime_, motion.id);
        if (!motion.laneWasStarted) {
            CanTerminal settled;
            // A refusal can arrive on the same pass as the fault that triggered this abort.
            if (withdrawn || (canRuntimeInspect(runtime_, motion.id, settled) && refusedBeforeMotion(settled)))
                status_.startedAxes &= ~canAxisBit(lane);
        }
    }
    // A held stop has its own terminal. Adopt it rather than issuing another stop after a lost reply.
    if (control_.id.token && steps_[control_.step].action == JobAction::STOP) {
        uint8_t lane = steps_[control_.step].channel;
        abortStops_[lane] = control_.id;
        status_.stopAttempted |= canAxisBit(lane);
        control_ = Pending();
    } else if (control_.id.token) {
        canRuntimeCancel(runtime_, control_.id);
    }
    // Reserve both urgent cuts in this call, before yielding to the owner again.
    // The active motions still settle with their native transmission evidence.
    stopStarted(lastUs_);
}
CanAdmission HeadlessJob::submit(CanCommand& cmd, uint64_t now, CanIdentity& id) noexcept {
    const uint32_t reserve = status_.state == JobState::STOPPING ? 0u : CAN_RUNTIME_AXES;
    if (nextRequest_ >= UINT32_MAX - reserve)
        return CanAdmission::IDS_EXHAUSTED;
    cmd.id.source = CanSource::JOB;
    cmd.id.requestId = ++nextRequest_;
    cmd.binding = baseline_.axes[cmd.channel].binding;
    cmd.nodeGeneration = baseline_.axes[cmd.channel].nodeGeneration;
    const CanAdmission result = canRuntimeSubmit(runtime_, cmd, now, id);
    if (result == CanAdmission::ACCEPTED && cmd.kind != CanCommandKind::READ_STATE) {
        JobCommandEvidence& evidence = cmd.kind == CanCommandKind::STOP ?
            status_.stop[cmd.channel] : status_.motion[cmd.channel];
        evidence = JobCommandEvidence();
        evidence.id = id;
        evidence.fast = cmd.fast;
    }
    return result;
}
void HeadlessJob::collect(Pending& pending, uint64_t now) noexcept {
    CanTerminal result;
    if (!pending.id.token)
        return;
    const JobStep& step = steps_[pending.step];
    // Keep a checked stop available for adoption until the interrupted job motion's
    // own terminal has arrived. Worker polling may publish the two in either order.
    if (status_.state == JobState::RUNNING && step.action == JobAction::STOP &&
        motion_[step.channel].id.token && canRuntimeInspect(runtime_, pending.id, result) &&
        result.outcome == CanOutcome::SUCCEEDED && result.checkedStandstill && !result.uncertain)
        return;
    if (!canRuntimeTake(runtime_, pending.id, result))
        return;
    if (moving(step.action)) {
        if (!pending.laneWasStarted && refusedBeforeMotion(result))
            status_.startedAxes &= ~canAxisBit(step.channel);
        settled(status_.motion[step.channel], result);
    }
    pending = Pending();
    if (step.action == JobAction::STOP)
        settled(status_.stop[step.channel], result);
    const bool failed = result.uncertain || result.outcome != CanOutcome::SUCCEEDED ||
                        (step.action == JobAction::STOP && !result.checkedStandstill);
    const bool running = status_.state == JobState::RUNNING;
    if (status_.terminal == CanOutcome::PENDING && (running ? failed : result.uncertain)) {
        status_.terminal = result.outcome;
        status_.terminalStatus = result.status;
        status_.guardUs = result.guardUs;
    }
    if (!running)
        return;
    if (failed) {
        if (step.action == JobAction::STOP) {
            const CanAxisMask bit = canAxisBit(step.channel);
            status_.stopAttempted |= bit;
            status_.stopUnconfirmed |= bit;
        }
        abort(result.uncertain ? JobReason::UNCERTAIN : JobReason::COMMAND_FAILED);
        return;
    }
    if (step.background)
        return;
    if (step.action == JobAction::WAIT_INPUT || step.action == JobAction::WAIT_STANDSTILL) {
        if (now >= stepDueUs_) {
            abort(JobReason::DEADLINE);
            return;
        }
        const bool inputs = step.action == JobAction::WAIT_INPUT;
        if (inputs ? (!result.inputKnown || (step.inputMask & ~result.knownInputsMask)) : !result.standstillKnown) {
            abort(JobReason::COMMAND_FAILED);
            return;
        }
        if (inputs ? (result.inputs & step.inputMask) != step.inputValue : !result.standstill) {
            nextReadUs_ = afterMs(now, 10);
            return;
        }
    }
    advance();
}
void HeadlessJob::stopStarted(uint64_t now) noexcept {
    bool pending = control_.id.token != 0;
    for (uint8_t lane = 0; lane < CAN_RUNTIME_AXES; ++lane) {
        const CanAxisMask bit = canAxisBit(lane);
        pending |= motion_[lane].id.token != 0; // Even an unsent withdrawal owns its eventual terminal.
        if (!canAxisAny(status_.startedAxes & bit) && !abortStops_[lane].token)
            continue;
        if (!canAxisAny(status_.stopAttempted & bit)) {
            CanCommand cmd;
            cmd.channel = lane;
            cmd.kind = CanCommandKind::STOP;
            cmd.fast = true;
            cmd.deadlineUs = afterMs(now, 5000);
            status_.stopAttempted |= bit;
            status_.admission = submit(cmd, now, abortStops_[lane]);
            if (status_.admission != CanAdmission::ACCEPTED) {
                status_.stopUnconfirmed |= bit;
                if (motion_[lane].id.token)
                    canRuntimeCancel(runtime_, motion_[lane].id);
            }
        }
        CanTerminal end;
        if (abortStops_[lane].token && canRuntimeTake(runtime_, abortStops_[lane], end)) {
            settled(status_.stop[lane], end);
            if (end.outcome == CanOutcome::SUCCEEDED && end.checkedStandstill && !end.uncertain)
                status_.stopConfirmed |= bit;
            else
                status_.stopUnconfirmed |= bit;
            abortStops_[lane] = CanIdentity();
        }
        pending |= abortStops_[lane].token || !canAxisAny(status_.stopAttempted & bit);
    }
    if (!pending)
        status_.state = JobState::WAITING;
}
void HeadlessJob::enterStep(const JobStep& step, uint64_t now) noexcept {
    stepOpen_ = true;
    stepDueUs_ = afterMs(now, step.timeoutMs);
    dwellDueUs_ = afterMs(now, step.durationMs);
    nextReadUs_ = now;
}
void HeadlessJob::submitStep(const JobStep& step, uint64_t now) noexcept {
    if (step.action == JobAction::DWELL || step.action == JobAction::OPERATOR_ACK) {
        if (step.action == JobAction::DWELL ? now >= dwellDueUs_ : operatorAck_)
            advance();
        return;
    }
    Pending& pending = moving(step.action) ? motion_[step.channel] : control_;
    if (pending.id.token || now < nextReadUs_)
        return;
    if ((step.action == JobAction::WAIT_STANDSTILL || step.action == JobAction::WAIT_INPUT) &&
        motion_[step.channel].id.token)
        return;
    CanCommand cmd;
    switch (step.action) {
    case JobAction::MOVE_TO: cmd.kind = CanCommandKind::MOVE_ABSOLUTE; break;
    case JobAction::MOVE_BY: cmd.kind = CanCommandKind::MOVE_RELATIVE; break;
    case JobAction::VELOCITY: cmd.kind = CanCommandKind::VELOCITY; break;
    case JobAction::STOP: cmd.kind = CanCommandKind::STOP; break;
    default: cmd.kind = CanCommandKind::READ_STATE; break;
    }
    cmd.channel = step.channel;
    cmd.targetSteps = step.targetSteps;
    cmd.speedRpm = step.speedRpm;
    cmd.durationMs = step.durationMs;
    cmd.deadlineUs = stepDueUs_;
    cmd.fast = step.fast;
    status_.admission = submit(cmd, now, pending.id);
    if (status_.admission != CanAdmission::ACCEPTED) {
        abort(status_.admission == CanAdmission::IDS_EXHAUSTED ? JobReason::IDS_EXHAUSTED : JobReason::COMMAND_REFUSED);
        return;
    }
    pending.step = status_.stepIndex;
    if (moving(step.action)) {
        const CanAxisMask bit = canAxisBit(step.channel);
        pending.laneWasStarted = (status_.startedAxes & bit) != 0;
        status_.startedAxes |= bit;
    }
    if (step.background)
        advance();
}
void HeadlessJob::service(uint64_t now) noexcept {
    if (!busy())
        return;
    if (now < lastUs_) {
        abort(JobReason::CLOCK);
        return;
    }
    lastUs_ = now;
#if MOTORCONTROLCAN_SDO_CHANNELS > 4
    auto& live = live_;
#else
    CanRuntimeStatus live;
#endif
    canRuntimeStatus(runtime_, live);
    if (!live.controllerReady)
        abort(JobReason::CONTROLLER_DOWN);
    for (uint8_t lane = 0; lane < CAN_RUNTIME_AXES; ++lane) {
        const auto& before = baseline_.axes[lane];
        const auto& axis = live.axes[lane];
        if (axis.fault || axis.faultGeneration != before.faultGeneration)
            abort(JobReason::FAULT);
        if ((axis.bootKnown && (!before.bootKnown || axis.bootUs != before.bootUs)) ||
            (axis.presenceGate == CanPresenceGate::OFFLINE && before.presenceGate != CanPresenceGate::OFFLINE) ||
            (axis.presenceGate == CanPresenceGate::UNMANAGED && axis.noResponseKnown &&
             (!before.noResponseKnown || axis.noResponseUs != before.noResponseUs ||
              axis.noResponseGeneration != before.noResponseGeneration)))
            abort(JobReason::PRESENCE_LOST);
        if (before.configured && (!axis.configured || axis.nodeGeneration != before.nodeGeneration ||
            !MotorControlCAN::sameBinding(axis.binding, before.binding)))
            abort(JobReason::BINDING_CHANGED);
        if (axis.uncertaintyGeneration != before.uncertaintyGeneration ||
            (axis.motionInhibited && !before.motionInhibited))
            abort(JobReason::UNCERTAIN);
    }
    for (auto& pending : motion_)
        collect(pending, now);
    collect(control_, now);
    if (status_.state == JobState::STOPPING) {
        stopStarted(now);
        return;
    }
    if (status_.state != JobState::RUNNING)
        return;
    if (status_.stepIndex == count_) {
        for (const auto& pending : motion_) if (pending.id.token) return;
        status_.state = JobState::COMPLETE;
        return;
    }
    const JobStep& step = steps_[status_.stepIndex];
    if (!stepOpen_)
        enterStep(step, now);
    if (now >= stepDueUs_)
        abort(JobReason::DEADLINE);
    else
        submitStep(step, now);
}
} // namespace MotorControlCANExample
