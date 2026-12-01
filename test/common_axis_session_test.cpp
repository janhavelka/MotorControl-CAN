// SPDX-License-Identifier: MIT
// HOST_FAKE. A synthetic CANopen device uses one test object with its own selectors,
// units and evidence. Its replies are manufactured by Wire. It is never discoverable.
#include <MotorControlCAN/AxisSession.h>
#include "LichuanAxisProfile.h"
#include "support/AxisContrast.h"

#include <cstdio>
#include <cstdlib>

static void check(bool ok, const char* expression, int line) {
    if (!ok) {
        std::fprintf(stderr, "common axis test line %d: %s\n", line, expression);
        std::abort();
    }
}
#define CHECK(e) check(static_cast<bool>(e), #e, __LINE__)
#include "support/OwnerRig.h"

namespace {
namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
namespace O = MotorControlCANOwner;
namespace L = M::LICHUAN_C;
using Op = M::AxisOperation;

struct Wire {
    C::SdoClient stack;
    OwnerRig::WireBase transport;
    O::CanBusOwner owner;
    uint64_t now = 1;
    unsigned answered = 0;
    bool holdObservation = false;
    bool hasHeldReply = false;
    bool rejectCommand = false;
    bool omitObservation = false;
    M::Frame heldReply;

    Wire() : owner(stack, transport.plumbing(), 91) {}

    C::SdoChannel configure(unsigned node, uint32_t profile) {
        C::SdoChannel route = OwnerRig::route(node);
        route.binding.endpoint.profile = profile;
        CHECK(stack.configure(uint8_t(node - 1), route, true, true));
        C::NetworkRoute network;
        network.binding = route.binding;
        network.generation = 11;
        network.heartbeatId = 0x700 + node;
        network.emcyId = 0x80 + node;
        CHECK(stack.configureNetwork(uint8_t(node - 1), network, C::NetworkObserver(), now));
        return route;
    }

    void tick() {
        if (hasHeldReply && !holdObservation) {
            transport.push(heldReply, now, owner.controllerEpoch());
            hasHeldReply = false;
        }
        CHECK(owner.service(++now, OwnerRig::budget()));
        while (answered < transport.sentCount) {
            const M::Frame& tx = transport.sent[answered++];
            // Only the fake object's transfers get replies. A Lichuan best-effort stop
            // settles with its own controller TX evidence.
            if (tx.data[0] == 0x80 || tx.data[1] > 1 || tx.data[2] != 0x2e)
                continue;
            const uint16_t index = uint16_t(0x2e00 + tx.data[1]);
            if (omitObservation && index == 0x2e01)
                continue;
            const uint32_t report = index == 0x2e01 ? 0xac000000u + tx.data[3]
                                  : tx.data[3] == 0xf0 ? 0xfffe0011u : 0x67u;
            M::Frame reply = OwnerRig::uploadReply4(tx.id - 0x80, index, tx.data[3], report);
            if (tx.data[0] != 0x40) {
                reply.data[0] = 0x60;
                for (unsigned i = 4; i < 8; ++i)
                    reply.data[i] = 0;
                if (rejectCommand) {
                    reply.data[0] = 0x80;
                    reply.data[4] = 0x30;
                    reply.data[7] = 0x06;
                }
            }
            if (holdObservation && index == 0x2e01) {
                CHECK(!hasHeldReply);
                heldReply = reply;
                hasHeldReply = true;
            } else {
                transport.push(reply, now, owner.controllerEpoch());
            }
        }
    }
};

M::Status invalid(const char* why) { return M::Status(M::Err::INVALID_CONFIG, 1, why); }

struct Encoded {
    uint8_t selector;
    uint32_t payload;
    bool upload;
};

struct FakeEvidence {
    C::SdoCompletion command;
    C::SdoCompletion observation;
};

uint32_t pairOfWords(int64_t first, int64_t second) {
    CHECK(first >= INT16_MIN && first <= INT16_MAX && second >= INT16_MIN && second <= INT16_MAX);
    return uint16_t(first) | (uint32_t(uint16_t(second)) << 16);
}

struct FakeProfile {
    Wire& bus;
    const C::SdoChannel route;
    M::AxisConfig coordinates;
    O::SequenceId sequence;
    O::RequestId pending;
    Op last = Op::ENABLE;
    M::AxisOperationResult result;
    FakeEvidence evidence;
    bool homeAvailable = true;
    unsigned preparations = 0;
    uint32_t serial = 0;

