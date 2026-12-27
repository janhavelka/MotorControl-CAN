// SPDX-License-Identifier: MIT
#include "ReadPlan.h"
#include "../../ExactArithmetic.h"
#include <MotorControlCAN/profiles/lichuan_c/Position.h>
#include <MotorControlCAN/profiles/lichuan_c/State.h>
#include <cmath>
#include <new>

namespace MotorControlCAN {
namespace LICHUAN_C {
using namespace Detail;
namespace {
constexpr int64_t TARGET_MINIMUM = -1000000;
constexpr int64_t TARGET_MAXIMUM = 1000000;
constexpr uint32_t MAXIMUM_POSITION_SPEED_RPM = 3000;
constexpr uint32_t MAXIMUM_RAMP_TIME_MS = 2000;

// The high word is already below the divisor, so the quotient fits one word. Here the
// largest divisor is 100 * 3000 rpm * UINT32_MAX, so doubling a remainder fits too.
uint64_t divideDuration(uint64_t high, uint64_t low, uint64_t divisor, uint64_t& remainder) {
    if (!high) {
        remainder = low % divisor;
        return low / divisor;
    }
    uint64_t quotient = 0;
    remainder = high;
    for (unsigned bit = 64; bit > 0; --bit) {
        remainder = (remainder << 1) | ((low >> (bit - 1)) & 1);
        quotient <<= 1;
        if (remainder >= divisor) {
            remainder -= divisor;
            ++quotient;
        }
    }
    return quotient;
}

Status error(PositionParameterError detail, const char* message, Err code = Err::INVALID_CONFIG) {
    return Status(code, static_cast<int32_t>(detail), message);
}

Status axisStatus(Status status) {
    if (!status)
        status.detail += static_cast<int32_t>(PositionParameterError::AXIS_ERROR_BASE);
    return status;
}

bool inRange(const NativeQuantity& value) {
    return value.integral >= TARGET_MINIMUM && value.integral <= TARGET_MAXIMUM &&
           !(value.integral == TARGET_MINIMUM && value.numerator && value.negative) &&
           !(value.integral == TARGET_MAXIMUM && value.numerator && !value.negative);
}

Status requestedRange(const PreparedTarget& target) {
    if (!target.exactArithmetic) {
        const int64_t lowerDistance = target.effectiveNative - TARGET_MINIMUM;
        const int64_t upperDistance = TARGET_MAXIMUM - target.effectiveNative;
        const int64_t distance = lowerDistance < upperDistance ? lowerDistance : upperDistance;
        // Comparing the bound with exact small distances avoids rounding a tiny
        // outward uncertainty away when the effective integer is at a limit.
        if (!std::isfinite(target.absoluteErrorBound) || target.absoluteErrorBound < 0 ||
            target.absoluteErrorBound > static_cast<double>(distance))
            return error(PositionParameterError::RANGE,
                         "approximate requested position may exceed the native target range",
                         Err::ILLEGAL_VALUE);
        return Ok();
    }

    // Quantization records effective-requested for the encoded value, before
    // adding a relative basis. Reconstructing from it avoids subtracting a
    // possibly INT64_MIN reference or duplicating coordinate conversion.
    NativeQuantity requested;
    requested.numerator = target.quantization.errorNumerator;
    requested.denominator = target.quantization.errorDenominator;
    requested.negative = requested.numerator && !target.quantization.errorNegative;
    Status status = addNativeInteger(requested, target.effectiveNative, requested);
    if (!status) {
        status.detail += static_cast<int32_t>(AxisError::UNIT_ERROR_BASE);
        return axisStatus(status);
    }
    if (!inRange(requested))
        return error(PositionParameterError::RANGE,
                     "requested position exceeds the native target range", Err::ILLEGAL_VALUE);
    return Ok();
}
} // namespace

Status preparePositionParameters(PreparedPositionParameters& output, SettingsModel model,
                                 const PositionRequest& request, const AxisConfig& axis,
                                 const AxisReference* reference, const DriverSettings& settings,
                                 uint64_t nowUs) noexcept {
    if (overlaps(&output, sizeof output, &request, sizeof request) ||
        overlaps(&output, sizeof output, &axis, sizeof axis) ||
        overlaps(&output, sizeof output, &settings, sizeof settings) ||
        (reference && overlaps(&output, sizeof output, reference, sizeof *reference)))
        return error(PositionParameterError::OVERLAP, "position parameters overlap input");
    if (model != SettingsModel::CL86_C && model != SettingsModel::OL86_C)
        return error(PositionParameterError::MODEL, "explicit documented 86C model required");
    if (nowUs > uint64_t(INT64_MAX))
        return error(PositionParameterError::ARGUMENT,
                     "position parameters require a valid current time");
    if (axis.positionRepresentation != NativeRepresentation::INTEGER)
        return error(PositionParameterError::REPRESENTATION,
                     "86C position target requires integer native representation",
                     Err::UNSUPPORTED);
    if (settings.positionSpeedRpm > MAXIMUM_POSITION_SPEED_RPM ||
        settings.rampUpTimeMs > MAXIMUM_RAMP_TIME_MS ||
        settings.rampDownTimeMs > MAXIMUM_RAMP_TIME_MS)
        return error(PositionParameterError::RANGE, "position profile exceeds native rpm/ms ranges",
                     Err::ILLEGAL_VALUE);

    AxisReference currentReference;
    if (reference) {
        if (reference->nowUs > nowUs)
            return axisStatus(Status(Err::INVALID_CONFIG,
                                     static_cast<int32_t>(AxisError::CLOCK_ERROR),
                                     "position preparation time precedes reference time"));
        currentReference = *reference;
        currentReference.nowUs = nowUs;
        reference = &currentReference;
    }

    PreparedPositionParameters candidate;
    Status status = preparePosition(request, axis, reference, candidate.target);
    if (!status)
        return axisStatus(status);
    if (candidate.target.effectiveNative < TARGET_MINIMUM ||
        candidate.target.effectiveNative > TARGET_MAXIMUM)
        return error(PositionParameterError::RANGE,
                     "effective position exceeds the native target range", Err::ILLEGAL_VALUE);
    status = requestedRange(candidate.target);
    if (!status)
        return status;

    candidate.model = model;
    candidate.axis = axis;
    candidate.settings = settings;
    candidate.targetNative = static_cast<int32_t>(candidate.target.effectiveNative);
    candidate.preparedUs = nowUs;
    output = candidate;
    return Ok();
}

namespace {
// The download widths and directions come from the reviewed ledger. A ledger change that alters
// them stops this compiling instead of silently changing the bytes.
static_assert(OBJECT_607A_00.widthBytes == 4 && OBJECT_6081_00.widthBytes == 4 &&
                  OBJECT_6083_00.widthBytes == 4 && OBJECT_6084_00.widthBytes == 4 &&
                  OBJECT_6040_00.widthBytes == 2,
              "move downloads use the EDS widths");
static_assert(OBJECT_607A_00.sdoAccess == SdoAccess::READ_WRITE &&
                  OBJECT_6081_00.sdoAccess == SdoAccess::READ_WRITE &&
                  OBJECT_6083_00.sdoAccess == SdoAccess::READ_WRITE &&
                  OBJECT_6084_00.sdoAccess == SdoAccess::READ_WRITE &&
                  OBJECT_6040_00.sdoAccess == SdoAccess::WRITE_ONLY,
              "move downloads need writable objects");
// Parameter order: target position, profile speed, acceleration time, deceleration time, then the
// edge (EN86/ZH86 p11-12, OP86 p9-10). The bit of each object in setupMask is its position here.
const ObjectDescriptor* const SETUP[4] = {&OBJECT_607A_00, &OBJECT_6081_00, &OBJECT_6083_00,
                                          &OBJECT_6084_00};
constexpr uint16_t TRIGGER_WORD = 0x001f; // 15 to 31: bit 4 rising, bit 6 clear (absolute).
// 15 to 95: bit 4 rising, bit 6 set (relative), EN86/ZH86 p12 and OP86 p10. Bit 5 stays clear.
constexpr uint16_t RELATIVE_TRIGGER_WORD = 0x005f;
constexpr uint16_t REARM_WORD = 0x000f;   // Project policy after completion (DEC-8).
constexpr uint8_t OBSERVATION_MASK =
    uint8_t((1u << unsigned(StateBlock::MONITORS)) | (1u << unsigned(StateBlock::STATUS)) |
            (1u << unsigned(StateBlock::FEEDBACK)));
// 2100 bits a move tolerates at admission: in place and homed are idle reports.
constexpr uint16_t IDLE_MONITOR_BITS = MONITOR_POSITION_COMPLETE | MONITOR_HOMING_COMPLETE;
// 2100 bits that end a running move's observation scope: alarm, released and both soft limits.
constexpr uint16_t SCOPE_MONITOR_BITS =
    MONITOR_ALARM | MONITOR_RELEASED | MONITOR_POSITIVE_SOFT_LIMIT | MONITOR_NEGATIVE_SOFT_LIMIT;

Status moveError(MoveError detail, const char* message, Err code = Err::INVALID_CONFIG) {
    return Status(code, static_cast<int32_t>(detail), message);
}
Status based(Status status, MoveError base) {
    if (!status)
        status.detail += static_cast<int32_t>(base);
    return status;
}
// Each term is at most 2^33 and the count is single digit, so this cannot wrap.
uint64_t serviceBudget(const MoveOptions& o, uint64_t services) {
    return services * serviceBudgetUs(o.service.responseTimeoutUs);
}
bool optionsValid(const MoveOptions& o) {
    return validResponseTimeout(o.service.responseTimeoutUs) &&
           o.service.identityWidths == IdentityWidths::DECLARED_U16 &&
           o.service.countWidths == CountWidths::DECLARED_U8 && o.observationIntervalUs;
}
bool signalValid(const MoveSignal& s) {
    return (s.source == MoveSignalSource::STATUSWORD || s.source == MoveSignalSource::MONITOR) &&
           s.mask && !(s.value & uint16_t(~s.mask));
}
bool reported(const MoveSignal& s, const MoveSample& sample) {
    const uint16_t word = s.source == MoveSignalSource::STATUSWORD ? sample.statusword : sample.monitor;
    return (word & s.mask) == s.value;
}
uint32_t raw(const ReadContext& c, StateBlock block, unsigned field) {
    return c.values[c.blockStart[static_cast<unsigned>(block)] + field].raw;
}
// The admission read: fresh, complete, after the 000F and under the reservation, of an idle drive.
Status checkState(const ReadContext& state, const AxisReservation& r,
                  const CANOPEN::SdoCompletion& control, uint64_t now, uint64_t age,
                  bool inputs, MoveSample& sample) {
    ReadWindow bounds;
    const uint8_t fields = inputs ? DECISION_STOP | DECISION_INPUTS : DECISION_STOP;
    const Status checked = checkDecisionCycle(state, r.target, now, age, control.completedUs, fields, &bounds);
    if (!checked)
        return moveError(MoveError::STATE, checked.msg);
    if (state.startedUs < r.acquiredUs)
        return moveError(MoveError::STATE, "move state predates the current reservation");
    MoveSample s;
    s.source = state.source;
    s.acceptedCorrelation = acceptedCorrelation(state);
    s.present = true;
    s.statusword = uint16_t(raw(state, StateBlock::STATUS, 0));
    s.modeRaw = uint8_t(raw(state, StateBlock::STATUS, 1));
    s.monitor = uint16_t(raw(state, StateBlock::MONITORS, 0));
    s.earliestUs = bounds.earliestUs;
    s.latestUs = bounds.latestUs;
    if (s.modeRaw != 1)
        return moveError(MoveError::STATE,
                         "move needs reported mode 1; no sequence changes mode on an enabled drive");
    if ((s.statusword & STATUS_LOW_BITS) != STATUS_LOW_BITS)
        return moveError(MoveError::STATE, "move needs 6041 low bits 111 after the 000F");
    if (s.monitor & uint16_t(~IDLE_MONITOR_BITS))
        return moveError(MoveError::STATE,
                         "move needs 2100 with no running, alarm, released, limit or unknown bit");
    sample = s;
    return Ok();
}
// The reused profile: a fresh, complete, unretired read of this axis under the reservation. Bits of
// setupMask whose stored value already equals the request are cleared; 607A is always written.
Status checkStored(const DriverContext* stored, const AxisReservation& r, uint64_t now,
                   uint64_t age, const DriverSettings& settings, uint8_t& mask) {
    DriverObservation observed;
    if (!stored || stored->read.kind != ReadKind::DRIVER_MOTION_PARAMETERS ||
        stored->read.startedUs < r.acquiredUs)
        return moveError(MoveError::STATE,
                         "profile reuse needs a fresh unretired MOTION_PARAMETERS read on this route");
    const Status status = getDriver(*stored, r.target, now, age, observed);
    if (!status)
        return moveError(MoveError::STATE, status.msg);
    if (observed.window.earliestUs < r.acquiredUs)
        return moveError(MoveError::STATE, "profile acquisition predates the move reservation");
    uint8_t m = 0xf;
    if (observed.positionSpeedRpm == settings.positionSpeedRpm)
        m &= uint8_t(~2u);
    if (observed.rampUpTimeMs == settings.rampUpTimeMs)
        m &= uint8_t(~4u);
    if (observed.rampDownTimeMs == settings.rampDownTimeMs)
        m &= uint8_t(~8u);
    mask = m;
    return Ok();
}
// 6081 is U32 rpm. Only a destination of motor turns per minute, quantized to an integer, is rpm.
Status checkSpeed(const PreparedVelocityTarget& v) {
    if (v.rateBasis != NativeRateBasis::MOTOR_TURNS || v.rateTime != TimeUnit::MINUTE ||
        v.representation != NativeRepresentation::INTEGER)
        return moveError(MoveError::RATE_BASIS,
                         "6081 is rpm: the speed must be prepared as integer motor turns per minute");
    const int64_t effective = v.effectiveNative;
    if (effective < 1 || effective > int64_t(MAXIMUM_POSITION_SPEED_RPM))
        return moveError(MoveError::RANGE, "quantized speed outside 1..3000 rpm", Err::ILLEGAL_VALUE);
    if (!v.exactArithmetic) {
        const double e = v.absoluteErrorBound;
        if (!std::isfinite(e) || e < 0 || e >= double(effective) ||
            e > double(int64_t(MAXIMUM_POSITION_SPEED_RPM) - effective))
            return moveError(MoveError::RANGE, "approximate speed may leave 1..3000 rpm",
                             Err::ILLEGAL_VALUE);
        return Ok();
    }
    const NativeQuantity& q = v.requestedNative;
    const bool positive = q.integral > 0 || (q.integral == 0 && q.numerator && !q.negative);
    const bool withinMaximum = q.integral < int64_t(MAXIMUM_POSITION_SPEED_RPM) ||
                               (q.integral == int64_t(MAXIMUM_POSITION_SPEED_RPM) &&
                                (!q.numerator || q.negative));
    if (!positive || !withinMaximum)
        return moveError(MoveError::RANGE, "requested speed outside 0..3000 rpm, or not positive",
                         Err::ILLEGAL_VALUE);
    return Ok();
}
struct Checked {
    MotionInputAdmission inputAdmission;
    PreparedPositionParameters parameters;
    PreparedVelocityTarget speed;
    MoveSample admission;
    IdentityCheck identity;
    bool known = false;
    int64_t displacement = 0;
    uint8_t mask = 0xf;
};
// A binding alone does not identify the host window or the home it was measured from.
bool sameBoundLimits(const AxisConfig& a, const AxisConfig& b) {
    return a.softLimitsKnown && b.softLimitsKnown && a.referenceGeneration == b.referenceGeneration &&
           a.softMinimum == b.softMinimum && a.softMaximum == b.softMaximum;
}
// The relative capability gate: the request's host basis must be the drive's measured native base.
// A queued base would need an edge in a running curve, which the idle admission excludes, and a
// target queue no source documents, so no evidence value can admit it.
Status checkBasis(const MoveEvidence& e, RelativeBasis basis) {
    if (e.relativeBase > RelativeBase::COMMANDED)
        return moveError(MoveError::ARGUMENT, "invalid relative base evidence");
    if (basis == RelativeBasis::QUEUED)
        return moveError(MoveError::RELATIVE_BASIS,
                         "a queued relative base needs a target queue; moves start only from idle",
                         Err::UNSUPPORTED);
    if (e.relativeBase == RelativeBase::UNMEASURED)
        return moveError(MoveError::RELATIVE_BASIS,
                         "the drive's relative base is not measured for this firmware",
                         Err::UNSUPPORTED);
    const RelativeBasis measured =
        e.relativeBase == RelativeBase::ACTUAL ? RelativeBasis::ACTUAL : RelativeBasis::COMMANDED;
    if (basis != measured)
        return moveError(MoveError::RELATIVE_BASIS,
                         "the requested basis is not the drive's measured relative base",
                         Err::UNSUPPORTED);
    return Ok();
}
// The witness rules before arithmetic. An absolute move needs none, and refuses a supplied known one
// that is not idle, stationary ACTUAL. A relative move needs one of its own basis in the selected coordinate basis,
// because the drive's base at the edge must still be what it says.
Status checkWitness(const AxisReference* reference, bool relative, RelativeBasis basis) {
    if (!relative)
        return reference && reference->nativeKnown &&
                       (!reference->idle || !reference->stationary ||
                        reference->basis != RelativeBasis::ACTUAL)
                   ? moveError(MoveError::REFERENCE,
                               "a supplied witness must be idle, stationary actual command coordinates")
                   : Ok();
    if (!reference || !reference->idle || !reference->stationary || reference->basis != basis)
        return moveError(MoveError::REFERENCE,
                         "a relative witness must be idle, stationary, of the request's basis and "
                         "in the selected coordinate basis");
    return Ok();
}
enum class MoveForm { ABSOLUTE, RELATIVE, ANGLE };
// Every refusal of the move preparations, writing only the caller's local result.
Status checkMove(const MoveContext& output, const AxisReservation& r, const ReadTarget& current,
                 const ReadContext& state, const CANOPEN::SdoCompletion& control,
                 const IdentityObservation& identity, const MoveEvidence& e,
                 const MoveRequest& request, const MoveProfile& profile,
                 const DriverContext* stored, const AxisConfig& axis,
                 const AxisReference* reference, MoveForm form, uint32_t operation, uint64_t now,
                 uint64_t deadline, const MoveOptions& options, Checked& result) {
    const bool relative = form == MoveForm::RELATIVE;
    const bool angle = form == MoveForm::ANGLE;
    const void* inputs[] = {&r, &current, &state, &control, &identity, &e, &request,
                            &profile, &axis, &options, &result};
    const size_t sizes[] = {sizeof r, sizeof current, sizeof state, sizeof control,
                            sizeof identity, sizeof e, sizeof request, sizeof profile,
                            sizeof axis, sizeof options, sizeof result};
    for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; ++i)
        if (overlaps(&output, sizeof output, inputs[i], sizes[i]))
            return moveError(MoveError::OVERLAP, "move preparation overlaps input");
    if ((stored && overlaps(&output, sizeof output, stored, sizeof *stored)) ||
        (reference && overlaps(&output, sizeof output, reference, sizeof *reference)))
        return moveError(MoveError::OVERLAP, "move preparation overlaps input");
    if (e.gate == MoveGate::CLOSED)
        return moveError(MoveError::CAPABILITY,
                         "move is gated: acceptance and completion are not established",
                         Err::UNSUPPORTED);
    if (e.gate > MoveGate::MEASURED || !e.record || !signalValid(e.acceptance) ||
        !signalValid(e.completion) || e.rule == CompletionRule::NONE ||
        e.rule > CompletionRule::AFTER_ACCEPTANCE || profile.setup > MoveSetup::REUSE_STORED)
        return moveError(MoveError::ARGUMENT, "invalid move evidence record, signals or setup");
    // A wrapped angle resolves to an absolute endpoint; it never uses the relative wire trigger.
    if (request.position.relative != relative || request.position.wrapped != angle ||
        request.position.basis > RelativeBasis::QUEUED)
        return moveError(MoveError::ARGUMENT,
                         angle      ? "angle move needs a wrapped absolute target"
                         : relative ? "relative move needs an unwrapped relative target"
                                    : "absolute move needs an unwrapped absolute target");
    if (angle && (!reference || !reference->idle || !reference->stationary ||
                  reference->basis != RelativeBasis::ACTUAL))
        return moveError(
            MoveError::REFERENCE,
            "angle move needs fresh idle stationary actual coordinates in the selected coordinate basis");
    if (profile.immediateUpdate)
        return moveError(MoveError::CAPABILITY,
                         "immediate update (003F, 007F) puts a new edge in a curve: unsupported",
                         Err::UNSUPPORTED);
    if (relative) {
        const Status basis = checkBasis(e, request.position.basis);
        if (!basis)
            return basis;
    }
    if (!validReservation(r) || !operation || (options.noDeadline ? deadline != 0 : deadline <= now) || now > uint64_t(INT64_MAX) ||
        r.acquiredUs > now || !optionsValid(options))
        return moveError(MoveError::ARGUMENT, "invalid move reservation, identity, time or budgets");
    if (!options.noDeadline && deadline - now <= serviceBudget(options, MOVE_SERVICE_STEPS))
        return moveError(MoveError::TIME,
                         "move deadline does not cover every scheduled service at its budgets");
    if (!sameTarget(r.target, current) || !sameBinding(axis.binding, r.target.channel.binding))
        return moveError(MoveError::TARGET, "move reservation, route or axis is not current");
    if (e.model != r.model)
        return moveError(MoveError::CAPABILITY, "no measured move evidence for this model",
                         Err::UNSUPPORTED);
    // Prompt 57: another product is another profile, so the product fields refuse; another firmware
    // only flags the move, which then runs on a firmware its record was not made on.
    if (!checkIdentity(result.identity, identity, r.target, identityValues(e.firmware),
                       IdentityBasis::MEASURED, now))
        return moveError(MoveError::CAPABILITY, "move needs a current identity read of this boot",
                         Err::UNSUPPORTED);
    if (!result.identity.expectedMatch)
        return moveError(MoveError::CAPABILITY,
                         "identity product fields (1000, 1018:01, 1018:02, 2000) differ from the move record",
                         Err::UNSUPPORTED);
    if (!acknowledgedControlWrite(control, r, now) || controlWord(control.transfer) != REARM_WORD)
        return moveError(MoveError::STATE,
                         "move needs the actual latest acknowledged 000F under this reservation");
    Status s = checkState(state, r, control, now, options.maximumAgeUs, options.limits != nullptr, result.admission);
    if (!s)
        return s;
    if (reported(e.acceptance, result.admission))
        return moveError(MoveError::ACCEPTANCE,
                         "acceptance is reported before the trigger, so it cannot show this one");
    if (!profile.rampUpTimeMs || profile.rampUpTimeMs > MAXIMUM_RAMP_TIME_MS ||
        !profile.rampDownTimeMs || profile.rampDownTimeMs > MAXIMUM_RAMP_TIME_MS)
        return moveError(MoveError::RANGE, "ramp times must be 1..2000 ms; zero is unqualified",
                         Err::ILLEGAL_VALUE);
    s = checkWitness(reference, relative, request.position.basis);
    if (!s)
        return s;
    s = prepareVelocityTarget(request.speed, axis, result.speed);
    if (!s)
        return based(s, MoveError::RATE_ERROR_BASE);
    if (!sameBinding(result.speed.binding, r.target.channel.binding))
        return moveError(MoveError::TARGET, "speed was prepared for another binding");
    s = checkSpeed(result.speed);
    if (!s)
        return s;
    s = checkPulseRate(r, result.speed.effectiveNative, now, options.maximumAgeUs);
    if (!s)
        return s;
    // An acceleration-form 6083 holds only for the start it was computed for (prompt 60 stage (c)).
    const RampSource& source = profile.rampSource;
    if (source.acceleration &&
        (source.use != RampUse::MOVE_START || !sameBinding(source.binding, r.target.channel.binding) ||
         source.speedNative != result.speed.effectiveNative ||
         source.effectiveMs != profile.rampUpTimeMs))
        return moveError(MoveError::RAMP_SOURCE,
                         "the acceleration-form 6083 is not this move start's: another use, binding, "
                         "speed or time");
    DriverSettings settings;
    settings.positionSpeedRpm = uint32_t(result.speed.effectiveNative);
    settings.rampUpTimeMs = profile.rampUpTimeMs;
    settings.rampDownTimeMs = profile.rampDownTimeMs;
    s = preparePositionParameters(result.parameters, r.model, request.position, axis, reference,
                                  settings, now);
    if (!s)
        return based(s, MoveError::PARAMETER_ERROR_BASE);
    const PreparedTarget& target = result.parameters.target;
    // Like the state read, a witness must describe the drive after the 000F it follows: an earlier
    // one may predate an enable or an earlier move, and its value says nothing about the base now.
    if (target.referenceUsed && target.retainedReference.observedUs < control.completedUs)
        return moveError(MoveError::REFERENCE,
                         "the witness was observed before the latest acknowledged 000F");
    result.known = target.referenceUsed && target.retainedReference.nativeKnown;
    if (result.known) {
        // R-08. For a relative move this difference is the quantized displacement itself. For an
        // absolute one the endpoint is inside the documented range and the witness inside int64,
        // so only a witness near either end of int64 can make it unrepresentable.
        const int64_t endpoint = target.endpointNative;
        const int64_t witness = target.retainedReference.nativePosition;
        if ((witness > 0 && endpoint < INT64_MIN + witness) ||
            (witness < 0 && endpoint > INT64_MAX + witness))
            return moveError(MoveError::RANGE, "displacement from the witness exceeds int64",
                             Err::ILLEGAL_VALUE);
        result.displacement = endpoint - witness;
        if (!result.displacement)
            return moveError(MoveError::ZERO_DISPLACEMENT,
                             "effective displacement is zero; nothing is written",
                             Err::ILLEGAL_VALUE);
    }
    if (!options.limits)
        return moveError(MoveError::STATE, "checked DI and soft-limit evidence required");
    // A commanded base or an assumed reference cannot establish travel away from a held switch.
    const AxisReference& witness = target.retainedReference;
    const bool directionKnown = result.known && witness.basis == RelativeBasis::ACTUAL &&
                                witness.source == ScaleSource::QUALIFIED;
    const int8_t direction = directionKnown ? (result.displacement < 0 ? -1 : 1) : 0;
    s = checkMotionLimits(*options.limits, state, current, now, options.maximumAgeUs,
                          direction, false, result.inputAdmission);
    if (!s)
        return s;
    if (result.inputAdmission.softLimits == SoftLimitState::BOUND &&
        !sameBoundLimits(axis, *options.limits->bound->axis))
        return moveError(MoveError::REFERENCE, "move axis differs from the qualified soft-limit window");
    result.mask = 0xf;
    if (profile.setup == MoveSetup::REUSE_STORED) {
        s = checkStored(stored, r, now, options.maximumAgeUs, settings, result.mask);
        if (!s)
            return s;
    }
    return Ok();
}

uint8_t nextSetupBit(uint8_t mask, uint8_t after) {
    for (uint8_t bit = uint8_t(after + 1); bit < 4; ++bit)
        if (mask & (1u << bit))
            return bit;
    return 4;
}
bool observationMatches(const MoveContext& c, const ReadContext& read) {
    return read.operation == c.operation && read.kind == ReadKind::STATE &&
           read.source == ReadSource::SDO && sameTarget(read.target, c.reservation.target) &&
           read.blockMask == OBSERVATION_MASK && read.count == MOVE_OBSERVATION_FIELDS &&
           read.deadlineUs == c.deadlineUs && read.startedUs == c.observationStartedUs &&
           read.options.responseTimeoutUs == c.options.service.responseTimeoutUs;
}
bool waitingPhase(MovePhase p) {
    return p == MovePhase::WAITING || p == MovePhase::OBSERVING || p == MovePhase::REARM;
}
bool downloading(const MoveContext& c) {
    return c.phase == MovePhase::PARAMETERS || c.phase == MovePhase::TRIGGER ||
           c.phase == MovePhase::REARM || c.phase == MovePhase::CLEAR_EDGE;
}
Status shape(const MoveContext& c, uint64_t now) {
    const MoveOptions& o = c.options;
    const bool related = c.relation.originalOperationId || c.relation.replacementOperationId;
    const bool replacement = related && c.operation == c.relation.replacementOperationId;
    const bool original = related && c.operation == c.relation.originalOperationId;
    // Both contexts retain the same pair. Only the replacement carries change capability evidence;
    // the original remains an ordinary, locally terminated move that can still be queried.
    if ((related && (!c.relation.originalOperationId ||
                     c.relation.originalOperationId >= c.relation.replacementOperationId ||
                     (!original && !replacement))) ||
        (!related && c.relation.observationSuperseded) ||
        (original &&
         (c.state != ActionState::FAILED || c.interruption != MoveInterruption::REPLACED ||
          c.outcome != ActionOutcome::CANCELLED || !c.relation.observationSuperseded)))
        return moveError(MoveError::STATE, "invalid retained move relation");
    if (!validReservation(c.reservation) || !c.operation || !c.step ||
        c.state == ActionState::EMPTY || c.state > ActionState::FAILED ||
        c.phase > MovePhase::CLEAR_EDGE || c.outcome == ActionOutcome::STOP_SENT_UNCONFIRMED ||
        c.outcome > ActionOutcome::IDS_EXHAUSTED || c.interruption > MoveInterruption::IDS_EXHAUSTED ||
        c.withdrawal > MoveInterruption::IDS_EXHAUSTED || c.evidence.gate != MoveGate::MEASURED ||
        c.setup > ActionExecution::UNKNOWN || c.execution > ActionExecution::UNKNOWN ||
        c.rearm > ActionExecution::UNKNOWN || c.completion > ActionCompletion::OBSERVED ||
        !validResponseTimeout(o.service.responseTimeoutUs) || !o.observationIntervalUs ||
        (c.options.noDeadline ? c.deadlineUs != 0 : c.deadlineUs <= c.startedUs) || c.servicedUs < c.startedUs ||
        now < c.servicedUs || (!replacement && !(c.setupMask & 1u)) || (c.setupMask & ~0xfu) ||
        c.setupCursor > 3 || (c.setupMask && !(c.setupMask & (1u << c.setupCursor))) ||
        (c.setupEvidenceMask & ~c.setupMask) ||
        (c.parameters.target.requested.relative &&
         (c.evidence.relativeBase == RelativeBase::UNMEASURED ||
          c.evidence.relativeBase > RelativeBase::COMMANDED ||
          !c.parameters.target.referenceUsed)) ||
        (c.phase == MovePhase::PARAMETERS && c.triggerPresent) ||
        (waitingPhase(c.phase) && !replacement &&
         (!c.triggerPresent || c.execution != ActionExecution::ACKNOWLEDGED)) ||
        (replacement && (c.relation.replacementOperationId != c.operation ||
                         c.replacementMode > MoveReplacementMode::BUFFERED ||
                         c.replacementEvidence.gate == MoveChangeGate::CLOSED ||
                         c.replacementEvidence.gate > MoveChangeGate::ATTENDED_EXPERIMENT)) ||
        (c.phase == MovePhase::REARM && c.completion != ActionCompletion::OBSERVED))
        return moveError(MoveError::STATE, "invalid move context or time");
    return Ok();
}
Status currentMove(const MoveContext& c, const AxisReservation& live, const ReadTarget& target,
                   uint64_t now) {
    const Status s = shape(c, now);
    if (!s)
        return s;
    if (!sameReservation(c.reservation, live) || !sameTarget(c.reservation.target, target))
        return moveError(MoveError::TARGET, "move reservation or target changed");
    return Ok();
}
CANOPEN::SdoTransfer download(const MoveContext& c) {
    CANOPEN::SdoTransfer t;
    t.channel = c.reservation.target.channel;
    t.operation = t.request = c.operation;
    t.step = c.step;
    t.direction = CANOPEN::SdoDirection::DOWNLOAD;
    t.deadlineUs = c.deadlineUs;
    t.noDeadline = c.options.noDeadline;

    t.responseTimeoutUs = c.options.service.responseTimeoutUs;
    const ObjectDescriptor* object = &OBJECT_6040_00;
    const uint16_t trigger =
        c.relation.originalOperationId && c.replacementMode == MoveReplacementMode::IMMEDIATE
            ? uint16_t(0x003f)
        : c.parameters.target.requested.relative ? RELATIVE_TRIGGER_WORD
                                                 : TRIGGER_WORD;
    uint32_t value = c.phase == MovePhase::TRIGGER ? trigger : REARM_WORD;
    if (c.phase == MovePhase::PARAMETERS) {
        const DriverSettings& s = c.parameters.settings;
        object = SETUP[c.setupCursor];
        value = c.setupCursor == 0   ? uint32_t(c.parameters.targetNative)
                : c.setupCursor == 1 ? s.positionSpeedRpm
                : c.setupCursor == 2 ? s.rampUpTimeMs
                                     : s.rampDownTimeMs;
    }
    t.index = object->index;
    t.subindex = object->subindex;
    t.size = object->widthBytes;
    for (unsigned i = 0; i < t.size; ++i)
        t.data[i] = uint8_t(value >> (8 * i));
    return t;
}
ActionOutcome outcomeOf(MoveInterruption reason) {
    switch (reason) {
    case MoveInterruption::DRIVE_FAULT:
        return ActionOutcome::DRIVE_FAULT;
    case MoveInterruption::INVALIDATED:
        return ActionOutcome::INVALIDATED;
    case MoveInterruption::IDS_EXHAUSTED:
        return ActionOutcome::IDS_EXHAUSTED;
    case MoveInterruption::DEADLINE:
        return ActionOutcome::DEADLINE;
    default:
        return ActionOutcome::CANCELLED; // CANCELLED and STOP: a stop is its own operation.
    }
}
ActionOutcome outcomeOf(CANOPEN::SdoOutcome o) {
    switch (o) {
    case CANOPEN::SdoOutcome::SERVER_ABORT:
        return ActionOutcome::PROTOCOL_REJECTED;
    case CANOPEN::SdoOutcome::TIMEOUT:
        // Every caller settles the overall cutoff first, so this is a queue or response budget.
        return ActionOutcome::SERVICE_TIMEOUT;
    case CANOPEN::SdoOutcome::CANCELLED:
        return ActionOutcome::CANCELLED;
    case CANOPEN::SdoOutcome::REBOOT:
    case CANOPEN::SdoOutcome::BINDING_INVALIDATED:
        return ActionOutcome::INVALIDATED;
    case CANOPEN::SdoOutcome::CLIENT_ABORT:
    case CANOPEN::SdoOutcome::UNSUPPORTED:
        return ActionOutcome::REPLY_ERROR;
    default:
        return ActionOutcome::TRANSPORT_ERROR;
    }
}
ActionOutcome outcomeOf(ReadOutcome o) {
    switch (o) {
    case ReadOutcome::PROTOCOL_REJECTED:
        return ActionOutcome::PROTOCOL_REJECTED;
    case ReadOutcome::REPLY_ERROR:
        return ActionOutcome::REPLY_ERROR;
    case ReadOutcome::CANCELLED:
        return ActionOutcome::CANCELLED;
    case ReadOutcome::DEADLINE:
        return ActionOutcome::DEADLINE;
    case ReadOutcome::SERVICE_TIMEOUT:
        return ActionOutcome::SERVICE_TIMEOUT;
    case ReadOutcome::INVALIDATED:
        return ActionOutcome::INVALIDATED;
    default:
        return ActionOutcome::TRANSPORT_ERROR;
    }
}
// Possible and uncertain effects, recomputed from every retained download terminal so each terminal
// refines its own possible-TX notice. A possibly sent trigger without an observed completion means
// the drive may still be moving, which no later local event can settle.
void settleEffects(MoveContext& c) {
    bool possible = c.transmissionNoted, uncertain = c.transmissionNoted;
    for (unsigned i = 0; i < 4; ++i)
        if (c.setupEvidenceMask & (1u << i)) {
            possible |= c.setupHistory[i].effectPossible;
            uncertain |= c.setupHistory[i].effectUncertain;
        }
    const CANOPEN::SdoCompletion* ends[] = {c.triggerPresent ? &c.trigger : nullptr,
                                            c.rearmPresent ? &c.rearmEvidence : nullptr,
                                            c.clearPresent ? &c.clearEvidence : nullptr};
    for (const CANOPEN::SdoCompletion* e : ends)
        if (e) {
            possible |= e->effectPossible;
            uncertain |= e->effectUncertain;
        }
    const bool triggerPossible =
        c.execution == ActionExecution::UNKNOWN || c.execution == ActionExecution::ACKNOWLEDGED ||
        (c.triggerPresent && c.trigger.transmissionPossible);
    c.effectsPossible = possible;
    c.needsStop = (triggerPossible || c.relation.originalOperationId) &&
                  c.completion != ActionCompletion::OBSERVED;
    c.uncertain = uncertain || c.readUncertain ||
                  c.needsStop;
}
void fail(MoveContext& c, ActionOutcome reason, uint64_t now, const char* message) {
    c.state = ActionState::FAILED;
    c.outcome = reason;
    c.status = reason == ActionOutcome::PROTOCOL_REJECTED
                   ? Status(Err::PROTOCOL_ERROR, 0, message)
                   : moveError(reason == ActionOutcome::DEADLINE ||
                                       reason == ActionOutcome::SERVICE_TIMEOUT
                                   ? MoveError::TIME
                                   : MoveError::STATE,
                               message);
    c.servicedUs = now;
    settleEffects(c);
}
uint64_t observationAfter(const MoveContext& c) {
    uint64_t after = c.triggerPresent ? c.trigger.completedUs : c.startedUs;
    if (c.relation.originalOperationId && !c.triggerPresent) {
        if (c.clearPresent)
            after = c.clearEvidence.completedUs;
        else
            for (unsigned i = 0; i < 4; ++i)
                if ((c.setupEvidenceMask & (1u << i)) && c.setupHistory[i].completedUs > after)
                    after = c.setupHistory[i].completedUs;
    }
    return after;
}
// A finished cycle: freshness after the trigger, then scope, then the frozen evidence's rule.
void finishCycle(MoveContext& c, const ReadContext& read, uint64_t now, bool anotherStep) {
    const ReadTarget& target = c.reservation.target;
    const uint64_t age = c.options.maximumAgeUs;
    const uint64_t after = observationAfter(c);
    const uint8_t fields = c.inputMonitoring ? DECISION_MOTION | DECISION_INPUTS : DECISION_MOTION;
    ReadWindow bounds;
    const Status checked = checkDecisionCycle(read, target, now, age, after, fields, &bounds);
    if (!checked) {
        fail(c, ActionOutcome::OBSERVATION_SCOPE, now, checked.msg);
        return;
    }
    if (read.source == ReadSource::SDO)
        advanceDecisionCaptures(read, fields, after, c.decisionCapturesUs);
    MoveSample s;
    s.source = read.source;
    s.acceptedCorrelation = acceptedCorrelation(read);
    s.present = s.feedback = true;
    s.cycle = ++c.observations; // Distinct identities per cycle bound this below UINT32_MAX.
    s.statusword = uint16_t(raw(read, StateBlock::STATUS, 0));
    s.modeRaw = uint8_t(raw(read, StateBlock::STATUS, 1));
    s.monitor = uint16_t(raw(read, StateBlock::MONITORS, 0));
    if (c.inputMonitoring)
        s.logicalInputs = uint16_t(raw(read, StateBlock::MONITORS, 1));
    s.position = signed32(raw(read, StateBlock::FEEDBACK, 0));
    s.velocity = signed32(raw(read, StateBlock::FEEDBACK, 1));
    s.earliestUs = bounds.earliestUs;
    s.latestUs = bounds.latestUs;
    const bool previouslyRunning = c.latest.present &&
                                   ((c.latest.monitor & MONITOR_RUNNING) || c.latest.velocity);
    c.latest = s;
    if (s.monitor & (MONITOR_POSITIVE_SOFT_LIMIT | MONITOR_NEGATIVE_SOFT_LIMIT)) {
        fail(c, ActionOutcome::SOFT_LIMIT, now, "drive reported a software limit");
        return;
    }
    if (s.modeRaw != 1 || (s.statusword & STATUS_LOW_BITS) != STATUS_LOW_BITS ||
        (s.monitor & SCOPE_MONITOR_BITS) || (s.monitor & uint16_t(~MONITOR_DOCUMENTED_BITS))) {
        fail(c, ActionOutcome::OBSERVATION_SCOPE, now,
             "drive report outside the move's supported observation scope");
        return;
    }
    const bool accepted = reported(c.evidence.acceptance, s);
    const bool complete = reported(c.evidence.completion, s);
    if (c.awaitingClearObservation) {
        if (!accepted) {
            if (!anotherStep) {
                fail(c, ActionOutcome::ITERATION_EXHAUSTED, now,
                     "no identity left for replacement edge");
                return;
            }
            c.cleared = s;
            c.awaitingClearObservation = false;
            c.phase = MovePhase::TRIGGER;
            c.transmissionNoted = false;
            c.eligibleUs = c.stepStartedUs = now;
            return;
        }
    }
    // An experiment observes raw reports only. A bare field write or falling edge has no new
    // trigger to which the original acceptance/completion rule could possibly be attributed.
    const bool observeOnly = c.relation.originalOperationId &&
                             (c.awaitingClearObservation || !c.triggerPresent ||
                              c.replacementEvidence.gate == MoveChangeGate::ATTENDED_EXPERIMENT);
    if (!observeOnly && accepted && !c.acceptance.present)
        c.acceptance = s;
    if (!observeOnly && !complete && !c.absence.present)
        c.absence = s;
    const bool fresh = c.evidence.rule == CompletionRule::AFTER_ABSENCE
                           ? c.absence.present && c.absence.cycle < s.cycle
                           : c.acceptance.cycle < s.cycle;
    const bool arrived = !observeOnly && complete && c.acceptance.present && fresh;
    if (!arrived && c.inputMonitoring && previouslyRunning && !(s.monitor & MONITOR_RUNNING) &&
        !s.velocity && c.triggerPresent && !observeOnly) {
        const auto& masks = c.inputAdmission;
        const bool stop = (s.logicalInputs & masks.stopInputs) != 0;
        const bool limit = (s.logicalInputs & masks.limitInputs) != 0;
        fail(c, stop ? ActionOutcome::STOP_INPUT :
                limit ? ActionOutcome::LIMIT_INPUT : ActionOutcome::STOPPED_SHORT, now,
             "drive reported stationary before qualified move arrival");
        return;
    }
    if (arrived) {
        c.completion = ActionCompletion::OBSERVED;
        c.completed = s;
        if (!anotherStep) {
            fail(c, ActionOutcome::ITERATION_EXHAUSTED, now,
                 "completion observed; no identity is left for the 000F step");
            return;
        }
        c.phase = MovePhase::REARM;
        c.transmissionNoted = false;
        c.eligibleUs = c.stepStartedUs = now;
        return;
    }
    if (!anotherStep) {
        fail(c, ActionOutcome::ITERATION_EXHAUSTED, now, "move service identity exhausted");
        return;
    }
    const uint64_t latest = c.options.noDeadline ? uint64_t(INT64_MAX) : c.deadlineUs;
    c.eligibleUs = c.options.observationIntervalUs >= latest - now ? latest : now + c.options.observationIntervalUs;
    c.stepStartedUs = c.eligibleUs;
    c.phase = MovePhase::WAITING;
}
} // namespace

namespace {
// Both preparations after checkMove passed. Nothing here can fail, and output is disjoint from
// every input.
void publishMove(MoveContext& output, const Checked& result, const AxisReservation& reservation,
                 const CANOPEN::SdoCompletion& control, const MoveEvidence& evidence,
                 const MoveProfile& profile, uint32_t operation, uint64_t nowUs,
                 uint64_t deadlineUs, const MoveOptions& options) {
    new (static_cast<void*>(&output)) MoveContext();
    MoveContext& c = output;
    c.reservation = reservation;
    c.evidence = evidence;
    c.profile = profile;
    c.options = options;
    c.options.service.noDeadline = options.noDeadline;
    c.options.limits = nullptr;
    c.inputMonitoring = options.limits != nullptr;
    c.inputAdmission = result.inputAdmission;
    c.parameters = result.parameters;
    c.speed = result.speed;
    c.displacement = result.known ? MoveDisplacement::KNOWN : MoveDisplacement::UNKNOWN;
    c.displacementNative = result.displacement;
    c.state = ActionState::ACTIVE;
    c.retryClass = RetryClass::MOTION_LIKE;
    c.phase = MovePhase::PARAMETERS;
    c.operation = operation;
    c.pulseAdmissionUs = nowUs;
    c.startedUs = c.servicedUs = c.eligibleUs = c.stepStartedUs = nowUs;
    c.deadlineUs = deadlineUs;
    c.setupMask = result.mask;
    c.control = control;
    c.admission = result.admission;
    c.identity = result.identity;
}
} // namespace

Status estimateMoveDeadline(const PreparedTarget& position, const PreparedVelocityTarget& speed,
                            const AxisConfig& axis, const AxisReference* actual, const MoveProfile& profile,
                            uint32_t factorPercent, uint64_t marginUs, uint64_t nowUs,
                            uint64_t& deadlineUs) noexcept {
    const UnitScale& scale = axis.units.commandStepsPerMotorTurn;
    if (!sameBinding(position.binding, axis.binding) || !sameBinding(speed.binding, axis.binding) ||
        position.representation != NativeRepresentation::INTEGER || !validateAxisConfig(axis))
        return moveError(MoveError::TARGET, "estimate needs current prepared coordinates; give deadline MS|none");
    if (scale.source == ScaleSource::UNKNOWN || !scale.numerator || !scale.denominator)
        return moveError(MoveError::TIME, "estimate needs command steps per motor turn; give deadline MS|none");
    if (speed.rateBasis != NativeRateBasis::MOTOR_TURNS || speed.rateTime != TimeUnit::MINUTE ||
        speed.representation != NativeRepresentation::INTEGER || speed.effectiveNative <= 0 ||
        speed.effectiveNative > MAXIMUM_POSITION_SPEED_RPM)
        return moveError(MoveError::TIME, "estimate needs positive native profile rpm; give deadline MS|none");
    if (!profile.rampUpTimeMs || profile.rampUpTimeMs > MAXIMUM_RAMP_TIME_MS ||
        !profile.rampDownTimeMs || profile.rampDownTimeMs > MAXIMUM_RAMP_TIME_MS)
        return moveError(MoveError::TIME, "estimate needs both ramp times; give deadline MS|none");
    uint64_t distance = MotorControlCAN::Detail::magnitude(position.effectiveNative);
    if (!position.requested.relative) {
        if (!actual || !actual->nativeKnown || actual->basis != RelativeBasis::ACTUAL ||
            !sameBinding(actual->binding, axis.binding) || actual->referenceGeneration != axis.referenceGeneration ||
            (actual->source != ScaleSource::READBACK && actual->source != ScaleSource::QUALIFIED) ||
            actual->observedUs > nowUs ||
            (actual->maximumAgeUs && nowUs - actual->observedUs > actual->maximumAgeUs))
            return moveError(MoveError::REFERENCE, "estimate needs current same-basis 6064; give deadline MS|none");
        // Unsigned subtraction represents even INT64_MAX minus INT64_MIN exactly.
        const int64_t a = position.effectiveNative, b = actual->nativePosition;
        distance = a >= b ? uint64_t(a) - uint64_t(b) : uint64_t(b) - uint64_t(a);
    }
    const Status range = moveError(MoveError::TIME, "deadline estimate out of range; give deadline MS|none",
                                   Err::ILLEGAL_VALUE);
    if (!factorPercent || nowUs > uint64_t(INT64_MAX) || marginUs > uint64_t(INT64_MAX) - nowUs)
        return range;
    // Keep the full rational duration until the final rounding:
    // factor * (distance * 60000000 * scale.denominator + rampUs * rate) / (100 * rate).
    const uint64_t rate = uint64_t(scale.numerator) * uint64_t(speed.effectiveNative);
    const uint64_t rampUs = uint64_t(profile.rampUpTimeMs + profile.rampDownTimeMs) * 1000;
    uint64_t travelHigh, travelLow, rampHigh, rampLow;
    MotorControlCAN::Detail::multiplyWide(distance, UINT64_C(60000000) * scale.denominator, travelHigh, travelLow);
    MotorControlCAN::Detail::multiplyWide(rampUs, rate, rampHigh, rampLow);
    const uint64_t totalLow = travelLow + rampLow;
    // Travel has at most 122 bits and the ramps at most 66, so their sum fits two words.
    const uint64_t totalHigh = travelHigh + rampHigh + (totalLow < travelLow);
    uint64_t scaledHigh, scaledLow;
    MotorControlCAN::Detail::multiplyWide(totalLow, factorPercent, scaledHigh, scaledLow);
    if (totalHigh > (UINT64_MAX - scaledHigh) / factorPercent)
        return range;
    scaledHigh += totalHigh * factorPercent;
    const uint64_t divisor = 100 * rate;
    if (scaledHigh >= divisor)
        return range;
    uint64_t remainder;
    const uint64_t duration = divideDuration(scaledHigh, scaledLow, divisor, remainder);
    const uint64_t available = uint64_t(INT64_MAX) - nowUs - marginUs;
    if (duration > available || (duration == available && remainder))
        return range;
    deadlineUs = nowUs + marginUs + duration + (remainder != 0);
    return Ok();
}

Status validateMoveAbsolute(const MoveContext& output, const AxisReservation& reservation,
                            const ReadTarget& current, const ReadContext& state,
                            const CANOPEN::SdoCompletion& control,
                            const IdentityObservation& identity, const MoveEvidence& evidence,
                            const MoveRequest& request, const MoveProfile& profile,
                            const DriverContext* stored, const AxisConfig& axis,
                            const AxisReference* reference, uint32_t operation, uint64_t nowUs,
                            uint64_t deadlineUs, const MoveOptions& options) noexcept {
    Checked result;
    return checkMove(output, reservation, current, state, control, identity, evidence, request,
                     profile, stored, axis, reference, MoveForm::ABSOLUTE, operation, nowUs,
                     deadlineUs, options, result);
}

Status prepareMoveAbsolute(MoveContext& output, const AxisReservation& reservation,
                           const ReadTarget& current, const ReadContext& state,
                           const CANOPEN::SdoCompletion& control, const IdentityObservation& identity,
                           const MoveEvidence& evidence, const MoveRequest& request,
                           const MoveProfile& profile, const DriverContext* stored,
                           const AxisConfig& axis, const AxisReference* reference,
                           uint32_t operation, uint64_t nowUs, uint64_t deadlineUs,
                           const MoveOptions& options) noexcept {
    Checked result;
    const Status s = checkMove(output, reservation, current, state, control, identity, evidence,
                               request, profile, stored, axis, reference, MoveForm::ABSOLUTE,
                               operation, nowUs, deadlineUs, options, result);
    if (s)
        publishMove(output, result, reservation, control, evidence, profile, operation, nowUs,
                    deadlineUs, options);
    return s;
}

Status validateMoveRelative(const MoveContext& output, const AxisReservation& reservation,
                            const ReadTarget& current, const ReadContext& state,
                            const CANOPEN::SdoCompletion& control,
                            const IdentityObservation& identity, const MoveEvidence& evidence,
                            const MoveRequest& request, const MoveProfile& profile,
                            const DriverContext* stored, const AxisConfig& axis,
                            const AxisReference& reference, uint32_t operation, uint64_t nowUs,
                            uint64_t deadlineUs, const MoveOptions& options) noexcept {
    Checked result;
    return checkMove(output, reservation, current, state, control, identity, evidence, request,
                     profile, stored, axis, &reference, MoveForm::RELATIVE, operation, nowUs,
                     deadlineUs, options, result);
}

Status prepareMoveRelative(MoveContext& output, const AxisReservation& reservation,
                           const ReadTarget& current, const ReadContext& state,
                           const CANOPEN::SdoCompletion& control, const IdentityObservation& identity,
                           const MoveEvidence& evidence, const MoveRequest& request,
                           const MoveProfile& profile, const DriverContext* stored,
                           const AxisConfig& axis, const AxisReference& reference,
                           uint32_t operation, uint64_t nowUs, uint64_t deadlineUs,
                           const MoveOptions& options) noexcept {
    Checked result;
    const Status s = checkMove(output, reservation, current, state, control, identity, evidence,
                               request, profile, stored, axis, &reference, MoveForm::RELATIVE,
                               operation, nowUs, deadlineUs, options, result);
    if (s)
        publishMove(output, result, reservation, control, evidence, profile, operation, nowUs,
                    deadlineUs, options);
    return s;
}

Status validateMoveAngle(const MoveContext& output, const AxisReservation& reservation,
                         const ReadTarget& current, const ReadContext& state,
                         const CANOPEN::SdoCompletion& control, const IdentityObservation& identity,
                         const MoveEvidence& evidence, const MoveRequest& request,
                         const MoveProfile& profile, const DriverContext* stored,
                         const AxisConfig& axis, const AxisReference& reference, uint32_t operation,
                         uint64_t nowUs, uint64_t deadlineUs, const MoveOptions& options) noexcept {
    Checked result;
    return checkMove(output, reservation, current, state, control, identity, evidence, request,
                     profile, stored, axis, &reference, MoveForm::ANGLE, operation, nowUs,
                     deadlineUs, options, result);
}

Status prepareMoveAngle(MoveContext& output, const AxisReservation& reservation,
                        const ReadTarget& current, const ReadContext& state,
                        const CANOPEN::SdoCompletion& control, const IdentityObservation& identity,
                        const MoveEvidence& evidence, const MoveRequest& request,
                        const MoveProfile& profile, const DriverContext* stored,
                        const AxisConfig& axis, const AxisReference& reference, uint32_t operation,
                        uint64_t nowUs, uint64_t deadlineUs, const MoveOptions& options) noexcept {
    Checked result;
    const Status s = checkMove(output, reservation, current, state, control, identity, evidence,
                               request, profile, stored, axis, &reference, MoveForm::ANGLE,
                               operation, nowUs, deadlineUs, options, result);
    if (s)
        publishMove(output, result, reservation, control, evidence, profile, operation, nowUs,
                    deadlineUs, options);
    return s;
}

void resetMove(MoveContext& c) noexcept {
    new (static_cast<void*>(&c)) MoveContext();
}

namespace {
uint32_t parameterValue(const MoveContext& c, unsigned field) {
    return field == 0   ? uint32_t(c.parameters.targetNative)
           : field == 1 ? c.parameters.settings.positionSpeedRpm
           : field == 2 ? c.parameters.settings.rampUpTimeMs
                        : c.parameters.settings.rampDownTimeMs;
}
uint32_t transferValue(const CANOPEN::SdoTransfer& t) {
    uint32_t value = 0;
    for (unsigned i = 0; i < t.size && i < 4; ++i)
        value |= uint32_t(t.data[i]) << (8u * i);
    return value;
}
bool experimentRate(const PreparedVelocityTarget& rate) {
    const int64_t limit = MOVE_CHANGE_EXPERIMENT_MAXIMUM_RPM;
    if (rate.effectiveNative > limit)
        return false;
    if (!rate.exactArithmetic)
        return rate.absoluteErrorBound <= double(limit - rate.effectiveNative);
    const NativeQuantity& requested = rate.requestedNative;
    return requested.integral < limit ||
           (requested.integral == limit && (!requested.numerator || requested.negative));
}
Status storedPosition(const MoveContext& c, uint64_t now, StoredPositionQualification& result) {
    const Status valid = shape(c, now);
    if (!valid)
        return valid;
    if (c.state != ActionState::ACTIVE || c.relation.originalOperationId ||
        c.withdrawal != MoveInterruption::NONE || c.transmissionNoted ||
        (c.phase != MovePhase::WAITING && c.phase != MovePhase::OBSERVING) ||
        c.parameters.target.requested.relative || c.parameters.target.requested.wrapped ||
        c.completion != ActionCompletion::NOT_OBSERVED || c.readUncertain || c.setupMask != 15 ||
        c.setupEvidenceMask != 15 || c.setup != ActionExecution::ACKNOWLEDGED ||
        !c.triggerPresent || c.execution != ActionExecution::ACKNOWLEDGED ||
        c.trigger.effectUncertain || !CANOPEN::checkDownloadTerminal(c.trigger, true) ||
        c.trigger.outcome != CANOPEN::SdoOutcome::SUCCESS ||
        !acknowledgedControlWrite(c.trigger, c.reservation, now) ||
        controlWord(c.trigger.transfer) != TRIGGER_WORD || c.rearmPresent || (!c.options.noDeadline && now >= c.deadlineUs))
        return moveError(MoveError::STATE,
                         "replacement needs an active confirmed absolute original");
    StoredPositionQualification candidate;
    candidate.reservation = c.reservation;
    candidate.originalOperationId = c.operation;
    candidate.triggerCompletedUs = c.trigger.completedUs;
    for (unsigned i = 0; i < 4; ++i) {
        const CANOPEN::SdoCompletion& terminal = c.setupHistory[i];
        const CANOPEN::SdoTransfer& t = terminal.transfer;
        if (!CANOPEN::checkDownloadTerminal(terminal, true) ||
            terminal.outcome != CANOPEN::SdoOutcome::SUCCESS || terminal.effectUncertain ||
            terminal.nodeGeneration != c.reservation.target.nodeGeneration ||
            t.operation != c.operation || t.index != SETUP[i]->index || t.subindex || t.size != 4 ||
            !sameBinding(t.channel.binding, c.reservation.target.channel.binding) ||
            t.channel.clientToServerId != c.reservation.target.channel.clientToServerId ||
            t.channel.serverToClientId != c.reservation.target.channel.serverToClientId ||
            transferValue(t) != parameterValue(c, i) || terminal.completedUs > c.trigger.admittedUs)
            return moveError(MoveError::CORRELATION,
                             "original parameter history is not independently confirmed");
        candidate.values[i] = parameterValue(c, i);
        candidate.steps[i] = t.step;
        candidate.completedUs[i] = terminal.completedUs;
    }
    candidate.acknowledgedMask = 15;
    result = candidate;
    return Ok();
}
Status replacementDirection(const MoveContext& c, const AxisConfig& axis, uint64_t now) {
    if (!c.targetChanged)
        return Ok();
    const MoveFeedbackRelation& f = c.feedbackRelation;
    if (!f.record || !f.sameIncrement || !sameBinding(f.binding, axis.binding) ||
        f.nodeGeneration != c.reservation.target.nodeGeneration ||
        f.referenceGeneration != axis.referenceGeneration ||
        !c.latest.present || !c.latest.feedback || c.latest.earliestUs > now ||
        ageGuardExceeded(c.latest.earliestUs, now, c.options.maximumAgeUs))
        return moveError(MoveError::REFERENCE,
                         "retarget needs a current measured feedback coordinate relation");
    const int64_t rawPosition = c.latest.position;
    if ((rawPosition > 0 && f.commandMinusFeedback > INT64_MAX - rawPosition) ||
        (rawPosition < 0 && f.commandMinusFeedback < INT64_MIN - rawPosition))
        return moveError(MoveError::REFERENCE, "feedback coordinate relation overflows");
    const int64_t position = rawPosition + f.commandMinusFeedback;
    const int64_t oldTarget = c.originalTargetNative, target = c.parameters.targetNative;
    if (!((oldTarget > position && target > oldTarget) ||
          (oldTarget < position && target < oldTarget)))
        return moveError(
            MoveError::CAPABILITY,
            "retarget must extend the original endpoint ahead of the reported position",
            Err::UNSUPPORTED);
    return Ok();
}
Status checkReplacement(const MoveContext& output, const MoveContext& original,
                        const StoredPositionQualification& stored, const AxisReservation& live,
                        const ReadTarget& current, const MoveReplacementEvidence& e,
                        const MoveReplacementRequest& request, const AxisConfig& axis,
                        const MoveFeedbackRelation* feedback, uint32_t operation, uint64_t now,
                        Checked& checked) {
    const void* inputs[] = {&original, &stored, &live, &current, &e, &request, &axis};
    const size_t sizes[] = {sizeof original, sizeof stored,  sizeof live, sizeof current,
                            sizeof e,        sizeof request, sizeof axis};
    for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; ++i)
        if (overlaps(&output, sizeof output, inputs[i], sizes[i]))
            return moveError(MoveError::OVERLAP, "replacement destination overlaps input");
    if (feedback && overlaps(&output, sizeof output, feedback, sizeof *feedback))
        return moveError(MoveError::OVERLAP, "replacement feedback overlaps output");
    // A change on the measured drive takes the whole ramp time, so an acceleration-form 6083 would
    // give another acceleration (prompt 60 stage (c)); the change itself takes milliseconds only.
    if (original.profile.rampSource.acceleration)
        return moveError(MoveError::RAMP_CHANGE,
                         "the move's 6083 came from an acceleration: a replacement would change it");
    if (request.profile.rampSource.acceleration)
        return moveError(MoveError::RAMP_SOURCE,
                         "a replacement takes native ramp milliseconds, not an acceleration");
    if (e.gate == MoveChangeGate::CLOSED)
        return moveError(MoveError::CAPABILITY, "in-motion replacement capability is closed",
                         Err::UNSUPPORTED);
    if (e.gate > MoveChangeGate::ATTENDED_EXPERIMENT || !e.record ||
        request.mode > MoveReplacementMode::BUFFERED || (request.fields & ~15u) ||
        (request.mode == MoveReplacementMode::FALLING_EDGE ? request.fields != 0
                                                           : request.fields == 0) ||
        request.profile.setup != MoveSetup::WRITE_ALL || request.profile.immediateUpdate ||
        request.request.position.relative || request.request.position.wrapped ||
        operation <= original.operation)
        return moveError(MoveError::ARGUMENT,
                         "invalid explicit replacement intent, fields or identity");
    StoredPositionQualification actual;
    Status s = storedPosition(original, now, actual);
    if (!s)
        return s;
    if (!sameReservation(live, original.reservation) || !sameTarget(current, live.target) ||
        !sameBinding(axis.binding, live.target.channel.binding) ||
        axis.referenceGeneration != original.parameters.axis.referenceGeneration ||
        (original.inputAdmission.softLimits == SoftLimitState::BOUND &&
         !sameBoundLimits(axis, original.parameters.axis)) ||
        !sameReservation(stored.reservation, actual.reservation) ||
        stored.originalOperationId != actual.originalOperationId || stored.acknowledgedMask != 15 ||
        stored.triggerCompletedUs != actual.triggerCompletedUs)
        return moveError(MoveError::TARGET, "replacement stored witness or reservation differs");
    for (unsigned i = 0; i < 4; ++i)
        if (stored.values[i] != actual.values[i] || stored.steps[i] != actual.steps[i] ||
            stored.completedUs[i] != actual.completedUs[i])
            return moveError(MoveError::CORRELATION,
                             "replacement field witness differs from original terminal");
    if (e.model != original.evidence.model)
        return moveError(MoveError::CAPABILITY, "replacement record is for another model",
                         Err::UNSUPPORTED);
    // The original's identity read is the drive of this boot: the replacement record must name its
    // product, and a record of another firmware only flags the replacement.
    if (original.identity.outcome == IdentityOutcome::NONE)
        return moveError(MoveError::CAPABILITY, "the original move holds no identity comparison",
                         Err::UNSUPPORTED);
    checked.identity =
        compareIdentity(identityValues(e.firmware), IdentityBasis::MEASURED, original.identity.observed);
    // The replacement continues the original's motion: a firmware the original's record was not made on
    // stays flagged, whatever the replacement record names (fix round c).
    checked.identity.firmwareUnqualified =
        checked.identity.firmwareUnqualified || original.identity.firmwareUnqualified;
    if (!checked.identity.expectedMatch)
        return moveError(MoveError::CAPABILITY,
                         "replacement record names other product fields (1000, 1018:01, 1018:02, 2000)",
                         Err::UNSUPPORTED);
    if (ageGuardExceeded(original.latest.earliestUs, now, original.options.maximumAgeUs))
        return moveError(MoveError::STATE, "move maximumAgeUs exceeded by the replacement observation");
    if (!original.latest.present || !original.latest.feedback || !original.acceptance.present ||
        original.latest.earliestUs < original.trigger.completedUs ||
        original.latest.latestUs > now ||
        !(original.latest.monitor & MONITOR_RUNNING) || !original.latest.velocity ||
        original.latest.modeRaw != 1 ||
        (original.latest.statusword & STATUS_LOW_BITS) != STATUS_LOW_BITS ||
        (original.latest.monitor & SCOPE_MONITOR_BITS) ||
        (original.latest.monitor & uint16_t(~MONITOR_DOCUMENTED_BITS)))
        return moveError(MoveError::STATE,
                         "replacement needs a fresh complete running original cycle");
    if (original.latest.logicalInputs & original.inputAdmission.guardedInputs)
        return moveError(MoveError::STATE, "assigned protective input is active during the move");
    if (!original.options.noDeadline && original.deadlineUs - now <= serviceBudget(original.options, MOVE_SERVICE_STEPS + 8))
        return moveError(MoveError::TIME, "replacement services do not fit the original deadline");
    const bool measured = e.gate == MoveChangeGate::MEASURED;
    if (measured) {
        if ((e.parameterMask & request.fields) != request.fields || (e.parameterMask & ~15u) ||
            !e.fallingEdgeQualified || !e.completionQualified || !e.stopQualified ||
            (request.mode != MoveReplacementMode::IMMEDIATE &&
             request.mode != MoveReplacementMode::BUFFERED) ||
            (request.mode == MoveReplacementMode::IMMEDIATE ? !e.immediateQualified
                                                            : !e.bufferedQualified))
            return moveError(MoveError::CAPABILITY,
                             "replacement field, edge, completion or stop gate is closed",
                             Err::UNSUPPORTED);
    } else if (e.parameterMask || e.fallingEdgeQualified || e.immediateQualified ||
               e.bufferedQualified || e.completionQualified || e.stopQualified) {
        return moveError(MoveError::ARGUMENT,
                         "an experiment cannot declare measured qualification");
    }
    if (!request.profile.rampUpTimeMs || request.profile.rampUpTimeMs > MAXIMUM_RAMP_TIME_MS ||
        !request.profile.rampDownTimeMs || request.profile.rampDownTimeMs > MAXIMUM_RAMP_TIME_MS)
        return moveError(MoveError::RANGE, "replacement ramps must be 1..2000 ms",
                         Err::ILLEGAL_VALUE);
    s = prepareVelocityTarget(request.request.speed, axis, checked.speed);
    if (!s)
        return based(s, MoveError::RATE_ERROR_BASE);
    s = checkSpeed(checked.speed);
    if (!s)
        return s;
    if (!samePulseSubdivision(original.reservation, live))
        return moveError(MoveError::TARGET, "the move's 2201 acquisition is no longer current");
    s = checkPulseRate(live, checked.speed.effectiveNative, original.pulseAdmissionUs, original.options.maximumAgeUs);
    if (!s)
        return s;
    DriverSettings settings;
    settings.positionSpeedRpm = uint32_t(checked.speed.effectiveNative);
    settings.rampUpTimeMs = request.profile.rampUpTimeMs;
    settings.rampDownTimeMs = request.profile.rampDownTimeMs;
    s = preparePositionParameters(checked.parameters, live.model, request.request.position, axis,
                                  nullptr, settings, now);
    if (!s)
        return based(s, MoveError::PARAMETER_ERROR_BASE);
    const uint32_t values[] = {uint32_t(checked.parameters.targetNative), settings.positionSpeedRpm,
                               settings.rampUpTimeMs, settings.rampDownTimeMs};
    for (unsigned i = 0; i < 4; ++i)
        if (!(request.fields & (1u << i)) && values[i] != stored.values[i])
            return moveError(MoveError::ARGUMENT,
                             "an unselected replacement field differs from the original");
    const int64_t extension =
        int64_t(checked.parameters.targetNative) - original.parameters.targetNative;
    if (extension) {
        if (!feedback || !feedback->record || !feedback->sameIncrement ||
            !sameBinding(feedback->binding, axis.binding) ||
            feedback->nodeGeneration != current.nodeGeneration ||
            feedback->referenceGeneration != axis.referenceGeneration)
            return moveError(MoveError::REFERENCE,
                             "changed target needs independently measured feedback mapping");
        const int64_t rawPosition = original.latest.position;
        if ((rawPosition > 0 && feedback->commandMinusFeedback > INT64_MAX - rawPosition) ||
            (rawPosition < 0 && feedback->commandMinusFeedback < INT64_MIN - rawPosition))
            return moveError(MoveError::REFERENCE, "feedback coordinate relation overflows");
        const int64_t position = rawPosition + feedback->commandMinusFeedback;
        if (!((extension > 0 && original.parameters.targetNative > position) ||
              (extension < 0 && original.parameters.targetNative < position)))
            return moveError(MoveError::CAPABILITY,
                             "only an outward same-direction absolute replacement is admitted",
                             Err::UNSUPPORTED);
    }
    if (!measured &&
        (!experimentRate(checked.speed) || !experimentRate(original.speed) ||
         extension > MOVE_CHANGE_EXPERIMENT_MAXIMUM_EXTENSION ||
         extension < -int64_t(MOVE_CHANGE_EXPERIMENT_MAXIMUM_EXTENSION) ||
         (original.options.noDeadline || original.deadlineUs - original.startedUs > MOVE_CHANGE_EXPERIMENT_MAXIMUM_DURATION_US)))
        return moveError(MoveError::RANGE, "replacement exceeds the attended experiment bounds",
                         Err::ILLEGAL_VALUE);
    checked.mask = request.fields;
    checked.admission = original.latest;
    checked.inputAdmission = original.inputAdmission;
    return Ok();
}
} // namespace

