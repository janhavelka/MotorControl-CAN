// SPDX-License-Identifier: MIT
// Run solely against the relocated core and bus exports. All observations, firmware
// qualifications, timing and interlock inputs here belong to the simulation.
#pragma once
#include <LichuanAxisProfile.h>
#include <TwaiAdapter.h>
#include <cstdio>
#include <cstdlib>

namespace InstalledHost {
namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
namespace L = M::LICHUAN_C;
namespace O = MotorControlCANOwner;
namespace E = MotorControlCANExample;
using Op = M::AxisOperation;

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                   \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (false)

inline M::Frame frame(uint32_t id, uint8_t size, uint8_t first) {
    M::Frame f;
    f.id = id;
    f.dlc = f.payloadLength = size;
    f.data[0] = first;
    return f;
}

inline uint16_t indexOf(const M::Frame& f) {
    return uint16_t(f.data[1] | (f.data[2] << 8));
}

// One SDK mailbox. The simulated controller reports TX on the following poll.
// Only an explicit injected reply can complete a successful SDO transaction.
struct Controller {
    E::TwaiEvents events;
    M::Frame last;
    O::ReceivedFrame rx[4];
    unsigned head = 0, tail = 0, sent = 0, attempts = 0;
    bool defer = false;

    void push(const M::Frame& f, uint64_t at) {
        CHECK(tail - head < 4);
        O::ReceivedFrame& item = rx[tail++ % 4];
        item.frame = f;
        item.controllerEpoch = 1;
        item.receivedTimeKnown = true;
        item.receivedUs = at;
    }

    E::TwaiDriver driver() {
        E::TwaiDriver d;
        d.context = this;
        d.start = [](void*, const E::TwaiConfig&, uint32_t epoch) { return epoch == 1; };
        d.stop = [](void*) { return true; };
        d.submit = [](void* p, const M::Frame& f, uint32_t serial) {
            Controller& c = *static_cast<Controller*>(p);
            ++c.attempts;
            if (c.defer)
                return E::TwaiSubmit::DEFERRED;
            CHECK(!c.events.txDone && f.dlc == 8 && f.payloadLength == 8);
            ++c.sent;
            c.last = f;
            c.events.txDone = c.events.transmitted = true;
            c.events.serial = serial;
            return E::TwaiSubmit::SENT;
        };
        d.events = [](void* p) {
            Controller& c = *static_cast<Controller*>(p);
            E::TwaiEvents snapshot = c.events;
            c.events = E::TwaiEvents();
            snapshot.rxPending = c.head != c.tail;
            return snapshot;
        };
        d.receive = [](void* p, O::ReceivedFrame& f, uint64_t cutoff) {
            Controller& c = *static_cast<Controller*>(p);
            if (c.head == c.tail || c.rx[c.head % 4].receivedUs > cutoff)
                return false;
            f = c.rx[c.head++ % 4];
            return true;
        };
        return d;
    }
};

struct EmergencyGuard {
    C::NetworkRoute route;
    uint32_t handledCount = 0;
    uint64_t handledThroughUs = 0;
    bool possibleFault = false;

    bool matches(const C::NetworkRoute& observed) const {
        return route.generation == observed.generation &&
               M::sameBinding(route.binding, observed.binding) &&
               route.heartbeatId == observed.heartbeatId && route.emcyId == observed.emcyId;
    }

    void observe(const C::NodeSnapshot* node, uint64_t at) {
        if (possibleFault)
            return;
        if (!node || !matches(node->route) || node->exhausted ||
            node->emcyCount == UINT32_MAX || node->emcyCount < handledCount) {
            possibleFault = true;
            return;
        }
        if (node->emcyCount == handledCount)
            return;
        // The latest record can account for only one new event. An older
        // event can increase the count without replacing the retained zero.
        const auto& time = node->emcyTime;
        uint64_t first = 0, last = 0;
        if (node->emcyCount - handledCount != 1 || node->emcy.errorCode ||
            node->emcy.kind != C::NetworkEventKind::EMCY || !matches(node->emcy.route) ||
            time.generation != route.generation || time.processedUs > at ||
            !C::observationTimeBounds(time, first, last) || first <= handledThroughUs) {
            possibleFault = true;
            return;
        }
        handledCount = node->emcyCount;
        handledThroughUs = last;
    }
};

struct Axis {
    O::LichuanAxisSession native;
    O::LichuanAxisInputs inputs;
    O::LichuanAxisProfile profile;
    M::AxisSession common;
    L::ReadTarget target;
    L::ReadContext read;
    L::ReadOptions options;
    EmergencyGuard emergency;
    uint8_t networkSlot = 0;