    FakeProfile(Wire& wire, unsigned node, const AxisContrast::Configuration& config)
        : bus(wire), route(bus.configure(node, config.profile)),
          coordinates(AxisContrast::axis(config, route.binding)) {
        coordinates.supportedRelativeBases = 1;
        CHECK(bus.owner.beginSequence(route.binding, 1, bus.now, sequence));
    }

    static M::Status supports(const void* context, Op op) {
        const FakeProfile& p = *static_cast<const FakeProfile*>(context);
        if (!p.homeAvailable && (op == Op::HOME || op == Op::SELECT_HOMING))
            return M::Status(M::Err::UNSUPPORTED, 82, "test fixture has no homing controller");
        return M::Ok();
    }

    int64_t rate(const M::VelocityRequest& v) const {
        M::PreparedVelocityTarget out;
        CHECK(M::prepareVelocityTarget(v, coordinates, out));
        return out.effectiveNative;
    }

    Encoded encode(const M::AxisInvocation& in) const {
        switch (in.operation) {
        case Op::ENABLE: return {0x10, 0xb101, false};
        case Op::RELEASE: return {0x11, 0xb102, false};
        case Op::SELECT_POSITION: return {0x15, 0x23, false};
        case Op::SELECT_VELOCITY: return {0x15, 0x67, false};
        case Op::SELECT_HOMING: return {0x15, 0x89, false};
        case Op::MOVE_ABSOLUTE:
        case Op::MOVE_RELATIVE:
        case Op::MOVE_ANGLE: {
            M::AxisReference reference;
            reference.binding = coordinates.binding;
            reference.referenceGeneration = coordinates.referenceGeneration;
            reference.nativeKnown = reference.idle = reference.stationary = true;
            reference.source = M::ScaleSource::ASSUMED;
            reference.observedUs = reference.nowUs = in.nowUs;
            const auto& request = *in.move;
            M::PreparedTarget out;
            CHECK(M::preparePosition(request.position, coordinates, &reference, out));
            uint8_t selector = 0x20;
            if (in.operation == Op::MOVE_RELATIVE)
                selector = 0x21;
            if (in.operation == Op::MOVE_ANGLE)
                selector = 0x22;
            return {selector, pairOfWords(out.effectiveNative, rate(request.speed)), false};
        }
        case Op::VELOCITY:
            return {0x30, pairOfWords(rate(in.velocity->velocity), int64_t(in.velocity->durationUs)), false};
        case Op::HOME:
            return {0x50, pairOfWords(rate(in.home->searchSpeed), rate(in.home->creepSpeed)), false};
        case Op::HALT: return {0x71, 0xd012, false};
        case Op::QUICK_STOP: return {0x72, 0xd034, false};
        case Op::READ_FEEDBACK: return {0xf0, 0, true};
        case Op::READ_MODE: return {0xf1, 0, true};
        }
        std::abort();
    }

    static M::Status prepare(void* context, const M::AxisInvocation& in) {
        auto& p = *static_cast<FakeProfile*>(context);
        ++p.preparations;
        if (p.pending.owner)
            return invalid("test fixture request busy");
        const Encoded command = p.encode(in);
        O::BusRequest request;
        request.sequence = p.sequence;
        auto& t = request.transfer;
        t.channel = p.route;
        t.operation = t.request = ++p.serial;
        t.step = 1;
        t.index = 0x2e00;
        t.subindex = command.selector;
        t.size = 4;
        t.direction = command.upload ? C::SdoDirection::UPLOAD : C::SdoDirection::DOWNLOAD;
        for (unsigned i = 0; i < 4; ++i)
            t.data[i] = uint8_t(command.payload >> (8 * i));
        t.queueTimeoutUs = t.responseTimeoutUs = 50;
        t.deadlineUs = in.deadlineUs;
        CHECK(p.bus.owner.beginOperation(p.sequence, t.operation, t.deadlineUs, in.nowUs));
        CHECK(p.bus.owner.admit(request, in.nowUs, p.pending) == O::BusAdmission::ACCEPTED);
        p.last = in.operation;
        p.evidence = FakeEvidence();
        p.result = M::AxisOperationResult();
        p.result.state = M::ActionState::ACTIVE;
        p.result.operationId = t.operation;
        return M::Ok();
    }

