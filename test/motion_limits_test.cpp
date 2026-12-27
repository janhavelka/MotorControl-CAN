// SPDX-License-Identifier: MIT
#include <MotorControlCAN/profiles/lichuan_c/Homing.h>
#include <MotorControlCAN/profiles/lichuan_c/MotionLimits.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace {
unsigned checks = 0;
#define CHECK(condition)                                                                       \
    do {                                                                                       \
        ++checks;                                                                              \
        if (!(condition)) {                                                                    \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                 \
            std::abort();                                                                      \
        }                                                                                      \
    } while (false)

template <typename T> struct Saved {
    unsigned char bytes[sizeof(T)];
    explicit Saved(const T& value) { std::memcpy(bytes, &value, sizeof value); }
    void unchanged(const T& value) const { CHECK(std::memcmp(bytes, &value, sizeof value) == 0); }
};

struct Field {
    uint16_t index;
    uint8_t subindex;
    uint8_t width;
    uint32_t raw;
};

L::ReadTarget target() {
    L::ReadTarget t;
    t.channel.binding.logicalAxisId = 17;
    t.channel.binding.endpoint.profile = 41;
    t.channel.binding.endpoint.address = 5;
    t.channel.binding.endpoint.bus = 2;
    t.channel.binding.bindingGeneration = 3;
    t.channel.binding.configurationGeneration = 7;
    t.channel.clientToServerId = 0x625;
    t.channel.serverToClientId = 0x5a5;
    t.nodeGeneration = 11;
    return t;
}

L::ReadOptions readOptions(bool measuredCount = false) {
    L::ReadOptions options;
    options.responseTimeoutUs = 100;
    if (measuredCount)
        options.countWidths = L::CountWidths::MEASURED_U16;
    return options;
}

C::SdoCompletion upload(const L::PreparedRead& work, const Field& field,
                        const L::ReadTarget& t, uint64_t now) {
    CHECK(work.ready && work.transfer.direction == C::SdoDirection::UPLOAD &&
          work.transfer.index == field.index && work.transfer.subindex == field.subindex &&
          work.transfer.size == field.width);
    C::SdoCompletion terminal;
    terminal.transfer = work.transfer;
    terminal.nodeGeneration = t.nodeGeneration;
    terminal.admittedUs = now;
    terminal.completedUs = now + 1;
    terminal.outcome = C::SdoOutcome::SUCCESS;
    terminal.queued = terminal.transmissionPossible = terminal.protocolAcknowledged =
        terminal.effectPossible = true;
    terminal.size = field.width;
    for (unsigned i = 0; i < field.width; ++i)
        terminal.data[i] = uint8_t(field.raw >> (8u * i));
    return terminal;
}

L::DriverContext readDriver(const L::ReadTarget& t, L::DriverGroup group, const Field* rows,
                            unsigned count, uint64_t now, uint32_t operation = 19) {
    L::DriverContext context;
    CHECK(L::prepareDriverRead(context, t, operation, now, now + 1000,
                               readOptions(group == L::DriverGroup::SOFT_LIMITS), group));
    for (unsigned i = 0; i < count; ++i, now += 2) {
        L::PreparedRead work;
        CHECK(L::nextDriver(context, now, work));
        CHECK(L::advanceDriver(context, upload(work, rows[i], t, now), now + 1));
    }
    CHECK(context.read.state == M::ReadState::SUCCEEDED);
    return context;
}

L::DriverContext readInputs(const L::ReadTarget& t, const uint16_t (&functions)[7],
                            uint16_t polarity, uint64_t now = 0) {
    Field rows[9] = {{0x2400, 0, 2, 16}, {0x2400, 1, 2, polarity}};
    for (uint8_t i = 0; i < 7; ++i)
        rows[i + 2] = Field{0x2400, uint8_t(i + 2), 2, functions[i]};
    return readDriver(t, L::DriverGroup::IO_INPUT_CONFIGURATION, rows, 9, now);
}

L::DriverContext readLimits(const L::ReadTarget& t, uint16_t selector, uint64_t now,
                            uint32_t operation = 20) {
    const Field rows[] = {{0x2202, 0, 2, selector}, {0x607d, 0, 2, 0},
                          {0x607d, 1, 4, uint32_t(-40)}, {0x607d, 2, 4, 90}};
    return readDriver(t, L::DriverGroup::SOFT_LIMITS, rows, 4, now, operation);
}

