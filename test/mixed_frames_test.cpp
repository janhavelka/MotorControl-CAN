// SPDX-License-Identifier: MIT
// Prompt 63 item 6's S2 bench run (examples/s2_bench/MixedFrames.h) through the real firmware
// assembly, owner raw domain, TWAI adapter and driver tap, against a synthetic one-frame controller.
// Times, replies and faults are test inputs, with no physical claim about any drive.
#include "MixedFrames.h"
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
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

// The reviewed table, written here independently of the implementation.
const uint32_t IDS[E::MIXED_FRAMES] = {0x18040601u, 0x680, 0x681, 0x682, 0x6df};
const bool EXTENDED[E::MIXED_FRAMES] = {true, false, false, false, false};
const uint8_t PAYLOAD[8] = {0x40, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00};

M::Frame frame(uint32_t id, uint8_t count, uint8_t first = 0) {
    M::Frame value;
    value.id = id;
    value.dlc = value.payloadLength = count;
    if (count)
        value.data[0] = first;
    return value;
}
struct Console {
    uint64_t now = 1000000;
    static bool clock(void* context, uint64_t& out) {
        out = static_cast<Console*>(context)->now;
        return true;
    }
    static bool write(void*, uint8_t) { return true; }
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
// A one-frame controller that takes any frame, reports each one a turn later, and plays scripted
// received frames after the report of a given submission.
struct Driver {
    struct Scripted {
        unsigned after; // Submission index whose report releases the frame.
        M::Frame frame;
    };
    Console* console = nullptr;
    E::TwaiEvents pending;
    O::ReceivedFrame incoming[16];
    unsigned head = 0, count = 0;
    std::vector<M::Frame> sent;
    std::vector<Scripted> script;
    uint32_t epoch = 0, serial = 0;
    bool live = false, active = false;
    int failAt = -1;    // Submission whose final report says not transmitted.
    bool hold = false;  // Withhold final reports, as a controller retransmitting without ACK would.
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
        d.sent.push_back(value);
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
        if (!d.count || d.incoming[d.head].receivedLatestUs > cutoffUs)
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
    void push(const M::Frame& value) {
        CHECK(count < 16);
        O::ReceivedFrame& next = incoming[(head + count++) % 16];
        next.frame = value;
        next.controllerEpoch = epoch;
        next.receiveBoundsKnown = true;
        next.receivedEarliestUs = console->now - 400;
        next.receivedLatestUs = console->now - 100;
    }
    void deliver() {
        if (!active || hold)
            return;
        const unsigned index = unsigned(sent.size() - 1);
        pending.txDone = true;
        pending.transmitted = int(index) != failAt;
        pending.serial = serial;
        active = false;
        for (const Scripted& s : script)
            if (s.after == index)
                push(s.frame);
    }
};
// The bench's allocator for the run's block: counts every request, can refuse, and on release poisons the
// block and keeps it until the end of the test, so that any later use of a released run reads garbage.
struct TestHeap {
    bool refuse = false;
    unsigned requests = 0, grants = 0, releases = 0;
    size_t size = 0, alignment = 0;
    void* lastGranted = nullptr;
    void* lastReleased = nullptr;
    std::vector<void*> blocks;
    E::BenchAllocator allocator;
    TestHeap() {
        allocator.context = this;
        allocator.allocate = [](void* context, size_t alignment, size_t size) -> void* {
            TestHeap& heap = *static_cast<TestHeap*>(context);
            ++heap.requests;
            heap.size = size;
            heap.alignment = alignment;
            if (heap.refuse)
                return nullptr;
            CHECK(alignment && alignment <= alignof(std::max_align_t));
            void* memory = ::operator new(size);
            heap.blocks.push_back(memory);
            heap.lastGranted = memory;
            ++heap.grants;
            return memory;
        };
        allocator.release = [](void* context, void* memory) {
            TestHeap& heap = *static_cast<TestHeap*>(context);
            CHECK(memory == heap.lastGranted && memory != heap.lastReleased); // The block granted, once.
            std::memset(memory, 0xa5, heap.size);
            heap.lastReleased = memory;
            ++heap.releases;
        };
    }
    TestHeap(const TestHeap&) = delete;
    TestHeap& operator=(const TestHeap&) = delete;
    ~TestHeap() {
        for (void* memory : blocks)
            ::operator delete(memory);
    }
    unsigned live() const { return grants - releases; }
};
struct Rig {
    TestHeap heap; // First, so that it outlives everything that could borrow a run's block.
    C::SdoClient services;
    Console console;
    Driver driver;
    E::SoakTwaiTap tap;
    E::AcquisitionRecord acquisitionStorage;
    E::FirmwareProbe firmware;
    E::MixedFrames mixed;
    // main.cpp's path: the run in a block allocated at `f` and freed after the run, held in block.
    bool lazy = false;
    E::MixedRun* block = nullptr;
    bool consoleBusy = false; // As main.cpp with a retained response or an earlier line: none taken.
    std::vector<std::string> lines;
    // emcy1: node 1's configured EMCY identifier, to stand for a fixture whose configuration claims a frame.
    explicit Rig(bool routes = true, uint32_t emcy1 = 0x81)
        : tap(driver.callbacks()), firmware(services, tap.driver(), console.callbacks(), &acquisitionStorage),
          mixed(firmware, tap) {
        driver.console = &console;
        E::FirmwareConfig config;
        config.configured = true;
        config.controller.txPin = 17;
        config.controller.rxPin = 16;
        config.controller.bitrate = 1000000;
        config.controller.sdkTxQueueDepth = 1;
        config.controller.rxQueueDepth = 16;
        CHECK(firmware.begin(config));
        for (unsigned node = 1; routes && node <= 2; ++node) {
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
            route.emcyId = node == 1 ? emcy1 : 0x80 + node;
            CHECK(services.configureNetwork(uint8_t(node - 1), route, C::NetworkObserver(), console.now));
        }
        turns(3);
    }
    // One bench pass in main.cpp's order: firmware turn, the run's service, one line, end of pass.
    void turn() {
        console.now += 1000;
        driver.deliver();
        firmware.service();
        if (lazy) {
            E::serviceMixedRun(block, heap.allocator, console.now);
            if (!consoleBusy && E::takeMixedLine(block))
                take(block->line);
        } else {
            mixed.service(console.now);
            char text[E::MIXED_LINE_BYTES];
            CHECK(!mixed.takeLine(text, sizeof text - 1)); // Too small: refused, nothing taken.
            if (mixed.takeLine(text, sizeof text))
                take(text);
        }
        firmware.dispatchAdmitted();
    }
    void take(const char* text) {
        const size_t size = std::strlen(text);
        CHECK(size > 0 && size < E::MIXED_LINE_BYTES && text[size - 1] == '\n');
        CHECK(std::strncmp(text, "MIXED ", 6) == 0);
        lines.push_back(text);
    }
    void turns(unsigned count) {
        for (unsigned i = 0; i < count; ++i)
            turn();
    }
    bool active() const { return lazy ? E::mixedRunActive(block) : mixed.active(); }
    // main.cpp's `f` after its own refusals, on the lazy path.
    const char* begin(uint32_t& claimed) {
        return E::beginMixedRun(block, firmware, tap, heap.allocator, console.now, claimed);
    }
    // Until the end line has been taken, bounded well above five 200 ms windows of 1 ms passes.
    void run() {
        for (unsigned i = 0; i < 5000 && active(); ++i)
            turn();
        CHECK(!active());
        turns(5);
    }
    size_t find(const std::string& prefix, size_t from = 0) const {
        for (size_t i = from; i < lines.size(); ++i)
            if (lines[i].compare(0, prefix.size(), prefix) == 0)
                return i;
        return std::string::npos;
    }
    const std::string& line(const std::string& prefix) const {
        const size_t at = find(prefix);
        CHECK(at != std::string::npos);
        return lines[at];
    }
    bool has(const std::string& prefix, const std::string& part) const {
        const size_t at = find(prefix);
        return at != std::string::npos && lines[at].find(part) != std::string::npos;
    }
};

bool starts(const std::string& text, const std::string& prefix) {
    return text.compare(0, prefix.size(), prefix) == 0;
}
bool sentReviewed(const M::Frame& f, unsigned index) {
    return f.id == IDS[index] && f.extended == EXTENDED[index] && !f.rtr && f.dlc == 8 &&
           f.payloadLength == 8 && std::memcmp(f.data, PAYLOAD, 8) == 0;
}

void testTable() {
    const O::IdentifierPlan plan = E::mixedPlan();
    CHECK(O::validateIdentifierPlan(plan));
    CHECK(!plan.exclusive && !plan.formatBlind);
    for (unsigned i = 0; i < E::MIXED_FRAMES; ++i) {
        M::Frame f;
        CHECK(E::mixedFrame(i, f));
        CHECK(sentReviewed(f, i));
        CHECK(M::validateFrame(f));
        CHECK(O::matchesIdentifier(plan, f.id, f.extended));
        CHECK(f.id != 0); // Never the NMT identifier; and 0x40 is no NMT command specifier.
    }
    M::Frame past;
    CHECK(!E::mixedFrame(E::MIXED_FRAMES, past));
    // The 29-bit frame reads as node 1's SDO request under either format-blind interpretation.
    CHECK((IDS[0] >> 18) == 0x601 && (IDS[0] & 0x7ff) == 0x601);
    // The plan covers exactly the reviewed frames: no other standard identifier, no neighbour.
    unsigned standard = 0;
    for (uint32_t id = 0; id <= 0x7ff; ++id)
        if (O::matchesIdentifier(plan, id, false)) {
            ++standard;
            CHECK(id == 0x680 || id == 0x681 || id == 0x682 || id == 0x6df);
        }
    CHECK(standard == 4);
    CHECK(!O::matchesIdentifier(plan, 0x18040600u, true) && !O::matchesIdentifier(plan, 0x18040602u, true));
    CHECK(!O::matchesIdentifier(plan, 0x601, true) && !O::matchesIdentifier(plan, 0x680, true));
    // The fixture review: both nodes' EDS defaults and heartbeats, standard, disjoint from the plan.
    O::IdentifierRange reviewed[E::MIXED_REVIEWED];
    CHECK(E::mixedReviewedIds(reviewed) == E::MIXED_REVIEWED);
    const uint32_t expected[] = {0x081, 0x181, 0x201, 0x281, 0x301, 0x381, 0x401, 0x481, 0x501, 0x581, 0x601, 0x701,
                                 0x082, 0x182, 0x202, 0x282, 0x302, 0x382, 0x402, 0x482, 0x502, 0x582, 0x602, 0x702};
    static_assert(sizeof expected / sizeof expected[0] == E::MIXED_REVIEWED, "Two nodes of twelve");
    for (unsigned i = 0; i < E::MIXED_REVIEWED; ++i) {
        CHECK(reviewed[i].first == expected[i] && reviewed[i].last == expected[i]);
        CHECK(!reviewed[i].extended && !reviewed[i].broadcast);
        CHECK(!O::overlapsIdentifierPlan(plan, reviewed[i]));
    }
}

void checkOrder(const Rig& rig, unsigned frames) {
    // begin, before counters, bus, nodes; per frame its line and window; after; end.
    const char* const head[] = {"MIXED begin ", "MIXED counters at=before ", "MIXED bus at=before read=",
                                "MIXED node=1 at=before ", "MIXED node=2 at=before "};
    size_t at = 0;
    for (const char* prefix : head)
        CHECK(rig.lines[at++].compare(0, std::strlen(prefix), prefix) == 0);
    for (unsigned i = 0; i < frames; ++i) {
        const std::string frame = "MIXED frame=" + std::to_string(i) + " ";
        const std::string window = "MIXED window frame=" + std::to_string(i) + " ";
        CHECK(rig.lines[at++].compare(0, frame.size(), frame) == 0);
        CHECK(rig.lines[at++].compare(0, window.size(), window) == 0);
        while (rig.lines[at].compare(0, 9, "MIXED rx ") == 0)
            ++at;
    }
    const char* const tail[] = {"MIXED counters at=after ", "MIXED bus at=after read=", "MIXED node=1 at=after ",
                                "MIXED node=2 at=after ", "MIXED end "};
    for (const char* prefix : tail) {
        // Unsent frames print only their frame line.
        while (rig.lines[at].compare(0, 12, "MIXED frame=") == 0)
            ++at;
        CHECK(rig.lines[at++].compare(0, std::strlen(prefix), prefix) == 0);
    }
}

void testObserved() {
    Rig rig;
    CHECK(rig.mixed.begin(rig.console.now) == nullptr);
    CHECK(rig.mixed.active() && !rig.mixed.holding());
    CHECK(std::strcmp(rig.mixed.begin(rig.console.now), "active") == 0);
    rig.run();
    CHECK(rig.driver.sent.size() == size_t(E::MIXED_FRAMES));
    for (unsigned i = 0; i < E::MIXED_FRAMES; ++i)
        CHECK(sentReviewed(rig.driver.sent[i], i));
    CHECK(rig.lines.size() == 20);
    checkOrder(rig, E::MIXED_FRAMES);
    CHECK(rig.line("MIXED begin ").find("frames=5 plan=shared ranges=3 review=20261205 reviewed=24 windowUs=200000 "
                                        "deadlineUs=100000 t=") != std::string::npos);
    CHECK(rig.has("MIXED frame=0 ", "MIXED frame=0 id=18040601 ext=1 dlc=8 data=4000100000000000 admission=accepted "));
    CHECK(rig.has("MIXED frame=4 ", "MIXED frame=4 id=6df ext=0 dlc=8 data=4000100000000000 admission=accepted "));
    for (unsigned i = 0; i < E::MIXED_FRAMES; ++i) {
        const std::string prefix = "MIXED frame=" + std::to_string(i) + " ";
        CHECK(rig.has(prefix, " outcome=local-tx "));
        CHECK(rig.has(prefix, " handed=1 enqueued=1 "));
        CHECK(rig.has(prefix, " retired=1 "));
        CHECK(rig.has(prefix, " unsent=0 report=1 transmitted=1 "));
        CHECK(rig.has(prefix, " sdk=sent "));
        CHECK(rig.has(prefix, " released=1\n"));
        CHECK(rig.has("MIXED window frame=" + std::to_string(i) + " ",
                      " sdo1=0 sdo2=0 emcy1=0 emcy2=0 boot=0 heartbeats=0 raw=0 other=0\n"));
    }
    // Each window lasts at least its 200 ms after the frame's terminal.
    const std::string& window = rig.line("MIXED window frame=2 ");
    const unsigned long long from = std::strtoull(window.c_str() + window.find(" from=") + 6, nullptr, 10);
    const unsigned long long end = std::strtoull(window.c_str() + window.find(" end=") + 5, nullptr, 10);
    CHECK(end >= from + E::MIXED_WINDOW_US);
    CHECK(rig.has("MIXED node=1 at=before ", " configured=1 "));
    CHECK(rig.has("MIXED end ", "MIXED end verdict=observed frames=5 sent=5 transmitted=5 released=5 deactivated=1 "
                                "replies=0 emcy=0 bootUps=0 raw=0 seen=0 seenLost=0 ringDropped=0 controller=0 "
                                "stale=0 otherTx=0 quiet=1 t="));
    CHECK(rig.has("MIXED end ", "; observation only, no qualification\n"));
    CHECK(rig.find("MIXED released ") == std::string::npos);
    CHECK(!rig.mixed.active() && !rig.mixed.holding());
    // The domain is gone and the CANopen configuration unlocked: the same boot runs it again.
    const O::OwnerResources r = rig.firmware.owner().resources();
    CHECK(!r.queued && !r.active && !r.retained);
    rig.lines.clear();
    CHECK(rig.mixed.begin(rig.console.now) == nullptr);
    rig.run();
    CHECK(rig.driver.sent.size() == 2 * E::MIXED_FRAMES);
    CHECK(rig.has("MIXED end ", "verdict=observed "));
}

void testReplies() {
    Rig rig;
    // After the 29-bit frame: node 1's SDO response, its EMCY and heartbeat, a foreign frame on a plan
    // identifier and an unrelated frame. After the 0x681 frame: node 2's SDO response.
    M::Frame reply = frame(0x581, 8, 0x43);
    reply.data[1] = 0x00;
    reply.data[2] = 0x10;
    rig.driver.script.push_back({0, reply});
    rig.driver.script.push_back({0, frame(0x081, 8, 0x00)});
    rig.driver.script.push_back({0, frame(0x701, 1, 0x05)});
    rig.driver.script.push_back({0, frame(0x680, 2, 0x11)});
    rig.driver.script.push_back({0, frame(0x123, 0)});
    rig.driver.script.push_back({2, frame(0x582, 8, 0x80)});
    CHECK(rig.mixed.begin(rig.console.now) == nullptr);
    rig.run();
    CHECK(rig.driver.sent.size() == size_t(E::MIXED_FRAMES));
    checkOrder(rig, E::MIXED_FRAMES);
    CHECK(rig.has("MIXED window frame=0 ", " sdo1=1 sdo2=0 emcy1=1 emcy2=0 boot=0 heartbeats=1 raw=1 other=1\n"));
    CHECK(rig.has("MIXED window frame=2 ", " sdo1=0 sdo2=1 emcy1=0 emcy2=0 boot=0 heartbeats=0 raw=0 other=0\n"));
    // Listed in arrival order inside their frame's lines: the SDO response, the EMCY, the plan frame.
    const size_t window0 = rig.find("MIXED window frame=0 ");
    CHECK(starts(rig.lines[window0 + 1], "MIXED rx frame=0 why=sdo1 id=581 ext=0 rtr=0 "));
    CHECK(rig.lines[window0 + 1].find(" dlc=8 data=4300100000000000 exact=0 t=0 bounds=1 lo=") != std::string::npos);
    CHECK(starts(rig.lines[window0 + 2], "MIXED rx frame=0 why=emcy1 id=81 ext=0 rtr=0 "));
    CHECK(starts(rig.lines[window0 + 3], "MIXED rx frame=0 why=plan id=680 ext=0 rtr=0 dlc=2 data=1100 "));
    CHECK(starts(rig.lines[window0 + 4], "MIXED frame=1 "));
    CHECK(rig.has("MIXED rx frame=2 ", "MIXED rx frame=2 why=sdo2 id=582 "));
    CHECK(rig.has("MIXED node=1 at=after ", " emcy=1 "));
    CHECK(rig.has("MIXED end ", "MIXED end verdict=observed frames=5 sent=5 transmitted=5 released=5 deactivated=1 "
                                "replies=2 emcy=1 bootUps=0 raw=1 seen=4 seenLost=0 ringDropped=0 controller=0 "));
    CHECK(rig.has("MIXED end ", " quiet=0 "));
}

void testBootUpInvalidates() {
    Rig rig;
    // Node 2 boots after the first frame: the owner withdraws the shared review, so nothing more is sent.
    rig.driver.script.push_back({0, frame(0x702, 1, 0x00)});
    CHECK(rig.mixed.begin(rig.console.now) == nullptr);
    rig.run();
    CHECK(rig.driver.sent.size() == 1 && sentReviewed(rig.driver.sent[0], 0));
    checkOrder(rig, 2);
    CHECK(rig.has("MIXED window frame=0 ", " boot=1 "));
    CHECK(rig.has("MIXED rx frame=0 ", "MIXED rx frame=0 why=boot2 id=702 ext=0 rtr=0 dlc=1 data=00 "));
    CHECK(rig.has("MIXED frame=1 ", "MIXED frame=1 id=680 ext=0 dlc=8 data=4000100000000000 admission=inhibited\n"));
    CHECK(rig.find("MIXED window frame=1 ") != std::string::npos);
    for (unsigned i = 2; i < E::MIXED_FRAMES; ++i)
        CHECK(rig.has("MIXED frame=" + std::to_string(i) + " ", " admission=skipped\n"));
    CHECK(rig.has("MIXED end ", "MIXED end verdict=incomplete frames=5 sent=1 transmitted=1 released=1 deactivated=1 "
                                "replies=0 emcy=0 bootUps=1 "));
    CHECK(!rig.mixed.holding());
    CHECK(rig.mixed.begin(rig.console.now) == nullptr); // A new review starts current again.
    rig.lines.clear();
    rig.run();
    CHECK(rig.has("MIXED end ", "verdict=observed "));
}

void testTransmitFailure() {
    Rig rig;
    rig.driver.failAt = 1;
    CHECK(rig.mixed.begin(rig.console.now) == nullptr);
    rig.run();
    CHECK(rig.driver.sent.size() == 2); // No retry and no later frame.
    CHECK(rig.has("MIXED frame=1 ", " outcome=failed "));
    CHECK(rig.has("MIXED frame=1 ", " report=1 transmitted=0 "));
    CHECK(rig.has("MIXED frame=1 ", " released=1\n"));
    CHECK(rig.has("MIXED frame=2 ", " admission=skipped\n"));
    CHECK(rig.find("MIXED window frame=2 ") == std::string::npos);
    CHECK(rig.has("MIXED end ",
                  "MIXED end verdict=incomplete frames=5 sent=2 transmitted=1 released=2 deactivated=1 "));
    CHECK(!rig.mixed.holding());
}

void testHeld() {
    Rig rig;
    rig.driver.hold = true; // The first frame gets no final report: it stays possibly sent.
    CHECK(rig.mixed.begin(rig.console.now) == nullptr);
    rig.run();
    CHECK(rig.driver.sent.size() == 1);
    CHECK(rig.has("MIXED frame=0 ", " outcome=deadline "));
    CHECK(rig.has("MIXED frame=0 ", " retired=0 "));
    CHECK(rig.has("MIXED frame=0 ", " released=0\n"));
    CHECK(rig.has("MIXED end ",
                  "MIXED end verdict=incomplete frames=5 sent=1 transmitted=0 released=0 deactivated=0 "));
    CHECK(rig.mixed.holding() && !rig.mixed.active());
    CHECK(std::strcmp(rig.mixed.begin(rig.console.now), "held") == 0);
    CHECK(rig.find("MIXED released ") == std::string::npos);
    // The late final report retires the frame; the domain is released and said so once.
    rig.driver.hold = false;
    rig.turns(10);
    CHECK(!rig.mixed.holding());
    CHECK(rig.find("MIXED released ") != std::string::npos);
    CHECK(rig.has("MIXED released ", "; raw domain deactivated, CANopen configuration unlocked\n"));
    CHECK(rig.find("MIXED released ") == rig.lines.size() - 1);
    rig.lines.clear();
    CHECK(rig.mixed.begin(rig.console.now) == nullptr);
    rig.run();
    CHECK(rig.has("MIXED end ", "deactivated=1 "));
}

void testRefusals() {
    {
        Rig rig(false);
        CHECK(std::strcmp(rig.mixed.begin(rig.console.now), "route") == 0);
        CHECK(!rig.mixed.active());
    }
    {
        Rig rig(true, 0x681); // Node 1's EMCY configured on a planned identifier.
        CHECK(std::strcmp(rig.mixed.begin(rig.console.now), "claimed") == 0);
        CHECK(rig.mixed.claimedId() == 0x681);
    }
    {
        Rig rig;
        rig.tap.closeTransmit();
        CHECK(std::strcmp(rig.mixed.begin(rig.console.now), "transmit-gate") == 0);
        rig.tap.openTransmit();
        // Another raw domain is active: the owner refuses the activation, which is reported, not bypassed.
        O::IdentifierPlan other;
        other.ranges[0].first = other.ranges[0].last = 0x690;
        other.count = 1;
        O::RawDomainCallbacks callbacks;
        int context = 0;
        callbacks.context = &context;
        callbacks.receive = [](void*, const O::ReceivedFrame&, uint64_t) {};
        callbacks.controller = [](void*, C::ControllerState, uint32_t, uint64_t) {};
        CHECK(rig.firmware.owner().activateRawDomain(other, callbacks, rig.console.now, nullptr, 0, 1));
        CHECK(std::strcmp(rig.mixed.begin(rig.console.now), "owner") == 0);
        CHECK(!rig.mixed.active());
        CHECK(rig.firmware.owner().deactivateRawDomain(rig.console.now));
        rig.turns(5);
        CHECK(rig.driver.sent.empty() && rig.lines.empty());
        CHECK(rig.mixed.begin(rig.console.now) == nullptr);
        rig.run();
        CHECK(rig.has("MIXED end ", "verdict=observed "));
    }
}

// main.cpp's storage: no block, and so no static run state, until `f`; a block that does not fit is
// the refusal "memory" with nothing activated or sent.
void testRunMemoryRefusal() {
    Rig rig;
    rig.lazy = true;
    uint32_t claimed = 0;
    CHECK(rig.block == nullptr && rig.heap.requests == 0);
    rig.turns(5); // Servicing and taking lines with no run is a no-op.
    CHECK(rig.heap.requests == 0 && rig.lines.empty());
    rig.heap.refuse = true;
    CHECK(std::strcmp(rig.begin(claimed), "memory") == 0);
    CHECK(rig.block == nullptr && rig.heap.requests == 1 && rig.heap.grants == 0);
    CHECK(rig.heap.size == E::mixedRunBytes() && E::mixedRunBytes() == sizeof(E::MixedRun));
    CHECK(rig.heap.alignment == alignof(E::MixedRun));
    CHECK(!E::mixedRunActive(rig.block) && !E::mixedRunHolding(rig.block));
    rig.turns(5);
    CHECK(rig.driver.sent.empty() && rig.lines.empty());
    // An allocator without release cannot return the block, so it is refused before any request.
    E::BenchAllocator noRelease = rig.heap.allocator;
    noRelease.release = nullptr;
    CHECK(std::strcmp(E::beginMixedRun(rig.block, rig.firmware, rig.tap, noRelease, rig.console.now, claimed),
                      "memory") == 0);
    CHECK(rig.block == nullptr && rig.heap.requests == 1);
    // Nothing was left active: with memory the same bench starts and completes the run.
    rig.heap.refuse = false;
    CHECK(rig.begin(claimed) == nullptr);
    CHECK(rig.block != nullptr && rig.heap.grants == 1);
    rig.run();
    CHECK(rig.has("MIXED end ", "verdict=observed "));
}

// A fresh block refused by the run's own preconditions goes back at once.
void testRunRefusalFreesBlock() {
    {
        Rig rig(false);
        rig.lazy = true;
        uint32_t claimed = 0;
        CHECK(std::strcmp(rig.begin(claimed), "route") == 0);
        CHECK(rig.block == nullptr && rig.heap.grants == 1 && rig.heap.releases == 1);
    }
    {
        Rig rig(true, 0x681);
        rig.lazy = true;
        uint32_t claimed = 0;
        CHECK(std::strcmp(rig.begin(claimed), "claimed") == 0);
        CHECK(claimed == 0x681);
        CHECK(rig.block == nullptr && rig.heap.live() == 0);
        rig.turns(5);
        CHECK(rig.driver.sent.empty() && rig.lines.empty());
    }
}

// The block stays through the whole run, its end line included, and is freed on the next pass after
// the end line was taken, with the domain deactivated; the next `f` allocates a new one.
void testRunFreedAfterRun() {
    Rig rig;
    rig.lazy = true;
    uint32_t claimed = 0;
    CHECK(rig.begin(claimed) == nullptr);
    E::MixedRun* const first = rig.block;
    CHECK(first != nullptr && rig.heap.grants == 1);
    for (unsigned i = 0; i < 5000 && rig.active(); ++i) {
        rig.turn();
        CHECK(rig.block == first && rig.heap.releases == 0);
        if (rig.active() && i == 10) {
            // An active run keeps its block and refuses a second one.
            CHECK(std::strcmp(rig.begin(claimed), "active") == 0);
            CHECK(rig.block == first && rig.heap.requests == 1);
        }
    }
    CHECK(!rig.active() && rig.block == first && rig.heap.releases == 0);
    CHECK(starts(rig.lines.back(), "MIXED end verdict=observed "));
    CHECK(rig.has("MIXED end ", " deactivated=1 "));
    rig.turn(); // The service after the end line frees the block.
    CHECK(rig.block == nullptr && rig.heap.releases == 1 && rig.heap.lastReleased == first);
    CHECK(starts(rig.lines.back(), "MIXED end "));
    const size_t lines = rig.lines.size();
    rig.turns(5);
    CHECK(rig.lines.size() == lines && rig.heap.live() == 0);
    // The domain was deactivated before the free: another domain activates, then the next run.
    O::IdentifierPlan other;
    other.ranges[0].first = other.ranges[0].last = 0x690;
    other.count = 1;
    O::RawDomainCallbacks callbacks;
    int context = 0;
    callbacks.context = &context;
    callbacks.receive = [](void*, const O::ReceivedFrame&, uint64_t) {};
    callbacks.controller = [](void*, C::ControllerState, uint32_t, uint64_t) {};
    CHECK(rig.firmware.owner().activateRawDomain(other, callbacks, rig.console.now, nullptr, 0, 1));
    CHECK(rig.firmware.owner().deactivateRawDomain(rig.console.now));
    rig.turns(5);
    rig.lines.clear();
    CHECK(rig.begin(claimed) == nullptr);
    CHECK(rig.block != nullptr && rig.heap.grants == 2);
    rig.run();
    CHECK(rig.has("MIXED end ", "verdict=observed "));
    CHECK(rig.block == nullptr && rig.heap.releases == 2);
}

// A held domain keeps the block, with its raw result, through any number of passes and a refused `f`;
// it is freed only on the pass after the late report released it and the released line was taken.
void testRunHeldFreedAfterRelease() {
    Rig rig;
    rig.lazy = true;
    rig.driver.hold = true;
    uint32_t claimed = 0;
    CHECK(rig.begin(claimed) == nullptr);
    E::MixedRun* const held = rig.block;
    rig.run();
    CHECK(rig.has("MIXED end ", " deactivated=0 "));
    CHECK(E::mixedRunHolding(rig.block) && !E::mixedRunActive(rig.block));
    rig.turns(100);
    CHECK(rig.block == held && rig.heap.releases == 0);
    CHECK(std::strcmp(rig.begin(claimed), "held") == 0);
    CHECK(rig.block == held && rig.heap.requests == 1);
    // The late report releases the domain while the console takes no line: the block waits for the line.
    rig.consoleBusy = true;
    rig.driver.hold = false;
    for (unsigned i = 0; i < 100 && E::mixedRunHolding(rig.block); ++i)
        rig.turn();
    CHECK(!E::mixedRunHolding(rig.block));
    rig.turns(20);
    CHECK(rig.block == held && rig.heap.releases == 0 && rig.find("MIXED released ") == std::string::npos);
    rig.consoleBusy = false;
    for (unsigned i = 0; i < 100 && rig.find("MIXED released ") == std::string::npos; ++i) {
        CHECK(rig.block == held && rig.heap.releases == 0);
        rig.turn();
    }
    CHECK(rig.find("MIXED released ") == rig.lines.size() - 1);
    CHECK(!E::mixedRunHolding(rig.block));
    CHECK(rig.block == held && rig.heap.releases == 0); // Its line was taken in this pass.
    rig.turn(); // The service of the next pass frees it.
    CHECK(rig.block == nullptr && rig.heap.releases == 1 && rig.heap.lastReleased == held);
    rig.lines.clear();
    CHECK(rig.begin(claimed) == nullptr);
    CHECK(rig.heap.grants == 2);
    rig.run();
    CHECK(rig.has("MIXED end ", "deactivated=1 "));
}

// A run that has deactivated its domain while the console took no line keeps its block until its lines,
// the end line last, have been taken.
void testRunWaitsForLines() {
    Rig rig;
    rig.lazy = true;
    rig.consoleBusy = true;
    uint32_t claimed = 0;
    CHECK(rig.begin(claimed) == nullptr);
    E::MixedRun* const first = rig.block;
    rig.turns(3000); // Well past five windows and the release.
    CHECK(rig.driver.sent.size() == size_t(E::MIXED_FRAMES));
    CHECK(rig.active() && rig.block == first && rig.heap.releases == 0 && rig.lines.empty());
    rig.consoleBusy = false;
    rig.run();
    CHECK(rig.has("MIXED end ", "verdict=observed "));
    CHECK(rig.block == nullptr && rig.heap.releases == 1 && rig.heap.lastReleased == first);
}

// A finished run whose block the service has not freed yet is freed by the next `f` before it allocates.
void testRunFinishedFreedByBegin() {
    Rig rig;
    rig.lazy = true;
    uint32_t claimed = 0;
    CHECK(rig.begin(claimed) == nullptr);
    E::MixedRun* const first = rig.block;
    for (unsigned i = 0; i < 5000 && rig.active(); ++i)
        rig.turn();
    CHECK(rig.block == first && first->frames.finished());
    rig.lines.clear();
    CHECK(rig.begin(claimed) == nullptr);
    CHECK(rig.heap.releases == 1 && rig.heap.lastReleased == first && rig.heap.grants == 2);
    CHECK(rig.block != nullptr);
    rig.run();
    CHECK(rig.has("MIXED end ", "verdict=observed "));
}
} // namespace

int main() {
    testTable();
    testObserved();
    testReplies();
    testBootUpInvalidates();
    testTransmitFailure();
    testHeld();
    testRefusals();
    testRunMemoryRefusal();
    testRunRefusalFreesBlock();
    testRunFreedAfterRun();
    testRunHeldFreedAfterRelease();
    testRunWaitsForLines();
    testRunFinishedFreedByBegin();
    std::printf("mixed_frames: %u checks passed\n", checks);
    return 0;
}
