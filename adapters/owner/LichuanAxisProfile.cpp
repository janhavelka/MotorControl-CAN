// SPDX-License-Identifier: MIT
#include "LichuanAxisProfile.h"
#include <MotorControlCAN/profiles/lichuan_c/State.h>

namespace MotorControlCANOwner {
namespace M = MotorControlCAN;
namespace L = M::LICHUAN_C;
namespace {
using Op = M::AxisOperation;
M::Status missing(const char* why) {
    return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ActionError::STATE), why);
}
uint8_t mask(L::StateBlock block) { return uint8_t(1u << static_cast<unsigned>(block)); }
bool isStop(Op op) { return op == Op::HALT || op == Op::QUICK_STOP; }
M::Status noFeedbackScale() {
    return {M::Err::UNSUPPORTED, static_cast<int32_t>(M::UnitError::MISSING_SCALE),
            "physical feedback requires qualified position and rate scales"};
}
M::Status checkCalibration(const LichuanFeedbackCalibration& calibration, const L::ReadTarget& target,
                           uint64_t now) {
    if (!calibration.record || !calibration.motorTurnsPerPositionUnit.numerator ||
        !calibration.motorTurnsPerPositionUnit.denominator || !calibration.motorTurnsPerSecondPerRateUnit.numerator ||
        !calibration.motorTurnsPerSecondPerRateUnit.denominator)
        return noFeedbackScale();
    if (!M::sameBinding(calibration.binding, target.channel.binding) ||
        calibration.nodeGeneration != target.nodeGeneration)
        return {M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ReadError::TARGET),
                "feedback calibration is for a different binding or node generation"};
    if (now < calibration.qualifiedUs || now >= calibration.expiresUs)
        return {M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ReadError::TIME),
                "feedback calibration is outside its qualification interval"};
    return M::Ok();
}
M::Status scaleFeedback(int32_t raw, LichuanFeedbackFactor scale, M::Rational& output) {
    return M::reduceRational(M::Rational(int64_t(raw) * scale.numerator, scale.denominator), output);
}
uint8_t modeByte(Op op) {
    const L::ObservedMode mode = op == Op::SELECT_POSITION ? L::ObservedMode::PROFILE_POSITION
                                 : op == Op::SELECT_VELOCITY ? L::ObservedMode::PROFILE_VELOCITY
                                                             : L::ObservedMode::HOMING;
    return static_cast<uint8_t>(mode);
}
M::Status supports(const LichuanAxisInputs& in, Op op) {
    // The binding can omit a capability altogether. When evidence is supplied, its
    // contents belong to the native validator, which checks the current reservation
    // and command history before the evidence gate, all before owner admission.
    switch (op) {
    case Op::ENABLE:
        if (!in.enable)
            return {M::Err::UNSUPPORTED, static_cast<int32_t>(M::ActionError::STATE), "enable gate closed"};
        break;
    case Op::MOVE_ABSOLUTE:
    case Op::MOVE_RELATIVE:
    case Op::MOVE_ANGLE:
        if (!in.move)
            return {M::Err::UNSUPPORTED, static_cast<int32_t>(M::MoveError::CAPABILITY), "move gate closed"};
        break;
    case Op::VELOCITY:
        if (!in.velocity)
            return {M::Err::UNSUPPORTED, static_cast<int32_t>(M::VelocityError::CAPABILITY), "velocity gate closed"};
        break;
    case Op::HOME:
        if (!in.home)
            return {M::Err::UNSUPPORTED, static_cast<int32_t>(M::HomeError::CAPABILITY), "homing gate closed"};
        break;
    case Op::READ_FEEDBACK:
        if (!in.feedbackCalibration)
            return noFeedbackScale();
        break;
    case Op::RELEASE:
    case Op::SELECT_POSITION:
    case Op::SELECT_VELOCITY:
    case Op::SELECT_HOMING:
    case Op::HALT:
    case Op::QUICK_STOP:
    case Op::READ_MODE:
        break;
    default:
        return {M::Err::UNSUPPORTED, static_cast<int32_t>(M::ActionError::ARGUMENT), "unknown axis operation"};
    }
    return M::Ok();
}
template<class Native>
M::Status project(const Native& context, M::AxisOperationResult& out) {
    if (context.state == M::ActionState::EMPTY)
        return missing("no retained native operation");
    M::AxisOperationResult result;
    result.state = context.state;
    result.execution = context.execution;
    result.completion = context.completion;
    result.operationId = context.operation;
    result.outcome = context.outcome;
    result.native.set(context);
    out = result;
    return M::Ok();
}
M::ActionOutcome readOutcome(M::ReadOutcome outcome) {
    switch (outcome) {
    case M::ReadOutcome::NONE: return M::ActionOutcome::NONE;
    case M::ReadOutcome::SUCCESS: return M::ActionOutcome::OBSERVED;
    case M::ReadOutcome::REPLY_ERROR: return M::ActionOutcome::REPLY_ERROR;
    case M::ReadOutcome::PROTOCOL_REJECTED: return M::ActionOutcome::PROTOCOL_REJECTED;
    case M::ReadOutcome::TRANSPORT_ERROR: return M::ActionOutcome::TRANSPORT_ERROR;
    case M::ReadOutcome::CANCELLED: return M::ActionOutcome::CANCELLED;
    case M::ReadOutcome::DEADLINE: return M::ActionOutcome::DEADLINE;
    case M::ReadOutcome::SERVICE_TIMEOUT: return M::ActionOutcome::SERVICE_TIMEOUT;
    case M::ReadOutcome::INVALIDATED: return M::ActionOutcome::INVALIDATED;
    }
    return M::ActionOutcome::INVALIDATED;
}
} // namespace

