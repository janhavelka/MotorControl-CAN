// SPDX-License-Identifier: MIT
#include "RuntimeNodeTable.h"
#include "AxisSettingsStore.h"
#include <MotorControlCAN/profiles/lichuan_c/State.h>

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
namespace L = M::LICHUAN_C;
namespace {
M::Status refused(const char* reason) { return M::Status(M::Err::INVALID_CONFIG, 0, reason); }
C::NetworkRoute networkRoute(const RuntimeNodeEntry& row, unsigned slot, uint32_t bus) {
    C::NetworkRoute route;
    route.binding.logicalAxisId = slot + 1;
    route.binding.endpoint.bus = bus;
    route.binding.endpoint.profile = 1;
    route.binding.endpoint.address = row.nodeId;
    route.binding.bindingGeneration = route.generation = row.generation;
    route.binding.configurationGeneration = 1;
    route.heartbeatId = 0x700u + row.nodeId;
    route.emcyId = 0x80u + row.nodeId;
    return route;
}
bool ingress(const C::ObservationTime& time, uint64_t now, uint64_t& earliest) {
    uint64_t latest = 0;
    return C::observationTimeBounds(time, earliest, latest) && latest <= now;
}
}
RuntimeNodeTable::RuntimeNodeTable(CanBusOwner& owner, C::SdoClient& services, ProbeApp& app) noexcept
    : owner_(owner), services_(services), app_(app) {
    app_.setNodeTable(*this);
    // The historical two physical fixture drives are declarations only. Extra slots start empty.
    for (unsigned i = 0; i < CAPACITY && i < 2; ++i) {
        rows_[i].nodeId = uint8_t(i + 1);
        rows_[i].expectedIdentity = L::measuredIdentity();
        rows_[i].generation = 1;
    }
}
RuntimeNodeTable::~RuntimeNodeTable() { app_.clearNodeTable(*this); }
const RuntimeNodeEntry* RuntimeNodeTable::entry(unsigned slot) const noexcept {
    return slot < CAPACITY && rows_[slot].nodeId ? &rows_[slot] : nullptr;
}
int RuntimeNodeTable::slotFor(unsigned node) const noexcept {
    for (unsigned i = 0; node && i < CAPACITY; ++i)
        if (rows_[i].nodeId == node) return int(i);
    return -1;
}
unsigned RuntimeNodeTable::size() const noexcept {
    unsigned n = 0;
    for (const auto& row : rows_) if (row.nodeId) ++n;
    return n;
}
bool RuntimeNodeTable::matchesSettings(const AxisSettingsTable& settings) const noexcept {
    for (unsigned i = 0; i < CAPACITY; ++i) {
        RuntimeNodeEntry pending;
        if (!axisSettingsNode(settings,i,pending)) return false;
        const auto& live = rows_[i];
        if (live.nodeId != pending.nodeId) return false;
        if (!live.nodeId) continue;
        const auto& a = live.expectedIdentity;
        const auto& b = pending.expectedIdentity;
        if (live.enabled != pending.enabled || live.role != pending.role || live.profile != pending.profile ||
            a.deviceType != b.deviceType || a.vendorId != b.vendorId || a.productCode != b.productCode ||
            a.modelCode != b.modelCode || a.hardwareVersion != b.hardwareVersion || a.softwareVersion != b.softwareVersion ||
            a.revision != b.revision || a.firmwareCode != b.firmwareCode) return false;
    }
    return true;
}
bool RuntimeNodeTable::loadStartup(const AxisSettingsTable& table, uint64_t now) noexcept {
    if (edited_ || !validAxisSettings(table) || now < owner_.lastTimeUs()) return false;
    for (unsigned i = 0; i < CAPACITY; ++i) {
        RuntimeNodeEntry row;
        if (services_.channel(uint8_t(i)) || services_.node(uint8_t(i)) ||
            !axisSettingsNode(table,i,row) || !owner_.nodeEditIdle(uint8_t(i),SequenceId())) return false;
        row.generation = 1;
        const auto route = networkRoute(row,i,app_.hostInterfaceFacts().interfaceId);
        if (!services_.canReplaceNode(uint8_t(i), row.nodeId && row.enabled ? &route : nullptr, now)) return false;
    }
    for (unsigned i = 0; i < CAPACITY; ++i) {
        axisSettingsNode(table,i,rows_[i]);
        auto& row = rows_[i];
        row.generation = row.nodeId ? 1 : 0;
        if (row.nodeId && row.enabled) ensure(i,now);
        else if (row.nodeId) services_.replaceNode(uint8_t(i), nullptr, row.nodeId, now);
    }
    return true;
}
bool RuntimeNodeTable::controlled(unsigned slot) const noexcept {
    return entry(slot) && rows_[slot].enabled && rows_[slot].role == NodeRole::CONTROLLED;
}
bool RuntimeNodeTable::ensure(unsigned slot, uint64_t now) noexcept {
    if (!entry(slot) || !rows_[slot].enabled) return false;
    const auto& row = rows_[slot];
    const auto* channel = services_.channel(uint8_t(slot));
    const auto* node = services_.node(uint8_t(slot));
    if (channel || node)
        return channel && node && channel->binding.logicalAxisId == slot + 1 &&
               channel->binding.endpoint.address == row.nodeId &&
               channel->binding.bindingGeneration == row.generation &&
               M::sameBinding(channel->binding, node->route.binding);
    const auto route = networkRoute(row, slot, app_.hostInterfaceFacts().interfaceId);
    return services_.replaceNode(uint8_t(slot), &route, controlled(slot) ? 0 : row.nodeId, now);
}
M::Status RuntimeNodeTable::add(const RuntimeNodeEntry& row, uint64_t now) noexcept {
    if (size() == CAPACITY) return M::Status(M::Err::ILLEGAL_VALUE, CAPACITY + 1, "node_capacity");
    if (!row.nodeId) return refused("invalid_node");
    for (unsigned i = 0; i < CAPACITY; ++i) if (!entry(i)) return replace(i, row, now);
    return refused("node_capacity");
}
M::Status RuntimeNodeTable::remove(unsigned slot, uint64_t now) noexcept {
    return entry(slot) ? replace(slot, RuntimeNodeEntry(), now) : refused("empty_slot");
}
M::Status RuntimeNodeTable::rebind(unsigned slot, const RuntimeNodeEntry& row, uint64_t now) noexcept {
    return entry(slot) && row.nodeId ? replace(slot, row, now) : refused("invalid_node");
}
M::Status RuntimeNodeTable::setRole(unsigned slot, NodeRole role, uint64_t now) noexcept {
    if (!entry(slot)) return refused("empty_slot");
    RuntimeNodeEntry row = rows_[slot];
    row.role = role;
    return replace(slot, row, now);
}
M::Status RuntimeNodeTable::setEnabled(unsigned slot, bool enabled, uint64_t now) noexcept {
    if (!entry(slot)) return refused("empty_slot");
    RuntimeNodeEntry row = rows_[slot];
    row.enabled = enabled;
    return replace(slot, row, now);
}
M::Status RuntimeNodeTable::replace(unsigned slot, const RuntimeNodeEntry& proposed, uint64_t now) noexcept {
    const int duplicate = slotFor(proposed.nodeId);
    if (slot >= CAPACITY || (duplicate >= 0 && unsigned(duplicate) != slot) || proposed.nodeId > 127 ||
        proposed.profile != M::DriveProfile::LICHUAN_C || proposed.role > NodeRole::MONITOR_ONLY ||
        !proposed.periodMs || !proposed.staleMs || (proposed.nodeId && (!proposed.expectedIdentity.vendorId ||
        !proposed.expectedIdentity.deviceType))) return refused("invalid_or_duplicate_node");
    if (now < owner_.lastTimeUs() || (boardIdle_ && !boardIdle_(board_, slot)) ||
        (applicationIdle_ && !applicationIdle_(application_, slot))) return refused("node_busy");
    struct EditLease {
        void* context;
        void (*finish)(void*, unsigned);
        unsigned slot;
        ~EditLease() { if (finish) finish(context, slot); }
    } lease{application_, finishEdit_, slot};
    const auto* channel = services_.channel(uint8_t(slot));
    const auto* native = services_.node(uint8_t(slot));
    uint32_t generation = rows_[slot].generation;
    if (native && native->route.generation > generation) generation = native->route.generation;
    if (generation == UINT32_MAX) return refused("generation_exhausted");
    if (channel && (!entry(slot) || channel->binding.endpoint.address != rows_[slot].nodeId ||
                    channel->binding.logicalAxisId != slot + 1)) return refused("foreign_binding");
    AxisSession* session = channel ? app_.axis(channel->binding) : nullptr;
    const auto& read = app_.readContext();
    if ((session && !session->canRetireBinding()) || (channel && read.state != M::ReadState::EMPTY &&
        M::sameBinding(read.target.channel.binding, channel->binding)) ||
        !owner_.nodeEditIdle(uint8_t(slot), session ? session->sequence() : SequenceId(), proposed.nodeId)) return refused("node_busy");
    RuntimeNodeEntry next = proposed;
    next.generation = generation + 1;
    const auto route = networkRoute(next, slot, app_.hostInterfaceFacts().interfaceId);
    const auto* install = next.nodeId && next.enabled ? &route : nullptr;
    if (!services_.canReplaceNode(uint8_t(slot), install, now)) return refused("node_busy_or_route_conflict");
    const M::Binding old = channel ? channel->binding : M::Binding();
    if (session && !session->close()) return refused("node_busy");
    if (!services_.replaceNode(uint8_t(slot), install,
            next.enabled && next.role == NodeRole::CONTROLLED ? 0 : next.nodeId, now)) return refused("route_conflict");
    app_.forgetSelection(old);
    owner_.forgetNodePolicy(uint8_t(slot));
    rows_[slot] = next;
    observations_[slot] = NodeMonitor();
    edited_ = true;
    if (changed_) changed_(observer_, slot, true);
    return M::Ok();
}
bool RuntimeNodeTable::setObservation(unsigned slot, uint32_t cadence, uint32_t stale) noexcept {
    if (!entry(slot) || !cadence || !stale) return false;
    rows_[slot].periodMs = cadence;
    rows_[slot].staleMs = stale;
    observations_[slot] = NodeMonitor();
    edited_ = true;
    if (changed_) changed_(observer_, slot, false);
    return true;
}
void RuntimeNodeTable::sample(unsigned slot, uint64_t now, NodeMonitor& out) const noexcept {
    out = NodeMonitor();
    out.sampled = true;
    out.sampledUs = now;
    const auto* node = services_.node(uint8_t(slot));
    if (!node || node->route.binding.bindingGeneration != rows_[slot].generation) return;
    out.nodeGeneration = node->route.generation;
    out.heartbeatSeen = node->heartbeat.generation == out.nodeGeneration && ingress(node->heartbeat, now, out.heartbeatUs);
    out.emcySeen = node->emcyTime.generation == out.nodeGeneration && ingress(node->emcyTime, now, out.emcyUs);
    if (out.emcySeen) { out.emcyCode = node->emcy.errorCode; out.emcyCount = node->emcyCount; }
    for (unsigned i = 0; i < C::SdoClient::PDO_ROUTES; ++i) {
        const auto* pdo = services_.pdo(uint8_t(i));
        if (!pdo || !M::sameBinding(pdo->map.route.binding, node->route.binding) ||
            pdo->map.nodeGeneration != out.nodeGeneration ||
            pdo->map.route.layout.mapping.direction != C::PdoDirection::TPDO) continue;
        C::PdoFreshness freshness;
        uint64_t earliest;
        if (C::pdoFreshness(*pdo, now, 0, freshness) && freshness == C::PdoFreshness::FRESH &&
            ingress(pdo->observation.time, now, earliest) && (!out.tpdoSeen || earliest > out.tpdoUs)) {
            out.tpdoSeen = true;
            out.tpdoUs = earliest;
            out.tpdoSlot = uint8_t(i);
            out.mapGeneration = pdo->map.route.generation;
            out.qualification = pdo->qualification.evidenceId;
        }
    }
}
void RuntimeNodeTable::observe(uint64_t now) noexcept {
    for (unsigned i = 0; i < CAPACITY; ++i) {
        if (!entry(i) || !rows_[i].enabled) continue;
        const auto& last = observations_[i];
        const auto* node = services_.node(uint8_t(i));
        if (!last.sampled || (node && node->route.generation != last.nodeGeneration) ||
            (now >= last.sampledUs && now - last.sampledUs >= uint64_t(rows_[i].periodMs) * 1000))
            sample(i, now, observations_[i]);
    }
}
bool RuntimeNodeTable::monitor(unsigned slot, uint64_t now, NodeMonitor& output) const noexcept {
    if (!entry(slot) || !rows_[slot].enabled || now < observations_[slot].sampledUs) return false;
    NodeMonitor view = observations_[slot];
    const auto* node = services_.node(uint8_t(slot));
    if (node && view.nodeGeneration != node->route.generation) view = NodeMonitor();
    const uint64_t age = uint64_t(rows_[slot].staleMs) * 1000;
    view.heartbeatFresh = view.heartbeatSeen && now - view.heartbeatUs <= age;
    const auto* map = view.tpdoSeen ? services_.pdo(view.tpdoSlot) : nullptr;
    view.tpdoFresh = map && map->confirmed && map->qualified && map->map.route.generation == view.mapGeneration &&
                     map->qualification.evidenceId == view.qualification && now - view.tpdoUs <= age;
    output = view;
    return true;
}
} // namespace MotorControlCANExample