Status prepareStoredPositionQualification(StoredPositionQualification& output,
                                          const MoveContext& original, uint64_t now) noexcept {
    if (overlaps(&output, sizeof output, &original, sizeof original))
        return moveError(MoveError::OVERLAP, "stored position qualification overlaps original");
    return storedPosition(original, now, output);
}
Status validateMoveReplacement(const MoveContext& output, const MoveContext& original,
                               const StoredPositionQualification& stored,
                               const AxisReservation& live, const ReadTarget& current,
                               const MoveReplacementEvidence& evidence,
                               const MoveReplacementRequest& request, const AxisConfig& axis,
                               const MoveFeedbackRelation* feedback, uint32_t operation,
                               uint64_t now) noexcept {
    Checked checked;
    return checkReplacement(output, original, stored, live, current, evidence, request, axis,
                            feedback, operation, now, checked);
}
Status prepareMoveReplacement(MoveContext& output, const MoveContext& original,
                              const StoredPositionQualification& stored,
                              const AxisReservation& live, const ReadTarget& current,
                              const MoveReplacementEvidence& evidence,
                              const MoveReplacementRequest& request, const AxisConfig& axis,
                              const MoveFeedbackRelation* feedback, uint32_t operation,
                              uint64_t now) noexcept {
    Checked checked;
    const Status s = checkReplacement(output, original, stored, live, current, evidence, request,
                                      axis, feedback, operation, now, checked);
    if (!s)
        return s;
    publishMove(output, checked, live, original.trigger, original.evidence, request.profile,
                operation, now, original.deadlineUs, original.options);
    output.inputMonitoring = original.inputMonitoring;
    output.pulseAdmissionUs = original.pulseAdmissionUs;
    output.relation.originalOperationId = original.operation;
    output.relation.replacementOperationId = operation;
    output.replacementEvidence = evidence;
    output.replacementMode = request.mode;
    output.originalTargetNative = original.parameters.targetNative;
    output.targetChanged = output.parameters.targetNative != original.parameters.targetNative;
    if (output.targetChanged)
        output.feedbackRelation = *feedback;
    output.latest = original.latest;
    output.uncertain = true; // The original may still be moving, including before our first TX.
    output.setupCursor = 0;
    while (request.fields && !(request.fields & (1u << output.setupCursor)))
        ++output.setupCursor; // At most three increments: preparation checked the four-bit mask.
    output.phase = request.mode == MoveReplacementMode::FALLING_EDGE ? MovePhase::CLEAR_EDGE
                                                                     : MovePhase::PARAMETERS;
    return Ok();
}