L::ReadContext readState(const L::ReadTarget& t, uint16_t monitor, uint16_t levels,
                         uint64_t now, bool includeRaw = false) {
    L::ReadContext context;
    uint8_t mask = uint8_t(1u << unsigned(L::StateBlock::MONITORS));
    if (includeRaw)
        mask |= uint8_t(1u << unsigned(L::StateBlock::INPUTS));
    CHECK(L::prepareState(context, t, 21, now, now + 1000, readOptions(), mask));
    const Field rows[] = {{0x2100, 0, 2, monitor}, {0x2101, 0, 2, levels},
                          {0x2102, 0, 2, 0}, {0x60fd, 0, 4, 0xa5811234u}};
    for (unsigned i = 0; i < (includeRaw ? 4u : 3u); ++i, now += 2) {
        L::PreparedRead work;
        CHECK(L::nextRead(context, now, work));
        CHECK(L::advanceRead(context, upload(work, rows[i], t, now), now + 1));
    }
    CHECK(context.state == M::ReadState::SUCCEEDED);
    return context;
}

void inputFacts() {
    const auto t = target();
    const auto disabled = readLimits(t, 0, 20);
    for (uint8_t di = 0; di < 7; ++di) {
        const uint8_t bit = uint8_t(1u << di);
        for (uint16_t function = 0; function <= 14; ++function) {
            uint16_t assignments[7] = {};
            assignments[di] = function;
            for (unsigned inverted = 0; inverted < 2; ++inverted) {
                const auto io = readInputs(t, assignments, inverted ? bit : 0);
                for (unsigned active = 0; active < 2; ++active) {
                    const auto state = readState(t, 0, active ? bit : 0, 30, true);
                    for (auto wiring : {M::InputWiring::UNKNOWN, M::InputWiring::UNCONNECTED,
                                        M::InputWiring::CONNECTED}) {
                        M::InputWiring declared[7] = {};
                        declared[di] = wiring;
                        L::DriveInputFacts facts;
                        CHECK(L::getDriveInputFacts(io, state, t, declared, 50, 50, facts));
                        CHECK(facts.assignment.originInputs == (function == 1 ? bit : 0));
                        CHECK(facts.assignment.positiveLimits == (function == 2 ? bit : 0));
                        CHECK(facts.assignment.negativeLimits == (function == 3 ? bit : 0));
                        CHECK(facts.assignment.stopInputs == (function == 5 ? bit : 0));
                        CHECK(facts.assignment.emergencyInputs == (function == 6 ? bit : 0));
                        CHECK(facts.assignment.unknownInputs == (function == 14 ? bit : 0));
                        CHECK(facts.assignment.invertedInputs == (inverted ? bit : 0));
                        CHECK(facts.logicalInputs == (active ? bit : 0));
                        CHECK(facts.digitalInputsKnown && facts.digitalInputs == 0xa5811234u);
                        CHECK(facts.levels.earliestUs == 32 && facts.levels.latestUs == 33 &&
                              facts.levels.skewUs == 1);
                        CHECK(facts.connected == (wiring == M::InputWiring::CONNECTED ? bit : 0));
                        CHECK(facts.wiringUnknown ==
                              (wiring == M::InputWiring::UNKNOWN ? 0x7f : (0x7fu & ~bit)));

                        L::MotionLimitOptions options;
                        options.inputs = &facts;
                        options.softLimits = &disabled;
                        L::MotionInputAdmission out;
                        const Saved<L::MotionInputAdmission> untouched(out);
                        const bool limit = function == 2 || function == 3;
                        const bool stop = function == 5 || function == 6;
                        const bool allowed = function != 14 &&
                            (!(limit || stop) || (!active && wiring != M::InputWiring::UNKNOWN));
                        const auto result = L::checkMotionLimits(options, state, t, 50, 50, 1, false, out);
                        CHECK(bool(result) == allowed);
                        if (!allowed) {
                            untouched.unchanged(out);
                            const char label[] = {'D', 'I', char('0' + di), '\0'};
                            CHECK(std::strstr(result.msg, label));
                        } else {
                            const bool connected = wiring == M::InputWiring::CONNECTED;
                            CHECK(out.limitInputs == (limit && connected ? bit : 0));
                            CHECK(out.stopInputs == (stop && connected ? bit : 0));
                            CHECK(!out.guardOff && out.softLimits == L::SoftLimitState::KNOWN_DISABLED);
                        }
                    }
                }
            }
        }
    }
}