    explicit Axis(O::CanBusOwner& owner) : native(owner), profile(native, inputs), common(profile) {
        options.responseTimeoutUs = 2000;
        inputs.readStorage = &read;
        inputs.readOptions = &options;
        inputs.maximumReadAgeUs = 1000;
    }
};

enum class Refusal {
    NONE, BINDING, SEQUENCE, TRANSFER, AGE, FAULT, SINGLE_FAULT, STALE_ZERO, UNORDERED_ZERO,
    MISSING_ROUTE, WRONG_ROUTE, PEER_GUARD, INTERLOCK
};

struct Bus {
    Controller sdk;
    C::SdoClient services;
    E::TwaiAdapter adapter;
    O::Transport wire;
    O::CanBusOwner owner;
    Axis motor, peer;
    uint64_t now = 0;
    unsigned enqueued = 0, guards = 0, matched = 0, preflights = 0, interlocks = 0, unsent = 0;
    Refusal inject = Refusal::NONE;
    bool permitted = true;

    Axis* axisFor(const M::Binding& binding) {
        if (M::sameBinding(binding, motor.native.binding()))
            return &motor;
        if (M::sameBinding(binding, peer.native.binding()))
            return &peer;
        return nullptr;
    }

    void observeEmergency(Axis& axis, uint64_t at) {
        // A misrouted slot and its tracker can agree with each other but belong to the peer.
        const auto& target = axis.native.reservation().target;
        if (!M::sameBinding(axis.emergency.route.binding, target.channel.binding) ||
            axis.emergency.route.generation != target.nodeGeneration) {
            axis.emergency.possibleFault = true;
            return;
        }
        axis.emergency.observe(services.node(axis.networkSlot), at);
    }

    bool guard(O::SequenceId id, C::SdoTransfer t, uint64_t at) {
        ++guards;
        // Corrupt only the copy presented to the application, after admission.
        if (inject == Refusal::BINDING)
            ++t.channel.binding.bindingGeneration;
        if (inject == Refusal::SEQUENCE)
            ++id.generation;
        if (inject == Refusal::TRANSFER)
            t.data[0] ^= 1;
        Axis* axis = axisFor(t.channel.binding);
        if (!axis)
            return false;
        ++matched;
        if (!axis->native.ownsDownload(id, t))
            return false;
        ++preflights;
        observeEmergency(*axis, at);
        return axis->native.preflight(id, t, at, axis->emergency.possibleFault);
    }

    O::Transport transport() {
        O::Transport t;
        t.context = this;
        t.receive = [](void* p, O::ReceivedFrame& f) {
            const auto& w = static_cast<Bus*>(p)->wire;
            return w.receive(w.context, f);
        };
        t.transmit = [](void* p, const M::Frame& f, O::TransportTxId id, uint32_t epoch) {
            Bus& b = *static_cast<Bus*>(p);
            ++b.enqueued;
            return b.wire.transmit(b.wire.context, f, id, epoch);
        };
        t.takeTxReport = [](void* p, O::TxReport& report) {
            Bus& b = *static_cast<Bus*>(p);
            if (!b.wire.takeTxReport(b.wire.context, report))
                return false;
            if (report.provedUnsent && !report.transmitted)
                ++b.unsent;
            return true;
        };
        t.retire = [](void* p, O::TransportTxId id, uint32_t epoch) {
            const auto& w = static_cast<Bus*>(p)->wire;
            return w.retire(w.context, id, epoch);
        };
        t.beforeTransmit = [](void* p, O::SequenceId id, const C::SdoTransfer& work, uint64_t at) {
            return static_cast<Bus*>(p)->guard(id, work, at);
        };
        return t;
    }

