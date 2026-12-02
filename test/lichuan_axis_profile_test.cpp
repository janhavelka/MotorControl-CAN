// SPDX-License-Identifier: MIT
// A real owner and SDO client with synthetic, replayable controller responses.
#include "LichuanAxisProfile.h"
#include <cstdio>
#include <cstdlib>
#include <type_traits>
static unsigned checks = 0;
#define CHECK(condition) do { ++checks; if (!(condition)) { \
    std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); std::abort(); } } while (false)
#include "support/ReferenceRig.h"
#include "support/Identity.h"

namespace {
namespace E = MotorControlCANExample;
static_assert(!std::is_constructible<O::LichuanAxisProfile, O::LichuanAxisSession&,
                                     O::LichuanAxisInputs&&>::value,
              "a profile borrows stationary inputs");
struct Fixture {
    Rig r;
    E::AxisSession native;
    O::LichuanAxisInputs facts;
    O::LichuanAxisProfile profile;
    M::AxisSession common;
    L::ReadContext read;
    L::IdentityObservation identity;
    L::ActionOptions action;
    O::LichuanFeedbackCalibration calibration;
    unsigned answered = 0;
    uint8_t mode = 1;
    uint16_t monitor = 0x0011;
    uint16_t abortUpload = 0;
    explicit Fixture() : native(r.owner), profile(native, facts), common(profile) {
        CHECK(native.open(r.current, L::SettingsModel::CL86_C, 1, r.now));
        r.turn(1);
        r.statusword = 0x8050;
        r.feedbackPosition = -49;
        r.acquire(0x0011, mode, 0, 0x1d);
        answered = r.wire.sentCount;
        identity = TestIdentity::measured(r.current, r.now);
        action = r.policy();
        facts.state = &r.state;
        facts.identity = &identity;
        facts.actionOptions = &action;
        facts.readOptions = &action.service;
        facts.readStorage = &read;
        facts.maximumReadAgeUs = 100;
        calibration.record = 1; // Synthetic qualification, unrelated to command settings.
        calibration.binding = r.current.channel.binding;
        calibration.nodeGeneration = r.current.nodeGeneration;
        calibration.qualifiedUs = r.now;
        calibration.expiresUs = r.deadline;
        calibration.motorTurnsPerPositionUnit.numerator = -2;
        calibration.motorTurnsPerPositionUnit.denominator = 7;
        calibration.motorTurnsPerSecondPerRateUnit.numerator = 3;
        calibration.motorTurnsPerSecondPerRateUnit.denominator = 8;
        facts.feedbackCalibration = &calibration;
    }
    void turn(bool throughCommon, bool abortWrite = false) {
        r.turn(r.now + 1);
        if (throughCommon)
            common.service(r.now);
        else
            native.service(r.now);
        for (; answered < r.wire.sentCount; ++answered) {
            const M::Frame& f = r.wire.sent[answered];
            C::SdoTransfer transfer;
            transfer.channel = r.current.channel;
            transfer.index = frameIndex(f);
            transfer.subindex = f.data[3];
            if (isDownload(f)) {
                CHECK(transfer.index == 0x6060 || transfer.index == 0x6040);
                transfer.direction = C::SdoDirection::DOWNLOAD;
                if (transfer.index == 0x6060 && !abortWrite)
                    mode = f.data[4];
                if (transfer.index == 0x6040 && native.stopPath() == E::StopPath::BEST_EFFORT)
                    continue;
                r.wire.push(reply(transfer, 0x06090030u, abortWrite), r.now + 1);
            } else {
                transfer.direction = C::SdoDirection::UPLOAD;
                transfer.size = transfer.index == 0x6061 ? 1 :
                                transfer.index == 0x6064 || transfer.index == 0x606c ? 4 : 2;
                const bool abortRead = transfer.index == abortUpload;
                const uint32_t raw = abortRead ? 0x06090030u : r.raw(transfer, monitor, mode, 0, r.feedbackPosition);
                r.wire.push(reply(transfer, raw, abortRead), r.now + 1);
            }
        }
    }
};
void sameFrame(const M::Frame& a, const M::Frame& b) {
    CHECK(a.id == b.id && a.dlc == b.dlc && a.payloadLength == b.payloadLength &&
          a.extended == b.extended && a.rtr == b.rtr && a.fd == b.fd &&
          a.brs == b.brs && a.esi == b.esi && !std::memcmp(a.data, b.data, a.payloadLength));
}
void compareModeTraffic(bool abortWrite) {
    Fixture direct, table;
    const unsigned before = direct.answered;
    CHECK(direct.native.requestModeSelect(direct.r.state, direct.identity, 3, direct.action,
                                          direct.r.deadline, direct.r.now));
    CHECK(table.common.prepareModeSelect(M::AxisMode::VELOCITY, table.r.deadline, table.r.now));
    M::AxisOperationResult result;
    for (unsigned i = 0; i < 100; ++i) {
        direct.turn(false, abortWrite);
        table.turn(true, abortWrite);
        CHECK(table.common.inspect(M::AxisOperation::SELECT_VELOCITY, result));
        const L::ActionContext& action = direct.native.clearAction();
        CHECK(result.native.get<L::ActionContext>() == &table.native.clearAction());
        CHECK(!result.native.get<L::MoveContext>());
        CHECK(result.state == action.state && result.outcome == action.outcome &&
              result.operationId == action.operation && result.completion == action.completion &&
              result.execution == action.execution);
        CHECK(direct.r.wire.sentCount == table.r.wire.sentCount);
        if (result.state != M::ActionState::ACTIVE)
            break;
    }
    CHECK(result.outcome == (abortWrite ? M::ActionOutcome::PROTOCOL_REJECTED : M::ActionOutcome::OBSERVED));
    CHECK(direct.r.wire.sentCount == before + (abortWrite ? 1u : 8u));
    for (unsigned i = before; i < direct.r.wire.sentCount; ++i)
        sameFrame(direct.r.wire.sent[i], table.r.wire.sent[i]);
    CHECK(!table.common.inspect(M::AxisOperation::SELECT_HOMING, result));
}
void typedReads() {
    Fixture f;
    M::AxisFeedback feedback;
    feedback.actualPosition = M::Rational(123);
    CHECK(!f.common.getFeedback(feedback) && feedback.actualPosition.numerator == 123);
    f.r.feedbackVelocity = -22;
    unsigned before = f.answered;
    const O::LichuanFeedbackCalibration original = f.calibration;
    CHECK(f.common.prepareReadFeedback(f.r.deadline, f.r.now));
    f.calibration.motorTurnsPerPositionUnit.numerator = 5; // A later selection cannot reinterpret this read.
    f.calibration.record = 22;
    ++f.calibration.qualifiedUs;
    f.facts.feedbackCalibration = nullptr;
    CHECK(!f.common.prepareReadMode(f.r.deadline, f.r.now));
    for (unsigned i = 0; i < 10 && f.read.state == M::ReadState::ACTIVE; ++i)
        f.turn(true);
    CHECK(f.r.wire.sentCount == before + 2 && frameIndex(f.r.wire.sent[before]) == 0x6064 &&
          frameIndex(f.r.wire.sent[before + 1]) == 0x606c);
    CHECK(f.common.getFeedback(feedback));
    CHECK(feedback.actualPosition.numerator == 14 && feedback.actualPosition.denominator == 1 &&
          feedback.actualVelocity.numerator == -33 && feedback.actualVelocity.denominator == 4);
    M::AxisOperationResult result;
    CHECK(f.common.inspect(M::AxisOperation::READ_FEEDBACK, result));
    CHECK(result.native.get<L::ReadContext>() == &f.read && result.completion == M::ActionCompletion::OBSERVED &&
          result.execution == M::ActionExecution::ACKNOWLEDGED);
    const uint32_t feedbackId = result.operationId;
    const O::LichuanFeedbackCalibration* captured = f.profile.feedbackCalibration(feedbackId);
    CHECK(captured && captured != &f.calibration && captured->record == original.record &&
          captured->qualifiedUs == original.qualifiedUs && captured->expiresUs == original.expiresUs &&
          captured->motorTurnsPerPositionUnit.numerator == original.motorTurnsPerPositionUnit.numerator);
    CHECK(!f.profile.feedbackCalibration(feedbackId + 1));
    f.r.turn(f.r.now + 101);
    feedback.actualVelocity = M::Rational(777);
    CHECK(!f.common.getFeedback(feedback) && feedback.actualVelocity.numerator == 777);
    before = f.answered;
    f.mode = 0xff; // Unknown byte is retained by the native context.
    CHECK(f.common.prepareReadMode(f.r.deadline, f.r.now));
    CHECK(!f.profile.feedbackCalibration(feedbackId) && !f.profile.feedbackCalibration(f.read.operation));
    for (unsigned i = 0; i < 10 && f.read.state == M::ReadState::ACTIVE; ++i)
        f.turn(true);
    CHECK(f.r.wire.sentCount == before + 2 && frameIndex(f.r.wire.sent[before]) == 0x6041 &&
          frameIndex(f.r.wire.sent[before + 1]) == 0x6061);
    M::AxisMode mode = M::AxisMode::POSITION;
    CHECK(f.common.getMode(mode) && mode == M::AxisMode::UNKNOWN);
    CHECK(!f.common.getFeedback(feedback) && feedback.actualVelocity.numerator == 777);
    const uint32_t next = f.native.nextOperation();
    const unsigned sent = f.r.wire.sentCount;
    const M::Status refused = f.common.prepareHome(M::AxisHomeRequest(), f.r.deadline, f.r.now);
    CHECK(refused.code == M::Err::UNSUPPORTED && refused.detail == static_cast<int32_t>(M::HomeError::CAPABILITY));
    f.turn(true);
    CHECK(f.r.wire.sentCount == sent && f.native.nextOperation() == next);
}
void requireCurrentFeedbackCalibration() {
    Fixture f;
    const unsigned before = f.r.wire.sentCount;
    const uint32_t next = f.native.nextOperation();
    const O::LichuanFeedbackCalibration valid = f.calibration;
    const auto refuse = [&]() {
        CHECK(!f.common.prepareReadFeedback(f.r.deadline, f.r.now));
        CHECK(f.read.state == M::ReadState::EMPTY && f.native.nextOperation() == next);
        f.turn(true);
        CHECK(f.r.wire.sentCount == before);
        f.calibration = valid;
    };
    f.facts.feedbackCalibration = nullptr;
    CHECK(f.common.supports(M::AxisOperation::READ_FEEDBACK).code == M::Err::UNSUPPORTED);
    refuse();
    f.facts.feedbackCalibration = &f.calibration;
    f.calibration.record = 0;
    refuse();
    ++f.calibration.binding.configurationGeneration;
    refuse();
    ++f.calibration.nodeGeneration;
    refuse();
    f.calibration.qualifiedUs = f.r.now + 1;
    refuse();
    f.calibration.expiresUs = f.r.now;
    refuse();
    f.calibration.motorTurnsPerPositionUnit.numerator = 0;
    refuse();
    f.calibration.motorTurnsPerSecondPerRateUnit.denominator = 0;
    refuse();

    f.r.feedbackPosition = INT32_MIN;
    f.r.feedbackVelocity = INT32_MAX;
    f.calibration.motorTurnsPerPositionUnit.numerator = INT32_MIN;
    f.calibration.motorTurnsPerPositionUnit.denominator = UINT32_MAX;
    f.calibration.motorTurnsPerSecondPerRateUnit.numerator = INT32_MIN;
    f.calibration.motorTurnsPerSecondPerRateUnit.denominator = 1;
    const uint64_t expires = f.r.now + 25;
    f.calibration.expiresUs = expires;
    CHECK(f.common.prepareReadFeedback(f.r.deadline, f.r.now));
    CHECK(f.read.deadlineUs == expires);
    for (unsigned i = 0; i < 10 && f.read.state == M::ReadState::ACTIVE; ++i)
        f.turn(true);
    M::AxisFeedback value;
    CHECK(f.common.getFeedback(value) && value.actualPosition.numerator == INT64_C(4611686018427387904) &&
          value.actualPosition.denominator == UINT32_MAX &&
          value.actualVelocity.numerator == -INT64_C(4611686016279904256) && value.actualVelocity.denominator == 1);
    f.r.turn(expires);
    CHECK(!f.common.getFeedback(value) && value.actualPosition.denominator == UINT32_MAX);
}
void abortPartialRead() {
    Fixture f;
    f.abortUpload = 0x606c; // The second field rejects after the position upload succeeded.
    CHECK(f.common.prepareReadFeedback(f.r.deadline, f.r.now));
    M::AxisOperationResult result;
    const M::AxisOperation read = M::AxisOperation::READ_FEEDBACK;
    CHECK(f.common.inspect(read, result) && result.execution == M::ActionExecution::NOT_TRANSMITTED);
    f.common.service(f.r.now);
    CHECK(f.common.inspect(read, result) && result.state == M::ActionState::ACTIVE &&
          result.execution == M::ActionExecution::UNKNOWN);
    for (unsigned i = 0; i < 10 && f.read.state == M::ReadState::ACTIVE; ++i)
        f.turn(true);
    CHECK(f.common.inspect(read, result) && result.execution == M::ActionExecution::REJECTED &&
          result.state == M::ActionState::FAILED && result.outcome == M::ActionOutcome::PROTOCOL_REJECTED &&
          result.completion == M::ActionCompletion::NOT_OBSERVED);
    const L::ReadContext* context = result.native.get<L::ReadContext>();
    CHECK(context && context->values[0].valid && context->evidence.abortValid &&
          context->evidence.abortCode == 0x06090030u);
    M::AxisFeedback feedback;
    feedback.actualPosition = M::Rational(41);
    CHECK(!f.common.getFeedback(feedback) && feedback.actualPosition.numerator == 41);
}
E::StopPolicy policy(const Fixture& f) {
    E::StopPolicy result;
    result.options = f.action;
    result.deadlineUs = f.r.now + 3000;
    result.bestEffortDeadlineUs = result.deadlineUs;
    return result;
}
void missingStopInputsWithdrawOrdinaryWork(bool missingState) {
    Fixture f;
    const E::StopPolicy stop = policy(f);
    const unsigned before = f.r.wire.sentCount;
    CHECK(f.common.prepareModeSelect(M::AxisMode::VELOCITY, f.r.deadline, f.r.now));
    f.common.service(f.r.now); // Mode write is still queued locally.
    if (missingState) {
        f.facts.state = nullptr;
        f.facts.stop = &stop;
    }
    CHECK(!f.common.prepareStop(M::AxisStopKind::HALT, stop.deadlineUs, f.r.now));
    f.turn(true);
    CHECK(f.r.wire.sentCount == before && !f.native.stopActive());
    M::AxisOperationResult interrupted;
    CHECK(f.common.inspect(M::AxisOperation::SELECT_VELOCITY, interrupted) &&
          interrupted.state == M::ActionState::FAILED && interrupted.outcome == M::ActionOutcome::CANCELLED &&
          interrupted.execution == M::ActionExecution::NOT_TRANSMITTED);
    CHECK(!f.common.inspect(M::AxisOperation::HALT, interrupted));
}
void missingStopPolicyDuringRead() {
    Fixture f;
    const unsigned before = f.r.wire.sentCount;
    CHECK(f.common.prepareReadFeedback(f.r.deadline, f.r.now));
    f.common.service(f.r.now);
    f.turn(true); // First upload reached the wire, its response is still pending.
    CHECK(!f.common.prepareStop(M::AxisStopKind::QUICK_STOP, f.r.deadline, f.r.now));
    f.turn(true);
    f.turn(true);
    CHECK(f.r.wire.sentCount == before + 1 && f.read.state == M::ReadState::FAILED &&
          f.read.outcome == M::ReadOutcome::CANCELLED && f.read.values[0].valid && !f.read.values[1].valid);
}
void stopDuringRead(bool transmitted) {
    Fixture f;
    L::ReadContext empty;
    const E::StopPolicy stop = policy(f);
    f.facts.stop = &stop;
    f.facts.state = &empty;
    CHECK(f.common.prepareReadFeedback(f.r.deadline, f.r.now));
    f.common.service(f.r.now); // Queued for the next owner turn.
    if (transmitted)
        f.turn(true);
    CHECK(f.common.prepareStop(M::AxisStopKind::HALT, stop.deadlineUs, f.r.now));
    const uint32_t parent = f.native.stopRequestOperation();
    for (unsigned i = 0; i < 32 && (f.read.state == M::ReadState::ACTIVE || f.native.stopActive()); ++i)
        f.turn(true);
    CHECK(f.read.state == M::ReadState::FAILED && !f.native.busy());
    M::AxisOperationResult result;
    CHECK(f.common.inspect(M::AxisOperation::READ_FEEDBACK, result));
    CHECK(result.state == M::ActionState::FAILED && result.native.get<L::ReadContext>() == &f.read);
    CHECK(f.common.inspect(M::AxisOperation::HALT, result) && result.operationId == parent &&
          result.native.get<L::BestEffortStop>() == &f.native.bestEffort() &&
          result.outcome == M::ActionOutcome::STOP_SENT_UNCONFIRMED);
    CHECK(f.native.close());
    CHECK(f.native.open(f.r.current, L::SettingsModel::CL86_C, 1, f.r.now));
    CHECK(!f.common.inspect(M::AxisOperation::HALT, result) && result.operationId == parent &&
          result.outcome == M::ActionOutcome::STOP_SENT_UNCONFIRMED);
}
void sameBindingReopenEndsReadLifetime() {
    Fixture f;
    CHECK(f.common.prepareReadMode(f.r.deadline, f.r.now));
    for (unsigned i = 0; i < 16 && f.read.state == M::ReadState::ACTIVE; ++i)
        f.turn(true);
    M::AxisMode mode = M::AxisMode::UNKNOWN;
    CHECK(f.common.getMode(mode) && mode == M::AxisMode::POSITION);
    CHECK(f.native.close());
    CHECK(f.native.open(f.r.current, L::SettingsModel::CL86_C, 1, f.r.now));
    CHECK(!f.common.getMode(mode) && mode == M::AxisMode::POSITION);
}
void modeWriteRetiresEarlierDisplay(bool abortWrite) {
    Fixture f;
    CHECK(f.common.prepareReadMode(f.r.deadline, f.r.now));
    for (unsigned i = 0; i < 16 && f.read.state == M::ReadState::ACTIVE; ++i)
        f.turn(true);
    M::AxisMode mode = M::AxisMode::UNKNOWN;
    CHECK(!f.common.prepareModeSelect(M::AxisMode::UNKNOWN, f.r.deadline, f.r.now));
    CHECK(f.common.getMode(mode) && mode == M::AxisMode::POSITION);
    const uint32_t original = f.read.operation;
    CHECK(f.common.prepareModeSelect(M::AxisMode::VELOCITY, f.r.deadline, f.r.now));
    f.common.service(f.r.now); // The write is queued, with no reply or clock tick since the old read.
    mode = M::AxisMode::HOMING;
    CHECK(!f.common.getMode(mode) && mode == M::AxisMode::HOMING);
    for (unsigned i = 0; i < 64 && f.native.clearActive(); ++i)
        f.turn(true, abortWrite);
    CHECK(f.native.clearAction().outcome ==
          (abortWrite ? M::ActionOutcome::PROTOCOL_REJECTED : M::ActionOutcome::OBSERVED));
    CHECK(!f.common.getMode(mode) && mode == M::AxisMode::HOMING);
    M::AxisOperationResult history;
    CHECK(f.common.inspect(M::AxisOperation::READ_MODE, history) && history.operationId == original &&
          history.native.get<L::ReadContext>() == &f.read && history.outcome == M::ActionOutcome::OBSERVED);
    CHECK(f.common.prepareReadMode(f.r.deadline, f.r.now));
    for (unsigned i = 0; i < 16 && f.read.state == M::ReadState::ACTIVE; ++i)
        f.turn(true);
    CHECK(f.common.getMode(mode) && mode == (abortWrite ? M::AxisMode::POSITION : M::AxisMode::VELOCITY));
}
void establishPredecessor(Fixture& f) {
    // Establish the fixture's separate acknowledged predecessor and take fresh state on that reservation.
    C::SdoTransfer word;
    word.channel = f.r.current.channel;
    word.request = word.operation = f.native.beginOperation(f.r.deadline, f.r.now);
    word.step = 1;
    word.index = 0x6040;
    word.direction = C::SdoDirection::DOWNLOAD;
    word.size = 2;
    word.data[0] = 0x0f;
    word.deadlineUs = f.r.deadline;
    word.queueTimeoutUs = word.responseTimeoutUs = 100;
    CHECK(f.native.admitPrepared(word, f.r.now) == O::BusAdmission::ACCEPTED);
    f.turn(true);
    f.turn(true);
    C::SdoCompletion acknowledged;
    CHECK(f.native.settle(acknowledged) && f.native.latestControl());
    f.monitor = 4;
    f.r.statusword = 7;
    f.r.operation = word.operation;
    f.r.turn(f.r.now + 1);
    f.r.acquire(f.monitor, 1, 0, 0x0c);
    f.answered = f.r.wire.sentCount;
    f.facts.state = &f.r.state;
}
void subsequentSequencedStop() {
    Fixture f;
    L::ReadContext empty;
    E::StopPolicy stop = policy(f);
    stop.deadlineUs = stop.bestEffortDeadlineUs = f.r.now + 1;
    f.facts.stop = &stop;
    f.facts.state = &empty;
    CHECK(f.common.prepareStop(M::AxisStopKind::HALT, stop.deadlineUs, f.r.now));
    f.turn(true); // Cutoff before TX. The route remains available for a different operation.
    M::AxisOperationResult earlier;
    CHECK(f.common.inspect(M::AxisOperation::HALT, earlier));
    CHECK(earlier.state == M::ActionState::FAILED && earlier.execution == M::ActionExecution::NOT_TRANSMITTED);
    CHECK(earlier.native.get<L::BestEffortStop>() == &f.native.bestEffort());
    establishPredecessor(f);
    stop = policy(f);
    CHECK(f.common.prepareStop(M::AxisStopKind::QUICK_STOP, stop.deadlineUs, f.r.now));
    CHECK(f.native.stopPath() == E::StopPath::CONFIRMED);
    M::AxisOperationResult latest, preserved;
    CHECK(f.common.inspect(M::AxisOperation::QUICK_STOP, latest) && latest.native.get<L::ActionContext>());
    CHECK(f.common.inspect(M::AxisOperation::HALT, preserved) && preserved.operationId == earlier.operationId &&
          preserved.outcome == earlier.outcome && preserved.execution == earlier.execution &&
          preserved.native.get<L::BestEffortStop>() == &f.native.bestEffort());
}
void overwrittenFallback() {
    Fixture f;
    establishPredecessor(f);
    E::StopPolicy stop = policy(f);
    stop.deadlineUs = f.r.now + 1; // The sequenced word expires before handoff. Its fallback still has time.
    f.facts.stop = &stop;
    CHECK(f.common.prepareStop(M::AxisStopKind::HALT, stop.deadlineUs, f.r.now));
    CHECK(f.native.stopPath() == E::StopPath::CONFIRMED);
    for (unsigned i = 0; i < 12 && f.native.stopActive(); ++i)
        f.turn(true);
    M::AxisOperationResult result;
    CHECK(f.common.inspect(M::AxisOperation::HALT, result) && result.execution == M::ActionExecution::UNKNOWN &&
          result.outcome == M::ActionOutcome::STOP_SENT_UNCONFIRMED &&
          result.native.get<L::BestEffortStop>() == &f.native.bestEffort());
    const uint32_t first = result.operationId;
    CHECK(f.native.stopAction(L::StopKind::HALT).execution == M::ActionExecution::NOT_TRANSMITTED);
    L::ReadContext noHistory;
    f.facts.state = &noHistory;
    stop = policy(f);
    CHECK(f.common.prepareStop(M::AxisStopKind::QUICK_STOP, stop.deadlineUs, f.r.now));
    CHECK(f.common.inspect(M::AxisOperation::QUICK_STOP, result) && result.operationId != first &&
          result.native.get<L::BestEffortStop>() == &f.native.bestEffort());
    const uint32_t second = result.operationId;
    CHECK(!f.common.inspect(M::AxisOperation::HALT, result) && result.operationId == second);
}
} // namespace
int main() {
    compareModeTraffic(false);
    compareModeTraffic(true);
    typedReads();
    requireCurrentFeedbackCalibration();
    abortPartialRead();
    missingStopInputsWithdrawOrdinaryWork(true);
    missingStopInputsWithdrawOrdinaryWork(false);
    missingStopPolicyDuringRead();
    stopDuringRead(false);
    stopDuringRead(true);
    sameBindingReopenEndsReadLifetime();
    modeWriteRetiresEarlierDisplay(false);
    modeWriteRetiresEarlierDisplay(true);
    subsequentSequencedStop();
    overwrittenFallback();
    std::printf("%u checks passed\n", checks);
}
