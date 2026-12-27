/** @file MotionLimits.h
 * @brief Checked CL86-C input and soft-limit evidence, independent of drive commands.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <MotorControlCAN/Axis.h>
#include <MotorControlCAN/profiles/lichuan_c/StopInput.h>

namespace MotorControlCAN {
namespace LICHUAN_C {
/** Current drive limit state. Observed selector 1 alone is never BOUND. */
enum class SoftLimitState : uint8_t {
    UNKNOWN,       ///< Missing, stale, contradictory or unsupported evidence.
    KNOWN_DISABLED, ///< Fresh selector 0 and no soft-limit bits in the monitor.
    BOUND          ///< A qualified post-home selector write tied to an installed host window.
};
/** Optional, same-axis evidence for a future qualified 607D command-coordinate domain. */
struct SoftLimitBinding {
    const DriverSettingsContext* write = nullptr; ///< Retained successful post-home selector 1 write.
    const AxisReference* home = nullptr; ///< Qualified absolute reference installed by that home.
    const AxisConfig* axis = nullptr; ///< Actual current axis with the readback bounds installed.
    bool domainQualified = false; ///< External Q05 evidence. No current shipped record sets it.
};
/** Decoded current input facts. Configuration and effective state are separate observations. */
struct DriveInputFacts {
    StopInputAssignment assignment; ///< Same decoded input assignments used by the stop-input API.
    uint8_t connected = 0; ///< Bit n set when the application declares DIn CONNECTED.
    uint8_t wiringUnknown = 0x7f; ///< Bit n set when DIn wiring is UNKNOWN.
    uint16_t logicalInputs = 0; ///< Raw 2101 effective levels, already after polarity.
    uint32_t digitalInputs = 0; ///< Raw 60FD, with no interpretation.
    bool digitalInputsKnown = false; ///< True when a fresh INPUTS block supplied 60FD.
    ReadWindow levels; ///< Acquisition window of the effective 2101 level.
    ReadWindow digitalLevels; ///< Acquisition window of raw 60FD when present.
};
/** Owned projection of a checked SOFT_LIMITS read. The bounds have no implied coordinate basis. */
struct SoftLimitObservation {
    ReadTarget target; ///< Route, binding, configuration and boot epochs from the read.
    ReadWindow window; ///< Original acquisition window in monotonic microseconds.
    uint16_t selector = UINT16_MAX; ///< Raw 2202, including unknown values.
    int32_t minimum = 0; ///< Raw signed 607D:01.
    int32_t maximum = 0; ///< Raw signed 607D:02.
};
/** Independently reviewed away-start and direction facts scoped to one current target. */
struct LimitDirection {
    ReadTarget target; ///< Same route, binding, configuration and boot as the checked input facts.
    int8_t positiveToward = 0; ///< Native sign toward the positive switch, either -1 or +1.
    bool awayStartQualified = false; ///< True only with both mapping and held-limit away-start evidence.
};
/** Transient preparation policy. Borrowed evidence survives only the preparing call. */
struct MotionLimitOptions {
    const DriveInputFacts* inputs = nullptr; ///< Fresh decoded assignments and declared wiring.
    const DriverContext* softLimits = nullptr; ///< Fresh checked read plan for 2202 and 607D.
    const SoftLimitBinding* bound = nullptr; ///< Optional post-home qualification and installed bounds.
    const LimitDirection* direction = nullptr; ///< Absent by default. Active limits refuse both signs.
    bool inputGuard = true; ///< Set false explicitly to bypass input-limit admission only.
    const SoftLimitObservation* softObservation = nullptr; ///< Owned projection of a checked read.
};
/** Owned observation policy and admission record. No application pointers are retained. */
struct MotionInputAdmission {
    uint8_t limitInputs = 0; ///< Connected terminals assigned either limit function.
    uint8_t stopInputs = 0; ///< Connected terminals assigned stop or emergency stop.
    uint8_t guardedInputs = 0; ///< Limit/stop assignments checked even if declared unconnected.
    uint8_t startBlockedInputs = 0; ///< Effective inputs that forbid starting in the admitted direction.
    bool guardOff = false; ///< True if the caller explicitly disabled the limit admission guard.
    SoftLimitState softLimits = SoftLimitState::UNKNOWN; ///< State established at admission.
    uint64_t earliestUs = 0; ///< Oldest governing evidence before the initial handoff.
};

