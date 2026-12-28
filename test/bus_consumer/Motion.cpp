// SPDX-License-Identifier: MIT
// This is an isolated host consumer. Every motion prerequisite and reply is synthetic.
#include "HostBus.h"
#include <MotorControlCAN/profiles/lichuan_c/Pdo.h>

namespace {
using namespace InstalledHost;
// The consumer owns the values it needs after a stop or a new operation.
// Never store a borrowed record in an unread result.
struct Result {
    uint32_t request = 0;
    L::ReadTarget target;
    M::AxisOperationResult value;
    M::Status error;
    bool uncertain = false;

    void capture(Axis& axis, Op op) {
        M::AxisOperationResult current;
        CHECK(request && axis.common.inspect(op, current));
        CHECK(current.operationId == value.operationId && current.state != M::ActionState::ACTIVE);
        if (op == Op::MOVE_ABSOLUTE) {
            const auto* move = current.native.get<L::MoveContext>();
            CHECK(move);
            error = move->status;
            uncertain = move->uncertain;
        } else {
            const auto* best = current.native.get<L::BestEffortStop>();
            CHECK(op == Op::QUICK_STOP && best && best->commandEvidencePresent);
            error = best->status;
            uncertain = best->effectsPossible;
        }
        current.native = M::AxisNativeEvidence();
        value = current;
    }

    void reserve(Axis& axis, Op op, uint32_t id) {
        CHECK(!request && id && axis.common.inspect(op, value));
        CHECK(value.operationId && value.state == M::ActionState::ACTIVE);
        value.native = M::AxisNativeEvidence();
        request = id;
        target = axis.target;
    }

    bool take(uint32_t id, Result& output) {
        if (!id || id != request || value.state == M::ActionState::ACTIVE)
            return false;
        output = *this;
        request = 0;
        return true;
    }
};

struct Motion : Bus {
    L::DriverContext driver, assignments, softLimits;
    L::ReadContext state;
    L::IdentityObservation identity;
    L::MoveEvidence evidence;
    L::DriveInputFacts inputs;
    L::MotionLimitOptions limits;
    L::MoveOptions options;
    L::MoveProfile profile;
    M::MoveRequest request;
    M::AxisConfig axis;
    Result move, stop;

    uint32_t operation() {
        const uint32_t id = motor.native.beginOperation(now + 10000, now);
        CHECK(id);
        return id;
    }

    C::SdoCompletion exchange(const C::SdoTransfer& t, uint32_t raw) {
        const unsigned before = sdk.sent;
        CHECK(motor.native.admitPrepared(t, now) == O::BusAdmission::ACCEPTED);
        turn();
        CHECK(sdk.sent == before + 1 && sdk.last.id == 0x601 && indexOf(sdk.last) == t.index);
        reply(raw, t.direction == C::SdoDirection::UPLOAD ? t.size : 0);
        C::SdoCompletion result;
        CHECK(motor.native.settle(result) && result.outcome == C::SdoOutcome::SUCCESS);
        return result;
    }

    void acquire(L::ReadContext& read) {
        const auto id = L::measuredIdentity();
        for (unsigned i = 0; i < L::READ_FIELDS && read.state == M::ReadState::ACTIVE; ++i) {
            L::PreparedRead work;
            CHECK(L::nextRead(read, now, work) && work.ready);
            const uint8_t sub = work.transfer.subindex;
            uint32_t raw = 0;
            switch (work.transfer.index) {
            case 0x1000: raw = id.deviceType; break;
            case 0x1009: raw = id.hardwareVersion; break;
            case 0x100a: raw = id.softwareVersion; break;
            case 0x1018:
                raw = sub == 0 ? 3 : sub == 1 ? id.vendorId :
                      sub == 2 ? id.productCode : id.revision;
                break;
            case 0x2000: raw = id.modelCode; break;
            case 0x2001: raw = id.firmwareCode; break;
            case 0x2100: raw = 1; break;
            case 0x2201: raw = 3200; break;
            case 0x2400: raw = sub ? 0 : 15; break;
            case 0x6041: raw = 0x8037; break;
            case 0x6061: raw = 1; break;
            case 0x607d: raw = sub == 0 ? 2 : sub == 1 ? 0x80000000u : 0x7fffffffu; break;
            case 0x2101: case 0x2102: case 0x2200: case 0x2202: break;
            default: CHECK(false);
            }
            const auto result = exchange(work.transfer, raw);
            CHECK(L::advanceRead(read, result, now));
        }
        CHECK(read.state == M::ReadState::SUCCEEDED);
    }

