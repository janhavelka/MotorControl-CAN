// SPDX-License-Identifier: MIT
#include "LichuanAxisSession.h"
#include <MotorControlCAN/profiles/lichuan_c/State.h>
#include <type_traits>

namespace MotorControlCANExample {
using MotorControlCANOwner::BusAdmission;
using MotorControlCANOwner::BusRequest;
using MotorControlCANOwner::Completion;
using MotorControlCANOwner::CompletionReason;
using MotorControlCANOwner::RequestId;
using MotorControlCANOwner::Sequence;
using MotorControlCANOwner::SequenceId;
namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;
namespace L = MotorControlCAN::LICHUAN_C;
M::ActionOutcome readActionOutcome(M::ReadOutcome outcome) noexcept {
    switch (outcome) {
    case M::ReadOutcome::NONE: return M::ActionOutcome::NONE;
    case M::ReadOutcome::SUCCESS: return M::ActionOutcome::OBSERVED;
    case M::ReadOutcome::REPLY_ERROR: return M::ActionOutcome::REPLY_ERROR;
    case M::ReadOutcome::PROTOCOL_REJECTED: return M::ActionOutcome::PROTOCOL_REJECTED;
    case M::ReadOutcome::TRANSPORT_ERROR: return M::ActionOutcome::TRANSPORT_ERROR;
    case M::ReadOutcome::CANCELLED: return M::ActionOutcome::CANCELLED;
    case M::ReadOutcome::DEADLINE: return M::ActionOutcome::DEADLINE;
    case M::ReadOutcome::SERVICE_TIMEOUT: return M::ActionOutcome::SERVICE_TIMEOUT;
    case M::ReadOutcome::INVALIDATED: return M::ActionOutcome::INVALIDATED;
    }
    return M::ActionOutcome::INVALIDATED;
}
bool sameDownload(const C::SdoTransfer& a, const C::SdoTransfer& b) noexcept {
    if (a.direction != C::SdoDirection::DOWNLOAD || b.direction != a.direction ||
        !a.size || a.size > sizeof a.data || a.size != b.size ||
        !M::sameBinding(a.channel.binding, b.channel.binding) ||
        a.channel.clientToServerId != b.channel.clientToServerId ||
        a.channel.serverToClientId != b.channel.serverToClientId ||
        a.operation != b.operation || a.request != b.request || a.step != b.step ||
        a.index != b.index || a.subindex != b.subindex || a.uploadSize != b.uploadSize ||
        a.readEffect != b.readEffect || a.allowSegmentedUpload != b.allowSegmentedUpload ||
        a.requirePreOperational != b.requirePreOperational ||
        a.requireUploadReview != b.requireUploadReview || a.deadlineUs != b.deadlineUs ||
        a.noDeadline != b.noDeadline || a.responseTimeoutUs != b.responseTimeoutUs)
        return false;
    for (unsigned i = 0; i < a.size; ++i)
        if (a.data[i] != b.data[i])
            return false;
    return true;
}
namespace {
// Constant initialization keeps the checked empty views out of per-axis RAM and avoids
// local-static guards. They are never passed to a mutating lifecycle function.
constexpr L::VelocityContext EMPTY_VELOCITY{};
constexpr L::HomeContext EMPTY_HOME{};
static_assert(std::is_trivially_destructible<L::VelocityContext>::value &&
                  std::is_trivially_destructible<L::HomeContext>::value,
              "shared motion contexts must need no destruction work");
// A retained HALT observation must still name the same captured quantities if an escalation uses it.
bool sameStopProjection(const L::ReadContext& projection, const L::ActionContext& halt) {
    const L::StateObservation* blocks[] = {&halt.statusObservation, &halt.monitorObservation};
    for (const auto* block : blocks) {
        for (unsigned f = 0; f < block->fieldCount; ++f) {
            const auto& wanted = block->fields[f];
            bool found = false;
            for (unsigned p = 0; p < projection.count; ++p) {
                const auto& value = projection.values[p];
                const auto& seen = value.provenance;
                if (value.valid && wanted.index == seen.index && wanted.cobId == seen.cobId &&
                    wanted.earliestUs == seen.earliestUs && wanted.mappingGeneration == seen.mappingGeneration &&
                    wanted.evidenceId == seen.evidenceId) {
                    found = true;
                    break;
                }
            }
            if (!found)
                return false;
        }
    }
    return true;
}
bool isControlWrite(const C::SdoTransfer& t) {
    return t.direction == C::SdoDirection::DOWNLOAD && t.index == 0x6040 && !t.subindex && t.size == 2;
}
bool isPositionParameter(const C::SdoTransfer& t) {
    return t.direction == C::SdoDirection::DOWNLOAD && !t.subindex && t.size == 4 &&
           (t.index == 0x607a || t.index == 0x6081 || t.index == 0x6083 || t.index == 0x6084);
}
bool positionPulseAllowed(const L::AxisReservation& reservation, const C::SdoTransfer& t,
                          uint64_t now, uint64_t maxAge) {
    if (t.index != 0x6081)
        return true;
    const uint32_t rpm = uint32_t(t.data[0]) | (uint32_t(t.data[1]) << 8) |
                         (uint32_t(t.data[2]) << 16) | (uint32_t(t.data[3]) << 24);
    return L::checkPulseRate(reservation, rpm, now, maxAge).isOk();
}
uint16_t word(const C::SdoTransfer& t) {
    return uint16_t(t.data[0] | (uint16_t(t.data[1]) << 8));
}
// A documented mode selection (1, 3 or 6, as prepareModeSelect writes it) is no motion write: the mode
// select needs a not-enabled report and settles on 6061 (prompt 57). Undocumented codes still count.
bool isModeSelectWrite(const C::SdoTransfer& t) {
    return t.direction == C::SdoDirection::DOWNLOAD && t.index == 0x6060 && !t.subindex &&
           t.size == 1 && (t.data[0] == 1 || t.data[0] == 3 || t.data[0] == 6);
}
bool sameRequest(RequestId a, RequestId b) {
    return a.owner == b.owner && a.slot == b.slot && a.generation == b.generation;
}
bool sameSequence(SequenceId a, SequenceId b) {
    return a.owner == b.owner && a.slot == b.slot && a.generation == b.generation;
}
bool overlaps(const void* a, size_t aSize, const void* b, size_t bSize) {
    const uintptr_t first = reinterpret_cast<uintptr_t>(a), second = reinterpret_cast<uintptr_t>(b);
    return first <= second ? second - first < aSize : first - second < bSize;
}
const char* const CLEAR_BLOCKED =
    "an earlier clear's value 1 may still be held; only a stop is admitted";
const char* const FAULT_BLOCKED =
    "a drive fault was reported on this session: no move, enable or counter clear is admitted";
} // namespace

const L::VelocityContext& AxisSession::velocityAction() const noexcept {
    return motionKind_ == MotionStorageKind::VELOCITY ? motion_.velocity : EMPTY_VELOCITY;
}
const L::HomeContext& AxisSession::homeAction() const noexcept {
    return motionKind_ == MotionStorageKind::HOME ? motion_.home : EMPTY_HOME;
}
bool AxisSession::motionStorageReusable() const noexcept {
    // A terminal home can still owe owner-coordinate synchronization or a stop terminal.
    // A new ordinary context must not erase those debts merely because busy() is false.
    return motionKind_ != MotionStorageKind::HOME ||
           (!homeStopOperation_ &&
            (!motion_.home.coordinatesInvalidated ||
             M::sameBinding(target_.channel.binding, homeTarget_.channel.binding)));
}

// The owner refuses a time before its own last one, so a session call at such a time would fail part
// way through, after this session had already changed.
uint64_t AxisSession::latestUs() const noexcept {
    const uint64_t owner = owner_.lastTimeUs();
    return owner > lastUs_ ? owner : lastUs_;
}
void AxisSession::dropControl() noexcept {
    controlPresent_ = false;
    suspended_ = RequestId();
    positionParameter_ = RequestId();
}
bool AxisSession::followHostConfiguration(const M::Binding& next, uint64_t now) noexcept {
    if (!open_ || busy() || now < latestUs() || !usable() ||
        !owner_.advanceConfiguration(sequence_, next, now))
        return false;
    dropControl();
    target_.channel.binding = next;
    reservation_.target.channel.binding = next;
    lastUs_ = now;
    return true;
}
// A download that closed with no frame able to have left changed nothing on the drive, so the word
// it withdrew is the latest again, unless a stop has taken over since.
void AxisSession::keepUnsentControl(const C::SdoCompletion& terminal) noexcept {
    if (!suspended_.owner || !sameRequest(suspended_, pending_))
        return;
    suspended_ = RequestId();
    if (!terminal.transmissionPossible && !stopActive()) {
        controlPresent_ = true;
        lastWriteUs_ = suspendedWriteUs_;
        withdrawIfStale();
    }
}

bool AxisSession::open(const L::ReadTarget& target, L::SettingsModel model, uint8_t producer,
                       uint64_t now) noexcept {
    if (open_ || now < latestUs() || !target.nodeGeneration ||
        !C::validateSdoChannel(target.channel))
        return false;
    M::Generation node = 0;
    uint32_t sessions = 0;
    if (!owner_.nodeEpochs(target.channel.binding, node, sessions) || node != target.nodeGeneration)
        return false;
    // A route with no usable reservation still opens: only the best-effort branch needs none.
    SequenceId held;
    const bool adopted = owner_.findSequence(target.channel.binding, held);
    const bool taken =
        !adopted && owner_.beginSequence(target.channel.binding, producer, now, held);
    const Sequence* s = adopted || taken ? owner_.sequence(held) : nullptr;
    if (s && s->nodeGeneration != target.nodeGeneration) {
        if (taken)
            owner_.releaseSequence(held);
        return false;
    }
    target_ = target;
    admissionPdo_ = stopAdmissionPdo_ = false;
    sequence_ = s ? held : SequenceId();
    velocityFaultWindow_ = false;
    reservation_ = L::AxisReservation();
    reservation_.target = target;
    reservation_.model = model;
    if (s) {
        reservation_.owner = owner_.identity();
        reservation_.sequence = uint32_t(held.slot) + 1;
        reservation_.generation = held.generation;
        reservation_.acquiredUs = s->acquiredUs;
    }
    serverSessions_ = sessions;
    controllerEpoch_ = owner_.controllerEpoch();
    pending_ = urgent_ = superseded_ = RequestId();
    dropControl();
    recoveryUsed_ = false;
    L::resetAction(stops_[0]);
    L::resetAction(stops_[1]);
    L::resetAction(enable_);
    guard_ = WordSevenGuard();
    guardParent_ = 0;
    enableWithdrawn_ = M::ActionOutcome::NONE;
    // moveFenced_ stays: reopening cannot show that an earlier move's motion ended. Only a checked stop
    // or acknowledgeStandstill after this reopen clears it.
    checkedStopPresent_ = false;
    L::resetMove(move_);
    L::resetMove(replacement_);
    replacementActive_ = false;
    if (motionKind_ != MotionStorageKind::HOME) {
        L::resetVelocity(motion_.velocity);
        motionKind_ = MotionStorageKind::EMPTY;
    }
    // Retain the last terminal home and its partial effects across reopen. Only a new
    // validated home request replaces that record; opening cannot reconcile a write.
    homeReservation_ = reservation_;
    homeTarget_ = target;
    homeAxis_ = nullptr;
    homeReference_ = nullptr;
    homeWithdrawn_ = M::HomeInterruption::NONE;
    homeRefusal_ = M::Status();
    homeStopOperation_ = 0;
    // homeNeedsStop_ survives reopen; opening does not establish that a home ended.
    velocityAxis_ = nullptr;
    velocityWithdrawn_ = M::VelocityInterruption::NONE;
    velocityRefusal_ = M::Status();
    scheduledVelocityStop_ = false;
    // velocityNeedsStop_ survives reopen: no new wire observation has settled it.
    L::resetRead(moveReads_[0]);
    L::resetRead(moveReads_[1]);
    moveRead_ = 0;
    moveComplete_ = 1;
    moveWithdrawn_ = M::MoveInterruption::NONE;
    moveRefusal_ = M::Status();
    moveAxis_ = nullptr;
    moveReference_ = nullptr;
    // clearBlocked_ stays: reopening cannot show that the drive's 2301 or 2302 returned to 0.
    // faultBlocked_ stays too: reopening cannot show that the reported fault left the drive
    // enabled. Only acknowledgeFaultCleared on reads of this or a later open clears it.
    L::resetAction(clear_);
    clearTarget_ = target;
    clearAxis_ = nullptr;
    clearReference_ = nullptr;
    clearWithdrawn_ = M::ActionOutcome::NONE;
    bestEffort_ = firstBestEffort_ = L::BestEffortStop();
    bestEffortRequest_ = 0;
    sequencedFallback_[0] = sequencedFallback_[1] = false;
    openedAfterOperation_ = operation_;
    path_ = StopPath::NONE;
    ownsReservation_ = taken;
    open_ = true;
    lastUs_ = now;
    return true;
}
bool AxisSession::closeDropsStopEvidence() const noexcept {
    // The negated conditions are withdrawIfStale's: a word on a reservation that is no longer usable,
    // or from before a controller recovery, is withdrawn at the next request and supports no stop, so
    // closing then loses nothing. QUICK_STOP admits every HALT predecessor and also 010F.
    return controlPresent_ && usable() && owner_.controllerEpoch() == controllerEpoch_ &&
           L::stopPredecessorAllowed(word(control_.transfer), L::StopKind::QUICK_STOP);
}
bool AxisSession::close() noexcept {
    if (!open_ || busy() || (ownsReservation_ && !owner_.releaseSequence(sequence_)))
        return false;
    open_ = false;
    dropControl();
    path_ = StopPath::NONE;
    return true;
}
bool AxisSession::usable() const noexcept {
    const Sequence* s = open_ && sequence_.owner ? owner_.sequence(sequence_) : nullptr;
    return s && s->nodeGeneration == target_.nodeGeneration &&
           M::sameBinding(s->binding, target_.channel.binding);
}
void AxisSession::withdrawIfStale() noexcept {
    if ((controlPresent_ || suspended_.owner) &&
        (!usable() || owner_.controllerEpoch() != controllerEpoch_))
        dropControl();
}
uint32_t AxisSession::beginOperation(uint64_t deadline, uint64_t now) noexcept {
    if (now < latestUs() || !usable() || busy())
        return 0;
    const uint32_t current = owner_.sequence(sequence_)->operation;
    const uint32_t next = current > operation_ ? current : operation_;
    if (next == UINT32_MAX || !owner_.beginOperation(sequence_, next + 1, deadline, now))
        return 0;
    operation_ = next + 1;
    lastUs_ = now;
    return operation_;
}
BusAdmission AxisSession::admitPrepared(const C::SdoTransfer& transfer, uint64_t now) noexcept {
    if (now < latestUs() || !open_ || busy())
        return BusAdmission::INVALID;
    return admitWork(transfer, now);
}
BusAdmission AxisSession::admitPositionChangeParameter(const C::SdoTransfer& transfer,
                                                        uint32_t experiment, uint64_t now,
                                                        uint64_t maximumSubdivisionAgeUs) noexcept {
    const Sequence* sequence = usable() ? owner_.sequence(sequence_) : nullptr;
    if (!experiment || now < latestUs() || !open_ || busy() || !sequence ||
        !isPositionParameter(transfer) || !positionPulseAllowed(reservation_, transfer, now, maximumSubdivisionAgeUs) ||
        transfer.operation != sequence->operation ||
        !controlPresent_ || !isControlWrite(control_.transfer) || word(control_.transfer) != 0x001f ||
        control_.outcome != C::SdoOutcome::SUCCESS || !control_.protocolAcknowledged ||
        !control_.transmissionPossible || control_.effectUncertain ||
        control_.nodeGeneration != target_.nodeGeneration || owner_.controllerEpoch() != controllerEpoch_)
        return BusAdmission::INVALID;
    const BusAdmission admitted = admitPrepared(transfer, now);
    if (admitted == BusAdmission::ACCEPTED) {
        positionParameter_ = pending_;
        positionSubdivisionAgeUs_ = maximumSubdivisionAgeUs;
    }
    return admitted;
}
BusAdmission AxisSession::admitWork(const C::SdoTransfer& transfer, uint64_t now) noexcept {
    BusRequest work;
    work.sequence = sequence_;
    work.transfer = transfer;
    RequestId id;
    const BusAdmission admission = owner_.admit(work, now, id);
    if (admission == BusAdmission::ACCEPTED) {
        pending_ = id;
        pendingWork_ = transfer;
        lastUs_ = now;
        if (transfer.direction == C::SdoDirection::DOWNLOAD) {
            if (transfer.index == 0x6060 && !transfer.subindex)
                lastModeWriteOperation_ = transfer.operation;
            if (motionKind_ == MotionStorageKind::VELOCITY && transfer.operation != motion_.velocity.operation &&
                !scheduledVelocityStop_)
                velocityFaultWindow_ = false;
            if (transfer.index == 0x2201 && !transfer.subindex)
                reservation_.subdivision = L::PulseSubdivision();
            suspendedWriteUs_ = lastWriteUs_;
            lastWriteUs_ = now;
            const bool present = controlPresent_;
            dropControl();
            if (present)
                suspended_ = id; // Its terminal decides whether control_ is the latest again.
            motionWritten_ |= !isModeSelectWrite(transfer);
        }
    }
    return admission;
}
bool AxisSession::settle(C::SdoCompletion& output) noexcept {
    return guard_.state != WordSevenGuardState::READING && !enableActive() && !moveActive() && !velocityActive() && !homeActive() &&
           !clearActive() && takeTerminal(output);
}
BusAdmission AxisSession::admitPreparedSetting(const C::SdoTransfer& t, uint64_t now) noexcept {
    const uint16_t value = uint16_t(t.data[0] | (uint16_t(t.data[1]) << 8));
    const bool heartbeat = t.index == 0x1017 && !t.subindex && t.size == 2 && value == 1000;
    const bool type = t.index == 0x1800 && t.subindex == 2 && t.size == 1 && (t.data[0] == 1 || t.data[0] == 255);
    const bool timer = t.index == 0x1800 && t.subindex == 5 && t.size == 2 && (value == 0 || value == 100);
    if (t.direction != C::SdoDirection::DOWNLOAD || (!heartbeat && !type && !timer)) return BusAdmission::INVALID;
    const auto admission = admitPrepared(t,now);
    if (admission == BusAdmission::ACCEPTED) owner_.noteReviewedSetting(pending_);
    return admission;
}
BusAdmission AxisSession::repeatPreparedSetting(RequestId previous, uint64_t now, SequenceId& sequence,
                                                RequestId& next) noexcept {
    if (!usable() || now < latestUs() || previous.owner != pending_.owner || previous.slot != pending_.slot ||
        previous.generation != pending_.generation || !pending_.owner || stopActive() || urgent_.owner ||
        enableActive() || moveActive() || velocityActive() || homeActive() || clearActive() ||
        pendingWork_.direction != C::SdoDirection::DOWNLOAD || pendingWork_.index == 0x6040)
        return BusAdmission::INVALID;
    const BusAdmission admission = owner_.admitRepeat(previous,M::RetryClass::IDEMPOTENT_SETTING,nullptr,now,sequence,next);
    if (admission == BusAdmission::ACCEPTED) {
        if (suspended_.owner && suspended_.generation == previous.generation) suspended_ = next;
        pending_ = next;
        lastUs_ = lastWriteUs_ = now;
    }
    return admission;
}
bool AxisSession::takeTerminal(C::SdoCompletion& output) noexcept {
    const Completion* terminal = owner_.result(pending_);
    if (!terminal)
        return false;
    const C::SdoCompletion copy = terminal->service;
    // Only these owned in-motion parameter writes preserve the known last controlword. Their
    // acknowledgement does not establish the parameter's motion effect, but no 6040 was written.
    // Unknown/aborted writes keep the conservative ordinary-write rule and force stop fallback.
    const bool ownedParameter =
        (sameRequest(positionParameter_, pending_) && positionParameter_.owner &&
         isPositionParameter(copy.transfer)) ||
        (velocityActive() && motion_.velocity.phase == L::VelocityPhase::CHANGE &&
         copy.transfer.operation == motion_.velocity.operation && copy.transfer.index == 0x60ff) ||
        (moveActive() && activeMove().relation.originalOperationId &&
         activeMove().phase == L::MovePhase::PARAMETERS &&
         copy.transfer.operation == activeMove().operation);
    const Sequence* before = owner_.sequence(sequence_);
    const bool restoreControl =
        ownedParameter && suspended_.owner && sameRequest(suspended_, pending_) &&
        sameDownload(copy.transfer, pendingWork_) && copy.outcome == C::SdoOutcome::SUCCESS &&
        copy.protocolAcknowledged && copy.transmissionPossible && !copy.effectUncertain &&
        copy.nodeGeneration == target_.nodeGeneration && before &&
        before->operation == copy.transfer.operation && !stopActive() &&
        owner_.controllerEpoch() == controllerEpoch_;
    if (!owner_.release(pending_))
        return false;
    keepUnsentControl(copy);
    if (restoreControl)
        controlPresent_ = true;
    positionParameter_ = RequestId();
    pending_ = RequestId();
    if (copy.transfer.direction == C::SdoDirection::DOWNLOAD && copy.transmissionPossible && copy.completedUs > lastWriteUs_)
        lastWriteUs_ = copy.completedUs;
    const Sequence* s = owner_.sequence(sequence_);
    if (copy.transfer.index == 0x2201 && !copy.transfer.subindex &&
        copy.transfer.direction == C::SdoDirection::UPLOAD && s && s->operation == copy.transfer.operation) {
        reservation_.subdivision = L::PulseSubdivision();
        L::rememberPulseSubdivision(reservation_, copy);
    }
    if (velocityFaultWindow_ && motionKind_ == MotionStorageKind::VELOCITY && usable() &&
        copy.transfer.index == 0x603f && !copy.transfer.subindex &&
        copy.transfer.direction == C::SdoDirection::UPLOAD && copy.transfer.uploadSize == C::SdoUploadSize::EXACT &&
        copy.transfer.size == 2 && copy.outcome == C::SdoOutcome::SUCCESS && copy.protocolAcknowledged &&
        copy.transmissionPossible && copy.size == 2 && copy.nodeGeneration == target_.nodeGeneration &&
        owner_.matchesChannel(copy.transfer.channel, target_.nodeGeneration))
        L::noteVelocityFault(motion_.velocity, target_, uint16_t(copy.data[0] | (uint16_t(copy.data[1]) << 8)),
                             copy.admittedUs, copy.completedUs);
    // A write settling after a stop was admitted is older intent, not the latest word.
    if (copy.outcome == C::SdoOutcome::SUCCESS && isControlWrite(copy.transfer) && s &&
        s->operation == copy.transfer.operation && !stopActive()) {
        control_ = copy;
        controlPresent_ = true;
        suspended_ = RequestId();
        controllerEpoch_ = owner_.controllerEpoch();
    }
    // A reviewed mode-selection write without acknowledgement leaves its effect unknown.
    motionWritten_ |= isModeSelectWrite(copy.transfer) && copy.outcome != C::SdoOutcome::SUCCESS &&
                      copy.effectPossible;
    output = copy;
    return true;
}
M::Status AxisSession::requestEnable(const L::ReadContext& state, const L::IdentityObservation& identity,
                                     const L::EnableEvidence& evidence,
                                     const L::ActionOptions& options, uint64_t deadline,
                                     uint64_t now) noexcept {
    const int32_t stateError = static_cast<int32_t>(M::ActionError::STATE);
    if (now < latestUs())
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ActionError::TIME),
                         "time is behind this session's or the owner's last time");
    if (!open_ || !usable())
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ActionError::TARGET),
                         "no usable reservation for an enable");
    if (busy())
        return M::Status(M::Err::INVALID_CONFIG, stateError, "axis is busy");
    if (clearBlocked_)
        return M::Status(M::Err::INVALID_CONFIG, stateError, CLEAR_BLOCKED);
    if (faultBlocked_)
        return M::Status(M::Err::INVALID_CONFIG, stateError, FAULT_BLOCKED);
    if (velocityNeedsStop_ || homeNeedsStop_)
        return M::Status(M::Err::INVALID_CONFIG, stateError, "an earlier motion operation needs a checked stop");
    // A measured enable judges the fresh report alone (prompt 57): no per-boot history, no trial log. That
    // report must follow this session's latest write, or it shows a drive that may no longer exist.
    const bool measured = evidence.gate == L::EnableGate::MEASURED;
    if (measured) {
        L::StateObservation status, monitors;
        if (!L::getStateBlock(state, L::StateBlock::STATUS, target_, now, options.maximumAgeUs, status) ||
            !L::getStateBlock(state, L::StateBlock::MONITORS, target_, now, options.maximumAgeUs, monitors) ||
            status.window.earliestUs < lastWriteUs_ || monitors.window.earliestUs < lastWriteUs_)
            return M::Status(M::Err::INVALID_CONFIG, stateError,
                             "a measured enable needs a fresh report taken after this session's latest write");
    } else if (motionWritten_) {
        return M::Status(M::Err::INVALID_CONFIG, stateError,
                         "this session wrote to the drive; no fresh enable history remains");
    }
    const uint32_t next = nextOperation();
    if (!next)
        return M::Status(M::Err::INVALID_CONFIG, stateError, "IDS_EXHAUSTED: operation identities");
    const uint32_t last = next - 1;
    // Check everything before the owner moves; the context is written only once that succeeded. The latest
    // acknowledged controlword lets the library answer already enabled (fix round c): word 6 would drop the
    // holding torque of a drive this session enabled.
    const C::SdoCompletion* control = controlPresent_ ? &control_ : nullptr;
    const M::Status checked = L::validateEnable(enable_, reservation_, state, identity, evidence, last + 1, now,
                                                deadline, options, control);
    if (!checked)
        return checked;
    if (L::alreadyEnabled(reservation_, state, evidence, control, now)) {
        // Answered from the report alone. This new result has no word-seven follow-up.
        guard_ = WordSevenGuard();
        guardParent_ = 0;
        L::prepareEnable(enable_, reservation_, state, identity, evidence, last + 1, now, deadline, options, control);
        enableWithdrawn_ = M::ActionOutcome::NONE;
        lastUs_ = now;
        return M::Ok();
    }
    // After the library's checks, so that a closed gate or a zero trial reports as such.
    if (!measured && evidence.trial <= lastTrial_)
        return M::Status(M::Err::INVALID_CONFIG, stateError,
                         "this session has already consumed that trial identity");
    if (!owner_.beginOperation(sequence_, last + 1, deadline, now))
        return M::Status(M::Err::INVALID_CONFIG, stateError, "owner refused a new operation");
    // Same values as the check above, and only the owner moved, so this cannot refuse.
    L::prepareEnable(enable_, reservation_, state, identity, evidence, last + 1, now, deadline, options, control);
    operation_ = last + 1;
    armWordSevenGuard(identity, operation_, false);
    if (!measured)
        lastTrial_ = evidence.trial;
    enableWithdrawn_ = M::ActionOutcome::NONE;
    lastUs_ = now;
    return M::Ok();
}
uint32_t AxisSession::nextOperation() const noexcept {
    if (!usable())
        return 0;
    const uint32_t current = owner_.sequence(sequence_)->operation;
    const uint32_t last = current > operation_ ? current : operation_;
    return last == UINT32_MAX ? 0 : last + 1;
}
bool AxisSession::cancelEnable(uint64_t now, M::ActionOutcome reason) noexcept {
    if (now < latestUs() || !enableActive() ||
        (reason != M::ActionOutcome::CANCELLED && reason != M::ActionOutcome::DRIVE_FAULT))
        return false;
    lastUs_ = now;
    if (reason == M::ActionOutcome::DRIVE_FAULT)
        noteFault(now);
    withdrawEnable(reason, now);
    serviceWordSevenGuard(now);
    return true;
}
// A request in flight keeps the slot and settles into this context, so that its evidence survives.
// The first reason wins. With nothing in flight the enable ends at once. Otherwise the library
// records the withdrawal, so that the terminal is consumed as evidence and cannot complete it.
void AxisSession::withdrawEnable(M::ActionOutcome reason, uint64_t now) noexcept {
    if (!enableActive() || enableWithdrawn_ != M::ActionOutcome::NONE)
        return;
    enableWithdrawn_ = reason;
    if (pending_.owner && pendingWork_.direction == C::SdoDirection::DOWNLOAD && !owner_.result(pending_) && !owner_.mayHaveTransmitted(pending_))
        owner_.cancel(pending_, now);
    if (!pending_.owner)
        L::advanceAction(enable_, reservation_, reservation_.target, reason, now);
    else if (!L::noteActionWithdrawal(enable_, reservation_, reservation_.target, reason, now).isOk())
        L::noteActionWithdrawal(enable_, reservation_, reservation_.target,
                                M::ActionOutcome::INVALIDATED, now);
}
void AxisSession::serviceEnable(uint64_t now) noexcept {
    if (!enableActive())
        return;
    // As for a stop: the frozen reservation identifies this action, and real currentness is checked
    // below, so that a terminal is consumed with its evidence even after its route has gone.
    const L::ReadTarget& frozen = reservation_.target;
    if (pending_.owner) {
        C::SdoCompletion evidence;
        if (!takeTerminal(evidence))
            return;
        if (!L::advanceAction(enable_, reservation_, frozen, evidence, now).isOk())
            L::advanceAction(enable_, reservation_, frozen,
                             enableWithdrawn_ != M::ActionOutcome::NONE ? enableWithdrawn_
                                                                        : M::ActionOutcome::INVALIDATED,
                             now);
        if (!enableActive())
            return;
    }
    if (enableWithdrawn_ != M::ActionOutcome::NONE || now >= enable_.deadlineUs || !usable()) {
        L::advanceAction(enable_, reservation_, frozen,
                         now >= enable_.deadlineUs                 ? M::ActionOutcome::DEADLINE
                         : enableWithdrawn_ != M::ActionOutcome::NONE ? enableWithdrawn_
                                                                   : M::ActionOutcome::INVALIDATED,
                         now);
        return;
    }
    L::PreparedAction work;
    if (!L::nextAction(enable_, reservation_, frozen, now, work).isOk()) {
        L::advanceAction(enable_, reservation_, frozen, M::ActionOutcome::INVALIDATED, now);
        return;
    }
    if (!work.ready)
        return;
    const BusAdmission admission = admitWork(work.transfer, now);
    if (admission == BusAdmission::RESULTS_FULL)
        return; // Unsent, so the same work is simply offered again.
    if (admission != BusAdmission::ACCEPTED) {
        L::advanceAction(enable_, reservation_, frozen, M::ActionOutcome::INVALIDATED, now);
        return;
    }
    // As for a stop: nothing leaves before the next owner turn, so the notice is made here, and the
    // terminal refines it.
    if (enable_.phase == L::ActionPhase::COMMAND)
        L::noteActionTransmission(enable_, reservation_, frozen, now);
}
M::Status AxisSession::requestMove(const L::ReadContext& state, const L::IdentityObservation& identity,
                                   const L::MoveEvidence& evidence, const M::MoveRequest& request,
                                   const L::MoveProfile& profile, const L::DriverContext* stored,
                                   const M::AxisConfig& axis, const M::AxisReference* reference,
                                   const L::MoveOptions& options, uint64_t deadline,
                                   uint64_t now) noexcept {
    return startMove(MoveForm::ABSOLUTE, state, identity, evidence, request, profile, stored, axis,
                     reference, options, deadline, now);
}
M::Status AxisSession::requestMoveRelative(const L::ReadContext& state,
                                           const L::IdentityObservation& identity,
                                           const L::MoveEvidence& evidence,
                                           const M::MoveRequest& request,
                                           const L::MoveProfile& profile,
                                           const L::DriverContext* stored, const M::AxisConfig& axis,
                                           const M::AxisReference& reference,
                                           const L::MoveOptions& options, uint64_t deadline,
                                           uint64_t now) noexcept {
    return startMove(MoveForm::RELATIVE, state, identity, evidence, request, profile, stored, axis,
                     &reference, options, deadline, now);
}
M::Status AxisSession::requestMoveAngle(
    const L::ReadContext& state, const L::IdentityObservation& identity,
    const L::MoveEvidence& evidence, const M::MoveRequest& request, const L::MoveProfile& profile,
    const L::DriverContext* stored, const M::AxisConfig& axis, const M::AxisReference& reference,
    const L::MoveOptions& options, uint64_t deadline, uint64_t now) noexcept {
    return startMove(MoveForm::ANGLE, state, identity, evidence, request, profile, stored, axis,
                     &reference, options, deadline, now);
}
// One owner request path for all three forms. Relative and wrapped witnesses are never null here.
M::Status AxisSession::startMove(MoveForm form, const L::ReadContext& fallback,
                                 const L::IdentityObservation& identity,
                                 const L::MoveEvidence& evidence, const M::MoveRequest& request,
                                 const L::MoveProfile& profile, const L::DriverContext* stored,
                                 const M::AxisConfig& axis, const M::AxisReference* reference,
                                 const L::MoveOptions& options, uint64_t deadline,
                                 uint64_t now) noexcept {
    const int32_t stateError = static_cast<int32_t>(M::MoveError::STATE);
    if (now < latestUs())
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::MoveError::TIME),
                         "time is behind this session's or the owner's last time");
    if (!open_ || !usable())
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::MoveError::TARGET),
                         "no usable reservation for a move");
    if (busy())
        return M::Status(M::Err::INVALID_CONFIG, stateError, "axis is busy");
    const L::ReadContext& state = decisionState(fallback, L::DECISION_STOP | (options.limits ? L::DECISION_INPUTS : 0), now, options.maximumAgeUs);
    if (!decisionCurrent(state, now))
        return M::Status(M::Err::INVALID_CONFIG, 0, "TPDO decision route was withdrawn");
    if (faultBlocked_)
        return M::Status(M::Err::INVALID_CONFIG, stateError, FAULT_BLOCKED);
    if (velocityNeedsStop_ || homeNeedsStop_)
        return M::Status(M::Err::INVALID_CONFIG, stateError, "an earlier motion operation needs a checked stop");
    if (moveFenced_)
        return M::Status(M::Err::INVALID_CONFIG, stateError,
                         "an earlier trigger may still be moving the drive: new moves stay fenced");
    if (clearBlocked_)
        return M::Status(M::Err::INVALID_CONFIG, stateError, CLEAR_BLOCKED);
    withdrawIfStale();
    if (!controlPresent_)
        return M::Status(M::Err::INVALID_CONFIG, stateError, "no latest acknowledged controlword");
    // A reused read must be one this session retires on every move write, or a later reuse could
    // skip a value an earlier move changed.
    bool retained = false;
    for (unsigned i = 0; i < retainedCount_; ++i)
        retained |= stored && retained_[i] == stored;
    if (profile.setup == L::MoveSetup::REUSE_STORED && !retained)
        return M::Status(M::Err::INVALID_CONFIG, stateError,
                         "a reused profile read must be named with retainSettings");
    const uint32_t next = nextOperation();
    if (!next)
        return M::Status(M::Err::INVALID_CONFIG, stateError, "IDS_EXHAUSTED: operation identities");
    // Check everything before the owner moves; the context is written only once that succeeded.
    const M::Status checked =
        form == MoveForm::ANGLE
            ? L::validateMoveAngle(move_, reservation_, target_, state, control_, identity,
                                   evidence, request, profile, stored, axis, *reference, next, now,
                                   deadline, options)
        : form == MoveForm::RELATIVE
            ? L::validateMoveRelative(move_, reservation_, target_, state, control_, identity,
                                      evidence, request, profile, stored, axis, *reference, next,
                                      now, deadline, options)
            : L::validateMoveAbsolute(move_, reservation_, target_, state, control_, identity,
                                      evidence, request, profile, stored, axis, reference, next,
                                      now, deadline, options);
    if (!checked)
        return checked;
    if (!owner_.beginOperation(sequence_, next, deadline, now, options.noDeadline))
        return M::Status(M::Err::INVALID_CONFIG, stateError, "owner refused a new operation");
    // Same values as the check above, and only the owner moved, so this cannot refuse.
    if (form == MoveForm::ANGLE)
        L::prepareMoveAngle(move_, reservation_, target_, state, control_, identity, evidence,
                            request, profile, stored, axis, *reference, next, now, deadline,
                            options);
    else if (form == MoveForm::RELATIVE)
        L::prepareMoveRelative(move_, reservation_, target_, state, control_, identity, evidence,
                               request, profile, stored, axis, *reference, next, now, deadline,
                               options);
    else
        L::prepareMoveAbsolute(move_, reservation_, target_, state, control_, identity, evidence,
                               request, profile, stored, axis, reference, next, now, deadline,
                               options);
    replacementActive_ = false;
    admissionPdo_ = state.source == L::ReadSource::TPDO_DECISION;
    L::resetRead(moveReads_[0]);
    L::resetRead(moveReads_[1]);
    moveRead_ = 0;
    moveComplete_ = 1;
    moveWithdrawn_ = M::MoveInterruption::NONE;
    moveRefusal_ = M::Status();
    moveAxis_ = &axis;
    moveReference_ = reference;
    operation_ = next;
    lastUs_ = now;
    return M::Ok();
}
uint8_t AxisSession::decisionRecords(const C::PdoRecord* (&records)[4]) const noexcept {
    uint8_t count = 0;
    for (unsigned slot = 0; slot < C::SdoClient::PDO_ROUTES; ++slot) {
        const C::PdoRecord* record = owner_.pdo(uint8_t(slot));
        if (!record || !record->confirmed || !record->qualified ||
            record->map.route.layout.mapping.direction != C::PdoDirection::TPDO ||
            record->map.nodeGeneration != target_.nodeGeneration ||
            !M::sameBinding(record->map.route.binding, target_.channel.binding))
            continue;
        if (count == 4)
            return 0; // More current routes than this profile supports.
        records[count++] = record;
    }
    return count;
}

