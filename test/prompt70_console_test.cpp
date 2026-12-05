// SPDX-License-Identifier: MIT
// Synthetic transport and storage, exercising the real runtime/console routes.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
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
        CHECK(E::canRuntimeService(ingress, executor.executor(), now));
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
    r.includes("@6 config save", "refused");
    r.includes("@26 log reset-test software", "reset_test_refused");
    r.includes("@7 log save", "log_save_refused_or_failed");
    r.includes("@8 log show", "\"reset\":\"software\",\"raw\":3,\"count\":1");
    r.includes("@9 log clear", "\"ok\":true");
    r.includes("@10 log show", "\"reset\":\"software\",\"raw\":3,\"count\":0");
    r.includes("@11 config defaults", "\"pending\":true");
    r.includes("@12 config show 1", "\"name\":\"axis2\"");
    r.includes("@13 config load", "\"slot\":-1");
    CHECK(r.storage.settingsWrites == 0 && r.storage.eventWrites == 0 && r.wire.uploads == 0);
    r.includes("@14 startup start continue", "\"ok\":true");
    r.includes("@15 startup show 0", "\"ready\":false,\"busy\":true");
    r.includes("@16 startup ack 0", "ack_refused");
    CHECK(r.wire.uploads == 0 && r.storage.settingsWrites == 0);
    for (unsigned i = 0; i < 1800 && r.startup.busy(); ++i) r.turn();
    CHECK(r.startup.ready() && r.startup.allReleased());
    CHECK(r.grants[0] == 40 && r.grants[1] == 40 && r.wire.uploads > 80);
    r.includes("@17 startup show 1", "\"heard\":false,\"answered\":true");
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
    r.includes("@24 config save", "refused");
    r.includes("@25 log save", "log_save_refused_or_failed");
    CHECK(r.storage.settingsWrites == 1 && r.storage.eventWrites == 1);
}
} // namespace
int main() { configAndLog(0); configAndLog(1); nodeConsole(); memoryConsole(); }