    void readDriver(L::DriverContext& read, L::DriverGroup group) {
        CHECK(L::prepareDriverRead(read, motor.target, operation(), now, now + 10000,
                                   motor.options, group));
        acquire(read.read);
    }

    // Explicit, synthetic predecessor for the position action. This exercises the
    // session's acknowledged controlword history, not a physical enable procedure.
    void acknowledgePredecessor() {
        C::SdoTransfer t;
        t.channel = motor.target.channel;
        t.operation = t.request = operation();
        t.step = 1;
        t.index = 0x6040;
        t.direction = C::SdoDirection::DOWNLOAD;
        t.size = 2;
        t.data[0] = 0x0f;
        t.deadlineUs = now + 10000;
        t.responseTimeoutUs = 2000;
        CHECK(exchange(t, 0).protocolAcknowledged);
    }

    void qualify() {
        CHECK(L::prepareIdentity(motor.read, motor.target, operation(), now, now + 10000,
                                 motor.options));
        acquire(motor.read);
        CHECK(L::getIdentity(motor.read, motor.target, now, 1000, identity));
        readDriver(driver, L::DriverGroup::DRIVER);
        readDriver(assignments, L::DriverGroup::IO_INPUT_CONFIGURATION);
        readDriver(softLimits, L::DriverGroup::SOFT_LIMITS);
        const uint8_t mask = uint8_t((1u << unsigned(L::StateBlock::MONITORS)) |
                                     (1u << unsigned(L::StateBlock::STATUS)));
        CHECK(L::prepareState(state, motor.target, operation(), now, now + 10000, motor.options,
                              mask));
        acquire(state);
        const M::InputWiring wiring[7] = {};
        CHECK(L::getDriveInputFacts(assignments, state, motor.target, wiring, now, 1000, inputs));
        limits.inputs = &inputs;
        limits.softLimits = &softLimits;
        options.limits = &limits;
        options.service = motor.options;
        options.maximumAgeUs = 1000;
        options.observationIntervalUs = 100;
        evidence.gate = L::MoveGate::MEASURED;
        evidence.record = 1;
        evidence.model = L::SettingsModel::CL86_C;
        evidence.firmware.deviceType = identity.deviceType;
        evidence.firmware.hardwareVersion = identity.hardwareVersion;
        evidence.firmware.softwareVersion = identity.softwareVersion;
        evidence.firmware.vendorId = identity.vendorId;
        evidence.firmware.productCode = identity.productCode;
        evidence.firmware.revision = identity.revision;
        evidence.firmware.modelCode = identity.modelCode;
        evidence.firmware.firmwareCode = identity.firmwareCode;
        evidence.acceptance.source = evidence.completion.source = L::MoveSignalSource::STATUSWORD;
        evidence.acceptance.mask = evidence.acceptance.value = 0x1000;
        evidence.completion.mask = evidence.completion.value = 0x8000;
        evidence.rule = L::CompletionRule::AFTER_ABSENCE;
        axis.binding = motor.target.channel.binding;
        axis.units.commandStepsPerMotorTurn = M::UnitScale(3200, 1, M::ScaleSource::QUALIFIED);
        axis.nativeRateBasis = M::NativeRateBasis::MOTOR_TURNS;
        axis.nativeVelocityTime = M::TimeUnit::MINUTE;
        request.position.value = M::Rational(250);
        request.speed.value = M::Rational(120);
        request.speed.unit = M::VelocityUnit(M::PositionUnit::TURNS, M::TimeUnit::MINUTE);
        request.position.configurationGeneration = request.speed.configurationGeneration =
            axis.binding.configurationGeneration;
        profile.rampUpTimeMs = 100;
        profile.rampDownTimeMs = 200;
        auto& facts = motor.inputs;
        facts.state = &state;
        facts.identity = &identity;
        facts.move = &evidence;
        facts.axis = &axis;
        facts.moveOptions = &options;
        facts.moveProfile = &profile;
    }

