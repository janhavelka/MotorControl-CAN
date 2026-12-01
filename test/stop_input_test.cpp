// SPDX-License-Identifier: MIT
// Prompt 62: stop-input candidate, assignment decoding and the capability fact, on literal
// observations. settings_write_test drives the same candidate through the real DI write path.
#include <MotorControlCAN/Capabilities.h>
#include <MotorControlCAN/profiles/lichuan_c/StopInput.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace M = MotorControlCAN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace {
unsigned checks = 0;
#define CHECK(condition)                                                                           \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(condition)) {                                                                        \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                   \
            std::abort();                                                                          \
        }                                                                                          \
    } while (false)
template <typename T> struct Saved {
    unsigned char bytes[sizeof(T)];
    explicit Saved(const T& value) { std::memcpy(bytes, &value, sizeof value); }
    void unchanged(const T& value) const { CHECK(std::memcmp(bytes, &value, sizeof value) == 0); }
};
// The shape getIo publishes: 2400:01 with an undocumented high bit and DI3 inverted.
L::IoObservation observation() {
    L::IoObservation o;
    o.group = L::DriverGroup::IO_INPUT_CONFIGURATION;
    o.fieldCount = 9;
    o.target.nodeGeneration = 4;
    o.target.channel.binding.configurationGeneration = 2;
    o.ioEntries = 16;
    o.inputPolarityRaw = 0x8008;
    const uint16_t codes[7] = {1, 2, 3, 0, 7, 0, 13};
    for (unsigned i = 0; i < 7; ++i) {
        o.inputFunctionRaw[i] = codes[i];
        o.inputFunctions[i] = static_cast<L::InputFunction>(codes[i]);
        o.inputInverted[i] = (o.inputPolarityRaw >> i) & 1;
    }
    return o;
}
L::StopInput stop(uint8_t input, L::InputFunction function, bool inverted) {
    L::StopInput s;
    s.input = input;
    s.function = function;
    s.inverted = inverted;
    return s;
}
int32_t detail(const M::Status& s) {
    return s.detail;
}

