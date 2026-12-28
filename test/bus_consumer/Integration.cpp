// SPDX-License-Identifier: MIT
// These identities, sequence observations, fixture approvals and envelopes are host inputs.
#include "Application.h"
#include "Console.h"
#include "HostBus.h"
#include <MotorControlCAN/profiles/lichuan_c/Pdo.h>
#include <cstring>
#include <vector>

namespace {
using namespace InstalledHost;
namespace App = TwoAxisExample;

uint32_t payload(const M::Frame& f) {
    return uint32_t(f.data[4]) | uint32_t(f.data[5]) << 8 |
           uint32_t(f.data[6]) << 16 | uint32_t(f.data[7]) << 24;
}

bool download(const M::Frame& f) { return (f.data[0] & 0xe0) == 0x20; }

struct Drive {
    uint16_t status = 0x8050, monitor = 0x0011;
    uint8_t mode = 1, identityWidth = 1, countWidth = 2;
    uint16_t abort = 0, mute = 0;
    uint32_t muteValue = UINT32_MAX;
    uint16_t subdivision = 1000;
    int32_t position = 0, speed = 0, target = 0;
    unsigned movingCycles = 0;

    void write(uint16_t index, uint32_t value) {
        switch (index) {
        case 0x6081: case 0x6083: case 0x6084: return;
        case 0x607a: target = int32_t(value); return;
        case 0x60ff: target = int32_t(value); return;
        case 0x6040: break;
        default: CHECK(false);
        }
        switch (value) {
        case 0: status = 0x8050; monitor = L::MONITOR_RELEASED; speed = 0; break;
        case 6: status = mode == 1 ? 0x8031 : 1;
                monitor = mode == 1 ? 0x0011 : L::MONITOR_RELEASED; break;
        case 7: status = mode == 1 ? 0x8033 : 3; monitor = mode == 1 ? 1 : 0; break;
        case 15:
            status = mode == 3 ? 0x4007 : 0x8037;
            monitor = mode == 3 ? L::MONITOR_RUNNING : 1;
            speed = mode == 3 ? target : 0;
            break;
        case 0x1f: status = 0x1037; monitor = L::MONITOR_RUNNING; movingCycles = 2; break;
        case 0x0b:
            status = mode == 3 ? 0xc050 : 0x0050;
            monitor = mode == 3 ? 0x0015 : L::MONITOR_RELEASED;
            movingCycles = 0;
            speed = 0;
            break;
        default: CHECK(false);
        }
    }

    bool reply(const M::Frame& request, M::Frame& answer) {
        if (request.data[0] == 0x80)
            return false; // SDO client cleanup.
        answer = request;
        answer.id -= 0x80;
        const uint16_t index = indexOf(request);
        const uint8_t sub = request.data[3];
        if (download(request)) {
            write(index, payload(request));
            answer.data[0] = 0x60;
            for (unsigned i = 4; i < 8; ++i)
                answer.data[i] = 0;
            return index != mute || (muteValue != UINT32_MAX && payload(request) != muteValue);
        }
        CHECK(request.data[0] == 0x40);
        if (index == mute)
            return false;
        uint32_t value = 0;
        unsigned width = 2;
        const auto id = L::measuredIdentity(); // Identical tuples on both specimens.
        switch (index) {
        case 0x1000: value = id.deviceType; width = 4; break;
        case 0x1001: width = 1; break;
        case 0x1009: value = id.hardwareVersion; width = identityWidth; break;
        case 0x100a: value = id.softwareVersion; width = identityWidth; break;
        case 0x1018:
            value = sub == 0 ? 5 : sub == 1 ? id.vendorId : sub == 2 ? id.productCode : id.revision;
            width = sub == 0 ? 1 : 4;
            break;
        case 0x2000: value = id.modelCode; break;
        case 0x2001: value = id.firmwareCode; break;
        case 0x2100: value = monitor; break;
        case 0x2201: value = subdivision; break;
        case 0x2400: value = sub ? 0 : 16; break;
        case 0x2500: value = 2; break;
        case 0x6041: value = status; break;
        case 0x6061: width = 1; value = mode; break;
        case 0x6064: width = 4; value = uint32_t(position); break;
        case 0x606c:
            width = 4;
            value = uint32_t(speed);
            if (movingCycles && --movingCycles == 1) {
                status = 0x9037;
                monitor = 1;
                position = target;
            }
            break;
        case 0x607a: case 0x60ff: case 0x60fd: width = 4; break;
        case 0x607d: width = sub ? 4 : countWidth; break;
        case 0x2101: case 0x2102: case 0x2200: case 0x2202: case 0x2501: case 0x603f: break;
        default: CHECK(false);
        }
        answer.data[0] = index == abort ? 0x80 : width == 1 ? 0x4f : width == 2 ? 0x4b : 0x43;
        if (index == abort)
            value = 0x06020000;
        for (unsigned i = 0; i < 4; ++i)
            answer.data[4 + i] = uint8_t(value >> (8 * i));
        return true;
    }
};

struct Rig {
    Controller sdk;
    Drive drives[2];
    App::Application app;
    std::vector<M::Frame> trace;
    uint64_t now = 100;
    uint32_t next = 1, grant = 0;
    uint16_t deny = 0;
    bool allow = true, repeatedGrant = false;
    bool muteAll = false;
    unsigned received = 0, handoffs = 0;
    O::SequenceId sequence;
    C::SdoTransfer transfer;
    uint32_t inspections[2] = {};