    static void service(void* context, uint64_t now) {
        auto& p = *static_cast<FakeProfile*>(context);
        const O::Completion* terminal = p.bus.owner.result(p.pending);
        if (!terminal)
            return;
        const auto completed = terminal->service;
        CHECK(p.bus.owner.release(p.pending));
        p.pending = O::RequestId();
        p.result.native.set(p.evidence);
        if (completed.transfer.step == 1)
            p.evidence.command = completed;
        else
            p.evidence.observation = completed;
        if (!completed.protocolAcknowledged) {
            p.result.state = M::ActionState::FAILED;
            if (completed.transfer.step == 1)
                p.result.execution = completed.outcome == C::SdoOutcome::SERVER_ABORT
                    ? M::ActionExecution::REJECTED : completed.transmissionPossible
                    ? M::ActionExecution::UNKNOWN : M::ActionExecution::NOT_TRANSMITTED;
            p.result.outcome = completed.outcome == C::SdoOutcome::SERVER_ABORT
                ? M::ActionOutcome::PROTOCOL_REJECTED : completed.outcome == C::SdoOutcome::TIMEOUT
                ? M::ActionOutcome::SERVICE_TIMEOUT : M::ActionOutcome::TRANSPORT_ERROR;
            return;
        }
        p.result.execution = M::ActionExecution::ACKNOWLEDGED;
        if (completed.transfer.direction == C::SdoDirection::DOWNLOAD) {
            // Even a matching SDO acknowledgement cannot settle an action. The synthetic
            // server exposes a separate operation-specific controller report.
            O::BusRequest query;
            query.sequence = p.sequence;
            query.transfer = completed.transfer;
            query.transfer.index = 0x2e01;
            query.transfer.direction = C::SdoDirection::UPLOAD;
            query.transfer.step = 2;
            CHECK(p.bus.owner.admit(query, now, p.pending) == O::BusAdmission::ACCEPTED);
            return;
        }
        p.evidence.observation = completed;
        if (completed.transfer.step == 2)
            CHECK(completed.data[3] == 0xac && completed.data[0] == p.evidence.command.transfer.subindex);
        p.result.state = M::ActionState::SUCCEEDED;
        p.result.outcome = M::ActionOutcome::OBSERVED;
        p.result.completion = M::ActionCompletion::OBSERVED;
    }

    static M::Status inspect(const void* context, Op op, M::AxisOperationResult& out) {
        const auto& p = *static_cast<const FakeProfile*>(context);
        if (!p.serial || op != p.last)
            return invalid("no matching test operation");
        out = p.result;
        return M::Ok();
    }

    static M::Status feedback(const void* context, M::AxisFeedback& out) {
        const auto& p = *static_cast<const FakeProfile*>(context);
        if (p.last != Op::READ_FEEDBACK || p.result.state != M::ActionState::SUCCEEDED)
            return invalid("no test feedback");
        const auto& d = p.evidence.observation.data;
        // Synthetic read scales are independent of position and velocity command scales.
        out.actualPosition = M::Rational(int16_t(d[0] | uint16_t(d[1]) << 8), 64);
        out.actualVelocity = M::Rational(int16_t(d[2] | uint16_t(d[3]) << 8), 4);
        return M::Ok();
    }

    static M::Status mode(const void* context, M::AxisMode& out) {
        const auto& p = *static_cast<const FakeProfile*>(context);
        if (p.last != Op::READ_MODE || p.result.state != M::ActionState::SUCCEEDED ||
            p.evidence.observation.data[0] != 0x67)
            return invalid("no test mode");
        out = M::AxisMode::VELOCITY;
        return M::Ok();
    }

