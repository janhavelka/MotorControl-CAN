/** @file CanRuntimeMotion.h
 * @brief Owner-task executor for explicit typed requests and the shared console.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "CanRuntime.h"
#include "ProbeConsole.h"

namespace MotorControlCANExample {
struct WatchdogHealth;
class HeadlessJob;
class NodeSupervisor;
class SupervisorRecovery;
class SupervisedTransfer;
/** Sole-worker example backend. Construct only after its stationary console, owner, ingress and job.
 * The worker services the owner and console, then calls the runtime. Its before-dispatch hook advances the job.
 * Board callbacks preserve the same arming and per-boot budgets for every producer.
 */
class CanRuntimeMotion {
  public:
    /** Attach a stationary worker-owned executor to the console. Construction performs no device I/O.
     * @param console Existing command parser, axis registry and retained output.
     * @param owner Sole owner for the physical interface used by the console.
     * @param ingress Shared command ingress. Producers submit here from their allowed contexts.
     * @param job Stationary application runner using the same ingress. */
    CanRuntimeMotion(ProbeConsole& console, CanBusOwner& owner, CanRuntimeDetail::IngressState& ingress,
                     HeadlessJob& job) noexcept;
    /** Get callbacks for the application's single owner pass.
     * @return Callbacks borrowing this executor, the native owner and the job. */
    CanExecutor executor() noexcept;
    /** Install the stationary application policies before the next owner pass.
     * @param nodes Caller-owned node policies, status and trace.
     * @param recovery Controller and motion repair state on this task.
     * @param transfers Caller-owned array with CAN_RUNTIME_AXES transfer slots.
     * @param services Live adapter belonging to this owner.
     * @param context Borrowed interface context. @param installFailed True only for a failed controller install. */
    void attachRepair(NodeSupervisor& nodes, SupervisorRecovery& recovery,
                      SupervisedTransfer* transfers, MotorControlCAN::CANOPEN::SdoClient& services,
                      void* context = nullptr, bool (*installFailed)(void*) = nullptr) noexcept;
    /** Read the platform clock before sampling inputs.
     * @param[out] nowUs Owner pass start in microseconds, unchanged on failure.
     * @return False on clock failure. No input is sampled and a fitted line trips locally. */
    bool beginBoardPass(uint64_t& nowUs) noexcept;
    /** Service the fitted stop line and indicators after the owner turn.
     * @param health Completed owner pass evidence. A failed clock withholds WDI and
     * attempts STOP at the last known line time, without dispatching a group. */
    void serviceBoardOutputs(WatchdogHealth health) noexcept;
    /** Sample debounced board inputs before the owner can transmit. Publish each new stop once.
     * @param nowUs Current worker time, in microseconds. */
    void sampleBoardInputs(uint64_t nowUs) noexcept;
    /** Drive status LEDs from current board and axis evidence. @param healthy CAN worker health.
     * @param nowUs Worker time in microseconds. */
    void updateBoardLeds(bool healthy, uint64_t nowUs) noexcept;
    /** @return True when a currently attached axis has failed, lost its binding or needs reconciliation.
     * Sample after owner service, including newly arrived EMCYs. */
    bool boardAxisBlocked() const noexcept;
    /** Optional worker-local board integration. Pointed-to objects outlive the executor. */
    struct Board {
        void* context = nullptr; ///< Caller-owned board object supplied to each callback.
        /** Check actual board configuration and arming immediately before dispatch.
         * The line is null for typed commands. The clock uses owner microseconds.
         * Return null to admit or static reason text to retain. For an age refusal return the guard
         * name and set the final argument to its positive cap in microseconds. */
        const char* (*check)(void*, const CanCommand&, const ConsoleLine*, uint64_t, uint64_t&) = nullptr;
        /** Account for a successfully dispatched request on its actual route. The optional
         * console line is valid during the callback only. The clock uses owner microseconds. */
        void (*accepted)(void*, const CanCommand&, const ConsoleLine*, uint64_t) = nullptr;
        /** Sample a board-held fault for the supplied current binding. */
        bool (*fault)(void*, const MotorControlCAN::Binding&) = nullptr;
    };
    /** Install stationary board callbacks on the owner task.
     * @param board Callback table copied by value; the board retains ownership of its context. */
    void setBoard(const Board& board) noexcept { board_ = board; }
    /** @param lane Worker axis. @param nowUs Owner time. @param ageUs Positive age bound.
     * @param incidentUs Earliest eligible alarm evidence.
     * @return True when a complete reviewed incident report belongs to this axis and current fault. */
    bool alarmReportNamed(unsigned lane, uint64_t nowUs, uint64_t ageUs, uint64_t incidentUs) const noexcept;
    /** @param binding Originally inspected route. @param operation Exact retained read identity.
     * Release only the operator-requested acquisition when its dependent repair is settled. */
    void releaseIncidentRead(const MotorControlCAN::Binding& binding, uint32_t operation) noexcept;
    /** Acknowledge a new checked post-command standstill report on the worker.
     * @param channel Runtime lane index below CAN_RUNTIME_AXES.
     * @param state Original qualified acquisition for the bound axis.
     * @param ageUs Freshness ceiling in microseconds; zero disables only the age check.
     * @param nowUs Current owner clock in microseconds.
     * @param earliestUs Earliest eligible standstill field acquisition in the same clock.
     * @return True only after native acknowledgement succeeds and its generation advances. */
    bool acknowledgeStandstill(unsigned channel, const MotorControlCAN::LICHUAN_C::ReadContext& state,
                              uint64_t ageUs, uint64_t nowUs, uint64_t earliestUs = 0) noexcept;
    /** Install an additional passive board/controller readiness check.
     * @param context Borrowed stationary callback context.
     * @param ready Return true when the driver is ready; null uses the owner's inhibit state alone. */
    void setControllerReady(void* context, bool (*ready)(void*)) noexcept { readyContext_ = context; ready_ = ready; }
    /** @return True when a received line still occupies immutable ingress text. Call on the worker. */
    bool pendingConsole() const noexcept;
    /** @return True while typed work has a retained native identity to service. Call on the worker. */
    bool pendingTyped() const noexcept;
    /** @return True during job execution or settlement of its stop requests. Call on the worker. */
    bool jobActive() const noexcept;
    /** @return True when none of this executor's work remains: no console line text or typed identity,
     * no job running or stopping, no reboot or input stop awaiting its result, no queued command or
     * reserved result in the ingress, no supervised transfer in flight, no lane repair under way and no
     * scheduled controller restart owed (SupervisorRecovery::restartOwed). A pending controller cause that only an
     * explicit recovery can retire, with the schedule disabled or its boot budget spent, does not count: it stays
     * pending in the owner and shown as the controller episode. Pure; call on the worker. */
    bool idle() const noexcept;
    /** Withdraw this executor from its console and from the attached node supervisor, so that the console
     * can end its lifetime (2026-12-10, the S2 console close). Sends nothing. The caller then replaces every
     * CanExecutor copy that borrows this object before the next runtime service and ends this object's
     * lifetime; the application's transfer supervisor attachment stays. A new executor over a new console
     * is constructed and given attachRepair again.
     * @return False, unchanged, unless idle(). */
    bool detachConsole() noexcept;
  private:
    friend class ProbeConsole;
    static constexpr unsigned ORDINARY_LINES = 2;
    static constexpr unsigned COMPACT_BYTES = 192;
    static constexpr unsigned TEXT_SLOTS = ORDINARY_LINES + 2 * CAN_RUNTIME_AXES + 2;
    static constexpr unsigned SHORT_BYTES = 48;
    struct Line {
        CanIdentity id;
        uint32_t operation = 0;
        uint32_t nativeOperation = 0, abortCode = 0;
        MotorControlCAN::ActionOutcome nativeOutcome = MotorControlCAN::ActionOutcome::NONE;
        MotorControlCAN::ActionExecution execution = MotorControlCAN::ActionExecution::NOT_TRANSMITTED;
        MotorControlCAN::ActionCompletion completion = MotorControlCAN::ActionCompletion::NOT_OBSERVED;
        bool abortKnown = false;
        bool json = false, dispatched = false, responded = false, lineStopReply = false, checkTarget = false;
        bool settled = false, succeeded = false, uncertain = false, checked = false;
        // An estimated move depends on the host intent for this channel (one-based).
        // UINT8_MAX latches a settings change while the original text is queued.
        uint8_t estimatedChannel = 0;
        CanAxisMask affectedMask = 0, checkedMask = 0, uncertainMask = 0;
        const char* name = "input";
    };
    struct Active {
        CanIdentity id;
        ProbeMotion* motion = nullptr; // Borrowed attachment pinned until this native result transfers.
        uint32_t operation = 0; // ProbeMotion's retained ID, the app's read ID or the group's ID.
        MotorControlCANOwner::RecoveryId recovery;
    };
    ProbeConsole& console_;
    CanBusOwner& owner_;
    CanRuntimeDetail::IngressState& ingress_;
    HeadlessJob& job_;
    Board board_;
    NodeSupervisor* nodePolicy_ = nullptr;
    SupervisorRecovery* repair_ = nullptr;
    SupervisedTransfer* transfers_ = nullptr;
    MotorControlCAN::CANOPEN::SdoClient* repairServices_ = nullptr;
    void* installContext_ = nullptr;
    bool (*installFailed_)(void*) = nullptr;
    uint64_t nextBusSampleUs_ = 0;
    void superviseRepair(const CanRuntimeStatus&, const CanTerminal*, unsigned, uint64_t) noexcept;
    void attachRepairCommissioning() noexcept;
    CanIdentity inputStops_[6];
    bool brakeChannelReady(const MotorControlCAN::LICHUAN_C::ReadTarget& target) const noexcept;
    void collectInputStops(uint64_t now) noexcept;
    void recordInputAttempt(const CanCommand& command, const MotionStopResult& stop) noexcept;
    CanIdentity rebootStops_[CAN_RUNTIME_AXES];
    uint32_t rebootRequest_ = 0;
    void superviseStartup(const CanRuntimeStatus&, const CanTerminal*, unsigned, uint64_t) noexcept;

