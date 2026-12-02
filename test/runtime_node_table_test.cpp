// SPDX-License-Identifier: MIT
// Synthetic traffic enters the sole owner. The application never needs a second CAN reader.
#include "HeadlessJob.h"
#include "CanRuntimeMotion.h"
#include "ProbeDevice.h"
#include "SelectedAxis.h"
#include "RuntimeNodeTable.h"
#include <MotorControlCAN/profiles/lichuan_c/Pdo.h>
#include <cstdio>
#include <cstdlib>
#include <memory>

namespace {
unsigned checks = 0;
}
#define CHECK(expr) do { ++checks; if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); std::abort(); } } while (false)
#include "support/OwnerRig.h"

namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
namespace L = M::LICHUAN_C;
namespace E = MotorControlCANExample;
namespace O = MotorControlCANOwner;
namespace {
struct Rig {
    OwnerRig::WireBase wire;
    C::SdoClient services;
    O::CanBusOwner owner;
    E::ProbePlatform platform;
    E::ProbeApp app;
    E::RuntimeNodeTable table;
    Rig() : owner(services, wire.plumbing(), 126), platform(E::ProbeCallbacks()),
            app(owner, platform), table(owner, services, app) {
        E::HostInterfaceFacts facts;
        facts.interfaceKnown = facts.bitrateKnown = true;
        facts.interfaceId = 1;
        facts.bitrateBitsPerSecond = 1000000;
        CHECK(app.setHostInterfaceFacts(facts));
    }
    L::ReadTarget target(uint8_t slot) const {
        L::ReadTarget result;
        CHECK(services.node(slot) && services.channel(slot));
        result.channel = *services.channel(slot);
        result.nodeGeneration = services.node(slot)->route.generation;
        return result;
    }
    void heartbeat(uint8_t node, uint64_t captured, uint64_t processed) {
        auto frame = OwnerRig::frame(0x700 + node, 1);
        frame.data[0] = 5;
        wire.push(frame, captured);
        CHECK(owner.service(processed, OwnerRig::budget()));
    }
};

void idleEditsAndCapacity(Rig& r) {
    const unsigned capacity = E::RuntimeNodeTable::CAPACITY;
    CHECK(r.table.size() == (capacity > 1 ? 2u : 1u));
    CHECK(r.table.entry(0) && r.table.slotFor(r.table.entry(0)->nodeId) == 0);
    CHECK(!r.table.entry(capacity) && !r.table.remove(capacity, 0));
    E::RuntimeNodeEntry candidate = *r.table.entry(0);
    CHECK(!r.table.add(candidate, 0));
    // Keep every occupied node unique, including disabled declarations.
    const unsigned wireCapacity = capacity < 127 ? capacity : 127;
    for (unsigned node = 3; r.table.size() < wireCapacity; ++node) {
        candidate.nodeId = uint8_t(node);
        CHECK(r.table.add(candidate, 0));
    }
    candidate.nodeId = 127;
    const int original127 = r.table.slotFor(127);
    CHECK(!r.table.add(candidate, 0) && r.table.size() == wireCapacity && r.table.slotFor(127) == original127);
    CHECK(r.table.ensure(0, 0));
    const auto old = r.target(0);
    CHECK(r.app.select(old));
    const unsigned oldNode = old.channel.binding.endpoint.address;
    r.heartbeat(uint8_t(oldNode), 10, 10);
    CHECK(r.services.node(0)->heartbeat.present);
    CHECK(!r.table.rebind(0, E::RuntimeNodeEntry(), 10));
    CHECK(r.table.slotFor(oldNode) == 0 && r.services.node(0)->heartbeat.receivedUs == 10);
    CHECK(r.app.selected() && M::sameBinding(r.app.selected()->channel.binding, old.channel.binding));
    const int priorSlot = r.table.slotFor(100);
    if (priorSlot >= 0) CHECK(r.table.remove(unsigned(priorSlot), 10));
    candidate.nodeId = 100;
    CHECK(r.table.rebind(0, candidate, 11));
    CHECK(r.table.slotFor(oldNode) == -1 && r.table.slotFor(100) == 0);
    CHECK(r.table.ensure(0, 11));
    const auto current = r.target(0);
    CHECK(!r.app.select(old) && r.app.select(current));
    CHECK(!M::sameBinding(old.channel.binding, current.channel.binding) && !r.services.node(0)->heartbeat.present);
    r.heartbeat(uint8_t(oldNode), 10, 12);
    CHECK(!r.services.node(0)->heartbeat.present);
    CHECK(r.table.setEnabled(0, false, 13));
    CHECK(r.table.entry(0) && !r.table.entry(0)->enabled && !r.table.controlled(0));
    CHECK(!r.app.select(current));
    r.heartbeat(100, 14, 14);
    CHECK(r.app.service(15) && r.wire.sentCount == 0);
    CHECK(r.table.remove(0, 16) && !r.table.entry(0) && r.table.slotFor(100) == -1);
    CHECK(r.table.add(candidate, 17) && r.table.slotFor(100) == 0 && r.table.ensure(0, 17));
    const auto reused = r.target(0);
    CHECK(reused.channel.binding.logicalAxisId == current.channel.binding.logicalAxisId);
    CHECK(reused.channel.binding.bindingGeneration > current.channel.binding.bindingGeneration);
    CHECK(!r.app.select(current) && !r.services.node(0)->heartbeat.present && r.wire.sentCount == 0);
}

void retainedRead(Rig& r) {
    CHECK(r.table.ensure(0, 0));
    const auto current = r.target(0);
    r.heartbeat(uint8_t(current.channel.binding.endpoint.address), 1, 1);
    CHECK(r.app.select(current));
    L::ReadOptions reads;
    CHECK(r.app.requestProbe(1, 1000000, reads));
    auto replacement = *r.table.entry(0);
    replacement.nodeId = 77;
    CHECK(!r.table.remove(0, 1) && !r.table.rebind(0, replacement, 1));
    CHECK(!r.table.setEnabled(0, false, 1) && !r.table.setRole(0, E::NodeRole::MONITOR_ONLY, 1));
    if (E::RuntimeNodeTable::CAPACITY > 1) {
        CHECK(r.table.remove(1, 1)); // A separate paused/active producer never owns this entry.
    }
    CHECK(r.app.cancelRead(2));
    CHECK(!r.table.remove(0, 2)); // Cancellation left a terminal which belongs to the reader.
    CHECK(r.app.readContext().outcome == M::ReadOutcome::CANCELLED);
    CHECK(r.app.releaseRead() && r.table.remove(0, 3));
    CHECK(!r.app.select(current) && r.wire.sentCount == 0);
}

void passiveSignals(Rig& r) {
    CHECK(r.table.setRole(0, E::NodeRole::MONITOR_ONLY, 0) && !r.table.controlled(0));
    CHECK(r.table.setObservation(0, 50, 5)); // A stale threshold can elapse between samples.
    CHECK(!r.table.setObservation(0, 50, 0) && r.table.ensure(0, 0));
    const auto& route = r.services.node(0)->route;
    const uint8_t node = uint8_t(route.binding.endpoint.address);
    C::PdoMap map;
    CHECK(L::pdoTemplate(C::PdoDirection::TPDO, 2, map));
    C::PdoMapEvidence evidence;
    evidence.route.binding = route.binding;
    evidence.nodeGeneration = route.generation;
    evidence.route.generation = evidence.evidenceId = 1;
    evidence.cobIdParameter = evidence.route.cobId = 0x280 + node;
    const auto profile = L::pdoProfile(route.binding.endpoint.profile);
    CHECK(C::validatePdoMap(map, profile, evidence.route.layout));
    evidence.source = C::PdoMapSource::REVIEWED_CONFIGURATION;
    evidence.communicationKnown = true;
    evidence.transmissionType = 255;
    CHECK(!r.services.configurePdo(0, 0, evidence, profile, C::PdoObserver(), 0));
    evidence.startedUs = evidence.observedUs = 1;
    CHECK(r.services.configurePdo(0, 0, evidence, profile, C::PdoObserver(), 1));
    C::PdoQualification proof;
    proof.route = evidence.route;
    proof.nodeGeneration = route.generation;
    proof.basis = C::PdoSampleBasis::PRODUCER_AND_INGRESS_RETIRED;
    proof.evidenceId = 2;
    proof.establishedUs = 2;
    CHECK(r.services.qualifyPdo(0, proof, 2));
    r.heartbeat(node, 100, 200);
    auto emcy = OwnerRig::frame(0x80 + node, 8);
    emcy.data[1] = 0x81;
    r.wire.push(emcy, 1000);
    r.wire.push(OwnerRig::frame(evidence.route.cobId, 8), 5000);
    CHECK(r.owner.service(5099, OwnerRig::budget()));
    r.table.observe(5099);
    E::NodeMonitor view;
    CHECK(r.table.monitor(0, 5099, view) && view.sampled);
    CHECK(view.heartbeatSeen && view.heartbeatFresh && view.heartbeatUs == 100);
    CHECK(view.tpdoSeen && view.tpdoFresh && view.tpdoUs == 5000);
    CHECK(view.emcySeen && view.emcyCount == 1 && view.emcyCode == 0x8100);
    CHECK(r.table.monitor(0, 5101, view) && !view.heartbeatFresh && view.tpdoFresh);
    CHECK(r.table.monitor(0, 10001, view) && !view.heartbeatFresh && !view.tpdoFresh);
    CHECK(r.wire.sentCount == 0);
    CHECK(r.table.remove(0, 10002) && !r.table.monitor(0, 10002, view));
    r.wire.push(OwnerRig::frame(evidence.route.cobId, 8), 10003);
    CHECK(r.owner.service(10004, OwnerRig::budget()));
    CHECK(!r.services.pdo(0) || !r.services.pdo(0)->qualified);
}

C::SdoTransfer controlword(const L::ReadTarget& target) {
    C::SdoTransfer work;
    work.channel = target.channel;
    work.direction = C::SdoDirection::DOWNLOAD;
    work.operation = work.request = work.step = 1;
    work.index = 0x6040;
    work.size = 2;
    work.data[0] = 0x0f;
    work.responseTimeoutUs = 100;
    work.deadlineUs = 1000;
    return work;
}

void monitorCommands(Rig& r) {
    E::ProbeDevice device(r.app, r.owner, r.services);
    CHECK(r.table.setRole(0, E::NodeRole::MONITOR_ONLY, 0) && r.table.ensure(0, 0));
    const auto target = r.target(0);
    const uint8_t node = uint8_t(target.channel.binding.endpoint.address);
    r.heartbeat(node, 1, 1);
    CHECK(device.selectSlot(0) && device.monitor(100, 1, 1, 100000));
    unsigned replies = 0;
    for (uint64_t t = 2; t < 100 && r.app.readContext().state == M::ReadState::ACTIVE; ++t) {
        CHECK(r.app.service(t));
        if (replies < r.wire.sentCount) {
            const auto& request = r.wire.sent[replies++];
            CHECK(request.id == 0x600u + node && request.data[0] == 0x40);
            L::PreparedRead next;
            CHECK(L::nextRead(r.app.readContext(), t, next) && next.ready);
            auto reply = OwnerRig::uploadReply4(0x580u + node, next.transfer.index, next.transfer.subindex, 0);
            reply.data[0] = uint8_t(0x43 | ((4u - next.transfer.size) << 2));
            r.wire.push(reply, t + 1);
        }
        r.app.advanceRead(t);
    }
    CHECK(replies > 0 && replies == r.wire.sentCount && !device.nextMonitor(100));
    CHECK(device.monitorOutcome() == M::ReadOutcome::SUCCESS && device.monitorSamples() == 1 && r.app.releaseRead());
    C::SdoRequestId download;
    CHECK(!r.services.admit(0, controlword(target), 101, download) && !download.generation);
    C::NmtRequestId nmt;
    CHECK(!device.requestNmt(C::NmtCommand::START, false, 1, 101, 1000, nmt));
    CHECK(!device.requestNmt(C::NmtCommand::START, true, 2, 101, 1000, nmt) && !nmt.generation);
    if (E::RuntimeNodeTable::CAPACITY > 1) {
        CHECK(r.table.ensure(1, 101) && device.selectSlot(1));
        CHECK(!device.requestNmt(C::NmtCommand::START, true, 3, 101, 1000, nmt));
        const auto controlled = r.target(1);
        O::RpdoWork rpdo;
        rpdo.binding = controlled.channel.binding;
        rpdo.nodeGeneration = controlled.nodeGeneration;
        rpdo.expiresUs = 1000;
        O::RpdoRequestId ticket;
        for (unsigned base = 0x200; base <= 0x500; base += 0x100) {
            rpdo.frame = OwnerRig::frame(base + node, 2);
            CHECK(r.owner.admitRpdo(rpdo, 101, ticket) == O::BusAdmission::INHIBITED && !ticket.generation);
        }
        rpdo.frame = OwnerRig::frame(0x200 + controlled.channel.binding.endpoint.address, 2);
        CHECK(r.owner.admitRpdo(rpdo, 101, ticket) == O::BusAdmission::ACCEPTED && ticket.generation);
    }
    CHECK(r.wire.sentCount == replies);
}

void peerNmt(Rig& r) {
    if (E::RuntimeNodeTable::CAPACITY < 2) return;
    E::ProbeDevice device(r.app, r.owner, r.services);
    CHECK(r.table.ensure(0, 0) && r.table.ensure(1, 0) && device.selectSlot(1));
    C::NmtRequestId ticket;
    CHECK(device.requestNmt(C::NmtCommand::START, false, 18, 1, 1000, ticket));
    CHECK(!r.table.remove(1, 1)); // This destination owns the queued command.
    CHECK(r.table.setRole(0, E::NodeRole::MONITOR_ONLY, 1)); // The independent node can change.
    CHECK(r.wire.sentCount == 0);
}

void uncertainWriteAfterResync(Rig& r) {
    CHECK(r.table.ensure(0, 0));
    const auto target = r.target(0);
    const auto node = uint8_t(target.channel.binding.endpoint.address);
    r.heartbeat(node, 1, 1);
    O::BusRequest write;
    CHECK(r.owner.beginSequence(target.channel.binding, 1, 1, write.sequence));
    write.transfer = controlword(target);
    CHECK(r.services.authorizeDownloadExperiment(0, write.transfer, target.nodeGeneration, 1, 1));
    CHECK(r.owner.beginOperation(write.sequence, 1, write.transfer.deadlineUs, 1));
    O::RequestId ticket;
    CHECK(r.owner.admit(write, 1, ticket) == O::BusAdmission::ACCEPTED);
    CHECK(r.owner.service(1, OwnerRig::budget()) && r.wire.sentCount == 1);
    CHECK(OwnerRig::sdoFrame(r.wire.sent[0], 0x600u + node, 0x2b, 0x6040, 0));
    CHECK(r.owner.service(101, OwnerRig::budget()));
    const auto* done = r.owner.result(ticket);
    CHECK(done && done->service.outcome == C::SdoOutcome::TIMEOUT && done->service.effectUncertain);
    CHECK(r.owner.release(ticket) && r.owner.releaseSequence(write.sequence));
    CHECK(!r.table.remove(0, 101));
    CHECK(r.owner.service(102, OwnerRig::budget()) && r.wire.sentCount == 3);
    CHECK(OwnerRig::isTimeoutAbort(r.wire.sent[1], 0x600u + node, 0x6040));
    CHECK(OwnerRig::isMarkerRead(r.wire.sent[2], 0x600u + node));
    r.wire.push(OwnerRig::uploadReply4(0x580u + node, 0x1000, 0, 0), 103);
    CHECK(r.owner.service(103, OwnerRig::budget()) && r.owner.service(104, OwnerRig::budget()));
    CHECK(!r.services.unresolved(0) && r.owner.nodeEditIdle(0, O::SequenceId()));
    CHECK(!r.table.remove(0, 104) && r.table.slotFor(node) == 0 && r.wire.sentCount == 3);
}

void selectedProduct(Rig& r) {
    auto declaration = *r.table.entry(0);
    auto& expected = declaration.expectedIdentity;
    expected.vendorId = 0xfe122334;
    expected.productCode = 0x81002468;
    CHECK(r.table.rebind(0, declaration, 0) && r.table.ensure(0, 0));
    const auto target = r.target(0);
    std::unique_ptr<E::ProbeConsole> console(new E::ProbeConsole(r.app, r.owner, r.platform));
    const auto model = L::SettingsModel::CL86_C;
    std::unique_ptr<E::SelectedAxis> first(new E::SelectedAxis(r.app, r.owner, r.services, *console, model));
    CHECK(r.app.select(target) && first->follow(1) && first->motion().current());
    L::IdentityObservation observed;
    observed.target = target;
    observed.vendorId = expected.vendorId;
    observed.productCode = expected.productCode;
    observed.modelCode = expected.modelCode;
    observed.deviceType = expected.deviceType;
    observed.window.earliestUs = 1;
    observed.window.latestUs = 2;
    CHECK(!r.app.requireDeclaredProduct(target, 2, 10));
    CHECK(r.app.checkDeclaredProduct(target, observed, 2, 10) && r.app.requireDeclaredProduct(target, 11, 10));
    CHECK(!r.app.requireDeclaredProduct(target, 12, 10));
    observed.productCode ^= 1u << 24;
    CHECK(!r.app.checkDeclaredProduct(target, observed, 2, 10) && !r.app.requireDeclaredProduct(target, 2, 10));
    observed.productCode = expected.productCode;
    observed.vendorId ^= 1u << 24;
    CHECK(!r.app.checkDeclaredProduct(target, observed, 2, 10));
    observed.vendorId = expected.vendorId;
    CHECK(r.app.checkDeclaredProduct(target, observed, 2, 10));
    std::unique_ptr<E::SelectedAxis> other;
    if (E::RuntimeNodeTable::CAPACITY > 1) {
        CHECK(r.table.ensure(1, 2));
        other.reset(new E::SelectedAxis(r.app, r.owner, r.services, *console, model));
        CHECK(r.app.select(r.target(1)) && other->follow(2));
        CHECK(first->motion().current() && other->motion().current());
        CHECK(!r.app.requireDeclaredProduct(r.target(1), 2, 10));
        CHECK(r.app.select(target) && first->follow(2) && r.app.requireDeclaredProduct(target, 2, 10));
    }
    declaration.nodeId = 76;
    CHECK(r.table.rebind(0, declaration, 3) && first->idleForEdit() && first->retire());
    first.reset(new E::SelectedAxis(r.app, r.owner, r.services, *console, model));
    const auto next = r.target(0);
    CHECK(r.app.select(next) && first->follow(3) && !r.app.requireDeclaredProduct(next, 3, 10));
    CHECK(!r.app.checkDeclaredProduct(next, observed, 3, 10));
    CHECK(first->motion().current() && (!other || other->motion().current()) && !r.wire.sentCount);
}

void highSlotConsoleStop(Rig& r) {
    if (E::RuntimeNodeTable::CAPACITY < 3) return;
    const unsigned count = E::RuntimeNodeTable::CAPACITY < 127 ? E::RuntimeNodeTable::CAPACITY : 127;
    auto candidate = *r.table.entry(0);
    for (unsigned n = 3; n <= count; ++n) {
        candidate.nodeId = uint8_t(n);
        CHECK(r.table.add(candidate, 0));
    }
    const unsigned high = count - 1;
    CHECK(r.table.ensure(0, 0) && r.table.ensure(high, 0));
    E::ProbeDevice device(r.app, r.owner, r.services);
    std::unique_ptr<E::ProbeConsole> console(new E::ProbeConsole(r.app, r.owner, r.platform));
    console->attachNodeTable(r.table);
    CHECK(console->attachDevice(device));
    const auto model = L::SettingsModel::CL86_C;
    std::unique_ptr<E::SelectedAxis> first(new E::SelectedAxis(r.app, r.owner, r.services, *console, model));
    std::unique_ptr<E::SelectedAxis> last(new E::SelectedAxis(r.app, r.owner, r.services, *console, model));
    CHECK(device.selectSlot(0) && first->follow(0));
    CHECK(device.selectSlot(high) && last->follow(0));
    CHECK(device.selectSlot(0) && first->follow(0)); // The stop explicitly names the other axis.
    std::unique_ptr<E::CanRuntimeDetail::IngressState> ingress(new E::CanRuntimeDetail::IngressState);
    std::unique_ptr<E::HeadlessJob> job(new E::HeadlessJob(*ingress));
    std::unique_ptr<E::CanRuntimeMotion> backend(new E::CanRuntimeMotion(*console, r.owner, *ingress, *job));
    CHECK(E::canRuntimeService(*ingress, backend->executor(), 1));
    char line[48];
    std::snprintf(line, sizeof line, "@45 stop %u fast\n", count);
    for (const char* c = line; *c; ++c) console->feed(uint8_t(*c), 1);
    CHECK(!E::canRuntimeNodeIdle(*ingress, high) && E::canRuntimeNodeIdle(*ingress, 0));
    CHECK(ingress->fastCut[high] && !ingress->fastCut[0]);
    for (const char* c = "@46 stop all fast\n"; *c; ++c) console->feed(uint8_t(*c), 1);
    CHECK(ingress->groupBindings[0].logicalAxisId == 1 && ingress->groupBindings[high].logicalAxisId == count);
    CHECK(!E::canRuntimeNodeIdle(*ingress, 0) && !r.wire.sentCount);
}

void groupEditOwnership(Rig& r) {
    if (E::RuntimeNodeTable::CAPACITY < 2) return;
    std::unique_ptr<E::ProbeConsole> console(new E::ProbeConsole(r.app, r.owner, r.platform));
    console->attachNodeTable(r.table);
    E::GroupStopMember member;
    E::GroupStop group(r.app, r.owner, &member, 1);
    CHECK(console->attachGroupStop(group));
    CHECK(r.table.ensure(0, 0) && r.app.select(r.target(0)));
    E::SelectedAxis first(r.app, r.owner, r.services, *console, L::SettingsModel::CL86_C);
    CHECK(first.follow(0));
    for (const char* c = "@47 stop all fast\n"; *c; ++c) console->feed(uint8_t(*c), 0);
    CHECK(group.memberCount() == 1 && group.member(0)->logicalAxisId == 1);
    CHECK(r.table.remove(1, 0) && !r.table.remove(0, 0));
    auto peer = *r.table.entry(0);
    peer.nodeId = 37;
    CHECK(r.table.add(peer, 0) && r.table.slotFor(37) == 1);
    CHECK(group.release());

    // A native caller can own the same coordinator without a matching console operation.
    // The queued peer's helper vanished before fan-out. Its named refusal stays addressable.
    E::ProbeMotion* absent = nullptr;
    const uint32_t logicalAxis = 2;
    CHECK(group.request(&absent, 1, L::StopKind::QUICK_STOP, 1, E::GroupStopCause::REQUEST, 0, &logicalAxis));
    CHECK(group.memberCount() == 1 && !group.member(0)->accepted && group.member(0)->logicalAxisId == 2);
    CHECK(r.table.remove(0, 1) && !r.table.remove(1, 1));
    CHECK(group.release() && r.table.remove(1, 1));
    CHECK(!r.wire.sentCount);
}

void broadcastMembers(Rig& r) {
    const unsigned count = E::RuntimeNodeTable::CAPACITY < 8 ? E::RuntimeNodeTable::CAPACITY : 8;
    for (unsigned slot = 0; slot < count; ++slot) {
        if (!r.table.entry(slot)) {
            auto row = *r.table.entry(0);
            row.nodeId = uint8_t(slot+1);
            CHECK(r.table.add(row, 0));
        }
        CHECK(r.table.ensure(slot, 0));
    }
    C::NmtTransfer request;
    request.command = C::NmtCommand::PRE_OPERATIONAL;
    request.broadcast = true;
    request.bus = r.target(0).channel.binding.endpoint.bus;
    request.deadlineUs = 1000;
    request.request = 1;
    request.queueTimeoutUs = 100;
    C::NmtRequestId ticket;
    CHECK(r.owner.admitNmt(request, 1, ticket));
    CHECK(r.owner.service(1, OwnerRig::budget()) && r.owner.service(2, OwnerRig::budget()));
    const auto* done = r.owner.nmtResult(ticket);
    CHECK(done && done->outcome == C::NmtOutcome::TRANSMITTED && done->affectedCount == count);
    for (unsigned i = 0; i < count; ++i) {
        const auto target = r.target(uint8_t(i));
        CHECK(M::sameBinding(done->affected[i].binding, target.channel.binding));
        CHECK(done->affected[i].generation == target.nodeGeneration && done->affected[i].previousGeneration == target.nodeGeneration);
    }
    CHECK(r.owner.releaseNmt(ticket) && r.wire.sentCount == 1 && r.wire.sent[0].id == 0 &&
          r.wire.sent[0].payloadLength == 2 && r.wire.sent[0].data[0] == 0x80 && !r.wire.sent[0].data[1]);
}

struct Runtime {
    E::CanRuntimeDetail::IngressState ingress;
    E::CanExecutor executor;
    E::CanRuntimeStatus status;
    E::HeadlessJob job;
    E::CanTerminal terminal;
    uint64_t now = 0;
    uint32_t nextId = 0;
    bool checkEditing = false, finish = false;
    Runtime() : job(ingress) {
        status.controllerReady = true;
        for (unsigned lane = 0; lane < E::CAN_RUNTIME_AXES; ++lane) {
            auto& axis = status.axes[lane];
            axis.configured = true;
            axis.binding = OwnerRig::route(lane + 1).binding;
            axis.binding.logicalAxisId = lane + 1;
            axis.nodeGeneration = 1;
        }
        terminal.outcome = E::CanOutcome::SUCCEEDED;
        executor.context = this;
        executor.snapshot = [](void* p, uint64_t, E::CanRuntimeStatus& out) {
            out = static_cast<Runtime*>(p)->status;
        };
        executor.start = [](void* p, const E::CanCommand& command, uint64_t, E::CanTerminal&) {
            auto& r = *static_cast<Runtime*>(p);
            if (r.checkEditing) {
                CHECK(!E::canRuntimeNodeIdle(r.ingress, command.channel));
                CHECK(E::canRuntimeNodeIdle(r.ingress, command.channel, command.id));
                E::CanIdentity wrong = command.id;
                ++wrong.token;
                CHECK(!E::canRuntimeNodeIdle(r.ingress, command.channel, wrong));
            }
            return false;
        };
        executor.poll = [](void* p, const E::CanCommand&, uint64_t, E::CanTerminal& out) {
            auto& r = *static_cast<Runtime*>(p);
            out = r.terminal;
            return r.finish;
        };
        step();
    }
    void step() { CHECK(E::canRuntimeService(ingress, executor, ++now)); }
    E::CanIdentity submit(E::CanCommandKind kind, uint8_t channel) {
        E::CanCommand command;
        command.kind = kind;
        command.channel = channel;
        command.binding = status.axes[channel].binding;
        command.id.source = E::CanSource::CONSOLE;
        command.id.requestId = ++nextId;
        command.deadlineUs = 100000;
        E::CanIdentity id;
        CHECK(E::canRuntimeSubmit(ingress, command, now, id) == E::CanAdmission::ACCEPTED);
        return id;
    }
    void release(const E::CanIdentity& id) {
        E::CanTerminal result;
        CHECK(E::canRuntimeTake(ingress, id, result));
        CHECK(result.id.token == id.token && result.outcome == terminal.outcome);
    }
};

void ingressOwnership() {
    using Kind = E::CanCommandKind;
    Runtime r;
    CHECK(E::canRuntimeBeginNodeEdit(r.ingress, 1));
    E::CanCommand during;
    during.id.requestId = 99;
    during.deadlineUs = 100000;
    during.channel = 1;
    during.binding = r.status.axes[1].binding;
    E::CanIdentity untouched;
    const Kind conflicts[] = {Kind::READ_STATE, Kind::STOP, Kind::GROUP_STOP, Kind::RECOVER};
    for (auto kind : conflicts) {
        during.kind = kind;
        CHECK(E::canRuntimeSubmit(r.ingress, during, r.now, untouched) == E::CanAdmission::INHIBITED);
        CHECK(!untouched.token);
    }
    E::canRuntimeEndNodeEdit(r.ingress, 0); // A different lane cannot free another reservation.
    CHECK(!E::canRuntimeNodeIdle(r.ingress, 1) && E::canRuntimeNodeIdle(r.ingress, 0));

    Runtime wide;
    const unsigned last = E::CAN_RUNTIME_AXES - 1;
    const E::CanAxisMask bit = E::canAxisBit(last);
    const auto all = wide.submit(Kind::GROUP_STOP, 0);
    CHECK(!E::canRuntimeNodeIdle(wide.ingress, last));
    wide.terminal.checkedMask = wide.terminal.affectedMask = bit;
    wide.finish = true;
    wide.step();
    wide.step();
    E::CanTerminal groupResult;
    CHECK(E::canRuntimeTake(wide.ingress, all, groupResult) && groupResult.checkedMask == bit &&
          groupResult.affectedMask == bit && !E::canAxisAny(groupResult.uncertainMask));
    CHECK(E::canRuntimeNodeIdle(wide.ingress, last));
    E::canRuntimeEndNodeEdit(r.ingress, 1);
    auto edit = r.submit(Kind::CONSOLE_LINE, 0);
    CHECK(!E::canRuntimeNodeIdle(r.ingress, 0, edit) && E::canRuntimeNodeIdle(r.ingress, 1));
    r.checkEditing = true;
    r.step();
    r.checkEditing = false;
    CHECK(!E::canRuntimeNodeIdle(r.ingress, 0, edit)); // Active is past the dispatch exception.
    r.finish = true;
    r.step();
    CHECK(!E::canRuntimeNodeIdle(r.ingress, 0, edit));
    r.release(edit);
    CHECK(E::canRuntimeNodeIdle(r.ingress, 0));
    auto group = r.submit(Kind::GROUP_STOP, 0);
    CHECK(!E::canRuntimeNodeIdle(r.ingress, 1)); // Group ticket stores channel zero.
    r.terminal.checkedMask = r.terminal.affectedMask = 3;
    r.step();
    r.step();
    CHECK(!E::canRuntimeNodeIdle(r.ingress, 1));
    r.release(group);
    CHECK(E::canRuntimeNodeIdle(r.ingress, 1));
    auto recovery = r.submit(Kind::RECOVER, 0);
    CHECK(!E::canRuntimeNodeIdle(r.ingress, E::CAN_RUNTIME_AXES)); // Shared controller.
    r.step();
    r.step();
    r.release(recovery);
    auto stop = r.submit(Kind::STOP, 1);
    r.terminal.outcome = E::CanOutcome::FAILED;
    r.terminal.checkedMask = r.terminal.affectedMask = 0;
    r.terminal.uncertain = true;
    r.step();
    r.step();
    r.release(stop);
    CHECK(!E::canRuntimeNodeIdle(r.ingress, 1) && E::canRuntimeNodeIdle(r.ingress, 0));

    Runtime waiting;
    E::JobStep step;
    step.action = E::JobAction::OPERATOR_ACK;
    CHECK(waiting.job.load(&step, 1) && !waiting.job.holdsNode(0));
    CHECK(waiting.job.start(waiting.now));
    waiting.job.service(waiting.now);
    CHECK(E::canRuntimeNodeIdle(waiting.ingress, 0) && waiting.job.holdsNode(0));
    CHECK(!waiting.job.holdsNode(E::CAN_RUNTIME_AXES));
    CHECK(waiting.job.stop(waiting.now));
    waiting.job.service(waiting.now);
    CHECK(waiting.job.status().state == E::JobState::WAITING && !waiting.job.holdsNode(0));
}
} // namespace

int main() {
    // At N=32 a complete owner/adapter graph exceeds host sanitizer stack limits.
    idleEditsAndCapacity(*std::unique_ptr<Rig>(new Rig));
    retainedRead(*std::unique_ptr<Rig>(new Rig));
    passiveSignals(*std::unique_ptr<Rig>(new Rig));
    monitorCommands(*std::unique_ptr<Rig>(new Rig));
    peerNmt(*std::unique_ptr<Rig>(new Rig));
    uncertainWriteAfterResync(*std::unique_ptr<Rig>(new Rig));
    selectedProduct(*std::unique_ptr<Rig>(new Rig));
    highSlotConsoleStop(*std::unique_ptr<Rig>(new Rig));
    groupEditOwnership(*std::unique_ptr<Rig>(new Rig));
    broadcastMembers(*std::unique_ptr<Rig>(new Rig));
    ingressOwnership();
    std::printf("runtime node table checks %u\n", checks);
}