// The current work of an active move. A withdrawn one, or a download already noted, still has work
// in flight: nextMove yields nothing new for it, while advanceMove needs the identity to correlate
// its terminal.
static Status yieldMove(const MoveContext& c, const ReadContext& observation,
                        const AxisReservation& live, const ReadTarget& target, uint64_t now,
                        PreparedMove& output, bool correlating) noexcept {
    if (overlaps(&output, sizeof output, &c, sizeof c) ||
        overlaps(&output, sizeof output, &observation, sizeof observation) ||
        overlaps(&output, sizeof output, &live, sizeof live) ||
        overlaps(&output, sizeof output, &target, sizeof target))
        return moveError(MoveError::OVERLAP, "move work overlaps input");
    const Status s = currentMove(c, live, target, now);
    if (!s)
        return s;
    if (c.state == ActionState::ACTIVE && (!c.options.noDeadline && now >= c.deadlineUs))
        return moveError(MoveError::TIME, "move overall deadline");
    PreparedMove next;
    next.eligibleUs = c.eligibleUs;
    // No new observation cycle or read once its budget no longer fits: the move then ends at its
    // deadline with nothing in flight. Downloads keep their own cutoff, and correlation rebuilds work
    // already handed out, so neither is affected.
    const bool late = !correlating && !downloading(c) &&
                      !exchangeFits(c.deadlineUs, now, c.options.service.responseTimeoutUs);
    if (c.state != ActionState::ACTIVE || now < c.eligibleUs || late ||
        (!correlating && (c.withdrawal != MoveInterruption::NONE ||
                          (downloading(c) && c.transmissionNoted)))) {
        output = next;
        return Ok();
    }
    if (downloading(c)) {
        next.ready = true;
        next.transfer = download(c);
    } else if (c.phase == MovePhase::WAITING) {
        next.observe = true;
    } else {
        if (!observationMatches(c, observation))
            return moveError(MoveError::CORRELATION, "observation read is not this move's cycle");
        PreparedRead read;
        const Status readStatus = nextRead(observation, now, read);
        if (!readStatus)
            return readStatus;
        if (!read.ready)
            return moveError(MoveError::STATE, "move observation has no pending field");
        next.ready = true;
        next.transfer = read.transfer;
        next.transfer.step = c.step;
    }
    output = next;
    return Ok();
}

