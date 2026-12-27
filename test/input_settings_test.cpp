// SPDX-License-Identifier: MIT
#include <MotorControlCAN/profiles/lichuan_c/InputSettings.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;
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

L::ReadOptions budgets() {
    L::ReadOptions value;
    value.responseTimeoutUs = 10;
    return value;
}
L::InputEdit function(uint8_t input, uint16_t code) {
    L::InputEdit edit;
    edit.input = input;
    edit.value = code;
    return edit;
}
L::InputEdit polarity(uint8_t input, uint16_t bit) {
    L::InputEdit edit = function(input, bit);
    edit.kind = L::InputEditKind::POLARITY;
    return edit;
}

struct Fixture {
    // DI3 undefined and inverted; DI4 a user input. Other terminals are retained.
    uint16_t words[9] = {16, 0x8008, 1, 2, 3, 0, 7, 0, 13};
    uint16_t logicalInputs = 0;
    L::ReadTarget target;
    L::AxisReservation reservation;
    L::DriverContext prior;
    L::ReadContext state;
    L::InputSettingsSnapshot snapshot;
    L::DriverSettingsContext edit;
    uint64_t now = 0;
    uint32_t operation = 0;
    unsigned writes = 0;

    Fixture() {
        target.channel.binding.logicalAxisId = 1;
        target.channel.binding.endpoint.profile = 19;
        target.channel.binding.endpoint.address = 2;
        target.channel.binding.bindingGeneration = 3;
        target.channel.binding.configurationGeneration = 4;
        target.channel.clientToServerId = 0x602;
        target.channel.serverToClientId = 0x582;
        target.nodeGeneration = 5;
        reservation.owner = 6;
        reservation.sequence = 7;
        reservation.generation = 8;
        reservation.model = L::SettingsModel::CL86_C;
    }
    C::SdoCompletion terminal(const C::SdoTransfer& work, uint32_t raw,
                              C::SdoOutcome outcome = C::SdoOutcome::SUCCESS,
                              bool possible = true) {
        C::SdoCompletion e;
        e.transfer = work;
        e.nodeGeneration = target.nodeGeneration;
        e.admittedUs = now;
        e.completedUs = ++now;
        e.outcome = outcome;
        e.queued = e.transmissionPossible = e.effectPossible = possible;
        e.protocolAcknowledged = outcome == C::SdoOutcome::SUCCESS;
        e.effectUncertain = possible && !e.protocolAcknowledged;
        if (outcome == C::SdoOutcome::SERVER_ABORT) {
            e.abortValid = true;
            e.abortCode = 0x06090030;
        }
        if (e.protocolAcknowledged && work.direction == C::SdoDirection::UPLOAD) {
            e.size = work.size;
            for (unsigned i = 0; i < e.size; ++i)
                e.data[i] = uint8_t(raw >> (8 * i));
        }
        return e;
    }
    void refresh() {
        reservation.target = target;
        reservation.acquiredUs = now;
        CHECK(L::prepareDriverRead(prior, target, ++operation, now, now + 100, budgets(),
                                   L::DriverGroup::IO_INPUT_CONFIGURATION));
        for (auto raw : words) {
            L::PreparedRead next;
            CHECK(L::nextDriver(prior, now, next) && next.ready);
            const C::SdoCompletion result = terminal(next.transfer, raw);
            CHECK(L::advanceDriver(prior, result, now));
        }
        const uint8_t mask = uint8_t((1u << unsigned(L::StateBlock::MONITORS)) |
                                     (1u << unsigned(L::StateBlock::STATUS)));
        CHECK(L::prepareState(state, target, ++operation, now, now + 100, budgets(), mask));
        const uint32_t observed[] = {0, logicalInputs, 0, 7, 1};
        for (auto raw : observed) {
            L::PreparedRead next;
            CHECK(L::nextRead(state, now, next) && next.ready);
            const C::SdoCompletion result = terminal(next.transfer, raw);
            CHECK(L::advanceRead(state, result, now));
        }
    }
    void capture() {
        refresh();
        CHECK(L::captureInputSettings(prior, target, now, 100, snapshot));
    }
    M::Status prepare(const L::InputEdit& request, uint64_t age = 100) {
        return L::prepareInputEdit(snapshot, edit, reservation, target, prior, state, request,
                                  ++operation, now, now + 100, budgets(), age);
    }
    void finish(uint8_t subindex, uint16_t raw, C::SdoOutcome outcome = C::SdoOutcome::SUCCESS,
                bool possible = true, bool mismatch = false) {
        L::PreparedRead next;
        CHECK(L::nextDriver(edit, reservation, target.channel.binding, now, next) && next.ready);
        CHECK(next.transfer.direction == C::SdoDirection::DOWNLOAD && next.transfer.index == 0x2400 &&
              next.transfer.subindex == subindex && next.transfer.size == 2 &&
              (next.transfer.data[0] | (uint16_t(next.transfer.data[1]) << 8)) == raw);
        if (possible) {
            CHECK(L::noteDriverTransmission(edit, reservation, target.channel.binding, now));
            ++writes;
        }
        const C::SdoCompletion ack = terminal(next.transfer, 0, outcome, possible);
        CHECK(L::advanceDriver(edit, reservation, target.channel.binding, ack, now));
        if (outcome == C::SdoOutcome::SUCCESS) {
            if (!mismatch)
                words[subindex] = raw;
            while (edit.state == L::SettingsState::READING_BACK) {
                CHECK(L::nextDriver(edit, reservation, target.channel.binding, now, next) && next.ready);
                CHECK(next.transfer.direction == C::SdoDirection::UPLOAD && next.transfer.index == 0x2400 &&
                      next.transfer.subindex < 9);
                const C::SdoCompletion read = terminal(next.transfer, words[next.transfer.subindex]);
                CHECK(L::advanceDriver(edit, reservation, target.channel.binding, read, now));
            }
        }
    }
    void consume() {
        CHECK(L::advanceInputSettings(snapshot, edit, reservation, target, now, 100));
    }
};