bool AxisSession::pdoCycle(L::ReadContext& output, uint8_t fields, uint32_t operation,
                           const L::ReadContext* previous, uint64_t now, uint64_t age, uint64_t earliestUs) const noexcept {
    const C::PdoRecord* records[4];
    const uint8_t count = decisionRecords(records);
    M::TimingPolicy settings;
    if (!count || !usable() || !owner_.timing(target_.channel.binding, settings))
        return false;
    if (settings.pdoAgeUs && (!age || settings.pdoAgeUs < age))
        age = settings.pdoAgeUs;
    uint64_t after = lastWriteUs_ > reservation_.acquiredUs ? lastWriteUs_ : reservation_.acquiredUs;
    if (earliestUs > after) after = earliestUs - 1; // Assembly requires strictly after this boundary.
    return L::assembleDecisionState(output, target_, operation, fields, records, count, after, previous, now, age).isOk();
}

bool AxisSession::decisionCurrent(const L::ReadContext& report, uint64_t now) const noexcept {
    if (report.source != L::ReadSource::TPDO_DECISION)
        return true;
    const C::PdoRecord* records[4];
    const uint8_t count = decisionRecords(records);
    return L::decisionRoutesCurrent(report, target_, records, count, now);
}

M::Status AxisSession::checkPdoAge(L::ReadSource source, uint64_t earliest, uint64_t now,
                                   int32_t error) const noexcept {
    if (source != L::ReadSource::TPDO_DECISION)
        return M::Ok();
    M::TimingPolicy timing;
    if (!owner_.timing(target_.channel.binding, timing) || earliest > now)
        return M::Status(M::Err::INVALID_CONFIG, error, "TPDO timing unavailable");
    if (M::ageGuardExceeded(earliest, now, timing.pdoAgeUs))
        return M::Status(M::Err::INVALID_CONFIG, error, "pdoAgeUs exceeded by decision evidence");
    return M::Ok();
}
M::Status AxisSession::decisionReusable(const L::ReadContext& report, uint64_t now, int32_t error) const noexcept {
    if (!decisionCurrent(report, now))
        return M::Status(M::Err::INVALID_CONFIG, error, "TPDO decision route was withdrawn");
    return checkPdoAge(report.source, report.startedUs, now, error);
}