    void* readyContext_ = nullptr;
    bool (*ready_)(void*) = nullptr;
    Line lines_[CAN_RUNTIME_SLOTS];
    // A wired stop owns the group reservation until its original reply fits.
    StopLineStatus lineStopState_;
    MotorControlCAN::Status lineStopResult_;
    bool lineStopExecuted_ = false;
    uint64_t textOwners_[TEXT_SLOTS] = {};
    // Queued releases share the two ordinary text slots, never an urgent slot.
    uint64_t releaseGeneration_[ORDINARY_LINES] = {};
    char longLine_[CONSOLE_LINE_CAPACITY] = {};
    char compactLine_[COMPACT_BYTES] = {};
    char urgent_[TEXT_SLOTS - ORDINARY_LINES][SHORT_BYTES] = {};
    char* textBuffer(unsigned slot) noexcept {
        return slot == 0 ? longLine_ : slot == 1 ? compactLine_ : urgent_[slot - ORDINARY_LINES];
    }
    Active active_[CAN_RUNTIME_SLOTS];
    uint32_t nextLine_ = 0;
    uint32_t standstillGeneration_[CAN_RUNTIME_AXES] = {};
    MotorControlCAN::Binding healthBindings_[CAN_RUNTIME_AXES];
    void submitLine(const ConsoleLine&, const char*, size_t, uint64_t) noexcept;
    void deliverConsole() noexcept;
    void rememberTerminal(const ProbeConsole::Operation&) noexcept;
    void dispatchJob(const ConsoleLine&, uint64_t) noexcept;
    Active* find(const CanIdentity&) noexcept;
    bool holdsMotion(const ProbeMotion&) const noexcept;
    bool acknowledgeAt(unsigned lane, const MotorControlCAN::LICHUAN_C::ReadContext& state, uint64_t age,
                       uint64_t now, uint64_t earliest, const CanIdentity& current) noexcept;
    MotorControlCAN::Status requestGroup(MotorControlCAN::LICHUAN_C::StopKind, uint64_t now,
                                         uint64_t deadline) noexcept;
    Line* findLine(const CanIdentity&) noexcept;
    ProbeMotion* lineAxis(const ConsoleLine&) const noexcept;
    /// The node a line addresses: the one `host`/`useaddr` names (in @p named), else the selection or the line's
    /// motion attachment. Null when none is bound.
    const MotorControlCAN::LICHUAN_C::ReadTarget* lineTarget(const ConsoleLine&, const CanCommand&,
                                                            MotorControlCAN::LICHUAN_C::ReadTarget& named) const noexcept;
    ProbeMotion* motion(unsigned channel) const noexcept;
    bool boundTarget(unsigned channel, MotorControlCAN::LICHUAN_C::ReadTarget& target) const noexcept;
    bool start(const CanCommand&, uint64_t, CanTerminal&) noexcept;
    bool poll(const CanCommand&, uint64_t, CanTerminal&) noexcept;
    bool dispatchLine(const CanCommand&, uint64_t, CanTerminal&) noexcept;
    bool startLine(const CanCommand&, Line&, ConsoleLine&, uint64_t, CanTerminal&) noexcept;
    void cancel(const CanCommand&, uint64_t) noexcept;
    void snapshot(uint64_t, CanRuntimeStatus&) noexcept;
};
} // namespace MotorControlCANExample
