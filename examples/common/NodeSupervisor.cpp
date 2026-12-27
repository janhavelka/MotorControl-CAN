// SPDX-License-Identifier: MIT
#include "NodeSupervisor.h"
#include "ProbeConsole.h"
#include "RuntimeNodeTable.h"

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace O = MotorControlCANOwner;
namespace C = MotorControlCAN::CANOPEN;
namespace {
uint32_t increase(uint32_t current, uint32_t previous) {
    return current >= previous ? current - previous : current;
}
void add(uint32_t& total, uint32_t n = 1) {
    total = n > UINT32_MAX - total ? UINT32_MAX : total + n;
}
const M::Status heartbeatTimeout(M::Err::PROTOCOL_ERROR, int32_t(C::SdoOutcome::TIMEOUT), "heartbeat timeout");
const M::Status serviceTimeout(M::Err::INVALID_CONFIG, int32_t(C::SdoOutcome::TIMEOUT), "CANopen service failed");
M::Status invalid(const char* field) {
    return M::Status(M::Err::INVALID_CONFIG, 0, field);
}
void seen(NodeStatus& state, uint64_t now) {
    if (!state.seenKnown || state.lastSeenUs <= now) state.lastSeenUs = now;
    state.seenKnown = true;
    state.stale = false;
    state.consecutiveMisses = 0;
}
void baseline(NodeSupervisorSlot& row, const O::Health& h) {
    row.successes = h.replies.successes;
    row.errors = h.replies.errors;
    row.answeredTimeouts = h.replies.timeouts;
    row.noResponses = h.noResponseGeneration;
    row.responseSeen = h.lastResponseKnown && h.lastResponseBoundaryMet;
    row.responseUs = h.lastResponseUs;
}
bool newer(bool known, uint64_t time, bool oldKnown, uint64_t oldTime) {
    return known && (!oldKnown || time != oldTime);
}
Presence worse(Presence a, Presence b) {
    // A missing Required identity is unqualified, even when the bus itself is healthy.
    if (a == Presence::OFFLINE || b == Presence::OFFLINE) return Presence::OFFLINE;
    if (a == Presence::DEGRADED || b == Presence::DEGRADED) return Presence::DEGRADED;
    if (a == Presence::UNKNOWN || b == Presence::UNKNOWN) return Presence::UNKNOWN;
    return Presence::ONLINE;
}
} // namespace

M::Status validateNodePolicy(const NodePolicy& p) noexcept {
    if (!p.degradedAfter || p.offlineAfter <= p.degradedAfter) return invalid("presence_thresholds");
    if (!M::validResponseTimeout(p.responseTimeoutUs)) return invalid("response_timeout");
    if (p.role > SupervisorRole::OPTIONAL) return invalid("role");
    if (p.reusePolicy > O::SdoReusePolicy::ACCEPTED_RISK_WITHOUT_MARKER) return invalid("reuse_policy");
    if (p.readRetries > 3) return invalid("read_retries");
    if (p.writeRetries > 3) return invalid("write_retries");
    if (p.motionRetries) return invalid("motion_retries");
    if (p.otherRetries) return invalid("other_retries");
    if (p.quickStopRepeats > 3) return invalid("quick_stop_repeats");
    if (!p.retryBackoffUs && (p.readRetries || p.writeRetries || p.quickStopRepeats)) return invalid("retry_backoff");
    if (!p.probeIntervalUs) return invalid("probe_interval");
    if (!p.standstillAgeUs) return invalid("standstill_age");
    if (p.automaticFaultClear && (!p.faultClearWindowUs || !p.faultClearPerWindow || !p.faultClearPerBoot))
        return invalid("fault_clear_limit");
    return M::Ok();
}

NodeSupervisor::NodeSupervisor(O::CanBusOwner& owner, C::SdoClient& services, NodeSupervisorSlot* rows,
                               unsigned count, SupervisorEvent* trace, unsigned capacity) noexcept
    : owner_(owner), services_(services), rows_(rows),
      count_(rows ? (count < C::SdoClient::CHANNELS ? count : unsigned(C::SdoClient::CHANNELS)) : 0),
      trace_(trace), capacity_(trace ? capacity : 0) {}

