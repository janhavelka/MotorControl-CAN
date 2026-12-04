// SPDX-License-Identifier: MIT
#include "CanRuntimeMotion.h"
#include "NodeSupervisor.h"
#include "SupervisorRecovery.h"
#include "SupervisedTransfer.h"

namespace MotorControlCANExample {
namespace {
CanPresenceGate presenceGate(const NodeStatus* row) {
    if (!row || !row->configured) return CanPresenceGate::UNMANAGED;
    if (row->presence == Presence::DISABLED) return CanPresenceGate::DISABLED;
    if (row->presence == Presence::OFFLINE) return CanPresenceGate::OFFLINE;
    return CanPresenceGate::OBSERVING;
}
}
void CanRuntimeMotion::attachRepair(NodeSupervisor& nodes, SupervisorRecovery& recovery,
                                    SupervisedTransfer* transfers, MotorControlCAN::CANOPEN::SdoClient& services,
                                    void* context, bool (*failed)(void*)) noexcept {
    if (!transfers) return;
    nodePolicy_ = &nodes;
    repair_ = &recovery;
    transfers_ = transfers;
    repairServices_ = &services;
    installContext_ = context;
    installFailed_ = failed;
    nodes.onInterpretationChanged(this, [](void* context, unsigned lane) {
        auto& self = *static_cast<CanRuntimeMotion*>(context);
        if (auto* motion = self.motion(lane)) motion->forgetPrerequisites();
        canRuntimeSetPresence(self.ingress_,lane,presenceGate(self.nodePolicy_->status(lane)));
    });
    console_.app_.attachTransferSupervisor(nodes, transfers, CAN_RUNTIME_AXES);
    attachRepairCommissioning();
}

void CanRuntimeMotion::attachRepairCommissioning() noexcept {
    if (nodePolicy_ && console_.commissioning_)
        console_.commissioning_->attachTransferSupervisor(*nodePolicy_, transfers_, CAN_RUNTIME_AXES);
}
void ProbeConsole::attachRepairCommissioning() noexcept {
    if (runtime_) runtime_->attachRepairCommissioning();
}

void CanRuntimeMotion::superviseRepair(const CanRuntimeStatus& state, const CanTerminal* terminals,
                                       unsigned count, uint64_t now) noexcept {
    if (!nodePolicy_) return;
    // Sample driver counters once per second. Heartbeats, owner link evidence and terminals
    // still reach the policy every pass. Reading driver counters performs no CAN transmission.
    if (console_.bus_.read && now >= nextBusSampleUs_) {
        ConsoleBusEvidence reading;
        if (console_.bus_.read(console_.bus_.context, now, reading)) nodePolicy_->observeBus(reading);
        nextBusSampleUs_ = now > UINT64_MAX - 1000000 ? UINT64_MAX : now + 1000000;
    }
    nodePolicy_->service(state, canRuntimeStats(ingress_), now);
    for (unsigned lane = 0; lane < CAN_RUNTIME_AXES; ++lane)
        canRuntimeSetPresence(ingress_, lane, presenceGate(nodePolicy_->status(lane)));
    repair_->service(*this, *nodePolicy_, state, terminals, count, now,
                     installFailed_ && installFailed_(installContext_));
    const bool stopPending = canRuntimeStopPending(ingress_);
    for (unsigned lane = 0; lane < CAN_RUNTIME_AXES; ++lane) {
        if (!transfers_[lane].busy() && !nodePolicy_->probeDue(lane,now)) continue;
        transfers_[lane].serviceProbe(owner_, *repairServices_, *nodePolicy_, lane, now,
                                      stopPending || canRuntimeLaneInFlight(ingress_, lane));
    }
}
} // namespace MotorControlCANExample
