/** @file NodeSupervisor.h
 * @brief Owner-task reference policy for node presence, service diagnostics and transitions.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "CanBusOwner.h"
#include "CanRuntime.h"

namespace MotorControlCANExample {
class RuntimeNodeTable;
struct ConsoleBusEvidence;

/** Application observation, independent of drive state or motion readiness. */
enum class Presence : uint8_t {
    UNKNOWN, ///< No evidence for this identity.
    ONLINE, ///< Current identity responded.
    DEGRADED, ///< A node error or the degraded miss threshold was observed.
    OFFLINE, ///< The node's consecutive misses reached its offline threshold.
    DISABLED ///< Occupied, bus-silent application row.
};
/** Contribution of a node to application health, independent of its control permissions. */
enum class SupervisorRole : uint8_t {
    REQUIRED, ///< Included in application aggregation.
    OPTIONAL ///< Visible individually.
};
/** Example defaults are host choices. All time fields are monotonic microseconds.
 * A policy never grants model-specific read or write permission. */
struct NodePolicy {
    bool enabled = true; ///< False inhibits new work and probes. A disabled inventory entry always wins.
    SupervisorRole role = SupervisorRole::REQUIRED; ///< Aggregation policy.
    uint8_t degradedAfter = 2; ///< Positive consecutive operation misses.
    uint8_t offlineAfter = 5; ///< Strictly greater than degradedAfter.
    uint32_t responseTimeoutUs = MotorControlCAN::DEFAULT_RESPONSE_TIMEOUT_US; ///< Per-service cutoff.
    MotorControlCANOwner::SdoReusePolicy reusePolicy = MotorControlCANOwner::SdoReusePolicy::ACCEPTED_RISK_WITH_MARKER; ///< Accepted host reuse premise.
    uint8_t readRetries = 0; ///< Reviewed R-class repeats, zero through three.
    uint8_t writeRetries = 0; ///< Readback-qualified, proved-unsent W-class repeats, zero through three.
    uint8_t motionRetries = 0; ///< M-class repeats must be zero.
    uint8_t otherRetries = 0; ///< N-class repeats must be zero.
    uint8_t quickStopRepeats = 0; ///< Separately identified quick-stop attempts, zero through three.
    uint32_t retryBackoffUs = 100000; ///< Positive initial backoff when repeats are enabled.
    uint32_t probeIntervalUs = 5000000; ///< Positive microseconds between probes: an Offline node's read, or the marker of a route left unresolved under ACCEPTED_RISK_WITH_MARKER, at any presence but Disabled.
    uint32_t eventIntervalUs = 1000000; ///< Minimum interval per kind and source. Zero reports each transition.
    uint32_t heartbeatTimeoutUs = 0; ///< Optional consumer timeout of an observed enabled producer.
    uint32_t staleAgeUs = 0; ///< Optional inclusive maximum age of last response or presence evidence.
    uint32_t bootGraceUs = 0; ///< Grace for a Required row without any evidence.
    bool automaticReconcile = false; ///< Opt into stop, fresh read and explicit standstill acknowledgement.
    uint32_t standstillAgeUs = 1000000; ///< Positive maximum reconciliation observation age.
    bool automaticFaultClear = false; ///< Opt into the released/idle qualified clear path.
    uint32_t faultClearWindowUs = 60000000; ///< Limit window when automatic clear is enabled.
    uint32_t faultClearPerWindow = 1; ///< Maximum clear attempts per window.
    uint32_t faultClearPerBoot = 1; ///< Maximum clear attempts over the boot.
};
/** @param policy Candidate host policy. @return First local validation error; no side effects. */
MotorControlCAN::Status validateNodePolicy(const NodePolicy& policy) noexcept;

