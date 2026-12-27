/** @file ProbeMotion.h
 * @brief Retained console motion intent over one existing application axis session.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "ProbeApp.h"
#include <MotorControlCAN/profiles/lichuan_c/Records.h>

namespace MotorControlCANExample {
class ApplicationIo;
/** Concrete retained operation; stop results have their own two slots. */
enum class MotionKind : uint8_t {
    NONE,           ///< No retained ordinary operation.
    MOVE,           ///< Absolute, relative or wrapped finite move.
    VELOCITY,       ///< Finite velocity run, including its own stop.
    HOME,           ///< Method-specific homing.
    ENABLE,         ///< Explicit gated enable.
    ALARM_CLEAR,    ///< Explicit native alarm clear.
    POSITION_CLEAR, ///< Device counter zero, not host origin.
    STOP_NORMAL,    ///< Explicit normal stop request.
    STOP_FAST,      ///< Explicit fast stop request, possibly superseding normal.
    MODE_SELECT,    ///< Typed 6060 mode select (prompt 57); never enables.
    RELEASE         ///< Release from the measured table (prompt 57); never a stop or standstill claim.
};
/** Small owned arithmetic projection. Native getters retain the complete typed preparation. */
struct MotionValue {
    int64_t native = 0; ///< Integer destination value, never converted through floating point.
    MotorControlCAN::NativeQuantity
        requested; ///< Exact endpoint for position; exact destination rate otherwise.
    int64_t endpointNative =
        0; ///< Position only: quantized absolute endpoint in command increments.
    MotorControlCAN::IntegerQuantization quantization; ///< Signed exact destination error.
    double errorBound = 0; ///< Absolute error in command increments or the named native rate.
    bool present = false; ///< False means the other fields are inactive.
    bool relative = false; ///< Position only: native is a displacement, requested is still an endpoint.
    bool exact = true; ///< Whether requested and quantization are exact evidence.
    MotorControlCAN::NativeRateBasis rateBasis = MotorControlCAN::NativeRateBasis::
        COMMAND_INCREMENTS; ///< Rate destination spatial dimension.
    MotorControlCAN::TimeUnit rateTime =
        MotorControlCAN::TimeUnit::SECOND; ///< Rate destination time denominator.
};
/** Per-axis operator hold. A signal records advice without admitting a device operation. */
class EnableFaultHold {
  public:
    /** @param session This axis's native session. A later fault read can identify an already terminated run. */
    void observe(const AxisSession& session) noexcept;
    /** @param health Health of this exact axis. Only a later observed boot-up clears the hold. */
    void observeBoot(const MotorControlCANOwner::Health& health) noexcept {
        if (health.lastBootUpKnown && health.lastBootUpUs > observedUs_)
            acknowledge();
    }
    /** Acknowledge the reported condition locally. Sends no frame. */
    void acknowledge() noexcept {
        reason_ = MotorControlCAN::LICHUAN_C::EnableFaultSignal::NONE;
        pending_ = false;
    }
    /** @return Whether this application finding still needs an operator notice. */
    bool noticePending() const noexcept { return pending_; }
    /** The application successfully delivered or queued a notice of this finding. */
    void noticeQueued() noexcept { pending_ = false; }
    /** @return The unacknowledged finding or NONE. */
    MotorControlCAN::LICHUAN_C::EnableFaultSignal signal() const noexcept { return reason_; }
  private:
    MotorControlCAN::LICHUAN_C::EnableFaultSignal reason_ = MotorControlCAN::LICHUAN_C::EnableFaultSignal::NONE;
    struct Source {
        uint32_t operation = 0;
        uint64_t startedUs = 0;
    } enable_, velocity_;
    uint64_t observedUs_ = 0;
    bool pending_ = false;
    void record(Source& source, MotorControlCAN::LICHUAN_C::EnableFaultSignal signal,
                uint32_t operation, uint64_t startedUs, uint64_t observedUs) noexcept;
};
/** An enable's raw 6064 evidence (backlog S57), without scale or interpretation. The start is the admission
 * read; word 7 and the last accepted step are the native EnableRecord::steps entries that were accepted. An
 * absent value is not printed. Word 7 energizes the stepper and the report may move by a few counts; the
 * enable accepts that and this only makes it visible. Kept once in ProbeMotion, not in every MotionResult,
 * so the retained axis storage stays within the S2 bench's fragmented-heap budget. */
struct EnablePositionEvidence {
    bool startPresent = false; ///< start holds the admission read.
    bool word7Present = false; ///< word7 holds word 7's accepted cycle.
    bool lastPresent = false;  ///< last holds the last accepted step's cycle.
    int32_t start = 0;         ///< 6064 raw counts at admission.
    int32_t word7 = 0;         ///< 6064 raw counts of word 7's accepted cycle.
    int32_t last = 0;          ///< 6064 raw counts of the last accepted step's cycle.
};
/** Owned status projection. A later correlated fault read can add an advisory to a terminal result. */
struct MotionResult {
    uint32_t responseTimeoutUs = 0; ///< Effective per-attempt interval, frozen at admission.
    uint64_t maximumAgeUs = 0; ///< Effective observation guard in microseconds, zero disables expiry.
    MotionKind kind = MotionKind::NONE; ///< Actual requested operation.
    uint32_t id = 0; ///< Stable helper identity; independent of console and native operation IDs.
    uint32_t nativeOperation = 0; ///< Original native operation, never replaced by a fallback ID.
    MotorControlCAN::ActionState state =
        MotorControlCAN::ActionState::EMPTY; ///< Native operation lifecycle.
    MotorControlCAN::ActionOutcome outcome =
        MotorControlCAN::ActionOutcome::NONE; ///< First terminal cause.
    MotorControlCAN::Status status; ///< Operation status, not the request call's admission status.
    MotorControlCAN::ActionExecution execution =
        MotorControlCAN::ActionExecution::NOT_TRANSMITTED; ///< Effecting command evidence.
    MotorControlCAN::ActionCompletion completion =
        MotorControlCAN::ActionCompletion::NOT_OBSERVED; ///< Qualified controller observation only.
    bool uncertain = false;   ///< Retained possible write/read/motion effects.
    bool inputGuardOff = false; ///< Input-limit admission was explicitly disabled for this request.
    bool travelGuard = false; ///< Velocity request used the command-coordinate host guard.
    uint64_t travelPollDistance = 0; ///< Rounded-up requested travel during one host observation interval.
    /** The operation compared a current identity read (prompt 57): moves, velocity, homing, enable, a mode
     * select and a release that sent their word. False for a clear or stop, which compare none, and for an
     * already selected or released answer made without a current identity. */
    bool identityCompared = false;
    /** identityCompared only: firmware fields (1009, 100A, 1018:03, 2001) differ from the reference the
     * operation's qualification was made on; it ran regardless. The native context keeps both tuples. */
    bool firmwareUnqualified = false;
    /** The native context's retry class (prompt 55), copied for an application's repeat policy; the
     * library never repeats work. MOTION_LIKE for moves, velocities, homing and enables. */
    MotorControlCAN::RetryClass retryClass = MotorControlCAN::RetryClass::NOT_REPEATABLE;
    bool abortKnown = false;  ///< Full unsigned abortCode is meaningful.
    uint32_t abortCode = 0;   ///< Never narrowed into Status::detail.
    uint64_t completedUs = 0; ///< Native last processing time; zero is valid.
    MotorControlCAN::LICHUAN_C::EnableFaultSignal enableFault = MotorControlCAN::LICHUAN_C::EnableFaultSignal::NONE; ///< Correlated native advisory.
    MotionValue target;       ///< Move target, in command increments.
    MotionValue rate;      ///< Move/velocity rate or home search rate, with destination dimensions.
    MotionValue creepRate; ///< Home creep rate only.
    /** Application helper IDs of the retained original and replacement. Native contexts retain
     * their own operation IDs separately. Supersession withdraws only the original observer. */
    MotorControlCAN::MoveRelation relation;
    /** The operation ran under an attended experiment the caller set explicitly for it
     * (VelocityGate or EnableGate ATTENDED_EXPERIMENT; prompt 58). That trial takes precedence over a
     * bound record of the same slot, and a result under it qualifies nothing. */
    bool attendedExperiment = false;
    /** Nonzero: the id (LICHUAN_C::recordId) of the bound measured record whose evidence the operation
     * ran under; zero for none. */
    uint32_t record = 0;
};
/** One native component of a requested stop, including its actual command terminal. */
struct StopAttempt {
    bool present = false;   ///< This request created the native component.
    uint32_t operation = 0; ///< Component's native identity.
    MotorControlCAN::ActionState state =
        MotorControlCAN::ActionState::EMPTY; ///< Component lifecycle.
    MotorControlCAN::ActionOutcome outcome =
        MotorControlCAN::ActionOutcome::NONE; ///< Component terminal cause.
    MotorControlCAN::Status status; ///< Component status, independent of earlier attempts.
    MotorControlCAN::ActionExecution execution =
        MotorControlCAN::ActionExecution::NOT_TRANSMITTED; ///< Native command evidence.
    MotorControlCAN::ActionCompletion completion = MotorControlCAN::ActionCompletion::
        NOT_OBSERVED;            ///< Native observation; always absent for best effort.
    bool uncertain = false;      ///< Possible unconfirmed effects.
    bool commandPresent = false; ///< command is an actual retained owner terminal.
    MotorControlCAN::CANOPEN::SdoCompletion command; ///< Owned exact service terminal when present.
};
/** One stable explicit stop request; all fallback/recovery components belong to it. */
struct MotionStopResult {
    MotionResult result;            ///< Requested kind and stable identity with final path outcome.
    StopPath path = StopPath::NONE; ///< Last session path, not proof of physical stopping.
    StopAttempt sequenced;          ///< Original HALT/QUICK_STOP, when one could be composed.
    StopAttempt firstBestEffort;    ///< Controller-fault attempt proved unsent, if any.
    StopAttempt bestEffort;         ///< Last 000B component; no reply ever qualifies its execution.
    bool superseded = false;        ///< A fast request replaced this running normal stop.
};
/** One axis's measured record slots (prompt 58): one per operation a record covers. A position record
 * covers one move kind, so absolute and relative moves have a slot each. */
