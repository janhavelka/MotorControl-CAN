// SPDX-License-Identifier: MIT
#include "CanRuntimeMotion.h"
#include "HeadlessJob.h"
#include <MotorControlCAN/profiles/lichuan_c/State.h>

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace O = MotorControlCANOwner;
namespace L = M::LICHUAN_C;
namespace {
M::Status refused(const char* reason) { return M::Status(M::Err::INVALID_CONFIG, 0, reason); }
bool finish(CanTerminal& out, CanOutcome outcome, M::Status status) {
    out.outcome = outcome;
    out.status = status;
    return true;
}
L::StopKind stopKind(const CanCommand& c) { return c.fast ? L::StopKind::QUICK_STOP : L::StopKind::HALT; }
M::VelocityRequest rpm(const CanCommand& c) {
    M::VelocityRequest speed;
    speed.configurationGeneration = c.binding.configurationGeneration;
    speed.value = M::Rational(c.speedRpm);
    speed.unit = M::VelocityUnit(M::PositionUnit::TURNS, M::TimeUnit::MINUTE);
    speed.frame = M::CoordinateFrame::MOTOR;
    return speed;
}
bool complete(const MotionResult& result) {
    return result.state == M::ActionState::SUCCEEDED || result.state == M::ActionState::FAILED;
}
bool checked(const MotionStopResult* stop) {
    return stop && stop->result.state == M::ActionState::SUCCEEDED && !stop->result.uncertain &&
           stop->result.completion == M::ActionCompletion::OBSERVED && stop->sequenced.present &&
           stop->sequenced.completion == M::ActionCompletion::OBSERVED;
}
}
CanRuntimeMotion::CanRuntimeMotion(ProbeConsole& console, CanBusOwner& owner, CanRuntimeDetail::IngressState& ingress,
                                   HeadlessJob& job) noexcept
    : console_(console), owner_(owner), ingress_(ingress), job_(job) { console_.runtime_ = this; }
