/** @file Settings.h
 * @brief Finite explicit 86C settings transactions, without controller I/O or clocks.
 * SPDX-License-Identifier: MIT
 * Applications supply actual retained service evidence and continuous exclusion
 * from the sole owner. No controlword/mode/save/reset preamble is emitted.
 * DI changes can immediately affect external enable/stop/limit controls.
 *
 * Configuration confidence: an explicit settings call advances the configuration generation at its
 * first possible download, so a target prepared earlier goes stale. A move, velocity or homing
 * operation's own writes are phases of it instead. They do not pass through these calls and do not advance
 * the generation, so they cannot invalidate that move's prepared target. They do make retained
 * MOTION_PARAMETERS observations untrustworthy; see retireMotionParameters.
 */
#pragma once
#include <MotorControlCAN/profiles/lichuan_c/IoSettings.h>

namespace MotorControlCAN {
namespace LICHUAN_C {
/** Caller-established model identity; no inference from raw identity codes. */
enum class SettingsModel : uint8_t {
    UNKNOWN, ///< No applicable model established.
    CL86_C,  ///< EN86/ZH86 documented closed-loop 86C scope; firmware qualification separate.
    OL86_C   ///< EN86/ZH86 documented open-loop 86C scope; firmware qualification separate.
};
/** Which native ramp an acceleration-form request would set (prepareAccelerationRamp). On the CL86-C
 * the ramp time is MEASURED only for starts from rest (docs/bench/20261127-p60-ramp-analysis, drive
 * reports of both specimens, one firmware, measuredIdentity()); every other use is refused before any
 * work, and its native millisecond form stays available. */
enum class RampUse : uint8_t {
    /** 6083 of a finite move from rest (absolute, relative or angle): the time from rest to the move
     * speed, 6083 governing it, not 6084. The acceleration form admits 2 to 300 rpm with 6083 100 to
     * 1000 ms (MOVE_RAMP_LAW_*). Write PreparedAccelerationRamp::time.effectiveMs to
     * MoveProfile::rampUpTimeMs and its source to MoveProfile::rampSource; rampDownTimeMs stays native. */
    MOVE_START,
    /** 6083 and 6084 of a velocity run from rest, one value written to both: the time from rest to the
     * rate, measured always with 6083 = 6084. The acceleration form admits 6 to 3000 rpm with 200 to
     * 2000 ms (VELOCITY_RAMP_LAW_*). Write PreparedAccelerationRamp::time.effectiveMs to both
     * VelocityProfile ramps and its source to VelocityProfile::rampSource. */
    VELOCITY_START,
    MOVE_DECELERATION,     ///< 6084 of a move. Refused: deceleration is unresolved (three HALT runs).
    VELOCITY_DECELERATION, ///< A separate velocity 6084. Refused: only 6083 = 6084 was measured.
    /** A change between two nonzero rates (prepareVelocityChange). Refused: seven runs only. */
    VELOCITY_CHANGE,
    MOVE_REPLACEMENT, ///< The ramps of prepareMoveReplacement. Refused: changes are unmeasured as a law.
    HOMING            ///< 609A of a home. Refused: no retained record writes 609A.
};
/** Where the ramp times of a MoveProfile or VelocityProfile came from. The default, acceleration
 * false, is the native millisecond form, checked as before. An acceleration-form ramp
 * (PreparedAccelerationRamp::source) is accepted only by the preparation it was made for:
 * prepareMoveAbsolute, prepareMoveRelative or prepareMoveAngle for MOVE_START, prepareVelocity for
 * VELOCITY_START, with this binding and configuration epoch still current, this speed equal to the
 * request's effective native speed and this time in each ramp it fills (6083 for a move, 6083 and
 * 6084 for a velocity run). Anything else is refused before any work (RAMP_SOURCE). The prepared
 * context's frozen profile keeps it, and a velocity change or move replacement of such a run is
 * refused (RAMP_CHANGE): on the measured drive a change takes the whole ramp time, which would
 * silently change the acceleration. A run whose ramps are native milliseconds is unaffected. */
struct RampSource {
    bool acceleration = false;         ///< The ramps came from the acceleration form.
    RampUse use = RampUse::MOVE_START; ///< The use the ramp was prepared for.
    Binding binding;                   ///< Route and configuration epoch it was prepared under.
    int64_t speedNative = 0;           ///< Effective native speed it was computed for, motor rpm.
    uint32_t effectiveMs = 0;          ///< The native ramp time, ms.
};
/** Exact 2201:00 U16 upload belonging to the reservation that admitted it. */
struct PulseSubdivision {
    uint64_t admittedUs = 0;      ///< Conservative earliest acquisition bound, microseconds.
    uint64_t completedUs = 0;     ///< Owner time at successful retirement of the upload.
    Generation configuration = 0; ///< Coordinate epoch in which the upload was admitted.
    Generation node = 0;          ///< Boot/lifecycle epoch of the successful upload.
    Generation generation = 0;    ///< Owner reservation generation of that upload.
    uint32_t owner = 0;           ///< Owner that exclusively acquired this evidence.
    uint32_t sequence = 0;        ///< Slot identity within that owner.
    uint16_t value = 0;           ///< Observed subdivision. Zero supplies no evidence.
};
/** Actual continuous exclusion of one axis, held by the sole application owner.
 * It records exclusion that already exists; it is not a permission a profile can
 * construct, and it is never carried on the wire. The owner establishes it before
 * prerequisite acquisition, prevents competing control/mode/target/RPDO/settings
 * work, and revokes it on contradictory state, reboot/rebind/recovery or
 * uncertainty. Settings, stop, action and PDO configuration work all use it. Pass
 * the actual live reservation on every call; a copy of an expired reservation does
 * not establish exclusion.
 */
struct AxisReservation {
    PulseSubdivision subdivision; ///< Clear on a possible 2201 write; reacquire under the new epoch.
    ReadTarget target; ///< Frozen pre-transaction service route, binding/config/node epochs.
    SettingsModel model = SettingsModel::UNKNOWN; ///< Actual application/nameplate model binding.
    uint32_t owner = 0;                           ///< Nonzero stable local owner identity.
    uint32_t sequence = 0;     ///< Nonzero exclusive sequence identity, not reused with live work.
    Generation generation = 0; ///< Nonzero owner control epoch; never wrap/reuse a live one.
    uint64_t acquiredUs = 0;   ///< Supplied acquisition time, zero valid.
};
/** Native position-mode parameters; native times are not acceleration rates. Defaults are invalid until explicitly set. */
struct DriverSettings {
    uint32_t positionSpeedRpm = UINT32_MAX; ///< Explicit requested 6081, inclusive 0..3000 rpm.
    uint32_t rampUpTimeMs = UINT32_MAX;     ///< Explicit requested 6083, inclusive 0..2000 ms.
    uint32_t rampDownTimeMs = UINT32_MAX;   ///< Explicit requested 6084, inclusive 0..2000 ms.
};
/** 2202 codes under their EN86/ZH86 p18 labels. The EDS default 10 is not a documented code. */
enum class SoftLimitEnable : uint16_t {
    LIMITS_OFF = 0,   ///< Code 0, "noneffective".
    AFTER_HOMING = 1, ///< Code 1, "effective after homing"; enforcement and frame are unqualified.
    UNKNOWN = 0xffff  ///< Invalid candidate default.
};
/** Explicit 2202 candidate; the default is invalid until set. 607D has no typed write. */
struct SoftLimitSettings {
    SoftLimitEnable enable = SoftLimitEnable::UNKNOWN; ///< Requested 2202 code 0 or 1.
};
/** Lowest 2201 subdivision a candidate may name: the detailed EN86/ZH86 p18 range, the one both
 * manual claims admit (p11 gives 0..65535). */
constexpr uint16_t SUBDIVISION_MINIMUM = 400;
/** Highest 2201 subdivision a candidate may name; same source as SUBDIVISION_MINIMUM. */
constexpr uint16_t SUBDIVISION_MAXIMUM = 51200;
/** Project ceiling in command pulses/s. CL86-C 1000=00040192, 1009=0C, 100A=20
 * ran clean at 2.56 MHz and raised FF05 at 2.73 MHz with 2201=51200. The 2.5 MHz
 * margin is project admission policy, not a vendor rating or a guarantee below it. */
constexpr uint32_t COMMAND_PULSE_LIMIT_HZ = 2500000;
/** Retain the successful exact 2201:00 U16 upload from a DRIVER acquisition under
 * this exclusive reservation; the owner must correlate it to the operation it admitted.
 * @param[in,out] reservation Unchanged on failure. Revoke prior evidence on a possible 2201 write
 * or a contradictory read before attempting to install its replacement.
 * @param[in] upload Owner terminal, including actual target, epochs and acquisition time.
 * @return OK for a correlated, documented-range subdivision; other inputs supply no evidence. */
Status rememberPulseSubdivision(AxisReservation& reservation, const CANOPEN::SdoCompletion& upload) noexcept;
/** Check absolute effective integer motor rpm times the observed subdivision divided by 60.
 * @param[in] reservation Same live exclusive reservation, with its checked 2201 upload.
 * @param[in] rpm Effective native command in motor rpm, restricted to signed 32-bit representation.
 * @param[in] nowUs Current monotonic time in microseconds.
 * @param[in] maximumAgeUs Inclusive maximum age from upload admission, in microseconds. Zero disables this age guard.
 * @return OK at or below the project ceiling. Over-limit ILLEGAL_VALUE detail gives Hz rounded up
 * (saturated to INT32_MAX). Missing, expired or revoked evidence gives INVALID_CONFIG. */
Status checkPulseRate(const AxisReservation& reservation, int64_t rpm, uint64_t nowUs,
                      uint64_t maximumAgeUs) noexcept;
/** Explicit 2201 candidate; the default 0 is invalid. 2200 has no typed write and is never changed. */
struct SubdivisionSettings {
    /** Requested 2201, SUBDIVISION_MINIMUM..SUBDIVISION_MAXIMUM. Command pulses per motor turn was
     * measured only at 1000 (node 1, 2026-11-03); at another value the scale, and when it takes effect,
     * are unmeasured (Q04). */
    uint16_t subdivisionRaw = 0;
};
/** Complete explicit DI register candidate for the seven documented 86C inputs.
 * It has no DO, filter or output-command field: those keep the per-field gates in docs/io_settings.md.
 * A code says what a register holds, not that the terminal is wired or the function effective.
 */
struct IoSettings {
    uint16_t invertedInputs =
        0xffff; ///< Invalid until explicitly set to bits0..6; high bits come from prior readback.
    InputFunction functions[7] = {InputFunction::UNKNOWN, InputFunction::UNKNOWN,
                                  InputFunction::UNKNOWN, InputFunction::UNKNOWN,
                                  InputFunction::UNKNOWN, InputFunction::UNKNOWN,
                                  InputFunction::UNKNOWN};
    ///< DI0..6: explicitly select all codes 0..13. Code 0 is undefined, not proof of disabled or unused.
};
/** Concrete bounded settings phase. */
enum class SettingsState : uint8_t {
    EMPTY,        ///< Not prepared.
    WRITING,      ///< Changed fields await individual acknowledgements.
    READING_BACK, ///< All writes acknowledged; full typed group is read at the new config epoch.
    SUCCEEDED,    ///< Requested register image matched; no electrical/physical activation claim.
    FAILED        ///< Retained failure, partial acknowledgements and possible effects survive.
};
/** Caller-owned finite driver/DI/control transaction. While READING_BACK, an owner
 * that loses its reservation with a terminal pending must set readback.read.invalidated
 * before delivering that terminal. Otherwise leave all active fields unchanged.
 * Masks use the fixed read group's field positions. Confirmed values are in
 * requested[]; the last exact terminal/abort is in evidence. No heap/hidden retry.
 */
struct DriverSettingsContext {
    AxisReservation reservation; ///< Copied continuous reservation and original transport epoch.
    DriverContext readback;      ///< Fixed group plan and later new-generation readback/provenance.
    SettingsState state = SettingsState::EMPTY; ///< Current explicit phase.
    ReadOutcome outcome = ReadOutcome::NONE; ///< Terminal cause, independent of call status/health.
    Status status;                           ///< Retained local/native operation result.
    uint32_t operation = 0;                  ///< Nonzero caller operation/request identity.
    uint32_t requested[9] =
        {}; ///< Owned exact native candidate. Count fields are compared on readback, never written.
    uint16_t changed =
        0; ///< Selected changed fields only; source-order writes, not device atomicity.
    uint16_t confirmed = 0; ///< Individually acknowledged write fields, retained on later failure.
    uint64_t acknowledgedUs[9] = {}; ///< Per-confirmed-field processing time; zero valid.
    uint8_t cursor = 0;              ///< Current changed field; bounded by selected group's count.
    /** IDEMPOTENT_SETTING once any of these preparations succeeds, the unchanged no-TX candidate
     * included: each writes absolute level values, never an edge or trigger, and reads the whole
     * group back. A changed 2500 selector may affect torque immediately. Its physical activation
     * timing is unverified. readback.read.retryClass classifies the readback uploads alone. */
    RetryClass retryClass = RetryClass::NOT_REPEATABLE;
    uint64_t startedUs = 0;          ///< Supplied preparation time.
    uint64_t deadlineUs = 0;         ///< Exclusive immutable overall deadline, never renewed.
    uint64_t lastWriteUs = UINT64_MAX; ///< Inclusive freshness cutoff for 2202, 2400 and 2500 downloads.
    uint64_t servicedUs = 0;         ///< Last local progression time.
    uint64_t stepStartedUs =
        0; ///< Earliest admission time for the current step, before possible-TX notice.
    bool transmissionNoted = false; ///< Current download crossed the owner's possible-TX boundary.
    bool effectsPossible =
        false;              ///< A download may have transmitted; configuration epoch withdrawn.
    bool uncertain = false; ///< Unconfirmed possible effects or unqualified read effects retained.
    CANOPEN::SdoCompletion evidence; ///< Last copied sole-owner terminal, including full raw abort.
    bool evidencePresent = false;    ///< Makes evidence meaningful.
};
/** Prepare explicit position parameters using actual retained pre-trigger evidence.
 * @param[out] output Owned context, unchanged on rejection; no input overlap.
 * @param[in] reservation Actual live sole-owner exclusion acquired before all prerequisites.
 * @param[in] current Actual current route and epochs. The reservation's target must equal it: a token
 * left from a finished or uncertain transaction is refused here, before any no-op can report success.
 * @param[in] prior Complete fresh MOTION_PARAMETERS context on reservation.target.
 * @param[in] state STATUS and MONITORS read after control completion. The whole read must have
 * succeeded with no uncertain effect, as a stop requires: a settings call is never urgent, so a
 * failed sibling block costs one fresh read, not an admission on a doubtful window.
 * @param[in] control Actual successful acknowledged 6040:00 U16 download 0x000F under this reservation.
 * @param[in] settings Complete explicit native candidate, in native units: 6081 is rpm whatever the
 * axis rate basis is. A common rate reaches it only through prepareVelocityTarget under
 * MOTOR_TURNS and MINUTE; validation precedes any yielded work.
 * @param[in] operation Nonzero unique live operation identity.
 * @param[in] nowUs Supplied nonwrapping microseconds, zero valid.
 * @param[in] deadlineUs Exclusive overall cutoff strictly after nowUs.
 * @param[in] options Nonzero service budgets, clamped by overall deadline.
 * @param[in] maximumAgeUs Nonzero inclusive earliest-observation age cap for all prerequisites.
 * @return Local status. Requires mode1, status low bits7, monitor running/alarm/disabled bits clear.
 * This conservative host subset never writes 6040/6060 or relies on disputed status bits.
 */
Status prepareDriverSettings(DriverSettingsContext& output, const AxisReservation& reservation,
                             const ReadTarget& current, const DriverContext& prior,
                             const ReadContext& state,
                             const CANOPEN::SdoCompletion& control, const DriverSettings& settings,
                             uint32_t operation, uint64_t nowUs, uint64_t deadlineUs,
                             const ReadOptions& options, uint64_t maximumAgeUs) noexcept;
/** Prepare one explicit write of the 2202 selector; 607D stays read-only here.
 * Matching readback proves the stored code only. It is not protection: the coordinate frame, boundary
 * and reaction of the limits stay Q05 gates. A prior code outside 0/1, such as the EDS default 10, is
 * refused, as no source describes leaving it. All prerequisites are project policy, as no source gives
 * a state for this object: a clean state read, and no running, alarm or undocumented 2100 bit. Bit 4
 * is deliberately unused, since both specimens report it clear at power-up with no enable.
 * @param[out] output Owned context, unchanged on rejection; no input overlap.
 * @param[in] reservation Actual live sole-owner exclusion acquired before all prerequisites.
 * @param[in] current Actual current route and epochs. The reservation's target must equal it: a token
 * left from a finished or uncertain transaction is refused here, before any no-op can report success.
 * @param[in] prior Fresh complete SOFT_LIMITS context; 607D is retained, never written, and rechecked.
 * AFTER_HOMING needs its observed minimum strictly below its maximum, which is project policy: no
 * source orders them. Disarming needs no order, so reversed limits can still be turned off.
 * @param[in] state Clean STATUS and MONITORS read under the reservation. AFTER_HOMING is also refused
 * while 2100 reports homing complete: p18's deferral no longer applies, so the effect would be
 * immediate and unqualified.
 * @param[in] settings Explicit code 0 or 1.
 * @param[in] operation Nonzero unique live operation identity.
 * @param[in] nowUs Supplied nonwrapping microseconds, zero valid.
 * @param[in] deadlineUs Exclusive overall cutoff strictly after nowUs.
 * @param[in] options Nonzero service budgets, clamped by the overall deadline. They also govern the
 * readback: CountWidths::MEASURED_U16 reads 607D:00 in two bytes there, for a fixture that answers
 * so. It is the caller's explicit choice, never taken from prior; the prior read had its own.
 * @param[in] maximumAgeUs Nonzero inclusive age cap for all prerequisites through download handoff.
 * @return Local status. An unchanged candidate succeeds from fresh evidence without TX or epoch change.
 */
Status prepareSoftLimitSettings(DriverSettingsContext& output, const AxisReservation& reservation,
                                const ReadTarget& current, const DriverContext& prior,
                                const ReadContext& state, const SoftLimitSettings& settings,
                                uint32_t operation, uint64_t nowUs, uint64_t deadlineUs,
                                const ReadOptions& options, uint64_t maximumAgeUs) noexcept;
/** Prepare one explicit, volatile write of the 2201 subdivision; 2200 is read back, never written.
 * Matching readback proves the stored word only. When the drive applies it (at once, at the next
 * enable or only after a power cycle) and the resulting pulses per turn are unmeasured (Q04), and no
 * save is sent, so a power cycle may restore the stored value. The write advances the configuration
 * generation like every settings call, so targets prepared under the old scale go stale; the caller
 * must also treat retained positions as being in the old scale.
 * The state rule is project policy, stricter than 2202's: a clean state read with no running, alarm
 * or undocumented 2100 bit, and 2100 reporting the drive released, so the scale never changes under
 * torque.
 * @param[out] output Owned context, unchanged on rejection; no input overlap.
 * @param[in] reservation Actual live sole-owner exclusion acquired before all prerequisites.
 * @param[in] current Actual current route and epochs; the reservation's target must equal it.
 * @param[in] prior Fresh complete DRIVER context under that reservation.
 * @param[in] state Clean STATUS and MONITORS read under the reservation, reporting released.
 * @param[in] settings Explicit candidate in SUBDIVISION_MINIMUM..SUBDIVISION_MAXIMUM.
 * @param[in] operation Nonzero unique live operation identity.
 * @param[in] nowUs Supplied nonwrapping microseconds, zero valid.
 * @param[in] deadlineUs Exclusive overall cutoff strictly after nowUs.
 * @param[in] options Nonzero service budgets, clamped by the overall deadline.
 * @param[in] maximumAgeUs Nonzero inclusive earliest-observation age cap for all prerequisites.
 * @return Local status. An unchanged candidate succeeds from fresh evidence without TX or epoch change.
 */
Status prepareSubdivisionSettings(DriverSettingsContext& output, const AxisReservation& reservation,
                                  const ReadTarget& current, const DriverContext& prior,
                                  const ReadContext& state, const SubdivisionSettings& settings,
                                  uint32_t operation, uint64_t nowUs, uint64_t deadlineUs,
                                  const ReadOptions& options, uint64_t maximumAgeUs) noexcept;
/** Prepare complete explicit DI assignment/polarity, preserving unknown polarity bits.
 * A stored undocumented function code is replaced, never carried: a candidate cannot name one.
 * The state rule is project policy, as no source gives a state for 2400: it is 2202's rule, and RS
 * refuses every settings group, I/O included, unless stationary with no alarm.
 * @param[out] output Owned context, unchanged on rejection; no input overlap.
 * @param[in] reservation Actual live owner exclusion, CL86_C or OL86_C only.
 * @param[in] current Actual current route and epochs. The reservation's target must equal it: a token
 * left from a finished or uncertain transaction is refused here, before any no-op can report success.
 * @param[in] prior Fresh complete IO_INPUT_CONFIGURATION acquired under that reservation.
 * @param[in] state Clean STATUS and MONITORS read under the reservation, within maximumAgeUs. Refused
 * if the whole read did not succeed cleanly, or 2100 reports running, an alarm or an undocumented
 * bit 7..15. Bit 4 is deliberately unused, since both specimens report it clear at power-up with no
 * enable. An alarm refuses every candidate, so an input cannot be reassigned to get past one. A
 * clean report is not evidence of a stopped shaft.
 * @param[in] settings Complete explicit codes/bits; no invented uniqueness or drive-mode rule.
 * @param[in] operation Nonzero unique live operation identity.
 * @param[in] nowUs Supplied nonwrapping microseconds.
 * @param[in] deadlineUs Exclusive immutable cutoff after nowUs.
 * @param[in] options Nonzero service budgets.
 * @param[in] maximumAgeUs Nonzero inclusive age cap for all prerequisites through each download
 * handoff. Acknowledgements and readback remain subject to the overall deadline.
 * @return Local status. An unchanged candidate that passes the state rule succeeds from fresh prior
 * evidence without TX or epoch change. Writes only changed fields in ascending subindex order;
 * intermediate effects are possible, not an atomic or electrically safe transition.
 */
Status prepareIoSettings(DriverSettingsContext& output, const AxisReservation& reservation,
                         const ReadTarget& current, const DriverContext& prior,
                         const ReadContext& state, const IoSettings& settings, uint32_t operation,
                         uint64_t nowUs, uint64_t deadlineUs, const ReadOptions& options,
                         uint64_t maximumAgeUs) noexcept;
/** Yield owned work without admitting or transmitting it.
 * @param[in] context Prepared transaction. @param[in] live Actual current reservation, not stale copy.
 * @param[in] current Actual application binding; old config epoch before possible TX, next epoch afterwards.
 * @param[in] nowUs Nondecreasing supplied time before active deadline.
 * @param[out] output Unchanged on failure; terminal calls set ready=false only; no input overlap.
 * @return Local status. Readback requests use the new config epoch; owner must update its
 * idle binding after releasing old write results, without resetting or retrying the device.
 */
Status nextDriver(const DriverSettingsContext& context, const AxisReservation& live,
                  const Binding& current, uint64_t nowUs, PreparedRead& output) noexcept;
/** Withdraw actual configuration prerequisites immediately BEFORE possible download TX.
 * @param[in,out] context Active write; one notice per yielded download.
 * @param[in] live Actual live reservation. @param[in,out] current Actual application/axis binding.
 * Its configuration generation advances exactly once; old prepared work/read snapshots fail epoch checks.
 * @param[in] nowUs Nondecreasing supplied time before the overall cutoff and within lastWriteUs.
 * @return Local status, all outputs unchanged on failure. Call after queue admission and
 * application preflight, before SdoClient::nextTx/handoff. Queue rejection requires no notice.
 * Exhaustion rejects preparation.
 */
Status noteDriverTransmission(DriverSettingsContext& context, const AxisReservation& live,
                              Binding& current, uint64_t nowUs) noexcept;
/** Consume a matching retained terminal; failures are operation outcomes, not retries.
 * @param[in,out] context Active settings. @param[in] live Actual live reservation.
 * @param[in] current Actual application binding after any configuration withdrawal.
 * @param[in] evidence Call-only sole-owner terminal; no context overlap.
 * @param[in] nowUs Supplied time at least completion and previous progression; deadline wins at equality.
 * @return Local validation status; valid failures settle context with retained partial effects.
 * Possible downloads require noteDriverTransmission before handoff. Readback mismatch fails atomically.
 * On reservation loss during readback, mark the read invalidated and supply the original
 * reservation for correlation only. A matching reply is retained and cannot verify the settings.
 */
Status advanceDriver(DriverSettingsContext& context, const AxisReservation& live,
                     const Binding& current, const CANOPEN::SdoCompletion& evidence,
                     uint64_t nowUs) noexcept;
/** Local withdrawal after separately retiring owner work; never stop/rollback/replay.
 * @param[in,out] context Active settings. @param[in] reason CANCELLED, DEADLINE or INVALIDATED.
 * @param[in] nowUs Nondecreasing supplied time; deadline takes precedence.
 * @return Local status; errors preserve context, earlier effects/results remain retained.
 */
Status advanceDriver(DriverSettingsContext& context, ReadOutcome reason, uint64_t nowUs) noexcept;
/** Publish complete matched driver readback at the actual configuration epoch (unchanged for no-op).
 * @param[in] context Successful driver settings. @param[in] live Actual current reservation.
 * @param[in] current Actual current read target/epochs. @param[in] nowUs Supplied publication time.
 * @param[in] maximumAgeUs Nonzero inclusive age cap. @param[out] output Unchanged on failure, no overlap.
 * @return Checked raw register result, not physical activation or motion completion.
 */
Status getDriver(const DriverSettingsContext& context, const AxisReservation& live,
                 const ReadTarget& current, uint64_t nowUs, uint64_t maximumAgeUs,
                 DriverObservation& output) noexcept;
/** Publish complete matched DI readback at the actual configuration epoch (unchanged for no-op).
 * @param[in] context Successful DI settings. @param[in] live Actual current reservation.
 * @param[in] current Actual current read target/epochs. @param[in] nowUs Supplied publication time.
 * @param[in] maximumAgeUs Nonzero inclusive age cap. @param[out] output Unchanged on failure, no overlap.
 * @return Checked documentary/raw result, not electrical level, wiring or protective effectiveness.
 */
Status getIo(const DriverSettingsContext& context, const AxisReservation& live,
             const ReadTarget& current, uint64_t nowUs, uint64_t maximumAgeUs,
             IoObservation& output) noexcept;
/** Withdraw a retained MOTION_PARAMETERS observation because a move's own write may reach the drive.
 * Homing setup downloads (6098, 6099:01/02, 609A and 607C) also withdraw HOMING reads.
 * Without this, prepareDriverSettings could report an unchanged candidate as success, with no TX,
 * while the drive holds the move's value. A move owner calls this once per retained context,
 * including a finished settings context's `readback`, for each own download, after queue admission
 * and application preflight and before any possible transmission. Do not transmit if it refuses.
 * The library cannot reach an unlisted copy, so keep one retained context per axis.
 * After retirement getDriver and prepareDriverSettings refuse this context until a fresh read
 * replaces it; its raw values and terminal remain as history. The configuration generation does not
 * move, so the write's own prepared target stays valid.
 * @param[in,out] retained Context to withdraw, on this axis at any generation. EMPTY and other
 * kinds are unchanged, so a caller can pass each of its contexts. Another axis is refused.
 * @param[in] current Actual current route and epochs.
 * @param[in] work Exact admitted download on `current`, at its EDS width: 60FF, 6081, 6083,
 * 6084, 6098, 6099:01, 6099:02, 609A or 607C, which retire, or 607A, which is accepted and
 * retires nothing. Shared ramp writes invalidate the other mode's retained snapshot too.
 * 607C is admitted only by the exact-evidence homing operation; its effect is not
 * inferred here. Anything else is refused.
 * @return OK, or INVALID_CONFIG with ReadError TARGET, ARGUMENT or OVERLAP and nothing changed.
 * Performs no I/O and does not prove the write happened.
 */
Status retireMotionParameters(DriverContext& retained, const ReadTarget& current,
                              const CANOPEN::SdoTransfer& work) noexcept;
} // namespace LICHUAN_C
} // namespace MotorControlCAN
