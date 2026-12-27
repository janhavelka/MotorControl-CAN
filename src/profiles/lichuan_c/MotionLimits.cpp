// SPDX-License-Identifier: MIT
#include "ProfileEvidence.h"
#include <MotorControlCAN/profiles/lichuan_c/MotionLimits.h>

namespace MotorControlCAN {
namespace LICHUAN_C {
using namespace Detail;
namespace {
Status limitError(ReadError detail, const char* message) {
    return Status(Err::INVALID_CONFIG, static_cast<int32_t>(detail), message);
}
bool fresh(const ReadWindow& window, uint64_t now, uint64_t age) {
    return now <= uint64_t(INT64_MAX) && window.earliestUs <= window.latestUs &&
           window.latestUs <= now && (!age || now - window.earliestUs <= age);
}
const char* inputAgeMessage(uint8_t affected) {
    static const char* const messages[] = {"DI0 maximumAgeUs exceeded", "DI1 maximumAgeUs exceeded",
        "DI2 maximumAgeUs exceeded", "DI3 maximumAgeUs exceeded", "DI4 maximumAgeUs exceeded",
        "DI5 maximumAgeUs exceeded", "DI6 maximumAgeUs exceeded"};
    for (unsigned i = 0; i < 7; ++i)
        if (affected & (1u << i))
            return messages[i];
    return "input evidence maximumAgeUs exceeded";
}
uint8_t contradictoryInputs(const DriveInputFacts& facts) {
    const StopInputAssignment& a = facts.assignment;
    const uint8_t masks[] = {a.originInputs, a.positiveLimits, a.negativeLimits,
                             a.stopInputs, a.emergencyInputs, a.unknownInputs};
    uint8_t conflicting = uint8_t((facts.connected & facts.wiringUnknown) |
                                  ((facts.connected | facts.wiringUnknown | a.invertedInputs) & 0x80));
    uint8_t seen = 0x80;
    for (uint8_t mask : masks) {
        conflicting = uint8_t(conflicting | (seen & mask));
        seen = uint8_t(seen | mask);
    }
    return conflicting;
}
} // namespace

const char* Detail::inputTerminalMessage(uint8_t mask) noexcept {
    static const char* const messages[] = {
        "DI0 input admission refused", "DI1 input admission refused", "DI2 input admission refused",
        "DI3 input admission refused", "DI4 input admission refused", "DI5 input admission refused",
        "DI6 input admission refused"
    };
    for (unsigned i = 0; i < 7; ++i)
        if (mask & (1u << i))
            return messages[i];
    return "input evidence unavailable";
}

Status getDriveInputFacts(const DriverContext& configuration, const ReadContext& state,
                          const ReadTarget& current, const InputWiring (&wiring)[7],
                          uint64_t now, uint64_t age, DriveInputFacts& output) noexcept {
    if (overlaps(&output, sizeof output, &configuration, sizeof configuration) ||
        overlaps(&output, sizeof output, &state, sizeof state) ||
        overlaps(&output, sizeof output, &current, sizeof current) ||
        overlaps(&output, sizeof output, &wiring, sizeof wiring))
        return limitError(ReadError::OVERLAP, "input facts overlap borrowed inputs");
    IoObservation io;
    Status s = getIo(configuration, current, now, age, io);
    if (!s)
        return s;
    StopInputAssignment assignment;
    s = getStopInputs(io, assignment);
    if (!s)
        return s;
    return getDriveInputFacts(assignment, state, current, wiring, now, age, output);
}

Status getDriveInputFacts(const StopInputAssignment& assignment, const ReadContext& state,
                          const ReadTarget& current, const InputWiring (&wiring)[7],
                          uint64_t now, uint64_t age, DriveInputFacts& output) noexcept {
    if (overlaps(&output, sizeof output, &assignment, sizeof assignment) ||
        overlaps(&output, sizeof output, &state, sizeof state) ||
        overlaps(&output, sizeof output, &current, sizeof current) ||
        overlaps(&output, sizeof output, &wiring, sizeof wiring))
        return limitError(ReadError::OVERLAP, "input facts overlap borrowed inputs");
    if (!sameTarget(assignment.target, current))
        return limitError(ReadError::TARGET, "DI configuration belongs to another epoch");
    DriveInputFacts candidate;
    candidate.assignment = assignment;
    StateObservation monitors;
    const Status s = getDecisionBlock(state, StateBlock::MONITORS, current, now, age, monitors, DECISION_INPUTS);
    if (!s)
        return s;
    candidate.logicalInputs = monitors.logicalInputs;
    const ReadProvenance& inputs = monitors.fields[state.source == ReadSource::TPDO_DECISION ? 0 : 1];
    candidate.levels.earliestUs = inputs.earliestUs;
    candidate.levels.latestUs = inputs.latestUs;
    if (!fresh(candidate.levels, now, 0) || !fresh(assignment.window, now, 0))
        return limitError(ReadError::TIME, "DI configuration or level has an invalid acquisition window");
    if (ageGuardExceeded(candidate.levels.earliestUs, now, age) ||
        ageGuardExceeded(assignment.window.earliestUs, now, age))
        return limitError(ReadError::TIME, "DI configuration or level maximumAgeUs exceeded");
    candidate.levels.skewUs = candidate.levels.latestUs - candidate.levels.earliestUs;
    candidate.wiringUnknown = 0;
    for (unsigned i = 0; i < 7; ++i) {
        if (wiring[i] > InputWiring::CONNECTED)
            return limitError(ReadError::ARGUMENT, inputTerminalMessage(uint8_t(1u << i)));
        if (wiring[i] == InputWiring::UNKNOWN)
            candidate.wiringUnknown = uint8_t(candidate.wiringUnknown | (1u << i));
        if (wiring[i] == InputWiring::CONNECTED)
            candidate.connected = uint8_t(candidate.connected | (1u << i));
    }
    StateObservation rawInputs;
    if (getStateBlock(state, StateBlock::INPUTS, current, now, age, rawInputs)) {
        candidate.digitalInputs = rawInputs.digitalInputs;
        candidate.digitalInputsKnown = true;
        candidate.digitalLevels = rawInputs.window;
    }
    output = candidate;
    return Ok();
}

Status getSoftLimitObservation(const DriverObservation& observation, SoftLimitObservation& output) noexcept {
    if (overlaps(&output, sizeof output, &observation, sizeof observation))
        return limitError(ReadError::OVERLAP, "soft-limit projection overlaps observation");
    if (observation.group != DriverGroup::SOFT_LIMITS || observation.fieldCount != 4 ||
        !observation.target.nodeGeneration)
        return limitError(ReadError::STATE, "complete checked SOFT_LIMITS read required");
    SoftLimitObservation result;
    result.target = observation.target;
    result.window = observation.window;
    result.selector = observation.softLimitSelectorRaw;
    result.minimum = observation.minimumNative;
    result.maximum = observation.maximumNative;
    output = result;
    return Ok();
}

SoftLimitState getSoftLimitState(const DriverContext& limits, const ReadContext& state,
                                const ReadTarget& current, uint64_t now, uint64_t age,
                                const SoftLimitBinding* bound) noexcept {
    DriverObservation observation;
    SoftLimitObservation selector;
    if (!getDriver(limits, current, now, age, observation) ||
        !getSoftLimitObservation(observation, selector))
        return SoftLimitState::UNKNOWN;
    return getSoftLimitState(selector, state, current, now, age, bound);
}

SoftLimitState getSoftLimitState(const SoftLimitObservation& selector, const ReadContext& state,
                                const ReadTarget& current, uint64_t now, uint64_t age,
                                const SoftLimitBinding* bound) noexcept {
    StateObservation monitor;
    if (!sameTarget(selector.target, current) || !fresh(selector.window, now, age) ||
        !getDecisionBlock(state, StateBlock::MONITORS, current, now, age, monitor, DECISION_MONITOR) ||
        (monitor.monitor & (MONITOR_POSITIVE_SOFT_LIMIT | MONITOR_NEGATIVE_SOFT_LIMIT)))
        return SoftLimitState::UNKNOWN;
    if (selector.selector == 0)
        return SoftLimitState::KNOWN_DISABLED;
    if (selector.selector != 1 || selector.minimum >= selector.maximum ||
        !bound || !bound->domainQualified ||
        !bound->write || !bound->home || !bound->axis ||
        !(monitor.monitor & MONITOR_HOMING_COMPLETE) || (monitor.monitor & MONITOR_RELEASED))
        return SoftLimitState::UNKNOWN;
    const AxisConfig& axis = *bound->axis;
    const AxisReference& home = *bound->home;
    const DriverSettingsContext& write = *bound->write;
    if (!sameBinding(axis.binding, current.channel.binding) || !validateAxisConfig(axis) ||
        !axis.softLimitsKnown || axis.softMinimum != selector.minimum ||
        axis.softMaximum != selector.maximum || !home.nativeKnown || !home.stationary || !home.idle ||
        home.source != ScaleSource::QUALIFIED || home.basis != RelativeBasis::ACTUAL ||
        home.referenceGeneration != axis.referenceGeneration || !sameBinding(home.binding, axis.binding) ||
        home.observedUs > write.startedUs)
        return SoftLimitState::UNKNOWN;

    // The single acknowledged selector write must explain the current configuration epoch.
    ReadTarget after = write.reservation.target;
    if (!validReservation(write.reservation) || after.channel.binding.configurationGeneration == UINT32_MAX)
        return SoftLimitState::UNKNOWN;
    ++after.channel.binding.configurationGeneration;
    if (!sameTarget(after, current) || write.reservation.acquiredUs > write.startedUs ||
        write.readback.read.operation != write.operation || write.outcome != ReadOutcome::SUCCESS ||
        !write.status || write.uncertain || write.transmissionNoted ||
        write.changed != 1u || write.confirmed != 1u || write.requested[0] != 1u ||
        !write.effectsPossible || write.acknowledgedUs[0] < write.startedUs ||
        write.servicedUs >= write.deadlineUs || write.servicedUs > now)
        return SoftLimitState::UNKNOWN;

    // Compare the entire retained image before using either of the later observations.
    DriverObservation confirmed;
    if (!getDriver(write, write.reservation, current, write.servicedUs, UINT64_MAX, confirmed) ||
        confirmed.group != DriverGroup::SOFT_LIMITS || confirmed.softLimitSelectorRaw != 1 ||
        write.requested[1] != confirmed.softLimitEntries ||
        write.requested[2] != uint32_t(confirmed.minimumNative) ||
        write.requested[3] != uint32_t(confirmed.maximumNative) ||
        confirmed.window.earliestUs < write.acknowledgedUs[0] ||
        confirmed.minimumNative != selector.minimum || confirmed.maximumNative != selector.maximum ||
        selector.window.earliestUs < confirmed.window.latestUs ||
        monitor.window.earliestUs < confirmed.window.latestUs)
        return SoftLimitState::UNKNOWN;
    return SoftLimitState::BOUND;
}

Status checkMotionLimits(const MotionLimitOptions& options, const ReadContext& state,
                         const ReadTarget& target, uint64_t now, uint64_t age,
                         int8_t nativeDirection, bool home, MotionInputAdmission& output) noexcept {
    if (overlaps(&output, sizeof output, &options, sizeof options) ||
        overlaps(&output, sizeof output, &state, sizeof state) ||
        overlaps(&output, sizeof output, &target, sizeof target) ||
        (options.inputs && overlaps(&output, sizeof output, options.inputs, sizeof *options.inputs)) ||
        (options.softLimits && overlaps(&output, sizeof output, options.softLimits, sizeof *options.softLimits)) ||
        (options.softObservation && overlaps(&output, sizeof output, options.softObservation,
                                             sizeof *options.softObservation)) ||
        (options.direction && overlaps(&output, sizeof output, options.direction, sizeof *options.direction)) ||
        (options.bound && overlaps(&output, sizeof output, options.bound, sizeof *options.bound)))
        return limitError(ReadError::OVERLAP, "limit admission overlaps borrowed inputs");
    MotionInputAdmission candidate;
    candidate.guardOff = !options.inputGuard && !home;
    if (nativeDirection < -1 || nativeDirection > 1 ||
        (options.softLimits && options.softObservation))
        return limitError(ReadError::ARGUMENT, "invalid limit direction or age");
    if (options.inputs) {
        const auto& inputs = *options.inputs;
        const auto& assignment = inputs.assignment;
        if (const uint8_t conflicting = contradictoryInputs(inputs))
            return limitError(ReadError::VALUE, inputTerminalMessage(conflicting));
        const uint8_t limits = uint8_t(assignment.positiveLimits | assignment.negativeLimits);
        const uint8_t stops = uint8_t(assignment.stopInputs | assignment.emergencyInputs);
        const uint8_t guarded = uint8_t(stops | (candidate.guardOff ? 0 : limits));
        if (!sameTarget(assignment.target, target))
            return limitError(ReadError::TARGET, inputTerminalMessage(guarded));
        if (!fresh(assignment.window, now, 0) || !fresh(inputs.levels, now, 0))
            return limitError(ReadError::TIME, inputTerminalMessage(guarded));
        if (ageGuardExceeded(assignment.window.earliestUs, now, age) ||
            ageGuardExceeded(inputs.levels.earliestUs, now, age))
            return limitError(ReadError::TIME, inputAgeMessage(guarded));
        uint8_t refused = uint8_t(inputs.wiringUnknown & guarded);
        refused = uint8_t(refused | assignment.unknownInputs);
        StateObservation monitor;
        if (!getDecisionBlock(state, StateBlock::MONITORS, target, now, age, monitor, DECISION_INPUTS))
            return limitError(ReadError::TIME, inputTerminalMessage(guarded));
        const uint16_t levels = uint16_t(inputs.logicalInputs | monitor.logicalInputs);
        uint8_t blockedLimits = candidate.guardOff ? 0 : limits;
        if (blockedLimits && !home && options.direction && options.direction->awayStartQualified &&
            sameTarget(target, options.direction->target) &&
            (options.direction->positiveToward == 1 || options.direction->positiveToward == -1) &&
            nativeDirection)
            blockedLimits = nativeDirection == options.direction->positiveToward
                                ? assignment.positiveLimits : assignment.negativeLimits;
        candidate.startBlockedInputs = uint8_t(stops | blockedLimits);
        refused = uint8_t(refused | (levels & candidate.startBlockedInputs));
        if (refused)
            return limitError(ReadError::VALUE, inputTerminalMessage(refused));
        candidate.limitInputs = uint8_t(limits & inputs.connected);
        candidate.stopInputs = uint8_t(stops & inputs.connected);
        candidate.guardedInputs = guarded;
        candidate.earliestUs = assignment.window.earliestUs < inputs.levels.earliestUs
                                   ? assignment.window.earliestUs : inputs.levels.earliestUs;
    } else {
        return limitError(ReadError::STATE, "fresh DI assignments and effective levels required");
    }
    SoftLimitObservation projected;
    const SoftLimitObservation* soft = options.softObservation;
    if (options.softLimits) {
        DriverObservation read;
        const Status status = getDriver(*options.softLimits, target, now, age, read);
        if (!status && status.detail == int32_t(ReadError::TIME))
            return status;
        if (status && getSoftLimitObservation(read, projected))
            soft = &projected;
    }
    if (soft) {
        if (sameTarget(soft->target, target) && fresh(soft->window, now, 0) &&
            ageGuardExceeded(soft->window.earliestUs, now, age))
            return limitError(ReadError::TIME, "soft-limit configuration maximumAgeUs exceeded");
        candidate.softLimits = getSoftLimitState(*soft, state, target, now, age, options.bound);
        if (soft->window.earliestUs < candidate.earliestUs)
            candidate.earliestUs = soft->window.earliestUs;
    }
    if (candidate.softLimits == SoftLimitState::UNKNOWN ||
        (home && candidate.softLimits != SoftLimitState::KNOWN_DISABLED))
        return limitError(ReadError::STATE, "drive soft limits are unknown or unavailable for this start");
    output = candidate;
    return Ok();
}
} // namespace LICHUAN_C
} // namespace MotorControlCAN