void staleAndMismatchedInputFacts() {
    const auto t = target();
    const uint16_t assignments[7] = {0, 2, 3};
    const auto io = readInputs(t, assignments, 0);
    const auto state = readState(t, 0, 0, 30);
    M::InputWiring wiring[7] = {};
    wiring[1] = wiring[2] = M::InputWiring::CONNECTED;
    L::DriveInputFacts facts;
    CHECK(L::getDriveInputFacts(io, state, t, wiring, 50, 50, facts)); // Boundary is inclusive.
    CHECK(!facts.digitalInputsKnown);
    const Saved<L::DriveInputFacts> guarded(facts);
    CHECK(!L::getDriveInputFacts(io, state, t, wiring, 50, 49, facts));
    guarded.unchanged(facts);
    CHECK(!L::getDriveInputFacts(io, state, t, wiring, 31, 50, facts));
    guarded.unchanged(facts);
    wiring[6] = M::InputWiring::UNCONNECTED;
    CHECK(L::getDriveInputFacts(io, state, t, wiring, 51, 0, facts));
    CHECK(!(facts.wiringUnknown & (1u << 6)));
    const Saved<L::DriveInputFacts> guardOff(facts);
    auto other = t;
    ++other.nodeGeneration;
    CHECK(!L::getDriveInputFacts(io, state, other, wiring, 51, 51, facts));
    guardOff.unchanged(facts);
    other = t;
    ++other.channel.binding.configurationGeneration;
    CHECK(!L::getDriveInputFacts(io, state, other, wiring, 51, 51, facts));
    guardOff.unchanged(facts);
    wiring[6] = static_cast<M::InputWiring>(7);
    CHECK(!L::getDriveInputFacts(io, state, t, wiring, 51, 51, facts));
    guardOff.unchanged(facts);

    wiring[6] = M::InputWiring::UNKNOWN;
    const auto freshIo = readInputs(t, assignments, 0, 60);
    const auto disabled = readLimits(t, 0, 82);
    const auto freshState = readState(t, 0, 0, 90);
    CHECK(L::getDriveInputFacts(freshIo, state, t, wiring, 80, 60, facts));
    L::MotionLimitOptions options;
    options.inputs = &facts;
    options.softLimits = &disabled;
    L::MotionInputAdmission out;
    const Saved<L::MotionInputAdmission> noAdmission(out);
    const auto staleLevel = L::checkMotionLimits(options, freshState, t, 100, 50, 1, false, out);
    CHECK(!staleLevel && std::strstr(staleLevel.msg, "DI1") && std::strstr(staleLevel.msg, "maximumAgeUs"));
    noAdmission.unchanged(out);
    CHECK(L::getDriveInputFacts(freshIo, freshState, t, wiring, 100, 50, facts));
    const auto futureLevel = L::checkMotionLimits(options, freshState, t, 91, 50, 1, false, out);
    CHECK(!futureLevel && std::strstr(futureLevel.msg, "DI1"));
    noAdmission.unchanged(out);
}

void malformedAndOverlappingEvidence() {
    const auto t = target();
    const uint16_t functions[7] = {0, 2, 3};
    const auto io = readInputs(t, functions, 0, 60);
    const auto oldLevel = readState(t, 0, 0, 40);
    const auto newLevel = readState(t, 0, 0, 90);
    const auto oldSoft = readLimits(t, 0, 20);
    const auto newSoft = readLimits(t, 0, 70);
    const M::InputWiring wiring[7] = {M::InputWiring::UNKNOWN, M::InputWiring::CONNECTED,
                                      M::InputWiring::CONNECTED};
    L::DriveInputFacts facts;
    CHECK(L::getDriveInputFacts(io, oldLevel, t, wiring, 100, 100, facts));
    const Saved<L::DriveInputFacts> original(facts);
    const auto overlap = L::getDriveInputFacts(facts.assignment, oldLevel, t, wiring, 100, 100,
                                              facts);
    CHECK(!overlap && overlap.detail == int32_t(M::ReadError::OVERLAP));
    original.unchanged(facts);

    L::MotionLimitOptions options;
    options.inputs = &facts;
    options.softLimits = &oldSoft;
    L::MotionInputAdmission out;
    CHECK(L::checkMotionLimits(options, newLevel, t, 100, 100, 1, false, out));
    CHECK(out.earliestUs == 20); // Selector/count/min/max started first.
    options.softLimits = &newSoft;
    CHECK(L::checkMotionLimits(options, newLevel, t, 100, 100, 1, false, out));
    CHECK(out.earliestUs == 42); // This is the effective level's actual 2101 timestamp.
    CHECK(L::getDriveInputFacts(io, newLevel, t, wiring, 100, 100, facts));
    CHECK(L::checkMotionLimits(options, newLevel, t, 100, 100, 1, false, out));
    CHECK(out.earliestUs == 60); // The DI assignment was acquired before either current sample.
    const Saved<L::MotionInputAdmission> admitted(out);

    for (unsigned which = 0; which < 4; ++which) {
        L::DriveInputFacts invalid = facts;
        switch (which) {
        case 0: invalid.connected |= 0x80; break;
        case 1: invalid.wiringUnknown |= invalid.connected; break;
        case 2: invalid.assignment.positiveLimits |= invalid.assignment.negativeLimits; break;
        default: invalid.assignment.stopInputs |= 0x80; break;
        }
        options.inputs = &invalid;
        CHECK(!L::checkMotionLimits(options, newLevel, t, 100, 100, 1, false, out));
        admitted.unchanged(out);
    }
}

