// SPDX-License-Identifier: MIT
#include "StartupChecks.h"
#include "CanRuntimeMotion.h"
#include "HeadlessJob.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
namespace L = M::LICHUAN_C;
namespace E = MotorControlCANExample;
namespace O = MotorControlCANOwner;
namespace {
unsigned checks = 0;
bool asyncTraffic = false;
const char* scenario = "startup runtime";
#define CHECK(condition) do { ++checks; if (!(condition)) { \
    std::fprintf(stderr, "%s:%d: %s [%s]\n", __FILE__, __LINE__, #condition, scenario); std::abort(); } } while (false)
}
#include "support/MoveRig.h"
namespace {
struct Wire : OwnerRig::WireBase {
    uint64_t now = 0;
    bool silent[2] = {};
    bool wrongProduct = false, wrongConfig = false, wrongFirmware = false;
    unsigned uploads[2] = {}, cleanupAborts = 0;
    bool motionModel = false;
    MoveRig::FakeDrive motors[2];
    E::AxisSession* sessions[2] = {};
    E::ProbeCommissioning* commissioning = nullptr;
    unsigned mapReads = 0;
    unsigned writes[2] = {}, stops[2] = {};
    static bool transmit(void* context, const M::Frame& request, O::TransportTxId id, uint32_t epoch) {
        auto& w = *static_cast<Wire*>(static_cast<OwnerRig::WireBase*>(context));
        CHECK(request.id == 0x601 || request.id == 0x602);
        CHECK(request.payloadLength == 8 && !request.extended && !request.rtr);
        CHECK(OwnerRig::WireBase::transmit(context, request, id, epoch));
        const unsigned node = request.id - 0x601;
        const uint16_t index = MoveRig::frameIndex(request);
        const uint8_t sub = request.data[3];
        if (w.commissioning && !node && ((index >= 0x1400 && index <= 0x1403) ||
            (index >= 0x1800 && index <= 0x1803) || index == 0x1601)) {
            // Eight live identifiers, then the seven RPDO2 writes and five matching uploads.
            auto reply = OwnerRig::frame(0x581, 8);
            std::memcpy(reply.data + 1, request.data + 1, 3);
            if (request.data[0] == 0x40) {
                if (w.writes[0] && w.commissioning->active()) ++w.mapReads;
                uint32_t value = 0;
                reply.data[0] = 0x43;
                if (index == 0x1601) {
                    if (sub == 0) { reply.data[0] = 0x4f; value = 1; }
                    if (sub == 1) value = L::RPDO_TARGET_POSITION_WORD;
                } else if (sub == 1) {
                    value = (index >= 0x1800 ? 0x181 : 0x201) + (index & 3) * 0x100;
                } else if (index == 0x1401 && sub == 2) {
                    reply.data[0] = 0x4f;
                    value = 1;
                } else {
                    CHECK(index == 0x1401 && sub == 5);
                    reply.data[0] = 0x4b;
                    value = 1000;
                }
                for (unsigned i = 0; i < 4; ++i) reply.data[4 + i] = uint8_t(value >> (8 * i));
            } else {
                CHECK(index == 0x1401 || index == 0x1601);
                CHECK(request.data[0] == 0x23 || request.data[0] == 0x2b || request.data[0] == 0x2f);
                ++w.writes[0];
                reply.data[0] = 0x60;
            }
            w.push(reply, w.now, epoch);
            return true;
        }
        if (request.data[0] == 0x80) { // Only the native timeout's cleanup abort is allowed.
            CHECK(request.data[4] == 0 && request.data[5] == 0 && request.data[6] == 4 && request.data[7] == 5);
            ++w.cleanupAborts;
            return true;
        }
        if (request.data[0] != 0x40) {
            // The ordinary startup-only fixtures still reject all downloads. The integrated
            // motion fixture explicitly submits commands through the actual runtime.
            CHECK(w.motionModel);
            ++w.writes[node];
            if (MoveRig::frameIndex(request) == 0x6040 && MoveRig::frameValue(request) == 0x000b)
                ++w.stops[node];
            M::Frame reply;
            if (MoveRig::replyTo(request, w.motors[node], reply)) w.push(reply, w.now, epoch);
            return true;
        }
        ++w.uploads[node];
        if (w.silent[node])
            return true;
        if (w.motionModel && (index == 0x1001 || index == 0x603f || index == 0x2200 || index == 0x2201 ||
            index == 0x2100 || index == 0x2101 || index == 0x2102 || index == 0x6041 || index == 0x6061 ||
            index == 0x6064 || index == 0x606c || index == 0x607a || index == 0x6081 || index == 0x6083 || index == 0x6084)) {
            M::Frame reply;
            if (MoveRig::replyTo(request, w.motors[node], reply)) w.push(reply, w.now, epoch);
            return true;
        }
        const auto expected = L::measuredIdentity();
        uint8_t width = 4;
        uint32_t raw = 0;
        switch (index) {
        case 0x1000: raw = expected.deviceType; break;
        case 0x1005: raw = 0x80; break;
        case 0x1009: width = 1; raw = expected.hardwareVersion; break;
        case 0x100a: width = 1; raw = expected.softwareVersion; break;
        case 0x1014: raw = 0x81 + node; break;
        case 0x1017: width = 2; raw = w.wrongConfig && !node ? 1000 : 0; break;
        case 0x1018:
            if (sub == 0) { width = 1; raw = 3; }
            else if (sub == 1) raw = expected.vendorId;
            else if (sub == 2) raw = expected.productCode + (w.wrongProduct && !node);
            else if (sub == 3) raw = expected.revision + (w.wrongFirmware && !node);
            else CHECK(false);
            break;
        case 0x1200:
            if (sub == 0) { width = 1; raw = 2; }
            else if (sub == 1) raw = 0x601 + node;
            else if (sub == 2) raw = 0x581 + node;
            else CHECK(false);
            break;
        case 0x1600:
            if (sub == 0) { width = 1; raw = 4; }
            else if (sub == 1) raw = 0x60400010;
            else if (sub == 2) raw = 0x60600008;
            else if (sub == 3) raw = 0x60980008;
            else if (sub == 4) raw = 0x607a0020;
            else CHECK(false);
            break;
        case 0x1a00:
            if (sub == 0) { width = 1; raw = 3; }
            else if (sub == 1) raw = 0x60410010;
            else if (sub == 2) raw = 0x60610008;
            else if (sub == 3) raw = 0x60640020;
            else CHECK(sub == 4);
            break;
        case 0x1601: case 0x1602: case 0x1603:
        case 0x1a01: case 0x1a02: case 0x1a03:
            CHECK(sub <= 4);
            width = sub == 0 ? 1 : 4;
            break;
        case 0x2000: width = 2; raw = expected.modelCode; break;
        case 0x2001: width = 2; raw = expected.firmwareCode; break;
        case 0x2100: width = 2; raw = 0x0011; break;
        case 0x2101: case 0x2102: width = 2; break;
        case 0x2400:
            width = 2;
            if (sub == 0) raw = 15;
            else if (sub >= 2 && sub <= 4) raw = sub - 1;
            break;
        case 0x6041: width = 2; raw = 0x8031; break;
        case 0x6061: width = 1; raw = 0; break;
        case 0x6081: raw = 100; break;
        case 0x6083: raw = w.wrongConfig && !node ? 101 : 100; break;
        case 0x6084: raw = 100; break;
        default: CHECK(false);
        }
        auto reply = OwnerRig::frame(0x581 + node, 8);
        reply.data[0] = width == 1 ? 0x4f : width == 2 ? 0x4b : 0x43;
        reply.data[1] = request.data[1]; reply.data[2] = request.data[2]; reply.data[3] = sub;
        for (unsigned i = 0; i < 4; ++i) reply.data[4 + i] = uint8_t(raw >> (8 * i));
        w.push(reply, w.now, epoch);
        return true;
    }
    static bool guard(void* context, O::SequenceId sequence, const C::SdoTransfer& work, uint64_t now) {
        auto& w = *static_cast<Wire*>(static_cast<OwnerRig::WireBase*>(context));
        if (w.commissioning && work.direction == C::SdoDirection::DOWNLOAD)
            return w.commissioning->preflight(sequence, work, now);
        for (auto* session : w.sessions) {
            if (!session) continue;
            const auto held = session->sequence();
            if (held.owner == sequence.owner && held.slot == sequence.slot && held.generation == sequence.generation)
                return session->preflight(sequence, work, now, false);
        }
        return true;
    }
    O::Transport callbacks() { auto t = plumbing(); t.transmit = transmit; t.beforeTransmit = guard; return t; }
};
struct Rig {
    C::SdoClient services;
    Wire wire;
    E::ProbePlatform platform;
    O::CanBusOwner owner;
    E::ProbeApp app;
    E::ProbeDevice device;
    E::StartupChecks startup;
    E::AxisSettingsTable table = E::defaultAxisSettings();
    uint64_t now = 0;
    uint32_t grants[2] = {};
    explicit Rig() : platform(E::ProbeCallbacks()), owner(services, wire.callbacks(), 137),
                    app(owner, platform), device(app, owner, services), startup(app, device, owner, services) {
        E::HostInterfaceFacts facts;
        facts.interfaceKnown = facts.bitrateKnown = true;
        facts.bitrateBitsPerSecond = 500000;
        CHECK(app.setHostInterfaceFacts(facts));
        L::ReadOptions options;
        options.responseTimeoutUs = 50;
        options.identityWidths = L::IdentityWidths::MEASURED_U8;
        CHECK(device.setReadOptions(options));
        startup.setPdoReadReview([](void* context, const C::SdoTransfer& transfer,
                                    M::Generation generation, uint8_t slot, uint64_t time) {
            auto& r = *static_cast<Rig*>(context);
            CHECK(transfer.direction == C::SdoDirection::UPLOAD && transfer.requireUploadReview);
            CHECK(((transfer.index >= 0x1600 && transfer.index <= 0x1603) ||
                   (transfer.index >= 0x1a00 && transfer.index <= 0x1a03)) && transfer.subindex <= 4);
            // Continue from the channel's grant even if commissioning ran since startup.
            uint32_t serial = 0, operation = 0;
            CHECK(r.services.lastExperiment(slot, serial, operation));
            ++r.grants[slot];
            const bool granted = r.services.authorizeUploadExperiment(slot, transfer, generation, serial + 1, time);
            if (!granted)
                std::fprintf(stderr, "map grant refused slot=%u object=%04x:%02x op=%u step=%u last=%u serial=%u\n",
                             unsigned(slot), unsigned(transfer.index), unsigned(transfer.subindex),
                             unsigned(transfer.operation), unsigned(transfer.step), unsigned(operation), unsigned(serial));
            return granted;
        }, this);
    }
    void begin(bool stopOthers = true) {
        // A quiet cap of 120 us: no lane's 1017:00 is nonzero unless a test says so (begin() sets the caps).
        CHECK(startup.begin(table, now, 5, 10000, stopOthers, 120));
        for (unsigned i = 0; i < 2; ++i) {
            if (!table.axes[i].nodeId || !table.axes[i].enabled || table.axes[i].role == E::NodeRole::MONITOR_ONLY)
                continue;
            if (wire.silent[i])
                CHECK(OwnerRig::keepQuarantine(owner, *services.channel(uint8_t(i)), now));
        }
    }
    void turn(uint32_t commissioningNode = 0) {
        wire.now = ++now;
        CHECK(app.service(now));
        CHECK(device.advance(now));
        E::CanRuntimeStatus status;
        status.controllerReady = true;
        status.publishedUs = now;
        for (unsigned i = 0; i < 2; ++i) {
            L::ReadTarget target;
            if (!device.target(i, target)) {
                CHECK(!table.axes[i].nodeId || !table.axes[i].enabled);
                continue;
            }
            auto& axis = status.axes[i];
            axis.binding = target.channel.binding;
            axis.nodeGeneration = target.nodeGeneration;
            axis.configured = true;
            O::Health health;
            CHECK(owner.health(axis.binding, health));
            axis.bootKnown = health.lastBootUpKnown; axis.bootUs = health.lastBootUpUs;
            axis.responseKnown = health.lastResponseKnown; axis.responseUs = health.lastResponseUs;
            axis.heartbeatKnown = health.lastHeartbeatKnown; axis.heartbeatUs = health.lastHeartbeatUs;
            axis.noResponseKnown = health.noResponseGeneration != 0;
            axis.noResponseGeneration = health.noResponseGeneration; axis.noResponseUs = health.lastNoResponseUs;
        }
        startup.advance(now, status, commissioningNode);
        retireWireStorage();
    }
    void retireWireStorage() {
        // Reuse the fake's retired transport slots; cumulative upload counters stay retained.
        bool live = false;
        for (unsigned i = 0; i < wire.sentCount; ++i) live |= wire.pending[i];
        if (!live && wire.rxRead == wire.rxWrite && wire.reportRead == wire.reportWrite) {
            wire.sentCount = wire.rxRead = wire.rxWrite = wire.reportRead = wire.reportWrite = 0;
        }
    }
    void finish() {
        for (unsigned i = 0; i < 2000 && startup.busy(); ++i) turn();
        CHECK(!startup.busy());
    }
    void boot(unsigned node) {
        M::Frame heartbeat = OwnerRig::frame(0x700 + node, 1);
        heartbeat.data[0] = 0;
        wire.push(heartbeat, now + 1, owner.controllerEpoch());
    }
    // A producer heartbeat in Pre-operational: an answer, not a boot-up.
    void beat(unsigned node) {
        M::Frame heartbeat = OwnerRig::frame(0x700 + node, 1);
        heartbeat.data[0] = 0x7f;
        wire.push(heartbeat, now + 1, owner.controllerEpoch());
    }
};
void startupReadRefusal(L::ReadKind kind, uint32_t step) {
    scenario = kind == L::ReadKind::PROBE ? "startup discovery refusal" : "startup readback refusal";
    Rig r;
    r.begin();
    const auto beforeField = [&]() {
        const auto& read = r.app.readContext();
        return read.state == M::ReadState::ACTIVE && read.kind == kind &&
               read.cursor + 1u == step && !r.app.pendingRequest().owner;
    };
    for (unsigned i = 0; i < 2000 && !beforeField(); ++i)
        r.turn();
    CHECK(beforeField() && r.app.readContext().target.channel.binding.endpoint.address == 1);
    const unsigned before = r.wire.uploads[0];
    // The recipe already reserved this read. A fresh Stopped heartbeat blocks its next field.
    auto stopped = OwnerRig::frame(0x701, 1);
    stopped.data[0] = 4;
    r.wire.push(stopped, r.now + 1, r.owner.controllerEpoch());
    r.finish();
    CHECK(r.owner.stats().queueRejected == 1 && r.wire.uploads[0] == before);
    CHECK(!r.wire.writes[0] && !r.wire.cleanupAborts && !r.startup.allowsMotion(0));
    const auto& report = r.startup.report(0);
    CHECK(report.outcome == E::StartupOutcome::UNRESOLVED);
    CHECK(report.readOutcome == M::ReadOutcome::INVALIDATED);
    CHECK(report.refusal.reason == O::BusAdmission::INVALID && report.refusal.step == step);
    CHECK(!r.startup.report(1).refusal.step &&
          r.startup.report(1).outcome == E::StartupOutcome::PASSED);
    CHECK(r.app.readContext().state == M::ReadState::EMPTY && !r.device.discovery().complete());
    r.begin();
    CHECK(!r.startup.activity().advanced);
    CHECK(!r.startup.report(0).refusal.step &&
          r.startup.report(0).readOutcome == M::ReadOutcome::NONE);
    r.beat(1);
    r.finish();
    CHECK(r.startup.ready() && !r.startup.report(0).refusal.step &&
          r.startup.report(0).readOutcome == M::ReadOutcome::SUCCESS);
    scenario = "startup runtime";
}
void silentStartup() {
    Rig r;
    r.wire.wrongFirmware = true;
    r.begin();
    CHECK(!r.startup.allowsMotion(0));
    r.finish();
    CHECK(r.startup.ready());
    CHECK(r.startup.allReleased());
    CHECK(r.startup.allowsMotion(0) && r.startup.allowsMotion(1));
    CHECK(!r.startup.report(0).heard && r.startup.report(0).answered);
    CHECK(r.startup.report(0).heartbeatKnown && r.startup.report(0).heartbeat == 0);
    CHECK(r.startup.report(0).identity.firmwareUnqualified);
    CHECK(r.grants[0] == 40 && r.grants[1] == 40);
    CHECK(r.startup.releaseCheck().state == E::StartupRelease::RELEASED);
    r.now += 10001; r.turn();
    CHECK(!r.startup.allReleased()); // Old positive release observations cannot authorize flash.
    // Backlog S31 (2026-12-15): evidence that is only too old is named, with its lane, age and budget.
    auto check = r.startup.releaseCheck();
    CHECK(check.state == E::StartupRelease::STALE && check.lane == 0 && check.budgetUs == 10000);
    CHECK(check.ageUs > 10000 && check.ageUs == r.now - r.startup.report(0).releaseUs);
    CHECK(!std::strcmp(E::startupReleaseName(check.state), "release_stale"));
    // Any other failure is named first: lane 1 without positive evidence before lane 0's old evidence.
    r.startup.invalidateRelease(1);
    check = r.startup.releaseCheck();
    CHECK(check.state == E::StartupRelease::UNRELEASED && check.lane == 1 && !check.ageUs);
    CHECK(!std::strcmp(E::startupReleaseName(check.state), "release_unproven"));
}
// Backlog S31 and S63 (2026-12-15): releaseCheck names each condition allReleased() has, and wait() names what each
// lane waits for, from the passive window to the lane's own reads.
void namedStates() {
    Rig r;
    CHECK(r.startup.releaseCheck().state == E::StartupRelease::NOT_STARTED);
    uint64_t since = 1;
    CHECK(r.startup.wait(0, r.now, since) == E::StartupWait::NONE && since == 0 && r.startup.passiveUs() == 0);
    const bool extra = !r.table.extra.empty(); // Zero extra slots when the runtime table holds only the two lanes.
    if (extra)
        r.table.extra[0].nodeId = 5; // A controlled declaration outside the two startup lanes.
    r.now = 100;
    r.begin(); // Passive window 5 us, from 100 to 105.
    CHECK(r.startup.releaseCheck().state == E::StartupRelease::BUSY && r.startup.passiveUs() == 5);
    for (unsigned ch = 0; ch < 2; ++ch)
        CHECK(r.startup.wait(ch, 104, since) == E::StartupWait::PASSIVE && since == 100);
    // The window has ended and advance() has not run since: the recipe is not being driven.
    CHECK(r.startup.wait(0, 106, since) == E::StartupWait::ADVANCE && since == 105);
    CHECK(!std::strcmp(E::startupWaitName(E::StartupWait::ADVANCE), "advance"));
    bool probed = false, read = false, queued = false;
    for (unsigned i = 0; i < 2000 && r.startup.busy(); ++i) {
        r.turn();
        const auto first = r.startup.wait(0, r.now, since);
        CHECK(first == E::StartupWait::NONE || since <= r.now);
        probed |= first == E::StartupWait::PROBE;
        read |= first == E::StartupWait::READ;
        queued |= first != E::StartupWait::NONE && r.startup.wait(1, r.now, since) == E::StartupWait::QUEUED;
    }
    CHECK(probed && read && queued && !r.startup.busy());
    CHECK(r.startup.wait(0, r.now, since) == E::StartupWait::NONE && r.startup.wait(1, r.now, since) == E::StartupWait::NONE);
    CHECK(r.startup.ready());
    const auto check = r.startup.releaseCheck();
    if (extra) {
        CHECK(check.state == E::StartupRelease::UNCHECKED && check.lane == E::AXIS_SETTINGS_CAPACITY);
        CHECK(!std::strcmp(E::startupReleaseName(check.state), "release_unchecked"));
    } else {
        CHECK(check.state == E::StartupRelease::RELEASED);
    }
}
void passiveHeartbeatWindow() {
    scenario = "late advance does not extend passive listening";
    for (unsigned time : {4u, 5u, 25u}) {
        Rig r;
        r.begin();
        r.now = time - 1;
        r.beat(2); r.turn();
        CHECK(r.startup.report(1).heard == (time < 5));
        r.finish();
        CHECK(r.startup.report(1).heard == (time < 5));
        CHECK(r.startup.report(1).answered && r.startup.ready());
        CHECK(!r.wire.writes[0] && !r.wire.writes[1]);
    }
    Rig active;
    active.begin();
    active.now = 24;
    active.turn();
    CHECK(active.startup.activity().activeLane == 0);
    active.beat(1); active.turn(); active.finish();
    CHECK(active.startup.report(0).heard && active.startup.ready());
    scenario = "startup runtime";
}
void queuedBehindExpiringLane() {
    scenario = "passive window and per-lane cutoff";
    Rig r;
    const uint64_t passive = 20000, budget = 10000;
    CHECK(r.startup.begin(r.table, r.now, passive, budget, true, 30000));
    uint64_t since = 1;
    CHECK(!r.startup.activity().advanced);
    E::CanRuntimeStatus status;
    status.controllerReady = true;
    CHECK(r.app.service(0) && r.device.advance(0));
    r.startup.advance(0, status);
    CHECK(r.startup.activity().advanced && r.startup.activity().lastAdvanceUs == 0);
    r.startup.advance(1, status, 2); // Ahead of the owner, so neither the time nor ownership may change.
    CHECK(r.startup.activity().lastAdvanceUs == 0 && !r.startup.activity().commissioningNode);
    r.now = passive - 2;
    r.turn();
    CHECK(r.startup.wait(0, r.now, since) == E::StartupWait::PASSIVE && since == 0);
    CHECK(r.startup.activity().activeLane == -1 && r.startup.activity().lastAdvanceUs == r.now);
    CHECK(!r.wire.uploads[0] && !r.wire.uploads[1]);

    // Keep lane 0 ineligible throughout its budget while lane 1 waits for the shared recipe.
    auto stopped = OwnerRig::frame(0x701, 1);
    stopped.data[0] = 4;
    r.wire.push(stopped, passive, r.owner.controllerEpoch());
    r.turn();
    CHECK(r.startup.wait(0, r.now, since) == E::StartupWait::STEP && since == passive);
    CHECK(r.startup.wait(1, r.now, since) == E::StartupWait::QUEUED && since == passive);
    const auto busy = r.startup.activity();
    CHECK(busy.activeLane == 0 && !busy.commissioningNode && busy.cutoffUs == passive + budget);
    r.now = passive + budget - 2;
    r.turn();
    CHECK(r.startup.wait(0, r.now, since) == E::StartupWait::STEP && since == passive);
    CHECK(r.startup.activity().cutoffUs == busy.cutoffUs);
    r.beat(1); // Eligibility restored at equality cannot rescue the expired check.
    r.turn();
    CHECK(r.startup.report(0).outcome == E::StartupOutcome::UNRESOLVED);
    CHECK(!r.startup.holdsNode(0) && r.startup.holdsNode(1));
    CHECK(r.startup.activity().activeLane == -1 && !r.startup.activity().commissioningNode);
    CHECK(r.startup.wait(1, r.now, since) == E::StartupWait::QUEUED && since == passive);
    CHECK(!r.wire.uploads[0] && !r.wire.uploads[1]);
    r.turn();
    CHECK(r.startup.wait(1, r.now, since) == E::StartupWait::PROBE && since == r.now);
    CHECK(r.startup.activity().activeLane == 1 && r.startup.activity().cutoffUs == r.now + budget);
    r.finish();
    CHECK(r.startup.report(1).outcome == E::StartupOutcome::PASSED && !r.startup.ready());
    CHECK(!r.wire.uploads[0] && r.wire.uploads[1] && !r.wire.writes[0] && !r.wire.writes[1]);
    scenario = "startup runtime";
}
void skippedBindings() {
    for (unsigned type = 0; type < 3; ++type) {
        Rig r;
        E::RuntimeNodeTable nodes(r.owner, r.services, r.app);
        auto row = static_cast<E::RuntimeNodeEntry>(r.table.axes[1]);
        if (type == 0) CHECK(nodes.remove(1, 0));
        if (type == 1) CHECK(nodes.setEnabled(1, false, 0));
        if (type == 2) CHECK(nodes.setRole(1, E::NodeRole::MONITOR_ONLY, 0));
        row = nodes.entry(1) ? *nodes.entry(1) : E::RuntimeNodeEntry();
        CHECK(E::setAxisSettingsNode(r.table, 1, row));
        r.begin();
        CHECK(r.startup.holdsNode(0) && !r.startup.holdsNode(1));
        r.finish();
        CHECK(r.startup.ready() && r.startup.allReleased() && !r.startup.allowsMotion(1));
        CHECK(r.startup.report(1).outcome == E::StartupOutcome::SKIPPED && !r.startup.report(1).answered);
        r.boot(2);
        r.turn();
        CHECK(!r.startup.busy() && !r.startup.takeRebootMask() && !r.startup.takeStopOthersMask());
        r.boot(1);
        r.turn();
        CHECK(!r.startup.takeStopOthersMask());
        CHECK(r.wire.uploads[0] && !r.wire.uploads[1] && !r.wire.writes[1]);
    }
}
void unavailable(bool required) {
    Rig r;
    r.table.axes[1].required = required;
    r.wire.silent[1] = true;
    r.begin(); r.finish();
    CHECK(r.startup.ready() == !required);
    CHECK(r.startup.report(1).outcome == E::StartupOutcome::UNAVAILABLE);
    CHECK(r.startup.report(1).unresolved && !r.startup.report(1).answered);
    CHECK(r.services.unresolved(1));
    CHECK(!r.startup.allowsMotion(1) && !r.startup.allReleased());
    CHECK(r.startup.releaseCheck().state == E::StartupRelease::UNRESOLVED && r.startup.releaseCheck().lane == 1);
    CHECK(r.startup.allowsMotion(0) == !required);
}
// Backlog S74 (image X, 2026-12-15, run 727): only an observed boot-up names a reboot. A lane whose check ended
// unavailable and that answers again (here its heartbeat) is a return, and a presence miss after a pass is a loss.
// Both still withdraw the lane's pass, request the stop of the other lanes and need the acknowledgement after the
// recheck, as before. Before the fix both set takeRebootMask, and the S2 log named node 1's return drive_reboot.
void laneEvents() {
    scenario = "lane return";
    Rig returned;
    returned.wire.silent[1] = true;
    returned.begin(); returned.finish();
    CHECK(returned.startup.report(1).outcome == E::StartupOutcome::UNAVAILABLE && !returned.startup.report(1).rebooted);
    CHECK(!returned.startup.takeRebootMask() && !returned.startup.takeLossMask() &&
          !returned.startup.takeReturnMask() && !returned.startup.takeStopOthersMask());
    returned.wire.silent[1] = false;
    returned.beat(2);
    returned.turn();
    CHECK(returned.startup.report(1).rebooted && returned.startup.report(1).heard);
    CHECK(!returned.startup.takeRebootMask() && !returned.startup.takeLossMask());
    CHECK(returned.startup.takeReturnMask() == 2 && !returned.startup.takeReturnMask());
    CHECK(returned.startup.takeStopOthersMask() == 1);
    // A second answer is no new loss.
    returned.beat(2);
    returned.turn();
    CHECK(!returned.startup.takeReturnMask() && !returned.startup.takeRebootMask());
    scenario = "lane loss";
    Rig lost;
    lost.begin(); lost.finish();
    CHECK(lost.startup.report(1).outcome == E::StartupOutcome::PASSED);
    // An explicit probe of node 2, now silent, times out outside the check: a presence miss.
    lost.wire.silent[1] = true;
    const uint8_t slot = 1;
    CHECK(lost.device.discover(E::DiscoveryMode::PROBE, &slot, 1, lost.now, lost.now + 10000,
                               lost.device.readOptions(L::ReadKind::PROBE, false)));
    for (unsigned i = 0; i < 2000 && !lost.startup.report(1).rebooted; ++i) lost.turn();
    CHECK(lost.startup.report(1).rebooted && !lost.startup.allowsMotion(1));
    CHECK(!lost.startup.takeRebootMask() && !lost.startup.takeReturnMask());
    if (lost.device.discovery().complete()) lost.device.discovery().release();
    if (lost.app.readContext().state != M::ReadState::EMPTY) lost.app.releaseRead();
    // A replacement recipe must not consume the previous recipe's notifications.
    CHECK(!lost.startup.begin(lost.table, lost.now, 5, 10000, true, 120));
    CHECK(lost.startup.takeLossMask() == 2);
    CHECK(!lost.startup.begin(lost.table, lost.now, 5, 10000, true, 120));
    CHECK(lost.startup.takeStopOthersMask() == 1);
    CHECK(lost.startup.begin(lost.table, lost.now, 5, 10000, true, 120));
    scenario = "startup runtime";
}
// Backlog S74 (2026-12-16): each outage of a checked lane ends in exactly one return event, however many misses it
// held. On the S2 bench (image Z, 2026-12-15, runs 792 and 796) node 2's startup probe timed out, the owner's
// timeout marker missed too, and the lane then answered with no boot-up: the console logged presence_lost and no
// lane_returned, because the second miss had consumed the "new loss". Basis: a CiA 301 heartbeat consumer and
// CANopenNode CO_HBconsumer report one timeout, then one start or remote reset; ISA-18.2 and IEC 62682 count one
// activation and one return to normal per episode.
void laneLostTwice() {
    scenario = "lane lost twice";
    Rig r;
    r.wire.silent[1] = true;
    // Default reuse policy (no keepQuarantine): the owner's timeout marker follows the lane's probe timeout.
    CHECK(r.startup.begin(r.table, r.now, 5, 10000, true, 120));
    r.finish();
    CHECK(r.startup.report(1).outcome == E::StartupOutcome::UNAVAILABLE && !r.startup.report(1).rebooted);
    // The check's own no-response is in the owner's health; the application logs it there, not from a mask.
    CHECK(!r.startup.takeRebootMask() && !r.startup.takeLossMask() &&
          !r.startup.takeReturnMask() && !r.startup.takeStopOthersMask());
    L::ReadTarget target;
    O::Health health;
    CHECK(r.device.target(1, target) && r.owner.health(target.channel.binding, health));
    const auto misses = health.noResponseGeneration;
    // The probe (1000:00) and the owner's marker (1018:01), which left while the check closed and misses after it.
    CHECK(r.wire.uploads[1] == 2 && misses);
    for (unsigned i = 0; i < 2000 && !r.startup.report(1).rebooted; ++i) r.turn();
    CHECK(r.owner.health(target.channel.binding, health) && health.noResponseGeneration == misses + 1);
    CHECK(r.wire.uploads[1] == 2);
    CHECK(r.startup.report(1).rebooted && !r.startup.allowsMotion(1));
    CHECK(!r.startup.takeRebootMask() && !r.startup.takeLossMask() && !r.startup.takeReturnMask());
    CHECK(r.startup.takeStopOthersMask() == 1);
    r.wire.silent[1] = false;
    r.beat(2);
    r.turn();
    CHECK(r.startup.takeReturnMask() == 2 && !r.startup.takeReturnMask());
    CHECK(!r.startup.takeRebootMask() && !r.startup.takeLossMask());
    // The recheck waits for a marker no owner sends here (the owner's one step failed, and no boot-up came), so
    // it ends unresolved at its 10 ms budget, with the lane now answering: the outage ended already.
    for (unsigned i = 0; i < 20000 && r.startup.busy(); ++i) r.turn();
    CHECK(!r.startup.busy() && r.startup.report(1).outcome == E::StartupOutcome::UNRESOLVED);
    r.beat(2);
    r.turn();
    CHECK(!r.startup.takeReturnMask() && !r.startup.takeRebootMask() && !r.startup.takeLossMask());
    scenario = "startup runtime";
}
void laneReturnsDuringPeerRead() {
    scenario = "return while the peer retains a state read";
    Rig r;
    r.wire.silent[1] = true;
    CHECK(r.startup.begin(r.table, r.now, 5, 10000, true, 120));
    for (unsigned i = 0; i < 2000 && !r.wire.uploads[1]; ++i) r.turn();
    CHECK(r.wire.uploads[1] == 1);
    r.wire.silent[1] = false; // The probe misses, but the owner's timeout marker will get an answer.
    r.finish();
    CHECK(r.startup.report(1).outcome == E::StartupOutcome::UNAVAILABLE);
    CHECK(r.device.selectSlot(0));
    CHECK(r.app.requestState(r.now, r.now + 10000, r.device.readOptions(L::ReadKind::STATE, false),
                             MoveRig::bit(L::StateBlock::STATUS)));
    const auto operation = r.app.readContext().operation;
    for (unsigned i = 0; i < 100 && r.app.readContext().state == M::ReadState::ACTIVE; ++i) {
        r.turn();
        if (r.owner.result(r.app.pendingRequest())) CHECK(r.app.advanceRead(r.now));
    }
    L::StateObservation before, after;
    CHECK(operation && r.app.getStateBlock(L::StateBlock::STATUS, r.now, 0, before));
    uint64_t since = 0, later = 0;
    CHECK(r.startup.wait(1, r.now, since) == E::StartupWait::READ_CONTEXT);
    CHECK(r.startup.takeReturnMask() == 2 && !r.startup.takeRebootMask());
    const unsigned sent = r.wire.uploads[0] + r.wire.uploads[1];
    r.now += 40000000;
    r.beat(2);
    r.turn();
    CHECK(r.startup.busy() && r.startup.wait(1, r.now, later) == E::StartupWait::READ_CONTEXT);
    CHECK(r.startup.activity().activeLane == -1 && r.startup.activity().lastAdvanceUs == r.now);
    CHECK(later == since && r.now - since >= 40000000 && r.wire.uploads[0] + r.wire.uploads[1] == sent);
    CHECK(r.app.readContext().operation == operation && r.app.getStateBlock(L::StateBlock::STATUS, r.now, 0, after));
    CHECK(after.statusword == before.statusword && after.window.earliestUs == before.window.earliestUs);
    CHECK(!r.startup.takeReturnMask() && r.startup.takeStopOthersMask() == 1);
    CHECK(r.app.releaseRead());
    r.turn();
    CHECK(r.startup.wait(1, r.now, since) == E::StartupWait::PROBE && since == r.now);
    CHECK(r.startup.activity().activeLane == 1 && r.startup.activity().cutoffUs == r.now + 10000);
    r.finish();
    CHECK(r.startup.report(1).outcome == E::StartupOutcome::ACK_REQUIRED && !r.startup.allowsMotion(1));
    CHECK(!r.startup.takeReturnMask() && !r.startup.takeRebootMask() && !r.startup.takeLossMask());
    CHECK(!r.startup.takeStopOthersMask() && !r.wire.writes[0] && !r.wire.writes[1]);
    scenario = "startup runtime";
}
// The last lane checked is not still running when a peer's recheck waits on external discovery.
void missWhilePeerRecheckQueued() {
    scenario = "external probe misses during a queued peer recheck";
    Rig r;
    r.begin(); r.finish();
    CHECK(r.startup.ready());
    const uint8_t slot = 1;
    L::ReadTarget target;
    O::Health health;
    CHECK(r.device.target(slot, target) && r.owner.health(target.channel.binding, health));
    const auto misses = health.noResponseGeneration;
    r.wire.silent[slot] = true;
    CHECK(r.device.discover(E::DiscoveryMode::PROBE, &slot, 1, r.now, r.now + 10000,
                            r.device.readOptions(L::ReadKind::PROBE, false)));
    const auto discovery = r.device.discoveryOperation();
    r.boot(1);
    r.turn();
    uint64_t since = 0;
    CHECK(r.startup.wait(0, r.now, since) == E::StartupWait::READ_CONTEXT);
    const auto operation = r.app.readContext().operation;
    CHECK(r.startup.activity().activeLane == -1 && r.startup.holdsNode(0) && !r.startup.holdsNode(1));
    CHECK(r.startup.takeRebootMask() == 1 && r.startup.takeStopOthersMask() == 2);
    for (unsigned i = 0; i < 2000 && !r.device.discovery().complete(); ++i) r.turn();
    CHECK(r.owner.health(target.channel.binding, health) && health.noResponseGeneration == misses + 1);
    CHECK(r.startup.wait(0, r.now, since) == E::StartupWait::DISCOVERY && r.startup.activity().activeLane == -1);
    const auto* held = r.device.discovery().result(0);
    CHECK(held && held->slot == slot && held->outcome == E::DiscoveryOutcome::NO_RESPONSE);
    CHECK(operation && held->read.operation == operation);
    CHECK(r.startup.takeLossMask() == 2 && r.startup.takeStopOthersMask() == 1);
    CHECK(r.startup.report(1).outcome == E::StartupOutcome::UNAVAILABLE && !r.startup.allowsMotion(1));
    r.turn();
    CHECK(!r.startup.takeLossMask() && !r.startup.takeStopOthersMask());
    CHECK(!r.startup.takeRebootMask() && !r.startup.takeReturnMask());
    CHECK(r.device.discoveryOperation() == discovery && r.device.discovery().release());
    CHECK(!r.wire.writes[0] && !r.wire.writes[1]);
    scenario = "startup runtime";
}
// A passed lane misses an explicit probe, then the owner's timeout marker, and then answers, with a boot-up or
// without. The outage is announced once and ends once: drive_reboot when the boot-up was observed, else
// lane_returned.
void laneOutage(bool bootUp, bool holdResult = false, bool delayedReply = false) {
    scenario = bootUp ? "outage ends at boot-up" : "outage ends at answer";
    Rig r;
    r.begin();
    if (delayedReply) r.boot(2);
    r.finish();
    CHECK(r.startup.report(1).outcome == E::StartupOutcome::PASSED);
    r.wire.silent[1] = true;
    const uint8_t slot = 1;
    L::ReadTarget target;
    CHECK(r.device.target(1, target));
    O::Health health;
    CHECK(r.owner.health(target.channel.binding, health));
    const auto misses = health.noResponseGeneration;
    CHECK(r.device.discover(E::DiscoveryMode::PROBE, &slot, 1, r.now, r.now + 10000,
                            r.device.readOptions(L::ReadKind::PROBE, false)));
    for (unsigned i = 0; i < 2000 && !r.startup.report(1).rebooted; ++i) r.turn();
    CHECK(r.startup.report(1).rebooted && !r.startup.allowsMotion(1));
    CHECK(r.startup.takeLossMask() == 2 && r.startup.takeStopOthersMask() == 1);
    CHECK(!r.startup.takeRebootMask() && !r.startup.takeReturnMask());
    for (unsigned i = 0; i < 2000 && !r.device.discovery().complete(); ++i) r.turn();
    if (!holdResult) CHECK(r.device.discovery().release());
    const unsigned probes = r.wire.uploads[1];
    for (unsigned i = 0; i < 2000; ++i) {
        r.turn();
        CHECK(r.owner.health(target.channel.binding, health));
        if (health.noResponseGeneration != misses + 1) break;
    }
    CHECK(r.wire.uploads[1] == probes + 1 && health.noResponseGeneration == misses + 2); // The owner's marker missed.
    r.turn();
    CHECK(!r.startup.takeLossMask() && !r.startup.takeStopOthersMask());
    CHECK(!r.startup.takeRebootMask() && !r.startup.takeReturnMask());
    if (delayedReply) {
        // A late frame captured on the earlier boot cannot end this outage
        // or consume the one return notification due on a fresh heartbeat.
        const auto* node = r.services.node(1);
        CHECK(node->strictBoundary && node->boundaryUs == 1);
        r.wire.push(OwnerRig::uploadReply4(0x582, 0x1000, 0, 1),
                    node->boundaryUs, r.owner.controllerEpoch());
        r.turn();
        CHECK(r.owner.health(target.channel.binding, health));
        CHECK(health.lastResponseKnown && health.lastResponseUs == r.now);
        CHECK(!health.lastResponseBoundaryMet && r.services.unresolved(1));
        CHECK(!r.startup.takeReturnMask() && !r.startup.busy());
        CHECK(!r.startup.takeStopOthersMask() && !r.startup.allowsMotion(1));
        CHECK(r.wire.uploads[1] == probes + 1);
    }
    r.wire.silent[1] = false;
    if (bootUp) r.boot(2); else r.beat(2);
    r.turn();
    CHECK(r.startup.takeRebootMask() == (bootUp ? 2 : 0));
    CHECK(r.startup.takeReturnMask() == (bootUp ? 0 : 2));
    CHECK(!r.startup.takeLossMask());
    if (holdResult) {
        // A retained external result owns the workspace. Its wait is outside the axis check budget.
        uint64_t since = 0, later = 0;
        CHECK(r.startup.wait(1, r.now, since) == E::StartupWait::DISCOVERY);
        const auto discovery = r.device.discoveryOperation();
        const auto* held = r.device.discovery().result(0);
        CHECK(discovery && held && held->read.operation && held->outcome == E::DiscoveryOutcome::NO_RESPONSE);
        const auto operation = held->read.operation;
        const unsigned sent = r.wire.uploads[0] + r.wire.uploads[1];
        r.now += 138000000;
        r.turn();
        CHECK(r.startup.busy() && r.startup.wait(1, r.now, later) == E::StartupWait::DISCOVERY);
        CHECK(r.startup.activity().activeLane == -1 && !r.startup.activity().marker.owner);
        CHECK(later == since && r.now - since >= 138000000 && r.device.discovery().complete());
        held = r.device.discovery().result(0);
        CHECK(r.device.discoveryOperation() == discovery && held && held->read.operation == operation);
        CHECK(held->outcome == E::DiscoveryOutcome::NO_RESPONSE && held->slot == slot);
        CHECK(r.wire.uploads[0] + r.wire.uploads[1] == sent && !r.wire.writes[0] && !r.wire.writes[1]);
        CHECK(r.device.discovery().release());
        r.turn();
    }
    // A boot-up lets the recheck send its own marker. Without one it waits for a marker nobody sends here and
    // ends unresolved at its budget.
    const auto check = r.startup.activity();
    CHECK(check.activeLane == 1 && check.cutoffUs == r.now + 10000);
    uint64_t since = 0;
    if (bootUp) {
        CHECK(r.startup.wait(1, r.now, since) == E::StartupWait::MARKER && since == r.now);
        CHECK(check.marker.owner == &r.owner && check.marker.generation && !r.owner.result(check.marker));
        CHECK(r.owner.health(target.channel.binding, health) &&
              health.lastAttemptKnown && health.lastAttemptUs == r.now);
        CHECK(health.lastHandoffKnown && health.lastHandoffUs < health.lastAttemptUs);
        r.turn();
        CHECK(r.owner.mayHaveTransmitted(check.marker));
        CHECK(r.owner.health(target.channel.binding, health) &&
              health.lastHandoffKnown && health.lastHandoffAccepted && health.lastHandoffUs == r.now);
    } else if (holdResult) {
        CHECK(r.startup.wait(1, r.now, since) == E::StartupWait::STEP && !check.marker.owner);
        r.now = check.cutoffUs - 2;
        r.turn();
        CHECK(r.startup.holdsNode(1) && r.startup.activity().cutoffUs == check.cutoffUs);
        r.turn();
        CHECK(!r.startup.holdsNode(1) && r.startup.report(1).outcome == E::StartupOutcome::UNRESOLVED);
    }
    for (unsigned i = 0; i < 20000 && r.startup.busy(); ++i) r.turn();
    CHECK(r.startup.activity().activeLane == -1 && !r.startup.activity().marker.owner);
    CHECK(!r.startup.busy());
    CHECK(r.startup.report(1).outcome == (bootUp ? E::StartupOutcome::ACK_REQUIRED : E::StartupOutcome::UNRESOLVED));
    r.beat(2);
    r.turn();
    CHECK(!r.startup.takeRebootMask() && !r.startup.takeReturnMask() && !r.startup.takeLossMask());
    CHECK(!r.startup.takeStopOthersMask() && !r.wire.writes[0] && !r.wire.writes[1]);
    scenario = "startup runtime";
}
void mismatches() {
    Rig product;
    product.wire.wrongProduct = true;
    product.begin(); product.finish();
    CHECK(!product.startup.ready());
    CHECK(product.startup.report(0).outcome == E::StartupOutcome::IDENTITY_MISMATCH);
    // The default (test-bench) recipe lists the differences and still passes.
    Rig reported;
    reported.wire.wrongConfig = true;
    reported.begin(); reported.finish();
    const auto& seen = reported.startup.report(0);
    CHECK(reported.startup.ready() && seen.outcome == E::StartupOutcome::PASSED);
    CHECK(seen.mismatchCount == 2 && seen.blockingCount == 0 && reported.startup.allowsMotion(0));
    CHECK(seen.mismatches[0].index == 0x1017 && seen.mismatches[0].policy == E::ExpectPolicy::REPORT);
    CHECK(seen.mismatches[0].expected == 0 && seen.mismatches[0].maximum == 0 && seen.mismatches[0].observed == 1000);
    CHECK(seen.mismatches[1].index == 0x6083 && seen.mismatches[1].expected == 100 && seen.mismatches[1].observed == 101);
    // EXACT blocks on the same two differences.
    Rig settings;
    settings.wire.wrongConfig = true;
    settings.table.axes[0].expectHeartbeat = settings.table.axes[0].expectRamps = E::ExpectPolicy::EXACT;
    settings.begin(); settings.finish();
    const auto& report = settings.startup.report(0);
    CHECK(!settings.startup.ready() && !settings.startup.allowsMotion(0));
    CHECK(report.outcome == E::StartupOutcome::CONFIG_MISMATCH);
    CHECK(report.mismatchCount == 2 && report.blockingCount == 2);
    CHECK(report.mismatches[0].index == 0x1017 && report.mismatches[0].observed == 1000);
    CHECK(report.mismatches[0].policy == E::ExpectPolicy::EXACT);
    CHECK(report.mismatches[1].index == 0x6083 && report.mismatches[1].observed == 101);
    CHECK(settings.startup.allReleased());
    // RANGE accepts its inclusive bounds (6083 101 at the minimum, 1017 1000 at the maximum).
    Rig inside;
    inside.wire.wrongConfig = true;
    auto& in = inside.table.axes[0];
    in.expectRamps = in.expectHeartbeat = E::ExpectPolicy::RANGE;
    in.accelerationMinMs = 101; in.accelerationMaxMs = 500;
    in.decelerationMinMs = 100; in.decelerationMaxMs = 100;
    in.heartbeatMin = 500; in.heartbeatMax = 1000;
    inside.begin(); inside.finish();
    CHECK(inside.startup.report(0).outcome == E::StartupOutcome::PASSED && inside.startup.report(0).mismatchCount == 0);
    // One past each bound blocks, and the record carries the range.
    Rig outside;
    outside.wire.wrongConfig = true;
    auto& out = outside.table.axes[0];
    out.expectRamps = out.expectHeartbeat = E::ExpectPolicy::RANGE;
    out.accelerationMinMs = 102; out.accelerationMaxMs = 500;
    out.heartbeatMax = 999;
    outside.begin(); outside.finish();
    const auto& far = outside.startup.report(0);
    CHECK(far.outcome == E::StartupOutcome::CONFIG_MISMATCH && far.mismatchCount == 2 && far.blockingCount == 2);
    CHECK(far.mismatches[0].index == 0x1017 && far.mismatches[0].policy == E::ExpectPolicy::RANGE);
    CHECK(far.mismatches[0].expected == 0 && far.mismatches[0].maximum == 999 && far.mismatches[0].observed == 1000);
    CHECK(far.mismatches[1].index == 0x6083 && far.mismatches[1].expected == 102 && far.mismatches[1].maximum == 500);
    // OFF does not read the ramps at all; lane 1 keeps the default report.
    Rig off;
    off.wire.wrongConfig = true;
    off.table.axes[0].expectRamps = E::ExpectPolicy::OFF;
    off.table.axes[0].expectHeartbeat = E::ExpectPolicy::OFF;
    off.begin(); off.finish();
    CHECK(off.startup.report(0).outcome == E::StartupOutcome::PASSED && off.startup.report(0).mismatchCount == 0);
    CHECK(off.startup.report(0).heartbeatKnown && off.startup.report(0).heartbeat == 1000);
    CHECK(off.wire.uploads[0] + 3 == reported.wire.uploads[0]); // 6081, 6083 and 6084 (DRIVER_MOTION_PARAMETERS).
}
// S69 fix A (2026-12-14): the evidence-age cap is its own setting, not the passive window, and follows the
// producer heartbeat each lane's check reads; setAge() overrides it and end() gives the old caps back.
void evidenceAge() {
    Rig r;
    CHECK(!r.startup.begin(r.table, r.now, 5, 10000, true, 0));
    CHECK(!r.startup.begin(r.table, r.now, 5, 10000, true, E::STARTUP_AGE_LIMIT_US + 1));
    CHECK(!r.startup.started() && r.startup.ageSource(0) == E::StartupAgeSource::NONE);
    r.wire.wrongConfig = true; // Lane 0 reads 1017:00 = 1000 ms, lane 1 reads 0.
    r.table.axes[0].expectHeartbeat = E::ExpectPolicy::EXACT; // A blocking report that end() must keep.
    r.begin();
    for (unsigned i = 0; i < 2; ++i)
        CHECK(r.startup.serviceAge(i) == 120 && r.startup.ageSource(i) == E::StartupAgeSource::QUIET);
    r.finish();
    CHECK(r.startup.report(0).heartbeatKnown && r.startup.report(0).heartbeat == 1000);
    CHECK(r.startup.serviceAge(0) == 1500000 && r.startup.ageSource(0) == E::StartupAgeSource::HEARTBEAT);
    CHECK(r.startup.serviceAge(1) == 120 && r.startup.ageSource(1) == E::StartupAgeSource::QUIET);
    CHECK(!std::strcmp(E::startupAgeSourceName(r.startup.ageSource(0)), "auto-heartbeat"));
    // Explicit caps apply at once while the startup sets the lane's cap; zero returns to the automatic rule.
    CHECK(!r.startup.setAge(1, E::STARTUP_AGE_LIMIT_US + 1, r.now));
    CHECK(!r.startup.setAge(E::AXIS_SETTINGS_CAPACITY, 1000, r.now));
    CHECK(r.startup.serviceAge(1) == 120 && !r.startup.ageSetting(1));
    CHECK(r.startup.setAge(1, 2000000, r.now));
    CHECK(r.startup.serviceAge(1) == 2000000 && r.startup.ageSource(1) == E::StartupAgeSource::SET);
    CHECK(r.startup.ageSetting(1) == 2000000);
    CHECK(r.startup.setAge(1, 0, r.now));
    CHECK(r.startup.serviceAge(1) == 120 && r.startup.ageSource(1) == E::StartupAgeSource::QUIET);
    CHECK(r.startup.setAge(0, E::STARTUP_AGE_LIMIT_US, r.now) && r.startup.serviceAge(0) == E::STARTUP_AGE_LIMIT_US);
    CHECK(r.startup.setAge(0, 0, r.now));
    CHECK(r.startup.serviceAge(0) == 1500000 && r.startup.ageSource(0) == E::StartupAgeSource::HEARTBEAT);
    CHECK(r.startup.setAge(1, 2000000, r.now));
    // end() gives back the caps from before the first begin (lifecycle-only) and keeps every report.
    const unsigned uploads = r.wire.uploads[0] + r.wire.uploads[1];
    CHECK(r.startup.end(r.now));
    for (unsigned i = 0; i < 2; ++i)
        CHECK(r.startup.serviceAge(i) == UINT64_MAX && r.startup.ageSource(i) == E::StartupAgeSource::NONE);
    CHECK(r.startup.report(0).outcome == E::StartupOutcome::CONFIG_MISMATCH && r.startup.report(0).heartbeat == 1000);
    CHECK(r.wire.uploads[0] + r.wire.uploads[1] == uploads && !r.wire.writes[0] && !r.wire.writes[1]);
    // Outside a startup an explicit cap waits for the next begin, which keeps the earlier explicit cap too.
    CHECK(r.startup.setAge(0, 3000000, r.now) && r.startup.serviceAge(0) == UINT64_MAX);
    r.begin();
    CHECK(r.startup.serviceAge(0) == 3000000 && r.startup.ageSource(0) == E::StartupAgeSource::SET);
    CHECK(r.startup.serviceAge(1) == 2000000 && r.startup.ageSource(1) == E::StartupAgeSource::SET);
    CHECK(r.startup.busy() && !r.startup.end(r.now) && r.startup.serviceAge(0) == 3000000);
    r.finish();
    CHECK(r.startup.serviceAge(0) == 3000000); // The read 1017:00 does not replace an explicit cap.
    CHECK(r.startup.end(r.now) && r.startup.serviceAge(0) == UINT64_MAX && r.startup.serviceAge(1) == UINT64_MAX);
}
void bootDuringCommissioningWait(bool stopOthers) {
    scenario = "boot during a configuration recheck queued behind commissioning";
    Rig r;
    r.begin(stopOthers); r.finish();
    r.beat(2); r.turn();
    const auto old = r.services.channel(1)->binding;
    auto next = old;
    ++next.configurationGeneration;
    CHECK(r.services.advanceConfiguration(1, old, next, r.now));
    const auto uploads = r.wire.uploads[1];
    r.turn(2);
    uint64_t since = 0;
    CHECK(r.startup.wait(1, r.now, since) == E::StartupWait::QUEUED);
    CHECK(!r.startup.allowsMotion(1) && !r.startup.takeRebootMask() && !r.startup.takeStopOthersMask());

    r.boot(2); r.turn(2);
    CHECK(r.startup.takeRebootMask() == 2);
    CHECK(r.startup.takeStopOthersMask() == (stopOthers ? 1 : 0));
    r.boot(2); r.turn(2);
    CHECK(r.startup.wait(1, r.now, since) == E::StartupWait::QUEUED);
    CHECK(!r.startup.takeRebootMask() && !r.startup.takeStopOthersMask() && r.wire.uploads[1] == uploads);
    r.finish();
    CHECK(r.startup.report(1).outcome == E::StartupOutcome::ACK_REQUIRED);
    CHECK(!r.startup.takeRebootMask() && !r.startup.takeStopOthersMask());
    CHECK(!r.startup.takeReturnMask() && !r.startup.takeLossMask());
    // A passed check restores notification even before acknowledgement.
    r.boot(2); r.turn();
    CHECK(r.startup.takeRebootMask() == 2);
    CHECK(r.startup.takeStopOthersMask() == (stopOthers ? 1 : 0));
    r.finish();
    CHECK(!r.wire.writes[0] && !r.wire.writes[1]);
    scenario = "startup runtime";
}
void reboot(bool stopOthers) {
    Rig r;
    r.begin(stopOthers); r.finish();
    r.startup.invalidateRelease(0); // An admitted motion withdraws release evidence.
    CHECK(!r.startup.allReleased());
    r.boot(1); r.turn();
    CHECK(!r.startup.allowsMotion(0) && r.startup.allowsMotion(1));
    CHECK(r.startup.takeRebootMask() == 1);
    CHECK(r.startup.takeStopOthersMask() == (stopOthers ? 2 : 0));
    CHECK(!r.startup.acknowledge(0));
    r.finish();
    if (r.startup.report(0).outcome != E::StartupOutcome::ACK_REQUIRED)
        std::fprintf(stderr, "recheck outcome=%s read=%u unresolved=%d replies=%u grants=%u\n",
                     E::startupOutcomeName(r.startup.report(0).outcome), unsigned(r.startup.report(0).readOutcome),
                     r.services.unresolved(0), r.wire.uploads[0], r.grants[0]);
    CHECK(r.startup.report(0).outcome == E::StartupOutcome::ACK_REQUIRED);
    CHECK(!r.startup.allowsMotion(0) && !r.startup.ready());
    // A second manually requested startup cannot substitute for the operator acknowledgment.
    r.begin(stopOthers); r.finish();
    CHECK(r.startup.report(0).outcome == E::StartupOutcome::ACK_REQUIRED);
    CHECK(!r.startup.allowsMotion(0));
    CHECK(r.startup.acknowledge(0));
    CHECK(r.startup.ready() && r.startup.allowsMotion(0));
}
void bootDuringStartup() {
    Rig passive;
    passive.begin(); passive.boot(1); passive.finish();
    CHECK(passive.startup.ready() && passive.startup.report(0).heard);

    Rig concurrent;
    concurrent.begin();
    for (unsigned i = 0; i < 1000 && concurrent.startup.report(0).outcome != E::StartupOutcome::PASSED; ++i)
        concurrent.turn();
    CHECK(concurrent.startup.report(0).outcome == E::StartupOutcome::PASSED && concurrent.startup.busy());
    concurrent.boot(1); concurrent.turn(); concurrent.finish();
    CHECK(concurrent.startup.report(0).outcome == E::StartupOutcome::ACK_REQUIRED);
    CHECK(!concurrent.startup.allowsMotion(0) && !concurrent.startup.ready());
    CHECK(concurrent.startup.acknowledge(0) && concurrent.startup.ready());
}
// A commissioning inventory can consume higher operation IDs than this startup's own producer.
// In run 982 the two final 1603:04 reads used operations 200 and 218 on the same live channels.
void startupAfterInventory() {
    Rig r;
    r.begin();
    const uint32_t previous[2] = {200, 218};
    for (uint8_t slot = 0; slot < 2; ++slot) {
        L::ReadTarget target;
        CHECK(r.device.target(slot, target));
        C::SdoTransfer last;
        last.channel = target.channel;
        last.operation = last.request = previous[slot];
        last.step = 5;
        last.index = 0x1603;
        last.subindex = 4;
        last.size = 4;
        last.requireUploadReview = true;
        last.deadlineUs = 10000;
        CHECK(r.services.authorizeUploadExperiment(slot, last, target.nodeGeneration, 95, r.now));
        r.services.clearUploadExperiment(slot); // Releasing a grant must preserve the channel's history.
    }
    r.finish();
    for (uint8_t slot = 0; slot < 2; ++slot) {
        const auto& report = r.startup.report(slot);
        CHECK(report.answered && report.heartbeatKnown && !report.unresolved);
        CHECK(report.outcome == E::StartupOutcome::PASSED && report.released);
        CHECK(r.grants[slot] == 40 && r.wire.writes[slot] == 0);
        uint32_t serial = 0, operation = 0;
        CHECK(r.services.lastExperiment(slot, serial, operation));
        CHECK(serial == 135 && operation > previous[slot]);
    }
    CHECK(r.startup.ready());
}
void reviewRequired() {
    Rig noReview;
    noReview.startup.setPdoReadReview(nullptr, nullptr);
    noReview.begin(); noReview.finish();
    CHECK(noReview.startup.report(0).outcome == E::StartupOutcome::UNRESOLVED);
    CHECK(noReview.grants[0] == 0 && noReview.grants[1] == 0);
    CHECK(!noReview.startup.ready());

    Rig noReuse;
    noReuse.begin(); noReuse.finish();
    CHECK(OwnerRig::keepQuarantine(noReuse.owner, *noReuse.services.channel(0), noReuse.now));
    const auto count = noReuse.wire.uploads[0];
    noReuse.boot(1); noReuse.turn(); noReuse.finish();
    CHECK(noReuse.startup.report(0).outcome == E::StartupOutcome::UNRESOLVED);
    CHECK(noReuse.wire.uploads[0] == count && noReuse.services.unresolved(0));
    CHECK(!noReuse.startup.acknowledge(0));
}
void controllerLossDuringStartup() {
    Rig r;
    r.begin();
    for (unsigned i = 0; i < 1000 && r.startup.report(0).outcome != E::StartupOutcome::PASSED; ++i)
        r.turn();
    CHECK(r.startup.report(0).outcome == E::StartupOutcome::PASSED && r.startup.busy());
    CHECK(r.owner.reportController(C::ControllerState::BUS_OFF, r.now));
    CHECK(!r.startup.ready() && !r.startup.allowsMotion(0) && !r.startup.allReleased());
    r.turn();
    CHECK(r.startup.report(0).outcome != E::StartupOutcome::PASSED);
    CHECK(!r.startup.ready() && !r.startup.report(0).released);

    Rig gap;
    gap.begin(); gap.finish();
    gap.boot(1);
    gap.wire.now = ++gap.now;
    CHECK(gap.app.service(gap.now)); // Boot already invalidated the owner route.
    CHECK(!gap.startup.ready() && !gap.startup.allowsMotion(0) && !gap.startup.allReleased());
    // The boot-up changed the route and quarantined its channel; the route change is named (backlog S31).
    const auto check = gap.startup.releaseCheck();
    CHECK(gap.services.unresolved(0) && check.state == E::StartupRelease::ROUTE && check.lane == 0);
    CHECK(!std::strcmp(E::startupReleaseName(check.state), "release_route_changed"));
    CHECK(gap.startup.allowsMotion(1));
}
struct MotionLane {
    E::AxisSession session;
    L::ReadTarget target;
    M::AxisConfig coordinates;
    M::AxisReference reference;
    E::ProbeMotion motion;
    L::IdentityObservation identity;
    L::ReadContext state;
    MotionLimitsRig::Evidence limits;
    MotionLane(E::ProbeApp& app, O::CanBusOwner& owner)
        : session(owner), motion(app, owner, session, target, coordinates, reference) {}
};
// Reuse the measured-gate fake motion model, but the complete startup recipe, actual
// route identities and all supervisors run through the application's normal entry points.
struct MotionRig : Rig {
    MotionLane first, second;
    E::ProbeConsole console;
    E::CanRuntimeDetail::IngressState ingress;
    E::HeadlessJob job;
    E::CanRuntimeMotion runtime;
    E::AxisSettingsStore store;
    E::ApplicationEventLog log;
    explicit MotionRig(bool stopOthers, bool prepareMotion = true)
        : first(app, owner), second(app, owner), console(app, owner, platform),
          job(ingress), runtime(console, owner, ingress, job) {
        wire.motionModel = true;
        wire.sessions[0] = &first.session;
        wire.sessions[1] = &second.session;
        CHECK(E::canRuntimeConfigure(ingress, E::CanRuntimeHooks()));
        CHECK(console.attachDevice(device));
        CHECK(console.attachStartup(startup, table, store, log, E::ApplicationEventStore()));
        table.axes[0].mode = table.axes[1].mode = 1;
        if (!prepareMotion) table.axes[0].expectRpdo = E::ExpectPolicy::REPORT;
        auto options = MoveRig::reads();
        options.identityWidths = L::IdentityWidths::MEASURED_U8;
        CHECK(device.setReadOptions(options));
        CHECK(console.beginStartup(now, 50000, 1000000, stopOthers));
        if (!prepareMotion) {
            // Keep the commissioning session's operation numbers continuous across startup.
            CHECK(device.target(0, first.target));
            CHECK(app.openAxis(first.session, first.target, L::SettingsModel::CL86_C, now));
        }
        for (unsigned i = 0; i < 2000 && startup.busy(); ++i) tick();
        CHECK(startup.ready() && !wire.writes[0] && !wire.writes[1]);
        if (prepareMotion) { arm(0); arm(1); }
        E::CanRuntimeMotion::Board board;
        board.context = this;
        board.check = [](void* context, const E::CanCommand& command, const E::ConsoleLine*, uint64_t time, uint64_t&) -> const char* {
            if (command.kind != E::CanCommandKind::STOP) return nullptr;
            auto& r = *static_cast<MotionRig*>(context);
            auto& axis = r.lane(command.channel);
            E::StopPolicy policy;
            policy.deadlineUs = time + MoveRig::LEAD;
            policy.options.service = MoveRig::reads();
            policy.options.observationIntervalUs = 1000;
            policy.options.maximumAgeUs = 0;
            const auto& observed = axis.session.moveObservation();
            return axis.motion.setStopPrerequisites(observed.state == M::ReadState::SUCCEEDED ? observed : axis.state, policy)
                       ? nullptr : "stop_policy_refused";
        };
        runtime.setBoard(board);
        tick();
    }
    MotionLane& lane(unsigned ch) { return ch ? second : first; }
    void tick() {
        now += MoveRig::TICK;
        wire.now = now;
        CHECK(app.service(now));
        console.service(now);
        // Commissioning progresses in the console turn, before runtime observes startup.
        if (wire.commissioning && wire.commissioning->active())
            wire.commissioning->service(now);
        CHECK(E::canRuntimeService(ingress, runtime.executor(), now));
        retireWireStorage();
    }
    C::SdoCompletion settle(E::AxisSession& session) {
        C::SdoCompletion completion;
        for (unsigned i = 0; i < 20; ++i) {
            tick();
            if (session.settle(completion)) return completion;
        }
        CHECK(false);
        return completion;
    }
    void read(MotionLane& axis, L::ReadContext& context) {
        while (context.state == M::ReadState::ACTIVE) {
            L::PreparedRead next;
            CHECK(L::nextRead(context, now, next) && next.ready);
            CHECK(axis.session.admitPrepared(next.transfer, now) == O::BusAdmission::ACCEPTED);
            const auto completion = settle(axis.session);
            CHECK(L::advanceRead(context, completion, now));
        }
        CHECK(context.state == M::ReadState::SUCCEEDED);
    }
    void arm(unsigned ch) {
        auto& axis = lane(ch);
        CHECK(device.target(ch, axis.target));
        axis.coordinates = MoveRig::axisConfig(ch + 1);
        axis.coordinates.binding = axis.target.channel.binding;
        CHECK(app.openAxis(axis.session, axis.target, L::SettingsModel::CL86_C, now));
        CHECK(console.attachMotion(axis.motion));
        L::ReadContext identity;
        auto identityOptions = MoveRig::reads();
        identityOptions.identityWidths = L::IdentityWidths::MEASURED_U8;
        auto deadline = now + MoveRig::LEAD;
        CHECK(L::prepareIdentity(identity, axis.target, axis.session.beginOperation(deadline, now), now, deadline, identityOptions));
        read(axis, identity);
        CHECK(L::getIdentity(identity, axis.target, now, 0, axis.identity));
        // Explicit caller setup, as in MoveRig::ready. Startup itself sent no downloads.
        deadline = now + MoveRig::LEAD;
        C::SdoTransfer enable;
        enable.channel = axis.target.channel;
        enable.operation = enable.request = axis.session.beginOperation(deadline, now);
        enable.step = 1;
        enable.index = 0x6040;
        enable.size = 2;
        enable.direction = C::SdoDirection::DOWNLOAD;
        enable.data[0] = 0x0f;
        enable.deadlineUs = deadline;
        enable.responseTimeoutUs = MoveRig::RESPONSE;
        CHECK(axis.session.admitPrepared(enable, now) == O::BusAdmission::ACCEPTED);
        CHECK(settle(axis.session).outcome == C::SdoOutcome::SUCCESS);
        deadline = now + MoveRig::LEAD;
        L::DriverContext driver;
        CHECK(L::prepareDriverRead(driver, axis.target, axis.session.beginOperation(deadline, now), now, deadline,
                                   MoveRig::reads(), L::DriverGroup::DRIVER));
        read(axis, driver.read);
        deadline = now + MoveRig::LEAD;
        CHECK(L::prepareState(axis.state, axis.target, axis.session.beginOperation(deadline, now), now, deadline,
                              MoveRig::reads(), MoveRig::STATE_MASK | MoveRig::bit(L::StateBlock::FEEDBACK)));
        read(axis, axis.state);
        auto evidence = MoveRig::evidence();
        const auto measured = L::measuredIdentity();
        evidence.firmware.hardwareVersion = measured.hardwareVersion;
        evidence.firmware.softwareVersion = measured.softwareVersion;
        evidence.firmware.revision = measured.revision;
        evidence.firmware.firmwareCode = measured.firmwareCode;
        auto options = MoveRig::options();
        options.maximumAgeUs = 0;
        CHECK(axis.motion.setMovePrerequisites(axis.state, axis.identity, evidence, MoveRig::profile(100, 100), nullptr,
                                               axis.limits.attach(options, axis.state)));
    }
    E::CanCommand move(unsigned ch, uint32_t id) {
        E::CanCommand command;
        command.id.requestId = id;
        command.kind = E::CanCommandKind::MOVE_ABSOLUTE;
        command.binding = lane(ch).target.channel.binding;
        command.nodeGeneration = lane(ch).target.nodeGeneration;
        command.channel = uint8_t(ch);
        command.targetSteps = ch ? 9000 : 16000;
        command.speedRpm = 120;
        command.deadlineUs = now + MoveRig::LEAD;
        return command;
    }
};
// Run 862: a configuration epoch change schedules a startup check while commissioning
// still owns the sequence. Its readback has idle turns between individual uploads.
void configurationDuringStartupSupervision() {
    scenario = "RPDO2 readback under startup supervision";
    MotionRig r(false, false);
    auto& axis = r.first;
    E::KeptPdoIdentifiers ids;
    E::ProbeCommissioning helper(r.owner, r.services, axis.session, axis.target);
    r.wire.commissioning = &helper;
    CHECK(r.console.attachPdoIdentifiers(ids) && r.console.attachCommissioning(helper));
    r.beat(1);
    r.tick();
    E::RpdoPlan plan;
    plan.review.scope = L::PdoConfigurationScope::ISOLATED_EXPERIMENT;
    plan.review.fixtureRecord = plan.review.firmwareRecord = plan.review.procedureRecord = 1;
    plan.review.authorizationRecord = plan.review.targetTrialRecord = 1;
    plan.request.number = 2;
    plan.request.cobId = 0x301;
    plan.request.count = 1;
    plan.request.words[0] = L::RPDO_TARGET_POSITION_WORD;
    plan.request.transmissionType = 1;
    plan.request.eventTimer = 1000;
    plan.write = MoveRig::reads();
    plan.maximumAgeUs = MoveRig::LEAD;
    CHECK(helper.startRpdo(plan, r.now, r.now + MoveRig::LEAD));
    bool queued = false;
    for (unsigned i = 0; i < 300 && helper.active(); ++i) {
        r.tick();
        if (r.wire.mapReads && helper.active()) {
            uint64_t since = 0;
            queued |= r.startup.wait(0, r.now, since) == E::StartupWait::QUEUED;
            const auto activity = r.startup.activity();
            CHECK(activity.activeLane == -1 && activity.commissioningNode == r.table.axes[0].nodeId);
            CHECK(activity.lastAdvanceUs == r.now && since <= activity.lastAdvanceUs);
            CHECK(!r.startup.allowsMotion(0) && !r.startup.report(0).released);
        }
    }
    CHECK(helper.rpdo() && helper.rpdo()->mapConfirmed && !helper.rpdo()->uncertain);
    CHECK(queued && r.wire.writes[0] == 7 && r.wire.mapReads == 5);
    CHECK(!r.startup.activity().commissioningNode);
    CHECK(!r.startup.allowsMotion(0));
    for (unsigned i = 0; i < 2000 && r.startup.busy(); ++i) r.tick();
    CHECK(r.startup.report(0).outcome == E::StartupOutcome::ACK_REQUIRED);
    CHECK(!r.startup.allowsMotion(0) && r.startup.allowsMotion(1));
    CHECK(r.wire.writes[0] == 7 && !r.wire.writes[1]);
    scenario = "startup runtime";
}
void rebootWhileMoving(bool stopOthers) {
    scenario = stopOthers ? "reboot stops peer" : "reboot permits peer";
    MotionRig r(stopOthers);
    r.wire.motors[0].travelReads = 30;
    r.wire.motors[1].travelReads = 8;
    E::CanIdentity first, second, queued;
    CHECK(E::canRuntimeSubmit(r.ingress, r.move(0, 1), r.now, first) == E::CanAdmission::ACCEPTED);
    CHECK(E::canRuntimeSubmit(r.ingress, r.move(1, 2), r.now, second) == E::CanAdmission::ACCEPTED);
    for (unsigned i = 0; i < 200 && !(r.first.session.moveActive() && r.second.session.moveActive() &&
         r.wire.motors[0].edges && r.wire.motors[1].edges); ++i) r.tick();
    CHECK(r.first.session.moveActive() && r.second.session.moveActive());
    CHECK(r.wire.motors[0].moving && r.wire.motors[1].moving);
    CHECK(E::canRuntimeSubmit(r.ingress, r.move(0, 3), r.now, queued) == E::CanAdmission::ACCEPTED);
    const unsigned before = r.wire.writes[0];
    // Reboot is independently delivered by the fake drive, not by a host NMT command.
    r.wire.motors[0].moving = false;
    r.wire.motors[0].status = 0x8031;
    r.wire.motors[0].monitor = 0x0011;
    r.boot(1);
    r.tick();
    CHECK(!r.startup.allowsMotion(0) && !r.startup.allReleased());
    CHECK(!r.startup.acknowledge(0));
    E::CanTerminal interrupted, peer, withdrawn;
    for (unsigned i = 0; i < 2000 && (r.startup.busy() || !E::canRuntimeInspect(r.ingress,first,interrupted) ||
         !E::canRuntimeInspect(r.ingress,second,peer) || !E::canRuntimeInspect(r.ingress,queued,withdrawn)); ++i) r.tick();
    CHECK(E::canRuntimeTake(r.ingress, first, interrupted));
    CHECK(interrupted.nativeOperation && interrupted.outcome != E::CanOutcome::SUCCEEDED && interrupted.uncertain);
    CHECK(interrupted.completion != M::ActionCompletion::OBSERVED);
    CHECK(E::canRuntimeTake(r.ingress, queued, withdrawn) && !withdrawn.nativeOperation && withdrawn.outcome != E::CanOutcome::SUCCEEDED);
    CHECK(E::canRuntimeTake(r.ingress, second, peer));
    CHECK(r.wire.writes[0] == before && r.wire.motors[0].edges == 1);
    CHECK(r.wire.stops[1] == unsigned(stopOthers));
    CHECK(stopOthers ? peer.outcome != E::CanOutcome::SUCCEEDED : peer.outcome == E::CanOutcome::SUCCEEDED);
    bool loggedReboot = false, loggedStop = false;
    for (size_t i = 0; i < r.log.size(); ++i) {
        const auto* event = r.log.event(i);
        loggedReboot |= event->kind == E::ApplicationEventKind::DRIVE_REBOOT && event->channel == 0;
        loggedStop |= event->kind == E::ApplicationEventKind::STOP && event->channel == 1;
    }
    CHECK(loggedReboot && loggedStop == stopOthers);
    CHECK(r.startup.report(0).outcome == E::StartupOutcome::ACK_REQUIRED && !r.startup.allowsMotion(0));
    CHECK(r.startup.acknowledge(0));
    CHECK(r.wire.writes[0] == before && r.wire.motors[0].edges == 1);
    scenario = "startup runtime";
}
}
int main() {
    if (C::SdoClient::CHANNELS >= 2) {
        startupReadRefusal(L::ReadKind::STATE, 2);
        startupReadRefusal(L::ReadKind::PROBE, 1);
        silentStartup(); namedStates(); skippedBindings(); unavailable(true); unavailable(false); laneEvents();
        passiveHeartbeatWindow(); queuedBehindExpiringLane(); laneReturnsDuringPeerRead(); missWhilePeerRecheckQueued();
        laneLostTwice(); laneOutage(false); laneOutage(true); laneOutage(false, true); laneOutage(true, true);
        laneOutage(false, false, true);
        mismatches(); evidenceAge();
        reboot(true); reboot(false);
        bootDuringCommissioningWait(true); bootDuringCommissioningWait(false);
        bootDuringStartup(); startupAfterInventory(); reviewRequired(); controllerLossDuringStartup();
        configurationDuringStartupSupervision();
        rebootWhileMoving(true); rebootWhileMoving(false);
    }
    std::printf("startup checks: %u assertions\n", checks);
}
