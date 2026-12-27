// SPDX-License-Identifier: MIT
// Fake GPIO and synthetic CAN server; exercise the ordinary worker and native stop.
#include "ApplicationIo.h"
#include "CanRuntimeMotion.h"
#include "HeadlessJob.h"
#include "HardwareWatchdog.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static unsigned checks = 0;
static bool asyncTraffic = false;
static const char* scenario = "";
#define CHECK(condition) do { ++checks; if (!(condition)) { \
    std::fprintf(stderr, "%s:%d: %s [%s]\n", __FILE__, __LINE__, #condition, scenario); std::abort(); \
} } while (false)
#include "support/MoveRig.h"

namespace {
using namespace MoveRig;

struct Fixture : Rig {
    bool pins[10] = {};
    bool run = false, clockFailed = false, failRun = false;
    unsigned pulses = 0, writes = 0;
    std::string replies;
    E::ApplicationIo io;
    E::ProbePlatform platform;
    E::ProbeApp app;
    L::ReadTarget first, second;
    E::ProbeMotion firstMotion, secondMotion;
    E::ProbeConsole console;
    E::GroupStopMember rows[2];
    E::GroupStop group;
    E::StopLine line;
    E::CanRuntimeDetail::IngressState ingress;
    E::HeadlessJob job;
    E::CanRuntimeMotion worker;