Status nextMove(const MoveContext& c, const ReadContext& observation, const AxisReservation& live,
                const ReadTarget& current, uint64_t now, PreparedMove& output) noexcept {
    return yieldMove(c, observation, live, current, now, output, false);
}

Status advanceMove(MoveContext& c, const ReadContext& read, const AxisReservation& live,
                   const ReadTarget& current, uint64_t now) noexcept {
    const Status state = currentMove(c, live, current, now);
    if (!state)
        return state;
    if (overlaps(&c, sizeof c, &read, sizeof read) || overlaps(&c, sizeof c, &live, sizeof live) ||
        overlaps(&c, sizeof c, &current, sizeof current))
        return moveError(MoveError::OVERLAP, "observation overlaps operation");
    if (c.state != ActionState::ACTIVE || c.phase != MovePhase::WAITING ||
        c.withdrawal != MoveInterruption::NONE || now < c.eligibleUs || (!c.options.noDeadline && now >= c.deadlineUs) ||
        read.source != ReadSource::TPDO_DECISION || read.operation != c.operation)
        return moveError(MoveError::STATE, "no eligible TPDO observation");
    const uint8_t fields = c.inputMonitoring ? DECISION_MOTION | DECISION_INPUTS : DECISION_MOTION;
    const uint64_t after = observationAfter(c);
    const Status checked = checkDecisionCycle(read, current, now, c.options.maximumAgeUs, after, fields);
    if (!checked)
        return checked;
    if (!advanceDecisionCaptures(read, fields, after, c.decisionCapturesUs))
        return moveError(MoveError::CORRELATION, "TPDO components must all advance");
    const bool anotherStep = c.step < UINT32_MAX;
    if (anotherStep)
        ++c.step;
    c.observationStartedUs = read.startedUs;
    c.stepStartedUs = c.servicedUs = now;
    finishCycle(c, read, now, anotherStep);
    return Ok();
}
Status beginMoveObservation(MoveContext& c, ReadContext& observation, const AxisReservation& live,
                            const ReadTarget& current, uint64_t now) noexcept {
    if (overlaps(&observation, sizeof observation, &c, sizeof c) ||
        overlaps(&observation, sizeof observation, &live, sizeof live) ||
        overlaps(&observation, sizeof observation, &current, sizeof current) ||
        overlaps(&c, sizeof c, &live, sizeof live) || overlaps(&c, sizeof c, &current, sizeof current))
        return moveError(MoveError::OVERLAP, "move observation overlaps input");
    Status s = currentMove(c, live, current, now);
    if (!s)
        return s;
    if (c.state != ActionState::ACTIVE || c.phase != MovePhase::WAITING ||
        c.withdrawal != MoveInterruption::NONE || now < c.eligibleUs)
        return moveError(MoveError::STATE, "no due move observation");
    if (!c.options.noDeadline && now >= c.deadlineUs)
        return moveError(MoveError::TIME, "move overall deadline");
    // Atomic on the read, and the only refusal left.
    s = prepareState(observation, c.reservation.target, c.operation, now, c.deadlineUs,
                     c.options.service, OBSERVATION_MASK);
    if (!s)
        return s;
    c.phase = MovePhase::OBSERVING;
    c.observationStartedUs = c.stepStartedUs = c.servicedUs = now;
    return Ok();
}

