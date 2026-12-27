// SPDX-License-Identifier: MIT
// Literal baseline/command vectors and adversarial owner terminals exercise the public core.
#include <MotorControlCAN/profiles/lichuan_c/PdoConfiguration.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace {
unsigned checks = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(x)) {                                                                                \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x);                           \
            std::abort();                                                                          \
        }                                                                                          \
    } while (false)
template <typename T> struct Saved {
    unsigned char bytes[sizeof(T)];
    explicit Saved(const T& value) { std::memcpy(bytes, &value, sizeof value); }
    void unchanged(const T& value) const { CHECK(std::memcmp(bytes, &value, sizeof value) == 0); }
};
const uint32_t baselineValues[9] = {0x181, 255, 100, 0, 3, 0x60410010, 0x60610008, 0x60640020, 0};
const uint32_t finalValues[9] = {0x181, 255, 100, 0, 2, 0x60410010, 0x60640020, 0x60640020, 0};
const uint16_t readIndex[9] = {0x1800, 0x1800, 0x1800, 0x1800, 0x1a00,
                               0x1a00, 0x1a00, 0x1a00, 0x1a00};
const uint8_t readSub[9] = {1, 2, 3, 5, 0, 1, 2, 3, 4};
const uint8_t readWidth[9] = {4, 1, 2, 2, 1, 4, 4, 4, 4};
const uint8_t writes[6][8] = {{0x23, 0x00, 0x18, 0x01, 0x81, 0x01, 0x00, 0x80},
                              {0x2f, 0x00, 0x1a, 0x00, 0x00, 0x00, 0x00, 0x00},
                              {0x23, 0x00, 0x1a, 0x01, 0x10, 0x00, 0x41, 0x60},
                              {0x23, 0x00, 0x1a, 0x02, 0x20, 0x00, 0x64, 0x60},
                              {0x2f, 0x00, 0x1a, 0x00, 0x02, 0x00, 0x00, 0x00},
                              {0x23, 0x00, 0x18, 0x01, 0x81, 0x01, 0x00, 0x00}};
