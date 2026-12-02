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
    queuedConsoleExpiresWithoutMotion();
    std::printf("runtime motion: %u checks passed\n",checks);
}