CanExecutor CanRuntimeMotion::executor() noexcept {
    CanExecutor e;
    e.context = this;
    e.owner = &owner_;
    e.applicationContext = &job_;
    e.beforeDispatch = [](void* p, uint64_t now) { static_cast<HeadlessJob*>(p)->service(now); };
    e.start = [](void* p, const CanCommand& c, uint64_t now, CanTerminal& out) {
        return static_cast<CanRuntimeMotion*>(p)->start(c, now, out);
    };
    e.poll = [](void* p, const CanCommand& c, uint64_t now, CanTerminal& out) {
        return static_cast<CanRuntimeMotion*>(p)->poll(c, now, out);
    };
    e.cancel = [](void* p, const CanCommand& c, uint64_t now) { static_cast<CanRuntimeMotion*>(p)->cancel(c, now); };
    e.snapshot = [](void* p, uint64_t now, CanRuntimeStatus& out) { static_cast<CanRuntimeMotion*>(p)->snapshot(now, out); };
    return e;
}
ProbeMotion* CanRuntimeMotion::motion(unsigned channel) const noexcept {
    if (channel >= CAN_RUNTIME_AXES) return nullptr;
    if (console_.device_) {
        L::ReadTarget target;
        if (!console_.device_->target(channel, target)) return nullptr;
        return console_.motionForAxis(target.channel.binding.logicalAxisId);
    }
    return channel < ProbeConsole::MOTION_CAPACITY ? console_.motions_[channel].motion : nullptr;
}
CanRuntimeMotion::Active* CanRuntimeMotion::find(const CanIdentity& id) noexcept {
    for (auto& a : active_)
        if (a.id.token == id.token && a.id.source == id.source && a.id.requestId == id.requestId) return &a;
    return nullptr;
}
bool CanRuntimeMotion::jobActive() const noexcept {
    const auto state = job_.status().state;
    return state == JobState::RUNNING || state == JobState::STOPPING;
}
bool CanRuntimeMotion::pendingTyped() const noexcept {
    for (const auto& a : active_) if (a.id.token) return true;
    return false;
}
bool CanRuntimeMotion::start(const CanCommand& c, uint64_t now, CanTerminal& out) noexcept {
    if (c.kind == CanCommandKind::CONSOLE_LINE) return dispatchLine(c, now, out);
    Active* work = nullptr;
    for (auto& a : active_) if (!a.id.token) { work = &a; break; }
    if (!work) return finish(out, CanOutcome::REFUSED, refused("backend_results_full"));
    ProbeMotion* m = motion(c.channel);
    const bool axis = c.kind != CanCommandKind::GROUP_STOP && c.kind != CanCommandKind::RECOVER;
    if (axis && (!m || !m->current() || !M::sameBinding(c.binding, m->target().channel.binding) ||
                 (c.nodeGeneration && c.nodeGeneration != m->target().nodeGeneration)))
        return finish(out, CanOutcome::REFUSED, refused("axis_binding_changed"));
    char detail[80] = {};
    if (board_.check && board_.check(board_.context, c, nullptr, now, detail))
        return finish(out, CanOutcome::REFUSED, refused("board_prerequisite_refused"));
    M::Status status;
    switch (c.kind) {
    case CanCommandKind::MOVE_ABSOLUTE:
    case CanCommandKind::MOVE_RELATIVE: {
        M::MoveRequest request;
        request.position.configurationGeneration = c.binding.configurationGeneration;
        request.position.value = M::Rational(c.targetSteps);
        request.position.relative = c.kind == CanCommandKind::MOVE_RELATIVE;
        request.speed = rpm(c);
        // A caller can supply a complete profile at arming. On the bench TY supplies the evidence;
        // the two ordinary accel/decel commands name the operator's checked 6083/6084 values.
        const auto& intent = console_.motions_[console_.motionSlot(m)].intent;
        if (intent.rampUpKnown || intent.rampDownKnown || intent.accelerationKnown) {
            L::MoveProfile profile;
            if (!intent.rampDownKnown || (!intent.rampUpKnown && !intent.accelerationKnown)) {
                status = refused("both native ramp times must be configured");
                break;
            }
            profile.setup = intent.setup;
            profile.rampUpTimeMs = intent.rampUpMs;
            profile.rampDownTimeMs = intent.rampDownMs;
            if (intent.accelerationKnown)
                status = console_.moveRamp(1, intent.acceleration, request.speed, m->axisConfig(), profile);
            if (status) status = m->requestMove(request, profile, now, c.deadlineUs, c.noDeadline);
        } else status = m->requestMove(request, now, c.deadlineUs, c.noDeadline);
        break;
    }
    case CanCommandKind::VELOCITY: {
        M::FiniteVelocityRequest request;
        status = makeFiniteVelocity(rpm(c), c.durationMs, m->axisConfig(), request);
        if (status) status = m->requestVelocity(request, stopKind(c), now, c.deadlineUs);
        break;
    }
    case CanCommandKind::ENABLE: status = console_.requestAction(*m, MotionKind::ENABLE, 0, now, c.deadlineUs); break;
    case CanCommandKind::RELEASE: status = console_.requestAction(*m, MotionKind::RELEASE, 0, now, c.deadlineUs); break;
    case CanCommandKind::STOP: status = m->requestStop(stopKind(c), now, c.deadlineUs); break;
    case CanCommandKind::GROUP_STOP: {
        ProbeMotion* members[CAN_RUNTIME_AXES];
        unsigned count = 0;
        for (unsigned i = 0; i < CAN_RUNTIME_AXES; ++i)
            if (ProbeMotion* member = motion(i)) members[count++] = member;
        status = console_.groupStop_ ? console_.groupStop_->request(members, count, stopKind(c), now, GroupStopCause::REQUEST, c.deadlineUs)
                                     : refused("group_stop_not_attached");
        break;
    }
    case CanCommandKind::READ_STATE: {
        const uint8_t mask = uint8_t((1u << unsigned(L::StateBlock::MONITORS)) |
                                     (1u << unsigned(L::StateBlock::FEEDBACK)) | (1u << unsigned(L::StateBlock::INPUTS)));
        L::ReadOptions reads;
        if (console_.device_) reads = console_.device_->readOptions(L::ReadKind::STATE, false);
        M::TimingPolicy timing;
        if (owner_.timingConfigured(c.binding) && owner_.timing(c.binding, timing)) reads.responseTimeoutUs = timing.responseTimeoutUs;
        status = console_.app_.requestOrdinaryStateAt(m->target(), now, c.deadlineUs, reads, mask);
        break;
    }
    case CanCommandKind::RECOVER:
        status = owner_.recover(now, c.deadlineUs, work->recovery) ? M::Ok() : refused("recovery_refused");
        break;
    default: return finish(out, CanOutcome::REFUSED, refused("unsupported_runtime_command"));
    }
    if (!status) return finish(out, CanOutcome::REFUSED, status);
    work->id = c.id;
    if (c.kind == CanCommandKind::RECOVER) work->operation = work->recovery.generation;
    else if (c.kind == CanCommandKind::READ_STATE) work->operation = console_.app_.readContext().operation;
    else if (c.kind == CanCommandKind::GROUP_STOP) work->operation = console_.groupStop_->result().id;
    else if (c.kind == CanCommandKind::STOP) work->operation = m->stopResult(stopKind(c))->result.id;
    else work->operation = m->normalResult().id;
    if (board_.accepted) board_.accepted(board_.context, c, nullptr, now);
    return false;
}
bool CanRuntimeMotion::poll(const CanCommand& c, uint64_t now, CanTerminal& out) noexcept {
    if (c.kind == CanCommandKind::CONSOLE_LINE) return dispatchLine(c, now, out);
    Active* work = find(c.id);
    if (!work) return finish(out, CanOutcome::FAILED, refused("backend_identity_missing"));
    ProbeMotion* m = motion(c.channel);
    bool matched = false;
    bool ok = false;
    M::Status status;
    out.nativeOperation = work->operation;
    if (c.kind == CanCommandKind::RECOVER) {
        const auto* result = owner_.recoveryResult(work->recovery);
        if (!result) return false;
        matched = true;
        ok = result->outcome == O::RecoveryOutcome::RETIRED;
        if (!ok) status = refused("controller_recovery_failed");
        owner_.releaseRecovery(work->recovery);
    } else if (c.kind == CanCommandKind::GROUP_STOP) {
        auto* group = console_.groupStop_;
        if (group && group->result().id == work->operation) {
            group->service(now);
            const auto& result = group->result();
            if (result.state == M::ActionState::ACTIVE) return false;
            matched = true;
            ok = result.state == M::ActionState::SUCCEEDED;
            out.uncertain = result.uncertain;
            for (unsigned i = 0; i < CAN_RUNTIME_AXES; ++i) {
                for (unsigned n = 0; n < group->memberCount(); ++n) {
                    const auto* row = group->member(n);
                    if (row->motion != motion(i)) continue;
                    out.affectedMask |= uint8_t(1u << i);
                    if (row->accepted && checked(&row->stop)) out.checkedMask |= uint8_t(1u << i);
                    if (row->accepted && row->stop.result.uncertain) out.uncertainMask |= uint8_t(1u << i);
                }
            }
            group->release();
            if (!ok) status = refused("group_stop_unconfirmed");
        }
    } else if (c.kind == CanCommandKind::READ_STATE) {
        const auto& read = console_.app_.readContext();
        if (read.operation == work->operation && read.state != M::ReadState::EMPTY) {
            if (read.state == M::ReadState::ACTIVE && console_.app_.pendingRequest().owner)
                console_.app_.advanceRead(now);
            if (read.state == M::ReadState::ACTIVE) return false;
            matched = true;
            out.uncertain = read.uncertain;
            status = read.status;
            bool acceptedCorrelation = false;
            for (unsigned i = 0; i < read.count; ++i)
                acceptedCorrelation |= read.values[i].provenance.acceptedCorrelation;
            if (read.state == M::ReadState::SUCCEEDED && !read.invalidated && !read.uncertain && !acceptedCorrelation && m &&
                m->current() && M::sameBinding(read.target.channel.binding, c.binding)) {
                L::StateObservation obs;
                const bool monitorKnown = L::getStateBlock(read, L::StateBlock::MONITORS, m->target(), now, 0, obs).isOk();
                const bool running = (obs.monitor & L::MONITOR_RUNNING) != 0;
                const bool speedKnown = L::getStateBlock(read, L::StateBlock::FEEDBACK, m->target(), now, 0, obs).isOk();
                out.standstillKnown = monitorKnown && speedKnown;
                out.standstill = out.standstillKnown && !running && obs.actualVelocity == 0;
                out.inputKnown = L::getStateBlock(read, L::StateBlock::INPUTS, m->target(), now, 0, obs).isOk();
                if (out.inputKnown) out.inputs = obs.digitalInputs;
                ok = out.standstillKnown && out.inputKnown;
            }
            console_.app_.releaseRead();
        }
    } else if (m) {
        const bool stop = c.kind == CanCommandKind::STOP;
        const auto* stopped = stop ? m->stopResult(stopKind(c)) : nullptr;
        const auto* result = stopped ? &stopped->result : m->normalResult(work->operation);
        if (result && result->id == work->operation) {
            if (!complete(*result)) return false;
            matched = true;
            ok = result->state == M::ActionState::SUCCEEDED;
            out.nativeOperation = result->nativeOperation;
            out.nativeOutcome = result->outcome;
            out.execution = result->execution;
            out.completion = result->completion;
            out.abortKnown = result->abortKnown;
            out.abortCode = result->abortCode;
            out.uncertain = result->uncertain;
            out.checkedStandstill = checked(stopped);
            status = result->status;
            if (stop) m->releaseStop(stopKind(c));
            else m->releaseNormal(work->operation);
        }
    }
    *work = Active();
    if (!matched) {
        out.uncertain = true;
        return finish(out, CanOutcome::FAILED, refused("native_identity_replaced"));
    }
    return finish(out, ok ? CanOutcome::SUCCEEDED : out.nativeOutcome == M::ActionOutcome::CANCELLED ? CanOutcome::CANCELLED : CanOutcome::FAILED,
                  !ok && status.isOk() ? refused("operation_not_observed") : status);
}
void CanRuntimeMotion::cancel(const CanCommand& c, uint64_t now) noexcept {
    if (c.kind == CanCommandKind::CONSOLE_LINE) {
        // Console cancellations after admission are the explicit canonical cancel command.
        return;
    }
    const Active* work = find(c.id);
    if (!work) return;
    if (c.kind == CanCommandKind::READ_STATE && console_.app_.readContext().operation == work->operation) {
        console_.app_.cancelRead(now);
    } else if (c.kind == CanCommandKind::MOVE_ABSOLUTE || c.kind == CanCommandKind::MOVE_RELATIVE ||
               c.kind == CanCommandKind::ENABLE || c.kind == CanCommandKind::RELEASE) {
        ProbeMotion* m = motion(c.channel);
        if (m && m->retained() && m->normalResult().id == work->operation) m->cancelNormal(now);
    }
}
bool CanRuntimeMotion::acknowledgeStandstill(unsigned channel, const L::ReadContext& state, uint64_t age, uint64_t now) noexcept {
    ProbeMotion* m = motion(channel);
    if (!m || !m->current() || standstillGeneration_[channel] == UINT32_MAX) return false;
    auto* session = console_.app_.axis(m->target().channel.binding);
    if (!session || !session->acknowledgeStandstill(state, age, now)) return false;
    ++standstillGeneration_[channel];
    return true;
}
void CanRuntimeMotion::snapshot(uint64_t now, CanRuntimeStatus& out) noexcept {
    out.controllerReady = !owner_.resources().inhibited && (!ready_ || ready_(readyContext_));
    for (unsigned i = 0; i < CAN_RUNTIME_AXES; ++i) {
        auto& axis = out.axes[i];
        ProbeMotion* m = motion(i);
        L::ReadTarget target;
        if (console_.device_ && console_.device_->target(i, target)) axis.binding = target.channel.binding;
        else if (m) axis.binding = m->target().channel.binding;
        else continue;
        axis.nodeGeneration = console_.device_ ? target.nodeGeneration : (m ? m->target().nodeGeneration : 0);
        axis.configured = m && m->current();
        axis.fault = (m && (m->session().faultBlocked() || m->enableFaultHold().signal() != L::EnableFaultSignal::NONE)) ||
                     (board_.fault && board_.fault(board_.context, axis.binding));
        axis.motionInhibited = m && (m->session().moveFenced() || m->session().velocityNeedsStop() || m->session().homeNeedsStop());
        O::Health health;
        if (!owner_.health(axis.binding, health)) continue;
        if (!M::sameBinding(healthBindings_[i], axis.binding)) {
            healthBindings_[i] = axis.binding;
            lastMisses_[i] = 0;
            missKnown_[i] = false;
            standstillGeneration_[i] = 0;
        }
        axis.standstillGeneration = standstillGeneration_[i];
        axis.bootKnown = health.lastBootUpKnown;
        axis.bootUs = health.lastBootUpUs;
        axis.heartbeatKnown = health.lastHeartbeatKnown;
        axis.heartbeatUs = health.lastHeartbeatUs;
        axis.responseKnown = health.lastResponseKnown;
        axis.responseUs = health.lastResponseUs;
        if (health.totalMisses > lastMisses_[i]) {
            missKnown_[i] = true;
            lastMissUs_[i] = now;
        }
        lastMisses_[i] = health.totalMisses;
        axis.noResponseKnown = missKnown_[i];
        axis.noResponseUs = lastMissUs_[i];
    }
}
} // namespace MotorControlCANExample