enum class RecordSlot : uint8_t {
    ENABLE,            ///< MeasuredRecord of RecordKind::ENABLE: requestEnable and startAction's enable.
    POSITION_ABSOLUTE, ///< RecordKind::POSITION, RecordMoveKind::ABSOLUTE: absolute and wrapped moves.
    POSITION_RELATIVE, ///< RecordKind::POSITION, RecordMoveKind::RELATIVE: relative moves.
    VELOCITY           ///< RecordKind::VELOCITY: requestVelocity.
};
/** Record slots per axis: at most one record per slot is held, loaded or bound. An application holds at
 * most RECORD_SLOTS records per attached AxisRecords, so its capacity is that times its axes. */
constexpr unsigned RECORD_SLOTS = 4;
/** What a slot holds, as ProbeMotion::showRecord reports it. */
enum class RecordState : uint8_t {
    EMPTY,  ///< Nothing loaded.
    LOADED, ///< Validated whole and held; no request uses it until useRecord binds it.
    BOUND,  ///< Bound to the axis's current generations: every request of its slot uses it.
    /** Bound earlier, and since then the axis binding, its configuration, the drive's boot (node
     * generation) or the owner's controller epoch (a recovery) changed. Every request of its slot is
     * refused, before any work, until useRecord binds it again or dropRecord forgets it. */
    INVALIDATED
};
/** The generations a record was bound to. A change of any of them invalidates it; none is ever reused,
 * so an invalidated record cannot become current again by itself. */
struct RecordBinding {
    MotorControlCAN::Binding binding; ///< Axis binding, with its binding and configuration generations.
    MotorControlCAN::Generation nodeGeneration = 0; ///< Drive lifecycle epoch; a boot-up advances it.
    uint32_t controllerEpoch = 0; ///< CanBusOwner::controllerEpoch(); a controller recovery advances it.
    uint64_t boundUs = 0;         ///< useRecord's supplied time; zero valid.
};
/** One record slot. Written only through ProbeMotion; an application never edits it. */
struct RecordEntry {
    bool loaded = false; ///< record holds a validated record.
    bool bound = false;  ///< useRecord bound it; binding is meaningful.
    uint32_t id = 0;     ///< LICHUAN_C::recordId of record, nonzero while loaded.
    MotorControlCAN::LICHUAN_C::MeasuredRecord record; ///< The decoded record, as loaded.
    RecordBinding binding;                             ///< The generations bound to, while bound.
};
/** The slot a valid record fills: its kind, and for a position record its move. Pure.
 * @param record A record validateRecord admits; another kind maps to POSITION_ABSOLUTE.
 * @return The record's slot. */
RecordSlot recordSlotOf(const MotorControlCAN::LICHUAN_C::MeasuredRecord& record) noexcept;
/** Caller-owned record storage of one axis, in RAM only: nothing saves or restores it, so an MCU restart
 * forgets every record and a fresh one starts EMPTY. 1408 bytes in the host and the S2 builds (four 296-byte
 * records plus their bookkeeping; compile-time sizes, not measured on a board). Stationary while attached. */
struct AxisRecords {
    RecordEntry slots[RECORD_SLOTS]; ///< Indexed by RecordSlot.
};
/** ProbeMotion::showRecord's copy of one slot. */
struct RecordView {
    RecordSlot slot = RecordSlot::ENABLE;   ///< The slot shown.
    RecordState state = RecordState::EMPTY; ///< Its state now, invalidation included.
    uint32_t id = 0;                        ///< Record id (CRC-32 of the canonical line).
    MotorControlCAN::LICHUAN_C::MeasuredRecord record; ///< The decoded record.
    RecordBinding binding; ///< BOUND or INVALIDATED: the generations it was bound to.
};
/** One stationary attachment, not an executor. ProbeApp owns session progression.
 * All motion/action commands of this session must enter here while attached; external
 * calls that replace its contexts violate retention. The app, owner, registered session,
 * live target, configuration and reference outlive this object. Configuration/reference
 * remain stationary through native terminal settlement. Results retain one ordinary
 * operation and one stop of each kind; only normal-to-fast can overlap stop requests.
 * Release frees helper history only, never resets/reopens the session or clears a fence.
 *
 * Prerequisite reads/identity are borrowed until their setter replaces them or the
 * corresponding request succeeds. Policies and qualification records are copied;
 * nothing here invents qualification, acquires prerequisites or renews observation time.
 * Supplied times are monotonic microseconds, at least owner time, with exclusive deadlines.
 */
