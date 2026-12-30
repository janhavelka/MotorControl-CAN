// SPDX-License-Identifier: MIT
// The shared console on the S2 bench image (BenchConsole) through the real firmware assembly, owner,
// SDO engine, application, BenchRoute, AxisSession and ProbeMotion, against the bench route suite's
// synthetic one-frame driver and two synthetic drives (support/BenchDrive.h). Every value, word response
// and movement here is manufactured by that fake: nothing shows what a CL86-C does.
#include "BenchConsole.h"
#include "BenchRoute.h"
#include "HeadlessJob.h"
#include "Soak.h"
#include "NodeSupervisor.h"
#include "SupervisedTransfer.h"
#include "SupervisorRecovery.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
namespace L = M::LICHUAN_C;
namespace E = MotorControlCANExample;
namespace O = MotorControlCANOwner;
namespace {
unsigned checks = 0;
const char* scenario = "";
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(c)) {                                                                                \
            std::fprintf(stderr, "%s:%d: %s [%s]\n", __FILE__, __LINE__, #c, scenario);            \
            std::abort();                                                                          \
        }                                                                                          \
    } while (false)
} // namespace
#include "support/BenchDrive.h"
namespace {
using namespace BenchDrive;

bool has(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}
size_t count(const std::string& text, const char* part) {
    size_t found = 0;
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1))
        ++found;
    return found;
}
// main.cpp's objects in its order: firmware, the route and its two sessions, then the console, its two
// blocks and one motion attachment per node.
struct Rig {
    C::SdoClient services;
    Console uart;
    Driver driver;
    E::AcquisitionRecord evidenceRecord;
    E::RouteRecord routeRecord;
    E::FirmwareProbe firmware;
    E::AxisSession one, two;
    E::BenchRoute route;
    E::RouteWork work;
    struct Blocks {
        alignas(E::ProbeDevice) unsigned char device[sizeof(E::ProbeDevice)];
        alignas(E::ProbeConsole) unsigned char console[sizeof(E::ProbeConsole)];
        alignas(E::BenchConsole) unsigned char bench[sizeof(E::BenchConsole)];
    } blocks;
    E::KeptPdoIdentifiers pdoIdentifiers; // main.cpp's list for the TWAI interface (S25), beyond every console.
    // The console in the rig's own blocks, or, with a heap, placed as main.cpp places it (BenchConsole::place).
    // live follows a close (null) and a reopen; console names the first one, for the tests that never close it.
    E::BenchConsole* live;
    E::BenchConsole& console;
    alignas(E::ProbeMotion) unsigned char motionStorage[2][sizeof(E::ProbeMotion)];
    E::AxisRecords records[2];
    E::BenchAxis axis1, axis2;
    E::BenchActivity activity;
    E::BenchConsoleStorage storage() {
        E::BenchConsoleStorage value;
        value.device = blocks.device;
        value.console = blocks.console;
        return value;
    }
    explicit Rig(bool attachAxes = true, const E::BenchAllocator* heap = nullptr)
        : firmware(services, driver.callbacks(), uart.callbacks(), &evidenceRecord), one(firmware.owner()), two(firmware.owner()),
          route(firmware, services, E::RouteCallbacks(), &routeRecord),
          live(heap ? E::BenchConsole::place(firmware, services, *heap)
                    : new (blocks.bench) E::BenchConsole(firmware, services, storage())),
          console(*live), axis1(firmware, one, motionStorage[0], records[0], &route.enableFaultHold(1)),
          axis2(firmware, two, motionStorage[1], records[1], &route.enableFaultHold(2)) {
        CHECK(live && live->console().attachPdoIdentifiers(pdoIdentifiers)); // As main.cpp's consoleStorage.
        driver.console = &uart;
        driver.drives[0].node = 1;
        driver.drives[1].node = 2;
        // main.cpp's dispatcher: the console's own motion downloads first and never further, then the route.
        E::DownloadPreflight check;
        check.context = this;
        check.check = [](void* context, O::SequenceId sequence, const C::SdoTransfer& transfer, uint64_t now) {
            Rig& r = *static_cast<Rig*>(context);
            if (r.live && r.live->ownsDownload(sequence, transfer))
                return r.live->preflight(sequence, transfer, now);
            return r.route.preflight(sequence, transfer, now);
        };
        firmware.setPreflight(check);
        E::FirmwareConfig config;
        config.configured = true;
        config.controller.txPin = 17;
        config.controller.rxPin = 16;
        config.controller.bitrate = 1000000;
        config.controller.sdkTxQueueDepth = 1;
        config.controller.rxQueueDepth = 16;
        CHECK(firmware.begin(config));
        CHECK(route.attach(1, one) && route.attach(2, two) && route.attachWork(work));
        route.setCaps(E::RouteCaps::campaign()); // The optional guard, which testArmingAndMove exercises.
        CHECK(live->attachRoute(route));
        if (attachAxes) {
            CHECK(console.attachAxis(1, axis1) && console.attachAxis(2, axis2));
            CHECK(!console.attachAxis(1, axis2) && console.hasAxis(1) && console.hasAxis(2));
        }
    }
    // The bench's `o`: main.cpp's ensureRoute for both nodes, then the console's host facts.
    void open() {
        for (unsigned node = 1; node <= 2; ++node) {
            C::SdoChannel channel;
            channel.binding.logicalAxisId = node;
            channel.binding.endpoint.profile = 1;
            channel.binding.endpoint.address = node;
            channel.binding.bindingGeneration = channel.binding.configurationGeneration = 1;
            channel.clientToServerId = 0x600 + node;
            channel.serverToClientId = 0x580 + node;
            CHECK(services.configure(uint8_t(node - 1), channel, false, true));
            C::NetworkRoute network;
            network.binding = channel.binding;
            network.generation = 1;
            network.heartbeatId = 0x700 + node;
            network.emcyId = 0x80 + node;
            CHECK(services.configureNetwork(uint8_t(node - 1), network, C::NetworkObserver(), uart.now));
        }
        CHECK(live->open(1000000));
    }
    // A placed console that close() did not give back ends here; its blocks stay with the test's heap.
    ~Rig() {
        if (live)
            live->~BenchConsole();
    }
    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;
    L::ReadTarget target(unsigned node) const {
        L::ReadTarget value;
        value.channel = *services.channel(uint8_t(node - 1));
        value.nodeGeneration = services.node(uint8_t(node - 1))->route.generation;
        return value;
    }
    // main.cpp's activity, through its own policy (BenchConsole.h), for the bench state this rig can hold: a
    // route record, and the dump and retained response that Image models.
    E::BenchHolds bench;
    void derive() {
        bench.trial = route.record();
        bench.controller = true;
        activity = E::benchActivity(bench);
    }
    // main.cpp's turn: firmware, route, then the console and its notice.
    std::string notices;
    // With RuntimeLanes attached, main.cpp's command executor: console lines pass through its lanes.
    void (*runtime)(void*, uint64_t) = nullptr;
    void* runtimeContext = nullptr;
    // With StartupAxes attached, main.cpp's followStartupAxes, after the console's service in each pass.
    void (*placement)(void*, uint64_t) = nullptr;
    void* placementContext = nullptr;
    // Both drives' producer heartbeat (Pre-operational) every heartbeatUs from the next turn on; 0 sends none. A
    // drive that is off sends none.
    uint64_t heartbeatUs = 0, heartbeatDue = 0;
    // With s2Receive, the S2 image's receive timing for SDO replies, and main.cpp's upload-experiment grant.
    // The fake answers a request handed off in the previous turn, at that turn's time (the console's time,
    // FirmwareProbe::dispatchAdmitted). Since 2026-12-14 IdfTwaiDriver::submit proves a receive boundary right after
    // each successful transmit (test/twai_driver_test.cpp, submissionProvesAReceiveBoundary), so the real shim
    // starts a reply's receive interval after its request's handoff: here the handoff time plus 1 us, and the reply
    // qualifies ordinary SDO service (SdoClient::recordSdo). With s2OldShim, the image before that change: the
    // interval starts at the last poll that found the queue empty, which on the S2 comes earlier in the pass than
    // the console's admission and its pass-tail handoff, and the next pass finds the reply already queued. Such a
    // reply settles its request but does not qualify ordinary SDO service. main.cpp grants ProbeApp's next
    // UNQUALIFIED read an upload experiment at the start of each pass in both images.
    bool s2Receive = false, s2OldShim = false;
    uint32_t s2Operation[2] = {}, s2Step[2] = {};
    void s2Pass() {
        // The previous turn's handoff was at uart.now - 1000; receivedLatestUs stays the fake's now - 100.
        for (unsigned i = 0; i < driver.count; ++i) {
            O::ReceivedFrame& f = driver.incoming[(driver.head + i) % 16];
            if (f.frame.id > 0x580 && f.frame.id < 0x600 && f.receiveBoundsKnown)
                f.receivedEarliestUs = s2OldShim ? uart.now - 1000 : uart.now - 1000 + 1;
        }
        // main.cpp's grant; its serial is drawn above the channel's last grant, as the PDO review draws its own.
        const L::ReadContext& read = firmware.app().readContext();
        L::PreparedRead next;
        if (read.state != M::ReadState::ACTIVE || firmware.app().pendingRequest().owner ||
            !L::nextRead(read, uart.now, next) || !next.ready)
            return;
        const unsigned slot = read.target.channel.binding.endpoint.address - 1;
        uint32_t serial = 0, operation = 0;
        if (slot < 2 && next.transfer.readEffect == C::SdoReadEffect::UNQUALIFIED &&
            (next.transfer.operation != s2Operation[slot] || next.transfer.step != s2Step[slot]) &&
            services.lastExperiment(uint8_t(slot), serial, operation) && serial != UINT32_MAX &&
            services.authorizeUploadExperiment(uint8_t(slot), next.transfer, read.target.nodeGeneration, serial + 1,
                                               uart.now)) {
            s2Operation[slot] = next.transfer.operation;
            s2Step[slot] = next.transfer.step;
        }
    }
    void turn() {
        uart.now += 1000;
        if (heartbeatUs && uart.now >= heartbeatDue && driver.count < 13) {
            for (unsigned node = 1; node <= 2; ++node) {
                if (driver.drives[node - 1].off)
                    continue; // A powered-off drive sends no heartbeat.
                M::Frame beat = frame(0x700 + node, 1);
                beat.data[0] = 0x7f;
                driver.push(beat);
            }
            heartbeatDue = uart.now + heartbeatUs;
        }
        driver.deliver();
        if (s2Receive)
            s2Pass();
        firmware.service();
        route.service(firmware.owner().lastTimeUs());
        derive();
        if (live)
            live->service(uart.now, activity);
        if (placement && live)
            placement(placementContext, uart.now);
        if (runtime)
            runtime(runtimeContext, uart.now); // main.cpp's espCanService, after the console in each pass.
        // main.cpp's one-shot response path, once no console record is still being handed over, which the line
        // would split. With the UART queue empty, as here, the line lands whole behind what was written.
        if (live && live->notice() && !live->outputPending() && !firmware.platform().stats().outputUsed) {
            notices += live->notice();
            uart.output += live->notice();
            live->clearNotice();
        }
    }
    void turns(unsigned n) {
        for (unsigned i = 0; i < n; ++i)
            turn();
    }
    // Every byte of one line as main.cpp hands it over, with its CR.
    E::ConsoleInput send(const std::string& text) {
        derive();
        CHECK(live);
        E::ConsoleInput result = E::ConsoleInput::COLLECTING;
        for (char c : text) {
            result = live->take(uint8_t(c), uart.now, activity);
            CHECK(result == E::ConsoleInput::COLLECTING);
        }
        result = live->take('\r', uart.now, activity);
        CHECK(result != E::ConsoleInput::COLLECTING);
        if (result == E::ConsoleInput::REFUSED)
            uart.output += live->reply(); // main.cpp's one-shot response path.
        return result;
    }
    // Send one line and service until the console is quiet; returns what it printed.
    std::string command(const std::string& text, unsigned limit = 400) {
        const size_t mark = uart.output.size();
        send(text);
        for (unsigned i = 0; i < limit; ++i)
            turn();
        return uart.output.substr(mark);
    }
    unsigned uploads() const {
        unsigned n = 0;
        for (const M::Frame& f : driver.requests)
            n += f.data[0] == 0x40;
        return n;
    }
    unsigned downloadsFrom(size_t first) const {
        unsigned n = 0;
        for (size_t i = first; i < driver.requests.size(); ++i)
            n += driver.requests[i].data[0] != 0x40 && driver.requests[i].data[0] != 0x80;
        return n;
    }
    // The bench route suite's helpers: a route through BenchRoute, its release, a pre-operational heartbeat.
    const char* begin(const E::RoutePlan& plan) {
        if (E::isArming(plan.kind)) {
            primeLimits(route, services, driver.drives[plan.node - 1], plan.node, uart.now);
            if (plan.kind == E::RouteKind::ARM_MOVE_PAIR || plan.kind == E::RouteKind::ARM_VELOCITY_PAIR) {
                const unsigned other = 3u - plan.node;
                primeLimits(route, services, driver.drives[other - 1], other, uart.now);
            }
        }
        return route.begin(plan, uart.now);
    }
    const char* start(const std::string& text) {
        E::RoutePlan plan;
        CHECK(E::parseRouteCommand(text.data(), text.size(), plan));
        return begin(plan);
    }
    const E::RouteRecord& run(const std::string& text) {
        const char* refusal = start(text);
        if (refusal)
            std::fprintf(stderr, "refused %s: %s\n", text.c_str(), refusal);
        CHECK(!refusal);
        for (unsigned i = 0; i < 80000 && route.active(); ++i)
            turn();
        CHECK(!route.active() && route.record() && route.record()->terminal);
        return *route.record();
    }
    void release() {
        turns(5);
        CHECK(route.release());
    }
    void heartbeat(unsigned node) {
        M::Frame beat = frame(0x700 + node, 1);
        beat.data[0] = 0x7f;
        driver.push(beat);
        turns(3);
    }
};
// Every printed line ends in a newline and is either one whole console record or one bench line.
void wholeLines(const std::string& output) {
    size_t at = 0;
    while (at < output.size()) {
        const size_t end = output.find('\n', at);
        CHECK(end != std::string::npos);
        const std::string line = output.substr(at, end - at);
        if (line[0] == '{')
            CHECK(line.compare(0, 37, "{\"schema\":\"motorcontrolcan.console/1\"") == 0 && line.back() == '}' &&
                  count(line, "{\"schema\"") == 1);
        else
            CHECK(line.find('{') == std::string::npos);
        at = end + 1;
    }
}
std::string id(uint32_t& trial) {
    return std::to_string(++trial);
}
// P2 and P3 on one node, as the bench route suite runs them: the latest acknowledged word is then 000F.
void enabled(Rig& r, uint32_t& trial, unsigned node = 1) {
    const std::string n = std::to_string(node);
    CHECK(r.run("M" + n + "," + id(trial) + ",1,1,200").failure == E::RouteFailure::NONE);
    r.release();
    r.heartbeat(node);
    CHECK(r.run("E" + n + "," + id(trial) + ",1,1,1,32823,5000,120,10000,900").failure == E::RouteFailure::NONE);
    r.release();
    const C::SdoCompletion* control = (node == 1 ? r.one : r.two).latestControl();
    CHECK(control && control->transfer.data[0] == 0x0f);
}
// The host's arming line. Every evidence value here is this fake's, never a measurement.
struct ArmSpec {
    unsigned attended = 1;
    long sp = 0;
    unsigned interval = 100;
    unsigned long record = 19;
    unsigned as = 1, am = ACCEPT_BIT, av = ACCEPT_BIT, cs = 1, cm = COMPLETE_BIT, cv = COMPLETE_BIT, rule = 1;
    unsigned long dt = DEVICE_TYPE, hw = HARDWARE, sw = SOFTWARE, vid = VENDOR, pc = PRODUCT, rev = REVISION;
    unsigned long mc = MODEL, fc = FIRMWARE;
    unsigned rel = 1; // 0 absolute, 1 relative ACTUAL, 2 relative COMMANDED.
    long base = 0;
    unsigned sd = 2000, be = 3000, si = 100;
};
std::string arm(unsigned node, uint32_t& trial, const ArmSpec& a = ArmSpec()) {
    char text[300];
    std::snprintf(text, sizeof text,
                  "Y%u,%s,%u,%ld,%u,%lu,%u,%u,%u,%u,%u,%u,%u,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%u,%ld,%u,%u,%u", node,
                  id(trial).c_str(), a.attended, a.sp, a.interval, a.record, a.as, a.am, a.av, a.cs, a.cm, a.cv,
                  a.rule, a.dt, a.hw, a.sw, a.vid, a.pc, a.rev, a.mc, a.fc, a.rel, a.base, a.sd, a.be, a.si);
    return text;
}

void testGate() {
    scenario = "gate";
    struct Row {
        const char* text;
        E::ConsoleGate gate;
    };
    const Row rows[] = {{"@1 version", E::ConsoleGate::ALWAYS},
                        {"@1 record show relative", E::ConsoleGate::ALWAYS},
                        {"@1 help", E::ConsoleGate::ALWAYS},
                        {"@1 status", E::ConsoleGate::ALWAYS},
                        {"@1 health", E::ConsoleGate::ALWAYS},
                        {"@1 stats", E::ConsoleGate::ALWAYS},
                        {"@1 stats reset", E::ConsoleGate::IDLE_BENCH},
                        {"@1 stats times", E::ConsoleGate::ALWAYS},
                        {"@1 drv bus", E::ConsoleGate::ALWAYS},
                        {"@1 health counts", E::ConsoleGate::ALWAYS},
                        {"@1 load", E::ConsoleGate::ALWAYS},
                        {"@1 network", E::ConsoleGate::ALWAYS},
                        {"@1 heartbeat", E::ConsoleGate::ALWAYS},
                        {"@1 pdo 0", E::ConsoleGate::ALWAYS},
                        {"@1 pdo apply timer 100", E::ConsoleGate::IDLE_BENCH},
                        {"@1 persistence save parameters", E::ConsoleGate::IDLE_BENCH},
                        {"@1 rpdo send 4 000B", E::ConsoleGate::IDLE_BENCH},      // 2026-12-10: owner work.
                        {"@1 node-setting confirm before", E::ConsoleGate::IDLE_BENCH},
                        {"@1 debug", E::ConsoleGate::ALWAYS},
                        {"@1 debug off", E::ConsoleGate::ALWAYS},
                        {"@1 debug raw", E::ConsoleGate::IDLE_BENCH},
                        {"@1 result", E::ConsoleGate::ALWAYS},
                        {"@1 release 4", E::ConsoleGate::ALWAYS},
                        {"@1 mode 1 3", E::ConsoleGate::IDLE_BENCH},      // Prompt 57: owner work.
                        {"@1 motor-release 1", E::ConsoleGate::IDLE_BENCH},
                        {"@1 cancel", E::ConsoleGate::ALWAYS},
                        {"@1 host 0", E::ConsoleGate::IDLE_BENCH},
                        {"@1 useaddr 2", E::ConsoleGate::IDLE_BENCH},
                        {"@1 probe", E::ConsoleGate::IDLE_BENCH},
                        {"@1 read state", E::ConsoleGate::IDLE_BENCH},
                        {"@1 monitor 100 3", E::ConsoleGate::IDLE_BENCH},
                        {"@1 monitor off", E::ConsoleGate::ALWAYS},
                        {"@1 nmt preop addressed", E::ConsoleGate::IDLE_BENCH},
                        {"@1 discover passive 500 0 1", E::ConsoleGate::IDLE_LISTING},
                        {"@1 discover inspect", E::ConsoleGate::ALWAYS},
                        {"@1 discover cancel", E::ConsoleGate::ALWAYS},
                        {"@1 recover", E::ConsoleGate::NEVER},
                        {"@1 stop fast", E::ConsoleGate::IDLE_BENCH},
                        {"@1 moveby 10", E::ConsoleGate::IDLE_BENCH},
                        {"@1 velocity read", E::ConsoleGate::IDLE_BENCH},
                        {"@1 home methods", E::ConsoleGate::ALWAYS},
                        {"@1 home read", E::ConsoleGate::IDLE_BENCH},
                        {"@1 axis config", E::ConsoleGate::ALWAYS},
                        {"@1 axis config set soft-limits -10 10", E::ConsoleGate::IDLE_BENCH},
                        {"@1 limits status", E::ConsoleGate::ALWAYS},
                        {"@1 limits guard off", E::ConsoleGate::IDLE_BENCH},
                        {"@1 limits travel on", E::ConsoleGate::IDLE_BENCH},
                        {"@1 axis origin 0", E::ConsoleGate::IDLE_BENCH},
                        {"@1 stepsperturn 1600", E::ConsoleGate::IDLE_BENCH},
                        {"@1 speed", E::ConsoleGate::ALWAYS},
                        {"@1 speed 30", E::ConsoleGate::ALWAYS},
                        {"@1 motion-profile inspect", E::ConsoleGate::ALWAYS},
                        {"@1 motion-profile read", E::ConsoleGate::IDLE_BENCH},
                        {"@1 startup start continue", E::ConsoleGate::IDLE_BENCH},
                        {"@1 startup end", E::ConsoleGate::IDLE_BENCH},      // 2026-12-14: shared policy.
                        {"@1 startup age 1 auto", E::ConsoleGate::IDLE_BENCH},
                        {"@1 startup show 1", E::ConsoleGate::ALWAYS},
                        {"@1 startup ack 1", E::ConsoleGate::ALWAYS},
                        {"@1 frobnicate", E::ConsoleGate::ALWAYS}};
    for (const Row& row : rows) {
        E::ConsoleLine line;
        CHECK(E::parseConsoleLine(row.text, std::strlen(row.text), line));
        if (E::benchConsoleGate(line) != row.gate)
            std::fprintf(stderr, "gate of %s\n", row.text);
        CHECK(E::benchConsoleGate(line) == row.gate);
    }
}
// Inspection without a route, collection rules, and whole records through the UART queue.
void testInputAndOutput() {
    scenario = "io";
    std::unique_ptr<Rig> r(new Rig);
    r->turns(20);
    CHECK(r->uart.output.empty() && r->driver.requests.empty() && !r->console.holds());
    const std::string version = r->command("@7 version");
    CHECK(has(version, "\"type\":\"reply\",\"id\":7,\"command\":\"version\",\"ok\":true"));
    wholeLines(version);
    // An explicit host selection can bind a declared row locally.
    const std::string early = r->command("@8 host 0");
    CHECK(has(early, "\"id\":8") && has(early, "\"ok\":true") && r->driver.requests.empty());
    // An overlong line and an incomplete one reach nothing.
    std::string longLine = "@9 help ";
    longLine.append(E::BenchConsole::LINE_CAPACITY, 'x');
    CHECK(r->send(longLine) == E::ConsoleInput::REFUSED);
    CHECK(std::strcmp(r->console.reply(), "CONSOLE_REFUSED reason=length; no work\n") == 0);
    CHECK(r->console.take('@', r->uart.now, r->activity) == E::ConsoleInput::COLLECTING);
    CHECK(r->console.take('1', r->uart.now, r->activity) == E::ConsoleInput::COLLECTING);
    CHECK(!r->console.expire(r->uart.now + E::BenchConsole::COLLECT_TIMEOUT_US));
    CHECK(r->console.expire(r->uart.now + E::BenchConsole::COLLECT_TIMEOUT_US + 1) && !r->console.collecting());
    // A line that does not parse goes to the console, which refuses it with its own record.
    const std::string bad = r->command("@0 version");
    CHECK(has(bad, "rejected (invalid_line)") || has(bad, "invalid_line"));
    // Console replies use the reserved path while a low-priority bench record is being dumped.
    r->bench.dumping = true;
    const size_t mark = r->uart.output.size();
    r->send("@10 caps");
    CHECK(!r->activity.holdOutput);
    for (unsigned i = 0; i < 50; ++i) {
        r->uart.now += 1000;
        r->firmware.service();
        r->console.service(r->uart.now, r->activity);
        if (i % 5 == 0) {
            static const char bench[] = "RESULT op=1 req=1 bench line written whole\n";
            r->firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(bench), sizeof bench - 1);
        }
    }
    CHECK(r->uart.output.find("{\"schema\"", mark) != std::string::npos);
    r->bench.dumping = false;
    r->derive();
    CHECK(!r->activity.holdOutput);
    for (unsigned i = 0; i < 2000; ++i) {
        r->uart.now += 1000;
        r->firmware.service();
        r->console.service(r->uart.now, r->activity);
        if (i % 20 == 0) { // Room for both: a bench stream that fills the queue alone starves the console.
            static const char bench[] = "TRAFFIC k=1 p=2 id=581 another whole bench line\n";
            r->firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(bench), sizeof bench - 1);
        }
    }
    const std::string listing = r->uart.output.substr(mark);
    if (std::getenv("BENCH_CONSOLE_DEBUG"))
        std::fprintf(stderr, "%s\n", listing.c_str());
    CHECK(count(listing, "\"type\":\"capability\"") > 10 && has(listing, "\"result\":\"complete\""));
    wholeLines(r->uart.output);
    CHECK(r->driver.requests.empty());
}
// The premise step, the console's device routes on a bench slot, and its retention fence.
// An input loss during a console line (main.cpp after ProbePlatform::takeInputLoss): the line is dropped
// unseen, with the console's own refusal correlated by its @ID when that prefix arrived whole.
void testInputLoss() {
    scenario = "input-loss";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    const char partial[] = "@12 velocity 6 r";
    for (const char* c = partial; *c; ++c)
        CHECK(r->console.take(uint8_t(*c), r->uart.now, r->activity) == E::ConsoleInput::COLLECTING);
    const std::string lost = r->console.abandon();
    CHECK(!r->console.collecting() && r->console.console().stats().lines == 0);
    CHECK(has(lost, "\"type\":\"reply\",\"id\":12,\"command\":\"input\",\"ok\":false") &&
          has(lost, "\"error\":\"input_lost\"") && lost.back() == '\n');
    wholeLines(lost);
    // Without its whole prefix the line has no ID to answer: the bench's own refusal line.
    for (const char* c = "@1"; *c; ++c)
        r->console.take(uint8_t(*c), r->uart.now, r->activity);
    CHECK(std::string(r->console.abandon()) == "CONSOLE_REFUSED reason=input-loss; no work\n");
    // The widest ID the console accepts is still correlated; one past it is not an ID.
    for (const char* c = "@4294967295 read st"; *c; ++c)
        r->console.take(uint8_t(*c), r->uart.now, r->activity);
    CHECK(has(r->console.abandon(), "\"id\":4294967295,\"command\":\"input\",\"ok\":false"));
    for (const char* c = "@4294967296 read st"; *c; ++c)
        r->console.take(uint8_t(*c), r->uart.now, r->activity);
    CHECK(std::string(r->console.abandon()) == "CONSOLE_REFUSED reason=input-loss; no work\n");
    // The next whole line is the console's as before.
    CHECK(has(r->command("@13 version", 100), "\"id\":13,\"command\":\"version\",\"ok\":true"));
    CHECK(r->console.console().stats().lines == 1);
}
void testEnableFaultBeforeArming() {
    scenario = "T-line word-seven advisory is accessible before the console is armed";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    CHECK(r->run("M1,1,1,1,200").failure == E::RouteFailure::NONE);
    r->release();
    r->heartbeat(1);
    r->driver.drives[0].trapWord = 7;
    r->driver.drives[0].trapVelocity = 123;
    const E::RouteRecord& failed = r->run("E1,2,1,1,1,32823,5000,120,10000,900,2");
    CHECK(failed.failure != E::RouteFailure::NONE);
    const auto& guard = r->one.wordSevenGuard();
    CHECK(guard.state == E::WordSevenGuardState::FINISHED && guard.releaseOperation);
    unsigned releaseWords = 0;
    for (const M::Frame& frame : r->driver.requests) {
        if (frame.id == 0x601 && frame.data[0] == 0x2b && frame.data[1] == 0x40 && frame.data[2] == 0x60) {
            const unsigned word = unsigned(frame.data[4]) | (unsigned(frame.data[5]) << 8);
            CHECK(word != 15);
            if (!word)
                ++releaseWords;
        }
    }
    CHECK(releaseWords == 1);
    CHECK(r->route.enableFaultHold(1).signal() == L::EnableFaultSignal::WORD_SEVEN_SPEED);
    r->release();
    CHECK(!r->console.armedNode());
    const size_t before = r->driver.requests.size();
    CHECK(has(r->command("@41 enable-fault 1 status"), "\"enable_fault\":1"));
    CHECK(has(r->command("@42 enable-fault 2 ack"), "\"enable_fault\":0"));
    CHECK(r->route.enableFaultHold(1).signal() == L::EnableFaultSignal::WORD_SEVEN_SPEED);
    CHECK(has(r->command("@43 enable-fault 1 ack"), "\"enable_fault\":0"));
    CHECK(has(r->command("@44 enable-fault 1 status"), "\"enable_fault\":0"));
    CHECK(r->driver.requests.size() == before);
}
void testConsoleReads() {
    scenario = "reads";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    CHECK(has(r->command("@1 host 0"), "\"wire_work\":false"));
    CHECK(r->driver.requests.empty());
    const std::string identity = r->command("@2 read identity", 600);
    CHECK(has(identity, "\"result\":\"accepted\",\"operation_id\":1"));
    CHECK(has(identity, "\"type\":\"terminal\"") && has(identity, "\"outcome\":\"SUCCESS\""));
    // The measured one-byte 1009 and 100A widths came from the bench's policy, not detection.
    CHECK(has(identity, "\"index\":4105,\"subindex\":0,\"width\":1,\"raw\":\"18\""));
    CHECK(has(identity, "\"index\":4106,\"subindex\":0,\"width\":1,\"raw\":\"52\""));
    CHECK(r->driver.requests.size() == 9 && r->driver.drives[0].downloads == 0);
    for (const M::Frame& f : r->driver.requests)
        CHECK(f.id == 0x601 && f.data[0] == 0x40);
    wholeLines(r->uart.output);
    // Retained until released: the bench admits no owner work meanwhile, and its route refuses.
    CHECK(r->console.holds());
    E::RoutePlan plan;
    CHECK(E::parseRouteCommand("A1,5", 4, plan));
    CHECK(std::strcmp(r->route.begin(plan, r->uart.now), "state") == 0);
    CHECK(has(r->command("@3 release 1"), "\"id\":3,\"command\":\"release\",\"ok\":true"));
    CHECK(!r->console.holds());
    // A state read, the inspection routes, and a finite monitor on the same slot.
    r->driver.drives[0].position = 1234;
    const std::string state = r->command("@4 read state feedback", 600);
    CHECK(has(state, "\"index\":24676") && has(state, "\"native_signed\":\"1234\"") &&
          has(state, "\"outcome\":\"SUCCESS\""));
    CHECK(has(r->command("@5 release 2"), "\"ok\":true"));
    CHECK(has(r->command("@6 network"), "\"id\":6,\"command\":\"network\",\"ok\":true"));
    CHECK(has(r->command("@7 heartbeat"), "\"heartbeat_seen\":false"));
    CHECK(has(r->command("@8 health"), "\"known\":true"));
    CHECK(has(r->command("@9 load"), "\"rx_frames\""));
    CHECK(has(r->command("@10 stats"), "\"counters\":["));
    CHECK(has(r->command("@11 pdo 0"), "no_configured_pdo_map"));
    CHECK(has(r->command("@12 config"), "\"bitrate_bits_per_second\":1000000,\"selected_node\":1"));
    const size_t before = r->driver.requests.size();
    const std::string monitor = r->command("@13 monitor 20 3", 1200);
    CHECK(count(monitor, "\"type\":\"value\"") == 6 && has(monitor, "\"outcome\":\"SUCCESS\""));
    CHECK(r->driver.requests.size() == before + 6);
    CHECK(has(r->command("@14 release 3"), "\"ok\":true") && !r->console.holds());
    // useaddr finds the other node's existing slot; discover passive sends nothing.
    CHECK(has(r->command("@15 useaddr 2"), "\"wire_work\":false"));
    const size_t quiet = r->driver.requests.size();
    const std::string passive = r->command("@16 discover passive 200 0 1", 600);
    CHECK(has(passive, "\"result\":\"accepted\"") && has(passive, "DISCOVERY_FINISHED"));
    CHECK(r->driver.requests.size() == quiet);
    CHECK(has(r->command("@17 release 4"), "\"ok\":true") && !r->console.holds());
    // Tracing makes the console a second trace drain: the bench refuses its own work meanwhile.
    CHECK(has(r->command("@18 debug raw"), "\"mode\":1"));
    CHECK(r->console.holds());
    CHECK(has(r->command("@19 debug off"), "\"mode\":0") && !r->console.holds());
    // `bitrate reopen` (prompt 61 B1, 2026-12-11): the bench console attaches the firmware's bitrate source, so
    // the line is admitted and selects the next recovery's bitrate instead of answering unavailable.
    const std::string reopen = r->command("@20 bitrate reopen 500000", 600);
    CHECK(!has(reopen, "bitrate_reopen_unavailable") && has(reopen, "\"result\":\"accepted\""));
    CHECK(r->firmware.transport().bitrate() == 500000);
    wholeLines(r->uart.output);
}
// Mutual exclusion with a running bench route, host recovery, and the selection guard.
void testExclusion() {
    scenario = "exclusion";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    CHECK(has(r->command("@1 host 0"), "\"ok\":true"));
    E::RoutePlan plan;
    CHECK(E::parseRouteCommand("A1,5", 4, plan));
    CHECK(!r->route.begin(plan, r->uart.now));
    r->turns(2);
    CHECK(r->route.active());
    const unsigned routeUploads = 22; // READ_ACTIONS: nine, six, then the seven-field image.
    for (const char* text : {"@2 read state", "@3 probe", "@4 host 1", "@5 monitor 50 2",
                             "@7 stats reset", "@8 debug raw", "@9 discover passive 200 0", "@10 nmt preop addressed"}) {
        const size_t mark = r->uart.output.size();
        CHECK(r->send(text) == E::ConsoleInput::REFUSED);
        CHECK(has(r->console.reply(), "\"ok\":false,\"status\":\"INVALID_CONFIG\",\"detail\":0,"
                                      "\"error\":\"bench_wire_work_active\"}\n"));
        CHECK(r->uart.output.size() > mark);
    }
    CHECK(!r->console.holds());
    // Inspection still answers during the route.
    CHECK(has(r->command("@11 status", 100), "\"id\":11,\"command\":\"status\",\"ok\":true"));
    CHECK(has(r->command("@12 network", 100), "\"ok\":true"));
    for (unsigned i = 0; i < 20000 && r->route.active(); ++i)
        r->turn();
    CHECK(r->route.record() && r->route.record()->terminal);
    CHECK(r->route.record()->failure == E::RouteFailure::NONE && r->uploads() == routeUploads);
    // A settled record stays readable while a fresh console operation uses that address.
    CHECK(has(r->command("@13 version"), "\"ok\":true") && r->route.record());
    CHECK(r->route.release());
    const std::string state = r->command("@14 read state", 600);
    CHECK(has(state, "\"outcome\":\"SUCCESS\"") && r->uploads() == routeUploads + 2);
    CHECK(has(r->command("@15 release 1"), "\"ok\":true"));
    // Host recovery is never forwarded on this image.
    CHECK(r->send("@16 recover") == E::ConsoleInput::REFUSED);
    CHECK(has(r->console.reply(), "bench_image_has_no_host_recovery"));
    // A bench identity read selects its own node: the console then refuses until it selects again.
    CHECK(r->firmware.app().select(r->target(2)));
    CHECK(r->send("@17 read state") == E::ConsoleInput::REFUSED);
    CHECK(has(r->console.reply(), "selection_changed_outside_console_select_again"));
    // Inspection is not refused and adopts nothing.
    CHECK(has(r->command("@18 config"), "\"selected_node\":2"));
    CHECK(r->send("@19 read state") == E::ConsoleInput::REFUSED);
    CHECK(has(r->command("@20 host 0"), "\"ok\":true"));
    CHECK(has(r->command("@21 read state", 600), "\"outcome\":\"SUCCESS\""));
    CHECK(has(r->command("@22 release 2"), "\"ok\":true"));
    // During a bench network listing a scan would drain the same observations.
    r->activity.listing = true;
    E::BenchActivity listing = r->activity;
    for (char c : std::string("@23 discover passive 200 0"))
        r->console.take(uint8_t(c), r->uart.now, listing);
    CHECK(r->console.take('\n', r->uart.now, listing) == E::ConsoleInput::REFUSED);
    CHECK(has(r->console.reply(), "bench_network_listing_active"));
    wholeLines(r->uart.output);
}
// Increment 2: the arming route, then the console's moves on the armed node through the bench's own session.
const uint8_t MOVE_WRITES[5][8] = {{0x23, 0x7a, 0x60, 0, 16, 0, 0, 0},
                                   {0x23, 0x81, 0x60, 0, 1, 0, 0, 0},
                                   {0x23, 0x83, 0x60, 0, 0xe8, 3, 0, 0},
                                   {0x23, 0x84, 0x60, 0, 0xe8, 3, 0, 0},
                                   {0x2b, 0x40, 0x60, 0, 0x5f, 0, 0, 0}};
