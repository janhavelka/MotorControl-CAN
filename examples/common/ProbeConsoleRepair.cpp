// SPDX-License-Identifier: MIT
#include "ProbeConsoleText.h"
#include "CanRuntimeMotion.h"
#include "NodeSupervisor.h"
#include "SupervisedTransfer.h"
#include "SupervisorRecovery.h"
#include <cstring>

namespace MotorControlCANExample {
namespace {
bool is(const char* x, const char* y) { return std::strcmp(x, y) == 0; }
bool decimal(const char* text, uint32_t& result) {
    if (!*text) return false;
    uint32_t value = 0;
    while (*text) {
        const unsigned digit = unsigned(*text++ - '0');
        if (digit > 9 || value > (UINT32_MAX - digit) / 10) return false;
        value = value * 10 + digit;
    }
    result = value;
    return true;
}
struct Reply {
    ConsoleText text;
    bool json;
    explicit Reply(const ConsoleLine& l) : json(l.json) {
        text.start(json, l.id, "reply", "repair");
        if (json) text.add(",\"ok\":true,\"status\":\"OK\"");
    }
    void number(const char* name, uint32_t value) {
        text.add(json ? ",\"%s\":%lu" : " %s=%lu", name, (unsigned long)value);
    }
    void wide(const char* name, uint64_t value) {
        text.add(json ? ",\"%s\":\"%llu\"" : " %s=%llu", name, (unsigned long long)value);
    }
    void time(const char* name, bool known, uint64_t value) {
        if (known) wide(name, value);
        else text.add(json ? ",\"%s\":null" : " %s=unknown", name);
    }
    void name(const char* key, const char* value) {
        text.add(json ? ",\"%s\":" : " %s=", key);
        if (json) text.string(value);
        else text.add("%s", value);
    }
    void flag(const char* key, bool value) {
        text.add(json ? ",\"%s\":%s" : " %s=%s", key, value ? "true" : "false");
    }
};
const char* presence(Presence p) {
    static const char* const names[] = {"unknown","online","degraded","offline","disabled"};
    return names[unsigned(p)];
}
const char* cause(SupervisorCause c) {
    static const char* const names[] = {"none","response","service-error","no-response","heartbeat-timeout",
                                        "emcy","stale","bus-errors","interface"};
    return names[unsigned(c)];
}
template<class Policy, class T> struct Field { const char* key; T Policy::*member; };
template<class Policy, class T, size_t N>
bool field(const Field<Policy,T> (&fields)[N], Policy& p, const char* key, bool set, uint32_t& value) {
    for (const auto& f : fields) if (is(key, f.key)) {
        if (set) {
            if (uint32_t(static_cast<T>(value)) != value) return false;
            p.*f.member = static_cast<T>(value);
        } else value = uint32_t(p.*f.member);
        return true;
    }
    return false;
}
bool nodeField(NodePolicy& p, const char* key, bool set, uint32_t& value) {
    static const Field<NodePolicy,uint32_t> times[] = {
        {"response-timeout-us",&NodePolicy::responseTimeoutUs},{"retry-backoff-us",&NodePolicy::retryBackoffUs},
        {"probe-interval-us",&NodePolicy::probeIntervalUs},{"event-interval-us",&NodePolicy::eventIntervalUs},
        {"heartbeat-timeout-us",&NodePolicy::heartbeatTimeoutUs},{"stale-age-us",&NodePolicy::staleAgeUs},
        {"boot-grace-us",&NodePolicy::bootGraceUs},{"standstill-age-us",&NodePolicy::standstillAgeUs},
        {"fault-clear-window-us",&NodePolicy::faultClearWindowUs},{"fault-clear-per-window",&NodePolicy::faultClearPerWindow},
        {"fault-clear-per-boot",&NodePolicy::faultClearPerBoot}};
    static const Field<NodePolicy,uint8_t> counts[] = {
        {"degraded-after",&NodePolicy::degradedAfter},{"offline-after",&NodePolicy::offlineAfter},
        {"read-retries",&NodePolicy::readRetries},{"write-retries",&NodePolicy::writeRetries},
        {"motion-retries",&NodePolicy::motionRetries},{"other-retries",&NodePolicy::otherRetries},
        {"quick-stop-repeats",&NodePolicy::quickStopRepeats}};
    static const Field<NodePolicy,bool> flags[] = {
        {"enabled",&NodePolicy::enabled},{"automatic-reconcile",&NodePolicy::automaticReconcile},
        {"automatic-fault-clear",&NodePolicy::automaticFaultClear}};
    if (is(key,"role")) {
        if (set && value > 1) return false;
        if (set) p.role = static_cast<SupervisorRole>(value);
        value = unsigned(p.role);
        return true;
    }
    if (is(key,"reuse-policy")) {
        if (set && value > 2) return false;
        if (set) p.reusePolicy = static_cast<MotorControlCANOwner::SdoReusePolicy>(value);
        value = unsigned(p.reusePolicy);
        return true;
    }
    return field(times,p,key,set,value) || field(counts,p,key,set,value) || field(flags,p,key,set,value);
}
bool scheduleField(RecoverySchedule& p, const char* key, bool set, uint32_t& value) {
    static const Field<RecoverySchedule,uint32_t> limits[] = {
        {"minimum-interval-us",&RecoverySchedule::minimumIntervalUs},{"maximum-backoff-us",&RecoverySchedule::maximumBackoffUs},
        {"window-us",&RecoverySchedule::windowUs},{"attempts-per-window",&RecoverySchedule::attemptsPerWindow},
        {"attempts-per-boot",&RecoverySchedule::attemptsPerBoot},{"operation-budget-us",&RecoverySchedule::operationBudgetUs}};
    static const Field<RecoverySchedule,bool> flags[] = {{"enabled",&RecoverySchedule::enabled}};
    return field(limits,p,key,set,value) || field(flags,p,key,set,value);
}
void repairAttempt(Reply& r, const RepairAttempt& a) {
    r.wide("token",a.id.token);
    r.wide("repeat_of",a.repeatOf);
    r.number("native_operation",a.nativeOperation);
    r.number("outcome",unsigned(a.outcome));
    r.flag("uncertain",a.uncertain);
}
}
void ProbeConsole::dispatchRepair(const ConsoleLine& l, uint64_t now) noexcept {
    auto reject = [&](const char* msg) { error(l.id,l.json,"repair",msg); };
    if (!runtime_ || !runtime_->nodePolicy_) { reject("supervisor_unavailable"); return; }
    NodeSupervisor& nodes = *runtime_->nodePolicy_;
    SupervisorRecovery& recovery = *runtime_->repair_;
    const char* action = l.token(1);
    uint32_t slot = 0, value = 0;
    Reply r(l);
    if (l.count == 2 && is(action,"bus")) {
        const auto& b = nodes.bus();
        r.name("presence",presence(b.presence)); r.name("cause",cause(b.cause));
        r.name("aggregate",presence(nodes.aggregate(now))); r.number("events",nodes.eventCount());
        r.number("suppressed",b.suppressed); r.number("overwritten",b.overwritten);
        r.number("bus_errors",b.busErrors); r.number("arbitration_lost",b.arbitrationLost);
        r.time("read_us",b.statusKnown,b.readUs);
        r.number("tec",b.transmitErrors); r.number("rec",b.receiveErrors);
    } else if (l.count == 3 && is(action,"bus") && is(l.token(2),"drops")) {
        const auto& b = nodes.bus().owner;
        r.number("rx_dropped",b.rxDropped); r.number("rx_lost",b.rxLost); r.number("tx_rejected",b.txRejected);
        r.number("unmatched",b.unmatchedFrames); r.number("rx_overflows",b.rxOverflows);
        r.number("queue_rejected",b.queueRejected); r.number("trace_overwritten",b.traceOverwritten);
    } else if (l.count == 4 && is(action,"event-status") && decimal(l.token(3),value)) {
        if (is(l.token(2),"bus")) slot = UINT32_MAX;
        else if (!decimal(l.token(2),slot) || !nodes.policy(slot)) { reject("invalid_slot"); return; }
        uint64_t last = 0;
        uint32_t suppressed = 0;
        if (value > unsigned(SupervisorEventKind::OVERFLOW)) { reject("invalid_event_kind"); return; }
        const bool known = nodes.eventTiming(slot,static_cast<SupervisorEventKind>(value),last,suppressed);
        r.time("last_us",known,last); r.number("suppressed",suppressed);
    } else if (l.count == 3 && is(action,"queue")) {
        const auto& stats = nodes.bus().runtime;
        static const Field<CanRuntimeStats,CanQueueStats> queues[] = {
            {"command",&CanRuntimeStats::command},{"results",&CanRuntimeStats::results},{"events",&CanRuntimeStats::event},
            {"tx",&CanRuntimeStats::tx},{"rx",&CanRuntimeStats::rx},{"trace",&CanRuntimeStats::trace}};
        const CanQueueStats* queue = nullptr;
        for (const auto& q : queues) if (is(l.token(2),q.key)) queue = &(stats.*q.member);
        if (!queue) { reject("unknown_queue"); return; }
        r.number("depth",queue->depth); r.number("capacity",queue->capacity);
        r.number("high_water",queue->highWater); r.number("overflow",queue->overflow);
        r.number("lost_diagnostics",stats.lostDiagnostics); r.number("lost_refusals",stats.lostRefusals);
    } else if (is(action,"bus-policy") && (l.count == 2 || l.count == 4)) {
        if (l.count == 4) {
            if (!decimal(l.token(2),slot) || !decimal(l.token(3),value)) { reject("invalid_bus_policy"); return; }
            nodes.setBusPolicy(slot,value);
        }
        r.number("errors_per_second",nodes.busErrorRate()); r.number("event_interval_us",nodes.busEventIntervalUs());
    } else if (is(action,"controller") && l.count == 2) {
        const auto& s = recovery.controller();
        r.flag("episode",s.episode); r.wide("due_us",s.dueUs); r.number("backoff_us",s.backoffUs);
        r.number("attempts_window",s.attemptsWindow); r.number("attempts_boot",s.attemptsBoot);
        repairAttempt(r,s.last);
    } else if (is(action,"schedule") && (l.count == 3 || l.count == 4)) {
        RecoverySchedule candidate = recovery.policy();
        const bool set = l.count == 4;
        if ((set && !decimal(l.token(3),value)) || !scheduleField(candidate,l.token(2),set,value) ||
            (set && !recovery.configure(candidate,now))) { reject("invalid_or_busy_schedule"); return; }
        r.name("field",l.token(2)); r.number("value",value);
    } else if (is(action,"event") && l.count == 3 && decimal(l.token(2),slot)) {
        SupervisorEvent event;
        if (!nodes.event(slot,event)) { reject("event_out_of_range"); return; }
        static const char* const kinds[] = {"degraded","offline","returned","boot-up","emcy","bus-off",
            "error-passive","recovery-started","recovery-succeeded","recovery-failed","overflow"};
        r.wide("sequence",event.sequence); r.wide("time_us",event.atUs);
        r.number("occurrences",event.occurrences); r.number("slot",event.slot); r.name("kind",kinds[unsigned(event.kind)]); r.name("cause",cause(event.cause));
    } else {
        if (!decimal(l.token(2),slot) || !nodes.policy(slot)) { reject("invalid_slot"); return; }
        const NodeStatus& s = *nodes.status(slot);
        const char* key = l.token(3);
        r.number("slot",slot);
        if (is(action,"status") && l.count == 3) {
            r.name("presence",presence(s.presence)); r.name("cause",cause(s.cause));
            r.number("node",s.nodeId); r.flag("configured",s.configured); r.flag("not_observed",s.notObserved);
            r.flag("stale",s.stale); r.flag("fault",s.fault); r.flag("accepted_correlation",s.acceptedCorrelation);
            r.flag("resync_pending",s.resyncPending); r.number("reuse_policy",unsigned(nodes.policy(slot)->reusePolicy));
            r.number("generation",s.evidenceGeneration);
        } else if (is(action,"status") && l.count == 4 && is(key,"counts")) {
            r.number("success",s.success); r.number("error",s.errors); r.number("timeout",s.timeouts);
            r.number("miss",s.misses); r.number("consecutive_misses",s.consecutiveMisses); r.number("stale",s.staleCount);
            r.number("repeats",s.repeats); r.number("suppressed",s.suppressed);
        } else if (is(action,"status") && l.count == 4 && is(key,"times")) {
            r.time("last_attempt_us",s.attemptKnown,s.lastAttemptUs); r.time("last_success_us",s.successKnown,s.lastSuccessUs);
            r.time("last_error_us",s.errorKnown,s.lastErrorUs); r.time("last_seen_us",s.seenKnown,s.lastSeenUs);
            r.name("last_error",s.lastError.msg);
        } else if (is(action,"status") && l.count == 4 && is(key,"repair")) {
            if (!recovery.status(slot)) { reject("repair_lane_unavailable"); return; }
            const auto& a = *recovery.status(slot);
            r.number("stage",unsigned(a.stage)); r.number("stops",a.stopCount);
            r.number("clears_window",a.clearsWindow); r.number("clears_boot",a.clearsBoot);
            r.flag("clear_evidence_needed",a.clearEvidenceNeeded); r.name("last_error",a.lastStatus.msg); repairAttempt(r,a.last);
        } else if (is(action,"status") && l.count == 5 && is(key,"stop") && decimal(l.token(4),value)) {
            if (!recovery.status(slot)) { reject("repair_lane_unavailable"); return; }
            const auto& a = *recovery.status(slot);
            if (value >= a.stopCount) { reject("stop_out_of_range"); return; }
            repairAttempt(r,a.stops[value]);
        } else if (is(action,"transfer") && (l.count == 3 || l.count == 4)) {
            const auto& t = runtime_->transfers_[slot].report();
            if (l.count == 3) {
                r.number("attempts",t.count); r.number("retry_class",unsigned(t.retryClass)); r.flag("exhausted",t.exhausted);
                r.wide("deadline_us",t.deadlineUs); r.flag("permitted",t.permitted); r.flag("marker",t.marker);
                r.flag("readback_known",t.readbackKnown); r.flag("readback_matched",t.readbackMatched);
                r.flag("readback_unavailable",t.readbackUnavailable); r.flag("probe",t.probe);
                r.number("readback_ticket",t.readbackId.generation);
                r.number("readback_raw",t.readbackRaw);
            } else {
                if (!decimal(key,value) || value >= t.count) { reject("attempt_out_of_range"); return; }
                const auto& a = t.attempts[value];
                r.number("ticket_slot",a.id.slot); r.number("ticket",a.id.generation);
                r.number("repeat_of_slot",a.repeatOf.slot); r.number("repeat_of",a.repeatOf.generation);
                r.number("index",a.index); r.number("subindex",a.subindex);
                r.number("effect",unsigned(a.effect)); r.number("outcome",unsigned(a.outcome));
                r.number("evidence",unsigned(a.evidence)); r.flag("possible",a.possible); r.flag("uncertain",a.uncertain);
                r.flag("accepted_correlation",a.acceptedCorrelation); r.flag("tx_possible",a.transmissionPossible);
                if (a.abortKnown) r.number("abort_code",a.abortCode);
                r.time("completed_us",a.settled,a.completedUs);
            }
        } else if ((is(action,"get") && (l.count == 4 || (l.count == 5 && is(l.token(4),"staged")))) ||
                   (is(action,"set") && l.count == 5)) {
            const bool set = is(action,"set");
            const NodePolicy* p = (set || l.count == 5) ? nodes.stagedPolicy(slot) : nodes.policy(slot);
            if (!p && !set) { reject("no_staged_policy"); return; }
            NodePolicy candidate = p ? *p : *nodes.policy(slot);
            if ((set && !decimal(l.token(4),value)) || !nodeField(candidate,key,set,value) ||
                (set && !nodes.stage(slot,candidate))) { reject("invalid_policy_field_or_value"); return; }
            r.name("field",key); r.number("value",value); r.flag("staged",set || l.count == 5);
        } else if (is(action,"apply") && l.count == 3) {
            if (!beginNodeEdit(slot,true)) { reject("node_busy"); return; }
            const auto* lane = recovery.status(slot);
            const bool idle = (!lane || lane->stage == RepairStage::IDLE) && !runtime_->transfers_[slot].busy();
            const bool ok = nodes.apply(slot,now,idle);
            finishNodeEdit(slot);
            if (!ok) { reject("no_staged_policy_or_busy"); return; }
            r.flag("applied",true);
        } else if (is(action,"incident") && l.count == 3) {
            const auto* target = app_.selected();
            if (!target || !MotorControlCAN::sameBinding(target->channel.binding,s.binding) ||
                !recovery.requestIncident(slot,nodes,now,executingLine_)) {
                reject("incident_acquisition_unavailable"); return;
            }
            r.flag("requested",true);
        } else if (is(action,"reconcile") && l.count == 3) {
            if (!recovery.requestReconcile(slot,nodes,now,executingLine_)) {
                reject("reconciliation_unavailable"); return;
            }
            r.flag("requested",true);
        } else { reject("invalid_arguments"); return; }
    }
    r.text.end(l.json);
    if (!r.text.valid || !enqueue(r.text.bytes,false,l.id)) reject("reply_unavailable");
}
} // namespace MotorControlCANExample