/** Join checked DI configuration, declared wiring and effective state on one current target.
 * @param[in] configuration Checked IO_INPUT_CONFIGURATION context.
 * @param[in] state Checked current STATE read with MONITORS, optionally INPUTS.
 * @param[in] current Live route, configuration and boot epoch.
 * @param[in] wiring One explicit wiring declaration for each DI0..DI6.
 * @param[in] nowUs Current monotonic microseconds.
 * @param[in] maximumAgeUs Inclusive age cap in microseconds. Zero disables only the age check.
 * @param[out] output Owned copy, unchanged on refusal and disjoint from inputs.
 * @return OK publishes observations, including unknown assignments or wiring. No wire work.
 */
Status getDriveInputFacts(const DriverContext& configuration, const ReadContext& state,
                          const ReadTarget& current, const InputWiring (&wiring)[7],
                          uint64_t nowUs, uint64_t maximumAgeUs, DriveInputFacts& output) noexcept;
/** As getDriveInputFacts with an owned projection from getStopInputs.
 * @param assignment Original checked assignment and acquisition window.
 * @param state Current checked state containing MONITORS, optionally INPUTS.
 * @param current Exact live target. @param wiring Caller declarations for DI0..DI6.
 * @param nowUs Supplied monotonic microseconds.
 * @param maximumAgeUs Inclusive age cap in microseconds. Zero disables only the age check.
 * @param output Owned result, unchanged on refusal and disjoint from inputs.
 * @return OK with the original assignment and fresh raw levels. No wire work.
 */
Status getDriveInputFacts(const StopInputAssignment& assignment, const ReadContext& state,
                          const ReadTarget& current, const InputWiring (&wiring)[7],
                          uint64_t nowUs, uint64_t maximumAgeUs, DriveInputFacts& output) noexcept;
/** Keep a compact owned copy of getDriver's checked SOFT_LIMITS observation.
 * @param observation Successful getDriver result. @param output Unchanged on refusal.
 * @return OK only for the complete SOFT_LIMITS group. Its age and target stay unchanged.
 */
Status getSoftLimitObservation(const DriverObservation& observation, SoftLimitObservation& output) noexcept;
/** Classify drive soft-limit state from current checked observations.
 * @param[in] limits Checked SOFT_LIMITS read.
 * @param[in] state Current checked MONITORS read.
 * @param[in] current Live exact target.
 * @param[in] nowUs Monotonic time in microseconds.
 * @param[in] maximumAgeUs Inclusive age cap in microseconds. Zero disables only the age check.
 * @param[in] bound Optional qualified home, retained write and installed host bounds.
 * @return UNKNOWN on aged or conflicting evidence. BOUND needs independent domain evidence.
 */
SoftLimitState getSoftLimitState(const DriverContext& limits, const ReadContext& state,
                                 const ReadTarget& current, uint64_t nowUs, uint64_t maximumAgeUs,
                                 const SoftLimitBinding* bound = nullptr) noexcept;
/** As getSoftLimitState, with a retained checked projection.
 * @param limits Original checked projection from getSoftLimitObservation.
 * @param state Current checked MONITORS read. @param current Exact live target.
 * @param nowUs Monotonic time in microseconds.
 * @param maximumAgeUs Inclusive age cap in microseconds. Zero disables only the age check.
 * @param bound Optional qualified home, retained write and installed bounds.
 * @return UNKNOWN on aged or conflicting evidence. BOUND needs independent domain evidence.
 */
SoftLimitState getSoftLimitState(const SoftLimitObservation& limits, const ReadContext& state,
                                const ReadTarget& current, uint64_t nowUs, uint64_t maximumAgeUs,
                                const SoftLimitBinding* bound = nullptr) noexcept;
/** Check the fresh start facts and freeze the connected witness masks.
 * @param[in] options Call-only admission policy and evidence.
 * @param[in] state Current checked state read for MONITORS and the effective 2101.
 * @param[in] target Exact target being admitted.
 * @param[in] nowUs Supplied monotonic microseconds.
 * @param[in] maximumAgeUs Inclusive age cap in microseconds. Zero disables only the age check.
 * @param[in] nativeDirection -1 or +1 for a proved native direction, 0 when unknown.
 * @param[in] home True for homing, which requires disabled drive soft limits.
 * @param[out] output Owned record, unchanged on refusal and disjoint from input.
 * @return OK allows preparation only. Errors name the rejected DI where known.
 */
Status checkMotionLimits(const MotionLimitOptions& options, const ReadContext& state,
                         const ReadTarget& target, uint64_t nowUs, uint64_t maximumAgeUs,
                         int8_t nativeDirection, bool home, MotionInputAdmission& output) noexcept;
} // namespace LICHUAN_C
} // namespace MotorControlCAN