    static const M::AxisProfileTable& table() {
        static const M::AxisProfileTable callbacks = {supports, prepare, service, inspect, feedback, mode};
        return callbacks;
    }
};

M::VelocityRequest turnsPerSecond(const M::AxisConfig& config, int numerator, unsigned denominator) {
    M::VelocityRequest value;
    value.value = M::Rational(numerator, denominator);
    value.configurationGeneration = config.binding.configurationGeneration;
    value.frame = M::CoordinateFrame::MOTOR;
    value.unit = M::VelocityUnit(M::PositionUnit::TURNS, M::TimeUnit::SECOND);
    return value;
}

M::MoveRequest move(const M::AxisConfig& config) {
    M::MoveRequest out;
    out.position.configurationGeneration = config.binding.configurationGeneration;
    out.position.unit = M::PositionUnit::TURNS;
    out.position.frame = M::CoordinateFrame::LOAD;
    out.position.value = M::Rational(1, 4);
    out.speed = turnsPerSecond(config, 1, 2);
    return out;
}

void settle(Wire& w, M::AxisSession& axis, Op operation, unsigned& from, uint8_t selector,
            uint32_t expected, bool read = false) {
    M::AxisOperationResult result;
    CHECK(axis.inspect(operation, result));
    CHECK(result.state == M::ActionState::ACTIVE && result.operationId != 0);
    CHECK(w.transport.sentCount == from);
    const uint32_t serial = result.operationId;
    bool seenAckBeforeReport = false;
    for (unsigned i = 0; i < 8 && result.state == M::ActionState::ACTIVE; ++i) {
        w.tick();
        axis.service(w.now);
        CHECK(axis.inspect(operation, result));
        if (result.state == M::ActionState::ACTIVE && result.execution == M::ActionExecution::ACKNOWLEDGED) {
            CHECK(result.completion == M::ActionCompletion::NOT_OBSERVED);
            seenAckBeforeReport = true;
        }
    }
    CHECK(w.transport.sentCount == from + (read ? 1 : 2));
    CHECK(seenAckBeforeReport == !read);
    const M::Frame& tx = w.transport.sent[from];
    CHECK(OwnerRig::sdoFrame(tx, 0x601, read ? 0x40 : 0x23, 0x2e00, selector));
    for (unsigned i = 0; i < 4; ++i)
        CHECK(tx.data[4 + i] == uint8_t(expected >> (8 * i)));
    CHECK(result.state == M::ActionState::SUCCEEDED && result.operationId == serial);
    CHECK(result.execution == M::ActionExecution::ACKNOWLEDGED);
    CHECK(result.completion == M::ActionCompletion::OBSERVED && result.outcome == M::ActionOutcome::OBSERVED);
    const auto* native = result.native.get<FakeEvidence>();
    CHECK(native && native->command.replyValid && native->command.transfer.subindex == selector);
    CHECK(native->command.reply.id == 0x581 && native->command.reply.data[0] == (read ? 0x43 : 0x60));
    if (!read) {
        CHECK(OwnerRig::sdoFrame(w.transport.sent[from + 1], 0x601, 0x40, 0x2e01, selector));
        CHECK(native->observation.replyValid && native->observation.transfer.step == 2);
    }
    CHECK(!result.native.get<C::SdoTransfer>());
    from = w.transport.sentCount;
}

void everyOperation() {
    Wire w;
    const AxisContrast::Configuration synthetic = {83, M::MotorKind::UNKNOWN, 128, M::ScaleSource::ASSUMED};
    FakeProfile p(w, 1, synthetic);
    M::AxisSession axis(p);
    const uint64_t deadline = 1000;
    unsigned tx = 0;
    CHECK(axis.prepareEnable(deadline, w.now));
    settle(w, axis, Op::ENABLE, tx, 0x10, 0xb101);
    CHECK(axis.prepareRelease(deadline, w.now));
    settle(w, axis, Op::RELEASE, tx, 0x11, 0xb102);
    CHECK(axis.prepareModeSelect(M::AxisMode::POSITION, deadline, w.now));
    settle(w, axis, Op::SELECT_POSITION, tx, 0x15, 0x23);
    CHECK(axis.prepareModeSelect(M::AxisMode::VELOCITY, deadline, w.now));
    settle(w, axis, Op::SELECT_VELOCITY, tx, 0x15, 0x67);
    CHECK(axis.prepareModeSelect(M::AxisMode::HOMING, deadline, w.now));
    settle(w, axis, Op::SELECT_HOMING, tx, 0x15, 0x89);

    auto target = move(p.coordinates);
    CHECK(axis.prepareMoveAbsolute(target, deadline, w.now));
    target.position.value = M::Rational(-1, 8); // The admitted absolute target owns its value.
    settle(w, axis, Op::MOVE_ABSOLUTE, tx, 0x20, 0x00400020);
    target.position.relative = true;
    CHECK(axis.prepareMoveRelative(target, deadline, w.now));
    settle(w, axis, Op::MOVE_RELATIVE, tx, 0x21, 0x0040fff0);
    target.position.relative = false;
    target.position.wrapped = true;
    target.position.value = M::Rational(3, 4);
    CHECK(axis.prepareMoveAngle(target, deadline, w.now));
    settle(w, axis, Op::MOVE_ANGLE, tx, 0x22, 0x0040ffe0);

    M::FiniteVelocityRequest run;
    run.velocity = turnsPerSecond(p.coordinates, -3, 2);
    run.durationUs = 100;
    CHECK(axis.prepareVelocity(run, deadline, w.now));
    settle(w, axis, Op::VELOCITY, tx, 0x30, 0x0064ff40);
    M::AxisHomeRequest home;
    home.searchSpeed = turnsPerSecond(p.coordinates, 1, 2);
    home.creepSpeed = turnsPerSecond(p.coordinates, 1, 8);
    CHECK(axis.prepareHome(home, deadline, w.now));
    settle(w, axis, Op::HOME, tx, 0x50, 0x00100040);
    CHECK(axis.prepareStop(M::AxisStopKind::HALT, deadline, w.now));
    settle(w, axis, Op::HALT, tx, 0x71, 0xd012);
    CHECK(axis.prepareStop(M::AxisStopKind::QUICK_STOP, deadline, w.now));
    settle(w, axis, Op::QUICK_STOP, tx, 0x72, 0xd034);

    M::AxisFeedback feedback;
    feedback.actualPosition = M::Rational(99);
    CHECK(!axis.getFeedback(feedback) && feedback.actualPosition.numerator == 99);
    CHECK(axis.prepareReadFeedback(deadline, w.now));
    CHECK(!axis.getFeedback(feedback) && feedback.actualPosition.numerator == 99);
    settle(w, axis, Op::READ_FEEDBACK, tx, 0xf0, 0, true);
    CHECK(axis.getFeedback(feedback));
    CHECK(feedback.actualPosition.numerator == 17 && feedback.actualPosition.denominator == 64);
    CHECK(feedback.actualVelocity.numerator == -2 && feedback.actualVelocity.denominator == 4);
    M::AxisOperationResult feedbackResult;
    CHECK(axis.inspect(Op::READ_FEEDBACK, feedbackResult));
    const auto* feedbackNative = feedbackResult.native.get<FakeEvidence>();
    CHECK(feedbackNative && feedbackNative->observation.data[0] == 0x11 &&
          feedbackNative->observation.data[1] == 0 && feedbackNative->observation.data[2] == 0xfe &&
          feedbackNative->observation.data[3] == 0xff);
    M::AxisMode mode = M::AxisMode::HOMING;
    CHECK(!axis.getMode(mode) && mode == M::AxisMode::HOMING);
    CHECK(axis.prepareReadMode(deadline, w.now));
    settle(w, axis, Op::READ_MODE, tx, 0xf1, 0, true);
    CHECK(axis.getMode(mode) && mode == M::AxisMode::VELOCITY);

    p.homeAvailable = false;
    const unsigned prepared = p.preparations;
    const auto refused = axis.prepareHome(home, deadline, w.now);
    CHECK(refused.code == M::Err::UNSUPPORTED && refused.detail == 82);
    CHECK(axis.prepareModeSelect(M::AxisMode::HOMING, deadline, w.now).detail == 82);
    CHECK(p.preparations == prepared);
    w.tick();
    axis.service(w.now);
    CHECK(w.transport.sentCount == tx && w.owner.resources().queued == 0 && w.owner.resources().active == 0);
    CHECK(axis.getMode(mode) && mode == M::AxisMode::VELOCITY);
}

void contrastConfigurations() {
    const AxisContrast::Configuration configs[] = {AxisContrast::n5Stepper, AxisContrast::n5Bldc,
                                                  AxisContrast::epos};
    // Exact quarter turn and half turn/second through the same synthetic wire profile.
    // Position uses the selected contrast scale, but the synthetic speed is independently
    // selected in motor turns/minute (not command increments per second). No vendor
    // command or default is implemented; N5 pp64-65 explicitly allow independent units.
    const uint32_t position[] = {900, 900, 2048};
    for (unsigned i = 0; i < 3; ++i) {
        Wire w;
        FakeProfile profile(w, 1, configs[i]);
        profile.coordinates.nativeRateBasis = M::NativeRateBasis::MOTOR_TURNS;
        profile.coordinates.nativeVelocityTime = M::TimeUnit::MINUTE;
        M::AxisSession axis(profile);
        auto target = move(profile.coordinates);
        CHECK(axis.prepareMoveAbsolute(target, 100, w.now));
        unsigned from = 0;
        settle(w, axis, Op::MOVE_ABSOLUTE, from, 0x20, 0x001e0000 | position[i]);
        target.position.relative = true;
        target.position.value = M::Rational(-1, 4);
        CHECK(axis.prepareMoveRelative(target, 100, w.now));
        settle(w, axis, Op::MOVE_RELATIVE, from, 0x21, 0x001e0000 | uint16_t(-int(position[i])));
        target.position.relative = false;
        target.position.wrapped = true;
        target.position.value = M::Rational(3, 4);
        CHECK(axis.prepareMoveAngle(target, 100, w.now));
        settle(w, axis, Op::MOVE_ANGLE, from, 0x22, 0x001e0000 | uint16_t(-int(position[i])));
        M::FiniteVelocityRequest run;
        run.velocity = turnsPerSecond(profile.coordinates, -3, 2);
        run.durationUs = 100;
        CHECK(axis.prepareVelocity(run, 100, w.now));
        settle(w, axis, Op::VELOCITY, from, 0x30, 0x0064ffa6);
    }
}

void terminalFailures(bool rejectCommand) {
    Wire w;
    FakeProfile profile(w, 1, AxisContrast::epos);
    M::AxisSession axis(profile);
    CHECK(OwnerRig::keepQuarantine(w.owner, profile.route, w.now));
    w.rejectCommand = rejectCommand;
    w.omitObservation = !rejectCommand;
    CHECK(axis.prepareEnable(150, w.now));
    M::AxisOperationResult result;
    for (unsigned i = 0; i < 100; ++i) {
        w.tick();
        axis.service(w.now);
        CHECK(axis.inspect(Op::ENABLE, result));
        if (result.state != M::ActionState::ACTIVE)
            break;
    }
    CHECK(result.state == M::ActionState::FAILED && result.completion == M::ActionCompletion::NOT_OBSERVED);
    const auto* native = result.native.get<FakeEvidence>();
    CHECK(native && native->command.replyValid);
    if (rejectCommand) {
        CHECK(result.execution == M::ActionExecution::REJECTED && result.outcome == M::ActionOutcome::PROTOCOL_REJECTED);
        CHECK(native->command.abortValid && native->command.abortCode == 0x06000030);
        CHECK(w.transport.sentCount == 1);
    } else {
        CHECK(result.execution == M::ActionExecution::ACKNOWLEDGED && result.outcome == M::ActionOutcome::SERVICE_TIMEOUT);
        CHECK(native->command.protocolAcknowledged && !native->observation.protocolAcknowledged);
        CHECK(native->observation.outcome == C::SdoOutcome::TIMEOUT);
    }
    // Neither a refused capability nor additional service turns can replace a terminal or replay it.
    const auto saved = result;
    profile.homeAvailable = false;
    CHECK(axis.prepareModeSelect(M::AxisMode::HOMING, 150, w.now).code == M::Err::UNSUPPORTED);
    for (unsigned i = 0; i < 5; ++i) {
        w.tick();
        axis.service(w.now);
    }
    CHECK(axis.inspect(Op::ENABLE, result) && result.operationId == saved.operationId &&
          result.state == saved.state && result.execution == saved.execution &&
          result.outcome == saved.outcome && result.completion == saved.completion);
    CHECK(w.transport.sentCount == (rejectCommand ? 1u : 3u));
    if (!rejectCommand)
        CHECK(OwnerRig::isTimeoutAbort(w.transport.sent[2], 0x601, 0x2e01, 0x10));
}

void independentStops(bool activeMove) {
    if (C::SdoClient::CHANNELS < 2)
        return;
    Wire w;
    L::ReadTarget target;
    target.channel = w.configure(1, 41);
    target.nodeGeneration = 11;
    MotorControlCANExample::AxisSession native(w.owner);
    CHECK(native.open(target, L::SettingsModel::CL86_C, 1, w.now));
    L::ReadContext state;
    MotorControlCANExample::StopPolicy stop;
    stop.options.service.queueTimeoutUs = stop.options.service.responseTimeoutUs = 50;
    stop.options.observationIntervalUs = 10;
    stop.options.maximumAgeUs = 500; // Five observed fields, each with a 50 us queue and response budget.
    stop.bestEffortDeadlineUs = 600;
    O::LichuanAxisInputs inputs;
    inputs.state = &state;
    inputs.stop = &stop;
    O::LichuanAxisProfile lichuan(native, inputs);
    M::AxisSession axis1(lichuan);
    FakeProfile fake(w, 2, AxisContrast::epos);
    M::AxisSession axis2(fake);
    const Op secondOperation = activeMove ? Op::MOVE_ABSOLUTE : Op::HALT;
    const uint8_t selector = activeMove ? 0x20 : 0x71;
    w.holdObservation = true;
    M::AxisOperationResult first, second;
    if (activeMove) {
        CHECK(axis2.prepareMoveAbsolute(move(fake.coordinates), 400, w.now));
        for (unsigned i = 0; i < 8; ++i) {
            w.tick();
            axis2.service(w.now);
        }
        CHECK(w.hasHeldReply);
        CHECK(axis2.inspect(secondOperation, second) && second.state == M::ActionState::ACTIVE);
        CHECK(second.execution == M::ActionExecution::ACKNOWLEDGED);
    } else {
        CHECK(axis2.prepareStop(M::AxisStopKind::HALT, 400, w.now));
    }
    CHECK(axis1.prepareStop(M::AxisStopKind::QUICK_STOP, 500, w.now));
    for (unsigned i = 0; i < 12; ++i) {
        w.tick();
        axis1.service(w.now);
        axis2.service(w.now);
    }
    CHECK(w.transport.sentCount == 3);
    unsigned stopFrame = 0;
    for (unsigned i = 0; i < 3; ++i)
        if (w.transport.sent[i].id == 0x601)
            stopFrame = i;
    const auto& a = w.transport.sent[stopFrame];
    const auto& b = w.transport.sent[stopFrame == 0 ? 1 : 0];
    CHECK(OwnerRig::sdoFrame(a, 0x601, 0x2b, 0x6040, 0) && a.data[4] == 0x0b && !a.data[5]);
    CHECK(OwnerRig::sdoFrame(b, 0x602, 0x23, 0x2e00, selector));
    CHECK(b.data[4] == (activeMove ? 0x00 : 0x12) && b.data[5] == (activeMove ? 0x08 : 0xd0));
    CHECK(axis1.inspect(Op::QUICK_STOP, first));
    CHECK(first.execution == M::ActionExecution::UNKNOWN && first.completion == M::ActionCompletion::NOT_OBSERVED);
    CHECK(first.outcome == M::ActionOutcome::STOP_SENT_UNCONFIRMED);
    CHECK(axis2.inspect(secondOperation, second) && second.state == M::ActionState::ACTIVE);
    CHECK(second.execution == M::ActionExecution::ACKNOWLEDGED && second.completion == M::ActionCompletion::NOT_OBSERVED);
    CHECK(w.hasHeldReply);
    w.holdObservation = false;
    w.tick();
    axis1.service(w.now);
    axis2.service(w.now);
    CHECK(axis2.inspect(secondOperation, second) && second.state == M::ActionState::SUCCEEDED);
    const auto* acknowledged = second.native.get<FakeEvidence>();
    CHECK(acknowledged && acknowledged->command.transfer.channel.binding.logicalAxisId == 102);
    CHECK(second.completion == M::ActionCompletion::OBSERVED && second.outcome == M::ActionOutcome::OBSERVED);
    CHECK(axis1.inspect(Op::QUICK_STOP, first) && first.outcome == M::ActionOutcome::STOP_SENT_UNCONFIRMED);
    CHECK(w.transport.sentCount == 3);
    if (activeMove) {
        // A subsequent stop on the second profile neither replays nor retires node 1's stop.
        CHECK(axis2.prepareStop(M::AxisStopKind::HALT, 400, w.now));
        for (unsigned i = 0; i < 8; ++i) {
            w.tick();
            axis1.service(w.now);
            axis2.service(w.now);
        }
        CHECK(axis2.inspect(Op::HALT, second) && second.state == M::ActionState::SUCCEEDED);
        CHECK(axis1.inspect(Op::QUICK_STOP, first) && first.outcome == M::ActionOutcome::STOP_SENT_UNCONFIRMED);
        CHECK(w.transport.sentCount == 5);
        CHECK(OwnerRig::sdoFrame(w.transport.sent[3], 0x602, 0x23, 0x2e00, 0x71));
        CHECK(OwnerRig::sdoFrame(w.transport.sent[4], 0x602, 0x40, 0x2e01, 0x71));
    }
}
} // namespace

int main() {
    everyOperation();
    contrastConfigurations();
    terminalFailures(true);
    terminalFailures(false);
    independentStops(false);
    independentStops(true);
}
