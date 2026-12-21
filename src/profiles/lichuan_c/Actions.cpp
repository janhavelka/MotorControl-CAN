// SPDX-License-Identifier: MIT
#include "ProfileEvidence.h"
#include "ReadPlan.h"
#include <MotorControlCAN/profiles/lichuan_c/Actions.h>
#include <MotorControlCAN/profiles/lichuan_c/State.h>
#include <new>

namespace MotorControlCAN {
namespace LICHUAN_C {
using namespace Detail;
const char* enableFaultMessage(EnableFaultSignal signal) noexcept {
    return signal == EnableFaultSignal::NONE ? "" :
        "the drive may need a power cycle; verify with a short slow enable";
}
namespace {
Status error(ActionError reason, const char* message) {
    return Status(Err::INVALID_CONFIG, static_cast<int32_t>(reason), message);
}
uint8_t commandCount(const ActionContext& c) {
    return c.actionKind == ActionKind::STOP || c.actionKind == ActionKind::SELECT_MODE ||
                   c.actionKind == ActionKind::RELEASE
               ? 1
           : c.actionKind == ActionKind::CLEAR_ALARM                                  ? 2
                                                                                      : 3;
}
bool enabling(const ActionContext& c) {
    return c.actionKind == ActionKind::ENABLE;
}
bool selectingMode(const ActionContext& c) {
    return c.actionKind == ActionKind::SELECT_MODE;
}
bool releasing(const ActionContext& c) {
    return c.actionKind == ActionKind::RELEASE;
}
// The release table's measured rows 1 to 3: the report each one admits and the one word it sends (prompt 57,
// ReleaseRow). Every row also needs 2100 exactly 0001 and 1001, 603F and 606C zero; row 2 a fresh 2500=1.
struct ReleaseTableRow {
    ReleaseRow row;
    uint8_t modeRaw;        // 6061.
    uint8_t lowBits;        // 6041 bits 0..2.
    bool openLoop;          // A fresh 2500=1 is required.
    uint16_t word;          // The one 6040 word.
    uint8_t settleLowBits;  // 6041 bits 0..2 that settle it, beside 2100 released.
};
const ReleaseTableRow RELEASE_TABLE[3] = {
    {ReleaseRow::POWER_UP_IDLE, 1, 7, false, 0x0006, 1},
    {ReleaseRow::SWITCHED_ON_OPEN_LOOP, 3, 3, true, 0x0000, 0},
    {ReleaseRow::ALARM_CLEARED, 3, 0, false, 0x0080, 0}};
constexpr uint16_t RELEASE_ROW_MONITOR = MONITOR_POSITION_COMPLETE; // 2100=0001.
// The p12 correspondence table for the experiment's two words: 6040=0 gives 000, 6 gives 001.
uint8_t experimentLowBits(uint16_t word) { return word == 0x0006 ? 1 : 0; }
bool decisionValid(const ReleaseDecision& d) {
    const bool rowWord = (d.row == ReleaseRow::POWER_UP_IDLE && d.word == 0x0006 && d.settleLowBits == 1) ||
                         (d.row == ReleaseRow::SWITCHED_ON_OPEN_LOOP && d.word == 0 && d.settleLowBits == 0) ||
                         (d.row == ReleaseRow::ALARM_CLEARED && d.word == 0x0080 && d.settleLowBits == 0) ||
                         (d.row == ReleaseRow::EXPERIMENT && (d.word == 0 || d.word == 0x0006) &&
                          d.settleLowBits == experimentLowBits(d.word));
    return d.send ? rowWord : d.row == ReleaseRow::ALREADY_RELEASED && !d.word;
}
// The documented 6060 codes (EN86 and ZH86 p11): 1 position, 3 velocity, 6 homing. Mode 0 is no
// operating mode, and every other code stays in the D17 probe.
bool documentedMode(uint8_t mode) {
    return mode == 1 || mode == 3 || mode == 6;
}
// The power-up report every retained 6060=1 from mode 0 started from (23 records, 102 to 1722, both
// specimens, one firmware), and the only report a mode select admits while 6041 reads the enabled pattern.
constexpr uint16_t POWER_UP_STATUSWORD = 0x8037, POWER_UP_MONITOR = 0x0001;
// 6041 bits 1 and 2: clear in every released report (8050, C050, 4050, 8031), so low bits 000 or 001.
constexpr uint16_t STATUS_SWITCHED_ON_BITS = 0x0006;
bool modeSelectNotEnabled(uint16_t monitor, uint16_t statusword);
// A mode select's admitted start, judged on one report; the context's shape check judges the record.
// The requested mode equals the start mode only in an already selected answer, from a released report.
bool modeSelectAdmitted(const ModeSelectRecord& m) {
    return documentedMode(m.requestedModeRaw) &&
           (m.requestedModeRaw != m.startModeRaw) != m.alreadySelected &&
           (!m.alreadySelected || m.start == ModeSelectStart::NOT_ENABLED) &&
           !(m.startMonitor & MONITOR_ALARM) &&
           ((m.start == ModeSelectStart::NOT_ENABLED && modeSelectNotEnabled(m.startMonitor, m.startStatusword)) ||
            (m.start == ModeSelectStart::POWER_UP && m.startModeRaw == 0 && m.requestedModeRaw == 1 &&
             m.startStatusword == POWER_UP_STATUSWORD && m.startMonitor == POWER_UP_MONITOR));
}
bool effecting(const ActionContext& c) {
    return enabling(c) || c.commandCursor == (c.actionKind == ActionKind::SET_DEVICE_POSITION ? 1 : 0);
}
// The two actions that write a 1 and then return their object to 0.
bool twoValued(const ActionContext& c) {
    return c.actionKind == ActionKind::CLEAR_ALARM || c.actionKind == ActionKind::SET_DEVICE_POSITION;
}
// D-27 and Q14: may the object still hold the 1? True when the 1 may have reached the drive and
// the 0 after it has no positive acknowledgement. Read only once the action fails.
bool oneMayRemain(const ActionContext& c) {
    if (!twoValued(c))
        return false;
    const unsigned one = c.actionKind == ActionKind::SET_DEVICE_POSITION ? 1 : 0;
    const bool oneSettled = (c.commandEvidenceMask >> one) & 1u;
    const bool onePossible = oneSettled ? c.commandHistory[one].effectPossible
                                        : c.commandCursor == one && c.transmissionNoted;
    const bool zeroAcknowledged = ((c.commandEvidenceMask >> (one + 1)) & 1u) &&
                                  c.commandHistory[one + 1].outcome == CANOPEN::SdoOutcome::SUCCESS;
    return onePossible && !zeroAcknowledged;
}
// The documented word of each enable step and the low bits manuals show beside it.
const uint16_t ENABLE_WORDS[3] = {6, 7, 15};
const uint16_t ENABLE_LOW_BITS[3] = {1, 3, 7};
// 6041 bits 5 and 6, which word 6 moved from every released report so far: bits 0..6 went from 0x50 to
// 0x31 (trial 1782, mode 3: 8050 to 8031; trial 308, mode 1: 4050 to 4031). They are compared only after
// a power-up start, whose reports keep them (8037, 8031, 8033). No meaning is assigned to either bit.
constexpr uint16_t RELEASED_START_STATUS_BITS = 0x0060;
// 6041 bits 0..6 of every measured release: low bits 000 with bits 4 and 6 set (8050, C050, 4050).
constexpr uint16_t RELEASED_PATTERN_MASK = 0x007f, RELEASED_PATTERN = 0x0050;
// 6041 bits 0..6 of the report word 6 leaves on the measured path (8031/0011; C031 beside a latch): low bits
// 001 with bits 4 and 5 set. A released enable may start there (prompt 57).
constexpr uint16_t WORD_SIX_PATTERN = 0x0031;
// 6041 bit 14, which read set exactly while 2100 running stayed latched beside the release (4050 with
// 0014 in trials 308 and 2109, C050 with 0015 in 1742 and 1924) and cleared with it at word 7 (308: 4031
// to 0033; 1742: C031 to 8033). ZH86 and OP86 call it running; no meaning is assigned to it here.
constexpr uint16_t RELEASED_LATCH_STATUS_BIT = 0x4000;
bool releasedStart(const EnableRecord& e) { return e.start == EnableStart::RELEASED; }
// The two measured enable starts, judged on one report: the released standstill (2100 released, in place and
// the running latch either way, alarm, soft limits and undocumented bits clear; 6041 bits 0..6 0x50 or 0x31)
// or the power-up report (2100 in place with released, running, alarm, soft limits and undocumented bits
// clear; 6041 low bits 111). 2100 homing-complete is not judged, as for every enable start. UNKNOWN otherwise.
EnableStart startClass(uint16_t monitor, uint16_t statusword) {
    const uint16_t pattern = uint16_t(statusword & RELEASED_PATTERN_MASK);
    if (monitor & MONITOR_RELEASED)
        return (monitor & uint16_t(~(MONITOR_RELEASED | MONITOR_HOMING_COMPLETE | MONITOR_POSITION_COMPLETE |
                                     MONITOR_RUNNING))) == 0 &&
                       (pattern == RELEASED_PATTERN || pattern == WORD_SIX_PATTERN)
                   ? EnableStart::RELEASED
                   : EnableStart::UNKNOWN;
    return (monitor & uint16_t(~MONITOR_HOMING_COMPLETE)) == MONITOR_POSITION_COMPLETE &&
                   (statusword & STATUS_LOW_BITS) == STATUS_LOW_BITS
               ? EnableStart::POWER_UP
               : EnableStart::UNKNOWN;
}
// A mode select's NOT_ENABLED report (fix round c): the released standstill the enable admits (startClass
// RELEASED: 2100 released with only in place, homing complete and running beside it, so alarm, both soft
// limits and every undocumented bit clear; 6041 bits 0..6 0x50 or 0x31). 2100 running only in the exact latch
// a moving quick stop leaves: 2100 0014 or 0015 with 6041 4050 or C050, bit 14 set (trials 2109 and 1924).
bool modeSelectNotEnabled(uint16_t monitor, uint16_t statusword) {
    if (startClass(monitor, statusword) != EnableStart::RELEASED)
        return false;
    if (!(monitor & MONITOR_RUNNING))
        return true;
    const uint16_t shape = uint16_t(monitor & ~MONITOR_HOMING_COMPLETE);
    return (shape == (MONITOR_RUNNING | MONITOR_RELEASED) ||
            shape == (MONITOR_RUNNING | MONITOR_RELEASED | MONITOR_POSITION_COMPLETE)) &&
           (statusword == (RELEASED_LATCH_STATUS_BIT | RELEASED_PATTERN) ||
            statusword == (0x8000 | RELEASED_LATCH_STATUS_BIT | RELEASED_PATTERN));
}
// 6041 bit 3, the alarm bit of ZH86 p12, and bit 7, that of EN86 p12 and OP86 p10. A mode 3 alarm clear
// completes only with both clear: node 1 read C018 with its alarm and 8010 after the 2301 clear (trial 5323).
constexpr uint16_t STATUS_ALARM_BITS = 0x0088;
// CONTROLWORD_BIT7's first word, 6040 bit 7 alone (EN86/ZH86 p15, OP86 p13; 15->128 in ZH86 p12, OP86 p10).
constexpr uint8_t ALARM_RESET_WORD = 0x80;
// An alarm clear's incident as prepareClearAlarm admits it. Its cycles are judged against this mode
// and monitor, so a context holding any other shape is refused rather than judged.
bool clearAdmitted(const AlarmIncident& i) {
    const bool running = (i.monitor & MONITOR_RUNNING) != 0;
    return i.present && i.codeLink == AlarmCodeLink::UNRESOLVED && (i.monitor & MONITOR_ALARM) &&
           ((i.modeRaw == 1 && !running) || (i.modeRaw == 3 && (i.monitor & MONITOR_RELEASED)));
}
ReadTarget expectedTarget(const ActionContext& c) {
    ReadTarget target = c.reservation.target;
    if (c.coordinatesInvalidated)
        ++target.channel.binding.configurationGeneration;
    return target;
}
// Whether a cycle also reads FEEDBACK (6064, 606C): seven fields instead of five.
bool readsFeedback(const ActionContext& c) {
    return c.actionKind == ActionKind::SET_DEVICE_POSITION || enabling(c) || selectingMode(c) ||
           releasing(c) ||
           c.standstillObserving || (c.actionKind == ActionKind::STOP && c.stopModeRaw == 6);
}
uint8_t observationFields(const ActionContext& c) {
    if (c.actionKind == ActionKind::STOP && c.stopModeRaw == 6)
        return DECISION_STOP | DECISION_VELOCITY;
    return readsFeedback(c) ? DECISION_MOTION : DECISION_STOP;
}
uint8_t observationMask(const ActionContext& c) {
    if (c.finalErrorRead)
        return uint8_t(1u << static_cast<unsigned>(StateBlock::ERRORS));
    uint8_t mask = uint8_t((1u << static_cast<unsigned>(StateBlock::MONITORS)) |
                           (1u << static_cast<unsigned>(StateBlock::STATUS)));
    if (readsFeedback(c))
        mask |= uint8_t(1u << static_cast<unsigned>(StateBlock::FEEDBACK));
    return mask;
}
Status shape(const ActionContext& c, uint64_t now) {
    if (!validReservation(c.reservation) || c.kind > StopKind::QUICK_STOP ||
        c.actionKind > ActionKind::RELEASE || !c.operation || !c.step ||
        (c.actionKind == ActionKind::STOP && c.stopModeRaw != 1 && c.stopModeRaw != 3 &&
         c.stopModeRaw != 6) ||
        c.state == ActionState::EMPTY || c.state > ActionState::FAILED ||
        c.phase > ActionPhase::TARGETS || c.execution > ActionExecution::UNKNOWN ||
        c.completion > ActionCompletion::OBSERVED ||
        c.outcome == ActionOutcome::STOP_SENT_UNCONFIRMED ||
        c.outcome > ActionOutcome::SERVICE_TIMEOUT ||
        (c.withdrawal != ActionOutcome::NONE && c.withdrawal != ActionOutcome::CANCELLED &&
         c.withdrawal != ActionOutcome::DEADLINE && c.withdrawal != ActionOutcome::INVALIDATED &&
         c.withdrawal != ActionOutcome::DRIVE_FAULT) ||
        !validResponseTimeout(c.options.service.responseTimeoutUs) ||
        !c.options.observationIntervalUs ||
        c.deadlineUs <= c.startedUs || c.servicedUs < c.startedUs || now < c.servicedUs ||
        c.commandCursor >= commandCount(c) ||
        (c.commandEvidenceMask & ~uint8_t((1u << commandCount(c)) - 1u)) ||
        (c.phase == ActionPhase::COMMAND && !enabling(c) &&
         c.step != uint32_t(c.commandCursor) + 1) ||
        (c.phase == ActionPhase::TARGETS &&
         (!enabling(c) || c.commandCursor || c.commandEvidenceMask || c.effectsPossible ||
          c.execution != ActionExecution::NOT_TRANSMITTED || c.enable.targetCursor > 1)) ||
        (c.actionKind == ActionKind::SET_DEVICE_POSITION &&
         (!c.originalReferenceGeneration || c.originalReferenceGeneration == UINT32_MAX ||
          c.reservation.target.channel.binding.configurationGeneration == UINT32_MAX ||
          (c.commandCursor == 2 && !c.coordinatesInvalidated))) ||
        (c.actionKind != ActionKind::SET_DEVICE_POSITION && c.coordinatesInvalidated) ||
        (c.finalErrorRead && c.actionKind != ActionKind::CLEAR_ALARM) ||
        (c.actionKind == ActionKind::CLEAR_ALARM && !clearAdmitted(c.incident)) ||
        (enabling(c) ? c.enable.start != EnableStart::NO_MOTION_WRITE_RECORDED &&
                           c.enable.start != EnableStart::RELEASED && c.enable.start != EnableStart::POWER_UP
                     : c.enable.start != EnableStart::UNKNOWN) ||
        // An already released answer is terminal at preparation and never held any work.
        (releasing(c) ? !decisionValid(c.release.decision) ||
                            (!c.release.decision.send &&
                             (c.state != ActionState::SUCCEEDED ||
                              c.execution != ActionExecution::NOT_TRANSMITTED ||
                              c.phase != ActionPhase::COMMAND || c.commandEvidenceMask || c.effectsPossible))
                      : c.release.decision.row != ReleaseRow::NONE) ||
        (selectingMode(c) ? !modeSelectAdmitted(c.modeSelect)
                          : c.modeSelect.start != ModeSelectStart::NONE || c.modeSelect.alreadySelected) ||
        // An already enabled answer is terminal at preparation and never held any work.
        (c.enable.alreadyEnabled &&
         (!enabling(c) || c.state != ActionState::SUCCEEDED || c.execution != ActionExecution::NOT_TRANSMITTED ||
          c.phase != ActionPhase::COMMAND || c.commandEvidenceMask || c.effectsPossible || c.uncertain ||
          c.enable.start != EnableStart::POWER_UP || c.enable.evidence.gate != EnableGate::MEASURED)) ||
        // An already selected answer is terminal at preparation and never held any work.
        (c.modeSelect.alreadySelected &&
         (c.state != ActionState::SUCCEEDED || c.execution != ActionExecution::NOT_TRANSMITTED ||
          c.phase != ActionPhase::COMMAND || c.commandEvidenceMask || c.effectsPossible || c.uncertain)) ||
        c.clearMethod > AlarmClearMethod::CONTROLWORD_BIT7 ||
        (c.actionKind != ActionKind::CLEAR_ALARM && c.clearMethod != AlarmClearMethod::OBJECT_2301) ||
        (c.standstillObserving &&
         (c.actionKind != ActionKind::STOP || c.kind != StopKind::QUICK_STOP ||
          (c.stopModeRaw != 1 &&
           (c.stopModeRaw != 3 || (c.predecessorWord != 0x000f && c.predecessorWord != 0x010f))))) ||
        c.valueOneMayRemain != (c.state == ActionState::FAILED && oneMayRemain(c)))
        return error(ActionError::STATE, "invalid action context or time");
    if (c.phase != ActionPhase::COMMAND && c.phase != ActionPhase::TARGETS &&
        (c.execution != ActionExecution::ACKNOWLEDGED ||
         c.commandEvidenceMask != uint8_t((1u << (c.commandCursor + 1u)) - 1u) ||
         (!enabling(c) && (c.commandCursor + 1 != commandCount(c) || c.step <= commandCount(c))) ||
         !sameTarget(c.read.target, expectedTarget(c)) || c.read.operation != c.operation ||
         c.read.kind != ReadKind::STATE || c.read.source != ReadSource::SDO ||
         c.read.count != (c.finalErrorRead ? 2 : readsFeedback(c) ? 7 : 5) ||
         c.read.blockMask != observationMask(c) || c.read.deadlineUs != c.deadlineUs ||
         c.read.options.responseTimeoutUs != c.options.service.responseTimeoutUs))
        return error(ActionError::STATE, "observation plan differs from admitted action");
    return Ok();
}
Status current(const ActionContext& c, const AxisReservation& live, const ReadTarget& target,
               uint64_t now) {
    Status s = shape(c, now);
    if (!s)
        return s;
    if (!sameReservation(c.reservation, live) || !sameTarget(expectedTarget(c), target))
        return error(ActionError::TARGET, "action reservation or target changed");
    return Ok();
}
bool commonOverlap(const ActionContext& c, const AxisReservation& live,
                   const ReadTarget& target) {
    return overlaps(&c, sizeof c, &live, sizeof live) ||
           overlaps(&c, sizeof c, &target, sizeof target);
}
bool after(const StateObservation& o, uint64_t at) {
    for (unsigned i = 0; i < o.fieldCount; ++i)
        if (o.fields[i].earliestUs < at)
            return false;
    return true;
}
// Each term is at most 2^33 and the field count is single digit, so this cannot wrap.
// Actual cycle time is unknown here, so service gaps can still expire a cycle.
bool ageCoversCycle(const ActionOptions& o, unsigned fields) {
    return !o.maximumAgeUs || o.maximumAgeUs >=
           fields * serviceBudgetUs(o.service.responseTimeoutUs);
}
bool fresh(const StateObservation& o, uint64_t now, uint64_t age) {
    for (unsigned i = 0; i < o.fieldCount; ++i)
        if (o.fields[i].earliestUs > now || (age && now - o.fields[i].earliestUs > age))
            return false;
    return o.fieldCount != 0;
}
// A stop must work on a running drive, and an acknowledged word no longer expires by age.
bool controlEvidence(const CANOPEN::SdoCompletion& e, const AxisReservation& r, StopKind kind,
                     uint64_t now) {
    return acknowledgedControlWrite(e, r, now) && stopPredecessorAllowed(controlWord(e.transfer), kind);
}
// 607A and 60FF are single uploads accepted only as this action's bounded prerequisite, never
// as a poll; their effects stay unknown. The separate typed 60FF read stays Q20-unqualified.
// A ledger change that withdraws acceptance for 607A stops this compiling. 60FF has no generated
// descriptor because its I32/U32 claims conflict, so the enable test pins its wire width.
static_assert(OBJECT_607A_00.readEffect == ReadEffect::ACCEPTED_UNQUALIFIED,
              "enable target reads need the ledger's accepted action prerequisite");
CANOPEN::SdoTransfer targetUpload(const ActionContext& c) {
    CANOPEN::SdoTransfer t;
    t.channel = c.reservation.target.channel;
    t.operation = t.request = c.operation;
    t.step = c.step;
    t.index = c.enable.targetCursor ? 0x60ff : 0x607a;
    t.direction = CANOPEN::SdoDirection::UPLOAD;
    t.size = 4;
    t.readEffect = CANOPEN::SdoReadEffect::ACCEPTED_UNQUALIFIED;
    t.deadlineUs = c.deadlineUs;

    t.responseTimeoutUs = c.options.service.responseTimeoutUs;
    return t;
}
CANOPEN::SdoTransfer command(const ActionContext& c) {
    CANOPEN::SdoTransfer t;
    t.channel = c.reservation.target.channel;
    t.operation = t.request = c.operation;
    t.step = c.step;
    const bool resetWord = c.actionKind == ActionKind::CLEAR_ALARM &&
                           c.clearMethod == AlarmClearMethod::CONTROLWORD_BIT7;
    t.index = c.actionKind == ActionKind::STOP || enabling(c) || resetWord || releasing(c) ? 0x6040
              : c.actionKind == ActionKind::CLEAR_ALARM                   ? 0x2301
              : selectingMode(c)                                          ? 0x6060
                                                                          : 0x2302;
    t.direction = CANOPEN::SdoDirection::DOWNLOAD;
    t.size = 2;
    if (releasing(c)) {
        // 2B 40 60 00 <word>: the release table's one word (0x0006, 0x0000 or 0x0080), a whole word.
        t.data[0] = uint8_t(c.release.decision.word);
        t.data[1] = uint8_t(c.release.decision.word >> 8);
    } else if (selectingMode(c)) {
        // 2F 60 60 00 <mode>: one byte. The manuals' INTEGER8 and the EDS's U8 give 1, 3 and 6 the same
        // byte. Objects.h has no writable 6060 descriptor while those claims conflict (Velocity.cpp).
        t.size = 1;
        t.data[0] = c.modeSelect.requestedModeRaw;
    } else if (c.actionKind == ActionKind::STOP) {
        t.data[0] = c.kind == StopKind::HALT ? 0x0f : 0x0b;
        t.data[1] = c.kind == StopKind::HALT && c.stopModeRaw != 6 ? 1 : 0;
    } else if (enabling(c))
        t.data[0] = uint8_t(ENABLE_WORDS[c.commandCursor]);
    else if (resetWord)
        t.data[0] = c.commandCursor == 0 ? ALARM_RESET_WORD : 0; // 0x0080, then the manual 0x0000.
    else
        t.data[0] = c.actionKind == ActionKind::CLEAR_ALARM ? uint8_t(c.commandCursor == 0)
                                                            : uint8_t(c.commandCursor == 1);
    t.deadlineUs = c.deadlineUs;

    t.responseTimeoutUs = c.options.service.responseTimeoutUs;
    return t;
}
ActionOutcome outcome(CANOPEN::SdoOutcome o) {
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
ActionOutcome outcome(ReadOutcome o) {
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
void fail(ActionContext& c, ActionOutcome reason, uint64_t now, const char* message) {
    c.state = ActionState::FAILED;
    c.outcome = reason;
    c.status =
        reason == ActionOutcome::PROTOCOL_REJECTED
            ? Status(Err::PROTOCOL_ERROR, 0, message)
            : error(reason == ActionOutcome::DEADLINE || reason == ActionOutcome::SERVICE_TIMEOUT
                        ? ActionError::TIME
                        : ActionError::STATE,
                    message);
    c.servicedUs = now;
    c.uncertain |= c.effectsPossible && c.completion != ActionCompletion::OBSERVED;
    c.valueOneMayRemain = oneMayRemain(c);
}
Status prepareCycle(ActionContext& c, uint64_t at) {
    return prepareState(c.read, expectedTarget(c), c.operation, at, c.deadlineUs, c.options.service,
                        observationMask(c));
}
// True when this block of the current cycle is current and began after `at`.
bool cycleBlock(const ActionContext& c, StateBlock block, const ReadTarget& target, uint64_t now,
                uint64_t at) {
    ReadWindow window;
    return validateStateBlock(c.read, block, target, now, c.options.maximumAgeUs, window).isOk() &&
           window.earliestUs >= at;
}
uint32_t raw(const ReadContext& c, StateBlock block, unsigned field) {
    return c.values[c.blockStart[static_cast<unsigned>(block)] + field].raw;
}
// prepareCycle was proved able to succeed before this cycle's read moved (advanceAction).
void nextCycle(ActionContext& c, uint64_t at, uint64_t now) {
    if (!prepareCycle(c, at))
        fail(c, ActionOutcome::OBSERVATION_SCOPE, now, "action observation could not be prepared");
}
// Every bit but 2100 released and 6041 bits 0..2 stays as admitted, and raw feedback stays still.
// Disputed bits decide nothing here: a change only ends the sequence, with both words retained.
bool enableScopeHolds(const ActionContext& c) {
    // Bit 10 changes with the enable state itself on node 1 (STATUS_EN86_ZERO_SPEED), and 606C below
    // already requires zero velocity, so comparing it would end every enable at its first word.
    constexpr uint16_t lowBits = STATUS_LOW_BITS | STATUS_EN86_ZERO_SPEED;
    const StateObservation& status = c.statusObservation;
    const StateObservation& monitors = c.monitorObservation;
    const EnableRecord& e = c.enable;
    if (!releasedStart(e))
        return status.modeRaw == e.evidence.modeRaw &&
               ((status.statusword ^ e.startStatusword) & uint16_t(~lowBits)) == 0 &&
               ((monitors.monitor ^ e.startMonitor) & uint16_t(~MONITOR_RELEASED)) == 0 &&
               c.extraObservation.actualPosition == e.startPosition && c.extraObservation.actualVelocity == 0;
    // From a release. The latch a moving quick stop leaves, 2100 running and 6041 bit 14 set beside the
    // release, may persist through word 6's cycles, as in trials 308 and 1742, or clear there; from word 7's
    // cycles on both must read clear. Neither may appear where the start report had it clear.
    const bool latchMayPersist = c.commandCursor == 0;
    const uint16_t statusLatch = latchMayPersist ? uint16_t(e.startStatusword & RELEASED_LATCH_STATUS_BIT) : 0;
    const uint16_t monitorLatch = latchMayPersist ? uint16_t(e.startMonitor & MONITOR_RUNNING) : 0;
    constexpr uint16_t statusIgnored = lowBits | RELEASED_START_STATUS_BITS | RELEASED_LATCH_STATUS_BIT;
    constexpr uint16_t monitorIgnored = MONITOR_RELEASED | MONITOR_RUNNING;
    // 6064: word 6's cycles, still released, repeat the admission. Word 7 energizes the drive and its
    // position report moves to the drive's internal command (mode 3: -6 to +12 counts in trials 1742 to
    // 1862; mode 1: 1187 to 1194 to 1180 over half a second in trial 308), so word 7's cycles are not
    // compared; word 15 follows only once that report held still (finishCycle). From word 15 on, every
    // cycle must repeat word 7's accepted 6064: a change is motion after word 15, whatever it heads for.
    const bool positionHolds =
        c.commandCursor == 1 ||
        c.extraObservation.actualPosition == (c.commandCursor == 0 ? e.startPosition : e.steps[1].position);
    return status.modeRaw == e.evidence.modeRaw &&
           ((status.statusword ^ e.startStatusword) & uint16_t(~statusIgnored)) == 0 &&
           (status.statusword & RELEASED_LATCH_STATUS_BIT & uint16_t(~statusLatch)) == 0 &&
           ((monitors.monitor ^ e.startMonitor) & uint16_t(~monitorIgnored)) == 0 &&
           (monitors.monitor & MONITOR_RUNNING & uint16_t(~monitorLatch)) == 0 && positionHolds &&
           c.extraObservation.actualVelocity == 0;
}
// Whether the held cycle has a feedback field and every field it holds was read at or after settledUs: a
// released start's word 7 cycle that may count toward its accepted pair (ActionOptions::wordSevenSettleUs).
bool settledAfter(const ActionContext& c, uint64_t settledUs) {
    return c.extraObservation.fieldCount != 0 && after(c.statusObservation, settledUs) &&
           after(c.monitorObservation, settledUs) && after(c.extraObservation, settledUs);
}
// A mode select's cycle: the drive stays as admitted while 6061 moves from the start mode to the requested
// one. Alarm clear; 2100 released and the class of 6041 bits 0..2 as admitted (NOT_ENABLED: released with
// bits 1 and 2 clear; POWER_UP: released clear with low bits 111); running only where the admission read
// the latch; 606C zero and 6064 unchanged. Other 6041 bits are not compared: bit 10 followed the mode
// change at power-up (8037 to 8437), and disputed bits decide nothing.
bool modeSelectScopeHolds(const ActionContext& c) {
    const ModeSelectRecord& m = c.modeSelect;
    const uint8_t mode = c.statusObservation.modeRaw;
    const uint16_t status = c.statusObservation.statusword;
    const uint16_t monitor = c.monitorObservation.monitor;
    const bool lowBitsHold = m.start == ModeSelectStart::NOT_ENABLED
                                 ? (status & STATUS_SWITCHED_ON_BITS) == 0
                                 : (status & STATUS_LOW_BITS) == STATUS_LOW_BITS;
    return (mode == m.startModeRaw || mode == m.requestedModeRaw) && !(monitor & MONITOR_ALARM) &&
           ((monitor ^ m.startMonitor) & MONITOR_RELEASED) == 0 && lowBitsHold &&
           (monitor & MONITOR_RUNNING & uint16_t(~m.startMonitor)) == 0 &&
           c.extraObservation.actualVelocity == 0 && c.extraObservation.actualPosition == m.startPosition;
}
// After a released start: a cycle of word 15 reported 6064 away from word 7's accepted value or 606C
// nonzero. The drive retains its 607A target (an interrupted move's, too), and whether words 6, 7 and 15
// resume it is unmeasured, so the caller is told to stop the drive.
bool movedAfterWordFifteen(const ActionContext& c) {
    return releasedStart(c.enable) && c.commandCursor == 2 &&
           (c.extraObservation.actualPosition != c.enable.steps[1].position || c.extraObservation.actualVelocity);
}
// A word was observed; keep its evidence and schedule the next one. A step that reached the cutoff
// waits here, and the caller's next advance settles DEADLINE.
void acceptEnableStep(ActionContext& c, uint64_t now) {
    EnableStepRecord& step = c.enable.steps[c.commandCursor];
    step.present = true;
    step.statusword = c.statusObservation.statusword;
    step.monitor = c.monitorObservation.monitor;
    step.position = c.extraObservation.actualPosition;
    step.velocity = c.extraObservation.actualVelocity;
    step.earliestUs = c.monitorObservation.window.earliestUs < c.statusObservation.window.earliestUs
                          ? c.monitorObservation.window.earliestUs
                          : c.statusObservation.window.earliestUs;
    step.latestUs = c.extraObservation.window.latestUs;
    if (c.commandCursor + 1 >= commandCount(c)) {
        c.state = ActionState::SUCCEEDED;
        c.outcome = ActionOutcome::OBSERVED;
        c.completion = ActionCompletion::OBSERVED;
        c.status = Ok();
        return;
    }
    const uint64_t ack = c.commandHistory[c.commandCursor].completedUs;
    const uint64_t interval = c.options.commandIntervalUs;
    const uint64_t remaining = c.deadlineUs - ack;
    uint64_t eligible = interval >= remaining ? c.deadlineUs : ack + interval;
    if (eligible < now)
        eligible = now;
    ++c.commandCursor;
    c.phase = ActionPhase::COMMAND;
    c.transmissionNoted = false;
    c.eligibleUs = c.stepStartedUs = eligible;
}
void finishCycle(ActionContext& c, const ReadContext& read, uint64_t now, bool anotherStepAvailable) {
    const ReadTarget target = expectedTarget(c);
    const uint64_t lastCommandUs = c.commandHistory[c.commandCursor].completedUs;
    const uint64_t age = c.options.maximumAgeUs;
    if (c.finalErrorRead) {
        if (!cycleBlock(c, StateBlock::ERRORS, target, now, lastCommandUs)) {
            fail(c, ActionOutcome::OBSERVATION_SCOPE, now, "action observation freshness unavailable");
            return;
        }
        getStateBlock(c.read, StateBlock::ERRORS, target, now, age, c.extraObservation);
        c.state = ActionState::SUCCEEDED;
        c.outcome = ActionOutcome::OBSERVED;
        c.completion = ActionCompletion::OBSERVED;
        c.status = Ok();
        return;
    }
    const bool feedback = readsFeedback(c);
    // A quick stop's standstill compares this cycle's FEEDBACK with the one before it.
    const bool previousFeedback = c.standstillObserving && c.extraObservation.fieldCount != 0;
    const int32_t previousPosition = c.extraObservation.actualPosition;
    const int32_t previousVelocity = c.extraObservation.actualVelocity;
    // In mode 3 both compared cycles must report the release; read before this cycle replaces it.
    const bool previousReleased = previousFeedback && (c.monitorObservation.monitor & MONITOR_RELEASED);
    // An enable's word 7 after a release compares this cycle with the one before it, when both began at
    // least the settle after the word's acknowledgement.
    const uint64_t settle = c.options.wordSevenSettleUs;
    const uint64_t settledUs = settle > UINT64_MAX - lastCommandUs ? UINT64_MAX : lastCommandUs + settle;
    const bool previousSettled = settledAfter(c, settledUs);
    const uint16_t previousStatus = c.statusObservation.statusword;
    const uint8_t fields = observationFields(c);
    const Status checked = checkDecisionCycle(read, target, now, age, lastCommandUs, fields);
    if (!checked) {
        fail(c, ActionOutcome::OBSERVATION_SCOPE, now, checked.msg);
        return;
    }
    if (c.actionKind == ActionKind::STOP && read.source == ReadSource::SDO)
        advanceDecisionCaptures(read, fields, lastCommandUs, c.decisionCapturesUs);
    getDecisionBlock(read, StateBlock::STATUS, target, now, age, c.statusObservation, fields);
    getDecisionBlock(read, StateBlock::MONITORS, target, now, age, c.monitorObservation, fields);
    if (feedback)
        getDecisionBlock(read, StateBlock::FEEDBACK, target, now, age, c.extraObservation, fields);
    c.observationKnown = true;
    ++c.observations; // Distinct external identities per cycle bound this below UINT32_MAX.
    const uint16_t monitor = c.monitorObservation.monitor;
    const bool running = (monitor & MONITOR_RUNNING) != 0;
    const bool alarm = (monitor & MONITOR_ALARM) != 0;
    // A mode select judges its mode in its own case below: the start mode or the requested one.
    const uint8_t expectedMode =
        c.actionKind == ActionKind::STOP          ? c.stopModeRaw
        : enabling(c)                             ? c.enable.evidence.modeRaw
        : c.actionKind == ActionKind::CLEAR_ALARM ? c.incident.modeRaw
        : selectingMode(c)                        ? c.modeSelect.requestedModeRaw
        : releasing(c)                            ? c.release.startModeRaw
                                                  : 1;
    bool outsideScope = c.statusObservation.modeRaw != expectedMode;
    bool done = false;
    bool wantStandstill = false;
    switch (c.actionKind) {
    case ActionKind::STOP: {
        // The measured release in mode 1: on both specimens, 000B from 000F and from 010F left 2100
        // released with 6041 low bits 000 (2026-11-03). A HALT holds torque, so a release stays
        // outside its scope. The release itself stays in monitorObservation for the caller.
        const bool released = (monitor & MONITOR_RELEASED) != 0;
        const bool lowZero = (c.statusObservation.statusword & STATUS_LOW_BITS) == 0;
        // Mode 3 (backlog S18): a QUICK_STOP prepared with standstillObserving, which only one that
        // followed a running report gets. Measured on both specimens, one firmware: 28 ms after 000B
        // from a running run, 2100=0014 and 6041=C050 in mode 3 (trial 1513, node 2, 30 rpm; 1607,
        // node 1, 60 rpm), and later 2100=0015, 6041=C050, 606C 0 and 6064 still (reads 1514, 1608).
        const bool releaseScope = c.kind == StopKind::QUICK_STOP &&
                                  (c.stopModeRaw == 1 || (c.stopModeRaw == 3 && c.standstillObserving));
        outsideScope |= alarm || (released && (!releaseScope || !lowZero));
        // After 000B during a move the same release kept running set (standstillObserving). Two
        // cycles in a row must each read 606C zero, with 6064 unchanged between them.
        const bool latched = c.stopModeRaw == 1 && c.kind == StopKind::QUICK_STOP && running &&
                             released && lowZero;
        const bool still = feedback && previousFeedback && previousVelocity == 0 &&
                           c.extraObservation.actualVelocity == 0 &&
                           c.extraObservation.actualPosition == previousPosition;
        done = !running || (latched && still);
        // A mode 3 release never completes on one report, running set or clear: two released cycles in a
        // row must show that standstill. After 010F (prepareHaltedVelocityQuickStop) the drive reported
        // itself halted and idle before 000B, so a not-running report shows nothing; only the release does.
        if (c.stopModeRaw == 3 && released)
            done = previousReleased && still;
        else if (c.stopModeRaw == 3 && c.standstillObserving && c.predecessorWord == 0x010f)
            done = false;
        if (c.stopModeRaw == 6)
            done = !running && feedback && c.extraObservation.actualVelocity == 0;
        wantStandstill = latched && !c.standstillObserving && ageCoversCycle(c.options, 7);
        break;
    }
    case ActionKind::CLEAR_ALARM:
        if (c.incident.modeRaw == 3) {
            // Mode 3 (project policy, 2026-11-13). No cycle may report a switched-on pattern in 6041
            // bits 0..2: the drive keeps its 60FF target. While the alarm is reported the drive must
            // stay released, running only as the latch the admission read. Measured on node 1 (trial
            // 5323): the first cycle after the 2301 clear read 2100=0001 and 6041=8010, alarm, running
            // and released clear with low bits 000, so once the alarm clears the release may go either
            // way, running may not stay, and 6041's own alarm bits must read clear too. Cycles read no
            // FEEDBACK; nothing here re-reads 606C.
            const uint16_t status = c.statusObservation.statusword;
            outsideScope |= (status & STATUS_LOW_BITS) != 0 ||
                            (alarm ? !(monitor & MONITOR_RELEASED) ||
                                         (running && !(c.incident.monitor & MONITOR_RUNNING))
                                   : running);
            done = !alarm && !(status & STATUS_ALARM_BITS);
        } else {
            outsideScope |= running;
            done = !alarm;
        }
        break;
    case ActionKind::SET_DEVICE_POSITION:
        outsideScope |= running || alarm;
        done = c.extraObservation.actualPosition == 0;
        break;
    case ActionKind::ENABLE:
        if (c.commandCursor == 1 && c.extraObservation.actualVelocity)
            c.enableFault = EnableFaultSignal::WORD_SEVEN_SPEED;
        outsideScope = !enableScopeHolds(c);
        done = (c.statusObservation.statusword & STATUS_LOW_BITS) == ENABLE_LOW_BITS[c.commandCursor] &&
               (c.commandCursor + 1u < commandCount(c) || (monitor & MONITOR_RELEASED) == 0);
        // From a release, word 15 waits until word 7's report holds still: two cycles in a row, each
        // begun at least wordSevenSettleUs after word 7's acknowledgement, each with low bits 011, and the
        // same 6064. Word 15's cycles are then held to that 6064. Trial 2102 sent word 15 after one such
        // cycle (15257), and its report moved on to 15260 in word 15's cycles; whether word 7's pull or
        // word 15 moved it is unknown. On 2026-12-05 (node 1, mode 1) 6064 jumped 41160 to 41241 within
        // 42 ms of word 7's acknowledgement and was back by 839 ms (trial 1341): a 10 ms enable paired
        // two cycles inside that jump, and word 15's rule then ended it. Earlier cycles still meet every
        // scope rule above; they only never count toward the pair.
        if (c.commandCursor == 1 && releasedStart(c.enable))
            done = done && previousSettled && settledAfter(c, settledUs) &&
                   (previousStatus & STATUS_LOW_BITS) == ENABLE_LOW_BITS[1] &&
                   previousPosition == c.extraObservation.actualPosition;
        break;
    case ActionKind::SELECT_MODE:
        // Settled only by the drive's own mode report; 6060 is never read back (D04).
        outsideScope = !modeSelectScopeHolds(c);
        done = c.statusObservation.modeRaw == c.modeSelect.requestedModeRaw;
        break;
    case ActionKind::RELEASE:
        // The mode stays, no alarm appears and running sets only where the admission read it. 606C is
        // recorded, never judged: a release claims nothing about the rotor (trial 5991 read 1711).
        outsideScope |= alarm || (running && !(c.release.startMonitor & MONITOR_RUNNING));
        done = (c.statusObservation.statusword & STATUS_LOW_BITS) == c.release.decision.settleLowBits &&
               (monitor & MONITOR_RELEASED);
        if (done && !outsideScope) {
            c.release.settledVelocity = c.extraObservation.actualVelocity;
            c.release.settledVelocityNonzero = c.extraObservation.actualVelocity != 0;
        }
        break;
    }
    if (outsideScope)
        fail(c, ActionOutcome::OBSERVATION_SCOPE, now,
             c.enableFault == EnableFaultSignal::WORD_SEVEN_SPEED ? "speed reported at enable without a command"
             : movedAfterWordFifteen(c) ? "6064 or 606C changed after word 15 from a release: the drive may be "
                                        "moving to a retained target; stop it"
             : selectingMode(c) && c.statusObservation.modeRaw != c.modeSelect.startModeRaw &&
                     c.statusObservation.modeRaw != c.modeSelect.requestedModeRaw
                 ? "6061 reports neither the start mode nor the requested mode"
                 : "drive report outside this action's supported observation scope");
    else if (done && enabling(c)) {
        if (!anotherStepAvailable && c.commandCursor + 1u < commandCount(c))
            fail(c, ActionOutcome::ITERATION_EXHAUSTED, now, "action service identity exhausted");
        else
            acceptEnableStep(c, now);
    } else if (done && c.actionKind == ActionKind::CLEAR_ALARM) {
        // These reads may consume data, so take them once, after the alarm has cleared.
        if (!anotherStepAvailable) {
            fail(c, ActionOutcome::ITERATION_EXHAUSTED, now, "action service identity exhausted");
        } else {
            c.finalErrorRead = true;
            nextCycle(c, now, now);
        }
    } else if (done) {
        c.state = ActionState::SUCCEEDED;
        c.outcome = ActionOutcome::OBSERVED;
        c.completion = ActionCompletion::OBSERVED;
        c.status = Ok();
    } else if (!anotherStepAvailable) {
        fail(c, ActionOutcome::ITERATION_EXHAUSTED, now, "action service identity exhausted");
    } else {
        const uint64_t remaining = c.deadlineUs - now;
        c.eligibleUs = c.options.observationIntervalUs >= remaining
                           ? c.deadlineUs
                           : now + c.options.observationIntervalUs;
        c.phase = ActionPhase::WAITING;
        c.stepStartedUs = c.eligibleUs;
        // The wider plan starts only with a cycle actually prepared for it, so a retained read
        // always matches observationMask().
        if (c.eligibleUs < c.deadlineUs) {
            c.standstillObserving |= wantStandstill;
            if (!prepareCycle(c, c.eligibleUs)) {
                if (wantStandstill)
                    c.standstillObserving = false; // prepareState left the old read in place.
                fail(c, ActionOutcome::OBSERVATION_SCOPE, now, "action observation could not be prepared");
            }
        }
    }
}
// Every caller has validated; output is disjoint from inputs, and nothing here can fail.
void publishStop(ActionContext& output, const AxisReservation& r,
                 const CANOPEN::SdoCompletion& control, StopKind kind, uint8_t mode, uint32_t operation,
                 uint64_t now, uint64_t deadline, const ActionOptions& options) {
    new (static_cast<void*>(&output)) ActionContext();
    output.reservation = r;
    output.kind = kind;
    output.stopModeRaw = mode;
    output.predecessorWord = controlWord(control.transfer);
    output.predecessorDocumented = mode == 1 && output.predecessorWord == 0x000f;
    output.predecessorBasis = !output.predecessorDocumented ? PredecessorBasis::PROJECT_DECISION
                              : kind == StopKind::QUICK_STOP ? PredecessorBasis::EN86_ZH86_OP86
                                                             : PredecessorBasis::ZH86_OP86;
    output.options = options;
    output.operation = operation;
    output.startedUs = output.servicedUs = output.eligibleUs = output.stepStartedUs = now;
    output.deadlineUs = deadline;
    output.state = ActionState::ACTIVE;
    output.retryClass = RetryClass::NOT_REPEATABLE;
    output.controlEvidence = control;
    // Mode 3 is admitted only on a fresh running report after 000F (validateStop), so a later release
    // at standstill shows that this 000B acted (S18). Escalation follows 010F, which no record covers.
    output.standstillObserving = mode == 3 && kind == StopKind::QUICK_STOP &&
                                 output.predecessorWord == 0x000f && ageCoversCycle(options, 7);
}
Status validateExplicit(const AxisReservation& r, const ReadContext& state, ActionKind kind,
                     uint32_t operation, uint64_t now, uint64_t deadline,
                     const ActionOptions& options) {
    if (!validReservation(r) || !operation || deadline <= now || r.acquiredUs > now ||
        options.service.noDeadline || !validResponseTimeout(options.service.responseTimeoutUs) ||
        options.service.identityWidths != IdentityWidths::DECLARED_U16 ||
        options.service.countWidths != CountWidths::DECLARED_U8 ||
        !options.observationIntervalUs || !options.maximumAgeUs ||
        !ageCoversCycle(options, kind == ActionKind::SET_DEVICE_POSITION ? 7 : 5))
        return error(ActionError::ARGUMENT, "invalid explicit action reservation or budgets");
    ReadWindow status, monitors;
    const uint64_t age = options.maximumAgeUs;
    const bool clear = kind == ActionKind::CLEAR_ALARM;
    if (state.source != ReadSource::SDO || state.state != ReadState::SUCCEEDED || state.uncertain ||
        state.startedUs < r.acquiredUs ||
        !validateStateBlock(state, StateBlock::STATUS, r.target, now, age, status) ||
        !validateStateBlock(state, StateBlock::MONITORS, r.target, now, age, monitors) ||
        status.earliestUs < r.acquiredUs || monitors.earliestUs < r.acquiredUs)
        return error(ActionError::STATE, clear ? "fresh SDO STATUS and MONITORS evidence required"
                                               : "fresh mode 1 not-running SDO evidence required");
    const uint8_t mode = uint8_t(raw(state, StateBlock::STATUS, 1));
    const uint16_t monitor = uint16_t(raw(state, StateBlock::MONITORS, 0));
    const bool running = (monitor & MONITOR_RUNNING) != 0;
    const bool alarmed = (monitor & MONITOR_ALARM) != 0;
    if (clear) {
        // Mode 3 is project policy since 2026-11-13: node 1 raised FF05 in a mode 3 run and then
        // read 2100=001D, which the mode 1 rule refused, and the bench's mode 1 route refuses while
        // 1001 is set, so the alarm had no clear route but a power cycle. EN86/ZH86 p20 name no
        // mode for the resettable class. Mode 3 also needs released: nothing documents what a drive
        // that keeps its 60FF target does after a clear, so only a de-energized one is admitted.
        if ((mode != 1 && mode != 3) || (mode == 1 && running) ||
            (mode == 3 && !(monitor & MONITOR_RELEASED)))
            return error(ActionError::STATE,
                         "mode 1 with running clear, or mode 3 released, required");
        // EN86 p16 names FF05 position deviation and p20 lists a resettable position
        // out-of-tolerance LED class; linking them is an inference (D-26). FF05 only narrows the
        // attempt: 603F may keep an earlier code, so it cannot say the reported alarm is that event.
        ReadWindow errors, history;
        if (!alarmed || !validateStateBlock(state, StateBlock::ERRORS, r.target, now, age, errors) ||
            !validateStateBlock(state, StateBlock::ERROR_HISTORY, r.target, now, age, history) ||
            errors.earliestUs < r.acquiredUs || history.earliestUs < r.acquiredUs ||
            uint16_t(raw(state, StateBlock::ERRORS, 1)) != 0xff05)
            return error(ActionError::STATE,
                         "alarm reported with raw 603F FF05 and error history required; "
                         "the code does not identify the alarm");
        // Running beside the release in mode 3 is the latch a moving stop leaves (2100=0014/0015,
        // trials 1513 and 1607) and the FF05 run left (001D, trials 5199 and 5203). It is admitted
        // only with 606C reading zero in this same read; a read without FEEDBACK cannot show that.
        ReadWindow feedback;
        if (running &&
            (!validateStateBlock(state, StateBlock::FEEDBACK, r.target, now, age, feedback) ||
             feedback.earliestUs < r.acquiredUs || raw(state, StateBlock::FEEDBACK, 1)))
            return error(ActionError::STATE, "mode 3 running report admitted only as the latched "
                                             "release, with fresh 606C zero");
        return Ok();
    }
    if (mode != 1 || running)
        return error(ActionError::STATE, "fresh mode 1 not-running SDO evidence required");
    if (alarmed)
        return error(ActionError::STATE, "counter clear requires no reported alarm");
    ReadWindow feedback;
    if (!validateStateBlock(state, StateBlock::FEEDBACK, r.target, now, age, feedback) ||
        feedback.earliestUs < r.acquiredUs || raw(state, StateBlock::FEEDBACK, 1))
        return error(ActionError::STATE, "counter clear requires fresh 6064 and 606C zero");
    return Ok();
}
void publishExplicit(ActionContext& c, const AxisReservation& r, const ReadContext& state,
                     ActionKind kind, uint32_t operation, uint64_t now, uint64_t deadline,
                     const ActionOptions& options,
                     AlarmClearMethod method = AlarmClearMethod::OBJECT_2301) {
    new (static_cast<void*>(&c)) ActionContext();
    c.reservation = r;
    c.actionKind = kind;
    c.clearMethod = method;
    c.options = options;
    c.operation = operation;
    c.startedUs = c.servicedUs = c.eligibleUs = c.stepStartedUs = now;
    c.deadlineUs = deadline;
    c.state = ActionState::ACTIVE;
    // Both writes are value-1 edges whose repeat behavior is undocumented (Q13, Q14, D-27).
    c.retryClass = RetryClass::NOT_REPEATABLE;
    const uint64_t age = options.maximumAgeUs;
    getStateBlock(state, StateBlock::STATUS, r.target, now, age, c.statusObservation);
    getStateBlock(state, StateBlock::MONITORS, r.target, now, age, c.monitorObservation);
    if (kind != ActionKind::CLEAR_ALARM) {
        // Later cycles replace extraObservation; the baseline keeps what admission saw.
        getStateBlock(state, StateBlock::FEEDBACK, r.target, now, age, c.extraObservation);
        CounterBaseline& b = c.baseline;
        b.present = true;
        b.startPosition = c.extraObservation.actualPosition;
        b.startVelocity = c.extraObservation.actualVelocity;
        b.earliestUs = c.extraObservation.window.earliestUs;
        b.latestUs = c.extraObservation.window.latestUs;
        return;
    }
    getStateBlock(state, StateBlock::ERRORS, r.target, now, age, c.extraObservation);
    // The incident record outlives them: later cycles replace the observations above.
    StateObservation history;
    getStateBlock(state, StateBlock::ERROR_HISTORY, r.target, now, age, history);
    AlarmIncident& i = c.incident;
    i.present = true;
    i.codeLink = AlarmCodeLink::UNRESOLVED;
    i.readOperation = state.operation;
    i.errorRegister = c.extraObservation.errorRegister;
    i.errorCode = c.extraObservation.errorCode;
    i.errorCount = history.errorCount;
    for (unsigned n = 0; n < 4; ++n)
        i.errorHistory[n] = history.errorHistory[n];
    i.monitor = c.monitorObservation.monitor;
    i.logicalInputs = c.monitorObservation.logicalInputs;
    i.logicalOutputs = c.monitorObservation.logicalOutputs;
    i.statusword = c.statusObservation.statusword;
    i.modeRaw = c.statusObservation.modeRaw;
    i.earliestUs = i.latestUs = c.statusObservation.window.earliestUs;
    const ReadWindow* windows[] = {&c.statusObservation.window, &c.monitorObservation.window,
                                   &c.extraObservation.window, &history.window};
    for (const ReadWindow* w : windows) {
        if (w->earliestUs < i.earliestUs)
            i.earliestUs = w->earliestUs;
        if (w->latestUs > i.latestUs)
            i.latestUs = w->latestUs;
    }
}
} // namespace

bool stopOptionsValid(const ActionOptions& options) noexcept {
    return !options.service.noDeadline && validResponseTimeout(options.service.responseTimeoutUs) &&
           options.service.identityWidths == IdentityWidths::DECLARED_U16 &&
           options.service.countWidths == CountWidths::DECLARED_U8 &&
           options.observationIntervalUs && ageCoversCycle(options, 5);
}

// DEC-8: only 000F has documented arrows, and only in the cited manuals. The others rest
// on derived words, allowed because a running move with no stop is worse.
bool stopPredecessorAllowed(uint16_t word, StopKind kind) noexcept {
    switch (word) {
    case 0x000f:
    case 0x001f:
    case 0x005f:
    case 0x003f:
    case 0x007f:
        return true;
    case 0x010f:
        return kind == StopKind::QUICK_STOP;
    default:
        return false;
    }
}

Status validateStop(const ActionContext& output, const AxisReservation& r, const ReadContext& state,
                 const CANOPEN::SdoCompletion& control, StopKind kind, uint32_t operation,
                 uint64_t now, uint64_t deadline, const ActionOptions& options) noexcept {
    if (overlaps(&output, sizeof output, &r, sizeof r) ||
        overlaps(&output, sizeof output, &state, sizeof state) ||
        overlaps(&output, sizeof output, &control, sizeof control) ||
        overlaps(&output, sizeof output, &options, sizeof options))
        return error(ActionError::OVERLAP, "stop preparation overlaps input");
    if (!validReservation(r) || kind > StopKind::QUICK_STOP || !operation || deadline <= now ||
        !stopOptionsValid(options) || r.acquiredUs > now)
        return error(ActionError::ARGUMENT,
                     "invalid stop reservation, selection or caller budgets");
    if (!acknowledgedControlWrite(control, r, now))
        return error(ActionError::STATE, "stop needs the latest acknowledged controlword");
    if (!stopPredecessorAllowed(controlWord(control.transfer), kind))
        return error(ActionError::STATE, kind == StopKind::HALT ? "unsuitable HALT predecessor" :
                                                             "unsuitable QUICK_STOP predecessor");
    const Status report = checkDecisionCycle(state, r.target, now, options.maximumAgeUs,
                                             control.completedUs, DECISION_STOP);
    if (!report)
        return error(ActionError::STATE, report.msg);
    if ((raw(state, StateBlock::STATUS, 0) & 7u) != 7 ||
        (raw(state, StateBlock::MONITORS, 0) & (MONITOR_ALARM | MONITOR_RELEASED)))
        return error(ActionError::STATE, "stop requires enabled state without alarm or release");
    const uint8_t mode = uint8_t(raw(state, StateBlock::STATUS, 1));
    const bool velocity = mode == 3 && controlWord(control.transfer) == 0x000f &&
                          (raw(state, StateBlock::MONITORS, 0) & MONITOR_RUNNING);
    // EN86/ZH86 p15 document the homing bit4 falling edge. 001F -> 000F is a
    // derived whole-word transition, not the position section's normal-stop arrow.
    const bool home = mode == 6 && kind == StopKind::HALT &&
                      controlWord(control.transfer) == 0x001f;
    if (mode != 1 && !velocity && !home)
        return error(ActionError::STATE,
                     "no reviewed stop transition for this mode and predecessor");
    return Ok();
}

Status prepareStop(ActionContext& output, const AxisReservation& r, const ReadContext& state,
                   const CANOPEN::SdoCompletion& control, StopKind kind, uint32_t operation,
                   uint64_t now, uint64_t deadline, const ActionOptions& options) noexcept {
    const Status s = validateStop(output, r, state, control, kind, operation, now, deadline, options);
    if (!s)
        return s;
    publishStop(output, r, control, kind, uint8_t(raw(state, StateBlock::STATUS, 1)),
                operation, now, deadline, options);
    getDecisionBlock(state, StateBlock::STATUS, r.target, now, options.maximumAgeUs, output.statusObservation, DECISION_STOP);
    getDecisionBlock(state, StateBlock::MONITORS, r.target, now, options.maximumAgeUs, output.monitorObservation, DECISION_STOP);
    return Ok();
}

Status validateEscalation(const ActionContext& output, const ActionContext& running, uint32_t operation,
                       uint64_t now, uint64_t deadline, const ActionOptions& options) noexcept {
    if (overlaps(&output, sizeof output, &running, sizeof running) ||
        overlaps(&output, sizeof output, &options, sizeof options))
        return error(ActionError::OVERLAP, "stop escalation overlaps input");
    if (!validReservation(running.reservation) || !operation || deadline <= now ||
        !stopOptionsValid(options) || running.reservation.acquiredUs > now)
        return error(ActionError::ARGUMENT, "invalid escalation reservation or budgets");
    const CANOPEN::SdoCompletion& control = running.commandHistory[0]; // A stop has one command.
    const StateObservation& status = running.statusObservation;
    const StateObservation& monitors = running.monitorObservation;
    // A withdrawn read also withdraws the cycle before it, which came down the same route.
    if (running.actionKind != ActionKind::STOP || running.kind != StopKind::HALT ||
        (running.stopModeRaw != 1 && running.stopModeRaw != 3) ||
        running.read.invalidated || !(running.commandEvidenceMask & 1u) || running.execution != ActionExecution::ACKNOWLEDGED ||
        !running.observationKnown || !controlEvidence(control, running.reservation, StopKind::QUICK_STOP, now) ||
        controlWord(control.transfer) != 0x010f || !fresh(status, now, options.maximumAgeUs) ||
        !fresh(monitors, now, options.maximumAgeUs) || !after(status, control.completedUs) ||
        !after(monitors, control.completedUs) || status.modeRaw != running.stopModeRaw ||
        (running.stopModeRaw == 3 && !(monitors.monitor & MONITOR_RUNNING)) ||
        (status.statusword & 7u) != 7 || (monitors.monitor & (MONITOR_ALARM | MONITOR_RELEASED)))
        return error(ActionError::STATE, "acknowledged HALT and a fresh later cycle required");
    return Ok();
}

Status advanceAction(ActionContext& c, const ReadContext& read, const AxisReservation& live,
                     const ReadTarget& target, uint64_t now) noexcept {
    const Status status = current(c, live, target, now);
    if (!status)
        return status;
    if (overlaps(&c, sizeof c, &read, sizeof read) || overlaps(&c, sizeof c, &live, sizeof live) ||
        overlaps(&c, sizeof c, &target, sizeof target))
        return error(ActionError::OVERLAP, "stop observation overlaps operation");
    if (c.actionKind != ActionKind::STOP || c.state != ActionState::ACTIVE ||
        (c.phase != ActionPhase::WAITING && c.phase != ActionPhase::OBSERVING) ||
        c.read.cursor || c.withdrawal != ActionOutcome::NONE || now < c.eligibleUs || now >= c.deadlineUs ||
        read.source != ReadSource::TPDO_DECISION || read.operation != c.operation)
        return error(ActionError::STATE, "no eligible stop TPDO observation");
    const uint8_t fields = observationFields(c);
    const uint64_t after = c.commandHistory[c.commandCursor].completedUs;
    const Status checked = checkDecisionCycle(read, target, now, c.options.maximumAgeUs, after, fields);
    if (!checked)
        return checked;
    if (!advanceDecisionCaptures(read, fields, after, c.decisionCapturesUs))
        return error(ActionError::CORRELATION, "stop TPDO components must all advance");
    const bool anotherStep = c.step < UINT32_MAX;
    if (anotherStep)
        ++c.step;
    c.phase = ActionPhase::OBSERVING;
    c.servicedUs = c.stepStartedUs = now;
    finishCycle(c, read, now, anotherStep);
    return Ok();
}

Status prepareEscalation(ActionContext& output, const ActionContext& running, uint32_t operation,
                         uint64_t now, uint64_t deadline, const ActionOptions& options) noexcept {
    const Status s = validateEscalation(output, running, operation, now, deadline, options);
    if (!s)
        return s;
    publishStop(output, running.reservation, running.commandHistory[0], StopKind::QUICK_STOP,
                running.stopModeRaw, operation, now, deadline, options);
    output.statusObservation = running.statusObservation;
    output.monitorObservation = running.monitorObservation;
    return Ok();
}

void resetAction(ActionContext& c) noexcept {
    new (static_cast<void*>(&c)) ActionContext();
}

namespace {
// The prompt 57 identity rule of enable, mode select and release: the product fields refuse, a firmware
// difference only flags. The reference is the identity the operation's record was made on: the measured
// specimens' identity, on which every built-in enable record, mode write and release row was made, or a
// loaded enable record's own (EnableEvidence::recordIdentity, prompt 58).
// The application's own MEASURED reference (ActionOptions::identityReference) also admits; a documented
// match alone never does.
Status actionIdentity(const AxisReservation& r, const IdentityObservation& identity, const ActionOptions& options,
                      const IdentityValues& expected, uint64_t now, IdentityCheck& check, const char* missing) {
    if (!checkIdentity(check, identity, r.target, expected, IdentityBasis::MEASURED, options.identityReference,
                       now))
        return Status(Err::UNSUPPORTED, static_cast<int32_t>(ActionError::TARGET), missing);
    if (check.outcome != IdentityOutcome::CONFIRMED)
        return Status(Err::UNSUPPORTED, static_cast<int32_t>(ActionError::TARGET),
                      "identity product fields (1000, 1018:01, 1018:02, 2000) differ from the measured "
                      "CL86-C identity and from the application's reference");
    return Ok();
}
// The enable's reference: a loaded record's identity under MEASURED, else the built-in record's.
IdentityValues enableReference(const EnableEvidence& evidence) {
    return evidence.gate == EnableGate::MEASURED && evidence.recordIdentity.present ? evidence.recordIdentity.values
                                                                                    : measuredIdentity();
}
Status enableIdentity(const AxisReservation& r, const IdentityObservation& identity, const EnableEvidence& evidence,
                      const ActionOptions& options, uint64_t now, IdentityCheck& check) {
    return actionIdentity(r, identity, options, enableReference(evidence), now, check,
                          "enable needs a current identity read of this boot");
}
// An answer that sends nothing (already selected, already released) records a current identity's
// comparison and needs none: any other observation leaves the record NONE.
IdentityCheck recordedIdentity(const AxisReservation& r, const IdentityObservation& identity,
                               const ActionOptions& options, const IdentityValues& expected, uint64_t now) {
    IdentityCheck check;
    if (!checkIdentity(check, identity, r.target, expected, IdentityBasis::MEASURED, options.identityReference,
                       now))
        return IdentityCheck();
    return check;
}
} // namespace

bool alreadyEnabled(const AxisReservation& r, const ReadContext& state, const EnableEvidence& evidence,
                    const CANOPEN::SdoCompletion* control, uint64_t now) noexcept {
    // The drive was enabled through the caller's own last word, and nothing replaced it since; the fresh
    // report still reads the enabled pattern, which the power-up report shares (fix round c).
    return evidence.gate == EnableGate::MEASURED && control && Detail::acknowledgedControlWrite(*control, r, now) &&
           state.startedUs >= control->completedUs && Detail::controlWord(control->transfer) == 0x000f &&
           evidence.start != EnableStart::RELEASED &&
           startClass(uint16_t(raw(state, StateBlock::MONITORS, 0)), uint16_t(raw(state, StateBlock::STATUS, 0))) ==
               EnableStart::POWER_UP;
}
Status validateEnable(const ActionContext& output, const AxisReservation& r, const ReadContext& state,
                      const IdentityObservation& identity, const EnableEvidence& evidence,
                      uint32_t operation, uint64_t now, uint64_t deadline,
                      const ActionOptions& options, const CANOPEN::SdoCompletion* control) noexcept {
    if ((control && overlaps(&output, sizeof output, control, sizeof *control)) ||
        overlaps(&output, sizeof output, &r, sizeof r) ||
        overlaps(&output, sizeof output, &state, sizeof state) ||
        overlaps(&output, sizeof output, &identity, sizeof identity) ||
        overlaps(&output, sizeof output, &evidence, sizeof evidence) ||
        overlaps(&output, sizeof output, &options, sizeof options))
        return error(ActionError::OVERLAP, "enable preparation overlaps input");
    if (options.wordSevenRelease.enabled && options.wordSevenRelease.word != 0 && options.wordSevenRelease.word != 6)
        return error(ActionError::ARGUMENT, "a word-seven release experiment writes 0x0000 or 0x0006 only");
    if (evidence.gate == EnableGate::CLOSED)
        return Status(Err::UNSUPPORTED, static_cast<int32_t>(ActionError::STATE),
                      "enable is gated: not qualified and no pending-motion rule is known");
    // MEASURED (prompt 57): the regular mode 1 enable, whose start is the fresh report alone.
    const bool measured = evidence.gate == EnableGate::MEASURED;
    if (evidence.gate > EnableGate::MEASURED || evidence.start > EnableStart::POWER_UP ||
        evidence.powerUpShaft > ShaftObservation::HOLDING || (!measured && !evidence.trial) ||
        (!measured && evidence.start == EnableStart::POWER_UP) ||
        (evidence.modeRaw != 1 && evidence.modeRaw != 6) || !validReservation(r) || !operation ||
        deadline <= now || r.acquiredUs > now || !stopOptionsValid(options) ||
        !ageCoversCycle(options, 9))
        return error(ActionError::ARGUMENT, "invalid enable trial, start, reservation or budgets");
    if (measured && evidence.modeRaw != 1)
        return Status(Err::UNSUPPORTED, static_cast<int32_t>(ActionError::STATE),
                      "a measured enable is mode 1 only; mode 6 needs ATTENDED_EXPERIMENT and its own "
                      "evidence");
    // Room for three intervals and every scheduled service at full budget. Each term is bounded
    // first, so nothing here can wrap.
    const uint64_t interval = options.commandIntervalUs;
    const uint64_t span = deadline - now;
    const uint64_t services =
        ENABLE_SERVICE_STEPS *
        serviceBudgetUs(options.service.responseTimeoutUs);
    if (interval < ENABLE_WORD_INTERVAL_US || interval > span / 3 || span - 3 * interval <= services)
        return error(ActionError::ARGUMENT,
                     "enable deadline does not cover three intervals and every scheduled service");
    // After a released start word 15 also waits out word 7's settle, so the room left must exceed it.
    // Judged last under either gate, so that a wrong start report names itself first; under MEASURED
    // only the report shows the start.
    const bool settleCovered = span - 3 * interval - services > options.wordSevenSettleUs;
    const char* const settleMessage =
        "enable deadline does not cover three intervals, word 7's settle and every scheduled service";
    // A measured enable is bound to no trial, so the attended trial's binding and expiry are not asked.
    if (!measured && !sameReservation(evidence.reservation, r))
        return error(ActionError::TARGET, "enable evidence was reviewed for another reservation");
    if (!measured && now >= evidence.expiresUs)
        return error(ActionError::TIME, "enable evidence has expired");
    if (evidence.operation != operation)
        return error(ActionError::STATE, "enable evidence names another operation");
    if (!measured && (evidence.start == EnableStart::UNKNOWN || !evidence.reviewed))
        return error(ActionError::STATE, "enable needs the caller's start record and exact reviewed values");
    // Reject the whole request. Falling through to word 6 on an old report can drop holding torque.
    if (measured && control && (!Detail::acknowledgedControlWrite(*control, r, now) ||
                                state.startedUs < control->completedUs))
        return error(ActionError::STATE, "enable needs state acquired after the latest acknowledged controlword");
    const bool fromRelease = !measured && evidence.start == EnableStart::RELEASED;
    if (fromRelease && evidence.modeRaw != 1)
        return error(ActionError::STATE, "a released enable is mode 1 only");
    const uint64_t age = options.maximumAgeUs;
    ReadWindow window;
    const StateBlock blocks[] = {StateBlock::ERRORS, StateBlock::MONITORS, StateBlock::STATUS,
                                 StateBlock::FEEDBACK};
    if (state.source != ReadSource::SDO || state.state != ReadState::SUCCEEDED || state.uncertain ||
        state.startedUs < r.acquiredUs)
        return error(ActionError::STATE, "enable needs a complete SDO state read under this reservation");
    for (StateBlock block : blocks) {
        if (!validateStateBlock(state, block, r.target, now, age, window) ||
            window.earliestUs < r.acquiredUs)
            return error(ActionError::STATE, "enable needs fresh ERRORS, MONITORS, STATUS and FEEDBACK");
    }
    const uint8_t mode = uint8_t(raw(state, StateBlock::STATUS, 1));
    if (mode != evidence.modeRaw)
        return error(ActionError::STATE, "enable mode differs from the explicitly reviewed mode");
    if (mode == 6 && !evidence.homingEnableQualified)
        return Status(Err::UNSUPPORTED, static_cast<int32_t>(ActionError::STATE),
                      "mode6 enable needs its own selected-firmware evidence");
    const uint16_t monitor = uint16_t(raw(state, StateBlock::MONITORS, 0));
    const uint16_t statusword = uint16_t(raw(state, StateBlock::STATUS, 0));
    if (raw(state, StateBlock::ERRORS, 0) || raw(state, StateBlock::ERRORS, 1))
        return error(ActionError::STATE, "enable needs 1001 and 603F zero");
    if (raw(state, StateBlock::FEEDBACK, 1))
        return error(ActionError::STATE, "enable needs 606C zero");
    // Already enabled: answered with nothing sent, so, as an already selected mode, without an identity.
    if (alreadyEnabled(r, state, evidence, control, now))
        return Ok();
    // After every state check, so that a stale or wrong report names itself first.
    IdentityCheck check;
    const Status checked = enableIdentity(r, identity, evidence, options, now, check);
    if (!checked)
        return checked;
    if (measured) {
        // The fresh report alone decides; a caller's named start only narrows it.
        const EnableStart start = startClass(monitor, statusword);
        if (start == EnableStart::UNKNOWN)
            return error(ActionError::STATE, "enable start report is neither the measured power-up report "
                                             "nor the released standstill");
        const bool wantsReleased = evidence.start == EnableStart::RELEASED;
        const bool wantsPowerUp = evidence.start == EnableStart::POWER_UP ||
                                  evidence.start == EnableStart::NO_MOTION_WRITE_RECORDED;
        if ((wantsReleased && start != EnableStart::RELEASED) ||
            (wantsPowerUp && start != EnableStart::POWER_UP))
            return error(ActionError::STATE, "the fresh report shows another enable start than the one named");
        if (start == EnableStart::RELEASED && !settleCovered)
            return error(ActionError::ARGUMENT, settleMessage);
        return Ok();
    }
    constexpr uint16_t ignored = MONITOR_RELEASED | MONITOR_HOMING_COMPLETE;
    // A released standstill may hold the in-place bit either way, and running latched beside the release,
    // as a quick stop during a mode 1 move leaves it (2100=0014, trial 2109; 0015, trial 1924).
    // Alarm, both soft limits and every undocumented bit stay clear.
    const uint16_t allowed = mode == 6     ? uint16_t(ignored | MONITOR_POSITION_COMPLETE)
                             : fromRelease ? uint16_t(ignored | MONITOR_POSITION_COMPLETE | MONITOR_RUNNING)
                                           : ignored;
    if ((monitor & uint16_t(~allowed)) != (mode == 6 || fromRelease ? 0 : MONITOR_POSITION_COMPLETE))
        return error(ActionError::STATE, "enable monitor is outside the reviewed stationary scope");
    if (mode == 6 && (!(monitor & MONITOR_RELEASED) ||
                      (raw(state, StateBlock::STATUS, 0) & STATUS_LOW_BITS) == STATUS_LOW_BITS))
        return error(ActionError::STATE, "mode6 enable requires a non-enabled released start");
    // The released standstill: 2100 released, and 6041 bits 0..6 the pattern of every measured release,
    // 0x50 (low bits 000), or 0x31, the report word 6 leaves; bits 14 and 15 as reported.
    if (fromRelease && startClass(monitor, statusword) != EnableStart::RELEASED)
        return error(ActionError::STATE,
                     "a released enable needs 2100 released and 6041 bits 0..6 0x50 or 0x31");
    if (statusword != evidence.reviewedStatusword)
        return error(ActionError::STATE, "6041 differs from the reviewed word");
    // The manual pairs 111 with an enabled drive, and 2100 then reads enabled. Both specimens report
    // that at power-up, so word 6 may remove holding torque: only an attendant can say what is there.
    if ((statusword & STATUS_LOW_BITS) == STATUS_LOW_BITS && !(monitor & MONITOR_RELEASED) &&
        evidence.powerUpShaft == ShaftObservation::NONE)
        return error(ActionError::STATE,
                     "start report reads as enabled: an attended power-up shaft observation is required");
    if (fromRelease && !settleCovered)
        return error(ActionError::ARGUMENT, settleMessage);
    return Ok();
}

Status prepareEnable(ActionContext& output, const AxisReservation& r, const ReadContext& state,
                     const IdentityObservation& identity, const EnableEvidence& evidence,
                     uint32_t operation, uint64_t now, uint64_t deadline,
                     const ActionOptions& options, const CANOPEN::SdoCompletion* control) noexcept {
    const Status s =
        validateEnable(output, r, state, identity, evidence, operation, now, deadline, options, control);
    if (!s)
        return s;
    const bool answered = alreadyEnabled(r, state, evidence, control, now);
    IdentityCheck check;
    if (answered)
        check = recordedIdentity(r, identity, options, enableReference(evidence), now);
    else
        enableIdentity(r, identity, evidence, options, now, check); // Validated above, so this cannot refuse.
    new (static_cast<void*>(&output)) ActionContext();
    output.reservation = r;
    output.actionKind = ActionKind::ENABLE;
    output.options = options;
    output.operation = operation;
    output.startedUs = output.servicedUs = output.eligibleUs = output.stepStartedUs = now;
    output.deadlineUs = deadline;
    output.state = ActionState::ACTIVE;
    output.retryClass = RetryClass::MOTION_LIKE;
    output.phase = ActionPhase::TARGETS;
    const uint64_t age = options.maximumAgeUs;
    getStateBlock(state, StateBlock::STATUS, r.target, now, age, output.statusObservation);
    getStateBlock(state, StateBlock::MONITORS, r.target, now, age, output.monitorObservation);
    getStateBlock(state, StateBlock::FEEDBACK, r.target, now, age, output.extraObservation);
    EnableRecord& record = output.enable;
    record.evidence = evidence;
    record.identity = check;
    // MEASURED: the class the fresh report showed, which validateEnable proved is a measured start.
    record.start = evidence.gate == EnableGate::MEASURED
                       ? startClass(output.monitorObservation.monitor, output.statusObservation.statusword)
                       : evidence.start;
    record.startStatusword = output.statusObservation.statusword;
    record.startMonitor = output.monitorObservation.monitor;
    record.startPosition = output.extraObservation.actualPosition;
    if (answered) {
        // Already enabled: terminal from the report alone; nothing is ever yielded or sent.
        record.alreadyEnabled = true;
        output.phase = ActionPhase::COMMAND;
        output.state = ActionState::SUCCEEDED;
        output.outcome = ActionOutcome::OBSERVED;
        output.completion = ActionCompletion::OBSERVED;
        output.status = Ok();
    }
    return Ok();
}

Status prepareModeSelect(ActionContext& output, const AxisReservation& r, const ReadContext& state,
                         const IdentityObservation& identity, uint8_t modeRaw, uint32_t operation,
                         uint64_t now, uint64_t deadline, const ActionOptions& options) noexcept {
    if (overlaps(&output, sizeof output, &r, sizeof r) ||
        overlaps(&output, sizeof output, &state, sizeof state) ||
        overlaps(&output, sizeof output, &identity, sizeof identity) ||
        overlaps(&output, sizeof output, &options, sizeof options))
        return error(ActionError::OVERLAP, "mode select preparation overlaps input");
    if (!documentedMode(modeRaw))
        return Status(Err::UNSUPPORTED, static_cast<int32_t>(ActionError::ARGUMENT),
                      "only the documented modes 1, 3 and 6 are selected; other codes belong to the "
                      "D17 probe");
    if (!validReservation(r) || !operation || deadline <= now || r.acquiredUs > now ||
        !stopOptionsValid(options) || !ageCoversCycle(options, 7))
        return error(ActionError::ARGUMENT, "invalid mode select reservation or budgets");
    const uint64_t age = options.maximumAgeUs;
    if (state.source != ReadSource::SDO || state.state != ReadState::SUCCEEDED || state.uncertain ||
        state.startedUs < r.acquiredUs)
        return error(ActionError::STATE,
                     "mode select needs a complete SDO state read under this reservation");
    const StateBlock blocks[] = {StateBlock::ERRORS, StateBlock::MONITORS, StateBlock::STATUS,
                                 StateBlock::FEEDBACK};
    ReadWindow window;
    for (StateBlock block : blocks)
        if (!validateStateBlock(state, block, r.target, now, age, window) ||
            window.earliestUs < r.acquiredUs)
            return error(ActionError::STATE,
                         "mode select needs fresh ERRORS, MONITORS, STATUS and FEEDBACK");
    const uint8_t mode = uint8_t(raw(state, StateBlock::STATUS, 1));
    const uint16_t statusword = uint16_t(raw(state, StateBlock::STATUS, 0));
    const uint16_t monitor = uint16_t(raw(state, StateBlock::MONITORS, 0));
    if (raw(state, StateBlock::ERRORS, 0) || raw(state, StateBlock::ERRORS, 1) || (monitor & MONITOR_ALARM))
        return error(ActionError::STATE, "mode select needs 2100 alarm, 1001 and 603F clear");
    if (raw(state, StateBlock::FEEDBACK, 1))
        return error(ActionError::STATE, "mode select needs 606C zero");
    // The drive's own not-enabled report, any mode to any documented mode: the released standstill, with 2100
    // running only in the exact latch a moving quick stop leaves, and 606C zero in this same read.
    const bool notEnabled = modeSelectNotEnabled(monitor, statusword);
    // The measured exception: 6060=1 from the power-up report, which reads as the enabled pattern.
    const bool powerUp = mode == 0 && statusword == POWER_UP_STATUSWORD && monitor == POWER_UP_MONITOR;
    if (powerUp && modeRaw != 1)
        return error(ActionError::STATE, "from the power-up report only mode 1 was measured");
    if (!notEnabled && !powerUp)
        return error(ActionError::STATE,
                     (statusword & STATUS_LOW_BITS) == STATUS_LOW_BITS && !(monitor & MONITOR_RELEASED)
                         ? "the drive reports itself enabled: no mode change while enabled (Q11)"
                         : "mode select needs the released standstill (2100 released beside in place only, "
                           "6041 bits 0..6 0x50 or 0x31; running only as the quick-stop latch 0014/0015 with "
                           "4050/C050) or the power-up report");
    // After every state check, as enable's, so that a stale or wrong report names itself first. An
    // already selected mode sends nothing, so it is answered without a current identity.
    IdentityCheck check;
    if (mode != modeRaw) {
        const Status checked = actionIdentity(r, identity, options, measuredIdentity(), now, check,
                                              "mode select needs a current identity read of this boot");
        if (!checked)
            return checked;
    } else {
        check = recordedIdentity(r, identity, options, measuredIdentity(), now);
    }
    new (static_cast<void*>(&output)) ActionContext();
    output.reservation = r;
    output.actionKind = ActionKind::SELECT_MODE;
    output.options = options;
    output.operation = operation;
    output.startedUs = output.servicedUs = output.eligibleUs = output.stepStartedUs = now;
    output.deadlineUs = deadline;
    output.state = ActionState::ACTIVE;
    // 6060 cannot be read back, and what a mode change does beyond 6061 is undocumented (Q11).
    output.retryClass = RetryClass::NOT_REPEATABLE;
    getStateBlock(state, StateBlock::STATUS, r.target, now, age, output.statusObservation);
    getStateBlock(state, StateBlock::MONITORS, r.target, now, age, output.monitorObservation);
    getStateBlock(state, StateBlock::FEEDBACK, r.target, now, age, output.extraObservation);
    ModeSelectRecord& record = output.modeSelect;
    record.start = notEnabled ? ModeSelectStart::NOT_ENABLED : ModeSelectStart::POWER_UP;
    record.requestedModeRaw = modeRaw;
    record.startModeRaw = mode;
    record.startStatusword = statusword;
    record.startMonitor = monitor;
    record.startPosition = output.extraObservation.actualPosition;
    record.identity = check;
    // Already selected: the fresh 6061 of a drive that reports itself not enabled is the requested mode
    // (the power-up report reads mode 0, which is never requested). Nothing to write, and nothing is sent.
    if (mode == modeRaw) {
        record.alreadySelected = true;
        output.state = ActionState::SUCCEEDED;
        output.outcome = ActionOutcome::OBSERVED;
        output.completion = ActionCompletion::OBSERVED;
        output.status = Ok();
    }
    return Ok();
}

Status classifyRelease(const ReleaseReport& report, const ReleaseExperiment& experiment,
                       ReleaseDecision& output) noexcept {
    if (overlaps(&output, sizeof output, &report, sizeof report) ||
        overlaps(&output, sizeof output, &experiment, sizeof experiment))
        return error(ActionError::OVERLAP, "release classification overlaps input");
    // Only 0x0000 and 0x0006: never 0x0080 outside its row, never a word with bits 0..2 all set.
    if (experiment.enabled && experiment.word != 0 && experiment.word != 0x0006)
        return error(ActionError::ARGUMENT, "a release experiment writes 0x0000 or 0x0006 only");
    ReleaseDecision d;
    const uint16_t low = uint16_t(report.statusword & STATUS_LOW_BITS);
    const bool released = (report.monitor & MONITOR_RELEASED) != 0;
    d.running = (report.monitor & MONITOR_RUNNING) != 0;
    d.velocityNonzero = report.velocity != 0;
    d.alarm = (report.monitor & MONITOR_ALARM) != 0;
    d.fault = report.errorRegister || report.errorCode;
    d.statusAlarm = (report.statusword & STATUS_ALARM_BITS) != 0;
    // Row 4 first, whatever the running bit or an alarm (lead decisions of b3): nothing is sent, so nothing
    // is risked, and the decision reports what the report showed.
    if (released && low <= 1) {
        d.row = ReleaseRow::ALREADY_RELEASED;
        output = d;
        return Ok();
    }
    // 6041 bit 3 or 7 is an alarm as the 2100 bit is (fix round c): never a measured row, never an experiment.
    const bool alarm = d.alarm || d.fault || d.statusAlarm;
    const bool clean = !alarm && !d.velocityNonzero && report.monitor == RELEASE_ROW_MONITOR;
    const bool openLoop = report.loopKnown && report.loopModeRaw == uint16_t(LoopMode::OPEN_LOOP);
    const ReleaseTableRow* match = nullptr;
    bool otherMode = false, otherLoop = false;
    for (const ReleaseTableRow& row : RELEASE_TABLE) {
        if (!clean || low != row.lowBits)
            continue;
        if (report.modeRaw != row.modeRaw)
            otherMode = true;
        else if (row.openLoop && !openLoop)
            otherLoop = true;
        else
            match = &row;
    }
    d.refusal = match              ? ReleaseRefusal::NONE
                : alarm            ? ReleaseRefusal::ALARM
                : d.running        ? ReleaseRefusal::RUNNING
                : released         ? ReleaseRefusal::RELEASED
                : d.velocityNonzero ? ReleaseRefusal::MOVING
                : otherLoop        ? ReleaseRefusal::LOOP
                : otherMode        ? ReleaseRefusal::MODE
                                   : ReleaseRefusal::PATTERN;
    const bool overridable = d.refusal == ReleaseRefusal::MOVING || d.refusal == ReleaseRefusal::MODE ||
                             d.refusal == ReleaseRefusal::LOOP || d.refusal == ReleaseRefusal::PATTERN;
    if (match && (!experiment.enabled || experiment.word == match->word)) {
        d.row = match->row;
        d.send = true;
        d.word = match->word;
        d.settleLowBits = match->settleLowBits;
    } else if (experiment.enabled && (match || overridable)) {
        // Unmeasured: another word from a measured row's report, or a word from a report outside the rows.
        d.row = ReleaseRow::EXPERIMENT;
        d.send = true;
        d.word = experiment.word;
        d.settleLowBits = experimentLowBits(experiment.word);
    } else {
        d.row = ReleaseRow::REFUSED;
    }
    output = d;
    return Ok();
}

Status prepareRelease(ActionContext& output, const AxisReservation& r, const ReadContext& state,
                      const IdentityObservation& identity, const ControlObservation* loop,
                      const ReleaseExperiment& experiment, uint32_t operation, uint64_t now, uint64_t deadline,
                      const ActionOptions& options, const ReadContext* supplementalErrors,
                      const CANOPEN::SdoCompletion* selector) noexcept {
    if (overlaps(&output, sizeof output, &r, sizeof r) ||
        overlaps(&output, sizeof output, &state, sizeof state) ||
        overlaps(&output, sizeof output, &identity, sizeof identity) ||
        (supplementalErrors && overlaps(&output, sizeof output, supplementalErrors, sizeof *supplementalErrors)) ||
        (selector && overlaps(&output, sizeof output, selector, sizeof *selector)) ||
        (loop && overlaps(&output, sizeof output, loop, sizeof *loop)) ||
        overlaps(&output, sizeof output, &experiment, sizeof experiment) ||
        overlaps(&output, sizeof output, &options, sizeof options))
        return error(ActionError::OVERLAP, "release preparation overlaps input");
    if (experiment.enabled && experiment.word != 0 && experiment.word != 0x0006)
        return error(ActionError::ARGUMENT, "a release experiment writes 0x0000 or 0x0006 only");
    if (!validReservation(r) || !operation || deadline <= now || r.acquiredUs > now ||
        !stopOptionsValid(options) || !ageCoversCycle(options, 7))
        return error(ActionError::ARGUMENT, "invalid release reservation or budgets");
    const uint64_t age = options.maximumAgeUs;
    if (state.source != ReadSource::SDO || state.state != ReadState::SUCCEEDED || state.uncertain ||
        state.startedUs < r.acquiredUs)
        return error(ActionError::STATE, "release needs a complete SDO state read under this reservation");
    const StateBlock blocks[] = {StateBlock::ERRORS, StateBlock::MONITORS, StateBlock::STATUS,
                                 StateBlock::FEEDBACK};
    const ReadContext& errors = supplementalErrors ? *supplementalErrors : state;
    if (supplementalErrors &&
        ((state.blockMask & (1u << unsigned(StateBlock::ERRORS))) ||
         errors.source != ReadSource::SDO || errors.state != ReadState::SUCCEEDED || errors.uncertain ||
         errors.startedUs < state.servicedUs))
        return error(ActionError::STATE, "release supplement must follow the cycle missing ERRORS");
    ReadWindow window;
    for (StateBlock block : blocks)
        if (!validateStateBlock(block == StateBlock::ERRORS ? errors : state, block, r.target, now, age, window) ||
            window.earliestUs < r.acquiredUs)
            return error(ActionError::STATE, "release needs fresh ERRORS, MONITORS, STATUS and FEEDBACK");
    if (loop && (!sameTarget(loop->target, r.target) || loop->window.earliestUs < r.acquiredUs ||
                 loop->window.earliestUs > now || now - loop->window.earliestUs > age ||
                 loop->window.latestUs > now))
        return error(ActionError::STATE, "the 2500 read is not fresh under this reservation");
    if (selector) {
        const CANOPEN::SdoTransfer& t = selector->transfer;
        ReadTarget source;
        source.channel = t.channel;
        source.nodeGeneration = selector->nodeGeneration;
        if (loop || !sameTarget(source, r.target) || t.direction != CANOPEN::SdoDirection::UPLOAD ||
            t.index != OBJECT_2500_00.index || t.subindex || t.size != 2 ||
            t.uploadSize != CANOPEN::SdoUploadSize::EXACT || selector->outcome != CANOPEN::SdoOutcome::SUCCESS ||
            !CANOPEN::checkUploadTerminal(*selector, 2) || selector->admittedUs < state.servicedUs ||
            selector->admittedUs > selector->completedUs || selector->completedUs > now ||
            now - selector->admittedUs > age)
            return error(ActionError::STATE, "release needs a fresh successful 2500 upload after the state cycle");
    }
    ReleaseReport report;
    report.modeRaw = uint8_t(raw(state, StateBlock::STATUS, 1));
    report.statusword = uint16_t(raw(state, StateBlock::STATUS, 0));
    report.monitor = uint16_t(raw(state, StateBlock::MONITORS, 0));
    report.errorRegister = uint8_t(raw(errors, StateBlock::ERRORS, 0));
    report.errorCode = uint16_t(raw(errors, StateBlock::ERRORS, 1));
    report.velocity = signed32(raw(state, StateBlock::FEEDBACK, 1));
    report.loopKnown = loop || selector;
    report.loopModeRaw = selector ? uint16_t(selector->data[0] | uint16_t(selector->data[1]) << 8)
                                  : loop ? loop->loopModeRaw : 0;
    ReleaseDecision decision;
    classifyRelease(report, experiment, decision); // The experiment word was checked above.
    if (decision.row == ReleaseRow::REFUSED) {
        const char* const reasons[] = {
            "release refused",
            ("release refused: an alarm (2100 bit 3, 6041 bit 3 or 7) or a fault code is reported; use the alarm "
             "clear"),
            "release refused: 2100 reports running; a moving drive needs a stop",
            "release refused: 2100 released beside 6041 low bits other than 000 and 001, an unmeasured report",
            "release refused: 606C is nonzero with 2100 running clear (S21); only an experiment may send",
            "release refused: a measured row's report in another mode; only an experiment may send",
            "release refused: row 2 needs a fresh 2500=1 (open loop); only an experiment may send",
            "release refused: no measured row matches this report; only an experiment may send"};
        return error(ActionError::STATE, reasons[unsigned(decision.refusal)]);
    }
    // Once the table chose a word, as enable's after its state checks; row 4 sends nothing, so it is
    // answered without a current identity. classifyRelease stays pure: the identity is this call's.
    IdentityCheck check;
    if (decision.send) {
        const Status checked = actionIdentity(r, identity, options, measuredIdentity(), now, check,
                                              "release needs a current identity read of this boot");
        if (!checked)
            return checked;
    } else {
        check = recordedIdentity(r, identity, options, measuredIdentity(), now);
    }
    new (static_cast<void*>(&output)) ActionContext();
    output.reservation = r;
    output.actionKind = ActionKind::RELEASE;
    output.options = options;
    output.operation = operation;
    output.startedUs = output.servicedUs = output.eligibleUs = output.stepStartedUs = now;
    output.deadlineUs = deadline;
    output.state = ActionState::ACTIVE;
    // A 6040 word that may change the drive's state machine; a new release is new intent.
    output.retryClass = RetryClass::NOT_REPEATABLE;
    getStateBlock(state, StateBlock::STATUS, r.target, now, age, output.statusObservation);
    getStateBlock(state, StateBlock::MONITORS, r.target, now, age, output.monitorObservation);
    getStateBlock(state, StateBlock::FEEDBACK, r.target, now, age, output.extraObservation);
    ReleaseRecord& record = output.release;
    record.decision = decision;
    record.startModeRaw = report.modeRaw;
    record.startStatusword = report.statusword;
    record.startMonitor = report.monitor;
    record.startPosition = output.extraObservation.actualPosition;
    record.startVelocity = report.velocity;
    record.loopKnown = report.loopKnown;
    record.loopModeRaw = report.loopModeRaw;
    record.identity = check;
    if (!decision.send) {
        // Row 4: already released, answered from the report alone; nothing is ever yielded or sent.
        output.state = ActionState::SUCCEEDED;
        output.outcome = ActionOutcome::OBSERVED;
        output.completion = ActionCompletion::OBSERVED;
        output.status = Ok();
    }
    return Ok();
}

Status prepareClearAlarm(ActionContext& output, const AxisReservation& r,
                         const ReadContext& state, uint32_t operation, uint64_t now,
                         uint64_t deadline, const ActionOptions& options,
                         AlarmClearMethod method) noexcept {
    if (overlaps(&output, sizeof output, &r, sizeof r) ||
        overlaps(&output, sizeof output, &state, sizeof state) ||
        overlaps(&output, sizeof output, &options, sizeof options))
        return error(ActionError::OVERLAP, "alarm preparation overlaps input");
    if (method > AlarmClearMethod::CONTROLWORD_BIT7)
        return error(ActionError::ARGUMENT, "unknown alarm clear method");
    // One admission for both methods: the reset route changes the two writes and nothing else.
    const Status s =
        validateExplicit(r, state, ActionKind::CLEAR_ALARM, operation, now, deadline, options);
    if (!s)
        return s;
    publishExplicit(output, r, state, ActionKind::CLEAR_ALARM, operation, now, deadline, options,
                    method);
    return Ok();
}

Status prepareSetDevicePosition(ActionContext& output, const AxisReservation& r,
                                const ReadContext& state, int64_t nativePosition,
                                const AxisConfig& axis, uint32_t operation, uint64_t now,
                                uint64_t deadline, const ActionOptions& options) noexcept {
    if (overlaps(&output, sizeof output, &r, sizeof r) ||
        overlaps(&output, sizeof output, &state, sizeof state) ||
        overlaps(&output, sizeof output, &axis, sizeof axis) ||
        overlaps(&output, sizeof output, &options, sizeof options))
        return error(ActionError::OVERLAP, "counter preparation overlaps input");
    if (nativePosition)
        return Status(Err::UNSUPPORTED, static_cast<int32_t>(ActionError::ARGUMENT),
                      "documented device position action supports zero only");
    if (!validateAxisConfig(axis) || !sameBinding(axis.binding, r.target.channel.binding) ||
        axis.exhausted || !axis.referenceGeneration || axis.referenceGeneration == UINT32_MAX ||
        axis.binding.configurationGeneration == UINT32_MAX)
        return error(ActionError::TARGET, "counter clear needs matching nonexhausted axis epochs");
    const Status s =
        validateExplicit(r, state, ActionKind::SET_DEVICE_POSITION, operation, now, deadline, options);
    if (!s)
        return s;
    publishExplicit(output, r, state, ActionKind::SET_DEVICE_POSITION, operation, now, deadline,
                    options);
    output.originalReferenceGeneration = axis.referenceGeneration;
    return Ok();
}

// The current work of an active context. A withdrawn one still has work in flight: the public call
// yields nothing new for it, while advanceAction needs the identity to correlate its terminal.
static Status yieldAction(const ActionContext& c, const AxisReservation& live,
                          const ReadTarget& target, uint64_t now, PreparedAction& output,
                          bool includeWithdrawn) noexcept {
    if (overlaps(&output, sizeof output, &c, sizeof c) ||
        overlaps(&output, sizeof output, &live, sizeof live) ||
        overlaps(&output, sizeof output, &target, sizeof target))
        return error(ActionError::OVERLAP, "action work overlaps input");
    const Status s = current(c, live, target, now);
    if (!s)
        return s;
    if (c.state == ActionState::ACTIVE && now >= c.deadlineUs)
        return error(ActionError::TIME, "action overall deadline");
    PreparedAction next;
    next.eligibleUs = c.eligibleUs;
    // A new observation read is held back once its budget no longer fits, and the action ends at its
    // deadline with nothing in flight. Commands keep their own cutoff, and correlation rebuilds work
    // already handed out, so neither is affected.
    const bool late = !includeWithdrawn && c.phase != ActionPhase::COMMAND &&
                      c.phase != ActionPhase::TARGETS &&
                      !exchangeFits(c.deadlineUs, now, c.options.service.responseTimeoutUs);
    if (c.state != ActionState::ACTIVE || now < c.eligibleUs || late ||
        (c.withdrawal != ActionOutcome::NONE && !includeWithdrawn)) {
        output = next;
        return Ok();
    }
    next.ready = true;
    if (c.phase == ActionPhase::COMMAND)
        next.transfer = command(c);
    else if (c.phase == ActionPhase::TARGETS)
        next.transfer = targetUpload(c);
    else {
        PreparedRead read;
        const Status readStatus = nextRead(c.read, now, read);
        if (!readStatus)
            return readStatus;
        if (!read.ready)
            return error(ActionError::STATE, "action observation has no pending field");
        next.transfer = read.transfer;
        next.transfer.step = c.step;
    }
    output = next;
    return Ok();
}

Status nextAction(const ActionContext& c, const AxisReservation& live, const ReadTarget& target,
                  uint64_t now, PreparedAction& output) noexcept {
    return yieldAction(c, live, target, now, output, false);
}

Status noteActionWithdrawal(ActionContext& c, const AxisReservation& live, const ReadTarget& target,
                            ActionOutcome reason, uint64_t now) noexcept {
    if (commonOverlap(c, live, target))
        return error(ActionError::OVERLAP, "action withdrawal overlaps input");
    const Status s =
        reason == ActionOutcome::INVALIDATED ? shape(c, now) : current(c, live, target, now);
    if (!s)
        return s;
    if (c.state != ActionState::ACTIVE || c.withdrawal != ActionOutcome::NONE ||
        (reason != ActionOutcome::CANCELLED && reason != ActionOutcome::DRIVE_FAULT &&
         reason != ActionOutcome::INVALIDATED))
        return error(ActionError::STATE, "invalid action withdrawal");
    // servicedUs stays: the terminal in flight may have completed before this call.
    c.withdrawal = now >= c.deadlineUs ? ActionOutcome::DEADLINE : reason;
    return Ok();
}

Status noteActionTransmission(ActionContext& c, const AxisReservation& live,
                              const ReadTarget& target, uint64_t now) noexcept {
    if (commonOverlap(c, live, target))
        return error(ActionError::OVERLAP, "action TX notice overlaps input");
    const Status s = current(c, live, target, now);
    if (!s)
        return s;
    if (c.actionKind == ActionKind::SET_DEVICE_POSITION)
        return error(ActionError::STATE, "counter action requires axis-aware transmission notice");
    if (c.state != ActionState::ACTIVE || c.phase != ActionPhase::COMMAND || c.transmissionNoted ||
        now >= c.deadlineUs || now < c.eligibleUs || c.withdrawal != ActionOutcome::NONE)
        return error(ActionError::STATE, "no new live action download");
    c.transmissionNoted = c.effectsPossible = c.uncertain = true;
    if (effecting(c))
        c.execution = ActionExecution::UNKNOWN;
    c.servicedUs = now;
    return Ok();
}

Status noteActionTransmission(ActionContext& c, const AxisReservation& live, ReadTarget& target,
                              AxisConfig& axis, AxisReference& reference, uint64_t now) noexcept {
    const void* objects[] = {&c, &target, &axis, &reference};
    const size_t sizes[] = {sizeof c, sizeof target, sizeof axis, sizeof reference};
    for (unsigned i = 0; i < 4; ++i) {
        if (overlaps(objects[i], sizes[i], &live, sizeof live))
            return error(ActionError::OVERLAP, "counter notice overlaps reservation");
        for (unsigned j = 0; j < i; ++j)
            if (overlaps(objects[i], sizes[i], objects[j], sizes[j]))
                return error(ActionError::OVERLAP, "counter notice outputs overlap");
    }
    Status s = current(c, live, target, now);
    if (!s)
        return s;
    if (c.actionKind != ActionKind::SET_DEVICE_POSITION || c.state != ActionState::ACTIVE ||
        c.phase != ActionPhase::COMMAND || c.transmissionNoted || now >= c.deadlineUs ||
        now < c.eligibleUs || c.withdrawal != ActionOutcome::NONE || !validateAxisConfig(axis) ||
        axis.exhausted ||
        !sameBinding(axis.binding, target.channel.binding) ||
        axis.referenceGeneration !=
            c.originalReferenceGeneration + (c.coordinatesInvalidated ? 1u : 0u) ||
        (reference.nativeKnown && (!sameBinding(reference.binding, axis.binding) ||
                                   reference.referenceGeneration != axis.referenceGeneration)) ||
        (c.coordinatesInvalidated && (axis.originKnown || axis.encoderOriginKnown ||
                                      axis.softLimitsKnown || reference.nativeKnown)))
        return error(ActionError::STATE, "counter notice requires frozen axis and fresh command");
    const bool trigger = c.commandCursor == 1 && !c.coordinatesInvalidated;
    // invalidateAxisReference mutates even when it reports exhaustion, so prove room first.
    if (trigger && (!axis.referenceGeneration || axis.referenceGeneration == UINT32_MAX ||
                    !axis.binding.configurationGeneration ||
                    axis.binding.configurationGeneration == UINT32_MAX))
        return error(ActionError::STATE, "counter notice requires room in both axis epochs");
    if (trigger) {
        s = invalidateAxisReference(axis, reference, ReferenceLoss::COORDINATES);
        if (!s)
            return s; // Unreachable after the check above.
        target.channel.binding = axis.binding;
        c.coordinatesInvalidated = true;
    }
    c.transmissionNoted = c.effectsPossible = c.uncertain = true;
    if (effecting(c))
        c.execution = ActionExecution::UNKNOWN;
    c.servicedUs = now;
    return Ok();
}

Status advanceAction(ActionContext& c, const AxisReservation& live, const ReadTarget& target,
                     const CANOPEN::SdoCompletion& input, uint64_t now) noexcept {
    if (commonOverlap(c, live, target) || overlaps(&c, sizeof c, &input, sizeof input))
        return error(ActionError::OVERLAP, "action terminal overlaps input");
    Status s = current(c, live, target, now);
    if (!s)
        return s;
    if (c.state != ActionState::ACTIVE)
        return error(ActionError::STATE, "action already terminal");
    PreparedAction work;
    // As with ordinary reads, validate correlation before consuming a deadline.
    s = yieldAction(c, live, target, c.servicedUs < c.eligibleUs ? c.eligibleUs : c.servicedUs, work,
                    true);
    if (!s)
        return s;
    // A withdrawn action keeps this terminal as evidence, and nothing in it can advance the action.
    const bool withdrawn = c.withdrawal != ActionOutcome::NONE;
    if (!work.ready || !CANOPEN::sameSdoWork(input.transfer, work.transfer) ||
        input.nodeGeneration != c.reservation.target.nodeGeneration ||
        input.admittedUs < c.stepStartedUs || input.admittedUs >= c.deadlineUs ||
        input.completedUs < input.admittedUs || input.completedUs > now ||
        input.completedUs < c.servicedUs)
        return error(ActionError::CORRELATION, "action terminal does not match current service");
    if (c.phase == ActionPhase::TARGETS) {
        const bool success = input.outcome == CANOPEN::SdoOutcome::SUCCESS;
        if (!CANOPEN::checkUploadTerminal(input, 4))
            return error(ActionError::CORRELATION, "inconsistent enable target terminal");
        const bool expired = now >= c.deadlineUs || input.completedUs >= c.deadlineUs;
        uint32_t value = 0;
        if (success && !expired) {
            s = CANOPEN::readWord(input.data, input.size, 4, value);
            if (!s)
                return s;
        }
        c.observationEvidence = input;
        c.observationEvidencePresent = true;
        c.uncertain |= input.effectUncertain;
        if (withdrawn) {
            if (success && !expired) {
                (c.enable.targetCursor ? c.enable.velocityTarget : c.enable.positionTarget) =
                    signed32(value);
                (c.enable.targetCursor ? c.enable.velocityTargetKnown
                                       : c.enable.positionTargetKnown) = true;
            }
        } else if (expired)
            fail(c, ActionOutcome::DEADLINE, now, "action overall deadline");
        else if (!success)
            fail(c, outcome(input.outcome), now, "enable target read failed");
        else {
            EnableRecord& record = c.enable;
            ++c.step;
            c.eligibleUs = c.stepStartedUs = now;
            if (!record.targetCursor) {
                record.positionTarget = signed32(value);
                record.positionTargetKnown = true;
                record.targetCursor = 1;
            } else {
                record.velocityTarget = signed32(value);
                record.velocityTargetKnown = true;
                // Never zeroed, never written: an unreviewed value refuses an attended trial before any 6040
                // word. A measured enable keeps both and compares neither: no mode 1 enable of the record
                // started motion from a retained target.
                if (record.evidence.gate != EnableGate::MEASURED &&
                    (record.positionTarget != record.evidence.reviewedPositionTarget ||
                     record.velocityTarget != record.evidence.reviewedVelocityTarget))
                    fail(c, ActionOutcome::OBSERVATION_SCOPE, now,
                         "607A or 60FF differs from the reviewed value; no 6040 word was sent");
                else
                    c.phase = ActionPhase::COMMAND;
            }
        }
    } else if (c.phase == ActionPhase::COMMAND) {
        const bool success = input.outcome == CANOPEN::SdoOutcome::SUCCESS;
        if (!CANOPEN::checkDownloadTerminal(input, c.transmissionNoted))
            return error(ActionError::CORRELATION, "inconsistent action command terminal");
        const bool expired = now >= c.deadlineUs || input.completedUs >= c.deadlineUs;
        const unsigned cursor = c.commandCursor;
        // An enable observes after every word, each other action after its last.
        const bool last = enabling(c) || cursor + 1u >= commandCount(c);
        // The only refusal left. It replaces c.read alone, atomically, before anything else moves.
        if (success && !expired && last && !withdrawn) {
            s = prepareCycle(c, now);
            if (!s)
                return s;
        }
        c.commandHistory[cursor] = input;
        c.commandEvidenceMask |= uint8_t(1u << cursor);
        if (effecting(c)) {
            c.execution = success ? ActionExecution::ACKNOWLEDGED
                          : input.outcome == CANOPEN::SdoOutcome::SERVER_ABORT
                              ? ActionExecution::REJECTED
                          : input.transmissionPossible ? ActionExecution::UNKNOWN
                                                       : ActionExecution::NOT_TRANSMITTED;
        }
        // Each settled terminal refines its own possible-TX notice. Earlier
        // prefix effects and a coordinate withdrawal are never rolled back.
        c.effectsPossible = input.effectPossible;
        c.uncertain = input.effectUncertain;
        for (unsigned i = 0; i < cursor; ++i) {
            c.effectsPossible |= c.commandHistory[i].effectPossible;
            c.uncertain |= c.commandHistory[i].effectUncertain;
        }
        if (withdrawn) {
        } else if (expired)
            fail(c, ActionOutcome::DEADLINE, now, "action overall deadline");
        else if (!success)
            fail(c, outcome(input.outcome), now, "action command service failed");
        else {
            if (last)
                c.phase = ActionPhase::OBSERVING;
            else
                ++c.commandCursor;
            ++c.step;
            c.transmissionNoted = false;
            c.eligibleUs = c.stepStartedUs = now;
        }
    } else {
        // A finished cycle may have to prepare the next one, and by then this read has moved.
        // So prove it now: the outcome of prepareCycle does not depend on this terminal.
        if (now < c.deadlineUs && !withdrawn) {
            s = validateRead(ReadKind::STATE, expectedTarget(c), c.operation, now, c.deadlineUs,
                          c.options.service, observationMask(c));
            if (!s)
                return s;
        }
        CANOPEN::SdoCompletion local = input;
        local.transfer.step = uint32_t(c.read.cursor) + 1;
        s = advanceRead(c.read, local, now);
        if (!s)
            return s;
        c.read.evidence = input; // Preserve actual external identity in retained history.
        c.observationEvidence = input;
        c.observationEvidencePresent = true;
        c.uncertain |= c.read.uncertain;
        if (withdrawn) {
        } else if (c.read.state == ReadState::FAILED)
            fail(c, outcome(c.read.outcome), now, "action observation service failed");
        else if (c.step == UINT32_MAX) {
            // The last representable identity may still close an observed stop;
            // only work requiring another distinct identity is exhausted.
            if (c.read.state == ReadState::SUCCEEDED)
                finishCycle(c, c.read, now, false);
            else
                fail(c, ActionOutcome::ITERATION_EXHAUSTED, now,
                     "action service identity exhausted");
        } else {
            ++c.step;
            c.stepStartedUs = now;
            c.phase = ActionPhase::OBSERVING;
            if (c.read.state == ReadState::SUCCEEDED)
                finishCycle(c, c.read, now, true);
        }
    }
    if (withdrawn)
        fail(c, c.withdrawal, now, "action withdrawn; the terminal in flight is kept as evidence");
    c.servicedUs = now;
    return Ok();
}

Status advanceAction(ActionContext& c, const AxisReservation& live, const ReadTarget& target,
                     ActionOutcome reason, uint64_t now) noexcept {
    if (commonOverlap(c, live, target))
        return error(ActionError::OVERLAP, "action withdrawal overlaps input");
    Status s = reason == ActionOutcome::INVALIDATED ? shape(c, now) : current(c, live, target, now);
    if (!s)
        return s;
    if (c.state != ActionState::ACTIVE ||
        (reason != ActionOutcome::CANCELLED && reason != ActionOutcome::DEADLINE &&
         reason != ActionOutcome::INVALIDATED && reason != ActionOutcome::DRIVE_FAULT) ||
        (reason == ActionOutcome::DEADLINE && now < c.deadlineUs))
        return error(ActionError::STATE, "invalid local action termination");
    if (c.phase != ActionPhase::COMMAND && c.read.state == ReadState::ACTIVE) {
        // During WAITING the read is prepared at a future eligible time and has
        // not been admitted; cancelling then must not fabricate read effects.
        if (now >= c.eligibleUs) {
            const ReadOutcome readReason =
                reason == ActionOutcome::INVALIDATED ? ReadOutcome::INVALIDATED
                : reason == ActionOutcome::DEADLINE  ? ReadOutcome::DEADLINE
                                                     : ReadOutcome::CANCELLED;
            // Atomic on c.read, and nothing else has moved yet.
            s = advanceRead(c.read, readReason, now);
            if (!s)
                return s;
            c.uncertain |= c.read.uncertain;
        }
    }
    if (now >= c.deadlineUs)
        reason = ActionOutcome::DEADLINE;
    fail(c, reason, now, "action locally withdrawn; no replay or physical stop proof");
    return Ok();
}

Status prepareBestEffortStop(BestEffortStop& output, const ReadTarget& target, uint32_t operation,
                             uint64_t now, uint64_t deadline, const ReadOptions& service) noexcept {
    if (overlaps(&output, sizeof output, &target, sizeof target) ||
        overlaps(&output, sizeof output, &service, sizeof service))
        return error(ActionError::OVERLAP, "best-effort stop preparation overlaps input");
    if (!operation || deadline <= now || !validResponseTimeout(service.responseTimeoutUs) ||
        !target.nodeGeneration || !CANOPEN::validateSdoChannel(target.channel))
        return error(ActionError::ARGUMENT, "invalid best-effort stop target or budgets");
    BestEffortStop c;
    c.target = target;
    c.service = service;
    c.operation = operation;
    c.startedUs = c.servicedUs = now;
    c.deadlineUs = deadline;
    c.state = ActionState::ACTIVE;
    c.retryClass = RetryClass::NOT_REPEATABLE;
    output = c;
    return Ok();
}

static CANOPEN::SdoTransfer bestEffortWork(const BestEffortStop& c) noexcept {
    CANOPEN::SdoTransfer t;
    t.channel = c.target.channel;
    t.operation = t.request = c.operation;
    t.step = 1;
    t.index = 0x6040;
    t.direction = CANOPEN::SdoDirection::DOWNLOAD;
    t.size = 2;
    t.data[0] = 0x0b;
    t.deadlineUs = c.deadlineUs;

    t.responseTimeoutUs = c.service.responseTimeoutUs;
    return t;
}

Status nextBestEffortStop(const BestEffortStop& c, const ReadTarget& current, uint64_t now,
                          PreparedAction& output) noexcept {
    if (overlaps(&output, sizeof output, &c, sizeof c) ||
        overlaps(&output, sizeof output, &current, sizeof current))
        return error(ActionError::OVERLAP, "best-effort stop work overlaps input");
    if (now < c.servicedUs)
        return error(ActionError::TIME, "best-effort stop time moved backward");
    if (!sameTarget(c.target, current))
        return error(ActionError::TARGET, "best-effort stop target changed");
    if (c.state == ActionState::ACTIVE && now >= c.deadlineUs)
        return error(ActionError::TIME, "best-effort stop deadline");
    PreparedAction next;
    next.eligibleUs = c.startedUs;
    if (c.state == ActionState::ACTIVE && !c.admitted) {
        next.ready = true;
        next.transfer = bestEffortWork(c);
    }
    output = next;
    return Ok();
}

Status noteBestEffortAdmission(BestEffortStop& c, uint64_t now) noexcept {
    if (c.state != ActionState::ACTIVE || c.admitted || now < c.servicedUs || now >= c.deadlineUs)
        return error(ActionError::STATE, "no unadmitted best-effort stop");
    c.admitted = true;
    // The owner can hand this frame over before the next context update. Only its terminal
    // can prove it stayed local; no late SDO acknowledgement can qualify this stop.
    c.execution = ActionExecution::UNKNOWN;
    c.effectsPossible = true;
    c.servicedUs = now;
    return Ok();
}

Status advanceBestEffortStop(BestEffortStop& c, const CANOPEN::SdoCompletion& e,
                             uint64_t now) noexcept {
    if (overlaps(&c, sizeof c, &e, sizeof e))
        return error(ActionError::OVERLAP, "best-effort stop terminal overlaps input");
    if (c.state != ActionState::ACTIVE || !c.admitted || now < c.servicedUs)
        return error(ActionError::STATE, "no admitted best-effort stop");
    const bool sent = e.outcome == CANOPEN::SdoOutcome::UNCONFIRMED_SENT;
    if (!CANOPEN::sameSdoWork(e.transfer, bestEffortWork(c)) ||
        e.nodeGeneration != c.target.nodeGeneration || e.admittedUs < c.startedUs ||
        e.admittedUs >= c.deadlineUs || e.completedUs < e.admittedUs || e.completedUs > now ||
        e.size || e.abortValid || e.protocolAcknowledged ||
        (e.transmissionPossible && !e.queued) || e.effectUncertain != e.transmissionPossible ||
        e.outcome == CANOPEN::SdoOutcome::SUCCESS ||
        e.outcome == CANOPEN::SdoOutcome::SERVER_ABORT ||
        e.outcome == CANOPEN::SdoOutcome::UNSUPPORTED ||
        e.outcome > CANOPEN::SdoOutcome::UNCONFIRMED_SENT ||
        (e.transmissionConfirmed && !e.transmissionPossible) ||
        e.effectPossible != e.transmissionPossible || (sent && !e.transmissionConfirmed))
        return error(ActionError::CORRELATION, "best-effort stop terminal does not match");
    c.commandEvidence = e;
    c.commandEvidencePresent = true;
    c.effectsPossible = e.effectPossible;
    c.execution =
        e.transmissionPossible ? ActionExecution::UNKNOWN : ActionExecution::NOT_TRANSMITTED;
    // A cutoff timeout stays DEADLINE here too; only an earlier one is a spent service budget.
    c.outcome = sent ? ActionOutcome::STOP_SENT_UNCONFIRMED
                : e.outcome == CANOPEN::SdoOutcome::TIMEOUT &&
                        (now >= c.deadlineUs || e.completedUs >= c.deadlineUs)
                    ? ActionOutcome::DEADLINE
                    : outcome(e.outcome);
    c.state = ActionState::FAILED;
    c.status = sent ? error(ActionError::STATE, "stop frame sent; no reply can confirm it")
                    : error(ActionError::STATE, "best-effort stop did not complete");
    c.servicedUs = now;
    return Ok();
}

Status advanceBestEffortStop(BestEffortStop& c, ActionOutcome reason, uint64_t now) noexcept {
    if (c.state != ActionState::ACTIVE || c.admitted || now < c.servicedUs ||
        (reason != ActionOutcome::CANCELLED && reason != ActionOutcome::DEADLINE &&
         reason != ActionOutcome::INVALIDATED && reason != ActionOutcome::TRANSPORT_ERROR) ||
        (reason == ActionOutcome::DEADLINE && now < c.deadlineUs))
        return error(ActionError::STATE, "invalid local best-effort stop termination");
    c.outcome = now >= c.deadlineUs ? ActionOutcome::DEADLINE : reason;
    c.state = ActionState::FAILED;
    c.status = error(ActionError::STATE, "best-effort stop never admitted; nothing was sent");
    c.servicedUs = now;
    return Ok();
}
} // namespace LICHUAN_C
} // namespace MotorControlCAN