/** Named aggregate/trace reason. */
enum class SupervisorCause : uint8_t {
    NONE, ///< No failure observed.
    RESPONSE, ///< SDO, heartbeat or boot-up evidence.
    SERVICE_ERROR, ///< Server present, service answered with an error.
    NO_RESPONSE, ///< No response after a completed operation.
    HEARTBEAT_TIMEOUT, ///< A configured heartbeat consumer timed out.
    EMCY, ///< A nonzero CANopen emergency.
    STALE, ///< Last observed presence is older than the configured inclusive cap.
    BUS_ERRORS, ///< Rate of controller errors exceeds the configured threshold.
    INTERFACE ///< The physical interface is unavailable.
};
/** Transition trace entry kind. */
enum class SupervisorEventKind : uint8_t {
    DEGRADED, ///< Entered the degraded node state.
    OFFLINE, ///< Reached the node offline threshold.
    RETURNED, ///< Evidence returned after Degraded or Offline.
    BOOTUP, ///< New server lifecycle.
    EMCY, ///< New emergency or reset indication.
    BUS_OFF, ///< Interface entered bus-off.
    ERROR_PASSIVE, ///< Controller entered error-passive.
    RECOVERY_STARTED, ///< Controller recovery admitted.
    RECOVERY_SUCCEEDED, ///< Controller recovery retired.
    RECOVERY_FAILED, ///< Controller recovery failed or timed out.
    OVERFLOW ///< Command, result or TX/RX capacity was exhausted. Diagnostic history rollover has separate counters.
};
/** One retained, ordered diagnostic transition, independent of result slots. */
struct SupervisorEvent {
    uint64_t sequence = 0; ///< Nonzero ordered sequence of published events.
    uint64_t atUs = 0; ///< Processing timestamp.
    unsigned slot = UINT32_MAX; ///< Node slot or UINT32_MAX for the interface.
    SupervisorEventKind kind = SupervisorEventKind::DEGRADED; ///< Kind of transition.
    SupervisorCause cause = SupervisorCause::NONE; ///< Contributing observation.
    uint32_t occurrences = 1; ///< Events represented at this sample when only a cumulative source was available.
};
/** Passive, owner-task node snapshot. Totals saturate; local endings never count as misses. */
struct NodeStatus {
    Presence presence = Presence::UNKNOWN; ///< Current presence.
    SupervisorCause cause = SupervisorCause::NONE; ///< Cause of the current projection.
    MotorControlCAN::Binding binding; ///< Current owner route, empty for an inventory-only disabled row.
    uint32_t nodeGeneration = 0; ///< Native lifecycle identity.
    uint32_t evidenceGeneration = 0; ///< Changes when policy interpretation or lifecycle invalidates evidence.
    uint32_t success = 0; ///< Logical operations answered successfully.
    uint32_t errors = 0; ///< Logical operations answered with a service error.
    uint32_t timeouts = 0; ///< Response and heartbeat consumer timeouts, including an answered-with-error response timeout.
    uint32_t misses = 0; ///< Logical operations without an answer, plus separate heartbeat timeout episodes.
    uint32_t staleCount = 0; ///< Transitions from current to stale presence evidence.
    uint32_t consecutiveMisses = 0; ///< Reset by affirmative node evidence.
    uint32_t suppressedByKind[5] = {}; ///< Node event counters in SupervisorEventKind order.
    uint32_t suppressed = 0; ///< Total rate-limited transitions for this row.
    uint32_t repeats = 0; ///< Admitted application repeats, including proved-unsent settings.
    uint64_t lastAttemptUs = 0; ///< Most recent service admission time in microseconds.
    uint64_t lastSuccessUs = 0; ///< Latest successful logical operation processing time.
    uint64_t lastErrorUs = 0; ///< Latest error or timeout processing time.
    uint64_t lastSeenUs = 0; ///< Most recent affirmative node evidence processing time.
    MotorControlCAN::Status lastError; ///< Most recent service or consumer error.
    uint8_t nodeId = 0; ///< Wire ID, zero when empty.
    bool configured = false; ///< An inventory entry or a native route identifies this row.
    bool monitorOnly = false; ///< Inventory permits observations and explicitly requested reads only.
    bool attemptKnown = false; ///< lastAttemptUs is valid, including zero.
    bool successKnown = false; ///< lastSuccessUs is valid, including zero.
    bool errorKnown = false; ///< lastErrorUs is valid, including zero.
    bool seenKnown = false; ///< Last observation is known. A frozen display can predate the current generation.
    bool notObserved = false; ///< A bus-level fault freezes this row.
    bool stale = false; ///< Current affirmative evidence exceeds the configured age.
    bool fault = false; ///< An explicit drive or emergency fault is currently observed.
    bool acceptedCorrelation = false; ///< The owner reopened the route under its accepted reuse premise.
    bool resyncPending = false; ///< The owner has a pending resynchronization step.
    bool reuseStopped = false; ///< Contradictory traffic suspended reuse.
};
/** Current interface diagnostics. Controller counters retain their own read time. */
struct SupervisorBusStatus {
    Presence presence = Presence::UNKNOWN; ///< Interface state, independent of node presence.
    SupervisorCause cause = SupervisorCause::NONE; ///< Named interface fault.
    CanRuntimeStats runtime; ///< Actual ingress, TX, RX, trace and notification queue measurements.
    MotorControlCANOwner::Stats owner; ///< Bus faults, dropped RX, restart and trace counters.
    uint64_t readUs = 0; ///< Current controller sample time.
    uint64_t previousReadUs = 0; ///< Previous controller sample time when deltaKnown.
    uint32_t busErrors = 0; ///< Cumulative bus error callbacks.
    uint32_t arbitrationLost = 0; ///< Cumulative arbitration losses included in busErrors.
    uint32_t busErrorsDelta = 0; ///< Increase in busErrors since previousReadUs.
    uint32_t arbitrationLostDelta = 0; ///< Increase in arbitrationLost since previousReadUs.
    uint16_t transmitErrors = 0; ///< Controller transmit error counter.
    uint16_t receiveErrors = 0; ///< Controller receive error counter.
    int32_t transmitErrorsDelta = 0; ///< Signed transmit error counter change.
    int32_t receiveErrorsDelta = 0; ///< Signed receive error counter change.
    uint32_t suppressedByKind[6] = {}; ///< Bus event counters starting with BUS_OFF.
    uint32_t suppressed = 0; ///< Interface transitions suppressed by the per-kind intervals.
    uint32_t overwritten = 0; ///< Oldest entries replaced when the supervisor trace ring was full.
    bool statusKnown = false; ///< The controller answered with current fault state and levels.
    bool deltaKnown = false; ///< The board supplied a previous sample for cumulative count deltas.
    bool statusDeltaKnown = false; ///< Current and previous controller counter levels are available.
    uint8_t controllerState = 0; ///< ConsoleBusState value from the board's driver.
};
/** Caller-owned stationary row. Construct one per configured application slot. */
struct NodeSupervisorSlot {
    /** @cond INTERNAL */
    NodePolicy active, staged;
    NodeStatus state;
    uint64_t managedStartUs = 0, lastProbeUs = 0, responseUs = 0, heartbeatUs = 0, bootUs = 0, sinceUs = 0;
    uint64_t eventUs[5] = {};
    uint32_t successes = 0, errors = 0, answeredTimeouts = 0, noResponses = 0, emcys = 0;
    uint8_t eventsSeen = 0;
    bool pending = false, responseSeen = false, heartbeatSeen = false, bootSeen = false;
    bool heartbeatExpired = false, managed = false, probeKnown = false;
    bool resetOnResume = false; // Discard frozen presence after a binding or generation change.
    /** @endcond */
};
/** Single-worker reference policy. It never schedules a second task or consumes CAN frames. */
class NodeSupervisor {
  public:
    /** @param owner Sole owner. @param services Its CANopen adapter. @param rows Stationary row array.
     * @param count Number of rows; capped at adapter capacity. @param trace Caller-owned ring or null.
     * @param capacity Ring entries; zero disables recording. All borrowed storage outlives this object. */
    NodeSupervisor(MotorControlCANOwner::CanBusOwner& owner, MotorControlCAN::CANOPEN::SdoClient& services,
                   NodeSupervisorSlot* rows, unsigned count, SupervisorEvent* trace, unsigned capacity) noexcept;
    /** @param table Optional inventory, borrowed. Disabled entries remain visible without routes. */
    void attachInventory(const RuntimeNodeTable* table) noexcept { inventory_ = table; }
    /** @param context Borrowed worker state. @param changed Withdraw dependent readiness and publish
     * the final presence gate when an idle policy edit changes the interpretation of evidence. */
    void onInterpretationChanged(void* context, void (*changed)(void*, unsigned)) noexcept {
        changeContext_ = context;
        changed_ = changed;
    }
    /** @param slot Zero-based row. @return Current effective settings or null out of range. */
    const NodePolicy* policy(unsigned slot) const noexcept;
    /** @param slot Zero-based row. @return Validated staged policy or null if none. */
    const NodePolicy* stagedPolicy(unsigned slot) const noexcept;
    /** @param slot Zero-based row. @return Worker-owned snapshot, or null out of range. */
    const NodeStatus* status(unsigned slot) const noexcept;
    /** @param slot Zero-based row. @param candidate Valid candidate. @return Whether staging succeeded. */
    bool stage(unsigned slot, const NodePolicy& candidate) noexcept;
    /** @param slot Zero-based row. @param nowUs Monotonic time. @param applicationIdle No retained/live application owner.
     * @return True when a staged policy was applied on the idle route; refusal keeps it staged. */
    bool apply(unsigned slot, uint64_t nowUs, bool applicationIdle) noexcept;
    /** @param state Published ingress snapshot. @param runtime Queue and health metrics. @param nowUs Monotonic pass time.
     * Samples real owner/adapter facts without consuming results or refreshing cached observations. */
    void service(const CanRuntimeStatus& state, const CanRuntimeStats& runtime, uint64_t nowUs) noexcept;
    /** @param reading Raw sample including the board's native counter deltas. */
    void observeBus(const ConsoleBusEvidence& reading) noexcept;
    /** @param errorsPerSecond Strictly greater measured rate degrades interface; zero disables threshold.
     * @param eventIntervalUs Interface transition rate limit in microseconds. */
    void setBusPolicy(uint32_t errorsPerSecond, uint32_t eventIntervalUs) noexcept;
    /** @return Operator's error-rate threshold, errors per second. */
    uint32_t busErrorRate() const noexcept { return errorRate_; }
    /** @return Interface event suppression interval, microseconds. */
    uint32_t busEventIntervalUs() const noexcept { return busIntervalUs_; }
    /** @param slot Zero-based row. @return True for an offline or disabled row, stops are checked separately. */
    bool unavailable(unsigned slot) const noexcept;
    /** A probe is due for a controlled, enabled, observed-bus and idle row once probeIntervalUs has
     * passed since the last attempt: on an Offline row, or on a row of any other presence whose SDO
     * route is unresolved under ACCEPTED_RISK_WITH_MARKER while the owner has no resync step pending
     * and reuse is not stopped. That marker is the only path back for such a row, since ordinary work
     * on the route is refused before it is sent; an unanswered probe is one more miss.
     * @param slot Zero-based row. @param nowUs Pass time. @return True when a probe is due. */
    bool probeDue(unsigned slot, uint64_t nowUs) const noexcept;
    /** @param slot Zero-based row. @param nowUs Attempt time. Schedules one next interval, without catch-up. */
    void probeAttempted(unsigned slot, uint64_t nowUs) noexcept;
    /** @param slot Zero-based row. @param nowUs Admission time. Begin one retry-managed operation before owner service.
     * @return True once per active, present binding; physical service attempts in the group do not advance presence independently. */
    bool beginManaged(unsigned slot, uint64_t nowUs) noexcept;
    /** @param slot Zero-based row. @param evidence Owner C3 classification for the entire logical operation.
     * @param error Terminal error when applicable. @param nowUs Terminal processing timestamp.
     * @return True on final accounting of the active group. */
    bool endManaged(unsigned slot, MotorControlCANOwner::EvidenceClass evidence, MotorControlCAN::Status error, uint64_t nowUs) noexcept;
    /** @param slot Zero-based row. @param nowUs Actual admission time of a repeat, never a speculative due time. */
    void repeated(unsigned slot, uint64_t nowUs) noexcept;
    /** @param nowUs Monotonic current time. @return Worst Required row (after grace) and interface status. */
    Presence aggregate(uint64_t nowUs) const noexcept;
    /** @return Worker-owned interface metrics. */
    const SupervisorBusStatus& bus() const noexcept { return bus_; }
    /** @return Number of retained trace entries. */
    unsigned eventCount() const noexcept { return used_; }
    /** @param slot Node slot for node events; UINT32_MAX for interface events. @param kind Event kind.
     * @param lastUs Most recent published transition time. @param suppressed Count suppressed by this kind's interval.
     * @return True for an observed kind for this source; outputs unchanged otherwise. */
    bool eventTiming(unsigned slot, SupervisorEventKind kind, uint64_t& lastUs, uint32_t& suppressed) const noexcept;
    /** @param ordinal Zero is oldest retained. @param out Copied on success. @return False outside retained range. */
    bool event(unsigned ordinal, SupervisorEvent& out) const noexcept;
  private:
    MotorControlCANOwner::CanBusOwner& owner_;
    MotorControlCAN::CANOPEN::SdoClient& services_;
    SupervisorBusStatus bus_;
    const RuntimeNodeTable* inventory_ = nullptr;
    void* changeContext_ = nullptr;
    void (*changed_)(void*, unsigned) = nullptr;
    NodeSupervisorSlot* rows_;
    unsigned count_;
    SupervisorEvent* trace_;
    unsigned capacity_, head_ = 0, used_ = 0;
    uint64_t sequence_ = 0, nowUs_ = 0;
    uint64_t busEventUs_[6] = {};
    uint32_t errorRate_ = 0, busIntervalUs_ = 1000000;
    uint8_t busEventsSeen_ = 0;
    bool busErrorsHigh_ = false, passive_ = false;
    void sample(unsigned slot, const CanRuntimeStatus&, bool frozen, uint64_t nowUs) noexcept;
    void transition(unsigned slot, Presence value, SupervisorCause cause, uint64_t nowUs) noexcept;
    void emit(unsigned slot, SupervisorEventKind kind, SupervisorCause cause, uint64_t nowUs, uint32_t count = 1) noexcept;
    void account(unsigned slot, MotorControlCANOwner::EvidenceClass evidence, MotorControlCAN::Status error, uint64_t nowUs, uint32_t count = 1, SupervisorCause missCause = SupervisorCause::NO_RESPONSE) noexcept;
};
} // namespace MotorControlCANExample