    E::ProbeCallbacks consolePort() {
        E::ProbeCallbacks port;
        port.context = this;
        port.nowUs = [](void* ctx, uint64_t& time) {
            const auto& r = *static_cast<Fixture*>(ctx);
            time = r.clockFailed ? UINT64_MAX : r.now;
            return !r.clockFailed;
        };
        port.writeByte = [](void* ctx, uint8_t byte) {
            static_cast<Fixture*>(ctx)->replies.push_back(char(byte));
            return true;
        };
        return port;
    }
    E::StopLinePins linePins(bool pulse) {
        E::StopLinePins p;
        p.context = this;
        p.writeRun = [](void* ctx, bool active) {
            auto& r = *static_cast<Fixture*>(ctx);
            ++r.writes;
            if (r.failRun) return M::Status(M::Err::INVALID_CONFIG, 23, "output failed");
            r.run = active;
            return M::Ok();
        };
        if (pulse) p.writePulse = [](void* ctx, bool) {
            ++static_cast<Fixture*>(ctx)->pulses;
            return M::Ok();
        };
        return p;
    }
    static E::StopLineConfig lineTiming(bool pulse) {
        E::StopLineConfig timing;
        if (pulse) {
            timing.pulseHalfPeriodUs = 100;
            timing.tripGapUs = 500;
        }
        return timing;
    }
    Fixture(bool pair, unsigned wiredNode = 1, bool relay = false, bool pulse = false)
        : Rig(pair), platform(consolePort()), app(owner, platform),
          first(current()), second(pair ? current(2) : current()),
          firstMotion(app, owner, a, first, one.coordinates, one.witness),
          secondMotion(app, owner, two.a, second, two.coordinates, two.witness),
          console(app, owner, platform), group(app, owner, rows, 2), line(linePins(pulse), lineTiming(pulse)),
          job(ingress), worker(console, owner, ingress, job) {
        E::ApplicationIoBoard b;
        b.logicalAxisId[0] = target(wiredNode).channel.binding.logicalAxisId;
        b.responseBudgetUs[0] = 100;
        for (unsigned i = 0; i < 4; ++i) {
            b.inputs[i] = E::AppIoPin(int(i), 1);
            b.debounceUs[i] = 90;
        }
        b.outputs[1] = E::AppIoPin(4, 1);
        if (relay) b.outputs[0] = E::AppIoPin(5, 1);
        for (unsigned i = 0; i < 4; ++i) b.outputs[3 + i] = E::AppIoPin(int(6 + i), 1);
        b.brakeEngageUs[0] = 300;
        b.brakeReleaseUs[0] = 400;
        E::AppIoHooks h;
        h.context = this;
        h.valid = [](void*, int gpio, bool) { return gpio >= 0 && gpio < 10; };
        h.configureInput = [](void*, int, bool) { return true; };
        h.read = [](void* ctx, int pin, bool& high) { high = static_cast<Fixture*>(ctx)->pins[pin]; return true; };
        h.write = [](void* ctx, int pin, bool high) { static_cast<Fixture*>(ctx)->pins[pin] = high; return true; };
        pins[1] = true; // Closed enable permit.
        CHECK(io.begin(b, h, now));
        console.attachApplicationIo(&io, nullptr, 100000);
        CHECK(E::canRuntimeConfigure(ingress, E::CanRuntimeHooks()));
        CHECK(app.select(first) && app.openAxis(a, first, L::SettingsModel::CL86_C, now));
        CHECK(console.attachMotion(firstMotion));
        if (pair) {
            CHECK(app.openAxis(two.a, second, L::SettingsModel::CL86_C, now));
            CHECK(console.attachMotion(secondMotion));
        }
        CHECK(line.begin(now) && group.attachLine(line));
        CHECK(console.attachGroupStop(group) && console.attachStopLine(line));
        for (unsigned n = 1; n <= nodes; ++n) {
            // Establish native stop prerequisites through the existing read/write fixture.
            writeThrough(0x6040, 2, 15, n);
            readState(axis(n).state, STATE_MASK | bit(L::StateBlock::FEEDBACK), n);
            E::StopPolicy policy;
            policy.deadlineUs = now + LEAD;
            policy.options.service = reads();
            policy.options.observationIntervalUs = 1000;
            CHECK((n == 1 ? firstMotion : secondMotion).setStopPrerequisites(axis(n).state, policy));
        }
        tick();
        tick();
        CHECK(io.enablePermitted());
        if (!pulse) CHECK(line.service(now, true) && line.release(now) && run);
    }
    void tick(uint64_t delta = TICK) {
        const uint64_t next = now + delta;
        worker.sampleBoardInputs(next); // Ordinary firmware ordering: inputs before owner / preflight.
        turn(next);
        platform.service();
        console.service(now);
        CHECK(E::canRuntimeService(ingress, worker.executor(), now));
    }
    unsigned occupyChannel() {
        C::SdoTransfer t;
        t.channel = first.channel;
        t.deadlineUs = now + LEAD;
        t.operation = t.request = a.beginOperation(t.deadlineUs, now);
        t.step = 1;
        t.index = 0x2100;
        t.size = 2;
        t.responseTimeoutUs = RESPONSE;
        holdAdapter();
        CHECK(a.admitPrepared(t, now) == O::BusAdmission::ACCEPTED);
        const unsigned frame = wire.sentCount;
        tick(20);
        CHECK(wire.sentCount == frame + 1 && wire.pending[frame] && frameIndex(wire.sent[frame]) == 0x2100);
        return frame;
    }
    void untilTerminal(E::AppInput input) {
        for (unsigned i = 0; i < 200 && !io.evidence(input).terminal; ++i) tick();
        CHECK(io.evidence(input).terminal);
    }
    void command(const char* lineText) {
        replies.clear();
        while (*lineText) console.feed(uint8_t(*lineText++), now);
        console.feed('\n', now);
        for (unsigned i = 0; i < 70 && replies.find('\n') == std::string::npos; ++i) tick();
        CHECK(replies.find('\n') != std::string::npos);
    }
    void acquireState() {
        CHECK(app.requestOrdinaryStateAt(first, now, now + LEAD, reads(), STATE_MASK));
        for (unsigned i = 0; i < 50 && app.readContext().state == M::ReadState::ACTIVE; ++i) {
            tick();
            CHECK(app.service(now));
            if (owner.result(app.pendingRequest())) CHECK(app.advanceRead(now));
        }
        CHECK(app.readContext().state == M::ReadState::SUCCEEDED);
    }
};
void switchOnBusyChannel(bool delivered) {
    scenario = delivered ? "delayed stop TX" : "confirmed unsent stop";
    Fixture r(false);
    const auto role = E::AppInput::LIMIT_0;
    const auto& e = r.io.evidence(role);
    const unsigned poll = r.occupyChannel();
    r.pins[2] = true;
    r.tick(10);
    r.pins[2] = false;
    r.tick(50);
    r.pins[2] = true;
    r.tick(10);
    const uint64_t lastEdge = r.now;
    r.tick(89);
    CHECK(!e.requested && r.wire.sentCount == poll + 1);
    r.tick(1);
    CHECK(e.requested && e.token && e.edgeUs == lastEdge && e.requestUs == lastEdge + 90);
    r.tick(50);
    CHECK(!e.tx && !e.standstill && !e.terminal && r.wire.pending[poll]);
    r.releaseAdapter(poll, true);
    r.holdAdapter(); // The poll settles; the separate stop word now waits in the adapter.
    const unsigned stop = poll + 1;
    for (unsigned i = 0; i < 10 && r.wire.sentCount <= stop; ++i) r.tick(30);
    CHECK(r.wire.sentCount == stop + 1 && r.wire.pending[stop]);
    CHECK(OwnerRig::sdoFrame(r.wire.sent[stop], 0x601, 0x2b, 0x6040, 0));
    CHECK(!e.tx && !e.standstill);
    r.tick(75);
    CHECK(!e.tx && !e.standstill);
    r.releaseAdapter(stop, delivered);
    const uint64_t reported = r.now + 50;
    r.tick(50);
    if (delivered) {
        for (unsigned i = 0; i < 30 && !e.tx; ++i) r.tick(50);
        CHECK(e.tx && e.txUs == reported && !e.standstill);
    }
    r.untilTerminal(role);
    CHECK(e.tx == delivered && e.standstill == delivered);
    CHECK(e.budgetExceeded == delivered);
    CHECK(e.terminalUs > e.requestUs && (!e.tx || e.terminalUs > e.txUs));
    if (!delivered) {
        r.tick(); // Worker collects the input result; its unresolved stop fence survives.
        CHECK(r.worker.boardAxisBlocked());
        E::WatchdogHealth health;
        health.serviced = true;
        health.lastServiceUs = r.now;
        health.unrecoverableAxis = r.worker.boardAxisBlocked();
        CHECK(r.run);
        r.worker.serviceBoardOutputs(health);
        CHECK(!r.run && !r.line.status().healthy && !r.line.release(r.now));
    }
    r.command("@410 board-io input limit0");
    // A group notice from the line trip can precede this command's reply.
    if (!delivered) {
        for (unsigned i = 0; i < 80; ++i) r.tick();
        CHECK(r.replies.find("\"cause\":\"line-trip\"") != std::string::npos);
        CHECK(r.replies.find("\"outcome\":\"UNCONFIRMED\"") != std::string::npos);
    }
    CHECK(r.replies.find("\"id\":410") != std::string::npos);
    const std::string txStamp = delivered ? "\"" + std::to_string(e.txUs) + "\"" : "null";
    const std::string standstillStamp = delivered ? "\"" + std::to_string(e.terminalUs) + "\"" : "null";
    CHECK(r.replies.find("\"tx_report_us\":" + txStamp) != std::string::npos);
    CHECK(r.replies.find("\"standstill_us\":" + standstillStamp) != std::string::npos);
}
void buttonAndGroup() {
    scenario = "normally closed stop loop and independent group stops";
    Fixture r(C::SdoClient::CHANNELS >= 2);
    const auto role = E::AppInput::STOP_BUTTON;
    const unsigned start = r.wire.sentCount;
    r.pins[0] = true; // An open wire takes the same electrical state as the stop button.
    r.tick();
    CHECK(r.run && !r.io.evidence(role).requested);
    r.tick();
    CHECK(!r.run && r.io.evidence(role).requested && !r.io.enablePermitted());
    r.untilTerminal(role);
    CHECK(r.io.evidence(role).standstill);
    CHECK(downloadsFrom(r, start, 0x6040, 1) == 1);
    if (r.nodes == 2) CHECK(downloadsFrom(r, start, 0x6040, 2) == 1);
    const unsigned stopped = r.wire.sentCount;
    r.pins[0] = false;
    r.tick();
    r.tick();
    CHECK(!r.run && r.io.enablePermitted() && r.wire.sentCount == stopped);
    CHECK(r.line.service(r.now, true) && r.line.release(r.now) && r.run);
    r.tick();
    CHECK(r.wire.sentCount == stopped); // No enable, reset, clear or replay on either release.
}
void queuedEnableAndBrake() {
    scenario = "permit lost after submit and brake engagement before drive release";
    Fixture r(false);
    E::CanCommand c;
    c.kind = E::CanCommandKind::ENABLE;
    c.id.requestId = 42;
    c.binding = r.first.channel.binding;
    c.deadlineUs = r.now + LEAD;
    E::CanIdentity id;
    CHECK(E::canRuntimeSubmit(r.ingress, c, r.now, id) == E::CanAdmission::ACCEPTED);
    const unsigned start = r.wire.sentCount;
    r.pins[1] = false;
    r.tick();
    E::CanTerminal t;
    CHECK(E::canRuntimeTake(r.ingress, id, t));
    CHECK(t.outcome == E::CanOutcome::REFUSED && std::strstr(t.status.msg, "permit"));
    CHECK(r.wire.sentCount == start && !r.pins[4]);
    r.pins[1] = true;
    r.tick();
    r.tick();
    r.command("@501 board-io brake 0 release");
    CHECK(!r.pins[4]); // An existing session and an earlier enable command are insufficient.
    r.acquireState();
    const unsigned afterRead = r.wire.sentCount;
    r.command("@502 board-io brake 0 release");
    CHECK(r.pins[4] && r.wire.sentCount == afterRead);
    c.kind = E::CanCommandKind::RELEASE;
    ++c.id.requestId;
    CHECK(E::canRuntimeSubmit(r.ingress, c, r.now, id) == E::CanAdmission::ACCEPTED);
    r.tick(1);
    CHECK(!r.pins[4] && r.wire.sentCount == afterRead);
    CHECK(E::canRuntimeTake(r.ingress, id, t));
    CHECK(t.outcome == E::CanOutcome::REFUSED && std::strstr(t.status.msg, "brake"));
    r.tick(100001); // Board's maximum age for each field of the status report.
    r.command("@503 board-io brake 0 release");
    CHECK(!r.pins[4] && r.wire.sentCount == afterRead);
}
void logicalAxisMapping() {
    scenario = "home switch maps to board axis ID on second live channel";
    if (C::SdoClient::CHANNELS < 2) return;
    Fixture r(true, 2);
    const unsigned start = r.wire.sentCount;
    r.pins[3] = true;
    r.tick();
    r.tick();
    r.untilTerminal(E::AppInput::HOME_0);
    CHECK(r.io.evidence(E::AppInput::HOME_0).standstill);
    CHECK(!downloadsFrom(r, start, 0x6040, 1) && downloadsFrom(r, start, 0x6040, 2) == 1);
}
void supplyRelayInvalidatesTorqueEvidence() {
    scenario = "relay cycle requires a new enabled report";
    Fixture r(false, 1, true);
    CHECK(!r.pins[4] && !r.pins[5]);
    r.command("@601 board-io relay on");
    CHECK(r.pins[5]);
    r.acquireState();
    const unsigned start = r.wire.sentCount;
    r.command("@602 board-io brake 0 release");
    CHECK(r.pins[4]);
    r.command("@603 board-io relay off");
    CHECK(!r.pins[4] && r.pins[5]); // Engage first; remove power on the next explicit call.
    r.command("@604 board-io relay off");
    CHECK(!r.pins[4] && !r.pins[5]);
    r.command("@605 board-io relay on");
    CHECK(!r.pins[4] && r.pins[5]);
    r.command("@606 board-io brake 0 release");
    CHECK(!r.pins[4] && r.wire.sentCount == start);
    CHECK(r.app.releaseRead());
    r.acquireState();
    r.command("@607 board-io brake 0 release");
    CHECK(r.pins[4] && !downloadsFrom(r, start, 0x6040, 1));
}
void brakeAndIndicators() {
    scenario = "conflicting alarm layouts, board fault and retained stop inhibit";
    Fixture r(false);
    r.drive.monitor |= L::MONITOR_RUNNING;
    r.acquireState();
    r.worker.updateBoardLeds(true, r.now);
    CHECK(r.pins[6] && r.pins[7] && !r.pins[8] && r.pins[9]);
    r.command("@701 board-io output moving");
    CHECK(r.replies.find("\"active\":true") != std::string::npos);
    bool fault = true;
    E::CanRuntimeMotion::Board board;
    board.context = &fault;
    board.fault = [](void* ctx, const M::Binding&) { return *static_cast<bool*>(ctx); };
    r.worker.setBoard(board);
    r.worker.updateBoardLeds(false, r.now);
    CHECK(!r.pins[6] && r.pins[7] && r.pins[8] && !r.pins[9]);
    r.command("@702 board-io brake 0 release");
    CHECK(!r.pins[4] && r.replies.find("\"ok\":false") != std::string::npos);
    fault = false;
    for (uint16_t alarm : {uint16_t(0x0008), uint16_t(0x0080)}) {
        CHECK(r.app.releaseRead());
        r.drive.status = IDLE_STATUS | alarm;
        r.drive.monitor = L::MONITOR_POSITION_COMPLETE;
        r.acquireState();
        r.command("@703 board-io brake 0 release");
        CHECK(!r.pins[4] && r.replies.find("\"ok\":false") != std::string::npos);
    }
    CHECK(r.app.releaseRead());
    r.drive.status = IDLE_STATUS;
    r.acquireState();
    CHECK(r.firstMotion.brakeReleaseEvidence(r.now, 100000));
    CHECK(r.line.stop(E::StopLineCause::REQUEST, r.now));
    r.command("@704 board-io brake 0 release");
    CHECK(!r.pins[4]);
    CHECK(r.line.service(r.now, true) && r.line.release(r.now));
    r.command("@705 board-io brake 0 release");
    CHECK(!r.pins[4]); // The previous enabled report predates the wired stop.
    CHECK(r.app.releaseRead());
    r.acquireState();
    E::CanCommand c;
    c.kind = E::CanCommandKind::STOP;
    c.id.requestId = 79;
    c.binding = r.first.channel.binding;
    c.deadlineUs = r.now + 1;
    E::CanIdentity id;
    CHECK(E::canRuntimeSubmit(r.ingress, c, r.now, id) == E::CanAdmission::ACCEPTED);
    r.tick();
    E::CanTerminal t;
    CHECK(E::canRuntimeTake(r.ingress, id, t) && t.outcome == E::CanOutcome::EXPIRED);
    CHECK(E::canRuntimeStatus(r.ingress).axes[0].motionInhibited);
    r.command("@706 board-io brake 0 release");
    CHECK(!r.pins[4] && r.replies.find("\"ok\":false") != std::string::npos);
}
// The ESP platform latches a bad sample. Exercise the same board pass with
// a debouncing STOP edge. No console turn or group outcome can be inferred.
void failedOwnerClock(bool chip, bool failedWrite) {
    scenario = "clock loss before input sampling";
    Fixture r(false, 1, false, true);
    const auto timing = Fixture::lineTiming(true);
    E::StopLineBoard pins;
    pins.runPin = 10;
    pins.runLevel = 1;
    pins.pulsePin = 11;
    pins.pulseHalfPeriodUs = timing.pulseHalfPeriodUs;
    pins.tripGapUs = timing.tripGapUs;
    E::HardwareWatchdogBoard board;
    board.chip = E::WatchdogChip::SP706REN_L_TR;
    board.minimumTimeoutUs = 1000000;
    E::HardwareWatchdog watchdog(r.line, pins, board, E::WatchdogTrialHooks());
    if (chip) {
        CHECK(watchdog.begin(r.now, false));
        r.console.attachApplicationIo(&r.io, &watchdog, 100000);
    }
    E::WatchdogHealth health;
    health.serviced = true;
    for (unsigned i = 0; i < 3; ++i) {
        r.now += timing.pulseHalfPeriodUs;
        health.lastServiceUs = r.now;
        r.worker.serviceBoardOutputs(health);
    }
    CHECK(r.pulses == 3 && (chip ? watchdog.release(r.now) : r.line.release(r.now)) && r.run);
    const auto last = r.line.status().latestUs;
    const auto sent = r.wire.sentCount;
    const auto writes = r.writes;
    r.pins[0] = true;
    uint64_t start = 0;
    CHECK(r.worker.beginBoardPass(start) && start == r.now);
    r.clockFailed = true;
    r.failRun = failedWrite;
    for (unsigned i = 0; i < 2; ++i) {
        r.now += timing.pulseHalfPeriodUs;
        CHECK(!r.worker.beginBoardPass(start) && start == last);
        CHECK(!r.io.evidence(E::AppInput::STOP_BUTTON).requested);
        r.worker.serviceBoardOutputs(health);
        CHECK(r.line.status().latestUs == last && r.line.status().changedUs == last);
        CHECK(!r.line.status().healthy && r.line.status().trips == 1 && r.pulses == 3);
        CHECK(r.line.status().state == (failedWrite ? E::StopLineState::UNKNOWN : E::StopLineState::STOPPED));
        CHECK(r.writes > writes && r.run == failedWrite && !r.line.release(last));
        CHECK(!r.group.result().id && r.wire.sentCount == sent);
    }
    r.failRun = false;
    r.worker.serviceBoardOutputs(health);
    CHECK(!r.run && r.line.status().state == E::StopLineState::STOPPED && r.pulses == 3);
}
// A board can fit WDI without declaring the SP706. A delayed call
// must not renew an old owner pass just because it can still write a pin.
void delayedOwnerPass() {
    scenario = "plain line with delayed owner evidence";
    Fixture r(false, 1, false, true);
    E::WatchdogHealth health;
    health.serviced = true;
    const auto timing = Fixture::lineTiming(true);
    for (unsigned i = 0; i < 3; ++i) {
        health.lastServiceUs = r.now;
        r.now += timing.pulseHalfPeriodUs;
        r.worker.serviceBoardOutputs(health);
    }
    const auto expires = health.lastServiceUs + timing.tripGapUs;
    CHECK(r.pulses == 3 && r.line.release(expires - 1));
    CHECK(r.line.stop(E::StopLineCause::REQUEST, expires - 1));
    CHECK(!r.line.release(expires) && !r.run);
    r.now = expires;
    r.worker.serviceBoardOutputs(health);
    CHECK(!r.line.status().healthy && r.pulses == 3 && !r.line.release(r.now));
    for (unsigned i = 0; i < 3; ++i) {
        r.now += timing.pulseHalfPeriodUs;
        health.lastServiceUs = r.now;
        r.worker.serviceBoardOutputs(health);
    }
    CHECK(r.pulses == 6 && !r.run && r.line.release(r.now));
    r.now += timing.pulseHalfPeriodUs;
    r.worker.serviceBoardOutputs(health);
    CHECK(r.pulses == 6 && r.run);
    r.now = health.lastServiceUs + timing.tripGapUs;
    r.worker.serviceBoardOutputs(health);
    CHECK(!r.run && !r.line.status().healthy && r.pulses == 6);
}
void watchdogConsole() {
    scenario = "watchdog console reports vulnerable pulse wiring and attended-test refusal";
    Fixture r(false, 1, false, true);
    const E::StopLineConfig timing = Fixture::lineTiming(true);
    E::StopLineBoard wiring;
    wiring.runPin = 10;
    wiring.runLevel = 1;
    wiring.pulsePin = 11;
    wiring.pulseHalfPeriodUs = timing.pulseHalfPeriodUs;
    wiring.tripGapUs = timing.tripGapUs;
    E::HardwareWatchdogBoard board;
    board.chip = E::WatchdogChip::SP706REN_L_TR;
    board.minimumTimeoutUs = 1000000;
    board.wdoToMr = true;
    E::HardwareWatchdog supervisor(r.line, wiring, board, E::WatchdogTrialHooks());
    CHECK(supervisor.begin(r.now, true));
    r.console.attachApplicationIo(&r.io, &supervisor, 100000);
    r.command("@901 watchdog status");
    CHECK(r.replies.find("\"configured\":true") != std::string::npos &&
          r.replies.find("\"dip_unobserved\":true") != std::string::npos &&
          r.replies.find("\"frozen_run_pulses\":true") != std::string::npos &&
          r.replies.find("\"reset_reported\":true") != std::string::npos);
    r.command("@902 watchdog test");
    CHECK(r.replies.find("\"ok\":false") != std::string::npos);
}
} // namespace
int main() {
    switchOnBusyChannel(true);
    switchOnBusyChannel(false);
    buttonAndGroup();
    queuedEnableAndBrake();
    logicalAxisMapping();
    supplyRelayInvalidatesTorqueEvidence();
    brakeAndIndicators();
    for (bool chip : {false, true}) {
        failedOwnerClock(chip, false);
        failedOwnerClock(chip, true);
    }
    delayedOwnerPass();
    watchdogConsole();
    std::printf("board IO runtime: %u checks passed\n", checks);
}
