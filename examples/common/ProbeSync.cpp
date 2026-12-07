// SPDX-License-Identifier: MIT
#include "ProbeSync.h"

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;
namespace O = MotorControlCANOwner;

M::Status ProbeSync::request(uint64_t periodUs, uint32_t count, uint64_t nowUs) noexcept {
    if (retained_ || nowUs < owner_.lastTimeUs() || !owner_.syncArmed() || owner_.syncConflict() ||
        context_.options.generation == UINT32_MAX)
        return M::Status(M::Err::INVALID_CONFIG, 0, "explicit SYNC arm and free result required");
    C::SyncOptions options;
    options.generation = context_.options.generation + 1;
    options.periodUs = periodUs;
    options.originUs = nowUs;
    options.count = count;
    const M::Status status = C::prepareSync(options, nowUs, context_);
    if (!status)
        return status;
    retained_ = true;
    timing_ = ProbeSyncTiming();
    armGeneration_ = owner_.syncArmGeneration();
    return M::Ok();
}

namespace {
// Saturating bin count; the bins are fixed and their bounds documented in ProbeSyncTiming.
void count(uint32_t (&bins)[ProbeSyncTiming::LATENCY_BINS], unsigned bin) noexcept {
    if (bins[bin] != UINT32_MAX)
        ++bins[bin];
}
unsigned delayBin(uint64_t delayUs) noexcept {
    const uint64_t bounds[ProbeSyncTiming::LATENCY_BINS - 1] = {250, 500, 1000, 2000, 5000};
    unsigned bin = 0;
    while (bin < ProbeSyncTiming::LATENCY_BINS - 1 && delayUs >= bounds[bin])
        ++bin;
    return bin;
}
// Age against the period in percent; an age at or past the period is the last bin, the slot
// whose consumption came at or after its cutoff (its outcome is judged at the owner's time).
unsigned ageBin(uint64_t ageUs, uint64_t periodUs) noexcept {
    if (ageUs >= periodUs)
        return ProbeSyncTiming::LATENCY_BINS - 1;
    // ageUs < periodUs: ageUs * 100 cannot overflow unless periodUs exceeds UINT64_MAX / 100,
    // where the division first keeps the comparison exact enough for these bins.
    const uint64_t percent = periodUs > UINT64_MAX / 100 ? ageUs / (periodUs / 100)
                                                         : ageUs * 100 / periodUs;
    const uint64_t bounds[ProbeSyncTiming::LATENCY_BINS - 2] = {25, 50, 75, 90};
    unsigned bin = 0;
    while (bin < ProbeSyncTiming::LATENCY_BINS - 2 && percent >= bounds[bin])
        ++bin;
    return bin;
}
} // namespace

void ProbeSync::recordTiming(const O::SyncTerminal& terminal, uint64_t consumedUs) noexcept {
    ++timing_.terminals; // One terminal per uint32-bounded schedule slot.
    if (terminal.service.transmissionConfirmed)
        ++timing_.confirmed;
    if (!terminal.service.transmissionPossible)
        return;
    const uint64_t handoff = terminal.handoffUs;
    if (handoff < terminal.work.dueUs || terminal.completedUs < handoff ||
        consumedUs < terminal.completedUs ||
        (timing_.handoffs && handoff < timing_.lastHandoffUs)) {
        timing_.invalid = true;
        return;
    }
    if (!timing_.handoffs)
        timing_.firstHandoffUs = handoff;
    else {
        const uint64_t gap = handoff - timing_.lastHandoffUs;
        if (timing_.handoffs == 1 || gap < timing_.minHandoffGapUs)
            timing_.minHandoffGapUs = gap;
        if (gap > timing_.maxHandoffGapUs)
            timing_.maxHandoffGapUs = gap;
    }
    ++timing_.handoffs;
    timing_.lastHandoffUs = handoff;
    const uint64_t late = handoff - terminal.work.dueUs;
    const uint64_t delay = terminal.completedUs - handoff;
    if (late > timing_.maxLatenessUs)
        timing_.maxLatenessUs = late;
    if (delay > timing_.maxReportDelayUs)
        timing_.maxReportDelayUs = delay;
    const uint64_t consume = consumedUs - terminal.completedUs;
    const uint64_t age = consumedUs - terminal.work.dueUs;
    if (consume > timing_.maxConsumeDelayUs)
        timing_.maxConsumeDelayUs = consume;
    if (age > timing_.maxSlotAgeUs)
        timing_.maxSlotAgeUs = age;
    count(timing_.consumeDelayBins, delayBin(consume));
    count(timing_.slotAgeBins, ageBin(age, context_.options.periodUs));
}

