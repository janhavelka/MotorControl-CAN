/** @file Position.h
 * @brief 86C position parameters and the finite absolute, relative and wrapped-angle lifecycle.
 * Functions perform bounded C++11 work without I/O, allocation, clock access, retries or replay.
 * SPDX-License-Identifier: MIT
 *
 * preparePositionParameters is pure arithmetic. Finite moves are GATED: no manual establishes the
 * acceptance and completion reports, so MoveEvidence carries the caller's reviewed measurement and a
 * closed gate refuses. A success with those reports unqualified cannot happen.
 * A relative move is gated twice: the manuals give the bit 6 trigger but not what the drive adds
 * the displacement to, so MoveEvidence::relativeBase must name the measured base; UNMEASURED refuses
 * with UNSUPPORTED. The bench records are drive reports only, with no shaft observed, all on one
 * firmware identity (docs/position_parameters.md): absolute moves 121 and 213 on node 2 and 413,
 * 705 and 706 on node 1; on node 1 the relative base measured ACTUAL (trial 409), and the relative
 * moves 411 (+100, 304 to 404) and 708 (+3000 at 120 rpm, -1000 to 2000) ended at their endpoints.
 * The completion report came while the position was still 0 or 1 pulse short of where it settled:
 * 706 reported -999, and the next read gave -1000. None of this qualifies a specimen or firmware,
 * and fake-owner tests are the rest of the evidence.
 *
 * Phase order (D-01): the caller's fresh state read proves mode 1, low bits 111 and released clear
 * after the actual latest acknowledged 000F under this reservation, which no move writes itself.
 * Then 607A, 6081, 6083, 6084 in that order (EN86/ZH86 p11-12; OP86 p9-10, whose running header names
 * CL57-C/OL57-C), then the bit 4 edge, 000F
 * to 001F for an absolute target or 000F to 005F for a relative one, held until the move is terminal
 * (DEC-8). Then fresh observation cycles collect a new acceptance and a new completion under the
 * caller's evidence. Only after an observed completion is 000F written, as its own visible step; its
 * result never erases that observation, and a failed or uncertain 000F is never retried. No 6060 or
 * 6061 write, enable, fault clear, counter zero, origin change or stop is emitted. Immediate update
 * (003F/007F) is refused. A relative move is never converted to an absolute one. Every yielded
 * download and observation needs the actual live reservation; contexts are written in place, never
 * copied onto the stack.
 */
#pragma once
#include <MotorControlCAN/profiles/lichuan_c/MotionLimits.h>
#include <MotorControlCAN/MoveOperation.h>
#include <MotorControlCAN/profiles/lichuan_c/Settings.h>

