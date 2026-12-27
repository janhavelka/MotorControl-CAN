// SPDX-License-Identifier: MIT
// prepareMoveAbsolute through the real owner, the selected SDO engine and AxisSession, on the shared
// fake of support/MoveRig.h. Every word, status, monitor, mode, identity, target and feedback value
// is manufactured by that fake, and so are the acceptance and completion masks: 6041 bit 12 and bit
// 15 are documentary candidates whose behavior on any specimen is unmeasured, and MoveEvidence is
// opened here only to exercise the lifecycle. Nothing here shows that a drive accepts, moves or
// completes a target. Every scenario runs twice, the second time with heartbeat traffic delivered on
// every turn.
#include <cstdio>
#include <cstdlib>
#include <cstring>

static unsigned checks = 0;
static bool asyncTraffic = false;
static const char* scenario = "";
#define CHECK(condition)                                                                           \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(condition)) {                                                                        \
            std::fprintf(stderr, "%s:%d: %s [%s, async %d]\n", __FILE__, __LINE__, #condition,     \
                         scenario, int(asyncTraffic));                                             \
            std::abort();                                                                          \
        }                                                                                          \
    } while (false)
#include "support/MoveRig.h"
#include "support/MotionPdoRig.h"
#include "support/SoftLimitRig.h"
namespace {
using namespace MoveRig;

// 1. The whole sequence, literal bytes in literal order, and its retained history.
void golden() {
    scenario = "golden";
    Rig r;
    r.ready();
    const C::SdoCompletion predecessor = *r.a.latestControl();
    CHECK(r.request().isOk());
    CHECK(r.wire.sentCount == r.startFrame); // Preparation sends nothing.
    CHECK(r.a.moveActive() && r.a.busy() && !r.a.close());
    CHECK(moveOf(r).retryClass == M::RetryClass::MOTION_LIKE); // A motion start is M.
    r.finishMove();
    const L::MoveContext& c = moveOf(r);
    CHECK(c.state == M::ActionState::SUCCEEDED && c.outcome == M::ActionOutcome::OBSERVED);
    CHECK(c.retryClass == M::RetryClass::MOTION_LIKE);
    CHECK(c.completion == M::ActionCompletion::OBSERVED);
    CHECK(c.setup == M::ActionExecution::ACKNOWLEDGED && c.execution == M::ActionExecution::ACKNOWLEDGED);
    CHECK(c.rearm == M::ActionExecution::ACKNOWLEDGED && c.interruption == M::MoveInterruption::NONE);
    CHECK(!c.uncertain && c.effectsPossible && c.status.isOk());
    CHECK(c.displacement == M::MoveDisplacement::UNKNOWN && !c.displacementNative);
    unsigned i = r.startFrame;
    CHECK(downloadAt(r, i++, 0x607a, 4, uint32_t(TARGET)));
    const uint8_t target[8] = {0x23, 0x7a, 0x60, 0x00, 0xa8, 0x61, 0x00, 0x00};
    CHECK(frameIs(r, i - 1, target));
    CHECK(downloadAt(r, i++, 0x6081, 4, 120));
    CHECK(downloadAt(r, i++, 0x6083, 4, 100));
    CHECK(downloadAt(r, i++, 0x6084, 4, 200));
    const uint8_t trigger[8] = {0x2b, 0x40, 0x60, 0x00, 0x1f, 0x00, 0x00, 0x00};
    CHECK(frameIs(r, i++, trigger));
    CHECK(cycleAt(r, i)); // Cycle 1: accepted, completion absent.
    i += 7;
    CHECK(cycleAt(r, i)); // Cycle 2: completion reported.
    i += 7;
    const uint8_t rearm[8] = {0x2b, 0x40, 0x60, 0x00, 0x0f, 0x00, 0x00, 0x00};
    CHECK(frameIs(r, i++, rearm));
    CHECK(i == r.wire.sentCount);
    quiet(r);
    // Bit 4 was held from the trigger until the move was terminal: no 6040 between them.
    CHECK(wordsFrom(r, r.startFrame, 0x001f) == 1 && wordsFrom(r, r.startFrame, 0x000f) == 1);
    CHECK(!downloadsFrom(r, r.startFrame, 0x6060) && !downloadsFrom(r, r.startFrame, 0x6061));
    // History, each terminal under the move's one operation.
    CHECK(c.setupMask == 0xf && c.setupEvidenceMask == 0xf && c.triggerPresent && c.rearmPresent);
    for (unsigned k = 0; k < 4; ++k)
        CHECK(c.setupHistory[k].outcome == C::SdoOutcome::SUCCESS &&
              c.setupHistory[k].transfer.operation == c.operation);
    CHECK(c.trigger.transfer.data[0] == 0x1f && c.trigger.transfer.operation == c.operation);
    CHECK(c.rearmEvidence.transfer.data[0] == 0x0f && c.rearmEvidence.transfer.operation == c.operation);
    CHECK(c.setupHistory[3].completedUs <= c.trigger.admittedUs);
    CHECK(c.control.completedUs == predecessor.completedUs && c.control.transfer.data[0] == 0x0f);
    CHECK(c.observations == 2 && c.acceptance.present && c.acceptance.cycle == 1);
    CHECK(c.absence.present && c.absence.cycle == 1 && c.completed.present && c.completed.cycle == 2);
    CHECK(c.acceptance.earliestUs >= c.trigger.completedUs);
    CHECK(c.completed.statusword == (IDLE_STATUS | ACCEPT_BIT) && c.completed.position == TARGET);
    CHECK(c.admission.present && !c.admission.cycle && c.admission.statusword == IDLE_STATUS);
    CHECK(c.parameters.targetNative == TARGET && c.parameters.settings.positionSpeedRpm == 120);
    CHECK(c.speed.rateBasis == M::NativeRateBasis::MOTOR_TURNS && c.speed.rateTime == M::TimeUnit::MINUTE);
    CHECK(c.evidence.record == 19 && c.parameters.target.binding.configurationGeneration == 7);
    // The rearm acknowledgement is the latest word, and the last complete cycle stays readable.
    CHECK(r.a.latestControl() && r.a.latestControl()->transfer.data[0] == 0x0f);
    CHECK(r.a.moveObservation().state == M::ReadState::SUCCEEDED && !r.a.moveFenced());
    CHECK(r.a.moveObservation().startedUs == c.observationStartedUs);
    CHECK(r.a.close());
}

void sdoCompletionAfterAdmissionRouteWithdrawal() {
    scenario = "move completion falls back to SDO after the trigger";
    Rig r;
    r.ready();
    MotionPdoRig::install(r.services, r.current(), r.now, 1);
    auto idle = frame(0x181, 7);
    idle.data[4] = uint8_t(IDLE_STATUS);
    idle.data[5] = uint8_t(IDLE_STATUS >> 8);
    idle.data[6] = 1;
    r.later(idle);
    r.step();
    const auto& sample = r.a.decisionState(r.state, L::DECISION_STOP | L::DECISION_INPUTS, r.now, 0);
    const auto opts = r.one.limits.attach(options(), sample);
    CHECK(r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), LEAD, opts));
    const auto& move = moveOf(r);
    CHECK(move.admission.source == L::ReadSource::TPDO_DECISION);
    for (unsigned i = 0; i < 100 && !move.triggerPresent; ++i)
        r.step();
    CHECK(move.triggerPresent && move.trigger.protocolAcknowledged);
    CHECK(r.services.invalidatePdo(0, false, r.now));
    r.finishMove();
    CHECK(move.completed.present && move.completed.source == L::ReadSource::SDO);
    CHECK(move.state == M::ActionState::SUCCEEDED && move.rearm == M::ActionExecution::ACKNOWLEDGED);
    CHECK(wordsFrom(r, r.startFrame, 0x001f) == 1 && wordsFrom(r, r.startFrame, 0x000f) == 1);
}

// 2. The chain with the real gated enable: its acknowledged 000F is the move's predecessor.
void enableChain() {
    scenario = "enable chain";
    Rig r;
    r.drive.followEnable = true;
    r.open();
    r.readIdentity();
    L::ReadContext enableState;
    r.readState(enableState, ENABLE_MASK);
    L::EnableEvidence e;
    e.gate = L::EnableGate::ATTENDED_EXPERIMENT;
    e.trial = 1;
    e.start = L::EnableStart::NO_MOTION_WRITE_RECORDED;
    e.powerUpShaft = L::ShaftObservation::FREE;
    e.reviewed = true;
    e.reviewedStatusword = IDLE_STATUS;
    e.reviewedPositionTarget = 5000;
    e.reviewedVelocityTarget = 120;
    e.reservation = r.reservation();
    e.operation = r.a.nextOperation();
    e.expiresUs = r.now + 1000000;
    L::ActionOptions budgets;
    budgets.service = reads();
    budgets.observationIntervalUs = 1000;
    budgets.maximumAgeUs = uint64_t(QUEUE + uint64_t(RESPONSE)) * 9;
    budgets.commandIntervalUs = L::ENABLE_WORD_INTERVAL_US;
    CHECK(r.a.requestEnable(enableState, r.identity, e, budgets, r.now + LEAD, r.now).isOk());
    for (unsigned k = 0; k < 600 && r.a.enableActive(); ++k)
        r.step();
    CHECK(r.a.enableAction().state == M::ActionState::SUCCEEDED);
    CHECK(r.a.latestControl() && r.a.latestControl()->transfer.data[0] == 0x0f);
    r.readState(r.state);
    CHECK(r.request().isOk());
    r.finishMove();
    CHECK(moveOf(r).state == M::ActionState::SUCCEEDED);
    CHECK(moveOf(r).control.transfer.operation == r.a.enableAction().operation);
    CHECK(r.a.motionHistoryWritten()); // A later enable is refused by the session's own record.
}

// 3. Native endpoints, requested and quantized bounds, overflow and fractional error.
void targetsAndQuantization() {
    scenario = "targets";
    {
        Rig r;
        r.ready();
        CHECK(r.request(evidence(), moveRequest(-1000000)).isOk());
        r.finishMove();
        CHECK(moveOf(r).state == M::ActionState::SUCCEEDED);
        const uint8_t negative[8] = {0x23, 0x7a, 0x60, 0x00, 0xc0, 0xbd, 0xf0, 0xff};
        CHECK(frameIs(r, r.startFrame, negative));
    }
    {
        Rig r;
        r.ready();
        CHECK(r.request(evidence(), moveRequest(1000000)).isOk());
        r.finishMove();
        const uint8_t positive[8] = {0x23, 0x7a, 0x60, 0x00, 0x40, 0x42, 0x0f, 0x00};
        CHECK(frameIs(r, r.startFrame, positive));
    }
    Rig r;
    r.ready();
    const int64_t outside[] = {1000001, -1000001, INT64_MAX, INT64_MIN};
    for (int64_t value : outside) {
        const M::Status s = r.request(evidence(), moveRequest(value));
        CHECK(!s && s.detail >= int32_t(M::MoveError::PARAMETER_ERROR_BASE));
        refused(r, s, s.code, M::MoveError(s.detail));
    }
    // 1000000.5 rounds back to 1000000 under ties-to-even, but the request itself is outside.
    M::MoveRequest half = moveRequest();
    half.position.value = M::Rational(2000001, 2);
    half.position.rounding = M::Rounding::NEAREST;
    half.position.maximumQuantizationError = M::Rational(1, 2);
    const M::Status s = r.request(evidence(), half);
    CHECK(s.detail == int32_t(M::MoveError::PARAMETER_ERROR_BASE) + int32_t(L::PositionParameterError::RANGE));
    refused(r, s, M::Err::ILLEGAL_VALUE, M::MoveError(s.detail));
    // 999999.5 is inside and rounds to the even 1000000: the error is kept, quantized once.
    half.position.value = M::Rational(1999999, 2);
    CHECK(r.request(evidence(), half).isOk());
    const L::MoveContext& c = moveOf(r);
    CHECK(c.parameters.targetNative == 1000000);
    CHECK(c.parameters.target.quantization.errorNumerator == 1 &&
          c.parameters.target.quantization.errorDenominator == 2 &&
          !c.parameters.target.quantization.errorNegative);
    r.finishMove();
    CHECK(c.state == M::ActionState::SUCCEEDED);
    // A motor-frame third of a turn at 3200 steps per turn: 1066 2/3, nearest 1067, error +1/3.
    Rig m;
    m.ready();
    M::AxisConfig axis = axisConfig();
    axis.originKnown = true;
    axis.originSource = M::ScaleSource::QUALIFIED;
    M::MoveRequest third = moveRequest();
    third.position.value = M::Rational(1, 3);
    third.position.unit = M::PositionUnit::TURNS;
    third.position.frame = M::CoordinateFrame::MOTOR;
    third.position.rounding = M::Rounding::NEAREST;
    third.position.maximumQuantizationError = M::Rational(1, 2);
    CHECK(m.request(evidence(), third, profile(), nullptr, axis).isOk());
    CHECK(moveOf(m).parameters.targetNative == 1067);
    CHECK(moveOf(m).parameters.target.quantization.errorNumerator == 1 &&
          moveOf(m).parameters.target.quantization.errorDenominator == 3);
    m.finishMove();
    CHECK(downloadAt(m, m.startFrame, 0x607a, 4, 1067));
}