C::SdoCompletion terminal(const C::SdoTransfer& t, uint64_t at, uint32_t value,
                          C::SdoOutcome outcome = C::SdoOutcome::SUCCESS, bool possible = true) {
    C::SdoCompletion e;
    e.transfer = t;
    e.outcome = outcome;
    e.nodeGeneration = 11;
    e.admittedUs = at;
    e.completedUs = at + 1;
    e.queued = e.transmissionPossible = e.transmissionConfirmed = possible;
    e.protocolAcknowledged = outcome == C::SdoOutcome::SUCCESS;
    e.effectPossible = possible;
    e.effectUncertain = possible && outcome != C::SdoOutcome::SUCCESS;
    if (outcome == C::SdoOutcome::SUCCESS && t.direction == C::SdoDirection::UPLOAD) {
        e.size = t.size;
        for (unsigned i = 0; i < e.size; ++i)
            e.data[i] = uint8_t(value >> (8 * i));
    }
    if (outcome == C::SdoOutcome::SERVER_ABORT) {
        e.abortValid = true;
        e.abortCode = 0xf1234567u;
    }
    return e;
}
struct Fixture {
    L::AxisReservation reservation;
    L::Tpdo1ConfigurationReview review;
    C::ObservationTime preOp;
    C::SdoCompletion baseline[9];
    L::ReadOptions options;
    M::Binding binding;
    L::Tpdo1ConfigurationContext context;
    // Default: the legacy map3-to-map2 overload. makeTimer() selects the request overload.
    L::Tpdo1ConfigurationRequest request;
    bool legacy = true;
    uint32_t expected[9];
    uint64_t now = 100;
    Fixture() {
        std::memcpy(expected, finalValues, sizeof expected);
        auto& t = reservation.target;
        auto& b = t.channel.binding;
        b.logicalAxisId = 17;
        b.endpoint.bus = 2;
        b.endpoint.profile = 41;
        b.endpoint.address = 1;
        b.bindingGeneration = 3;
        b.configurationGeneration = 7;
        t.channel.clientToServerId = 0x601;
        t.channel.serverToClientId = 0x581;
        t.nodeGeneration = 11;
        reservation.model = L::SettingsModel::CL86_C;
        reservation.owner = 3;
        reservation.sequence = 5;
        reservation.generation = 9;
        review.target = t;
        review.scope = L::PdoConfigurationScope::ISOLATED_EXPERIMENT;
        review.fixtureRecord = 1;
        review.firmwareRecord = 2;
        review.procedureRecord = 3;
        review.authorizationRecord = 4;
        preOp.present = true;
        preOp.receiveBoundsKnown = true;
        preOp.receivedEarliestUs = 10;
        preOp.receivedLatestUs = 15;
        preOp.processedUs = 20;
        preOp.generation = 11;
        options.responseTimeoutUs = 1000;
        binding = b;
        for (unsigned i = 0; i < 9; ++i) {
            C::SdoTransfer w;
            w.channel = t.channel;
            w.operation = w.request = 1;
            w.requirePreOperational = true;
            w.step = i + 1;
            w.index = readIndex[i];
            w.subindex = readSub[i];
            w.size = readWidth[i];
            w.deadlineUs = 1000;
            w.responseTimeoutUs = 100;
            baseline[i] = terminal(w, 30 + i * 2, baselineValues[i]);
        }
    }
    M::Status prepare(uint64_t deadline = 2000, uint64_t age = 10000) {
        if (legacy)
            return L::prepareTpdo1Configuration(context, reservation, review, baseline, 9,
                                                C::NmtState::PRE_OPERATIONAL, preOp, 9, now,
                                                deadline, options, age);
        return L::prepareTpdo1Configuration(context, reservation, review, request, baseline, 9,
                                            C::NmtState::PRE_OPERATIONAL, preOp, 9, now, deadline,
                                            options, age);
    }
    M::Status next(L::PreparedRead& p) {
        return L::nextPdoConfiguration(context, reservation, binding, C::NmtState::PRE_OPERATIONAL,
                                       preOp, now, p);
    }
    M::Status notice() {
        return L::notePdoConfigurationTransmission(context, reservation, binding,
                                                   C::NmtState::PRE_OPERATIONAL, preOp, now);
    }
    C::SdoCompletion success() {
        L::PreparedRead p;
        CHECK(next(p));
        CHECK(p.ready);
        const bool write = p.transfer.direction == C::SdoDirection::DOWNLOAD;
        if (write)
            CHECK(notice());
        C::SdoCompletion e = terminal(p.transfer, now, write ? 0 : expected[context.cursor]);
        now += 2;
        CHECK(L::advancePdoConfiguration(context, reservation, binding, e, now));
        return e;
    }
    void prefix(unsigned count) {
        for (unsigned i = 0; i < count; ++i)
            success();
    }
};
void exactSequenceAndPublication() {
    Fixture f;
    CHECK(f.context.retryClass == M::RetryClass::NOT_REPEATABLE);
    CHECK(f.prepare());
    // N: the six writes pass through a disabled PDO and a zero count, which a repeat would redo.
    CHECK(f.context.retryClass == M::RetryClass::NOT_REPEATABLE);
    CHECK(f.context.review.scope == L::PdoConfigurationScope::ISOLATED_EXPERIMENT);
    for (unsigned i = 0; i < 6; ++i) {
        L::PreparedRead p;
        CHECK(f.next(p));
        CHECK(p.ready);
        CHECK(p.transfer.step == i + 1 && p.transfer.channel.binding.configurationGeneration == 7);
        CHECK(p.transfer.requirePreOperational);
        M::Frame expected;
        expected.id = 0x601;
        expected.dlc = expected.payloadLength = 8;
        std::memcpy(expected.data, writes[i], 8);
        C::SdoExpectation e;
        e.channel = p.transfer.channel;
        e.index = p.transfer.index;
        e.subindex = p.transfer.subindex;
        e.width = p.transfer.size;
        e.direction = C::SdoDirection::DOWNLOAD;
        CHECK(C::checkRequest(expected, e));
        CHECK(std::memcmp(expected.data + 4, p.transfer.data, p.transfer.size) == 0);
        f.success();
        CHECK(f.binding.configurationGeneration == 8);
        CHECK(f.context.acknowledgedMask == (1u << (i + 1)) - 1);
        CHECK(!f.context.mapConfirmed && f.context.uncertain);
    }
    CHECK(f.context.state == L::PdoConfigurationState::READING_BACK);
    for (unsigned i = 0; i < 9; ++i) {
        L::PreparedRead p;
        CHECK(f.next(p));
        CHECK(p.transfer.step == 7 + i && p.transfer.index == readIndex[i]);
        CHECK(p.transfer.subindex == readSub[i] && p.transfer.size == readWidth[i]);
        CHECK(p.transfer.channel.binding.configurationGeneration == 8);
        f.success();
        CHECK(f.context.mapConfirmed == (i == 8));
    }
    CHECK(f.context.state == L::PdoConfigurationState::SUCCEEDED && !f.context.uncertain);
    CHECK(f.context.review.scope == L::PdoConfigurationScope::ISOLATED_EXPERIMENT);
    CHECK(f.context.request.transition == L::Tpdo1Transition::MAP3_TO_MAP2);
    CHECK(f.context.confirmedStep == 15 && f.context.firstEffectStep == 1 && !f.context.failedStep);
    C::PdoMapEvidence map;
    CHECK(L::getTpdo1Configuration(f.context, f.reservation, f.binding, f.now, 12, 42, map));
    CHECK(map.source == C::PdoMapSource::SDO_READBACK && map.route.layout.payloadLength == 6);
    CHECK(map.cobIdParameter == 0x181 && map.transmissionType == 255);
    CHECK(map.route.layout.mapping.words[0] == 0x60410010);
    CHECK(map.route.layout.mapping.words[1] == 0x60640020);
    M::Frame old;
    old.id = 0x181;
    old.dlc = old.payloadLength = 7;
    C::PdoSample sample;
    CHECK(!C::decodePdo(old, map.route, sample));
    // A six-byte envelope can decode; this API produces no sample-retirement proof.
    old.dlc = old.payloadLength = 6;
    CHECK(C::decodePdo(old, map.route, sample));
    L::PreparedRead p;
    CHECK(f.next(p) && !p.ready);
    Saved<L::Tpdo1ConfigurationContext> saved(f.context);
    CHECK(!L::advancePdoConfiguration(f.context, M::ReadOutcome::CANCELLED, f.now));
    saved.unchanged(f.context);
    Saved<C::PdoMapEvidence> oldMap(map);
    CHECK(!L::getTpdo1Configuration(f.context, f.reservation, f.binding, f.now, 0, 42, map));
    oldMap.unchanged(map);
    CHECK(!L::getTpdo1Configuration(f.context, f.reservation, f.binding, 20000, 12, 42, map));
    oldMap.unchanged(map);
}
void baselineProvenanceAndNmt() {
    for (unsigned slot = 0; slot < 9; ++slot) {
        Fixture f;
        f.baseline[slot].transfer.uploadSize = C::SdoUploadSize::SERVER_INDICATED;
        Saved<L::Tpdo1ConfigurationContext> saved(f.context);
        CHECK(!f.prepare());
        saved.unchanged(f.context);
        f = Fixture();
        f.baseline[slot].admittedUs = 19;
        CHECK(!f.prepare());
        f = Fixture();
        f.baseline[slot].transfer.channel.binding.configurationGeneration++;
        CHECK(!f.prepare());
        f = Fixture();
        f.baseline[slot].nodeGeneration++;
        CHECK(!f.prepare());
        f = Fixture();
        f.baseline[slot].size = 0;
        CHECK(!f.prepare());
        f = Fixture();
        f.baseline[slot].transfer.requirePreOperational = false;
        CHECK(!f.prepare());
    }
    Fixture f;
    f.review.scope = L::PdoConfigurationScope::UNQUALIFIED;
    CHECK(!f.prepare());
    f = Fixture();
    f.review.firmwareRecord = 0;
    CHECK(!f.prepare());
    f = Fixture();
    f.review.target.nodeGeneration++;
    CHECK(!f.prepare());
    f = Fixture();
    f.preOp.receivedTimeKnown = true;
    CHECK(!f.prepare());
    f = Fixture();
    f.preOp.receivedLatestUs = 21;
    CHECK(!f.prepare());
    f = Fixture();
    f.preOp.receivedEarliestUs = 16;
    CHECK(!f.prepare());
    f = Fixture();
    f.preOp.generation++;
    CHECK(!f.prepare());
    f = Fixture();
    CHECK(!f.prepare(2000, 89));
    CHECK(f.prepare(2000, 90));
    f = Fixture();
    f.preOp.receiveBoundsKnown = false;
    f.preOp.receivedTimeKnown = true;
    f.preOp.receivedUs = 15;
    CHECK(f.prepare());
    f = Fixture();
    f.reservation.target.channel.binding.configurationGeneration = UINT32_MAX;
    f.review.target = f.reservation.target;
    CHECK(!f.prepare());
    f = Fixture();
    CHECK(f.prepare());
    L::PreparedRead p;
    Saved<L::PreparedRead> saved(p);
    CHECK(!L::nextPdoConfiguration(f.context, f.reservation, f.binding, C::NmtState::OPERATIONAL,
                                   f.preOp, f.now, p));
    saved.unchanged(p);
    f.reservation.generation++;
    CHECK(!f.next(p));
    saved.unchanged(p);
}
void everyServiceFailureAndReadbackMismatch() {
    const C::SdoOutcome failures[] = {C::SdoOutcome::SERVER_ABORT, C::SdoOutcome::TIMEOUT,
                                      C::SdoOutcome::CANCELLED,    C::SdoOutcome::REBOOT,
                                      C::SdoOutcome::BUS_OFF,      C::SdoOutcome::TRANSPORT_ERROR,
                                      C::SdoOutcome::CLIENT_ABORT};
    for (unsigned at = 0; at < 15; ++at) {
        for (C::SdoOutcome why : failures) {
            Fixture f;
            CHECK(f.prepare());
            f.prefix(at);
            L::PreparedRead p;
            CHECK(f.next(p));
            if (at < 6)
                CHECK(f.notice());
            C::SdoCompletion e = terminal(p.transfer, f.now, 0, why);
            f.now += 2;
            CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
            CHECK(f.context.state == L::PdoConfigurationState::FAILED && !f.context.mapConfirmed);
            CHECK(f.context.uncertain && f.context.evidencePresent);
            CHECK(f.context.evidence.outcome == why && f.context.evidence.abortCode == e.abortCode);
            CHECK(f.context.acknowledgedMask == (at < 6 ? (1u << at) - 1 : 0x3fu));
            // The step that ended it, the confirmed prefix and the first possible write stay.
            CHECK(f.context.failedStep == at + 1 && f.context.confirmedStep == at);
            CHECK(f.context.firstEffectStep == 1);
            CHECK(f.context.outcome ==
                  (why == C::SdoOutcome::SERVER_ABORT   ? M::ReadOutcome::PROTOCOL_REJECTED
                   : why == C::SdoOutcome::TIMEOUT      ? M::ReadOutcome::SERVICE_TIMEOUT
                   : why == C::SdoOutcome::CANCELLED    ? M::ReadOutcome::CANCELLED
                   : why == C::SdoOutcome::REBOOT       ? M::ReadOutcome::INVALIDATED
                   : why == C::SdoOutcome::CLIENT_ABORT ? M::ReadOutcome::REPLY_ERROR
                                                        : M::ReadOutcome::TRANSPORT_ERROR));
            CHECK(f.next(p) && !p.ready); // No rollback, retry or second write.
        }
        if (at >= 6) {
            Fixture f;
            CHECK(f.prepare());
            f.prefix(at);
            L::PreparedRead p;
            CHECK(f.next(p));
            C::SdoCompletion e = terminal(p.transfer, f.now, finalValues[at - 6] ^ 1u);
            f.now += 2;
            CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
            CHECK(f.context.outcome == M::ReadOutcome::REPLY_ERROR && f.context.uncertain);
        }
    }
}
void cancellationCorrelationEpochAndDeadline() {
    for (unsigned at = 0; at < 15; ++at) {
        Fixture f;
        CHECK(f.prepare());
        f.prefix(at);
        CHECK(L::advancePdoConfiguration(f.context, M::ReadOutcome::CANCELLED, f.now));
        CHECK(f.context.uncertain == (at != 0));
        CHECK(!f.context.mapConfirmed);
    }
    Fixture f;
    CHECK(f.prepare());
    L::PreparedRead p;
    CHECK(f.next(p));
    C::SdoCompletion e = terminal(p.transfer, f.now, 0, C::SdoOutcome::TRANSPORT_ERROR, false);
    f.now += 2;
    CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
    CHECK(!f.context.effectsPossible && !f.context.uncertain &&
          f.binding.configurationGeneration == 7);
    f = Fixture();
    CHECK(f.prepare());
    CHECK(f.next(p));
    CHECK(f.notice());
    Saved<L::Tpdo1ConfigurationContext> saved(f.context);
    CHECK(!f.notice());
    saved.unchanged(f.context);
    e = terminal(p.transfer, f.now, 0);
    e.transfer.step++;
    f.now += 2;
    CHECK(!L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
    saved.unchanged(f.context);
    e.transfer.step--;
    e.protocolAcknowledged = false;
    CHECK(!L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
    saved.unchanged(f.context);
    e.protocolAcknowledged = true;
    e.nodeGeneration++;
    CHECK(!L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
    saved.unchanged(f.context);
    e.nodeGeneration--;
    CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
    f.prefix(5);
    CHECK(f.next(p));
    e = terminal(p.transfer, f.now, finalValues[0]);
    e.transfer.channel.binding.configurationGeneration = 7;
    f.now += 2;
    saved = Saved<L::Tpdo1ConfigurationContext>(f.context);
    CHECK(!L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
    saved.unchanged(f.context);
    f = Fixture();
    CHECK(f.prepare(102));
    CHECK(f.next(p));
    CHECK(f.notice());
    e = terminal(p.transfer, 100, 0);
    f.now = 102;
    CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
    CHECK(f.context.outcome == M::ReadOutcome::DEADLINE && f.context.acknowledgedMask == 1);
    CHECK(f.context.uncertain && !f.context.mapConfirmed);
    f = Fixture();
    CHECK(f.prepare());
    CHECK(f.notice());
    CHECK(L::advancePdoConfiguration(f.context, M::ReadOutcome::INVALIDATED, f.now));
    CHECK(f.context.uncertain && f.context.acknowledgedMask == 0);
}
// ---- EVENT_TIMER: one 1800:05 write between the two measured raw literals.
void setValue(C::SdoCompletion& e, uint32_t value) {
    for (unsigned i = 0; i < e.size; ++i)
        e.data[i] = uint8_t(value >> (8 * i));
}
uint32_t other(L::Tpdo1EventTimerRaw target) {
    return target == L::Tpdo1EventTimerRaw::RAW_0 ? 100 : 0;
}
// The request overload, with the baseline holding the literal other than the target.
void makeTimer(Fixture& f, L::Tpdo1EventTimerRaw target) {
    f.legacy = false;
    f.request.transition = L::Tpdo1Transition::EVENT_TIMER;
    f.request.eventTimer = target;
    setValue(f.baseline[3], other(target));
    std::memcpy(f.expected, baselineValues, sizeof f.expected);
    f.expected[3] = uint32_t(target);
}
Fixture timer(L::Tpdo1EventTimerRaw target = L::Tpdo1EventTimerRaw::RAW_100) {
    Fixture f;
    makeTimer(f, target);
    return f;
}
bool refusedAs(const M::Status& s, M::ReadError detail) {
    return !s && s.code == M::Err::INVALID_CONFIG && s.detail == int32_t(detail);
}
void timerSequenceAndPublication() {
    const L::Tpdo1EventTimerRaw targets[] = {L::Tpdo1EventTimerRaw::RAW_100,
                                             L::Tpdo1EventTimerRaw::RAW_0};
    for (L::Tpdo1EventTimerRaw target : targets) {
        Fixture f = timer(target);
        CHECK(f.prepare());
        // W: one absolute 1800:05 value, confirmed by the nine-field readback.
        CHECK(f.context.retryClass == M::RetryClass::IDEMPOTENT_SETTING);
        CHECK(f.context.request.transition == L::Tpdo1Transition::EVENT_TIMER);
        CHECK(f.context.request.eventTimer == target && f.context.original[3] == other(target));
        CHECK(f.context.state == L::PdoConfigurationState::WRITING && !f.context.effectsPossible);
        L::PreparedRead p;
        CHECK(f.next(p) && p.ready);
        CHECK(p.transfer.step == 1 && p.transfer.direction == C::SdoDirection::DOWNLOAD);
        CHECK(p.transfer.index == 0x1800 && p.transfer.subindex == 5 && p.transfer.size == 2);
        CHECK(p.transfer.requirePreOperational && p.transfer.operation == 9);
        CHECK(p.transfer.channel.binding.configurationGeneration == 7 &&
              p.transfer.deadlineUs == 2000);
        // Literal expedited two-byte download, as the bench sent it (1316Z, 1317Z).
        const uint8_t lo = target == L::Tpdo1EventTimerRaw::RAW_100 ? 0x64 : 0x00;
        const uint8_t bytes[8] = {0x2b, 0x00, 0x18, 0x05, lo, 0x00, 0x00, 0x00};
        M::Frame expected;
        expected.id = 0x601;
        expected.dlc = expected.payloadLength = 8;
        std::memcpy(expected.data, bytes, 8);
        C::SdoExpectation e;
        e.channel = p.transfer.channel;
        e.index = 0x1800;
        e.subindex = 5;
        e.width = 2;
        e.direction = C::SdoDirection::DOWNLOAD;
        CHECK(C::checkRequest(expected, e));
        CHECK(std::memcmp(expected.data + 4, p.transfer.data, 2) == 0);
        f.success();
        CHECK(f.binding.configurationGeneration == 8 && f.context.firstEffectStep == 1);
        CHECK(f.context.acknowledgedMask == 1 && f.context.confirmedStep == 1);
        CHECK(f.context.state == L::PdoConfigurationState::READING_BACK && f.context.uncertain);
        for (unsigned i = 0; i < 9; ++i) {
            CHECK(f.next(p) && p.ready);
            CHECK(p.transfer.step == 2 + i && p.transfer.direction == C::SdoDirection::UPLOAD);
            CHECK(p.transfer.index == readIndex[i] && p.transfer.subindex == readSub[i]);
            CHECK(p.transfer.size == readWidth[i] && p.transfer.requirePreOperational);
            CHECK(p.transfer.channel.binding.configurationGeneration == 8);
            C::PdoMapEvidence early;
            CHECK(!L::getTpdo1Configuration(f.context, f.reservation, f.binding, f.now, 12, 42,
                                            early)); // Never before the ninth matched read.
            f.success();
            CHECK(f.context.confirmedStep == 2 + i && f.context.mapConfirmed == (i == 8));
        }
        CHECK(f.context.state == L::PdoConfigurationState::SUCCEEDED && !f.context.uncertain);
        CHECK(!f.context.failedStep && f.context.readback[3] == uint32_t(target));
        C::PdoMapEvidence map;
        L::Tpdo1EventTimerRaw confirmed = target == L::Tpdo1EventTimerRaw::RAW_0
                                              ? L::Tpdo1EventTimerRaw::RAW_100
                                              : L::Tpdo1EventTimerRaw::RAW_0;
        CHECK(L::getTpdo1Configuration(f.context, f.reservation, f.binding, f.now, 12, 42, map,
                                       confirmed));
        CHECK(confirmed == target);
        CHECK(map.source == C::PdoMapSource::SDO_READBACK && map.route.generation == 12);
        CHECK(map.route.binding.configurationGeneration == 8 && map.evidenceId == 42);
        CHECK(map.route.cobId == 0x181 && map.cobIdParameter == 0x181 &&
              map.transmissionType == 255);
        CHECK(map.route.layout.mapping.count == 3 && map.route.layout.payloadLength == 7);
        CHECK(map.route.layout.mapping.words[0] == 0x60410010 &&
              map.route.layout.mapping.words[1] == 0x60610008 &&
              map.route.layout.mapping.words[2] == 0x60640020);
        // The published map decodes a seven-byte frame. That is layout only: an old frame on the
        // same identifier decodes the same way, and nothing here qualifies it as a fresh sample.
        M::Frame old;
        old.id = 0x181;
        old.dlc = old.payloadLength = 7;
        C::PdoSample sample;
        CHECK(C::decodePdo(old, map.route, sample));
        old.dlc = old.payloadLength = 6;
        CHECK(!C::decodePdo(old, map.route, sample));
        // Publication fails unchanged on a zero epoch, a stale readback or an aliased literal.
        const Saved<C::PdoMapEvidence> kept(map);
        L::Tpdo1EventTimerRaw unchanged = L::Tpdo1EventTimerRaw::RAW_0;
        CHECK(!L::getTpdo1Configuration(f.context, f.reservation, f.binding, f.now, 0, 42, map,
                                        unchanged));
        CHECK(!L::getTpdo1Configuration(f.context, f.reservation, f.binding, 20000, 12, 42, map,
                                        unchanged));
        L::Tpdo1EventTimerRaw* inside = reinterpret_cast<L::Tpdo1EventTimerRaw*>(&map);
        CHECK(refusedAs(L::getTpdo1Configuration(f.context, f.reservation, f.binding, f.now, 12,
                                                 42, map, *inside),
                        M::ReadError::OVERLAP));
        kept.unchanged(map);
        CHECK(unchanged == L::Tpdo1EventTimerRaw::RAW_0);
        CHECK(f.next(p) && !p.ready); // A terminal yields nothing: no second write, no rollback.
    }
    // The bench caller's scope, FIXTURE_QUALIFIED, is retained, never derived from success.
    Fixture f = timer();
    f.review.scope = L::PdoConfigurationScope::FIXTURE_QUALIFIED;
    CHECK(f.prepare() && f.context.review.scope == L::PdoConfigurationScope::FIXTURE_QUALIFIED);
}
void timerRequestAndBaselineRejections() {
    // Only the two literals, and only the change from one to the other.
    const uint16_t literals[] = {1, 10, 99, 101, 200, 1000, 65535};
    for (uint16_t value : literals) {
        Fixture f = timer();
        f.request.eventTimer = L::Tpdo1EventTimerRaw(value);
        const Saved<L::Tpdo1ConfigurationContext> saved(f.context);
        CHECK(refusedAs(f.prepare(), M::ReadError::ARGUMENT));
        saved.unchanged(f.context);
    }
    {
        Fixture f = timer();
        f.request.transition = L::Tpdo1Transition::NONE;
        CHECK(refusedAs(f.prepare(), M::ReadError::ARGUMENT));
        f = Fixture();
        f.legacy = false; // A default request names no transition.
        CHECK(refusedAs(f.prepare(), M::ReadError::ARGUMENT));
        f.request.transition = L::Tpdo1Transition::MAP3_TO_MAP2;
        f.request.eventTimer = L::Tpdo1EventTimerRaw::RAW_100; // The map change keeps event 0.
        CHECK(refusedAs(f.prepare(), M::ReadError::ARGUMENT));
        f.request.eventTimer = L::Tpdo1EventTimerRaw::RAW_0;
        CHECK(f.prepare()); // The request form of the existing map change.
        f = Fixture();
        f.legacy = false;
        f.request.transition = L::Tpdo1Transition(255);
        CHECK(refusedAs(f.prepare(), M::ReadError::ARGUMENT));
    }
    // Baseline values: each case alone leaves the context unchanged with VALUE.
    struct Case {
        unsigned slot;
        uint32_t value;
    };
    const Case cases[] = {
        {3, 100},        // Already the target: no measured transition, so no write.
        {3, 200},        // Measured in packet 6 but not supported.
        {3, 10},         // Likewise.
        {0, 0x182},      // Another node's identifier on this node: changed nothing.
        {0, 0x80000181}, // PDO not valid.
        {0, 0x40000181}, // Bit 30 differs from the measured specimens.
        {0, 0x20000181}, // Extended-frame flag.
        {0, 0x201},      // Not the TPDO1 default identifier of node 1.
        {1, 254},        // Transmission type.
        {1, 1},          // A SYNC type.
        {2, 0},          // Inhibit.
        {4, 2},          // Count two, as after the map change.
        {4, 4},          // Count four.
        {4, 0},          // Disabled map.
        {5, 0x60410008}, // Width of an active word.
        {6, 0x60640020}, // Another active word.
        {7, 0x606c0020}, // Another active word.
        {8, 0x60640020}, // Inactive slot four not zero.
    };
    for (const Case& c : cases) {
        Fixture f = timer(L::Tpdo1EventTimerRaw::RAW_100);
        setValue(f.baseline[c.slot], c.value);
        const Saved<L::Tpdo1ConfigurationContext> saved(f.context);
        CHECK(refusedAs(f.prepare(), M::ReadError::VALUE));
        saved.unchanged(f.context);
    }
    // The reverse direction refuses a baseline already at 0 and one at 200.
    const uint32_t reverse[] = {0, 200};
    for (uint32_t value : reverse) {
        Fixture f = timer(L::Tpdo1EventTimerRaw::RAW_0);
        setValue(f.baseline[3], value);
        CHECK(refusedAs(f.prepare(), M::ReadError::VALUE));
    }
    // The map change keeps accepting bit 30, which the timer change does not.
    {
        Fixture f;
        setValue(f.baseline[0], 0x40000181);
        CHECK(f.prepare());
    }
    // Node 2's measured identifier is 0x182, checked against the reservation's own node.
    {
        Fixture f = timer();
        auto& b = f.reservation.target.channel.binding;
        b.endpoint.address = 2;
        f.reservation.target.channel.clientToServerId = 0x602;
        f.reservation.target.channel.serverToClientId = 0x582;
        f.review.target = f.reservation.target;
        for (auto& e : f.baseline)
            e.transfer.channel = f.reservation.target.channel;
        setValue(f.baseline[0], 0x182);
        f.binding = b;
        CHECK(f.prepare());
        setValue(f.baseline[0], 0x181); // Node 1's identifier, a collision if written here.
        CHECK(refusedAs(f.prepare(), M::ReadError::VALUE));
    }
    // A width or format other than the EDS's is not this provenance, before any value check.
    for (unsigned slot = 0; slot < 9; ++slot) {
        Fixture f = timer();
        f.baseline[slot].transfer.size = uint8_t(readWidth[slot] == 4 ? 2 : 4);
        f.baseline[slot].size = f.baseline[slot].transfer.size;
        CHECK(refusedAs(f.prepare(), M::ReadError::CORRELATION));
        f = timer();
        f.baseline[slot].transfer.uploadSize = C::SdoUploadSize::SERVER_INDICATED;
        CHECK(refusedAs(f.prepare(), M::ReadError::CORRELATION));
        f = timer();
        f.baseline[slot].transfer.channel.binding.configurationGeneration++;
        CHECK(refusedAs(f.prepare(), M::ReadError::CORRELATION));
        f = timer();
        f.baseline[slot].nodeGeneration++;
        CHECK(refusedAs(f.prepare(), M::ReadError::CORRELATION));
        f = timer();
        f.baseline[slot].admittedUs = 19; // Before the Pre-operational observation.
        CHECK(refusedAs(f.prepare(), M::ReadError::CORRELATION));
    }
    // Reservation, NMT, deadline, budgets and aliasing reject before the baseline is examined.
    {
        Fixture f = timer();
        f.reservation.model = L::SettingsModel::UNKNOWN;
        CHECK(refusedAs(f.prepare(), M::ReadError::ARGUMENT));
        // Every event-timer measurement is CL86-C: OL86-C refuses before the baseline is examined,
        // even a baseline that would also fail its values. The map change keeps its model scope.
        for (unsigned bad = 0; bad < 2; ++bad) {
            f = timer();
            f.reservation.model = L::SettingsModel::OL86_C;
            if (bad)
                setValue(f.baseline[2], 0);
            const Saved<L::Tpdo1ConfigurationContext> kept(f.context);
            const M::Status model = f.prepare();
            CHECK(!model && model.code == M::Err::UNSUPPORTED &&
                  model.detail == int32_t(M::ReadError::TARGET));
            kept.unchanged(f.context);
        }
        f = Fixture();
        f.reservation.model = L::SettingsModel::OL86_C;
        CHECK(f.prepare());
        f = timer();
        CHECK(refusedAs(f.prepare(f.now), M::ReadError::ARGUMENT));
        f = timer();
        f.options.responseTimeoutUs = 0;
        CHECK(refusedAs(f.prepare(), M::ReadError::ARGUMENT));
        f = timer();
        f.preOp.generation++;
        CHECK(refusedAs(f.prepare(), M::ReadError::ARGUMENT));
        f = timer();
        CHECK(refusedAs(f.prepare(2000, 89), M::ReadError::ARGUMENT)); // Stale Pre-operational.
        f = timer();
        f.review.authorizationRecord = 0;
        CHECK(refusedAs(f.prepare(), M::ReadError::ARGUMENT));
        f = timer();
        CHECK(refusedAs(L::prepareTpdo1Configuration(f.context, f.reservation, f.review, f.request,
                                                     f.baseline, 9, C::NmtState::OPERATIONAL,
                                                     f.preOp, 9, f.now, 2000, f.options, 10000),
                        M::ReadError::ARGUMENT));
        f = timer();
        CHECK(refusedAs(L::prepareTpdo1Configuration(f.context, f.reservation, f.review, f.request,
                                                     f.baseline, 8, C::NmtState::PRE_OPERATIONAL,
                                                     f.preOp, 9, f.now, 2000, f.options, 10000),
                        M::ReadError::ARGUMENT));
        f = timer();
        const L::Tpdo1ConfigurationRequest* inside =
            reinterpret_cast<const L::Tpdo1ConfigurationRequest*>(&f.context);
        CHECK(refusedAs(L::prepareTpdo1Configuration(f.context, f.reservation, f.review, *inside,
                                                     f.baseline, 9, C::NmtState::PRE_OPERATIONAL,
                                                     f.preOp, 9, f.now, 2000, f.options, 10000),
                        M::ReadError::OVERLAP));
        // A binding whose profile identity cannot represent the published map.
        f = timer();
        f.reservation.target.channel.binding.endpoint.profile = 0;
        f.review.target = f.reservation.target;
        for (auto& e : f.baseline)
            e.transfer.channel = f.reservation.target.channel;
        const Saved<L::Tpdo1ConfigurationContext> saved(f.context);
        CHECK(!f.prepare());
        saved.unchanged(f.context);
    }
}
void timerFailureAtEveryStep() {
    const C::SdoOutcome failures[] = {C::SdoOutcome::SERVER_ABORT,    C::SdoOutcome::TIMEOUT,
                                      C::SdoOutcome::CANCELLED,       C::SdoOutcome::REBOOT,
                                      C::SdoOutcome::BUS_OFF,         C::SdoOutcome::TRANSPORT_ERROR,
                                      C::SdoOutcome::CLIENT_ABORT,
                                      C::SdoOutcome::BINDING_INVALIDATED};
    for (unsigned at = 0; at < 10; ++at) {
        for (C::SdoOutcome why : failures) {
            Fixture f = timer();
            CHECK(f.prepare());
            f.prefix(at);
            L::PreparedRead p;
            CHECK(f.next(p) && p.ready);
            if (at == 0)
                CHECK(f.notice());
            C::SdoCompletion e = terminal(p.transfer, f.now, 0, why);
            f.now += 2;
            CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
            CHECK(f.context.state == L::PdoConfigurationState::FAILED && !f.context.mapConfirmed);
            CHECK(f.context.failedStep == at + 1 && f.context.confirmedStep == at);
            CHECK(f.context.firstEffectStep == 1 && f.context.uncertain);
            CHECK(f.context.acknowledgedMask == (at ? 1u : 0u));
            CHECK(f.context.evidencePresent && f.context.evidence.outcome == why);
            CHECK(f.context.evidence.transfer.step == at + 1);
            if (why == C::SdoOutcome::SERVER_ABORT)
                CHECK(f.context.evidence.abortValid && f.context.evidence.abortCode == 0xf1234567u &&
                      f.context.status.code == M::Err::PROTOCOL_ERROR);
            CHECK(f.next(p) && !p.ready); // No retry, rollback or second write.
            C::PdoMapEvidence map;
            const Saved<C::PdoMapEvidence> blank(map);
            CHECK(!L::getTpdo1Configuration(f.context, f.reservation, f.binding, f.now, 12, 42,
                                            map));
            blank.unchanged(map);
        }
        if (at) {
            // Readback contradicting the write or a preserved field: REPLY_ERROR, never success.
            Fixture f = timer();
            CHECK(f.prepare());
            f.prefix(at);
            L::PreparedRead p;
            CHECK(f.next(p));
            C::SdoCompletion e = terminal(p.transfer, f.now, f.expected[at - 1] ^ 0x40u);
            f.now += 2;
            CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
            CHECK(f.context.outcome == M::ReadOutcome::REPLY_ERROR && f.context.uncertain);
            CHECK(f.context.failedStep == at + 1 && f.context.readbackCount == at);
            CHECK(!f.context.mapConfirmed && f.next(p) && !p.ready);
        }
    }
    // A write refused before any possible TX changes no configuration epoch.
    Fixture f = timer();
    CHECK(f.prepare());
    L::PreparedRead p;
    CHECK(f.next(p));
    C::SdoCompletion e = terminal(p.transfer, f.now, 0, C::SdoOutcome::TRANSPORT_ERROR, false);
    f.now += 2;
    CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
    CHECK(!f.context.effectsPossible && !f.context.uncertain && !f.context.firstEffectStep);
    CHECK(f.context.failedStep == 1 && f.binding.configurationGeneration == 7);
    // A terminal claiming possible TX that was never noted does not correlate.
    f = timer();
    CHECK(f.prepare());
    CHECK(f.next(p));
    e = terminal(p.transfer, f.now, 0);
    f.now += 2;
    Saved<L::Tpdo1ConfigurationContext> saved(f.context);
    CHECK(refusedAs(L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now),
                    M::ReadError::CORRELATION));
    saved.unchanged(f.context);
}
void timerCancellationDeadlineAndGenerations() {
    for (unsigned at = 0; at <= 10; ++at) {
        Fixture f = timer();
        CHECK(f.prepare());
        f.prefix(at);
        if (at == 10) {
            CHECK(!L::advancePdoConfiguration(f.context, M::ReadOutcome::CANCELLED, f.now));
            continue;
        }
        CHECK(L::advancePdoConfiguration(f.context, M::ReadOutcome::CANCELLED, f.now));
        CHECK(f.context.outcome == M::ReadOutcome::CANCELLED && !f.context.mapConfirmed);
        CHECK(f.context.uncertain == (at != 0) && f.context.failedStep == at + 1);
        CHECK(f.context.confirmedStep == at && f.context.evidencePresent == (at != 0));
    }
    // Cancelled after the possible TX of the write but before its terminal: effect unknown.
    Fixture f = timer();
    CHECK(f.prepare());
    L::PreparedRead p;
    CHECK(f.next(p) && f.notice());
    Saved<L::Tpdo1ConfigurationContext> saved(f.context);
    CHECK(!f.notice()); // One notice per step.
    saved.unchanged(f.context);
    CHECK(L::advancePdoConfiguration(f.context, M::ReadOutcome::INVALIDATED, f.now));
    CHECK(f.context.uncertain && f.context.failedStep == 1 && f.context.firstEffectStep == 1);
    CHECK(!f.context.acknowledgedMask && !f.context.evidencePresent);
    CHECK(f.binding.configurationGeneration == 8); // The withdrawal at possible TX stays.
    // Deadline: an acknowledgement completing before the cutoff, consumed at it, is retained but
    // confirms nothing.
    f = timer();
    CHECK(f.prepare(102));
    CHECK(f.next(p) && f.notice());
    C::SdoCompletion e = terminal(p.transfer, 100, 0);
    f.now = 102;
    CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
    CHECK(f.context.outcome == M::ReadOutcome::DEADLINE && f.context.acknowledgedMask == 1);
    CHECK(f.context.confirmedStep == 0 && f.context.failedStep == 1 && f.context.uncertain);
    // A local deadline withdrawal before the cutoff is refused; at it, it ends the sequence.
    f = timer();
    CHECK(f.prepare(200));
    CHECK(!L::advancePdoConfiguration(f.context, M::ReadOutcome::DEADLINE, 199));
    CHECK(L::advancePdoConfiguration(f.context, M::ReadOutcome::CANCELLED, 200));
    CHECK(f.context.outcome == M::ReadOutcome::DEADLINE);
    // Wrong generations, reservation, binding and NMT reject without change.
    f = timer();
    CHECK(f.prepare());
    f.prefix(1);
    CHECK(f.next(p));
    e = terminal(p.transfer, f.now, f.expected[0]);
    f.now += 2;
    saved = Saved<L::Tpdo1ConfigurationContext>(f.context);
    C::SdoCompletion wrong = e;
    wrong.transfer.channel.binding.configurationGeneration = 7; // Old epoch after the write.
    CHECK(refusedAs(L::advancePdoConfiguration(f.context, f.reservation, f.binding, wrong, f.now),
                    M::ReadError::CORRELATION));
    wrong = e;
    wrong.nodeGeneration++; // A reply from after a reboot.
    CHECK(!L::advancePdoConfiguration(f.context, f.reservation, f.binding, wrong, f.now));
    wrong = e;
    wrong.transfer.operation++; // Another operation's terminal.
    CHECK(!L::advancePdoConfiguration(f.context, f.reservation, f.binding, wrong, f.now));
    wrong = e;
    wrong.transfer.step = 1; // The write's step again: a late duplicate is not this read.
    CHECK(!L::advancePdoConfiguration(f.context, f.reservation, f.binding, wrong, f.now));
    M::Binding rebound = f.binding;
    rebound.bindingGeneration++;
    CHECK(refusedAs(L::advancePdoConfiguration(f.context, f.reservation, rebound, e, f.now),
                    M::ReadError::TARGET));
    L::AxisReservation other = f.reservation;
    other.generation++;
    CHECK(refusedAs(L::advancePdoConfiguration(f.context, other, f.binding, e, f.now),
                    M::ReadError::TARGET));
    saved.unchanged(f.context);
    L::PreparedRead out;
    const Saved<L::PreparedRead> blank(out);
    CHECK(refusedAs(L::nextPdoConfiguration(f.context, f.reservation, f.binding,
                                            C::NmtState::OPERATIONAL, f.preOp, f.now, out),
                    M::ReadError::TIME));
    CHECK(refusedAs(L::nextPdoConfiguration(f.context, f.reservation, rebound,
                                            C::NmtState::PRE_OPERATIONAL, f.preOp, f.now, out),
                    M::ReadError::TARGET));
    blank.unchanged(out);
    CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
    // An edited frozen request is no longer this context.
    f.context.request.eventTimer = L::Tpdo1EventTimerRaw(200);
    CHECK(refusedAs(f.next(out), M::ReadError::STATE));
}
// Type 1 is an explicit experiment candidate, not measured firmware behavior.
Fixture transmissionType(L::Tpdo1TransmissionTypeRaw target = L::Tpdo1TransmissionTypeRaw::RAW_1) {
    Fixture f;
    f.legacy = false;
    f.request.transition = L::Tpdo1Transition::TRANSMISSION_TYPE;
    f.request.transmissionType = target;
    setValue(f.baseline[1], target == L::Tpdo1TransmissionTypeRaw::RAW_1 ? 255 : 1);
    std::memcpy(f.expected, baselineValues, sizeof f.expected);
    f.expected[1] = uint32_t(target);
    return f;
}
void transmissionTypeSequenceAndRestore() {
    const L::Tpdo1TransmissionTypeRaw targets[] = {L::Tpdo1TransmissionTypeRaw::RAW_1,
                                                   L::Tpdo1TransmissionTypeRaw::RAW_255};
    for (L::Tpdo1TransmissionTypeRaw target : targets) {
        Fixture f = transmissionType(target);
        CHECK(f.prepare());
        CHECK(f.context.retryClass == M::RetryClass::IDEMPOTENT_SETTING);
        // Changing the caller request after preparation cannot alter admitted intent.
        f.request.transmissionType = L::Tpdo1TransmissionTypeRaw(99);
        L::PreparedRead p;
        CHECK(f.next(p) && p.ready);
        CHECK(p.transfer.direction == C::SdoDirection::DOWNLOAD && p.transfer.step == 1);
        CHECK(p.transfer.index == 0x1800 && p.transfer.subindex == 2 && p.transfer.size == 1);
        CHECK(p.transfer.data[0] == uint8_t(target));
        CHECK(p.transfer.requirePreOperational && p.transfer.channel.binding.configurationGeneration == 7);
        const uint8_t bytes[8] = {0x2f, 0x00, 0x18, 0x02, uint8_t(target), 0, 0, 0};
        M::Frame frame;
        frame.id = 0x601;
        frame.dlc = frame.payloadLength = 8;
        std::memcpy(frame.data, bytes, sizeof bytes);
        C::SdoExpectation expected;
        expected.channel = p.transfer.channel;
        expected.index = 0x1800;
        expected.subindex = 2;
        expected.width = 1;
        expected.direction = C::SdoDirection::DOWNLOAD;
        CHECK(C::checkRequest(frame, expected));
        // A terminal claiming possible TX without the confidence-withdrawal notice is rejected.
        const C::SdoCompletion ack = terminal(p.transfer, f.now, 0);
        const Saved<L::Tpdo1ConfigurationContext> unnoted(f.context);
        CHECK(!L::advancePdoConfiguration(f.context, f.reservation, f.binding, ack, f.now + 1));
        unnoted.unchanged(f.context);
        CHECK(f.notice());
        CHECK(f.binding.configurationGeneration == 8 && f.context.effectsPossible && f.context.uncertain);
        CHECK(!f.context.mapConfirmed && f.context.firstEffectStep == 1);
        f.now += 2;
        CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, ack, f.now));
        CHECK(f.context.state == L::PdoConfigurationState::READING_BACK);
        CHECK(f.context.acknowledgedMask == 1 && !f.context.mapConfirmed);
        for (unsigned i = 0; i < 9; ++i) {
            CHECK(f.next(p) && p.ready);
            CHECK(p.transfer.direction == C::SdoDirection::UPLOAD);
            CHECK(p.transfer.step == 2 + i && p.transfer.index == readIndex[i]);
            CHECK(p.transfer.subindex == readSub[i] && p.transfer.size == readWidth[i]);
            CHECK(p.transfer.channel.binding.configurationGeneration == 8);
            f.success();
        }
        CHECK(f.context.state == L::PdoConfigurationState::SUCCEEDED && !f.context.uncertain);
        CHECK(f.context.review.scope == L::PdoConfigurationScope::ISOLATED_EXPERIMENT);
        CHECK(f.context.confirmedStep == 10 && f.context.readback[1] == uint32_t(target));
        C::PdoMapEvidence map;
        L::Tpdo1EventTimerRaw event = L::Tpdo1EventTimerRaw::RAW_100;
        CHECK(L::getTpdo1Configuration(f.context, f.reservation, f.binding, f.now, 12, 42, map, event));
        CHECK(event == L::Tpdo1EventTimerRaw::RAW_0);
        CHECK(map.transmissionType == uint8_t(target) && map.cobIdParameter == 0x181);
        CHECK(map.route.layout.mapping.count == 3 && map.route.layout.payloadLength == 7);
        CHECK(map.route.layout.mapping.words[1] == 0x60610008);
        CHECK(map.route.binding.configurationGeneration == 8);
        CHECK(f.next(p) && !p.ready); // No automatic restoration, save, SYNC or NMT request.
    }
    Fixture qualified = transmissionType();
    qualified.review.scope = L::PdoConfigurationScope::FIXTURE_QUALIFIED;
    CHECK(qualified.prepare());
    qualified.prefix(10);
    CHECK(qualified.context.review.scope == L::PdoConfigurationScope::FIXTURE_QUALIFIED);
}
void transmissionTypeAdmissionAndAtomicity() {
    const uint8_t invalid[] = {0, 2, 240, 241, 252, 254};
    for (uint8_t v : invalid) {
        Fixture f = transmissionType();
        f.request.transmissionType = L::Tpdo1TransmissionTypeRaw(v);
        const Saved<L::Tpdo1ConfigurationContext> saved(f.context);
        CHECK(refusedAs(f.prepare(), M::ReadError::ARGUMENT));
        saved.unchanged(f.context);
    }
    for (unsigned which = 0; which < 8; ++which) {
        Fixture f = transmissionType();
        if (which == 0) f.review.scope = L::PdoConfigurationScope::UNQUALIFIED;
        if (which == 1) f.review.fixtureRecord = 0;
        if (which == 2) f.review.firmwareRecord = 0;
        if (which == 3) f.review.procedureRecord = 0;
        if (which == 4) f.review.authorizationRecord = 0;
        if (which == 5) f.request.eventTimer = L::Tpdo1EventTimerRaw::RAW_100;
        if (which == 6) f.options.responseTimeoutUs = 0;
        if (which == 7) f.preOp.present = false;
        const Saved<L::Tpdo1ConfigurationContext> saved(f.context);
        CHECK(refusedAs(f.prepare(), M::ReadError::ARGUMENT));
        saved.unchanged(f.context);
    }
    // A complete request is validated: unused fields cannot authorize another effect.
    Fixture old = timer();
    old.request.transmissionType = L::Tpdo1TransmissionTypeRaw::RAW_1;
    CHECK(refusedAs(old.prepare(), M::ReadError::ARGUMENT));
    old = Fixture();
    old.legacy = false;
    old.request.transition = L::Tpdo1Transition::MAP3_TO_MAP2;
    old.request.transmissionType = L::Tpdo1TransmissionTypeRaw::RAW_1;
    CHECK(refusedAs(old.prepare(), M::ReadError::ARGUMENT));
    // Type 1 baselines must not silently expand the existing timer or map workflows.
    old = timer();
    setValue(old.baseline[1], 1);
    CHECK(refusedAs(old.prepare(), M::ReadError::VALUE));
    old = Fixture();
    setValue(old.baseline[1], 1);
    CHECK(refusedAs(old.prepare(), M::ReadError::VALUE));
    // Every stored field is part of the candidate. Also reject an already-matching target.
    for (unsigned slot = 0; slot < 9; ++slot) {
        Fixture f = transmissionType();
        setValue(f.baseline[slot], baselineValues[slot] ^ 1u);
        const Saved<L::Tpdo1ConfigurationContext> saved(f.context);
        CHECK(refusedAs(f.prepare(), M::ReadError::VALUE));
        saved.unchanged(f.context);
    }
    Fixture f = transmissionType();
    setValue(f.baseline[1], 1);
    CHECK(refusedAs(f.prepare(), M::ReadError::VALUE));
    f = transmissionType(L::Tpdo1TransmissionTypeRaw::RAW_255);
    setValue(f.baseline[1], 255);
    CHECK(refusedAs(f.prepare(), M::ReadError::VALUE));
    f = transmissionType();
    f.baseline[1].transfer.size = f.baseline[1].size = 2;
    CHECK(refusedAs(f.prepare(), M::ReadError::CORRELATION));
    f = transmissionType();
    CHECK(refusedAs(L::prepareTpdo1Configuration(f.context, f.reservation, f.review, f.request,
                                                 f.baseline, 9, C::NmtState::OPERATIONAL,
                                                 f.preOp, 9, f.now, 2000, f.options, 10000),
                    M::ReadError::ARGUMENT));
    const Saved<L::Tpdo1ConfigurationContext> saved(f.context);
    CHECK(refusedAs(L::prepareTpdo1Configuration(f.context, f.reservation, f.review,
                                                 f.context.request, f.baseline, 9,
                                                 C::NmtState::PRE_OPERATIONAL, f.preOp, 9,
                                                 f.now, 2000, f.options, 10000),
                    M::ReadError::OVERLAP));
    saved.unchanged(f.context);
}
void transmissionTypeFailureAndPartialEffects() {
    const C::SdoOutcome failures[] = {C::SdoOutcome::SERVER_ABORT, C::SdoOutcome::TIMEOUT,
                                      C::SdoOutcome::BUS_OFF};
    for (unsigned at = 0; at < 10; ++at) {
        for (C::SdoOutcome failure : failures) {
            Fixture f = transmissionType();
            CHECK(f.prepare());
            f.prefix(at);
            L::PreparedRead p;
            CHECK(f.next(p));
            if (at == 0) CHECK(f.notice());
            const C::SdoCompletion e = terminal(p.transfer, f.now, 0, failure);
            f.now += 2;
            CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, e, f.now));
            CHECK(f.context.state == L::PdoConfigurationState::FAILED && f.context.uncertain);
            CHECK(f.context.effectsPossible && f.binding.configurationGeneration == 8);
            CHECK(f.context.acknowledgedMask == (at == 0 ? 0 : 1));
            CHECK(f.context.failedStep == at + 1 && f.context.confirmedStep == at);
            CHECK(f.context.evidence.outcome == failure && f.context.evidence.abortCode == e.abortCode);
            C::PdoMapEvidence map;
            const Saved<C::PdoMapEvidence> kept(map);
            CHECK(!L::getTpdo1Configuration(f.context, f.reservation, f.binding, f.now, 12, 42, map));
            kept.unchanged(map);
            CHECK(f.next(p) && !p.ready);
        }
        if (at != 0) {
            Fixture f = transmissionType();
            CHECK(f.prepare());
            f.prefix(at);
            L::PreparedRead p;
            CHECK(f.next(p));
            const C::SdoCompletion mismatch = terminal(p.transfer, f.now, f.expected[at - 1] ^ 1u);
            f.now += 2;
            CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, mismatch, f.now));
            CHECK(f.context.outcome == M::ReadOutcome::REPLY_ERROR && f.context.uncertain);
            CHECK(f.context.acknowledgedMask == 1 && f.context.readbackCount == at);
        }
    }
    Fixture f = transmissionType();
    CHECK(f.prepare());
    CHECK(L::advancePdoConfiguration(f.context, M::ReadOutcome::CANCELLED, f.now));
    CHECK(!f.context.effectsPossible && !f.context.uncertain && f.binding.configurationGeneration == 7);
    f = transmissionType();
    CHECK(f.prepare());
    CHECK(f.notice());
    CHECK(L::advancePdoConfiguration(f.context, M::ReadOutcome::CANCELLED, f.now));
    CHECK(f.context.uncertain && f.context.firstEffectStep == 1 && f.context.acknowledgedMask == 0);
    f = transmissionType();
    CHECK(f.prepare(102));
    L::PreparedRead p;
    CHECK(f.next(p));
    CHECK(f.notice());
    const C::SdoCompletion ack = terminal(p.transfer, f.now, 0);
    CHECK(L::advancePdoConfiguration(f.context, f.reservation, f.binding, ack, 102));
    CHECK(f.context.outcome == M::ReadOutcome::DEADLINE && f.context.acknowledgedMask == 1);
    CHECK(f.context.uncertain && !f.context.mapConfirmed);
}
} // namespace
// Prompt 61, decision 6: the RPDO configuration. Only a controlword-only map is admitted, every listed object
// and every 1xxx is refused before any work, an identifier outside the RPDO function ranges or declared in use
// is refused, a declared list longer than the capacity is refused rather than cut,
// the writes follow the measured TPDO1 order with a readback of every value, a mismatch fails, and a lost reply
// stays uncertain and is never resent.
struct Rpdo {
    Fixture base;
    L::RpdoConfigurationReview review;
    L::RpdoConfigurationRequest request;
    L::RpdoInterfaceIdentifiers ids;
    L::RpdoConfigurationContext context;
    Rpdo() {
        review.target = base.review.target;
        review.scope = base.review.scope;
        review.fixtureRecord = 1;
        review.firmwareRecord = 2;
        review.procedureRecord = 3;
        review.authorizationRecord = 4;
        request.number = 4;
        request.cobId = 0x501; // The EDS default of node 1's RPDO4.
        request.count = 1;
        request.words[0] = L::RPDO_CONTROLWORD_WORD;
        request.transmissionType = 255;
        request.eventTimer = 1000;
        ids.nodes.words[0] = 1u << 1 | 1u << 2;
        const uint16_t pdo[] = {0x181, 0x182, 0x201, 0x202};
        for (uint16_t id : pdo)
            ids.pdoIds[ids.pdoCount++] = id;
    }
    void baseline(uint32_t word) {
        review.originalCobId = word;
        auto& source = review.cobIdSource;
        source.binding = base.binding;
        source.nodeGeneration = review.target.nodeGeneration;
        source.index = uint16_t(0x13ff + request.number);
        source.subindex = 1;
        source.earliestUs = 90;
        source.latestUs = source.deliveredUs = 95;
    }
    M::Status prepare() {
        baseline(request.cobId);
        return prepareObserved();
    }
    M::Status prepareObserved(uint64_t age = 10000) {
        return L::prepareRpdoConfiguration(context, base.reservation, review, request, ids, C::NmtState::PRE_OPERATIONAL,
                                           base.preOp, 9, base.now, 5000, base.options, age);
    }
    L::PreparedRead next() {
        L::PreparedRead p;
        CHECK(L::nextPdoConfiguration(context, base.reservation, base.binding, C::NmtState::PRE_OPERATIONAL, base.preOp,
                                      base.now, p));
        return p;
    }
    // One step to its terminal: a download with its notice, or an upload answered with value.
    C::SdoTransfer step(uint32_t value, C::SdoOutcome outcome = C::SdoOutcome::SUCCESS) {
        const L::PreparedRead p = next();
        CHECK(p.ready);
        if (p.transfer.direction == C::SdoDirection::DOWNLOAD)
            CHECK(L::notePdoConfigurationTransmission(context, base.reservation, base.binding,
                                                      C::NmtState::PRE_OPERATIONAL, base.preOp, base.now));
        CHECK(L::advancePdoConfiguration(context, base.reservation, base.binding,
                                         terminal(p.transfer, base.now, value, outcome), base.now + 2));
        base.now += 2;
        return p.transfer;
    }
};
void rpdoIdentifierChange() {
    // A strict receiver must reject even a disabling write if it also changes bits 0..29.
    const auto accepts = [](uint32_t oldWord, uint32_t proposed) {
        return (oldWord & 0x80000000u) || !((oldWord ^ proposed) & 0x3fffffffu);
    };
    CHECK(!accepts(0x264, 0x80000501u));
    for (uint32_t original : {0x264u, 0x80000264u, 0x501u}) {
        Rpdo r;
        r.baseline(original);
        CHECK(r.prepareObserved());
        const unsigned writes = original == 0x264 ? 8 : 7;
        uint32_t current = original;
        for (unsigned i = 0; i < writes; ++i) {
            const auto t = r.next().transfer;
            CHECK(t.direction == C::SdoDirection::DOWNLOAD && t.step == i + 1);
            if (t.index == 0x1403 && t.subindex == 1) {
                uint32_t word = 0;
                for (unsigned b = 0; b < 4; ++b)
                    word |= uint32_t(t.data[b]) << (8 * b);
                CHECK(accepts(current, word));
                CHECK(word == (i + 1 == writes ? 0x501u : i == 0 && writes == 8 ? 0x80000264u : 0x80000501u));
                current = word;
            } else {
                CHECK(current == 0x80000501u);
            }
            r.step(0);
        }
        CHECK(current == 0x501);
        for (uint32_t value : {current, 255u, 1000u, 1u, 0x60400010u})
            CHECK(r.step(value).direction == C::SdoDirection::UPLOAD);
        CHECK(r.context.mapConfirmed && r.context.confirmedStep == writes + 5 && !r.next().ready);
    }
    for (auto outcome : {C::SdoOutcome::SERVER_ABORT, C::SdoOutcome::TIMEOUT}) {
        Rpdo r;
        r.baseline(0x264);
        CHECK(r.prepareObserved());
        r.step(0);
        r.step(0, outcome);
        CHECK(r.context.confirmedStep == 1 && r.context.failedStep == 2 && r.context.acknowledgedMask == 1);
        CHECK(r.context.uncertain && r.context.effectsPossible && !r.context.mapConfirmed &&
              r.context.evidence.outcome == outcome && !r.next().ready);
    }
    for (unsigned i = 0; i < 14; ++i) {
        Rpdo r;
        r.baseline(0x264);
        auto& source = r.review.cobIdSource;
        switch (i) {
        case 0: source = L::ReadProvenance(); break;
        case 1: ++source.binding.configurationGeneration; break;
        case 2: ++source.nodeGeneration; break;
        case 3: --source.index; break;
        case 4: ++source.subindex; break;
        case 5: source.earliestUs = 0; break;
        case 6: source.deliveredUs = 101; break;
        case 7: r.review.originalCobId |= 1u << 29; break;
        case 8: source.acceptedCorrelation = true; break;
        case 9: source.binding.endpoint.address = 2; break;
        case 10: source.captureKnown = true; break;
        case 11: source.cobId = 0x181; break;
        case 12: source.mappingGeneration = 1; break;
        case 13: source.evidenceId = 1; break;
        }
        CHECK(!r.prepareObserved(90) && r.context.state == L::PdoConfigurationState::EMPTY);
    }
    Rpdo stale;
    stale.baseline(0x264);
    stale.base.preOp.receivedEarliestUs = stale.base.preOp.receivedLatestUs = stale.base.preOp.processedUs = 100;
    CHECK(stale.prepareObserved(10) && stale.next().ready);
    CHECK(stale.next().transfer.deadlineUs == 101);
    auto& b = stale.base;
    L::PreparedRead work;
    CHECK(!L::nextPdoConfiguration(stale.context, b.reservation, b.binding, C::NmtState::PRE_OPERATIONAL,
                                   b.preOp, 101, work));
    CHECK(!L::notePdoConfigurationTransmission(stale.context, b.reservation, b.binding,
                                               C::NmtState::PRE_OPERATIONAL, b.preOp, 101));
    CHECK(!stale.context.effectsPossible && M::sameBinding(b.binding, b.reservation.target.channel.binding));
    Rpdo bounded;
    bounded.baseline(0x264);
    bounded.base.preOp.receivedEarliestUs = bounded.base.preOp.receivedLatestUs = 99;
    bounded.base.preOp.processedUs = 100;
    CHECK(bounded.prepareObserved(15));
    CHECK(bounded.step(0).deadlineUs == 106 && bounded.context.confirmedStep == 1);
    CHECK(bounded.next().transfer.deadlineUs == 5000); // Later writes use the overall budget.
    // The old ID was disabled in time, but the caller processed its acknowledgement
    // at the overall cutoff. Retain the ACK without advancing to the new ID.
    Rpdo late;
    late.baseline(0x264);
    CHECK(late.prepareObserved());
    const auto first = late.next().transfer;
    auto& owner = late.base;
    CHECK(L::notePdoConfigurationTransmission(late.context, owner.reservation, owner.binding,
                                              C::NmtState::PRE_OPERATIONAL, owner.preOp, owner.now));
    CHECK(L::advancePdoConfiguration(late.context, owner.reservation, owner.binding,
                                     terminal(first, owner.now, 0), late.context.deadlineUs));
    CHECK(late.context.outcome == M::ReadOutcome::DEADLINE && late.context.acknowledgedMask == 1);
    CHECK(!late.context.confirmedStep && late.context.failedStep == 1 && late.context.uncertain &&
          !late.context.mapConfirmed);
    Rpdo unlimited;
    unlimited.baseline(0x264);
    CHECK(unlimited.prepareObserved(UINT64_MAX) && unlimited.next().transfer.deadlineUs == 5000);
}
void rpdoAllowlistAndCollisions() {
    {
        Rpdo r;
        CHECK(r.prepare() && r.context.state == L::PdoConfigurationState::WRITING);
    }
    const uint16_t refused[] = {0x2203, 0x2300, 0x2301, 0x2302, 0x2200, 0x2201, 0x2202, 0x2400, 0x2401, 0x2402,
                                0x2403, 0x2404, 0x2405, 0x2406, 0x2407, 0x2500, 0x2501, 0x250e, 0x2519, 0x2520,
                                0x6060, 0x6098, 0x607a, 0x607c, 0x607d, 0x6081, 0x6083, 0x6084, 0x6099, 0x609a,
                                0x60fe, 0x60ff, 0x1000, 0x1017, 0x1400, 0x1600, 0x1800, 0x1a00, 0x6041};
    for (uint16_t index : refused) {
        Rpdo r;
        r.request.words[0] = uint32_t(index) << 16 | 0x10;
        const Saved<L::RpdoConfigurationContext> saved(r.context);
        CHECK(refusedAs(r.prepare(), M::ReadError::VALUE));
        saved.unchanged(r.context);
    }
    for (unsigned variant = 0; variant < 6; ++variant) {
        Rpdo r; // 6040 at another width or subindex, another count or a synchronous type.
        if (variant == 0)
            r.request.words[0] = 0x60400008u;
        if (variant == 1)
            r.request.words[0] = 0x60400110u;
        if (variant == 2)
            r.request.count = 2, r.request.words[1] = L::RPDO_CONTROLWORD_WORD;
        if (variant == 3)
            r.request.count = 0;
        if (variant == 4)
            r.request.transmissionType = 1;
        if (variant == 5)
            r.request.words[2] = 0x60400010u; // A word beyond the count.
        CHECK(refusedAs(r.prepare(), M::ReadError::VALUE));
    }
    // NMT, SYNC, node 1's EMCY, declared TPDO and RPDO identifiers, SDO and heartbeat, CiA 301 restricted ranges,
    // identifiers outside 11 bits, and identifiers outside the RPDO function ranges that a node the caller did not
    // declare uses: EMCY 0x083 and 0x0FF, TIME 0x100, TPDO1 0x183 and TPDO2 0x283, and the range edges.
    const uint16_t taken[] = {0x000, 0x080, 0x081, 0x082, 0x181, 0x201, 0x202, 0x581, 0x601, 0x701, 0x702,
                              0x050, 0x120, 0x5ff, 0x6e5, 0x7ff, 0x800, 0xffff, 0x083, 0x0ff, 0x100, 0x183,
                              0x283, 0x200, 0x280, 0x300, 0x380, 0x400, 0x480, 0x500, 0x580};
    for (uint16_t id : taken) {
        Rpdo r;
        r.request.cobId = id;
        const Saved<L::RpdoConfigurationContext> saved(r.context);
        CHECK(refusedAs(r.prepare(), M::ReadError::CORRELATION));
        saved.unchanged(r.context);
    }
    // Every edge of the four RPDO function ranges is admitted when not declared in use.
    const uint16_t admitted[] = {0x203, 0x27f, 0x301, 0x37f, 0x401, 0x47f, 0x57f};
    for (uint16_t id : admitted) {
        Rpdo r;
        r.request.cobId = id;
        CHECK(r.prepare());
    }
    const uint8_t numbers[] = {0, 5};
    for (uint8_t number : numbers) {
        Rpdo r;
        r.request.number = number;
        CHECK(refusedAs(r.prepare(), M::ReadError::ARGUMENT));
    }
    // A list longer than the capacity is refused, never cut: the identifier past the end would otherwise vanish
    // from the collision check.
    {
        Rpdo r;
        r.ids.pdoCount = L::RPDO_DECLARED_PDO_IDS;
        for (uint8_t i = 0; i < L::RPDO_DECLARED_PDO_IDS; ++i)
            r.ids.pdoIds[i] = uint16_t(0x281 + i);
        CHECK(r.prepare()); // A full list is admitted.
        Rpdo o = r;
        o.ids.pdoCount = L::RPDO_DECLARED_PDO_IDS + 1;
        const Saved<L::RpdoConfigurationContext> saved(o.context);
        CHECK(refusedAs(o.prepare(), M::ReadError::ARGUMENT));
        saved.unchanged(o.context);
    }
}
void rpdoShutdownTrial() {
    Rpdo r;
    r.request.transmissionType = 1;
    CHECK(!r.prepare());
    r.review.shutdownTrialRecord = 19;
    for (unsigned i = 0; i < 10; ++i) {
        Rpdo bad = r;
        switch (i) {
        case 0: bad.request.number = 3; break;
        case 1: bad.request.cobId = 0x502; break;
        case 2: bad.request.transmissionType = 255; break;
        case 3: bad.request.words[0] = 0x60400020; break;
        case 4: bad.request.words[1] = 0x607a0020; break;
        case 5: bad.request.eventTimer = 0; break;
        case 6: bad.review.scope = L::PdoConfigurationScope::FIXTURE_QUALIFIED; break;
        case 7: bad.base.reservation.model = L::SettingsModel::OL86_C; break;
        case 8: bad.ids.pdoIds[0] = 0x501; break;
        case 9: bad.review.targetTrialRecord = 19; break;
        }
        CHECK(!bad.prepare() && bad.context.state == L::PdoConfigurationState::EMPTY);
    }
    CHECK(r.prepare());
    const auto node = r.base.reservation.target.nodeGeneration;
    const auto original = r.base.binding;
    M::Frame frame;
    frame.id = 0x55;
    const auto shutdown = [&](const Rpdo& rig, uint32_t trial, uint32_t released) {
        return L::prepareRpdoShutdownTrial(frame, rig.context, rig.base.reservation, rig.base.binding, node,
                                            rig.base.now, trial, released);
    };
    for (unsigned i = 0; i < 7; ++i)
        CHECK(r.step(0).direction == C::SdoDirection::DOWNLOAD);
    const uint32_t stored[] = {0x501, 1, 1000, 1, 0x60400010};
    for (unsigned i = 0; i < 5; ++i) {
        CHECK(!shutdown(r, 19, 20) && frame.id == 0x55);
        Rpdo bad = r;
        bad.step(stored[i] ^ 1);
        CHECK(!shutdown(bad, 19, 20) && frame.id == 0x55);
        CHECK(r.step(stored[i]).direction == C::SdoDirection::UPLOAD);
    }
    CHECK(!shutdown(r, 0, 20) && !shutdown(r, 18, 20) && !shutdown(r, 19, 0));
    CHECK(!L::prepareRpdoShutdownTrial(frame, r.context, r.base.reservation, original, node, r.base.now, 19, 20));
    CHECK(!L::prepareRpdoShutdownTrial(frame, r.context, r.base.reservation, r.base.binding, node + 1,
                                        r.base.now, 19, 20));
    CHECK(!L::prepareRpdoTargetMarker(frame, r.context, r.base.reservation, r.base.binding, node, r.base.now, 19, 0));
    for (auto word : {L::RpdoControlword::SHUTDOWN, L::RpdoControlword::QUICK_STOP})
        CHECK(!L::prepareRpdoControlword(frame, r.context, r.base.reservation, r.base.binding, node, r.base.now, word));
    CHECK(frame.id == 0x55 && shutdown(r, 19, 20));
    CHECK(frame.id == 0x501 && frame.dlc == 2 && frame.payloadLength == 2 && frame.data[0] == 6 &&
          frame.data[1] == 0 && !frame.extended && !frame.rtr && !frame.fd);
}
void rpdoTargetTrial() {
    Rpdo r;
    r.request.number = 2;
    r.request.cobId = 0x301;
    r.request.transmissionType = 1;
    r.request.words[0] = 0x607a0020;
    CHECK(!r.prepare()); // Never widen the ordinary configuration route.
    r.review.targetTrialRecord = 7;
    for (unsigned i = 0; i < 10; ++i) {
        Rpdo bad = r;
        switch (i) {
        case 0: bad.request.number = 3; break;
        case 1: bad.request.cobId = 0x302; break;
        case 2: bad.request.transmissionType = 255; break;
        case 3: bad.request.words[0] = 0x60400010; break;
        case 4: bad.request.words[1] = 0x60810020; break;
        case 5: bad.request.eventTimer = 0; break;
        case 6: bad.review.scope = L::PdoConfigurationScope::FIXTURE_QUALIFIED; break;
        case 7: bad.base.reservation.model = L::SettingsModel::OL86_C; break;
        case 8: bad.ids.pdoIds[0] = 0x301; break;
        case 9: bad.request.words[0] = 0x607a0010; break;
        }
        CHECK(!bad.prepare() && bad.context.state == L::PdoConfigurationState::EMPTY);
    }
    const auto node = r.base.reservation.target.nodeGeneration;
    const auto original = r.base.binding;
    M::Frame frame;
    frame.id = 0x55;
    const auto marker = [&](uint32_t record, int32_t pulses) {
        return L::prepareRpdoTargetMarker(frame, r.context, r.base.reservation, r.base.binding, node, r.base.now,
                                          record, pulses);
    };
    CHECK(r.prepare());
    const uint32_t values[] = {0x80000301u, 0, 0x607a0020, 1, 1, 1000, 0x301};
    for (unsigned i = 0; i < 7; ++i) {
        const auto t = r.step(0);
        CHECK(t.direction == C::SdoDirection::DOWNLOAD && t.index == (i >= 1 && i <= 3 ? 0x1601 : 0x1401));
        uint32_t raw = 0;
        for (unsigned j = 0; j < t.size; ++j)
            raw |= uint32_t(t.data[j]) << (8 * j);
        CHECK(raw == values[i]);
    }
    const uint32_t stored[] = {0x301, 1, 1000, 1, 0x607a0020};
    for (unsigned i = 0; i < 5; ++i) {
        CHECK(!marker(7, 1) && frame.id == 0x55);
        Rpdo bad = r;
        bad.step(stored[i] ^ 1);
        CHECK(!L::prepareRpdoTargetMarker(frame, bad.context, bad.base.reservation, bad.base.binding, node,
                                          bad.base.now, 7, 1) && frame.id == 0x55);
        CHECK(r.step(stored[i]).direction == C::SdoDirection::UPLOAD);
    }
    CHECK(!marker(0, 1) && !marker(8, 1) && !marker(7, -2) && !marker(7, 2));
    CHECK(!L::prepareRpdoTargetMarker(frame, r.context, r.base.reservation, original, node, r.base.now, 7, 1));
    CHECK(!L::prepareRpdoTargetMarker(frame, r.context, r.base.reservation, r.base.binding, node + 1,
                                      r.base.now, 7, 1));
    CHECK(!L::prepareRpdoControlword(frame, r.context, r.base.reservation, r.base.binding, node, r.base.now,
                                     L::RpdoControlword::QUICK_STOP) && frame.id == 0x55);
    CHECK(marker(7, -1) && frame.id == 0x301 && frame.dlc == 4 && frame.payloadLength == 4 &&
          !frame.extended && !frame.rtr && !frame.fd);
    for (unsigned i = 0; i < 4; ++i)
        CHECK(frame.data[i] == 255);
    CHECK(marker(7, 0) && frame.data[0] == 0 && frame.data[3] == 0);
    CHECK(marker(7, 1) && frame.data[0] == 1 && frame.data[1] == 0 && frame.data[2] == 0 && frame.data[3] == 0);
    CHECK(!r.next().ready);
}