void checkedRestoration() {
    Fixture f;
    f.capture();
    CHECK(f.snapshot.entries == 16 && f.snapshot.reservedPolarity == 0x8000);
    CHECK(f.snapshot.original.invertedInputs == 8 && f.snapshot.window.latestUs == 9);
    L::InputEdit restore;
    bool changed = true;
    CHECK(L::nextInputRestore(f.snapshot, restore, changed) && !changed);
    CHECK(L::checkInputSettings(f.snapshot, f.prior, f.target, f.now, 100));
    // First free inversion on DI3, then a limit assignment is permitted. DI4 changes the other way.
    CHECK(f.prepare(polarity(3, 0)));
    CHECK(f.edit.changed == (1u << 1));
    CHECK(!L::nextInputRestore(f.snapshot, restore, changed));
    f.finish(1, 0x8000);
    f.consume();
    CHECK(f.snapshot.currentTarget.channel.binding.configurationGeneration == 5);
    f.refresh();
    CHECK(f.prepare(function(3, 2)));
    f.finish(5, 2);
    f.consume();
    f.refresh();
    CHECK(f.prepare(function(4, 0)));
    f.finish(6, 0);
    f.consume();
    f.refresh();
    CHECK(f.prepare(polarity(4, 1)));
    f.finish(1, 0x8010);
    f.consume();
    const uint8_t subindices[] = {5, 1, 1, 6};
    const uint16_t values[] = {0, 0x8018, 0x8008, 7};
    for (unsigned i = 0; i < 4; ++i) {
        f.refresh();
        CHECK(L::nextInputRestore(f.snapshot, restore, changed) && changed);
        CHECK(f.prepare(restore));
        CHECK(f.edit.changed == (1u << subindices[i]));
        f.finish(subindices[i], values[i]);
        f.consume();
    }
    CHECK(L::nextInputRestore(f.snapshot, restore, changed) && !changed);
    CHECK(f.snapshot.capturedTarget.channel.binding.configurationGeneration == 4);
    CHECK(f.snapshot.currentTarget.channel.binding.configurationGeneration == 12);
    CHECK(f.writes == 8 && f.words[3] == 2 && f.words[4] == 3 && f.words[8] == 13);
    CHECK(!L::checkInputSettings(f.snapshot, f.prior, f.target, f.now, 100)); // Last prior is stale.
    // An unchanged allowed edit can complete, but has no write or generation increment.
    f.refresh();
    CHECK(L::checkInputSettings(f.snapshot, f.prior, f.target, f.now, 100));
    CHECK(f.prepare(function(4, 7)) && !f.edit.changed && f.edit.state == L::SettingsState::SUCCEEDED);
    f.consume();
    CHECK(f.writes == 8 && f.snapshot.currentTarget.channel.binding.configurationGeneration == 12);
}

void protectedInputsStayOutsideEditAndRestore() {
    for (uint8_t input = 0; input < 3; ++input) {
        Fixture f;
        // Even an undefined, inactive terminal cannot be edited below DI3.
        f.words[2 + input] = 0;
        f.capture();
        const Saved<L::InputSettingsSnapshot> baseline(f.snapshot);
        const Saved<L::DriverSettingsContext> original(f.edit);
        CHECK(f.prepare(function(input, 1)).detail == int32_t(M::ReadError::ARGUMENT));
        CHECK(f.prepare(polarity(input, 1)).detail == int32_t(M::ReadError::ARGUMENT));
        baseline.unchanged(f.snapshot);
        original.unchanged(f.edit);

        // A polarity change made outside this helper cannot be passed off as its own edit.
        auto foreign = f.snapshot;
        foreign.confirmed.invertedInputs |= uint16_t(1u << input);
        auto restore = function(6, 7);
        const Saved<L::InputEdit> sentinel(restore);
        bool changed = true;
        CHECK(!L::nextInputRestore(foreign, restore, changed) && changed);
        sentinel.unchanged(restore);
    }
}