// 4. Optional witness, zero distance (R-08) and the reference rules.
void referenceAndZero() {
    scenario = "reference";
    Rig r;
    r.ready();
    // An absolute zero with no witness is an ordinary target: displacement stays unknown.
    CHECK(r.request(evidence(), moveRequest(0)).isOk());
    CHECK(moveOf(r).displacement == M::MoveDisplacement::UNKNOWN);
    r.finishMove();
    CHECK(moveOf(r).state == M::ActionState::SUCCEEDED && downloadAt(r, r.startFrame, 0x607a, 4, 0));
    Rig z;
    z.ready();
    M::AxisReference w = witness(z, 0);
    refused(z, z.request(evidence(), moveRequest(0), profile(), &w), M::Err::ILLEGAL_VALUE,
            M::MoveError::ZERO_DISPLACEMENT);
    w = witness(z, TARGET);
    refused(z, z.request(evidence(), moveRequest(TARGET), profile(), &w), M::Err::ILLEGAL_VALUE,
            M::MoveError::ZERO_DISPLACEMENT);
    w = witness(z, 100);
    w.stationary = false;
    refused(z, z.request(evidence(), moveRequest(), profile(), &w), M::Err::INVALID_CONFIG,
            M::MoveError::REFERENCE);
    w = witness(z, 100);
    w.idle = false;
    refused(z, z.request(evidence(), moveRequest(), profile(), &w), M::Err::INVALID_CONFIG,
            M::MoveError::REFERENCE);
    w = witness(z, 100);
    w.basis = M::RelativeBasis::COMMANDED;
    refused(z, z.request(evidence(), moveRequest(), profile(), &w), M::Err::INVALID_CONFIG,
            M::MoveError::REFERENCE);
    // A stale or foreign witness: the axis rules keep their own detail beneath the base.
    w = witness(z, 100);
    w.observedUs = 0;
    w.maximumAgeUs = 1;
    M::Status s = z.request(evidence(), moveRequest(), profile(), &w);
    CHECK(s.detail == int32_t(M::MoveError::PARAMETER_ERROR_BASE) +
                          int32_t(L::PositionParameterError::AXIS_ERROR_BASE) +
                          int32_t(M::AxisError::STALE_REFERENCE));
    refused(z, s, s.code, M::MoveError(s.detail));
    w = witness(z, 100);
    ++w.referenceGeneration;
    s = z.request(evidence(), moveRequest(), profile(), &w);
    CHECK(!s && s.detail > int32_t(M::MoveError::PARAMETER_ERROR_BASE));
    refused(z, s, s.code, M::MoveError(s.detail));
    // A fresh idle stationary witness fixes the displacement.
    w = witness(z, 100);
    CHECK(z.request(evidence(), moveRequest(), profile(), &w).isOk());
    CHECK(moveOf(z).displacement == M::MoveDisplacement::KNOWN && moveOf(z).displacementNative == TARGET - 100);
    CHECK(moveOf(z).parameters.target.referenceUsed);
    z.finishMove();
    CHECK(moveOf(z).state == M::ActionState::SUCCEEDED);
}

// 5. The rate basis: 6081 is rpm, so only integer motor turns per minute may reach it.
void speedBasis() {
    scenario = "speed";
    Rig r;
    r.ready();
    // 1 load turn/min at 3200 steps per turn and gear 5, under the defaults COMMAND_INCREMENTS per
    // SECOND, is 267: inside 0..3000 and wrong by a large factor. Refused before any write.
    M::AxisConfig increments = axisConfig();
    increments.nativeRateBasis = M::NativeRateBasis::COMMAND_INCREMENTS;
    increments.nativeVelocityTime = M::TimeUnit::SECOND;
    M::MoveRequest load = moveRequest();
    load.speed.value = M::Rational(1);
    load.speed.frame = M::CoordinateFrame::LOAD;
    load.speed.rounding = M::Rounding::NEAREST;
    load.speed.maximumQuantizationError = M::Rational(1, 2);
    M::PreparedVelocityTarget pinned;
    CHECK(M::prepareVelocityTarget(load.speed, increments, pinned) && pinned.effectiveNative == 267);
    refused(r, r.request(evidence(), load, profile(), nullptr, increments), M::Err::INVALID_CONFIG,
            M::MoveError::RATE_BASIS);
    M::AxisConfig perSecond = axisConfig();
    perSecond.nativeVelocityTime = M::TimeUnit::SECOND;
    M::MoveRequest native = moveRequest();
    native.speed.unit = M::VelocityUnit(M::PositionUnit::TURNS, M::TimeUnit::SECOND);
    refused(r, r.request(evidence(), native, profile(), nullptr, perSecond), M::Err::INVALID_CONFIG,
            M::MoveError::RATE_BASIS);
    M::AxisConfig floating = axisConfig();
    floating.velocityRepresentation = M::NativeRepresentation::BINARY32;
    refused(r, r.request(evidence(), moveRequest(), profile(), nullptr, floating),
            M::Err::INVALID_CONFIG, M::MoveError::RATE_BASIS);
    // Range: zero, negative, above 3000, and a request above 3000 that rounds back inside.
    const int64_t rpm[] = {0, -1, 3001};
    for (int64_t value : rpm)
        refused(r, r.request(evidence(), moveRequest(TARGET, value)), M::Err::ILLEGAL_VALUE,
                M::MoveError::RANGE);
    M::MoveRequest above = moveRequest();
    above.speed.value = M::Rational(6001, 2);
    above.speed.rounding = M::Rounding::NEAREST;
    above.speed.maximumQuantizationError = M::Rational(1, 2);
    refused(r, r.request(evidence(), above), M::Err::ILLEGAL_VALUE, M::MoveError::RANGE);
    M::MoveRequest tiny = moveRequest();
    tiny.speed.value = M::Rational(1, 3);
    tiny.speed.rounding = M::Rounding::NEAREST;
    tiny.speed.maximumQuantizationError = M::Rational(1, 2);
    refused(r, r.request(evidence(), tiny), M::Err::ILLEGAL_VALUE, M::MoveError::RANGE);
    // The same load turn per minute under MOTOR_TURNS per MINUTE is 5 rpm.
    load.speed.rounding = M::Rounding::EXACT;
    CHECK(r.request(evidence(), load).isOk());
    CHECK(moveOf(r).speed.effectiveNative == 5 && moveOf(r).parameters.settings.positionSpeedRpm == 5);
    r.finishMove();
    CHECK(downloadAt(r, r.startFrame + 1, 0x6081, 4, 5));
    // 5/2 rpm rounds to 2 under ties-to-even, quantized once, error -1/2 rpm; 3000 itself is admitted.
    Rig h;
    h.ready();
    M::MoveRequest fraction = moveRequest();
    fraction.speed.value = M::Rational(5, 2);
    fraction.speed.rounding = M::Rounding::NEAREST;
    fraction.speed.maximumQuantizationError = M::Rational(1, 2);
    CHECK(h.request(evidence(), fraction).isOk());
    CHECK(moveOf(h).speed.effectiveNative == 2 && moveOf(h).speed.quantization.errorNegative &&
          moveOf(h).speed.quantization.errorNumerator == 1 && moveOf(h).speed.quantization.errorDenominator == 2);
    h.finishMove();
    Rig top;
    top.ready();
    CHECK(top.request(evidence(), moveRequest(TARGET, 3000)).isOk());
    top.finishMove();
    CHECK(downloadAt(top, top.startFrame + 1, 0x6081, 4, 3000));
}

// 6. Capability gate, firmware binding, budgets and the unsupported forms.
void gates() {
    scenario = "gates";
    Rig r;
    r.ready();
    refused(r, r.request(L::MoveEvidence()), M::Err::UNSUPPORTED, M::MoveError::CAPABILITY);
    // Prompt 57 identity policy: a product field (1000, 1018:01, 1018:02, 2000) that differs from the
    // record refuses before any TX, as does an identity read of another boot.
    L::MoveEvidence e;
    for (unsigned field = 0; field < 4; ++field) {
        e = evidence();
        if (field == 0)
            ++e.firmware.deviceType;
        else if (field == 1)
            ++e.firmware.vendorId;
        else if (field == 2)
            ++e.firmware.productCode;
        else
            ++e.firmware.modelCode;
        refused(r, r.request(e), M::Err::UNSUPPORTED, M::MoveError::CAPABILITY);
    }
    {
        const L::IdentityObservation kept = r.identity;
        ++r.identity.target.nodeGeneration;
        refused(r, r.request(evidence()), M::Err::UNSUPPORTED, M::MoveError::CAPABILITY);
        r.identity = kept;
    }
    // A firmware field (1009, 100A, 1018:03, 2001) that differs only flags the move: it runs, and its
    // context, the terminal result, keeps both tuples.
    for (unsigned field = 0; field < 4; ++field) {
        Rig f;
        f.ready();
        e = evidence();
        if (field == 0)
            e.firmware.hardwareVersion = uint16_t(HARDWARE + 1);
        else if (field == 1)
            e.firmware.softwareVersion = 0;
        else if (field == 2)
            ++e.firmware.revision;
        else
            e.firmware.firmwareCode = uint16_t(FIRMWARE + 1);
        CHECK(f.request(e).isOk());
        f.finishMove();
        const L::IdentityCheck& id = moveOf(f).identity;
        CHECK(moveOf(f).state == M::ActionState::SUCCEEDED);
        CHECK(id.outcome == L::IdentityOutcome::CONFIRMED && id.basis == L::IdentityBasis::MEASURED &&
              id.expectedMatch && !id.documentedMatch && id.firmwareUnqualified);
        CHECK(id.expected.hardwareVersion == e.firmware.hardwareVersion &&
              id.expected.softwareVersion == e.firmware.softwareVersion &&
              id.expected.revision == e.firmware.revision && id.expected.firmwareCode == e.firmware.firmwareCode);
        CHECK(id.observed.hardwareVersion == HARDWARE && id.observed.softwareVersion == SOFTWARE &&
              id.observed.revision == REVISION && id.observed.firmwareCode == FIRMWARE &&
              id.observed.modelCode == MODEL);
    }
    {
        Rig same; // The record's own firmware: confirmed and not flagged.
        same.ready();
        CHECK(same.request(evidence()).isOk());
        same.finishMove();
        CHECK(moveOf(same).identity.outcome == L::IdentityOutcome::CONFIRMED &&
              !moveOf(same).identity.firmwareUnqualified);
    }
    e = evidence();
    e.model = L::SettingsModel::OL86_C;
    refused(r, r.request(e), M::Err::UNSUPPORTED, M::MoveError::CAPABILITY);
    L::MoveProfile immediate = profile();
    immediate.immediateUpdate = true;
    refused(r, r.request(evidence(), moveRequest(), immediate), M::Err::UNSUPPORTED, M::MoveError::CAPABILITY);
    e = evidence();
    e.record = 0;
    refused(r, r.request(e), M::Err::INVALID_CONFIG, M::MoveError::ARGUMENT);
    e = evidence();
    e.rule = L::CompletionRule::NONE;
    refused(r, r.request(e), M::Err::INVALID_CONFIG, M::MoveError::ARGUMENT);
    e = evidence();
    e.completion.mask = 0;
    refused(r, r.request(e), M::Err::INVALID_CONFIG, M::MoveError::ARGUMENT);
    e = evidence();
    e.acceptance.value = 0x2000; // Outside its mask.
    refused(r, r.request(e), M::Err::INVALID_CONFIG, M::MoveError::ARGUMENT);
    e = evidence();
    e.acceptance.source = L::MoveSignalSource::NONE;
    refused(r, r.request(e), M::Err::INVALID_CONFIG, M::MoveError::ARGUMENT);
    r.readState(r.state); // Each refusal above let time pass; keep the admission read fresh.
    // Ramps: zero is a documentary value with no evidenced meaning, so a move refuses it.
    refused(r, r.request(evidence(), moveRequest(), profile(0, 200)), M::Err::ILLEGAL_VALUE, M::MoveError::RANGE);
    refused(r, r.request(evidence(), moveRequest(), profile(100, 0)), M::Err::ILLEGAL_VALUE, M::MoveError::RANGE);
    refused(r, r.request(evidence(), moveRequest(), profile(2001, 200)), M::Err::ILLEGAL_VALUE, M::MoveError::RANGE);
    // Relative and wrapped intents are not this call's.
    M::MoveRequest relative = moveRequest();
    relative.position.relative = true;
    refused(r, r.request(evidence(), relative), M::Err::INVALID_CONFIG, M::MoveError::ARGUMENT);
    M::MoveRequest wrapped = moveRequest();
    wrapped.position.wrapped = true;
    refused(r, r.request(evidence(), wrapped), M::Err::INVALID_CONFIG, M::MoveError::ARGUMENT);
    // Budgets: a deadline that cannot cover the schedule, an inclusive age cap below a worst-case cycle, other widths.
    const uint64_t schedule = L::MOVE_SERVICE_STEPS * (uint64_t(QUEUE) + RESPONSE);
    refused(r, r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), schedule),
            M::Err::INVALID_CONFIG, M::MoveError::TIME);
    L::MoveOptions o = options();
    o.maximumAgeUs = 7 * (uint64_t(QUEUE) + RESPONSE) - 1;
    {
        Rig recent;
        recent.ready();
        CHECK(recent.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), LEAD, o));
    }
    o = options();
    o.service.identityWidths = L::IdentityWidths::MEASURED_U8;
    refused(r, r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), LEAD, o),
            M::Err::INVALID_CONFIG, M::MoveError::ARGUMENT);
    o = options();
    o.service.countWidths = L::CountWidths::MEASURED_U16;
    refused(r, r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), LEAD, o),
            M::Err::INVALID_CONFIG, M::MoveError::ARGUMENT);
    o = options();
    o.observationIntervalUs = 0;
    refused(r, r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), LEAD, o),
            M::Err::INVALID_CONFIG, M::MoveError::ARGUMENT);
    r.readState(r.state);
    // An axis of another binding, and a request prepared under an older configuration epoch.
    M::AxisConfig other = axisConfig();
    ++other.binding.logicalAxisId;
    refused(r, r.request(evidence(), moveRequest(), profile(), nullptr, other), M::Err::INVALID_CONFIG,
            M::MoveError::TARGET);
    M::MoveRequest old = moveRequest();
    --old.position.configurationGeneration;
    M::Status s = r.request(evidence(), old);
    CHECK(s.detail == int32_t(M::MoveError::PARAMETER_ERROR_BASE) +
                          int32_t(L::PositionParameterError::AXIS_ERROR_BASE) +
                          int32_t(M::AxisError::STALE_GENERATION));
    refused(r, s, s.code, M::MoveError(s.detail));
    old = moveRequest();
    --old.speed.configurationGeneration;
    s = r.request(evidence(), old);
    CHECK(s.detail == int32_t(M::MoveError::RATE_ERROR_BASE) + int32_t(M::AxisError::STALE_GENERATION));
    refused(r, s, s.code, M::MoveError(s.detail));
    r.readState(r.state);
    // Everything refused, then the same rig still moves: nothing above changed anything.
    CHECK(r.request().isOk());
    r.finishMove();
    CHECK(moveOf(r).state == M::ActionState::SUCCEEDED);
}