const NodePolicy* NodeSupervisor::policy(unsigned slot) const noexcept {
    return slot < count_ ? &rows_[slot].active : nullptr;
}
const NodePolicy* NodeSupervisor::stagedPolicy(unsigned slot) const noexcept {
    return slot < count_ && rows_[slot].pending ? &rows_[slot].staged : nullptr;
}
const NodeStatus* NodeSupervisor::status(unsigned slot) const noexcept {
    return slot < count_ ? &rows_[slot].state : nullptr;
}
bool NodeSupervisor::stage(unsigned slot, const NodePolicy& candidate) noexcept {
    if (slot >= count_ || !rows_[slot].state.configured || !validateNodePolicy(candidate)) return false;
    rows_[slot].staged = candidate;
    rows_[slot].pending = true;
    return true;
}
bool NodeSupervisor::apply(unsigned slot, uint64_t now, bool applicationIdle) noexcept {
    if (slot >= count_ || !applicationIdle || now < owner_.lastTimeUs() || now < nowUs_) return false;
    NodeSupervisorSlot& row = rows_[slot];
    if (!row.state.configured || !row.pending || row.managed) return false;
    const auto* route = services_.channel(uint8_t(slot));
    O::SequenceId session;
    if (route) owner_.findSequence(route->binding, session);
    if (!owner_.nodeEditIdle(uint8_t(slot), session)) return false;
    if (!route && (row.staged.responseTimeoutUs != row.active.responseTimeoutUs || row.staged.reusePolicy != row.active.reusePolicy))
        return false; // Keep native changes staged until the intended route exists.
    if (route) {
        M::TimingPolicy timing;
        O::SdoReuse reuse;
        if (!M::sameBinding(row.state.binding, route->binding) || !owner_.timing(route->binding, timing) ||
            !owner_.sdoReuse(route->binding, reuse)) return false;
        const M::TimingPolicy previous = timing;
        timing.responseTimeoutUs = row.staged.responseTimeoutUs;
        if (previous.responseTimeoutUs != timing.responseTimeoutUs && !owner_.setTiming(route->binding, timing, now)) return false;
        if (reuse.policy != row.staged.reusePolicy) {
            reuse.policy = row.staged.reusePolicy;
            if (!owner_.setSdoReuse(route->binding, reuse, now)) {
                if (previous.responseTimeoutUs != timing.responseTimeoutUs) owner_.setTiming(route->binding, previous, now);
                return false;
            }
        }
    }
    const NodePolicy& p = row.staged;
    const bool interpretation = row.active.enabled != p.enabled || row.active.responseTimeoutUs != p.responseTimeoutUs ||
        row.active.reusePolicy != p.reusePolicy || row.active.heartbeatTimeoutUs != p.heartbeatTimeoutUs ||
        row.active.staleAgeUs != p.staleAgeUs || row.active.degradedAfter != p.degradedAfter ||
        row.active.offlineAfter != p.offlineAfter || row.active.standstillAgeUs != p.standstillAgeUs ||
        row.active.readRetries != p.readRetries || row.active.writeRetries != p.writeRetries;
    const bool previouslyEnabled = row.active.enabled;
    row.active = p;
    row.pending = false;
    if (interpretation) {
        add(row.state.evidenceGeneration);
        row.state.seenKnown = false;
        row.state.stale = false;
        row.heartbeatExpired = true; // An old sample cannot trigger the newly selected consumer timeout.
        row.sinceUs = now;
    }
    const auto* entry = inventory_ ? inventory_->entry(slot) : nullptr;
    if (!p.enabled || (entry && !entry->enabled)) transition(slot, Presence::DISABLED, SupervisorCause::NONE, now);
    else if (!previouslyEnabled || (interpretation && row.state.presence != Presence::OFFLINE))
        transition(slot, Presence::UNKNOWN, SupervisorCause::NONE, now);
    if (interpretation && changed_) changed_(changeContext_, slot);
    return true;
}

