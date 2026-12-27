// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <cstring>
static unsigned checks = 0;
static bool asyncTraffic = false;
static const char* scenario = "supervisor recovery";
#define CHECK(c) do { ++checks; if (!(c)) { std::fprintf(stderr,"%s:%d: %s [%s]\n",__FILE__,__LINE__,#c,scenario); std::abort(); } } while (false)
#include "CanRuntimeMotion.h"
#include "HeadlessJob.h"
#include "SupervisedTransfer.h"
#include "SupervisorRecovery.h"
#include "support/MoveRig.h"

namespace {
using namespace MoveRig;
struct Fixture : Rig {
    E::ProbePlatform platform;
    E::ProbeApp app;
    L::ReadTarget live;
    E::ProbeMotion motion;
    E::ProbeConsole console;
    E::CanRuntimeDetail::IngressState ingress;
    E::HeadlessJob job;
    E::CanRuntimeMotion backend;
    E::CanRuntimeMotion* runtime = &backend; // The executor tick() services; null: detached, the default executor.
    E::NodeSupervisorSlot row;
    E::NodeSupervisor nodes;
    E::SupervisorRepairSlot repairs;
    E::SupervisorRecovery recovery;
    E::SupervisedTransfer transfers[E::CAN_RUNTIME_AXES];
    bool installFailed = false;
    Fixture() : platform(E::ProbeCallbacks()), app(owner, platform), live(current()),
                motion(app,owner,a,live,one.coordinates,one.witness), console(app,owner,platform),
                job(ingress), backend(console,owner,ingress,job), nodes(owner,services,&row,1,nullptr,0),
                recovery(owner,ingress,&repairs,1) {
        CHECK(E::canRuntimeConfigure(ingress,E::CanRuntimeHooks()));
        CHECK(app.select(live) && app.openAxis(a,live,L::SettingsModel::CL86_C,now));
        CHECK(console.attachMotion(motion));
        backend.attachRepair(nodes,recovery,transfers,services,this,[](void* p){return static_cast<Fixture*>(p)->installFailed;});
        tick();
    }
    void tick(uint64_t delta = TICK) {
        turn(now + delta);
        CHECK(app.service(now));
        console.service(now);
        CHECK(E::canRuntimeService(ingress,runtime ? runtime->executor() : E::CanExecutor(),now));
    }
    E::CanIdentity send(E::CanCommandKind kind, bool fast = false, uint32_t request = 1) {
        E::CanCommand c;
        c.id.requestId = request;
        c.kind = kind;
        c.binding = live.channel.binding;
        c.nodeGeneration = live.nodeGeneration;
        c.fast = fast;
        c.deadlineUs = now + LEAD;
        E::CanIdentity id;
        CHECK(E::canRuntimeSubmit(ingress,c,now,id) == E::CanAdmission::ACCEPTED);
        return id;
    }
    E::CanTerminal settle(const E::CanIdentity& id) {
        E::CanTerminal out;
        for (unsigned i = 0; i < 1500 && !E::canRuntimeTake(ingress,id,out); ++i) tick();
        CHECK(out.id.token == id.token);
        return out;
    }
    void set(E::NodePolicy p) {
        CHECK(nodes.stage(0,p) && nodes.apply(0,now,true));
    }
    void repairEnd() {
        for (unsigned i = 0; i < 1500 && repairs.stage != E::RepairStage::IDLE; ++i) tick();
        CHECK(repairs.stage == E::RepairStage::IDLE);
    }
};
void boundedController() {
    scenario = "one bounded restart schedule, distinct operator identity";
    Fixture f;
    E::RecoverySchedule p;
    CHECK(!p.enabled);
    p.enabled = true;
    p.minimumIntervalUs = 10 * TICK;
    p.maximumBackoffUs = 40 * TICK;
    p.windowUs = 200 * TICK;
    p.attemptsPerBoot = 3;
    p.attemptsPerWindow = 2;
    auto invalid = p;
    invalid.maximumBackoffUs = p.minimumIntervalUs-1;
    CHECK(!f.recovery.configure(invalid,f.now));
    CHECK(f.recovery.configure(p,f.now));
    f.tick(p.windowUs);
    CHECK(f.owner.stats().recoveriesStarted == 0 && !f.recovery.controller().episode);
    CHECK(f.owner.receiveOverflow(f.now));
    f.wire.progress = O::RecoveryProgress::FAILED;
    f.tick();
    const uint64_t first = f.recovery.controller().dueUs;
    f.tick(first - f.now - 1);
    CHECK(f.owner.stats().recoveriesStarted == 0);
    f.tick(1);
    CHECK(f.owner.stats().recoveriesStarted == 1 && f.recovery.controller().attemptsBoot == 1);
    f.tick();
    CHECK(f.recovery.controller().backoffUs == 2*p.minimumIntervalUs);
    f.tick(f.recovery.controller().dueUs - f.now);
    f.tick();
    CHECK(f.recovery.controller().last.outcome == E::CanOutcome::FAILED);
    CHECK(f.owner.stats().recoveriesStarted == 2 && f.recovery.controller().attemptsWindow == 2);
    CHECK(f.recovery.controller().backoffUs == 4*p.minimumIntervalUs);
    f.tick(5*p.minimumIntervalUs);
    CHECK(f.owner.stats().recoveriesStarted == 2);
    p.enabled = false;
    CHECK(f.recovery.configure(p,f.now));
    f.tick(p.windowUs*100u);
    CHECK(f.owner.stats().recoveriesStarted == 2);
    p.enabled = true;
    CHECK(f.recovery.configure(p,f.now));
    f.wire.progress = O::RecoveryProgress::RETIRED;
    f.tick(1);
    CHECK(f.owner.stats().recoveriesStarted == 2);
    f.tick(p.minimumIntervalUs);
    f.tick();
    CHECK(f.owner.stats().recoveriesStarted == 3 && f.recovery.controller().last.outcome == E::CanOutcome::SUCCEEDED);
    CHECK(f.owner.receiveOverflow(f.now));
    f.tick(p.windowUs);
    f.tick(p.windowUs);
    CHECK(f.owner.stats().recoveriesStarted == 3);
    const auto op = f.send(E::CanCommandKind::RECOVER);
    CHECK(f.settle(op).outcome == E::CanOutcome::SUCCEEDED);
    CHECK(f.owner.stats().recoveriesStarted == 4 && f.recovery.controller().attemptsBoot == 3);
}
void ordinaryTimeoutAndFailedInstall() {
    scenario = "ordinary no response is not a controller cause";
    Fixture f;
    E::RecoverySchedule p;
    p.enabled = true;
    p.minimumIntervalUs = TICK;
    CHECK(f.recovery.configure(p,f.now));
    f.drive.answer = false;
    const auto read = f.send(E::CanCommandKind::READ_STATE);
    CHECK(f.settle(read).outcome == E::CanOutcome::FAILED);
    f.tick(2*LEAD);
    CHECK(f.owner.stats().recoveriesStarted == 0 && !f.recovery.controller().episode);
    f.installFailed = true;
    f.tick();
    f.tick();
    CHECK(f.owner.stats().recoveriesStarted == 1);
}
void standstillAndFaultDefault() {
    scenario = "a manual reconciliation consumes its own fresh ordinary read";
    Fixture f;
    auto stop = f.send(E::CanCommandKind::STOP);
    CHECK(f.settle(stop).outcome == E::CanOutcome::REFUSED);
    auto state = E::canRuntimeStatus(f.ingress);
    CHECK(state.axes[0].motionInhibited && !f.recovery.controller().episode);
    CHECK(!f.repairs.last.id.token && !f.drive.words);
    CHECK(f.owner.armSync(0x80,f.now));
    CHECK(!f.owner.nodeEditIdle(0,f.a.sequence()) && f.owner.nodeRepairIdle(0,f.a.sequence()));
    C::SyncWork sync;
    sync.available = true;
    sync.generation = 4;
    sync.expiresUs = f.now + LEAD;
    CHECK(C::makeSyncRequest(0x80,sync.frame));
    O::SyncRequestId syncId;
    CHECK(f.owner.admitSync(sync,f.now,syncId) == O::BusAdmission::ACCEPTED);
    CHECK(!f.owner.nodeRepairIdle(0,f.a.sequence()));
    CHECK(f.owner.cancelSync(syncId,f.now) && f.owner.syncResult(syncId));
    CHECK(f.owner.nodeRepairIdle(0,f.a.sequence()));
    CHECK(f.recovery.requestReconcile(0,f.nodes,f.now));
    CHECK(!f.recovery.requestReconcile(0,f.nodes,f.now));
    f.repairEnd();
    if (f.repairs.last.outcome != E::CanOutcome::SUCCEEDED)
        std::fprintf(stderr,"reconcile outcome %u token %llu reason %s\n",unsigned(f.repairs.last.outcome),
                     static_cast<unsigned long long>(f.repairs.last.id.token),f.repairs.lastStatus.msg);
    CHECK(f.repairs.last.outcome == E::CanOutcome::SUCCEEDED);
    CHECK(!E::canRuntimeStatus(f.ingress).axes[0].motionInhibited);
    CHECK(f.owner.syncResult(syncId) && f.owner.releaseSync(syncId));
    CHECK(!f.drive.words && !f.repairs.clearsBoot);
    CHECK(f.settle(f.send(E::CanCommandKind::STOP,false,2)).outcome == E::CanOutcome::REFUSED);
    f.drive.monitor |= L::MONITOR_RUNNING;
    f.drive.velocity = 22;
    CHECK(f.recovery.requestReconcile(0,f.nodes,f.now));
    f.repairEnd();
    CHECK(f.repairs.last.outcome == E::CanOutcome::FAILED && E::canRuntimeStatus(f.ingress).axes[0].motionInhibited);
}
void quickOnly() {
    scenario = "independent quick stop repeats, never HALT";
    for (unsigned fast = 0; fast < 2; ++fast) {
        Fixture f;
        auto p = *f.nodes.policy(0);
        p.quickStopRepeats = 1;
        p.retryBackoffUs = 4*TICK;
        f.set(p);
        f.writeThrough(0x6040,2,0x000f);
        f.readState(f.state,STATE_MASK | bit(L::StateBlock::FEEDBACK));
        E::StopPolicy stop;
        stop.deadlineUs = f.now + LEAD;
        stop.bestEffortDeadlineUs = stop.deadlineUs;
        stop.options.service = reads();
        stop.options.observationIntervalUs = TICK;
        CHECK(f.motion.setStopPrerequisites(f.state,stop));
        f.drive.abortIndex = 0x6040;
        f.drive.abortWord = fast ? 0x000b : 0x010f;
        const auto initial = f.send(E::CanCommandKind::STOP,fast != 0);
        const auto terminal = f.settle(initial);
        if (terminal.outcome != E::CanOutcome::FAILED || !terminal.nativeOperation)
            std::fprintf(stderr,"stop fast=%u result=%u native=%u status=%s\n",fast,unsigned(terminal.outcome),
                         unsigned(terminal.nativeOperation),terminal.status.msg);
        CHECK(terminal.outcome == E::CanOutcome::FAILED && terminal.nativeOperation);
        for (unsigned i = 0; i < 100; ++i) f.tick();
        if (fast) {
            CHECK(f.repairs.stopCount == 2);
            const auto& original = f.repairs.stops[0];
            const auto& repeat = f.repairs.stops[1];
            if (!repeat.nativeOperation) std::fprintf(stderr,"repeat refused: %s\n",f.repairs.lastStatus.msg);
            CHECK(original.id.token == initial.token && repeat.id.token != original.id.token);
            CHECK(repeat.repeatOf == original.id.token && repeat.nativeOperation && repeat.nativeOperation != original.nativeOperation);
            CHECK(repeat.outcome == E::CanOutcome::FAILED && original.uncertain == terminal.uncertain);
        } else CHECK(f.repairs.stopCount == 1 && !f.repairs.last.id.token);
    }
}
void competingIncident() {
    scenario = "overlapping work and a new inhibit generation";
    Fixture f;
    CHECK(f.settle(f.send(E::CanCommandKind::STOP)).outcome == E::CanOutcome::REFUSED);
    auto other = f.send(E::CanCommandKind::READ_STATE,false,2);
    CHECK(!f.recovery.requestReconcile(0,f.nodes,f.now));
    CHECK(f.settle(other).outcome == E::CanOutcome::SUCCEEDED);
    CHECK(f.recovery.requestReconcile(0,f.nodes,f.now));
    f.tick();
    CHECK(f.repairs.pending.token && f.repairs.stage == E::RepairStage::READ);
    const uint32_t first = E::canRuntimeAxisStatus(f.ingress,0).inhibitGeneration;
    const auto stop = f.send(E::CanCommandKind::STOP,false,3);
    CHECK(f.settle(stop).outcome == E::CanOutcome::REFUSED);
    f.repairEnd();
    const auto axis = E::canRuntimeAxisStatus(f.ingress,0);
    CHECK(axis.motionInhibited && axis.inhibitGeneration > first && f.repairs.last.outcome != E::CanOutcome::SUCCEEDED);
}
void abandonedRepeatHasIndependentReadBudget() {
    scenario = "held repeat expires, fresh read can still reconcile";
    Fixture f;
    auto p = *f.nodes.policy(0);
    p.automaticReconcile = true;
    p.quickStopRepeats = 1;
    p.retryBackoffUs = LEAD*2;
    f.set(p);
    f.writeThrough(0x6040,2,0x000f);
    f.readState(f.state,STATE_MASK | bit(L::StateBlock::FEEDBACK));
    E::StopPolicy stop;
    stop.deadlineUs = f.now + LEAD;
    stop.options.service = reads();
    stop.options.observationIntervalUs = TICK;
    CHECK(f.motion.setStopPrerequisites(f.state,stop));
    f.drive.abortIndex = 0x6040;
    CHECK(f.settle(f.send(E::CanCommandKind::STOP,true)).outcome == E::CanOutcome::FAILED);
    CHECK(f.repairs.stage == E::RepairStage::REPEAT);
    f.tick(LEAD);
    f.repairEnd();
    CHECK(f.repairs.stopCount == 1 && f.repairs.last.outcome == E::CanOutcome::SUCCEEDED);
    CHECK(!E::canRuntimeAxisStatus(f.ingress,0).motionInhibited);
}
void uncertainMoveStartsOneStop() {
    scenario = "one uncertain move, one automatic quick stop and a distinct standstill read";
    Fixture f;
    auto p = *f.nodes.policy(0);
    p.automaticReconcile = true;
    f.set(p);
    f.readIdentity();
    f.writeThrough(0x6040,2,0x000f);
    f.readState(f.state,STATE_MASK | bit(L::StateBlock::FEEDBACK));
    auto opts = options();
    opts.maximumAgeUs = 0;
    opts.observationIntervalUs = 50000;
    CHECK(f.motion.setMovePrerequisites(f.state,f.identity,evidence(),profile(),nullptr,f.moveOptions(opts)));
    E::CanCommand c;
    c.id.requestId = 97;
    c.kind = E::CanCommandKind::MOVE_ABSOLUTE;
    c.binding = f.live.channel.binding;
    c.targetSteps = 16000;
    c.speedRpm = 120;
    c.deadlineUs = f.now + LEAD;
    E::CanIdentity id;
    f.drive.travelReads = 100000;
    CHECK(E::canRuntimeSubmit(f.ingress,c,f.now,id) == E::CanAdmission::ACCEPTED);
    const auto original = f.settle(id);
    CHECK(original.uncertain && f.drive.edges == 1);
    for (unsigned i = 0; i < 1800 && !f.repairs.stopCount; ++i) f.tick();
    CHECK(f.repairs.stopCount == 1);
    // The test server's released latch can settle on a later read. Supply that separate
    // physical observation; neither command acceptance nor a written stop establishes it.
    for (unsigned i = 0; i < 1800 && f.drive.lastWord != 0x000b; ++i) f.tick();
    CHECK(f.drive.lastWord == 0x000b);
    f.drive.monitor &= uint16_t(~L::MONITOR_RUNNING);
    f.drive.velocity = 0;
    f.repairEnd();
    CHECK(f.repairs.stops[0].nativeOperation && f.repairs.last.id.token != f.repairs.stops[0].id.token);
    CHECK(f.repairs.last.outcome == E::CanOutcome::SUCCEEDED && !E::canRuntimeAxisStatus(f.ingress,0).motionInhibited);
    CHECK(f.drive.edges == 1);
}
void faultLimits() {
    scenario = "one qualified alarm clear per incident and configured allowance";
    Fixture f;
    bool fault = true;
    E::CanRuntimeMotion::Board board;
    board.context = &fault;
    board.fault = [](void* p, const M::Binding&){return *static_cast<bool*>(p);};
    f.backend.setBoard(board);
    f.drive.errorCode = 0xff05;
    f.drive.monitor = L::MONITOR_RELEASED | L::MONITOR_ALARM;
    f.tick();
    CHECK(f.repairs.stage == E::RepairStage::IDLE && !f.repairs.clearsBoot);
    auto p = *f.nodes.policy(0);
    p.automaticFaultClear = true;
    p.faultClearWindowUs = LEAD;
    p.faultClearPerBoot = p.faultClearPerWindow = 1;
    f.set(p);
    f.tick();
    CHECK(f.repairs.clearEvidenceNeeded && !f.repairs.clearsBoot && !f.drive.words);
    L::ActionOptions options;
    options.service = reads();
    options.maximumAgeUs = p.standstillAgeUs;
    options.observationIntervalUs = TICK;
    const uint8_t mask = uint8_t(ENABLE_MASK | bit(L::StateBlock::ERROR_HISTORY));
    CHECK(f.recovery.requestIncident(0,f.nodes,f.now));
    CHECK(!f.recovery.requestIncident(0,f.nodes,f.now));
    f.tick();
    f.repairEnd();
    CHECK(f.repairs.clearsBoot == 1 && f.repairs.clearsWindow == 1);
    CHECK(f.repairs.last.nativeOperation && f.repairs.last.outcome == E::CanOutcome::SUCCEEDED);
    CHECK(f.drive.words == 2 && f.drive.lastWord == 0 && !f.drive.edges);
    fault = false;
    f.tick();
    fault = true;
    f.drive.monitor |= L::MONITOR_ALARM;
    f.readState(f.state,mask);
    CHECK(f.motion.setClearPrerequisites(f.state,options));
    f.tick();
    CHECK(f.repairs.clearsBoot == 1 && f.repairs.stage == E::RepairStage::IDLE && f.drive.words == 2);
    f.tick(2*LEAD);
    CHECK(!f.repairs.clearsWindow && f.repairs.clearsBoot == 1 && f.drive.words == 2);
}
void conflictingEmergencyBlocksClear() {
    scenario = "a retained FF05 cannot override a different emergency on the same axis";
    for (uint16_t code : {0xff05, 0xff01, 0x8100}) {
        Fixture f;
        auto p = *f.nodes.policy(0);
        p.automaticFaultClear = true;
        f.set(p);
        f.drive.errorCode = 0xff05;
        f.drive.monitor = L::MONITOR_RELEASED | L::MONITOR_ALARM;
        f.later(emcyFrame(1, code));
        f.tick();
        CHECK(f.services.node(0)->emcy.errorCode == code);
        CHECK(f.recovery.requestIncident(0, f.nodes, f.now));
        f.repairEnd();
        unsigned writes = 0;
        for (unsigned i = 0; i < f.wire.sentCount; ++i) {
            const auto& frame = f.wire.sent[i];
            if (frame.id == 0x601 && frame.data[0] == 0x2b) {
                CHECK(frameIndex(frame) == 0x6040 && frameValue(frame) == (writes ? 0u : 0x80u));
                ++writes;
            }
        }
        if (code == 0xff05) {
            CHECK(writes == 2 && f.repairs.last.outcome == E::CanOutcome::SUCCEEDED);
            continue;
        }
        if (writes)
            std::fprintf(stderr, "EMCY %04x, 603F=FF05, %u controlword writes\n", unsigned(code), writes);
        CHECK(!writes);
        CHECK(!f.drive.words && !f.drive.edges);
        CHECK(f.repairs.last.outcome == E::CanOutcome::REFUSED);
        CHECK(!f.repairs.last.nativeOperation && !std::strcmp(f.repairs.lastStatus.msg, "alarm_emcy_conflict"));
        CHECK(f.repairs.clearsBoot == 1 && f.repairs.clearsWindow == 1);
        CHECK(!f.recovery.requestIncident(0, f.nodes, f.now));
        f.tick(LEAD);
        CHECK(!f.drive.words && !f.repairs.incidentRead && f.repairs.stage == E::RepairStage::IDLE);
        CHECK(f.services.node(0)->emcy.errorCode == code);
    }
}
void incidentHistoryIsNeverRepeated() {
    scenario = "an explicit history acquisition gets no repeat permission";
    Fixture f;
    E::CanRuntimeMotion::Board board;
    board.fault = [](void*, const M::Binding&) { return true; };
    f.backend.setBoard(board);
    auto p = *f.nodes.policy(0);
    p.readRetries = 3;
    p.automaticFaultClear = true;
    f.set(p);
    f.tick();
    f.drive.silentIndex = 0x1003;
    CHECK(f.recovery.requestIncident(0,f.nodes,f.now));
    f.repairEnd();
    unsigned history = 0;
    for (unsigned i = 0; i < f.wire.sentCount; ++i) {
        const auto& frame = f.wire.sent[i];
        if (frame.id == 0x601 && frame.data[0] == 0x40 && frame.data[1] == 3 && frame.data[2] == 0x10) ++history;
    }
    CHECK(history == 1 && f.repairs.last.outcome == E::CanOutcome::FAILED);
    CHECK(!f.repairs.clearsBoot && !f.drive.words && !f.drive.edges);
}
void unresolvedRouteProbe() {
    scenario = "the repair loop probes a Degraded node's unresolved route until it returns";
    Fixture f;
    auto p = *f.nodes.policy(0);
    p.probeIntervalUs = 20 * TICK;
    p.responseTimeoutUs = 10000;
    f.set(p);
    const E::NodeStatus& node = *f.nodes.status(0);
    // Uploads other than the reuse markers 1000:00 and 1018:xx.
    const auto ordinary = [&f]() {
        unsigned n = 0;
        for (unsigned i = 0; i < f.wire.sentCount; ++i) {
            const auto& frame = f.wire.sent[i];
            const uint16_t index = uint16_t(frame.data[1] | (uint16_t(frame.data[2]) << 8));
            n += frame.id == 0x601 && frame.data[0] == 0x40 && index != 0x1000 && index != 0x1018;
        }
        return n;
    };
    f.drive.answer = false;
    CHECK(f.settle(f.send(E::CanCommandKind::READ_STATE)).outcome == E::CanOutcome::FAILED);
    const unsigned sent = ordinary();
    for (unsigned i = 0; i < 1500 && node.misses < 2; ++i) f.tick();
    CHECK(node.presence == E::Presence::DEGRADED && f.services.unresolved(0) && !node.resyncPending);
    // Still absent: the loop's marker probe is one more miss, never a repeat of the read.
    for (unsigned i = 0; i < 1500 && node.misses < 3; ++i) f.tick();
    CHECK(node.misses == 3 && f.transfers[0].report().probe && f.transfers[0].report().marker);
    CHECK(node.presence == E::Presence::DEGRADED && f.services.unresolved(0) && ordinary() == sent);
    // Ordinary work stays refused before it is sent.
    CHECK(f.settle(f.send(E::CanCommandKind::READ_STATE,false,2)).outcome == E::CanOutcome::REFUSED);
    CHECK(ordinary() == sent);
    f.drive.answer = true;
    for (unsigned i = 0; i < 1500 && (node.presence != E::Presence::ONLINE || f.services.unresolved(0)); ++i) f.tick();
    uint64_t when = 0;
    uint32_t suppressed = 0;
    CHECK(node.presence == E::Presence::ONLINE && !f.services.unresolved(0) && node.misses == 3);
    const E::TransferReport& probe = f.transfers[0].report();
    CHECK(probe.probe && probe.marker && probe.attempts[0].index == 0x1018);
    CHECK(probe.count == 1 && probe.attempts[0].outcome == C::SdoOutcome::SUCCESS);
    CHECK(f.nodes.eventTiming(0,E::SupervisorEventKind::RETURNED,when,suppressed));
    // The probe repeated nothing and wrote nothing. Its reopening retired the node's reservations,
    // so further work follows the application's next explicit selection.
    CHECK(node.acceptedCorrelation && ordinary() == sent && !f.drive.words && !f.drive.edges);
}
void runtimeResponseAfterBoot() {
    scenario = "runtime presence requires a capture after the boot boundary";
    Fixture f;
    f.keepQuarantine();
    f.later(frame(0x701, 1));
    f.tick();
    const uint64_t boundary = f.now;
    CHECK(f.services.node(0)->strictBoundary && f.services.node(0)->boundaryUs == boundary);
    const auto reply = OwnerRig::uploadReply4(0x581, 0x1000, 0, 1);
    f.wire.push(reply, boundary, f.owner.controllerEpoch());
    f.tick();
    const auto stale = E::canRuntimeStatus(f.ingress).axes[0];
    CHECK(stale.responseUs == f.now && !stale.responseKnown);
    f.later(reply);
    f.tick();
    const auto current = E::canRuntimeStatus(f.ingress).axes[0];
    CHECK(current.responseKnown && current.responseUs == f.now);
    CHECK(f.services.unresolved(0) && !f.wire.sentCount);
}
void exhaustedProbeSchedule() {
    scenario = "a due probe cannot send an excluded marker or bypass Stopped";
    Fixture f;
    auto p = *f.nodes.policy(0);
    p.probeIntervalUs = 80 * TICK;
    p.responseTimeoutUs = 10000;
    f.set(p);
    const auto binding = f.live.channel.binding;
    O::SdoReuse reuse;
    reuse.markerCount = 3; // The lost read and three lost markers fill the retained list.
    CHECK(f.owner.setSdoReuse(binding, reuse, f.now));
    const auto& node = *f.nodes.status(0);
    f.drive.answer = false;
    CHECK(f.settle(f.send(E::CanCommandKind::READ_STATE)).outcome == E::CanOutcome::FAILED);
    for (unsigned i = 0; i < 1000 && node.misses < 4; ++i) f.tick();
    CHECK(node.misses == 4 && node.presence == E::Presence::DEGRADED && !node.reuseStopped);
    CHECK(f.owner.markerPairsExhausted(binding) && f.wire.sentCount == 8);
    CHECK(uploadAt(f, 2, 0x1000) && uploadAt(f, 4, 0x1018, 1) && uploadAt(f, 6, 0x1018, 2));
    CHECK(f.sentAt[6] - f.sentAt[4] == p.probeIntervalUs);
    for (unsigned i = 0; i < 8; i += 2) {
        const auto& request = f.wire.sent[i];
        CHECK(request.id == 0x601 && request.data[0] == 0x40);
        CHECK(OwnerRig::isTimeoutAbort(f.wire.sent[i + 1], 0x601,
                                      frameIndex(request), request.data[3]));
    }

    f.drive.answer = true;
    auto heartbeat = frame(0x701, 1);
    heartbeat.data[0] = 5;
    f.later(heartbeat);
    f.tick(5 * p.probeIntervalUs);
    CHECK(node.presence == E::Presence::ONLINE && f.services.unresolved(0));
    CHECK(f.owner.markerPairsExhausted(binding) && !node.reuseStopped && !node.resyncPending);
    CHECK(!f.nodes.probeDue(0, f.now + p.probeIntervalUs - 1));
    CHECK(f.nodes.probeDue(0, f.now + p.probeIntervalUs));
    f.tick(p.probeIntervalUs);
    CHECK(f.wire.sentCount == 8 && !f.transfers[0].busy() && node.misses == 4);

    // A boot retires the pairs. The next scheduled probe still needs NMT eligibility.
    const auto generation = node.nodeGeneration;
    heartbeat.data[0] = 0;
    f.later(heartbeat);
    f.tick();
    CHECK(node.nodeGeneration != generation && node.presence == E::Presence::ONLINE);
    CHECK(node.lastSeenUs == f.now && f.services.node(0)->boundaryUs == f.now);
    CHECK(!f.owner.markerPairsExhausted(binding) && f.services.unresolved(0));
    heartbeat.data[0] = 4;
    f.later(heartbeat);
    f.tick(p.probeIntervalUs);
    CHECK(f.wire.sentCount == 8 && !f.transfers[0].busy());
    const auto next = f.now + p.probeIntervalUs;
    heartbeat.data[0] = 5;
    f.later(heartbeat);
    f.tick(p.probeIntervalUs - 1);
    CHECK(f.wire.sentCount == 8 && !f.transfers[0].busy());
    f.tick(1);
    CHECK(f.now == next && f.transfers[0].busy());
    f.tick();
    CHECK(f.wire.sentCount == 9 && uploadAt(f, 8, 0x1000));
    f.tick();
    CHECK(!f.services.unresolved(0) && !node.acceptedCorrelation && !node.repeats);
    CHECK(f.wire.sentCount == 9 && !f.repairs.clearsBoot && !f.owner.stats().recoveriesStarted);
}
// Backlog S59 (S2 bench, image P, 2026-12-11): after an unplug and one link-watch restart, a TX expiry stayed pending
// for the next restart. With the schedule disabled, the bench default, nothing takes it, and its open episode kept the
// executor busy for the rest of the boot: `u` answered console=kept:runtime while both nodes answered, until an
// explicit `recover`. Such a cause stays reported, holds no executor work and starts nothing by itself. Here the
// pending TX expiry comes from one stuck frame; how it was left pending does not matter to the rule.
void unscheduledCauseHoldsNoWork() {
    scenario = "a cause only an explicit recovery retires stays reported and holds no work";
    Fixture f;
    CHECK(!f.recovery.policy().enabled && f.backend.idle());
    const unsigned first = f.wire.sentCount;
    // A frame the controller keeps (the unplugged connector) and the adapter cannot retire.
    f.holdAdapter();
    f.wire.retirement = false;
    const auto read = f.send(E::CanCommandKind::READ_STATE);
    for (unsigned i = 0; i < 1500 && !f.owner.pendingRecoveryCauses().txExpired; ++i) f.tick();
    CHECK(f.owner.pendingRecoveryCauses().txExpired);
    f.wire.retirement = true;
    f.releaseAdapter(first, true);
    f.settle(read);
    for (unsigned i = 0; i < 3000 && !f.backend.idle(); ++i) f.tick();
    CHECK(f.backend.idle() && f.recovery.controller().episode);
    CHECK(f.owner.pendingRecoveryCauses().txExpired && f.owner.stats().recoveriesStarted == 0);
    CHECK(f.backend.detachConsole());
    // Detached (espCanDetach's default executor), nothing is serviced on the console's behalf and nothing restarts.
    f.runtime = nullptr;
    for (unsigned i = 0; i < 200; ++i) f.tick(10 * TICK);
    CHECK(f.owner.stats().recoveriesStarted == 0 && f.owner.pendingRecoveryCauses().txExpired);
    // A reopened console's executor inherits the open episode: still no attempt while the schedule stays disabled,
    E::CanRuntimeMotion reopened(f.console, f.owner, f.ingress, f.job);
    reopened.attachRepair(f.nodes, f.recovery, f.transfers, f.services, &f,
                          [](void* p) { return static_cast<Fixture*>(p)->installFailed; });
    f.runtime = &reopened;
    for (unsigned i = 0; i < 200; ++i) f.tick(10 * TICK);
    CHECK(f.owner.stats().recoveriesStarted == 0 && f.recovery.controller().episode && reopened.idle());
    // and once it is enabled, one attempt after the full minimum interval (no catch-up), dispatched and taken by the
    // new executor. The executor holds the attempt until its terminal is taken.
    E::RecoverySchedule p;
    p.enabled = true;
    p.minimumIntervalUs = 10 * TICK;
    CHECK(f.recovery.configure(p, f.now));
    CHECK(!reopened.idle());
    const uint64_t due = f.recovery.controller().dueUs;
    CHECK(due == f.now + p.minimumIntervalUs);
    f.tick(due - f.now - 1);
    CHECK(f.owner.stats().recoveriesStarted == 0 && !reopened.idle());
    for (unsigned i = 0; i < 100 && f.recovery.controller().episode; ++i) {
        f.tick();
        CHECK(!f.recovery.controller().episode || !reopened.idle());
    }
    CHECK(f.owner.stats().recoveriesStarted == 1 && f.recovery.controller().last.outcome == E::CanOutcome::SUCCEEDED);
    CHECK(!f.recovery.controller().episode && !f.owner.pendingRecoveryCauses().txExpired);
    for (unsigned i = 0; i < 3000 && !reopened.idle(); ++i) f.tick();
    CHECK(reopened.idle());
}
// An enabled schedule still holds the executor for its open episode, also through a backoff and a spent window,
// until the attempt's terminal is taken. Once the boot budget is spent only an explicit recovery remains: the
// episode and cause stay reported and the executor holds nothing.
void scheduledRestartHoldsTheExecutor() {
    scenario = "an enabled schedule holds the executor until its boot budget is spent";
    Fixture f;
    E::RecoverySchedule p;
    p.enabled = true;
    p.minimumIntervalUs = 10 * TICK;
    p.maximumBackoffUs = 40 * TICK;
    p.windowUs = 400 * TICK;
    p.attemptsPerWindow = 1;
    p.attemptsPerBoot = 2;
    CHECK(f.recovery.configure(p, f.now));
    CHECK(f.backend.idle());
    f.wire.progress = O::RecoveryProgress::FAILED;
    CHECK(f.owner.receiveOverflow(f.now));
    f.tick();
    CHECK(f.recovery.controller().episode && !f.backend.idle());
    // Nothing but the owed restart: no queued command or result, no typed work, transfer or lane repair.
    const auto held = [&f]() {
        const auto stats = E::canRuntimeStats(f.ingress);
        return !f.backend.idle() && !stats.command.depth && !stats.results.depth && !f.backend.pendingTyped() &&
               !f.transfers[0].busy() && f.repairs.stage == E::RepairStage::IDLE;
    };
    // Backoff before the first attempt: only the owed restart holds the executor.
    f.tick(f.recovery.controller().dueUs - f.now - 1);
    CHECK(f.owner.stats().recoveriesStarted == 0 && held());
    f.tick(1);
    CHECK(f.owner.stats().recoveriesStarted == 1 && !f.backend.idle());
    for (unsigned i = 0; i < 100 && f.recovery.controller().last.outcome == E::CanOutcome::PENDING; ++i) {
        CHECK(!f.backend.idle());
        f.tick();
    }
    CHECK(f.recovery.controller().last.outcome == E::CanOutcome::FAILED && f.recovery.controller().attemptsWindow == 1);
    // The window is spent, the boot budget is not: the next attempt is only delayed.
    f.tick(p.windowUs / 2);
    CHECK(f.owner.stats().recoveriesStarted == 1 && held() && !f.backend.detachConsole());
    for (unsigned i = 0; i < 3000 && f.owner.stats().recoveriesStarted < 2; ++i) {
        CHECK(!f.backend.idle());
        f.tick(TICK);
    }
    CHECK(f.owner.stats().recoveriesStarted == 2);
    for (unsigned i = 0; i < 100 && f.recovery.controller().attemptsBoot == 2 &&
                         f.recovery.controller().last.outcome == E::CanOutcome::PENDING; ++i) {
        CHECK(!f.backend.idle());
        f.tick();
    }
    CHECK(f.recovery.controller().last.outcome == E::CanOutcome::FAILED && f.recovery.controller().attemptsBoot == 2);
    for (unsigned i = 0; i < 3000 && !f.backend.idle(); ++i) f.tick();
    CHECK(f.backend.idle() && f.recovery.controller().episode && f.owner.pendingRecoveryCauses().receiveLost);
    f.tick(10 * p.windowUs);
    CHECK(f.owner.stats().recoveriesStarted == 2 && f.backend.idle() && f.backend.detachConsole());
}
}
int main() {
    boundedController();
    ordinaryTimeoutAndFailedInstall();
    standstillAndFaultDefault();
    quickOnly();
    competingIncident();
    abandonedRepeatHasIndependentReadBudget();
    uncertainMoveStartsOneStop();
    faultLimits();
    conflictingEmergencyBlocksClear();
    incidentHistoryIsNeverRepeated();
    unresolvedRouteProbe();
    runtimeResponseAfterBoot();
    exhaustedProbeSchedule();
    unscheduledCauseHoldsNoWork();
    scheduledRestartHoldsTheExecutor();
    std::printf("%u supervisor recovery checks\n", checks);
}