const L::ReadContext& AxisSession::decisionState(const L::ReadContext& fallback, uint8_t fields,
                                                 uint64_t now, uint64_t age, uint64_t earliestUs) noexcept {
    if (!busy() && now >= latestUs() && pdoCycle(pdoRead_, fields, nextOperation(), nullptr, now, age, earliestUs))
        return pdoRead_;
    // A previous decision is history if assembly failed. Never fall back to yesterday's qualification.
    static const L::ReadContext empty;
    if (fallback.source == L::ReadSource::TPDO_DECISION)
        return empty;
    if (fields == L::DECISION_POSITION) {
        L::ReadWindow position;
        if (!L::validateDecisionBlock(fallback, L::StateBlock::FEEDBACK, target_, now, age, position, fields) ||
            position.earliestUs < lastWriteUs_ || position.earliestUs < reservation_.acquiredUs)
            return empty;
    }
    return fallback;
}

bool AxisSession::cancelMove(uint64_t now, M::MoveInterruption reason) noexcept {
    if (now < latestUs() || !moveActive() ||
        (reason != M::MoveInterruption::CANCELLED && reason != M::MoveInterruption::DRIVE_FAULT))
        return false;
    lastUs_ = now;
    if (reason == M::MoveInterruption::DRIVE_FAULT)
        noteFault(now);
    withdrawMove(reason, now);
    return true;
}
bool AxisSession::retainSettings(L::DriverContext* const* contexts, uint8_t count) noexcept {
    if (busy() || count > 4 || (count && !contexts))
        return false;
    for (unsigned i = 0; i < count; ++i)
        if (!contexts[i])
            return false;
    for (unsigned i = 0; i < 4; ++i)
        retained_[i] = i < count ? contexts[i] : nullptr;
    retainedCount_ = count;
    return true;
}
// A trigger that may have reached the drive with no observed completion leaves motion unknown. A server
// abort counts too: the frame reached the drive, and an abort does not establish that it had no effect.
// A checked stop prepared at or after the move's start shows the drive stopped (2026-11-17): it clears
// the fence here when it settled first, and in afterConfirmedEnd when it settles later.
void AxisSession::afterMove() noexcept {
    const L::MoveContext& m = activeMove();
    const uint64_t start = move_.startedUs < m.startedUs ? move_.startedUs : m.startedUs;
    if ((m.execution != M::ActionExecution::NOT_TRANSMITTED || m.relation.originalOperationId) &&
        m.completion != M::ActionCompletion::OBSERVED && !(checkedStopPresent_ && checkedStopUs_ >= start)) {
        moveFenced_ = true;
        moveFenceAfterUs_ = start;
    }
    moveAxis_ = nullptr; // The borrow ends with the move.
    moveReference_ = nullptr;
}
// Nothing in flight: end it now. The move withdraws its admitted cycle, which no owner turn has
// carried yet, and keeps every earlier terminal.
void AxisSession::endMove(M::MoveInterruption reason, uint64_t now) noexcept {
    const L::ReadTarget& frozen = reservation_.target;
    L::ReadContext& read = moveReads_[moveRead_];
    if (!L::advanceMove(activeMove(), read, reservation_, frozen, reason, now).isOk())
        L::advanceMove(activeMove(), read, reservation_, frozen, M::MoveInterruption::INVALIDATED, now);
    afterMove();
}
// As for an enable: the first reason wins, and a request in flight keeps the slot and settles into
// this context as evidence, so that it cannot complete the move. Unlike an enable, work the owner has
// not yet handed to the controller is cancelled here: a queued parameter or trigger must not leave
// after the caller withdrew the move, even when the stop that withdrew it is then refused. Only its
// terminal says what happened. One that shows no frame could have left also leaves the controlword
// before it as the latest. Without a terminal, as after a cancel the owner refused, nothing is assumed:
// the work settles into the context later with its own evidence, and preflight() refuses it should it
// come up for transmission. Work that may have left is never cancelled, because that could quarantine
// the route.
void AxisSession::withdrawMove(M::MoveInterruption reason, uint64_t now) noexcept {
    if (!moveActive() || moveWithdrawn_ != M::MoveInterruption::NONE)
        return;
    moveWithdrawn_ = reason;
    if (pending_.owner && !owner_.result(pending_) && !owner_.mayHaveTransmitted(pending_))
        owner_.cancel(pending_, now);
    if (const Completion* closed = pending_.owner ? owner_.result(pending_) : nullptr)
        keepUnsentControl(closed->service);
    if (!pending_.owner)
        endMove(reason, now);
    else if (!L::noteMoveWithdrawal(activeMove(), reservation_, reservation_.target, reason, now).isOk())
        L::noteMoveWithdrawal(activeMove(), reservation_, reservation_.target,
                              M::MoveInterruption::INVALIDATED, now);
}
void AxisSession::serviceMove(uint64_t now) noexcept {
    if (!moveActive())
        return;
    // As for a stop: the frozen reservation identifies this move, and real currentness is checked
    // below, so that a terminal is consumed with its evidence even after its route has gone.
    const L::ReadTarget& frozen = reservation_.target;
    if (pending_.owner) {
        const Completion* closed = owner_.result(pending_);
        const bool guarded = closed && closed->reason == CompletionReason::PREFLIGHT_REJECTED;
        C::SdoCompletion evidence;
        if (!takeTerminal(evidence))
            return;
        // This session cancels move work only after recording a withdrawal, and preflight() refuses a
        // live move's download only with a reason. So a closure without a withdrawal is the owner
        // closing a withdrawn reservation's work, or a transmit guard: preflight's recheck or the
        // application's own. Record that actual reason first: the terminal is then kept as evidence,
        // and the move does not report a cancel it never made. A lost reply that quarantines the route
        // keeps its own outcome.
        if ((guarded || evidence.outcome == C::SdoOutcome::CANCELLED) &&
            moveWithdrawn_ == M::MoveInterruption::NONE) {
            if (guarded && moveRefusal_.isOk())
                moveRefusal_ = M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::MoveError::STATE),
                                         "the application's transmit guard withdrew the move's download");
            moveWithdrawn_ = M::MoveInterruption::INVALIDATED;
            L::noteMoveWithdrawal(activeMove(), reservation_, frozen, M::MoveInterruption::INVALIDATED, now);
        }
        L::ReadContext& read = moveReads_[moveRead_];
        if (!L::advanceMove(activeMove(), read, reservation_, frozen, evidence, now).isOk())
            L::advanceMove(activeMove(), read, reservation_, frozen,
                           moveWithdrawn_ != M::MoveInterruption::NONE ? moveWithdrawn_
                                                                       : M::MoveInterruption::INVALIDATED,
                           now);
        if (read.state == M::ReadState::SUCCEEDED && read.operation == activeMove().operation &&
            read.startedUs == activeMove().observationStartedUs)
            moveComplete_ = moveRead_;
        if (!moveActive()) {
            afterMove();
            return;
        }
    }
    const bool expired = !activeMove().options.noDeadline && now >= activeMove().deadlineUs;
    if (moveWithdrawn_ != M::MoveInterruption::NONE || expired || !usable()) {
        endMove(expired ? M::MoveInterruption::DEADLINE
                : moveWithdrawn_ != M::MoveInterruption::NONE ? moveWithdrawn_
                                                              : M::MoveInterruption::INVALIDATED,
                now);
        return;
    }
    L::PreparedMove work;
    if (!L::nextMove(activeMove(), moveReads_[moveRead_], reservation_, frozen, now, work).isOk()) {
        endMove(M::MoveInterruption::INVALIDATED, now);
        return;
    }
    if (work.observe) {
        // The other read keeps the last complete cycle for a stop request.
        const uint8_t slot = uint8_t(1u - moveComplete_);
        const uint8_t fields = L::DECISION_MOTION | (activeMove().inputMonitoring ? L::DECISION_INPUTS : 0);
        if (pdoCycle(moveReads_[slot], fields, activeMove().operation, &moveReads_[moveComplete_], now,
                     activeMove().options.maximumAgeUs) &&
            L::advanceMove(activeMove(), static_cast<const L::ReadContext&>(moveReads_[slot]), reservation_, frozen, now)) {
            moveRead_ = moveComplete_ = slot;
            if (!moveActive())
                afterMove();
            return;
        }
        if (!L::beginMoveObservation(activeMove(), moveReads_[slot], reservation_, frozen, now).isOk() ||
            !L::nextMove(activeMove(), moveReads_[slot], reservation_, frozen, now, work).isOk()) {
            endMove(M::MoveInterruption::INVALIDATED, now);
            return;
        }
        moveRead_ = slot;
    }
    if (!work.ready)
        return;
    const BusAdmission admission = admitWork(work.transfer, now);
    if (admission == BusAdmission::RESULTS_FULL)
        return; // Unsent, so the same work is simply offered again.
    if (admission != BusAdmission::ACCEPTED) {
        endMove(admission == BusAdmission::IDS_EXHAUSTED ? M::MoveInterruption::IDS_EXHAUSTED : M::MoveInterruption::INVALIDATED, now);
        return;
    }
    if (work.transfer.direction != C::SdoDirection::DOWNLOAD)
        return;
    // Nothing leaves before the next owner turn, which may hand the frame over. So the notice, and the
    // retirement of every retained setting it performs, happen here. The notice is also the move's
    // actual admission: it rechecks the borrowed axis and witness, so a later configureAxis, origin
    // change, reference invalidation or aged witness stops this write. preflight() reruns that recheck
    // at the handover when the application wires it. If the notice refuses, withdrawing the move
    // cancels the download before any turn could carry it.
    const M::Status noted = L::noteMoveTransmission(activeMove(), reservation_, frozen, *moveAxis_, moveReference_,
                                                    retained_, retainedCount_, now);
    if (!noted.isOk()) {
        moveRefusal_ = noted;
        withdrawMove(M::MoveInterruption::INVALIDATED, now);
    }
}
M::Status AxisSession::requestVelocity(const L::ReadContext& fallback,
                                       const L::IdentityObservation& identity,
                                       const L::VelocityEvidence& evidence,
                                       const M::FiniteVelocityRequest& request,
                                       const L::VelocityProfile& profile, const M::AxisConfig& axis,
                                       const L::VelocityOptions& options, uint64_t deadline,
                                       uint64_t now) noexcept {
    const int32_t error = static_cast<int32_t>(M::VelocityError::STATE);
    if (now < latestUs())
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::VelocityError::TIME),
                         "time is behind this session or owner");
    if (!open_ || !usable() || busy())
        return M::Status(M::Err::INVALID_CONFIG, error, "no idle usable axis reservation");
    const L::ReadContext& state = decisionState(fallback, L::DECISION_MOTION | (options.limits ? L::DECISION_INPUTS : 0), now, options.maximumAgeUs);
    if (!decisionCurrent(state, now))
        return M::Status(M::Err::INVALID_CONFIG, 0, "TPDO decision route was withdrawn");
    if (state.startedUs < lastWriteUs_)
        return M::Status(M::Err::INVALID_CONFIG, error,
                         "velocity state predates this session's latest write");
    if (clearBlocked_ || faultBlocked_ || moveFenced_ || velocityNeedsStop_ || homeNeedsStop_)
        return M::Status(M::Err::INVALID_CONFIG, error, "earlier uncertain work fences this axis");
    if (!motionStorageReusable())
        return M::Status(M::Err::INVALID_CONFIG, error,
                         "earlier home still owes retained settlement");
    if (overlaps(&motion_, sizeof motion_, &state, sizeof state) ||
        overlaps(&motion_, sizeof motion_, &identity, sizeof identity) ||
        overlaps(&motion_, sizeof motion_, &evidence, sizeof evidence) ||
        overlaps(&motion_, sizeof motion_, &request, sizeof request) ||
        overlaps(&motion_, sizeof motion_, &profile, sizeof profile) ||
        overlaps(&motion_, sizeof motion_, &axis, sizeof axis) ||
        overlaps(&motion_, sizeof motion_, &options, sizeof options))
        return M::Status(M::Err::INVALID_CONFIG, error,
                         "velocity input overlaps shared motion storage");
    const uint32_t next = nextOperation();
    if (!next)
        return M::Status(M::Err::INVALID_CONFIG, error, "IDS_EXHAUSTED: operation identities");
    const M::Status checked =
        L::validateVelocity(motion_.velocity, reservation_, target_, state, identity, evidence,
                            request, profile, axis, next, now, deadline, options);
    if (!checked)
        return checked;
    if (!owner_.beginOperation(sequence_, next, deadline, now))
        return M::Status(M::Err::INVALID_CONFIG, error, "owner refused a new velocity operation");
    L::prepareVelocity(motion_.velocity, reservation_, target_, state, identity, evidence, request,
                       profile, axis, next, now, deadline, options);
    armWordSevenGuard(identity, next, true);
    motionKind_ = MotionStorageKind::VELOCITY;
    velocityFaultWindow_ = L::checkPulseRate(reservation_, motion_.velocity.rate.effectiveNative, now,
                                           options.maximumAgeUs).code == M::Err::ILLEGAL_VALUE;
    owner_.watchEmergency(sequence_, velocityFaultWindow_ ? 0xff05 : 0);
    admissionPdo_ = state.source == L::ReadSource::TPDO_DECISION;
    L::resetRead(moveReads_[0]);
    L::resetRead(moveReads_[1]);
    moveRead_ = 0;
    moveComplete_ = 1;
    velocityAxis_ = &axis;
    velocityWithdrawn_ = M::VelocityInterruption::NONE;
    velocityRefusal_ = M::Status();
    scheduledVelocityStop_ = false;
    operation_ = next;
    lastUs_ = now;
    return M::Ok();
}
M::Status AxisSession::requestVelocityChange(const M::VelocityRequest& request,
                                             const L::VelocityChangeEvidence& evidence,
                                             uint64_t now) noexcept {
    if (now < latestUs() || !usable() || !velocityActive() || !velocityAxis_ || pending_.owner ||
        stopActive() || scheduledVelocityStop_ ||
        velocityWithdrawn_ != M::VelocityInterruption::NONE || faultBlocked_ || clearBlocked_)
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::VelocityError::STATE),
                         "rate change requires a clean running boundary without a stop");
    const M::Status decision = decisionReusable(moveReads_[moveComplete_], now, static_cast<int32_t>(M::VelocityError::STATE));
    if (!decision)
        return decision;
    const M::Status status = L::prepareVelocityChange(motion_.velocity, reservation_, target_,
                                                      *velocityAxis_, request, evidence, now);
    if (status)
        lastUs_ = now;
    return status;
}
M::Status AxisSession::requestMoveReplacement(const L::MoveReplacementRequest& request,
                                              const L::MoveReplacementEvidence& evidence,
                                              const L::MoveFeedbackRelation* feedback,
                                              uint64_t now) noexcept {
    const int32_t error = static_cast<int32_t>(M::MoveError::STATE);
    if (now < latestUs() || !usable() || !moveActive() || !moveAxis_ || replacementActive_ ||
        pending_.owner || stopActive() || moveWithdrawn_ != M::MoveInterruption::NONE ||
        faultBlocked_ || clearBlocked_ || activeMove().phase != L::MovePhase::WAITING)
        return M::Status(M::Err::INVALID_CONFIG, error,
                         "replacement requires an unused slot and a clean moving boundary");
    const M::Status decision = decisionReusable(moveReads_[moveComplete_], now, error);
    if (!decision)
        return decision;
    L::StoredPositionQualification stored;
    M::Status status = L::prepareStoredPositionQualification(stored, move_, now);
    if (!status)
        return status;
    const uint32_t next = nextOperation();
    if (!next)
        return M::Status(M::Err::INVALID_CONFIG, error, "IDS_EXHAUSTED: operation identities");
    status = L::validateMoveReplacement(replacement_, move_, stored, reservation_, target_,
                                        evidence, request, *moveAxis_, feedback, next, now);
    if (!status)
        return status;
    if (!owner_.beginOperation(sequence_, next, move_.deadlineUs, now, move_.options.noDeadline))
        return M::Status(M::Err::INVALID_CONFIG, error, "owner refused replacement handoff");
    L::prepareMoveReplacement(replacement_, move_, stored, reservation_, target_, evidence,
                              request, *moveAxis_, feedback, next, now);
    // No transfer is pending and all arguments were checked before owner mutation. Retain the
    // original terminal independently; its observer cannot emit a rearm after this handoff.
    L::advanceMove(move_, moveReads_[moveRead_], reservation_, reservation_.target,
                   M::MoveInterruption::REPLACED, now);
    replacement_.relation.observationSuperseded = true;
    move_.relation = replacement_.relation;
    replacementActive_ = true;
    // Keep the original's last complete read for a stop before the replacement observes anything.
    // Replacement arithmetic consumes the explicit feedback mapping, never the stationary witness.
    moveReference_ = nullptr;
    operation_ = next;
    lastUs_ = now;
    return M::Ok();
}
bool AxisSession::cancelVelocity(uint64_t now, M::VelocityInterruption reason) noexcept {
    if (now < latestUs() || !velocityActive() ||
        (reason != M::VelocityInterruption::CANCELLED && reason != M::VelocityInterruption::DRIVE_FAULT))
        return false;
    lastUs_ = now;
    if (reason == M::VelocityInterruption::DRIVE_FAULT)
        noteFault(now);
    withdrawVelocity(reason, now);
    serviceWordSevenGuard(now);
    return true;
}
void AxisSession::afterVelocity() noexcept {
    // A new run was admitted only with no older fence. Its actual terminals can refine a
    // provisional notice when the controller proves the first enabling word never left.
    velocityNeedsStop_ = motion_.velocity.needsStop;
    velocityAxis_ = nullptr;
    scheduledVelocityStop_ = false;
}
void AxisSession::endVelocity(M::VelocityInterruption reason, uint64_t now) noexcept {
    if (!L::advanceVelocity(motion_.velocity, moveReads_[moveRead_], reservation_,
                            reservation_.target, reason, now)
             .isOk())
        L::advanceVelocity(motion_.velocity, moveReads_[moveRead_], reservation_,
                           reservation_.target, M::VelocityInterruption::INVALIDATED, now);
    afterVelocity();
}
void AxisSession::withdrawVelocity(M::VelocityInterruption reason, uint64_t now) noexcept {
    if (!velocityActive() || velocityWithdrawn_ != M::VelocityInterruption::NONE)
        return;
    velocityWithdrawn_ = reason;
    if (pending_.owner && !owner_.result(pending_) && !owner_.mayHaveTransmitted(pending_))
        owner_.cancel(pending_, now);
    if (const Completion* closed = pending_.owner ? owner_.result(pending_) : nullptr)
        keepUnsentControl(closed->service);
    if (!pending_.owner)
        endVelocity(reason, now);
    else
        L::noteVelocityWithdrawal(motion_.velocity, reservation_, reservation_.target, reason, now);
}
void AxisSession::settleVelocityStop(uint64_t now) noexcept {
    if (!velocityActive() || !scheduledVelocityStop_ || stopActive())
        return;
    M::Status settled;
    if (bestEffort_.operation > motion_.velocity.operation &&
        bestEffort_.state != M::ActionState::EMPTY)
        settled = L::advanceVelocityStop(motion_.velocity, bestEffort_, now);
    else
        settled = L::advanceVelocityStop(motion_.velocity,
                                         stops_[static_cast<unsigned>(activeKind_)], now);
    if (!settled.isOk())
        endVelocity(now >= motion_.velocity.deadlineUs ? M::VelocityInterruption::DEADLINE
                                                       : M::VelocityInterruption::INVALIDATED,
                    now);
    else if (!velocityActive())
        afterVelocity();
}
void AxisSession::serviceVelocity(uint64_t now) noexcept {
    if (!velocityActive())
        return;
    const L::ReadTarget& frozen = reservation_.target;
    if (pending_.owner) {
        const Completion* closed = owner_.result(pending_);
        const bool guarded = closed && closed->reason == CompletionReason::PREFLIGHT_REJECTED;
        C::SdoCompletion terminal;
        if (!takeTerminal(terminal))
            return;
        // A change refused solely because its local time window expired never reached the drive.
        // Keep the finite run's stop. Recheck provenance now so a later epoch/configuration change
        // cannot inherit this exception; explicit withdrawals and faults still win below.
        const bool changeTimeRefusal =
            motion_.velocity.phase == L::VelocityPhase::CHANGE && !terminal.transmissionPossible &&
            !terminal.effectPossible && !terminal.effectUncertain && usable() && velocityAxis_ &&
            velocityRefusal_.detail == static_cast<int32_t>(M::VelocityError::TIME) &&
            !velocityRefusal_.isOk() &&
            L::validateVelocityAdmission(motion_.velocity, reservation_, frozen, *velocityAxis_, now)
                    .detail == static_cast<int32_t>(M::VelocityError::TIME);
        if ((guarded || terminal.outcome == C::SdoOutcome::CANCELLED) &&
            velocityWithdrawn_ == M::VelocityInterruption::NONE && !changeTimeRefusal) {
            velocityWithdrawn_ = M::VelocityInterruption::INVALIDATED;
            L::noteVelocityWithdrawal(motion_.velocity, reservation_, frozen, velocityWithdrawn_,
                                      now);
        }
        L::ReadContext& read = moveReads_[moveRead_];
        if (isControlWrite(terminal.transfer))
            velocityCommandAfterUs_ = terminal.completedUs;
        if (!L::advanceVelocity(motion_.velocity, read, reservation_, frozen, terminal, now).isOk())
            L::advanceVelocity(motion_.velocity, read, reservation_, frozen,
                               velocityWithdrawn_ == M::VelocityInterruption::NONE
                                   ? M::VelocityInterruption::INVALIDATED
                                   : velocityWithdrawn_,
                               now);
        if (read.state == M::ReadState::SUCCEEDED && read.operation == motion_.velocity.operation &&
            read.startedUs == motion_.velocity.observationStartedUs)
            moveComplete_ = moveRead_;
        if (!velocityActive()) {
            afterVelocity();
            return;
        }
    }
    if (scheduledVelocityStop_) {
        settleVelocityStop(now);
        return; // The stop service owns its urgent request and its original cutoff.
    }
    if (velocityWithdrawn_ != M::VelocityInterruption::NONE || now >= motion_.velocity.deadlineUs ||
        (!usable() && motion_.velocity.phase != L::VelocityPhase::STOPPING)) {
        endVelocity(now >= motion_.velocity.deadlineUs ? M::VelocityInterruption::DEADLINE
                    : velocityWithdrawn_ != M::VelocityInterruption::NONE
                        ? velocityWithdrawn_
                        : M::VelocityInterruption::INVALIDATED,
                    now);
        return;
    }
    bool due = false;
    if (!L::serviceVelocity(motion_.velocity, reservation_, frozen, now, false, due).isOk()) {
        if (!velocityActive())
            afterVelocity();
        else
            endVelocity(M::VelocityInterruption::INVALIDATED, now);
        return;
    }
    if (!velocityActive()) {
        afterVelocity();
        return;
    }
    if (due) {
        StopPolicy policy;
        policy.options.service = motion_.velocity.options.service;
        policy.options.observationIntervalUs = L::velocityStopIntervalUs(motion_.velocity);
        policy.options.maximumAgeUs = motion_.velocity.options.maximumAgeUs;
        policy.deadlineUs = motion_.velocity.deadlineUs;
        // A requested HALT is not permission to substitute 000B on an unresolved route.
        policy.bestEffortDeadlineUs = motion_.velocity.options.stopKind == L::StopKind::QUICK_STOP
                                          ? motion_.velocity.deadlineUs
                                          : 0;
        scheduledVelocityStop_ = true; // This requested stop belongs to the finite run's policy.
        requestingVelocityStop_ = true;
        const StopPath path =
            requestStop(motion_.velocity.options.stopKind, velocityObservation(), policy, now);
        requestingVelocityStop_ = false;
        if (path == StopPath::NONE) {
            // Nothing of the stop was sent. The run records that, and velocityNeedsStop() stays: the
            // application must stop the axis itself.
            scheduledVelocityStop_ = false;
            if (!L::advanceVelocityStop(motion_.velocity,
                                        now >= motion_.velocity.deadlineUs
                                            ? M::ActionOutcome::DEADLINE
                                            : M::ActionOutcome::INVALIDATED,
                                        now)
                     .isOk())
                endVelocity(M::VelocityInterruption::INVALIDATED, now);
            else
                afterVelocity();
        }
        return;
    }
    L::PreparedVelocity work;
    if (!L::nextVelocity(motion_.velocity, moveReads_[moveRead_], reservation_, frozen, now, work)
             .isOk()) {
        endVelocity(M::VelocityInterruption::INVALIDATED, now);
        return;
    }
    if (work.observe) {
        const uint8_t slot = uint8_t(1u - moveComplete_);
        const uint8_t fields = L::DECISION_MOTION | (motion_.velocity.inputMonitoring ? L::DECISION_INPUTS : 0);
        if (pdoCycle(moveReads_[slot], fields, motion_.velocity.operation, &moveReads_[moveComplete_], now,
                     motion_.velocity.options.maximumAgeUs) &&
            L::advanceVelocity(motion_.velocity, static_cast<const L::ReadContext&>(moveReads_[slot]), reservation_, frozen, now)) {
            moveRead_ = moveComplete_ = slot;
            if (!velocityActive())
                afterVelocity();
            return;
        }
        if (!L::beginVelocityObservation(motion_.velocity, moveReads_[slot], reservation_, frozen,
                                         now)
                 .isOk() ||
            !L::nextVelocity(motion_.velocity, moveReads_[slot], reservation_, frozen, now, work)
                 .isOk()) {
            endVelocity(M::VelocityInterruption::INVALIDATED, now);
            return;
        }
        moveRead_ = slot;
    }
    if (!work.ready)
        return;
    const BusAdmission admitted = admitWork(work.transfer, now);
    if (admitted == BusAdmission::RESULTS_FULL)
        return;
    if (admitted != BusAdmission::ACCEPTED) {
        endVelocity(M::VelocityInterruption::INVALIDATED, now);
        return;
    }
    if (work.transfer.direction == C::SdoDirection::DOWNLOAD) {
        const M::Status noted = L::noteVelocityTransmission(
            motion_.velocity, reservation_, frozen, *velocityAxis_, retained_, retainedCount_, now);
        velocityNeedsStop_ |= motion_.velocity.needsStop;
        if (isControlWrite(work.transfer) && noted.isOk())
            velocityCommandAfterUs_ = now;
        if (!noted.isOk()) {
            velocityRefusal_ = noted;
            if (motion_.velocity.phase == L::VelocityPhase::CHANGE &&
                noted.detail == static_cast<int32_t>(M::VelocityError::TIME))
                owner_.cancel(pending_, now); // Consume its unsent terminal, then the original stop.
            else
                withdrawVelocity(M::VelocityInterruption::INVALIDATED, now);
        }
    }
}
M::Status AxisSession::requestHome(const L::ReadContext& fallback,
                                   const L::IdentityObservation& identity,
                                   const L::DriverContext& inputs, const L::DriverContext& driver,
                                   const L::HomeEvidence& evidence, const L::HomeRequest& request,
                                   M::AxisConfig& axis, M::AxisReference& reference,
                                   const L::HomeOptions& options, uint64_t deadline,
                                   uint64_t now) noexcept {
    const int32_t error = static_cast<int32_t>(M::HomeError::STATE);
    if (now < latestUs())
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::HomeError::TIME),
                         "time is behind this session or owner");
    if (!open_ || !usable() || busy())
        return M::Status(M::Err::INVALID_CONFIG, error, "no idle usable axis reservation");
    const L::ReadContext& state = decisionState(fallback, L::DECISION_MOTION | L::DECISION_INPUTS, now, options.maximumAgeUs);
    if (!decisionCurrent(state, now))
        return M::Status(M::Err::INVALID_CONFIG, 0, "TPDO decision route was withdrawn");
    if (clearBlocked_ || faultBlocked_ || moveFenced_ || velocityNeedsStop_ || homeNeedsStop_)
        return M::Status(M::Err::INVALID_CONFIG, error, "earlier uncertain work fences this axis");
    if (!motionStorageReusable())
        return M::Status(M::Err::INVALID_CONFIG, error,
                         "earlier home still owes retained settlement");
    if (overlaps(&motion_, sizeof motion_, &state, sizeof state) ||
        overlaps(&motion_, sizeof motion_, &identity, sizeof identity) ||
        overlaps(&motion_, sizeof motion_, &inputs, sizeof inputs) ||
        overlaps(&motion_, sizeof motion_, &driver, sizeof driver) ||
        overlaps(&motion_, sizeof motion_, &evidence, sizeof evidence) ||
        overlaps(&motion_, sizeof motion_, &request, sizeof request) ||
        overlaps(&motion_, sizeof motion_, &axis, sizeof axis) ||
        overlaps(&motion_, sizeof motion_, &reference, sizeof reference) ||
        overlaps(&motion_, sizeof motion_, &options, sizeof options))
        return M::Status(M::Err::INVALID_CONFIG, error,
                         "home input overlaps shared motion storage");
    if (!controlPresent_ || state.startedUs < lastWriteUs_)
        return M::Status(M::Err::INVALID_CONFIG, error,
                         "home needs the latest controlword and later state");
    if (reference.nativeKnown && (!M::sameBinding(reference.binding, axis.binding) ||
                                  reference.referenceGeneration != axis.referenceGeneration))
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::HomeError::REFERENCE),
                         "home trigger storage contains a stale coordinate witness");
    if (overlaps(&reference, sizeof reference, &axis, sizeof axis) ||
        overlaps(&reference, sizeof reference, this, sizeof *this) ||
        overlaps(&axis, sizeof axis, this, sizeof *this))
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::HomeError::OVERLAP),
                         "home coordinate storage overlaps this session");
    for (unsigned i = 0; i < retainedCount_; ++i)
        if (overlaps(retained_[i], sizeof *retained_[i], this, sizeof *this) ||
            overlaps(retained_[i], sizeof *retained_[i], &axis, sizeof axis) ||
            overlaps(retained_[i], sizeof *retained_[i], &reference, sizeof reference))
            return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::HomeError::OVERLAP),
                             "retained settings overlap home coordinate storage");
    const uint32_t next = nextOperation();
    if (!next)
        return M::Status(M::Err::INVALID_CONFIG, error, "IDS_EXHAUSTED: operation identities");
    const M::Status checked =
        L::validateHome(motion_.home, reservation_, target_, state, control_, identity, inputs,
                        driver, evidence, request, axis, next, now, deadline, options);
    if (!checked)
        return checked;
    if (!owner_.beginOperation(sequence_, next, deadline, now, options.noDeadline))
        return M::Status(M::Err::INVALID_CONFIG, error, "owner refused a new home operation");
    L::prepareHome(motion_.home, reservation_, target_, state, control_, identity, inputs, driver,
                   evidence, request, axis, next, now, deadline, options);
    motionKind_ = MotionStorageKind::HOME;
    homeReservation_ = reservation_;
    homeTarget_ = target_;
    homeAxis_ = &axis;
    homeReference_ = &reference;
    homeWithdrawn_ = M::HomeInterruption::NONE;
    homeRefusal_ = M::Status();
    homeStopOperation_ = 0;
    admissionPdo_ = state.source == L::ReadSource::TPDO_DECISION;
    L::resetRead(moveReads_[0]);
    L::resetRead(moveReads_[1]);
    moveRead_ = 0;
    moveComplete_ = 1;
    operation_ = next;
    lastUs_ = now;
    return M::Ok();
}
bool AxisSession::cancelHome(uint64_t now, M::HomeInterruption reason) noexcept {
    if (now < latestUs() || !homeActive() ||
        (reason != M::HomeInterruption::CANCELLED && reason != M::HomeInterruption::DRIVE_FAULT))
        return false;
    lastUs_ = now;
    if (reason == M::HomeInterruption::DRIVE_FAULT)
        noteFault(now);
    withdrawHome(reason, now);
    return true;
}
void AxisSession::afterHome() noexcept {
    homeNeedsStop_ = motion_.home.needsStop;
    homeAxis_ = nullptr;
    homeReference_ = nullptr;
}
void AxisSession::endHome(M::HomeInterruption reason, uint64_t now) noexcept {
    if (!L::advanceHome(motion_.home, moveReads_[moveRead_], homeReservation_, homeTarget_, reason,
                        now))
        L::advanceHome(motion_.home, moveReads_[moveRead_], homeReservation_, homeTarget_,
                       M::HomeInterruption::INVALIDATED, now);
    afterHome();
}
void AxisSession::withdrawHome(M::HomeInterruption reason, uint64_t now) noexcept {
    if (!homeActive() || homeWithdrawn_ != M::HomeInterruption::NONE)
        return;
    homeWithdrawn_ = reason;
    if (pending_.owner && !owner_.result(pending_) && !owner_.mayHaveTransmitted(pending_))
        owner_.cancel(pending_, now);
    if (const Completion* closed = pending_.owner ? owner_.result(pending_) : nullptr)
        keepUnsentControl(closed->service);
    if (!pending_.owner)
        endHome(reason, now);
    else
        L::noteHomeWithdrawal(motion_.home, homeReservation_, homeTarget_, reason, now);
}
// The local trigger boundary withdrew coordinates before admission. Move only the owner binding;
// the frozen home reservation continues to identify the original operation and its exact advance.
bool AxisSession::syncHome(uint64_t now) noexcept {
    if (motionKind_ != MotionStorageKind::HOME || !motion_.home.coordinatesInvalidated ||
        M::sameBinding(target_.channel.binding, homeTarget_.channel.binding))
        return true;
    if (pending_.owner || urgent_.owner || superseded_.owner || stopActive() || !usable() ||
        !owner_.advanceConfiguration(sequence_, homeTarget_.channel.binding, now))
        return false;
    dropControl();
    admissionPdo_ = false; // The owner revoked the old routes in this exact operation-owned transition.
    target_.channel.binding = homeTarget_.channel.binding;
    reservation_.target.channel.binding = target_.channel.binding;
    lastUs_ = now;
    return true;
}
void AxisSession::settleHomeStop(uint64_t now) noexcept {
    if (motionKind_ != MotionStorageKind::HOME || !homeStopOperation_ || homeActive() ||
        stopActive())
        return;
    // Escalation and controller-proved non-transmission can leave an earlier failed stop
    // beside the final path. Retain the first terminal, not whichever path ended last.
    const L::ActionContext* first = nullptr;
    for (unsigned i = 0; i < 2; ++i) {
        const L::ActionContext& stop = stops_[i];
        if (stop.operation >= homeStopOperation_ &&
            (stop.state == M::ActionState::SUCCEEDED || stop.state == M::ActionState::FAILED) &&
            (!first || stop.operation < first->operation))
            first = &stop;
    }
    const L::BestEffortStop* best = nullptr;
    const L::BestEffortStop* candidates[] = {&firstBestEffort_, &bestEffort_};
    for (const L::BestEffortStop* stop : candidates)
        if (stop->operation >= homeStopOperation_ &&
            (stop->state == M::ActionState::SUCCEEDED || stop->state == M::ActionState::FAILED) &&
            (!best || stop->operation < best->operation))
            best = stop;
    if (first && (!best || first->operation < best->operation))
        L::advanceHomeStop(motion_.home, *first, now);
    else if (best)
        L::advanceHomeStop(motion_.home, *best, now);
    homeStopOperation_ = 0;
}
void AxisSession::serviceHome(uint64_t now) noexcept {
    if (!homeActive())
        return;
    if (pending_.owner) {
        const Completion* closed = owner_.result(pending_);
        const bool guarded = closed && closed->reason == CompletionReason::PREFLIGHT_REJECTED;
        C::SdoCompletion terminal;
        if (!takeTerminal(terminal))
            return;
        // A boot-up can revoke the reservation after the owner retained the final upload.
        // Keep that reply, but withdraw before it can establish home completion.
        const bool staleReply = terminal.outcome == C::SdoOutcome::SUCCESS && !usable();
        if ((guarded || terminal.outcome == C::SdoOutcome::CANCELLED || staleReply) &&
            homeWithdrawn_ == M::HomeInterruption::NONE) {
            homeWithdrawn_ = M::HomeInterruption::INVALIDATED;
            L::noteHomeWithdrawal(motion_.home, homeReservation_, homeTarget_, homeWithdrawn_, now);
        }
        if (isControlWrite(terminal.transfer))
            homeCommandAfterUs_ = terminal.completedUs;
        L::ReadContext& read = moveReads_[moveRead_];
        if (!L::advanceHome(motion_.home, read, homeReservation_, homeTarget_, terminal, now))
            L::advanceHome(motion_.home, read, homeReservation_, homeTarget_,
                           homeWithdrawn_ == M::HomeInterruption::NONE
                               ? M::HomeInterruption::INVALIDATED
                               : homeWithdrawn_,
                           now);
        if (read.state == M::ReadState::SUCCEEDED && read.operation == motion_.home.operation &&
            read.startedUs == motion_.home.observationStartedUs)
            moveComplete_ = moveRead_;
        if (!homeActive()) {
            afterHome();
            return;
        }
    }
    const bool expired = !motion_.home.options.noDeadline && now >= motion_.home.deadlineUs;
    if (homeWithdrawn_ != M::HomeInterruption::NONE || expired || !usable()) {
        endHome(expired ? M::HomeInterruption::DEADLINE
                : homeWithdrawn_ != M::HomeInterruption::NONE ? homeWithdrawn_
                                                              : M::HomeInterruption::INVALIDATED,
                now);
        return;
    }
    L::PreparedHome work;
    if (!L::nextHome(motion_.home, moveReads_[moveRead_], homeReservation_, homeTarget_, now,
                     work)) {
        endHome(M::HomeInterruption::INVALIDATED, now);
        return;
    }
    // The trigger consumes its admission before it invalidates its own host coordinate generation.
    // Recheck the old map also while waiting for the owner's exact migration to become possible.
    if (admissionPdo_ && (work.prepareTrigger ||
        !M::sameBinding(target_.channel.binding, homeTarget_.channel.binding)) && !decisionCurrent(pdoRead_, now)) {
        homeRefusal_ = M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::HomeError::STATE),
                                 "home admission TPDO route was withdrawn before the trigger");
        endHome(M::HomeInterruption::INVALIDATED, now);
        return;
    }
    if (work.prepareTrigger) {
        const auto& sample = motion_.home.admission;
        M::Status prepared = checkPdoAge(sample.source, sample.earliestUs, now, static_cast<int32_t>(M::HomeError::TIME));
        if (prepared)
            prepared = L::beginHomeTrigger(motion_.home, homeReservation_, homeTarget_, *homeAxis_, *homeReference_, now);
        if (!prepared) {
            homeRefusal_ = prepared;
            endHome(M::HomeInterruption::INVALIDATED, now);
            return;
        }
    }
    if (!syncHome(now))
        return; // No request admitted while another node-local handoff still owns the old epoch.
    if (work.prepareTrigger && !L::nextHome(motion_.home, moveReads_[moveRead_], homeReservation_,
                                            homeTarget_, now, work)) {
        endHome(M::HomeInterruption::INVALIDATED, now);
        return;
    }
    if (work.observe) {
        const uint8_t slot = uint8_t(1u - moveComplete_);
        const uint8_t fields = L::DECISION_MOTION | L::DECISION_INPUTS;
        if (pdoCycle(moveReads_[slot], fields, motion_.home.operation, &moveReads_[moveComplete_], now,
                     motion_.home.options.maximumAgeUs) &&
            L::advanceHome(motion_.home, static_cast<const L::ReadContext&>(moveReads_[slot]), homeReservation_, homeTarget_, now)) {
            moveRead_ = moveComplete_ = slot;
            if (!homeActive())
                afterHome();
            return;
        }
        if (!L::beginHomeObservation(motion_.home, moveReads_[slot], homeReservation_, homeTarget_,
                                     now) ||
            !L::nextHome(motion_.home, moveReads_[slot], homeReservation_, homeTarget_, now,
                         work)) {
            endHome(M::HomeInterruption::INVALIDATED, now);
            return;
        }
        moveRead_ = slot;
    }
    if (!work.ready)
        return;
    if (work.transfer.direction == C::SdoDirection::DOWNLOAD) {
        const M::Status checked =
            L::validateHomeAdmission(motion_.home, homeReservation_, homeTarget_, *homeAxis_, now);
        if (!checked) {
            homeRefusal_ = checked;
            endHome(M::HomeInterruption::INVALIDATED, now);
            return;
        }
    }
    const BusAdmission admitted = admitWork(work.transfer, now);
    if (admitted == BusAdmission::RESULTS_FULL)
        return;
    if (admitted != BusAdmission::ACCEPTED) {
        endHome(admitted == BusAdmission::IDS_EXHAUSTED ? M::HomeInterruption::IDS_EXHAUSTED : M::HomeInterruption::INVALIDATED, now);
        return;
    }
    if (work.transfer.direction == C::SdoDirection::DOWNLOAD) {
        const M::Status noted =
            L::noteHomeTransmission(motion_.home, homeReservation_, homeTarget_, *homeAxis_,
                                    *homeReference_, retained_, retainedCount_, now);
        homeNeedsStop_ |= motion_.home.needsStop;
        if (isControlWrite(work.transfer) && noted)
            homeCommandAfterUs_ = now;
        if (!noted) {
            homeRefusal_ = noted;
            withdrawHome(M::HomeInterruption::INVALIDATED, now);
        }
    }
}
M::Status AxisSession::requestClearAlarm(const L::ReadContext& state, const L::ActionOptions& options,
                                         uint64_t deadline, uint64_t now, L::AlarmClearMethod method) noexcept {
    return startClear(state, 0, nullptr, nullptr, options, deadline, now, method);
}
M::Status AxisSession::requestCounterZero(const L::ReadContext& state, int64_t nativePosition,
                                          M::AxisConfig& axis, M::AxisReference& reference,
                                          const L::ActionOptions& options, uint64_t deadline,
                                          uint64_t now) noexcept {
    return startClear(state, nativePosition, &axis, &reference, options, deadline, now,
                      L::AlarmClearMethod::OBJECT_2301);
}
M::Status AxisSession::requestModeSelect(const L::ReadContext& state, const L::IdentityObservation& identity,
                                         uint8_t modeRaw, const L::ActionOptions& options, uint64_t deadline,
                                         uint64_t now) noexcept {
    // A running velocity or homing run may not show in a fresh report yet (requestStop), so the mode
    // stays as it is until a checked stop or acknowledgeStandstill; a drive fault alone does not refuse it.
    uint32_t next = 0;
    M::Status s = refuseSlot(true, false, now, next);
    if (!s)
        return s;
    // The report is the whole judgment, so it must follow this session's latest write: a report from before
    // a word or setting this session sent shows a drive that may no longer exist.
    L::StateObservation status, monitors;
    if (!L::getStateBlock(state, L::StateBlock::STATUS, target_, now, options.maximumAgeUs, status) ||
        !L::getStateBlock(state, L::StateBlock::MONITORS, target_, now, options.maximumAgeUs, monitors) ||
        status.window.earliestUs < lastWriteUs_ || monitors.window.earliestUs < lastWriteUs_)
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ActionError::STATE),
                         "mode select needs a fresh report taken after this session's latest write");
    // prepareModeSelect validates everything before it writes the context, so a refusal changes nothing.
    s = L::prepareModeSelect(clear_, reservation_, state, identity, modeRaw, next, now, deadline, options);
    if (!s)
        return s;
    if (clear_.modeSelect.alreadySelected) {
        // Answered from the report alone: terminal already, with no work for an owner operation to hold.
        clearTarget_ = reservation_.target;
        clearWithdrawn_ = M::ActionOutcome::NONE;
        clearAxis_ = nullptr;
        clearReference_ = nullptr;
        lastUs_ = now;
        return M::Ok();
    }
    return beginSlot(next, deadline, now, nullptr, nullptr);
}
M::Status AxisSession::requestRelease(const L::ReadContext& state, const L::IdentityObservation& identity,
                                      const L::ControlObservation* loop, const L::ReleaseExperiment& experiment,
                                      const L::ActionOptions& options, uint64_t deadline, uint64_t now) noexcept {
    // A velocity or homing run that still needs a stop may not show running in a fresh report: a release
    // is no stop, so it waits for that stop or acknowledgeStandstill.
    uint32_t next = 0;
    M::Status s = refuseSlot(true, false, now, next);
    if (!s)
        return s;
    // The table judges the report alone, so it must follow this session's latest write.
    L::StateObservation status, monitors;
    if (!L::getStateBlock(state, L::StateBlock::STATUS, target_, now, options.maximumAgeUs, status) ||
        !L::getStateBlock(state, L::StateBlock::MONITORS, target_, now, options.maximumAgeUs, monitors) ||
        status.window.earliestUs < lastWriteUs_ || monitors.window.earliestUs < lastWriteUs_)
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ActionError::STATE),
                         "release needs a fresh report taken after this session's latest write");
    // Row 2's 2500=1 is part of that report (fix round c): a loop read from before this session's latest
    // write, a 2500 write included, shows a selector that may no longer be set.
    if (loop && loop->window.earliestUs < lastWriteUs_)
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ActionError::STATE),
                         "release needs a 2500 read taken after this session's latest write");
    // prepareRelease validates everything before it writes the context, so a refusal changes nothing.
    s = L::prepareRelease(clear_, reservation_, state, identity, loop, experiment, next, now, deadline, options);
    if (!s)
        return s;
    if (!clear_.release.decision.send) {
        // Already released: terminal from the report alone, with no work for an owner operation.
        clearTarget_ = reservation_.target;
        clearWithdrawn_ = M::ActionOutcome::NONE;
        clearAxis_ = nullptr;
        clearReference_ = nullptr;
        lastUs_ = now;
        return M::Ok();
    }
    return beginSlot(next, deadline, now, nullptr, nullptr);
}
// The refusals every request of the one explicit-action slot shares. changing: the request changes
// drive state beyond an alarm clear, and waits for a stop an earlier velocity or homing run still needs.
// fault: a routed drive fault refuses it too. next receives the operation identity on success.
M::Status AxisSession::refuseSlot(bool changing, bool fault, uint64_t now, uint32_t& next) const noexcept {
    const int32_t stateError = static_cast<int32_t>(M::ActionError::STATE);
    if (now < latestUs())
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ActionError::TIME),
                         "time is behind this session's or the owner's last time");
    if (!open_ || !usable())
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ActionError::TARGET),
                         "no usable reservation for this action");
    if (busy())
        return M::Status(M::Err::INVALID_CONFIG, stateError, "axis is busy");
    if (clearBlocked_)
        return M::Status(M::Err::INVALID_CONFIG, stateError, CLEAR_BLOCKED);
    if ((velocityNeedsStop_ || homeNeedsStop_) && changing)
        return M::Status(M::Err::INVALID_CONFIG, stateError, "an earlier motion operation needs a checked stop");
    if (faultBlocked_ && fault)
        return M::Status(M::Err::INVALID_CONFIG, stateError, FAULT_BLOCKED);
    next = nextOperation();
    if (!next)
        return M::Status(M::Err::INVALID_CONFIG, stateError, "IDS_EXHAUSTED: operation identities");
    return M::Ok();
}
// Bind a context just prepared into clear_ to its new owner operation.
M::Status AxisSession::beginSlot(uint32_t next, uint64_t deadline, uint64_t now, M::AxisConfig* axis,
                                 M::AxisReference* reference) noexcept {
    clearTarget_ = reservation_.target;
    clearWithdrawn_ = M::ActionOutcome::NONE;
    // Checked above but for work admitted around this session, which the class contract excludes.
    if (!owner_.beginOperation(sequence_, next, deadline, now)) {
        L::advanceAction(clear_, reservation_, clearTarget_, M::ActionOutcome::INVALIDATED, now);
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ActionError::STATE),
                         "owner refused a new operation");
    }
    clearAxis_ = axis;
    clearReference_ = reference;
    operation_ = next;
    lastUs_ = now;
    return M::Ok();
}
// One request path for both clears; a null axis is the alarm clear.
M::Status AxisSession::startClear(const L::ReadContext& state, int64_t nativePosition, M::AxisConfig* axis,
                                  M::AxisReference* reference, const L::ActionOptions& options,
                                  uint64_t deadline, uint64_t now, L::AlarmClearMethod method) noexcept {
    uint32_t next = 0;
    M::Status s = refuseSlot(axis != nullptr, axis != nullptr, now, next);
    if (!s)
        return s;
    // The library has no separate check for these two, but it validates everything before it writes
    // the context, so a refusal here changes nothing. The owner moves only after that.
    s = axis ? L::prepareSetDevicePosition(clear_, reservation_, state, nativePosition, *axis, next, now,
                                           deadline, options)
             : L::prepareClearAlarm(clear_, reservation_, state, next, now, deadline, options, method);
    if (!s)
        return s;
    return beginSlot(next, deadline, now, axis, reference);
}
bool AxisSession::cancelClear(uint64_t now, M::ActionOutcome reason) noexcept {
    if (now < latestUs() || !clearActive() ||
        (reason != M::ActionOutcome::CANCELLED && reason != M::ActionOutcome::DRIVE_FAULT))
        return false;
    lastUs_ = now;
    withdrawClear(reason, now);
    return true;
}
// As for a move: the first reason wins, a write the owner has not yet handed to the controller is
// cancelled so that it cannot leave after the withdrawal, and a request in flight keeps the slot and
// settles into the context as evidence. Work that may have left is never cancelled, because that could
// quarantine the route. A 1 already sent is never followed by its 0 here: that would be a new write after
// the withdrawal, and valueOneMayRemain then records what may be held.
void AxisSession::withdrawClear(M::ActionOutcome reason, uint64_t now) noexcept {
    if (!clearActive() || clearWithdrawn_ != M::ActionOutcome::NONE)
        return;
    clearWithdrawn_ = reason;
    if (pending_.owner && !owner_.result(pending_) && !owner_.mayHaveTransmitted(pending_))
        owner_.cancel(pending_, now);
    if (const Completion* closed = pending_.owner ? owner_.result(pending_) : nullptr)
        keepUnsentControl(closed->service);
    if (!pending_.owner)
        endClear(reason, now);
    else if (!L::noteActionWithdrawal(clear_, reservation_, clearTarget_, reason, now).isOk())
        L::noteActionWithdrawal(clear_, reservation_, clearTarget_, M::ActionOutcome::INVALIDATED, now);
}
// Nothing in flight: end it now, keeping every earlier terminal.
void AxisSession::endClear(M::ActionOutcome reason, uint64_t now) noexcept {
    if (!L::advanceAction(clear_, reservation_, clearTarget_, reason, now).isOk())
        L::advanceAction(clear_, reservation_, clearTarget_, M::ActionOutcome::INVALIDATED, now);
    afterClear();
}
// The block outlives this context and every release: only a stop is admitted after a possibly held 1.
// The reservation follows the epoch a synchronization reached, now that no clear needs the old one. A
// synchronization still owed waits for service(), never inside a stop request.
void AxisSession::afterClear() noexcept {
    clearBlocked_ |= clear_.valueOneMayRemain;
    clearAxis_ = nullptr; // The borrow ends with the clear.
    clearReference_ = nullptr;
    reservation_.target.channel.binding = target_.channel.binding;
}
// A counter clear's 1 notice advanced the axis and clearTarget_ at once. The owner's reservation follows
// once nothing of this session is outstanding: its configuration callback then sees an axis already
// withdrawn, and this withdraws no coordinates. An unresolved route has no usable reservation, so it
// never moves. A latest controlword from the old epoch is withdrawn, as for any epoch change.
bool AxisSession::syncCounter(uint64_t now) noexcept {
    if (!clear_.coordinatesInvalidated ||
        M::sameBinding(target_.channel.binding, clearTarget_.channel.binding))
        return true;
    if (pending_.owner || urgent_.owner || superseded_.owner || stopActive() || !usable() ||
        !owner_.advanceConfiguration(sequence_, clearTarget_.channel.binding, now))
        return false;
    dropControl();
    target_.channel.binding = clearTarget_.channel.binding;
    if (!clearActive())
        reservation_.target.channel.binding = target_.channel.binding;
    lastUs_ = now;
    return true;
}
void AxisSession::serviceClear(uint64_t now) noexcept {
    if (!clearActive())
        return;
    // As for an enable: the frozen reservation identifies this clear, with clearTarget_ its current
    // target, and real currentness is checked below, so that a terminal is consumed with its evidence
    // even after its route has gone.
    if (pending_.owner) {
        C::SdoCompletion evidence;
        if (!takeTerminal(evidence))
            return;
        // As for a move: a cancel this session did not make, such as another producer's urgent operation
        // on this reservation, is recorded as INVALIDATED, so that the clear reports no cancel of its own.
        // A revoked reservation or a transmit guard's refusal already reads as an invalidation.
        if (evidence.outcome == C::SdoOutcome::CANCELLED && clearWithdrawn_ == M::ActionOutcome::NONE) {
            clearWithdrawn_ = M::ActionOutcome::INVALIDATED;
            L::noteActionWithdrawal(clear_, reservation_, clearTarget_, M::ActionOutcome::INVALIDATED, now);
        }
        if (!L::advanceAction(clear_, reservation_, clearTarget_, evidence, now).isOk()) {
            endClear(clearWithdrawn_ != M::ActionOutcome::NONE ? clearWithdrawn_
                                                               : M::ActionOutcome::INVALIDATED,
                     now);
            return;
        }
        if (!clearActive()) {
            afterClear();
            return;
        }
    }
    if (clearWithdrawn_ != M::ActionOutcome::NONE || now >= clear_.deadlineUs || !usable()) {
        endClear(now >= clear_.deadlineUs                       ? M::ActionOutcome::DEADLINE
                 : clearWithdrawn_ != M::ActionOutcome::NONE ? clearWithdrawn_
                                                             : M::ActionOutcome::INVALIDATED,
                 now);
        return;
    }
    // A counter clear reads on the epoch its 1 advanced, so the owner moves there before the first read.
    // A refusal is offered again on a later turn, until the deadline: it sends nothing.
    if (clear_.phase != L::ActionPhase::COMMAND && !syncCounter(now))
        return;
    L::PreparedAction work;
    if (!L::nextAction(clear_, reservation_, clearTarget_, now, work).isOk()) {
        endClear(M::ActionOutcome::INVALIDATED, now);
        return;
    }
    if (!work.ready)
        return;
    const BusAdmission admission = admitWork(work.transfer, now);
    if (admission == BusAdmission::RESULTS_FULL)
        return; // Unsent, so the same work is simply offered again.
    if (admission != BusAdmission::ACCEPTED) {
        endClear(M::ActionOutcome::INVALIDATED, now);
        return;
    }
    if (work.transfer.direction != C::SdoDirection::DOWNLOAD)
        return;
    // Nothing leaves before the next owner turn, so the notice is made here and the terminal refines it.
    // For a counter clear's 1 it is also the coordinate withdrawal, before the frame could leave. If it
    // refuses, withdrawing cancels the write before any turn could carry it.
    const M::Status noted =
        clear_.actionKind == M::ActionKind::SET_DEVICE_POSITION
            ? L::noteActionTransmission(clear_, reservation_, clearTarget_, *clearAxis_,
                                        *clearReference_, now)
            : L::noteActionTransmission(clear_, reservation_, clearTarget_, now);
    if (!noted.isOk())
        withdrawClear(M::ActionOutcome::INVALIDATED, now);
}
// Inside the owner's turn: reads this session and its borrowed inputs, and makes no owner call.
// A fault the application has decided but not yet handled: the owner received its EMCY earlier in
// this turn, before transmitting, so the download it would hand over now must not leave. The action
// it belongs to is withdrawn as cancelEnable, cancelMove or cancelClear with DRIVE_FAULT would
// withdraw it. Inside the owner's turn only local records change, and the refusal itself closes the
// download unsent, so no owner cancel is needed. A stop and any other download are not this
// session's action.
bool AxisSession::holdForFault(const C::SdoTransfer& transfer, uint64_t now) noexcept {
    const M::ActionOutcome fault = M::ActionOutcome::DRIVE_FAULT;
    if (homeActive() && transfer.operation == motion_.home.operation) {
        noteFault(now);
        if (homeWithdrawn_ == M::HomeInterruption::NONE) {
            homeWithdrawn_ = M::HomeInterruption::DRIVE_FAULT;
            L::noteHomeWithdrawal(motion_.home, homeReservation_, homeTarget_, homeWithdrawn_, now);
        }
        return true;
    }
    if (enableActive() && transfer.operation == enable_.operation) {
        noteFault(now);
        if (enableWithdrawn_ == M::ActionOutcome::NONE) {
            enableWithdrawn_ = fault;
            if (!L::noteActionWithdrawal(enable_, reservation_, reservation_.target, fault, now)
                     .isOk())
                L::noteActionWithdrawal(enable_, reservation_, reservation_.target,
                                        M::ActionOutcome::INVALIDATED, now);
        }
        return true;
    }
    if (moveActive() && transfer.operation == activeMove().operation) {
        noteFault(now);
        if (moveWithdrawn_ == M::MoveInterruption::NONE) {
            moveWithdrawn_ = M::MoveInterruption::DRIVE_FAULT;
            if (!L::noteMoveWithdrawal(activeMove(), reservation_, reservation_.target,
                                       M::MoveInterruption::DRIVE_FAULT, now)
                     .isOk())
                L::noteMoveWithdrawal(activeMove(), reservation_, reservation_.target,
                                      M::MoveInterruption::INVALIDATED, now);
        }
        return true;
    }
    if (velocityActive() && transfer.operation == motion_.velocity.operation) {
        noteFault(now);
        if (velocityWithdrawn_ == M::VelocityInterruption::NONE) {
            velocityWithdrawn_ = M::VelocityInterruption::DRIVE_FAULT;
            L::noteVelocityWithdrawal(motion_.velocity, reservation_, reservation_.target,
                                      velocityWithdrawn_, now);
        }
        return true;
    }
    if (clearActive() && transfer.operation == clear_.operation) {
        if (clearWithdrawn_ == M::ActionOutcome::NONE) {
            clearWithdrawn_ = fault;
            if (!L::noteActionWithdrawal(clear_, reservation_, clearTarget_, fault, now).isOk())
                L::noteActionWithdrawal(clear_, reservation_, clearTarget_,
                                        M::ActionOutcome::INVALIDATED, now);
        }
        return true;
    }
    return false;
}
bool AxisSession::ownsDownload(SequenceId sequence, const C::SdoTransfer& transfer) const noexcept {
    return open_ && sameSequence(sequence, sequence_) &&
           transfer.direction == C::SdoDirection::DOWNLOAD &&
           ((pending_.owner && sameDownload(pendingWork_, transfer)) ||
            (urgent_.owner && sameDownload(urgentWork_, transfer)));
}
bool AxisSession::preflight(SequenceId sequence, const C::SdoTransfer& transfer, uint64_t now,
                            bool driveFault) noexcept {
    if (!sameSequence(sequence, sequence_) || transfer.direction != C::SdoDirection::DOWNLOAD)
        return true;
    // A session time ahead of the owner's can only have aged the inputs further.
    const uint64_t at = now < lastUs_ ? lastUs_ : now;
    if (positionParameter_.owner && sameRequest(positionParameter_, pending_) &&
        sameDownload(pendingWork_, transfer) && !positionPulseAllowed(reservation_, transfer, at, positionSubdivisionAgeUs_))
        return false;
    if (stopAdmissionPdo_ && urgent_.owner && sameDownload(urgentWork_, transfer) &&
        !decisionCurrent(pdoRead_, at))
        return false;
    if ((moveActive() || homeActive() || velocityActive()) && !urgent_.owner) {
        // A completed observation supplies the next decision, even if it came by SDO after
        // the TPDO used at admission was withdrawn. Before that, the admission still governs.
        const auto& latest = moveReads_[moveComplete_];
        const auto& report = latest.state != M::ReadState::SUCCEEDED && admissionPdo_ ? pdoRead_ : latest;
        if (!decisionCurrent(report, at))
            return false;
    }
    if (driveFault && holdForFault(transfer, at))
        return false;
    // A withdrawn action's word must not leave after its withdrawal, though it waited in the owner.
    if (enableActive() && transfer.operation == enable_.operation)
        return enableWithdrawn_ == M::ActionOutcome::NONE;
    if (clearActive() && guard_.state == WordSevenGuardState::RELEASE &&
        transfer.operation == guard_.releaseOperation &&
        (at < guardEarliestUs_ || M::ageGuardExceeded(guardEarliestUs_, at, clear_.options.maximumAgeUs)))
        return false;
    if (clearActive() && transfer.operation == clear_.operation)
        return clearWithdrawn_ ==
               M::ActionOutcome::NONE; // Withdrawn while it waited; its cancel lost.
    if (homeActive() && transfer.operation == motion_.home.operation) {
        if (homeWithdrawn_ != M::HomeInterruption::NONE)
            return false;
        const auto& sample = motion_.home.admission;
        M::Status checked = checkPdoAge(sample.source, sample.earliestUs, at, static_cast<int32_t>(M::HomeError::TIME));
        if (checked)
            checked = L::validateHomeAdmission(motion_.home, homeReservation_, homeTarget_, *homeAxis_, at);
        if (checked)
            return true;
        homeRefusal_ = checked;
        return false;
    }
    if (velocityActive() && transfer.operation == motion_.velocity.operation) {
        if (velocityWithdrawn_ != M::VelocityInterruption::NONE)
            return false;
        const auto& sample = motion_.velocity.latest;
        M::Status checked = checkPdoAge(sample.source, sample.earliestUs, at, static_cast<int32_t>(M::VelocityError::TIME));
        if (checked)
            checked = L::validateVelocityAdmission(motion_.velocity, reservation_, reservation_.target, *velocityAxis_, at);
        if (checked.isOk())
            return true;
        velocityRefusal_ = checked;
        return false;
    }
    if (!moveActive() || transfer.operation != activeMove().operation)
        return true;
    if (moveWithdrawn_ != M::MoveInterruption::NONE)
        return false; // Withdrawn while it waited, and its cancel did not win.
    const bool rearm = activeMove().phase == L::MovePhase::REARM;
    const auto& sample = rearm || replacementActive_ ? activeMove().latest : activeMove().admission;
    M::Status checked = checkPdoAge(sample.source, sample.earliestUs, at, static_cast<int32_t>(M::MoveError::TIME));
    if (checked && !rearm)
        checked = L::validateMoveAdmission(activeMove(), reservation_, *moveAxis_, moveReference_, at);
    if (checked.isOk())
        return true;
    moveRefusal_ = checked;
    return false;
}
// Fresh MONITORS reporting the controller not running. Absent or stale state is not this report.
bool AxisSession::freshlyIdle(const L::ReadContext& state, const StopPolicy& policy,
                              uint64_t now) const noexcept {
    L::StateObservation monitors;
    return L::getDecisionBlock(state, L::StateBlock::MONITORS, target_, now,
                            policy.options.maximumAgeUs, monitors, L::DECISION_MONITOR) &&
           !(monitors.monitor & L::MONITOR_RUNNING) &&
           (!velocityNeedsStop_ || monitors.window.earliestUs >= velocityCommandAfterUs_) &&
           (!homeNeedsStop_ || monitors.window.earliestUs >= homeCommandAfterUs_);
}
// Fresh evidence that this drive is idle and outside the stop's states refuses both paths:
// nothing establishes what 000B does in those states. A running report keeps the stop. So does a
// velocity word that may still start the drive: a report after it need not show it yet (trial 1009:
// 6041 still 8033 after the acknowledged 000F, running 37 s later), so no idle report refuses a stop
// while that fence stands.
bool AxisSession::stateRefuses(const L::ReadContext& state, const StopPolicy& policy,
                               uint64_t now) const noexcept {
    L::StateObservation monitors, status;
    const uint64_t age = policy.options.maximumAgeUs;
    if (!L::getDecisionBlock(state, L::StateBlock::MONITORS, target_, now, age, monitors, L::DECISION_MONITOR) ||
        (monitors.monitor & L::MONITOR_RUNNING) || velocityNeedsStop_ ||
        (homeNeedsStop_ && monitors.window.earliestUs < homeCommandAfterUs_))
        return false;
    return (monitors.monitor & (L::MONITOR_ALARM | L::MONITOR_RELEASED)) ||
           (L::getDecisionBlock(state, L::StateBlock::STATUS, target_, now, age, status, L::DECISION_STOP) &&
            ((status.modeRaw != 1 && status.modeRaw != 6) || (status.statusword & 7u) != 7));
}
bool AxisSession::acknowledgeStandstill(const L::ReadContext& fallback, uint64_t maximumAgeUs,
                                        uint64_t now, uint64_t earliestUs) noexcept {
    if (!open_ || busy() || now < latestUs())
        return false;
    // Restrict the optional PDO candidate itself to the application incident. A pre-incident
    // PDO must never replace a fresh caller SDO solely because both fit the ordinary age cap.
    if (earliestUs > now) return false;
    const L::ReadContext& state = decisionState(fallback, L::DECISION_MONITOR | L::DECISION_VELOCITY, now, maximumAgeUs, earliestUs);
    if (!decisionReusable(state, now, 0) || state.state != M::ReadState::SUCCEEDED || state.invalidated || state.uncertain)
        return false;
    L::StateObservation monitors, feedback;
    if (!L::getDecisionBlock(state, L::StateBlock::MONITORS, target_, now, maximumAgeUs, monitors, L::DECISION_MONITOR) ||
        !L::getDecisionBlock(state, L::StateBlock::FEEDBACK, target_, now, maximumAgeUs, feedback, L::DECISION_VELOCITY) ||
        monitors.window.earliestUs < lastWriteUs_ || feedback.window.earliestUs < lastWriteUs_ ||
        monitors.window.earliestUs < earliestUs || feedback.window.earliestUs < earliestUs ||
        (monitors.monitor & L::MONITOR_RUNNING) || feedback.actualVelocity != 0)
        return false;
    moveFenced_ = velocityNeedsStop_ = homeNeedsStop_ = false;
    lastUs_ = now;
    return true;
}
bool AxisSession::acknowledgeStandstill(const L::ReadContext& earlier, const L::ReadContext& later,
                                        uint64_t maximumAgeUs, uint64_t now, uint64_t earliestUs) noexcept {
    if (!open_ || busy() || now < latestUs() || earliestUs > now ||
        !releasedAtRest(earlier, later, maximumAgeUs, now, earliestUs, false))
        return false;
    moveFenced_ = velocityNeedsStop_ = homeNeedsStop_ = false;
    lastUs_ = now;
    return true;
}
// 2026-12-10 (A3): the fault fence had no way back but a new session object, so every routed EMCY cost an
// MCU restart. It now ends on the application's explicit acknowledgment of fresh fault-free reads.
bool AxisSession::acknowledgeFaultCleared(const L::ReadContext& earlier, const L::ReadContext& later,
                                          uint64_t maximumAgeUs, uint64_t now, uint64_t earliestUs) noexcept {
    // clearBlocked_ is not a fault fact: a clear's 1 that may still be held stays until a new object.
    if (!open_ || busy() || clearBlocked_ || now < latestUs() || earliestUs > now)
        return false;
    // Reads from before the routed fault describe the drive before it; they cannot show the fault gone.
    const uint64_t after = earliestUs > faultBlockedUs_ ? earliestUs : faultBlockedUs_;
    if (!releasedAtRest(earlier, later, maximumAgeUs, now, after, true))
        return false;
    faultBlocked_ = false;
    lastUs_ = now;
    return true;
}
void AxisSession::noteFault(uint64_t now) noexcept {
    faultBlocked_ = true;
    if (now > faultBlockedUs_)
        faultBlockedUs_ = now;
}
// The two-read judgment of both acknowledgments: two complete SDO reads of a released drive at rest, the
// later one's standstill blocks wholly after the earlier one's at the same 6064, every block fresh and
// acquired at or after this session's latest write and earliestUs. faultFree also needs ERRORS, 1001 and
// 603F both 0, the 2100 alarm bit and 6041 bits 3 and 7 clear.
bool AxisSession::releasedAtRest(const L::ReadContext& earlier, const L::ReadContext& later, uint64_t maximumAgeUs,
                                 uint64_t now, uint64_t earliestUs, bool faultFree) const noexcept {
    // 6041 bit 1 (switched on) and bit 2 (operation enabled): a released report with either set is refused.
    // 6041 bit 3 (ZH86 p12) or bit 7 (EN86 p12, OP86 p10): the alarm bits the alarm clear's completion and the
    // release table also judge.
    constexpr uint16_t SWITCHED_ON_OR_ENABLED = 0x0006, ALARM_BITS = 0x0088;
    if (&earlier == &later)
        return false;
    const L::ReadContext* const reads[] = {&earlier, &later};
    const L::StateBlock blocks[] = {L::StateBlock::ERRORS, L::StateBlock::MONITORS, L::StateBlock::STATUS,
                                    L::StateBlock::FEEDBACK};
    // One observation at a time keeps the owner task's stack small; only the judged values are kept.
    L::StateObservation block;
    int32_t position[2] = {};
    uint64_t firstUs[2] = {}, endUs[2] = {};
    for (unsigned i = 0; i < 2; ++i) {
        const L::ReadContext& read = *reads[i];
        if (read.source == L::ReadSource::TPDO_DECISION || read.state != M::ReadState::SUCCEEDED ||
            read.invalidated || read.uncertain)
            return false;
        firstUs[i] = UINT64_MAX;
        for (unsigned k = faultFree ? 0 : 1; k < sizeof blocks / sizeof blocks[0]; ++k) {
            const L::StateBlock b = blocks[k];
            if (!L::getStateBlock(read, b, target_, now, maximumAgeUs, block) || block.window.earliestUs < lastWriteUs_ ||
                block.window.earliestUs < earliestUs)
                return false;
            // The order judges the standstill blocks alone, as before ERRORS joined them: back to back, a
            // later read's 1001 may be sent in the turn that received the earlier read's 606C.
            if (b != L::StateBlock::ERRORS && block.window.earliestUs < firstUs[i])
                firstUs[i] = block.window.earliestUs;
            if (b != L::StateBlock::ERRORS && block.window.latestUs > endUs[i])
                endUs[i] = block.window.latestUs;
            if ((b == L::StateBlock::ERRORS && (block.errorRegister || block.errorCode)) ||
                (b == L::StateBlock::MONITORS &&
                 (!(block.monitor & L::MONITOR_RELEASED) || (faultFree && (block.monitor & L::MONITOR_ALARM)))) ||
                (b == L::StateBlock::STATUS &&
                 ((block.statusword & SWITCHED_ON_OR_ENABLED) || (faultFree && (block.statusword & ALARM_BITS)))) ||
                (b == L::StateBlock::FEEDBACK && block.actualVelocity != 0))
                return false;
            if (b == L::StateBlock::FEEDBACK)
                position[i] = block.actualPosition;
        }
    }
    // Two reports of one standstill: the later read's MONITORS, STATUS and FEEDBACK wholly after the earlier
    // read's, at the same 6064.
    return firstUs[1] > endUs[0] && position[0] == position[1];
}
// A complete STATUS and MONITORS report younger than the stop's age cap; at is its earliest bound.
bool AxisSession::stopState(const L::ReadContext& state, uint64_t maximumAgeUs, uint64_t now,
                            uint64_t& at) const noexcept {
    M::TimingPolicy timing;
    if (state.source == L::ReadSource::TPDO_DECISION && owner_.timing(target_.channel.binding, timing) &&
        timing.pdoAgeUs && (!maximumAgeUs || timing.pdoAgeUs < maximumAgeUs))
        maximumAgeUs = timing.pdoAgeUs;
    L::ReadWindow status, monitors;
    if (state.state != M::ReadState::SUCCEEDED || state.invalidated || state.uncertain ||
        !decisionCurrent(state, now) ||
        !L::validateDecisionBlock(state, L::StateBlock::STATUS, target_, now, maximumAgeUs, status, L::DECISION_STOP) ||
        !L::validateDecisionBlock(state, L::StateBlock::MONITORS, target_, now, maximumAgeUs, monitors, L::DECISION_MONITOR))
        return false;
    at = status.earliestUs < monitors.earliestUs ? status.earliestUs : monitors.earliestUs;
    return true;
}
// The freshest complete report this session holds (2026-11-17): the caller's, the latest motion cycle,
// or the other stop kind's last observation cycle. A stop after a stop is then sequenced on its
// predecessor's fresh report instead of falling to the best-effort path. The slot being prepared is
// never a candidate: prepareStop's output must not overlap its input.
const L::ReadContext& AxisSession::freshestStopState(const L::ReadContext& state, L::StopKind kind,
                                                     uint64_t maximumAgeUs, uint64_t now) const noexcept {
    const L::ReadContext* best = &state;
    uint64_t bestAt = 0;
    bool found = stopState(state, maximumAgeUs, now, bestAt);
    const unsigned other = kind == L::StopKind::HALT ? 1u : 0u;
    const L::ReadContext* candidates[] = {&moveReads_[moveComplete_], &stops_[other].read};
    for (const L::ReadContext* c : candidates) {
        uint64_t at = 0;
        if (c != &state && stopState(*c, maximumAgeUs, now, at) && (!found || at > bestAt)) {
            best = c;
            bestAt = at;
            found = true;
        }
    }
    return *best;
}
void AxisSession::withdrawForStop(uint64_t now) noexcept {
    // The owner can still cancel a queued download at its latest valid time.
    const uint64_t latest = latestUs();
    const uint64_t at = now < latest ? latest : now;
    if (open_ && (guardParent_ || guard_.state == WordSevenGuardState::READING)) {
        guardWithdrawn_ = true;
        if (guard_.state == WordSevenGuardState::READING && pending_.owner &&
            !owner_.result(pending_) && !owner_.mayHaveTransmitted(pending_))
            owner_.cancel(pending_, at);
    }
    if (open_ && ((enableActive() && enableWithdrawn_ == M::ActionOutcome::NONE) ||
                  (moveActive() && moveWithdrawn_ == M::MoveInterruption::NONE) ||
                  (velocityActive() && !requestingVelocityStop_ &&
                   velocityWithdrawn_ == M::VelocityInterruption::NONE) ||
                  (homeActive() && homeWithdrawn_ == M::HomeInterruption::NONE) ||
                  (clearActive() && clearWithdrawn_ == M::ActionOutcome::NONE))) {
        withdrawEnable(M::ActionOutcome::CANCELLED, at);
        withdrawMove(M::MoveInterruption::STOP, at);
        if (!requestingVelocityStop_)
            withdrawVelocity(M::VelocityInterruption::STOP, at);
        withdrawHome(M::HomeInterruption::STOP, at);
        withdrawClear(M::ActionOutcome::CANCELLED, at);
        lastUs_ = at;
    }
}
StopPath AxisSession::requestStop(L::StopKind kind, const L::ReadContext& requestedState,
                                  const StopPolicy& requested, uint64_t now, M::Status* refusal) noexcept {
    const auto reject = [refusal](const char* reason) {
        if (refusal)
            *refusal = M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ActionError::STATE), reason);
        return StopPath::NONE;
    };
    const uint64_t latest = latestUs();
    withdrawForStop(now);
    // These widths concern identity and group reads. A stop reads neither, so they cannot refuse a stop.
    StopPolicy policy = requested;
    policy.options.service.identityWidths = L::IdentityWidths::DECLARED_U16;
    policy.options.service.countWidths = L::CountWidths::DECLARED_U8;

    if (!open_)
        return reject("INVALID_BINDING: axis is closed");
    if (policy.options.maximumAgeUs && policy.options.maximumAgeUs < M::minimumStopAgeUs(policy.options.service.responseTimeoutUs))
        return reject("maximumAgeUs below the five-field stop service budget");
    if (kind > L::StopKind::QUICK_STOP || now < latest || policy.deadlineUs <= now ||
        (policy.bestEffortDeadlineUs && policy.bestEffortDeadlineUs < policy.deadlineUs) ||
        !L::stopOptionsValid(policy.options))
        return reject("invalid stop binding, kind, deadline or timing policy");
    const bool escalating = stopActive();
    if (escalating && (path_ != StopPath::CONFIRMED || activeKind_ != L::StopKind::HALT ||
                       kind != L::StopKind::QUICK_STOP))
        return reject("URGENT_FULL: another stop owns this channel"); // Upward only, and nothing outranks a stop already on 000B.
    if (superseded_.owner && kind == L::StopKind::HALT)
        return reject("RESULTS_FULL: an earlier HALT is still settling"); // Its context is still waiting for that terminal.
    withdrawIfStale();
    const Sequence* s = usable() ? owner_.sequence(sequence_) : nullptr;
    const uint32_t last = s && s->operation > operation_ ? s->operation : operation_;
    // One sequenced stop, one fallback and one held stop can each need an identity.
    if (last > UINT32_MAX - 3)
        return reject("IDS_EXHAUSTED: stop operation identities");
    if (kind == L::StopKind::HALT && controlPresent_ && !L::stopPredecessorAllowed(word(control_.transfer), kind))
        return reject("HALT predecessor does not permit 010F");
    const L::ReadContext& sdo = freshestStopState(requestedState, kind, policy.options.maximumAgeUs, now);
    const bool sampled = !escalating && pdoCycle(pdoRead_, L::DECISION_STOP, last + 1, nullptr, now, policy.options.maximumAgeUs);
    uint64_t sdoAt = 0;
    const bool retained = sampled && stopState(sdo, policy.options.maximumAgeUs, now, sdoAt);
    const L::ReadContext& state = sampled && !(retained && sdoAt > pdoRead_.startedUs) ? pdoRead_ : sdo;
    const uint32_t next = last + 1;
    // Check everything before the owner moves; the context is written only once that succeeded.
    L::ActionContext& slot = stops_[static_cast<unsigned>(kind)];
    L::ActionContext& halt = stops_[static_cast<unsigned>(L::StopKind::HALT)];
    const bool pdoEscalation = escalating && halt.statusObservation.fieldCount &&
                               halt.statusObservation.fields[0].source == L::ReadSource::TPDO_DECISION;
    uint64_t projectionAt = 0;
    const bool escalationCurrent = !pdoEscalation ||
        (stopState(pdoRead_, policy.options.maximumAgeUs, now, projectionAt) && sameStopProjection(pdoRead_, halt));
    const M::Status prepared =
        !escalationCurrent ? M::Status(M::Err::INVALID_CONFIG, 0, "HALT observation route was withdrawn")
        : escalating ? L::validateEscalation(slot, halt, next, now, policy.deadlineUs, policy.options)
        : controlPresent_ ? L::validateStop(slot, reservation_, state, control_, kind, next, now,
                                            policy.deadlineUs, policy.options)
                          : M::Status(M::Err::INVALID_CONFIG, 0, "no latest controlword");
    // The finite run's own stop: its acknowledged 000F is still the latest word and no checked stop
    // has settled it. A report after that word need not show it yet, so neither the drive's report
    // nor its age refuses the stop that follows it; its result stays unqualified (unqualifiedStop_).
    const bool own =
        motionKind_ == MotionStorageKind::VELOCITY && s && !escalating && !prepared.isOk() &&
        velocityNeedsStop_ && controlPresent_ &&
        L::validateVelocityStop(slot, motion_.velocity, reservation_, reservation_.target, control_,
                                kind, next, now, policy.deadlineUs, policy.options)
            .isOk();
    // freshestStopState returns the caller's input if no report qualifies. The
    // attended exceptions need current routes and the binding age limit too,
    // including any feedback acquired before STATUS and MONITORS.
    uint64_t earliest = 0;
    const bool causalState = stopState(state, policy.options.maximumAgeUs, now, earliest) &&
                             earliest >= lastWriteUs_;
    // A stop-only projection can tie a retained motion report. Require both
    // reports to agree on the halt and keep the velocity evidence for preflight.
    const bool tiedFeedback = retained && sdoAt == pdoRead_.startedUs &&
                              sdo.source == L::ReadSource::TPDO_DECISION &&
                              (sdo.blockMask & (1u << unsigned(L::StateBlock::FEEDBACK)));
    const L::ReadContext& haltedState = tiedFeedback ? sdo : state;
    const bool attended = policy.attendedExperiment && kind == L::StopKind::QUICK_STOP && causalState &&
                          checkPdoAge(haltedState.source, haltedState.startedUs, now, 0).isOk() &&
                          (!tiedFeedback || L::validateHaltedVelocityReport(state, target_, lastWriteUs_, now,
                                                                           policy.options.maximumAgeUs).isOk());
    // S18: the attendant's one 000B of a drive the run's own HALT left halted, which the idle report
    // below would refuse; no other route leaves that state. Unqualified, like the run's 000F stop.
    const bool halted =
        motionKind_ == MotionStorageKind::VELOCITY && s && !escalating && !prepared.isOk() &&
        !own && attended && controlPresent_ &&
        L::validateHaltedVelocityQuickStop(slot, motion_.velocity, reservation_,
                                           reservation_.target, haltedState, control_, next, now,
                                           policy.deadlineUs, policy.options)
            .isOk();
    // The same experiment with no controlword history in this boot, as after an MCU restart: no latest
    // word and no write of this object but a mode selection (motionWritten_), so no stop can be
    // sequenced. On exactly the halted report the DEC-2 000B goes where the idle report would refuse;
    // that result never succeeds or clears a fence, and this stop's own write ends the exception.
    const bool haltedUnknown = !controlPresent_ && !motionWritten_ && !escalating &&
                               attended &&
                               L::validateHaltedVelocityReport(haltedState, target_, lastWriteUs_, now,
                                                               policy.options.maximumAgeUs)
                                   .isOk();
    if (policy.attendedExperiment && !controlPresent_ && motionWritten_ &&
        L::validateHaltedVelocityReport(state, target_, 0, now, policy.options.maximumAgeUs))
        return reject("attended halted-state stop needs an unused motion history");
    // A known word with no stop arrow, such as enable word 6 or 7, refuses only on a fresh idle report.
    // A fresh running report, or no fresh report, takes 000B, as the same word still in flight would.
    if (causalState && !own && !halted && !haltedUnknown &&
        ((controlPresent_ && !L::stopPredecessorAllowed(word(control_.transfer), kind) &&
          freshlyIdle(state, policy, now)) ||
         stateRefuses(state, policy, now)))
        return reject("reported drive state does not permit the selected stop");
    const bool sequenced = s && ((prepared.isOk() && (escalating || causalState)) || own || halted);
    const bool acquire = !sequenced && !escalating && s && controlPresent_ &&
                         L::stopPredecessorAllowed(word(control_.transfer), kind) && !causalState;
    const bool best = !sequenced && !acquire && kind == L::StopKind::QUICK_STOP && policy.bestEffortDeadlineUs;
    const BusAdmission ownerStatus = owner_.checkStop(target_.channel, now, best);
    if (!(escalating && (ownerStatus == BusAdmission::URGENT_FULL || ownerStatus == BusAdmission::RESULTS_FULL))) {
        switch (ownerStatus) {
        case BusAdmission::ACCEPTED: break;
        case BusAdmission::NO_TRANSPORT: return reject("NO_TRANSPORT");
        case BusAdmission::INHIBITED: return reject("INHIBITED: controller");
        case BusAdmission::INVALID_BINDING: return reject("INVALID_BINDING");
        case BusAdmission::ROUTE_BLOCKED: return reject("ROUTE_BLOCKED");
        case BusAdmission::NMT_BLOCKED: return reject("NMT_BLOCKED");
        case BusAdmission::IDS_EXHAUSTED: return reject("IDS_EXHAUSTED: owner request identities");
        case BusAdmission::URGENT_FULL: return reject("URGENT_FULL");
        case BusAdmission::RESULTS_FULL: return reject("RESULTS_FULL");
        default: return reject("invalid stop admission");
        }
    }
    if (!sequenced && !acquire && !best)
        return reject(controlPresent_ ? prepared.msg : "stop needs acknowledged controlword history");
    M::Generation node = 0;
    uint32_t sessions = 0;
    if (best && (!policy.bestEffortDeadlineUs || now >= policy.bestEffortDeadlineUs ||
                       !owner_.nodeEpochs(target_.channel.binding, node, sessions) ||
                       sessions != serverSessions_))
        return reject("best-effort stop binding or deadline unavailable");
    const uint64_t deadline = !best ? policy.deadlineUs : policy.bestEffortDeadlineUs;
    if (s && !owner_.beginUrgentOperation(sequence_, next, deadline, now) && !best)
        return reject("owner refused urgent stop operation");
    if (sequenced) {
        // Same values as the check above, and only the owner moved, so neither can refuse.
        if (escalating)
            L::prepareEscalation(slot, halt, next, now, policy.deadlineUs, policy.options);
        else if (own)
            L::prepareVelocityStop(slot, motion_.velocity, reservation_, reservation_.target,
                                   control_, kind, next, now, policy.deadlineUs, policy.options);
        else if (halted)
            L::prepareHaltedVelocityQuickStop(slot, motion_.velocity, reservation_,
                                              reservation_.target, haltedState, control_, next, now,
                                              policy.deadlineUs, policy.options);
        else
            L::prepareStop(slot, reservation_, state, control_, kind, next, now, policy.deadlineUs,
                           policy.options);
    }
    stopAdmissionPdo_ = sequenced && (pdoEscalation || (!escalating && !own && state.source == L::ReadSource::TPDO_DECISION));
    const L::ReadContext& admission = halted ? haltedState : state;
    if (stopAdmissionPdo_ && !escalating && &admission != &pdoRead_)
        pdoRead_ = admission;
    unqualifiedStop_ = own || halted;
    if (escalating) {
        // Its in-flight request settles into its own context and holds the slot until then.
        L::ActionContext& old = stops_[static_cast<unsigned>(L::StopKind::HALT)];
        superseded_ = urgent_;
        urgent_ = RequestId();
        // Superseded by escalation. With a request in flight its terminal is kept as evidence only,
        // so a cycle completing in it cannot end this HALT as SUCCEEDED.
        if (!superseded_.owner)
            L::advanceAction(old, reservation_, reservation_.target, M::ActionOutcome::CANCELLED,
                             now);
        else
            L::noteActionWithdrawal(old, reservation_, reservation_.target,
                                    M::ActionOutcome::CANCELLED, now);
    }
    policy_ = policy;
    stopRequest_ = acquire ? next + 1 : next;
    operation_ = stopRequest_;
    if (motionKind_ == MotionStorageKind::HOME && !homeStopOperation_ &&
        motion_.home.state != M::ActionState::EMPTY &&
        (homeActive() || homeNeedsStop_ || motion_.home.interruption == M::HomeInterruption::STOP))
        homeStopOperation_ = stopRequest_;
    suspended_ = RequestId(); // From here the stop decides the latest word.
    positionParameter_ = RequestId();
    motionWritten_ = true; // Whichever path this takes, a stop frame may reach the drive.
    if (!acquire)
        lastWriteUs_ = now;
    recoveryUsed_ = false;
    const uint32_t epoch = owner_.controllerEpoch();
    epochLimit_ = owner_.recoveryActive() ? epoch : epoch + 1; // A running recovery is the one.
    lastUs_ = now;
    if (acquire) {
        activeKind_ = kind;
        const uint8_t mask = (1u << unsigned(L::StateBlock::STATUS)) | (1u << unsigned(L::StateBlock::MONITORS));
        const M::Status read = L::prepareState(pdoRead_, target_, next, now, deadline, policy.options.service, mask);
        path_ = StopPath::ACQUIRING;
        if (read)
            serviceStopRead(now);
        else
            endStopRead(M::ActionOutcome::INVALIDATED, read, now);
    } else if (sequenced) {
        activeKind_ = kind;
        sequencedFallback_[static_cast<unsigned>(kind)] = false;
        path_ = StopPath::CONFIRMED;
        serviceConfirmed(now);
    } else {
        activeKind_ = L::StopKind::QUICK_STOP;
        if (!startBestEffort(now))
            path_ = StopPath::FINISHED;
    }
    return path_;
}
void AxisSession::armWordSevenGuard(const L::IdentityObservation& identity, uint32_t parent,
                                   bool velocity) noexcept {
    guard_ = WordSevenGuard();
    guardIdentity_ = identity;
    guardParent_ = parent;
    guardVelocity_ = velocity;
    guardWithdrawn_ = false;
}
void AxisSession::refuseWordSevenGuard(const char* reason) noexcept {
    guard_.state = WordSevenGuardState::REFUSED;
    guard_.status = M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ActionError::STATE), reason);
}
void AxisSession::serviceWordSevenGuard(uint64_t now) noexcept {
    if (!guardParent_ && guard_.state != WordSevenGuardState::READING)
        return;
    const L::VelocityContext& velocity = velocityAction();
    const uint32_t parent = guardVelocity_ ? velocity.operation : enable_.operation;
    const M::ActionState state = guardVelocity_ ? velocity.state : enable_.state;
    if (state == M::ActionState::ACTIVE)
        return; // The original transfer must first settle with its own possible-TX evidence.
    const uint8_t mask = guardVelocity_ ? velocity.commandEvidenceMask : enable_.commandEvidenceMask;
    const C::SdoCompletion* history = guardVelocity_ ? velocity.commandHistory : enable_.commandHistory;
    const L::ReadContext& cycle = guardVelocity_ ? velocityObservation() : enable_.read;
    const uint64_t deadline = guardVelocity_ ? velocity.deadlineUs : enable_.deadlineUs;
    L::ActionOptions options;
    if (guardVelocity_) {
        options.service = velocity.options.service;
        options.service.identityWidths = L::IdentityWidths::DECLARED_U16;
        options.service.countWidths = L::CountWidths::DECLARED_U8;
        options.maximumAgeUs = velocity.options.maximumAgeUs;
        options.observationIntervalUs = velocity.options.pollIntervalUs;
        options.wordSevenRelease = velocity.options.wordSevenRelease;
    } else
        options = enable_.options;
    const uint8_t errorsMask = uint8_t(1u << unsigned(L::StateBlock::ERRORS));
    const bool needErrors = !(cycle.blockMask & errorsMask);
    // Preserve the last complete motion cycle and the enable's entire terminal. A supplementary
    // ERRORS read uses the unused motion observation slot under this exclusive reservation.
    L::ReadContext& errors = moveReads_[1u - moveComplete_];
    if (guardParent_) {
        const uint32_t armed = guardParent_;
        guardParent_ = 0;
        if (state != M::ActionState::FAILED || parent != armed || !(mask & 2u) ||
            !history[1].protocolAcknowledged ||
            ((mask & 4u) && history[2].transmissionPossible) ||
            ((guardVelocity_ ? velocity.transmissionNoted : enable_.transmissionNoted) && !(mask & 4u)))
            return;
        guard_.enableOperation = parent;
        // No report from word 6, failed read, or report from a prior operation can stand in for this cycle.
        if (cycle.state != M::ReadState::SUCCEEDED || cycle.operation != parent ||
            cycle.startedUs < history[1].completedUs) {
            refuseWordSevenGuard("no complete refusing word-seven cycle; no release was sent");
            return;
        }
        L::ReadWindow window;
        const L::StateBlock blocks[] = {L::StateBlock::STATUS, L::StateBlock::MONITORS, L::StateBlock::FEEDBACK};
        guardEarliestUs_ = now;
        for (L::StateBlock block : blocks) {
            if (!L::validateStateBlock(cycle, block, target_, now, options.maximumAgeUs, window)) {
                refuseWordSevenGuard("word-seven cycle is stale or incomplete; no release was sent");
                return;
            }
            if (window.earliestUs < guardEarliestUs_)
                guardEarliestUs_ = window.earliestUs;
        }
        const unsigned status = cycle.blockStart[unsigned(L::StateBlock::STATUS)];
        const unsigned monitor = cycle.blockStart[unsigned(L::StateBlock::MONITORS)];
        guard_.reportedSwitchedOn = (cycle.values[status].raw & L::STATUS_LOW_BITS) == 3 &&
                                    !(cycle.values[monitor].raw & L::MONITOR_RELEASED);
        guard_.state = WordSevenGuardState::READING;
        if (needErrors)
            L::resetRead(errors);
    }
    C::SdoCompletion terminal;
    const bool settled = pending_.owner && takeTerminal(terminal);
    if (pending_.owner)
        return;
    const Sequence* sequence = usable() ? owner_.sequence(sequence_) : nullptr;
    if (guardWithdrawn_ || stopActive() || faultBlocked_ || clearBlocked_ || !sequence ||
        sequence->operation != operation_ || owner_.controllerEpoch() != controllerEpoch_ ||
        !controlPresent_ || control_.transfer.operation != parent ||
        word(control_.transfer) != 7 || control_.completedUs != history[1].completedUs ||
        now >= deadline || now < guardEarliestUs_ || M::ageGuardExceeded(guardEarliestUs_, now, options.maximumAgeUs)) {
        refuseWordSevenGuard("word-seven report expired, superseded or invalidated; no release was sent");
        return;
    }
    if (settled && terminal.transfer.index == 0x2500) {
        // The prior velocity may retain stop debt solely from words six and seven. Its definite
        // unsent 000F and the exact latest 0007 above allow this release alone, never a standstill claim.
        guard_.state = WordSevenGuardState::REFUSED;
        uint32_t next = 0;
        guard_.status = refuseSlot(!guardVelocity_, false, now, next);
        if (!guard_.status)
            return;
        const auto prepare = [&](const L::ReleaseExperiment& experiment) {
            return L::prepareRelease(clear_, reservation_, cycle, guardIdentity_, nullptr, experiment,
                                     next, now, deadline, options, needErrors ? &errors : nullptr, &terminal);
        };
        // A matched row determines the guard's word. An explicit experiment is a fallback
        // for an unmeasured report. Both checks use the same observations and perform no I/O.
        guard_.status = prepare(L::ReleaseExperiment());
        if (!guard_.status && options.wordSevenRelease.enabled &&
            guard_.status.detail == static_cast<int32_t>(M::ActionError::STATE))
            guard_.status = prepare(options.wordSevenRelease);
        if (!guard_.status)
            return;
        guard_.releaseOperation = next;
        if (!clear_.release.decision.send) {
            // No owner work, but this retained local answer consumes its identity.
            operation_ = next;
            guard_.state = WordSevenGuardState::FINISHED;
            return;
        }
        guard_.status = beginSlot(next, deadline, now, nullptr, nullptr);
        if (!guard_.status)
            operation_ = next; // beginSlot retained a distinct, unsubmitted failed release.
        guard_.state = guard_.status ? WordSevenGuardState::RELEASE : WordSevenGuardState::FINISHED;
        return;
    }
    if (settled && (!L::advanceRead(errors, terminal, now) || errors.state == M::ReadState::FAILED)) {
        refuseWordSevenGuard("word-seven ERRORS read failed; no release was sent");
        return;
    }
    if (operation_ == parent) {
        const uint32_t next = nextOperation();
        if (!next || !owner_.beginOperation(sequence_, next, deadline, now)) {
            refuseWordSevenGuard("owner refused the word-seven observation operation");
            return;
        }
        operation_ = next;
        if (needErrors && !L::prepareState(errors, target_, next, now, deadline, options.service, errorsMask)) {
            refuseWordSevenGuard("could not prepare the missing ERRORS fields; no release was sent");
            return;
        }
    }
    C::SdoTransfer transfer;
    if (needErrors && errors.state != M::ReadState::SUCCEEDED) {
        L::PreparedRead work;
        if (!L::nextRead(errors, now, work) || !work.ready) {
            refuseWordSevenGuard("word-seven ERRORS fields unavailable; no release was sent");
            return;
        }
        transfer = work.transfer;
    } else {
        // The guard needs only the U16 selector, never 2501. Keep the ledger's unqualified read effect.
        transfer.channel = target_.channel;
        transfer.operation = transfer.request = operation_;
        transfer.step = needErrors ? uint32_t(errors.count) + 1u : 1u;
        transfer.index = L::OBJECT_2500_00.index;
        transfer.size = 2;
        transfer.deadlineUs = deadline;
        transfer.responseTimeoutUs = options.service.responseTimeoutUs;
    }
    const BusAdmission admitted = admitWork(transfer, now);
    if (admitted != BusAdmission::ACCEPTED && admitted != BusAdmission::RESULTS_FULL)
        refuseWordSevenGuard("owner refused the word-seven observation; no release was sent");
}
void AxisSession::service(uint64_t now) noexcept {
    if (!open_ || now < latestUs())
        return;
    lastUs_ = now;
    withdrawIfStale();
    settleSuperseded(now);
    serviceEnable(now);
    serviceMove(now);
    serviceVelocity(now);
    if (velocityFaultWindow_ && motionKind_ == MotionStorageKind::VELOCITY) {
        const Sequence* s = owner_.sequence(sequence_);
        if (s && s->emergencyObserved)
            L::noteVelocityFault(motion_.velocity, target_, s->watchedEmergencyCode,
                                 s->emergencyEarliestUs, s->emergencyLatestUs);
    }
    serviceHome(now);
    serviceWordSevenGuard(now);
    serviceClear(now);
    if (guard_.state == WordSevenGuardState::RELEASE && !clearActive()) {
        guard_.state = WordSevenGuardState::FINISHED;
        guard_.status = clear_.status;
    }
    switch (path_) {
    case StopPath::ACQUIRING:
        serviceStopRead(now);
        break;
    case StopPath::CONFIRMED:
        serviceConfirmed(now);
        break;
    case StopPath::BEST_EFFORT:
        serviceBestEffort(now);
        break;
    case StopPath::HELD:
        serviceHeld(now);
        break;
    default:
        break;
    }
    settleVelocityStop(now);
    settleHomeStop(now);
    if (!homeActive())
        syncHome(now);
    // A counter clear that ended before the owner could follow it, as behind a stop.
    if (!clearActive())
        syncCounter(now);
}
// An escalated HALT's terminal belongs to its own context. It is older intent, so even a
// success does not become the latest controlword, and its withdrawal was noted at escalation.
void AxisSession::settleSuperseded(uint64_t now) noexcept {
    const Completion* terminal = superseded_.owner ? owner_.result(superseded_) : nullptr;
    if (!terminal)
        return;
    L::ActionContext& old = stops_[static_cast<unsigned>(L::StopKind::HALT)];
    const C::SdoCompletion evidence = terminal->service;
    L::advanceAction(old, reservation_, reservation_.target, evidence, now);
    if (old.state == M::ActionState::ACTIVE)
        L::advanceAction(old, reservation_, reservation_.target, M::ActionOutcome::CANCELLED, now);
    owner_.release(superseded_);
    superseded_ = RequestId();
}
// A node epoch that moved with no new server session is a local controller event.
bool AxisSession::controllerMoved(M::Generation before) const noexcept {
    M::Generation node = 0;
    uint32_t sessions = 0;
    return owner_.nodeEpochs(target_.channel.binding, node, sessions) && node != before &&
           sessions == serverSessions_;
}
void AxisSession::endStopRead(M::ActionOutcome reason, M::Status status, uint64_t now) noexcept {
    L::ActionContext& action = stops_[unsigned(activeKind_)];
    L::resetAction(action);
    action.kind = activeKind_;
    action.operation = stopRequest_;
    action.reservation = reservation_;
    action.options = policy_.options;
    action.deadlineUs = policy_.deadlineUs;
    action.startedUs = pdoRead_.startedUs;
    action.servicedUs = now;
    action.state = M::ActionState::FAILED;
    action.outcome = reason;
    action.status = status;
    action.uncertain = pdoRead_.uncertain;
    action.observationEvidencePresent = pdoRead_.evidencePresent;
    if (pdoRead_.evidencePresent)
        action.observationEvidence = pdoRead_.evidence;
    path_ = StopPath::FINISHED;
}