void disabledAgeCapStillRequiresCurrentEvidence() {
    const auto old = target();
    auto current = old;
    ++current.channel.binding.configurationGeneration;
    const uint16_t functions[7] = {1, 2, 3};
    const M::InputWiring wiring[7] = {M::InputWiring::CONNECTED, M::InputWiring::CONNECTED,
                                      M::InputWiring::CONNECTED};
    const auto io = readInputs(current, functions, 0);
    const auto state = readState(current, 0, 0, 30);
    const auto limits = readLimits(current, 0, 50);
    L::DriveInputFacts inputs;
    CHECK(L::getDriveInputFacts(io, state, current, wiring, 1000, 0, inputs));
    L::DriveInputFacts projected;
    CHECK(L::getDriveInputFacts(inputs.assignment, state, current, wiring, 1000, 0, projected));
    CHECK(!L::getDriveInputFacts(inputs.assignment, state, current, wiring, 29, 0, projected));
    L::MotionLimitOptions options;
    options.inputs = &projected;
    options.softLimits = &limits;
    L::MotionInputAdmission out;
    CHECK(L::checkMotionLimits(options, state, current, 1000, 0, 1, false, out));
    CHECK(out.softLimits == L::SoftLimitState::KNOWN_DISABLED);
    const Saved<L::MotionInputAdmission> admitted(out);
    const auto previous = readLimits(old, 0, 50);
    options.softLimits = &previous;
    CHECK(!L::checkMotionLimits(options, state, current, 1000, 0, 1, false, out));
    admitted.unchanged(out);
    const auto previousIo = readInputs(old, functions, 0);
    CHECK(!L::getDriveInputFacts(previousIo, state, current, wiring, 1000, 0, inputs));
}