    App::Board board() {
        App::Board b;
        b.context = this;
        b.permit = [](void* p, const M::Binding&, uint64_t) { return static_cast<Rig*>(p)->allow; };
        b.consumeReadReview = [](void* p, uint32_t id, const App::Fixture& f,
                                 const C::SdoTransfer& t, uint64_t) -> uint32_t {
            auto& r = *static_cast<Rig*>(p);
            CHECK(id && f.specimen && M::sameBinding(f.binding, t.channel.binding));
            CHECK(t.direction == C::SdoDirection::UPLOAD && t.readEffect == C::SdoReadEffect::UNQUALIFIED);
            if (r.deny == t.index)
                return 0;
            return r.repeatedGrant && r.grant ? r.grant : ++r.grant;
        };
        b.observeDownload = [](void* p, O::SequenceId sequence, const C::SdoTransfer& t, uint64_t) {
            auto& r = *static_cast<Rig*>(p);
            ++r.handoffs;
            r.sequence = sequence;
            r.transfer = t;
        };
        return b;
    }

    explicit Rig(bool start = true) : app(sdk.driver(), start ? board() : App::Board()) {
        CHECK(!app.turn(now) && !sdk.sent && !sdk.attempts);
        if (!start)
            return;
        E::TwaiConfig bus;
        bus.txPin = 4;
        bus.rxPin = 5;
        bus.bitrate = 250000;
        bus.sdkTxQueueDepth = 1;
        bus.rxQueueDepth = 4;
        CHECK(!app.start(bus, 1, 2, false, now));
        CHECK(app.start(bus, 1, 2, true, now));
        tick();
        CHECK(trace.empty() && !sdk.attempts);
    }

    void tick(uint64_t delta = 100) {
        now += delta;
        if (received != sdk.sent) {
            CHECK(received + 1 == sdk.sent);
            ++received;
            trace.push_back(sdk.last);
            const unsigned slot = unsigned(sdk.last.id - 0x601);
            CHECK(slot < 2);
            M::Frame answer;
            if (!muteAll && drives[slot].reply(sdk.last, answer))
                sdk.push(answer, now);
        }
        CHECK(app.turn(now));
    }

    void event(uint32_t id, uint8_t length, uint8_t code) {
        sdk.push(frame(id, length, code), now + 1);
    }

    App::Fixture fixture(unsigned slot) const {
        App::Fixture f;
        const auto* node = app.node(slot);
        CHECK(node);
        f.binding = node->route.binding;
        f.boot = node->route.generation;
        f.expected = L::measuredIdentity();
        f.observedWidths = true;
        f.specimen = 10 + slot;
        f.inspection = next;
        f.expiresUs = now + 30000000;
        for (auto& level : f.wiring)
            level = M::InputWiring::UNCONNECTED;
        return f;
    }

    App::RefreshResult refresh(unsigned slot, bool control = false, bool observedWidths = true) {
        auto f = fixture(slot);
        f.observedWidths = observedWidths;
        const uint32_t id = next++;
        CHECK(app.refresh(slot, id, f, control, now + 900000, now));
        inspections[slot] = f.inspection;
        App::RefreshResult result;
        for (unsigned i = 0; i < 500; ++i) {
            if (app.takeRefresh(slot, id, result))
                return result;
            tick();
        }
        CHECK(false);
        return result;
    }

    M::Status command(unsigned slot, Op op, const App::Motion* intent = nullptr, uint64_t duration = 3000000) {
        return app.request(slot, next++, op, now + duration, now, intent);
    }

    App::Result result(unsigned slot, uint32_t id, uint64_t delta = 100, unsigned turns = 5000) {
        App::Result result;
        for (unsigned i = 0; i < turns; ++i) {
            if (app.take(slot, id, result)) {
                CHECK(result.request == id && result.value.operationId);
                CHECK(!result.value.native.get<L::ActionContext>() && !result.value.native.get<L::MoveContext>());
                return result;
            }
            tick(delta);
        }
        CHECK(false);
        return result;
    }

    C::PdoMapEvidence map(unsigned slot, M::Generation generation) const {
        C::PdoMap mapping;
        C::PdoMapEvidence e;
        CHECK(L::pdoTemplate(C::PdoDirection::TPDO, 2, mapping));
        const auto* node = app.node(slot);
        CHECK(C::validatePdoMap(mapping, L::pdoProfile(node->route.binding.endpoint.profile), e.route.layout));
        e.route.binding = node->route.binding;
        e.route.generation = e.evidenceId = generation;
        e.route.cobId = e.cobIdParameter = uint16_t(0x281 + slot);
        e.nodeGeneration = node->route.generation;
        e.startedUs = e.observedUs = now;
        e.source = C::PdoMapSource::REVIEWED_CONFIGURATION;
        e.communicationKnown = true;
        e.transmissionType = 255;
        return e;
    }