namespace {
// The recheck itself, for a context already known to be an active parameter or trigger download.
// What preparation checked must still hold at the move's actual admission, not only when the move
// was prepared, and again when the frame is handed over.
Status recheckAdmission(const MoveContext& c, const AxisConfig& axis,
                        const AxisReference* reference, uint64_t now) {
    const uint64_t pulseAt = c.setupEvidenceMask || c.relation.originalOperationId ? c.pulseAdmissionUs : now;
    const Status pulse = checkPulseRate(c.reservation, c.speed.effectiveNative, pulseAt, c.options.maximumAgeUs);
    if (!pulse)
        return pulse;
    Status s = validatePreparedTarget(c.parameters.target, axis, reference, now);
    if (!s) {
        s.detail += int32_t(PositionParameterError::AXIS_ERROR_BASE) +
                    int32_t(MoveError::PARAMETER_ERROR_BASE);
        return s;
    }
    // Even an absolute target without a position witness depends on the qualified home.
    if (c.inputAdmission.softLimits == SoftLimitState::BOUND &&
        !sameBoundLimits(axis, c.parameters.axis))
        return moveError(MoveError::REFERENCE, "qualified soft-limit window changed before handoff");
    // validatePreparedTarget has refused a used witness that is missing.
    if (c.parameters.target.referenceUsed && (!reference->idle || !reference->stationary))
        return moveError(MoveError::REFERENCE,
                         "the move's witness is no longer idle and stationary");
    const MoveSample& admission = c.relation.originalOperationId ? c.latest : c.admission;
    if (admission.earliestUs > now || (!c.relation.originalOperationId && c.inputAdmission.earliestUs > now))
        return moveError(MoveError::STATE, "move evidence is after the processing time");
    if (ageGuardExceeded(admission.earliestUs, now, c.options.maximumAgeUs))
        return moveError(MoveError::STATE, "move maximumAgeUs exceeded by the admission report");
    if (!c.relation.originalOperationId &&
        ageGuardExceeded(c.inputAdmission.earliestUs, now, c.options.maximumAgeUs))
        return moveError(MoveError::STATE, "move maximumAgeUs exceeded by motion limit evidence");
    if (c.relation.originalOperationId) {
        if (admission.logicalInputs & c.inputAdmission.guardedInputs)
            return moveError(MoveError::STATE, "assigned protective input is active before retrigger");
        if (!c.options.noDeadline && !exchangeFits(c.deadlineUs, now, c.options.service.responseTimeoutUs))
            return moveError(MoveError::TIME,
                             "replacement write no longer fits before original deadline");
        return replacementDirection(c, axis, now);
    }
    return Ok();
}
} // namespace