    bool startMove(uint32_t id) {
        if (!id || move.request)
            return false;
        const auto status = motor.common.prepareMoveAbsolute(request, now + 1000000, now);
        if (!status)
            return false;
        move.reserve(motor, Op::MOVE_ABSOLUTE, id);
        return true;
    }

    void admit(Refusal reason = Refusal::NONE) {
        CHECK(motor.common.prepareEnable(now + 10000, now).code == M::Err::UNSUPPORTED);
        turn();
        CHECK(!enqueued);
        acknowledgePredecessor();
        qualify();
        CHECK(motor.common.supports(Op::MOVE_ABSOLUTE));
        const unsigned before = enqueued;
        ++request.position.configurationGeneration;
        CHECK(!startMove(19));
        --request.position.configurationGeneration;
        CHECK(startMove(20));
        if (reason == Refusal::STALE_ZERO || reason == Refusal::UNORDERED_ZERO)
            sdk.push(frame(0x81, 8, 0), now + 1);
        turn(); // Queued in the owner. The next turn calls the handoff guard.
        CHECK(enqueued == before && motor.native.moveActive());
        if (reason == Refusal::STALE_ZERO || reason == Refusal::UNORDERED_ZERO) {
            observeEmergency(motor, now);
            CHECK(motor.emergency.handledCount == 1 && !motor.emergency.possibleFault);
        }
    }

    void queueEmergencyPair() {
        sdk.push(frame(0x81, 8, 1), now + 1);
        sdk.push(frame(0x81, 8, 0), now + 2);
        ++now; // Make both receives due in one owner turn.
    }

