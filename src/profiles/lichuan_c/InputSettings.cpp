// SPDX-License-Identifier: MIT
#include "ProfileEvidence.h"
#include <MotorControlCAN/profiles/lichuan_c/InputSettings.h>

namespace MotorControlCAN {
namespace LICHUAN_C {
using namespace Detail;
namespace {
Status error(ReadError detail, const char* message) noexcept {
    return Status(Err::INVALID_CONFIG, static_cast<int32_t>(detail), message);
}
bool editable(InputFunction function) noexcept {
    const uint16_t code = static_cast<uint16_t>(function);
    return code <= 3 || (code >= 7 && code <= 13);
}
bool inverted(const IoSettings& image, unsigned input) noexcept {
    return (image.invertedInputs & (1u << input)) != 0;
}
bool validImage(const IoSettings& image) noexcept {
    if (image.invertedInputs & ~INPUT_POLARITY_BITS)
        return false;
    for (unsigned i = 0; i < 7; ++i)
        if (static_cast<uint16_t>(image.functions[i]) > 13 ||
            (inverted(image, i) && image.functions[i] != InputFunction::UNDEFINED))
            return false;
    return true;
}
bool validSnapshot(const InputSettingsSnapshot& snapshot) noexcept {
    const ReadTarget& captured = snapshot.capturedTarget;
    const ReadTarget& current = snapshot.currentTarget;
    ReadTarget originalEpoch = current;
    originalEpoch.channel.binding.configurationGeneration =
        captured.channel.binding.configurationGeneration;
    if (!captured.nodeGeneration || !CANOPEN::validateSdoChannel(captured.channel) ||
        !sameTarget(captured, originalEpoch) ||
        current.channel.binding.configurationGeneration < originalEpoch.channel.binding.configurationGeneration ||
        snapshot.window.earliestUs > snapshot.window.latestUs ||
        (snapshot.reservedPolarity & INPUT_POLARITY_BITS) ||
        !validImage(snapshot.original) || !validImage(snapshot.confirmed))
        return false;
    for (unsigned i = 0; i < 7; ++i) {
        const InputFunction original = snapshot.original.functions[i];
        const InputFunction confirmed = snapshot.confirmed.functions[i];
        if ((i < 3 || !editable(original) || !editable(confirmed)) &&
            (original != confirmed || inverted(snapshot.original, i) != inverted(snapshot.confirmed, i)))
            return false;
    }
    return true;
}
bool matches(const IoObservation& observed, const InputSettingsSnapshot& snapshot,
             const IoSettings& expected) noexcept {
    if (observed.group != DriverGroup::IO_INPUT_CONFIGURATION || observed.ioEntries != snapshot.entries ||
        observed.inputPolarityRaw != (snapshot.reservedPolarity | expected.invertedInputs))
        return false;
    for (unsigned i = 0; i < 7; ++i)
        if (observed.inputFunctionRaw[i] != static_cast<uint16_t>(expected.functions[i]))
            return false;
    return true;
}
bool matchesRequest(const DriverSettingsContext& terminal,
                    const InputSettingsSnapshot& snapshot) noexcept {
    if (terminal.readback.read.kind != ReadKind::IO_INPUT_CONFIGURATION ||
        terminal.requested[0] != snapshot.entries ||
        terminal.requested[1] != (snapshot.reservedPolarity | snapshot.pending.invertedInputs))
        return false;
    for (unsigned i = 0; i < 7; ++i)
        if (terminal.requested[i + 2] != static_cast<uint16_t>(snapshot.pending.functions[i]))
            return false;
    return true;
}
} // namespace

Status captureInputSettings(const DriverContext& prior, const ReadTarget& current,
                            uint64_t now, uint64_t age, InputSettingsSnapshot& output) noexcept {
    if (overlaps(&output, sizeof output, &current, sizeof current) ||
        overlaps(&output, sizeof output, &prior, sizeof prior))
        return error(ReadError::OVERLAP, "input snapshot overlaps input");
    IoObservation observed;
    const Status status = getIo(prior, current, now, age, observed);
    if (!status)
        return status;
    if (observed.group != DriverGroup::IO_INPUT_CONFIGURATION)
        return error(ReadError::STATE, "complete input configuration required");
    InputSettingsSnapshot snapshot;
    snapshot.capturedTarget = snapshot.currentTarget = current;
    snapshot.window = observed.window;
    snapshot.entries = observed.ioEntries;
    snapshot.reservedPolarity = uint16_t(observed.inputPolarityRaw & ~INPUT_POLARITY_BITS);
    snapshot.original.invertedInputs = uint16_t(observed.inputPolarityRaw & INPUT_POLARITY_BITS);
    for (unsigned i = 0; i < 7; ++i)
        snapshot.original.functions[i] = observed.inputFunctions[i];
    if (!validImage(snapshot.original))
        return error(ReadError::VALUE, "input configuration cannot be restored under the unattended policy");
    snapshot.confirmed = snapshot.original;
    output = snapshot;
    return Ok();
}

Status checkInputSettings(const InputSettingsSnapshot& snapshot, const DriverContext& prior,
                          const ReadTarget& current, uint64_t now, uint64_t age) noexcept {
    if (!validSnapshot(snapshot) || snapshot.operation || snapshot.uncertain)
        return error(ReadError::STATE, "input edit needs a confirmed snapshot");
    if (!sameTarget(snapshot.currentTarget, current))
        return error(ReadError::TARGET, "input snapshot target or generation changed");
    IoObservation observed;
    const Status read = getIo(prior, current, now, age, observed);
    if (!read)
        return read;
    if (observed.window.earliestUs < snapshot.window.earliestUs ||
        observed.window.latestUs < snapshot.window.latestUs)
        return error(ReadError::TIME, "input edit read predates the captured configuration");
    if (!matches(observed, snapshot, snapshot.confirmed))
        return error(ReadError::VALUE, "input configuration differs from the confirmed snapshot");
    return Ok();
}

Status nextInputRestore(const InputSettingsSnapshot& snapshot, InputEdit& output,
                        bool& changed) noexcept {
    if (overlaps(&output, sizeof output, &snapshot, sizeof snapshot) ||
        overlaps(&changed, sizeof changed, &snapshot, sizeof snapshot) ||
        overlaps(&output, sizeof output, &changed, sizeof changed))
        return error(ReadError::OVERLAP, "input restore output overlaps input");
    if (!validSnapshot(snapshot) || snapshot.operation || snapshot.uncertain)
        return error(ReadError::STATE, "input restore needs a confirmed snapshot");
    for (uint8_t input = 3; input < 7; ++input) {
        const InputFunction current = snapshot.confirmed.functions[input];
        const InputFunction original = snapshot.original.functions[input];
        const bool currentInverted = inverted(snapshot.confirmed, input);
        const bool originalInverted = inverted(snapshot.original, input);
        InputEdit edit;
        edit.input = input;
        if (currentInverted != originalInverted) {
            if (current == InputFunction::UNDEFINED) {
                edit.kind = InputEditKind::POLARITY;
                edit.value = originalInverted ? 1 : 0;
            } else {
                // Restore an inverted undefined terminal only after freeing its function.
                edit.value = uint16_t(InputFunction::UNDEFINED);
            }
        } else if (current != original) {
            edit.value = static_cast<uint16_t>(original);
        } else {
            continue;
        }
        output = edit;
        changed = true;
        return Ok();
    }
    changed = false;
    return Ok();
}

Status prepareInputEdit(InputSettingsSnapshot& snapshot, DriverSettingsContext& output,
                        const AxisReservation& live, const ReadTarget& current,
                        const DriverContext& prior, const ReadContext& state, const InputEdit& edit,
                        uint32_t operation, uint64_t now, uint64_t deadline,
                        const ReadOptions& options, uint64_t age) noexcept {
    if (overlaps(&snapshot, sizeof snapshot, &output, sizeof output) ||
        overlaps(&snapshot, sizeof snapshot, &live, sizeof live) ||
        overlaps(&snapshot, sizeof snapshot, &current, sizeof current) ||
        overlaps(&snapshot, sizeof snapshot, &prior, sizeof prior) ||
        overlaps(&snapshot, sizeof snapshot, &state, sizeof state) ||
        overlaps(&snapshot, sizeof snapshot, &edit, sizeof edit) ||
        overlaps(&snapshot, sizeof snapshot, &options, sizeof options) ||
        overlaps(&output, sizeof output, &edit, sizeof edit))
        return error(ReadError::OVERLAP, "input edit overlaps input");
    if (edit.input < 3 || edit.input > 6 || edit.kind > InputEditKind::POLARITY)
        return error(ReadError::ARGUMENT, "input edit requires DI3..DI6 and one field");
    if (live.model != SettingsModel::CL86_C)
        return error(ReadError::TARGET, "unattended input edits require a selected CL86-C");
    const Status read = checkInputSettings(snapshot, prior, current, now, age);
    if (!read)
        return read;

    IoSettings candidate = snapshot.confirmed;
    const unsigned input = edit.input;
    if (edit.kind == InputEditKind::FUNCTION) {
        const auto requested = static_cast<InputFunction>(edit.value);
        if (inverted(candidate, input) || !editable(candidate.functions[input]) || !editable(requested))
            return error(ReadError::VALUE, "function edit requires zero polarity and allowed assignments");
        if (requested != candidate.functions[input]) {
            StateObservation monitor;
            const Status levels = getStateBlock(state, StateBlock::MONITORS, current, now, age, monitor);
            if (!levels)
                return levels;
            if (monitor.logicalInputs & (1u << input))
                return error(ReadError::VALUE, inputTerminalMessage(uint8_t(1u << input)));
        }
        candidate.functions[input] = requested;
    } else {
        if (edit.value > 1 || candidate.functions[input] != InputFunction::UNDEFINED)
            return error(ReadError::VALUE, "polarity edit requires an undefined terminal and a bit value");
        const uint16_t bit = uint16_t(1u << input);
        candidate.invertedInputs = uint16_t((candidate.invertedInputs & ~bit) | (edit.value ? bit : 0));
    }
    const Status prepared = prepareIoSettings(output, live, current, prior, state, candidate, operation,
                                              now, deadline, options, age);
    if (!prepared)
        return prepared;
    snapshot.pending = candidate;
    snapshot.reservation = live;
    snapshot.operation = operation;
    snapshot.changed = output.changed;
    snapshot.preparedUs = now;
    return Ok();
}

Status advanceInputSettings(InputSettingsSnapshot& snapshot, const DriverSettingsContext& terminal,
                            const AxisReservation& live, const ReadTarget& current,
                            uint64_t now, uint64_t age) noexcept {
    if (overlaps(&snapshot, sizeof snapshot, &terminal, sizeof terminal) ||
        overlaps(&snapshot, sizeof snapshot, &live, sizeof live) ||
        overlaps(&snapshot, sizeof snapshot, &current, sizeof current))
        return error(ReadError::OVERLAP, "input edit terminal overlaps input");
    if (!validSnapshot(snapshot) || !snapshot.operation || snapshot.uncertain || !age ||
        (terminal.state != SettingsState::SUCCEEDED && terminal.state != SettingsState::FAILED))
        return error(ReadError::STATE, "pending input edit needs a retained terminal");
    if (terminal.operation != snapshot.operation || terminal.changed != snapshot.changed ||
        terminal.startedUs != snapshot.preparedUs || terminal.servicedUs < snapshot.preparedUs ||
        terminal.servicedUs > now ||
        (terminal.confirmed & ~terminal.changed) || !matchesRequest(terminal, snapshot))
        return error(ReadError::CORRELATION, "settings terminal does not match the pending input edit");
    ReadTarget expected = snapshot.currentTarget;
    if (terminal.effectsPossible) {
        if (!snapshot.changed || expected.channel.binding.configurationGeneration == UINT32_MAX)
            return error(ReadError::CORRELATION, "input edit effect does not match the pending change");
        ++expected.channel.binding.configurationGeneration;
    }
    if (!sameReservation(live, snapshot.reservation) || !sameReservation(live, terminal.reservation) ||
        !sameTarget(expected, current))
        return error(ReadError::TARGET, "input edit terminal target or generation changed");

    if (terminal.state == SettingsState::SUCCEEDED) {
        if (terminal.outcome != ReadOutcome::SUCCESS || terminal.confirmed != snapshot.changed ||
            terminal.effectsPossible != bool(snapshot.changed) || terminal.uncertain)
            return error(ReadError::CORRELATION, "inconsistent successful input edit terminal");
        IoObservation readback;
        const Status status = getIo(terminal, live, current, now, age, readback);
        if (!status)
            return status;
        if (!matches(readback, snapshot, snapshot.pending))
            return error(ReadError::VALUE, "input edit readback differs from the pending image");
        snapshot.confirmed = snapshot.pending;
        snapshot.currentTarget = current;
    } else {
        snapshot.uncertain = terminal.effectsPossible || terminal.uncertain;
    }
    snapshot.operation = 0;
    snapshot.reservation = AxisReservation();
    snapshot.changed = 0;
    snapshot.preparedUs = 0;
    return Ok();
}
} // namespace LICHUAN_C
} // namespace MotorControlCAN
