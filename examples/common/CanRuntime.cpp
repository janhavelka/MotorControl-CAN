// SPDX-License-Identifier: MIT
#include "CanRuntime.h"
#include <algorithm>
#include <new>
#include <type_traits>

namespace MotorControlCANExample {
using CanRuntimeDetail::IngressState;
using CanRuntimeDetail::Phase;
using CanRuntimeDetail::Slot;
namespace {
namespace M = MotorControlCAN;
static_assert(std::is_trivially_destructible<Slot::Work>::value &&
              std::is_trivially_destructible<CanTerminal>::value,
              "Replacing the reserved command or terminal must not discard a resource");
constexpr unsigned FAST_SLOT = CAN_ORDINARY_RESULTS;
constexpr unsigned HALT_SLOT = FAST_SLOT + CAN_RUNTIME_AXES;
constexpr unsigned GROUP_SLOT = HALT_SLOT + CAN_RUNTIME_AXES;
constexpr unsigned RECOVERY_SLOT = GROUP_SLOT + 1;

class Guard {
  public:
    explicit Guard(IngressState& state) : hooks_(state.hooks) {
        if (hooks_.lock) hooks_.lock(hooks_.context);
    }
    ~Guard() { if (hooks_.unlock) hooks_.unlock(hooks_.context); }
  private:
    const CanRuntimeHooks& hooks_;
};
void count(uint32_t& v) { if (v != UINT32_MAX) ++v; }
void acquire(CanQueueStats& q) {
    ++q.depth;
    q.highWater = std::max(q.highWater, q.depth);
}
bool equal(const CanIdentity& a, const CanIdentity& b) {
    return a.token && a.token == b.token && a.source == b.source && a.requestId == b.requestId;
}
Slot* find(IngressState& s, const CanIdentity& id) {
    for (auto& slot : s.slots)
        if (slot.phase != Phase::FREE && equal(slot.identity(), id)) return &slot;
    return nullptr;
}
CanPriority priority(const CanCommand& c) {
    switch (c.kind) {
    case CanCommandKind::CONSOLE_LINE: return c.priority;
    case CanCommandKind::STOP: return CanPriority::AXIS_STOP;
    case CanCommandKind::GROUP_STOP: return CanPriority::GROUP_STOP;
    case CanCommandKind::RECOVER: return CanPriority::RECOVERY;
    default: return CanPriority::ORDINARY;
    }
}
bool moves(const CanCommand& c) {
    return c.kind == CanCommandKind::ENABLE || c.kind == CanCommandKind::MOVE_ABSOLUTE ||
           c.kind == CanCommandKind::MOVE_RELATIVE || c.kind == CanCommandKind::VELOCITY ||
           (c.kind == CanCommandKind::CONSOLE_LINE && c.motion);
}
bool inspectOnly(const CanCommand& c) {
    return c.kind == CanCommandKind::CONSOLE_LINE && c.inspectOnly && !c.motion;
}
// Cannot change drive state. A console line qualifies only through its own parser's upload-only
// classification, and never when it is also motion or a stop/recovery line.
bool readOnly(const CanCommand& c) {
    return c.kind == CanCommandKind::READ_STATE ||
           (c.kind == CanCommandKind::CONSOLE_LINE && c.readOnly && !c.motion && c.priority == CanPriority::ORDINARY);
}
bool unavailable(const IngressState& s, const CanCommand& c) {
    const CanPresenceGate gate = s.status.axes[c.channel].presenceGate;
    if (gate != CanPresenceGate::OFFLINE && gate != CanPresenceGate::DISABLED) return false;
    const CanPriority p = priority(c);
    if (p == CanPriority::RECOVERY || p == CanPriority::GROUP_STOP) return false;
    if (c.kind == CanCommandKind::CONSOLE_LINE && c.localPolicyAccess) return false;
    return p != CanPriority::AXIS_STOP || gate == CanPresenceGate::DISABLED;
}
bool valid(const CanCommand& c, uint64_t now) {
    if (!c.id.requestId || c.id.token || c.id.source > CanSource::SELF_REPAIR ||
        (c.kind == CanCommandKind::CLEAR_ALARM && c.id.source != CanSource::SELF_REPAIR) ||
        c.kind > CanCommandKind::CONSOLE_LINE || priority(c) > CanPriority::RECOVERY ||
        c.channel >= CAN_RUNTIME_AXES)
        return false;
    if (c.noDeadline) {
        if (c.deadlineUs || (c.kind != CanCommandKind::MOVE_RELATIVE &&
            c.kind != CanCommandKind::MOVE_ABSOLUTE && c.kind != CanCommandKind::CONSOLE_LINE))
            return false;
    } else if (now >= c.deadlineUs) return false;
    if (c.kind != CanCommandKind::CONSOLE_LINE && c.kind != CanCommandKind::GROUP_STOP &&
        c.kind != CanCommandKind::RECOVER && !M::validateBinding(c.binding))
        return false;
    if (c.kind == CanCommandKind::MOVE_ABSOLUTE || c.kind == CanCommandKind::MOVE_RELATIVE)
        return c.speedRpm > 0;
    return c.kind != CanCommandKind::VELOCITY || (c.speedRpm && c.durationMs);
}
void notify(IngressState& s, CanEventKind kind, uint8_t channel, uint64_t now,
            const CanIdentity& id = CanIdentity()) {
    CanQueueStats& q = s.stats.event;
    if (q.depth == CAN_EVENT_CAPACITY) {
        s.eventHead = (s.eventHead + 1) % CAN_EVENT_CAPACITY;
        --q.depth;
        count(q.overflow);
        count(s.stats.lostDiagnostics);
    }
    CanEvent& event = s.events[(s.eventHead + q.depth) % CAN_EVENT_CAPACITY];
    event.kind = kind;
    event.channel = channel;
    event.atUs = now;
    event.id = id;
    acquire(q);
}
bool held(const IngressState& s, unsigned channel) {
    return s.slots[GROUP_SLOT].phase != Phase::FREE ||
           s.slots[FAST_SLOT + channel].phase != Phase::FREE || s.slots[HALT_SLOT + channel].phase != Phase::FREE;
}
bool addressesSlot(CanCommandKind kind, unsigned lane, const M::Binding& binding, unsigned channel) {
    return lane == channel || (kind == CanCommandKind::CONSOLE_LINE && binding.logicalAxisId &&
                               binding.logicalAxisId - 1 == channel);
}
CanAdmission reserve(IngressState& s, const CanCommand& c, uint64_t now, CanIdentity& out) {
    if (!valid(c, now)) return CanAdmission::INVALID;
    if (unavailable(s, c)) return CanAdmission::UNAVAILABLE;
    if (s.lastToken == UINT64_MAX) return CanAdmission::IDS_EXHAUSTED;
    for (const auto& slot : s.slots)
        if (slot.phase != Phase::FREE && c.id.source == slot.identity().source &&
            c.id.requestId == slot.identity().requestId) return CanAdmission::DUPLICATE;
    const CanPriority p = priority(c);
    if (s.editingNode != UINT32_MAX &&
        (p == CanPriority::RECOVERY || (p == CanPriority::GROUP_STOP ? s.editingNode < CAN_RUNTIME_AXES :
         addressesSlot(c.kind, c.channel, c.binding, s.editingNode)))) return CanAdmission::INHIBITED;
    unsigned idx = RECOVERY_SLOT;
    if (p == CanPriority::ORDINARY) {
        if (held(s, c.channel) && !inspectOnly(c))
            return CanAdmission::STOP_HELD;
        if (moves(c) && s.status.axes[c.channel].motionInhibited) return CanAdmission::INHIBITED;
        if (s.stats.command.depth == CAN_COMMAND_CAPACITY) {
            count(s.stats.command.overflow);
            return CanAdmission::QUEUE_FULL;
        }
        for (idx = 0; idx < CAN_ORDINARY_RESULTS && s.slots[idx].phase != Phase::FREE; ++idx) {}
        if (idx == CAN_ORDINARY_RESULTS) {
            count(s.stats.results.overflow);
            return CanAdmission::RESULTS_FULL;
        }
    } else {
        if (p == CanPriority::AXIS_STOP) {
            if (!c.fast && s.slots[FAST_SLOT + c.channel].phase != Phase::FREE) return CanAdmission::STOP_HELD;
            idx = (c.fast ? FAST_SLOT : HALT_SLOT) + c.channel;
        }
        if (p == CanPriority::GROUP_STOP) idx = GROUP_SLOT;
        if (s.slots[idx].phase != Phase::FREE) {
            count(s.stats.results.overflow);
            return CanAdmission::RESULTS_FULL;
        }
    }
    Slot& slot = s.slots[idx];
    slot.work.command = c;
    slot.overtakenBeforeDispatch = false;
    slot.work.command.id.token = ++s.lastToken;
    slot.work.command.submittedUs = now;
    const CanAxisStatus& axis = s.status.axes[c.channel];
    if (!c.nodeGeneration && axis.configured && M::sameBinding(c.binding, axis.binding))
        slot.work.command.nodeGeneration = axis.nodeGeneration;
    const bool external = p == CanPriority::ORDINARY && s.hooks.enqueue;
    slot.phase = external ? Phase::ENQUEUED : Phase::READY;
    if (external && !s.hooks.enqueue(s.hooks.context, slot.work.command.id)) {
        slot.phase = Phase::FREE; // Burn the token even though no ticket was published.
        count(s.stats.command.overflow);
        return CanAdmission::QUEUE_FULL;
    }
    if (p == CanPriority::ORDINARY) acquire(s.stats.command);
    if (p == CanPriority::AXIS_STOP) {
        s.stopCut[c.channel] = slot.work.command.id.token;
        if (c.fast) s.fastCut[c.channel] = slot.work.command.id.token;
    }
    if (p == CanPriority::GROUP_STOP)
        for (unsigned ch = 0; ch < CAN_RUNTIME_AXES; ++ch) {
            s.stopCut[ch] = slot.work.command.id.token;
            if (c.fast) s.fastCut[ch] = slot.work.command.id.token;
            const auto& axis = s.status.axes[ch];
            s.groupBindings[ch] = axis.configured && axis.presenceGate != CanPresenceGate::DISABLED ?
                                  axis.binding : M::Binding();
            s.groupNodes[ch] = s.status.axes[ch].nodeGeneration;
        }
    acquire(s.stats.results);
    slot.cancel = slot.cancelSent = false;
    out = slot.work.command.id;
    return CanAdmission::ACCEPTED;
}
void drain(IngressState& s) {
    if (!s.hooks.dequeue) return;
    for (unsigned i = 0; i < CAN_COMMAND_CAPACITY; ++i) {
        CanIdentity id;
        if (!s.hooks.dequeue(s.hooks.context, id)) break;
        Slot* slot = find(s, id);
        if (slot && slot->phase == Phase::ENQUEUED) slot->phase = Phase::READY;
    }
}
bool selectable(const Slot& slot) {
    return slot.phase == Phase::READY || slot.phase == Phase::DEFERRED;
}
Slot* next(IngressState& s) {
    for (unsigned kind = 0; kind < 2; ++kind) {
        const bool fast = kind == 0;
        for (unsigned i = 0; i <= CAN_RUNTIME_AXES; ++i) {
            const unsigned lane = (s.stopCursor + i) % (CAN_RUNTIME_AXES + 1);
            Slot& slot = s.slots[lane == CAN_RUNTIME_AXES ? GROUP_SLOT : (fast ? FAST_SLOT : HALT_SLOT) + lane];
            if (selectable(slot) && slot.work.command.fast == fast) {
                s.stopCursor = (lane + 1) % (CAN_RUNTIME_AXES + 1);
                return &slot;
            }
        }
    }
    Slot& recovery = s.slots[RECOVERY_SLOT];
    if (recovery.phase == Phase::READY || (recovery.phase == Phase::DEFERRED && !s.yieldDeferredRecovery)) {
        s.yieldDeferredRecovery = true;
        return &recovery;
    }
    for (unsigned i = 0; i < CAN_RUNTIME_AXES; ++i) {
        unsigned ch = (s.ordinaryCursor + i) % CAN_RUNTIME_AXES;
        Slot* first = nullptr;
        for (unsigned j = 0; j < CAN_ORDINARY_RESULTS; ++j) {
            Slot& slot = s.slots[j];
            if (selectable(slot) && slot.work.command.channel == ch &&
                (!first || slot.work.command.id.token < first->work.command.id.token)) first = &slot;
        }
        if (first) {
            s.ordinaryCursor = (ch + 1) % CAN_RUNTIME_AXES;
            // A recovery waiting for its own control-reply space shares turns with ordinary
            // work. A newly submitted recovery and explicit stops retain their priority.
            s.yieldDeferredRecovery = false;
            return first;
        }
    }
    return recovery.phase == Phase::DEFERRED ? &recovery : nullptr;
}
void local(CanTerminal& t, CanOutcome outcome, const char* message) {
    t.outcome = outcome;
    t.status = M::Status(M::Err::INVALID_CONFIG, int32_t(outcome), message);
}
bool refuseDispatch(const CanCommand& command, uint64_t now, CanTerminal& result,
                    CanOutcome outcome, const char* message) {
    result = CanTerminal();
    result.id = command.id;
    result.kind = command.kind;
    result.channel = command.channel;
    result.binding = command.binding;
    result.completedUs = now;
    local(result, outcome, message);
    return false;
}
bool dispatchAllowed(IngressState& s, Slot& slot, uint64_t now, CanTerminal& result) {
    const CanCommand& command = slot.work.command;
    const CanPriority p = priority(command);
    const unsigned ch = command.channel;
    if (p == CanPriority::GROUP_STOP) {
        s.groupSuperseded = 0;
        for (unsigned lane = 0; lane < CAN_RUNTIME_AXES; ++lane)
            if (!command.fast && command.id.token < s.fastCut[lane])
                s.groupSuperseded |= canAxisBit(lane);
    }
    slot.overtakenBeforeDispatch = p == CanPriority::AXIS_STOP && !command.fast &&
                                         command.id.token < s.fastCut[ch];
    if (slot.cancel || slot.overtakenBeforeDispatch || (moves(command) && command.id.token < s.stopCut[ch]))
        return refuseDispatch(command, now, result, CanOutcome::CANCELLED, "withdrawn before dispatch");
    if (!command.noDeadline && now >= command.deadlineUs)
        return refuseDispatch(command, now, result, CanOutcome::EXPIRED, "command expired in the queue");
    if (unavailable(s, command))
        return refuseDispatch(command, now, result, CanOutcome::REFUSED, "node_unavailable");
    if (p == CanPriority::ORDINARY && held(s, ch) && !inspectOnly(command))
        return refuseDispatch(command, now, result, CanOutcome::REFUSED, "stop held before dispatch");
    if (p == CanPriority::ORDINARY && moves(command) && s.status.axes[ch].motionInhibited)
        return refuseDispatch(command, now, result, CanOutcome::INHIBITED, "axis motion inhibited before dispatch");
    const CanAxisStatus& axis = s.status.axes[ch];
    if (p != CanPriority::GROUP_STOP && p != CanPriority::RECOVERY && command.binding.logicalAxisId &&
        axis.configured && !inspectOnly(command) && (!M::sameBinding(command.binding, axis.binding) ||
        (command.nodeGeneration && command.nodeGeneration != axis.nodeGeneration)))
        return refuseDispatch(command, now, result, CanOutcome::REFUSED, "command binding or lifecycle changed before dispatch");
    return true;
}
void publishStatus(IngressState& s, const CanRuntimeStatus& snapshot, uint64_t now) {
    if (s.status.controllerReady != snapshot.controllerReady) notify(s, CanEventKind::STATE, 0, now);
    for (unsigned ch = 0; ch < CAN_RUNTIME_AXES; ++ch) {
        CanAxisStatus fresh = snapshot.axes[ch];
        const CanAxisStatus& old = s.status.axes[ch];
        const bool same = old.configured && fresh.configured && M::sameBinding(old.binding, fresh.binding) &&
                          old.nodeGeneration == fresh.nodeGeneration;
        if (!same) s.checkedStopPass[ch] = 0;
        if (fresh.configured != old.configured || fresh.bootKnown != old.bootKnown || fresh.bootUs != old.bootUs ||
            fresh.noResponseKnown != old.noResponseKnown || fresh.noResponseUs != old.noResponseUs ||
            fresh.noResponseGeneration != old.noResponseGeneration || (fresh.configured && !same))
            notify(s, CanEventKind::PRESENCE, uint8_t(ch), now);
        const bool fault = fresh.fault && (!old.fault || !same);
        if (fault || fresh.faultGeneration > old.faultGeneration) notify(s, CanEventKind::FAULT, uint8_t(ch), now);
        if (fault && fresh.faultGeneration <= old.faultGeneration) {
            fresh.faultGeneration = old.faultGeneration;
            count(fresh.faultGeneration);
        }
        fresh.faultGeneration = std::max(fresh.faultGeneration, old.faultGeneration);
        fresh.uncertaintyGeneration = old.uncertaintyGeneration;
        fresh.presenceGate = old.presenceGate;
        fresh.inhibitedUs = old.inhibitedUs;
        fresh.inhibitGeneration = old.inhibitGeneration;
        if (same && fresh.standstillGeneration > old.standstillGeneration && !fresh.motionInhibited) {
            s.inhibitAfterPass[ch] = 0;
            s.checkedStopPass[ch] = s.stats.heartbeat;
        }
        s.nativeInhibit[ch] = fresh.motionInhibited;
        fresh.motionInhibited = fresh.motionInhibited || s.inhibitAfterPass[ch];
        if (fresh.motionInhibited && !old.motionInhibited) {
            count(fresh.inhibitGeneration);
            fresh.inhibitedUs = now;
        }
        s.status.axes[ch] = fresh;
    }
    s.status.publishedUs = now;
    s.status.controllerReady = snapshot.controllerReady;
}
void finish(IngressState& s, const CanCommand& c, CanTerminal& t, uint64_t now) {
    Slot* slot = find(s, c.id);
    if (!slot || slot->phase != Phase::ACTIVE) return;
    if (t.outcome == CanOutcome::PENDING || t.outcome > CanOutcome::INHIBITED) {
        local(t, CanOutcome::FAILED, "executor returned an empty terminal");
        t.uncertain = true;
    }
    t.id = c.id;
    t.kind = c.kind;
    t.channel = c.channel;
    t.binding = c.binding;
    t.nodeGeneration = c.nodeGeneration;
    t.deadlineUs = c.deadlineUs;
    t.axisStop = priority(c) == CanPriority::AXIS_STOP;
    t.fast = c.fast;
    t.completedUs = now;
    const CanPriority p = priority(c);
    const bool group = p == CanPriority::GROUP_STOP;
    const bool stop = group || p == CanPriority::AXIS_STOP;
    CanAxisMask affected = canAxisBit(c.channel);
    if (p == CanPriority::RECOVERY) affected = t.affectedMask & canAllAxes();
    if (group) {
        affected = t.affectedMask & canAllAxes();
        if (!canAxisAny(affected))
            for (unsigned ch = 0; ch < CAN_RUNTIME_AXES; ++ch)
                if (s.groupBindings[ch].logicalAxisId) affected |= canAxisBit(ch);
    }
    t.affectedMask = affected;
    // A group cannot use one observed or uncertain member as evidence about a different member.
    const CanAxisMask checked = group ? t.checkedMask & affected :
                            (stop && t.outcome == CanOutcome::SUCCEEDED && t.checkedStandstill ? affected : CanAxisMask());
    const CanAxisMask uncertain = group ? t.uncertainMask & affected : (t.uncertain ? affected : CanAxisMask());
    t.checkedMask = checked;
    t.uncertainMask = uncertain;
    t.uncertain = t.uncertain || canAxisAny(uncertain);
    for (unsigned ch = 0; ch < CAN_RUNTIME_AXES; ++ch) {
        const CanAxisMask bit = canAxisBit(ch);
        if (!canAxisAny(affected & bit)) continue;
        CanAxisStatus& axis = s.status.axes[ch];
        if (canAxisAny(uncertain & bit)) count(axis.uncertaintyGeneration);
        // A terminal from an old binding cannot establish standstill on its replacement.
        const uint32_t node = group ? s.groupNodes[ch] : c.nodeGeneration;
        const bool same = axis.configured && M::sameBinding(group ? s.groupBindings[ch] : c.binding, axis.binding) &&
                          (!node || node == axis.nodeGeneration);
        // Poll order can deliver the interrupted move's terminal after its checked stop.
        // Its uncertainty remains in the result and occurrence counter. The later stop still
        // covers that earlier dispatch, only on the same live axis, as long as its native fence is clear.
        const bool covered = same && !s.nativeInhibit[ch] && (moves(c) || stop) &&
                             slot->work.dispatchPass < s.checkedStopPass[ch];
        const bool superseded = group ? (s.groupSuperseded & bit) != 0 : slot->overtakenBeforeDispatch;
        // A read cannot change the drive, so its uncertain end never starts a fence: one that did
        // refused every later node edit, and an absent node's read kept `nodes remove` node_busy (S60).
        // While another effect fences the lane, the read still renews that fence's generation and
        // time, so reconcile and standstill-age checks see it as before; the fence's pass stays.
        const bool read = readOnly(c);
        if (canAxisAny(uncertain & bit) || (stop && !superseded && !canAxisAny(checked & bit))) {
            if (!covered && (!read || s.nativeInhibit[ch] || s.inhibitAfterPass[ch])) {
                count(axis.inhibitGeneration);
                axis.inhibitedUs = now;
                if (!read) s.inhibitAfterPass[ch] = std::max(s.inhibitAfterPass[ch], slot->work.dispatchPass);
            }
        } else if (stop && canAxisAny(checked & bit) && same) {
            // An earlier HALT can be polled after a newer fast stop with unknown effects.
            // That older standstill cannot clear the newer operation's inhibit.
            if (slot->work.dispatchPass > s.inhibitAfterPass[ch]) s.inhibitAfterPass[ch] = 0;
            s.checkedStopPass[ch] = std::max(s.checkedStopPass[ch], slot->work.dispatchPass);
        }
        axis.motionInhibited = s.nativeInhibit[ch] || s.inhibitAfterPass[ch];
    }
    s.status.publishedUs = now;
    new (&slot->result) CanTerminal(t);
    slot->phase = Phase::DONE;
    notify(s, CanEventKind::TERMINAL, t.channel, now, t.id);
}
} // namespace
CanRuntimeDetail::IngressState::IngressState() noexcept {
    stats.command.capacity = CAN_COMMAND_CAPACITY;
    stats.results.capacity = CAN_RUNTIME_SLOTS;
    stats.event.capacity = CAN_EVENT_CAPACITY;
}
bool canRuntimeConfigure(IngressState& s, const CanRuntimeHooks& h) noexcept {
    if (s.configured || s.serviced || s.lastToken || bool(h.lock) != bool(h.unlock) ||
        bool(h.enqueue) != bool(h.dequeue)) return false;
    s.hooks = h;
    s.configured = true;
    return true;
}
void canRuntimeSetPresence(IngressState& s, unsigned channel, CanPresenceGate gate) noexcept {
    if (channel >= CAN_RUNTIME_AXES) return;
    Guard lock(s);
    s.status.axes[channel].presenceGate = gate;
}
CanAdmission canRuntimeSubmit(IngressState& s, const CanCommand& c, uint64_t now, CanIdentity& id) noexcept {
    CanAdmission a;
    {
        Guard lock(s);
        a = reserve(s, c, now, id);
        if (a != CanAdmission::ACCEPTED) count(s.stats.refused);
    }
    if (a == CanAdmission::ACCEPTED && s.hooks.wake) s.hooks.wake(s.hooks.context);
    return a;
}
bool canRuntimeInspect(IngressState& s, const CanIdentity& id, CanTerminal& out) noexcept {
    Guard lock(s);
    Slot* slot = find(s, id);
    if (!slot || slot->phase != Phase::DONE) return false;
    out = slot->result;
    return true;
}
namespace {
bool nodeIdle(const IngressState& s, unsigned channel, const CanIdentity& editing, bool policyOnly = false) {
    if (channel == s.editingNode) return false;
    if (!policyOnly && channel < CAN_RUNTIME_AXES && s.status.axes[channel].motionInhibited)
        return false;
    for (unsigned i = 0; i < CAN_RUNTIME_SLOTS; ++i) {
        const Slot& slot = s.slots[i];
        if (slot.phase == Phase::FREE) continue;
        if (i == RECOVERY_SLOT) return false;
        if (i == GROUP_SLOT) {
            if (channel < CAN_RUNTIME_AXES &&
                (s.groupBindings[channel].logicalAxisId ||
                 (slot.phase == Phase::DONE && canAxisAny(slot.result.affectedMask & canAxisBit(channel)))))
                return false;
            continue;
        }
        const bool done = slot.phase == Phase::DONE;
        const CanCommandKind kind = done ? slot.result.kind : slot.work.command.kind;
        if (slot.phase == Phase::DISPATCHING && kind == CanCommandKind::CONSOLE_LINE &&
            i < CAN_ORDINARY_RESULTS && equal(editing, slot.identity()))
            continue;
        const auto& binding = done ? slot.result.binding : slot.work.command.binding;
        const unsigned lane = done ? slot.result.channel : slot.work.command.channel;
        if (addressesSlot(kind, lane, binding, channel)) return false;
    }
    return true;
}
} // namespace
bool canRuntimeNodeIdle(IngressState& s, unsigned channel, const CanIdentity& editing) noexcept {
    Guard lock(s);
    return nodeIdle(s, channel, editing);
}
bool canRuntimeLaneInFlight(IngressState& s, unsigned channel, const CanIdentity& except) noexcept {
    if (channel >= CAN_RUNTIME_AXES) return true;
    Guard lock(s);
    for (const Slot& slot : s.slots) {
        if (slot.phase == Phase::FREE || slot.phase == Phase::DONE || equal(slot.identity(), except)) continue;
        const CanCommand& c = slot.work.command;
        const CanPriority p = priority(c);
        if (p == CanPriority::ORDINARY && inspectOnly(c) && c.passiveQuery) continue;
        if (p == CanPriority::RECOVERY || p == CanPriority::GROUP_STOP ||
            addressesSlot(c.kind, c.channel, c.binding, channel)) return true;
    }
    return false;
}
CanAxisStatus canRuntimeAxisStatus(IngressState& s, unsigned channel) noexcept {
    Guard lock(s);
    return channel < CAN_RUNTIME_AXES ? s.status.axes[channel] : CanAxisStatus();
}
bool canRuntimeStopPending(IngressState& s) noexcept {
    Guard lock(s);
    for (unsigned i = FAST_SLOT; i <= GROUP_SLOT; ++i)
        if (s.slots[i].phase != Phase::FREE && s.slots[i].phase != Phase::DONE) return true;
    return false;
}
bool canRuntimeBeginNodeEdit(IngressState& s, unsigned channel, const CanIdentity& editing, bool policyOnly) noexcept {
    Guard lock(s);
    if (s.editingNode != UINT32_MAX || !nodeIdle(s, channel, editing, policyOnly)) return false;
    s.editingNode = channel;
    return true;
}
void canRuntimeEndNodeEdit(IngressState& s, unsigned channel) noexcept {
    Guard lock(s);
    if (s.editingNode == channel) s.editingNode = UINT32_MAX;
}
bool canRuntimeTake(IngressState& s, const CanIdentity& id, CanTerminal& out) noexcept {
    Guard lock(s);
    Slot* slot = find(s, id);
    if (!slot || slot->phase != Phase::DONE) return false;
    out = slot->result;
    new (&slot->work) Slot::Work();
    slot->phase = Phase::FREE;
    --s.stats.results.depth;
    return true;
}
namespace {
bool withdraw(IngressState& s, const CanIdentity& id, bool beforeDispatchOnly) noexcept {
    {
        Guard lock(s);
        Slot* slot = find(s, id);
        if (!slot || slot->phase == Phase::DONE) return false;
        if (beforeDispatchOnly && slot->phase != Phase::ENQUEUED && !selectable(*slot)) return false;
        if (slot->cancel) return beforeDispatchOnly;
        if (slot->phase == Phase::ACTIVE || slot->phase == Phase::DISPATCHING) {
            const auto kind = slot->work.command.kind;
            // An admitted velocity owns its due-time stop. Stops and controller recovery
            // also settle natively. Dispatched console operations use their own cancel command.
            if (kind == CanCommandKind::VELOCITY || kind == CanCommandKind::STOP ||
                kind == CanCommandKind::GROUP_STOP || kind == CanCommandKind::RECOVER ||
                kind == CanCommandKind::CONSOLE_LINE)
                return false;
        }
        slot->cancel = true;
    }
    if (s.hooks.wake) s.hooks.wake(s.hooks.context);
    return true;
}
} // namespace
bool canRuntimeCancel(IngressState& s, const CanIdentity& id) noexcept {
    return withdraw(s, id, false);
}
bool canRuntimeWithdrawBeforeDispatch(IngressState& s, const CanIdentity& id) noexcept {
    return withdraw(s, id, true);
}
bool canRuntimeMayDispatch(IngressState& s, const CanCommand& c, uint64_t now, CanTerminal& refusal) noexcept {
    Guard lock(s);
    Slot* slot = find(s, c.id);
    if (!slot || slot->phase != Phase::DISPATCHING)
        return refuseDispatch(c, now, refusal, CanOutcome::REFUSED, "command is outside its dispatch turn");
    return dispatchAllowed(s, *slot, now, refusal);
}
bool canRuntimeDeferDispatch(IngressState& s, const CanIdentity& id) noexcept {
    Guard lock(s);
    Slot* slot = find(s, id);
    if (!slot || slot->phase != Phase::DISPATCHING) return false;
    slot->phase = Phase::DEFERRED;
    return true;
}
bool canRuntimeService(IngressState& s, const CanExecutor& executor, uint64_t now) noexcept {
    CanTerminal terminals[3]; // A previous immediate terminal plus this pass's two native polls.
    unsigned terminalCount = 0;
    {
        Guard lock(s);
        if (s.serviced && now < s.status.publishedUs) return false;
        if (s.serviced) s.stats.worstServiceGapUs = std::max(s.stats.worstServiceGapUs, now - s.stats.lastServiceUs);
        if (!s.serviced) s.rateStartUs = now;
        else count(s.ratePasses);
        const uint64_t window = now - s.rateStartUs;
        if (window >= 1000000) {
            s.stats.passesPerSecond = uint32_t(uint64_t(s.ratePasses) * 1000000 / window);
            s.ratePasses = 0;
            s.rateStartUs = now;
        }
        s.serviced = true;
        s.stats.lastServiceUs = now;
        if (s.stats.heartbeat != UINT64_MAX) ++s.stats.heartbeat;
        if (s.dispatchTerminal) {
            terminals[terminalCount++] = s.lastDispatch;
            s.dispatchTerminal = false;
        }
    }
    if (executor.service) executor.service(executor.context, now);
    const unsigned priorCount = terminalCount;
    unsigned polls = 0;
    for (unsigned scanned = 0; scanned < CAN_RUNTIME_SLOTS && polls < 2; ++scanned) {
        CanCommand command;
        bool cancel = false;
        {
            Guard lock(s);
            Slot& slot = s.slots[s.pollCursor];
            s.pollCursor = (s.pollCursor + 1) % CAN_RUNTIME_SLOTS;
            if (slot.phase != Phase::ACTIVE) continue;
            command = slot.work.command;
            cancel = slot.cancel && !slot.cancelSent;
            if (cancel) slot.cancelSent = true;
        }
        ++polls;
        if (cancel && executor.cancel) executor.cancel(executor.context, command, now);
        CanTerminal& terminal = terminals[terminalCount];
        terminal = CanTerminal();
        bool settled = false;
        if (executor.poll) settled = executor.poll(executor.context, command, now, terminal);
        else {
            local(terminal, CanOutcome::FAILED, "pending command has no executor poll");
            terminal.uncertain = true;
            settled = true;
        }
        if (settled) {
            terminal.id = command.id;
            ++terminalCount;
        }
    }
#if MOTORCONTROLCAN_SDO_CHANNELS > 4
    CanRuntimeStatus& latest = s.workerSnapshot;
    new (&latest) CanRuntimeStatus();
#else
    CanRuntimeStatus latest;
#endif
    if (executor.snapshot) executor.snapshot(executor.context, now, latest);
    {
        Guard lock(s);
        if (executor.snapshot) publishStatus(s, latest, now);
        else s.status.publishedUs = now;
        for (unsigned i = priorCount; i < terminalCount; ++i) {
            Slot* slot = find(s, terminals[i].id);
            if (slot) finish(s, slot->work.command, terminals[i], now);
        }
        latest = s.status;
    }
    if (executor.supervise)
        executor.supervise(executor.context, executor.owner, latest, terminals, terminalCount, now);
    if (executor.beforeDispatch) executor.beforeDispatch(executor.applicationContext, now);
    CanCommand command;
    CanTerminal result;
    bool resuming = false;
    Slot* selected = nullptr;
    {
        Guard lock(s);
        drain(s);
        selected = next(s);
        // A producer can publish after the worker sampled this pass's clock. Leave the
        // winning request queued until the next pass can account for its residence.
        if (!selected || selected->work.command.submittedUs > now) return true;
        resuming = selected->phase == Phase::DEFERRED;
        command = selected->work.command;
        if (!resuming && priority(command) == CanPriority::ORDINARY) --s.stats.command.depth;
        selected->work.dispatchPass = s.stats.heartbeat;
        selected->phase = Phase::DISPATCHING;
        dispatchAllowed(s, *selected, now, result);
    }
    bool ended = true;
    if (result.outcome == CanOutcome::PENDING) {
        const auto dispatch = resuming ? executor.poll : executor.start;
        if (!dispatch) local(result, CanOutcome::REFUSED, "no command executor");
        else ended = dispatch(executor.context, command, now, result);
    }
    {
        Guard lock(s);
        // Only a callback with no native work may explicitly defer. Other pending work is
        // settled on the normal poll path, including effects withdrawn by a later stop.
        if (ended || selected->phase == Phase::DISPATCHING) selected->phase = Phase::ACTIVE;
    }
    if (!ended) return true;
    // A synchronous backend action can change the state its terminal describes.
    if (executor.snapshot) {
        new (&latest) CanRuntimeStatus();
        executor.snapshot(executor.context, now, latest);
        Guard lock(s);
        publishStatus(s, latest, now);
    }
    {
        Guard lock(s);
        finish(s, command, result, now);
        s.lastDispatch = result;
        s.dispatchTerminal = true;
    }
    return true;
}
CanRuntimeStats canRuntimeStats(IngressState& s) noexcept {
    Guard lock(s);
    return s.stats;
}
CanRuntimeStatus canRuntimeStatus(IngressState& s) noexcept {
    Guard lock(s);
    return s.status;
}
void canRuntimeStatus(IngressState& s, CanRuntimeStatus& out) noexcept {
    Guard lock(s);
    out = s.status;
}
bool canRuntimeBrakeReady(IngressState& s, const M::Binding& binding, uint32_t node) noexcept {
    Guard lock(s);
    if (!s.status.controllerReady) return false;
    for (const auto& axis : s.status.axes)
        if (axis.configured && axis.nodeGeneration == node && M::sameBinding(axis.binding, binding))
            return !axis.fault && !axis.motionInhibited;
    return false;
}
bool canRuntimeTakeEvent(IngressState& s, CanEvent& out) noexcept {
    Guard lock(s);
    if (!s.stats.event.depth) return false;
    out = s.events[s.eventHead];
    s.eventHead = (s.eventHead + 1) % CAN_EVENT_CAPACITY;
    --s.stats.event.depth;
    return true;
}
void canRuntimeNotify(IngressState& s, const CanEvent& event) noexcept {
    if (event.kind == CanEventKind::TERMINAL || event.kind > CanEventKind::SELF_REPAIR ||
        event.channel >= CAN_RUNTIME_AXES) return; // Terminal notifications belong to the result publisher.
    Guard lock(s);
    notify(s, event.kind, event.channel, event.atUs, event.id);
}
void canRuntimeQueueHealth(IngressState& s, const CanQueueStats& tx, const CanQueueStats& rx,
                           const CanQueueStats& trace) noexcept {
    Guard lock(s);
    s.stats.tx = tx;
    s.stats.rx = rx;
    s.stats.trace = trace;
}
void canRuntimeServiceHealth(IngressState& s, uint64_t start, uint64_t end, uint32_t stackFree,
                             uint32_t threshold) noexcept {
    if (end < start) return;
    Guard lock(s);
    const uint64_t elapsed = end - start;
    s.stats.maximumPassUs = std::max(s.stats.maximumPassUs, elapsed);
    s.stats.minimumStackFreeBytes = std::min(s.stats.minimumStackFreeBytes, stackFree);
    if (threshold && elapsed > threshold) count(s.stats.slowPasses);
}
void canRuntimeNoteInit(IngressState& s, bool succeeded) noexcept {
    Guard lock(s);
    count(s.stats.initAttempts);
    if (!succeeded) count(s.stats.initFailures);
}
void canRuntimeNoteOutputLoss(IngressState& s, bool refusal) noexcept {
    Guard lock(s);
    count(refusal ? s.stats.lostRefusals : s.stats.lostDiagnostics);
}
} // namespace MotorControlCANExample