class ProbeMotion {
  public:
    /** @return Byte size of this application's per-axis operator record storage. */
    static size_t recordStorageBytes() noexcept { return sizeof(AxisRecords); }
    /** Recheck a board interlock when the adapter is about to submit an ordinary download.
     * @param transfer Exact staged operation. @param now Current worker time, in microseconds.
     * @return False when its permit, switches or brake no longer allow the effect. */
    bool boardAllowsDownload(const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t now) const noexcept;
    /** @param now Current worker time, microseconds. @param age Maximum feedback age, positive.
     * @param lineChangedUs Last transition of the fitted RUN output, microseconds. Zero without a line.
     * @return True for an unfenced idle binding with fresh enabled evidence after the last controlword
     * and fitted relay transition, with alarms clear under the EN86 and ZH86 layouts. */
    bool brakeReleaseEvidence(uint64_t now, uint64_t age, uint64_t lineChangedUs = 0) const noexcept;
    /** Install optional MCU interlocks before this axis is used. @param io Stationary board I/O or null. */
    void setApplicationIo(ApplicationIo* io) noexcept { boardIo_ = io; }

    /** Borrow the actual stationary graph; construction does not open a session or perform I/O.
     * @param app Stationary application. @param owner Its sole owner.
     * @param session Session registered through app.openAxis.
     * @param current Mutable actual route. @param axis Live conversion facts.
     * @param reference Actual qualified witness storage, never synthesized.
     * @param shared Stationary application hold shared by other front ends for this same axis, if supplied. */
    ProbeMotion(ProbeApp& app, MotorControlCANOwner::CanBusOwner& owner, AxisSession& session,
                MotorControlCAN::LICHUAN_C::ReadTarget& current, MotorControlCAN::AxisConfig& axis,
                MotorControlCAN::AxisReference& reference, EnableFaultHold* shared = nullptr) noexcept;
    ProbeMotion(const ProbeMotion&) = delete;            ///< Live storage cannot be copied.
    ProbeMotion& operator=(const ProbeMotion&) = delete; ///< Live storage cannot be copied.
    /** @param app Expected application. @param owner Expected owner.
     * @return Exact app/owner identity, independent of route freshness. */
    bool matches(const ProbeApp& app,
                 const MotorControlCANOwner::CanBusOwner& owner) const noexcept;
    /** @return Actual borrowed live target; never an offline workspace. */
    const MotorControlCAN::LICHUAN_C::ReadTarget& target() const noexcept { return current_; }
    /** @return Borrowed live conversion facts; no implied origin or geometry. */
    const MotorControlCAN::AxisConfig& axisConfig() const noexcept { return axis_; }
    /** Supply startup application's additional native coordinate and motor-RPM bounds.
     * Call between owner turns, before admission; the bounds never widen native qualification.
     * @param minimum Inclusive absolute command-coordinate minimum.
     * @param maximum Inclusive absolute command-coordinate maximum.
     * @param maximumRpm Positive motor RPM ceiling, zero disables this optional application policy. */
    void setApplicationLimits(int32_t minimum, int32_t maximum, uint32_t maximumRpm) noexcept {
        applicationMinimum_ = minimum; applicationMaximum_ = maximum; applicationMaximumRpm_ = maximumRpm;
    }
    /** Declare one physical DI on this axis. Never writes the drive.
     * @param terminal DI0..DI6. @param wiring Caller-declared installation fact.
     * @return True only for a valid current idle axis and declaration.
     */
    bool setInputWiring(uint8_t terminal, MotorControlCAN::InputWiring wiring) noexcept;
    /** @param terminal DI0..DI6. @return Current declaration, UNKNOWN for an invalid terminal. */
    MotorControlCAN::InputWiring inputWiring(uint8_t terminal) const noexcept;
    /** @param enabled True to guard limit input admission. @return False for a busy or invalid axis. */
    bool setLimitGuard(bool enabled) noexcept;
    /** @param enabled True to require an eligible ACTUAL witness on the next velocity run.
     * @return False for a busy or invalid axis. No wire work.
     */
    bool setTravelGuard(bool enabled) noexcept;
    /** @return Current per-axis host admission setting. */
    bool limitGuard() const noexcept { return limitGuard_; }
    /** @return Current per-axis optional velocity travel guard. */
    bool travelGuard() const noexcept { return travelGuard_; }
    /** Copy the selected terminal DI or soft-limit read if current. Keeps its original time.
     * @param nowUs Supplied microseconds. @param ageUs Nonzero inclusive observation age.
     */
    void retainLimitRead(uint64_t nowUs, uint64_t ageUs) noexcept;
    /** Retain explicit external typed acquisitions without expanding the ordinary read grant.
     * @param inputs Checked IO_INPUT_CONFIGURATION context.
     * @param softLimits Checked SOFT_LIMITS context.
     * @param nowUs Supplied microseconds. @param ageUs Nonzero inclusive observation age.
     * @return Both projections copied atomically on success. No borrowed context or renewed time.
     */
    MotorControlCAN::Status setLimitPrerequisites(
        const MotorControlCAN::LICHUAN_C::DriverContext& inputs,
        const MotorControlCAN::LICHUAN_C::DriverContext& softLimits,
        uint64_t nowUs, uint64_t ageUs) noexcept;
    /** Retain compact projections of explicit checked acquisitions.
     * @param assignment Decoded DI configuration with exact target and original acquisition window.
     * @param limits Decoded SOFT_LIMITS read with that same target and its own acquisition window.
     * @param nowUs Supplied monotonic microseconds.
     * @param ageUs Inclusive age bound on both original windows, zero disables the age check.
     * @return Both projections copied atomically on success. No I/O, retained pointer or renewed timestamp.
     */
    MotorControlCAN::Status setLimitObservations(
        const MotorControlCAN::LICHUAN_C::StopInputAssignment& assignment,
        const MotorControlCAN::LICHUAN_C::SoftLimitObservation& limits,
        uint64_t nowUs, uint64_t ageUs) noexcept;
    /** Forget both projections when a new arming cannot supply them. No I/O.
     * @return False without changes while the axis session is busy.
     */
    bool discardLimitObservations() noexcept;
    /** @param nowUs Supplied microseconds. @param ageUs Inclusive age bound, zero disables the age check.
     * @param output Owned decoded assignment, unchanged if no current assignment.
     * @return True for a matching recent read, independent of effective levels.
     */
    bool inputAssignment(uint64_t nowUs, uint64_t ageUs,
                         MotorControlCAN::LICHUAN_C::StopInputAssignment& output) const noexcept;
    /** @param nowUs Supplied microseconds. @param ageUs Nonzero inclusive observation age.
     * @param output Owned input facts, unchanged on refusal.
     * @return Status of joining the assignment with the currently held state read. No I/O.
     */
    MotorControlCAN::Status inputFacts(uint64_t nowUs, uint64_t ageUs,
                                       MotorControlCAN::LICHUAN_C::DriveInputFacts& output) const noexcept;
    /** @param nowUs Supplied microseconds. @param ageUs Nonzero inclusive observation age.
     * @return Current drive software-limit state from held reads. No I/O.
     */
    MotorControlCAN::LICHUAN_C::SoftLimitState softLimitState(uint64_t nowUs, uint64_t ageUs) const noexcept;
    /** Change explicit live command scale with the core's stationary witness checks.
     * @param scale Exact increments per motor turn and caller provenance.
     * @param nowUs Nondecreasing microseconds; original observation time is never renewed.
     * @return Atomic local status. Requires no retained operations/read. Owner and session
     * advance together before publishing the candidate; old control/ordinary prerequisites expire.
     * An armed stop keeps its actual older state and fixed fallback policy. */
    MotorControlCAN::Status configureCommandScale(const MotorControlCAN::UnitScale& scale,
                                                  uint64_t nowUs) noexcept;
    /** Change inclusive host-only absolute command boundaries with a stationary witness.
     * @param known False removes the host bounds. @param minimum Lower command boundary.
     * @param maximum Upper command boundary. @param nowUs Supplied microseconds.
     * @return Checked host change. Never writes the drive's soft limits or renews an observation.
     */
    MotorControlCAN::Status configureHostLimits(bool known, int64_t minimum, int64_t maximum,
                                                 uint64_t nowUs) noexcept;
    /** Establish explicit live host origin, never device zero/save.
     * @param native Native command coordinate of host zero. @param nowUs Supplied microseconds.
     * @return Same atomic host-change contract; consumed reference is withdrawn after success. */
    MotorControlCAN::Status setOrigin(int64_t native, uint64_t nowUs) noexcept;
    /** @return This axis's application hold for local operator acknowledgement. */
    EnableFaultHold& enableFaultHold() noexcept { return hold_; }
    /** @return Current application enable-fault evidence without changing the hold. */
    const EnableFaultHold& enableFaultHold() const noexcept { return hold_; }
    /** @return Guard of this retained enable or velocity attempt, or nullptr without an eligible refusal. */
    const WordSevenGuard* wordSevenGuard() const noexcept;
    /** @return The native session for this axis. */
    const AxisSession& session() const noexcept { return session_; }
    /** @return True only for registered session and complete current route/configuration facts.
     * False while the session has stepped to a configuration epoch that service has not followed yet. */
    bool current() const noexcept;
    /** Withdraw ordinary motion prerequisites after a change of evidence interpretation.
     * The caller owns an idle application boundary. Stop history and native fences survive. */
    void forgetPrerequisites() noexcept;