Status validateMoveAdmission(const MoveContext& c, const AxisConfig& axis,
                             const AxisReference* reference, uint64_t now) noexcept {
    if (overlaps(&c, sizeof c, &axis, sizeof axis) ||
        (reference && overlaps(&c, sizeof c, reference, sizeof *reference)))
        return moveError(MoveError::OVERLAP, "move admission recheck overlaps input");
    const Status s = shape(c, now);
    if (!s)
        return s;
    if (!c.options.noDeadline && now >= c.deadlineUs)
        return moveError(MoveError::TIME, "move admission reached its processing deadline");
    if (c.state != ActionState::ACTIVE ||
        (c.phase != MovePhase::PARAMETERS && c.phase != MovePhase::TRIGGER &&
         c.phase != MovePhase::CLEAR_EDGE))
        return moveError(MoveError::STATE, "no parameter or trigger download to recheck");
    return recheckAdmission(c, axis, reference, now);
}

Status validateMoveAdmission(const MoveContext& c, const AxisReservation& live, const AxisConfig& axis,
                             const AxisReference* reference, uint64_t now) noexcept {
    if (overlaps(&c, sizeof c, &live, sizeof live))
        return moveError(MoveError::OVERLAP, "move handoff recheck requires the live reservation");
    if (!samePulseSubdivision(c.reservation, live))
        return moveError(MoveError::TARGET, "the admitted 2201 subdivision changed");
    return validateMoveAdmission(c, axis, reference, now);
}