void AxisSession::serviceStopRead(uint64_t now) noexcept {
    if (urgent_.owner) {
        const Completion* terminal = owner_.result(urgent_);
        if (!terminal)
            return;
        const M::Status advanced = L::advanceRead(pdoRead_, terminal->service, now);
        owner_.release(urgent_);
        urgent_ = RequestId();
        if (!advanced || pdoRead_.state == M::ReadState::FAILED) {
            endStopRead(now >= policy_.deadlineUs ? M::ActionOutcome::DEADLINE :
                        (!advanced ? M::ActionOutcome::INVALIDATED : readActionOutcome(pdoRead_.outcome)), advanced ? pdoRead_.status : advanced, now);
            return;
        }
    }
    if (now >= policy_.deadlineUs || !usable()) {
        endStopRead(now >= policy_.deadlineUs ? M::ActionOutcome::DEADLINE : M::ActionOutcome::INVALIDATED,
                    M::Status(M::Err::INVALID_CONFIG, 0, "stop state acquisition deadline or route lost"), now);
        return;
    }
    if (pdoRead_.state == M::ReadState::SUCCEEDED) {
        L::ActionContext& action = stops_[unsigned(activeKind_)];
        const uint32_t next = stopRequest_;
        M::Status checked = L::validateStop(action, reservation_, pdoRead_, control_, activeKind_, next,
                                            now, policy_.deadlineUs, policy_.options);
        if (!checked || !controlPresent_ || !owner_.beginUrgentOperation(sequence_, next, policy_.deadlineUs, now)) {
            endStopRead(M::ActionOutcome::OBSERVATION_SCOPE, checked ? M::Status(M::Err::INVALID_CONFIG, 0,
                        "stop predecessor or reserved route was withdrawn") : checked, now);
            return;
        }
        operation_ = next;
        L::prepareStop(action, reservation_, pdoRead_, control_, activeKind_, next, now,
                       policy_.deadlineUs, policy_.options);
        path_ = StopPath::CONFIRMED;
        serviceConfirmed(now);
        return;
    }
    L::PreparedRead work;
    const M::Status prepared = L::nextRead(pdoRead_, now, work);
    BusRequest request;
    request.sequence = sequence_;
    request.transfer = work.transfer;
    if (!prepared || !work.ready || owner_.admitUrgent(request, now, urgent_) != BusAdmission::ACCEPTED) {
        endStopRead(M::ActionOutcome::INVALIDATED, prepared ? M::Status(M::Err::INVALID_CONFIG, 0,
                    "owner refused reserved stop state read") : prepared, now);
        return;
    }
    urgentWork_ = work.transfer;
}

