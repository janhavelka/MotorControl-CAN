// SPDX-License-Identifier: MIT
// The attended bench routes through the real firmware assembly, owner, SDO engine, typed reads and
// AxisSession, against a synthetic one-frame driver and two synthetic drives. Every value, word
// response and movement here is manufactured by this fake: nothing shows what a CL86-C does.
#include "BenchRoute.h"
#include "CommunicationBench.h"
#include "BenchHeap.h"
#include <MotorControlCAN/profiles/lichuan_c/State.h>
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <type_traits>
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
struct Rig {
    C::SdoClient services;
    Console console;
    Driver driver;
    E::AcquisitionRecord acquisitionStorage;
    E::FirmwareProbe firmware;
    E::AxisSession one, two;
    E::RouteRecord routeStorage;
    E::BenchRoute route;
    E::RouteWork routeWork;
    // The K and H records of the same image, on the same owner and services; idle unless a test begins one.
    E::CommunicationReads comm;
    E::HeartbeatCommission commission;
    const C::SdoTransfer* externalWord = nullptr; // Explicit additional test producer, scoped below.
    unsigned samples = 0;
    static void sample(void* context, E::RouteResources& output) {
        Rig& r = *static_cast<Rig*>(context);
        ++r.samples;
        output.stackFree = 9000 - r.samples;
        output.heapFree = 60000;
        output.heapMinimum = 55000;
        output.txErrors = r.samples;
        output.rxErrors = 10 + r.samples;
    }
    static E::RouteCallbacks hooks(Rig* rig) {
        E::RouteCallbacks value;
        value.context = rig;
        value.sample = sample;
        return value;
    }
    // work: attach RouteWork, as the firmware does for a route that needs it.
    explicit Rig(bool work = true)
        : firmware(services, driver.callbacks(), console.callbacks(), &acquisitionStorage), one(firmware.owner()),
          two(firmware.owner()), route(firmware, services, hooks(this), &routeStorage), comm(firmware.owner(), services),
          commission(firmware.owner(), services) {
        E::DownloadPreflight check;
        check.context = this;
        check.check = [](void* context, O::SequenceId sequence, const C::SdoTransfer& transfer,
                         uint64_t now) {
            Rig& r = *static_cast<Rig*>(context);
            if (r.externalWord && E::sameDownload(*r.externalWord, transfer) &&
                r.one.ownsDownload(sequence, transfer))
                return true;
            C::SdoTransfer other = transfer;
            other.data[0] ^= 1;
            CHECK(!r.route.preflight(sequence, other, now));
            // main.cpp's dispatcher: the routes, then the H record, the one other download producer here.
            return r.route.preflight(sequence, transfer, now) || r.commission.preflight(sequence, transfer, now);
        };
        firmware.setPreflight(check);
        driver.console = &console;
        driver.drives[0].node = 1;
        driver.drives[1].node = 2;
        E::FirmwareConfig config;
        config.configured = true;
        config.controller.txPin = 17;
        config.controller.rxPin = 16;
        config.controller.bitrate = 1000000;
        config.controller.sdkTxQueueDepth = 1;
        config.controller.rxQueueDepth = 16;
        CHECK(firmware.begin(config));
        for (unsigned node = 1; node <= 2; ++node) {
            C::SdoChannel channel;
            channel.binding.logicalAxisId = node;
            channel.binding.endpoint.profile = 1;
            channel.binding.endpoint.address = node;
            channel.binding.bindingGeneration = channel.binding.configurationGeneration = 1;
            channel.clientToServerId = 0x600 + node;
            channel.serverToClientId = 0x580 + node;
            // As the firmware's ensureRoute: an exclusive fresh session, not yet confirmed.
            CHECK(services.configure(uint8_t(node - 1), channel, false, true));
            C::NetworkRoute network;
            network.binding = channel.binding;
            network.generation = 1;
            network.heartbeatId = 0x700 + node;
            network.emcyId = 0x80 + node;
            CHECK(services.configureNetwork(uint8_t(node - 1), network, C::NetworkObserver(), console.now));
        }
        CHECK(route.attach(1, one) && route.attach(2, two));
        // Packet 22's caps, as the image ran them until 2026-11-17: this suite tests them as the optional guard.
        CHECK(route.caps().motionTotal == 0 && route.caps().motionPerCase == 0 && route.caps().settingsPerCase == 0);
        route.setCaps(E::RouteCaps::campaign());
        CHECK(!work || (route.attachWork(routeWork) && !route.attachWork(routeWork)));
        CHECK(!route.attach(1, two));
    }
    // main.cpp's order: the firmware turn, the K and H records, then the route.
    // lateCapture: a node 1 heartbeat is captured after this turn's receive boundary, so the
    // driver defers every SDK submission in the turn (as IdfTwaiDriver does while captured RX
    // is unrouted). A frame admitted and handed to the adapter this turn stays there, unsent.
    void turn(bool lateCapture = false) {
        console.now += 1000;
        driver.deliver();
        if (lateCapture) {
            M::Frame beat = frame(0x701, 1);
            beat.data[0] = 0x7f;
            driver.push(beat);
            O::ReceivedFrame& late = driver.incoming[(driver.head + driver.count - 1) % 16];
            late.receivedEarliestUs = late.receivedLatestUs = console.now + 1;
        }
        firmware.service();
        CHECK(comm.service(firmware.owner().lastTimeUs()));
        CHECK(commission.service(firmware.owner().lastTimeUs()));
        route.service(firmware.owner().lastTimeUs());
        firmware.dispatchAdmitted(); // main.cpp's end of pass: hand over what the records admitted.
        // main.cpp's Tf backup print (fix round f2), whole in one turn: the requests sent before it is noted.
        if (printBackup && route.backupPrintPending()) {
            char line[128];
            bool last = false;
            for (unsigned cursor = 0; !last && route.formatBackupLine(cursor, line, sizeof line, &last); ++cursor)
                backupText += line;
            CHECK(last);
            backupRequests = driver.requests.size();
            route.noteBackupPrinted(console.now);
        }
    }
    bool printBackup = true;   // Off: the application never prints, and the route's hold runs out.
    std::string backupText;    // Every backup line printed so far.
    size_t backupRequests = 0; // driver.requests.size() when the last print was noted.
    void turns(unsigned count) {
        for (unsigned i = 0; i < count; ++i)
            turn();
    }
    // A pre-operational heartbeat: the exact NMT state ordinary SDO writes need on this ingress.
    void heartbeat(unsigned node) {
        M::Frame beat = frame(0x700 + node, 1);
        beat.data[0] = 0x7f;
        driver.push(beat);
        turns(3);
    }
    // Historical traffic tests already have synthetic drives. Give them separate, explicit
    // unconnected/no-assignment declarations and the fake's own soft-limit registers, without
    // rewriting the historical motion traces. testLimitsSnapshot exercises real typed acquisition.
    bool primeMotionLimits = true;
    const char* begin(const E::RoutePlan& plan) {
        if (primeMotionLimits &&
            (plan.kind == E::RouteKind::MOVE || plan.kind == E::RouteKind::VELOCITY ||
             plan.kind == E::RouteKind::VELOCITY_CHANGE || plan.kind == E::RouteKind::VELOCITY_NMT))
            primeLimits(route, services, driver.drives[plan.node - 1], plan.node, console.now);
        return route.begin(plan, console.now);
    }
    const char* start(const std::string& text) {
        E::RoutePlan plan;
        CHECK(E::parseRouteCommand(text.data(), text.size(), plan));
        return begin(plan);
    }
    const E::RouteRecord& run(const std::string& text, unsigned limit = 80000) {
        const char* refusal = start(text);
        if (refusal)
            std::fprintf(stderr, "refused %s: %s\n", text.c_str(), refusal);
        CHECK(!refusal);
        for (unsigned i = 0; i < limit && route.active(); ++i)
            turn();
        CHECK(!route.active() && route.record() && route.record()->terminal);
        if (std::getenv("ROUTE_DEBUG"))
            std::fprintf(stderr, "%s: failure=%u why=%s step=%u cycles=%u terminals=%u\n%s", text.c_str(),
                         unsigned(route.record()->failure), route.record()->why, unsigned(route.record()->step),
                         unsigned(route.record()->cycles), unsigned(route.record()->terminalCount),
                         dump().c_str());
        return *route.record();
    }
    std::string dump() const {
        std::string out;
        char line[256];
        for (unsigned cursor = 0; route.formatLine(cursor, line, sizeof line); ++cursor) {
            const size_t size = std::strlen(line);
            CHECK(size > 1 && size < 250 && line[size - 1] == '\n');
            CHECK(std::strncmp(line, "OUTPUT_FORMAT_ERROR", 19) != 0);
            out += line;
        }
        CHECK(out.rfind("END trial ", std::string::npos) != std::string::npos);
        return out;
    }
    void release() {
        turns(5);
        CHECK(route.release());
        CHECK(!route.record());
    }
    E::AxisSession& session(unsigned node) { return node == 2 ? two : one; }
    unsigned downloadsFrom(size_t first) const {
        unsigned count = 0;
        for (size_t i = first; i < driver.requests.size(); ++i)
            count += driver.requests[i].data[0] != 0x40 && driver.requests[i].data[0] != 0x80;
        return count;
    }
};
bool upload(const M::Frame& f, unsigned node, uint16_t index, uint8_t sub = 0) {
    const uint8_t expected[8] = {0x40, uint8_t(index), uint8_t(index >> 8), sub, 0, 0, 0, 0};
    return f.id == 0x600 + node && !std::memcmp(f.data, expected, 8);
}
bool download(const M::Frame& f, unsigned node, const uint8_t (&expected)[8]) {
    return f.id == 0x600 + node && !std::memcmp(f.data, expected, 8);
}
// Prompt 55: the one client abort 0x05040000 a response timeout after possible TX sends, naming the
// timed-out request's own object. Cleanup only, never a replay.
bool timeoutAbort(const M::Frame& f, unsigned node, uint16_t index, uint8_t sub = 0) {
    const uint8_t expected[8] = {0x80, uint8_t(index), uint8_t(index >> 8), sub, 0x00, 0x00, 0x04, 0x05};
    return f.id == 0x600 + node && !std::memcmp(f.data, expected, 8);
}
struct Address {
    uint16_t index;
    uint8_t sub;
};
const Address IMAGE[] = {{0x2100, 0}, {0x2101, 0}, {0x2102, 0}, {0x6041, 0}, {0x6061, 0}, {0x6064, 0}, {0x606c, 0}};
const Address DRIVER_GROUP[] = {{0x2200, 0}, {0x2201, 0}};
const Address FULL[] = {{0x1001, 0}, {0x603f, 0}, {0x2100, 0}, {0x2101, 0}, {0x2102, 0},
                        {0x6041, 0}, {0x6061, 0}, {0x6064, 0}, {0x606c, 0}};
const Address IDENTITY[] = {{0x1000, 0}, {0x1009, 0}, {0x100a, 0}, {0x1018, 0}, {0x1018, 1},
                            {0x1018, 2}, {0x1018, 3}, {0x2000, 0}, {0x2001, 0}};
// Compare the next requests with a fixed list, advancing the cursor.
void expectUploads(const Rig& r, size_t& at, unsigned node, const Address* list, unsigned count) {
    for (unsigned i = 0; i < count; ++i, ++at) {
        CHECK(at < r.driver.requests.size());
        CHECK(upload(r.driver.requests[at], node, list[i].index, list[i].sub));
    }
}
bool has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

void testParse() {
    scenario = "parse";
    E::RoutePlan p;
    // Fix round c: start 1, the measured power-up start, records no shaft (0); start 2 still carries FREE only.
    CHECK(E::parseRouteCommand("E1,7,1,1,0,0,0,0,10000,800", 26, p) && p.kind == E::RouteKind::ENABLE &&
          p.start == 1 && p.shaft == 0);
    CHECK(E::parseRouteCommand("A1,5", 4, p) && p.kind == E::RouteKind::READ_ACTIONS && p.node == 1 && p.trial == 5);
    CHECK(E::parseRouteCommand("I2,4294967295", 13, p) && p.kind == E::RouteKind::READ_IO && p.trial == UINT32_MAX);
    CHECK(E::parseRouteCommand("U1,9", 4, p) && p.kind == E::RouteKind::READ_TUNING);
    CHECK(E::parseRouteCommand("H2,4", 4, p) && p.kind == E::RouteKind::READ_HISTORY && p.node == 2 && p.trial == 4 &&
          !p.attended);
    // Appended after MOVE: every earlier route keeps the number its records were printed with.
    CHECK(unsigned(E::RouteKind::MOVE) == 9 && unsigned(E::RouteKind::READ_HISTORY) == 10);
    const std::string mode = "M1,6,1,3,250";
    CHECK(E::parseRouteCommand(mode.data(), mode.size(), p) && p.attended && p.cycles == 3 && p.intervalMs == 250);
    const std::string enable = "E2,7,1,1,2,32823,-5000,120,10000,800";
    CHECK(E::parseRouteCommand(enable.data(), enable.size(), p));
    CHECK(p.kind == E::RouteKind::ENABLE && p.node == 2 && p.shaft == 2 && p.reviewedStatus == 0x8037 &&
          p.reviewedPositionTarget == -5000 && p.reviewedVelocityTarget == 120 && p.deadlineMs == 10000 &&
          p.intervalMs == 800 && p.start == 1);
    const std::string stop = "S1,8,1,2,2000,3000,100";
    CHECK(E::parseRouteCommand(stop.data(), stop.size(), p) && p.stopKind == 2 && p.bestEffortMs == 3000);
    const std::string position = "P1,9,1,-3,16,1,1000,1000,8,250,1,4,2000,0,100";
    CHECK(E::parseRouteCommand(position.data(), position.size(), p));
    CHECK(p.startPosition == -3 && p.target == 16 && p.rpm == 1 && p.rampUpMs == 1000 && p.cycles == 8 &&
          p.stopKind == 1 && p.stopAfter == 4 && p.stopDeadlineMs == 2000 && p.stopIntervalMs == 100);
    const std::string quiet = "P1,9,1,0,16,1,1000,1000,8,250,0,0,0,0,0";
    CHECK(E::parseRouteCommand(quiet.data(), quiet.size(), p) && !p.stopKind);
    // Protocol 10: the C line names its reset method, 1 for 2301 and 2 for 6040 bit 7, and Z keeps five fields.
    CHECK(E::parseRouteCommand("C2,10,1,3000,500,1", 18, p) && p.kind == E::RouteKind::CLEAR_ALARM && p.node == 2 &&
          p.deadlineMs == 3000 && p.intervalMs == 500 && p.clearMethod == 1);
    CHECK(E::parseRouteCommand("C1,11,1,3000,500,2", 18, p) && p.kind == E::RouteKind::CLEAR_ALARM && p.clearMethod == 2);
    CHECK(E::parseRouteCommand("Z1,12,1,3000,500", 16, p) && p.kind == E::RouteKind::COUNTER_ZERO && p.clearMethod == 0);
    const char* const clears[] = {"C1,10,1,3000,500", "C1,10,1,3000,500,0", "C1,10,1,3000,500,3",
                                  "C1,10,1,3000,500,1,", "C1,10,1,3000,500,-1", "Z1,12,1,3000,500,1"};
    for (const char* text : clears) {
        E::RoutePlan untouched;
        CHECK(!E::parseRouteCommand(text, std::strlen(text), untouched) && untouched.kind == E::RouteKind::NONE);
    }
    const char* const bad[] = {"", "A", "A1", "A1,", "A0,5", "A128,5", "A1,0", "A1,5,", "A1,5,1", "X1,5",
                               "a1,5", "A1, 5", "A+1,5", "A1,-5", "A1,99999999999", "A1,4294967296",
                               "M1,6,1,0,250", "M1,6,1,11,250", "M1,6,1,3,99", "M1,6,2,3,250", "M1,6,1,3",
                               "E1,7,1,0,1,0,0,0,10000,800", "E1,7,1,2,0,0,0,0,10000,800",
                               "E1,7,1,1,3,0,0,0,10000,800", "E1,7,1,1,1,65536,0,0,10000,800",
                               "E1,7,1,1,1,0,0,0,55001,800", "E1,7,1,1,1,0,0,0,10000,9",
                               "E1,7,1,1,1,0,2147483648,0,10000,800", "E1,7,1,1,1,-1,0,0,10000,800",
                               "S1,8,1,0,2000,0,100", "S1,8,1,3,2000,0,100", "S1,8,1,1,2000,1999,100",
                               "S1,8,1,1,0,0,100", "P1,9,1,0,1000001,1,1000,1000,8,250,0,0,0,0,0",
                               "P1,9,1,0,16,3001,1000,1000,8,250,0,0,0,0,0",
                               "P1,9,1,0,16,1,2001,1000,8,250,0,0,0,0,0",
                               "P1,9,1,0,16,1,1000,1000,17,250,0,0,0,0,0",
                               "P1,9,1,0,16,1,1000,1000,8,250,1,0,2000,0,100",
                               "P1,9,1,0,16,1,1000,1000,8,250,1,9,2000,0,100",
                               "P1,9,1,0,16,1,1000,1000,8,250,1,4,0,0,100",
                               "P1,9,1,0,16,1,1000,1000,8,250,1,4,2000,1000,100",
                               "P1,9,1,0,16,1,1000,1000,8,250,0,4,0,0,0",
                               "P1,9,1,0,16,1,1000,1000,8,250,0,0,0,0,100", "H0,5", "H128,5", "H1,0",
                               "H1,5,", "H1,5,1", "h1,5", "H1"};
    for (const char* text : bad) {
        E::RoutePlan untouched;
        if (E::parseRouteCommand(text, std::strlen(text), untouched))
            std::fprintf(stderr, "accepted: %s\n", text);
        CHECK(!E::parseRouteCommand(text, std::strlen(text), untouched));
        CHECK(untouched.kind == E::RouteKind::NONE && untouched.trial == 0);
    }
    CHECK(!E::parseRouteCommand(nullptr, 4, p));
    CHECK(std::strcmp(E::routeName(E::RouteKind::POSITION), "position") == 0);
    CHECK(std::strcmp(E::routeName(E::RouteKind::READ_HISTORY), "history") == 0);
}
// Nothing at construction or service, and refusals change nothing.
void testPassiveAndRefusals() {
    scenario = "passive";
    std::unique_ptr<Rig> r(new Rig);
    r->turns(200);
    CHECK(r->driver.requests.empty() && r->console.output.empty() && !r->route.record());
    CHECK(std::strcmp(r->start("M1,1,0,3,250"), "unattended") == 0);
    CHECK(std::strcmp(r->start("E1,1,0,1,1,32823,5000,120,10000,900"), "unattended") == 0);
    CHECK(std::strcmp(r->start("S1,1,0,1,2000,0,100"), "unattended") == 0);
    CHECK(std::strcmp(r->start("P1,1,1,0,16,1,1000,1000,8,250,0,0,0,0,0"), "control") == 0);
    // A deadline whose polls would not fit the record is refused before anything is sent.
    CHECK(std::strcmp(r->start("E1,1,1,1,1,32823,5000,120,55000,100"), "capacity") == 0);
    CHECK(std::strcmp(r->start("E1,1,1,1,1,32823,5000,120,10000,800"), "capacity") == 0);
    CHECK(std::strcmp(r->start("S1,1,1,1,55000,0,10"), "capacity") == 0);
    CHECK(std::strcmp(r->start("P1,1,1,0,16,1,1000,1000,16,500,0,0,0,0,0"), "capacity") == 0);
    CHECK(std::strcmp(r->start("P1,1,1,0,16,1,1000,1000,12,5000,0,0,0,0,0"), "duration") == 0);
    r->turns(50);
    CHECK(r->driver.requests.empty() && !r->route.record());
    CHECK(r->route.motionAdmissions() == 0);
    CHECK(std::strcmp(r->route.abort(r->console.now), "none") == 0);
    CHECK(!r->route.release());
}
// Packet 15 P1: the fixed read set, granted where unqualified, and no write.
void testActionsReads() {
    scenario = "actions";
    std::unique_ptr<Rig> r(new Rig);
    const E::RouteRecord& rec = r->run("A1,5");
    CHECK(rec.failure == E::RouteFailure::NONE && !rec.evidenceLost && rec.terminalCount == 22);
    size_t at = 0;
    expectUploads(*r, at, 1, FULL, 9);
    const Address rest[] = {{0x6081, 0}, {0x6083, 0}, {0x6084, 0}, {0x1017, 0}, {0x607a, 0}, {0x60ff, 0}};
    expectUploads(*r, at, 1, rest, 6);
    expectUploads(*r, at, 1, IMAGE, 7);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(0) == 0);
    for (unsigned i = 0; i < rec.terminalCount; ++i)
        CHECK(rec.terminals[i].outcome == uint8_t(C::SdoOutcome::SUCCESS) && rec.terminals[i].step >= 1);
    CHECK(rec.before.stackFree == 8999 && rec.after.stackFree == 8998 && r->samples == 2);
    CHECK(rec.last.blocks == 0x1c && rec.last.statusword == 0x8037 && rec.last.monitor == 1);
    const std::string text = r->dump();
    CHECK(has(text, "TRIAL id=5 node=1 route=actions failure=0 why=none lost=0 terminals=22"));
    CHECK(has(text, "TRIAL_PLAN route=actions node=1 trial=5 attended=0\n"));
    CHECK(has(text, "TRIAL_RES stack0=8999 stack1=8998"));
    // Controller counters at admission and at the terminal, as packet 22 asks of every action.
    CHECK(has(text, " tec0=1 rec0=11 tec1=2 rec1=12\n"));
    CHECK(has(text, "RESULT op=") && has(text, "object=607a:00 dir=0 outcome=0 ack=1"));
    CHECK(has(text, "TRAFFIC k=1 ") && has(text, "TRAFFIC k=0 "));
    // Each trial identity once, rising, and one route at a time.
    CHECK(std::strcmp(r->start("A1,6"), "busy") == 0);
    r->release();
    CHECK(std::strcmp(r->start("A1,5"), "trial") == 0);
    CHECK(std::strcmp(r->start("A1,4"), "trial") == 0);
    const size_t before = r->driver.requests.size();
    r->run("A2,6");
    CHECK(r->driver.requests.size() == before + 22 && r->driver.requests.back().id == 0x602);
}
// Packet 13 P1 and packet 14 T0: images around the typed groups; never 2400:0B.
void testIoAndTuningReads() {
    scenario = "io";
    std::unique_ptr<Rig> r(new Rig);
    const E::RouteRecord& io = r->run("I1,1");
    CHECK(io.failure == E::RouteFailure::NONE && io.terminalCount == 37);
    size_t at = 0;
    expectUploads(*r, at, 1, IMAGE, 7);
    for (uint8_t sub = 0; sub <= 8; ++sub, ++at)
        CHECK(upload(r->driver.requests[at], 1, 0x2400, sub));
    for (uint8_t sub = 0x0c; sub <= 0x0f; ++sub, ++at)
        CHECK(upload(r->driver.requests[at], 1, 0x2400, sub));
    for (uint16_t index = 0x2401; index <= 0x2407; ++index, ++at)
        CHECK(upload(r->driver.requests[at], 1, index));
    for (uint8_t sub = 0; sub <= 2; ++sub, ++at)
        CHECK(upload(r->driver.requests[at], 1, 0x60fe, sub));
    expectUploads(*r, at, 1, IMAGE, 7);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(0) == 0);
    for (const M::Frame& f : r->driver.requests)
        CHECK(!(indexOf(f) == 0x2400 && f.data[3] == 0x0b));
    // 60FE:00 as both specimens answered it, two bytes of 0, read under MEASURED_U16. Every other
    // group keeps its declared widths: 2400:00 stays two bytes and 60FE:01 four.
    const E::RouteTerminal& count = io.terminals[7 + 9 + 4 + 7];
    CHECK(count.index == 0x60fe && count.subindex == 0 && count.size == 2 && count.outcome == 0);
    CHECK(io.terminals[7].index == 0x2400 && io.terminals[7].size == 2 && io.terminals[7 + 9 + 4 + 7 + 1].size == 4);
    std::string text = r->dump();
    CHECK(has(text, "object=60fe:00 dir=0 outcome=0 ack=1 possible=1 uncertain=0 abort=00000000 cleanup=0 size=2 "
                    "data=00000000 "));
    CHECK(has(text, "id=581 ext=0 rtr=0 dlc=8 data=4bfe600000000000 ok=1"));
    r->release();
    scenario = "tuning";
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& tuning = r->run("U1,2");
    CHECK(tuning.failure == E::RouteFailure::NONE && tuning.terminalCount == 45);
    at = first;
    expectUploads(*r, at, 1, IMAGE, 7);
    for (uint16_t index = 0x2502; index <= 0x2520; ++index, ++at)
        CHECK(upload(r->driver.requests[at], 1, index));
    expectUploads(*r, at, 1, IMAGE, 7);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(first) == 0);
    r->dump();

    // The declared one-byte form of 60FE:00 now fails as a wrong width, with the client abort the
    // specimens drew under the declared width, and nothing after it is read.
    scenario = "io-one-byte-count";
    std::unique_ptr<Rig> n(new Rig);
    n->driver.drives[0].countWidth = 1;
    const E::RouteRecord& narrow = n->run("I1,1");
    CHECK(narrow.failure == E::RouteFailure::SERVICE && narrow.terminalCount == 7 + 9 + 4 + 7 + 1);
    const E::RouteTerminal& refused = narrow.terminals[narrow.terminalCount - 1];
    CHECK(refused.index == 0x60fe && refused.subindex == 0 &&
          refused.outcome == uint8_t(C::SdoOutcome::CLIENT_ABORT) && refused.abortCode == 0x06070010u &&
          refused.size == 0 && (refused.flags & 4u));
    n->turns(5);
    // Every request was an upload of the plan, then the cleanup abort: no 60FE:01 and no image after.
    CHECK(n->driver.requests.size() == narrow.terminalCount + 1u);
    const uint8_t abort[8] = {0x80, 0xfe, 0x60, 0x00, 0x10, 0x00, 0x07, 0x06};
    CHECK(download(n->driver.requests.back(), 1, abort));
    CHECK(has(n->dump(), "id=581 ext=0 rtr=0 dlc=8 data=4ffe600000000000 ok=1"));
}
// The first nine ordinary identity reads confirm the channel. Give the
// application just enough grant serials to stop before each non-DEC-1 field.
void testSnapshotGrants() {
    scenario = "snapshot one-use grants";
    for (unsigned available = 0; available <= 22; ++available) {
        std::unique_ptr<Rig> r(new Rig);
        C::SdoTransfer earlier;
        earlier.channel = *r->services.channel(0);
        earlier.direction = C::SdoDirection::UPLOAD;
        earlier.readEffect = C::SdoReadEffect::UNQUALIFIED;
        earlier.index = 0x2400;
        earlier.size = 2;
        earlier.operation = earlier.request = earlier.step = 1;
        earlier.responseTimeoutUs = 100000;
        earlier.deadlineUs = r->console.now + 1000000;
        CHECK(r->services.authorizeUploadExperiment(0, earlier, r->services.node(0)->route.generation,
                                                   UINT32_MAX - available, r->console.now));
        r->services.clearUploadExperiment(0);
        const auto& result = r->run("i1,1");
        // 2400:00..08, 1001 and 603F precede the seven ordinary state reads.
        // 60FD, homing, 2202 and 607D:00..02 use the remaining eleven grants.
        const unsigned sent = 9 + available + (available >= 11 ? 7 : 0);
        CHECK(result.terminalCount == sent && r->driver.requests.size() == sent && !r->downloadsFrom(0));
        size_t at = 0;
        expectUploads(*r, at, 1, IDENTITY, 9);
        uint32_t last = 0, operation = 0;
        CHECK(r->services.lastExperiment(0, last, operation) && last == UINT32_MAX);
        L::StopInputAssignment held;
        L::SoftLimitObservation soft;
        if (available < 22) {
            CHECK(result.failure == E::RouteFailure::AUTHORIZATION && !std::strcmp(result.why, "grant"));
            CHECK(!result.limitsChecked && !r->route.copyLimits(1, held, soft));
            continue;
        }
        CHECK(result.failure == E::RouteFailure::NONE && result.limitsChecked && r->route.copyLimits(1, held, soft));
        L::StopInputAssignment crossed = held;
        crossed.target.channel.clientToServerId = r->services.channel(1)->clientToServerId;
        CHECK(!r->route.rememberLimits(1, crossed, soft));
        L::SoftLimitObservation wrong = soft;
        wrong.target.channel.serverToClientId = r->services.channel(1)->serverToClientId;
        CHECK(!r->route.rememberLimits(1, held, wrong));
        CHECK(!r->route.rememberLimits(2, held, soft));
        CHECK(r->route.copyLimits(1, crossed, wrong));
        CHECK(crossed.target.channel.clientToServerId == held.target.channel.clientToServerId &&
              wrong.target.channel.serverToClientId == soft.target.channel.serverToClientId);
    }
}
void testSnapshotIdentity() {
    scenario = "snapshot on a different product";
    std::unique_ptr<Rig> r(new Rig);
    auto entry = *r->firmware.nodes().entry(0);
    ++entry.expectedIdentity.modelCode;
    CHECK(r->firmware.nodes().rebind(0, entry, r->console.now));
    const auto& result = r->run("i1,1");
    CHECK(result.failure == E::RouteFailure::PREREQUISITE && !std::strcmp(result.why, "product-identity"));
    size_t at = 0;
    expectUploads(*r, at, 1, IDENTITY, 9);
    CHECK(result.terminalCount == 9 && r->driver.requests.size() == at && !result.limitsChecked);
    uint32_t last = 0, operation = 0;
    CHECK(r->services.lastExperiment(0, last, operation) && !last);
    L::StopInputAssignment held;
    L::SoftLimitObservation soft;
    CHECK(!r->route.copyLimits(1, held, soft));
}
void testLimitsSnapshot() {
    scenario = "limits-snapshot";
    std::unique_ptr<Rig> r(new Rig);
    const Address tail[] = {{0x60fd, 0}, {0x607c, 0}, {0x6098, 0}, {0x6099, 0}, {0x6099, 1}, {0x6099, 2},
                            {0x609a, 0}, {0x2202, 0}, {0x607d, 0}, {0x607d, 1}, {0x607d, 2}};
    size_t at = 0;
    for (unsigned node = 1; node <= 2; ++node) {
        Drive& drive = r->driver.drives[node - 1];
        const uint16_t configured[] = {0, 0, 1, 2, 3, 0, 0, 0, 0};
        std::memcpy(drive.io, configured, sizeof configured);
        const E::RouteRecord& record = r->run(node == 1 ? "i1,1" : "i2,2");
        CHECK(record.failure == E::RouteFailure::NONE && record.terminalCount == 38);
        CHECK(record.limitsChecked && record.softLimitState == 1 && record.limitCheckCode == 0);
        const uint8_t masks[] = {4, 2, 1, 1};
        for (unsigned method = 0; method < 4; ++method)
            CHECK(record.homeCheckCode[method] && record.homeSwitchMask[method] == masks[method]);
        expectUploads(*r, at, node, IDENTITY, 9);
        for (uint8_t sub = 0; sub <= 8; ++sub, ++at)
            CHECK(upload(r->driver.requests[at], node, 0x2400, sub));
        expectUploads(*r, at, node, FULL, 9);
        expectUploads(*r, at, node, tail, unsigned(sizeof tail / sizeof tail[0]));
        CHECK(at == r->driver.requests.size() && r->downloadsFrom(0) == 0);
        CHECK(record.terminals[34].index == 0x2202 && record.terminals[34].size == 2);
        CHECK(record.terminals[35].index == 0x607d && record.terminals[35].subindex == 0 &&
              record.terminals[35].size == 2);
        CHECK(has(r->dump(), "TRIAL_LIMIT_CHECK soft=1 guard=0"));
        r->release();
    }

    scenario = "limits-snapshot-no-later-reads";
    std::unique_ptr<Rig> lost(new Rig);
    lost->driver.drives[0].silentIndex = 0x60fd;
    const E::RouteRecord& record = lost->run("i1,1");
    CHECK(record.failure == E::RouteFailure::SERVICE && record.terminalCount == 28);
    lost->turns(5);
    CHECK(lost->downloadsFrom(0) == 0);
    // The failed object ends this plan. The owner may run its normal timeout abort and read-only
    // retirement marker. Neither continues to the homing or limit reads.
    CHECK(lost->driver.requests.size() == 30 && upload(lost->driver.requests[27], 1, 0x60fd) &&
          timeoutAbort(lost->driver.requests[28], 1, 0x60fd) && upload(lost->driver.requests[29], 1, 0x1000));
}
const char* INPUT_TRIAL = "j1,2,1,3,1,1,16,0,1,2,3,0,0,0,0";
void inputTrialDrive(Drive& drive) {
    const uint16_t configured[] = {16, 0, 1, 2, 3, 0, 0, 0, 0};
    std::memcpy(drive.io, configured, sizeof configured);
    drive.monitor = L::MONITOR_RELEASED;
    drive.status = 0x8050;
    drive.digitalInputs = 0;
    drive.inputTrialLevels = true;
}
void testInputTrial() {
    scenario = "isolated O2 preserves assignments and restores before reuse";
    for (unsigned di : {1u, 2u, 0u}) {
        std::unique_ptr<Rig> isolated(new Rig);
        Drive& node = isolated->driver.drives[0];
        inputTrialDrive(node);
        const std::string line = "j1,2,1," + std::to_string(di) + ",2,1,16,0,1,2,3,0,0,0,0";
        const auto& result = isolated->run(line);
        CHECK(result.failure == E::RouteFailure::NONE && result.inputRestored && !result.inputNeedsReview);
        CHECK(isolated->downloadsFrom(0) == 2 && node.io[1] == 0);
        const uint8_t set[] = {0x2b, 0, 0x24, 1, uint8_t(1u << di), 0, 0, 0};
        const uint8_t reset[] = {0x2b, 0, 0x24, 1, 0, 0, 0, 0};
        CHECK(download(isolated->driver.requests[28], 1, set) && download(isolated->driver.requests[87], 1, reset));
        std::unique_ptr<Rig> stale(new Rig);
        inputTrialDrive(stale->driver.drives[0]);
        stale->driver.drives[0].io[6] = 99;
        CHECK(stale->run(line).failure != E::RouteFailure::NONE && !stale->downloadsFrom(0));
    }
    scenario = "input trial restore";
    std::unique_ptr<Rig> r(new Rig);
    Drive& drive = r->driver.drives[0];
    inputTrialDrive(drive);
    const E::RouteRecord& record = r->run(INPUT_TRIAL);
    CHECK(record.failure == E::RouteFailure::NONE && record.terminalCount == 107);
    CHECK(record.inputEdited && record.inputRestored && !record.inputNeedsReview);
    CHECK(record.cycles == 3 && !r->route.inputReviewNode() && drive.io[1] == 0);
    CHECK(r->downloadsFrom(0) == 2);
    const uint8_t edit[] = {0x2b, 0, 0x24, 1, 8, 0, 0, 0};
    const uint8_t restore[] = {0x2b, 0, 0x24, 1, 0, 0, 0, 0};
    CHECK(download(r->driver.requests[28], 1, edit) && download(r->driver.requests[87], 1, restore));
    for (unsigned index : {41u, 51u, 61u}) {
        CHECK(record.terminals[index].index == 0x2101 && record.terminals[index].data[0] == 8);
        CHECK(record.terminals[index + 6].index == 0x60fd && record.terminals[index + 6].data[0] == 0);
    }
    CHECK(has(r->dump(), "TRIAL_INPUT_EDIT edited=1 restored=1 review=0 samples=3"));
    for (unsigned i = 0; i < 20; ++i)
        r->heartbeat(1 + i % 2);
    CHECK(record.tailCount == 20 && !record.tailOverflow);
    r->release();

    scenario = "boot after final input restore upload before route settlement";
    {
        std::unique_ptr<Rig> interrupted(new Rig);
        inputTrialDrive(interrupted->driver.drives[0]);
        CHECK(!interrupted->start(INPUT_TRIAL));
        for (unsigned i = 0; i < 2000 && interrupted->driver.requests.size() < 97; ++i)
            interrupted->turn();
        CHECK(interrupted->driver.requests.size() == 97 &&
              download(interrupted->driver.requests[87], 1, restore));
        interrupted->console.now += 1000;
        interrupted->driver.deliver();
        interrupted->firmware.service();
        interrupted->driver.push(frame(0x701, 1));
        interrupted->turn();
        const auto& result = *interrupted->route.record();
        CHECK(result.terminal && result.failure != E::RouteFailure::NONE &&
              result.inputEdited && !result.inputRestored && result.inputNeedsReview);
        CHECK(result.settingsState == uint8_t(L::SettingsState::FAILED) &&
              result.settingsOutcome == uint8_t(M::ReadOutcome::INVALIDATED));
        CHECK(result.settingsConfirmed == 2 && !result.settingsUncertain &&
              interrupted->route.inputReviewNode() == 1 && interrupted->downloadsFrom(0) == 2);
    }

    scenario = "input trial fresh baseline disagreement";
    drive.io[7] = 7;
    const E::RouteRecord& mismatch = r->run("j1,3,1,3,1,1,16,0,1,2,3,0,0,0,0");
    CHECK(mismatch.failure == E::RouteFailure::REFUSED && mismatch.terminalCount == 28 &&
          !mismatch.inputEdited && !mismatch.inputNeedsReview && r->downloadsFrom(0) == 2);
    r->release();

    scenario = "input function and restore on node two";
    Drive& other = r->driver.drives[1];
    inputTrialDrive(other);
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& function = r->run("j2,4,1,3,0,7,16,0,1,2,3,0,0,0,0");
    const uint8_t assign[] = {0x2b, 0, 0x24, 5, 7, 0, 0, 0};
    const uint8_t unassign[] = {0x2b, 0, 0x24, 5, 0, 0, 0, 0};
    CHECK(function.failure == E::RouteFailure::NONE && function.inputRestored && other.io[5] == 0);
    CHECK(r->downloadsFrom(first) == 2 && download(r->driver.requests[first + 28], 2, assign) &&
          download(r->driver.requests[first + 87], 2, unassign));
    r->driver.push(frame(0x81, 8));
    r->turns(1);
    CHECK(!r->route.inputReviewNode());
    r->driver.push(frame(0x82, 8)); // Same node, after the published terminal.
    r->turns(1);
    CHECK(r->route.inputReviewNode() == 2 && function.failure == E::RouteFailure::NONE &&
          !function.inputNeedsReview);

    scenario = "lost input write acknowledgement";
    std::unique_ptr<Rig> lost(new Rig);
    Drive& silent = lost->driver.drives[0];
    inputTrialDrive(silent);
    silent.silentIndex = 0x2400;
    silent.writesOnly = true;
    const E::RouteRecord& uncertain = lost->run(INPUT_TRIAL);
    CHECK(uncertain.failure == E::RouteFailure::SERVICE && uncertain.inputNeedsReview &&
          !uncertain.inputEdited && !uncertain.inputRestored && lost->downloadsFrom(0) == 1);
    lost->release();
    CHECK(std::strcmp(lost->start("i2,3"), "input-review") == 0);
    CHECK(!lost->start("S2,3,1,2,2000,3000,500"));
    CHECK(lost->route.inputReviewNode() == 1);

    scenario = "changed 6041 after acknowledged input write";
    std::unique_ptr<Rig> changed(new Rig);
    inputTrialDrive(changed->driver.drives[0]);
    CHECK(!changed->start(INPUT_TRIAL));
    for (unsigned i = 0; i < 500 && !changed->downloadsFrom(0); ++i)
        changed->turns(1);
    CHECK(changed->downloadsFrom(0) == 1);
    changed->driver.drives[0].status = 0x8010;
    for (unsigned i = 0; i < 500 && changed->route.active(); ++i)
        changed->turns(1);
    const E::RouteRecord& drift = *changed->route.record();
    CHECK(drift.terminal && drift.failure == E::RouteFailure::OBSERVATION && drift.inputNeedsReview &&
          !drift.inputRestored && changed->downloadsFrom(0) == 1);
    for (bool emergency : {false, true}) {
        std::unique_ptr<Rig> late(new Rig);
        inputTrialDrive(late->driver.drives[0]);
        CHECK(!late->start(INPUT_TRIAL));
        for (unsigned i = 0; i < 2000 && !late->route.record()->inputRestored; ++i)
            late->turns(1);
        CHECK(late->route.record()->inputRestored && late->route.active());
        if (emergency)
            late->driver.push(frame(0x81, 8)); // Even the no-error EMCY ends this input series.
        else
            late->driver.drives[0].status = 0x8010;
        for (unsigned i = 0; i < 500 && late->route.active(); ++i)
            late->turns(1);
        const E::RouteRecord& affected = *late->route.record();
        CHECK(affected.terminal && affected.failure == E::RouteFailure::OBSERVATION &&
              affected.inputRestored && affected.inputNeedsReview && late->route.inputReviewNode() == 1);
        CHECK(affected.emcy == emergency && late->downloadsFrom(0) == 2);
        late->release();
        CHECK(std::strcmp(late->start(INPUT_TRIAL), "input-review") == 0);
    }
}
// Packet 4 and packet 22 step 2: the full read, 1003:00 and only the entries its count names, then
// 1001 and 603F again. Uploads only, each through its own grant; every value is this fake's.
void testHistoryReads() {
    scenario = "history";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    d.historyCount = 2;
    d.history[0] = 0x00001234;
    d.history[1] = 0xff007531;
    d.history[2] = 0x0badf00d; // Past the count: never read.
    d.history[3] = 0x80000001;
    d.history[4] = 0x00000005;
    d.errorCodeAfterHistory = 0x7531;
    const E::RouteRecord& rec = r->run("H1,5");
    CHECK(rec.failure == E::RouteFailure::NONE && !rec.evidenceLost && rec.terminalCount == 14);
    size_t at = 0;
    expectUploads(*r, at, 1, FULL, 9);
    const Address two[] = {{0x1003, 0}, {0x1003, 1}, {0x1003, 2}, {0x1001, 0}, {0x603f, 0}};
    expectUploads(*r, at, 1, two, 5);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(0) == 0);
    for (unsigned i = 0; i < rec.terminalCount; ++i)
        CHECK(rec.terminals[i].outcome == uint8_t(C::SdoOutcome::SUCCESS) &&
              rec.terminals[i].direction == uint8_t(C::SdoDirection::UPLOAD));
    CHECK(rec.historyPresent && rec.historyCount == 2 && rec.history[0] == 0x00001234 &&
          rec.history[1] == 0xff007531 && rec.history[2] == 0 && rec.history[3] == 0);
    // 603F before the 1003 read is its own terminal; the read after it shows the fake's change.
    CHECK(rec.terminals[1].index == 0x603f && rec.terminals[1].data[0] == 0 && rec.terminals[1].data[1] == 0);
    CHECK(rec.terminals[13].index == 0x603f && rec.terminals[13].data[0] == 0x31 && rec.terminals[13].data[1] == 0x75);
    CHECK(rec.last.blocks == 0x01 && rec.last.errorCode == 0x7531 && rec.last.errorRegister == 0);
    CHECK(rec.motionTotal == 0 && rec.caseCount == 0 && r->route.motionAdmissions() == 0);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL id=5 node=1 route=history failure=0 why=none lost=0 terminals=14 "));
    CHECK(has(text, " summaries=4 step=3 cycles=0 motion=0 case=0 unsettled=0 "));
    CHECK(has(text, "TRIAL_PLAN route=history node=1 trial=5 attended=0\n"));
    CHECK(has(text, "TRIAL_LAST passed=1 blocks=01 1001=00 603f=7531 2100=0000 6041=0000 6061=00 6064=0 606c=0\n"));
    CHECK(has(text, "TRIAL_HISTORY count=2 e1=00001234 e2=ff007531\n"));
    CHECK(has(text, "object=1003:02 dir=0 outcome=0 ack=1") && !has(text, "object=1003:03"));
    r->release();
    // An empty history on the other node: 1003:00 alone, then the errors again.
    scenario = "history-empty";
    size_t first = r->driver.requests.size();
    const E::RouteRecord& empty = r->run("H2,6");
    CHECK(empty.failure == E::RouteFailure::NONE && empty.terminalCount == 12 && empty.historyPresent &&
          empty.historyCount == 0);
    at = first;
    expectUploads(*r, at, 2, FULL, 9);
    const Address none[] = {{0x1003, 0}, {0x1001, 0}, {0x603f, 0}};
    expectUploads(*r, at, 2, none, 3);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(first) == 0);
    CHECK(has(r->dump(), "TRIAL_HISTORY count=0\n"));
    r->release();
    // Four entries fill the route's terminal bound exactly.
    scenario = "history-full";
    d.historyCount = 4;
    first = r->driver.requests.size();
    CHECK(r->run("H1,7").failure == E::RouteFailure::NONE && r->route.record()->terminalCount == 16);
    at = first + 9;
    const Address four[] = {{0x1003, 0}, {0x1003, 1}, {0x1003, 2}, {0x1003, 3}, {0x1003, 4}, {0x1001, 0}, {0x603f, 0}};
    expectUploads(*r, at, 1, four, 7);
    CHECK(at == r->driver.requests.size());
    CHECK(has(r->dump(), "TRIAL_HISTORY count=4 e1=00001234 e2=ff007531 e3=0badf00d e4=80000001\n"));
    r->release();
    // A count above four fails the library's read after 1003:00: no entry and nothing after it.
    scenario = "history-count";
    d.historyCount = 5;
    first = r->driver.requests.size();
    const E::RouteRecord& over = r->run("H1,8");
    CHECK(over.failure == E::RouteFailure::SERVICE && std::strcmp(over.why, "read") == 0 && over.terminalCount == 10);
    CHECK(r->driver.requests.size() == first + 10 && upload(r->driver.requests.back(), 1, 0x1003, 0));
    CHECK(!over.historyPresent && over.last.blocks == 0x1d && r->downloadsFrom(first) == 0);
    text = r->dump();
    CHECK(has(text, " summaries=3 ") && !has(text, "TRIAL_HISTORY") && has(text, "object=1003:00 dir=0 outcome=0"));
    r->release();
    // A failed terminal ends the route at once and keeps its abort.
    scenario = "history-abort";
    d.historyCount = 1;
    d.abortIndex = 0x1003;
    first = r->driver.requests.size();
    const E::RouteRecord& aborted = r->run("H1,9");
    CHECK(aborted.failure == E::RouteFailure::SERVICE && aborted.terminalCount == 10 && !aborted.historyPresent);
    const E::RouteTerminal& refused = aborted.terminals[9];
    CHECK(refused.index == 0x1003 && refused.outcome == uint8_t(C::SdoOutcome::SERVER_ABORT) &&
          refused.abortCode == 0x08000020u);
    CHECK(r->driver.requests.size() == first + 10 && r->downloadsFrom(first) == 0);
    CHECK(!has(r->dump(), "TRIAL_HISTORY"));
    // None of these counted as motion: the first motion route after them is admission one, case one.
    CHECK(r->route.motionAdmissions() == 0);
    r->release();
    scenario = "history-then-motion";
    const E::RouteRecord& mode = r->run("M2,10,1,1,200");
    CHECK(mode.failure == E::RouteFailure::NONE && mode.motionTotal == 1 && mode.caseCount == 1);
}
// Packet 15 P2 then P3 then P4 on one power-up of the fake.
void testModeEnableStop() {
    scenario = "mode";
    std::unique_ptr<Rig> r(new Rig);
    const E::RouteRecord& mode = r->run("M1,10,1,3,200");
    // The typed mode select settles on its first cycle, which reads 6061=1.
    CHECK(mode.failure == E::RouteFailure::NONE && mode.cycles == 1 && mode.checkPresent && mode.checkPassed &&
          mode.modeRequested && mode.firstPresent);
    size_t at = 0;
    expectUploads(*r, at, 1, IDENTITY, 9); // Prompt 57: the mode select compares the identity.
    expectUploads(*r, at, 1, FULL, 9);
    const Address rest[] = {{0x6081, 0}, {0x6083, 0}, {0x6084, 0}, {0x1017, 0}, {0x607a, 0}, {0x60ff, 0}};
    expectUploads(*r, at, 1, rest, 6);
    expectUploads(*r, at, 1, FULL, 9); // The second full read, which the library judges.
    const uint8_t modeOne[8] = {0x2f, 0x60, 0x60, 0, 1, 0, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, modeOne));
    expectUploads(*r, at, 1, IMAGE, 7); // The library's cycle: 2100..2102, 6041, 6061, 6064, 606C.
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(0) == 1 && r->driver.drives[0].mode == 1);
    CHECK(mode.motionTotal == 1 && mode.caseCount == 1 && !r->one.motionHistoryWritten());
    const L::ActionContext& select = r->one.clearAction();
    CHECK(select.actionKind == M::ActionKind::SELECT_MODE && select.state == M::ActionState::SUCCEEDED &&
          select.modeSelect.start == L::ModeSelectStart::POWER_UP && select.modeSelect.requestedModeRaw == 1 &&
          select.execution == M::ActionExecution::ACKNOWLEDGED &&
          select.completion == M::ActionCompletion::OBSERVED);
    // This fake's firmware fields are its own: the write ran, flagged firmware unqualified.
    CHECK(select.modeSelect.identity.outcome == L::IdentityOutcome::CONFIRMED &&
          select.modeSelect.identity.firmwareUnqualified &&
          select.modeSelect.identity.observed.firmwareCode == FIRMWARE);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_FIRST passed=1 blocks=1d 1001=00 603f=0000 2100=0001 6041=8037 6061=00"));
    CHECK(has(text, "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0001 6041=8037 6061=00"));
    CHECK(has(text, "TRIAL_MODE own=1 start=2 requested=1 from=0 state=2 outcome=1 exec=1 completion=1 "
                    "uncertain=0 effects=1 observations=1 "));
    CHECK(has(text, " wout=0 ack=1 s0=8037 m0=0001 p0=0 s1=8037 m1=0001 mode=1 p1=0 v1=0\n"));
    r->release();
    // No per-boot history since prompt 57: a second MODE_ONE is admitted and judged on its fresh reads. The
    // drive reports mode 1 now, so the power-up check refuses before any write.
    const size_t again = r->driver.requests.size();
    const E::RouteRecord& twice = r->run("M1,11,1,3,200");
    CHECK(twice.failure == E::RouteFailure::PREREQUISITE && std::strcmp(twice.why, "mode") == 0 &&
          r->downloadsFrom(again) == 0);
    r->release();
    // A bounded reply after its handoff qualifies service, so no heartbeat is needed first.

    scenario = "enable";
    const size_t enableStart = r->driver.requests.size();
    const E::RouteRecord& enable = r->run("E1,12,1,1,1,32823,5000,120,10000,900");
    CHECK(enable.failure == E::RouteFailure::NONE && enable.enableRequested);
    const L::ActionContext& c = r->one.enableAction();
    CHECK(c.state == M::ActionState::SUCCEEDED && c.outcome == M::ActionOutcome::OBSERVED);
    CHECK(c.enable.evidence.trial == 12 && c.enable.evidence.powerUpShaft == L::ShaftObservation::FREE);
    // Prompt 57: the identity read comes first. This fake reports the measured product fields and its own
    // firmware fields, so the enable runs, flagged firmware unqualified with both tuples kept.
    CHECK(c.enable.identity.outcome == L::IdentityOutcome::CONFIRMED && c.enable.identity.expectedMatch &&
          c.enable.identity.firmwareUnqualified && c.enable.identity.observed.firmwareCode == FIRMWARE &&
          c.enable.identity.expected.firmwareCode == L::measuredIdentity().firmwareCode);
    at = enableStart;
    expectUploads(*r, at, 1, IDENTITY, 9);
    expectUploads(*r, at, 1, FULL, 9);
    CHECK(upload(r->driver.requests[at++], 1, 0x607a) && upload(r->driver.requests[at++], 1, 0x60ff));
    const uint16_t words[] = {6, 7, 15};
    const Address cycle[] = {{0x2100, 0}, {0x2101, 0}, {0x2102, 0}, {0x6041, 0}, {0x6061, 0}, {0x6064, 0}, {0x606c, 0}};
    for (uint16_t w : words) {
        const uint8_t bytes[8] = {0x2b, 0x40, 0x60, 0, uint8_t(w), 0, 0, 0};
        CHECK(download(r->driver.requests[at++], 1, bytes));
        expectUploads(*r, at, 1, cycle, 7);
    }
    CHECK(at == r->driver.requests.size());
    CHECK(r->one.latestControl() && r->one.latestControl()->transfer.data[0] == 0x0f);
    text = r->dump();
    CHECK(has(text, "TRIAL_PLAN route=enable node=1 trial=12 attended=1 start=1 shaft=1 status=8037 pt=5000 vt=120"));
    CHECK(has(text, "TRIAL_ENABLE own=1 state=2"));
    CHECK(has(text, "TRIAL_ENABLE_STEP word=15 present=1 status=8037"));
    r->release();

    scenario = "stop";
    const size_t stopStart = r->driver.requests.size();
    const E::RouteRecord& stop = r->run("S1,13,1,1,2000,0,200");
    CHECK(stop.failure == E::RouteFailure::NONE && stop.stopRequested &&
          stop.stopPathRequested == uint8_t(E::StopPath::CONFIRMED));
    at = stopStart;
    const Address stopState[] = {{0x2100, 0}, {0x2101, 0}, {0x2102, 0}, {0x6041, 0}, {0x6061, 0}};
    expectUploads(*r, at, 1, stopState, 5);
    const uint8_t halt[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0x01, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, halt));
    CHECK(r->driver.drives[0].lastWord == 0x010f && r->downloadsFrom(stopStart) == 1);
    text = r->dump();
    CHECK(has(text, "TRIAL_STOP kind=1 path=1 final=4 own=1 state=2"));
    CHECK(has(text, "TRIAL_BEST_EFFORT which=0 own=0"));
    r->release();
    // The 010F does not establish a 000F again, so a position experiment is refused.
    CHECK(std::strcmp(r->start("P1,14,1,0,16,1,1000,1000,4,250,0,0,0,0,0"), "control") == 0);
}
// Packet 19: the reviewed native writes in order, one trigger, fresh cycles and a named stop.
void testPosition() {
    scenario = "position";
    std::unique_ptr<Rig> r(new Rig);
    r->run("M1,1,1,1,200");
    r->release();
    r->heartbeat(1);
    r->run("E1,2,1,1,1,32823,5000,120,10000,900");
    r->release();
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& p = r->run("P1,3,1,0,16,1,1000,1000,6,100,1,2,2000,0,250");
    CHECK(p.failure == E::RouteFailure::NONE && p.checkPassed && p.cycles == 2 && p.stopRequested);
    CHECK(p.motionTotal == 4 && p.caseCount == 1);
    size_t at = first;
    expectUploads(*r, at, 1, DRIVER_GROUP, 2);
    expectUploads(*r, at, 1, FULL, 9);
    const Address before[] = {{0x6081, 0}, {0x6083, 0}, {0x6084, 0}, {0x607a, 0}};
    expectUploads(*r, at, 1, before, 4);
    const uint8_t writes[5][8] = {{0x23, 0x7a, 0x60, 0, 16, 0, 0, 0},
                                  {0x23, 0x81, 0x60, 0, 1, 0, 0, 0},
                                  {0x23, 0x83, 0x60, 0, 0xe8, 3, 0, 0},
                                  {0x23, 0x84, 0x60, 0, 0xe8, 3, 0, 0},
                                  {0x2b, 0x40, 0x60, 0, 0x1f, 0, 0, 0}};
    for (const auto& bytes : writes)
        CHECK(download(r->driver.requests[at++], 1, bytes));
    expectUploads(*r, at, 1, IMAGE, 7);
    expectUploads(*r, at, 1, IMAGE, 7);
    const uint8_t halt[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0x01, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, halt));
    CHECK(r->downloadsFrom(first) == 6);
    CHECK(r->one.stopAction(L::StopKind::HALT).predecessorWord == 0x001f);
    const std::string text = r->dump();
    CHECK(has(text, "TRIAL_PLAN route=position node=1 trial=3 attended=1 sp=0 target=16 rpm=1 up=1000 down=1000"));
    CHECK(has(text, "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0001 6041=8037 6061=01 6064=0 606c=0"));
    CHECK(has(text, "TRIAL_LAST passed=1 blocks=1c 1001=00 603f=0000 2100=0004")); // Running, as reported.
    r->release();
    // The session wrote motion: no new enable on it, and no second experiment without a new 000F.
    CHECK(std::strcmp(r->start("E1,4,1,1,1,32823,16,120,10000,900"), "history") == 0);
    CHECK(std::strcmp(r->start("P1,4,1,16,16,1,1000,1000,4,250,0,0,0,0,0"), "control") == 0);
}
// Prerequisites refuse before any write; a lost reply ends the route with nothing after it.
void testPrerequisitesAndLostReplies() {
    scenario = "mode-prerequisite";
    std::unique_ptr<Rig> r(new Rig);
    r->driver.drives[0].mode = 1;
    const E::RouteRecord& m = r->run("M1,1,1,3,200");
    CHECK(m.failure == E::RouteFailure::PREREQUISITE && std::strcmp(m.why, "mode") == 0);
    CHECK(r->downloadsFrom(0) == 0 && m.terminalCount == 9 + 24); // The identity and both full reads come first.
    r->release();
    r->driver.drives[0].mode = 0;
    r->driver.drives[0].velocity = 2;
    CHECK(r->run("M1,2,1,3,200").failure == E::RouteFailure::PREREQUISITE);
    CHECK(std::strcmp(r->route.record()->why, "velocity") == 0 && r->downloadsFrom(0) == 0);
    r->release();
    r->driver.drives[0].velocity = 0;

    scenario = "mode-alarm";
    r->driver.drives[0].alarmAfterMode = L::MONITOR_ALARM;
    const E::RouteRecord& alarm = r->run("M1,3,1,5,200");
    // The library's cycle reports the alarm: outside the mode select's scope, kept, nothing written again.
    CHECK(alarm.failure == E::RouteFailure::ACTION && std::strcmp(alarm.why, "mode") == 0);
    CHECK(alarm.cycles == 1 && r->downloadsFrom(0) == 1);
    CHECK(r->one.clearAction().outcome == M::ActionOutcome::OBSERVATION_SCOPE &&
          r->one.clearAction().execution == M::ActionExecution::ACKNOWLEDGED &&
          r->one.clearAction().completion == M::ActionCompletion::NOT_OBSERVED);
    r->release();

    scenario = "mode-lost";
    std::unique_ptr<Rig> lost(new Rig);
    lost->driver.drives[1].silentIndex = 0x6060;
    const E::RouteRecord& l = lost->run("M2,1,1,3,200");
    // The library keeps the lost reply UNKNOWN and uncertain, and never resends the 6060.
    CHECK(l.failure == E::RouteFailure::ACTION && std::strcmp(l.why, "mode") == 0);
    CHECK(lost->two.clearAction().execution == M::ActionExecution::UNKNOWN && lost->two.clearAction().uncertain &&
          lost->two.clearAction().outcome == M::ActionOutcome::SERVICE_TIMEOUT);
    // The 6060 write's reply is lost: its cleanup abort follows at once.
    const size_t write = lost->driver.requests.size() - 2;
    CHECK(lost->downloadsFrom(0) == 1 && lost->driver.requests[write].data[0] == 0x2f &&
          timeoutAbort(lost->driver.requests[write + 1], 2, 0x6060));
    lost->turns(2000);
    // Under the bench image's default reuse policy the owner then reads its marker 1000:00 once,
    // which the fake answers, and reopens the route. That repairs only the channel.
    CHECK(lost->driver.requests.size() == write + 3 && upload(lost->driver.requests[write + 2], 2, 0x1000));
    CHECK(lost->firmware.owner().stats().markers == 1 && !lost->services.unresolved(1));
    CHECK(lost->downloadsFrom(0) == 1); // Never replayed.
    lost->release();
    // The mode may have changed unacknowledged: the session's record refuses any enable, also on
    // the reopened route, so no repair replays or builds on the uncertain write.
    CHECK(lost->two.motionHistoryWritten());
    CHECK(lost->start("E2,2,1,1,1,32823,5000,120,10000,900") != nullptr);
    CHECK(lost->downloadsFrom(0) == 1);

    scenario = "position-prerequisite";
    std::unique_ptr<Rig> p(new Rig);
    p->run("M1,1,1,1,200");
    p->release();
    p->heartbeat(1);
    p->run("E1,2,1,1,1,32823,5000,120,10000,900");
    p->release();
    const size_t first = p->driver.requests.size();
    const E::RouteRecord& wrong = p->run("P1,3,1,5,16,1,1000,1000,4,100,0,0,0,0,0");
    CHECK(wrong.failure == E::RouteFailure::PREREQUISITE && std::strcmp(wrong.why, "position") == 0);
    CHECK(p->downloadsFrom(first) == 0);
    p->release();

    scenario = "position-trigger-lost";
    p->driver.drives[0].silentIndex = 0x6040;
    p->driver.drives[0].silentWord = 0x001f;
    const size_t second = p->driver.requests.size();
    const E::RouteRecord& trigger = p->run("P1,4,1,0,16,1,1000,1000,4,100,1,2,2000,0,200");
    CHECK(trigger.failure == E::RouteFailure::SERVICE && std::strcmp(trigger.why, "uncertain") == 0);
    CHECK(p->downloadsFrom(second) == 5 && !trigger.stopRequested); // No stop follows by itself.
    p->turns(500);
    CHECK(p->downloadsFrom(second) == 5);
    p->dump();
}
// Enable refusals and withdrawals: the measured power-up start, EMCY and a local abort.
void testEnableWithdrawals() {
    scenario = "enable-measured-power-up";
    // Fix round c: start 1 is the measured power-up enable. The line's reviewed values (here 607A 5001 and
    // 6041 8036, neither what the drive reports) and shaft (0, none recorded) are recorded but not consulted: the fresh report
    // alone decides, and the drive's measured power-up report runs the three words.
    std::unique_ptr<Rig> r(new Rig);
    r->run("M1,1,1,1,200");
    r->release();
    r->heartbeat(1);
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& measured = r->run("E1,2,1,1,0,32822,5001,120,10000,900");
    CHECK(measured.failure == E::RouteFailure::NONE && measured.enableRequested && r->downloadsFrom(first) == 3);
    CHECK(r->one.enableAction().enable.evidence.gate == L::EnableGate::MEASURED &&
          r->one.enableAction().enable.start == L::EnableStart::POWER_UP);
    CHECK(has(r->dump(), "TRIAL_ENABLE own=1 state=2"));
    r->release();

    scenario = "enable-refused";
    // Start 1 names the power-up start: a fresh released report is another start, refused before any word
    // whatever the line says.
    std::unique_ptr<Rig> f(new Rig);
    f->run("M1,1,1,1,200");
    f->release();
    f->heartbeat(1);
    f->driver.drives[0].monitor = 0x0011; // Released and in place: the released standstill.
    f->driver.drives[0].status = 0x8050;
    const size_t before = f->driver.requests.size();
    const E::RouteRecord& refused = f->run("E1,3,1,1,1,32807,5000,120,10000,900");
    CHECK(refused.failure == E::RouteFailure::REFUSED && refused.statusPresent && f->downloadsFrom(before) == 0);
    CHECK(has(f->dump(), "TRIAL_STATUS code="));
    f->release();

    scenario = "enable-emcy";
    std::unique_ptr<Rig> e(new Rig);
    e->run("M1,1,1,1,200");
    e->release();
    e->heartbeat(1);
    const size_t start = e->driver.requests.size();
    CHECK(!e->start("E1,2,1,1,1,32823,5000,120,10000,900"));
    for (unsigned i = 0; i < 4000 && e->downloadsFrom(start) < 1; ++i)
        e->turn();
    M::Frame emcy = frame(0x81, 8);
    emcy.data[0] = 0x10;
    emcy.data[1] = 0xff;
    e->driver.push(emcy);
    for (unsigned i = 0; i < 80000 && e->route.active(); ++i)
        e->turn();
    const E::RouteRecord& fault = *e->route.record();
    CHECK(fault.failure == E::RouteFailure::OBSERVATION && std::strcmp(fault.why, "emcy") == 0 && fault.emcy);
    CHECK(e->downloadsFrom(start) == 1); // Word 6 only: no word follows a routed fault.
    CHECK(e->one.enableAction().outcome == M::ActionOutcome::DRIVE_FAULT);
    CHECK(has(e->dump(), "TRIAL_EMCY data=10ff"));
    e->release();

    scenario = "enable-abort";
    std::unique_ptr<Rig> a(new Rig);
    a->run("M1,1,1,1,200");
    a->release();
    a->heartbeat(1);
    const size_t mark = a->driver.requests.size();
    CHECK(!a->start("E1,2,1,1,1,32823,5000,120,10000,900"));
    for (unsigned i = 0; i < 4000 && a->downloadsFrom(mark) < 1; ++i)
        a->turn();
    CHECK(!a->route.abort(a->console.now));
    CHECK(std::strcmp(a->route.abort(a->console.now), "already") == 0);
    for (unsigned i = 0; i < 80000 && a->route.active(); ++i)
        a->turn();
    CHECK(a->route.record()->failure == E::RouteFailure::ABORTED);
    CHECK(a->downloadsFrom(mark) == 1);
    CHECK(a->one.enableAction().outcome == M::ActionOutcome::CANCELLED);
    a->turns(500);
    CHECK(a->downloadsFrom(mark) == 1); // No stop was sent.
}
// The stop's policy decides: refused without history, best effort only when allowed.
void testStopPolicy() {
    scenario = "stop-refused";
    std::unique_ptr<Rig> r(new Rig);
    const E::RouteRecord& refused = r->run("S1,1,1,2,2000,0,200");
    CHECK(refused.failure == E::RouteFailure::REFUSED && std::strcmp(refused.why, "stop") == 0);
    CHECK(r->downloadsFrom(0) == 0 && refused.stopPathRequested == uint8_t(E::StopPath::NONE));
    r->release();
    scenario = "stop-best-effort";
    // A fresh idle report in mode 0 refuses even the fallback; nothing says what 000B does there.
    CHECK(r->run("S1,2,1,1,2000,3000,200").failure == E::RouteFailure::REFUSED && r->downloadsFrom(0) == 0);
    r->release();
    // In mode 1 with no latest controlword, only the policy's best-effort branch remains.
    r->driver.drives[0].mode = 1;
    const E::RouteRecord& fallback = r->run("S1,3,1,2,2000,3000,200");
    CHECK(fallback.failure == E::RouteFailure::ACTION && std::strcmp(fallback.why, "best-effort") == 0);
    const uint8_t quick[8] = {0x2b, 0x40, 0x60, 0, 0x0b, 0, 0, 0};
    CHECK(download(r->driver.requests.back(), 1, quick) && r->downloadsFrom(0) == 1);
    const std::string text = r->dump();
    CHECK(has(text, "TRIAL_BEST_EFFORT which=0 own=1"));
    r->release();
    // A best-effort stop leaves its route unresolved, and nothing here reopens it. The route is refused
    // before it opens, reserves or sends anything; the stop's session stays open as it was.
    const size_t sent = r->driver.requests.size();
    CHECK(r->services.unresolved(0) && r->one.isOpen());
    CHECK(std::strcmp(r->start("A1,4"), "unresolved") == 0 && r->one.isOpen() && !r->route.record());
    r->turns(100);
    CHECK(r->driver.requests.size() == sent && r->route.motionAdmissions() == 3);
}
// Three per route and node, twelve in all, counted at admission whatever the outcome.
void testMotionBudget() {
    scenario = "budget";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    const auto id = [&trial]() { return std::to_string(++trial); };
    for (unsigned node = 1; node <= 2; ++node)
        for (unsigned i = 0; i < 3; ++i) {
            // No latest controlword and no best-effort branch: refused by the session, sends nothing.
            CHECK(r->run("S" + std::to_string(node) + "," + id() + ",1,1,100,0,10").failure ==
                  E::RouteFailure::REFUSED);
            r->release();
        }
    CHECK(std::strcmp(r->start("S1," + id() + ",1,2,100,0,10"), "budget") == 0);
    CHECK(r->route.motionAdmissions() == 6);
    for (unsigned node = 1; node <= 2; ++node) {
        r->run("M" + std::to_string(node) + "," + id() + ",1,1,200");
        r->release();
        r->heartbeat(node);
    }
    // A released report under a line naming the power-up start ends each enable before any word (fix round c:
    // the measured start is judged on the fresh report), so none writes.
    for (unsigned node = 0; node < 2; ++node) {
        r->driver.drives[node].monitor = 0x0011;
        r->driver.drives[node].status = 0x8050;
    }
    for (unsigned i = 0; i < 3; ++i) {
        CHECK(r->run("E1," + id() + ",1,1,1,32823,5001,120,10000,900").failure == E::RouteFailure::REFUSED);
        r->release();
    }
    CHECK(std::strcmp(r->start("E1," + id() + ",1,1,1,32823,5001,120,10000,900"), "budget") == 0);
    CHECK(r->run("E2," + id() + ",1,1,1,32823,5001,120,10000,900").failure == E::RouteFailure::REFUSED);
    r->release();
    CHECK(r->route.motionAdmissions() == 12);
    CHECK(std::strcmp(r->start("E2," + id() + ",1,1,1,32823,5001,120,10000,900"), "budget") == 0);
    CHECK(r->downloadsFrom(0) == 2); // The two 6060 writes.
    // Reads are not motion admissions.
    CHECK(r->run("A1," + id()).failure == E::RouteFailure::NONE);
    // The caps are an optional guard (2026-11-17): turned off, the same lines are admitted and still counted.
    r->release();
    r->route.setCaps(E::RouteCaps());
    for (unsigned i = 0; i < 4; ++i) {
        CHECK(r->run("S1," + id() + ",1,1,100,0,10").failure == E::RouteFailure::REFUSED);
        r->release();
    }
    CHECK(r->route.motionAdmissions() == 16);
}
// A read abort ends after the in-flight upload settles, with nothing after it.
void testReadAbort() {
    scenario = "read-abort";
    std::unique_ptr<Rig> r(new Rig);
    CHECK(!r->start("U1,1"));
    r->turns(20);
    CHECK(!r->route.abort(r->console.now));
    for (unsigned i = 0; i < 1000 && r->route.active(); ++i)
        r->turn();
    const size_t sent = r->driver.requests.size();
    CHECK(r->route.record()->failure == E::RouteFailure::ABORTED && sent < 45);
    r->turns(200);
    CHECK(r->driver.requests.size() == sent);
    CHECK(has(r->dump(), "why=abort"));
}
// ------------------------------------------------------------------ packet 19 and 20 closing audit
// Turn until the active route completed `count` observation cycles, or ended.
void untilCycles(Rig& r, unsigned count) {
    for (unsigned i = 0; i < 80000 && r.route.active() && r.route.record()->cycles < count; ++i)
        r.turn();
}
void finishRoute(Rig& r) {
    for (unsigned i = 0; i < 80000 && r.route.active(); ++i)
        r.turn();
    CHECK(!r.route.active() && r.route.record() && r.route.record()->terminal);
}
unsigned wordsFrom(const Rig& r, size_t first, unsigned node, uint16_t word) {
    const uint8_t bytes[8] = {0x2b, 0x40, 0x60, 0, uint8_t(word), uint8_t(word >> 8), 0, 0};
    unsigned count = 0;
    for (size_t i = first; i < r.driver.requests.size(); ++i)
        count += download(r.driver.requests[i], node, bytes);
    return count;
}
std::string id(uint32_t& trial) { return std::to_string(++trial); }
// P2 and P3 on one node, as the earlier suites run them: the latest acknowledged word is then 000F.
void enabled(Rig& r, uint32_t& trial, unsigned node = 1) {
    const std::string n = std::to_string(node);
    CHECK(r.run("M" + n + "," + id(trial) + ",1,1,200").failure == E::RouteFailure::NONE);
    r.release();
    r.heartbeat(node);
    CHECK(r.run("E" + n + "," + id(trial) + ",1,1,1,32823,5000,120,10000,900").failure == E::RouteFailure::NONE);
    r.release();
    CHECK(r.session(node).latestControl() && r.session(node).latestControl()->transfer.data[0] == 0x0f);
}
std::string position(unsigned node, uint32_t& trial, int sp, int target, unsigned cycles = 4, unsigned interval = 100,
                     const char* stop = "0,0,0,0,0") {
    return "P" + std::to_string(node) + "," + id(trial) + ",1," + std::to_string(sp) + "," + std::to_string(target) +
           ",1,1000,1000," + std::to_string(cycles) + "," + std::to_string(interval) + "," + stop;
}
// The predecessor a REARM names: 1 POSITION's 001F, 2 its planned HALT's 010F, 3 RELATIVE's 005F.
std::string rearm(unsigned node, uint32_t& trial, unsigned cycles = 3, unsigned interval = 100, unsigned attended = 1,
                  unsigned predecessor = 1) {
    return "R" + std::to_string(node) + "," + id(trial) + "," + std::to_string(attended) + "," +
           std::to_string(predecessor) + "," + std::to_string(cycles) + "," + std::to_string(interval);
}
// The host's line for MOVE. Every evidence value here is this fake's, never a measurement.
struct MoveSpec {
    unsigned attended = 1;
    long sp = 0, target = 16;
    unsigned rpm = 1, up = 1000, down = 1000, deadline = 10000, interval = 1000;
    unsigned long record = 19;
    unsigned as = 1, am = ACCEPT_BIT, av = ACCEPT_BIT, cs = 1, cm = COMPLETE_BIT, cv = COMPLETE_BIT, rule = 1;
    unsigned long dt = DEVICE_TYPE, hw = HARDWARE, sw = SOFTWARE, vid = VENDOR, pc = PRODUCT, rev = REVISION;
    unsigned long mc = MODEL, fc = FIRMWARE;
    unsigned rel = 0; // 0 absolute, 1 relative ACTUAL, 2 relative COMMANDED.
    long base = 0;    // The relative witness position.
    unsigned obs = 0; // The observer node, 0 none.
    const char* stop = "0,0,0,0,0";
};
std::string move(unsigned node, uint32_t& trial, const MoveSpec& m = MoveSpec()) {
    char text[300];
    std::snprintf(text, sizeof text,
                  "G%u,%s,%u,%ld,%ld,%u,%u,%u,%u,%u,%lu,%u,%u,%u,%u,%u,%u,%u,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%u,%ld,%u,%s",
                  node, id(trial).c_str(), m.attended, m.sp, m.target, m.rpm, m.up, m.down, m.deadline, m.interval,
                  m.record, m.as, m.am, m.av, m.cs, m.cm, m.cv, m.rule, m.dt, m.hw, m.sw, m.vid, m.pc, m.rev, m.mc, m.fc,
                  m.rel, m.base, m.obs, m.stop);
    return text;
}
void testParseRearmMove() {
    scenario = "parse-rearm-move";
    E::RoutePlan p;
    const std::string r = "R2,9,1,2,16,5000";
    CHECK(E::parseRouteCommand(r.data(), r.size(), p) && p.kind == E::RouteKind::REARM && p.node == 2 && p.attended &&
          p.predecessor == 2 && p.cycles == 16 && p.intervalMs == 5000);
    uint32_t trial = 40;
    MoveSpec spec;
    spec.sp = -3;
    spec.stop = "2,4,2000,3000,200";
    const std::string g = move(1, trial, spec);
    CHECK(E::parseRouteCommand(g.data(), g.size(), p) && p.kind == E::RouteKind::MOVE && p.trial == 41);
    CHECK(p.startPosition == -3 && p.target == 16 && p.rpm == 1 && p.rampUpMs == 1000 && p.deadlineMs == 10000 &&
          p.intervalMs == 1000 && p.record == 19 && p.acceptSource == 1 && p.acceptMask == ACCEPT_BIT &&
          p.completeValue == COMPLETE_BIT && p.rule == 1 && p.firmware.deviceType == DEVICE_TYPE &&
          p.firmware.hardwareVersion == HARDWARE && p.firmware.revision == REVISION &&
          p.firmware.firmwareCode == FIRMWARE && p.stopKind == 2 && p.stopAfter == 4 && p.bestEffortMs == 3000);
    // The longest line the host can build fits ROUTE_LINE with its integrity field; one byte more is
    // refused whole.
    MoveSpec widest;
    widest.sp = INT32_MIN;
    widest.target = -1000000;
    widest.rpm = 3000;
    widest.deadline = 55000;
    widest.interval = 5000;
    widest.record = widest.dt = widest.vid = widest.pc = widest.rev = UINT32_MAX;
    widest.am = widest.av = widest.cm = widest.cv = 65535;
    widest.hw = widest.sw = widest.mc = widest.fc = 65535;
    widest.rel = 2;
    widest.base = INT32_MIN;
    widest.obs = 2;
    widest.stop = "2,16,55000,55000,10000";
    uint32_t big = UINT32_MAX - 1;
    const std::string longest = move(1, big, widest);
    CHECK(longest.size() + 10 <= E::ROUTE_LINE && E::parseRouteCommand(longest.data(), longest.size(), p));
    CHECK(p.relativeBase == 2 && p.base == INT32_MIN);
    std::string padded = "R1,1,1,1,1,100";
    padded.insert(1, std::string(E::ROUTE_LINE, '0'));
    CHECK(!E::parseRouteCommand(padded.data(), padded.size(), p));
    struct Bad {
        const char* why;
        MoveSpec spec;
    } bad[18];
    bad[0].spec.rpm = 0;          // Zero speed is refused before any library call.
    bad[1].spec.up = 0;           // Zero ramps are unqualified (Q11).
    bad[2].spec.target = 1000001; // Outside the documentary 607A range.
    bad[3].spec.am = 0;           // A signal with no mask.
    bad[4].spec.av = 0x1001;      // A value outside its own mask.
    bad[5].spec.cs = 3;           // No such signal source.
    bad[6].spec.rule = 0;         // No completion rule.
    bad[7].spec.record = 0;       // The record identity is nonzero.
    bad[8].spec.stop = "1,0,2000,0,200";   // A stop with no cycle.
    bad[9].spec.stop = "0,2,0,0,0";        // No stop naming a cycle.
    bad[10].spec.stop = "1,2,2000,1000,200"; // Best effort before the stop deadline.
    bad[11].spec.interval = 19;   // Under the cycle spacing.
    bad[12].spec.rel = 3;         // No such relative base.
    bad[13].spec.base = 5;        // An absolute move has no witness.
    bad[14].spec.rel = 1;         // ACTUAL: the witness is the start position the reads show.
    bad[14].spec.base = 5;
    bad[15].spec.rel = 1;         // A zero relative displacement writes nothing (R-08).
    bad[15].spec.target = 0;
    bad[16].spec.rel = 2;
    bad[16].spec.target = 0;
    bad[17].spec.rel = 2;         // Outside the documentary 607A range as a displacement too.
    bad[17].spec.target = -1000001;
    for (const Bad& b : bad) {
        const std::string text = move(1, trial, b.spec);
        E::RoutePlan untouched;
        CHECK(!E::parseRouteCommand(text.data(), text.size(), untouched) && untouched.kind == E::RouteKind::NONE);
    }
    // Both relative bases parse; COMMANDED takes any reviewed base, ACTUAL only the start position.
    MoveSpec actual;
    actual.rel = 1;
    actual.sp = actual.base = -7;
    std::string text = move(1, trial, actual);
    CHECK(E::parseRouteCommand(text.data(), text.size(), p) && p.relativeBase == 1 && p.base == -7);
    MoveSpec commanded;
    commanded.rel = 2;
    commanded.base = 1187;
    commanded.target = -16;
    text = move(1, trial, commanded);
    CHECK(E::parseRouteCommand(text.data(), text.size(), p) && p.relativeBase == 2 && p.base == 1187 && p.target == -16);
    // The rearm's predecessor is required and named; the earlier five-field form is refused whole.
    const char* const badRearm[] = {"R1,1,1,1,0,100", "R1,1,1,1,17,100", "R1,1,1,1,4,19", "R1,1,2,1,4,100",
                                    "R1,1,1,1,4",     "R1,1,1,0,4,100",  "R1,1,1,4,4,100", "R2,9,1,16,5000",
                                    "R1,1,1,4,100"};
    for (const char* bad : badRearm)
        CHECK(!E::parseRouteCommand(bad, std::strlen(bad), p));
    CHECK(std::strcmp(E::routeName(E::RouteKind::REARM), "rearm") == 0 &&
          std::strcmp(E::routeName(E::RouteKind::MOVE), "move") == 0);
}
// Packet 19: every prefix write aborted or silent ends the route at that write, with nothing after it,
// and nothing that needs a 000F follows: no second experiment, rearm or move.
void testPositionPrefixFailures() {
    const uint16_t indices[] = {0x607a, 0x6081, 0x6083, 0x6084, 0x6040};
    for (unsigned silent = 0; silent < 2; ++silent)
        for (unsigned k = 0; k < 5; ++k) {
            scenario = silent ? "position-silent" : "position-abort";
            std::unique_ptr<Rig> r(new Rig);
            uint32_t trial = 0;
            enabled(*r, trial);
            Drive& d = r->driver.drives[0];
            d.writesOnly = true; // 607A, 6081, 6083 and 6084 are read for the record first.
            if (silent) {
                d.silentIndex = indices[k];
                d.silentWord = indices[k] == 0x6040 ? 0x001f : 0;
            } else {
                d.abortIndex = indices[k];
            }
            const size_t first = r->driver.requests.size();
            const E::RouteRecord& p = r->run(position(1, trial, 0, 16, 4, 100, "1,2,2000,0,200"));
            CHECK(p.failure == E::RouteFailure::SERVICE && !p.stopRequested);
            // A server abort of a write leaves its effect uncertain too: it does not show that nothing changed.
            const E::RouteTerminal& last = p.terminals[p.terminalCount - 1];
            CHECK(std::strcmp(p.why, "uncertain") == 0 && last.index == indices[k] && (last.flags & 4u));
            CHECK(silent ? last.outcome != uint8_t(C::SdoOutcome::SUCCESS)
                         : last.outcome == uint8_t(C::SdoOutcome::SERVER_ABORT) && last.abortCode == 0x08000020);
            CHECK(r->downloadsFrom(first) == k + 1 && wordsFrom(*r, first, 1, 0x010f) == 0);
            CHECK(!r->one.latestControl());
            r->turns(500);
            CHECK(r->downloadsFrom(first) == k + 1);
            r->dump();
            r->release();
            CHECK(r->start(position(1, trial, 0, 16)) != nullptr);
            CHECK(r->start(rearm(1, trial)) != nullptr);
            CHECK(r->start(move(1, trial)) != nullptr);
            r->turns(200);
            CHECK(r->downloadsFrom(first) == k + 1 && wordsFrom(*r, first, 1, 0x001f) == (k == 4 ? 1u : 0u));
        }
}
// A reply that names another object, and one that arrives after its budget: neither is taken as the
// acknowledgement, the route ends there, and the late frame is only kept in the tail.
void testPositionLateAndMismatchedReplies() {
    scenario = "position-mismatch";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    enabled(*r, trial);
    r->driver.drives[0].writesOnly = true;
    r->driver.drives[0].mismatchIndex = 0x6083;
    size_t first = r->driver.requests.size();
    const E::RouteRecord& m = r->run(position(1, trial, 0, 16));
    CHECK(m.failure == E::RouteFailure::SERVICE && r->downloadsFrom(first) == 3);
    CHECK(m.terminals[m.terminalCount - 1].index == 0x6083 &&
          m.terminals[m.terminalCount - 1].outcome != uint8_t(C::SdoOutcome::SUCCESS));
    r->turns(500);
    CHECK(r->downloadsFrom(first) == 3);
    r->dump();

    scenario = "position-late";
    std::unique_ptr<Rig> l(new Rig);
    trial = 0;
    enabled(*l, trial);
    Drive& d = l->driver.drives[0];
    d.writesOnly = true;
    d.lateIndex = 0x6084;
    first = l->driver.requests.size();
    const E::RouteRecord& late = l->run(position(1, trial, 0, 16));
    CHECK(late.failure == E::RouteFailure::SERVICE && std::strcmp(late.why, "uncertain") == 0);
    CHECK(l->downloadsFrom(first) == 4 && d.lateHeld);
    const unsigned terminals = late.terminalCount;
    l->driver.push(d.late); // The acknowledgement, after its budget was spent.
    l->turns(50);
    CHECK(late.terminalCount == terminals && late.failure == E::RouteFailure::SERVICE);
    CHECK(has(l->dump(), "id=581 ext=0 rtr=0 dlc=8 data=6084600000000000"));
    l->turns(500);
    CHECK(l->downloadsFrom(first) == 4 && wordsFrom(*l, first, 1, 0x001f) == 0);
    l->release();
    CHECK(l->start(position(1, trial, 0, 16)) != nullptr && l->start(rearm(1, trial)) != nullptr);
    CHECK(l->downloadsFrom(first) == 4);
}
// A boot-up, the route cutoff and an EMCY during the cycles each end the route; the trigger is never
// replayed and no stop follows by itself.
void testPositionRebootCutoffEmcy() {
    scenario = "position-reboot";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    enabled(*r, trial);
    size_t first = r->driver.requests.size();
    CHECK(!r->start(position(1, trial, 0, 16, 6, 300, "1,4,2000,0,250")));
    untilCycles(*r, 1);
    M::Frame boot = frame(0x701, 1);
    boot.data[0] = 0;
    r->driver.push(boot);
    finishRoute(*r);
    const E::RouteRecord& b = *r->route.record();
    // Between cycles here: the boot-up withdrew the reservation, so the next cycle has no operation.
    CHECK(b.failure == E::RouteFailure::INVALIDATED && std::strcmp(b.why, "session") == 0 && b.cycles == 1 &&
          !b.stopRequested);
    CHECK(r->downloadsFrom(first) == 5 && wordsFrom(*r, first, 1, 0x001f) == 1);
    r->turns(500);
    CHECK(r->downloadsFrom(first) == 5);
    r->dump();
    r->release();
    CHECK(r->start(position(1, trial, 0, 16)) != nullptr && r->start(rearm(1, trial)) != nullptr &&
          r->start(move(1, trial)) != nullptr);
    CHECK(r->downloadsFrom(first) == 5);

    scenario = "position-cutoff";
    std::unique_ptr<Rig> c(new Rig);
    trial = 0;
    enabled(*c, trial);
    first = c->driver.requests.size();
    CHECK(!c->start(position(1, trial, 0, 16, 2, 5000)));
    untilCycles(*c, 1);
    CHECK(c->route.active() && c->route.record()->cycles == 1);
    c->console.now += uint64_t(E::ROUTE_CUTOFF_MS) * 1000; // Between cycles, with nothing in flight.
    finishRoute(*c);
    const E::RouteRecord& cut = *c->route.record();
    CHECK(cut.failure == E::RouteFailure::DEADLINE && std::strcmp(cut.why, "cutoff") == 0 && cut.cycles == 1);
    CHECK(c->downloadsFrom(first) == 5);
    c->dump();

    scenario = "position-emcy";
    std::unique_ptr<Rig> e(new Rig);
    trial = 0;
    enabled(*e, trial);
    first = e->driver.requests.size();
    CHECK(!e->start(position(1, trial, 0, 16, 6, 300, "1,4,2000,0,250")));
    untilCycles(*e, 1);
    M::Frame emcy = frame(0x81, 8);
    emcy.data[0] = 0x10;
    emcy.data[1] = 0xff;
    e->driver.push(emcy);
    finishRoute(*e);
    const E::RouteRecord& f = *e->route.record();
    CHECK(f.failure == E::RouteFailure::OBSERVATION && std::strcmp(f.why, "emcy") == 0 && !f.stopRequested);
    CHECK(e->downloadsFrom(first) == 5 && wordsFrom(*e, first, 1, 0x010f) == 0);
    CHECK(has(e->dump(), "TRIAL_EMCY data=10ff"));
}
// No new report after the trigger, and old completion candidates already set before it: the route
// keeps every value and claims neither acceptance nor completion. Its NONE means its steps ran.
void testPositionNoClaims() {
    scenario = "position-no-claims";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    enabled(*r, trial);
    r->driver.drives[0].ignoreTrigger = true;
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& p = r->run(position(1, trial, 0, 16, 3));
    CHECK(p.failure == E::RouteFailure::NONE && p.cycles == 3 && r->downloadsFrom(first) == 5);
    const std::string text = r->dump();
    // 6041 bit 15 and 2100 bit 0 read set before the trigger and unchanged after it.
    CHECK(has(text, "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0001 6041=8037 6061=01 6064=0 606c=0"));
    CHECK(has(text, "TRIAL_LAST passed=1 blocks=1c 1001=00 603f=0000 2100=0001 6041=8037 6061=01 6064=0 606c=0"));
    CHECK(!has(text, "TRIAL_MOVE") && !has(text, "accept"));
}
// Packet 19's rearm: one 000F through the session after a finished POSITION, then fresh cycles.
void testRearm() {
    scenario = "rearm";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    CHECK(std::strcmp(r->start(rearm(1, trial, 3, 100, 0)), "unattended") == 0);
    CHECK(std::strcmp(r->start(rearm(1, trial)), "control") == 0); // No controlword at all.
    enabled(*r, trial);
    CHECK(std::strcmp(r->start(rearm(1, trial)), "control") == 0); // The enable's 000F.
    CHECK(r->route.motionAdmissions() == 2);
    const E::RouteRecord& p = r->run(position(1, trial, 0, 16));
    CHECK(p.failure == E::RouteFailure::NONE);
    const uint32_t triggerOp = r->one.latestControl()->transfer.operation;
    r->release();
    size_t first = r->driver.requests.size();
    const E::RouteRecord& a = r->run(rearm(1, trial, 3));
    CHECK(a.failure == E::RouteFailure::NONE && a.checkPassed && a.cycles == 3 && a.rearmFollows == triggerOp);
    size_t at = first;
    expectUploads(*r, at, 1, FULL, 9);
    const uint8_t word[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, word));
    for (unsigned i = 0; i < 3; ++i)
        expectUploads(*r, at, 1, IMAGE, 7);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(first) == 1);
    CHECK(r->one.latestControl() && r->one.latestControl()->transfer.data[0] == 0x0f);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_PLAN route=rearm node=1 trial=") && has(text, " attended=1 pred=1 cycles=3 interval=100\n"));
    CHECK(has(text, "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0001 6041=8037 6061=01 6064=16 606c=0"));
    CHECK(has(text, ("TRIAL_REARM pword=001f predop=" + std::to_string(triggerOp)).c_str()) &&
          has(text, " latest=1 word=000f latestop="));
    r->release();
    // Once: its own 000F is now the latest word.
    CHECK(std::strcmp(r->start(rearm(1, trial)), "control") == 0);
    // A second experiment from the new position, and its own rearm, then a third.
    CHECK(r->run(position(1, trial, 16, 32)).failure == E::RouteFailure::NONE);
    r->release();
    CHECK(r->run(rearm(1, trial)).failure == E::RouteFailure::NONE);
    r->release();
    CHECK(r->run(position(1, trial, 32, 48)).failure == E::RouteFailure::NONE);
    r->release();
    CHECK(r->run(rearm(1, trial)).failure == E::RouteFailure::NONE);
    r->release();
    CHECK(r->route.motionAdmissions() == 8);
    first = r->driver.requests.size();
    CHECK(std::strcmp(r->start(rearm(1, trial)), "budget") == 0);
    CHECK(std::strcmp(r->start(position(1, trial, 48, 64)), "budget") == 0);
    r->turns(100);
    CHECK(r->driver.requests.size() == first);

    scenario = "rearm-after-stop";
    std::unique_ptr<Rig> s(new Rig);
    trial = 0;
    enabled(*s, trial);
    CHECK(s->run(position(1, trial, 0, 16, 4, 100, "1,2,2000,0,200")).failure == E::RouteFailure::NONE);
    s->release();
    CHECK(std::strcmp(s->start(rearm(1, trial)), "control") == 0); // The stop's 010F is the latest.

    scenario = "rearm-running";
    std::unique_ptr<Rig> g(new Rig);
    trial = 0;
    enabled(*g, trial);
    g->driver.drives[0].travelReads = 10;
    CHECK(g->run(position(1, trial, 0, 16, 1)).failure == E::RouteFailure::NONE);
    g->release();
    first = g->driver.requests.size();
    const E::RouteRecord& running = g->run(rearm(1, trial));
    CHECK(running.failure == E::RouteFailure::PREREQUISITE && std::strcmp(running.why, "running") == 0);
    CHECK(g->downloadsFrom(first) == 0 && running.checkPresent && !running.checkPassed);
    g->dump();

    scenario = "rearm-lost";
    std::unique_ptr<Rig> l(new Rig);
    trial = 0;
    enabled(*l, trial);
    CHECK(l->run(position(1, trial, 0, 16)).failure == E::RouteFailure::NONE);
    l->release();
    l->driver.drives[0].silentIndex = 0x6040;
    l->driver.drives[0].silentWord = 0x000f;
    first = l->driver.requests.size();
    const E::RouteRecord& lost = l->run(rearm(1, trial));
    CHECK(lost.failure == E::RouteFailure::SERVICE && std::strcmp(lost.why, "uncertain") == 0);
    CHECK(l->downloadsFrom(first) == 1 && !l->one.latestControl());
    text = l->dump();
    CHECK(has(text, " latest=0 word=0000 latestop=0"));
    l->turns(500);
    CHECK(l->downloadsFrom(first) == 1);
    l->release();
    CHECK(l->start(rearm(1, trial)) != nullptr && l->start(position(1, trial, 16, 32)) != nullptr &&
          l->start(move(1, trial)) != nullptr);
    l->turns(200);
    CHECK(l->downloadsFrom(first) == 1);

    scenario = "rearm-cutoff";
    std::unique_ptr<Rig> c(new Rig);
    trial = 0;
    enabled(*c, trial);
    CHECK(c->run(position(1, trial, 0, 16)).failure == E::RouteFailure::NONE);
    c->release();
    first = c->driver.requests.size();
    CHECK(!c->start(rearm(1, trial, 2, 5000)));
    untilCycles(*c, 1);
    c->console.now += uint64_t(E::ROUTE_CUTOFF_MS) * 1000;
    finishRoute(*c);
    CHECK(c->route.record()->failure == E::RouteFailure::DEADLINE && std::strcmp(c->route.record()->why, "cutoff") == 0);
    CHECK(c->downloadsFrom(first) == 1);
    c->dump();
}
// Packet 20 through AxisSession::requestMove, with the host's evidence. The fake's bits are this test's.
void testMove() {
    scenario = "move";
    std::unique_ptr<Rig> r(new Rig);
    r->driver.drives[0].statusBits = true;
    uint32_t trial = 0;
    MoveSpec unattended;
    unattended.attended = 0;
    CHECK(std::strcmp(r->start(move(1, trial, unattended)), "unattended") == 0);
    enabled(*r, trial);
    MoveSpec wide;
    wide.deadline = 55000;
    wide.interval = 20;
    CHECK(std::strcmp(r->start(move(1, trial, wide)), "capacity") == 0);
    MoveSpec longer;
    longer.deadline = 55000;
    longer.interval = 5000;
    longer.stop = "1,1,5000,0,10000";
    CHECK(std::strcmp(r->start(move(1, trial, longer)), "duration") == 0);
    size_t first = r->driver.requests.size();
    const E::RouteRecord& m = r->run(move(1, trial));
    CHECK(m.failure == E::RouteFailure::NONE && m.moveRequested && m.checkPassed && m.cycles >= 2);
    const L::MoveContext& c = r->one.moveAction();
    CHECK(c.state == M::ActionState::SUCCEEDED && c.completion == M::ActionCompletion::OBSERVED &&
          c.rearm == M::ActionExecution::ACKNOWLEDGED && c.execution == M::ActionExecution::ACKNOWLEDGED);
    CHECK(!r->one.moveFenced() && c.evidence.record == 19 && c.evidence.firmware.firmwareCode == FIRMWARE);
    size_t at = first;
    expectUploads(*r, at, 1, IDENTITY, 9);
    expectUploads(*r, at, 1, DRIVER_GROUP, 2);
    expectUploads(*r, at, 1, FULL, 9);
    const uint8_t writes[5][8] = {{0x23, 0x7a, 0x60, 0, 16, 0, 0, 0},
                                  {0x23, 0x81, 0x60, 0, 1, 0, 0, 0},
                                  {0x23, 0x83, 0x60, 0, 0xe8, 3, 0, 0},
                                  {0x23, 0x84, 0x60, 0, 0xe8, 3, 0, 0},
                                  {0x2b, 0x40, 0x60, 0, 0x1f, 0, 0, 0}};
    for (const auto& bytes : writes)
        CHECK(download(r->driver.requests[at++], 1, bytes));
    const uint8_t rearmWord[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0, 0, 0};
    CHECK(download(r->driver.requests.back(), 1, rearmWord) && r->downloadsFrom(first) == 6);
    CHECK(r->one.latestControl() && r->one.latestControl()->transfer.data[0] == 0x0f);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_PLAN route=move node=1 trial="));
    CHECK(has(text, "TRIAL_EVIDENCE record=19 as=1 am=1000 av=1000 cs=1 cm=8000 cv=8000 rule=1 dt=00040192 hw=0012 "
                    "sw=0034 vid=00001000 pc=00000001 rev=00010001 mc=0400 fc=0123"));
    CHECK(has(text, "TRIAL_MOVE own=1 state=2 ") && has(text, " completion=1 rearm=1 ") && has(text, " fenced=0 "));
    CHECK(has(text, "TRIAL_MOVE_SAMPLE which=2 present=1 ") && has(text, "TRIAL_MOVE_SAMPLE which=4 present=1 "));
    r->release();
    // The move's own rearm leaves a 000F, so a second and third move may follow; a fourth is over the cap.
    MoveSpec next;
    next.sp = 16;
    next.target = 32;
    CHECK(r->run(move(1, trial, next)).failure == E::RouteFailure::NONE);
    r->release();
    next.sp = 32;
    next.target = 48;
    CHECK(r->run(move(1, trial, next)).failure == E::RouteFailure::NONE);
    r->release();
    next.sp = 48;
    next.target = 64;
    first = r->driver.requests.size();
    CHECK(std::strcmp(r->start(move(1, trial, next)), "budget") == 0);
    r->turns(100);
    CHECK(r->driver.requests.size() == first && r->route.motionAdmissions() == 5);
}
// Refusals before any write: the session's or the library's, each recorded.
void testMoveRefusals() {
    scenario = "move-refusals";
    std::unique_ptr<Rig> r(new Rig);
    r->driver.drives[0].statusBits = true;
    uint32_t trial = 0;
    CHECK(r->run("M1," + id(trial) + ",1,1,200").failure == E::RouteFailure::NONE);
    r->release();
    r->heartbeat(1);
    CHECK(std::strcmp(r->start(move(1, trial)), "control") == 0); // No enable: no 000F.
    CHECK(r->run("E1," + id(trial) + ",1,1,1,32823,5000,120,10000,900").failure == E::RouteFailure::NONE);
    r->release();
    const size_t first = r->driver.requests.size();
    MoveSpec firmware;
    firmware.mc = MODEL + 1; // The record names another product (2000) than the fresh read; firmware only flags.
    const E::RouteRecord& f = r->run(move(1, trial, firmware));
    CHECK(f.failure == E::RouteFailure::REFUSED && std::strcmp(f.why, "move") == 0 && f.statusPresent &&
          f.statusCode == uint8_t(M::Err::UNSUPPORTED));
    CHECK(has(r->dump(), "TRIAL_STATUS code="));
    r->release();
    MoveSpec early;
    early.am = early.av = 0x8000; // Reported before any trigger, so it cannot show this one.
    const E::RouteRecord& a = r->run(move(1, trial, early));
    CHECK(a.failure == E::RouteFailure::REFUSED && a.statusDetail == int32_t(M::MoveError::ACCEPTANCE));
    r->release();
    MoveSpec elsewhere;
    elsewhere.sp = 5;
    const E::RouteRecord& w = r->run(move(1, trial, elsewhere));
    CHECK(w.failure == E::RouteFailure::PREREQUISITE && std::strcmp(w.why, "position") == 0);
    r->release();
    CHECK(r->downloadsFrom(first) == 0 && !r->one.moveFenced() && r->one.latestControl());
    // Each was a motion admission whatever the library then said: the fourth is over the cap.
    CHECK(std::strcmp(r->start(move(1, trial)), "budget") == 0 && r->route.motionAdmissions() == 5);

    scenario = "move-cutoff";
    // A move whose deadline would pass the route cutoff is refused before any write.
    std::unique_ptr<Rig> c(new Rig);
    trial = 0;
    enabled(*c, trial);
    MoveSpec late;
    late.deadline = 50000;
    late.interval = 5000;
    const size_t mark = c->driver.requests.size();
    CHECK(!c->start(move(1, trial, late)));
    c->console.now += 11000000; // Before anything is in flight.
    finishRoute(*c);
    CHECK(c->route.record()->failure == E::RouteFailure::REFUSED &&
          std::strcmp(c->route.record()->why, "deadline") == 0);
    CHECK(c->downloadsFrom(mark) == 0 && !c->route.record()->moveRequested);
    c->dump();
}
// Lost replies, no acceptance and a stale completion: each ends as the move decides, uncertain where a
// trigger may have reached the drive, with no write after it and new moves fenced.
void testMoveFailures() {
    scenario = "move-lost-parameter";
    std::unique_ptr<Rig> r(new Rig);
    r->driver.drives[0].statusBits = true;
    uint32_t trial = 0;
    enabled(*r, trial);
    r->driver.drives[0].writesOnly = true;
    r->driver.drives[0].silentIndex = 0x6083;
    size_t first = r->driver.requests.size();
    const E::RouteRecord& p = r->run(move(1, trial));
    CHECK(p.failure == E::RouteFailure::ACTION && std::strcmp(p.why, "move") == 0 && r->downloadsFrom(first) == 3);
    CHECK(r->one.moveAction().setup == M::ActionExecution::UNKNOWN &&
          r->one.moveAction().execution == M::ActionExecution::NOT_TRANSMITTED && !r->one.moveFenced());
    r->turns(500);
    CHECK(r->downloadsFrom(first) == 3);
    r->dump();
    r->release();
    CHECK(r->start(move(1, trial)) != nullptr && r->downloadsFrom(first) == 3);

    scenario = "move-lost-trigger";
    std::unique_ptr<Rig> t(new Rig);
    t->driver.drives[0].statusBits = true;
    trial = 0;
    enabled(*t, trial);
    t->driver.drives[0].silentIndex = 0x6040;
    t->driver.drives[0].silentWord = 0x001f;
    first = t->driver.requests.size();
    const E::RouteRecord& lost = t->run(move(1, trial));
    CHECK(lost.failure == E::RouteFailure::ACTION && t->downloadsFrom(first) == 5);
    CHECK(t->one.moveFenced() && t->one.moveAction().uncertain &&
          t->one.moveAction().execution == M::ActionExecution::UNKNOWN);
    CHECK(has(t->dump(), " fenced=1 "));
    t->turns(500);
    t->release();
    CHECK(t->start(move(1, trial)) != nullptr && t->start(position(1, trial, 0, 16)) != nullptr &&
          t->start(rearm(1, trial)) != nullptr);
    t->turns(200);
    CHECK(t->downloadsFrom(first) == 5 && wordsFrom(*t, first, 1, 0x001f) == 1);

    const char* const names[] = {"move-no-acceptance", "move-stale-completion"};
    for (unsigned k = 0; k < 2; ++k) {
        scenario = names[k];
        std::unique_ptr<Rig> s(new Rig);
        Drive& d = s->driver.drives[0];
        d.statusBits = true;
        trial = 0;
        enabled(*s, trial);
        if (k)
            d.keepComplete = true; // Bit 15 stays set from before the trigger: never a new completion.
        else
            d.ignoreTrigger = true; // No new bit at all.
        MoveSpec spec;
        spec.deadline = 6000;
        first = s->driver.requests.size();
        const E::RouteRecord& m = s->run(move(1, trial, spec));
        const L::MoveContext& c = s->one.moveAction();
        CHECK(m.failure == E::RouteFailure::ACTION &&
              c.outcome == (k ? M::ActionOutcome::STOPPED_SHORT : M::ActionOutcome::DEADLINE) &&
              c.completion == M::ActionCompletion::NOT_OBSERVED && s->one.moveFenced());
        CHECK(c.acceptance.present == (k == 1) && !c.completed.present);
        CHECK(s->downloadsFrom(first) == 5 && wordsFrom(*s, first, 1, 0x000f) == 0); // No rearm.
        s->dump();
    }
}
// A named stop through STOP's path after a stated cycle, a local abort and an EMCY during a move.
void testMoveInterruptions() {
    scenario = "move-stop";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    d.statusBits = true;
    d.travelReads = 40;
    uint32_t trial = 0;
    enabled(*r, trial);
    MoveSpec spec;
    spec.deadline = 6000; // The stop's polls must fit the record beside the move's own.
    spec.stop = "1,1,2000,0,500";
    size_t first = r->driver.requests.size();
    const E::RouteRecord& s = r->run(move(1, trial, spec));
    CHECK(s.failure == E::RouteFailure::NONE && s.stopRequested && s.stopPathRequested == uint8_t(E::StopPath::CONFIRMED));
    // The route's checked HALT clears the fence (2026-11-17).
    CHECK(r->one.moveAction().interruption == M::MoveInterruption::STOP && !r->one.moveFenced());
    CHECK(r->one.stopAction(L::StopKind::HALT).predecessorWord == 0x001f);
    CHECK(wordsFrom(*r, first, 1, 0x010f) == 1 && wordsFrom(*r, first, 1, 0x000f) == 0 && r->route.motionAdmissions() == 4);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_STOP kind=1 path=1 ") && has(text, "TRIAL_MOVE own=1 state=3 ") && has(text, " int=2 "));

    const char* const names[] = {"move-abort", "move-emcy"};
    for (unsigned k = 0; k < 2; ++k) {
        scenario = names[k];
        std::unique_ptr<Rig> a(new Rig);
        a->driver.drives[0].statusBits = true;
        a->driver.drives[0].travelReads = 40;
        trial = 0;
        enabled(*a, trial);
        first = a->driver.requests.size();
        CHECK(!a->start(move(1, trial)));
        for (unsigned i = 0; i < 20000 && a->downloadsFrom(first) < 5; ++i)
            a->turn();
        a->turns(5);
        if (k) {
            M::Frame emcy = frame(0x81, 8);
            emcy.data[0] = 0x10;
            emcy.data[1] = 0xff;
            a->driver.push(emcy);
        } else {
            CHECK(!a->route.abort(a->console.now));
        }
        finishRoute(*a);
        const E::RouteRecord& x = *a->route.record();
        CHECK(x.failure == (k ? E::RouteFailure::OBSERVATION : E::RouteFailure::ABORTED) && !x.stopRequested);
        CHECK(a->one.moveAction().interruption ==
              (k ? M::MoveInterruption::DRIVE_FAULT : M::MoveInterruption::CANCELLED));
        CHECK(a->one.moveFenced() && a->downloadsFrom(first) == 5);
        a->turns(500);
        CHECK(a->downloadsFrom(first) == 5); // No stop and no rearm was sent.
        a->dump();
    }
}
// ------------------------------------------------------------------- review fixes, 2026-11-03
M::Frame beat(unsigned node) {
    M::Frame value = frame(0x700 + node, 1);
    value.data[0] = 0x7f;
    return value;
}
// Turn until the route ends, flooding the bus with heartbeats of `node` once `from` holds, until the
// route's copied traffic overflows. Returns the drive's downloads after the turn that lost it.
unsigned floodUntilEnd(Rig& r, size_t first, unsigned node, bool (*from)(const Rig&, size_t)) {
    unsigned atLoss = UINT32_MAX;
    for (unsigned i = 0; i < 200000 && r.route.active(); ++i) {
        for (unsigned k = 0; k < 12 && atLoss == UINT32_MAX && r.driver.count < 12 && from(r, first); ++k)
            r.driver.push(beat(node));
        r.turn();
        if (atLoss == UINT32_MAX && r.route.record()->evidenceLost)
            atLoss = r.downloadsFrom(first);
    }
    CHECK(!r.route.active());
    return atLoss;
}
bool triggerSent(const Rig& r, size_t first) {
    const uint8_t bytes[8] = {0x2b, 0x40, 0x60, 0, 0x1f, 0, 0, 0};
    for (size_t i = first; i < r.driver.requests.size(); ++i)
        if (download(r.driver.requests[i], 1, bytes))
            return true;
    return false;
}
bool wordSent(const Rig& r, size_t first) { return r.downloadsFrom(first) != 0; }
// Lost evidence ends an action route EVIDENCE_LOSS, never NONE, and withdraws its move or enable locally:
// the lost span may have held an EMCY. Nothing at all is sent because of the loss.
void testLostEvidence() {
    scenario = "lost-move";
    std::unique_ptr<Rig> r(new Rig);
    r->driver.drives[0].statusBits = true;
    r->driver.drives[0].travelReads = 40;
    uint32_t trial = 0;
    enabled(*r, trial);
    size_t first = r->driver.requests.size();
    CHECK(!r->start(move(1, trial)));
    unsigned atLoss = floodUntilEnd(*r, first, 1, triggerSent);
    const E::RouteRecord& m = *r->route.record();
    CHECK(m.failure == E::RouteFailure::EVIDENCE_LOSS && std::strcmp(m.why, "lost") == 0 && m.evidenceLost &&
          m.lossCancel && m.moveRequested && !m.stopRequested);
    CHECK(r->one.moveAction().interruption == M::MoveInterruption::CANCELLED && r->one.moveFenced());
    CHECK(atLoss == 5 && r->downloadsFrom(first) == 5); // The parameters and trigger; no stop, no rearm.
    r->turns(500);
    CHECK(r->downloadsFrom(first) == 5);
    std::string text = r->dump();
    CHECK(has(text, "route=move failure=5 why=lost lost=1 ") && has(text, " lossCancel=1\n"));
    CHECK(has(text, "TRIAL_MOVE own=1 state=3 ") && has(text, " int=1 "));
    // Every ordinary traffic slot contains evidence. Export the original loss, even when a
    // refused allocation is followed by enough storage for the completed motion summaries.
    CHECK(m.trafficCount == E::ROUTE_TRAFFIC);
    E::BenchAllocator alloc;
    CHECK(!r->route.sealExport(m.plan.node, m.plan.trial, alloc) && r->dump() == text);
    alloc.allocate = [](void*, size_t, size_t bytes) { return std::malloc(bytes); };
    alloc.release = [](void*, void* p) { std::free(p); };
    CHECK(r->route.sealExport(m.plan.node, m.plan.trial, alloc));
    CHECK(r->route.exportStorageBytes(1) > 0 && !r->route.exportStorageBytes(2));
    for (unsigned i = 0; i <= E::ROUTE_TAIL; ++i) r->heartbeat(1);
    CHECK(m.tailOverflow && r->dump() == text);
    E::BenchTrialArchive saturated;
    CHECK(r->route.archive(saturated, alloc));
    std::string copied;
    char archivedLine[256];
    for (unsigned cursor = 0; saturated.formatLine(cursor, archivedLine, sizeof archivedLine); ++cursor)
        copied += archivedLine;
    CHECK(copied == text);
    saturated.release(alloc);
    CHECK(!r->route.exportStorageBytes(1));

    scenario = "lost-enable";
    std::unique_ptr<Rig> e(new Rig);
    trial = 0;
    CHECK(e->run("M1," + id(trial) + ",1,1,200").failure == E::RouteFailure::NONE);
    e->release();
    e->heartbeat(1);
    first = e->driver.requests.size();
    CHECK(!e->start("E1," + id(trial) + ",1,1,1,32823,5000,120,10000,900"));
    atLoss = floodUntilEnd(*e, first, 1, wordSent);
    const E::RouteRecord& n = *e->route.record();
    CHECK(n.failure == E::RouteFailure::EVIDENCE_LOSS && n.lossCancel && n.enableRequested);
    CHECK(e->one.enableAction().outcome == M::ActionOutcome::CANCELLED);
    CHECK(atLoss >= 1 && atLoss < 3 && e->downloadsFrom(first) == atLoss); // Never word 15 after the loss.
    e->turns(500);
    CHECK(e->downloadsFrom(first) == atLoss);
    CHECK(has(e->dump(), " lossCancel=1\n"));

    scenario = "lost-position";
    std::unique_ptr<Rig> p(new Rig);
    trial = 0;
    enabled(*p, trial);
    p->driver.drives[0].travelReads = 40;
    first = p->driver.requests.size();
    CHECK(!p->start(position(1, trial, 0, 16, 6, 1000, "1,4,2000,0,500")));
    floodUntilEnd(*p, first, 1, triggerSent);
    const E::RouteRecord& q = *p->route.record();
    // Nothing to withdraw, and the planned stop is not asked for once evidence is lost.
    CHECK(q.failure == E::RouteFailure::EVIDENCE_LOSS && !q.lossCancel && !q.stopRequested);
    CHECK(p->downloadsFrom(first) == 5 && wordsFrom(*p, first, 1, 0x010f) == 0);
    p->dump();
}
// A planned stop must still fit the route cutoff when it is asked for at its latest: otherwise the
// route refuses before its first write, so a refused stop can never leave a trigger running.
void testPlannedStopFits() {
    scenario = "move-stop-fits";
    std::unique_ptr<Rig> r(new Rig);
    r->driver.drives[0].statusBits = true;
    r->driver.drives[0].travelReads = 400;
    uint32_t trial = 0;
    enabled(*r, trial);
    MoveSpec spec;
    spec.deadline = 40000;
    spec.interval = 5000;
    spec.stop = "1,7,10000,15000,5000";
    size_t first = r->driver.requests.size();
    CHECK(!r->start(move(1, trial, spec)));
    r->console.now += 12000000; // As if the identity and full reads had taken twelve seconds.
    finishRoute(*r);
    const E::RouteRecord& m = *r->route.record();
    CHECK(m.failure == E::RouteFailure::REFUSED && std::strcmp(m.why, "deadline") == 0 && !m.moveRequested);
    CHECK(r->downloadsFrom(first) == 0);
    r->dump();
    r->release();

    scenario = "position-stop-fits";
    first = r->driver.requests.size();
    CHECK(!r->start(position(1, trial, 0, 16, 6, 100, "1,4,2000,0,250")));
    r->console.now += 35000000; // Thirty-five seconds before the first write.
    finishRoute(*r);
    const E::RouteRecord& p = *r->route.record();
    CHECK(p.failure == E::RouteFailure::REFUSED && std::strcmp(p.why, "deadline") == 0 && !p.stopRequested);
    CHECK(p.checkPassed && r->downloadsFrom(first) == 0);
    r->dump();
    r->release();
    // Ten cycles of up to five seconds each before the stop can never fit: refused at admission.
    CHECK(std::strcmp(r->start(position(1, trial, 0, 16, 12, 100, "1,10,2000,0,1000")), "duration") == 0);
    CHECK(r->downloadsFrom(first) == 0);
}
// The test's own acknowledged 6040 write through the session, settled before the route's next turn:
// another writer between the route's check and its first write.
void ownWord(Rig& r, uint16_t word) {
    E::AxisSession& s = r.one;
    const uint64_t now = r.firmware.owner().lastTimeUs();
    const uint32_t operation = s.beginOperation(now + 2000000, now);
    CHECK(operation != 0);
    C::SdoTransfer t;
    t.channel = *r.services.channel(0);
    t.operation = t.request = operation;
    t.step = 1;
    t.index = 0x6040;
    t.size = 2;
    t.data[0] = uint8_t(word);
    t.data[1] = uint8_t(word >> 8);
    t.direction = C::SdoDirection::DOWNLOAD;
    t.deadlineUs = now + 2000000;
    t.responseTimeoutUs = E::ROUTE_RESPONSE_US;
    CHECK(s.admitPrepared(t, now) == O::BusAdmission::ACCEPTED);
    // The route cannot authorize a different writer even on its attached session.
    CHECK(!r.route.preflight(s.sequence(), t, now));
    r.externalWord = &t;
    C::SdoCompletion done;
    bool settled = false;
    for (unsigned i = 0; i < 1000 && !settled; ++i) {
        r.console.now += 1000;
        r.driver.deliver();
        r.firmware.service();
        settled = s.settle(done);
    }
    CHECK(settled && done.outcome == C::SdoOutcome::SUCCESS);
    r.externalWord = nullptr;
}
// The predecessor the check step judged is judged again when the first write is offered.
void testPredecessorAtAdmission() {
    scenario = "rearm-predecessor";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    enabled(*r, trial);
    CHECK(r->run(position(1, trial, 0, 16)).failure == E::RouteFailure::NONE);
    r->release();
    size_t first = r->driver.requests.size();
    CHECK(!r->start(rearm(1, trial)));
    for (unsigned i = 0; i < 20000 && r->route.active() && r->route.record()->step < 2; ++i)
        r->turn();
    CHECK(r->route.active() && r->route.record()->checkPassed && r->downloadsFrom(first) == 0);
    ownWord(*r, 0x000f); // Now the latest word is not the trigger any more.
    finishRoute(*r);
    const E::RouteRecord& a = *r->route.record();
    CHECK(a.failure == E::RouteFailure::PREREQUISITE && std::strcmp(a.why, "control") == 0);
    CHECK(wordsFrom(*r, first, 1, 0x000f) == 1 && r->downloadsFrom(first) == 1); // Only the other writer's.
    r->dump();

    scenario = "mode-predecessor";
    std::unique_ptr<Rig> m(new Rig);
    first = m->driver.requests.size();
    CHECK(!m->start("M1,1,1,1,200"));
    // Step 7 is the typed mode select, after both full reads (steps 0 and 5) and the check (step 6).
    for (unsigned i = 0; i < 20000 && m->route.active() && m->route.record()->step < 7; ++i)
        m->turn();
    CHECK(m->route.active() && m->route.record()->checkPassed && m->downloadsFrom(first) == 0);
    ownWord(*m, 0x0006);
    finishRoute(*m);
    // Another writer's word since admission makes the check's reads stale; no per-boot history decides.
    CHECK(m->route.record()->failure == E::RouteFailure::PREREQUISITE &&
          std::strcmp(m->route.record()->why, "control") == 0 && !m->route.record()->modeRequested);
    CHECK(m->downloadsFrom(first) == 1 && m->driver.drives[0].mode == 0); // No 6060 write.
}
// begin() judges a plan built in code as the parser judges a line, before any bound divides by it.
void testPlanValidation() {
    scenario = "plan";
    std::unique_ptr<Rig> r(new Rig);
    E::RoutePlan enable, stop, move, mode;
    const std::string e = "E1,1,1,1,1,32823,5000,120,10000,900", s = "S1,1,1,1,2000,0,200", g = "G1,1,1,0,16,1,1000,"
                          "1000,10000,1000,19,1,4096,4096,1,32768,32768,1,262546,18,52,4096,1,65537,1024,291,0,0,0,1,2,"
                          "2000,0,500";
    CHECK(E::parseRouteCommand(e.data(), e.size(), enable) && E::routePlanValid(enable));
    CHECK(E::parseRouteCommand(s.data(), s.size(), stop) && E::routePlanValid(stop));
    CHECK(E::parseRouteCommand(g.data(), g.size(), move) && E::routePlanValid(move));
    CHECK(E::parseRouteCommand("M1,1,1,1,200", 12, mode) && E::routePlanValid(mode));
    std::vector<E::RoutePlan> bad(12, enable);
    bad[0].intervalMs = 0; // terminalBound divides by it.
    bad[1] = stop;
    bad[1].intervalMs = 0;
    bad[2] = move;
    bad[2].intervalMs = 0;
    bad[3] = move;
    bad[3].stopIntervalMs = 0; // The planned stop's bound divides by it.
    bad[4] = mode;
    bad[4].node = 128;
    bad[5].kind = E::RouteKind::NONE;
    bad[6].kind = static_cast<E::RouteKind>(42);
    bad[7].deadlineMs = 55001;
    bad[8] = move;
    bad[8].acceptValue = 0x1001; // Outside its mask.
    bad[9] = move;
    bad[9].stopAfter = 0; // A stop naming no cycle.
    bad[10] = stop;
    bad[10].bestEffortMs = 1000; // Best effort before the deadline.
    bad[11].start = 2; // A released start carries FREE (1) only; start 1 may record none (fix round c).
    bad[11].shaft = 0;
    for (const E::RoutePlan& plan : bad) {
        CHECK(!E::routePlanValid(plan));
        const char* refusal = r->route.begin(plan, r->console.now);
        CHECK(refusal && std::strcmp(refusal, "plan") == 0);
    }
    r->turns(50);
    CHECK(r->driver.requests.empty() && !r->route.record() && r->route.motionAdmissions() == 0);
    // The same plans as built by the parser are admitted.
    CHECK(!r->route.begin(stop, r->console.now));
}
std::string signLine(const std::string& text) {
    char field[16];
    std::snprintf(field, sizeof field, ",K%08lx", static_cast<unsigned long>(E::routeLineCrc(text.data(), text.size())));
    return text + field;
}
// The host's CRC-32 field: zlib's values, checked before any parse, and every single-digit change that
// still parses as another valid plan is refused.
void testIntegrity() {
    scenario = "integrity";
    CHECK(E::routeLineCrc("", 0) == 0xbe047a60u);                // zlib.crc32(b"T")
    CHECK(E::routeLineCrc("A1,5", 4) == 0x62328164u);            // zlib.crc32(b"TA1,5")
    CHECK(E::routeLineCrc("R2,9,1,16,5000", 14) == 0x3c9f15dbu); // zlib.crc32(b"TR2,9,1,16,5000")
    CHECK(E::routeLineCrc("H1,5", 4) == 0x1f3aceeeu);            // zlib.crc32(b"TH1,5")
    size_t body = 99;
    const std::string good = "A1,5,K62328164";
    CHECK(E::checkRouteIntegrity(good.data(), good.size(), body) && body == 4);
    const char* const bad[] = {"A1,5",           "A1,5,K6232816",  "A1,5,K623281640", "A1,5,K62328165",
                               "A1,5,K6232816A", "A1,6,K62328164", "A1,5K62328164",   "A1,5,k62328164",
                               "A1,5,K62328164 ", ",K62328164",    "A1,5,K6232816g",  "A1,5,,K62328164"};
    for (const char* text : bad) {
        size_t untouched = 99;
        CHECK(!E::checkRouteIntegrity(text, std::strlen(text), untouched) && untouched == 99);
    }
    CHECK(!E::checkRouteIntegrity(nullptr, 14, body));
    uint32_t trial = 40;
    const std::string lines[] = {move(1, trial), position(1, trial, 0, 16, 4, 100, "1,2,2000,0,200"),
                                 "E1,7,1,1,2,32823,-5000,120,10000,900", rearm(2, trial)};
    unsigned parsed = 0;
    for (const std::string& line : lines) {
        const std::string sent = signLine(line);
        CHECK(E::checkRouteIntegrity(sent.data(), sent.size(), body) && body == line.size());
        E::RoutePlan p;
        CHECK(E::parseRouteCommand(sent.data(), body, p));
        for (size_t at = 0; at < line.size(); ++at) {
            if (line[at] < '0' || line[at] > '9')
                continue;
            for (char digit = '0'; digit <= '9'; ++digit) {
                if (digit == line[at])
                    continue;
                std::string damaged = sent;
                damaged[at] = digit;
                E::RoutePlan other;
                parsed += E::parseRouteCommand(damaged.data(), line.size(), other);
                size_t untouched = 99;
                CHECK(!E::checkRouteIntegrity(damaged.data(), damaged.size(), untouched) && untouched == 99);
            }
        }
    }
    CHECK(parsed > 100); // Many of these changes are other valid plans: only the field refuses them.
}
// A planned stop the session refuses (path NONE) during a move: the move is withdrawn by the request
// itself, nothing of the stop is sent and later moves are fenced.
void testMoveStopRefused() {
    scenario = "move-stop-none";
    std::unique_ptr<Rig> r(new Rig);
    r->driver.drives[0].statusBits = true;
    r->driver.drives[0].travelReads = 400;
    uint32_t trial = 0;
    enabled(*r, trial);
    MoveSpec spec;
    spec.deadline = 30000;
    spec.interval = 5000;
    spec.stop = "1,1,2000,0,500";
    const size_t first = r->driver.requests.size();
    CHECK(!r->start(move(1, trial, spec)));
    bool aged = false;
    for (unsigned i = 0; i < 200000 && r->route.active(); ++i) {
        r->console.now += 1000;
        r->driver.deliver();
        r->firmware.service();
        const L::MoveContext& m = r->one.moveAction();
        if (!aged && m.observations >= 1 && m.phase == L::MovePhase::WAITING) {
            // The old stop cap would reject this cycle. Age is off at the binding.
            aged = true;
            r->console.now += 2800000;
            r->firmware.service();
        }
        r->route.service(r->firmware.owner().lastTimeUs());
    }
    const E::RouteRecord& x = *r->route.record();
    CHECK(aged && x.failure == E::RouteFailure::NONE && x.stopRequested && x.moveRequested);
    CHECK(x.stopPathRequested == uint8_t(E::StopPath::CONFIRMED));
    CHECK(r->one.moveAction().interruption == M::MoveInterruption::STOP);
    r->turns(500);
    CHECK(r->downloadsFrom(first) == 6 && wordsFrom(*r, first, 1, 0x010f) == 1 &&
          wordsFrom(*r, first, 1, 0x000b) == 0 && wordsFrom(*r, first, 1, 0x000f) == 0);
    r->dump();
}
// Abort or EMCY while a parameter is on its way, and abort with the trigger admitted but unsent: no
// later download leaves, the trigger never does, and nothing is fenced.
void testMoveEarlyWithdrawals() {
    const char* const names[] = {"move-abort-parameters", "move-emcy-parameters", "move-abort-queued-trigger"};
    for (unsigned k = 0; k < 3; ++k) {
        scenario = names[k];
        std::unique_ptr<Rig> r(new Rig);
        r->driver.drives[0].statusBits = true;
        r->driver.drives[0].travelReads = 40;
        uint32_t trial = 0;
        enabled(*r, trial);
        const size_t first = r->driver.requests.size();
        CHECK(!r->start(move(1, trial)));
        if (k < 2) {
            for (unsigned i = 0; i < 20000 && r->downloadsFrom(first) < 1; ++i)
                r->turn();
        } else {
            // The trigger leaves in the turn that admits it unless the SDK submission defers: once
            // the four parameters are out, every turn captures RX late.
            for (unsigned i = 0; i < 20000 && r->one.moveAction().phase != L::MovePhase::TRIGGER; ++i)
                r->turn(r->downloadsFrom(first) == 4);
            CHECK(r->downloadsFrom(first) == 4 && !triggerSent(*r, first)); // Admitted, not yet submitted.
        }
        if (k == 1) {
            M::Frame emcy = frame(0x81, 8);
            emcy.data[0] = 0x10;
            emcy.data[1] = 0xff;
            r->driver.push(emcy);
        } else {
            CHECK(!r->route.abort(r->console.now));
        }
        finishRoute(*r);
        r->turns(500);
        const E::RouteRecord& x = *r->route.record();
        CHECK(x.failure == (k == 1 ? E::RouteFailure::OBSERVATION : E::RouteFailure::ABORTED) && !x.stopRequested);
        CHECK(r->one.moveAction().interruption ==
              (k == 1 ? M::MoveInterruption::DRIVE_FAULT : M::MoveInterruption::CANCELLED));
        CHECK(!triggerSent(*r, first) && !r->one.moveFenced() && r->downloadsFrom(first) == (k < 2 ? 1u : 4u));
        r->dump();
    }
}
// An EMCY that arrives with the last parameter's reply, so the trigger is admitted but not yet handed
// over when the owner has received it. The same turn hands the trigger over, before the route can
// see the EMCY: the transmit hook refuses the 001F unsent, so the trigger never leaves, the move ends
// DRIVE_FAULT and the session is fenced. An EMCY with code zero is the no-error form under this
// route's policy and holds nothing back.
void testMoveEmcyBeforeTrigger() {
    const char* const names[] = {"move-emcy-queued-trigger", "move-emcy-zero-queued-trigger"};
    for (unsigned zero = 0; zero < 2; ++zero) {
        scenario = names[zero];
        std::unique_ptr<Rig> r(new Rig);
        r->driver.drives[0].statusBits = true;
        r->driver.drives[0].travelReads = zero ? 2 : 40;
        uint32_t trial = 0;
        enabled(*r, trial);
        const size_t first = r->driver.requests.size();
        CHECK(!r->start(move(1, trial)));
        for (unsigned i = 0; i < 20000 && r->downloadsFrom(first) < 4; ++i)
            r->turn();
        CHECK(r->downloadsFrom(first) == 4 && !triggerSent(*r, first)); // The last parameter is out.
        CHECK(r->one.moveAction().phase != L::MovePhase::TRIGGER);
        CHECK(r->one.moveAction().transmissionNoted && !r->one.faultBlocked());
        M::Frame emcy = frame(0x81, 8);
        emcy.data[0] = zero ? 0x00 : 0x10;
        emcy.data[1] = zero ? 0x00 : 0xff;
        r->driver.push(emcy);
        r->turn(); // Receives the EMCY and the reply, admits the trigger, then reaches its handover.
        CHECK(r->one.moveAction().phase == L::MovePhase::TRIGGER); // Admitted in this turn.
        CHECK(triggerSent(*r, first) == (zero != 0));
        finishRoute(*r);
        r->turns(500);
        const E::RouteRecord& x = *r->route.record();
        const L::MoveContext& c = r->one.moveAction();
        if (zero) {
            CHECK(x.failure == E::RouteFailure::NONE && !x.emcy);
            CHECK(c.state == M::ActionState::SUCCEEDED && !r->one.faultBlocked());
        } else {
            CHECK(x.failure == E::RouteFailure::OBSERVATION && std::strcmp(x.why, "emcy") == 0 && x.emcy);
            CHECK(c.outcome == M::ActionOutcome::DRIVE_FAULT && c.interruption == M::MoveInterruption::DRIVE_FAULT);
            CHECK(c.execution == M::ActionExecution::NOT_TRANSMITTED && c.triggerPresent &&
                  !c.trigger.transmissionPossible);
            CHECK(!triggerSent(*r, first) && r->downloadsFrom(first) == 4 && !x.stopRequested);
            CHECK(r->one.faultBlocked() && !r->one.moveFenced());
            CHECK(has(r->dump(), "TRIAL_EMCY data=10ff"));
        }
    }
}
// A trigger acknowledgement that arrives after its budget, and a boot-up during the cycles: the move
// ends without its rearm, stays fenced, and the late frame is only kept in the tail.
void testMoveLateTriggerAndBoot() {
    scenario = "move-late-trigger";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    d.statusBits = true;
    uint32_t trial = 0;
    enabled(*r, trial);
    d.lateIndex = 0x6040; // The next 6040 is the move's trigger.
    size_t first = r->driver.requests.size();
    const E::RouteRecord& late = r->run(move(1, trial));
    CHECK(late.failure == E::RouteFailure::ACTION && d.lateHeld && r->downloadsFrom(first) == 5);
    CHECK(r->one.moveFenced() && r->one.moveAction().uncertain &&
          r->one.moveAction().execution == M::ActionExecution::UNKNOWN);
    const unsigned terminals = late.terminalCount;
    r->driver.push(d.late);
    r->turns(50);
    CHECK(late.terminalCount == terminals && late.failure == E::RouteFailure::ACTION);
    CHECK(has(r->dump(), "TAIL k=0 ") && has(r->dump(), "id=581 ext=0 rtr=0 dlc=8 data=6040600000000000"));
    r->turns(500);
    CHECK(r->downloadsFrom(first) == 5 && wordsFrom(*r, first, 1, 0x000f) == 0);
    r->release();
    CHECK(r->start(move(1, trial)) != nullptr);

    scenario = "move-boot";
    std::unique_ptr<Rig> b(new Rig);
    b->driver.drives[0].statusBits = true;
    b->driver.drives[0].travelReads = 40;
    trial = 0;
    enabled(*b, trial);
    first = b->driver.requests.size();
    CHECK(!b->start(move(1, trial)));
    for (unsigned i = 0; i < 40000 && b->route.active() && b->one.moveAction().observations < 1; ++i)
        b->turn();
    M::Frame boot = frame(0x701, 1);
    boot.data[0] = 0;
    b->driver.push(boot);
    finishRoute(*b);
    b->turns(500);
    const E::RouteRecord& x = *b->route.record();
    CHECK(x.failure == E::RouteFailure::ACTION && b->one.moveFenced() && b->downloadsFrom(first) == 5);
    CHECK(b->one.moveAction().interruption == M::MoveInterruption::INVALIDATED);
    CHECK(wordsFrom(*b, first, 1, 0x000f) == 0 && wordsFrom(*b, first, 1, 0x010f) == 0);
    b->dump();
    b->release();
    CHECK(b->start(move(1, trial)) != nullptr);
}
// One node's fence and lost trigger do not reach the other node, and the other node's routes do not
// unfence it.
void testFencedNodeIsolation() {
    scenario = "fenced-node-isolation";
    std::unique_ptr<Rig> r(new Rig);
    r->driver.drives[0].statusBits = r->driver.drives[1].statusBits = true;
    uint32_t trial = 0;
    enabled(*r, trial, 1);
    r->driver.drives[0].silentIndex = 0x6040;
    r->driver.drives[0].silentWord = 0x001f;
    CHECK(r->run(move(1, trial)).failure == E::RouteFailure::ACTION && r->one.moveFenced());
    r->release();
    enabled(*r, trial, 2);
    const size_t first = r->driver.requests.size();
    CHECK(r->run(move(2, trial)).failure == E::RouteFailure::NONE && !r->two.moveFenced() && r->one.moveFenced());
    r->release();
    CHECK(r->run(position(2, trial, 16, 32)).failure == E::RouteFailure::NONE);
    r->release();
    CHECK(r->run(rearm(2, trial)).failure == E::RouteFailure::NONE);
    r->release();
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        CHECK(r->driver.requests[i].id == 0x602);
    CHECK(r->one.moveFenced() && r->start(move(1, trial)) != nullptr && r->start(rearm(1, trial)) != nullptr);
}
// A POSITION whose planned stop the session refused: REARM checks the drive afresh, refusing while it
// reports released and admitting its one 000F once the report is idle again.
void testRearmAfterRefusedStop() {
    scenario = "rearm-after-refused-stop";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    enabled(*r, trial);
    Drive& d = r->driver.drives[0];
    d.monitorAfterTrigger = L::MONITOR_RELEASED;
    size_t first = r->driver.requests.size();
    const E::RouteRecord& p = r->run(position(1, trial, 0, 16, 6, 100, "1,4,2000,0,250"));
    CHECK(p.failure == E::RouteFailure::REFUSED && std::strcmp(p.why, "stop") == 0 && !p.stopRequested &&
          p.stopPathRequested == uint8_t(E::StopPath::NONE) && p.cycles == 4);
    CHECK(r->downloadsFrom(first) == 5 && wordsFrom(*r, first, 1, 0x010f) == 0 && wordsFrom(*r, first, 1, 0x000b) == 0);
    r->release();
    first = r->driver.requests.size();
    const E::RouteRecord& a = r->run(rearm(1, trial));
    CHECK(a.failure == E::RouteFailure::PREREQUISITE && std::strcmp(a.why, "released") == 0);
    CHECK(r->downloadsFrom(first) == 0);
    r->release();
    d.monitor = uint16_t(d.monitor & ~L::MONITOR_RELEASED);
    CHECK(r->run(rearm(1, trial)).failure == E::RouteFailure::NONE && wordsFrom(*r, first, 1, 0x000f) == 1 &&
          r->downloadsFrom(first) == 1);
}
// The session's handover recheck through FirmwareProbe's preflight: a parameter admitted while the
// admission read was within its age cap, handed over once it was not, never leaves.
void testMovePreflightAtHandover() {
    scenario = "move-preflight";
    std::unique_ptr<Rig> r(new Rig);
    r->driver.drives[0].statusBits = true;
    uint32_t trial = 0;
    enabled(*r, trial);
    M::TimingPolicy timing;
    timing.moveAgeUs = 9 * M::serviceBudgetUs(timing.responseTimeoutUs);
    CHECK(r->firmware.owner().setTiming(r->services.channel(0)->binding, timing, r->console.now));
    const size_t first = r->driver.requests.size();
    CHECK(!r->start(move(1, trial)));
    for (unsigned i = 0; i < 20000 && r->route.active() && !r->route.record()->moveRequested; ++i)
        r->turn();
    CHECK(r->route.record()->moveRequested && r->downloadsFrom(first) == 0);
    // The route's age cap for the move's admission read; the next turn admits 607A at the cap and the
    // turn after that hands it over just past it.
    const uint64_t cap = 9 * MotorControlCAN::serviceBudgetUs(E::ROUTE_RESPONSE_US);
    const uint64_t admission = r->one.moveAction().admission.earliestUs;
    CHECK(r->console.now < admission + cap - 1500);
    r->console.now = admission + cap - 1500;
    finishRoute(*r);
    r->turns(200);
    CHECK(r->downloadsFrom(first) == 0 && !r->one.moveFenced());
    CHECK(r->one.moveAction().interruption == M::MoveInterruption::INVALIDATED &&
          r->one.moveRefusal().detail == int32_t(M::MoveError::STATE));
    CHECK(r->route.record()->failure == E::RouteFailure::ACTION);
}
// ----------------------------------------------- packets 15, 16, 21 and 22: the routes of 2026-11-04
// A released drive as this fake reports one: 2100 bit 4 set, 6041 low bits 000, mode 1. The words then
// move bit 4 as releaseWords chooses. The values echo the bench's shape and are this test's own.
void releasedDrive(Drive& d) {
    d.monitor = 0x0011;
    d.status = 0x8050;
    d.mode = 1;
    d.releaseWords = true;
}
std::string quick(unsigned node, uint32_t& trial, unsigned cycles = 3, unsigned interval = 100, unsigned attended = 1) {
    return "Q" + std::to_string(node) + "," + id(trial) + "," + std::to_string(attended) + "," +
           std::to_string(cycles) + "," + std::to_string(interval);
}
std::string words67(unsigned node, uint32_t& trial, unsigned six = 2, unsigned seven = 3, unsigned interval = 100,
                    unsigned attended = 1) {
    return "W" + std::to_string(node) + "," + id(trial) + "," + std::to_string(attended) + "," +
           std::to_string(six) + "," + std::to_string(seven) + "," + std::to_string(interval);
}
std::string relative(unsigned node, uint32_t& trial, int sp, int displacement, unsigned cycles = 4,
                     unsigned interval = 100, const char* stop = "0,0,0,0,0") {
    std::string text = position(node, trial, sp, displacement, cycles, interval, stop);
    text[0] = 'L';
    return text;
}
// Turn until the route has finished `cycles` observation cycles and nothing of the session is in
// flight, so that another writer can be admitted between two cycles.
void untilIdleAfter(Rig& r, unsigned cycles) {
    for (unsigned i = 0; i < 80000 && r.route.active() && (r.route.record()->cycles < cycles || r.one.busy()); ++i)
        r.turn();
    CHECK(r.route.active() && r.route.record()->cycles >= cycles && !r.one.busy());
}
void testParseNewRoutes() {
    scenario = "parse-new-routes";
    // Appended after READ_HISTORY: every earlier route keeps the number its records were printed with.
    CHECK(unsigned(E::RouteKind::RELEASED_QUICK) == 11 && unsigned(E::RouteKind::WORD67) == 12 &&
          unsigned(E::RouteKind::RELATIVE) == 13);
    CHECK(std::strcmp(E::routeName(E::RouteKind::RELEASED_QUICK), "released-quick") == 0 &&
          std::strcmp(E::routeName(E::RouteKind::WORD67), "word67") == 0 &&
          std::strcmp(E::routeName(E::RouteKind::RELATIVE), "relative") == 0);
    E::RoutePlan p;
    const std::string q = "Q2,5,1,16,250";
    CHECK(E::parseRouteCommand(q.data(), q.size(), p) && p.kind == E::RouteKind::RELEASED_QUICK && p.node == 2 &&
          p.trial == 5 && p.attended && p.cycles == 16 && p.intervalMs == 250);
    const std::string w = "W1,6,1,4,16,20";
    CHECK(E::parseRouteCommand(w.data(), w.size(), p) && p.kind == E::RouteKind::WORD67 && p.wordCycles == 4 &&
          p.cycles == 16 && p.intervalMs == 20);
    const std::string l = "L1,7,1,-3,-16,1,1000,1000,8,250,1,4,2000,0,100";
    CHECK(E::parseRouteCommand(l.data(), l.size(), p) && p.kind == E::RouteKind::RELATIVE && p.startPosition == -3 &&
          p.target == -16 && p.stopKind == 1 && p.stopAfter == 4);
    const char* const bad[] = {"Q1,5,1,0,250",    "Q1,5,1,17,250",   "Q1,5,1,3,19",      "Q1,5,2,3,250",
                               "Q1,5,1,3",        "Q1,5,1,3,250,1",  "Q1,5,1,3,5001",    "W1,6,1,0,3,100",
                               "W1,6,1,5,3,100",  "W1,6,1,2,0,100",  "W1,6,1,2,17,100",  "W1,6,1,2,3,19",
                               "W1,6,1,2,3",      "W1,6,2,2,3,100",  "q1,5,1,3,250",
                               "L1,7,1,0,0,1,1000,1000,8,250,0,0,0,0,0",       // No displacement.
                               "L1,7,1,0,1000001,1,1000,1000,8,250,0,0,0,0,0", // Outside 607A.
                               "L1,7,1,0,16,3001,1000,1000,8,250,0,0,0,0,0",
                               "L1,7,1,0,16,1,1000,1000,17,250,0,0,0,0,0",
                               "L1,7,1,0,16,1,1000,1000,8,250,1,9,2000,0,100", // Stop after the last cycle.
                               "L1,7,1,0,16,1,1000,1000,8,250,0,0,0,0,100"};
    for (const char* text : bad) {
        E::RoutePlan untouched;
        if (E::parseRouteCommand(text, std::strlen(text), untouched))
            std::fprintf(stderr, "accepted: %s\n", text);
        CHECK(!E::parseRouteCommand(text, std::strlen(text), untouched) && untouched.kind == E::RouteKind::NONE);
    }
    // A plan built in code is judged the same way: no zero displacement, no witness on an absolute move.
    std::unique_ptr<Rig> r(new Rig);
    E::RoutePlan zero;
    CHECK(E::parseRouteCommand(l.data(), l.size(), zero));
    zero.target = 0;
    E::RoutePlan word;
    CHECK(E::parseRouteCommand(w.data(), w.size(), word));
    word.wordCycles = 5;
    uint32_t trial = 0;
    E::RoutePlan based;
    const std::string g = move(1, trial);
    CHECK(E::parseRouteCommand(g.data(), g.size(), based) && !based.relativeBase && !based.base);
    based.base = 3;
    for (const E::RoutePlan* plan : {&zero, &word, &based}) {
        CHECK(!E::routePlanValid(*plan));
        const char* refusal = r->route.begin(*plan, r->console.now);
        CHECK(refusal && std::strcmp(refusal, "plan") == 0);
    }
    CHECK(r->driver.requests.empty() && r->route.motionAdmissions() == 0);
}
// Packet 16 step 3: one 000B on a released drive whose release two fresh reads show, then cycles.
void testReleasedQuick() {
    scenario = "released-quick";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    releasedDrive(d);
    uint32_t trial = 0;
    CHECK(std::strcmp(r->start(quick(1, trial, 3, 100, 0)), "unattended") == 0);
    // Two full reads, the word and seven per cycle: fifteen cycles fit 128 terminals, sixteen do not.
    CHECK(std::strcmp(r->start(quick(1, trial, 16)), "capacity") == 0);
    CHECK(std::strcmp(r->start(quick(1, trial, 12, 5000)), "duration") == 0);
    CHECK(r->driver.requests.empty() && r->route.motionAdmissions() == 0);
    size_t first = r->driver.requests.size();
    const E::RouteRecord& q = r->run(quick(1, trial, 3));
    CHECK(q.failure == E::RouteFailure::NONE && q.checkPassed && q.firstPresent && q.cycles == 3);
    CHECK(q.motionTotal == 1 && q.caseCount == 1 && !q.priorPresent);
    size_t at = first;
    expectUploads(*r, at, 1, FULL, 9);
    expectUploads(*r, at, 1, FULL, 9);
    const uint8_t word[8] = {0x2b, 0x40, 0x60, 0, 0x0b, 0, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, word));
    for (unsigned i = 0; i < 3; ++i)
        expectUploads(*r, at, 1, IMAGE, 7);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(first) == 1);
    // Acknowledged through the session, so the 000B is its latest word; no stop action ran.
    CHECK(r->one.latestControl() && r->one.latestControl()->transfer.data[0] == 0x0b && !r->one.stopActive() &&
          r->one.stopPath() == E::StopPath::NONE);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL id=4 node=1 route=released-quick failure=0 why=none lost=0 terminals=40 "));
    CHECK(has(text, "TRIAL_PLAN route=released-quick node=1 trial=4 attended=1 cycles=3 interval=100\n"));
    CHECK(has(text, "TRIAL_FIRST passed=1 blocks=1d 1001=00 603f=0000 2100=0011 6041=8050 6061=01 6064=0 606c=0\n"));
    CHECK(has(text, "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0011 6041=8050 6061=01 6064=0 606c=0\n"));
    CHECK(has(text, "TRIAL_CONTROL prior=0 pword=0000 pop=0 pus=0 latest=1 word=000b latestop="));
    r->release();
    // 2100 bit 2 latched with 6064 unchanged across both reads, as node 2 read after trial 213: admitted,
    // and the record keeps the earlier 000B as what the session knew.
    scenario = "released-quick-latched";
    d.monitor = 0x0014;
    d.position = 1187;
    first = r->driver.requests.size();
    const E::RouteRecord& latched = r->run(quick(1, trial, 1));
    CHECK(latched.failure == E::RouteFailure::NONE && latched.checkPassed && r->downloadsFrom(first) == 1);
    text = r->dump();
    CHECK(has(text, "TRIAL_FIRST passed=1 blocks=1d 1001=00 603f=0000 2100=0014 6041=8050 6061=01 6064=1187 "));
    CHECK(has(text, "TRIAL_CONTROL prior=1 pword=000b "));
    r->release();
    // The same latched bit with 6064 changing between the reads: refused before any write.
    scenario = "released-quick-moving";
    d.drift = 1;
    first = r->driver.requests.size();
    const E::RouteRecord& moving = r->run(quick(1, trial, 1));
    CHECK(moving.failure == E::RouteFailure::PREREQUISITE && std::strcmp(moving.why, "running") == 0);
    CHECK(moving.checkPresent && !moving.checkPassed && r->downloadsFrom(first) == 0);
    CHECK(has(r->dump(), "TRIAL_FIRST passed=0 "));
    r->release();
    // Three per route and node, counted whatever the outcome.
    CHECK(std::strcmp(r->start(quick(1, trial, 1)), "budget") == 0 && r->route.motionAdmissions() == 3);

    // Each condition of the check, on a fake of its own, refuses before any write.
    struct Case {
        const char* why;
        uint16_t monitor, status;
        uint8_t mode, errorRegister;
        uint16_t errorCode;
        int32_t velocity;
    };
    const Case cases[] = {{"unreleased", 0x0001, 0x8050, 1, 0, 0, 0}, {"status", 0x0011, 0x8037, 1, 0, 0, 0},
                          {"status", 0x0011, 0x8051, 1, 0, 0, 0},     {"mode", 0x0011, 0x8050, 0, 0, 0, 0},
                          {"alarm", 0x0019, 0x8050, 1, 0, 0, 0},      {"velocity", 0x0011, 0x8050, 1, 0, 0, 2},
                          {"error-register", 0x0011, 0x8050, 1, 1, 0, 0},
                          {"fault-code", 0x0011, 0x8050, 1, 0, 0x7531, 0}};
    for (const Case& c : cases) {
        scenario = c.why;
        std::unique_ptr<Rig> f(new Rig);
        Drive& e = f->driver.drives[1];
        releasedDrive(e);
        e.monitor = c.monitor;
        e.status = c.status;
        e.mode = c.mode;
        e.errorRegister = c.errorRegister;
        e.errorCode = c.errorCode;
        e.velocity = c.velocity;
        uint32_t t = 0;
        const E::RouteRecord& x = f->run(quick(2, t, 2));
        CHECK(x.failure == E::RouteFailure::PREREQUISITE && std::strcmp(x.why, c.why) == 0);
        CHECK(f->downloadsFrom(0) == 0 && f->driver.requests.size() == 18 && !f->two.latestControl());
        f->dump();
    }

    // Another writer between the check and the write: the 000B is not offered.
    scenario = "released-quick-predecessor";
    std::unique_ptr<Rig> o(new Rig);
    releasedDrive(o->driver.drives[0]);
    trial = 0;
    first = o->driver.requests.size();
    CHECK(!o->start(quick(1, trial, 2)));
    for (unsigned i = 0; i < 20000 && o->route.active() && o->route.record()->step < 3; ++i)
        o->turn();
    CHECK(o->route.active() && o->route.record()->checkPassed && o->downloadsFrom(first) == 0);
    ownWord(*o, 0x000b);
    finishRoute(*o);
    CHECK(o->route.record()->failure == E::RouteFailure::PREREQUISITE &&
          std::strcmp(o->route.record()->why, "control") == 0);
    CHECK(o->downloadsFrom(first) == 1); // Only the other writer's.
    o->dump();

    // A lost reply leaves the word uncertain and no latest word, and is never replayed.
    scenario = "released-quick-lost";
    std::unique_ptr<Rig> l(new Rig);
    releasedDrive(l->driver.drives[0]);
    l->driver.drives[0].silentIndex = 0x6040;
    l->driver.drives[0].silentWord = 0x000b;
    trial = 0;
    const E::RouteRecord& lost = l->run(quick(1, trial, 3));
    CHECK(lost.failure == E::RouteFailure::SERVICE && std::strcmp(lost.why, "uncertain") == 0 && lost.cycles == 0);
    CHECK(l->downloadsFrom(0) == 1 && !l->one.latestControl());
    CHECK(has(l->dump(), "TRIAL_CONTROL prior=0 pword=0000 pop=0 pus=0 latest=0 word=0000 latestop=0\n"));
    l->turns(500);
    CHECK(l->downloadsFrom(0) == 1);

    // An alarm in a cycle after the word, and an EMCY, each end the route with nothing more written.
    scenario = "released-quick-alarm";
    std::unique_ptr<Rig> a(new Rig);
    releasedDrive(a->driver.drives[0]);
    a->driver.drives[0].trapWord = 0x000b;
    a->driver.drives[0].trapMonitor = L::MONITOR_ALARM;
    trial = 0;
    const E::RouteRecord& alarm = a->run(quick(1, trial, 4));
    CHECK(alarm.failure == E::RouteFailure::OBSERVATION && std::strcmp(alarm.why, "alarm") == 0 && alarm.cycles == 1);
    CHECK(a->downloadsFrom(0) == 1);
    scenario = "released-quick-emcy";
    std::unique_ptr<Rig> m(new Rig);
    releasedDrive(m->driver.drives[0]);
    trial = 0;
    CHECK(!m->start(quick(1, trial, 6, 300)));
    untilCycles(*m, 1);
    M::Frame emcy = frame(0x81, 8);
    emcy.data[0] = 0x10;
    emcy.data[1] = 0xff;
    m->driver.push(emcy);
    finishRoute(*m);
    CHECK(m->route.record()->failure == E::RouteFailure::OBSERVATION && std::strcmp(m->route.record()->why, "emcy") == 0);
    CHECK(m->downloadsFrom(0) == 1 && has(m->dump(), "TRIAL_EMCY data=10ff"));
}
// Packet 15: 0006, its cycles, then 0007 only after a last cycle in mode 1 with low bits 001.
void testWord67() {
    scenario = "word67";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    releasedDrive(d);
    uint32_t trial = 0;
    CHECK(std::strcmp(r->start(words67(1, trial, 2, 3, 100, 0)), "unattended") == 0);
    // 20 plus seven per cycle of either word: fifteen in all fit, sixteen do not.
    CHECK(std::strcmp(r->start(words67(1, trial, 4, 12)), "capacity") == 0);
    CHECK(std::strcmp(r->start(words67(1, trial, 1, 15)), "capacity") == 0);
    CHECK(std::strcmp(r->start(words67(1, trial, 4, 8, 5000)), "duration") == 0);
    CHECK(r->driver.requests.empty() && r->route.motionAdmissions() == 0);
    const E::RouteRecord& w = r->run(words67(1, trial, 2, 3));
    CHECK(w.failure == E::RouteFailure::NONE && w.checkPassed && w.firstPresent && w.cycles == 5);
    size_t at = 0;
    expectUploads(*r, at, 1, FULL, 9);
    expectUploads(*r, at, 1, FULL, 9);
    const uint8_t six[8] = {0x2b, 0x40, 0x60, 0, 0x06, 0, 0, 0}, seven[8] = {0x2b, 0x40, 0x60, 0, 0x07, 0, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, six));
    expectUploads(*r, at, 1, IMAGE, 7);
    expectUploads(*r, at, 1, IMAGE, 7);
    CHECK(download(r->driver.requests[at++], 1, seven));
    for (unsigned i = 0; i < 3; ++i)
        expectUploads(*r, at, 1, IMAGE, 7);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(0) == 2);
    // No other word: never 000F or 001F, and the drive is left with 0007 as the latest word.
    CHECK(wordsFrom(*r, 0, 1, 0x000f) == 0 && wordsFrom(*r, 0, 1, 0x001f) == 0);
    CHECK(r->one.latestControl() && r->one.latestControl()->transfer.data[0] == 0x07);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL id=5 node=1 route=word67 failure=0 why=none lost=0 terminals=55 "));
    CHECK(has(text, "TRIAL_PLAN route=word67 node=1 trial=5 attended=1 c6=2 cycles=3 interval=100\n"));
    CHECK(has(text, "TRIAL_CONTROL prior=0 pword=0000 pop=0 pus=0 latest=1 word=0007 latestop="));
    CHECK(has(text, "TRIAL_LAST passed=1 blocks=1c 1001=00 603f=0000 2100=0001 6041=8053 6061=01 "));
    r->release();
    // The drive this fake now reports is not released: the same route refuses before any write.
    const E::RouteRecord& again = r->run(words67(1, trial, 1, 1));
    CHECK(again.failure == E::RouteFailure::PREREQUISITE && std::strcmp(again.why, "unreleased") == 0);
    CHECK(r->downloadsFrom(0) == 2);
    r->release();
    // Fifteen cycles in all is the capacity bound, and it runs.
    scenario = "word67-capacity";
    std::unique_ptr<Rig> c(new Rig);
    releasedDrive(c->driver.drives[0]);
    trial = 0;
    const E::RouteRecord& full = c->run(words67(1, trial, 3, 12, 20));
    CHECK(full.failure == E::RouteFailure::NONE && full.cycles == 15 && full.terminalCount == 125);

    // Word 6 not reaching low bits 001: the observation ends it, and 0007 is never written.
    scenario = "word67-status";
    std::unique_ptr<Rig> s(new Rig);
    releasedDrive(s->driver.drives[0]);
    s->driver.drives[0].followWords = false;
    trial = 0;
    const E::RouteRecord& status = s->run(words67(1, trial, 3, 4));
    CHECK(status.failure == E::RouteFailure::OBSERVATION && std::strcmp(status.why, "status") == 0 &&
          status.cycles == 3);
    CHECK(s->downloadsFrom(0) == 1 && wordsFrom(*s, 0, 1, 0x0007) == 0 && wordsFrom(*s, 0, 1, 0x0006) == 1);
    CHECK(s->one.latestControl() && s->one.latestControl()->transfer.data[0] == 0x06);
    s->dump();
    // An alarm after 0006 ends it at that cycle.
    scenario = "word67-alarm";
    std::unique_ptr<Rig> a(new Rig);
    releasedDrive(a->driver.drives[0]);
    a->driver.drives[0].trapWord = 0x0006;
    a->driver.drives[0].trapMonitor = L::MONITOR_ALARM;
    trial = 0;
    const E::RouteRecord& alarm = a->run(words67(1, trial, 3, 4));
    CHECK(alarm.failure == E::RouteFailure::OBSERVATION && std::strcmp(alarm.why, "alarm") == 0 && alarm.cycles == 1);
    CHECK(a->downloadsFrom(0) == 1 && wordsFrom(*a, 0, 1, 0x0007) == 0);
    // 0007 follows only this route's own acknowledged 0006: another writer's 0006 in between refuses it.
    scenario = "word67-predecessor";
    std::unique_ptr<Rig> o(new Rig);
    releasedDrive(o->driver.drives[0]);
    trial = 0;
    CHECK(!o->start(words67(1, trial, 3, 2, 500)));
    untilIdleAfter(*o, 1);
    ownWord(*o, 0x0006);
    finishRoute(*o);
    CHECK(o->route.record()->failure == E::RouteFailure::PREREQUISITE &&
          std::strcmp(o->route.record()->why, "control") == 0 && o->route.record()->cycles == 3);
    CHECK(o->downloadsFrom(0) == 2 && wordsFrom(*o, 0, 1, 0x0006) == 2 && wordsFrom(*o, 0, 1, 0x0007) == 0);
    o->dump();
    // A lost 0006 is never followed by 0007.
    scenario = "word67-lost";
    std::unique_ptr<Rig> l(new Rig);
    releasedDrive(l->driver.drives[0]);
    l->driver.drives[0].silentIndex = 0x6040;
    l->driver.drives[0].silentWord = 0x0006;
    trial = 0;
    const E::RouteRecord& lost = l->run(words67(1, trial));
    CHECK(lost.failure == E::RouteFailure::SERVICE && std::strcmp(lost.why, "uncertain") == 0 && !l->one.latestControl());
    l->turns(500);
    CHECK(l->downloadsFrom(0) == 1 && wordsFrom(*l, 0, 1, 0x0007) == 0);
}
// Packet 19 and 21: a rearm follows exactly the predecessor the host names, of a finished record.
void testRearmPredecessors() {
    scenario = "rearm-predecessors";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    enabled(*r, trial);
    CHECK(r->run(position(1, trial, 0, 16)).failure == E::RouteFailure::NONE);
    r->release();
    CHECK(std::strcmp(r->start(rearm(1, trial, 3, 100, 1, 2)), "control") == 0); // No halt was written.
    CHECK(std::strcmp(r->start(rearm(1, trial, 3, 100, 1, 3)), "control") == 0); // Not a relative trigger.
    CHECK(r->run(rearm(1, trial, 3, 100, 1, 1)).failure == E::RouteFailure::NONE);
    r->release();
    // From a halt: the planned HALT's acknowledged 010F inside a finished POSITION record.
    const E::RouteRecord& p = r->run(position(1, trial, 16, 32, 4, 100, "1,2,2000,0,200"));
    CHECK(p.failure == E::RouteFailure::NONE && p.stopRequested);
    const uint32_t haltOp = r->one.latestControl()->transfer.operation;
    CHECK(r->one.latestControl()->transfer.data[0] == 0x0f && r->one.latestControl()->transfer.data[1] == 0x01);
    r->release();
    CHECK(std::strcmp(r->start(rearm(1, trial, 3, 100, 1, 1)), "control") == 0);
    CHECK(std::strcmp(r->start(rearm(1, trial, 3, 100, 1, 3)), "control") == 0);
    size_t first = r->driver.requests.size();
    const E::RouteRecord& h = r->run(rearm(1, trial, 3, 100, 1, 2));
    CHECK(h.failure == E::RouteFailure::NONE && h.checkPassed && h.rearmFollows == haltOp && h.rearmFollowsWord == 0x010f);
    size_t at = first;
    expectUploads(*r, at, 1, FULL, 9);
    const uint8_t word[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, word));
    for (unsigned i = 0; i < 3; ++i)
        expectUploads(*r, at, 1, IMAGE, 7);
    CHECK(at == r->driver.requests.size());
    std::string text = r->dump();
    CHECK(has(text, " attended=1 pred=2 cycles=3 interval=100\n"));
    CHECK(has(text, ("TRIAL_REARM pword=010f predop=" + std::to_string(haltOp)).c_str()) &&
          has(text, " latest=1 word=000f "));
    r->release();
    // From a relative trigger: the 005F of a finished RELATIVE record.
    CHECK(r->run(relative(1, trial, 16, 8)).failure == E::RouteFailure::NONE);
    r->release();
    CHECK(std::strcmp(r->start(rearm(1, trial, 3, 100, 1, 1)), "control") == 0);
    CHECK(std::strcmp(r->start(rearm(1, trial, 3, 100, 1, 2)), "control") == 0);
    const E::RouteRecord& t = r->run(rearm(1, trial, 3, 100, 1, 3));
    CHECK(t.failure == E::RouteFailure::NONE && t.rearmFollowsWord == 0x005f);
    CHECK(has(r->dump(), "TRIAL_REARM pword=005f "));
    r->release();
    CHECK(r->route.motionAdmissions() == 9);
    // Three rearms on this node: a fourth is over the cap whatever it names.
    CHECK(std::strcmp(r->start(rearm(1, trial, 3, 100, 1, 1)), "budget") == 0);

    // A RELATIVE's planned HALT is not a predecessor any rearm names.
    scenario = "rearm-relative-halt";
    std::unique_ptr<Rig> v(new Rig);
    trial = 0;
    enabled(*v, trial);
    CHECK(v->run(relative(1, trial, 0, 16, 4, 100, "1,2,2000,0,200")).failure == E::RouteFailure::NONE);
    v->release();
    CHECK(v->one.latestControl() && v->one.latestControl()->transfer.data[1] == 0x01);
    for (unsigned k = 1; k <= 3; ++k)
        CHECK(std::strcmp(v->start(rearm(1, trial, 3, 100, 1, k)), "control") == 0);

    // A HALT whose 010F reply was lost leaves no latest word: nothing follows it.
    scenario = "rearm-halt-lost";
    std::unique_ptr<Rig> l(new Rig);
    trial = 0;
    enabled(*l, trial);
    l->driver.drives[0].silentIndex = 0x6040;
    l->driver.drives[0].silentWord = 0x010f;
    l->run(position(1, trial, 0, 16, 4, 100, "1,2,2000,0,200"));
    l->release();
    CHECK(!l->one.latestControl());
    first = l->driver.requests.size();
    for (unsigned k = 1; k <= 3; ++k)
        CHECK(l->start(rearm(1, trial, 3, 100, 1, k)) != nullptr);
    l->turns(100);
    CHECK(l->driver.requests.size() == first);
}
// Packet 21: POSITION's shape with a displacement and the 005F trigger; the base the record shows.
void testRelative() {
    scenario = "relative";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    CHECK(std::strcmp(r->start(relative(1, trial, 0, 16)), "control") == 0); // No 000F yet.
    enabled(*r, trial);
    CHECK(std::strcmp(r->start(relative(1, trial, 0, 16, 16)), "capacity") == 0);
    CHECK(std::strcmp(r->start(relative(1, trial, 0, 16, 12, 5000)), "duration") == 0);
    // An earlier absolute experiment, so the record can show the 607A this object last wrote.
    const E::RouteRecord& p = r->run(position(1, trial, 0, 16));
    CHECK(p.failure == E::RouteFailure::NONE);
    const uint32_t positionTrial = p.plan.trial;
    r->release();
    CHECK(r->run(rearm(1, trial)).failure == E::RouteFailure::NONE);
    r->release();
    size_t first = r->driver.requests.size();
    const E::RouteRecord& v = r->run(relative(1, trial, 16, -6, 4, 100, "1,3,2000,0,200"));
    CHECK(v.failure == E::RouteFailure::NONE && v.checkPassed && v.cycles == 3 && v.stopRequested);
    CHECK(v.motionTotal == 6 && v.caseCount == 1); // M, E, P, R, and this one with its planned stop.
    CHECK(v.targetReadPresent && v.targetRead == 16 && v.commandedKnown && v.commanded == 16 &&
          v.commandedTrial == positionTrial && !v.commandedRelative);
    size_t at = first;
    expectUploads(*r, at, 1, DRIVER_GROUP, 2);
    expectUploads(*r, at, 1, FULL, 9);
    const Address before[] = {{0x6081, 0}, {0x6083, 0}, {0x6084, 0}, {0x607a, 0}};
    expectUploads(*r, at, 1, before, 4);
    const uint8_t writes[5][8] = {{0x23, 0x7a, 0x60, 0, 0xfa, 0xff, 0xff, 0xff},
                                  {0x23, 0x81, 0x60, 0, 1, 0, 0, 0},
                                  {0x23, 0x83, 0x60, 0, 0xe8, 3, 0, 0},
                                  {0x23, 0x84, 0x60, 0, 0xe8, 3, 0, 0},
                                  {0x2b, 0x40, 0x60, 0, 0x5f, 0, 0, 0}};
    for (const auto& bytes : writes)
        CHECK(download(r->driver.requests[at++], 1, bytes));
    for (unsigned i = 0; i < 3; ++i)
        expectUploads(*r, at, 1, IMAGE, 7);
    const uint8_t halt[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0x01, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, halt));
    CHECK(wordsFrom(*r, first, 1, 0x001f) == 0 && r->one.stopAction(L::StopKind::HALT).predecessorWord == 0x005f);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_PLAN route=relative node=1 trial=") && has(text, " sp=16 target=-6 rpm=1 up=1000 "));
    CHECK(has(text, "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0001 6041=8037 6061=01 6064=16 606c=0\n"));
    CHECK(has(text, ("TRIAL_BASE read=1 target=16 known=1 prev=16 prevTrial=" + std::to_string(positionTrial) +
                     " prevRelative=0 basis=0 witness=0\n").c_str()));
    r->release();
    // The planned stop counted against stop too; its 010F is no rearm's predecessor, so a new relative
    // experiment needs a new 000F that nothing here writes.
    CHECK(std::strcmp(r->start(relative(1, trial, 16, 8)), "control") == 0);

    // A second relative after one: the record shows that the last 607A was a displacement.
    scenario = "relative-after-relative";
    std::unique_ptr<Rig> s(new Rig);
    trial = 0;
    enabled(*s, trial);
    const E::RouteRecord& one = s->run(relative(1, trial, 0, 16));
    CHECK(one.failure == E::RouteFailure::NONE && !one.commandedKnown && one.targetRead == 5000);
    CHECK(has(s->dump(), "TRIAL_BASE read=1 target=5000 known=0 prev=0 prevTrial=0 prevRelative=0 basis=0 witness=0\n"));
    const uint32_t oneTrial = one.plan.trial;
    s->release();
    CHECK(s->run(rearm(1, trial, 3, 100, 1, 3)).failure == E::RouteFailure::NONE);
    s->release();
    // This fake added the displacement to the actual position, 0: it reports 16, as its own choice.
    const E::RouteRecord& two = s->run(relative(1, trial, 16, 16));
    CHECK(two.failure == E::RouteFailure::NONE && two.commandedKnown && two.commanded == 16 && two.commandedRelative);
    CHECK(has(s->dump(), ("TRIAL_BASE read=1 target=16 known=1 prev=16 prevTrial=" + std::to_string(oneTrial) +
                          " prevRelative=1 ").c_str()));
    s->release();
    // The wrong reviewed start position refuses before any write.
    CHECK(s->run(rearm(1, trial, 3, 100, 1, 3)).failure == E::RouteFailure::NONE);
    s->release();
    first = s->driver.requests.size();
    const E::RouteRecord& wrong = s->run(relative(1, trial, 0, 16));
    CHECK(wrong.failure == E::RouteFailure::PREREQUISITE && std::strcmp(wrong.why, "position") == 0);
    CHECK(s->downloadsFrom(first) == 0);

    // A lost trigger: nothing after it, no rearm may follow, and no stop by itself.
    scenario = "relative-trigger-lost";
    std::unique_ptr<Rig> l(new Rig);
    trial = 0;
    enabled(*l, trial);
    l->driver.drives[0].silentIndex = 0x6040;
    l->driver.drives[0].silentWord = 0x005f;
    first = l->driver.requests.size();
    const E::RouteRecord& lost = l->run(relative(1, trial, 0, 16, 4, 100, "1,2,2000,0,200"));
    CHECK(lost.failure == E::RouteFailure::SERVICE && std::strcmp(lost.why, "uncertain") == 0 && !lost.stopRequested);
    CHECK(l->downloadsFrom(first) == 5 && !l->one.latestControl());
    l->release();
    CHECK(l->start(rearm(1, trial, 3, 100, 1, 3)) != nullptr && l->start(relative(1, trial, 0, 16)) != nullptr);
    l->turns(200);
    CHECK(l->downloadsFrom(first) == 5);
}
// Packet 22 step 4: requestMoveRelative with the host's measured base and a witness of two fresh reads.
void testMoveRelative() {
    scenario = "move-relative-actual";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    d.statusBits = true;
    uint32_t trial = 0;
    enabled(*r, trial);
    MoveSpec actual;
    actual.rel = 1;
    // A second full read takes nine terminals more than the absolute move of the same deadline.
    MoveSpec longer = actual;
    longer.deadline = 12000;
    CHECK(std::strcmp(r->start(move(1, trial, longer)), "capacity") == 0);
    size_t first = r->driver.requests.size();
    const E::RouteRecord& m = r->run(move(1, trial, actual));
    CHECK(m.failure == E::RouteFailure::NONE && m.moveRequested && m.checkPassed && m.firstPresent);
    CHECK(m.witnessBasis == 1 && m.witnessPosition == 0 && !m.commandedKnown);
    const L::MoveContext& c = r->one.moveAction();
    CHECK(c.state == M::ActionState::SUCCEEDED && c.completion == M::ActionCompletion::OBSERVED &&
          c.rearm == M::ActionExecution::ACKNOWLEDGED && c.parameters.target.requested.relative &&
          c.parameters.target.requested.basis == M::RelativeBasis::ACTUAL &&
          c.evidence.relativeBase == L::RelativeBase::ACTUAL && c.parameters.targetNative == 16 &&
          c.parameters.target.endpointNative == 16 && c.parameters.target.referenceUsed &&
          c.parameters.target.retainedReference.source == M::ScaleSource::READBACK);
    size_t at = first;
    expectUploads(*r, at, 1, IDENTITY, 9);
    expectUploads(*r, at, 1, DRIVER_GROUP, 2);
    expectUploads(*r, at, 1, FULL, 9);
    expectUploads(*r, at, 1, FULL, 9);
    const uint8_t writes[5][8] = {{0x23, 0x7a, 0x60, 0, 16, 0, 0, 0},
                                  {0x23, 0x81, 0x60, 0, 1, 0, 0, 0},
                                  {0x23, 0x83, 0x60, 0, 0xe8, 3, 0, 0},
                                  {0x23, 0x84, 0x60, 0, 0xe8, 3, 0, 0},
                                  {0x2b, 0x40, 0x60, 0, 0x5f, 0, 0, 0}};
    for (const auto& bytes : writes)
        CHECK(download(r->driver.requests[at++], 1, bytes));
    const uint8_t rearmWord[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0, 0, 0};
    CHECK(download(r->driver.requests.back(), 1, rearmWord) && r->downloadsFrom(first) == 6);
    CHECK(wordsFrom(*r, first, 1, 0x001f) == 0 && d.position == 16);
    std::string text = r->dump();
    CHECK(has(text, " si=0 rel=1 base=0 obs=0\n") && has(text, " fc=0123 rb=1\n"));
    CHECK(has(text, "TRIAL_FIRST passed=1 blocks=1d ") && has(text, "TRIAL_MOVE own=1 state=2 "));
    CHECK(has(text, "TRIAL_BASE read=0 target=0 known=0 prev=0 prevTrial=0 prevRelative=0 basis=1 witness=0\n"));
    const uint32_t firstMove = m.plan.trial;
    r->release();

    // COMMANDED: the host's reviewed commanded base, which no read shows, is the witness.
    scenario = "move-relative-commanded";
    d.relativeCommanded = true;
    MoveSpec commanded;
    commanded.rel = 2;
    commanded.sp = 16;
    commanded.base = 16;
    commanded.target = 8;
    const E::RouteRecord& n = r->run(move(1, trial, commanded));
    CHECK(n.failure == E::RouteFailure::NONE && n.witnessBasis == 2 && n.witnessPosition == 16);
    CHECK(n.commandedKnown && n.commanded == 16 && n.commandedTrial == firstMove && n.commandedRelative);
    const L::MoveContext& k = r->one.moveAction();
    CHECK(k.state == M::ActionState::SUCCEEDED && k.evidence.relativeBase == L::RelativeBase::COMMANDED &&
          k.parameters.target.requested.basis == M::RelativeBasis::COMMANDED &&
          k.parameters.target.endpointNative == 24 && k.parameters.targetNative == 8 &&
          k.parameters.target.retainedReference.source == M::ScaleSource::ASSUMED && d.position == 24);
    CHECK(has(r->dump(), ("TRIAL_BASE read=0 target=0 known=1 prev=16 prevTrial=" + std::to_string(firstMove) +
                          " prevRelative=1 basis=2 witness=16\n").c_str()));
    r->release();

    // A 6064 that changes between the two reads is no stationary witness: refused before any write.
    scenario = "move-relative-moving";
    d.drift = 1;
    MoveSpec moving;
    moving.rel = 1;
    moving.sp = moving.base = 24;
    first = r->driver.requests.size();
    const E::RouteRecord& x = r->run(move(1, trial, moving));
    CHECK(x.failure == E::RouteFailure::PREREQUISITE && std::strcmp(x.why, "position") == 0 && !x.moveRequested);
    CHECK(x.first.position == 24 && x.check.position == 25 && r->downloadsFrom(first) == 0);
    CHECK(has(r->dump(), "TRIAL_FIRST passed=0 "));
    r->release();
    // Three moves on this node, absolute or relative: a fourth is over the cap.
    CHECK(std::strcmp(r->start(move(1, trial)), "budget") == 0);

    // A RELATIVE experiment after a relative move: the record shows the move's acknowledged 607A.
    scenario = "relative-after-move";
    std::unique_ptr<Rig> s(new Rig);
    s->driver.drives[0].statusBits = true;
    trial = 0;
    enabled(*s, trial);
    const E::RouteRecord& g = s->run(move(1, trial, actual));
    CHECK(g.failure == E::RouteFailure::NONE);
    const uint32_t moveTrial = g.plan.trial;
    s->release();
    const E::RouteRecord& v = s->run(relative(1, trial, 16, 4));
    CHECK(v.failure == E::RouteFailure::NONE && v.commandedKnown && v.commanded == 16 && v.commandedRelative &&
          v.commandedTrial == moveTrial && v.targetReadPresent && v.targetRead == 16);
}
// ----------------------------------------------------------------- packets 12 and 13: settings routes
std::string limitsLine(unsigned node, uint32_t& trial, unsigned code, unsigned attended = 1) {
    return "D" + std::to_string(node) + "," + id(trial) + "," + std::to_string(attended) + "," + std::to_string(code);
}
std::string di3Line(unsigned node, uint32_t& trial, unsigned which, unsigned attended = 1) {
    return "J" + std::to_string(node) + "," + id(trial) + "," + std::to_string(attended) + "," + std::to_string(which);
}
const Address SOFT_LIMITS[] = {{0x2202, 0}, {0x607d, 0}, {0x607d, 1}, {0x607d, 2}};
const Address STOP_STATE[] = {{0x2100, 0}, {0x2101, 0}, {0x2102, 0}, {0x6041, 0}, {0x6061, 0}};
const Address IO_INPUTS[] = {{0x2400, 0}, {0x2400, 1}, {0x2400, 2}, {0x2400, 3}, {0x2400, 4},
                             {0x2400, 5}, {0x2400, 6}, {0x2400, 7}, {0x2400, 8}};
const Address INPUTS_STATE[] = {{0x2100, 0}, {0x2101, 0}, {0x2102, 0}, {0x60fd, 0}};
// A DI register image of documented codes only, as a candidate can carry: DI0..DI2 origin and limits.
void documentedInputs(Drive& d, uint16_t polarity = 0) {
    const uint16_t image[9] = {8, polarity, 1, 2, 3, 0, 0, 0, 0};
    std::memcpy(d.io, image, sizeof image);
}
uint32_t configuration(const Rig& r, unsigned node) {
    return uint32_t(r.services.channel(uint8_t(node - 1))->binding.configurationGeneration);
}
void testParseSettings() {
    scenario = "parse-settings";
    CHECK(unsigned(E::RouteKind::SETTINGS_2202) == 14 && unsigned(E::RouteKind::IO_DI3) == 15);
    CHECK(std::strcmp(E::routeName(E::RouteKind::SETTINGS_2202), "settings-2202") == 0 &&
          std::strcmp(E::routeName(E::RouteKind::IO_DI3), "io-di3") == 0);
    E::RoutePlan p;
    CHECK(E::parseRouteCommand("D2,5,1,1", 8, p) && p.kind == E::RouteKind::SETTINGS_2202 && p.node == 2 &&
          p.attended && p.code == 1);
    CHECK(E::parseRouteCommand("J1,6,1,4", 8, p) && p.kind == E::RouteKind::IO_DI3 && p.code == 4);
    // 2202 codes other than 0 and 1, the EDS default 10 among them, and DI3 cases outside 1..4.
    const char* const bad[] = {"D1,5,1,2", "D1,5,1,10", "D1,5,2,0", "D1,5,1", "D1,5,1,0,1", "D1,5,1,-1",
                               "J1,6,1,0", "J1,6,1,5", "J1,6,2,1", "J1,6,1",   "d1,5,1,0",   "J1,6,1,1,0"};
    for (const char* text : bad) {
        E::RoutePlan untouched;
        CHECK(!E::parseRouteCommand(text, std::strlen(text), untouched) && untouched.kind == E::RouteKind::NONE);
    }
}
// Packet 12 T1/T2: one 2202 code through prepareSoftLimitSettings, its readback, and the session following
// the configuration epoch the write's notice reached. Every value is this fake's.
void testSettings2202() {
    scenario = "settings-2202";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    uint32_t trial = 0;
    CHECK(std::strcmp(r->start(limitsLine(1, trial, 1, 0)), "unattended") == 0);
    const uint32_t before = configuration(*r, 1);
    const E::RouteRecord& s = r->run(limitsLine(1, trial, 1));
    CHECK(s.failure == E::RouteFailure::NONE && s.settingsPrepared && !s.settingsNoop && s.terminalCount == 14);
    CHECK(s.motionTotal == 0 && s.caseCount == 1 && r->route.motionAdmissions() == 0);
    size_t at = 0;
    expectUploads(*r, at, 1, SOFT_LIMITS, 4);
    expectUploads(*r, at, 1, STOP_STATE, 5);
    const uint8_t write[8] = {0x2b, 0x02, 0x22, 0, 1, 0, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, write));
    expectUploads(*r, at, 1, SOFT_LIMITS, 4);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(0) == 1 && d.limitSelector == 1);
    // One notice advanced the epoch once; the owner and the reopened session are at it.
    CHECK(s.configurationBefore == before && s.configurationAfter == before + 1 && s.configurationFollowed);
    CHECK(configuration(*r, 1) == before + 1 && r->one.isOpen() &&
          r->one.binding().configurationGeneration == before + 1 && !r->one.latestControl());
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_PLAN route=settings-2202 node=1 trial=2 attended=1 code=1\n"));
    CHECK(has(text, "TRIAL_SETTINGS prepared=1 noop=0 state=3 outcome=1 changed=1 confirmed=1 effects=1 uncertain=0 "
                    "cfg0=1 cfg1=2 followed=1\n"));
    // 607D:00 as both specimens answered it: two bytes of 0, in the prior read and in the readback.
    CHECK(has(text, "TRIAL_LIMITS which=0 present=1 2202=0000 entries=0 min=-1000 max=1000\n"));
    CHECK(has(text, "TRIAL_LIMITS which=1 present=1 2202=0001 entries=0 min=-1000 max=1000\n"));
    CHECK(has(text, "object=2202:00 dir=1 outcome=0 ack=1"));
    CHECK(s.terminals[1].index == 0x607d && s.terminals[1].size == 2 && s.terminals[11].index == 0x607d &&
          s.terminals[11].subindex == 0 && s.terminals[11].size == 2 && s.terminals[12].size == 4);
    CHECK(has(text, "id=581 ext=0 rtr=0 dlc=8 data=4b7d600000000000 ok=1"));
    r->release();
    // Later routes read at the new epoch through the reopened session.
    CHECK(r->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
    r->release();
    // The same code again is unchanged: nothing is sent and the epoch stays.
    size_t first = r->driver.requests.size();
    const E::RouteRecord& same = r->run(limitsLine(1, trial, 1));
    CHECK(same.failure == E::RouteFailure::NONE && std::strcmp(same.why, "unchanged") == 0 && same.settingsNoop);
    CHECK(same.terminalCount == 9 && r->downloadsFrom(first) == 0 && !same.configurationFollowed &&
          same.configurationAfter == same.configurationBefore && configuration(*r, 1) == before + 1);
    CHECK(has(r->dump(), "TRIAL_SETTINGS prepared=1 noop=1 state=3 outcome=1 changed=0 confirmed=0 effects=0 "));
    r->release();
    // Back to 0, at the epoch after that.
    CHECK(r->run(limitsLine(1, trial, 0)).failure == E::RouteFailure::NONE && d.limitSelector == 0 &&
          configuration(*r, 1) == before + 2);
    r->release();
    // Three per route and node, counted whatever the outcome, and never motion.
    CHECK(std::strcmp(r->start(limitsLine(1, trial, 1)), "budget") == 0 && r->route.motionAdmissions() == 0);

    // The library's own refusals send nothing: the EDS default 10, and an alarm in the state read.
    scenario = "settings-2202-refused";
    Drive& e = r->driver.drives[1];
    e.limitSelector = 10;
    first = r->driver.requests.size();
    const E::RouteRecord& ten = r->run(limitsLine(2, trial, 0));
    CHECK(ten.failure == E::RouteFailure::REFUSED && std::strcmp(ten.why, "settings") == 0 && ten.statusPresent &&
          !ten.settingsPrepared && r->downloadsFrom(first) == 0 && ten.terminalCount == 9);
    CHECK(has(r->dump(), "TRIAL_LIMITS which=0 present=1 2202=000a ") && has(r->dump(), "TRIAL_STATUS code="));
    r->release();
    e.limitSelector = 0;
    e.monitor = uint16_t(e.monitor | L::MONITOR_ALARM);
    const E::RouteRecord& alarm = r->run(limitsLine(2, trial, 1));
    CHECK(alarm.failure == E::RouteFailure::REFUSED && r->downloadsFrom(first) == 0 && configuration(*r, 2) == 1);
    r->release();
    e.monitor = 1;
    // A lost reply to the write: uncertain, the epoch the notice reached is kept but nothing follows it
    // while the route is unresolved, and the write is never sent again.
    scenario = "settings-2202-lost";
    e.silentIndex = 0x2202;
    e.writesOnly = true;
    const E::RouteRecord& lost = r->run(limitsLine(2, trial, 1));
    CHECK(lost.failure == E::RouteFailure::SERVICE && std::strcmp(lost.why, "uncertain") == 0);
    CHECK(lost.settingsEffects && lost.settingsUncertain && lost.configurationAfter == 2 && !lost.groupPresent[1]);
    CHECK(!lost.configurationFollowed && configuration(*r, 2) == 1); // The unresolved route cannot move.
    CHECK(r->downloadsFrom(first) == 1);
    r->dump();
    r->turns(500);
    CHECK(r->downloadsFrom(first) == 1);

    // Both bytes of a two-byte count are kept as read: this fake's 0x0102, never a truncated 2 and never
    // a bound on what is read next.
    scenario = "settings-2202-count";
    std::unique_ptr<Rig> w(new Rig);
    w->driver.drives[0].limitEntries = 0x0102;
    trial = 0;
    const E::RouteRecord& wide = w->run(limitsLine(1, trial, 1));
    CHECK(wide.failure == E::RouteFailure::NONE && wide.terminalCount == 14 && w->driver.drives[0].limitSelector == 1);
    CHECK(wide.limitEntries[0] == 0x0102 && wide.limitEntries[1] == 0x0102);
    text = w->dump();
    CHECK(has(text, "TRIAL_LIMITS which=0 present=1 2202=0000 entries=258 min=-1000 max=1000\n"));
    CHECK(has(text, "TRIAL_LIMITS which=1 present=1 2202=0001 entries=258 min=-1000 max=1000\n"));
    // The declared one-byte form fails the prior read as a wrong width: no state read, no write.
    scenario = "settings-2202-one-byte-count";
    std::unique_ptr<Rig> u(new Rig);
    u->driver.drives[0].countWidth = 1;
    trial = 0;
    const E::RouteRecord& narrow = u->run(limitsLine(1, trial, 1));
    CHECK(narrow.failure == E::RouteFailure::SERVICE && narrow.terminalCount == 2 && !narrow.settingsPrepared);
    CHECK(narrow.terminals[1].index == 0x607d && narrow.terminals[1].outcome == uint8_t(C::SdoOutcome::CLIENT_ABORT) &&
          narrow.terminals[1].abortCode == 0x06070010u && !narrow.groupPresent[0]);
    u->turns(5);
    CHECK(u->downloadsFrom(0) == 0 && u->driver.drives[0].downloads == 0); // Two uploads and the abort.
    const uint8_t abort[8] = {0x80, 0x7d, 0x60, 0x00, 0x10, 0x00, 0x07, 0x06};
    CHECK(download(u->driver.requests.back(), 1, abort) && u->driver.requests.size() == 3);
    u->dump();
}
// Packet 13 P2/P3: one DI3 change through prepareIoSettings, every other field the prior's.
void testIoDi3() {
    scenario = "io-di3";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    documentedInputs(d);
    uint32_t trial = 0;
    CHECK(std::strcmp(r->start(di3Line(1, trial, 1, 0)), "unattended") == 0);
    const E::RouteRecord& one = r->run(di3Line(1, trial, 1));
    CHECK(one.failure == E::RouteFailure::NONE && one.terminalCount == 28 && one.settingsChanged == 1u << 5);
    size_t at = 0;
    expectUploads(*r, at, 1, IO_INPUTS, 9);
    expectUploads(*r, at, 1, STOP_STATE, 5);
    const uint8_t user0[8] = {0x2b, 0x00, 0x24, 5, 7, 0, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, user0));
    expectUploads(*r, at, 1, IO_INPUTS, 9);
    expectUploads(*r, at, 1, INPUTS_STATE, 4);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(0) == 1 && d.io[5] == 7);
    CHECK(d.io[1] == 0 && d.io[2] == 1 && d.io[3] == 2 && d.io[4] == 3 && d.io[6] == 0 && d.io[8] == 0);
    CHECK(one.configurationFollowed && configuration(*r, 1) == 2 && one.inputsPresent);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_PLAN route=io-di3 node=1 trial=2 attended=1 case=1\n"));
    CHECK(has(text, "TRIAL_IO which=0 present=1 entries=8 polarity=0000 di0=0001 di1=0002 di2=0003 di3=0000 "));
    CHECK(has(text, "TRIAL_IO which=1 present=1 entries=8 polarity=0000 di0=0001 di1=0002 di2=0003 di3=0007 "));
    CHECK(has(text, "TRIAL_INPUTS present=1 2101=a580 60fd=00010000\n"));
    r->release();
    // Case 1 again: the prior already holds 7, so it is refused before any write.
    size_t first = r->driver.requests.size();
    const E::RouteRecord& again = r->run(di3Line(1, trial, 1));
    CHECK(again.failure == E::RouteFailure::PREREQUISITE && std::strcmp(again.why, "di3") == 0 &&
          !again.settingsPrepared && r->downloadsFrom(first) == 0);
    r->release();
    CHECK(r->run(di3Line(1, trial, 2)).failure == E::RouteFailure::NONE && d.io[5] == 0 && configuration(*r, 1) == 3);
    r->release();
    CHECK(std::strcmp(r->start(di3Line(1, trial, 3)), "budget") == 0);

    // Polarity on the other node, with an undocumented high bit that the library keeps.
    scenario = "io-di3-polarity";
    Drive& e = r->driver.drives[1];
    documentedInputs(e, 0x0100);
    first = r->driver.requests.size();
    CHECK(!r->start(di3Line(2, trial, 4))); // Bit 3 is clear: refused after the reads, before any write.
    finishRoute(*r);
    CHECK(r->route.record()->failure == E::RouteFailure::PREREQUISITE && std::strcmp(r->route.record()->why, "di3") == 0);
    r->release();
    const E::RouteRecord& set = r->run(di3Line(2, trial, 3));
    CHECK(set.failure == E::RouteFailure::NONE && e.io[1] == 0x0108 && set.settingsChanged == 1u << 1);
    const uint8_t polarity[8] = {0x2b, 0x00, 0x24, 1, 0x08, 0x01, 0, 0};
    CHECK(r->downloadsFrom(first) == 1);
    bool sent = false;
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        sent |= download(r->driver.requests[i], 2, polarity);
    CHECK(sent);
    r->release();
    CHECK(r->run(di3Line(2, trial, 4)).failure == E::RouteFailure::NONE && e.io[1] == 0x0100);
    r->release();
    CHECK(std::strcmp(r->start(di3Line(2, trial, 4)), "budget") == 0);

    // An undocumented function code elsewhere cannot be carried by a candidate: refused, nothing sent.
    scenario = "io-di3-undocumented";
    std::unique_ptr<Rig> u(new Rig);
    documentedInputs(u->driver.drives[0]);
    u->driver.drives[0].io[7] = 0x0105;
    trial = 0;
    const E::RouteRecord& x = u->run(di3Line(1, trial, 1));
    CHECK(x.failure == E::RouteFailure::PREREQUISITE && std::strcmp(x.why, "undocumented") == 0 &&
          u->downloadsFrom(0) == 0 && x.terminalCount == 14);
    u->release();
    // An alarm refuses every candidate in the library.
    documentedInputs(u->driver.drives[0]);
    u->driver.drives[0].monitor = uint16_t(1 | L::MONITOR_ALARM);
    const E::RouteRecord& y = u->run(di3Line(1, trial, 1));
    CHECK(y.failure == E::RouteFailure::REFUSED && y.statusPresent && u->downloadsFrom(0) == 0);

    // Both paths to an assigned, inverted DI3 must refuse before the first download.
    for (unsigned change : {1u, 3u}) {
        std::unique_ptr<Rig> invalid(new Rig);
        Drive& drive = invalid->driver.drives[0];
        documentedInputs(drive, change == 1 ? 8 : 0);
        drive.io[5] = change == 1 ? 0 : 7;
        const E::RouteRecord& blocked = invalid->run(di3Line(1, trial, change));
        CHECK(blocked.failure == E::RouteFailure::REFUSED && !invalid->downloadsFrom(0));
    }
}
// No route exchange starts once its queue and response budget no longer fits before its deadline or the
// route cutoff; the route then ends with nothing in flight. A 000B is a stop word and is exempt.
void testHoldBack() {
    scenario = "hold-back-cycle";
    std::unique_ptr<Rig> r(new Rig);
    M::TimingPolicy timing;
    timing.responseTimeoutUs = 75000;
    const uint64_t exchangeUs = M::serviceBudgetUs(timing.responseTimeoutUs);
    CHECK(r->firmware.owner().setTiming(r->services.channel(0)->binding, timing, r->console.now));
    releasedDrive(r->driver.drives[0]);
    uint32_t trial = 0;
    CHECK(!r->start(quick(1, trial, 3, 5000)));
    untilCycles(*r, 1);
    const uint64_t cutoff = r->route.record()->startedUs + uint64_t(E::ROUTE_CUTOFF_MS) * 1000;
    const size_t sent = r->driver.requests.size();
    // At the next owner turn only half of one exchange budget remains.
    r->console.now = cutoff - exchangeUs / 2 - 1000;
    finishRoute(*r);
    const E::RouteRecord& late = *r->route.record();
    CHECK(late.failure == E::RouteFailure::DEADLINE && std::strcmp(late.why, "cutoff") == 0 && late.cycles == 1);
    CHECK(!late.unsettled && r->driver.requests.size() == sent);
    r->turns(200);
    CHECK(r->driver.requests.size() == sent);
    r->dump();
    r->release();
    // Each read fits the remaining time as the fake server replies promptly.
    scenario = "hold-back-fits";
    CHECK(!r->start(quick(1, trial, 2, 5000)));
    untilCycles(*r, 1);
    r->console.now = r->route.record()->startedUs + uint64_t(E::ROUTE_CUTOFF_MS) * 1000 - exchangeUs - 50000 - 1000;
    finishRoute(*r);
    CHECK(r->route.record()->failure == E::RouteFailure::NONE && r->route.record()->cycles == 2);
    r->release();
    // The stop word still leaves with half an exchange budget remaining. The cycle then holds back.
    scenario = "hold-back-stop-word";
    std::unique_ptr<Rig> q(new Rig);
    CHECK(q->firmware.owner().setTiming(q->services.channel(0)->binding, timing, q->console.now));
    releasedDrive(q->driver.drives[0]);
    trial = 0;
    CHECK(!q->start(quick(1, trial, 2)));
    for (unsigned i = 0; i < 20000 && q->route.active() && q->route.record()->step < 3; ++i)
        q->turn();
    CHECK(q->route.active() && q->route.record()->checkPassed && q->downloadsFrom(0) == 0);
    q->console.now = q->route.record()->startedUs + uint64_t(E::ROUTE_CUTOFF_MS) * 1000 - exchangeUs / 2;
    finishRoute(*q);
    CHECK(q->route.record()->failure == E::RouteFailure::DEADLINE && q->route.record()->cycles == 0);
    CHECK(q->downloadsFrom(0) == 1 && wordsFrom(*q, 0, 1, 0x000b) == 1);
}
// ------------------------------------------------- packet 22 step 6, and the session's two clears
// Requests to one node since `first`, and how many of them were downloads.
unsigned toNode(const Rig& r, size_t first, unsigned node, bool downloads) {
    unsigned count = 0;
    for (size_t i = first; i < r.driver.requests.size(); ++i)
        count += r.driver.requests[i].id == 0x600 + node && (!downloads || r.driver.requests[i].data[0] != 0x40);
    return count;
}
// The move's interval and deadline are this test's: an observed move must fit 128 terminals.
MoveSpec observed(unsigned observer = 2) {
    MoveSpec spec;
    spec.deadline = 6000;
    spec.interval = 2000;
    spec.obs = observer;
    return spec;
}
// Packet 22 step 6: node 2 is read on its own route and session while node 1 moves, and never written.
void testMoveObserver() {
    scenario = "move-observer";
    std::unique_ptr<Rig> r(new Rig);
    r->driver.drives[0].statusBits = true;
    uint32_t trial = 0;
    enabled(*r, trial, 1);
    // Its image cycles count against the record: the move's own default deadline no longer fits.
    MoveSpec wide;
    wide.obs = 2;
    CHECK(std::strcmp(r->start(move(1, trial, wide)), "capacity") == 0);
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& m = r->run(move(1, trial, observed()));
    CHECK(m.failure == E::RouteFailure::NONE && m.moveRequested && m.observerChecked && m.observerPassed);
    CHECK(m.observerCycles >= 2 && !m.observerMoved && !m.observerStopped && m.observerLast.blocks == 0x1c);
    CHECK(toNode(*r, first, 2, true) == 0 && toNode(*r, first, 2, false) == 9 + 7u * m.observerCycles);
    CHECK(toNode(*r, first, 1, true) == 6 && !r->two.latestControl() && !r->two.motionHistoryWritten());
    // The observer's terminals are in the record beside the mover's, each with its node.
    unsigned second = 0;
    for (unsigned i = 0; i < m.terminalCount; ++i)
        second += m.terminals[i].node == 2;
    CHECK(second == 9 + 7u * m.observerCycles && m.terminalCount > second);
    std::string text = r->dump();
    CHECK(has(text, " rel=0 base=0 obs=2\n") && has(text, "TRIAL_OBSERVER node=2 checked=1 passed=1 why=none cycles="));
    CHECK(has(text, " stopped=0 moved=0 pmin=0 pmax=0 vmax=0 ") && has(text, "TRIAL_OBSERVER_CHECK passed=1 blocks=1d "));
    CHECK(has(text, "TRIAL_OBSERVER_LAST passed=1 blocks=1c ") && has(text, "TRIAL_NODES gap="));
    CHECK(has(text, " node=2\n") && has(text, " node=1\n") && has(text, " txc=1\n") && has(text, " txc=0\n"));
    r->release();
    // A node 2 that reports motion is recorded, never judged: the move still ends as it ends.
    scenario = "move-observer-moving";
    r->driver.drives[1].drift = 1;
    MoveSpec next = observed();
    next.sp = 16;
    next.target = 32;
    const E::RouteRecord& d = r->run(move(1, trial, next));
    CHECK(d.failure == E::RouteFailure::NONE && d.observerMoved && d.observerMaximum > d.observerMinimum);
    r->release();
    r->driver.drives[1].drift = 0;
    // An observer EMCY ends only the observing; nothing is sent to node 2 because of it.
    scenario = "move-observer-emcy";
    next.sp = 32;
    next.target = 48;
    const size_t mark = r->driver.requests.size();
    CHECK(!r->start(move(1, trial, next)));
    for (unsigned i = 0; i < 40000 && r->route.active() && r->route.record()->observerCycles < 1; ++i)
        r->turn();
    M::Frame emcy = frame(0x82, 8);
    emcy.data[0] = 0x10;
    emcy.data[1] = 0xff;
    r->driver.push(emcy);
    finishRoute(*r);
    const E::RouteRecord& e = *r->route.record();
    CHECK(e.failure == E::RouteFailure::NONE && e.observerEmcy && e.observerStopped && !e.emcy);
    CHECK(std::strcmp(e.observerWhy, "emcy") == 0 && toNode(*r, mark, 2, true) == 0);
    CHECK(has(r->dump(), " emcy=1 edata=10ff"));
    r->release();
    // Three moves on node 1 used its cap.
    CHECK(std::strcmp(r->start(move(1, trial, observed())), "budget") == 0);

    // The observer must read stationary first; otherwise nothing is written to either node.
    const char* const reasons[] = {"velocity", "running", "alarm"};
    for (unsigned k = 0; k < 3; ++k) {
        scenario = reasons[k];
        std::unique_ptr<Rig> s(new Rig);
        s->driver.drives[0].statusBits = true;
        trial = 0;
        enabled(*s, trial, 1);
        Drive& b = s->driver.drives[1];
        if (k == 0)
            b.velocity = 3;
        else if (k == 1)
            b.monitor = uint16_t(b.monitor | L::MONITOR_RUNNING);
        else
            b.monitor = uint16_t(b.monitor | L::MONITOR_ALARM);
        const size_t before = s->driver.requests.size();
        const E::RouteRecord& x = s->run(move(1, trial, observed()));
        CHECK(x.failure == E::RouteFailure::PREREQUISITE && std::strcmp(x.why, "observer") == 0 &&
              std::strcmp(x.observerWhy, reasons[k]) == 0 && !x.observerPassed && !x.moveRequested);
        CHECK(s->downloadsFrom(before) == 0 && has(s->dump(), "TRIAL_OBSERVER_CHECK passed=0 "));
    }
    // A released observer is admitted as found: released or not is no condition.
    scenario = "move-observer-released";
    std::unique_ptr<Rig> q(new Rig);
    q->driver.drives[0].statusBits = true;
    releasedDrive(q->driver.drives[1]);
    trial = 0;
    enabled(*q, trial, 1);
    CHECK(q->run(move(1, trial, observed())).failure == E::RouteFailure::NONE && q->route.record()->observerPassed);
    // An abort while the observer's check request is on its way: the record ends at once, and its
    // release waits until that request's own terminal (here a response timeout) has settled.
    scenario = "move-observer-abort";
    std::unique_ptr<Rig> a(new Rig);
    a->driver.drives[0].statusBits = true;
    a->driver.drives[1].lateIndex = 0x2100; // Node 2's 2100 reply is held: its request times out.
    trial = 0;
    enabled(*a, trial, 1);
    CHECK(!a->start(move(1, trial, observed())));
    for (unsigned i = 0; i < 20000 && !a->driver.drives[1].lateHeld; ++i)
        a->turn();
    CHECK(a->driver.drives[1].lateHeld && a->route.active());
    CHECK(!a->route.abort(a->console.now));
    finishRoute(*a);
    CHECK(a->route.record()->failure == E::RouteFailure::ABORTED && a->route.record()->unsettled);
    CHECK(!a->route.release()); // Its request has not settled.
    a->turns(400);              // Past the 250 ms response budget.
    CHECK(a->route.release());
    // 6060 and the enable's three words. Node 2 is never written: its one non-upload frame is the
    // timed-out observer read's cleanup abort 0x05040000 (prompt 55), and the owner's marker read of
    // 1000:00 then reopens its route.
    CHECK(toNode(*a, 0, 1, true) == 4 && toNode(*a, 0, 2, true) == 1);
    unsigned aborts = 0, markers = 0;
    for (const M::Frame& f : a->driver.requests) {
        aborts += timeoutAbort(f, 2, 0x2100);
        markers += upload(f, 2, 0x1000);
    }
    CHECK(aborts == 1 && markers == 1 && a->firmware.owner().stats().markers == 1);
    // The observer is the other node only.
    E::RoutePlan p;
    MoveSpec self = observed(1);
    const std::string line = move(1, trial, self);
    CHECK(!E::parseRouteCommand(line.data(), line.size(), p));
    MoveSpec none = observed(3);
    const std::string three = move(1, trial, none);
    CHECK(E::parseRouteCommand(three.data(), three.size(), p) && p.observer == 3);
    CHECK(a->firmware.nodes().slotFor(p.observer) < 0);
}
// The session's counter zero: 2302 0, 1, 0, then cycles until 6064 reads 0; motion class.
void testCounterZero() {
    scenario = "counter-zero";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    uint32_t trial = 0;
    CHECK(std::strcmp(r->start("Z1," + id(trial) + ",0,3000,500"), "unattended") == 0);
    CHECK(std::strcmp(r->start("Z1," + id(trial) + ",1,5000,100"), "capacity") == 0);
    CHECK(r->run("M1," + id(trial) + ",1,1,200").failure == E::RouteFailure::NONE);
    r->release();
    d.position = 1187;
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& z = r->run("Z1," + id(trial) + ",1,3000,500");
    if (z.failure != E::RouteFailure::NONE)
        std::fprintf(stderr, "%s", r->dump().c_str());
    CHECK(z.failure == E::RouteFailure::NONE && z.clearRequested && z.motionTotal == 2 && z.caseCount == 1);
    CHECK(d.position == 0 && toNode(*r, first, 1, true) == 3);
    size_t at = first;
    expectUploads(*r, at, 1, IMAGE, 7);
    const uint8_t zero[8] = {0x2b, 0x02, 0x23, 0, 0, 0, 0, 0}, one[8] = {0x2b, 0x02, 0x23, 0, 1, 0, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, zero) && download(r->driver.requests[at++], 1, one) &&
          download(r->driver.requests[at++], 1, zero));
    const L::ActionContext& c = r->one.clearAction();
    CHECK(c.state == M::ActionState::SUCCEEDED && c.coordinatesInvalidated && c.baseline.present &&
          c.baseline.startPosition == 1187 && !r->one.clearBlocked());
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_PLAN route=counter-zero node=1 trial=") && has(text, " deadline=3000 interval=500\n"));
    CHECK(has(text, "TRIAL_CLEAR own=1 ") && has(text, " coords=1 ") && has(text, "TRIAL_BASELINE present=1 6064=1187 "));
    CHECK(has(text, "TRIAL_CLEAR_STEP slot=1 present=1 object=2302:00 value=0001 outcome=0 ack=1 "));
    r->release();
    // The session moved to the counter's configuration epoch itself: later reads go there.
    CHECK(r->one.binding().configurationGeneration == 2);
    CHECK(r->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
    r->release();
    // Refused by the library while 606C is nonzero; nothing is written.
    d.velocity = 4;
    const size_t mark = r->driver.requests.size();
    const E::RouteRecord& x = r->run("Z1," + id(trial) + ",1,3000,500");
    CHECK(x.failure == E::RouteFailure::REFUSED && std::strcmp(x.why, "clear") == 0 && x.statusPresent);
    CHECK(toNode(*r, mark, 1, true) == 0);
}
// The session's alarm clear: 2301 1, 0, then cycles until 2100 reports the alarm clear, then ERRORS.
void testClearAlarm() {
    scenario = "clear-alarm";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    d.mode = 1;
    uint32_t trial = 0;
    // As for an enable, the session's ordinary writes need service qualification: an earlier route's
    // bounded reply gives it, and without one the clear is refused before anything is sent.
    CHECK(std::strcmp(r->start("C1," + id(trial) + ",1,3000,500,1"), "eligibility") == 0);
    CHECK(r->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
    r->release();
    // No alarm reported: refused before the library is asked, nothing written.
    const E::RouteRecord& none = r->run("C1," + id(trial) + ",1,3000,500,1");
    CHECK(none.failure == E::RouteFailure::PREREQUISITE && std::strcmp(none.why, "no-alarm") == 0 &&
          r->downloadsFrom(0) == 0 && !none.clearRequested);
    r->release();
    d.monitor = uint16_t(1 | L::MONITOR_ALARM);
    d.errorCode = 0xff05;
    d.errorRegister = 0x01;
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& c = r->run("C1," + id(trial) + ",1,3000,500,1");
    if (c.failure != E::RouteFailure::NONE)
        std::fprintf(stderr, "%s", r->dump().c_str());
    CHECK(c.failure == E::RouteFailure::NONE && c.clearRequested && c.checkPassed && c.motionTotal == 2);
    CHECK(!(d.monitor & L::MONITOR_ALARM) && toNode(*r, first, 1, true) == 2);
    const L::ActionContext& a = r->one.clearAction();
    CHECK(a.state == M::ActionState::SUCCEEDED && a.incident.present && a.incident.errorCode == 0xff05);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_INCIDENT present=1 1001=01 603f=ff05 count=0 2100=0009 "));
    CHECK(has(text, "TRIAL_CLEAR_STEP slot=0 present=1 object=2301:00 value=0001 ") &&
          has(text, "TRIAL_CLEAR_STEP slot=1 present=1 object=2301:00 value=0000 "));
    CHECK(has(text, "TRIAL_BASELINE present=0 "));
    r->release();
    // Mode 3, as node 1 read it after FF05 on 2026-11-13 (trials 5203, 5210, 5323): 2100=001D, the latched
    // release, 6041=C018, with 606C 0. The route's read takes FEEDBACK, so the library admits it. Method 1
    // writes 2301 1, then 0; method 2 writes 6040 0x0080, then 0x0000; neither writes anything else. This
    // fake then reports what trial 5323 read after its 2301 clear, 2100=0001 and 6041=8010, which completes
    // the attempt under either method; no controlword reset has run on a specimen.
    scenario = "clear-alarm-mode3";
    const Address alarmRead[] = {{0x1001, 0}, {0x603f, 0}, {0x1003, 0}, {0x2100, 0}, {0x2101, 0},
                                 {0x2102, 0}, {0x6041, 0}, {0x6061, 0}, {0x6064, 0}, {0x606c, 0}};
    const uint8_t one[8] = {0x2b, 0x01, 0x23, 0, 1, 0, 0, 0}, zero[8] = {0x2b, 0x01, 0x23, 0, 0, 0, 0, 0};
    const uint8_t reset[8] = {0x2b, 0x40, 0x60, 0, 0x80, 0, 0, 0}, word0[8] = {0x2b, 0x40, 0x60, 0, 0, 0, 0, 0};
    for (unsigned method = 1; method <= 2; ++method)
        for (unsigned spinning = 0; spinning < 2; ++spinning) {
            std::unique_ptr<Rig> m(new Rig);
            Drive& t = m->driver.drives[0];
            t.mode = 3;
            t.monitor = 0x001d;
            t.status = 0xc018;
            t.errorCode = 0xff05;
            t.errorRegister = 0x81;
            t.position = 5497761;
            t.velocity = spinning ? 4 : 0;
            t.resetBit7 = method == 2;
            t.monitorAfterReset = 0x0001;
            t.statusAfterReset = 0x8010;
            trial = 0;
            CHECK(m->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
            m->release();
            size_t at = m->driver.requests.size();
            const E::RouteRecord& x = m->run("C1," + id(trial) + ",1,3000,500," + std::to_string(method));
            expectUploads(*m, at, 1, alarmRead, unsigned(sizeof alarmRead / sizeof alarmRead[0]));
            std::string text = m->dump();
            CHECK(has(text, "TRIAL_CHECK passed=1 blocks=1d 1001=81 603f=ff05 2100=001d 6041=c018 "));
            CHECK(has(text, method == 1 ? " interval=500 method=1\n" : " interval=500 method=2\n"));
            if (spinning) {
                // 606C nonzero beside running is not the latched release: the library refuses, nothing is sent.
                CHECK(x.failure == E::RouteFailure::REFUSED && std::strcmp(x.why, "clear") == 0 && x.statusPresent &&
                      !x.clearRequested);
                CHECK(m->downloadsFrom(at) == 0 && t.monitor == 0x001d);
                continue;
            }
            if (x.failure != E::RouteFailure::NONE)
                std::fprintf(stderr, "%s", text.c_str());
            CHECK(x.failure == E::RouteFailure::NONE && x.clearRequested && x.checkPassed && x.motionTotal == 1);
            if (method == 1)
                CHECK(download(m->driver.requests[at++], 1, one) && download(m->driver.requests[at++], 1, zero));
            else
                CHECK(download(m->driver.requests[at++], 1, reset) && download(m->driver.requests[at++], 1, word0));
            CHECK(m->downloadsFrom(at) == 0 && t.monitor == 0x0001 && t.status == 0x8010 && t.mode == 3);
            const L::ActionContext& a = m->one.clearAction();
            CHECK(a.state == M::ActionState::SUCCEEDED && a.incident.modeRaw == 3 && a.incident.monitor == 0x001d &&
                  a.incident.statusword == 0xc018 && a.monitorObservation.monitor == 0x0001 &&
                  a.statusObservation.statusword == 0x8010 && !m->one.clearBlocked());
            CHECK(a.clearMethod == (method == 1 ? L::AlarmClearMethod::OBJECT_2301 : L::AlarmClearMethod::CONTROLWORD_BIT7));
            CHECK(has(text, "TRIAL_INCIDENT present=1 1001=81 603f=ff05 count=0 2100=001d "));
            CHECK(has(text, method == 1 ? " blocked=0 method=0\n" : " blocked=0 method=1\n"));
            if (method == 1)
                CHECK(has(text, "TRIAL_CLEAR_STEP slot=0 present=1 object=2301:00 value=0001 ") &&
                      has(text, "TRIAL_CLEAR_STEP slot=1 present=1 object=2301:00 value=0000 "));
            else
                CHECK(has(text, "TRIAL_CLEAR_STEP slot=0 present=1 object=6040:00 value=0080 ") &&
                      has(text, "TRIAL_CLEAR_STEP slot=1 present=1 object=6040:00 value=0000 "));
        }
    // An EMCY during the clear withdraws it with DRIVE_FAULT; nothing more is written.
    scenario = "clear-alarm-emcy";
    std::unique_ptr<Rig> e(new Rig);
    Drive& f = e->driver.drives[0];
    f.mode = 1;
    f.monitor = uint16_t(1 | L::MONITOR_ALARM);
    f.errorCode = 0xff05;
    f.silentIndex = 0x2301; // The 1 is never answered, so the EMCY arrives while it is in flight.
    f.writesOnly = true;
    trial = 0;
    CHECK(e->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
    e->release();
    const size_t sent = e->driver.requests.size();
    CHECK(!e->start("C1," + id(trial) + ",1,3000,500,1"));
    for (unsigned i = 0; i < 40000 && e->downloadsFrom(sent) < 1; ++i)
        e->turn();
    M::Frame emcy = frame(0x81, 8);
    emcy.data[0] = 0x10;
    emcy.data[1] = 0xff;
    e->driver.push(emcy);
    finishRoute(*e);
    CHECK(e->route.record()->failure == E::RouteFailure::OBSERVATION && e->route.record()->emcy);
    CHECK(e->one.clearAction().outcome == M::ActionOutcome::DRIVE_FAULT && e->downloadsFrom(sent) == 1);
    e->turns(500);
    CHECK(e->downloadsFrom(sent) == 1);
}
// A full set of records for the parser's grammar check in s2_evidence_test.py: every route, the
// rearm and the move on node 2 after the lost reply ended node 1's evidence, a second move on node
// 2 whose copied traffic overflowed, and a history read with two entries on a fake of its own.
// ------------------------------------------------------------------- prompts 35 and 36
// The host's VELOCITY line. Every evidence value here is this fake's, never a measurement.
// The defaults fit the record with the route's enable report window (S17): identity, full read, three
// parameters, three words with a cycle each, six window cycles, four joint running/stop cycles
// and three stop terminals: 118 of ROUTE_TERMINALS.
struct VelocitySpec {
    unsigned attended = 1, rpm = 6, up = 200, down = 200;
    unsigned long duration = 12000, interval = 5000, deadline = 15500;
    unsigned kind = 1;
    unsigned long record = 351;
    unsigned layout = 2;
    unsigned long dt = DEVICE_TYPE, hw = HARDWARE, sw = SOFTWARE, vid = VENDOR, pc = PRODUCT, rev = REVISION;
    unsigned long mc = MODEL, fc = FIRMWARE;
    unsigned probe = 0;   // Protocol 9: prompt 59's range probe, the field after the identity.
    unsigned reverse = 0; // Protocol 12: prompt 59's reverse probe.
    unsigned long stopInterval = 0; // Protocol 21 (S19): the own stop's interval at or after due, the last field.
};
std::string velocityLine(unsigned node, uint32_t& trial, const VelocitySpec& v = VelocitySpec()) {
    char text[300];
    std::snprintf(text, sizeof text, "V%u,%s,%u,%u,%u,%u,%lu,%lu,%lu,%u,%lu,%u,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%u,%u,%lu",
                  node, id(trial).c_str(), v.attended, v.rpm, v.up, v.down, v.duration, v.interval, v.deadline, v.kind,
                  v.record, v.layout, v.dt, v.hw, v.sw, v.vid, v.pc, v.rev, v.mc, v.fc, v.probe, v.reverse,
                  v.stopInterval);
    return text;
}
std::string modeThreeLine(unsigned node, uint32_t& trial, unsigned cycles = 2, unsigned interval = 200,
                          unsigned attended = 1) {
    return "N" + std::to_string(node) + "," + id(trial) + "," + std::to_string(attended) + "," +
           std::to_string(cycles) + "," + std::to_string(interval);
}
std::string homeLine(unsigned node, uint32_t& trial, unsigned method = 24, unsigned attended = 1) {
    return "O" + std::to_string(node) + "," + id(trial) + "," + std::to_string(attended) + "," +
           std::to_string(method) + ",60,6,200,0";
}
// This fake released and stationary in mode 3, as a quick stop and MODE_THREE leave it below.
void releasedModeThree(Drive& d) {
    releasedDrive(d);
    d.mode = 3;
    d.spins = true;
}
// Every download from `first` to `node`, in order.
std::vector<M::Frame> downloads(const Rig& r, size_t first, unsigned node) {
    std::vector<M::Frame> out;
    for (size_t i = first; i < r.driver.requests.size(); ++i) {
        const M::Frame& f = r.driver.requests[i];
        if (f.id == 0x600 + node && f.data[0] != 0x40 && f.data[0] != 0x80)
            out.push_back(f);
    }
    return out;
}
bool frameIs(const M::Frame& f, const uint8_t (&bytes)[8]) { return !std::memcmp(f.data, bytes, 8); }
// The record's copied terminal of one operation's download of an object.
const E::RouteTerminal* terminalOf(const E::RouteRecord& r, uint16_t index, uint32_t operation) {
    for (unsigned i = 0; i < r.terminalCount; ++i) {
        const E::RouteTerminal& t = r.terminals[i];
        if (t.index == index && t.direction == uint8_t(C::SdoDirection::DOWNLOAD) && t.operation == operation)
            return &t;
    }
    return nullptr;
}
// A read route first: its checked SDO replies give the ordinary service qualification that an
// enable, a move or a velocity needs on this fake, as on the fixture.
void qualified(Rig& r, uint32_t& trial, unsigned node = 1) {
    CHECK(r.run("A" + std::to_string(node) + "," + id(trial)).failure == E::RouteFailure::NONE);
    r.release();
    r.heartbeat(node);
}
void testParseVelocityHome() {
    scenario = "parse-velocity-home";
    // Appended after CLEAR_ALARM: every earlier route keeps the number its records were printed with.
    CHECK(unsigned(E::RouteKind::CLEAR_ALARM) == 17 && unsigned(E::RouteKind::MODE_THREE) == 18 &&
          unsigned(E::RouteKind::VELOCITY) == 19 && unsigned(E::RouteKind::HOME) == 20);
    CHECK(std::strcmp(E::routeName(E::RouteKind::MODE_THREE), "mode3") == 0 &&
          std::strcmp(E::routeName(E::RouteKind::VELOCITY), "velocity") == 0 &&
          std::strcmp(E::routeName(E::RouteKind::HOME), "home") == 0);
    E::RoutePlan p;
    const std::string mode = "N2,6,1,3,250";
    CHECK(E::parseRouteCommand(mode.data(), mode.size(), p) && p.kind == E::RouteKind::MODE_THREE && p.node == 2 &&
          p.attended && p.cycles == 3 && p.intervalMs == 250);
    uint32_t trial = 6;
    const std::string velocity = velocityLine(1, trial);
    CHECK(E::parseRouteCommand(velocity.data(), velocity.size(), p) && p.kind == E::RouteKind::VELOCITY);
    CHECK(p.trial == 7 && p.rpm == 6 && p.rampUpMs == 200 && p.rampDownMs == 200 && p.durationMs == 12000 &&
          p.intervalMs == 5000 && p.deadlineMs == 15500 && p.stopKind == 1 && p.record == 351 && p.layout == 2 &&
          p.firmware.deviceType == DEVICE_TYPE && p.firmware.firmwareCode == FIRMWARE);
    const std::string home = "O1,8,1,29,3000,1,2000,-1000000";
    CHECK(E::parseRouteCommand(home.data(), home.size(), p) && p.kind == E::RouteKind::HOME && p.method == 29 &&
          p.searchRpm == 3000 && p.creepRpm == 1 && p.homeRampMs == 2000 && p.offset == -1000000);
    for (unsigned method : {17u, 18u, 24u}) {
        uint32_t t = 1;
        const std::string line = homeLine(1, t, method);
        CHECK(E::parseRouteCommand(line.data(), line.size(), p) && p.method == method);
    }
    std::vector<std::string> bad = {"N1,6,1,0,250", "N1,6,1,11,250", "N1,6,1,3,99", "N1,6,2,3,250", "N1,6,1,3",
                                    "O1,8,1,16,60,6,200,0", "O1,8,1,19,60,6,200,0", "O1,8,1,30,60,6,200,0",
                                    "O1,8,1,24,0,6,200,0", "O1,8,1,24,60,0,200,0", "O1,8,1,24,3001,6,200,0",
                                    "O1,8,1,24,60,6,0,0", "O1,8,1,24,60,6,2001,0", "O1,8,1,24,60,6,200,1000001",
                                    "O1,8,1,24,60,6,200", "O1,8,2,24,60,6,200,0", "o1,8,1,24,60,6,200,0"};
    // Velocity: rate, ramps, duration below its deadline, stop kind, record, layout (not ZH57), flags.
    const VelocitySpec v;
    VelocitySpec w = v;
    w.rpm = 0;
    bad.push_back(velocityLine(1, trial, w));
    w = v;
    w.rpm = 3001;
    bad.push_back(velocityLine(1, trial, w));
    w = v;
    w.up = 0;
    bad.push_back(velocityLine(1, trial, w));
    w = v;
    w.down = 2001;
    bad.push_back(velocityLine(1, trial, w));
    w = v;
    w.duration = 18000; // Not below its deadline.
    bad.push_back(velocityLine(1, trial, w));
    w = v;
    w.interval = 19;
    bad.push_back(velocityLine(1, trial, w));
    w = v;
    w.deadline = 55001;
    bad.push_back(velocityLine(1, trial, w));
    w = v;
    w.kind = 0; // A velocity always names its own stop.
    bad.push_back(velocityLine(1, trial, w));
    w = v;
    w.kind = 3;
    bad.push_back(velocityLine(1, trial, w));
    w = v;
    w.record = 0;
    bad.push_back(velocityLine(1, trial, w));
    for (unsigned layout : {0u, 3u, 5u}) {
        w = v;
        w.layout = layout;
        bad.push_back(velocityLine(1, trial, w));
    }
    // The protocol 6 line, with the host's start and stop flags after the layout: no field states either now.
    {
        const std::string current = velocityLine(1, trial, v);
        size_t at = 0;
        for (unsigned comma = 0; comma < 12; ++comma)
            at = current.find(',', at) + 1;
        bad.push_back(current.substr(0, at) + "1,1," + current.substr(at));
    }
    w = v;
    w.hw = 65536;
    bad.push_back(velocityLine(1, trial, w));
    w = v;
    w.attended = 2;
    bad.push_back(velocityLine(1, trial, w));
    bad.push_back(velocityLine(1, trial, v) + ",0,0"); // One field beyond the optional guard experiment.
    // Protocol 21 (S19): the own stop's interval is 0 or 10..10000 ms, and a QUICK_STOP's time between due
    // and deadline must exceed the interval it stops at (the run's own for 0), or it gets one check at most.
    w = v;
    w.stopInterval = 9;
    bad.push_back(velocityLine(1, trial, w));
    w = v;
    w.stopInterval = 10001;
    bad.push_back(velocityLine(1, trial, w));
    w = v;
    w.kind = 2; // 3500 ms after due, below the run's 5000 ms interval.
    bad.push_back(velocityLine(1, trial, w));
    w.deadline = 17000; // Exactly the interval after due.
    bad.push_back(velocityLine(1, trial, w));
    w.stopInterval = 5000;
    bad.push_back(velocityLine(1, trial, w));
    {
        // A protocol 20 line, without the field, is one field short.
        const std::string current = velocityLine(1, trial, v);
        bad.push_back(current.substr(0, current.rfind(',')));
    }
    for (const std::string& text : bad) {
        E::RoutePlan untouched;
        if (E::parseRouteCommand(text.data(), text.size(), untouched))
            std::fprintf(stderr, "accepted: %s\n", text.c_str());
        CHECK(!E::parseRouteCommand(text.data(), text.size(), untouched));
        CHECK(untouched.kind == E::RouteKind::NONE && untouched.trial == 0);
    }
    // Each layout the library admits parses; a plan built in code is judged the same way.
    for (unsigned layout : {1u, 2u, 4u}) {
        w = v;
        w.layout = layout;
        const std::string line = velocityLine(1, trial, w);
        CHECK(E::parseRouteCommand(line.data(), line.size(), p) && p.layout == layout);
    }
    E::RoutePlan built = p;
    CHECK(E::routePlanValid(built));
    built.layout = 3;
    CHECK(!E::routePlanValid(built));
    built = p;
    built.durationMs = built.deadlineMs;
    CHECK(!E::routePlanValid(built));
    // A stop interval: HALT at its least, and QUICK_STOP with two of them between due and deadline.
    w = v;
    w.stopInterval = 10;
    std::string si = velocityLine(1, trial, w);
    CHECK(E::parseRouteCommand(si.data(), si.size(), p) && p.stopIntervalMs == 10 && p.stopKind == 1);
    w = v;
    w.kind = 2;
    w.deadline = 17000;
    w.stopInterval = 2400;
    si = velocityLine(1, trial, w);
    CHECK(E::parseRouteCommand(si.data(), si.size(), p) && p.stopIntervalMs == 2400 && p.stopKind == 2);
    built = p;
    built.stopIntervalMs = 0; // Back to the run's 5000 ms: 5000 after due is not enough.
    CHECK(!E::routePlanValid(built));
    built.deadlineMs = 17001;
    CHECK(E::routePlanValid(built));
    built.stopIntervalMs = 5;
    CHECK(!E::routePlanValid(built));
    E::RoutePlan homePlan;
    CHECK(E::parseRouteCommand(home.data(), home.size(), homePlan));
    homePlan.method = 20;
    CHECK(!E::routePlanValid(homePlan));
    // The longest velocity line, integrity field included, fits ROUTE_LINE.
    VelocitySpec longest;
    longest.rpm = 3000;
    longest.up = longest.down = 2000;
    longest.deadline = 55000;
    longest.duration = 44999; // A QUICK_STOP's time after due exceeds its stop interval (S19).
    longest.interval = 5000;
    longest.stopInterval = 10000;
    longest.kind = 2;
    longest.record = longest.dt = longest.vid = longest.pc = longest.rev = 4294967295ul;
    longest.hw = longest.sw = longest.mc = longest.fc = 65535;
    uint32_t big = 4294967294u;
    const std::string line = velocityLine(2, big, longest);
    CHECK(line.size() + 10 <= E::ROUTE_LINE && E::parseRouteCommand(line.data(), line.size(), p) &&
          p.stopIntervalMs == 10000);
    // With VELOCITY_CHANGE's two fields or a travel suffix the line still fits.
    std::string change = line + ",3000,19999";
    change[0] = 'v';
    CHECK(change.size() + 10 <= E::ROUTE_LINE && line.size() + 26 + 10 <= E::ROUTE_LINE);
}
// Exercise the signed firmware grammar and the normal owner with a record supplied only by the fake board.
// The production assembly has no qualified relation between 6064 and command coordinates.
std::string runTravel(Rig& r, unsigned which, E::TravelQualification& q,
                      void (*invalidate)(E::TravelQualification&) = nullptr) {
    uint32_t trial = 700;
    Drive& d = r.driver.drives[0];
    r.primeMotionLimits = false;
    d.statusBits = true;
    const uint16_t configured[] = {16, 0, 1, 2, 3, 0, 0, 0, 0};
    std::memcpy(d.io, configured, sizeof configured);
    d.releaseWords = d.releasePattern = true;
    if (which <= 3)
        enabled(r, trial);
    else {
        releasedModeThree(d);
        qualified(r, trial);
    }
    MoveSpec m;
    m.interval = 500;
    m.deadline = 2000;
    m.stop = "2,8,1000,1000,500";
    VelocitySpec v;
    v.rpm = 3;
    v.interval = 2500;
    v.duration = 2900;
    v.deadline = 4500;
    const char* const windows[] = {"", "1,-16,16", "2,-4,4", "3,10,20", "4,-16,0", "5,-16,16"};
    std::string line = (which <= 3 ? move(1, trial, m) : velocityLine(1, trial, v)) + "," + windows[which];
    const size_t first = r.driver.requests.size();
    const char* absent = r.start(line);
    CHECK(absent && std::strcmp(absent, "travel-qualification") == 0 && r.driver.requests.size() == first);
    q.record = 77;
    q.target.channel = *r.services.channel(0);
    q.target.nodeGeneration = r.services.node(0)->route.generation;
    q.firmware.deviceType = DEVICE_TYPE;
    q.firmware.hardwareVersion = HARDWARE;
    q.firmware.softwareVersion = SOFTWARE;
    q.firmware.vendorId = VENDOR;
    q.firmware.productCode = PRODUCT;
    q.firmware.revision = REVISION;
    q.firmware.modelCode = MODEL;
    q.firmware.firmwareCode = FIRMWARE;
    q.commandStepsPerTurn = M::UnitScale(1000, 1, M::ScaleSource::QUALIFIED);
    q.subdivision = d.subdivision;
    q.qualifiedUs = r.console.now;
    q.expiresUs = r.console.now + 15000000;
    q.responseUs = 10000;
    if (invalidate)
        invalidate(q);
    CHECK(r.route.setTravelQualification(&q));
    const char* rejected = r.start(line);
    if (rejected) std::fprintf(stderr, "B4 case %u: %s\n", which, rejected);
    CHECK(!rejected && !r.route.setTravelQualification(nullptr));
    for (unsigned i = 0; i < 10000 && r.route.active(); ++i) {
        if (which == 5 && d.velocity > 0)
            d.position = 17;
        r.turn();
    }
    const E::RouteRecord& record = *r.route.record();
    if (invalidate) {
        CHECK(record.terminal && record.failure == E::RouteFailure::PREREQUISITE &&
              !std::strcmp(record.why, "travel-qualification") && !r.downloadsFrom(first));
        return line;
    }
    if (record.failure != E::RouteFailure::NONE)
        std::fprintf(stderr, "B4 case %u %s: %s\n", which, record.why, record.statusMessage);
    CHECK(record.terminal && record.failure == E::RouteFailure::NONE && record.travelRecord == q.record);
    if (which == 2 || which == 4) {
        CHECK(!std::strcmp(record.why, "travel-refused") && !r.downloadsFrom(first));
        CHECK(!record.moveRequested && !record.velocityRequested && r.driver.requests.size() > first);
    } else if (which == 5) {
        CHECK(wordsFrom(r, first, 1, 0x000f) == 1 && r.one.velocityAction().firstFailure == M::ActionOutcome::HOST_TRAVEL_LIMIT);
        CHECK(!r.one.velocityNeedsStop() && r.one.velocityAction().stopOutcome == M::ActionOutcome::OBSERVED);
    } else {
        CHECK(wordsFrom(r, first, 1, 0x001f) == 1 && d.position == m.target && record.stopRequested);
    }
    return line;
}
void testTravelRoutes() {
    scenario = "B4 qualified host travel";
    for (unsigned which = 1; which <= 5; ++which) {
        E::TravelQualification qualification;
        std::unique_ptr<Rig> rig(new Rig);
        runTravel(*rig, which, qualification);
    }
    void (*const invalid[])(E::TravelQualification&) = {
        [](E::TravelQualification& q) { ++q.firmware.firmwareCode; },
        [](E::TravelQualification& q) { ++q.subdivision; },
        [](E::TravelQualification& q) { q.expiresUs = q.qualifiedUs + 250000; },
        [](E::TravelQualification& q) { q.commandStepsPerTurn = M::UnitScale(32, 1, M::ScaleSource::QUALIFIED); }};
    for (auto invalidate : invalid) {
        E::TravelQualification qualification;
        std::unique_ptr<Rig> rig(new Rig);
        runTravel(*rig, 3, qualification, invalidate);
    }
}
// MODE_THREE: two released, stationary reads, then the typed mode select (one 6060=3 and its cycles until
// 6061 reads 3); refused before the write otherwise.
void testModeThree() {
    scenario = "mode3";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    releasedDrive(d);
    uint32_t trial = 0;
    CHECK(std::strcmp(r->start(modeThreeLine(1, trial, 2, 200, 0)), "unattended") == 0);
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& m = r->run(modeThreeLine(1, trial, 2, 200));
    // The mode select settles on its first cycle, which reads 6061=3.
    CHECK(m.failure == E::RouteFailure::NONE && m.checkPassed && m.firstPresent && m.modeRequested && m.cycles == 1);
    CHECK(m.motionTotal == 1 && m.caseCount == 1 && d.mode == 3);
    size_t at = first;
    expectUploads(*r, at, 1, IDENTITY, 9); // Prompt 57: the mode select compares the identity.
    expectUploads(*r, at, 1, FULL, 9);
    expectUploads(*r, at, 1, FULL, 9);
    const uint8_t three[8] = {0x2f, 0x60, 0x60, 0, 3, 0, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, three));
    expectUploads(*r, at, 1, IMAGE, 7);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(first) == 1 && m.terminalCount == 9 + 9 + 9 + 1 + 7);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL id=2 node=1 route=mode3 failure=0 why=none "));
    CHECK(has(text, "TRIAL_PLAN route=mode3 node=1 trial=2 attended=1 cycles=2 interval=200\n"));
    CHECK(has(text, "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0011 6041=8050 6061=01 "));
    CHECK(has(text, "TRIAL_MODE own=1 start=1 requested=3 from=1 state=2 outcome=1 exec=1 completion=1 "));
    CHECK(has(text, " s0=8050 m0=0011 p0=0 s1=8050 m1=0011 mode=3 p1=0 v1=0\n"));
    CHECK(has(text, "TRIAL_CONTROL prior=0 pword=0000 "));
    r->release();
    // A second MODE_THREE in mode 3 is refused by the route's check, before any write.
    const size_t again = r->driver.requests.size();
    const E::RouteRecord& x = r->run(modeThreeLine(1, trial));
    CHECK(x.failure == E::RouteFailure::PREREQUISITE && std::strcmp(x.why, "mode") == 0 && r->downloadsFrom(again) == 0);
    r->release();
    // No per-boot history since prompt 57: in the same boot MODE_ONE takes the released mode 3 drive back to
    // mode 1, and MODE_THREE to 3 again, each from its own fresh reads, one 6060 each.
    const size_t back = r->driver.requests.size();
    const E::RouteRecord& one = r->run("M1," + id(trial) + ",1,1,200");
    CHECK(one.failure == E::RouteFailure::NONE && one.modeRequested && d.mode == 1 && r->downloadsFrom(back) == 1);
    CHECK(r->one.clearAction().modeSelect.start == L::ModeSelectStart::NOT_ENABLED);
    r->release();
    const E::RouteRecord& thrice = r->run(modeThreeLine(1, trial));
    CHECK(thrice.failure == E::RouteFailure::NONE && d.mode == 3 && r->downloadsFrom(back) == 2);

    // Each prerequisite refuses before the write, with nothing sent.
    struct Case {
        const char* why;
        void (*apply)(Drive&);
    };
    const Case cases[] = {
        {"unreleased", [](Drive& f) { f.monitor = 0x0001; f.status = 0x8437; }}, // The specimens' enabled report.
        {"unreleased", [](Drive& f) { f.monitor = 0x0001; f.status = 0x8037; f.mode = 0; }}, // Their power-up.
        {"status", [](Drive& f) { f.status = 0x8053; }},
        {"mode", [](Drive& f) { f.mode = 6; }},
        {"alarm", [](Drive& f) { f.monitor = uint16_t(0x0011 | L::MONITOR_ALARM); }},
        {"velocity", [](Drive& f) { f.velocity = 1; }},
        {"position", [](Drive& f) { f.drift = 1; }},
        {"error-register", [](Drive& f) { f.errorRegister = 1; }},
        {"fault-code", [](Drive& f) { f.errorCode = 0x2310; }},
    };
    for (const Case& c : cases) {
        scenario = c.why;
        std::unique_ptr<Rig> s(new Rig);
        releasedDrive(s->driver.drives[0]);
        c.apply(s->driver.drives[0]);
        uint32_t t = 0;
        const E::RouteRecord& y = s->run(modeThreeLine(1, t));
        if (std::strcmp(y.why, c.why) != 0)
            std::fprintf(stderr, "mode3 %s: %s\n", c.why, y.why);
        CHECK(y.failure == E::RouteFailure::PREREQUISITE && std::strcmp(y.why, c.why) == 0 && !y.checkPassed);
        CHECK(s->downloadsFrom(0) == 0 && y.motionTotal == 1);
        s->dump();
    }

    // The latch a moving 000B leaves (2100 0015, 6041 C050) is admitted when released and stationary in both
    // reads, as MODE_ONE's released start admits it; one 6060=3 follows and the latched cycles pass. Real
    // motion is still refused: a running bit with 606C nonzero, or 6064 moving between the two reads.
    {
        scenario = "mode3-latched";
        std::unique_ptr<Rig> s(new Rig);
        releasedDrive(s->driver.drives[0]);
        s->driver.drives[0].monitor = 0x0015;
        s->driver.drives[0].status = 0xC050;
        uint32_t t = 0;
        const E::RouteRecord& y = s->run(modeThreeLine(1, t));
        CHECK(y.failure == E::RouteFailure::NONE && y.checkPassed && s->downloadsFrom(0) == 1 &&
              s->driver.drives[0].mode == 3);
        s->dump();
        const Case moving[] = {
            {"velocity", [](Drive& f) { f.monitor = 0x0015; f.status = 0xC050; f.velocity = 1; }},
            {"position", [](Drive& f) { f.monitor = 0x0015; f.status = 0xC050; f.drift = 1; }},
        };
        for (const Case& c : moving) {
            scenario = c.why;
            std::unique_ptr<Rig> m(new Rig);
            releasedDrive(m->driver.drives[0]);
            c.apply(m->driver.drives[0]);
            uint32_t u = 0;
            const E::RouteRecord& z = m->run(modeThreeLine(1, u));
            CHECK(z.failure == E::RouteFailure::PREREQUISITE && std::strcmp(z.why, c.why) == 0 &&
                  m->downloadsFrom(0) == 0);
            m->dump();
        }
    }

    // Another writer between the check and the write: the word recorded at admission is not the latest.
    scenario = "mode3-predecessor";
    std::unique_ptr<Rig> w(new Rig);
    releasedDrive(w->driver.drives[0]);
    trial = 0;
    const size_t mark = w->driver.requests.size();
    CHECK(!w->start(modeThreeLine(1, trial)));
    for (unsigned i = 0; i < 20000 && w->route.active() && w->route.record()->step < 3; ++i)
        w->turn();
    CHECK(w->route.active() && w->route.record()->checkPassed && w->downloadsFrom(mark) == 0);
    ownWord(*w, 0x000b);
    finishRoute(*w);
    CHECK(w->route.record()->failure == E::RouteFailure::PREREQUISITE &&
          std::strcmp(w->route.record()->why, "control") == 0);
    CHECK(w->downloadsFrom(mark) == 1 && w->driver.drives[0].mode == 1); // Only the other writer's word.

    // After the write: an alarm ends the library's cycles outside its scope; a lost reply leaves the mode
    // unknown and the write UNKNOWN, never resent.
    scenario = "mode3-alarm";
    std::unique_ptr<Rig> a(new Rig);
    releasedDrive(a->driver.drives[0]);
    a->driver.drives[0].alarmAfterMode = L::MONITOR_ALARM;
    trial = 0;
    const E::RouteRecord& b = a->run(modeThreeLine(1, trial, 4, 200));
    CHECK(b.failure == E::RouteFailure::ACTION && std::strcmp(b.why, "mode") == 0 && b.cycles == 1);
    CHECK(a->downloadsFrom(0) == 1 && a->one.clearAction().outcome == M::ActionOutcome::OBSERVATION_SCOPE);
    scenario = "mode3-lost";
    std::unique_ptr<Rig> l(new Rig);
    releasedDrive(l->driver.drives[0]);
    l->driver.drives[0].silentIndex = 0x6060;
    trial = 0;
    const E::RouteRecord& q = l->run(modeThreeLine(1, trial));
    CHECK(q.failure == E::RouteFailure::ACTION && std::strcmp(q.why, "mode") == 0 && l->downloadsFrom(0) == 1);
    CHECK(l->one.clearAction().execution == M::ActionExecution::UNKNOWN && l->one.clearAction().uncertain);
    l->turns(400);
    CHECK(l->route.release());
    // The lost reply's cleanup abort and the owner's one marker reopened the route, which invalidated the open
    // session's reservation: nothing more on that node until the explicit close (`x`).
    CHECK(!l->services.unresolved(0) && l->firmware.owner().stats().markers == 1 && l->one.isOpen());
    CHECK(std::strcmp(l->start("M1," + id(trial) + ",1,1,200"), "reservation") == 0 && l->downloadsFrom(0) == 1);
    // The cap: three per route and node, counted at admission whatever the check then finds.
    scenario = "mode3-cap";
    std::unique_ptr<Rig> c(new Rig);
    trial = 0;
    for (unsigned i = 0; i < 3; ++i) {
        CHECK(c->run(modeThreeLine(1, trial)).failure == E::RouteFailure::PREREQUISITE); // Power-up: enabled.
        c->release();
    }
    CHECK(std::strcmp(c->start(modeThreeLine(1, trial)), "budget") == 0);
    CHECK(c->run(modeThreeLine(2, trial)).failure == E::RouteFailure::PREREQUISITE && c->downloadsFrom(0) == 0);
}
// VELOCITY through the session: exact frames and order, and its own stop after the due time.
void testVelocity() {
    scenario = "velocity";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    releasedModeThree(d);
    uint32_t trial = 0;
    VelocitySpec spec;
    CHECK(std::strcmp(r->start(velocityLine(1, trial, spec)), "eligibility") == 0); // No service qualification.
    qualified(*r, trial);
    VelocitySpec quiet = spec;
    quiet.attended = 0;
    CHECK(std::strcmp(r->start(velocityLine(1, trial, quiet)), "unattended") == 0);
    VelocitySpec dense = spec;
    dense.interval = 100;
    CHECK(std::strcmp(r->start(velocityLine(1, trial, dense)), "capacity") == 0);
    // Trial 1308's plan does not fit the joint running/early-stop bound: 153 terminals.
    VelocitySpec old = spec;
    old.interval = 2000;
    old.deadline = 18000;
    const char* const oldPlan = r->start(velocityLine(1, trial, old));
    CHECK(oldPlan && std::strcmp(oldPlan, "capacity") == 0);
    // Without RouteWork, which holds its request, a velocity is refused before anything, as HOME is.
    std::unique_ptr<Rig> bare(new Rig(false));
    releasedModeThree(bare->driver.drives[0]);
    uint32_t bareTrial = 0;
    qualified(*bare, bareTrial);
    CHECK(std::strcmp(bare->start(velocityLine(1, bareTrial, spec)), "memory") == 0);
    CHECK(std::strcmp(bare->start(homeLine(1, bareTrial)), "memory") == 0);
    CHECK(bare->downloadsFrom(0) == 0 && bare->route.motionAdmissions() == 0);
    CHECK(r->route.motionAdmissions() == 0);
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& v = r->run(velocityLine(1, trial, spec));
    if (v.failure != E::RouteFailure::NONE)
        std::fprintf(stderr, "%s", r->dump().c_str());
    CHECK(v.failure == E::RouteFailure::NONE && v.velocityRequested && v.checkPassed && !v.stopRequested);
    CHECK(v.motionTotal == 2 && v.caseCount == 1); // The run and its own stop.
    const L::VelocityContext& c = r->one.velocityAction();
    CHECK(c.state == M::ActionState::SUCCEEDED && c.outcome == M::ActionOutcome::OBSERVED &&
          c.completion == M::ActionCompletion::OBSERVED && c.runningObserved && !c.needsStop);
    CHECK(c.rate.effectiveNative == 6 && c.stopDueUs == c.startedUs + 12000000 &&
          c.deadlineUs == c.startedUs + 15500000);
    CHECK(c.startedUs == v.velocityRequestedUs && c.options.maxPolls == 3 && c.runningPolls <= 3);
    // This fake reports the enable at once: the route's window is set and no window cycle was needed.
    CHECK(c.options.enableWindowUs == 2000000 && c.options.enableSpacingUs == 300000 && !c.enablePending &&
          c.enableReport.present && c.enableReport.cycle == 3 && c.observations == 3 + c.runningPolls);
    CHECK(!r->one.velocityNeedsStop() && !r->one.faultBlocked());
    size_t at = first;
    expectUploads(*r, at, 1, IDENTITY, 9);
    expectUploads(*r, at, 1, DRIVER_GROUP, 2);
    expectUploads(*r, at, 1, FULL, 9);
    const std::vector<M::Frame> sent = downloads(*r, first, 1);
    const uint8_t target[8] = {0x23, 0xff, 0x60, 0, 6, 0, 0, 0}, up[8] = {0x23, 0x83, 0x60, 0, 0xc8, 0, 0, 0},
                  down[8] = {0x23, 0x84, 0x60, 0, 0xc8, 0, 0, 0}, six[8] = {0x2b, 0x40, 0x60, 0, 6, 0, 0, 0},
                  seven[8] = {0x2b, 0x40, 0x60, 0, 7, 0, 0, 0}, fifteen[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0, 0, 0},
                  halt[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0x01, 0, 0};
    CHECK(sent.size() == 7 && frameIs(sent[0], target) && frameIs(sent[1], up) && frameIs(sent[2], down) &&
          frameIs(sent[3], six) && frameIs(sent[4], seven) && frameIs(sent[5], fifteen) && frameIs(sent[6], halt));
    // The HALT leaves at or after the preparation-anchored due time, before the deadline.
    const L::ActionContext& h = r->one.stopAction(L::StopKind::HALT);
    const E::RouteTerminal* stopTerminal = terminalOf(v, 0x6040, h.operation);
    CHECK(stopTerminal && stopTerminal->admittedUs >= c.stopDueUs && stopTerminal->completedUs < c.deadlineUs);
    CHECK(v.terminalCount <= 9 + 9 + 3 + 3 + 21 + 7 * E::ROUTE_VELOCITY_WINDOW_CYCLES + 7 * 3 + (1 + 7 + 2));
    CHECK(h.state == M::ActionState::SUCCEEDED && h.predecessorWord == 0x000f && !h.predecessorDocumented &&
          h.stopModeRaw == 3);
    std::string text = r->dump();
    CHECK(has(text, "route=velocity failure=0 why=none "));
    CHECK(has(text, "TRIAL_PLAN route=velocity node=1 trial=6 attended=1 rpm=6 up=200 down=200 dur=12000 "
                    "interval=5000 deadline=15500 kind=1 probe=0 reverse=0 si=0\n"));
    CHECK(has(text, "TRIAL_VELOCITY_EVIDENCE record=351 layout=2 gate=2 start=0 stop=0 kind=1 max=6 reverse=0 "
                    "modeChange=0 dt=00040192 hw=0012 sw=0034 vid=00001000 pc=00000001 rev=00010001 mc=0400 fc=0123 "
                    "probe=0 reverseProbe=0\n"));
    CHECK(!c.evidence.rangeProbe && !c.evidence.reverseProbe && !c.evidence.maximumReverseRpm);
    // The session's context keeps the experiment gate after success: the run qualified nothing.
    CHECK(c.evidence.gate == L::VelocityGate::ATTENDED_EXPERIMENT && !c.evidence.startQualified &&
          !c.evidence.stopQualified && !c.evidence.modeChangeQualified && !c.evidence.reverseQualified &&
          c.evidence.maximumForwardRpm == 6 && c.evidence.record == 351);
    CHECK(has(text, "TRIAL_VELOCITY own=1 state=2 ") && has(text, " needs=0 fenced=0 running=1 "));
    CHECK(has(text, "TRIAL_VELOCITY_TIME started=") && has(text, " smask=7 cmask=7\n"));
    CHECK(has(text, "TRIAL_VELOCITY_SAMPLE which=0 present=1 cycle=0 status=8050 monitor=0011 mode=03 "));
    CHECK(has(text, "TRIAL_STOP kind=1 path=0 final=4 own=1 state=2 outcome=1 ") &&
          has(text, " pred=000f documented=0 "));
    CHECK(has(text, "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0011 6041=8050 6061=03 "));
    r->release();
    // Halted and enabled now: a second run is refused by the route's check, before anything is sent.
    const size_t mark = r->driver.requests.size();
    const E::RouteRecord& again = r->run(velocityLine(1, trial, spec));
    CHECK(again.failure == E::RouteFailure::PREREQUISITE && std::strcmp(again.why, "unreleased") == 0);
    CHECK(downloads(*r, mark, 1).empty() && again.motionTotal == 4);
    r->release();
    // Each run counts its own stop against node 1's stop row: after three, no further stop is admitted.
    CHECK(r->run(velocityLine(1, trial, spec)).failure == E::RouteFailure::PREREQUISITE);
    r->release();
    CHECK(std::strcmp(r->start("S1," + id(trial) + ",1,1,2000,0,200"), "budget") == 0);
}
// Backlog S18: the release a moving quick stop left, 2100 0015 with 6041 low bits 000 (reads 1514, 1608).
// The route's check and the library admit it. With word 7 clearing the latch the run completes; with the
// latch kept it fails at word 7's cycle, before word 15, and the route's fallback 000B follows.
void testVelocityLatchedStart() {
    for (unsigned clears = 0; clears < 2; ++clears) {
        scenario = clears ? "velocity-latched-start" : "velocity-latched-kept";
        std::unique_ptr<Rig> r(new Rig);
        Drive& d = r->driver.drives[0];
        releasedModeThree(d);
        d.monitor = 0x0015;
        d.latchWord = clears ? 7 : 0;
        uint32_t trial = 0;
        qualified(*r, trial);
        const size_t first = r->driver.requests.size();
        const E::RouteRecord& v = r->run(velocityLine(1, trial));
        const L::VelocityContext& c = r->one.velocityAction();
        CHECK(v.checkPassed && v.velocityRequested && c.admission.monitor == 0x0015 &&
              c.admission.statusword == 0x8050);
        if (clears) {
            CHECK(v.failure == E::RouteFailure::NONE && c.state == M::ActionState::SUCCEEDED &&
                  !r->one.velocityNeedsStop() && wordsFrom(*r, first, 1, 0x010f) == 1);
        } else {
            CHECK(v.failure == E::RouteFailure::ACTION && c.state == M::ActionState::FAILED &&
                  c.commandCursor == 1 && r->one.velocityNeedsStop() && wordsFrom(*r, first, 1, 0x000f) == 0 &&
                  wordsFrom(*r, first, 1, 7) == 1);
        }
    }
}
// Refused by the library or the route before any write, and recorded.
void testVelocityRefusals() {
    struct Case {
        const char* name;
        void (*line)(VelocitySpec&);
        void (*drive)(Drive&);
        E::RouteFailure failure;
        const char* why;
        int code, detail;
        const char* message;
    };
    const Case cases[] = {
        // The attended experiment's bounds: 60 rpm and 20000 ms, the library's, refused before any write.
        {"experiment-rpm", [](VelocitySpec& v) { v.rpm = 61; }, nullptr, E::RouteFailure::REFUSED, "velocity", 1, 1,
         "an attended velocity experiment claims no qualification and stays slow"},
        {"identity", [](VelocitySpec& v) { v.mc = MODEL + 1; }, nullptr, E::RouteFailure::REFUSED, "velocity", 3, 7,
         nullptr},
        // One millisecond below 27 exchange budgets, the enable report window and two word intervals.
        {"short", [](VelocitySpec& v) {
            v.duration = uint32_t((27 * M::serviceBudgetUs(E::ROUTE_RESPONSE_US) + 2 * L::ENABLE_WORD_INTERVAL_US) /
                                  1000 + E::ROUTE_VELOCITY_WINDOW_MS - 1);
        }, nullptr, E::RouteFailure::REFUSED, "velocity", 1, 4,
         nullptr},
        // S19: a QUICK_STOP's time after due must exceed its stop interval (the run's 5000 ms here) and
        // fifteen services, the stop word and two seven-field cycles; exactly that much is refused.
        {"quick-second-check", [](VelocitySpec& v) {
            v.kind = 2;
            v.deadline = v.duration + v.interval + uint32_t(15 * M::serviceBudgetUs(E::ROUTE_RESPONSE_US) / 1000);
        }, nullptr, E::RouteFailure::REFUSED, "velocity", 1, 4, nullptr},
        // The stop reserve after due must exceed eight services.
        {"reserve", [](VelocitySpec& v) {
            v.deadline = v.duration + uint32_t(8 * M::serviceBudgetUs(E::ROUTE_RESPONSE_US) / 1000);
        }, nullptr, E::RouteFailure::REFUSED,
         "velocity", 1, 4, nullptr},
        {"unreleased", nullptr, [](Drive& f) { f.monitor = 0x0001; f.status = 0x8437; }, E::RouteFailure::PREREQUISITE,
         "unreleased", -1, 0, nullptr},
        {"mode", nullptr, [](Drive& f) { f.mode = 1; }, E::RouteFailure::PREREQUISITE, "mode", -1, 0, nullptr},
        // A running latch passes only with the release and low bits 000 (S18, reads 1514 and 1608).
        {"running", nullptr, [](Drive& f) { f.monitor = 0x0015; f.status = 0x8031; }, E::RouteFailure::PREREQUISITE,
         "running", -1, 0,
         nullptr},
        {"fault-code", nullptr, [](Drive& f) { f.errorCode = 0x2310; }, E::RouteFailure::PREREQUISITE, "fault-code",
         -1, 0, nullptr},
        {"status", nullptr, [](Drive& f) { f.status = 0x8057; }, E::RouteFailure::PREREQUISITE, "status", -1, 0,
         nullptr},
    };
    for (const Case& k : cases) {
        scenario = k.name;
        std::unique_ptr<Rig> r(new Rig);
        releasedModeThree(r->driver.drives[0]);
        if (k.drive)
            k.drive(r->driver.drives[0]);
        uint32_t trial = 0;
        qualified(*r, trial);
        VelocitySpec spec;
        if (k.line)
            k.line(spec);
        const E::RouteRecord& v = r->run(velocityLine(1, trial, spec));
        if (v.failure != k.failure || std::strcmp(v.why, k.why) != 0)
            std::fprintf(stderr, "%s: failure=%u why=%s %s\n", k.name, unsigned(v.failure), v.why, v.statusMessage);
        CHECK(v.failure == k.failure && std::strcmp(v.why, k.why) == 0 && !v.velocityRequested);
        CHECK(downloads(*r, 0, 1).empty() && v.motionTotal == 2 &&
              r->one.velocityAction().state == M::ActionState::EMPTY);
        if (k.code >= 0)
            CHECK(v.statusPresent && v.statusCode == k.code && v.statusDetail == k.detail);
        if (k.message)
            CHECK(std::strcmp(v.statusMessage, k.message) == 0);
        const std::string text = r->dump();
        CHECK(has(text, "TRIAL_VELOCITY_EVIDENCE record=351 ") && !has(text, "TRIAL_VELOCITY own="));
        if (k.code >= 0)
            CHECK(has(text, "TRIAL_STATUS code="));
    }
}
void testVelocityFixtureLimits() {
    scenario = "velocity needs fresh acquired fixture limits";
    std::unique_ptr<Rig> r(new Rig);
    inputTrialDrive(r->driver.drives[0]);
    releasedModeThree(r->driver.drives[0]);
    r->primeMotionLimits = false;
    uint32_t trial = 0;
    qualified(*r, trial);
    const size_t baseline = r->driver.requests.size();
    const E::RouteRecord& refused = r->run(velocityLine(1, trial));
    CHECK(refused.failure == E::RouteFailure::REFUSED && r->downloadsFrom(baseline) == 0);
    r->release();

    const std::string snapshot = "i1," + id(trial);
    CHECK(r->run(snapshot).failure == E::RouteFailure::NONE);
    r->release();
    CHECK(r->run(velocityLine(1, trial)).failure == E::RouteFailure::NONE);
    CHECK(r->downloadsFrom(baseline) > 0);
}
// The failure and uncertainty paths: abort refused while running, an EMCY, a lost stop reply, a setup
// abort, a lost enable word, running never reported by the statusword, and lost evidence.
void testVelocityFailures() {
    scenario = "velocity-abort-refused";
    std::unique_ptr<Rig> a(new Rig);
    releasedModeThree(a->driver.drives[0]);
    uint32_t trial = 0;
    qualified(*a, trial);
    CHECK(!a->start(velocityLine(1, trial)));
    for (unsigned i = 0; i < 20000 && wordsFrom(*a, 0, 1, 0x000f) == 0; ++i)
        a->turn();
    a->turns(50);
    CHECK(std::strcmp(a->route.abort(a->console.now), "velocity") == 0);
    finishRoute(*a);
    CHECK(a->route.record()->failure == E::RouteFailure::NONE && wordsFrom(*a, 0, 1, 0x010f) == 1);

    scenario = "velocity-emcy";
    std::unique_ptr<Rig> e(new Rig);
    releasedModeThree(e->driver.drives[0]);
    trial = 0;
    qualified(*e, trial);
    CHECK(!e->start(velocityLine(1, trial)));
    for (unsigned i = 0; i < 20000 && wordsFrom(*e, 0, 1, 0x000f) == 0; ++i)
        e->turn();
    e->turns(100);
    M::Frame emcy = frame(0x81, 8);
    emcy.data[0] = 0x10;
    emcy.data[1] = 0xff;
    e->driver.push(emcy);
    finishRoute(*e);
    const E::RouteRecord& x = *e->route.record();
    CHECK(x.failure == E::RouteFailure::OBSERVATION && std::strcmp(x.why, "emcy") == 0 && x.emcy);
    const L::VelocityContext& ve = e->one.velocityAction();
    CHECK(ve.state == M::ActionState::FAILED && ve.interruption == M::VelocityInterruption::DRIVE_FAULT &&
          ve.needsStop && e->one.velocityNeedsStop() && e->one.faultBlocked());
    e->turns(20000);
    CHECK(wordsFrom(*e, 0, 1, 0x010f) == 0 && wordsFrom(*e, 0, 1, 0x000b) == 0); // No stop was sent.
    CHECK(has(e->dump(), "TRIAL_EMCY data=10ff"));
    e->release();

    // 2026-12-10 (A3): the same session resumes without an MCU restart. `Tk1,<trial>,1,1` lifts the fault
    // fence on two fresh reads that report it gone; nothing is written either way.
    scenario = "velocity-emcy-acknowledge-fault";
    Drive& f = e->driver.drives[0];
    f.spins = false;
    f.velocity = 0;
    f.monitor = 0x001d; // Released, alarm and the running latch, as node 1 read after its FF05 run.
    f.status = 0x0018;
    f.errorRegister = 0x81;
    f.errorCode = 0xff05;
    const unsigned motion = e->route.motionAdmissions();
    const size_t quiet = e->driver.requests.size();
    // Still faulted: the fault acknowledgment refuses on 1001 first; the plain one is not about faults and
    // retires only the possible-motion fence.
    const E::RouteRecord& faulted = e->run("k1," + id(trial) + ",1,1");
    CHECK(faulted.failure == E::RouteFailure::PREREQUISITE && std::strcmp(faulted.why, "error") == 0);
    CHECK(faulted.standstillBefore == 0xff && e->one.faultBlocked() && e->one.velocityNeedsStop());
    e->release();
    const E::RouteRecord& plain = e->run("k1," + id(trial) + ",1");
    CHECK(plain.failure == E::RouteFailure::NONE && plain.standstillBefore == 0x0a && plain.standstillAfter == 0x08);
    CHECK(has(e->dump(), "TRIAL_STANDSTILL before=0a acknowledged=1 after=08 fault=0\n"));
    CHECK(e->one.faultBlocked() && !e->one.velocityNeedsStop());
    e->release();
    // The alarm cleared as node 2's controlword clear left it in run c1210/205.
    f.monitor = 0x0011;
    f.status = 0x8050;
    f.errorRegister = 0;
    f.errorCode = 0;
    struct Indicator {
        const char* why;
        void (*set)(Drive&);
    };
    const Indicator indicators[] = {
        {"error", [](Drive& d) { d.errorRegister = 0x01; }},
        {"error", [](Drive& d) { d.errorCode = 0xff05; }},
        {"alarm", [](Drive& d) { d.monitor = 0x0019; }},
        {"fault", [](Drive& d) { d.status = 0x8058; }}, // 6041 bit 3.
        {"fault", [](Drive& d) { d.status = 0x80d0; }}, // 6041 bit 7.
    };
    for (const Indicator& k : indicators) {
        const Drive saved = f;
        k.set(f);
        const E::RouteRecord& refused = e->run("k1," + id(trial) + ",1,1");
        if (std::strcmp(refused.why, k.why) != 0)
            std::fprintf(stderr, "acknowledge-fault %s: why=%s\n", k.why, refused.why);
        CHECK(refused.failure == E::RouteFailure::PREREQUISITE && std::strcmp(refused.why, k.why) == 0);
        CHECK(refused.standstillBefore == 0xff && e->one.faultBlocked());
        e->release();
        f = saved;
    }
    const E::RouteRecord& lifted = e->run("k1," + id(trial) + ",1,1");
    if (lifted.failure != E::RouteFailure::NONE)
        std::fprintf(stderr, "%s", e->dump().c_str());
    CHECK(lifted.failure == E::RouteFailure::NONE && lifted.standstillAcknowledged && lifted.plan.acknowledgeFault);
    CHECK(lifted.standstillBefore == 0x08 && lifted.standstillAfter == 0x00 && !e->one.faultBlocked());
    const std::string lines = e->dump();
    CHECK(has(lines, "TRIAL_STANDSTILL before=08 acknowledged=1 after=00 fault=1\n"));
    CHECK(has(lines, "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0011 6041=8050 "));
    CHECK(e->downloadsFrom(quiet) == 0 && e->route.motionAdmissions() == motion && !e->one.clearBlocked());
    e->release();

    scenario = "velocity-lost-stop";
    std::unique_ptr<Rig> s(new Rig);
    releasedModeThree(s->driver.drives[0]);
    s->driver.drives[0].silentIndex = 0x6040;
    s->driver.drives[0].silentWord = 0x010f;
    trial = 0;
    qualified(*s, trial);
    const E::RouteRecord& ls = s->run(velocityLine(1, trial));
    CHECK(ls.failure == E::RouteFailure::ACTION && std::strcmp(ls.why, "velocity") == 0);
    const L::VelocityContext& vs = s->one.velocityAction();
    CHECK(vs.state == M::ActionState::FAILED && vs.needsStop && s->one.velocityNeedsStop());
    CHECK(vs.completion == M::ActionCompletion::NOT_OBSERVED && wordsFrom(*s, 0, 1, 0x010f) == 1);
    std::string text = s->dump();
    CHECK(has(text, "TRIAL_VELOCITY own=1 state=3 ") && has(text, " needs=1 fenced=1 "));
    s->turns(500);
    CHECK(s->route.release());
    // The lost stop reply's cleanup abort and the owner's one marker reopened the route, which invalidated the
    // open session's reservation: the route refuses until the explicit close (`x`), and the session stays fenced.
    releasedModeThree(s->driver.drives[0]);
    s->driver.drives[0].silentIndex = 0;
    const size_t mark = s->driver.requests.size();
    CHECK(!s->services.unresolved(0) && s->firmware.owner().stats().markers == 1 && s->one.isOpen());
    CHECK(std::strcmp(s->start(velocityLine(1, trial)), "reservation") == 0 && s->one.velocityNeedsStop());
    s->turns(100);
    CHECK(s->driver.requests.size() == mark);

    scenario = "velocity-setup-abort";
    std::unique_ptr<Rig> p(new Rig);
    releasedModeThree(p->driver.drives[0]);
    p->driver.drives[0].abortIndex = 0x6083;
    p->driver.drives[0].writesOnly = true;
    trial = 0;
    qualified(*p, trial);
    const E::RouteRecord& sa = p->run(velocityLine(1, trial));
    CHECK(sa.failure == E::RouteFailure::ACTION && std::strcmp(sa.why, "velocity") == 0);
    const L::VelocityContext& vp = p->one.velocityAction();
    CHECK(vp.state == M::ActionState::FAILED && !vp.needsStop && !p->one.velocityNeedsStop());
    CHECK(downloads(*p, 0, 1).size() == 2 && wordsFrom(*p, 0, 1, 6) == 0); // 60FF and the refused 6083.

    scenario = "velocity-lost-word";
    std::unique_ptr<Rig> w(new Rig);
    releasedModeThree(w->driver.drives[0]);
    w->driver.drives[0].silentIndex = 0x6040;
    w->driver.drives[0].silentWord = 7;
    trial = 0;
    qualified(*w, trial);
    const E::RouteRecord& lw = w->run(velocityLine(1, trial));
    CHECK(lw.failure == E::RouteFailure::ACTION && std::strcmp(lw.why, "velocity") == 0);
    const L::VelocityContext& vw = w->one.velocityAction();
    // Word 7 may have reached the drive: it needs a checked stop that no reviewed transition gives from 7.
    CHECK(vw.state == M::ActionState::FAILED && vw.needsStop && w->one.velocityNeedsStop());
    CHECK(wordsFrom(*w, 0, 1, 7) == 1 && wordsFrom(*w, 0, 1, 0x000f) == 0 && wordsFrom(*w, 0, 1, 0x010f) == 0);
    // No stop of the run left, so the route's one fallback 000B did (backlog S16).
    CHECK(vw.stopExecution == M::ActionExecution::NOT_TRANSMITTED && lw.stopRequested && lw.stopRequestKind == 2 &&
          wordsFrom(*w, 0, 1, 0x000b) == 1);
    CHECK(has(w->dump(), "TRIAL_BEST_EFFORT which=0 own=1 "));

    scenario = "velocity-no-running-bit";
    std::unique_ptr<Rig> n(new Rig);
    releasedModeThree(n->driver.drives[0]);
    n->driver.drives[0].spinBit = false; // 2100 reports running; 6041 bit 14 never does.
    trial = 0;
    qualified(*n, trial);
    const E::RouteRecord& nr = n->run(velocityLine(1, trial));
    CHECK(nr.failure == E::RouteFailure::ACTION);
    const L::VelocityContext& vn = n->one.velocityAction();
    CHECK(vn.state == M::ActionState::FAILED && vn.firstFailure == M::ActionOutcome::SERVICE_TIMEOUT &&
          !vn.runningObserved);
    // The stop still left and was observed: 2100 reported running, which is the stop's own predicate.
    CHECK(vn.stopOutcome == M::ActionOutcome::OBSERVED && !vn.needsStop && wordsFrom(*n, 0, 1, 0x010f) == 1);
    n->dump();

    scenario = "velocity-lost-evidence";
    std::unique_ptr<Rig> l(new Rig);
    releasedModeThree(l->driver.drives[0]);
    trial = 0;
    qualified(*l, trial);
    CHECK(!l->start(velocityLine(1, trial)));
    for (unsigned i = 0; i < 200000 && l->route.active(); ++i) {
        for (unsigned k = 0; k < 12 && !l->route.record()->evidenceLost && l->driver.count < 12 &&
                             wordsFrom(*l, 0, 1, 0x000f);
             ++k)
            l->driver.push(beat(1));
        l->turn();
    }
    const E::RouteRecord& le = *l->route.record();
    CHECK(le.failure == E::RouteFailure::EVIDENCE_LOSS && le.evidenceLost && !le.lossCancel);
    // Not withdrawn: the run reached its own stop and settled it.
    CHECK(l->one.velocityAction().state == M::ActionState::SUCCEEDED && wordsFrom(*l, 0, 1, 0x010f) == 1);
    CHECK(has(l->dump(), " lossCancel=0\n"));
}
// Backlog S16, after trial 1009: a run that ends needing a stop with none of its own sent gets the route's
// one fallback QUICK_STOP before the record ends; a run whose own stop left gets nothing more.
void testVelocityFallbackStop() {
    const uint8_t quick[8] = {0x2b, 0x40, 0x60, 0, 0x0b, 0, 0, 0};
    // Word 15's reply lost: no acknowledged 000F, so the run's HALT cannot be composed and has no
    // best-effort path. The route's 000B follows the run's terminal, once.
    scenario = "velocity-fallback-word15-lost";
    std::unique_ptr<Rig> f(new Rig);
    releasedModeThree(f->driver.drives[0]);
    f->driver.drives[0].silentIndex = 0x6040;
    f->driver.drives[0].silentWord = 0x000f;
    uint32_t trial = 0;
    qualified(*f, trial);
    const size_t first = f->driver.requests.size();
    const E::RouteRecord& lf = f->run(velocityLine(1, trial));
    const L::VelocityContext& v = f->one.velocityAction();
    CHECK(v.state == M::ActionState::FAILED && v.phase == L::VelocityPhase::STOPPING && v.stopRequested &&
          !v.stopOperation && v.stopExecution == M::ActionExecution::NOT_TRANSMITTED &&
          v.interruption == M::VelocityInterruption::NONE && v.needsStop);
    CHECK(f->one.velocityNeedsStop()); // A 000B with no checked observation clears nothing.
    CHECK(lf.failure == E::RouteFailure::ACTION && std::strcmp(lf.why, "velocity") == 0);
    CHECK(lf.stopRequested && lf.stopRequestKind == 2 && lf.motionTotal == 2);
    CHECK(wordsFrom(*f, first, 1, 0x000f) == 1 && wordsFrom(*f, first, 1, 0x010f) == 0 &&
          wordsFrom(*f, first, 1, 0x000b) == 1);
    const std::vector<M::Frame> sent = downloads(*f, first, 1);
    CHECK(sent.size() == 7 && frameIs(sent[6], quick)); // 60FF, 6083, 6084, 6, 7, 15, then the 000B.
    // Asked for after the run's terminal, with the plan's stop span after the duration as its deadline.
    const L::BestEffortStop& b = f->one.bestEffort();
    CHECK(b.state != M::ActionState::EMPTY && b.startedUs >= v.servicedUs && b.startedUs == lf.actionRequestedUs &&
          b.deadlineUs == b.startedUs + 3500000 && b.execution != M::ActionExecution::NOT_TRANSMITTED);
    const E::RouteTerminal* t = terminalOf(lf, 0x6040, b.operation);
    CHECK(t && t->admittedUs >= v.servicedUs);
    std::string text = f->dump();
    CHECK(has(text, "route=velocity failure=10 why=velocity "));
    CHECK(has(text, " sexec=0 ") && has(text, " needs=1 fenced=1 "));
    CHECK(has(text, "TRIAL_STOP kind=2 path=2 ") && has(text, "TRIAL_BEST_EFFORT which=0 own=1 "));
    if (std::getenv("ROUTE_DEBUG"))
        std::fprintf(stderr, "%s", text.c_str());
    f->turns(2000);
    CHECK(wordsFrom(*f, first, 1, 0x000b) == 1); // Nothing more after the record ended.

    // Trial 1009's shape: word 15 acknowledged, its cycle still word 7's report. The run's own HALT leaves
    // from that 000F, so the route sends no second stop.
    scenario = "velocity-fallback-own-halt";
    std::unique_ptr<Rig> h(new Rig);
    releasedModeThree(h->driver.drives[0]);
    h->driver.drives[0].staleWord = 0x000f;
    trial = 0;
    qualified(*h, trial);
    const E::RouteRecord& lh = h->run(velocityLine(1, trial));
    const L::VelocityContext& vh = h->one.velocityAction();
    CHECK(vh.state == M::ActionState::FAILED && vh.stopRequested && vh.stopOperation &&
          vh.stopExecution == M::ActionExecution::ACKNOWLEDGED && vh.needsStop && h->one.velocityNeedsStop());
    CHECK(lh.failure == E::RouteFailure::ACTION && std::strcmp(lh.why, "velocity") == 0 && !lh.stopRequested);
    CHECK(wordsFrom(*h, 0, 1, 0x010f) == 1 && wordsFrom(*h, 0, 1, 0x000b) == 0);
    text = h->dump();
    CHECK(has(text, "TRIAL_STOP kind=1 path=0 ") && has(text, " own=1 ") &&
          has(text, " pred=000f documented=0 ") && has(text, "TRIAL_BEST_EFFORT which=0 own=0 "));
    h->turns(2000);
    CHECK(wordsFrom(*h, 0, 1, 0x010f) == 1 && wordsFrom(*h, 0, 1, 0x000b) == 0);
    // With the route's enable report window (S17) the stale report kept the run waiting, one cycle per
    // spacing, until the window admitted no further cycle; then the own HALT left once.
    CHECK(vh.firstFailure == M::ActionOutcome::OBSERVATION_SCOPE && vh.enablePending >= 2 &&
          vh.enablePending <= E::ROUTE_VELOCITY_WINDOW_CYCLES + 1 && !vh.runningObserved && !vh.enableReport.present);
    CHECK(vh.observations == 2 + vh.enablePending && vh.pendingFirst.present && vh.pendingLast.present &&
          vh.pendingLast.cycle == vh.observations && (vh.pendingLast.statusword & 7) == 3);
    const uint64_t ack = vh.commandHistory[2].completedUs;
    // The last window cycle began at most the window after word 15's acknowledgement; the HALT followed it.
    CHECK(vh.pendingFirst.earliestUs >= ack &&
          vh.pendingLast.earliestUs - ack <= 2000000 + M::serviceBudgetUs(E::ROUTE_RESPONSE_US) &&
          vh.stopRequestedUs >= vh.pendingLast.latestUs);
    char window[120];
    std::snprintf(window, sizeof window, "TRIAL_VELOCITY_WINDOW window=2000000 spacing=300000 cycles=6 pending=%lu ack=%llu",
                  static_cast<unsigned long>(vh.enablePending), static_cast<unsigned long long>(ack));
    CHECK(has(text, window));
    CHECK(has(text, "TRIAL_VELOCITY_SAMPLE which=2 present=1 cycle=3 ") &&
          has(text, "TRIAL_VELOCITY_SAMPLE which=4 present=0 "));
    CHECK(lh.terminalCount <= 9 + 9 + 3 + 3 + 21 + 7 * E::ROUTE_VELOCITY_WINDOW_CYCLES + 7 * 3 + 10);
}
// Backlog S17: the drive keeps word 7's report for three cycles after word 15, then reports the enable.
// Inside the route's window the run waits, then runs, stops at due with its own HALT and settles it.
void testVelocityEnableWindow() {
    scenario = "velocity-enable-window";
    std::unique_ptr<Rig> r(new Rig);
    releasedModeThree(r->driver.drives[0]);
    r->driver.drives[0].staleWord = 0x000f;
    r->driver.drives[0].staleCycles = 3;
    uint32_t trial = 0;
    qualified(*r, trial);
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& v = r->run(velocityLine(1, trial));
    if (v.failure != E::RouteFailure::NONE)
        std::fprintf(stderr, "%s", r->dump().c_str());
    const L::VelocityContext& c = r->one.velocityAction();
    CHECK(v.failure == E::RouteFailure::NONE && c.state == M::ActionState::SUCCEEDED &&
          c.outcome == M::ActionOutcome::OBSERVED && c.completion == M::ActionCompletion::OBSERVED &&
          c.runningObserved && !c.needsStop && !r->one.velocityNeedsStop());
    CHECK(c.enablePending == 3 && c.pendingFirst.cycle == 3 && c.pendingLast.cycle == 5 &&
          c.enableReport.present && c.enableReport.cycle == 6 && (c.enableReport.statusword & 7) == 7 &&
          c.enableReport.velocity == 6 && c.observations == 6 + c.runningPolls);
    // Each window cycle begins at least one spacing after the one before it.
    CHECK(c.pendingLast.earliestUs >= c.pendingFirst.latestUs + 2 * 300000 &&
          c.enableReport.earliestUs >= c.pendingLast.latestUs + 300000);
    const std::vector<M::Frame> sent = downloads(*r, first, 1);
    const uint8_t halt[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0x01, 0, 0};
    CHECK(sent.size() == 7 && frameIs(sent[6], halt) && wordsFrom(*r, first, 1, 0x000b) == 0);
    const L::ActionContext& h = r->one.stopAction(L::StopKind::HALT);
    const E::RouteTerminal* stopTerminal = terminalOf(v, 0x6040, h.operation);
    CHECK(stopTerminal && stopTerminal->admittedUs >= c.stopDueUs && stopTerminal->completedUs < c.deadlineUs);
    CHECK(v.terminalCount <= 9 + 9 + 3 + 3 + 21 + 7 * E::ROUTE_VELOCITY_WINDOW_CYCLES + 7 * 3 + 10);
    const std::string text = r->dump();
    char window[120];
    std::snprintf(window, sizeof window,
                  "TRIAL_VELOCITY_WINDOW window=2000000 spacing=300000 cycles=6 pending=3 ack=%llu\n",
                  static_cast<unsigned long long>(c.commandHistory[2].completedUs));
    CHECK(has(text, window));
    CHECK(has(text, "TRIAL_VELOCITY_SAMPLE which=2 present=1 cycle=3 ") &&
          has(text, "TRIAL_VELOCITY_SAMPLE which=3 present=1 cycle=5 ") &&
          has(text, "TRIAL_VELOCITY_SAMPLE which=4 present=1 cycle=6 "));
    CHECK(has(text, "TRIAL_VELOCITY own=1 state=2 ") && has(text, " needs=0 fenced=0 running=1 "));
    CHECK(has(text, "TRIAL_STOP kind=1 path=0 final=4 own=1 state=2 outcome=1 "));
}
// An early failure retains the original stop deadline, not merely deadline-duration.
// Six extra enable cycles followed by overspeed and a stop that never settles exercise
// the joint cycle reservation without ever reaching a RUNNING observation.
void testVelocityJointRunningStopBound() {
    const unsigned deadlines[] = {20000, 20001, 23000, 25000, 25001, 22000};
    const unsigned intervals[] = {5000, 5000, 5000, 5000, 5000, 4000};
    const unsigned bounds[] = {120, 127, 127, 127, 134, 134};
    for (unsigned test = 0; test < 6; ++test) {
        scenario = "velocity-joint-early-stop-bound";
        std::unique_ptr<Rig> r(new Rig);
        Drive& d = r->driver.drives[0];
        releasedModeThree(d);
        d.staleWord = 0x000f;
        d.staleCycles = 6;
        uint32_t trial = 0;
        qualified(*r, trial);
        VelocitySpec spec;
        spec.kind = 2;
        // S19: a QUICK_STOP needs its stop interval and fifteen service budgets after due, 5000 + 3000 ms
        // at this fake's 100 ms timeout, so 12 s would leave the 20 s deadline exactly too little. 11 s
        // gives every row the same cycle bound, and this run's stop comes early anyway.
        spec.duration = 11000;
        spec.deadline = deadlines[test];
        spec.interval = intervals[test];
        const char* refusal = r->start(velocityLine(1, trial, spec));
        if (bounds[test] > 128) {
            CHECK(refusal && std::strcmp(refusal, "capacity") == 0);
            CHECK(!r->route.active() && r->route.motionAdmissions() == 0);
            continue;
        }
        CHECK(!refusal);
        bool forcedOverspeed = false;
        for (unsigned n = 0; n < 40000 && r->route.active(); ++n) {
            if (!forcedOverspeed && !d.staleCycles && d.lastWord == 0x000f) {
                // The last ENABLE cycle reports running but excessive speed. The stop is
                // acknowledged yet deliberately changes no report, so every later cycle remains.
                forcedOverspeed = true;
                d.velocity = 100;
                d.spins = d.followWords = d.releaseWords = d.releasePattern = false;
            }
            r->turn();
        }
        CHECK(forcedOverspeed && !r->route.active());
        const E::RouteRecord& record = *r->route.record();
        const L::VelocityContext& run = r->one.velocityAction();
        CHECK(record.velocityRequested && !record.evidenceLost);
        CHECK(run.enablePending == 6 && run.runningPolls == 0 && run.options.maxPolls == 3);
        CHECK(run.stopRequestedUs < run.stopDueUs && run.stopRequestedUs < run.startedUs + 2000000);
        CHECK(run.stopExecution == M::ActionExecution::ACKNOWLEDGED);
        CHECK(wordsFrom(*r, 0, 1, 0x000b) == 1 && !record.stopRequested);
        CHECK(record.terminalCount <= bounds[test]);
        // For 23 s the five nonsettling stop cycles plus all setup reach 125 terminals.
        if (deadlines[test] == 23000)
            CHECK(record.terminalCount == 125);
    }
}

// Backlog S19: a QUICK_STOP run read every 5 s stops at due on its own 2.7 s stop interval, as trial
// 1370's drive needed three stop checks in 8 s after due. The route hands the line's field to the
// library, which judges the second check against it, and the terminal bound counts the stop's denser
// cycles: 2.7 s fits ROUTE_TERMINALS (127), 2 s (134) and 1 s (169) do not.
void testVelocityStopInterval() {
    scenario = "velocity-stop-interval";
    std::unique_ptr<Rig> r(new Rig);
    releasedModeThree(r->driver.drives[0]);
    uint32_t trial = 0;
    qualified(*r, trial);
    VelocitySpec spec;
    spec.kind = 2;
    spec.duration = 12000;
    spec.deadline = 20000;
    const size_t first = r->driver.requests.size();
    for (unsigned long dense : {1000ul, 2000ul}) {
        spec.stopInterval = dense;
        const char* refusal = r->start(velocityLine(1, trial, spec));
        CHECK(refusal && std::strcmp(refusal, "capacity") == 0);
    }
    CHECK(r->route.motionAdmissions() == 0 && r->downloadsFrom(first) == 0);
    spec.stopInterval = 2700;
    const E::RouteRecord& v = r->run(velocityLine(1, trial, spec));
    if (v.failure != E::RouteFailure::NONE)
        std::fprintf(stderr, "%s", r->dump().c_str());
    CHECK(v.failure == E::RouteFailure::NONE && v.velocityRequested && !v.stopRequested && v.terminalCount <= 127);
    const L::VelocityContext& c = r->one.velocityAction();
    CHECK(c.state == M::ActionState::SUCCEEDED && c.options.pollIntervalUs == 5000000 &&
          c.options.stopPollIntervalUs == 2700000);
    CHECK(c.stopRequested && c.stopRequestedUs >= c.stopDueUs && L::velocityStopIntervalUs(c) == 2700000);
    const L::ActionContext& q = r->one.stopAction(L::StopKind::QUICK_STOP);
    CHECK(q.state == M::ActionState::SUCCEEDED && q.options.observationIntervalUs == 2700000 &&
          q.observations >= 2 && q.servicedUs < c.deadlineUs);
    CHECK(!r->one.velocityNeedsStop() && wordsFrom(*r, first, 1, 0x000b) == 1);
    const std::string text = r->dump();
    CHECK(has(text, "TRIAL_PLAN route=velocity node=1 trial=") &&
          has(text, " dur=12000 interval=5000 deadline=20000 kind=2 probe=0 reverse=0 si=2700\n"));
}
std::string acknowledgeLine(unsigned node, uint32_t& trial, unsigned attended = 1) {
    return "k" + std::to_string(node) + "," + id(trial) + "," + std::to_string(attended);
}
// Backlog S19, protocol 21: `Tk` retires the fence a velocity run's failed own quick stop left, on two
// fresh reads of a released, still drive that is neither switched on nor enabled. Runs 382 to 385 and 395
// to 398 each needed a guarded MCU reset for it. Anything else ends PREREQUISITE before the session is
// asked; the route never writes, counts no motion and keeps faultBlocked().
void testAcknowledgeStandstill() {
    scenario = "acknowledge-standstill-parse";
    E::RoutePlan p;
    const std::string good = "k2,5,1";
    CHECK(E::parseRouteCommand(good.data(), good.size(), p) && p.kind == E::RouteKind::ACKNOWLEDGE_STANDSTILL &&
          p.node == 2 && p.trial == 5 && p.attended && !p.replaceBackup && !p.acknowledgeFault);
    CHECK(std::strcmp(E::routeName(E::RouteKind::ACKNOWLEDGE_STANDSTILL), "acknowledge-standstill") == 0);
    // The optional last field acknowledgeFault (2026-12-10, A3): 0 is the plain acknowledgment, 1 also asks
    // for the fault fence's.
    for (unsigned fault = 0; fault < 2; ++fault) {
        const std::string text = "k2,5,1," + std::to_string(fault);
        E::RoutePlan q;
        CHECK(E::parseRouteCommand(text.data(), text.size(), q) && q.kind == E::RouteKind::ACKNOWLEDGE_STANDSTILL &&
              q.acknowledgeFault == (fault != 0) && !q.replaceBackup && E::routePlanValid(q));
    }
    for (const char* text : {"k2,5", "k2,5,2", "k2,5,1,2", "k2,5,1,1,0", "k2,5,0,1x"}) {
        E::RoutePlan untouched;
        CHECK(!E::parseRouteCommand(text, std::strlen(text), untouched) &&
              untouched.kind == E::RouteKind::NONE);
    }
    // acknowledgeFault is ACKNOWLEDGE_STANDSTILL's alone, as replaceBackup is RESTORE's.
    E::RoutePlan other;
    const std::string service = "A2,5";
    CHECK(E::parseRouteCommand(service.data(), service.size(), other) && E::routePlanValid(other));
    other.acknowledgeFault = true;
    CHECK(!E::routePlanValid(other));
    scenario = "acknowledge-standstill";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    releasedModeThree(d);
    d.staleWord = 0x000b; // The run's own 000B is acknowledged and the shaft keeps turning.
    uint32_t trial = 0;
    qualified(*r, trial);
    VelocitySpec quick;
    quick.kind = 2;
    quick.duration = 11500;
    quick.deadline = 20000;
    const E::RouteRecord& run = r->run(velocityLine(1, trial, quick));
    CHECK(run.failure == E::RouteFailure::ACTION && r->one.velocityNeedsStop() && !r->one.faultBlocked());
    const unsigned motion = r->route.motionAdmissions();
    r->release();
    CHECK(std::strcmp(r->start(acknowledgeLine(1, trial, 0)), "unattended") == 0);
    const size_t first = r->driver.requests.size();
    // Still enabled and turning: refused on the first condition each read fails, nothing asked.
    const E::RouteRecord& turning = r->run(acknowledgeLine(1, trial));
    CHECK(turning.failure == E::RouteFailure::PREREQUISITE && std::strcmp(turning.why, "unreleased") == 0);
    CHECK(turning.checkPresent && !turning.checkPassed && turning.firstPresent && turning.terminalCount == 18);
    CHECK(turning.standstillBefore == 0xff && turning.standstillAfter == 0xff && !turning.standstillAcknowledged);
    CHECK(r->one.velocityNeedsStop() && r->downloadsFrom(first) == 0);
    r->release();
    // The drive stopped and released as trial 1370's did: 2100 0015 with the running latch, 6041 C050.
    d.spins = false;
    d.velocity = 0;
    d.monitor = 0x0015;
    d.status = 0xc050;
    struct Case {
        const char* why;
        void (*drive)(Drive&);
    };
    const Case cases[] = {
        {"status", [](Drive& f) { f.status = 0xc054; }},  // Operation enabled.
        {"status", [](Drive& f) { f.status = 0x8033; }},  // Switched on.
        {"unreleased", [](Drive& f) { f.monitor = 0x0005; }},
        {"velocity", [](Drive& f) { f.velocity = -3; }},  // 606C -3, as six night soak stop reads showed.
        {"position", [](Drive& f) { f.drift = 1; }},       // 6064 moves between the two reads.
    };
    for (const Case& k : cases) {
        Drive saved = d;
        k.drive(d);
        const E::RouteRecord& refused = r->run(acknowledgeLine(1, trial));
        if (std::strcmp(refused.why, k.why) != 0)
            std::fprintf(stderr, "acknowledge %s: why=%s\n", k.why, refused.why);
        CHECK(refused.failure == E::RouteFailure::PREREQUISITE && std::strcmp(refused.why, k.why) == 0);
        CHECK(refused.standstillBefore == 0xff && !refused.standstillAcknowledged);
        CHECK(r->one.velocityNeedsStop() && r->downloadsFrom(first) == 0);
        r->release();
        d = saved;
    }
    const E::RouteRecord& done = r->run(acknowledgeLine(1, trial));
    if (done.failure != E::RouteFailure::NONE)
        std::fprintf(stderr, "%s", r->dump().c_str());
    CHECK(done.failure == E::RouteFailure::NONE && done.checkPassed && done.standstillAcknowledged);
    CHECK(done.standstillBefore == 0x02 && done.standstillAfter == 0x00);
    CHECK(!r->one.velocityNeedsStop() && !r->one.moveFenced() && !r->one.homeNeedsStop() && !r->one.faultBlocked());
    CHECK(r->downloadsFrom(first) == 0 && r->route.motionAdmissions() == motion && done.motionTotal == motion &&
          done.caseCount == 0);
    const std::string text = r->dump();
    char plan[96];
    std::snprintf(plan, sizeof plan, "TRIAL_PLAN route=acknowledge-standstill node=1 trial=%lu attended=1\n",
                  static_cast<unsigned long>(done.plan.trial));
    CHECK(has(text, plan) && has(text, "TRIAL_STANDSTILL before=02 acknowledged=1 after=00 fault=0\n"));
    CHECK(has(text, "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0015 6041=c050 6061=03 "));
    r->release();
    // Nothing left to retire: the same reads acknowledge again and change nothing.
    const E::RouteRecord& again = r->run(acknowledgeLine(1, trial));
    CHECK(again.failure == E::RouteFailure::NONE && again.standstillBefore == 0 && again.standstillAfter == 0);
    CHECK(r->downloadsFrom(first) == 0);
    r->release();
}
// HOME: the reads requestHome consumes, then its refusal before any write; no motion weight.
void testHome() {
    scenario = "home-fresh";
    std::unique_ptr<Rig> f(new Rig);
    documentedInputs(f->driver.drives[0]);
    uint32_t trial = 0;
    CHECK(std::strcmp(f->start(homeLine(1, trial, 24, 0)), "unattended") == 0);
    // With no latest controlword the session refuses before the library judges anything.
    const E::RouteRecord& fresh = f->run(homeLine(1, trial));
    CHECK(fresh.failure == E::RouteFailure::REFUSED && std::strcmp(fresh.why, "home") == 0);
    CHECK(fresh.statusPresent && fresh.statusCode == 1 && fresh.statusDetail == 3 &&
          std::strstr(fresh.statusMessage, "latest controlword"));
    CHECK(fresh.motionTotal == 0 && fresh.caseCount == 1 && f->downloadsFrom(0) == 0 && fresh.terminalCount == 29);
    f->release();
    // Three per route and node, never motion; node 2 has its own row.
    for (unsigned i = 0; i < 2; ++i) {
        CHECK(f->run(homeLine(1, trial)).failure == E::RouteFailure::REFUSED);
        f->release();
    }
    CHECK(std::strcmp(f->start(homeLine(1, trial)), "budget") == 0 && f->route.motionAdmissions() == 0);
    // A lost reply ends the reads: requestHome is never called, and nothing is written.
    f->driver.drives[1].silentIndex = 0x2400;
    const E::RouteRecord& lost = f->run(homeLine(2, trial));
    CHECK(lost.failure == E::RouteFailure::SERVICE && !lost.statusPresent && lost.caseCount == 1);
    CHECK(f->downloadsFrom(0) == 0);
    for (unsigned method : {17u, 18u, 24u, 29u}) {
        scenario = "home-method";
        std::unique_ptr<Rig> r(new Rig);
        documentedInputs(r->driver.drives[0]);
        trial = 0;
        enabled(*r, trial);
        const size_t first = r->driver.requests.size();
        const E::RouteRecord& h = r->run(homeLine(1, trial, method));
        CHECK(h.failure == E::RouteFailure::REFUSED && std::strcmp(h.why, "home") == 0 && !h.homeAdmitted);
        // The library's first refusal after the method: the closed qualification gate.
        CHECK(h.statusCode == 3 && h.statusDetail == 7 &&
              std::strcmp(h.statusMessage, "homing needs exact selected-firmware qualification") == 0);
        size_t at = first;
        expectUploads(*r, at, 1, IDENTITY, 9);
        expectUploads(*r, at, 1, IO_INPUTS, 9);
        expectUploads(*r, at, 1, FULL, 9);
        const Address driver[] = {{0x2200, 0}, {0x2201, 0}};
        expectUploads(*r, at, 1, driver, 2);
        CHECK(at == r->driver.requests.size() && r->downloadsFrom(first) == 0 && h.terminalCount == 29);
        CHECK(h.homeIdentity && h.homeDriverPresent && h.groupPresent[0] && h.ioFunctions[0][0] == 1 &&
              h.ioFunctions[0][1] == 2 && h.ioFunctions[0][2] == 3 && h.last.logicalInputs == 0xa580);
        CHECK(h.motionTotal == 2 && h.caseCount == 1 && !r->one.homeActive() && !r->one.homeNeedsStop());
        CHECK(r->one.homeAction().state == M::ActionState::EMPTY && r->route.motionAdmissions() == 2);
        const std::string text = r->dump();
        CHECK(has(text, ("TRIAL_PLAN route=home node=1 trial=3 attended=1 method=" + std::to_string(method) +
                         " search=60 creep=6 ramp=200 offset=0\n").c_str()));
        CHECK(has(text, "TRIAL_IO which=0 present=1 entries=8 polarity=0000 di0=0001 di1=0002 di2=0003 di3=0000 "));
        CHECK(has(text, ("TRIAL_HOME method=" + std::to_string(method) +
                         " gate=0 identity=1 io=1 state=1 driver=1 2101=a580 2200=0000 2201=03e8 admitted=0\n")
                            .c_str()));
        CHECK(has(text, "TRIAL_STATUS code=3 detail=7; homing needs exact selected-firmware qualification\n"));
    }
}
// The attended procedure of docs/reports/bench_closure_18_33/velocity_homing_procedure.md, in order, on
// this fake: per node a readiness read, mode 1, the enable, a quick stop from its 000F, HOME, MODE_THREE
// and VELOCITY. Twelve motion admissions in one boot; HOME weighs none. This fake chooses every report.
void testVelocityHomePlan() {
    scenario = "velocity-home-plan";
    std::unique_ptr<Rig> r(new Rig);
    for (unsigned node = 1; node <= 2; ++node) {
        Drive& d = r->driver.drives[node - 1];
        d.releaseWords = d.spins = true;
        d.releasePattern = true; // The measured released pattern after 000B (8050), which a mode select needs.
        documentedInputs(d);
    }
    // Trials 1001 and 1002: both sessions first, as the procedure allocates them.
    uint32_t trial = 1000;
    CHECK(r->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
    r->release();
    CHECK(r->run("A2," + id(trial)).failure == E::RouteFailure::NONE);
    r->release();
    const unsigned methods[2][2] = {{24, 29}, {17, 18}};
    for (unsigned node = 1; node <= 2; ++node) {
        Drive& d = r->driver.drives[node - 1];
        const std::string n = std::to_string(node);
        // mode1 and enable (1003, 1004 / 1010, 1011), with the procedure's values.
        CHECK(r->run("M" + n + "," + id(trial) + ",1,5,500").failure == E::RouteFailure::NONE);
        r->release();
        r->heartbeat(node);
        CHECK(r->run("E" + n + "," + id(trial) + ",1,1,1,32823,5000,120,10000,900").failure == E::RouteFailure::NONE);
        r->release();
        const E::RouteRecord& q = r->run("S" + n + "," + id(trial) + ",1,2,2000,0,250");
        CHECK(q.failure == E::RouteFailure::NONE && q.stopPathRequested == uint8_t(E::StopPath::CONFIRMED));
        CHECK((d.status & L::STATUS_LOW_BITS) == 0 && (d.monitor & L::MONITOR_RELEASED)); // This fake's release.
        r->release();
        for (unsigned method : methods[node - 1]) {
            const E::RouteRecord& h = r->run(homeLine(node, trial, method));
            CHECK(h.failure == E::RouteFailure::REFUSED && h.statusDetail == 7 && !h.homeAdmitted);
            r->release();
        }
        const size_t before = r->driver.requests.size();
        CHECK(r->run(modeThreeLine(node, trial, 2, 500)).failure == E::RouteFailure::NONE && d.mode == 3);
        CHECK(downloads(*r, before, node).size() == 1);
        r->release();
        VelocitySpec spec;
        CHECK(trial + 1 == (node == 1 ? 1009u : 1016u));
        spec.record = trial + 1; // The trial's own number: its record is this experiment.
        const E::RouteRecord& v = r->run(velocityLine(node, trial, spec));
        if (v.failure != E::RouteFailure::NONE)
            std::fprintf(stderr, "%s", r->dump().c_str());
        CHECK(v.failure == E::RouteFailure::NONE && v.motionTotal == 6u * node && v.terminalCount <= 118);
        CHECK(r->session(node).velocityAction().state == M::ActionState::SUCCEEDED);
        r->release();
    }
    CHECK(r->route.motionAdmissions() == 12);
    // The final reads (1017, 1018) record each node halted and enabled in mode 3 on this fake.
    for (unsigned node = 1; node <= 2; ++node) {
        const E::RouteRecord& a = r->run("A" + std::to_string(node) + "," + id(trial));
        CHECK(a.failure == E::RouteFailure::NONE && a.last.mode == 3 && !(a.last.monitor & L::MONITOR_RELEASED));
        r->release();
    }
    CHECK(trial == 1018);
    CHECK(std::strcmp(r->start(modeThreeLine(1, trial)), "budget") == 0);
    // HOME weighs no motion, so a third is still admitted on node 1; a fourth is over its own cap.
    CHECK(r->run(homeLine(1, trial)).failure == E::RouteFailure::REFUSED);
    r->release();
    CHECK(std::strcmp(r->start(homeLine(1, trial)), "budget") == 0);
}
// ------------------------------------------------------------- S15: closing route sessions, grants
// main.cpp's K and H counters (acquisition, pdoGrant) as it continues them before each K or H line: from
// the channel's last experimental grant, which a route may have drawn from its own higher range.
struct MainCounters {
    uint32_t acquisition = 1, pdoGrant[2] = {10000, 10000};
    void follow(const Rig& r, unsigned node) {
        uint32_t grant = 0, operation = 0;
        CHECK(r.services.lastExperiment(uint8_t(node - 1), grant, operation));
        if (pdoGrant[node - 1] < grant)
            pdoGrant[node - 1] = grant;
        if (acquisition < operation)
            acquisition = operation;
    }
    E::CommunicationBenchRequest reads(const Rig& r, unsigned node) const {
        E::CommunicationBenchRequest k;
        k.id = acquisition + 1;
        k.node = uint8_t(node);
        k.firstGrant = pdoGrant[node - 1] + 1;
        k.deadlineUs = r.console.now + 15000000;
        return k;
    }
    E::HeartbeatBenchRequest heartbeat(const Rig& r, unsigned node) const {
        E::HeartbeatBenchRequest h;
        h.id = acquisition + 1;
        h.node = uint8_t(node);
        h.producerTimeRaw = 1000;
        h.firstGrant = pdoGrant[node - 1] + 1;
        h.deadlineUs = r.console.now + 5000000;
        return h;
    }
};
// The K line as main.cpp runs it, to its terminal and release.
E::CommunicationBenchFailure runReads(Rig& r, MainCounters& m, unsigned node) {
    m.follow(r, node);
    const char* refusal = r.comm.begin(m.reads(r, node), r.console.now);
    if (refusal)
        std::fprintf(stderr, "K refused: %s\n", refusal);
    CHECK(!refusal);
    m.acquisition += 18;
    m.pdoGrant[node - 1] += 95;
    for (unsigned i = 0; i < 40000 && !r.comm.record()->terminal; ++i)
        r.turn();
    const E::CommunicationBenchRecord& k = *r.comm.record();
    CHECK(k.terminal);
    const E::CommunicationBenchFailure failure = k.failure;
    if (failure == E::CommunicationBenchFailure::NONE)
        CHECK(k.published == 18 && k.terminalCount == 95 && k.grants >= 89);
    r.turns(5);
    CHECK(r.comm.release() && !r.comm.record());
    return failure;
}
// The H line likewise; this fake's 1017:00 must read raw 0.
E::HeartbeatBenchFailure runCommission(Rig& r, MainCounters& m, unsigned node) {
    m.follow(r, node);
    const char* refusal = r.commission.begin(m.heartbeat(r, node), r.console.now);
    if (refusal)
        std::fprintf(stderr, "H refused: %s\n", refusal);
    CHECK(!refusal);
    m.acquisition += 2;
    m.pdoGrant[node - 1] += 3;
    for (unsigned i = 0; i < 40000 && !r.commission.record()->terminal; ++i)
        r.turn();
    CHECK(r.commission.record()->terminal);
    const E::HeartbeatBenchFailure failure = r.commission.record()->failure;
    r.turns(5);
    CHECK(r.commission.release() && !r.commission.record());
    return failure;
}
uint8_t closeAll(Rig& r, const char* expected = nullptr) {
    uint8_t closed = 0xff;
    const char* refusal = r.route.closeSessions(closed);
    if ((refusal == nullptr) != (expected == nullptr) || (refusal && std::strcmp(refusal, expected)))
        std::fprintf(stderr, "close: %s, expected %s\n", refusal ? refusal : "closed", expected ? expected : "closed");
    CHECK((refusal == nullptr) == (expected == nullptr) && (!refusal || std::strcmp(refusal, expected) == 0));
    return closed;
}
std::string sessionsLine(const Rig& r, const char* refusal, uint8_t closed) {
    char out[192];
    CHECK(E::formatSessionsLine(&r.route, refusal, closed, out, sizeof out));
    return out;
}
// A refusal word, null-safe: an admitted request (null) is never a refusal.
bool refusedAs(const char* got, const char* word) { return got && std::strcmp(got, word) == 0; }
bool reserved(Rig& r, unsigned node) {
    O::SequenceId held;
    return r.firmware.owner().findSequence(r.services.channel(uint8_t(node - 1))->binding, held);
}
// The close: refused while a record is held or a session has work in flight or an unread result, a
// close itself sends nothing, and it returns the owner reservation.
void testCloseRefusals() {
    scenario = "close-refusals";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    r->turns(3);
    // Nothing open: a close with nothing to do.
    CHECK(closeAll(*r) == 0 && !r->one.isOpen() && !r->two.isOpen());
    CHECK(sessionsLine(*r, nullptr, 0) ==
          "SESSIONS closed node1=0 node2=0 kept1=00 kept2=00 motion=0; nothing sent; latest controlwords dropped; "
          "fences, trials and caps kept\n");
    // An active route, then its terminal record before release: refused, and the route goes on.
    CHECK(!r->start("A1," + id(trial)));
    r->turns(4);
    CHECK(r->route.active() && closeAll(*r, "record") == 0 && r->one.isOpen());
    finishRoute(*r);
    CHECK(r->route.record()->failure == E::RouteFailure::NONE);
    CHECK(closeAll(*r, "record") == 0 && r->one.isOpen() && reserved(*r, 1));
    CHECK(sessionsLine(*r, "record", 0) ==
          "SESSIONS refused reason=record node1=0 node2=0; nothing sent, nothing else changed\n");
    r->release();
    // Work admitted through the session and in flight, then its unread result: refused both times.
    const uint32_t operation = r->one.beginOperation(r->console.now + 1000000, r->console.now);
    CHECK(operation);
    C::SdoTransfer t;
    t.channel = r->services.channel(0) ? *r->services.channel(0) : C::SdoChannel();
    t.operation = operation;
    t.request = t.step = 1;
    t.index = 0x1000;
    t.size = 4;
    t.readEffect = C::SdoReadEffect::ACCEPTED_UNQUALIFIED;
    t.deadlineUs = r->console.now + 1000000;
    t.responseTimeoutUs = 250000;
    CHECK(r->one.admitPrepared(t, r->console.now) == O::BusAdmission::ACCEPTED);
    CHECK(closeAll(*r, "busy") == 0 && r->one.isOpen());
    r->turns(10);
    CHECK(r->one.busy() && closeAll(*r, "busy") == 0 && r->one.isOpen());
    C::SdoCompletion done;
    CHECK(r->one.settle(done) && done.outcome == C::SdoOutcome::SUCCESS);
    // Idle now: node 1 closes, its reservation returns, and nothing is sent then or afterwards.
    const size_t sent = r->driver.requests.size();
    CHECK(closeAll(*r) == 1 && !r->one.isOpen() && !reserved(*r, 1) && !r->one.latestControl());
    r->turns(200);
    CHECK(r->driver.requests.size() == sent);
    CHECK(sessionsLine(*r, nullptr, 1) ==
          "SESSIONS closed node1=1 node2=0 kept1=00 kept2=00 motion=0; nothing sent; latest controlwords dropped; "
          "fences, trials and caps kept\n");
    // Closed is closed: a second close has nothing to do. The trial identity still rises.
    CHECK(closeAll(*r) == 0);
    CHECK(std::strcmp(r->start("A1,1"), "trial") == 0 && r->driver.requests.size() == sent);
    // The next route reopens the same session object on a new reservation.
    CHECK(r->run("A1," + id(trial)).failure == E::RouteFailure::NONE && r->one.isOpen() && reserved(*r, 1));
    r->release();
    char tiny[16];
    CHECK(!E::formatSessionsLine(&r->route, nullptr, 1, tiny, sizeof tiny) && !tiny[0]);
    char none2[96];
    CHECK(E::formatSessionsLine(nullptr, "none", 0, none2, sizeof none2) &&
          std::strcmp(none2, "SESSIONS refused reason=none node1=0 node2=0; nothing sent, nothing else changed\n") == 0);
}
// What a close drops and keeps: the latest controlword goes, so HOME refuses as after an MCU restart; the
// write history, mode record, trial identity, caps and counters stay with the session and route objects.
void testBorrowedRecordArena() {
    scenario = "borrowed-record-arena";
    std::unique_ptr<Rig> r(new Rig);
    typedef std::aligned_storage<(sizeof(E::RouteRecord) > sizeof(E::AcquisitionRecord)
                                     ? sizeof(E::RouteRecord) : sizeof(E::AcquisitionRecord)),
                                (alignof(E::RouteRecord) > alignof(E::AcquisitionRecord)
                                     ? alignof(E::RouteRecord) : alignof(E::AcquisitionRecord))>::type Storage;
    std::unique_ptr<Storage> bytes(new Storage);
    E::BenchArena arena;
    arena.adopt(bytes.get(), sizeof *bytes);
    CHECK(r->route.bindRecordStorage(nullptr));
    CHECK(refusedAs(r->start("A1,21"), "memory"));
    CHECK(!r->route.bindRecordStorage(reinterpret_cast<E::RouteRecord*>(&r->route)));
    CHECK(!r->route.bindRecordStorage(reinterpret_cast<E::RouteRecord*>(&r->firmware)));
    CHECK(!r->route.bindRecordStorage(reinterpret_cast<E::RouteRecord*>(&r->services)));
    CHECK(!r->route.bindRecordStorage(reinterpret_cast<E::RouteRecord*>(&r->one)));
    CHECK(!r->route.bindRecordStorage(reinterpret_cast<E::RouteRecord*>(&r->routeWork)));
    E::RouteRecord* route = arena.acquire<E::RouteRecord>(1, true);
    CHECK(route && r->route.bindRecordStorage(route));
    CHECK(!r->start("A1,21"));
    CHECK(r->route.record() == route && r->route.bindRecordStorage(route));
    CHECK(!r->route.bindRecordStorage(nullptr) && !r->route.bindRecordStorage(&r->routeStorage));
    CHECK(!arena.acquire<E::AcquisitionRecord>(2, !r->route.record()));
    finishRoute(*r);
    const uint32_t terminals = route->terminalCount;
    CHECK(terminals && !r->route.bindRecordStorage(nullptr));
    CHECK(!arena.acquire<E::AcquisitionRecord>(2, !r->route.record()));
    CHECK(route->terminalCount == terminals && route->plan.trial == 21 && arena.kind() == 1);
    r->release();
    CHECK(r->route.bindRecordStorage(nullptr));
    E::AcquisitionRecord* acquisition = arena.acquire<E::AcquisitionRecord>(2, !r->route.record());
    CHECK(acquisition && static_cast<void*>(acquisition) == static_cast<void*>(route));
    CHECK(r->firmware.evidence().bindRecordStorage(acquisition));
    CHECK(!r->firmware.evidence().record() && !r->route.record() && r->route.attached(1));
    r->turns(10); // Detached idle route never touches the other live type in the shared block.
    CHECK(r->firmware.evidence().bindRecordStorage(nullptr));
    route = arena.acquire<E::RouteRecord>(1, true);
    CHECK(route && r->route.bindRecordStorage(route));
    CHECK(refusedAs(r->start("A1,21"), "trial"));
    CHECK(r->run("A1,22").plan.trial == 22);
    r->release();
    CHECK(r->route.bindRecordStorage(nullptr));
}
void testCloseKeepsHistory() {
    scenario = "close-keeps-history";
    std::unique_ptr<Rig> r(new Rig);
    documentedInputs(r->driver.drives[0]);
    uint32_t trial = 0;
    enabled(*r, trial);
    CHECK(r->route.motionAdmissions() == 2);
    // With the session's acknowledged 000F the library judges the request: its closed gate refuses.
    const E::RouteRecord& before = r->run(homeLine(1, trial));
    CHECK(before.failure == E::RouteFailure::REFUSED && before.statusCode == 3 && before.statusDetail == 7);
    r->release();
    // Rebinding a different caller-owned record changes no persistent control/history state.
    std::unique_ptr<E::RouteRecord> other(new E::RouteRecord);
    const C::SdoCompletion* latest = r->one.latestControl();
    CHECK(latest && r->route.bindRecordStorage(nullptr) && r->route.bindRecordStorage(other.get()));
    CHECK(r->one.latestControl() == latest && r->route.motionAdmissions() == 2);
    // Backlog S34, runs 101 to 106: with the enable's 000F latest the close is refused before anything
    // closes, so the regular stop stays possible. No fence is needed for that. Nothing is sent.
    CHECK(r->one.closeDropsStopEvidence());
    const size_t refusedAt = r->driver.requests.size();
    CHECK(closeAll(*r, "stop") == 0 && r->one.isOpen() && reserved(*r, 1) && r->one.latestControl() == latest);
    CHECK(sessionsLine(*r, "stop", 0) ==
          "SESSIONS refused reason=stop node1=0 node2=0; nothing sent, nothing else changed\n");
    r->turns(100);
    CHECK(r->driver.requests.size() == refusedAt && r->route.kept(1) == E::KEPT_WRITTEN);
    // The stop the refusal kept: a QUICK_STOP from that 000F on the confirmed path. Its 000B is no stop's
    // predecessor, so the close then goes through.
    const E::RouteRecord& stop = r->run("S1," + id(trial) + ",1,2,2000,0,200");
    CHECK(stop.failure == E::RouteFailure::NONE && stop.stopRequested &&
          stop.stopPathRequested == uint8_t(E::StopPath::CONFIRMED));
    CHECK(wordsFrom(*r, refusedAt, 1, 0x000b) == 1 && r->downloadsFrom(refusedAt) == 1);
    r->release();
    CHECK(r->one.latestControl() && r->one.latestControl()->transfer.data[0] == 0x0b &&
          !r->one.closeDropsStopEvidence());
    const unsigned motions = r->route.motionAdmissions();
    const size_t sent = r->driver.requests.size();
    CHECK(closeAll(*r) == 1 && !r->one.latestControl() && !reserved(*r, 1));
    CHECK(r->route.kept(1) == E::KEPT_WRITTEN && r->route.kept(2) == 0);
    CHECK(sessionsLine(*r, nullptr, 1) ==
          "SESSIONS closed node1=1 node2=0 kept1=20 kept2=00 motion=" + std::to_string(motions) +
              "; nothing sent; latest controlwords dropped; fences, trials and caps kept\n");
    r->turns(100);
    CHECK(r->driver.requests.size() == sent);
    // Every route that needs the latest word refuses before anything is sent, as after an MCU restart;
    // the enable refuses on the kept history. Mode 1 keeps no history rule since prompt 57: the library
    // judges its fresh report (testModeSelectWithoutHistory).
    CHECK(std::strcmp(r->start(position(1, trial, 0, 16)), "control") == 0);
    CHECK(std::strcmp(r->start(rearm(1, trial)), "control") == 0);
    CHECK(std::strcmp(r->start(move(1, trial)), "control") == 0);
    CHECK(std::strcmp(r->start("E1," + id(trial) + ",1,1,1,32823,5000,120,10000,900"), "history") == 0);
    CHECK(r->driver.requests.size() == sent && r->route.motionAdmissions() == motions);
    // HOME reopens the session and now refuses on the missing controlword, never reserved.
    const E::RouteRecord& after = r->run(homeLine(1, trial));
    CHECK(after.failure == E::RouteFailure::REFUSED && std::strcmp(after.why, "home") == 0);
    CHECK(after.statusCode == 1 && after.statusDetail == 3 && std::strstr(after.statusMessage, "latest controlword"));
    CHECK(after.caseCount == 2 && after.terminalCount == 29 && r->downloadsFrom(sent) == 0);
    r->release();
    // The per-boot caps keep counting across closes: the third HOME on node 1 is the last.
    CHECK(closeAll(*r) == 1);
    CHECK(r->run(homeLine(1, trial)).caseCount == 3);
    r->release();
    CHECK(closeAll(*r) == 1);
    CHECK(std::strcmp(r->start(homeLine(1, trial)), "budget") == 0 && r->route.motionAdmissions() == motions);
    CHECK(std::strcmp(r->start("A1,2"), "trial") == 0);
}
// Backlog S34 with velocity fences (runs 068 to 077 of 2026-12-05). The close keys on the latest word,
// not on the fence: it is refused while that word is one a regular stop can follow, even where this
// mode reviews no stop from it, and allowed where none can follow, which no close changes.
void testCloseKeepsStopEvidence() {
    // The run's own HALT was acknowledged and the shaft kept turning: the run needs a checked stop and
    // 010F is latest. The close is refused, conservatively: mode 3 reviews a stop only from a running
    // 000F, so the regular stop is refused too. The best-effort stop withdraws the word; then it closes.
    scenario = "close-after-own-halt";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    releasedModeThree(d);
    d.staleWord = 0x010f; // Acknowledged, and the shaft keeps turning: no stop check sees it end.
    uint32_t trial = 0;
    qualified(*r, trial);
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& run = r->run(velocityLine(1, trial));
    const L::VelocityContext& v = r->one.velocityAction();
    CHECK(run.failure == E::RouteFailure::ACTION && v.state == M::ActionState::FAILED && v.needsStop);
    CHECK(v.stopExecution == M::ActionExecution::ACKNOWLEDGED && v.completion == M::ActionCompletion::NOT_OBSERVED);
    CHECK(r->one.velocityNeedsStop() && wordsFrom(*r, first, 1, 0x010f) == 1 && wordsFrom(*r, first, 1, 0x000b) == 0);
    CHECK(r->one.latestControl() && r->one.latestControl()->transfer.data[0] == 0x0f &&
          r->one.latestControl()->transfer.data[1] == 0x01);
    r->release();
    CHECK(r->one.closeDropsStopEvidence());
    const size_t sent = r->driver.requests.size();
    const C::SdoCompletion* latest = r->one.latestControl();
    CHECK(closeAll(*r, "stop") == 0 && r->one.isOpen() && reserved(*r, 1) && r->one.latestControl() == latest);
    r->turns(100);
    CHECK(r->driver.requests.size() == sent && r->route.kept(1) == (E::KEPT_VELOCITY_STOP | E::KEPT_WRITTEN));
    const E::RouteRecord& regular = r->run("S1," + id(trial) + ",1,2,2000,0,200");
    CHECK(regular.failure == E::RouteFailure::REFUSED && regular.statusCode == 1 && regular.statusDetail == 3 &&
          std::strstr(regular.statusMessage, "no reviewed stop transition") && r->downloadsFrom(sent) == 0);
    r->release();
    CHECK(r->one.latestControl() == latest && closeAll(*r, "stop") == 0);
    const E::RouteRecord& effort = r->run("S1," + id(trial) + ",1,2,2000,3000,500");
    CHECK(effort.stopPathRequested == uint8_t(E::StopPath::BEST_EFFORT) && wordsFrom(*r, sent, 1, 0x000b) == 1);
    r->release();
    // A best-effort stop proves nothing: the fence stays, and the close loses nothing a stop needs now.
    CHECK(r->one.velocityNeedsStop() && !r->one.closeDropsStopEvidence());
    const size_t closedAt = r->driver.requests.size();
    CHECK(closeAll(*r) == 1 && !r->one.isOpen() && !reserved(*r, 1) && !r->one.latestControl());
    CHECK(r->route.kept(1) == (E::KEPT_VELOCITY_STOP | E::KEPT_WRITTEN));
    r->turns(100);
    CHECK(r->driver.requests.size() == closedAt);

    // Runs 068 to 077: the run's own stop was the QUICK_STOP. Its 000B left, the shaft kept turning, and
    // the run needs a checked stop that no regular stop can give, before or after a close (no stop
    // follows 000B). The close drops nothing a stop needs, so it is allowed; the fence stays for the
    // best-effort route, the independent cutoff or an MCU restart (the remaining part of S34).
    scenario = "close-after-own-quick-stop";
    std::unique_ptr<Rig> q(new Rig);
    releasedModeThree(q->driver.drives[0]);
    q->driver.drives[0].staleWord = 0x000b;
    trial = 0;
    qualified(*q, trial);
    VelocitySpec quick;
    quick.kind = 2;
    // S19: a QUICK_STOP needs its stop interval and fifteen service budgets after due.
    quick.duration = 11500;
    quick.deadline = 20000;
    const E::RouteRecord& own = q->run(velocityLine(1, trial, quick));
    CHECK(own.failure == E::RouteFailure::ACTION && q->one.velocityNeedsStop());
    CHECK(q->one.latestControl() && q->one.latestControl()->transfer.data[0] == 0x0b);
    q->release();
    const size_t before = q->driver.requests.size();
    const E::RouteRecord& refused = q->run("S1," + id(trial) + ",1,2,2000,0,200");
    CHECK(refused.failure == E::RouteFailure::REFUSED && refused.statusCode == 1 && refused.statusDetail == 3 &&
          std::strstr(refused.statusMessage, "unsuitable QUICK_STOP predecessor") && q->downloadsFrom(before) == 0);
    q->release();
    CHECK(!q->one.closeDropsStopEvidence() && closeAll(*q) == 1 && q->one.velocityNeedsStop());
    CHECK(q->route.kept(1) == (E::KEPT_VELOCITY_STOP | E::KEPT_WRITTEN) && q->downloadsFrom(before) == 0);
    // After the close the same stop is refused for the missing word instead, as run 077 was.
    const E::RouteRecord& closedStop = q->run("S1," + id(trial) + ",1,2,2000,0,200");
    CHECK(closedStop.failure == E::RouteFailure::REFUSED && closedStop.statusCode == 1 &&
          closedStop.statusDetail == 3 && std::strstr(closedStop.statusMessage, "acknowledged controlword history") &&
          q->downloadsFrom(before) == 0 && q->one.velocityNeedsStop());
    q->release();
}
// A drive-fault fence survives the close: the reopened session refuses the counter zero the same way.
void testCloseKeepsFaultFence() {
    scenario = "close-keeps-fault-fence";
    std::unique_ptr<Rig> r(new Rig);
    r->driver.drives[0].statusBits = true;
    r->driver.drives[0].travelReads = 40;
    uint32_t trial = 0;
    enabled(*r, trial);
    const size_t first = r->driver.requests.size();
    CHECK(!r->start(move(1, trial)));
    // The EMCY comes with the last parameter's reply, before the trigger admitted on it is handed over.
    for (unsigned i = 0; i < 20000 && r->downloadsFrom(first) < 4; ++i)
        r->turn();
    CHECK(r->one.moveAction().phase == L::MovePhase::PARAMETERS);
    M::Frame emcy = frame(0x81, 8);
    emcy.data[0] = 0x10;
    emcy.data[1] = 0xff;
    r->driver.push(emcy);
    finishRoute(*r);
    r->turns(500);
    CHECK(r->route.record()->failure == E::RouteFailure::OBSERVATION && !triggerSent(*r, first));
    r->release();
    CHECK(r->one.faultBlocked());
    CHECK(closeAll(*r) == 1 && (r->route.kept(1) & E::KEPT_FAULT_BLOCK) && r->one.faultBlocked());
    const size_t sent = r->driver.requests.size();
    const E::RouteRecord& z = r->run("Z1," + id(trial) + ",1,3000,500");
    CHECK(z.failure == E::RouteFailure::REFUSED && std::strcmp(z.why, "clear") == 0 && z.statusPresent);
    CHECK(std::strstr(z.statusMessage, "drive fault") && r->downloadsFrom(sent) == 0 && r->one.faultBlocked());
    // An unconfirmed write: the 6060 reply is lost, its effect unknown. The idle session closes, and its write
    // record stays; the route stays unresolved, so neither a route nor K can reserve the node again. That
    // quarantine is reuse policy NONE (prompt 55), set here for node 1; the default policy follows below.
    scenario = "close-keeps-uncertain-write";
    std::unique_ptr<Rig> u(new Rig);
    O::SdoReuse none;
    none.policy = O::SdoReusePolicy::NONE;
    CHECK(u->firmware.owner().setSdoReuse(u->services.channel(0)->binding, none, u->console.now));
    u->driver.drives[0].silentIndex = 0x6060;
    trial = 0;
    const E::RouteRecord& m = u->run("M1," + id(trial) + ",1,3,200");
    CHECK(m.failure == E::RouteFailure::ACTION && std::strcmp(m.why, "mode") == 0);
    u->turns(400);
    u->release();
    std::unique_ptr<E::RouteRecord> changedStorage(new E::RouteRecord);
    CHECK(u->route.bindRecordStorage(nullptr) && u->route.bindRecordStorage(changedStorage.get()));
    CHECK(u->services.unresolved(0) && u->one.motionHistoryWritten());
    CHECK(closeAll(*u) == 1 && u->route.kept(1) == E::KEPT_WRITTEN && !reserved(*u, 1));
    const size_t after = u->driver.requests.size();
    // The route is refused before the session opens (AxisSession::open would succeed there with no
    // reservation): the session stays closed and nothing reserves the node.
    CHECK(refusedAs(u->start("A1," + id(trial)), "unresolved") && u->services.unresolved(0) && !reserved(*u, 1) &&
          !u->one.isOpen());
    MainCounters k;
    k.follow(*u, 1);
    CHECK(refusedAs(u->comm.begin(k.reads(*u, 1), u->console.now), "unresolved"));
    u->turns(100);
    CHECK(u->driver.requests.size() == after && u->downloadsFrom(0) == 1);
    CHECK(timeoutAbort(u->driver.requests[after - 1], 1, 0x6060) && !u->firmware.owner().stats().markers);
    // The bench image's default policy: the cleanup abort, then the owner's one marker read reopens the
    // route. The write record stays, so the session still refuses an enable; a read route is new work.
    scenario = "close-uncertain-write-resynced";
    std::unique_ptr<Rig> d(new Rig);
    d->driver.drives[0].silentIndex = 0x6060;
    trial = 0;
    CHECK(d->run("M1," + id(trial) + ",1,3,200").failure == E::RouteFailure::ACTION);
    d->turns(400);
    d->release();
    const size_t abortAt = d->driver.requests.size() - 2;
    CHECK(timeoutAbort(d->driver.requests[abortAt], 1, 0x6060) &&
          upload(d->driver.requests[abortAt + 1], 1, 0x1000));
    CHECK(!d->services.unresolved(0) && d->firmware.owner().stats().markers == 1 && d->one.motionHistoryWritten());
    // The reopening invalidated every reservation on the node, the open session's too: a route refuses
    // `reservation` until the explicit close (`x`), which sends nothing; the reopened session then reserves.
    const size_t resynced = d->driver.requests.size();
    CHECK(refusedAs(d->start("A1," + id(trial)), "reservation") && d->one.isOpen() && !reserved(*d, 1));
    d->turns(20);
    CHECK(d->driver.requests.size() == resynced && !d->route.record());
    CHECK(closeAll(*d) == 1 && d->route.kept(1) == E::KEPT_WRITTEN);
    CHECK(d->start("E1," + id(trial) + ",1,1,1,32823,5000,120,10000,900") != nullptr);
    CHECK(d->run("A1," + id(trial)).failure == E::RouteFailure::NONE && d->downloadsFrom(0) == 1);
    CHECK(d->one.motionHistoryWritten());
}
// A counter clear whose final 0 went unanswered: its 1 withdrew the coordinates and the owner's move to the
// new configuration epoch is still owed, so the close refuses. After an ordinary counter clear the
// session has moved itself, and the close and reopen stay on that epoch.
void testCloseConfigurationOwed() {
    scenario = "close-configuration-owed";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    uint32_t trial = 0;
    CHECK(r->run("M1," + id(trial) + ",1,1,200").failure == E::RouteFailure::NONE);
    r->release();
    d.silentIndex = 0x2302;
    d.silentSkip = 2; // 0 and 1 answered, the last 0 lost.
    const E::RouteRecord& z = r->run("Z1," + id(trial) + ",1,3000,500");
    CHECK(z.failure != E::RouteFailure::NONE && r->one.clearAction().coordinatesInvalidated);
    r->turns(500);
    r->release();
    CHECK(!r->one.busy() && r->one.binding().configurationGeneration == 1);
    CHECK(closeAll(*r, "configuration") == 0 && r->one.isOpen());
    CHECK(sessionsLine(*r, "configuration", 0) ==
          "SESSIONS refused reason=configuration node1=0 node2=0; nothing sent, nothing else changed\n");
    scenario = "close-after-counter";
    std::unique_ptr<Rig> ok(new Rig);
    trial = 0;
    CHECK(ok->run("M1," + id(trial) + ",1,1,200").failure == E::RouteFailure::NONE);
    ok->release();
    CHECK(ok->run("Z1," + id(trial) + ",1,3000,500").failure == E::RouteFailure::NONE);
    ok->release();
    CHECK(ok->one.binding().configurationGeneration == 2 && closeAll(*ok) == 1);
    CHECK(ok->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
    CHECK(ok->one.binding().configurationGeneration == 2);
}
// The two 2026-11-09 limits on one boot: K and H after a route and a close, then routes after K and H. Every
// producer continues above the channel's last grant (SdoClient::lastExperiment).
void testCloseThenCommission() {
    scenario = "close-then-commission";
    std::unique_ptr<Rig> r(new Rig);
    documentedInputs(r->driver.drives[0]);
    MainCounters m;
    uint32_t trial = 0;
    CHECK(r->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
    r->release();
    // The measured first limit: the open session's reservation refuses K and H, and nothing is sent.
    const size_t before = r->driver.requests.size();
    m.follow(*r, 1);
    CHECK(refusedAs(r->comm.begin(m.reads(*r, 1), r->console.now), "reserved"));
    CHECK(refusedAs(r->commission.begin(m.heartbeat(*r, 1), r->console.now), "reserved"));
    CHECK(closeAll(*r) == 1 && !reserved(*r, 1));
    // The route's grants are above main.cpp's counters: K and H from those unfollowed counters are refused
    // before they reserve or send anything, never at a first upload.
    MainCounters stale;
    CHECK(refusedAs(r->comm.begin(stale.reads(*r, 1), r->console.now), "grant"));
    CHECK(refusedAs(r->commission.begin(stale.heartbeat(*r, 1), r->console.now), "grant"));
    CHECK(!r->comm.record() && !r->commission.record() && !reserved(*r, 1) && r->driver.requests.size() == before);
    // Followed, as main.cpp follows them: all eighteen groups, then the commissioning.
    CHECK(runReads(*r, m, 1) == E::CommunicationBenchFailure::NONE);
    CHECK(r->services.setProducerInterval(0, r->services.node(0)->route, 0, r->console.now));
    const unsigned downloads = r->downloadsFrom(before);
    CHECK(runCommission(*r, m, 1) == E::HeartbeatBenchFailure::NONE);
    CHECK(r->driver.drives[0].heartbeatTime == 1000 && r->downloadsFrom(before) == downloads + 1);
    CHECK(r->services.channel(0)->binding.configurationGeneration == 2);
    // The measured second limit: a route after K and H continues above their grants. HOME's 2400 reads
    // are granted, and the fresh session has no latest controlword.
    const size_t mark = r->driver.requests.size();
    const E::RouteRecord& h = r->run(homeLine(1, trial));
    CHECK(h.failure == E::RouteFailure::REFUSED && std::strcmp(h.why, "home") == 0 && h.statusCode == 1 &&
          h.statusDetail == 3 && h.terminalCount == 29 && r->downloadsFrom(mark) == 0);
    size_t at = mark;
    expectUploads(*r, at, 1, IDENTITY, 9);
    expectUploads(*r, at, 1, IO_INPUTS, 9);
    CHECK(r->one.binding().configurationGeneration == 2);
    r->release();
    // And back once more: close, K again from the route's higher grants, then a read route.
    CHECK(closeAll(*r) == 1);
    CHECK(runReads(*r, m, 1) == E::CommunicationBenchFailure::NONE);
    CHECK(r->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
}
// Trials 903 to 906 as measured: K first in the boot, then HOME. The route's session continues above K's
// operations instead of being refused its first grant.
void testHomeAfterReads() {
    scenario = "home-after-reads";
    std::unique_ptr<Rig> r(new Rig);
    documentedInputs(r->driver.drives[0]);
    MainCounters m;
    uint32_t trial = 0;
    r->turns(3);
    CHECK(runReads(*r, m, 1) == E::CommunicationBenchFailure::NONE);
    uint32_t grant = 0, operation = 0;
    CHECK(r->services.lastExperiment(0, grant, operation) && grant > 10001 && operation > 1);
    const size_t mark = r->driver.requests.size();
    const E::RouteRecord& h = r->run(homeLine(1, trial));
    CHECK(h.failure == E::RouteFailure::REFUSED && std::strcmp(h.why, "home") == 0 && h.statusCode == 1 &&
          h.statusDetail == 3 && h.terminalCount == 29);
    size_t at = mark;
    expectUploads(*r, at, 1, IDENTITY, 9);
    expectUploads(*r, at, 1, IO_INPUTS, 9);
    for (unsigned i = 0; i < h.terminalCount; ++i)
        CHECK(h.terminals[i].operation > operation);
    // Node 2 kept its own channel's numbering: nothing of node 1's grants moved it.
    CHECK(r->services.lastExperiment(1, grant, operation) && grant == 0 && operation == 0);
}
// The bench's `y` and `z` (LinkWatch.cpp's admitExplicitMarker, which this test does not link): one explicit
// drain marker in the policy form, the first object of the binding's marker list that the owner admits, run
// to its terminal and released. Sends that one upload and nothing else. Returns whether the route reopened.
bool explicitMarker(Rig& r, unsigned node, uint32_t identity) {
    const C::SdoChannel* channel = r.services.channel(uint8_t(node - 1));
    O::SdoReuse reuse;
    M::TimingPolicy timing;
    CHECK(channel && r.firmware.owner().sdoReuse(channel->binding, reuse) &&
          r.firmware.owner().timing(channel->binding, timing));
    C::SdoTransfer marker;
    marker.channel = *channel;
    marker.direction = C::SdoDirection::UPLOAD;
    marker.readEffect = C::SdoReadEffect::ACCEPTED_UNQUALIFIED;
    marker.uploadSize = C::SdoUploadSize::EXACT;
    marker.allowSegmentedUpload = false;
    marker.responseTimeoutUs = reuse.markerResponseTimeoutUs ? reuse.markerResponseTimeoutUs : timing.responseTimeoutUs;
    marker.deadlineUs = r.console.now + M::serviceBudgetUs(marker.responseTimeoutUs);
    marker.operation = marker.request = marker.step = identity;
    O::RequestId id;
    O::BusAdmission admitted = O::BusAdmission::INVALID;
    for (unsigned i = 0; i < reuse.markerCount && i < O::SdoReuse::MARKER_OBJECTS &&
                         admitted == O::BusAdmission::INVALID;
         ++i) {
        marker.index = reuse.markers[i].index;
        marker.subindex = reuse.markers[i].subindex;
        marker.size = reuse.markers[i].size;
        admitted = r.firmware.owner().admitDrainMarker(marker, r.console.now, id);
    }
    CHECK(admitted == O::BusAdmission::ACCEPTED);
    for (unsigned i = 0; i < 2000 && !r.firmware.owner().result(id); ++i)
        r.turn();
    const O::Completion* done = r.firmware.owner().result(id);
    CHECK(done && done->service.outcome == C::SdoOutcome::SUCCESS);
    r.turns(5);
    CHECK(r.firmware.owner().release(id));
    return !r.services.unresolved(uint8_t(node - 1));
}
// A boot-up of node 2: the frame (0x702, one byte 00) and the pre-operational heartbeat after it.
void bootUp(Rig& r) {
    M::Frame boot = frame(0x702, 1);
    boot.data[0] = 0;
    r.driver.push(boot);
    r.turns(3);
    r.heartbeat(2);
}
// Prompt 70 runs 300 to 324 (2026-12-05): after a boot-up (there after `N2,r`) the node's route stays
// unresolved until an explicit marker. A route is refused `unresolved` before it opens, reserves or sends
// anything, as K is, so the marker is the only step: the closed session then opens on the reopened route
// with no `x`. A session left open across the boot-up lost its reservation to it: `unresolved` until the
// marker, then `reservation` until `x`, which sends nothing. The observer and the paired arming judge the
// other node the same way. Before this, the route opened the session with no reservation, refused
// `session` and left it open, so even after the marker it refused `session` until an `x`.
void testBootUpRefusals() {
    scenario = "boot-up-closed-session";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    r->heartbeat(2);
    CHECK(r->run("A2," + id(trial)).failure == E::RouteFailure::NONE);
    r->release();
    CHECK(closeAll(*r) == 2 && !r->two.isOpen() && !reserved(*r, 2));
    bootUp(*r);
    CHECK(r->services.unresolved(1) && !r->services.unresolved(0));
    const size_t sent = r->driver.requests.size();
    CHECK(refusedAs(r->start("A2," + id(trial)), "unresolved"));
    CHECK(!r->two.isOpen() && !reserved(*r, 2) && !r->route.record() && !r->route.active());
    // Refused again, unchanged: a repeated line opens nothing either.
    CHECK(refusedAs(r->start("A2," + id(trial)), "unresolved") && !r->two.isOpen());
    MainCounters k;
    k.follow(*r, 2);
    CHECK(refusedAs(r->comm.begin(k.reads(*r, 2), r->console.now), "unresolved") && !r->comm.record());
    r->turns(50);
    CHECK(r->driver.requests.size() == sent && r->services.unresolved(1) && !r->two.isOpen());
    // The marker reopens the route; the next route opens the closed session there, with no `x`.
    CHECK(explicitMarker(*r, 2, 0xC0000001u));
    CHECK(r->driver.requests.size() == sent + 1 && r->driver.requests[sent].id == 0x602 &&
          r->driver.requests[sent].data[0] == 0x40);
    const E::RouteRecord& reopened = r->run("A2," + id(trial));
    CHECK(reopened.failure == E::RouteFailure::NONE && r->two.isOpen() && reserved(*r, 2));
    CHECK(r->driver.requests.size() == sent + 1 + 22 && r->downloadsFrom(sent) == 0);
    r->release();

    scenario = "boot-up-open-session";
    CHECK(r->two.isOpen() && reserved(*r, 2));
    bootUp(*r);
    const size_t again = r->driver.requests.size();
    CHECK(r->services.unresolved(1) && r->two.isOpen() && !reserved(*r, 2));
    CHECK(refusedAs(r->start("A2," + id(trial)), "unresolved") && r->two.isOpen());
    CHECK(explicitMarker(*r, 2, 0xC0000002u) && r->driver.requests.size() == again + 1);
    // The reopening invalidated the open session's reservation: `reservation`, repeatedly, until `x`.
    CHECK(refusedAs(r->start("A2," + id(trial)), "reservation") && r->two.isOpen() && !reserved(*r, 2));
    CHECK(refusedAs(r->start("A2," + id(trial)), "reservation") && r->two.isOpen());
    CHECK(r->driver.requests.size() == again + 1 && !r->route.record());
    CHECK(closeAll(*r) == 2 && !r->two.isOpen() && r->driver.requests.size() == again + 1);
    CHECK(r->run("A2," + id(trial)).failure == E::RouteFailure::NONE && r->two.isOpen() && reserved(*r, 2));
    CHECK(r->driver.requests.size() == again + 1 + 22 && r->downloadsFrom(sent) == 0);
    r->release();

    // A MOVE's observer: node 2 is judged before its session opens, and nothing is sent to either node. Node 1's
    // session, opened by the same begin with a current reservation, stays open. Past the observer, the move is
    // refused for node 1's missing 000F, which this fake never acknowledged.
    scenario = "boot-up-observer";
    std::unique_ptr<Rig> o(new Rig);
    trial = 0;
    CHECK(o->run("A1," + id(trial)).failure == E::RouteFailure::NONE); // Node 1's service qualification.
    o->release();
    o->heartbeat(1);
    bootUp(*o);
    const size_t observerSent = o->driver.requests.size();
    CHECK(o->services.unresolved(1) && !o->two.isOpen());
    CHECK(refusedAs(o->start(move(1, trial, observed())), "observer-unresolved"));
    CHECK(!o->two.isOpen() && !reserved(*o, 2) && o->one.isOpen() && reserved(*o, 1));
    CHECK(o->driver.requests.size() == observerSent);
    CHECK(explicitMarker(*o, 2, 0xC0000003u));
    CHECK(refusedAs(o->start(move(1, trial, observed())), "control") && o->two.isOpen() && reserved(*o, 2));
    bootUp(*o);
    CHECK(refusedAs(o->start(move(1, trial, observed())), "observer-unresolved") && o->two.isOpen());
    CHECK(explicitMarker(*o, 2, 0xC0000004u));
    CHECK(refusedAs(o->start(move(1, trial, observed())), "observer-reservation") && o->two.isOpen() &&
          !reserved(*o, 2));
    CHECK(closeAll(*o) == 3);
    CHECK(refusedAs(o->start(move(1, trial, observed())), "control") && o->two.isOpen() && reserved(*o, 2));
    CHECK(o->downloadsFrom(observerSent) == 0 && o->driver.requests.size() == observerSent + 2);

    // A paired velocity arming judges node 2 the same way: `pair-unresolved`, then after the marker its closed
    // session opens and the arming is admitted with no `x`; across a second boot-up `pair-reservation`.
    scenario = "boot-up-pair";
    std::unique_ptr<Rig> p(new Rig);
    trial = 0;
    const auto pairLine = [&trial]() {
        return "e1," + id(trial) + ",1,6,200,200,5000,351,2,2,262546,12,32,4096,1,0,1024,512,1500,1500,500";
    };
    CHECK(p->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
    p->release();
    p->heartbeat(1);
    bootUp(*p);
    const size_t pairSent = p->driver.requests.size();
    CHECK(refusedAs(p->start(pairLine()), "pair-unresolved") && !p->two.isOpen() && !reserved(*p, 2));
    CHECK(p->driver.requests.size() == pairSent);
    CHECK(explicitMarker(*p, 2, 0xC0000005u));
    CHECK(!p->start(pairLine()) && p->two.isOpen() && reserved(*p, 2));
    finishRoute(*p);
    p->release();
    bootUp(*p);
    CHECK(refusedAs(p->start(pairLine()), "pair-unresolved") && p->two.isOpen());
    CHECK(explicitMarker(*p, 2, 0xC0000006u));
    CHECK(refusedAs(p->start(pairLine()), "pair-reservation") && p->two.isOpen() && !reserved(*p, 2));
    CHECK(closeAll(*p) == 3 && !p->start(pairLine()) && p->two.isOpen() && reserved(*p, 2));
    finishRoute(*p);
    p->release();
    CHECK(p->downloadsFrom(pairSent) == 0);
}
// ------------------------------------------------------------- gate Q03: the 60FF encoding probe
std::string targetLine(unsigned node, uint32_t& trial, long value, unsigned attended = 1) {
    return "F" + std::to_string(node) + "," + id(trial) + "," + std::to_string(attended) + "," + std::to_string(value);
}
// This fake released and stationary in mode 3 with 2100 running latched, as a moving quick stop left both
// specimens (2100=0015, 6041=C050).
void latchedModeThree(Drive& d) {
    releasedModeThree(d);
    d.monitor = 0x0015;
}
// Every download to `node` from `first` is the one 60FF write, at most once: never 6040, 6060 or another.
bool onlyTarget(const Rig& r, size_t first, unsigned node) {
    const std::vector<M::Frame> sent = downloads(r, first, node);
    for (const M::Frame& f : sent)
        if (f.data[0] != 0x23 || indexOf(f) != 0x60ff || f.data[3] != 0)
            return false;
    return sent.size() <= 1 && downloads(r, first, 3 - node).empty();
}
void testParseVelocityTarget() {
    scenario = "parse-velocity-target";
    // Appended after HOME: every earlier route keeps the number its records were printed with.
    CHECK(unsigned(E::RouteKind::HOME) == 20 && unsigned(E::RouteKind::VELOCITY_TARGET) == 21);
    CHECK(std::strcmp(E::routeName(E::RouteKind::VELOCITY_TARGET), "velocity-target") == 0);
    E::RoutePlan p;
    for (long value : {-3000L, -6L, 0L, 6L, 3000L, 3001L}) {
        uint32_t t = 4;
        const std::string line = targetLine(2, t, value);
        CHECK(E::parseRouteCommand(line.data(), line.size(), p) && p.kind == E::RouteKind::VELOCITY_TARGET &&
              p.node == 2 && p.trial == 5 && p.attended && p.velocityValue == value);
    }
    const char* const bad[] = {"F1,5,1,-3001", "F1,5,1,3002",  "F1,5,1,2147483647", "F1,5,1,-2147483648",
                               "F1,5,1,4294967290", "F1,5,1",  "F1,5,1,6,0",        "F1,5,2,6",
                               "F1,5,1,+6",   "F1,5,1,--6",    "F1,5,1,6.0",        "F0,5,1,6",
                               "F128,5,1,6",    "F1,0,1,6",      "f1,5,1,6",          "F1,5,1,",
                               "F1,5,1,-",    "F1,5,-1,6"};
    for (const char* text : bad) {
        E::RoutePlan untouched;
        if (E::parseRouteCommand(text, std::strlen(text), untouched))
            std::fprintf(stderr, "accepted: %s\n", text);
        CHECK(!E::parseRouteCommand(text, std::strlen(text), untouched));
        CHECK(untouched.kind == E::RouteKind::NONE && untouched.trial == 0);
    }
    // A plan built in code is judged as the parser judges a line, before anything is admitted.
    const std::string line = "F1,9,1,3001";
    CHECK(E::parseRouteCommand(line.data(), line.size(), p) && E::routePlanValid(p));
    std::unique_ptr<Rig> r(new Rig);
    for (int32_t value : {3002, -3001, INT32_MIN}) {
        E::RoutePlan built = p;
        built.velocityValue = value;
        CHECK(!E::routePlanValid(built) && std::strcmp(r->route.begin(built, r->console.now), "plan") == 0);
    }
    CHECK(r->driver.requests.empty() && !r->route.record());
}
// The acknowledged write: two released reads, the one 60FF download, its upload and one more full read,
// nothing else, with the uploaded bytes kept raw. The fake stores whatever it is sent; nothing here shows
// what a drive does with a negative or out-of-range value.
void testVelocityTarget() {
    scenario = "velocity-target";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    latchedModeThree(d);
    d.position = 6761;
    uint32_t trial = 0;
    CHECK(std::strcmp(r->start(targetLine(1, trial, -6, 0)), "unattended") == 0);
    // Neither eligibility nor RouteWork is needed: the write is the route's own, under its own grant.
    std::unique_ptr<Rig> bare(new Rig(false));
    latchedModeThree(bare->driver.drives[0]);
    uint32_t bareTrial = 0;
    CHECK(bare->run(targetLine(1, bareTrial, 6)).failure == E::RouteFailure::NONE);
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& v = r->run(targetLine(1, trial, -6));
    CHECK(v.failure == E::RouteFailure::NONE && v.checkPassed && v.firstPresent && v.cycles == 0);
    CHECK(v.probeWritten && v.probeOutcome == uint8_t(C::SdoOutcome::SUCCESS) && v.probeAcknowledged &&
          !v.probeUncertain && v.probeAbort == 0 && v.probeReadPresent && v.probeSize == 4 && v.probeAfter == 1);
    const uint8_t negative[4] = {0xfa, 0xff, 0xff, 0xff};
    CHECK(!std::memcmp(v.probeRead, negative, 4) && d.velocityTarget == -6);
    // Settings class: attended, counted on its own row, no motion weight.
    CHECK(v.motionTotal == 0 && v.caseCount == 1 && r->route.motionAdmissions() == 0);
    size_t at = first;
    expectUploads(*r, at, 1, FULL, 9);
    expectUploads(*r, at, 1, FULL, 9);
    const uint8_t write[8] = {0x23, 0xff, 0x60, 0, 0xfa, 0xff, 0xff, 0xff};
    CHECK(download(r->driver.requests[at++], 1, write));
    CHECK(upload(r->driver.requests[at++], 1, 0x60ff));
    expectUploads(*r, at, 1, FULL, 9);
    CHECK(at == r->driver.requests.size() && onlyTarget(*r, first, 1) && v.terminalCount == 29);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL id=2 node=1 route=velocity-target failure=0 why=none "));
    CHECK(has(text, "TRIAL_PLAN route=velocity-target node=1 trial=2 attended=1 value=-6\n"));
    CHECK(has(text, "TRIAL_FIRST passed=1 blocks=1d 1001=00 603f=0000 2100=0015 6041=8050 6061=03 6064=6761 "
                    "606c=0\n"));
    CHECK(has(text, "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0015 6041=8050 6061=03 6064=6761 "
                    "606c=0\n"));
    CHECK(has(text, "TRIAL_LAST passed=1 blocks=1d 1001=00 603f=0000 2100=0015 6041=8050 6061=03 6064=6761 "
                    "606c=0\n"));
    CHECK(has(text, "TRIAL_CONTROL prior=0 pword=0000 pop=0 pus=0 latest=0 "));
    CHECK(has(text, "TRIAL_VELOCITY_TARGET value=-6 tx=faffffff written=1 outcome=0 ack=1 uncertain=0 abort=00000000 "
                    "read=1 size=4 data=faffffff match=1 after=1\n"));
    CHECK(has(text, " object=60ff:00 dir=1 outcome=0 ack=1 ") && has(text, " object=60ff:00 dir=0 outcome=0 ack=1 ") &&
          has(text, " size=4 data=faffffff "));
    r->release();
    // The write is this session's own: the enable refuses after it in this boot.
    CHECK(std::strcmp(r->start("E1," + id(trial) + ",1,1,1,32823,5000,120,10000,900"), "history") == 0);
    // 6, the restore, and 3001, which this fake stores unchecked: its own bytes and readback.
    const struct {
        long value;
        uint8_t bytes[4];
        const char* line;
    } more[] = {{6, {6, 0, 0, 0}, "value=6 tx=06000000 written=1 outcome=0 ack=1 uncertain=0 abort=00000000 read=1 "
                                  "size=4 data=06000000 match=1 after=1\n"},
                {3001, {0xb9, 0x0b, 0, 0}, "value=3001 tx=b90b0000 written=1 outcome=0 ack=1 uncertain=0 "
                                           "abort=00000000 read=1 size=4 data=b90b0000 match=1 after=1\n"}};
    for (const auto& m : more) {
        const size_t mark = r->driver.requests.size();
        const E::RouteRecord& w = r->run(targetLine(1, trial, m.value));
        const uint8_t frame[8] = {0x23, 0xff, 0x60, 0, m.bytes[0], m.bytes[1], m.bytes[2], m.bytes[3]};
        const std::vector<M::Frame> sent = downloads(*r, mark, 1);
        CHECK(w.failure == E::RouteFailure::NONE && sent.size() == 1 && frameIs(sent[0], frame) &&
              onlyTarget(*r, mark, 1) && d.velocityTarget == m.value);
        CHECK(has(r->dump(), (std::string("TRIAL_VELOCITY_TARGET ") + m.line).c_str()));
        r->release();
    }
    // Three per route and node, counted at admission, apart from HOME's row and from motion.
    CHECK(std::strcmp(r->start(targetLine(1, trial, 6)), "budget") == 0);
    const E::RouteRecord& h = r->run(homeLine(1, trial));
    CHECK(h.failure == E::RouteFailure::REFUSED && h.caseCount == 1);
    r->release();
    const size_t mark = r->driver.requests.size();
    const E::RouteRecord& two = r->run(targetLine(2, trial, 6)); // Node 2 reads its power-up report: enabled.
    CHECK(two.failure == E::RouteFailure::PREREQUISITE && std::strcmp(two.why, "unreleased") == 0 &&
          two.caseCount == 1 && downloads(*r, mark, 2).empty() && r->route.motionAdmissions() == 0);
    // A drive that clamps on write (this fake's choice): the readback is kept as read and does not match.
    scenario = "velocity-target-clamp";
    std::unique_ptr<Rig> c(new Rig);
    latchedModeThree(c->driver.drives[0]);
    c->driver.drives[0].targetStore = 1;
    trial = 0;
    const E::RouteRecord& k = c->run(targetLine(1, trial, 3001));
    CHECK(k.failure == E::RouteFailure::NONE && k.probeReadPresent && k.probeRead[0] == 0xb8 && k.probeRead[1] == 0x0b);
    CHECK(has(c->dump(), " tx=b90b0000 written=1 outcome=0 ack=1 uncertain=0 abort=00000000 read=1 size=4 "
                         "data=b80b0000 match=0 after=1\n"));
}
// An abort (here the value range's 06090030) or a lost reply ends the route at that terminal: no readback,
// no further read, no second write. The library keeps a server-aborted download's effect uncertain, as it
// keeps every unconfirmed write's; this fake's refused value leaves its target as it was.
void testVelocityTargetFailures() {
    scenario = "velocity-target-abort";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    latchedModeThree(d);
    d.abortIndex = 0x60ff;
    d.abortCode = 0x06090030;
    d.writesOnly = true;
    uint32_t trial = 0;
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& a = r->run(targetLine(1, trial, 3001));
    CHECK(a.failure == E::RouteFailure::SERVICE && std::strcmp(a.why, "uncertain") == 0 && a.checkPassed);
    CHECK(a.probeWritten && a.probeOutcome == uint8_t(C::SdoOutcome::SERVER_ABORT) && !a.probeAcknowledged &&
          a.probeUncertain && a.probeAbort == 0x06090030 && !a.probeReadPresent && a.probeAfter == 0);
    size_t at = first;
    expectUploads(*r, at, 1, FULL, 9);
    expectUploads(*r, at, 1, FULL, 9);
    const uint8_t write[8] = {0x23, 0xff, 0x60, 0, 0xb9, 0x0b, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, write) && at == r->driver.requests.size());
    CHECK(a.terminalCount == 19 && d.velocityTarget == 120 && onlyTarget(*r, first, 1));
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_VELOCITY_TARGET value=3001 tx=b90b0000 written=1 outcome=1 ack=0 uncertain=1 "
                    "abort=06090030 read=0 size=0 data=00000000 match=0 after=0\n"));
    CHECK(has(text, " object=60ff:00 dir=1 outcome=1 ack=0 ") && has(text, " abort=06090030 "));
    r->turns(500);
    CHECK(r->driver.requests.size() == at);
    r->release();
    // A server abort leaves nothing unresolved: the next line starts from its own fresh reads.
    const size_t next = r->driver.requests.size();
    const E::RouteRecord& b = r->run(targetLine(1, trial, -6));
    CHECK(b.failure == E::RouteFailure::SERVICE && b.probeAbort == 0x06090030 && downloads(*r, next, 1).size() == 1);
    CHECK(b.caseCount == 2 && onlyTarget(*r, next, 1));
    r->release();

    scenario = "velocity-target-lost";
    std::unique_ptr<Rig> l(new Rig);
    latchedModeThree(l->driver.drives[0]);
    l->driver.drives[0].silentIndex = 0x60ff;
    l->driver.drives[0].writesOnly = true;
    trial = 0;
    const E::RouteRecord& q = l->run(targetLine(1, trial, -6));
    CHECK(q.failure == E::RouteFailure::SERVICE && std::strcmp(q.why, "uncertain") == 0);
    CHECK(q.probeWritten && q.probeUncertain && !q.probeAcknowledged && !q.probeReadPresent && q.probeAfter == 0);
    CHECK(l->downloadsFrom(0) == 1 && onlyTarget(*l, 0, 1));
    CHECK(has(l->dump(), " written=1 outcome=3 ack=0 uncertain=1 abort=00000000 read=0 "));
    l->turns(400);
    CHECK(l->route.release());
    // The lost reply's cleanup abort and the owner's one marker reopened the route, which invalidated the open
    // session's reservation: nothing more on that node until the explicit close (`x`).
    CHECK(!l->services.unresolved(0) && l->firmware.owner().stats().markers == 1 && l->one.isOpen());
    CHECK(std::strcmp(l->start(targetLine(1, trial, 6)), "reservation") == 0 && l->downloadsFrom(0) == 1);

    // After the readback, a read that no longer reports the check's standstill ends the route there.
    struct After {
        const char* why;
        void (*apply)(Drive&);
    };
    const After afters[] = {{"alarm", [](Drive& f) { f.monitorAfterTarget = L::MONITOR_ALARM; }},
                            {"position", [](Drive& f) { f.stepAfterTarget = 3; }}};
    for (const After& x : afters) {
        scenario = x.why;
        std::unique_ptr<Rig> s(new Rig);
        latchedModeThree(s->driver.drives[0]);
        x.apply(s->driver.drives[0]);
        uint32_t t = 0;
        const E::RouteRecord& y = s->run(targetLine(1, t, 6));
        CHECK(y.failure == E::RouteFailure::OBSERVATION && std::strcmp(y.why, x.why) == 0 && y.checkPassed);
        CHECK(y.probeAcknowledged && y.probeReadPresent && y.probeAfter == 2 && y.terminalCount == 29);
        CHECK(onlyTarget(*s, 0, 1) && has(s->dump(), " match=1 after=2\n"));
    }
}
// Refused before the write, with nothing sent: each prerequisite on the two fresh reads, a changed latest
// word, and a session that may still have work running.
void testVelocityTargetRefusals() {
    struct Case {
        const char* why;
        void (*apply)(Drive&);
    };
    const Case cases[] = {
        {"unreleased", [](Drive& f) { f.monitor = 0x0001; f.status = 0x8437; }}, // Enabled in mode 3.
        {"unreleased", [](Drive& f) { f.monitor = 0x0005; }},                    // Running without release.
        {"unreleased", [](Drive& f) { f.monitor = 0x0001; f.status = 0x9437; }}, // Halted after a HALT.
        {"running", [](Drive& f) { f.status = 0x8031; }},     // Latched running, switched on (low bits 001).
        {"status", [](Drive& f) { f.monitor = 0x0011; f.status = 0x8031; }}, // Released, switched on.
        {"status", [](Drive& f) { f.monitor = 0x0011; f.status = 0x8033; }},
        {"mode", [](Drive& f) { f.mode = 1; }},
        {"mode", [](Drive& f) { f.mode = 0; }},
        {"velocity", [](Drive& f) { f.velocity = 1; }},
        {"velocity", [](Drive& f) { f.velocity = -1; }},
        {"position", [](Drive& f) { f.drift = 1; }}, // Moving between the two reads.
        {"alarm", [](Drive& f) { f.monitor = uint16_t(0x0015 | L::MONITOR_ALARM); }},
        {"error-register", [](Drive& f) { f.errorRegister = 1; }},
        {"fault-code", [](Drive& f) { f.errorCode = 0x2310; }},
    };
    for (const Case& c : cases) {
        scenario = c.why;
        std::unique_ptr<Rig> s(new Rig);
        latchedModeThree(s->driver.drives[0]);
        c.apply(s->driver.drives[0]);
        uint32_t t = 0;
        const E::RouteRecord& y = s->run(targetLine(1, t, 6));
        if (std::strcmp(y.why, c.why) != 0)
            std::fprintf(stderr, "velocity-target %s: %s\n", c.why, y.why);
        CHECK(y.failure == E::RouteFailure::PREREQUISITE && std::strcmp(y.why, c.why) == 0 && !y.checkPassed);
        CHECK(s->downloadsFrom(0) == 0 && !y.probeWritten && y.motionTotal == 0 && y.caseCount == 1);
        CHECK(has(s->dump(), " written=0 outcome=255 ack=0 uncertain=0 abort=00000000 read=0 size=0 "));
    }
    // Released without the running latch is the same standstill.
    scenario = "velocity-target-unlatched";
    std::unique_ptr<Rig> u(new Rig);
    releasedModeThree(u->driver.drives[0]);
    uint32_t trial = 0;
    CHECK(u->run(targetLine(1, trial, 6)).failure == E::RouteFailure::NONE && u->downloadsFrom(0) == 1);

    // Another writer between the check and the write: the word recorded at admission is not the latest.
    scenario = "velocity-target-predecessor";
    std::unique_ptr<Rig> w(new Rig);
    latchedModeThree(w->driver.drives[0]);
    trial = 0;
    const size_t mark = w->driver.requests.size();
    CHECK(!w->start(targetLine(1, trial, 6)));
    for (unsigned i = 0; i < 20000 && w->route.active() && w->route.record()->step < 3; ++i)
        w->turn();
    CHECK(w->route.active() && w->route.record()->checkPassed && w->downloadsFrom(mark) == 0);
    ownWord(*w, 0x000b);
    finishRoute(*w);
    CHECK(w->route.record()->failure == E::RouteFailure::PREREQUISITE &&
          std::strcmp(w->route.record()->why, "control") == 0 && !w->route.record()->probeWritten);
    CHECK(w->downloadsFrom(mark) == 1 && w->driver.drives[0].velocityTarget == 120); // Only the other writer's word.

    // A session holding a fact that refuses later work refuses the write before any read: here a move
    // withdrawn for a drive fault (faultBlocked), as in testCloseKeepsFaultFence, on a session still usable.
    scenario = "velocity-target-fenced";
    std::unique_ptr<Rig> f(new Rig);
    f->driver.drives[0].statusBits = true;
    f->driver.drives[0].travelReads = 40;
    trial = 0;
    enabled(*f, trial);
    CHECK(!f->start(move(1, trial)));
    for (unsigned i = 0; i < 20000 && f->one.moveAction().phase != L::MovePhase::TRIGGER; ++i)
        f->turn();
    M::Frame emcy = frame(0x81, 8);
    emcy.data[0] = 0x10;
    emcy.data[1] = 0xff;
    f->driver.push(emcy);
    finishRoute(*f);
    f->turns(500);
    f->release();
    CHECK(f->one.faultBlocked());
    latchedModeThree(f->driver.drives[0]); // Whatever the drive now reports, the session's fact decides.
    const size_t before = f->driver.requests.size();
    CHECK(refusedAs(f->start(targetLine(1, trial, 6)), "fenced") && f->driver.requests.size() == before);
    // Unattended is refused before anything too.
    CHECK(refusedAs(f->start(targetLine(1, trial, 6, 0)), "unattended") && f->driver.requests.size() == before);
}
// ------------------------------------- 2026-11-10: back to mode 1 position work with the drives powered
// This fake as a recorded quick stop left it in mode 3, kept powered: released at standstill (2100=0011,
// 6041=8050), the 0x50 release pattern following the words. Every value is this test's own.
void releasedModeThreeKept(Drive& d, int32_t position) {
    releasedModeThree(d);
    d.spins = false;
    d.releasePattern = true;
    d.statusBits = true;
    d.position = position;
    d.velocityTarget = 6;
}
// MODE_ONE's released start, then ENABLE's released start (start 2, MEASURED), whose word 7 moves the position
// report, then a negative relative MOVE and a negative absolute POSITION, each from its own fresh read.
void testReleasedModeOneChain() {
    scenario = "released-mode1";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    releasedModeThreeKept(d, 15256);
    d.pullAtWord7 = 5;
    uint32_t trial = 0;
    size_t first = r->driver.requests.size();
    const E::RouteRecord& m = r->run("M1," + id(trial) + ",1,4,200");
    CHECK(m.failure == E::RouteFailure::NONE && m.firstPresent && m.checkPassed && m.cycles == 1);
    CHECK(m.terminalCount == 9 + 15 + 9 + 1 + 7 && d.mode == 1);
    size_t at = first;
    expectUploads(*r, at, 1, IDENTITY, 9);
    expectUploads(*r, at, 1, FULL, 9);
    const Address rest[] = {{0x6081, 0}, {0x6083, 0}, {0x6084, 0}, {0x1017, 0}, {0x607a, 0}, {0x60ff, 0}};
    expectUploads(*r, at, 1, rest, 6);
    expectUploads(*r, at, 1, FULL, 9); // The released start's second read, before the check.
    const uint8_t modeOne[8] = {0x2f, 0x60, 0x60, 0, 1, 0, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, modeOne));
    expectUploads(*r, at, 1, IMAGE, 7); // The library's one cycle: it already reads 6061=1.
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(first) == 1);
    CHECK(downloads(*r, first, 1).size() == 1 && indexOf(downloads(*r, first, 1)[0]) == 0x6060); // Never 6040.
    CHECK(!r->one.motionHistoryWritten() && !r->one.latestControl());
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_FIRST passed=1 blocks=1d 1001=00 603f=0000 2100=0011 6041=8050 6061=03 6064=15256 "));
    CHECK(has(text, "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0011 6041=8050 6061=03 6064=15256 "));
    CHECK(has(text, "TRIAL_MODE own=1 start=1 requested=1 from=3 state=2 outcome=1 exec=1 completion=1 "));
    CHECK(has(text, " s0=8050 m0=0011 p0=15256 s1=8050 m1=0011 mode=1 p1=15256 v1=0\n"));
    r->release();
    // No per-boot history since prompt 57: a second MODE_ONE is admitted, and its check refuses the drive
    // that now reads mode 1, before any write.
    const size_t twice = r->driver.requests.size();
    const E::RouteRecord& again = r->run("M1," + id(trial) + ",1,1,200");
    CHECK(again.failure == E::RouteFailure::PREREQUISITE && std::strcmp(again.why, "mode") == 0 &&
          r->downloadsFrom(twice) == 0);
    r->release();
    // Start 2 carries the released report's FREE; HOLDING contradicts it and is refused by the parser.
    E::RoutePlan plan;
    const std::string holding = "E1,99,1,2,2,32848,5000,6,10000,1300";
    CHECK(!E::parseRouteCommand(holding.data(), holding.size(), plan));
    // Start 2 reserves its own stop's terminals: 10000/800, enough for start 1, no longer fits the record.
    // With the identity read every enable compares (prompt 57), 10000/1250 no longer fits either.
    for (const char* tight : {"E1,99,1,2,1,32848,5000,6,10000,900", "E1,99,1,2,1,32848,5000,6,10000,1100",
                              "E1,99,1,2,1,32848,5000,6,10000,1250"}) {
        const char* why = r->start(tight);
        CHECK(why && std::strcmp(why, "capacity") == 0);
    }

    scenario = "released-enable";
    r->heartbeat(1);
    first = r->driver.requests.size();
    const E::RouteRecord& e = r->run("E1," + id(trial) + ",1,2,1,32848,5000,6,10000,1300");
    CHECK(e.failure == E::RouteFailure::NONE && e.enableRequested);
    const L::ActionContext& c = r->one.enableAction();
    CHECK(c.state == M::ActionState::SUCCEEDED && c.outcome == M::ActionOutcome::OBSERVED);
    CHECK(c.enable.evidence.start == L::EnableStart::RELEASED &&
          c.enable.evidence.powerUpShaft == L::ShaftObservation::FREE);
    CHECK(c.enable.startStatusword == 0x8050 && c.enable.startMonitor == 0x0011 && c.enable.startPosition == 15256);
    CHECK(c.enable.steps[0].statusword == 0x8031 && c.enable.steps[0].monitor == 0x0011 &&
          c.enable.steps[0].position == 15256);
    CHECK(c.enable.steps[1].statusword == 0x8033 && c.enable.steps[1].monitor == 0x0001 &&
          c.enable.steps[1].position == 15261);
    CHECK(c.enable.steps[2].statusword == 0x8037 && c.enable.steps[2].position == 15261);
    at = first;
    expectUploads(*r, at, 1, IDENTITY, 9);
    expectUploads(*r, at, 1, FULL, 9);
    CHECK(upload(r->driver.requests[at++], 1, 0x607a) && upload(r->driver.requests[at++], 1, 0x60ff));
    const uint16_t words[] = {6, 7, 15};
    for (uint16_t w : words) {
        const uint8_t bytes[8] = {0x2b, 0x40, 0x60, 0, uint8_t(w), 0, 0, 0};
        CHECK(download(r->driver.requests[at++], 1, bytes));
        expectUploads(*r, at, 1, IMAGE, 7);
        if (w == 7) { // Word 7's first cycle is inside the 1 s settle; word 15 waits for two after it.
            expectUploads(*r, at, 1, IMAGE, 7);
            expectUploads(*r, at, 1, IMAGE, 7);
        }
    }
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(first) == 3);
    CHECK(r->one.latestControl() && r->one.latestControl()->transfer.data[0] == 0x0f);
    text = r->dump();
    CHECK(has(text, "TRIAL_PLAN route=enable node=1 trial=3 attended=1 start=2 shaft=1 status=8050 pt=5000 vt=6 "));
    CHECK(has(text, " s0=8050 m0=0011 p0=15256\n"));
    CHECK(has(text, "TRIAL_ENABLE_STEP word=7 present=1 status=8033 monitor=0001 position=15261 velocity=0 "));
    CHECK(!has(text, "TRIAL_STOP ") && e.cycles == 0 && e.motionTotal == 3); // No stop, no stop weight; both MODE_ONE admissions count.
    r->release();

    // A negative relative move under ACTUAL: its start and witness are the fresh 6064 after the enable.
    scenario = "released-move-relative";
    MoveSpec stale;
    stale.rel = 1;
    stale.sp = stale.base = 15256; // The position before the enable: no continuity is claimed.
    stale.target = -2000;
    stale.rpm = 30;
    first = r->driver.requests.size();
    const E::RouteRecord& x = r->run(move(1, trial, stale));
    CHECK(x.failure == E::RouteFailure::PREREQUISITE && std::strcmp(x.why, "position") == 0 && !x.moveRequested);
    CHECK(r->downloadsFrom(first) == 0);
    r->release();
    MoveSpec rel = stale;
    rel.sp = rel.base = 15261;
    first = r->driver.requests.size();
    const E::RouteRecord& g = r->run(move(1, trial, rel));
    CHECK(g.failure == E::RouteFailure::NONE && g.witnessBasis == 1 && g.witnessPosition == 15261);
    const L::MoveContext& k = r->one.moveAction();
    CHECK(k.state == M::ActionState::SUCCEEDED && k.parameters.targetNative == -2000 &&
          k.parameters.target.endpointNative == 13261 && d.position == 13261);
    const uint8_t displacement[8] = {0x23, 0x7a, 0x60, 0, 0x30, 0xf8, 0xff, 0xff};
    const uint8_t relativeTrigger[8] = {0x2b, 0x40, 0x60, 0, 0x5f, 0, 0, 0};
    const std::vector<M::Frame> moveWrites = downloads(*r, first, 1);
    CHECK(moveWrites.size() == 6 && frameIs(moveWrites[0], displacement) && frameIs(moveWrites[4], relativeTrigger));
    r->release();

    // A negative absolute POSITION from the move's endpoint, after the move's own rearm.
    scenario = "released-position-negative";
    first = r->driver.requests.size();
    const E::RouteRecord& p = r->run(position(1, trial, 13261, -1000));
    CHECK(p.failure == E::RouteFailure::NONE && d.position == -1000);
    const uint8_t absolute[8] = {0x23, 0x7a, 0x60, 0, 0x18, 0xfc, 0xff, 0xff};
    const uint8_t trigger[8] = {0x2b, 0x40, 0x60, 0, 0x1f, 0, 0, 0};
    const std::vector<M::Frame> positionWrites = downloads(*r, first, 1);
    CHECK(positionWrites.size() == 5 && frameIs(positionWrites[0], absolute) && frameIs(positionWrites[4], trigger));
    CHECK(has(r->dump(), "TRIAL_PLAN route=position node=1 trial=6 attended=1 sp=13261 target=-1000 "));
}
// 2026-11-10 after round 10: the latched release a moving quick stop leaves. Node 1 as trial 2109 read it
// after move 2108's quick stop (2100=0014, 6041=4050, mode 1, -2017, 606C 0; 607A -2000, the move's relative
// displacement from -1522, its internal target -3522; 60FF 45);
// what the words do then is this fake's, after trials 308 and 1742, and the +11 word 7 pull is this test's.
void latchedModeOne(Drive& d) {
    releasedDrive(d);
    d.monitor = 0x0014;
    d.status = 0x4050;
    d.releasePattern = true;
    d.position = -2017;
    d.positionTarget = -2000;
    d.velocityTarget = 45;
    d.latchWord = 7;
    d.pullAtWord7 = 11;
}
const char* const LATCHED_ENABLE = ",1,2,1,16464,-2000,45,10000,1300"; // 16464 is 0x4050.
// One read route of this boot first: its bounded SDO replies qualify the service the enable's words need
// (eligibility), as MODE_ONE does in the chain above, and the drive's state stays as set.
void readFirst(Rig& r, uint32_t& trial, unsigned node) {
    CHECK(r.run("A" + std::to_string(node) + "," + id(trial)).failure == E::RouteFailure::NONE);
    r.release();
    r.heartbeat(node);
}
void testReleasedLatchedEnable() {
    {   // Word 7 clears the latch, its report holds still, word 15 completes the enable; no stop follows.
        scenario = "latched-enable";
        std::unique_ptr<Rig> r(new Rig);
        latchedModeOne(r->driver.drives[0]);
        uint32_t trial = 0;
        readFirst(*r, trial, 1);
        const size_t first = r->driver.requests.size();
        const E::RouteRecord& e = r->run("E1," + id(trial) + LATCHED_ENABLE);
        CHECK(e.failure == E::RouteFailure::NONE && e.enableRequested && !e.stopRequested);
        const L::ActionContext& c = r->one.enableAction();
        CHECK(c.state == M::ActionState::SUCCEEDED && c.enable.startMonitor == 0x0014 &&
              c.enable.positionTarget == -2000);
        const std::string text = r->dump();
        CHECK(has(text, " s0=4050 m0=0014 p0=-2017\n"));
        CHECK(has(text, "TRIAL_ENABLE_STEP word=6 present=1 status=4031 monitor=0014 position=-2017 velocity=0 "));
        CHECK(has(text, "TRIAL_ENABLE_STEP word=7 present=1 status=0033 monitor=0000 position=-2006 velocity=0 "));
        CHECK(has(text, "TRIAL_ENABLE_STEP word=15 present=1 status=0037 monitor=0000 position=-2006 velocity=0 "));
        CHECK(!has(text, "TRIAL_STOP ") && r->downloadsFrom(first) == 3 && wordsFrom(*r, first, 1, 0x000b) == 0);
    }
    {   // Motion after word 15 toward the retained target: the enable fails, and the route's own QUICK_STOP
        // follows the acknowledged 000F at once, once. The drive released (this fake's 000B), so it settles.
        scenario = "latched-enable-moves";
        std::unique_ptr<Rig> r(new Rig);
        Drive& d = r->driver.drives[0];
        latchedModeOne(d);
        d.stepWord = 15;
        d.stepBy = -40;
        uint32_t trial = 0;
        readFirst(*r, trial, 1);
        const size_t first = r->driver.requests.size();
        const E::RouteRecord& e = r->run("E1," + id(trial) + LATCHED_ENABLE);
        CHECK(e.failure == E::RouteFailure::ACTION && std::strcmp(e.why, "enable") == 0);
        CHECK(e.enableRequested && e.stopRequested && e.stopRequestKind == 2 && e.motionTotal == 1);
        const L::ActionContext& c = r->one.enableAction();
        CHECK(c.state == M::ActionState::FAILED && c.outcome == M::ActionOutcome::OBSERVATION_SCOPE &&
              std::strstr(c.status.msg, "after word 15") && c.commandEvidenceMask == 7);
        const L::ActionContext& s = r->one.stopAction(L::StopKind::QUICK_STOP);
        CHECK(s.state == M::ActionState::SUCCEEDED && s.predecessorWord == 0x000f);
        const std::vector<M::Frame> sent = downloads(*r, first, 1);
        const uint8_t quickStop[8] = {0x2b, 0x40, 0x60, 0, 0x0b, 0, 0, 0};
        CHECK(sent.size() == 4 && frameIs(sent[3], quickStop) && wordsFrom(*r, first, 1, 15) == 1);
        const std::string text = r->dump();
        CHECK(has(text, "TRIAL_ENABLE own=1 state=3 outcome=") && has(text, " s0=4050 m0=0014 p0=-2017\n"));
        CHECK(has(text, "TRIAL_ENABLE_STEP word=15 present=0 status=0000 monitor=0000 position=0 velocity=0 "
                        "history=1 outcome=0 ack=1 possible=1 uncertain=0\n"));
        CHECK(has(text, "TRIAL_STOP kind=2 path=1 final=4 own=1 state=2 ") && has(text, " pred=000f "));
        CHECK(has(text, "TRIAL_BEST_EFFORT which=0 own=0 "));
        CHECK(r->one.latestControl() && r->one.latestControl()->transfer.data[0] == 0x0b);
    }
    {   // Word 15's reply lost: no report follows it, so the stop goes without one, as the DEC-2 000B.
        scenario = "latched-enable-lost-15";
        std::unique_ptr<Rig> r(new Rig);
        Drive& d = r->driver.drives[0];
        latchedModeOne(d);
        d.silentIndex = 0x6040;
        d.silentWord = 15;
        uint32_t trial = 0;
        readFirst(*r, trial, 1);
        const size_t first = r->driver.requests.size();
        const E::RouteRecord& e = r->run("E1," + id(trial) + LATCHED_ENABLE);
        CHECK(e.failure == E::RouteFailure::ACTION && e.stopRequested &&
              e.stopPathRequested == uint8_t(E::StopPath::BEST_EFFORT));
        CHECK(wordsFrom(*r, first, 1, 15) == 1 && wordsFrom(*r, first, 1, 0x000b) == 1);
        CHECK(has(r->dump(), "TRIAL_BEST_EFFORT which=0 own=1 "));
    }
    {   // The latch kept at word 7: the enable ends in word 7's cycle, word 15 unsent, and nothing follows.
        scenario = "latched-enable-kept";
        std::unique_ptr<Rig> r(new Rig);
        Drive& d = r->driver.drives[0];
        latchedModeOne(d);
        d.latchWord = 0;
        uint32_t trial = 0;
        readFirst(*r, trial, 1);
        const size_t first = r->driver.requests.size();
        const E::RouteRecord& e = r->run("E1," + id(trial) + LATCHED_ENABLE);
        CHECK(e.failure == E::RouteFailure::ACTION && std::strcmp(e.why, "enable") == 0 && !e.stopRequested);
        const L::ActionContext& c = r->one.enableAction();
        CHECK(c.commandEvidenceMask == 3 && c.statusObservation.statusword == 0x4033 &&
              c.monitorObservation.monitor == L::MONITOR_RUNNING);
        CHECK(r->downloadsFrom(first) == 2 && wordsFrom(*r, first, 1, 15) == 0 && wordsFrom(*r, first, 1, 0x000b) == 0);
        const std::string text = r->dump();
        CHECK(has(text, "TRIAL_ENABLE_STEP word=7 present=0 ") && !has(text, "TRIAL_STOP "));
        CHECK(r->one.latestControl() && r->one.latestControl()->transfer.data[0] == 7);
    }
    {   // Refused before any write: an alarm, 606C nonzero, a 6064 that moves in word 6's cycle (after the
        // words began, so the enable ends at word 6), and the enable in mode 3.
        struct Case {
            uint16_t monitor;
            int32_t velocity;
            uint8_t mode;
            bool sixMoves;
        };
        const Case cases[] = {{0x001c, 0, 1, false}, {0x0014, -30, 1, false}, {0x0014, 0, 3, false},
                              {0x0014, 0, 1, true}};
        for (const Case& k : cases) {
            scenario = "latched-enable-refused";
            std::unique_ptr<Rig> r(new Rig);
            Drive& d = r->driver.drives[0];
            latchedModeOne(d);
            d.monitor = k.monitor;
            d.velocity = k.velocity;
            d.mode = k.mode;
            if (k.sixMoves) {
                d.stepWord = 6;
                d.stepBy = 1;
            }
            uint32_t trial = 0;
            readFirst(*r, trial, 1);
            const size_t first = r->driver.requests.size();
            const E::RouteRecord& e = r->run("E1," + id(trial) + LATCHED_ENABLE);
            if (k.sixMoves) {
                CHECK(e.failure == E::RouteFailure::ACTION && !e.stopRequested && r->downloadsFrom(first) == 1);
                continue;
            }
            CHECK(e.failure == E::RouteFailure::REFUSED && std::strcmp(e.why, "enable") == 0 && !e.enableRequested);
            CHECK(r->downloadsFrom(first) == 0 && e.statusPresent && e.statusDetail == int32_t(M::ActionError::STATE));
        }
    }
    {   // Node 2 as trial 1924 read it (0015, C050, mode 3, 33743, 607A 5000, 60FF 30): MODE_ONE's released start
        // admits the latch,
        // then the enable from mode 1 completes with word 7's 8033/0001, as in trial 1742.
        scenario = "latched-node2";
        std::unique_ptr<Rig> r(new Rig);
        Drive& d = r->driver.drives[1];
        releasedModeThreeKept(d, 33743);
        d.monitor = 0x0015;
        d.status = 0xc050;
        d.latchWord = 7;
        d.velocityTarget = 30;
        uint32_t trial = 0;
        const E::RouteRecord& m = r->run("M2," + id(trial) + ",1,4,200");
        CHECK(m.failure == E::RouteFailure::NONE && m.checkPassed && d.mode == 1);
        CHECK(has(r->dump(), " s0=c050 m0=0015 p0=33743 s1=c050 m1=0015 mode=1 p1=33743 v1=0\n"));
        r->release();
        r->heartbeat(2);
        const E::RouteRecord& e = r->run("E2," + id(trial) + ",1,2,1,49232,5000,30,10000,1300"); // 49232 is 0xC050.
        CHECK(e.failure == E::RouteFailure::NONE && !e.stopRequested);
        const std::string text = r->dump();
        CHECK(has(text, "TRIAL_ENABLE_STEP word=6 present=1 status=c031 monitor=0015 position=33743 "));
        CHECK(has(text, "TRIAL_ENABLE_STEP word=7 present=1 status=8033 monitor=0001 position=33743 "));
        CHECK(has(text, "TRIAL_ENABLE_STEP word=15 present=1 status=8037 monitor=0001 position=33743 "));
    }
}
// MODE_ONE's released start refuses before any write, and the typed mode select's cycles end on what they do
// not repeat (its scope, prepareModeSelect), or after the stated cycles without 6061=1.
void testReleasedModeOneRefusals() {
    struct Case {
        uint16_t monitor, status;
        int32_t velocity, drift;
        uint16_t errorCode;
        uint8_t errorRegister;
        const char* why;
    };
    const Case cases[] = {
        {0x0001, 0x8050, 0, 0, 0, 0, "unreleased"},
        {0x0011, 0x8051, 0, 0, 0, 0, "status"},  // Low bits 001.
        {0x0011, 0x8010, 0, 0, 0, 0, "status"},  // Not the 0x50 pattern.
        {0x0011, 0x8058, 0, 0, 0, 0, "status"},  // Bit 3, an alarm in ZH86.
        {0x0011, 0x8070, 0, 0, 0, 0, "status"},
        {0x0019, 0x8050, 0, 0, 0, 0, "alarm"},
        {0x0011, 0x8050, 1, 0, 0, 0, "velocity"},
        {0x0011, 0x8050, 0, 1, 0, 0, "position"}, // 6064 differs between the two reads.
        {0x0011, 0x8050, 0, 0, 0xff05, 0, "fault-code"},
        {0x0011, 0x8050, 0, 0, 0, 1, "error-register"},
    };
    for (const Case& k : cases) {
        scenario = k.why;
        std::unique_ptr<Rig> r(new Rig);
        Drive& d = r->driver.drives[0];
        releasedModeThreeKept(d, 700);
        d.monitor = k.monitor;
        d.status = k.status;
        d.velocity = k.velocity;
        d.drift = k.drift;
        d.errorCode = k.errorCode;
        d.errorRegister = k.errorRegister;
        uint32_t trial = 0;
        const E::RouteRecord& m = r->run("M1," + id(trial) + ",1,3,200");
        CHECK(m.failure == E::RouteFailure::PREREQUISITE && std::strcmp(m.why, k.why) == 0);
        CHECK(m.firstPresent && !m.checkPassed && r->downloadsFrom(0) == 0 && d.mode == 3);
        CHECK(m.terminalCount == 9 + 15 + 9);
    }
    struct After {
        uint16_t monitor, status;
        uint16_t alarmAfterMode;
        int32_t stepAfterMode;
        bool ignoreMode;
        E::RouteFailure failure;
        const char* why;
        unsigned cycles;
    };
    const After after[] = {
        {0x0015, 0xc050, 0, 0, false, E::RouteFailure::NONE, "none", 1},  // Latched with the release: admitted.
        {0x0011, 0x8050, L::MONITOR_RUNNING, 0, false, E::RouteFailure::ACTION, "mode", 1},
        {0x0011, 0x8050, L::MONITOR_ALARM, 0, false, E::RouteFailure::ACTION, "mode", 1},
        {0x0011, 0x8050, 0, 3, false, E::RouteFailure::ACTION, "mode", 1},
        {0x0011, 0x8050, 0, 0, true, E::RouteFailure::ACTION, "mode", 3}, // 6061 never reads 1.
    };
    for (const After& k : after) {
        scenario = k.why;
        std::unique_ptr<Rig> r(new Rig);
        Drive& d = r->driver.drives[0];
        releasedModeThreeKept(d, -300);
        d.monitor = k.monitor;
        d.status = k.status;
        d.alarmAfterMode = k.alarmAfterMode;
        d.stepAfterMode = k.stepAfterMode;
        d.ignoreMode = k.ignoreMode;
        uint32_t trial = 0;
        const E::RouteRecord& m = r->run("M1," + id(trial) + ",1,3,200");
        CHECK(m.failure == k.failure && std::strcmp(m.why, k.why) == 0 && m.checkPassed && m.cycles == k.cycles);
        CHECK(r->downloadsFrom(0) == 1 && downloads(*r, 0, 1).size() == 1 && indexOf(downloads(*r, 0, 1)[0]) == 0x6060);
        // A report outside the scope ends the select there; a 6061 that never reads 1 is withdrawn locally
        // after the stated cycles. Either way the acknowledged 6060 is kept apart from the missing completion.
        const L::ActionContext& c = r->one.clearAction();
        CHECK(c.execution == M::ActionExecution::ACKNOWLEDGED &&
              (k.failure == E::RouteFailure::NONE
                   ? c.completion == M::ActionCompletion::OBSERVED
                   : c.completion == M::ActionCompletion::NOT_OBSERVED && c.uncertain &&
                         c.outcome == (k.ignoreMode ? M::ActionOutcome::CANCELLED
                                                    : M::ActionOutcome::OBSERVATION_SCOPE)));
    }
    {   // A released start in mode 1 is no MODE_ONE case: the power-up check refuses it after both reads.
        scenario = "released-mode1-start";
        std::unique_ptr<Rig> r(new Rig);
        releasedModeThreeKept(r->driver.drives[0], 0);
        r->driver.drives[0].mode = 1;
        uint32_t trial = 0;
        const E::RouteRecord& m = r->run("M1," + id(trial) + ",1,3,200");
        CHECK(m.failure == E::RouteFailure::PREREQUISITE && std::strcmp(m.why, "mode") == 0 && m.firstPresent);
        CHECK(m.terminalCount == 9 + 15 + 9 && r->downloadsFrom(0) == 0);
        // And the released enable in mode 3, before any mode change, is the library's refusal: no write.
        r->release();
        r->driver.drives[0].mode = 3;
        r->heartbeat(1);
        const size_t first = r->driver.requests.size();
        const E::RouteRecord& e = r->run("E1," + id(trial) + ",1,2,1,32848,5000,6,10000,1300");
        CHECK(e.failure == E::RouteFailure::REFUSED && std::strcmp(e.why, "enable") == 0 && !e.enableRequested);
        CHECK(r->downloadsFrom(first) == 0 && e.statusPresent && e.statusDetail == int32_t(M::ActionError::STATE));
    }
}
// ------------------------------------------------------------------- prompt 59 (protocol 9)
// The V line's last field, the range probe: up to 6000 rpm on the line, both ramps at least 200 ms with it,
// 1..3000 without it as before, and the protocol 8 line, which has no such field, refused.
void testParseRangeProbe() {
    scenario = "parse-range-probe";
    CHECK(L::VELOCITY_RANGE_PROBE_MAXIMUM_RPM == 6000 && L::VELOCITY_RANGE_PROBE_MINIMUM_RAMP_MS == 200);
    E::RoutePlan p;
    uint32_t trial = 0;
    VelocitySpec plain;
    VelocitySpec probe;
    probe.probe = 1;
    for (unsigned rpm : {1u, 6u, 60u, 61u, 3000u, 3001u, 6000u}) {
        probe.rpm = rpm;
        const std::string line = velocityLine(1, trial, probe);
        CHECK(E::parseRouteCommand(line.data(), line.size(), p) && p.kind == E::RouteKind::VELOCITY &&
              p.rangeProbe && p.rpm == rpm && p.rampUpMs == 200 && p.rampDownMs == 200);
    }
    // Without the probe nothing changed: 1..3000 on the line, the library's 60 rpm cap after it.
    for (unsigned rpm : {1u, 61u, 3000u}) {
        plain.rpm = rpm;
        const std::string line = velocityLine(1, trial, plain);
        CHECK(E::parseRouteCommand(line.data(), line.size(), p) && !p.rangeProbe && p.rpm == rpm);
    }
    plain.rpm = 6;
    std::vector<std::string> bad;
    VelocitySpec w = probe;
    w.rpm = 6001;
    bad.push_back(velocityLine(1, trial, w));
    w = probe;
    w.rpm = 0;
    bad.push_back(velocityLine(1, trial, w));
    // The library's ramp floor holds for every probe, however slow.
    for (unsigned rpm : {6u, 3000u, 6000u}) {
        w = probe;
        w.rpm = rpm;
        w.up = 199;
        bad.push_back(velocityLine(1, trial, w));
        w = probe;
        w.rpm = rpm;
        w.down = 199;
        bad.push_back(velocityLine(1, trial, w));
    }
    w = plain;
    w.rpm = 3001;
    bad.push_back(velocityLine(1, trial, w));
    w = plain;
    w.rpm = 6000;
    bad.push_back(velocityLine(1, trial, w));
    w = plain;
    w.probe = 2;
    bad.push_back(velocityLine(1, trial, w));
    {
        // The protocol 8 line: the same fields without the probe's (and without protocol 12's reverse field).
        const std::string current = velocityLine(1, trial, plain);
        const std::string eleven = current.substr(0, current.rfind(','));
        bad.push_back(eleven.substr(0, eleven.rfind(',')));
        const std::string fast = velocityLine(1, trial, probe);
        const std::string fastEleven = fast.substr(0, fast.rfind(','));
        bad.push_back(fastEleven.substr(0, fastEleven.rfind(',')) + ",-1,0");
    }
    for (const std::string& text : bad) {
        E::RoutePlan untouched;
        if (E::parseRouteCommand(text.data(), text.size(), untouched))
            std::fprintf(stderr, "accepted: %s\n", text.c_str());
        CHECK(!E::parseRouteCommand(text.data(), text.size(), untouched));
        CHECK(untouched.kind == E::RouteKind::NONE && untouched.trial == 0);
    }
    // A plan built in code is judged the same way.
    probe.rpm = 6000;
    const std::string top = velocityLine(1, trial, probe);
    CHECK(E::parseRouteCommand(top.data(), top.size(), p) && E::routePlanValid(p));
    E::RoutePlan built = p;
    built.rangeProbe = false;
    CHECK(!E::routePlanValid(built));
    built.rpm = 3000;
    CHECK(E::routePlanValid(built));
    built = p;
    built.rampUpMs = 199;
    CHECK(!E::routePlanValid(built));
    built = p;
    built.rampDownMs = 199;
    CHECK(!E::routePlanValid(built));
    built = p;
    built.rpm = 6001;
    CHECK(!E::routePlanValid(built));
    // The longest velocity line, the probe's and the reverse field included, fits ROUTE_LINE with its integrity
    // field.
    VelocitySpec longest;
    longest.rpm = 6000;
    longest.probe = 1;
    longest.reverse = 1;
    longest.up = longest.down = 2000;
    longest.deadline = 55000;
    longest.duration = 44999; // A QUICK_STOP's time after due exceeds its stop interval (S19).
    longest.interval = 5000;
    longest.stopInterval = 10000;
    longest.kind = 2;
    longest.record = longest.dt = longest.vid = longest.pc = longest.rev = 4294967295ul;
    longest.hw = longest.sw = longest.mc = longest.fc = 65535;
    uint32_t big = 4294967294u;
    const std::string line = velocityLine(2, big, longest);
    CHECK(line.size() + 10 <= E::ROUTE_LINE && E::parseRouteCommand(line.data(), line.size(), p) && p.rangeProbe &&
          p.reverse);
}
void testEnableFaultGuardRoutes() {
    scenario = "attended guard options are explicit and independently scoped";
    E::RoutePlan plan;
    uint32_t trial = 0;
    VelocitySpec spec;
    const auto parse = [&](const std::string& line) {
        return E::parseRouteCommand(line.data(), line.size(), plan);
    };
    const std::string enable = "E1,7,1,1,0,0,0,0,10000,900";
    CHECK(parse(enable) && plan.guardExperiments == 0);
    CHECK(parse(enable + ",2") && plan.guardExperiments == 2);
    CHECK(!parse(enable + ",6"));
    {
        std::unique_ptr<Rig> cancel(new Rig);
        Drive& node = cancel->driver.drives[0];
        releasedModeThreeKept(node, 15256);
        node.mode = 1;
        uint32_t first = 0;
        qualified(*cancel, first);
        const auto& result = cancel->run("E1,7,1,2,1,32848,5000,6,10000,1300,6");
        CHECK(result.enableRequested && result.failure == E::RouteFailure::ACTION);
        const auto& parent = cancel->one.enableAction();
        CHECK(parent.outcome == M::ActionOutcome::CANCELLED && parent.uncertain);
        // The owner queued 000F in the same service turn and withdrew it unsent.
        CHECK(parent.commandEvidenceMask == 7 && !parent.commandHistory[2].protocolAcknowledged);
        CHECK(parent.commandHistory[1].protocolAcknowledged && !parent.commandHistory[2].transmissionPossible);
        CHECK(cancel->one.wordSevenGuard().state == E::WordSevenGuardState::FINISHED);
        CHECK(cancel->downloadsFrom(0) == 3 && cancel->one.clearAction().commandHistory[0].protocolAcknowledged);
        // This fake does not change state for word zero. Its ACK cannot settle release.
        CHECK(cancel->one.clearAction().uncertain);
        cancel->turns(500);
        CHECK(cancel->downloadsFrom(0) == 3);
    }
    CHECK(!parse(enable + ",1") && !parse(enable + ",3"));
    CHECK(!parse(velocityLine(1, trial, spec) + ",1"));
    spec.probe = 1;
    CHECK(parse(velocityLine(1, trial, spec) + ",3") && plan.guardExperiments == 3);
    spec.attended = 0;
    CHECK(!parse(velocityLine(1, trial, spec) + ",1") && !parse(velocityLine(1, trial, spec) + ",2"));
    spec.attended = 1;
    spec.rpm = 3300;
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    releasedModeThree(d);
    d.subdivision = 51200;
    qualified(*r, trial);
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& refused = r->run(velocityLine(1, trial, spec));
    CHECK(refused.failure == E::RouteFailure::REFUSED && refused.statusPresent &&
          refused.statusDetail == 2816000 && downloads(*r, first, 1).empty());
    CHECK(has(r->dump(), "command pulse rate exceeds the project ceiling"));
    r->release();
    d.trapWord = 7;
    d.trapVelocity = 27;
    const E::RouteRecord& fault = r->run(velocityLine(1, trial, spec) + ",1");
    CHECK(fault.failure != E::RouteFailure::NONE && fault.velocityRequested);
    CHECK(r->one.velocityAction().enableFault == L::EnableFaultSignal::WORD_SEVEN_SPEED);
    CHECK(r->route.enableFaultHold(1).signal() == L::EnableFaultSignal::WORD_SEVEN_SPEED);
    CHECK(r->route.enableFaultHold(2).signal() == L::EnableFaultSignal::NONE);
    const auto& guard = r->one.wordSevenGuard();
    CHECK(guard.state == E::WordSevenGuardState::REFUSED && !guard.releaseOperation);
    const std::string text = r->dump();
    CHECK(has(text, "TRIAL_ENABLE_FAULT signal=1") && has(text, "the drive may need a power cycle"));
    r->release();
    const size_t held = r->driver.requests.size();
    CHECK(std::strcmp(r->start(velocityLine(1, trial, spec) + ",1"), "enable-fault") == 0);
    CHECK(r->driver.requests.size() == held);
}
// A range probe through the route and the library on this fake's mode 3, which turns at whatever 60FF it
// was given: the run is the library's attended experiment with VelocityEvidence::rangeProbe, claims
// nothing, and its 60FF is the line's rate. Every value is this fake's, never a drive's.
void testVelocityRangeProbe() {
    for (unsigned rpm : {61u, 3000u, 6000u}) {
        scenario = rpm == 61 ? "velocity-range-probe-61" : rpm == 3000 ? "velocity-range-probe-3000"
                                                                        : "velocity-range-probe-6000";
        std::unique_ptr<Rig> r(new Rig);
        releasedModeThree(r->driver.drives[0]);
        uint32_t trial = 0;
        qualified(*r, trial);
        VelocitySpec spec;
        spec.rpm = rpm;
        spec.probe = 1;
        VelocitySpec quiet = spec;
        quiet.attended = 0;
        CHECK(std::strcmp(r->start(velocityLine(1, trial, quiet)), "unattended") == 0);
        const size_t first = r->driver.requests.size();
        const E::RouteRecord& v = r->run(velocityLine(1, trial, spec));
        if (v.failure != E::RouteFailure::NONE)
            std::fprintf(stderr, "%s", r->dump().c_str());
        CHECK(v.failure == E::RouteFailure::NONE && v.velocityRequested && v.plan.rangeProbe);
        CHECK(v.motionTotal == 2 && v.caseCount == 1); // Counted as every velocity, with its own stop.
        const L::VelocityContext& c = r->one.velocityAction();
        CHECK(c.state == M::ActionState::SUCCEEDED && c.rate.effectiveNative == int64_t(rpm) && c.runningObserved);
        CHECK(c.evidence.gate == L::VelocityGate::ATTENDED_EXPERIMENT && c.evidence.rangeProbe &&
              !c.evidence.startQualified && !c.evidence.stopQualified && !c.evidence.reverseQualified &&
              c.evidence.maximumForwardRpm == rpm);
        const std::vector<M::Frame> sent = downloads(*r, first, 1);
        const uint8_t target[8] = {0x23, 0xff, 0x60, 0, uint8_t(rpm), uint8_t(rpm >> 8), 0, 0};
        CHECK(sent.size() == 7 && frameIs(sent[0], target));
        const std::string text = r->dump();
        char plan[160];
        std::snprintf(plan, sizeof plan,
                      "TRIAL_PLAN route=velocity node=1 trial=%lu attended=1 rpm=%u up=200 down=200 dur=12000 "
                      "interval=5000 deadline=15500 kind=1 probe=1 reverse=0 si=0\n",
                      static_cast<unsigned long>(trial), rpm);
        CHECK(has(text, plan) && has(text, " gate=2 start=0 stop=0 ") &&
              has(text, " fc=0123 probe=1 reverseProbe=0\n"));
        r->release();
    }
    // Refused before anything is admitted or counted: a plan built in code with a probe ramp under 200 ms,
    // or above 3000 rpm without the probe, as the parser refuses the line.
    scenario = "velocity-range-probe-plan";
    std::unique_ptr<Rig> r(new Rig);
    releasedModeThree(r->driver.drives[0]);
    uint32_t trial = 0;
    qualified(*r, trial);
    VelocitySpec spec;
    spec.probe = 1;
    spec.rpm = 6000;
    E::RoutePlan p;
    const std::string line = velocityLine(1, trial, spec);
    CHECK(E::parseRouteCommand(line.data(), line.size(), p));
    const size_t first = r->driver.requests.size();
    E::RoutePlan shortRamp = p;
    shortRamp.rampUpMs = 199;
    const char* refusal = r->route.begin(shortRamp, r->console.now);
    CHECK(refusal && std::strcmp(refusal, "plan") == 0);
    E::RoutePlan unprobed = p;
    unprobed.rangeProbe = false;
    refusal = r->route.begin(unprobed, r->console.now);
    CHECK(refusal && std::strcmp(refusal, "plan") == 0);
    CHECK(!r->route.record() && r->route.motionAdmissions() == 0 && r->driver.requests.size() == first);
}
// ------------------------------------------------------------------- prompt 59 item 4 (protocol 12)
// The V line's last field, the reverse probe: 0 or 1 after the range probe. The rate field keeps its ranges, 1..3000
// and 1..6000 with the range probe, as the magnitude; the protocol 11 line, which has no such field, is refused.
void testParseReverse() {
    scenario = "parse-reverse";
    E::RoutePlan p;
    uint32_t trial = 0;
    VelocitySpec reverse;
    reverse.reverse = 1;
    for (unsigned rpm : {1u, 6u, 60u, 61u, 3000u}) {
        reverse.rpm = rpm;
        const std::string line = velocityLine(1, trial, reverse);
        CHECK(E::parseRouteCommand(line.data(), line.size(), p) && p.kind == E::RouteKind::VELOCITY && p.reverse &&
              !p.rangeProbe && p.rpm == rpm && E::routePlanValid(p));
    }
    VelocitySpec both = reverse;
    both.probe = 1;
    for (unsigned rpm : {1u, 3001u, 6000u}) {
        both.rpm = rpm;
        const std::string line = velocityLine(1, trial, both);
        CHECK(E::parseRouteCommand(line.data(), line.size(), p) && p.reverse && p.rangeProbe && p.rpm == rpm);
    }
    // Without the field's 1 nothing changed: a positive rate.
    const std::string plain = velocityLine(1, trial);
    CHECK(E::parseRouteCommand(plain.data(), plain.size(), p) && !p.reverse && !p.rangeProbe);
    std::vector<std::string> bad;
    VelocitySpec w = reverse;
    w.rpm = 0;
    bad.push_back(velocityLine(1, trial, w));
    w.rpm = 3001; // Above 3000 only with the range probe, reverse or not.
    bad.push_back(velocityLine(1, trial, w));
    w = both;
    w.rpm = 6001;
    bad.push_back(velocityLine(1, trial, w));
    w = both;
    w.rpm = 6000;
    w.up = 199;
    bad.push_back(velocityLine(1, trial, w));
    w = reverse;
    w.reverse = 2;
    bad.push_back(velocityLine(1, trial, w));
    reverse.rpm = 6;
    {
        // A signed rate is no form of this line: the sign is the reverse field's alone.
        const std::string line = velocityLine(1, trial, VelocitySpec());
        size_t at = 0;
        for (unsigned comma = 0; comma < 3; ++comma)
            at = line.find(',', at) + 1;
        bad.push_back(line.substr(0, at) + "-" + line.substr(at));
        // The protocol 11 line, without the reverse field, and the field as -1 or with one field more.
        const std::string current = velocityLine(1, trial, reverse);
        bad.push_back(current.substr(0, current.rfind(',')));
        bad.push_back(current.substr(0, current.rfind(',')) + ",-1");
        bad.push_back(current + ",0,0");
    }
    for (const std::string& text : bad) {
        E::RoutePlan untouched;
        if (E::parseRouteCommand(text.data(), text.size(), untouched))
            std::fprintf(stderr, "accepted: %s\n", text.c_str());
        CHECK(!E::parseRouteCommand(text.data(), text.size(), untouched));
        CHECK(untouched.kind == E::RouteKind::NONE && untouched.trial == 0);
    }
    // A plan built in code is judged the same way: the reverse field changes no range.
    const std::string line = velocityLine(1, trial, reverse);
    CHECK(E::parseRouteCommand(line.data(), line.size(), p) && E::routePlanValid(p));
    E::RoutePlan built = p;
    built.rpm = 3001;
    CHECK(!E::routePlanValid(built));
    built.rangeProbe = true;
    CHECK(E::routePlanValid(built));
}
// Reverse probes through the route and the library on this fake's mode 3, which turns at whatever 60FF it was
// given, here negative: the route requests -rpm under VelocityEvidence::reverseProbe, 60FF goes out as its two's
// complement, 606C reads the negative rate and the run's own HALT settles it. Then a fake that turns against its
// 60FF: its enable report ends the run before running is observed, and the run's own HALT follows. Every value is
// this fake's, never a drive's: no direction of a CL86-C is shown.
void testVelocityReverse() {
    struct Case {
        unsigned rpm, probe;
    };
    const Case cases[] = {{6, 0}, {60, 0}, {3000, 1}};
    for (const Case& k : cases) {
        scenario = k.rpm == 6 ? "velocity-reverse-6" : k.rpm == 60 ? "velocity-reverse-60" : "velocity-reverse-3000";
        std::unique_ptr<Rig> r(new Rig);
        releasedModeThree(r->driver.drives[0]);
        uint32_t trial = 0;
        qualified(*r, trial);
        VelocitySpec spec;
        spec.rpm = k.rpm;
        spec.probe = k.probe;
        spec.reverse = 1;
        const size_t first = r->driver.requests.size();
        const E::RouteRecord& v = r->run(velocityLine(1, trial, spec));
        if (v.failure != E::RouteFailure::NONE)
            std::fprintf(stderr, "%s", r->dump().c_str());
        CHECK(v.failure == E::RouteFailure::NONE && v.velocityRequested && v.plan.reverse);
        CHECK(v.motionTotal == 2 && v.caseCount == 1); // Counted as every velocity, with its own stop.
        const L::VelocityContext& c = r->one.velocityAction();
        CHECK(c.state == M::ActionState::SUCCEEDED && c.completion == M::ActionCompletion::OBSERVED && !c.needsStop &&
              c.runningObserved && c.rate.effectiveNative == -int64_t(k.rpm) &&
              c.enableReport.velocity == -int32_t(k.rpm));
        CHECK(c.evidence.gate == L::VelocityGate::ATTENDED_EXPERIMENT && c.evidence.reverseProbe &&
              c.evidence.rangeProbe == bool(k.probe) && !c.evidence.reverseQualified && !c.evidence.startQualified &&
              !c.evidence.stopQualified && c.evidence.maximumReverseRpm == k.rpm &&
              c.evidence.maximumForwardRpm == k.rpm);
        const uint32_t raw = uint32_t(-int32_t(k.rpm));
        const uint8_t target[8] = {0x23, 0xff, 0x60, 0, uint8_t(raw), uint8_t(raw >> 8), uint8_t(raw >> 16),
                                   uint8_t(raw >> 24)},
                      halt[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0x01, 0, 0};
        const std::vector<M::Frame> sent = downloads(*r, first, 1);
        CHECK(sent.size() == 7 && frameIs(sent[0], target) && frameIs(sent[6], halt));
        if (k.rpm == 6) {
            const uint8_t minusSix[8] = {0x23, 0xff, 0x60, 0, 0xfa, 0xff, 0xff, 0xff};
            CHECK(frameIs(sent[0], minusSix) && r->driver.drives[0].velocityTarget == -6);
        }
        CHECK(!r->one.velocityNeedsStop());
        const std::string text = r->dump();
        char plan[200], evidence[80], summary[40], sample[40];
        std::snprintf(plan, sizeof plan,
                      "TRIAL_PLAN route=velocity node=1 trial=%lu attended=1 rpm=%u up=200 down=200 dur=12000 "
                      "interval=5000 deadline=15500 kind=1 probe=%u reverse=1 si=0\n",
                      static_cast<unsigned long>(trial), k.rpm, k.probe);
        std::snprintf(evidence, sizeof evidence, " max=%u reverse=0 ", k.rpm);
        std::snprintf(summary, sizeof summary, " rpm=-%u code=", k.rpm);
        std::snprintf(sample, sizeof sample, " velocity=-%u lo=", k.rpm);
        CHECK(has(text, plan) && has(text, evidence) && has(text, " fc=0123 probe=") &&
              has(text, " reverseProbe=1\n") && has(text, summary) && has(text, sample));
        CHECK(has(text, "TRIAL_VELOCITY own=1 state=2 ") && has(text, " needs=0 fenced=0 running=1 "));
        r->release();
    }
    {
        // Refused before anything is admitted or counted: a reverse plan above 3000 rpm without the range probe.
        scenario = "velocity-reverse-plan";
        std::unique_ptr<Rig> r(new Rig);
        releasedModeThree(r->driver.drives[0]);
        uint32_t trial = 0;
        qualified(*r, trial);
        VelocitySpec spec;
        spec.reverse = 1;
        E::RoutePlan p;
        const std::string line = velocityLine(1, trial, spec);
        CHECK(E::parseRouteCommand(line.data(), line.size(), p));
        p.rpm = 3001;
        const size_t first = r->driver.requests.size();
        const char* refusal = r->route.begin(p, r->console.now);
        CHECK(refusal && std::strcmp(refusal, "plan") == 0);
        CHECK(!r->route.record() && r->route.motionAdmissions() == 0 && r->driver.requests.size() == first);
        // Over the attended experiment's 60 rpm without the range probe: the library refuses before any write.
        spec.rpm = 61;
        const E::RouteRecord& v = r->run(velocityLine(1, trial, spec));
        CHECK(v.failure == E::RouteFailure::REFUSED && std::strcmp(v.why, "velocity") == 0 && !v.velocityRequested);
        CHECK(v.statusPresent && v.statusCode == int(M::Err::INVALID_CONFIG) &&
              v.statusDetail == int32_t(M::VelocityError::ARGUMENT) && downloads(*r, first, 1).empty());
        r->release();
    }
    scenario = "velocity-reverse-wrong-sign";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    releasedModeThree(d);
    d.reverseSpin = true;
    uint32_t trial = 0;
    qualified(*r, trial);
    VelocitySpec spec;
    spec.reverse = 1;
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& v = r->run(velocityLine(1, trial, spec));
    CHECK(v.failure == E::RouteFailure::ACTION && std::strcmp(v.why, "velocity") == 0 && v.velocityRequested);
    const L::VelocityContext& c = r->one.velocityAction();
    CHECK(c.state == M::ActionState::FAILED && c.firstFailure == M::ActionOutcome::OBSERVATION_SCOPE &&
          std::strcmp(c.status.msg, "reported velocity opposes the command") == 0);
    // The enable report itself ended the run, with 606C +6 against the -6 command, before running was observed.
    CHECK(!c.runningObserved && !c.runningPolls && c.enableReport.present && c.enableReport.velocity == 6 &&
          c.latest.velocity == 6 && c.observations == 3 && c.stopRequested && c.stopRequestedUs < c.stopDueUs);
    // Its own HALT left at once and settled the fence: that cycle had reported the drive running.
    CHECK(c.stopOperation && c.completion == M::ActionCompletion::OBSERVED && !c.needsStop &&
          !r->one.velocityNeedsStop());
    const uint8_t target[8] = {0x23, 0xff, 0x60, 0, 0xfa, 0xff, 0xff, 0xff},
                  halt[8] = {0x2b, 0x40, 0x60, 0, 0x0f, 0x01, 0, 0};
    const std::vector<M::Frame> sent = downloads(*r, first, 1);
    CHECK(sent.size() == 7 && frameIs(sent[0], target) && frameIs(sent[6], halt) && d.velocity == 0);
    const L::ActionContext& h = r->one.stopAction(L::StopKind::HALT);
    const E::RouteTerminal* stopTerminal = terminalOf(v, 0x6040, h.operation);
    CHECK(stopTerminal && stopTerminal->admittedUs < c.stopDueUs);
    const std::string text = r->dump();
    CHECK(has(text, "TRIAL_VELOCITY own=1 state=3 ") && has(text, " needs=0 fenced=0 running=0 ") &&
          has(text, " rpm=-6 code=") && has(text, " reverse=1 si=0\n") && has(text, " reverseProbe=1\n"));
    CHECK(has(text, "TRIAL_STOP kind=1 path=0 final=4 own=1 state=2 outcome=1 "));
}
// SUBDIVISION's line: K, node, trial, attended and the 2201 value, 400..51200.
std::string subdivisionLine(unsigned node, uint32_t& trial, unsigned value, unsigned attended = 1) {
    return "K" + std::to_string(node) + "," + id(trial) + "," + std::to_string(attended) + "," + std::to_string(value);
}
// The synthetic drive ignores 2201 downloads. A setting experiment that checks a new value takes
// its uploads from this script, in the route's order: DRIVER (2200 0 and the prior 2201), STATUS and
// MONITORS of a released drive (2100 as given, 6041 8050, mode 3), the readback and the read after it.
// Every value is this test's own.
std::vector<Captured> driverScript(uint16_t prior, uint16_t readback, uint16_t after, uint16_t monitor = 0x0011) {
    return {{0x2200, 0, 2, 0},      {0x2201, 0, 2, prior},     {0x2100, 0, 2, monitor}, {0x2101, 0, 2, 0xa580},
            {0x2102, 0, 2, 0xf008}, {0x6041, 0, 2, 0x8050},    {0x6061, 0, 1, 3},       {0x2200, 0, 2, 0},
            {0x2201, 0, 2, readback}, {0x2200, 0, 2, 0},       {0x2201, 0, 2, after}};
}
void scripted(Drive& d, const std::vector<Captured>& script) {
    d.script = script.data();
    d.scriptLength = unsigned(script.size());
    d.scriptAt = 0;
}
void testParseSubdivision() {
    scenario = "parse-subdivision";
    // Appended after ARM_WITNESS: every earlier route keeps the number its records were printed with.
    CHECK(unsigned(E::RouteKind::ARM_WITNESS) == 24 && unsigned(E::RouteKind::SUBDIVISION) == 25);
    CHECK(std::strcmp(E::routeName(E::RouteKind::SUBDIVISION), "subdivision") == 0);
    CHECK(L::SUBDIVISION_MINIMUM == 400 && L::SUBDIVISION_MAXIMUM == 51200);
    E::RoutePlan p;
    for (unsigned value : {400u, 1000u, 4000u, 10000u, 25600u, 51200u}) {
        uint32_t trial = 4;
        const std::string line = subdivisionLine(2, trial, value);
        CHECK(E::parseRouteCommand(line.data(), line.size(), p) && p.kind == E::RouteKind::SUBDIVISION && p.node == 2 &&
              p.trial == 5 && p.attended && p.subdivision == value && E::routePlanValid(p));
    }
    // Outside 400..51200 (0..399 and 51201..65535 stay untested on a drive), and every malformed form.
    const char* const bad[] = {"K1,5,1,399", "K1,5,1,0",   "K1,5,1,51201", "K1,5,1,65535", "K1,5,1,65536",
                               "K1,5,1,-1",  "K1,5,2,1000", "K1,5,1",       "K1,5,1,1000,0", "k1,5,1,1000",
                               "K0,5,1,1000", "K128,5,1,1000", "K1,0,1,1000",  "K1,5,1,+1000"};
    for (const char* text : bad) {
        E::RoutePlan untouched;
        if (E::parseRouteCommand(text, std::strlen(text), untouched))
            std::fprintf(stderr, "accepted: %s\n", text);
        CHECK(!E::parseRouteCommand(text, std::strlen(text), untouched) && untouched.kind == E::RouteKind::NONE);
    }
    uint32_t trial = 0;
    const std::string line = subdivisionLine(1, trial, 10000);
    CHECK(E::parseRouteCommand(line.data(), line.size(), p));
    E::RoutePlan built = p;
    built.subdivision = 399;
    CHECK(!E::routePlanValid(built));
    built.subdivision = 51201;
    CHECK(!E::routePlanValid(built));
}
// Prompt 59 Part 3: one 2201 write through prepareSubdivisionSettings, its readback and a DRIVER read after
// it, the configuration epoch the write's notice reached and the session following it, as for 2202.
void testSubdivision() {
    scenario = "subdivision";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    uint32_t trial = 0;
    CHECK(std::strcmp(r->start(subdivisionLine(1, trial, 10000, 0)), "unattended") == 0);
    const uint32_t before = configuration(*r, 1);
    const std::vector<Captured> script = driverScript(1000, 10000, 10000);
    scripted(d, script);
    const E::RouteRecord& s = r->run(subdivisionLine(1, trial, 10000));
    d.script = nullptr;
    CHECK(d.scriptAt == script.size());
    CHECK(s.failure == E::RouteFailure::NONE && s.settingsPrepared && !s.settingsNoop && s.terminalCount == 12);
    CHECK(s.motionTotal == 0 && s.caseCount == 1 && r->route.motionAdmissions() == 0);
    size_t at = 0;
    expectUploads(*r, at, 1, DRIVER_GROUP, 2);
    expectUploads(*r, at, 1, STOP_STATE, 5);
    const uint8_t write[8] = {0x2b, 0x01, 0x22, 0, 0x10, 0x27, 0, 0}; // 2201 = 10000; 2200 is never written.
    CHECK(download(r->driver.requests[at++], 1, write));
    expectUploads(*r, at, 1, DRIVER_GROUP, 2);
    expectUploads(*r, at, 1, DRIVER_GROUP, 2);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(0) == 1);
    // One notice advanced the epoch once; the owner and the reopened session are at it, with no latest word.
    CHECK(s.configurationBefore == before && s.configurationAfter == before + 1 && s.configurationFollowed);
    CHECK(configuration(*r, 1) == before + 1 && r->one.isOpen() &&
          r->one.binding().configurationGeneration == before + 1 && !r->one.latestControl());
    CHECK(s.driverPresent[0] && s.driverPresent[1] && s.driverPresent[2] && s.driverSubdivision[0] == 1000 &&
          s.driverSubdivision[1] == 10000 && s.driverSubdivision[2] == 10000 && s.probeWritten && s.probeAcknowledged);
    std::string text = r->dump();
    CHECK(has(text, "route=subdivision failure=0 why=none "));
    CHECK(has(text, "TRIAL_PLAN route=subdivision node=1 trial=2 attended=1 value=10000\n"));
    CHECK(has(text, "TRIAL_LAST passed=1 blocks=0c "));
    CHECK(has(text, "TRIAL_SETTINGS prepared=1 noop=0 state=3 outcome=1 changed=2 confirmed=2 effects=1 uncertain=0 "
                    "cfg0=1 cfg1=2 followed=1\n"));
    CHECK(has(text, "TRIAL_DRIVER which=0 present=1 2200=0000 2201=1000\n"));
    CHECK(has(text, "TRIAL_DRIVER which=1 present=1 2200=0000 2201=10000\n"));
    CHECK(has(text, "TRIAL_DRIVER which=2 present=1 2200=0000 2201=10000\n"));
    CHECK(has(text, "TRIAL_SUBDIVISION requested=10000 written=1 outcome=0 ack=1 uncertain=0 abort=00000000\n"));
    CHECK(has(text, "object=2201:00 dir=1 outcome=0 ack=1"));
    r->release();
    // Later routes read at the new epoch through the reopened session.
    CHECK(r->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
    r->release();
    // The value the drive already holds: the library succeeds unchanged, nothing is sent, the epoch stays.
    size_t first = r->driver.requests.size();
    const std::vector<Captured> same = driverScript(10000, 0, 0);
    scripted(d, same);
    const E::RouteRecord& unchanged = r->run(subdivisionLine(1, trial, 10000));
    d.script = nullptr;
    CHECK(d.scriptAt == 7);
    CHECK(unchanged.failure == E::RouteFailure::NONE && std::strcmp(unchanged.why, "unchanged") == 0 &&
          unchanged.settingsNoop && unchanged.terminalCount == 7 && r->downloadsFrom(first) == 0);
    CHECK(!unchanged.configurationFollowed && unchanged.configurationAfter == unchanged.configurationBefore &&
          configuration(*r, 1) == before + 1);
    text = r->dump();
    CHECK(has(text, "TRIAL_DRIVER which=0 present=1 2200=0000 2201=10000\n") &&
          has(text, "TRIAL_DRIVER which=1 present=0 ") && has(text, "TRIAL_DRIVER which=2 present=0 "));
    CHECK(has(text, "TRIAL_SUBDIVISION requested=10000 written=0 outcome=255 ack=0 uncertain=0 abort=00000000\n"));
    r->release();
    // Back to 1000, at the epoch after that.
    const std::vector<Captured> back = driverScript(10000, 1000, 1000);
    scripted(d, back);
    CHECK(r->run(subdivisionLine(1, trial, 1000)).failure == E::RouteFailure::NONE && configuration(*r, 1) == before + 2);
    d.script = nullptr;
    r->release();
    // Three per route and node, counted whatever the outcome, and never motion; 2202 keeps its own count.
    CHECK(std::strcmp(r->start(subdivisionLine(1, trial, 4000)), "budget") == 0 && r->route.motionAdmissions() == 0);
    CHECK(r->run(limitsLine(1, trial, 0)).failure == E::RouteFailure::NONE);
    r->release();
    // Nothing else on the wire: never 6040, 6060 or a save, only the three settings downloads.
    for (const M::Frame& f : downloads(*r, 0, 1))
        CHECK(indexOf(f) == 0x2201 || indexOf(f) == 0x2202);
    // A plan built in code outside 400..51200 is refused before anything.
    E::RoutePlan p;
    const std::string line = subdivisionLine(2, trial, 400);
    CHECK(E::parseRouteCommand(line.data(), line.size(), p));
    p.subdivision = 399;
    first = r->driver.requests.size();
    CHECK(std::strcmp(r->route.begin(p, r->console.now), "plan") == 0 && r->driver.requests.size() == first);
}
// Prompt 57: the release trials' route. The measured table chooses the word from the fresh report, an already
// released report sends nothing, and every other report is refused before TX; the experiment word is the line's.
void testRelease() {
    scenario = "release";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    d.mode = 1;
    d.releaseWords = true; // Word 6 reports the release, as row 1's 8031/0011.
    CHECK(std::strcmp(r->start("r1,1,0,0,0,3,200"), "unattended") == 0);
    E::RoutePlan plan;
    for (const char* bad : {"r1,1,1,0,6,3,200", "r1,1,1,1,3,3,200", "r1,1,1,1,7,3,200"}) {
        const std::string line = bad;
        CHECK(!E::parseRouteCommand(line.data(), line.size(), plan) || std::strcmp(r->start(line), "plan") == 0);
    }
    r->heartbeat(1);
    size_t first = r->driver.requests.size();
    const E::RouteRecord& released = r->run("r1,2,1,0,0,3,200");
    // Motion class since fix round c: one 6040 word that frees the shaft.
    CHECK(released.failure == E::RouteFailure::NONE && released.releaseRequested && released.motionTotal == 1 &&
          released.caseCount == 1);
    size_t at = first;
    expectUploads(*r, at, 1, IDENTITY, 9); // Prompt 57: the release compares the identity.
    const Address control[] = {{0x2500, 0}, {0x2501, 0}};
    expectUploads(*r, at, 1, control, 2);
    expectUploads(*r, at, 1, FULL, 9);
    const uint8_t word6[8] = {0x2b, 0x40, 0x60, 0, 6, 0, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, word6) && r->downloadsFrom(first) == 1);
    const L::ActionContext& c = r->one.clearAction();
    CHECK(c.actionKind == M::ActionKind::RELEASE && c.state == M::ActionState::SUCCEEDED &&
          c.release.decision.row == L::ReleaseRow::POWER_UP_IDLE && c.release.decision.word == 6);
    // This fake's firmware fields are its own: the word ran, flagged firmware unqualified.
    CHECK(c.release.identity.outcome == L::IdentityOutcome::CONFIRMED && c.release.identity.firmwareUnqualified &&
          c.release.identity.observed.firmwareCode == FIRMWARE);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_PLAN route=release node=1 trial=2 attended=1 cycles=3 interval=200 word=0000 experiment=0\n"));
    CHECK(has(text, "TRIAL_RELEASE own=1 row=1 refusal=0 word=0006 send=1 experiment=0 "));
    r->release();
    // Now released (8031/0011): the table answers already released, nothing sent.
    first = r->driver.requests.size();
    const E::RouteRecord& again = r->run("r1,3,1,0,0,3,200");
    CHECK(again.failure == E::RouteFailure::NONE && r->downloadsFrom(first) == 0);
    CHECK(r->one.clearAction().release.decision.row == L::ReleaseRow::ALREADY_RELEASED);
    CHECK(has(r->dump(), " send=0 "));
    r->release();
    // A running report on node 2: refused before TX with the table's reason.
    Drive& two = r->driver.drives[1];
    two.mode = 1;
    two.monitor = uint16_t(two.monitor | L::MONITOR_RUNNING);
    r->heartbeat(2);
    first = r->driver.requests.size();
    const E::RouteRecord& moving = r->run("r2,4,1,0,0,3,200");
    CHECK(moving.failure == E::RouteFailure::REFUSED && std::strcmp(moving.why, "release") == 0 &&
          moving.statusPresent && r->downloadsFrom(first) == 0);
}
// Prompt 57: the explicit save route. Its identity, state and motion parameter reads, then one 2300=2 download
// through the library's save with no review guard set; its acknowledgement claims no durability, and the epoch
// advance is followed as after a settings write. A lost or refused reply stays uncertain and nothing is resent.
// Prompt 61: 2300 is read before the download and after its acknowledgement, 2300=0 is never written, and the
// saves are counted per node with the optional persistencePerNode cap, not settingsPerCase.
void testSave() {
    scenario = "save";
    std::unique_ptr<Rig> r(new Rig);
    std::unique_ptr<E::SaveWork> save(new E::SaveWork);
    Drive& d = r->driver.drives[0];
    CHECK(std::strcmp(r->start("s1,1,0"), "unattended") == 0);
    CHECK(std::strcmp(r->start("s1,1,1"), "memory") == 0); // No SaveWork yet.
    CHECK(r->route.attachSaveWork(*save) && !r->route.attachSaveWork(*save) && r->route.saveWorkAttached());
    const uint32_t before = configuration(*r, 1);
    const E::RouteRecord& ok = r->run("s1,2,1");
    CHECK(ok.failure == E::RouteFailure::NONE && ok.savePrepared && ok.terminalCount == 20 && ok.motionTotal == 0);
    CHECK(ok.save2300Present[0] && ok.save2300Present[1] && ok.save2300[0] == 0 && ok.save2300[1] == 0);
    CHECK(ok.saveState == uint8_t(L::PersistenceState::ACKNOWLEDGED) && ok.saveAttempts == 1 && !ok.saveUncertain &&
          ok.saveGuardsOff == L::PERSISTENCE_GUARDS_REVIEW &&
          ok.saveExecution == uint8_t(M::ActionExecution::ACKNOWLEDGED));
    size_t at = 0;
    expectUploads(*r, at, 1, IDENTITY, 9);
    expectUploads(*r, at, 1, STOP_STATE, 5);
    const Address motion[] = {{0x6081, 0}, {0x6083, 0}, {0x6084, 0}};
    expectUploads(*r, at, 1, motion, 3);
    const Address persistence[] = {{0x2300, 0}};
    expectUploads(*r, at, 1, persistence, 1); // 2300 before the save, under its own one-use grant.
    const uint8_t write[8] = {0x2b, 0x00, 0x23, 0, 0x02, 0, 0, 0}; // 2300 = 2, save parameters.
    CHECK(download(r->driver.requests[at++], 1, write));
    expectUploads(*r, at, 1, persistence, 1); // And after its acknowledgement, at the new epoch.
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(0) == 1);
    CHECK(ok.configurationBefore == before && ok.configurationAfter == before + 1 && ok.configurationFollowed &&
          configuration(*r, 1) == before + 1 && r->one.isOpen());
    std::string text = r->dump();
    CHECK(has(text, "route=save failure=0 "));
    CHECK(has(text, "TRIAL_PLAN route=save node=1 trial=2 attended=1\n"));
    CHECK(has(text, "TRIAL_SAVE prepared=1 state=2 ") && has(text, " attempts=1 guardsOff=0f uncertain=0 written=1 wire=0 ack=1 "));
    CHECK(has(text, " followed=1 r2300a=0 r2300b=0\n"));
    r->release();
    d.writesOnly = true; // The abort and the silence below meet the download only: 2300 before it still reads.
    for (unsigned lost = 0; lost < 2; ++lost) {
        // A lost reply and a refused one: one download each, uncertain, never resent.
        (lost ? d.silentIndex : d.abortIndex) = 0x2300;
        const size_t first = r->driver.requests.size();
        const E::RouteRecord& failed = r->run(lost ? "s1,4,1" : "s1,3,1");
        CHECK(failed.failure == E::RouteFailure::SERVICE && std::strcmp(failed.why, "uncertain") == 0);
        CHECK(failed.saveUncertain && failed.saveAttempts == 1 &&
              failed.saveState == uint8_t(L::PersistenceState::FAILED));
        // 2300 was read before the download; no read after a failed one, and the route ends there.
        CHECK(failed.save2300Present[0] && !failed.save2300Present[1] && has(r->dump(), " r2300a=0 r2300b=-1\n"));
        r->turns(500);
        CHECK(r->downloadsFrom(first) == 1);
        (lost ? d.silentIndex : d.abortIndex) = 0;
        r->release();
        r->turns(2000); // The lost reply's cleanup and the owner's marker, as after any lost reply.
    }
    // A running report, on node 2 (three per route and node): the library refuses the save before its download.
    r->driver.drives[1].monitor = uint16_t(r->driver.drives[1].monitor | L::MONITOR_RUNNING);
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& running = r->run("s2,5,1");
    CHECK(running.failure == E::RouteFailure::REFUSED && std::strcmp(running.why, "save") == 0 &&
          running.statusPresent && r->downloadsFrom(first) == 0);
    r->release();
    // The per-node save cap (prompt 61): three admissions on node 1 so far. Set to 3 it refuses the fourth before
    // anything is sent, whatever settingsPerCase says; cleared, the same save is admitted again.
    CHECK(r->route.persistenceAdmissions(1) == 3 && r->route.persistenceAdmissions(2) == 1 &&
          E::RouteCaps::campaign().persistencePerNode == 4);
    E::RouteCaps caps;
    caps.persistencePerNode = 3;
    r->route.setCaps(caps);
    size_t sent = r->driver.requests.size();
    CHECK(std::strcmp(r->start("s1,6,1"), "budget") == 0 && r->driver.requests.size() == sent);
    caps.persistencePerNode = 1; // Node 2 holds one admission: its next save is refused too.
    r->route.setCaps(caps);
    CHECK(std::strcmp(r->start("s2,7,1"), "budget") == 0 && r->driver.requests.size() == sent);
    caps.persistencePerNode = 0;
    caps.settingsPerCase = 1; // The settings cap no longer counts saves.
    r->route.setCaps(caps);
    r->driver.drives[1].monitor = uint16_t(r->driver.drives[1].monitor & ~L::MONITOR_RUNNING);
    const E::RouteRecord& again = r->run("s2,8,1");
    CHECK(again.failure == E::RouteFailure::NONE && again.saveAttempts == 1 && r->route.persistenceAdmissions(2) == 2);
    r->release();
    // Never a 2300=0 (no rearm is documented) and never a second download of one save: every 2300 download sent
    // was 2, one per admitted save that reached its download.
    unsigned saves = 0;
    for (const M::Frame& f : r->driver.requests)
        if ((f.data[0] & 0xe0) == 0x20 && f.data[1] == 0x00 && f.data[2] == 0x23 && f.data[3] == 0) {
            CHECK(f.data[4] == 0x02 && f.data[5] == 0);
            ++saves;
        }
    CHECK(saves == 4);
}
// Prompt 61: the explicit factory restore route. The backup record of five typed groups, never complete, then the
// restore's prerequisites, 2300 before, one 2300=1 download with the backup guard set, and 2300 after; nothing is
// re-applied, retried or rearmed. A backup group the drive refuses ends the route before any download, and the
// per-node cap counts restores with saves.
void testRestore() {
    scenario = "restore";
    namespace X = MotorControlCANExample;
    std::unique_ptr<Rig> r(new Rig);
    std::unique_ptr<E::SaveWork> save(new E::SaveWork);
    Drive& d = r->driver.drives[0];
    CHECK(std::strcmp(r->start("f1,1,0"), "unattended") == 0);
    CHECK(std::strcmp(r->start("f1,1,1"), "memory") == 0); // No SaveWork yet.
    CHECK(r->route.attachSaveWork(*save));
    d.abortIndex = 0x2500; // CONTROL, the backup's fourth group.
    const E::RouteRecord& refused = r->run("f1,2,1");
    CHECK(refused.failure == E::RouteFailure::SERVICE && !refused.savePrepared && r->downloadsFrom(0) == 0);
    CHECK(r->route.backup(1)->recordId == 2 && r->route.backup(1)->groupsRead != X::BACKUP_GROUPS_SUPPORTED &&
          !r->route.backup(1)->complete && !r->route.backup(3));
    d.abortIndex = 0;
    r->release();
    // F-H1 (fix round f2): this fake's 2100 reads 0001, not released: the backup is recorded, then the route
    // refuses before preparing the restore, and nothing is written.
    size_t first = r->driver.requests.size();
    const E::RouteRecord& held = r->run("f1,3,1");
    CHECK(held.failure == E::RouteFailure::PREREQUISITE && std::strcmp(held.why, "released") == 0 &&
          !held.savePrepared && r->downloadsFrom(first) == 0 && held.backupRecord == 3 && !held.backupPrinted);
    CHECK(has(r->dump(), "TRIAL_BACKUP record=3 fields=20 groups=008f unknownGroups=7f70 unknown=07 complete=0 "
                         "printed=0 printedUs=0\n"));
    r->release();
    d.monitor = 0x0011; // Released.
    // F-M6: without the backup print the route holds, then ends before TX.
    r->printBackup = false;
    first = r->driver.requests.size();
    CHECK(!r->start("f1,4,1"));
    for (unsigned i = 0; i < 80000 && r->route.active() && !r->route.backupPrintPending(); ++i)
        r->turn();
    CHECK(r->route.backupPrintPending());
    // Neither a truncated header nor a truncated final field can count as printed.
    char shortLine[8] = "keep";
    bool last = true;
    CHECK(!r->route.formatBackupLine(X::BACKUP_FIELDS, shortLine, sizeof shortLine, &last));
    CHECK(!last && std::strcmp(shortLine, "keep") == 0);
    CHECK(!r->route.formatBackupLine(0, shortLine, sizeof shortLine));
    CHECK(std::strcmp(shortLine, "keep") == 0 && r->route.backupPrintPending());
    char field[128];
    CHECK(r->route.formatBackupLine(X::BACKUP_FIELDS, field, sizeof field, &last) && last);
    CHECK(std::strncmp(field, "BACKUP_FIELD ", 13) == 0);
    r->turns(E::ROUTE_BACKUP_PRINT_US / 1000 + 1);
    CHECK(!r->route.active() && r->route.record() && r->route.record()->terminal);
    const E::RouteRecord& unprinted = *r->route.record();
    CHECK(unprinted.failure == E::RouteFailure::DEADLINE && std::strcmp(unprinted.why, "backup-print") == 0 &&
          !unprinted.savePrepared && !unprinted.backupPrinted && r->downloadsFrom(first) == 0);
    CHECK(r->backupText.empty());
    r->release();
    r->printBackup = true;
    first = r->driver.requests.size();
    const E::RouteRecord& ok = r->run("f1,5,1");
    CHECK(ok.failure == E::RouteFailure::NONE && ok.savePrepared && ok.terminalCount == 37 && ok.motionTotal == 0);
    CHECK(ok.saveState == uint8_t(L::PersistenceState::ACKNOWLEDGED) && ok.saveAttempts == 1 && !ok.saveUncertain &&
          ok.saveGuardsOff == L::PERSISTENCE_GUARDS_REVIEW); // The backup guard was set.
    CHECK(ok.save2300Present[0] && ok.save2300Present[1]);
    CHECK(ok.backupRecord == 5 && ok.backupFields == X::BACKUP_FIELDS && ok.backupGroups == X::BACKUP_GROUPS_SUPPORTED &&
          ok.backupUnknownGroups == (X::BACKUP_GROUPS_ALL & ~X::BACKUP_GROUPS_SUPPORTED) &&
          ok.backupUnknown == X::BACKUP_UNKNOWN_ALL && !ok.backupComplete && !r->route.backup(1)->complete);
    size_t at = first;
    const Address driver[] = {{0x2200, 0}, {0x2201, 0}};
    const Address limits[] = {{0x2202, 0}, {0x607d, 0}, {0x607d, 1}, {0x607d, 2}};
    const Address io[] = {{0x2400, 0}, {0x2400, 1}, {0x2400, 2}, {0x2400, 3}, {0x2400, 4},
                          {0x2400, 5}, {0x2400, 6}, {0x2400, 7}, {0x2400, 8}};
    const Address control[] = {{0x2500, 0}, {0x2501, 0}};
    const Address motion[] = {{0x6081, 0}, {0x6083, 0}, {0x6084, 0}};
    const Address persistence[] = {{0x2300, 0}};
    expectUploads(*r, at, 1, driver, 2);
    expectUploads(*r, at, 1, limits, 4);
    expectUploads(*r, at, 1, io, 9);
    expectUploads(*r, at, 1, control, 2);
    expectUploads(*r, at, 1, IDENTITY, 9);
    expectUploads(*r, at, 1, STOP_STATE, 5);
    expectUploads(*r, at, 1, motion, 3);
    expectUploads(*r, at, 1, persistence, 1);
    const uint8_t write[8] = {0x2b, 0x00, 0x23, 0, 0x01, 0, 0, 0}; // 2300 = 1, restore factory settings.
    // The backup's typed values were printed before the download was requested.
    CHECK(ok.backupPrinted && r->backupRequests <= at);
    CHECK(download(r->driver.requests[at++], 1, write));
    expectUploads(*r, at, 1, persistence, 1);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(first) == 1);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_PLAN route=restore node=1 trial=5 attended=1\n"));
    CHECK(has(text, "TRIAL_RESTORE prepared=1 state=2 ") && has(text, " guardsOff=0f uncertain=0 written=1 wire=0 ack=1 "));
    CHECK(has(text, "TRIAL_BACKUP record=5 fields=20 groups=008f unknownGroups=7f70 unknown=07 complete=0 printed=1 "));
    // The printed lines: the header, then one per field in recording order, the raw bits and the write class.
    CHECK(has(r->backupText, "TRIAL_BACKUP_VALUES trial=5 node=1 record=5 fields=20 groups=008f\n"));
    CHECK(has(r->backupText, "BACKUP_FIELD trial=5 n=0 object=2200:00 raw="));
    CHECK(has(r->backupText, "object=6083:00 raw=00000008 write=1\n"));
    CHECK(std::count(r->backupText.begin(), r->backupText.end(), '\n') == 21);
    r->release();
    // F-M6: that restore may have taken effect, so its backup is not replaced without the explicit flag; begin
    // refuses before any read. The compare route has no backup on node 2.
    CHECK(r->route.restoreEffects(1) && !r->route.restoreEffects(2) && !r->route.restoreEffects(3));
    r->route.setCaps(E::RouteCaps()); // Four admissions reached the campaign cap; the cap is tested below.
    size_t sent = r->driver.requests.size();
    CHECK(std::strcmp(r->start("f1,6,1"), "backup") == 0);
    CHECK(std::strcmp(r->start("f1,6,1,0"), "backup") == 0);
    CHECK(std::strcmp(r->start("c2,6"), "backup") == 0 && r->driver.requests.size() == sent);
    // The read-only compare: the five groups again, no write; 6083 changed since the backup.
    d.rampUp = 250;
    const E::RouteRecord& compared = r->run("c1,6");
    CHECK(compared.failure == E::RouteFailure::NONE && compared.compared && compared.compareBackupRecord == 5 &&
          compared.terminalCount == 20 && r->downloadsFrom(sent) == 0 && r->driver.requests.size() == sent + 20);
    CHECK(save->comparison.unchanged == 19 && save->comparison.reapply == 1 && save->comparison.changed == 0 &&
          save->reapply.writes == 1u << unsigned(X::BackupWrite::MOTION) && save->reapply.motion.rampUpTimeMs == 8);
    text = r->dump();
    CHECK(has(text, "TRIAL_COMPARE record=5 after=6 compared=1 fields=20 unchanged=19 reapply=1 changed=0 notReread=0 "
                    "writes=02 groupsUnknown=7f70 complete=0\n"));
    CHECK(has(text, "COMPARE_FIELD n=") &&
          has(text, " object=6083:00 backup=00000008 now=000000fa reread=1 change=1 write=1\n"));
    CHECK(has(text, "COMPARE_REAPPLY writes=02 rpm=7 up=8 down=9 "));
    r->release();
    // With the flag the backup is replaced: a fresh record, and again kept after its restore.
    first = r->driver.requests.size();
    const E::RouteRecord& replaced = r->run("f1,7,1,1");
    CHECK(replaced.failure == E::RouteFailure::NONE && replaced.backupRecord == 7 && r->downloadsFrom(first) == 1 &&
          r->route.backup(1)->recordId == 7 && r->route.restoreEffects(1));
    r->release();
    CHECK(std::strcmp(r->start("f1,8,1"), "backup") == 0);
    // Five persistence admissions on node 1, the refused ones included: a cap of 5 refuses the next restore and
    // the next save before anything is sent.
    CHECK(r->route.persistenceAdmissions(1) == 5);
    E::RouteCaps caps;
    caps.persistencePerNode = 5;
    r->route.setCaps(caps);
    sent = r->driver.requests.size();
    CHECK(std::strcmp(r->start("f1,8,1,1"), "budget") == 0 && std::strcmp(r->start("s1,8,1"), "budget") == 0 &&
          r->driver.requests.size() == sent);
    // A trial number not above the last one fails before any read (O-L5).
    CHECK(std::strcmp(r->start("f1,7,1,1"), "trial") == 0 && r->driver.requests.size() == sent);
    // The flag belongs to the restore alone, and is 0 or 1.
    E::RoutePlan untouched;
    CHECK(!E::parseRouteCommand("f1,9,1,2", 8, untouched) && !E::parseRouteCommand("s1,9,1,1", 8, untouched) &&
          !E::parseRouteCommand("c1,9,1", 6, untouched));
}
// The library's refusals send nothing; a drive that stores another value, a lost reply and an abort end the
// route with the write's terminal and whatever readback arrived on record, and nothing is sent again.
void testSubdivisionFailures() {
    scenario = "subdivision-unreleased";
    std::unique_ptr<Rig> r(new Rig); // This fake's 2100 reads 0001: not released.
    r->driver.drives[0].subdivision = 0; // Deliberately return zero even after a download.
    uint32_t trial = 0;
    const E::RouteRecord& held = r->run(subdivisionLine(1, trial, 10000));
    CHECK(held.failure == E::RouteFailure::REFUSED && std::strcmp(held.why, "settings") == 0 && held.statusPresent &&
          !held.settingsPrepared && r->downloadsFrom(0) == 0 && held.terminalCount == 7);
    CHECK(std::strcmp(held.statusMessage, "2201 change refused unless 2100 reports released") == 0);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL_STATUS code=") && has(text, "TRIAL_DRIVER which=0 present=1 2200=0000 2201=0\n") &&
          has(text, "TRIAL_SUBDIVISION requested=10000 written=0 outcome=255 "));
    r->release();
    scenario = "subdivision-alarm";
    Drive& d = r->driver.drives[0];
    d.monitor = uint16_t(0x0011 | L::MONITOR_ALARM);
    const E::RouteRecord& alarm = r->run(subdivisionLine(1, trial, 10000));
    CHECK(alarm.failure == E::RouteFailure::REFUSED && r->downloadsFrom(0) == 0 && configuration(*r, 1) == 1);
    r->release();
    // This fake keeps its configured zero after the download: the transaction fails, the raw zero stays on record,
    // no DRIVER read follows, and the epoch the notice reached is followed.
    scenario = "subdivision-readback-differs";
    d.monitor = 0x0011;
    const E::RouteRecord& differs = r->run(subdivisionLine(1, trial, 10000));
    CHECK(differs.failure == E::RouteFailure::SERVICE && std::strcmp(differs.why, "settings") == 0);
    CHECK(differs.probeWritten && differs.probeAcknowledged && !differs.probeUncertain && differs.driverPresent[1] &&
          differs.driverSubdivision[1] == 0 && !differs.driverPresent[2] && differs.terminalCount == 10);
    CHECK(r->downloadsFrom(0) == 1 && differs.configurationAfter == differs.configurationBefore + 1);
    text = r->dump();
    CHECK(has(text, "TRIAL_DRIVER which=1 present=1 2200=0000 2201=0\n") && has(text, "TRIAL_DRIVER which=2 present=0 ") &&
          has(text, "TRIAL_SUBDIVISION requested=10000 written=1 outcome=0 ack=1 uncertain=0 abort=00000000\n"));
    r->release();
    // A lost reply to the write: uncertain, never sent again, no readback.
    scenario = "subdivision-lost";
    Drive& e = r->driver.drives[1];
    e.monitor = 0x0011;
    e.silentIndex = 0x2201;
    e.writesOnly = true;
    size_t first = r->driver.requests.size();
    const E::RouteRecord& lost = r->run(subdivisionLine(2, trial, 10000));
    CHECK(lost.failure == E::RouteFailure::SERVICE && std::strcmp(lost.why, "uncertain") == 0);
    CHECK(lost.settingsEffects && lost.settingsUncertain && lost.probeWritten && lost.probeUncertain &&
          !lost.probeAcknowledged && !lost.driverPresent[1] && lost.driverReadback == 0);
    CHECK(downloads(*r, first, 2).size() == 1);
    CHECK(has(r->dump(), "TRIAL_SUBDIVISION requested=10000 written=1 "));
    r->turns(500);
    CHECK(downloads(*r, first, 2).size() == 1);
    // An abort of the write: its code on record, no readback.
    scenario = "subdivision-abort";
    std::unique_ptr<Rig> a(new Rig);
    Drive& f = a->driver.drives[0];
    f.monitor = 0x0011;
    f.abortIndex = 0x2201;
    f.abortCode = 0x06090030;
    f.writesOnly = true;
    const E::RouteRecord& aborted = a->run(subdivisionLine(1, trial, 51200));
    CHECK(aborted.failure == E::RouteFailure::SERVICE && aborted.probeWritten && !aborted.probeAcknowledged &&
          aborted.probeAbort == 0x06090030u && aborted.driverReadback == 0 && a->downloadsFrom(0) == 1);
    const uint8_t top[8] = {0x2b, 0x01, 0x22, 0, 0x00, 0xc8, 0, 0}; // 51200 = C800.
    CHECK(frameIs(downloads(*a, 0, 1)[0], top));
    CHECK(has(a->dump(), " abort=06090030\n"));
}
// ------------------------------------------------- protocol 13: one 2500 loop selector write
// LOOP's line: l (lowercase, every capital is taken), node, trial, attended and the 2500 code, 0..2.
std::string loopLine(unsigned node, uint32_t& trial, unsigned code, unsigned attended = 1) {
    return "l" + std::to_string(node) + "," + id(trial) + "," + std::to_string(attended) + "," + std::to_string(code);
}
const Address CONTROL_GROUP[] = {{0x2500, 0}, {0x2501, 0}};
// This fake keeps no 2500 of its own (2500 reads 0, 2501 reads 1, and it ignores a download), so a route that
// needs other values takes its uploads from this script, in the route's order: CONTROL (the prior 2500 and 2501),
// STATUS and MONITORS (2100 as given, 6041 8050, mode 3), the readback and the read after it. Every value is this
// test's own; 2501 = 4000 repeats what both specimens reported (docs/tuning.md), it shows nothing here.
std::vector<Captured> controlScript(uint16_t prior, uint16_t readback, uint16_t after, uint16_t encoder = 4000,
                                    uint16_t monitor = 0x0011) {
    return {{0x2500, 0, 2, prior},   {0x2501, 0, 2, encoder}, {0x2100, 0, 2, monitor}, {0x2101, 0, 2, 0xa580},
            {0x2102, 0, 2, 0xf008},  {0x6041, 0, 2, 0x8050},  {0x6061, 0, 1, 3},       {0x2500, 0, 2, readback},
            {0x2501, 0, 2, encoder}, {0x2500, 0, 2, after},   {0x2501, 0, 2, encoder}};
}
void testParseLoop() {
    scenario = "parse-loop";
    // Appended after CONTROLWORD: every earlier route keeps the number its records were printed with.
    CHECK(unsigned(E::RouteKind::CONTROLWORD) == 26 && unsigned(E::RouteKind::LOOP) == 27);
    CHECK(std::strcmp(E::routeName(E::RouteKind::LOOP), "loop") == 0);
    CHECK(unsigned(L::LoopMode::INEFFECTIVE) == 0 && unsigned(L::LoopMode::CLOSED_LOOP) == 2);
    E::RoutePlan p;
    for (unsigned code : {0u, 1u, 2u}) {
        uint32_t trial = 4;
        const std::string line = loopLine(2, trial, code);
        CHECK(E::parseRouteCommand(line.data(), line.size(), p) && p.kind == E::RouteKind::LOOP && p.node == 2 &&
              p.trial == 5 && p.attended && p.loopMode == code && E::routePlanValid(p));
    }
    // Only the documented 0..2 (EN86/ZH86 p19), and every malformed form. The capital L is RELATIVE's longer line.
    const char* const bad[] = {"l1,5,1,3",   "l1,5,1,255", "l1,5,1,256", "l1,5,1,65535", "l1,5,1,-1",
                               "l1,5,2,1",   "l1,5,1",     "l1,5,1,1,0", "L1,5,1,1",     "l0,5,1,1",
                               "l128,5,1,1",   "l1,0,1,1",   "l1,5,1,+1",  "l1,5,1,",      "l1,5,1,0x1"};
    for (const char* text : bad) {
        E::RoutePlan untouched;
        if (E::parseRouteCommand(text, std::strlen(text), untouched))
            std::fprintf(stderr, "accepted: %s\n", text);
        CHECK(!E::parseRouteCommand(text, std::strlen(text), untouched) && untouched.kind == E::RouteKind::NONE);
    }
    uint32_t trial = 0;
    const std::string line = loopLine(1, trial, 1);
    CHECK(E::parseRouteCommand(line.data(), line.size(), p));
    E::RoutePlan built = p;
    built.loopMode = 3;
    CHECK(!E::routePlanValid(built));
    // The host's line: `Tl`, the command byte and then the route, with its integrity field.
    const std::string text = "l1,7,1,2";
    char crc[9];
    std::snprintf(crc, sizeof crc, "%08lx", static_cast<unsigned long>(E::routeLineCrc(text.data(), text.size())));
    const std::string signedLine = text + ",K" + crc;
    size_t body = 0;
    CHECK(E::checkRouteIntegrity(signedLine.data(), signedLine.size(), body) && body == text.size());
    CHECK(E::parseRouteCommand(signedLine.data(), body, p) && p.kind == E::RouteKind::LOOP && p.loopMode == 2);
}
// Protocol 13 (backlog S21): one 2500 write through prepareControlSettings, its readback and a CONTROL read after
// it, the configuration epoch the write's notice reached and the session following it, as for 2201.
void testLoop() {
    scenario = "loop";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    uint32_t trial = 0;
    CHECK(std::strcmp(r->start(loopLine(1, trial, 1, 0)), "unattended") == 0);
    const uint32_t before = configuration(*r, 1);
    // Closed loop to open loop, the S21 question.
    const std::vector<Captured> script = controlScript(2, 1, 1);
    scripted(d, script);
    const E::RouteRecord& s = r->run(loopLine(1, trial, 1));
    d.script = nullptr;
    CHECK(d.scriptAt == script.size());
    CHECK(s.failure == E::RouteFailure::NONE && s.settingsPrepared && !s.settingsNoop && s.terminalCount == 12);
    CHECK(s.motionTotal == 0 && s.caseCount == 1 && r->route.motionAdmissions() == 0);
    size_t at = 0;
    expectUploads(*r, at, 1, CONTROL_GROUP, 2);
    expectUploads(*r, at, 1, STOP_STATE, 5);
    const uint8_t write[8] = {0x2b, 0x00, 0x25, 0, 0x01, 0, 0, 0}; // 2500 = 1; 2501 is never written.
    CHECK(download(r->driver.requests[at++], 1, write));
    expectUploads(*r, at, 1, CONTROL_GROUP, 2);
    expectUploads(*r, at, 1, CONTROL_GROUP, 2);
    CHECK(at == r->driver.requests.size() && r->downloadsFrom(0) == 1);
    // One notice advanced the epoch once; the owner and the reopened session are at it, with no latest word.
    CHECK(s.configurationBefore == before && s.configurationAfter == before + 1 && s.configurationFollowed);
    CHECK(configuration(*r, 1) == before + 1 && r->one.isOpen() &&
          r->one.binding().configurationGeneration == before + 1 && !r->one.latestControl());
    CHECK(s.controlPresent[0] && s.controlPresent[1] && s.controlPresent[2] && s.controlLoop[0] == 2 &&
          s.controlLoop[1] == 1 && s.controlLoop[2] == 1 && s.controlEncoder[0] == 4000 &&
          s.controlEncoder[1] == 4000 && s.controlEncoder[2] == 4000 && s.controlReadback == 3);
    CHECK(s.probeWritten && s.probeAcknowledged && !s.probeUncertain && s.probeAbort == 0);
    std::string text = r->dump();
    CHECK(has(text, "route=loop failure=0 why=none "));
    CHECK(has(text, "TRIAL_PLAN route=loop node=1 trial=2 attended=1 value=1\n"));
    CHECK(has(text, "TRIAL_LAST passed=1 blocks=0c "));
    CHECK(has(text, "TRIAL_SETTINGS prepared=1 noop=0 state=3 outcome=1 changed=1 confirmed=1 effects=1 uncertain=0 "
                    "cfg0=1 cfg1=2 followed=1\n"));
    CHECK(has(text, "TRIAL_CONTROL_GROUP which=0 present=1 2500=2 2501=4000\n"));
    CHECK(has(text, "TRIAL_CONTROL_GROUP which=1 present=1 2500=1 2501=4000\n"));
    CHECK(has(text, "TRIAL_CONTROL_GROUP which=2 present=1 2500=1 2501=4000\n"));
    CHECK(has(text, "TRIAL_LOOP requested=1 written=1 outcome=0 ack=1 uncertain=0 abort=00000000\n"));
    CHECK(has(text, "object=2500:00 dir=1 outcome=0 ack=1"));
    r->release();
    // Later routes read at the new epoch through the reopened session.
    CHECK(r->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
    r->release();
    // The selector the drive already holds: the library succeeds unchanged, nothing is sent, the epoch stays.
    size_t first = r->driver.requests.size();
    const std::vector<Captured> same = controlScript(1, 0, 0);
    scripted(d, same);
    const E::RouteRecord& unchanged = r->run(loopLine(1, trial, 1));
    d.script = nullptr;
    CHECK(d.scriptAt == 7);
    CHECK(unchanged.failure == E::RouteFailure::NONE && std::strcmp(unchanged.why, "unchanged") == 0 &&
          unchanged.settingsNoop && unchanged.terminalCount == 7 && r->downloadsFrom(first) == 0);
    CHECK(!unchanged.configurationFollowed && unchanged.configurationAfter == unchanged.configurationBefore &&
          configuration(*r, 1) == before + 1);
    text = r->dump();
    CHECK(has(text, "TRIAL_CONTROL_GROUP which=0 present=1 2500=1 2501=4000\n") &&
          has(text, "TRIAL_CONTROL_GROUP which=1 present=0 ") && has(text, "TRIAL_CONTROL_GROUP which=2 present=0 "));
    CHECK(has(text, "TRIAL_LOOP requested=1 written=0 outcome=255 ack=0 uncertain=0 abort=00000000\n"));
    r->release();
    // Back to closed loop, at the epoch after that.
    const std::vector<Captured> back = controlScript(1, 2, 2);
    scripted(d, back);
    CHECK(r->run(loopLine(1, trial, 2)).failure == E::RouteFailure::NONE && configuration(*r, 1) == before + 2);
    d.script = nullptr;
    r->release();
    // Three per route and node, counted whatever the outcome, and never motion; 2201 keeps its own count (an
    // unchanged 1000 here, nothing sent).
    CHECK(std::strcmp(r->start(loopLine(1, trial, 1)), "budget") == 0 && r->route.motionAdmissions() == 0);
    const std::vector<Captured> driver = driverScript(1000, 1000, 1000);
    scripted(d, driver);
    CHECK(r->run(subdivisionLine(1, trial, 1000)).failure == E::RouteFailure::NONE);
    d.script = nullptr;
    r->release();
    // Code 0, noneffective, is the library's to admit on CL86_C: written as given, on node 2's own count.
    Drive& e = r->driver.drives[1];
    first = r->driver.requests.size();
    const std::vector<Captured> zero = controlScript(1, 0, 0);
    scripted(e, zero);
    const E::RouteRecord& ineffective = r->run(loopLine(2, trial, 0));
    e.script = nullptr;
    CHECK(ineffective.failure == E::RouteFailure::NONE && ineffective.caseCount == 1 && e.scriptAt == zero.size());
    const uint8_t none[8] = {0x2b, 0x00, 0x25, 0, 0x00, 0, 0, 0};
    const std::vector<M::Frame> sent = downloads(*r, first, 2);
    CHECK(sent.size() == 1 && frameIs(sent[0], none));
    r->release();
    // Nothing else on node 1's wire: never 6040, 6060, 2501 or a save, only the two 2500 downloads.
    for (const M::Frame& f : downloads(*r, 0, 1))
        CHECK(indexOf(f) == 0x2500 || indexOf(f) == 0x2201);
    CHECK(downloads(*r, 0, 1).size() == 2);
    // A plan built in code outside 0..2 is refused before anything.
    E::RoutePlan p;
    const std::string line = loopLine(2, trial, 1);
    CHECK(E::parseRouteCommand(line.data(), line.size(), p));
    p.loopMode = 3;
    first = r->driver.requests.size();
    CHECK(std::strcmp(r->route.begin(p, r->console.now), "plan") == 0 && r->driver.requests.size() == first);
}
// The route's released rule and the library's refusals send nothing; a drive that stores another selector, a
// lost reply and an abort end the route with the write's terminal and whatever readback arrived on record, and
// nothing is sent again.
void testLoopFailures() {
    scenario = "loop-unreleased";
    std::unique_ptr<Rig> r(new Rig); // This fake's 2100 reads 0001: not released. 2500 reads 0, 2501 reads 1.
    uint32_t trial = 0;
    const E::RouteRecord& held = r->run(loopLine(1, trial, 1));
    CHECK(held.failure == E::RouteFailure::PREREQUISITE && std::strcmp(held.why, "released") == 0 &&
          !held.statusPresent && !held.settingsPrepared && r->downloadsFrom(0) == 0 && held.terminalCount == 7);
    std::string text = r->dump();
    CHECK(has(text, "route=loop failure=") && has(text, " why=released "));
    CHECK(has(text, "TRIAL_CONTROL_GROUP which=0 present=1 2500=0 2501=1\n") &&
          has(text, "TRIAL_CONTROL_GROUP which=1 present=0 ") &&
          has(text, "TRIAL_LOOP requested=1 written=0 outcome=255 "));
    r->release();
    scenario = "loop-alarm";
    Drive& d = r->driver.drives[0];
    d.monitor = uint16_t(0x0011 | L::MONITOR_ALARM);
    const E::RouteRecord& alarm = r->run(loopLine(1, trial, 1));
    CHECK(alarm.failure == E::RouteFailure::REFUSED && std::strcmp(alarm.why, "settings") == 0 &&
          alarm.statusPresent && !alarm.settingsPrepared && r->downloadsFrom(0) == 0 && configuration(*r, 1) == 1);
    CHECK(std::strcmp(alarm.statusMessage,
                      "clean reserved state with no running, alarm or undocumented report required") == 0);
    CHECK(has(r->dump(), "TRIAL_STATUS code="));
    r->release();
    scenario = "loop-running";
    d.monitor = uint16_t(0x0011 | L::MONITOR_RUNNING);
    const E::RouteRecord& running = r->run(loopLine(1, trial, 1));
    CHECK(running.failure == E::RouteFailure::REFUSED && std::strcmp(running.why, "settings") == 0 &&
          r->downloadsFrom(0) == 0);
    r->release();
    // Closed loop while 2501 reads 0: the library's own project rule.
    scenario = "loop-encoder-zero";
    std::unique_ptr<Rig> z(new Rig);
    const std::vector<Captured> zero = controlScript(1, 0, 0, 0);
    scripted(z->driver.drives[0], zero);
    const E::RouteRecord& encoder = z->run(loopLine(1, trial, 2));
    z->driver.drives[0].script = nullptr;
    CHECK(encoder.failure == E::RouteFailure::REFUSED && z->driver.drives[0].scriptAt == 7 && z->downloadsFrom(0) == 0);
    CHECK(std::strcmp(encoder.statusMessage, "closed loop refused while 2501 reads zero") == 0);
    z->release();
    // The drive answers the readback with the old selector: the transaction fails at 2500, which stays on record
    // raw, no 2501 readback and no CONTROL read follow, and the epoch the notice reached is followed.
    scenario = "loop-readback-differs";
    const std::vector<Captured> kept = controlScript(2, 2, 2);
    scripted(z->driver.drives[0], kept);
    const E::RouteRecord& differs = z->run(loopLine(1, trial, 1));
    z->driver.drives[0].script = nullptr;
    CHECK(differs.failure == E::RouteFailure::SERVICE && std::strcmp(differs.why, "settings") == 0);
    CHECK(z->driver.drives[0].scriptAt == 8 && differs.terminalCount == 9 && z->downloadsFrom(0) == 1);
    CHECK(differs.probeWritten && differs.probeAcknowledged && !differs.probeUncertain && differs.controlLoop[1] == 2 &&
          differs.controlReadback == 1 && !differs.controlPresent[1] && !differs.controlPresent[2]);
    CHECK(differs.configurationAfter == differs.configurationBefore + 1 && differs.configurationFollowed);
    text = z->dump();
    CHECK(has(text, "TRIAL_CONTROL_GROUP which=1 present=0 2500=2 2501=0\n") &&
          has(text, "TRIAL_CONTROL_GROUP which=2 present=0 ") &&
          has(text, "TRIAL_LOOP requested=1 written=1 outcome=0 ack=1 uncertain=0 abort=00000000\n"));
    z->release();
    // A lost reply to the write: uncertain, never sent again, no readback.
    scenario = "loop-lost";
    Drive& e = r->driver.drives[1];
    e.monitor = 0x0011;
    e.silentIndex = 0x2500;
    e.writesOnly = true;
    size_t first = r->driver.requests.size();
    const E::RouteRecord& lost = r->run(loopLine(2, trial, 1));
    CHECK(lost.failure == E::RouteFailure::SERVICE && std::strcmp(lost.why, "uncertain") == 0);
    CHECK(lost.settingsEffects && lost.settingsUncertain && lost.probeWritten && lost.probeUncertain &&
          !lost.probeAcknowledged && !lost.controlPresent[1] && lost.controlReadback == 0);
    CHECK(downloads(*r, first, 2).size() == 1);
    CHECK(has(r->dump(), "TRIAL_LOOP requested=1 written=1 "));
    r->turns(500);
    CHECK(downloads(*r, first, 2).size() == 1);
    // An abort of the write: its code on record, no readback.
    scenario = "loop-abort";
    std::unique_ptr<Rig> a(new Rig);
    Drive& f = a->driver.drives[0];
    f.monitor = 0x0011;
    f.abortIndex = 0x2500;
    f.abortCode = 0x06090030;
    f.writesOnly = true;
    const E::RouteRecord& aborted = a->run(loopLine(1, trial, 2));
    CHECK(aborted.failure == E::RouteFailure::SERVICE && aborted.probeWritten && !aborted.probeAcknowledged &&
          aborted.probeAbort == 0x06090030u && aborted.controlReadback == 0 && a->downloadsFrom(0) == 1);
    const uint8_t closed[8] = {0x2b, 0x00, 0x25, 0, 0x02, 0, 0, 0};
    CHECK(frameIs(downloads(*a, 0, 1)[0], closed));
    CHECK(has(a->dump(), " abort=06090030\n"));
}
// ------------------------------------------------- protocol 11: one reviewed non-enabling controlword
std::string controlwordLine(unsigned node, uint32_t& trial, unsigned word, unsigned cycles = 3, unsigned interval = 100,
                            unsigned attended = 1) {
    return "T" + std::to_string(node) + "," + id(trial) + "," + std::to_string(attended) + "," + std::to_string(word) +
           "," + std::to_string(cycles) + "," + std::to_string(interval);
}
// This fake as node 1 read after trial 5323's 2301 clear: 6041=8010, 2100=0001, mode 3, 606C 0, which no other
// route admits. Every response to a word here is this fake's own choice (0006 sets low bits 001 and, with
// releaseWords, 2100 released; 000B clears the low bits and sets released; 0000 and 0080 change nothing):
// nothing shows what a CL86-C does.
void lowBitsZero(Drive& d) {
    d.mode = 3;
    d.monitor = 0x0001;
    d.status = 0x8010;
    d.velocity = 0;
    d.position = 6761;
    d.releaseWords = true;
}
void testParseControlword() {
    scenario = "parse-controlword";
    // Appended after SUBDIVISION: every earlier route keeps the number its records were printed with.
    CHECK(unsigned(E::RouteKind::SUBDIVISION) == 25 && unsigned(E::RouteKind::CONTROLWORD) == 26);
    CHECK(std::strcmp(E::routeName(E::RouteKind::CONTROLWORD), "controlword") == 0);
    // Only the reviewed set; never a word with bits 0, 1 and 2 all set.
    for (unsigned word = 0; word <= 0xffff; ++word) {
        const bool reviewed = word == 0x0000 || word == 0x0006 || word == 0x000b || word == 0x0080;
        CHECK(E::controlwordReviewed(uint16_t(word)) == reviewed);
        CHECK(!reviewed || (word & 0x0007) != 0x0007);
    }
    E::RoutePlan p;
    for (unsigned word : {0u, 6u, 11u, 128u}) {
        uint32_t t = 4;
        const std::string line = controlwordLine(2, t, word, 10, 2000);
        CHECK(E::parseRouteCommand(line.data(), line.size(), p) && p.kind == E::RouteKind::CONTROLWORD &&
              p.node == 2 && p.trial == 5 && p.attended && p.controlword == word && p.cycles == 10 &&
              p.intervalMs == 2000);
    }
    const char* const bad[] = {"T1,5,1,7,3,100",   "T1,5,1,15,3,100",  "T1,5,1,31,3,100",  "T1,5,1,271,3,100",
                               "T1,5,1,1,3,100",   "T1,5,1,2,3,100",   "T1,5,1,127,3,100", "T1,5,1,129,3,100",
                               "T1,5,1,134,3,100", "T1,5,1,6,0,100",   "T1,5,1,6,11,100",  "T1,5,1,6,3,99",
                               "T1,5,1,6,3,2001",  "T1,5,2,6,3,100",   "T1,5,1,6,3",       "T1,5,1,6,3,100,0",
                               "T1,5,1,-6,3,100",  "T1,5,1,0x6,3,100", "T1,5,1,+6,3,100",  "T0,5,1,6,3,100",
                               "T128,5,1,6,3,100",   "T1,0,1,6,3,100",   "t1,5,1,6,3,100",   "T1,5,1,,3,100"};
    for (const char* text : bad) {
        E::RoutePlan untouched;
        if (E::parseRouteCommand(text, std::strlen(text), untouched))
            std::fprintf(stderr, "accepted: %s\n", text);
        CHECK(!E::parseRouteCommand(text, std::strlen(text), untouched));
        CHECK(untouched.kind == E::RouteKind::NONE && untouched.trial == 0);
    }
    // The host's line: `TT`, the command byte and then the route, with its integrity field.
    CHECK(E::routeLineCrc("T1,5,1,6,3,100", 14) == 0xda04cd66u); // zlib.crc32(b"TT1,5,1,6,3,100")
    const std::string sent = signLine("T1,5,1,6,3,100");
    size_t body = 0;
    CHECK(E::checkRouteIntegrity(sent.data(), sent.size(), body) && body == 14 &&
          E::parseRouteCommand(sent.data(), body, p) && p.controlword == 6);
    // A plan built in code is judged as the parser judges a line: a forbidden or unknown word is refused
    // before anything is admitted, whatever the field's range would hold.
    const std::string line = "T1,9,1,6,3,100";
    CHECK(E::parseRouteCommand(line.data(), line.size(), p) && E::routePlanValid(p));
    std::unique_ptr<Rig> r(new Rig);
    lowBitsZero(r->driver.drives[0]);
    for (unsigned word : {0x0007u, 0x000fu, 0x001fu, 0x010fu, 0x0001u, 0x0086u, 0x008fu, 0xffffu}) {
        E::RoutePlan built = p;
        built.controlword = uint16_t(word);
        CHECK(!E::routePlanValid(built) && std::strcmp(r->route.begin(built, r->console.now), "plan") == 0);
    }
    CHECK(r->driver.requests.empty() && !r->route.record() && r->route.motionAdmissions() == 0);
}
// The admitted word: one fresh full read, the one 6040 download, the stated cycles each kept, one more full read,
// nothing else. Each reviewed word is its exact frame.
void testControlword() {
    scenario = "controlword";
    std::unique_ptr<Rig> r(new Rig);
    Drive& d = r->driver.drives[0];
    lowBitsZero(d);
    uint32_t trial = 0;
    CHECK(refusedAs(r->start(controlwordLine(1, trial, 6, 3, 100, 0)), "unattended"));
    // Neither eligibility nor RouteWork is needed: the write is the route's own, under its own grant.
    std::unique_ptr<Rig> bare(new Rig(false));
    lowBitsZero(bare->driver.drives[0]);
    uint32_t bareTrial = 0;
    CHECK(bare->run(controlwordLine(1, bareTrial, 6)).failure == E::RouteFailure::NONE);
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& v = r->run(controlwordLine(1, trial, 6, 3, 100));
    CHECK(v.failure == E::RouteFailure::NONE && v.checkPassed && !v.firstPresent && v.cycles == 3);
    CHECK(v.controlMarked == 0 && !v.controlEnabled && !v.controlMoving);
    CHECK(v.probeWritten && v.probeOutcome == uint8_t(C::SdoOutcome::SUCCESS) && v.probeAcknowledged &&
          !v.probeUncertain && v.probeAbort == 0);
    // Motion class, as every 6040 write: one admission on its own row.
    CHECK(v.motionTotal == 1 && v.caseCount == 1 && r->route.motionAdmissions() == 1);
    size_t at = first;
    expectUploads(*r, at, 1, FULL, 9);
    const uint8_t write[8] = {0x2b, 0x40, 0x60, 0, 0x06, 0, 0, 0};
    CHECK(download(r->driver.requests[at++], 1, write));
    for (unsigned cycle = 0; cycle < 3; ++cycle)
        expectUploads(*r, at, 1, IMAGE, 7);
    expectUploads(*r, at, 1, FULL, 9);
    CHECK(at == r->driver.requests.size() && v.terminalCount == 9 + 1 + 3 * 7 + 9);
    CHECK(downloads(*r, first, 1).size() == 1 && downloads(*r, first, 2).empty());
    // Each cycle kept, the first right after the acknowledgement and the rest at least the interval apart.
    CHECK(v.controlCycles[0].statusword == 0x8011 && v.controlCycles[0].monitor == 0x0011 &&
          v.controlCycles[2].statusword == 0x8011 && v.controlCycles[0].blocks == 0x1c);
    CHECK(v.controlCycleUs[1] - v.controlCycleUs[0] >= 100000 && v.controlCycleUs[2] - v.controlCycleUs[1] >= 100000 &&
          v.controlCycleUs[3] == 0);
    std::string text = r->dump();
    CHECK(has(text, "TRIAL id=2 node=1 route=controlword failure=0 why=none "));
    CHECK(has(text, "TRIAL_PLAN route=controlword node=1 trial=2 attended=1 word=0006 cycles=3 interval=100\n"));
    CHECK(has(text, "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0001 6041=8010 6061=03 6064=6761 "
                    "606c=0\n"));
    CHECK(has(text, "TRIAL_LAST passed=1 blocks=1d 1001=00 603f=0000 2100=0011 6041=8011 6061=03 6064=6761 "
                    "606c=0\n"));
    CHECK(has(text, "TRIAL_CONTROL prior=0 pword=0000 pop=0 pus=0 latest=1 word=0006 "));
    CHECK(has(text, "TRIAL_CONTROLWORD word=0006 tx=2b40600006000000 written=1 outcome=0 ack=1 uncertain=0 "
                    "abort=00000000 cycles=3 marked=0 enabled=0 moving=0 alert=0\n"));
    for (const char* which : {"which=1 ", "which=2 ", "which=3 "})
        CHECK(has(text, (std::string("TRIAL_CONTROLWORD_CYCLE ") + which + "us=").c_str()));
    CHECK(!has(text, "TRIAL_CONTROLWORD_CYCLE which=4 ") && !has(text, "TRIAL_FIRST "));
    CHECK(has(text, " blocks=1c 2100=0011 6041=8011 6061=03 6064=6761 606c=0 enabled=0 moving=0\n"));
    CHECK(has(text, " object=6040:00 dir=1 outcome=0 ack=1 "));
    r->release();
    // The word is the session's own write: the enable refuses after it in this boot.
    CHECK(refusedAs(r->start("E1," + id(trial) + ",1,1,1,32823,5000,120,10000,900"), "history"));
    // Two more on node 1 reach the per-case cap of three; the fourth is refused before anything is sent.
    lowBitsZero(d);
    for (unsigned i = 0; i < 2; ++i) {
        CHECK(r->run(controlwordLine(1, trial, 0, 1, 100)).failure == E::RouteFailure::NONE);
        r->release();
    }
    const size_t capped = r->driver.requests.size();
    CHECK(refusedAs(r->start(controlwordLine(1, trial, 0)), "budget") && r->driver.requests.size() == capped);
    CHECK(r->route.motionAdmissions() == 3);

    // Every reviewed word is its exact frame, once, at most ten cycles at up to 2000 ms.
    const struct {
        unsigned word;
        uint8_t lo, hi;
        uint16_t status, monitor;
    } words[] = {{0x0000, 0x00, 0, 0x8010, 0x0001},
                 {0x0006, 0x06, 0, 0x8011, 0x0011},
                 {0x000b, 0x0b, 0, 0x8010, 0x0011},
                 {0x0080, 0x80, 0, 0x8010, 0x0001}};
    for (const auto& w : words) {
        scenario = "controlword-frames";
        std::unique_ptr<Rig> f(new Rig);
        lowBitsZero(f->driver.drives[0]);
        uint32_t t = 0;
        const E::RouteRecord& y = f->run(controlwordLine(1, t, w.word, w.word == 0x80 ? 10 : 2, w.word ? 100 : 2000),
                                         120000);
        const std::vector<M::Frame> sent = downloads(*f, 0, 1);
        const uint8_t frame[8] = {0x2b, 0x40, 0x60, 0, w.lo, w.hi, 0, 0};
        CHECK(y.failure == E::RouteFailure::NONE && sent.size() == 1 && frameIs(sent[0], frame));
        CHECK(y.cycles == (w.word == 0x80 ? 10u : 2u) && y.last.statusword == w.status && y.last.monitor == w.monitor);
        CHECK(y.terminalCount == 9 + 1 + 7 * y.cycles + 9 && f->driver.drives[0].lastWord == w.word);
        if (!w.word)
            CHECK(y.controlCycleUs[1] - y.controlCycleUs[0] >= 2000000);
        char line[160];
        std::snprintf(line, sizeof line, "TRIAL_CONTROLWORD word=%04x tx=2b406000%02x%02x0000 written=1 outcome=0 ",
                      w.word, unsigned(w.lo), unsigned(w.hi));
        const std::string dumped = f->dump();
        CHECK(has(dumped, line) && has(dumped, w.word == 0x80 ? "TRIAL_CONTROLWORD_CYCLE which=10 " : " cycles=2 "));
    }
}
// Refused before the word, with nothing sent: each admission condition on the one fresh read, a changed latest
// word, and the starts the check admits (the fault bit either way, modes 0, 1, 3 and 6).
void testControlwordRefusals() {
    struct Case {
        const char* why;
        void (*apply)(Drive&);
    };
    const Case cases[] = {
        {"status", [](Drive& f) { f.status = 0x8037; }}, // The power-up report: low bits 111.
        {"status", [](Drive& f) { f.status = 0x8031; }}, // Ready to switch on, low bits 001: only 0000 from it.
        {"status", [](Drive& f) { f.status = 0x8033; }}, // Switched on, low bits 011: only 0000 from it.
        {"status", [](Drive& f) { f.status = 0x8027; }},
        {"status", [](Drive& f) { f.status = 0x8014; }}, // Bit 2 alone.
        {"running", [](Drive& f) { f.monitor = 0x0005; }},
        {"running", [](Drive& f) { f.monitor = 0x0015; }}, // The released latch is running too: refused here.
        {"velocity", [](Drive& f) { f.velocity = 1; }},
        {"velocity", [](Drive& f) { f.velocity = -30; }},
        {"mode", [](Drive& f) { f.mode = 2; }},
        {"mode", [](Drive& f) { f.mode = 4; }},
        {"mode", [](Drive& f) { f.mode = 0xff; }},
    };
    for (const Case& c : cases) {
        scenario = c.why;
        std::unique_ptr<Rig> s(new Rig);
        lowBitsZero(s->driver.drives[0]);
        c.apply(s->driver.drives[0]);
        uint32_t t = 0;
        const E::RouteRecord& y = s->run(controlwordLine(1, t, 6));
        if (std::strcmp(y.why, c.why) != 0)
            std::fprintf(stderr, "controlword %s: %s\n", c.why, y.why);
        CHECK(y.failure == E::RouteFailure::PREREQUISITE && std::strcmp(y.why, c.why) == 0 && !y.checkPassed);
        CHECK(s->downloadsFrom(0) == 0 && !y.probeWritten && y.cycles == 0 && y.terminalCount == 9);
        CHECK(y.motionTotal == 1 && y.caseCount == 1); // Counted at admission, as every motion route.
        CHECK(has(s->dump(), " written=0 outcome=255 ack=0 uncertain=0 abort=00000000 cycles=0 marked=0 enabled=0 "
                             "moving=0 alert=0\n"));
    }
    // Admitted: the fault bit set or clear, an alarm or fault code on record, and modes 0, 1, 3 and 6.
    const Case admitted[] = {
        {"fault-bit", [](Drive& f) { f.status = 0x8018; }},
        {"alarm", [](Drive& f) { f.monitor = uint16_t(0x0001 | L::MONITOR_ALARM); f.errorCode = 0xff05; f.errorRegister = 0x81; }},
        {"mode0", [](Drive& f) { f.mode = 0; }},
        {"mode1", [](Drive& f) { f.mode = 1; }},
        {"mode6", [](Drive& f) { f.mode = 6; }},
        {"released", [](Drive& f) { f.monitor = 0x0011; f.status = 0x8050; }},
    };
    for (const Case& c : admitted) {
        scenario = c.why;
        std::unique_ptr<Rig> s(new Rig);
        lowBitsZero(s->driver.drives[0]);
        c.apply(s->driver.drives[0]);
        uint32_t t = 0;
        const E::RouteRecord& y = s->run(controlwordLine(1, t, 0x80, 1, 100));
        CHECK(y.failure == E::RouteFailure::NONE && y.checkPassed && s->downloadsFrom(0) == 1 && y.cycles == 1);
    }

    // Another writer between the check and the word: the word recorded at admission is not the latest.
    scenario = "controlword-predecessor";
    std::unique_ptr<Rig> w(new Rig);
    lowBitsZero(w->driver.drives[0]);
    uint32_t trial = 0;
    const size_t mark = w->driver.requests.size();
    CHECK(!w->start(controlwordLine(1, trial, 6)));
    for (unsigned i = 0; i < 20000 && w->route.active() && w->route.record()->step < 2; ++i)
        w->turn();
    CHECK(w->route.active() && w->route.record()->checkPassed && w->downloadsFrom(mark) == 0);
    ownWord(*w, 0x0000);
    finishRoute(*w);
    CHECK(w->route.record()->failure == E::RouteFailure::PREREQUISITE &&
          std::strcmp(w->route.record()->why, "control") == 0 && !w->route.record()->probeWritten);
    CHECK(w->downloadsFrom(mark) == 1 && w->driver.drives[0].lastWord == 0); // Only the other writer's word.
}
// Word 0000 alone from a switched-on drive (backlog S21: node 2 at 8033, 2100=0001 after the velocity enable
// refused at word 7 in open loop, trial 5976). Admitted from low bits 001 and 011 under the other conditions;
// never from 111, never another word. What the drive does with it is the experiment: this fake either releases
// (disableVoltage) or keeps 8033, which the first read after the word marks as switched on.
void testControlwordSwitchedOn() {
    for (const uint16_t status : {uint16_t(0x8033), uint16_t(0x8031)}) {
        scenario = "controlword-disable";
        std::unique_ptr<Rig> r(new Rig);
        Drive& d = r->driver.drives[0];
        lowBitsZero(d);
        d.status = status;
        d.disableVoltage = true;
        uint32_t trial = 0;
        const E::RouteRecord& y = r->run(controlwordLine(1, trial, 0, 3, 100));
        const uint8_t frame[8] = {0x2b, 0x40, 0x60, 0, 0, 0, 0, 0};
        const std::vector<M::Frame> sent = downloads(*r, 0, 1);
        CHECK(y.failure == E::RouteFailure::NONE && y.checkPassed && y.cycles == 3 && y.controlMarked == 0);
        CHECK(sent.size() == 1 && frameIs(sent[0], frame) && d.lastWord == 0);
        CHECK(y.last.statusword == 0x8030 && y.last.monitor == 0x0011); // This fake's release.
        CHECK(has(r->dump(), status == 0x8033 ? " 2100=0001 6041=8033 6061=03 6064=6761 606c=0\n"
                                                : " 2100=0001 6041=8031 6061=03 6064=6761 606c=0\n"));
    }
    // The drive keeps 8033: the first read after the word marks it, and nothing more is sent.
    scenario = "controlword-disable-kept";
    std::unique_ptr<Rig> k(new Rig);
    lowBitsZero(k->driver.drives[0]);
    k->driver.drives[0].status = 0x8033;
    uint32_t trial = 0;
    const E::RouteRecord& z = k->run(controlwordLine(1, trial, 0, 3, 100));
    CHECK(z.failure == E::RouteFailure::OBSERVATION && std::strcmp(z.why, "enabled") == 0 && z.checkPassed);
    CHECK(z.cycles == 1 && z.controlMarked == 1 && z.controlEnabled && k->downloadsFrom(0) == 1);
    CHECK(has(k->dump(), " cycles=1 marked=1 enabled=1 moving=0 alert=1\n"));
    // Every other reviewed word from 001 or 011, and 0000 from 111, a turning drive or running, is refused.
    const struct {
        unsigned word;
        uint16_t status, monitor;
        int32_t velocity;
        const char* why;
    } refused[] = {{0x0006, 0x8033, 0x0001, 0, "status"},   {0x000b, 0x8033, 0x0001, 0, "status"},
                   {0x0080, 0x8031, 0x0001, 0, "status"},   {0x0000, 0x8037, 0x0001, 0, "status"},
                   {0x0000, 0x8027, 0x0001, 0, "status"},   {0x0000, 0x8033, 0x0005, 0, "running"},
                   {0x0000, 0x8033, 0x0001, 121, "velocity"}};
    for (const auto& c : refused) {
        scenario = "controlword-switched-on-refused";
        std::unique_ptr<Rig> s(new Rig);
        Drive& f = s->driver.drives[0];
        lowBitsZero(f);
        f.status = c.status;
        f.monitor = c.monitor;
        f.velocity = c.velocity;
        uint32_t t = 0;
        const E::RouteRecord& y = s->run(controlwordLine(1, t, c.word, 1, 100));
        CHECK(y.failure == E::RouteFailure::PREREQUISITE && std::strcmp(y.why, c.why) == 0 && !y.checkPassed);
        CHECK(s->downloadsFrom(0) == 0 && !y.probeWritten && y.cycles == 0);
    }
}
// A read after the word that reports switched on, enabled or 606C nonzero ends the route there with the mark
// and nothing more sent; a failed or lost word ends it at its terminal. No second word, no stop, no retry.
void testControlwordMarks() {
    scenario = "controlword-enabled";
    std::unique_ptr<Rig> e(new Rig);
    Drive& d = e->driver.drives[0];
    lowBitsZero(d);
    // This fake's 0080 reports the power-up pattern: a drive that would then hold torque.
    d.resetBit7 = true;
    d.monitorAfterReset = 0x0001;
    d.statusAfterReset = 0x8037;
    uint32_t trial = 0;
    const E::RouteRecord& y = e->run(controlwordLine(1, trial, 0x80, 5, 100));
    CHECK(y.failure == E::RouteFailure::OBSERVATION && std::strcmp(y.why, "enabled") == 0 && y.checkPassed);
    CHECK(y.cycles == 1 && y.controlMarked == 1 && y.controlEnabled && !y.controlMoving);
    CHECK(y.terminalCount == 9 + 1 + 7 && e->downloadsFrom(0) == 1);
    std::string text = e->dump();
    CHECK(has(text, "TRIAL id=1 node=1 route=controlword failure=9 why=enabled "));
    CHECK(has(text, "TRIAL_CONTROLWORD word=0080 tx=2b40600080000000 written=1 outcome=0 ack=1 uncertain=0 "
                    "abort=00000000 cycles=1 marked=1 enabled=1 moving=0 alert=1\n"));
    CHECK(has(text, " blocks=1c 2100=0001 6041=8037 6061=03 6064=6761 606c=0 enabled=1 moving=0\n"));
    const size_t after = e->driver.requests.size();
    e->turns(500);
    CHECK(e->driver.requests.size() == after); // Nothing more: no stop, no read, no second word.

    scenario = "controlword-moving";
    std::unique_ptr<Rig> m(new Rig);
    lowBitsZero(m->driver.drives[0]);
    m->driver.drives[0].trapWord = 0x000b;
    m->driver.drives[0].trapVelocity = -30;
    trial = 0;
    const E::RouteRecord& z = m->run(controlwordLine(1, trial, 0x0b, 4, 100));
    CHECK(z.failure == E::RouteFailure::OBSERVATION && std::strcmp(z.why, "velocity") == 0);
    CHECK(z.cycles == 1 && z.controlMarked == 1 && !z.controlEnabled && z.controlMoving && m->downloadsFrom(0) == 1);
    CHECK(has(m->dump(), " cycles=1 marked=1 enabled=0 moving=1 alert=1\n"));

    // The final full read is marked too, as read cycles + 1.
    scenario = "controlword-final";
    std::unique_ptr<Rig> l(new Rig);
    lowBitsZero(l->driver.drives[0]);
    trial = 0;
    CHECK(!l->start(controlwordLine(1, trial, 6, 2, 100)));
    for (unsigned i = 0; i < 80000 && l->route.active() && l->route.record()->cycles < 2; ++i)
        l->turn();
    CHECK(l->route.active() && l->route.record()->cycles == 2);
    l->driver.drives[0].velocity = 7;
    finishRoute(*l);
    const E::RouteRecord& f = *l->route.record();
    CHECK(f.failure == E::RouteFailure::OBSERVATION && std::strcmp(f.why, "velocity") == 0 && f.controlMarked == 3 &&
          f.controlMoving && f.last.velocity == 7 && f.terminalCount == 9 + 1 + 14 + 9);
    CHECK(has(l->dump(), " cycles=2 marked=3 enabled=0 moving=1 alert=1\n"));

    // A server abort of the word ends the route at that terminal: no cycle, no read after it.
    scenario = "controlword-abort";
    std::unique_ptr<Rig> a(new Rig);
    lowBitsZero(a->driver.drives[0]);
    a->driver.drives[0].abortIndex = 0x6040;
    a->driver.drives[0].abortCode = 0x08000022;
    a->driver.drives[0].writesOnly = true;
    trial = 0;
    const E::RouteRecord& b = a->run(controlwordLine(1, trial, 6));
    CHECK(b.failure == E::RouteFailure::SERVICE && std::strcmp(b.why, "uncertain") == 0 && b.checkPassed);
    CHECK(b.probeWritten && b.probeOutcome == uint8_t(C::SdoOutcome::SERVER_ABORT) && !b.probeAcknowledged &&
          b.probeUncertain && b.probeAbort == 0x08000022 && b.cycles == 0 && b.terminalCount == 10);
    CHECK(has(a->dump(), " written=1 outcome=1 ack=0 uncertain=1 abort=08000022 cycles=0 marked=0 "));
    const size_t aborted = a->driver.requests.size();
    a->turns(500);
    CHECK(a->driver.requests.size() == aborted && a->downloadsFrom(0) == 1);

    // A lost reply: the word's effect is unknown and nothing more is sent.
    scenario = "controlword-lost";
    std::unique_ptr<Rig> q(new Rig);
    lowBitsZero(q->driver.drives[0]);
    q->driver.drives[0].silentIndex = 0x6040;
    q->driver.drives[0].writesOnly = true;
    trial = 0;
    const E::RouteRecord& g = q->run(controlwordLine(1, trial, 0x0b));
    CHECK(g.failure == E::RouteFailure::SERVICE && std::strcmp(g.why, "uncertain") == 0);
    CHECK(g.probeWritten && g.probeUncertain && !g.probeAcknowledged && g.cycles == 0 && q->downloadsFrom(0) == 1);
    q->turns(400);
    CHECK(q->downloadsFrom(0) == 1);
}
void writeTranscript(const char* path, bool all) {
    std::unique_ptr<Rig> r(new Rig);
    r->driver.drives[1].statusBits = true;
    std::string out;
    uint32_t moveTrial = 11;
    const auto append = [&out](Rig& rig, const std::string& text) {
        char admitted[160];
        std::snprintf(admitted, sizeof admitted,
                      "TRIAL admitted route=%s node=%u trial=%lu motion=%u case=%u; finite typed route, no retry\n",
                      E::routeName(rig.route.record()->plan.kind), unsigned(rig.route.record()->plan.node),
                      static_cast<unsigned long>(rig.route.record()->plan.trial),
                      unsigned(rig.route.record()->motionTotal), unsigned(rig.route.record()->caseCount));
        out += std::string("=== ") + text + "\n" + admitted + rig.dump();
        rig.turns(5);
        rig.route.release();
    };
    const std::string lines[] = {"A1,1", "I1,2", "U1,3", "M1,4,1,2,200", "E1,5,1,1,1,32823,5000,120,10000,900",
                                 "P1,6,1,0,16,1,1000,1000,4,100,1,2,2000,0,200", "S1,7,1,1,2000,0,200",
                                 "M2,8,1,1,200", "E2,9,1,1,1,32823,5000,120,10000,900",
                                 "P2,10,1,0,16,1,1000,1000,4,100,0,0,0,0,0", "R2,11,1,1,3,100", ""};
    const unsigned count = sizeof lines / sizeof lines[0];
    for (unsigned i = 0; i < count; ++i) {
        MoveSpec spec;
        spec.sp = 16;
        spec.target = 32;
        const std::string text = i + 1 < count ? lines[i] : move(2, moveTrial, spec);
        if (i == 6)
            r->driver.drives[0].silentIndex = 0x2101; // A lost reply: failed evidence, nothing after.
        if (i == 4)
            r->heartbeat(1);
        if (i == 8)
            r->heartbeat(2);
        CHECK(r->run(text).failure == (i == 6 ? E::RouteFailure::SERVICE : E::RouteFailure::NONE));
        append(*r, text);
    }
    MoveSpec spec;
    spec.sp = 32;
    spec.target = 48;
    r->driver.drives[1].travelReads = 40;
    const std::string lost = move(2, moveTrial, spec);
    const size_t first = r->driver.requests.size();
    CHECK(!r->start(lost));
    for (unsigned i = 0; i < 200000 && r->route.active(); ++i) {
        if (!r->route.record()->evidenceLost && i % 3 == 0 && r->driver.count < 8 &&
            wordsFrom(*r, first, 2, 0x001f))
            r->driver.push(beat(2));
        r->turn();
    }
    CHECK(r->route.record()->failure == E::RouteFailure::EVIDENCE_LOSS && r->route.record()->lossCancel);
    append(*r, lost);
    // Its own fake, so the sequence above keeps its trial identities and node state.
    std::unique_ptr<Rig> h(new Rig);
    h->driver.drives[0].historyCount = 2;
    h->driver.drives[0].history[0] = 0x00001234;
    h->driver.drives[0].history[1] = 0xff007531;
    CHECK(h->run("H1,1").failure == E::RouteFailure::NONE);
    append(*h, "H1,1");
    // The 2026-11-04 routes: a released drive of its own for 000B and words 6 and 7, then on another
    // fake a relative experiment, the rearms after a relative trigger and after a halt, and a relative
    // move with an ACTUAL witness.
    std::unique_ptr<Rig> q(new Rig);
    releasedDrive(q->driver.drives[0]);
    for (const char* text : {"Q1,1,1,3,100", "W1,2,1,2,3,100"}) {
        CHECK(q->run(text).failure == E::RouteFailure::NONE);
        append(*q, text);
    }
    std::unique_ptr<Rig> v(new Rig);
    v->driver.drives[0].statusBits = true;
    uint32_t trial = 0;
    enabled(*v, trial);
    MoveSpec relativeMove;
    relativeMove.rel = 1;
    relativeMove.sp = relativeMove.base = 16;
    relativeMove.target = 8;
    const std::string sequence[] = {"L1,3,1,0,16,1,1000,1000,4,100,0,0,0,0,0", "R1,4,1,3,3,100",
                                    "P1,5,1,16,32,1,1000,1000,4,100,1,2,2000,0,200", "R1,6,1,2,3,100"};
    for (const std::string& text : sequence) {
        CHECK(v->run(text).failure == E::RouteFailure::NONE);
        append(*v, text);
        ++trial;
    }
    const std::string moved = move(1, trial, relativeMove);
    CHECK(moved.compare(0, 4, "G1,7") == 0 && v->run(moved).failure == E::RouteFailure::NONE);
    append(*v, moved);
    // The settings routes on a fake of documented DI codes: one 2202 code and one DI3 function.
    std::unique_ptr<Rig> s(new Rig);
    documentedInputs(s->driver.drives[0]);
    for (const char* text : {"D1,1,1,1", "J1,2,1,1"}) {
        CHECK(s->run(text).failure == E::RouteFailure::NONE);
        append(*s, text);
    }
    // A move of node 1 that node 2 observes, then the counter zero on node 1; then an alarm clear on a
    // fake that reports one.
    std::unique_ptr<Rig> o(new Rig);
    o->driver.drives[0].statusBits = true;
    trial = 0;
    enabled(*o, trial, 1);
    const std::string watched = move(1, trial, observed());
    CHECK(o->run(watched).failure == E::RouteFailure::NONE && o->route.record()->observerCycles >= 1);
    append(*o, watched);
    const std::string zero = "Z1," + id(trial) + ",1,3000,500";
    CHECK(o->run(zero).failure == E::RouteFailure::NONE);
    append(*o, zero);
    std::unique_ptr<Rig> c(new Rig);
    trial = 0;
    CHECK(c->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
    c->turns(5);
    c->route.release();
    Drive& alarmed = c->driver.drives[0];
    alarmed.mode = 1;
    alarmed.monitor = uint16_t(1 | L::MONITOR_ALARM);
    alarmed.errorCode = 0xff05;
    const std::string clear = "C1," + id(trial) + ",1,3000,500,1";
    CHECK(c->run(clear).failure == E::RouteFailure::NONE);
    append(*c, clear);
    if (all) {
        for (unsigned which = 1; which <= 5; ++which) {
            E::TravelQualification qualification;
            std::unique_ptr<Rig> travel(new Rig);
            const std::string line = runTravel(*travel, which, qualification);
            append(*travel, line);
        }
        std::unique_ptr<Rig> snapshot(new Rig);
        inputTrialDrive(snapshot->driver.drives[0]);
        CHECK(snapshot->run("i1,1").failure == E::RouteFailure::NONE);
        append(*snapshot, "i1,1");
        CHECK(snapshot->run(INPUT_TRIAL).failure == E::RouteFailure::NONE);
        append(*snapshot, INPUT_TRIAL);
        const std::string isolated = "j1,3,1,1,2,1,16,0,1,2,3,0,0,0,0";
        CHECK(snapshot->run(isolated).failure == E::RouteFailure::NONE);
        append(*snapshot, isolated);
        std::unique_ptr<Rig> seven(new Rig);
        Drive& node = seven->driver.drives[0];
        releasedModeThreeKept(node, 15256);
        node.mode = 1;
        node.disableVoltage = true;
        uint32_t first = 0;
        qualified(*seven, first);
        const std::string cancel = "E1,7,1,2,1,32848,5000,6,10000,1300,6";
        CHECK(seven->run(cancel).failure == E::RouteFailure::ACTION);
        CHECK(seven->downloadsFrom(0) == 3 && !seven->one.clearAction().uncertain);
        append(*seven, cancel);
        // Protocol 10: the controlword method's clear in mode 3, on a fake that reports what trial 5323 read
        // after its 2301 clear. Its two downloads are 6040 0x0080 and 0x0000.
        std::unique_ptr<Rig> w(new Rig);
        Drive& reset = w->driver.drives[0];
        reset.mode = 3;
        reset.monitor = 0x001d;
        reset.status = 0xc018;
        reset.errorCode = 0xff05;
        reset.errorRegister = 0x81;
        reset.resetBit7 = true;
        reset.monitorAfterReset = 0x0001;
        reset.statusAfterReset = 0x8010;
        trial = 0;
        CHECK(w->run("A1," + id(trial)).failure == E::RouteFailure::NONE);
        w->turns(5);
        w->route.release();
        const std::string word = "C1," + id(trial) + ",1,3000,500,2";
        CHECK(w->run(word).failure == E::RouteFailure::NONE);
        append(*w, word);
        // Prompts 35 and 36, in the procedure's order on a fake of its own: after a quick stop from the
        // enable's 000F, HOME refused before any write, MODE_THREE, VELOCITY to its own HALT; then a
        // velocity the library refuses for the host's closed start flag.
        std::unique_ptr<Rig> m(new Rig);
        Drive& spun = m->driver.drives[0];
        spun.releaseWords = spun.spins = true;
        spun.releasePattern = true; // The measured released pattern after 000B (8050), which a mode select needs.
        documentedInputs(spun);
        trial = 0;
        enabled(*m, trial, 1);
        CHECK(m->run("S1," + id(trial) + ",1,2,2000,0,250").failure == E::RouteFailure::NONE);
        m->turns(5);
        m->route.release();
        const std::string home = homeLine(1, trial);
        CHECK(m->run(home).failure == E::RouteFailure::REFUSED);
        append(*m, home);
        const std::string three = modeThreeLine(1, trial);
        CHECK(m->run(three).failure == E::RouteFailure::NONE);
        append(*m, three);
        const std::string run = velocityLine(1, trial);
        CHECK(m->run(run).failure == E::RouteFailure::NONE);
        append(*m, run);
        std::unique_ptr<Rig> k(new Rig);
        releasedModeThree(k->driver.drives[0]);
        trial = 0;
        qualified(*k, trial);
        VelocitySpec fast;
        fast.rpm = 61; // Over the attended experiment's 60 rpm: the library refuses before any write.
        const std::string refused = velocityLine(1, trial, fast);
        CHECK(k->run(refused).failure == E::RouteFailure::REFUSED);
        append(*k, refused);
        // Backlog S16: word 15's reply lost, so the run's own stop cannot be composed, and the route's
        // fallback 000B follows the failed terminal (trial 9 marks it for s2_bench_test.py).
        std::unique_ptr<Rig> b(new Rig);
        releasedModeThree(b->driver.drives[0]);
        b->driver.drives[0].silentIndex = 0x6040;
        b->driver.drives[0].silentWord = 0x000f;
        trial = 0;
        qualified(*b, trial);
        trial = 8;
        const std::string fallback = velocityLine(1, trial);
        CHECK(b->run(fallback).failure == E::RouteFailure::ACTION && wordsFrom(*b, 0, 1, 0x000b) == 1);
        append(*b, fallback);
        // Gate Q03's probe on a released mode 3 fake: an acknowledged -6 with its readback, then a 3001 this
        // fake refuses with the value range's abort, which ends the record with no readback.
        std::unique_ptr<Rig> g(new Rig);
        latchedModeThree(g->driver.drives[0]);
        trial = 0;
        const std::string accepted = targetLine(1, trial, -6);
        CHECK(g->run(accepted).failure == E::RouteFailure::NONE);
        append(*g, accepted);
        g->driver.drives[0].abortIndex = 0x60ff;
        g->driver.drives[0].abortCode = 0x06090030;
        g->driver.drives[0].writesOnly = true;
        const std::string ranged = targetLine(1, trial, 3001);
        CHECK(g->run(ranged).failure == E::RouteFailure::SERVICE);
        append(*g, ranged);
        // A drive kept powered (2026-11-10): MODE_ONE's released start, the enable from it, whose word 7
        // moves the position report, then a negative relative move and a negative absolute POSITION.
        std::unique_ptr<Rig> k1(new Rig);
        releasedModeThreeKept(k1->driver.drives[0], 15256);
        k1->driver.drives[0].pullAtWord7 = 5;
        trial = 0;
        const std::string back = "M1," + id(trial) + ",1,4,200";
        CHECK(k1->run(back).failure == E::RouteFailure::NONE);
        append(*k1, back);
        k1->heartbeat(1);
        const std::string kept = "E1," + id(trial) + ",1,2,1,32848,5000,6,10000,1300";
        CHECK(k1->run(kept).failure == E::RouteFailure::NONE);
        append(*k1, kept);
        MoveSpec down;
        down.rel = 1;
        down.sp = down.base = 15261;
        down.target = -2000;
        down.rpm = 30;
        const std::string negative = move(1, trial, down);
        CHECK(k1->run(negative).failure == E::RouteFailure::NONE);
        append(*k1, negative);
        const std::string below = position(1, trial, 13261, -1000);
        CHECK(k1->run(below).failure == E::RouteFailure::NONE);
        append(*k1, below);
        // After round 10: the latched release trial 2109 read, and an enable that fails after word 15 with
        // the route's own QUICK_STOP after it: trial 21 on a reported move (the sequenced 000B after 000F),
        // trial 22 with word 15's reply lost (a failed terminal, then the DEC-2 000B with no report).
        for (unsigned silent = 0; silent < 2; ++silent) {
            std::unique_ptr<Rig> k2(new Rig);
            Drive& d = k2->driver.drives[0];
            latchedModeOne(d);
            if (silent) {
                d.silentIndex = 0x6040;
                d.silentWord = 15;
            } else {
                d.stepWord = 15;
                d.stepBy = -40;
            }
            trial = 19 + silent;
            readFirst(*k2, trial, 1);
            const std::string moved = "E1," + id(trial) + LATCHED_ENABLE;
            CHECK(k2->run(moved).failure == E::RouteFailure::ACTION && k2->route.record()->stopRequested);
            append(*k2, moved);
        }
        // Prompt 59 (protocol 9): a range-probe velocity at 3000 rpm on a released mode 3 fake; then on a
        // scripted fake one 2201 write of 10000 with its readback and the DRIVER read after it, and a 25600
        // the library refuses because this fake's 2100 then reads 0001, not released.
        std::unique_ptr<Rig> p59(new Rig);
        releasedModeThree(p59->driver.drives[0]);
        trial = 0;
        qualified(*p59, trial);
        VelocitySpec probe;
        probe.rpm = 3000;
        probe.probe = 1;
        const std::string ranged59 = velocityLine(1, trial, probe);
        CHECK(p59->run(ranged59).failure == E::RouteFailure::NONE);
        append(*p59, ranged59);
        // Prompt 59 item 4 (protocol 12): a -6 rpm reverse probe on a released mode 3 fake, then one on a fake that
        // turns against its 60FF, whose enable report ends the run with its own HALT (trial 42 marks it for
        // s2_bench_test.py).
        std::unique_ptr<Rig> reversed(new Rig);
        releasedModeThree(reversed->driver.drives[0]);
        trial = 0;
        qualified(*reversed, trial);
        VelocitySpec backward;
        backward.reverse = 1;
        const std::string reverse59 = velocityLine(1, trial, backward);
        CHECK(reversed->run(reverse59).failure == E::RouteFailure::NONE);
        append(*reversed, reverse59);
        std::unique_ptr<Rig> against(new Rig);
        releasedModeThree(against->driver.drives[0]);
        against->driver.drives[0].reverseSpin = true;
        trial = 40;
        qualified(*against, trial);
        const std::string wrong59 = velocityLine(1, trial, backward);
        CHECK(wrong59.compare(0, 6, "V1,42,") == 0 && against->run(wrong59).failure == E::RouteFailure::ACTION);
        append(*against, wrong59);
        std::unique_ptr<Rig> k3(new Rig);
        const std::vector<Captured> script = driverScript(1000, 10000, 10000);
        scripted(k3->driver.drives[0], script);
        trial = 0;
        const std::string written = subdivisionLine(1, trial, 10000);
        CHECK(k3->run(written).failure == E::RouteFailure::NONE);
        k3->driver.drives[0].script = nullptr;
        append(*k3, written);
        const std::string held = subdivisionLine(1, trial, 25600);
        CHECK(k3->run(held).failure == E::RouteFailure::REFUSED);
        append(*k3, held);
        // Protocol 11: one 0006 from what node 1 read after trial 5323's clear, with three cycles; then on a fake
        // whose 0080 reports the power-up pattern, the marked record that ends at its first cycle (word 128).
        std::unique_ptr<Rig> t1(new Rig);
        lowBitsZero(t1->driver.drives[0]);
        trial = 0;
        const std::string shutdown = controlwordLine(1, trial, 6, 3, 100);
        CHECK(t1->run(shutdown).failure == E::RouteFailure::NONE);
        append(*t1, shutdown);
        std::unique_ptr<Rig> t2(new Rig);
        lowBitsZero(t2->driver.drives[0]);
        t2->driver.drives[0].resetBit7 = true;
        t2->driver.drives[0].monitorAfterReset = 0x0001;
        t2->driver.drives[0].statusAfterReset = 0x8037;
        const std::string marked = controlwordLine(1, trial, 0x80, 3, 100);
        CHECK(t2->run(marked).failure == E::RouteFailure::OBSERVATION);
        append(*t2, marked);
        // Protocol 13: on a scripted fake one 2500 write of 1 (closed to open loop) with its readback and the
        // CONTROL read after it, then a 2 on this fake's own 2100 0001, which the route refuses as not released.
        std::unique_ptr<Rig> l1(new Rig);
        const std::vector<Captured> loopScript = controlScript(2, 1, 1);
        scripted(l1->driver.drives[0], loopScript);
        trial = 0;
        const std::string openLoop = loopLine(1, trial, 1);
        CHECK(l1->run(openLoop).failure == E::RouteFailure::NONE);
        l1->driver.drives[0].script = nullptr;
        append(*l1, openLoop);
        const std::string unreleased = loopLine(1, trial, 2);
        CHECK(l1->run(unreleased).failure == E::RouteFailure::PREREQUISITE);
        append(*l1, unreleased);
        // Protocol 15: real route/owner producer records, including the failure whose NMT PREOP
        // fails its local transmission report. The fake NMT service changes no physical motor state.
        for (unsigned failed = 0; failed != 3; ++failed) {
            std::unique_ptr<Rig> nmt(new Rig);
            releasedModeThree(nmt->driver.drives[0]);
            uint32_t nmtTrial = 54000 + 10 * failed;
            qualified(*nmt, nmtTrial);
            nmt->driver.nmtEnabled = true;
            nmt->driver.nmtFailPreop = failed == 1;
            nmt->driver.nmtState = failed == 2 ? 0x7f : 5;
            nmt->turns(3);
            VelocitySpec nmtSpec;
            nmtSpec.kind = 2;
            nmtSpec.duration = 13000;
            nmtSpec.deadline = 24000;
            std::string command = velocityLine(1, nmtTrial, nmtSpec);
            command[0] = 'n';
            const E::RouteRecord& record = nmt->run(command);
            CHECK(record.failure == (failed == 2 ? E::RouteFailure::PREREQUISITE
                                     : failed == 1 ? E::RouteFailure::REFUSED : E::RouteFailure::NONE));
            CHECK(record.velocityNmt.failure == (failed == 2 ? E::NmtVelocityFailure::WINDOW
                                               : failed == 1 ? E::NmtVelocityFailure::PREOP_TX
                                                        : E::NmtVelocityFailure::NONE));
            CHECK(nmt->one.velocityNeedsStop() == (failed == 1));
            if (failed == 2) {
                CHECK(record.velocityNmtOffered && !record.velocityNmt.before.present &&
                      !record.velocityNmt.attempted[0] && !record.velocityNmt.attempted[1]);
                CHECK(record.velocityNmt.startedUs == 0 && record.velocityNmt.deadlineUs == 0);
                for (const M::Frame& frame : nmt->driver.requests)
                    CHECK(frame.id != 0); // Prerequisite refusal sends neither NMT command.
            }
            append(*nmt, command);
        }
        // Backlog S19, protocol 21: a velocity run whose own quick stop stays unconfirmed (its 000B is
        // acknowledged and the fake keeps turning) leaves the needs-stop fence; once the drive reads released
        // and still, as trial 1370's did (2100 0015, 6041 C050, 606C 0), the acknowledgment retires it with two
        // full reads and no write. Only the acknowledgment's record is in the transcript.
        std::unique_ptr<Rig> a(new Rig);
        Drive& still = a->driver.drives[0];
        releasedModeThree(still);
        still.staleWord = 0x000b;
        trial = 0;
        qualified(*a, trial);
        VelocitySpec quick;
        quick.kind = 2;
        quick.duration = 11500;
        quick.deadline = 20000;
        CHECK(a->run(velocityLine(1, trial, quick)).failure == E::RouteFailure::ACTION &&
              a->one.velocityNeedsStop());
        a->release();
        still.spins = false;
        still.velocity = 0;
        still.monitor = 0x0015;
        still.status = 0xc050;
        const std::string acknowledge = acknowledgeLine(1, trial);
        CHECK(a->run(acknowledge).failure == E::RouteFailure::NONE && !a->one.velocityNeedsStop());
        append(*a, acknowledge);
    }
    std::FILE* file = std::fopen(path, "wb");
    CHECK(file);
    CHECK(std::fwrite(out.data(), 1, out.size(), file) == out.size());
    std::fclose(file);
}
// ------------------------------------------------------- 2026-11-09 captures, replayed literally
// A produced line against a retained captured line, token by token. A token whose key is listed in
// `skip` is compared by key only. Every other token, every value included, must be identical, and
// so must the token count.
bool listedKey(const char* list, const char* key, size_t size) {
    for (const char* at = list; *at;) {
        while (*at == ' ')
            ++at;
        const char* end = at;
        while (*end && *end != ' ')
            ++end;
        if (size_t(end - at) == size && !std::strncmp(at, key, size))
            return true;
        at = end;
    }
    return false;
}
bool sameLine(const std::string& produced, const char* captured, const char* skip) {
    const char* a = produced.c_str();
    const char* b = captured;
    for (;;) {
        while (*a == ' ')
            ++a;
        while (*b == ' ')
            ++b;
        const bool doneA = !*a || *a == '\n', doneB = !*b || *b == '\n';
        if (doneA || doneB) {
            if (doneA && doneB)
                return true;
            break;
        }
        const char* endA = a;
        while (*endA && *endA != ' ' && *endA != '\n')
            ++endA;
        const char* endB = b;
        while (*endB && *endB != ' ' && *endB != '\n')
            ++endB;
        const char* keyA = a;
        while (keyA < endA && *keyA != '=')
            ++keyA;
        const char* keyB = b;
        while (keyB < endB && *keyB != '=')
            ++keyB;
        const size_t key = size_t(keyA - a);
        if (key != size_t(keyB - b) || std::strncmp(a, b, key))
            break;
        if (!listedKey(skip, a, key) && (endA - a != endB - b || std::strncmp(a, b, size_t(endA - a))))
            break;
        a = endA;
        b = endB;
    }
    std::fprintf(stderr, "produced: %s\ncaptured: %s\n", produced.c_str(), captured);
    return false;
}
// The skip list per tag. TRIAL: gap is S2 microseconds, summaries counts the record's one-second
// resource summaries over the S2's run time. RESULT: op and req number the session's operations of
// that boot, oreq the owner's requests, admitted and completed are S2 microseconds. END: tail
// counts heartbeats copied after the terminal while the S2 printed (both drives at producer 1000 in
// those boots), which this fake does not send.
const char* replaySkip(const std::string& line) {
    return line.compare(0, 6, "TRIAL ") == 0     ? "gap summaries"
           : line.compare(0, 7, "RESULT ") == 0 ? "op req oreq admitted completed"
           : line.compare(0, 4, "END ") == 0    ? "tail"
                                                : "";
}
// The record's lines in print order without TRIAL_RES (the S2's stack, heap and controller
// counters) and without the copied TRAFFIC and TAIL frames, which the RESULT lines restate.
std::vector<std::string> replayed(const std::string& text) {
    std::vector<std::string> out;
    size_t begin = 0;
    for (size_t end = text.find('\n'); end != std::string::npos; end = text.find('\n', begin)) {
        const std::string line = text.substr(begin, end - begin);
        begin = end + 1;
        if (line.compare(0, 10, "TRIAL_RES ") && line.compare(0, 8, "TRAFFIC ") && line.compare(0, 5, "TAIL "))
            out.push_back(line);
    }
    return out;
}
void expectCaptured(const Rig& r, const char* const* captured, size_t count) {
    std::vector<const char*> wanted;
    for (size_t i = 0; i < count; ++i)
        if (std::strncmp(captured[i], "TRIAL_RES ", 10) && std::strncmp(captured[i], "TRAFFIC ", 8) &&
            std::strncmp(captured[i], "TAIL ", 5))
            wanted.push_back(captured[i]);
    const std::vector<std::string> got = replayed(r.dump());
    CHECK(got.size() == wanted.size());
    for (size_t i = 0; i < got.size() && i < wanted.size(); ++i) {
        std::string rendered = got[i];
        if (rendered.compare(0, 10, "END trial ") == 0) {
            // The retained fixture capture predates addressed END records. Verify the protocol-20
            // fields against the admitted request, then compare every field present on the old wire.
            const auto& plan = r.route.record()->plan;
            const std::string identity = " node=" + std::to_string(plan.node) + " trial=" + std::to_string(plan.trial);
            const size_t pos = rendered.find(identity + ";");
            CHECK(pos != std::string::npos);
            rendered.erase(pos, identity.size());
        }
        CHECK(sameLine(rendered, wanted[i], replaySkip(rendered)));
    }
}
// The 29 admission replies of each homing record, from its RESULT lines 10-38: identity (1000, 1009,
// 100A, 1018:00..03, 2000, 2001), the input configuration 2400:00..08, the full state (1001, 603F,
// 2100, 2101, 2102, 6041, 6061, 6064, 606C) and the driver group (2200, 2201). Both specimens:
// 2400:00 = 16, polarity 0, DI0..DI2 = functions 1, 2, 3 (origin, positive limit, negative limit by
// the manuals' labels), DI3..DI6 = 0, 2101 = 0 (no input effective), 2200 = 0, 2201 = 1000. Only
// the state block differs between the records.
const Captured HOME_913[29] = {
    {0x1000, 0x00, 4, 0x00040192}, {0x1009, 0x00, 1, 0x0000000c}, {0x100a, 0x00, 1, 0x00000020},
    {0x1018, 0x00, 1, 0x00000005}, {0x1018, 0x01, 4, 0x00001000}, {0x1018, 0x02, 4, 0x00000001},
    {0x1018, 0x03, 4, 0x00000000}, {0x2000, 0x00, 2, 0x00000400}, {0x2001, 0x00, 2, 0x00000200},
    {0x2400, 0x00, 2, 0x00000010}, {0x2400, 0x01, 2, 0x00000000}, {0x2400, 0x02, 2, 0x00000001},
    {0x2400, 0x03, 2, 0x00000002}, {0x2400, 0x04, 2, 0x00000003}, {0x2400, 0x05, 2, 0x00000000},
    {0x2400, 0x06, 2, 0x00000000}, {0x2400, 0x07, 2, 0x00000000}, {0x2400, 0x08, 2, 0x00000000},
    {0x1001, 0x00, 1, 0x00000000}, {0x603f, 0x00, 2, 0x00000000}, {0x2100, 0x00, 2, 0x00000000},
    {0x2101, 0x00, 2, 0x00000000}, {0x2102, 0x00, 2, 0x00000000}, {0x6041, 0x00, 2, 0x00000437},
    {0x6061, 0x00, 1, 0x00000001}, {0x6064, 0x00, 4, 0x0000009e}, {0x606c, 0x00, 4, 0x00000000},
    {0x2200, 0x00, 2, 0x00000000}, {0x2201, 0x00, 2, 0x000003e8}};
const Captured HOME_915[29] = {
    {0x1000, 0x00, 4, 0x00040192}, {0x1009, 0x00, 1, 0x0000000c}, {0x100a, 0x00, 1, 0x00000020},
    {0x1018, 0x00, 1, 0x00000005}, {0x1018, 0x01, 4, 0x00001000}, {0x1018, 0x02, 4, 0x00000001},
    {0x1018, 0x03, 4, 0x00000000}, {0x2000, 0x00, 2, 0x00000400}, {0x2001, 0x00, 2, 0x00000200},
    {0x2400, 0x00, 2, 0x00000010}, {0x2400, 0x01, 2, 0x00000000}, {0x2400, 0x02, 2, 0x00000001},
    {0x2400, 0x03, 2, 0x00000002}, {0x2400, 0x04, 2, 0x00000003}, {0x2400, 0x05, 2, 0x00000000},
    {0x2400, 0x06, 2, 0x00000000}, {0x2400, 0x07, 2, 0x00000000}, {0x2400, 0x08, 2, 0x00000000},
    {0x1001, 0x00, 1, 0x00000000}, {0x603f, 0x00, 2, 0x00000000}, {0x2100, 0x00, 2, 0x00000011},
    {0x2101, 0x00, 2, 0x00000000}, {0x2102, 0x00, 2, 0x00000000}, {0x6041, 0x00, 2, 0x00008050},
    {0x6061, 0x00, 1, 0x00000001}, {0x6064, 0x00, 4, 0xffffffcf}, {0x606c, 0x00, 4, 0x00000000},
    {0x2200, 0x00, 2, 0x00000000}, {0x2201, 0x00, 2, 0x000003e8}};
const Captured HOME_1107[29] = {
    {0x1000, 0x00, 4, 0x00040192}, {0x1009, 0x00, 1, 0x0000000c}, {0x100a, 0x00, 1, 0x00000020},
    {0x1018, 0x00, 1, 0x00000005}, {0x1018, 0x01, 4, 0x00001000}, {0x1018, 0x02, 4, 0x00000001},
    {0x1018, 0x03, 4, 0x00000000}, {0x2000, 0x00, 2, 0x00000400}, {0x2001, 0x00, 2, 0x00000200},
    {0x2400, 0x00, 2, 0x00000010}, {0x2400, 0x01, 2, 0x00000000}, {0x2400, 0x02, 2, 0x00000001},
    {0x2400, 0x03, 2, 0x00000002}, {0x2400, 0x04, 2, 0x00000003}, {0x2400, 0x05, 2, 0x00000000},
    {0x2400, 0x06, 2, 0x00000000}, {0x2400, 0x07, 2, 0x00000000}, {0x2400, 0x08, 2, 0x00000000},
    {0x1001, 0x00, 1, 0x00000000}, {0x603f, 0x00, 2, 0x00000000}, {0x2100, 0x00, 2, 0x00000001},
    {0x2101, 0x00, 2, 0x00000000}, {0x2102, 0x00, 2, 0x00000000}, {0x6041, 0x00, 2, 0x00008437},
    {0x6061, 0x00, 1, 0x00000001}, {0x6064, 0x00, 4, 0x00000000}, {0x606c, 0x00, 4, 0x00000000},
    {0x2200, 0x00, 2, 0x00000000}, {0x2201, 0x00, 2, 0x000003e8}};
// 1108 replied as 1107 did, value for value (its RESULT lines 10-38).
const Captured* const HOME_1108 = HOME_1107;
// MODE_THREE 917, node 2: its 34 uploads from RESULT lines 10-27 and 29-44; line 28 is the one
// 6060:00 download, which this fake acknowledges as the drive did (TRAFFIC lines 99-101:
// 2F 60 60 00 03 00 00 00, then 60 60 60 00 ...).
const Captured MODE3_917[34] = {
    {0x1001, 0x00, 1, 0x00000000}, {0x603f, 0x00, 2, 0x00000000}, {0x2100, 0x00, 2, 0x00000011},
    {0x2101, 0x00, 2, 0x00000000}, {0x2102, 0x00, 2, 0x00000000}, {0x6041, 0x00, 2, 0x00008050},
    {0x6061, 0x00, 1, 0x00000001}, {0x6064, 0x00, 4, 0xffffffcf}, {0x606c, 0x00, 4, 0x00000000},
    {0x1001, 0x00, 1, 0x00000000}, {0x603f, 0x00, 2, 0x00000000}, {0x2100, 0x00, 2, 0x00000011},
    {0x2101, 0x00, 2, 0x00000000}, {0x2102, 0x00, 2, 0x00000000}, {0x6041, 0x00, 2, 0x00008050},
    {0x6061, 0x00, 1, 0x00000001}, {0x6064, 0x00, 4, 0xffffffcf}, {0x606c, 0x00, 4, 0x00000000},
    {0x1001, 0x00, 1, 0x00000000}, {0x603f, 0x00, 2, 0x00000000}, {0x2100, 0x00, 2, 0x00000011},
    {0x2101, 0x00, 2, 0x00000000}, {0x2102, 0x00, 2, 0x00000000}, {0x6041, 0x00, 2, 0x00008050},
    {0x6061, 0x00, 1, 0x00000003}, {0x6064, 0x00, 4, 0xffffffcf}, {0x606c, 0x00, 4, 0x00000000},
    {0x2100, 0x00, 2, 0x00000011}, {0x2101, 0x00, 2, 0x00000000}, {0x2102, 0x00, 2, 0x00000000},
    {0x6041, 0x00, 2, 0x00008050}, {0x6061, 0x00, 1, 0x00000003}, {0x6064, 0x00, 4, 0xffffffcf},
    {0x606c, 0x00, 4, 0x00000000}};
// One route replayed from a captured reply table: every upload in the captured order, no download,
// unless the route makes one, and the captured record lines. With `beatsAfter`, 7F heartbeats of
// node 1 and then node 2 arrive 125 ms and 209 ms after that many uploads, as in MODE_THREE 917.
void replayRoute(Rig& r, unsigned node, const std::string& line, const Captured* replies, unsigned count,
                 const char* const* captured, size_t lines, unsigned beatsAfter = 0) {
    Drive& d = r.driver.drives[node - 1];
    d.script = replies;
    d.scriptLength = count;
    d.scriptAt = 0;
    if (beatsAfter) {
        CHECK(!r.start(line));
        for (unsigned i = 0; i < 80000 && r.route.active() && d.scriptAt < beatsAfter; ++i)
            r.turn();
        r.turns(122);
        r.heartbeat(1);
        r.turns(81);
        r.heartbeat(2);
        finishRoute(r);
    } else {
        r.run(line);
    }
    d.script = nullptr;
    CHECK(d.scriptAt == count);
    expectCaptured(r, captured, lines);
}
// Boot r2c of 2026-11-09 (image 757f1cd, after an EN reset, the drives as the 2026-11-08 campaign
// left them): home 913 on node 1 (docs/bench/20261109T1125Z-r2c-home24-node1-913/rx.txt), home 915 on
// node 2 (20261109T1125Z-r2c-home17-node2-915), then mode3 917 on node 2
// (20261109T1125Z-r2c-mode3-node2-917). With no controlword in this MCU boot both homes end in the
// session's refusal, code=1 detail=3, after their 29 reads and before any write. MODE_THREE then finds
// node 2 released (2100 0011, 6041 8050) and stationary at -49 in mode 1, writes 6060=3 once, and
// reads 6061 = 3 back while the drive stays released and at -49: one measurement of a mode change
// while released (Q11), node 2 only, with no enable. Since prompt 57 MODE_THREE writes through the typed
// mode select, whose one cycle replaces the record's third full read and last cycle: the record's replies
// to its two admission reads and to its last cycle replay through it value for value.
void replayRouteBootR2c() {
    scenario = "replay r2c";
    std::unique_ptr<Rig> r(new Rig);
    const char* const home913[] = {
        // line 3
        "TRIAL id=913 node=1 route=home failure=11 why=home lost=0 terminals=29 traffic=87 tail=0 "
        "tailLost=0 summaries=6 step=4 cycles=0 motion=0 case=1 unsettled=0 gap=5004 lossCancel=0",
        // line 4
        "TRIAL_PLAN route=home node=1 trial=913 attended=1 method=24 search=60 creep=6 ramp=200 "
        "offset=0",
        // line 5
        "TRIAL_RES stack0=8984 stack1=8740 heap0=37616 heap1=37616 heapMin=33176 largest=21504 "
        "gap=5004 dropped=0 admission=0 started=5481412 completed=5678979 tec0=0 rec0=0 tec1=0 "
        "rec1=0",
        // line 6
        "TRIAL_LAST passed=1 blocks=1d 1001=00 603f=0000 2100=0000 6041=0437 6061=01 6064=158 "
        "606c=0",
        // line 7
        "TRIAL_STATUS code=1 detail=3; home needs the latest controlword and later state",
        // line 8
        "TRIAL_IO which=0 present=1 entries=16 polarity=0000 di0=0001 di1=0002 di2=0003 di3=0000 "
        "di4=0000 di5=0000 di6=0000",
        // line 9
        "TRIAL_HOME method=24 gate=0 identity=1 io=1 state=1 driver=1 2101=0000 2200=0000 "
        "2201=03e8 admitted=0",
        // line 10
        "RESULT op=1 req=1 oreq=2 step=1 object=1000:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=92010400 admitted=5487983 "
        "completed=5490979 ne=1 reason=0 st=3f node=1",
        // line 11
        "RESULT op=1 req=1 oreq=3 step=2 object=1009:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=0c000000 admitted=5493980 "
        "completed=5496978 ne=1 reason=0 st=3f node=1",
        // line 12
        "RESULT op=1 req=1 oreq=4 step=3 object=100a:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=20000000 admitted=5499981 "
        "completed=5502978 ne=1 reason=0 st=3f node=1",
        // line 13
        "RESULT op=1 req=1 oreq=5 step=4 object=1018:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=05000000 admitted=5505983 "
        "completed=5508979 ne=1 reason=0 st=3f node=1",
        // line 14
        "RESULT op=1 req=1 oreq=6 step=5 object=1018:01 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00100000 admitted=5511983 "
        "completed=5514979 ne=1 reason=0 st=3f node=1",
        // line 15
        "RESULT op=1 req=1 oreq=7 step=6 object=1018:02 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=01000000 admitted=5517983 "
        "completed=5520979 ne=1 reason=0 st=3f node=1",
        // line 16
        "RESULT op=1 req=1 oreq=8 step=7 object=1018:03 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=5523983 "
        "completed=5526979 ne=1 reason=0 st=3f node=1",
        // line 17
        "RESULT op=1 req=1 oreq=9 step=8 object=2000:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00040000 admitted=5529983 "
        "completed=5532979 ne=1 reason=0 st=3f node=1",
        // line 18
        "RESULT op=1 req=1 oreq=10 step=9 object=2001:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00020000 admitted=5535983 "
        "completed=5538979 ne=1 reason=0 st=3f node=1",
        // line 19
        "RESULT op=2 req=2 oreq=11 step=1 object=2400:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=10000000 admitted=5542983 "
        "completed=5545979 ne=1 reason=0 st=3f node=1",
        // line 20
        "RESULT op=2 req=2 oreq=12 step=2 object=2400:01 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=5549983 "
        "completed=5552979 ne=1 reason=0 st=3f node=1",
        // line 21
        "RESULT op=2 req=2 oreq=13 step=3 object=2400:02 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=01000000 admitted=5556983 "
        "completed=5559979 ne=1 reason=0 st=3f node=1",
        // line 22
        "RESULT op=2 req=2 oreq=14 step=4 object=2400:03 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=02000000 admitted=5563983 "
        "completed=5566979 ne=1 reason=0 st=3f node=1",
        // line 23
        "RESULT op=2 req=2 oreq=15 step=5 object=2400:04 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=03000000 admitted=5570983 "
        "completed=5573979 ne=1 reason=0 st=3f node=1",
        // line 24
        "RESULT op=2 req=2 oreq=16 step=6 object=2400:05 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=5577983 "
        "completed=5580979 ne=1 reason=0 st=3f node=1",
        // line 25
        "RESULT op=2 req=2 oreq=17 step=7 object=2400:06 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=5584983 "
        "completed=5587979 ne=1 reason=0 st=3f node=1",
        // line 26
        "RESULT op=2 req=2 oreq=18 step=8 object=2400:07 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=5591983 "
        "completed=5594979 ne=1 reason=0 st=3f node=1",
        // line 27
        "RESULT op=2 req=2 oreq=19 step=9 object=2400:08 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=5598983 "
        "completed=5601979 ne=1 reason=0 st=3f node=1",
        // line 28
        "RESULT op=3 req=3 oreq=20 step=1 object=1001:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=00000000 admitted=5605983 "
        "completed=5608979 ne=1 reason=0 st=3f node=1",
        // line 29
        "RESULT op=3 req=3 oreq=21 step=2 object=603f:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=5612983 "
        "completed=5615979 ne=1 reason=0 st=3f node=1",
        // line 30
        "RESULT op=3 req=3 oreq=22 step=3 object=2100:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=5619983 "
        "completed=5622979 ne=1 reason=0 st=3f node=1",
        // line 31
        "RESULT op=3 req=3 oreq=23 step=4 object=2101:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=5626983 "
        "completed=5629979 ne=1 reason=0 st=3f node=1",
        // line 32
        "RESULT op=3 req=3 oreq=24 step=5 object=2102:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=5633983 "
        "completed=5636979 ne=1 reason=0 st=3f node=1",
        // line 33
        "RESULT op=3 req=3 oreq=25 step=6 object=6041:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=37040000 admitted=5640983 "
        "completed=5643979 ne=1 reason=0 st=3f node=1",
        // line 34
        "RESULT op=3 req=3 oreq=26 step=7 object=6061:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=01000000 admitted=5647983 "
        "completed=5650979 ne=1 reason=0 st=3f node=1",
        // line 35
        "RESULT op=3 req=3 oreq=27 step=8 object=6064:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=9e000000 admitted=5654983 "
        "completed=5657979 ne=1 reason=0 st=3f node=1",
        // line 36
        "RESULT op=3 req=3 oreq=28 step=9 object=606c:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=5661983 "
        "completed=5664979 ne=1 reason=0 st=3f node=1",
        // line 37
        "RESULT op=4 req=4 oreq=29 step=1 object=2200:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=5669983 "
        "completed=5672979 ne=1 reason=0 st=3f node=1",
        // line 38
        "RESULT op=4 req=4 oreq=30 step=2 object=2201:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=e8030000 admitted=5675983 "
        "completed=5678979 ne=1 reason=0 st=3f node=1",
        // line 130
        "END trial terminals=29 traffic=87 tail=4 tailLost=0 lost=0; r=release"};
    uint32_t trial = 912;
    size_t first = r->driver.requests.size();
    replayRoute(*r, 1, homeLine(1, trial, 24), HOME_913, 29, home913, sizeof home913 / sizeof home913[0]);
    CHECK(r->downloadsFrom(first) == 0 && r->route.record()->statusDetail == 3);
    r->release();
    const char* const home915[] = {
        // line 3
        "TRIAL id=915 node=2 route=home failure=11 why=home lost=0 terminals=29 traffic=87 tail=0 "
        "tailLost=0 summaries=6 step=4 cycles=0 motion=0 case=1 unsettled=0 gap=5004 lossCancel=0",
        // line 4
        "TRIAL_PLAN route=home node=2 trial=915 attended=1 method=17 search=60 creep=6 ramp=200 "
        "offset=0",
        // line 5
        "TRIAL_RES stack0=8612 stack1=8612 heap0=37616 heap1=37616 heapMin=33176 largest=21504 "
        "gap=5004 dropped=0 admission=0 started=12962706 completed=13160978 tec0=0 rec0=0 tec1=0 "
        "rec1=0",
        // line 6
        "TRIAL_LAST passed=1 blocks=1d 1001=00 603f=0000 2100=0011 6041=8050 6061=01 6064=-49 "
        "606c=0",
        // line 7
        "TRIAL_STATUS code=1 detail=3; home needs the latest controlword and later state",
        // line 8
        "TRIAL_IO which=0 present=1 entries=16 polarity=0000 di0=0001 di1=0002 di2=0003 di3=0000 "
        "di4=0000 di5=0000 di6=0000",
        // line 9
        "TRIAL_HOME method=17 gate=0 identity=1 io=1 state=1 driver=1 2101=0000 2200=0000 "
        "2201=03e8 admitted=0",
        // line 10
        "RESULT op=1 req=1 oreq=32 step=1 object=1000:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=92010400 admitted=12967983 "
        "completed=12970978 ne=1 reason=0 st=3f node=2",
        // line 11
        "RESULT op=1 req=1 oreq=33 step=2 object=1009:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=0c000000 admitted=12974983 "
        "completed=12977979 ne=1 reason=0 st=3f node=2",
        // line 12
        "RESULT op=1 req=1 oreq=34 step=3 object=100a:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=20000000 admitted=12981985 "
        "completed=12984979 ne=1 reason=0 st=3f node=2",
        // line 13
        "RESULT op=1 req=1 oreq=35 step=4 object=1018:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=05000000 admitted=12987983 "
        "completed=12990979 ne=1 reason=0 st=3f node=2",
        // line 14
        "RESULT op=1 req=1 oreq=36 step=5 object=1018:01 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00100000 admitted=12993983 "
        "completed=12996979 ne=1 reason=0 st=3f node=2",
        // line 15
        "RESULT op=1 req=1 oreq=37 step=6 object=1018:02 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=01000000 admitted=12999983 "
        "completed=13002979 ne=1 reason=0 st=3f node=2",
        // line 16
        "RESULT op=1 req=1 oreq=38 step=7 object=1018:03 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=13005983 "
        "completed=13008979 ne=1 reason=0 st=3f node=2",
        // line 17
        "RESULT op=1 req=1 oreq=39 step=8 object=2000:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00040000 admitted=13011983 "
        "completed=13014979 ne=1 reason=0 st=3f node=2",
        // line 18
        "RESULT op=1 req=1 oreq=40 step=9 object=2001:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00020000 admitted=13017983 "
        "completed=13020979 ne=1 reason=0 st=3f node=2",
        // line 19
        "RESULT op=2 req=2 oreq=41 step=1 object=2400:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=10000000 admitted=13024983 "
        "completed=13027979 ne=1 reason=0 st=3f node=2",
        // line 20
        "RESULT op=2 req=2 oreq=42 step=2 object=2400:01 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=13031983 "
        "completed=13034979 ne=1 reason=0 st=3f node=2",
        // line 21
        "RESULT op=2 req=2 oreq=43 step=3 object=2400:02 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=01000000 admitted=13038983 "
        "completed=13041979 ne=1 reason=0 st=3f node=2",
        // line 22
        "RESULT op=2 req=2 oreq=44 step=4 object=2400:03 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=02000000 admitted=13045983 "
        "completed=13048979 ne=1 reason=0 st=3f node=2",
        // line 23
        "RESULT op=2 req=2 oreq=45 step=5 object=2400:04 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=03000000 admitted=13052983 "
        "completed=13055979 ne=1 reason=0 st=3f node=2",
        // line 24
        "RESULT op=2 req=2 oreq=46 step=6 object=2400:05 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=13059983 "
        "completed=13062979 ne=1 reason=0 st=3f node=2",
        // line 25
        "RESULT op=2 req=2 oreq=47 step=7 object=2400:06 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=13066983 "
        "completed=13069979 ne=1 reason=0 st=3f node=2",
        // line 26
        "RESULT op=2 req=2 oreq=48 step=8 object=2400:07 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=13073983 "
        "completed=13076979 ne=1 reason=0 st=3f node=2",
        // line 27
        "RESULT op=2 req=2 oreq=49 step=9 object=2400:08 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=13080983 "
        "completed=13083979 ne=1 reason=0 st=3f node=2",
        // line 28
        "RESULT op=3 req=3 oreq=50 step=1 object=1001:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=00000000 admitted=13087983 "
        "completed=13090979 ne=1 reason=0 st=3f node=2",
        // line 29
        "RESULT op=3 req=3 oreq=51 step=2 object=603f:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=13094983 "
        "completed=13097979 ne=1 reason=0 st=3f node=2",
        // line 30
        "RESULT op=3 req=3 oreq=52 step=3 object=2100:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=11000000 admitted=13101983 "
        "completed=13104979 ne=1 reason=0 st=3f node=2",
        // line 31
        "RESULT op=3 req=3 oreq=53 step=4 object=2101:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=13108983 "
        "completed=13111979 ne=1 reason=0 st=3f node=2",
        // line 32
        "RESULT op=3 req=3 oreq=54 step=5 object=2102:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=13115983 "
        "completed=13118979 ne=1 reason=0 st=3f node=2",
        // line 33
        "RESULT op=3 req=3 oreq=55 step=6 object=6041:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=50800000 admitted=13122983 "
        "completed=13125979 ne=1 reason=0 st=3f node=2",
        // line 34
        "RESULT op=3 req=3 oreq=56 step=7 object=6061:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=01000000 admitted=13129983 "
        "completed=13132979 ne=1 reason=0 st=3f node=2",
        // line 35
        "RESULT op=3 req=3 oreq=57 step=8 object=6064:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=cfffffff admitted=13136983 "
        "completed=13139979 ne=1 reason=0 st=3f node=2",
        // line 36
        "RESULT op=3 req=3 oreq=58 step=9 object=606c:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=13143983 "
        "completed=13146979 ne=1 reason=0 st=3f node=2",
        // line 37
        "RESULT op=4 req=4 oreq=59 step=1 object=2200:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=13151983 "
        "completed=13154979 ne=1 reason=0 st=3f node=2",
        // line 38
        "RESULT op=4 req=4 oreq=60 step=2 object=2201:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=e8030000 admitted=13158001 "
        "completed=13160978 ne=1 reason=0 st=3f node=2",
        // line 132
        "END trial terminals=29 traffic=87 tail=6 tailLost=0 lost=0; r=release"};
    trial = 914;
    first = r->driver.requests.size();
    replayRoute(*r, 2, homeLine(2, trial, 17), HOME_915, 29, home915, sizeof home915 / sizeof home915[0]);
    CHECK(r->downloadsFrom(first) == 0 && r->route.record()->statusDetail == 3);
    r->release();
    const char* const mode917[] = {
        // line 3
        "TRIAL id=917 node=2 route=mode3 failure=0 why=none lost=0 terminals=35 traffic=107 "
        "tail=0 tailLost=0 summaries=6 step=4 cycles=2 motion=1 case=1 unsettled=0 gap=5004 "
        "lossCancel=0",
        // line 4
        "TRIAL_PLAN route=mode3 node=2 trial=917 attended=1 cycles=2 interval=500",
        // line 5
        "TRIAL_RES stack0=8612 stack1=8612 heap0=37616 heap1=37616 heapMin=33176 largest=21504 "
        "gap=5004 dropped=0 admission=0 started=51019707 completed=51705979 tec0=0 rec0=0 tec1=0 "
        "rec1=0",
        // line 6
        "TRIAL_FIRST passed=1 blocks=1d 1001=00 603f=0000 2100=0011 6041=8050 6061=01 6064=-49 "
        "606c=0",
        // line 7
        "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0011 6041=8050 6061=01 6064=-49 "
        "606c=0",
        // line 8
        "TRIAL_LAST passed=1 blocks=1c 1001=00 603f=0000 2100=0011 6041=8050 6061=03 6064=-49 "
        "606c=0",
        // line 9
        "TRIAL_CONTROL prior=0 pword=0000 pop=0 pus=0 latest=0 word=0000 latestop=0",
        // line 10
        "RESULT op=5 req=5 oreq=61 step=1 object=1001:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=00000000 admitted=51024983 "
        "completed=51027979 ne=1 reason=0 st=3f node=2",
        // line 11
        "RESULT op=5 req=5 oreq=62 step=2 object=603f:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=51031983 "
        "completed=51034979 ne=1 reason=0 st=3f node=2",
        // line 12
        "RESULT op=5 req=5 oreq=63 step=3 object=2100:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=11000000 admitted=51038983 "
        "completed=51041979 ne=1 reason=0 st=3f node=2",
        // line 13
        "RESULT op=5 req=5 oreq=64 step=4 object=2101:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=51045983 "
        "completed=51048979 ne=1 reason=0 st=3f node=2",
        // line 14
        "RESULT op=5 req=5 oreq=65 step=5 object=2102:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=51052983 "
        "completed=51055979 ne=1 reason=0 st=3f node=2",
        // line 15
        "RESULT op=5 req=5 oreq=66 step=6 object=6041:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=50800000 admitted=51059983 "
        "completed=51062979 ne=1 reason=0 st=3f node=2",
        // line 16
        "RESULT op=5 req=5 oreq=67 step=7 object=6061:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=01000000 admitted=51066983 "
        "completed=51069979 ne=1 reason=0 st=3f node=2",
        // line 17
        "RESULT op=5 req=5 oreq=68 step=8 object=6064:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=cfffffff admitted=51073983 "
        "completed=51076979 ne=1 reason=0 st=3f node=2",
        // line 18
        "RESULT op=5 req=5 oreq=69 step=9 object=606c:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=51080983 "
        "completed=51083979 ne=1 reason=0 st=3f node=2",
        // line 19
        "RESULT op=6 req=6 oreq=70 step=1 object=1001:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=00000000 admitted=51088983 "
        "completed=51091979 ne=1 reason=0 st=3f node=2",
        // line 20
        "RESULT op=6 req=6 oreq=71 step=2 object=603f:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=51095983 "
        "completed=51098979 ne=1 reason=0 st=3f node=2",
        // line 21
        "RESULT op=6 req=6 oreq=72 step=3 object=2100:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=11000000 admitted=51102983 "
        "completed=51105979 ne=1 reason=0 st=3f node=2",
        // line 22
        "RESULT op=6 req=6 oreq=73 step=4 object=2101:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=51109983 "
        "completed=51112979 ne=1 reason=0 st=3f node=2",
        // line 23
        "RESULT op=6 req=6 oreq=74 step=5 object=2102:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=51116983 "
        "completed=51119979 ne=1 reason=0 st=3f node=2",
        // line 24
        "RESULT op=6 req=6 oreq=75 step=6 object=6041:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=50800000 admitted=51123983 "
        "completed=51126979 ne=1 reason=0 st=3f node=2",
        // line 25
        "RESULT op=6 req=6 oreq=76 step=7 object=6061:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=01000000 admitted=51130983 "
        "completed=51133979 ne=1 reason=0 st=3f node=2",
        // line 26
        "RESULT op=6 req=6 oreq=77 step=8 object=6064:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=cfffffff admitted=51137983 "
        "completed=51140979 ne=1 reason=0 st=3f node=2",
        // line 27
        "RESULT op=6 req=6 oreq=78 step=9 object=606c:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=51144983 "
        "completed=51147979 ne=1 reason=0 st=3f node=2",
        // line 28
        "RESULT op=7 req=7 oreq=79 step=1 object=6060:00 dir=1 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=0 data=00000000 admitted=51153983 "
        "completed=51156979 ne=1 reason=0 st=3f node=2",
        // line 29
        "RESULT op=8 req=8 oreq=80 step=1 object=1001:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=00000000 admitted=51160983 "
        "completed=51163979 ne=1 reason=0 st=3f node=2",
        // line 30
        "RESULT op=8 req=8 oreq=81 step=2 object=603f:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=51167983 "
        "completed=51170979 ne=1 reason=0 st=3f node=2",
        // line 31
        "RESULT op=8 req=8 oreq=82 step=3 object=2100:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=11000000 admitted=51174983 "
        "completed=51177979 ne=1 reason=0 st=3f node=2",
        // line 32
        "RESULT op=8 req=8 oreq=83 step=4 object=2101:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=51181983 "
        "completed=51184979 ne=1 reason=0 st=3f node=2",
        // line 33
        "RESULT op=8 req=8 oreq=84 step=5 object=2102:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=51188983 "
        "completed=51191979 ne=1 reason=0 st=3f node=2",
        // line 34
        "RESULT op=8 req=8 oreq=85 step=6 object=6041:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=50800000 admitted=51195983 "
        "completed=51198979 ne=1 reason=0 st=3f node=2",
        // line 35
        "RESULT op=8 req=8 oreq=86 step=7 object=6061:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=03000000 admitted=51202983 "
        "completed=51205979 ne=1 reason=0 st=3f node=2",
        // line 36
        "RESULT op=8 req=8 oreq=87 step=8 object=6064:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=cfffffff admitted=51209983 "
        "completed=51212979 ne=1 reason=0 st=3f node=2",
        // line 37
        "RESULT op=8 req=8 oreq=88 step=9 object=606c:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=51216983 "
        "completed=51219979 ne=1 reason=0 st=3f node=2",
        // line 38
        "RESULT op=9 req=9 oreq=89 step=1 object=2100:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=11000000 admitted=51660983 "
        "completed=51663979 ne=1 reason=0 st=3f node=2",
        // line 39
        "RESULT op=9 req=9 oreq=90 step=2 object=2101:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=51667983 "
        "completed=51670979 ne=1 reason=0 st=3f node=2",
        // line 40
        "RESULT op=9 req=9 oreq=91 step=3 object=2102:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=51674983 "
        "completed=51677979 ne=1 reason=0 st=3f node=2",
        // line 41
        "RESULT op=9 req=9 oreq=92 step=4 object=6041:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=50800000 admitted=51681983 "
        "completed=51684979 ne=1 reason=0 st=3f node=2",
        // line 42
        "RESULT op=9 req=9 oreq=93 step=5 object=6061:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=03000000 admitted=51688983 "
        "completed=51691979 ne=1 reason=0 st=3f node=2",
        // line 43
        "RESULT op=9 req=9 oreq=94 step=6 object=6064:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=cfffffff admitted=51695983 "
        "completed=51698979 ne=1 reason=0 st=3f node=2",
        // line 44
        "RESULT op=9 req=9 oreq=95 step=7 object=606c:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=51702983 "
        "completed=51705979 ne=1 reason=0 st=3f node=2",
        // line 158
        "END trial terminals=35 traffic=107 tail=6 tailLost=0 lost=0; r=release"};
    trial = 916;
    first = r->driver.requests.size();
    // Since fix round c the route reads the identity first, which the mode select compares: node 2's identity
    // replies of this boot (home 915's). Then the record's replies to its two admission reads (RESULT lines
    // 10-27) and to its last cycle (lines 38-44), in the typed mode select's order; its third full read
    // (lines 29-37) has no counterpart now.
    Captured typed[34];
    std::copy(HOME_915, HOME_915 + 9, typed);
    std::copy(MODE3_917, MODE3_917 + 18, typed + 9);
    std::copy(MODE3_917 + 27, MODE3_917 + 34, typed + 27);
    Drive& node2 = r->driver.drives[1];
    node2.script = typed;
    node2.scriptLength = 34;
    node2.scriptAt = 0;
    r->run(modeThreeLine(2, trial, 2, 500));
    node2.script = nullptr;
    CHECK(node2.scriptAt == 34);
    const std::vector<M::Frame> written = downloads(*r, first, 2);
    const uint8_t three[8] = {0x2f, 0x60, 0x60, 0, 3, 0, 0, 0};
    CHECK(written.size() == 1 && frameIs(written[0], three) && node2.mode == 3);
    CHECK(r->route.record()->failure == E::RouteFailure::NONE && r->route.record()->cycles == 1);
    CHECK(r->downloadsFrom(0) == 1);
    // The plan, both admission reads and the control summary as recorded (lines 4, 6, 7 and 9), then every
    // RESULT of the record but the third full read's: the reads, the one 6060 write (line 28) and the last
    // cycle, value for value. The library numbers its cycle's steps after its write's.
    const std::vector<std::string> got = replayed(r->dump());
    std::vector<std::string> results;
    for (const std::string& line : got) {
        for (size_t at : {size_t(1), size_t(3), size_t(4), size_t(6)})
            if (line.compare(0, 11, std::string(mode917[at]).substr(0, 11)) == 0)
                CHECK(sameLine(line, mode917[at], ""));
        if (line.compare(0, 7, "RESULT ") == 0)
            results.push_back(line);
    }
    CHECK(results.size() == 9 + 26);
    for (size_t i = 0; i < 9 && i < results.size(); ++i) // The identity, as home 915 read it.
        CHECK(sameLine(results[i], home915[7 + i], "op req oreq admitted completed step"));
    for (size_t i = 9; i < results.size() && i < 9 + 26; ++i) {
        const size_t j = i - 9;
        CHECK(sameLine(results[i], mode917[j < 19 ? 7 + j : 35 + (j - 19)], "op req oreq admitted completed step"));
    }
    CHECK(has(r->dump(), "TRIAL_MODE own=1 start=1 requested=3 from=1 state=2 outcome=1 exec=1 completion=1 "));
    CHECK(has(r->dump(), " s0=8050 m0=0011 p0=-49 s1=8050 m1=0011 mode=3 p1=-49 v1=0\n"));
    r->release();
}
// Boot B of round 4 (image 627bb42, drives power-cycled by the user): mode1 and the attended enable
// on both nodes (trials 1103 to 1106, here on this fake's own replies with the suite's lines), then
// home 1107 on node 1 (docs/bench/20261109T1251Z-r4b-home24-node1-1107/rx.txt) and home 1108 on node
// 2 (20261109T1251Z-r4b-home17-node2-1108). With the enable's 000F as the latest word both pass the
// session and reach the library, which refuses at its CLOSED gate, code=3 detail=7, "homing needs
// exact selected-firmware qualification", after the 29 reads and before any write. Node states as
// read: enabled (6041 8437, 2100 0001), mode 1, at 0.
void replayRouteBootR4b() {
    scenario = "replay r4b";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 1102;
    enabled(*r, trial, 1);
    enabled(*r, trial, 2);
    CHECK(trial == 1106 && r->route.motionAdmissions() == 4);
    const char* const home1107[] = {
        // line 3
        "TRIAL id=1107 node=1 route=home failure=11 why=home lost=0 terminals=29 traffic=87 "
        "tail=0 tailLost=0 summaries=6 step=4 cycles=0 motion=4 case=1 unsettled=0 gap=5002 "
        "lossCancel=0",
        // line 4
        "TRIAL_PLAN route=home node=1 trial=1107 attended=1 method=24 search=60 creep=6 ramp=200 "
        "offset=0",
        // line 5
        "TRIAL_RES stack0=8296 stack1=7592 heap0=37616 heap1=37616 heapMin=33176 largest=21504 "
        "gap=5002 dropped=0 admission=0 started=257469837 completed=257670985 tec0=0 rec0=0 "
        "tec1=0 rec1=0",
        // line 6
        "TRIAL_LAST passed=1 blocks=1d 1001=00 603f=0000 2100=0001 6041=8437 6061=01 6064=0 "
        "606c=0",
        // line 7
        "TRIAL_STATUS code=3 detail=7; homing needs exact selected-firmware qualification",
        // line 8
        "TRIAL_IO which=0 present=1 entries=16 polarity=0000 di0=0001 di1=0002 di2=0003 di3=0000 "
        "di4=0000 di5=0000 di6=0000",
        // line 9
        "TRIAL_HOME method=24 gate=0 identity=1 io=1 state=1 driver=1 2101=0000 2200=0000 "
        "2201=03e8 admitted=0",
        // line 10
        "RESULT op=20 req=20 oreq=237 step=1 object=1000:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=92010400 admitted=257474987 "
        "completed=257477985 ne=1 reason=0 st=3f node=1",
        // line 11
        "RESULT op=20 req=20 oreq=238 step=2 object=1009:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=0c000000 admitted=257481987 "
        "completed=257484985 ne=1 reason=0 st=3f node=1",
        // line 12
        "RESULT op=20 req=20 oreq=239 step=3 object=100a:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=20000000 admitted=257488987 "
        "completed=257491985 ne=1 reason=0 st=3f node=1",
        // line 13
        "RESULT op=20 req=20 oreq=240 step=4 object=1018:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=05000000 admitted=257494990 "
        "completed=257497985 ne=1 reason=0 st=3f node=1",
        // line 14
        "RESULT op=20 req=20 oreq=241 step=5 object=1018:01 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00100000 admitted=257500988 "
        "completed=257503985 ne=1 reason=0 st=3f node=1",
        // line 15
        "RESULT op=20 req=20 oreq=242 step=6 object=1018:02 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=01000000 admitted=257506988 "
        "completed=257509985 ne=1 reason=0 st=3f node=1",
        // line 16
        "RESULT op=20 req=20 oreq=243 step=7 object=1018:03 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=257512988 "
        "completed=257515985 ne=1 reason=0 st=3f node=1",
        // line 17
        "RESULT op=20 req=20 oreq=244 step=8 object=2000:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00040000 admitted=257518990 "
        "completed=257521985 ne=1 reason=0 st=3f node=1",
        // line 18
        "RESULT op=20 req=20 oreq=245 step=9 object=2001:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00020000 admitted=257524988 "
        "completed=257527985 ne=1 reason=0 st=3f node=1",
        // line 19
        "RESULT op=21 req=21 oreq=246 step=1 object=2400:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=10000000 admitted=257532987 "
        "completed=257535985 ne=1 reason=0 st=3f node=1",
        // line 20
        "RESULT op=21 req=21 oreq=247 step=2 object=2400:01 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=257539987 "
        "completed=257542985 ne=1 reason=0 st=3f node=1",
        // line 21
        "RESULT op=21 req=21 oreq=248 step=3 object=2400:02 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=01000000 admitted=257546987 "
        "completed=257549985 ne=1 reason=0 st=3f node=1",
        // line 22
        "RESULT op=21 req=21 oreq=249 step=4 object=2400:03 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=02000000 admitted=257553987 "
        "completed=257556985 ne=1 reason=0 st=3f node=1",
        // line 23
        "RESULT op=21 req=21 oreq=250 step=5 object=2400:04 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=03000000 admitted=257560987 "
        "completed=257563985 ne=1 reason=0 st=3f node=1",
        // line 24
        "RESULT op=21 req=21 oreq=251 step=6 object=2400:05 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=257567987 "
        "completed=257570985 ne=1 reason=0 st=3f node=1",
        // line 25
        "RESULT op=21 req=21 oreq=252 step=7 object=2400:06 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=257574987 "
        "completed=257577985 ne=1 reason=0 st=3f node=1",
        // line 26
        "RESULT op=21 req=21 oreq=253 step=8 object=2400:07 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=257581987 "
        "completed=257584985 ne=1 reason=0 st=3f node=1",
        // line 27
        "RESULT op=21 req=21 oreq=254 step=9 object=2400:08 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=257588987 "
        "completed=257591985 ne=1 reason=0 st=3f node=1",
        // line 28
        "RESULT op=22 req=22 oreq=255 step=1 object=1001:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=00000000 admitted=257596987 "
        "completed=257599985 ne=1 reason=0 st=3f node=1",
        // line 29
        "RESULT op=22 req=22 oreq=256 step=2 object=603f:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=257603987 "
        "completed=257606985 ne=1 reason=0 st=3f node=1",
        // line 30
        "RESULT op=22 req=22 oreq=257 step=3 object=2100:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=01000000 admitted=257610987 "
        "completed=257613985 ne=1 reason=0 st=3f node=1",
        // line 31
        "RESULT op=22 req=22 oreq=258 step=4 object=2101:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=257617987 "
        "completed=257620985 ne=1 reason=0 st=3f node=1",
        // line 32
        "RESULT op=22 req=22 oreq=259 step=5 object=2102:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=257624987 "
        "completed=257627985 ne=1 reason=0 st=3f node=1",
        // line 33
        "RESULT op=22 req=22 oreq=260 step=6 object=6041:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=37840000 admitted=257631987 "
        "completed=257634985 ne=1 reason=0 st=3f node=1",
        // line 34
        "RESULT op=22 req=22 oreq=261 step=7 object=6061:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=01000000 admitted=257638987 "
        "completed=257641985 ne=1 reason=0 st=3f node=1",
        // line 35
        "RESULT op=22 req=22 oreq=262 step=8 object=6064:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=257645987 "
        "completed=257648985 ne=1 reason=0 st=3f node=1",
        // line 36
        "RESULT op=22 req=22 oreq=263 step=9 object=606c:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=257652987 "
        "completed=257655985 ne=1 reason=0 st=3f node=1",
        // line 37
        "RESULT op=23 req=23 oreq=264 step=1 object=2200:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=257660987 "
        "completed=257663985 ne=1 reason=0 st=3f node=1",
        // line 38
        "RESULT op=23 req=23 oreq=265 step=2 object=2201:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=e8030000 admitted=257667987 "
        "completed=257670985 ne=1 reason=0 st=3f node=1",
        // line 132
        "END trial terminals=29 traffic=87 tail=6 tailLost=0 lost=0; r=release"};
    size_t first = r->driver.requests.size();
    replayRoute(*r, 1, homeLine(1, trial, 24), HOME_1107, 29, home1107, sizeof home1107 / sizeof home1107[0]);
    CHECK(r->downloadsFrom(first) == 0 && r->route.record()->statusCode == 3 &&
          r->route.record()->statusDetail == 7 && !r->route.record()->homeAdmitted);
    r->release();
    const char* const home1108[] = {
        // line 3
        "TRIAL id=1108 node=2 route=home failure=11 why=home lost=0 terminals=29 traffic=87 "
        "tail=0 tailLost=0 summaries=6 step=4 cycles=0 motion=4 case=1 unsettled=0 gap=5002 "
        "lossCancel=0",
        // line 4
        "TRIAL_PLAN route=home node=2 trial=1108 attended=1 method=17 search=60 creep=6 ramp=200 "
        "offset=0",
        // line 5
        "TRIAL_RES stack0=7592 stack1=7592 heap0=37616 heap1=37616 heapMin=33176 largest=21504 "
        "gap=5002 dropped=0 admission=0 started=262807842 completed=263008985 tec0=0 rec0=0 "
        "tec1=0 rec1=0",
        // line 6
        "TRIAL_LAST passed=1 blocks=1d 1001=00 603f=0000 2100=0001 6041=8437 6061=01 6064=0 "
        "606c=0",
        // line 7
        "TRIAL_STATUS code=3 detail=7; homing needs exact selected-firmware qualification",
        // line 8
        "TRIAL_IO which=0 present=1 entries=16 polarity=0000 di0=0001 di1=0002 di2=0003 di3=0000 "
        "di4=0000 di5=0000 di6=0000",
        // line 9
        "TRIAL_HOME method=17 gate=0 identity=1 io=1 state=1 driver=1 2101=0000 2200=0000 "
        "2201=03e8 admitted=0",
        // line 10
        "RESULT op=20 req=20 oreq=266 step=1 object=1000:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=92010400 admitted=262812987 "
        "completed=262815985 ne=1 reason=0 st=3f node=2",
        // line 11
        "RESULT op=20 req=20 oreq=267 step=2 object=1009:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=0c000000 admitted=262819987 "
        "completed=262822985 ne=1 reason=0 st=3f node=2",
        // line 12
        "RESULT op=20 req=20 oreq=268 step=3 object=100a:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=20000000 admitted=262826987 "
        "completed=262829985 ne=1 reason=0 st=3f node=2",
        // line 13
        "RESULT op=20 req=20 oreq=269 step=4 object=1018:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=05000000 admitted=262832992 "
        "completed=262835985 ne=1 reason=0 st=3f node=2",
        // line 14
        "RESULT op=20 req=20 oreq=270 step=5 object=1018:01 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00100000 admitted=262838990 "
        "completed=262841985 ne=1 reason=0 st=3f node=2",
        // line 15
        "RESULT op=20 req=20 oreq=271 step=6 object=1018:02 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=01000000 admitted=262844990 "
        "completed=262847985 ne=1 reason=0 st=3f node=2",
        // line 16
        "RESULT op=20 req=20 oreq=272 step=7 object=1018:03 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=262850992 "
        "completed=262853985 ne=1 reason=0 st=3f node=2",
        // line 17
        "RESULT op=20 req=20 oreq=273 step=8 object=2000:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00040000 admitted=262856990 "
        "completed=262859985 ne=1 reason=0 st=3f node=2",
        // line 18
        "RESULT op=20 req=20 oreq=274 step=9 object=2001:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00020000 admitted=262862992 "
        "completed=262865985 ne=1 reason=0 st=3f node=2",
        // line 19
        "RESULT op=21 req=21 oreq=275 step=1 object=2400:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=10000000 admitted=262870987 "
        "completed=262873985 ne=1 reason=0 st=3f node=2",
        // line 20
        "RESULT op=21 req=21 oreq=276 step=2 object=2400:01 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=262877987 "
        "completed=262880985 ne=1 reason=0 st=3f node=2",
        // line 21
        "RESULT op=21 req=21 oreq=277 step=3 object=2400:02 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=01000000 admitted=262884987 "
        "completed=262887985 ne=1 reason=0 st=3f node=2",
        // line 22
        "RESULT op=21 req=21 oreq=278 step=4 object=2400:03 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=02000000 admitted=262891987 "
        "completed=262894985 ne=1 reason=0 st=3f node=2",
        // line 23
        "RESULT op=21 req=21 oreq=279 step=5 object=2400:04 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=03000000 admitted=262898987 "
        "completed=262901985 ne=1 reason=0 st=3f node=2",
        // line 24
        "RESULT op=21 req=21 oreq=280 step=6 object=2400:05 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=262905987 "
        "completed=262908985 ne=1 reason=0 st=3f node=2",
        // line 25
        "RESULT op=21 req=21 oreq=281 step=7 object=2400:06 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=262912987 "
        "completed=262915985 ne=1 reason=0 st=3f node=2",
        // line 26
        "RESULT op=21 req=21 oreq=282 step=8 object=2400:07 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=262919987 "
        "completed=262922985 ne=1 reason=0 st=3f node=2",
        // line 27
        "RESULT op=21 req=21 oreq=283 step=9 object=2400:08 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=262926987 "
        "completed=262929985 ne=1 reason=0 st=3f node=2",
        // line 28
        "RESULT op=22 req=22 oreq=284 step=1 object=1001:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=00000000 admitted=262934987 "
        "completed=262937985 ne=1 reason=0 st=3f node=2",
        // line 29
        "RESULT op=22 req=22 oreq=285 step=2 object=603f:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=262941987 "
        "completed=262944985 ne=1 reason=0 st=3f node=2",
        // line 30
        "RESULT op=22 req=22 oreq=286 step=3 object=2100:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=01000000 admitted=262948987 "
        "completed=262951985 ne=1 reason=0 st=3f node=2",
        // line 31
        "RESULT op=22 req=22 oreq=287 step=4 object=2101:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=262955987 "
        "completed=262958985 ne=1 reason=0 st=3f node=2",
        // line 32
        "RESULT op=22 req=22 oreq=288 step=5 object=2102:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=262962987 "
        "completed=262965985 ne=1 reason=0 st=3f node=2",
        // line 33
        "RESULT op=22 req=22 oreq=289 step=6 object=6041:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=37840000 admitted=262969987 "
        "completed=262972985 ne=1 reason=0 st=3f node=2",
        // line 34
        "RESULT op=22 req=22 oreq=290 step=7 object=6061:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=1 data=01000000 admitted=262976987 "
        "completed=262979985 ne=1 reason=0 st=3f node=2",
        // line 35
        "RESULT op=22 req=22 oreq=291 step=8 object=6064:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=262983987 "
        "completed=262986985 ne=1 reason=0 st=3f node=2",
        // line 36
        "RESULT op=22 req=22 oreq=292 step=9 object=606c:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=4 data=00000000 admitted=262990987 "
        "completed=262993985 ne=1 reason=0 st=3f node=2",
        // line 37
        "RESULT op=23 req=23 oreq=293 step=1 object=2200:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=00000000 admitted=262998987 "
        "completed=263001985 ne=1 reason=0 st=3f node=2",
        // line 38
        "RESULT op=23 req=23 oreq=294 step=2 object=2201:00 dir=0 outcome=0 ack=1 possible=1 "
        "uncertain=0 abort=00000000 cleanup=0 size=2 data=e8030000 admitted=263005987 "
        "completed=263008985 ne=1 reason=0 st=3f node=2",
        // line 130
        "END trial terminals=29 traffic=87 tail=4 tailLost=0 lost=0; r=release"};
    first = r->driver.requests.size();
    replayRoute(*r, 2, homeLine(2, trial, 17), HOME_1108, 29, home1108, sizeof home1108 / sizeof home1108[0]);
    CHECK(r->downloadsFrom(first) == 0 && r->route.record()->statusDetail == 7);
    CHECK(r->route.motionAdmissions() == 4); // HOME weighs no motion.
    r->release();
}
// Prompt 55's forced trigger timeout (bench item e): a POSITION line with the optional last field gives
// only its 001F trigger a response budget below this fixture's one-turn reply. The trigger times out, the
// route ends with its effect uncertain, and exactly one trigger frame is on the wire: nothing replays it.
void testForcedTriggerTimeout() {
    scenario = "trigger-timeout";
    E::RoutePlan parsed;
    std::string line = "P1,9,1,0,16,1,1000,1000,4,100,0,0,0,0,0,500";
    CHECK(E::parseRouteCommand(line.data(), line.size(), parsed) && parsed.triggerResponseUs == 500);
    line = "P1,9,1,0,16,1,1000,1000,4,100,0,0,0,0,0,250000";
    CHECK(E::parseRouteCommand(line.data(), line.size(), parsed) && parsed.triggerResponseUs == 250000);
    line = "P1,9,1,0,16,1,1000,1000,4,100,0,0,0,0,0";
    CHECK(E::parseRouteCommand(line.data(), line.size(), parsed) && parsed.triggerResponseUs == 0);
    for (const char* bad : {"P1,9,1,0,16,1,1000,1000,4,100,0,0,0,0,0,99", "P1,9,1,0,16,1,1000,1000,4,100,0,0,0,0,0,250001",
                            "P1,9,1,0,16,1,1000,1000,4,100,0,0,0,0,0,500,1"}) {
        line = bad;
        CHECK(!E::parseRouteCommand(line.data(), line.size(), parsed));
    }
    E::RoutePlan other;
    other.kind = E::RouteKind::STOP;
    other.triggerResponseUs = 500; // Only POSITION and RELATIVE carry it, however a plan is built.
    CHECK(!E::routePlanValid(other));
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    enabled(*r, trial);
    r->driver.drives[0].silentIndex = 0x6040;
    r->driver.drives[0].silentWord = 0x001f;
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& p = r->run(position(1, trial, 0, 16, 4, 100) + ",5000");
    CHECK(p.failure == E::RouteFailure::SERVICE);
    r->turns(600);
    unsigned triggers = 0;
    const uint8_t trigger[8] = {0x2b, 0x40, 0x60, 0, 0x1f, 0, 0, 0};
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        triggers += download(r->driver.requests[i], 1, trigger);
    CHECK(triggers == 1);
    CHECK(has(r->dump(), " trigResp=5000 reuse=marker\n"));
    r->release();
}
// Prompt 55's quick-stop reissue (bench item f): a second STOP route with QUICK_STOP is a new operation,
// not a replay. Each sends one 6040 word, 000B only, never 010F, 000F or an enable word, and the second
// carries its own operation identity. Here the first stop's reply is lost, so it ends uncertain; the
// owner's resync marker reopens the route, the explicit close (`x`) lets the session reserve again,
// and the reissued stop goes out as new intent.
void testQuickStopReissue() {
    scenario = "quick-reissue";
    std::unique_ptr<Rig> r(new Rig);
    uint32_t trial = 0;
    enabled(*r, trial);
    Drive& d = r->driver.drives[0];
    d.silentIndex = 0x6040;
    d.silentWord = 0x000b;
    d.silentSkip = 0;
    const size_t first = r->driver.requests.size();
    const E::RouteRecord& lost = r->run("S1," + id(trial) + ",1,2,2000,0,500");
    CHECK(lost.failure != E::RouteFailure::NONE);
    const uint32_t firstOperation = r->one.stopAction(L::StopKind::QUICK_STOP).operation;
    r->turns(400);
    r->release();
    const uint8_t quick[8] = {0x2b, 0x40, 0x60, 0, 0x0b, 0, 0, 0};
    unsigned words = 0;
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        if (r->driver.requests[i].data[0] != 0x40 && r->driver.requests[i].data[0] != 0x80) {
            CHECK(download(r->driver.requests[i], 1, quick));
            ++words;
        }
    bool aborted = false; // The lost 000B's one cleanup abort 0x05040000.
    for (size_t i = first; i < r->driver.requests.size(); ++i)
        aborted |= timeoutAbort(r->driver.requests[i], 1, 0x6040);
    CHECK(words == 1 && aborted);
    d.silentIndex = 0;
    CHECK(!r->services.unresolved(0) && r->firmware.owner().stats().markers >= 1);
    CHECK(closeAll(*r) == 1);
    const size_t second = r->driver.requests.size();
    // The reissue: the session withdrew its predecessor evidence when the first 000B may have left, and
    // the close dropped the latest word, so the policy's best-effort branch is what remains: 000B again.
    const E::RouteRecord& again = r->run("S1," + id(trial) + ",1,2,2000,3000,500");
    CHECK(again.stopPathRequested == uint8_t(E::StopPath::BEST_EFFORT));
    const uint32_t secondOperation = r->one.bestEffort().operation;
    CHECK(secondOperation && secondOperation != firstOperation);
    words = 0;
    for (size_t i = second; i < r->driver.requests.size(); ++i)
        if (r->driver.requests[i].data[0] != 0x40 && r->driver.requests[i].data[0] != 0x80) {
            CHECK(download(r->driver.requests[i], 1, quick));
            ++words;
        }
    CHECK(words == 1);
    r->release();
}
} // namespace

// Packet 8's planned boot, replayed in order through the real routes on this fake, with the procedure's
// motion values (docs/reports/bench_closure_18_33/packet_8_procedure.md) and this fake's identity and
// signals. It shows that the existing routes admit every planned line in that order within one boot's
// twelve motion admissions, with no new route: node 1's negative relative move, node 2's halted position
// move, its rearm and the relative experiment that tells the two candidate bases apart, a HALT from a
// held 005F with node 2 observing, and a quick stop from node 2's acknowledged 005F. Nothing here is a
// drive measurement: this fake chooses every report, and its ACTUAL base is its own choice.
void testPacket8Plan() {
    scenario = "packet-8-plan";
    std::unique_ptr<Rig> r(new Rig);
    Drive& one = r->driver.drives[0];
    Drive& two = r->driver.drives[1];
    one.statusBits = true;
    two.releaseWords = true;
    uint32_t trial = 0;
    enabled(*r, trial, 1);
    // Item 2: -100 native pulses at 6 rpm, ramps 200/200 ms, 30 s deadline polled every 3 s, ACTUAL.
    MoveSpec negative;
    negative.rel = 1;
    negative.target = -100;
    negative.rpm = 6;
    negative.up = negative.down = 200;
    negative.deadline = 30000;
    negative.interval = 3000;
    MoveSpec tighter = negative;
    tighter.interval = 2500; // One cycle more than the record holds: the runner refuses it first too.
    CHECK(std::strcmp(r->start(move(1, trial, tighter)), "capacity") == 0);
    const E::RouteRecord& g = r->run(move(1, trial, negative));
    CHECK(g.failure == E::RouteFailure::NONE && g.moveRequested && g.witnessBasis == 1 && g.witnessPosition == 0);
    const L::MoveContext& c = r->one.moveAction();
    CHECK(c.state == M::ActionState::SUCCEEDED && c.rearm == M::ActionExecution::ACKNOWLEDGED &&
          c.parameters.targetNative == -100 && c.parameters.target.endpointNative == -100 && one.position == -100);
    CHECK(has(r->dump(), " sp=0 target=-100 rpm=6 up=200 down=200 deadline=30000 interval=3000 kind=0 "));
    r->release();
    enabled(*r, trial, 2);
    // Item 3: a halted absolute move on node 2, its rearm, then the relative experiment from the halt.
    two.travelReads = 1000; // Still running at the planned HALT.
    const size_t halted = r->driver.requests.size();
    const E::RouteRecord& p = r->run("P2," + id(trial) + ",1,0,600,6,500,500,4,1000,1,2,2000,0,250");
    CHECK(p.failure == E::RouteFailure::NONE && p.stopRequested && wordsFrom(*r, halted, 2, 0x010f) == 1);
    const uint32_t positionTrial = p.plan.trial;
    r->release();
    CHECK(r->run("R2," + id(trial) + ",1,2,8,1000").failure == E::RouteFailure::NONE);
    r->release();
    two.travelReads = 3;
    const E::RouteRecord& v = r->run("L2," + id(trial) + ",1,0,200,6,500,500,10,1000,0,0,0,0,0");
    CHECK(v.failure == E::RouteFailure::NONE && v.checkPassed && v.targetReadPresent && v.targetRead == 600);
    CHECK(v.commandedKnown && v.commanded == 600 && v.commandedTrial == positionTrial && !v.commandedRelative);
    CHECK(has(r->dump(), ("TRIAL_BASE read=1 target=600 known=1 prev=600 prevTrial=" + std::to_string(positionTrial) +
                          " prevRelative=0 ").c_str()));
    CHECK(two.position == 200); // This fake's ACTUAL choice; COMMANDED would have reached 800.
    r->release();
    // Item 4: a HALT from node 1's held 005F with node 2 observing, then a quick stop from node 2's
    // acknowledged 005F as its own request.
    one.travelReads = 1000;
    MoveSpec halt;
    halt.rel = 1;
    halt.sp = halt.base = -100;
    halt.target = 600;
    halt.rpm = 6;
    halt.up = halt.down = 200;
    halt.interval = 2500;
    halt.obs = 2;
    halt.stop = "1,2,1500,0,750";
    halt.deadline = 5000; // Beyond the library's 13 services at the routes' 100 + 250 ms, as below.
    const size_t observed = r->driver.requests.size();
    const E::RouteRecord& h = r->run(move(1, trial, halt));
    CHECK(h.failure == E::RouteFailure::NONE && h.moveRequested && h.stopRequested && h.observerPassed);
    CHECK(h.stopPathRequested == uint8_t(E::StopPath::CONFIRMED) && h.terminalCount <= E::ROUTE_TERMINALS);
    const L::ActionContext& hs = r->one.stopAction(L::StopKind::HALT);
    CHECK(hs.state == M::ActionState::SUCCEEDED && hs.predecessorWord == 0x005f && !hs.predecessorDocumented);
    // The checked HALT clears the fence (2026-11-17).
    CHECK(r->one.moveAction().interruption == M::MoveInterruption::STOP && !r->one.moveFenced());
    CHECK(wordsFrom(*r, observed, 1, 0x005f) == 1 && wordsFrom(*r, observed, 1, 0x010f) == 1 &&
          wordsFrom(*r, observed, 1, 0x000f) == 0 && toNode(*r, observed, 2, true) == 0);
    CHECK(has(r->dump(), " kind=1 after=2 sd=1500 be=0 si=750 rel=1 base=-100 obs=2\n"));
    r->release();
    const size_t quick = r->driver.requests.size();
    const E::RouteRecord& q = r->run("S2," + id(trial) + ",1,2,2000,0,250");
    CHECK(q.failure == E::RouteFailure::NONE && q.stopPathRequested == uint8_t(E::StopPath::CONFIRMED));
    const L::ActionContext& qs = r->two.stopAction(L::StopKind::QUICK_STOP);
    CHECK(qs.state == M::ActionState::SUCCEEDED && qs.predecessorWord == 0x005f && !qs.predecessorDocumented);
    CHECK(wordsFrom(*r, quick, 2, 0x000b) == 1 && r->downloadsFrom(quick) == 1 && q.motionTotal == 12);
    r->release();
    // Twelve motion admissions: nothing further moves in this boot, and neither stop is a rearm's predecessor.
    CHECK(std::strcmp(r->start(rearm(2, trial, 3, 100, 1, 3)), "budget") == 0);
    CHECK(std::strcmp(r->start(move(1, trial, negative)), "budget") == 0);

    // A move deadline at or under 13 services at the binding's configured timeout is refused by
    // the library before any write, but only after the firmware counted the line and its planned stop;
    // scripts/s2_bench.py therefore refuses such a line before it is sent or counted.
    scenario = "packet-8-short-move-deadline";
    std::unique_ptr<Rig> s(new Rig);
    s->driver.drives[0].statusBits = true;
    trial = 0;
    enabled(*s, trial, 1);
    MoveSpec early = halt;
    early.sp = early.base = 0;
    early.obs = 0;
    early.deadline = uint32_t(13 * M::serviceBudgetUs(M::TimingPolicy().responseTimeoutUs) / 1000);
    const size_t mark = s->driver.requests.size();
    const E::RouteRecord& x = s->run(move(1, trial, early));
    CHECK(x.failure == E::RouteFailure::REFUSED && std::strcmp(x.why, "move") == 0 && !x.moveRequested);
    CHECK(x.statusPresent && std::strstr(x.statusMessage, "does not cover every scheduled service"));
    CHECK(x.motionTotal == 4 && s->downloadsFrom(mark) == 0); // M, E, and this move with its planned stop.
}

void testVelocityNmt() {
    scenario = "velocity NMT";
    for (unsigned variant = 0; variant != 6; ++variant) {
        std::unique_ptr<Rig> r(new Rig);
        releasedModeThree(r->driver.drives[0]);
        uint32_t trial = 0;
        qualified(*r, trial);
        r->driver.nmtEnabled = true;
        r->driver.nmtLostStopBeat = variant == 1;
        r->driver.nmtLostPreopBeat = variant == 2;
        r->driver.nmtFailPreop = variant == 3;
        r->driver.nmtRejectStop = variant == 4;
        r->driver.nmtHoldTurns = variant == 5 ? 1700 : 0;
        r->turns(3);
        VelocitySpec spec;
        spec.kind = 2;
        spec.duration = 13000;
        spec.deadline = 24000;
        std::string line = velocityLine(1, trial, spec);
        line[0] = 'n';
        const E::RouteRecord& record = r->run(line);
        const E::NmtVelocityRecord& n = record.velocityNmt;
        if (n.failure != E::NmtVelocityFailure::NONE && variant == 0)
            std::fprintf(stderr, "%s", r->dump().c_str());
        CHECK(record.velocityNmtOffered);
        CHECK(n.phase == E::NmtVelocityPhase::DONE && !n.pending.owner);
        CHECK(n.attempted[0] && n.terminal[0]);
        CHECK(n.attempted[1] == (variant != 4) && n.terminal[1] == (variant != 4));
        CHECK(n.result[0].transfer.command == C::NmtCommand::STOP);
        CHECK(variant == 4 || n.result[1].transfer.command == C::NmtCommand::PRE_OPERATIONAL);
        CHECK(n.stopDueUs == r->one.velocityAction().stopDueUs &&
              n.deadlineUs == r->one.velocityAction().deadlineUs);
        CHECK(n.stopEndUs == n.startedUs + 1500000 && n.preopEndUs == n.startedUs + 3000000);
        unsigned stops = 0, preops = 0;
        for (const M::Frame& f : r->driver.requests) {
            if (f.id == 0) {
                CHECK(f.dlc == 2 && !f.extended && !f.rtr && f.data[1] == 1);
                stops += f.data[0] == 2;
                preops += f.data[0] == 0x80;
            }
        }
        CHECK(stops == (variant == 4 ? 0u : 1u) && preops == (variant == 4 ? 0u : 1u));
        CHECK(record.terminalCount <= E::ROUTE_TERMINALS && record.trafficCount <= E::ROUTE_TRAFFIC);
        CHECK(r->dump().find("TRIAL_NMT_SAMPLE which=0") != std::string::npos);
        if (variant == 0) {
            CHECK(n.failure == E::NmtVelocityFailure::NONE && n.stoppedUs && n.preoperationalUs);
            CHECK(n.before.present && n.before.velocity > 0 && n.after.present && n.after.velocity > 0);
            CHECK(n.after.earliestUs > n.preoperationalUs && n.after.cycle > n.before.cycle);
            if (r->one.velocityNeedsStop()) std::fprintf(stderr, "%s", r->dump().c_str());
            CHECK(r->one.velocityAction().stopRequested && !r->one.velocityNeedsStop());
            CHECK(record.failure == E::RouteFailure::NONE);
        } else {
            CHECK(n.failure != E::NmtVelocityFailure::NONE && record.failure != E::RouteFailure::NONE);
            if (variant != 3)
                CHECK(r->one.velocityAction().stopRequested || record.stopRequested);
            if (variant == 3) {
                CHECK(!record.stopRequested && record.statusPresent && std::strcmp(record.statusMessage, "NMT_BLOCKED") == 0);
                CHECK(n.failure == E::NmtVelocityFailure::PREOP_TX && !n.after.present);
                CHECK(r->one.velocityNeedsStop() && r->one.velocityAction().uncertain);
                CHECK(record.completedUs < n.deadlineUs);
            }
            if (variant == 4)
                CHECK(n.failure == E::NmtVelocityFailure::STOP_TX && !n.result[0].transmissionPossible);
            if (variant == 5) {
                CHECK(n.failure == E::NmtVelocityFailure::STOP_TX);
                CHECK(n.result[1].completedUs > n.stopEndUs && n.after.present);
            }
            if (variant == 1)
                CHECK(n.failure == E::NmtVelocityFailure::STOP_STATE && !n.stoppedUs && n.after.present);
            if (variant == 2)
                CHECK(n.failure == E::NmtVelocityFailure::PREOP_STATE && !n.preoperationalUs && !n.after.present);
        }
    }
}

void testNmtFixedCutoffs() {
    scenario = "NMT fixed cutoffs";
    for (unsigned atResume = 0; atResume != 2; ++atResume) {
        std::unique_ptr<Rig> r(new Rig);
        releasedModeThree(r->driver.drives[0]);
        uint32_t trial = 0;
        qualified(*r, trial);
        r->driver.nmtEnabled = true;
        r->turns(3);
        VelocitySpec spec; spec.kind = 2; spec.duration = 13000; spec.deadline = 24000;
        std::string line = velocityLine(1, trial, spec); line[0] = 'n';
        CHECK(!r->start(line));
        for (unsigned i = 0; i != 15000 && !r->routeStorage.velocityNmtOffered; ++i)
            r->turn();
        E::NmtVelocityRecord& n = r->routeStorage.velocityNmt;
        CHECK(n.phase == E::NmtVelocityPhase::STOP_READY);
        CHECK(r->firmware.owner().localTxRetired(0));
        E::NmtVelocityRecord unchanged;
        unchanged.trial = 777;
        CHECK(!E::prepareNmtVelocity(unchanged, r->one, r->services, trial, n.resumeUs));
        CHECK(unchanged.trial == 777 && unchanged.phase == E::NmtVelocityPhase::EMPTY);
        const uint64_t due = n.stopDueUs, end = n.deadlineUs;
        r->console.now = atResume ? n.resumeUs : n.stopEndUs;
        const size_t count = r->driver.requests.size();
        E::serviceNmtVelocity(n, r->one, r->firmware.owner(), r->services, r->console.now);
        CHECK(n.phase == E::NmtVelocityPhase::DONE && !n.pending.owner);
        CHECK(n.failure == (atResume ? E::NmtVelocityFailure::WINDOW : E::NmtVelocityFailure::STOP_ADMISSION));
        CHECK(!n.terminal[0] && !n.attempted[1] && !n.terminal[1]);
        CHECK(r->driver.requests.size() == count);
        CHECK(r->one.velocityAction().stopDueUs == due && r->one.velocityAction().deadlineUs == end);
        for (unsigned i = 0; i != 30000 && r->route.active(); ++i)
            r->turn();
        CHECK(!r->route.active() && !r->one.velocityNeedsStop());
        CHECK(r->one.velocityAction().stopRequestedUs >= due &&
              r->one.velocityAction().stopRequestedUs < end);
        for (const M::Frame& f : r->driver.requests)
            CHECK(f.id != 0);
    }
}

void testNmtObservationCutoffs() {
    scenario = "NMT observation cutoffs";
    for (unsigned stage = 0; stage != 2; ++stage) {
        for (unsigned lateSource = 0; lateSource != 2; ++lateSource) {
            std::unique_ptr<Rig> r(new Rig);
            releasedModeThree(r->driver.drives[0]);
            uint32_t trial = 0;
            qualified(*r, trial);
            r->driver.nmtEnabled = true;
            r->driver.nmtLostStopBeat = stage == 0;
            r->driver.nmtLostPreopBeat = stage == 1;
            r->turns(3);
            VelocitySpec spec; spec.kind = 2; spec.duration = 13000; spec.deadline = 24000;
            std::string line = velocityLine(1, trial, spec); line[0] = 'n';
            CHECK(!r->start(line));
            const E::NmtVelocityPhase waiting = stage ? E::NmtVelocityPhase::PREOP_STATE
                                                       : E::NmtVelocityPhase::STOP_STATE;
            for (unsigned i = 0; i != 15000 && r->routeStorage.velocityNmt.phase != waiting; ++i)
                r->turn();
            E::NmtVelocityRecord& n = r->routeStorage.velocityNmt;
            CHECK(n.phase == waiting && n.failure == E::NmtVelocityFailure::NONE);
            const uint64_t end = stage ? n.preopEndUs : n.stopEndUs;
            const uint64_t received = lateSource ? end + 1 : end - 1;
            r->console.now = lateSource ? end + 1 : end;
            M::Frame heartbeat = frame(0x701, 1);
            heartbeat.data[0] = stage ? 0x7f : 4;
            CHECK(r->services.receiveNetwork(heartbeat, n.target, received, r->console.now));
            E::serviceNmtVelocity(n, r->one, r->firmware.owner(), r->services, r->console.now);
            CHECK(n.failure == (stage ? E::NmtVelocityFailure::PREOP_STATE : E::NmtVelocityFailure::STOP_STATE));
            CHECK(!(stage ? n.preoperationalUs : n.stoppedUs));
            // A failed STOP observation still permits its separately preplanned PREOP, once.
            CHECK(stage ? n.phase == E::NmtVelocityPhase::DONE : n.attempted[1]);
            for (unsigned i = 0; i != 30000 && r->route.active(); ++i)
                r->turn();
            CHECK(!r->route.active());
            CHECK(r->one.velocityAction().stopDueUs == n.stopDueUs &&
                  r->one.velocityAction().deadlineUs == n.deadlineUs);
        }
    }
}

void testNmtAndArmingGrammar() {
    scenario = "NMT and optional arming grammar";
    const char* lines[] = {
        "Y1,1,1,0,100,1,1,4096,4096,1,1024,1024,1,262546,12,32,4096,1,0,1024,512,1,0,2000,3000,100",
        "B1,1,1,6,200,200,5000,351,2,2,262546,12,32,4096,1,0,1024,512,1500,1500,500"
    };
    for (const char* text : lines) {
        E::RoutePlan p;
        CHECK(E::parseRouteCommand(text, std::strlen(text), p) && !p.allowChanges);
        for (unsigned flag = 0; flag != 2; ++flag) {
            const std::string line = std::string(text) + "," + std::to_string(flag);
            CHECK(E::parseRouteCommand(line.data(), line.size(), p) && p.allowChanges == bool(flag));
        }
        for (const char* suffix : {",2", ",-1", ",1,0", ","}) {
            const std::string line = std::string(text) + suffix;
            p.trial = 0x12345678;
            CHECK(!E::parseRouteCommand(line.data(), line.size(), p) && p.trial == 0x12345678);
        }
    }
    uint32_t trial = 0;
    VelocitySpec v;
    v.kind = 2; v.duration = 13000; v.deadline = 24000;
    std::string line = velocityLine(1, trial, v); line[0] = 'n';
    E::RoutePlan p;
    CHECK(E::parseRouteCommand(line.data(), line.size(), p));
    CHECK(p.kind == E::RouteKind::VELOCITY_NMT);
    p.allowChanges = true;
    CHECK(!E::routePlanValid(p));
    for (unsigned bad = 0; bad != 6; ++bad) {
        VelocitySpec other = v;
        if (bad == 0) other.rpm = 5;
        if (bad == 1) other.rpm = 31;
        if (bad == 2) other.kind = 1;
        if (bad == 3) other.interval = 3999;
        if (bad == 4) other.probe = 1;
        if (bad == 5) other.reverse = 1;
        line = velocityLine(1, trial, other); line[0] = 'n';
        CHECK(!E::parseRouteCommand(line.data(), line.size(), p));
    }
}
// The firmware allocates RouteWork for a route routeNeedsWork names, not at boot (2026-12-05), so two armings
// find the memory. Without the block each such route is refused "memory" before any frame, the application's
// allocation failure included; no arming, plain move or read needs it.
void testRouteWorkPredicate() {
    scenario = "route work predicate";
    uint32_t trial = 0;
    VelocitySpec nmt;
    nmt.kind = 2; nmt.duration = 13000; nmt.deadline = 24000;
    std::string nmtLine = velocityLine(1, trial, nmt);
    nmtLine[0] = 'n';
    const std::string needs[] = {velocityLine(1, trial), nmtLine, homeLine(1, trial), "i1," + id(trial),
                                 limitsLine(1, trial, 1), subdivisionLine(1, trial, 10000), loopLine(1, trial, 1),
                                 move(1, trial, observed())};
    const E::RouteKind kinds[] = {E::RouteKind::VELOCITY, E::RouteKind::VELOCITY_NMT, E::RouteKind::HOME,
                                  E::RouteKind::LIMITS_SNAPSHOT, E::RouteKind::SETTINGS_2202,
                                  E::RouteKind::SUBDIVISION, E::RouteKind::LOOP, E::RouteKind::MOVE};
    std::unique_ptr<Rig> bare(new Rig(false));
    CHECK(!bare->route.workAttached());
    const size_t before = bare->driver.requests.size();
    for (unsigned i = 0; i != sizeof needs / sizeof needs[0]; ++i) {
        E::RoutePlan p;
        CHECK(E::parseRouteCommand(needs[i].data(), needs[i].size(), p) && p.kind == kinds[i]);
        CHECK(E::routeNeedsWork(p));
        CHECK(refusedAs(bare->start(needs[i]), "memory"));
        bare->turns(2);
        CHECK(bare->driver.requests.size() == before && !bare->route.active() && !bare->route.record());
    }
    CHECK(bare->route.motionAdmissions() == 0);
    // The armings (console and pair), a plain move and a read run without the block.
    const std::string plainMove = move(1, trial);
    const char* const none[] = {"B1,1,1,6,200,200,5000,351,2,2,262546,12,32,4096,1,0,1024,512,1500,1500,500",
                                "e1,1,1,6,200,200,5000,351,2,2,262546,12,32,4096,1,0,1024,512,1500,1500,500",
                                "Y1,1,1,0,100,1,1,4096,4096,1,1024,1024,1,262546,12,32,4096,1,0,1024,512,1,0,2000,3000,100",
                                plainMove.c_str(), "A1,1"};
    for (const char* text : none) {
        E::RoutePlan p;
        CHECK(E::parseRouteCommand(text, std::strlen(text), p) && !E::routeNeedsWork(p));
    }
    // The same read runs on the bare rig, and a route that needs the block is admitted once it is attached.
    uint32_t bareTrial = 100;
    CHECK(bare->run("A1," + id(bareTrial)).failure == E::RouteFailure::NONE);
    bare->release();
    CHECK(bare->route.attachWork(bare->routeWork) && bare->route.workAttached());
    CHECK(!bare->route.attachWork(bare->routeWork)); // One block at a time, until detachWork.
    const uint16_t configured[] = {0, 0, 1, 2, 3, 0, 0, 0, 0}; // As testLimitsSnapshot's drives.
    std::memcpy(bare->driver.drives[0].io, configured, sizeof configured);
    const E::RouteRecord& snapshot = bare->run("i1," + id(bareTrial));
    CHECK(snapshot.failure == E::RouteFailure::NONE && snapshot.limitsChecked);
}
// A heap for one kind of block alone (RouteWork unless named), as main.cpp's heapAllocator. It counts what
// placeRouteWork and releaseRouteWork (or placeSaveWork and releaseSaveWork) ask of it, fills each new block with a
// pattern (a reused heap block, which placement must construct), and poisons each returned block and keeps it
// until the end, so that the next block has another address and a route that still read a returned block would
// read the poison.
struct WorkHeap {
    unsigned allocations = 0, releases = 0;
    bool refuse = false;
    void* live = nullptr;
    std::vector<void*> returned;
    size_t bytes, alignment; // The one block size and alignment this heap expects.
    explicit WorkHeap(size_t size = sizeof(E::RouteWork), size_t align = alignof(E::RouteWork))
        : bytes(size), alignment(align) {}
    WorkHeap(const WorkHeap&) = delete;
    WorkHeap& operator=(const WorkHeap&) = delete;
    ~WorkHeap() {
        for (void* block : returned)
            ::operator delete(block);
        ::operator delete(live);
    }
    E::BenchAllocator allocator() {
        E::BenchAllocator value;
        value.context = this;
        value.allocate = [](void* context, size_t alignment, size_t size) -> void* {
            WorkHeap& h = *static_cast<WorkHeap*>(context);
            CHECK(size == h.bytes && alignment == h.alignment && !h.live);
            if (h.refuse)
                return nullptr;
            ++h.allocations;
            h.live = ::operator new(size);
            std::memset(h.live, 0xa5, size);
            return h.live;
        };
        value.release = [](void* context, void* memory) {
            WorkHeap& h = *static_cast<WorkHeap*>(context);
            CHECK(memory && memory == h.live);
            ++h.releases;
            std::memset(memory, 0x5a, h.bytes);
            h.returned.push_back(memory);
            h.live = nullptr;
        };
        return value;
    }
};
bool sameWindow(const L::ReadWindow& a, const L::ReadWindow& b) {
    return a.earliestUs == b.earliestUs && a.latestUs == b.latestUs && a.skewUs == b.skewUs;
}
bool sameTarget(const L::ReadTarget& a, const L::ReadTarget& b) {
    return M::sameBinding(a.channel.binding, b.channel.binding) && a.nodeGeneration == b.nodeGeneration;
}
bool sameLimits(const L::StopInputAssignment& a, const L::SoftLimitObservation& s, const L::StopInputAssignment& b,
                const L::SoftLimitObservation& t) {
    return sameTarget(a.target, b.target) && sameWindow(a.window, b.window) && a.stopInputs == b.stopInputs &&
           a.emergencyInputs == b.emergencyInputs && a.invertedInputs == b.invertedInputs &&
           a.unknownInputs == b.unknownInputs && a.originInputs == b.originInputs &&
           a.positiveLimits == b.positiveLimits && a.negativeLimits == b.negativeLimits &&
           !std::memcmp(a.rawFunctions, b.rawFunctions, sizeof a.rawFunctions) && sameTarget(s.target, t.target) &&
           sameWindow(s.window, t.window) && s.selector == t.selector && s.minimum == t.minimum &&
           s.maximum == t.maximum;
}
// 2026-12-05 (HM5): RouteWork goes back to the heap once no record holds it and the route sessions are idle, so
// limits snapshots before `o` no longer keep 9,408 bytes from the two console armings after them. The next route
// that needs the block places a new one. Each snapshot stays in BenchRoute for the arming's copyLimits.
void testRouteWorkRelease() {
    scenario = "route work release";
    CHECK(alignof(E::RouteWork) <= alignof(std::max_align_t)); // WorkHeap's operator new suffices.
    WorkHeap heap;
    const E::BenchAllocator allocator = heap.allocator();
    E::BenchAllocator noRelease = allocator;
    noRelease.release = nullptr;
    std::unique_ptr<Rig> r(new Rig(false));
    const uint16_t configured[] = {0, 0, 1, 2, 3, 0, 0, 0, 0}; // As testLimitsSnapshot's drives.
    for (unsigned node = 1; node <= 2; ++node)
        std::memcpy(r->driver.drives[node - 1].io, configured, sizeof configured);
    // main.cpp's pass: the route's turn, then its attempt to give the block back.
    const auto pass = [&r, &allocator]() {
        r->turn();
        return E::releaseRouteWork(r->route, allocator);
    };
    const auto plan = [](const std::string& text) {
        E::RoutePlan value;
        CHECK(E::parseRouteCommand(text.data(), text.size(), value));
        return value;
    };
    CHECK(!E::releaseRouteWork(r->route, allocator) && !heap.releases); // Nothing placed yet.
    uint32_t trial = 0;
    L::StopInputAssignment kept[2];
    L::SoftLimitObservation keptSoft[2];
    for (unsigned node = 1; node <= 2; ++node) {
        const E::RoutePlan snapshot = plan("i" + std::to_string(node) + "," + id(trial));
        CHECK(E::placeRouteWork(r->route, snapshot, allocator) && heap.allocations == node);
        CHECK(r->route.workAttached() && (node == 1 || heap.live != heap.returned.back()));
        CHECK(E::placeRouteWork(r->route, snapshot, allocator) && heap.allocations == node); // Attached: no second.
        CHECK(!r->begin(snapshot));
        while (r->route.active())
            CHECK(!pass()); // Admitted: never given back.
        const E::RouteRecord& record = *r->route.record();
        CHECK(record.failure == E::RouteFailure::NONE && record.limitsChecked && record.terminalCount == 38);
        for (unsigned i = 0; i < 5; ++i)
            CHECK(!pass()); // Terminal, but its record is held.
        CHECK(r->route.workAttached() && heap.releases == node - 1);
        CHECK(r->route.copyLimits(node, kept[node - 1], keptSoft[node - 1]));
        CHECK(r->route.release());
        CHECK(!E::releaseRouteWork(r->route, noRelease) && r->route.workAttached()); // No way back: kept.
        const size_t sent = r->driver.requests.size();
        CHECK(pass() && heap.releases == node && !r->route.workAttached() && !heap.live);
        CHECK(!pass() && heap.releases == node); // Once.
        CHECK(r->driver.requests.size() == sent && r->downloadsFrom(0) == 0); // Giving it back sends nothing.
    }
    // Both snapshots outlive both blocks, unchanged: they are BenchRoute's, not RouteWork's.
    for (unsigned node = 1; node <= 2; ++node) {
        L::StopInputAssignment assignment;
        L::SoftLimitObservation soft;
        CHECK(kept[node - 1].target.nodeGeneration && kept[node - 1].positiveLimits && kept[node - 1].negativeLimits);
        CHECK(r->route.copyLimits(node, assignment, soft) &&
              sameLimits(assignment, soft, kept[node - 1], keptSoft[node - 1]));
    }
    // A route that needs no block places none.
    const E::RoutePlan read = plan("A1," + id(trial));
    CHECK(E::placeRouteWork(r->route, read, allocator) && heap.allocations == 2 && !r->route.workAttached());
    CHECK(!r->begin(read));
    while (r->route.active())
        CHECK(!pass());
    r->release();
    // A begin refused after placement (a used trial number) holds no record: the next pass gives the block back,
    // where before 2026-12-05 it stayed until the next boot.
    const E::RoutePlan used = plan("i1,1");
    CHECK(E::placeRouteWork(r->route, used, allocator) && heap.allocations == 3);
    CHECK(refusedAs(r->begin(used), "trial") && !r->route.record());
    CHECK(pass() && heap.releases == 3 && !r->route.workAttached());
    // A refused allocation leaves nothing placed, and the route is refused "memory" before any frame.
    heap.refuse = true;
    const E::RoutePlan later = plan("i1," + id(trial));
    size_t sent = r->driver.requests.size();
    CHECK(!E::placeRouteWork(r->route, later, allocator) && !r->route.workAttached() && !heap.live);
    CHECK(refusedAs(r->begin(later), "memory"));
    r->turns(2);
    CHECK(r->driver.requests.size() == sent && heap.allocations == 3);
    heap.refuse = false;
    // A busy route session keeps the block although no record is held: a session borrows a travel case's axis and
    // witness in it until its move or velocity ends. Here node 1's session carries an upload admitted directly,
    // as the console's own work would be, and its result is still unread.
    const uint32_t operation = r->one.beginOperation(r->console.now + 1000000, r->console.now);
    CHECK(operation);
    C::SdoTransfer t;
    t.channel = *r->services.channel(0);
    t.operation = operation;
    t.request = t.step = 1;
    t.index = 0x1000;
    t.size = 4;
    t.readEffect = C::SdoReadEffect::ACCEPTED_UNQUALIFIED;
    t.deadlineUs = r->console.now + 1000000;
    t.responseTimeoutUs = 250000;
    CHECK(r->one.admitPrepared(t, r->console.now) == O::BusAdmission::ACCEPTED);
    CHECK(E::placeRouteWork(r->route, later, allocator) && heap.allocations == 4);
    for (unsigned i = 0; i < 10; ++i)
        CHECK(!pass());
    CHECK(r->one.busy() && r->route.workAttached() && heap.releases == 3);
    C::SdoCompletion done;
    CHECK(r->one.settle(done) && done.outcome == C::SdoOutcome::SUCCESS && !r->one.busy());
    CHECK(pass() && heap.releases == 4 && !r->route.workAttached());
    // The next route that needs the block places a new one and runs on it.
    sent = r->driver.requests.size();
    CHECK(E::placeRouteWork(r->route, later, allocator) && heap.allocations == 5);
    CHECK(!r->begin(later));
    while (r->route.active())
        CHECK(!pass());
    CHECK(r->route.record()->failure == E::RouteFailure::NONE && r->route.record()->limitsChecked);
    CHECK(r->driver.requests.size() - sent == 38 && r->downloadsFrom(0) == 0);
    r->release();
    CHECK(pass() && heap.releases == 5 && !heap.live);
}

// 2026-12-11: SaveWork goes back to the heap as RouteWork does, once no record holds it and the route sessions are
// idle. Until then the first save, restore or compare placed it for the rest of the boot, and on the S2 a restore
// and a save after `u` left the heap too split for `o` (HEAP free=44244 largest=26624, CONSOLE refused
// reason=memory). Each node's backup record and restore flag are BenchRoute's, so the compare and F-M6's refusal
// still see them on a later block.
void testSaveWorkRelease() {
    scenario = "save work release";
    CHECK(alignof(E::SaveWork) <= alignof(std::max_align_t)); // WorkHeap's operator new suffices.
    WorkHeap heap(sizeof(E::SaveWork), alignof(E::SaveWork));
    const E::BenchAllocator allocator = heap.allocator();
    E::BenchAllocator noRelease = allocator;
    noRelease.release = nullptr;
    std::unique_ptr<Rig> r(new Rig); // RouteWork attached, as the firmware places it for these routes.
    r->route.setCaps(E::RouteCaps());
    Drive& d = r->driver.drives[0];
    d.monitor = 0x0011; // Released, the restore's prerequisite (F-H1).
    // main.cpp's pass: the route's turn, then its attempt to give the block back.
    const auto pass = [&r, &allocator]() {
        r->turn();
        return E::releaseSaveWork(r->route, allocator);
    };
    const auto plan = [](const std::string& text) {
        E::RoutePlan value;
        CHECK(E::parseRouteCommand(text.data(), text.size(), value));
        return value;
    };
    // Only SAVE, RESTORE and BACKUP_COMPARE need the block; a read and a limits snapshot place none.
    for (const char* text : {"s1,1,1", "f1,1,1", "f1,1,1,1", "c1,1"})
        CHECK(E::routeNeedsSaveWork(plan(text)));
    for (const char* text : {"A1,1", "i1,1"}) {
        CHECK(!E::routeNeedsSaveWork(plan(text)));
        CHECK(E::placeSaveWork(r->route, plan(text), allocator) && !heap.allocations && !r->route.saveWorkAttached());
    }
    CHECK(!E::releaseSaveWork(r->route, allocator) && !heap.releases); // Nothing placed yet.
    size_t sent = r->driver.requests.size();
    CHECK(refusedAs(r->start("f1,1,1"), "memory") && r->driver.requests.size() == sent); // No block: nothing sent.
    // The restore: one block, kept while the route runs and while its record is held, then given back once.
    const E::RoutePlan restore = plan("f1,2,1");
    CHECK(E::placeSaveWork(r->route, restore, allocator) && heap.allocations == 1 && r->route.saveWorkAttached());
    CHECK(E::placeSaveWork(r->route, restore, allocator) && heap.allocations == 1); // Attached: no second.
    CHECK(!r->begin(restore));
    while (r->route.active())
        CHECK(!pass()); // Admitted: never given back.
    const E::RouteRecord& restored = *r->route.record();
    CHECK(restored.failure == E::RouteFailure::NONE && restored.savePrepared && restored.backupRecord == 2 &&
          r->downloadsFrom(sent) == 1);
    for (unsigned i = 0; i < 5; ++i)
        CHECK(!pass()); // Terminal, but its record is held.
    CHECK(r->route.release());
    CHECK(!E::releaseSaveWork(r->route, noRelease) && r->route.saveWorkAttached()); // No way back: kept.
    sent = r->driver.requests.size();
    CHECK(pass() && heap.releases == 1 && !r->route.saveWorkAttached() && !heap.live);
    CHECK(!pass() && heap.releases == 1); // Once.
    CHECK(r->driver.requests.size() == sent); // Giving it back sends nothing.
    // The backup record and the restore flag outlive the block: they are BenchRoute's.
    CHECK(r->route.backup(1)->recordId == 2 && r->route.backup(1)->fieldCount == 20 && r->route.restoreEffects(1) &&
          !r->route.backup(2)->recordId && !r->route.restoreEffects(2));
    // F-M6 on a new block: a restore without the replace flag is refused before any read; no record, so the
    // block goes back at the next pass.
    const E::RoutePlan again = plan("f1,3,1");
    CHECK(E::placeSaveWork(r->route, again, allocator) && heap.allocations == 2 && heap.live != heap.returned.back());
    CHECK(refusedAs(r->begin(again), "backup") && !r->route.record() && r->driver.requests.size() == sent);
    CHECK(pass() && heap.releases == 2 && !r->route.saveWorkAttached());
    // The compare, on a third block, compares the backup the first block's route recorded; 6083 changed since.
    d.rampUp = 250;
    const E::RoutePlan compare = plan("c1,4");
    CHECK(E::placeSaveWork(r->route, compare, allocator) && heap.allocations == 3);
    CHECK(!r->begin(compare));
    while (r->route.active())
        CHECK(!pass());
    const E::RouteRecord& compared = *r->route.record();
    CHECK(compared.failure == E::RouteFailure::NONE && compared.compared && compared.compareBackupRecord == 2 &&
          r->downloadsFrom(sent) == 0 && r->driver.requests.size() == sent + 20);
    CHECK(has(r->dump(), "TRIAL_COMPARE record=2 after=4 compared=1 fields=20 unchanged=19 reapply=1 changed=0 "));
    r->release();
    CHECK(pass() && heap.releases == 3 && !heap.live);
    // A save, as on the bench after the restore: its own block, given back the same way; nothing stays placed.
    sent = r->driver.requests.size();
    const E::RoutePlan save = plan("s1,5,1");
    CHECK(E::placeSaveWork(r->route, save, allocator) && heap.allocations == 4);
    CHECK(!r->begin(save));
    while (r->route.active())
        CHECK(!pass());
    CHECK(r->route.record()->failure == E::RouteFailure::NONE && r->route.record()->saveAttempts == 1 &&
          r->downloadsFrom(sent) == 1);
    r->release();
    CHECK(pass() && heap.releases == 4 && !heap.live && !r->route.saveWorkAttached());
    CHECK(r->route.backup(1)->recordId == 2 && r->route.restoreEffects(1)); // The save leaves the backup as it was.
    // A refused allocation leaves nothing placed, and the route is refused "memory" before any frame.
    heap.refuse = true;
    sent = r->driver.requests.size();
    CHECK(!E::placeSaveWork(r->route, plan("s1,6,1"), allocator) && !r->route.saveWorkAttached() && !heap.live);
    CHECK(refusedAs(r->start("s1,6,1"), "memory"));
    r->turns(2);
    CHECK(r->driver.requests.size() == sent && heap.allocations == 4);
}

// A retained terminal and all its raw rows remain independently printable while a newly bound
// wire address uses the same executor/arena and trial number. A refused allocation changes nothing.
void testRuntimeNodeTrials() {
    scenario = "runtime-node-records";
    std::unique_ptr<Rig> r(new Rig);
    auto update = *r->firmware.nodes().entry(1);
    update.nodeId = 37;
    CHECK(r->firmware.nodes().rebind(1, update, r->console.now));
    r->driver.drives[1].node = 37;
    const auto& first = r->run("A1,70");
    CHECK(first.terminal && !r->route.rowIdle(0) && r->route.rowIdle(1));
    E::BenchTrialArchive archived;
    E::BenchAllocator alloc;
    const std::string legacy = r->dump();
    CHECK(!r->route.sealExport(37, 70, alloc) && !r->route.sealExport(1, 71, alloc));
    r->heartbeat(1);
    const std::string expected = r->dump();
    CHECK(legacy != expected && first.tailCount > 0 && !first.tailOverflow);
    CHECK(r->route.sealExport(1, 70, alloc));
    CHECK(!r->route.exportStorageBytes(1));
    // One line per turn, as on the S2. Heartbeats saturate the underlying tail while the
    // header and END of this first addressed dump must still describe the identical prefix.
    const uint64_t beforePrint = r->services.node(0)->heartbeat.processedUs;
    std::string live;
    char line[256];
    bool end = false;
    for (unsigned cursor = 0; r->route.formatLine(cursor, line, sizeof line, &end); ++cursor) {
        live += line;
        r->heartbeat(1);
        if (end) break;
    }
    CHECK(end && live == expected && first.tailCount == E::ROUTE_TAIL && first.tailOverflow);
    CHECK(r->services.node(0)->heartbeat.processedUs > beforePrint);
    CHECK(r->route.sealExport(1, 70, alloc) && r->dump() == expected);
    alloc.release = [](void*, void* p) { std::free(p); };
    alloc.allocate = [](void*, size_t, size_t) -> void* { return nullptr; };
    CHECK(!r->route.archive(archived, alloc) && !archived.memory && r->route.record());
    alloc.allocate = [](void*, size_t, size_t bytes) { return std::malloc(bytes); };
    CHECK(r->route.archive(archived, alloc) && !r->route.record());
    CHECK(archived.rows.node == 1 && archived.rows.trial == 70 && archived.bytes < sizeof(E::RouteRecord));
    E::RoutePlan next;
    CHECK(E::parseRouteCommand("A37,70",6,next));
    CHECK(!r->route.begin(next, r->console.now));
    const size_t previous = r->driver.requests.size();
    std::string copy;
    end = false;
    for (unsigned cursor = 0; archived.formatLine(cursor, line, sizeof line, &end); ++cursor) {
        copy += line;
        r->turn();
        if (end) break;
    }
    CHECK(end && copy == expected);
    while (r->route.active()) r->turn();
    CHECK(r->route.record()->plan.node == 37 && r->route.record()->terminalCount);
    const auto newTail = r->route.record()->tailCount;
    r->heartbeat(37);
    CHECK(r->route.record()->tailCount > newTail);
    for (size_t i = previous; i < r->driver.requests.size(); ++i) CHECK(r->driver.requests[i].id == 0x625);
    archived.release(alloc);
    CHECK(!archived.memory && r->route.record()->plan.node == 37 && r->route.release());
    char action = 0;
    unsigned node = 0;
    uint32_t trial = 0;
    CHECK(E::parseTrialControl("!d37,70",7,action,node,trial) && action == 'd' && node == 37 && trial == 70);
    CHECK(!E::parseTrialControl("!r37,4294967296",15,action,node,trial) && action == 'd' && trial == 70);
}
int main(int argc, char** argv) {
    // --transcript-all adds the mode3, velocity and home records, which scripts/s2_evidence.py reads
    // only once its grammar names them.
    if (argc == 3 && (std::strcmp(argv[1], "--transcript") == 0 || std::strcmp(argv[1], "--transcript-all") == 0)) {
        writeTranscript(argv[2], std::strcmp(argv[1], "--transcript-all") == 0);
        return 0;
    }
    testTravelRoutes();
    testNmtObservationCutoffs();
    testNmtFixedCutoffs();
    testNmtAndArmingGrammar();
    testRouteWorkPredicate();
    testRouteWorkRelease();
    testSaveWorkRelease();
    testVelocityNmt();
    testParse();
    testPassiveAndRefusals();
    testRuntimeNodeTrials();
    testActionsReads();
    testIoAndTuningReads();
    testSnapshotGrants();
    testSnapshotIdentity();
    testLimitsSnapshot();
    testInputTrial();
    testHistoryReads();
    testModeEnableStop();
    testPosition();
    testPrerequisitesAndLostReplies();
    testEnableWithdrawals();
    testStopPolicy();
    testQuickStopReissue();
    testForcedTriggerTimeout();
    testMotionBudget();
    testReadAbort();
    testParseRearmMove();
    testPositionPrefixFailures();
    testPositionLateAndMismatchedReplies();
    testPositionRebootCutoffEmcy();
    testPositionNoClaims();
    testRearm();
    testMove();
    testMoveRefusals();
    testMoveFailures();
    testMoveInterruptions();
    testLostEvidence();
    testPlannedStopFits();
    testPredecessorAtAdmission();
    testPlanValidation();
    testIntegrity();
    testMoveStopRefused();
    testMoveEarlyWithdrawals();
    testMoveEmcyBeforeTrigger();
    testMoveLateTriggerAndBoot();
    testFencedNodeIsolation();
    testRearmAfterRefusedStop();
    testMovePreflightAtHandover();
    testParseNewRoutes();
    testReleasedQuick();
    testWord67();
    testRearmPredecessors();
    testRelative();
    testMoveRelative();
    testParseSettings();
    testSettings2202();
    testIoDi3();
    testHoldBack();
    testMoveObserver();
    testCounterZero();
    testClearAlarm();
    testPacket8Plan();
    testParseVelocityHome();
    testModeThree();
    testVelocity();
    testVelocityRefusals();
    testVelocityFixtureLimits();
    testVelocityLatchedStart();
    testVelocityFailures();
    testVelocityFallbackStop();
    testVelocityEnableWindow();
    testVelocityJointRunningStopBound();
    testVelocityStopInterval();
    testAcknowledgeStandstill();
    testHome();
    testVelocityHomePlan();
    testParseVelocityTarget();
    testVelocityTarget();
    testVelocityTargetFailures();
    testVelocityTargetRefusals();
    testReleasedModeOneChain();
    testReleasedLatchedEnable();
    testReleasedModeOneRefusals();
    testParseRangeProbe();
    testEnableFaultGuardRoutes();
    testVelocityRangeProbe();
    testParseReverse();
    testVelocityReverse();
    testParseSubdivision();
    testSubdivision();
    testSubdivisionFailures();
    testParseControlword();
    testControlword();
    testControlwordRefusals();
    testControlwordSwitchedOn();
    testControlwordMarks();
    testParseLoop();
    testLoop();
    testLoopFailures();
    testSave();
    testRestore();
    testRelease();
    testCloseRefusals();
    testBorrowedRecordArena();
    testCloseKeepsHistory();
    testCloseKeepsStopEvidence();
    testCloseKeepsFaultFence();
    testCloseConfigurationOwed();
    testCloseThenCommission();
    testHomeAfterReads();
    testBootUpRefusals();
    replayRouteBootR2c();
    replayRouteBootR4b();
    std::printf("bench_route: %u checks\n", checks);
    return 0;
}