    void trigger() {
        admit();
        const unsigned before = sdk.sent;
        const uint16_t setup[] = {0x607a, 0x6081, 0x6083, 0x6084};
        const uint8_t values[] = {250, 120, 100, 200};
        for (unsigned i = 0; i < 4; ++i) {
            turn();
            const auto& f = sdk.last;
            CHECK(f.id == 0x601 && indexOf(f) == setup[i] && f.data[0] == 0x23);
            CHECK(f.data[4] == values[i] && !f.data[5] && !f.data[6] && !f.data[7]);
            reply();
        }
        turn();
        CHECK(sdk.sent == before + 5 && sdk.last.id == 0x601 && indexOf(sdk.last) == 0x6040);
        CHECK(sdk.last.data[0] == 0x2b && sdk.last.data[4] == 0x1f && !sdk.last.data[5]);
        CHECK(motor.native.moveAction().setup == M::ActionExecution::ACKNOWLEDGED);
    }
};

void completeMove() {
    Motion bus;
    bus.trigger();
    bus.reply();
    M::AxisOperationResult progress;
    CHECK(bus.motor.common.inspect(Op::MOVE_ABSOLUTE, progress));
    CHECK(progress.execution == M::ActionExecution::ACKNOWLEDGED);
    CHECK(progress.completion == M::ActionCompletion::NOT_OBSERVED);
    // Two distinct synthetic cycles. First observe acceptance without completion.
    // Only the second cycle reports arrival, allowing a separate rearm.
    const uint16_t fields[] = {0x2100, 0x2101, 0x2102, 0x6041, 0x6061, 0x6064, 0x606c};
    const unsigned widths[] = {2, 2, 2, 2, 1, 4, 4};
    for (unsigned cycle = 0; cycle < 2; ++cycle) {
        const uint32_t values[] = {cycle ? 1u : L::MONITOR_RUNNING, 0, 0,
                                   cycle ? 0x9037u : 0x1037u, 1, cycle ? 250u : 0u, 0};
        bus.now += bus.options.observationIntervalUs;
        for (unsigned i = 0; i < 7; ++i) {
            const unsigned sent = bus.sdk.sent;
            for (unsigned j = 0; j < 5 && bus.sdk.sent == sent; ++j)
                bus.turn();
            CHECK(bus.sdk.sent == sent + 1 && indexOf(bus.sdk.last) == fields[i]);
            bus.reply(values[i], widths[i]);
        }
    }
    bus.turn();
    CHECK(indexOf(bus.sdk.last) == 0x6040 && bus.sdk.last.data[4] == 0x0f);
    bus.reply();
    bus.move.capture(bus.motor, Op::MOVE_ABSOLUTE);
    CHECK(bus.move.value.state == M::ActionState::SUCCEEDED && !bus.move.uncertain);
    CHECK(bus.move.value.completion == M::ActionCompletion::OBSERVED);
    CHECK(bus.move.value.outcome == M::ActionOutcome::OBSERVED && bus.move.error);
    CHECK(bus.guards == 7 && bus.preflights == 7 && bus.interlocks == 7);
    CHECK(bus.adapter.shutdown());
}

void eligibleEmergency(bool localZero) {
    Motion bus;
    bus.admit();
    const unsigned enqueued = bus.enqueued, attempts = bus.sdk.attempts, sent = bus.sdk.sent;
    bus.sdk.push(frame(localZero ? 0x81 : 0x82, 8, localZero ? 0 : 1), bus.now + 1);
    bus.turn();
    CHECK(bus.services.node(localZero ? 0 : 1)->emcyCount == 1);
    CHECK(bus.motor.emergency.handledCount == unsigned(localZero));
    CHECK(!bus.motor.emergency.possibleFault && !bus.motor.native.faultBlocked());
    CHECK(bus.enqueued == enqueued + 1 && bus.sdk.attempts == attempts + 1);
    CHECK(bus.sdk.sent == sent + 1 && bus.sdk.last.id == 0x601 && indexOf(bus.sdk.last) == 0x607a);
    bus.reply();
    CHECK(bus.motor.native.cancelMove(bus.now, M::MoveInterruption::CANCELLED));
    bus.turn();
    CHECK(bus.sdk.sent == sent + 1);
    CHECK(bus.adapter.shutdown());
}

void ambiguousEmergencySnapshots() {
    Bus bus;
    bus.sdk.push(frame(0x81, 8, 0), bus.now + 1);
    bus.turn();
    const auto verified = *bus.services.node(0);
    const auto initial = bus.motor.emergency;
    auto handled = initial;
    handled.observe(&verified, bus.now);
    CHECK(handled.handledCount == 1 && !handled.possibleFault);

    auto snapshot = verified;
    snapshot.route.generation++;
    auto wrongEpoch = handled;
    wrongEpoch.observe(&snapshot, bus.now);
    CHECK(wrongEpoch.possibleFault);

    snapshot = verified;
    snapshot.emcy.route.binding.bindingGeneration++;
    auto wrongEvent = initial;
    wrongEvent.observe(&snapshot, bus.now);
    CHECK(wrongEvent.possibleFault);

    snapshot = verified;
    snapshot.emcyTime.receivedTimeKnown = false;
    auto unknownTime = initial;
    unknownTime.observe(&snapshot, bus.now);
    CHECK(unknownTime.possibleFault);

    snapshot = verified;
    snapshot.emcyCount = 0;
    auto rollback = handled;
    rollback.observe(&snapshot, bus.now);
    CHECK(rollback.possibleFault);

    snapshot = verified;
    snapshot.emcyCount = UINT32_MAX;
    const uint32_t previousCounts[] = {UINT32_MAX - 1u, UINT32_MAX};
    for (const uint32_t previous : previousCounts) {
        auto saturated = initial;
        saturated.handledCount = previous;
        saturated.observe(&snapshot, bus.now);
        CHECK(saturated.possibleFault);
    }
    CHECK(bus.adapter.shutdown());
}

void refuse(Refusal reason, bool deferred = false) {
    Motion bus;
    bus.admit(reason);
    const unsigned before = bus.enqueued, attempts = bus.sdk.attempts, sent = bus.sdk.sent;
    const unsigned guards = bus.guards, matched = bus.matched;
    const unsigned checks = bus.preflights, interlocks = bus.interlocks;
    const bool paired = reason == Refusal::FAULT;
    const auto* node = bus.services.node(0);
    if (paired)
        CHECK(node && !node->emcyCount && !node->emcy.errorCode);
    if (deferred) {
        // Let the first attempt reach the SDK before changing the evidence.
        bus.sdk.defer = true;
        bus.turn();
        CHECK(bus.adapter.txDepth() == 1 && bus.interlocks == interlocks + 1);
        CHECK(bus.enqueued == before + 1 && bus.sdk.attempts == attempts + 1);
        CHECK(bus.sdk.sent == sent && !bus.unsent && !bus.motor.native.faultBlocked());
        bus.sdk.defer = false;
    }
    bus.inject = reason;
    if (reason == Refusal::AGE)
        bus.now += bus.options.maximumAgeUs;
    if (paired)
        bus.queueEmergencyPair();
    if (reason == Refusal::SINGLE_FAULT)
        bus.sdk.push(frame(0x81, 8, 1), bus.now + 1);
    if (reason == Refusal::STALE_ZERO)
        bus.sdk.push(frame(0x81, 8, 1), bus.now - 1);
    if (reason == Refusal::UNORDERED_ZERO)
        bus.sdk.push(frame(0x81, 8, 0), bus.now);
    if (reason == Refusal::MISSING_ROUTE)
        bus.motor.networkSlot = UINT8_MAX;
    if (reason == Refusal::WRONG_ROUTE)
        bus.motor.networkSlot = bus.peer.networkSlot;
    if (reason == Refusal::PEER_GUARD) {
        bus.motor.networkSlot = bus.peer.networkSlot;
        bus.motor.emergency = bus.peer.emergency;
        bus.sdk.push(frame(0x81, 8, 1), bus.now + 1);
    }
    if (reason == Refusal::INTERLOCK)
        bus.permitted = false;
    bus.turn();
    if (deferred)
        CHECK(bus.interlocks == interlocks + 2);
    bus.turn();
    if (paired) {
        CHECK(node->emcyCount == 2 && !node->emcy.errorCode && bus.permitted);
        std::printf("%s EMCY pair: count=%u code=%u enqueued=%u attempts=%u sent=%u "
                    "faultBlocked=%d provedUnsent=%u\n",
                    deferred ? "Deferred" : "Handoff", unsigned(node->emcyCount),
                    unsigned(node->emcy.errorCode), bus.enqueued - before,
                    bus.sdk.attempts - attempts, bus.sdk.sent - sent,
                    int(bus.motor.native.faultBlocked()), bus.unsent);
    }
    bus.move.capture(bus.motor, Op::MOVE_ABSOLUTE);
    CHECK(bus.move.value.state == M::ActionState::FAILED);
    CHECK(bus.move.value.execution == M::ActionExecution::NOT_TRANSMITTED && !bus.move.uncertain);
    CHECK(bus.motor.native.moveAction().setup == M::ActionExecution::NOT_TRANSMITTED);
    const bool fault = paired || reason == Refusal::SINGLE_FAULT || reason == Refusal::STALE_ZERO ||
                       reason == Refusal::UNORDERED_ZERO || reason == Refusal::MISSING_ROUTE ||
                       reason == Refusal::WRONG_ROUTE || reason == Refusal::PEER_GUARD;
    if (fault)
        CHECK(bus.motor.native.faultBlocked());
    if (reason == Refusal::SINGLE_FAULT || reason == Refusal::PEER_GUARD)
        CHECK(node->emcyCount == 1 && node->emcy.errorCode == 1);
    if (reason == Refusal::PEER_GUARD)
        CHECK(!bus.services.node(1)->emcyCount && bus.permitted && bus.motor.emergency.possibleFault);
    if (reason == Refusal::STALE_ZERO || reason == Refusal::UNORDERED_ZERO) {
        CHECK(node->emcyCount == 2 && !node->emcy.errorCode);
        CHECK(node->emcyTime.receivedUs == bus.motor.emergency.handledThroughUs);
    }
    if (reason == Refusal::AGE)
        CHECK(!bus.motor.native.moveRefusal());
    CHECK(bus.guards == guards + 1);
    CHECK(bus.matched == matched + (reason != Refusal::BINDING));
    const bool owned = fault || deferred || reason == Refusal::AGE;
    CHECK(bus.preflights == checks + owned);
    CHECK(bus.enqueued == before + deferred && bus.unsent == unsigned(deferred));
    CHECK(bus.sdk.attempts == attempts + deferred && bus.sdk.sent == sent);
    bus.inject = Refusal::NONE;
    bus.permitted = true;
    CHECK(!bus.startMove(21));
    bus.readMode(bus.peer);
    CHECK(bus.enqueued == before + deferred + 2 && bus.sdk.attempts == attempts + deferred + 2);
    CHECK(bus.sdk.sent == sent + 2);
    if (reason == Refusal::SINGLE_FAULT) {
        // A later unambiguous zero does not clear either latch or permit a new move.
        bus.sdk.push(frame(0x81, 8, 0), bus.now + 1);
        bus.turn();
        bus.observeEmergency(bus.motor, bus.now);
        CHECK(node->emcyCount == 2 && !node->emcy.errorCode);
        CHECK(bus.motor.emergency.possibleFault && bus.motor.native.faultBlocked());
        Result saved;
        CHECK(bus.move.take(20, saved) && !bus.startMove(21));
        bus.turn();
        CHECK(bus.enqueued == before + 2 && bus.sdk.sent == sent + 2);
    }
    if (reason == Refusal::TRANSFER) {
        Result saved;
        CHECK(!bus.move.take(21, saved) && bus.move.take(20, saved));
        CHECK(bus.startMove(21));
        CHECK(bus.move.value.operationId != saved.value.operationId);
        CHECK(!saved.value.native.get<L::MoveContext>());
        CHECK(saved.value.state == M::ActionState::FAILED);
        CHECK(!saved.error && !saved.uncertain);
        CHECK(bus.motor.native.cancelMove(bus.now, M::MoveInterruption::CANCELLED));
        bus.turn();
        bus.move.capture(bus.motor, Op::MOVE_ABSOLUTE);
        CHECK(bus.sdk.sent == before + 2);
    }
    CHECK(bus.adapter.shutdown());
}

void dispatchDuringMove(Motion& bus) {
    C::PdoMap map;
    C::PdoMapEvidence e;
    CHECK(L::pdoTemplate(C::PdoDirection::TPDO, 2, map));
    CHECK(C::validatePdoMap(map, L::pdoProfile(41), e.route.layout));
    e.route.binding = bus.peer.target.channel.binding;
    e.route.generation = 1;
    e.route.cobId = e.cobIdParameter = 0x282;
    e.nodeGeneration = bus.peer.target.nodeGeneration;
    e.startedUs = e.observedUs = bus.now;
    e.source = C::PdoMapSource::REVIEWED_CONFIGURATION;
    e.evidenceId = 1;
    e.communicationKnown = true;
    e.transmissionType = 255;
    CHECK(bus.services.configurePdo(0, 1, e, L::pdoProfile(41), C::PdoObserver(), bus.now));
    C::PdoQualification proof;
    proof.route = e.route;
    proof.nodeGeneration = e.nodeGeneration;
    proof.basis = C::PdoSampleBasis::PRODUCER_AND_INGRESS_RETIRED;
    proof.establishedUs = bus.now;
    proof.evidenceId = 2;
    CHECK(bus.services.qualifyPdo(0, proof, bus.now));
    bus.sdk.push(frame(0x702, 1, 5), bus.now + 1);
    bus.sdk.push(frame(0x82, 8, 1), bus.now + 1);
    bus.sdk.push(frame(0x282, 8, 42), bus.now + 1);
    bus.turn();
    const auto* node = bus.services.node(1);
    CHECK(node->heartbeat.present && node->heartbeat.receivedUs == bus.now);
    CHECK(node->emcyCount == 1 && node->emcy.errorCode == 1);
    const auto* pdo = bus.services.pdo(0);
    CHECK(pdo && pdo->samplePresent && pdo->observation.sample.values[0].native == 42);
    CHECK(bus.motor.native.moveActive());
}

void readAfterBoot(Motion& bus) {
    // Both TX reports have retired, and this simulated boot retires the old
    // server. Nothing else can generate a second reply in this simulation.
    const unsigned before = bus.sdk.sent;
    bus.sdk.push(frame(0x701, 1, 0), bus.now + 1);
    bus.turn();
    const auto generation = bus.services.node(0)->route.generation;
    CHECK(generation != bus.motor.target.nodeGeneration);
    CHECK(bus.services.unresolved(0) && !bus.motor.native.latestControl());
    CHECK(!bus.motor.common.prepareReadMode(bus.now + 10000, bus.now));
    CHECK(bus.motor.native.close());
    bus.turn();
    CHECK(bus.sdk.sent == before);
    // The application explicitly accepts an ordered, exclusive simulated
    // server and requests a different-object marker under C9 quarantine.
    O::SdoReuse reuse;
    reuse.policy = O::SdoReusePolicy::ACCEPTED_RISK_WITH_MARKER;
    const auto& binding = bus.motor.target.channel.binding;
    CHECK(bus.owner.setSdoReuse(binding, reuse, bus.now));
    CHECK(bus.owner.reacceptReuse(binding, bus.now));
    for (unsigned i = 0; i < 5 && bus.sdk.sent == before; ++i)
        bus.turn();
    CHECK(bus.sdk.sent == before + 1 && bus.sdk.last.id == 0x601);
    CHECK(indexOf(bus.sdk.last) == 0x1000 && !bus.sdk.last.data[3]);
    bus.reply(L::measuredIdentity().deviceType, 4);
    bus.turn();
    CHECK(!bus.services.unresolved(0));
    bus.motor.target.nodeGeneration = generation;
    CHECK(bus.motor.native.open(bus.motor.target, L::SettingsModel::CL86_C, 1, bus.now));
    bus.readMode(bus.motor);
    CHECK(bus.sdk.sent == before + 3 && !bus.motor.native.latestControl());
}

void interrupt(bool missStopBudget) {
    Motion bus;
    bus.trigger();
    const unsigned before = bus.sdk.sent;
    dispatchDuringMove(bus); // TX confirmed. Withhold the trigger's SDO acknowledgement.
    bus.queueEmergencyPair();
    bus.turn();
    bus.observeEmergency(bus.motor, bus.now);
    CHECK(bus.motor.emergency.possibleFault && bus.motor.native.moveActive());
    CHECK(bus.services.node(0)->emcyCount == 2 && !bus.services.node(0)->emcy.errorCode);
    CHECK(bus.sdk.sent == before);
    // In one case a service gap uses the stop's full initial queue budget.
    // In the other the application requests it close to the trigger timeout.
    const unsigned remaining = missStopBudget ? bus.motor.options.responseTimeoutUs : 10;
    bus.now += bus.motor.options.responseTimeoutUs - remaining;
    O::LichuanStopPolicy policy;
    policy.options.service = bus.motor.options;
    policy.options.maximumAgeUs = 36000;
    policy.options.observationIntervalUs = 100;
    policy.deadlineUs = bus.now + 100000;
    policy.bestEffortDeadlineUs = bus.now + 200000;
    bus.motor.inputs.stop = &policy;
    CHECK(bus.motor.common.prepareStop(M::AxisStopKind::QUICK_STOP, policy.deadlineUs, bus.now));
    bus.stop.reserve(bus.motor, Op::QUICK_STOP, 21);
    const unsigned interlocks = bus.interlocks;
    bus.now += remaining;
    for (unsigned i = 0; i < 10 && bus.motor.native.busy(); ++i) {
        const unsigned sent = bus.sdk.sent;
        bus.turn();
        if (bus.sdk.sent != sent) {
            const auto& f = bus.sdk.last;
            CHECK(f.id == 0x601 && indexOf(f) == 0x6040);
            if (missStopBudget)
                CHECK(f.data[0] == 0x80); // Timeout cleanup abort only.
            else
                CHECK(f.data[0] == 0x2b && f.data[4] == 0x0b && !f.data[5]);
        }
    }
    CHECK(!bus.motor.native.busy() && bus.services.unresolved(0));
    CHECK(bus.sdk.sent == before + 1 && bus.interlocks == interlocks);
    bus.move.capture(bus.motor, Op::MOVE_ABSOLUTE);
    bus.stop.capture(bus.motor, Op::QUICK_STOP);
    CHECK(bus.motor.native.moveAction().interruption == M::MoveInterruption::STOP);
    CHECK(!bus.startMove(22));
    bus.readMode(bus.peer);
    CHECK(bus.services.unresolved(0));
    readAfterBoot(bus);
    CHECK(bus.move.request == 20 && bus.stop.request == 21);
    CHECK(bus.move.value.operationId != bus.stop.value.operationId);
    CHECK(bus.move.target.nodeGeneration == 11 && bus.stop.target.nodeGeneration == 11);
    CHECK(M::sameBinding(bus.move.target.channel.binding, bus.motor.target.channel.binding));
    CHECK(M::sameBinding(bus.stop.target.channel.binding, bus.motor.target.channel.binding));
    CHECK(bus.move.value.outcome == M::ActionOutcome::CANCELLED);
    CHECK(bus.move.value.execution == M::ActionExecution::UNKNOWN && bus.move.uncertain);
    if (missStopBudget) {
        CHECK(bus.stop.value.outcome == M::ActionOutcome::SERVICE_TIMEOUT);
        CHECK(bus.stop.value.execution == M::ActionExecution::NOT_TRANSMITTED);
        CHECK(!bus.stop.uncertain);
    } else {
        CHECK(bus.stop.value.outcome == M::ActionOutcome::STOP_SENT_UNCONFIRMED);
        CHECK(bus.stop.value.execution == M::ActionExecution::UNKNOWN && bus.stop.uncertain);
    }
    const Result* results[] = {&bus.move, &bus.stop};
    for (const Result* r : results) {
        CHECK(r->value.state == M::ActionState::FAILED && !r->error);
        CHECK(r->value.completion == M::ActionCompletion::NOT_OBSERVED);
    }
    CHECK(bus.adapter.shutdown());
}

void retireBinding() {
    Bus bus;
    bus.readMode(bus.peer);
    CHECK(bus.peer.native.canRetireBinding() && bus.peer.native.close());
    CHECK(bus.services.replaceNode(1, nullptr, 0, bus.now));
    bus.open(bus.peer, 1, 3, 4);
    // Same 6041:00 upload and length, different server ID. No host generation
    // could reject an identical reply on a reused route.
    M::Frame late = frame(0x582, 8, 0x4b);
    late.data[1] = 0x41;
    late.data[2] = 0x60;
    bus.readMode(bus.peer, &late);
    CHECK(bus.adapter.shutdown());
}
} // namespace

void checkMotionConsumer() {
    completeMove();
    eligibleEmergency(true);
    eligibleEmergency(false);
    ambiguousEmergencySnapshots();
    const Refusal cases[] = {Refusal::BINDING, Refusal::SEQUENCE, Refusal::TRANSFER,
                             Refusal::AGE, Refusal::FAULT, Refusal::SINGLE_FAULT,
                             Refusal::STALE_ZERO, Refusal::UNORDERED_ZERO, Refusal::MISSING_ROUTE,
                             Refusal::WRONG_ROUTE, Refusal::PEER_GUARD};
    for (Refusal reason : cases)
        refuse(reason);
    refuse(Refusal::INTERLOCK, true);
    refuse(Refusal::FAULT, true);
    refuse(Refusal::PEER_GUARD, true);
    interrupt(false);
    interrupt(true);
    retireBinding();
}