// 7. Drive-state and history prerequisites, each before any write.
void stateGates() {
    scenario = "state";
    struct Case {
        uint16_t status, monitor;
        uint8_t mode;
        M::MoveError detail;
    };
    const Case cases[] = {
        {IDLE_STATUS, 1, 3, M::MoveError::STATE},           // Mode 3 on an enabled drive (D-02).
        {IDLE_STATUS, 1, 0, M::MoveError::STATE},           // Mode 0, the specimens' power-up mode.
        {0x8033, 1, 1, M::MoveError::STATE},                // Low bits 011.
        {IDLE_STATUS, 0x11, 1, M::MoveError::STATE},        // Released.
        {IDLE_STATUS, 0x09, 1, M::MoveError::STATE},        // Alarm.
        {IDLE_STATUS, 0x05, 1, M::MoveError::STATE},        // Running.
        {IDLE_STATUS, 0x21, 1, M::MoveError::STATE},        // Positive soft limit.
        {IDLE_STATUS, 0x81, 1, M::MoveError::STATE},        // Undocumented bit 7.
        {IDLE_STATUS | ACCEPT_BIT, 1, 1, M::MoveError::ACCEPTANCE}, // Acceptance already reported.
    };
    for (const Case& k : cases) {
        Rig r;
        r.drive.status = k.status;
        r.drive.monitor = k.monitor;
        r.drive.mode = k.mode;
        r.ready();
        refused(r, r.request(), M::Err::INVALID_CONFIG, k.detail);
    }
    {   // A state read taken before the 000F does not follow it.
        Rig r;
        r.open();
        r.readIdentity();
        r.readState(r.state);
        r.writeThrough(0x6040, 2, 0x000f);
        refused(r, r.request(), M::Err::INVALID_CONFIG, M::MoveError::STATE);
    }
    {   // The latest word is a trigger: no 000F, so no move, and no 000F is sent to make one.
        Rig r;
        r.open();
        r.readIdentity();
        r.writeThrough(0x6040, 2, 0x001f);
        r.readState(r.state);
        refused(r, r.request(), M::Err::INVALID_CONFIG, M::MoveError::STATE);
        CHECK(!wordsFrom(r, 0, 0x000f));
    }
    {   // Any later download withdraws the word: the session has no latest controlword.
        Rig r;
        r.ready();
        r.writeThrough(0x6081, 4, 60);
        r.readState(r.state);
        refused(r, r.request(), M::Err::INVALID_CONFIG, M::MoveError::STATE);
    }
    {   // Busy and closed sessions refuse; the reservation must be usable.
        Rig r;
        r.ready();
        CHECK(r.request().isOk());
        const M::Status s = r.request();
        CHECK(!s && s.detail == int32_t(M::MoveError::STATE));
        r.finishMove();
        CHECK(r.a.close());
        const M::Status closed = r.request();
        CHECK(!closed && closed.detail == int32_t(M::MoveError::TARGET));
    }
}

// 8. Profile reuse and contradiction, and the packet 10 retirement hook.
void profileReuse() {
    scenario = "reuse";
    {   // Equal stored values: only 607A is written.
        Rig r;
        r.drive.speed = 120;
        r.drive.rampUp = 100;
        r.drive.rampDown = 200;
        static L::DriverContext stored;
        r.ready();
        r.readProfile(stored);
        r.readState(r.state);
        L::MoveProfile p = profile();
        p.setup = L::MoveSetup::REUSE_STORED;
        // A read the session would not retire on a move write cannot be reused (review F1).
        refused(r, r.request(evidence(), moveRequest(), p, nullptr, axisConfig(), LEAD, options(), &stored),
                M::Err::INVALID_CONFIG, M::MoveError::STATE);
        L::DriverContext* list[] = {&stored};
        CHECK(r.a.retainSettings(list, 1));
        L::MoveOptions capped = options();
        capped.maximumAgeUs = r.now - stored.read.values[0].provenance.earliestUs - 1;
        const M::Status stale = r.request(evidence(), moveRequest(), p, nullptr, axisConfig(), LEAD, capped, &stored);
        CHECK(!stale && stale.detail == int32_t(M::MoveError::STATE) && std::strstr(stale.msg, "maximumAgeUs"));
        CHECK(r.request(evidence(), moveRequest(), p, nullptr, axisConfig(), LEAD, options(), &stored).isOk());
        CHECK(moveOf(r).setupMask == 1);
        r.finishMove();
        CHECK(moveOf(r).state == M::ActionState::SUCCEEDED && moveOf(r).setup == M::ActionExecution::ACKNOWLEDGED);
        CHECK(downloadAt(r, r.startFrame, 0x607a, 4, uint32_t(TARGET)) && wordAt(r, r.startFrame + 1, 0x001f));
        CHECK(!downloadsFrom(r, r.startFrame, 0x6081) && !downloadsFrom(r, r.startFrame, 0x6083));
    }
    {   // One mismatch: only that one is written, in its place in the order.
        Rig r;
        r.drive.speed = 60;
        r.drive.rampUp = 100;
        r.drive.rampDown = 200;
        static L::DriverContext stored;
        r.ready();
        r.readProfile(stored);
        r.readState(r.state);
        L::DriverContext* list[] = {&stored};
        CHECK(r.a.retainSettings(list, 1));
        L::MoveProfile p = profile();
        p.setup = L::MoveSetup::REUSE_STORED;
        CHECK(r.request(evidence(), moveRequest(), p, nullptr, axisConfig(), LEAD, options(), &stored).isOk());
        CHECK(moveOf(r).setupMask == 3);
        r.finishMove();
        CHECK(downloadAt(r, r.startFrame + 1, 0x6081, 4, 120) && wordAt(r, r.startFrame + 2, 0x001f));
        // That 6081 write retired the read, so the same read cannot be reused for the next move.
        CHECK(stored.read.invalidated);
        r.readState(r.state);
        refused(r, r.request(evidence(), moveRequest(), p, nullptr, axisConfig(), LEAD, options(), &stored),
                M::Err::INVALID_CONFIG, M::MoveError::STATE);
    }
    {   // WRITE_ALL with the context retained: the move retires it, keeps its own target valid, and a
        // later reuse of that context is refused until a fresh read replaces it.
        Rig r;
        static L::DriverContext stored;
        r.ready();
        r.readProfile(stored);
        L::DriverContext* list[] = {&stored};
        CHECK(r.a.retainSettings(list, 1));
        r.readState(r.state);
        CHECK(r.request().isOk());
        r.finishMove();
        CHECK(moveOf(r).state == M::ActionState::SUCCEEDED);
        CHECK(stored.read.invalidated);
        L::DriverObservation observed;
        CHECK(!L::getDriver(stored, r.current(), r.now, LEAD, observed));
        CHECK(M::validatePreparedTarget(moveOf(r).parameters.target, axisConfig(), nullptr, r.now));
        CHECK(r.current().channel.binding.configurationGeneration == 7); // The epoch did not move.
        r.readState(r.state);
        L::MoveProfile p = profile();
        p.setup = L::MoveSetup::REUSE_STORED;
        refused(r, r.request(evidence(), moveRequest(), p, nullptr, axisConfig(), LEAD, options(), &stored),
                M::Err::INVALID_CONFIG, M::MoveError::STATE);
        // A later settings call needs a fresh read too.
        static L::DriverSettingsContext settings;
        L::DriverSettings values;
        values.positionSpeedRpm = 120;
        values.rampUpTimeMs = 100;
        values.rampDownTimeMs = 200;
        CHECK(!L::prepareDriverSettings(settings, r.reservation(), r.current(), stored, r.state,
                                        *r.a.latestControl(), values, r.a.nextOperation(), r.now,
                                        r.now + LEAD, reads(), options().maximumAgeUs));
        // Missing and stale stored reads are refused as well.
        refused(r, r.request(evidence(), moveRequest(), p), M::Err::INVALID_CONFIG, M::MoveError::STATE);
    }
    {   // A retained context of another axis: the hook refuses, so the download is cancelled unsent.
        Rig r;
        r.ready();
        static L::DriverContext foreign;
        L::ReadTarget elsewhere = r.current();
        elsewhere.channel = OwnerRig::route(2);
        CHECK(L::prepareDriverRead(foreign, elsewhere, 1, r.now, r.now + LEAD, reads(),
                                   L::DriverGroup::MOTION_PARAMETERS));
        L::DriverContext* list[] = {&foreign};
        CHECK(r.a.retainSettings(list, 1));
        CHECK(r.request().isOk());
        r.finishMove();
        const L::MoveContext& c = moveOf(r);
        CHECK(c.state == M::ActionState::FAILED && c.outcome == M::ActionOutcome::INVALIDATED);
        CHECK(c.setup == M::ActionExecution::NOT_TRANSMITTED && !c.effectsPossible);
        CHECK(r.wire.sentCount == r.startFrame); // 607A never left.
    }
}

// 9. New versus stale acceptance and completion, under each rule.
void staleReports() {
    scenario = "stale";
    {   // Completion never clears: under AFTER_ABSENCE the old bit never finishes the move.
        Rig r;
        r.drive.clearCompletion = false;
        r.drive.travelReads = 1000000;
        r.ready();
        CHECK(r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), 60000).isOk());
        r.finishMove();
        const L::MoveContext& c = moveOf(r);
        CHECK(c.state == M::ActionState::FAILED && c.outcome == M::ActionOutcome::DEADLINE);
        CHECK(c.completion == M::ActionCompletion::NOT_OBSERVED && c.execution == M::ActionExecution::ACKNOWLEDGED);
        CHECK(c.acceptance.present && !c.absence.present && c.observations >= 2 && c.uncertain);
        CHECK(!wordsFrom(r, r.startFrame, 0x000f) && r.a.moveFenced()); // Bit 4 stays held.
        CHECK(r.a.latestControl() && r.a.latestControl()->transfer.data[0] == 0x1f);
    }
    {   // The same reports under AFTER_ACCEPTANCE: a later cycle after acceptance qualifies.
        Rig r;
        r.drive.clearCompletion = false;
        r.drive.travelReads = 1000000;
        r.ready();
        CHECK(r.request(evidence(L::CompletionRule::AFTER_ACCEPTANCE)).isOk());
        r.finishMove();
        const L::MoveContext& c = moveOf(r);
        CHECK(c.state == M::ActionState::SUCCEEDED && c.acceptance.cycle == 1 && c.completed.cycle == 2);
    }
    {   // No acceptance: completion alone, even after absence, finishes nothing.
        Rig r;
        r.drive.acceptOnTrigger = false;
        r.drive.travelReads = 2;
        r.ready();
        CHECK(r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), 60000).isOk());
        r.finishMove();
        const L::MoveContext& c = moveOf(r);
        CHECK(c.outcome == M::ActionOutcome::STOPPED_SHORT &&
              c.completion == M::ActionCompletion::NOT_OBSERVED);
        CHECK(!c.acceptance.present && c.absence.present && r.a.moveFenced());
    }
    {   // An alarm reported mid-move ends the observation scope; its raw cycle is kept.
        Rig r;
        r.drive.travelReads = 5;
        r.ready();
        r.drive.alarmAtRead = r.drive.statusReads + 1; // Raised by cycle 1, reported by cycle 2.
        CHECK(r.request().isOk());
        r.finishMove();
        const L::MoveContext& c = moveOf(r);
        CHECK(c.outcome == M::ActionOutcome::OBSERVATION_SCOPE && (c.latest.monitor & L::MONITOR_ALARM));
        CHECK(c.uncertain && !wordsFrom(r, r.startFrame, 0x000f));
    }
}

void switchAndSoftLimitOutcomes() {
    scenario = "switch and drive limit outcomes";
    struct Case {
        uint16_t input, monitor, status;
        int32_t position;
        M::ActionOutcome outcome;
        bool staleCompletion;
    };
    const uint16_t accepted = uint16_t(0x0037 | ACCEPT_BIT);
    const Case cases[] = {
        {0, 0, accepted, TARGET - 1, M::ActionOutcome::STOPPED_SHORT, false},
        {1, 0, accepted, TARGET - 1, M::ActionOutcome::LIMIT_INPUT, false},
        {2, 0, accepted, TARGET - 1, M::ActionOutcome::STOP_INPUT, false},
        {0, L::MONITOR_POSITIVE_SOFT_LIMIT, accepted, TARGET - 1, M::ActionOutcome::SOFT_LIMIT, false},
        {0, L::MONITOR_NEGATIVE_SOFT_LIMIT, accepted, TARGET - 1, M::ActionOutcome::SOFT_LIMIT, false},
        {0, 0, uint16_t(accepted | COMPLETE_BIT), TARGET - 1, M::ActionOutcome::STOPPED_SHORT, true},
        {0, L::MONITOR_POSITION_COMPLETE, uint16_t(accepted | COMPLETE_BIT), TARGET,
         M::ActionOutcome::OBSERVED, false},
        {1, L::MONITOR_POSITION_COMPLETE, uint16_t(accepted | COMPLETE_BIT), TARGET,
         M::ActionOutcome::OBSERVED, false},
        {2, L::MONITOR_POSITION_COMPLETE, uint16_t(accepted | COMPLETE_BIT), TARGET,
         M::ActionOutcome::OBSERVED, false},
    };
    for (const Case& test : cases) {
        Rig r;
        r.ready();
        const uint16_t functions[7] = {2, 5};
        const M::InputWiring wiring[7] = {M::InputWiring::CONNECTED, M::InputWiring::CONNECTED};
        L::DriverContext inputConfiguration;
        CHECK(MotionLimitsRig::readDefaults(inputConfiguration, r.current(),
              L::DriverGroup::IO_INPUT_CONFIGURATION, r.state.startedUs, functions));
        MotionLimitsRig::Evidence limits;
        const auto policy = limits.attach(options(), r.state, &inputConfiguration, wiring);
        const Report reports[] = {
            {L::MONITOR_RUNNING, uint16_t(accepted | (test.staleCompletion ? COMPLETE_BIT : 0)),
             TARGET / 2, 120},
            {test.monitor, test.status, test.position, 0},
        };
        r.drive.script = reports;
        r.drive.scriptLength = 2;
        CHECK(r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), LEAD, policy));
        for (unsigned i = 0; i < 100 && !moveOf(r).latest.cycle; ++i)
            r.step();
        CHECK(moveOf(r).latest.cycle == 1 && (moveOf(r).latest.monitor & L::MONITOR_RUNNING));
        r.drive.logicalInputs = test.input;
        r.finishMove();
        const auto& result = moveOf(r);
        CHECK(result.outcome == test.outcome && result.latest.position == test.position &&
              result.latest.logicalInputs == test.input);
        if (test.outcome == M::ActionOutcome::OBSERVED) {
            CHECK(result.completion == M::ActionCompletion::OBSERVED && !result.needsStop);
            CHECK(wordsFrom(r, r.startFrame, 0x000f) == 1);
        } else {
            CHECK(result.completion == M::ActionCompletion::NOT_OBSERVED && result.needsStop);
            CHECK(!wordsFrom(r, r.startFrame, 0x000f));
        }
    }
}

