// SPDX-License-Identifier: MIT
#include "ReadPlan.h"
#include <MotorControlCAN/profiles/lichuan_c/Pdo.h>
#include <new>

namespace MotorControlCAN {
namespace LICHUAN_C {
using namespace Detail;
namespace {
Status invalid(ReadError detail, const char* message) {
    return readInvalid(detail, message);
}
bool validTarget(const ReadTarget& target) {
    return target.nodeGeneration && CANOPEN::validateSdoChannel(target.channel).isOk();
}
bool sameDescriptor(const ReadDescriptor& a, const ReadDescriptor& b) {
    return a.index == b.index && a.subindex == b.subindex && a.widthBytes == b.widthBytes &&
           a.representation == b.representation && a.readEffect == b.readEffect &&
           a.scope == b.scope;
}
const Address identity[] = {{0x1000, 0}, {0x1009, 0}, {0x100a, 0}, {0x1018, 0}, {0x1018, 1},
                            {0x1018, 2}, {0x1018, 3}, {0x2000, 0}, {0x2001, 0}};
const Address configuration[] = {{0x1005, 0}, {0x1014, 0}, {0x1017, 0},
                                 {0x1200, 0}, {0x1200, 1}, {0x1200, 2}};
const Address nodeSetting[] = {{0x2203, 0}};
const Address state[] = {{0x1001, 0}, {0x603f, 0}, {0x1003, 0}, {0x1003, 1}, {0x1003, 2},
                         {0x1003, 3}, {0x1003, 4}, {0x2100, 0}, {0x2101, 0}, {0x2102, 0},
                         {0x6041, 0}, {0x6061, 0}, {0x6064, 0}, {0x606c, 0}, {0x60fd, 0}};
const uint8_t starts[STATE_BLOCKS] = {0, 2, 7, 10, 12, 14};
const uint8_t lengths[STATE_BLOCKS] = {2, 5, 3, 2, 2, 1};
// The fixed address list of every kind but STATE, whose blocks are selected by mask.
bool pdoKind(ReadKind kind) {
    return kind == ReadKind::RPDO_COMMUNICATION || kind == ReadKind::TPDO_COMMUNICATION ||
           kind == ReadKind::RPDO_MAPPING || kind == ReadKind::TPDO_MAPPING;
}
const Address* fixedPlan(ReadKind kind, const ReadOptions& options, Address* scratch,
                         unsigned& count) {
    if (pdoKind(kind)) {
        if (!options.pdoNumber || options.pdoNumber > 4) {
            count = 0;
            return nullptr;
        }
        const bool communication = kind == ReadKind::RPDO_COMMUNICATION ||
                                   kind == ReadKind::TPDO_COMMUNICATION;
        const uint16_t base = kind == ReadKind::RPDO_COMMUNICATION ? 0x1400
                              : kind == ReadKind::TPDO_COMMUNICATION ? 0x1800
                              : kind == ReadKind::RPDO_MAPPING ? 0x1600 : 0x1a00;
        count = communication ? 6 : 5;
        for (unsigned i = 0; i < count; ++i)
            scratch[i] = Address{uint16_t(base + options.pdoNumber - 1), uint8_t(i)};
        return scratch;
    }
    if (const GroupPlan* plan = groupPlan(kind)) {
        count = plan->count;
        return plan->fields;
    }
    switch (kind) {
    case ReadKind::IDENTITY:
        count = 9;
        return identity;
    case ReadKind::CONFIG:
        count = 6;
        return configuration;
    case ReadKind::PROBE:
        count = 1;
        return identity;
    case ReadKind::COMMUNICATION_NODE:
        count = 1;
        return nodeSetting;
    default:
        count = 0;
        return nullptr;
    }
}

// Visits the selected plan in slot order without touching any context.
template <class Visit>
bool visitPlan(ReadKind kind, uint8_t mask, const ReadOptions& options, Visit visit) {
    if (kind == ReadKind::STATE) {
        if (!mask || (mask & 0xc0u))
            return false;
        for (unsigned b = 0; b < STATE_BLOCKS; ++b) {
            if (!(mask & (1u << b)))
                continue;
            for (unsigned i = 0; i < lengths[b]; ++i) {
                ReadDescriptor object;
                const Address address = state[starts[b] + i];
                if (!readDescriptor(address.index, address.subindex, object) ||
                    !visit(object, b, i))
                    return false;
            }
        }
        return true;
    }
    unsigned count;
    Address scratch[6];
    const Address* fields = fixedPlan(kind, options, scratch, count);
    if (!fields)
        return false;
    for (unsigned i = 0; i < count; ++i) {
        ReadDescriptor object;
        if (!readDescriptor(fields[i].index, fields[i].subindex, object) ||
            !visit(object, unsigned(STATE_BLOCKS), i))
            return false;
    }
    return true;
}
struct PlanWriter {
    ReadContext& c;
    bool operator()(const ReadDescriptor& object, unsigned block, unsigned slot) const {
        if (block < STATE_BLOCKS && !slot) {
            c.blockStart[block] = c.count;
            c.blockLength[block] = lengths[block];
        }
        c.values[c.count++].object = object;
        return true;
    }
};
struct PlanNoop {
    bool operator()(const ReadDescriptor&, unsigned, unsigned) const { return true; }
};
struct RouteFields {
    const CANOPEN::PdoLayout& checked;
    bool operator()(const ReadDescriptor& object, unsigned, unsigned) const {
        for (unsigned j = 0; j < checked.mapping.count; ++j)
            if (checked.fields[j].index == object.index &&
                checked.fields[j].subindex == object.subindex &&
                checked.fields[j].widthBytes == object.widthBytes)
                return true;
        return false;
    }
};
// Each width option is a known enumerator, and a measured width only on the kind it concerns.
bool widthsFit(ReadKind kind, const ReadOptions& o) {
    return (pdoKind(kind) ? o.pdoNumber >= 1 && o.pdoNumber <= 4 : o.pdoNumber == 0) &&
           o.identityWidths <= IdentityWidths::MEASURED_U8 &&
           (o.identityWidths == IdentityWidths::DECLARED_U16 || kind == ReadKind::IDENTITY) &&
           o.countWidths <= CountWidths::MEASURED_U16 &&
           (o.countWidths == CountWidths::DECLARED_U8 || kind == ReadKind::DRIVER_SOFT_LIMITS ||
            kind == ReadKind::IO_OUTPUT_COMMAND || kind == ReadKind::HOMING);
}
bool shape(const ReadContext& c) {
    if (!validTarget(c.target) || !c.operation || !c.count || c.count > READ_FIELDS ||
        c.cursor > c.count || c.state == ReadState::EMPTY || c.state > ReadState::FAILED ||
        c.source > ReadSource::TPDO || c.deadlineUs <= c.startedUs || c.servicedUs < c.startedUs ||
        !c.options.queueTimeoutUs || !c.options.responseTimeoutUs || !widthsFit(c.kind, c.options) ||
        (c.kind != ReadKind::STATE && c.blockMask))
        return false;
    unsigned cursor = 0;
    for (unsigned b = 0; b < (c.kind == ReadKind::STATE ? STATE_BLOCKS : 1); ++b) {
        const Address* addresses = nullptr;
        Address scratch[6];
        unsigned count = 0;
        if (c.kind == ReadKind::STATE) {
            if (!c.blockMask || (c.blockMask & 0xc0u))
                return false;
            if (!(c.blockMask & (1u << b))) {
                if (c.blockLength[b])
                    return false;
                continue;
            }
            if (c.blockStart[b] != cursor || c.blockLength[b] != lengths[b])
                return false;
            addresses = state + starts[b];
            count = lengths[b];
        } else {
            addresses = fixedPlan(c.kind, c.options, scratch, count);
            if (!addresses)
                return false;
        }
        for (unsigned i = 0; i < count; ++i) {
            if (cursor >= c.count)
                return false;
            ReadDescriptor expected;
            if (!readDescriptor(addresses[i].index, addresses[i].subindex, expected))
                return false;
            if (const uint8_t width =
                    measuredWidth(c.kind, addresses[i].index, addresses[i].subindex, c.options))
                expected.widthBytes = width;
            if (!sameDescriptor(expected, c.values[cursor++].object))
                return false;
        }
    }
    return cursor == c.count;
}
bool required(const ReadContext& c, unsigned slot) {
    if (c.kind != ReadKind::STATE ||
        !(c.blockMask & (1u << static_cast<unsigned>(StateBlock::ERROR_HISTORY))))
        return true;
    const unsigned start = c.blockStart[static_cast<unsigned>(StateBlock::ERROR_HISTORY)];
    return slot <= start || slot >= start + 5 || !c.values[start].valid ||
           slot - start <= c.values[start].raw;
}
void progress(ReadContext& c) {
    while (c.cursor < c.count && (c.values[c.cursor].valid || !required(c, c.cursor)))
        ++c.cursor;
    if (c.cursor == c.count) {
        c.state = ReadState::SUCCEEDED;
        c.outcome = ReadOutcome::SUCCESS;
        c.status = Ok();
    }
}
// One to one: no descriptor value may ever claim the absence of an effect.
CANOPEN::SdoReadEffect uploadEffect(const ReadDescriptor& object) {
    return object.readEffect == ReadEffect::ACCEPTED_UNQUALIFIED
               ? CANOPEN::SdoReadEffect::ACCEPTED_UNQUALIFIED
               : CANOPEN::SdoReadEffect::UNQUALIFIED;
}
// R only when every selected field's upload effect is repeatable or a permission names that exact
// field; one field that is neither keeps the whole read N. Nothing here changes an effect.
RetryClass readClass(const ReadContext& c, const RepeatPermission* permissions, size_t count) {
    for (unsigned i = 0; i < c.count; ++i) {
        const ReadDescriptor& object = c.values[i].object;
        bool repeatable = CANOPEN::repeatableReadEffect(uploadEffect(object));
        for (size_t k = 0; k < count && !repeatable; ++k)
            repeatable = permissions[k].index == object.index &&
                         permissions[k].subindex == object.subindex;
        if (!repeatable)
            return RetryClass::NOT_REPEATABLE;
    }
    return c.count ? RetryClass::REPEATABLE_READ : RetryClass::NOT_REPEATABLE;
}
CANOPEN::SdoTransfer work(const ReadContext& c) {
    CANOPEN::SdoTransfer out;
    out.channel = c.target.channel;
    out.operation = out.request = c.operation;
    out.step = c.cursor + 1;
    const ReadDescriptor& object = c.values[c.cursor].object;
    out.index = object.index;
    out.subindex = object.subindex;
    out.size = object.widthBytes;
    out.readEffect = uploadEffect(object);
    out.requireUploadReview = pdoKind(c.kind) || c.kind == ReadKind::COMMUNICATION_NODE ||
                              c.kind == ReadKind::PERSISTENCE;
    out.deadlineUs = c.deadlineUs;
    out.queueTimeoutUs = c.options.queueTimeoutUs;
    out.responseTimeoutUs = c.options.responseTimeoutUs;
    return out;
}
bool qualified(const ReadContext& c, const CANOPEN::PdoRecord& record, uint64_t now) {
    CANOPEN::PdoFreshness freshness;
    const CANOPEN::PdoQualification& q = record.qualification;
    const CANOPEN::PdoObservation& sample = record.observation;
    return record.confirmed && record.qualified && record.samplePresent &&
           record.map.communicationKnown &&
           (record.map.source == CANOPEN::PdoMapSource::REVIEWED_CONFIGURATION ||
            record.map.source == CANOPEN::PdoMapSource::SDO_READBACK) &&
           record.map.evidenceId && q.evidenceId &&
           (record.map.cobIdParameter & 0xbffff800u) == 0 &&
           (record.map.cobIdParameter & 0x7ffu) == c.pdoRoute.cobId &&
           (record.map.transmissionType <= 240 || record.map.transmissionType >= 254) &&
           record.map.startedUs <= record.map.observedUs &&
           record.map.observedUs <= record.boundaryUs && record.boundaryUs <= q.establishedUs &&
           record.map.observedUs <= now && record.map.nodeGeneration == c.target.nodeGeneration &&
           q.nodeGeneration == c.target.nodeGeneration &&
           (q.basis == CANOPEN::PdoSampleBasis::PRODUCER_AND_INGRESS_RETIRED ||
            q.basis == CANOPEN::PdoSampleBasis::DISTINCT_VERIFIED_ROUTE) &&
           CANOPEN::samePdoRoute(c.pdoRoute, record.map.route) &&
           CANOPEN::samePdoRoute(c.pdoRoute, q.route) &&
           CANOPEN::samePdoRoute(c.pdoRoute, sample.sample.route) && sample.time.present &&
           sample.time.generation == c.pdoRoute.generation && sample.time.receivedTimeKnown &&
           sample.time.receivedUs >= c.startedUs &&
           sample.time.receivedUs <= sample.time.processedUs && sample.evidenceId == q.evidenceId &&
           sample.time.receivedUs > record.boundaryUs && sample.time.receivedUs > q.establishedUs &&
           CANOPEN::pdoFreshness(record, now, UINT64_MAX, freshness) &&
           freshness == CANOPEN::PdoFreshness::FRESH;
}
// Everything preparation can refuse, with no output to touch.
Status validateInputs(const ReadTarget& target, uint32_t operation, uint64_t now, uint64_t deadline,
                      const ReadOptions& options, ReadKind kind, uint8_t mask,
                      const CANOPEN::PdoRoute* route) {
    if (!validTarget(target))
        return invalid(ReadError::TARGET, "invalid read target or node epoch");
    if (!operation || deadline <= now || !options.queueTimeoutUs || !options.responseTimeoutUs ||
        !widthsFit(kind, options))
        return invalid(ReadError::ARGUMENT, "invalid read identity or budgets");
    if (!visitPlan(kind, mask, options, PlanNoop()))
        return invalid(ReadError::ARGUMENT, "invalid read selection");
    if (kind == ReadKind::PROBE) {
        ReadDescriptor object;
        if (!readDescriptor(identity[0].index, identity[0].subindex, object) ||
            object.readEffect != ReadEffect::ACCEPTED_UNQUALIFIED)
            return Status(Err::UNSUPPORTED, static_cast<int32_t>(ReadError::READ_EFFECT),
                          "Q20: probe object is not on the accepted read list");
    }
    if (route) {
        CANOPEN::PdoLayout checked;
        if (kind != ReadKind::STATE || !CANOPEN::validatePdoRoute(*route) ||
            route->layout.mapping.direction != CANOPEN::PdoDirection::TPDO ||
            !sameBinding(route->binding, target.channel.binding) ||
            !CANOPEN::validatePdoMap(route->layout.mapping,
                                     pdoProfile(route->binding.endpoint.profile), checked))
            return invalid(ReadError::TARGET, "invalid reviewed TPDO source");
        CANOPEN::PdoRoute rebuilt = *route;
        rebuilt.layout = checked;
        if (!CANOPEN::samePdoRoute(rebuilt, *route))
            return invalid(ReadError::TARGET, "TPDO field facts differ from reviewed profile");
        if (!visitPlan(kind, mask, options, RouteFields{checked}))
            return invalid(ReadError::ARGUMENT, "selected state fields are absent from TPDO");
    }
    return Ok();
}
Status prepare(ReadContext& output, const ReadTarget& target, uint32_t operation, uint64_t now,
               uint64_t deadline, const ReadOptions& options, ReadKind kind, uint8_t mask,
               const CANOPEN::PdoRoute* route) {
    if (overlaps(&output, sizeof output, &target, sizeof target) ||
        overlaps(&output, sizeof output, &options, sizeof options) ||
        (route && overlaps(&output, sizeof output, route, sizeof *route)))
        return invalid(ReadError::OVERLAP, "read preparation overlaps input");
    const Status checked = validateInputs(target, operation, now, deadline, options, kind, mask, route);
    if (!checked)
        return checked;
    // Nothing below can fail, and the overlap check above keeps every input readable.
    new (static_cast<void*>(&output)) ReadContext();
    output.target = target;
    output.operation = operation;
    output.kind = kind;
    output.state = ReadState::ACTIVE;
    output.startedUs = output.servicedUs = now;
    output.deadlineUs = deadline;
    output.options = options;
    output.blockMask = mask;
    visitPlan(kind, mask, options, PlanWriter{output});
    for (unsigned i = 0; i < output.count; ++i) {
        ReadDescriptor& object = output.values[i].object;
        if (const uint8_t width = measuredWidth(kind, object.index, object.subindex, options))
            object.widthBytes = width;
    }
    if (route) {
        output.source = ReadSource::TPDO;
        output.pdoRoute = *route;
    }
    output.retryClass = readClass(output, nullptr, 0);
    return Ok();
}
void fail(ReadContext& c, ReadOutcome outcome, Status status, uint64_t now) {
    c.state = ReadState::FAILED;
    c.outcome = outcome;
    c.status = status;
    c.servicedUs = now;
}
Status current(const ReadContext& c, const ReadTarget& target, uint64_t now, uint64_t age) {
    if (!shape(c) || !validTarget(target) || !sameTarget(c.target, target))
        return invalid(ReadError::TARGET, "stale read target");
    if (c.invalidated)
        return invalid(ReadError::TARGET, "read lifecycle evidence was invalidated");
    if (!age || now < c.servicedUs)
        return invalid(ReadError::TIME, "invalid read publication time");
    return Ok();
}
Status fields(const ReadContext& c, unsigned start, unsigned length, uint64_t now, uint64_t age,
              ReadWindow& window) {
    bool first = true;
    for (unsigned i = start; i < start + length; ++i) {
        if (!required(c, i))
            continue;
        const ReadValue& value = c.values[i];
        const ReadProvenance& p = value.provenance;
        if (!value.valid || !sameBinding(p.binding, c.target.channel.binding) ||
            p.nodeGeneration != c.target.nodeGeneration || p.index != value.object.index ||
            p.subindex != value.object.subindex || p.source != c.source)
            return invalid(ReadError::STATE, "read field incomplete or wrong provenance");
        if (p.earliestUs > p.latestUs || p.latestUs > p.deliveredUs || p.deliveredUs > now ||
            now - p.earliestUs > age)
            return invalid(ReadError::TIME, "read field is future or expired");
        if (first || p.earliestUs < window.earliestUs)
            window.earliestUs = p.earliestUs;
        if (first || p.latestUs > window.latestUs)
            window.latestUs = p.latestUs;
        first = false;
    }
    window.skewUs = window.latestUs - window.earliestUs;
    return Ok();
}
} // namespace

namespace Detail {
uint8_t measuredWidth(ReadKind kind, uint16_t index, uint8_t subindex, const ReadOptions& o) noexcept {
    if (subindex)
        return 0;
    if (kind == ReadKind::IDENTITY && o.identityWidths == IdentityWidths::MEASURED_U8 &&
        (index == 0x1009 || index == 0x100a))
        return 1;
    if (o.countWidths == CountWidths::MEASURED_U16 &&
        ((kind == ReadKind::DRIVER_SOFT_LIMITS && index == 0x607d) ||
         (kind == ReadKind::IO_OUTPUT_COMMAND && index == 0x60fe) ||
         (kind == ReadKind::HOMING && index == 0x6099)))
        return 2;
    return 0;
}
Status prepareRead(ReadContext& output, const ReadTarget& target, uint32_t operation, uint64_t now,
                   uint64_t deadline, const ReadOptions& options, ReadKind kind, uint8_t mask,
                   const CANOPEN::PdoRoute* route) noexcept {
    return prepare(output, target, operation, now, deadline, options, kind, mask, route);
}
Status beginGet(const ReadContext& c, const void* output, size_t outputSize,
                const ReadTarget& target, uint64_t now, uint64_t age, bool kindMatches,
                ReadWindow& window) noexcept {
    if (overlaps(output, outputSize, &c, sizeof c) ||
        overlaps(output, outputSize, &target, sizeof target))
        return invalid(ReadError::OVERLAP, "read output overlaps input");
    const Status status = current(c, target, now, age);
    if (!status)
        return status;
    if (!kindMatches || c.state != ReadState::SUCCEEDED || c.source != ReadSource::SDO)
        return invalid(ReadError::STATE, "read group incomplete or wrong context");
    return fields(c, 0, c.count, now, age, window);
}
namespace {
bool sameProduct(const IdentityValues& a, const IdentityValues& b) {
    return a.deviceType == b.deviceType && a.vendorId == b.vendorId && a.productCode == b.productCode &&
           a.modelCode == b.modelCode;
}
bool sameFirmware(const IdentityValues& a, const IdentityValues& b) {
    return a.hardwareVersion == b.hardwareVersion && a.softwareVersion == b.softwareVersion &&
           a.revision == b.revision && a.firmwareCode == b.firmwareCode;
}
} // namespace
IdentityCheck compareIdentity(const IdentityValues& expected, IdentityBasis basis,
                              const IdentityValues& observed, const IdentityReference& application) noexcept {
    IdentityCheck c;
    c.basis = basis;
    c.expected = expected;
    c.observed = observed;
    c.application = application;
    c.expectedMatch = sameProduct(expected, observed);
    c.applicationMatch = application.present && sameProduct(application.values, observed);
    c.documentedMatch = sameProduct(documentedIdentity(), observed);
    // The declared model is the only candidate. Only a MEASURED reference confirms it: no record was made
    // on a drive that matches the documented reference alone, so every gate would refuse that CONFIRMED.
    c.outcome = c.expectedMatch || c.applicationMatch ? IdentityOutcome::CONFIRMED : IdentityOutcome::UNCONFIRMED;
    // The qualification belongs to expected's firmware, whichever reference matched.
    c.firmwareUnqualified = !sameFirmware(expected, observed);
    return c;
}
} // namespace Detail

IdentityValues documentedIdentity() noexcept {
    // LC_StepDriverCAN_V1.1.eds DefaultValue of [1000], [1009], [100A], [1018sub1..3], [2000], [2001].
    IdentityValues v;
    v.deviceType = 0x00040192;
    v.hardwareVersion = 0x2608;
    v.softwareVersion = 0x0001;
    v.vendorId = 0x00001000;
    v.productCode = 0x00000001;
    v.revision = 0;
    v.modelCode = 0x0001;
    v.firmwareCode = 0;
    return v;
}
IdentityValues measuredIdentity() noexcept {
    // Both CL86-C specimens since 2026-11-04 (docs/device_conflicts.md Q01).
    IdentityValues v;
    v.deviceType = 0x00040192;
    v.hardwareVersion = 0x0C;
    v.softwareVersion = 0x20;
    v.vendorId = 0x00001000;
    v.productCode = 0x00000001;
    v.revision = 0;
    v.modelCode = 0x0400;
    v.firmwareCode = 0x0200;
    return v;
}
Status checkIdentity(IdentityCheck& output, const IdentityObservation& observed, const ReadTarget& current,
                     const IdentityValues& expected, IdentityBasis basis, uint64_t now) noexcept {
    // A local copy of an empty reference, so that only the caller's own inputs can overlap output.
    const IdentityReference none;
    return checkIdentity(output, observed, current, expected, basis, none, now);
}
Status checkIdentity(IdentityCheck& output, const IdentityObservation& observed, const ReadTarget& current,
                     const IdentityValues& expected, IdentityBasis basis, const IdentityReference& application,
                     uint64_t now) noexcept {
    if (overlaps(&output, sizeof output, &observed, sizeof observed) ||
        overlaps(&output, sizeof output, &current, sizeof current) ||
        overlaps(&output, sizeof output, &expected, sizeof expected) ||
        overlaps(&output, sizeof output, &application, sizeof application))
        return invalid(ReadError::OVERLAP, "identity check overlaps input");
    if (basis != IdentityBasis::DOCUMENTED && basis != IdentityBasis::MEASURED)
        return invalid(ReadError::ARGUMENT, "an identity reference needs a DOCUMENTED or MEASURED basis");
    if (!validTarget(current) || !sameTarget(observed.target, current))
        return invalid(ReadError::TARGET, "identity observation is not of the current binding and boot");
    if (observed.window.earliestUs > observed.window.latestUs || observed.window.latestUs > now)
        return invalid(ReadError::TIME, "identity observation window is after the supplied time");
    output = compareIdentity(expected, basis, identityValues(observed), application);
    return Ok();
}

Status prepareProbe(ReadContext& c, const ReadTarget& t, uint32_t operation, uint64_t now,
                    uint64_t deadline, const ReadOptions& options) noexcept {
    return prepare(c, t, operation, now, deadline, options, ReadKind::PROBE, 0, nullptr);
}
Status prepareIdentity(ReadContext& c, const ReadTarget& t, uint32_t operation, uint64_t now,
                       uint64_t deadline, const ReadOptions& options) noexcept {
    return prepare(c, t, operation, now, deadline, options, ReadKind::IDENTITY, 0, nullptr);
}
Status prepareState(ReadContext& c, const ReadTarget& t, uint32_t operation, uint64_t now,
                    uint64_t deadline, const ReadOptions& options, uint8_t mask,
                    const CANOPEN::PdoRoute* route) noexcept {
    return prepare(c, t, operation, now, deadline, options, ReadKind::STATE, mask, route);
}
Status prepareConfig(ReadContext& c, const ReadTarget& t, uint32_t operation, uint64_t now,
                     uint64_t deadline, const ReadOptions& options) noexcept {
    return prepare(c, t, operation, now, deadline, options, ReadKind::CONFIG, 0, nullptr);
}
Status validateRead(ReadKind kind, const ReadTarget& target, uint32_t operation, uint64_t now,
                 uint64_t deadline, const ReadOptions& options, uint8_t mask) noexcept {
    return validateInputs(target, operation, now, deadline, options, kind, mask, nullptr);
}
void resetRead(ReadContext& c) noexcept {
    new (static_cast<void*>(&c)) ReadContext();
}
Status nextRead(const ReadContext& c, uint64_t now, PreparedRead& output) noexcept {
    if (overlaps(&c, sizeof c, &output, sizeof output))
        return invalid(ReadError::OVERLAP, "read work overlaps context");
    if (!shape(c))
        return invalid(ReadError::STATE, "invalid read context");
    if (now < c.servicedUs || (c.state == ReadState::ACTIVE && now >= c.deadlineUs))
        return invalid(ReadError::TIME, "read deadline or backward time");
    if (c.state != ReadState::ACTIVE || c.source == ReadSource::TPDO) {
        output.ready = false;
        return Ok();
    }
    if (c.cursor >= c.count)
        return invalid(ReadError::STATE, "invalid active read cursor");
    PreparedRead candidate;
    candidate.ready = true;
    candidate.transfer = work(c);
    output = candidate;
    return Ok();
}
Status advanceRead(ReadContext& c, const CANOPEN::SdoCompletion& input, uint64_t now) noexcept {
    if (overlaps(&c, sizeof c, &input, sizeof input))
        return invalid(ReadError::OVERLAP, "read terminal overlaps context");
    if (!shape(c) || c.state != ReadState::ACTIVE || c.source != ReadSource::SDO ||
        c.cursor >= c.count)
        return invalid(ReadError::STATE, "not an active service read");
    const CANOPEN::SdoCompletion& evidence = input; // The overlap check makes a copy unnecessary.
    const CANOPEN::SdoTransfer expected = work(c);
    if (!CANOPEN::sameSdoWork(evidence.transfer, expected) ||
        evidence.nodeGeneration != c.target.nodeGeneration)
        return invalid(ReadError::CORRELATION, "read terminal does not match request");
    if (evidence.admittedUs < c.servicedUs || evidence.admittedUs >= c.deadlineUs ||
        evidence.completedUs < evidence.admittedUs || evidence.completedUs > now ||
        now < c.servicedUs)
        return invalid(ReadError::TIME, "invalid read admission or completion time");
    const bool success = evidence.outcome == CANOPEN::SdoOutcome::SUCCESS;
    if (!CANOPEN::checkUploadTerminal(evidence, expected.size))
        return invalid(ReadError::CORRELATION, "inconsistent service terminal evidence");
    const bool expired = now >= c.deadlineUs || evidence.completedUs >= c.deadlineUs;
    uint32_t raw = 0;
    if (success && !expired) {
        // The one refusal left, taken before the first mutation.
        const Status decoded = CANOPEN::readWord(evidence.data, evidence.size, expected.size, raw);
        if (!decoded)
            return decoded;
    }
    const unsigned slot = c.cursor;
    c.evidence = evidence;
    c.evidencePresent = true;
    c.uncertain |= evidence.effectUncertain;
    // Each of these means earlier replies on this route can no longer be assumed fresh. The values
    // and this terminal stay retained as history; only current publication is withdrawn. Never
    // cleared here: a retired observation stays retired, whatever its active read later reports.
    c.invalidated |= evidence.outcome == CANOPEN::SdoOutcome::REBOOT ||
                     evidence.outcome == CANOPEN::SdoOutcome::BINDING_INVALIDATED ||
                     evidence.outcome == CANOPEN::SdoOutcome::BUS_OFF ||
                     evidence.outcome == CANOPEN::SdoOutcome::CORRELATION_LOST;
    c.servicedUs = now;
    if (expired)
        fail(c, ReadOutcome::DEADLINE, invalid(ReadError::TIME, "read overall deadline"), now);
    else if (!success) {
        const ReadOutcome terminal = readOutcome(evidence.outcome);
        fail(c, terminal,
             terminal == ReadOutcome::PROTOCOL_REJECTED
                 ? Status(Err::PROTOCOL_ERROR, 0, "native SDO rejection")
             : terminal == ReadOutcome::SERVICE_TIMEOUT
                 ? invalid(ReadError::TIME, "read queue or response budget expired")
                 : invalid(ReadError::STATE, "read service failed"),
             now);
    } else {
        ReadValue& value = c.values[slot];
        value.raw = raw;
        value.valid = true;
        value.provenance.binding = c.target.channel.binding;
        value.provenance.nodeGeneration = c.target.nodeGeneration;
        value.provenance.index = expected.index;
        value.provenance.subindex = expected.subindex;
        value.provenance.earliestUs = evidence.admittedUs;
        value.provenance.latestUs = evidence.completedUs;
        value.provenance.deliveredUs = now;
        if (expected.index == 0x1003 && expected.subindex == 0 && raw > 4)
            fail(c, ReadOutcome::REPLY_ERROR,
                 invalid(ReadError::VALUE, "error history exceeds four source entries"), now);
        else
            progress(c);
    }
    return Ok();
}
Status advanceRead(ReadContext& c, const CANOPEN::PdoRecord& record, uint64_t now) noexcept {
    if (overlaps(&c, sizeof c, &record, sizeof record))
        return invalid(ReadError::OVERLAP, "PDO read overlaps context");
    if (!shape(c) || c.state != ReadState::ACTIVE || c.source != ReadSource::TPDO ||
        c.kind != ReadKind::STATE)
        return invalid(ReadError::STATE, "not an active passive read");
    if (now < c.servicedUs || now >= c.deadlineUs || !qualified(c, record, now))
        return invalid(ReadError::TARGET, "PDO evidence is stale, unqualified or expired");
    CANOPEN::PdoSample decoded;
    if (!CANOPEN::decodePdo(record.observation.sample.frame, c.pdoRoute, decoded))
        return invalid(ReadError::VALUE, "invalid complete PDO frame");
    // First pass refuses; the second cannot fail.
    for (unsigned i = 0; i < c.count; ++i) {
        const ReadValue& value = c.values[i];
        bool found = false;
        for (unsigned j = 0; j < decoded.route.layout.mapping.count; ++j) {
            const CANOPEN::PdoValue& source = decoded.values[j];
            found |= source.object.index == value.object.index &&
                     source.object.subindex == value.object.subindex &&
                     source.object.widthBytes == value.object.widthBytes;
        }
        if (!found)
            return invalid(ReadError::VALUE, "missing selected PDO field");
    }
    for (unsigned i = 0; i < c.count; ++i) {
        ReadValue& value = c.values[i];
        for (unsigned j = 0; j < decoded.route.layout.mapping.count; ++j) {
            const CANOPEN::PdoValue& source = decoded.values[j];
            if (source.object.index != value.object.index ||
                source.object.subindex != value.object.subindex ||
                source.object.widthBytes != value.object.widthBytes)
                continue;
            value.raw = source.raw;
            value.valid = true;
            value.provenance.binding = c.target.channel.binding;
            value.provenance.nodeGeneration = c.target.nodeGeneration;
            value.provenance.mappingGeneration = c.pdoRoute.generation;
            value.provenance.source = ReadSource::TPDO;
            value.provenance.index = value.object.index;
            value.provenance.subindex = value.object.subindex;
            value.provenance.earliestUs = value.provenance.latestUs =
                record.observation.time.receivedUs;
            value.provenance.deliveredUs = now;
            value.provenance.captureKnown = true;
            value.provenance.evidenceId = record.qualification.evidenceId;
        }
    }
    c.servicedUs = now;
    progress(c);
    return Ok();
}
Status advanceRead(ReadContext& c, ReadOutcome reason, uint64_t now) noexcept {
    if (!shape(c) || c.state != ReadState::ACTIVE)
        return invalid(ReadError::STATE, "read is not active");
    if (now < c.servicedUs || (reason == ReadOutcome::DEADLINE && now < c.deadlineUs))
        return invalid(ReadError::TIME, "invalid local read termination time");
    if (reason != ReadOutcome::DEADLINE && reason != ReadOutcome::CANCELLED &&
        reason != ReadOutcome::INVALIDATED)
        return invalid(ReadError::ARGUMENT, "invalid local read termination");
    c.invalidated |= reason == ReadOutcome::INVALIDATED;
    if (now >= c.deadlineUs)
        reason = ReadOutcome::DEADLINE;
    c.uncertain |= c.source == ReadSource::SDO;
    fail(c, reason,
         invalid(reason == ReadOutcome::DEADLINE ? ReadError::TIME : ReadError::STATE,
                 "local read termination"),
         now);
    return Ok();
}

Status checkProbe(const ReadContext& c, const ReadTarget& target, uint64_t now, uint64_t age,
                  ProbeObservation& output) noexcept {
    ProbeObservation candidate;
    const Status status = beginGet(c, &output, sizeof output, target, now, age,
                                   c.kind == ReadKind::PROBE, candidate.window);
    if (!status)
        return status;
    candidate.target = c.target;
    candidate.deviceType = c.values[0].raw;
    candidate.provenance = c.values[0].provenance;
    output = candidate;
    return Ok();
}
Status getIdentity(const ReadContext& c, const ReadTarget& target, uint64_t now, uint64_t age,
                   IdentityObservation& output) noexcept {
    IdentityObservation candidate;
    const Status status = beginGet(c, &output, sizeof output, target, now, age,
                                   c.kind == ReadKind::IDENTITY, candidate.window);
    if (!status)
        return status;
    candidate.target = c.target;
    candidate.deviceType = c.values[0].raw;
    candidate.hardwareVersion = uint16_t(c.values[1].raw);
    candidate.hardwareVersionWidth = c.values[1].object.widthBytes;
    candidate.softwareVersion = uint16_t(c.values[2].raw);
    candidate.softwareVersionWidth = c.values[2].object.widthBytes;
    candidate.identityEntries = uint8_t(c.values[3].raw);
    candidate.vendorId = c.values[4].raw;
    candidate.productCode = c.values[5].raw;
    candidate.revision = c.values[6].raw;
    candidate.modelCode = uint16_t(c.values[7].raw);
    candidate.firmwareCode = uint16_t(c.values[8].raw);
    copyProvenance(c, candidate.fields);
    output = candidate;
    return Ok();
}
Status getConfig(const ReadContext& c, const ReadTarget& target, uint64_t now, uint64_t age,
                 ConfigObservation& output) noexcept {
    ConfigObservation candidate;
    const Status status = beginGet(c, &output, sizeof output, target, now, age,
                                   c.kind == ReadKind::CONFIG, candidate.window);
    if (!status)
        return status;
    candidate.target = c.target;
    candidate.syncCobId = c.values[0].raw;
    candidate.emcyCobId = c.values[1].raw;
    candidate.producerTimeMs = uint16_t(c.values[2].raw);
    candidate.sdoEntries = uint8_t(c.values[3].raw);
    candidate.clientToServer = c.values[4].raw;
    candidate.serverToClient = c.values[5].raw;
    copyProvenance(c, candidate.fields);
    output = candidate;
    return Ok();
}
Status validateStateBlock(const ReadContext& c, StateBlock block, const ReadTarget& target,
                       uint64_t now, uint64_t age, ReadWindow& window,
                       const CANOPEN::PdoRecord* pdo) noexcept {
    if (overlaps(&window, sizeof window, &c, sizeof c) ||
        overlaps(&window, sizeof window, &target, sizeof target) ||
        (pdo && overlaps(&window, sizeof window, pdo, sizeof *pdo)))
        return invalid(ReadError::OVERLAP, "state window overlaps input");
    Status status = current(c, target, now, age);
    if (!status)
        return status;
    const unsigned b = static_cast<unsigned>(block);
    if (c.kind != ReadKind::STATE || b >= STATE_BLOCKS || !(c.blockMask & (1u << b)))
        return invalid(ReadError::STATE, "state block not selected");
    if ((c.source == ReadSource::TPDO && (!pdo || !qualified(c, *pdo, now))) ||
        (c.source == ReadSource::SDO && pdo))
        return invalid(ReadError::TARGET, "current PDO qualification unavailable");
    const unsigned start = c.blockStart[b], length = c.blockLength[b];
    ReadWindow bounds;
    status = fields(c, start, length, now, age, bounds);
    if (!status)
        return status;
    for (unsigned i = start; i < start + length; ++i) {
        if (!required(c, i))
            continue;
        if (c.source == ReadSource::TPDO &&
            (c.values[i].provenance.mappingGeneration != c.pdoRoute.generation ||
             c.values[i].provenance.evidenceId != pdo->qualification.evidenceId ||
             c.values[i].provenance.earliestUs <= pdo->qualification.establishedUs ||
             c.values[i].provenance.earliestUs <= pdo->boundaryUs))
            return invalid(ReadError::TARGET, "withdrawn PDO sample provenance");
    }
    if (block == StateBlock::ERROR_HISTORY && c.values[start].raw > 4)
        return invalid(ReadError::VALUE, "error history count out of range");
    window = bounds;
    return Ok();
}
Status classifyRead(const ReadContext& c, const RepeatPermission* permissions, size_t count,
                    RetryClass& output) noexcept {
    if (overlaps(&output, sizeof output, &c, sizeof c) ||
        (permissions && count <= REPEAT_PERMISSIONS &&
         overlaps(&output, sizeof output, permissions, count * sizeof *permissions)))
        return invalid(ReadError::OVERLAP, "read class output overlaps input");
    if (!shape(c))
        return invalid(ReadError::STATE, "read class needs a prepared read");
    if ((!permissions && count) || count > REPEAT_PERMISSIONS)
        return invalid(ReadError::ARGUMENT, "invalid repeat permission list");
    for (size_t k = 0; k < count; ++k)
        if (!permissions[k].record)
            return invalid(ReadError::ARGUMENT, "repeat permission without a decision record");
    output = readClass(c, permissions, count);
    return Ok();
}
Status getStateBlock(const ReadContext& c, StateBlock block, const ReadTarget& target, uint64_t now,
                     uint64_t age, StateObservation& output,
                     const CANOPEN::PdoRecord* pdo) noexcept {
    if (overlaps(&output, sizeof output, &c, sizeof c) ||
        overlaps(&output, sizeof output, &target, sizeof target) ||
        (pdo && overlaps(&output, sizeof output, pdo, sizeof *pdo)))
        return invalid(ReadError::OVERLAP, "state output overlaps input");
    ReadWindow window;
    const Status status = validateStateBlock(c, block, target, now, age, window, pdo);
    if (!status)
        return status;
    new (static_cast<void*>(&output)) StateObservation();
    output.target = c.target;
    output.block = block;
    output.window = window;
    const unsigned b = static_cast<unsigned>(block);
    const unsigned start = c.blockStart[b], length = c.blockLength[b];
    for (unsigned i = start; i < start + length; ++i)
        if (required(c, i))
            output.fields[output.fieldCount++] = c.values[i].provenance;
    const ReadValue* v = c.values + start;
    switch (block) {
    case StateBlock::ERRORS:
        output.errorRegister = uint8_t(v[0].raw);
        output.errorCode = uint16_t(v[1].raw);
        break;
    case StateBlock::ERROR_HISTORY:
        output.errorCount = uint8_t(v[0].raw);
        for (unsigned i = 0; i < output.errorCount; ++i)
            output.errorHistory[i] = v[i + 1].raw;
        break;
    case StateBlock::MONITORS:
        output.monitor = uint16_t(v[0].raw);
        output.logicalInputs = uint16_t(v[1].raw);
        output.logicalOutputs = uint16_t(v[2].raw);
        break;
    case StateBlock::STATUS:
        output.statusword = uint16_t(v[0].raw);
        output.modeRaw = uint8_t(v[1].raw);
        break;
    case StateBlock::FEEDBACK:
        output.actualPosition = signed32(v[0].raw);
        output.actualVelocity = signed32(v[1].raw);
        break;
    case StateBlock::INPUTS:
        output.digitalInputs = v[0].raw;
        break;
    }
    return Ok();
}
} // namespace LICHUAN_C
} // namespace MotorControlCAN
