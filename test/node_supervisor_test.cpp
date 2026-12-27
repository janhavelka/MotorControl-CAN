// SPDX-License-Identifier: MIT
// Supplied monotonic time and scripted CAN frames; the normal owner receives and classifies each frame.
#include "NodeSupervisor.h"
#include "ProbeDevice.h"
#include "SupervisedTransfer.h"
#include "ProbeConsole.h"
#include "RuntimeNodeTable.h"
#include <cstdio>
#include <cstdlib>

static unsigned checks = 0;
#define CHECK(test) do { ++checks; if (!(test)) { std::fprintf(stderr, "%s:%d %s\n", __FILE__, __LINE__, #test); std::abort(); } } while (false)
#include "support/OwnerRig.h"

namespace E = MotorControlCANExample;
namespace M = MotorControlCAN;
namespace O = MotorControlCANOwner;
namespace C = MotorControlCAN::CANOPEN;
using E::Presence;
using E::SupervisorCause;
using E::SupervisorEventKind;
namespace {
constexpr unsigned NODES = C::SdoClient::CHANNELS < 2 ? 1 : 2;
struct Rig {
    C::SdoClient services;
    OwnerRig::WireBase wire;
    O::CanBusOwner owner;
    E::NodeSupervisorSlot rows[NODES];
    E::SupervisorEvent trace[7];
    E::NodeSupervisor policy;
    E::CanRuntimeStats stats;
    E::CanRuntimeStatus state;
    uint64_t now = 0;

