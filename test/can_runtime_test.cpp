// SPDX-License-Identifier: MIT
// Native executor timings and drive outcomes are manufactured. The real ingress, queue hooks,
// worker arbitration and publication paths run unchanged.
#include "CanRuntime.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace E = MotorControlCANExample;
namespace M = MotorControlCAN;
namespace {
unsigned checks = 0;
#define CHECK(expr) do { ++checks; if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); std::abort(); } } while (false)

struct Rig {
    E::CanRuntimeDetail::IngressState state;
    E::CanExecutor executor;
    E::CanRuntimeStatus bus;
    std::vector<E::CanIdentity> queue;
    std::vector<uint32_t> started, cancelled, supervised;
    E::CanIdentity jobTicket;
    unsigned resumptions = 0, lineEffects = 0;
    std::vector<E::CanRuntimeStatus> observed;
    E::CanTerminal nextResult;
    uint64_t now = 0;
    unsigned locks = 0, wakes = 0, passes = 0, installs = 0, supervisorCalls = 0;
    bool rejectEnqueue = false, asynchronous = false, ready = false;
    explicit Rig(bool external = false) {
        for (unsigned ch = 0; ch < E::CAN_RUNTIME_AXES; ++ch) {
            E::CanAxisStatus& axis = bus.axes[ch];
            axis.configured = true;
            axis.binding.logicalAxisId = 41 + ch;
            axis.binding.endpoint.profile = 3;
            axis.binding.endpoint.address = 7 + ch;
            axis.binding.configurationGeneration = axis.binding.bindingGeneration = 1;
        }
        nextResult.outcome = E::CanOutcome::SUCCEEDED;
        E::CanRuntimeHooks hooks;
        hooks.context = this;
        hooks.lock = [](void* p) { CHECK(!static_cast<Rig*>(p)->locks++); };
        hooks.unlock = [](void* p) { CHECK(static_cast<Rig*>(p)->locks-- == 1); };
        hooks.wake = [](void* p) { auto& r = *static_cast<Rig*>(p); CHECK(!r.locks); ++r.wakes; };
        if (external) {
            hooks.enqueue = [](void* p, const E::CanIdentity& id) {
                auto& r = *static_cast<Rig*>(p);
                CHECK(r.locks == 1);
                if (r.rejectEnqueue) return false;
                r.queue.push_back(id);
                return true;
            };
            hooks.dequeue = [](void* p, E::CanIdentity& id) {
                auto& r = *static_cast<Rig*>(p);
                CHECK(r.locks == 1);
                if (r.queue.empty()) return false;
                id = r.queue.front();
                r.queue.erase(r.queue.begin());
                return true;
            };
        }
        CHECK(E::canRuntimeConfigure(state, hooks));
        CHECK(!E::canRuntimeConfigure(state, hooks));
        executor.context = this;
        executor.service = [](void* p, uint64_t) { auto& r = *static_cast<Rig*>(p); CHECK(!r.locks); ++r.passes; };
        executor.snapshot = [](void* p, uint64_t, E::CanRuntimeStatus& out) {
            auto& r = *static_cast<Rig*>(p); CHECK(!r.locks); out = r.bus;
        };
        executor.supervise = [](void* p, MotorControlCANOwner::CanBusOwner*, const E::CanRuntimeStatus& snapshot,
                                const E::CanTerminal* list, unsigned count, uint64_t now) {
            auto& r = *static_cast<Rig*>(p);
            CHECK(!r.locks && count <= 3 && snapshot.publishedUs == now);
            ++r.supervisorCalls;
            for (unsigned i = 0; i < count; ++i) {
                r.supervised.push_back(list[i].id.requestId);
                r.observed.push_back(snapshot);
            }
        };
        executor.start = [](void* p, const E::CanCommand& c, uint64_t, E::CanTerminal& out) {
            auto& r = *static_cast<Rig*>(p);
            CHECK(!r.locks && r.supervisorCalls == r.passes);
            r.started.push_back(c.id.requestId);
            if (c.kind == E::CanCommandKind::RECOVER) ++r.installs;
            out = r.nextResult;
            return !r.asynchronous;
        };
        executor.poll = [](void* p, const E::CanCommand&, uint64_t, E::CanTerminal& out) {
            auto& r = *static_cast<Rig*>(p);
            CHECK(!r.locks);
            out = r.nextResult;
            return r.ready;
        };
        executor.cancel = [](void* p, const E::CanCommand& c, uint64_t) {
            auto& r = *static_cast<Rig*>(p);
            CHECK(!r.locks);
            r.cancelled.push_back(c.id.requestId);
        };
        step();
    }
    void step() { CHECK(E::canRuntimeService(state, executor, ++now)); }
    E::CanCommand command(uint32_t request, unsigned ch, E::CanCommandKind kind = E::CanCommandKind::READ_STATE) {
        E::CanCommand c;
        c.id.requestId = request;
        c.channel = uint8_t(ch);
        c.binding = bus.axes[ch].binding;
        c.kind = kind;
        c.deadlineUs = now + 100;
        c.speedRpm = 30;
        return c;
    }
    E::CanIdentity submit(const E::CanCommand& c) {
        E::CanIdentity id;
        CHECK(E::canRuntimeSubmit(state, c, now, id) == E::CanAdmission::ACCEPTED && id.token);
        return id;
    }
    void reject(const E::CanCommand& c, E::CanAdmission reason) {
        E::CanIdentity untouched;
        untouched.token = 999;
        CHECK(E::canRuntimeSubmit(state, c, now, untouched) == reason && untouched.token == 999);
    }
    E::CanTerminal take(const E::CanIdentity& id, E::CanOutcome outcome) {
        E::CanTerminal t;
        CHECK(E::canRuntimeInspect(state, id, t) && t.outcome == outcome);
        CHECK(E::canRuntimeTake(state, id, t) && t.outcome == outcome);
        CHECK(!E::canRuntimeInspect(state, id, t) && !E::canRuntimeTake(state, id, t));
        return t;
    }
};

void offlineBetweenAdmissionAndDispatch() {
    Rig r;
    auto queued = r.submit(r.command(1,0));
    E::canRuntimeSetPresence(r.state,0,E::CanPresenceGate::OFFLINE);
    r.reject(r.command(2,0),E::CanAdmission::UNAVAILABLE);
    r.step();
    auto unavailable = r.take(queued,E::CanOutcome::REFUSED);
    CHECK(!unavailable.nativeOperation && !unavailable.uncertain && r.started.empty());
    auto stop = r.submit(r.command(3,0,E::CanCommandKind::STOP));
    CHECK(E::canRuntimeStopPending(r.state));
    r.step();
    r.take(stop,E::CanOutcome::SUCCEEDED);
    CHECK(!E::canRuntimeStopPending(r.state));
    E::canRuntimeSetPresence(r.state,0,E::CanPresenceGate::DISABLED);
    r.reject(r.command(4,0,E::CanCommandKind::STOP),E::CanAdmission::UNAVAILABLE);
    r.submit(r.command(5,1,E::CanCommandKind::GROUP_STOP));
    CHECK(!r.state.groupBindings[0].logicalAxisId && r.state.groupBindings[1].logicalAxisId);
}
void transactionalIdentity() {
    Rig r(true);
    E::CanCommand c = r.command(UINT32_MAX, 0);
    r.rejectEnqueue = true;
    r.reject(c, E::CanAdmission::QUEUE_FULL);
    CHECK(E::canRuntimeStats(r.state).results.depth == 0 && !r.wakes && r.queue.empty());
    r.rejectEnqueue = false;
    auto first = r.submit(c);
    CHECK(first.token == 2 && r.wakes == 1 && r.queue.size() == 1);
    r.reject(c, E::CanAdmission::DUPLICATE);
    c.id.source = E::CanSource::CONSOLE;
    c.channel = 1;
    c.binding = r.bus.axes[1].binding;
    const auto second = r.submit(c);
    CHECK(second.token > first.token);
    E::CanIdentity wrong = first;
    wrong.source = second.source;
    E::CanTerminal untouched;
    untouched.nativeOperation = UINT32_MAX;
    CHECK(!E::canRuntimeCancel(r.state, wrong));
    CHECK(!E::canRuntimeTake(r.state, wrong, untouched) && untouched.nativeOperation == UINT32_MAX);
    r.step();
    r.step();
    r.take(first, E::CanOutcome::SUCCEEDED);
    r.take(second, E::CanOutcome::SUCCEEDED);
    const auto reused = r.submit(c);
    CHECK(!E::canRuntimeCancel(r.state, second) && E::canRuntimeCancel(r.state, reused));
    CHECK(!E::canRuntimeCancel(r.state, reused));
    r.step();
    r.take(reused, E::CanOutcome::CANCELLED);
    CHECK(r.started.size() == 2);
    r.state.lastToken = UINT64_MAX; // Exact exhaustion boundary; the service API has no token reset.
    r.reject(r.command(1, 0), E::CanAdmission::IDS_EXHAUSTED);
}
void fairQueuesAndHealth(bool external) {
    Rig r(external);
    E::CanIdentity ids[6];
    ids[0] = r.submit(r.command(1, 0));
    ids[1] = r.submit(r.command(2, 0));
    ids[2] = r.submit(r.command(3, 1));
    ids[3] = r.submit(r.command(4, 1));
    r.reject(r.command(5, 0), E::CanAdmission::QUEUE_FULL);
    for (unsigned i = 0; i < 4; ++i) r.step();
    CHECK(r.started == std::vector<uint32_t>({1, 3, 2, 4}));
    for (unsigned i = 4; i < 6; ++i) {
        ids[i] = r.submit(r.command(i+1, 1));
        r.step();
    }
    r.reject(r.command(7, 0), E::CanAdmission::RESULTS_FULL);
    auto stop = r.submit(r.command(8, 0, E::CanCommandKind::STOP));
    auto other = r.submit(r.command(9, 1, E::CanCommandKind::STOP));
    auto recover = r.submit(r.command(10, 0, E::CanCommandKind::RECOVER));
    r.nextResult.checkedStandstill = true;
    for (unsigned i = 0; i < E::CAN_EVENT_CAPACITY + 4; ++i) E::canRuntimeNotify(r.state, E::CanEvent());
    r.step(); r.step(); r.step();
    CHECK(r.started[6] == 8 && r.started[7] == 9 && r.started[8] == 10 && r.installs == 1);
    CHECK(r.take(stop, E::CanOutcome::SUCCEEDED).checkedStandstill);
    r.take(other, E::CanOutcome::SUCCEEDED);
    r.take(recover, E::CanOutcome::SUCCEEDED);
    for (const auto& id : ids) r.take(id, E::CanOutcome::SUCCEEDED);
    r.step();
    CHECK(r.supervised.size() == 9 && r.installs == 1); // Taking an immediate result cannot hide it from the supervisor.
    auto stats = E::canRuntimeStats(r.state);
    CHECK(stats.results.depth == 0 && stats.results.highWater == 9 && stats.results.overflow == 1);
    CHECK(stats.command.depth == 0 && stats.command.highWater == 4 && stats.command.overflow == 1);
    CHECK(stats.event.depth == E::CAN_EVENT_CAPACITY && stats.event.overflow >= 4);
    E::CanEvent event;
    unsigned events = 0;
    while (E::canRuntimeTakeEvent(r.state, event)) ++events;
    CHECK(events == E::CAN_EVENT_CAPACITY);
    E::canRuntimeNoteInit(r.state, false);
    E::canRuntimeServiceHealth(r.state, 10, 24, 3288, 10);
    E::canRuntimeServiceHealth(r.state, 22, 21, 0, 10);
    E::CanQueueStats tx, rx, trace;
    rx.capacity = 16; rx.depth = 2; rx.highWater = 14; rx.overflow = 3;
    E::canRuntimeQueueHealth(r.state, tx, rx, trace);
    E::canRuntimeNoteOutputLoss(r.state, true);
    stats = E::canRuntimeStats(r.state);
    CHECK(stats.maximumPassUs == 14 && stats.slowPasses == 1 && stats.minimumStackFreeBytes == 3288);
    CHECK(stats.initAttempts == 1 && stats.initFailures == 1 && stats.lostRefusals == 1 && stats.rx.overflow == 3);
    CHECK(!E::canRuntimeStatus(r.state).axes[0].fault && !E::canRuntimeService(r.state, r.executor, 0));
}
void stopsSupersedeBeforeDispatch() {
    Rig r(true);
    auto old = r.submit(r.command(1, 0, E::CanCommandKind::MOVE_RELATIVE));
    auto unaffected = r.submit(r.command(2, 1, E::CanCommandKind::MOVE_ABSOLUTE));
    auto halt = r.submit(r.command(3, 0, E::CanCommandKind::STOP));
    auto fast = r.command(4, 0, E::CanCommandKind::STOP);
    fast.fast = true;
    auto quick = r.submit(fast);
    r.reject(r.command(5, 0), E::CanAdmission::STOP_HELD);
    auto inspect = r.command(5, 0, E::CanCommandKind::CONSOLE_LINE);
    inspect.inspectOnly = true;
    auto local = r.submit(inspect);
    r.nextResult.checkedStandstill = true;
    r.step();
    CHECK(r.started == std::vector<uint32_t>({4}));
    r.take(quick, E::CanOutcome::SUCCEEDED);
    r.step();
    r.take(halt, E::CanOutcome::CANCELLED);
    r.step(); r.step(); r.step();
    r.take(old, E::CanOutcome::CANCELLED);
    r.take(unaffected, E::CanOutcome::SUCCEEDED);
    r.take(local, E::CanOutcome::SUCCEEDED);
    CHECK(!E::canRuntimeStatus(r.state).axes[0].motionInhibited);
    CHECK(std::find(r.started.begin(), r.started.end(), 1) == r.started.end());
    auto beforeGroup = r.submit(r.command(6, 1, E::CanCommandKind::MOVE_RELATIVE));
    auto group = r.submit(r.command(7, 0, E::CanCommandKind::GROUP_STOP));
    r.nextResult.outcome = E::CanOutcome::FAILED;
    r.nextResult.checkedMask = 1; r.nextResult.uncertainMask = 2; r.nextResult.affectedMask = 3;
    r.step();
    const auto g = r.take(group, E::CanOutcome::FAILED);
    CHECK(g.checkedMask == 1 && g.uncertainMask == 2 && g.uncertain);
    r.step();
    r.take(beforeGroup, E::CanOutcome::CANCELLED);
    auto status = E::canRuntimeStatus(r.state);
    CHECK(!status.axes[0].motionInhibited && status.axes[1].motionInhibited &&
          status.axes[1].inhibitGeneration && status.axes[1].uncertaintyGeneration);
    r.reject(r.command(8, 1, E::CanCommandKind::MOVE_ABSOLUTE), E::CanAdmission::INHIBITED);
    r.bus.axes[1].standstillGeneration = 1;
    r.step();
    CHECK(!E::canRuntimeStatus(r.state).axes[1].motionInhibited);
}
void activeWithdrawalAndExpiry() {
    Rig r;
    auto expired = r.command(1, 1);
    expired.deadlineUs = r.now + 1;
    auto stale = r.submit(expired);
    r.step();
    CHECK(r.started.empty());
    r.take(stale, E::CanOutcome::EXPIRED);
    auto changed = r.submit(r.command(2, 0));
    ++r.bus.axes[0].binding.configurationGeneration;
    r.step();
    CHECK(r.started.empty());
    r.take(changed, E::CanOutcome::REFUSED);
    auto c = r.command(3, 0, E::CanCommandKind::MOVE_RELATIVE);
    c.deadlineUs = 0; c.noDeadline = true;
    r.asynchronous = true;
    const auto active = r.submit(c);
    r.step();
    CHECK(E::canRuntimeCancel(r.state, active));
    r.step(); r.step();
    E::CanTerminal t;
    CHECK(r.cancelled == std::vector<uint32_t>({3}) && !E::canRuntimeTake(r.state, active, t));
    r.nextResult.outcome = E::CanOutcome::FAILED;
    r.nextResult.uncertain = true;
    r.bus.axes[0].noResponseKnown = true;
    r.bus.axes[0].noResponseUs = r.now + 1;
    r.bus.axes[0].fault = true;
    r.ready = true;
    r.step();
    auto result = r.take(active, E::CanOutcome::FAILED);
    CHECK(result.uncertain && result.uncertainMask == 1 && r.started.size() == 1);
    CHECK(r.supervised.back() == 3 && r.observed.back().axes[0].noResponseKnown &&
          r.observed.back().axes[0].faultGeneration && r.observed.back().axes[0].motionInhibited);
    r.reject(r.command(7, 0, E::CanCommandKind::ENABLE), E::CanAdmission::INHIBITED);
    r.asynchronous = false;
    r.nextResult = E::CanTerminal();
    r.nextResult.outcome = E::CanOutcome::SUCCEEDED;
    auto other = r.submit(r.command(4, 1));
    auto checked = r.submit(r.command(5, 0, E::CanCommandKind::STOP));
    r.nextResult.checkedStandstill = true;
    r.step();
    r.take(checked, E::CanOutcome::SUCCEEDED);
    CHECK(!E::canRuntimeStatus(r.state).axes[0].motionInhibited);
    r.step();
    r.take(other, E::CanOutcome::SUCCEEDED);
    CHECK(r.installs == 0 && r.started == std::vector<uint32_t>({3,5,4}));
}
void boundedPollAndLifecycle() {
    Rig r;
    r.bus.axes[0].nodeGeneration = 1;
    r.step();
    auto old = r.submit(r.command(12, 0, E::CanCommandKind::MOVE_ABSOLUTE));
    ++r.bus.axes[0].nodeGeneration;
    r.bus.axes[0].bootKnown = true;
    r.bus.axes[0].bootUs = r.now + 1;
    r.step();
    r.take(old, E::CanOutcome::REFUSED);
    CHECK(r.started.empty());
    auto invalid = r.command(13, 0, E::CanCommandKind::VELOCITY);
    r.reject(invalid, E::CanAdmission::INVALID);
    invalid.durationMs = 20;
    invalid.noDeadline = true;
    invalid.deadlineUs = 0;
    r.reject(invalid, E::CanAdmission::INVALID);
    invalid = r.command(13, 0);
    invalid.binding.configurationGeneration = 0;
    r.reject(invalid, E::CanAdmission::INVALID);

    // All four are active; at most two polls publish results per pass. The supervisor receives
    // both exact terminals before the next dispatch and no result is reported twice.
    r.asynchronous = true;
    E::CanIdentity ids[4];
    for (unsigned i = 0; i < 4; ++i) {
        ids[i] = r.submit(r.command(20 + i, i % 2));
        r.step();
    }
    const size_t seen = r.supervised.size();
    CHECK(r.started.size() == 4);
    r.ready = true;
    r.nextResult.outcome = E::CanOutcome::FAILED;
    r.nextResult.nativeOperation = 8181;
    r.nextResult.execution = M::ActionExecution::REJECTED;
    r.nextResult.nativeOutcome = M::ActionOutcome::PROTOCOL_REJECTED;
    r.nextResult.abortKnown = true; r.nextResult.abortCode = 0xf1234567;
    r.step();
    CHECK(r.supervised.size() == seen + 2);
    r.step();
    CHECK(r.supervised.size() == seen + 4);
    for (const auto& id : ids) {
        auto t = r.take(id, E::CanOutcome::FAILED);
        CHECK(t.nativeOperation == 8181 && t.execution == M::ActionExecution::REJECTED &&
              t.nativeOutcome == M::ActionOutcome::PROTOCOL_REJECTED && t.abortKnown && t.abortCode == 0xf1234567);
        CHECK(std::count(r.supervised.begin(), r.supervised.end(), id.requestId) == 1);
    }
    // A bus-level condition or an empty supervisor never initiates a recovery or another command.
    r.bus.controllerReady = false;
    r.executor.supervise = nullptr;
    r.now += 1000000;
    r.step();
    const auto stats = E::canRuntimeStats(r.state);
    CHECK(stats.worstServiceGapUs >= 1000000 && stats.passesPerSecond && r.installs == 0 && r.started.size() == 4);
}
void retainedStopsAndNewBoot() {
    Rig r;
    r.bus.axes[1].nodeGeneration = 2;
    r.step();
    auto first = r.submit(r.command(1, 1, E::CanCommandKind::STOP));
    r.step(); // A nominally successful but unchecked stop leaves an inhibit.
    r.take(first, E::CanOutcome::SUCCEEDED);
    CHECK(E::canRuntimeStatus(r.state).axes[1].motionInhibited);
    r.asynchronous = true;
    auto group = r.submit(r.command(2, 0, E::CanCommandKind::GROUP_STOP));
    r.step();
    ++r.bus.axes[1].nodeGeneration;
    r.nextResult.checkedMask = r.nextResult.affectedMask = 3;
    r.ready = true;
    r.step();
    r.take(group, E::CanOutcome::SUCCEEDED);
    CHECK(E::canRuntimeStatus(r.state).axes[1].motionInhibited); // Earlier boot evidence cannot clear it.
    r.asynchronous = false;
    r.nextResult.checkedStandstill = true;
    auto current = r.submit(r.command(3, 1, E::CanCommandKind::STOP));
    r.step();
    r.take(current, E::CanOutcome::SUCCEEDED);
    CHECK(!E::canRuntimeStatus(r.state).axes[1].motionInhibited);
}
void heldStopExcludesQueuedDeviceWork() {
    Rig r;
    auto release = r.submit(r.command(1, 0, E::CanCommandKind::RELEASE));
    auto other = r.submit(r.command(2, 1));
    auto stop = r.submit(r.command(3, 0, E::CanCommandKind::STOP));
    r.asynchronous = true;
    r.step();
    CHECK(r.started == std::vector<uint32_t>({3}));
    r.asynchronous = false;
    r.step();
    r.take(release, E::CanOutcome::REFUSED);
    CHECK(r.started.size() == 1); // No release or mode change competes with a stop still acquiring state.
    r.step();
    r.take(other, E::CanOutcome::SUCCEEDED);
    r.ready = true;
    r.nextResult.checkedStandstill = true;
    r.step();
    r.take(stop, E::CanOutcome::SUCCEEDED);
}
void checkedStopPrecedesInterruptedMovePublication() {
    Rig r;
    r.asynchronous = true;
    const auto move = r.submit(r.command(29, 1, E::CanCommandKind::MOVE_ABSOLUTE));
    r.step();
    r.asynchronous = false;
    r.nextResult.checkedStandstill = true;
    const auto stop = r.submit(r.command(30, 1, E::CanCommandKind::STOP));
    r.step();
    CHECK(r.take(stop, E::CanOutcome::SUCCEEDED).checkedStandstill);
    r.ready = true;
    r.nextResult = E::CanTerminal();
    r.nextResult.outcome = E::CanOutcome::CANCELLED;
    r.nextResult.uncertain = true;
    r.step();
    CHECK(r.take(move, E::CanOutcome::CANCELLED).uncertain);
    const auto axis = E::canRuntimeStatus(r.state).axes[1];
    CHECK(!axis.motionInhibited && axis.uncertaintyGeneration == 1);
    // A genuinely newer uncertain operation is outside the earlier stop's evidence.
    const auto newer = r.submit(r.command(31, 1, E::CanCommandKind::MOVE_RELATIVE));
    r.step();
    CHECK(r.take(newer, E::CanOutcome::CANCELLED).uncertain);
    CHECK(E::canRuntimeStatus(r.state).axes[1].motionInhibited);
}
void olderStopCannotClearNewerUncertainty() {
    Rig r;
    r.asynchronous = true;
    const auto normal = r.submit(r.command(1, 0, E::CanCommandKind::STOP));
    r.step();
    r.asynchronous = false;
    auto c = r.command(2, 0, E::CanCommandKind::STOP);
    c.fast = true;
    const auto fast = r.submit(c);
    r.nextResult.outcome = E::CanOutcome::FAILED;
    r.nextResult.uncertain = true;
    r.step();
    CHECK(r.take(fast, E::CanOutcome::FAILED).uncertain);
    r.ready = true;
    r.nextResult = E::CanTerminal();
    r.nextResult.outcome = E::CanOutcome::SUCCEEDED;
    r.nextResult.checkedStandstill = true;
    r.step();
    CHECK(r.take(normal, E::CanOutcome::SUCCEEDED).checkedStandstill);
    CHECK(E::canRuntimeStatus(r.state).axes[0].motionInhibited);
}
// S60: a read of an absent node ended uncertain, fenced its lane and left `nodes remove` node_busy
// for good. A read cannot change the drive: it is counted and keeps its uncertainty, but it neither
// fences motion nor refuses a node edit. Every command that can write still fences.
void uncertainReadDoesNotFence() {
    Rig r;
    r.nextResult.outcome = E::CanOutcome::FAILED;
    r.nextResult.uncertain = true;
    auto id = r.submit(r.command(1, 0));
    r.step();
    CHECK(r.take(id, E::CanOutcome::FAILED).uncertain);
    auto axis = E::canRuntimeStatus(r.state).axes[0];
    CHECK(axis.uncertaintyGeneration == 1 && !axis.motionInhibited && !axis.inhibitGeneration && !axis.inhibitedUs);
    CHECK(E::canRuntimeBeginNodeEdit(r.state, 0, E::CanIdentity(), false));
    E::canRuntimeEndNodeEdit(r.state, 0);
    // The console marks upload-only lines from its own parser; such a line ends the same way.
    auto line = r.command(2, 0, E::CanCommandKind::CONSOLE_LINE);
    line.readOnly = true;
    id = r.submit(line);
    r.step();
    CHECK(r.take(id, E::CanOutcome::FAILED).uncertain);
    axis = E::canRuntimeStatus(r.state).axes[0];
    CHECK(axis.uncertaintyGeneration == 2 && !axis.motionInhibited && !axis.inhibitGeneration);
    CHECK(E::canRuntimeBeginNodeEdit(r.state, 0, E::CanIdentity(), false));
    E::canRuntimeEndNodeEdit(r.state, 0);
    // The mark never outranks the line's own motion classification.
    line.id.requestId = 3;
    line.motion = true;
    id = r.submit(line);
    r.step();
    CHECK(r.take(id, E::CanOutcome::FAILED).uncertain);
    axis = E::canRuntimeStatus(r.state).axes[0];
    CHECK(axis.uncertaintyGeneration == 3 && axis.motionInhibited && axis.inhibitGeneration == 1);
    CHECK(!E::canRuntimeBeginNodeEdit(r.state, 0, E::CanIdentity(), false));
    // While another effect fences the lane, an uncertain read renews that fence's generation and
    // time, so reconcile and standstill-age checks still see it.
    const uint64_t fencedUs = axis.inhibitedUs;
    id = r.submit(r.command(4, 0));
    r.step();
    CHECK(r.take(id, E::CanOutcome::FAILED).uncertain);
    axis = E::canRuntimeStatus(r.state).axes[0];
    CHECK(axis.uncertaintyGeneration == 4 && axis.motionInhibited && axis.inhibitGeneration == 2 &&
          axis.inhibitedUs > fencedUs);
    // A checked stop still releases the lane; afterwards an unmarked uncertain line fences it again.
    r.nextResult = E::CanTerminal();
    r.nextResult.outcome = E::CanOutcome::SUCCEEDED;
    r.nextResult.checkedStandstill = true;
    id = r.submit(r.command(5, 0, E::CanCommandKind::STOP));
    r.step();
    r.take(id, E::CanOutcome::SUCCEEDED);
    CHECK(!E::canRuntimeStatus(r.state).axes[0].motionInhibited);
    r.nextResult = E::CanTerminal();
    r.nextResult.outcome = E::CanOutcome::FAILED;
    r.nextResult.uncertain = true;
    id = r.submit(r.command(6, 0, E::CanCommandKind::CONSOLE_LINE));
    r.step();
    CHECK(r.take(id, E::CanOutcome::FAILED).uncertain);
    CHECK(E::canRuntimeStatus(r.state).axes[0].motionInhibited);
    CHECK(!E::canRuntimeBeginNodeEdit(r.state, 0, E::CanIdentity(), false));
    // A marked stop line without its own checked standstill still fences: the mark covers reads only.
    r.nextResult = E::CanTerminal();
    r.nextResult.outcome = E::CanOutcome::SUCCEEDED;
    line = r.command(7, 1, E::CanCommandKind::CONSOLE_LINE);
    line.readOnly = true;
    line.priority = E::CanPriority::AXIS_STOP;
    id = r.submit(line);
    r.step();
    r.take(id, E::CanOutcome::SUCCEEDED);
    axis = E::canRuntimeStatus(r.state).axes[1];
    CHECK(axis.motionInhibited && axis.inhibitGeneration == 1 && !axis.uncertaintyGeneration);
    // An uncertain typed move fences as before.
    r.nextResult = E::CanTerminal();
    r.nextResult.outcome = E::CanOutcome::FAILED;
    r.nextResult.uncertain = true;
    Rig moving;
    moving.nextResult = r.nextResult;
    id = moving.submit(moving.command(8, 1, E::CanCommandKind::MOVE_RELATIVE));
    moving.step();
    CHECK(moving.take(id, E::CanOutcome::FAILED).uncertain);
    CHECK(E::canRuntimeStatus(moving.state).axes[1].motionInhibited);
    CHECK(!E::canRuntimeBeginNodeEdit(moving.state, 1, E::CanIdentity(), false));
}
void deferConsoleLine(Rig& r) {
    r.executor.start = [](void* p, const E::CanCommand& c, uint64_t now, E::CanTerminal& out) {
        Rig& rig = *static_cast<Rig*>(p);
        CHECK(!rig.locks && rig.supervisorCalls == rig.passes);
        rig.started.push_back(c.id.requestId);
        if (c.kind != E::CanCommandKind::CONSOLE_LINE) {
            out = rig.nextResult;
            return true;
        }
        E::CanCommand foreign = c;
        foreign.id.source = E::CanSource::CONSOLE_HUMAN;
        CHECK(!E::canRuntimeMayDispatch(rig.state, foreign, now, out) && out.id.source == foreign.id.source);
        CHECK(!E::canRuntimeDeferDispatch(rig.state, foreign.id));
        out.nativeOperation = UINT32_MAX;
        CHECK(E::canRuntimeMayDispatch(rig.state, c, now, out) && out.nativeOperation == UINT32_MAX);
        CHECK(E::canRuntimeDeferDispatch(rig.state, c.id));
        return false;
    };
    r.executor.poll = [](void* p, const E::CanCommand& c, uint64_t now, E::CanTerminal& out) {
        Rig& rig = *static_cast<Rig*>(p);
        ++rig.resumptions;
        CHECK(!rig.locks && rig.supervisorCalls == rig.passes); // Never first dispatch during terminal collection.
        if (!E::canRuntimeMayDispatch(rig.state, c, now, out)) return true;
        if (!rig.ready) {
            CHECK(E::canRuntimeDeferDispatch(rig.state, c.id));
            return false;
        }
        ++rig.lineEffects;
        out = rig.nextResult;
        return true;
    };
}
void deferredEffectStillHonorsStopAndIdentity() {
    Rig r;
    deferConsoleLine(r);
    auto motion = r.command(35, 0, E::CanCommandKind::CONSOLE_LINE);
    motion.motion = true;
    motion.id = r.submit(motion);
    E::CanTerminal refusal;
    CHECK(!E::canRuntimeMayDispatch(r.state, motion, r.now, refusal) && refusal.outcome == E::CanOutcome::REFUSED);
    CHECK(!E::canRuntimeDeferDispatch(r.state, motion.id));
    r.step();
    CHECK(!r.lineEffects && !r.resumptions);
    auto stop = r.submit(r.command(36, 0, E::CanCommandKind::STOP));
    r.nextResult.outcome = E::CanOutcome::REFUSED;
    r.step();
    r.take(stop, E::CanOutcome::REFUSED); // Refused at the backend, but accepted into the runtime stop lane.
    r.bus.axes[0].standstillGeneration = 1;
    r.ready = true;
    r.step();
    CHECK(!E::canRuntimeStatus(r.state).axes[0].motionInhibited);
    CHECK(!r.lineEffects && !r.resumptions); // Reopening output cannot send the old command.
    const auto retired = r.take(motion.id, E::CanOutcome::CANCELLED);
    CHECK(!retired.uncertain && retired.execution == M::ActionExecution::NOT_TRANSMITTED && !retired.nativeOperation);
    CHECK(!E::canRuntimeMayDispatch(r.state, motion, r.now, refusal) && refusal.outcome == E::CanOutcome::REFUSED);
}
void withdrawalProvesNoNativeDispatch(bool external) {
    Rig r(external);
    auto move = r.command(1, 0, E::CanCommandKind::MOVE_ABSOLUTE);
    const auto queued = r.submit(move);
    E::CanIdentity wrong = queued;
    ++wrong.token;
    CHECK(!E::canRuntimeWithdrawBeforeDispatch(r.state, wrong));
    CHECK(E::canRuntimeCancel(r.state, queued));
    CHECK(E::canRuntimeWithdrawBeforeDispatch(r.state, queued)); // Exact receipt stays conclusive.
    CHECK(E::canRuntimeStats(r.state).command.depth == 1);
    r.step();
    CHECK(r.started.empty() && r.queue.empty() && !E::canRuntimeStats(r.state).command.depth);
    CHECK(!E::canRuntimeWithdrawBeforeDispatch(r.state, queued));
    const auto terminal = r.take(queued, E::CanOutcome::CANCELLED);
    CHECK(!terminal.uncertain && terminal.execution == M::ActionExecution::NOT_TRANSMITTED);

    deferConsoleLine(r);
    const auto deferred = r.submit(r.command(2, 0, E::CanCommandKind::CONSOLE_LINE));
    r.step();
    CHECK(E::canRuntimeWithdrawBeforeDispatch(r.state, deferred));
    CHECK(E::canRuntimeWithdrawBeforeDispatch(r.state, deferred));
    r.ready = true;
    r.step();
    CHECK(!r.resumptions && !r.lineEffects);
    r.take(deferred, E::CanOutcome::CANCELLED);

    r.executor.start = [](void* p, const E::CanCommand& c, uint64_t, E::CanTerminal&) {
        auto& self = *static_cast<Rig*>(p);
        CHECK(!E::canRuntimeWithdrawBeforeDispatch(self.state, c.id)); // Already handed to the executor.
        return false;
    };
    const auto active = r.submit(move);
    r.step();
    CHECK(!E::canRuntimeWithdrawBeforeDispatch(r.state, active));
    r.executor.poll = [](void*, const E::CanCommand&, uint64_t, E::CanTerminal& out) {
        out.outcome = E::CanOutcome::SUCCEEDED;
        return true;
    };
    r.step();
    r.take(active, E::CanOutcome::SUCCEEDED);
}
void deferredCancellationAndDeadline() {
    for (unsigned reason = 0; reason < 3; ++reason) {
        Rig r;
        deferConsoleLine(r);
        auto c = r.command(50, 0, E::CanCommandKind::CONSOLE_LINE);
        c.motion = true;
        c.deadlineUs = r.now + (reason == 1 ? 2 : 20);
        c.id = r.submit(c);
        r.step();
        if (reason == 0) CHECK(E::canRuntimeCancel(r.state, c.id));
        if (reason == 2) ++r.bus.axes[0].binding.configurationGeneration;
        r.ready = true;
        r.step();
        auto out = r.take(c.id, reason == 0 ? E::CanOutcome::CANCELLED :
                                reason == 1 ? E::CanOutcome::EXPIRED : E::CanOutcome::REFUSED);
        CHECK(out.id.token == c.id.token && !out.uncertain && !out.nativeOperation && M::sameBinding(out.binding, c.binding));
        CHECK(!r.lineEffects && !r.resumptions);
    }
}
void deferredDispatchRotationAndSupervision() {
    Rig r;
    deferConsoleLine(r);
    auto c = r.command(1, 0, E::CanCommandKind::CONSOLE_LINE);
    c.motion = true;
    const auto blocked = r.submit(c);
    auto same = r.submit(r.command(2, 0));
    auto other = r.submit(r.command(3, 1));
    r.step(); r.step(); r.step();
    CHECK(r.started == std::vector<uint32_t>({1,3}) && r.resumptions == 1 && !r.lineEffects);
    r.take(other, E::CanOutcome::SUCCEEDED);
    r.ready = true;
    r.step(); r.step();
    CHECK(r.started == std::vector<uint32_t>({1,3,2}) && r.resumptions == 2 && r.lineEffects == 1);
    r.take(blocked, E::CanOutcome::SUCCEEDED);
    r.take(same, E::CanOutcome::SUCCEEDED);
    CHECK(E::canRuntimeStats(r.state).command.depth == 0);
    c.id.requestId = 4;
    const auto waiting = r.submit(c);
    r.step();
    // A foreign-axis fault arrives on the pass when the old line could finally issue.
    r.bus.axes[1].fault = true;
    r.executor.supervise = [](void* p, MotorControlCANOwner::CanBusOwner*, const E::CanRuntimeStatus& status,
                              const E::CanTerminal*, unsigned, uint64_t now) {
        Rig& rig = *static_cast<Rig*>(p);
        CHECK(!rig.locks && status.publishedUs == now && status.axes[1].fault);
        ++rig.supervisorCalls;
        if (!rig.jobTicket.token) {
            CHECK(rig.lineEffects == 1);
            rig.jobTicket = rig.submit(rig.command(5, 0, E::CanCommandKind::STOP));
        }
    };
    r.nextResult.checkedStandstill = true;
    r.step();
    r.take(r.jobTicket, E::CanOutcome::SUCCEEDED);
    r.step();
    r.take(waiting, E::CanOutcome::CANCELLED);
    CHECK(r.lineEffects == 1 && r.started.back() == 5);
}
void deferredRecoverySharesTurns() {
    Rig r;
    deferConsoleLine(r);
    auto first = r.submit(r.command(1, 0));
    auto second = r.submit(r.command(2, 1));
    auto c = r.command(3, 0, E::CanCommandKind::CONSOLE_LINE);
    c.priority = E::CanPriority::RECOVERY;
    auto recovery = r.submit(c);
    // Fresh recovery bypasses both normal lanes, then its full control bank cannot occupy
    // every dispatch turn. An explicit stop still overtakes all three.
    r.step();
    CHECK(r.started == std::vector<uint32_t>({3}) && !r.resumptions);
    auto stop = r.submit(r.command(4, 1, E::CanCommandKind::STOP));
    r.nextResult.checkedStandstill = true;
    r.step();
    r.take(stop, E::CanOutcome::SUCCEEDED);
    r.step();
    r.take(first, E::CanOutcome::SUCCEEDED);
    r.step();
    CHECK(r.resumptions == 1 && !r.lineEffects);
    r.step();
    r.take(second, E::CanOutcome::SUCCEEDED);
    r.ready = true;
    r.step();
    r.take(recovery, E::CanOutcome::SUCCEEDED);
    CHECK(r.started == std::vector<uint32_t>({3,4,1,2}) && r.resumptions == 2 && r.lineEffects == 1);
}
void oppositeBootBeforeNewDispatch() {
    Rig r;
    auto c = r.command(100, 0, E::CanCommandKind::MOVE_ABSOLUTE);
    c.id.source = E::CanSource::JOB;
    r.jobTicket = r.submit(c);
    r.bus.axes[1].bootKnown = true;
    r.bus.axes[1].bootUs = r.now + 1;
    r.executor.applicationContext = &r;
    r.executor.beforeDispatch = [](void* context, uint64_t now) {
        Rig& rig = *static_cast<Rig*>(context);
        CHECK(!rig.locks && rig.supervisorCalls == rig.passes);
        const auto status = E::canRuntimeStatus(rig.state);
        CHECK(status.axes[1].bootKnown && status.axes[1].bootUs == now);
        CHECK(E::canRuntimeCancel(rig.state, rig.jobTicket));
    };
    r.step();
    CHECK(r.started.empty());
    r.take(r.jobTicket, E::CanOutcome::CANCELLED);
}
void producerPublishesAfterPassClock() {
    Rig r(true);
    r.executor.applicationContext = &r;
    r.executor.beforeDispatch = [](void* context, uint64_t now) {
        Rig& rig = *static_cast<Rig*>(context);
        auto command = rig.command(101, 0);
        CHECK(E::canRuntimeSubmit(rig.state, command, now + 1, rig.jobTicket) == E::CanAdmission::ACCEPTED);
    };
    r.step();
    CHECK(r.started.empty() && E::canRuntimeStats(r.state).command.depth == 1);
    r.executor.beforeDispatch = nullptr;
    r.step();
    CHECK(r.started == std::vector<uint32_t>({101}));
    CHECK(r.take(r.jobTicket, E::CanOutcome::SUCCEEDED).completedUs == r.now);
}
void admittedStopAndVelocityKeepTheirSettlement() {
    for (auto kind : {E::CanCommandKind::VELOCITY, E::CanCommandKind::STOP, E::CanCommandKind::GROUP_STOP,
                      E::CanCommandKind::RECOVER, E::CanCommandKind::CONSOLE_LINE}) {
        Rig r;
        auto command = r.command(1, 0, kind);
        command.durationMs = 1;
        r.asynchronous = true;
        const auto id = r.submit(command);
        r.step();
        CHECK(!E::canRuntimeCancel(r.state, id));
        r.ready = true;
        r.step();
        r.take(id, E::CanOutcome::SUCCEEDED);
        CHECK(r.cancelled.empty() && r.started.size() == 1);
    }
}
// The backend deliberately holds an active command across a producer call. If worker callbacks
// retain the ingress lock, the producer cannot reserve its fast stop before the timeout.
void concurrentProducerDuringStart() {
    struct Shared {
        E::CanRuntimeDetail::IngressState state;
        std::mutex ingressLock, handoff;
        std::condition_variable cv;
        bool entered = false, stopReserved = false, overlapped = false, cancelled = false;
    } shared;
    E::CanRuntimeHooks hooks;
    hooks.context = &shared;
    hooks.lock = [](void* p) { static_cast<Shared*>(p)->ingressLock.lock(); };
    hooks.unlock = [](void* p) { static_cast<Shared*>(p)->ingressLock.unlock(); };
    CHECK(E::canRuntimeConfigure(shared.state, hooks));
    E::CanCommand move;
    move.kind = E::CanCommandKind::MOVE_ABSOLUTE;
    move.binding.logicalAxisId = move.binding.endpoint.profile = 1;
    move.binding.bindingGeneration = move.binding.configurationGeneration = 1;
    move.speedRpm = 30;
    move.deadlineUs = 100;
    move.id.requestId = 2;
    E::CanIdentity ordinary, urgent;
    CHECK(E::canRuntimeSubmit(shared.state, move, 1, ordinary) == E::CanAdmission::ACCEPTED);
    E::CanExecutor executor;
    executor.context = &shared;
    executor.start = [](void* p, const E::CanCommand& c, uint64_t, E::CanTerminal& out) {
        auto& data = *static_cast<Shared*>(p);
        if (c.kind == E::CanCommandKind::STOP) {
            out.outcome = E::CanOutcome::SUCCEEDED;
            out.checkedStandstill = true;
            return true;
        }
        std::unique_lock<std::mutex> handoff(data.handoff);
        data.entered = true;
        data.cv.notify_all();
        data.overlapped = data.cv.wait_for(handoff, std::chrono::seconds(10), [&data] { return data.stopReserved; });
        return false;
    };
    executor.cancel = [](void* p, const E::CanCommand&, uint64_t) { static_cast<Shared*>(p)->cancelled = true; };
    executor.poll = [](void* p, const E::CanCommand&, uint64_t, E::CanTerminal& out) {
        if (!static_cast<Shared*>(p)->cancelled) return false;
        out.outcome = E::CanOutcome::CANCELLED;
        out.uncertain = true;
        return true;
    };
    bool pass = false;
    std::thread worker([&] { pass = E::canRuntimeService(shared.state, executor, 2); });
    {
        std::unique_lock<std::mutex> lock(shared.handoff);
        CHECK(shared.cv.wait_for(lock, std::chrono::seconds(10), [&] { return shared.entered; }));
    }
    E::CanCommand fast = move;
    fast.kind = E::CanCommandKind::STOP;
    fast.id.source = E::CanSource::CONSOLE;
    fast.fast = true;
    CHECK(E::canRuntimeSubmit(shared.state, fast, 3, urgent) == E::CanAdmission::ACCEPTED);
    CHECK(E::canRuntimeCancel(shared.state, ordinary));
    {
        std::lock_guard<std::mutex> lock(shared.handoff);
        shared.stopReserved = true;
    }
    shared.cv.notify_all();
    worker.join();
    CHECK(pass && shared.overlapped);
    CHECK(E::canRuntimeService(shared.state, executor, 4));
    E::CanTerminal terminal;
    CHECK(E::canRuntimeTake(shared.state, ordinary, terminal) && terminal.uncertain &&
          terminal.outcome == E::CanOutcome::CANCELLED);
    CHECK(E::canRuntimeTake(shared.state, urgent, terminal) && terminal.checkedStandstill &&
          terminal.outcome == E::CanOutcome::SUCCEEDED);
    CHECK(!E::canRuntimeTake(shared.state, ordinary, terminal));
}
} // namespace
int main() {
    offlineBetweenAdmissionAndDispatch();
    transactionalIdentity();
    fairQueuesAndHealth(false);
    fairQueuesAndHealth(true);
    stopsSupersedeBeforeDispatch();
    activeWithdrawalAndExpiry();
    boundedPollAndLifecycle();
    retainedStopsAndNewBoot();
    checkedStopPrecedesInterruptedMovePublication();
    olderStopCannotClearNewerUncertainty();
    uncertainReadDoesNotFence();
    heldStopExcludesQueuedDeviceWork();
    deferredEffectStillHonorsStopAndIdentity();
    withdrawalProvesNoNativeDispatch(false);
    withdrawalProvesNoNativeDispatch(true);
    deferredCancellationAndDeadline();
    deferredDispatchRotationAndSupervision();
    deferredRecoverySharesTurns();
    oppositeBootBeforeNewDispatch();
    producerPublishesAfterPassClock();
    admittedStopAndVelocityKeepTheirSettlement();
    concurrentProducerDuringStart();
    std::printf("can_runtime: %u checks, ingress %zu bytes\n", checks, sizeof(E::CanRuntimeDetail::IngressState));
    return 0;
}