void NodeSupervisor::setBusPolicy(uint32_t errorsPerSecond, uint32_t interval) noexcept {
    errorRate_ = errorsPerSecond;
    busIntervalUs_ = interval;
}
void NodeSupervisor::observeBus(const ConsoleBusEvidence& sample) noexcept {
    if (sample.readUs < bus_.readUs) return;
    bus_.readUs = sample.readUs;
    bus_.previousReadUs = sample.previousReadUs;
    bus_.statusKnown = sample.statusKnown;
    bus_.controllerState = uint8_t(sample.state);
    bus_.deltaKnown = sample.previousKnown;
    bus_.statusDeltaKnown = sample.statusDeltaKnown;
    bus_.transmitErrors = sample.transmitErrors;
    bus_.receiveErrors = sample.receiveErrors;
    bus_.transmitErrorsDelta = sample.transmitErrorsDelta;
    bus_.receiveErrorsDelta = sample.receiveErrorsDelta;
    bus_.busErrors = sample.busErrors;
    bus_.arbitrationLost = sample.arbitrationLost;
    bus_.busErrorsDelta = sample.busErrorsDelta;
    bus_.arbitrationLostDelta = sample.arbitrationLostDelta;
    if (sample.statusKnown) {
        const bool passive = sample.state == ConsoleBusState::PASSIVE;
        if (passive && !passive_) emit(UINT32_MAX, SupervisorEventKind::ERROR_PASSIVE, SupervisorCause::INTERFACE, sample.readUs);
        passive_ = passive;
    }
    if (sample.previousKnown && sample.readUs > sample.previousReadUs) {
        const uint64_t elapsed = sample.readUs - sample.previousReadUs;
        busErrorsHigh_ = errorRate_ && elapsed <= UINT64_MAX / errorRate_ &&
                         uint64_t(sample.busErrorsDelta) * 1000000 > elapsed * errorRate_;
    }
}

