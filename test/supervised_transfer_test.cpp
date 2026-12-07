// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <cstring>
static unsigned checks = 0;
static bool asyncTraffic = false;
#define CHECK(expr) do { ++checks; if (!(expr)) { std::fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#expr); std::abort(); } } while (false)
#include "SupervisedTransfer.h"
#include "ProbeApp.h"
#include "support/MoveRig.h"

namespace {
using namespace MoveRig;
struct Fixture : Rig {
    E::ProbePlatform platform;
    E::ProbeApp app;
    E::NodeSupervisorSlot row;
    E::NodeSupervisor supervisor;
    E::SupervisedTransfer worker;
    Fixture(unsigned repeats, uint32_t backoff) : platform(E::ProbeCallbacks()), app(owner,platform),
        supervisor(owner,services,&row,1,nullptr,0) {
        sample();
        E::NodePolicy p = *supervisor.policy(0);
        p.readRetries = p.writeRetries = uint8_t(repeats);
        p.retryBackoffUs = backoff;
        p.responseTimeoutUs = 10000;
        CHECK(supervisor.stage(0,p) && supervisor.apply(0,now,true));
        app.attachTransferSupervisor(supervisor,&worker,1);
    }
    void sample() {
        E::CanRuntimeStatus state;
        state.controllerReady = true;
        supervisor.service(state,E::CanRuntimeStats(),now);
    }
    void tick() {
        step();
        CHECK(app.service(now));
        if (owner.result(app.pendingRequest())) CHECK(app.advanceRead(now));
        sample();
    }
    // One CAN-task pass of this lane as CanRuntimeMotion::superviseRepair runs it, with no stop pending.
    void repairPass() {
        tick();
        if (worker.busy() || supervisor.probeDue(0,now)) worker.serviceProbe(owner,services,supervisor,0,now,false);
    }
};
// Expedited upload requests on the wire, in order, with the pass time that sent each.
struct Uploads {
    uint16_t index[24] = {};
    uint8_t subindex[24] = {};
    uint64_t at[24] = {};
    unsigned count = 0, seen = 0;
    void collect(const Fixture& r) {
        for (; seen < r.stamped; ++seen) {
            const auto& f = r.wire.sent[seen];
            if (f.id != 0x601 || f.data[0] != 0x40) continue;
            CHECK(count < 24);
            index[count] = uint16_t(f.data[1] | (uint16_t(f.data[2]) << 8));
            subindex[count] = f.data[3];
            at[count++] = r.sentAt[seen];
        }
    }
    unsigned of(uint16_t wanted) const {
        unsigned n = 0;
        for (unsigned i = 0; i < count; ++i) n += index[i] == wanted;
        return n;
    }
};
void stateRead(bool replyToRepeat, unsigned allowed) {
    Fixture r(allowed,5000);
    L::ReadOptions options;
    options.responseTimeoutUs = 10000;
    const uint64_t deadline = 250000;
    CHECK(r.app.requestOrdinaryStateAt(r.current(),r.now,deadline,options,bit(L::StateBlock::STATUS)));
    uint64_t attempts[4] = {};
    unsigned seen = 0, attemptCount = 0, markers = 0;
    r.drive.mute = true;
    for (unsigned n = 0; n < 400 && r.app.readContext().state == M::ReadState::ACTIVE; ++n) {
        r.tick();
        for (; seen < r.wire.sentCount; ++seen) {
            const auto& f = r.wire.sent[seen];
            if (f.data[0] != 0x40) continue;
            const uint16_t index = uint16_t(f.data[1] | (uint16_t(f.data[2]) << 8));
            if (index == 0x6041) {
                CHECK(attemptCount < 4);
                attempts[attemptCount++] = r.now;
                r.drive.mute = !(replyToRepeat && attemptCount >= 2);
            } else {
                if (index == 0x1000 || index == 0x1018) ++markers;
                r.drive.mute = false; // Actual P55 marker and later mode display can settle.
            }
        }
    }
    const auto& report = r.worker.report();
    const bool success = allowed && replyToRepeat;
    CHECK(!r.worker.busy() && report.retryClass == M::RetryClass::REPEATABLE_READ);
    CHECK(report.deadlineUs == deadline && report.count == attemptCount);
    CHECK(attemptCount == (success ? 2 : allowed + 1));
    CHECK((r.app.readContext().state == M::ReadState::SUCCEEDED) == success);
    CHECK(report.exhausted == (!success && allowed));
    CHECK(r.supervisor.status(0)->misses == unsigned(!success));
    for (unsigned i = 0; i < attemptCount; ++i) {
        const auto& a = report.attempts[i];
        CHECK(a.settled && a.effect == C::SdoReadEffect::ACCEPTED_UNQUALIFIED && a.completedUs < deadline);
        if (i) {
            CHECK(markers >= i && a.id.generation > a.repeatOf.generation);
            CHECK(a.repeatOf.generation == report.attempts[i-1].id.generation);
            CHECK(attempts[i] >= report.attempts[i-1].completedUs + (uint64_t(5000) << (i-1)));
        }
        if (!success || !i) CHECK(a.uncertain && a.evidence == O::EvidenceClass::NO_ANSWER);
    }
    CHECK(r.app.releaseRead());
}
void writeAndCheck(bool transmitted) {
    Fixture r(1,1000);
    r.open();
    O::BusRequest work;
    const auto target = r.current();
    work.sequence = r.a.sequence();
    auto& t = work.transfer;
    t.channel = target.channel;
    t.operation = t.request = t.step = 1;
    t.deadlineUs = 200000;
    t.responseTimeoutUs = 10000;
    t.index = 0x1017;
    t.size = 2;
    t.data[0] = 0xe8;
    t.data[1] = 3;
    t.direction = C::SdoDirection::DOWNLOAD;
    t.request = t.operation = r.a.beginOperation(t.deadlineUs,r.now);
    CHECK(t.operation && r.a.admitPreparedSetting(t,r.now) == O::BusAdmission::ACCEPTED);
    O::RequestId ticket = r.a.pendingRequest();
    CHECK(r.worker.begin(r.supervisor,0,M::RetryClass::IDEMPOTENT_SETTING,t.deadlineUs,r.now));
    r.drive.mute = true;
    if (transmitted) {
        while (!r.owner.result(ticket)) r.step();
    } else {
        r.now = 11000;
        CHECK(r.owner.service(r.now,OwnerRig::budget(8,0,8,0)));
    }
    const auto original = ticket;
    const auto* failed = r.owner.result(ticket);
    CHECK(failed && failed->service.transmissionPossible == transmitted);
    const auto sequenceBefore = work.sequence;
    O::RequestId wrong;
    CHECK(r.owner.admitRepeat(ticket,M::RetryClass::MOTION_LIKE,nullptr,r.now,work.sequence,wrong) == O::BusAdmission::INVALID);
    CHECK(r.owner.admitRepeat(ticket,M::RetryClass::NOT_REPEATABLE,nullptr,r.now,work.sequence,wrong) == O::BusAdmission::INVALID);
    if (!transmitted) {
        CHECK(r.worker.follow(r.owner,ticket,work.sequence,r.now,false,&r.a));
        r.now += 1000;
        CHECK(r.worker.follow(r.owner,ticket,work.sequence,r.now,false,&r.a));
        CHECK(ticket.generation != original.generation && work.sequence.generation == sequenceBefore.generation);
    } else {
        CHECK(!r.worker.follow(r.owner,ticket,work.sequence,r.now,false));
        C::SdoCompletion raw;
        CHECK(r.a.settle(raw));
        r.worker.finish(M::Status(M::Err::PROTOCOL_ERROR,0,"uncertain download"),r.now);
        CHECK(r.worker.busy() && !r.worker.report().readbackId.owner);
        L::ReadOptions options;
        const unsigned sent = r.wire.sentCount;
        const M::Status refused = r.app.requestOrdinaryStateAt(target,r.now,t.deadlineUs,options,bit(L::StateBlock::STATUS));
        CHECK(!refused && std::strcmp(refused.msg,"supervised transfer is busy") == 0);
        CHECK(r.wire.sentCount == sent && r.app.readContext().state == M::ReadState::EMPTY);
    }
    unsigned seen = 0, downloads = 0, reads = 0;
    for (unsigned n = 0; n < 180; ++n) {
        r.step();
        for (; seen < r.wire.sentCount; ++seen) {
            const auto& f = r.wire.sent[seen];
            const auto index = uint16_t(f.data[1] | (uint16_t(f.data[2]) << 8));
            if (f.data[0] == 0x2b && index == 0x1017) {
                ++downloads;
                if (!transmitted) {
                    M::Frame ack = OwnerRig::frame(0x581,8);
                    ack.data[0] = 0x60; ack.data[1] = 0x17; ack.data[2] = 0x10;
                    r.later(ack);
                }
            } else if (f.data[0] == 0x40) {
                M::Frame reply = OwnerRig::uploadReply4(0x581,index,f.data[3],index == 0x1017 ? 1000 : 7);
                if (index == 0x1017) { ++reads; reply.data[0] = 0x4b; }
                r.later(reply);
            }
        }
        if (transmitted) {
            r.worker.serviceProbe(r.owner,r.services,r.supervisor,0,r.now,false);
            if (!r.worker.busy()) break;
        } else if (const auto* end = r.owner.result(ticket)) {
            CHECK(end->service.outcome == C::SdoOutcome::SUCCESS);
            CHECK(!r.worker.follow(r.owner,ticket,work.sequence,r.now,false));
            C::SdoCompletion raw;
            CHECK(r.a.settle(raw));
            if (t.direction == C::SdoDirection::UPLOAD) {
                r.worker.finish(M::Ok(),r.now);
                break;
            }
            t.direction = C::SdoDirection::UPLOAD;
            ++t.step;
            CHECK(r.a.admitPrepared(t,r.now) == O::BusAdmission::ACCEPTED);
            ticket = r.a.pendingRequest();
        }
    }
    const auto& report = r.worker.report();
    CHECK(!r.worker.busy() && downloads == 1 && reads == 1 && report.readbackKnown && report.readbackMatched);
    CHECK(report.readbackRaw == 1000 && report.attempts[0].uncertain == transmitted);
    CHECK(report.count == (transmitted ? 1 : 2));
    CHECK(!transmitted || report.readbackId.generation > original.generation);
}
void classifiedUpload(C::SdoReadEffect effect, M::RetryClass kind, bool abort, bool shortDeadline) {
    Fixture r(2,5000);
    O::BusRequest work;
    const auto target = r.current();
    CHECK(r.owner.beginSequence(target.channel.binding,1,r.now,work.sequence));
    auto& t = work.transfer;
    t.channel = target.channel;
    t.operation = t.request = t.step = 1;
    t.deadlineUs = shortDeadline ? 12000 : 100000;
    t.responseTimeoutUs = 8000;
    t.readEffect = effect;
    t.index = kind == M::RetryClass::NOT_REPEATABLE ? 0x1003 : 0x1000;
    t.size = kind == M::RetryClass::NOT_REPEATABLE ? 1 : 4;
    CHECK(r.owner.beginOperation(work.sequence,1,t.deadlineUs,r.now));
    O::RequestId pending;
    CHECK(r.owner.admit(work,r.now,pending) == O::BusAdmission::ACCEPTED);
    CHECK(r.worker.begin(r.supervisor,0,kind,t.deadlineUs,r.now));
    r.drive.mute = true;
    unsigned seen = 0, count = 0;
    for (unsigned n = 0; n < 180; ++n) {
        r.step();
        for (; seen < r.wire.sentCount; ++seen) {
            const auto& f = r.wire.sent[seen];
            if (f.data[0] != 0x40) continue;
            const auto index = uint16_t(f.data[1] | (uint16_t(f.data[2]) << 8));
            const bool field = index == t.index && !f.data[3];
            if (field) ++count;
            if (!field || count > 1 || abort) {
                M::Frame reply = OwnerRig::uploadReply4(0x581,index,f.data[3],7);
                if (field && abort) { reply.data[0] = 0x80; reply.data[7] = 6; }
                r.later(reply);
            }
        }
        const auto* end = r.owner.result(pending);
        if (!end || r.worker.follow(r.owner,pending,work.sequence,r.now,false)) continue;
        const bool ok = end->service.outcome == C::SdoOutcome::SUCCESS;
        CHECK(r.owner.release(pending));
        r.worker.finish(ok ? M::Ok() : M::Status(M::Err::PROTOCOL_ERROR,0,"original field failed"),r.now);
        break;
    }
    const auto& report = r.worker.report();
    const bool repeats = kind == M::RetryClass::REPEATABLE_READ && !shortDeadline && !abort;
    CHECK(!r.worker.busy() && count == (repeats ? 2 : 1));
    CHECK(report.attempts[0].effect == effect && report.count == count);
    CHECK(report.exhausted == shortDeadline);
    if (repeats) CHECK(report.attempts[1].outcome == C::SdoOutcome::SUCCESS && !report.attempts[0].uncertain);
    if (abort) CHECK(report.attempts[0].outcome == C::SdoOutcome::SERVER_ABORT && !r.supervisor.status(0)->misses);
}
void offlineProbe(bool quarantine) {
    Fixture r(0,1000);
    auto p = *r.supervisor.policy(0);
    p.degradedAfter = 1; p.offlineAfter = 2; p.probeIntervalUs = 20000;
    CHECK(r.supervisor.stage(0,p) && r.supervisor.apply(0,r.now,true));
    if (quarantine) {
        O::BusRequest work;
        auto& t = work.transfer;
        t.channel = r.current().channel;
        t.operation = t.request = t.step = 1;
        t.index = 0x6041; t.size = 2;
        t.responseTimeoutUs = 8000; t.deadlineUs = 100000;
        t.readEffect = C::SdoReadEffect::ACCEPTED_UNQUALIFIED;
        CHECK(r.owner.beginSequence(t.channel.binding,1,r.now,work.sequence));
        CHECK(r.owner.beginOperation(work.sequence,1,t.deadlineUs,r.now));
        O::RequestId id;
        CHECK(r.owner.admit(work,r.now,id) == O::BusAdmission::ACCEPTED);
        r.drive.mute = true;
        for (unsigned i = 0; i < 80; ++i) { r.step(); r.sample(); }
        CHECK(r.owner.release(id));
        CHECK(r.services.unresolved(0));
    } else {
        for (unsigned i = 0; i < 2; ++i) {
            r.step(); r.sample();
            CHECK(r.supervisor.beginManaged(0,r.now));
            CHECK(r.supervisor.endManaged(0,O::EvidenceClass::NO_ANSWER,
                M::Status(M::Err::PROTOCOL_ERROR,0,"no reply"),r.now));
        }
    }
    CHECK(r.supervisor.status(0)->presence == E::Presence::OFFLINE);
    for (unsigned i = 0; i < 30; ++i) { r.step(); r.sample(); }
    CHECK(r.supervisor.probeDue(0,r.now));
    const unsigned before = r.wire.sentCount;
    r.worker.serviceProbe(r.owner,r.services,r.supervisor,0,r.now,true);
    CHECK(!r.worker.busy() && r.wire.sentCount == before);
    r.drive.mute = false;
    for (unsigned i = 0; i < 80; ++i) {
        r.worker.serviceProbe(r.owner,r.services,r.supervisor,0,r.now,false);
        r.step(); r.sample();
        if (r.worker.report().count && !r.worker.busy()) break;
    }
    const auto& report = r.worker.report();
    CHECK(report.probe && report.marker == quarantine && report.count == 1);
    CHECK(report.attempts[0].outcome == C::SdoOutcome::SUCCESS && r.wire.sentCount == before + 1);
    CHECK(r.supervisor.status(0)->presence == E::Presence::ONLINE);
}
// The 2026-12-07 S2 unplug (image G d05b3787, CL86-C node 2, default thresholds and reuse policy):
// one state read timed out, the owner's own marker timed out, the node became Degraded, and every
// later read was refused before transmission because the route stayed unresolved. Only Offline rows
// were probed, so no marker followed, no further miss could be counted, and the node stayed Degraded
// through the replug. Now the probe's marker runs at the probe interval on that route. An answer
// returns the node; a node that stays absent reaches Offline. The original read is never repeated.
void unresolvedRouteProbe(bool returns) {
    Fixture r(0,1000);
    E::NodePolicy p = *r.supervisor.policy(0);
    CHECK(p.degradedAfter == 2 && p.offlineAfter == 5 && p.reusePolicy == O::SdoReusePolicy::ACCEPTED_RISK_WITH_MARKER);
    p.probeIntervalUs = 20000;
    CHECK(r.supervisor.stage(0,p) && r.supervisor.apply(0,r.now,true));
    const E::NodeStatus& node = *r.supervisor.status(0);
    L::ReadOptions options;
    options.responseTimeoutUs = 10000;
    Uploads wire;
    r.drive.answer = false; // Unplugged; the rig still reports every frame transmitted, as the other node's ACK does.
    CHECK(r.app.requestOrdinaryStateAt(r.current(),r.now,r.now + 250000,options,bit(L::StateBlock::STATUS)));
    for (unsigned i = 0; i < 400 && r.app.readContext().state == M::ReadState::ACTIVE; ++i) r.repairPass();
    CHECK(r.app.readContext().state == M::ReadState::FAILED);
    const E::TransferAttempt original = r.worker.report().attempts[0];
    CHECK(!r.worker.report().probe && original.index == 0x6041 && original.settled);
    CHECK(original.evidence == O::EvidenceClass::NO_ANSWER && original.uncertain);
    CHECK(node.misses == 1 && node.consecutiveMisses == 1);
    // The owner's one resync step: its marker read is unanswered as well.
    for (unsigned i = 0; i < 400 && node.misses < 2; ++i) r.repairPass();
    wire.collect(r);
    CHECK(wire.count == 2 && wire.index[1] == 0x1000 && !wire.subindex[1]);
    CHECK(node.presence == E::Presence::DEGRADED && node.cause == E::SupervisorCause::NO_RESPONSE);
    CHECK(node.timeouts == 2 && node.consecutiveMisses == 2 && r.services.unresolved(0) && !node.resyncPending);
    // Ordinary work stays refused locally: nothing is sent and no miss is counted.
    CHECK(r.app.releaseRead() && !r.worker.busy());
    const unsigned sent = r.wire.sentCount;
    const M::Status refused = r.app.requestOrdinaryStateAt(r.current(),r.now,r.now + 250000,options,bit(L::StateBlock::STATUS));
    CHECK(!refused && std::strcmp(refused.msg,"owner cannot reserve the selected binding") == 0);
    CHECK(r.wire.sentCount == sent && node.misses == 2);
    r.drive.answer = returns;
    const unsigned misses = returns ? 2 : 5;
    for (unsigned i = 0; i < 1000 && (returns ? node.presence != E::Presence::ONLINE : node.misses < misses); ++i) {
        r.repairPass();
        wire.collect(r);
    }
    const E::TransferReport& probe = r.worker.report();
    CHECK(probe.probe && probe.marker && probe.count == 1 && probe.attempts[0].index == 0x1018);
    // Each probe after the owner's marker is its own marker object, at most one per interval.
    CHECK(wire.count == 2 + (returns ? 1 : 3));
    for (unsigned i = 2; i < wire.count; ++i) {
        CHECK(wire.index[i] == 0x1018 && wire.subindex[i] == i - 1);
        CHECK(wire.at[i] - wire.at[i-1] >= p.probeIntervalUs);
    }
    uint64_t when = 0;
    uint32_t suppressed = 0;
    if (returns) {
        CHECK(probe.attempts[0].outcome == C::SdoOutcome::SUCCESS && node.misses == 2 && !node.consecutiveMisses);
        CHECK(node.cause == E::SupervisorCause::RESPONSE);
        CHECK(r.supervisor.eventTiming(0,E::SupervisorEventKind::RETURNED,when,suppressed));
        for (unsigned i = 0; i < 20 && r.services.unresolved(0); ++i) r.repairPass();
        CHECK(!r.services.unresolved(0) && wire.of(0x6041) == 1);
        // The next explicit read is ordinary work again and carries the accepted reuse mark.
        CHECK(r.app.requestOrdinaryStateAt(r.current(),r.now,r.now + 250000,options,bit(L::StateBlock::STATUS)));
        for (unsigned i = 0; i < 400 && r.app.readContext().state == M::ReadState::ACTIVE; ++i) r.repairPass();
        wire.collect(r);
        CHECK(r.app.readContext().state == M::ReadState::SUCCEEDED && wire.of(0x6041) == 2);
        CHECK(node.acceptedCorrelation && node.presence == E::Presence::ONLINE);
        CHECK(r.app.releaseRead());
        return;
    }
    CHECK(probe.attempts[0].evidence == O::EvidenceClass::NO_ANSWER && node.consecutiveMisses == 5);
    CHECK(node.presence == E::Presence::OFFLINE && r.supervisor.unavailable(0));
    CHECK(r.supervisor.eventTiming(0,E::SupervisorEventKind::OFFLINE,when,suppressed));
    // Four retained pairs (6041, 1000, 1018:01, 1018:02) and an unanswered 1018:03 overflow the
    // adapter: reuse stops, so further probes send nothing until an explicit reacceptReuse.
    CHECK(node.reuseStopped && r.services.reuseRefused(0));
    const unsigned quiet = r.wire.sentCount;
    for (unsigned i = 0; i < 300; ++i) r.repairPass();
    CHECK(r.wire.sentCount == quiet && node.misses == 5 && node.presence == E::Presence::OFFLINE);
    // Replugged, then the operator's `reuse accept`: the owner's one step sends the last eligible marker.
    r.drive.answer = true;
    CHECK(r.owner.reacceptReuse(r.current().channel.binding,r.now));
    for (unsigned i = 0; i < 400 && (node.presence != E::Presence::ONLINE || r.services.unresolved(0)); ++i) {
        r.repairPass();
        wire.collect(r);
    }
    CHECK(node.presence == E::Presence::ONLINE && !r.services.unresolved(0) && !node.reuseStopped);
    CHECK(r.supervisor.eventTiming(0,E::SupervisorEventKind::RETURNED,when,suppressed));
    CHECK(wire.count == 6 && wire.index[5] == 0x1018 && wire.subindex[5] == 3 && wire.of(0x6041) == 1);
}
void namedObjects(bool all) {
    Fixture r(1,1000);
    CHECK(r.app.select(r.current()));
    L::RepeatPermission permissions[2];
    permissions[0].index = 0x1001;
    permissions[0].record = 81;
    permissions[1].index = 0x603f;
    permissions[1].record = 82;
    CHECK(r.app.setReadRepeatPermissions(permissions,all ? 2 : 1));
    L::ReadOptions options;
    options.responseTimeoutUs = 10000;
    CHECK(r.app.requestState(r.now,120000,options,bit(L::StateBlock::ERRORS)));
    CHECK(!r.app.setReadRepeatPermissions(nullptr,0));
    const auto kind = all ? M::RetryClass::REPEATABLE_READ : M::RetryClass::NOT_REPEATABLE;
    CHECK(r.worker.report().retryClass == kind && r.worker.report().permitted == all);
    r.drive.mute = true;
    unsigned seen = 0, requests = 0;
    for (unsigned i = 0; i < 160 && r.app.readContext().state == M::ReadState::ACTIVE; ++i) {
        r.tick();
        for (; seen < r.wire.sentCount; ++seen) {
            const auto& f = r.wire.sent[seen];
            if (f.data[0] != 0x40) continue;
            const uint16_t index = uint16_t(f.data[1] | (uint16_t(f.data[2]) << 8));
            M::Frame reply = OwnerRig::uploadReply4(0x581,index,f.data[3],0);
            if (index == 0x1001 && ++requests > 1) reply.data[0] = 0x4f;
            if (index == 0x603f) reply.data[0] = 0x4b;
            r.later(reply); // The first 1001 returns four bytes for a one-byte field: answered malformed.
        }
    }
    const auto& t = r.worker.report();
    if (r.worker.busy() || t.attempts[0].evidence != O::EvidenceClass::ANSWERED_WITH_ERROR)
        std::fprintf(stderr,"permission=%u active=%u wire=%u attempts=%u first=%x evidence=%u outcome=%u native=%u:%s\n",
            unsigned(all),r.worker.busy(),requests,t.count,t.attempts[0].index,unsigned(t.attempts[0].evidence),
            unsigned(t.attempts[0].outcome),unsigned(r.app.readContext().state),r.app.readContext().status.msg);
    CHECK(!r.worker.busy() && t.attempts[0].evidence == O::EvidenceClass::ANSWERED_WITH_ERROR);
    CHECK(t.attempts[0].outcome == C::SdoOutcome::CLIENT_ABORT && t.attempts[0].effect == C::SdoReadEffect::UNQUALIFIED);
    CHECK(!r.supervisor.status(0)->misses && requests == (all ? 2 : 1));
    if (all) CHECK(t.attempts[1].effect == C::SdoReadEffect::UNQUALIFIED && r.app.readContext().state == M::ReadState::SUCCEEDED);
}
void rawCommandCannotClaimSetting(uint16_t index, bool transmitted) {
    Fixture r(2,1000);
    r.open();
    C::SdoTransfer t;
    t.channel = r.current().channel;
    t.operation = t.request = r.a.beginOperation(100000,r.now);
    t.step = 1;
    t.index = index;
    t.subindex = index == 0x1010 ? 1 : 0;
    t.size = index == 0x1010 ? 4 : 2;
    t.direction = C::SdoDirection::DOWNLOAD;
    t.deadlineUs = 100000;
    t.responseTimeoutUs = 1000;
    CHECK(r.a.admitPreparedSetting(t,r.now) == O::BusAdmission::INVALID);
    O::BusRequest work;
    work.transfer = t;
    work.sequence = r.a.sequence();
    O::RequestId ticket;
    CHECK(r.owner.admit(work,r.now,ticket) == O::BusAdmission::ACCEPTED);
    if (transmitted) {
        r.drive.mute = true;
        while (!r.owner.result(ticket)) r.step();
    } else {
        r.now = 2000;
        CHECK(r.owner.service(r.now,OwnerRig::budget(8,0,8,0)));
    }
    CHECK(r.owner.result(ticket) && !r.owner.result(ticket)->reviewedSetting);
    O::RequestId next;
    CHECK(r.owner.admitRepeat(ticket,M::RetryClass::IDEMPOTENT_SETTING,nullptr,r.now,work.sequence,next) == O::BusAdmission::INVALID);
    CHECK(r.worker.begin(r.supervisor,0,M::RetryClass::IDEMPOTENT_SETTING,t.deadlineUs,r.now));
    CHECK(!r.worker.follow(r.owner,ticket,work.sequence,r.now,false));
    r.worker.finish(M::Status(M::Err::INVALID_CONFIG,0,"raw field"),r.now);
    CHECK(!r.worker.busy() && r.worker.report().count == 1 && !r.worker.report().readbackId.owner);
    CHECK(r.worker.report().attempts[0].transmissionPossible == transmitted);
}
void withdrawalDuringBackoff() {
    Fixture r(2,50000);
    L::ReadOptions options;
    options.responseTimeoutUs = 10000;
    CHECK(r.app.requestOrdinaryStateAt(r.current(),r.now,160000,options,bit(L::StateBlock::STATUS)));
    r.drive.mute = true;
    for (unsigned i = 0; i < 80 && !r.worker.report().attempts[0].settled; ++i) r.tick();
    CHECK(r.worker.report().count == 1 && r.worker.report().attempts[0].evidence == O::EvidenceClass::NO_ANSWER);
    CHECK(r.app.cancelRead(r.now));
    r.tick();
    CHECK(!r.worker.busy() && r.worker.report().count == 1 && !r.supervisor.status(0)->misses);
    CHECK(r.app.releaseRead());
}
void withdrawalBetweenAnsweredFields() {
    Fixture r(1,1000);
    L::ReadOptions options;
    options.responseTimeoutUs = 10000;
    CHECK(r.app.requestOrdinaryStateAt(r.current(),r.now,160000,options,bit(L::StateBlock::STATUS)));
    for (unsigned i = 0; i < 80 && !r.worker.report().attempts[0].settled; ++i) r.tick();
    CHECK(r.worker.report().attempts[0].evidence == O::EvidenceClass::ANSWERED);
    CHECK(r.app.readContext().state == M::ReadState::ACTIVE && !r.app.pendingRequest().owner);
    CHECK(r.app.cancelRead(r.now));
    r.tick();
    CHECK(!r.worker.busy() && r.supervisor.status(0)->errors == 0 && r.supervisor.status(0)->misses == 0);
    CHECK(r.app.releaseRead());
}
}
int main() {
    stateRead(true,1);
    stateRead(false,3);
    stateRead(false,0);
    writeAndCheck(false);
    writeAndCheck(true);
    classifiedUpload(C::SdoReadEffect::REVIEWED_NON_CHANGING,M::RetryClass::REPEATABLE_READ,false,false);
    classifiedUpload(C::SdoReadEffect::UNQUALIFIED,M::RetryClass::NOT_REPEATABLE,false,false);
    classifiedUpload(C::SdoReadEffect::ACCEPTED_UNQUALIFIED,M::RetryClass::REPEATABLE_READ,true,false);
    classifiedUpload(C::SdoReadEffect::ACCEPTED_UNQUALIFIED,M::RetryClass::REPEATABLE_READ,false,true);
    offlineProbe(false);
    offlineProbe(true);
    unresolvedRouteProbe(true);
    unresolvedRouteProbe(false);
    namedObjects(false);
    namedObjects(true);
    rawCommandCannotClaimSetting(0x6040,false);
    rawCommandCannotClaimSetting(0x1010,false);
    rawCommandCannotClaimSetting(0x1010,true);
    withdrawalDuringBackoff();
    withdrawalBetweenAnsweredFields();
    std::printf("supervised transfer: %u checks\n",checks);
}
