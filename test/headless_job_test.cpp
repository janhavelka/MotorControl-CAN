// SPDX-License-Identifier: MIT
#include "HeadlessJob.h"
#include <cstdio>
#include <cstdlib>

namespace E = MotorControlCANExample;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); std::abort(); } } while (false)
namespace {
struct Rig {
    E::CanRuntimeDetail::IngressState runtime;
    E::HeadlessJob job;
    E::CanExecutor executor;
    E::CanRuntimeStatus status;
    uint64_t now = 100;
    unsigned moves[2] = {}, stops[2] = {}, reads = 0;
    bool complete[2] = {}, uncertain[2] = {}, stopFails = false;
    unsigned delayInterruptedResult = 0;
    bool interruptAtHalt = false;
    bool refuseSecondMove = false;
    uint32_t inputs = 0;
    Rig() : job(runtime) {
        status.controllerReady = true;
        for (unsigned i = 0; i < 2; ++i) {
            auto& lane = status.axes[i];
            lane.configured = true;
            lane.binding.logicalAxisId = i + 10;
            lane.binding.endpoint.profile = 1;
            lane.binding.endpoint.address = i + 1;
            lane.binding.configurationGeneration = lane.binding.bindingGeneration = 1;
        }
        executor.context = this;
        executor.applicationContext = &job;
        executor.beforeDispatch = [](void* p, uint64_t nowUs) { static_cast<E::HeadlessJob*>(p)->service(nowUs); };
        executor.snapshot = [](void* p, uint64_t, E::CanRuntimeStatus& out) {
            out = static_cast<Rig*>(p)->status;
        };
        executor.start = [](void* p, const E::CanCommand& c, uint64_t, E::CanTerminal& out) {
            auto& r = *static_cast<Rig*>(p);
            if (c.kind == E::CanCommandKind::READ_STATE) {
                ++r.reads;
                out.inputKnown = out.standstillKnown = out.standstill = true;
                out.inputs = r.inputs;
                out.outcome = E::CanOutcome::SUCCEEDED;
                return true;
            }
            if (c.kind == E::CanCommandKind::STOP) {
                ++r.stops[c.channel];
                r.complete[c.channel] = true;
                if (!c.fast && r.interruptAtHalt) r.uncertain[c.channel] = true;
                out.checkedStandstill = !r.stopFails;
                out.uncertain = r.stopFails;
                out.outcome = r.stopFails ? E::CanOutcome::FAILED : E::CanOutcome::SUCCEEDED;
                return true;
            }
            ++r.moves[c.channel];
            if (r.refuseSecondMove && r.moves[c.channel] == 2) {
                out.outcome = E::CanOutcome::REFUSED;
                return true;
            }
            return false;
        };
        executor.poll = [](void* p, const E::CanCommand& c, uint64_t, E::CanTerminal& out) {
            auto& r = *static_cast<Rig*>(p);
            if (!r.complete[c.channel]) return false;
            if (!c.channel && r.delayInterruptedResult) {
                --r.delayInterruptedResult;
                return false;
            }
            out.uncertain = r.uncertain[c.channel];
            out.outcome = out.uncertain ? E::CanOutcome::CANCELLED : E::CanOutcome::SUCCEEDED;
            return true;
        };
        CHECK(E::canRuntimeConfigure(runtime, E::CanRuntimeHooks()));
        pass();
    }
    void pass(unsigned count = 1) {
        while (count--) {
            now += 1000;
            CHECK(E::canRuntimeService(runtime, executor, now));
        }
    }
    void startPair() {
        CHECK(job.loadDemo(1200, 30, -2400, 15, 500));
        CHECK(job.start(now));
        pass(12);
        CHECK(moves[0] == 1 && moves[1] == 1 && job.status().startedAxes == 3);
    }
};

void waitsAndAcknowledgement() {
    Rig r;
    E::JobStep steps[5];
    steps[0].action = E::JobAction::WAIT_INPUT;
    steps[0].inputMask = steps[0].inputValue = 4;
    steps[1].action = E::JobAction::WAIT_STANDSTILL;
    steps[2].action = E::JobAction::OPERATOR_ACK;
    steps[3].action = E::JobAction::MOVE_BY;
    steps[3].targetSteps = -50;
    steps[3].speedRpm = 1;
    steps[4].action = E::JobAction::VELOCITY;
    steps[4].speedRpm = -3;
    steps[4].durationMs = 400;
    CHECK(r.job.load(steps, 5) && r.job.start(r.now));
    r.pass(25);
    CHECK(r.reads >= 2 && r.reads < 6 && r.job.status().stepIndex == 0);
    r.inputs = 4;
    r.pass(25);
    CHECK(r.job.status().stepIndex == 2 && !r.job.acknowledge(2, 2) && !r.job.acknowledge(1, 1));
    CHECK(r.job.acknowledge(1, 2) && !r.job.acknowledge(1, 2));
    r.complete[0] = true;
    r.pass(15);
    CHECK(r.job.status().state == E::JobState::COMPLETE && r.moves[0] == 2);
    CHECK(!r.job.start(r.now) && !r.job.acknowledge(1, 2));
}
void asynchronousFailure(unsigned which) {
    Rig r;
    r.startPair();
    if (which == 0) r.status.axes[1].fault = true;
    else if (which == 1) { r.status.axes[1].bootKnown = true; r.status.axes[1].bootUs = r.now; }
    else if (which == 2) { r.status.axes[1].noResponseKnown = true; r.status.axes[1].noResponseUs = r.now; }
    else { r.uncertain[0] = true; r.complete[0] = true; }
    r.stopFails = which == 3;
    r.pass(30);
    const auto& s = r.job.status();
    CHECK(s.state == E::JobState::WAITING && s.startedAxes == 3 && s.stopAttempted == 3);
    CHECK(s.reason == (which == 0 ? E::JobReason::FAULT : which == 3 ? E::JobReason::UNCERTAIN : E::JobReason::PRESENCE_LOST));
    CHECK(r.stops[0] == 1 && r.stops[1] == 1);
    CHECK((r.stopFails ? s.stopUnconfirmed : s.stopConfirmed) == 3);
    CHECK(s.motion[0].id.token && s.stop[0].id.token && s.motion[0].id.token != s.stop[0].id.token);
    CHECK(s.motion[0].uncertain == (which == 3) && s.stop[0].checkedStandstill == !r.stopFails);
    r.status.axes[1].fault = false;
    r.pass(100);
    CHECK(r.moves[0] == 1 && r.moves[1] == 1 && !r.job.start(r.now));
    CHECK(s.state == E::JobState::WAITING && r.stops[0] == 1 && r.stops[1] == 1);
}
void expiryAndInvalidInput() {
    Rig r;
    E::JobStep s;
    s.action = E::JobAction::WAIT_INPUT;
    s.timeoutMs = 10;
    CHECK(!r.job.load(&s, 1));
    s.inputMask = s.inputValue = 1;
    CHECK(r.job.load(&s, 1) && r.job.start(r.now));
    r.pass(15);
    CHECK(r.job.status().reason == E::JobReason::DEADLINE && r.job.status().state == E::JobState::WAITING);
    CHECK(!r.stops[0] && !r.stops[1]);
}
void anotherMissAtSameTimestamp() {
    Rig r;
    r.status.axes[1].noResponseKnown = true;
    r.status.axes[1].noResponseUs = r.now;
    r.status.axes[1].noResponseGeneration = 1;
    r.pass();
    r.startPair();
    ++r.status.axes[1].noResponseGeneration;
    r.pass(30);
    CHECK(r.job.status().state == E::JobState::WAITING && r.job.status().reason == E::JobReason::PRESENCE_LOST);
    CHECK(r.job.status().stopConfirmed == 3 && r.stops[0] == 1 && r.stops[1] == 1);
}
void explicitStopWithoutPreviousJobMotion() {
    Rig r;
    E::JobStep step;
    step.action = E::JobAction::STOP;
    CHECK(r.job.load(&step, 1) && r.job.start(r.now));
    r.pass(); // The job's own HALT has a result which still belongs to this run.
    CHECK(r.job.stop(r.now));
    r.pass(8);
    CHECK(r.job.status().state == E::JobState::WAITING && !E::canAxisAny(r.job.status().startedAxes));
    CHECK(r.job.status().stopConfirmed == 1 && r.stops[0] == 1 && !r.stops[1]);
    CHECK(E::canRuntimeStats(r.runtime).results.depth == 0);
}
void supervisedPresenceDuringJob() {
    Rig r;
    E::canRuntimeSetPresence(r.runtime,1,E::CanPresenceGate::OBSERVING);
    r.startPair();
    r.status.axes[1].noResponseKnown = true;
    ++r.status.axes[1].noResponseGeneration;
    r.pass();
    CHECK(r.job.status().state == E::JobState::RUNNING);
    E::canRuntimeSetPresence(r.runtime,1,E::CanPresenceGate::OFFLINE);
    r.pass(30);
    CHECK(r.job.status().reason == E::JobReason::PRESENCE_LOST && r.job.status().stopConfirmed == 3);

    Rig offline;
    E::canRuntimeSetPresence(offline.runtime,0,E::CanPresenceGate::OFFLINE);
    E::JobStep step;
    step.action = E::JobAction::STOP;
    CHECK(offline.job.load(&step,1) && offline.job.start(offline.now));
    offline.pass(8);
    CHECK(offline.stops[0] == 1 && offline.job.status().state == E::JobState::COMPLETE &&
          offline.job.status().stop[0].checkedStandstill);
}
void laterRefusalPreservesEarlierJobMotion() {
    Rig r;
    r.refuseSecondMove = true;
    r.complete[0] = true;
    E::JobStep steps[2];
    for (auto& step : steps) {
        step.action = E::JobAction::MOVE_TO;
        step.speedRpm = 1;
    }
    CHECK(r.job.load(steps,2) && r.job.start(r.now));
    r.pass(12);
    const auto& result = r.job.status();
    CHECK(result.state == E::JobState::WAITING && result.motion[0].outcome == E::CanOutcome::REFUSED);
    CHECK(result.startedAxes == 1 && result.stopConfirmed == 1 && r.stops[0] == 1 && !r.stops[1]);
}
void checkedHaltBeforeInterruptedMoveTerminal() {
    Rig r;
    r.interruptAtHalt = true;
    r.delayInterruptedResult = 4;
    CHECK(r.job.loadDemo(1200, 30, -2400, 15, 5) && r.job.start(r.now));
    r.pass(50);
    const E::JobStatus& job = r.job.status();
    CHECK(job.state == E::JobState::WAITING && job.reason == E::JobReason::UNCERTAIN);
    CHECK(job.motion[0].outcome == E::CanOutcome::CANCELLED && job.motion[0].uncertain);
    CHECK(job.stopConfirmed == 3 && !E::canAxisAny(job.stopUnconfirmed));
    CHECK(!job.stop[0].fast && job.stop[1].fast && r.stops[0] == 1 && r.stops[1] == 1);
}
} // namespace
int main() {
    waitsAndAcknowledgement();
    for (unsigned i = 0; i < 4; ++i) asynchronousFailure(i);
    expiryAndInvalidInput();
    anotherMissAtSameTimestamp();
    explicitStopWithoutPreviousJobMotion();
    supervisedPresenceDuringJob();
    checkedHaltBeforeInterruptedMoveTerminal();
    laterRefusalPreservesEarlierJobMotion();
    std::puts("Headless job: waits, exact acknowledgements, fault, presence, uncertainty and stop settlement passed");
}