const M::AxisProfileTable& LichuanAxisProfile::table() noexcept {
    static const M::AxisProfileTable value = {
        [](const void* p, Op op) { return supports(static_cast<const LichuanAxisProfile*>(p)->inputs_, op); },
        [](void* p, const M::AxisInvocation& call) { return static_cast<LichuanAxisProfile*>(p)->prepare(call); },
        [](void* p, uint64_t now) { static_cast<LichuanAxisProfile*>(p)->service(now); },
        [](const void* p, Op op, M::AxisOperationResult& out) {
            return static_cast<const LichuanAxisProfile*>(p)->inspect(op, out);
        },
        [](const void* p, M::AxisFeedback& out) {
            const auto& profile = *static_cast<const LichuanAxisProfile*>(p);
            L::StateObservation observation;
            M::Status status = profile.block(L::StateBlock::FEEDBACK, observation);
            if (!status)
                return status;
            if (profile.native_.currentTimeUs() >= profile.readCalibration_.expiresUs)
                return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ReadError::TIME),
                                 "feedback calibration expired");
            M::AxisFeedback feedback;
            status = scaleFeedback(observation.actualPosition, profile.readCalibration_.motorTurnsPerPositionUnit,
                                   feedback.actualPosition);
            if (status)
                status = scaleFeedback(observation.actualVelocity, profile.readCalibration_.motorTurnsPerSecondPerRateUnit,
                                       feedback.actualVelocity);
            if (status)
                out = feedback;
            return status;
        },
        [](const void* p, M::AxisMode& out) {
            L::StateObservation observation;
            const M::Status status = static_cast<const LichuanAxisProfile*>(p)->block(L::StateBlock::STATUS, observation);
            if (status) {
                switch (static_cast<L::ObservedMode>(observation.modeRaw)) {
                case L::ObservedMode::PROFILE_POSITION: out = M::AxisMode::POSITION; break;
                case L::ObservedMode::PROFILE_VELOCITY: out = M::AxisMode::VELOCITY; break;
                case L::ObservedMode::HOMING: out = M::AxisMode::HOMING; break;
                default: out = M::AxisMode::UNKNOWN; break;
                }
            }
            return status;
        }};
    return value;
}

