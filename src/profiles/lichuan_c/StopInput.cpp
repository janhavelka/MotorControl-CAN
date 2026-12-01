// SPDX-License-Identifier: MIT
#include "ProfileEvidence.h"
#include <MotorControlCAN/profiles/lichuan_c/StopInput.h>

namespace MotorControlCAN {
namespace LICHUAN_C {
using namespace Detail;
namespace {
Status error(ReadError detail, const char* message) {
    return Status(Err::INVALID_CONFIG, static_cast<int32_t>(detail), message);
}
// The shape getIo publishes for this group: nine fields, a node epoch, documented labels.
bool inputConfiguration(const IoObservation& o) {
    return o.group == DriverGroup::IO_INPUT_CONFIGURATION && o.fieldCount == 9 &&
           o.target.nodeGeneration;
}
bool documented(uint16_t code) {
    return code <= 13;
}
} // namespace

Status prepareStopInput(const IoObservation& fresh, const StopInput& request,
                        IoSettings& output) noexcept {
    if (overlaps(&output, sizeof output, &fresh, sizeof fresh) ||
        overlaps(&output, sizeof output, &request, sizeof request))
        return error(ReadError::OVERLAP, "stop input candidate overlaps input");
    if (request.input >= STOP_INPUT_TERMINALS ||
        (request.function != InputFunction::STOP &&
         request.function != InputFunction::EMERGENCY_STOP))
        return error(ReadError::ARGUMENT, "stop input needs DI 0..6 and function 5 or 6");
    if (!inputConfiguration(fresh))
        return error(ReadError::STATE, "complete current input configuration required");
    for (unsigned i = 0; i < STOP_INPUT_TERMINALS; ++i)
        if (!documented(fresh.inputFunctionRaw[i]))
            return error(ReadError::VALUE, "a terminal holds an undocumented function code");
    const uint16_t held = fresh.inputFunctionRaw[request.input];
    // Origin, limits and enable (1..4) would be dropped silently; the application frees the terminal
    // with its own explicit write first. Project policy: no source orders this.
    if (held >= 1 && held <= 4)
        return error(ReadError::VALUE, "terminal holds origin, a limit or enable");
    IoSettings candidate;
    for (unsigned i = 0; i < STOP_INPUT_TERMINALS; ++i)
        candidate.functions[i] = static_cast<InputFunction>(fresh.inputFunctionRaw[i]);
    candidate.functions[request.input] = request.function;
    const uint16_t bit = uint16_t(1u << request.input);
    candidate.invertedInputs = uint16_t(fresh.inputPolarityRaw & INPUT_POLARITY_BITS & ~bit);
    if (request.inverted)
        candidate.invertedInputs = uint16_t(candidate.invertedInputs | bit);
    output = candidate;
    return Ok();
}

Status getStopInputs(const IoObservation& fresh, StopInputAssignment& output) noexcept {
    if (overlaps(&output, sizeof output, &fresh, sizeof fresh))
        return error(ReadError::OVERLAP, "stop input assignment overlaps input");
    if (!inputConfiguration(fresh))
        return error(ReadError::STATE, "complete current input configuration required");
    StopInputAssignment result;
    result.target = fresh.target;
    result.window = fresh.window;
    for (unsigned i = 0; i < STOP_INPUT_TERMINALS; ++i) {
        const uint8_t bit = uint8_t(1u << i);
        const uint16_t code = fresh.inputFunctionRaw[i];
        result.rawFunctions[i] = code;
        if (code == uint16_t(InputFunction::STOP))
            result.stopInputs = uint8_t(result.stopInputs | bit);
        else if (code == uint16_t(InputFunction::EMERGENCY_STOP))
            result.emergencyInputs = uint8_t(result.emergencyInputs | bit);
        else if (code == 1)
            result.originInputs = uint8_t(result.originInputs | bit);
        else if (code == 2)
            result.positiveLimits = uint8_t(result.positiveLimits | bit);
        else if (code == 3)
            result.negativeLimits = uint8_t(result.negativeLimits | bit);
        else if (!documented(code))
            result.unknownInputs = uint8_t(result.unknownInputs | bit);
        if (fresh.inputPolarityRaw & bit)
            result.invertedInputs = uint8_t(result.invertedInputs | bit);
    }
    output = result;
    return Ok();
}

Status getStopInputLevels(const StopInputAssignment& assignment, const StateInterpretation& state,
                          uint64_t now, uint64_t maximumAge, StopInputLevels& output) noexcept {
    if (overlaps(&output, sizeof output, &assignment, sizeof assignment) ||
        overlaps(&output, sizeof output, &state, sizeof state))
        return error(ReadError::OVERLAP, "stop input levels overlap input");
    if (!maximumAge)
        return error(ReadError::ARGUMENT, "nonzero age bound required");
    if (!assignment.target.nodeGeneration || !sameTarget(assignment.target, state.target))
        return error(ReadError::TARGET, "assignment and state read name different epochs");
    const ReadProvenance& inputs = state.fields[3]; // Order 6041, 6061, 2100, 2101, 2102.
    if (inputs.index != 0x2101 || inputs.subindex || inputs.nodeGeneration != state.target.nodeGeneration)
        return error(ReadError::STATE, "state read has no 2101 field");
    if (inputs.earliestUs > inputs.latestUs || now < inputs.latestUs ||
        now - inputs.earliestUs > maximumAge)
        return error(ReadError::TIME, "2101 read is in the future or too old");
    StopInputLevels result;
    result.target = assignment.target;
    result.assigned = uint8_t(assignment.stopInputs | assignment.emergencyInputs);
    result.emergencyInputs = assignment.emergencyInputs;
    result.logicalInputs = state.logicalInputs;
    result.effective = uint8_t(state.logicalInputs & result.assigned);
    result.earliestUs = inputs.earliestUs;
    result.latestUs = inputs.latestUs;
    output = result;
    return Ok();
}
} // namespace LICHUAN_C
} // namespace MotorControlCAN
