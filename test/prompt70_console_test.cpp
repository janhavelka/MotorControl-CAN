// SPDX-License-Identifier: MIT
// Synthetic transport and storage, exercising the real runtime/console routes.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); std::abort(); } } while (false)
#include "CanRuntimeMotion.h"
#include "HeadlessJob.h"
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
        cb.writeByte = [](void* p, uint8_t byte) { static_cast<Rig*>(p)->output += char(byte); return true; };
        return cb;
    }
    void turn() {
        now += 1000;
        wire.now = now;
        CHECK(app.service(now));
        platform.service();
        console.service(now);
        CHECK(E::canRuntimeService(ingress, executor.executor(), now));
        wire.compact();
    }
    std::string command(const char* line) {
        const size_t start = output.size();
        for (const char* c = line; *c; ++c) console.feed(uint8_t(*c), now);
        console.feed('\n', now);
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
};
void configAndLog() {
    Rig r;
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
int main() { configAndLog(); }
