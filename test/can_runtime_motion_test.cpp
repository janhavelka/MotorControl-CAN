// SPDX-License-Identifier: MIT
// Real owner, sessions, native move profile and shared console on the host-only synthetic server.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
static unsigned checks = 0;
static bool asyncTraffic = false;
static const char* scenario = "runtime motion";
#define CHECK(c) do { ++checks; if (!(c)) { std::fprintf(stderr,"%s:%d: %s [%s]\n",__FILE__,__LINE__,#c,scenario); std::abort(); } } while (false)
#include "CanRuntimeMotion.h"
#include "HeadlessJob.h"
#include "HardwareWatchdog.h"
#include "SelectedAxis.h"
#include "NodeSupervisor.h"
#include "SupervisorRecovery.h"
#include "SupervisedTransfer.h"
#include "support/MoveRig.h"

namespace {
using namespace MoveRig;
struct Fixture : Rig {
    struct Output {
        bool blocked = false;
        std::string text;
        E::ProbeCallbacks callbacks() {
            E::ProbeCallbacks cb;
            cb.context = this;
            cb.writeByte = [](void* p, uint8_t byte) {
                auto& out = *static_cast<Output*>(p);
                if (out.blocked) return false;
                out.text += char(byte);
                return true;
            };
            return cb;
        }
    } output;
    E::ProbePlatform platform;
    E::ProbeApp app;
    L::ReadTarget live, second;
    E::ProbeMotion motion, other;
    E::ProbeConsole console;
    E::CanRuntimeDetail::IngressState ingress;
    E::HeadlessJob job;
    E::CanRuntimeMotion executor;
    explicit Fixture(bool pair = false) : Rig(pair), platform(output.callbacks()), app(owner,platform), live(current()), second(pair ? current(2) : live),
                motion(app,owner,a,live,one.coordinates,one.witness), other(app,owner,two.a,second,two.coordinates,two.witness), console(app,owner,platform),
                job(ingress), executor(console,owner,ingress,job) {
        CHECK(E::canRuntimeConfigure(ingress,E::CanRuntimeHooks()));
        CHECK(app.select(live) && app.openAxis(a,live,L::SettingsModel::CL86_C,now));
        CHECK(console.attachMotion(motion));
        if (pair) {
            CHECK(app.openAxis(two.a,second,L::SettingsModel::CL86_C,now));
            CHECK(console.attachMotion(other));
        }
    }
    void arm(unsigned node = 1) {
        auto& selected = axis(node);
        readIdentity(node);
        writeThrough(0x6040,2,0x000f,node);
        readState(selected.state,STATE_MASK | bit(L::StateBlock::FEEDBACK),node);
        L::MoveOptions guard = options();
        guard.maximumAgeUs = 0;
        CHECK((node == 1 ? motion : other).setMovePrerequisites(selected.state,selected.identity,evidence(),profile(),nullptr,moveOptions(guard,node)));
    }
    void tick() {
        step();
        platform.service();
        console.service(now);
        CHECK(E::canRuntimeService(ingress,executor.executor(),now));
    }
    void line(const char* text) {
        while (*text) console.feed(uint8_t(*text++),now);
        console.feed('\n',now);
    }
    E::CanCommand move() const {
        E::CanCommand cmd;
        cmd.id.requestId = 1;
        cmd.kind = E::CanCommandKind::MOVE_ABSOLUTE;
        cmd.binding = live.channel.binding;
        cmd.targetSteps = 16000;
        cmd.speedRpm = 120;
        cmd.deadlineUs = now+LEAD;
        return cmd;
    }
};
void supervisedConsoleAndAdmission() {
    Fixture r;
    E::NodeSupervisorSlot rows[E::CAN_RUNTIME_AXES];
    E::SupervisorEvent events[8];
    E::SupervisorRepairSlot repairs[E::CAN_RUNTIME_AXES];
    E::SupervisedTransfer transfers[E::CAN_RUNTIME_AXES];
    E::NodeSupervisor nodes(r.owner,r.services,rows,E::CAN_RUNTIME_AXES,events,8);
    E::SupervisorRecovery recovery(r.owner,r.ingress,repairs,E::CAN_RUNTIME_AXES);
    r.executor.attachRepair(nodes,recovery,transfers,r.services);
    r.tick();
    const auto command = [&](const char* line, const char* expected) {
        r.output.text.clear();
        r.line(line);
        for (unsigned i = 0; i < 500; ++i) r.tick();
        if (r.output.text.find(expected) == std::string::npos)
            std::fprintf(stderr,"command %s expected %s, got %s\n",line,expected,r.output.text.c_str());
        CHECK(r.output.text.find(expected) != std::string::npos);
    };
    command("@1 repair status 0","\"configured\":true");
    CHECK(r.output.text.find("\"status\":\"OK\"") != std::string::npos);
    command("@2 repair set 0 motion-retries 1","invalid_policy_field_or_value");
    command("@3 repair set 0 enabled 0","\"staged\":true");
    command("@4 repair get 0 enabled","\"value\":1");
    command("@5 repair get 0 enabled staged","\"value\":0");
    command("@6 repair apply 0","\"applied\":true");
    command("@7 repair status 0","\"presence\":\"disabled\"");
    E::CanIdentity id;
    CHECK(E::canRuntimeSubmit(r.ingress,r.move(),r.now,id) == E::CanAdmission::UNAVAILABLE);
    auto stop = r.move();
    stop.kind = E::CanCommandKind::STOP;
    CHECK(E::canRuntimeSubmit(r.ingress,stop,r.now,id) == E::CanAdmission::UNAVAILABLE);
    // Host-side link policy still reaches the owner while the gate is closed: `reuse accept` is the way back
    // after a long absence stopped reuse (S2 2026-12-10: refused node_unavailable). The owner refuses this one
    // itself, since no contradicting traffic stopped reuse here.
    command("@71 reuse","\"reuse_policy\"");
    command("@72 reuse accept","\"error\":\"refused\"");
    command("@73 txlifetime","\"tx_lifetime_us\"");
    command("@8 repair set 0 enabled 1","\"staged\":true");
    command("@9 repair apply 0","\"applied\":true");
    command("@10 repair schedule enabled","\"value\":0");
    command("@11 repair schedule attempts-per-window 0","invalid_or_busy_schedule");
    command("@12 repair queue results","\"high_water\":");
    command("@13 repair transfer 0 0","attempt_out_of_range");
}
void retainedBoardRefusal() {
    Fixture r;
    r.arm();
    uint64_t cap = UINT64_MAX;
    E::CanRuntimeMotion::Board board;
    board.context = &cap;
    board.check = [](void* context, const E::CanCommand&, const E::ConsoleLine*, uint64_t, uint64_t& guardUs) {
        guardUs = *static_cast<const uint64_t*>(context);
        return guardUs ? "arming_age_us" : "bench_motion_budget_spent";
    };
    r.executor.setBoard(board);
    for (unsigned i = 0; i < 2; ++i) {
        auto command = r.move();
        command.id.requestId += i;
        E::CanIdentity id;
        CHECK(E::canRuntimeSubmit(r.ingress, command, r.now, id) == E::CanAdmission::ACCEPTED);
        r.tick();
        cap = 0;
        E::CanTerminal result;
        CHECK(E::canRuntimeTake(r.ingress, id, result));
        CHECK(result.outcome == E::CanOutcome::REFUSED && !result.uncertain && !result.nativeOperation);
        CHECK(result.guardUs == (i ? 0 : UINT64_MAX));
        CHECK(!std::strcmp(result.status.msg, i ? "bench_motion_budget_spent" : "arming_age_us"));
    }
    cap = UINT64_MAX;
    E::JobStep move;
    move.action = E::JobAction::MOVE_TO;
    move.speedRpm = 120;
    move.targetSteps = 16000;
    CHECK(r.job.load(&move, 1) && r.job.start(r.now));
    for (unsigned i = 0; i < 20; ++i) r.tick();
    const auto& job = r.job.status();
    CHECK(job.state == E::JobState::WAITING && job.terminal == E::CanOutcome::REFUSED);
    CHECK(job.guardUs == cap && !std::strcmp(job.terminalStatus.msg, "arming_age_us"));
    r.executor.setBoard(E::CanRuntimeMotion::Board());
    r.line("@44 job status");
    for (unsigned i = 0; i < 500; ++i) r.tick();
    CHECK(r.output.text.find("\"guard_us\":\"18446744073709551615\",\"terminal_error\":\"arming_age_us\"") != std::string::npos);
}
void retainedNativeAgeRefusal() {
    Fixture r;
    r.arm();
    M::TimingPolicy policy;
    policy.responseTimeoutUs = RESPONSE;
    policy.moveAgeUs = 1;
    CHECK(r.owner.setTiming(r.live.channel.binding, policy, r.now));
    E::CanIdentity id;
    CHECK(E::canRuntimeSubmit(r.ingress, r.move(), r.now, id) == E::CanAdmission::ACCEPTED);
    r.tick();
    E::CanTerminal result;
    CHECK(E::canRuntimeTake(r.ingress, id, result));
    CHECK(result.outcome == E::CanOutcome::REFUSED && result.guardUs == 1 && !result.nativeOperation);
    CHECK(std::strstr(result.status.msg, "maximumAgeUs exceeded"));
}
void retainedRealMoveWithBlockedOutput() {
    Fixture r;
    r.arm();
    r.output.blocked = true;
    r.line("@5 caps");
    r.line("@6 version");
    const auto work = r.move();
    E::CanIdentity id;
    CHECK(E::canRuntimeSubmit(r.ingress,work,r.now,id) == E::CanAdmission::ACCEPTED);
    E::CanTerminal terminal;
    for (unsigned i=0; i<500 && !E::canRuntimeInspect(r.ingress,id,terminal); ++i) r.tick();
    if (terminal.outcome != E::CanOutcome::SUCCEEDED) std::fprintf(stderr,"terminal %u %s\n",unsigned(terminal.outcome),terminal.status.msg);
    CHECK(terminal.outcome == E::CanOutcome::SUCCEEDED && terminal.nativeOperation && !terminal.uncertain);
    CHECK(r.drive.target == 16000);
    CHECK(!r.motion.retained() && r.output.text.empty());
    CHECK(E::canRuntimeInspect(r.ingress,id,terminal));
    E::CanIdentity wrong = id;
    ++wrong.token;
    CHECK(!E::canRuntimeTake(r.ingress,wrong,terminal));
    CHECK(E::canRuntimeTake(r.ingress,id,terminal));
    CHECK(!E::canRuntimeTake(r.ingress,id,terminal));
    r.output.blocked=false;
    for (unsigned i=0;i<1000;++i) r.tick();
    CHECK(r.output.text.find("\"id\":5")!=std::string::npos && r.output.text.find("\"id\":6")!=std::string::npos);
}
void queuedGroupKeepsItsOriginalMembers(bool consoleLine) {
    if (C::SdoClient::CHANNELS < 2) return;
    Fixture r(true);
    E::GroupStopMember rows[2];
    E::GroupStop group(r.app, r.owner, rows, 2);
    CHECK(r.console.attachGroupStop(group));
    r.arm(1);
    r.arm(2);
    E::StopPolicy policy;
    policy.deadlineUs = r.now + LEAD;
    policy.options.service = reads();
    policy.options.observationIntervalUs = 1000;
    CHECK(r.other.setStopPrerequisites(r.two.state, policy));
    r.tick(); // Publish the two original bindings before group ingress.
    E::CanIdentity ticket;
    if (consoleLine) {
        r.line("@23 stop all normal");
    } else {
        auto command = r.move();
        command.kind = E::CanCommandKind::GROUP_STOP;
        CHECK(E::canRuntimeSubmit(r.ingress, command, r.now, ticket) == E::CanAdmission::ACCEPTED);
    }
    const auto first = r.live.channel.binding.logicalAxisId;
    const auto second = r.second.channel.binding.logicalAxisId;
    CHECK(r.console.detachMotion(first));
    const unsigned start = r.wire.sentCount;
    r.tick();
    CHECK(group.memberCount() == 2);
    CHECK(group.member(0)->logicalAxisId == first && !group.member(0)->accepted && group.member(0)->finished);
    CHECK(group.member(1)->logicalAxisId == second && group.member(1)->accepted);
    CHECK(!r.console.detachMotion(second));
    for (unsigned i = 0; i < 300; ++i) r.tick();
    CHECK(!downloadsFrom(r, start, 0x6040, 1) && downloadsFrom(r, start, 0x6040, 2) == 1);
    if (consoleLine) {
        CHECK(r.output.text.find("\"axis_count\":2") != std::string::npos);
    } else {
        E::CanTerminal result;
        CHECK(E::canRuntimeTake(r.ingress, ticket, result));
        CHECK(result.outcome == E::CanOutcome::FAILED && result.affectedMask == 3 && result.checkedMask == 2);
        CHECK(r.console.detachMotion(second));
    }
}
void typedReadRetainsOwnerRefusal() {
    Fixture r;
    auto read = r.move();
    read.kind = E::CanCommandKind::READ_STATE;
    E::CanIdentity id;
    CHECK(E::canRuntimeSubmit(r.ingress, read, r.now, id) == E::CanAdmission::ACCEPTED);
    r.tick();
    CHECK(r.app.readContext().state == M::ReadState::ACTIVE);
    const auto sent = r.wire.sentCount;
    M::Frame stopped = frame(0x701, 1);
    stopped.data[0] = 4;
    r.wire.push(stopped, r.now, r.owner.controllerEpoch());
    CHECK(r.app.service(r.now));
    r.tick();
    E::CanTerminal result;
    CHECK(E::canRuntimeTake(r.ingress, id, result));
    CHECK(result.outcome == E::CanOutcome::FAILED && result.uncertain && !result.abortKnown);
    CHECK(result.readRefusal.step == 1 && result.readRefusal.reason == O::BusAdmission::INVALID);
    CHECK(r.app.readContext().state == M::ReadState::EMPTY && r.wire.sentCount == sent);
}
void typedReadPreservesServerAbort() {
    Fixture r;
    r.drive.abortIndex = 0x2100;
    auto read = r.move();
    read.kind = E::CanCommandKind::READ_STATE;
    E::CanIdentity id;
    CHECK(E::canRuntimeSubmit(r.ingress, read, r.now, id) == E::CanAdmission::ACCEPTED);
    E::CanTerminal result;
    for (unsigned i = 0; i < 100 && !E::canRuntimeInspect(r.ingress, id, result); ++i) {
        r.tick();
        CHECK(r.app.service(r.now));
    }
    CHECK(E::canRuntimeTake(r.ingress, id, result));
    CHECK(result.outcome == E::CanOutcome::FAILED);
    CHECK(result.abortKnown && result.abortCode == 0x08000023 && result.uncertain);
    CHECK(!result.readRefusal.step);
    // S60: the read's uncertainty is counted, but a read cannot change the drive: no fence, and a
    // node edit of the lane is not refused for it.
    const auto lane = E::canRuntimeAxisStatus(r.ingress, 0);
    CHECK(lane.uncertaintyGeneration == 1 && !lane.motionInhibited && !lane.inhibitGeneration);
    CHECK(E::canRuntimeBeginNodeEdit(r.ingress, 0, E::CanIdentity(), false));
    E::canRuntimeEndNodeEdit(r.ingress, 0);
}
// S60: a silent node's console `read` ends uncertain at its deadline. The line sends only upload
// requests and the owner's timeout aborts; the lane keeps no runtime fence after the release.
void silentConsoleReadLeavesNoFence() {
    Fixture r;
    E::ProbeDevice device(r.app, r.owner, r.services);
    CHECK(r.console.attachDevice(device));
    r.drive.answer = false;
    const unsigned from = r.wire.sentCount;
    r.line("@40 read state status 100");
    size_t terminal = std::string::npos;
    for (unsigned i = 0; i < 3000; ++i) {
        r.tick();
        CHECK(r.app.service(r.now));
        terminal = r.output.text.find("\"type\":\"terminal\"");
        if (terminal != std::string::npos && r.output.text.find('\n', terminal) != std::string::npos) break;
    }
    CHECK(terminal != std::string::npos && r.output.text.find("\"uncertain\":true", terminal) != std::string::npos);
    const size_t op = r.output.text.find("\"operation_id\":");
    CHECK(op != std::string::npos);
    bool uploads = false;
    for (unsigned i = from; i < r.wire.sentCount; ++i) {
        const M::Frame& f = r.wire.sent[i];
        CHECK(f.id == 0x601 && (f.data[0] == 0x40 || OwnerRig::isTimeoutAbort(f, 0x601, frameIndex(f), f.data[3])));
        uploads = uploads || f.data[0] == 0x40;
    }
    CHECK(uploads);
    const std::string release = "@41 release " + std::to_string(std::strtoul(r.output.text.c_str() + op + 15, nullptr, 10));
    r.line(release.c_str());
    for (unsigned i = 0; i < 50; ++i) r.tick();
    const size_t released = r.output.text.find("\"id\":41");
    CHECK(released != std::string::npos && r.output.text.find("\"ok\":true", released) != std::string::npos);
    const auto lane = E::canRuntimeAxisStatus(r.ingress, 0);
    CHECK(lane.uncertaintyGeneration == 1 && !lane.motionInhibited && !lane.inhibitGeneration);
    CHECK(E::canRuntimeBeginNodeEdit(r.ingress, 0, E::CanIdentity(), false));
    E::canRuntimeEndNodeEdit(r.ingress, 0);
}
void jobWaitsOnOrdinaryDriveReads() {
    Fixture r;
    r.drive.logicalInputs = 0x0082; // X1 effective, plus an undocumented high bit.
    r.tick();
    E::JobStep steps[2];
    steps[0].action = E::JobAction::WAIT_INPUT;
    steps[0].inputMask = steps[0].inputValue = 2;
    steps[1].action = E::JobAction::WAIT_STANDSTILL;
    CHECK(r.job.load(steps, 2) && r.job.start(r.now));
    for (unsigned i = 0; i < 300 && r.job.status().state == E::JobState::RUNNING; ++i) {
        r.tick();
        CHECK(r.app.service(r.now));
    }
    CHECK(r.job.status().state == E::JobState::COMPLETE);
    steps[0].inputMask = steps[0].inputValue = 0x80;
    CHECK(r.job.load(steps, 1) && r.job.start(r.now));
    for (unsigned i = 0; i < 300 && r.job.status().state == E::JobState::RUNNING; ++i) {
        r.tick();
        CHECK(r.app.service(r.now));
    }
    CHECK(r.job.status().state == E::JobState::WAITING && r.job.status().reason == E::JobReason::COMMAND_FAILED);
    unsigned logicalReads = 0;
    for (unsigned i = 0; i < r.wire.sentCount; ++i) {
        const auto& f = r.wire.sent[i];
        CHECK(frameIndex(f) != 0x60fd);
        if (frameIndex(f) == 0x2101) ++logicalReads;
    }
    CHECK(logicalReads == 3);
}
void lineTripWaitsForTypedGroup() {
    Fixture r;
    E::GroupStopMember rows[1];
    E::GroupStop group(r.app, r.owner, rows, 1);
    E::StopLinePins pins;
    pins.writeRun = [](void*, bool) { return M::Ok(); };
    E::StopLine line(pins, E::StopLineConfig());
    CHECK(line.begin(r.now) && group.attachLine(line));
    CHECK(r.console.attachGroupStop(group) && r.console.attachStopLine(line));
    r.arm();
    E::StopPolicy policy;
    policy.deadlineUs = r.now + LEAD;
    policy.options.service = reads();
    policy.options.observationIntervalUs = 1000;
    CHECK(r.motion.setStopPrerequisites(r.one.state, policy));
    r.tick();
    auto command = r.move();
    command.kind = E::CanCommandKind::GROUP_STOP;
    E::CanIdentity id;
    CHECK(E::canRuntimeSubmit(r.ingress, command, r.now, id) == E::CanAdmission::ACCEPTED);
    r.tick();
    CHECK(group.result().state == M::ActionState::ACTIVE);
    CHECK(line.service(r.now, true) && line.release(r.now) && line.service(r.now, false));
    CHECK(line.status().trips == 1);
    for (unsigned i = 0; i < 300 && group.result().cause != E::GroupStopCause::LINE_TRIP; ++i) r.tick();
    E::CanTerminal result;
    CHECK(E::canRuntimeTake(r.ingress, id, result) && result.checkedMask == 1);
    CHECK(group.result().id && group.result().cause == E::GroupStopCause::LINE_TRIP);
}
void fastStopOvertakesOneGroupMember() {
    if (C::SdoClient::CHANNELS < 2) return;
    Fixture r(true);
    E::GroupStopMember rows[2];
    E::GroupStop group(r.app, r.owner, rows, 2);
    CHECK(r.console.attachGroupStop(group));
    r.arm(1);
    r.arm(2);
    E::StopPolicy policy;
    policy.deadlineUs = r.now + LEAD;
    policy.options.service = reads();
    policy.options.observationIntervalUs = 1000;
    CHECK(r.motion.setStopPrerequisites(r.one.state, policy) && r.other.setStopPrerequisites(r.two.state, policy));
    r.tick();
    const unsigned start = r.wire.sentCount;
    auto command = r.move();
    command.kind = E::CanCommandKind::GROUP_STOP;
    E::CanIdentity normal, fast;
    CHECK(E::canRuntimeSubmit(r.ingress, command, r.now, normal) == E::CanAdmission::ACCEPTED);
    command.kind = E::CanCommandKind::STOP;
    command.fast = true;
    ++command.id.requestId;
    CHECK(E::canRuntimeSubmit(r.ingress, command, r.now, fast) == E::CanAdmission::ACCEPTED);
    for (unsigned i = 0; i < 300; ++i) r.tick();
    E::CanTerminal result;
    CHECK(E::canRuntimeTake(r.ingress, normal, result) && result.outcome == E::CanOutcome::FAILED &&
          result.checkedMask == 2 && result.affectedMask == 3);
    CHECK(E::canRuntimeTake(r.ingress, fast, result) && result.checkedStandstill);
    CHECK(!E::canRuntimeStatus(r.ingress).axes[0].motionInhibited);
    CHECK(downloadsFrom(r, start, 0x6040, 1) == 1 && downloadsFrom(r, start, 0x6040, 2) == 1);
}
void consoleTerminalBeforeBulkDelivery() {
    Fixture r;
    r.arm();
    r.line("@5 accel 100 ms");
    for (unsigned i=0;i<30;++i) r.tick();
    r.line("@6 decel 100 ms");
    for (unsigned i=0;i<30;++i) r.tick();
    r.output.blocked = true;
    r.line("@4294967294 move absolute 16000 steps native 120 configured deadline 400");
    E::CanTerminal terminal;
    bool found = false;
    for (unsigned i = 0; i < 600 && !found; ++i) {
        r.tick();
        E::CanEvent event;
        while (E::canRuntimeTakeEvent(r.ingress,event)) {
            if (event.kind != E::CanEventKind::TERMINAL || event.id.requestId != UINT32_MAX-1) continue;
            CHECK(event.id.source == E::CanSource::CONSOLE && E::canRuntimeInspect(r.ingress,event.id,terminal));
            found = true;
        }
    }
    CHECK(found && terminal.nativeOperation && terminal.outcome == E::CanOutcome::SUCCEEDED);
    CHECK(terminal.execution == M::ActionExecution::ACKNOWLEDGED && terminal.completion == M::ActionCompletion::OBSERVED);
    CHECK(r.motion.retained() && r.output.text.find("4294967294") == std::string::npos);
    r.output.blocked = false;
    for (unsigned i=0;i<500;++i) r.tick();
    CHECK(r.output.text.find("4294967294") != std::string::npos);
}
// S44: notifications are lossy and own no result. Untaken, the eight-entry queue overwrites and counts them while
// every console reply still arrives from its retained terminal; an application that takes them all after each
// runtime pass, as the S2 bench does, counts no overflow and no lost diagnostic for the same commands.
void consoleRepliesIndependentOfNotifications(bool takeEach) {
    Fixture r;
    r.tick();
    const E::CanRuntimeStats before = E::canRuntimeStats(r.ingress);
    const unsigned commands = E::CAN_EVENT_CAPACITY + 4;
    for (unsigned n = 0; n < commands; ++n) {
        r.line(("@" + std::to_string(100 + n) + " version").c_str());
        for (unsigned i = 0; i < 100; ++i) {
            r.tick();
            E::CanEvent event;
            for (unsigned taken = 0; takeEach && taken < E::CAN_EVENT_CAPACITY && E::canRuntimeTakeEvent(r.ingress, event);
                 ++taken) {
            }
        }
    }
    for (unsigned n = 0; n < commands; ++n)
        if (r.output.text.find("\"id\":" + std::to_string(100 + n) + ",") == std::string::npos) {
            std::fprintf(stderr, "missing reply %u in %s\n", 100 + n, r.output.text.c_str());
            CHECK(false);
        }
    const E::CanRuntimeStats after = E::canRuntimeStats(r.ingress);
    if (takeEach)
        CHECK(after.event.overflow == before.event.overflow && after.lostDiagnostics == before.lostDiagnostics &&
              after.event.depth == 0);
    else
        CHECK(after.event.overflow > before.event.overflow && after.lostDiagnostics > before.lostDiagnostics &&
              after.event.depth == E::CAN_EVENT_CAPACITY);
}
void haltWhileBothAxesRun() {
    if (C::SdoClient::CHANNELS < 2) return;
    Fixture r(true);
    r.arm(1);
    r.arm(2);
    r.compact();
    r.drive.travelReads = 30;
    r.two.drive.travelReads = 4;
    auto first = r.move();
    first.id.source = E::CanSource::JOB;
    auto second = first;
    second.channel = 1;
    second.binding = r.second.channel.binding;
    second.id.requestId = 2;
    second.targetSteps = 9000;
    E::CanIdentity a, b, stop;
    CHECK(E::canRuntimeSubmit(r.ingress,first,r.now,a) == E::CanAdmission::ACCEPTED);
    CHECK(E::canRuntimeSubmit(r.ingress,second,r.now,b) == E::CanAdmission::ACCEPTED);
    for (unsigned i=0; i<300 && !(r.motion.nativeMove() && r.motion.nativeMove()->acceptance.present &&
         r.other.nativeMove() && r.other.nativeMove()->acceptance.present); ++i) r.tick();
    CHECK(r.motion.nativeMove() && r.motion.nativeMove()->acceptance.present);
    CHECK(r.other.nativeMove() && r.other.nativeMove()->acceptance.present);
    CHECK(!r.console.detachMotion(first.binding.logicalAxisId) && !r.console.detachMotion(second.binding.logicalAxisId));
    E::StopPolicy policy;
    policy.deadlineUs = r.now + LEAD;
    policy.options.service = reads();
    policy.options.maximumAgeUs = 0;
    policy.options.observationIntervalUs = 1000;
    CHECK(r.motion.setStopPrerequisites(r.a.moveObservation(),policy));
    auto halt = first;
    halt.kind = E::CanCommandKind::STOP;
    halt.id.requestId = 3;
    halt.fast = false;
    halt.deadlineUs = r.now + LEAD/2;
    CHECK(E::canRuntimeSubmit(r.ingress,halt,r.now,stop) == E::CanAdmission::ACCEPTED);
    E::CanTerminal halted, cancelled, finished;
    for (unsigned i=0; i<800 && (!E::canRuntimeInspect(r.ingress,a,cancelled) ||
         !E::canRuntimeInspect(r.ingress,stop,halted) || !E::canRuntimeInspect(r.ingress,b,finished)); ++i) r.tick();
    CHECK(E::canRuntimeInspect(r.ingress,a,cancelled) && cancelled.id.token==a.token);
    CHECK(cancelled.outcome == E::CanOutcome::CANCELLED && cancelled.nativeOutcome == M::ActionOutcome::CANCELLED);
    CHECK(cancelled.uncertain && cancelled.execution == M::ActionExecution::ACKNOWLEDGED);
    CHECK(E::canRuntimeInspect(r.ingress,stop,halted) && halted.checkedStandstill && !halted.uncertain);
    CHECK(E::canRuntimeInspect(r.ingress,b,finished) && finished.outcome == E::CanOutcome::SUCCEEDED && !finished.uncertain);
    const auto status=E::canRuntimeStatus(r.ingress);
    CHECK(status.axes[0].configured && status.axes[1].configured && status.axes[0].uncertaintyGeneration);
    CHECK(!status.axes[1].uncertaintyGeneration && r.two.drive.position == 9000);
}
enum class UnstartedJobMove { REFUSED, FAULT_AFTER_REFUSAL, WITHDRAWN };
void unstartedJobDoesNotStopApplicationMove(UnstartedJobMove interruption) {
    Fixture r;
    r.arm();
    r.drive.travelReads = 8;
    auto applicationMove = r.move();
    E::CanIdentity application;
    CHECK(applicationMove.id.source == E::CanSource::APPLICATION);
    CHECK(E::canRuntimeSubmit(r.ingress,applicationMove,r.now,application) == E::CanAdmission::ACCEPTED);
    for (unsigned i = 0; i < 200 && !(r.motion.nativeMove() && r.motion.nativeMove()->acceptance.present); ++i) r.tick();
    CHECK(r.motion.nativeMove() && r.motion.nativeMove()->acceptance.present);
    E::StopPolicy stop;
    stop.deadlineUs = r.now + LEAD;
    stop.options.service = reads();
    stop.options.observationIntervalUs = 1000;
    CHECK(r.motion.setStopPrerequisites(r.a.moveObservation(),stop));
    E::JobStep step;
    step.action = E::JobAction::MOVE_TO;
    step.speedRpm = 120;
    step.targetSteps = 8000;
    CHECK(r.job.load(&step,1) && r.job.start(r.now));
    const unsigned before = r.wire.sentCount;
    if (interruption == UnstartedJobMove::WITHDRAWN) {
        r.line("@9 version"); // Older ordinary work delays the new job ticket by one pass.
        r.tick();
        CHECK(r.job.status().motion[0].id.token && E::canRuntimeStats(r.ingress).command.depth == 1);
        CHECK(r.job.stop(r.now));
    } else if (interruption == UnstartedJobMove::FAULT_AFTER_REFUSAL) {
        r.tick();
        E::CanTerminal refusal;
        CHECK(E::canRuntimeInspect(r.ingress,r.job.status().motion[0].id,refusal) &&
              refusal.outcome == E::CanOutcome::REFUSED);
        E::CanRuntimeMotion::Board board;
        board.fault = [](void*, const M::Binding&) { return true; };
        r.executor.setBoard(board);
    }
    for (unsigned i = 0; i < 400 && r.job.status().state != E::JobState::WAITING; ++i) r.tick();
    const auto& job = r.job.status();
    const auto expected = interruption == UnstartedJobMove::WITHDRAWN ? E::CanOutcome::CANCELLED : E::CanOutcome::REFUSED;
    CHECK(job.state == E::JobState::WAITING && job.motion[0].outcome == expected);
    CHECK(!job.motion[0].nativeOperation && !job.motion[0].uncertain);
    CHECK(!E::canAxisAny(job.startedAxes) && !E::canAxisAny(job.stopAttempted) && !job.stop[0].id.token);
    E::CanTerminal end;
    for (unsigned i = 0; i < 400 && !E::canRuntimeInspect(r.ingress,application,end); ++i) r.tick();
    CHECK(E::canRuntimeTake(r.ingress,application,end) && end.outcome == E::CanOutcome::SUCCEEDED && !end.uncertain);
    CHECK(r.drive.position == 16000 && r.drive.edges == 1);
    CHECK(E::canRuntimeStats(r.ingress).results.depth == 0);
    for (unsigned i = before; i < r.wire.sentCount; ++i) {
        const auto& tx = r.wire.sent[i];
        if (tx.id == 0x601 && tx.data[0] == 0x2b && tx.data[1] == 0x40 && tx.data[2] == 0x60) {
            const uint16_t word = uint16_t(tx.data[4]) | (uint16_t(tx.data[5]) << 8);
            CHECK(word != 0x000b && word != 0x010f);
        }
    }
}
void realHeadlessJobStopsBothDuringBlockedBulk() {
    if (C::SdoClient::CHANNELS < 2) return;
    Fixture r(true);
    r.arm(1);
    r.arm(2);
    r.compact();
    r.drive.travelReads = r.two.drive.travelReads = 100;
    E::CanRuntimeMotion::Board board;
    board.context = &r;
    board.check = [](void* context, const E::CanCommand& c, const E::ConsoleLine*, uint64_t now, uint64_t&) -> const char* {
        if (c.kind != E::CanCommandKind::STOP) return nullptr;
        auto& f = *static_cast<Fixture*>(context);
        auto& motor = c.channel == 0 ? f.motion : f.other;
        E::StopPolicy stop;
        stop.deadlineUs = now + LEAD;
        stop.options.service = reads();
        stop.options.observationIntervalUs = 1000;
        stop.options.maximumAgeUs = 0;
        const auto& observed = motor.session().moveObservation();
        const auto& state = observed.state == M::ReadState::SUCCEEDED ? observed : f.axis(c.channel+1).state;
        return motor.setStopPrerequisites(state,stop) ? nullptr : "stop_policy_refused";
    };
    r.executor.setBoard(board);
    r.tick();
    CHECK(r.job.loadDemo(16000,120,9000,120,40) && r.job.start(r.now));
    r.output.blocked = true;
    r.line("@420 caps");
    for (unsigned i=0; i<=E::CAN_EVENT_CAPACITY; ++i) E::canRuntimeNotify(r.ingress,E::CanEvent());
    for (unsigned i=0; i<500 && r.job.status().state != E::JobState::WAITING; ++i) {
        r.tick();
        if (r.wire.sentCount >= 100 && r.served == r.wire.sentCount && r.stamped == r.served &&
            r.wire.reportRead == r.wire.reportWrite && r.wire.rxRead == r.wire.rxWrite) r.compact();
    }
    const auto& job = r.job.status();
    if (job.state != E::JobState::WAITING || job.stopConfirmed != 3)
        std::fprintf(stderr,"job %s %s step %u motion %u/%u stop %u/%u mask %u/%u edges %u/%u\n",
            E::jobStateName(job.state),E::jobReasonName(job.reason),unsigned(job.stepIndex),
            unsigned(job.motion[0].outcome),unsigned(job.motion[1].outcome),unsigned(job.stop[0].outcome),
            unsigned(job.stop[1].outcome),unsigned(E::canAxisWord(job.stopConfirmed, 0)),unsigned(E::canAxisWord(job.stopUnconfirmed, 0)),r.drive.edges,r.two.drive.edges);
    CHECK(job.state == E::JobState::WAITING && job.reason == E::JobReason::UNCERTAIN);
    CHECK(job.stopAttempted == 3 && job.stopConfirmed == 3 && !E::canAxisAny(job.stopUnconfirmed));
    CHECK(r.drive.edges == 1 && r.two.drive.edges == 1);
    for (unsigned lane=0; lane<2; ++lane) {
        const auto& move = job.motion[lane];
        const auto& stop = job.stop[lane];
        CHECK(move.id.source == E::CanSource::JOB && move.nativeOperation && move.outcome == E::CanOutcome::CANCELLED && move.uncertain);
        CHECK(stop.id.source == E::CanSource::JOB && stop.id.token != move.id.token && stop.nativeOperation);
        CHECK(stop.fast == (lane == 1) && stop.outcome == E::CanOutcome::SUCCEEDED && stop.checkedStandstill && !stop.uncertain);
    }
    CHECK(E::canRuntimeStats(r.ingress).event.overflow && r.output.text.empty() && !r.console.drained());
    r.output.blocked=false;
    const auto drain = [&](size_t records) {
        const unsigned turnsPerRecord = E::ProbeConsole::RECORD_CAPACITY / E::ProbePlatform::OUTPUT_BUDGET + 2;
        for (size_t i = 0; i < records * turnsPerRecord; ++i) {
            r.tick();
            if (r.console.drained() && !r.platform.stats().outputUsed) return;
        }
        CHECK(r.console.drained() && !r.platform.stats().outputUsed);
    };
    size_t commands = 0;
    E::consoleCommands(commands);
    drain(commands + 2); // One capability record per command, plus the listing replies.
    for (unsigned lane=0;lane<2;++lane) {
        r.line(lane == 0 ? "@421 job status 0" : "@422 job status 1");
        drain(2);
        const std::string start = "\"id\":" + std::to_string(421 + lane) +
            ",\"command\":\"job\",\"ok\":true,\"lane\":" + std::to_string(lane);
        const size_t offset = r.output.text.find(start);
        CHECK(offset != std::string::npos);
        const size_t end = r.output.text.find('\n', offset);
        CHECK(end != std::string::npos);
        const std::string row = r.output.text.substr(offset, end - offset);
        CHECK(row.find("\"token\":\""+std::to_string(job.motion[lane].id.token)+"\"")!=std::string::npos);
        CHECK(row.find("\"token\":\""+std::to_string(job.stop[lane].id.token)+"\"")!=std::string::npos);
    }
    CHECK(r.drive.edges == 1 && r.two.drive.edges == 1 && job.state == E::JobState::WAITING);
}
void withheldConsoleMoveCannotCrossLaterStop(bool armStop) {
    Fixture r;
    r.arm();
    r.line("@5 accel 100 ms");
    for (unsigned i=0;i<30;++i) r.tick();
    r.line("@6 decel 100 ms");
    for (unsigned i=0;i<30;++i) r.tick();
    r.output.blocked = true;
    r.line("@7 caps");
    for (unsigned i=0;i<60;++i) r.tick();
    CHECK(r.console.stats().queued == E::ProbeConsole::ORDINARY_REPLIES);
    r.line("@8 move absolute 16000 steps native 120 configured deadline 400");
    r.tick();
    CHECK(r.executor.pendingConsole() && !r.motion.retained() && E::canRuntimeStats(r.ingress).command.depth == 0);
    E::StopPolicy policy;
    policy.deadlineUs = r.now + LEAD;
    policy.options.service = reads();
    policy.options.observationIntervalUs = 1000;
    policy.options.maximumAgeUs = 0;
    if (armStop) CHECK(r.motion.setStopPrerequisites(r.state,policy));
    auto halt = r.move();
    halt.kind = E::CanCommandKind::STOP;
    halt.id.requestId = 19;
    E::CanIdentity id;
    CHECK(E::canRuntimeSubmit(r.ingress,halt,r.now,id) == E::CanAdmission::ACCEPTED);
    E::CanTerminal stopped;
    for (unsigned i=0;i<150 && !E::canRuntimeInspect(r.ingress,id,stopped); ++i) r.tick();
    CHECK(E::canRuntimeTake(r.ingress,id,stopped) && stopped.checkedStandstill == armStop);
    r.output.blocked = false;
    for (unsigned i=0;i<500;++i) r.tick();
    CHECK(r.drive.edges == 0 && !r.motion.retained());
    const size_t start=r.output.text.find("\"id\":8,");
    CHECK(start != std::string::npos);
    const auto reply=r.output.text.substr(start,r.output.text.find('\n',start)-start);
    CHECK(reply.find("withdrawn") != std::string::npos && reply.find("\"ok\":false") != std::string::npos);
}
void supervisorPrecedesOpeningConsoleReplySlot() {
    Fixture r;
    r.arm();
    r.line("@5 accel 100 ms");
    for (unsigned i = 0; i < 30; ++i) r.tick();
    r.line("@6 decel 100 ms");
    for (unsigned i = 0; i < 30; ++i) r.tick();
    r.output.blocked = true;
    r.line("@7 caps");
    for (unsigned i = 0; i < 60; ++i) r.tick();
    CHECK(r.console.stats().queued == E::ProbeConsole::ORDINARY_REPLIES);
    r.line("@8 move absolute 16000 steps native 120 configured deadline 400");
    r.tick();
    CHECK(r.executor.pendingConsole() && !r.motion.retained());

    // Drain only the UART and shared console until the move's reply fits. A board fault
    // will be sampled for the first time on this next CAN pass.
    r.output.blocked = false;
    for (unsigned i = 0; i < 100 && r.console.stats().queued == E::ProbeConsole::ORDINARY_REPLIES; ++i) {
        r.step();
        r.platform.service();
        r.console.service(r.now);
    }
    CHECK(r.console.stats().queued < E::ProbeConsole::ORDINARY_REPLIES);
    CHECK(!E::canRuntimeStatus(r.ingress).axes[0].fault);
    E::CanRuntimeMotion::Board board;
    board.fault = [](void*, const M::Binding&) { return true; };
    r.executor.setBoard(board);
    struct Supervisor {
        Fixture& fixture;
        E::CanIdentity stop;
        bool moveStarted = false;
        explicit Supervisor(Fixture& f) : fixture(f) {}
    } supervisor(r);
    static Supervisor* observing;
    observing = &supervisor;
    auto executor = r.executor.executor();
    executor.supervise = [](void*, O::CanBusOwner* owner, const E::CanRuntimeStatus& status,
                            const E::CanTerminal*, unsigned, uint64_t now) {
        auto& probe = *observing;
        CHECK(owner == &probe.fixture.owner && status.axes[0].fault);
        probe.moveStarted = probe.fixture.motion.retained();
        auto stop = probe.fixture.move();
        stop.kind = E::CanCommandKind::STOP;
        stop.id.requestId = 19;
        CHECK(E::canRuntimeSubmit(probe.fixture.ingress,stop,now,probe.stop) == E::CanAdmission::ACCEPTED);
    };
    CHECK(E::canRuntimeService(r.ingress,executor,r.now));
    observing = nullptr;
    CHECK(supervisor.stop.token && !supervisor.moveStarted && !r.motion.retained());
    for (unsigned i = 0; i < 500; ++i) r.tick();
    CHECK(r.drive.edges == 0 && !r.motion.retained());
    const size_t offset = r.output.text.find("\"id\":8,");
    CHECK(offset != std::string::npos);
    const auto reply = r.output.text.substr(offset,r.output.text.find('\n',offset)-offset);
    CHECK(reply.find("withdrawn") != std::string::npos);
}
void rejectedStopStillDropsLine() {
    Fixture r;
    bool run = false;
    E::StopLinePins pins;
    pins.context = &run;
    pins.writeRun = [](void* context, bool high) {
        *static_cast<bool*>(context) = high;
        return M::Ok();
    };
    E::StopLine line(pins, E::StopLineConfig{});
    CHECK(line.begin(r.now) && r.console.attachStopLine(line));
    CHECK(line.service(r.now, true) && line.release(r.now));
    r.line("@7 status");
    r.line("@7 stopline stop"); // Duplicate while queued.
    CHECK(!run && line.status().cause == E::StopLineCause::REQUEST);
    CHECK(line.service(r.now, true) && line.release(r.now));
    r.line("@8 stopline stop");
    r.line("@9 stop all fast"); // The sole group text slot is occupied.
    CHECK(!run && line.status().cause == E::StopLineCause::GROUP_STOP);
    CHECK(!r.wire.sentCount);
    for (unsigned i = 0; i < 250; ++i) r.tick();
    CHECK(r.output.text.find("duplicate_id") != std::string::npos);
    CHECK(r.output.text.find("runtime_control_held") != std::string::npos);
    CHECK(!run && !r.wire.sentCount);
    CHECK(line.service(r.now, true) && line.release(r.now));
    r.line("@11 stop all deadline 1");
    r.now += 6000; // A malformed suffix cannot expire the STOP before the parser sees it.
    for (unsigned i = 0; i < 250; ++i) r.tick();
    CHECK(r.output.text.find("invalid_group_stop_arguments") != std::string::npos);
    CHECK(!run && line.status().cause == E::StopLineCause::GROUP_STOP && !r.wire.sentCount);
    CHECK(line.service(r.now, true) && line.release(r.now));
    E::CanRuntimeMotion::Board board;
    board.check = [](void*, const E::CanCommand&, const E::ConsoleLine*, uint64_t, uint64_t&) {
        return "board_refused";
    };
    r.executor.setBoard(board);
    r.line("@10 stop all fast");
    for (unsigned i = 0; i < 250; ++i) r.tick();
    CHECK(r.output.text.find("board_refused") != std::string::npos);
    CHECK(!run && line.status().cause == E::StopLineCause::GROUP_STOP && !r.wire.sentCount);
}
enum class ReleaseInterruption { DUPLICATE, STOP, TRIP, ALREADY_UNHEALTHY };
void queuedReleaseNeedsNewIntent(ReleaseInterruption cause, bool initiallyRunning) {
    Fixture r;
    struct Pin { bool run; unsigned raises; } pin{false, 0};
    E::StopLinePins pins;
    pins.context = &pin;
    pins.writeRun = [](void* context, bool high) {
        auto& pin = *static_cast<Pin*>(context);
        pin.run = high;
        if (high) ++pin.raises;
        return M::Ok();
    };
    E::StopLineConfig config;
    config.tripGapUs = UINT64_MAX; // Health remains current through the reply backlog.
    E::StopLine line(pins, config);
    CHECK(line.begin(r.now) && r.console.attachStopLine(line));
    CHECK(line.service(r.now, true));
    if (initiallyRunning) CHECK(line.release(r.now));
    const unsigned raises = pin.raises;
    r.output.blocked = true;
    r.line("@6 caps");
    for (unsigned i = 0; i < 100; ++i) r.tick();
    CHECK(r.console.stats().queued == E::ProbeConsole::ORDINARY_REPLIES);
    if (cause == ReleaseInterruption::ALREADY_UNHEALTHY) CHECK(line.service(r.now, false));
    r.line("@7 stopline release");
    if (cause == ReleaseInterruption::DUPLICATE) {
        r.line("@7 stopline stop"); // Same owner time, refused request, still a STOP.
    } else {
        r.tick(); // The ordinary release is deferred behind the full reply slots.
        CHECK(pin.run == initiallyRunning);
        if (cause == ReleaseInterruption::TRIP) {
            CHECK(line.service(r.now, false));
            CHECK(line.status().trips == (initiallyRunning ? 1u : 0u));
        } else if (cause == ReleaseInterruption::STOP) {
            r.line("@9 stopline stop");
            r.tick();
        }
        CHECK(line.service(r.now, true)); // Return to health must not revive the command.
    }
    CHECK(!pin.run && pin.raises == raises);
    r.output.blocked = false;
    for (unsigned i = 0; i < 1000; ++i) r.tick();
    CHECK(!pin.run && pin.raises == raises);
    CHECK(r.output.text.find("\"detail\":7,\"error\":\"stopline_release_superseded\"") != std::string::npos);
    if (cause == ReleaseInterruption::DUPLICATE) CHECK(r.output.text.find("duplicate_id") != std::string::npos);
    r.line("@8 stopline release");
    for (unsigned i = 0; i < 250; ++i) r.tick();
    CHECK(pin.run && pin.raises == raises + 1 && !r.wire.sentCount);
}
// Keep a real watchdog and readback attached during deferred dispatch.
// Count every attempted RUN write, including a transient one before a later STOP.
enum class Interruption { NONE, DEADLINE, GPIO, BACKWARD, GAP, OWNER_GAP, READ, LOW, CHANNEL, AXIS, PULSE };
void releaseBehindOutput(Interruption fault, bool running) {
    scenario = "watchdog behind blocked caps";
    Fixture r;
    struct Pins {
        bool run = false, failStop = false, failPulse = false, failRead = false, permit = true;
        unsigned raises = 0, drops = 0, pulses = 0;
    } gpio;
    E::StopLinePins pins;
    pins.context = &gpio;
    pins.writeRun = [](void* p, bool high) {
        auto& g = *static_cast<Pins*>(p);
        if (high) ++g.raises;
        else ++g.drops;
        if (!high && g.failStop) return M::Status(M::Err::INVALID_CONFIG, 17, "stop write");
        g.run = high;
        return M::Ok();
    };
    pins.writePulse = [](void* p, bool) {
        auto& g = *static_cast<Pins*>(p);
        if (g.failPulse) return M::Status(M::Err::INVALID_CONFIG, 18, "pulse");
        ++g.pulses;
        return M::Ok();
    };
    pins.readPermit = [](void* p, bool& permit) {
        auto& g = *static_cast<Pins*>(p);
        if (g.failRead) return M::Status(M::Err::INVALID_CONFIG, 19, "readback");
        permit = g.permit;
        return M::Ok();
    };
    E::StopLineConfig timing;
    timing.pulseHalfPeriodUs = TICK;
    timing.tripGapUs = 10000;
    E::StopLine line(pins, timing);
    E::StopLineBoard wiring;
    wiring.runPin = 4;
    wiring.runLevel = 1;
    wiring.pulsePin = 5;
    wiring.permitPin = 6;
    wiring.permitLevel = 1;
    wiring.pulseHalfPeriodUs = timing.pulseHalfPeriodUs;
    wiring.tripGapUs = timing.tripGapUs;
    E::HardwareWatchdogBoard board;
    board.chip = E::WatchdogChip::SP706REN_L_TR;
    board.minimumTimeoutUs = 1000000;
    board.wdoReadback = true;
    E::HardwareWatchdog watchdog(line, wiring, board, E::WatchdogTrialHooks());
    CHECK(watchdog.begin(r.now, false) && r.console.attachStopLine(line));
    r.console.attachApplicationIo(nullptr, &watchdog, 0);
    E::WatchdogHealth health;
    health.serviced = true;
    uint64_t delayUs = 0;
    const auto turn = [&]() {
        r.step();
        health.lastServiceUs = r.now - delayUs;
        CHECK(watchdog.service(r.now, health));
        r.platform.service();
        r.console.service(r.now);
        CHECK(E::canRuntimeService(r.ingress, r.executor.executor(), r.now));
    };
    for (unsigned i = 0; i < 3; ++i) {
        turn();
        if (i < 2) CHECK(!watchdog.release(r.now));
    }
    CHECK(gpio.pulses == 3 && !gpio.raises);
    if (running) CHECK(watchdog.release(r.now));
    r.output.blocked = true;
    r.line("@6 caps");
    for (unsigned i = 0; i < 100; ++i) turn();
    CHECK(r.console.stats().queued == E::ProbeConsole::ORDINARY_REPLIES);
    const auto stop = line.status().stopGeneration;
    const auto raises = gpio.raises;
    r.line("@7 stopline release");
    // With delayed GPIO service the owner's evidence expires before the WDI edge.
    if (fault == Interruption::OWNER_GAP) delayUs = 100;
    turn();
    delayUs = 0;
    CHECK(gpio.run == running && gpio.raises == raises);
    if (fault == Interruption::DEADLINE || fault == Interruption::GPIO) {
        gpio.failStop = fault == Interruption::GPIO;
        const auto drops = gpio.drops;
        r.line(gpio.failStop ? "@9 stopline stop" : "@9 stop all deadline 1");
        r.now += 6000;
        turn();
        CHECK(gpio.drops == drops + 1);
        if (gpio.failStop) CHECK(line.status().state == E::StopLineState::UNKNOWN);
        gpio.failStop = false;
    } else if (fault == Interruption::BACKWARD) {
        const auto pulses = gpio.pulses;
        CHECK(watchdog.service(r.now - 1, health));
        CHECK(gpio.pulses == pulses && !line.status().healthy);
    } else if (fault != Interruption::NONE) {
        if (fault == Interruption::GAP || fault == Interruption::OWNER_GAP)
            r.now = health.lastServiceUs + timing.tripGapUs - TICK;
        gpio.failRead = fault == Interruption::READ;
        gpio.permit = fault != Interruption::LOW;
        gpio.failPulse = fault == Interruption::PULSE;
        health.stuckChannel = fault == Interruption::CHANNEL;
        health.unrecoverableAxis = fault == Interruption::AXIS;
        turn();
        if (gpio.failRead || !gpio.permit)
            CHECK(!line.status().permit && line.status().permitKnown == !gpio.failRead);
        gpio.failRead = gpio.failPulse = health.stuckChannel = health.unrecoverableAxis = false;
        gpio.permit = true;
    }
    const bool interrupted = fault != Interruption::NONE;
    CHECK((line.status().stopGeneration != stop) == interrupted);
    for (unsigned i = 0; i < 4; ++i) turn();
    CHECK(!gpio.run && gpio.raises == raises && line.releaseGeneration() != UINT64_MAX);
    r.output.blocked = false;
    for (unsigned i = 0; i < 1000; ++i) turn();
    CHECK(!r.wire.sentCount);
    if (interrupted) {
        CHECK(!gpio.run && gpio.raises == raises);
        CHECK(r.output.text.find("stopline_release_superseded") != std::string::npos);
        r.line("@8 stopline release");
        for (unsigned i = 0; i < 100; ++i) turn();
    }
    CHECK(gpio.run && gpio.raises == raises + 1 && !r.wire.sentCount);
}
void wiredStopRetainsItsResult(bool fail) {
    Fixture r;
    struct Pin { bool fail; unsigned writes; } pin{false, 0};
    E::StopLinePins pins;
    pins.context = &pin;
    pins.writeRun = [](void* context, bool) {
        auto& pin = *static_cast<Pin*>(context);
        ++pin.writes;
        return pin.fail ? M::Status(M::Err::INVALID_CONFIG, 77, "pin write failed") : M::Ok();
    };
    E::StopLine line(pins, E::StopLineConfig{});
    CHECK(line.begin(r.now) && r.console.attachStopLine(line));
    r.output.blocked = true;
    r.line("@7 caps");
    for (unsigned i = 0; i < 100; ++i) r.tick();
    CHECK(r.console.stats().queued == E::ProbeConsole::ORDINARY_REPLIES);
    pin.fail = fail;
    r.line("@8 stopline stop");
    r.tick();
    E::CanEvent event;
    E::CanTerminal result;
    while (E::canRuntimeTakeEvent(r.ingress, event)) {
        if (event.kind == E::CanEventKind::TERMINAL && event.id.requestId == 8) {
            CHECK(E::canRuntimeInspect(r.ingress, event.id, result));
            break;
        }
    }
    CHECK(result.outcome == (fail ? E::CanOutcome::FAILED : E::CanOutcome::SUCCEEDED));
    CHECK(result.uncertain == fail && pin.writes == 2);
    // A later physical write must not change the reply already owed to this caller.
    pin.fail = !fail;
    (void)line.stop(E::StopLineCause::REQUEST, r.now);
    r.output.blocked = false;
    for (unsigned i = 0; i < 500; ++i) r.tick();
    const size_t start = r.output.text.find("\"id\":8,");
    CHECK(start != std::string::npos);
    const auto reply = r.output.text.substr(start, r.output.text.find('\n', start) - start);
    CHECK(reply.find(fail ? "\"state\":\"unknown\"" : "\"state\":\"stopped\"") != std::string::npos);
    CHECK(reply.find(fail ? "\"ok\":false" : "\"ok\":true") != std::string::npos);
    CHECK(pin.writes == 3);
}
void queuedEnableCannotAcquireANewAttachment() {
    Fixture r;
    const auto axis = r.live.channel.binding.logicalAxisId;
    CHECK(r.console.detachMotion(axis));
    const std::string command = "@14 enable " + std::to_string(axis);
    r.line(command.c_str());
    CHECK(r.console.attachMotion(r.motion));
    const unsigned before = r.wire.sentCount;
    for (unsigned i = 0; i < 100; ++i) r.tick();
    CHECK(r.wire.sentCount == before);
    CHECK(r.output.text.find("console_axis_changed_while_queued") != std::string::npos);
}
void queuedReadKeepsTheSelectedNodeWithoutMotion() {
    if (C::SdoClient::CHANNELS < 2) return;
    Fixture r(true);
    E::ProbeDevice device(r.app, r.owner, r.services);
    CHECK(r.console.attachDevice(device));
    CHECK(r.console.detachMotion(r.live.channel.binding.logicalAxisId));
    CHECK(r.console.detachMotion(r.second.channel.binding.logicalAxisId));
    r.line("@15 probe");
    CHECK(device.selectSlot(1));
    const unsigned before = r.wire.sentCount;
    for (unsigned i = 0; i < 100; ++i) r.tick();
    CHECK(r.wire.sentCount == before);
    CHECK(r.output.text.find("console_axis_changed_while_queued") != std::string::npos);
}
void selectedAxisEmcyDuringDwell() {
    const bool paired = C::SdoClient::CHANNELS > 1;
    Fixture r(paired);
    E::SelectedAxisFault selected;
    E::CanRuntimeMotion::Board board;
    board.context = &selected;
    board.fault = E::SelectedAxisFault::sample;
    r.executor.setBoard(board);
    selected.attach(r.live.channel.binding, r.services.node(0));
    r.tick();
    E::JobStep wait;
    wait.action = E::JobAction::DWELL;
    wait.durationMs = 1000;
    wait.timeoutMs = 2000;
    CHECK(r.job.load(&wait, 1) && r.job.start(r.now));
    const unsigned sent = r.wire.sentCount;
    if (paired) {
        r.later(emcyFrame(2, 0x8100));
        r.tick();
        CHECK(r.services.node(1)->emcyCount == 1 && r.job.status().state == E::JobState::RUNNING);
    }
    r.later(emcyFrame(1, 0x8100));
    r.tick();
    const auto status = E::canRuntimeStatus(r.ingress);
    CHECK(r.services.node(0)->emcyCount == 1 && status.axes[0].fault && !status.axes[1].fault);
    CHECK(r.job.status().state == E::JobState::WAITING && r.job.status().reason == E::JobReason::FAULT);
    CHECK(!E::canAxisAny(r.job.status().stopAttempted) && r.wire.sentCount == sent);
}
void queuedConsoleExpiresWithoutMotion() {
    Fixture r;
    r.arm();
    const unsigned before=r.wire.sentCount;
    r.line("@11 move absolute 10 steps native 2 100 200 configured deadline 1");
    r.now += 2000;
    for (unsigned i=0;i<50;++i) r.tick();
    CHECK(r.wire.sentCount == before);
    CHECK(r.output.text.find("\"id\":11") != std::string::npos && r.output.text.find("expired") != std::string::npos);
    r.line("@12 job load 100 1 -100 1 200");
    r.tick();
    r.line("@13 job status");
    for (unsigned i=0;i<50;++i) r.tick();
    CHECK(r.output.text.find("\"job_state\":\"loaded\"") != std::string::npos);
}
void positionalAndDefaultConsoleDeadlines() {
    struct Case { const char* line; uint64_t durationUs; };
    const Case cases[] = {
        {"@22 probe 1", 1000}, {"@22 read state monitors 1", 1000},
        {"@22 communication heartbeat 1000 1", 1000}, {"@22 read identity", 1000000},
        {"@22 bitrate reopen 125000", 1000000}, {"@22 enable 101", 10000000}
    };
    for (const auto& item : cases) {
        Fixture r;
        r.output.blocked = true;
        r.line("@10 caps");
        for (unsigned i = 0; i < 60; ++i) r.tick();
        CHECK(r.console.stats().queued == E::ProbeConsole::ORDINARY_REPLIES);
        r.line(item.line);
        E::CanIdentity id;
        for (const auto& slot : r.ingress.slots)
            if (slot.identity().source == E::CanSource::CONSOLE && slot.identity().requestId == 22)
                id = slot.identity();
        CHECK(id.token);
        const unsigned sent = r.wire.sentCount;
        const uint64_t cutoff = r.now + item.durationUs;
        CHECK(E::canRuntimeService(r.ingress, r.executor.executor(), r.now));
        CHECK(E::canRuntimeService(r.ingress, r.executor.executor(), cutoff));
        E::CanTerminal terminal;
        CHECK(E::canRuntimeInspect(r.ingress, id, terminal) && terminal.outcome == E::CanOutcome::EXPIRED);
        CHECK(!terminal.nativeOperation && !terminal.uncertain && r.wire.sentCount == sent);
    }
}
void estimatedMoveRejectsQueuedIntentChange() {
    struct Case { const char* setter; const char* move; };
    const Case cases[] = {
        {"@4 speed 120 rpm", "@5 moveby 3200 steps"},
        {"@4 accel 300 ms", "@5 move relative 3200 steps native 60 configured"}
    };
    for (const auto& test : cases) {
        Fixture r;
        r.arm();
        const char* initial[] = {"@1 speed 60 rpm", "@2 accel 100 ms", "@3 decel 100 ms"};
        for (const char* setting : initial) {
            r.line(setting);
            for (unsigned i = 0; i < 30; ++i) r.tick();
        }
        r.one.witness = witness(r, 0);
        r.line(test.setter);
        r.line(test.move);
        E::CanIdentity id;
        for (const auto& slot : r.ingress.slots)
            if (slot.identity().source == E::CanSource::CONSOLE && slot.identity().requestId == 5)
                id = slot.identity();
        CHECK(id.token);
        const auto sent = r.wire.sentCount;
        for (unsigned i = 0; i < 30; ++i) r.tick();
        CHECK(r.output.text.find("move_intent_changed_while_queued") != std::string::npos);
        CHECK(!r.motion.retained() && r.wire.sentCount == sent);
    }
}
void estimatedConsoleMoveKeepsReceiptDeadline() {
    Fixture r;
    r.arm();
    r.line("@1 accel 100 ms");
    for (unsigned i = 0; i < 30; ++i) r.tick();
    r.line("@2 decel 100 ms");
    for (unsigned i = 0; i < 30; ++i) r.tick();
    M::TimingPolicy policy;
    policy.estimateFactorPercent = 100;
    policy.estimateMarginUs = 0;
    CHECK(r.owner.setTiming(r.live.channel.binding, policy, r.now));
    r.one.witness = witness(r, 0);
    r.line("@3 move relative 3200 steps native 60 configured");
    E::CanIdentity id;
    for (const auto& slot : r.ingress.slots)
        if (slot.identity().source == E::CanSource::CONSOLE && slot.identity().requestId == 3)
            id = slot.identity();
    CHECK(id.token);
    // One turn at 60 rpm and 100 ms in each ramp. A later change to the margin cannot extend this command.
    const uint64_t cutoff = r.now + 1200000;
    policy.estimateMarginUs = 5000000;
    CHECK(r.owner.setTiming(r.live.channel.binding, policy, r.now));
    CHECK(E::canRuntimeService(r.ingress, r.executor.executor(), cutoff));
    E::CanTerminal terminal;
    CHECK(E::canRuntimeInspect(r.ingress, id, terminal) && terminal.outcome == E::CanOutcome::EXPIRED);
    CHECK(!terminal.nativeOperation && !r.motion.retained());
}
}
int main() {
    supervisedConsoleAndAdmission();
    estimatedMoveRejectsQueuedIntentChange();
    estimatedConsoleMoveKeepsReceiptDeadline();
    retainedNativeAgeRefusal();
    positionalAndDefaultConsoleDeadlines();
    queuedReadKeepsTheSelectedNodeWithoutMotion();
    retainedBoardRefusal();
    rejectedStopStillDropsLine();
    for (bool running : {false, true}) {
        queuedReleaseNeedsNewIntent(ReleaseInterruption::DUPLICATE, running);
        queuedReleaseNeedsNewIntent(ReleaseInterruption::STOP, running);
        queuedReleaseNeedsNewIntent(ReleaseInterruption::TRIP, running);
        for (auto fault : {Interruption::DEADLINE, Interruption::GPIO, Interruption::BACKWARD,
                           Interruption::GAP, Interruption::OWNER_GAP, Interruption::READ, Interruption::LOW,
                           Interruption::CHANNEL, Interruption::AXIS, Interruption::PULSE})
            releaseBehindOutput(fault, running);
    }
    queuedReleaseNeedsNewIntent(ReleaseInterruption::ALREADY_UNHEALTHY, false);
    releaseBehindOutput(Interruption::NONE, false);
    wiredStopRetainsItsResult(false);
    wiredStopRetainsItsResult(true);
    queuedGroupKeepsItsOriginalMembers(false);
    queuedGroupKeepsItsOriginalMembers(true);
    lineTripWaitsForTypedGroup();
    typedReadRetainsOwnerRefusal();
    typedReadPreservesServerAbort();
    silentConsoleReadLeavesNoFence();
    jobWaitsOnOrdinaryDriveReads();
    fastStopOvertakesOneGroupMember();
    queuedEnableCannotAcquireANewAttachment();
    retainedRealMoveWithBlockedOutput();
    consoleTerminalBeforeBulkDelivery();
    consoleRepliesIndependentOfNotifications(false);
    consoleRepliesIndependentOfNotifications(true);
    haltWhileBothAxesRun();
    unstartedJobDoesNotStopApplicationMove(UnstartedJobMove::REFUSED);
    unstartedJobDoesNotStopApplicationMove(UnstartedJobMove::FAULT_AFTER_REFUSAL);
    unstartedJobDoesNotStopApplicationMove(UnstartedJobMove::WITHDRAWN);
    realHeadlessJobStopsBothDuringBlockedBulk();
    withheldConsoleMoveCannotCrossLaterStop(false);
    withheldConsoleMoveCannotCrossLaterStop(true);
    supervisorPrecedesOpeningConsoleReplySlot();
    selectedAxisEmcyDuringDwell();
    queuedConsoleExpiresWithoutMotion();
    std::printf("runtime motion: %u checks passed\n",checks);
}