    /** Name actual move prerequisites. stored must already be registered with retainSettings.
     * @param state Acquired state. @param identity Acquired specimen identity.
     * @param evidence Copied explicit qualification; a record bound to the move's slot (useRecord)
     * replaces it for that move kind. @param profile Copied default profile.
     * @param stored Optional retained settings read. @param options Copied finite budgets.
     * @return Local status; unchanged while an ordinary result is retained or graph is invalid. */
    MotorControlCAN::Status
    setMovePrerequisites(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                         const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
                         const MotorControlCAN::LICHUAN_C::MoveEvidence& evidence,
                         const MotorControlCAN::LICHUAN_C::MoveProfile& profile,
                         const MotorControlCAN::LICHUAN_C::DriverContext* stored,
                         const MotorControlCAN::LICHUAN_C::MoveOptions& options) noexcept;
    /** Install explicit replacement field/edge evidence and an optional measured feedback mapping.
     * @param evidence Copied capability or experiment scope, closed by default.
     * @param feedback Optional owned copy for changed endpoints. @return No change while retained. */
    MotorControlCAN::Status setMoveReplacementPrerequisites(
        const MotorControlCAN::LICHUAN_C::MoveReplacementEvidence& evidence,
        const MotorControlCAN::LICHUAN_C::MoveFeedbackRelation* feedback = nullptr) noexcept;
    /** Name actual velocity prerequisites; no start/reverse/stop qualification is inferred.
     * @param state Acquired state. @param identity Acquired specimen identity.
     * @param evidence Copied qualification. A bound VELOCITY record (useRecord) replaces it, unless it is
     * an ATTENDED_EXPERIMENT, which takes precedence over the record.
     * @param profile Copied native ramps.
     * @param options Copied budgets. A zero stop reserve selects eight exchanges at the binding timeout
     * in effect when the run is requested. A positive reserve is used as supplied.
     * @return Same atomic setter contract as moves. */
    MotorControlCAN::Status
    setVelocityPrerequisites(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                             const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
                             const MotorControlCAN::LICHUAN_C::VelocityEvidence& evidence,
                             const MotorControlCAN::LICHUAN_C::VelocityProfile& profile,
                             const MotorControlCAN::LICHUAN_C::VelocityOptions& options) noexcept;
    /** Install a separate explicit mid-run change record before starting a run. Closed by default;
     * a successful change never manufactures qualification. No device traffic or mode change.
     * @param evidence Copied measured or experiment scope. @return Unchanged while a result is retained. */
    MotorControlCAN::Status setVelocityChangePrerequisites(
        const MotorControlCAN::LICHUAN_C::VelocityChangeEvidence& evidence) noexcept;
    /** Name method-specific home prerequisites; reads remain borrowed until request succeeds.
     * @param state Acquired state. @param identity Acquired specimen identity.
     * @param inputs Acquired input configuration. @param driver Acquired direction configuration.
     * @param evidence Copied qualification. @param options Copied finite budgets.
     * @return Same atomic setter contract as moves. */
    MotorControlCAN::Status
    setHomePrerequisites(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                         const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
                         const MotorControlCAN::LICHUAN_C::DriverContext& inputs,
                         const MotorControlCAN::LICHUAN_C::DriverContext& driver,
                         const MotorControlCAN::LICHUAN_C::HomeEvidence& evidence,
                         const MotorControlCAN::LICHUAN_C::HomeOptions& options) noexcept;
    /** Name explicitly authorized enable evidence; operation/trial identities are not repaired.
     * @param state Acquired state. @param identity Acquired identity, borrowed like state.
     * @param evidence Copied trial authorization and facts. An ATTENDED_EXPERIMENT trial takes precedence
     * over a bound ENABLE record; any other gate is replaced by the record's MEASURED evidence and identity
     * reference.
     * @param options Copied budgets. @return Same atomic setter contract as moves. */
    MotorControlCAN::Status
    setEnablePrerequisites(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                           const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
                           const MotorControlCAN::LICHUAN_C::EnableEvidence& evidence,
                           const MotorControlCAN::LICHUAN_C::ActionOptions& options) noexcept;
    /** Name the fresh report of the regular commands (prompt 57): requestModeSelect, requestRelease, and
     * requestEnable when no explicit enable evidence is named, which then runs EnableGate::MEASURED in mode 1
     * under the session's next operation. Nothing here reads, enables or selects.
     * @param state Complete fresh SDO read of ERRORS, MONITORS, STATUS and FEEDBACK, borrowed until replaced
     * or consumed by a successful request. @param identity Current identity read, borrowed likewise; the
     * enable, the mode select and the release compare it (prepareEnable, prepareModeSelect, prepareRelease).
     * @param loop Optional fresh CONTROL observation, copied, for the
     * release table's row 2 (2500=1); null for none. @param options Copied budgets: maximumAgeUs covering nine
     * fields and commandIntervalUs at least ENABLE_WORD_INTERVAL_US serve all three.
     * @return Same atomic setter contract as moves. */
    MotorControlCAN::Status
    setActionPrerequisites(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                           const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
                           const MotorControlCAN::LICHUAN_C::ControlObservation* loop,
                           const MotorControlCAN::LICHUAN_C::ActionOptions& options) noexcept;
    /** Name acquired clear prerequisites, without reading error history or manufacturing idle.
     * @param state Acquired native prerequisites. @param options Copied budgets.
     * @return Same atomic setter contract as moves. */
    MotorControlCAN::Status
    setClearPrerequisites(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                          const MotorControlCAN::LICHUAN_C::ActionOptions& options) noexcept;
    /** Name stop state and fixed policy; empty state explicitly permits only policy's fallback.
     * May be replaced during motion or a normal stop. No operation is started here.
     * @param state Actual complete read or explicitly empty state. @param policy Copied limits.
     * @return Local status, unchanged for invalid budgets or unregistered session. */
    MotorControlCAN::Status
    setStopPrerequisites(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                         const StopPolicy& policy) noexcept;

