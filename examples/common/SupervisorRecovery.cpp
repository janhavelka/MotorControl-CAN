// SPDX-License-Identifier: MIT
#include "SupervisorRecovery.h"
#include "CanRuntimeMotion.h"

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace {
uint64_t later(uint64_t now, uint64_t delay) {
    return UINT64_MAX - now < delay ? UINT64_MAX : now + delay;
}
uint32_t doubled(uint32_t value, uint32_t cap) {
    return value > cap / 2 ? cap : value * 2;
}
bool same(const CanIdentity& a, const CanIdentity& b) {
    return a.token && a.token == b.token && a.source == b.source && a.requestId == b.requestId;
}
bool current(const SupervisorRepairSlot& r, const CanAxisStatus& a) {
    return a.configured && a.nodeGeneration && r.node == a.nodeGeneration && M::sameBinding(r.binding, a.binding);
}
bool unchanged(const SupervisorRepairSlot& r, const CanAxisStatus& a) {
    return current(r, a) && r.uncertainty == a.uncertaintyGeneration && r.inhibit == a.inhibitGeneration &&
           r.fault == a.faultGeneration && r.inhibit != UINT32_MAX && r.uncertainty != UINT32_MAX && r.fault != UINT32_MAX;
}
void capture(SupervisorRepairSlot& r, const CanAxisStatus& a) {
    r.binding = a.binding;
    r.node = a.nodeGeneration;
    r.uncertainty = a.uncertaintyGeneration;
    r.inhibit = a.inhibitGeneration;
    r.fault = a.faultGeneration;
    r.afterUs = a.inhibitedUs;
}
void finish(RepairAttempt& a, const CanTerminal& t) {
    a.id = t.id;
    a.nativeOperation = t.nativeOperation;
    a.outcome = t.outcome;
    a.uncertain = t.uncertain;
}
bool stopMayRepeat(const CanTerminal& t) {
    return t.axisStop && t.fast && !t.checkedStandstill && t.nativeOperation &&
           (t.outcome == CanOutcome::FAILED || t.uncertain) && t.outcome != CanOutcome::CANCELLED;
}
void nextAfterStop(SupervisorRepairSlot& r, const NodePolicy& policy, const CanTerminal& t,
                   const CanAxisStatus& axis, uint64_t now, uint32_t readBudget) {
    r.handledInhibit = axis.inhibitGeneration;
    capture(r, axis);
    if (r.stopCount && r.stopCount < 4 && r.stopCount <= policy.quickStopRepeats && stopMayRepeat(t) && now < r.deadlineUs) {
        r.stage = RepairStage::REPEAT;
        const uint64_t delay = uint64_t(policy.retryBackoffUs) << (r.stopCount - 1);
        r.dueUs = later(now, delay);
    } else {
        r.stage = r.reconcile ? RepairStage::READ : RepairStage::IDLE;
        if (r.stage == RepairStage::READ) {
            r.afterUs = now;
            r.dueUs = later(now, 1);
            r.deadlineUs = later(now, readBudget);
        }
    }
}
void ageWindow(uint32_t& attempts, uint64_t since, uint32_t duration, uint64_t now) {
    if (attempts && now >= since && now - since >= duration) attempts = 0;
}
}
SupervisorRecovery::SupervisorRecovery(MotorControlCANOwner::CanBusOwner& owner, CanRuntimeDetail::IngressState& ingress,
                                       SupervisorRepairSlot* slots, unsigned count) noexcept
    : owner_(owner), ingress_(ingress), slots_(slots), count_(slots ? (count < CAN_RUNTIME_AXES ? count : CAN_RUNTIME_AXES) : 0) {}
