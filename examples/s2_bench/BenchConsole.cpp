// SPDX-License-Identifier: MIT
#include "BenchConsole.h"
#include "ProbeConsoleText.h"
#include <MotorControlCAN/profiles/lichuan_c/Velocity.h>
#include <cstdio>
#include <cstring>
#include <new>

// Helpers whose locals must not join take()'s frame, which sits under the console's deepest dispatch
// chain (scripts/check_stack.py): they return before take() feeds the console.
#if defined(__GNUC__) || defined(__clang__)
#define BENCH_CONSOLE_NOINLINE __attribute__((noinline))
#elif defined(_MSC_VER)
#define BENCH_CONSOLE_NOINLINE __declspec(noinline)
#else
#define BENCH_CONSOLE_NOINLINE
#endif

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace {
bool is(const char* a, const char* b) {
    return !std::strcmp(a, b);
}
bool oneOf(const char* name, const char* const* names, size_t count) {
    for (size_t n = 0; n < count; ++n)
        if (is(name, names[n]))
            return true;
    return false;
}
bool sameTarget(const L::ReadTarget& a, const L::ReadTarget& b) {
    return a.nodeGeneration == b.nodeGeneration && M::sameBinding(a.channel.binding, b.channel.binding) &&
           a.channel.clientToServerId == b.channel.clientToServerId &&
           a.channel.serverToClientId == b.channel.serverToClientId;
}
ProbeCallbacks consoleCallbacks(void* self, bool (*clock)(void*, uint64_t&), bool (*write)(void*, uint8_t)) {
    ProbeCallbacks callbacks;
    callbacks.context = self;
    callbacks.nowUs = clock;
    callbacks.writeByte = write; // No readByte: complete lines are fed directly, after the gate.
    return callbacks;
}
// The console routes that admit a motion operation, as the route kind whose caps count them. Home has
// no motion weight on the bench and no console prerequisite here: the console refuses it itself.
RouteKind admissionKind(const ConsoleLine& line) {
    const char* name = line.token(0);
    if (is(name, "moveby") || is(name, "moveto") || is(name, "move"))
        return RouteKind::MOVE;
    if (is(name, "velocity") && !is(line.token(1), "read"))
        return RouteKind::VELOCITY;
    if (is(name, "enable"))
        return RouteKind::ENABLE;
    // Prompt 57's regular commands: one 6060 write, as the mode routes count it, and one 6040 release word.
    if (is(name, "mode"))
        return is(line.token(2), "3") ? RouteKind::MODE_THREE : RouteKind::MODE_ONE;
    if (is(name, "motor-release"))
        return RouteKind::RELEASE;
    if (is(name, "alarm-clear"))
        return RouteKind::CLEAR_ALARM;
    if (is(name, "position-clear"))
        return RouteKind::COUNTER_ZERO;
    return RouteKind::NONE;
}
// The ids that show what a forwarded line admitted: the ordinary result and each stop's.
struct Admitted {
    uint32_t normal = 0, halt = 0, fast = 0;
};
Admitted admitted(const BenchAxis* axis) {
    Admitted ids;
    if (!axis)
        return ids;
    const ProbeMotion& m = axis->motion;
    ids.normal = m.retained() ? m.normalResult().id : 0;
    ids.halt = m.stopRetained(L::StopKind::HALT) ? m.stopResult(L::StopKind::HALT)->result.id : 0;
    ids.fast = m.stopRetained(L::StopKind::QUICK_STOP) ? m.stopResult(L::StopKind::QUICK_STOP)->result.id : 0;
    return ids;
}
// A fresh arming names only an attended experiment. No successful change promotes these gates,
// and rearming without the explicit flag withdraws both kinds' old permission.
BENCH_CONSOLE_NOINLINE M::Status changePrerequisites(BenchAxis& axis, const RoutePlan& plan) {
    L::MoveReplacementEvidence move;
    L::VelocityChangeEvidence velocity;
    if (plan.allowChanges && plan.kind == RouteKind::ARM_MOVE) {
        move.gate = L::MoveChangeGate::ATTENDED_EXPERIMENT;
        move.record = plan.trial;
        move.model = L::SettingsModel::CL86_C;
        move.firmware = plan.firmware;
    } else if (plan.allowChanges && plan.kind == RouteKind::ARM_VELOCITY) {
        velocity.gate = L::VelocityGate::ATTENDED_EXPERIMENT;
        velocity.record = plan.trial;
        velocity.model = L::SettingsModel::CL86_C;
        velocity.firmware.deviceType = plan.firmware.deviceType;
        velocity.firmware.hardwareVersion = plan.firmware.hardwareVersion;
        velocity.firmware.softwareVersion = plan.firmware.softwareVersion;
        velocity.firmware.vendorId = plan.firmware.vendorId;
        velocity.firmware.productCode = plan.firmware.productCode;
        velocity.firmware.revision = plan.firmware.revision;
        velocity.firmware.modelCode = plan.firmware.modelCode;
        velocity.firmware.firmwareCode = plan.firmware.firmwareCode;
        velocity.maximumForwardRpm = plan.rpm;
    }
    // No independently measured command/feedback relation is installed. Same-endpoint changes need
    // none; a changed endpoint remains refused by the ordinary profile's relation check.
    const M::Status status = axis.motion.setMoveReplacementPrerequisites(move, nullptr);
    return status ? axis.motion.setVelocityChangePrerequisites(velocity) : status;
}
} // namespace

BenchActivity benchActivity(const BenchHolds& h) noexcept {
    BenchActivity activity;
    const RouteRecord* r = h.trial;
    activity.wire = h.soak || h.records || h.nmt || h.capture || (r && r->unsettled);
    if (r && !r->terminal) {
        activity.routeNode = r->plan.node;
        activity.observerNode = r->plan.observer;
        activity.pairedNode = r->pairedNode;
    }
    activity.listing = h.listing;
    activity.holdOutput = h.retained || (h.nmt && h.nmtUnreported);
    return activity;
}
const char* trialLineRefusal(const BenchHolds& h) noexcept {
    if (h.console)
        return "console";
    if (h.capture)
        return "capture";
    if (!h.controller || h.soak || h.dumping || h.listing || h.nmt || h.records || h.trial)
        return "state";
    return nullptr;
}
const char* soakLineRefusal(const BenchHolds& h, bool commissioningPinned) noexcept {
    if (h.soak)
        return "busy";
    if (commissioningPinned)
        return "commissioning";
    return trialLineRefusal(h);
}
const char* dumpRefusal(const BenchHolds& h, bool terminal) noexcept {
    if (!terminal || h.dumping)
        return "unavailable";
    return nullptr;
}
const char* startupBenchRefusal(bool engaged, uint8_t command, bool line) noexcept {
    if (!engaged)
        return nullptr;
    // A complete route line would reach the raw producers, which bypass the reboot gate.
    if (line)
        return "startup-policy";
    // Inspection (p, s, L), the console premise (o), a route line's first byte (refused whole above) and line ends.
    return command == 'p' || command == 's' || command == 'T' || command == 'L' || command == 'o' ||
                   command == '\r' || command == '\n'
               ? nullptr
               : "startup-policy";
}

ConsoleGate benchConsoleGate(const ConsoleLine& line) noexcept {
    const char* name = line.token(0);
    const char* first = line.token(1);
    // `startup end` and `startup age` send nothing, but they change the shared policy: the raw producers' gate and
    // the owner's evidence-age caps.
    if ((is(name, "startup") && (is(first, "start") || is(first, "end") || is(first, "age"))) ||
        ((is(name, "config") || is(name, "log")) && is(first, "save")) ||
        (is(name, "log") && is(first, "reset-test")))
        return ConsoleGate::IDLE_BENCH;
    if (is(name,"job"))
        return is(first,"start") ? ConsoleGate::IDLE_BENCH : ConsoleGate::ALWAYS;
    if (is(name,"repair") && (is(first,"apply") || is(first,"reconcile") || is(first,"incident") || is(first,"set") ||
        (is(first,"schedule") && line.count == 4) || (is(first,"bus-policy") && line.count == 4)))
        return ConsoleGate::IDLE_BENCH;
    if (is(name, "sync"))
        return is(first, "inspect") || is(first, "timing") || is(first, "latency") || is(first, "disarm")
                   ? ConsoleGate::ALWAYS
                   : ConsoleGate::IDLE_BENCH;
    if (is(name, "recover"))
        return ConsoleGate::NEVER;
    if (is(name, "discover"))
        return is(first, "inspect") || is(first, "cancel") || is(first, "release") ? ConsoleGate::ALWAYS
                                                                                   : ConsoleGate::IDLE_LISTING;
    // Every route that admits owner work, changes the shared selection, the owner's counters or a
    // binding's configuration epoch, or drains the owner's diagnostic copies. `rpdo` and `node-setting`
    // (prompt 61) write and read through the owner in every form; they were missing until 2026-12-10.
    static const char* const work[] = {"host",        "useaddr",       "probe",          "read",
                                       "nmt",         "capture-read",  "communication",  "persistence",
                                       "driver",      "io",            "control",        "tuning",
                                       "velocity",    "move",          "moveby",         "moveto",
                                       "enable",      "stop",          "alarm-clear",    "position-clear",
                                       "stepsperturn", "mode",         "motor-release",  "rpdo",
                                       "node-setting"};
    if (oneOf(name, work, sizeof work / sizeof work[0]))
        return ConsoleGate::IDLE_BENCH;
    if ((is(name, "limits") && (is(first, "guard") || is(first, "travel"))) ||
        (is(name, "axis") && is(first, "config") && is(line.token(2), "set") &&
         is(line.token(3), "soft-limits")))
        return ConsoleGate::IDLE_BENCH;
    if ((is(name, "home") && !is(first, "methods")) || (is(name, "monitor") && !is(first, "off")) ||
        (is(name, "pdo") && is(first, "apply")) || (is(name, "axis") && is(first, "origin")) ||
        (is(name, "stats") && line.count > 1 && !is(first, "times")) || (is(name, "debug") && line.count > 1 && !is(first, "off")) ||
        (is(name, "motion-profile") && (is(first, "read") || is(first, "restore"))))
        return ConsoleGate::IDLE_BENCH;
    return ConsoleGate::ALWAYS;
}