bool sameFrame(const M::Frame& f, unsigned node, const uint8_t (&bytes)[8]) {
    return f.id == 0x600 + node && !std::memcmp(f.data, bytes, 8);
}
// Arm node 1 at the drive's present 6064 (the host's reviewed start position and ACTUAL base); the arming
// record stays held, as on the bench.
void armed(Rig& r, uint32_t& trial, ArmSpec spec = ArmSpec()) {
    spec.sp = spec.base = r.driver.drives[0].position;
    const size_t first = r.driver.requests.size();
    const E::RouteRecord& a = r.run(arm(1, trial, spec));
    if (a.failure != E::RouteFailure::NONE)
        std::fprintf(stderr, "arming failed why=%s first=%ld check=%ld sp=%ld\n", a.why, long(a.first.position),
                     long(a.check.position), long(a.plan.startPosition));
    CHECK(a.failure == E::RouteFailure::NONE && a.checkPassed);
    CHECK(r.downloadsFrom(first) == 0); // Reads only.
    r.turns(2);
}
void testArmingParse() {
    scenario = "arm-parse";
    uint32_t trial = 0;
    E::RoutePlan p;
    const std::string line = arm(1, trial);
    CHECK(E::parseRouteCommand(line.data(), line.size(), p) && p.kind == E::RouteKind::ARM_MOVE && p.attended &&
          p.relativeBase == 1 && p.stopDeadlineMs == 2000 && p.bestEffortMs == 3000 && p.stopIntervalMs == 100 &&
          p.firmware.firmwareCode == FIRMWARE && p.intervalMs == 100);
    CHECK(std::strcmp(E::routeName(E::RouteKind::ARM_MOVE), "arm-move") == 0 &&
          std::strcmp(E::routeName(E::RouteKind::ARM_VELOCITY), "arm-velocity") == 0);
    // MOVE's evidence rules: a value outside its mask, an ACTUAL base other than the start position, a
    // stop budget the stop could not use whole.
    ArmSpec bad = ArmSpec();
    bad.av = 0x0001;
    ArmSpec base = ArmSpec();
    base.base = 5;
    ArmSpec budget = ArmSpec();
    budget.be = 1000;
    ArmSpec interval = ArmSpec();
    interval.si = 5;
    for (const ArmSpec* s : {&bad, &base, &budget, &interval}) {
        const std::string text = arm(1, trial, *s);
        E::RoutePlan untouched;
        CHECK(!E::parseRouteCommand(text.data(), text.size(), untouched) && untouched.kind == E::RouteKind::NONE);
    }
    const std::string velocity = "B2,9,1,30,1000,1000,500,7,1,2," + std::to_string(DEVICE_TYPE) + "," +
                                 std::to_string(HARDWARE) + "," + std::to_string(SOFTWARE) + "," +
                                 std::to_string(VENDOR) + "," + std::to_string(PRODUCT) + "," +
                                 std::to_string(REVISION) + "," + std::to_string(MODEL) + "," +
                                 std::to_string(FIRMWARE) + ",1500,1500,500";
    CHECK(E::parseRouteCommand(velocity.data(), velocity.size(), p) && p.kind == E::RouteKind::ARM_VELOCITY &&
          p.node == 2 && p.rpm == 30 && p.layout == 1 && p.stopKind == 2 && p.intervalMs == 500);
    const std::string zh57 = "B2,9,1,30,1000,1000,500,7,3,2,1,1,1,1,1,1,1,1,1500,1500,500";
    CHECK(!E::parseRouteCommand(zh57.data(), zh57.size(), p));
}
void testArmingAndMove() {
    scenario = "arm-move";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    Drive& d = r->driver.drives[0];
    d.statusBits = true;
    uint32_t trial = 0;
    // No arming yet: the console has no motion attachment and refuses motion itself; nothing is sent.
    CHECK(has(r->command("@1 host 0"), "\"ok\":true"));
    CHECK(has(r->command("@2 move relative 16 steps native 1 configured deadline 10000"), "attach_actual_axis"));
    // Before the enable the arming refuses as MOVE does: no ordinary SDO qualification, no 000F yet.
    const size_t early = r->driver.requests.size();
    const char* refusal = r->start(arm(1, trial));
    CHECK(refusal && (std::strcmp(refusal, "eligibility") == 0 || std::strcmp(refusal, "control") == 0));
    CHECK(r->driver.requests.size() == early && !r->route.record());
    enabled(*r, trial);
    ArmSpec unattended;
    unattended.attended = 0;
    CHECK(std::strcmp(r->start(arm(1, trial, unattended)), "unattended") == 0);
    const uint8_t routes = r->route.motionAdmissions(); // MODE_ONE and ENABLE.
    size_t first = r->driver.requests.size();
    armed(*r, trial);
    CHECK(r->driver.requests.size() - first == 29); // Identity, DRIVER and two full reads, as a relative MOVE.
    CHECK(has(r->notices, "CONSOLE armed node=1 trial=") &&
          has(r->notices, "route=arm-move relative=1 witness=1 scale=0 origin=0 changes=0 changeRecord=0; ") &&
          has(r->notices, "prerequisites named, nothing sent"));
    CHECK(r->console.armedNode() == 1 && r->route.motionAdmissions() == routes && r->axis1.reference.nativeKnown);
    // Host intent, then the move while the settled arming record is still held for its dump.
    CHECK(has(r->command("@3 accel 1000", 100), "\"ok\":true"));
    CHECK(has(r->command("@4 decel 1000", 100), "\"ok\":true"));
    first = r->driver.requests.size();
    CHECK(has(r->command("@93 move relative 16 steps native 1 configured", 100), "deadline MS|none"));
    CHECK(r->driver.requests.size() == first);
    CHECK(has(r->command("@94 timing arming-age 1", 100), "\"arming_age_us\":\"1\""));
    CHECK(has(r->command("@95 move relative 16 steps native 1 configured deadline none", 100), "arming_age_us=1"));
    CHECK(r->driver.requests.size() == first);
    CHECK(has(r->command("@96 timing arming-age off", 100), "\"arming_age_us\":\"0\""));
    const std::string moved = r->command("@5 move relative 16 steps native 1 configured deadline none", 8000);
    CHECK(has(moved, "\"deadline_source\":\"none\""));
    CHECK(has(moved, "\"id\":5,\"command\":\"move\",\"ok\":true,\"status\":\"OK\",\"result\":\"accepted\""));
    CHECK(has(moved, "\"type\":\"terminal\",\"id\":5,\"command\":\"move\",\"ok\":true"));
    size_t at = first;
    for (const auto& bytes : MOVE_WRITES) {
        while (at < r->driver.requests.size() && r->driver.requests[at].data[0] == 0x40)
            ++at;
        CHECK(at < r->driver.requests.size() && sameFrame(r->driver.requests[at++], 1, bytes));
    }
    const uint8_t rearm[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0, 0, 0};
    CHECK(sameFrame(r->driver.requests.back(), 1, rearm) && r->downloadsFrom(first) == 6 && d.position == 16);
    const L::MoveContext& c = r->one.moveAction();
    CHECK(c.state == M::ActionState::SUCCEEDED && c.parameters.target.requested.relative &&
          c.parameters.target.referenceUsed && c.evidence.record == 19);
    // Counted with the bench routes, and retained until released: the bench admits nothing meanwhile.
    CHECK(r->route.motionAdmissions() == routes + 1 && r->console.holds());
    CHECK(has(r->command("@6 release 1", 100), "\"ok\":true") && !r->console.holds());
    // The admission consumed the borrowed prerequisites: a second move needs a new arming.
    CHECK(has(r->command("@7 move relative 16 steps native 1 configured deadline 10000", 100), "prerequisites"));
    CHECK(r->route.motionAdmissions() == routes + 1);
    // Route scratch reuse no longer destroys the owned arming. Its already-consumed
    // motion prerequisites still refuse through the public helper, without new work.
    r->release();
    CHECK(r->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
    E::RouteArming gone;
    CHECK(!r->route.armed(gone));
    r->release();
    CHECK(has(r->command("@8 move relative 16 steps native 1 configured deadline 10000", 100), "prerequisites"));
    // Armed again: the per-case cap counts the console's moves with MOVE routes, three per node per boot.
    for (unsigned n = 0; n < 2; ++n) {
        armed(*r, trial);
        const std::string again = r->command("@" + std::to_string(20 + n) + " move relative 16 steps native 1 configured deadline 10000",
                                             8000);
        CHECK(has(again, "\"type\":\"terminal\"") && has(again, "\"command\":\"move\",\"ok\":true"));
        CHECK(has(r->command("@" + std::to_string(30 + n) + " release " + std::to_string(2 + n), 100), "\"ok\":true"));
        r->release();
    }
    CHECK(r->route.motionAdmissions() == routes + 3);
    armed(*r, trial);
    CHECK(r->send("@40 move relative 16 steps native 1 configured deadline 10000") == E::ConsoleInput::REFUSED);
    CHECK(has(r->console.reply(), "bench_motion_budget_spent"));
    // A stop is never refused for the caps.
    CHECK(has(r->command("@41 stop normal", 2000), "\"command\":\"stop\""));
    wholeLines(r->uart.output);
}
// A stop during a console move: its prerequisites are named at the request, from the move's own cycle.
void testConsoleStop() {
    scenario = "stop";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    Drive& d = r->driver.drives[0];
    d.statusBits = true;
    d.travelReads = 100000; // This fake's drive keeps reporting travel until a stop word.
    uint32_t trial = 0;
    enabled(*r, trial);
    CHECK(has(r->command("@1 host 0", 100), "\"ok\":true"));
    armed(*r, trial);
    CHECK(has(r->command("@2 accel 1000", 100), "\"ok\":true") && has(r->command("@3 decel 1000", 100), "\"ok\":true"));
    const uint8_t before = r->route.motionAdmissions();
    CHECK(has(r->command("@4 move relative 16 steps native 1 configured deadline 10000", 1500), "\"result\":\"accepted\""));
    CHECK(r->one.moveActive());
    const size_t first = r->driver.requests.size();
    const std::string stopped = r->command("@5 stop normal", 8000);
    if (std::getenv("BENCH_CONSOLE_DEBUG"))
        std::fputs(stopped.c_str(), stderr);
    CHECK(has(stopped, "\"id\":5,\"command\":\"stop\",\"ok\":true,\"status\":\"OK\",\"result\":\"accepted\""));
    CHECK(has(stopped, "\"type\":\"terminal\",\"id\":5,\"command\":\"stop\""));
    const uint8_t halt[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0x01, 0, 0};
    bool sent = false;
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        sent = sent || sameFrame(r->driver.requests[i], 1, halt);
    CHECK(sent && d.lastWord == 0x010f);
    CHECK(r->route.motionAdmissions() == before + 2); // The move and its stop.
    wholeLines(r->uart.output);
}
// The simple routes: a host command scale through ProbeMotion with the arming's witness, which ends the
// arming's prerequisites and advances the binding's configuration epoch, then moveby after a new arming.
void testScaleAndMoveby() {
    scenario = "moveby";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    Drive& d = r->driver.drives[0];
    d.statusBits = true;
    uint32_t trial = 0;
    // MODE_ONE and a heartbeat first, as before an enable: the owner's configuration advance needs ordinary
    // SDO service, and the witness arming requires it.
    CHECK(r->run("M1," + id(trial) + ",1,1,200").failure == E::RouteFailure::NONE);
    r->release();
    r->heartbeat(1);
    CHECK(has(r->command("@1 host 0", 100), "\"ok\":true"));
    // Without a witness the scale is refused by the core's stationary-evidence rule; nothing is sent.
    CHECK(has(r->command("@2 stepsperturn 1600", 100), "attach_actual_axis"));
    const std::string witness = "X1," + id(trial) + ",1," + std::to_string(d.position);
    size_t first = r->driver.requests.size();
    CHECK(r->run(witness).failure == E::RouteFailure::NONE && r->downloadsFrom(first) == 0);
    CHECK(r->driver.requests.size() - first == 18);
    r->turns(2);
    CHECK(has(r->notices, "route=arm-witness relative=0 witness=1 scale=0 origin=0"));
    const uint32_t epoch = r->target(1).channel.binding.configurationGeneration;
    CHECK(has(r->command("@3 stepsperturn 1600", 100), "\"id\":3,\"command\":\"stepsperturn\",\"ok\":true"));
    CHECK(r->axis1.axis.units.commandStepsPerMotorTurn.source == M::ScaleSource::ASSUMED &&
          r->axis1.axis.units.commandStepsPerMotorTurn.numerator == 1600);
    CHECK(r->target(1).channel.binding.configurationGeneration == epoch + 1 &&
          M::sameBinding(r->one.binding(), r->target(1).channel.binding));
    // The scale consumed the witness: an origin needs a fresh one.
    CHECK(has(r->command("@4 axis origin 0", 100), "\"ok\":false"));
    r->release();
    CHECK(r->run("X1," + id(trial) + ",1," + std::to_string(d.position)).failure == E::RouteFailure::NONE);
    r->turns(2);
    CHECK(has(r->command("@5 axis origin 0", 100), "\"id\":5,\"command\":\"axis\",\"ok\":true"));
    CHECK(r->axis1.axis.originKnown && r->axis1.axis.originNative == 0);
    r->release();
    // The enable after the host coordinates: their configuration advances dropped no word that mattered.
    CHECK(r->run("E1," + id(trial) + ",1,1,1,32823,5000,120,10000,900").failure == E::RouteFailure::NONE);
    r->release();
    CHECK(has(r->command("@6 speed 1", 100), "\"ok\":true") && has(r->command("@7 accel 1000", 100), "\"ok\":true") &&
          has(r->command("@8 decel 1000", 100), "\"ok\":true"));
    r->notices.clear();
    armed(*r, trial);
    CHECK(has(r->notices, "relative=1 witness=1 scale=1 origin=1"));
    first = r->driver.requests.size();
    const std::string moved = r->command("@9 moveby 16", 8000);
    CHECK(has(moved, "\"type\":\"terminal\",\"id\":9,\"command\":\"moveby\",\"ok\":true"));
    CHECK(r->downloadsFrom(first) == 6 && d.position == 16 && r->one.moveAction().state == M::ActionState::SUCCEEDED);
    CHECK(has(r->command("@10 release 1", 100), "\"ok\":true"));
    r->release();
    // An absolute target in steps of the host's motor frame, from its explicit origin.
    armed(*r, trial);
    first = r->driver.requests.size();
    const std::string to = r->command("@11 moveto 0 deadline 10000", 8000);
    if (!has(to, "\"type\":\"terminal\",\"id\":11,\"command\":\"moveto\",\"ok\":true"))
        std::fprintf(stderr, "%s\n", to.c_str());
    CHECK(has(to, "\"type\":\"terminal\",\"id\":11,\"command\":\"moveto\",\"ok\":true") && d.position == 0);
    wholeLines(r->uart.output);
}
// This fake's released mode 3 standstill, as the bench route suite's VELOCITY starts from, with node 1 selected.
void velocityRig(Rig& r, uint32_t& trial) {
    r.open();
    Drive& d = r.driver.drives[0];
    d.monitor = 0x0011; // As the bench route suite's released mode 3 drive: released, then spins on 0007-000F.
    d.status = 0x8050;
    d.mode = 3;
    d.releaseWords = true;
    d.spins = true;
    CHECK(r.run("A1," + id(trial)).failure == E::RouteFailure::NONE); // Service qualification, as before VELOCITY.
    r.release();
    r.heartbeat(1);
    CHECK(has(r.command("@1 host 0", 100), "\"ok\":true"));
}
// The velocity arming line: HALT (1) or QUICK_STOP (2) as the run's stop kind, then the stop budgets.
std::string velocityArming(uint32_t& trial, unsigned stopKind = 1, const char* budgets = "1500,1500,500",
                           unsigned maximumRpm = 6, unsigned intervalMs = 5000) {
    return "B1," + id(trial) + ",1," + std::to_string(maximumRpm) + ",200,200," + std::to_string(intervalMs) +
           ",351,2," + std::to_string(stopKind) + "," +
           std::to_string(DEVICE_TYPE) + "," + std::to_string(HARDWARE) + "," + std::to_string(SOFTWARE) + "," +
           std::to_string(VENDOR) + "," + std::to_string(PRODUCT) + "," + std::to_string(REVISION) + "," +
           std::to_string(MODEL) + "," + std::to_string(FIRMWARE) + "," + budgets;
}
const uint8_t HALT_WORD[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0x01, 0, 0};
const uint8_t QUICK_WORD[8] = {0x2b, 0x40, 0x60, 0, 0x0b, 0, 0, 0};
unsigned sentFrom(const Rig& r, size_t first, const uint8_t (&bytes)[8]) {
    unsigned n = 0;
    for (size_t i = first; i < r.driver.requests.size(); ++i)
        n += sameFrame(r.driver.requests[i], 1, bytes);
    return n;
}
// A console velocity of 12 s, admitted and turning at the end; returns the number of requests before it.
size_t velocityRunning(Rig& r, uint32_t& trial, unsigned stopKind = 1, const char* budgets = "1500,1500,500") {
    CHECK(r.run(velocityArming(trial, stopKind, budgets)).failure == E::RouteFailure::NONE);
    r.turns(2);
    const size_t first = r.driver.requests.size();
    const std::string kind = stopKind == 1 ? "normal" : "fast";
    CHECK(has(r.command("@3 velocity 6 rpm native 12000 configured " + kind, 1500), "\"result\":\"accepted\""));
    CHECK(r.one.velocityActive() && r.one.velocityNeedsStop() && r.driver.drives[0].velocity != 0);
    CHECK(!sentFrom(r, first, HALT_WORD) && !sentFrom(r, first, QUICK_WORD));
    return first;
}
// Service until the run's own due time has passed and every stop has settled.
void settle(Rig& r) {
    for (unsigned i = 0; i < 30000 && (r.one.velocityActive() || r.one.stopActive()); ++i)
        r.turn();
    r.turns(200);
    CHECK(!r.one.velocityActive() && !r.one.stopActive());
}
void testExplicitVelocityChangeArming() {
    for (unsigned variant = 0; variant != 3; ++variant) {
        const bool allow = variant != 0, exhausted = variant == 2;
        const bool accepted = allow && !exhausted;
        scenario = exhausted ? "velocity-change-target-budget" :
                   allow ? "velocity-change-explicit-arm" : "velocity-change-closed-arm";
        std::unique_ptr<Rig> r(new Rig);
        uint32_t trial = 0;
        velocityRig(*r, trial);
        // Give the other axis a witness arming, or unused velocity capacity for the cap case.
        r->driver.drives[1].statusBits = true;
        CHECK(r->run("M2," + id(trial) + ",1,1,200").failure == E::RouteFailure::NONE);
        r->release();
        r->heartbeat(2);
        if (exhausted) {
            Drive& other = r->driver.drives[1];
            other.mode = 3;
            other.monitor = 0x0011;
            other.status = 0x8050;
            other.releaseWords = other.spins = true;
            std::string otherArming = velocityArming(trial, 2, "1500,1500,500", 30);
            otherArming[1] = '2';
            CHECK(r->run(otherArming).failure == E::RouteFailure::NONE);
        } else {
            CHECK(r->run("X2," + id(trial) + ",1," + std::to_string(r->driver.drives[1].position)).failure ==
                  E::RouteFailure::NONE);
        }
        r->turns(2);
        r->release();
        std::string line = velocityArming(trial, 2, "1500,1500,500", 30);
        if (allow)
            line += ",1";
        CHECK(r->run(line).failure == E::RouteFailure::NONE);
        r->turns(2);
        CHECK(has(r->notices, allow ? "changes=1 changeRecord=" : "changes=0 changeRecord=0"));
        CHECK(has(r->command("@20 velocity 6 rpm native 12000 configured fast", 100), "\"result\":\"accepted\""));
        for (unsigned n = 0; n < 10000 &&
             !(r->one.velocityAction().phase == L::VelocityPhase::WAITING && r->one.velocityAction().runningPolls); ++n)
            r->turn();
        const L::VelocityContext& run = r->one.velocityAction();
        CHECK(r->one.velocityActive() && run.runningPolls && run.phase == L::VelocityPhase::WAITING);
        const uint64_t due = run.stopDueUs, deadline = run.deadlineUs;
        // The operation ID still names node 1 after selection moves to node 2.
        CHECK(has(r->command("@25 useaddr 2", 20), "\"ok\":true"));
        if (exhausted) {
            // Model retained campaign pressure on this axis; the other still has capacity.
            r->route.countConsoleMotion(1, E::RouteKind::VELOCITY);
            r->route.countConsoleMotion(1, E::RouteKind::VELOCITY);
            CHECK(!r->route.consoleMotionAllowed(1, E::RouteKind::VELOCITY));
            CHECK(r->route.consoleMotionAllowed(2, E::RouteKind::VELOCITY));
        }
        const size_t first = r->driver.requests.size();
        const std::string changed = r->command("@21 velocity change 1 12 rpm native configured", 100);
        CHECK(has(changed, accepted ? "\"result\":\"accepted\"" : "\"ok\":false"));
        CHECK(run.change.present == accepted && run.stopDueUs == due && run.deadlineUs == deadline &&
              run.rate.effectiveNative == 6);
        if (accepted) {
            CHECK(run.change.evidence.gate == L::VelocityGate::ATTENDED_EXPERIMENT &&
                  run.change.evidence.record == trial && !run.change.evidence.rateChangeQualified);
            CHECK(run.change.rate.effectiveNative == 12 && run.change.serviceEvidencePresent);
            CHECK(r->downloadsFrom(first) == 1);
        } else
            CHECK(r->downloadsFrom(first) == 0);
        settle(*r);
        CHECK(!r->one.velocityNeedsStop());
        CHECK(r->firmware.app().selected()->channel.binding.logicalAxisId == 2);
        CHECK(has(r->command("@26 useaddr 1", 20), "\"ok\":true"));
        if (accepted) {
            CHECK(has(r->command("@22 release 1", 100), "\"ok\":true"));
            r->release();
            CHECK(r->run(velocityArming(trial, 2, "1500,1500,500", 30)).failure == E::RouteFailure::NONE);
            r->turns(2);
            CHECK(has(r->command("@23 velocity 6 rpm native 12000 configured fast", 100), "\"result\":\"accepted\""));
            for (unsigned n = 0; n < 10000 &&
                 !(r->one.velocityAction().phase == L::VelocityPhase::WAITING && r->one.velocityAction().runningPolls); ++n)
                r->turn();
            const size_t before = r->driver.requests.size();
            CHECK(has(r->command("@24 velocity change 2 12 rpm native configured", 100), "\"ok\":false"));
            CHECK(!r->one.velocityAction().change.present && r->downloadsFrom(before) == 0);
            settle(*r);
        }
    }
}
void testExplicitMoveChangeArming() {
    for (unsigned allow = 0; allow != 2; ++allow) {
        scenario = allow ? "move-change-explicit-arm" : "move-change-ordinary-rearm-closes";
        std::unique_ptr<Rig> r(new Rig);
        r->open();
        Drive& d = r->driver.drives[0];
        d.statusBits = true;
        d.travelReads = 100000; // Manufactured continuing travel, no completion law.
        uint32_t trial = 0;
        enabled(*r, trial);
        CHECK(has(r->command("@1 host 0", 50), "\"ok\":true"));
        ArmSpec spec;
        spec.rel = 0;
        CHECK(r->run(arm(1, trial, spec) + ",1").failure == E::RouteFailure::NONE);
        r->turns(2);
        if (!allow) {
            r->release();
            CHECK(r->run(arm(1, trial, spec)).failure == E::RouteFailure::NONE);
            r->turns(2); // A successful ordinary arming must withdraw earlier change permission.
        }
        CHECK(has(r->command("@2 accel 500", 50), "\"ok\":true"));
        CHECK(has(r->command("@3 decel 500", 50), "\"ok\":true"));
        d.velocity = 30; // Only the fake's post-trigger feedback reports this native running rate.
        CHECK(r->send("@4 move absolute 800 steps native 30 configured deadline 10000") == E::ConsoleInput::FORWARDED);
        for (unsigned n = 0; n < 2000 &&
             !(r->one.moveAction().latest.present && r->one.moveAction().phase == L::MovePhase::WAITING); ++n)
            r->turn();
        CHECK(r->one.moveActive() && r->one.moveAction().latest.present);
        const uint64_t deadline = r->one.moveAction().deadlineUs;
        size_t first = r->driver.requests.size();
        const std::string retarget = r->command("@5 move retarget 1 absolute 1600 steps native 30 configured", 30);
        CHECK(has(retarget, "\"ok\":false") && r->downloadsFrom(first) == 0);
        for (unsigned n = 0; n < 2000 && r->one.moveAction().phase != L::MovePhase::WAITING; ++n)
            r->turn();
        first = r->driver.requests.size();
        const std::string changed = r->command("@6 move speed 1 60 immediate", 100);
        CHECK(has(changed, allow ? "\"result\":\"accepted\"" : "\"ok\":false"));
        CHECK(r->one.moveAction().deadlineUs == deadline);
        if (allow) {
            const L::MoveContext& native = r->one.moveAction();
            CHECK(native.replacementEvidence.gate == L::MoveChangeGate::ATTENDED_EXPERIMENT &&
                  native.replacementEvidence.record == trial && !native.replacementEvidence.parameterMask &&
                  !native.replacementEvidence.immediateQualified && !native.replacementEvidence.completionQualified &&
                  !native.replacementEvidence.stopQualified);
            CHECK(native.parameters.targetNative == 800 && native.speed.effectiveNative == 60);
            CHECK(r->one.originalMoveAction().interruption == M::MoveInterruption::REPLACED &&
                  r->one.originalMoveAction().speed.effectiveNative == 30);
            CHECK(r->axis1.motion.normalResult(1) && r->axis1.motion.normalResult().id != 1);
            CHECK(r->downloadsFrom(first) > 0);
            CHECK(has(r->uart.output, "\"physical_interruption_observed\":false"));
        } else {
            CHECK(!r->one.moveAction().relation.originalOperationId && r->downloadsFrom(first) == 0);
        }
    }
}
// A relative position record of this fake (prompt 58): its identity, signals and rule, base ACTUAL, 1..60 rpm,
// ramps 100..1000 ms and at most 100 counts. Test data in the record format, not a measurement.
L::MeasuredRecord fakePositionRecord() {
    L::MeasuredRecord r;
    r.kind = L::RecordKind::POSITION;
    std::memset(r.evidence, 0, sizeof r.evidence);
    std::memcpy(r.evidence, "bench-console-fixture", sizeof "bench-console-fixture");
    r.model = L::SettingsModel::CL86_C;
    r.identity.deviceType = DEVICE_TYPE;
    r.identity.hardwareVersion = HARDWARE;
    r.identity.softwareVersion = SOFTWARE;
    r.identity.vendorId = VENDOR;
    r.identity.productCode = PRODUCT;
    r.identity.revision = REVISION;
    r.identity.modelCode = MODEL;
    r.identity.firmwareCode = FIRMWARE;
    L::PositionScope& p = r.position;
    p.move = L::RecordMoveKind::RELATIVE;
    p.relativeBase = L::RelativeBase::ACTUAL;
    p.rpm.minimum = 1;
    p.rpm.maximum = 60;
    p.rampMs.minimum = 100;
    p.rampMs.maximum = 1000;
    p.maximumDistance = 100;
    p.acceptance.source = p.completion.source = L::MoveSignalSource::STATUSWORD;
    p.acceptance.mask = p.acceptance.value = ACCEPT_BIT;
    p.completion.mask = p.completion.value = COMPLETE_BIT;
    p.rule = L::CompletionRule::AFTER_ABSENCE;
    p.baseBasis = p.rpm.basis = p.rampMs.basis = p.distanceBasis = p.signalsBasis = L::RecordBasis::MEASURED;
    return r;
}
std::string recordLine(const L::MeasuredRecord& record) {
    char text[L::RECORD_TEXT_CAPACITY + 1];
    size_t size = 0;
    L::RecordRefusal refusal;
    CHECK(L::encodeRecord(text, sizeof text, size, refusal, record));
    return std::string(text, size);
}
// The bench console's record slots (prompt 58 stage (c)): a relative position record loaded and bound through
// the console narrows the arming's move. Inside its box the move runs under the record's evidence; outside it
// is refused before any TX; a move under the record admits no change, before any TX.
void testRecordBoundMove() {
    scenario = "record-bound-move";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    Drive& d = r->driver.drives[0];
    d.statusBits = true;
    uint32_t trial = 0;
    enabled(*r, trial);
    CHECK(has(r->command("@1 host 0", 100), "\"ok\":true"));
    const L::MeasuredRecord record = fakePositionRecord();
    const std::string line = recordLine(record);
    uint32_t id = 0;
    CHECK(L::recordId(id, record));
    // Before an arming no motion is attached, so no record slot either.
    CHECK(has(r->command("@2 record load " + line, 100), "axis_id_of_an_attached_axis_required"));
    // Armed with change permission, as testExplicitMoveChangeArming's admitted case.
    ArmSpec spec;
    spec.sp = spec.base = d.position;
    CHECK(r->run(arm(1, trial, spec) + ",1").failure == E::RouteFailure::NONE);
    r->turns(2);
    CHECK(has(r->command("@3 accel 1000", 100), "\"ok\":true") && has(r->command("@4 decel 1000", 100), "\"ok\":true"));
    size_t first = r->driver.requests.size();
    CHECK(has(r->command("@5 record load " + line, 100), "\"state\":\"loaded\""));
    CHECK(has(r->command("@6 record use relative", 100), "\"state\":\"bound\""));
    CHECK(r->driver.requests.size() == first); // Load and use send nothing.
    // Outside the box: refused by the record before any TX, the arming's prerequisites kept.
    std::string out = r->command("@7 move relative 500 steps native 1 configured deadline 10000", 100);
    CHECK(has(out, "\"ok\":false") &&
          has(out, ("\"detail\":" + std::to_string(int(L::RecordCheckError::DISTANCE))).c_str()));
    out = r->command("@8 move relative 16 steps native 120 configured deadline 10000", 100);
    CHECK(has(out, "\"ok\":false") &&
          has(out, ("\"detail\":" + std::to_string(int(L::RecordCheckError::SPEED))).c_str()));
    CHECK(r->driver.requests.size() == first && !r->one.moveActive());
    // Inside: the move runs on the record's evidence (its id, not the arming's 19) and completes.
    out = r->command("@9 move relative 16 steps native 1 configured deadline 10000", 8000);
    CHECK(has(out, "\"type\":\"terminal\",\"id\":9,\"command\":\"move\",\"ok\":true"));
    CHECK(r->one.moveAction().state == M::ActionState::SUCCEEDED && r->one.moveAction().evidence.record == id &&
          r->axis1.motion.normalResult().record == id && d.position == 16);
    CHECK(has(r->command("@10 release " + std::to_string(r->axis1.motion.normalResult().id), 100), "\"ok\":true"));
    r->release();
    // A record-bound move admits no change: refused before any TX, the move left running as it was.
    spec.sp = spec.base = d.position;
    CHECK(r->run(arm(1, trial, spec) + ",1").failure == E::RouteFailure::NONE);
    r->turns(2);
    d.travelReads = 100000; // Manufactured continuing travel, no completion law.
    CHECK(r->send("@11 move relative 16 steps native 30 configured deadline 10000") == E::ConsoleInput::FORWARDED);
    for (unsigned n = 0; n < 2000 &&
         !(r->one.moveAction().latest.present && r->one.moveAction().phase == L::MovePhase::WAITING); ++n)
        r->turn();
    CHECK(r->one.moveActive() && r->axis1.motion.normalResult().record == id);
    first = r->driver.requests.size();
    const std::string moveId = std::to_string(r->axis1.motion.normalResult().id);
    const std::string changed = r->command("@12 move speed " + moveId + " 60 immediate", 30);
    CHECK(has(changed, "\"ok\":false") && has(changed, "admits no change") && r->downloadsFrom(first) == 0);
    CHECK(r->one.moveActive() && !r->one.moveAction().relation.originalOperationId);
    CHECK(has(r->command("@13 stop normal", 8000), "\"command\":\"stop\""));
    wholeLines(r->uart.output);
}
// The velocity arming from this fake's released mode 3 standstill, then the console's finite velocity run with
// its own stop at the due time, counted as a VELOCITY route and its stop.
void testVelocityArming() {
    scenario = "velocity";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    uint32_t trial = 0;
    velocityRig(*r, trial);
    const uint8_t before = r->route.motionAdmissions();
    const std::string line = velocityArming(trial);
    size_t first = r->driver.requests.size();
    const E::RouteRecord& a = r->run(line);
    CHECK(a.failure == E::RouteFailure::NONE && a.checkPassed && r->downloadsFrom(first) == 0);
    CHECK(r->driver.requests.size() - first == 20);
    r->turns(2);
    CHECK(has(r->notices, "route=arm-velocity relative=0 witness=0"));
    // The run's stop kind is the arming line's, HALT: the library refuses the other.
    CHECK(has(r->command("@2 velocity 6 rpm native 12000 configured fast", 100), "\"ok\":false"));
    CHECK(r->route.motionAdmissions() == before);
    CHECK(has(r->command("@51 timing response 110000", 100), "\"response_us\":110000"));
    first = r->driver.requests.size();
    const std::string run = r->command("@3 velocity 6 rpm native 12000 configured normal", 30000);
    CHECK(has(run, "\"id\":3,\"command\":\"velocity\",\"ok\":true,\"status\":\"OK\",\"result\":\"accepted\""));
    CHECK(has(run, "\"type\":\"terminal\",\"id\":3,\"command\":\"velocity\",\"ok\":true"));
    const L::VelocityContext& c = r->one.velocityAction();
    CHECK(c.state == M::ActionState::SUCCEEDED && c.rate.effectiveNative == 6 && !c.needsStop);
    CHECK(c.options.service.responseTimeoutUs == 110000 && c.options.requiredStopBudgetUs == 1760000);
    const uint8_t halt[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0x01, 0, 0};
    bool stopped = false;
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        stopped = stopped || sameFrame(r->driver.requests[i], 1, halt);
    CHECK(stopped && d.velocity == 0);
    CHECK(r->route.motionAdmissions() == before + 2); // The run and its own stop, as VELOCITY counts them.
    wholeLines(r->uart.output);
}
// Backlog S52: the library's quick-stop deadline rule at the console. The console gives `velocity ... fast`
// its duration plus ten seconds, so the time after due is 10000 ms. A QUICK_STOP run needs the armed read
// interval plus 15 service budgets (2 x the 175 ms response timeout = 350 ms each, 5250 ms) to be less
// than that: 4749 ms is admitted, 4750 ms is refused before any write.
void testVelocityQuickStopIntervalBoundary() {
    for (unsigned variant = 0; variant != 2; ++variant) {
        const bool refused = variant == 1;
        const unsigned intervalMs = refused ? 4750 : 4749;
        scenario = refused ? "velocity-quick-interval-4750" : "velocity-quick-interval-4749";
        std::unique_ptr<Rig> r(new Rig);
        uint32_t trial = 0;
        velocityRig(*r, trial);
        CHECK(has(r->command("@50 timing response 175000", 100), "\"response_us\":175000"));
        CHECK(r->run(velocityArming(trial, 2, "1500,1500,500", 6, intervalMs)).failure == E::RouteFailure::NONE);
        r->turns(2);
        const uint8_t before = r->route.motionAdmissions();
        const size_t first = r->driver.requests.size();
        const std::string reply = r->command("@3 velocity 6 rpm native 12000 configured fast", 1500);
        if (refused) {
            CHECK(has(reply, "\"id\":3,\"command\":\"velocity\",\"ok\":false"));
            CHECK(has(reply, "velocity deadline lacks a quick stop's second check after due (stop interval)"));
            CHECK(r->driver.requests.size() == first && r->route.motionAdmissions() == before);
            CHECK(!r->one.velocityActive() && !r->one.velocityNeedsStop());
        } else {
            CHECK(has(reply, "\"result\":\"accepted\""));
            CHECK(r->one.velocityActive() && r->driver.requests.size() > first);
            settle(*r);
        }
        wholeLines(r->uart.output);
    }
}
// A local cancel of a running console velocity would withdraw its own stop at the due time, its only software
// bound: ProbeMotion refuses it, by request ID and without one, and the run's stop still leaves at its due time.
void testVelocityCancelRefused() {
    scenario = "velocity-cancel";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    uint32_t trial = 0;
    velocityRig(*r, trial);
    const size_t first = velocityRunning(*r, trial);
    const std::string reply = r->uart.output.substr(r->uart.output.rfind("\"id\":3,\"command\":\"velocity\""));
    const size_t at = reply.find("\"operation_id\":");
    CHECK(at != std::string::npos);
    const std::string operation = std::to_string(std::strtoul(reply.c_str() + at + 15, nullptr, 10));
    const std::string bare = r->command("@4 cancel", 100);
    const std::string named = r->command("@5 cancel " + operation, 100);
    CHECK(has(bare, "\"id\":4,\"command\":\"cancel\",\"ok\":false"));
    CHECK(has(named, "\"id\":5,\"command\":\"cancel\",\"ok\":false") && has(named, "not_cancellable"));
    const L::VelocityContext& c = r->one.velocityAction();
    CHECK(r->one.velocityActive() && c.interruption == M::VelocityInterruption::NONE && d.velocity != 0);
    CHECK(!sentFrom(*r, first, HALT_WORD) && !sentFrom(*r, first, QUICK_WORD));
    settle(*r);
    CHECK(has(r->uart.output, "\"type\":\"terminal\",\"id\":3,\"command\":\"velocity\",\"ok\":true"));
    CHECK(sentFrom(*r, first, HALT_WORD) == 1 && d.velocity == 0 && d.lastWord == 0x010f);
    CHECK(c.state == M::ActionState::SUCCEEDED && !r->one.velocityNeedsStop());
    wholeLines(r->uart.output);
}
// An explicit console stop during a running console velocity: AxisSession::requestStop withdraws the run, and
// with it its own stop at the due time, before it validates the explicit one. Whatever that stop's outcome,
// accepted, refused or never valid, a stop word still leaves for the turning drive.
void testVelocityExplicitStops() {
    // stop normal, the run's own kind: the explicit HALT is the stop.
    {
        scenario = "velocity-stop-normal";
        std::unique_ptr<Rig> r(new Rig);
        uint32_t trial = 0;
        velocityRig(*r, trial);
        const size_t first = velocityRunning(*r, trial);
        const std::string stopped = r->command("@4 stop normal", 4000);
        CHECK(has(stopped, "\"id\":4,\"command\":\"stop\",\"ok\":true,\"status\":\"OK\",\"result\":\"accepted\""));
        CHECK(r->one.velocityAction().interruption == M::VelocityInterruption::STOP);
        settle(*r);
        CHECK(sentFrom(*r, first, HALT_WORD) == 1 && r->driver.drives[0].velocity == 0 &&
              r->driver.drives[0].lastWord == 0x010f);
        CHECK(has(r->uart.output, "\"type\":\"terminal\",\"id\":4,\"command\":\"stop\""));
        wholeLines(r->uart.output);
    }
    // stop fast on a run whose own stop is HALT: QUICK_STOP leaves (sequenced or best effort, 000B either way).
    for (const char* budgets : {"1500,1500,500", "1500,0,500"}) {
        scenario = budgets[5] == '0' ? "velocity-stop-fast-no-best-effort" : "velocity-stop-fast";
        std::unique_ptr<Rig> r(new Rig);
        uint32_t trial = 0;
        velocityRig(*r, trial);
        const size_t first = velocityRunning(*r, trial, 1, budgets);
        const std::string stopped = r->command("@4 stop fast", 4000);
        if (std::getenv("BENCH_CONSOLE_DEBUG"))
            std::fputs(stopped.c_str(), stderr);
        CHECK(has(stopped, "\"id\":4,\"command\":\"stop\",\"ok\":true,\"status\":\"OK\",\"result\":\"accepted\""));
        settle(*r);
        CHECK(sentFrom(*r, first, QUICK_WORD) == 1 && !sentFrom(*r, first, HALT_WORD));
        CHECK(r->driver.drives[0].velocity == 0 && r->driver.drives[0].lastWord == 0x000b);
        wholeLines(r->uart.output);
    }
    // A refused explicit stop: stop normal after stop fast. The fast stop already left; the refusal sends nothing.
    {
        scenario = "velocity-stop-refused";
        std::unique_ptr<Rig> r(new Rig);
        uint32_t trial = 0;
        velocityRig(*r, trial);
        const size_t first = velocityRunning(*r, trial, 2);
        CHECK(has(r->command("@4 stop fast", 4000), "\"id\":4,\"command\":\"stop\",\"ok\":true"));
        const size_t before = r->driver.requests.size();
        CHECK(has(r->command("@5 stop normal", 100), "\"id\":5,\"command\":\"stop\",\"ok\":false"));
        CHECK(!sentFrom(*r, before, HALT_WORD));
        settle(*r);
        CHECK(sentFrom(*r, first, QUICK_WORD) >= 1 && r->driver.drives[0].velocity == 0);
        wholeLines(r->uart.output);
    }
    // An explicit stop refused after the withdrawal: stop normal while the run's own due-time HALT is the active
    // stop. AxisSession withdraws the run, then refuses a second HALT; the run's own stop still leaves.
    {
        scenario = "velocity-stop-during-own-stop";
        std::unique_ptr<Rig> r(new Rig);
        uint32_t trial = 0;
        velocityRig(*r, trial);
        const size_t first = velocityRunning(*r, trial);
        for (unsigned i = 0; i < 30000 && !r->one.stopActive(); ++i)
            r->turn();
        CHECK(r->one.stopActive() && r->one.velocityActive());
        const std::string refused = r->command("@4 stop normal", 200);
        if (std::getenv("BENCH_CONSOLE_DEBUG"))
            std::fputs(refused.c_str(), stderr);
        CHECK(has(refused, "\"id\":4,\"command\":\"stop\",\"ok\":false"));
        settle(*r);
        CHECK(sentFrom(*r, first, HALT_WORD) == 1 && r->driver.drives[0].velocity == 0);
        wholeLines(r->uart.output);
    }
    // A stop line the console never admits: the run is untouched and its own stop leaves at the due time.
    {
        scenario = "velocity-stop-invalid";
        std::unique_ptr<Rig> r(new Rig);
        uint32_t trial = 0;
        velocityRig(*r, trial);
        const size_t first = velocityRunning(*r, trial);
        CHECK(has(r->command("@4 stop sideways", 100), "\"id\":4,\"command\":\"stop\",\"ok\":false"));
        CHECK(r->one.velocityActive() && r->one.velocityAction().interruption == M::VelocityInterruption::NONE);
        settle(*r);
        CHECK(sentFrom(*r, first, HALT_WORD) == 1 && r->driver.drives[0].velocity == 0 && !r->one.velocityNeedsStop());
        wholeLines(r->uart.output);
    }
}
// A refused arming applies nothing: its reads are not current, so the console's motion line is refused before
// the console sees it. main.cpp refuses a T line while the console retains an operation; this rig starts the
// route directly so that BenchConsole::arm itself meets the refusal.
void testRefusedArming() {
    scenario = "arming-refused";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    r->driver.drives[0].statusBits = true;
    uint32_t trial = 0;
    enabled(*r, trial);
    CHECK(has(r->command("@1 host 0", 100), "\"ok\":true"));
    armed(*r, trial);
    CHECK(has(r->command("@2 accel 1000", 100), "\"ok\":true") && has(r->command("@3 decel 1000", 100), "\"ok\":true"));
    const std::string moved = r->command("@4 move relative 16 steps native 1 configured deadline 10000", 8000);
    CHECK(has(moved, "\"type\":\"terminal\",\"id\":4,\"command\":\"move\",\"ok\":true") && r->console.holds());
    r->release();
    // The retained move result refuses the new prerequisites (ProbeMotion): the arming is refused whole.
    r->notices.clear();
    ArmSpec spec;
    spec.sp = spec.base = r->driver.drives[0].position;
    CHECK(r->run(arm(1, trial, spec)).failure == E::RouteFailure::NONE);
    r->turns(2);
    CHECK(has(r->notices, ("CONSOLE arm refused node=1 trial=" + std::to_string(trial)).c_str()));
    CHECK(has(r->command("@5 release 1", 100), "\"ok\":true") && !r->console.holds());
    // The refused arming did not replenish consumed prerequisites; nothing is counted or sent.
    const size_t first = r->driver.requests.size();
    const uint8_t admissions = r->route.motionAdmissions();
    CHECK(has(r->command("@6 move relative 16 steps native 1 configured deadline 10000", 100), "prerequisites"));
    r->turns(20);
    CHECK(r->downloadsFrom(first) == 0 && r->route.motionAdmissions() == admissions);
    wholeLines(r->uart.output);
}
// One node's stop budgets never name another node's stop: a witness arming of node 2 names none, so a console
// stop there has no prerequisites and sends nothing, and node 1's own budgets come back with its next arming.
void testBudgetsPerNode() {
    scenario = "budgets-per-node";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    r->driver.drives[0].statusBits = true;
    r->driver.drives[1].statusBits = true;
    uint32_t trial = 0;
    enabled(*r, trial);
    CHECK(has(r->command("@1 host 0", 100), "\"ok\":true"));
    ArmSpec spec;
    spec.sd = 2500;
    armed(*r, trial, spec);
    r->release();
    CHECK(r->run("M2," + id(trial) + ",1,1,200").failure == E::RouteFailure::NONE);
    r->release();
    r->heartbeat(2);
    r->notices.clear();
    CHECK(r->run("X2," + id(trial) + ",1," + std::to_string(r->driver.drives[1].position)).failure ==
          E::RouteFailure::NONE);
    r->turns(2);
    CHECK(has(r->notices, "CONSOLE armed node=2") && r->console.armedNode() == 2);
    CHECK(has(r->command("@2 host 1", 100), "\"ok\":true"));
    size_t first = r->driver.requests.size();
    CHECK(has(r->command("@3 stop normal", 400), "\"id\":3,\"command\":\"stop\",\"ok\":false"));
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        CHECK(r->driver.requests[i].id != 0x602 || r->driver.requests[i].data[0] == 0x40);
    // Node 1 armed again: its stop is named from its own arming line's budgets.
    r->release();
    CHECK(has(r->command("@4 host 0", 100), "\"ok\":true"));
    armed(*r, trial, spec);
    CHECK(r->console.armedNode() == 1);
    first = r->driver.requests.size();
    const uint64_t at = r->uart.now;
    CHECK(has(r->command("@5 stop normal", 4000), "\"id\":5,\"command\":\"stop\",\"ok\":true"));
    CHECK(sentFrom(*r, first, HALT_WORD) == 1);
    const L::ActionContext& halt = r->one.stopAction(L::StopKind::HALT);
    CHECK(halt.deadlineUs >= at + 2500000ull && halt.deadlineUs <= at + 2500000ull + 10000);
    wholeLines(r->uart.output);
}
// A drive fault reported after the arming holds back the move's first download unsent.
void testFaultHoldsBack() {
    scenario = "fault";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    r->driver.drives[0].statusBits = true;
    uint32_t trial = 0;
    enabled(*r, trial);
    CHECK(has(r->command("@1 host 0", 100), "\"ok\":true"));
    armed(*r, trial);
    CHECK(has(r->command("@2 accel 1000", 100), "\"ok\":true") && has(r->command("@3 decel 1000", 100), "\"ok\":true"));
    M::Frame emcy = frame(0x81, 8);
    emcy.data[0] = 0x10; // A nonzero error code from this fake, not a CL86-C code.
    emcy.data[1] = 0x23;
    r->driver.push(emcy);
    r->turns(3);
    CHECK(r->services.node(0)->emcyCount == 1);
    const size_t first = r->driver.requests.size();
    const std::string moved = r->command("@4 move relative 16 steps native 1 configured deadline 10000", 3000);
    CHECK(has(moved, "\"result\":\"accepted\"") && has(moved, "\"type\":\"terminal\",\"id\":4,\"command\":\"move\",\"ok\":false"));
    CHECK(r->downloadsFrom(first) == 0 && r->one.faultBlocked());
}
// On 27b439ea, TY2 obtained the 7,424-byte motion slot, then the old 4,512-byte combined
// evidence/record block refused. Model usable sizes below the measured free extents of
// 7,780 (RTC), 4,436 and 2,532 (ordinary RAM); ordinary RAM has priority on this S2.
struct FragmentedAxisHeap {
    alignas(E::ProbeMotion) unsigned char large[7680];
    alignas(E::BenchAxis) unsigned char medium[4352];
    alignas(E::AxisRecords) unsigned char small[2432];
    bool largeHeld = false, mediumHeld = false, smallHeld = false, allowSmall = false;
    unsigned releases = 0, calls = 0;
    E::BenchAllocator allocator() {
        E::BenchAllocator result;
        result.context = this;
        result.allocate = [](void* context, size_t alignment, size_t size) -> void* {
            FragmentedAxisHeap& h = *static_cast<FragmentedAxisHeap*>(context);
            ++h.calls;
            if (h.allowSmall && !h.smallHeld && size <= sizeof(h.small) && alignment <= alignof(E::AxisRecords)) {
                h.smallHeld = true;
                return h.small;
            }
            if (!h.mediumHeld && size <= sizeof(h.medium) && alignment <= alignof(E::BenchAxis)) {
                h.mediumHeld = true;
                return h.medium;
            }
            if (!h.largeHeld && size <= sizeof(h.large) && alignment <= alignof(E::ProbeMotion)) {
                h.largeHeld = true;
                return h.large;
            }
            return nullptr;
        };
        result.release = [](void* context, void* memory) {
            FragmentedAxisHeap& h = *static_cast<FragmentedAxisHeap*>(context);
            if (memory == h.large && h.largeHeld)
                h.largeHeld = false;
            else if (memory == h.medium && h.mediumHeld)
                h.mediumHeld = false;
            else if (memory == h.small && h.smallHeld)
                h.smallHeld = false;
            else
                CHECK(false);
            ++h.releases;
        };
        return result;
    }
};
void testTwoArmedAxes() {
    scenario = "two-owned-armings-independent-stop";
    FragmentedAxisHeap heap;
    std::unique_ptr<Rig> r(new Rig(false));
    CHECK(r->console.attachAxis(1, r->axis1));
    r->open();
    for (auto& drive : r->driver.drives) {
        drive.statusBits = true;
        drive.travelReads = 100000;
    }
    uint32_t trial = 0;
    enabled(*r, trial, 1);
    enabled(*r, trial, 2);
    CHECK(has(r->command("@1 host 0", 20), "\"ok\":true"));
    ArmSpec spec;
    CHECK(r->run(arm(1, trial, spec)).failure == E::RouteFailure::NONE);
    r->turns(2);
    const uint64_t firstReadUs = r->axis1.armedState.servicedUs;
    const uint32_t firstTrial = r->axis1.armedTrial;
    r->release();
    const E::BenchAllocator allocator = heap.allocator();
    CHECK(sizeof(E::BenchAxis) + sizeof(E::AxisRecords) > sizeof(heap.medium));
    E::RecordSlot slot;
    L::RecordRefusal refusal;
    CHECK(r->axis1.motion.loadRecord(fakePositionRecord(), refusal, slot));
    const size_t beforePlacement = r->driver.requests.size();
    CHECK(!r->console.placeAxis(2, r->two, r->route.enableFaultHold(2), allocator));
    CHECK(!r->console.hasAxis(2) && !heap.largeHeld && !heap.mediumHeld && !heap.smallHeld && heap.releases == 2);
    E::RecordView view;
    CHECK(r->axis1.motion.showRecord(slot, view) && view.record.position.maximumDistance == 100);
    CHECK(r->axis1.armedTrial == firstTrial && r->axis1.armedState.servicedUs == firstReadUs &&
          r->console.console().motionForAxis(1) == &r->axis1.motion && r->driver.requests.size() == beforePlacement);
    heap.allowSmall = true;
    E::BenchAxis* second = r->console.placeAxis(2, r->two, r->route.enableFaultHold(2), allocator);
    CHECK(second && heap.largeHeld && heap.mediumHeld && heap.smallHeld && heap.calls == 6);
    CHECK(r->console.placeAxis(2, r->two, r->route.enableFaultHold(2), allocator) == second && heap.calls == 6);
    CHECK(!r->console.placeAxis(2, r->one, r->route.enableFaultHold(1), allocator) && heap.calls == 6);
    CHECK(!second->motion.showRecord(slot, view));
    auto peerRecord = fakePositionRecord();
    peerRecord.position.maximumDistance = 80;
    CHECK(second->motion.loadRecord(peerRecord, refusal, slot));
    CHECK(second->motion.showRecord(slot, view) && view.record.position.maximumDistance == 80);
    CHECK(r->axis1.motion.showRecord(slot, view) && view.record.position.maximumDistance == 100);
    CHECK(r->run(arm(2, trial, spec)).failure == E::RouteFailure::NONE);
    r->turns(2);
    CHECK(r->axis1.armedTrial == firstTrial && r->axis1.armedState.servicedUs == firstReadUs);
    CHECK(second->armedTrial != firstTrial);
    CHECK(r->console.console().motionForAxis(1) == &r->axis1.motion);
    CHECK(r->console.console().motionForAxis(2) == &second->motion);
    CHECK(has(r->command("@2 useaddr 1", 20), "\"ok\":true"));
    CHECK(has(r->command("@3 accel 1000", 20), "\"ok\":true"));
    CHECK(has(r->command("@4 decel 1000", 20), "\"ok\":true"));
    const unsigned admissions = r->route.motionAdmissions();
    CHECK(has(r->command("@5 move relative 16 steps native 1 configured deadline 10000", 250), "\"result\":\"accepted\""));
    CHECK(r->one.moveActive());
    CHECK(has(r->command("@6 useaddr 2", 20), "\"ok\":true"));
    CHECK(has(r->command("@7 accel 1000", 20), "\"ok\":true"));
    CHECK(has(r->command("@8 decel 1000", 20), "\"ok\":true"));
    CHECK(has(r->command("@9 move relative 32 steps native 1 configured deadline 10000", 250), "\"result\":\"accepted\""));
    CHECK(r->one.moveActive() && r->two.moveActive());
    CHECK(r->route.motionAdmissions() == admissions + 2);
    // Select the first axis, then address the second stop explicitly. Selection is unchanged.
    CHECK(has(r->command("@10 useaddr 1", 20), "\"ok\":true"));
    const size_t start = r->driver.requests.size();
    const std::string stopped = r->command("@11 stop 2 fast", 500);
    CHECK(has(stopped, "\"result\":\"accepted\""));
    CHECK(r->one.moveActive() && !r->two.moveActive());
    bool secondStop = false;
    for (size_t i = start; i < r->driver.requests.size(); ++i) {
        const M::Frame& frame = r->driver.requests[i];
        if (frame.data[0] == 0x2b && frame.data[1] == 0x40 && frame.data[2] == 0x60) {
            CHECK(frame.id == 0x602); // No first-axis controlword caused by the second-axis stop.
            secondStop = true;
        }
    }
    CHECK(secondStop && r->route.motionAdmissions() == admissions + 3);
    CHECK(r->firmware.app().selected()->channel.binding.logicalAxisId == 1);
    // The second axis retains its earlier fast stop, so it refuses another. That
    // refusal must not prevent the group from stopping the first axis.
    const std::string group = r->command("@12 stop all fast", 1000);
    CHECK(has(group, "\"type\":\"group_stop_axis\""));
    CHECK(!r->one.moveActive() && r->route.motionAdmissions() == admissions + 4);
    wholeLines(r->uart.output);
    second->~BenchAxis();
}
// main.cpp's loop around the rig, in main.cpp's order and through the image's own policy (benchActivity,
// trialLineRefusal, dumpRefusal in BenchConsole.h): its T lines, record report and dump (dumpTrial), its
// retained one-shot response (line, flushResponse) and the console's turn, over a UART that takes
// Console::rate bytes per 1 ms turn. The pair summary is a short stand-in for main.cpp's TRIAL_PAIR text.
struct Image {
    Rig& r;
    bool dumping = false, reported = true, pairUndumped = false;
    unsigned cursor = 0, lastTurns = 0;
    std::string retained;
    explicit Image(Rig& rig) : r(rig) {}
    E::BenchHolds holds() const {
        E::BenchHolds h;
        h.trial = r.route.record();
        h.dumping = dumping;
        h.retained = !retained.empty();
        h.console = r.console.holds();
        h.controller = true;
        return h;
    }
    bool written(const std::string& text) {
        return r.firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(text.data()), text.size());
    }
    // main.cpp's line(): written, else retained when nothing is, else dropped.
    void line(const std::string& text) {
        if (retained.empty() && written(text))
            return;
        if (retained.empty() && text.size() < 320)
            retained = text;
    }
    bool dumpTrial() {
        char out[256];
        bool last = false;
        if (!r.route.formatLine(cursor, out, sizeof out, &last))
            return false;
        if (written(out)) {
            ++cursor;
            return !last;
        }
        return true;
    }
    void turn() {
        r.uart.now += 1000;
        r.uart.room = r.uart.rate;
        r.driver.deliver();
        r.firmware.service();
        r.route.service(r.firmware.owner().lastTimeUs());
        const E::RouteRecord* t = r.route.record();
        const bool pair = t && E::isArmingPair(t->plan.kind);
        if (t && t->terminal && !reported && !(pair && !retained.empty())) {
            reported = true;
            r.services.clearUploadExperiment(0);
            r.services.clearUploadExperiment(1);
            if (pair) {
                pairUndumped = true;
                line("TRIAL_PAIR id=" + std::to_string(t->plan.trial) + " route=" + E::routeName(t->plan.kind) +
                     " failure=" + std::to_string(unsigned(t->failure)) + "\n");
            } else {
                dumping = true;
                cursor = 0;
            }
        }
        if (!retained.empty() && written(retained))
            retained.clear();
        r.bench = holds();
        r.derive();
        r.console.service(r.uart.now, r.activity);
        if (dumping && retained.empty() && !r.console.outputPending() && !r.firmware.platform().stats().outputUsed)
            dumping = dumpTrial();
        if (r.console.notice() && retained.empty()) {
            r.notices += r.console.notice();
            line(r.console.notice());
            r.console.clearNotice();
        }
    }
    void turns(unsigned n) {
        for (unsigned i = 0; i < n; ++i)
            turn();
    }
    // main.cpp takes no input while a response is retained.
    void room() {
        for (unsigned i = 0; i < 20000 && !retained.empty(); ++i)
            turn();
        CHECK(retained.empty());
    }
    // A T line without its T, as main.cpp's input path takes it. @return What the bench printed for it.
    std::string trial(const std::string& text) {
        room();
        const size_t mark = r.uart.output.size();
        E::RoutePlan plan;
        auto scope = holds();
        const bool parsed = E::parseRouteCommand(text.data(), text.size(), plan);
        scope.console = parsed && r.console.axisHeld(plan.node);
        const char* refusal = E::trialLineRefusal(scope);
        if (!refusal) refusal = parsed ? r.begin(plan) : "syntax";
        if (refusal)
            line(std::string("TRIAL_REFUSED reason=") + refusal + "; no work\n");
        else {
            reported = false;
            line(std::string("TRIAL admitted route=") + E::routeName(r.route.record()->plan.kind) +
                 " node=" + std::to_string(r.route.record()->plan.node) + "\n");
        }
        turns(40);
        return r.uart.output.substr(mark);
    }
    // main.cpp's `d` and `r` for a route record.
    std::string key(char c) {
        room();
        const size_t mark = r.uart.output.size();
        const E::RouteRecord* t = r.route.record();
        if (c == 'd') {
            const char* refusal = E::dumpRefusal(holds(), t && t->terminal);
            if (!refusal) {
                dumping = true;
                cursor = 0;
                pairUndumped = false;
            } else
                line(std::strcmp(refusal, "console") == 0
                         ? "DUMP refused reason=console; release the console's results first\n"
                         : "DUMP unavailable\n");
        } else if (c == 'r' && t) {
            line(pairUndumped               ? "TRIAL release refused reason=undumped; d first\n"
                 : !dumping && r.route.release() ? "TRIAL record released; sessions and uncertainty retained\n"
                                                 : "TRIAL release refused\n");
        }
        // Its first whole line, at the UART's rate: the reply, or a dump's first line.
        for (unsigned i = 0; i < 400 && (r.uart.output.find('\n', mark) == std::string::npos ||
             (c == 'r' && r.uart.output.find("TRIAL ", mark) == std::string::npos)); ++i)
            turn();
        turns(20);
        return r.uart.output.substr(mark);
    }
    // One console line, then turns until `until` is printed or `limit` turns have passed.
    // @return What was printed since the line; lastTurns counts the turns taken.
    std::string console(const std::string& text, const std::string& until, unsigned limit = 2000) {
        room();
        const size_t mark = r.uart.output.size();
        r.bench = holds();
        r.derive();
        E::ConsoleInput taken = E::ConsoleInput::COLLECTING;
        for (char c : text)
            CHECK((taken = r.console.take(uint8_t(c), r.uart.now, r.activity)) == E::ConsoleInput::COLLECTING);
        taken = r.console.take('\r', r.uart.now, r.activity);
        CHECK(taken != E::ConsoleInput::COLLECTING);
        if (taken == E::ConsoleInput::REFUSED)
            line(r.console.reply());
        lastTurns = 0;
        // Until the line holding `until` has arrived whole, at the UART's rate.
        const auto arrived = [&]() {
            const size_t at = r.uart.output.find(until, mark);
            return at != std::string::npos && r.uart.output.find('\n', at) != std::string::npos;
        };
        while (lastTurns < limit && !arrived()) {
            turn();
            ++lastTurns;
        }
        if (std::getenv("BENCH_CONSOLE_DEBUG"))
            std::fprintf(stderr, "[%s] %u turns:\n%s\n", text.c_str(), lastTurns, r.uart.output.substr(mark).c_str());
        return r.uart.output.substr(mark);
    }
};
// The host's paired arming lines: ARM_MOVE's fields and the other node's reviewed 6064 (Ta), or the velocity
// arming's fields for both nodes (Te).
std::string pairMove(uint32_t& trial, const ArmSpec& spec, long otherPosition) {
    std::string line = arm(1, trial, spec) + "," + std::to_string(otherPosition);
    line[0] = 'a';
    return line;
}
// Every operation ID the console printed, once each, for `release`.
std::vector<unsigned long> operations(const std::string& output) {
    std::vector<unsigned long> ids;
    for (size_t at = output.find("\"operation_id\":"); at != std::string::npos;
         at = output.find("\"operation_id\":", at + 1)) {
        const unsigned long id = std::strtoul(output.c_str() + at + 15, nullptr, 10);
        bool seen = !id;
        for (unsigned long known : ids)
            seen = seen || known == id;
        if (!seen)
            ids.push_back(id);
    }
    return ids;
}
void releaseAll(Image& m, unsigned& request) {
    for (unsigned long id : operations(m.r.uart.output)) {
        const std::string tag = "\"id\":" + std::to_string(++request) + ",";
        m.console("@" + std::to_string(request) + " release " + std::to_string(id), tag, 400);
    }
    CHECK(!m.r.console.holds());
}
// The first console move stays live while a second axis arms and a slow dump yields to replies.
void testSingleArmingGuard() {
    scenario = "single-arming-guard";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    for (auto& drive : r->driver.drives) {
        drive.statusBits = true;
        drive.travelReads = 100000;
    }
    uint32_t trial = 0;
    enabled(*r, trial, 1);
    enabled(*r, trial, 2);
    Image m(*r);
    r->uart.rate = 11; // 115200 baud 8N1: 11.52 bytes per 1 ms turn.
    unsigned request = 0;
    CHECK(has(m.console("@" + std::to_string(++request) + " host 0", "\"id\":1,"), "\"ok\":true"));
    ArmSpec spec;
    spec.rel = 0;
    spec.sp = r->driver.drives[0].position;
    CHECK(has(m.trial(arm(1, trial, spec)), "TRIAL admitted route=arm-move node=1"));
    for (unsigned i = 0; i < 5000 && !m.dumping; ++i)
        m.turn();
    CHECK(m.dumping && r->axis1.armedTrial == trial);
    // The reply arrives before END even at the historical 115200 baud throughput.
    const std::string accel = m.console("@" + std::to_string(++request) + " accel 1000", "\"id\":2,", 30000);
    CHECK(has(accel, "\"ok\":true") && m.dumping && m.lastTurns < 100);
    for (unsigned i = 0; i < 30000 && m.dumping; ++i) m.turn();
    CHECK(has(m.key('r'), "TRIAL record released"));
    CHECK(has(m.console("@" + std::to_string(++request) + " decel 1000", "\"id\":3,"), "\"ok\":true"));
    CHECK(has(m.console("@" + std::to_string(++request) + " move absolute 800 steps native 30 configured deadline 10000", "\"id\":4,"),
              "\"result\":\"accepted\""));
    CHECK(r->one.moveActive() && r->console.holds());
    const size_t requests = r->driver.requests.size();
    spec.sp = r->driver.drives[1].position;
    CHECK(has(m.trial(arm(2, trial, spec)), "TRIAL admitted route=arm-move node=2"));
    for (unsigned i = 0; i < 5000 && r->axis2.armedTrial != trial; ++i) m.turn();
    CHECK(r->axis2.armedTrial == trial && r->one.moveActive());
    bool reads = false;
    for (size_t i = requests; i < r->driver.requests.size(); ++i)
        if (r->driver.requests[i].id == 0x602) reads = true;
    CHECK(reads);
    CHECK(has(m.console("@" + std::to_string(++request) + " stop 1 normal", "\"id\":5,"), "\"result\":\"accepted\""));
    m.turns(3000);
    CHECK(!r->one.moveActive());
    releaseAll(m, request);
    wholeLines(r->uart.output);
}
// The correction: Ta prepares both axes in one record and prints one summary line instead of its dump, so
// both axes are armed, and both moves admitted and acknowledged, with no dump or arming line between them, at
// 115200 baud and within each arming's age cap. The stops are per axis and then the group, through the
// console as before. The record is dumped whole once the console's results are released.
void testPairedArming() {
    scenario = "pair-arming";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    for (auto& drive : r->driver.drives) {
        drive.statusBits = true;
        drive.travelReads = 100000; // This fake's drive keeps reporting travel until a stop word.
    }
    uint32_t trial = 0;
    enabled(*r, trial, 1);
    enabled(*r, trial, 2);
    Image m(*r);
    r->uart.rate = 11;
    unsigned request = 0;
    CHECK(has(m.console("@" + std::to_string(++request) + " host 0", "\"id\":1,"), "\"ok\":true"));
    ArmSpec spec;
    spec.rel = 0;
    spec.sp = r->driver.drives[0].position;
    const size_t requests = r->driver.requests.size();
    const uint8_t admissions = r->route.motionAdmissions();
    CHECK(has(m.trial(pairMove(trial, spec, r->driver.drives[1].position)), "TRIAL admitted route=arm-move-pair node=1"));
    for (unsigned i = 0; i < 5000 && !has(r->notices, "CONSOLE "); ++i)
        m.turn();
    CHECK(has(r->notices, ("CONSOLE armed pair nodes=1,2 trial=" + std::to_string(trial) + " route=arm-move-pair; ").c_str()));
    // Printed after the summary, which went first: both whole within a few dozen milliseconds at 115200 baud.
    unsigned printed = 0;
    while (printed < 100 && !has(r->uart.output, "nothing sent\n")) {
        m.turn();
        ++printed;
    }
    CHECK(printed < 100 && r->uart.output.find("TRIAL_PAIR id=") < r->uart.output.find("CONSOLE armed pair"));
    CHECK(r->downloadsFrom(requests) == 0 && r->route.motionAdmissions() == admissions); // Reads only.
    CHECK(has(r->uart.output, ("TRIAL_PAIR id=" + std::to_string(trial)).c_str()) && !has(r->uart.output, "TRIAL_PLAN"));
    CHECK(!m.dumping && m.pairUndumped && r->axis1.armedTrial == trial && r->axis2.armedTrial == trial);
    // Each axis's record of its own reads: node 1's were taken first, node 2's after them.
    CHECK(r->axis1.armedState.servicedUs && r->axis2.armedState.servicedUs > r->axis1.armedState.servicedUs);
    const uint64_t armedUs = r->uart.now;
    const char* lines[] = {"useaddr 1", "accel 1000", "decel 1000", "move absolute 800 steps native 30 configured deadline 10000",
                           "useaddr 2", "accel 1000", "decel 1000", "move absolute 1600 steps native 30 configured deadline 10000"};
    for (const char* text : lines) {
        const std::string tag = "\"id\":" + std::to_string(++request) + ",";
        const std::string out = m.console("@" + std::to_string(request) + " " + text, tag, 400);
        CHECK(has(out, "\"ok\":true") && m.lastTurns < 100 && !has(out, "TRIAL_"));
    }
    CHECK(r->one.moveActive() && r->two.moveActive() && r->route.motionAdmissions() == admissions + 2);
    CHECK(r->uart.now - armedUs < 9 * MotorControlCAN::serviceBudgetUs(E::ROUTE_RESPONSE_US));
    const std::string debugTag = "\"id\":" + std::to_string(++request) + ",";
    CHECK(has(m.console("@" + std::to_string(request) + " debug raw", debugTag, 400), "\"mode\":1"));
    // The terminal keeps collecting a bounded tail. Trace copies go to the console while its
    // output is blocked. More records than its diagnostic capacity give a measured whole-row discard.
    // A dump may start while moves are live. Explicit release waits until its dump completes.
    CHECK(!has(m.key('d'), "refused") && m.dumping);
    CHECK(has(m.key('r'), "TRIAL release refused") && r->route.record());
    // One axis stopped by address while the UART takes nothing: the stop is admitted and sent at once, the
    // other axis keeps moving, and the reply follows when output resumes.
    size_t first = r->driver.requests.size();
    std::string tag = "\"id\":" + std::to_string(++request) + ",";
    r->uart.blocked = true;
    for (unsigned turn = 0; turn < 300; ++turn) {
        r->driver.push(frame(0x781, 0));
        m.turn();
    }
    CHECK(!has(m.console("@" + std::to_string(request) + " stop 2 normal", tag, 200), "\"id\""));
    bool halted = false;
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        halted = halted || (r->driver.requests[i].id == 0x602 &&
                            !std::memcmp(r->driver.requests[i].data, HALT_WORD, 8));
    CHECK(halted && r->driver.drives[1].lastWord == 0x010f);
    m.turns(1300);
    CHECK(r->one.moveActive() && !r->two.moveActive());
    r->uart.blocked = false;
    m.turns(400);
    CHECK(has(r->uart.output, (tag + "\"command\":\"stop\",\"ok\":true,\"status\":\"OK\",\"result\":\"accepted\"").c_str()));
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        CHECK(!(r->driver.requests[i].id == 0x601 && r->driver.requests[i].data[0] == 0x2b &&
                r->driver.requests[i].data[1] == 0x40 && r->driver.requests[i].data[2] == 0x60));
    // The group stop reaches the other axis.
    first = r->driver.requests.size();
    tag = "\"id\":" + std::to_string(++request) + ",";
    const size_t group = r->uart.output.size();
    CHECK(has(m.console("@" + std::to_string(request) + " stop all fast", tag, 400), "\"axis_count\":2") &&
          m.lastTurns < 100);
    m.turns(3000);
    CHECK(!r->one.moveActive() && !r->two.moveActive());
    CHECK(count(r->uart.output.substr(group), "\"type\":\"group_stop_axis\"") == 2);
    bool quick = false;
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        quick = quick || sameFrame(r->driver.requests[i], 1, QUICK_WORD);
    CHECK(quick);
    tag = "\"id\":" + std::to_string(++request) + ",";
    const std::string diagnostics = m.console("@" + std::to_string(request) + " debug off", tag, 1000);
    const auto dropped = diagnostics.find("\"trace_dropped\":");
    CHECK(dropped != std::string::npos && std::strtoul(diagnostics.c_str()+dropped+16, nullptr, 10) > 0);
    CHECK(r->axis1.motion.retained() && r->axis2.motion.retained());
    CHECK(r->axis2.motion.stopRetained(L::StopKind::HALT));
    const auto accepted = operations(r->uart.output);
    CHECK(accepted.size() == 4); // Both moves, the addressed stop and the group stop.
    for (unsigned long operation : accepted) {
        const std::string key = "\"operation_id\":" + std::to_string(operation);
        unsigned terminals = 0;
        size_t begin = 0;
        for (auto end = r->uart.output.find('\n'); end != std::string::npos;
             end = r->uart.output.find('\n', begin)) {
            const auto row = r->uart.output.substr(begin, end - begin);
            begin = end + 1;
            if (has(row, "\"type\":\"terminal\"") && has(row, key.c_str())) ++terminals;
        }
        CHECK(terminals == 1);
    }
    releaseAll(m, request);
    for (unsigned i = 0; i < 60000 && m.dumping; ++i) m.turn();
    CHECK(!m.dumping);
    m.turns(100);
    // Exported after the motion: the plan, both checks, then `r`.
    const size_t mark = r->uart.output.size();
    CHECK(!has(m.key('d'), "DUMP"));
    for (unsigned i = 0; i < 60000 && m.dumping; ++i)
        m.turn();
    m.turns(100); // The ring's last queued lines, at the UART's rate.
    const std::string dump = r->uart.output.substr(mark);
    if (const char* path = std::getenv("BENCH_CONSOLE_PAIR_DUMP")) {
        // For scripts/s2_evidence.py: the packer counts the summary lines against the header's summaries=.
        if (FILE* file = std::fopen(path, "wb")) {
            std::fwrite(dump.data(), 1, dump.size(), file);
            std::fclose(file);
        }
    }
    CHECK(!m.dumping && has(dump, "TRIAL_PLAN route=arm-move-pair node=1 pair=2") &&
          has(dump, "TRIAL_PAIR_CHECK node=1 passed=1") && has(dump, "END trial "));
    // Node 2's reads name their node; node 1's are only its pair check.
    for (const char* tag : {"\nTRIAL_CHECK passed=1 ", "\nTRIAL_LAST passed=1 "}) {
        const size_t at = dump.find(tag);
        CHECK(at != std::string::npos);
        const std::string line = dump.substr(at + 1, dump.find('\n', at + 1) - at - 1);
        CHECK(line.size() > 7 && line.compare(line.size() - 7, 7, " node=2") == 0);
    }
    CHECK(!has(dump, "TRIAL_FIRST"));
    CHECK(has(m.key('r'), "TRIAL record released") && !r->route.record());
    wholeLines(r->uart.output);
}
// HM3's order (2026-11-16 bench, image b7033c12): a group HALT during both moves, its result released, then a
// group quick stop 2.3 s later. The quick stop is sequenced on each HALT's own last cycle (AxisSession picks the
// freshest report, 2026-11-17), never the unconfirmed 000B branch, and both checked stops leave no move fence.
void testGroupQuickStopAfterGroupHalt() {
    scenario = "group-quick-after-halt";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    for (auto& drive : r->driver.drives) {
        drive.statusBits = true;
        drive.travelReads = 100000;
    }
    uint32_t trial = 0;
    enabled(*r, trial, 1);
    enabled(*r, trial, 2);
    Image m(*r);
    unsigned request = 0;
    CHECK(has(m.console("@" + std::to_string(++request) + " host 0", "\"id\":1,"), "\"ok\":true"));
    ArmSpec spec;
    spec.rel = 0;
    spec.sp = r->driver.drives[0].position;
    CHECK(has(m.trial(pairMove(trial, spec, r->driver.drives[1].position)), "TRIAL admitted route=arm-move-pair"));
    for (unsigned i = 0; i < 5000 && !has(r->notices, "CONSOLE "); ++i)
        m.turn();
    CHECK(has(r->notices, "CONSOLE armed pair nodes=1,2"));
    const char* lines[] = {"useaddr 1", "accel 1000", "decel 1000", "move absolute 800 steps native 30 configured deadline 10000",
                           "useaddr 2", "accel 1000", "decel 1000", "move absolute 1600 steps native 30 configured deadline 10000"};
    for (const char* text : lines) {
        const std::string tag = "\"id\":" + std::to_string(++request) + ",";
        CHECK(has(m.console("@" + std::to_string(request) + " " + text, tag, 400), "\"ok\":true"));
    }
    CHECK(r->one.moveActive() && r->two.moveActive());
    // As on the bench (3 s in): both moves have a complete observation cycle before the group HALT.
    for (unsigned i = 0; i < 5000 && (r->one.moveAction().observations < 1 || r->two.moveAction().observations < 1); ++i)
        m.turn();
    CHECK(r->one.moveAction().observations >= 1 && r->two.moveAction().observations >= 1);
    std::string tag = "\"id\":" + std::to_string(++request) + ",";
    CHECK(has(m.console("@" + std::to_string(request) + " stop all normal", tag, 400), "\"axis_count\":2"));
    m.turns(2000);
    CHECK(!r->one.moveActive() && !r->two.moveActive());
    CHECK(r->one.stopAction(L::StopKind::HALT).state == M::ActionState::SUCCEEDED &&
          r->two.stopAction(L::StopKind::HALT).state == M::ActionState::SUCCEEDED);
    CHECK(!r->one.moveFenced() && !r->two.moveFenced()); // Checked stops leave no fence.
    const unsigned long groupHalt = operations(r->uart.output).back();
    tag = "\"id\":" + std::to_string(++request) + ",";
    CHECK(has(m.console("@" + std::to_string(request) + " release " + std::to_string(groupHalt), tag, 400),
              "\"ok\":true"));
    // With the optional age guard off a later quick stop still uses the acknowledged HALT cycle.
    const uint64_t haltLast = std::max(r->one.stopAction(L::StopKind::HALT).read.servicedUs,
                                       r->two.stopAction(L::StopKind::HALT).read.servicedUs);
    while (r->uart.now <= haltLast + 5000000)
        m.turn();
    const size_t first = r->driver.requests.size(), mark = r->uart.output.size();
    tag = "\"id\":" + std::to_string(++request) + ",";
    CHECK(has(m.console("@" + std::to_string(request) + " stop all fast", tag, 400), "\"axis_count\":2"));
    m.turns(3000);
    const std::string group = r->uart.output.substr(mark);
    CHECK(count(group, "\"type\":\"group_stop_axis\"") == 2 && !has(group, "STOP_SENT_UNCONFIRMED"));
    for (unsigned node = 1; node <= 2; ++node) {
        E::AxisSession& s = node == 1 ? r->one : r->two;
        CHECK(s.stopAction(L::StopKind::QUICK_STOP).predecessorWord == 0x010f &&
              s.bestEffort().outcome == M::ActionOutcome::NONE);
        unsigned quick = 0;
        for (size_t i = first; i < r->driver.requests.size(); ++i)
            quick += r->driver.requests[i].id == 0x600 + node && !std::memcmp(r->driver.requests[i].data, QUICK_WORD, 8);
        CHECK(quick == 1);
    }
    wholeLines(r->uart.output);
}
// The pair's own refusals: grammar, the other node's readiness, and a retained operation on either axis,
// which leaves both axes as they were. Nothing is sent for any of them.
void testPairRefusals() {
    scenario = "pair-refusals";
    uint32_t trial = 0;
    ArmSpec spec;
    spec.rel = 0;
    E::RoutePlan p;
    std::string line = pairMove(trial, spec, 7);
    CHECK(E::parseRouteCommand(line.data(), line.size(), p) && p.kind == E::RouteKind::ARM_MOVE_PAIR && p.node == 1 &&
          p.pairStartPosition == 7 && p.relativeBase == 0 && E::isArming(p.kind) && E::isArmingPair(p.kind));
    CHECK(std::strcmp(E::routeName(E::RouteKind::ARM_MOVE_PAIR), "arm-move-pair") == 0 &&
          std::strcmp(E::routeName(E::RouteKind::ARM_VELOCITY_PAIR), "arm-velocity-pair") == 0);
    ArmSpec relative;
    for (const std::string& bad : {pairMove(trial, relative, 7), pairMove(trial, spec, 7) + ",1",
                                   arm(1, trial, spec).replace(0, 1, "a")}) {
        E::RoutePlan untouched;
        CHECK(!E::parseRouteCommand(bad.data(), bad.size(), untouched) && untouched.kind == E::RouteKind::NONE);
    }
    std::string velocity = velocityArming(trial);
    velocity[0] = 'e';
    CHECK(E::parseRouteCommand(velocity.data(), velocity.size(), p) && p.kind == E::RouteKind::ARM_VELOCITY_PAIR);
    CHECK(!E::parseRouteCommand((velocity + ",1").data(), velocity.size() + 2, p));
    // Node 2 not enabled: the pair is refused before any read.
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    for (auto& drive : r->driver.drives)
        drive.statusBits = true;
    enabled(*r, trial, 1);
    size_t first = r->driver.requests.size();
    const char* refusal = r->start(pairMove(trial, spec, 0));
    CHECK(refusal && (std::strcmp(refusal, "pair-eligibility") == 0 || std::strcmp(refusal, "pair-control") == 0));
    CHECK(r->driver.requests.size() == first && !r->route.record());
    // A retained console move result on node 1 refuses both: node 2 stays unarmed. main.cpp would refuse the
    // T line itself (testSingleArmingGuard); the rig starts the route directly, as testRefusedArming does, so
    // that the console meets the pair.
    enabled(*r, trial, 2);
    CHECK(has(r->command("@1 host 0", 100), "\"ok\":true"));
    armed(*r, trial);
    CHECK(has(r->command("@2 accel 1000", 100), "\"ok\":true") && has(r->command("@3 decel 1000", 100), "\"ok\":true"));
    CHECK(has(r->command("@4 move relative 16 steps native 1 configured deadline 10000", 8000), "\"type\":\"terminal\",\"id\":4"));
    CHECK(r->console.holds());
    r->release();
    const uint32_t before = r->axis1.armedTrial;
    r->notices.clear();
    spec.sp = r->driver.drives[0].position;
    CHECK(r->run(pairMove(trial, spec, r->driver.drives[1].position)).failure == E::RouteFailure::NONE);
    r->turns(2);
    CHECK(has(r->notices, ("CONSOLE arm refused node=1 trial=" + std::to_string(trial) +
                           " reason=console_axis_operation_retained; pair: this trial armed neither node")
                              .c_str()));
    CHECK(r->axis1.armedTrial == before && r->axis2.armedTrial == 0);
    first = r->driver.requests.size();
    CHECK(has(r->command("@6 useaddr 2", 50), "\"ok\":true"));
    CHECK(has(r->command("@7 move absolute 16 steps native 1 configured deadline 10000", 100), "\"ok\":false"));
    CHECK(r->downloadsFrom(first) == 0);
    wholeLines(r->uart.output);
}
// Te: both axes' velocity armings in one record, then two finite console velocity runs, each stopping at its
// own due time. Paired preparation claims nothing about simultaneity: each run is admitted on its own line.
void testPairedVelocity() {
    scenario = "pair-velocity";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    velocityRig(*r, trial);
    Drive& other = r->driver.drives[1];
    other.monitor = 0x0011;
    other.status = 0x8050;
    other.mode = 3;
    other.releaseWords = other.spins = true;
    CHECK(r->run("A2," + id(trial)).failure == E::RouteFailure::NONE);
    r->release();
    r->heartbeat(2);
    Image m(*r);
    r->uart.rate = 11;
    unsigned request = 10;
    std::string line = velocityArming(trial);
    line[0] = 'e';
    const size_t requests = r->driver.requests.size();
    CHECK(has(m.trial(line), "TRIAL admitted route=arm-velocity-pair node=1"));
    for (unsigned i = 0; i < 5000 && !has(r->notices, "CONSOLE "); ++i)
        m.turn();
    CHECK(has(r->notices, "CONSOLE armed pair nodes=1,2") && r->downloadsFrom(requests) == 0);
    CHECK(r->driver.requests.size() - requests == 40); // Identity, DRIVER and a full read on each participant.
    for (unsigned node = 1; node <= 2; ++node) {
        std::string tag = "\"id\":" + std::to_string(++request) + ",";
        CHECK(has(m.console("@" + std::to_string(request) + " useaddr " + std::to_string(node), tag, 400), "\"ok\":true"));
        tag = "\"id\":" + std::to_string(++request) + ",";
        CHECK(has(m.console("@" + std::to_string(request) + " velocity 6 rpm native 12000 configured normal", tag, 400),
                  "\"result\":\"accepted\"") &&
              m.lastTurns < 100);
    }
    CHECK(r->one.velocityActive() && r->two.velocityActive());
    for (unsigned i = 0; i < 30000 && (r->one.velocityActive() || r->two.velocityActive() || r->one.stopActive() ||
                                       r->two.stopActive());
         ++i)
        m.turn();
    m.turns(200);
    CHECK(!r->one.velocityNeedsStop() && !r->two.velocityNeedsStop());
    CHECK(r->driver.drives[0].velocity == 0 && r->driver.drives[1].velocity == 0);
    releaseAll(m, request);
    CHECK(!has(m.key('d'), "DUMP"));
    for (unsigned i = 0; i < 60000 && m.dumping; ++i)
        m.turn();
    m.turns(100); // The ring's last queued lines, at the UART's rate.
    CHECK(has(r->uart.output, "TRIAL_PLAN route=arm-velocity-pair node=1 pair=2"));
    CHECK(has(m.key('r'), "TRIAL record released"));
    wholeLines(r->uart.output);
}
} // namespace

