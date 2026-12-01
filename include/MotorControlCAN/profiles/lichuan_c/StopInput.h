/** @file StopInput.h
 * @brief A drive DI assigned to stop (5) or emergency stop (6): candidate, assignment and level reads.
 * SPDX-License-Identifier: MIT
 *
 * These functions are pure: no I/O, clock, allocation or retry. A stop input reaches the drive only
 * through prepareIoSettings, the explicit, volatile DI write with its full readback; nothing here
 * runs at startup, selection, probe or recovery. Assignment, polarity, the 2101 logical level and the
 * physical wiring are separate facts, and none of them says what the drive does when the input
 * becomes effective: the reaction to function 5 or 6 (ramp, final state, alarm, what running again
 * needs) is undocumented and unmeasured (backlog M15). Nothing here is safety-rated; a certified
 * emergency stop removes motor power by machine design. The MCU side of a wired stop line (pins,
 * watchdog pulse) belongs to the application; see docs/host_loss.md and examples/common/StopLine.h.
 */
#pragma once
#include <MotorControlCAN/profiles/lichuan_c/Settings.h>
#include <MotorControlCAN/profiles/lichuan_c/State.h>

namespace MotorControlCAN {
namespace LICHUAN_C {
/** Number of documented 86C DI terminals, DI0..DI6 (EN86/ZH86 p8). */
constexpr uint8_t STOP_INPUT_TERMINALS = 7;
/** One drive DI to hold the stop or emergency-stop function. Defaults are invalid until set.
 *
 * Polarity (`2400:01` bit `input`, "effective level of DI terminal", EN86 p8; "level reversal",
 * EN86 p18): measured once (node 1, DI3, one firmware, 2026-11-04, docs/io_settings.md), a set bit
 * made the open, unwired terminal read effective in 2101. An optocoupler output that does not
 * conduct leaves the terminal open, so `inverted = true` is the fail-safe candidate for a line that
 * is energized to run: a dark line, a broken wire or a lost supply reads as stop. That a set bit
 * means the same on every terminal and firmware, and how DICOM wiring (EN86/ZH86 p7) changes it, is
 * inferred; the prompt 62 trials measure it.
 */
struct StopInput {
    uint8_t input = 0xff; ///< DI index 0..6 (2400:02..08).
    InputFunction function = InputFunction::UNKNOWN; ///< STOP (5) or EMERGENCY_STOP (6) only.
    bool inverted = false; ///< Requested 2400:01 bit for this terminal; true is the fail-safe candidate.
};
/** Build the complete DI candidate that assigns one stop input and keeps every other terminal.
 * @param[in] fresh Current IO_INPUT_CONFIGURATION observation from getIo (2400:00..08), the same one
 * later passed to prepareIoSettings as `prior`, so the candidate cannot rest on an older read.
 * @param[in] request Terminal, function 5 or 6 and polarity bit.
 * @param[out] output Complete IoSettings: the six other functions and polarity bits copied from
 * `fresh`, this terminal's function and bit replaced. Unchanged on failure; must not overlap inputs.
 * @return OK, or INVALID_CONFIG with ReadError:
 * ARGUMENT for a terminal outside 0..6 or a function other than STOP or EMERGENCY_STOP;
 * STATE for another group, an incomplete observation or one without a node epoch;
 * VALUE when any terminal holds an undocumented code (prepareIoSettings cannot carry it), or when
 * the chosen terminal holds origin, a limit or enable (1..4): reassigning it would silently drop that
 * function, so the application frees the terminal with its own explicit DI write first (project
 * policy, not a vendor rule); OVERLAP for aliased storage.
 * No uniqueness rule: two terminals may hold stop functions. prepareIoSettings writes changed fields
 * in ascending subindex order, so the polarity bit lands before the function code: on an unwired
 * terminal with the fail-safe bit the stop becomes effective as soon as the function lands.
 */
Status prepareStopInput(const IoObservation& fresh, const StopInput& request,
                        IoSettings& output) noexcept;
/** Stop and emergency-stop terminals decoded from one input-configuration observation. */
struct StopInputAssignment {
    ReadTarget target;         ///< Route, binding, configuration and node epochs of the observation.
    uint8_t stopInputs = 0;    ///< Bit n: DIn holds STOP (5).
    uint8_t emergencyInputs = 0; ///< Bit n: DIn holds EMERGENCY_STOP (6).
    uint8_t invertedInputs = 0;  ///< Bit n: 2400:01 bit n set, for every terminal.
    uint8_t unknownInputs = 0;   ///< Bit n: DIn holds an undocumented code; its meaning is unknown.
    ReadWindow window;           ///< The observation's acquisition interval.
    uint8_t originInputs = 0;    ///< Bit n: DIn holds ORIGIN (1).
    uint8_t positiveLimits = 0;  ///< Bit n: DIn holds POSITIVE_LIMIT (2).
    uint8_t negativeLimits = 0;  ///< Bit n: DIn holds NEGATIVE_LIMIT (3).
    uint16_t rawFunctions[7] = {}; ///< Raw 2400:02..08 including unknown assignments.
};
/** Decode the stop terminals of a current input-configuration observation.
 * @param[in] fresh Observation from getIo, group IO_INPUT_CONFIGURATION, complete.
 * @param[out] output Unchanged on failure; must not overlap `fresh`.
 * @return OK, or INVALID_CONFIG with ReadError STATE (wrong group, incomplete, no node epoch) or
 * OVERLAP. A terminal with function 5 or 6 is an assignment, not wiring or an effective stop.
 * An application sets Capabilities::stopInput from a nonzero stopInputs | emergencyInputs here and
 * withdraws it at boot-up, rebinding or any configuration change.
 */
Status getStopInputs(const IoObservation& fresh, StopInputAssignment& output) noexcept;
/** Logical levels of the assigned stop terminals, from 2101. */
struct StopInputLevels {
    ReadTarget target;           ///< Shared target of the assignment and the state read.
    uint8_t assigned = 0;        ///< stopInputs | emergencyInputs of the assignment.
    uint8_t emergencyInputs = 0; ///< Subset holding EMERGENCY_STOP.
    /** Bit n: DIn is assigned and 2101 bit n reads 1, "effective input level" (EN86 p17): the drive
     * reports the stop input as asserted. 2101 is a logical level after the polarity bit, by its label
     * and one measurement (DI3); terminal Xn of 2101 is DIn of 2400 by the shared numbering, measured
     * for n = 3 only. Whether the drive stopped, and how, is not shown here. */
    uint8_t effective = 0;
    uint16_t logicalInputs = 0;  ///< Entire 2101 word, unassigned and undocumented bits included.
    uint64_t earliestUs = 0;     ///< Earliest bound of the 2101 read.
    uint64_t latestUs = 0;       ///< Latest bound of the 2101 read.
};
/** Join an assignment with the 2101 word of a state read on the same target.
 * @param[in] assignment Result of getStopInputs.
 * @param[in] state Result of getStateInterpretation; its 2101 field must be present.
 * @param[in] nowUs Supplied nonwrapping microseconds, at least the 2101 read's latest bound.
 * @param[in] maximumAgeUs Nonzero inclusive age bound on the 2101 read's earliest bound.
 * @param[out] output Unchanged on failure; must not overlap inputs.
 * @return OK, or INVALID_CONFIG with ReadError TARGET when the route, binding, configuration or node
 * epoch differs (a DI write or a reboot between the reads), STATE when 2101 is missing, TIME for a
 * future or older read, ARGUMENT for a zero age bound, OVERLAP for aliased storage.
 */
Status getStopInputLevels(const StopInputAssignment& assignment, const StateInterpretation& state,
                          uint64_t nowUs, uint64_t maximumAgeUs, StopInputLevels& output) noexcept;
} // namespace LICHUAN_C
} // namespace MotorControlCAN
