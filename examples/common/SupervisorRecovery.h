/** @file SupervisorRecovery.h
 * @brief Owner-task restart schedule and optional standstill and alarm policies.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "NodeSupervisor.h"

namespace MotorControlCANExample {
class CanRuntimeMotion;
/** Reference application restart policy. All intervals are microseconds in the owner's clock. */
struct RecoverySchedule {
    bool enabled = false; ///< Opt into bounded restarts. Operator requests remain independent.
    uint32_t minimumIntervalUs = 1000000; ///< Delay before first attempt and lower backoff limit.
    uint32_t maximumBackoffUs = 30000000; ///< Upper bound of exponential restart backoff.
    uint32_t windowUs = 60000000; ///< Accounting window starting with the first admitted attempt.
    uint32_t attemptsPerWindow = 3; ///< Maximum automatic restarts per window.
    uint32_t attemptsPerBoot = 5; ///< Maximum automatic restarts for this worker lifetime.
    uint32_t operationBudgetUs = 10000000; ///< Finite cutoff for new repair operations.
};
/** A new physical attempt has its own identity. The caller retains its original result independently. */
struct RepairAttempt {
    CanIdentity id; ///< Exact ingress identity, zero token before admission.
    uint64_t repeatOf = 0; ///< Original quick-stop token, zero for an initial operation.
    uint32_t nativeOperation = 0; ///< Native operation if admission reached the profile.
    CanOutcome outcome = CanOutcome::PENDING; ///< Last known terminal outcome.
    bool uncertain = false; ///< Preserves possible effects after loss of confirmation.
};
/** Exposed controller state and rate-limit accounting; counters do not reset on policy edits. */
struct RecoveryStatus {
    uint64_t dueUs = 0; ///< Next eligible restart processing time.
    uint64_t windowStartedUs = 0; ///< First admission in the current window.
    uint32_t backoffUs = 0; ///< Current restart interval.
    uint32_t attemptsWindow = 0; ///< Accepted restart requests in the current window.
    uint32_t attemptsBoot = 0; ///< Accepted restart requests in the worker lifetime.
    /** A controller cause is awaiting successful retirement. It stays set with the schedule disabled or its boot
     * budget spent, until an explicit recovery retires the cause; SupervisorRecovery::restartOwed tells whether
     * the schedule will still act on it. */
    bool episode = false;
    RepairAttempt last; ///< Latest scheduled restart and its exact result.
};
/** Owner-task stage of one lane's optional repair. */
enum class RepairStage : uint8_t {
    IDLE, ///< No pending operation.
    STOP, ///< New automatic quick stop awaiting dispatch or completion.
    REPEAT, ///< Original quick stop awaiting a separately identified repeat.
    READ, ///< Fresh standstill acquisition and native acknowledgement.
    CLEAR, ///< One qualified alarm-clear attempt.
    INCIDENT ///< Operator-requested single reviewed history and alarm acquisition.
};
/** Stationary caller-owned row. Keep it alive while attached to the worker. */
struct SupervisorRepairSlot {
    RepairStage stage = RepairStage::IDLE; ///< Current operation, including backoff.
    RepairAttempt last; ///< Last admitted automatic attempt; immutable once superseded in stop history.
    RepairAttempt stops[4]; ///< Original followed by at most three independently identified repeats.
    uint8_t stopCount = 0; ///< Populated entries in stops.
    uint32_t clearsWindow = 0; ///< Admitted alarm-clear attempts in this window.
    uint32_t clearsBoot = 0; ///< Admitted alarm-clear attempts in the worker lifetime.
    uint64_t clearWindowUs = 0; ///< First clear admission in the current window.
    bool clearEvidenceNeeded = false; ///< Automatic clear is waiting for an application-supplied reviewed report.
    MotorControlCAN::Status lastStatus; ///< Last settled repair's native or local reason.
    /** @cond INTERNAL */
    MotorControlCAN::Binding binding;
    CanIdentity pending;
    uint64_t dueUs = 0, deadlineUs = 0, afterUs = 0, faultSinceUs = 0;
    uint32_t node = 0, uncertainty = 0, inhibit = 0, fault = 0, ageUs = 0;
    uint32_t handledInhibit = 0, handledFault = 0, observedFault = 0, evidenceGeneration = 0, incidentRead = 0;
    bool reconcile = false;
    /** @endcond */
};
/** One policy scheduler on the sole CAN worker. It owns neither a task nor any CAN frame. */
class SupervisorRecovery {
  public:
    /** @param owner Sole native owner. @param ingress Shared command ingress.
     * @param slots Caller-owned stationary rows. @param count Number of allocated rows. */
    SupervisorRecovery(MotorControlCANOwner::CanBusOwner& owner, CanRuntimeDetail::IngressState& ingress,
                       SupervisorRepairSlot* slots, unsigned count) noexcept;
    /** @param candidate Validated restart schedule. @param nowUs Owner time.
     * @return True when applied at a restart-idle boundary, preserving consumed budgets. */
    bool configure(const RecoverySchedule& candidate, uint64_t nowUs) noexcept;
    /** @return Current restart settings. */
    const RecoverySchedule& policy() const noexcept { return schedule_; }
    /** @return Passive restart state. */
    const RecoveryStatus& controller() const noexcept { return controller_; }
    /** @param id Command identity. @return True only for the current scheduled restart. */
    bool ownsRestart(const CanIdentity& id) const noexcept;
    /** @return True while the schedule still owes the controller an automatic restart: one admitted whose terminal
     * is not yet taken, or a pending cause (the open episode, or an owner cause not yet serviced) with the schedule
     * enabled and boot budget left. A backoff, a pending stop or a spent window only delay that attempt. False when
     * only an explicit recovery can retire the cause, with the schedule disabled or its boot budget spent;
     * controller().episode and the owner's pending causes still show it (2026-12-11, backlog S59). Pure; call on
     * the worker. */
    bool restartOwed() const noexcept;
    /** @param lane Application lane. @return Current repair row or null out of range. */
    const SupervisorRepairSlot* status(unsigned lane) const noexcept;
    /** @param lane Application lane. @param nodes Effective policy.
     * @param nowUs Owner time. @param caller Exact dispatching console inspection, if any.
     * @return True when one new checked read is requested for this inhibit generation. */
    bool requestReconcile(unsigned lane, const NodeSupervisor& nodes, uint64_t nowUs,
                          const CanIdentity& caller = CanIdentity()) noexcept;
    /** @param lane Selected application lane. @param nodes Effective policy. @param nowUs Owner time.
     * @param caller Exact dispatching inspection, when called from the console.
     * @return True when one reviewed alarm incident acquisition is requested for this live fault.
     * Fault/history uploads are never repeated. This request is available only under the explicit clear policy. */
    bool requestIncident(unsigned lane, const NodeSupervisor& nodes, uint64_t nowUs, const CanIdentity& caller = CanIdentity()) noexcept;
    /** @param backend Sole native command executor. @param nodes Effective node policies and evidence.
     * @param state Current runtime status. @param terminals Exact results published this pass.
     * @param count Number of results. @param nowUs Owner time. @param failedInstall Driver confirmed failed installation. */
    void service(CanRuntimeMotion& backend, const NodeSupervisor& nodes, const CanRuntimeStatus& state,
                 const CanTerminal* terminals, unsigned count, uint64_t nowUs, bool failedInstall) noexcept;
    /** @param command Exact work reaching native dispatch or standstill observation.
     * @param stage Required operation. @param nowUs Owner time.
     * @return Frozen evidence requirements if still current and no competing lane work is in flight. */
    const SupervisorRepairSlot* guard(const CanCommand& command, RepairStage stage, uint64_t nowUs) noexcept;
  private:
    MotorControlCANOwner::CanBusOwner& owner_;
    CanRuntimeDetail::IngressState& ingress_;
    SupervisorRepairSlot* slots_;
    unsigned count_;
    RecoverySchedule schedule_;
    RecoveryStatus controller_;
    CanIdentity restart_;
    uint32_t nextId_ = 0, observedFailures_ = 0, observedStarts_ = 0;
    bool installFailed_ = false;
    void serviceController(bool failedInstall, uint64_t now) noexcept;
    void serviceLane(unsigned lane, const CanAxisStatus& axis, const NodePolicy& policy,
                     const NodeStatus& node, const CanTerminal* terminals, unsigned count, uint64_t now, CanRuntimeMotion& backend) noexcept;
    CanAdmission submit(CanCommand& cmd, uint64_t now, CanIdentity& id) noexcept;
};
} // namespace MotorControlCANExample