    void qualifyPdo(unsigned slot) {
        const auto e = map(slot, 1);
        CHECK(app.observePdo(slot, e, now));
        C::PdoQualification proof;
        proof.route = e.route;
        proof.nodeGeneration = e.nodeGeneration;
        proof.basis = C::PdoSampleBasis::PRODUCER_AND_INGRESS_RETIRED;
        proof.establishedUs = now;
        proof.evidenceId = 2;
        CHECK(app.qualifyPdo(slot, proof, now));
    }

    void peerMode(unsigned slot) {
        const unsigned peer = 1 - slot;
        const uint32_t id = next;
        CHECK(command(peer, Op::READ_MODE));
        const auto read = result(peer, id);
        CHECK(read.value.state == M::ActionState::SUCCEEDED && read.mode != M::AxisMode::UNKNOWN);
        CHECK(read.target.channel.binding.logicalAxisId == peer + 1);
    }

    unsigned writes(unsigned slot, uint16_t index = 0, uint32_t value = UINT32_MAX) const {
        unsigned count = 0;
        for (const auto& f : trace)
            if (f.id == 0x601 + slot && download(f) && (!index || index == indexOf(f)) &&
                (value == UINT32_MAX || value == payload(f)))
                ++count;
        return count;
    }

    unsigned uploads(unsigned slot, uint16_t index) const {
        unsigned count = 0;
        for (const auto& f : trace)
            if (f.id == 0x601 + slot && f.data[0] == 0x40 && indexOf(f) == index)
                ++count;
        return count;
    }
};

L::RecordRange range(uint32_t low, uint32_t high) {
    L::RecordRange r;
    r.minimum = low;
    r.maximum = high;
    r.basis = L::RecordBasis::MEASURED;
    return r;
}

L::MeasuredRecord record(L::RecordKind kind) {
    L::MeasuredRecord r;
    r.kind = kind;
    r.model = L::SettingsModel::CL86_C;
    r.identity = L::measuredIdentity();
    std::strcpy(r.evidence, "fake-two-axis-application");
    return r;
}

L::MeasuredRecord enableRecord() {
    auto r = record(L::RecordKind::ENABLE);
    r.enable.modeRaw = 1;
    r.enable.modeBasis = L::RecordBasis::MEASURED;
    r.enable.starts.count = 1;
    r.enable.starts.reports[0].statusword = 0x8050;
    r.enable.starts.reports[0].monitor = 0x0011;
    r.enable.starts.basis = L::RecordBasis::MEASURED;
    return r;
}

L::MeasuredRecord positionRecord() {
    auto r = record(L::RecordKind::POSITION);
    r.position.move = L::RecordMoveKind::ABSOLUTE;
    r.position.rpm = range(2, 300);
    r.position.rampMs = range(100, 200);
    r.position.maximumDistance = 250;
    r.position.distanceBasis = r.position.signalsBasis = L::RecordBasis::MEASURED;
    r.position.acceptance.source = r.position.completion.source = L::MoveSignalSource::STATUSWORD;
    r.position.acceptance.mask = r.position.acceptance.value = 0x1000;
    r.position.completion.mask = r.position.completion.value = 0x8000;
    r.position.rule = L::CompletionRule::AFTER_ABSENCE;
    return r;
}

L::MeasuredRecord velocityRecord() {
    auto r = record(L::RecordKind::VELOCITY);
    auto& v = r.velocity;
    v.layout = L::StatusLayout::ZH86;
    v.layoutBasis = L::RecordBasis::DOCUMENTED;
    v.rpm = range(6, 60);
    v.rampMs = range(100, 300);
    v.direction = L::RecordDirection::FORWARD;
    v.directionBasis = v.durationBasis = v.scaleBasis = v.windowBasis = L::RecordBasis::MEASURED;
    v.maximumDurationUs = 13000000;
    v.scale2201 = 1000;
    v.maximumWindowUs = 2000000;
    v.quickStop.admitted = true;
    v.quickStop.rpm = range(6, 60);
    v.starts.count = 1;
    v.starts.reports[0].statusword = 0xc050;
    v.starts.reports[0].monitor = 0x0015;
    v.starts.basis = L::RecordBasis::MEASURED;
    return r;
}

App::Motion motion(const Rig& r, unsigned slot, const L::MeasuredRecord& bound) {
    App::Motion m;
    m.record = &bound;
    m.specimen = 10 + slot;
    m.inspection = r.inspections[slot];
    m.axis.binding = r.app.node(slot)->route.binding;
    m.axis.units.commandStepsPerMotorTurn = M::UnitScale(1000, 1, M::ScaleSource::QUALIFIED);
    m.axis.nativeRateBasis = M::NativeRateBasis::MOTOR_TURNS;
    m.axis.nativeVelocityTime = M::TimeUnit::MINUTE;
    m.reference.binding = m.axis.binding;
    m.reference.referenceGeneration = m.axis.referenceGeneration;
    m.reference.idle = m.reference.stationary = m.reference.nativeKnown = true;
    m.reference.nativePosition = r.drives[slot].position;
    m.reference.source = M::ScaleSource::QUALIFIED;
    m.reference.nowUs = m.reference.observedUs = r.now;
    m.reference.maximumAgeUs = 1000000;
    m.move.position.value = M::Rational(250);
    m.move.speed.value = M::Rational(120);
    m.move.speed.unit = M::VelocityUnit(M::PositionUnit::TURNS, M::TimeUnit::MINUTE);
    m.move.position.configurationGeneration = m.move.speed.configurationGeneration = 1;
    m.positionProfile.rampUpTimeMs = 100;
    m.positionProfile.rampDownTimeMs = 200;
    m.positionOptions.observationIntervalUs = 1000;
    m.positionOptions.maximumAgeUs = 1000000;
    m.positionOptions.service.responseTimeoutUs = 10000;
    m.action.observationIntervalUs = 1000;
    m.action.commandIntervalUs = L::ENABLE_WORD_INTERVAL_US;
    m.action.service.responseTimeoutUs = 10000;
    m.velocity.velocity.value = M::Rational(30);
    m.velocity.velocity.unit = m.move.speed.unit;
    m.velocity.velocity.configurationGeneration = 1;
    m.velocity.durationUs = 12000000;
    m.velocityProfile.rampUpTimeMs = m.velocityProfile.rampDownTimeMs = 200;
    auto& o = m.velocityOptions;
    o.stopKind = L::StopKind::QUICK_STOP;
    o.enableWindowUs = 2000000;
    o.enableSpacingUs = 300000;
    o.commandIntervalUs = L::ENABLE_WORD_INTERVAL_US;
    o.pollIntervalUs = 4000000;
    o.stopPollIntervalUs = 4500000;
    o.maximumAgeUs = 1400000;
    o.maxPolls = 12;
    o.service.responseTimeoutUs = 100000;
    o.requiredStopBudgetUs = 1600000;
    return m;
}

void enable(Rig& r, unsigned slot) {
    CHECK(r.refresh(slot).outcome == M::ReadOutcome::SUCCESS);
    const auto bound = enableRecord();
    const auto intent = motion(r, slot, bound);
    const uint32_t id = r.next;
    const auto status = r.command(slot, Op::ENABLE, &intent);
    if (!status)
        std::fprintf(stderr, "enable refusal %d %s\n", int(status.detail), status.msg);
    CHECK(status);
    const auto result = r.result(slot, id, 1000);
    if (result.value.state != M::ActionState::SUCCEEDED)
        std::fprintf(stderr, "enable terminal %u %s\n", unsigned(result.value.outcome), result.error.msg);
    CHECK(result.value.state == M::ActionState::SUCCEEDED);
    CHECK(r.writes(slot, 0x6040, 6) == 1 && r.writes(slot, 0x6040, 7) == 1 &&
          r.writes(slot, 0x6040, 15) == 1);
}

void operation(unsigned slot) {
    {
        Rig r(false);
        App::Console console;
        const char* invalid[] = {"start-exclusive4+5+250000+1+2", "start-exclusive 4 5 250000 1 4294967298",
                                 "start-exclusive 4 5 250000 1 2 extra", "mode 1"};
        for (const char* line : invalid) {
            CHECK(console.command(r.app, line, r.now));
            CHECK(!r.app.turn(r.now) && !r.sdk.attempts);
        }
        CHECK(!std::strcmp(console.command(r.app, "start-exclusive 4 5 250000 1 2", r.now),
                           "controller started"));
        CHECK(console.command(r.app, "mode1", r.now));
        CHECK(console.command(r.app, "mode 4294967297", r.now));
        r.tick();
        CHECK(!r.sdk.attempts);
        CHECK(!console.command(r.app, slot ? "mode 2" : "mode 1", r.now));
        App::Result result;
        for (unsigned i = 0; i < 50 && !console.take(r.app, slot, result); ++i)
            r.tick();
        CHECK(result.request == 1 && result.target.channel.binding.logicalAxisId == slot + 1);
        CHECK(result.value.state == M::ActionState::SUCCEEDED && r.uploads(slot, 0x6061) == 1);
        CHECK(!r.uploads(1 - slot, 0x6061) && !r.writes(slot) && !r.writes(1 - slot));
    }
    {
        Rig r;
        const auto bound = positionRecord();
        const auto absent = motion(r, slot, bound);
        CHECK(!r.command(slot, Op::MOVE_ABSOLUTE, &absent));
        CHECK(r.command(slot, Op::HOME).code == M::Err::UNSUPPORTED);
        CHECK(!r.sdk.sent);
        enable(r, slot);
        CHECK(r.refresh(slot).outcome == M::ReadOutcome::SUCCESS);
        auto intent = motion(r, slot, bound);
        intent.move.position.value = M::Rational(251);
        CHECK(r.command(slot, Op::MOVE_ABSOLUTE, &intent).detail == int32_t(L::RecordCheckError::DISTANCE));
        intent.move.position.value = M::Rational(250);
        const uint32_t id = r.next;
        CHECK(r.command(slot, Op::MOVE_ABSOLUTE, &intent));
        const unsigned peer = 1 - slot;
        r.qualifyPdo(peer);
        r.event(0x701 + peer, 1, 5);
        r.event(0x81 + peer, 8, 1);
        r.event(0x281 + peer, 8, 42);
        r.tick();
        CHECK(r.app.node(peer)->heartbeat.present && r.app.node(peer)->emcyCount == 1);
        const auto* pdo = r.app.pdo(peer);
        CHECK(pdo && pdo->samplePresent && pdo->observation.sample.values[0].native == 42);
        r.peerMode(slot);
        const auto move = r.result(slot, id);
        CHECK(move.value.state == M::ActionState::SUCCEEDED && r.writes(slot, 0x607a, 250) == 1 &&
              r.writes(slot, 0x6040, 0x1f) == 1 && r.writes(1 - slot) == 0);
    }
    {
        Rig r;
        r.drives[slot].status = 0x8037;
        r.drives[slot].monitor = 1;
        CHECK(r.refresh(slot).outcome == M::ReadOutcome::SUCCESS);
        const auto bound = positionRecord();
        const auto intent = motion(r, slot, bound);
        const uint32_t id = r.next;
        const auto release = r.command(slot, Op::RELEASE, &intent);
        if (!release)
            std::fprintf(stderr, "release refusal %d %s\n", int(release.detail), release.msg);
        CHECK(release);
        r.peerMode(slot);
        CHECK(r.result(slot, id, 1000).value.state == M::ActionState::SUCCEEDED);
        CHECK(r.writes(slot) == 1 && r.writes(slot, 0x6040, 6) == 1);
    }
    for (unsigned variation = 0; variation < 5; ++variation) {
        Rig r;
        auto& d = r.drives[slot];
        d.mode = 3;
        d.status = 0xc050;
        d.monitor = 0x0015;
        if (variation == 3)
            d.subdivision = 3200;
        CHECK(r.refresh(slot, variation != 2).outcome == M::ReadOutcome::SUCCESS);
        const auto bound = velocityRecord();
        auto intent = motion(r, slot, bound);
        if (variation == 1)
            --intent.velocity.durationUs;
        if (variation == 4) {
            const auto prior = r.fixture(slot);
            r.event(0x701 + slot, 1, 0);
            r.tick();
            CHECK(prior.boot != r.app.node(slot)->route.generation);
            CHECK(!r.command(slot, Op::VELOCITY, &intent, 20000000));
            r.peerMode(slot);
            CHECK(!r.writes(slot));
            continue;
        }
        const uint32_t id = r.next;
        const auto admitted = r.command(slot, Op::VELOCITY, &intent, 20000000);
        if (variation) {
            CHECK(!admitted && admitted.detail == int32_t(L::RecordCheckError::TRIAL));
            CHECK(std::strstr(admitted.msg, variation == 1 ? "12 s" : variation == 2 ? "2500" : "2201"));
            r.peerMode(slot);
            CHECK(!r.writes(slot));
            continue;
        }
        if (!admitted)
            std::fprintf(stderr, "velocity refusal %d %s\n", int(admitted.detail), admitted.msg);
        CHECK(admitted);
        r.peerMode(slot);
        const auto ran = r.result(slot, id, 10000);
        if (ran.value.state != M::ActionState::SUCCEEDED)
            std::fprintf(stderr, "velocity terminal %u %s\n", unsigned(ran.value.outcome), ran.error.msg);
        CHECK(ran.value.state == M::ActionState::SUCCEEDED && !ran.effectsPossible);
        CHECK(r.writes(slot, 0x60ff, 30) == 1 && r.writes(slot, 0x6083, 200) == 1 &&
              r.writes(slot, 0x6084, 200) == 1 && r.writes(slot, 0x6040, 0x0b) == 1);
    }
}

void guard(unsigned slot) {
    for (unsigned variation = 0; variation < 5; ++variation) {
        Rig r;
        enable(r, slot);
        CHECK(r.refresh(slot).outcome == M::ReadOutcome::SUCCESS);
        const auto bound = positionRecord();
        auto intent = motion(r, slot, bound);
        if (variation == 4)
            intent.reference.maximumAgeUs = 250; // Valid at handoff, expired on the next SDK attempt.
        const unsigned writes = r.writes(slot), attempts = r.sdk.attempts, handoffs = r.handoffs;
        const auto counts = r.app.transportCounts();
        const uint32_t id = r.next;
        CHECK(r.command(slot, Op::MOVE_ABSOLUTE, &intent));
        if (variation == 3) {
            r.tick(); // Admit native work to the owner, with no handoff yet.
            r.tick(1000001); // Stale decision at handoff.
        } else {
            if (variation) {
                r.sdk.defer = true;
                for (unsigned i = 0; i < 8 && r.sdk.attempts == attempts; ++i)
                    r.tick();
                CHECK(r.sdk.attempts == attempts + 1 && r.handoffs == handoffs + 1);
                const auto exact = r.transfer;
                auto wrong = exact;
                ++wrong.channel.binding.bindingGeneration;
                CHECK(!r.app.beforeDownload(r.sequence, wrong, r.now));
                wrong = exact;
                wrong.channel.binding = r.app.node(1 - slot)->route.binding;
                CHECK(!r.app.beforeDownload(r.sequence, wrong, r.now));
                auto sequence = r.sequence;
                ++sequence.generation;
                CHECK(!r.app.beforeDownload(sequence, exact, r.now));
                wrong = exact;
                wrong.data[0] ^= 1;
                CHECK(!r.app.beforeDownload(r.sequence, wrong, r.now));
                CHECK(r.handoffs == handoffs + 1);
            }
            if (variation == 2)
                r.allow = false;
            else if (variation != 4) {
                r.event(0x81 + slot, 8, 1);
                r.event(0x81 + slot, 8, 0);
            }
            r.sdk.defer = false;
        }
        const auto result = r.result(slot, id);
        const unsigned deferred = variation == 1 || variation == 2 || variation == 4 ? 1 : 0;
        CHECK(result.value.execution == M::ActionExecution::NOT_TRANSMITTED && !result.effectsPossible);
        CHECK(r.writes(slot) == writes && r.sdk.attempts == attempts + deferred);
        CHECK(r.handoffs == handoffs + (variation == 3 ? 0 : 1));
        const auto after = r.app.transportCounts();
        CHECK(after.enqueued == counts.enqueued + deferred);
        CHECK(after.provedUnsent == counts.provedUnsent + deferred);
        std::printf("guard axis=%u case=%u handoff=%u enqueue=%u submit=%u proved_unsent=%u downloads=%u\n",
                    slot + 1, variation, r.handoffs - handoffs, after.enqueued - counts.enqueued,
                    r.sdk.attempts - attempts, after.provedUnsent - counts.provedUnsent,
                    r.writes(slot) - writes);
        if (variation < 2)
            CHECK(r.app.node(slot)->emcyCount == 2 && r.app.node(slot)->emcy.errorCode == 0);
        r.peerMode(slot);
        CHECK(r.writes(slot) == writes);
    }
    for (bool release : {false, true}) {
        Rig r;
        if (release) {
            r.drives[slot].status = 0x8037;
            r.drives[slot].monitor = 1;
        }
        CHECK(r.refresh(slot).outcome == M::ReadOutcome::SUCCESS);
        const auto bound = enableRecord();
        const auto intent = motion(r, slot, bound);
        const auto id = r.next;
        const auto attempts = r.sdk.attempts;
        CHECK(r.command(slot, release ? Op::RELEASE : Op::ENABLE, &intent));
        r.tick(1000001);
        const auto terminal = r.result(slot, id, 1000);
        std::printf("axis=%u stale %s downloads=%u attempts=%u possible=%d\n", slot + 1,
                    release ? "release" : "enable", r.writes(slot), r.sdk.attempts - attempts,
                    int(terminal.effectsPossible));
        CHECK(terminal.value.execution == M::ActionExecution::NOT_TRANSMITTED);
        CHECK(!r.writes(slot) && !terminal.effectsPossible);
        CHECK(r.sdk.attempts == attempts + (release ? 0u : 2u));
        if (!release) {
            // Enable checks the retained targets before offering its first controlword.
            CHECK(r.trace.size() == attempts + 2);
            CHECK(r.trace[attempts].data[0] == 0x40 && indexOf(r.trace[attempts]) == 0x607a);
            CHECK(r.trace[attempts + 1].data[0] == 0x40 && indexOf(r.trace[attempts + 1]) == 0x60ff);
        }
        r.peerMode(slot);
    }
    {
        Rig r;
        CHECK(r.refresh(slot).outcome == M::ReadOutcome::SUCCESS);
        const auto bound = enableRecord();
        auto intent = motion(r, slot, bound);
        intent.action.commandIntervalUs = 1100000; // Word six's accepted report expires before seven.
        const uint32_t id = r.next;
        CHECK(r.command(slot, Op::ENABLE, &intent, 6000000));
        CHECK(r.result(slot, id, 1000).value.state == M::ActionState::FAILED);
        r.peerMode(slot);
        CHECK(r.writes(slot) == 1 && r.writes(slot, 0x6040, 6) == 1);
    }
    for (bool shortStopBudget : {false, true}) {
        Rig r;
        enable(r, slot);
        CHECK(r.refresh(slot).outcome == M::ReadOutcome::SUCCESS);
        const auto bound = positionRecord();
        const auto intent = motion(r, slot, bound);
        const uint32_t id = r.next;
        CHECK(r.command(slot, Op::MOVE_ABSOLUTE, &intent));
        r.drives[slot].mute = 0x6040;
        for (unsigned i = 0; i < 1000 && !r.writes(slot, 0x6040, 0x1f); ++i)
            r.tick();
        CHECK(r.writes(slot, 0x6040, 0x1f) == 1);
        r.event(0x81 + slot, 8, 1);
        r.tick();
        CHECK(!r.command(slot, Op::MOVE_ABSOLUTE, &intent));
        const uint32_t stopId = r.next;
        CHECK(r.command(slot, Op::QUICK_STOP, nullptr, shortStopBudget ? 1000 : 3000000));
        if (shortStopBudget)
            r.tick(1001); // The next service turn misses the explicit stop cutoff.
        r.peerMode(slot);
        const auto stopped = r.result(slot, stopId);
        if (shortStopBudget)
            CHECK(stopped.value.outcome == M::ActionOutcome::DEADLINE ||
                  stopped.value.outcome == M::ActionOutcome::SERVICE_TIMEOUT);
        else
            CHECK(stopped.value.outcome == M::ActionOutcome::STOP_SENT_UNCONFIRMED);
        CHECK(r.writes(slot, 0x6040, 0x0b) == (shortStopBudget ? 0u : 1u));
        if (shortStopBudget)
            CHECK(stopped.value.execution == M::ActionExecution::NOT_TRANSMITTED);
        CHECK(!r.command(slot, Op::MOVE_ABSOLUTE, &intent));
        const auto move = r.result(slot, id);
        CHECK(move.value.execution == M::ActionExecution::UNKNOWN && move.effectsPossible);
    }
}

void recovery(unsigned slot) {
    {
        Rig r;
        r.repeatedGrant = true;
        CHECK(r.refresh(slot).status.detail == int32_t(M::ReadError::READ_EFFECT));
        CHECK(r.uploads(slot, 0x1009) == 1 && r.uploads(slot, 0x2400) == 1);
        CHECK(!r.uploads(slot, 0x607d) && !r.writes(slot));
    }
    {
        Rig r;
        r.peerMode(1 - slot); // Confirm this channel before granting any unknown-effect read.
        r.deny = 0x2400;
        CHECK(r.refresh(slot).status.detail == int32_t(M::ReadError::READ_EFFECT));
        CHECK(!r.uploads(slot, 0x2400) && r.uploads(slot, 0x1009) == 1);
        r.deny = 0x607d;
        CHECK(r.refresh(slot).status.detail == int32_t(M::ReadError::READ_EFFECT));
        CHECK(r.uploads(slot, 0x2400) == 9 && !r.uploads(slot, 0x607d));
        r.deny = 0;
        r.repeatedGrant = true;
        CHECK(r.refresh(slot).status.detail == int32_t(M::ReadError::READ_EFFECT));
        CHECK(r.uploads(slot, 0x2400) == 9 && !r.writes(slot));
    }
    {
        Rig r;
        CHECK(r.refresh(slot, false, false).outcome != M::ReadOutcome::SUCCESS);
        CHECK(r.uploads(slot, 0x1009) == 1 && !r.uploads(slot, 0x100a));
    }
    {
        Rig r;
        CHECK(r.refresh(slot).outcome == M::ReadOutcome::SUCCESS);
        r.drives[slot].countWidth = 1;
        CHECK(r.refresh(slot).outcome != M::ReadOutcome::SUCCESS);
        CHECK(r.uploads(slot, 0x607d) == 4 && !r.writes(slot));
    }
    {
        Rig r;
        enable(r, slot);
        CHECK(r.refresh(slot).outcome == M::ReadOutcome::SUCCESS);
        const auto bound = positionRecord();
        const auto intent = motion(r, slot, bound);
        const auto old = r.fixture(slot);
        CHECK(r.refresh(1 - slot).outcome == M::ReadOutcome::SUCCESS);
        const uint32_t lostId = r.next;
        CHECK(r.command(slot, Op::MOVE_ABSOLUTE, &intent));
        r.qualifyPdo(slot);
        r.event(0x281 + slot, 8, 41);
        r.drives[slot].mute = 0x6040;
        r.drives[slot].muteValue = 0x1f;
        for (unsigned i = 0; i < 500 && !r.writes(slot, 0x6040, 0x1f); ++i)
            r.tick();
        CHECK(r.writes(slot, 0x6040, 0x1f) == 1);
        CHECK(r.app.pdo(slot)->samplePresent);
        const auto lost = r.result(slot, lostId, 1000);
        CHECK(lost.value.execution == M::ActionExecution::UNKNOWN && lost.effectsPossible);
        // The abandoned node's late ACK cannot settle the peer's live upload.
        r.drives[1 - slot].mute = 0x6041;
        const uint32_t peerId = r.next;
        CHECK(r.command(1 - slot, Op::READ_MODE));
        const unsigned peerUploads = r.uploads(1 - slot, 0x6041);
        const unsigned peerModeUploads = r.uploads(1 - slot, 0x6061);
        for (unsigned i = 0; i < 10 && r.uploads(1 - slot, 0x6041) == peerUploads; ++i)
            r.tick();
        CHECK(r.uploads(1 - slot, 0x6041) == peerUploads + 1);
        const auto upload = r.sdk.last;
        M::Frame late = frame(0x581 + slot, 8, 0x60);
        late.data[1] = 0x40;
        late.data[2] = 0x60;
        r.sdk.push(late, r.now + 1);
        r.tick();
        App::Result absent;
        CHECK(!r.app.take(1 - slot, peerId, absent));
        CHECK(r.uploads(1 - slot, 0x6061) == peerModeUploads);
        r.drives[1 - slot].mute = 0;
        M::Frame peerReply;
        CHECK(r.drives[1 - slot].reply(upload, peerReply));
        r.sdk.push(peerReply, r.now + 1);
        CHECK(r.result(1 - slot, peerId).value.state == M::ActionState::SUCCEEDED);
        r.event(0x701 + slot, 1, 0);
        r.tick();
        CHECK(r.app.node(slot)->route.generation != old.boot);
        const unsigned writes = r.writes(slot);
        CHECK(!r.command(slot, Op::MOVE_ABSOLUTE, &intent));
        CHECK(!r.app.refresh(slot, r.next++, old, true, r.now + 900000, r.now));
        r.drives[slot] = Drive();
        r.drives[slot].mute = 0x1000;
        {
            const unsigned beforeMarker = r.sdk.sent;
            CHECK(r.app.resynchronize(slot, r.now));
            for (unsigned i = 0; i < 10 && r.sdk.sent == beforeMarker; ++i)
                r.tick();
            CHECK(r.sdk.sent == beforeMarker + 1 && r.sdk.last.data[0] == 0x40 &&
                  indexOf(r.sdk.last) == 0x1000);
            r.tick();
            // A trigger ACK after boot contradicts the marker premise on
            // this response identifier. It cannot settle the marker.
            r.sdk.push(late, r.now + 1);
            r.tick();
            CHECK(!r.app.reopen(slot, r.now));
            CHECK(!r.command(slot, Op::MOVE_ABSOLUTE, &intent));
            CHECK(r.writes(slot) == writes);
            r.peerMode(slot);
        }
        // Establish a separate clean boot boundary after the contradiction.
        r.event(0x701 + slot, 1, 0);
        r.tick();
        r.drives[slot].mute = 0;
        CHECK(r.app.resynchronize(slot, r.now));
        bool reopened = false;
        for (unsigned i = 0; i < 40 && !reopened; ++i) {
            r.tick();
            reopened = r.app.reopen(slot, r.now);
        }
        CHECK(reopened);
        CHECK(r.app.observePdo(slot, r.map(slot, 2), r.now));
        r.event(0x281 + slot, 8, 41); // Same old data, identifier and DLC.
        r.tick();
        C::PdoFreshness freshness;
        CHECK(C::pdoFreshness(*r.app.pdo(slot), r.now, 1000000, freshness));
        CHECK(freshness == C::PdoFreshness::UNQUALIFIED && !r.app.pdo(slot)->qualified);
        CHECK(r.app.pdo(slot)->observation.time.generation == 1);
        auto swapped = r.fixture(slot);
        swapped.specimen = 10 + (1 - slot);
        CHECK(!r.app.refresh(slot, r.next++, swapped, false, r.now + 900000, r.now));
        r.drives[slot].abort = 0x607d;
        const auto failed = r.refresh(slot);
        CHECK(failed.outcome == M::ReadOutcome::PROTOCOL_REJECTED && failed.abortCode == 0x06020000);
        const auto failedRefreshIntent = motion(r, slot, bound);
        CHECK(!r.command(slot, Op::MOVE_ABSOLUTE, &failedRefreshIntent));
        r.drives[slot].abort = 0;
        CHECK(r.refresh(slot).outcome == M::ReadOutcome::SUCCESS);
        CHECK(r.app.acknowledgeStandstill(slot, r.now));
        CHECK(!r.command(slot, Op::MOVE_ABSOLUTE, &intent));
        CHECK(r.writes(slot) == writes && !r.writes(slot, 0x6040, 0x80));
        const auto start = enableRecord();
        const auto explicitEnable = motion(r, slot, start);
        const uint32_t id = r.next;
        CHECK(r.command(slot, Op::ENABLE, &explicitEnable));
        CHECK(r.result(slot, id, 1000).value.state == M::ActionState::SUCCEEDED);
        CHECK(lost.effectsPossible && lost.target.nodeGeneration == old.boot);
        CHECK(r.refresh(slot).outcome == M::ReadOutcome::SUCCESS);
        auto newMove = motion(r, slot, bound);
        const auto newReference = newMove.reference;
        newMove.reference = intent.reference;
        const unsigned beforeStaleReference = r.sdk.sent;
        CHECK(!r.command(slot, Op::MOVE_ABSOLUTE, &newMove));
        CHECK(r.sdk.sent == beforeStaleReference);
        newMove.reference = newReference;
        const uint32_t renewed = r.next;
        CHECK(r.command(slot, Op::MOVE_ABSOLUTE, &newMove));
        CHECK(r.result(slot, renewed).value.state == M::ActionState::SUCCEEDED);
        CHECK(r.writes(slot, 0x6040, 0x1f) == 2);
    }
}
} // namespace

void checkTwoAxisApplication() {
    for (unsigned slot = 0; slot < 2; ++slot) {
        operation(slot);
        guard(slot);
        recovery(slot);
    }
}

#ifdef TWO_AXIS_CTEST
int main(int argc, char** argv) {
    CHECK(argc == 2);
    for (unsigned slot = 0; slot < 2; ++slot) {
        if (std::strcmp(argv[1], "operation") == 0)
            operation(slot);
        else if (std::strcmp(argv[1], "guard") == 0)
            guard(slot);
        else {
            CHECK(std::strcmp(argv[1], "recovery") == 0);
            recovery(slot);
        }
    }
}
#endif