Status noteMoveTransmission(MoveContext& c, const AxisReservation& live, const ReadTarget& current,
                            const AxisConfig& axis, const AxisReference* reference,
                            DriverContext* const* retained, uint8_t count, uint64_t now) noexcept {
    if (overlaps(&c, sizeof c, &live, sizeof live) || overlaps(&c, sizeof c, &current, sizeof current) ||
        overlaps(&c, sizeof c, &axis, sizeof axis) ||
        (reference && overlaps(&c, sizeof c, reference, sizeof *reference)))
        return moveError(MoveError::OVERLAP, "move TX notice overlaps input");
    if (count && !retained)
        return moveError(MoveError::ARGUMENT, "retained settings list missing");
    for (unsigned i = 0; i < count; ++i)
        if (!retained[i] || overlaps(retained[i], sizeof *retained[i], &c, sizeof c) ||
            overlaps(retained[i], sizeof *retained[i], &live, sizeof live))
            return moveError(MoveError::ARGUMENT, "retained settings entry missing or aliased");
    Status s = currentMove(c, live, current, now);
    if (!s)
        return s;
    if (c.state != ActionState::ACTIVE || !downloading(c) || c.transmissionNoted ||
        (!c.options.noDeadline && now >= c.deadlineUs) || now < c.eligibleUs || c.withdrawal != MoveInterruption::NONE)
        return moveError(MoveError::STATE, "no new live move download");
    if (c.phase != MovePhase::REARM) {
        // The actual admission of a parameter or trigger write. The rearm follows an observed
        // completion and takes no recheck.
        s = validateMoveAdmission(c, live, axis, reference, now);
        if (!s)
            return s;
    }
    if (c.phase == MovePhase::PARAMETERS) {
        // The packet 10 hook: an operation's own write never moves the configuration epoch, so the
        // move's target stays valid, but every retained MOTION_PARAMETERS observation is withdrawn.
        const CANOPEN::SdoTransfer work = download(c);
        for (unsigned i = 0; i < count; ++i) {
            s = retireMotionParameters(*retained[i], current, work);
            if (!s)
                return s;
        }
    }
    c.transmissionNoted = c.effectsPossible = c.uncertain = true;
    if (c.phase == MovePhase::PARAMETERS)
        c.setup = ActionExecution::UNKNOWN;
    else if (c.phase == MovePhase::TRIGGER)
        c.execution = ActionExecution::UNKNOWN;
    else if (c.phase == MovePhase::REARM)
        c.rearm = ActionExecution::UNKNOWN;
    c.servicedUs = now;
    return Ok();
}

Status noteMoveWithdrawal(MoveContext& c, const AxisReservation& live, const ReadTarget& current,
                          MoveInterruption reason, uint64_t now) noexcept {
    if (overlaps(&c, sizeof c, &live, sizeof live) || overlaps(&c, sizeof c, &current, sizeof current))
        return moveError(MoveError::OVERLAP, "move withdrawal overlaps input");
    const Status s =
        reason == MoveInterruption::INVALIDATED ? shape(c, now) : currentMove(c, live, current, now);
    if (!s)
        return s;
    if (c.state != ActionState::ACTIVE || c.withdrawal != MoveInterruption::NONE ||
        reason == MoveInterruption::NONE || reason >= MoveInterruption::DEADLINE)
        return moveError(MoveError::STATE, "invalid move withdrawal");
    // servicedUs stays: the terminal in flight may have completed before this call.
    c.withdrawal = (!c.options.noDeadline && now >= c.deadlineUs) ? MoveInterruption::DEADLINE : reason;
    return Ok();
}