// Fix round c, item 2: the console's one commissioning helper attaches over an armed node's session and
// target, once until detached, so that its persistence commands reach their own prerequisite reads; nothing
// is sent.
void testCommissioningAttachment() {
    scenario = "commissioning attachment";
    std::unique_ptr<Rig> r(new Rig);
    std::unique_ptr<E::ProbeCommissioning> c(
        new E::ProbeCommissioning(r->firmware.owner(), r->services, r->one, r->axis1.target));
    const size_t sent = r->driver.requests.size();
    CHECK(!r->console.attachCommissioning(0, *c) && !r->console.attachCommissioning(3, *c));
    CHECK(r->console.attachCommissioning(1, *c));
    CHECK(!r->console.attachCommissioning(1, *c) && !r->console.attachCommissioning(2, *c)); // Once.
    CHECK(r->console.commissioningNode() == 1 && r->console.commissioningSlot() == 0);
    // Holding nothing, it detaches; then it may attach again.
    CHECK(!r->console.commissioningHeld() && r->console.detachCommissioning() && r->console.detachCommissioning());
    CHECK(r->console.commissioningNode() == 0 && r->console.commissioningSlot() == E::BENCH_ROUTE_SLOTS);
    CHECK(r->console.attachCommissioning(1, *c) && r->console.detachCommissioning());
    CHECK(r->driver.requests.size() == sent);
    // Without a helper (no placement, as before `o` set one), the console's persistence is refused at once with
    // its reason and nothing is transmitted; arming and motion do not depend on it.
    std::unique_ptr<Rig> bare(new Rig);
    bare->open();
    const size_t before = bare->driver.requests.size();
    const std::string reply = bare->command("@1 persistence save parameters");
    CHECK(reply.find("\"ok\":false") != std::string::npos &&
          reply.find("exact_externally_reviewed_plan_prerequisites_and_handoff_guard_required") != std::string::npos &&
          reply.find("\"type\":\"terminal\"") == std::string::npos);
    CHECK(bare->driver.requests.size() == before);
}
// A bump heap that records each request.
struct RecordingHeap {
    std::vector<unsigned char> pool = std::vector<unsigned char>(1u << 18);
    size_t used = 0;
    std::vector<size_t> sizes;
    unsigned releases = 0;
    E::BenchAllocator allocator() {
        E::BenchAllocator result;
        result.context = this;
        result.allocate = [](void* context, size_t alignment, size_t size) -> void* {
            RecordingHeap& h = *static_cast<RecordingHeap*>(context);
            h.sizes.push_back(size);
            const uintptr_t base = reinterpret_cast<uintptr_t>(h.pool.data());
            const uintptr_t start = (base + h.used + alignment - 1) & ~uintptr_t(alignment - 1);
            if (start + size > base + h.pool.size())
                return nullptr;
            h.used = start + size - base;
            return reinterpret_cast<void*>(start);
        };
        result.release = [](void* context, void*) { ++static_cast<RecordingHeap*>(context)->releases; };
        return result;
    }
};
// main.cpp's record arena as the commissioning helper's placement: refused while a bench record holds it.
struct CommissioningArena {
    enum { KIND = 9, OTHER = 7 };
    struct Other {
        char bytes[16] = {};
    };
    alignas(E::ProbeCommissioning) unsigned char memory[sizeof(E::ProbeCommissioning)];
    E::BenchArena arena;
    Rig* rig = nullptr;
    bool recordHeld = false;
    unsigned calls = 0;
    explicit CommissioningArena(Rig& r) : rig(&r) { arena.adopt(memory, sizeof memory); }
    E::BenchConsole::CommissioningPlacement placement() {
        E::BenchConsole::CommissioningPlacement value;
        value.context = this;
        value.place = [](void* context, const E::AxisSession& session, L::ReadTarget& target) -> E::ProbeCommissioning* {
            CommissioningArena& a = *static_cast<CommissioningArena*>(context);
            ++a.calls;
            E::AxisSession* own = &session == &a.rig->one ? &a.rig->one : &session == &a.rig->two ? &a.rig->two : nullptr;
            if (!own || a.recordHeld || !a.arena.clear(true))
                return nullptr;
            return a.arena.acquire<E::ProbeCommissioning>(KIND, true, a.rig->firmware.owner(), a.rig->services,
                                                          *own, target);
        };
        return value;
    }
};
// 2026-12-10 (A2 on image K): the commissioning helper was a heap block placed after every controlled node had
// armed, and after `o` and two armings no block was left, so `rpdo send` was refused by the console's guard. It
// now lives in the record arena and the first commissioning line places it over the selected axis: after one
// arming and the record's release, `rpdo send 4 000B` reaches the helper's own refusal (no RPDO4 setting) and
// sends nothing. A held arena refuses the line first; a helper that holds work keeps the arena and its node.
void testCommissioningPlacement() {
    scenario = "commissioning placement";
    std::unique_ptr<Rig> r(new Rig);
    std::unique_ptr<CommissioningArena> a(new CommissioningArena(*r));
    uint32_t trial = 0;
    velocityRig(*r, trial);
    CHECK(r->run(velocityArming(trial)).failure == E::RouteFailure::NONE); // TB1.
    r->turns(2);
    CHECK(has(r->notices, "route=arm-velocity"));
    r->release(); // `r`
    r->console.setCommissioningPlacement(a->placement());
    CHECK(has(r->command("@2 useaddr 1", 20), "\"ok\":true"));
    const size_t sent = r->driver.requests.size();
    // A bench record holds the arena: refused before the console sees the line; nothing placed.
    a->recordHeld = true;
    std::string reply = r->command("@3 rpdo send 4 000B", 20);
    CHECK(has(reply, "\"id\":3,\"command\":\"rpdo\",\"ok\":false") &&
          has(reply, "commissioning_needs_record_arena_release_bench_record"));
    CHECK(a->calls == 1 && a->arena.kind() == 0 && r->console.commissioningNode() == 0);
    // Released: the same line places the helper over node 1 and reaches its own refusal.
    a->recordHeld = false;
    reply = r->command("@4 rpdo send 4 000B", 20);
    if (!has(reply, "a held RPDO setting of that number confirmed by readback is required"))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"id\":4,\"command\":\"rpdo\",\"ok\":false") &&
          has(reply, "a held RPDO setting of that number confirmed by readback is required"));
    CHECK(a->calls == 2 && a->arena.kind() == CommissioningArena::KIND);
    CHECK(r->console.commissioningNode() == 1 && r->console.commissioningSlot() == 0);
    CHECK(!r->console.commissioningHeld() && !r->console.holds());
    // The same node reuses it; node 2 has no arming, so no helper is placed over it and the console refuses.
    r->command("@5 rpdo send 4 000B", 20);
    CHECK(a->calls == 2);
    CHECK(has(r->command("@6 useaddr 2", 20), "\"ok\":true"));
    reply = r->command("@7 rpdo send 4 000B", 20);
    CHECK(has(reply, "exact_externally_reviewed_plan_prerequisites_and_handoff_guard_required") && a->calls == 2);
    CHECK(r->console.commissioningNode() == 1);
    CHECK(r->driver.requests.size() == sent);
    // 2026-12-10 (B4/B12, .build/c1210/runbook.md): a released `node-setting set` pinned the helper, and with it
    // the arena, for the rest of the boot through its recorded 2203 baseline. Detaching now keeps the baseline in
    // the console per node; the next helper placed for that node adopts it, so a restore still finds it after the
    // arena held another record. No other node's helper is offered it.
    Drive& d = r->driver.drives[0];
    d.storeObjects = true;
    CHECK(has(r->command("@20 useaddr 1", 20), "\"ok\":true"));
    size_t first = r->driver.requests.size();
    reply = r->command("@21 node-setting set 5 released-state dip=1:0 route-back=2 30000", 3000);
    if (!has(reply, "\"outcome\":\"NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN\""))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"outcome\":\"NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN\"") &&
          has(reply, "\"restore\":false,\"dip_state\":0,\"node\":5,\"baseline_raw\":0"));
    CHECK(d.storedObject(0x2203, 0) && d.storedObject(0x2203, 0)->raw == 5);
    CHECK(r->console.commissioningHeld()); // The result is retained.
    size_t at = reply.find("\"operation_id\":");
    CHECK(at != std::string::npos);
    std::string setting = reply.substr(at + 15, reply.find_first_of(",}", at) - at - 15);
    CHECK(has(r->command("@22 release " + setting, 20), "\"ok\":true") && !r->console.holds());
    // Released: the baseline no longer counts, so main.cpp's arena may take the helper back.
    CHECK(!r->console.commissioningHeld() && r->console.detachCommissioning() && r->console.commissioningNode() == 0);
    const L::NodeSettingBaseline* kept = r->console.keptBaseline(1);
    CHECK(kept && kept->known && kept->raw == 0 && kept->requestedNode == 5 && !r->console.keptBaseline(2));
    // A replacement in the same slot at the same address has no right to the previous drive's baseline.
    {
        CommissioningArena replacement(*r);
        L::ReadTarget target = r->axis1.target;
        ++target.channel.binding.bindingGeneration;
        auto* helper = replacement.arena.acquire<E::ProbeCommissioning>(
            CommissioningArena::KIND, true, r->firmware.owner(), r->services, r->one, target);
        CHECK(helper && r->console.attachCommissioning(1, *helper));
        CHECK(!helper->recordedNodeBaseline().known && r->console.detachCommissioning());
        CHECK(r->console.keptBaseline(1) && r->console.keptBaseline(1)->raw == 0);
    }
    CHECK(a->arena.acquire<CommissioningArena::Other>(CommissioningArena::OTHER, true) &&
          a->arena.kind() == CommissioningArena::OTHER);
    // Node 2's helper (placed directly, as main.cpp's callback would) never receives node 1's baseline.
    {
        CommissioningArena other(*r);
        L::ReadTarget target = r->axis2.target;
        E::ProbeCommissioning* helper = other.arena.acquire<E::ProbeCommissioning>(
            CommissioningArena::KIND, true, r->firmware.owner(), r->services, r->two, target);
        CHECK(helper && r->console.attachCommissioning(2, *helper));
        CHECK(!helper->recordedNodeBaseline().known && r->console.commissioningNode() == 2);
        CHECK(r->console.detachCommissioning() && !r->console.keptBaseline(2) && r->console.keptBaseline(1));
    }
    // The restore on node 1 places a new helper over the other record, adopts the kept baseline and writes it.
    reply = r->command("@23 node-setting restore 0 released-state dip=1:0 route-back=2 30000", 3000);
    if (!has(reply, "\"outcome\":\"NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN\""))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"outcome\":\"NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN\"") &&
          has(reply, "\"restore\":true,\"dip_state\":0,\"node\":0,\"baseline_raw\":5"));
    CHECK(a->calls == 3 && a->arena.kind() == CommissioningArena::KIND && r->console.commissioningNode() == 1);
    CHECK(d.storedObject(0x2203, 0)->raw == 0);
    unsigned writes = 0;
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        writes += (r->driver.requests[i].data[0] & 0xe0) == 0x20 && r->driver.requests[i].data[1] == 0x03 &&
                  r->driver.requests[i].data[2] == 0x22;
    CHECK(writes == 2); // The setting and the restore, each once.
    at = reply.find("\"operation_id\":");
    CHECK(at != std::string::npos);
    setting = reply.substr(at + 15, reply.find_first_of(",}", at) - at - 15);
    CHECK(has(r->command("@24 release " + setting, 20), "\"ok\":true"));
    CHECK(!r->console.commissioningHeld() && r->console.keptBaseline(1)->raw == 0);
    // A save holds the helper from its start until its result is released: it cannot be detached meanwhile,
    // so main.cpp's arena refuses every other record (reason commissioning).
    CHECK(has(r->command("@8 useaddr 1", 20), "\"ok\":true"));
    reply = r->command("@9 persistence save parameters", 2000);
    if (!has(reply, "\"result\":\"accepted\""))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"result\":\"accepted\"") && has(reply, "\"type\":\"terminal\""));
    CHECK(r->console.commissioningHeld() && !r->console.detachCommissioning() && r->console.commissioningNode() == 1);
    E::BenchHolds soakHolds;
    soakHolds.controller = true;
    soakHolds.console = r->console.holds();
    const auto heldFrames = r->driver.requests.size();
    CHECK(std::strcmp(E::soakLineRefusal(soakHolds, r->console.commissioningHeld()), "commissioning") == 0);
    CHECK(r->driver.requests.size() == heldFrames && r->console.commissioningNode() == 1);
    const size_t operation = reply.find("\"operation_id\":");
    CHECK(operation != std::string::npos);
    const std::string id = reply.substr(operation + 15, reply.find_first_of(",}", operation) - operation - 15);
    CHECK(has(r->command("@10 release " + id, 20), "\"ok\":true") && !r->console.holds());
    CHECK(!r->console.commissioningHeld() && r->console.detachCommissioning() && r->console.commissioningNode() == 0);
    // 2026-12-11: the helper's stored restore (@23) retired node 1's baseline, through the later save: detaching
    // it removed the kept entry.
    CHECK(!r->console.keptBaseline(1));
    // Detached and idle, the arena takes another record, and the next commissioning line builds a new helper.
    CHECK(a->arena.acquire<CommissioningArena::Other>(CommissioningArena::OTHER, true) &&
          a->arena.kind() == CommissioningArena::OTHER);
    reply = r->command("@11 rpdo send 4 000B", 20);
    CHECK(has(reply, "a held RPDO setting of that number confirmed by readback is required"));
    CHECK(a->calls == 4 && a->arena.kind() == CommissioningArena::KIND && r->console.commissioningNode() == 1);
    wholeLines(r->uart.output);
}
// main.cpp's command executor (espCanAttach): the console's lines pass through CanRuntimeMotion's lanes.
struct RuntimeLanes {
    E::CanRuntimeDetail::IngressState ingress;
    E::HeadlessJob job;
    E::CanRuntimeMotion runtime;
    E::NodeSupervisorSlot rows[E::CAN_RUNTIME_AXES];
    E::SupervisorEvent trace[8];
    E::NodeSupervisor supervisor;
    E::SupervisorRepairSlot repairs[E::CAN_RUNTIME_AXES];
    E::SupervisedTransfer transfers[E::CAN_RUNTIME_AXES];
    E::SupervisorRecovery recovery;
    explicit RuntimeLanes(Rig& r, bool repair = false)
        : job(ingress), runtime(r.live->console(), r.firmware.owner(), ingress, job),
          supervisor(r.firmware.owner(), r.services, rows, E::CAN_RUNTIME_AXES, trace, 8),
          recovery(r.firmware.owner(), ingress, repairs, E::CAN_RUNTIME_AXES) {
        CHECK(E::canRuntimeConfigure(ingress, E::CanRuntimeHooks()));
        if (repair) {
            supervisor.attachInventory(&r.firmware.nodes());
            runtime.attachRepair(supervisor, recovery, transfers, r.services, &r.firmware,
                                 [](void* p) { return static_cast<E::FirmwareProbe*>(p)->recoverableInstall(); });
        }
        r.live->attachRuntimeMotion(runtime);
        r.runtimeContext = this;
        r.runtime = [](void* context, uint64_t now) {
            RuntimeLanes& lanes = *static_cast<RuntimeLanes*>(context);
            CHECK(E::canRuntimeService(lanes.ingress, lanes.runtime.executor(), now));
        };
    }
};
// 2026-12-10 (image L, .build/c1210/252..260): after `useaddr 1` and a held RPDO setting on node 1, `nmt start
// addressed` and `read state` were refused runtime_axis_lane_unavailable. The setting's readback moved the owner's
// channel, and with it each runtime lane, to the next configuration epoch, while the console selection stayed on
// the old one, so no lane matched it. The console now moves the selection with the helper's own epoch step, as
// ProbeMotion does with its own, and every line on the selected node finds node 1's lane again.
void testRuntimeLanesAfterRpdoSetting() {
    scenario = "runtime lanes after rpdo setting";
    std::unique_ptr<Rig> r(new Rig);
    std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r));
    std::unique_ptr<CommissioningArena> a(new CommissioningArena(*r));
    uint32_t trial = 0;
    velocityRig(*r, trial);
    CHECK(r->run(velocityArming(trial)).failure == E::RouteFailure::NONE); // TB1.
    r->turns(2);
    CHECK(has(r->notices, "route=arm-velocity"));
    r->release(); // `T!r1,...`
    r->console.setCommissioningPlacement(a->placement());
    Drive& d = r->driver.drives[0];
    d.storeObjects = true;
    r->driver.rpdoId = 0x501;
    r->driver.nmtEnabled = true; // Node 1's heartbeat, Pre-operational, once a second.
    r->driver.nmtState = 0x7f;
    r->heartbeat(1);
    CHECK(has(r->command("@1 useaddr 1", 20), "\"ok\":true"));
    const M::Binding before = r->firmware.app().selected()->channel.binding;
    std::string reply = r->command("@3 rpdo configure 4 cobid=0x501 event=1000 fixture=1 firmware=1 procedure=1 "
                                   "authorization=1 8000", 3000);
    if (!has(reply, "\"outcome\":\"RPDO_READBACK_MATCHED\""))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"outcome\":\"RPDO_READBACK_MATCHED\""));
    CHECK(d.storedObject(0x1403, 1) && d.storedObject(0x1403, 1)->raw == 0x501);
    CHECK(r->console.commissioningHeld() && r->console.holds());
    // The selection followed the setting's epoch step and nothing else.
    const M::Binding& after = r->firmware.app().selected()->channel.binding;
    CHECK(after.configurationGeneration == before.configurationGeneration + 1 &&
          M::sameBinding(after, r->services.channel(0)->binding));
    // NMT start on node 1 only: admitted, and its one frame leaves.
    size_t first = r->driver.requests.size();
    reply = r->command("@4 nmt start addressed 2000", 200);
    if (!has(reply, "\"id\":4,\"command\":\"nmt\",\"ok\":true"))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"id\":4,\"command\":\"nmt\",\"ok\":true") && !has(reply, "runtime_axis_lane_unavailable"));
    // The campaign needs the transmitted terminal plus a later, independently
    // observed state. The local terminal retains transmissionPossible.
    CHECK(has(reply, "\"outcome\":\"TRANSMITTED\",\"uncertain\":true"));
    unsigned starts = 0;
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        starts += r->driver.requests[i].id == 0 && r->driver.requests[i].data[0] == 1 &&
                  r->driver.requests[i].data[1] == 1;
    CHECK(starts == 1);
    reply = r->command("@10 read state", 600);
    if (!has(reply, "\"outcome\":\"SUCCESS\""))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"id\":10,\"command\":\"read\",\"ok\":true") && has(reply, "\"outcome\":\"SUCCESS\""));
    // A send needs the application's one read context free: release the read, as the bench does.
    const size_t operation = reply.find("\"operation_id\":");
    CHECK(operation != std::string::npos);
    const std::string read = reply.substr(operation + 15, reply.find_first_of(",}", operation) - operation - 15);
    CHECK(has(r->command("@12 release " + read, 20), "\"ok\":true"));
    CHECK(r->console.commissioningHeld()); // The setting is still held.
    // The held setting's one frame, from the console.
    first = r->driver.requests.size();
    reply = r->command("@11 rpdo send 4 000B 2000", 200);
    if (!has(reply, "LOCAL_TX_NOT_DRIVE_ACCEPTANCE"))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"outcome\":\"LOCAL_TX_NOT_DRIVE_ACCEPTANCE\""));
    // Bench run 313: the accepted reply was dropped, so the runner never reached the terminal.
    CHECK(has(reply, "\"type\":\"reply\",\"id\":11,\"command\":\"rpdo\",\"ok\":true,\"status\":\"OK\","
                     "\"result\":\"accepted\""));
    unsigned frames = 0;
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        if (r->driver.requests[i].id == 0x501) {
            CHECK(r->driver.requests[i].data[0] == 0x0b && r->driver.requests[i].data[1] == 0);
            ++frames;
        }
    CHECK(frames == 1);
    wholeLines(r->uart.output);
}
// S25 (2026-12-16): main.cpp places the console's helper in its record arena, so every placement is a new object,
// and before the fix each new helper started its RPDO collision check with an empty list. The list is now
// main.cpp's, per interface: after RPDO4 took 0x260 on node 1, its result was released and the arena held another
// record, the next helper placed for node 1 refuses `rpdo configure 3 cobid=0x260` "already in use" before any
// request. 0x260 is no EDS default, so only the list can refuse it before the live reads.
void testRpdoIdentifiersOutliveHelper() {
    scenario = "rpdo identifiers outlive helper";
    std::unique_ptr<Rig> r(new Rig);
    std::unique_ptr<CommissioningArena> a(new CommissioningArena(*r));
    uint32_t trial = 0;
    velocityRig(*r, trial);
    CHECK(r->run(velocityArming(trial)).failure == E::RouteFailure::NONE); // TB1.
    r->turns(2);
    CHECK(has(r->notices, "route=arm-velocity"));
    r->release(); // `r`
    r->console.setCommissioningPlacement(a->placement());
    Drive& d = r->driver.drives[0];
    d.storeObjects = true;
    r->driver.nmtEnabled = true; // Node 1's heartbeat, Pre-operational, once a second.
    r->driver.nmtState = 0x7f;
    r->heartbeat(1);
    CHECK(has(r->command("@1 useaddr 1", 20), "\"ok\":true"));
    const char* tail = " event=1000 fixture=1 firmware=1 procedure=1 authorization=1 8000";
    std::string reply = r->command(std::string("@2 rpdo configure 4 cobid=0x260") + tail, 3000);
    if (!has(reply, "\"outcome\":\"RPDO_READBACK_MATCHED\""))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"outcome\":\"RPDO_READBACK_MATCHED\""));
    CHECK(d.storedObject(0x1403, 1) && d.storedObject(0x1403, 1)->raw == 0x260);
    size_t at = reply.find("\"operation_id\":");
    CHECK(at != std::string::npos);
    std::string setting = reply.substr(at + 15, reply.find_first_of(",}", at) - at - 15);
    CHECK(has(r->command("@3 release " + setting, 20), "\"ok\":true") && !r->console.holds());
    const E::KeptPdoIdentifiers& kept = r->pdoIdentifiers;
    CHECK(kept.count == 1 && kept.entries[0].node == 1 && kept.entries[0].number == 4 &&
          !kept.entries[0].transmit && kept.entries[0].cobId == 0x260);
    // The helper detaches, the arena takes another record and the helper object is gone.
    CHECK(!r->console.commissioningHeld() && r->console.detachCommissioning() && r->console.commissioningNode() == 0);
    CHECK(a->arena.acquire<CommissioningArena::Other>(CommissioningArena::OTHER, true) &&
          a->arena.kind() == CommissioningArena::OTHER);
    const size_t sent = r->driver.requests.size();
    reply = r->command(std::string("@4 rpdo configure 3 cobid=0x260") + tail, 200);
    if (!has(reply, "already in use"))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"id\":4,\"command\":\"rpdo\",\"ok\":false") && has(reply, "already in use"));
    CHECK(!has(reply, "\"type\":\"terminal\""));
    CHECK(a->calls == 2 && a->arena.kind() == CommissioningArena::KIND && r->console.commissioningNode() == 1);
    CHECK(r->driver.requests.size() == sent && !d.storedObject(0x1402, 1));
    // The new helper still lets RPDO4 take its own identifier again: eight live reads, then the setting.
    reply = r->command(std::string("@5 rpdo configure 4 cobid=0x260") + tail, 3000);
    if (!has(reply, "\"outcome\":\"RPDO_READBACK_MATCHED\""))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"outcome\":\"RPDO_READBACK_MATCHED\"") && r->driver.requests.size() > sent);
    CHECK(kept.count == 1 && kept.entries[0].cobId == 0x260 && kept.entries[0].number == 4);
    wholeLines(r->uart.output);
}
// Image R soak (2026-12-11, .build/c1210/soak4h-imgR c001/0035-cA-n1): the bench's TPDO1 preparation (`J2,1`)
// selected node 2 and then moved node 2's channel to the next configuration epoch, which no selection follows.
// With node 1 armed, `host 0` carried that stale node 2 binding, matched no lane, fell to lane 0 and was refused
// there "command binding or lifecycle changed before dispatch"; `host 1` passed only while lane 0 held no armed
// motion. `host` and `useaddr` replace the selection, so they address the node they name, never the one before.
void testHostAfterStaleSelection() {
    scenario = "host after stale selection";
    std::unique_ptr<Rig> r(new Rig);
    std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r));
    r->open();
    r->driver.drives[0].statusBits = true;
    uint32_t trial = 0;
    enabled(*r, trial);
    CHECK(has(r->command("@1 host 0", 100), "\"ok\":true"));
    armed(*r, trial);
    CHECK(r->console.armedNode() == 1);
    // The PDO experiment's step (owner.advanceConfiguration) on node 2 while node 2 is selected.
    const auto stale = [&r]() {
        r->heartbeat(2); // Node 2 eligible for ordinary SDO, as the experiment requires.
        const M::Binding previous = r->services.channel(1)->binding;
        M::Binding next = previous;
        ++next.configurationGeneration;
        CHECK(r->services.advanceConfiguration(1, previous, next, r->uart.now));
        r->turns(2);
        CHECK(!M::sameBinding(r->firmware.app().selected()->channel.binding, r->services.channel(1)->binding));
    };
    CHECK(has(r->command("@2 host 1", 100), "\"ok\":true"));
    stale();
    std::string reply = r->command("@3 host 0", 100);
    if (!has(reply, "\"id\":3,\"command\":\"host\",\"ok\":true"))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"id\":3,\"command\":\"host\",\"ok\":true"));
    CHECK(M::sameBinding(r->firmware.app().selected()->channel.binding, r->services.channel(0)->binding));
    CHECK(has(r->command("@4 host 1", 100), "\"id\":4,\"command\":\"host\",\"ok\":true"));
    CHECK(M::sameBinding(r->firmware.app().selected()->channel.binding, r->services.channel(1)->binding));
    stale();
    CHECK(has(r->command("@5 useaddr 1", 100), "\"id\":5,\"command\":\"useaddr\",\"ok\":true"));
    CHECK(M::sameBinding(r->firmware.app().selected()->channel.binding, r->services.channel(0)->binding));
    CHECK(has(r->command("@6 useaddr 2", 100), "\"id\":6,\"command\":\"useaddr\",\"ok\":true"));
    CHECK(M::sameBinding(r->firmware.app().selected()->channel.binding, r->services.channel(1)->binding));
    CHECK(r->console.armedNode() == 1); // Selecting is local: node 1's arming is untouched.
    wholeLines(r->uart.output);
}
// S29 and S40 (2026-12-10): after the console phase the same boot can run the soak and the PDO experiment.
// Once every console result is released, the arming record released and the route sessions closed (`x`), the
// owner holds no SDO, reservation or NMT work and the application holds no read, which are the soak's and the
// PDO experiment's own BUSY conditions, and a new owner sequence on node 1 is admitted.
void testConsolePhaseLeavesOwnerIdle() {
    scenario = "console phase leaves owner idle";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    velocityRig(*r, trial);
    CHECK(r->run(velocityArming(trial)).failure == E::RouteFailure::NONE);
    r->turns(2);
    E::BenchHolds holds;
    holds.controller = true;
    holds.trial = r->route.record();
    const auto heldFrames = r->driver.requests.size();
    CHECK(holds.trial && std::strcmp(E::soakLineRefusal(holds, false), "state") == 0);
    CHECK(r->driver.requests.size() == heldFrames && r->route.record() == holds.trial);
    r->release();
    holds.trial = nullptr;
    const std::string identity = r->command("@2 read identity", 600);
    CHECK(has(identity, "\"outcome\":\"SUCCESS\""));
    const size_t operation = identity.find("\"operation_id\":");
    CHECK(operation != std::string::npos);
    const std::string id = identity.substr(operation + 15, identity.find_first_of(",}", operation) - operation - 15);
    // While the read is retained the console holds: main.cpp refuses S, J and x with reason console.
    CHECK(r->console.holds());
    holds.console = r->console.holds();
    const auto unreadFrames = r->driver.requests.size();
    CHECK(std::strcmp(E::soakLineRefusal(holds, false), "console") == 0);
    CHECK(r->driver.requests.size() == unreadFrames);
    CHECK(has(r->command("@3 release " + id, 20), "\"ok\":true") && !r->console.holds());
    // The arming's open sessions still reserve both nodes: the soak's BUSY. `x` closes them.
    CHECK(r->firmware.owner().resources().reservations != 0);
    holds.console = r->console.holds();
    CHECK(!E::soakLineRefusal(holds, false));
    CHECK(!E::Soak::ownerIdle(r->firmware));
    E::SoakPlan plan;
    constexpr char request[] = "5,2,20,1,0";
    CHECK(E::parseSoakCommand(request, sizeof request - 1, plan));
    E::SoakTwaiTap tap{E::TwaiDriver()};
    std::unique_ptr<E::Soak> soak(new E::Soak(r->firmware, r->services, tap, E::SoakCallbacks(), "host"));
    CHECK(soak->begin(plan, r->uart.now) == E::SoakAdmission::BUSY);
    CHECK(soak->settled() && !soak->lastTrial() && r->driver.requests.size() == unreadFrames);
    uint8_t closed = 0;
    CHECK(!r->route.closeSessions(closed) && closed);
    const MotorControlCANOwner::OwnerResources resources = r->firmware.owner().resources();
    CHECK(!resources.queued && !resources.active && !resources.retained && !resources.reservations &&
          !resources.nmtPending && !resources.nmtRetained);
    CHECK(r->firmware.app().readContext().state == M::ReadState::EMPTY && !r->firmware.evidence().record());
    CHECK(E::Soak::ownerIdle(r->firmware));
    CHECK(soak->begin(plan, r->uart.now) == E::SoakAdmission::ACCEPTED && soak->lastTrial() == 5);
    holds.soak = !soak->settled();
    CHECK(std::strcmp(E::soakLineRefusal(holds, false), "busy") == 0 && E::benchActivity(holds).wire);
}
// Use the original snapshot. Rig::begin would inject new evidence before each arming.
void runUnprimed(Rig& r, const std::string& line) {
    E::RoutePlan plan;
    CHECK(E::parseRouteCommand(line.data(), line.size(), plan));
    const char* refusal = r.route.begin(plan, r.uart.now);
    if (refusal)
        std::fprintf(stderr, "%s refused: %s\n", line.c_str(), refusal);
    CHECK(!refusal);
    for (unsigned i = 0; i < 80000 && r.route.active(); ++i)
        r.turn();
    CHECK(!r.route.active() && r.route.record() && r.route.record()->terminal);
}
void snapshot(Rig& r, unsigned node, uint32_t& trial) {
    const uint16_t configured[] = {0, 0, 1, 2, 3, 0, 0, 0, 0};
    std::memcpy(r.driver.drives[node - 1].io, configured, sizeof configured);
    const size_t first = r.driver.requests.size();
    runUnprimed(r, "i" + std::to_string(node) + "," + id(trial));
    const auto& result = *r.route.record();
    CHECK(result.failure == E::RouteFailure::NONE && result.limitsChecked && result.terminalCount == 38);
    CHECK(r.driver.requests.size() == first + 38 && r.downloadsFrom(first) == 0);
    r.release();
}
void armUnprimed(Rig& r, uint32_t& trial, bool velocity) {
    const size_t first = r.driver.requests.size();
    r.notices.clear();
    runUnprimed(r, velocity ? velocityArming(trial) : arm(1, trial));
    const auto& result = *r.route.record();
    CHECK(result.failure == E::RouteFailure::NONE && result.checkPassed);
    r.turns(2);
    CHECK(has(r.notices, "CONSOLE armed node=1") && r.downloadsFrom(first) == 0);
    CHECK(r.driver.requests.size() - first == (velocity ? 20u : 29u));
    for (uint8_t di = 0; di < L::STOP_INPUT_TERMINALS; ++di)
        CHECK(r.axis1.motion.setInputWiring(di, M::InputWiring::UNCONNECTED));
}
void prepareMove(Rig& r, uint32_t& trial) {
    r.driver.drives[0].statusBits = true;
    CHECK(has(r.command("@1 host 0", 100), "\"ok\":true"));
    enabled(r, trial);
    CHECK(has(r.command("@2 accel 1000", 100), "\"ok\":true"));
    CHECK(has(r.command("@3 decel 1000", 100), "\"ok\":true"));
}
enum class GuardResult { OBSERVED, MISSING, STALE, AT_CAP };
void checkGuardedRequest(Rig& r, unsigned request, bool velocity, GuardResult expected) {
    const auto before = r.route.motionAdmissions();
    const size_t first = r.driver.requests.size();
    const std::string command = velocity ? " velocity 6 rpm native 12000 configured normal"
                                         : " move relative 16 steps native 1 configured deadline none";
    const std::string reply = r.command("@" + std::to_string(request) + command, velocity ? 30000 : 8000);
    if (expected == GuardResult::MISSING || expected == GuardResult::STALE) {
        CHECK(has(reply, "\"ok\":false,\"status\":\"INVALID_CONFIG\""));
        CHECK(has(reply, expected == GuardResult::MISSING ? "fresh DI assignments and effective levels required"
                                                         : "DI configuration or level maximumAgeUs exceeded"));
        CHECK(r.driver.requests.size() == first && r.route.motionAdmissions() == before);
        return;
    }
    const std::string terminal = "\"type\":\"terminal\",\"id\":" + std::to_string(request) + ",";
    CHECK(has(reply, "\"result\":\"accepted\"") && reply.find(terminal) != std::string::npos);
    if (expected == GuardResult::AT_CAP) {
        // Admission is inclusive. At the first service turn (+1000 us)
        // the handoff guard has expired and the command is withdrawn.
        CHECK(has(reply, "\"outcome\":\"INVALIDATED\",\"uncertain\":false"));
        CHECK(r.driver.requests.size() == first);
        return;
    }
    CHECK(has(reply, "\"outcome\":\"OBSERVED\""));
    if (velocity) {
        CHECK(r.route.motionAdmissions() == before + 2 && r.driver.requests.size() == first + 47 && r.downloadsFrom(first) == 7);
        CHECK(sentFrom(r, first, HALT_WORD) == 1 && r.driver.drives[0].velocity == 0);
    } else {
        CHECK(r.route.motionAdmissions() == before + 1 && r.driver.requests.size() == first + 27 && r.downloadsFrom(first) == 6);
        for (const auto& write : MOVE_WRITES)
            CHECK(sentFrom(r, first, write) == 1);
        CHECK(r.driver.drives[0].position == 16);
    }
}
// An earlier copy can still match this exact route. Relaxing the age cap after
// a rejected transfer must not let that copy stand in for the failed one.
void testRejectedLimitCopy() {
    scenario = "rejected transfer after a successful arming";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    velocityRig(*r, trial);
    snapshot(*r, 1, trial);
    armUnprimed(*r, trial, true);
    L::StopInputAssignment held;
    CHECK(r->axis1.motion.inputAssignment(r->uart.now, 0, held));
    r->release();
    r->turns(2000);
    M::TimingPolicy timing;
    timing.moveAgeUs = timing.velocityAgeUs = 1000000;
    CHECK(r->firmware.owner().setTiming(r->target(1).channel.binding, timing, r->uart.now));
    armUnprimed(*r, trial, true);
    timing.moveAgeUs = timing.velocityAgeUs = 0;
    CHECK(r->firmware.owner().setTiming(r->target(1).channel.binding, timing, r->uart.now));
    checkGuardedRequest(*r, 5, true, GuardResult::MISSING);
    CHECK(!r->axis1.motion.inputAssignment(r->uart.now, 0, held));
}
void testLimitAges() {
    struct Case {
        bool velocity;
        uint64_t moveUs, velocityUs, ageUs;
        GuardResult expected;
    };
    for (const Case& c : {
        Case{true, 0, 0, 3000000, GuardResult::OBSERVED},
        Case{true, 1000000, 15000000, 3000000, GuardResult::OBSERVED},
        Case{true, 15000000, 1000000, 3000000, GuardResult::MISSING},
        Case{true, 15000000, 5000000, 5000000, GuardResult::AT_CAP},
        Case{true, 15000000, 5000000, 5000001, GuardResult::STALE},
        Case{false, 0, 0, 3000000, GuardResult::OBSERVED},
        Case{false, 15000000, 5000000, 15000000, GuardResult::AT_CAP},
        Case{false, 15000000, 5000000, 15000001, GuardResult::STALE}
    }) {
        scenario = c.velocity ? "velocity limit age" : "move limit age";
        std::unique_ptr<Rig> r(new Rig);
        uint32_t trial = 0;
        if (c.velocity)
            velocityRig(*r, trial);
        else {
            r->open();
            prepareMove(*r, trial);
        }
        M::TimingPolicy timing;
        timing.moveAgeUs = c.moveUs;
        timing.velocityAgeUs = c.velocityUs;
        CHECK(r->firmware.owner().setTiming(r->target(1).channel.binding, timing, r->uart.now));
        snapshot(*r, 1, trial);
        L::StopInputAssignment held;
        L::SoftLimitObservation soft;
        CHECK(r->route.copyLimits(1, held, soft) && held.window.earliestUs < soft.window.earliestUs);
        r->turns(2000);
        armUnprimed(*r, trial, c.velocity);
        const uint64_t at = held.window.earliestUs + c.ageUs;
        CHECK(at >= r->uart.now);
        r->uart.now = at;
        checkGuardedRequest(*r, 4, c.velocity, c.expected);
    }
}
void drainAfterReadinessLoss(Rig& r, uint32_t& trial) {
    const auto old = r.target(1);
    const auto first = r.driver.requests.size();
    // Lose the 15th upload of an unrelated readiness read. No new
    // snapshot has begun, so only reopening can retire the held pair.
    r.driver.drives[0].silentIndex = 0x60ff;
    runUnprimed(r, "A1," + id(trial));
    CHECK(r.route.record()->failure == E::RouteFailure::SERVICE && r.route.record()->terminalCount == 15);
    r.driver.drives[0].silentIndex = 0;
    r.turns(100);
    r.release();
    CHECK(r.driver.requests.size() == first + 17);
    CHECK(r.driver.requests[first + 15].data[0] == 0x80);
    CHECK(r.driver.requests.back().id == 0x601 && r.driver.requests.back().data[0] == 0x40 &&
          r.driver.requests.back().data[1] == 0 && r.driver.requests.back().data[2] == 0x10);
    CHECK(!r.services.unresolved(0) && r.services.requalifications(0) == 1);
    CHECK(r.target(1).nodeGeneration == old.nodeGeneration);
    CHECK(M::sameBinding(r.target(1).channel.binding, old.channel.binding));
}
// A drain can reopen the same node generation. PDO migration advances
// the configuration independently. Neither changes the peer snapshot.
void testSnapshotRefresh(bool resync) {
    scenario = resync ? "snapshot after marker" : "snapshot after PDO migration";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    uint32_t trial = 0;
    snapshot(*r, 2, trial);
    snapshot(*r, 1, trial);
    const auto old = r->target(1);
    L::StopInputAssignment peer, held;
    L::SoftLimitObservation peerSoft, soft;
    CHECK(r->route.copyLimits(2, peer, peerSoft));
    CHECK(r->route.copyLimits(1, held, soft));
    const auto priorAssignment = held;
    const auto priorSoft = soft;
    const size_t first = r->driver.requests.size();
    uint8_t closed = 0;
    if (resync) {
        drainAfterReadinessLoss(*r, trial);
        CHECK(!r->route.closeSessions(closed) && closed);
    } else {
        CHECK(!r->route.closeSessions(closed) && closed);
        auto& owner = r->firmware.owner();
        O::SequenceId sequence;
        M::Binding next = old.channel.binding;
        ++next.configurationGeneration;
        CHECK(owner.beginSequence(old.channel.binding, 1, r->uart.now, sequence));
        CHECK(owner.advanceConfiguration(sequence, next, r->uart.now));
        CHECK(owner.releaseSequence(sequence));
        CHECK(M::sameBinding(r->target(1).channel.binding, next));
        CHECK(r->target(1).nodeGeneration == old.nodeGeneration && r->driver.requests.size() == first);
    }
    CHECK(r->downloadsFrom(first) == 0);
    CHECK(!r->route.copyLimits(1, held, soft));
    // Separately supply the fake's ordinary move prerequisites on the current session.
    prepareMove(*r, trial);
    CHECK(r->firmware.owner().clearStats());
    CHECK(!r->route.rememberLimits(1, priorAssignment, priorSoft));
    CHECK(!r->route.copyLimits(1, held, soft));
    armUnprimed(*r, trial, false);
    checkGuardedRequest(*r, 4, false, GuardResult::MISSING);
    r->release();
    const auto before = r->route.motionAdmissions();
    snapshot(*r, 1, trial);
    CHECK(!r->route.rememberLimits(1, priorAssignment, priorSoft));
    CHECK(r->route.copyLimits(1, held, soft) && held.target.nodeGeneration == r->target(1).nodeGeneration &&
          M::sameBinding(soft.target.channel.binding, r->target(1).channel.binding));
    armUnprimed(*r, trial, false);
    CHECK(r->route.motionAdmissions() == before && r->driver.drives[0].position == 0);
    checkGuardedRequest(*r, 5, false, GuardResult::OBSERVED);
    CHECK(r->route.copyLimits(2, held, soft) && held.window.earliestUs == peer.window.earliestUs &&
          soft.window.earliestUs == peerSoft.window.earliestUs);
}
// Challenge the previous arming before closing the session or rearming.
void testArmingAcrossDrain() {
    scenario = "previous arming after unrelated drain";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    uint32_t trial = 0;
    prepareMove(*r, trial);
    snapshot(*r, 1, trial);
    armUnprimed(*r, trial, false);
    r->release();
    drainAfterReadinessLoss(*r, trial);
    const auto first = r->driver.requests.size();
    const auto before = r->route.motionAdmissions();
    const auto reply = r->command("@4 move relative 16 steps native 1 configured deadline none", 8000);
    CHECK(has(reply, "arming_reads_replaced_arm_again"));
    CHECK(r->driver.requests.size() == first && r->route.motionAdmissions() == before);
}
// Even a successful refresh cannot revive a velocity arming from before
// the lost upload. The reopened session can have exactly the same target.
void testArmingAcrossRefresh() {
    scenario = "reopened session with an outstanding arming";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    velocityRig(*r, trial);
    snapshot(*r, 1, trial);
    armUnprimed(*r, trial, true);
    r->release();
    r->driver.drives[0].silentIndex = 0x60fd;
    runUnprimed(*r, "i1," + id(trial));
    CHECK(r->route.record()->failure == E::RouteFailure::SERVICE);
    r->driver.drives[0].silentIndex = 0;
    r->turns(100);
    CHECK(!r->services.unresolved(0) && r->services.requalifications(0) == 1);
    L::StopInputAssignment held;
    L::SoftLimitObservation soft;
    CHECK(!r->route.copyLimits(1, held, soft));
    r->release();
    uint8_t closed = 0;
    CHECK(!r->route.closeSessions(closed) && closed);
    snapshot(*r, 1, trial);
    const auto first = r->driver.requests.size();
    CHECK(has(r->command("@4 host 0", 100), "\"ok\":true"));
    const auto reply = r->command("@5 velocity 6 rpm native 12000 configured normal", 30000);
    CHECK(has(reply, "arming_reads_replaced_arm_again") && r->driver.requests.size() == first);
    armUnprimed(*r, trial, true);
    checkGuardedRequest(*r, 6, true, GuardResult::OBSERVED);
}
// A server abort leaves the channel usable without a drain. Even in
// this case a partial refresh must not fall back to the old projection.
void testAbortedSnapshot(bool afterReads) {
    scenario = "snapshot interrupted on current route";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    uint32_t trial = 0;
    prepareMove(*r, trial);
    snapshot(*r, 1, trial);
    armUnprimed(*r, trial, false);
    r->release();
    const auto first = r->driver.requests.size();
    L::StopInputAssignment held;
    L::SoftLimitObservation soft;
    CHECK(r->route.copyLimits(1, held, soft));
    const auto line = "i1," + id(trial);
    if (afterReads) {
        E::RoutePlan plan;
        CHECK(E::parseRouteCommand(line.data(), line.size(), plan));
        CHECK(!r->route.begin(plan, r->uart.now));
        for (unsigned i = 0; i < 80000 && r->route.active() && !r->route.record()->limitsChecked; ++i)
            r->turn();
        CHECK(r->route.active() && r->route.record()->limitsChecked);
        CHECK(!r->route.copyLimits(1, held, soft));
        CHECK(!r->route.abort(r->uart.now));
        r->turns(10);
        CHECK(!r->route.active() && r->route.record()->failure != E::RouteFailure::NONE);
    } else {
        r->driver.drives[0].abortIndex = 0x607d;
        runUnprimed(*r, line);
        CHECK(r->route.record()->failure == E::RouteFailure::SERVICE && !r->route.record()->limitsChecked);
    }
    CHECK(r->driver.requests.size() == first + (afterReads ? 38 : 36) && r->downloadsFrom(first) == 0);
    CHECK(!r->services.unresolved(0) && r->services.requalifications(0) == 0);
    r->release();
    r->driver.drives[0].abortIndex = 0;
    CHECK(!r->route.rememberLimits(1, held, soft));
    CHECK(!r->route.copyLimits(1, held, soft));
    const auto before = r->driver.requests.size();
    const auto reply = r->command("@4 move relative 16 steps native 1 configured deadline none", 8000);
    CHECK(has(reply, "arming_reads_replaced_arm_again") && r->driver.requests.size() == before);
    armUnprimed(*r, trial, false);
    checkGuardedRequest(*r, 5, false, GuardResult::MISSING);
}
// An acquisition can complete while its guard is closed. Re-read effective
// levels at arming, and refuse a complete but uninterpretable soft selector.
void testSnapshotGuardInputs() {
    for (bool level : {true, false}) {
        scenario = level ? "active DI at arming" : "unknown soft limit selector";
        std::unique_ptr<Rig> r(new Rig);
        r->open();
        uint32_t trial = 0;
        prepareMove(*r, trial);
        Drive& drive = r->driver.drives[0];
        if (!level)
            drive.limitSelector = 10;
        snapshot(*r, 1, trial);
        if (level) {
            drive.inputTrialLevels = true;
            drive.io[1] = 2; // The fake's next effective 2101 has DI1 asserted.
        }
        armUnprimed(*r, trial, false);
        const size_t first = r->driver.requests.size();
        const auto before = r->route.motionAdmissions();
        const auto reply = r->command("@4 move relative 16 steps native 1 configured deadline none", 100);
        CHECK(has(reply, level ? "DI1 input admission refused" : "drive soft limits are unknown"));
        CHECK(r->driver.requests.size() == first && r->route.motionAdmissions() == before);
    }
}
void testMissingSnapshot() {
    scenario = "no snapshot or only peer snapshot";
    std::unique_ptr<Rig> r(new Rig);
    r->open();
    uint32_t trial = 0;
    prepareMove(*r, trial);
    armUnprimed(*r, trial, false);
    checkGuardedRequest(*r, 4, false, GuardResult::MISSING);
    r->release();
    snapshot(*r, 2, trial);
    CHECK(has(r->command("@5 host 0", 100), "\"ok\":true"));
    armUnprimed(*r, trial, false);
    checkGuardedRequest(*r, 6, false, GuardResult::MISSING);
}
// 2026-12-05 (HM5): the limits snapshot's RouteWork goes back to the heap once its record is released, before the
// armings, and the arming still hands the snapshot to the console axis: copyLimits reads BenchRoute's own copy.
void testArmingAfterRouteWorkRelease() {
    scenario = "arming after route work release";
    RecordingHeap heap;
    const E::BenchAllocator allocator = heap.allocator();
    std::unique_ptr<Rig> r(new Rig);
    CHECK(r->route.detachWork() == &r->work && !r->route.workAttached()); // main.cpp places none at boot.
    uint32_t trial = 0;
    velocityRig(*r, trial);
    const uint16_t configured[] = {0, 0, 1, 2, 3, 0, 0, 0, 0}; // The bench route suite's limits snapshot drive.
    std::memcpy(r->driver.drives[0].io, configured, sizeof configured);
    const auto plan = [](const std::string& text) {
        E::RoutePlan value;
        CHECK(E::parseRouteCommand(text.data(), text.size(), value));
        return value;
    };
    // main.cpp's order: place the block, begin, and after each turn try to give it back.
    const auto runRoute = [&r, &allocator](const E::RoutePlan& p) {
        CHECK(!r->route.begin(p, r->uart.now)); // Directly: Rig::begin would prime an arming's limits itself.
        for (unsigned i = 0; i < 80000 && r->route.active(); ++i) {
            r->turn();
            CHECK(!E::releaseRouteWork(r->route, allocator));
        }
        CHECK(!r->route.active() && r->route.record() && r->route.record()->failure == E::RouteFailure::NONE);
    };
    const E::RoutePlan snapshot = plan("i1," + id(trial));
    CHECK(E::placeRouteWork(r->route, snapshot, allocator));
    CHECK(heap.sizes.size() == 1 && heap.sizes[0] == sizeof(E::RouteWork));
    runRoute(snapshot);
    CHECK(r->route.record()->limitsChecked);
    r->release();
    CHECK(E::releaseRouteWork(r->route, allocator) && heap.releases == 1 && !r->route.workAttached());
    L::StopInputAssignment held;
    L::SoftLimitObservation soft;
    CHECK(r->route.copyLimits(1, held, soft) && held.positiveLimits && held.negativeLimits);
    // The arming needs no block and places none; it copies the snapshot into node 1's console axis.
    const E::RoutePlan arming = plan(velocityArming(trial));
    CHECK(!E::routeNeedsWork(arming) && E::placeRouteWork(r->route, arming, allocator) && heap.sizes.size() == 1);
    const size_t first = r->driver.requests.size();
    runRoute(arming);
    CHECK(r->route.record()->checkPassed && r->downloadsFrom(first) == 0);
    r->turns(2);
    CHECK(has(r->notices, "route=arm-velocity"));
    M::TimingPolicy timing;
    CHECK(r->firmware.owner().timing(r->services.channel(0)->binding, timing));
    L::StopInputAssignment axis;
    CHECK(r->axis1.motion.inputAssignment(r->uart.now, timing.velocityAgeUs, axis));
    CHECK(axis.window.earliestUs == held.window.earliestUs && axis.window.latestUs == held.window.latestUs &&
          axis.positiveLimits == held.positiveLimits && axis.negativeLimits == held.negativeLimits &&
          axis.originInputs == held.originInputs && axis.target.nodeGeneration == held.target.nodeGeneration);
    CHECK(heap.sizes.size() == 1 && heap.releases == 1 && !r->route.workAttached());
}
// A first-fit heap that merges neighbours on release, as the SDK's does: whether every console block comes back
// whole, and whether a RouteWork-sized block fits again afterwards.
struct PoolHeap {
    std::vector<unsigned char> pool;
    std::map<size_t, size_t> free; // Offset to size.
    std::map<size_t, size_t> used;
    bool refuse = false;
    unsigned granted = 0, released = 0;
    explicit PoolHeap(size_t bytes) : pool(bytes) { free[0] = bytes; }
    uintptr_t base() const { return reinterpret_cast<uintptr_t>(pool.data()); }
    void* allocate(size_t alignment, size_t size) {
        if (refuse)
            return nullptr;
        for (auto it = free.begin(); it != free.end(); ++it) {
            const uintptr_t at = base() + it->first;
            const uintptr_t start = (at + alignment - 1) & ~uintptr_t(alignment - 1);
            const size_t pad = size_t(start - at);
            if (pad + size > it->second)
                continue;
            const size_t offset = it->first, extent = it->second;
            free.erase(it);
            if (pad)
                free[offset] = pad;
            if (extent > pad + size)
                free[offset + pad + size] = extent - pad - size;
            used[offset + pad] = size;
            ++granted;
            return reinterpret_cast<void*>(start);
        }
        return nullptr;
    }
    void release(void* memory) {
        const size_t offset = size_t(reinterpret_cast<uintptr_t>(memory) - base());
        const auto block = used.find(offset);
        CHECK(block != used.end()); // Only a granted block, once.
        auto it = free.emplace(offset, block->second).first;
        used.erase(block);
        ++released;
        const auto next = std::next(it);
        if (next != free.end() && it->first + it->second == next->first) {
            it->second += next->second;
            free.erase(next);
        }
        if (it != free.begin()) {
            const auto before = std::prev(it);
            if (before->first + before->second == it->first) {
                before->second += it->second;
                free.erase(it);
            }
        }
    }
    size_t freeBytes() const {
        size_t n = 0;
        for (const auto& block : free)
            n += block.second;
        return n;
    }
    size_t largest() const {
        size_t n = 0;
        for (const auto& block : free)
            n = std::max(n, block.second);
        return n;
    }
    E::BenchAllocator allocator() {
        E::BenchAllocator result;
        result.context = this;
        result.allocate = [](void* context, size_t alignment, size_t size) {
            return static_cast<PoolHeap*>(context)->allocate(alignment, size);
        };
        result.release = [](void* context, void* memory) { static_cast<PoolHeap*>(context)->release(memory); };
        return result;
    }
    bool routeWorkFits() {
        void* block = allocate(alignof(E::RouteWork), sizeof(E::RouteWork));
        if (block)
            release(block);
        return block != nullptr;
    }
};

