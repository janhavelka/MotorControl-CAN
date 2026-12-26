// SPDX-License-Identifier: MIT
// Prompt 61 node setting: refusals, the 2203 baseline read, the one 2203 write and its readback, the two
// confirmation slots and the explicit restore of a recorded baseline. Literal host vectors only; no hardware
// claims.
#include "CanBusOwner.h"
#include <MotorControlCAN/profiles/lichuan_c/Communication.h>
#include <MotorControlCAN/profiles/lichuan_c/State.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace {
unsigned checks = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(x)) {                                                                                \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x);                           \
            std::abort();                                                                          \
        }                                                                                          \
    } while (false)
template <class T> struct Saved {
    unsigned char bytes[sizeof(T)];
    explicit Saved(const T& value) { std::memcpy(bytes, &value, sizeof value); }
    void unchanged(const T& value) const { CHECK(!std::memcmp(bytes, &value, sizeof value)); }
};
} // namespace
#include "support/OwnerRig.h"
namespace {
// One terminal for transfer t at time at: an upload returns raw in the transfer's width.
C::SdoCompletion terminal(const C::SdoTransfer& t, uint64_t at, uint32_t raw = 0,
                          C::SdoOutcome result = C::SdoOutcome::SUCCESS, M::Generation node = 11) {
    C::SdoCompletion e;
    e.transfer = t;
    e.nodeGeneration = node;
    e.admittedUs = at;
    e.completedUs = at + 1;
    e.outcome = result;
    e.queued = e.transmissionPossible = e.transmissionConfirmed = e.effectPossible = true;
    e.protocolAcknowledged = result == C::SdoOutcome::SUCCESS;
    e.effectUncertain = !e.protocolAcknowledged;
    if (e.protocolAcknowledged && t.direction == C::SdoDirection::UPLOAD) {
        e.size = t.size;
        for (unsigned i = 0; i < 4; ++i)
            e.data[i] = uint8_t(raw >> (8 * i));
    }
    return e;
}
struct Fixture {
    L::AxisReservation reservation;
    L::NodeSettingReview review;
    L::NodeSettingRequest request;
    L::ReadOptions options;
    L::ReadContext state;
    L::NodeSettingContext context;
    M::Binding binding;
    uint64_t now = 100;
    explicit Fixture(uint16_t monitor = L::MONITOR_RELEASED, unsigned node = 1) {
        reservation.target.channel = OwnerRig::route(node);
        reservation.target.nodeGeneration = 11;
        reservation.model = L::SettingsModel::CL86_C;
        reservation.owner = 73;
        reservation.sequence = 1;
        reservation.generation = 3;
        binding = reservation.target.channel.binding;
        review.target = reservation.target;
        review.dipAttestationRecord = 5;
        review.dipState = 0; // DIP SW1-5 all OFF.
        review.routeBackRecord = 6;
        review.configured.words[0] = 1u << 1 | 1u << 2; // Nodes 1 and 2 on this interface.
        request.node = 5;
        options.responseTimeoutUs = 100;
        CHECK(L::prepareState(state, reservation.target, 1, now, 5000, options,
                              uint8_t(1u << unsigned(L::StateBlock::MONITORS) | 1u << unsigned(L::StateBlock::STATUS))));
        for (;;) {
            L::PreparedRead p;
            CHECK(L::nextRead(state, now, p));
            if (!p.ready)
                break;
            const uint32_t raw = p.transfer.index == 0x2100 ? monitor : p.transfer.index == 0x6061 ? 1u : 0x0250u;
            CHECK(L::advanceRead(state, terminal(p.transfer, now, raw), now + 2));
            now += 2;
        }
        CHECK(state.state == M::ReadState::SUCCEEDED);
    }
    M::Status prepare(uint64_t age = 10000) {
        return L::prepareNodeSetting(context, reservation, review, request, state, 9, now, now + 3000, options, age);
    }
    L::PreparedRead next(const M::Binding& b) {
        L::PreparedRead p;
        CHECK(L::nextNodeSetting(context, reservation, b, now, p));
        return p;
    }
    // The 2203 baseline upload on the original route, before any notice, with this value and outcome.
    C::SdoTransfer baseline(uint32_t raw = 0, C::SdoOutcome outcome = C::SdoOutcome::SUCCESS) {
        const L::PreparedRead p = next(binding);
        CHECK(p.ready && p.transfer.direction == C::SdoDirection::UPLOAD && p.transfer.step == 1 &&
              p.transfer.index == 0x2203 && p.transfer.requireUploadReview &&
              p.transfer.channel.clientToServerId == reservation.target.channel.clientToServerId &&
              M::sameBinding(p.transfer.channel.binding, reservation.target.channel.binding));
        CHECK(L::advanceNodeSetting(context, reservation, terminal(p.transfer, now, raw, outcome), now + 2));
        now += 2;
        return p.transfer;
    }
    // The download (after a baseline of 0 when still due), its notice and a terminal with this outcome.
    C::SdoTransfer write(C::SdoOutcome outcome = C::SdoOutcome::SUCCESS) {
        if (context.state == L::NodeSettingState::READING_BASELINE)
            baseline();
        const L::PreparedRead p = next(binding);
        CHECK(p.ready && p.transfer.direction == C::SdoDirection::DOWNLOAD && p.transfer.step == 2);
        CHECK(L::noteNodeSettingTransmission(context, reservation, binding, now));
        CHECK(L::advanceNodeSetting(context, reservation, terminal(p.transfer, now, 0, outcome), now + 2));
        now += 2;
        return p.transfer;
    }
    L::ReadTarget candidate(unsigned node, M::Generation generation = 12) const {
        L::ReadTarget t;
        t.channel = OwnerRig::route(node);
        t.channel.binding.bindingGeneration = 4; // The application's switched host route.
        t.nodeGeneration = generation;
        return t;
    }
    // One confirmation slot read to its terminal.
    void confirm(L::NodeSettingCandidate which, unsigned node, C::SdoOutcome outcome, uint32_t raw) {
        const L::ReadTarget t = candidate(node);
        CHECK(L::prepareNodeSettingConfirmation(context, t, which, now, now + 1000));
        const L::PreparedRead p = next(t.channel.binding);
        CHECK(p.ready && p.transfer.direction == C::SdoDirection::UPLOAD && p.transfer.index == 0x2203 &&
              p.transfer.step == 3u + context.confirmationsUsed && p.transfer.channel.clientToServerId == 0x600 + node);
        CHECK(L::advanceNodeSetting(context, reservation, terminal(p.transfer, now, raw, outcome, 12), now + 2));
        now += 2;
    }
};
void refusals() {
    // Each refusal leaves the context unchanged and prepares nothing.
    for (unsigned scenario = 0; scenario < 10; ++scenario) {
        Fixture f(scenario == 6 ? uint16_t(0) : scenario == 7 ? uint16_t(L::MONITOR_RELEASED | L::MONITOR_ALARM)
                                                              : uint16_t(L::MONITOR_RELEASED));
        uint64_t age = 10000;
        switch (scenario) {
        case 0: f.request.node = 0; break;    // Node zero.
        case 1: f.request.node = 128; break;  // Above 127.
        case 2: f.request.node = 1; break;    // The current node.
        case 3: f.request.node = 2; break;    // Configured on the interface.
        case 4: f.review.dipAttestationRecord = 0; break; // No DIP attestation.
        case 5: f.review.routeBackRecord = 0; break;      // No route back.
        case 6: break;                         // Enabled: 2100 does not report released.
        case 7: break;                         // An alarm.
        case 8: age = 5; break;                // A stale state read.
        default: f.reservation.target.nodeGeneration = 12; f.review.target = f.reservation.target; break; // Another boot.
        }
        const Saved<L::NodeSettingContext> saved(f.context);
        const M::Status s = f.prepare(age);
        CHECK(!s);
        CHECK(s.detail == int32_t(scenario <= 3 ? M::ReadError::VALUE
                                  : scenario <= 5 ? M::ReadError::ARGUMENT : M::ReadError::STATE));
        saved.unchanged(f.context);
    }
}
void writeReadbackAndConfirmation() {
    Fixture f;
    CHECK(f.prepare());
    L::NodeSettingResult result;
    CHECK(!L::getNodeSetting(f.context, result)); // Nothing terminal yet.
    // A confirmation before the terminal write is refused.
    CHECK(!L::prepareNodeSettingConfirmation(f.context, f.candidate(5), L::NodeSettingCandidate::REQUESTED, f.now,
                                             f.now + 1000));
    const M::Binding before = f.binding;
    // The baseline read comes first: no download notice before it, and it advances no epoch.
    M::Binding early = f.binding;
    CHECK(!L::noteNodeSettingTransmission(f.context, f.reservation, early, f.now));
    f.baseline(0); // Both bench drives read 2203 = 0.
    CHECK(f.context.state == L::NodeSettingState::WRITING && f.context.baseline.known && f.context.baseline.raw == 0 &&
          f.context.baselineEvidencePresent && !f.context.effectsPossible && M::sameBinding(f.binding, before));
    const C::SdoTransfer w = f.write();
    // The one download: 2B 03 22 00 05 00, 2203:00 = 5, on the original route.
    CHECK(w.index == 0x2203 && w.subindex == 0 && w.size == 2 && w.data[0] == 5 && w.data[1] == 0 &&
          w.channel.clientToServerId == 0x601 && M::sameBinding(w.channel.binding, before));
    CHECK(f.binding.configurationGeneration == before.configurationGeneration + 1);
    // Acknowledged on the old route: not activation, the stored value still unconfirmed.
    CHECK(f.context.state == L::NodeSettingState::READING_BACK && f.context.writeAcknowledged && f.context.uncertain);
    CHECK(f.context.activation == L::CommunicationRequirement::UNKNOWN);
    L::PreparedRead stale;
    CHECK(!L::nextNodeSetting(f.context, f.reservation, before, f.now, stale)); // The old epoch is withdrawn.
    const L::PreparedRead p = f.next(f.binding);
    CHECK(p.ready && p.transfer.direction == C::SdoDirection::UPLOAD && p.transfer.index == 0x2203 &&
          p.transfer.step == 3 && p.transfer.channel.clientToServerId == 0x601 &&
          M::sameBinding(p.transfer.channel.binding, f.binding) && p.transfer.requireUploadReview);
    CHECK(L::advanceNodeSetting(f.context, f.reservation, terminal(p.transfer, f.now, 5), f.now + 2));
    f.now += 2;
    CHECK(f.context.state == L::NodeSettingState::STORED && !f.context.uncertain && f.context.readbackRaw == 5);
    CHECK(!f.next(f.binding).ready); // Nothing more is yielded on its own.
    CHECK(L::getNodeSetting(f.context, result));
    CHECK(result.stored && result.writeAcknowledged && !result.answeredOnRequested && result.beforeNode == 1 &&
          result.requestedNode == 5 && result.activation == L::CommunicationRequirement::UNKNOWN &&
          result.persistence == L::CommunicationRequirement::UNKNOWN && !result.confirmationsUsed);
    // The baseline stays in the result with the drive and boot it was read on, and the attested DIP state.
    CHECK(!result.restore && result.dipState == 0 && result.baseline.known && result.baseline.raw == 0 &&
          result.baseline.requestedNode == 5 && result.baseline.target.nodeGeneration == 11 &&
          result.baseline.target.channel.clientToServerId == 0x601);
    // A confirmation reads only an exact candidate: not node 4, not node 5 on other identifiers.
    L::ReadTarget wrong = f.candidate(4);
    CHECK(!L::prepareNodeSettingConfirmation(f.context, wrong, L::NodeSettingCandidate::REQUESTED, f.now, f.now + 1000));
    wrong = f.candidate(5);
    wrong.channel.clientToServerId = 0x611;
    CHECK(!L::prepareNodeSettingConfirmation(f.context, wrong, L::NodeSettingCandidate::REQUESTED, f.now, f.now + 1000));
    CHECK(!L::prepareNodeSettingConfirmation(f.context, f.candidate(5), L::NodeSettingCandidate::REQUESTED, f.now,
                                             f.now + 10)); // No exchange fits its own deadline.
    CHECK(!f.context.confirmationsUsed);
    // Slot 1: the requested node answers; slot 2: the old node does not. No third slot.
    f.confirm(L::NodeSettingCandidate::REQUESTED, 5, C::SdoOutcome::SUCCESS, 5);
    CHECK(L::prepareNodeSettingConfirmation(f.context, f.candidate(1), L::NodeSettingCandidate::BEFORE, f.now,
                                            f.now + 1000));
    CHECK(!L::prepareNodeSettingConfirmation(f.context, f.candidate(1), L::NodeSettingCandidate::BEFORE, f.now,
                                             f.now + 1000)); // One slot active at a time.
    const L::PreparedRead q = f.next(f.candidate(1).channel.binding);
    CHECK(q.ready && q.transfer.step == 5);
    CHECK(L::advanceNodeSetting(f.context, f.reservation, terminal(q.transfer, f.now, 0, C::SdoOutcome::TIMEOUT, 12),
                                f.now + 2));
    f.now += 2;
    CHECK(!L::prepareNodeSettingConfirmation(f.context, f.candidate(5), L::NodeSettingCandidate::REQUESTED, f.now,
                                             f.now + 1000));
    CHECK(f.context.confirmationsUsed == 2 && !f.next(f.binding).ready);
    CHECK(L::getNodeSetting(f.context, result));
    CHECK(result.requested == L::NodeSettingAnswer::ANSWERED && result.before == L::NodeSettingAnswer::NOT_ANSWERED &&
          result.answeredOnRequested && result.confirmationsUsed == 2 &&
          result.activation == L::CommunicationRequirement::UNKNOWN);
}
void lostReplyAndNeitherCandidate() {
    Fixture f;
    CHECK(f.prepare());
    f.write(C::SdoOutcome::TIMEOUT);
    // A lost reply: failed, uncertain, never resent, no readback.
    CHECK(f.context.state == L::NodeSettingState::FAILED && f.context.uncertain && !f.context.writeAcknowledged);
    CHECK(!f.next(f.binding).ready);
    L::NodeSettingResult result;
    CHECK(L::getNodeSetting(f.context, result) && !result.stored && result.uncertain);
    // Confirmation is still allowed after a possible download: on the old node it fails, on the requested node
    // the slot is withdrawn locally. Neither answered; nothing was sent again.
    f.confirm(L::NodeSettingCandidate::BEFORE, 1, C::SdoOutcome::TIMEOUT, 0);
    const L::ReadTarget t = f.candidate(5);
    CHECK(L::prepareNodeSettingConfirmation(f.context, t, L::NodeSettingCandidate::REQUESTED, f.now, f.now + 1000));
    CHECK(L::advanceNodeSetting(f.context, M::ReadOutcome::CANCELLED, f.now));
    CHECK(L::getNodeSetting(f.context, result));
    CHECK(result.before == L::NodeSettingAnswer::NOT_ANSWERED && result.requested == L::NodeSettingAnswer::NOT_ANSWERED &&
          !result.answeredOnRequested && result.uncertain && result.confirmationsUsed == 2);
    CHECK(!L::prepareNodeSettingConfirmation(f.context, t, L::NodeSettingCandidate::REQUESTED, f.now, f.now + 1000));
    // A withdrawal before any possible download leaves no effect and no confirmation.
    Fixture g;
    CHECK(g.prepare());
    CHECK(L::advanceNodeSetting(g.context, M::ReadOutcome::CANCELLED, g.now));
    CHECK(g.context.state == L::NodeSettingState::FAILED && !g.context.uncertain && !g.context.effectsPossible);
    CHECK(!L::prepareNodeSettingConfirmation(g.context, g.candidate(5), L::NodeSettingCandidate::REQUESTED, g.now,
                                             g.now + 1000));
    // A readback that differs fails the intent with its value kept.
    Fixture h;
    CHECK(h.prepare());
    h.write();
    const L::PreparedRead p = h.next(h.binding);
    CHECK(L::advanceNodeSetting(h.context, h.reservation, terminal(p.transfer, h.now, 0), h.now + 2));
    CHECK(h.context.state == L::NodeSettingState::FAILED && h.context.readbackKnown && h.context.readbackRaw == 0 &&
          h.context.uncertain);
}
void bothCandidateUploadsTimeOut() {
    Fixture f;
    CHECK(f.prepare());
    f.write(C::SdoOutcome::TIMEOUT);
    const Saved<C::SdoCompletion> write(f.context.writeEvidence);
    f.now = f.context.deadlineUs + 1;
    f.confirm(L::NodeSettingCandidate::BEFORE, 1, C::SdoOutcome::TIMEOUT, 0);
    f.now = f.context.confirmations[0].deadlineUs + 1;
    f.confirm(L::NodeSettingCandidate::REQUESTED, 5, C::SdoOutcome::TIMEOUT, 0);
    L::NodeSettingResult result;
    CHECK(L::getNodeSetting(f.context, result) && result.confirmationsUsed == 2 && result.uncertain);
    CHECK(result.before == L::NodeSettingAnswer::NOT_ANSWERED &&
          result.requested == L::NodeSettingAnswer::NOT_ANSWERED && !result.answeredOnRequested);
    for (const auto& slot : f.context.confirmations)
        CHECK(slot.evidencePresent && slot.evidence.outcome == C::SdoOutcome::TIMEOUT &&
              slot.outcome == M::ReadOutcome::SERVICE_TIMEOUT);
    write.unchanged(f.context.writeEvidence);
    CHECK(!f.next(f.binding).ready);
    CHECK(!L::prepareNodeSettingConfirmation(f.context, f.candidate(1), L::NodeSettingCandidate::BEFORE,
                                             f.now, f.now + 1000));
}
void lateAndConflictingConfirmations() {
    Fixture f;
    CHECK(f.prepare());
    f.write(C::SdoOutcome::TIMEOUT);
    f.now = f.context.deadlineUs + 1;
    const auto t = f.candidate(5);
    const auto which = L::NodeSettingCandidate::REQUESTED;
    CHECK(L::prepareNodeSettingConfirmation(f.context, t, which, f.now, f.now + 500, 33));
    const auto first = f.next(t.channel.binding).transfer;
    CHECK(first.operation == 33 && first.request == 33 && first.step == 4 && first.deadlineUs == f.now + 500);
    const auto late = terminal(first, f.now, 5, C::SdoOutcome::SUCCESS, 12);
    f.now += 500;
    CHECK(L::advanceNodeSetting(f.context, f.reservation, late, f.now));
    CHECK(f.context.confirmations[0].outcome == M::ReadOutcome::DEADLINE);
    CHECK(L::prepareNodeSettingConfirmation(f.context, t, which, f.now, f.now + 500, 34));
    const auto second = f.next(t.channel.binding).transfer;
    const Saved<L::NodeSettingContext> pending(f.context);
    CHECK(!L::advanceNodeSetting(f.context, f.reservation, late, f.now));
    pending.unchanged(f.context);
    CHECK(L::advanceNodeSetting(f.context, f.reservation,
        terminal(second, f.now, 6, C::SdoOutcome::SUCCESS, 12), f.now + 2));
    L::NodeSettingResult result;
    CHECK(L::getNodeSetting(f.context, result) && result.uncertain && !result.stored &&
          !result.answeredOnRequested && result.requested == L::NodeSettingAnswer::ANSWERED);
    CHECK(f.context.operation == 9 && f.context.writeEvidence.transfer.operation == 9 &&
          f.context.confirmations[1].raw == 6 && result.confirmationsUsed == 2);

    // Both routes reply, with different stored values. Neither reply identifies the writer.
    Fixture conflict;
    CHECK(conflict.prepare());
    conflict.write(C::SdoOutcome::TIMEOUT);
    conflict.confirm(L::NodeSettingCandidate::BEFORE, 1, C::SdoOutcome::SUCCESS, 0);
    conflict.confirm(L::NodeSettingCandidate::REQUESTED, 5, C::SdoOutcome::SUCCESS, 5);
    CHECK(L::getNodeSetting(conflict.context, result) && result.before == L::NodeSettingAnswer::ANSWERED &&
          result.requested == L::NodeSettingAnswer::ANSWERED && result.answeredOnRequested);
    CHECK(conflict.context.confirmations[0].raw == 0 && conflict.context.confirmations[1].raw == 5);
    CHECK(result.uncertain && !result.stored && !result.writeAcknowledged &&
          result.activation == L::CommunicationRequirement::UNKNOWN &&
          result.persistence == L::CommunicationRequirement::UNKNOWN);
}
// F-M4 and F-M5: the 2203 baseline before the write, the attested DIP state, and the explicit restore.
void baselineDipAndRestore() {
    { // A failed baseline read ends the intent before any write: nothing yielded, nothing to confirm.
        Fixture f;
        CHECK(f.prepare());
        const M::Binding before = f.binding;
        f.baseline(0, C::SdoOutcome::TIMEOUT);
        CHECK(f.context.state == L::NodeSettingState::FAILED && !f.context.effectsPossible &&
              f.context.baselineEvidencePresent && !f.context.writeEvidencePresent && !f.context.baseline.known);
        CHECK(!f.next(f.binding).ready && M::sameBinding(f.binding, before));
        CHECK(!L::prepareNodeSettingConfirmation(f.context, f.candidate(1), L::NodeSettingCandidate::BEFORE, f.now,
                                                 f.now + 1000));
        L::NodeSettingResult result;
        CHECK(L::getNodeSetting(f.context, result) && !result.stored && !result.writeAcknowledged &&
              !result.baseline.known);
    }
    // The attested DIP state is a value: 0 all OFF or the DIP node 1..31; the unset default and others refused.
    const uint8_t badDip[] = {32, 200, UINT8_MAX};
    for (uint8_t dip : badDip) {
        Fixture f;
        f.review.dipState = dip;
        const Saved<L::NodeSettingContext> saved(f.context);
        const M::Status s = f.prepare();
        CHECK(!s && s.detail == int32_t(M::ReadError::ARGUMENT));
        saved.unchanged(f.context);
    }
    {
        Fixture f;
        f.review.dipState = 31;
        CHECK(f.prepare() && f.context.review.dipState == 31);
    }
    // The recorded baseline of a completed new setting on node 1: 2203 = 0, requested node 5.
    L::NodeSettingBaseline recorded;
    {
        Fixture f;
        CHECK(f.prepare());
        f.write();
        const L::PreparedRead p = f.next(f.binding);
        CHECK(L::advanceNodeSetting(f.context, f.reservation, terminal(p.transfer, f.now, 5), f.now + 2));
        L::NodeSettingResult result;
        CHECK(L::getNodeSetting(f.context, result) && result.stored);
        recorded = result.baseline;
    }
    CHECK(recorded.known && recorded.raw == 0 && recorded.requestedNode == 5);
    { // A new setting never writes 0, even with a recorded baseline at hand.
        Fixture f;
        f.request.node = 0;
        f.request.recorded = recorded;
        const M::Status s = f.prepare();
        CHECK(!s && s.detail == int32_t(M::ReadError::VALUE));
    }
    // Restore refusals leave the context unchanged.
    for (unsigned scenario = 0; scenario < 6; ++scenario) {
        Fixture f(L::MONITOR_RELEASED, scenario == 4 ? 3u : 1u);
        f.request.restore = true;
        f.request.recorded = recorded;
        f.request.node = 0;
        M::ReadError expected = M::ReadError::VALUE;
        switch (scenario) {
        case 0: f.request.node = 1; break; // Not the recorded value.
        case 1: f.request.recorded.known = false; expected = M::ReadError::ARGUMENT; break; // Nothing recorded.
        case 2: f.request.recorded.target.channel.binding.endpoint.bus = 9; expected = M::ReadError::TARGET; break;
        case 3: f.request.recorded.raw = f.request.node = 2; break; // Another configured drive's node.
        case 4: expected = M::ReadError::TARGET; break; // At node 3: neither the node read on nor the one requested.
        default: f.request.recorded.raw = f.request.node = 128; break; // Outside the 2203 range.
        }
        const Saved<L::NodeSettingContext> saved(f.context);
        const M::Status s = f.prepare();
        CHECK(!s && s.detail == int32_t(expected));
        saved.unchanged(f.context);
    }
    { // Restore 0 on the drive still at node 1: the baseline read, the one write of 0 and its readback.
        Fixture f;
        f.request.restore = true;
        f.request.recorded = recorded;
        f.request.node = 0;
        CHECK(f.prepare());
        f.baseline(5); // The drive holds the earlier setting's 5.
        const C::SdoTransfer w = f.write();
        CHECK(w.index == 0x2203 && w.data[0] == 0 && w.data[1] == 0 && w.channel.clientToServerId == 0x601);
        const L::PreparedRead p = f.next(f.binding);
        CHECK(p.ready && p.transfer.step == 3);
        CHECK(L::advanceNodeSetting(f.context, f.reservation, terminal(p.transfer, f.now, 0), f.now + 2));
        f.now += 2;
        L::NodeSettingResult result;
        CHECK(L::getNodeSetting(f.context, result) && result.stored && result.restore && result.requestedNode == 0 &&
              result.baseline.known && result.baseline.raw == 5);
        // A restored 0 names no SDO route to confirm; the original route still can be.
        const M::Status none = L::prepareNodeSettingConfirmation(
            f.context, f.candidate(0), L::NodeSettingCandidate::REQUESTED, f.now, f.now + 1000);
        CHECK(!none && none.detail == int32_t(M::ReadError::TARGET) && !f.context.confirmationsUsed);
        CHECK(L::prepareNodeSettingConfirmation(f.context, f.candidate(1), L::NodeSettingCandidate::BEFORE, f.now,
                                                f.now + 1000));
    }
    { // The drive now answering at the requested node 5 is the recorded drive too.
        Fixture f(L::MONITOR_RELEASED, 5);
        f.request.restore = true;
        f.request.recorded = recorded;
        f.request.node = 0;
        CHECK(f.prepare() && f.context.beforeNode == 5);
    }
    { // A recorded nonzero value that is the current node is written back although it is configured.
        Fixture f;
        f.request.restore = true;
        f.request.recorded = recorded;
        f.request.recorded.raw = f.request.node = 1;
        CHECK(f.prepare());
    }
}
} // namespace

int main() {
    refusals();
    writeReadbackAndConfirmation();
    lostReplyAndNeitherCandidate();
    bothCandidateUploadsTimeOut();
    lateAndConflictingConfirmations();
    baselineDipAndRestore();
    std::printf("node setting: %u checks passed\n", checks);
}