namespace MotorControlCAN {
namespace LICHUAN_C {
/** Function-specific Status::detail for pure parameter preparation. */
enum class PositionParameterError : int32_t {
    NONE,           ///< No parameter error.
    ARGUMENT,       ///< Invalid intent or supplied time outside its monotonic domain.
    MODEL,          ///< No explicit CL86_C or OL86_C documentary applicability.
    REPRESENTATION, ///< Integer native representation is required; binary32 is unsupported.
    RANGE,          ///< Requested/effective target, profile rpm or ramp time exceeds its range.
    OVERLAP,        ///< Mutable output overlaps a borrowed input.
    AXIS_ERROR_BASE = 1000 ///< Added to an underlying AxisError, preserving its Err and message.
};
/** Owned parameter intent, independent of settings readback or device admission.
 * EDS [607A]/[6081]/[6083]/[6084] provide the object widths, and EN86/ZH86 PDF p11
 * and OP86 p9 the documentary ranges; the EDS gives no limits. Neither zero speed/ramp nor zero displacement
 * establishes a useful trajectory, standstill or completion. Retain this value
 * without editing fields; later admission must independently check current
 * binding, configuration, reference, firmware and operation prerequisites.
 */
struct PreparedPositionParameters {
    SettingsModel model =
        SettingsModel::UNKNOWN; ///< Explicit documented model, not firmware qualification.
    PreparedTarget target; ///< Exact intent, endpoint, conversion error and any frozen reference.
    AxisConfig axis; ///< Complete original units, origins, limits, binding and confidence epochs.
    DriverSettings settings; ///< Owned requested 6081 rpm and 6083/6084 ramp times in milliseconds.
    int32_t targetNative =
        0; ///< 607A candidate: absolute coordinate or relative displacement in pulses.
    uint64_t preparedUs = 0; ///< Supplied preparation time; zero is valid, not an observation time.
};
/** Prepare an immutable native parameter candidate atomically.
 * Target position 607A is I32 with inclusive -1000000..1000000 command pulses;
 * 6081 is U32 with 0..3000 rpm, and 6083/6084 are U32 with 0..2000 ms.
 * Requested AND quantized encoded targets must fit the documentary range.
 * Exact arithmetic checks the requested value exactly. Explicit approximate
 * arithmetic uses the existing upward total error bound around the effective
 * integer, rejecting conservatively when that interval crosses either bound.
 * Relative range checks apply to displacement; preparePosition separately
 * checks requested/effective absolute endpoints against the supplied axis limits.
 * All three relative bases describe host arithmetic only when the supplied axis
 * policy and matching witness allow them; no drive FIFO or wire basis is inferred.
 * Wrapped MOTOR/LOAD angles use preparePosition's explicit path/tie/origin/basis policy and keep
 * the exact multi-turn endpoint. This arithmetic does not authorize a move or infer a live scale.
 * Absolute targets without a witness retain unknown displacement. Zero is valid
 * parameter arithmetic and never yields a completed-move result.
 *
 * @param[out] output Owned snapshot, unchanged on every failure; must not overlap
 * request, axis, reference or settings, including their nested subobjects.
 * @param[in] model Explicit CL86_C or OL86_C selection; other values reject.
 * @param[in] request Unwrapped position intent, with the existing explicit
 * approximation policy for nonzero radians; no implicit approximation is added.
 * @param[in] axis Complete caller-owned host coordinate configuration.
 * @param[in] reference Optional witness, required by preparePosition policies.
 * A supplied witness is always checked. Its observation time, age cap, basis and
 * provenance are preserved; a local copy uses nowUs as the validation time.
 * A cached reference.nowUs later than nowUs rejects as a backward clock.
 * @param[in] settings Explicit native profile values; invalid defaults reject.
 * @param[in] nowUs Actual current nonwrapping monotonic microseconds in the same
 * domain as reference, inclusive 0..INT64_MAX. No timestamp is sampled or renewed.
 * @return OK proves parameter arithmetic only. Local errors use
 * PositionParameterError. Axis failures retain their Err/message and add
 * AXIS_ERROR_BASE to detail. Inputs are borrowed for this call only; the result
 * owns its data. Callers serialize mutation of shared inputs/output. No service
 * route, deadline, reservation, mode, acceptance or completion is established.
 */
Status preparePositionParameters(PreparedPositionParameters& output, SettingsModel model,
                                 const PositionRequest& request, const AxisConfig& axis,
                                 const AxisReference* reference, const DriverSettings& settings,
                                 uint64_t nowUs) noexcept;

// The boxes of the acceleration form; prepareAccelerationRamp documents them.
/** Lowest effective move speed, motor rpm: the slowest measured move start. */
constexpr uint32_t MOVE_RAMP_LAW_MINIMUM_RPM = 2;
/** Highest effective move speed, motor rpm; faster moves keep native milliseconds. Three reverse
 * runs at 600 rpm (1000 ms) lie outside the box. */
constexpr uint32_t MOVE_RAMP_LAW_MAXIMUM_RPM = 300;
/** Shortest rounded 6083 of a move, ms: the shortest measured one. */
constexpr uint32_t MOVE_RAMP_LAW_MINIMUM_MS = 100;
/** Longest rounded 6083 of a move, ms. Above 1000 ms there is one measured run (trial 52020). */
constexpr uint32_t MOVE_RAMP_LAW_MAXIMUM_MS = 1000;
/** Lowest effective rate magnitude of a velocity run, motor rpm: the slowest measured start. */
constexpr uint32_t VELOCITY_RAMP_LAW_MINIMUM_RPM = 6;
/** Highest effective rate magnitude of a velocity run, motor rpm. 4500 rpm completed once (node 2,
 * 2000 ms), and 4000 rpm faulted FF05 with 200 ms ramps (2026-11-13). */
constexpr uint32_t VELOCITY_RAMP_LAW_MAXIMUM_RPM = 3000;
/** Shortest rounded velocity ramp, ms: the shortest measured one. */
constexpr uint32_t VELOCITY_RAMP_LAW_MINIMUM_MS = 200;
/** Longest rounded velocity ramp, ms: the longest measured one, also the documented 6083/6084
 * maximum (EN86/ZH86 p11, p13). */
constexpr uint32_t VELOCITY_RAMP_LAW_MAXIMUM_MS = 2000;
/** Result of prepareAccelerationRamp: the native time with its exact evidence, and the record the
 * profile it fills carries so that the preparation can check it (RampSource). */
struct PreparedAccelerationRamp {
    PreparedRampTime time; ///< The native time, effectiveMs, and its exact evidence.
    /** Copy into MoveProfile::rampSource (MOVE_START) or VelocityProfile::rampSource (VELOCITY_START)
     * with time.effectiveMs in the ramp(s) it fills: acceleration true, the use, and time's binding,
     * speedNative and effectiveMs again. */
    RampSource source;
};
/** Function-specific Status::detail of prepareAccelerationRamp. */
enum class RampError : int32_t {
    NONE,        ///< No error.
    ARGUMENT,    ///< RampUse outside its values. ILLEGAL_VALUE.
    UNMEASURED,  ///< The use has no measured ramp law. UNSUPPORTED.
    RATE_BASIS,  ///< The speed is not prepared as integer motor rpm. INVALID_CONFIG.
    OUTSIDE_LAW, ///< The effective speed is outside the use's measured rpm range. UNSUPPORTED.
    /** Added to the AxisError detail of prepareVelocityTarget or prepareRampTime, keeping its Err. */
    AXIS_ERROR_BASE = 5000
};
/** Convert an exact acceleration magnitude into the native 6083 (and for a velocity run 6084) time of a
 * start from rest, where the measured CL86-C law makes the ramp time the time from rest to the
 * effective commanded speed: T [ms] = rpm x 1000 / (60 x a [motor turns/s^2]) (prepareRampTime), with
 * the speed and rounded time inside the use's box (MOVE_RAMP_LAW_*, VELOCITY_RAMP_LAW_*). Each box
 * lies inside the bounding box of the measured points (docs/bench/20261127-p60-ramp-analysis): a move
 * 2 to 300 rpm with 6083 100 to 1000 ms, a velocity run 6 to 3000 rpm with 200 to 2000 ms; native
 * milliseconds outside a box stay available. Not every corner inside a box was measured: velocity
 * runs at 6 to 10 rpm only with 200 ms ramps, at 60 to 300 rpm only with 1000 ms and above 1000 rpm
 * almost only with 2000 ms. A move too short to reach its speed ran as a triangle at the same
 * acceleration, its peak below the commanded speed (2026-12-15, one CL86-C, two moves: 1000 counts at
 * 120 rpm with 6083/6084 1000 ms, 500 counts at 60 rpm with 2000/500 ms; 6064 polls within 1.5
 * counts RMS of the law). Two moves do not cover the box, so such a move's effectiveAcceleration is
 * still reported, not further checked.
 * The speed is prepared here with prepareVelocityTarget from the same request and axis the move or run
 * uses, so the time belongs to the whole rpm actually written. This only computes: the caller writes
 * output.time.effectiveMs into the native profile with output.source in its rampSource, and
 * prepareMoveAbsolute, prepareMoveRelative, prepareMoveAngle or prepareVelocity then check that source
 * against the request and apply every native and identity rule (prompt 57 policy) and any bound record
 * (checkRecordMove, checkRecordVelocity) to it, so a unit request never widens a limit. The reported
 * 0.992 count rate and the ramp lasting about 0.3 to 1 % longer than the time written are
 * observations, not compensated.
 * @param[out] output Ramp-time evidence and its profile record; time.effectiveMs is the native
 * value. Unchanged on failure.
 * @param[in] use The ramp to set; only MOVE_START and VELOCITY_START convert.
 * @param[in] acceleration Positive magnitude with its rounding and allowance (prepareRampTime).
 * @param[in] speed The move's MoveRequest::speed or the run's FiniteVelocityRequest::velocity.
 * @param[in] axis The axis the move or run is prepared with.
 * @return Ok with output written. Refusals in this order: ARGUMENT, UNMEASURED (before anything is
 * computed), the speed's own preparation (AXIS_ERROR_BASE added), RATE_BASIS, OUTSIDE_LAW, then
 * prepareRampTime's (AXIS_ERROR_BASE added: LIMIT for a time outside the measured range, an EXACT
 * fraction, the acceleration allowance, radians, a stale request).
 * @note Pure and bounded: no I/O, clock or allocation; inputs are borrowed for the call only. */
Status prepareAccelerationRamp(PreparedAccelerationRamp& output, RampUse use,
                               const AccelerationRequest& acceleration, const VelocityRequest& speed,
                               const AxisConfig& axis) noexcept;

/** Services one absolute or relative move schedules at least: up to four parameter downloads, the
 * trigger, one seven-field observation cycle and the rearm. A finite deadline must cover
 * this many serviceBudgetUs intervals. Further cycles are not counted, so it guarantees no completion. */
constexpr uint64_t MOVE_SERVICE_STEPS = 13;
/** Fields of one move observation cycle: MONITORS 2100..2102, STATUS 6041 and 6061, FEEDBACK 6064
 * and 606C, read in that order, sequentially and not as an atomic snapshot. */
constexpr unsigned MOVE_OBSERVATION_FIELDS = 7;
/** Whether a move may run at all. The capability gate, not a readiness claim. */
enum class MoveGate : uint8_t {
    CLOSED,  ///< Default: both move preparations return UNSUPPORTED with nothing changed.
    /** The caller's reviewed measurement of acceptance and completion on this exact firmware, from the
     * packet 19 trial. The library cannot check the measurement, only bind and apply it. */
    MEASURED
};
/** Which raw word of an observation cycle a move signal is read from. */
enum class MoveSignalSource : uint8_t {
    NONE,       ///< Default: no signal. Refused.
    STATUSWORD, ///< 6041 of the STATUS block. No layout is selected or implied by this.
    MONITOR     ///< 2100 of the MONITORS block.
};
/** One measured report: present when `(word & mask) == value`. No default mask exists: EN86 bit 12,
 * bit 15 and 2100 bit 0 are documentary candidates. The bench records measured bit 12 as acceptance
 * and 2100 bit 0 as completion after 001F on both specimens and after 005F on node 1, from drive
 * reports only; a caller names its own record. */
struct MoveSignal {
    MoveSignalSource source = MoveSignalSource::NONE; ///< Word the report is read from.
    uint16_t mask = 0;  ///< Nonzero bits examined.
    uint16_t value = 0; ///< Bits within mask that mean present.
};
/** What makes a completion report new for this trigger, as the caller's measurement established. */
enum class CompletionRule : uint8_t {
    NONE, ///< Default: refused.
    /** Completion counts only in a cycle after an earlier post-trigger cycle reported it absent, with
     * acceptance reported in that cycle or before. A move shorter than one cycle then never completes,
     * and ends at its deadline with completion NOT_OBSERVED. */
    AFTER_ABSENCE,
    /** Completion counts in any cycle after the cycle that first reported acceptance. Only valid if the
     * measurement showed that acceptance withdraws an earlier completion report. */
    AFTER_ACCEPTANCE
};
/** Raw identity values the measurement was made on, compared with a current identity read under the
 * prompt 57 identity policy: the product fields (1000, 1018:01, 1018:02, 2000) must match, a firmware
 * field (1009, 100A, 1018:03, 2001) that differs sets MoveContext::identity.firmwareUnqualified. */
struct MoveFirmware {
    uint32_t deviceType = 0;      ///< 1000 raw.
    uint16_t hardwareVersion = 0; ///< 1009 raw value.
    uint16_t softwareVersion = 0; ///< 100A raw value.
    uint32_t vendorId = 0;        ///< 1018:01 raw.
    uint32_t productCode = 0;     ///< 1018:02 raw.
    uint32_t revision = 0;        ///< 1018:03 raw.
    uint16_t modelCode = 0;       ///< 2000 raw.
    uint16_t firmwareCode = 0;    ///< 2001 raw.
};
/** What the drive adds a relative displacement to on the 000F to 005F edge, as the caller's
 * measurement established on this exact firmware. EN86/ZH86 p12 and OP86 p10 give the 15 to 95
 * trigger and bit 6 as relative positioning, but no base. A queued base is absent: this lifecycle
 * admits a move only from an idle drive and never puts an edge into a running curve. Bit 5 = 0 is
 * documented as updating the parameters after the current curve completes (EN86/ZH86 p12), with no
 * capacity, acknowledgement or base.
 */
enum class RelativeBase : uint8_t {
    UNMEASURED, ///< Default: every relative request returns UNSUPPORTED with RELATIVE_BASIS.
    /** Measured: the drive adds the displacement to its actual position at the edge. Admits a
     * relative request whose basis and witness are ACTUAL. */
    ACTUAL,
    /** Measured: the drive adds the displacement to its last commanded position, which may differ
     * from its actual one. Admits a relative request whose basis and witness are COMMANDED. */
    COMMANDED
};
/** The caller's explicit move capability evidence. Defaults refuse. It is copied and frozen as the
 * move's dialect: a later change of evidence does not reach a running move.
 */
struct MoveEvidence {
    MoveGate gate = MoveGate::CLOSED; ///< Must be MEASURED.
    uint32_t record = 0; ///< Nonzero identity of the reviewed measurement record; the dialect epoch.
    SettingsModel model = SettingsModel::UNKNOWN; ///< Model measured; must equal the reservation's.
    /** Identity measured: its product fields must equal the current identity read; its firmware fields
     * may differ, which flags the move as firmware unqualified. */
    MoveFirmware firmware;
    /** Report that this trigger was taken. It must be absent in the admission read, so an earlier
     * acceptance cannot pass for this one. */
    MoveSignal acceptance;
    MoveSignal completion; ///< Report that the controller considers the move complete.
    CompletionRule rule = CompletionRule::NONE; ///< What makes a completion report new.
    /** Relative moves only: the drive's own base, measured in the same record. Ignored by
     * prepareMoveAbsolute. The acceptance and completion signals apply to the 005F trigger only if
     * the record measured them on it. */
    RelativeBase relativeBase = RelativeBase::UNMEASURED;
};
/** How the move treats 6081, 6083 and 6084. 607A is always written. */
enum class MoveSetup : uint8_t {
    WRITE_ALL,   ///< Default: write all four parameters.
    /** Skip each of 6081, 6083, 6084 that a supplied fresh, complete, unretired MOTION_PARAMETERS read
     * under this reservation shows already equal. Contradicted or retired reads are refused. */
    REUSE_STORED
};
/** Native 86C profile choices for one move. Defaults refuse. */
struct MoveProfile {
    uint32_t rampUpTimeMs = UINT32_MAX;   ///< 6083 acceleration time, 1..2000 ms; zero refused (Q11).
    uint32_t rampDownTimeMs = UINT32_MAX; ///< 6084 deceleration time, 1..2000 ms; zero refused (Q11).
    MoveSetup setup = MoveSetup::WRITE_ALL; ///< Parameter write policy.
    /** Bit 5 immediate update (003F, or 007F for a relative target). A new edge during a curve is
     * unqualified, so true is UNSUPPORTED for both moves. */
    bool immediateUpdate = false;
    /** Native milliseconds by default. A MOVE_START acceleration-form 6083 carries its
     * PreparedAccelerationRamp::source here, with rampUpTimeMs its time.effectiveMs; the move
     * preparations check it (MoveError::RAMP_SOURCE), and a replacement of such a move is refused
     * (MoveError::RAMP_CHANGE). rampDownTimeMs stays native. */
    RampSource rampSource;
};
/** Estimate an application cutoff from quantized travel at constant speed plus both ramp times.
 * The two ramps are assumed to span rest to the requested speed. This is host policy under Q11.
 * @param[in] position Prepared integer command coordinate or quantized relative displacement.
 * @param[in] speed Prepared positive native motor rpm. @param[in] axis Matching command scale.
 * @param[in] actual Absolute moves require an actual position from a complete, same-basis 6064 report.
 * Relative moves use their prepared displacement and ignore this witness.
 * @param[in] profile Both declared ramp times in ms. @param[in] factorPercent Positive percentage
 * applied to travel plus both ramps, rounded upwards to whole microseconds.
 * @param[in] marginUs Additional application margin after scaling.
 * @param[in] nowUs Current monotonic time through INT64_MAX.
 * @param[out] deadlineUs Exclusive estimated cutoff, unchanged on failure.
 * @return Diagnostic naming unavailable inputs or arithmetic range. Explicit deadlines bypass estimation.
 */
Status estimateMoveDeadline(const PreparedTarget& position, const PreparedVelocityTarget& speed,
                            const AxisConfig& axis, const AxisReference* actual, const MoveProfile& profile,
                            uint32_t factorPercent, uint64_t marginUs, uint64_t nowUs,
                            uint64_t& deadlineUs) noexcept;
/** Caller policy, not manufacturer timing. Defaults refuse. */
struct MoveOptions {
    bool noDeadline = false; ///< True explicitly removes the overall cutoff and requires deadlineUs = 0.
    ReadOptions service; ///< Finite per-attempt SDO timeout; both widths DECLARED.
    uint64_t observationIntervalUs = 0; ///< Nonzero delay from one finished cycle to the next.
    /** Inclusive earliest-field age cap; zero disables expiry. */
    uint64_t maximumAgeUs = 0;
    /** Required call-only input and drive limit policy. BOUND requires the move's own axis to
     * carry the qualified reference generation and both native bounds. */
    const MotionLimitOptions* limits = nullptr;
};
/** One explicit in-motion experiment or independently measured capability. */
enum class MoveChangeGate : uint8_t {
    CLOSED, ///< No change may be prepared; the default.
    MEASURED, ///< Supplied firmware-scoped field, edge, stop and completion qualifications are required.
    ATTENDED_EXPERIMENT ///< Explicit finite observation scope; no qualification or completion claim.
};
/** Project limits for an unqualified replacement experiment; never manufacturer guarantees. */
constexpr uint32_t MOVE_CHANGE_EXPERIMENT_MAXIMUM_RPM = 60;
/** Largest new endpoint extension beyond the original, in command increments; project policy. */
constexpr uint32_t MOVE_CHANGE_EXPERIMENT_MAXIMUM_EXTENSION = 10000;
/** Maximum original operation duration for an experimental replacement, in microseconds. */
constexpr uint64_t MOVE_CHANGE_EXPERIMENT_MAXIMUM_DURATION_US = 20000000;
/** The exact experiment/operation selected; no implicit edge accompanies BARE. */
enum class MoveReplacementMode : uint8_t {
    BARE,         ///< Only the selected parameter writes, then observations; experiment only.
    FALLING_EDGE, ///< Only 000F, then observations; experiment only.
    IMMEDIATE,    ///< Selected parameters, 000F, a fresh cycle with acceptance absent, then 003F.
    BUFFERED      ///< Selected parameters, 000F, a fresh cycle with acceptance absent, then 001F.
};
/** Selected firmware evidence, independent for every field and edge. A caller retains the source
 * record. ATTENDED_EXPERIMENT requires every qualification false and never claims completion. */
struct MoveReplacementEvidence {
    MoveChangeGate gate = MoveChangeGate::CLOSED; ///< Closed by default.
    uint32_t record = 0; ///< Nonzero retained measurement or attended experiment identity.
    SettingsModel model = SettingsModel::UNKNOWN; ///< Must match the original move.
    /** Identity measured: its product fields must equal the original's identity read; firmware fields
     * that differ flag the replacement's identity as firmware unqualified. */
    MoveFirmware firmware;
    uint8_t parameterMask = 0; ///< Qualified bare staging: bits 0..3 are 607A/6081/6083/6084.
    bool fallingEdgeQualified = false; ///< 000F during a curve was independently established.
    bool immediateQualified = false;   ///< 003F edge and fresh acceptance attribution established.
    bool bufferedQualified = false;    ///< 001F edge and one outstanding target established.
    /** Original signal rule established for this mode, including that completion of the old curve
     * cannot qualify the replacement. Required independently for buffered operation. */
    bool completionQualified = false;
    bool stopQualified =
        false; ///< Existing stop behavior established after this edge and ramp change.
};
/** Independently measured command-coordinate relation, deliberately limited to equal increments.
 * command = signed 6064 + commandMinusFeedback. No default asserts that relation. */
struct MoveFeedbackRelation {
    uint32_t record = 0;              ///< Nonzero independently retained measurement record.
    Binding binding;                  ///< Exact logical/configuration identity of that measurement.
    Generation nodeGeneration = 0; ///< Exact drive boot/route epoch; zero is never current.
    Generation referenceGeneration = 0; ///< Exact host origin/reference epoch of the measurement.
    bool sameIncrement = false;       ///< Measurement established equal signed increments.
    int64_t commandMinusFeedback = 0; ///< Measured origin offset, in command increments.
};
/** Bounded explicit replacement intent. Unselected fields must exactly retain their original values.
 * A changed target is unwrapped absolute and extends the original endpoint in its current direction.
 * Relative, wrapped, shortened/reversing targets and zero speed/ramps remain refused. */
struct MoveReplacementRequest {
    MoveRequest request; ///< Exact absolute target and positive speed.
    /** Positive native ramp times; WRITE_ALL, immediateUpdate=false and no acceleration-form
     * rampSource (MoveError::RAMP_SOURCE). */
    MoveProfile profile;
    MoveReplacementMode mode = MoveReplacementMode::BARE; ///< Explicit wire behavior.
    uint8_t fields =
        0; ///< Writes selected: 1=607A, 2=6081, 4=6083, 8=6084; zero for FALLING_EDGE only.
};
/** Immutable qualification derived from an original's acknowledged WRITE_ALL history. Its timestamps
 * never renew. It establishes stored values, not physical application or a safe change capability. */
struct StoredPositionQualification {
    AxisReservation reservation;      ///< Original continuously held reservation.
    uint32_t originalOperationId = 0; ///< Original retained context identity.
    uint32_t values[4] = {}; ///< Original raw 607A/6081/6083/6084, each independently acknowledged.
    uint32_t steps[4] = {};  ///< Source terminal step per field, not wire transaction identifiers.
    uint64_t completedUs[4] = {};    ///< Actual source acknowledgement times per field.
    uint64_t triggerCompletedUs = 0; ///< Original acknowledged trigger boundary.
    uint8_t acknowledgedMask = 0;    ///< Must be all four; no readback-only promotion.
};
/** Concrete phase of an active move. */
enum class MovePhase : uint8_t {
    PARAMETERS, ///< Current parameter download pending; never replayed.
    TRIGGER,    ///< 6040=001F, or 005F for a relative move, pending; never replayed.
    WAITING,    ///< Next observation cycle due at eligibleUs; beginMoveObservation prepares it.
    OBSERVING,  ///< The borrowed observation read's cycle is in progress.
    REARM,      ///< Completion observed; 6040=000F pending as its own step.
    CLEAR_EDGE  ///< Explicit replacement 000F; never enable and never a claimed stop.
};
/** One observation the move kept, raw. Not an interpretation, standstill or position claim. */
struct MoveSample {
    ReadSource source = ReadSource::SDO; ///< Acquisition source of this complete decision.
    bool acceptedCorrelation = false; ///< Contains service evidence from an accepted-risk route.
    bool present = false;    ///< This record holds an observation.
    uint32_t cycle = 0;      ///< Post-trigger cycle, from 1; 0 is the admission read.
    uint16_t statusword = 0; ///< 6041 raw.
    uint16_t monitor = 0;    ///< 2100 raw.
    uint16_t logicalInputs = 0; ///< Effective 2101 word from the same observation cycle.
    uint8_t modeRaw = 0;     ///< 6061 raw.
    bool feedback = false;   ///< position and velocity were read; false for the admission read.
    int32_t position = 0;    ///< 6064 signed raw, no scale or command-coordinate relation.
    int32_t velocity = 0;    ///< 606C signed raw, no unit.
    uint64_t earliestUs = 0; ///< Earliest bound of the fields kept here.
    uint64_t latestUs = 0;   ///< Latest bound of the fields kept here.
};
/** Caller-owned concrete absolute or relative move. The terminal context is the result. Serialize
 * access and do not edit fields. Histories survive failure. Inputs are borrowed during calls only;
 * the context owns everything it keeps, and it never holds a ReadContext: observations run in a
 * borrowed one.
 *
 * A relative move keeps two different bases apart. The host arithmetic reference is
 * parameters.target.retainedReference, the witness snapshot the endpoint was computed from. The
 * drive's native base is evidence.relativeBase, the caller's measurement of what the drive adds the
 * displacement to. They name the same basis, or preparation refused. parameters.target.endpointNative
 * is the host's expected endpoint; whether the drive reaches it depends on its base equalling the
 * witness at the edge, which the idle, stationary, fresh witness supports and nothing here observes.
 * A completion report never establishes that endpoint.
 */
struct MoveContext {
    uint64_t decisionCapturesUs[6] = {}; ///< Last used acquisition bound per DecisionField for duplicate rejection.
    MotionInputAdmission inputAdmission; ///< Frozen input masks and drive soft-limit state.
    bool inputMonitoring = false; ///< True when preparation consumed the checked policy.
    bool needsStop = false; ///< A reported limit/short stop requires a separately checked stop.
    AxisReservation reservation; ///< Frozen route, model, epochs and continuous exclusion.
    MoveEvidence evidence;       ///< Frozen capability evidence: the dialect, and the native base.
    /** Frozen identity comparison of the admission: outcome CONFIRMED, the expected record tuple, the
     * observed identity, and firmwareUnqualified when the move runs on a firmware its record was not
     * made on. A replacement holds its own record compared with the original's observed identity, and
     * keeps the original's firmwareUnqualified: it continues that motion. */
    IdentityCheck identity;
    MoveProfile profile;         ///< Frozen native profile choices.
    MoveOptions options;         ///< Frozen caller budgets.
    /** Frozen requested and effective 607A value, quantization error, units and frame, scale, origin,
     * limits, binding, configuration and reference epochs, the exact witness snapshot, and the
     * 6081/6083/6084 values written. target.requested.relative selects the trigger word. For a
     * relative move targetNative is the displacement and target.endpointNative the host endpoint. */
    PreparedPositionParameters parameters;
    /** Frozen speed: requested rate, quantized once in rpm (MOTOR_TURNS per MINUTE), with its error.
     * Its effectiveNative is parameters.settings.positionSpeedRpm. */
    PreparedVelocityTarget speed;
    MoveDisplacement displacement = MoveDisplacement::UNKNOWN; ///< Whether a witness fixed it.
    /** KNOWN only: endpoint minus witness, never zero. For a relative move, the quantized
     * displacement written to 607A. */
    int64_t displacementNative = 0;
    ActionState state = ActionState::EMPTY;    ///< Overall phase, distinct from drive state.
    /** MOTION_LIKE once an absolute, relative, angle or replacement preparation succeeds. A trigger
     * that may have left without a confirmed result is never offered again by nextMove. */
    RetryClass retryClass = RetryClass::NOT_REPEATABLE;
    MovePhase phase = MovePhase::PARAMETERS;   ///< Current concrete work.
    ActionOutcome outcome = ActionOutcome::NONE; ///< Immutable first terminal cause.
    MoveInterruption interruption = MoveInterruption::NONE; ///< Local reason, when one ended it.
    /** Reason recorded while work was in flight. Nothing new is yielded, and the next consumed
     * terminal ends the move with it, kept as evidence. */
    MoveInterruption withdrawal = MoveInterruption::NONE;
    /** Parameter downloads together: ACKNOWLEDGED once every planned one was, UNKNOWN for a partial
     * setup in which some may have reached the drive; setupHistory says which. */
    ActionExecution setup = ActionExecution::NOT_TRANSMITTED;
    ActionExecution execution = ActionExecution::NOT_TRANSMITTED; ///< The 001F or 005F trigger only.
    /** Controller report under the frozen evidence only, never independent motion or standstill. Once
     * OBSERVED it stays, whatever the rearm does. */
    ActionCompletion completion = ActionCompletion::NOT_OBSERVED;
    ActionExecution rearm = ActionExecution::NOT_TRANSMITTED; ///< The 000F after completion only.
    Status status;            ///< Local or native operation status, separate from health.
    uint32_t operation = 0;   ///< Nonzero live operation identity, kept for every result.
    uint32_t step = 1;        ///< Nonwrapping identity across every download and observation upload.
    uint32_t observations = 0; ///< Complete post-trigger cycles.
    uint64_t pulseAdmissionUs = 0; ///< When this continuous move's 2201 was checked fresh; a replacement keeps it.
    uint64_t startedUs = 0;   ///< Caller preparation time, zero valid.
    uint64_t servicedUs = 0;  ///< Last local mutation time.
    uint64_t deadlineUs = 0;  ///< Immutable exclusive cutoff, zero when options.noDeadline.
    uint64_t eligibleUs = 0;  ///< Earliest time for the current work.
    uint64_t stepStartedUs = 0;        ///< Earliest admission for the current service.
    uint64_t observationStartedUs = 0; ///< Preparation time of the borrowed read now in use.
    uint8_t setupMask = 0;         ///< Downloads planned: bit 0 607A, 1 6081, 2 6083, 3 6084.
    uint8_t setupCursor = 0;       ///< Current parameter bit.
    uint8_t setupEvidenceMask = 0; ///< setupHistory slots holding a terminal.
    bool transmissionNoted = false; ///< Current download crossed the possible-TX boundary.
    bool effectsPossible = false;   ///< At least one download may have reached the drive.
    /** Unconfirmed download effects, unqualified read effects, or a possibly sent trigger without an
     * observed completion. */
    bool uncertain = false;
    bool readUncertain = false; ///< An observation upload left an unqualified read effect; never refined.
    CANOPEN::SdoCompletion control; ///< Predecessor: the acknowledged 000F the move followed.
    CANOPEN::SdoCompletion setupHistory[4]; ///< Each parameter terminal by bit, including failure.
    CANOPEN::SdoCompletion trigger;      ///< 001F or 005F terminal, when triggerPresent.
    bool triggerPresent = false;         ///< Makes trigger meaningful.
    CANOPEN::SdoCompletion rearmEvidence; ///< 000F terminal, when rearmPresent.
    bool rearmPresent = false;           ///< Makes rearmEvidence meaningful.
    CANOPEN::SdoCompletion observationEvidence; ///< Latest observation upload terminal.
    bool observationEvidencePresent = false;    ///< Makes observationEvidence meaningful.
    MoveSample admission;  ///< Prerequisite read before any write.
    MoveSample latest;     ///< Latest complete cycle.
    MoveSample acceptance; ///< First cycle reporting acceptance.
    MoveSample absence;    ///< First post-trigger cycle reporting completion absent.
    MoveSample completed;  ///< Cycle whose completion report qualified.
    MoveRelation relation; ///< Original/replacement association; ordinary moves leave it empty.
    MoveReplacementEvidence replacementEvidence; ///< Independent field/edge capability record.
    MoveReplacementMode replacementMode =
        MoveReplacementMode::BARE;         ///< Meaningful only with relation.
    MoveFeedbackRelation feedbackRelation; ///< Explicit mapping consumed only by a changed target.
    int32_t originalTargetNative = 0;      ///< Before-change endpoint for the same-direction check.
    bool targetChanged = false;            ///< A different 607A consumes feedbackRelation.
    bool awaitingClearObservation = false; ///< Fresh absent acceptance required before a new edge.
    CANOPEN::SdoCompletion
        clearEvidence;         ///< Actual mid-curve 000F terminal, distinct from final rearm.
    bool clearPresent = false; ///< clearEvidence is meaningful.
    MoveSample cleared;        ///< Fresh cycle with acceptance absent after clearEvidence.
};
/** Derive a stored witness from an active original with four confirmed setup terminals and trigger.
 * @param[out] output Unchanged on refusal. @param[in] original Retained original, borrowed only.
 * @param[in] nowUs Nondecreasing processing microseconds. @return Local status; no I/O or qualification. */
Status prepareStoredPositionQualification(StoredPositionQualification& output,
                                          const MoveContext& original, uint64_t nowUs) noexcept;
/** Validate a replacement without changing any context or performing owner work.
 * Check the new effective rpm against the unchanged 2201 upload that was fresh for the original
 * continuous move. Changing that acquisition, reservation or epoch invalidates the replacement.
 * @param[in] output Destination used only for overlap checks. @param[in] original Active retained original.
 * @param[in] stored Independently derived original setup witness. @param[in] live Continuous owner reservation.
 * @param[in] current Actual current route/epochs. @param[in] evidence Explicit per-field/edge capability.
 * @param[in] request Exact replacement intent. @param[in] axis Actual current conversion configuration.
 * @param[in] feedback Explicit measured mapping required only for a different target, null otherwise.
 * @param[in] operation Distinct increasing identity. @param[in] nowUs Processing microseconds.
 * @return Atomic local validation. Original deadline/options are inherited, never extended. An
 * original whose 6083 came from the acceleration form is refused with RAMP_CHANGE before any work
 * (the measured change law takes the whole ramp time, which would silently change the acceleration),
 * and a request profile with an acceleration-form rampSource with RAMP_SOURCE. */
Status validateMoveReplacement(const MoveContext& output, const MoveContext& original,
                               const StoredPositionQualification& stored,
                               const AxisReservation& live, const ReadTarget& current,
                               const MoveReplacementEvidence& evidence,
                               const MoveReplacementRequest& request, const AxisConfig& axis,
                               const MoveFeedbackRelation* feedback, uint32_t operation,
                               uint64_t nowUs) noexcept;
/** Prepare one replacement in caller-owned storage. Same inputs/refusals as validateMoveReplacement.
 * The owner must first retain both results, settle old admitted work, withdraw the old observer with
 * REPLACED, then use beginOperation on the same reservation and original deadline. A stop request
 * cancels that handoff even if the stop itself is refused. No service is admitted by this function.
 * Experiments retain raw observations, never OBSERVED completion or an automatic final rearm.
 * @param[out] output Replaced only on success; disjoint from all inputs. @param[in] original As validation.
 * @param[in] stored As validation. @param[in] live As validation. @param[in] current As validation.
 * @param[in] evidence As validation. @param[in] request As validation. @param[in] axis As validation.
 * @param[in] feedback As validation. @param[in] operation As validation. @param[in] nowUs As validation.
 * @return Local status; borrowed inputs are copied where retained. */
Status prepareMoveReplacement(MoveContext& output, const MoveContext& original,
                              const StoredPositionQualification& stored,
                              const AxisReservation& live, const ReadTarget& current,
                              const MoveReplacementEvidence& evidence,
                              const MoveReplacementRequest& request, const AxisConfig& axis,
                              const MoveFeedbackRelation* feedback, uint32_t operation,
                              uint64_t nowUs) noexcept;
/** Owned yielded work, not admission or transmission permission. */
struct PreparedMove {
    CANOPEN::SdoTransfer transfer; ///< Complete copied service when ready.
    bool ready = false;            ///< A download or observation upload is ready.
    /** An observation cycle is due: prepare it with beginMoveObservation, then call nextMove again. */
    bool observe = false;
    uint64_t eligibleUs = 0; ///< Earliest caller processing time for the current work.
};
/** Report what prepareMoveAbsolute would refuse, changing nothing. For a caller that must know before
 * it moves other state, such as an owner operation.
 * @param[in] output The context prepareMoveAbsolute would write; read only for overlap checks.
 * @param[in] reservation As prepareMoveAbsolute.
 * @param[in] current As prepareMoveAbsolute.
 * @param[in] state As prepareMoveAbsolute.
 * @param[in] control As prepareMoveAbsolute.
 * @param[in] identity As prepareMoveAbsolute.
 * @param[in] evidence As prepareMoveAbsolute.
 * @param[in] request As prepareMoveAbsolute.
 * @param[in] profile As prepareMoveAbsolute.
 * @param[in] stored As prepareMoveAbsolute.
 * @param[in] axis As prepareMoveAbsolute.
 * @param[in] reference As prepareMoveAbsolute.
 * @param[in] operation As prepareMoveAbsolute.
 * @param[in] nowUs As prepareMoveAbsolute.
 * @param[in] deadlineUs As prepareMoveAbsolute.
 * @param[in] options As prepareMoveAbsolute.
 * @return The status prepareMoveAbsolute would give. OK means it cannot refuse the same values.
 */
Status validateMoveAbsolute(const MoveContext& output, const AxisReservation& reservation,
                            const ReadTarget& current, const ReadContext& state,
                            const CANOPEN::SdoCompletion& control,
                            const IdentityObservation& identity, const MoveEvidence& evidence,
                            const MoveRequest& request, const MoveProfile& profile,
                            const DriverContext* stored, const AxisConfig& axis,
                            const AxisReference* reference, uint32_t operation, uint64_t nowUs,
                            uint64_t deadlineUs, const MoveOptions& options) noexcept;
/** Prepare one finite absolute move. GATED. Writes nothing itself; all refusals leave output unchanged.
 * @param[out] output Owned context, constructed in place on success; must not overlap any input.
 * @param[in] reservation Actual continuous owner reservation, CL86_C or OL86_C, acquired before the
 * control acknowledgement and the state read.
 * @param[in] current Actual current route and epochs; must equal reservation.target, so a token left
 * from a finished or uncertain transaction is refused.
 * The reservation must also hold a fresh checked DRIVER 2201:00. At the effective integer motor rpm,
 * checkPulseRate refuses speeds over COMMAND_PULSE_LIMIT_HZ with the rounded-up pulse rate in detail.
 * @param[in] state Complete fresh SDO read under the reservation, after control completed, with
 * STATUS and MONITORS: mode 1, 6041 low bits 111, and 2100 with no running, alarm, released, soft-limit
 * or undocumented bit. Fresh flags alone cannot show an enable (specimens read 111 at power-up), so
 * the 000F history is the enable evidence. The acceptance report must be absent here.
 * @param[in] control The actual latest acknowledged 6040:00 U16 under this reservation; exactly 000F.
 * A move never writes 000F to make one. After a trigger, a stop or an uncertain word none exists.
 * @param[in] identity Current identity read on reservation.target, node epoch included, with a window
 * ending no later than nowUs (checkIdentity). Product fields (1000, 1018:01, 1018:02, 2000) that
 * differ from evidence.firmware refuse with UNSUPPORTED before any TX, as does an observation that is
 * not current; firmware fields (1009, 100A, 1018:03, 2001) that differ admit the move and set
 * output.identity.firmwareUnqualified, with both tuples kept.
 * @param[in] evidence Capability gate and measured signals, copied. CLOSED returns UNSUPPORTED.
 * @param[in] request Unwrapped absolute position and positive speed, both with configuration epoch
 * axis.binding.configurationGeneration. A relative or wrapped position is refused here.
 * @param[in] profile Native ramps and policies. Immediate update returns UNSUPPORTED. An
 * acceleration-form rampSource must be MOVE_START, under the reservation's current binding, for the
 * speed's effective rpm and with rampUpTimeMs its effectiveMs, or the move is refused with
 * RAMP_SOURCE before any work; the frozen profile keeps it.
 * @param[in] stored REUSE_STORED only: fresh complete MOTION_PARAMETERS read under the reservation on
 * current, unretired. Ignored, and may be null, for WRITE_ALL. It must also be in the retained list of
 * every later noteMoveTransmission on this axis, or a later reuse can miss a value a move wrote.
 * @param[in] axis Current coordinate configuration. The speed is prepared once with
 * prepareVelocityTarget and must come out integer rpm: MOTOR_TURNS per MINUTE. Any other destination,
 * such as COMMAND_INCREMENTS per SECOND, is refused even when its value fits 6081.
 * @param[in] reference Optional witness. A supplied established one must be idle, stationary, ACTUAL
 * and fresh, observed at or after control completed, and fixes the displacement, which must not be
 * zero. Without one the displacement stays UNKNOWN and an absolute zero is an ordinary target.
 * @param[in] operation Nonzero identity, unique while old owner work exists.
 * @param[in] nowUs Nondecreasing monotonic microseconds, 0..INT64_MAX.
 * @param[in] deadlineUs Immutable exclusive cutoff beyond MOVE_SERVICE_STEPS service budgets, or zero with options.noDeadline.
 * @param[in] options Nonzero budgets and interval; maximumAgeUs bounds the actual earliest field, zero disables it.
 * @return Local validation only. 607A and the speed must fit their documented ranges both as requested
 * and as quantized: 607A -1000000..1000000 pulses, 6081 1..3000 rpm. Details use MoveError; position
 * failures add PARAMETER_ERROR_BASE to a PositionParameterError and speed failures add RATE_ERROR_BASE
 * to an AxisError, keeping the original Err and message. No I/O.
 */
Status prepareMoveAbsolute(MoveContext& output, const AxisReservation& reservation,
                           const ReadTarget& current, const ReadContext& state,
                           const CANOPEN::SdoCompletion& control, const IdentityObservation& identity,
                           const MoveEvidence& evidence, const MoveRequest& request,
                           const MoveProfile& profile, const DriverContext* stored,
                           const AxisConfig& axis, const AxisReference* reference,
                           uint32_t operation, uint64_t nowUs, uint64_t deadlineUs,
                           const MoveOptions& options) noexcept;
/** Report what prepareMoveRelative would refuse, changing nothing.
 * @param[in] output The context prepareMoveRelative would write; read only for overlap checks.
 * @param[in] reservation As prepareMoveRelative.
 * @param[in] current As prepareMoveRelative.
 * @param[in] state As prepareMoveRelative.
 * @param[in] control As prepareMoveRelative.
 * @param[in] identity As prepareMoveRelative.
 * @param[in] evidence As prepareMoveRelative.
 * @param[in] request As prepareMoveRelative.
 * @param[in] profile As prepareMoveRelative.
 * @param[in] stored As prepareMoveRelative.
 * @param[in] axis As prepareMoveRelative.
 * @param[in] reference As prepareMoveRelative.
 * @param[in] operation As prepareMoveRelative.
 * @param[in] nowUs As prepareMoveRelative.
 * @param[in] deadlineUs As prepareMoveRelative.
 * @param[in] options As prepareMoveRelative.
 * @return The status prepareMoveRelative would give. OK means it cannot refuse the same values.
 */
Status validateMoveRelative(const MoveContext& output, const AxisReservation& reservation,
                            const ReadTarget& current, const ReadContext& state,
                            const CANOPEN::SdoCompletion& control,
                            const IdentityObservation& identity, const MoveEvidence& evidence,
                            const MoveRequest& request, const MoveProfile& profile,
                            const DriverContext* stored, const AxisConfig& axis,
                            const AxisReference& reference, uint32_t operation, uint64_t nowUs,
                            uint64_t deadlineUs, const MoveOptions& options) noexcept;
/** Prepare one finite relative move: the same phases, gates and progression as prepareMoveAbsolute,
 * with 607A holding the displacement and the edge 000F to 005F. GATED twice: a closed gate returns
 * UNSUPPORTED with CAPABILITY, and a request whose basis the evidence's relativeBase does not name,
 * including every QUEUED request, returns UNSUPPORTED with RELATIVE_BASIS. One specimen measured
 * ACTUAL (2026-11-04); a caller supplies its own record. Writes nothing itself; all refusals leave
 * output unchanged.
 * @param[out] output Owned context, constructed in place on success; must not overlap any input.
 * @param[in] reservation As prepareMoveAbsolute.
 * @param[in] current As prepareMoveAbsolute.
 * @param[in] state As prepareMoveAbsolute.
 * @param[in] control As prepareMoveAbsolute: exactly 000F.
 * @param[in] identity As prepareMoveAbsolute.
 * @param[in] evidence As prepareMoveAbsolute, with relativeBase equal to request.position.basis.
 * @param[in] request Unwrapped relative position whose basis is the measured base, and positive speed,
 * both with configuration epoch axis.binding.configurationGeneration. Absolute or wrapped intent is
 * refused here. Never converted to an absolute target, and no origin or counter is changed.
 * @param[in] profile As prepareMoveAbsolute. Immediate update (007F) returns UNSUPPORTED.
 * @param[in] stored As prepareMoveAbsolute.
 * @param[in] axis Current coordinate configuration, whose supportedRelativeBases must admit the basis.
 * The displacement must fit -1000000..1000000 pulses requested and quantized, and both endpoints must
 * fit the axis's native and soft limits.
 * @param[in] reference Required host witness of the request's basis: known, idle, stationary, fresh,
 * with optional age guard, observed at or after control completed. Its snapshot is frozen, and every
 * parameter and trigger notice rechecks it against the caller's current witness.
 * @param[in] operation As prepareMoveAbsolute.
 * @param[in] nowUs As prepareMoveAbsolute.
 * @param[in] deadlineUs As prepareMoveAbsolute.
 * @param[in] options As prepareMoveAbsolute.
 * @return Local validation only, with prepareMoveAbsolute's details. A zero effective displacement
 * returns ZERO_DISPLACEMENT (R-08) before any write. No I/O.
 */
Status prepareMoveRelative(MoveContext& output, const AxisReservation& reservation,
                           const ReadTarget& current, const ReadContext& state,
                           const CANOPEN::SdoCompletion& control, const IdentityObservation& identity,
                           const MoveEvidence& evidence, const MoveRequest& request,
                           const MoveProfile& profile, const DriverContext* stored,
                           const AxisConfig& axis, const AxisReference& reference,
                           uint32_t operation, uint64_t nowUs, uint64_t deadlineUs,
                           const MoveOptions& options) noexcept;
/** Prepare a wrapped MOTOR/LOAD angle as an absolute 001F move through the same nextMove/advanceMove
 * lifecycle. preparePosition resolves the chosen POSITIVE/NEGATIVE/SHORTEST path and half-turn tie
 * against the supplied multi-turn witness and mechanical origin. A chosen path outside limits
 * rejects instead of selecting another turn. The frozen target retains the original angle, exact
 * endpoint, quantization/error allowance, configuration and reference epochs. Approximate radians
 * also retain nativeDirectionPositive; physical direction and native sign differ under polarity -1.
 *
 * @param[out] output Context published only on complete success; unchanged on failure.
 * @param[in] reservation As prepareMoveAbsolute.
 * @param[in] current As prepareMoveAbsolute.
 * @param[in] state As prepareMoveAbsolute; includes the current observed mode.
 * @param[in] control As prepareMoveAbsolute: the actual latest acknowledged 000F.
 * @param[in] identity As prepareMoveAbsolute.
 * @param[in] evidence Absolute acceptance/completion evidence; no 005F relative wire-base claim needed.
 * @param[in] request Wrapped=true, relative=false, explicit MOTOR/LOAD angular frame, path, tie,
 * rounding and error allowance. BINARY32 native representation rejects before admission.
 * @param[in] profile As prepareMoveAbsolute.
 * @param[in] stored As prepareMoveAbsolute.
 * @param[in] axis Confirmed command scale, origin, limits and generations; supportedRelativeBases
 * must explicitly admit ACTUAL. Encoder lines or an EDS subdivision default establish no scale.
 * @param[in] reference Required idle, stationary ACTUAL command-coordinate witness, fresh with a
 * optional age guard and observed at/after control. Frozen and rechecked at every parameter/trigger
 * admission; later observations cannot renew it.
 * @param[in] operation As prepareMoveAbsolute.
 * @param[in] nowUs As prepareMoveAbsolute.
 * @param[in] deadlineUs As prepareMoveAbsolute; processing now >= deadlineUs expires.
 * @param[in] options As prepareMoveAbsolute.
 * @return Local validation only. Zero effective displacement rejects with ZERO_DISPLACEMENT and
 * emits no work. This establishes neither standstill nor physical qualification.
 */
Status prepareMoveAngle(MoveContext& output, const AxisReservation& reservation,
                        const ReadTarget& current, const ReadContext& state,
                        const CANOPEN::SdoCompletion& control, const IdentityObservation& identity,
                        const MoveEvidence& evidence, const MoveRequest& request,
                        const MoveProfile& profile, const DriverContext* stored,
                        const AxisConfig& axis, const AxisReference& reference, uint32_t operation,
                        uint64_t nowUs, uint64_t deadlineUs, const MoveOptions& options) noexcept;
/** Check the exact prepareMoveAngle inputs without changing anything, before an owner operation
 * is reserved. @param[in] output The destination, borrowed only for overlap checks.
 * @param[in] reservation As prepareMoveAngle. @param[in] current As prepareMoveAngle.
 * @param[in] state As prepareMoveAngle. @param[in] control As prepareMoveAngle.
 * @param[in] identity As prepareMoveAngle. @param[in] evidence As prepareMoveAngle.
 * @param[in] request As prepareMoveAngle. @param[in] profile As prepareMoveAngle.
 * @param[in] stored As prepareMoveAngle. @param[in] axis As prepareMoveAngle.
 * @param[in] reference As prepareMoveAngle. @param[in] operation As prepareMoveAngle.
 * @param[in] nowUs As prepareMoveAngle. @param[in] deadlineUs As prepareMoveAngle.
 * @param[in] options As prepareMoveAngle.
 * @return The same validation status prepareMoveAngle would give for these values.
 */
Status validateMoveAngle(const MoveContext& output, const AxisReservation& reservation,
                         const ReadTarget& current, const ReadContext& state,
                         const CANOPEN::SdoCompletion& control, const IdentityObservation& identity,
                         const MoveEvidence& evidence, const MoveRequest& request,
                         const MoveProfile& profile, const DriverContext* stored,
                         const AxisConfig& axis, const AxisReference& reference, uint32_t operation,
                         uint64_t nowUs, uint64_t deadlineUs, const MoveOptions& options) noexcept;
/** Return a context to EMPTY in place, without a stack temporary.
 * @param[out] context Context to reset; its retained history is gone.
 */
void resetMove(MoveContext& context) noexcept;
/** Yield copied work without mutation, I/O or replay.
 * @param[in] context Prepared move.
 * @param[in] observation The borrowed read the move's cycles run in. Used only in OBSERVING, when it
 * must be the read beginMoveObservation prepared.
 * @param[in] live Actual continuous owner reservation.
 * @param[in] current Actual current route and epochs.
 * @param[in] nowUs Nondecreasing caller time.
 * @param[out] output Unchanged on refusal; no overlap with inputs. Neither flag is set while waiting,
 * withdrawn or terminal, or once the current download has had its noteMoveTransmission: it is in
 * flight and is never offered again. Nor is either set for an observation once one exchange's
 * queue and response budgets no longer fit before the deadline, so no read can be cut there; the
 * move then ends at its deadline. Downloads are not held back.
 * @return Local status. An active move at or after its cutoff refuses with TIME until it is ended.
 */
Status nextMove(const MoveContext& context, const ReadContext& observation,
                const AxisReservation& live, const ReadTarget& current, uint64_t nowUs,
                PreparedMove& output) noexcept;
/** Prepare the due observation cycle in a borrowed read, in place. The move's own operation, deadline
 * and budgets are used, with MONITORS, STATUS and FEEDBACK.
 * @param[in,out] context Move in WAITING whose cycle is due.
 * @param[out] observation Read to replace; must not overlap the other inputs. Keep it stationary until
 * the cycle ends. A different read holding the last complete cycle stays untouched, so a stop request
 * can still use it.
 * @param[in] live Actual reservation. @param[in] current Actual target and epochs.
 * @param[in] nowUs Time at or after eligibility and before the cutoff.
 * @return Local status; both outputs unchanged on refusal.
 */
Status beginMoveObservation(MoveContext& context, ReadContext& observation,
                            const AxisReservation& live, const ReadTarget& current,
                            uint64_t nowUs) noexcept;
/** Consume a qualified TPDO report during a due observation. Stale, pre-command or repeated
 * components refuse atomically so the owner can still initiate its ordinary SDO cycle.
 * @param[in,out] context Active operation waiting for its next observation.
 * @param[in] read Complete decision report, with live route proofs rechecked by the bus owner.
 * @param[in] live Current continuous reservation. @param[in] current Current target/generations.
 * @param[in] nowUs Nondecreasing processing time. @return Local acceptance of the cycle.
 */
Status advanceMove(MoveContext& context, const ReadContext& read, const AxisReservation& live,
                   const ReadTarget& current, uint64_t nowUs) noexcept;
/** Recheck, changing nothing, the actual admission of the move's pending parameter or trigger
 * download: validatePreparedTarget of the frozen target against the caller's current axis and
 * witness, a used witness still idle and stationary, and the admission state read no older than
 * options.maximumAgeUs. noteMoveTransmission runs it when the download is admitted. A transmit
 * guard runs it again when the owner hands that download to the controller, after the notice, so
 * that a refusal there still withdraws it unsent. The rearm takes no recheck.
 * @param[in] context Active move in PARAMETERS or TRIGGER. Its transmission notice may already be
 * recorded.
 * @param[in] axis The caller's current coordinate configuration of this axis; must not overlap
 * context, whose frozen copy would make the recheck vacuous. For BOUND, the same home generation
 * and installed limits must survive through trigger handoff, even without a position witness.
 * @param[in] reference The caller's current witness when the move used one, null otherwise; must
 * not overlap context.
 * @param[in] nowUs Processing time, at least context.servicedUs. No deadline is applied here.
 * @return OK while the admission still holds. Otherwise noteMoveTransmission's recheck refusal: the
 * AxisError detail plus PARAMETER_ERROR_BASE and PositionParameterError::AXIS_ERROR_BASE for a
 * changed, aged or invalidated target or witness, REFERENCE for a moving witness, STATE for an
 * expired admission read. OVERLAP for aliased input, and STATE for an invalid context or another
 * phase.
 */
Status validateMoveAdmission(const MoveContext& context, const AxisConfig& axis,
                             const AxisReference* reference, uint64_t nowUs) noexcept;
/** Recheck the pending download at controller handoff against the actual live reservation.
 * @param[in] context Active move; the original or replacement's pulse basis must still be current.
 * @param[in] live Actual owner reservation with the same checked 2201 acquisition.
 * @param[in] axis Current coordinate configuration as for the coordinate-only overload.
 * @param[in] reference Current witness if the move used one.
 * @param[in] nowUs Monotonic handoff time in microseconds.
 * @return OK only while both the subdivision and the existing coordinate/state guard hold. */
Status validateMoveAdmission(const MoveContext& context, const AxisReservation& live,
                             const AxisConfig& axis, const AxisReference* reference, uint64_t nowUs) noexcept;
/** Record that the current download may now be transmitted. Call after owner admission and
 * preflight, before the next owner turn. A parameter or trigger download is the move's actual
 * admission, so it is rechecked here first with validateMoveAdmission: validatePreparedTarget
 * against the current axis and witness, which must still be idle and stationary, and the admission
 * state read's age against options.maximumAgeUs. A parameter download then calls
 * retireMotionParameters on each retained context, so that a settings call cannot report an
 * unchanged value with no TX while the drive holds the move's. If any of this refuses, the context
 * does not change and the download must not be transmitted: cancel its admission. Contexts listed
 * before a refused retirement stay retired, which only withdraws trust. The rearm takes no recheck:
 * it follows an observed completion.
 * @param[in,out] context Active move with a pending download; one notice per download.
 * @param[in] live Actual reservation. @param[in] current Actual target and epochs.
 * @param[in] axis The caller's current coordinate configuration of this axis, so that a later
 * configureAxis, origin change or reference invalidation refuses the next write.
 * @param[in] reference The caller's current witness when the move used one, null otherwise. A changed,
 * aged, moving or invalidated witness refuses.
 * @param[in,out] retained Every retained MOTION_PARAMETERS-capable settings context of this axis,
 * including a finished settings context's readback; null only with count zero.
 * @param[in] count Entries in retained; each must be non-null.
 * @param[in] nowUs Time at or after eligibility and before the cutoff.
 * @return Local status. A recheck failure on the target or witness returns the AxisError detail plus
 * PARAMETER_ERROR_BASE and PositionParameterError::AXIS_ERROR_BASE, REFERENCE for a moving witness,
 * or STATE for an expired admission read. Observation uploads take no notice: their owner terminal
 * settles them.
 */
Status noteMoveTransmission(MoveContext& context, const AxisReservation& live,
                            const ReadTarget& current, const AxisConfig& axis,
                            const AxisReference* reference, DriverContext* const* retained,
                            uint8_t count, uint64_t nowUs) noexcept;
/** Record a local reason while work is in flight, so its terminal is kept as evidence and cannot
 * advance the move. Sends nothing and stops nothing.
 * @param[in,out] context Active move with no earlier withdrawal; unchanged on refusal.
 * @param[in] live Actual reservation; INVALIDATED alone permits a changed one.
 * @param[in] current Actual target; checked except for INVALIDATED.
 * @param[in] reason CANCELLED, STOP, DRIVE_FAULT or INVALIDATED. At or after the cutoff it is DEADLINE.
 * @param[in] nowUs Nondecreasing time.
 * @return Local status.
 */
Status noteMoveWithdrawal(MoveContext& context, const AxisReservation& live,
                          const ReadTarget& current, MoveInterruption reason, uint64_t nowUs) noexcept;
/** Consume the actual owner terminal of the move's current work; invalid evidence changes nothing.
 * A download terminal settles its phase. An observation terminal advances the borrowed read; a finished
 * cycle is then checked against the frozen evidence: mode 1, low bits 111, 2100 alarm, released,
 * soft-limit and undocumented bits clear, or the move ends OBSERVATION_SCOPE. Acceptance and
 * completion are recorded as their rule allows, and only in cycles that began after the trigger's
 * acknowledgement. Successful SDO, an old completion, a completion before acceptance and a cycle
 * consumed at or after the cutoff never finish a move.
 * @param[in,out] context Active move.
 * @param[in,out] observation Borrowed read; advanced only in OBSERVING, when it must be the move's.
 * @param[in] live Actual reservation. @param[in] current Actual target and epochs.
 * @param[in] evidence Borrowed terminal; no overlap with outputs.
 * @param[in] nowUs Processing time, at least the completion and the last mutation. `now >= deadlineUs`
 * ends the move DEADLINE even if the reply was received earlier; nothing is backdated.
 * @return Local call status. Accepted service failures settle the move with their evidence. A trigger
 * acknowledged past the cutoff stays ACKNOWLEDGED, and the move ends DEADLINE and uncertain.
 */
Status advanceMove(MoveContext& context, ReadContext& observation, const AxisReservation& live,
                   const ReadTarget& current, const CANOPEN::SdoCompletion& evidence,
                   uint64_t nowUs) noexcept;
/** End a move locally after separately retiring any admitted work. Never a stop, rearm or replay.
 * @param[in,out] context Active move; retained evidence preserved.
 * @param[in,out] observation Borrowed read; an admitted active cycle in it is withdrawn too.
 * @param[in] live Actual reservation; INVALIDATED alone permits a changed one.
 * @param[in] current Actual target; checked except for INVALIDATED.
 * @param[in] reason CANCELLED, STOP, DRIVE_FAULT, INVALIDATED or DEADLINE; the cutoff wins at equality.
 * @param[in] nowUs Nondecreasing time.
 * @return Local status. Acknowledged evidence survives, and a possibly sent trigger leaves the move
 * uncertain: the drive may still be moving.
 */
Status advanceMove(MoveContext& context, ReadContext& observation, const AxisReservation& live,
                   const ReadTarget& current, MoveInterruption reason, uint64_t nowUs) noexcept;
} // namespace LICHUAN_C
} // namespace MotorControlCAN