const SupervisorRepairSlot* SupervisorRecovery::status(unsigned lane) const noexcept {
    return lane < count_ ? slots_ + lane : nullptr;
}
bool SupervisorRecovery::ownsRestart(const CanIdentity& id) const noexcept {
    const auto causes = owner_.pendingRecoveryCauses();
    return same(id,restart_) && (installFailed_ || causes.busOff || causes.receiveLost || causes.txExpired);
}
bool SupervisorRecovery::restartOwed() const noexcept {
    if (restart_.token) return true;
    // Mirrors serviceController's lasting refusals. Every other gate there only delays the next attempt.
    const auto causes = owner_.pendingRecoveryCauses();
    const bool cause = controller_.episode || installFailed_ || causes.busOff || causes.receiveLost || causes.txExpired;
    return cause && schedule_.enabled && controller_.attemptsBoot < schedule_.attemptsPerBoot;
}
bool SupervisorRecovery::configure(const RecoverySchedule& p, uint64_t now) noexcept {
    if (!p.minimumIntervalUs || p.maximumBackoffUs < p.minimumIntervalUs || !p.windowUs ||
        !p.attemptsPerWindow || !p.attemptsPerBoot || !p.operationBudgetUs || restart_.token || owner_.recoveryActive())
        return false;
    schedule_ = p;
    controller_.backoffUs = p.minimumIntervalUs;
    controller_.dueUs = later(now, p.minimumIntervalUs);
    return true;
}
CanAdmission SupervisorRecovery::submit(CanCommand& cmd, uint64_t now, CanIdentity& id) noexcept {
    if (nextId_ == UINT32_MAX) return CanAdmission::IDS_EXHAUSTED;
    cmd.id.source = CanSource::SELF_REPAIR;
    cmd.id.requestId = nextId_ + 1;
    const auto admission = canRuntimeSubmit(ingress_, cmd, now, id);
    if (admission == CanAdmission::ACCEPTED) ++nextId_;
    return admission;
}
void SupervisorRecovery::serviceController(bool failedInstall, uint64_t now) noexcept {
    auto& s = controller_;
    installFailed_ = failedInstall;
    const auto& stats = owner_.stats();
    if (!restart_.token && stats.recoveriesStarted > observedStarts_) {
        const uint64_t due = later(stats.lastRecoveryStartedUs,schedule_.minimumIntervalUs);
        if (s.dueUs < due) s.dueUs = due;
    }
    if (!restart_.token && stats.recoveriesFailed > observedFailures_) {
        const auto previous = s.backoffUs ? s.backoffUs : schedule_.minimumIntervalUs;
        s.backoffUs = doubled(previous,schedule_.maximumBackoffUs);
        s.dueUs = later(stats.lastRecoveryFailedUs,s.backoffUs);
    }
    observedStarts_ = stats.recoveriesStarted;
    observedFailures_ = stats.recoveriesFailed;
    ageWindow(s.attemptsWindow, s.windowStartedUs, schedule_.windowUs, now);
    if (restart_.token) {
        CanTerminal t;
        if (!canRuntimeTake(ingress_, restart_, t)) return;
        finish(s.last, t);
        restart_ = CanIdentity();
        if (t.outcome == CanOutcome::SUCCEEDED) {
            s.episode = false;
            s.backoffUs = schedule_.minimumIntervalUs;
        } else s.backoffUs = doubled(s.backoffUs, schedule_.maximumBackoffUs);
        s.dueUs = later(now, s.backoffUs);
    }
    if (owner_.recoveryActive()) return; // Includes an explicit operator recovery.
    const auto causes = owner_.pendingRecoveryCauses();
    if (!(failedInstall || causes.busOff || causes.receiveLost || causes.txExpired)) {
        s.episode = false;
        return;
    }
    if (!s.episode) {
        s.episode = true;
        s.backoffUs = schedule_.minimumIntervalUs;
        s.dueUs = later(now, s.backoffUs);
    }
    if (!schedule_.enabled || now < s.dueUs || canRuntimeStopPending(ingress_) || s.attemptsWindow >= schedule_.attemptsPerWindow ||
        s.attemptsBoot >= schedule_.attemptsPerBoot) return;
    CanCommand c;
    c.kind = CanCommandKind::RECOVER;
    c.deadlineUs = later(now, schedule_.operationBudgetUs);
    // Both operator and scheduled requests use the same reserved ingress slot. A held
    // operator result is never taken here and cannot be displaced by a scheduled attempt.
    s.dueUs = later(now, schedule_.minimumIntervalUs);
    if (submit(c, now, restart_) != CanAdmission::ACCEPTED) return;
    s.last = RepairAttempt();
    s.last.id = restart_;
    if (!s.attemptsWindow) s.windowStartedUs = now;
    ++s.attemptsWindow;
    ++s.attemptsBoot;
}
bool SupervisorRecovery::requestReconcile(unsigned lane, const NodeSupervisor& nodes, uint64_t now, const CanIdentity& caller) noexcept {
    const auto* p = nodes.policy(lane);
    if (lane >= count_ || !p || !p->enabled || nodes.unavailable(lane) || !nodes.status(lane) ||
        nodes.status(lane)->notObserved || owner_.resources().interfaceState != MotorControlCANOwner::InterfaceState::AVAILABLE) return false;
    auto& r = slots_[lane];
    const auto a = canRuntimeAxisStatus(ingress_, lane);
    if (r.stage != RepairStage::IDLE || canRuntimeLaneInFlight(ingress_,lane,caller) || !a.configured || !a.nodeGeneration || !a.motionInhibited ||
        a.inhibitGeneration == UINT32_MAX || a.uncertaintyGeneration == UINT32_MAX || a.faultGeneration == UINT32_MAX)
        return false;
    capture(r, a);
    r.handledInhibit = a.inhibitGeneration;
    r.ageUs = p->standstillAgeUs;
    r.deadlineUs = later(now, schedule_.operationBudgetUs);
    r.dueUs = now;
    r.stage = RepairStage::READ;
    return true;
}
const SupervisorRepairSlot* SupervisorRecovery::guard(const CanCommand& c, RepairStage expected, uint64_t now) noexcept {
    if (c.channel >= count_) return nullptr;
    const auto& r = slots_[c.channel];
    if (!same(c.id, r.pending) || r.stage != expected || now >= r.deadlineUs) return nullptr;
    const auto a = canRuntimeAxisStatus(ingress_, c.channel);
    if (!unchanged(r, a) || !M::sameBinding(c.binding, a.binding) || c.nodeGeneration != a.nodeGeneration) return nullptr;
    if ((expected == RepairStage::READ || expected == RepairStage::CLEAR || expected == RepairStage::INCIDENT) &&
        canRuntimeLaneInFlight(ingress_, c.channel, c.id)) return nullptr;
    return &r;
}
bool SupervisorRecovery::requestIncident(unsigned lane, const NodeSupervisor& nodes, uint64_t now, const CanIdentity& caller) noexcept {
    const auto* p = nodes.policy(lane);
    const auto* n = nodes.status(lane);
    if (lane >= count_ || !p || !n || !p->enabled || !p->automaticFaultClear || !n->configured || n->monitorOnly ||
        n->notObserved || nodes.unavailable(lane) || canRuntimeLaneInFlight(ingress_,lane,caller)) return false;
    auto& r = slots_[lane];
    const auto a = canRuntimeAxisStatus(ingress_,lane);
    if (r.stage != RepairStage::IDLE || r.incidentRead || !a.configured || !a.nodeGeneration || !a.fault || a.motionInhibited ||
        !a.faultGeneration || a.faultGeneration == UINT32_MAX || r.handledFault == a.faultGeneration ||
        r.clearsBoot >= p->faultClearPerBoot || r.clearsWindow >= p->faultClearPerWindow) return false;
    capture(r,a);
    r.stage = RepairStage::INCIDENT;
    r.dueUs = now;
    r.deadlineUs = later(now,schedule_.operationBudgetUs);
    r.ageUs = p->standstillAgeUs;
    return true;
}
void SupervisorRecovery::serviceLane(unsigned lane, const CanAxisStatus& a, const NodePolicy& p, const NodeStatus& n,
                                     const CanTerminal* terminals, unsigned count, uint64_t now, CanRuntimeMotion& backend) noexcept {
    auto& r = slots_[lane];
    ageWindow(r.clearsWindow, r.clearWindowUs, p.faultClearWindowUs, now);
    r.clearEvidenceNeeded = false;
    if (r.pending.token) {
        CanTerminal t;
        if (!canRuntimeTake(ingress_, r.pending, t)) return;
        r.pending = CanIdentity();
        finish(r.last, t);
        r.lastStatus = t.status;
        const auto settled = r.stage;
        const bool stop = settled == RepairStage::STOP || settled == RepairStage::REPEAT;
        if (stop && r.stopCount) r.stops[r.stopCount - 1] = r.last;
        r.stage = RepairStage::IDLE;
        // A stop's own unchecked result can advance the inhibit and uncertainty once.
        // Capture those new watermarks only when no other uncovered incident intervened.
        if (stop && current(r, a) && a.faultGeneration == r.fault &&
            uint64_t(a.inhibitGeneration) <= uint64_t(r.inhibit) + !t.checkedStandstill &&
            uint64_t(a.uncertaintyGeneration) <= uint64_t(r.uncertainty) + t.uncertain)
            nextAfterStop(r, p, t, a, now, schedule_.operationBudgetUs);
        if (settled == RepairStage::INCIDENT && t.outcome == CanOutcome::SUCCEEDED && t.nativeOperation) {
            r.incidentRead = t.nativeOperation;
            if (unchanged(r,a) && p.automaticFaultClear && a.fault && !a.motionInhibited) {
                r.stage = RepairStage::CLEAR;
                r.handledFault = a.faultGeneration;
            }
        }
    }
    if (!a.configured || !a.nodeGeneration || !p.enabled || !n.configured || n.monitorOnly ||
        n.presence == Presence::DISABLED || n.notObserved) { r.stage = RepairStage::IDLE; return; }
    if (!current(r, a)) {
        r.stage = RepairStage::IDLE;
        r.handledInhibit = r.handledFault = 0;
        r.observedFault = 0;
        capture(r, a);
    } else if (r.stage != RepairStage::IDLE && !unchanged(r, a)) r.stage = RepairStage::IDLE;
    if (r.evidenceGeneration != n.evidenceGeneration) {
        r.stage = RepairStage::IDLE;
        r.evidenceGeneration = n.evidenceGeneration;
    }
    if (a.fault && r.observedFault != a.faultGeneration) {
        r.faultSinceUs = now;
        r.observedFault = a.faultGeneration;
    }
    const bool clear = p.automaticFaultClear && a.fault && !a.motionInhibited && r.handledFault != a.faultGeneration;
    if (clear) r.clearEvidenceNeeded = !backend.alarmReportNamed(lane,now,p.standstillAgeUs,r.faultSinceUs);
    if (a.inhibitGeneration == UINT32_MAX || a.uncertaintyGeneration == UINT32_MAX || a.faultGeneration == UINT32_MAX) {
        r.stage = RepairStage::IDLE;
        return;
    }
    for (unsigned i = 0; i < count; ++i) {
        const auto& t = terminals[i];
        if (!t.axisStop || t.id.source == CanSource::SELF_REPAIR || t.channel != lane ||
            t.nodeGeneration != a.nodeGeneration || !M::sameBinding(t.binding, a.binding)) continue;
        if (!p.quickStopRepeats && !p.automaticReconcile) continue;
        if (r.stage == RepairStage::READ && r.handledInhibit == a.inhibitGeneration && t.completedUs <= r.dueUs) continue;
        r.stage = RepairStage::IDLE;
        if (!a.motionInhibited) continue;
        r.stopCount = 1;
        r.stops[0] = RepairAttempt();
        finish(r.stops[0], t);
        r.deadlineUs = t.deadlineUs;
        r.reconcile = p.automaticReconcile;
        r.ageUs = p.standstillAgeUs;
        nextAfterStop(r, p, t, a, now, schedule_.operationBudgetUs);
    }
    if (r.stage == RepairStage::IDLE) {
        if (p.automaticReconcile && a.motionInhibited && r.handledInhibit != a.inhibitGeneration) {
            capture(r, a);
            r.handledInhibit = a.inhibitGeneration;
            r.reconcile = true;
            r.stopCount = 0;
            r.ageUs = p.standstillAgeUs;
            r.stage = RepairStage::STOP;
        } else if (clear && !r.clearEvidenceNeeded &&
                   n.presence != Presence::OFFLINE && r.clearsWindow < p.faultClearPerWindow &&
                   r.clearsBoot < p.faultClearPerBoot) {
            capture(r, a);
            r.handledFault = a.faultGeneration;
            r.ageUs = p.standstillAgeUs;
            r.stage = RepairStage::CLEAR;
        } else return;
        r.dueUs = now;
        r.deadlineUs = later(now, schedule_.operationBudgetUs);
    }
    if (now >= r.deadlineUs) {
        if (r.stage == RepairStage::REPEAT && r.reconcile) {
            r.stage = RepairStage::READ;
            r.deadlineUs = later(now,schedule_.operationBudgetUs);
            r.dueUs = now;
        } else { r.stage = RepairStage::IDLE; return; }
    }
    if (now < r.dueUs) return;
    const bool stop = r.stage == RepairStage::STOP || r.stage == RepairStage::REPEAT;
    if (!stop && (n.presence == Presence::OFFLINE || canRuntimeLaneInFlight(ingress_, lane))) return;
    MotorControlCANOwner::SequenceId reservation;
    if (r.stage == RepairStage::REPEAT && (n.resyncPending || n.reuseStopped || !owner_.findSequence(r.binding, reservation))) return;
    CanCommand c;
    c.channel = uint8_t(lane);
    c.binding = r.binding;
    c.nodeGeneration = r.node;
    c.deadlineUs = r.deadlineUs;
    c.fast = stop;
    c.kind = stop ? CanCommandKind::STOP : r.stage == RepairStage::CLEAR ? CanCommandKind::CLEAR_ALARM : CanCommandKind::READ_STATE;
    const auto admission = submit(c, now, r.pending);
    if (admission != CanAdmission::ACCEPTED) {
        r.lastStatus = M::Status(M::Err::INVALID_CONFIG, int32_t(admission), "repair_ingress_refused");
        if (admission == CanAdmission::QUEUE_FULL || admission == CanAdmission::RESULTS_FULL || admission == CanAdmission::STOP_HELD)
            r.dueUs = later(now,p.retryBackoffUs ? p.retryBackoffUs : p.responseTimeoutUs);
        else r.stage = RepairStage::IDLE;
        return;
    }
    r.last = RepairAttempt();
    r.last.id = r.pending;
    if (stop) {
        if (r.stage == RepairStage::REPEAT) r.last.repeatOf = r.stops[0].id.token;
        r.stops[r.stopCount++] = r.last;
    } else if (r.stage == RepairStage::CLEAR) {
        if (!r.clearsWindow) r.clearWindowUs = now;
        ++r.clearsWindow;
        ++r.clearsBoot;
    }
}
void SupervisorRecovery::service(CanRuntimeMotion& backend, const NodeSupervisor& nodes, const CanRuntimeStatus& state,
                                 const CanTerminal* terminals, unsigned count, uint64_t now, bool failedInstall) noexcept {
    serviceController(failedInstall, now);
    for (unsigned lane = 0; lane < count_; ++lane) {
        const auto* policy = nodes.policy(lane);
        const auto* node = nodes.status(lane);
        auto& row = slots_[lane];
        const auto priorBinding = row.binding;
        if (policy && node) serviceLane(lane, state.axes[lane], *policy, *node, terminals, count, now, backend);
        if (row.incidentRead && row.stage != RepairStage::CLEAR) {
            backend.releaseIncidentRead(priorBinding, row.incidentRead);
            row.incidentRead = 0;
        }
    }
}
} // namespace MotorControlCANExample