    /** Attach this axis's record storage (prompt 58). Without one every record call is refused and every
     * request runs on the evidence its setter named, as before. Nothing is read, sent or bound here.
     * @param storage Caller-owned, stationary while attached; its current contents are kept. */
    void attachRecords(AxisRecords& storage) noexcept { records_ = &storage; }
    /** Load one record line into its slot: decodeRecord validates the whole line, and only a valid
     * record is stored, LOADED, so it takes no effect until useRecord binds it. Never sends, enables or
     * moves anything.
     * @param text Borrowed characters of one line, without its line ending. @param size Character count.
     * @param refusal decodeRecord's reason and key on a decoding failure; NONE otherwise.
     * @param slot Written on success: the slot the record's kind and move fill.
     * @return OK; decodeRecord's status (RecordError detail) for an invalid line; ActionError STATE for no
     * attached storage or an occupied slot (drop it first). Storage unchanged on failure. */
    MotorControlCAN::Status loadRecord(const char* text, size_t size,
                                       MotorControlCAN::LICHUAN_C::RecordRefusal& refusal,
                                       RecordSlot& slot) noexcept;
    /** Load a record built in code, as the line overload, validated with validateRecord.
     * @param record Copied. @param refusal validateRecord's reason and key, NONE otherwise.
     * @param slot Written on success. @return As the line overload. */
    MotorControlCAN::Status loadRecord(const MotorControlCAN::LICHUAN_C::MeasuredRecord& record,
                                       MotorControlCAN::LICHUAN_C::RecordRefusal& refusal,
                                       RecordSlot& slot) noexcept;
    /** Bind a loaded record to this axis: from now on every request of its slot that is not an attended
     * experiment named for it builds its evidence from the record (makeMoveEvidence, makeVelocityEvidence, makeEnableEvidence) and is checked
     * against it (checkRecordMove, checkRecordVelocity, checkRecordEnable) before the library's own
     * preparation, which keeps every library limit. Records the current binding, node generation and
     * controller epoch; binding again after an invalidation records the new ones. Sends, enables and
     * moves nothing, and a retained operation keeps the evidence it was prepared with.
     * @param slot A LOADED, BOUND or INVALIDATED slot. @param nowUs Supplied microseconds, at least the
     * helper's and the owner's latest time.
     * @return OK; ActionError STATE for no storage or an empty slot, TARGET for a stale graph or a record of
     * another model than the session's, TIME for a backward clock. Unchanged on failure. */
    MotorControlCAN::Status useRecord(RecordSlot slot, uint64_t nowUs) noexcept;
    /** Copy one slot's record and binding state, judging invalidation now. No I/O.
     * @param slot Slot to show. @param output Written only when the slot holds a record.
     * @return False for no storage or an empty slot. */
    bool showRecord(RecordSlot slot, RecordView& output) const noexcept;
    /** Forget one slot's record, bound or not; requests of its slot then use their setter's evidence
     * again. A retained operation keeps the evidence it was prepared with. Nothing is sent.
     * @param slot Slot to empty. @return False for no storage or an already empty slot. */
    bool dropRecord(RecordSlot slot) noexcept;