BenchConsole::BenchConsole(FirmwareProbe& firmware, MotorControlCAN::CANOPEN::SdoClient& services,
                           const BenchConsoleStorage& storage) noexcept
    : firmware_(firmware), platform_(consoleCallbacks(this, clock, write)),
      device_(*new (storage.device) ProbeDevice(firmware.app(), firmware.owner(), services, &firmware.evidence())),
      console_(*new (storage.console) ProbeConsole(firmware.app(), firmware.owner(), platform_)),
      sync_(firmware.owner()), groupStop_(firmware.app(), firmware.owner(), groupRows_, BENCH_ROUTE_SLOTS) {
    console_.attachNodeTable(firmware.nodes());
    console_.attachSync(sync_);
    console_.attachGroupStop(groupStop_);
    console_.attachDevice(device_);
    ConsoleBusSource bus; // `drv bus`: the TWAI error counters, shared with the bench's `L` lines.
    bus.context = &firmware;
    bus.read = readConsoleBus;
    console_.attachBus(bus);
    // `bitrate reopen` (prompt 61 B1, 2026-12-11): the next owner recovery reopens the controller at the selected
    // bitrate in this MCU boot, as on the probe console image. It never sets a drive's bitrate (DIP SW6/SW7).
    ConsoleBitrateSource rate;
    rate.context = &firmware;
    rate.select = selectConsoleBitrate;
    console_.attachBitrate(rate);
    policy();
    // A console placed again after close() starts from the table's current rows, as one that has seen them:
    // applyArming then resets nothing a later edit has not changed.
    for (unsigned slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
        const auto* row = firmware.nodes().entry(slot);
        generation_[slot] = row ? row->generation : 0;
    }
}
BenchConsole::~BenchConsole() {
    if (route_)
        route_->setDiagnosticTap(nullptr, nullptr);
    // ProbeConsole::attachNodeTable's two registrations; the table has no other observer or application guard.
    firmware_.nodes().setChangeObserver(nullptr, nullptr);
    firmware_.nodes().setApplicationGuard(nullptr, nullptr, nullptr);
    firmware_.app().detachDevice(device_);
    console_.~ProbeConsole();
    device_.~ProbeDevice();
}
BenchConsole* BenchConsole::place(FirmwareProbe& firmware, C::SdoClient& services, const BenchAllocator& allocator) noexcept {
    if (!allocator.allocate || !allocator.release)
        return nullptr;
    // Largest first: ProbeConsole is larger than ProbeDevice, and placing the device first can take the only
    // block that holds the console.
    BenchBlock blocks[3];
    blocks[0].size = sizeof(ProbeDevice);
    blocks[0].alignment = alignof(ProbeDevice);
    blocks[1].size = sizeof(ProbeConsole);
    blocks[1].alignment = alignof(ProbeConsole);
    blocks[2].size = sizeof(BenchConsole);
    blocks[2].alignment = alignof(BenchConsole);
    if (reserveLargestFirst(allocator, blocks, 3) != 7u) {
        for (const auto& block : blocks)
            if (block.memory)
                allocator.release(allocator.context, block.memory); // Nothing was constructed in it.
        return nullptr;
    }
    BenchConsoleStorage storage;
    storage.device = blocks[0].memory;
    storage.console = blocks[1].memory;
    BenchConsole* console = new (blocks[2].memory) BenchConsole(firmware, services, storage);
    console->heap_ = allocator;
    return console;
}
const char* BenchConsole::closeRefusal() const noexcept {
    if (commissioning_)
        return "commissioning";
    for (const BenchAxis* axis : axes_)
        if (axis)
            return "axis";
    // State a new console would not have: dropping it would be silent.
    for (const auto& entry : kept_)
        if (entry.node)
            return "baseline";
    for (unsigned node = 1; node <= 127; ++node)
        if (console_.persistenceAttempts(node))
            return "persistence";
    // Backlog S71 (2026-12-14): an engaged or running recipe stays; an idle one goes back with the console.
    if (const char* keep = console_.startupKeeps())
        return keep;
    // Work in progress or retained for a reply.
    if (holds())
        return "console";
    if (sync_.retained() || sync_.active())
        return "sync";
    if (groupStop_.memberCount())
        return "group";
    if (runtime_ && !runtime_->idle())
        return "runtime";
    if (collecting_)
        return "input";
    if (!console_.drained() || outputPending() || notice_[0])
        return "output";
    return nullptr;
}
const char* BenchConsole::close(BenchConsole*& console) noexcept {
    if (!console)
        return "none";
    if (!console->heap_.release)
        return "fixed";
    if (const char* refusal = console->closeRefusal())
        return refusal;
    // The placed recipe borrows the device helper, so it goes back first; closeRefusal() made sure it can.
    if (!console->console_.releaseStartup())
        return "startup";
    // The executor's only pointer back into this console and the supervisor's into the executor go first;
    // idle() above made sure that this cannot refuse.
    if (console->runtime_ && !console->runtime_->detachConsole())
        return "runtime";
    console->runtime_ = nullptr;
    const BenchAllocator heap = console->heap_;
    // Placement new returned each block's start, so these are the addresses the allocator granted.
    void* const blocks[3] = {&console->device_, &console->console_, console};
    console->~BenchConsole();
    console = nullptr;
    for (void* block : blocks)
        heap.release(heap.context, block);
    return nullptr;
}
bool BenchConsole::policy() noexcept {
    if (policySet_)
        return true;
    // Both specimens answer 1009 and 100A in one byte (packet 4; sdkconfig.optak_s2_smoke and
    // FirmwareSmoke read them so). ProbeDevice scopes the width to identity reads; nothing detects
    // it. Each binding supplies its service timeout. Retained work can postpone the width change.
    L::ReadOptions options;
    options.identityWidths = L::IdentityWidths::MEASURED_U8;
    policySet_ = device_.setReadOptions(options);
    return policySet_;
}
bool BenchConsole::clock(void* context, uint64_t& output) {
    return static_cast<BenchConsole*>(context)->firmware_.platform().nowUs(output);
}
// The console platform's byte sink. Bytes collect until the record's newline; the newline is
// accepted only once the whole record is in the UART queue, so a held or full queue keeps it, and
// the console's delivery fence, unpassed.
bool BenchConsole::write(void* context, uint8_t byte) {
    BenchConsole& self = *static_cast<BenchConsole*>(context);
    if (self.stagedSize_ + 1u >= sizeof self.staged_)
        return false; // No console record is this long; refusing keeps the queue intact.
    if (byte != '\n') {
        self.staged_[self.stagedSize_++] = byte;
        return true;
    }
    self.staged_[self.stagedSize_] = '\n';
    if (self.hold_ || !self.firmware_.platform().writeOutput(self.staged_, self.stagedSize_ + 1u))
        return false;
    self.stagedSize_ = 0;
    return true;
}
bool BenchConsole::open(uint32_t bitrate) noexcept {
    HostInterfaceFacts facts;
    facts.interfaceKnown = true;
    facts.interfaceId = 0; // The image's one local physical interface.
    facts.bitrateKnown = true;
    facts.bitrateBitsPerSecond = bitrate;
    return bitrate != 0 && firmware_.app().setHostInterfaceFacts(facts);
}
bool BenchConsole::attachRoute(BenchRoute& route) noexcept {
    if (route_ && route_ != &route)
        return false;
    // A console placed again after close() takes the route as it is: an arming record still named from before
    // was handed to the closed console, whose axes were given back, so it counts as consumed and is never
    // applied, or refused with reason=memory, here. A first console has none: an arming needs the console.
    if (!route_ && (route.armedPair(arming_, pairArming_) || route.armed(arming_)) &&
        slotFor(arming_.plan.node) < BENCH_ROUTE_SLOTS)
        consumedTrial_[slotFor(arming_.plan.node)] = arming_.plan.trial;
    route_ = &route;
    route.setDiagnosticTap(&console_, [](void* context, const MotorControlCANOwner::Diagnostic& copy) {
        static_cast<ProbeConsole*>(context)->observeDiagnostic(copy);
    });
    console_.setFaultHoldLookup(this, [](void* context, uint32_t axis) -> EnableFaultHold* {
        auto& bench = *static_cast<BenchConsole*>(context);
        for (unsigned slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
            const unsigned node = bench.nodeAt(slot);
            const auto* channel = bench.firmware_.services().channel(uint8_t(slot));
            if (channel && channel->binding.logicalAxisId == axis)
                return &bench.route_->enableFaultHold(node);
        }
        return nullptr;
    });
    return true;
}
bool BenchConsole::attachCommissioning(unsigned node, ProbeCommissioning& commissioning) noexcept {
    if (commissioning_ || slotFor(node) >= BENCH_ROUTE_SLOTS || !axes_[slotFor(node)] ||
        !commissioning.usesOwner(firmware_.owner()) || !console_.attachCommissioning(commissioning))
        return false;
    commissioning_ = &commissioning;
    commissioningNode_ = node;
    commissioningSlot_ = slotFor(node);
    // This node's kept baseline only; the helper refuses it unless idle and the library's drive facts match.
    // The entry stays: detachCommissioning writes the helper's baseline back to it, a newer one included.
    if (const L::NodeSettingBaseline* kept = keptBaseline(node)) {
        const auto& binding = commissioning.target().channel.binding;
        if (kept_[keepEntry(node)].generation == binding.bindingGeneration &&
            kept->target.channel.binding.logicalAxisId == binding.logicalAxisId)
            commissioning.adoptNodeBaseline(*kept);
    }
    return true;
}
const char* BenchConsole::beginRoute(BenchRoute& route, const RoutePlan& plan, const AxisPlacement& placement,
                                     uint64_t now) noexcept {
    if (!attachRoute(route))
        return "console";
    if (isArming(plan.kind)) {
        const auto place = [&](unsigned node) {
            return placement.place && placement.place(placement.context, node) && hasAxis(node);
        };
        const bool pair = isArmingPair(plan.kind);
        const unsigned peer = pair ? route.pairNode(plan.node) : 0;
        if (pair && !peer)
            return "pair";
        if (!place(plan.node) || (pair && !place(peer)))
            return "memory";
    }
    return route.begin(plan, now);
}
bool BenchConsole::attachAxis(unsigned node, BenchAxis& axis) noexcept {
    if (slotFor(node) >= BENCH_ROUTE_SLOTS || axes_[slotFor(node)] || !axis.motion.matches(firmware_.app(), firmware_.owner()))
        return false;
    axes_[slotFor(node)] = &axis;
    return true;
}
BenchAxis* BenchConsole::placeAxis(unsigned node, AxisSession& session, EnableFaultHold& hold,
                                   const BenchAllocator& allocator) noexcept {
    if (slotFor(node) >= CAN_RUNTIME_AXES || slotFor(node) >= BENCH_ROUTE_SLOTS || !session.usesOwner(firmware_.owner()))
        return nullptr;
    BenchAxis*& axis = axes_[slotFor(node)];
    if (axis)
        return &axis->motion.session() == &session ? axis : nullptr;
    if (!allocator.allocate || !allocator.release)
        return nullptr;
    BenchBlock blocks[3];
    blocks[0].size = sizeof(ProbeMotion);
    blocks[0].alignment = alignof(ProbeMotion);
    blocks[1].size = sizeof(BenchAxis);
    blocks[1].alignment = alignof(BenchAxis);
    blocks[2].size = sizeof(AxisRecords);
    blocks[2].alignment = alignof(AxisRecords);
    if (reserveLargestFirst(allocator, blocks, 3) != 7u) {
        for (const auto& block : blocks)
            if (block.memory)
                allocator.release(allocator.context, block.memory);
        return nullptr;
    }
    AxisRecords* records = new (blocks[2].memory) AxisRecords();
    axis = new (blocks[1].memory) BenchAxis(firmware_, session, blocks[0].memory, *records, &hold);
    records_[slotFor(node)] = records;
    placedOver_[slotFor(node)] = &session;
    placedBy_[slotFor(node)] = allocator;
    return axis;
}
BENCH_CONSOLE_NOINLINE const char* BenchConsole::disarmAxis(unsigned node) noexcept {
    const unsigned slot = slotFor(node);
    if (slot >= BENCH_ROUTE_SLOTS)
        return "node";
    BenchAxis* axis = axes_[slot];
    if (!axis)
        return "none";
    if (!records_[slot])
        return "fixed";
    ProbeMotion& motion = axis->motion;
    if (holds())
        return "console";
    if (axisHeld(node) || motion.preparing())
        return "axis";
    RecordView view;
    for (unsigned i = 0; i < RECORD_SLOTS; ++i)
        if (motion.showRecord(RecordSlot(i), view))
            return "records";
    // A route record of this node holds its arming handoff or its session; the console consumes an arming
    // from that record, so the blocks stay until it is released.
    if (const RouteRecord* held = route_ ? route_->record() : nullptr)
        if (held->plan.node == node || held->plan.observer == node || held->pairedNode == node)
            return "route";
    // The helper borrows this axis's target: an idle one is detached (its baseline kept), a held one stays.
    if (commissioning_ && commissioningSlot_ == slot && !detachCommissioning())
        return "commissioning";
    // The console's attachment, if the arming reached it: refused while an operation, a runtime lane or a
    // group stop still refers to it. Nothing else keeps a pointer to the motion.
    for (const auto& attachment : console_.motions_)
        if (attachment.motion == &motion && !console_.detachMotion(motion.target().channel.binding.logicalAxisId))
            return "console";
    const BenchAllocator allocator = placedBy_[slot];
    AxisRecords* records = records_[slot];
    void* motionMemory = &motion;
    axes_[slot] = nullptr;
    records_[slot] = nullptr;
    placedOver_[slot] = nullptr;
    placedBy_[slot] = BenchAllocator();
    startupPlaced_[slot] = false;
    budgets_[slot] = StopBudget(); // A new arming names them again.
    if (attached_ == node)
        attached_ = 0;
    axis->~BenchAxis(); // Destroys the motion in its own block.
    records->~AxisRecords();
    allocator.release(allocator.context, motionMemory);
    allocator.release(allocator.context, axis);
    allocator.release(allocator.context, records);
    return nullptr;
}
const char* BenchConsole::startupAxisRefusal(unsigned node) const noexcept {
    const StartupChecks* startup = console_.startup_;
    if (!console_.startupEngaged() || !startup || !startup->started())
        return "startup";
    const unsigned slot = slotFor(node);
    // The bench slot is the startup lane: StartupChecks::ensureRoutes binds lane L to logical axis L + 1.
    if (!node || slot >= BENCH_ROUTE_SLOTS || slot >= CAN_RUNTIME_AXES || slot >= AXIS_SETTINGS_CAPACITY ||
        !firmware_.nodes().controlled(slot))
        return "node";
    // While the recipe runs, startupAllowsDispatch refuses ordinary lines anyway; once it is idle the notice's
    // motion_allowed is the gate that the finished pass or recheck left.
    if (startup->busy() || startup->holdsNode(slot))
        return "checking";
    L::ReadTarget live;
    if (!device_.target(slot, live) || firmware_.services().unresolved(uint8_t(slot)))
        return "route";
    if (live.channel.binding.logicalAxisId != slot + 1 || !console_.startupAxisSettings(live.channel.binding))
        return "table";
    if (activity_.wire || node == activity_.routeNode || node == activity_.observerNode || node == activity_.pairedNode)
        return "bench";
    return nullptr;
}
BENCH_CONSOLE_NOINLINE const char* BenchConsole::followStartupAxis(unsigned node, AxisSession& session,
                                                                   uint64_t now) noexcept {
    if (const char* refusal = startupAxisRefusal(node))
        return refusal;
    const unsigned slot = slotFor(node);
    BenchAxis* x = axes_[slot];
    if (!x || &x->motion.session() != &session)
        return "axis";
    ProbeMotion& motion = x->motion;
    L::ReadTarget live;
    if (!device_.target(slot, live))
        return "route";
    const uint32_t lane = live.channel.binding.logicalAxisId;
    const bool attached = console_.motionForAxis(lane) == &motion;
    const bool atLive = M::sameBinding(x->target.channel.binding, live.channel.binding) &&
                        x->target.nodeGeneration == live.nodeGeneration;
    // The steady state: nothing to do, every turn.
    if (attached && atLive && motion.current())
        return nullptr;
    if (notice_[0])
        return "notice";
    if (axisHeld(node) || motion.preparing())
        return "held";
    const MotorControlCANOwner::Sequence* held =
        session.isOpen() ? firmware_.owner().sequence(session.sequence()) : nullptr;
    const bool current = held && held->nodeGeneration == live.nodeGeneration &&
                         M::sameBinding(session.binding(), live.channel.binding);
    // A reservation that is no longer current supports no stop (withdrawIfStale), so closing loses nothing. This is
    // StartupChecks::startStep's retirement, also for a binding change that its lookup by binding cannot find.
    if (session.isOpen() && !current && (session.closeDropsStopEvidence() || !session.close()))
        return "session";
    const bool opening = !session.isOpen();
    if (opening || !atLive || !M::sameBinding(x->axis.binding, live.channel.binding)) {
        // As SelectedAxis::follow: the live route, the startup row's units and native limits, no reference. The
        // rate basis is the bench's integer motor rpm, as arm() names it. Nothing of an earlier arming is current.
        const AxisSettings* row = console_.startupAxisSettings(live.channel.binding);
        M::AxisConfig axis;
        axis.binding = live.channel.binding;
        axis.nativeRateBasis = M::NativeRateBasis::MOTOR_TURNS;
        axis.nativeVelocityTime = M::TimeUnit::MINUTE;
        axis.units = row->units;
        axis.nativeMinimum = row->minimumSteps;
        axis.nativeMaximum = row->maximumSteps;
        if (!M::validateAxisConfig(axis))
            return "settings";
        x->target = live;
        x->axis = axis;
        x->reference = M::AxisReference();
        x->armedTrial = 0;
        x->armedKind = RouteKind::NONE;
        budgets_[slot] = StopBudget();
    }
    if (opening) {
        if (firmware_.app().openAxis(session, live, L::SettingsModel::CL86_C, now) != &session)
            return "session";
        // An open session without a reservation would refuse every later command (BenchRoute::begin keeps none).
        if (!firmware_.owner().sequence(session.sequence())) {
            session.close();
            return "reservation";
        }
    }
    if (!motion.current())
        return "session";
    if (!attached && !console_.attachMotion(motion))
        return "attach";
    // An EMCY before this attachment is not this console's (fault()), as at an arming.
    const C::NodeSnapshot* snapshot = firmware_.services().node(uint8_t(slot));
    emcyBaseline_[slot] = snapshot ? snapshot->emcyCount : 0;
    std::snprintf(notice_, sizeof notice_,
                  "CONSOLE startup axis node=%u lane=%u attached; motion_allowed=%u, nothing sent\n", node,
                  unsigned(lane - 1), unsigned(console_.startupMotionAllowed(live.channel.binding)));
    return nullptr;
}
BENCH_CONSOLE_NOINLINE void BenchConsole::followStartupAxes(const AxisPlacement& placement, uint64_t now) noexcept {
    if (!console_.startupEngaged()) {
        endStartupAxes();
        return;
    }
    if (!placement.place)
        return;
    const unsigned selected = selectedTableNode();
    if (selected != yieldSelection_) {
        // A new selection is tried at once and reports its own refusal.
        yieldSelection_ = selected;
        yieldTried_ = false;
        if (selected) {
            startupRefused_[slotFor(selected)] = false;
            startupRetryUs_[slotFor(selected)] = 0;
        }
    }
    // The selected node first: on a heap with room for one startup axis, the operator's selection decides.
    unsigned order[BENCH_ROUTE_SLOTS];
    unsigned count = 0;
    if (selected)
        order[count++] = slotFor(selected);
    for (unsigned slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot)
        if (!selected || slot != slotFor(selected))
            order[count++] = slot;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned slot = order[i];
        const unsigned node = nodeAt(slot);
        // One notice per response, and none while a console record is still on its way out, which the notice
        // would split: the rest waits for a later pass.
        if (notice_[0] || !console_.drained() || outputPending())
            return;
        if (!node || startupAxisRefusal(node))
            continue;
        if (!axes_[slot]) {
            if (startupRefused_[slot] && now < startupRetryUs_[slot])
                continue;
            bool placed = placement.place(placement.context, node);
            unsigned yielded = 0;
            // Once per selection, so that two placements that both fail do not trade the heap every second.
            if (!placed && node == selected && !yieldTried_ && (yielded = yieldStartupAxis(node)) != 0) {
                yieldTried_ = true;
                const unsigned other = slotFor(yielded);
                startupRefused_[other] = true; // The notice below says why; its retry waits as a refusal's does.
                startupRetryUs_[other] = now + 1000000;
                placed = placement.place(placement.context, node);
            }
            placed = placed && axes_[slot];
            if (yielded && placed)
                std::snprintf(notice_, sizeof notice_,
                              "CONSOLE startup axis node=%u detached for node=%u reason=memory; nothing sent\n",
                              yielded, node);
            else if (yielded)
                std::snprintf(notice_, sizeof notice_,
                              "CONSOLE startup axis node=%u refused reason=memory; node=%u detached, nothing sent\n",
                              node, yielded);
            else if (!placed && !startupRefused_[slot])
                std::snprintf(notice_, sizeof notice_,
                              "CONSOLE startup axis node=%u refused reason=memory; nothing sent\n", node);
            if (!placed) {
                startupRefused_[slot] = true;
                startupRetryUs_[slot] = now + 1000000;
                continue;
            }
            startupPlaced_[slot] = true;
        }
        startupRefused_[slot] = false;
        if (placedOver_[slot]) // An attachAxis axis is the caller's own and stays as it is.
            followStartupAxis(node, *placedOver_[slot], now);
    }
}
BENCH_CONSOLE_NOINLINE void BenchConsole::endStartupAxes() noexcept {
    for (unsigned slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
        if (!startupPlaced_[slot])
            continue;
        // One notice per response, as followStartupAxes writes them; the rest waits for a later pass.
        if (notice_[0] || !console_.drained() || outputPending())
            return;
        startupPlaced_[slot] = false;
        const unsigned node = nodeAt(slot);
        const BenchAxis* axis = axes_[slot];
        // Only an axis no arming named, as yieldStartupAxis gives back: its stop is the bench route's alone.
        if (!node || !axis || axis->armedTrial || budgets_[slot].named)
            continue;
        if (const char* kept = disarmAxis(node))
            std::snprintf(notice_, sizeof notice_, "CONSOLE startup ended; node=%u kept reason=%s, nothing sent\n",
                          node, kept);
        else
            std::snprintf(notice_, sizeof notice_, "CONSOLE startup ended; node=%u detached, nothing sent\n", node);
    }
}
unsigned BenchConsole::yieldStartupAxis(unsigned node) noexcept {
    if (startupAxisRefusal(node))
        return 0;
    for (unsigned slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
        const unsigned other = nodeAt(slot);
        const BenchAxis* axis = axes_[slot];
        // Only an axis no arming named: its stop is the bench route's alone, as before any arming.
        if (!other || other == node || !axis || axis->armedTrial || budgets_[slot].named)
            continue;
        if (!disarmAxis(other))
            return other;
    }
    return 0;
}
unsigned BenchConsole::selectedTableNode() const noexcept {
    const L::ReadTarget* selected = firmware_.app().selected();
    if (!selected)
        return 0;
    for (unsigned slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
        L::ReadTarget live;
        if (nodeAt(slot) && device_.target(slot, live) &&
            M::sameBinding(live.channel.binding, selected->channel.binding))
            return nodeAt(slot);
    }
    return 0;
}
unsigned BenchConsole::keepEntry(unsigned node) const noexcept {
    unsigned free = BENCH_ROUTE_SLOTS;
    for (unsigned i = 0; i < BENCH_ROUTE_SLOTS; ++i) {
        if (node && kept_[i].node == node)
            return i;
        if (!kept_[i].node && free == BENCH_ROUTE_SLOTS)
            free = i;
    }
    return free;
}
const L::NodeSettingBaseline* BenchConsole::keptBaseline(unsigned node) const noexcept {
    const unsigned i = keepEntry(node);
    return node && i < BENCH_ROUTE_SLOTS && kept_[i].node == node ? &kept_[i].baseline : nullptr;
}
bool BenchConsole::commissioningHeld() const noexcept {
    return commissioning_ && (commissioning_->kind() != CommissioningKind::NONE || commissioning_->retained() ||
                              !commissioning_->preparationStatus().isOk() ||
                              (commissioning_->recordedNodeBaseline().known &&
                               keepEntry(commissioningNode_) >= BENCH_ROUTE_SLOTS));
}
bool BenchConsole::detachCommissioning() noexcept {
    if (!commissioning_)
        return true;
    if (commissioningHeld() || !console_.selectAxisServices(nullptr, nullptr))
        return false;
    // Kept for this node before the helper's memory takes another record; commissioningHeld made sure of room.
    const L::NodeSettingBaseline& recorded = commissioning_->recordedNodeBaseline();
    if (recorded.known) {
        KeptBaseline& entry = kept_[keepEntry(commissioningNode_)];
        entry.node = commissioningNode_;
        entry.generation = commissioning_->baselineBindingGeneration();
        entry.baseline = recorded;
    } else if (commissioning_->nodeBaselineRetired()) {
        // A confirmed restore wrote this node's baseline back (2026-12-11): nothing is left to restore, so its
        // entry goes and close no longer refuses "baseline". A helper that merely holds none (its adoption was
        // refused) leaves the entry as it is.
        const unsigned i = keepEntry(commissioningNode_);
        if (i < BENCH_ROUTE_SLOTS && kept_[i].node == commissioningNode_)
            kept_[i] = KeptBaseline();
    }
    commissioning_ = nullptr;
    commissioningNode_ = 0;
    commissioningSlot_ = BENCH_ROUTE_SLOTS;
    return true;
}
// A commissioning line acts on the selected axis: place the helper there unless it already is. Every
// refusal here comes before the console sees the line, so nothing is sent.
const char* BenchConsole::placeCommissioning() noexcept {
    const unsigned node = selectedNode();
    if (!placement_.place || !hasAxis(node) ||
        (commissioning_ && commissioningNode_ == node && commissioningSlot_ == slotFor(node)))
        return nullptr; // No axis to place over, or already there: the console judges the line itself.
    // A helper over another node that still holds something stays: the console then refuses the line for
    // its target, and that node's retained work is never dropped to serve this one.
    if (!detachCommissioning())
        return nullptr;
    BenchAxis& axis = *axes_[slotFor(node)];
    ProbeCommissioning* helper = placement_.place(placement_.context, axis.motion.session(), axis.target);
    if (!helper)
        return "commissioning_needs_record_arena_release_bench_record";
    return attachCommissioning(node, *helper) ? nullptr : "commissioning_attachment_refused";
}
void BenchConsole::remember() noexcept {
    const L::ReadTarget* current = firmware_.app().selected();
    selected_ = current != nullptr;
    if (current)
        selection_ = *current;
}
bool BenchConsole::sameSelection() const noexcept {
    const L::ReadTarget* current = firmware_.app().selected();
    return current ? selected_ && sameTarget(*current, selection_) : !selected_;
}
void BenchConsole::refuse(const ConsoleLine& line, const char* reason, uint64_t guardUs) noexcept {
    // The console's own refusal form (ProbeConsole::error), so a JSONL client correlates it by id.
    ConsoleText text;
    text.start(true, line.id, "reply", line.token(0));
    text.add(",\"ok\":false,\"status\":\"%s\",\"detail\":0,\"error\":", M::errToString(M::Err::INVALID_CONFIG));
    if (guardUs) {
        char message[80];
        std::snprintf(message, sizeof message, "%s=%llu", reason, static_cast<unsigned long long>(guardUs));
        text.string(message);
    } else
        text.string(reason);
    text.end(true);
    static const char fallback[] = "CONSOLE_REFUSED reason=bench; no work\n";
    if (text.valid && text.used < sizeof reply_)
        std::memcpy(reply_, text.bytes, text.used + 1);
    else
        std::memcpy(reply_, fallback, sizeof fallback);
}
// The applied arming's reads are still the route's, of the attached node and this kind.
bool BenchConsole::armingCurrent(unsigned node, RouteKind kind) noexcept {
    const BenchAxis* axis = hasAxis(node) ? axes_[slotFor(node)] : nullptr;
    return axis && axis->armedTrial && axis->armedKind == kind && axis->motion.current();
}
unsigned BenchConsole::selectedNode() const noexcept {
    const L::ReadTarget* selected = firmware_.app().selected();
    if (selected)
        for (unsigned i = 0; i < BENCH_ROUTE_SLOTS; ++i)
            if (axes_[i] && M::sameBinding(axes_[i]->target.channel.binding, selected->channel.binding))
                return nodeAt(i);
    return attached_;
}
BENCH_CONSOLE_NOINLINE const char* BenchConsole::motionRefusal(const ConsoleLine& line, uint64_t now, uint64_t& guardUs) noexcept {
    const RouteKind kind = admissionKind(line);
    unsigned node = attached_;
    if (const ProbeMotion* changed = console_.motionForChange(line)) {
        node = 0;
        for (unsigned i = 0; i < BENCH_ROUTE_SLOTS; ++i)
            if (axes_[i] && &axes_[i]->motion == changed)
                node = nodeAt(i);
    }
    return motionRefusal(node, kind, console_.motionForChange(line) != nullptr, now, guardUs);
}
const char* BenchConsole::motionRefusal(unsigned node, RouteKind kind, bool change, uint64_t now,
                                        uint64_t& guardUs) noexcept {
    // Without an attachment the console refuses the line itself and nothing is admitted.
    if (kind == RouteKind::NONE || !node || !route_)
        return nullptr;
    if (!route_->consoleMotionAllowed(node, kind))
        return "bench_motion_budget_spent";
    // The prerequisites name the route's own read storage: once a later route replaced those reads,
    // or the sessions closed, only a new arming may name them again.
    if ((kind == RouteKind::MOVE && !armingCurrent(node, RouteKind::ARM_MOVE)) ||
        (kind == RouteKind::VELOCITY && !armingCurrent(node, RouteKind::ARM_VELOCITY)))
        return "arming_reads_replaced_arm_again";
    if ((kind == RouteKind::MOVE || kind == RouteKind::VELOCITY) && !change) {
        const BenchAxis& axis = *axes_[slotFor(node)];
        M::TimingPolicy settings;
        if (!firmware_.owner().timing(axis.target.channel.binding, settings))
            return "invalid_binding";
        const uint64_t first = axis.armedState.values[0].provenance.earliestUs;
        if (now < first)
            return "arming_acquisition_after_command";
        if (M::ageGuardExceeded(first, now, settings.armingAgeUs)) {
            guardUs = settings.armingAgeUs;
            return "arming_age_us";
        }
    }
    return nullptr;
}
// The stop's state is the application's latest complete state read (AxisSession::requestStop): the
// session's last move or velocity cycle, else the arming's own read while it stands, else the session's
// empty read, which leaves only the policy's best-effort fallback. The policy's deadlines run from this
// request, as BenchRoute::startStop sets them.
BENCH_CONSOLE_NOINLINE void BenchConsole::nameStop(unsigned node, uint64_t now) noexcept {
    if (slotFor(node) >= BENCH_ROUTE_SLOTS || !axes_[slotFor(node)])
        return;
    const StopBudget& budget = budgets_[slotFor(node)];
    if (!budget.named || now > UINT64_MAX - 55000000ull * 2)
        return;
    BenchAxis& axis = *axes_[slotFor(node)];
    ProbeMotion& motion = axis.motion;
    const L::ReadContext* state = &motion.session().moveObservation();
    if (state->state != M::ReadState::SUCCEEDED && axis.armedTrial && motion.current())
        state = &axis.armedState;
    M::TimingPolicy settings;
    if (!firmware_.owner().timing(axis.target.channel.binding, settings))
        return;
    StopPolicy policy;
    policy.options.service.responseTimeoutUs = settings.responseTimeoutUs;
    policy.options.observationIntervalUs = uint64_t(budget.intervalMs) * 1000;
    // Seven fields at the queue and response budgets, as BenchRoute::startStop allows.
    policy.options.maximumAgeUs = settings.stopAgeUs;
    policy.deadlineUs = now + uint64_t(budget.deadlineMs) * 1000;
    policy.bestEffortDeadlineUs = budget.bestEffortMs ? now + uint64_t(budget.bestEffortMs) * 1000 : 0;
    motion.setStopPrerequisites(*state, policy);
}
const char* BenchConsole::lineGate(const ConsoleLine& parsed, uint64_t now, const BenchActivity& bench,
                                   uint64_t& guardUs) noexcept {
    attached_ = selectedNode();
    const bool stop = is(parsed.token(0), "stop");
    const ConsoleGate gate = benchConsoleGate(parsed);
    const bool global = is(parsed.token(0), "sync") || is(parsed.token(0), "startup") ||
                        is(parsed.token(0), "job") || is(parsed.token(0), "discover") ||
                        is(parsed.token(0), "repair") || is(parsed.token(0), "recover");
    const unsigned selected = firmware_.app().selected() ?
        unsigned(firmware_.app().selected()->channel.binding.endpoint.address) : attached_;
    const bool routeBusy = bench.routeNode && !is(parsed.token(0), "useaddr") &&
                           (global || selected == bench.routeNode || selected == bench.observerNode || selected == bench.pairedNode);
    const auto cause = firmware_.owner().pendingRecoveryCauses();
    const bool canRestart = firmware_.recoverableInstall() || cause.busOff || cause.receiveLost || cause.txExpired;
    const char* reason = gate == ConsoleGate::NEVER && !canRestart ? "bench_image_has_no_host_recovery"
                         : !stop && route_ && route_->inputReviewNode() ? "input-review"
                         : !stop && gate != ConsoleGate::ALWAYS && (bench.wire || routeBusy) ? "bench_wire_work_active"
                         : gate == ConsoleGate::IDLE_LISTING && bench.listing
                             ? "bench_network_listing_active"
                             : nullptr;
    if (!reason && !stop && gate != ConsoleGate::ALWAYS && !is(parsed.token(0), "host") &&
        !is(parsed.token(0), "useaddr") && !sameSelection())
        reason = "selection_changed_outside_console_select_again";
    // The measured width is for identity reads only; nothing else, a stop least of all, waits for it.
    if (!reason && is(parsed.token(1), "identity") &&
        (is(parsed.token(0), "read") || is(parsed.token(0), "discover")) && !policy())
        reason = "read_width_policy_pending_release_bench_record";
    if (!reason)
        reason = motionRefusal(parsed, now, guardUs);
    // The commissioning helper is placed on demand, only once nothing else refuses the line.
    const char* name = parsed.token(0);
    if (!reason && (is(name, "persistence") || is(name, "communication") || is(name, "rpdo") ||
                    is(name, "node-setting") || (is(name, "pdo") && is(parsed.token(1), "apply"))))
        reason = placeCommissioning();
    return reason;
}