void NodeSupervisor::emit(unsigned slot, SupervisorEventKind kind, SupervisorCause cause, uint64_t now, uint32_t count) noexcept {
    if (!count) return;
    const bool node = slot < count_;
    const unsigned index = unsigned(kind) - (node ? 0u : unsigned(SupervisorEventKind::BUS_OFF));
    uint8_t& mask = node ? rows_[slot].eventsSeen : busEventsSeen_;
    uint64_t& previous = node ? rows_[slot].eventUs[index] : busEventUs_[index];
    uint32_t& suppressed = node ? rows_[slot].state.suppressed : bus_.suppressed;
    uint32_t& kindSuppressed = node ? rows_[slot].state.suppressedByKind[index] : bus_.suppressedByKind[index];
    const uint32_t interval = node ? rows_[slot].active.eventIntervalUs : busIntervalUs_;
    if ((mask & (1u << index)) && (now < previous || now - previous < interval)) {
        add(suppressed, count);
        add(kindSuppressed, count);
        return;
    }
    mask |= uint8_t(1u << index);
    previous = now;
    // A native cumulative source retains only its newest timestamp. Publish the exact increase in one record.
    if (!capacity_ || sequence_ == UINT64_MAX) return;
    if (used_ == capacity_) {
        head_ = (head_ + 1) % capacity_;
        add(bus_.overwritten);
    } else ++used_;
    SupervisorEvent& entry = trace_[(head_ + used_ - 1) % capacity_];
    entry.sequence = ++sequence_;
    entry.atUs = now;
    entry.slot = slot;
    entry.kind = kind;
    entry.cause = cause;
    entry.occurrences = count;
}
bool NodeSupervisor::eventTiming(unsigned slot, SupervisorEventKind kind, uint64_t& lastUs, uint32_t& suppressed) const noexcept {
    const bool node = slot < count_;
    const unsigned k = unsigned(kind);
    const unsigned busFirst = unsigned(SupervisorEventKind::BUS_OFF);
    if ((node && k >= busFirst) || (!node && (slot != UINT32_MAX || k < busFirst || k > unsigned(SupervisorEventKind::OVERFLOW))))
        return false;
    const unsigned index = node ? k : k - busFirst;
    const uint8_t mask = node ? rows_[slot].eventsSeen : busEventsSeen_;
    if (!(mask & (1u << index))) return false;
    lastUs = node ? rows_[slot].eventUs[index] : busEventUs_[index];
    suppressed = node ? rows_[slot].state.suppressedByKind[index] : bus_.suppressedByKind[index];
    return true;
}
bool NodeSupervisor::event(unsigned ordinal, SupervisorEvent& out) const noexcept {
    if (ordinal >= used_) return false;
    out = trace_[(head_ + ordinal) % capacity_];
    return true;
}
void NodeSupervisor::transition(unsigned slot, Presence value, SupervisorCause cause, uint64_t now) noexcept {
    NodeStatus& state = rows_[slot].state;
    const Presence previous = state.presence;
    state.presence = value;
    state.cause = cause;
    if (previous == value) return;
    if (value == Presence::DEGRADED) emit(slot, SupervisorEventKind::DEGRADED, cause, now);
    else if (value == Presence::OFFLINE) {
        emit(slot, SupervisorEventKind::OFFLINE, cause, now);
    } else if (value == Presence::ONLINE && (previous == Presence::OFFLINE || previous == Presence::DEGRADED))
        emit(slot, SupervisorEventKind::RETURNED, cause, now);
}
void NodeSupervisor::account(unsigned slot, O::EvidenceClass evidence, M::Status error, uint64_t now, uint32_t n, SupervisorCause missCause) noexcept {
    if (!n || evidence == O::EvidenceClass::LOCAL_END) return;
    NodeSupervisorSlot& row = rows_[slot];
    NodeStatus& s = row.state;
    if (s.notObserved || s.presence == Presence::DISABLED) return;
    if (evidence == O::EvidenceClass::ANSWERED) {
        add(s.success, n);
        s.successKnown = true;
        s.lastSuccessUs = now;
        seen(s, now);
        transition(slot, s.fault ? Presence::DEGRADED : Presence::ONLINE,
                   s.fault ? SupervisorCause::EMCY : SupervisorCause::RESPONSE, now);
        return;
    }
    s.errorKnown = true;
    s.lastErrorUs = now;
    s.lastError = error;
    if (evidence == O::EvidenceClass::ANSWERED_WITH_ERROR) {
        add(s.errors, n);
        seen(s, now);
        transition(slot, Presence::DEGRADED, SupervisorCause::SERVICE_ERROR, now);
        return;
    }
    add(s.misses, n);
    add(s.timeouts, n);
    if (s.seenKnown && s.lastSeenUs > now) return; // A later independent heartbeat already returned the node.
    add(s.consecutiveMisses, n);
    const SupervisorCause cause = missCause;
    if (s.consecutiveMisses >= row.active.offlineAfter) transition(slot, Presence::OFFLINE, cause, now);
    else if (s.consecutiveMisses >= row.active.degradedAfter) transition(slot, Presence::DEGRADED, cause, now);
    else s.cause = cause;
}
void NodeSupervisor::sample(unsigned slot, const CanRuntimeStatus& runtime, bool frozen, uint64_t now) noexcept {
    NodeSupervisorSlot& row = rows_[slot];
    const auto* entry = inventory_ ? inventory_->entry(slot) : nullptr;
    const auto* route = services_.channel(uint8_t(slot));
    const auto* node = services_.node(uint8_t(slot));
    const M::Binding* binding = route ? &route->binding : node ? &node->route.binding : nullptr;
    const uint8_t nodeId = entry ? entry->nodeId : binding ? uint8_t(binding->endpoint.address) : 0;
    NodeStatus& s = row.state;
    const bool newAddress = nodeId != s.nodeId;
    if (newAddress) {
        const uint32_t generation = s.evidenceGeneration;
        row = NodeSupervisorSlot();
        s.evidenceGeneration = generation;
        add(s.evidenceGeneration);
        s.nodeId = nodeId;
        s.configured = nodeId != 0;
        row.sinceUs = now;
    }
    if (!nodeId) return;
    s.monitorOnly = entry && entry->role == NodeRole::MONITOR_ONLY;
    const bool enabled = row.active.enabled && (!entry || entry->enabled);
    const bool generationChanged = s.nodeGeneration != (node ? node->route.generation : 0);
    if (generationChanged)
        row.successes = row.errors = row.answeredTimeouts = 0;
    const bool newEpoch = (binding && !M::sameBinding(s.binding, *binding)) || generationChanged;
    const bool resetIdentity = newEpoch && !newAddress;
    if (resetIdentity) {
        add(s.evidenceGeneration);
        row.managed = false;
        row.heartbeatExpired = true;
        row.sinceUs = now;
        row.resetOnResume = true;
    }
    // Keep the last display during a bus outage. A frozen sample already updated
    // the binding, so comparing only this turn's generation would miss the change.
    const bool resetPresence = row.resetOnResume && !frozen;
    if (resetPresence) {
        row.resetOnResume = false;
        s.seenKnown = s.stale = s.fault = false;
        s.consecutiveMisses = 0;
    }
    s.binding = binding ? *binding : M::Binding();
    s.nodeGeneration = node ? node->route.generation : 0;
    if (!enabled) transition(slot, Presence::DISABLED, SupervisorCause::NONE, now);
    else if (s.presence == Presence::DISABLED) transition(slot, Presence::UNKNOWN, SupervisorCause::NONE, now);
    s.notObserved = frozen;
    O::Health h;
    if (!binding || !owner_.health(*binding, h)) {
        if (enabled && resetPresence) transition(slot, Presence::UNKNOWN, SupervisorCause::NONE, now);
        return;
    }
    row.active.responseTimeoutUs = h.timing.responseTimeoutUs;
    row.active.reusePolicy = h.reusePolicy;
    s.acceptedCorrelation = h.acceptedCorrelation;
    s.resyncPending = h.resyncPending;
    s.reuseStopped = h.reuseStopped;
    if (h.lastAttemptKnown && (!s.attemptKnown || h.lastAttemptUs > s.lastAttemptUs)) {
        s.attemptKnown = true;
        s.lastAttemptUs = h.lastAttemptUs;
    }
    // A reply can settle the SDO yet have been captured on the recovery
    // boundary. Its later processing time cannot establish current presence.
    const auto& replies = h.replies;
    const uint32_t ok = increase(replies.successes, row.successes);
    const uint32_t errors = increase(replies.errors, row.errors);
    const uint32_t answeredTimeouts = increase(replies.timeouts, row.answeredTimeouts);
    const uint32_t misses = increase(h.noResponseGeneration, row.noResponses);
    const bool response = newer(h.lastResponseKnown && h.lastResponseBoundaryMet, h.lastResponseUs,
                                row.responseSeen, row.responseUs);
    const bool heartbeat = newer(h.lastHeartbeatKnown, h.lastHeartbeatUs, row.heartbeatSeen, row.heartbeatUs);
    // A boot observed before a later recovery cannot establish presence after it.
    const bool boot = h.lastBootUpKnown && node && h.lastBootUpGeneration == s.nodeGeneration &&
                      (generationChanged || !row.bootSeen || h.lastBootUpUs != row.bootUs);
    if (enabled && resetPresence && !boot) transition(slot, Presence::UNKNOWN, SupervisorCause::NONE, now);
    const uint32_t emcys = node ? increase(node->emcyCount, row.emcys) : 0;
    baseline(row, h);
    row.heartbeatSeen = h.lastHeartbeatKnown;
    row.heartbeatUs = h.lastHeartbeatUs;
    row.bootSeen = h.lastBootUpKnown;
    row.bootUs = h.lastBootUpUs;
    row.emcys = node ? node->emcyCount : 0;
    if (frozen || !enabled) {
        if (frozen) row.heartbeatExpired = true; // Require a new heartbeat after an unobserved bus interval.
        return;
    }
    const bool emcyCurrent = node && node->emcyTime.present && node->emcyTime.generation == s.nodeGeneration;
    const bool runtimeFault = slot < CAN_RUNTIME_AXES && runtime.axes[slot].configured &&
                              runtime.axes[slot].nodeGeneration == s.nodeGeneration &&
                              M::sameBinding(runtime.axes[slot].binding, s.binding) && runtime.axes[slot].fault;
    s.fault = runtimeFault || (emcyCurrent && node->emcy.errorCode);
    // Retired grouping owns physical SDO attempts and drain markers until it publishes its single terminal.
    // Order evidence by owner processing time, so a newer miss is not erased by an earlier heartbeat.
    struct Observation {
        uint64_t at;
        uint32_t count;
        enum Kind { RESPONSE, OK, ERROR, MISS, HEARTBEAT, BOOT, EMERGENCY } kind;
    };
    Observation batch[7];
    unsigned count = 0;
    const auto observe = [&](Observation::Kind kind, uint64_t at, uint32_t occurrences) {
        if (!occurrences || (node && at < node->boundaryUs)) return;
        // A service reply must follow a strict boundary. A boot can establish that boundary itself.
        const bool service = kind == Observation::RESPONSE || kind == Observation::OK ||
                             kind == Observation::ERROR || kind == Observation::MISS;
        if (service && node && node->strictBoundary && at == node->boundaryUs) return;
        unsigned i = count++;
        while (i && batch[i - 1].at > at) {
            batch[i] = batch[i - 1];
            --i;
        }
        batch[i] = {at, occurrences, kind};
    };
    if (!row.managed) {
        observe(Observation::RESPONSE, h.lastResponseUs, response);
        observe(Observation::OK, replies.lastOkUs, ok);
        observe(Observation::ERROR, replies.lastErrorUs, errors);
        observe(Observation::MISS, h.lastNoResponseUs, misses);
    }
    if (heartbeat && node && node->heartbeat.generation == s.nodeGeneration)
        observe(Observation::HEARTBEAT, h.lastHeartbeatUs, 1);
    observe(Observation::BOOT, h.lastBootUpUs, boot);
    if (emcyCurrent) observe(Observation::EMERGENCY, node->emcyTime.processedUs, emcys);
    for (unsigned i = 0; i < count; ++i) {
        const Observation& ev = batch[i];
        switch (ev.kind) {
        case Observation::OK: account(slot, O::EvidenceClass::ANSWERED, M::Ok(), ev.at, ev.count); break;
        case Observation::ERROR:
            account(slot, O::EvidenceClass::ANSWERED_WITH_ERROR, replies.lastError, ev.at, ev.count);
            add(s.timeouts, answeredTimeouts);
            break;
        case Observation::MISS: account(slot, O::EvidenceClass::NO_ANSWER, serviceTimeout, ev.at, ev.count); break;
        case Observation::EMERGENCY:
            emit(slot, SupervisorEventKind::EMCY, SupervisorCause::EMCY, ev.at, ev.count);
            if (node->emcy.errorCode) {
                s.errorKnown = true;
                s.lastErrorUs = ev.at;
                s.lastError = M::Status(M::Err::PROTOCOL_ERROR, node->emcy.errorCode, "emergency");
            }
            seen(s, ev.at);
            transition(slot, s.fault ? Presence::DEGRADED : Presence::ONLINE,
                       s.fault ? SupervisorCause::EMCY : SupervisorCause::RESPONSE, ev.at);
            break;
        case Observation::RESPONSE:
            // An error terminal in this same pass supplies the single transition for its own reply.
            if (errors && ev.at == replies.lastErrorUs) break;
            seen(s, ev.at);
            transition(slot, s.fault ? Presence::DEGRADED : Presence::ONLINE,
                       s.fault ? SupervisorCause::EMCY : SupervisorCause::RESPONSE, ev.at);
            break;
        case Observation::HEARTBEAT:
        case Observation::BOOT:
            if (ev.kind == Observation::BOOT) emit(slot, SupervisorEventKind::BOOTUP, SupervisorCause::RESPONSE, ev.at);
            else row.heartbeatExpired = false;
            seen(s, ev.at);
            transition(slot, s.fault ? Presence::DEGRADED : Presence::ONLINE,
                       s.fault ? SupervisorCause::EMCY : SupervisorCause::RESPONSE, ev.at);
            break;
        }
    }
    C::HeartbeatFreshness freshness;
    if (row.active.heartbeatTimeoutUs && !row.heartbeatExpired && node &&
        C::heartbeatFreshness(*node, now, row.active.heartbeatTimeoutUs, freshness) && freshness == C::HeartbeatFreshness::EXPIRED) {
        row.heartbeatExpired = true;
        account(slot, O::EvidenceClass::NO_ANSWER, heartbeatTimeout, now, 1, SupervisorCause::HEARTBEAT_TIMEOUT);
    }
    if (s.fault && s.presence != Presence::OFFLINE && s.presence != Presence::DEGRADED)
        transition(slot, Presence::DEGRADED, SupervisorCause::SERVICE_ERROR, now);
    const bool stale = s.seenKnown && M::ageGuardExceeded(s.lastSeenUs, now, row.active.staleAgeUs);
    if (stale && !s.stale) add(s.staleCount);
    s.stale = stale;
}

