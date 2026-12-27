// SPDX-License-Identifier: MIT
#include "CanRuntimeMotion.h"
#include "HeadlessJob.h"
#include "SupervisorRecovery.h"
#include "SupervisedTransfer.h"
#include <cstring>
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
constexpr uint8_t ALARM_BLOCKS = uint8_t((1u << unsigned(L::StateBlock::MONITORS)) |
    (1u << unsigned(L::StateBlock::STATUS)) | (1u << unsigned(L::StateBlock::FEEDBACK)) |
    (1u << unsigned(L::StateBlock::ERRORS)) | (1u << unsigned(L::StateBlock::ERROR_HISTORY)));
bool alarmReport(const L::ReadContext& read, const ProbeMotion& motion) {
    return read.source == L::ReadSource::SDO && read.state == M::ReadState::SUCCEEDED && !read.invalidated &&
           !read.uncertain && (read.blockMask & ALARM_BLOCKS) == ALARM_BLOCKS &&
           read.target.nodeGeneration == motion.target().nodeGeneration &&
           M::sameBinding(read.target.channel.binding, motion.target().channel.binding);
}
const M::CANOPEN::NodeSnapshot* currentEmergency(const M::CANOPEN::SdoClient* services, uint8_t lane,
                                               const L::ReadTarget& target) {
    const auto* node = services ? services->node(lane) : nullptr;
    if (!node || !node->emcyTime.present || node->emcyTime.generation != target.nodeGeneration ||
        !M::sameBinding(node->route.binding, target.channel.binding))
        return nullptr;
    return node;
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
    e.supervise = [](void* p, O::CanBusOwner*, const CanRuntimeStatus& status,
                     const CanTerminal* terminals, unsigned count, uint64_t now) {
        auto& self = *static_cast<CanRuntimeMotion*>(p);
        self.superviseStartup(status, terminals, count, now);
        self.superviseRepair(status, terminals, count, now);
    };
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
bool CanRuntimeMotion::boundTarget(unsigned channel, L::ReadTarget& target) const noexcept {
    if (console_.device_) return console_.device_->target(channel, target);
    const auto* attachment = motion(channel);
    if (!attachment) return false;
    target = attachment->target();
    return true;
}
bool CanRuntimeMotion::jobActive() const noexcept {
    const auto state = job_.status().state;
    return state == JobState::RUNNING || state == JobState::STOPPING;
}
bool CanRuntimeMotion::pendingTyped() const noexcept {
    for (const auto& a : active_) if (a.id.token) return true;
    return false;
}
bool CanRuntimeMotion::idle() const noexcept {
    if (pendingConsole() || pendingTyped() || jobActive()) return false;
    for (const auto& line : lines_) if (line.id.token) return false;
    for (const auto& stop : rebootStops_) if (stop.token) return false;
    for (const auto& stop : inputStops_) if (stop.token) return false;
    // Any other producer's queued command or untaken result would be dispatched or reported through this
    // executor's callbacks, so it counts as this executor's work too.
    const CanRuntimeStats stats = canRuntimeStats(ingress_);
    if (stats.command.depth || stats.results.depth) return false;
    for (unsigned lane = 0; transfers_ && lane < CAN_RUNTIME_AXES; ++lane)
        if (transfers_[lane].busy()) return false;
    if (!repair_) return true;
    for (unsigned lane = 0; lane < CAN_RUNTIME_AXES; ++lane) {
        const SupervisorRepairSlot* slot = repair_->status(lane);
        if (slot && slot->stage != RepairStage::IDLE) return false;
    }
    // A scheduled restart would be submitted, dispatched and taken through this executor's callbacks. An open
    // episode that only an explicit recovery can retire (schedule disabled, boot budget spent) is not work here:
    // it stays shown as the episode, and a reopened executor inherits it (2026-12-11, backlog S59).
    return !repair_->restartOwed();
}
bool CanRuntimeMotion::detachConsole() noexcept {
    if (!idle()) return false;
    // The supervisor's interpretation callback borrows this object; the console's runtime_ pointer is the
    // console's only way back here. Nothing else outside the executor copies refers to it.
    if (nodePolicy_) nodePolicy_->onInterpretationChanged(nullptr, nullptr);
    if (console_.runtime_ == this) console_.runtime_ = nullptr;
    return true;
}
bool CanRuntimeMotion::alarmReportNamed(unsigned lane, uint64_t now, uint64_t age, uint64_t incident) const noexcept {
    const auto* m = motion(lane);
    if (!m || !m->current()) return false;
    const auto* named = m->namedAlarmReport();
    const auto& report = named ? *named : console_.app_.readContext();
    return report.startedUs >= incident && report.startedUs <= now && now-report.startedUs <= age && alarmReport(report,*m);
}
void CanRuntimeMotion::releaseIncidentRead(const M::Binding& binding, uint32_t operation) noexcept {
    const auto& read = console_.app_.readContext();
    if (operation && read.operation == operation && M::sameBinding(read.target.channel.binding,binding)) console_.app_.releaseRead();
}
bool CanRuntimeMotion::holdsMotion(const ProbeMotion& motion) const noexcept {
    for (const auto& work : active_)
        if (work.id.token && work.motion == &motion) return true;
    return false;
}
M::Status CanRuntimeMotion::requestGroup(L::StopKind kind, uint64_t now, uint64_t deadline) noexcept {
    if (!console_.groupStop_) return refused("group_stop_not_attached");
    ProbeMotion* members[CAN_RUNTIME_AXES];
    uint32_t axisIds[CAN_RUNTIME_AXES];
    unsigned count = 0;
    // The reserved group owns its frozen destinations through settlement. Preserve a refused
    // row when a destination has changed while still issuing every unaffected axis's stop.
    for (unsigned lane = 0; lane < CAN_RUNTIME_AXES; ++lane) {
        const M::Binding& binding = ingress_.groupBindings[lane];
        if (!binding.logicalAxisId) continue;
        ProbeMotion* member = motion(lane);
        const bool current = member && member->current() && M::sameBinding(member->target().channel.binding, binding) &&
                             member->target().nodeGeneration == ingress_.groupNodes[lane];
        members[count] = current && !canAxisAny(ingress_.groupSuperseded & canAxisBit(lane)) ? member : nullptr;
        axisIds[count++] = binding.logicalAxisId;
    }
    return console_.groupStop_->request(members, count, kind, now, GroupStopCause::REQUEST, deadline, axisIds);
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
    const SupervisorRepairSlot* repair = nullptr;
    if (c.id.source == CanSource::SELF_REPAIR) {
        if (c.kind == CanCommandKind::RECOVER) {
            if (!repair_ || !repair_->ownsRestart(c.id) || canRuntimeStopPending(ingress_))
                return finish(out, CanOutcome::REFUSED, refused("restart_identity_changed"));
        } else {
            const auto stage = c.kind == CanCommandKind::CLEAR_ALARM ? RepairStage::CLEAR :
                               c.kind == CanCommandKind::READ_STATE ? RepairStage::READ : RepairStage::STOP;
            if (repair_) repair = repair_->guard(c, stage, now);
            if (!repair && repair_ && c.kind == CanCommandKind::READ_STATE)
                repair = repair_->guard(c, RepairStage::INCIDENT, now);
            if (!repair && repair_ && c.kind == CanCommandKind::STOP)
                repair = repair_->guard(c, RepairStage::REPEAT, now);
            if (!repair || (stage == RepairStage::STOP && (c.kind != CanCommandKind::STOP || !c.fast)))
                return finish(out, CanOutcome::REFUSED, refused("repair_generation_or_work_changed"));
            if (stage != RepairStage::STOP && (!m || m->session().busy() ||
                !owner_.nodeRepairIdle(c.channel, m->session().sequence())))
                return finish(out, CanOutcome::REFUSED, refused("repair_native_work_in_flight"));
        }
    }
    if (!console_.startupAllowsDispatch(c, nullptr))
        return finish(out, CanOutcome::REFUSED, refused("startup_check_required"));
    if (board_.check) {
        const char* blocked = board_.check(board_.context, c, nullptr, now, out.guardUs);
        if (blocked)
            return finish(out, CanOutcome::REFUSED, refused(blocked));
    }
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
                status = console_.moveRamp(1, intent.acceleration, request.speed, m->axisConfig(), profile,
                                           console_.ramp_, console_.rampField_);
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
    case CanCommandKind::CLEAR_ALARM: {
        // A stored 603F can outlive its alarm. A conflicting EMCY vetoes the reviewed
        // FF05 attempt. Agreement alone cannot identify the cause or permit a reset.
        const auto* node = currentEmergency(repairServices_, c.channel, m->target());
        if (!repair) status = refused("explicit_repair_identity_required");
        else if (node && node->emcy.errorCode && node->emcy.errorCode != 0xff05)
            status = refused("alarm_emcy_conflict");
        else if (repair->incidentRead || !m->clearReportNamed()) {
            const auto& read = console_.app_.readContext();
            if (!alarmReport(read,*m) || (repair->incidentRead && read.operation != repair->incidentRead))
                status = refused("reviewed_alarm_report_changed");
            else status = m->requestPolicyAlarmClear(read,now,c.deadlineUs,repair->ageUs,repair->faultSinceUs);
        } else status = m->requestPolicyAlarmClear(now,c.deadlineUs,repair->ageUs,repair->faultSinceUs);
        break;
    }
    case CanCommandKind::STOP:
        if (repair) {
            const bool repeat = repair->stage == RepairStage::REPEAT && repair->stopCount >= 2;
            status = m->requestPolicyQuickStop(now,c.deadlineUs,repeat ? repair->stops[repair->stopCount-2].nativeOperation : 0);
        } else status = m->requestStop(stopKind(c), now, c.deadlineUs);
        break;
    case CanCommandKind::GROUP_STOP: status = requestGroup(stopKind(c), now, c.deadlineUs); break;
    case CanCommandKind::READ_STATE: {
        const uint8_t mask = uint8_t((1u << unsigned(L::StateBlock::MONITORS)) |
                                     (1u << unsigned(L::StateBlock::FEEDBACK)));
        L::ReadOptions reads;
        if (console_.device_) reads = console_.device_->readOptions(L::ReadKind::STATE, false);
        M::TimingPolicy timing;
        if (owner_.timingConfigured(c.binding) && owner_.timing(c.binding, timing)) reads.responseTimeoutUs = timing.responseTimeoutUs;
        if (repair && repair->stage == RepairStage::INCIDENT) {
            // Same finite, explicit reviewed alarm acquisition as BenchRoute's ALARM_STATE.
            // Selection stays unchanged. Fault/history are class N and receive no repeat permission.
            const auto* selected = console_.app_.selected();
            status = selected && selected->nodeGeneration == c.nodeGeneration && M::sameBinding(selected->channel.binding,c.binding) &&
                     console_.app_.requestState(now,c.deadlineUs,reads,ALARM_BLOCKS) ? M::Ok() : refused("selected_alarm_acquisition_unavailable");
        } else status = console_.app_.requestOrdinaryStateAt(m->target(), now, c.deadlineUs, reads, mask);
        break;
    }
    case CanCommandKind::RECOVER:
        status = owner_.recover(now, c.deadlineUs, work->recovery) ? M::Ok() : refused("recovery_refused");
        break;
    default: return finish(out, CanOutcome::REFUSED, refused("unsupported_runtime_command"));
    }
    if (!status) {
        if (m) {
            MotionKind kind = MotionKind::NONE;
            if (c.kind == CanCommandKind::MOVE_ABSOLUTE || c.kind == CanCommandKind::MOVE_RELATIVE)
                kind = MotionKind::MOVE;
            else if (c.kind == CanCommandKind::VELOCITY) kind = MotionKind::VELOCITY;
            else if (c.kind == CanCommandKind::STOP) kind = MotionKind::STOP_NORMAL;
            m->refusedAgeGuard(status, kind, false, out.guardUs);
        }
        return finish(out, CanOutcome::REFUSED, status);
    }
    work->id = c.id;
    work->motion = axis ? m : nullptr;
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
    ProbeMotion* m = work->motion;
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
                    if (row->logicalAxisId != ingress_.groupBindings[i].logicalAxisId) continue;
                    out.affectedMask |= canAxisBit(i);
                    if (row->accepted && checked(&row->stop)) out.checkedMask |= canAxisBit(i);
                    if (row->accepted && row->stop.result.uncertain) out.uncertainMask |= canAxisBit(i);
                }
            }
            if (c.id.source == CanSource::BOARD_IO)
                for (unsigned n = 0; n < group->memberCount(); ++n)
                    if (group->member(n)->accepted) recordInputAttempt(c, group->member(n)->stop);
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
            const bool refusedLocally = console_.app_.readRefusal(out.readRefusal);
            out.abortKnown = !refusedLocally && read.evidencePresent && read.evidence.abortValid;
            if (out.abortKnown) out.abortCode = read.evidence.abortCode;
            status = read.status;
            const bool incident = c.id.source == CanSource::SELF_REPAIR && repair_ &&
                                  repair_->guard(c,RepairStage::INCIDENT,now);
            bool acceptedCorrelation = false;
            for (unsigned i = 0; i < read.count; ++i)
                acceptedCorrelation |= read.values[i].provenance.acceptedCorrelation;
            if (read.state == M::ReadState::SUCCEEDED && !read.invalidated && !read.uncertain && !acceptedCorrelation && m &&
                m->current() && M::sameBinding(read.target.channel.binding, c.binding)) {
                L::StateObservation obs;
                const bool monitorKnown = L::getStateBlock(read, L::StateBlock::MONITORS, m->target(), now, 0, obs).isOk();
                const bool running = (obs.monitor & L::MONITOR_RUNNING) != 0;
                out.inputKnown = monitorKnown;
                if (monitorKnown) {
                    out.inputs = obs.logicalInputs;
                    out.knownInputsMask = (1u << L::STOP_INPUT_TERMINALS) - 1u;
                }
                const bool speedKnown = L::getStateBlock(read, L::StateBlock::FEEDBACK, m->target(), now, 0, obs).isOk();
                out.standstillKnown = monitorKnown && speedKnown;
                out.standstill = out.standstillKnown && !running && obs.actualVelocity == 0;
                ok = out.standstillKnown;
                if (incident) ok = alarmReport(read,*m);
                else if (c.id.source == CanSource::SELF_REPAIR) {
                    const auto* r = repair_ ? repair_->guard(c, RepairStage::READ, now) : nullptr;
                    ok = r && r->afterUs != UINT64_MAX && read.startedUs > r->afterUs && out.standstill &&
                         acknowledgeAt(c.channel, read, r->ageUs, now, r->afterUs + 1, c.id);
                    if (!ok) status = refused("standstill_generation_age_or_work_changed");
                }
            }
            if (!incident || !ok) console_.app_.releaseRead();
        }
    } else if (m) {
        const bool stop = c.kind == CanCommandKind::STOP;
        const auto* stopped = stop ? m->stopResult(stopKind(c)) : nullptr;
        const auto* result = stopped ? &stopped->result : m->normalResult(work->operation);
        if (result && result->id == work->operation) {
            if (stopped && c.id.source == CanSource::BOARD_IO)
                recordInputAttempt(c, *stopped);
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
        ProbeMotion* m = work->motion;
        if (m && m->retained() && m->normalResult().id == work->operation) m->cancelNormal(now);
    }
}
bool CanRuntimeMotion::acknowledgeStandstill(unsigned channel, const L::ReadContext& state, uint64_t age,
                                            uint64_t now, uint64_t earliest) noexcept {
    return acknowledgeAt(channel, state, age, now, earliest, CanIdentity());
}
bool CanRuntimeMotion::acknowledgeAt(unsigned channel, const L::ReadContext& state, uint64_t age, uint64_t now,
                                    uint64_t earliest, const CanIdentity& current) noexcept {
    if (state.count > L::READ_FIELDS) return false;
    for (unsigned i = 0; i < state.count; ++i)
        if (state.values[i].provenance.acceptedCorrelation) return false;
    ProbeMotion* m = motion(channel);
    if (!m || !m->current() || standstillGeneration_[channel] == UINT32_MAX ||
        canRuntimeLaneInFlight(ingress_, channel, current) || !owner_.nodeRepairIdle(uint8_t(channel), m->session().sequence())) return false;
    const auto a = canRuntimeAxisStatus(ingress_, channel);
    if (!a.configured || a.inhibitGeneration == UINT32_MAX || a.uncertaintyGeneration == UINT32_MAX ||
        !M::sameBinding(a.binding, m->target().channel.binding) || a.nodeGeneration != m->target().nodeGeneration) return false;
    if (a.motionInhibited && earliest <= a.inhibitedUs) {
        if (a.inhibitedUs == UINT64_MAX) return false;
        earliest = a.inhibitedUs + 1;
    }
    auto* session = console_.app_.axis(m->target().channel.binding);
    if (!session || !session->acknowledgeStandstill(state, age, now, earliest)) return false;
    ++standstillGeneration_[channel];
    return true;
}
void CanRuntimeMotion::superviseStartup(const CanRuntimeStatus& status, const CanTerminal* terminals,
                                        unsigned count, uint64_t now) noexcept {
    collectInputStops(now);
    console_.observeApplication(status, terminals, count, now);
    if (console_.eventLog_) {
        for (unsigned i = 0; i < count; ++i) {
            const auto* line = findLine(terminals[i].id);
            if (line && terminals[i].kind == CanCommandKind::CONSOLE_LINE &&
                (!std::strcmp(line->name, "stop") || !std::strcmp(line->name, "stopline")))
                console_.eventLog_->append(ApplicationEventKind::STOP, now, terminals[i].channel, unsigned(terminals[i].outcome));
        }
    }
    for (unsigned i = 0; i < CAN_RUNTIME_AXES; ++i) {
        CanTerminal result;
        if (rebootStops_[i].token && canRuntimeTake(ingress_, rebootStops_[i], result))
            rebootStops_[i] = CanIdentity();
    }
    if (!console_.startupEngaged_) return;
    const uint8_t mask = console_.startup_->takeStopOthersMask();
    for (unsigned i = 0; i < AXIS_SETTINGS_CAPACITY; ++i) {
        if (!(mask & (1u << i)) || rebootStops_[i].token) continue;
        CanCommand stop;
        stop.kind = CanCommandKind::STOP;
        stop.id.source = CanSource::SUPERVISOR;
        stop.id.requestId = rebootRequest_ == UINT32_MAX ? 0 : ++rebootRequest_;
        stop.channel = uint8_t(i);
        stop.binding = status.axes[i].binding;
        stop.nodeGeneration = status.axes[i].nodeGeneration;
        stop.fast = true;
        stop.deadlineUs = now <= uint64_t(INT64_MAX) - 10000000 ? now + 10000000 : uint64_t(INT64_MAX);
        const auto admission = canRuntimeSubmit(ingress_, stop, now, rebootStops_[i]);
        if (console_.eventLog_ && admission != CanAdmission::ACCEPTED)
            console_.eventLog_->append(ApplicationEventKind::STOP, now, uint8_t(i), unsigned(admission));
    }
}
void CanRuntimeMotion::snapshot(uint64_t, CanRuntimeStatus& out) noexcept {
    out.controllerReady = !owner_.resources().inhibited && (!ready_ || ready_(readyContext_));
    for (unsigned i = 0; i < CAN_RUNTIME_AXES; ++i) {
        auto& axis = out.axes[i];
        ProbeMotion* m = motion(i);
        L::ReadTarget target;
        if (!boundTarget(i, target)) continue;
        axis.binding = target.channel.binding;
        axis.nodeGeneration = target.nodeGeneration;
        axis.configured = m && m->current() && (!console_.nodes_ || console_.nodes_->controlled(i));
        axis.fault = (m && (m->session().faultBlocked() || m->enableFaultHold().signal() != L::EnableFaultSignal::NONE)) ||
                     (board_.fault && board_.fault(board_.context, axis.binding));
        const auto* network = currentEmergency(repairServices_, uint8_t(i), target);
        if (network && network->emcy.errorCode) {
            axis.fault = true;
            axis.faultGeneration = network->emcyCount;
        }
        axis.motionInhibited = m && (m->session().moveFenced() || m->session().velocityNeedsStop() || m->session().homeNeedsStop());
        O::Health health;
        if (!owner_.health(axis.binding, health)) continue;
        if (!M::sameBinding(healthBindings_[i], axis.binding)) {
            healthBindings_[i] = axis.binding;
            standstillGeneration_[i] = 0;
        }
        axis.standstillGeneration = standstillGeneration_[i];
        axis.bootKnown = health.lastBootUpKnown;
        axis.bootUs = health.lastBootUpUs;
        axis.heartbeatKnown = health.lastHeartbeatKnown;
        axis.heartbeatUs = health.lastHeartbeatUs;
        axis.responseKnown = health.lastResponseKnown && health.lastResponseBoundaryMet;
        axis.responseUs = health.lastResponseUs;
        axis.noResponseGeneration = health.noResponseGeneration;
        axis.noResponseKnown = health.noResponseGeneration != 0;
        axis.noResponseUs = health.lastNoResponseUs;
    }
}
} // namespace MotorControlCANExample