bool ProbeSync::active() const noexcept {
    return retained_ && (context_.state == C::SyncState::ACTIVE ||
                         context_.state == C::SyncState::WAITING_TX || pending_.owner);
}

M::Status ProbeSync::service(uint64_t nowUs) noexcept {
    if (!retained_)
        return M::Ok();
    if (nowUs < owner_.lastTimeUs() || nowUs < context_.lastNowUs)
        return M::Status(M::Err::INVALID_CONFIG, 0, "SYNC service time precedes owner or schedule");
    if (pending_.owner) {
        if (completionConsumed_) {
            if (owner_.releaseSync(pending_)) {
                pending_ = O::SyncRequestId();
                completionConsumed_ = false;
            }
            return M::Ok();
        }
        if (const O::SyncTerminal* terminal = owner_.syncResult(pending_)) {
            const M::Status status = C::advanceSync(context_, terminal->service, nowUs);
            if (!status)
                return status;
            recordTiming(*terminal, nowUs);
            completionConsumed_ = true;
            if (owner_.releaseSync(pending_)) {
                pending_ = O::SyncRequestId();
                completionConsumed_ = false;
            }
            return M::Ok();
        }
    }
    // Consume an already final owner report before a later lifecycle change can
    // replace success with cancellation. This path never admits the next slot.
    if ((context_.state == C::SyncState::ACTIVE || context_.state == C::SyncState::WAITING_TX) &&
        (!owner_.syncArmed() || owner_.syncArmGeneration() != armGeneration_)) {
        auto reason = owner_.syncArmed() ? C::SyncOutcome::INVALIDATED
                                         : owner_.syncDisarmOutcome();
        // A different direct owner request may have failed between our slots.
        // Its transport result is not evidence about a frame of this schedule.
        if (reason != C::SyncOutcome::BUS_OFF && reason != C::SyncOutcome::PRODUCER_CONFLICT &&
            reason != C::SyncOutcome::CANCELLED && reason != C::SyncOutcome::INVALIDATED)
            reason = C::SyncOutcome::INVALIDATED;
        const M::Status status = C::advanceSync(context_, reason, nowUs);
        if (!status)
            return status;
    }
    if (pending_.owner) {
        C::SyncWork unused;
        const M::Status status = C::nextSync(context_, nowUs, unused);
        if (!status)
            return status;
        if (context_.state == C::SyncState::FAILED)
            owner_.cancelSync(pending_, nowUs);
        return M::Ok();
    }
    C::SyncWork work;
    const M::Status status = C::nextSync(context_, nowUs, work);
    if (!status || !work.available)
        return status;
    if (owner_.admitSync(work, nowUs, pending_) != O::BusAdmission::ACCEPTED) {
        C::SyncCompletion refusal;
        refusal.generation = work.generation;
        refusal.slot = work.slot;
        refusal.outcome = owner_.syncConflict() ? C::SyncOutcome::PRODUCER_CONFLICT
                                               : C::SyncOutcome::REFUSED;
        return C::advanceSync(context_, refusal, nowUs);
    }
    return M::Ok();
}

bool ProbeSync::cancel(uint64_t nowUs) noexcept {
    if (!active() || nowUs < owner_.lastTimeUs() || nowUs < context_.lastNowUs)
        return false;
    if (pending_.owner && owner_.syncResult(pending_) && !service(nowUs))
        return false;
    if ((context_.state != C::SyncState::ACTIVE && context_.state != C::SyncState::WAITING_TX) ||
        !C::cancelSync(context_, nowUs))
        return false;
    if (pending_.owner)
        owner_.cancelSync(pending_, nowUs);
    return true;
}

bool ProbeSync::release() noexcept {
    if (!retained_ || active() || context_.awaitingCompletion)
        return false;
    retained_ = false;
    return true;
}
} // namespace MotorControlCANExample