Status advanceMove(MoveContext& c, ReadContext& observation, const AxisReservation& live,
                   const ReadTarget& current, const CANOPEN::SdoCompletion& input,
                   uint64_t now) noexcept {
    const void* inputs[] = {&live, &current, &input};
    const size_t sizes[] = {sizeof live, sizeof current, sizeof input};
    for (unsigned i = 0; i < 3; ++i)
        if (overlaps(&c, sizeof c, inputs[i], sizes[i]) ||
            overlaps(&observation, sizeof observation, inputs[i], sizes[i]))
            return moveError(MoveError::OVERLAP, "move terminal overlaps input");
    if (overlaps(&c, sizeof c, &observation, sizeof observation))
        return moveError(MoveError::OVERLAP, "move terminal overlaps input");
    Status s = currentMove(c, live, current, now);
    if (!s)
        return s;
    if (c.state != ActionState::ACTIVE)
        return moveError(MoveError::STATE, "move already terminal");
    PreparedMove work;
    // As with ordinary reads, validate correlation before consuming a deadline.
    s = yieldMove(c, observation, live, current, c.servicedUs < c.eligibleUs ? c.eligibleUs : c.servicedUs,
                  work, true);
    if (!s)
        return s;
    if (!work.ready || !CANOPEN::sameSdoWork(input.transfer, work.transfer) ||
        input.nodeGeneration != c.reservation.target.nodeGeneration ||
        input.admittedUs < c.stepStartedUs || (!c.options.noDeadline && input.admittedUs >= c.deadlineUs) ||
        input.completedUs < input.admittedUs || input.completedUs > now ||
        input.completedUs < c.servicedUs)
        return moveError(MoveError::CORRELATION, "move terminal does not match current service");
    // A withdrawn move keeps this terminal as evidence, and nothing in it can advance the move.
    const bool withdrawn = c.withdrawal != MoveInterruption::NONE;
    if (c.phase == MovePhase::OBSERVING) {
        CANOPEN::SdoCompletion local = input;
        local.transfer.step = uint32_t(observation.cursor) + 1;
        s = advanceRead(observation, local, now); // Atomic on refusal; nothing else has moved.
        if (!s)
            return s;
        c.readUncertain |= observation.uncertain;
        c.observationEvidence = input;
        c.observationEvidencePresent = true;
        if (withdrawn) {
        } else if (observation.state == ReadState::FAILED) {
            fail(c, outcomeOf(observation.outcome), now, "move observation service failed");
        } else if (c.step == UINT32_MAX) {
            // The last representable identity may still close a cycle; only later work is exhausted.
            if (observation.state == ReadState::SUCCEEDED)
                finishCycle(c, observation, now, false);
            else
                fail(c, ActionOutcome::ITERATION_EXHAUSTED, now, "move service identity exhausted");
        } else {
            ++c.step;
            c.stepStartedUs = now;
            if (observation.state == ReadState::SUCCEEDED)
                finishCycle(c, observation, now, true);
        }
        settleEffects(c);
    } else {
        if (!CANOPEN::checkDownloadTerminal(input, c.transmissionNoted))
            return moveError(MoveError::CORRELATION, "inconsistent move download terminal");
        const bool success = input.outcome == CANOPEN::SdoOutcome::SUCCESS;
        const bool expired = !c.options.noDeadline && (now >= c.deadlineUs || input.completedUs >= c.deadlineUs);
        const ActionExecution execution =
            success ? ActionExecution::ACKNOWLEDGED
            : input.outcome == CANOPEN::SdoOutcome::SERVER_ABORT ? ActionExecution::REJECTED
            : input.transmissionPossible ? ActionExecution::UNKNOWN
                                         : ActionExecution::NOT_TRANSMITTED;
        const uint8_t following =
            c.phase == MovePhase::PARAMETERS ? nextSetupBit(c.setupMask, c.setupCursor) : 4;
        if (c.phase == MovePhase::PARAMETERS) {
            bool earlier = false; // An earlier parameter may have reached the drive.
            for (unsigned i = 0; i < c.setupCursor; ++i)
                earlier |= (c.setupEvidenceMask & (1u << i)) && c.setupHistory[i].effectPossible;
            c.setupHistory[c.setupCursor] = input;
            c.setupEvidenceMask = uint8_t(c.setupEvidenceMask | (1u << c.setupCursor));
            // ACKNOWLEDGED only once every planned download was; a partial setup stays UNKNOWN,
            // and setupHistory says which parameters were acknowledged.
            c.setup = success ? (following < 4 ? ActionExecution::UNKNOWN : execution)
                      : earlier ? ActionExecution::UNKNOWN
                                : execution;
        } else if (c.phase == MovePhase::TRIGGER) {
            c.trigger = input;
            c.triggerPresent = true;
            c.execution = execution;
        } else if (c.phase == MovePhase::CLEAR_EDGE) {
            c.clearEvidence = input;
            c.clearPresent = true;
        } else {
            c.rearmEvidence = input;
            c.rearmPresent = true;
            c.rearm = execution;
        }
        c.transmissionNoted = false;
        if (withdrawn) {
        } else if (expired)
            fail(c, ActionOutcome::DEADLINE, now, "move overall deadline");
        else if (!success)
            fail(c, outcomeOf(input.outcome), now, "move download failed; never retried");
        else if (c.phase == MovePhase::REARM) {
            c.state = ActionState::SUCCEEDED;
            c.outcome = ActionOutcome::OBSERVED;
            c.status = Ok();
        } else if (c.step == UINT32_MAX)
            fail(c, ActionOutcome::ITERATION_EXHAUSTED, now, "move service identity exhausted");
        else {
            if (c.phase == MovePhase::TRIGGER)
                c.phase = MovePhase::WAITING; // The first cycle is due at once.
            else if (c.phase == MovePhase::CLEAR_EDGE) {
                c.awaitingClearObservation = c.replacementMode != MoveReplacementMode::FALLING_EDGE;
                c.phase = MovePhase::WAITING;
            } else if (following < 4)
                c.setupCursor = following;
            else if (c.relation.originalOperationId)
                c.phase = c.replacementMode == MoveReplacementMode::BARE ? MovePhase::WAITING
                                                                         : MovePhase::CLEAR_EDGE;
            else
                c.phase = MovePhase::TRIGGER;
            ++c.step;
            c.eligibleUs = c.stepStartedUs = now;
        }
        settleEffects(c);
    }
    if (withdrawn) {
        c.interruption = c.withdrawal;
        fail(c, outcomeOf(c.withdrawal), now, "move withdrawn; the terminal in flight is kept as evidence");
    }
    c.servicedUs = now;
    return Ok();
}

Status advanceMove(MoveContext& c, ReadContext& observation, const AxisReservation& live,
                   const ReadTarget& current, MoveInterruption reason, uint64_t now) noexcept {
    if (overlaps(&c, sizeof c, &live, sizeof live) || overlaps(&c, sizeof c, &current, sizeof current) ||
        overlaps(&c, sizeof c, &observation, sizeof observation) ||
        overlaps(&observation, sizeof observation, &live, sizeof live) ||
        overlaps(&observation, sizeof observation, &current, sizeof current))
        return moveError(MoveError::OVERLAP, "move withdrawal overlaps input");
    Status s =
        reason == MoveInterruption::INVALIDATED ? shape(c, now) : currentMove(c, live, current, now);
    if (!s)
        return s;
    if (c.state != ActionState::ACTIVE || reason == MoveInterruption::NONE ||
        reason > MoveInterruption::IDS_EXHAUSTED ||
        (reason == MoveInterruption::DEADLINE && (c.options.noDeadline || now < c.deadlineUs)))
        return moveError(MoveError::STATE, "invalid local move termination");
    const bool matches = observationMatches(c, observation);
    if (c.phase == MovePhase::OBSERVING && !matches && reason != MoveInterruption::INVALIDATED)
        return moveError(MoveError::CORRELATION, "observation read is not this move's cycle");
    if (c.phase == MovePhase::OBSERVING && matches && observation.state == ReadState::ACTIVE &&
        now >= c.eligibleUs) {
        const ReadOutcome readReason = reason == MoveInterruption::INVALIDATED ? ReadOutcome::INVALIDATED
                                       : reason == MoveInterruption::DEADLINE  ? ReadOutcome::DEADLINE
                                                                               : ReadOutcome::CANCELLED;
        // Atomic on the read, and nothing else has moved yet.
        s = advanceRead(observation, readReason, now);
        if (!s)
            return s;
        c.readUncertain |= observation.uncertain;
    }
    if (!c.options.noDeadline && now >= c.deadlineUs)
        reason = MoveInterruption::DEADLINE;
    c.interruption = reason;
    fail(c, outcomeOf(reason), now, "move ended locally; nothing is replayed, rearmed or stopped");
    return Ok();
}
namespace {
Status rampError(RampError detail, const char* message, Err code) {
    return Status(code, static_cast<int32_t>(detail), message);
}
Status rampBased(Status status) {
    if (!status)
        status.detail += static_cast<int32_t>(RampError::AXIS_ERROR_BASE);
    return status;
}
} // namespace

Status prepareAccelerationRamp(PreparedAccelerationRamp& output, RampUse use,
                               const AccelerationRequest& acceleration, const VelocityRequest& speed,
                               const AxisConfig& axis) noexcept {
    // Every refused use is decided before anything is computed (prompt 60 decision 2).
    switch (use) {
    case RampUse::MOVE_START:
    case RampUse::VELOCITY_START:
        break;
    case RampUse::MOVE_DECELERATION:
        return rampError(RampError::UNMEASURED,
                         "move deceleration (6084) is unmeasured in acceleration form; give it in ms",
                         Err::UNSUPPORTED);
    case RampUse::VELOCITY_DECELERATION:
        return rampError(RampError::UNMEASURED,
                         "velocity ramps were measured only with 6083 = 6084; a separate deceleration "
                         "in acceleration form is refused, give it in ms",
                         Err::UNSUPPORTED);
    case RampUse::VELOCITY_CHANGE:
        return rampError(RampError::UNMEASURED,
                         "a velocity change in acceleration form is unmeasured; give its ramps in ms",
                         Err::UNSUPPORTED);
    case RampUse::MOVE_REPLACEMENT:
        return rampError(RampError::UNMEASURED,
                         "a move replacement in acceleration form is unmeasured; give its ramps in ms",
                         Err::UNSUPPORTED);
    case RampUse::HOMING:
        return rampError(RampError::UNMEASURED,
                         "the homing ramp (609A) is unmeasured in acceleration form; give it in ms",
                         Err::UNSUPPORTED);
    default:
        return rampError(RampError::ARGUMENT, "unknown ramp use", Err::ILLEGAL_VALUE);
    }
    PreparedVelocityTarget prepared;
    Status s = prepareVelocityTarget(speed, axis, prepared);
    if (!s)
        return rampBased(s);
    // 6081 and 60FF are whole motor rpm, and the law is stated in them.
    if (prepared.rateBasis != NativeRateBasis::MOTOR_TURNS || prepared.rateTime != TimeUnit::MINUTE ||
        prepared.representation != NativeRepresentation::INTEGER)
        return rampError(RampError::RATE_BASIS,
                         "the ramp law is in rpm: the speed must be prepared as integer motor rpm",
                         Err::INVALID_CONFIG);
    const bool move = use == RampUse::MOVE_START;
    const int64_t effective = prepared.effectiveNative;
    const uint64_t rpm = effective < 0 ? uint64_t(-(effective + 1)) + 1 : uint64_t(effective);
    if (move ? (rpm < MOVE_RAMP_LAW_MINIMUM_RPM || rpm > MOVE_RAMP_LAW_MAXIMUM_RPM)
             : (rpm < VELOCITY_RAMP_LAW_MINIMUM_RPM || rpm > VELOCITY_RAMP_LAW_MAXIMUM_RPM))
        return rampError(RampError::OUTSIDE_LAW,
                         move ? "the move ramp law is measured at 2 to 300 rpm; give 6083 in ms"
                              : "the velocity ramp law is measured at 6 to 3000 rpm; give the ramps in ms",
                         Err::UNSUPPORTED);
    static_assert(MOVE_RAMP_LAW_MINIMUM_RPM == 2 && MOVE_RAMP_LAW_MAXIMUM_RPM == 300 &&
                      VELOCITY_RAMP_LAW_MINIMUM_RPM == 6 && VELOCITY_RAMP_LAW_MAXIMUM_RPM == 3000,
                  "the messages name the boxes");
    // Only the measured ramp times are admitted; other native times stay in the millisecond form.
    PreparedRampTime time;
    s = prepareRampTime(acceleration, prepared, axis,
                        move ? MOVE_RAMP_LAW_MINIMUM_MS : VELOCITY_RAMP_LAW_MINIMUM_MS,
                        move ? MOVE_RAMP_LAW_MAXIMUM_MS : VELOCITY_RAMP_LAW_MAXIMUM_MS, time);
    if (!s)
        return rampBased(s);
    output.time = time;
    output.source.acceleration = true;
    output.source.use = use;
    output.source.binding = time.binding;
    output.source.speedNative = time.speedNative;
    output.source.effectiveMs = time.effectiveMs;
    return Ok();
}
} // namespace LICHUAN_C
} // namespace MotorControlCAN