void testPairPlacementFailure() {
    scenario = "paired placement fails before route admission";
    std::unique_ptr<Rig> r(new Rig(false));
    r->open();
    uint32_t trial = 0;
    for (auto& drive : r->driver.drives)
        drive.statusBits = true;
    enabled(*r, trial, 1);
    enabled(*r, trial, 2);
    CHECK(has(r->command("@1 host 0", 20), "\"ok\":true"));
    struct Placement {
        Rig& rig;
        PoolHeap heap;
        E::BenchAxis* first = nullptr;
        size_t remaining = 0;
        unsigned attempts = 0;
        bool skipPeer = false;
        explicit Placement(Rig& r) : rig(r), heap(2 * sizeof(E::ProbeMotion) + sizeof(E::BenchAxis) +
                                                   sizeof(E::AxisRecords) + 128) {}
    } state(*r);
    E::AxisPlacement placement;
    placement.context = &state;
    placement.place = [](void* context, unsigned node) {
        auto& p = *static_cast<Placement*>(context);
        CHECK(node == ++p.attempts);
        if (node == 2 && p.skipPeer)
            return true;
        auto& session = node == 1 ? p.rig.one : p.rig.two;
        E::BenchAxis* axis = p.rig.console.placeAxis(node, session, p.rig.route.enableFaultHold(node), p.heap.allocator());
        if (node == 1) {
            p.first = axis;
            p.remaining = p.heap.freeBytes();
        }
        return axis != nullptr;
    };
    E::RoutePlan plan;
    ArmSpec spec;
    spec.rel = 0;
    const std::string line = pairMove(trial, spec, 0);
    CHECK(E::parseRouteCommand(line.data(), line.size(), plan));
    primeLimits(r->route, r->services, r->driver.drives[0], 1, r->uart.now);
    primeLimits(r->route, r->services, r->driver.drives[1], 2, r->uart.now);
    const size_t sent = r->driver.requests.size();
    state.skipPeer = true;
    const char* incompleteRefusal = r->console.beginRoute(r->route, plan, placement, r->uart.now);
    CHECK(incompleteRefusal && std::strcmp(incompleteRefusal, "memory") == 0 &&
          state.attempts == 2 && !r->route.active() && !r->route.record() && r->driver.requests.size() == sent);
    CHECK(state.first && r->console.hasAxis(1) && !r->console.hasAxis(2));
    CHECK(!r->console.disarmAxis(1) && state.heap.used.empty());
    state.skipPeer = false;
    state.attempts = state.heap.granted = state.heap.released = 0;
    const char* refused = r->console.beginRoute(r->route, plan, placement, r->uart.now);
    CHECK(refused && std::strcmp(refused, "memory") == 0 && state.attempts == 2);
    r->turns(20);
    CHECK(!r->route.active() && !r->route.record() && r->driver.requests.size() == sent);
    CHECK(state.first && r->console.hasAxis(1) && !r->console.hasAxis(2) && !state.first->armedTrial &&
          !r->console.console().motionForAxis(1));
    CHECK(state.heap.granted == 4 && state.heap.released == 1 && state.heap.used.size() == 3 &&
          state.heap.freeBytes() == state.remaining);
    CHECK(!r->console.disarmAxis(1) && state.heap.used.empty());

    // Both failed attempts left the trial available. Supply both axes and use the same gate.
    CHECK(r->console.attachAxis(1, r->axis1) && r->console.attachAxis(2, r->axis2));
    E::AxisPlacement available;
    available.context = &r->console;
    available.place = [](void* context, unsigned node) {
        return static_cast<E::BenchConsole*>(context)->hasAxis(node);
    };
    CHECK(!r->console.beginRoute(r->route, plan, available, r->uart.now) && r->route.active());
}
// 2026-12-10 (.build/c1210): after a console session the S2 heap kept every arming's three blocks (motion, arming
// state, record slots: about 12 KB a node) for the rest of the boot, and every route that needs RouteWork was refused
// reason=memory. `u` (BenchConsole::disarmAxis) gives an axis that holds nothing back: open, arm, release, disarm
// returns every block to the allocator, merged, so a RouteWork-sized block fits again, and nothing is sent. An axis
// that holds anything is refused with its reason and keeps its blocks; a new arming places it again.
void testDisarmGivesHeapBack() {
    scenario = "disarm gives heap back";
    const size_t axisBytes = sizeof(E::ProbeMotion) + sizeof(E::BenchAxis) + sizeof(E::AxisRecords);
    // Room for both axes with alignment slack and half a RouteWork: a RouteWork fits only before the armings.
    const size_t poolBytes = 2 * (axisBytes + 64) + sizeof(E::RouteWork) / 2;
    std::unique_ptr<PoolHeap> heap(new PoolHeap(poolBytes));
    const E::BenchAllocator allocator = heap->allocator();
    std::unique_ptr<Rig> r(new Rig(false));
    uint32_t trial = 0;
    velocityRig(*r, trial); // `o` and node 1's qualification.
    CHECK(heap->routeWorkFits() && heap->used.empty());
    CHECK(std::string(r->console.disarmAxis(3)) == "node" && std::string(r->console.disarmAxis(1)) == "none");
    // main.cpp's axisStorage before each arming: node 1 armed (TB1), node 2 placed as by a refused arming.
    E::BenchAxis* one = r->console.placeAxis(1, r->one, r->route.enableFaultHold(1), allocator);
    E::BenchAxis* two = r->console.placeAxis(2, r->two, r->route.enableFaultHold(2), allocator);
    CHECK(one && two && heap->used.size() == 6);
    CHECK(r->run(velocityArming(trial)).failure == E::RouteFailure::NONE); // TB1.
    r->turns(2);
    CHECK(has(r->notices, "CONSOLE armed node=1") && r->console.armedNode() == 1);
    CHECK(heap->freeBytes() < sizeof(E::RouteWork) && !heap->routeWorkFits());
    // Held: the route record of node 1 (until `r`), a loaded operator record, a retained console read.
    CHECK(std::string(r->console.disarmAxis(1)) == "route");
    r->release();
    E::RecordSlot slot;
    L::RecordRefusal recordRefusal;
    CHECK(one->motion.loadRecord(fakePositionRecord(), recordRefusal, slot));
    CHECK(std::string(r->console.disarmAxis(1)) == "records" && r->console.hasAxis(1));
    const std::string state = r->command("@2 read state", 600);
    CHECK(has(state, "\"outcome\":\"SUCCESS\"") && r->console.holds());
    // Discarding the local record cannot release a retained read or free either axis.
    const size_t beforeDrop = r->driver.requests.size();
    CHECK(has(r->command("@20 record drop relative"), "\"state\":\"empty\""));
    E::RecordView view;
    CHECK(!one->motion.showRecord(slot, view) && r->driver.requests.size() == beforeDrop);
    CHECK(std::string(r->console.disarmAxis(1)) == "console" && std::string(r->console.disarmAxis(2)) == "console");
    const size_t operation = state.find("\"operation_id\":");
    CHECK(operation != std::string::npos);
    const std::string id = state.substr(operation + 15, state.find_first_of(",}", operation) - operation - 15);
    CHECK(has(r->command("@21 result " + id, 20), "\"outcome\":\"SUCCESS\""));
    CHECK(r->driver.requests.size() == beforeDrop);
    CHECK(has(r->command("@3 release " + id, 20), "\"ok\":true") && !r->console.holds());
    CHECK(heap->used.size() == 6); // Every refusal kept the blocks.
    // Idle: both axes come back, merged with the rest, and nothing is sent.
    const size_t sent = r->driver.requests.size();
    const size_t before = heap->freeBytes();
    CHECK(!r->console.disarmAxis(1));
    CHECK(heap->freeBytes() - before == sizeof(E::ProbeMotion) + sizeof(E::BenchAxis) + sizeof(E::AxisRecords));
    CHECK(!r->console.hasAxis(1) && r->console.hasAxis(2) && r->console.armedNode() == 0);
    CHECK(!r->console.disarmAxis(2) && std::string(r->console.disarmAxis(2)) == "none");
    CHECK(heap->used.empty() && heap->freeBytes() == poolBytes && heap->largest() == poolBytes && heap->routeWorkFits());
    r->turns(20);
    CHECK(r->driver.requests.size() == sent);
    // Without its attachment node 1's console motion is refused before any work, and the route stays usable.
    const std::string refused = r->command("@4 velocity 6 rpm native 1000 configured normal", 50);
    CHECK(has(refused, "\"ok\":false") && r->driver.requests.size() == sent);
    // A new arming places the axis again from the same heap and names its prerequisites as before.
    CHECK(r->console.placeAxis(1, r->one, r->route.enableFaultHold(1), allocator) && heap->used.size() == 3);
    r->notices.clear();
    CHECK(r->run(velocityArming(trial)).failure == E::RouteFailure::NONE);
    r->turns(2);
    CHECK(has(r->notices, "CONSOLE armed node=1") && r->console.armedNode() == 1);
    r->release();
    CHECK(!r->console.disarmAxis(1) && heap->used.empty());
    // An axis the caller attached itself (attachAxis) is not this console's to give back.
    std::unique_ptr<Rig> fixed(new Rig);
    CHECK(std::string(fixed->console.disarmAxis(1)) == "fixed" && fixed->console.hasAxis(1));
    wholeLines(r->uart.output);
}
// 2026-12-10 (image M, .build/c1210): after `u` (node1=freed node2=none) the heap still read free=21428 largest=8192, and
// T was refused reason=memory: the console's own three blocks (ProbeDevice, ProbeConsole and BenchConsole, about
// 35 KB) stayed for the rest of the boot. `u` now also closes a console that holds nothing (BenchConsole::close):
// its blocks come back merged, a RouteWork fits again, nothing is sent, and the next `o` places a new console that
// never applies an arming the closed one was handed. Whatever the console holds or would lose refuses the close
// with its reason and keeps every block.
void testCloseGivesConsoleBack() {
    scenario = "close gives console back";
    const size_t consoleBytes = sizeof(E::ProbeDevice) + sizeof(E::ProbeConsole) + sizeof(E::BenchConsole);
    const size_t axisBytes = sizeof(E::ProbeMotion) + sizeof(E::BenchAxis) + sizeof(E::AxisRecords);
    // The console's blocks with alignment slack and half a RouteWork: a RouteWork fits only without the console.
    const size_t poolBytes = consoleBytes + 3 * 64 + sizeof(E::RouteWork) / 2;
    std::unique_ptr<PoolHeap> heap(new PoolHeap(poolBytes)), axisHeap(new PoolHeap(axisBytes + 3 * 64));
    const E::BenchAllocator allocator = heap->allocator(), axisAllocator = axisHeap->allocator();
    const auto operation = [](const std::string& reply) {
        const size_t at = reply.find("\"operation_id\":");
        CHECK(at != std::string::npos);
        return reply.substr(at + 15, reply.find_first_of(",}", at) - at - 15);
    };
    E::BenchConsole* none = nullptr;
    CHECK(std::string(E::BenchConsole::close(none)) == "none");
    {
        // A console built in the caller's own storage is not close's to give back.
        std::unique_ptr<Rig> fixed(new Rig(false));
        E::BenchConsole* const own = fixed->live;
        CHECK(std::string(E::BenchConsole::close(fixed->live)) == "fixed" && fixed->live == own);
    }
    std::unique_ptr<Rig> r(new Rig(false, &allocator));
    CHECK(heap->used.size() == 3 && !heap->routeWorkFits());
    std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r)); // main.cpp's executor (espCanAttach).
    std::unique_ptr<CommissioningArena> a(new CommissioningArena(*r));
    uint32_t trial = 0;
    velocityRig(*r, trial);
    CHECK(r->live->placeAxis(1, r->one, r->route.enableFaultHold(1), axisAllocator));
    CHECK(r->run(velocityArming(trial)).failure == E::RouteFailure::NONE); // TB1.
    r->turns(2);
    CHECK(has(r->notices, "CONSOLE armed node=1"));
    r->release();
    E::BenchConsole* const first = r->live;
    CHECK(std::string(E::BenchConsole::close(r->live)) == "axis" && r->live == first);
    // The commissioning helper, placed over node 1 by its first line, is named before its axis.
    r->live->setCommissioningPlacement(a->placement());
    CHECK(has(r->command("@2 useaddr 1", 20), "\"ok\":true"));
    CHECK(has(r->command("@3 rpdo send 4 000B", 20),
              "a held RPDO setting of that number confirmed by readback is required"));
    CHECK(r->live->commissioningNode() == 1);
    CHECK(std::string(E::BenchConsole::close(r->live)) == "commissioning" && r->live == first);
    // `u`: the axis goes, and the idle helper with it. A retained console read then keeps the console.
    CHECK(!r->live->disarmAxis(1) && r->live->commissioningNode() == 0 && axisHeap->used.empty());
    const std::string state = r->command("@4 read state", 600);
    CHECK(has(state, "\"outcome\":\"SUCCESS\"") && r->live->holds());
    CHECK(std::string(E::BenchConsole::close(r->live)) == "console" && r->live == first && heap->used.size() == 3);
    CHECK(has(r->command("@5 release " + operation(state), 20), "\"ok\":true") && !r->live->holds());
    // Idle: the three blocks come back merged, a RouteWork fits again, and nothing is sent.
    const size_t sent = r->driver.requests.size();
    CHECK(!r->live->closeRefusal() && lanes->runtime.idle());
    CHECK(!E::BenchConsole::close(r->live) && !r->live);
    r->runtime = nullptr; // main.cpp's espCanDetach: the executor ends with the console.
    CHECK(heap->used.empty() && heap->freeBytes() == poolBytes && heap->largest() == poolBytes && heap->routeWorkFits());
    std::fill(heap->pool.begin(), heap->pool.end(), static_cast<unsigned char>(0xa5)); // Nobody may read it now.
    r->turns(50);
    CHECK(r->driver.requests.size() == sent);
    // Reopened at other addresses: the new device helper attaches to the application, so the old one let go.
    void* shim = heap->allocate(64, 64);
    CHECK(shim);
    r->live = E::BenchConsole::place(r->firmware, r->services, allocator);
    CHECK(r->live && r->live != first && heap->used.size() == 4);
    CHECK(r->live->device().matches(r->firmware.app(), r->firmware.owner()));
    CHECK(r->live->attachRoute(r->route) && r->live->open(1000000));
    std::unique_ptr<RuntimeLanes> reopened(new RuntimeLanes(*r));
    // The route still names TB1's arming, which the closed console consumed: the new one neither applies it
    // nor refuses it for want of an axis.
    r->notices.clear();
    r->turns(5);
    CHECK(!has(r->notices, "CONSOLE arm"));
    // The node selection is the application's and outlived the close. Operation IDs start again at 1: the
    // closed console retained none, so no earlier ID names live work.
    CHECK(r->firmware.app().selected() && r->firmware.app().selected()->channel.binding.endpoint.address == 1);
    CHECK(has(r->command("@1 useaddr 1", 20), "\"ok\":true"));
    const std::string again = r->command("@2 read state", 600);
    CHECK(has(again, "\"outcome\":\"SUCCESS\"") && operation(again) == "1");
    CHECK(has(r->command("@3 release 1", 20), "\"ok\":true") && !r->live->holds());
    // A new arming places the axis and names its prerequisites as before; disarm and close once more.
    CHECK(r->live->placeAxis(1, r->one, r->route.enableFaultHold(1), axisAllocator));
    CHECK(r->run(velocityArming(trial)).failure == E::RouteFailure::NONE);
    r->turns(2);
    CHECK(has(r->notices, "CONSOLE armed node=1") && r->live->armedNode() == 1);
    r->release();
    CHECK(!r->live->disarmAxis(1) && !E::BenchConsole::close(r->live) && !r->live);
    r->runtime = nullptr;
    heap->release(shim);
    CHECK(heap->used.empty() && heap->largest() == poolBytes && axisHeap->used.empty());
    CHECK(r->driver.requests.size() > sent);
    wholeLines(r->uart.output);
    // A kept node-setting baseline, which only a helper of this console can restore, keeps the console: losing it
    // silently is refused.
    std::unique_ptr<PoolHeap> keepHeap(new PoolHeap(poolBytes)), keepAxes(new PoolHeap(axisBytes + 3 * 64));
    const E::BenchAllocator keepAllocator = keepHeap->allocator(), keepAxisAllocator = keepAxes->allocator();
    std::unique_ptr<Rig> k(new Rig(false, &keepAllocator));
    std::unique_ptr<CommissioningArena> ka(new CommissioningArena(*k));
    uint32_t keepTrial = 0;
    velocityRig(*k, keepTrial);
    CHECK(k->live->placeAxis(1, k->one, k->route.enableFaultHold(1), keepAxisAllocator));
    CHECK(k->run(velocityArming(keepTrial)).failure == E::RouteFailure::NONE);
    k->turns(2);
    k->release();
    k->live->setCommissioningPlacement(ka->placement());
    k->driver.drives[0].storeObjects = true;
    CHECK(has(k->command("@2 useaddr 1", 20), "\"ok\":true"));
    const std::string set = k->command("@3 node-setting set 5 released-state dip=1:0 route-back=2 30000", 3000);
    if (!has(set, "\"outcome\":\"NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN\""))
        std::fprintf(stderr, "%s\n", set.c_str());
    CHECK(has(set, "\"outcome\":\"NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN\""));
    CHECK(has(k->command("@4 release " + operation(set), 20), "\"ok\":true"));
    CHECK(!k->live->disarmAxis(1) && k->live->keptBaseline(1) && keepAxes->used.empty());
    E::BenchConsole* const keeping = k->live;
    CHECK(std::string(E::BenchConsole::close(k->live)) == "baseline" && k->live == keeping);
    CHECK(keepHeap->used.size() == 3 && k->live->keptBaseline(1)->requestedNode == 5);
    // 2026-12-11 (S2, after a drive power cycle and a new arming): a new helper adopted the kept baseline and its
    // `node-setting restore 0` was stored and read back 0, yet `u` answered console=kept:baseline for the rest of
    // the MCU boot. A stored restore now retires the baseline: while its helper is attached the entry stays, and
    // detaching the helper removes it, so the console closes.
    CHECK(k->live->placeAxis(1, k->one, k->route.enableFaultHold(1), keepAxisAllocator));
    CHECK(k->run(velocityArming(keepTrial)).failure == E::RouteFailure::NONE);
    k->turns(2);
    k->release();
    const std::string restore = k->command("@5 node-setting restore 0 released-state dip=1:0 route-back=2 30000", 3000);
    if (!has(restore, "\"outcome\":\"NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN\""))
        std::fprintf(stderr, "%s\n", restore.c_str());
    CHECK(has(restore, "\"outcome\":\"NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN\"") &&
          has(restore, "\"restore\":true,\"dip_state\":0,\"node\":0,\"baseline_raw\":5"));
    CHECK(k->driver.drives[0].storedObject(0x2203, 0)->raw == 0);
    CHECK(has(k->command("@6 release " + operation(restore), 20), "\"ok\":true"));
    CHECK(std::string(E::BenchConsole::close(k->live)) == "commissioning" && k->live->keptBaseline(1));
    CHECK(!k->live->disarmAxis(1) && !k->live->keptBaseline(1) && keepAxes->used.empty());
    CHECK(!k->live->closeRefusal() && !E::BenchConsole::close(k->live) && !k->live && keepHeap->used.empty());
    wholeLines(k->uart.output);
}
// main.cpp's checked startup: BenchStartup (the startup table, its store and the recipe, attached to the console)
// and followStartupAxes, which places each startup-table node's axis blocks over its route session and follows it
// after the console's service in every pass. The store reads nothing, so the table is the defaults; the test
// clears its expected fields so that the recipe passes on this fake's own values.
struct StartupAxes {
    struct Storage {
        unsigned settingsWrites = 0, eventWrites = 0;
        E::AxisSettingsStorage settings() {
            E::AxisSettingsStorage hooks;
            hooks.context = this;
            hooks.read = [](void*, uint8_t, uint8_t*, size_t, size_t&) { return E::RecordStoreStatus::NOT_FOUND; };
            hooks.write = [](void* p, uint8_t, const uint8_t*, size_t) {
                ++static_cast<Storage*>(p)->settingsWrites;
                return E::RecordStoreStatus::OK;
            };
            return hooks;
        }
        E::ApplicationEventStore events() {
            E::ApplicationEventStore hooks;
            hooks.context = this;
            hooks.write = [](void* p, const uint8_t*, size_t) {
                ++static_cast<Storage*>(p)->eventWrites;
                return true;
            };
            return hooks;
        }
    };
    Rig& r;
    Storage storage;
    E::AxisSettingsStore store;
    E::AxisSettingsTable table;
    E::StartupChecks recipe;
    E::ApplicationEventLog events;
    PoolHeap heap;
    E::BenchAllocator allocator;
    E::BenchAxis* axes[2] = {}; // The last axis placed for each slot.
    unsigned placements = 0, refusals = 0;
    unsigned failNode = 0;
    // One node's axis blocks with alignment slack; main.cpp's S2 heap holds about one beside the recipe.
    static size_t axisBytes() { return sizeof(E::ProbeMotion) + sizeof(E::BenchAxis) + sizeof(E::AxisRecords) + 3 * 64; }
    explicit StartupAxes(Rig& rig, unsigned axesThatFit = 2)
        : r(rig), store(storage.settings()),
          recipe(rig.firmware.app(), rig.live->device(), rig.firmware.owner(), rig.services),
          heap(axesThatFit * axisBytes()), allocator(heap.allocator()) {
        // main.cpp's PDO map review; this table expects no map, so the recipe asks for none.
        recipe.setPdoReadReview([](void* p, const C::SdoTransfer& transfer, M::Generation generation, uint8_t slot,
                                   uint64_t now) {
            auto& client = *static_cast<C::SdoClient*>(p);
            uint32_t serial = 0, operation = 0;
            client.lastExperiment(slot, serial, operation);
            return serial != UINT32_MAX &&
                   client.authorizeUploadExperiment(slot, transfer, generation, serial + 1, now);
        }, &rig.services);
        CHECK(rig.live->console().attachStartup(recipe, table, store, events, storage.events()));
        for (E::AxisSettings& row : table.axes) {
            row.expectMode = row.expectRamps = row.expectInputs = row.expectHeartbeat = E::ExpectPolicy::OFF;
            row.expectRpdo = row.expectTpdo = E::ExpectPolicy::OFF;
            row.expectRpdoMask = row.expectTpdoMask = 0;
        }
        rig.placementContext = this;
        rig.placement = [](void* context, uint64_t now) { static_cast<StartupAxes*>(context)->follow(now); };
    }
    // main.cpp's followStartupAxes: its placement is the route sessions and this pool instead of the heap.
    static bool place(void* context, unsigned node) {
        StartupAxes& s = *static_cast<StartupAxes*>(context);
        const unsigned slot = s.r.live->slotFor(node);
        E::AxisSession& session = slot ? s.r.two : s.r.one;
        s.heap.refuse = node == s.failNode;
        E::BenchAxis* axis = s.r.live->placeAxis(node, session, s.r.route.enableFaultHold(node), s.allocator);
        s.heap.refuse = false;
        ++s.placements;
        if (!axis)
            ++s.refusals;
        else
            s.axes[slot] = axis;
        return axis != nullptr;
    }
    void follow(uint64_t now) {
        E::AxisPlacement placement;
        placement.context = this;
        placement.place = place;
        r.live->followStartupAxes(placement, now);
    }
    // Service until the recipe is idle again.
    void settle() {
        for (unsigned i = 0; i < 40000 && recipe.busy(); ++i)
            r.turn();
        CHECK(!recipe.busy());
        r.turns(5);
    }
};
// `release OPERATION_ID` of a terminal's retained result: the console keeps every ordinary motion result, and a
// retained one holds the axis (startupAxisRefusal "held") until it is released.
std::string startupResultId(const std::string& reply) {
    const size_t operation = reply.find("\"operation_id\":");
    CHECK(operation != std::string::npos);
    return reply.substr(operation + 15, reply.find_first_of(",}", operation) - operation - 15);
}
void freeResult(Rig& r, const std::string& reply, unsigned id) {
    const std::string freed = r.command("@" + std::to_string(id) + " release " + startupResultId(reply), 20);
    if (!has(freed, "\"ok\":true"))
        std::fprintf(stderr, "%s\n---\n%s\n", reply.c_str(), freed.c_str());
    CHECK(has(freed, "\"ok\":true"));
}
// `mode 2 1` and `motor-release 2` from node 2's power-up report (8037, 2100=0001, mode 0): each is admitted and
// sends its one download, to node 2 only: 6060=1, then 6040=0006. Each result is released after its terminal.
void releaseFromPowerUp(Rig& r, unsigned id) {
    const auto downloads = [&r](size_t first, uint16_t index, unsigned& value) {
        unsigned n = 0;
        for (size_t i = first; i < r.driver.requests.size(); ++i) {
            const M::Frame& f = r.driver.requests[i];
            if (f.data[0] == 0x40 || f.data[0] == 0x80 || unsigned(f.data[1] | f.data[2] << 8) != index)
                continue;
            CHECK(f.id == 0x602);
            value = unsigned(f.data[4] | f.data[5] << 8);
            ++n;
        }
        return n;
    };
    size_t first = r.driver.requests.size();
    std::string reply = r.command("@" + std::to_string(id) + " mode 2 1", 1500);
    unsigned value = 0;
    if (!has(reply, "\"command\":\"mode\",\"ok\":true"))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"result\":\"accepted\"") && downloads(first, 0x6060, value) == 1 && value == 1);
    CHECK(r.driver.drives[1].mode == 1 && !downloads(first, 0x6040, value));
    freeResult(r, reply, id + 1);
    first = r.driver.requests.size();
    reply = r.command("@" + std::to_string(id + 2) + " motor-release 2", 1500);
    if (!has(reply, "\"command\":\"motor-release\",\"ok\":true"))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"result\":\"accepted\"") && !has(reply, "runtime_axis_lane_unavailable"));
    CHECK(downloads(first, 0x6040, value) == 1 && value == 0x0006 && r.driver.drives[1].lastWord == 0x0006);
    CHECK(!downloads(first, 0x6060, value));
    freeResult(r, reply, id + 3);
}
// 2026-12-11 (image P, f64dc7bc): once `startup start` had engaged checked startup, the S2 image refused raw bench
// letters and `T` routes for the rest of the MCU boot. The console axes come only from `T` armings, so
// `motor-release 2` was refused runtime_axis_lane_unavailable while node 2 stood enabled after power-up, and only an
// MCU reset gave the drives back. main.cpp now places and follows each startup-table node's console axis once the
// recipe no longer holds the node: placing and attaching send nothing, `motor-release N` is admitted and sends its
// words, `enable N` stays behind the recipe and, after a drive boot-up, behind `startup ack LANE`, and raw `T`
// routes stay refused.
void testStartupAxes() {
    scenario = "startup axes";
    // main.cpp's raw-input policy while startup is engaged.
    const auto engaged = [](char c, bool line) {
        const char* refusal = E::startupBenchRefusal(true, uint8_t(c), line);
        return std::string(refusal ? refusal : "");
    };
    CHECK(!E::startupBenchRefusal(false, 'u') && !E::startupBenchRefusal(false, 'T', true));
    for (const char c : std::string("psTLo\r\n"))
        CHECK(engaged(c, false).empty());
    for (const char c : std::string("uxdrSJMEYBA"))
        CHECK(engaged(c, false) == "startup-policy");
    CHECK(engaged('T', true) == "startup-policy"); // A whole `T` route line.

    std::unique_ptr<Rig> r(new Rig(false));
    std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r)); // main.cpp's executor (espCanAttach).
    r->open();
    std::unique_ptr<StartupAxes> s(new StartupAxes(*r));
    // Both fake drives stand as node 2 did after power-up: operation enabled (8037), mode 0.
    CHECK(r->driver.drives[1].status == 0x8037 && r->driver.drives[1].mode == 0);
    r->driver.drives[1].releaseWords = true; // This fake's 2100 released follows 0006, so the release settles.
    // Without the recipe nothing is placed, and a release finds no axis.
    CHECK(std::string(r->console.startupAxisRefusal(2)) == "startup" && !r->console.hasAxis(2));
    std::string reply = r->command("@1 motor-release 2", 50);
    CHECK(has(reply, "runtime_axis_lane_unavailable"));
    // The recipe holds each node while it reads it; the axes are placed and attached once it lets go.
    const size_t beforeStartup = r->driver.requests.size();
    reply = r->command("@2 startup start continue", 100);
    if (!has(reply, "\"ok\":true"))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"ok\":true") && r->live->console().startupEngaged());
    CHECK(s->recipe.busy() && std::string(r->console.startupAxisRefusal(1)) == "checking" && !r->console.hasAxis(1));
    s->settle();
    for (unsigned lane = 0; lane < 2; ++lane)
        if (s->recipe.report(lane).outcome != E::StartupOutcome::PASSED)
            std::fprintf(stderr, "lane %u outcome %u\n", lane, unsigned(s->recipe.report(lane).outcome));
    CHECK(s->recipe.report(0).outcome == E::StartupOutcome::PASSED &&
          s->recipe.report(1).outcome == E::StartupOutcome::PASSED);
    CHECK(r->downloadsFrom(beforeStartup) == 0); // The recipe only reads.
    if (!has(r->notices, "CONSOLE startup axis node=2 lane=1 attached; motion_allowed=1, nothing sent"))
        std::fprintf(stderr, "notices: %s\n", r->notices.c_str());
    CHECK(has(r->notices, "CONSOLE startup axis node=1 lane=0 attached; motion_allowed=1, nothing sent") &&
          has(r->notices, "CONSOLE startup axis node=2 lane=1 attached; motion_allowed=1, nothing sent"));
    CHECK(r->console.hasAxis(1) && r->console.hasAxis(2) && s->placements == 2 && !s->refusals);
    CHECK(!has(r->notices, "reason=memory"));
    CHECK(r->live->console().motionForAxis(2) == &s->axes[1]->motion);
    // Placing, opening and attaching sent nothing; the attachments stay quiet in the following passes.
    const size_t quiet = r->driver.requests.size();
    r->notices.clear();
    r->turns(200);
    CHECK(r->driver.requests.size() == quiet && r->notices.empty());
    // Node 2 at power-up reads 8037 in mode 0, which no measured release row admits: the release reads it and
    // writes nothing. As on the bench, select mode 1 (the power-up report's measured select), then release (row 1,
    // the one word 0006). Neither is motion to the startup gate.
    const size_t direct = r->driver.requests.size();
    reply = r->command("@8 motor-release 2", 1500);
    CHECK(has(reply, "\"result\":\"accepted\"") && has(reply, "\"outcome\":\"INVALIDATED\"") &&
          has(reply, "a measured row's report in another mode"));
    CHECK(r->downloadsFrom(direct) == 0 && r->driver.drives[1].status == 0x8037 && r->driver.drives[1].mode == 0);
    freeResult(*r, reply, 9);
    releaseFromPowerUp(*r, 10);
    // Raw `T` routes stay refused while startup is engaged; a placed axis does not change that.
    CHECK(E::startupBenchRefusal(r->live->console().startupEngaged(), 'T', true));
    // A drive boot-up: the recipe checks node 2 again and holds it, then wants an acknowledgement. The console
    // axis follows the new session without one, so a drive that powers up enabled can be released, while
    // `enable 2` stays refused until `startup ack 1`.
    r->notices.clear();
    const size_t beforeBoot = r->driver.requests.size();
    M::Frame boot = frame(0x702, 1);
    boot.data[0] = 0;
    r->driver.push(boot);
    Drive& two = r->driver.drives[1];
    two.status = 0x8037; // The power-up report again.
    two.mode = 0;
    two.monitor = 1;
    two.lastWord = 0;
    for (unsigned i = 0; i < 40000 && !s->recipe.busy(); ++i)
        r->turn();
    CHECK(s->recipe.busy());
    s->settle();
    if (s->recipe.report(1).outcome != E::StartupOutcome::ACK_REQUIRED)
        std::fprintf(stderr, "lane 1 after boot-up: outcome %u\n", unsigned(s->recipe.report(1).outcome));
    CHECK(s->recipe.report(1).outcome == E::StartupOutcome::ACK_REQUIRED && !s->recipe.allowsMotion(1));
    if (!has(r->notices, "CONSOLE startup axis node=2 lane=1 attached; motion_allowed=0, nothing sent"))
        std::fprintf(stderr, "notices: %s\n", r->notices.c_str());
    CHECK(has(r->notices, "CONSOLE startup axis node=2 lane=1 attached; motion_allowed=0, nothing sent"));
    CHECK(r->live->console().motionForAxis(2) == &s->axes[1]->motion && s->axes[1]->motion.current());
    CHECK(r->downloadsFrom(beforeBoot) == 0); // The recheck reads; the reattachment sends nothing.
    size_t first = r->driver.requests.size();
    reply = r->command("@20 enable 2", 600);
    if (!has(reply, "startup_check_required"))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "startup_check_required") && r->downloadsFrom(first) == 0);
    releaseFromPowerUp(*r, 30);
    CHECK(has(r->command("@40 startup ack 1", 20), "\"ok\":true") && s->recipe.allowsMotion(1));
    first = r->driver.requests.size();
    reply = r->command("@41 enable 2", 1500);
    if (!has(reply, "\"result\":\"accepted\""))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"result\":\"accepted\"") && !has(reply, "startup_check_required") &&
          r->downloadsFrom(first) >= 1);
    // Node 1's lane needed no acknowledgement: its axis stayed attached through node 2's boot-up.
    CHECK(s->recipe.allowsMotion(0) && r->live->console().motionForAxis(1) == &s->axes[0]->motion);
    freeResult(*r, reply, 42);
    // Moves and velocity still need an arming, which startup refuses: a startup axis names no arming reads.
    CHECK(has(r->command("@43 useaddr 2", 20), "\"ok\":true"));
    // A move is refused by the console's own prerequisites (no arming named the axis units or reference), a
    // velocity by the bench's arming gate; nothing is sent.
    const char* const intent[] = {"@44 speed 6", "@45 accel 200", "@46 decel 200"};
    for (const char* line : intent)
        CHECK(has(r->command(line, 20), "\"ok\":true"));
    first = r->driver.requests.size();
    CHECK(has(r->command("@50 moveby 10 steps", 200), "\"ok\":false") && r->downloadsFrom(first) == 0);
    reply = r->command("@51 velocity 6 rpm native 1000 configured normal", 200);
    CHECK(has(reply, "arming_reads_replaced_arm_again") && r->downloadsFrom(first) == 0);
    // As after an enable-only arming, a console stop needs the budgets that a move or velocity arming names: it is
    // refused before anything is sent.
    reply = r->command("@52 stop 2", 200);
    CHECK(has(reply, "explicit fresh stop policy") && r->downloadsFrom(first) == 0);
    wholeLines(r->uart.output);
}
// The S2 heap holds one startup axis beside the recipe and the console (2026-12-11 target sizes: BenchStartup 5,448
// bytes and 12,016 bytes of axis blocks per node, against 21 to 27 KB free after `o` on images K and M). The first
// table node takes it; the operator's selection moves it to another node once the axis holding it is idle. Nothing
// is sent, and a refused node reports once.
void testStartupAxisSelection() {
    scenario = "startup axis selection";
    const auto count = [](const std::string& text, const char* needle) {
        unsigned n = 0;
        for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1))
            ++n;
        return n;
    };
    std::unique_ptr<Rig> r(new Rig(false));
    std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r));
    r->open();
    std::unique_ptr<StartupAxes> s(new StartupAxes(*r, 1));
    r->driver.drives[1].releaseWords = true;
    CHECK(has(r->command("@1 startup start continue", 100), "\"ok\":true"));
    const size_t beforeStartup = r->driver.requests.size();
    s->settle();
    // No selection: table order. Node 1 is attached; node 2 is refused once, then tried again each second
    // (1,000 turns) without another line.
    CHECK(r->console.hasAxis(1) && !r->console.hasAxis(2));
    CHECK(has(r->notices, "CONSOLE startup axis node=1 lane=0 attached; motion_allowed=1, nothing sent"));
    r->turns(3000);
    CHECK(count(r->notices, "CONSOLE startup axis node=2 refused reason=memory; nothing sent\n") == 1);
    CHECK(s->refusals >= 3 && r->downloadsFrom(beforeStartup) == 0);
    std::string reply = r->command("@2 motor-release 2", 50);
    CHECK(has(reply, "runtime_axis_lane_unavailable"));
    // Selecting node 2 gives node 1's idle axis back and attaches node 2; the blocks moved, no frame did.
    r->notices.clear();
    const size_t beforeSelect = r->driver.requests.size();
    reply = r->command("@3 useaddr 2", 20);
    if (!has(reply, "\"ok\":true"))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"ok\":true"));
    r->turns(20);
    if (!has(r->notices, "CONSOLE startup axis node=2 lane=1 attached; motion_allowed=1, nothing sent"))
        std::fprintf(stderr, "notices: %s\n", r->notices.c_str());
    CHECK(has(r->notices, "CONSOLE startup axis node=1 detached for node=2 reason=memory; nothing sent\n") &&
          has(r->notices, "CONSOLE startup axis node=2 lane=1 attached; motion_allowed=1, nothing sent"));
    CHECK(!r->console.hasAxis(1) && r->console.hasAxis(2) && !r->live->console().motionForAxis(1) &&
          r->live->console().motionForAxis(2) == &s->axes[1]->motion);
    CHECK(r->driver.requests.size() == beforeSelect && s->heap.used.size() == 3);
    // Node 2 is released from its power-up report; node 1 has no axis now, and its retries stay quiet.
    releaseFromPowerUp(*r, 10);
    r->notices.clear();
    r->turns(3000);
    CHECK(!has(r->notices, "node=1 refused") && !r->console.hasAxis(1));
    // A retained result holds the selected axis: selecting node 1 then refuses it once, sends nothing and gives
    // node 2's axis back only after `release`.
    reply = r->command("@20 mode 2 1", 1500);
    CHECK(has(reply, "\"result\":\"accepted\""));
    r->notices.clear();
    const size_t beforeHeld = r->driver.requests.size();
    CHECK(has(r->command("@22 useaddr 1", 20), "\"ok\":true"));
    r->turns(20);
    CHECK(count(r->notices, "CONSOLE startup axis node=1 refused reason=memory; nothing sent\n") == 1);
    CHECK(r->console.hasAxis(2) && !r->console.hasAxis(1) && r->driver.requests.size() == beforeHeld);
    CHECK(has(r->command("@24 result " + startupResultId(reply), 20), "\"outcome\":\"OBSERVED\"") &&
          r->console.hasAxis(2) && r->driver.requests.size() == beforeHeld);
    freeResult(*r, reply, 23);
    r->turns(1100); // The refused node's next try, a second later.
    CHECK(has(r->notices, "CONSOLE startup axis node=2 detached for node=1 reason=memory; nothing sent\n") &&
          has(r->notices, "CONSOLE startup axis node=1 lane=0 attached; motion_allowed=1, nothing sent"));
    CHECK(r->console.hasAxis(1) && !r->console.hasAxis(2) && r->driver.requests.size() == beforeHeld);
    wholeLines(r->uart.output);
}

