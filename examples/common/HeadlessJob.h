/** @file HeadlessJob.h
 * @brief An application job stepped with supplied time through the CAN command interface.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "CanRuntime.h"
#include <stddef.h>

namespace MotorControlCANExample {
/** Action for one application table row. */
enum class JobAction : uint8_t {
    MOVE_TO, ///< Absolute position.
    MOVE_BY, ///< Relative displacement.
    VELOCITY, ///< Finite signed velocity run.
    STOP, ///< Explicit HALT or fast stop.
    WAIT_STANDSTILL, ///< Check a fresh native motion report.
    DWELL, ///< Wait until the supplied duration elapses.
    WAIT_INPUT, ///< Check selected effective logical input levels.
    OPERATOR_ACK ///< Wait for this run and step's acknowledgement.
};
/** A table is immutable from load until the run has finished and another table is loaded.
 * Positions use native command increments and rates use the armed profile's native RPM.
 * WAIT_INPUT uses the backend's documented logical inputs from a successful READ_STATE. */
struct JobStep {
    JobAction action = JobAction::DWELL; ///< Operation to perform.
    uint8_t channel = 0; ///< Zero-based runtime lane.
    int32_t targetSteps = 0; ///< Native position or displacement.
    int32_t speedRpm = 0; ///< Native RPM. Only velocity runs accept negative values.
    uint32_t durationMs = 0; ///< Dwell time or finite velocity duration.
    uint32_t timeoutMs = 30000; ///< Entire step, including queue residence and observation.
    uint32_t inputMask = 0; ///< Nonzero mask for an input wait.
    uint32_t inputValue = 0; ///< Expected values of the selected bits.
    bool background = false; ///< Admit this move/run and proceed while retaining its exact result.
    bool fast = false; ///< Explicit fast stop, or finite velocity's selected stop.
};
/** Current job lifecycle. */
enum class JobState : uint8_t {
    EMPTY, ///< No table selected.
    LOADED, ///< Waiting for an explicit start.
    RUNNING, ///< Executing steps or collecting the last moves.
    STOPPING, ///< Settling the stop attempts.
    WAITING, ///< Aborted. Requires a new load and start.
    COMPLETE ///< All steps and retained motion results settled successfully.
};
/** First cause that interrupted this run. */
enum class JobReason : uint8_t {
    NONE, ///< No interruption.
    OPERATOR_STOP, ///< Application requested termination.
    DEADLINE, ///< Step cutoff elapsed.
    FAULT, ///< Axis fault observation.
    PRESENCE_LOST, ///< Boot-up or new no-response terminal.
    UNCERTAIN, ///< An axis command effect or stop is unconfirmed.
    BINDING_CHANGED, ///< Original binding became unavailable.
    CONTROLLER_DOWN, ///< Worker reports controller unavailable.
    COMMAND_REFUSED, ///< Runtime did not admit the request.
    COMMAND_FAILED, ///< Admitted request did not complete as required.
    IDS_EXHAUSTED, ///< Producer identity range is exhausted.
    CLOCK ///< Application time went backwards.
};
/** Last motion or stop on one lane. Its full original identity survives result transfer. */
struct JobCommandEvidence {
    CanIdentity id; ///< Nonzero token after admission.
    uint32_t nativeOperation = 0; ///< Backend operation when one was prepared.
    uint64_t completedUs = 0; ///< Terminal processing time supplied by the owner.
    CanOutcome outcome = CanOutcome::PENDING; ///< Pending until the retained terminal is taken.
    bool uncertain = false; ///< Preserves the original result, including after a checked stop.
    bool checkedStandstill = false; ///< True only with that stop's observed standstill.
    bool fast = false; ///< Selected stop kind, meaningful on a stop record.
};
/** Snapshot owned by the job, read from its single application context. */
struct JobStatus {
    JobState state = JobState::EMPTY; ///< Current lifecycle.
    JobReason reason = JobReason::NONE; ///< First interruption.
    uint32_t runId = 0; ///< Never reused within this job.
    uint32_t stepIndex = 0; ///< Zero-based step, or count at table end.
    CanAxisMask startedAxes = 0; ///< Bit for each lane the job moved or whose pending motion may have started.
    CanAxisMask stopAttempted = 0; ///< Abort stops requested or adopted.
    CanAxisMask stopConfirmed = 0; ///< Abort stops with checked standstill.
    CanAxisMask stopUnconfirmed = 0; ///< Refused or unconfirmed abort stops.
    CanAdmission admission = CanAdmission::ACCEPTED; ///< Most recent command admission.
    CanOutcome terminal = CanOutcome::PENDING; ///< Outcome which stopped the job, if available.
    MotorControlCAN::Status terminalStatus; ///< Native or board reason supplied with that terminal.
    uint64_t guardUs = 0; ///< Positive age cap named by the terminal, in microseconds.
    JobCommandEvidence motion[CAN_RUNTIME_AXES]; ///< Latest admitted motion per lane.
    JobCommandEvidence stop[CAN_RUNTIME_AXES]; ///< Latest admitted stop per lane.
};
/** @param state Lifecycle. @return Stable text label. */
const char* jobStateName(JobState state) noexcept;
/** @param reason Interruption. @return Stable text label. */
const char* jobReasonName(JobReason reason) noexcept;

