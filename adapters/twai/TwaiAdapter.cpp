// SPDX-License-Identifier: MIT
#include "TwaiAdapter.h"

namespace MotorControlCANExample {
using MotorControlCANOwner::sameTransportTxId;
namespace {
uint32_t add(uint32_t a, uint32_t b) {
    return b > UINT32_MAX - a ? UINT32_MAX : a + b;
}
} // namespace
TwaiAdapter::TwaiAdapter(MotorControlCAN::CANOPEN::SdoClient& services, TwaiDriver driver) noexcept
    : services_(services), driver_(driver) {}
bool TwaiAdapter::start(const TwaiConfig& config, uint32_t epoch) noexcept {
    if (attempted_ || epoch == 0 || config.txPin < 0 || config.rxPin < 0 ||
        config.txPin == config.rxPin || !config.bitrate || config.samplePointPermill >= 1000 ||
        config.sdkTxQueueDepth != 1 || config.rxQueueDepth == 0 || config.rxQueueDepth > 16 ||
        !driver_.start || !driver_.stop || !driver_.submit || !driver_.events || !driver_.receive)
        return false;
    config_ = config;
    attempted_ = true;
    epoch_ = epoch;
    diagnostics_.installAttempts = add(diagnostics_.installAttempts, 1);
    initialized_ = driver_.start(driver_.context, config_, epoch_);
    if (!initialized_)
        diagnostics_.installFailures = add(diagnostics_.installFailures, 1);
    diagnostics_.inhibited = !initialized_;
    return initialized_;
}
bool TwaiAdapter::shutdown() noexcept {
    diagnostics_.inhibited = true;
    if (attempted_ && !driver_.stop(driver_.context))
        return false;
    for (auto& slot : slots_)
        slot = Slot();
    initialized_ = false;
    recovery_ = Recovery::IDLE;
    return true;
}
Transport TwaiAdapter::transport() noexcept {
    Transport result;
    result.context = this;
    result.receive = [](void* p, ReceivedFrame& frame) {
        auto& self = *static_cast<TwaiAdapter*>(p);
        return self.initialized_ && !self.diagnostics_.inhibited &&
               self.driver_.receive(self.driver_.context, frame, self.now_);
    };
    result.transmit = [](void* p, const MotorControlCAN::Frame& frame,
                         TransportTxId id, uint32_t epoch) {
        return static_cast<TwaiAdapter*>(p)->enqueue(frame, id, epoch);
    };
    result.takeTxReport = [](void* p, TxReport& report) {
        auto& self = *static_cast<TwaiAdapter*>(p);
        for (auto& slot : self.slots_)
            if (slot.state == State::REPORT) {
                report = slot.report;
                slot = Slot();
                return true;
            }
        return false;
    };
    result.retire = [](void* p, TransportTxId id, uint32_t epoch) {
        return static_cast<TwaiAdapter*>(p)->retire(id, epoch);
    };
    result.beginRecovery = [](void* p, uint32_t epoch) {
        return static_cast<TwaiAdapter*>(p)->beginRecovery(epoch);
    };
    result.pollRecovery = [](void* p, uint32_t epoch) {
        return static_cast<TwaiAdapter*>(p)->pollRecovery(epoch);
    };
    return result;
}
bool TwaiAdapter::enqueue(const MotorControlCAN::Frame& frame, TransportTxId id,
                          uint32_t epoch) noexcept {
    if (!initialized_ || diagnostics_.inhibited || epoch != epoch_ || serial_ == UINT32_MAX ||
        !MotorControlCAN::validateFrame(frame) ||
        (id.kind == TransportTxId::Kind::SYNC && !id.sync.owner) ||
        (id.kind == TransportTxId::Kind::RAW && !id.raw.owner) ||
        (id.kind == TransportTxId::Kind::RPDO && !id.rpdo.owner))
        return false;
    for (const auto& slot : slots_)
        if (slot.state != State::FREE && sameTransportTxId(slot.report.id, id))
            return false;
    const bool raw = id.kind == TransportTxId::Kind::RAW;
    const unsigned begin = raw ? unsigned(TX_CAPACITY) : 0;
    const unsigned end = raw ? TX_CAPACITY + RAW_TX_CAPACITY : unsigned(TX_CAPACITY);
    for (unsigned i = begin; i < end; ++i) {
        auto& slot = slots_[i];
        if (slot.state == State::FREE) {
            slot.frame = frame;
            slot.report.id = id;
            slot.report.controllerEpoch = epoch;
            slot.serial = ++serial_;
            slot.state = State::QUEUED;
            const uint8_t used = txDepth();
            if (used > diagnostics_.txHighWater)
                diagnostics_.txHighWater = used;
            // Queued here means no SDK contact yet: no possible effect or response clock.
            if (id.kind == TransportTxId::Kind::SYNC)
                const_cast<CanBusOwner*>(id.sync.owner)->holdSyncHandoff(id.sync);
            else if (id.kind == TransportTxId::Kind::RPDO)
                const_cast<CanBusOwner*>(id.rpdo.owner)->holdRpdoHandoff(id.rpdo);
            else if (id.kind == TransportTxId::Kind::RAW)
                const_cast<CanBusOwner*>(id.raw.owner)->holdRawHandoff(id.raw);
            else if (id.kind == TransportTxId::Kind::NMT)
                services_.holdNmtHandoff(id.nmt);
            else if (id.kind == TransportTxId::Kind::SDO)
                services_.holdHandoff(id.sdo);
            return true;
        }
    }
    diagnostics_.txFull = add(diagnostics_.txFull, 1);
    return false;
}
uint8_t TwaiAdapter::txDepth() const noexcept {
    uint8_t used = 0;
    for (const auto& slot : slots_)
        if (slot.state != State::FREE)
            ++used;
    return used;
}
bool TwaiAdapter::retire(TransportTxId id, uint32_t epoch) noexcept {
    for (auto& slot : slots_)
        if (slot.state != State::FREE && sameTransportTxId(slot.report.id, id) &&
            slot.report.controllerEpoch == epoch) {
            if (slot.state == State::ACTIVE)
                return false;
            slot = Slot();
        }
    return true;
}
bool TwaiAdapter::acceptTime(CanBusOwner& owner, uint64_t now) noexcept {
    if (haveTime_ && now < now_) {
        diagnostics_.inhibited = true;
        // Explicit owner calls can advance time between adapter turns. A clock
        // fault must invalidate at that authority, never a rejected older time.
        owner.reportController(MotorControlCAN::CANOPEN::ControllerState::RECOVERING,
                               owner.lastTimeUs());
        return false;
    }
    now_ = now;
    haveTime_ = true;
    return initialized_ && recovery_ == Recovery::IDLE;
}
void TwaiAdapter::pollEvents(CanBusOwner& owner, uint64_t now) noexcept {
    if (!acceptTime(owner, now))
        return;
    const TwaiEvents events = driver_.events(driver_.context);
    diagnostics_.rxDropped = add(diagnostics_.rxDropped, events.rxDropped);
    diagnostics_.busErrors = add(diagnostics_.busErrors, events.busErrors);
    diagnostics_.arbitrationLost = add(diagnostics_.arbitrationLost, events.arbitrationLost);
    diagnostics_.errorFlags |= events.errorFlags;
    if (events.rxDropped) {
        diagnostics_.inhibited = true;
        owner.receiveOverflow(now, events.rxDropped);
    }
    bool fault = events.fault;
    if (events.txDone) {
        Slot* active = nullptr;
        for (auto& slot : slots_)
            if (slot.state == State::ACTIVE)
                active = &slot;
        if (!active || active->serial != events.serial)
            fault = true;
        else {
            active->report.transmitted = events.transmitted;
            active->state = State::REPORT;
        }
    }
    if (events.busOff || fault) {
        diagnostics_.inhibited = true;
        owner.reportController(events.busOff
                                   ? MotorControlCAN::CANOPEN::ControllerState::BUS_OFF
                                   : MotorControlCAN::CANOPEN::ControllerState::RECOVERING,
                               now);
    }
}
void TwaiAdapter::promote(CanBusOwner& owner, uint64_t now) noexcept {
    if (!acceptTime(owner, now) || diagnostics_.inhibited)
        return;
    bool rawQueued = false;
    for (const auto& slot : slots_)
        rawQueued |= slot.state == State::QUEUED && slot.report.id.kind == TransportTxId::Kind::RAW;
    Slot* next = nullptr;
    unsigned nextRank = 0;
    for (auto& slot : slots_) {
        if (slot.state == State::ACTIVE)
            return;
        if (slot.state != State::QUEUED)
            continue;
        // A still-eligible SYNC waits behind urgent work. An expired/conflicted
        // request must instead reach the proved-unsent report path below.
        if (slot.report.id.kind == TransportTxId::Kind::SYNC &&
            owner.canTransmitSync(slot.report.id.sync, now) && !owner.syncTxPriorityReady())
            continue;
        if (slot.report.id.kind == TransportTxId::Kind::RPDO &&
            owner.canTransmitRpdo(slot.report.id.rpdo, now) && !owner.syncTxPriorityReady())
            continue; // The host RPDO waits behind urgent work, as SYNC does.
        const unsigned rank = rawQueued ? owner.rawQueuePriority(slot.report.id) : 0;
        if (!next || rank < nextRank || (rank == nextRank && slot.serial < next->serial)) {
            next = &slot;
            nextRank = rank;
        }
    }
    if (!next)
        return;
    const TransportTxId id = next->report.id;
    bool eligible = id.kind == TransportTxId::Kind::SYNC
        ? owner.canTransmitSync(id.sync, now)
        : id.kind == TransportTxId::Kind::RPDO
        ? owner.canTransmitRpdo(id.rpdo, now)
        : id.kind == TransportTxId::Kind::RAW
        ? owner.canTransmitRaw(id.raw, now)
        : id.kind == TransportTxId::Kind::NMT
        ? services_.canTransmitNmt(id.nmt, now)
        : id.kind == TransportTxId::Kind::SDO && services_.canTransmit(id.sdo, now);
    if (eligible && downloadInterlock_ && id.kind == TransportTxId::Kind::SDO) {
        const auto* work = services_.heldDownload(id.sdo);
        if (work) eligible = downloadInterlock_(interlockContext_, *work, now);
    }
    if (!eligible) {
        next->report.provedUnsent = true;
        next->state = State::REPORT;
        return;
    }
    // Mark active before submit: the SDK can interrupt with completion immediately.
    next->state = State::ACTIVE;
    const TwaiSubmit result = driver_.submit(driver_.context, next->frame, next->serial);
    if (result == TwaiSubmit::DEFERRED) {
        next->state = State::QUEUED;
        return;
    }
    if (result == TwaiSubmit::FAILED_UNSENT) {
        next->report.provedUnsent = true;
        next->state = State::REPORT;
        return;
    }
    if (id.kind == TransportTxId::Kind::SYNC)
        owner.noteSyncSubmitted(id.sync, now);
    else if (id.kind == TransportTxId::Kind::RPDO)
        owner.noteRpdoSubmitted(id.rpdo, now);
    else if (id.kind == TransportTxId::Kind::RAW)
        owner.noteRawSubmitted(id.raw, now);
    else if (id.kind == TransportTxId::Kind::NMT)
        services_.noteNmtSubmitted(id.nmt, now);
    else if (id.kind == TransportTxId::Kind::SDO)
        services_.noteSubmitted(id.sdo, now);
    if (result == TwaiSubmit::FAILED_UNCERTAIN)
        next->state = State::REPORT;
}
bool TwaiAdapter::readErrorCounters(uint64_t now, TwaiErrorCounters& output) noexcept {
    if (readKnown_ && now < lastRead_.readUs)
        return false;
    TwaiErrorCounters value;
    value.readUs = now;
    TwaiControllerStatus status;
    value.statusKnown = driver_.status && driver_.status(driver_.context, status);
    if (value.statusKnown) {
        value.state = status.state;
        value.transmitErrors = status.transmitErrors;
        value.receiveErrors = status.receiveErrors;
    }
    value.busErrors = diagnostics_.busErrors;
    value.arbitrationLost = diagnostics_.arbitrationLost;
    if (readKnown_) {
        value.previousKnown = true;
        value.previousReadUs = lastRead_.readUs;
        // Both are saturating lifetime counts, so neither decreases between reads.
        value.busErrorsDelta = value.busErrors - lastRead_.busErrors;
        value.arbitrationLostDelta = value.arbitrationLost - lastRead_.arbitrationLost;
        value.statusDeltaKnown = value.statusKnown && lastRead_.statusKnown;
        if (value.statusDeltaKnown) {
            value.previousState = lastRead_.state;
            value.transmitErrorsDelta =
                int32_t(value.transmitErrors) - int32_t(lastRead_.transmitErrors);
            value.receiveErrorsDelta = int32_t(value.receiveErrors) - int32_t(lastRead_.receiveErrors);
        }
    }
    lastRead_ = value;
    readKnown_ = true;
    output = value;
    return true;
}
bool TwaiAdapter::selectRecoveryBitrate(uint32_t bitrate) noexcept {
    if (!attempted_ || !bitrate || recovery_ != Recovery::IDLE)
        return false;
    config_.bitrate = bitrate; // Used by the next recovery's driver start only.
    return true;
}
bool TwaiAdapter::beginRecovery(uint32_t epoch) noexcept {
    if (!attempted_ || epoch <= epoch_)
        return false;
    diagnostics_.inhibited = true;
    recoveryEpoch_ = epoch;
    recovery_ = Recovery::STOP;
    return true;
}
RecoveryProgress TwaiAdapter::pollRecovery(uint32_t epoch) noexcept {
    if (epoch != recoveryEpoch_)
        return RecoveryProgress::FAILED;
    if (recovery_ == Recovery::STOP) {
        if (!driver_.stop(driver_.context)) {
            recovery_ = Recovery::FAILED;
            return RecoveryProgress::FAILED;
        }
        initialized_ = false;
        for (auto& slot : slots_)
            slot = Slot();
        recovery_ = Recovery::START;
        return RecoveryProgress::PENDING;
    }
    if (recovery_ == Recovery::START) {
        diagnostics_.installAttempts = add(diagnostics_.installAttempts, 1);
        if (!driver_.start(driver_.context, config_, epoch)) {
            diagnostics_.installFailures = add(diagnostics_.installFailures, 1);
            recovery_ = Recovery::FAILED;
            return RecoveryProgress::FAILED;
        }
        epoch_ = epoch;
        initialized_ = true;
        diagnostics_.inhibited = false;
        recovery_ = Recovery::IDLE;
        return RecoveryProgress::RETIRED;
    }
    return RecoveryProgress::FAILED;
}
} // namespace MotorControlCANExample