    /** Effective age guard for the next move, velocity, home or stop admission.
     * @param kind Requested motion kind. @return Inclusive microseconds, or zero when off or inapplicable. */
    uint64_t evidenceAgeUs(MotionKind kind) const noexcept;
    /** Identify the age setting behind a refused motion request.
     * @param status Native or profile refusal.
     * @param kind Requested motion kind.
     * @param change True for a change to an admitted motion with frozen options.
     * @param[out] capUs Applicable positive microseconds, zero for a different refusal.
     * @return Static guard field name or null. */
    const char* refusedAgeGuard(MotorControlCAN::Status status, MotionKind kind, bool change,
                                uint64_t& capUs) const noexcept;
    /** Estimate a move cutoff using the binding's timing policy and current admitted evidence.
     * @param request Exact position and speed. @param profile Both ramp times.
     * @param nowUs Supplied decision time. @param[out] cutoff Estimated exclusive time on success.
     * @return Status naming any missing scale, same-basis 6064 acquisition or range. */
    MotorControlCAN::Status estimateMoveDeadline(const MotorControlCAN::MoveRequest& request,
        const MotorControlCAN::LICHUAN_C::MoveProfile& profile, uint64_t nowUs, uint64_t& cutoff) noexcept;
    /** Dispatch wrapped/relative/absolute typed intent. Atomic refusal; no implicit configuration.
     * A record bound to the move's slot builds the evidence and checkRecordMove narrows the request
     * (RecordCheckError detail) before the session's preparation; an absolute move then needs a known
     * witness. A record bound to older generations refuses with ActionError STATE.
     * @param request Exact typed intent. @param nowUs Supplied microseconds.
     * @param noDeadline Omit the overall cutoff when deadlineUs is zero.
     * @param deadlineUs Exclusive future cutoff. @return Native preparation or local refusal. */
    MotorControlCAN::Status requestMove(const MotorControlCAN::MoveRequest& request, uint64_t nowUs,
                                        uint64_t deadlineUs, bool noDeadline = false) noexcept;
    /** Use an explicit request profile (ramp times/setup) with the same acquired prerequisites.
     * @param request Exact typed intent. @param profile Explicit profile for this request.
     * @param noDeadline Omit the overall cutoff when deadlineUs is zero.
     * @param nowUs Supplied microseconds. @param deadlineUs Exclusive future cutoff.
     * @return Same atomic request contract; no stored/default profile is silently substituted. */
    MotorControlCAN::Status requestMove(const MotorControlCAN::MoveRequest& request,
                                        const MotorControlCAN::LICHUAN_C::MoveProfile& profile,
                                        uint64_t nowUs, uint64_t deadlineUs, bool noDeadline = false) noexcept;
    /** Admit one explicit replacement of this helper's active move, keeping both results. A move that ran
     * under a bound measured record (MotionResult::record nonzero) is refused with ActionError STATE before
     * any TX: no record measured a change (prompt 58).
     * @param id Original normalResult().id. @param request Exact selected fields and edge policy.
     * @param nowUs Processing time; the original deadline is retained. @return Atomic admission. */
    MotorControlCAN::Status requestMoveReplacement(uint32_t id,
        const MotorControlCAN::LICHUAN_C::MoveReplacementRequest& request, uint64_t nowUs) noexcept;
    /** Dispatch finite duration and explicit stop selection, preserving exact native-rate units. An
     * attended experiment the setter named runs as named (MotionResult::attendedExperiment). Otherwise a
     * bound VELOCITY record builds the evidence for stopKind and checkRecordVelocity narrows the run
     * first (MotionResult::record); a record bound to older generations refuses with ActionError STATE.
     * @param request Exact rate and duration. @param stopKind Explicit normal/fast choice.
     * @param nowUs Supplied microseconds. @param deadlineUs Exclusive future cutoff.
     * @return Native preparation or local refusal, atomic on failure. */
    MotorControlCAN::Status requestVelocity(const MotorControlCAN::FiniteVelocityRequest& request,
                                            MotorControlCAN::LICHUAN_C::StopKind stopKind,
                                            uint64_t nowUs, uint64_t deadlineUs) noexcept;
    /** As requestVelocity, with an explicit native profile for this run in place of the one the setter
     * named, for example both ramps from LICHUAN_C::prepareAccelerationRamp (VELOCITY_START). The
     * profile is checked by the record and the native preparation exactly as the named one.
     * @param request Exact rate and duration. @param profile Explicit native ramps for this run.
     * @param stopKind Explicit normal/fast choice. @param nowUs Supplied microseconds.
     * @param deadlineUs Exclusive future cutoff. @return Same atomic request contract. */
    MotorControlCAN::Status requestVelocity(const MotorControlCAN::FiniteVelocityRequest& request,
                                            const MotorControlCAN::LICHUAN_C::VelocityProfile& profile,
                                            MotorControlCAN::LICHUAN_C::StopKind stopKind,
                                            uint64_t nowUs, uint64_t deadlineUs) noexcept;
    /** Change the rate of this helper's retained active velocity run once, preserving its stop. A run under
     * a bound measured record (MotionResult::record nonzero) is refused with ActionError STATE before any
     * TX: no record measured a change (prompt 58); an attended-experiment run is unchanged.
     * @param id Stable normalResult().id of that run. @param request Exact engineering rate.
     * @param nowUs Processing time. @return Atomic native admission or refusal; no new result identity. */
    MotorControlCAN::Status requestVelocityChange(uint32_t id,
        const MotorControlCAN::VelocityRequest& request, uint64_t nowUs) noexcept;
    /** Dispatch the typed home; native trigger invalidates the borrowed coordinates exactly once.
     * @param request Exact method/rates/ramp/offset. @param nowUs Supplied microseconds.
     * @param noDeadline Omit the overall cutoff when deadlineUs is zero.
     * @param deadlineUs Exclusive future cutoff. @return Atomic native/local preparation status. */
    MotorControlCAN::Status requestHome(const MotorControlCAN::LICHUAN_C::HomeRequest& request,
                                        uint64_t nowUs, uint64_t deadlineUs, bool noDeadline = false) noexcept;
    /** Dispatch explicit gated enable. No mode selection or automatic retry is added. An attended trial
     * named by setEnablePrerequisites runs as named. Otherwise (the regular MEASURED enable, or other
     * explicit evidence) a bound ENABLE record builds MEASURED evidence and the identity reference, and
     * checkRecordEnable narrows the start report first, on whichever report is named; a record bound to
     * older generations refuses.
     * @param nowUs Supplied microseconds. @param deadlineUs Exclusive future cutoff.
     * @return Atomic native/local preparation status. */
    MotorControlCAN::Status requestEnable(uint64_t nowUs, uint64_t deadlineUs) noexcept;
    /** Dispatch the typed mode select (AxisSession::requestModeSelect) from the named action report.
     * @param modeRaw 1, 3 or 6. @param nowUs Supplied microseconds. @param deadlineUs Exclusive cutoff.
     * @return Native/local status; a mode the report already shows succeeds with nothing sent. */
    MotorControlCAN::Status requestModeSelect(uint8_t modeRaw, uint64_t nowUs, uint64_t deadlineUs) noexcept;
    /** Dispatch the release from the measured table (AxisSession::requestRelease) from the named action
     * report, with no experiment option. Never a stop, never a standstill claim, never resent.
     * @param nowUs Supplied microseconds. @param deadlineUs Exclusive cutoff.
     * @return Native/local status: the table's refusal reason, or OK with the row's word to come or nothing
     * sent for an already released report. */
    MotorControlCAN::Status requestRelease(uint64_t nowUs, uint64_t deadlineUs) noexcept;
    /** Run one regular action (prompt 57) on this helper's own fresh reads, for an application that names no
     * report: the identity, for a release CONTROL (2500 for the table's row 2), then ERRORS, MONITORS, STATUS
     * and FEEDBACK, each under its own session operation, as ProbeCommissioning::startPersistence reads its
     * prerequisites. When the last read completes, service() requests the action at that time exactly as
     * requestEnable, requestModeSelect or requestRelease would on a named report, with no explicit enable
     * evidence (EnableGate::MEASURED, mode 1). Only this call starts it: nothing here runs on startup,
     * selection or recovery, and no read or request is repeated. A read failure or the library's refusal
     * ends the result FAILED with execution NOT_TRANSMITTED and that status; cancelNormal withdraws it.
     * @param kind ENABLE, MODE_SELECT or RELEASE. @param modeRaw MODE_SELECT only: 1, 3 or 6, judged by
     * the library. @param reads Budgets of the identity read, its widths included; the later reads use the
     * declared widths. @param options Copied budgets of the action, as its request requires; maximumAgeUs
     * also caps the reads' age. @param nowUs Supplied microseconds. @param deadlineUs Exclusive cutoff of
     * the reads and the action together.
     * @return Local status, unchanged on refusal: refused while a report is named (actionReportNamed), a
     * result is retained or the session is busy. Success retains an ACTIVE result and admits nothing yet. */
    MotorControlCAN::Status startAction(MotionKind kind, uint8_t modeRaw,
                                        const MotorControlCAN::LICHUAN_C::ReadOptions& reads,
                                        const MotorControlCAN::LICHUAN_C::ActionOptions& options, uint64_t nowUs,
                                        uint64_t deadlineUs) noexcept;
    /** @return True while setActionPrerequisites or setEnablePrerequisites names a report not yet consumed:
     * the console then uses the request of that kind, not startAction. */
    bool actionReportNamed() const noexcept { return actionState_ || enableState_; }
    /** @return True while startAction's reads run, before the action's native context exists. */
    bool preparing() const noexcept { return preparing_; }
    /** Dispatch explicit alarm clear, retaining an unresolved value-1 effect. Uses
     * AxisSession::requestClearAlarm's default method, AlarmClearMethod::CONTROLWORD_BIT7 (6040 0x0080,
     * then 0x0000); no console grammar selects OBJECT_2301.
     * @param nowUs Supplied microseconds. @param deadlineUs Exclusive future cutoff.
     * @return Native/local preparation status; no new work is sent on refusal. */
    MotorControlCAN::Status requestAlarmClear(uint64_t nowUs, uint64_t deadlineUs) noexcept;
    /** Apply the optional supervisor policy to this axis's explicitly named reviewed alarm report.
     * @param nowUs Owner time. @param deadlineUs Overall exclusive cutoff. @param maximumAgeUs Positive age ceiling.
     * @param incidentUs Earliest eligible acquisition time of the current fault incident.
     * @return The native clear admission status. Any refusal preserves the report and emits no command. */
    MotorControlCAN::Status requestPolicyAlarmClear(uint64_t nowUs, uint64_t deadlineUs, uint64_t maximumAgeUs,
                                                  uint64_t incidentUs) noexcept;
    /** @return True while the application has named a borrowed reviewed incident report. */
    bool clearReportNamed() const noexcept { return clearState_ != nullptr; }
    /** @return Operator-named incident acquisition, borrowed until its clear admission or replacement. */
    const MotorControlCAN::LICHUAN_C::ReadContext* namedAlarmReport() const noexcept { return clearState_; }
    /** Use one caller-owned reviewed incident report immediately, preserving any independently named report.
     * @param state Reviewed SDO blocks. @param nowUs Owner time. @param deadlineUs Overall exclusive cutoff.
     * @param maximumAgeUs Positive age ceiling. @param incidentUs Earliest eligible incident acquisition.
     * @return Native preparation result. No pointer to state is retained. */
    MotorControlCAN::Status requestPolicyAlarmClear(const MotorControlCAN::LICHUAN_C::ReadContext& state,
            uint64_t nowUs, uint64_t deadlineUs, uint64_t maximumAgeUs, uint64_t incidentUs) noexcept;
    /** Request a new guarded QUICK_STOP using current native evidence, through the ordinary stop path.
     * @param nowUs Owner time. @param deadlineUs Frozen absolute cutoff. @param previous Zero for a new
     * opt-in stop, otherwise the native identity of the immediately previous quick stop on this session.
     * @return Native admission. A new automatic stop never invents best-effort permission. */
    MotorControlCAN::Status requestPolicyQuickStop(uint64_t nowUs, uint64_t deadlineUs, uint32_t previous) noexcept;
    /** Dispatch device counter zero; any nonzero value is refused before calling the session.
     * @param zero Required native value zero. @param nowUs Supplied microseconds.
     * @param deadlineUs Exclusive future cutoff. @return Native/local preparation status. */
    MotorControlCAN::Status requestPositionClear(int64_t zero, uint64_t nowUs,
                                                 uint64_t deadlineUs) noexcept;
    /** Request an independent stop. QUICK_STOP requests engagement of the mapped board brake
     * before binding and deadline checks. A refusal can therefore change the brake output.
     * A native semantic refusal can withdraw active ordinary work, as AxisSession::requestStop
     * documents. The next service call records that work without starting automatic recovery.
     * An owned running HALT may escalate using its retained native evidence and original policy
     * after the borrowed prerequisite was consumed; neither deadline nor evidence age is renewed.
     * @param kind Explicit normal/fast selection. @param nowUs Supplied microseconds.
     * @param deadlineUs Optional absolute upper bound on both named stop cutoffs; zero uses the named policy.
     * An expired policy is refused even with board I/O attached. Without named or retained state
     * the board switch path uses the supplied deadline for its explicit fallback policy.
     * @return OK only for an accepted path. */
    MotorControlCAN::Status requestStop(MotorControlCAN::LICHUAN_C::StopKind kind,
                                        uint64_t nowUs, uint64_t deadlineUs = 0) noexcept;
    /** Withdraw the retained ordinary operation locally; in-flight services settle, no stop is sent.
     * A finite velocity is never withdrawn: its own stop at the due time is its only software bound,
     * and withdrawing it would remove that stop while the run may already turn. Use requestStop.
     * @param nowUs Supplied microseconds.
     * @return False unchanged for invalid time, inactive work, an active velocity or replaced native
     * identity.
     * A later service reports a replaced active context as INVALIDATED, without touching its replacement. */
    bool cancelNormal(uint64_t nowUs) noexcept;
    /** Snapshot evidence after app.service; does not service owner/session, transmit, retry or recover.
     * Follows this helper's home/counter operation's already completed owner configuration advance
     * into the borrowed target and matching selection. Also follows one in-place session step: when
     * the session, on the reservation an earlier service saw current(), has followed the owner to
     * exactly the next configuration epoch of the same logical axis, route and node generation, the
     * configuration and target take that binding and keep units, origins, soft limits and reference
     * generation; the position witness is withdrawn and ordinary prerequisites are forgotten. A
     * boot-up, a closed and reopened session, more than one step, another binding, preparation or a
     * non-terminal retained result is never followed. Retained results, records and an armed stop
     * keep their old provenance; records then show INVALIDATED.
     * @param nowUs Supplied microseconds, at least owner time.
     * @return False unchanged on backward time. Terminal command outcomes stay frozen while later fault reads can add advice. */
    bool service(uint64_t nowUs) noexcept;
    /** Exact motion-owned download guard. Call inside owner.beforeTransmit with the actual
     * per-node unhandled/maybe-fault decision. False must not fall through to a permissive guard.
     * Unrelated work returns false; dispatch guards by ownsDownload before calling this method.
     * @param sequence Actual reservation. @param transfer Exact borrowed pending download.
     * @param nowUs Owner processing time. @param driveFault Actual unhandled/maybe-fault fact.
     * @return False for unrelated, invalid-time or native-refused handover. */
    bool preflight(MotorControlCANOwner::SequenceId sequence,
                   const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t nowUs,
                   bool driveFault) noexcept;
    /** @param sequence Actual reservation. @param transfer Exact borrowed pending download.
     * @return Exact download belonging to this attachment's motion/action/stop context. */
    bool ownsDownload(MotorControlCANOwner::SequenceId sequence,
                      const MotorControlCAN::CANOPEN::SdoTransfer& transfer) const noexcept;
    /** @return Ordinary result retained through releaseNormal, whether active or terminal. */
    bool retained() const noexcept { return normal_.kind != MotionKind::NONE; }
    /** @return Stable ordinary projection; valid while retained(), updated by service until terminal. */
    const MotionResult& normalResult() const noexcept { return normal_; }
    /** @return Raw 6064 evidence of the retained ordinary result; meaningful only while normalResult().kind is
     * ENABLE. */
    const EnablePositionEvidence& enablePositions() const noexcept { return enablePositions_; }
    /** @param id Stable application helper identity. @return Retained original/replacement result,
     * or null for a foreign/released identity; no service or observation is performed. */
    const MotionResult* normalResult(uint32_t id) const noexcept;
    /** @param kind Stop selection. @return True when a requested stop of this kind is retained. */
    bool stopRetained(MotorControlCAN::LICHUAN_C::StopKind kind) const noexcept;
    /** @param kind Stop selection.
     * @return Retained stop or null for invalid/unretained kind; view ends on releaseStop. */
    const MotionStopResult* stopResult(MotorControlCAN::LICHUAN_C::StopKind kind) const noexcept;
    /** Release terminal ordinary history only; native contexts/fences remain untouched.
     * @return False unchanged without a retained terminal. */
    bool releaseNormal() noexcept;
    /** Release one named result; the original must be released before its replacement.
     * @param id Stable helper identity. @return False unchanged while active, foreign or out of order. */
    bool releaseNormal(uint32_t id) noexcept;
    /** Release one terminal stop; cannot release a superseded stop before its in-flight settlement.
     * @param kind Stop selection. @return False unchanged unless its terminal is retained. */
    bool releaseStop(MotorControlCAN::LICHUAN_C::StopKind kind) noexcept;
    /** @return Concrete native context for retained matching ordinary kind, otherwise null. */
    const MotorControlCAN::LICHUAN_C::MoveContext* nativeMove() const noexcept;
    /** @return Concrete native velocity while its ordinary result is retained, otherwise null. */
    const MotorControlCAN::LICHUAN_C::VelocityContext* nativeVelocity() const noexcept;
    /** @return Concrete native home while its ordinary result is retained, otherwise null. */
    const MotorControlCAN::LICHUAN_C::HomeContext* nativeHome() const noexcept;
    /** @return Concrete native enable/clear while its ordinary result is retained, otherwise null. */
    const MotorControlCAN::LICHUAN_C::ActionContext* nativeAction() const noexcept;