    void open(Axis& axis, uint8_t slot, uint8_t node, uint32_t generation) {
        auto& t = axis.target;
        auto& binding = t.channel.binding;
        binding.logicalAxisId = 100u + slot;
        binding.endpoint.address = node;
        binding.endpoint.profile = 41;
        binding.bindingGeneration = generation;
        binding.configurationGeneration = 7;
        t.channel.clientToServerId = 0x600u + node;
        t.channel.serverToClientId = 0x580u + node;
        t.nodeGeneration = 11;
        C::NetworkRoute network;
        network.binding = binding;
        network.generation = t.nodeGeneration;
        network.heartbeatId = 0x700u + node;
        network.emcyId = 0x80u + node;
        // Distinct simulated servers, exclusive use and empty initial queues.
        CHECK(services.configure(slot, t.channel, true, true));
        CHECK(services.configureNetwork(slot, network, C::NetworkObserver(), now));
        const auto* snapshot = services.node(slot);
        CHECK(snapshot && !snapshot->emcyCount && !snapshot->emcyTime.present);
        axis.networkSlot = slot;
        axis.emergency.route = network;
        axis.emergency.handledCount = 0;
        axis.emergency.handledThroughUs = now;
        O::SdoReuse reuse;
        reuse.policy = O::SdoReusePolicy::NONE;
        CHECK(owner.setSdoReuse(binding, reuse, now));
        CHECK(axis.native.open(t, L::SettingsModel::CL86_C, uint8_t(slot + 1), now));
    }

    Bus()
        : adapter(services, sdk.driver()), wire(adapter.transport()),
          owner(services, transport(), 73), motor(owner), peer(owner) {
        E::TwaiConfig config;
        config.txPin = 4;
        config.rxPin = 5;
        config.bitrate = 250000;
        config.sdkTxQueueDepth = 1;
        config.rxQueueDepth = 4;
        CHECK(adapter.start(config));
        // Resample faults and the board permit before each ordinary SDK attempt.
        // The adapter excludes best-effort stops from this callback.
        adapter.setDownloadInterlock(this, [](void* p, const C::SdoTransfer& t, uint64_t at) {
            Bus& b = *static_cast<Bus*>(p);
            ++b.interlocks;
            Axis* axis = b.axisFor(t.channel.binding);
            if (axis != &b.motor || !axis->native.ownsDownload(axis->native.sequence(), t))
                return false;
            b.observeEmergency(*axis, at);
            if (axis->emergency.possibleFault) {
                // Mark the exact action withdrawn. The adapter reports the held frame unsent.
                axis->native.preflight(axis->native.sequence(), t, at, true);
                return false;
            }
            return b.permitted;
        });
        open(motor, 0, 1, 3);
        open(peer, 1, 2, 3);
        turn();
        CHECK(!enqueued && !sdk.attempts);
    }

    void turn() {
        ++now;
        O::ServiceBudget budget;
        budget.rx = budget.events = 8;
        budget.tx = budget.starts = 2;
        adapter.pollEvents(owner, now);
        CHECK(owner.service(now, budget));
        motor.common.service(now);
        peer.common.service(now);
        adapter.promote(owner, now);
    }

    void reply(uint32_t raw = 0, unsigned size = 0) {
        M::Frame f = sdk.last;
        CHECK(size == 0 ? (f.data[0] & 0xe0) == 0x20 : f.data[0] == 0x40);
        f.id -= 0x80;
        f.data[0] = size == 0 ? 0x60 : size == 1 ? 0x4f : size == 2 ? 0x4b : 0x43;
        for (unsigned i = 0; i < 4; ++i)
            f.data[4 + i] = uint8_t(raw >> (8 * i));
        sdk.push(f, now + 1);
        turn();
    }

    void readMode(Axis& axis, const M::Frame* late = nullptr) {
        const unsigned before = sdk.sent;
        CHECK(axis.common.prepareReadMode(now + 10000, now));
        turn();
        turn();
        CHECK(sdk.sent == before + 1 && sdk.last.id == axis.target.channel.clientToServerId);
        CHECK(indexOf(sdk.last) == 0x6041);
        if (late) {
            sdk.push(*late, now + 1);
            turn();
            CHECK(axis.read.state == M::ReadState::ACTIVE && !axis.read.cursor);
            CHECK(sdk.sent == before + 1);
        }
        reply(0x8037, 2);
        turn();
        CHECK(sdk.sent == before + 2 && indexOf(sdk.last) == 0x6061);
        reply(1, 1);
        M::AxisMode mode;
        CHECK(axis.common.getMode(mode) && mode == M::AxisMode::POSITION);
        turn();
        CHECK(sdk.sent == before + 2 && !adapter.txDepth());
    }
};
} // namespace InstalledHost