    O::Transport transport(bool canRecover) {
        auto value = wire.plumbing();
        if (canRecover) {
            value.beginRecovery = [](void*, uint32_t) { return true; };
            value.pollRecovery = [](void*, uint32_t) { return O::RecoveryProgress::RETIRED; };
        }
        return value;
    }
    explicit Rig(bool canRecover = false)
        : owner(services, transport(canRecover), 11), policy(owner, services, rows, NODES, trace, 7) {
        for (unsigned i = 0; i < NODES; ++i) {
            const auto route = OwnerRig::route(i + 1);
            CHECK(services.configure(uint8_t(i), route, true, true));
            C::NetworkRoute network;
            network.binding = route.binding;
            network.generation = 1;
            network.heartbeatId = 0x701 + i;
            network.emcyId = 0x81 + i;
            CHECK(services.configureNetwork(uint8_t(i), network, C::NetworkObserver(), 0));
        }
        state.controllerReady = true;
        turn(0);
    }
    void turn(uint64_t at) {
        now = at;
        CHECK(owner.service(at, OwnerRig::budget()));
        policy.service(state, stats, at);
    }
    void settings(const E::NodePolicy& p, unsigned slot = 0) {
        CHECK(policy.stage(slot, p) && policy.apply(slot, now, true));
    }
    void heartbeat(uint8_t value, uint64_t at, unsigned slot = 0) {
        auto frame = OwnerRig::frame(0x701 + slot, 1);
        frame.data[0] = value;
        wire.push(frame, at);
        turn(at);
    }
    void emergency(uint16_t code, uint64_t at) {
        auto frame = OwnerRig::frame(0x81, 8);
        frame.data[0] = uint8_t(code);
        frame.data[1] = uint8_t(code >> 8);
        wire.push(frame, at);
        turn(at);
    }
    O::RequestId start(O::SequenceId& sequence, uint64_t at) {
        const auto channel = OwnerRig::route();
        CHECK(owner.beginSequence(channel.binding, 1, at, sequence));
        CHECK(owner.beginOperation(sequence, 10, at + 200, at));
        O::BusRequest request;
        request.sequence = sequence;
        auto& t = request.transfer;
        t.channel = channel;
        t.operation = 10;
        t.request = t.step = 1;
        t.index = 0x2345;
        t.readEffect = C::SdoReadEffect::REVIEWED_NON_CHANGING;
        t.size = 4;
        t.responseTimeoutUs = 10;
        t.deadlineUs = at + 200;
        O::RequestId id;
        CHECK(owner.admit(request, at, id) == O::BusAdmission::ACCEPTED);
        return id;
    }
    void retire(O::RequestId id, O::SequenceId sequence, O::EvidenceClass evidence) {
        const auto* completion = owner.result(id);
        CHECK(completion && completion->evidence == evidence);
        CHECK(owner.release(id));
        CHECK(owner.releaseSequence(sequence));
    }
    const E::NodeStatus& row() { return *policy.status(0); }
    void logical(O::EvidenceClass result, uint64_t at) {
        CHECK(policy.beginManaged(0, at));
        CHECK(policy.endManaged(0, result, result == O::EvidenceClass::NO_ANSWER ?
              M::Status(M::Err::PROTOCOL_ERROR, int(C::SdoOutcome::TIMEOUT), "response timeout") : M::Ok(), at));
        turn(at);
    }
    unsigned events(SupervisorEventKind kind) const {
        unsigned found = 0;
        E::SupervisorEvent ev;
        uint64_t last = 0;
        for (unsigned i = 0; i < policy.eventCount(); ++i) {
            CHECK(policy.event(i, ev) && ev.sequence > last);
            last = ev.sequence;
            if (ev.kind == kind) ++found;
        }
        CHECK(!policy.event(policy.eventCount(), ev));
        return found;
    }
};
void thresholdsAndProbes() {
    Rig r;
    E::NodePolicy p = *r.policy.policy(0);
    CHECK(E::validateNodePolicy(p) && p.degradedAfter == 2 && p.offlineAfter == 5);
    p.probeIntervalUs = 20;
    r.settings(p);
    for (unsigned i = 1; i <= 5; ++i) {
        r.logical(O::EvidenceClass::NO_ANSWER, i);
        CHECK(r.row().misses == i && r.row().timeouts == i && r.row().consecutiveMisses == i);
        CHECK(r.row().presence == (i == 1 ? Presence::UNKNOWN : i == 5 ? Presence::OFFLINE : Presence::DEGRADED));
    }
    CHECK(r.policy.unavailable(0) && r.policy.probeDue(0, 5));
    r.policy.probeAttempted(0, 5);
    CHECK(!r.policy.probeDue(0, 24) && r.policy.probeDue(0, 25));
    r.policy.probeAttempted(0, 1000);
    CHECK(!r.policy.probeDue(0, 1019) && r.policy.probeDue(0, 1020));
    CHECK(r.events(SupervisorEventKind::DEGRADED) == 1 && r.events(SupervisorEventKind::OFFLINE) == 1);
    r.heartbeat(5, 1021);
    CHECK(r.row().presence == Presence::ONLINE && !r.row().consecutiveMisses && !r.policy.unavailable(0));
    CHECK(r.events(SupervisorEventKind::RETURNED) == 1 && !r.policy.probeDue(0, 2000));
    if (NODES == 2) CHECK(r.policy.status(1)->presence == Presence::UNKNOWN && !r.policy.status(1)->misses);
    CHECK(r.policy.status(NODES) == nullptr && !r.policy.unavailable(NODES));
}
// A timed-out read leaves its route unresolved, and ordinary work there is refused before it is sent.
// Once the owner's own marker has failed, the probe's marker is the row's only path back, so it is due
// at Degraded as well as Offline (the 2026-12-07 S2 unplug stayed Degraded), at the probe interval, and
// only under ACCEPTED_RISK_WITH_MARKER with no owner step pending.
void unresolvedRouteProbes() {
    Rig r;
    E::NodePolicy p = *r.policy.policy(0);
    p.probeIntervalUs = 40;
    p.responseTimeoutUs = 10;
    r.settings(p);
    const auto binding = OwnerRig::route().binding;
    O::SequenceId seq;
    const auto id = r.start(seq, 1);
    r.turn(1);
    r.turn(2);
    r.turn(20);
    r.retire(id, seq, O::EvidenceClass::NO_ANSWER);
    CHECK(r.services.unresolved(0) && r.row().misses == 1 && r.row().presence == Presence::UNKNOWN);
    // The owner's own step goes first: no probe while it is armed.
    CHECK(r.row().resyncPending && !r.policy.probeDue(0, 20) && !r.policy.probeDue(0, 500));
    uint64_t at = 20;
    for (unsigned i = 0; i < 100 && r.row().misses < 2; ++i) r.turn(++at);
    unsigned markers = 0;
    for (unsigned i = 0; i < r.wire.sentCount; ++i) markers += OwnerRig::isMarkerRead(r.wire.sent[i], 0x601);
    CHECK(markers == 1 && r.row().presence == Presence::DEGRADED && r.row().consecutiveMisses == 2);
    CHECK(r.services.unresolved(0) && !r.row().resyncPending && !r.row().reuseStopped);
    // Due now, although the row is not Offline; the policy reads the owner's actual reuse setting.
    CHECK(r.policy.probeDue(0, at));
    CHECK(OwnerRig::keepQuarantine(r.owner, OwnerRig::route(), at) && !r.policy.probeDue(0, at));
    O::SdoReuse reuse;
    reuse.policy = O::SdoReusePolicy::ACCEPTED_RISK_WITHOUT_MARKER;
    CHECK(r.owner.setSdoReuse(binding, reuse, at) && !r.policy.probeDue(0, at));
    CHECK(r.owner.setSdoReuse(binding, O::SdoReuse(), at) && r.policy.probeDue(0, at));
    r.policy.probeAttempted(0, at);
    CHECK(!r.policy.probeDue(0, at + 39) && r.policy.probeDue(0, at + 40));
    CHECK(r.policy.beginManaged(0, at + 40) && !r.policy.probeDue(0, at + 80));
    CHECK(r.policy.endManaged(0, O::EvidenceClass::LOCAL_END, M::Ok(), at + 80));
    CHECK(r.row().misses == 2 && r.policy.probeDue(0, at + 80));
    r.turn(at + 81);
    p.enabled = false;
    r.settings(p);
    r.turn(at + 82);
    CHECK(r.row().presence == Presence::DISABLED && !r.policy.probeDue(0, at + 200));
}
// Under ACCEPTED_RISK_WITHOUT_MARKER the owner settles the timed-out route and reopens it itself: the
// row stays usable, so no marker probe is ever due on it.
void settledRouteNeedsNoProbe() {
    Rig r;
    E::NodePolicy p = *r.policy.policy(0);
    p.probeIntervalUs = 40;
    p.reusePolicy = O::SdoReusePolicy::ACCEPTED_RISK_WITHOUT_MARKER;
    r.settings(p);
    O::SequenceId seq;
    const auto id = r.start(seq, 1);
    r.turn(1);
    r.turn(2);
    r.turn(20);
    r.retire(id, seq, O::EvidenceClass::NO_ANSWER);
    uint64_t at = 20;
    for (unsigned i = 0; i < 100 && r.services.unresolved(0); ++i) {
        r.turn(++at);
        CHECK(!r.policy.probeDue(0, at));
    }
    unsigned markers = 0;
    for (unsigned i = 0; i < r.wire.sentCount; ++i) markers += OwnerRig::isMarkerRead(r.wire.sent[i], 0x601);
    CHECK(!r.services.unresolved(0) && !markers && r.row().misses == 1 && !r.policy.probeDue(0, at + 1000));
}
void serviceEvidenceAndLocalEnds() {
    Rig r;
    O::SequenceId seq;
    auto id = r.start(seq, 0);
    r.turn(0);
    CHECK(r.row().attemptKnown && r.row().lastAttemptUs == 0);
    auto reply = OwnerRig::uploadReply4(0x581, 0x2345, 0, 22);
    r.wire.push(reply, 1);
    r.turn(1);
    r.retire(id, seq, O::EvidenceClass::ANSWERED);
    CHECK(r.row().success == 1 && r.row().lastSuccessUs == 1 && r.row().presence == Presence::ONLINE);
    id = r.start(seq, 2);
    r.turn(2);
    reply.data[0] = 0x80;
    r.wire.push(reply, 3);
    r.turn(3);
    r.retire(id, seq, O::EvidenceClass::ANSWERED_WITH_ERROR);
    CHECK(r.row().presence == Presence::DEGRADED && r.row().errors == 1 && !r.row().misses);
    CHECK(r.row().lastError.detail == int(C::SdoOutcome::SERVER_ABORT) && r.row().lastErrorUs == 3);
    id = r.start(seq, 4);
    CHECK(r.owner.cancel(id, 4) == O::Cancel::CANCELLED);
    r.turn(4);
    r.retire(id, seq, O::EvidenceClass::LOCAL_END);
    CHECK(r.row().misses == 0 && r.row().errors == 1 && r.row().lastAttemptUs == 4);
    id = r.start(seq, 5);
    r.turn(16);
    r.retire(id, seq, O::EvidenceClass::LOCAL_END);
    CHECK(!r.row().timeouts && r.row().lastAttemptUs == 5);
    CHECK(r.owner.clearStats());
    r.turn(17);
    CHECK(r.row().errors == 1 && r.row().success == 1 && r.row().lastAttemptUs == 5);
    // A group masks an admitted, physically confirmed read timeout, including after clearStats.
    id = r.start(seq, 18);
    CHECK(r.policy.beginManaged(0, 18));
    r.turn(18);
    r.turn(19);
    r.turn(30);
    CHECK(r.owner.result(id) && r.owner.result(id)->evidence == O::EvidenceClass::NO_ANSWER);
    CHECK(!r.row().misses && !r.row().timeouts);
    r.policy.repeated(0, 31);
    CHECK(r.policy.endManaged(0, O::EvidenceClass::NO_ANSWER,
          M::Status(M::Err::PROTOCOL_ERROR, int(C::SdoOutcome::TIMEOUT), "read timeout"), 32));
    r.turn(32);
    CHECK(r.row().misses == 1 && r.row().timeouts == 1 && r.row().repeats == 1);
    CHECK(!r.policy.endManaged(0, O::EvidenceClass::NO_ANSWER, M::Ok(), 32));
    CHECK(r.owner.clearStats());
    r.turn(33);
    CHECK(r.row().misses == 1);
}
void customPolicyAndStaging() {
    Rig r;
    E::NodePolicy p = *r.policy.policy(0);
    p.degradedAfter = 0;
    CHECK(!r.policy.stage(0, p));
    p.degradedAfter = p.offlineAfter;
    CHECK(!E::validateNodePolicy(p));
    p.degradedAfter = 1;
    p.offlineAfter = 2;
    p.motionRetries = 1;
    CHECK(!E::validateNodePolicy(p));
    p.motionRetries = 0;
    p.otherRetries = 1;
    CHECK(!E::validateNodePolicy(p));
    p.otherRetries = 0;
    p.readRetries = 4;
    CHECK(!E::validateNodePolicy(p));
    p.readRetries = 2;
    p.responseTimeoutUs = 321;
    p.reusePolicy = O::SdoReusePolicy::NONE;
    const auto generation = r.row().evidenceGeneration;
    O::SequenceId seq;
    const auto id = r.start(seq, 0);
    CHECK(r.policy.stage(0, p) && r.policy.stagedPolicy(0)->readRetries == 2);
    CHECK(!r.policy.apply(0, 0, true));
    CHECK(r.policy.policy(0)->responseTimeoutUs == M::DEFAULT_RESPONSE_TIMEOUT_US);
    CHECK(r.owner.cancel(id, 0) == O::Cancel::CANCELLED);
    r.turn(0);
    r.retire(id, seq, O::EvidenceClass::LOCAL_END);
    CHECK(!r.policy.apply(0, 0, false) && r.policy.apply(0, 0, true));
    O::SdoReuse reuse;
    M::TimingPolicy timing;
    CHECK(r.owner.sdoReuse(OwnerRig::route().binding, reuse) && reuse.policy == p.reusePolicy);
    CHECK(r.owner.timing(OwnerRig::route().binding, timing) && timing.responseTimeoutUs == 321);
    CHECK(r.row().evidenceGeneration > generation && !r.policy.stagedPolicy(0));
    r.logical(O::EvidenceClass::NO_ANSWER, 1);
    CHECK(r.row().presence == Presence::DEGRADED);
    r.logical(O::EvidenceClass::NO_ANSWER, 2);
    CHECK(r.row().presence == Presence::OFFLINE);
    r.logical(O::EvidenceClass::ANSWERED, 3);
    CHECK(r.row().presence == Presence::ONLINE && r.row().success == 1);
    p.enabled = false;
    r.settings(p);
    r.turn(4);
    CHECK(r.row().presence == Presence::DISABLED && !r.policy.beginManaged(0, 4) && !r.policy.probeDue(0, 200));
}
void lifecycleWhileFrozen() {
    Rig r(true);
    r.heartbeat(5, 1);
    const uint32_t first = r.row().nodeGeneration;
    CHECK(r.row().presence == Presence::ONLINE && r.row().seenKnown);
    CHECK(r.owner.reportController(C::ControllerState::BUS_OFF, 2));
    r.state.controllerReady = false;
    r.turn(2);
    CHECK(r.row().notObserved && r.row().nodeGeneration > first && r.row().presence == Presence::ONLINE);
    O::RecoveryId ticket;
    CHECK(r.owner.recover(3, 20, ticket));
    r.turn(3);
    auto budget = OwnerRig::budget();
    budget.recovery = 1;
    CHECK(r.owner.service(4, budget));
    CHECK(r.owner.recoveryResult(ticket) && !r.owner.resources().inhibited);
    r.policy.service(r.state, r.stats, 4);
    const uint32_t generation = r.row().evidenceGeneration;
    r.state.controllerReady = true;
    r.turn(5);
    CHECK(!r.row().notObserved && !r.row().seenKnown && !r.row().stale && !r.row().consecutiveMisses);
    CHECK(r.row().presence == Presence::UNKNOWN && r.row().evidenceGeneration == generation);
    auto frame = OwnerRig::frame(0x701, 1);
    frame.data[0] = 5;
    r.wire.push(frame, 6, r.owner.controllerEpoch());
    r.turn(6);
    CHECK(r.row().presence == Presence::ONLINE && r.row().seenKnown && r.row().lastSeenUs == 6);
    r.state.controllerReady = false;
    r.turn(7);
    r.state.controllerReady = true;
    r.turn(8);
    CHECK(r.row().presence == Presence::ONLINE && r.row().lastSeenUs == 6);
}
enum class Capture { EQUAL, STRADDLE, UNKNOWN, AFTER, AFTER_INTERVAL };
void replyAtBoundary(Rig& r, Capture capture, bool abort = false) {
    const uint64_t boundary = r.services.node(0)->boundaryUs;
    const uint64_t first = capture == Capture::AFTER || capture == Capture::AFTER_INTERVAL
                               ? boundary + 1 : boundary;
    auto reply = OwnerRig::uploadReply4(0x581, 0x2345, 0, abort ? 0x06020000 : 22);
    if (abort) reply.data[0] = 0x80;
    r.wire.push(reply, first, r.owner.controllerEpoch());
    auto& pending = r.wire.incoming[r.wire.rxWrite - 1];
    pending.receivedTimeKnown = capture == Capture::EQUAL || capture == Capture::AFTER;
    if (capture == Capture::STRADDLE || capture == Capture::AFTER_INTERVAL) {
        pending.receiveBoundsKnown = true;
        pending.receivedEarliestUs = first;
        pending.receivedLatestUs = 6;
    }
}
void delayedReplyAtBoundary(Capture capture) {
    Rig r(true);
    r.emergency(0x2310, 1);
    auto& snapshot = r.state.axes[0];
    snapshot.configured = snapshot.fault = true;
    snapshot.binding = r.row().binding;
    snapshot.nodeGeneration = r.row().nodeGeneration;
    CHECK(r.row().presence == Presence::DEGRADED && r.row().fault && r.row().lastSeenUs == 1);
    CHECK(r.owner.reportController(C::ControllerState::BUS_OFF, 2));
    r.turn(2);
    CHECK(r.row().notObserved && r.row().fault && r.row().presence == Presence::DEGRADED);
    O::RecoveryId ticket;
    CHECK(r.owner.recover(3, 20, ticket));
    auto budget = OwnerRig::budget();
    budget.recovery = 1;
    CHECK(r.owner.service(4, budget) && r.owner.recoveryResult(ticket));
    r.turn(5);
    const auto* node = r.services.node(0);
    CHECK(node->strictBoundary && node->boundaryUs == 3);
    CHECK(node->route.generation != snapshot.nodeGeneration);
    CHECK(!r.row().notObserved && !r.row().fault && !r.row().seenKnown);
    CHECK(r.row().presence == Presence::UNKNOWN && !r.row().misses && !r.wire.sentCount);

    // Delivery after recovery cannot make a capture tied to the boundary current.
    replyAtBoundary(r, capture);
    r.turn(6);
    O::Health raw;
    CHECK(r.owner.health(r.row().binding, raw) && raw.lastResponseKnown && raw.lastResponseUs == 6);
    const bool current = capture == Capture::AFTER || capture == Capture::AFTER_INTERVAL;
    CHECK(r.row().seenKnown == current);
    CHECK(r.row().presence == (current ? Presence::ONLINE : Presence::UNKNOWN));
    CHECK(!r.wire.sentCount && r.services.unresolved(0));
}
enum class Reply { SUCCESS, ABORT, TYPED_REJECTION };
void settledReplyAtBoundary(Capture capture, bool managed, Reply result) {
    Rig r(true);
    CHECK(r.owner.reportController(C::ControllerState::BUS_OFF, 2));
    O::RecoveryId ticket;
    CHECK(r.owner.recover(3, 20, ticket));
    auto budget = OwnerRig::budget();
    budget.recovery = 1;
    CHECK(r.owner.service(3, budget) && r.owner.recoveryResult(ticket));
    r.turn(3);
    CHECK(r.row().presence == Presence::UNKNOWN && r.services.node(0)->boundaryUs == 3);
    O::SequenceId seq;
    const auto id = r.start(seq, 3);
    if (managed) CHECK(r.policy.beginManaged(0, 3));
    r.turn(3);
    CHECK(r.wire.sentCount == 1 && OwnerRig::sdoFrame(r.wire.sent[0], 0x601, 0x40, 0x2345, 0));
    const bool abort = result == Reply::ABORT;
    replyAtBoundary(r, capture, abort);
    r.turn(6);
    // See network_receive_time::recoveryClearsBoundedQualification. Settling
    // the service need not qualify the response as current presence.
    using O::EvidenceClass;
    r.retire(id, seq, abort ? EvidenceClass::ANSWERED_WITH_ERROR : EvidenceClass::ANSWERED);
    const bool failed = result != Reply::SUCCESS;
    if (managed) {
        M::Status error = M::Ok();
        if (abort)
            error = M::Status(M::Err::PROTOCOL_ERROR, int(C::SdoOutcome::SERVER_ABORT), "abort");
        else if (failed)
            error = M::Status(M::Err::INVALID_CONFIG, int(M::ReadError::STATE), "typed rejection");
        const auto evidence = failed ? EvidenceClass::ANSWERED_WITH_ERROR : EvidenceClass::ANSWERED;
        CHECK(r.policy.endManaged(0, evidence, error, 7));
    }
    r.turn(8);
    O::Health raw;
    CHECK(r.owner.health(r.row().binding, raw) && raw.lastResponseUs == 6);
    CHECK(raw.totalSuccess == unsigned(!abort) && raw.totalErrors == unsigned(abort));
    const bool current = capture == Capture::AFTER || capture == Capture::AFTER_INTERVAL;
    CHECK(r.services.node(0)->sdo.present == current);
    CHECK(r.row().seenKnown == current && r.row().success == unsigned(current && !failed));
    CHECK(r.row().errors == unsigned(current && failed) && !r.row().misses);
    const auto answered = failed ? Presence::DEGRADED : Presence::ONLINE;
    CHECK(r.row().presence == (current ? answered : Presence::UNKNOWN));
    CHECK(r.wire.sentCount == 1);
}
void runtimeFaultRequiresCurrentNode() {
    Rig r;
    r.heartbeat(5, 1);
    auto& snapshot = r.state.axes[0];
    snapshot.configured = snapshot.fault = true;
    snapshot.binding = r.row().binding;
    snapshot.nodeGeneration = r.row().nodeGeneration;
    r.heartbeat(0, 2);
    CHECK(r.row().nodeGeneration != snapshot.nodeGeneration);
    CHECK(!r.row().fault && r.row().presence == Presence::ONLINE);
    CHECK(r.row().lastSeenUs == 2 && r.services.node(0)->boundaryUs == 2);
    snapshot.nodeGeneration = r.row().nodeGeneration;
    ++snapshot.binding.bindingGeneration;
    r.turn(3);
    CHECK(!r.row().fault && r.row().presence == Presence::ONLINE);
    snapshot.binding = r.row().binding;
    r.turn(4);
    CHECK(r.row().fault && r.row().presence == Presence::DEGRADED);
    CHECK(!r.wire.sentCount);
}
void missedAfterUnobservedAbort(Capture capture, bool interveningSuccess) {
    Rig r(true);
    O::RecoveryId ticket;
    CHECK(r.owner.recover(3, 20, ticket));
    auto budget = OwnerRig::budget();
    budget.recovery = 1;
    CHECK(r.owner.service(3, budget) && r.owner.recoveryResult(ticket));
    r.turn(3);
    O::SequenceId seq;
    auto id = r.start(seq, 3);
    CHECK(r.owner.service(3, budget));
    replyAtBoundary(r, capture, true);
    CHECK(r.owner.service(6, budget));
    r.retire(id, seq, O::EvidenceClass::ANSWERED_WITH_ERROR);
    if (interveningSuccess) {
        id = r.start(seq, 7);
        CHECK(r.owner.service(7, budget));
        r.wire.push(OwnerRig::uploadReply4(0x581, 0x2345, 0, 22), 8, r.owner.controllerEpoch());
        CHECK(r.owner.service(8, budget));
        r.retire(id, seq, O::EvidenceClass::ANSWERED);
    }
    // Sample all terminals together. A miss cannot supply the abort's time, code or capture.
    id = r.start(seq, 8);
    CHECK(r.owner.service(8, budget) && r.owner.service(9, budget));
    r.turn(18);
    r.retire(id, seq, O::EvidenceClass::NO_ANSWER);
    const bool validAbort = capture == Capture::AFTER;
    CHECK(r.row().seenKnown == (interveningSuccess || validAbort));
    if (r.row().seenKnown) CHECK(r.row().lastSeenUs == (interveningSuccess ? 8u : 6u));
    CHECK(r.row().presence == (interveningSuccess ? Presence::ONLINE :
                               validAbort ? Presence::DEGRADED : Presence::UNKNOWN));
    CHECK(r.row().errors == unsigned(validAbort) && r.row().success == unsigned(interveningSuccess));
    CHECK(r.row().misses == 1 && r.row().timeouts == 1 && r.row().lastErrorUs == 18);
}
void mixedCaptures(bool abort, bool validFirst) {
    Rig r(true);
    O::RecoveryId ticket;
    CHECK(r.owner.recover(3, 20, ticket));
    auto budget = OwnerRig::budget();
    budget.recovery = 1;
    CHECK(r.owner.service(3, budget) && r.owner.recoveryResult(ticket));
    r.turn(3);
    O::SequenceId seq;
    const auto evidence = abort ? O::EvidenceClass::ANSWERED_WITH_ERROR : O::EvidenceClass::ANSWERED;
    auto id = r.start(seq, 3);
    CHECK(r.owner.service(3, budget));
    replyAtBoundary(r, validFirst ? Capture::AFTER : Capture::EQUAL, abort);
    CHECK(r.owner.service(6, budget));
    r.retire(id, seq, evidence);
    id = r.start(seq, 7);
    CHECK(r.owner.service(7, budget));
    auto reply = OwnerRig::uploadReply4(0x581, 0x2345, 0, abort ? 0x06020000 : 22);
    if (abort) reply.data[0] = 0x80;
    r.wire.push(reply, 8, r.owner.controllerEpoch());
    r.wire.incoming[r.wire.rxWrite - 1].receivedTimeKnown = !validFirst;
    r.turn(8);
    r.retire(id, seq, evidence);
    O::Health raw;
    CHECK(r.owner.health(r.services.channel(0)->binding, raw));
    CHECK(raw.totalErrors + raw.totalSuccess == 2 && raw.lastResponseUs == 8);
    CHECK(r.row().seenKnown && r.row().lastSeenUs == (validFirst ? 6u : 8u));
    CHECK(r.row().success == unsigned(!abort) && r.row().errors == unsigned(abort));
    CHECK(r.row().presence == (abort ? Presence::DEGRADED : Presence::ONLINE));
}
void skippedObservationBeforeRecovery(bool upload, bool sameTick, bool heartbeat = false) {
    Rig r(true);
    r.heartbeat(5, 1);
    // Both the observation and the controller recovery fall between two policy samples.
    if (upload) {
        O::SequenceId seq;
        const auto id = r.start(seq, 1);
        CHECK(r.owner.service(1, OwnerRig::budget()));
        r.wire.push(OwnerRig::uploadReply4(0x581, 0x2345, 0, 22), 2);
        CHECK(r.owner.service(2, OwnerRig::budget()));
        r.retire(id, seq, O::EvidenceClass::ANSWERED);
    } else {
        auto boot = OwnerRig::frame(0x701, 1);
        boot.data[0] = 0;
        r.wire.push(boot, 2);
        CHECK(r.owner.service(2, OwnerRig::budget()));
    }
    CHECK(r.owner.reportController(C::ControllerState::BUS_OFF, sameTick ? 2 : 3));
    O::RecoveryId ticket;
    CHECK(r.owner.recover(sameTick ? 2 : 4, 20, ticket));
    auto budget = OwnerRig::budget();
    budget.recovery = 1;
    CHECK(r.owner.service(sameTick ? 2 : 4, budget));
    CHECK(r.owner.service(sameTick ? 2 : 5, budget));
    CHECK(r.owner.recoveryResult(ticket) && !r.owner.resources().inhibited);
    if (heartbeat) {
        auto beat = OwnerRig::frame(0x701, 1);
        beat.data[0] = 5;
        r.wire.push(beat, 6, r.owner.controllerEpoch());
    }
    r.turn(6);
    CHECK(r.services.node(0)->boundaryUs == (sameTick ? 2u : 4u));
    CHECK(r.row().seenKnown == heartbeat && r.row().presence == (heartbeat ? Presence::ONLINE : Presence::UNKNOWN));
    CHECK(!r.events(SupervisorEventKind::BOOTUP));
}
void busAndApplicationHealth() {
    Rig r;
    E::NodePolicy p = *r.policy.policy(0);
    p.bootGraceUs = 100;
    p.staleAgeUs = 2;
    p.eventIntervalUs = 15;
    r.settings(p);
    if (NODES == 2) {
        E::NodePolicy optional = *r.policy.policy(1);
        optional.role = E::SupervisorRole::OPTIONAL;
        r.settings(optional, 1);
    }
    CHECK(r.policy.aggregate(1) == Presence::ONLINE && r.policy.aggregate(100) == Presence::UNKNOWN);
    r.emergency(0x2310, 2);
    CHECK(r.row().presence == Presence::DEGRADED && r.row().fault && !r.row().misses && !r.row().success);
    CHECK(r.policy.aggregate(2) == Presence::DEGRADED);
    r.emergency(0, 3);
    r.emergency(0x2310, 4);
    CHECK(r.row().fault && r.row().suppressedByKind[unsigned(SupervisorEventKind::EMCY)] == 2);
    r.emergency(0, 5);
    CHECK(!r.row().fault && r.row().presence == Presence::ONLINE);
    r.turn(7);
    CHECK(!r.row().stale);
    r.turn(8);
    CHECK(r.row().stale && r.row().staleCount == 1 && r.row().presence == Presence::ONLINE && r.row().misses == 0);
    r.turn(9);
    CHECK(r.row().staleCount == 1 && r.policy.aggregate(9) == Presence::DEGRADED);
    r.heartbeat(5, 10);
    CHECK(!r.row().stale);
    E::ConsoleBusEvidence sample;
    sample.previousKnown = sample.statusKnown = true;
    sample.readUs = 1000010;
    sample.previousReadUs = 10;
    sample.state = E::ConsoleBusState::PASSIVE;
    sample.busErrorsDelta = 3;
    r.policy.setBusPolicy(2, 20);
    r.policy.observeBus(sample);
    r.turn(sample.readUs);
    CHECK(r.policy.bus().presence == Presence::DEGRADED && r.policy.bus().cause == SupervisorCause::BUS_ERRORS);
    CHECK(r.row().presence == Presence::ONLINE && !r.row().misses);
    CHECK(r.events(SupervisorEventKind::ERROR_PASSIVE) == 1);
    sample.previousReadUs = sample.readUs;
    sample.readUs += 1000000;
    sample.state = E::ConsoleBusState::ACTIVE;
    sample.busErrorsDelta = 2;
    r.policy.observeBus(sample);
    r.turn(sample.readUs);
    CHECK(r.policy.bus().presence == Presence::ONLINE);
    CHECK(r.owner.reportController(C::ControllerState::BUS_OFF, ++r.now));
    r.turn(r.now);
    CHECK(r.policy.bus().presence == Presence::OFFLINE && r.row().notObserved && r.row().presence == Presence::ONLINE);
    r.turn(++r.now);
    CHECK(r.events(SupervisorEventKind::BUS_OFF) == 1 && !r.row().misses);
    ++r.stats.command.overflow;
    r.turn(++r.now);
    ++r.stats.command.overflow;
    r.turn(++r.now);
    CHECK(r.events(SupervisorEventKind::OVERFLOW) == 1 && r.policy.bus().suppressed >= 1);
}
void clearBetweenSamplesAndDelayedInspection() {
    Rig r;
    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        const uint64_t at = 1 + attempt * 5;
        O::SequenceId seq;
        const auto id = r.start(seq, at);
        CHECK(r.owner.service(at, OwnerRig::budget()));
        r.wire.push(OwnerRig::uploadReply4(0x581, 0x2345, 0, 3), at + 1);
        r.turn(at + 1);
        r.retire(id, seq, O::EvidenceClass::ANSWERED);
        CHECK(r.row().success == attempt + 1);
        CHECK(r.owner.clearStats());
    }
    E::NodePolicy p = *r.policy.policy(0);
    p.staleAgeUs = 2;
    r.settings(p);
    O::SequenceId seq;
    const auto id = r.start(seq, 8);
    CHECK(r.policy.beginManaged(0, 8));
    r.turn(8);
    r.wire.push(OwnerRig::uploadReply4(0x581, 0x2345, 0, 4), 9);
    r.turn(9);
    CHECK(r.row().success == 2);
    r.retire(id, seq, O::EvidenceClass::ANSWERED);
    r.turn(20);
    CHECK(r.policy.endManaged(0, O::EvidenceClass::ANSWERED, M::Ok(), 20));
    r.turn(20);
    CHECK(r.row().success == 3 && r.row().lastSuccessUs == 9 && r.row().lastSeenUs == 9 && r.row().stale);
    CHECK(r.policy.beginManaged(0, 21));
    CHECK(r.policy.endManaged(0, O::EvidenceClass::ANSWERED_WITH_ERROR,
          M::Status(M::Err::INVALID_CONFIG, int(M::ReadError::STATE), "invalid typed reply"), 21));
    CHECK(r.row().errors == 1 && !r.row().timeouts);
}
void discoveryRespectsEveryTarget() {
    if (NODES < 2) return;
    Rig r;
    E::ProbePlatform platform{E::ProbeCallbacks()};
    E::ProbeApp app(r.owner, platform);
    E::ProbeDevice device(app, r.owner, r.services);
    E::SupervisedTransfer transfers[NODES];
    app.attachTransferSupervisor(r.policy, transfers, NODES);
    E::HostInterfaceFacts facts;
    facts.interfaceId = OwnerRig::route().binding.endpoint.bus;
    facts.bitrateBitsPerSecond = 1000000;
    facts.interfaceKnown = facts.bitrateKnown = true;
    CHECK(app.setHostInterfaceFacts(facts));
    CHECK(device.selectSlot(0));
    const uint8_t both[] = {0, 1};
    const auto options = device.readOptions(M::LICHUAN_C::ReadKind::PROBE);
    auto p = *r.policy.policy(1);
    p.enabled = false;
    r.settings(p, 1);
    CHECK(app.nodeWorkAllowed(1) && !app.nodeWorkAllowed(2) && !app.nodeWorkAllowed(0));
    CHECK(!device.discover(E::DiscoveryMode::PROBE, both, 2, 0, 1000000, options));
    C::NmtRequestId nmt;
    CHECK(!device.requestNmt(C::NmtCommand::START, true, 1, 0, 1000, nmt) && !r.wire.sentCount);
    p.enabled = true;
    p.degradedAfter = 1;
    p.offlineAfter = 2;
    r.settings(p, 1);
    for (unsigned i = 0; i < 2; ++i) {
        CHECK(r.policy.beginManaged(1, i));
        CHECK(r.policy.endManaged(1, O::EvidenceClass::NO_ANSWER, M::Status(M::Err::PROTOCOL_ERROR, 0, "test"), i));
        r.turn(i);
    }
    CHECK(r.policy.unavailable(1) && app.nodeWorkAllowed(1) && !app.nodeWorkAllowed(2));
    CHECK(!device.discover(E::DiscoveryMode::IDENTITY, both, 2, 2, 1000000, options));
    M::LICHUAN_C::ReadTarget target;
    CHECK(device.target(1, target));
    CHECK(!app.requestDiscoveryRead(M::LICHUAN_C::ReadKind::PROBE, target, 2, 1000000, options));
    CHECK(!app.requestStartupReadAt(M::LICHUAN_C::ReadKind::STATE, target, 2, 1000000, options, 1));
    CHECK(device.discover(E::DiscoveryMode::PASSIVE, both, 2, 2, 1000000, options));
    CHECK(!r.wire.sentCount && r.policy.probeDue(1, 2));
}
void inventoryAndEvents() {
    OwnerRig::WireBase wire;
    C::SdoClient services;
    O::CanBusOwner owner(services, wire.plumbing(), 11);
    E::ProbePlatform platform{E::ProbeCallbacks()};
    E::ProbeApp app(owner, platform);
    E::RuntimeNodeTable table(owner, services, app);
    E::NodeSupervisorSlot rows[NODES];
    E::SupervisorEvent trace[2];
    E::NodeSupervisor policy(owner, services, rows, NODES, trace, 2);
    policy.attachInventory(&table);
    E::CanRuntimeStatus state;
    state.controllerReady = true;
    E::CanRuntimeStats stats;
    E::HostInterfaceFacts facts;
    facts.bitrateKnown = facts.interfaceKnown = true;
    facts.interfaceId = 1;
    facts.bitrateBitsPerSecond = 1000000;
    CHECK(app.setHostInterfaceFacts(facts));
    CHECK(table.setEnabled(0, false, 0));
    policy.service(state, stats, 0);
    CHECK(policy.status(0)->configured && policy.status(0)->presence == Presence::DISABLED && !services.channel(0));
    auto p = *policy.policy(0);
    p.role = E::SupervisorRole::OPTIONAL;
    CHECK(policy.stage(0, p) && policy.apply(0, 0, true));
    p.responseTimeoutUs = 444;
    CHECK(policy.stage(0, p) && !policy.apply(0, 0, true) && policy.stagedPolicy(0));
    CHECK(table.setEnabled(0, true, 1));
    policy.service(state, stats, 1);
    CHECK(policy.apply(0, 1, true) && policy.policy(0)->responseTimeoutUs == 444);
    CHECK(table.setRole(0, E::NodeRole::MONITOR_ONLY, 2));
    policy.service(state, stats, 2);
    CHECK(policy.status(0)->monitorOnly && !policy.probeDue(0, 2) && wire.sentCount == 0);

    // Empty transport recovery callbacks close with FAILED immediately, retaining an operator result.
    O::RecoveryId restart;
    CHECK(owner.recover(3, 100, restart));
    policy.service(state, stats, 3);
    CHECK(owner.recoveryResult(restart) && policy.eventCount() == 2);
    uint64_t when = 88;
    uint32_t suppressed = 77;
    CHECK(!policy.eventTiming(0, SupervisorEventKind::RECOVERY_STARTED, when, suppressed) && when == 88 && suppressed == 77);
    CHECK(policy.eventTiming(UINT32_MAX, SupervisorEventKind::RECOVERY_STARTED, when, suppressed) && when == 3 && !suppressed);
    policy.service(state, stats, 4);
    CHECK(policy.eventCount() == 2);
    CHECK(policy.eventTiming(UINT32_MAX, SupervisorEventKind::RECOVERY_FAILED, when, suppressed) && !suppressed);
    stats.command.overflow = 3;
    policy.service(state, stats, 5);
    CHECK(policy.bus().overwritten == 1 && policy.eventCount() == 2);
    E::SupervisorEvent ev;
    CHECK(policy.event(1, ev) && ev.kind == SupervisorEventKind::OVERFLOW && ev.occurrences == 3 && ev.sequence == 3);
    stats.command.overflow += 2;
    policy.service(state, stats, 6);
    CHECK(policy.eventTiming(UINT32_MAX, SupervisorEventKind::OVERFLOW, when, suppressed) && when == 5 && suppressed == 2);
    CHECK(owner.releaseRecovery(restart));
    CHECK(owner.recover(7, 100, restart));
    policy.service(state, stats, 7);
    CHECK(policy.eventTiming(UINT32_MAX, SupervisorEventKind::RECOVERY_STARTED, when, suppressed) && when == 3 && suppressed == 1);
    policy.service(state, stats, 8);
    CHECK(policy.eventTiming(UINT32_MAX, SupervisorEventKind::RECOVERY_FAILED, when, suppressed) && suppressed == 1);
    CHECK(!policy.bus().owner.recoveries && policy.bus().owner.recoveriesFailed == 2);
}
void rollingHistoryAndQueueLoss() {
    Rig r;
    E::CanRuntimeDetail::IngressState ingress;
    E::CanEvent notification;
    notification.kind = E::CanEventKind::STATE;
    notification.channel = 0;
    for (unsigned i = 0; i < E::CAN_EVENT_CAPACITY + 2; ++i)
        E::canRuntimeNotify(ingress, notification);
    for (unsigned i = 0; i < O::CanBusOwner::TRACE_CAPACITY + 2; ++i)
        r.heartbeat(5, r.now + 1);
    r.stats = E::canRuntimeStats(ingress);
    r.stats.trace.overflow = r.owner.stats().traceOverwritten;
    r.turn(r.now + 1);
    const auto& bus = r.policy.bus();
    CHECK(bus.runtime.event.overflow == 2 && bus.runtime.lostDiagnostics == 2);
    CHECK(bus.runtime.trace.overflow > 0 && bus.runtime.trace.overflow == bus.owner.traceOverwritten);
    CHECK(r.events(SupervisorEventKind::OVERFLOW) == 0 && r.row().presence == Presence::ONLINE);

    E::CanCommand command;
    command.kind = E::CanCommandKind::CONSOLE_LINE;
    command.deadlineUs = r.now + 100;
    E::CanIdentity identity;
    for (unsigned i = 0; i < E::CAN_COMMAND_CAPACITY; ++i) {
        command.id.requestId = i + 1;
        CHECK(E::canRuntimeSubmit(ingress, command, r.now, identity) == E::CanAdmission::ACCEPTED);
    }
    ++command.id.requestId;
    CHECK(E::canRuntimeSubmit(ingress, command, r.now, identity) == E::CanAdmission::QUEUE_FULL);
    r.stats.command = E::canRuntimeStats(ingress).command;
    r.turn(r.now + 1);
    CHECK(r.events(SupervisorEventKind::OVERFLOW) == 1 && bus.runtime.command.overflow == 1);
    // Both layers report the same driver overflow. Count the occurrence once.
    CHECK(r.owner.receiveOverflow(r.now + 1, 3));
    ++r.stats.rx.overflow;
    r.turn(r.now + 1);
    uint64_t when = 0;
    uint32_t suppressed = 0;
    CHECK(r.policy.eventTiming(UINT32_MAX, SupervisorEventKind::OVERFLOW, when, suppressed));
    CHECK(suppressed == 1 && bus.runtime.rx.overflow == 1 && bus.owner.rxLost == 3);
}
void consumerAndBoot() {
    Rig r;
    E::NodePolicy p = *r.policy.policy(0);
    p.heartbeatTimeoutUs = 10;
    r.settings(p);
    const auto route = r.services.node(0)->route;
    CHECK(r.services.setProducerInterval(0, route, 1, 0));
    r.turn(100);
    CHECK(!r.row().misses && r.row().presence == Presence::UNKNOWN);
    r.heartbeat(5, 101);
    r.turn(111);
    CHECK(!r.row().misses);
    r.turn(112);
    r.turn(150);
    CHECK(r.row().misses == 1 && r.row().cause == SupervisorCause::HEARTBEAT_TIMEOUT);
    r.heartbeat(5, 151);
    CHECK(r.row().presence == Presence::ONLINE && !r.row().consecutiveMisses);
    const auto epoch = r.row().evidenceGeneration;
    r.heartbeat(0, 152);
    CHECK(r.row().evidenceGeneration > epoch && r.events(SupervisorEventKind::BOOTUP) == 1);
    r.turn(1000);
    CHECK(r.row().misses == 1 && !r.row().consecutiveMisses);
}
} // namespace
int main() {
    thresholdsAndProbes();
    unresolvedRouteProbes();
    settledRouteNeedsNoProbe();
    serviceEvidenceAndLocalEnds();
    customPolicyAndStaging();
    lifecycleWhileFrozen();
    const Capture captures[] = {Capture::EQUAL, Capture::STRADDLE, Capture::UNKNOWN,
                                Capture::AFTER, Capture::AFTER_INTERVAL};
    for (Capture capture : captures) {
        delayedReplyAtBoundary(capture);
        settledReplyAtBoundary(capture, true, Reply::TYPED_REJECTION);
        for (unsigned managed = 0; managed < 2; ++managed) {
            settledReplyAtBoundary(capture, managed, Reply::SUCCESS);
            settledReplyAtBoundary(capture, managed, Reply::ABORT);
        }
    }
    runtimeFaultRequiresCurrentNode();
    for (unsigned i = 0; i < 2; ++i) {
        missedAfterUnobservedAbort(Capture::EQUAL, i);
        missedAfterUnobservedAbort(Capture::AFTER, i);
        mixedCaptures(true, i);
        mixedCaptures(false, i);
    }
    skippedObservationBeforeRecovery(false, true, true);
    skippedObservationBeforeRecovery(false, false);
    skippedObservationBeforeRecovery(false, true);
    skippedObservationBeforeRecovery(true, false);
    skippedObservationBeforeRecovery(true, true);
    busAndApplicationHealth();
    rollingHistoryAndQueueLoss();
    consumerAndBoot();
    inventoryAndEvents();
    clearBetweenSamplesAndDelayedInspection();
    discoveryRespectsEveryTarget();
    std::printf("%u supervisor checks passed\n", checks);
}