M::Status LichuanAxisProfile::prepare(const M::AxisInvocation& call) noexcept {
    const LichuanAxisInputs& in = inputs_;
    const Op op = call.operation;
    const uint64_t deadline = call.deadlineUs, now = call.nowUs;
    if (read_ && read_->state == M::ReadState::ACTIVE && !isStop(op))
        return missing("axis read in progress");
    if (op == Op::READ_MODE || op == Op::READ_FEEDBACK)
        return startRead(call);
    if (isStop(op)) {
        withdrawRead_ = true;
        if (!in.state || !in.stop) {
            native_.withdrawForStop(now);
            return missing("Lichuan state report and explicit stop policy required");
        }
        LichuanStopPolicy policy = *in.stop;
        policy.deadlineUs = deadline;
        const L::StopKind kind = op == Op::HALT ? L::StopKind::HALT : L::StopKind::QUICK_STOP;
        if (native_.requestStop(kind, *in.state, policy, now) == LichuanStopPath::NONE)
            return missing("native stop refused; inspect interrupted operation");
        stopIds_[static_cast<unsigned>(kind)] = native_.stopRequestOperation();
        return M::Ok();
    }
    if (!in.state)
        return missing("Lichuan state report required");
    if (!in.identity)
        return missing("Lichuan identity observation required");
    switch (op) {
    case Op::ENABLE:
        if (in.actionOptions && in.enable)
            return native_.requestEnable(*in.state, *in.identity, *in.enable, *in.actionOptions, deadline, now);
        break;
    case Op::RELEASE:
        if (in.actionOptions) {
            const L::ReleaseExperiment off;
            return native_.requestRelease(*in.state, *in.identity, in.loop, in.release ? *in.release : off,
                                          *in.actionOptions, deadline, now);
        }
        break;
    case Op::SELECT_POSITION:
    case Op::SELECT_VELOCITY:
    case Op::SELECT_HOMING:
        if (in.actionOptions)
            return native_.requestModeSelect(*in.state, *in.identity, modeByte(op), *in.actionOptions, deadline, now);
        break;
    case Op::MOVE_ABSOLUTE:
    case Op::MOVE_RELATIVE:
    case Op::MOVE_ANGLE:
        if (!call.move || !in.axis || !in.move || !in.moveOptions || !in.moveProfile)
            break;
        if (op == Op::MOVE_ABSOLUTE)
            return native_.requestMove(*in.state, *in.identity, *in.move, *call.move, *in.moveProfile,
                                       in.stored, *in.axis, in.reference, *in.moveOptions, deadline, now);
        if (!in.reference)
            return missing("relative and wrapped moves require a reference");
        if (op == Op::MOVE_ANGLE)
            return native_.requestMoveAngle(*in.state, *in.identity, *in.move, *call.move, *in.moveProfile,
                                            in.stored, *in.axis, *in.reference, *in.moveOptions, deadline, now);
        return native_.requestMoveRelative(*in.state, *in.identity, *in.move, *call.move, *in.moveProfile,
                                           in.stored, *in.axis, *in.reference, *in.moveOptions, deadline, now);
    case Op::VELOCITY:
        if (call.velocity && in.axis && in.velocity && in.velocityOptions && in.velocityProfile)
            return native_.requestVelocity(*in.state, *in.identity, *in.velocity, *call.velocity, *in.velocityProfile,
                                           *in.axis, *in.velocityOptions, deadline, now);
        break;
    case Op::HOME:
        if (call.home && in.axis && in.reference && in.home && in.homeOptions && in.homeParameters &&
            in.inputs && in.driver) {
            L::HomeRequest request = *in.homeParameters;
            request.searchSpeed = call.home->searchSpeed;
            request.creepSpeed = call.home->creepSpeed;
            return native_.requestHome(*in.state, *in.identity, *in.inputs, *in.driver, *in.home, request,
                                       *in.axis, *in.reference, *in.homeOptions, deadline, now);
        }
        break;
    default:
        return missing("invalid Lichuan operation selector");
    }
    return missing("missing Lichuan operation evidence or policy");
}

