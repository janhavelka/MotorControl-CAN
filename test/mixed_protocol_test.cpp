// SPDX-License-Identifier: MIT
// The fake controller can hold and retire a frame independently of CAN dispatch.
#include "CanBusOwner.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
namespace O = MotorControlCANOwner;
static unsigned checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); std::abort(); } } while (false)
#include "support/OwnerRig.h"

namespace {
O::IdentifierPlan plan(uint32_t first, uint32_t last, bool extended = false, bool exclusive = false) {
    O::IdentifierPlan out;
    out.count = 1;
    out.exclusive = exclusive;
    out.ranges[0].first = first;
    out.ranges[0].last = last;
    out.ranges[0].extended = extended;
    return out;
}

C::NetworkRoute network() {
    C::NetworkRoute out;
    out.binding = OwnerRig::route().binding;
    out.generation = 11;
    out.heartbeatId = 0x701;
    out.emcyId = 0x81;
    return out;
}

O::RawWork raw(uint32_t id, bool stop = false) {
    O::RawWork out;
    out.frame = OwnerRig::frame(id, 1);
    out.frame.data[0] = 0x5a;
    out.deadlineUs = 100;
    out.stop = stop;
    return out;
}

struct Observer {
    struct Fault {
        C::ControllerState state;
        uint32_t epoch;
        uint64_t processedUs;
    };
    O::ReceivedFrame frames[8];
    uint64_t processed[8] = {};
    Fault faults[8];
    unsigned received = 0, reported = 0;
    O::RawDomainCallbacks callbacks() {
        O::RawDomainCallbacks out;
        out.context = this;
        out.receive = [](void* p, const O::ReceivedFrame& frame, uint64_t now) {
            auto& observer = *static_cast<Observer*>(p);
            CHECK(observer.received < 8);
            const auto i = observer.received++;
            observer.frames[i] = frame;
            observer.processed[i] = now;
        };
        out.controller = [](void* p, C::ControllerState state, uint32_t epoch, uint64_t now) {
            auto& observer = *static_cast<Observer*>(p);
            CHECK(observer.reported < 8);
            observer.faults[observer.reported++] = Fault{state, epoch, now};
        };
        return out;
    }
    bool saw(C::ControllerState state, uint32_t epoch, uint64_t now) const {
        for (unsigned i = 0; i < reported; ++i)
            if (faults[i].state == state && faults[i].epoch == epoch && faults[i].processedUs == now)
                return true;
        return false;
    }
};

struct Wire : OwnerRig::WireBase {
    O::CanBusOwner* owner = nullptr;
    O::RecoveryProgress recovery = O::RecoveryProgress::PENDING;
    bool holdRaw = false;
    O::Transport transport() {
        auto out = plumbing();
        out.transmit = [](void* p, const M::Frame& frame, O::TransportTxId id, uint32_t epoch) {
            auto& wire = *static_cast<Wire*>(static_cast<OwnerRig::WireBase*>(p));
            if (wire.holdRaw && id.kind == O::TransportTxId::Kind::RAW)
                CHECK(wire.owner->holdRawHandoff(id.raw));
            return OwnerRig::WireBase::transmit(p, frame, id, epoch);
        };
        out.beginRecovery = [](void*, uint32_t) { return true; };
        out.pollRecovery = [](void* p, uint32_t) {
            auto& wire = *static_cast<Wire*>(static_cast<OwnerRig::WireBase*>(p));
            if (wire.recovery == O::RecoveryProgress::RETIRED) {
                for (unsigned i = 0; i < wire.sentCount; ++i)
                    wire.pending[i] = false;
                wire.reportRead = wire.reportWrite;
                wire.rxRead = wire.rxWrite;
            }
            return wire.recovery;
        };
        return out;
    }
};

struct Rig {
    C::SdoClient services;
    Wire wire;
    Observer observer;
    O::CanBusOwner owner;
    Rig() : owner(services, wire.transport(), 63) { wire.owner = &owner; }
    void turn(uint64_t now, uint8_t tx = 2, uint8_t recovery = 0) {
        CHECK(owner.service(now, OwnerRig::budget(8, tx, 8, 2, recovery)));
    }
    bool activate(const O::IdentifierPlan& ids, uint32_t review = 0) {
        return owner.activateRawDomain(ids, observer.callbacks(), owner.lastTimeUs(), nullptr, 0, review);
    }
    O::RawRequestId admit(O::RawWork work, uint64_t now) {
        O::RawRequestId id;
        CHECK(owner.admitRaw(work, now, id) == O::BusAdmission::ACCEPTED);
        return id;
    }
};

void staticIdentifierBoundaries() {
    auto ids = plan(0x680, 0x6df);
    CHECK(O::validateIdentifierPlan(ids));
    CHECK(O::matchesIdentifier(ids, 0x680, false) && O::matchesIdentifier(ids, 0x6df, false));
    CHECK(!O::matchesIdentifier(ids, 0x67f, false) && !O::matchesIdentifier(ids, 0x680, true));
    ids.count = 2;
    ids.ranges[1].first = ids.ranges[1].last = 0x6df;
    ids.ranges[1].broadcast = true;
    CHECK(!O::validateIdentifierPlan(ids));
    ids.ranges[1].extended = true;
    CHECK(O::validateIdentifierPlan(ids));
    ids.formatBlind = true;
    CHECK(!O::validateIdentifierPlan(ids));
    CHECK(!O::validateIdentifierPlan(plan(0x6df, 0x6e0)));
    CHECK(!O::validateIdentifierPlan(plan(0x101, 0x101)));
    CHECK(!O::validateIdentifierPlan(plan(0, 0x7fe, false, true)));
    CHECK(!O::validateIdentifierPlan(plan(0x20000000, 0x20000000, true)));
    CHECK(O::validateIdentifierPlan(plan(0x601, 0x601, true)));
}

void actualPdoBlocksSharedPlan() {
    Rig r;
    const auto node = network();
    CHECK(r.services.configureNetwork(0, node, C::NetworkObserver(), 0));
    // One-byte synthetic mapped object; the actual configured COB-ID is the point of this case.
    const C::PdoObject object(0x2000, 0, 1, C::PdoSign::UNSIGNED, C::PdoRole::RAW, false, true);
    C::PdoProfile profile;
    profile.profile = 41;
    profile.sets = profile.slots = 1;
    profile.objects = &object;
    profile.objectCount = 1;
    C::PdoMap map;
    map.number = map.count = 1;
    map.words[0] = 0x20000008;
    C::PdoMapEvidence evidence;
    evidence.route.binding = node.binding;
    evidence.route.generation = 1;
    evidence.route.cobId = 0x680;
    CHECK(C::validatePdoMap(map, profile, evidence.route.layout));
    evidence.nodeGeneration = node.generation;
    evidence.source = C::PdoMapSource::REVIEWED_CONFIGURATION;
    evidence.evidenceId = 1;
    evidence.communicationKnown = true;
    evidence.cobIdParameter = 0x680;
    evidence.transmissionType = 255;
    CHECK(r.services.configurePdo(0, 0, evidence, profile, C::PdoObserver(), 0));
    CHECK(!r.activate(plan(0x680, 0x6df), 1));
    O::IdentifierRange externalCobId;
    externalCobId.first = externalCobId.last = 0x690;
    CHECK(!r.owner.activateRawDomain(plan(0x685, 0x695), r.observer.callbacks(), 0, &externalCobId, 1, 1));
    externalCobId.first = externalCobId.last = 0x680;
    externalCobId.extended = true;
    CHECK(!r.owner.activateRawDomain(plan(0x680, 0x680, true), r.observer.callbacks(), 0, &externalCobId, 1, 1));
    CHECK(!r.activate(plan(0x680, 0x680, true)));
    CHECK(r.activate(plan(0x680, 0x680, true), 1));
    CHECK(r.wire.sentCount == 0);
}

void receiveProvenanceAndExclusiveSync() {
    Rig shared;
    CHECK(shared.services.configureNetwork(0, network(), C::NetworkObserver(), 0));
    CHECK(shared.activate(plan(0x601, 0x601, true), 7));
    auto heartbeat = OwnerRig::frame(0x701, 1);
    heartbeat.data[0] = 0x7f;
    shared.wire.push(heartbeat, 0);
    auto frame = OwnerRig::frame(0x601, 0);
    shared.wire.push(frame, 0); // Same number, standard format does not match.
    frame.extended = true;
    shared.wire.push(frame, 0);
    shared.wire.push(frame, 0, 2); // Wrong controller epoch.
    shared.wire.push(frame, 4); // Future capture.
    shared.wire.push(frame, 0);
    auto& bounded = shared.wire.incoming[5];
    bounded.receivedTimeKnown = false;
    bounded.receiveBoundsKnown = true;
    bounded.receivedEarliestUs = 1;
    bounded.receivedLatestUs = 2;
    shared.turn(3);
    CHECK(shared.observer.received == 2 && shared.wire.observed == 6);
    CHECK(shared.services.node(0)->nmt == C::NmtState::PRE_OPERATIONAL);
    CHECK(shared.observer.frames[0].frame.extended && shared.observer.frames[0].receivedTimeKnown);
    CHECK(shared.observer.frames[0].receivedUs == 0 && shared.observer.processed[0] == 3);
    CHECK(shared.observer.frames[1].receiveBoundsKnown && !shared.observer.frames[1].receivedTimeKnown);
    CHECK(shared.observer.frames[1].receivedEarliestUs == 1 && shared.observer.frames[1].receivedLatestUs == 2);
    CHECK(shared.owner.reportController(C::ControllerState::BUS_OFF, 4));
    CHECK(shared.services.controllerState() == C::ControllerState::BUS_OFF);
    CHECK(shared.observer.saw(C::ControllerState::BUS_OFF, 1, 4));

    Rig exclusive;
    CHECK(exclusive.activate(plan(0, 0x7ff, false, true)));
    exclusive.wire.push(OwnerRig::frame(0x80, 0), 0);
    exclusive.turn(0);
    CHECK(exclusive.observer.received == 1 && !exclusive.owner.syncConflict());
}

void bootWithdrawsSharedReviewBeforeRoutingNextFrame() {
    Rig r;
    CHECK(r.services.configureNetwork(0, network(), C::NetworkObserver(), 0));
    const auto ids = plan(0x601, 0x601, true);
    CHECK(r.activate(ids, 1));
    auto work = raw(0x601);
    work.frame.extended = true;
    const auto waiting = r.admit(work, 0);
    const auto session = r.services.node(0)->serverSessions;
    r.wire.push(OwnerRig::frame(0x701, 1), 1); // Boot-up, not a periodic heartbeat.
    r.wire.push(work.frame, 2);
    r.turn(3);
    CHECK(r.services.node(0)->serverSessions > session);
    CHECK(r.observer.received == 0 && r.wire.observed == 2 && r.wire.sentCount == 0);
    const auto* outcome = r.owner.rawResult(waiting);
    CHECK(outcome && outcome->outcome == O::RawOutcome::INVALIDATED && outcome->provedUnsent);
    CHECK(r.owner.releaseRaw(waiting) && r.owner.deactivateRawDomain(3));
    CHECK(r.activate(ids, 2));
    r.wire.push(work.frame, 4);
    r.turn(4);
    CHECK(r.observer.received == 1 && r.wire.sentCount == 0);
}

void exclusiveConfigurationAndHandoffs() {
    const auto ids = plan(0, 0x7ff, false, true);
    Rig configured;
    CHECK(configured.services.configure(0, OwnerRig::route(), true, true));
    CHECK(!configured.activate(ids));
    Rig networkOnly;
    CHECK(networkOnly.services.configureNetwork(0, network(), C::NetworkObserver(), 0));
    CHECK(!networkOnly.activate(ids));

    Rig exclusive;
    CHECK(exclusive.activate(ids));
    CHECK(!exclusive.services.configure(0, OwnerRig::route(), true, true));
    CHECK(!exclusive.services.configureNetwork(0, network(), C::NetworkObserver(), 0));
    CHECK(!exclusive.owner.armSync(0x80, 0));
    C::NmtTransfer nmt;
    nmt.broadcast = true;
    nmt.request = 2;
    nmt.deadlineUs = 100;
    nmt.queueTimeoutUs = 10;
    C::NmtRequestId nmtId;
    CHECK(!exclusive.owner.admitNmt(nmt, 0, nmtId));
    exclusive.turn(1);
    CHECK(exclusive.wire.sentCount == 0);
    CHECK(exclusive.owner.deactivateRawDomain(1));
    CHECK(exclusive.services.configure(0, OwnerRig::route(), true, true));

    Rig unsent;
    unsent.wire.autoReport = unsent.wire.retirement = false;
    CHECK(unsent.owner.armSync(0x80, 0));
    CHECK(!unsent.activate(ids));
    C::SyncWork sync;
    sync.available = true;
    sync.generation = 1;
    sync.expiresUs = 100;
    CHECK(C::makeSyncRequest(0x80, sync.frame));
    O::SyncRequestId syncId;
    CHECK(unsent.owner.admitSync(sync, 0, syncId) == O::BusAdmission::ACCEPTED);
    CHECK(!unsent.activate(ids) && unsent.wire.sentCount == 0);
    unsent.turn(1);
    CHECK(unsent.wire.sentCount == 1);
    CHECK(unsent.owner.disarmSync(2));
    CHECK(!unsent.activate(ids));
    unsent.wire.report(0);
    unsent.turn(3, 0);
    CHECK(unsent.owner.releaseSync(syncId));
    CHECK(unsent.activate(ids) && unsent.wire.sentCount == 1);
}

void exclusiveStopRetiresAndRetainsLateEvidence() {
    Rig queued;
    CHECK(queued.activate(plan(0, 0x7ff, false, true)));
    const auto neverHanded = queued.admit(raw(0x49), 0);
    queued.admit(raw(0, true), 1);
    queued.turn(1);
    const auto* local = queued.owner.rawResult(neverHanded);
    CHECK(local && local->outcome == O::RawOutcome::SUPERSEDED && !local->handed &&
          local->retired && local->provedUnsent);
    CHECK(queued.wire.sentCount == 1 && queued.wire.sent[0].id == 0 && queued.wire.retireCalls == 0);

    for (bool retirement : {true, false}) {
        Rig r;
        CHECK(r.activate(plan(0, 0x7ff, false, true)));
        r.wire.autoReport = false;
        r.wire.holdRaw = retirement; // True means the adapter has it in software, before SDK contact.
        r.wire.retirement = retirement;
        auto start = raw(0x45);
        const auto first = r.admit(start, 0);
        start.frame.data[0] = 0; // Admission retained the original value.
        r.turn(0);
        CHECK(r.wire.sentCount == 1 && r.wire.sent[0].data[0] == 0x5a);
        const auto stop = r.admit(raw(0, true), 1);
        r.turn(1);
        CHECK(r.wire.retireCalls == 1 && r.wire.sentCount == 2 && r.wire.sent[1].id == 0);
        const auto* superseded = r.owner.rawResult(first);
        CHECK(superseded && superseded->outcome == O::RawOutcome::SUPERSEDED && superseded->handed);
        CHECK(superseded->handoffUs == 0 && superseded->retired == retirement);
        CHECK(superseded->provedUnsent == retirement && r.wire.pending[0] != retirement);
        if (!retirement) {
            CHECK(!r.owner.releaseRaw(first));
            // This control-plane report has the right frame ID but belongs to a different controller epoch.
            auto& stale = r.wire.reports[r.wire.reportWrite++];
            stale.id = r.wire.ids[0];
            stale.controllerEpoch = r.wire.epochs[0] + 1;
            stale.transmitted = true;
            r.turn(3, 0);
            CHECK(!r.owner.releaseRaw(first) && !r.owner.rawResult(first)->reportKnown);
            r.wire.report(0);
        } else
            CHECK(r.owner.noteRawSubmitted(stop, 2));
        r.wire.report(1);
        r.turn(4, 0);
        CHECK(r.owner.releaseRaw(first));
        const auto* done = r.owner.rawResult(stop);
        CHECK(done && done->outcome == O::RawOutcome::LOCAL_TX && done->retired && done->reportKnown);
        CHECK(done->report.transmitted && done->handoffUs == 1 &&
              done->completionEarliestUs == (retirement ? 2 : 1) &&
              done->completionLatestUs == 4);
        CHECK(r.owner.releaseRaw(stop) && !r.owner.releaseRaw(stop));
    }
}

void faultAndRetirementReachExclusiveService() {
    Rig r;
    CHECK(r.activate(plan(0, 0x7ff, false, true)));
    r.wire.autoReport = r.wire.retirement = false;
    const auto pending = r.admit(raw(0x48), 0);
    r.turn(0);
    CHECK(r.owner.reportController(C::ControllerState::BUS_OFF, 1));
    CHECK(r.observer.saw(C::ControllerState::BUS_OFF, 1, 1));
    const auto* interrupted = r.owner.rawResult(pending);
    CHECK(interrupted && interrupted->outcome == O::RawOutcome::CONTROLLER && !interrupted->retired);
    O::RecoveryId restart;
    CHECK(r.owner.recover(2, 20, restart));
    CHECK(r.observer.saw(C::ControllerState::RECOVERING, 2, 2));
    r.wire.recovery = O::RecoveryProgress::RETIRED;
    r.turn(3, 2, 1);
    CHECK(r.observer.saw(C::ControllerState::AVAILABLE, 2, 3));
    CHECK(r.owner.rawResult(pending)->retired && !r.owner.rawResult(pending)->provedUnsent);
    CHECK(r.owner.releaseRaw(pending) && r.wire.sentCount == 1);
}
} // namespace

int main() {
    staticIdentifierBoundaries();
    actualPdoBlocksSharedPlan();
    receiveProvenanceAndExclusiveSync();
    bootWithdrawsSharedReviewBeforeRoutingNextFrame();
    exclusiveConfigurationAndHandoffs();
    exclusiveStopRetiresAndRetainsLateEvidence();
    faultAndRetirementReachExclusiveService();
    std::printf("%u mixed-protocol checks\n", checks);
}