void awayStartRequiresActualEvidence() {
    scenario = "held limit needs qualified actual direction";
    Rig r;
    r.drive.logicalInputs = 1;
    r.ready();
    const uint16_t functions[7] = {2};
    const M::InputWiring wiring[7] = {M::InputWiring::CONNECTED};
    L::DriverContext inputConfiguration;
    CHECK(MotionLimitsRig::readDefaults(inputConfiguration, r.current(),
          L::DriverGroup::IO_INPUT_CONFIGURATION, r.state.startedUs, functions));
    MotionLimitsRig::Evidence facts;
    const auto policy = facts.attach(options(), r.state, &inputConfiguration, wiring);
    L::LimitDirection direction;
    direction.target = r.current();
    direction.positiveToward = 1;
    direction.awayStartQualified = true;
    facts.options.direction = &direction;
    auto axis = axisConfig();
    M::AxisReference known = witness(r, TARGET + 1);
    M::AxisReference assumed = known;
    assumed.source = M::ScaleSource::ASSUMED;
    L::MoveContext output;
    const auto validate = [&](const M::AxisReference* reference) {
        return L::validateMoveAbsolute(output, r.reservation(), r.current(), r.state,
                                       *r.a.latestControl(), r.identity, evidence(), moveRequest(),
                                       profile(), nullptr, axis, reference, r.a.nextOperation(),
                                       r.now, r.now + LEAD, policy);
    };
    const unsigned sent = r.wire.sentCount;
    CHECK(!validate(nullptr) && !validate(&assumed));
    CHECK(validate(&known));
    known.nativePosition = TARGET - 1;
    CHECK(!validate(&known));
    CHECK(r.wire.sentCount == sent);
}

// The same positive absolute target can be on either side of the current position.
void heldLimitAtMoveAdmission() {
    scenario = "held limit at public move admission";
    for (unsigned input = 1; input <= 2; ++input) {
        Rig r;
        const int away = input == 1 ? 1 : -1;
        r.drive.position = TARGET - away;
        r.drive.logicalInputs = uint16_t(1u << input);
        r.ready();
        const uint16_t functions[7] = {0, 2, 3};
        M::InputWiring wiring[7] = {M::InputWiring::UNKNOWN, M::InputWiring::CONNECTED,
                                    M::InputWiring::CONNECTED};
        L::DriverContext configuration;
        CHECK(MotionLimitsRig::readDefaults(configuration, r.current(),
              L::DriverGroup::IO_INPUT_CONFIGURATION, r.state.startedUs, functions));
        MotionLimitsRig::Evidence facts;
        const auto policy = facts.attach(options(), r.state, &configuration, wiring);
        L::LimitDirection direction;
        direction.target = r.current();
        direction.positiveToward = -1; // Synthetic reversed sign map.
        direction.awayStartQualified = true;
        facts.options.direction = &direction;
        const auto actual = witness(r, r.drive.position);
        const auto toward = witness(r, TARGET + away);
        const auto submit = [&](const M::AxisReference* reference) {
            return r.request(evidence(), moveRequest(), profile(), reference, axisConfig(), LEAD, policy);
        };
        const auto blocked = [&](const M::AxisReference* reference) {
            const M::Status s = submit(reference);
            CHECK(!s && s.detail == int32_t(M::ReadError::VALUE));
            CHECK(std::strstr(s.msg, input == 1 ? "DI1" : "DI2"));
        };
        const unsigned sent = r.wire.sentCount;
        const uint32_t next = r.a.nextOperation();
        blocked(nullptr);
        auto assumed = actual;
        assumed.source = M::ScaleSource::ASSUMED;
        blocked(&assumed);
        auto readback = actual;
        readback.source = M::ScaleSource::READBACK;
        blocked(&readback);
        auto commanded = actual;
        commanded.basis = M::RelativeBasis::COMMANDED;
        const auto status = submit(&commanded);
        CHECK(!status && status.detail == int32_t(M::MoveError::REFERENCE));
        blocked(&toward);
        direction.awayStartQualified = false;
        blocked(&actual);
        direction.awayStartQualified = true;
        ++direction.target.nodeGeneration;
        blocked(&actual);
        direction.target = r.current();
        direction.positiveToward = 0;
        blocked(&actual);
        direction.positiveToward = -1;
        wiring[input] = M::InputWiring::UNKNOWN;
        facts.capture(r.state, &configuration, wiring);
        blocked(&actual);
        quiet(r, 2);
        CHECK(!r.a.busy() && r.a.nextOperation() == next && r.wire.sentCount == sent);
        wiring[input] = M::InputWiring::CONNECTED;
        facts.capture(r.state, &configuration, wiring);
        CHECK(submit(&actual));
        CHECK(moveOf(r).displacement == M::MoveDisplacement::KNOWN &&
              moveOf(r).displacementNative == away);
        CHECK(moveOf(r).inputAdmission.startBlockedInputs == (input == 1 ? 4 : 2));
        r.drive.logicalInputs = 0;
        r.finishMove();
        CHECK(moveOf(r).state == M::ActionState::SUCCEEDED);
        CHECK(downloadAt(r, sent, 0x607a, 4, TARGET) && wordsFrom(r, sent, 0x001f) == 1);
    }
}

void stopInputsOverrideMoveGuard() {
    scenario = "held stop still blocks an unguarded move";
    for (unsigned input = 5; input <= 6; ++input) {
        Rig r;
        r.drive.logicalInputs = uint16_t(1u << input);
        r.ready();
        const uint16_t functions[7] = {0, 0, 0, 0, 0, 5, 6};
        M::InputWiring wiring[7] = {};
        wiring[5] = wiring[6] = M::InputWiring::CONNECTED;
        L::DriverContext configuration;
        CHECK(MotionLimitsRig::readDefaults(configuration, r.current(),
              L::DriverGroup::IO_INPUT_CONFIGURATION, r.state.startedUs, functions));
        MotionLimitsRig::Evidence facts;
        const auto policy = facts.attach(options(), r.state, &configuration, wiring);
        const unsigned sent = r.wire.sentCount;
        for (unsigned guard = 0; guard <= 1; ++guard) {
            facts.options.inputGuard = guard != 0;
            const auto s = r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), LEAD, policy);
            CHECK(!s && s.detail == int32_t(M::ReadError::VALUE));
            CHECK(std::strstr(s.msg, input == 5 ? "DI5" : "DI6"));
        }
        quiet(r, 2);
        CHECK(!r.a.busy() && r.wire.sentCount == sent);
    }
}

void staleLimitsAfterBoot() {
    scenario = "stale limits after boot and explicit fresh move";
    Rig r;
    r.ready();
    MotionLimitsRig::Evidence prior;
    prior.capture(r.state);
    CHECK(r.a.close());
    const unsigned marker = r.wire.sentCount;
    r.later(frame(0x701, 1));
    quiet(r, 2);
    CHECK(r.current().nodeGeneration == prior.inputs.assignment.target.nodeGeneration + 1);
    CHECK(r.services.unresolved(0) && r.owner.reacceptReuse(r.current().channel.binding, r.now));
    r.steps(3);
    CHECK(!r.services.unresolved(0) && r.wire.sentCount == marker + 1);
    CHECK(OwnerRig::isMarkerRead(r.wire.sent[marker], 0x601));
    r.ready(); // Independent fixture setup includes an explicit new 000F.
    CHECK(wordsFrom(r, marker, 0x000f) == 1);
    CHECK(!downloadsFrom(r, marker, 0x607a) && !wordsFrom(r, marker, 0x001f));
    const unsigned sent = r.wire.sentCount;
    const auto next = r.a.nextOperation();
    CHECK(r.now - prior.inputs.assignment.window.earliestUs <= options().maximumAgeUs);
    const auto request = [&](const L::MotionLimitOptions& limits, int target) {
        auto policy = options();
        policy.limits = &limits;
        return r.request(evidence(), moveRequest(target), profile(), nullptr, axisConfig(), LEAD, policy);
    };
    const auto stale = request(prior.options, TARGET);
    CHECK(!stale && stale.detail == int32_t(M::ReadError::TARGET));
    MotionLimitsRig::Evidence fresh;
    fresh.capture(r.state);
    auto mixed = fresh.options;
    mixed.softLimits = &prior.softLimits;
    const auto partial = request(mixed, TARGET);
    CHECK(!partial && partial.detail == int32_t(M::ReadError::STATE));
    quiet(r, 4);
    CHECK(!r.a.busy() && r.a.nextOperation() == next && r.wire.sentCount == sent);
    CHECK(request(fresh.options, TARGET + 1));
    r.finishMove();
    CHECK(moveOf(r).state == M::ActionState::SUCCEEDED && r.wire.sentCount == sent + 20);
    CHECK(downloadAt(r, sent, 0x607a, 4, TARGET + 1));
    CHECK(downloadsFrom(r, sent, 0x607a) == 1 && wordsFrom(r, sent, 0x001f) == 1);
}

// 10. Each phase interrupted by cancel, fault, deadline, reboot and a stop.
enum class Phase { PARAMETERS, TRIGGER, OBSERVING, WAITING, REARM };
enum class Cut { CANCEL, FAULT, DEADLINE, REBOOT, STOP };
bool atPhase(const L::MoveContext& c, Phase p) {
    switch (p) {
    case Phase::PARAMETERS:
        return c.phase == L::MovePhase::PARAMETERS && c.setupEvidenceMask == 1 && c.transmissionNoted;
    case Phase::TRIGGER:
        return c.phase == L::MovePhase::TRIGGER && c.transmissionNoted;
    case Phase::OBSERVING:
        return c.phase == L::MovePhase::OBSERVING && c.observations == 0;
    case Phase::WAITING:
        return c.phase == L::MovePhase::WAITING && c.observations == 1;
    default:
        return c.phase == L::MovePhase::REARM && c.transmissionNoted;
    }
}
void interruptions() {
    const Phase phases[] = {Phase::PARAMETERS, Phase::TRIGGER, Phase::OBSERVING, Phase::WAITING, Phase::REARM};
    const Cut cuts[] = {Cut::CANCEL, Cut::FAULT, Cut::DEADLINE, Cut::REBOOT, Cut::STOP};
    for (Phase phase : phases)
        for (Cut cut : cuts) {
            scenario = "interruption";
            Rig r;
            r.drive.travelReads = 1;
            r.ready();
            L::MoveOptions o = options();
            o.observationIntervalUs = 4000; // Long enough to stand in WAITING.
            CHECK(r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), LEAD, o).isOk());
            for (unsigned k = 0; k < 400 && r.a.moveActive() && !atPhase(moveOf(r), phase); ++k)
                r.step();
            CHECK(r.a.moveActive() && atPhase(moveOf(r), phase));
            const unsigned at = r.wire.sentCount;
            E::StopPath path = E::StopPath::NONE;
            switch (cut) {
            case Cut::CANCEL:
                CHECK(r.a.cancelMove(r.now));
                break;
            case Cut::FAULT:
                CHECK(r.a.cancelMove(r.now, M::MoveInterruption::DRIVE_FAULT));
                break;
            case Cut::DEADLINE:
                r.turn(moveOf(r).deadlineUs);
                break;
            case Cut::REBOOT:
                r.later(frame(0x701, 1));
                break;
            case Cut::STOP: {
                E::StopPolicy policy;
                policy.options.service = reads();
                policy.options.observationIntervalUs = 1000;
                policy.options.maximumAgeUs = uint64_t(QUEUE + uint64_t(RESPONSE)) * 9;
                policy.deadlineUs = r.now + 200000;
                policy.bestEffortDeadlineUs = r.now + 300000;
                const L::StopKind selected = r.a.latestControl() ? L::StopKind::HALT : L::StopKind::QUICK_STOP;
                path = r.a.requestStop(selected, r.a.moveObservation(), policy, r.now);
                CHECK(path != E::StopPath::NONE);
                break;
            }
            }
            r.finishMove();
            for (unsigned k = 0; k < 400 && r.a.busy(); ++k)
                r.step();
            const L::MoveContext& c = moveOf(r);
            CHECK(c.state == M::ActionState::FAILED);
            const M::ActionOutcome expected = cut == Cut::FAULT      ? M::ActionOutcome::DRIVE_FAULT
                                              : cut == Cut::DEADLINE ? M::ActionOutcome::DEADLINE
                                              : cut == Cut::REBOOT   ? M::ActionOutcome::INVALIDATED
                                                                     : M::ActionOutcome::CANCELLED;
            CHECK(c.outcome == expected);
            if (cut == Cut::STOP)
                CHECK(c.interruption == M::MoveInterruption::STOP);
            // Nothing replayed: at most the one trigger, and no rearm after the cut unless that rearm
            // was itself the download already admitted.
            const unsigned triggers = wordsFrom(r, r.startFrame, 0x001f);
            CHECK(triggers <= 1 && (phase == Phase::PARAMETERS ? !triggers : true));
            CHECK(triggers == 1 || phase == Phase::PARAMETERS || phase == Phase::TRIGGER);
            CHECK(wordsFrom(r, at, 0x000f) <= (phase == Phase::REARM ? 1u : 0u));
            CHECK(c.rearmPresent == (phase == Phase::REARM));
            CHECK(c.completion == (phase == Phase::REARM ? M::ActionCompletion::OBSERVED
                                                         : M::ActionCompletion::NOT_OBSERVED));
            const bool mayMove = c.execution == M::ActionExecution::ACKNOWLEDGED ||
                                 c.execution == M::ActionExecution::UNKNOWN;
            CHECK(mayMove == (triggers == 1));
            // The move's record keeps its uncertainty; a checked stop after it clears the fence (2026-11-17).
            const bool checkedStop = ((r.a.stopAction(L::StopKind::HALT).state == M::ActionState::SUCCEEDED &&
                                       r.a.stopAction(L::StopKind::HALT).completion == M::ActionCompletion::OBSERVED) ||
                                      (r.a.stopAction(L::StopKind::QUICK_STOP).state == M::ActionState::SUCCEEDED &&
                                       r.a.stopAction(L::StopKind::QUICK_STOP).completion == M::ActionCompletion::OBSERVED));
            if (mayMove && c.completion != M::ActionCompletion::OBSERVED)
                CHECK(c.uncertain && r.a.moveFenced() == !checkedStop);
            else
                CHECK(!r.a.moveFenced());
            if (phase == Phase::PARAMETERS)
                CHECK(!c.triggerPresent && c.execution == M::ActionExecution::NOT_TRANSMITTED);
            if (cut == Cut::STOP) {
                // A stop never writes 000F first. From the held trigger with a complete cycle after it,
                // the stop is sequenced, and its predecessor is that word.
                const L::ActionContext& s = r.a.stopAction(L::StopKind::HALT);
                if (phase == Phase::WAITING) {
                    CHECK(path == E::StopPath::CONFIRMED);
                    CHECK(s.predecessorWord == 0x001f && !s.predecessorDocumented);
                    CHECK(s.predecessorBasis == L::PredecessorBasis::PROJECT_DECISION);
                    CHECK(wordsFrom(r, at, 0x010f) == 1 && !wordsFrom(r, at, 0x000b));
                    CHECK(s.state == M::ActionState::SUCCEEDED);
                } else {
                    CHECK(path == E::StopPath::BEST_EFFORT || path == E::StopPath::FINISHED ||
                          path == E::StopPath::HELD || path == E::StopPath::CONFIRMED || path == E::StopPath::ACQUIRING);
                }
            }
            const unsigned sent = r.wire.sentCount;
            r.steps(20);
            CHECK(r.wire.sentCount == sent);
        }
}