void rpdoSequenceReadback(uint8_t number, uint16_t comm, uint16_t map, uint16_t id, uint8_t type) {
    Rpdo r;
    r.request.number = number;
    r.request.cobId = id;
    r.request.transmissionType = type;
    CHECK(r.prepare());
    const M::Binding before = r.base.binding;
    // The measured TPDO1 order: disable, count 0, the entry, count 1, type, event timer, enable.
    const uint16_t index[7] = {comm, map, map, map, comm, comm, comm};
    const uint8_t sub[7] = {1, 0, 1, 0, 2, 5, 1};
    const uint8_t size[7] = {4, 1, 4, 1, 1, 2, 4};
    const uint32_t value[7] = {0x80000000u | id, 0, 0x60400010u, 1, type, 1000, id};
    for (unsigned i = 0; i < 7; ++i) {
        const C::SdoTransfer t = r.step(0);
        CHECK(t.direction == C::SdoDirection::DOWNLOAD && t.step == i + 1 && t.index == index[i] &&
              t.subindex == sub[i] && t.size == size[i] && t.requirePreOperational);
        uint32_t written = 0;
        for (unsigned b = 0; b < t.size; ++b)
            written |= uint32_t(t.data[b]) << (8 * b);
        CHECK(written == value[i]);
    }
    CHECK(r.base.binding.configurationGeneration == before.configurationGeneration + 1);
    CHECK(r.context.state == L::PdoConfigurationState::READING_BACK && r.context.acknowledgedMask == 0x7f);
    // Every written value read back at the next epoch.
    const uint16_t readIndex[5] = {comm, comm, comm, map, map};
    const uint8_t readSub[5] = {1, 2, 5, 0, 1};
    const uint8_t readSize[5] = {4, 1, 2, 1, 4};
    const uint32_t stored[5] = {id, type, 1000, 1, 0x60400010u};
    for (unsigned i = 0; i < 5; ++i) {
        const C::SdoTransfer t = r.step(stored[i]);
        CHECK(t.direction == C::SdoDirection::UPLOAD && t.step == 8 + i && t.index == readIndex[i] &&
              t.subindex == readSub[i] && t.size == readSize[i] && t.requirePreOperational &&
              M::sameBinding(t.channel.binding, r.base.binding));
    }
    CHECK(r.context.state == L::PdoConfigurationState::SUCCEEDED && r.context.mapConfirmed && !r.context.uncertain);
    L::RpdoConfigurationResult result;
    CHECK(L::getRpdoConfiguration(r.context, r.base.reservation, r.base.binding, r.base.now, result));
    CHECK(result.controlwordOnly && result.cobId == id && result.eventTimer == 1000 &&
          result.transmissionType == type && result.number == number);
    CHECK(!r.next().ready); // Nothing more, nothing saved.
    // The one controlword frame: the stored COB-ID, length 2, 000B little-endian; 0006 too, nothing else.
    M::Frame frame;
    const M::Generation node = r.base.reservation.target.nodeGeneration;
    CHECK(L::prepareRpdoControlword(frame, r.context, r.base.reservation, r.base.binding, node, r.base.now,
                                    L::RpdoControlword::QUICK_STOP));
    CHECK(frame.id == id && frame.dlc == 2 && frame.data[0] == 0x0b && frame.data[1] == 0 && !frame.extended &&
          !frame.rtr);
    CHECK(L::prepareRpdoControlword(frame, r.context, r.base.reservation, r.base.binding, node, r.base.now,
                                    L::RpdoControlword::SHUTDOWN));
    CHECK(frame.id == id && frame.dlc == 2 && frame.data[0] == 0x06 && frame.data[1] == 0 &&
          !frame.extended && !frame.rtr);
    const M::Frame kept = frame;
    CHECK(refusedAs(L::prepareRpdoControlword(frame, r.context, r.base.reservation, r.base.binding, node, r.base.now,
                                              static_cast<L::RpdoControlword>(0x000f)),
                    M::ReadError::VALUE)); // An enabling word is never admitted.
    CHECK(!L::prepareRpdoControlword(frame, r.context, r.base.reservation, before, node, r.base.now,
                                     L::RpdoControlword::QUICK_STOP)); // A stale epoch.
    // A boot-up after the readback: the binding and the reservation copy are unchanged, the node epoch is not.
    CHECK(refusedAs(L::prepareRpdoControlword(frame, r.context, r.base.reservation, r.base.binding, node + 1,
                                              r.base.now, L::RpdoControlword::QUICK_STOP),
                    M::ReadError::TARGET));
    CHECK(refusedAs(L::prepareRpdoControlword(frame, r.context, r.base.reservation, r.base.binding, 0, r.base.now,
                                              L::RpdoControlword::QUICK_STOP),
                    M::ReadError::TARGET));
    CHECK(std::memcmp(&kept, &frame, sizeof frame) == 0);
}
void rpdoSequenceReadbackAndFailures() {
    // Synthetic routes. The fixture reserves 201 and 202 for other traffic.
    const uint8_t types[] = {254, 255};
    for (uint8_t type : types) {
        rpdoSequenceReadback(1, 0x1400, 0x1600, 0x203, type);
        rpdoSequenceReadback(2, 0x1401, 0x1601, 0x301, type);
        rpdoSequenceReadback(3, 0x1402, 0x1602, 0x401, type);
        rpdoSequenceReadback(4, 0x1403, 0x1603, 0x501, type);
    }
    // A readback that differs from the written value fails the sequence and keeps it uncertain.
    Rpdo m;
    L::RpdoConfigurationResult result;
    M::Frame frame;
    CHECK(m.prepare());
    for (unsigned i = 0; i < 7; ++i)
        m.step(0);
    m.step(0x501);
    m.step(255);
    m.step(999);
    CHECK(m.context.state == L::PdoConfigurationState::FAILED && m.context.outcome == M::ReadOutcome::REPLY_ERROR &&
          m.context.failedStep == 10 && m.context.uncertain && !m.context.mapConfirmed);
    CHECK(!L::getRpdoConfiguration(m.context, m.base.reservation, m.base.binding, m.base.now, result));
    CHECK(!L::prepareRpdoControlword(frame, m.context, m.base.reservation, m.base.binding,
                                     m.base.reservation.target.nodeGeneration, m.base.now,
                                     L::RpdoControlword::QUICK_STOP)); // An unconfirmed map sends nothing.
    // A lost reply at the third write: failed, uncertain, nothing yielded again.
    Rpdo l;
    CHECK(l.prepare());
    l.step(0);
    l.step(0);
    l.step(0, C::SdoOutcome::TIMEOUT);
    CHECK(l.context.state == L::PdoConfigurationState::FAILED && l.context.uncertain && l.context.failedStep == 3 &&
          l.context.acknowledgedMask == 0x3);
    CHECK(!l.next().ready);
    // A local withdrawal before any write leaves no effect.
    Rpdo w;
    CHECK(w.prepare() && L::advancePdoConfiguration(w.context, M::ReadOutcome::CANCELLED, w.base.now));
    CHECK(w.context.state == L::PdoConfigurationState::FAILED && !w.context.uncertain && !w.context.effectsPossible);
}
int main() {
    exactSequenceAndPublication();
    baselineProvenanceAndNmt();
    rpdoIdentifierChange();
    rpdoAllowlistAndCollisions();
    rpdoSequenceReadbackAndFailures();
    rpdoShutdownTrial();
    rpdoTargetTrial();
    everyServiceFailureAndReadbackMismatch();
    cancellationCorrelationEpochAndDeadline();
    timerSequenceAndPublication();
    timerRequestAndBaselineRejections();
    timerFailureAtEveryStep();
    timerCancellationDeadlineAndGenerations();
    transmissionTypeSequenceAndRestore();
    transmissionTypeAdmissionAndAtomicity();
    transmissionTypeFailureAndPartialEffects();
    // Every active baseline field except COB-ID must exactly match this reviewed subset.
    for (unsigned i = 1; i < 9; ++i) {
        Fixture f;
        f.baseline[i].data[0] ^= 1;
        CHECK(!f.prepare());
    }
    Fixture f;
    f.baseline[0].data[3] = 0x80;
    CHECK(!f.prepare());
    std::printf("pdo_configuration_test: %u checks passed\n", checks);
}
