// SPDX-License-Identifier: MIT
#include "ProfileEvidence.h"
#include <MotorControlCAN/profiles/lichuan_c/Pdo.h>
#include <MotorControlCAN/profiles/lichuan_c/PdoConfiguration.h>

namespace MotorControlCAN {
namespace LICHUAN_C {
using namespace Detail;
namespace {
// The nine-entry snapshot read before and after each transition, in step order.
const uint16_t kReadIndex[9] = {0x1800, 0x1800, 0x1800, 0x1800, 0x1a00,
                                0x1a00, 0x1a00, 0x1a00, 0x1a00};
const uint8_t kReadSub[9] = {1, 2, 3, 5, 0, 1, 2, 3, 4};
const uint8_t kReadWidth[9] = {4, 1, 2, 2, 1, 4, 4, 4, 4};
// Snapshot slots that name fields: 1800:01 COB-ID and 1800:05 event timer.
const unsigned kCobSlot = 0, kTypeSlot = 1, kEventSlot = 3;
Status error(ReadError reason, const char* message) {
    return Status(Err::INVALID_CONFIG, static_cast<int32_t>(reason), message);
}
bool literal(Tpdo1EventTimerRaw v) {
    return v == Tpdo1EventTimerRaw::RAW_0 || v == Tpdo1EventTimerRaw::RAW_100;
}
bool literal(Tpdo1TransmissionTypeRaw v) {
    return v == Tpdo1TransmissionTypeRaw::RAW_1 || v == Tpdo1TransmissionTypeRaw::RAW_255;
}
// The map change preserves event 0, so its request names RAW_0: one meaning for the field.
bool validRequest(const Tpdo1ConfigurationRequest& r) {
    return (r.transition == Tpdo1Transition::MAP3_TO_MAP2 &&
            r.eventTimer == Tpdo1EventTimerRaw::RAW_0 &&
            r.transmissionType == Tpdo1TransmissionTypeRaw::RAW_255) ||
           (r.transition == Tpdo1Transition::EVENT_TIMER && literal(r.eventTimer) &&
            r.transmissionType == Tpdo1TransmissionTypeRaw::RAW_255) ||
           (r.transition == Tpdo1Transition::TRANSMISSION_TYPE &&
            r.eventTimer == Tpdo1EventTimerRaw::RAW_0 && literal(r.transmissionType));
}
bool timer(const Tpdo1ConfigurationContext& c) {
    return c.request.transition == Tpdo1Transition::EVENT_TIMER;
}
bool transmissionType(const Tpdo1ConfigurationContext& c) {
    return c.request.transition == Tpdo1Transition::TRANSMISSION_TYPE;
}
unsigned writes(const Tpdo1ConfigurationContext& c) {
    return c.request.transition == Tpdo1Transition::MAP3_TO_MAP2 ? 6 : 1;
}
// Writes are steps 1..W, reads W+1..W+9; meaningful in WRITING and READING_BACK only.
uint8_t step(const Tpdo1ConfigurationContext& c) {
    return uint8_t(c.state == PdoConfigurationState::READING_BACK ? writes(c) + 1 + c.cursor
                                                                   : 1 + c.cursor);
}
bool active(const Tpdo1ConfigurationContext& c) {
    return c.state == PdoConfigurationState::WRITING ||
           c.state == PdoConfigurationState::READING_BACK;
}
bool preOperational(const AxisReservation& r, CANOPEN::NmtState nmt,
                    const CANOPEN::ObservationTime& t, uint64_t now, uint64_t age) {
    if (nmt != CANOPEN::NmtState::PRE_OPERATIONAL || !t.present || !age ||
        t.generation != r.target.nodeGeneration || t.receivedTimeKnown == t.receiveBoundsKnown ||
        t.processedUs > now)
        return false;
    const uint64_t first = t.receivedTimeKnown ? t.receivedUs : t.receivedEarliestUs;
    const uint64_t last = t.receivedTimeKnown ? t.receivedUs : t.receivedLatestUs;
    return first <= last && last <= t.processedUs && first >= r.acquiredUs && now - first <= age;
}
Binding expectedBinding(const Tpdo1ConfigurationContext& c) {
    Binding b = c.reservation.target.channel.binding;
    if (c.effectsPossible)
        ++b.configurationGeneration;
    return b;
}
Status current(const Tpdo1ConfigurationContext& c, const AxisReservation& live,
               const Binding& binding, uint64_t now) {
    if (!sameReservation(c.reservation, live) || !sameBinding(binding, expectedBinding(c)))
        return error(ReadError::TARGET, "PDO configuration reservation or binding changed");
    if (c.state == PdoConfigurationState::EMPTY || c.state > PdoConfigurationState::FAILED ||
        !validRequest(c.request) || !c.operation || !c.maximumAgeUs ||
        c.options.noDeadline || !validResponseTimeout(c.options.responseTimeoutUs) || now < c.servicedUs ||
        c.deadlineUs <= c.startedUs ||
        c.reservation.target.channel.binding.configurationGeneration == UINT32_MAX ||
        (c.state == PdoConfigurationState::WRITING && c.cursor >= writes(c)) ||
        (c.state == PdoConfigurationState::READING_BACK && c.cursor >= 9))
        return error(ReadError::STATE, "invalid PDO configuration state or time");
    return Ok();
}
uint32_t raw(const CANOPEN::SdoCompletion& e) {
    uint32_t v = 0;
    for (unsigned i = 0; i < e.size; ++i)
        v |= uint32_t(e.data[i]) << (8 * i);
    return v;
}
// Stricter than the shared terminal checks: a read with a reviewed effect claims none, and this
// exact sequence also refuses any queued client abort.
bool consistent(const CANOPEN::SdoCompletion& e) {
    const bool success = e.outcome == CANOPEN::SdoOutcome::SUCCESS;
    const bool upload = e.transfer.direction == CANOPEN::SdoDirection::UPLOAD;
    const bool effecting = !upload || e.transfer.readEffect != CANOPEN::SdoReadEffect::REVIEWED_NON_CHANGING;
    return e.outcome <= CANOPEN::SdoOutcome::UNSUPPORTED && (!e.transmissionPossible || e.queued) &&
           (!e.transmissionConfirmed || e.transmissionPossible) &&
           e.effectPossible == (effecting && e.transmissionPossible) &&
           e.effectUncertain == (effecting && e.transmissionPossible && !success) &&
           e.protocolAcknowledged == success &&
           (!success || (e.transmissionPossible && !e.abortValid && !e.clientAbortQueued)) &&
           (e.outcome != CANOPEN::SdoOutcome::SERVER_ABORT ||
            (e.abortValid && e.transmissionPossible)) &&
           e.size == (success && upload ? e.transfer.size : 0);
}
bool validBaseline(const CANOPEN::SdoCompletion& e, const AxisReservation& r, unsigned slot,
                   uint64_t earliest, uint64_t now, uint64_t age) {
    const CANOPEN::SdoTransfer& t = e.transfer;
    return CANOPEN::sameSdoChannel(t.channel, r.target.channel) &&
           e.nodeGeneration == r.target.nodeGeneration && t.operation && t.request && t.step &&
           t.index == kReadIndex[slot] && t.subindex == kReadSub[slot] &&
           t.size == kReadWidth[slot] && t.direction == CANOPEN::SdoDirection::UPLOAD &&
           t.requirePreOperational && t.uploadSize == CANOPEN::SdoUploadSize::EXACT &&
           t.readEffect <= CANOPEN::SdoReadEffect::ACCEPTED_UNQUALIFIED && !t.noDeadline &&
           validResponseTimeout(t.responseTimeoutUs) && e.admittedUs >= earliest && e.admittedUs <= e.completedUs &&
           e.completedUs <= now && e.completedUs < t.deadlineUs && now - e.admittedUs <= age &&
           e.outcome == CANOPEN::SdoOutcome::SUCCESS && consistent(e);
}
// The exact baseline each transition accepts. The shared fields are the measured specimens'
// TPDO1 (packet 6 transition record); nothing is defaulted from the EDS.
bool validBaselineValues(const uint32_t (&v)[9], const Tpdo1ConfigurationRequest& request,
                         const Binding& binding) {
    if (v[2] != 100 || v[4] != 3 || v[5] != 0x60410010u ||
        v[6] != 0x60610008u || v[7] != 0x60640020u || v[8] != 0)
        return false;
    const uint32_t node = binding.endpoint.address;
    if (request.transition == Tpdo1Transition::TRANSMISSION_TYPE) {
        const uint32_t other = request.transmissionType == Tpdo1TransmissionTypeRaw::RAW_1 ? 255 : 1;
        return node >= 1 && node <= 127 && v[kCobSlot] == 0x180 + node &&
               v[kTypeSlot] == other && v[kEventSlot] == 0;
    }
    if (v[kTypeSlot] != 255)
        return false;
    if (request.transition == Tpdo1Transition::MAP3_TO_MAP2) {
        const uint32_t allowedCob = 0x400007ffu;
        return !(v[kCobSlot] & ~allowedCob) && (v[kCobSlot] & 0x7ffu) && v[kEventSlot] == 0;
    }
    // The EDS rule [1800sub1] DefaultValue=$NODEID+0x180 (EDS line 810), valid, standard and with
    // bit 30 clear, as read on nodes 1 and 2. Any other value is another configuration, possibly
    // another node's identifier, and is not changed.
    const uint32_t other = request.eventTimer == Tpdo1EventTimerRaw::RAW_0 ? 100 : 0;
    return node >= 1 && node <= 127 && v[kCobSlot] == 0x180 + node && v[kEventSlot] == other;
}
uint32_t expectedValue(const Tpdo1ConfigurationContext& c, unsigned slot) {
    if (transmissionType(c))
        return slot == kTypeSlot ? uint32_t(c.request.transmissionType) : c.original[slot];
    if (timer(c))
        return slot == kEventSlot ? uint32_t(c.request.eventTimer) : c.original[slot];
    return slot == 4 ? 2 : slot == 6 ? 0x60640020u : c.original[slot];
}
// The map the final readback describes; prepare checks it before any write, get publishes it.
Status publishedLayout(const Tpdo1ConfigurationRequest& request, const Binding& binding,
                       CANOPEN::PdoLayout& output) {
    CANOPEN::PdoMap map;
    map.direction = CANOPEN::PdoDirection::TPDO;
    map.number = 1;
    map.words[0] = 0x60410010u;
    if (request.transition != Tpdo1Transition::MAP3_TO_MAP2) {
        map.count = 3;
        map.words[1] = 0x60610008u;
        map.words[2] = 0x60640020u;
    } else {
        map.count = 2;
        map.words[1] = 0x60640020u;
    }
    return CANOPEN::validatePdoMap(map, pdoProfile(binding.endpoint.profile), output);
}
CANOPEN::SdoTransfer work(const Tpdo1ConfigurationContext& c) {
    CANOPEN::SdoTransfer t;
    t.channel = c.reservation.target.channel;
    t.requirePreOperational = true;
    t.operation = t.request = c.operation;
    t.deadlineUs = c.deadlineUs;

    t.responseTimeoutUs = c.options.responseTimeoutUs;
    t.step = step(c);
    if (c.state == PdoConfigurationState::READING_BACK) {
        t.channel.binding = expectedBinding(c);
        t.index = kReadIndex[c.cursor];
        t.subindex = kReadSub[c.cursor];
        t.size = kReadWidth[c.cursor];
        return t;
    }
    uint32_t value = 0;
    if (transmissionType(c)) {
        t.index = 0x1800;
        t.subindex = 2;
        t.size = 1;
        value = uint32_t(c.request.transmissionType);
    } else if (timer(c)) {
        t.index = 0x1800;
        t.subindex = 5;
        t.size = 2;
        value = uint32_t(c.request.eventTimer);
    } else {
        // Documentary order: disable, count 0, slot 1, slot 2, count 2, enable.
        const uint16_t index[6] = {0x1800, 0x1a00, 0x1a00, 0x1a00, 0x1a00, 0x1800};
        const uint8_t sub[6] = {1, 0, 1, 2, 0, 1};
        const uint8_t width[6] = {4, 1, 4, 4, 1, 4};
        const uint32_t values[6] = {c.original[kCobSlot] | 0x80000000u, 0, 0x60410010u,
                                    0x60640020u, 2, c.original[kCobSlot]};
        t.index = index[c.cursor];
        t.subindex = sub[c.cursor];
        t.size = width[c.cursor];
        value = values[c.cursor];
    }
    t.direction = CANOPEN::SdoDirection::DOWNLOAD;
    for (unsigned i = 0; i < t.size; ++i)
        t.data[i] = uint8_t(value >> (8 * i));
    return t;
}
// Called only while active, so step() still names the step that ended the sequence.
void fail(Tpdo1ConfigurationContext& c, ReadOutcome reason, uint64_t now, const char* message) {
    c.failedStep = step(c);
    c.state = PdoConfigurationState::FAILED;
    c.outcome = reason;
    c.servicedUs = now;
    c.mapConfirmed = false;
    c.uncertain |= c.effectsPossible;
    c.status =
        reason == ReadOutcome::PROTOCOL_REJECTED
            ? Status(Err::PROTOCOL_ERROR, 0, message)
            : error(reason == ReadOutcome::DEADLINE || reason == ReadOutcome::SERVICE_TIMEOUT
                        ? ReadError::TIME
                        : ReadError::STATE,
                    message);
}
} // namespace

Status prepareTpdo1Configuration(Tpdo1ConfigurationContext& output, const AxisReservation& r,
                                 const Tpdo1ConfigurationReview& review,
                                 const CANOPEN::SdoCompletion* baseline, size_t count,
                                 CANOPEN::NmtState nmt, const CANOPEN::ObservationTime& preOp,
                                 uint32_t operation, uint64_t now, uint64_t deadline,
                                 const ReadOptions& options, uint64_t age) noexcept {
    Tpdo1ConfigurationRequest request;
    request.transition = Tpdo1Transition::MAP3_TO_MAP2;
    request.eventTimer = Tpdo1EventTimerRaw::RAW_0;
    return prepareTpdo1Configuration(output, r, review, request, baseline, count, nmt, preOp,
                                     operation, now, deadline, options, age);
}
Status prepareTpdo1Configuration(Tpdo1ConfigurationContext& output, const AxisReservation& r,
                                 const Tpdo1ConfigurationReview& review,
                                 const Tpdo1ConfigurationRequest& request,
                                 const CANOPEN::SdoCompletion* baseline, size_t count,
                                 CANOPEN::NmtState nmt, const CANOPEN::ObservationTime& preOp,
                                 uint32_t operation, uint64_t now, uint64_t deadline,
                                 const ReadOptions& options, uint64_t age) noexcept {
    if (!baseline || count != 9)
        return error(ReadError::ARGUMENT, "PDO baseline requires nine exact readbacks");
    if (overlaps(&output, sizeof output, &r, sizeof r) ||
        overlaps(&output, sizeof output, &review, sizeof review) ||
        overlaps(&output, sizeof output, &request, sizeof request) ||
        overlaps(&output, sizeof output, baseline, count * sizeof *baseline) ||
        overlaps(&output, sizeof output, &preOp, sizeof preOp) ||
        overlaps(&output, sizeof output, &options, sizeof options))
        return error(ReadError::OVERLAP, "PDO preparation overlaps input");
    if (!validRequest(request) || !validReservation(r) ||
        r.target.channel.binding.configurationGeneration == UINT32_MAX || !operation ||
        deadline <= now || options.noDeadline || !validResponseTimeout(options.responseTimeoutUs) ||
        !sameTarget(review.target, r.target) ||
        (review.scope != PdoConfigurationScope::ISOLATED_EXPERIMENT &&
         review.scope != PdoConfigurationScope::FIXTURE_QUALIFIED) ||
        !review.fixtureRecord || !review.firmwareRecord || !review.procedureRecord ||
        !review.authorizationRecord || !preOperational(r, nmt, preOp, now, age))
        return error(ReadError::ARGUMENT,
                     "unqualified PDO request, scope, reservation, NMT or budget");
    // The 1800/1A00 ledger entries bind no model, and every event-timer measurement is CL86-C:
    // the OL86-C scope of the 86C manuals does not carry this transition.
    if (request.transition == Tpdo1Transition::EVENT_TIMER && r.model != SettingsModel::CL86_C)
        return Status(Err::UNSUPPORTED, static_cast<int32_t>(ReadError::TARGET),
                      "TPDO1 event-timer change measured on CL86-C only");
    uint64_t earliest = preOp.processedUs;
    uint32_t values[9];
    for (unsigned i = 0; i < 9; ++i) {
        if (!validBaseline(baseline[i], r, i, earliest, now, age))
            return error(ReadError::CORRELATION,
                         "PDO baseline is not fresh exact sequential evidence");
        earliest = baseline[i].completedUs;
        values[i] = raw(baseline[i]);
    }
    CANOPEN::PdoLayout layout;
    if (!validBaselineValues(values, request, r.target.channel.binding) ||
        !publishedLayout(request, r.target.channel.binding, layout))
        return error(ReadError::VALUE, "PDO baseline outside the reviewed TPDO1 transition");
    Tpdo1ConfigurationContext c;
    c.reservation = r;
    c.review = review;
    c.request = request;
    c.state = PdoConfigurationState::WRITING;
    c.options = options;
    c.maximumAgeUs = age;
    c.startedUs = c.servicedUs = c.stepStartedUs = now;
    c.deadlineUs = deadline;
    c.operation = operation;
    for (unsigned i = 0; i < 9; ++i)
        c.original[i] = values[i];
    // The map change passes through a disabled PDO and a zero count; the others write one value.
    c.retryClass = request.transition == Tpdo1Transition::MAP3_TO_MAP2
                       ? RetryClass::NOT_REPEATABLE
                       : RetryClass::IDEMPOTENT_SETTING;
    output = c;
    return Ok();
}
Status nextPdoConfiguration(const Tpdo1ConfigurationContext& c, const AxisReservation& live,
                            const Binding& binding, CANOPEN::NmtState nmt,
                            const CANOPEN::ObservationTime& preOp, uint64_t now,
                            PreparedRead& output) noexcept {
    if (overlaps(&output, sizeof output, &c, sizeof c) ||
        overlaps(&output, sizeof output, &live, sizeof live) ||
        overlaps(&output, sizeof output, &binding, sizeof binding) ||
        overlaps(&output, sizeof output, &preOp, sizeof preOp))
        return error(ReadError::OVERLAP, "PDO work overlaps input");
    const Status checked = current(c, live, binding, now);
    if (!checked)
        return checked;
    PreparedRead candidate;
    if (active(c)) {
        if (now >= c.deadlineUs || !preOperational(live, nmt, preOp, now, c.maximumAgeUs))
            return error(ReadError::TIME,
                         "PDO configuration deadline or Pre-operational evidence expired");
        candidate.ready = true;
        candidate.transfer = work(c);
    }
    output = candidate;
    return Ok();
}
Status notePdoConfigurationTransmission(Tpdo1ConfigurationContext& c,
                                        const AxisReservation& live, Binding& binding,
                                        CANOPEN::NmtState nmt,
                                        const CANOPEN::ObservationTime& preOp,
                                        uint64_t now) noexcept {
    if (overlaps(&c, sizeof c, &live, sizeof live) ||
        overlaps(&c, sizeof c, &binding, sizeof binding) ||
        overlaps(&c, sizeof c, &preOp, sizeof preOp) ||
        overlaps(&binding, sizeof binding, &live, sizeof live) ||
        overlaps(&binding, sizeof binding, &preOp, sizeof preOp))
        return error(ReadError::OVERLAP, "PDO TX notice overlaps input");
    const Status checked = current(c, live, binding, now);
    if (!checked)
        return checked;
    if (c.state != PdoConfigurationState::WRITING || c.transmissionNoted || now >= c.deadlineUs ||
        !preOperational(live, nmt, preOp, now, c.maximumAgeUs))
        return error(ReadError::STATE, "no eligible PDO download transmission");
    if (!c.effectsPossible) {
        ++binding.configurationGeneration;
        c.firstEffectStep = step(c);
    }
    c.effectsPossible = c.transmissionNoted = c.uncertain = true;
    c.mapConfirmed = false;
    c.servicedUs = now;
    return Ok();
}
Status advancePdoConfiguration(Tpdo1ConfigurationContext& c, const AxisReservation& live,
                               const Binding& binding, const CANOPEN::SdoCompletion& e,
                               uint64_t now) noexcept {
    if (overlaps(&c, sizeof c, &live, sizeof live) ||
        overlaps(&c, sizeof c, &binding, sizeof binding) || overlaps(&c, sizeof c, &e, sizeof e))
        return error(ReadError::OVERLAP, "PDO terminal overlaps input");
    const Status checked = current(c, live, binding, now);
    if (!checked)
        return checked;
    if (!active(c))
        return error(ReadError::STATE, "PDO configuration already terminal");
    const CANOPEN::SdoTransfer expected = work(c);
    if (!CANOPEN::sameSdoWork(e.transfer, expected) ||
        e.nodeGeneration != c.reservation.target.nodeGeneration || e.admittedUs < c.stepStartedUs ||
        e.admittedUs > e.completedUs || e.admittedUs >= c.deadlineUs ||
        e.completedUs < c.servicedUs || e.completedUs > now || !consistent(e) ||
        (c.state == PdoConfigurationState::WRITING && e.transmissionPossible &&
         !c.transmissionNoted))
        return error(ReadError::CORRELATION, "PDO terminal does not match the current exact step");
    // All rejection checks precede mutation. The remaining finite updates cannot fail.
    c.evidence = e;
    c.evidencePresent = true;
    c.servicedUs = now;
    const bool success = e.outcome == CANOPEN::SdoOutcome::SUCCESS;
    if (c.state == PdoConfigurationState::WRITING && success)
        c.acknowledgedMask |= uint8_t(1u << c.cursor);
    c.uncertain |= e.effectUncertain;
    if (now >= c.deadlineUs || e.completedUs >= c.deadlineUs) {
        fail(c, ReadOutcome::DEADLINE, now, "PDO configuration overall deadline");
    } else if (!success) {
        fail(c, readOutcome(e.outcome), now, "PDO configuration service failed");
    } else if (c.state == PdoConfigurationState::WRITING) {
        c.confirmedStep = step(c);
        c.transmissionNoted = false;
        c.stepStartedUs = now;
        if (++c.cursor == writes(c)) {
            c.cursor = 0;
            c.state = PdoConfigurationState::READING_BACK;
        }
    } else {
        const uint32_t value = raw(e);
        c.readback[c.cursor] = value;
        c.readbackCount = uint8_t(c.cursor + 1);
        if (c.cursor == 0)
            c.readbackStartedUs = e.admittedUs;
        c.readbackCompletedUs = e.completedUs;
        if (value != expectedValue(c, c.cursor)) {
            fail(c, ReadOutcome::REPLY_ERROR, now,
                 "PDO readback contradicts requested configuration");
        } else {
            c.confirmedStep = step(c);
            c.stepStartedUs = now;
            if (++c.cursor == 9) {
                c.state = PdoConfigurationState::SUCCEEDED;
                c.outcome = ReadOutcome::SUCCESS;
                c.mapConfirmed = true;
                c.uncertain = false;
                c.status = Ok();
            }
        }
    }
    return Ok();
}
Status advancePdoConfiguration(Tpdo1ConfigurationContext& c, ReadOutcome reason,
                               uint64_t now) noexcept {
    if (!active(c) || now < c.servicedUs ||
        (reason != ReadOutcome::CANCELLED && reason != ReadOutcome::DEADLINE &&
         reason != ReadOutcome::INVALIDATED) ||
        (reason == ReadOutcome::DEADLINE && now < c.deadlineUs))
        return error(ReadError::STATE, "invalid local PDO configuration withdrawal");
    if (now >= c.deadlineUs)
        reason = ReadOutcome::DEADLINE;
    fail(c, reason, now, "PDO configuration locally withdrawn; no rollback");
    return Ok();
}
Status getTpdo1Configuration(const Tpdo1ConfigurationContext& c, const AxisReservation& live,
                             const Binding& binding, uint64_t now, Generation generation,
                             uint32_t evidenceId, CANOPEN::PdoMapEvidence& output) noexcept {
    if (overlaps(&output, sizeof output, &c, sizeof c) ||
        overlaps(&output, sizeof output, &live, sizeof live) ||
        overlaps(&output, sizeof output, &binding, sizeof binding))
        return error(ReadError::OVERLAP, "PDO result overlaps input");
    const Status checked = current(c, live, binding, now);
    if (!checked)
        return checked;
    if (c.state != PdoConfigurationState::SUCCEEDED || !c.mapConfirmed || c.readbackCount != 9 ||
        c.acknowledgedMask != (1u << writes(c)) - 1 || !generation || !evidenceId ||
        c.readbackStartedUs > c.readbackCompletedUs || c.readbackCompletedUs > now ||
        now - c.readbackStartedUs > c.maximumAgeUs)
        return error(ReadError::STATE, "no complete fresh PDO configuration readback");
    CANOPEN::PdoMapEvidence candidate;
    candidate.route.binding = binding;
    candidate.route.generation = generation;
    candidate.route.cobId = c.original[kCobSlot] & 0x7ffu;
    const Status layout = publishedLayout(c.request, binding, candidate.route.layout);
    if (!layout)
        return layout;
    candidate.nodeGeneration = c.reservation.target.nodeGeneration;
    candidate.startedUs = c.readbackStartedUs;
    candidate.observedUs = c.readbackCompletedUs;
    candidate.source = CANOPEN::PdoMapSource::SDO_READBACK;
    candidate.evidenceId = evidenceId;
    candidate.communicationKnown = true;
    candidate.cobIdParameter = c.original[kCobSlot];
    candidate.transmissionType = uint8_t(expectedValue(c, kTypeSlot));
    output = candidate;
    return Ok();
}
Status getTpdo1Configuration(const Tpdo1ConfigurationContext& c, const AxisReservation& live,
                             const Binding& binding, uint64_t now, Generation generation,
                             uint32_t evidenceId, CANOPEN::PdoMapEvidence& output,
                             Tpdo1EventTimerRaw& eventTimer) noexcept {
    if (overlaps(&eventTimer, sizeof eventTimer, &output, sizeof output) ||
        overlaps(&eventTimer, sizeof eventTimer, &c, sizeof c) ||
        overlaps(&eventTimer, sizeof eventTimer, &live, sizeof live) ||
        overlaps(&eventTimer, sizeof eventTimer, &binding, sizeof binding) ||
        overlaps(&output, sizeof output, &c, sizeof c) ||
        overlaps(&output, sizeof output, &live, sizeof live) ||
        overlaps(&output, sizeof output, &binding, sizeof binding))
        return error(ReadError::OVERLAP, "PDO result overlaps input");
    CANOPEN::PdoMapEvidence candidate;
    const Status published =
        getTpdo1Configuration(c, live, binding, now, generation, evidenceId, candidate);
    if (!published)
        return published;
    // A successful context matched its readback against the requested literal, so the read
    // value is one of the two literals by construction; recheck rather than cast blindly.
    const Tpdo1EventTimerRaw read = Tpdo1EventTimerRaw(uint16_t(c.readback[kEventSlot]));
    if (c.readback[kEventSlot] > UINT16_MAX || !literal(read) || read != c.request.eventTimer)
        return error(ReadError::STATE, "PDO event timer readback outside the request");
    output = candidate;
    eventTimer = read;
    return Ok();
}
// Prompt 61, decision 6: the RPDO sequence on the same engine rules.
namespace {
struct RpdoItem {
    uint16_t index;
    uint8_t subindex;
    uint8_t width;
    uint32_t value;
};
uint16_t rpdoCommunication(const RpdoConfigurationRequest& r) {
    return uint16_t(0x1400 + r.number - 1);
}
uint16_t rpdoMapping(const RpdoConfigurationRequest& r) {
    return uint16_t(0x1600 + r.number - 1);
}
bool disableOriginalFirst(const RpdoConfigurationContext& c) {
    return !(c.review.originalCobId & 0x80000000u) && c.review.originalCobId != c.request.cobId;
}
bool freshOriginal(const RpdoConfigurationReview& review, const RpdoConfigurationRequest& request,
                   uint64_t now, uint64_t age) {
    const auto& source = review.cobIdSource;
    return source.source == ReadSource::SDO && !source.acceptedCorrelation && !source.captureKnown &&
           !source.mappingGeneration && !source.cobId && !source.evidenceId &&
           sameBinding(source.binding, review.target.channel.binding) &&
           source.nodeGeneration == review.target.nodeGeneration && source.index == rpdoCommunication(request) &&
           source.subindex == 1 && source.earliestUs <= source.latestUs && source.latestUs <= source.deliveredUs &&
           source.deliveredUs <= now && now - source.earliestUs <= age &&
           !(review.originalCobId & 0x7ffff800u) && (review.originalCobId & 0x7ffu);
}
unsigned rpdoWrites(const RpdoConfigurationContext& c) {
    return 6u + c.request.count + unsigned(disableOriginalFirst(c));
}
unsigned rpdoReads(const RpdoConfigurationContext& c) {
    return 4u + c.request.count;
}
uint8_t rpdoStep(const RpdoConfigurationContext& c) {
    return uint8_t(c.state == PdoConfigurationState::READING_BACK ? rpdoWrites(c) + 1 + c.cursor : 1 + c.cursor);
}
bool rpdoActive(const RpdoConfigurationContext& c) {
    return c.state == PdoConfigurationState::WRITING || c.state == PdoConfigurationState::READING_BACK;
}
Binding rpdoBinding(const RpdoConfigurationContext& c) {
    Binding b = c.reservation.target.channel.binding;
    if (c.effectsPossible)
        ++b.configurationGeneration;
    return b;
}
// The CiA 301 predefined RPDO1..4 function ranges (protocol mechanics, not a drive claim). Outside them an
// identifier can be the EMCY (0x081..0x0FF), TIME (0x100) or TPDO (0x181.., 0x281.., ...) identifier of a node
// the caller did not declare, and a frame from it would reach 6040.
bool rpdoFunctionRange(uint32_t id) {
    return (id >= 0x201 && id <= 0x27f) || (id >= 0x301 && id <= 0x37f) || (id >= 0x401 && id <= 0x47f) ||
           (id >= 0x501 && id <= 0x57f);
}
bool rpdoDeclared(const RpdoInterfaceIdentifiers& ids, uint32_t id) {
    if (id == 0x000 || id == 0x080) // NMT and SYNC.
        return true;
    for (uint32_t n = 1; n <= 127; ++n)
        if ((ids.nodes.words[n / 32] >> (n % 32)) & 1u)
            if (id == 0x080 + n || id == 0x580 + n || id == 0x600 + n || id == 0x700 + n)
                return true;
    for (uint8_t i = 0; i < ids.pdoCount; ++i) // Prepare refuses a count above the capacity.
        if (ids.pdoIds[i] == id)
            return true;
    return false;
}
// CiA 301 section 7.5.2.35 forbids changing bits 0..29 while valid, even in the disabling write.
RpdoItem rpdoItem(const RpdoConfigurationContext& c) {
    const RpdoConfigurationRequest& r = c.request;
    const uint16_t comm = rpdoCommunication(r), map = rpdoMapping(r);
    unsigned k = c.cursor;
    if (c.state == PdoConfigurationState::READING_BACK) {
        if (k == 0)
            return {comm, 1, 4, r.cobId};
        if (k == 1)
            return {comm, 2, 1, r.transmissionType};
        if (k == 2)
            return {comm, 5, 2, r.eventTimer};
        if (k == 3)
            return {map, 0, 1, r.count};
        return {map, uint8_t(k - 3), 4, r.words[k - 4]};
    }
    if (disableOriginalFirst(c)) {
        if (k == 0)
            return {comm, 1, 4, 0x80000000u | c.review.originalCobId};
        --k;
    }
    if (k == 0)
        return {comm, 1, 4, 0x80000000u | r.cobId};
    if (k == 1)
        return {map, 0, 1, 0};
    if (k <= 1u + r.count)
        return {map, uint8_t(k - 1), 4, r.words[k - 2]};
    if (k == 2u + r.count)
        return {map, 0, 1, r.count};
    if (k == 3u + r.count)
        return {comm, 2, 1, r.transmissionType};
    if (k == 4u + r.count)
        return {comm, 5, 2, r.eventTimer};
    return {comm, 1, 4, r.cobId}; // Enable last.
}
CANOPEN::SdoTransfer rpdoWork(const RpdoConfigurationContext& c) {
    const RpdoItem item = rpdoItem(c);
    CANOPEN::SdoTransfer t;
    t.channel = c.reservation.target.channel;
    t.requirePreOperational = true;
    t.operation = t.request = c.operation;
    t.deadlineUs = c.deadlineUs;

    t.responseTimeoutUs = c.options.responseTimeoutUs;
    t.step = rpdoStep(c);
    // A held handoff can reach the SDK later than the owner preflight. Bound the first
    // transfer, including its reply, by the original observation's inclusive age limit.
    // Derive it from the step so a TX notice cannot change the expected terminal.
    const uint64_t first = c.review.cobIdSource.earliestUs;
    if (t.step == 1 && c.maximumAgeUs < c.deadlineUs - first)
        t.deadlineUs = first + c.maximumAgeUs + 1;
    t.index = item.index;
    t.subindex = item.subindex;
    t.size = item.width;
    if (c.state == PdoConfigurationState::READING_BACK) {
        t.channel.binding = rpdoBinding(c);
        return t;
    }
    t.direction = CANOPEN::SdoDirection::DOWNLOAD;
    for (unsigned i = 0; i < t.size; ++i)
        t.data[i] = uint8_t(item.value >> (8 * i));
    return t;
}
bool rpdoRequestValues(const RpdoConfigurationRequest& r, const RpdoConfigurationReview& review,
                       const AxisReservation& reservation) {
    if (r.count != 1 || r.words[1] || r.words[2] || r.words[3])
        return false;
    if (!review.targetTrialRecord && !review.shutdownTrialRecord)
        return r.words[0] == RPDO_CONTROLWORD_WORD && (r.transmissionType == 254 || r.transmissionType == 255);
    if (review.scope != PdoConfigurationScope::ISOLATED_EXPERIMENT || reservation.model != SettingsModel::CL86_C ||
        r.transmissionType != 1 || r.eventTimer != 1000)
        return false;
    const uint32_t node = reservation.target.channel.binding.endpoint.address;
    if (review.shutdownTrialRecord)
        return !review.targetTrialRecord && r.number == 4 && r.words[0] == RPDO_CONTROLWORD_WORD &&
               r.cobId == 0x500u + node;
    // EDS [1601] also maps 6081. Only a separate, explicitly reviewed single-field map can be used here.
    return r.number == 2 && r.words[0] == RPDO_TARGET_POSITION_WORD && r.cobId == 0x300u + node;
}
Status rpdoCurrent(const RpdoConfigurationContext& c, const AxisReservation& live, const Binding& binding,
                   uint64_t now) {
    if (!sameReservation(c.reservation, live) || !sameBinding(binding, rpdoBinding(c)))
        return error(ReadError::TARGET, "RPDO configuration reservation or binding changed");
    if (c.state == PdoConfigurationState::EMPTY || c.state > PdoConfigurationState::FAILED || !c.operation ||
        !c.maximumAgeUs || c.request.number < 1 || c.request.number > 4 || !rpdoRequestValues(c.request, c.review, c.reservation) ||
        now < c.servicedUs || c.deadlineUs <= c.startedUs ||
        c.reservation.target.channel.binding.configurationGeneration == UINT32_MAX ||
        (c.state == PdoConfigurationState::WRITING && c.cursor >= rpdoWrites(c)) ||
        (c.state == PdoConfigurationState::READING_BACK && c.cursor >= rpdoReads(c)))
        return error(ReadError::STATE, "invalid RPDO configuration state or time");
    return Ok();
}
void rpdoFail(RpdoConfigurationContext& c, ReadOutcome reason, uint64_t now, const char* message) {
    c.failedStep = rpdoStep(c);
    c.state = PdoConfigurationState::FAILED;
    c.outcome = reason;
    c.servicedUs = now;
    c.mapConfirmed = false;
    c.uncertain |= c.effectsPossible;
    c.status = reason == ReadOutcome::PROTOCOL_REJECTED
                   ? Status(Err::PROTOCOL_ERROR, 0, message)
                   : error(reason == ReadOutcome::DEADLINE || reason == ReadOutcome::SERVICE_TIMEOUT ? ReadError::TIME
                                                                                                   : ReadError::STATE,
                           message);
}
} // namespace

Status checkRpdoConfiguration(const AxisReservation& r, const RpdoConfigurationReview& review,
                              const RpdoConfigurationRequest& request, const RpdoInterfaceIdentifiers& ids,
                              CANOPEN::NmtState nmt, const CANOPEN::ObservationTime& preOp, uint32_t operation,
                              uint64_t now, uint64_t deadline, const ReadOptions& options, uint64_t age) noexcept {
    const bool scoped = review.scope == PdoConfigurationScope::ISOLATED_EXPERIMENT ||
                        review.scope == PdoConfigurationScope::FIXTURE_QUALIFIED;
    if (!validReservation(r) || (r.model != SettingsModel::CL86_C && r.model != SettingsModel::OL86_C) ||
        !sameTarget(review.target, r.target) || !scoped || !review.fixtureRecord || !review.firmwareRecord ||
        !review.procedureRecord || !review.authorizationRecord || request.number < 1 || request.number > 4 ||
        !operation || !age || options.noDeadline || !validResponseTimeout(options.responseTimeoutUs) ||
        r.target.channel.binding.configurationGeneration == UINT32_MAX ||
        !exchangeFits(deadline, now, options.responseTimeoutUs) ||
        !preOperational(r, nmt, preOp, now, age) || ids.pdoCount > RPDO_DECLARED_PDO_IDS)
        return error(ReadError::ARGUMENT, "unreviewed RPDO request, state, budget or identifier list");
    if (!rpdoRequestValues(request, review, r))
        return error(ReadError::VALUE, "RPDO map or transmission type outside the reviewed scope");
    if (!rpdoFunctionRange(request.cobId) || rpdoDeclared(ids, request.cobId))
        return error(ReadError::CORRELATION, "RPDO identifier outside the RPDO ranges or already in use");
    return Ok();
}

Status prepareRpdoConfiguration(RpdoConfigurationContext& output, const AxisReservation& r,
                                const RpdoConfigurationReview& review, const RpdoConfigurationRequest& request,
                                const RpdoInterfaceIdentifiers& ids, CANOPEN::NmtState nmt,
                                const CANOPEN::ObservationTime& preOp, uint32_t operation, uint64_t now,
                                uint64_t deadline, const ReadOptions& options, uint64_t age) noexcept {
    if (overlaps(&output, sizeof output, &r, sizeof r) || overlaps(&output, sizeof output, &review, sizeof review) ||
        overlaps(&output, sizeof output, &request, sizeof request) ||
        overlaps(&output, sizeof output, &ids, sizeof ids) || overlaps(&output, sizeof output, &preOp, sizeof preOp) ||
        overlaps(&output, sizeof output, &options, sizeof options))
        return error(ReadError::OVERLAP, "RPDO preparation overlaps input");
    const Status checked = checkRpdoConfiguration(r, review, request, ids, nmt, preOp, operation, now,
                                                  deadline, options, age);
    if (!checked)
        return checked;
    if (review.cobIdSource.earliestUs < r.acquiredUs || !freshOriginal(review, request, now, age))
        return error(ReadError::CORRELATION, "need a fresh selected RPDO COB-ID on this binding");
    RpdoConfigurationContext c;
    c.reservation = r;
    c.review = review;
    c.request = request;
    c.options = options;
    c.maximumAgeUs = age;
    c.startedUs = c.servicedUs = c.stepStartedUs = now;
    c.deadlineUs = deadline;
    c.operation = operation;
    c.state = PdoConfigurationState::WRITING;
    output = c;
    return Ok();
}
Status nextPdoConfiguration(const RpdoConfigurationContext& c, const AxisReservation& live, const Binding& binding,
                            CANOPEN::NmtState nmt, const CANOPEN::ObservationTime& preOp, uint64_t now,
                            PreparedRead& output) noexcept {
    if (overlaps(&output, sizeof output, &c, sizeof c) || overlaps(&output, sizeof output, &live, sizeof live) ||
        overlaps(&output, sizeof output, &binding, sizeof binding) ||
        overlaps(&output, sizeof output, &preOp, sizeof preOp))
        return error(ReadError::OVERLAP, "RPDO work overlaps input");
    const Status checked = rpdoCurrent(c, live, binding, now);
    if (!checked)
        return checked;
    PreparedRead candidate;
    if (rpdoActive(c)) {
        if ((!c.effectsPossible && !freshOriginal(c.review, c.request, now, c.maximumAgeUs)) ||
            now >= c.deadlineUs || !preOperational(live, nmt, preOp, now, c.maximumAgeUs))
            return error(ReadError::TIME, "RPDO deadline or required evidence expired");
        candidate.ready = true;
        candidate.transfer = rpdoWork(c);
    }
    output = candidate;
    return Ok();
}
Status notePdoConfigurationTransmission(RpdoConfigurationContext& c, const AxisReservation& live, Binding& binding,
                                        CANOPEN::NmtState nmt, const CANOPEN::ObservationTime& preOp,
                                        uint64_t now) noexcept {
    if (overlaps(&c, sizeof c, &live, sizeof live) || overlaps(&c, sizeof c, &binding, sizeof binding) ||
        overlaps(&c, sizeof c, &preOp, sizeof preOp) || overlaps(&binding, sizeof binding, &live, sizeof live) ||
        overlaps(&binding, sizeof binding, &preOp, sizeof preOp))
        return error(ReadError::OVERLAP, "RPDO TX notice overlaps input");
    const Status checked = rpdoCurrent(c, live, binding, now);
    if (!checked)
        return checked;
    if (c.state != PdoConfigurationState::WRITING || c.transmissionNoted || now >= c.deadlineUs ||
        (!c.effectsPossible && !freshOriginal(c.review, c.request, now, c.maximumAgeUs)) ||
        !preOperational(live, nmt, preOp, now, c.maximumAgeUs))
        return error(ReadError::STATE, "no eligible RPDO download transmission");
    if (!c.effectsPossible) {
        ++binding.configurationGeneration;
        c.firstEffectStep = rpdoStep(c);
    }
    c.effectsPossible = c.transmissionNoted = c.uncertain = true;
    c.mapConfirmed = false;
    c.servicedUs = now;
    return Ok();
}
Status advancePdoConfiguration(RpdoConfigurationContext& c, const AxisReservation& live, const Binding& binding,
                               const CANOPEN::SdoCompletion& e, uint64_t now) noexcept {
    if (overlaps(&c, sizeof c, &live, sizeof live) || overlaps(&c, sizeof c, &binding, sizeof binding) ||
        overlaps(&c, sizeof c, &e, sizeof e))
        return error(ReadError::OVERLAP, "RPDO terminal overlaps input");
    const Status checked = rpdoCurrent(c, live, binding, now);
    if (!checked)
        return checked;
    if (!rpdoActive(c))
        return error(ReadError::STATE, "RPDO configuration already terminal");
    if (!CANOPEN::sameSdoWork(e.transfer, rpdoWork(c)) || e.nodeGeneration != c.reservation.target.nodeGeneration ||
        e.admittedUs < c.stepStartedUs || e.admittedUs > e.completedUs || e.admittedUs >= e.transfer.deadlineUs ||
        e.completedUs < c.servicedUs || e.completedUs > now || !consistent(e) ||
        (c.state == PdoConfigurationState::WRITING && e.transmissionPossible && !c.transmissionNoted))
        return error(ReadError::CORRELATION, "RPDO terminal does not match the current exact step");
    c.evidence = e;
    c.evidencePresent = true;
    c.servicedUs = now;
    const bool success = e.outcome == CANOPEN::SdoOutcome::SUCCESS;
    if (c.state == PdoConfigurationState::WRITING && success)
        c.acknowledgedMask = uint16_t(c.acknowledgedMask | 1u << c.cursor);
    c.uncertain |= e.effectUncertain;
    if (now >= c.deadlineUs || e.completedUs >= e.transfer.deadlineUs) {
        rpdoFail(c, ReadOutcome::DEADLINE, now, "RPDO configuration transfer or overall deadline");
    } else if (!success) {
        rpdoFail(c, readOutcome(e.outcome), now, "RPDO configuration service failed");
    } else if (c.state == PdoConfigurationState::WRITING) {
        c.confirmedStep = rpdoStep(c);
        c.transmissionNoted = false;
        c.stepStartedUs = now;
        if (++c.cursor == rpdoWrites(c)) {
            c.cursor = 0;
            c.state = PdoConfigurationState::READING_BACK;
        }
    } else {
        const uint32_t value = raw(e);
        c.readback[c.cursor] = value;
        c.readbackCount = uint8_t(c.cursor + 1);
        if (c.cursor == 0)
            c.readbackStartedUs = e.admittedUs;
        c.readbackCompletedUs = e.completedUs;
        if (value != rpdoItem(c).value) {
            rpdoFail(c, ReadOutcome::REPLY_ERROR, now, "RPDO readback contradicts the written value");
        } else {
            c.confirmedStep = rpdoStep(c);
            c.stepStartedUs = now;
            if (++c.cursor == rpdoReads(c)) {
                c.state = PdoConfigurationState::SUCCEEDED;
                c.outcome = ReadOutcome::SUCCESS;
                c.mapConfirmed = true;
                c.uncertain = false;
                c.status = Ok();
            }
        }
    }
    return Ok();
}
Status advancePdoConfiguration(RpdoConfigurationContext& c, ReadOutcome reason, uint64_t now) noexcept {
    if (!rpdoActive(c) || now < c.servicedUs ||
        (reason != ReadOutcome::CANCELLED && reason != ReadOutcome::DEADLINE && reason != ReadOutcome::INVALIDATED) ||
        (reason == ReadOutcome::DEADLINE && now < c.deadlineUs))
        return error(ReadError::STATE, "invalid local RPDO configuration withdrawal");
    rpdoFail(c, now >= c.deadlineUs ? ReadOutcome::DEADLINE : reason, now, "RPDO configuration locally withdrawn");
    return Ok();
}
Status getRpdoConfiguration(const RpdoConfigurationContext& c, const AxisReservation& live, const Binding& binding,
                            uint64_t now, RpdoConfigurationResult& output) noexcept {
    if (overlaps(&output, sizeof output, &c, sizeof c) || overlaps(&output, sizeof output, &live, sizeof live) ||
        overlaps(&output, sizeof output, &binding, sizeof binding))
        return error(ReadError::OVERLAP, "RPDO result overlaps input");
    const Status checked = rpdoCurrent(c, live, binding, now);
    if (!checked)
        return checked;
    if (c.state != PdoConfigurationState::SUCCEEDED || !c.mapConfirmed || c.uncertain ||
        c.readbackCount != rpdoReads(c))
        return error(ReadError::STATE, "RPDO readback incomplete or failed");
    RpdoConfigurationResult result;
    result.target = c.reservation.target;
    result.target.channel.binding = rpdoBinding(c);
    result.number = c.request.number;
    result.cobId = uint16_t(c.readback[0]);
    result.transmissionType = uint8_t(c.readback[1]);
    result.eventTimer = uint16_t(c.readback[2]);
    result.count = uint8_t(c.readback[3]);
    for (uint8_t i = 0; i < result.count && i < 4; ++i)
        result.words[i] = c.readback[4 + i];
    result.controlwordOnly = result.count == 1 && result.words[0] == RPDO_CONTROLWORD_WORD;
    result.window.earliestUs = c.readbackStartedUs;
    result.window.latestUs = c.readbackCompletedUs;
    result.window.skewUs = c.readbackCompletedUs - c.readbackStartedUs;
    output = result;
    return Ok();
}
Status prepareRpdoControlword(Frame& output, const RpdoConfigurationContext& c, const AxisReservation& live,
                              const Binding& binding, Generation nodeGeneration, uint64_t now,
                              RpdoControlword word) noexcept {
    if (overlaps(&output, sizeof output, &c, sizeof c) || overlaps(&output, sizeof output, &live, sizeof live) ||
        overlaps(&output, sizeof output, &binding, sizeof binding))
        return error(ReadError::OVERLAP, "RPDO frame overlaps input");
    if (word != RpdoControlword::SHUTDOWN && word != RpdoControlword::QUICK_STOP)
        return error(ReadError::VALUE, "RPDO carries only 0006 or 000B here");
    RpdoConfigurationResult stored;
    const Status confirmed = getRpdoConfiguration(c, live, binding, now, stored);
    if (!confirmed)
        return confirmed;
    if (!nodeGeneration || nodeGeneration != c.reservation.target.nodeGeneration)
        return error(ReadError::TARGET, "drive node epoch changed since the RPDO setting");
    if (!stored.controlwordOnly || c.review.targetTrialRecord || c.review.shutdownTrialRecord ||
        (stored.transmissionType != 254 && stored.transmissionType != 255) || !rpdoFunctionRange(stored.cobId))
        return error(ReadError::STATE, "RPDO send needs a confirmed controlword-only map");
    Frame f;
    f.id = stored.cobId;
    f.dlc = 2;
    f.payloadLength = 2;
    f.data[0] = uint8_t(uint16_t(word));
    f.data[1] = uint8_t(uint16_t(word) >> 8);
    output = f;
    return Ok();
}
Status prepareRpdoShutdownTrial(Frame& output, const RpdoConfigurationContext& c, const AxisReservation& live,
                                const Binding& binding, Generation nodeGeneration, uint64_t now,
                                uint32_t trialRecord, uint32_t released8050Record) noexcept {
    if (overlaps(&output, sizeof output, &c, sizeof c) || overlaps(&output, sizeof output, &live, sizeof live) ||
        overlaps(&output, sizeof output, &binding, sizeof binding))
        return error(ReadError::OVERLAP, "RPDO trial overlaps input");
    if (!trialRecord || trialRecord != c.review.shutdownTrialRecord || !released8050Record)
        return error(ReadError::VALUE, "expected the RPDO4 trial and fresh 8050 release records");
    RpdoConfigurationResult stored;
    const Status confirmed = getRpdoConfiguration(c, live, binding, now, stored);
    if (!confirmed)
        return confirmed;
    if (!nodeGeneration || nodeGeneration != c.reservation.target.nodeGeneration)
        return error(ReadError::TARGET, "drive node epoch changed since the RPDO setting");
    if (stored.number != 4 || stored.cobId != c.request.cobId || !stored.controlwordOnly ||
        stored.transmissionType != 1 || stored.eventTimer != 1000)
        return error(ReadError::STATE, "expected the confirmed Shutdown-only RPDO4 trial");
    // EN86/ZH86 p12 pair 6 with status bits 001. Neither establishes type-1 behavior.
    Frame f;
    f.id = stored.cobId;
    f.dlc = f.payloadLength = 2;
    f.data[0] = 6;
    f.data[1] = 0;
    output = f;
    return Ok();
}
Status prepareRpdoTargetMarker(Frame& output, const RpdoConfigurationContext& c, const AxisReservation& live,
                               const Binding& binding, Generation nodeGeneration, uint64_t now,
                               uint32_t trialRecord, int32_t pulses) noexcept {
    if (overlaps(&output, sizeof output, &c, sizeof c) || overlaps(&output, sizeof output, &live, sizeof live) ||
        overlaps(&output, sizeof output, &binding, sizeof binding))
        return error(ReadError::OVERLAP, "RPDO marker overlaps input");
    if (!trialRecord || trialRecord != c.review.targetTrialRecord || pulses < -1 || pulses > 1)
        return error(ReadError::VALUE, "expected the isolated trial record and a marker of -1, 0 or 1");
    RpdoConfigurationResult stored;
    const Status confirmed = getRpdoConfiguration(c, live, binding, now, stored);
    if (!confirmed)
        return confirmed;
    if (!nodeGeneration || nodeGeneration != c.reservation.target.nodeGeneration)
        return error(ReadError::TARGET, "drive node epoch changed since the RPDO setting");
    if (stored.number != 2 || stored.cobId != c.request.cobId || stored.count != 1 ||
        stored.words[0] != RPDO_TARGET_POSITION_WORD || stored.transmissionType != 1 || stored.eventTimer != 1000)
        return error(ReadError::STATE, "expected the confirmed target-only RPDO2 experiment");
    Frame f;
    f.id = stored.cobId;
    f.dlc = f.payloadLength = 4;
    for (unsigned i = 0; i < 4; ++i)
        f.data[i] = uint8_t(uint32_t(pulses) >> (8 * i));
    output = f;
    return Ok();
}
} // namespace LICHUAN_C
} // namespace MotorControlCAN
