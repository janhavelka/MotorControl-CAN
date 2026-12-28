// SPDX-License-Identifier: MIT
#include "Application.h"

namespace TwoAxisExample {
namespace {
constexpr uint64_t evidenceAgeUs = 1000000;

M::Status refused(const char* reason) {
    return M::Status(M::Err::INVALID_CONFIG, 0, reason);
}

constexpr unsigned block(L::StateBlock selected) {
    return 1u << static_cast<unsigned>(selected);
}
}

bool Application::refresh(unsigned slot, uint32_t id, const Fixture& proof, bool includeControl,
                          uint64_t deadline, uint64_t now) {
    Axis* a = axis(slot);
    Axis* peer = axis(slot == 0 ? 1 : 0);
    if (!a || !commandTime(now) || id <= lastRequest_ || deadline <= now ||
        a->ordinary.request || a->stopping.request || a->snapshot.request || !current(*a))
        return false;
    // Refused or partial acquisitions cannot expose a previous motion snapshot.
    a->fresh = false;
    if (!proof.specimen || proof.specimen == peer->fixture.specimen ||
        (a->fixture.specimen && proof.specimen != a->fixture.specimen) ||
        proof.inspection <= a->latestInspection || proof.boot != a->target.nodeGeneration ||
        proof.expiresUs <= now || !M::sameBinding(proof.binding, a->target.channel.binding))
        return false;
    a->fixture = proof;
    a->latestInspection = proof.inspection;
    a->snapshot = RefreshResult();
    a->snapshot.request = lastRequest_ = id;
    a->snapshot.target = a->target;
    a->phase = ReadPhase::IDENTITY;
    a->includeControl = includeControl;
    a->loopKnown = false;
    a->readDeadline = deadline;
    if (!prepareRead(*a, now))
        finishRead(*a, refused("identity preparation"), M::ReadOutcome::CANCELLED);
    return true;
}

bool Application::takeRefresh(unsigned slot, uint32_t id, RefreshResult& output) {
    Axis* a = axis(slot);
    if (!a || !id || a->snapshot.request != id || !a->snapshot.complete)
        return false;
    output = a->snapshot;
    a->snapshot = RefreshResult();
    return true;
}

L::ReadContext& Application::reading(Axis& a) {
    switch (a.phase) {
    case ReadPhase::ASSIGNMENTS: return a.assignments.read;
    case ReadPhase::LIMITS: return a.softLimits.read;
    case ReadPhase::STATE: return a.state;
    case ReadPhase::DRIVER: return a.driver.read;
    case ReadPhase::CONTROL: return a.control.read;
    default: return a.identityRead;
    }
}

bool Application::prepareRead(Axis& a, uint64_t now) {
    const uint32_t op = a.native.beginOperation(a.readDeadline, now);
    if (!op)
        return false;
    L::ReadOptions options = a.reads;
    const auto& t = a.target;
    const auto end = a.readDeadline;
    switch (a.phase) {
    case ReadPhase::IDENTITY:
        if (a.fixture.observedWidths)
            options.identityWidths = L::IdentityWidths::MEASURED_U8;
        return bool(L::prepareIdentity(a.identityRead, t, op, now, end, options));
    case ReadPhase::ASSIGNMENTS:
        return bool(L::prepareDriverRead(a.assignments, t, op, now, end, options,
                                         L::DriverGroup::IO_INPUT_CONFIGURATION));
    case ReadPhase::LIMITS:
        if (a.fixture.observedWidths)
            options.countWidths = L::CountWidths::MEASURED_U16;
        return bool(L::prepareDriverRead(a.softLimits, t, op, now, end, options,
                                         L::DriverGroup::SOFT_LIMITS));
    case ReadPhase::STATE:
        return bool(L::prepareState(a.state, t, op, now, end, options,
                                     block(L::StateBlock::ERRORS) | block(L::StateBlock::MONITORS) |
                                     block(L::StateBlock::STATUS) | block(L::StateBlock::FEEDBACK) |
                                     block(L::StateBlock::INPUTS)));
    case ReadPhase::DRIVER:
        return bool(L::prepareDriverRead(a.driver, t, op, now, end, options, L::DriverGroup::DRIVER));
    case ReadPhase::CONTROL:
        return bool(L::prepareDriverRead(a.control, t, op, now, end, options, L::DriverGroup::CONTROL));
    default:
        return false;
    }
}

void Application::serviceRead(Axis& a, uint64_t now) {
    if (a.phase == ReadPhase::NONE)
        return;
    auto& read = reading(a);
    if (a.readPending) {
        C::SdoCompletion completion;
        if (!a.native.settle(completion))
            return;
        a.readPending = false;
        const auto status = L::advanceRead(read, completion, now);
        if (!status || read.state == M::ReadState::FAILED) {
            a.snapshot.abortCode = completion.abortCode;
            a.snapshot.uncertain = read.uncertain || completion.effectUncertain;
            finishRead(a, status ? read.status : status, read.outcome);
            return;
        }
    }
    if (!current(a) || now >= a.fixture.expiresUs || now >= a.readDeadline) {
        finishRead(a, refused("refresh route or deadline changed"), M::ReadOutcome::INVALIDATED);
        return;
    }
    if (read.state == M::ReadState::SUCCEEDED) {
        if (a.phase == ReadPhase::IDENTITY) {
            L::IdentityCheck comparison;
            if (!L::getIdentity(a.identityRead, a.target, now, evidenceAgeUs, a.identity) ||
                !L::checkIdentity(comparison, a.identity, a.target, a.fixture.expected,
                                  L::IdentityBasis::MEASURED, now) ||
                !comparison.expectedMatch || comparison.firmwareUnqualified ||
                (a.fixture.observedWidths && !L::checkIdentity(
                    comparison, a.identity, a.target, L::measuredIdentity(), L::IdentityBasis::MEASURED, now)) ||
                (a.fixture.observedWidths && (!comparison.expectedMatch || comparison.firmwareUnqualified))) {
                finishRead(a, refused("identity differs from independently inspected specimen"),
                           M::ReadOutcome::INVALIDATED);
                return;
            }
        }
        if (a.phase == ReadPhase::CONTROL || (a.phase == ReadPhase::DRIVER && !a.includeControl)) {
            a.fresh = publish(a, now);
            finishRead(a, a.fresh ? M::Ok() : refused("incomplete motion snapshot"),
                       a.fresh ? M::ReadOutcome::SUCCESS : M::ReadOutcome::INVALIDATED);
            return;
        }
        a.phase = static_cast<ReadPhase>(static_cast<unsigned>(a.phase) + 1);
        if (!prepareRead(a, now))
            finishRead(a, refused("refresh group preparation"), M::ReadOutcome::CANCELLED);
        return;
    }
    L::PreparedRead work;
    if (!L::nextRead(read, now, work) || !work.ready) {
        finishRead(a, refused("refresh field preparation"), M::ReadOutcome::CANCELLED);
        return;
    }
    const auto& t = work.transfer;
    if (t.readEffect == C::SdoReadEffect::UNQUALIFIED) {
        const uint32_t review = board_.consumeReadReview
            ? board_.consumeReadReview(board_.context, a.snapshot.request, a.fixture, t, now)
            : 0;
        if (!services_.authorizeUploadExperiment(a.slot, t, a.target.nodeGeneration, review, now)) {
            finishRead(a, M::Status(M::Err::UNSUPPORTED, int32_t(M::ReadError::READ_EFFECT),
                                    "exact one-use upload review required"), M::ReadOutcome::CANCELLED);
            return;
        }
    }
    a.readPending = a.native.admitPrepared(t, now) == O::BusAdmission::ACCEPTED;
    if (!a.readPending) {
        services_.clearUploadExperiment(a.slot);
        finishRead(a, refused("refresh upload admission"), M::ReadOutcome::CANCELLED);
    }
}

bool Application::publish(Axis& a, uint64_t now) {
    L::DriverObservation limits;
    L::DriverObservation driver;
    if (!L::getIdentity(a.identityRead, a.target, now, evidenceAgeUs, a.identity) ||
        !L::getDriveInputFacts(a.assignments, a.state, a.target, a.fixture.wiring, now,
                               evidenceAgeUs, a.driveInputs) ||
        !L::getDriver(a.softLimits, a.target, now, evidenceAgeUs, limits) ||
        !L::getDriver(a.driver, a.target, now, evidenceAgeUs, driver))
        return false;
    a.loopKnown = a.includeControl && L::getControl(a.control, a.target, now, evidenceAgeUs, a.loop);
    return !a.includeControl || a.loopKnown;
}

void Application::finishRead(Axis& a, M::Status status, M::ReadOutcome outcome) {
    a.snapshot.status = status;
    a.snapshot.outcome = outcome;
    a.snapshot.complete = true;
    a.phase = ReadPhase::NONE;
}

bool Application::acknowledgeStandstill(unsigned slot, uint64_t now) {
    Axis* a = axis(slot);
    return a && commandTime(now) && current(*a) && a->fresh && now < a->fixture.expiresUs &&
           a->native.acknowledgeStandstill(a->state, evidenceAgeUs, now);
}
} // namespace TwoAxisExample