// 11a. Prompt 55: an unconfirmed trigger is never offered again. From the turn the 001F reaches the
// wire, nextMove itself yields no work for it: while its reply is awaited, and after the response
// timeout has ended the move uncertain. Exactly one trigger is ever sent.
void unconfirmedTriggerNotOffered() {
    scenario = "unconfirmed trigger";
    Rig r;
    r.drive.silentIndex = 0x6040;
    r.drive.silentWord = 0x001f;
    r.ready();
    CHECK(r.request().isOk());
    const L::MoveContext& c = moveOf(r);
    CHECK(c.retryClass == M::RetryClass::MOTION_LIKE);
    const unsigned first = r.startFrame;
    const auto nothingOffered = [&] {
        L::PreparedMove work;
        CHECK(L::nextMove(c, r.a.moveObservation(), c.reservation, c.reservation.target, r.now,
                          work));
        CHECK(!work.ready && !work.observe);
    };
    unsigned awaited = 0;
    for (unsigned i = 0; i < 2000 && (r.a.moveActive() || r.a.busy()); ++i) {
        r.step();
        if (!wordsFrom(r, first, 0x001f))
            continue;
        nothingOffered();
        awaited += c.state == M::ActionState::ACTIVE;
    }
    CHECK(awaited > 1); // Asked repeatedly while the trigger's reply was awaited.
    CHECK(c.state == M::ActionState::FAILED && c.outcome == M::ActionOutcome::SERVICE_TIMEOUT);
    CHECK(c.execution == M::ActionExecution::UNKNOWN && c.uncertain);
    CHECK(c.retryClass == M::RetryClass::MOTION_LIKE);
    for (unsigned i = 0; i < 20; ++i) {
        r.step();
        nothingOffered();
    }
    CHECK(wordsFrom(r, first, 0x001f) == 1 && !wordsFrom(r, first, 0x005f));
}

// 11. A trigger whose reply is lost: unknown, fenced, and a stop after it stays unqualified. The
// route stays unresolved under SdoReusePolicy::NONE; lostTriggerResync runs the default policy.
void lostTrigger() {
    for (unsigned lateBeforeReport = 0; lateBeforeReport < 2; ++lateBeforeReport) {
        scenario = "lost trigger";
        Rig r;
        r.keepQuarantine();
        r.drive.silentIndex = 0x6040;
        r.drive.silentWord = 0x001f;
        r.ready();
        CHECK(r.request().isOk());
        r.finishMove();
        const L::MoveContext& c = moveOf(r);
        CHECK(c.state == M::ActionState::FAILED && c.outcome == M::ActionOutcome::SERVICE_TIMEOUT);
        CHECK(c.execution == M::ActionExecution::UNKNOWN && c.trigger.transmissionPossible);
        CHECK(c.uncertain && c.effectsPossible && r.a.moveFenced() && !r.a.latestControl());
        CHECK(c.trigger.clientAbortQueued && !c.trigger.abortValid);
        const unsigned first = r.startFrame; // request() below moves startFrame.
        CHECK(wordsFrom(r, first, 0x001f) == 1);
        // The timeout's one cleanup abort names the trigger's object and is no word; no marker
        // read follows under NONE.
        CHECK(abortsFrom(r, first, 0x6040) == 1 && onlyTimeoutAborts(r, first) == 1);
        CHECK(r.owner.stats().markers == 0);
        // New motion stays fenced, whatever is supplied.
        const M::Status again = r.request();
        CHECK(!again && (again.detail == int32_t(M::MoveError::TARGET) || again.detail == int32_t(M::MoveError::STATE)));
        CHECK(r.services.unresolved(0));
        const Saved<L::MoveContext> move(c);
        // Only the best-effort stop remains, and an identical late reply cannot qualify it.
        E::StopPolicy policy;
        policy.options.service = reads();
        policy.options.observationIntervalUs = 1000;
        policy.options.maximumAgeUs = uint64_t(QUEUE + uint64_t(RESPONSE)) * 9;
        policy.deadlineUs = r.now + 20000;
        policy.bestEffortDeadlineUs = r.now + 40000;
        static L::ReadContext none;
        r.wire.autoReport = !lateBeforeReport;
        const unsigned stopFrame = r.wire.sentCount;
        const E::StopPath path = r.a.requestStop(L::StopKind::QUICK_STOP, none, policy, r.now);
        CHECK(path == E::StopPath::BEST_EFFORT || path == E::StopPath::HELD);
        M::Frame late = frame(0x581, 8);
        const uint8_t reply[8] = {0x60, 0x40, 0x60, 0x00, 0, 0, 0, 0};
        std::memcpy(late.data, reply, sizeof reply);
        if (lateBeforeReport) {
            r.step();
            CHECK(wordAt(r, stopFrame, 0x000b) && r.wire.sentCount == stopFrame + 1);
            r.later(late);
            r.step();
            CHECK(r.a.stopActive() && r.a.bestEffort().execution == M::ActionExecution::UNKNOWN);
            CHECK(r.services.unresolved(0));
            move.unchanged(c);
            r.wire.report(stopFrame);
        }
        for (unsigned k = 0; k < 200 && r.a.stopActive(); ++k)
            r.step();
        CHECK(r.a.bestEffort().state == M::ActionState::FAILED);
        CHECK(r.a.bestEffort().outcome == M::ActionOutcome::STOP_SENT_UNCONFIRMED);
        CHECK(r.a.bestEffort().execution == M::ActionExecution::UNKNOWN);
        CHECK(wordsFrom(r, stopFrame, 0x000b) == 1 && !wordsFrom(r, stopFrame, 0x010f));
        move.unchanged(c);
        const Saved<L::BestEffortStop> stop(r.a.bestEffort());
        r.later(late);
        r.steps(10);
        move.unchanged(c);
        stop.unchanged(r.a.bestEffort());
        CHECK(wordsFrom(r, first, 0x001f) == 1);
        CHECK(!r.request());
        // Controller recovery retires adapter work, not the historical motion or its wire ambiguity.
        O::RecoveryId recovery;
        CHECK(r.owner.recover(r.now, r.now + 20000, recovery));
        r.step();
        CHECK(r.owner.recoveryResult(recovery) &&
              r.owner.recoveryResult(recovery)->outcome == O::RecoveryOutcome::RETIRED);
        move.unchanged(c);
        stop.unchanged(r.a.bestEffort());
        CHECK(r.services.unresolved(0) && r.a.moveFenced());
        CHECK(!r.request());
        quiet(r);
        // Still the trigger's one abort: the best-effort stop sends exactly its own frame (DEC-2).
        CHECK(r.drive.clientAborts == 1 && abortsFrom(r, first, 0x6040) == 1);
        CHECK(onlyTimeoutAborts(r, first) == 1 && r.owner.stats().markers == 0);
    }
}

// 11b. Prompt 55, the owner's default reuse policy (ACCEPTED_RISK_WITH_MARKER) after the lost
// trigger of 11: one cleanup abort naming 6040, then, once it is locally retired, one marker read of
// 1000:00 that this fake answers. The route reopens and invalidates the move's reservation; the move
// keeps its unknown execution and uncertainty, stays fenced, and its trigger is never sent again.
void lostTriggerResync() {
    scenario = "lost trigger resync";
    Rig r;
    O::SdoReuse reuse;
    CHECK(r.owner.sdoReuse(target().channel.binding, reuse));
    CHECK(reuse.policy == O::SdoReusePolicy::ACCEPTED_RISK_WITH_MARKER); // Nothing set: the default.
    r.drive.silentIndex = 0x6040;
    r.drive.silentWord = 0x001f;
    r.ready();
    CHECK(r.request().isOk());
    const O::SequenceId reservation = r.a.sequence();
    r.finishMove();
    const L::MoveContext& c = moveOf(r);
    const unsigned first = r.startFrame;
    // The timeout ends the move exactly as in 11; the abort goes out in the same turn.
    CHECK(c.state == M::ActionState::FAILED && c.outcome == M::ActionOutcome::SERVICE_TIMEOUT);
    CHECK(c.execution == M::ActionExecution::UNKNOWN && c.trigger.transmissionPossible);
    CHECK(c.uncertain && c.effectsPossible && r.a.moveFenced() && !r.a.latestControl());
    CHECK(c.trigger.clientAbortQueued && !c.trigger.abortValid);
    CHECK(wordAt(r, r.wire.sentCount - 2, 0x001f) && r.wire.sentCount - 2 >= first);
    CHECK(OwnerRig::isTimeoutAbort(r.wire.sent[r.wire.sentCount - 1], 0x601, 0x6040));
    CHECK(r.services.unresolved(0) && r.owner.stats().markers == 0);
    const unsigned abortFrame = r.wire.sentCount - 1;
    const Saved<L::MoveContext> move(c);
    r.step(); // The fake takes the abort without a reply; the abort's TX report retires it.
    r.step(); // The resync step: one marker read of 1000:00, answered by the fake.
    r.step();
    CHECK(r.wire.sentCount == abortFrame + 2 && r.drive.clientAborts == 1);
    CHECK(OwnerRig::isMarkerRead(r.wire.sent[abortFrame + 1], 0x601, 0x1000, 0));
    CHECK(r.owner.stats().markers == 1 && r.owner.stats().reuseStopped == 0);
    // Reopened on the accepted premises: later results carry the mark, and the move's own
    // reservation was invalidated, so its old command history cannot become live again.
    CHECK(!r.services.unresolved(0) && !r.owner.sequence(reservation));
    O::Health health;
    CHECK(r.owner.health(target().channel.binding, health));
    CHECK(health.acceptedCorrelation && !health.resyncPending && !health.reuseStopped);
    CHECK(health.reusePolicy == O::SdoReusePolicy::ACCEPTED_RISK_WITH_MARKER);
    // A repair is no qualification: the move's record is untouched, its uncertainty stays, new
    // motion stays refused, and nothing is sent again.
    move.unchanged(c);
    CHECK(r.a.moveFenced());
    const M::Status again = r.request();
    CHECK(!again && (again.detail == int32_t(M::MoveError::TARGET) || again.detail == int32_t(M::MoveError::STATE)));
    quiet(r);
    move.unchanged(c);
    CHECK(wordsFrom(r, first, 0x001f) == 1 && !wordsFrom(r, first, 0x005f));
    CHECK(abortsFrom(r, first, 0x6040) == 1 && onlyTimeoutAborts(r, first) == 1);
    CHECK(r.owner.stats().markers == 1);
}

// 12. Acknowledged trigger, missing completion: the route stays resolved and new motion is fenced.
void missingCompletion() {
    scenario = "missing completion";
    Rig r;
    r.drive.travelReads = 1000000;
    r.ready();
    CHECK(r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), 60000).isOk());
    r.finishMove();
    CHECK(moveOf(r).outcome == M::ActionOutcome::DEADLINE && moveOf(r).execution == M::ActionExecution::ACKNOWLEDGED);
    CHECK(r.a.moveFenced() && r.a.latestControl() && r.a.latestControl()->transfer.data[0] == 0x1f);
    // Even an idle report and an explicit 000F written by the caller do not lift the fence: neither
    // shows that the trajectory ended. Without the fence this admission would pass.
    r.drive.moving = false;
    r.drive.monitor = 1;
    r.writeThrough(0x6040, 2, 0x000f);
    r.readState(r.state);
    refused(r, r.request(), M::Err::INVALID_CONFIG, M::MoveError::STATE);
}

// 12b. A trigger the drive answered with an abort reached it, and an abort does not show it had no
// effect: the move is uncertain and new motion is fenced, even after an explicit 000F (review F2).
void abortedTrigger() {
    scenario = "aborted trigger";
    Rig r;
    r.ready();
    r.drive.abortIndex = 0x6040;
    r.drive.abortWord = 0x001f;
    CHECK(r.request().isOk());
    r.finishMove();
    const L::MoveContext& c = moveOf(r);
    CHECK(c.outcome == M::ActionOutcome::PROTOCOL_REJECTED && c.execution == M::ActionExecution::REJECTED);
    CHECK(c.trigger.abortValid && c.uncertain && r.a.moveFenced());
    CHECK(wordsFrom(r, r.startFrame, 0x001f) == 1 && !wordsFrom(r, r.startFrame, 0x000f));
    r.drive.abortIndex = 0;
    r.writeThrough(0x6040, 2, 0x000f);
    r.readState(r.state);
    refused(r, r.request(), M::Err::INVALID_CONFIG, M::MoveError::STATE);
}