void directionAndGuard() {
    const auto t = target();
    const auto disabled = readLimits(t, 0, 20);
    const uint16_t assignments[7] = {1, 2, 3, 0, 0, 5, 6};
    const auto io = readInputs(t, assignments, 0);
    M::InputWiring wiring[7] = {};
    for (auto& terminal : wiring)
        terminal = M::InputWiring::CONNECTED;
    for (uint8_t limit = 1; limit <= 2; ++limit) {
        const auto state = readState(t, 0, uint16_t(1u << limit), 30);
        L::DriveInputFacts facts;
        CHECK(L::getDriveInputFacts(io, state, t, wiring, 50, 50, facts));
        L::MotionLimitOptions options;
        options.inputs = &facts;
        options.softLimits = &disabled;
        L::MotionInputAdmission out;
        for (int8_t direction = -1; direction <= 1; ++direction)
            CHECK(!L::checkMotionLimits(options, state, t, 50, 50, direction, false, out));
        L::LimitDirection proof;
        proof.target = t;
        options.direction = &proof;
        proof.awayStartQualified = true;
        CHECK(!L::checkMotionLimits(options, state, t, 50, 50, 1, false, out));
        for (int8_t positiveToward = -1; positiveToward <= 1; positiveToward += 2) {
            const Saved<L::MotionInputAdmission> saved(out);
            proof.positiveToward = positiveToward;
            const int8_t toward = limit == 1 ? positiveToward : int8_t(-positiveToward);
            const int8_t away = int8_t(-toward);
            proof.awayStartQualified = false;
            CHECK(!L::checkMotionLimits(options, state, t, 50, 50, away, false, out));
            proof.awayStartQualified = true;
            ++proof.target.nodeGeneration;
            CHECK(!L::checkMotionLimits(options, state, t, 50, 50, away, false, out));
            proof.target = t;
            CHECK(!L::checkMotionLimits(options, state, t, 50, 50, toward, false, out));
            CHECK(!L::checkMotionLimits(options, state, t, 50, 50, 0, false, out));
            CHECK(!L::checkMotionLimits(options, state, t, 50, 50, away, true, out));
            saved.unchanged(out);
            CHECK(L::checkMotionLimits(options, state, t, 50, 50, away, false, out));
            CHECK(out.limitInputs == 0x06 && out.stopInputs == 0x60 && !out.guardOff);
        }
        options.inputGuard = false;
        CHECK(L::checkMotionLimits(options, state, t, 50, 50, 0, false, out));
        CHECK(out.guardOff && out.limitInputs == 0x06 && out.stopInputs == 0x60);
        const Saved<L::MotionInputAdmission> admitted(out);
        CHECK(!L::checkMotionLimits(options, state, t, 50, 50, 0, true, out));
        for (uint8_t di = 5; di <= 6; ++di) {
            const auto stop = readState(t, 0, uint16_t(1u << di), 32);
            // A newer effective stop is not suppressed by an older clear input projection.
            const auto refused = L::checkMotionLimits(options, stop, t, 50, 50, 0, false, out);
            CHECK(!refused);
            const char label[] = {'D', 'I', char('0' + di), '\0'};
            CHECK(std::strstr(refused.msg, label));
        }
        options.inputs = nullptr;
        CHECK(!L::checkMotionLimits(options, state, t, 50, 50, 0, false, out));
        admitted.unchanged(out);
    }

    L::DriveInputFacts facts;
    L::MotionInputAdmission out;
    const auto clear = readState(t, 0, 0, 30);
    CHECK(L::getDriveInputFacts(io, clear, t, wiring, 50, 50, facts));
    facts.assignment.unknownInputs = 0x08;
    L::MotionLimitOptions off;
    off.inputs = &facts;
    off.softLimits = &disabled;
    off.inputGuard = false;
    const auto unknown = L::checkMotionLimits(off, clear, t, 50, 50, 1, false, out);
    CHECK(!unknown && std::strstr(unknown.msg, "DI3"));
}

void homeInputs() {
    const auto t = target();
    const uint16_t functions[7] = {1, 2, 3, 5, 6, 0, 7};
    const auto io = readInputs(t, functions, 7);
    const auto inactive = readState(t, 0, 0, 30);
    const L::HomingMethod methods[] = {L::HomingMethod::NEGATIVE_LIMIT, L::HomingMethod::POSITIVE_LIMIT,
                                       L::HomingMethod::POSITIVE_ORIGIN, L::HomingMethod::NEGATIVE_ORIGIN};
    const uint8_t required[] = {2, 1, 0, 0};
    for (unsigned m = 0; m < 4; ++m) {
        M::InputWiring wiring[7] = {M::InputWiring::CONNECTED, M::InputWiring::CONNECTED,
                                    M::InputWiring::CONNECTED, M::InputWiring::CONNECTED,
                                    M::InputWiring::CONNECTED};
        for (auto v : {M::InputWiring::UNKNOWN, M::InputWiring::UNCONNECTED,
                       M::InputWiring::CONNECTED}) {
            wiring[required[m]] = v;
            L::DriveInputFacts facts;
            CHECK(L::getDriveInputFacts(io, inactive, t, wiring, 50, 50, facts));
            const auto checked = L::checkHomeInputs(methods[m], facts);
            if (v == M::InputWiring::CONNECTED) {
                CHECK(checked);
            } else {
                const char label[] = {'D', 'I', char('0' + required[m]), '\0'};
                CHECK(!checked && checked.detail == int32_t(M::HomeError::INPUT) &&
                      std::strstr(checked.msg, label));
            }
        }
        for (uint8_t terminal = 0; terminal < 7; ++terminal) {
            const auto active = readState(t, 0, uint16_t(1u << terminal), 30);
            L::DriveInputFacts facts;
            CHECK(L::getDriveInputFacts(io, active, t, wiring, 50, 50, facts));
            const auto checked = L::checkHomeInputs(methods[m], facts);
            if (terminal == required[m] || (terminal >= 1 && terminal <= 4)) {
                const char label[] = {'D', 'I', char('0' + terminal), '\0'};
                CHECK(!checked && checked.detail == int32_t(M::HomeError::INPUT) &&
                      std::strstr(checked.msg, label));
            } else {
                CHECK(checked);
            }
        }
    }
}