namespace {
RouteKind typedRoute(CanCommandKind kind) {
    switch (kind) {
    case CanCommandKind::MOVE_ABSOLUTE:
    case CanCommandKind::MOVE_RELATIVE: return RouteKind::MOVE;
    case CanCommandKind::VELOCITY: return RouteKind::VELOCITY;
    case CanCommandKind::ENABLE: return RouteKind::ENABLE;
    case CanCommandKind::CLEAR_ALARM: return RouteKind::CLEAR_ALARM;
    case CanCommandKind::RELEASE: return RouteKind::RELEASE;
    default: return RouteKind::NONE;
    }
}
}
void BenchConsole::attachRuntimeMotion(CanRuntimeMotion& runtime) noexcept {
    runtime_ = &runtime;
    CanRuntimeMotion::Board policy;
    policy.context = this;
    policy.check = [](void* p, const CanCommand& c, const ConsoleLine* line, uint64_t now, uint64_t& guardUs) {
        return static_cast<BenchConsole*>(p)->checkRuntime(c, line, now, guardUs);
    };
    policy.accepted = [](void* p,const CanCommand& c,const ConsoleLine* line,uint64_t) {
        static_cast<BenchConsole*>(p)->acceptedRuntime(c, line);
    };
    policy.fault = [](void* p, const M::Binding& b) {
        auto& self = *static_cast<BenchConsole*>(p);
        for (unsigned i = 0; i < BENCH_ROUTE_SLOTS; ++i)
            if (self.axes_[i] && M::sameBinding(self.axes_[i]->target.channel.binding, b)) return self.fault(self.nodeAt(i));
        return false;
    };
    runtime.setBoard(policy);
}
const char* BenchConsole::checkRuntime(const CanCommand& c, const ConsoleLine* line, uint64_t now, uint64_t& guardUs) noexcept {
    const bool stop = c.kind == CanCommandKind::STOP || c.kind == CanCommandKind::GROUP_STOP ||
                      (line && is(line->token(0),"stop"));
    if (line) {
        const char* refusal = lineGate(*line, now, activity_, guardUs);
        if (refusal) return refusal;
    } else {
        if (c.kind == CanCommandKind::RECOVER) {
            const auto cause = firmware_.owner().pendingRecoveryCauses();
            if (!cause.busOff && !cause.receiveLost && !cause.txExpired && !firmware_.recoverableInstall())
                return "bench_image_has_no_host_recovery";
            if (activity_.wire || activity_.routeNode) return "bench_wire_work_active";
        }
        const unsigned node = nodeAt(c.channel);
        if (!stop && (activity_.wire || (activity_.routeNode &&
                (node == activity_.routeNode || node == activity_.observerNode || node == activity_.pairedNode))))
            return "bench_wire_work_active";
        if (!stop && route_ && route_->inputReviewNode()) return "input-review";
        if (const char* refusal = motionRefusal(nodeAt(c.channel), typedRoute(c.kind), false, now, guardUs)) return refusal;
    }
    for (unsigned slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
        const unsigned node = nodeAt(slot);
        if (!node) continue;
        const auto before = admitted(axes_[slotFor(node)]);
        previousOrdinary_[slotFor(node)] = before.normal;
        previousHalt_[slotFor(node)] = before.halt;
        previousFast_[slotFor(node)] = before.fast;
        if (stop && (c.kind == CanCommandKind::GROUP_STOP || c.priority == CanPriority::GROUP_STOP ||
                      (axes_[slotFor(node)] && M::sameBinding(axes_[slotFor(node)]->target.channel.binding, c.binding))))
            nameStop(node, c.submittedUs);
    }
    return nullptr;
}
void BenchConsole::acceptedRuntime(const CanCommand& c, const ConsoleLine* line) noexcept {
    const RouteKind kind = line ? admissionKind(*line) : typedRoute(c.kind);
    for (unsigned i = 0; route_ && i < BENCH_ROUTE_SLOTS; ++i) {
        const auto after = admitted(axes_[i]);
        if (kind != RouteKind::NONE && after.normal && after.normal != previousOrdinary_[i])
            route_->countConsoleMotion(nodeAt(i),kind);
        if ((after.halt && after.halt != previousHalt_[i]) || (after.fast && after.fast != previousFast_[i]))
            route_->countConsoleMotion(nodeAt(i),RouteKind::STOP);
    }
    if (line && benchConsoleGate(*line) != ConsoleGate::ALWAYS) remember();
}
ConsoleInput BenchConsole::take(uint8_t byte, uint64_t now, const BenchActivity& bench) noexcept {
    reply_[0] = 0;
    if (!collecting_) {
        collecting_ = true;
        overlong_ = false;
        used_ = 0;
        startedUs_ = now;
    }
    if (byte != '\r' && byte != '\n') {
        if (used_ + 1u < sizeof line_)
            line_[used_++] = char(byte);
        else
            overlong_ = true;
        return ConsoleInput::COLLECTING;
    }
    collecting_ = false;
    if (overlong_) {
        static const char refusal[] = "CONSOLE_REFUSED reason=length; no work\n";
        std::memcpy(reply_, refusal, sizeof refusal);
        return ConsoleInput::REFUSED;
    }
    ConsoleLine& parsed = console_.parsed_;
    // A line that does not parse goes to the console as it is: the console refuses it with its own
    // record and admits nothing.
    ConsoleGate gate = ConsoleGate::ALWAYS;
    RouteKind kind = RouteKind::NONE;
    bool stop = false;
    if (runtime_) {
        activity_ = bench;
        for (uint16_t n = 0; n < used_; ++n) console_.feed(uint8_t(line_[n]), now);
        console_.feed('\n', now);
        return ConsoleInput::FORWARDED;
    }
    if (parseConsoleLine(line_, used_, parsed)) {
        gate = benchConsoleGate(parsed);
        stop = is(parsed.token(0), "stop");
        uint64_t guardUs = 0;
        const char* reason = lineGate(parsed, now, bench, guardUs);
        if (reason) {
            refuse(parsed, reason, guardUs);
            return ConsoleInput::REFUSED;
        }
        kind = admissionKind(parsed);
        if (stop) {
            for (unsigned slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
                const unsigned node = nodeAt(slot);
                if (!node) continue;
                if (!axes_[slotFor(node)])
                    continue;
                char axisId[11];
                std::snprintf(axisId, sizeof axisId, "%lu",
                              static_cast<unsigned long>(axes_[slotFor(node)]->target.channel.binding.logicalAxisId));
                if (is(parsed.token(1), "all") || is(parsed.token(1), axisId) ||
                    (node == attached_ && (parsed.count == 1 || is(parsed.token(1), "normal") ||
                                           is(parsed.token(1), "fast"))))
                    nameStop(node, now);
            }
        }
    }
    Admitted before[BENCH_ROUTE_SLOTS];
    for (unsigned node = 0; node < BENCH_ROUTE_SLOTS; ++node)
        before[node] = admitted(axes_[node]);
    for (uint16_t n = 0; n < used_; ++n)
        console_.feed(uint8_t(line_[n]), now);
    console_.feed('\n', now);
    // Each admission counts against the bench's per-boot caps as a route of its kind; a stop is
    // counted and was never refused for them.
    for (unsigned node = 0; node < BENCH_ROUTE_SLOTS; ++node) {
        const Admitted after = admitted(axes_[node]);
        if (route_ && kind != RouteKind::NONE && after.normal && after.normal != before[node].normal)
            route_->countConsoleMotion(nodeAt(node), kind);
        if (route_ && stop && ((after.halt && after.halt != before[node].halt) ||
                              (after.fast && after.fast != before[node].fast)))
            route_->countConsoleMotion(nodeAt(node), RouteKind::STOP);
    }
    // host, useaddr, stepsperturn and axis origin move the selection; every other gated line passed
    // with the remembered one. An inspection line never adopts a selection the bench made.
    if (gate != ConsoleGate::ALWAYS)
        remember();
    return ConsoleInput::FORWARDED;
}
const char* BenchConsole::abandon() noexcept {
    // The console's own loss form (ProbeConsole::feed after a loss): correlated by the line's @ID when
    // its prefix arrived whole, else the bench's refusal line.
    uint32_t id = 0;
    uint16_t n = 1;
    for (; n < used_ && n <= 10 && line_[n] >= '0' && line_[n] <= '9'; ++n)
        id = n <= 9 || id <= (UINT32_MAX - uint32_t(line_[n] - '0')) / 10 ? id * 10 + uint32_t(line_[n] - '0') : 0;
    // One to ten digits, then the separator: line_[n] is the first byte after them.
    const bool prefix = used_ && line_[0] == '@' && n > 1 && n <= 11 && n < used_ && (line_[n] == ' ' || line_[n] == '\t');
    collecting_ = false;
    used_ = 0;
    if (prefix && id) {
        ConsoleText text;
        text.start(true, id, "reply", "input");
        text.add(",\"ok\":false,\"status\":\"%s\",\"detail\":0,\"error\":", M::errToString(M::Err::ILLEGAL_VALUE));
        text.string("input_lost");
        text.end(true);
        if (text.valid && text.used < sizeof reply_) {
            std::memcpy(reply_, text.bytes, text.used + 1);
            return reply_;
        }
    }
    static const char refusal[] = "CONSOLE_REFUSED reason=input-loss; no work\n";
    std::memcpy(reply_, refusal, sizeof refusal);
    return reply_;
}
bool BenchConsole::expire(uint64_t now) noexcept {
    if (!collecting_ || now < startedUs_ || now - startedUs_ <= COLLECT_TIMEOUT_US)
        return false;
    collecting_ = false;
    used_ = 0;
    return true;
}
// Name one node's prerequisites from its arming, exactly as BenchRoute::startMove or startVelocity builds
// them from a MOVE or VELOCITY line; nothing is acquired, defaulted or sent here. @return Refusal or null.
const char* BenchConsole::arm(BenchAxis& x, uint64_t now) noexcept {
    const RoutePlan& p = arming_.plan;
    const uint8_t slot = uint8_t(slotFor(p.node));
    // Never replace borrowed prerequisites of this axis's retained operation.
    // Other axes have independent evidence and may remain attached.
    if (x.motion.retained() || x.motion.stopRetained(L::StopKind::HALT) ||
        x.motion.stopRetained(L::StopKind::QUICK_STOP))
        return "console_axis_operation_retained";
    const C::SdoChannel* channel = firmware_.services().channel(slot);
    const C::NodeSnapshot* node = firmware_.services().node(slot);
    const AxisSession& session = x.motion.session();
    if (!channel || !node || !session.isOpen() || !M::sameBinding(channel->binding, session.binding()))
        return "route";
    M::TimingPolicy settings;
    if (!firmware_.owner().timing(channel->binding, settings))
        return "invalid_binding";
    x.target.channel = *channel;
    x.target.nodeGeneration = node->route.generation;
    if (p.kind == RouteKind::ARM_MOVE || p.kind == RouteKind::ARM_VELOCITY) {
        if (!arming_.identity ||
            !firmware_.app().checkDeclaredProduct(x.target, *arming_.identity, now, settings.armingAgeUs))
            return "product-identity";
    }
    // A scale or origin set through ProbeMotion stays with its own binding epoch; a session at another
    // epoch starts from no host coordinates. Exact integer rpm needs no scale (60FF, 6081: A-01).
    if (!M::sameBinding(x.axis.binding, session.binding())) {
        x.axis = M::AxisConfig();
        x.axis.binding = session.binding();
    }
    x.axis.nativeRateBasis = M::NativeRateBasis::MOTOR_TURNS;
    x.axis.nativeVelocityTime = M::TimeUnit::MINUTE;
    x.reference = M::AxisReference();
    M::Status status;
    if (p.kind == RouteKind::ARM_MOVE) {
        const bool relative = p.relativeBase != 0;
        const M::RelativeBasis basis = p.relativeBase == 2 ? M::RelativeBasis::COMMANDED : M::RelativeBasis::ACTUAL;
        x.axis.supportedRelativeBases = relative ? uint8_t(1u << unsigned(basis)) : uint8_t(0);
        L::MoveEvidence evidence;
        evidence.gate = L::MoveGate::MEASURED;
        evidence.record = p.record;
        evidence.model = L::SettingsModel::CL86_C;
        evidence.firmware = p.firmware;
        evidence.acceptance.source = static_cast<L::MoveSignalSource>(p.acceptSource);
        evidence.acceptance.mask = p.acceptMask;
        evidence.acceptance.value = p.acceptValue;
        evidence.completion.source = static_cast<L::MoveSignalSource>(p.completeSource);
        evidence.completion.mask = p.completeMask;
        evidence.completion.value = p.completeValue;
        evidence.rule = static_cast<L::CompletionRule>(p.rule);
        evidence.relativeBase = !relative            ? L::RelativeBase::UNMEASURED
                                : p.relativeBase == 1 ? L::RelativeBase::ACTUAL
                                                      : L::RelativeBase::COMMANDED;
        L::MoveOptions options;
        options.service.responseTimeoutUs = settings.responseTimeoutUs;
        options.observationIntervalUs = uint64_t(p.intervalMs) * 1000;
        options.maximumAgeUs = settings.moveAgeUs;
        if (relative) {
            // As MOVE's relative witness: idle and stationary rest on the route's check of two fresh full
            // reads, observed at the second's earliest FEEDBACK bound and expiring with the move's age cap.
            // ACTUAL is that 6064; COMMANDED is the host's reviewed base, which no read here can show.
            M::AxisReference& w = x.reference;
            w.binding = x.axis.binding;
            w.referenceGeneration = x.axis.referenceGeneration;
            w.idle = w.stationary = w.nativeKnown = true;
            w.nativePosition = p.relativeBase == 1 ? arming_.position : p.base;
            w.basis = basis;
            w.source = p.relativeBase == 1 ? M::ScaleSource::READBACK : M::ScaleSource::ASSUMED;
            w.observedUs = arming_.feedbackUs;
            w.nowUs = now;
            w.maximumAgeUs = options.maximumAgeUs;
        }
        status = x.motion.setMovePrerequisites(*arming_.state, *arming_.identity, evidence, L::MoveProfile(),
                                               nullptr, options);
        if (status) {
            x.armedState = *arming_.state;
            x.armedIdentity = *arming_.identity;
            // Validation has succeeded. Rebind the same values to this axis's owned copy;
            // another axis may now reuse the acquisition scratch without invalidating it.
            status = x.motion.setMovePrerequisites(x.armedState, x.armedIdentity, evidence,
                                                   L::MoveProfile(), nullptr, options);
        }
    } else if (p.kind == RouteKind::ARM_WITNESS) {
        // A witness only, for the console's stepsperturn and axis origin, which consume it: idle and
        // stationary rest on the route's check of two fresh full reads at the host's reviewed 6064, read
        // back, observed at the second's earliest FEEDBACK bound, with the move's age cap. No motion
        // prerequisite and no stop budget is named; this node's earlier stop budgets stay.
        M::AxisReference& w = x.reference;
        w.binding = x.axis.binding;
        w.referenceGeneration = x.axis.referenceGeneration;
        w.idle = w.stationary = w.nativeKnown = true;
        w.nativePosition = arming_.position;
        w.basis = M::RelativeBasis::ACTUAL;
        w.source = M::ScaleSource::READBACK;
        w.observedUs = arming_.feedbackUs;
        w.nowUs = now;
        w.maximumAgeUs = settings.moveAgeUs;
        x.armedState = *arming_.state;
    } else {
        L::VelocityEvidence evidence;
        // The attended flag opens the library's experiment scope, as for VELOCITY; it claims nothing.
        evidence.gate = p.attended ? L::VelocityGate::ATTENDED_EXPERIMENT : L::VelocityGate::CLOSED;
        evidence.record = p.record;
        evidence.model = L::SettingsModel::CL86_C;
        evidence.firmware.deviceType = p.firmware.deviceType;
        evidence.firmware.hardwareVersion = p.firmware.hardwareVersion;
        evidence.firmware.softwareVersion = p.firmware.softwareVersion;
        evidence.firmware.vendorId = p.firmware.vendorId;
        evidence.firmware.productCode = p.firmware.productCode;
        evidence.firmware.revision = p.firmware.revision;
        evidence.firmware.modelCode = p.firmware.modelCode;
        evidence.firmware.firmwareCode = p.firmware.firmwareCode;
        evidence.layout = static_cast<L::StatusLayout>(p.layout);
        evidence.startQualified = evidence.stopQualified = false;
        evidence.stopKind = p.stopKind == 2 ? L::StopKind::QUICK_STOP : L::StopKind::HALT;
        evidence.modeChangeQualified = evidence.reverseQualified = false;
        evidence.modeChangeFromRaw = 0;
        evidence.maximumForwardRpm = p.rpm;
        evidence.maximumReverseRpm = 0;
        L::VelocityProfile profile;
        profile.rampUpTimeMs = p.rampUpMs;
        profile.rampDownTimeMs = p.rampDownMs;
        L::VelocityOptions options;
        options.service.responseTimeoutUs = settings.responseTimeoutUs;
        options.pollIntervalUs = uint64_t(p.intervalMs) * 1000;
        // The console's duration is its own; this bound covers the longest the experiment admits.
        options.maxPolls = uint32_t((L::VELOCITY_EXPERIMENT_MAXIMUM_DURATION_US + options.pollIntervalUs - 1) /
                                    options.pollIntervalUs);
        options.maximumAgeUs = settings.velocityAgeUs;
        options.commandIntervalUs = L::ENABLE_WORD_INTERVAL_US;
        options.stopKind = evidence.stopKind;
        options.enableWindowUs = uint64_t(ROUTE_VELOCITY_WINDOW_MS) * 1000;
        options.enableSpacingUs = uint64_t(ROUTE_VELOCITY_SPACING_MS) * 1000;
        status = x.motion.setVelocityPrerequisites(*arming_.state, *arming_.identity, evidence, profile, options);
        if (status) {
            x.armedState = *arming_.state;
            x.armedIdentity = *arming_.identity;
            status = x.motion.setVelocityPrerequisites(x.armedState, x.armedIdentity, evidence, profile, options);
        }
    }
    if (!status)
        return status.msg && *status.msg ? status.msg : "prerequisites";
    status = changePrerequisites(x, p);
    if (!status)
        return status.msg && *status.msg ? status.msg : "change-prerequisites";
    // Arming can name the stop budgets without a usable snapshot. A failed
    // transfer must not leave the previous arming's evidence available.
    L::StopInputAssignment assignment;
    L::SoftLimitObservation soft;
    const uint64_t age = p.kind == RouteKind::ARM_VELOCITY ? settings.velocityAgeUs : settings.moveAgeUs;
    if (!route_ || !route_->copyLimits(p.node, assignment, soft) ||
        !x.motion.setLimitObservations(assignment, soft, now, age)) {
        if (!x.motion.discardLimitObservations())
            return "limit-observations-busy";
    }
    if (!console_.attachMotion(x.motion))
        return "attach";
    attached_ = p.node;
    x.armedTrial = p.trial;
    x.armedKind = p.kind;
    if (p.kind != RouteKind::ARM_WITNESS) {
        // This node's own stop budgets; another node's are never used for it. A witness names none.
        StopBudget& budget = budgets_[slot];
        budget.named = true;
        budget.deadlineMs = p.stopDeadlineMs;
        budget.bestEffortMs = p.bestEffortMs;
        budget.intervalMs = p.stopIntervalMs;
        emcyBaseline_[slot] = node->emcyCount; // An EMCY before the arming is not this console's.
    }
    nameStop(p.node, now);
    return nullptr;
}
BENCH_CONSOLE_NOINLINE void BenchConsole::applyArming(uint64_t now) noexcept {
    for (unsigned slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
        const auto* row = firmware_.nodes().entry(slot);
        const uint32_t generation = row ? row->generation : 0;
        if (generation == generation_[slot]) continue;
        generation_[slot] = generation;
        consumedTrial_[slot] = 0;
        budgets_[slot] = StopBudget();
        if (axes_[slot]) axes_[slot]->armedTrial = 0;
    }
    // A snapshot replaces this axis's motion evidence even if interrupted.
    // Keep its stop budgets and any retained result available.
    const RouteRecord* record = route_ ? route_->record() : nullptr;
    if (record && record->plan.kind == RouteKind::LIMITS_SNAPSHOT && hasAxis(record->plan.node))
        axes_[slotFor(record->plan.node)]->armedKind = RouteKind::NONE;
    if (route_ && route_->armedPair(arming_, pairArming_)) {
        if (arming_.plan.trial == consumedTrial_[slotFor(arming_.plan.node)])
            return;
        consumedTrial_[slotFor(arming_.plan.node)] = arming_.plan.trial; // Once per paired record, as for a single arming.
        // Both axes, each exactly as from its own TY or TB line: nothing is sent and nothing starts. A
        // retained operation on either axis refuses both before anything is named.
        const unsigned first = arming_.plan.node, second = pairArming_.plan.node;
        const uint32_t trial = arming_.plan.trial;
        BenchAxis* a = axes_[slotFor(first)];
        BenchAxis* b = axes_[slotFor(second)];
        const auto retains = [](const BenchAxis* x) {
            return x->motion.retained() || x->motion.stopRetained(L::StopKind::HALT) ||
                   x->motion.stopRetained(L::StopKind::QUICK_STOP);
        };
        const char* refusal = nullptr;
        unsigned refused = 0;
        if (!a || !b) {
            refusal = "memory";
            refused = a ? second : first;
        } else if (retains(a) || retains(b)) {
            refusal = "console_axis_operation_retained";
            refused = retains(a) ? first : second;
        }
        if (!refusal) {
            refusal = arm(*a, now);
            refused = refusal ? first : 0;
        }
        if (!refusal) {
            arming_ = pairArming_; // arm() reads arming_.
            refusal = arm(*b, now);
            refused = refusal ? second : 0;
            // The first axis's new motion prerequisites are withdrawn from the console (armingCurrent):
            // no axis is left armed for motion by a refused pair. Its stop stays named, never unreachable.
            if (refusal)
                a->armedTrial = 0;
        }
        if (refusal) {
            std::snprintf(notice_, sizeof notice_,
                          "CONSOLE arm refused node=%u trial=%lu reason=%.80s; pair: this trial armed neither node\n",
                          refused, static_cast<unsigned long>(trial), refusal);
            return;
        }
        std::snprintf(notice_, sizeof notice_,
                      "CONSOLE armed pair nodes=%u,%u trial=%lu route=%s; prerequisites named for both, nothing sent\n",
                      first, second, static_cast<unsigned long>(trial),
                      routeName(pairArming_.plan.kind == RouteKind::ARM_MOVE ? RouteKind::ARM_MOVE_PAIR
                                                                             : RouteKind::ARM_VELOCITY_PAIR));
        return;
    }
    if (!route_ || !route_->armed(arming_) || arming_.plan.trial == consumedTrial_[slotFor(arming_.plan.node)])
        return;
    consumedTrial_[slotFor(arming_.plan.node)] = arming_.plan.trial; // Once per arming record; applied only on success (arm).
    const unsigned node = arming_.plan.node;
    BenchAxis* axis = axes_[slotFor(node)];
    const char* refusal = axis ? arm(*axis, now) : "memory";
    if (refusal) {
        // Nothing of it was applied: armingCurrent refuses its reads, and the attachment, its budgets and its
        // stop stay as they were, so a refused arming never makes a stop unreachable.
        std::snprintf(notice_, sizeof notice_, "CONSOLE arm refused node=%u trial=%lu reason=%.80s; nothing named\n",
                      node, static_cast<unsigned long>(arming_.plan.trial), refusal);
        return;
    }
    std::snprintf(notice_, sizeof notice_,
                  "CONSOLE armed node=%u trial=%lu route=%s relative=%u witness=%u scale=%u origin=%u "
                  "changes=%u changeRecord=%lu; "
                  "prerequisites named, nothing sent\n",
                  node, static_cast<unsigned long>(arming_.plan.trial), routeName(arming_.plan.kind),
                  unsigned(arming_.plan.relativeBase), unsigned(axis->reference.nativeKnown),
                  unsigned(axis->axis.units.commandStepsPerMotorTurn.source != M::ScaleSource::UNKNOWN),
                  unsigned(axis->axis.originKnown), unsigned(arming_.plan.allowChanges),
                  static_cast<unsigned long>(arming_.plan.allowChanges ? arming_.plan.trial : 0));
}
void BenchConsole::service(uint64_t now, const BenchActivity& bench) noexcept {
    activity_ = bench;
    hold_ = bench.holdOutput;
    applyArming(now);
    console_.setDiagnosticOutputReady(!stagedSize_ && !firmware_.platform().stats().outputUsed);
    console_.service(now);
    // The old helper may have been disarmed before an explicit table rebind.
    // Move its one kept restore record only after the identified successor answers.
    // A later restore must retire this same entry, without leaving a stale copy.
    const auto* node = commissioning_ ? commissioning_->nodeSetting() : nullptr;
    if (node && !node->request.restore && node->confirmationsUsed && !node->confirmationActive &&
        !keptBaseline(commissioningNode_)) {
        const auto& slot = node->confirmations[node->confirmationsUsed - 1];
        if (slot.answer == L::NodeSettingAnswer::ANSWERED &&
            slot.target.channel.binding.endpoint.address == commissioningNode_) {
            for (auto& entry : kept_) {
                if (entry.node && sameTarget(entry.baseline.target, node->baseline.target) &&
                    entry.baseline.raw == node->baseline.raw && entry.baseline.requestedNode == node->request.node) {
                    entry.node = commissioningNode_;
                    entry.generation = slot.target.channel.binding.bindingGeneration;
                }
            }
        }
    }
    // In memory and bounded: at most one record's bytes reach the UART queue per turn.
    for (unsigned n = 0; n < DRAIN_TURNS && platform_.stats().outputUsed; ++n) {
        const uint32_t before = platform_.stats().outputWritten;
        platform_.service();
        if (platform_.stats().outputWritten == before)
            break;
    }
    // Only the console can move the selection while it holds work (the bench admits none), as
    // ProbeMotion follows its own configuration advance; the bench may move it otherwise.
    if (holds())
        remember();
}
bool BenchConsole::axisHeld(unsigned node) const noexcept {
    if (!hasAxis(node)) return false;
    const ProbeMotion& motion = axes_[slotFor(node)]->motion;
    return motion.retained() || motion.stopRetained(L::StopKind::HALT) ||
           motion.stopRetained(L::StopKind::QUICK_STOP) || motion.session().busy();
}
bool BenchConsole::holds() const noexcept {
    return (runtime_ && (runtime_->pendingConsole() || runtime_->pendingTyped() || runtime_->jobActive())) || console_.retainsOperation() || console_.tracing() || device_.monitoring() ||
           device_.discovery().active() || console_.startupBusy();
}
bool BenchConsole::fault(unsigned node) const noexcept {
    const C::NodeSnapshot* n = firmware_.services().node(uint8_t(slotFor(node)));
    const uint32_t base = emcyBaseline_[slotFor(node)];
    return n && n->emcyCount != base && (n->emcyCount != base + 1 || n->emcy.errorCode != 0);
}
bool BenchConsole::ownsDownload(MotorControlCANOwner::SequenceId sequence,
                                const MotorControlCAN::CANOPEN::SdoTransfer& transfer) const noexcept {
    for (const BenchAxis* axis : axes_)
        if (axis && axis->motion.ownsDownload(sequence, transfer))
            return true;
    // The commissioning helper's one write, on its node's session under the operation it holds.
    return commissioning_ && hasAxis(commissioningNode_) && commissioning_->retained() && transfer.operation == commissioning_->heldOperation() &&
           axes_[slotFor(commissioningNode_)]->motion.session().ownsDownload(sequence, transfer);
}
bool BenchConsole::preflight(MotorControlCANOwner::SequenceId sequence,
                             const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t now) noexcept {
    for (unsigned slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
        const unsigned node = nodeAt(slot);
        if (!node) continue;
        BenchAxis* axis = axes_[slotFor(node)];
        if (axis && axis->motion.ownsDownload(sequence, transfer))
            return axis->motion.preflight(sequence, transfer, now, fault(node));
    }
    // ProbeCommissioning::preflight refuses anything but its own exact pending write.
    return commissioning_ && commissioning_->preflight(sequence, transfer, now);
}
} // namespace MotorControlCANExample