void testFailedStartupReplacement() {
    scenario = "pre-existing placement and failed startup replacement";
    std::unique_ptr<Rig> r(new Rig(false));
    std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r));
    r->open();
    std::unique_ptr<StartupAxes> s(new StartupAxes(*r, 1));
    for (auto& drive : r->driver.drives) {
        drive.mode = 1;
        drive.status = 0x8050;
        drive.monitor |= L::MONITOR_RELEASED;
    }
    CHECK(s->place(s.get(), 1));
    E::BenchAxis* const preexisting = s->axes[0];
    CHECK(has(r->command("@1 startup start continue", 20), "\"ok\":true"));
    s->settle();
    CHECK(s->recipe.allReleased() && !r->console.hasAxis(2));
    const size_t beforeEnd = r->driver.requests.size();
    CHECK(has(r->command("@2 startup end", 60), "\"ok\":true"));
    CHECK(r->console.hasAxis(1) && s->heap.used.size() == 3 && r->driver.requests.size() == beforeEnd);
    CHECK(r->console.console().motionForAxis(1) == &preexisting->motion);

    CHECK(has(r->command("@3 startup start continue", 20), "\"ok\":true"));
    s->settle();
    s->failNode = 2;
    r->notices.clear();
    const size_t before = r->driver.requests.size();
    const unsigned attempts = s->placements, released = s->heap.released;
    CHECK(has(r->command("@4 useaddr 2", 40), "\"ok\":true"));
    CHECK(has(r->notices, "CONSOLE startup axis node=2 refused reason=memory; node=1 detached, nothing sent\n"));
    CHECK(s->placements == attempts + 2 && s->heap.released == released + 3 && s->heap.used.empty());
    CHECK(!r->console.hasAxis(1) && !r->console.hasAxis(2) && !r->console.console().motionForAxis(1) &&
          !r->console.console().motionForAxis(2) && r->driver.requests.size() == before);

    // The old node can place again after its backoff. The failed selection may retry, but it may not yield it twice.
    r->notices.clear();
    const unsigned refused = s->refusals;
    r->turns(3200);
    CHECK(r->console.hasAxis(1) && !r->console.hasAxis(2) && s->heap.used.size() == 3 &&
          s->refusals > refused && s->heap.released == released + 3 && !has(r->notices, "detached") &&
          r->driver.requests.size() == before);
    s->failNode = 0;
    CHECK(has(r->command("@5 useaddr 1", 30), "\"ok\":true"));
    CHECK(has(r->command("@6 useaddr 2", 60), "\"ok\":true"));
    CHECK(!r->console.hasAxis(1) && r->console.console().motionForAxis(2) == &s->axes[1]->motion &&
          r->driver.requests.size() == before);
    wholeLines(r->uart.output);
}