void softLimitState() {
    const auto t = target();
    const auto disabled = readLimits(t, 0, 200);
    const auto armed = readLimits(t, 1, 200);
    const auto undocumented = readLimits(t, 10, 200);
    const auto homed = readState(t, L::MONITOR_HOMING_COMPLETE, 0, 240);
    const auto released = readState(t, L::MONITOR_RELEASED, 0, 240);
    CHECK(L::getSoftLimitState(disabled, homed, t, 300, 100) == L::SoftLimitState::KNOWN_DISABLED);
    CHECK(L::getSoftLimitState(disabled, released, t, 300, 100) == L::SoftLimitState::KNOWN_DISABLED);
    CHECK(L::getSoftLimitState(disabled, homed, t, 300, 99) == L::SoftLimitState::UNKNOWN);
    CHECK(L::getSoftLimitState(disabled, homed, t, 241, 100) == L::SoftLimitState::UNKNOWN);
    CHECK(L::getSoftLimitState(undocumented, homed, t, 300, 100) == L::SoftLimitState::UNKNOWN);
    CHECK(L::getSoftLimitState(armed, homed, t, 300, 100) == L::SoftLimitState::UNKNOWN);
    for (uint16_t flag : {L::MONITOR_POSITIVE_SOFT_LIMIT, L::MONITOR_NEGATIVE_SOFT_LIMIT}) {
        const auto flagged = readState(t, uint16_t(L::MONITOR_HOMING_COMPLETE | flag), 0, 240);
        CHECK(L::getSoftLimitState(disabled, flagged, t, 300, 100) == L::SoftLimitState::UNKNOWN);
    }

    // Future qualification fixture. The installed writer currently admits no post-home 1.
    // All reads are advanced from individual terminals; the synthetic write is local only.
    L::DriverSettingsContext write;
    write.state = L::SettingsState::SUCCEEDED;
    write.outcome = M::ReadOutcome::SUCCESS;
    write.reservation.target = t;
    --write.reservation.target.channel.binding.configurationGeneration;
    write.reservation.model = L::SettingsModel::CL86_C;
    write.reservation.owner = 3;
    write.reservation.sequence = 5;
    write.reservation.generation = 9;
    write.reservation.acquiredUs = 60;
    write.operation = 27;
    write.requested[0] = 1;
    write.requested[2] = uint32_t(-40);
    write.requested[3] = 90;
    write.changed = write.confirmed = 1;
    write.startedUs = 100;
    write.deadlineUs = 1000;
    write.acknowledgedUs[0] = 103;
    write.effectsPossible = true;
    write.readback = readLimits(t, 1, 110, write.operation);
    write.servicedUs = write.readback.read.servicedUs;

    M::AxisConfig axis;
    axis.binding = t.channel.binding;
    axis.softLimitsKnown = true;
    axis.softMinimum = -40;
    axis.softMaximum = 90;
    M::AxisReference home;
    home.binding = axis.binding;
    home.referenceGeneration = axis.referenceGeneration;
    home.idle = home.stationary = home.nativeKnown = true;
    home.source = M::ScaleSource::QUALIFIED;
    home.basis = M::RelativeBasis::ACTUAL;
    home.observedUs = 90;
    home.nowUs = 300;
    L::SoftLimitBinding proof;
    proof.write = &write;
    proof.home = &home;
    proof.axis = &axis;
    const auto classify = [&](const L::ReadContext& state) {
        return L::getSoftLimitState(armed, state, t, 300, 250, &proof);
    };
    CHECK(classify(homed) == L::SoftLimitState::UNKNOWN);
    proof.domainQualified = true;
    // This synthetic reference belongs to the new binding. Only the time changes.
    home.observedUs = write.startedUs - 1;
    CHECK(classify(homed) == L::SoftLimitState::BOUND);
    home.observedUs = write.startedUs;
    CHECK(classify(homed) == L::SoftLimitState::BOUND);
    ++home.observedUs;
    CHECK(classify(homed) == L::SoftLimitState::UNKNOWN);
    home.observedUs = write.startedUs;
    ++home.binding.bindingGeneration;
    CHECK(classify(homed) == L::SoftLimitState::UNKNOWN);
    home.binding = axis.binding;
    CHECK(classify(homed) == L::SoftLimitState::BOUND);
    CHECK(classify(released) == L::SoftLimitState::UNKNOWN);
    // The historical selector write stays proven in this epoch. Only the current selector and
    // monitor reads must meet the caller's age limit on each subsequent admission.
    CHECK(L::getSoftLimitState(armed, homed, t, 300, 100, &proof) == L::SoftLimitState::BOUND);
    CHECK(L::getSoftLimitState(armed, homed, t, 300, 99, &proof) == L::SoftLimitState::UNKNOWN);
    const uint16_t assignments[7] = {1, 2, 3};
    const auto io = readInputs(t, assignments, 0, 170);
    M::InputWiring wiring[7] = {M::InputWiring::CONNECTED, M::InputWiring::CONNECTED,
                                M::InputWiring::CONNECTED};
    L::DriveInputFacts inputs;
    CHECK(L::getDriveInputFacts(io, homed, t, wiring, 300, 250, inputs));
    L::MotionLimitOptions options;
    options.inputs = &inputs;
    options.softLimits = &armed;
    options.bound = &proof;
    L::MotionInputAdmission out;
    CHECK(L::checkMotionLimits(options, homed, t, 300, 250, 1, false, out));
    CHECK(out.softLimits == L::SoftLimitState::BOUND);
    const Saved<L::MotionInputAdmission> admitted(out);
    CHECK(!L::checkMotionLimits(options, homed, t, 300, 250, 0, true, out));
    admitted.unchanged(out);
    // Even a bound window refuses home. The same acquisitions allow home with selector 0.
    options.softLimits = &disabled;
    L::MotionInputAdmission homeAdmission;
    CHECK(L::checkMotionLimits(options, homed, t, 300, 250, 0, true, homeAdmission));
    CHECK(homeAdmission.softLimits == L::SoftLimitState::KNOWN_DISABLED);
    options.softLimits = &armed;
    write.uncertain = true; // Lost selector acknowledgement cannot bind this window.
    CHECK(classify(homed) == L::SoftLimitState::UNKNOWN);
    CHECK(!L::checkMotionLimits(options, homed, t, 300, 250, 1, false, out));
    admitted.unchanged(out);
    write.uncertain = false;
    write.confirmed = 0;
    CHECK(classify(homed) == L::SoftLimitState::UNKNOWN);
    write.confirmed = 1;
    write.requested[0] = 0; // A confirmed unrelated candidate cannot vouch for a selector 1.
    CHECK(classify(homed) == L::SoftLimitState::UNKNOWN);
    write.requested[0] = 1;
    ++write.reservation.target.nodeGeneration;
    CHECK(classify(homed) == L::SoftLimitState::UNKNOWN);
    --write.reservation.target.nodeGeneration;
    ++axis.softMaximum;
    CHECK(classify(homed) == L::SoftLimitState::UNKNOWN);
    --axis.softMaximum;
    ++axis.referenceGeneration; // Counter clear or lost home reference.
    CHECK(classify(homed) == L::SoftLimitState::UNKNOWN);
    --axis.referenceGeneration;
    home.nativeKnown = false;
    CHECK(classify(homed) == L::SoftLimitState::UNKNOWN);
    home.nativeKnown = true;
    CHECK(classify(homed) == L::SoftLimitState::BOUND);

    auto moved = t;
    ++moved.channel.binding.bindingGeneration;
    CHECK(L::getSoftLimitState(armed, homed, moved, 300, 250, &proof) == L::SoftLimitState::UNKNOWN);
    moved = t;
    ++moved.nodeGeneration;
    CHECK(L::getSoftLimitState(disabled, homed, moved, 300, 250, &proof) == L::SoftLimitState::UNKNOWN);
}
} // namespace

int main() {
    inputFacts();
    staleAndMismatchedInputFacts();
    malformedAndOverlappingEvidence();
    disabledAgeCapStillRequiresCurrentEvidence();
    directionAndGuard();
    homeInputs();
    softLimitState();
    std::printf("motion limits: %u checks passed\n", checks);
}