/** Call control methods and service from one application context. Runtime submissions,
 * observations and result transfers use the runtime's synchronization. Loading and
 * starting a job never enables a drive. */
class HeadlessJob {
  public:
    /** @param runtime Stationary ingress that outlives this job. */
    explicit HeadlessJob(CanRuntimeDetail::IngressState& runtime) noexcept : runtime_(runtime) {}
    HeadlessJob(const HeadlessJob&) = delete; ///< Single owner of pending identities.
    HeadlessJob& operator=(const HeadlessJob&) = delete; ///< Preserve live ownership.
    /** @param steps Caller-owned immutable array until replaced. @param count One to 32 entries.
     * @return True on successful validation and selection. */
    bool load(const JobStep* steps, size_t count) noexcept;
    /** @param target1 Lane zero target in increments. @param rpm1 Lane zero positive RPM.
     * @param target2 Lane one target in increments. @param rpm2 Lane one positive RPM.
     * @param haltDelayMs Delay before a HALT on lane zero, 1..59999 ms.
     * @return True if the four owned demo steps were selected. */
    bool loadDemo(int32_t target1, uint32_t rpm1, int32_t target2, uint32_t rpm2,
                  uint32_t haltDelayMs) noexcept;
    /** @return True if a previously configured demo can be selected again. */
    bool reloadDemo() noexcept;
    /** @param nowUs Monotonic application time in microseconds. @return True if explicitly started. */
    bool start(uint64_t nowUs) noexcept;
    /** @param nowUs Monotonic application time in microseconds. @return True on transition to stopping. */
    bool stop(uint64_t nowUs) noexcept;
    /** @param runId Exact run. @param stepIndex Exact open operator wait. @return True once per wait. */
    bool acknowledge(uint32_t runId, uint32_t stepIndex) noexcept;
    /** Advance with bounded work. @param nowUs Monotonic application time in microseconds. */
    void service(uint64_t nowUs) noexcept;
    /** @return Borrowed status until the next control or service call. */
    const JobStatus& status() const noexcept { return status_; }
    /** @param channel Zero-based runtime lane.
     * @return True while the running or stopping job monitors this binding's original identity.
     * Includes dwell and operator waits, when there may be no runtime command to inspect. */
    bool holdsNode(unsigned channel) const noexcept;
  private:
    struct Pending {
        CanIdentity id;
        uint32_t step = 0;
        bool laneWasStarted = false; // Earlier job motion still determines abort scope after a later refusal.
    };
    CanRuntimeDetail::IngressState& runtime_;
    const JobStep* steps_ = nullptr;
    size_t count_ = 0;
    JobStep demo_[4];
    bool demoDefined_ = false, stepOpen_ = false, operatorAck_ = false;
    uint64_t lastUs_ = 0, stepDueUs_ = 0, dwellDueUs_ = 0, nextReadUs_ = 0;
    uint32_t nextRequest_ = 0;
    CanRuntimeStatus baseline_;
#if MOTORCONTROLCAN_SDO_CHANNELS > 4
    CanRuntimeStatus live_; // A large table does not borrow the worker stack for each supervision poll.
#endif
    JobStatus status_;
    Pending motion_[CAN_RUNTIME_AXES], control_;
    CanIdentity abortStops_[CAN_RUNTIME_AXES];
    bool busy() const noexcept;
    void advance() noexcept;
    void abort(JobReason reason) noexcept;
    void collect(Pending& pending, uint64_t nowUs) noexcept;
    void stopStarted(uint64_t nowUs) noexcept;
    void enterStep(const JobStep& step, uint64_t nowUs) noexcept;
    void submitStep(const JobStep& step, uint64_t nowUs) noexcept;
    CanAdmission submit(CanCommand& cmd, uint64_t nowUs, CanIdentity& id) noexcept;
};
} // namespace MotorControlCANExample