void testStartupTransferGuards() {
    enum class Guard { FIXED, RECORD, ARMED, NAMED_STOP, BUSY };
    for (const Guard guard : {Guard::FIXED, Guard::RECORD, Guard::ARMED, Guard::NAMED_STOP, Guard::BUSY}) {
        scenario = "startup transfer guard";
        std::unique_ptr<Rig> r(new Rig(false));
        std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r));
        r->open();
        std::unique_ptr<StartupAxes> s(new StartupAxes(*r, 1));
        uint32_t trial = 0;
        if (guard == Guard::FIXED) {
            CHECK(r->console.attachAxis(1, r->axis1));
            s->failNode = 2;
        }
        if (guard == Guard::NAMED_STOP) {
            r->driver.drives[0].statusBits = true;
            enabled(*r, trial);
        }
        CHECK(has(r->command("@1 startup start continue", 20), "\"ok\":true"));
        s->settle();
        CHECK(r->console.hasAxis(1) && !r->console.hasAxis(2));
        E::BenchAxis* const first = s->axes[0];
        E::RecordSlot slot;
        L::RecordRefusal recordRefusal;
        if (guard == Guard::RECORD)
            CHECK(first->motion.loadRecord(fakePositionRecord(), recordRefusal, slot));
        if (guard == Guard::ARMED)
            first->armedTrial = 123; // Isolate this guard from the separately tested named stop budget.
        if (guard == Guard::NAMED_STOP) {
            CHECK(has(r->command("@2 host 0", 40), "\"ok\":true"));
            armed(*r, trial);
            r->release();
            CHECK(first->armedTrial);
            first->armedTrial = 0; // Leave the stop budget named while withdrawing motion evidence.
        }
        const unsigned released = s->heap.released, refused = s->refusals;
        const size_t sent = r->driver.requests.size();
        if (guard == Guard::BUSY) {
            L::ReadTarget selected, current;
            CHECK(r->live->device().target(1, selected) && r->firmware.app().select(selected));
            CHECK(r->live->device().target(0, current));
            C::SdoTransfer transfer;
            transfer.channel = current.channel;
            transfer.deadlineUs = r->uart.now + 100000;
            transfer.operation = transfer.request = r->one.beginOperation(transfer.deadlineUs, r->uart.now);
            transfer.step = 1;
            transfer.index = 0x2100;
            transfer.direction = C::SdoDirection::UPLOAD;
            transfer.size = 2;
            transfer.responseTimeoutUs = 10000;
            CHECK(transfer.operation && r->one.admitPrepared(transfer, r->uart.now) == O::BusAdmission::ACCEPTED);
            CHECK(r->one.busy() && r->console.axisHeld(1));
            // Placement runs before this pending upload is serviced.
            s->follow(r->uart.now);
        } else {
            CHECK(has(r->command("@3 useaddr 2", 40), "\"ok\":true"));
        }
        CHECK(s->refusals == refused + 1 && s->heap.released == released && r->console.hasAxis(1) &&
              !r->console.hasAxis(2) && r->driver.requests.size() == sent);
        if (guard == Guard::RECORD) {
            E::RecordView view;
            CHECK(first->motion.showRecord(slot, view) && view.record.position.maximumDistance == 100);
        }
        if (guard == Guard::NAMED_STOP) {
            CHECK(has(r->command("@4 stop 1 normal", 4000), "\"command\":\"stop\",\"ok\":true"));
            CHECK(sentFrom(*r, sent, HALT_WORD) == 1);
        }
    }
}
// 2026-12-14 (image S, c72ffd33, backlog S69): after `startup start continue`, `mode 2 1` was admitted and about
// 110 ms later ended INVALIDATED, "the owner refused a prerequisite read", with nothing sent. `mode 2 1` again and,
// on node 1, `mode 1 1` ended the same way, while `motor-release 2` and `read state` between them passed. Both drives
// sent their producer heartbeat each second, and each refused line came 514 to 901 ms after its node's last
// heartbeat. `startup start` capped the host evidence age at its 500 ms passive window, and no reply to console work
// qualified ordinary SDO service on that image (Rig::s2OldShim), so that service lapsed 500 ms after each heartbeat
// and the owner refused ProbeMotion's own UNQUALIFIED prerequisite read (1001:00) as INVALID. Two fixes, each enough
// alone, checked here through main.cpp's receive timing and a one-second heartbeat with a mode select 100 ms and
// 600 ms after the heartbeat:
// - the shim's receive boundary at submit (the default s2Receive model) qualifies service with each reply;
// - the cap is its own setting and follows the 1017:00 producer time each check reads, 1.5 s for 1000 ms
//   (StartupChecks::begin), while a lane with no producer heartbeat keeps the 500 ms quiet cap, under which the old
//   image still refuses the late select; `startup age LANE MS` overrides the cap and `auto` returns to the rule.
void startupModeLate(bool oldShim, uint16_t heartbeatMs) {
    scenario = oldShim ? "startup axis mode late, old shim" : "startup axis mode late";
    std::unique_ptr<Rig> r(new Rig(false));
    std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r));
    r->open();
    r->s2Receive = true;
    r->s2OldShim = oldShim;
    r->heartbeatUs = 1000000;
    std::unique_ptr<StartupAxes> s(new StartupAxes(*r));
    // Both drives as on the bench: released (8050) in mode 1, with the producer time under test in 1017:00.
    for (Drive& d : r->driver.drives) {
        d.status = 0x8050;
        d.mode = 1;
        d.monitor = uint16_t(d.monitor | L::MONITOR_RELEASED);
        d.releaseWords = true;
        d.heartbeatTime = heartbeatMs;
    }
    CHECK(has(r->command("@1 startup start continue", 100), "\"ok\":true"));
    s->settle();
    CHECK(s->recipe.report(0).outcome == E::StartupOutcome::PASSED &&
          s->recipe.report(1).outcome == E::StartupOutcome::PASSED);
    CHECK(r->console.hasAxis(1) && r->console.hasAxis(2));
    const std::string automatic = heartbeatMs ? "\"age_source\":\"auto-heartbeat\",\"age_cap_us\":\"1500000\""
                                              : "\"age_source\":\"auto-quiet\",\"age_cap_us\":\"500000\"";
    for (unsigned lane = 0; lane < 2; ++lane) {
        const std::string show = r->command("@2 startup show " + std::to_string(lane), 60);
        if (!has(show, (automatic + ",\"age_set_ms\":0").c_str()))
            std::fprintf(stderr, "%s\n", show.c_str());
        CHECK(has(show, (automatic + ",\"age_set_ms\":0").c_str()) && has(show, "\"engaged\":true"));
    }
    // `mode NODE 1`, sent `offset` microseconds after the last heartbeat; its result is released. Returns whether the
    // select was observed; a refused one names the prerequisite read and sends nothing.
    const auto mode = [&r](unsigned node, uint64_t offset, unsigned id) {
        for (unsigned i = 0; i < 3000 && r->uart.now - (r->heartbeatDue - r->heartbeatUs) != offset; ++i)
            r->turn();
        CHECK(r->uart.now - (r->heartbeatDue - r->heartbeatUs) == offset);
        const size_t first = r->driver.requests.size();
        const std::string reply =
            r->command("@" + std::to_string(id) + " mode " + std::to_string(node) + " 1", 1500);
        CHECK(has(reply, "\"result\":\"accepted\""));
        for (size_t i = first; i < r->driver.requests.size(); ++i)
            CHECK(r->driver.requests[i].id == 0x600 + node);
        const bool observed = has(reply, "\"command\":\"mode\",\"ok\":true") && has(reply, "\"outcome\":\"OBSERVED\"");
        if (!observed) {
            if (!has(reply, "the owner refused a prerequisite read"))
                std::fprintf(stderr, "%s\n", reply.c_str());
            CHECK(has(reply, "\"outcome\":\"INVALIDATED\"") && has(reply, "the owner refused a prerequisite read"));
            CHECK(r->downloadsFrom(first) == 0);
        }
        freeResult(*r, reply, id + 1);
        return observed;
    };
    CHECK(mode(2, 100000, 20));
    if (!oldShim || heartbeatMs) {
        CHECK(mode(2, 600000, 22));
        CHECK(mode(1, 600000, 24));
        wholeLines(r->uart.output);
        return;
    }
    // The old image under the quiet cap: refused late in the heartbeat period, until an explicit cap covers it.
    CHECK(!mode(2, 600000, 22));
    std::string reply = r->command("@30 startup age 1 2000", 60);
    CHECK(has(reply, "\"ok\":true,\"axis\":1,\"age_set_ms\":2000,\"age_source\":\"set\",\"age_cap_us\":\"2000000\""));
    CHECK(has(r->command("@31 startup show 0", 60), "\"age_source\":\"auto-quiet\",\"age_cap_us\":\"500000\""));
    CHECK(mode(2, 600000, 32));
    CHECK(!mode(1, 600000, 34));
    CHECK(has(r->command("@36 startup age 1 0", 60), "\"ok\":false") &&
          has(r->command("@37 startup age 1 100001", 60), "\"ok\":false") &&
          has(r->command("@38 startup age 2 auto", 60), "\"ok\":false"));
    reply = r->command("@39 startup age 1 auto", 60);
    CHECK(has(reply, "\"ok\":true,\"axis\":1,\"age_set_ms\":0,\"age_source\":\"auto-quiet\",\"age_cap_us\":\"500000\""));
    CHECK(!mode(2, 600000, 40));
    // An explicit cap is RAM-only policy and survives a new `startup start`.
    CHECK(has(r->command("@42 startup age 1 2000", 60), "\"ok\":true"));
    CHECK(has(r->command("@43 startup start continue", 100), "\"ok\":true"));
    s->settle();
    CHECK(has(r->command("@44 startup show 1", 60),
              "\"age_source\":\"set\",\"age_cap_us\":\"2000000\",\"age_set_ms\":2000"));
    CHECK(mode(2, 600000, 45));
    wholeLines(r->uart.output);
}
void testStartupAxisModeLateInHeartbeat() {
    startupModeLate(false, 0);   // The receive boundary at submit alone.
    startupModeLate(true, 1000); // The heartbeat-derived cap alone.
    startupModeLate(true, 0);    // Neither: the quiet cap still refuses; `startup age` decides.
}
// Backlog S70 (2026-12-14): checked startup had no exit; on the S2 the raw letters and `T` routes stayed refused
// startup-policy until an MCU reset. `startup end` leaves it once every controlled lane has current released evidence
// and nothing is held, queued or retained. It sends nothing and enables nothing, gives each lane its earlier
// evidence-age cap back, keeps the reports readable, and the S2 console gives the startup-placed, never-armed axes'
// blocks back to the heap. Refusals name their reason and change nothing.
void testStartupEnd() {
    scenario = "startup end";
    std::unique_ptr<Rig> r(new Rig(false));
    std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r));
    r->open();
    std::unique_ptr<StartupAxes> s(new StartupAxes(*r));
    // Node 1 released in mode 1; node 2 as after power-up, operation enabled (8037) in mode 0.
    Drive& one = r->driver.drives[0];
    one.status = 0x8050;
    one.mode = 1;
    one.monitor = uint16_t(one.monitor | L::MONITOR_RELEASED);
    r->driver.drives[1].releaseWords = true;
    E::ProbeConsole& console = r->live->console();
    const auto cap = [&r](unsigned slot) { return r->services.node(uint8_t(slot))->maximumEvidenceAgeUs; };
    const auto refused = [&r](const std::string& line, const char* reason) {
        const size_t first = r->driver.requests.size();
        const std::string reply = r->command(line, 60);
        if (!has(reply, reason))
            std::fprintf(stderr, "%s: %s\n", line.c_str(), reply.c_str());
        CHECK(has(reply, "\"ok\":false") && has(reply, reason) && r->driver.requests.size() == first);
    };
    refused("@1 startup end", "startup_not_engaged");
    CHECK(cap(0) == UINT64_MAX && cap(1) == UINT64_MAX);
    CHECK(has(r->command("@2 startup start continue", 20), "\"ok\":true") && s->recipe.busy());
    CHECK(cap(0) == 500000 && cap(1) == 500000);
    refused("@3 startup end", "startup_busy");
    s->settle();
    CHECK(s->recipe.report(0).outcome == E::StartupOutcome::PASSED &&
          s->recipe.report(1).outcome == E::StartupOutcome::PASSED);
    CHECK(r->console.hasAxis(1) && r->console.hasAxis(2) && s->heap.used.size() == 6);
    // Node 2 stands enabled: no released evidence.
    CHECK(!s->recipe.allReleased());
    refused("@4 startup end", "release_unproven");
    // A retained result holds the console.
    std::string reply = r->command("@5 mode 2 1", 1500);
    CHECK(has(reply, "\"command\":\"mode\",\"ok\":true"));
    refused("@6 startup end", "operation_retained");
    freeResult(*r, reply, 7);
    // Owner work in flight: `read state` admitted, its reads not yet answered. The console takes no second line
    // meanwhile, so the end is asked of ProbeConsole directly, as the line would.
    CHECK(has(r->command("@8 useaddr 2", 60), "\"ok\":true"));
    const size_t mark = r->uart.output.size();
    r->send("@18 read state");
    for (unsigned i = 0; i < 20 && !r->firmware.owner().resources().active; ++i)
        r->turn();
    CHECK(r->firmware.owner().resources().active);
    const size_t inFlight = r->driver.requests.size();
    CHECK(std::string(console.endStartup(r->firmware.owner().lastTimeUs())) == "owner_busy");
    CHECK(console.startupEngaged() && cap(0) == 500000 && cap(1) == 500000);
    r->turns(600);
    CHECK(has(r->uart.output.substr(mark), "\"outcome\":\"SUCCESS\""));
    CHECK(r->downloadsFrom(inFlight) == 0);
    freeResult(*r, r->uart.output.substr(mark), 19);
    // Released through the console; the release withdraws the evidence the recipe read, so it is still refused.
    reply = r->command("@9 motor-release 2", 1500);
    CHECK(has(reply, "\"command\":\"motor-release\",\"ok\":true") && r->driver.drives[1].lastWord == 0x0006);
    freeResult(*r, reply, 10);
    refused("@11 startup end", "release_unproven");
    CHECK(console.startupEngaged() && cap(0) == 500000 && cap(1) == 500000);
    // The operator path: check again, then end within the per-axis budget.
    CHECK(has(r->command("@12 startup start continue", 20), "\"ok\":true"));
    s->settle();
    CHECK(s->recipe.allReleased());
    r->notices.clear();
    const size_t beforeEnd = r->driver.requests.size();
    const size_t eventsBefore = s->events.size();
    reply = r->command("@13 startup end", 60);
    CHECK(has(reply, "\"command\":\"startup\",\"ok\":true"));
    CHECK(!console.startupEngaged() && cap(0) == UINT64_MAX && cap(1) == UINT64_MAX);
    const E::ApplicationEvent* ended = s->events.event(s->events.size() - 1);
    CHECK(s->events.size() == eventsBefore + 1 && ended && ended->kind == E::ApplicationEventKind::STARTUP &&
          ended->channel == E::APPLICATION_EVENT_BUS && ended->detail == 2);
    // Both startup-placed axes go back to the heap, one notice each; nothing is sent.
    r->turns(20);
    if (!has(r->notices, "CONSOLE startup ended; node=2 detached, nothing sent\n"))
        std::fprintf(stderr, "notices: %s\n", r->notices.c_str());
    CHECK(has(r->notices, "CONSOLE startup ended; node=1 detached, nothing sent\n") &&
          has(r->notices, "CONSOLE startup ended; node=2 detached, nothing sent\n"));
    CHECK(!r->console.hasAxis(1) && !r->console.hasAxis(2) && s->heap.used.empty());
    // The reports stay readable; the raw bench input is the bench's again.
    reply = r->command("@14 startup show 1", 60);
    CHECK(has(reply, "\"engaged\":false") && has(reply, "\"outcome\":\"passed\"") && has(reply, "\"released\":true") &&
          has(reply, "\"age_source\":\"none\",\"age_cap_us\":\"18446744073709551615\""));
    CHECK(!E::startupBenchRefusal(console.startupEngaged(), 'T', true) &&
          !E::startupBenchRefusal(console.startupEngaged(), 'u'));
    refused("@15 startup end", "startup_not_engaged");
    CHECK(r->driver.requests.size() == beforeEnd);
    // `startup start` runs every check again and places the axes again; they go back at the next end.
    CHECK(has(r->command("@16 startup start continue", 20), "\"ok\":true") && console.startupEngaged());
    CHECK(cap(0) == 500000 && cap(1) == 500000);
    s->settle();
    CHECK(s->recipe.report(0).outcome == E::StartupOutcome::PASSED &&
          s->recipe.report(1).outcome == E::StartupOutcome::PASSED && s->recipe.allReleased());
    CHECK(r->console.hasAxis(1) && r->console.hasAxis(2) && s->heap.used.size() == 6);
    CHECK(has(r->command("@17 startup end", 60), "\"ok\":true") && !console.startupEngaged());
    r->turns(20);
    CHECK(!r->console.hasAxis(1) && !r->console.hasAxis(2) && s->heap.used.empty());
    // No startup policy is left: a drive boot-up starts no recheck, no acknowledgement gate and no stop of the
    // other axis, and sends nothing. As on a console that never engaged startup, the boot-up leaves the node's SDO
    // route unresolved until the bench's `y`/`z` marker reopens it; a later `startup start` would report it.
    const size_t beforeBoot = r->driver.requests.size();
    M::Frame boot = frame(0x702, 1);
    boot.data[0] = 0;
    r->driver.push(boot);
    r->turns(2000);
    CHECK(!s->recipe.busy() && !r->console.hasAxis(1) && !r->console.hasAxis(2));
    CHECK(r->driver.requests.size() == beforeBoot && r->services.unresolved(1) && !r->services.unresolved(0));
    // A recipe attached with attachStartup has no release callback and stays for the console's life.
    CHECK(console.startupKeeps() && std::string(r->live->closeRefusal()) == "startup");
    wholeLines(r->uart.output);
}
// Backlog S63 (image P, 2026-12-11; fix 2026-12-15): after a drive boot-up the recheck waited without a word while a
// retained `read state` result held the read context, which it never consumes. `startup show AXIS wait` names the wait and
// its age in ms; `release ID` of that result lets the recheck proceed.
unsigned long long waitMs(const std::string& reply) {
    const size_t at = reply.find("\"wait_ms\":");
    CHECK(at != std::string::npos);
    return at == std::string::npos ? 0 : std::strtoull(reply.c_str() + at + 10, nullptr, 10);
}
void testStartupWaitNamesRetainedRead() {
    scenario = "startup wait";
    std::unique_ptr<Rig> r(new Rig(false));
    std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r));
    r->open();
    std::unique_ptr<StartupAxes> s(new StartupAxes(*r));
    CHECK(has(r->command("@1 startup start continue", 20), "\"ok\":true"));
    // The passive window that `heard` covers: 500 ms, shorter than a 1000 ms producer heartbeat.
    std::string reply = r->command("@2 startup show 1 wait", 20);
    CHECK(has(reply, "\"busy\":true,\"outcome\":\"pending\",\"wait\":\"passive\"") && has(reply, "\"passive_ms\":500"));
    s->settle();
    reply = r->command("@3 startup show 1 wait", 20);
    CHECK(has(reply, "\"busy\":false") && has(reply, "\"wait\":\"none\",\"wait_ms\":0,\"passive_ms\":500"));
    CHECK(has(r->command("@4 useaddr 2", 60), "\"ok\":true"));
    const std::string held = r->command("@5 read state", 600);
    CHECK(has(held, "\"outcome\":\"SUCCESS\"") && has(held, "\"operation_id\":"));
    const size_t beforeBoot = r->driver.requests.size();
    M::Frame boot = frame(0x702, 1);
    boot.data[0] = 0;
    r->driver.push(boot);
    for (unsigned i = 0; i < 40000 && !s->recipe.busy(); ++i)
        r->turn();
    CHECK(s->recipe.busy());
    reply = r->command("@6 startup show 1 wait", 20);
    if (!has(reply, "\"wait\":\"read_context\""))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"busy\":true") && has(reply, "\"wait\":\"read_context\""));
    const unsigned long long first = waitMs(reply);
    const std::string activity = r->command("@4294967295 startup show 1 activity", 60);
    CHECK(activity.size() < E::ProbeConsole::RECORD_CAPACITY && activity.back() == '\n');
    const size_t id = held.find("\"operation_id\":");
    CHECK(has(activity, "\"wait\":\"read_context\"") && has(activity, "\"read_id\":"));
    CHECK(has(activity, "\"retained\":true,") &&
          activity.find(held.substr(id, held.find_first_of(",}", id) - id) + "}") != std::string::npos);
    r->turns(1000);
    reply = r->command("@7 startup show 1 wait", 20);
    CHECK(has(reply, "\"wait\":\"read_context\"") && waitMs(reply) >= first + 1000);
    // Waiting reads nothing; the other lane has nothing to wait for.
    CHECK(s->recipe.busy() && r->driver.requests.size() == beforeBoot);
    CHECK(has(r->command("@8 startup show 0 wait", 20), "\"wait\":\"none\",\"wait_ms\":0"));
    freeResult(*r, held, 9);
    s->settle();
    CHECK(!s->recipe.busy() && r->downloadsFrom(beforeBoot) == 0);
    reply = r->command("@10 startup show 1 wait", 20);
    CHECK(has(reply, "\"busy\":false") && has(reply, "\"wait\":\"none\",\"wait_ms\":0"));
    wholeLines(r->uart.output);
}
// Image X (S2 bench, 2026-12-15, .build/c1210/735-pcx2): node 2 was powered off during `startup start continue`, then
// switched on. While it was off, four timed-out uploads retained exactly the four listed marker objects on its route:
// the recipe's probe (1000:00), the owner's timeout marker (1018:01) and two supervisor presence probes (1018:02,
// 1018:03). Four fit the retained pairs, so nothing refused reuse, and the boot-up kept them. The recheck then found
// no admissible marker and waited out its 10 s budget at every `startup start continue`; `startup end` was refused
// release_unresolved and `reuse accept` refused, since nothing was refused. The check now ends at once and names the
// cause, and `reuse accept` takes the policy's step on such a route.
// Backlog S73 (2026-12-16): an observed boot-up retires the pairs retained before it when no frame of the route is in
// local TX, since a reset SDO server cannot answer a request sent before its boot-up (CiA 301). With the boot-up the
// recheck sends a listed marker and ends ack_required with no reuse line. Without one (bootUp false: node 2 answers
// on heartbeats alone) the pairs stay, and the check ends marker_unavailable with the explicit way back.
void testStartupMarkersExhausted(bool bootUp) {
    scenario = bootUp ? "startup markers exhausted, boot-up" : "startup markers exhausted";
    std::unique_ptr<Rig> r(new Rig(false));
    std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r, true)); // With supervisor repair, as on the S2.
    r->open();
    std::unique_ptr<StartupAxes> s(new StartupAxes(*r));
    for (unsigned i = 0; i < 2; ++i) {
        Drive& drive = r->driver.drives[i];
        drive.status = 0x8050;
        drive.mode = 1;
        drive.monitor = uint16_t(drive.monitor | L::MONITOR_RELEASED);
    }
    const auto toNode2 = [&r](size_t first) {
        std::string objects;
        for (size_t i = first; i < r->driver.requests.size(); ++i) {
            const M::Frame& f = r->driver.requests[i];
            if (f.id != 0x602)
                continue;
            char text[24];
            std::snprintf(text, sizeof text, "%02x %04x:%02x;", unsigned(f.data[0]), unsigned(f.data[1] | f.data[2] << 8),
                          unsigned(f.data[3]));
            objects += text;
        }
        return objects;
    };
    CHECK(has(r->command("@1 startup start continue", 20), "\"ok\":true"));
    s->settle();
    CHECK(s->recipe.report(1).outcome == E::StartupOutcome::PASSED);
    Drive& two = r->driver.drives[1];
    two.off = true;
    const size_t offMark = r->driver.requests.size();
    CHECK(has(r->command("@2 startup start continue", 20), "\"ok\":true"));
    s->settle();
    CHECK(s->recipe.report(1).outcome == E::StartupOutcome::UNAVAILABLE && r->services.unresolved(1));
    const auto binding = r->services.channel(1)->binding;
    auto& owner = r->firmware.owner();
    CHECK(!owner.markerPairsExhausted(binding)); // The first timeout still leaves usable pairs.
    CHECK(!r->services.drainPairExcluded(C::SdoClient::CHANNELS, 0x1000, 0));
    // The earlier successful configuration read ended with 1200:02. It was never
    // timed out, but as the last completed pair it cannot itself be the marker.
    // Inspect alternate lists without advancing the owner or sending either read.
    O::SdoReuse original;
    CHECK(owner.sdoReuse(binding, original));
    auto list = original;
    list.markerCount = 1;
    list.markers[0].index = 0x1200;
    list.markers[0].subindex = 2;
    CHECK(owner.setSdoReuse(binding, list, owner.lastTimeUs()) && owner.markerPairsExhausted(binding));
    list.markerCount = 2;
    list.markers[1] = original.markers[3];
    CHECK(owner.setSdoReuse(binding, list, owner.lastTimeUs()) && !owner.markerPairsExhausted(binding));
    CHECK(owner.setSdoReuse(binding, original, owner.lastTimeUs()) && r->services.unresolved(1));
    // A console read on node 1 is retained, as on the bench; the recheck waits for its read context.
    CHECK(has(r->command("@3 useaddr 1", 60), "\"ok\":true"));
    const std::string held = r->command("@4 read state", 600);
    CHECK(has(held, "\"outcome\":\"SUCCESS\""));
    r->turns(70000);
    const std::string offTraffic = toNode2(offMark);
    if (offTraffic != "40 1000:00;80 1000:00;40 1018:01;80 1018:01;40 1018:02;80 1018:02;40 1018:03;80 1018:03;")
        std::fprintf(stderr, "node 2 off: %s\n", offTraffic.c_str());
    CHECK(offTraffic == "40 1000:00;80 1000:00;40 1018:01;80 1018:01;40 1018:02;80 1018:02;40 1018:03;80 1018:03;");
    CHECK(r->services.unresolved(1) && !r->services.reuseRefused(1));
    // Exactly four pairs fill the history without overflowing it. Reading either diagnostic
    // must not reopen the route, consume a marker or involve the other drive.
    CHECK(r->services.drainPairExcluded(1, 0x1000, 0));
    for (uint8_t sub = 1; sub <= 3; ++sub)
        CHECK(r->services.drainPairExcluded(1, 0x1018, sub));
    CHECK(!r->services.drainPairExcluded(1, 0x1018, 0));
    CHECK(owner.markerPairsExhausted(binding) && !owner.markerPairsExhausted(r->services.channel(0)->binding));
    auto other = binding;
    ++other.bindingGeneration;
    CHECK(!owner.markerPairsExhausted(other) && r->services.unresolved(1));
    two.off = false;
    if (bootUp) {
        // Switched on: boot-up without a heartbeat. The recheck starts and waits for the retained read.
        M::Frame boot = frame(0x702, 1);
        boot.data[0] = 0;
        r->driver.push(boot);
    } else {
        // Back with no boot-up observed: producer heartbeats only (node 1 sends them as well).
        r->heartbeatUs = 1000000;
    }
    const size_t onMark = r->driver.requests.size();
    for (unsigned i = 0; i < 40000 && !s->recipe.busy(); ++i)
        r->turn();
    CHECK(s->recipe.busy() && has(r->command("@5 startup show 1 wait", 20), "\"wait\":\"read_context\""));
    CHECK(owner.markerPairsExhausted(binding) == !bootUp);
    CHECK(toNode2(onMark).empty()); // Nothing goes to node 2 while the recheck waits for the read context.
    const size_t bootMark = r->driver.requests.size();
    freeResult(*r, held, 6);
    // Before the fix: wait=step until the 10 s cutoff.
    const uint64_t released = r->uart.now;
    for (unsigned i = 0; i < 40000 && s->recipe.busy(); ++i)
        r->turn();
    CHECK(!s->recipe.busy() && r->uart.now - released < 1000000);
    if (bootUp) {
        // The boot-up retired the four pairs: the recheck's own marker is the first listed object, and the rebooted
        // lane passes and waits for the acknowledgement. No reuse line is needed.
        const std::string traffic = toNode2(bootMark);
        if (traffic.compare(0, 11, "40 1000:00;") != 0 || traffic.find("80 ") != std::string::npos)
            std::fprintf(stderr, "node 2 after boot-up: %s\n", traffic.c_str());
        CHECK(traffic.compare(0, 11, "40 1000:00;") == 0 && traffic.find("80 ") == std::string::npos);
        if (s->recipe.report(1).outcome != E::StartupOutcome::ACK_REQUIRED)
            std::fprintf(stderr, "lane 1 outcome %u\n", unsigned(s->recipe.report(1).outcome));
        CHECK(s->recipe.report(1).outcome == E::StartupOutcome::ACK_REQUIRED && !s->recipe.report(1).markerUnavailable);
        CHECK(!r->services.unresolved(1) && r->services.requalifications(1) == 1);
        CHECK(has(r->command("@7 startup show 1 wait", 20), "\"marker_unavailable\":false"));
        // Lane 0's release evidence is older than its 10 s budget by now, so check both lanes again, as on the bench.
        CHECK(has(r->command("@8 startup start continue", 20), "\"ok\":true"));
        s->settle();
        CHECK(s->recipe.report(1).outcome == E::StartupOutcome::ACK_REQUIRED && !s->recipe.report(1).markerUnavailable);
        CHECK(has(r->command("@9 startup ack 1", 20), "\"ok\":true"));
        CHECK(r->downloadsFrom(bootMark) == 0); // Reads only.
        const std::string reply = r->command("@10 startup end", 60);
        if (!has(reply, "\"ok\":true"))
            std::fprintf(stderr, "%s\n", reply.c_str());
        CHECK(has(reply, "\"ok\":true") && !r->live->console().startupEngaged());
        wholeLines(r->uart.output);
        return;
    }
    CHECK(s->recipe.report(1).outcome == E::StartupOutcome::UNRESOLVED && s->recipe.report(1).markerUnavailable);
    std::string reply = r->command("@7 startup show 1 wait", 20);
    if (!has(reply, "\"outcome\":\"unresolved\",\"wait\":\"none\"") || !has(reply, "\"marker_unavailable\":true"))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"outcome\":\"unresolved\",\"wait\":\"none\"") && has(reply, "\"marker_unavailable\":true"));
    CHECK(has(r->command("@8 startup show 0 wait", 20), "\"marker_unavailable\":false"));
    CHECK(toNode2(bootMark).empty()); // No marker could go; nothing went.
    // Each further check ends the same way at once.
    CHECK(has(r->command("@9 startup start continue", 20), "\"ok\":true"));
    const uint64_t again = r->uart.now;
    s->settle();
    CHECK(r->uart.now - again < 2000000 && s->recipe.report(1).markerUnavailable && toNode2(bootMark).empty());
    CHECK(has(r->command("@10 startup end", 60), "release_unresolved"));
    // The explicit way back while the console stays engaged: reopen the route without a marker, which sends
    // nothing, then return to the marker policy and check again.
    CHECK(has(r->command("@11 useaddr 2", 60), "\"ok\":true"));
    // Drain the complete record through the fixture's bounded UART, including the last field.
    reply = r->command("@4294967295 reuse", 60);
    wholeLines(reply);
    CHECK(has(reply, "\"reuse_policy\":\"ACCEPTED_RISK_WITH_MARKER\""));
    CHECK(has(reply, "\"reuse_stopped\":false") && has(reply, "\"marker_pairs_exhausted\":true"));
    CHECK(r->services.unresolved(1) && toNode2(bootMark).empty());
    reply = r->command("@12 reuse nomarker", 60);
    wholeLines(reply);
    CHECK(has(reply, "\"reuse_policy\":\"ACCEPTED_RISK_WITHOUT_MARKER\""));
    CHECK(has(reply, "\"reuse_stopped\":false") && has(reply, "\"marker_pairs_exhausted\":true"));
    reply = r->command("@13 reuse accept", 20);
    if (!has(reply, "\"ok\":true"))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"ok\":true"));
    r->turns(20);
    CHECK(!r->services.unresolved(1) && toNode2(bootMark).empty());
    reply = r->command("@14 reuse marker", 60);
    wholeLines(reply);
    CHECK(has(reply, "\"reuse_policy\":\"ACCEPTED_RISK_WITH_MARKER\""));
    CHECK(has(reply, "\"marker_pairs_exhausted\":false") && !owner.markerPairsExhausted(binding));
    CHECK(has(r->command("@15 reuse accept", 20), "\"error\":\"refused\"")); // Open route: nothing to decide.
    CHECK(has(r->command("@16 startup start continue", 20), "\"ok\":true"));
    s->settle();
    // The rebooted lane passes its check and waits for the operator's acknowledgement.
    if (s->recipe.report(1).outcome != E::StartupOutcome::ACK_REQUIRED)
        std::fprintf(stderr, "lane 1 outcome %u\n", unsigned(s->recipe.report(1).outcome));
    CHECK(s->recipe.report(1).outcome == E::StartupOutcome::ACK_REQUIRED && !s->recipe.report(1).markerUnavailable);
    CHECK(has(r->command("@17 startup ack 1", 20), "\"ok\":true"));
    CHECK(r->downloadsFrom(bootMark) == 0); // Reads only.
    reply = r->command("@18 startup end", 60);
    if (!has(reply, "\"ok\":true"))
        std::fprintf(stderr, "%s\n", reply.c_str());
    CHECK(has(reply, "\"ok\":true") && !r->live->console().startupEngaged());
    wholeLines(r->uart.output);
}
// Backlog S74 (image X, 2026-12-15, runs 727 and 729): lane 0's check ended unavailable, and when the supervisor's
// repair reached node 1 again the S2 log recorded drive_reboot on channel 0, although no boot-up was seen and nothing
// showed a reboot (6064 kept 2100). Here node 2 is off during the first check and then answers, with
// no boot-up. Switched on at once, the owner's timeout marker finds it: the log names the return lane_returned. Left
// off until that marker times out too (S2 image Z, runs 792 and 796), the second miss belongs to the same outage and
// adds no event, and the later return is still lane_returned: each outage ends in exactly one lane_returned or
// drive_reboot (backlog S74, 2026-12-16; before, image Z logged no lane_returned). Only an observed boot-up is
// drive_reboot. Either way the lane is rechecked.
void testStartupLaneReturned(bool late) {
    scenario = late ? "startup lane lost twice" : "startup lane returned";
    std::unique_ptr<Rig> r(new Rig(false));
    std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r));
    r->open();
    std::unique_ptr<StartupAxes> s(new StartupAxes(*r));
    for (unsigned i = 0; i < 2; ++i) {
        Drive& drive = r->driver.drives[i];
        drive.status = 0x8050;
        drive.mode = 1;
        drive.monitor = uint16_t(drive.monitor | L::MONITOR_RELEASED);
    }
    Drive& two = r->driver.drives[1];
    two.off = true;
    r->heartbeatUs = 1000000; // Node 1's producer heartbeat; node 2 sends none while it is off.
    CHECK(has(r->command("@1 startup start continue", 20), "\"ok\":true"));
    for (unsigned i = 0; i < 40000 && s->recipe.report(1).outcome != E::StartupOutcome::UNAVAILABLE; ++i)
        r->turn();
    CHECK(s->recipe.report(1).outcome == E::StartupOutcome::UNAVAILABLE && !s->recipe.report(1).rebooted);
    const auto count = [&s](E::ApplicationEventKind kind) {
        unsigned n = 0;
        for (size_t i = 0; i < s->events.size(); ++i)
            n += s->events.event(i)->kind == kind && s->events.event(i)->channel == 1;
        return n;
    };
    const auto dump = [&s]() {
        for (size_t i = 0; i < s->events.size(); ++i)
            std::fprintf(stderr, "event %u %s channel %u\n", unsigned(i),
                         E::applicationEventName(s->events.event(i)->kind), unsigned(s->events.event(i)->channel));
    };
    if (late) {
        // The owner's timeout marker times out as well: a second miss in the same outage.
        for (unsigned i = 0; i < 3000 && !s->recipe.report(1).rebooted; ++i)
            r->turn();
        CHECK(s->recipe.report(1).rebooted);
        r->turns(5);
        if (count(E::ApplicationEventKind::PRESENCE_LOST) != 1)
            dump();
        CHECK(count(E::ApplicationEventKind::PRESENCE_LOST) == 1);
    }
    two.off = false;
    for (unsigned i = 0; i < 3000 && !s->recipe.report(1).rebooted; ++i)
        r->turn();
    CHECK(s->recipe.report(1).rebooted);
    for (unsigned i = 0; i < 3000 && !count(E::ApplicationEventKind::PRESENCE_RETURNED); ++i)
        r->turn();
    s->settle();
    CHECK(s->recipe.report(0).outcome == E::StartupOutcome::PASSED);
    size_t returned = E::APPLICATION_EVENT_CAPACITY, lost = E::APPLICATION_EVENT_CAPACITY;
    bool rebooted = false;
    for (size_t i = 0; i < s->events.size(); ++i) {
        const E::ApplicationEvent& event = *s->events.event(i);
        if (event.kind == E::ApplicationEventKind::LANE_RETURNED && event.channel == 1)
            returned = i;
        if (event.kind == E::ApplicationEventKind::PRESENCE_LOST && event.channel == 1)
            lost = i;
        rebooted |= event.kind == E::ApplicationEventKind::DRIVE_REBOOT;
    }
    if (count(E::ApplicationEventKind::LANE_RETURNED) != 1 || rebooted || count(E::ApplicationEventKind::PRESENCE_LOST) != 1)
        dump();
    // One loss, one return, after it, however many misses came between.
    CHECK(count(E::ApplicationEventKind::LANE_RETURNED) == 1 && lost < returned && !rebooted);
    CHECK(count(E::ApplicationEventKind::PRESENCE_LOST) == 1 && count(E::ApplicationEventKind::PRESENCE_RETURNED) == 1);
    const std::string line = "@2 log show " + std::to_string(returned);
    CHECK(has(r->command(line, 20), "\"event\":\"lane_returned\",\"at_us\""));
    // Switched on at once, the recheck passes and waits for the acknowledgement. Later, with no supervisor repair
    // here, the route stays quarantined after the second timeout, and the recheck ends unresolved.
    CHECK(s->recipe.report(1).outcome == (late ? E::StartupOutcome::UNRESOLVED : E::StartupOutcome::ACK_REQUIRED));
    wholeLines(r->uart.output);
}
// main.cpp's BenchStartup, placed by the console's first `startup` or `config` line and, since backlog S71, given
// back by the placement's release callback. The store reads nothing, so each new recipe reads the defaults; the
// expected fields are cleared, as StartupAxes clears them, so that the recipe passes on this fake's own values.
struct PlacedRecipe {
    struct Recipe {
        E::AxisSettingsStore store;
        E::AxisSettingsTable table;
        E::StartupChecks checks;
        Recipe(Rig& r, StartupAxes::Storage& storage)
            : store(storage.settings()), checks(r.firmware.app(), r.live->device(), r.firmware.owner(), r.services) {}
    };
    Rig& r;
    StartupAxes::Storage storage;
    E::ApplicationEventLog events;
    Recipe* recipe = nullptr;
    unsigned placed = 0, released = 0;
    explicit PlacedRecipe(Rig& rig) : r(rig) {}
    ~PlacedRecipe() { delete recipe; }
    // Each console gets the callbacks again, as consoleStorage() sets them for each placement.
    void install() { r.live->console().setStartupPlacement(this, place, release); }
    static bool place(void* context) {
        PlacedRecipe& p = *static_cast<PlacedRecipe*>(context);
        CHECK(!p.recipe); // The console asks only while it has none.
        p.recipe = new Recipe(p.r, p.storage);
        if (!p.r.live->console().attachStartup(p.recipe->checks, p.recipe->table, p.recipe->store, p.events,
                                                p.storage.events())) {
            delete p.recipe;
            p.recipe = nullptr;
            return false;
        }
        p.clearExpected();
        ++p.placed;
        return true;
    }
    // Directly in the table, not through `config set`, so that it is no pending edit; `config load` reads the
    // defaults again.
    void clearExpected() {
        for (E::AxisSettings& row : recipe->table.axes) {
            row.expectMode = row.expectRamps = row.expectInputs = row.expectHeartbeat = E::ExpectPolicy::OFF;
            row.expectRpdo = row.expectTpdo = E::ExpectPolicy::OFF;
            row.expectRpdoMask = row.expectTpdoMask = 0;
        }
    }
    static void release(void* context) {
        PlacedRecipe& p = *static_cast<PlacedRecipe*>(context);
        CHECK(p.recipe);
        delete p.recipe; // A later read through a console pointer is a use after free, which ASan reports.
        p.recipe = nullptr;
        ++p.released;
    }
};
// Backlog S71 (2026-12-14, image T, runs 652 and 659): after `startup end` the S2's `u` answered
// console=kept:startup, and about 5.5 KB stayed taken until the next MCU boot, because main.cpp never gave the placed
// recipe back. close() now gives an idle recipe back through the placement's release callback, before the console's
// own blocks, and sends nothing. An engaged or running recipe, or a startup-table edit not yet saved or reloaded,
// still keeps the console and names why.
void testStartupEndLetsConsoleClose() {
    scenario = "startup end lets the console close";
    const size_t consoleBytes = sizeof(E::ProbeDevice) + sizeof(E::ProbeConsole) + sizeof(E::BenchConsole);
    std::unique_ptr<PoolHeap> heap(new PoolHeap(consoleBytes + 3 * 64));
    const E::BenchAllocator allocator = heap->allocator();
    std::unique_ptr<Rig> r(new Rig(false, &allocator));
    std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r));
    r->open();
    std::unique_ptr<PlacedRecipe> p(new PlacedRecipe(*r));
    p->install();
    for (unsigned i = 0; i < 2; ++i) {
        Drive& drive = r->driver.drives[i];
        drive.status = 0x8050;
        drive.mode = 1;
        drive.monitor = uint16_t(drive.monitor | L::MONITOR_RELEASED);
    }
    E::BenchConsole* const first = r->live;
    CHECK(has(r->command("@99 startup show 0 activity", 60), "startup_not_attached"));
    CHECK(has(r->command("@98 startup show 0 activity extra", 60), "invalid_arguments"));
    CHECK(!p->placed && !p->recipe);
    // `startup show` places the recipe; one that was never engaged does not keep the console.
    CHECK(has(r->command("@1 startup show 0", 60), "\"engaged\":false") && p->placed == 1 && p->recipe);
    CHECK(!r->live->closeRefusal() && !r->live->console().startupKeeps());
    // A table edit exists only in the recipe: it keeps the console until `config load` (or `config save`) settles it.
    CHECK(has(r->command("@2 config set 0 rpm 100", 20), "\"pending\":true"));
    CHECK(std::string(E::BenchConsole::close(r->live)) == "config" && r->live == first && !p->released);
    CHECK(has(r->command("@3 config load", 20), "\"ok\":true") && !r->live->closeRefusal());
    CHECK(has(r->command("@4 config defaults", 20), "\"pending\":true"));
    CHECK(std::string(r->live->closeRefusal()) == "config");
    CHECK(has(r->command("@5 config load", 20), "\"ok\":true") && !r->live->closeRefusal());
    p->clearExpected();
    // Running, then engaged: the recipe stays.
    CHECK(has(r->command("@6 startup start continue", 20), "\"ok\":true") && p->recipe->checks.busy());
    CHECK(std::string(E::BenchConsole::close(r->live)) == "startup" && r->live == first && !p->released);
    for (unsigned i = 0; i < 40000 && p->recipe->checks.busy(); ++i)
        r->turn();
    r->turns(5);
    CHECK(!p->recipe->checks.busy() && p->recipe->checks.allReleased() && r->live->console().startupEngaged());
    CHECK(std::string(r->live->closeRefusal()) == "startup");
    CHECK(has(r->command("@7 startup age 0 2500", 20), "\"age_set_ms\":2500"));
    CHECK(has(r->command("@8 startup end", 60), "\"ok\":true") && !r->live->console().startupEngaged());
    r->turns(20);
    // Ended and idle: the recipe goes back first, then the console's three blocks; nothing is sent.
    const size_t sent = r->driver.requests.size();
    CHECK(!r->live->closeRefusal() && lanes->runtime.idle());
    CHECK(!E::BenchConsole::close(r->live) && !r->live && p->released == 1 && !p->recipe);
    r->runtime = nullptr; // main.cpp's espCanDetach.
    CHECK(heap->used.empty());
    r->turns(50);
    CHECK(r->driver.requests.size() == sent);
    // The next console places a new recipe on its first `startup` line. It reads the store again and has no
    // report and no `startup age` setting of the old one.
    r->live = E::BenchConsole::place(r->firmware, r->services, allocator);
    CHECK(r->live && r->live->attachRoute(r->route) && r->live->open(1000000));
    std::unique_ptr<RuntimeLanes> reopened(new RuntimeLanes(*r));
    p->install();
    const std::string shown = r->command("@1 startup show 0", 60);
    CHECK(p->placed == 2 && has(shown, "\"engaged\":false") && has(shown, "\"age_set_ms\":0") &&
          has(shown, "\"mismatch_count\":0"));
    CHECK(!r->live->closeRefusal() && !E::BenchConsole::close(r->live) && p->released == 2 && heap->used.empty());
    r->runtime = nullptr;
    CHECK(r->driver.requests.size() == sent);
    wholeLines(r->uart.output);
}
// A pending controller cause can outlive the console (S59). A scheduled restart needs
// the executor even in the turn before the supervisor sees the cause.
void testCloseWithControllerEpisode() {
    scenario = "console close with and without a scheduled restart";
    const size_t bytes = sizeof(E::ProbeDevice) + sizeof(E::ProbeConsole) + sizeof(E::BenchConsole);
    PoolHeap heap(bytes + 3 * 64);
    const E::BenchAllocator allocator = heap.allocator();
    std::unique_ptr<Rig> r(new Rig(false, &allocator));
    std::unique_ptr<RuntimeLanes> lanes(new RuntimeLanes(*r, true));
    r->open();
    PlacedRecipe p(*r);
    p.install();
    CHECK(has(r->command("@1 startup show 0", 60), "\"engaged\":false") && p.recipe);
    CHECK(has(r->command("@2 repair schedule enabled 1", 20), "\"value\":1"));
    CHECK(!r->live->closeRefusal());

    auto& owner = r->firmware.owner();
    auto& recovery = lanes->recovery;
    E::BenchConsole* const first = r->live;
    CHECK(owner.receiveOverflow(r->uart.now));
    CHECK(!recovery.controller().episode && recovery.restartOwed());
    const size_t freeBefore = heap.freeBytes();
    CHECK(!r->live->placeAxis(2, r->two, r->route.enableFaultHold(2), allocator));
    CHECK(!r->live->hasAxis(2) && heap.freeBytes() == freeBefore && heap.used.size() == 3 &&
          owner.pendingRecoveryCauses().receiveLost && recovery.restartOwed() && r->driver.requests.empty());
    const char* refusal = E::BenchConsole::close(r->live);
    CHECK(refusal && !std::strcmp(refusal, "runtime") && r->live == first);
    r->turn();
    CHECK(has(r->command("@3 repair controller", 20), "\"episode\":true"));
    const uint64_t due = recovery.controller().dueUs;
    CHECK(r->uart.now < due && recovery.restartOwed());
    refusal = E::BenchConsole::close(r->live);
    CHECK(refusal && !std::strcmp(refusal, "runtime") && r->live == first);
    CHECK(p.recipe && !p.released && heap.used.size() == 3);

    CHECK(has(r->command("@4 repair schedule enabled 0", 20), "\"value\":0"));
    CHECK(has(r->command("@5 repair controller", 20), "\"episode\":true"));
    CHECK(r->uart.now < due && !recovery.restartOwed() && lanes->runtime.idle());
    CHECK(!E::BenchConsole::close(r->live) && !r->live && heap.used.empty());
    r->runtime = nullptr;
    r->uart.now = due;
    r->turn();
    CHECK(!p.recipe && p.released == 1 && !p.storage.settingsWrites && !p.storage.eventWrites);
    CHECK(owner.pendingRecoveryCauses().receiveLost && recovery.controller().episode);
    CHECK(!recovery.controller().attemptsBoot && !owner.stats().recoveriesStarted);
    CHECK(r->driver.requests.empty());
}
void matchedPositionTrace() {
    scenario = "matched position and peer load with and without console tracing";
    struct Result {
        std::vector<M::Frame> requests;
        uint64_t completedAfterUs = 0;
        uint64_t maxGapUs = 0;
        unsigned peerHeartbeats = 0;
        uint8_t queued = 0, active = 0, retained = 0;
    } withoutTrace;
    for (const bool trace : {false, true}) {
        std::unique_ptr<Rig> r(new Rig);
        r->open();
        r->driver.drives[0].statusBits = true;
        uint32_t trial = 0;
        enabled(*r, trial);
        CHECK(has(r->command("@1 host 0", 100), "\"ok\":true"));
        armed(*r, trial);
        r->release();
        CHECK(has(r->command("@2 accel 1000", 100), "\"ok\":true"));
        CHECK(has(r->command("@3 decel 1000", 100), "\"ok\":true"));
        CHECK(has(r->command(trace ? "@4 debug raw" : "@4 debug off", 100), trace ? "\"mode\":1" : "\"mode\":0"));
        // Same receiver budget, offered heartbeats and position intent in both passes.
        r->uart.rate = r->uart.room = 32;
        r->heartbeatDue = r->uart.now;
        r->heartbeatUs = 20000;
        const auto start = r->uart.now;
        const size_t firstFrame = r->driver.requests.size(), firstLine = r->uart.output.size();
        r->send("@5 move relative 16 steps native 1 configured deadline 10000");
        Result result;
        auto peerHeartbeatUs = r->services.node(1)->heartbeat.processedUs;
        const auto wall = std::chrono::steady_clock::now();
        auto previousStartUs = r->uart.now;
        for (unsigned i = 0; i < 1000; ++i) {
            r->uart.room = r->uart.rate;
            r->turn();
            // End the pass with the separate S2 dispatch turn for late admissions.
            CHECK(r->firmware.dispatchAdmitted());
            if (i)
                result.maxGapUs = std::max(result.maxGapUs, r->uart.now - previousStartUs);
            previousStartUs = r->uart.now;
            const auto processedUs = r->services.node(1)->heartbeat.processedUs;
            if (processedUs != peerHeartbeatUs) {
                ++result.peerHeartbeats;
                peerHeartbeatUs = processedUs;
            }
            const auto used = r->firmware.owner().resources();
            result.queued = std::max(result.queued, used.queued);
            result.active = std::max(result.active, used.active);
            result.retained = std::max(result.retained, used.retained);
            if (!result.completedAfterUs && r->one.moveAction().state == M::ActionState::SUCCEEDED)
                result.completedAfterUs = r->uart.now - start;
        }
        const auto hostUs = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - wall).count();
        const std::string output = r->uart.output.substr(firstLine);
        const auto records = count(output, "\"type\":\"trace\"");
        CHECK(has(output, "\"type\":\"terminal\",\"id\":5,\"command\":\"move\",\"ok\":true"));
        CHECK(bool(records) == trace && r->driver.drives[0].position == 16 && r->downloadsFrom(firstFrame) == 6);
        CHECK(result.completedAfterUs && result.maxGapUs == 1000 && result.peerHeartbeats == 50);
        result.requests.assign(r->driver.requests.begin() + firstFrame, r->driver.requests.end());
        std::printf("position timing trace=%u passes=1000 max_gap_us=%llu complete_us=%llu tx=%u "
                    "peer_heartbeats=%u queued=%u active=%u retained=%u trace_records=%u host_wall_us=%lld\n",
                    unsigned(trace), static_cast<unsigned long long>(result.maxGapUs),
                    static_cast<unsigned long long>(result.completedAfterUs), unsigned(result.requests.size()),
                    result.peerHeartbeats, unsigned(result.queued), unsigned(result.active), unsigned(result.retained),
                    unsigned(records), static_cast<long long>(hostUs));
        if (!trace) {
            withoutTrace = std::move(result);
            continue;
        }
        CHECK(result.completedAfterUs == withoutTrace.completedAfterUs && result.queued == withoutTrace.queued &&
              result.active == withoutTrace.active && result.retained == withoutTrace.retained &&
              result.requests.size() == withoutTrace.requests.size());
        for (size_t i = 0; i < result.requests.size(); ++i) {
            const auto& frame = result.requests[i];
            const auto& expected = withoutTrace.requests[i];
            CHECK(frame.id == expected.id && frame.dlc == expected.dlc && frame.extended == expected.extended &&
                  frame.rtr == expected.rtr && frame.payloadLength == expected.payloadLength &&
                  std::memcmp(frame.data, expected.data, frame.payloadLength) == 0);
        }
    }
}