  private:
    uint64_t boardControlUs_ = 0;
    ApplicationIo* boardIo_ = nullptr;
    MotorControlCAN::Status checkBoardAction(MotionKind kind, uint64_t now) const noexcept;

    int32_t applicationMinimum_ = INT32_MIN, applicationMaximum_ = INT32_MAX;
    uint32_t applicationMaximumRpm_ = 0;
    MotorControlCAN::Status applicationRate(const MotorControlCAN::VelocityRequest&) const noexcept;
    MotorControlCAN::Status applicationPosition(const MotorControlCAN::PositionRequest&, uint64_t nowUs) const noexcept;
    ProbeApp& app_;
    MotorControlCANOwner::CanBusOwner& owner_;
    AxisSession& session_;
    EnableFaultHold localHold_;
    EnableFaultHold& hold_;
    MotorControlCAN::LICHUAN_C::ReadTarget& current_;
    MotorControlCAN::AxisConfig& axis_;
    MotorControlCAN::AxisReference& reference_;
    MotorControlCAN::InputWiring inputWiring_[7] = {};
    MotorControlCAN::Generation wiringBinding_ = 0;
    MotorControlCAN::LICHUAN_C::StopInputAssignment limitAssignment_;
    MotorControlCAN::LICHUAN_C::SoftLimitObservation limitObservation_;
    bool limitGuard_ = true;
    bool travelGuard_ = false;
    MotionResult normal_;
    EnablePositionEvidence enablePositions_;
    // startAction needs an empty ordinary slot. A replaced move retains that slot until both
    // results are released, so its original result and the private preparation identity never coexist.
    union {
        MotorControlCAN::LICHUAN_C::IdentityObservation ownIdentity_;
        MotionResult originalMove_;
    };
    bool originalMovePresent_ = false;
    MotionStopResult stops_[2];
    uint32_t nextId_ = 0;
    uint32_t coordinateOperation_ = 0;
    bool coordinateHome_ = false;
    // The reservation the session held when service last found current(); only that one may step in place.
    MotorControlCANOwner::SequenceId followedReservation_;
    uint64_t lastUs_ = 0;
    int8_t activeStop_ = -1;
    const MotorControlCAN::LICHUAN_C::ReadContext *moveState_ = nullptr, *velocityState_ = nullptr,
                                                  *homeState_ = nullptr, *enableState_ = nullptr,
                                                  *clearState_ = nullptr, *stopState_ = nullptr;
    const MotorControlCAN::LICHUAN_C::IdentityObservation *moveIdentity_ = nullptr,
                                                          *velocityIdentity_ = nullptr,
                                                          *homeIdentity_ = nullptr,
                                                          *enableIdentity_ = nullptr,
                                                          *actionIdentity_ = nullptr;
    const MotorControlCAN::LICHUAN_C::ReadContext* actionState_ = nullptr;
    MotorControlCAN::LICHUAN_C::ControlObservation actionLoop_;
    bool actionLoopPresent_ = false;
    MotorControlCAN::LICHUAN_C::ActionOptions actionOptions_;
    const MotorControlCAN::LICHUAN_C::DriverContext *stored_ = nullptr, *inputs_ = nullptr,
                                                    *driver_ = nullptr;
    MotorControlCAN::LICHUAN_C::MoveEvidence moveEvidence_;
    MotorControlCAN::LICHUAN_C::MoveReplacementEvidence moveReplacementEvidence_;
    MotorControlCAN::LICHUAN_C::MoveFeedbackRelation moveFeedback_;
    bool moveFeedbackPresent_ = false;
    MotorControlCAN::LICHUAN_C::MoveProfile moveProfile_;
    MotorControlCAN::LICHUAN_C::MoveOptions moveOptions_;
    MotorControlCAN::LICHUAN_C::VelocityEvidence velocityEvidence_;
    MotorControlCAN::LICHUAN_C::VelocityChangeEvidence velocityChangeEvidence_;
    MotorControlCAN::LICHUAN_C::VelocityProfile velocityProfile_;
    MotorControlCAN::LICHUAN_C::VelocityOptions velocityOptions_;
    MotorControlCAN::LICHUAN_C::HomeEvidence homeEvidence_;
    MotorControlCAN::LICHUAN_C::HomeOptions homeOptions_;
    MotorControlCAN::LICHUAN_C::EnableEvidence enableEvidence_;
    MotorControlCAN::LICHUAN_C::ActionOptions enableOptions_, clearOptions_;
    StopPolicy stopPolicy_;
    AxisRecords* records_ = nullptr;
    bool issuedAttended_ = false; // The latest admitted request's attended experiment, for its result.
    uint32_t issuedRecord_ = 0;   // The latest admitted request's bound record id, zero for none.
    /** startAction's reads, one context reused in turn: the identity, CONTROL, then the state it judges. */
    MotorControlCAN::LICHUAN_C::DriverContext ownRead_;
    MotorControlCAN::LICHUAN_C::ReadOptions plannedReads_;
    MotorControlCAN::LICHUAN_C::ActionOptions plannedOptions_;
    uint64_t plannedDeadlineUs_ = 0;
    MotionKind plannedKind_ = MotionKind::NONE;
    uint8_t plannedMode_ = 0;
    uint8_t prepareStep_ = 0;
    bool preparing_ = false;
    bool readPending_ = false;
    bool prepareWithdrawn_ = false;
    bool timeValid(uint64_t nowUs) const noexcept;
    bool recordCurrent(const RecordEntry& entry) const noexcept;
    MotorControlCAN::Status boundRecord(RecordSlot slot, const MotorControlCAN::LICHUAN_C::MeasuredRecord*& record,
                                        uint32_t& id) const noexcept;
    void markEvidence() noexcept;
    MotorControlCAN::Status store(const MotorControlCAN::LICHUAN_C::MeasuredRecord& record,
                                  RecordSlot& slot) noexcept;
    bool graph() const noexcept;
    MotorControlCAN::Status prerequisite() const noexcept;
    MotorControlCAN::Status admission(uint64_t nowUs, uint64_t deadlineUs, bool motion = false, bool noDeadline = false) const noexcept;
    MotorControlCAN::Status hostChange(uint64_t nowUs) const noexcept;
    MotorControlCAN::Status configureHostAxis(const MotorControlCAN::AxisConfig& candidate,
                                               uint64_t nowUs) noexcept;
    MotorControlCAN::Status limitPolicy(const MotorControlCAN::LICHUAN_C::ReadContext& state, uint64_t nowUs, uint64_t ageUs,
                     const MotorControlCAN::LICHUAN_C::MotionLimitOptions* supplied,
                     MotorControlCAN::LICHUAN_C::DriveInputFacts& inputs,
                     MotorControlCAN::LICHUAN_C::MotionLimitOptions& options) const noexcept;
    void followCoordinates() noexcept;
    void followSession() noexcept;
    void accept(MotionKind kind, uint32_t nativeOperation, uint64_t nowUs) noexcept;
    MotorControlCAN::Status issueAction(MotionKind kind, uint8_t modeRaw, uint64_t nowUs,
                                        uint64_t deadlineUs) noexcept;
    MotorControlCAN::Status startPreparationRead(uint64_t nowUs) noexcept;
    void servicePreparation(uint64_t nowUs) noexcept;
    void endPreparation(MotorControlCAN::ActionOutcome outcome, const MotorControlCAN::Status& status,
                        uint64_t nowUs) noexcept;
    void snapshotNormal() noexcept;
    void snapshotStops() noexcept;
};
} // namespace MotorControlCANExample