// 13. The visible rearm: its failure keeps the observed completion and is never retried.
void rearmFailure() {
    scenario = "rearm";
    for (unsigned lost = 0; lost < 2; ++lost) {
        Rig r;
        if (lost) // The lost case is about the unresolved route; see lostTriggerResync for reuse.
            r.keepQuarantine();
        r.ready(); // Its stand-in 000F goes before the fault is armed.
        (lost ? r.drive.silentIndex : r.drive.abortIndex) = 0x6040;
        (lost ? r.drive.silentWord : r.drive.abortWord) = 0x000f;
        CHECK(r.request().isOk());
        r.finishMove();
        const L::MoveContext& c = moveOf(r);
        CHECK(c.state == M::ActionState::FAILED && c.completion == M::ActionCompletion::OBSERVED);
        CHECK(c.execution == M::ActionExecution::ACKNOWLEDGED && c.completed.present);
        CHECK(c.outcome == (lost ? M::ActionOutcome::SERVICE_TIMEOUT : M::ActionOutcome::PROTOCOL_REJECTED));
        CHECK(c.rearm == (lost ? M::ActionExecution::UNKNOWN : M::ActionExecution::REJECTED));
        // A rejected or lost 000F may still have changed the drive: uncertain, never resent.
        CHECK(c.uncertain && !r.a.moveFenced());
        CHECK(wordsFrom(r, r.startFrame, 0x000f) == 1 && !r.a.latestControl());
        // Only the lost reply's timeout sends a cleanup abort, naming 6040; a server abort ends
        // the exchange without one.
        CHECK(abortsFrom(r, r.startFrame, 0x6040) == lost && onlyTimeoutAborts(r, r.startFrame) == lost);
        quiet(r);
        CHECK(r.owner.stats().markers == 0 && r.services.unresolved(0) == (lost != 0));
        if (!lost) // A lost reply leaves the route unresolved, so no read can follow.
            r.readState(r.state);
        CHECK(!r.request());
    }
}

// 14. G-13: the cycle that would complete is processed at the cutoff, so it never completes.
void processingCutoff() {
    scenario = "cutoff";
    Rig r;
    r.ready();
    CHECK(r.request().isOk());
    const uint64_t deadline = moveOf(r).deadlineUs;
    // Run to the completing cycle's last upload, then let only the owner receive its reply.
    for (unsigned k = 0; k < 400 && uploadsFrom(r, r.startFrame, 0x606c) < 2; ++k)
        r.step();
    CHECK(uploadAt(r, r.wire.sentCount - 1, 0x606c) && moveOf(r).observations == 1);
    r.serviceSession = false;
    r.steps(3); // The reply is received and its terminal published, before the cutoff.
    CHECK(r.now < deadline);
    r.serviceSession = true;
    r.turn(deadline);
    r.finishMove();
    const L::MoveContext& c = moveOf(r);
    CHECK(c.outcome == M::ActionOutcome::DEADLINE && c.completion == M::ActionCompletion::NOT_OBSERVED);
    CHECK(c.observationEvidencePresent && c.observationEvidence.completedUs < deadline);
    CHECK(!wordsFrom(r, r.startFrame, 0x000f) && r.a.moveFenced());
}

// 14b. Trial 213, 2026-11-04: an observation read begun 6 ms before its deadline was cut there with
// its request possibly sent, which left the route unresolved until an MCU restart. A move that never
// completes starts no read once one exchange's budgets no longer fit, so none can be cut, and the
// route serves an ordinary read straight after.
void lateReadIsHeldBack() {
    scenario = "late read";
    Rig r;
    r.drive.travelReads = 1000000;
    r.ready();
    CHECK(r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), 60000).isOk());
    const uint64_t deadline = moveOf(r).deadlineUs;
    r.finishMove();
    CHECK(moveOf(r).outcome == M::ActionOutcome::DEADLINE && moveOf(r).observations > 1);
    // Each upload leaves at the owner turn after it was handed out.
    unsigned uploads = 0;
    for (unsigned i = r.startFrame; i < r.wire.sentCount; ++i)
        if (r.wire.sent[i].data[0] == 0x40) {
            ++uploads;
            CHECK(r.sentAt[i] + QUEUE + RESPONSE <= deadline + TICK);
        }
    CHECK(uploads > 7);
    r.readState(r.state);
    CHECK(r.state.state == M::ReadState::SUCCEEDED);
}

// 15. The library calls directly: every refusal leaves its outputs byte for byte unchanged.
void unboundedMove() {
    scenario = "no software move deadline";
    Rig r;
    r.ready();
    L::MoveOptions o = options();
    o.noDeadline = true;
    o.maximumAgeUs = 0;
    r.now += 30000000; // Old evidence still belongs to this reservation and acknowledged 000F.
    CHECK(r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), LEAD, o));
    r.finishMove();
    const L::MoveContext& done = moveOf(r);
    CHECK(done.state == M::ActionState::SUCCEEDED && done.outcome == M::ActionOutcome::OBSERVED);
    CHECK(done.trigger.transfer.noDeadline && !done.trigger.transfer.deadlineUs);
    CHECK(done.observationEvidence.transfer.noDeadline && !done.observationEvidence.transfer.deadlineUs);
    CHECK(wordsFrom(r, r.startFrame, 0x001f) == 1);

    Rig stopped;
    stopped.ready();
    stopped.drive.travelReads = 1000;
    CHECK(stopped.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), LEAD, o));
    for (unsigned i = 0; i < 200 && !stopped.a.moveAction().latest.present; ++i)
        stopped.step();
    CHECK(stopped.a.moveAction().latest.present);
    E::StopPolicy stop;
    stop.options.service = reads();
    stop.options.observationIntervalUs = 1000;
    stop.deadlineUs = stopped.now + 200000;
    CHECK(stopped.a.requestStop(L::StopKind::HALT, stopped.a.moveObservation(), stop, stopped.now)
          == E::StopPath::CONFIRMED);
    for (unsigned i = 0; i < 400 && stopped.a.busy(); ++i)
        stopped.step();
    CHECK(stopped.a.moveAction().interruption == M::MoveInterruption::STOP);
    CHECK(wordsFrom(stopped, stopped.startFrame, 0x010f) == 1 && wordsFrom(stopped, stopped.startFrame, 0x001f) == 1);
}
void atomicity() {
    scenario = "atomicity";
    Rig r;
    r.ready();
    static L::MoveContext c;
    static L::ReadContext observation;
    const L::AxisReservation live = r.reservation();
    const L::ReadTarget here = r.current();
    const uint32_t operation = r.a.nextOperation();
    CHECK(r.owner.beginOperation(r.a.sequence(), operation, r.now + LEAD, r.now));
    const M::MoveRequest request = moveRequest();
    const L::MoveProfile p = profile();
    const M::AxisConfig axis = axisConfig();
    const L::MoveOptions o = r.moveOptions();
    const L::MoveEvidence e = evidence();
    const C::SdoCompletion control = *r.a.latestControl();
    {
        const Saved<L::MoveContext> before(c);
        CHECK(!L::prepareMoveAbsolute(c, live, here, r.state, control, r.identity, L::MoveEvidence(), request, p,
                                      nullptr, axis, nullptr, operation, r.now, r.now + LEAD, o));
        before.unchanged(c);
        L::ReadTarget stale = here;
        ++stale.nodeGeneration;
        CHECK(!L::prepareMoveAbsolute(c, live, stale, r.state, control, r.identity, e, request, p, nullptr,
                                      axis, nullptr, operation, r.now, r.now + LEAD, o));
        before.unchanged(c);
        CHECK(L::validateMoveAbsolute(c, live, here, r.state, control, r.identity, e, request, p, nullptr,
                                      axis, nullptr, operation, r.now, r.now + LEAD, o));
        const M::Status missing = L::prepareMoveAbsolute(
            c, live, here, r.state, control, r.identity, e, request, p, nullptr, axis, nullptr,
            operation, r.now, r.now + LEAD, options());
        CHECK(!missing && missing.detail == int32_t(M::MoveError::STATE));
        before.unchanged(c);
        // The identity read belongs to the boot it was taken in: another node epoch is not this firmware.
        static L::IdentityObservation rebooted;
        rebooted = r.identity;
        ++rebooted.target.nodeGeneration;
        const M::Status other = L::validateMoveAbsolute(c, live, here, r.state, control, rebooted, e, request,
                                                        p, nullptr, axis, nullptr, operation, r.now,
                                                        r.now + LEAD, o);
        CHECK(other.code == M::Err::UNSUPPORTED && other.detail == int32_t(M::MoveError::CAPABILITY));
        before.unchanged(c);
    }
    CHECK(L::prepareMoveAbsolute(c, live, here, r.state, control, r.identity, e, request, p, nullptr, axis,
                                 nullptr, operation, r.now, r.now + LEAD, o));
    CHECK(c.state == M::ActionState::ACTIVE && c.phase == L::MovePhase::PARAMETERS);
    const Saved<L::MoveContext> active(c);
    L::PreparedMove work;
    const Saved<L::PreparedMove> blank(work);
    L::ReadTarget stale = here;
    ++stale.nodeGeneration;
    CHECK(L::nextMove(c, observation, live, stale, r.now, work).detail == int32_t(M::MoveError::TARGET));
    L::ReadTarget reconfigured = here;
    ++reconfigured.channel.binding.configurationGeneration; // An explicit settings call elsewhere.
    CHECK(L::nextMove(c, observation, live, reconfigured, r.now, work).detail == int32_t(M::MoveError::TARGET));
    L::AxisReservation other = live;
    ++other.generation;
    CHECK(L::nextMove(c, observation, other, here, r.now, work).detail == int32_t(M::MoveError::TARGET));
    CHECK(L::nextMove(c, observation, live, here, r.now - 1, work).detail == int32_t(M::MoveError::STATE));
    blank.unchanged(work);
    CHECK(L::beginMoveObservation(c, observation, live, here, r.now).detail == int32_t(M::MoveError::STATE));
    CHECK(L::noteMoveWithdrawal(c, live, here, M::MoveInterruption::NONE, r.now).detail ==
          int32_t(M::MoveError::STATE));
    CHECK(L::noteMoveWithdrawal(c, live, here, M::MoveInterruption::DEADLINE, r.now).detail ==
          int32_t(M::MoveError::STATE));
    CHECK(L::noteMoveTransmission(c, live, here, axis, nullptr, nullptr, 1, r.now).detail == int32_t(M::MoveError::ARGUMENT));
    CHECK(L::advanceMove(c, observation, live, here, M::MoveInterruption::DEADLINE, r.now).detail ==
          int32_t(M::MoveError::STATE));
    // A terminal for other work, and one before the notice that a frame may have left.
    CHECK(L::nextMove(c, observation, live, here, r.now, work) && work.ready);
    C::SdoCompletion wrong;
    wrong.transfer = work.transfer;
    wrong.transfer.data[0] ^= 1;
    wrong.outcome = C::SdoOutcome::SUCCESS;
    wrong.nodeGeneration = here.nodeGeneration;
    wrong.admittedUs = wrong.completedUs = r.now;
    wrong.queued = wrong.transmissionPossible = wrong.protocolAcknowledged = wrong.effectPossible = true;
    CHECK(L::advanceMove(c, observation, live, here, wrong, r.now).detail == int32_t(M::MoveError::CORRELATION));
    wrong.transfer = work.transfer;
    CHECK(L::advanceMove(c, observation, live, here, wrong, r.now).detail == int32_t(M::MoveError::CORRELATION));
    // Overlap: an output inside an input.
    CHECK(L::advanceMove(c, observation, live, here, c.control, r.now).detail == int32_t(M::MoveError::OVERLAP));
    active.unchanged(c);
    // A withdrawal is then accepted once, and the ended move refuses everything after.
    CHECK(L::advanceMove(c, observation, live, here, M::MoveInterruption::CANCELLED, r.now));
    CHECK(c.state == M::ActionState::FAILED && c.outcome == M::ActionOutcome::CANCELLED && !c.uncertain);
    const Saved<L::MoveContext> ended(c);
    CHECK(!L::advanceMove(c, observation, live, here, M::MoveInterruption::CANCELLED, r.now));
    CHECK(L::nextMove(c, observation, live, here, r.now, work) && !work.ready && !work.observe);
    ended.unchanged(c);
    L::resetMove(c);
    CHECK(c.state == M::ActionState::EMPTY);
    // A withdrawal noted while a download is in flight: its acknowledgement is kept as evidence and
    // ends the move with the withdrawal's reason at once. It never advances to the next parameter.
    const uint32_t second = operation + 1;
    CHECK(r.owner.beginOperation(r.a.sequence(), second, r.now + LEAD, r.now));
    CHECK(L::prepareMoveAbsolute(c, live, here, r.state, control, r.identity, e, request, p, nullptr, axis,
                                 nullptr, second, r.now, r.now + LEAD, o));
    CHECK(L::nextMove(c, observation, live, here, r.now, work) && work.ready && work.transfer.index == 0x607a);
    C::SdoCompletion ack = wrong;
    ack.transfer = work.transfer; // The download in flight, as the owner would retain it.
    CHECK(L::noteMoveTransmission(c, live, here, axis, nullptr, nullptr, 0, r.now));
    CHECK(c.setup == M::ActionExecution::UNKNOWN && c.uncertain && c.effectsPossible);
    // Noted, so in flight: nextMove never offers it again (review F4).
    CHECK(L::nextMove(c, observation, live, here, r.now, work) && !work.ready && !work.observe);
    CHECK(L::noteMoveWithdrawal(c, live, here, M::MoveInterruption::STOP, r.now));
    CHECK(!L::noteMoveWithdrawal(c, live, here, M::MoveInterruption::CANCELLED, r.now)); // First wins.
    CHECK(L::nextMove(c, observation, live, here, r.now, work) && !work.ready); // Nothing new.
    CHECK(L::advanceMove(c, observation, live, here, ack, r.now));
    CHECK(c.state == M::ActionState::FAILED && c.outcome == M::ActionOutcome::CANCELLED);
    CHECK(c.interruption == M::MoveInterruption::STOP && c.setupEvidenceMask == 1);
    CHECK(c.setupHistory[0].outcome == C::SdoOutcome::SUCCESS && c.setupCursor == 0);
    CHECK(c.setup == M::ActionExecution::UNKNOWN && !c.triggerPresent && !c.uncertain);
    // A partial setup: 607A acknowledged, then 6081 spent its queue budget unsent. The summary stays
    // UNKNOWN, since 607A reached the drive, and nothing is uncertain (review F3).
    L::resetMove(c);
    const uint32_t third = second + 1;
    CHECK(r.owner.beginOperation(r.a.sequence(), third, r.now + LEAD, r.now));
    CHECK(L::prepareMoveAbsolute(c, live, here, r.state, control, r.identity, e, request, p, nullptr, axis,
                                 nullptr, third, r.now, r.now + LEAD, o));
    CHECK(L::nextMove(c, observation, live, here, r.now, work) && work.ready);
    ack.transfer = work.transfer;
    CHECK(L::noteMoveTransmission(c, live, here, axis, nullptr, nullptr, 0, r.now));
    CHECK(L::advanceMove(c, observation, live, here, ack, r.now));
    CHECK(c.state == M::ActionState::ACTIVE && c.setupCursor == 1 && c.setup == M::ActionExecution::UNKNOWN);
    CHECK(L::nextMove(c, observation, live, here, r.now, work) && work.ready && work.transfer.index == 0x6081);
    C::SdoCompletion unsent;
    unsent.transfer = work.transfer;
    unsent.outcome = C::SdoOutcome::TIMEOUT;
    unsent.nodeGeneration = here.nodeGeneration;
    unsent.admittedUs = unsent.completedUs = r.now;
    CHECK(L::advanceMove(c, observation, live, here, unsent, r.now));
    CHECK(c.state == M::ActionState::FAILED && c.outcome == M::ActionOutcome::SERVICE_TIMEOUT);
    CHECK(c.setup == M::ActionExecution::UNKNOWN && c.setupEvidenceMask == 3 && c.effectsPossible);
    CHECK(c.setupHistory[1].outcome == C::SdoOutcome::TIMEOUT && !c.uncertain);
}

