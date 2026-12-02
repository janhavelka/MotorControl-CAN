// SPDX-License-Identifier: MIT
// Compare the public table and native entry points with independent owners and identical synthetic
// reports. Each table-side turn services the common session once, after the owner's turn.
#include "LichuanAxisProfile.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

static bool asyncTraffic = false;
#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); std::abort(); } } while (false)
#include "support/MoveRig.h"
#include "support/VelocityRig.h"

namespace {
namespace M = MotorControlCAN;
namespace L = M::LICHUAN_C;
namespace O = MotorControlCANOwner;
using Op = M::AxisOperation;

template <typename Rig, typename Context>
void compareThroughTerminal(Rig& direct, Rig& selected, M::AxisSession& axis, Op op,
                            const Context& expected, const Context& viaTable,
                            M::ActionState terminal = M::ActionState::SUCCEEDED,
                            M::ActionCompletion completion = M::ActionCompletion::OBSERVED) {
    selected.serviceSession = false;
    unsigned next = direct.wire.sentCount;
    const unsigned first = next;
    CHECK(selected.wire.sentCount == next && expected.state == M::ActionState::ACTIVE);
    for (unsigned turn = 0; turn < 1000 && expected.state == M::ActionState::ACTIVE; ++turn) {
        direct.step();
        selected.step();
        axis.service(selected.now);
        M::AxisOperationResult result;
        CHECK(axis.inspect(op, result));
        CHECK(result.native.get<Context>() == &viaTable);
        CHECK(result.operationId == expected.operation && result.state == expected.state &&
              result.outcome == expected.outcome && result.execution == expected.execution &&
              result.completion == expected.completion);
        CHECK(selected.wire.sentCount == direct.wire.sentCount);
        for (; next < direct.wire.sentCount; ++next) {
            const M::Frame& a = direct.wire.sent[next];
            const M::Frame& b = selected.wire.sent[next];
            CHECK(a.id == b.id && a.extended == b.extended && a.rtr == b.rtr && a.fd == b.fd &&
                  a.brs == b.brs && a.esi == b.esi && a.dlc == b.dlc && a.payloadLength == b.payloadLength);
            CHECK(!std::memcmp(a.data, b.data, a.payloadLength) && direct.sentAt[next] == selected.sentAt[next]);
        }
    }
    CHECK(first < next && expected.state == terminal && expected.completion == completion);
}

void triggerFailureParity(bool lostReply) {
    MoveRig::Rig direct, selected;
    direct.ready();
    selected.ready();
    for (auto* r : {&direct, &selected}) {
        if (lostReply) {
            r->drive.silentIndex = 0x6040;
            r->drive.silentWord = 0x001f;
        } else {
            r->drive.abortIndex = 0x6040;
            r->drive.abortWord = 0x001f;
        }
    }
    const auto proof = MoveRig::evidence();
    const auto settings = MoveRig::profile();
    const auto options = selected.moveOptions();
    const auto move = MoveRig::moveRequest();
    O::LichuanAxisInputs inputs;
    inputs.state = &selected.state;
    inputs.identity = &selected.identity;
    inputs.move = &proof;
    inputs.moveProfile = &settings;
    inputs.moveOptions = &options;
    inputs.axis = &selected.one.coordinates;
    O::LichuanAxisProfile profile(selected.a, inputs);
    M::AxisSession axis(profile);
    CHECK(direct.request(proof, move));
    CHECK(axis.prepareMoveAbsolute(move, selected.now + MoveRig::LEAD, selected.now));
    const auto& expected = direct.a.moveAction();
    const auto& actual = selected.a.moveAction();
    compareThroughTerminal(direct, selected, axis, Op::MOVE_ABSOLUTE, expected, actual,
                           M::ActionState::FAILED, M::ActionCompletion::NOT_OBSERVED);
    CHECK(expected.triggerPresent && actual.triggerPresent);
    CHECK(expected.trigger.transfer.index == 0x6040 && actual.trigger.transfer.index == 0x6040);
    CHECK(actual.trigger.outcome == expected.trigger.outcome);
    CHECK(actual.execution == (lostReply ? M::ActionExecution::UNKNOWN : M::ActionExecution::REJECTED));
    CHECK(actual.outcome == (lostReply ? M::ActionOutcome::SERVICE_TIMEOUT : M::ActionOutcome::PROTOCOL_REJECTED));
    if (lostReply)
        CHECK(actual.trigger.transmissionPossible && !actual.trigger.protocolAcknowledged && actual.uncertain);
    else
        CHECK(actual.trigger.abortValid && actual.trigger.abortCode == 0x08000023);
}

void moveParity(Op op) {
    MoveRig::Rig direct, selected;
    direct.ready();
    selected.ready();
    L::MoveEvidence proof = MoveRig::evidence();
    const auto settings = MoveRig::profile();
    const auto options = selected.moveOptions();
    M::MoveRequest move = MoveRig::moveRequest();
    O::LichuanAxisInputs inputs;
    inputs.state = &selected.state;
    inputs.identity = &selected.identity;
    inputs.move = &proof;
    inputs.moveProfile = &settings;
    inputs.moveOptions = &options;
    inputs.axis = &selected.one.coordinates;
    O::LichuanAxisProfile profile(selected.a, inputs);
    M::AxisSession axis(profile);
    const uint64_t deadline = direct.now + MoveRig::LEAD;
    if (op == Op::MOVE_ABSOLUTE) {
        CHECK(direct.request(proof, move));
        CHECK(axis.prepareMoveAbsolute(move, deadline, selected.now));
    } else {
        selected.one.witness = MoveRig::witness(selected, 0);
        direct.one.witness = MoveRig::witness(direct, 0);
        inputs.reference = &selected.one.witness;
        if (op == Op::MOVE_RELATIVE) {
            proof.relativeBase = L::RelativeBase::ACTUAL;
            move.position.relative = true;
            CHECK(direct.relative(direct.one.witness, proof, move));
            CHECK(axis.prepareMoveRelative(move, deadline, selected.now));
        } else {
            direct.one.coordinates.originKnown = selected.one.coordinates.originKnown = true;
            direct.one.coordinates.originSource = selected.one.coordinates.originSource = M::ScaleSource::QUALIFIED;
            move.position.value = M::Rational(1, 8);
            move.position.unit = M::PositionUnit::TURNS;
            move.position.frame = M::CoordinateFrame::MOTOR;
            move.position.wrapped = true;
            CHECK(direct.a.requestMoveAngle(direct.state, direct.identity, proof, move, settings, nullptr,
                                            direct.one.coordinates, direct.one.witness, direct.moveOptions(),
                                            deadline, direct.now));
            CHECK(axis.prepareMoveAngle(move, deadline, selected.now));
        }
    }
    compareThroughTerminal(direct, selected, axis, op, direct.a.moveAction(), selected.a.moveAction());
}

void enableOrReleaseParity(bool enable) {
    MoveRig::Rig direct, selected;
    // Fresh reports and matching synthetic identity for both native and common entry points.
    for (auto* r : {&direct, &selected}) {
        r->drive.followEnable = enable;
        r->drive.followRelease = !enable;
        r->open();
        r->readIdentity();
        r->readState(r->state, MoveRig::ENABLE_MASK);
    }
    L::ActionOptions limits;
    limits.service = MoveRig::reads();
    limits.observationIntervalUs = 1000;
    limits.maximumAgeUs = (MoveRig::QUEUE + MoveRig::RESPONSE) * 9;
    limits.commandIntervalUs = L::ENABLE_WORD_INTERVAL_US;
    O::LichuanAxisInputs inputs;
    inputs.state = &selected.state;
    inputs.identity = &selected.identity;
    inputs.actionOptions = &limits;
    O::LichuanAxisProfile profile(selected.a, inputs);
    M::AxisSession axis(profile);
    const uint64_t deadline = direct.now + MoveRig::LEAD;
    if (enable) {
        L::EnableEvidence proof;
        proof.gate = L::EnableGate::ATTENDED_EXPERIMENT;
        proof.trial = 1;
        proof.start = L::EnableStart::NO_MOTION_WRITE_RECORDED;
        proof.powerUpShaft = L::ShaftObservation::FREE;
        proof.reviewed = true;
        proof.reviewedStatusword = MoveRig::IDLE_STATUS;
        proof.reviewedPositionTarget = 5000;
        proof.reviewedVelocityTarget = 120;
        proof.expiresUs = direct.now + 1000000;
        proof.reservation = direct.reservation();
        proof.operation = direct.a.nextOperation();
        CHECK(direct.a.requestEnable(direct.state, direct.identity, proof, limits, deadline, direct.now));
        proof.reservation = selected.reservation();
        proof.operation = selected.a.nextOperation();
        inputs.enable = &proof;
        CHECK(axis.prepareEnable(deadline, selected.now));
        compareThroughTerminal(direct, selected, axis, Op::ENABLE, direct.a.enableAction(), selected.a.enableAction());
    } else {
        CHECK(direct.a.requestRelease(direct.state, direct.identity, nullptr, L::ReleaseExperiment(),
                                      limits, deadline, direct.now));
        CHECK(axis.prepareRelease(deadline, selected.now));
        compareThroughTerminal(direct, selected, axis, Op::RELEASE, direct.a.clearAction(), selected.a.clearAction());
    }
}

void velocityParity(L::StopKind stop) {
    VelocityRig::Rig direct, selected;
    direct.ready();
    selected.ready();
    const auto proof = VelocityRig::evidence(false, stop);
    const auto policy = selected.velocityOptions(VelocityRig::options(stop));
    const auto setup = VelocityRig::profile();
    const auto run = VelocityRig::request();
    O::LichuanAxisInputs inputs;
    inputs.state = &selected.state;
    inputs.identity = &selected.identity;
    inputs.axis = &selected.axis;
    inputs.velocity = &proof;
    inputs.velocityOptions = &policy;
    inputs.velocityProfile = &setup;
    O::LichuanAxisProfile profile(selected.session, inputs);
    M::AxisSession axis(profile);
    CHECK(direct.start(proof, run, VelocityRig::options(stop)));
    CHECK(axis.prepareVelocity(run, selected.now + VelocityRig::DEADLINE, selected.now));
    compareThroughTerminal(direct, selected, axis, Op::VELOCITY,
                           direct.session.velocityAction(), selected.session.velocityAction());
}

void velocityModeWriteRetiresDisplayBeforeReply() {
    VelocityRig::Rig rig;
    rig.drive.mode = 1;
    rig.ready();
    rig.serviceSession = false;
    L::ReadContext read;
    const auto options = VelocityRig::reads();
    O::LichuanAxisInputs inputs;
    inputs.readOptions = &options;
    inputs.readStorage = &read;
    inputs.maximumReadAgeUs = VelocityRig::DEADLINE;
    O::LichuanAxisProfile profile(rig.session, inputs);
    M::AxisSession axis(profile);
    CHECK(axis.prepareReadMode(rig.now + VelocityRig::DEADLINE, rig.now));
    for (unsigned i = 0; i < 16 && read.state == M::ReadState::ACTIVE; ++i) {
        rig.step();
        axis.service(rig.now);
    }
    M::AxisMode mode = M::AxisMode::UNKNOWN;
    CHECK(axis.getMode(mode) && mode == M::AxisMode::POSITION);
    rig.drive.muteIndex = 0x6060;
    CHECK(rig.start());
    axis.service(rig.now);
    CHECK(!axis.getMode(mode) && mode == M::AxisMode::POSITION);
    for (unsigned i = 0; i < 32 && rig.session.velocityActive(); ++i) {
        rig.step();
        axis.service(rig.now);
    }
    CHECK(rig.drive.mode == 3 && rig.writes(0x6060, 3) == 1);
    CHECK(rig.session.velocityAction().state == M::ActionState::FAILED && !axis.getMode(mode));
}

void stopParity(L::StopKind stop) {
    MoveRig::Rig direct, selected;
    direct.ready();
    selected.ready();
    MotorControlCANExample::StopPolicy policy;
    policy.options.service = MoveRig::reads();
    policy.options.observationIntervalUs = 1000;
    policy.options.maximumAgeUs = MoveRig::LEAD;
    policy.deadlineUs = policy.bestEffortDeadlineUs = direct.now + MoveRig::LEAD;
    O::LichuanAxisInputs inputs;
    inputs.stop = &policy;
    inputs.state = &selected.state;
    O::LichuanAxisProfile profile(selected.a, inputs);
    M::AxisSession axis(profile);
    const bool quick = stop == L::StopKind::QUICK_STOP;
    CHECK(direct.a.requestStop(stop, direct.state, policy, direct.now) == MotorControlCANExample::StopPath::CONFIRMED);
    CHECK(axis.prepareStop(quick ? M::AxisStopKind::QUICK_STOP : M::AxisStopKind::HALT,
                           policy.deadlineUs, selected.now));
    compareThroughTerminal(direct, selected, axis, quick ? Op::QUICK_STOP : Op::HALT,
                           direct.a.stopAction(stop), selected.a.stopAction(stop));
}
} // namespace

int main() {
    moveParity(Op::MOVE_ABSOLUTE);
    moveParity(Op::MOVE_RELATIVE);
    moveParity(Op::MOVE_ANGLE);
    triggerFailureParity(false);
    triggerFailureParity(true);
    enableOrReleaseParity(true);
    enableOrReleaseParity(false);
    velocityParity(L::StopKind::HALT);
    velocityParity(L::StopKind::QUICK_STOP);
    velocityModeWriteRetiresDisplayBeforeReply();
    stopParity(L::StopKind::HALT);
    stopParity(L::StopKind::QUICK_STOP);
}
