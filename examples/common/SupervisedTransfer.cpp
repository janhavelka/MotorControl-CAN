// SPDX-License-Identifier: MIT
#include "SupervisedTransfer.h"
#include "ProbeApp.h"
#include <algorithm>

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
namespace O = MotorControlCANOwner;
namespace {
uint64_t cutoff(uint64_t start, uint64_t delay, uint64_t deadline) {
    return start >= deadline || delay >= deadline - start ? deadline : start + delay;
}
void capture(TransferAttempt& a, const O::Completion& end) {
    a.id = end.id;
    a.completedUs = end.service.completedUs;
    a.settled = true;
    a.index = end.service.transfer.index;
    a.subindex = end.service.transfer.subindex;
    a.effect = end.service.transfer.readEffect;
    a.outcome = end.service.outcome;
    a.evidence = end.evidence;
    a.possible = end.service.effectPossible;
    a.uncertain = end.service.effectUncertain;
    a.transmissionPossible = end.service.transmissionPossible;
    a.acceptedCorrelation = end.acceptedCorrelation;
    a.abortKnown = end.service.abortValid;
    a.abortCode = end.service.abortCode;
}
}
bool SupervisedTransfer::begin(NodeSupervisor& supervisor, unsigned slot, M::RetryClass kind,
                               uint64_t deadline, uint64_t now) noexcept {
    const NodePolicy* p = supervisor.policy(slot);
    if (busy() || !p || deadline <= now || !supervisor.beginManaged(slot,now)) return false;
    active_ = true;
    answered_ = answerError_ = missed_ = withdrawn_ = false;
    supervisor_ = &supervisor;
    slot_ = slot;
    report_ = TransferReport();
    report_.deadlineUs = deadline;
    report_.retryClass = kind;
    permissions_ = nullptr;
    permissionCount_ = 0;
    backoffUs_ = p->retryBackoffUs;
    limit_ = kind == M::RetryClass::REPEATABLE_READ ? p->readRetries :
             kind == M::RetryClass::IDEMPOTENT_SETTING ? p->writeRetries : 0;
    repeats_ = 0;
    return true;
}
bool SupervisedTransfer::beginRead(NodeSupervisor& supervisor, unsigned slot, const M::LICHUAN_C::ReadContext& read,
                                  const M::LICHUAN_C::RepeatPermission* permissions, size_t count, uint64_t now) noexcept {
    M::RetryClass kind;
    if (!M::LICHUAN_C::classifyRead(read,permissions,count,kind) ||
        !begin(supervisor,slot,kind,read.deadlineUs,now)) return false;
    permissions_ = permissions;
    permissionCount_ = count;
    report_.permitted = kind == M::RetryClass::REPEATABLE_READ && read.retryClass != kind;
    return true;
}
void SupervisedTransfer::admitted(O::RequestId id, const C::SdoTransfer& work) noexcept {
    if (!active_ || report_.count || !id.owner || work.deadlineUs != report_.deadlineUs) return;
    report_.count = 1;
    auto& a = report_.attempts[0];
    a.id = id;
    a.index = work.index;
    a.subindex = work.subindex;
    a.effect = work.readEffect;
}
bool SupervisedTransfer::follow(CanBusOwner& owner, O::RequestId& pending, O::SequenceId& sequence,
                                uint64_t now, bool withdrawn, AxisSession* session) noexcept {
    const O::Completion* end = owner.result(pending);
    if (!active_ || !end || !owner.canRelease(pending)) return false;
    const auto& work = end->service.transfer;
    // A scheduled probe intentionally has no repeat. Its native result is still presence evidence.
    withdrawn_ |= withdrawn && !report_.probe;
    if (end->reviewedSetting && report_.retryClass == M::RetryClass::IDEMPOTENT_SETTING && work.direction == C::SdoDirection::DOWNLOAD &&
        work.size && work.size <= 4) {
        expectedValue_ = 0;
        for (unsigned i = 0; i < work.size; ++i) expectedValue_ |= uint32_t(work.data[i]) << (8*i);
        settingReadback_ = work;
        settingSequence_ = sequence;
        settingController_ = owner.controllerEpoch();
        settingEpoch_ = end->service.nodeGeneration;
        readbackPending_ = limit_ && !withdrawn && end->service.effectUncertain &&
                           end->service.transmissionPossible && work.step != UINT32_MAX;
    } else if (report_.retryClass == M::RetryClass::IDEMPOTENT_SETTING &&
               work.direction == C::SdoDirection::UPLOAD && work.index == settingReadback_.index &&
               work.subindex == settingReadback_.subindex && end->service.outcome == C::SdoOutcome::SUCCESS &&
               work.size == settingReadback_.size && end->service.size == work.size && work.size <= 4) {
        uint32_t value = 0;
        for (unsigned i = 0; i < work.size; ++i) value |= uint32_t(end->service.data[i]) << (8*i);
        readback(value,expectedValue_);
    }
    answered_ |= end->evidence == O::EvidenceClass::ANSWERED;
    answerError_ |= end->evidence == O::EvidenceClass::ANSWERED_WITH_ERROR;
    missed_ |= end->evidence == O::EvidenceClass::NO_ANSWER;
    if (!report_.count || (!repeats_ && report_.retryClass == M::RetryClass::REPEATABLE_READ &&
        report_.attempts[0].outcome == C::SdoOutcome::SUCCESS && end->service.outcome != C::SdoOutcome::SUCCESS)) {
        report_.count = 1;
        capture(report_.attempts[0], *end);
    } else if (report_.attempts[repeats_].id.generation == pending.generation)
        capture(report_.attempts[repeats_], *end);
    const M::LICHUAN_C::RepeatPermission* permission = nullptr;
    for (size_t i = 0; i < permissionCount_; ++i)
        if (permissions_[i].index == work.index && permissions_[i].subindex == work.subindex && permissions_[i].record)
            permission = &permissions_[i];
    const bool read = work.direction == C::SdoDirection::UPLOAD && report_.retryClass == M::RetryClass::REPEATABLE_READ &&
        (C::repeatableReadEffect(work.readEffect) || permission) &&
        (end->evidence == O::EvidenceClass::NO_ANSWER || (end->evidence == O::EvidenceClass::ANSWERED_WITH_ERROR &&
         (end->service.outcome == C::SdoOutcome::CLIENT_ABORT || end->service.outcome == C::SdoOutcome::TIMEOUT)));
    const bool write = end->reviewedSetting && work.direction == C::SdoDirection::DOWNLOAD && report_.retryClass == M::RetryClass::IDEMPOTENT_SETTING &&
        end->service.outcome == C::SdoOutcome::TIMEOUT && !end->service.transmissionPossible &&
        !end->service.transmissionConfirmed && !end->controllerAccepted;
    if (withdrawn || !limit_ || (!read && !write) || work.deadlineUs != report_.deadlineUs) return false;
    if (now >= work.deadlineUs || repeats_ >= limit_) {
        report_.exhausted = true;
        return false;
    }
    if (now < cutoff(end->service.completedUs, uint64_t(backoffUs_) << repeats_, work.deadlineUs)) return true;
    O::RequestId next;
    O::SequenceId nextSequence;
    O::ReadRepeatPermission decision;
    if (permission) {
        decision.index = permission->index;
        decision.subindex = permission->subindex;
        decision.record = permission->record;
    }
    const auto admission = session ? session->repeatPreparedSetting(pending,now,nextSequence,next) :
                                     owner.admitRepeat(pending,report_.retryClass,permission ? &decision : nullptr,now,nextSequence,next);
    if (admission == O::BusAdmission::ROUTE_BLOCKED || admission == O::BusAdmission::RESULTS_FULL) return true;
    if (admission != O::BusAdmission::ACCEPTED) return false;
    ++repeats_;
    report_.count = repeats_ + 1;
    TransferAttempt& a = report_.attempts[repeats_];
    a.id = next;
    a.repeatOf = pending;
    a.index = work.index;
    a.subindex = work.subindex;
    a.effect = work.readEffect;
    supervisor_->repeated(slot_, now);
    owner.release(pending);
    pending = next;
    sequence = nextSequence;
    return true;
}
void SupervisedTransfer::finish(M::Status error, uint64_t now, bool localEnd) noexcept {
    if (!active_) return;
    const auto evidence = localEnd || withdrawn_ ? O::EvidenceClass::LOCAL_END : answered_ || answerError_ ?
        (error.isOk() && answered_ ? O::EvidenceClass::ANSWERED : O::EvidenceClass::ANSWERED_WITH_ERROR) :
        missed_ ? O::EvidenceClass::NO_ANSWER : O::EvidenceClass::LOCAL_END;
    supervisor_->endManaged(slot_,evidence,error,now);
    active_ = false;
}
void SupervisedTransfer::readback(uint32_t value, uint32_t expected) noexcept {
    report_.readbackKnown = true;
    report_.readbackRaw = value;
    report_.readbackMatched = value == expected;
}
void SupervisedTransfer::serviceReadback(CanBusOwner& owner, C::SdoClient& services, unsigned slot,
                                         uint64_t now, bool stop) noexcept {
    if (report_.readbackId.owner) {
        const auto* end = owner.result(report_.readbackId);
        if (!end) return;
        if (end->service.outcome == C::SdoOutcome::SUCCESS && end->service.size == settingReadback_.size) {
            uint32_t value = 0;
            for (unsigned i = 0; i < end->service.size; ++i) value |= uint32_t(end->service.data[i]) << (8*i);
            readback(value,expectedValue_);
        }
        owner.release(report_.readbackId);
        if (probeOwnsSequence_) owner.releaseSequence(probeSequence_);
        probeSequence_ = O::SequenceId();
        probeOwnsSequence_ = readbackPending_ = false;
        return;
    }
    const auto& previous = settingReadback_;
    if (now >= previous.deadlineUs || owner.controllerEpoch() != settingController_ ||
        !owner.matchesChannel(previous.channel,settingEpoch_)) {
        readbackPending_ = false;
        return;
    }
    if (active_ || stop || services.unresolved(uint8_t(slot)) || !owner.localTxRetired(uint8_t(slot))) return;
    O::SequenceId sequence = settingSequence_;
    const auto* live = owner.sequence(sequence);
    if (live && live->operation != previous.operation) { readbackPending_ = false; return; }
    if (!live) {
        if (!owner.beginSequence(previous.channel.binding,1,now,sequence)) return;
        if (!owner.beginOperation(sequence,previous.operation,previous.deadlineUs,now)) {
            owner.releaseSequence(sequence);
            readbackPending_ = false;
            return;
        }
    }
    O::BusRequest work;
    work.sequence = sequence;
    work.transfer = previous;
    work.transfer.direction = C::SdoDirection::UPLOAD;
    work.transfer.readEffect = C::SdoReadEffect::UNQUALIFIED;
    work.transfer.requireUploadReview = true;
    ++work.transfer.step;
    // The W operation selected this exact scalar for confirmation. Its one-use read grant
    // still goes through the adapter's real object, route, epoch and permission checks.
    uint32_t authorization = 0, operation = 0;
    services.lastExperiment(uint8_t(slot),authorization,operation);
    const bool ready = authorization != UINT32_MAX &&
        services.authorizeUploadExperiment(uint8_t(slot),work.transfer,settingEpoch_,authorization+1,now);
    if (ready && owner.admit(work,now,report_.readbackId) == O::BusAdmission::ACCEPTED) {
        probeSequence_ = sequence;
        probeOwnsSequence_ = !live;
    } else {
        if (ready) services.clearUploadExperiment(uint8_t(slot));
        if (!live) owner.releaseSequence(sequence);
        readbackPending_ = false;
    }
}
void SupervisedTransfer::serviceProbe(CanBusOwner& owner, C::SdoClient& services, NodeSupervisor& supervisor,
                                      unsigned slot, uint64_t now, bool stop) noexcept {
    if (readbackPending_) {
        const auto* node = supervisor.status(slot);
        const auto* policy = supervisor.policy(slot);
        if (!report_.readbackId.owner && (!node || !policy || !policy->enabled ||
            node->monitorOnly || node->presence == Presence::DISABLED || node->presence == Presence::OFFLINE)) {
            report_.readbackUnavailable = true;
            readbackPending_ = false;
        } else {
            serviceReadback(owner,services,slot,now,stop || (node && node->notObserved));
            return;
        }
    }
    if (probeId_.owner) {
        const auto* end = owner.result(probeId_);
        if (!end) return;
        follow(owner,probeId_,probeSequence_,now,true);
        const bool ok = end->service.outcome == C::SdoOutcome::SUCCESS;
        owner.release(probeId_);
        probeId_ = O::RequestId();
        if (probeOwnsSequence_) owner.releaseSequence(probeSequence_);
        probeOwnsSequence_ = false;
        probeSequence_ = O::SequenceId();
        finish(ok ? M::Ok() : M::Status(M::Err::PROTOCOL_ERROR,0,"presence probe failed"),now);
        return;
    }
    if (active_ || stop || !supervisor.probeDue(slot,now) || slot >= C::SdoClient::CHANNELS) return;
    const auto* route = services.channel(uint8_t(slot));
    const auto* p = supervisor.policy(slot);
    if (!route || !p || probeSerial_ == UINT32_MAX) return;
    supervisor.probeAttempted(slot,now);
    C::SdoTransfer t;
    t.channel = *route;
    t.operation = t.request = ++probeSerial_;
    t.step = 1;
    t.responseTimeoutUs = p->responseTimeoutUs;
    t.deadlineUs = cutoff(now,M::serviceBudgetUs(p->responseTimeoutUs),UINT64_MAX);
    t.readEffect = C::SdoReadEffect::ACCEPTED_UNQUALIFIED;
    t.index = 0x1000;
    t.size = 4;
    t.allowSegmentedUpload = false;
    const bool marker = services.unresolved(uint8_t(slot));
    if (marker) {
        O::SdoReuse reuse;
        if (!owner.sdoReuse(route->binding,reuse) || reuse.policy != O::SdoReusePolicy::ACCEPTED_RISK_WITH_MARKER) return;
        C::SdoDrainPremises premises;
        premises.soleClient = premises.orderedServer = true;
        for (unsigned i = 0; i < reuse.markerCount; ++i) {
            t.index = reuse.markers[i].index;
            t.subindex = reuse.markers[i].subindex;
            t.size = reuse.markers[i].size;
            // The generic Lichuan presence probe has a reviewed, 4-byte DEC-1 identity
            // contract. A custom fault/history marker requires its own access decision.
            if (t.size != 4 || !((t.index == 0x1000 && !t.subindex) ||
                (t.index == 0x1018 && t.subindex >= 1 && t.subindex <= 3))) continue;
            if (services.checkDrain(uint8_t(slot),t,premises,now)) {
                owner.admitDrainMarker(t,now,probeId_);
                break;
            }
        }
    } else {
        const auto* session = app_ ? app_->axis(route->binding) : nullptr;
        if (session) {
            if (session->busy() || (app_->readContext().state == M::ReadState::ACTIVE &&
                M::sameBinding(app_->readContext().target.channel.binding,route->binding))) return;
            probeSequence_ = session->sequence();
            const auto* live = owner.sequence(probeSequence_);
            if (!live || live->operation == UINT32_MAX) { probeSequence_ = O::SequenceId(); return; }
            t.operation = t.request = std::max(t.operation,live->operation + 1);
        } else {
            if (!owner.beginSequence(route->binding,1,now,probeSequence_)) return;
            probeOwnsSequence_ = true;
        }
        O::BusRequest work;
        work.sequence = probeSequence_;
        work.transfer = t;
        if (!owner.beginOperation(probeSequence_,t.operation,t.deadlineUs,now) ||
            owner.admit(work,now,probeId_) != O::BusAdmission::ACCEPTED) {
            if (probeOwnsSequence_) owner.releaseSequence(probeSequence_);
            probeOwnsSequence_ = false;
            probeSequence_ = O::SequenceId();
        }
    }
    if (probeId_.owner && begin(supervisor,slot,M::RetryClass::REPEATABLE_READ,t.deadlineUs,now)) {
        admitted(probeId_,t);
        report_.probe = true;
        report_.marker = marker;
    }
}
} // namespace MotorControlCANExample