int main() {
    testTwoArmedAxes();
    testCommissioningAttachment();
    testCommissioningPlacement();
    testRuntimeLanesAfterRpdoSetting();
    testRpdoIdentifiersOutliveHelper();
    testHostAfterStaleSelection();
    testConsolePhaseLeavesOwnerIdle();
    testRejectedLimitCopy();
    testLimitAges();
    testSnapshotRefresh(true);
    testSnapshotRefresh(false);
    testArmingAcrossDrain();
    testArmingAcrossRefresh();
    testAbortedSnapshot(false);
    testAbortedSnapshot(true);
    testSnapshotGuardInputs();
    testMissingSnapshot();
    testArmingAfterRouteWorkRelease();
    testPairPlacementFailure();
    testDisarmGivesHeapBack();
    testCloseGivesConsoleBack();
    testStartupAxes();
    testStartupAxisSelection();
    testFailedStartupReplacement();
    testStartupTransferGuards();
    testStartupAxisModeLateInHeartbeat();
    testStartupEnd();
    testStartupWaitNamesRetainedRead();
    testStartupMarkersExhausted(false);
    testStartupMarkersExhausted(true);
    testStartupLaneReturned(false);
    testStartupLaneReturned(true);
    testStartupEndLetsConsoleClose();
    testCloseWithControllerEpisode();
    testGate();
    testInputAndOutput();
    testInputLoss();
    testEnableFaultBeforeArming();
    testConsoleReads();
    testExclusion();
    testArmingParse();
    testArmingAndMove();
    matchedPositionTrace();
    testConsoleStop();
    testScaleAndMoveby();
    testVelocityArming();
    testVelocityQuickStopIntervalBoundary();
    testExplicitVelocityChangeArming();
    testExplicitMoveChangeArming();
    testRecordBoundMove();
    testVelocityCancelRefused();
    testVelocityExplicitStops();
    testRefusedArming();
    testBudgetsPerNode();
    testFaultHoldsBack();
    testSingleArmingGuard();
    testPairedArming();
    testGroupQuickStopAfterGroupHalt();
    testPairRefusals();
    testPairedVelocity();
    std::printf("bench_console: %u checks; BenchConsole %u, ProbeDevice %u, ProbeConsole %u, BenchAxis %u, "
                "ProbeMotion %u, AxisRecords %u, RouteWork %u bytes\n",
                checks, unsigned(sizeof(E::BenchConsole)), unsigned(sizeof(E::ProbeDevice)),
                unsigned(sizeof(E::ProbeConsole)), unsigned(sizeof(E::BenchAxis)), unsigned(sizeof(E::ProbeMotion)),
                unsigned(sizeof(E::AxisRecords)), unsigned(sizeof(E::RouteWork)));
    return 0;
}