void policyAndProvenance() {
    {
        Fixture held;
        held.logicalInputs = (1u << 3) | (1u << 4);
        held.capture();
        const Saved<L::InputSettingsSnapshot> baseline(held.snapshot);
        const auto refused = held.prepare(function(4, 2));
        CHECK(!refused && std::strstr(refused.msg, "DI4") && !held.writes);
        baseline.unchanged(held.snapshot);
        CHECK(held.prepare(polarity(3, 0))); // DI3 is inverted and undefined.
    }
    Fixture f;
    f.capture();
    const Saved<L::DriverSettingsContext> original(f.edit);
    const Saved<L::InputSettingsSnapshot> snapshot(f.snapshot);
    CHECK(!f.prepare(function(3, 1))); // Assignment at nonzero polarity, even before TX.
    CHECK(!f.prepare(function(1, 0)) && !f.prepare(polarity(2, 1)));
    CHECK(!f.prepare(function(7, 1)) && !f.prepare(polarity(5, 2)));
    CHECK(!f.prepare(polarity(4, 0))); // Even a no-op polarity request is only for undefined DI.
    CHECK(!f.prepare(polarity(6, 1))); // DI6 has a user function.
    CHECK(!f.prepare(function(5, 4)) && !f.prepare(function(5, 5)) && !f.prepare(function(5, 6)));
    CHECK(!f.prepare(function(5, 14)) && !f.prepare(function(5, 3), 1));
    f.reservation.model = L::SettingsModel::OL86_C;
    CHECK(f.prepare(function(5, 3)).detail == int32_t(M::ReadError::TARGET));
    f.reservation.model = L::SettingsModel::CL86_C;
    ++f.target.nodeGeneration;
    CHECK(f.prepare(function(5, 3)).detail == int32_t(M::ReadError::TARGET));
    --f.target.nodeGeneration;
    ++f.target.channel.binding.configurationGeneration;
    CHECK(f.prepare(function(5, 3)).detail == int32_t(M::ReadError::TARGET));
    --f.target.channel.binding.configurationGeneration;
    ++f.target.channel.binding.endpoint.address;
    CHECK(f.prepare(function(5, 3)).detail == int32_t(M::ReadError::TARGET));
    --f.target.channel.binding.endpoint.address;
    f.words[8] = 8;
    f.refresh();
    CHECK(f.prepare(function(5, 3)).detail == int32_t(M::ReadError::VALUE));
    original.unchanged(f.edit);
    snapshot.unchanged(f.snapshot);
    CHECK(!f.writes);
    f.words[1] |= 1; // An already inverted assigned terminal cannot be safely restored here.
    f.refresh();
    CHECK(!L::captureInputSettings(f.prior, f.target, f.now, 100, f.snapshot));
    snapshot.unchanged(f.snapshot);
}

void failedTerminals() {
    const C::SdoOutcome cases[] = {C::SdoOutcome::TIMEOUT, C::SdoOutcome::SERVER_ABORT,
                                  C::SdoOutcome::SUCCESS, C::SdoOutcome::TIMEOUT};
    for (unsigned i = 0; i < 4; ++i) {
        Fixture f;
        f.capture();
        CHECK(f.prepare(function(5, 13)));
        const bool possible = i != 3;
        f.finish(7, 13, cases[i], possible, i == 2);
        CHECK(f.edit.state == L::SettingsState::FAILED);
        if (i == 1)
            CHECK(f.edit.evidence.abortValid && f.edit.evidence.abortCode == 0x06090030);
        if (i == 2)
            CHECK(f.edit.outcome == M::ReadOutcome::REPLY_ERROR && f.edit.confirmed == (1u << 7));
        const Saved<L::InputSettingsSnapshot> pending(f.snapshot);
        const Saved<L::DriverSettingsContext> terminal(f.edit);
        L::ReadTarget other = f.target;
        ++other.channel.binding.bindingGeneration;
        CHECK(!L::advanceInputSettings(f.snapshot, f.edit, f.reservation, other, f.now, 100));
        pending.unchanged(f.snapshot);
        L::DriverSettingsContext foreign = f.edit;
        ++foreign.reservation.owner;
        CHECK(!L::advanceInputSettings(f.snapshot, foreign, foreign.reservation, f.target, f.now, 100));
        pending.unchanged(f.snapshot);
        f.consume();
        terminal.unchanged(f.edit);
        CHECK(!f.snapshot.operation && f.snapshot.uncertain == possible && f.writes == unsigned(possible));
        CHECK(f.snapshot.original.functions[5] == L::InputFunction::UNDEFINED);
        CHECK(f.snapshot.confirmed.functions[5] == L::InputFunction::UNDEFINED);
        L::InputEdit restore;
        bool changed = true;
        if (possible) {
            CHECK(!L::nextInputRestore(f.snapshot, restore, changed) && changed);
            CHECK(!f.prepare(function(5, 1)));
        } else {
            CHECK(L::nextInputRestore(f.snapshot, restore, changed) && !changed);
        }
    }
}
} // namespace

int main() {
    checkedRestoration();
    protectedInputsStayOutsideEditAndRestore();
    policyAndProvenance();
    failedTerminals();
    std::printf("input settings: %u checks passed\n", checks);
}