// The owner terminal of a successful download, by hand, for library calls run outside the session.
C::SdoCompletion acknowledged(const C::SdoTransfer& t, uint64_t at, M::Generation node) {
    C::SdoCompletion c;
    c.transfer = t;
    c.outcome = C::SdoOutcome::SUCCESS;
    c.nodeGeneration = node;
    c.admittedUs = c.completedUs = at;
    c.queued = c.transmissionPossible = c.protocolAcknowledged = c.effectPossible = true;
    return c;
}
// 16. A device counter zero, through the real prepareSetDevicePosition trigger, advances the
// configuration epoch: a move prepared before it can neither run nor be admitted again.
void counterZeroInvalidates() {
    scenario = "counter zero";
    Rig r;
    r.open();
    r.readIdentity();
    r.writeThrough(0x6040, 2, 0x000f);
    r.readState(r.state, uint8_t(STATE_MASK | bit(L::StateBlock::FEEDBACK))); // The counter needs FEEDBACK.
    static L::MoveContext move;
    static L::ReadContext observation;
    static L::ActionContext counter;
    const L::AxisReservation live = r.reservation();
    L::ReadTarget here = r.current();
    M::AxisConfig axis = axisConfig();
    M::AxisReference reference;
    const C::SdoCompletion control = *r.a.latestControl();
    const uint32_t operation = r.a.nextOperation();
    CHECK(r.owner.beginOperation(r.a.sequence(), operation, r.now + LEAD, r.now));
    const M::MoveRequest request = moveRequest();
    CHECK(L::prepareMoveAbsolute(move, live, here, r.state, control, r.identity, evidence(), request,
                                 profile(), nullptr, axis, nullptr, operation, r.now, r.now + LEAD,
                                 r.moveOptions()));
    L::ActionOptions budgets;
    budgets.service = reads();
    budgets.observationIntervalUs = 1000;
    budgets.maximumAgeUs = uint64_t(QUEUE + uint64_t(RESPONSE)) * 9;
    CHECK(L::prepareSetDevicePosition(counter, live, r.state, 0, axis, operation + 1, r.now,
                                      r.now + LEAD, budgets));
    // Value 0, acknowledged, then the value 1 trigger: its notice withdraws coordinates.
    for (unsigned word = 0; word < 2; ++word) {
        L::PreparedAction work;
        CHECK(L::nextAction(counter, live, here, r.now, work) && work.ready);
        CHECK(work.transfer.index == 0x2302 && work.transfer.data[0] == word);
        CHECK(L::noteActionTransmission(counter, live, here, axis, reference, r.now));
        if (!word)
            CHECK(L::advanceAction(counter, live, here, acknowledged(work.transfer, r.now, here.nodeGeneration),
                                   r.now));
    }
    CHECK(here.channel.binding.configurationGeneration == 8 && axis.binding.configurationGeneration == 8);
    // The move froze epoch 7: every call against the new target refuses, and it can only be ended.
    const Saved<L::MoveContext> before(move);
    L::PreparedMove next;
    CHECK(L::nextMove(move, observation, live, here, r.now, next).detail == int32_t(M::MoveError::TARGET));
    CHECK(L::noteMoveTransmission(move, live, here, axis, nullptr, nullptr, 0, r.now).detail == int32_t(M::MoveError::TARGET));
    CHECK(!M::validatePreparedTarget(move.parameters.target, axis, nullptr, r.now));
    before.unchanged(move);
    CHECK(L::advanceMove(move, observation, live, here, M::MoveInterruption::INVALIDATED, r.now));
    CHECK(move.state == M::ActionState::FAILED && move.outcome == M::ActionOutcome::INVALIDATED);
    CHECK(move.setup == M::ActionExecution::NOT_TRANSMITTED && !move.effectsPossible);
    // The same intent cannot be admitted again: the old reservation's target and the request's
    // configuration epoch are both stale.
    static L::MoveContext again;
    CHECK(L::validateMoveAbsolute(again, live, here, r.state, control, r.identity, evidence(), request,
                                  profile(), nullptr, axis, nullptr, operation + 2, r.now, r.now + LEAD,
                                  r.moveOptions())
              .detail == int32_t(M::MoveError::TARGET));
    L::AxisReservation renewed = live;
    renewed.target = here;
    const M::Status stale = L::validateMoveAbsolute(again, renewed, here, r.state, control, r.identity,
                                                    evidence(), request, profile(), nullptr, axis, nullptr,
                                                    operation + 2, r.now, r.now + LEAD, r.moveOptions());
    CHECK(!stale);
}

E::StopPolicy stopPolicy(const Rig& r) {
    E::StopPolicy policy;
    policy.options.service = reads();
    policy.options.observationIntervalUs = 1000;
    policy.options.maximumAgeUs = uint64_t(QUEUE + uint64_t(RESPONSE)) * 9;
    policy.deadlineUs = r.now + 200000;
    policy.bestEffortDeadlineUs = r.now + 300000;
    return policy;
}
void finishAll(Rig& r) {
    r.finishMove();
    for (unsigned k = 0; k < 600 && r.a.busy(); ++k)
        r.step();
    CHECK(!r.a.busy());
}

// Retained ordinary results can prevent every move admission. Repeated session service must
// remain bounded, a local cancel/deadline must end the move without traffic, and the dedicated
// urgent slot must still carry a stop. Releasing pressure afterward cannot revive old intent.
void retainedResultsPreventProgress() {
    for (unsigned cut = 0; cut < 3; ++cut) {
        scenario = "move blocked by retained results";
        Rig r;
        r.ready();
        const uint64_t deadline = r.now + LEAD;
        const uint32_t operation = r.a.beginOperation(deadline, r.now);
        CHECK(operation);
        O::RequestId ids[O::CanBusOwner::REQUESTS];
        O::Completion copies[O::CanBusOwner::REQUESTS];
        for (unsigned i = 0; i < O::CanBusOwner::REQUESTS; ++i) {
            O::BusRequest request;
            request.sequence = r.a.sequence();
            request.transfer.channel = r.current().channel;
            request.transfer.operation = request.transfer.request = operation;
            request.transfer.step = i + 1;
            request.transfer.index = 0x2100;
            request.transfer.direction = C::SdoDirection::UPLOAD;
            request.transfer.size = 2;
            request.transfer.deadlineUs = deadline;
            request.transfer.responseTimeoutUs = RESPONSE;
            CHECK(r.owner.admit(request, r.now, ids[i]) == O::BusAdmission::ACCEPTED);
            CHECK(r.owner.cancel(ids[i], r.now) == O::Cancel::CANCELLED);
            CHECK(r.owner.result(ids[i]));
            copies[i] = *r.owner.result(ids[i]);
        }
        CHECK(r.owner.resources().retained == O::CanBusOwner::REQUESTS);
        CHECK(r.request().isOk());
        r.steps(4);
        const L::MoveContext& c = moveOf(r);
        CHECK(r.a.moveActive() && !c.transmissionNoted && !c.effectsPossible && !c.setupEvidenceMask);
        CHECK(r.wire.sentCount == r.startFrame);
        if (cut == 0) {
            CHECK(r.a.cancelMove(r.now));
            r.turn(c.deadlineUs);
            CHECK(c.outcome == M::ActionOutcome::CANCELLED);
        } else if (cut == 1) {
            r.turn(c.deadlineUs);
            CHECK(c.outcome == M::ActionOutcome::DEADLINE);
        } else {
            CHECK(r.a.requestStop(L::StopKind::HALT, r.state, stopPolicy(r), r.now) == E::StopPath::CONFIRMED);
            finishAll(r);
            CHECK(c.interruption == M::MoveInterruption::STOP);
            CHECK(wordsFrom(r, r.startFrame, 0x010f) == 1);
        }
        CHECK(c.state == M::ActionState::FAILED && c.execution == M::ActionExecution::NOT_TRANSMITTED);
        CHECK(!c.effectsPossible && !c.uncertain && !r.a.moveFenced());
        CHECK(!downloadsFrom(r, r.startFrame, 0x607a) && !wordsFrom(r, r.startFrame, 0x001f));
        const Saved<L::MoveContext> ended(c);
        for (unsigned i = 0; i < O::CanBusOwner::REQUESTS; ++i) {
            const O::Completion* retained = r.owner.result(ids[i]);
            CHECK(retained && retained->service.outcome == copies[i].service.outcome &&
                  retained->service.transfer.operation == operation &&
                  retained->service.transfer.step == i + 1 && !retained->service.transmissionPossible);
            CHECK(r.owner.release(ids[i]) && !r.owner.result(ids[i]));
        }
        quiet(r);
        ended.unchanged(c);
    }
}

// 17. Packet 21 review W2: a 607A the owner closed before handing it over changed nothing on the
// drive, so the acknowledged 000F before it is the latest word again, and a stop takes the sequenced
// path from it: through cancelMove, and within the stop request that withdraws the move.
void unsentKeepsControl() {
    for (unsigned viaStop = 0; viaStop < 2; ++viaStop) {
        scenario = viaStop ? "unsent 607A, stop withdraws" : "unsent 607A, cancel then stop";
        Rig r;
        r.ready();
        CHECK(r.request().isOk());
        r.step(); // 607A admitted and noted; the owner hands it over only at the next turn.
        const L::MoveContext& c = moveOf(r);
        CHECK(c.phase == L::MovePhase::PARAMETERS && c.transmissionNoted && !c.setupEvidenceMask);
        CHECK(!r.a.latestControl() && r.wire.sentCount == r.startFrame); // It may leave from here.
        if (!viaStop) {
            CHECK(r.a.cancelMove(r.now));
            r.step();
            CHECK(!r.a.moveActive() && c.setup == M::ActionExecution::NOT_TRANSMITTED);
            CHECK(c.setupEvidenceMask == 1 && !c.setupHistory[0].transmissionPossible);
            CHECK(r.a.latestControl() && r.a.latestControl()->transfer.data[0] == 0x0f);
        }
        const unsigned at = r.wire.sentCount;
        CHECK(r.a.requestStop(L::StopKind::HALT, r.state, stopPolicy(r), r.now) == E::StopPath::CONFIRMED);
        finishAll(r);
        const L::ActionContext& s = r.a.stopAction(L::StopKind::HALT);
        CHECK(s.state == M::ActionState::SUCCEEDED && s.predecessorWord == 0x000f);
        CHECK(c.state == M::ActionState::FAILED && c.execution == M::ActionExecution::NOT_TRANSMITTED);
        CHECK(wordsFrom(r, at, 0x010f) == 1 && !wordsFrom(r, at, 0x000b));
        CHECK(!downloadsFrom(r, r.startFrame, 0x607a) && !wordsFrom(r, r.startFrame, 0x001f));
        CHECK(!r.a.moveFenced());
    }
}

