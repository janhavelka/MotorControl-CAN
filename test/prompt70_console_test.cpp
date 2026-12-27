// SPDX-License-Identifier: MIT
// Synthetic transport and storage, exercising the real runtime/console routes.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); std::abort(); } } while (false)
#include "CanRuntimeMotion.h"
#include "HeadlessJob.h"
#include "RuntimeNodeTable.h"
#include "StartupChecks.h"
#include "support/OwnerRig.h"

namespace {
namespace E = MotorControlCANExample;
namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
namespace L = M::LICHUAN_C;
namespace O = MotorControlCANOwner;
struct Wire : OwnerRig::WireBase {
    uint64_t now = 0;
    unsigned uploads = 0;
    static bool transmit(void* context, const M::Frame& request, O::TransportTxId id, uint32_t epoch) {
        auto& self = *static_cast<Wire*>(static_cast<OwnerRig::WireBase*>(context));
        CHECK(request.id == 0x601 || request.id == 0x602);
        CHECK(request.dlc == 8 && !request.rtr && !request.extended && request.data[0] == 0x40);
        CHECK(OwnerRig::WireBase::transmit(context, request, id, epoch));
        ++self.uploads;
        const unsigned node = request.id - 0x600;
        const uint16_t index = uint16_t(request.data[1]) | (uint16_t(request.data[2]) << 8);
        const uint8_t sub = request.data[3];
        const auto identity = L::measuredIdentity();
        uint8_t size = 4;
        uint32_t raw = 0;
        switch (index) {
        case 0x1000: raw = identity.deviceType; break;
        case 0x1005: raw = 0x80; break;
        case 0x1009: size = 1; raw = identity.hardwareVersion; break;
        case 0x100a: size = 1; raw = identity.softwareVersion; break;
        case 0x1014: raw = 0x80 + node; break;
        case 0x1017: size = 2; break; // Already powered, silent heartbeat disabled.
        case 0x1018:
            CHECK(sub <= 3);
            if (sub == 0) { size = 1; raw = 3; }
            else if (sub == 1) raw = identity.vendorId;
            else if (sub == 2) raw = identity.productCode;
            else raw = identity.revision;
            break;
        case 0x1200:
            CHECK(sub <= 2);
            if (sub == 0) { size = 1; raw = 2; }
            else raw = (sub == 1 ? 0x600 : 0x580) + node;
            break;
        case 0x1600: {
            const uint32_t mapping[] = {4, 0x60400010, 0x60600008, 0x60980008, 0x607a0020};
            CHECK(sub <= 4);
            size = sub ? 4 : 1;
            raw = mapping[sub];
            break;
        }
        case 0x1a00: {
            const uint32_t mapping[] = {3, 0x60410010, 0x60610008, 0x60640020, 0};
            CHECK(sub <= 4);
            size = sub ? 4 : 1;
            raw = mapping[sub];
            break;
        }
        case 0x1601: case 0x1602: case 0x1603:
        case 0x1a01: case 0x1a02: case 0x1a03:
            CHECK(sub <= 4);
            size = sub ? 4 : 1;
            break;
        case 0x2000: size = 2; raw = identity.modelCode; break;
        case 0x2001: size = 2; raw = identity.firmwareCode; break;
        case 0x2100: size = 2; raw = 0x0011; break;
        case 0x2101: case 0x2102: size = 2; break;
        case 0x2400:
            CHECK(sub <= 8);
            size = 2;
            if (!sub) raw = 0x10;
            else if (sub >= 2 && sub <= 4) raw = sub - 1;
            break;
        case 0x6041: size = 2; raw = 0x8031; break;
        case 0x6061: size = 1; break;
        case 0x6081: case 0x6083: case 0x6084: raw = 100; break;
        default: CHECK(false);
        }
        auto reply = OwnerRig::frame(0x580 + node, 8);
        reply.data[0] = size == 1 ? 0x4f : size == 2 ? 0x4b : 0x43;
        reply.data[1] = request.data[1];
        reply.data[2] = request.data[2];
        reply.data[3] = sub;
        for (unsigned i = 0; i < 4; ++i) reply.data[4 + i] = uint8_t(raw >> (8 * i));
        self.push(reply, self.now, epoch);
        return true;
    }
    O::Transport transport() {
        auto t = plumbing();
        t.transmit = transmit;
        return t;
    }
    void compact() {
        if (rxRead != rxWrite || reportRead != reportWrite) return;
        for (unsigned i = 0; i < sentCount; ++i)
            if (pending[i]) return;
        sentCount = rxRead = rxWrite = reportRead = reportWrite = 0;
    }
};
struct Storage {
    uint8_t blobs[2][E::AXIS_SETTINGS_RECORD_SIZE] = {};
    size_t sizes[2] = {};
    unsigned settingsWrites = 0, eventWrites = 0;
    E::AxisSettingsStorage settings() {
        E::AxisSettingsStorage hooks;
        hooks.context = this;
        hooks.read = [](void* p, uint8_t slot, uint8_t* bytes, size_t capacity, size_t& size) {
            auto& self = *static_cast<Storage*>(p);
            CHECK(slot < 2 && capacity >= E::AXIS_SETTINGS_RECORD_SIZE);
            if (!self.sizes[slot]) return E::RecordStoreStatus::NOT_FOUND;
            size = self.sizes[slot];
            std::memcpy(bytes, self.blobs[slot], size);
            return E::RecordStoreStatus::OK;
        };
        hooks.write = [](void* p, uint8_t slot, const uint8_t* bytes, size_t size) {
            auto& self = *static_cast<Storage*>(p);
            CHECK(slot < 2 && size == E::AXIS_SETTINGS_RECORD_SIZE);
            ++self.settingsWrites;
            self.sizes[slot] = size;
            std::memcpy(self.blobs[slot], bytes, size);
            return E::RecordStoreStatus::OK;
        };
        return hooks;
    }
    E::ApplicationEventStore events() {
        E::ApplicationEventStore hooks;
        hooks.context = this;
        hooks.write = [](void* p, const uint8_t* bytes, size_t size) {
            CHECK(size == E::APPLICATION_EVENT_BYTES && std::memcmp(bytes, "MCLG", 4) == 0);
            ++static_cast<Storage*>(p)->eventWrites;
            return true;
        };
        return hooks;
    }
};
struct Rig {
    std::string output;
    bool outputBlocked = false;
    C::SdoClient services;
    Wire wire;
    E::ProbePlatform platform;
    O::CanBusOwner owner;
    E::ProbeApp app;
    E::ProbeDevice device;
    E::ProbeConsole console;
    E::CanRuntimeDetail::IngressState ingress;
    E::HeadlessJob job;
    E::CanRuntimeMotion executor;
    E::StartupChecks startup;
    Storage storage;
    E::AxisSettingsStore store;
    E::AxisSettingsTable table;
    E::ApplicationEventLog events;
    uint64_t now = 0;
    // Firmware services the owner before it samples the console time; model that gap.
    uint64_t ownerLagUs = 0;
    bool supervise = true;
    uint32_t grants[2] = {};
    explicit Rig() : platform(callbacks()), owner(services, wire.transport(), 137), app(owner, platform),
        device(app, owner, services), console(app, owner, platform), job(ingress), executor(console, owner, ingress, job),
        startup(app, device, owner, services), store(storage.settings()) {
        CHECK(E::canRuntimeConfigure(ingress, E::CanRuntimeHooks()));
        CHECK(console.attachDevice(device));
        E::HostInterfaceFacts facts;
        facts.interfaceKnown = facts.bitrateKnown = true;
        facts.bitrateBitsPerSecond = 500000;
        CHECK(app.setHostInterfaceFacts(facts));
        L::ReadOptions options;
        options.responseTimeoutUs = 50000;
        options.identityWidths = L::IdentityWidths::MEASURED_U8;
        CHECK(device.setReadOptions(options));
        startup.setPdoReadReview([](void* p, const C::SdoTransfer& transfer, M::Generation generation,
                                    uint8_t slot, uint64_t time) {
            auto& self = *static_cast<Rig*>(p);
            CHECK(slot < 2 && transfer.direction == C::SdoDirection::UPLOAD && transfer.requireUploadReview);
            return self.services.authorizeUploadExperiment(slot, transfer, generation, ++self.grants[slot], time);
        }, this);
        events.recordReset(E::McuResetReason::SOFTWARE, 3, now);
        CHECK(console.attachStartup(startup, table, store, events, storage.events()));
    }
    E::ProbeCallbacks callbacks() {
        E::ProbeCallbacks cb;
        cb.context = this;
        cb.writeByte = [](void* p, uint8_t byte) {
            Rig& rig = *static_cast<Rig*>(p);
            if (rig.outputBlocked) return false;
            rig.output += char(byte);
            return true;
        };
        return cb;
    }
    void turn() {
        now += 1000;
        wire.now = now;
        CHECK(app.service(now - ownerLagUs));
        platform.service();
        console.service(now);
        auto worker = executor.executor();
        if (!supervise)
            worker.supervise = nullptr;
        CHECK(E::canRuntimeService(ingress, worker, now));
        wire.compact();
    }
    void send(const char* line) {
        for (const char* c = line; *c; ++c) console.feed(uint8_t(*c), now);
        console.feed('\n', now);
    }
    std::string command(const char* line) {
        const size_t start = output.size();
        send(line);
        for (unsigned i = 0; i < 20; ++i) turn();
        const auto result = output.substr(start);
        CHECK(!result.empty());
        return result;
    }
    void includes(const char* line, const char* expected) {
        const auto result = command(line);
        if (result.find(expected) == std::string::npos)
            std::fprintf(stderr, "command: %s\nexpected: %s\nactual: %s\n", line, expected, result.c_str());
        CHECK(result.find(expected) != std::string::npos);
    }
    void drain() {
        for (unsigned i = 0; i < 4000; ++i) {
            turn();
            if (console.drained() && !platform.stats().outputUsed) return;
        }
        CHECK(console.drained() && !platform.stats().outputUsed);
    }
};
void nodeConsole() {
    Rig r;
    E::RuntimeNodeTable nodes(r.owner, r.services, r.app);
    r.console.attachNodeTable(nodes);
    const unsigned capacity = E::RuntimeNodeTable::CAPACITY;
    for (unsigned node = nodes.size() + 1; node <= capacity; ++node) {
        const std::string add = "@1 nodes add " + std::to_string(node) + " controlled";
        r.includes(add.c_str(), "\"wire_work\":false");
    }
    const std::string full = "requested " + std::to_string(capacity + 1) + ", fits " + std::to_string(capacity);
    r.includes("@2 nodes add 127 monitor-only", full.c_str());
    CHECK(nodes.size() == capacity && nodes.slotFor(127) == -1);
    r.includes("@3 nodes role 1 monitor-only", "\"wire_work\":false");
    r.includes("@4 nodes observe 1 1 100", "\"ok\":true");
    auto beat = OwnerRig::frame(0x701, 1);
    beat.data[0] = 5;
    const auto arrived = r.now;
    r.wire.push(beat, arrived);
    r.turn();
    nodes.observe(r.now);
    r.includes("@5 nodes health 1", ("\"heartbeat_fresh\":true,\"heartbeat_us\":\"" + std::to_string(arrived) + "\"").c_str());
    for (unsigned i = 0; i < 101; ++i) r.turn();
    r.includes("@6 nodes health 1", "\"heartbeat_seen\":true,\"heartbeat_fresh\":false");

    r.drain();
    r.outputBlocked = true;
    r.send("@7 caps");
    for (unsigned i = 0; i < 80; ++i) r.turn();
    const size_t blockedAt = r.output.size();
    r.send("@8 nodes enable 1 off");
    for (unsigned i = 0; i < 20; ++i) r.turn();
    CHECK(nodes.entry(0)->enabled && r.output.size() == blockedAt);
    r.outputBlocked = false;
    r.drain();
    const std::string reply = "\"id\":8,\"command\":\"nodes\",\"ok\":true,\"wire_work\":false}\n";
    const size_t found = r.output.find(reply, blockedAt);
    CHECK(found != std::string::npos && r.output.find(reply, found + 1) == std::string::npos);
    CHECK(!nodes.entry(0)->enabled);
    r.includes("@9 nodes health 1", "disabled_or_invalid_time");
    r.includes("@10 nodes remove 1", "\"wire_work\":false");
    r.includes("@11 nodes slot 0", "\"occupied\":false");
    r.includes("@12 nodes health 1", "unknown_node");
    CHECK(r.wire.uploads == 0);
}

void memoryConsole() {
    Rig r;
    r.includes("@27 memory task 0", "task_measurements_unavailable");
    r.includes("@28 memory node 0 blocks", "placement_unavailable");
    static unsigned scans;
    scans = 0;
    r.console.setTaskMemorySource([](unsigned index, E::TaskMemory& sample) {
        sample.total = 3; // Two known running tasks, one unnamed SDK extension.
        const auto nameOf = [](const char* name) { return name; };
        const auto minimum = [](const char* name) { ++scans; return strcmp(name,"CanTask") ? 68u : 492u; };
        const char* absent = nullptr;
        sample.visit(index, "CanTask", 16384, nameOf, minimum);
        sample.visit(index, absent, 8192, nameOf, minimum);
        sample.visit(index, "Tmr Svc", 2048, nameOf, minimum);
    });
    r.console.setMemorySource([](E::MemorySample&) { return false; });
    r.includes("@31 memory", "platform_measurements_unavailable");
    r.console.setMemorySource([](E::MemorySample& sample) {
        sample.internal.total = 10000;
        sample.internal.free = 4000;
        sample.internal.low = 3000;
        sample.internal.largest = 2700;
        sample.byteAccessible.total = 50000;
        sample.byteAccessible.free = 24000;
        sample.byteAccessible.low = 15000;
        sample.byteAccessible.largest = 12000;
        sample.canTaskStack = 8192;
        sample.canTaskMinimumFree = 3380;
        return true;
    });
    r.send("@32 memory");
    r.drain();
    CHECK(r.output.find("\"internal\":{\"total\":10000,\"free\":4000,\"low\":3000,\"largest\":2700}") != std::string::npos);
    CHECK(r.output.find("\"8bit\":{\"total\":50000,\"free\":24000,\"low\":15000,\"largest\":12000}") != std::string::npos);
    CHECK(r.output.find("\"CanTask\":{\"stack\":8192,\"minimum_free\":3380}") != std::string::npos);
    CHECK(r.output.find("\"task_total\":3,\"task_pages\":2") != std::string::npos && scans == 0);
    r.includes("@34 memory task 1", "\"name\":\"Tmr Svc\",\"stack\":2048,\"minimum_free\":68");
    r.includes("@35 memory task 0", "\"name\":\"CanTask\",\"stack\":16384,\"minimum_free\":492");
    r.includes("@36 memory task 2", "task_index_out_of_range");
    r.includes("@37 memory task -1", "invalid_arguments");
    CHECK(scans == 2);
    r.console.setNodeMemorySource(nullptr, [](void*, unsigned slot, E::NodeMemory& used) {
        CHECK(slot < 2);
        used.axis = 2107;
        used.evidence = 311;
        used.session = 1024;
        used.motion = 40;
        used.composite = slot == 1;
        used.commissioning = 50;
        used.driveIo = 9;
        used.driveIoWork = 38;
        used.archive = 100;
        used.exportBytes = 13;
        used.archiveDescriptor = 52;
        used.boardSlot = 4;
        return true;
    });
    r.send("@33 memory node 0");
    r.drain();
    CHECK(r.output.find("\"entry\":" + std::to_string(sizeof(E::RuntimeNodeEntry)) + ",") != std::string::npos);
    CHECK(r.output.find("\"monitor\":" + std::to_string(sizeof(E::NodeMonitor)) + ",") != std::string::npos);
    CHECK(r.output.find("\"placement_known\":true") != std::string::npos);
    CHECK(r.output.find("\"allocated_axis\":2107,\"allocated_records\":0,\"allocated_evidence\":311") != std::string::npos);
    r.includes("@38 memory node 0 blocks", "\"axis_composite\":false,\"commissioning\":50,\"drive_io\":9,\"drive_io_workspace\":38,\"archive\":100,\"export\":13,\"archive_descriptor\":52,\"board_slot\":4,\"placed_total\":3437");
    r.includes("@39 memory node 1 blocks", "\"placed_total\":2314");
    CHECK(r.wire.uploads == 0);
}
void startupWorkerActivity() {
    Rig r;
    r.send("@7 startup show 0 activity");
    CHECK(!E::canRuntimeLaneInFlight(r.ingress, 0));
    r.turn();
    r.drain();
    r.send("@8 startup ack 0");
    CHECK(E::canRuntimeLaneInFlight(r.ingress, 0));
    r.turn();
    r.drain();
    r.includes("@1 startup show 0 activity", "\"advance_us\":null,\"since_us\":null");
    r.includes("startup show 1 activity", "handoff_us=unknown");
    r.includes("@2 startup show 2 activity", "invalid_arguments");
    r.includes("@3 startup show 0 activity extra", "invalid_arguments");
    r.includes("@4 startup start continue", "\"ok\":true");
    uint64_t since = 0;
    CHECK(r.startup.wait(0, r.now, since) == E::StartupWait::PASSIVE);
    const auto last = r.startup.activity();
    CHECK(last.advanced && last.lastAdvanceUs == r.now);
    // Continue dispatching and serving the owner, but omit the recipe callback.
    r.supervise = false;
    r.now = since + 500000;
    r.ownerLagUs = 1;
    const std::string first = r.command("@4294967295 startup show 0 activity");
    const std::string clocks = "\"wait\":\"advance\",\"now_us\":\"" + std::to_string(since + 501000) +
        "\",\"owner_us\":\"" + std::to_string(since + 500999) + "\",\"advance_us\":\"" +
        std::to_string(last.lastAdvanceUs) + "\",\"since_us\":\"" + std::to_string(since + 500000) + "\"";
    CHECK(first.find(clocks) != std::string::npos);
    CHECK(first.find("\"active_axis\":null") != std::string::npos);
    CHECK(first.find("cutoff_us") == std::string::npos);
    r.includes("startup show 1 activity", "wait=advance");
    CHECK(r.owner.lastTimeUs() > last.lastAdvanceUs && !r.wire.uploads &&
          r.startup.activity().lastAdvanceUs == last.lastAdvanceUs);
    r.supervise = true;
    r.includes("@5 startup show 1 activity", "\"active_axis\":0,\"cutoff_us\":");
    CHECK(!r.storage.settingsWrites && !r.storage.eventWrites);
}

void startupDiscoveryActivity() {
    Rig r;
    // Exercise full-width timestamps and the largest request ID on a real formatted reply.
    r.now = UINT64_C(9000000000000000000);
    r.includes("@1 startup start continue", "\"ok\":true");
    for (unsigned i = 0; i < 1800 && r.startup.busy(); ++i)
        r.turn();
    CHECK(r.startup.ready());
    CHECK(r.device.selectSlot(0));
    r.includes("@2 discover passive 500 0", "\"operation_id\":1");
    // Inject a foreign read during a passive scan. Although the scan requires exclusive
    // use, it never started this read. Its ID must not be offered as a handle for it.
    CHECK(r.app.requestState(r.now, r.now + 100000, r.device.readOptions(L::ReadKind::STATE, false),
                             uint8_t(1u << unsigned(L::StateBlock::STATUS))));
    for (unsigned i = 0; i < 50 && r.app.readContext().state == M::ReadState::ACTIVE; ++i) {
        r.turn();
        if (r.owner.result(r.app.pendingRequest()))
            CHECK(r.app.advanceRead(r.now));
    }
    CHECK(r.device.discovery().active() && r.app.readContext().state == M::ReadState::SUCCEEDED);
    const uint32_t scan = r.device.discoveryOperation();
    CHECK(scan > 1); // Startup's own probes have separate native serials.
    const unsigned uploads = r.wire.uploads;
    auto boot = OwnerRig::frame(0x702, 1);
    boot.data[0] = 0;
    r.wire.push(boot, r.now + 1000, r.owner.controllerEpoch());
    r.turn();
    const auto read = r.command("@9 startup show 1 activity");
    CHECK(read.find("\"wait\":\"read_context\"") != std::string::npos);
    CHECK(read.find("\"read_id\":" + std::to_string(r.app.readContext().operation) +
                    ",\"retained\":true,\"operation_id\":null}") != std::string::npos);
    CHECK(r.app.releaseRead());
    for (unsigned i = 0; i < 600 && r.device.discovery().active(); ++i)
        r.turn();
    r.drain();
    CHECK(r.device.discovery().complete());
    r.now += 138000000;
    const std::string held = r.command("@4294967295 startup show 1 activity");
    CHECK(held.size() < E::ProbeConsole::RECORD_CAPACITY && held.back() == '\n');
    CHECK(held.find("\"wait\":\"discovery\"") != std::string::npos);
    CHECK(held.find("\"handoff_accepted\":true,\"discovery_id\":" + std::to_string(scan) +
                    ",\"retained\":true,\"operation_id\":1}") != std::string::npos);
    r.includes("startup show 1 activity", "retained=true operation_id=1");
    CHECK(r.wire.uploads == uploads && r.device.discovery().complete());
    r.supervise = false;
    r.includes("@3 release 1", "\"ok\":true");
    CHECK(!r.device.discovery().complete());
    r.supervise = true;
    r.turn();
    const auto marker = r.startup.activity().marker;
    CHECK(marker.generation && marker.owner == &r.owner);
    r.supervise = false;
    const std::string pending = r.command("@4294967295 startup show 1 activity");
    CHECK(pending.size() < E::ProbeConsole::RECORD_CAPACITY && pending.back() == '\n');
    CHECK(pending.find("\"wait\":\"marker\"") != std::string::npos);
    CHECK(pending.find("\"slot\":" + std::to_string(marker.slot) +
                       ",\"generation\":" + std::to_string(marker.generation) +
                       ",\"marker_done\":false}") != std::string::npos);
    r.includes("@4294967295 startup show 1 activity", "\"marker_done\":true}");
    CHECK(r.owner.result(marker) && r.wire.uploads == uploads + 1);
    r.supervise = true;
    for (unsigned i = 0; i < 1800 && r.startup.busy(); ++i)
        r.turn();
    CHECK(!r.owner.result(marker) && !r.startup.busy());
    CHECK(r.startup.report(1).outcome == E::StartupOutcome::ACK_REQUIRED);
}

void startupRefusalDetails() {
    Rig r;
    r.includes("@1 startup start continue", "\"ok\":true");
    for (unsigned i = 0; i < 1800 && r.app.readContext().state == M::ReadState::EMPTY; ++i)
        r.turn();
    CHECK(r.app.readContext().state == M::ReadState::ACTIVE &&
          r.app.readContext().kind == L::ReadKind::PROBE && !r.wire.uploads);
    auto stopped = OwnerRig::frame(0x701, 1);
    stopped.data[0] = 4;
    r.wire.push(stopped, r.now + 1000, r.owner.controllerEpoch());
    for (unsigned i = 0; i < 1800 && r.startup.busy(); ++i)
        r.turn();
    CHECK(!r.startup.busy() && r.startup.report(0).outcome == E::StartupOutcome::UNRESOLVED);
    const unsigned uploads = r.wire.uploads;
    r.includes("@4294967295 startup show 0 wait", "\"admission\":\"INVALID\",\"step\":1}");
    r.includes("startup show 0 wait", "admission=INVALID step=1");
    CHECK(r.command("@3 startup show 1 wait").find("admission") == std::string::npos);
    CHECK(r.wire.uploads == uploads);
}
void configAndLog(uint64_t ownerLagUs) {
    Rig r;
    r.ownerLagUs = ownerLagUs;
    CHECK(r.storage.settingsWrites == 0 && r.storage.eventWrites == 0 && r.wire.uploads == 0);
    r.includes("@1 config", "\"bitrate_bits_per_second\":500000");
    r.includes("@2 config show 1", "\"name\":\"axis2\"");
    r.includes("@3 config set 1 name secondary", "\"pending\":true");
    r.includes("@4 config show 1", "\"name\":\"secondary\"");
    r.includes("@5 config set 1 node 1", "invalid_axis_setting");
    CHECK(r.table.axes[1].nodeId == 2);
    // Backlog S31 (2026-12-15): every flash write and the reset test name the gate's reason, as `startup end` does.
    r.includes("@6 config save", "\"error\":\"startup_not_engaged\"}");
    r.includes("@26 log reset-test software", "\"error\":\"startup_not_engaged\"}");
    r.includes("@7 log save", "\"error\":\"startup_not_engaged\"}");
    r.includes("@8 log show", "\"reset\":\"software\",\"raw\":3,\"count\":1");
    r.includes("@9 log clear", "\"ok\":true");
    r.includes("@10 log show", "\"reset\":\"software\",\"raw\":3,\"count\":0");
    r.includes("@11 config defaults", "\"pending\":true");
    r.includes("@12 config show 1", "\"name\":\"axis2\"");
    r.includes("@13 config load", "\"slot\":-1");
    CHECK(r.storage.settingsWrites == 0 && r.storage.eventWrites == 0 && r.wire.uploads == 0);
    r.includes("@14 startup start continue", "\"ok\":true");
    r.includes("@15 startup show 0", "\"ready\":false,\"busy\":true");
    // Backlog S31/S63: the lane waits in the passive window that `heard` covers.
    r.includes("@15 startup show 0 wait", "\"section\":\"wait\",\"busy\":true,\"outcome\":\"pending\",\"wait\":\"passive\",\"wait_ms\":");
    r.includes("@15 startup show 0 wait", ",\"passive_ms\":500,\"heard\":false,\"marker_unavailable\":false}");
    r.includes("@15 config save", "\"error\":\"startup_busy\"}");
    r.includes("@16 startup ack 0", "ack_refused");
    CHECK(r.wire.uploads == 0 && r.storage.settingsWrites == 0);
    for (unsigned i = 0; i < 1800 && r.startup.busy(); ++i) r.turn();
    CHECK(r.startup.ready() && r.startup.allReleased());
    CHECK(r.grants[0] == 40 && r.grants[1] == 40 && r.wire.uploads > 80);
    r.includes("@17 startup show 1", "\"heard\":false,\"answered\":true");
    r.includes("startup show 1 wait", "axis=1 section=wait busy=false outcome=passed wait=none wait_ms=0 passive_ms=500 heard=false marker_unavailable=false");
    r.includes("@18 config set 1 name secondary", "\"pending\":true");
    r.includes("@19 config save", "\"ok\":true");
    CHECK(r.storage.settingsWrites == 1);
    r.includes("@20 config defaults", "\"pending\":true");
    r.includes("@21 config load", "\"slot\":0");
    r.includes("@22 config show 1", "\"name\":\"secondary\"");
    r.includes("@23 log save", "\"ok\":true");
    CHECK(r.storage.eventWrites == 1);
    r.console.setResetTest([](bool) { return false; });
    r.includes("@27 log reset-test task-watchdog", "reset_test_unavailable");
    r.startup.invalidateRelease(1);
    r.includes("@24 config save", "\"error\":\"release_unproven\",\"axis\":1}");
    r.includes("@25 log save", "\"error\":\"release_unproven\",\"axis\":1}");
    r.includes("log reset-test software", "rejected (release_unproven) axis=1");
    CHECK(r.storage.settingsWrites == 1 && r.storage.eventWrites == 1);
    // 2026-12-14 (S69, S70): the per-lane evidence-age cap, and `startup end`, which needs the same released evidence.
    const unsigned uploads = r.wire.uploads;
    r.includes("@28 startup end", "\"error\":\"release_unproven\",\"axis\":1}");
    CHECK(r.console.startupEngaged());
    r.includes("@29 startup show 0", "\"engaged\":true,\"outcome\":\"passed\"");
    r.includes("@30 startup show 0", "\"age_source\":\"auto-quiet\",\"age_cap_us\":\"500000\",\"age_set_ms\":0}");
    r.includes("startup age 1 1500", "OK axis=1 age_set_ms=1500 age_source=set age_cap_us=1500000");
    r.includes("startup show 1", " engaged=true ");
    r.includes("startup show 1", " age_source=set age_cap_us=1500000 age_set_ms=1500");
    r.includes("@31 startup age 1 100001", "invalid_arguments");
    r.includes("@32 startup age 2 auto", "invalid_arguments");
    CHECK(r.wire.uploads == uploads && r.services.node(1)->maximumEvidenceAgeUs == 1500000);
    r.includes("@33 startup start continue", "\"ok\":true");
    for (unsigned i = 0; i < 1800 && r.startup.busy(); ++i) r.turn();
    CHECK(r.startup.ready() && r.startup.allReleased());
    // Backlog S31 (c), 2026-12-15: evidence older than the 10 s per-axis budget is named with its lane, age and
    // budget; a lane that has none is named first; a new check renews it.
    for (unsigned i = 0; i < 10001; ++i) r.turn();
    const std::string stale = r.command("@38 config save");
    const char* const staleReason = "\"error\":\"release_stale\",\"axis\":0,\"age_ms\":";
    const size_t age = stale.find(staleReason);
    CHECK(age != std::string::npos && stale.find(",\"budget_ms\":10000}") != std::string::npos);
    CHECK(age != std::string::npos && std::strtoull(stale.c_str() + age + std::strlen(staleReason), nullptr, 10) > 10000);
    r.includes("log save", "rejected (release_stale) axis=0 age_ms=");
    r.includes("@39 startup end", ",\"budget_ms\":10000}");
    r.startup.invalidateRelease(1);
    r.includes("@40 startup end", "\"error\":\"release_unproven\",\"axis\":1}");
    CHECK(r.storage.settingsWrites == 1 && r.storage.eventWrites == 1 && r.console.startupEngaged());
    r.includes("@41 startup start continue", "\"ok\":true");
    for (unsigned i = 0; i < 1800 && r.startup.busy(); ++i) r.turn();
    CHECK(r.startup.ready() && r.startup.allReleased());
    const unsigned checked = r.wire.uploads;
    r.includes("startup end", "OK startup ended; nothing sent");
    CHECK(!r.console.startupEngaged() && r.wire.uploads == checked);
    CHECK(r.services.node(0)->maximumEvidenceAgeUs == UINT64_MAX && r.services.node(1)->maximumEvidenceAgeUs == UINT64_MAX);
    const E::ApplicationEvent* ended = r.events.event(r.events.size() - 1);
    CHECK(ended && ended->kind == E::ApplicationEventKind::STARTUP && ended->detail == 2);
    r.includes("@34 startup show 1", "\"engaged\":false,\"outcome\":\"passed\"");
    r.includes("@35 startup show 1", "\"age_source\":\"none\",\"age_cap_us\":\"18446744073709551615\",\"age_set_ms\":1500}");
    r.includes("@36 startup end", "startup_not_engaged");
    r.includes("@37 config save", "\"error\":\"startup_not_engaged\"}"); // Flash writes need engaged startup.
    CHECK(r.storage.settingsWrites == 1 && r.wire.uploads == checked);
}
// The keys of one `config show` JSON reply after its "ok" field, in order.
std::vector<std::string> shownKeys(const std::string& record) {
    std::vector<std::string> keys;
    size_t at = record.find("\"ok\":true");
    CHECK(at != std::string::npos);
    while ((at = record.find(",\"", at + 1)) != std::string::npos) {
        const size_t end = record.find("\":", at + 2);
        CHECK(end != std::string::npos);
        keys.push_back(record.substr(at + 2, end - at - 2));
    }
    return keys;
}
// `config set` takes exactly the names `config show` prints, one name per field: every printed field
// other than the reply's axis/section and the store report is set by its printed name and reads back
// under it, in both output modes, and the former spellings are refused.
void configNamesRoundTrip() {
    Rig r;
    struct Field {
        std::string section, name, value, shown;
    };
    std::vector<Field> fields = {
        {"", "name", "third", "\"third\""}, {"", "node", "5", "5"}, {"", "drive_profile", "lichuan_c", "\"lichuan_c\""},
        {"", "required", "0", "false"}, {"", "rpm", "1234", "1234"}, {"", "minimum", "-500", "-500"},
        {"", "maximum", "500", "500"}, {"", "mode", "3", "3"}, {"", "accel_ms", "250", "250"},
        {"", "decel_ms", "260", "260"}, {"", "heartbeat", "1000", "1000"},
        {"identity", "device_type", "262546", "262546"}, {"identity", "vendor", "7", "7"},
        {"identity", "product", "8", "8"}, {"identity", "model", "9", "9"}, {"identity", "hardware", "10", "10"},
        {"identity", "software", "11", "11"}, {"identity", "revision", "12", "12"}, {"identity", "firmware", "13", "13"},
        {"units", "steps_per_turn", "3200", "[3200,1,"}, {"units", "gear", "3/2", "[3,2,"},
        {"units", "full_steps", "400", "[400,1,"}, {"units", "mm_per_turn", "5", "[5,1,"},
        {"units", "encoder_source", "9", "9"}, {"units", "encoder_scale", "4000", "[4000,1,"},
        {"units", "command_polarity", "-1", "-1"}, {"units", "encoder_basis", "1", "1"},
        {"units", "encoder_polarity", "-1", "-1"}, {"io", "polarity", "5", "5"}};
    for (unsigned i = 0; i < 7; ++i)
        fields.push_back({"io", "di" + std::to_string(i), std::to_string(20 + i), std::to_string(20 + i)});
    for (const char* bound : {"accel_min_ms", "decel_min_ms", "heartbeat_min"})
        fields.push_back({"expect", bound, "10", "10"});
    for (const char* bound : {"accel_max_ms", "decel_max_ms", "heartbeat_max"})
        fields.push_back({"expect", bound, "2000", "2000"});
    fields.push_back({"expect", "expect_rpdo_maps", "5", "5"});
    fields.push_back({"expect", "expect_tpdo_maps", "10", "10"});
    // Last: a value or range field changes no policy that is already set (the defaults report).
    const char* policies[][2] = {{"expect_mode", "exact"}, {"expect_ramps", "range"}, {"expect_inputs", "off"},
                                 {"expect_heartbeat", "range"}, {"expect_rpdo", "report"}, {"expect_tpdo", "exact"}};
    for (const auto& policy : policies)
        fields.push_back({"expect", policy[0], policy[1], std::string("\"") + policy[1] + "\""});
    for (const char* kind : {"rpdo", "tpdo"}) {
        for (unsigned n = 1; n <= 4; ++n) {
            const std::string section = kind + std::to_string(n);
            fields.push_back({section, section + "_count", std::to_string(n), std::to_string(n)});
            for (unsigned w = 1; w <= 4; ++w) {
                const std::string value = std::to_string(0x60000000u + n * 0x100u + w);
                fields.push_back({section, section + "_word" + std::to_string(w), value, value});
            }
        }
    }
    unsigned id = 100;
    for (const Field& field : fields) {
        const std::string set = "@" + std::to_string(++id) + " config set 1 " + field.name + " " + field.value;
        r.includes(set.c_str(), "\"pending\":true");
        const std::string show = "@" + std::to_string(++id) + " config show 1 " + field.section;
        r.includes(show.c_str(), ("\"" + field.name + "\":" + field.shown).c_str());
    }
    // Every printed name is one of the fields above, and every field is printed in its section.
    const char* readOnly[] = {"axis", "section", "slot", "generation", "a", "b"};
    for (const char* section : {"", "identity", "units", "io", "expect", "rpdo1", "rpdo2", "rpdo3", "rpdo4",
                                "tpdo1", "tpdo2", "tpdo3", "tpdo4"}) {
        const std::string show = "@" + std::to_string(++id) + " config show 1 " + section;
        const std::vector<std::string> keys = shownKeys(r.command(show.c_str()));
        unsigned settable = 0;
        for (const std::string& key : keys) {
            bool known = false;
            for (const char* name : readOnly)
                known = known || key == name;
            for (const Field& field : fields)
                if (field.name == key && field.section == section)
                    known = true, ++settable;
            if (!known)
                std::fprintf(stderr, "config show 1 %s printed unsettable %s\n", section, key.c_str());
            CHECK(known);
        }
        unsigned expected = 0;
        for (const Field& field : fields)
            expected += field.section == section;
        CHECK(settable == expected);
    }
    // The human form prints the same names as key=value pairs.
    r.includes("config show 1", " accel_ms=250 decel_ms=260 ");
    r.includes("config show 1 units", " steps_per_turn=3200/1(");
    r.includes("config show 1 io", " di6=26");
    r.includes("config show 1 tpdo4", " tpdo4_word4=1610613764");
    for (const char* former : {"accel 1", "decel 1", "steps-per-turn 1", "full-steps 1", "mm-per-turn 1",
                               "encoder-scale 1", "encoder-source 1", "encoder-basis 1", "encoder-polarity 1",
                               "command-polarity 1", "expect-mode 1", "device-type 1", "profile lichuan_c",
                               "rpdo1-0 1", "tpdo4-4 1", "min 1", "max 1", "device 1", "scales 1", "di 1",
                               "expect_ramps 1", "expect_mode true", "expect_rpdo 15", "expect_mode range",
                               "expect_inputs range", "expect_tpdo range", "accel_min_ms 2001", "heartbeat_max 9",
                               "heartbeat_min 65536"}) {
        const std::string set = "@" + std::to_string(++id) + " config set 1 " + former;
        r.includes(set.c_str(), "invalid_axis_setting");
    }
    // The widest values still fit one record with the widest request ID.
    for (const char* widest : {"name abcdefghijklmno", "rpm 4294967295", "maximum 2147483647", "minimum -2147483648",
                               "mode -128", "accel_ms 4294967295", "decel_ms 4294967295", "heartbeat 65535",
                               "steps_per_turn 4294967295/4294967295", "gear 4294967295/4294967295",
                               "full_steps 4294967295/4294967295", "mm_per_turn 4294967295/4294967295",
                               "encoder_source 4294967295", "encoder_scale 4294967295/4294967295"}) {
        const std::string set = "@" + std::to_string(++id) + " config set 1 " + widest;
        r.includes(set.c_str(), "\"pending\":true");
    }
    // A value or range field turns an OFF group on: EXACT for a value, RANGE for a bound.
    r.includes("@1 config set 1 expect_ramps off", "\"pending\":true");
    r.includes("@1 config set 1 accel_ms 300", "\"pending\":true");
    r.includes("@1 config show 1 expect", "\"expect_ramps\":\"exact\"");
    r.includes("@1 config set 1 expect_heartbeat off", "\"pending\":true");
    r.includes("@1 config set 1 heartbeat_min 0", "\"pending\":true");
    r.includes("@1 config show 1 expect", "\"expect_heartbeat\":\"range\"");
    for (const char* widest : {"expect_mode report", "expect_ramps report", "expect_inputs report",
                               "expect_heartbeat report", "expect_rpdo report", "expect_tpdo report",
                               "accel_max_ms 4294967295", "accel_min_ms 4294967295", "decel_max_ms 4294967295",
                               "decel_min_ms 4294967295", "heartbeat_max 65535", "heartbeat_min 65535",
                               "expect_rpdo_maps 15", "expect_tpdo_maps 15"}) {
        const std::string set = "@" + std::to_string(++id) + " config set 1 " + widest;
        r.includes(set.c_str(), "\"pending\":true");
    }
    r.includes("@4294967295 config show 1 expect", "\"heartbeat_max\":65535}");
    r.includes("config show 1 expect", " expect_ramps=report ");
    r.includes("@4294967295 config show 1", "\"b\":\"");
    r.includes("@4294967295 config show 1 units", "\"encoder_polarity\":-1}");
    CHECK(r.storage.settingsWrites == 0 && r.wire.uploads == 0);
}
} // namespace
int main() {
    startupWorkerActivity();
    startupDiscoveryActivity();
    startupRefusalDetails();
    configAndLog(0);
    configAndLog(1);
    nodeConsole();
    memoryConsole();
    configNamesRoundTrip();
}
