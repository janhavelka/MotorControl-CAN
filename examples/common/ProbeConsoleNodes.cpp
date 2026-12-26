// SPDX-License-Identifier: MIT
#include "RuntimeNodeTable.h"
#include "CanRuntimeMotion.h"
#include "HeadlessJob.h"
#include "ProbeConsoleText.h"
#include <cstring>

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace {
bool is(const char* x, const char* y) { return std::strcmp(x,y) == 0; }
bool number(const char* token, uint32_t& result) {
    if (!*token) return false;
    uint32_t value = 0;
    while (*token) {
        const unsigned digit = unsigned(*token++ - '0');
        if (digit > 9 || value > (UINT32_MAX - digit) / 10) return false;
        value = value * 10 + digit;
    }
    result = value;
    return true;
}
bool parseRole(const char* text, NodeRole& role) {
    if (is(text,"controlled")) role = NodeRole::CONTROLLED;
    else if (is(text,"monitor-only")) role = NodeRole::MONITOR_ONLY;
    else return false;
    return true;
}
const char* flag(bool b) { return b ? "true" : "false"; }
}
void ProbeConsole::dispatchMemory(const ConsoleLine& line) noexcept {
    ConsoleText text;
    text.start(line.json, line.id, "reply", "memory");
    uint32_t slot = 0;
    if (line.count == 3 && is(line.token(1),"task") && number(line.token(2),slot)) {
        TaskMemory sample;
        if (!readTaskMemory_) { error(line.id,line.json,"memory","task_measurements_unavailable"); return; }
        readTaskMemory_(slot,sample);
        if (!sample.name) { error(line.id,line.json,"memory","task_index_out_of_range"); return; }
        text.add(line.json ? ",\"ok\":true,\"index\":%u,\"task_total\":%u,\"task_pages\":%u,\"name\":" :
                 "index=%u task_total=%u task_pages=%u name=", unsigned(slot),sample.total,sample.pages);
        if (line.json) text.string(sample.name);
        else text.add("%s",sample.name);
        text.add(line.json ? ",\"stack\":%u,\"minimum_free\":%u" : " stack=%u minimum_free=%u",
                 unsigned(sample.stack),unsigned(sample.minimumFree));
    } else if (line.count == 4 && is(line.token(1),"node") && number(line.token(2),slot) &&
               slot < RuntimeNodeTable::CAPACITY && is(line.token(3),"blocks")) {
        NodeMemory allocated;
        if (!readNodeMemory_ || !readNodeMemory_(memoryContext_,slot,allocated)) {
            error(line.id,line.json,"memory","placement_unavailable"); return;
        }
        text.add(line.json ? ",\"ok\":true,\"slot\":%u,\"axis_composite\":%s,\"commissioning\":%u,\"drive_io\":%u,\"drive_io_workspace\":%u,\"archive\":%u,\"export\":%u,\"archive_descriptor\":%u,\"board_slot\":%u,\"placed_total\":%u" :
                 "slot=%u axis_composite=%s commissioning=%u drive_io=%u drive_io_workspace=%u archive=%u export=%u archive_descriptor=%u board_slot=%u placed_total=%u",
                 unsigned(slot),flag(allocated.composite),unsigned(allocated.commissioning),unsigned(allocated.driveIo),
                 unsigned(allocated.driveIoWork),unsigned(allocated.archive),unsigned(allocated.exportBytes),
                 unsigned(allocated.archiveDescriptor),unsigned(allocated.boardSlot),
                 unsigned(allocated.total()));
    } else if (line.count == 3 && is(line.token(1),"node") && number(line.token(2),slot) && slot < RuntimeNodeTable::CAPACITY) {
        NodeMemory allocated;
        const bool known = readNodeMemory_ && readNodeMemory_(memoryContext_,slot,allocated);
        text.add(line.json ? ",\"ok\":true,\"slot\":%u,\"sdo_channel\":%u,\"owner_slot\":%u,\"entry\":%u,\"monitor\":%u,\"axis_session\":%u,\"motion\":%u,\"axis_records\":%u" :
                 "slot=%u sdo_channel=%u owner_slot=%u entry=%u monitor=%u axis_session=%u motion=%u axis_records=%u",
                 unsigned(slot), unsigned(M::CANOPEN::SdoClient::channelStorageBytes()),
                 unsigned(CanBusOwner::channelStorageBytes()), unsigned(sizeof(RuntimeNodeEntry)), unsigned(sizeof(NodeMonitor)),
                 unsigned(sizeof(AxisSession)), unsigned(sizeof(ProbeMotion)), unsigned(ProbeMotion::recordStorageBytes()));
        text.add(line.json ? ",\"placement_known\":%s,\"allocated_session\":%u,\"allocated_motion\":%u,\"allocated_axis\":%u,\"allocated_records\":%u,\"allocated_evidence\":%u" :
                 " placement_known=%s allocated_session=%u allocated_motion=%u allocated_axis=%u allocated_records=%u allocated_evidence=%u",
                 flag(known), unsigned(allocated.session),unsigned(allocated.motion),unsigned(allocated.axis),
                 unsigned(allocated.records),unsigned(allocated.evidence));
    } else if (line.count == 1) {
        MemorySample sample;
        if (!readMemory_ || !readMemory_(sample)) { error(line.id,line.json,"memory","platform_measurements_unavailable"); return; }
        text.add(line.json ? ",\"ok\":true,\"internal\":{\"total\":%u,\"free\":%u,\"low\":%u,\"largest\":%u},\"8bit\":{\"total\":%u,\"free\":%u,\"low\":%u,\"largest\":%u},\"CanTask\":{\"stack\":%u,\"minimum_free\":%u}" :
                 "internal total=%u free=%u low=%u largest=%u 8bit total=%u free=%u low=%u largest=%u CanTask stack=%u minimum_free=%u",
                 unsigned(sample.internal.total),unsigned(sample.internal.free),unsigned(sample.internal.low),unsigned(sample.internal.largest),
                 unsigned(sample.byteAccessible.total),unsigned(sample.byteAccessible.free),unsigned(sample.byteAccessible.low),unsigned(sample.byteAccessible.largest),
                 unsigned(sample.canTaskStack),unsigned(sample.canTaskMinimumFree));
        if (readTaskMemory_) {
            TaskMemory tasks;
            readTaskMemory_(UINT32_MAX,tasks);
            text.add(line.json ? ",\"task_total\":%u,\"task_pages\":%u" : " task_total=%u task_pages=%u",
                     tasks.total,tasks.pages);
        }
    } else { error(line.id,line.json,"memory","invalid_arguments"); return; }
    text.end(line.json);
    if (!text.valid || !enqueue(text.bytes,false,line.id)) error(line.id,line.json,"memory","reply_unavailable");
}
void ProbeConsole::attachNodeTable(RuntimeNodeTable& table) noexcept {
    if (nodes_ != &table) nodeConfirmationAvailable_ = false;
    nodes_ = &table;
    table.setChangeObserver(this, [](void* context, unsigned slot, bool structural) {
        auto& self = *static_cast<ProbeConsole*>(context);
        const auto* row = self.nodes_->entry(slot);
        // A removed slot may be reused for a different drive, even one of the same model.
        const auto& original = self.releasedNode_;
        if (structural && self.nodeConfirmationAvailable_ &&
            original.reservation.target.channel.binding.logicalAxisId == slot + 1) {
            const auto& product = self.releasedProduct_;
            if (!row || !self.nodes_->controlled(slot) ||
                (row->nodeId != original.beforeNode && row->nodeId != original.request.node) ||
                row->expectedIdentity.deviceType != product.deviceType ||
                row->expectedIdentity.vendorId != product.vendorId ||
                row->expectedIdentity.productCode != product.productCode ||
                row->expectedIdentity.modelCode != product.modelCode)
                self.nodeConfirmationAvailable_ = false;
        }
        const RuntimeNodeEntry empty;
        if (self.axisSettings_) setAxisSettingsNode(*self.axisSettings_,slot,row ? *row : empty);
        if (structural && self.startup_) self.startup_->nodeEdited(slot,row ? *row : empty);
    });
    table.setApplicationGuard(this, [](void* context, unsigned slot) {
        return static_cast<ProbeConsole*>(context)->beginNodeEdit(slot);
    }, [](void* context, unsigned slot) { static_cast<ProbeConsole*>(context)->finishNodeEdit(slot); });
}
bool ProbeConsole::beginNodeEdit(unsigned slot, bool policyOnly) noexcept {
    // The address collision check covers every declaration, including disabled rows.
    // Keep that inventory stable through the asynchronous reads and download handoff.
    if (!policyOnly && commissioning_ && commissioning_->nodeSetting() && commissioning_->active() &&
        !commissioning_->nodeSetting()->confirmationActive) return false;
    if (sync_ && sync_->active()) return false;
    if ((startup_ && startup_->holdsNode(slot)) || (device_ && device_->discovery().holdsSlot(slot))) return false;
    const uint32_t axis = slot + 1;
    if (device_ && device_->monitoring() && app_.selected() && app_.selected()->channel.binding.logicalAxisId == axis) return false;
    if (device_ && device_->evidence() && device_->evidence()->record() &&
        device_->evidence()->record()->plan.target.channel.binding.logicalAxisId == axis) return false;
    for (const auto& operation : operations_)
        if (operation.used && operation.axisId == axis) return false;
    if (groupStop_)
        for (size_t i = 0; i < groupStop_->memberCount(); ++i)
            if (groupStop_->member(i)->logicalAxisId == axis) return false;
    for (const auto& attachment : motions_) {
        const auto* motion = attachment.motion;
        if (motion && motion->target().channel.binding.logicalAxisId == axis && motion->retained()) return false;
    }
    if (settings_ && settings_->retained() && settings_->target().channel.binding.logicalAxisId == axis) return false;
    if (commissioning_ && commissioning_->retained() && commissioning_->target().channel.binding.logicalAxisId == axis) return false;
    return !runtime_ || (!runtime_->job_.holdsNode(slot) &&
            canRuntimeBeginNodeEdit(runtime_->ingress_, slot, executingLine_, policyOnly));
}
void ProbeConsole::finishNodeEdit(unsigned slot) noexcept {
    if (runtime_) canRuntimeEndNodeEdit(runtime_->ingress_, slot);
}
bool ProbeConsole::releaseCommissioning() noexcept {
    if (commissioning_->active()) return false;
    const auto* node = commissioning_->nodeSetting();
    if (node && nodes_ && node->effectsPossible) {
        releasedNode_ = *node;
        const auto* row = nodes_->entry(node->reservation.target.channel.binding.logicalAxisId - 1);
        nodeConfirmationAvailable_ = row && node->confirmationsUsed < M::LICHUAN_C::NODE_SETTING_CONFIRMATIONS;
        if (nodeConfirmationAvailable_) releasedProduct_ = row->expectedIdentity;
    }
    return commissioning_->release();
}
M::Status ProbeConsole::confirmNode(M::LICHUAN_C::NodeSettingCandidate which, uint64_t now,
                                   uint64_t cutoff) noexcept {
    const auto* held = commissioning_->nodeSetting();
    if (held && !commissioning_->resumedNode_)
        return commissioning_->confirmNodeSetting(which, now, cutoff);
    if (!nodes_ || (!held && !nodeConfirmationAvailable_))
        return M::Status(M::Err::INVALID_CONFIG, 0, "released_node_setting_required");
    const auto& original = releasedNode_.reservation.target.channel.binding;
    const auto& current = commissioning_->target();
    const auto& binding = current.channel.binding;
    // RuntimeNodeTable::rebind closes the old reservation and checks the owner's traffic
    // and service quarantine. A coincident address in another slot is never a successor.
    if (binding.logicalAxisId != original.logicalAxisId || binding.endpoint.bus != original.endpoint.bus ||
        binding.endpoint.profile != original.endpoint.profile ||
        binding.bindingGeneration <= original.bindingGeneration ||
        nodes_->slotFor(binding.endpoint.address) != int(original.logicalAxisId - 1))
        return M::Status(M::Err::INVALID_CONFIG, 0, "retired_original_binding_and_rebound_axis_required");
    const auto identity = app_.requireDeclaredProduct(current, now, cutoff - now);
    if (!identity) return identity;
    if (held) return commissioning_->confirmNodeSetting(which, now, cutoff);
    const auto result = commissioning_->beginNodeConfirmation(releasedNode_, which, now, cutoff);
    if (result) nodeConfirmationAvailable_ = false;
    return result;
}
void ProbeConsole::dispatchNodes(const ConsoleLine& line, uint64_t now) noexcept {
    auto reject = [&](const char* reason) { error(line.id, line.json, "nodes", reason); };
    if (!nodes_) { reject("node_table_not_attached"); return; }
    ConsoleText text;
    text.start(line.json, line.id, "reply", "nodes");
    const char* action = line.token(1);
    uint32_t value = 0, second = 0;
    M::Status status;
    const char* fmtRole = nullptr;
    if (line.count == 1) {
        text.add(line.json ? ",\"ok\":true,\"count\":%u,\"capacity\":%u" : "%u entries, %u slots",
                 nodes_->size(), unsigned(RuntimeNodeTable::CAPACITY));
    } else {
        if (!number(line.token(2), value)) { reject("node_or_slot_required"); return; }
        const int slot = is(action,"slot") && value < RuntimeNodeTable::CAPACITY ? int(value) : nodes_->slotFor(value);
        const auto* row = slot >= 0 ? nodes_->entry(unsigned(slot)) : nullptr;
        if (is(action,"add") && (line.count == 4 || line.count == 6)) {
            RuntimeNodeEntry next;
            if (!value || value > 127 || !parseRole(line.token(3), next.role)) { reject("invalid_node_or_role"); return; }
            next.nodeId = uint8_t(value);
            next.expectedIdentity = M::LICHUAN_C::measuredIdentity();
            if (line.count == 6 && (!number(line.token(4), next.expectedIdentity.vendorId) ||
                                     !number(line.token(5), next.expectedIdentity.productCode))) {
                reject("invalid_expected_identity"); return;
            }
            status = nodes_->add(next, now);
        } else if (is(action,"slot") && line.count == 3 && value < RuntimeNodeTable::CAPACITY && !row) {
            text.add(line.json ? ",\"ok\":true,\"slot\":%u,\"occupied\":false" : "slot=%u empty", unsigned(value));
        } else if (!row) { reject("unknown_node"); return; }
        else if (line.count == 3 && (is(action,"slot") || is(action,"show"))) {
            fmtRole = row->role == NodeRole::CONTROLLED ? "controlled" : "monitor-only";
            text.add(line.json ? ",\"ok\":true,\"slot\":%d,\"node\":%u,\"profile\":\"lichuan_c\",\"role\":\"%s\",\"enabled\":%s,\"generation\":%lu,\"vendor\":%lu,\"product\":%lu,\"period_ms\":%lu,\"stale_ms\":%lu" :
                     "slot=%d node=%u profile=lichuan_c role=%s enabled=%s generation=%lu vendor=%lu product=%lu period_ms=%lu stale_ms=%lu",
                     slot, unsigned(row->nodeId), fmtRole, flag(row->enabled), (unsigned long)row->generation,
                     (unsigned long)row->expectedIdentity.vendorId, (unsigned long)row->expectedIdentity.productCode,
                     (unsigned long)row->periodMs, (unsigned long)row->staleMs);
        } else if (line.count == 3 && is(action,"health")) {
            NodeMonitor view;
            if (!nodes_->monitor(unsigned(slot), now, view)) { reject("disabled_or_invalid_time"); return; }
            text.add(line.json ? ",\"ok\":true,\"sampled\":%s,\"heartbeat_seen\":%s,\"heartbeat_fresh\":%s,\"heartbeat_us\":\"%llu\",\"tpdo_seen\":%s,\"tpdo_fresh\":%s,\"tpdo_us\":\"%llu\",\"emcy_seen\":%s,\"emcy_us\":\"%llu\",\"emcy_code\":%u,\"emcy_count\":%lu,\"poll_limit\":\"host_tx_turns_and_bus_time\"" :
                     "sampled=%s heartbeat_seen=%s fresh=%s us=%llu tpdo_seen=%s fresh=%s us=%llu emcy_seen=%s us=%llu code=%u count=%lu poll_limit=host_tx_turns_and_bus_time",
                     flag(view.sampled), flag(view.heartbeatSeen), flag(view.heartbeatFresh), (unsigned long long)view.heartbeatUs,
                     flag(view.tpdoSeen), flag(view.tpdoFresh), (unsigned long long)view.tpdoUs,
                     flag(view.emcySeen), (unsigned long long)view.emcyUs, unsigned(view.emcyCode), (unsigned long)view.emcyCount);
        } else if (line.count == 3 && is(action,"remove")) status = nodes_->remove(unsigned(slot), now);
        else if (line.count == 4 && is(action,"rebind") && number(line.token(3), second) && second && second <= 127) {
            RuntimeNodeEntry next = *row;
            next.nodeId = uint8_t(second);
            status = nodes_->rebind(unsigned(slot), next, now);
        } else if (line.count == 4 && is(action,"enable") && (is(line.token(3),"on") || is(line.token(3),"off")))
            status = nodes_->setEnabled(unsigned(slot), is(line.token(3),"on"), now);
        else if (line.count == 4 && is(action,"role")) {
            NodeRole role;
            if (!parseRole(line.token(3),role)) { reject("invalid_role"); return; }
            status = nodes_->setRole(unsigned(slot),role,now);
        } else if (line.count == 5 && is(action,"observe") && number(line.token(3),value) && number(line.token(4),second) &&
                   nodes_->setObservation(unsigned(slot),value,second)) {}
        else { reject("invalid_arguments"); return; }
        if (!status) {
            if (status.code == M::Err::ILLEGAL_VALUE && is(status.msg,"node_capacity")) {
                char reason[48];
                std::snprintf(reason, sizeof reason, "requested %u, fits %u", unsigned(status.detail), unsigned(RuntimeNodeTable::CAPACITY));
                reject(reason);
            } else reject(status.msg);
            return;
        }
        if (!is(action,"health") && !is(action,"show") && !is(action,"slot"))
            text.add(line.json ? ",\"ok\":true,\"wire_work\":false" : "OK no wire work");
    }
    text.end(line.json);
    if (!text.valid || !enqueue(text.bytes,false,line.id)) error(line.id,line.json,"nodes","reply_unavailable");
}
} // namespace MotorControlCANExample