M::Status LichuanAxisProfile::startRead(const M::AxisInvocation& call) noexcept {
    L::ReadTarget target;
    if (!inputs_.readStorage || !inputs_.readOptions || !inputs_.maximumReadAgeUs ||
        !native_.currentReadTarget(target))
        return missing("read requires storage, current reservation, budgets and age limit");
    const L::StateBlock selected = call.operation == Op::READ_FEEDBACK ? L::StateBlock::FEEDBACK : L::StateBlock::STATUS;
    uint64_t deadline = call.deadlineUs;
    const LichuanFeedbackCalibration* calibration = nullptr;
    if (selected == L::StateBlock::FEEDBACK) {
        calibration = inputs_.feedbackCalibration;
        if (!calibration)
            return noFeedbackScale();
        const M::Status qualified = checkCalibration(*calibration, target, call.nowUs);
        if (!qualified)
            return qualified;
        if (calibration->expiresUs < deadline)
            deadline = calibration->expiresUs;
    }
    const uint32_t next = native_.nextOperation();
    // Copy the policy before validation. The caller may have selected the previous read's options.
    const L::ReadOptions options = *inputs_.readOptions;
    const M::Status status = L::validateRead(L::ReadKind::STATE, target, next, call.nowUs,
                                              deadline, options, mask(selected));
    if (!status)
        return status;
    if (native_.beginOperation(deadline, call.nowUs) != next)
        return missing("owner refused read reservation");
    const M::Status prepared = L::prepareState(*inputs_.readStorage, target, next, call.nowUs,
                                               deadline, options, mask(selected));
    if (prepared) {
        read_ = inputs_.readStorage;
        if (calibration)
            readCalibration_ = *calibration;
        readAgeUs_ = inputs_.maximumReadAgeUs;
        readPending_ = withdrawRead_ = false;
    }
    return prepared;
}

void LichuanAxisProfile::service(uint64_t now) noexcept {
    if (now < native_.currentTimeUs())
        return;
    native_.service(now);
    if (!read_ || read_->state != M::ReadState::ACTIVE)
        return;
    if (readPending_) {
        M::CANOPEN::SdoCompletion terminal;
        if (!native_.settle(terminal))
            return;
        readPending_ = false;
        if (!L::advanceRead(*read_, terminal, now))
            L::advanceRead(*read_, M::ReadOutcome::INVALIDATED, now);
        if (read_->state != M::ReadState::ACTIVE)
            return;
    }
    L::ReadTarget current;
    if (withdrawRead_ || !native_.inCurrentOpen(read_->operation) || !native_.currentReadTarget(current) ||
        !M::sameBinding(current.channel.binding, read_->target.channel.binding) ||
        current.nodeGeneration != read_->target.nodeGeneration) {
        L::advanceRead(*read_, withdrawRead_ ? M::ReadOutcome::CANCELLED : M::ReadOutcome::INVALIDATED, now);
        return;
    }
    if (now >= read_->deadlineUs) {
        L::advanceRead(*read_, M::ReadOutcome::DEADLINE, now);
        return;
    }
    L::PreparedRead work;
    if (!L::nextRead(*read_, now, work) || !work.ready) {
        L::advanceRead(*read_, M::ReadOutcome::INVALIDATED, now);
        return;
    }
    const BusAdmission admitted = native_.admitPrepared(work.transfer, now);
    if (admitted == BusAdmission::ACCEPTED)
        readPending_ = true;
    else if (admitted != BusAdmission::RESULTS_FULL)
        L::advanceRead(*read_, M::ReadOutcome::INVALIDATED, now);
}

const LichuanFeedbackCalibration* LichuanAxisProfile::feedbackCalibration(uint32_t operationId) const noexcept {
    return read_ && read_->operation == operationId && read_->blockMask == mask(L::StateBlock::FEEDBACK)
               ? &readCalibration_ : nullptr;
}

M::Status LichuanAxisProfile::block(L::StateBlock selected, L::StateObservation& observation) const noexcept {
    L::ReadTarget current;
    if (!read_ || !native_.inCurrentOpen(read_->operation) || !native_.currentReadTarget(current))
        return missing("no read on a current native reservation");
    if (selected == L::StateBlock::STATUS && read_->operation <= native_.lastModeWriteOperation())
        return {M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ReadError::STATE),
                "mode observation predates a mode write"};
    return L::getStateBlock(*read_, selected, current, native_.currentTimeUs(), readAgeUs_, observation);
}