void candidate() {
    const L::IoObservation fresh = observation();
    L::IoSettings out;
    CHECK(L::prepareStopInput(fresh, stop(5, L::InputFunction::STOP, true), out));
    CHECK(out.invertedInputs == 0x28); // DI3 kept, DI5 set; the high bit is the readback's to keep.
    const uint16_t expected[7] = {1, 2, 3, 0, 7, 5, 13};
    for (unsigned i = 0; i < 7; ++i)
        CHECK(static_cast<uint16_t>(out.functions[i]) == expected[i]);
    // A clear request clears the terminal's bit, even when it was set before.
    CHECK(L::prepareStopInput(fresh, stop(3, L::InputFunction::EMERGENCY_STOP, false), out));
    CHECK(out.invertedInputs == 0 && out.functions[3] == L::InputFunction::EMERGENCY_STOP);
    // A terminal holding a stop function or a user code may be reassigned.
    CHECK(L::prepareStopInput(fresh, stop(4, L::InputFunction::STOP, false), out));
    CHECK(L::prepareStopInput(fresh, stop(6, L::InputFunction::STOP, false), out));
}
void refusals() {
    L::IoObservation fresh = observation();
    L::IoSettings out;
    out.invertedInputs = 0x1234;
    const Saved<L::IoSettings> before(out);
    const int32_t ARGUMENT = int32_t(M::ReadError::ARGUMENT), STATE = int32_t(M::ReadError::STATE),
                  VALUE = int32_t(M::ReadError::VALUE), OVERLAP = int32_t(M::ReadError::OVERLAP);
    CHECK(detail(L::prepareStopInput(fresh, stop(7, L::InputFunction::STOP, true), out)) == ARGUMENT);
    CHECK(detail(L::prepareStopInput(fresh, stop(3, L::InputFunction::ENABLE_MF, true), out)) == ARGUMENT);
    CHECK(detail(L::prepareStopInput(fresh, stop(3, L::InputFunction::UNDEFINED, true), out)) == ARGUMENT);
    CHECK(detail(L::prepareStopInput(fresh, stop(3, L::InputFunction::UNKNOWN, true), out)) == ARGUMENT);
    for (uint8_t held = 0; held < 3; ++held) // Origin and both limits stay where they are.
        CHECK(detail(L::prepareStopInput(fresh, stop(held, L::InputFunction::STOP, true), out)) == VALUE);
    fresh.inputFunctionRaw[3] = 4; // Enable is not dropped silently either.
    CHECK(detail(L::prepareStopInput(fresh, stop(3, L::InputFunction::STOP, true), out)) == VALUE);
    fresh = observation();
    fresh.inputFunctionRaw[6] = 14; // An undocumented code anywhere cannot be carried.
    CHECK(detail(L::prepareStopInput(fresh, stop(3, L::InputFunction::STOP, true), out)) == VALUE);
    fresh = observation();
    fresh.group = L::DriverGroup::IO_INPUT_FILTERS;
    CHECK(detail(L::prepareStopInput(fresh, stop(3, L::InputFunction::STOP, true), out)) == STATE);
    fresh = observation();
    fresh.fieldCount = 8;
    CHECK(detail(L::prepareStopInput(fresh, stop(3, L::InputFunction::STOP, true), out)) == STATE);
    fresh = observation();
    fresh.target.nodeGeneration = 0;
    CHECK(detail(L::prepareStopInput(fresh, stop(3, L::InputFunction::STOP, true), out)) == STATE);
    before.unchanged(out);
    // Only addresses are compared before the refusal, so an aliased request is never read.
    L::IoSettings shared;
    const L::StopInput& aliased = *reinterpret_cast<const L::StopInput*>(&shared.functions[1]);
    const Saved<L::IoSettings> sharedBefore(shared);
    CHECK(detail(L::prepareStopInput(observation(), aliased, shared)) == OVERLAP);
    sharedBefore.unchanged(shared);
}
void assignment() {
    L::IoObservation fresh = observation();
    fresh.inputFunctionRaw[3] = 5;
    fresh.inputFunctionRaw[5] = 6;
    fresh.inputFunctionRaw[4] = 99;
    fresh.window.earliestUs = 10;
    fresh.window.latestUs = 20;
    L::StopInputAssignment out;
    CHECK(L::getStopInputs(fresh, out));
    CHECK(out.stopInputs == 0x08 && out.emergencyInputs == 0x20 && out.invertedInputs == 0x08 &&
          out.unknownInputs == 0x10);
    CHECK(out.window.earliestUs == 10 && out.window.latestUs == 20 && out.target.nodeGeneration == 4);
    const Saved<L::StopInputAssignment> kept(out);
    fresh.group = L::DriverGroup::IO_OUTPUT_CONFIGURATION;
    CHECK(!L::getStopInputs(fresh, out));
    kept.unchanged(out);
}
void capability() {
    M::Capabilities facts;
    facts.motor = M::MotorKind::STEPPER;
    facts.calibrationRequired = true; // Calibration belongs to motion intent, not to an input fact.
    M::Status s = M::requireCapability(facts, M::Capability::STOP_INPUT);
    CHECK(s.code == M::Err::UNSUPPORTED && s.detail == int32_t(M::CapabilityError::UNAVAILABLE));
    facts.stopInput = true;
    CHECK(M::requireCapability(facts, M::Capability::STOP_INPUT));
    facts.motor = M::MotorKind::BLDC; // Independent of motor kind.
    CHECK(M::requireCapability(facts, M::Capability::STOP_INPUT));
    facts.motor = static_cast<M::MotorKind>(9);
    CHECK(!M::requireCapability(facts, M::Capability::STOP_INPUT));
}
} // namespace

int main() {
    candidate();
    refusals();
    assignment();
    capability();
    std::printf("stop input: %u checks passed\n", checks);
}
