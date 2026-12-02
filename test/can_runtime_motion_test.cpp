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
#include "SelectedAxis.h"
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
    CHECK(!job.startedAxes && !job.stopAttempted && !job.stop[0].id.token);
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
    board.check = [](void* context, const E::CanCommand& c, const E::ConsoleLine*, uint64_t now, char (&)[80]) -> const char* {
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
            unsigned(job.stop[1].outcome),unsigned(job.stopConfirmed),unsigned(job.stopUnconfirmed),r.drive.edges,r.two.drive.edges);
    CHECK(job.state == E::JobState::WAITING && job.reason == E::JobReason::UNCERTAIN);
    CHECK(job.stopAttempted == 3 && job.stopConfirmed == 3 && !job.stopUnconfirmed);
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
    for (unsigned i=0;i<1000;++i) r.tick();
    r.line("@421 job status 0");
    for (unsigned i=0;i<50;++i) r.tick();
    r.line("@422 job status 1");
    for (unsigned i=0;i<80;++i) r.tick();
    for (unsigned lane=0;lane<2;++lane) {
        const std::string start = "\"lane\":"+std::to_string(lane);
        const size_t offset = r.output.text.find(start);
        CHECK(offset != std::string::npos);
        const std::string row=r.output.text.substr(offset,r.output.text.find('\n',offset)-offset);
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
void selectedAxisEmcyDuringDwell() {
    Fixture r(true);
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
    r.later(emcyFrame(2, 0x8100));
    r.tick();
    CHECK(r.services.node(1)->emcyCount == 1 && r.job.status().state == E::JobState::RUNNING);
    r.later(emcyFrame(1, 0x8100));
    r.tick();
    const auto status = E::canRuntimeStatus(r.ingress);
    CHECK(r.services.node(0)->emcyCount == 1 && status.axes[0].fault && !status.axes[1].fault);
    CHECK(r.job.status().state == E::JobState::WAITING && r.job.status().reason == E::JobReason::FAULT);
    CHECK(!r.job.status().stopAttempted && r.wire.sentCount == sent);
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
}
int main() {
    retainedRealMoveWithBlockedOutput();
    consoleTerminalBeforeBulkDelivery();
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