M::Status LichuanAxisProfile::inspect(Op op, M::AxisOperationResult& out) const noexcept {
    switch (op) {
    case Op::ENABLE:
        return project(native_.enableAction(), out);
    case Op::RELEASE:
        if (native_.clearAction().actionKind == M::ActionKind::RELEASE)
            return project(native_.clearAction(), out);
        break;
    case Op::SELECT_POSITION:
    case Op::SELECT_VELOCITY:
    case Op::SELECT_HOMING:
        if (native_.clearAction().actionKind == M::ActionKind::SELECT_MODE &&
            native_.clearAction().modeSelect.requestedModeRaw == modeByte(op))
            return project(native_.clearAction(), out);
        break;
    case Op::MOVE_ABSOLUTE:
    case Op::MOVE_RELATIVE:
    case Op::MOVE_ANGLE: {
        const L::MoveContext& move = native_.moveAction();
        const M::PositionRequest& request = move.parameters.target.requested;
        if (op == (request.wrapped ? Op::MOVE_ANGLE : request.relative ? Op::MOVE_RELATIVE : Op::MOVE_ABSOLUTE))
            return project(move, out);
        break;
    }
    case Op::VELOCITY: return project(native_.velocityAction(), out);
    case Op::HOME: return project(native_.homeAction(), out);
    case Op::READ_MODE:
    case Op::READ_FEEDBACK: {
        const L::StateBlock selected = op == Op::READ_FEEDBACK ? L::StateBlock::FEEDBACK : L::StateBlock::STATUS;
        if (!read_ || read_->blockMask != mask(selected))
            break;
        M::AxisOperationResult result;
        result.state = read_->state == M::ReadState::SUCCEEDED ? M::ActionState::SUCCEEDED
                       : read_->state == M::ReadState::ACTIVE ? M::ActionState::ACTIVE : M::ActionState::FAILED;
        result.operationId = read_->operation;
        result.outcome = readOutcome(read_->outcome);
        if (read_->state == M::ReadState::SUCCEEDED) {
            result.execution = M::ActionExecution::ACKNOWLEDGED;
            result.completion = M::ActionCompletion::OBSERVED;
        } else if (read_->outcome == M::ReadOutcome::PROTOCOL_REJECTED) {
            result.execution = M::ActionExecution::REJECTED;
        } else if (readPending_ || read_->cursor ||
                   (read_->evidencePresent && read_->evidence.transmissionPossible)) {
            result.execution = M::ActionExecution::UNKNOWN;
        }
        result.native.set(*read_);
        out = result;
        return M::Ok();
    }
    case Op::HALT:
    case Op::QUICK_STOP: {
        const L::StopKind kind = op == Op::HALT ? L::StopKind::HALT : L::StopKind::QUICK_STOP;
        const uint32_t id = stopIds_[static_cast<unsigned>(kind)];
        if (!native_.inCurrentOpen(id))
            break;
        const L::ActionContext& action = native_.stopAction(kind);
        const L::BestEffortStop& best = native_.bestEffort();
        const bool current = native_.stopRequestOperation() == id;
        if (native_.bestEffortRequestOperation() == id && best.state != M::ActionState::EMPTY) {
            M::AxisOperationResult result;
            result.operationId = id;
            result.state = current && native_.stopActive() ? M::ActionState::ACTIVE : best.state;
            result.outcome = current && native_.stopActive() ? M::ActionOutcome::NONE : best.outcome;
            result.execution = best.execution;
            result.native.set(best);
            out = result;
            return M::Ok();
        }
        if (action.operation == id) {
            if (native_.sequencedStopUsedFallback(kind))
                return missing("the fallback evidence for this sequenced stop was replaced");
            const M::Status status = project(action, out);
            if (status && current && native_.stopActive()) {
                out.state = M::ActionState::ACTIVE;
                out.outcome = M::ActionOutcome::NONE;
            }
            return status;
        }
        break;
    }
    }
    return missing("no retained native result for the selected operation");
}
} // namespace MotorControlCANOwner