void NodeSupervisor::service(const CanRuntimeStatus& state, const CanRuntimeStats& runtime, uint64_t now) noexcept {
    if (now < nowUs_) return;
    nowUs_ = now;
    const O::Stats& stats = owner_.stats();
    const O::Stats& old = bus_.owner;
    emit(UINT32_MAX, SupervisorEventKind::BUS_OFF, SupervisorCause::INTERFACE, stats.lastBusOffUs, increase(stats.busOffEvents, old.busOffEvents));
    emit(UINT32_MAX, SupervisorEventKind::RECOVERY_STARTED, SupervisorCause::INTERFACE, stats.lastRecoveryStartedUs, increase(stats.recoveriesStarted, old.recoveriesStarted));
    emit(UINT32_MAX, SupervisorEventKind::RECOVERY_SUCCEEDED, SupervisorCause::INTERFACE, stats.lastRecoveryUs, increase(stats.recoveries, old.recoveries));
    emit(UINT32_MAX, SupervisorEventKind::RECOVERY_FAILED, SupervisorCause::INTERFACE, stats.lastRecoveryFailedUs, increase(stats.recoveriesFailed, old.recoveriesFailed));
    const auto& oldQueues = bus_.runtime;
    uint32_t losses = increase(runtime.command.overflow, oldQueues.command.overflow);
    add(losses, increase(runtime.results.overflow, oldQueues.results.overflow));
    // Trace and notification histories replace their oldest copy by design. Their
    // counters remain visible in bus(), even when every command and frame arrived.
    add(losses, increase(runtime.tx.overflow, oldQueues.tx.overflow));
    const uint32_t rx = increase(runtime.rx.overflow, oldQueues.rx.overflow);
    const uint32_t rxOwner = increase(stats.rxOverflows, old.rxOverflows);
    add(losses, rx > rxOwner ? rx : rxOwner);
    add(losses, increase(stats.resultsRejected, old.resultsRejected));
    emit(UINT32_MAX, SupervisorEventKind::OVERFLOW, SupervisorCause::INTERFACE, now, losses);
    bus_.owner = stats;
    bus_.runtime = runtime;
    const auto resources = owner_.resources();
    const bool frozen = !state.controllerReady || resources.interfaceState == O::InterfaceState::OFFLINE ||
                        (bus_.statusKnown && bus_.controllerState == uint8_t(ConsoleBusState::BUS_OFF));
    const bool degraded = passive_ || (errorRate_ && busErrorsHigh_);
    bus_.presence = frozen ? Presence::OFFLINE : degraded ? Presence::DEGRADED : Presence::ONLINE;
    bus_.cause = frozen ? SupervisorCause::INTERFACE : degraded ? SupervisorCause::BUS_ERRORS : SupervisorCause::NONE;
    for (unsigned i = 0; i < count_; ++i) sample(i, state, frozen, now);
}
bool NodeSupervisor::unavailable(unsigned slot) const noexcept {
    const auto* s = status(slot);
    return s && (s->presence == Presence::OFFLINE || s->presence == Presence::DISABLED);
}
bool NodeSupervisor::probeDue(unsigned slot, uint64_t now) const noexcept {
    const auto* s = status(slot);
    if (!s || s->presence == Presence::DISABLED || s->notObserved || s->monitorOnly || rows_[slot].managed)
        return false;
    const NodeSupervisorSlot& row = rows_[slot];
    if (row.probeKnown && (now < row.lastProbeUs || now - row.lastProbeUs < row.active.probeIntervalUs)) return false;
    if (s->presence == Presence::OFFLINE) return true;
    // Ordinary work on an unresolved route is refused before it is sent, so it adds no miss: without
    // the probe's marker the node could neither return nor reach Offline. The owner's own resync step
    // goes first, and refused reuse waits for an explicit reacceptReuse.
    const auto* route = services_.channel(uint8_t(slot));
    O::SdoReuse reuse;
    return route && services_.unresolved(uint8_t(slot)) && !s->resyncPending && !s->reuseStopped &&
           owner_.sdoReuse(route->binding, reuse) && reuse.policy == O::SdoReusePolicy::ACCEPTED_RISK_WITH_MARKER;
}
void NodeSupervisor::probeAttempted(unsigned slot, uint64_t now) noexcept {
    if (slot >= count_) return;
    auto& row = rows_[slot];
    row.probeKnown = true;
    row.lastProbeUs = now;
}
bool NodeSupervisor::beginManaged(unsigned slot, uint64_t now) noexcept {
    if (slot >= count_ || now < nowUs_) return false;
    auto& row = rows_[slot];
    const auto* route = services_.channel(uint8_t(slot));
    if (row.managed || !row.state.configured || !route || row.state.presence == Presence::DISABLED ||
        !M::sameBinding(route->binding, row.state.binding)) return false;
    row.managed = true;
    row.managedStartUs = now;
    row.state.attemptKnown = true;
    row.state.lastAttemptUs = now;
    return true;
}
bool NodeSupervisor::endManaged(unsigned slot, O::EvidenceClass evidence, M::Status error, uint64_t now) noexcept {
    if (slot >= count_ || !rows_[slot].managed || now < nowUs_) return false;
    auto& row = rows_[slot];
    row.managed = false;
    const auto* route = services_.channel(uint8_t(slot));
    const auto* node = services_.node(uint8_t(slot));
    O::Health h;
    if (!route || !M::sameBinding(route->binding, row.state.binding) || !node || node->route.generation != row.state.nodeGeneration ||
        !owner_.health(route->binding, h)) return false;
    baseline(row, h);
    if (!h.notObserved) {
        const bool answered = evidence == O::EvidenceClass::ANSWERED ||
                              evidence == O::EvidenceClass::ANSWERED_WITH_ERROR;
        const bool response = h.lastResponseKnown && h.lastResponseBoundaryMet &&
                              h.lastResponseUs >= row.managedStartUs;
        uint64_t completed = now;
        if (evidence == O::EvidenceClass::NO_ANSWER && h.noResponseGeneration &&
            h.lastNoResponseUs >= row.managedStartUs) completed = h.lastNoResponseUs;
        else if (evidence == O::EvidenceClass::ANSWERED && h.lastOkKnown &&
                 h.lastOkUs >= row.managedStartUs) {
            if (!h.lastOkBoundaryMet) return true;
            completed = h.lastOkUs;
        } else if (evidence == O::EvidenceClass::ANSWERED_WITH_ERROR && h.lastErrorKnown &&
                   h.lastErrorUs >= row.managedStartUs) {
            if (!h.lastErrorBoundaryMet) return true;
            completed = h.lastErrorUs;
        } else if (answered && node->strictBoundary && !response) {
            // A typed rejection can follow an SDO success without a native error.
            return true;
        }
        if (answered && node->strictBoundary && completed <= node->boundaryUs) return true;
        const bool seenBefore = row.state.seenKnown;
        const uint64_t lastSeen = row.state.lastSeenUs;
        account(slot, evidence, error, completed);
        // Only native Health uses SdoOutcome as its Status detail. Typed read/action details
        // have independent values and cannot identify a service timeout.
        if (evidence == O::EvidenceClass::ANSWERED_WITH_ERROR && h.lastErrorKnown &&
            h.lastErrorUs >= row.managedStartUs && h.lastError.detail == int32_t(C::SdoOutcome::TIMEOUT))
            add(row.state.timeouts);
        // Inspection can occur after the native terminal. Keep the actual SDO response time,
        // or a still newer independent heartbeat, for presence freshness.
        if (answered && response)
            row.state.lastSeenUs = seenBefore && lastSeen > h.lastResponseUs ? lastSeen : h.lastResponseUs;
    }
    return true;
}
void NodeSupervisor::repeated(unsigned slot, uint64_t now) noexcept {
    if (slot >= count_ || !rows_[slot].managed) return;
    auto& s = rows_[slot].state;
    s.attemptKnown = true;
    s.lastAttemptUs = now;
    add(s.repeats);
}
Presence NodeSupervisor::aggregate(uint64_t now) const noexcept {
    Presence result = bus_.presence;
    for (unsigned i = 0; i < count_; ++i) {
        const auto& row = rows_[i];
        const NodeStatus& s = row.state;
        if (!s.configured || row.active.role != SupervisorRole::REQUIRED || s.presence == Presence::DISABLED) continue;
        const bool grace = now >= row.sinceUs && now - row.sinceUs < row.active.bootGraceUs;
        if (s.presence == Presence::UNKNOWN && !s.seenKnown && !s.errorKnown && !s.fault && grace) continue;
        result = worse(result, s.presence);
        if (s.stale || s.fault) result = worse(result, Presence::DEGRADED);
    }
    return result;
}
} // namespace MotorControlCANExample
