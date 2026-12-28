// SPDX-License-Identifier: MIT
// The soak through the real firmware assembly, owner, SDO engine and typed reads, against a
// synthetic driver and two synthetic drives. Times, values and faults are test inputs, with no
// physical claim. The driver refuses anything but an upload of an accepted object, so every
// scenario here also checks that the soak sends nothing else.
#include "Soak.h"
#include "BenchHeap.h"
#include "SupervisedTransfer.h"
#include <MotorControlCAN/profiles/lichuan_c/Pdo.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
namespace L = M::LICHUAN_C;
namespace E = MotorControlCANExample;
namespace O = MotorControlCANOwner;
namespace {
unsigned checks = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(c)) {                                                                                \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            std::abort();                                                                          \
        }                                                                                          \
    } while (false)

// DEC-1 accepted list, written here independently of the implementation.
bool accepted(uint16_t index, uint8_t subindex) {
    switch (index) {
    case 0x1000: case 0x1009: case 0x100a: case 0x2000: case 0x2001: case 0x2100: case 0x2101:
    case 0x2102: case 0x6041: case 0x6061: case 0x6064: case 0x606c:
        return subindex == 0;
    case 0x1018:
        return subindex <= 3;
    default:
        return false;
    }
}
unsigned widthOf(uint16_t index, uint8_t subindex) {
    switch (index) {
    case 0x1009: case 0x100a: case 0x6061:
        return 1;
    case 0x1018:
        return subindex ? 4 : 1;
    case 0x2000: case 0x2001: case 0x2100: case 0x2101: case 0x2102: case 0x6041:
        return 2;
    default:
        return 4;
    }
}
M::Frame frame(uint32_t id, uint8_t count) {
    M::Frame value;
    value.id = id;
    value.dlc = value.payloadLength = count;
    return value;
}
struct Console {
    uint64_t now = 1000000;
    bool blocked = false;
    std::string output;
    static bool clock(void* context, uint64_t& out) {
        out = static_cast<Console*>(context)->now;
        return true;
    }
    static bool write(void* context, uint8_t byte) {
        Console& c = *static_cast<Console*>(context);
        if (c.blocked)
            return false;
        c.output.push_back(char(byte));
        return true;
    }
    static bool read(void*, uint8_t&) { return false; }
    E::ProbeCallbacks callbacks() {
        E::ProbeCallbacks value;
        value.context = this;
        value.nowUs = clock;
        value.readByte = read;
        value.writeByte = write;
        return value;
    }
};
struct Sent {
    unsigned node;
    uint16_t index;
    uint8_t subindex;
};
// Two synthetic drives behind a one-frame controller, as the real shim presents them.
struct Driver {
    Console* console = nullptr;
    E::TwaiEvents pending;
    O::ReceivedFrame incoming[16];
    std::vector<Sent> sent;
    std::vector<M::Frame> requests;
    uint32_t values[2][4] = {{0x8037, 0, 0x0100, 0}, {0x8037, 0, 0x0100, 0}};
    unsigned head = 0, count = 0;
    uint32_t epoch = 0, serial = 0;
    bool live = false, active = false;
    bool silent[2] = {false, false};
    uint32_t replyDelayUs = 0; // Extra device reply latency, independent of controller TX-done.
    uint16_t silentIndex = 0; // No reply to this object only, on either node.
    uint16_t abortIndex = 0;
    bool reportLate = false;
    bool reportHeld = false;
    M::Frame current;
    static bool start(void* context, const E::TwaiConfig&, uint32_t epoch) {
        Driver& d = *static_cast<Driver*>(context);
        d.epoch = epoch;
        d.live = true;
        return true;
    }
    static bool stop(void* context) {
        static_cast<Driver*>(context)->live = false;
        return true;
    }
    static E::TwaiSubmit submit(void* context, const M::Frame& value, uint32_t serial) {
        Driver& d = *static_cast<Driver*>(context);
        CHECK(d.live && !d.active);
        if (d.count)
            return E::TwaiSubmit::DEFERRED;
        // No NMT, PDO or other identifier; 0x603 only where the absent node 3 has its own channel.
        CHECK(value.id == 0x601 || value.id == 0x602 || (value.id == 0x603 && C::SdoClient::CHANNELS > 2));
        CHECK(value.dlc == 8);
        if (value.data[0] != 0x80) { // A client abort is local cleanup; nothing else but uploads.
            CHECK(value.data[0] == 0x40);
            const uint16_t index = uint16_t(value.data[1]) | uint16_t(value.data[2]) << 8;
            CHECK(accepted(index, value.data[3]));
            d.sent.push_back(Sent{unsigned(value.id - 0x600), index, value.data[3]});
        }
        d.requests.push_back(value);
        d.current = value;
        d.active = true;
        d.serial = serial;
        return E::TwaiSubmit::SENT;
    }
    static E::TwaiEvents events(void* context) {
        Driver& d = *static_cast<Driver*>(context);
        E::TwaiEvents copy = d.pending;
        copy.rxPending = d.count != 0;
        d.pending = E::TwaiEvents();
        return copy;
    }
    static bool receive(void* context, O::ReceivedFrame& output, uint64_t cutoffUs) {
        Driver& d = *static_cast<Driver*>(context);
        const auto& next = d.incoming[d.head];
        if (!d.count || (next.receivedTimeKnown ? next.receivedUs : next.receivedLatestUs) > cutoffUs)
            return false;
        output = d.incoming[d.head];
        d.head = (d.head + 1) % 16;
        --d.count;
        return true;
    }
    E::TwaiDriver callbacks() {
        E::TwaiDriver value;
        value.context = this;
        value.start = start;
        value.stop = stop;
        value.submit = submit;
        value.events = events;
        value.receive = receive;
        return value;
    }
    O::ReceivedFrame& push(const M::Frame& value, uint32_t delayUs = 0) {
        CHECK(count < 16);
        O::ReceivedFrame& next = incoming[(head + count++) % 16];
        next = O::ReceivedFrame();
        next.frame = value;
        next.controllerEpoch = epoch;
        next.receiveBoundsKnown = true;
        next.receivedEarliestUs = console->now - 400 + delayUs;
        next.receivedLatestUs = console->now - 100 + delayUs;
        return next;
    }
    void pushExact(const M::Frame& value) {
        auto& next = push(value);
        next.receiveBoundsKnown = false;
        next.receivedTimeKnown = true;
        next.receivedUs = console->now;
    }
    uint32_t raw(unsigned node, uint16_t index, uint8_t subindex) const {
        const uint32_t* v = values[node - 1];
        switch (index) {
        case 0x6041: return v[0];
        case 0x6061: return v[1];
        case 0x2100: return v[2];
        case 0x2101: return v[3];
        case 0x1000: return 0x00040192;
        case 0x1009: return 0x0c;
        case 0x100a: return 0x20;
        case 0x1018: return subindex == 0 ? 5 : subindex == 1 ? 0x1000 : subindex == 2 ? 1 : 0;
        case 0x2000: return 0x0400;
        case 0x2001: return 0x0200;
        default: return 0;
        }
    }
    // One completed exchange: the final TX report, then the reply one service turn later at most.
    void deliver() {
        if (reportHeld) {
            pending.txDone = true;
            pending.transmitted = true;
            pending.serial = serial;
            reportHeld = false;
            active = false;
        }
        if (!active)
            return;
        if (reportLate) {
            reportHeld = true;
        } else {
            pending.txDone = true;
            pending.transmitted = true;
            pending.serial = serial;
            active = false;
        }
        const M::Frame request = current;
        if (request.data[0] == 0x80)
            return;
        const unsigned node = unsigned(request.id - 0x600);
        if (node == 3)
            return; // The absent node: nodes 1 and 2 ACK its frame, nothing answers.
        if (silent[node - 1])
            return;
        const uint16_t index = uint16_t(request.data[1]) | uint16_t(request.data[2]) << 8;
        if (index == silentIndex)
            return;
        M::Frame reply = frame(0x580 + node, 8);
        std::memcpy(reply.data + 1, request.data + 1, 3);
        if (index == abortIndex) {
            reply.data[0] = 0x80;
            reply.data[4] = 0x00;
            reply.data[5] = 0x00;
            reply.data[6] = 0x02;
            reply.data[7] = 0x06; // 06020000, object does not exist.
        } else {
            const unsigned width = widthOf(index, request.data[3]);
            const uint32_t value = raw(node, index, request.data[3]);
            reply.data[0] = uint8_t(0x43u | (4u - width) << 2);
            for (unsigned i = 0; i < width; ++i)
                reply.data[4 + i] = uint8_t(value >> (8 * i));
        }
        push(reply, replyDelayUs);
    }
};
struct Rig {
    C::SdoClient services;
    Console console;
    Driver driver;
    E::SoakTwaiTap tap;
    E::AcquisitionRecord acquisitionStorage;
    E::FirmwareProbe firmware;
    E::Soak soak;
    unsigned samples = 0;
    static void sample(void* context, E::SoakResources& output) {
        ++static_cast<Rig*>(context)->samples;
        output.stackFree = 4321;
        output.heapFree = 70000;
        output.heapMinimum = 65000;
    }
    E::SoakCallbacks soakCallbacks() {
        E::SoakCallbacks value;
        value.context = this;
        value.sample = sample;
        return value;
    }
    Rig()
        : tap(driver.callbacks()), firmware(services, tap.driver(), console.callbacks(), &acquisitionStorage),
          soak(firmware, services, tap, soakCallbacks(), "0123456789012345678901234567890123456789") {
        driver.console = &console;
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
            CHECK(services.configure(uint8_t(node - 1), channel, false, true));
            C::NetworkRoute route;
            route.binding = channel.binding;
            route.generation = 1;
            route.heartbeatId = 0x700 + node;
            route.emcyId = 0x80 + node;
            CHECK(services.configureNetwork(uint8_t(node - 1), route, C::NetworkObserver(), console.now));
        }
    }
    void turns(unsigned count, bool holdOutput = false) {
        for (unsigned i = 0; i < count; ++i) {
            console.now += 1000;
            driver.deliver();
            firmware.service();
            soak.service(console.now, holdOutput);
            firmware.dispatchAdmitted(); // main.cpp's end of pass.
        }
    }
    unsigned count(const char* text) const {
        unsigned found = 0;
        for (size_t at = console.output.find(text); at != std::string::npos;
             at = console.output.find(text, at + 1))
            ++found;
        return found;
    }
    bool has(const std::string& text) const { return console.output.find(text) != std::string::npos; }
    // Every SOAK record carries its line number; a gap means lost output.
    void linesContiguous() const {
        long expected = -1;
        size_t begin = 0;
        while (begin < console.output.size()) {
            const size_t end = console.output.find('\n', begin);
            if (end == std::string::npos)
                break; // The console is still sending this one.
            const std::string line = console.output.substr(begin, end - begin);
            CHECK(line.size() < 416);
            CHECK(line.rfind("OUTPUT_FORMAT_ERROR", 0) != 0);
            begin = end + 1;
            const size_t mark = line.find(" n=");
            CHECK(line.rfind("SOAK_", 0) == 0 && mark != std::string::npos);
            const long number = std::strtol(line.c_str() + mark + 3, nullptr, 10);
            if (expected >= 0)
                CHECK(number == expected);
            expected = number + 1;
        }
    }
};
E::SoakPlan plan(uint32_t trial = 1, uint32_t duration = 3600, uint32_t interval = 20, bool monitors = false,
                 bool identity = false) {
    E::SoakPlan value;
    value.trial = trial;
    value.durationS = duration;
    value.intervalMs = interval;
    value.summaryS = 3600;
    value.monitors = monitors;
    value.identity = identity;
    return value;
}
void testParse() {
    E::SoakPlan out;
    const char good[] = "7,120,250,60,3";
    CHECK(E::parseSoakCommand(good, sizeof good - 1, out));
    CHECK(out.trial == 7 && out.durationS == 120 && out.intervalMs == 250 && out.summaryS == 60);
    CHECK(out.monitors && out.identity);
    E::SoakPlan untouched;
    const char* const bad[] = {"", "7", "7,120,250,60", "0,120,250,60,0", "7,0,250,60,0",
                               "7,172801,250,60,0", "7,120,19,60,0", "7,120,60001,60,0",
                               "7,120,250,0,0", "7,120,250,3601,0", "7,120,250,60,8",
                               "7,120,250,60,0,1", "7,120,250,60,x", "-7,120,250,60,0",
                               "99999999999,120,250,60,0", "7, 120,250,60,0"};
    for (const char* text : bad) {
        CHECK(!E::parseSoakCommand(text, std::strlen(text), untouched));
        CHECK(untouched.trial == 0);
    }
    CHECK(!E::parseSoakCommand(nullptr, 3, untouched));
}
void testPassiveAndAlternating() {
    std::unique_ptr<Rig> rig(new Rig);
    rig->turns(200);
    CHECK(rig->driver.sent.empty() && rig->console.output.empty()); // Nothing before the command.
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    CHECK(rig->driver.sent.empty()); // Admission itself sends nothing.
    CHECK(rig->soak.begin(plan(2), rig->console.now) == E::SoakAdmission::BUSY);
    rig->turns(1000);
    const std::vector<Sent>& sent = rig->driver.sent;
    CHECK(sent.size() >= 16);
    // Only 6041, 6061, 6064, 606C here: 1001, 603F and 1003 are never reached by a poll.
    const uint16_t order[4] = {0x6041, 0x6061, 0x6064, 0x606c};
    for (size_t i = 0; i < sent.size(); ++i) {
        CHECK(sent[i].index == order[i % 4]);
        CHECK(sent[i].node == 1 + (i / 4) % 2); // One whole operation per node, alternating.
    }
    CHECK(rig->has("SOAK_BEGIN"));
    CHECK(rig->has("trial=1 dur=3600 interval=20 summary=3600 monitors=0 identity=0"));
    CHECK(rig->has("sig=6041 from=0 to=8037 first=1"));
    CHECK(rig->has("sig=health"));
    const E::SoakNodeStats& one = rig->soak.nodeStats(1);
    CHECK(one.operationsOk >= 2 && one.operationsOk == one.operations - (one.operations - one.operationsOk));
    CHECK(one.stepsOk == one.steps && one.latencyCount == one.steps && one.latencyMaxUs >= one.latencyMinUs);
    CHECK(!one.stopped && !rig->soak.nodeStats(2).stopped);
    rig->linesContiguous();
}
// The reply overtakes the final TX report by one turn: the route stays open, the next request
// waits for retirement, and the ordering is counted.
void testReplyBeforeTxReport() {
    std::unique_ptr<Rig> rig(new Rig);
    rig->driver.reportLate = true;
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(1000);
    const E::SoakNodeStats& one = rig->soak.nodeStats(1);
    CHECK(one.stepsOk == one.steps && one.steps >= 8);
    CHECK(one.earlyReplies == one.stepsOk);
    CHECK(one.retireMaxUs >= 1000);
    CHECK(!one.stopped && !rig->services.unresolved(0));
    rig->linesContiguous();
}
void testIdentityAndMonitorsPlan() {
    std::unique_ptr<Rig> rig(new Rig);
    rig->driver.values[0][3] = 0x11;
    CHECK(rig->soak.begin(plan(1, 3600, 20, true, true), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(2000);
    bool sawIdentity[2] = {}, sawMonitors = false;
    unsigned identities[2] = {};
    for (const Sent& item : rig->driver.sent) {
        if (item.index == 0x1000) {
            sawIdentity[item.node - 1] = true;
            ++identities[item.node - 1];
        }
        sawMonitors |= item.index == 0x2102;
    }
    CHECK(sawIdentity[0] && sawIdentity[1] && sawMonitors);
    CHECK(identities[0] == 1 && identities[1] == 1); // Once per soak, not a poll.
    CHECK(rig->has("sig=1009 from=0 to=c first=1"));
    CHECK(rig->has("sig=100a from=0 to=20 first=1"));
    CHECK(rig->has("sig=1000 from=0 to=40192 first=1"));
    CHECK(rig->has("sig=2100 from=0 to=100 first=1"));
    CHECK(rig->has("sig=2101 from=0 to=11 first=1"));
    CHECK(rig->soak.nodeStats(1).stepsOk == rig->soak.nodeStats(1).steps);
    rig->linesContiguous();
}
void testValueChange() {
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(500);
    CHECK(!rig->has("SOAK_ANOM"));
    rig->driver.values[1][0] = 0x8237;
    rig->turns(2000);
    CHECK(rig->has("node=2 sig=6041 from=8037 to=8237 first=0"));
    CHECK(rig->has("kind=value node=2 dump=1"));
    CHECK(rig->has("SOAK_T "));
    CHECK(rig->has("abandoned=0"));
    CHECK(rig->count("sig=6041") == 3); // Two first observations and one change.
    rig->linesContiguous();
}
void testLocalRefusal() {
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    // Let the scheduler reserve node 1 before the owner sees Stopped.
    for (unsigned i = 0; i < 100 && !rig->soak.nodeStats(1).operations; ++i)
        rig->turns(1);
    CHECK(rig->soak.nodeStats(1).operations == 1 && rig->driver.sent.empty());
    M::Frame stopped = frame(0x701, 1);
    stopped.data[0] = 4;
    rig->driver.push(stopped, 500);
    rig->turns(500);
    CHECK(rig->soak.nodeStats(1).operationsFailed && !rig->soak.nodeStats(1).steps);
    CHECK(rig->has(" local=1 ") && rig->has(" admission=INVALID step=1\n"));
    rig->linesContiguous();
}

void testAbortRetainedNotRetried() {
    std::unique_ptr<Rig> rig(new Rig);
    rig->driver.abortIndex = 0x2102;
    CHECK(rig->soak.begin(plan(1, 3600, 20, true, false), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(5000);
    CHECK(rig->has("local=0 step=3 object=2102:00 outcome=1 "));
    CHECK(rig->has("abort=06020000"));
    const E::SoakNodeStats& one = rig->soak.nodeStats(1);
    CHECK(one.outcomes[1] >= 1);
    CHECK(one.abortCodes == 1 && one.abortCode[0] == 0x06020000 && one.abortCount[0] == one.outcomes[1]);
    // A clean exchange's abort leaves the route open, and each repeat is a new scheduled operation.
    CHECK(!one.stopped);
    CHECK(one.operationsOk >= 1 && one.operationsFailed >= 1);
    unsigned aborted = 0;
    for (const Sent& item : rig->driver.sent)
        aborted += item.index == 0x2102 && item.node == 1;
    CHECK(aborted == one.outcomes[1]); // One frame per failed operation: nothing resent.
    rig->linesContiguous();
}
void testTimeoutStopsOnlyThatNode() {
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(300);
    rig->driver.silent[1] = true;
    const size_t before = rig->driver.sent.size();
    rig->turns(2000);
    CHECK(rig->has("SOAK_NODE_STOP"));
    CHECK(rig->has("node=2 reason=unresolved"));
    CHECK(rig->has("outcome=3 "));
    CHECK(rig->has("node=2 sig=unresolved from=0 to=1 first=0"));
    CHECK(rig->soak.nodeStats(2).stopped && !rig->soak.nodeStats(1).stopped);
    size_t lastNode2 = 0, node1After = 0;
    for (size_t i = before; i < rig->driver.sent.size(); ++i)
        if (rig->driver.sent[i].node == 2)
            lastNode2 = i;
    for (size_t i = lastNode2 + 1; i < rig->driver.sent.size(); ++i) {
        CHECK(rig->driver.sent[i].node == 1); // Node 2 is never touched again.
        ++node1After;
    }
    CHECK(node1After >= 8);
    CHECK(rig->services.unresolved(1)); // Nothing reopened it.
    CHECK(rig->firmware.owner().stats().recoveries == 0);
    rig->linesContiguous();
}
// Prompt 55: the S line's optional tail and its range checks.
void testRepairParse() {
    E::SoakPlan out;
    const char tail[] = "8,60,20,1,0,1000,1,100";
    CHECK(E::parseSoakCommand(tail, sizeof tail - 1, out) && out.responseUs == 1000 && out.nodes == 1 &&
          out.markerMs == 100);
    const char old[] = "8,60,20,1,0";
    CHECK(E::parseSoakCommand(old, sizeof old - 1, out) && !out.responseUs && out.nodes == 3 && !out.markerMs);
    const char absent[] = "8,60,20,1,0,0,7,100";
    CHECK(E::parseSoakCommand(absent, sizeof absent - 1, out) && out.nodes == 7 && out.markerMs == 100);
    const char* const bad[] = {"8,60,20,1,0,1000,1", "8,60,20,1,0,99,1,0", "8,60,20,1,0,250001,1,0",
                               "8,60,20,1,0,0,0,0",  "8,60,20,1,0,0,4,0",  "8,60,20,1,0,0,3,1001",
                               "8,60,20,1,0,0,3,0,1", "8,60,20,1,0,0,8,0"};
    for (const char* text : bad)
        CHECK(!E::parseSoakCommand(text, std::strlen(text), out));
}
// A drive that never answers 6041:00 under the default reuse policy: each read times out, the client
// sends its one cleanup abort, the owner's one marker 1000:00 (answered) reopens the route, and the next
// read starts only then. Each read is completed or its route retained unresolved before the next one.
void testTimeoutResyncsAndContinues() {
    std::unique_ptr<Rig> rig(new Rig);
    rig->driver.silentIndex = 0x6041;
    E::SoakPlan p = plan();
    p.nodes = 1;
    p.summaryS = 1;
    CHECK(rig->soak.begin(p, rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(6000);
    const E::SoakNodeStats& one = rig->soak.nodeStats(1);
    CHECK(!one.stopped && one.operations >= 10 && one.operationsOk == 0);
    CHECK(one.outcomes[unsigned(C::SdoOutcome::TIMEOUT)] >= one.operations - 1);
    // Every read reached the SDK: each timeout is a reply timeout, none ended locally.
    CHECK(one.replyTimeouts == one.outcomes[unsigned(C::SdoOutcome::TIMEOUT)] && !one.localEnds);
    CHECK(one.cleanupAborts >= one.operations - 1 && one.autoMarkers >= one.operations - 1);
    CHECK(one.reopened == one.autoMarkers || one.reopened + 1 == one.autoMarkers);
    CHECK(!one.markersFailed && !one.explicitMarkers && !one.reuseStopped);
    CHECK(!rig->soak.nodeStats(2).operations); // Not in the mask: node 2 is never read.
    // The marker alternates 1000:00 and 1018:01: the last completed pair is never the next marker.
    for (const Sent& sent : rig->driver.sent)
        CHECK(sent.node == 1 && (sent.index == 0x6041 || (sent.index == 0x1000 && !sent.subindex) ||
                                 (sent.index == 0x1018 && sent.subindex == 1)));
    // Every abort names the timed-out 6041:00 with code 0x05040000.
    for (const M::Frame& f : rig->driver.requests)
        if (f.data[0] == 0x80)
            CHECK(f.data[1] == 0x41 && f.data[2] == 0x60 && f.data[4] == 0 && f.data[5] == 0 && f.data[6] == 4 &&
                  f.data[7] == 5);
    CHECK(rig->has("SOAK_BEGIN ") && rig->has(" nodes=1 markerMs=0 lifetime=100000 "));
    CHECK(rig->has("SOAK_LINK ") && rig->has(" node=1 reuse=marker replyTimeouts="));
    CHECK(rig->has(" localEnds=0 aborts="));
    rig->linesContiguous();
}
void testPerBindingTimeouts() {
    std::unique_ptr<Rig> rig(new Rig);
    M::TimingPolicy timing;
    timing.responseTimeoutUs = 2000;
    const M::Binding first = rig->services.channel(0)->binding;
    CHECK(rig->firmware.owner().setTiming(first, timing, rig->console.now));
    timing.responseTimeoutUs = 50000;
    CHECK(rig->firmware.owner().setTiming(rig->services.channel(1)->binding, timing, rig->console.now));
    rig->driver.replyDelayUs = 2000; // About 3 ms after handoff.
    CHECK(rig->soak.begin(plan(1, 4), rig->console.now) == E::SoakAdmission::ACCEPTED);
    // A later edit affects the next trial. This trial records and uses its admission settings.
    CHECK(rig->firmware.owner().setTiming(first, timing, rig->console.now));
    rig->turns(3500);
    CHECK(rig->has("queue=0 resp=0 ") && rig->has("resp1Us=2000 resp2Us=50000 resp3Us=0 "));
    CHECK(rig->soak.nodeStats(1).operationsFailed == 1 && rig->soak.nodeStats(1).stopped);
    CHECK(rig->soak.nodeStats(2).operationsOk >= 8 && !rig->soak.nodeStats(2).operationsFailed);
}
// A response budget below the reply time. Without markerMs the owner's marker inherits it and times out
// too (MARKER_FAILED): the node stops, retained unresolved. With markerMs the soak gives the owner's
// marker its own budget (SdoReuse::markerResponseTimeoutUs) for the soak, so the owner's one marker per
// timeout reopens the route by itself and no explicit marker is needed; the setting is restored after.
void testShortBudgetNeedsMarkerBudget() {
    for (unsigned budget = 0; budget < 2; ++budget) {
        std::unique_ptr<Rig> rig(new Rig);
        E::SoakPlan p = plan(1, 4);
        p.nodes = 1;
        // The end-of-pass handoff submits each read in the pass that admits it. Its reply
        // reaches the receiver about 3 ms after handoff, past the 2 ms timeout. The marker
        // uses the same simulated device.
        p.responseUs = 2000;
        rig->driver.replyDelayUs = 2000;
        p.markerMs = budget ? 100 : 0;
        const M::Binding binding = rig->services.channel(0)->binding;
        CHECK(rig->soak.begin(p, rig->console.now) == E::SoakAdmission::ACCEPTED);
        O::SdoReuse reuse;
        CHECK(rig->firmware.owner().sdoReuse(binding, reuse));
        CHECK(reuse.markerResponseTimeoutUs == (budget ? 100000u : 0u));
        rig->turns(3500);
        const E::SoakNodeStats& one = rig->soak.nodeStats(1);
        CHECK(one.operations >= 1 && !one.operationsOk);
        if (!budget) {
            CHECK(one.stopped && one.operations == 1 && one.autoMarkers == 1 && one.markersFailed == 1 && !one.reopened);
            CHECK(rig->has("node=1 reason=unresolved") && rig->services.unresolved(0));
            continue;
        }
        CHECK(!one.stopped && one.operations >= 8 && !one.markersFailed && !one.explicitMarkers);
        CHECK(one.autoMarkers >= one.operations - 1 && (one.reopened == one.autoMarkers || one.reopened + 1 == one.autoMarkers));
        // The owner's list: 1000:00 and 1018:01 alternate, as the last completed pair is never the next one.
        for (const Sent& sent : rig->driver.sent)
            CHECK(sent.index == 0x6041 || sent.index == 0x1000 || (sent.index == 0x1018 && sent.subindex == 1));
        CHECK(rig->has(" markerMs=100 "));
        rig->turns(2000); // Past the 4 s duration: the soak ends and restores the owner's setting.
        CHECK(!rig->soak.active());
        CHECK(rig->firmware.owner().sdoReuse(binding, reuse) && !reuse.markerResponseTimeoutUs);
        rig->linesContiguous();
    }
}
// Prompt 55 bench item (a): a 1000 us response budget, below the reply time, with 1 ms passes.
// The owner's queue cutoff is admission plus that budget. ProbeApp admits each read field after
// its owner turn and hands it off in the same turn, so every read reaches the controller and
// times out waiting for its reply: SOAK_LINK counts reply timeouts only. Images before
// 2026-12-05 left the field queued until the next pass's owner turn, which already reached the
// cutoff: QUEUE_EXPIRED, nothing sent, and every timeout a local end.
void testShortResponseReachesTheWire() {
    std::unique_ptr<Rig> rig(new Rig);
    E::SoakPlan p = plan(1, 4);
    p.nodes = 1;
    p.responseUs = 1000;
    p.markerMs = 100;
    rig->driver.replyDelayUs = 2000;
    CHECK(rig->soak.begin(p, rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(3000);
    const E::SoakNodeStats& one = rig->soak.nodeStats(1);
    const uint32_t timeouts = one.outcomes[unsigned(C::SdoOutcome::TIMEOUT)];
    CHECK(one.operations >= 8 && !one.operationsOk && !one.stopped && timeouts >= one.operations - 1);
    CHECK(one.replyTimeouts == timeouts && !one.localEnds);
    CHECK(!one.reasons[unsigned(O::CompletionReason::QUEUE_EXPIRED)]);
    CHECK(!one.reasons[unsigned(O::CompletionReason::DEADLINE)]);
    CHECK(one.latencyCount == one.steps && one.cleanupAborts >= one.operations - 1);
    CHECK(one.autoMarkers >= one.operations - 1);
    size_t reads = 0;
    for (const Sent& sent : rig->driver.sent)
        reads += sent.index == 0x6041;
    CHECK(reads >= one.operations - 1);
    rig->turns(2000); // Past the 4 s duration: the final summary.
    CHECK(!rig->soak.active());
    CHECK(rig->has(" node=1 reuse=marker replyTimeouts=") && rig->has(" localEnds=0 aborts="));
    rig->linesContiguous();
}
// Prompt 55's absent node 3 beside nodes 1 and 2 (bench item c). With the fixture's two channels a plan
// naming it is refused and leaves nothing. With the bench image's third channel its route is configured
// like the others (0x603/0x583); nodes 1 and 2 ACK its frames and nothing answers. Its one probe times
// out (cleanup abort), the owner's one marker inherits no short budget (markerMs sets it) and times out
// too, the soak's one explicit marker per quarantine times out as well, and the route is then held
// unresolved: no probe is resent. Nodes 1 and 2 keep their alternation and rate meanwhile.
void configureAbsent(Rig& rig) {
    C::SdoChannel channel;
    channel.binding.logicalAxisId = 3;
    channel.binding.endpoint.profile = 1;
    channel.binding.endpoint.address = 3;
    channel.binding.bindingGeneration = channel.binding.configurationGeneration = 1;
    channel.clientToServerId = 0x603;
    channel.serverToClientId = 0x583;
    CHECK(rig.services.configure(2, channel, false, true));
    C::NetworkRoute route;
    route.binding = channel.binding;
    route.generation = 1;
    route.heartbeatId = 0x703;
    route.emcyId = 0x83;
    CHECK(rig.services.configureNetwork(2, route, C::NetworkObserver(), rig.console.now));
}
void testAbsentNode() {
    std::unique_ptr<Rig> rig(new Rig);
    E::SoakPlan p = plan(1, 6);
    p.nodes = 7;
    p.markerMs = 100;
    CHECK(rig->soak.begin(p, rig->console.now) == E::SoakAdmission::INVALID);
    if (C::SdoClient::CHANNELS <= 2) {
        CHECK(!rig->soak.active());
        rig->turns(50);
        CHECK(rig->driver.sent.empty() && rig->console.output.empty());
        return;
    }
    configureAbsent(*rig);
    CHECK(rig->soak.begin(p, rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(5000);
    const E::SoakAbsentStats& a = rig->soak.absentStats();
    CHECK(a.probes == 1 && a.timeouts == 1 && !a.answered && !a.other && !a.refused);
    CHECK(a.explicitMarkers == 1 && a.heldUnresolved >= 2 && rig->services.unresolved(2));
    // Node 3's frames: the probe, its cleanup abort, the owner's marker and its abort, the soak's
    // explicit marker (the next list object) and its abort; nothing else, never a resent probe.
    std::vector<M::Frame> three;
    for (const M::Frame& request : rig->driver.requests)
        if (request.id == 0x603)
            three.push_back(request);
    const uint8_t expected[6][4] = {{0x40, 0x00, 0x10, 0x00}, {0x80, 0x00, 0x10, 0x00}, {0x40, 0x18, 0x10, 0x01},
                                    {0x80, 0x18, 0x10, 0x01}, {0x40, 0x18, 0x10, 0x02}, {0x80, 0x18, 0x10, 0x02}};
    CHECK(three.size() == 6);
    for (unsigned i = 0; i < 6 && i < three.size(); ++i)
        CHECK(!std::memcmp(three[i].data, expected[i], 4));
    const E::SoakNodeStats& one = rig->soak.nodeStats(1);
    const E::SoakNodeStats& two = rig->soak.nodeStats(2);
    CHECK(!one.stopped && !two.stopped && one.operationsOk >= 100 && two.operationsOk >= 100);
    CHECK(one.operationsOk + 2 >= two.operationsOk && two.operationsOk + 2 >= one.operationsOk);
    CHECK(!one.operationsFailed && !two.operationsFailed && !one.autoMarkers && !two.autoMarkers);
    // Node 3's probe is handed over at the end of a pass and node 2's next read in the following
    // owner turn. The tap keeps both records for the soak's next take: no trace anomaly.
    CHECK(!rig->tap.overwritten());
    rig->turns(2000); // Past the 6 s duration: the final summary carries the absent node's line.
    CHECK(!rig->soak.active());
    CHECK(rig->has(" node=3 probes=1 answered=0 timeouts=1 other=0 refused=0 explicit=1 held=") &&
          rig->has(" unresolved=1 noResponse=3 responded=0 heartbeat=0 bootUps=0\n")); // Probe and both markers.
    CHECK(rig->count("SOAK_ABSENT ") == rig->count("SOAK_ABORT n=") / 2);
    rig->linesContiguous();
}
void testBootAndEmcy() {
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(500);
    M::Frame emcy = frame(0x82, 8);
    const uint8_t bytes[8] = {0x10, 0x23, 0x01, 0xaa, 0xbb, 0xcc, 0xdd, 0xee};
    std::memcpy(emcy.data, bytes, 8);
    rig->driver.push(emcy);
    rig->turns(1500);
    CHECK(rig->has("SOAK_EMCY"));
    CHECK(rig->has("node=2 dlc=8 data=102301aabbccddee disposition=0"));
    CHECK(rig->has("kind=emcy node=2 dump=1"));
    CHECK(!rig->soak.nodeStats(2).stopped); // An emergency is evidence, not a route event.
    M::Frame boot = frame(0x701, 1);
    rig->driver.push(boot);
    rig->turns(2000);
    CHECK(rig->has("SOAK_BOOT"));
    CHECK(rig->has("kind=boot node=1"));
    CHECK(rig->has("node=1 sig=nodeEpoch from=1 to=2 first=0"));
    CHECK(rig->has("node=1 sig=serverSessions from=0 to=1 first=0"));
    CHECK(rig->has("node=1 reason=unresolved"));
    CHECK(rig->soak.nodeStats(1).stopped && !rig->soak.nodeStats(2).stopped);
    rig->linesContiguous();
}
void testHeartbeatGapsAndNmt() {
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(100);
    M::Frame beat = frame(0x701, 1);
    beat.data[0] = 0x7f;
    for (unsigned i = 0; i < 3; ++i) {
        rig->driver.push(beat);
        rig->turns(i == 1 ? 700 : 300);
    }
    CHECK(rig->soak.nodeStats(1).heartbeats == 3);
    CHECK(rig->soak.nodeStats(1).heartbeatGapMaxUs >= 700000 && rig->soak.nodeStats(1).heartbeatGapMaxUs < 720000);
    CHECK(rig->has("node=1 sig=nmt from=ff to=7f first=0"));
    rig->linesContiguous();
}
// 2026-11-06: a soak begun 40 s after the previous one reported its first heartbeat gap as 38 to
// 39 s, because the owner's observation copies from between the soaks were still queued.
void testObservationsBeforeBeginBelongToNoSoak() {
    std::unique_ptr<Rig> rig(new Rig);
    rig->turns(2000); // Past the route boundary, so the heartbeat below is accepted, as on the bench.
    M::Frame beat = frame(0x701, 1);
    beat.data[0] = 0x7f;
    rig->driver.push(beat);
    rig->turns(100);
    M::Frame emcy = frame(0x81, 8); // An EMCY before the soak is not one of its events.
    emcy.data[0] = 0x10;
    rig->driver.push(emcy);
    rig->turns(5000);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(100);
    for (unsigned i = 0; i < 2; ++i) {
        rig->driver.push(beat);
        rig->turns(300);
    }
    rig->turns(3000);
    CHECK(rig->soak.nodeStats(1).heartbeats == 2);
    CHECK(rig->soak.nodeStats(1).heartbeatGapMaxUs >= 300000 && rig->soak.nodeStats(1).heartbeatGapMaxUs < 320000);
    CHECK(!rig->has("SOAK_EMCY") && !rig->has("kind=emcy"));
    CHECK(rig->has(" stale=2 "));
    rig->linesContiguous();
}
void testUnmatchedFrame() {
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(500);
    rig->driver.push(frame(0x123, 2));
    rig->turns(1500);
    CHECK(rig->has("sig=unmatched from=0 to=1 first=0"));
    CHECK(rig->has("kind=unmatched node=0 dump=1 a=123"));
    CHECK(rig->has("id=123 "));
    rig->linesContiguous();
}
void saveTranscript(const char* path, const std::string& output) {
    std::FILE* file = std::fopen(path, "wb");
    CHECK(file);
    CHECK(std::fwrite(output.data(), 1, output.size(), file) == output.size());
    CHECK(std::fclose(file) == 0);
}

void testPdoDuringUpload(const char* path = nullptr) {
    std::unique_ptr<Rig> rig(new Rig);
    C::PdoMap map;
    C::PdoMapEvidence declared;
    const auto& route = rig->services.node(1)->route;
    CHECK(L::pdoTemplate(C::PdoDirection::TPDO, 2, map));
    CHECK(C::validatePdoMap(map, L::pdoProfile(1), declared.route.layout));
    declared.route.binding = route.binding;
    declared.route.generation = 1;
    declared.route.cobId = declared.cobIdParameter = 0x321;
    declared.nodeGeneration = route.generation;
    declared.startedUs = declared.observedUs = rig->console.now;
    declared.source = C::PdoMapSource::REVIEWED_CONFIGURATION;
    declared.evidenceId = 1;
    declared.communicationKnown = true;
    declared.transmissionType = 255;
    CHECK(rig->services.configurePdo(0, 1, declared, L::pdoProfile(1), C::PdoObserver(), rig->console.now));
    C::PdoQualification proof;
    proof.route = declared.route;
    proof.nodeGeneration = declared.nodeGeneration;
    proof.basis = C::PdoSampleBasis::PRODUCER_AND_INGRESS_RETIRED;
    proof.establishedUs = rig->console.now;
    proof.evidenceId = 2;
    CHECK(rig->services.qualifyPdo(0, proof, rig->console.now));

    const char command[] = "1,30,20,1,4";
    E::SoakPlan unsupported;
    CHECK(E::parseSoakCommand(command, sizeof command - 1, unsupported) && unsupported.backgroundPdo);
    CHECK(rig->soak.begin(unsupported, rig->console.now) == E::SoakAdmission::BACKGROUND_PDO_UNSUPPORTED);
    rig->turns(10);
    CHECK(rig->driver.sent.empty() && rig->console.output.empty());
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    for (unsigned i = 0; i < 200 && !rig->driver.active; ++i)
        rig->turns(1);
    CHECK(rig->driver.active && rig->driver.sent.size() == 1);
    M::Frame sample = frame(0x321, 8);
    sample.data[0] = 42;
    rig->driver.pushExact(sample);   // Qualified capture on the distinctly configured route.
    sample.data[0] = 99;
    rig->driver.push(sample);        // Only a receive interval, so this sample cannot qualify.
    rig->driver.pushExact(frame(0x321, 7)); // Matching identifier, wrong length.
    rig->driver.pushExact(frame(0x383, 8)); // Undeclared background PDO.
    rig->turns(1);
    CHECK(rig->driver.count == 0);
    CHECK(rig->services.pdo(0)->samplePresent);
    CHECK(rig->services.pdo(0)->observation.sample.values[0].native == 42);
    CHECK(rig->firmware.owner().stats().unmatchedFrames == 3);
    CHECK(rig->services.droppedNetworkObservations() == 0);
    rig->turns(1500);
    CHECK(rig->soak.nodeStats(1).stepsOk > 0);
    CHECK(rig->soak.nodeStats(1).stepsOk == rig->soak.nodeStats(1).steps);
    CHECK(rig->soak.requestStop());
    rig->turns(1000);
    CHECK(rig->soak.settled());
    CHECK(rig->count("kind=rx ") == 2 && rig->count("kind=unmatched ") == 1);
    CHECK(rig->has("kind=rx node=2 dump=1 a=321 b=3"));
    CHECK(rig->has("kind=rx node=2 dump=0 a=321 b=1"));
    CHECK(rig->has(" a=383 b=3"));
    rig->linesContiguous();
    if (path)
        saveTranscript((std::string(path) + ".pdo").c_str(), rig->console.output);
}

void testReceiveLossAccounting() {
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(1000);
    // Six otherwise dispatchable heartbeats fill four network history slots.
    // A seventh envelope from the wrong controller epoch never reaches dispatch.
    M::Frame heartbeat = frame(0x701, 1);
    heartbeat.data[0] = 5;
    for (unsigned i = 0; i < 6; ++i)
        rig->driver.push(heartbeat);
    ++rig->driver.push(frame(0x123, 2)).controllerEpoch;
    rig->turns(1);
    const auto& stats = rig->firmware.owner().stats();
    CHECK(!rig->driver.count && rig->services.droppedNetworkObservations() == 2);
    CHECK(stats.rxDropped == 1 && stats.rxLost == 0 && !stats.unmatchedFrames);
    CHECK(!stats.traceOverwritten && !rig->tap.overwritten());
    // A TWAI drop report increments both owner counters for the same two frames.
    rig->driver.pending.rxDropped = 2;
    rig->turns(1);
    CHECK(stats.rxDropped == 3 && stats.rxLost == 2 && !stats.unmatchedFrames);
    CHECK(rig->soak.requestStop());
    rig->turns(2000);
    CHECK(rig->soak.settled() && rig->has(" rxDrop=3 rxLost=2 unmatched=0 "));
    CHECK(rig->has(" twaiDrop=2\n") && rig->has(" trOver=0 netDrop=2 "));
    CHECK(rig->has(" trLost=0 ") && !rig->has("kind=unmatched "));
    rig->linesContiguous();
}

void testSubmissionsBeforeBegin() {
    for (unsigned scenario = 0; scenario < 3; ++scenario) {
        std::unique_ptr<Rig> rig(new Rig);
        auto& app = rig->firmware.app();
        auto& owner = rig->firmware.owner();
        if (scenario) {
            L::ReadTarget target;
            target.channel = *rig->services.channel(0);
            target.nodeGeneration = rig->services.node(0)->route.generation;
            CHECK(app.select(target));
            if (scenario == 2)
                rig->tap.closeTransmit();
            CHECK(app.requestProbe(rig->console.now, rig->console.now + 2000000, L::ReadOptions()));
            for (unsigned i = 0; i < 50 && app.readContext().state == M::ReadState::ACTIVE; ++i) {
                rig->turns(1);
                if (owner.result(app.pendingRequest()))
                    CHECK(app.advanceRead(rig->console.now));
            }
            CHECK(app.readContext().state == (scenario == 1 ? M::ReadState::SUCCEEDED : M::ReadState::FAILED));
            CHECK(rig->driver.sent.size() == unsigned(scenario == 1));
            CHECK(rig->tap.refused() == unsigned(scenario == 2));
            CHECK(app.releaseRead());
            rig->tap.openTransmit();
            M::Frame beat = frame(0x701, 1);
            beat.data[0] = 5;
            rig->driver.push(beat);
            rig->turns(1);
        }
        const auto diagnostics = owner.resources().traceUsed;
        const unsigned expectedCopies[] = {0, 5, 4}; // FAILED_UNSENT has no received SDO reply.
        CHECK(diagnostics == expectedCopies[scenario]);
        const auto txRejected = owner.stats().txRejected;
        CHECK(txRejected == unsigned(scenario == 2));
        E::SoakPlan trial = plan();
        trial.summaryS = 1;
        // A refused workload must leave all three queues for the next admission.
        trial.backgroundPdo = true;
        CHECK(rig->soak.begin(trial, rig->console.now) == E::SoakAdmission::BACKGROUND_PDO_UNSUPPORTED);
        CHECK(!rig->soak.lastTrial() && owner.resources().traceUsed == diagnostics);
        trial.backgroundPdo = false;
        CHECK(rig->soak.begin(trial, rig->console.now) == E::SoakAdmission::ACCEPTED);
        CHECK(owner.stats().txRejected == txRejected && !owner.resources().traceUsed);
        E::SoakSubmission old;
        C::NetworkObservation observation;
        CHECK(!rig->tap.take(old) && !rig->services.takeNetworkObservation(observation));
        CHECK(!scenario || rig->services.node(0)->heartbeat.present);
        rig->turns(1500);
        CHECK(rig->has(" stale=" + std::to_string(scenario != 0) + " "));
        CHECK(rig->has(" staleDiag=" + std::to_string(diagnostics) +
                       " staleSubmit=" + std::to_string(scenario != 0) + " "));
        CHECK(!rig->has("kind=tx ") && rig->soak.nodeStats(1).stepsOk > 0);
        CHECK(!rig->soak.nodeStats(1).heartbeats);
        rig->linesContiguous();
    }
}

enum class DumpOutput { RESUME, ABANDON, BLOCK_AGAIN, EARLY_STOP };

void testFrozenDump(unsigned frames, unsigned kept, unsigned lost, DumpOutput output, const char* path) {
    const bool stopAtAnomaly = output == DumpOutput::EARLY_STOP;
    const bool abandon = output == DumpOutput::ABANDON || output == DumpOutput::BLOCK_AGAIN;
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(1000);
    rig->driver.push(frame(0x123, 2));
    if (stopAtAnomaly)
        CHECK(rig->soak.requestStop());
    for (unsigned i = 0; i < 1000 && !rig->has("SOAK_T "); ++i)
        rig->turns(1);
    CHECK(rig->has("SOAK_T ") && !rig->has("SOAK_TEND "));
    rig->console.blocked = true;
    M::Frame heartbeat = frame(0x701, 1);
    heartbeat.data[0] = 5;
    for (unsigned i = 0; i < frames; ++i) {
        rig->driver.push(heartbeat);
        rig->turns(1);
    }
    if (output == DumpOutput::BLOCK_AGAIN) {
        // Let the first survivor through. The remaining deadline loss must
        // exclude the 35 overwritten indices already charged by formatDump.
        rig->console.blocked = false;
        for (unsigned i = 0; i < 500 && !rig->has(" i=943 "); ++i)
            rig->turns(1);
        CHECK(rig->has(" i=943 ") && rig->soak.pressure().traceLost == 35);
        rig->console.blocked = true;
    }
    const unsigned overwritten = rig->soak.pressure().traceLost;
    if (abandon) {
        const auto sent = rig->driver.sent.size();
        rig->turns(5000);
        CHECK(rig->soak.pressure().dumpsAbandoned == 1);
        CHECK(rig->driver.sent.size() > sent);
        CHECK(!rig->has("SOAK_TEND "));
    }
    rig->console.blocked = false;
    rig->turns(1000);
    CHECK(rig->count("SOAK_T ") == kept && rig->count("SOAK_TEND ") == 1);
    CHECK(rig->soak.pressure().traceLost == lost);
    CHECK(rig->has(" abandoned=" + std::to_string(abandon) + " "));
    CHECK(rig->has(" unprinted=" + std::to_string(abandon ? lost - overwritten : 0) + "\n"));
    if (!stopAtAnomaly)
        CHECK(rig->soak.requestStop());
    rig->turns(1000);
    CHECK(rig->soak.settled());
    CHECK(rig->has("SOAK_CON "));
    CHECK(rig->console.output.rfind("SOAK_CON ") > rig->console.output.find("SOAK_TEND "));
    CHECK(rig->has(" trLost=" + std::to_string(lost) + " "));
    rig->linesContiguous();
    if (path) {
        auto name = std::string(path) + ".dump-" + std::to_string(frames);
        if (abandon)
            name += output == DumpOutput::BLOCK_AGAIN ? "-reblocked" : "-abandoned";
        if (stopAtAnomaly)
            name += "-stop";
        saveTranscript(name.c_str(), rig->console.output);
    }
}

void testHeldDumpWindow(const char* path) {
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(1000);
    CHECK(rig->soak.requestStop());
    for (unsigned i = 0; i < 100 && !rig->has("SOAK_CON "); ++i)
        rig->turns(1);
    CHECK(rig->has("SOAK_CON ") && rig->soak.active());

    // A dump starts during the final summary. The console yields to another
    // response through the entire post-window and the subsequent overwrite.
    rig->driver.push(frame(0x123, 2));
    rig->turns(51, true);
    M::Frame heartbeat = frame(0x701, 1);
    heartbeat.data[0] = 5;
    for (unsigned i = 0; i < 202; ++i) {
        rig->driver.push(heartbeat);
        rig->turns(1, true);
    }
    rig->turns(2000);
    CHECK(rig->soak.settled() && rig->count("SOAK_END ") == 1);
    CHECK(!rig->has("SOAK_T ") && rig->count("SOAK_TEND ") == 1);
    CHECK(rig->soak.pressure().traceLost == E::SOAK_DUMP_ENTRIES);
    CHECK(rig->has(" trLost=96 ") && rig->count("SOAK_CON ") == 2);
    rig->linesContiguous();
    if (path)
        saveTranscript((std::string(path) + ".dump-held").c_str(), rig->console.output);
}

void testFrozenDumps(const char* path = nullptr) {
    testFrozenDump(0, 96, 0, DumpOutput::RESUME, path);
    testFrozenDump(70, 61, 35, DumpOutput::RESUME, path);
    testFrozenDump(128, 3, 93, DumpOutput::RESUME, path); // First survivor equals the exclusive end.
    testFrozenDump(202, 3, 93, DumpOutput::RESUME, path);
    // Without a heartbeat transition, one more trace line fits before the stall.
    testFrozenDump(0, 4, 92, DumpOutput::ABANDON, path);
    for (unsigned frames : {70u, 128u, 202u})
        testFrozenDump(frames, 3, 93, DumpOutput::ABANDON, path);
    testFrozenDump(70, 7, 89, DumpOutput::BLOCK_AGAIN, path);
    testFrozenDump(202, 3, 93, DumpOutput::EARLY_STOP, path);
    testHeldDumpWindow(path);
}
void testDumpBudget() {
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(100);
    for (unsigned i = 0; i < 6; ++i) {
        M::Frame emcy = frame(0x81, 8);
        emcy.data[0] = uint8_t(i);
        rig->driver.push(emcy);
        rig->turns(4000);
    }
    CHECK(rig->count("kind=emcy") == 6);        // Each one is recorded.
    CHECK(rig->count("kind=emcy node=1 dump=1") == E::SOAK_DUMPS_PER_KIND); // The first ones in full.
    CHECK(rig->soak.pressure().dumpsSkipped == 6 - E::SOAK_DUMPS_PER_KIND);
    CHECK(rig->soak.pressure().dumps == E::SOAK_DUMPS_PER_KIND);
    CHECK(rig->soak.pressure().dumpUs > 0);
    rig->linesContiguous();
}
void testConsoleBackpressure() {
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(300);
    rig->console.blocked = true;
    const size_t before = rig->driver.sent.size();
    const uint64_t rxBefore = rig->firmware.owner().stats().rxFrames;
    // Records pile up against a stalled console while the reads keep to their schedule.
    M::Frame emcy = frame(0x81, 8);
    rig->driver.push(emcy);
    rig->driver.values[0][0] = 0x8237;
    for (unsigned i = 0; i < 400; ++i) {
        rig->driver.values[0][1] = i & 0xff; // Value records well past the rate limit.
        rig->turns(50);
    }
    const E::SoakPressure& pressure = rig->soak.pressure();
    CHECK(rig->driver.sent.size() > before + 500); // Service never waited for the console.
    CHECK(rig->firmware.owner().stats().rxFrames > rxBefore + 500);
    CHECK(rig->firmware.owner().stats().cancelled == 0); // Output pressure cancelled nothing.
    CHECK(pressure.blockedTurns > 1000);
    CHECK(pressure.eventsLimited + pressure.eventsFull > 0); // Counted, not hidden.
    CHECK(pressure.dumpsAbandoned >= 1 && pressure.traceLost > 0); // The deadline freed the reads.
    CHECK(pressure.deferDump > 0);
    CHECK(rig->soak.nodeStats(1).stepsOk == rig->soak.nodeStats(1).steps);
    CHECK(rig->firmware.platform().stats().outputRejected == 0); // Room is measured first.
    rig->console.blocked = false;
    const size_t resumed = rig->console.output.size();
    rig->turns(6000);
    CHECK(rig->console.output.size() > resumed);
    CHECK(rig->has("abandoned=1"));
    CHECK(rig->has("sig=6041 from=8037 to=8237") || pressure.eventsFull + pressure.eventsLimited > 0);
    rig->linesContiguous();
}
void testHeldOutputLetsAResponseThrough() {
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(10); // The first observations are waiting to print.
    const uint32_t lines = rig->soak.pressure().lines;
    for (unsigned i = 0; i < 100; ++i) {
        rig->console.now += 1000;
        rig->driver.deliver();
        rig->firmware.service();
        rig->soak.service(rig->console.now, true);
    }
    CHECK(rig->soak.pressure().lines == lines);
    CHECK(rig->firmware.platform().stats().outputUsed == 0); // A 256-byte line now fits.
    CHECK(rig->soak.nodeStats(1).operations > 0);           // Reads did not wait.
    rig->turns(100);
    CHECK(rig->soak.pressure().lines > lines);
    rig->linesContiguous();
}
void testStopSettlesStartedRead() {
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(!rig->soak.requestStop());
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    // Run to the middle of an operation.
    size_t started = rig->driver.sent.size();
    while (rig->driver.sent.size() == started)
        rig->turns(1);
    CHECK(rig->soak.requestStop());
    CHECK(rig->soak.active());
    rig->turns(3000);
    CHECK(!rig->soak.active());
    CHECK(rig->soak.ended() == E::SoakEnd::STOPPED);
    CHECK(rig->has("SOAK_END"));
    CHECK(rig->has("reason=stopped"));
    CHECK(rig->has("settled=1"));
    CHECK(rig->driver.sent.size() - started == 4); // The started operation finished; no other began.
    CHECK(rig->firmware.owner().stats().cancelled == 0);
    CHECK(rig->firmware.app().readContext().state == M::ReadState::EMPTY);
    CHECK(rig->firmware.owner().resources().reservations == 0);
    CHECK(rig->has("SOAK_SUM"));
    CHECK(rig->has("stack=4321 heap=70000 heapMin=65000"));
    rig->linesContiguous();
}
void testDurationAndTrialIdentity() {
    std::unique_ptr<Rig> rig(new Rig);
    E::SoakPlan shortPlan = plan(5, 2);
    shortPlan.summaryS = 1;
    CHECK(rig->soak.begin(shortPlan, rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(1500);
    CHECK(rig->count("SOAK_SUM") == 1);
    CHECK(rig->samples >= 2);
    rig->turns(4000);
    CHECK(!rig->soak.active());
    CHECK(rig->soak.ended() == E::SoakEnd::DURATION);
    CHECK(rig->has("reason=duration"));
    const size_t after = rig->driver.sent.size();
    rig->turns(1000);
    CHECK(rig->driver.sent.size() == after); // Finite: nothing runs past the stated duration.
    // A repeated identity is refused; a later trial is explicit and new.
    CHECK(rig->soak.begin(plan(5), rig->console.now) == E::SoakAdmission::INVALID);
    CHECK(rig->soak.begin(plan(6), rig->console.now) == E::SoakAdmission::ACCEPTED);
    E::SoakPlan invalid = plan(7);
    invalid.intervalMs = 5;
    CHECK(rig->soak.begin(invalid, rig->console.now) == E::SoakAdmission::BUSY);
}
// S29: the S2 bench keeps its soak in the shared record arena. Another record may replace it only once the soak
// is settled, and a soak rebuilt there still refuses the boot's earlier trial identities.
void testSettledAndRebuiltTrialIdentity() {
    for (bool holdFormatting : {false, true}) {
        std::unique_ptr<Rig> rig(new Rig);
        CHECK(rig->soak.begin(plan(5, 2), rig->console.now) == E::SoakAdmission::ACCEPTED);
        if (holdFormatting) {
            rig->turns(20000, true);
        } else {
            // Drain complete summaries without another soak turn after the
            // last row. Fill the queue before the next pump formats SOAK_END.
            for (unsigned i = 0; i < 4000 && rig->count("SOAK_ABORT ") < 2; ++i) {
                rig->turns(1);
                while (rig->firmware.platform().drainOutput()) {}
            }
            CHECK(rig->count("SOAK_ABORT ") == 2 && rig->soak.active());
            uint8_t full[E::ProbePlatform::OUTPUT_CAPACITY] = {};
            CHECK(rig->firmware.platform().writeOutput(full, sizeof full));
            rig->console.blocked = true;
            rig->turns(1);
            CHECK(rig->soak.pressure().blockedTurns > 0);
        }
        CHECK(!rig->soak.active() && !rig->soak.settled() && !rig->has("SOAK_END"));
        const auto frames = rig->driver.requests.size();
        const auto lines = rig->soak.pressure().lines;
        const auto operations = rig->soak.nodeStats(1).operations;
        CHECK(rig->soak.begin(plan(6), rig->console.now) == E::SoakAdmission::BUSY);
        CHECK(rig->soak.lastTrial() == 5 && rig->soak.pressure().lines == lines &&
              rig->soak.nodeStats(1).operations == operations && rig->driver.requests.size() == frames);
        rig->console.blocked = false;
        rig->turns(2000);
        CHECK(rig->soak.settled() && rig->count("SOAK_END ") == 1 && rig->has(" trial=5 reason=duration"));
        CHECK(rig->driver.requests.size() == frames);
        CHECK(rig->soak.begin(plan(6), rig->console.now) == E::SoakAdmission::ACCEPTED);
        rig->turns(100);
        CHECK(rig->console.output.find(" trial=5 reason=duration") < rig->console.output.find(" trial=6 dur="));
    }
    std::unique_ptr<Rig> rig(new Rig);
    struct Storage { alignas(E::Soak) unsigned char memory[sizeof(E::Soak)]; };
    std::unique_ptr<Storage> storage(new Storage);
    E::BenchArena arena;
    arena.adopt(storage->memory, sizeof storage->memory);
    auto place = [&](bool idle, uint32_t last) {
        return arena.acquire<E::Soak>(1, idle, rig->firmware, rig->services, rig->tap, rig->soakCallbacks(),
                                     "0123456789012345678901234567890123456789", last);
    };
    auto* occupant = place(true, 0);
    CHECK(occupant && occupant->begin(plan(5, 1), rig->console.now) == E::SoakAdmission::ACCEPTED);
    // Same-kind acquire returns its existing occupant, even during a hold.
    CHECK(place(false, 0) == occupant && occupant->begin(plan(6), rig->console.now) == E::SoakAdmission::BUSY);
    rig->console.now += 1000000;
    occupant->service(rig->console.now, true);
    rig->console.now += 11000000;
    occupant->service(rig->console.now, true);
    CHECK(!occupant->active() && !occupant->settled());
    CHECK(!arena.acquire<int>(2, occupant->settled(), 42) && arena.get<E::Soak>(1) == occupant);
    for (unsigned i = 0; i < 1000 && !occupant->settled(); ++i) {
        occupant->service(++rig->console.now);
        rig->firmware.platform().drainOutput();
    }
    CHECK(occupant->settled() && rig->driver.requests.empty());
    const uint32_t last = occupant->lastTrial();
    CHECK(arena.acquire<int>(2, occupant->settled(), 42));
    auto* rebuilt = place(true, last);
    CHECK(rebuilt && rebuilt->settled() && rebuilt->lastTrial() == 5);
    CHECK(rebuilt->begin(plan(5), rig->console.now) == E::SoakAdmission::INVALID);
    CHECK(rebuilt->begin(plan(4), rig->console.now) == E::SoakAdmission::INVALID);
    CHECK(rebuilt->begin(plan(6), rig->console.now) == E::SoakAdmission::ACCEPTED);
    CHECK(!rebuilt->settled() && rebuilt->lastTrial() == 6);
    CHECK(rebuilt->requestStop());
    // The test leaves this new trial unserviced and therefore owns no request.
    CHECK(arena.clear(true));
}

uint32_t markerBudget(Rig& rig, unsigned slot) {
    O::SdoReuse reuse;
    CHECK(rig.firmware.owner().sdoReuse(rig.services.channel(uint8_t(slot))->binding, reuse));
    return reuse.markerResponseTimeoutUs;
}

void finishWithoutOwner(Rig& rig) {
    CHECK(rig.soak.requestStop());
    rig.soak.service(++rig.console.now, true);
    rig.console.now += 10000000;
    for (unsigned i = 0; i < 1000; ++i) {
        rig.soak.service(++rig.console.now);
        rig.firmware.platform().drainOutput();
    }
    CHECK(!rig.soak.active() && !rig.soak.settled());
    CHECK(rig.count("SOAK_END ") == 1 && rig.has(" settled=0\n"));
    CHECK(rig.soak.begin(plan(6), rig.console.now) == E::SoakAdmission::BUSY);
}

void testFinishWithOwnedWork() {
    // Locate the turn on which an owner marker's failure would first cause a
    // separate soak marker. Put X and duration expiry at that boundary.
    unsigned markerTurn = 0;
    for (unsigned scenario = 0; scenario < 3; ++scenario) {
        std::unique_ptr<Rig> rig(new Rig);
        E::SoakPlan p = plan(5, 1);
        p.nodes = 1;
        p.responseUs = 20000;
        p.markerMs = 100;
        rig->driver.silent[0] = true;
        CHECK(rig->soak.begin(p, rig->console.now) == E::SoakAdmission::ACCEPTED);
        if (!scenario) {
            while (markerTurn < 999 && !rig->soak.nodeStats(1).explicitMarkers) {
                rig->turns(1);
                ++markerTurn;
            }
            CHECK(rig->soak.nodeStats(1).explicitMarkers == 1 && markerTurn > 1);
        } else {
            rig->turns(markerTurn - 1);
            CHECK(rig->soak.nodeStats(1).autoMarkers == 1 && !rig->soak.nodeStats(1).explicitMarkers);
            if (scenario == 1)
                CHECK(rig->soak.requestStop());
            else
                rig->console.now += uint64_t(1000 - markerTurn) * 1000;
            rig->turns(2000);
            std::printf("%s before marker: explicit=%lu\n", scenario == 1 ? "stop" : "duration",
                        static_cast<unsigned long>(rig->soak.nodeStats(1).explicitMarkers));
            CHECK(!rig->soak.nodeStats(1).explicitMarkers && rig->soak.settled());
            CHECK(rig->driver.sent.size() == 2 && rig->driver.sent[1].index == 0x1000);
            CHECK(rig->has(scenario == 1 ? " trial=5 reason=stopped" : " trial=5 reason=duration"));
        }
    }
    for (bool duration : {false, true}) {
        std::unique_ptr<Rig> rig(new Rig);
        E::SoakPlan p = plan(5, 1, duration ? 998 : 20);
        CHECK(rig->soak.begin(p, rig->console.now) == E::SoakAdmission::ACCEPTED);
        rig->turns(duration ? 999 : 21);
        const auto ticket = rig->firmware.app().pendingRequest();
        CHECK(ticket.owner && rig->firmware.owner().resources().reservations == 1);
        if (!duration)
            CHECK(rig->soak.requestStop());
        rig->turns(2000);
        CHECK(rig->soak.settled() && rig->count("SOAK_END ") == 1 && rig->has(" settled=1\n"));
        CHECK(rig->soak.ended() == (duration ? E::SoakEnd::DURATION : E::SoakEnd::STOPPED));
        CHECK(!rig->firmware.owner().result(ticket) && !rig->firmware.owner().resources().reservations);
        CHECK(rig->soak.nodeStats(1).operations == 1 && rig->driver.sent.size() == 4);
    }
    // Freeze owner service after a request has a ticket, but let final
    // output run. Resume owner service only after the unsettled end is queued.
    {
        std::unique_ptr<Rig> rig(new Rig);
        E::SoakPlan p = plan(5);
        p.markerMs = 100;
        const auto budget = markerBudget(*rig, 0);
        CHECK(rig->soak.begin(p, rig->console.now) == E::SoakAdmission::ACCEPTED);
        rig->turns(21);
        const auto ticket = rig->firmware.app().pendingRequest();
        CHECK(ticket.owner);
        const auto frames = rig->driver.requests.size();
        finishWithoutOwner(*rig);
        CHECK(rig->driver.requests.size() == frames && markerBudget(*rig, 0) == 100000);
        rig->turns(3000);
        CHECK(rig->soak.settled() && rig->count("SOAK_END ") == 1);
        CHECK(!rig->firmware.owner().result(ticket) && !rig->firmware.owner().resources().retained &&
              !rig->firmware.owner().resources().reservations && markerBudget(*rig, 0) == budget);
        CHECK(rig->soak.nodeStats(1).operations == 1 && rig->soak.nodeStats(1).steps == 1);
    }
    {
        std::unique_ptr<Rig> rig(new Rig);
        E::SoakPlan p = plan(5);
        p.nodes = 1;
        p.responseUs = 20000;
        p.markerMs = 100;
        const auto budget = markerBudget(*rig, 0);
        rig->driver.silent[0] = true;
        CHECK(rig->soak.begin(p, rig->console.now) == E::SoakAdmission::ACCEPTED);
        for (unsigned i = 0; i < 2000 && !rig->soak.nodeStats(1).explicitMarkers; ++i)
            rig->turns(1);
        CHECK(rig->soak.nodeStats(1).autoMarkers == 1 && rig->soak.nodeStats(1).explicitMarkers == 1);
        CHECK(rig->soak.requestStop());
        rig->turns(1, true);
        CHECK(rig->soak.active() && !rig->soak.settled() && markerBudget(*rig, 0) == 100000);
        rig->turns(2000);
        CHECK(rig->soak.settled() && rig->has(" settled=1\n") && rig->services.unresolved(0));
        CHECK(!rig->firmware.owner().resources().retained && !rig->firmware.owner().resources().reservations &&
              markerBudget(*rig, 0) == budget);
        CHECK(rig->driver.sent.size() == 3 && rig->driver.sent[0].index == 0x6041 &&
              rig->driver.sent[1].index == 0x1000 && rig->driver.sent[2].index == 0x1018);
    }
    if (C::SdoClient::CHANNELS <= 2)
        return;
    for (bool stopAtMarker : {false, true}) {
        std::unique_ptr<Rig> rig(new Rig);
        configureAbsent(*rig);
        E::SoakPlan p = plan(5, 6, 60000);
        p.nodes = 5;
        p.responseUs = 20000;
        p.markerMs = 100;
        const auto budget = markerBudget(*rig, 2);
        CHECK(rig->soak.begin(p, rig->console.now) == E::SoakAdmission::ACCEPTED);
        for (unsigned i = 0; i < 3000 && !(stopAtMarker ? rig->soak.absentStats().explicitMarkers
                                                       : rig->soak.absentStats().probes); ++i)
            rig->turns(1);
        CHECK(rig->soak.absentStats().probes == 1 &&
              rig->soak.absentStats().explicitMarkers == unsigned(stopAtMarker));
        if (stopAtMarker)
            CHECK(rig->driver.sent.size() == 3 && rig->driver.sent[1].index == 0x1018 &&
                  rig->driver.sent[2].index == 0x1018);
        else
            CHECK(rig->driver.sent.size() == 1 && rig->firmware.owner().resources().reservations == 1);
        finishWithoutOwner(*rig);
        CHECK(markerBudget(*rig, 2) == 100000);
        rig->turns(3000);
        CHECK(rig->soak.settled() && rig->count("SOAK_END ") == 1 && rig->services.unresolved(2));
        CHECK(!rig->firmware.owner().resources().retained && !rig->firmware.owner().resources().reservations &&
              markerBudget(*rig, 2) == budget && rig->soak.absentStats().probes == 1 &&
              rig->soak.absentStats().timeouts == 1);
        CHECK(rig->driver.sent.size() == (stopAtMarker ? 3u : 2u)); // The owner retains its independent resync.
    }
}
void testRefusalsLeaveNothing() {
    std::unique_ptr<Rig> rig(new Rig);
    E::SoakPlan invalid = plan();
    invalid.intervalMs = 5;
    CHECK(rig->soak.begin(invalid, rig->console.now) == E::SoakAdmission::INVALID);
    invalid = plan();
    invalid.trial = 0;
    CHECK(rig->soak.begin(invalid, rig->console.now) == E::SoakAdmission::INVALID);
    invalid = plan();
    invalid.durationS = 0;
    CHECK(rig->soak.begin(invalid, rig->console.now) == E::SoakAdmission::INVALID);
    CHECK(!rig->soak.active());
    rig->turns(50);
    CHECK(rig->driver.sent.empty() && rig->console.output.empty());
}
void testBusOffNoRecovery() {
    std::unique_ptr<Rig> rig(new Rig);
    CHECK(rig->soak.begin(plan(), rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(500);
    rig->driver.pending.busOff = true;
    rig->driver.pending.busErrors = 7;
    rig->driver.pending.errorFlags = 0x40;
    rig->turns(100);
    const size_t after = rig->driver.sent.size();
    rig->turns(3000);
    CHECK(rig->driver.sent.size() <= after + 1);
    CHECK(rig->has("sig=controller from=0 to=2 first=0"));
    CHECK(rig->has("sig=inhibited from=0 to=1 first=0"));
    CHECK(rig->has("kind=controller"));
    CHECK(rig->has("sig=twaiErrors from=0 to=7 first=0"));
    CHECK(rig->has("sig=twaiFlags from=0 to=40 first=0"));
    CHECK(rig->soak.pressure().deferInhibited > 0 || rig->soak.nodeStats(1).stopped);
    CHECK(rig->firmware.owner().stats().recoveries == 0);
    CHECK(!rig->firmware.owner().recoveryActive());
    CHECK(rig->soak.active()); // Still observing to its stated end.
    rig->linesContiguous();
}
// A lasting bus fault, as the missing ACK of 2026-11-03: the error counter changes on every pass.
// One line per change once kept the event queue full, so no summary printed for 3 h and the first
// anomaly's dump was never closed.
void testLastingBusFaultKeepsSummaries() {
    std::unique_ptr<Rig> rig(new Rig);
    E::SoakPlan p = plan();
    p.summaryS = 1;
    CHECK(rig->soak.begin(p, rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(1500);
    const unsigned summaries = rig->count("SOAK_SUM");
    for (unsigned i = 0; i < 4000; ++i) {
        rig->driver.pending.busErrors = 1;
        rig->turns(1);
    }
    rig->turns(1500); // Past the next summary.
    const unsigned windows = rig->count("SOAK_SUM") - summaries;
    CHECK(windows >= 4);
    const unsigned bus = rig->count("kind=bus");
    CHECK(bus >= 2 && bus <= windows + 1); // The first change, then at most one per window.
    CHECK(rig->has("sig=twaiErrors from=0 to=1 first=0"));
    CHECK(rig->has("twaiErr=4000 "));      // The summary still counts every error.
    CHECK(rig->count(" dump=1 ") == rig->count("SOAK_TEND"));
    CHECK(rig->soak.pressure().eventsFull == 0);
    CHECK(rig->soak.nodeStats(1).stepsOk == rig->soak.nodeStats(1).steps);
    rig->linesContiguous();
}
// A scenario with every record kind, for the parser's grammar check in s2_soak_test.py.
void writeTranscript(const char* path) {
    std::unique_ptr<Rig> rig(new Rig);
    E::SoakPlan full = plan(9, 30, 20, true, true);
    full.summaryS = 2;
    CHECK(rig->soak.begin(full, rig->console.now) == E::SoakAdmission::ACCEPTED);
    rig->turns(1000);
    rig->driver.values[0][0] = 0x8237;
    rig->turns(2000);
    rig->driver.abortIndex = 0x2102;
    rig->turns(2000);
    rig->driver.abortIndex = 0;
    M::Frame emcy = frame(0x82, 8);
    emcy.data[0] = 0x10;
    rig->driver.push(emcy);
    rig->turns(2000);
    rig->driver.push(frame(0x123, 2));
    rig->turns(2000);
    M::Frame beat = frame(0x702, 1);
    beat.data[0] = 0x7f;
    rig->driver.push(beat);
    rig->turns(1000);
    rig->driver.silent[1] = true;
    rig->turns(3000);
    rig->driver.push(frame(0x701, 1));
    rig->turns(3000);
    rig->console.blocked = true;
    rig->driver.push(emcy);
    rig->turns(6000);
    rig->console.blocked = false;
    CHECK(rig->soak.requestStop());
    rig->turns(6000);
    CHECK(!rig->soak.active());
    rig->linesContiguous();
    saveTranscript(path, rig->console.output);
    testFrozenDumps(path);
    testPdoDuringUpload(path);
}
} // namespace

static void testProbeDropRetry() {
    std::unique_ptr<Rig> rig(new Rig);
    auto& fw = rig->firmware;
    auto& app = fw.app();
    E::NodeSupervisorSlot row;
    E::NodeSupervisor supervisor(fw.owner(),rig->services,&row,1,nullptr,0);
    E::SupervisedTransfer worker;
    E::CanRuntimeStatus state;
    state.controllerReady = true;
    uint64_t& now = rig->console.now;
    supervisor.service(state,E::CanRuntimeStats(),now);
    auto policy = *supervisor.policy(0);
    policy.readRetries = 1;
    policy.responseTimeoutUs = 100000;
    policy.retryBackoffUs = 5000;
    CHECK(supervisor.stage(0,policy) && supervisor.apply(0,now,true));
    app.attachTransferSupervisor(supervisor,&worker,1);
    L::ReadTarget target;
    target.channel = *rig->services.channel(0);
    target.nodeGeneration = rig->services.node(0)->route.generation;
    CHECK(app.select(target));
    CHECK(rig->tap.armProbeDrop(fw.owner().controllerEpoch(), now, rig->services.acceptedCorrelation(0)));
    CHECK(!rig->tap.armProbeDrop(fw.owner().controllerEpoch(), now, false));
    CHECK(app.requestProbe(now,now+2000000,L::ReadOptions()));
    for (unsigned i = 0; i < 500 && app.readContext().state == M::ReadState::ACTIVE; ++i) {
        now += 1000;
        rig->driver.deliver();
        rig->tap.trackProbeDrop(app.readContext(),app.pendingRequest(),fw.owner().controllerEpoch(),now,true);
        CHECK(fw.service());
        if (fw.owner().result(app.pendingRequest())) CHECK(app.advanceRead(now));
        supervisor.service(state,E::CanRuntimeStats(),now);
        fw.dispatchAdmitted(); // main.cpp's end of pass: still within the probe's hold.
    }
    const auto& d = rig->tap.probeDrop();
    CHECK(d.phase == E::ProbeDrop::DROPPED && d.serial && d.operation == app.readContext().operation);
    CHECK(d.reply.frame.id == 0x581 && d.reply.frame.data[4] == 0x92 && d.reply.receiveBoundsKnown);
    CHECK(d.handoffTurnUs < d.reply.receivedEarliestUs && d.reply.receivedLatestUs <= d.consumedUs);
    CHECK(app.readContext().state == M::ReadState::SUCCEEDED);
    const auto& report = worker.report();
    CHECK(report.count == 2 && report.attempts[0].id.slot == d.ticket.slot &&
          report.attempts[0].id.generation == d.ticket.generation);
    CHECK(report.attempts[0].outcome == C::SdoOutcome::TIMEOUT && report.attempts[0].evidence == O::EvidenceClass::NO_ANSWER);
    CHECK(report.attempts[1].outcome == C::SdoOutcome::SUCCESS && report.attempts[1].acceptedCorrelation &&
          report.attempts[1].repeatOf.generation == d.ticket.generation);
    CHECK(rig->driver.sent.size() == 3 && rig->driver.sent[0].index == 0x1000 &&
          rig->driver.sent[1].index == 0x1018 && rig->driver.sent[2].index == 0x1000);
    CHECK(!rig->tap.armProbeDrop(d.epoch, now, true));
}

static void testProbeDropPassesOtherTraffic() {
    for (unsigned scenario = 0; scenario < 11; ++scenario) {
        std::unique_ptr<Rig> rig(new Rig);
        auto& tap = rig->tap;
        auto& drv = rig->driver;
        auto shim = tap.driver();
        uint64_t& now = rig->console.now;
        const uint32_t epoch = drv.epoch;
        CHECK(tap.armProbeDrop(epoch,now,true));
        CHECK(tap.probeDrop().acceptedAtArm);
        L::ReadContext read;
        read.state = M::ReadState::ACTIVE;
        read.target.channel = *rig->services.channel(0);
        read.target.nodeGeneration = read.operation = 1;
        read.startedUs = now;
        read.deadlineUs = now + 2000000;
        O::RequestId ticket;
        ticket.owner = &rig->firmware.owner();
        ticket.generation = 1;
        if (scenario == 6) read.kind = L::ReadKind::IDENTITY;
        tap.trackProbeDrop(read,ticket,epoch,now,scenario != 7);
        auto upload = frame(0x601,8);
        upload.data[0] = 0x40; upload.data[2] = 0x10;
        if (scenario == 8) { upload.data[1] = 0x18; upload.data[3] = 1; }
        CHECK(shim.submit(shim.context,upload,29) == E::TwaiSubmit::SENT);
        now += 1000;
        drv.deliver();
        if (scenario == 1) drv.pending.serial++;
        if (scenario == 2) drv.pending.transmitted = false;
        if (scenario == 3) drv.incoming[drv.head].controllerEpoch++;
        if (scenario == 4) drv.incoming[drv.head].receivedEarliestUs = read.startedUs;
        if (scenario == 5) now += 10000000;
        if (scenario == 9) drv.pending.txDone = false;
        if (scenario == 10) drv.incoming[drv.head].frame.data[4] ^= 1;
        auto hb = frame(0x702,1);
        hb.data[0] = 5;
        drv.push(hb);
        auto emcy = frame(0x81,8);
        drv.push(emcy);
        const auto report = shim.events(shim.context);
        CHECK(report.txDone == (scenario != 9) && report.serial == drv.serial + (scenario == 1));
        O::ReceivedFrame out;
        if (scenario) {
            CHECK(shim.receive(shim.context,out,now) && out.frame.id == 0x581);
            CHECK(tap.probeDrop().phase == E::ProbeDrop::EXPIRED);
        }
        CHECK(shim.receive(shim.context,out,now) && out.frame.id == hb.id);
        CHECK(shim.receive(shim.context,out,now) && out.frame.id == emcy.id);
        CHECK(!shim.receive(shim.context,out,now));
        CHECK(scenario || tap.probeDrop().phase == E::ProbeDrop::DROPPED);
    }
}

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--settlement") == 0) {
        testSettledAndRebuiltTrialIdentity();
        testFinishWithOwnedWork();
        std::printf("Soak settlement passed (%u checks)\n", checks);
        return 0;
    }
    if (argc == 3 && std::strcmp(argv[1], "--transcript") == 0) {
        writeTranscript(argv[2]);
        return 0;
    }
    testProbeDropRetry();
    testProbeDropPassesOtherTraffic();
    testParse();
    testRefusalsLeaveNothing();
    testPassiveAndAlternating();
    testReplyBeforeTxReport();
    testPerBindingTimeouts();
    testIdentityAndMonitorsPlan();
    testValueChange();
    testAbortRetainedNotRetried();
    testLocalRefusal();
    testTimeoutStopsOnlyThatNode();
    testRepairParse();
    testTimeoutResyncsAndContinues();
    testShortBudgetNeedsMarkerBudget();
    testShortResponseReachesTheWire();
    testAbsentNode();
    testBootAndEmcy();
    testHeartbeatGapsAndNmt();
    testObservationsBeforeBeginBelongToNoSoak();
    testUnmatchedFrame();
    testPdoDuringUpload();
    testReceiveLossAccounting();
    testSubmissionsBeforeBegin();
    testFrozenDumps();
    testDumpBudget();
    testConsoleBackpressure();
    testHeldOutputLetsAResponseThrough();
    testStopSettlesStartedRead();
    testDurationAndTrialIdentity();
    testSettledAndRebuiltTrialIdentity();
    testBusOffNoRecovery();
    testLastingBusFaultKeepsSummaries();
    std::printf("soak: %u checks\n", checks);
    return 0;
}
