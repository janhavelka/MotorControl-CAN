/** @file DriverSettings.h
 * @brief Finite native settings reads without I/O, allocation or clock access.
 * SPDX-License-Identifier: MIT
 * Upload effects remain unqualified. Contexts own their data; one cooperative
 * caller serializes mutation and retires owner work before reusing a context.
 * No write permission, enabling preamble or physical scale is inferred.
 */
#pragma once
#include <MotorControlCAN/profiles/lichuan_c/Reads.h>

namespace MotorControlCAN {
namespace LICHUAN_C {
/** Native groups; motor technology does not select common coordinate geometry. */
enum class DriverGroup : uint8_t {
    DRIVER,                  ///< 2200 direction selector and 2201 subdivision, raw U16.
    SOFT_LIMITS,             ///< 2202 selector and 607D count/signed native limits.
    MOTION_PARAMETERS,       ///< 6081 U32 rpm and 6083/6084 U32 ramp times in ms.
    IO_INPUT_CONFIGURATION,  ///< 2400 count, input polarity and seven input functions.
    IO_OUTPUT_CONFIGURATION, ///< 2400:0C..0F raw words; output dialect unresolved.
    IO_INPUT_FILTERS,        ///< 2401..2407 raw coefficients, no inferred time unit.
    IO_OUTPUT_COMMAND,       ///< 60FE count/value/mask readback, not electrical levels.
    CONTROL,                 ///< 2500 loop selector and 2501 raw encoder word; getControl.
    TUNING_CURRENT_HOLDING,  ///< 2502..2507; use Tuning.h and getTuning.
    TUNING_FILTER_POSITION,  ///< 2508..250D; use Tuning.h and getTuning.
    TUNING_LOOP_GAINS,       ///< 250E..2519; use Tuning.h and getTuning.
    TUNING_EDS_GAINS,        ///< 251A..2520 raw words; no interpreted gain contract.
    VELOCITY_TARGET, ///< 60FF raw target word; EDS I32 rpm view, not qualified signed motion.
    HOMING,          ///< 607C,6098,6099:00..02,609A raw readback; no home/reference evidence.
    PERSISTENCE,     ///< 2300 raw action word; no durable-completion or rearm evidence.
    POSITION_TARGET, ///< 607A stored pulse word, outside the persistence backup groups.
    HALT_OPTION,     ///< One 605D signed option code, no stop behavior inferred.
    ALARM_RESET,     ///< One reviewed 2301 upload. Sends no reset.
    POSITION_CLEAR   ///< One reviewed 2302 upload. Sends no counter change.
};
/** Concrete caller-owned group lifecycle; terminal history survives until reuse. */
struct DriverContext {
    ReadContext read; ///< Existing owned phase/outcome/status, epochs and evidence.
};
/** Complete raw group; only fields selected by group are meaningful.
 * No observation is normalized to a permitted setting. Unknown selectors,
 * counts, out-of-range speeds/times and contradictory limits remain raw facts.
 */
struct DriverObservation {
    DriverGroup group = DriverGroup::DRIVER; ///< Selects valid fields below.
    ReadTarget target;                       ///< Checked channel/binding/configuration/node epochs.
    uint16_t directionRaw = 0;               ///< DRIVER: 2200, no clockwise convention.
    uint16_t subdivisionRaw = 0;             ///< DRIVER: 2201, no counts/turn inference.
    uint16_t softLimitSelectorRaw = 0;       ///< SOFT_LIMITS: 2202, including unknown 10.
    uint16_t softLimitEntries = 0; ///< SOFT_LIMITS: 607D:00 raw highest subindex, no discovery.
    uint8_t softLimitEntriesWidth =
        0;                         ///< SOFT_LIMITS: actual 607D:00 reply bytes, see CountWidths.
    int32_t minimumNative = 0;     ///< SOFT_LIMITS: 607D:01 coordinate, basis unknown.
    int32_t maximumNative = 0;     ///< SOFT_LIMITS: 607D:02 coordinate, basis unknown.
    uint32_t positionSpeedRpm = 0; ///< MOTION_PARAMETERS: 6081 native U32 rpm.
    uint32_t rampUpTimeMs = 0;     ///< MOTION_PARAMETERS: 6083 ms, not acceleration rate.
    uint32_t rampDownTimeMs = 0;   ///< MOTION_PARAMETERS: 6084 ms, not stop evidence.
    /** VELOCITY_TARGET: 60FF bits viewed as EDS I32 rpm. Manuals also claim U32;
     * this does not resolve Q03, permit reverse/zero commands or prove current speed.
     */
    int32_t velocityTargetRpm = 0;
    int32_t homeOffsetRaw = 0; ///< HOMING: 607C I32; units/sign/application point unqualified.
    uint8_t homeMethodRaw = 0; ///< HOMING: 6098 byte; U8/I8 conflict, no high-bit interpretation.
    uint16_t homeSpeedEntries = 0;   ///< HOMING: 6099:00 raw entry count, never an iteration bound.
    uint8_t homeSpeedEntriesWidth = 0; ///< HOMING: actual 6099:00 reply bytes, see CountWidths.
    uint32_t homeSearchSpeedRpm = 0; ///< HOMING: 6099:01 native U32 rpm, not permission to move.
    uint32_t homeCreepSpeedRpm = 0;  ///< HOMING: 6099:02 U32 rpm; table's "time" is editorial.
    uint32_t homeRampTimeMs = 0;     ///< HOMING: 609A U32 ms, zero/effect unqualified.
    uint16_t persistenceRaw = 0;     ///< PERSISTENCE: 2300 U16, never proof of a completed save/reset.
    bool interpreted = false;        ///< Remains false; no scale/state/enforcement qualification.
    uint8_t fieldCount = 0;          ///< 1..6 fields in source order for the selected driver group.
    ReadProvenance fields[6];        ///< Owned per-object provenance, not an atomic snapshot.
    ReadWindow window;               ///< Conservative acquisition interval/skew of the group.
    /** POSITION_TARGET: 607A signed command pulses, with no inferred absolute/relative
     * basis, acceptance, measured position or motion completion.
     */
    int32_t positionTargetRaw = 0;
    int16_t haltOptionRaw = 0; ///< HALT_OPTION only, 605D I16 code with unqualified meaning.
    uint16_t alarmResetRaw = 0; ///< ALARM_RESET only, 2301 U16. No clear or release evidence.
    uint16_t positionClearRaw = 0; ///< POSITION_CLEAR only, 2302 U16. No edge or reference evidence.
};
/** Prepare a complete group read atomically, without writing settings.
 * @param[out] output Replaced on success only; no overlap with inputs.
 * @param[in] target Explicit usable channel and current binding/configuration/node epochs.
 * @param[in] operation Nonzero identity, unique while prior work can exist.
 * @param[in] nowUs Nonwrapping monotonic microseconds, zero valid.
 * @param[in] deadlineUs Exclusive immutable cutoff, strictly after nowUs.
 * @param[in] options Nonzero queue/response budgets, clamped by the owner. identityWidths stays
 * DECLARED_U16; countWidths may be MEASURED_U16 for SOFT_LIMITS, IO_OUTPUT_COMMAND and HOMING only.
 * @param[in] group One declared finite native group; no 6060 upload or catalogue sweep.
 * ALARM_RESET, POSITION_CLEAR, HALT_OPTION, POSITION_TARGET and PERSISTENCE require the owner's
 * exact one-use upload review even on a confirmed route. All five groups, VELOCITY_TARGET and
 * HOMING remain UNQUALIFIED under Q20. Request only as an explicitly reviewed acquisition.
 * No polling or enable-prerequisite exemption applies.
 * @return OK prepares owned work only; errors preserve output with ReadError detail.
 */
Status prepareDriverRead(DriverContext& output, const ReadTarget& target, uint32_t operation,
                         uint64_t nowUs, uint64_t deadlineUs, const ReadOptions& options,
                         DriverGroup group) noexcept;
/** Yield a copied upload through the existing ordinary service boundary.
 * @param[in] context Prepared driver context, borrowed for this call.
 * @param[in] nowUs Time at least last mutation, before an active deadline.
 * @param[out] output Unchanged on error; terminal success sets ready=false only.
 * @return Local OK is not admission/transmission/confirmation. No overlap with
 * context; repeated inspection is not permission to replay work.
 */
Status nextDriver(const DriverContext& context, uint64_t nowUs, PreparedRead& output) noexcept;
/** Consume a copied sole-owner terminal using the existing advanceRead checks.
 * @param[in,out] context Active driver read; invalid evidence leaves it unchanged.
 * @param[in] evidence Call-only terminal with matching request/epochs/timing; no overlap.
 * @param[in] nowUs Time at least completion/last mutation; deadline wins at equality.
 * @return OK consumes valid evidence including failure; inspect read.outcome,
 * full unsigned abort and unknown effects. No retry or hidden write.
 */
Status advanceDriver(DriverContext& context, const CANOPEN::SdoCompletion& evidence,
                     uint64_t nowUs) noexcept;
/** Settle local waiting after the caller retires separately admitted work.
 * @param[in,out] context Active driver context; history stays retained.
 * @param[in] outcome CANCELLED, DEADLINE or INVALIDATED only, as advanceRead.
 * @param[in] nowUs Nondecreasing supplied time; cutoff wins at equality.
 * @return OK advances the terminal; errors preserve context. No controller
 * retirement, motor stop or undo of possible upload effects is performed.
 */
Status advanceDriver(DriverContext& context, ReadOutcome outcome, uint64_t nowUs) noexcept;
/** Publish one complete current group atomically; partial fields stay historical.
 * @param[in] context Successful non-I/O native group read; I/O groups use getIo.
 * @param[in] current Actual current target/epochs, not obsolete copied provenance.
 * @param[in] nowUs Supplied time at least all retained delivery times.
 * @param[in] maximumAgeUs Inclusive age cap for each earliest observation bound. Zero disables the age guard.
 * @param[out] output Owned raw group, unchanged on failure; no overlap with inputs.
 * @return OK proves acquisition/currentness only, not interpretation or write permission.
 */
Status getDriver(const DriverContext& context, const ReadTarget& current, uint64_t nowUs,
                 uint64_t maximumAgeUs, DriverObservation& output) noexcept;
} // namespace LICHUAN_C
} // namespace MotorControlCAN