// 17a. Backlog S34: closeDropsStopEvidence names the history a regular stop follows, and changes
// nothing. A move that ended DEADLINE after its acknowledged trigger leaves the fence and 001F. Kept
// open, the session stops from that word and the checked stop lifts the fence; closed and reopened, as
// the bench's close-sessions did in runs 071 and 102, it has nothing to follow and only the
// best-effort branch remains while the fence holds. A boot-up of the node retires the reservation,
// which withdraws the word anyway, so the query turns false there.
void closeDropsStopEvidence() {
    for (unsigned cut = 0; cut < 3; ++cut) {
        scenario = cut == 0 ? "stop evidence kept open" : cut == 1 ? "stop evidence closed" : "stop evidence after boot-up";
        Rig r;
        r.drive.travelReads = 1000000;
        r.ready();
        CHECK(r.a.latestControl() && r.a.closeDropsStopEvidence()); // The enable's 000F.
        CHECK(r.request(evidence(), moveRequest(), profile(), nullptr, axisConfig(), 60000).isOk());
        r.finishMove();
        CHECK(moveOf(r).outcome == M::ActionOutcome::DEADLINE && r.a.moveFenced());
        const C::SdoCompletion* latest = r.a.latestControl();
        CHECK(latest && latest->transfer.data[0] == 0x1f && r.a.closeDropsStopEvidence());
        const unsigned sent = r.wire.sentCount;
        r.steps(5);
        CHECK(r.wire.sentCount == sent && r.a.latestControl() == latest && r.a.closeDropsStopEvidence());
        if (cut == 2) {
            r.later(frame(0x701, 1));
            r.steps(3);
            CHECK(!r.a.closeDropsStopEvidence() && r.a.close() && !r.a.isOpen());
            CHECK(r.a.moveFenced() && !r.a.latestControl() && !r.a.closeDropsStopEvidence());
            continue;
        }
        if (cut == 1) {
            // close() does not consult the query: it drops the word, and the fence alone survives.
            CHECK(r.a.close() && !r.a.isOpen() && !r.a.closeDropsStopEvidence());
            r.open();
            CHECK(!r.a.latestControl() && !r.a.closeDropsStopEvidence() && r.a.moveFenced());
            r.readState(r.state);
            const unsigned before = r.wire.sentCount;
            CHECK(r.a.requestStop(L::StopKind::HALT, r.state, stopPolicy(r), r.now) == E::StopPath::NONE);
            refused(r, r.request(), M::Err::INVALID_CONFIG, M::MoveError::STATE);
            r.steps(5);
            CHECK(r.wire.sentCount == before && r.a.moveFenced());
            continue;
        }
        // Kept open: new motion stays fenced, and the stop follows the 001F the query reported.
        r.readState(r.state);
        refused(r, r.request(), M::Err::INVALID_CONFIG, M::MoveError::STATE);
        const unsigned at = r.wire.sentCount;
        CHECK(r.a.requestStop(L::StopKind::HALT, r.state, stopPolicy(r), r.now) == E::StopPath::CONFIRMED);
        finishAll(r);
        const L::ActionContext& s = r.a.stopAction(L::StopKind::HALT);
        CHECK(s.state == M::ActionState::SUCCEEDED && s.completion == M::ActionCompletion::OBSERVED &&
              s.predecessorWord == 0x001f && wordsFrom(r, at, 0x010f) == 1 && !wordsFrom(r, at, 0x000b));
        CHECK(!r.a.moveFenced());
        // 010F still admits a QUICK_STOP, so the query stays true; that stop's 000B admits none.
        CHECK(r.a.latestControl() && r.a.latestControl()->transfer.data[1] == 0x01 && r.a.closeDropsStopEvidence());
        r.readState(r.state);
        CHECK(r.a.requestStop(L::StopKind::QUICK_STOP, r.state, stopPolicy(r), r.now) == E::StopPath::CONFIRMED);
        finishAll(r);
        CHECK(r.a.stopAction(L::StopKind::QUICK_STOP).predecessorWord == 0x010f);
        CHECK(r.a.latestControl() && r.a.latestControl()->transfer.data[0] == 0x0b && !r.a.closeDropsStopEvidence());
        CHECK(r.a.close() && !r.a.closeDropsStopEvidence());
    }
}

// 18. Packet 21 review D2 for the absolute move: with preflight wired, the recheck holds up to the
// handover of the noted 001F. Coordinates lost with no witness, and a witness that expires exactly
// between the notice and the handover, both stop it unsent.
void toNotedTrigger(Rig& r) {
    for (unsigned k = 0; k < 400 && r.a.moveActive() &&
                         !(moveOf(r).phase == L::MovePhase::TRIGGER && moveOf(r).transmissionNoted);
         ++k)
        r.step();
    CHECK(moveOf(r).phase == L::MovePhase::TRIGGER && moveOf(r).transmissionNoted);
    CHECK(!wordsFrom(r, r.startFrame, 0x001f));
}
void boundWindowAtAdmissionAndHandover() {
    scenario = "qualified limits follow the actual move axis through trigger handoff";
    enum Change { NONE, MISSING, WIDER, NEW_HOME, BEFORE_SETUP, BEFORE_TRIGGER };
    const Change changes[] = {NONE, MISSING, WIDER, NEW_HOME, BEFORE_SETUP, BEFORE_TRIGGER};
    for (Change change : changes) {
        Rig r;
        r.drive.monitor |= L::MONITOR_HOMING_COMPLETE;
        r.ready();
        MotionLimitsRig::Evidence facts;
        const auto policy = facts.attach(options(), r.state);
        facts.softLimits = SoftLimitRig::readLimits(r.current(), 1, r.state.startedUs);
        auto axis = axisConfig();
        M::AxisReference home;
        L::DriverSettingsContext write;
        auto proof = SoftLimitRig::binding(r.current(), axis, home, write);
        proof.domainQualified = true;
        facts.options.bound = &proof;

        auto supplied = axis; // Distinct storage is valid when the window and home agree.
        if (change == MISSING)
            supplied.softLimitsKnown = false;
        if (change == WIDER)
            supplied.softMaximum = 50000;
        if (change == NEW_HOME)
            ++supplied.referenceGeneration;
        const auto goal = moveRequest(change == MISSING || change == WIDER ? 25000 : 42);
        const auto status = r.request(evidence(), goal, profile(), nullptr, supplied, LEAD, policy);
        if (change == MISSING || change == WIDER || change == NEW_HOME) {
            CHECK(!status && status.detail == int32_t(M::MoveError::REFERENCE));
            CHECK(!r.a.moveActive() && r.wire.sentCount == r.startFrame);
            continue;
        }
        CHECK(status && moveOf(r).inputAdmission.softLimits == L::SoftLimitState::BOUND);
        if (change == BEFORE_SETUP)
            r.one.coordinates.softLimitsKnown = false;
        if (change == BEFORE_TRIGGER) {
            toNotedTrigger(r);
            CHECK(M::invalidateAxisReference(r.one.coordinates, r.one.witness, M::ReferenceLoss::POSITION));
        }
        finishAll(r);
        CHECK(downloadsFrom(r, r.startFrame, 0x607a) == (change == BEFORE_SETUP ? 0u : 1u));
        CHECK(wordsFrom(r, r.startFrame, 0x001f) == (change == NONE ? 1u : 0u));
        if (change != NONE) {
            CHECK(moveOf(r).outcome == M::ActionOutcome::INVALIDATED && !r.drive.edges);
            CHECK(r.a.moveRefusal().detail == int32_t(M::MoveError::REFERENCE));
        }
    }
}
void recheckAtHandover() {
    scenario = "absolute handover loss";
    {
        Rig r;
        r.drive.travelReads = 2;
        r.ready();
        CHECK(r.request().isOk());
        toNotedTrigger(r);
        M::AxisReference scratch;
        CHECK(M::invalidateAxisReference(r.one.coordinates, scratch, M::ReferenceLoss::COORDINATES));
        finishAll(r);
        const L::MoveContext& c = moveOf(r);
        CHECK(c.state == M::ActionState::FAILED && c.outcome == M::ActionOutcome::INVALIDATED);
        CHECK(c.setup == M::ActionExecution::ACKNOWLEDGED && c.execution == M::ActionExecution::NOT_TRANSMITTED);
        CHECK(c.triggerPresent && !c.trigger.transmissionPossible && r.wire.preflightRefusals == 1);
        CHECK(!wordsFrom(r, r.startFrame, 0x001f) && !r.drive.edges && !r.a.moveFenced());
        CHECK(r.a.moveRefusal().detail == int32_t(M::MoveError::PARAMETER_ERROR_BASE) +
                                              int32_t(L::PositionParameterError::AXIS_ERROR_BASE) +
                                              int32_t(M::AxisError::STALE_GENERATION));
    }
    uint64_t delay = 0;
    {
        Rig probe;
        probe.ready();
        const uint64_t prepared = probe.now;
        M::AxisReference w = witness(probe, 100);
        CHECK(probe.request(evidence(), moveRequest(), profile(), &w).isOk());
        toNotedTrigger(probe);
        delay = probe.now - prepared;
    }
    scenario = "absolute handover witness expiry";
    Rig r;
    r.ready();
    M::AxisReference w = witness(r, 100);
    w.maximumAgeUs = delay; // Inclusive: fresh at the notice, too old one turn later.
    CHECK(r.request(evidence(), moveRequest(), profile(), &w).isOk());
    toNotedTrigger(r);
    CHECK(r.now - w.observedUs == delay);
    finishAll(r);
    const L::MoveContext& c = moveOf(r);
    CHECK(c.outcome == M::ActionOutcome::INVALIDATED && c.execution == M::ActionExecution::NOT_TRANSMITTED);
    CHECK(!wordsFrom(r, r.startFrame, 0x001f) && !r.drive.edges && !r.a.moveFenced());
    CHECK(r.a.moveRefusal().detail == int32_t(M::MoveError::PARAMETER_ERROR_BASE) +
                                          int32_t(L::PositionParameterError::AXIS_ERROR_BASE) +
                                          int32_t(M::AxisError::STALE_REFERENCE));
}

// 25. Trial 706 replayed (node 1, 2026-11-05, image 2920479): every 2100, 6041, 6064 and 606C value
// below is the capture's, under the measured signals of record 111: acceptance 6041 bit 12, completion
// 2100 bit 0, AFTER_ABSENCE. The completion report came at 6064 -999, one pulse short of the target;
// trial 707, 44 s later, read -1000. The move keeps the observed -999, never the target, and a later
// read changes neither the move nor the witness. Drive reports only; no shaft was observed.
void trial706() {
    scenario = "trial 706";
    const Report cycles[] = {{0x0004, 0x5037, 1000, 0},
                             {0x0004, 0x5037, 435, -60},
                             {0x0004, 0x5037, -599, -54},
                             {0x0001, 0x9437, -999, 0}};
    Rig r;
    r.drive.status = 0x8437; // Admission: 2100 0001, 6041 8437, 6064 1000.
    r.drive.monitor = 0x0001;
    r.drive.position = 1000;
    r.drive.script = cycles;
    r.drive.scriptLength = 4;
    r.ready();
    L::MoveEvidence measured = evidence(L::CompletionRule::AFTER_ABSENCE);
    measured.record = 111;
    measured.completion.source = L::MoveSignalSource::MONITOR;
    measured.completion.mask = measured.completion.value = L::MONITOR_POSITION_COMPLETE;
    const M::AxisReference start = witness(r, 1000);
    CHECK(r.request(measured, moveRequest(-1000, 60), profile(1000, 1000), &start).isOk());
    r.finishMove();
    const L::MoveContext& c = moveOf(r);
    CHECK(c.state == M::ActionState::SUCCEEDED && c.outcome == M::ActionOutcome::OBSERVED);
    CHECK(c.setup == M::ActionExecution::ACKNOWLEDGED && c.execution == M::ActionExecution::ACKNOWLEDGED);
    CHECK(c.rearm == M::ActionExecution::ACKNOWLEDGED && !c.uncertain && !r.a.moveFenced());
    unsigned i = r.startFrame;
    const uint8_t target[8] = {0x23, 0x7a, 0x60, 0x00, 0x18, 0xfc, 0xff, 0xff};
    CHECK(frameIs(r, i++, target));
    CHECK(downloadAt(r, i++, 0x6081, 4, 60) && downloadAt(r, i++, 0x6083, 4, 1000));
    CHECK(downloadAt(r, i++, 0x6084, 4, 1000) && wordAt(r, i++, 0x001f));
    for (unsigned k = 0; k < 4; ++k, i += 7)
        CHECK(cycleAt(r, i));
    CHECK(wordAt(r, i++, 0x000f) && i == r.wire.sentCount);
    CHECK(c.parameters.targetNative == -1000 && c.parameters.target.endpointNative == -1000);
    CHECK(c.displacement == M::MoveDisplacement::KNOWN && c.displacementNative == -2000);
    CHECK(c.admission.statusword == 0x8437 && c.admission.monitor == 0x0001);
    CHECK(c.observations == 4 && c.acceptance.cycle == 1 && c.absence.cycle == 1);
    CHECK(c.acceptance.statusword == 0x5037 && c.acceptance.monitor == 0x0004 && c.acceptance.position == 1000);
    CHECK(c.completed.cycle == 4 && c.completed.monitor == 0x0001 && c.completed.statusword == 0x9437);
    CHECK(c.completed.position == -999 && c.completed.velocity == 0 && c.latest.position == -999);
    // The rearm cleared bit 12, as the capture's later 6041 8437 shows. Then the settled -1000.
    r.drive.position = -1000;
    const Saved<L::MoveContext> done(c);
    const Saved<M::AxisReference> borrowed(r.one.witness);
    static L::ReadContext later;
    r.readState(later, uint8_t(STATE_MASK | bit(L::StateBlock::FEEDBACK)));
    L::StateObservation status, monitors, feedback;
    CHECK(L::getStateBlock(later, L::StateBlock::STATUS, r.current(), r.now, LEAD, status) &&
          status.statusword == 0x8437);
    CHECK(L::getStateBlock(later, L::StateBlock::MONITORS, r.current(), r.now, LEAD, monitors) &&
          monitors.monitor == 0x0001);
    CHECK(L::getStateBlock(later, L::StateBlock::FEEDBACK, r.current(), r.now, LEAD, feedback) &&
          feedback.actualPosition == -1000 && feedback.actualVelocity == 0);
    done.unchanged(c);
    borrowed.unchanged(r.one.witness);
    CHECK(c.completed.position == -999 && r.one.witness.nativePosition == 1000);
}

void pulseCeiling() {
    scenario = "position speed uses this reservation's 2201";
    Rig r;
    r.drive.subdivision = 51200;
    r.ready();
    const auto before = r.wire.sentCount;
    const auto high = r.request(evidence(), moveRequest(TARGET, 2930));
    CHECK(high.code == M::Err::ILLEGAL_VALUE && high.detail == 2500267);
    CHECK(!r.a.moveActive() && r.wire.sentCount == before);
    CHECK(r.request(evidence(), moveRequest(TARGET, 2929)));
}
void runAll() {
    sdoCompletionAfterAdmissionRouteWithdrawal();
    pulseCeiling();
    golden();
    trial706();
    enableChain();
    targetsAndQuantization();
    referenceAndZero();
    speedBasis();
    gates();
    stateGates();
    profileReuse();
    staleReports();
    switchAndSoftLimitOutcomes();
    awayStartRequiresActualEvidence();
    heldLimitAtMoveAdmission();
    boundWindowAtAdmissionAndHandover();
    stopInputsOverrideMoveGuard();
    staleLimitsAfterBoot();
    interruptions();
    unconfirmedTriggerNotOffered();
    lostTrigger();
    lostTriggerResync();
    missingCompletion();
    abortedTrigger();
    rearmFailure();
    processingCutoff();
    lateReadIsHeldBack();
    unboundedMove();
    atomicity();
    counterZeroInvalidates();
    unsentKeepsControl();
    closeDropsStopEvidence();
    recheckAtHandover();
    retainedResultsPreventProgress();
}
} // namespace

int main() {
    for (int async = 0; async < 2; ++async) {
        asyncTraffic = async != 0;
        runAll();
    }
    std::printf("move_absolute: %u checks\n", checks);
    return 0;
}