void AxisSession::serviceConfirmed(uint64_t now) noexcept {
    L::ActionContext& a = stops_[static_cast<unsigned>(activeKind_)];
    // The frozen reservation identifies this action. Real currentness is checked below,
    // so that a terminal is consumed with its evidence even after its route has gone.
    const L::ReadTarget& frozen = reservation_.target;
    if (urgent_.owner) {
        const Completion* terminal = owner_.result(urgent_);
        if (!terminal)
            return;
        const bool wasCommand = a.phase == L::ActionPhase::COMMAND;
        const C::SdoCompletion evidence = terminal->service;
        if (wasCommand)
            stopAdmissionPdo_ = false;
        if (wasCommand && evidence.completedUs > lastWriteUs_)
            lastWriteUs_ = evidence.completedUs;
        // A retained upload from a revoked reservation cannot clear a possible-motion fence.
        if (!wasCommand && evidence.outcome == C::SdoOutcome::SUCCESS && !usable() &&
            a.withdrawal == M::ActionOutcome::NONE)
            L::noteActionWithdrawal(a, reservation_, frozen, M::ActionOutcome::INVALIDATED, now);
        if (!L::advanceAction(a, reservation_, frozen, evidence, now).isOk())
            L::advanceAction(a, reservation_, frozen, M::ActionOutcome::INVALIDATED, now);
        owner_.release(urgent_);
        urgent_ = RequestId();
        if (wasCommand && evidence.outcome == C::SdoOutcome::SUCCESS && usable()) {
            control_ = evidence;
            controlPresent_ = true;
            controllerEpoch_ = owner_.controllerEpoch();
        }
    }
    if (a.state != M::ActionState::ACTIVE) {
        afterConfirmedEnd(now);
        return;
    }
    if (now >= a.deadlineUs || !usable()) {
        L::advanceAction(a, reservation_, frozen,
                         now >= a.deadlineUs ? M::ActionOutcome::DEADLINE
                                             : M::ActionOutcome::INVALIDATED,
                         now);
        afterConfirmedEnd(now);
        return;
    }
    if (a.phase != L::ActionPhase::COMMAND && !a.read.cursor && now >= a.eligibleUs) {
        const uint8_t fields = a.standstillObserving ? L::DECISION_MOTION :
                               a.stopModeRaw == 6 ? (L::DECISION_STOP | L::DECISION_VELOCITY) : L::DECISION_STOP;
        if (pdoCycle(pdoRead_, fields, a.operation, nullptr, now, a.options.maximumAgeUs) &&
            L::advanceAction(a, pdoRead_, reservation_, frozen, now)) {
            if (a.state != M::ActionState::ACTIVE)
                afterConfirmedEnd(now);
            return;
        }
    }
    L::PreparedAction work;
    if (!L::nextAction(a, reservation_, frozen, now, work).isOk()) {
        L::advanceAction(a, reservation_, frozen, M::ActionOutcome::INVALIDATED, now);
        afterConfirmedEnd(now);
        return;
    }
    if (!work.ready)
        return;
    BusRequest request;
    request.sequence = sequence_;
    request.transfer = work.transfer;
    RequestId id;
    const BusAdmission admission = owner_.admitUrgent(request, now, id);
    if (admission == BusAdmission::RESULTS_FULL)
        return;
    if (admission != BusAdmission::ACCEPTED) {
        L::advanceAction(a, reservation_, frozen, M::ActionOutcome::INVALIDATED, now);
        afterConfirmedEnd(now);
        return;
    }
    urgent_ = id;
    urgentWork_ = work.transfer;
    if (a.phase == L::ActionPhase::COMMAND) {
        // Nothing can leave before the next owner turn, so the boundary is noted here, and the
        // terminal refines this notice.
        dropControl();
        L::noteActionTransmission(a, reservation_, frozen, now);
    }
}
void AxisSession::afterConfirmedEnd(uint64_t now) noexcept {
    const L::ActionContext& a = stops_[static_cast<unsigned>(activeKind_)];
    path_ = StopPath::FINISHED;
    // This later stop may clear the admission fence, never the old velocity terminal. A stop admitted
    // on the run's 000F alone had no fresh running report before it, so its not-running report clears
    // nothing here; for the run's own requested stop, the run's settlement decides (afterVelocity).
    const bool checked = !unqualifiedStop_ && a.state == M::ActionState::SUCCEEDED &&
                         a.completion == M::ActionCompletion::OBSERVED;
    if (checked &&
        (motionKind_ != MotionStorageKind::VELOCITY || a.startedUs >= motion_.velocity.startedUs))
        velocityNeedsStop_ = false;
    if (checked && a.startedUs >= homeCommandAfterUs_)
        homeNeedsStop_ = false;
    if (checked) {
        checkedStopPresent_ = true;
        checkedStopUs_ = a.startedUs;
        if (moveFenced_ && a.startedUs >= moveFenceAfterUs_)
            moveFenced_ = false;
    }
    if (a.phase != L::ActionPhase::COMMAND || a.execution != M::ActionExecution::NOT_TRANSMITTED ||
        a.effectsPossible)
        return; // A write that may have left is never sent again.
    if (activeKind_ != L::StopKind::QUICK_STOP)
        return;
    if (controllerMoved(reservation_.target.nodeGeneration) && !recoveryUsed_)
        hold(now, policy_.deadlineUs);
    else if (policy_.bestEffortDeadlineUs)
        startBestEffort(now);
}
bool AxisSession::startBestEffort(uint64_t now) noexcept {
    M::Generation node = 0;
    uint32_t sessions = 0;
    if (!owner_.nodeEpochs(target_.channel.binding, node, sessions) || sessions != serverSessions_ ||
        now >= policy_.bestEffortDeadlineUs || !prepareHeld(now, policy_.bestEffortDeadlineUs))
        return false;
    serviceHeld(now);
    return true;
}
bool AxisSession::prepareHeld(uint64_t now, uint64_t deadline) noexcept {
    M::Generation node = 0;
    uint32_t sessions = 0;
    L::ReadTarget current = target_;
    if (owner_.nodeEpochs(target_.channel.binding, node, sessions))
        current.nodeGeneration = node;
    L::BestEffortStop candidate;
    if (operation_ == UINT32_MAX ||
        !L::prepareBestEffortStop(candidate, current, operation_ + 1, now, deadline,
                                  policy_.options.service)
             .isOk())
        return false;
    ++operation_;
    bestEffort_ = candidate;
    bestEffortRequest_ = stopRequest_;
    const unsigned slot = static_cast<unsigned>(activeKind_);
    if (stops_[slot].operation == stopRequest_)
        sequencedFallback_[slot] = true;
    path_ = StopPath::HELD;
    return true;
}
void AxisSession::hold(uint64_t now, uint64_t deadline) noexcept {
    recoveryUsed_ = true;
    path_ = StopPath::FINISHED;
    if (now < deadline)
        prepareHeld(now, deadline);
}
void AxisSession::endHeld(M::ActionOutcome reason, uint64_t now) noexcept {
    L::advanceBestEffortStop(bestEffort_, reason, now);
    path_ = StopPath::FINISHED;
}
void AxisSession::serviceHeld(uint64_t now) noexcept {
    if (now >= bestEffort_.deadlineUs) {
        endHeld(M::ActionOutcome::DEADLINE, now);
        return;
    }
    M::Generation node = 0;
    uint32_t sessions = 0;
    if (!owner_.nodeEpochs(target_.channel.binding, node, sessions) || sessions != serverSessions_) {
        endHeld(M::ActionOutcome::INVALIDATED, now); // A new server session needs new intent.
        return;
    }
    if (owner_.controllerEpoch() > epochLimit_) {
        endHeld(M::ActionOutcome::TRANSPORT_ERROR, now); // A second recovery ends it unsent.
        return;
    }
    // A controller event moves the node epoch, and this frame has not left yet.
    bestEffort_.target.nodeGeneration = node;
    L::PreparedAction work;
    if (!L::nextBestEffortStop(bestEffort_, bestEffort_.target, now, work).isOk() || !work.ready) {
        endHeld(M::ActionOutcome::INVALIDATED, now);
        return;
    }
    RequestId id;
    const BusAdmission admission = owner_.admitBestEffortStop(work.transfer, now, id);
    if (admission == BusAdmission::ACCEPTED) {
        urgent_ = id;
        urgentWork_ = work.transfer;
        dropControl();
        L::noteBestEffortAdmission(bestEffort_, now);
        path_ = StopPath::BEST_EFFORT;
    } else if (admission != BusAdmission::INHIBITED && admission != BusAdmission::RESULTS_FULL &&
               admission != BusAdmission::URGENT_FULL && admission != BusAdmission::ROUTE_BLOCKED &&
               admission != BusAdmission::NMT_BLOCKED &&
               admission != BusAdmission::NO_LISTENER) {
        // Temporary owner occupancy, inhibition or missing link proof leaves this accepted intent held.
        endHeld(M::ActionOutcome::INVALIDATED, now);
    }
}
void AxisSession::serviceBestEffort(uint64_t now) noexcept {
    const Completion* terminal = owner_.result(urgent_);
    if (!terminal)
        return;
    const C::SdoCompletion evidence = terminal->service;
    L::advanceBestEffortStop(bestEffort_, evidence, now);
    owner_.release(urgent_);
    urgent_ = RequestId();
    path_ = StopPath::FINISHED;
    if (!evidence.transmissionPossible && !recoveryUsed_ &&
        controllerMoved(bestEffort_.target.nodeGeneration)) {
        firstBestEffort_ = bestEffort_;
        hold(now, bestEffort_.deadlineUs);
    }
}
} // namespace MotorControlCANExample
