// SPDX-License-Identifier: MIT
#include "BenchRoute.h"
#include "CanRuntime.h"
#include <MotorControlCAN/profiles/lichuan_c/Records.h>
#include <MotorControlCAN/profiles/lichuan_c/State.h>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstring>

#if defined(__GNUC__)
#define ROUTE_PRINTF __attribute__((format(printf, 3, 4)))
#else
#define ROUTE_PRINTF
#endif

namespace MotorControlCANExample {
using MotorControlCANOwner::BusAdmission;
using MotorControlCANOwner::Completion;
using MotorControlCANOwner::Diagnostic;
using MotorControlCANOwner::DiagnosticKind;
using MotorControlCANOwner::Sequence;
using MotorControlCANOwner::SequenceId;
using MotorControlCANOwner::TransportTxId;
namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace {
bool storageOverlaps(const void* storage, size_t bytes, const void* object, size_t objectBytes) {
    const uintptr_t a = reinterpret_cast<uintptr_t>(storage), b = reinterpret_cast<uintptr_t>(object);
    return a >= b ? a - b < objectBytes : b - a < bytes;
}
// StateBlock bits: ERRORS 0, ERROR_HISTORY 1, MONITORS 2, STATUS 3, FEEDBACK 4.
constexpr uint8_t FULL = 0x1d;  // 1001, 603F, 2100..2102, 6041, 6061, 6064, 606C.
constexpr uint8_t IMAGE = 0x1c; // The DEC-1 accepted image: 2100..2102, 6041, 6061, 6064, 606C.
constexpr uint8_t STOP_STATE = 0x0c; // MONITORS and STATUS, what requestStop judges.
constexpr uint8_t ERROR_STATE = 0x01;   // 1001 and 603F.
constexpr uint8_t HISTORY_STATE = 0x02; // 1003:00 and only the entries its count names.
constexpr uint8_t INPUTS_STATE = 0x24;  // MONITORS (2100..2102) and INPUTS (60FD).
// ERRORS, ERROR_HISTORY, MONITORS, STATUS and FEEDBACK: requestClearAlarm's read. FEEDBACK lets the library
// admit the mode 3 latched release (2100 running beside released, 606C zero), as node 1 read it after FF05.
constexpr uint8_t ALARM_STATE = 0x1f;
static_assert(FULL == (1u << unsigned(L::StateBlock::ERRORS) | 1u << unsigned(L::StateBlock::MONITORS) |
                       1u << unsigned(L::StateBlock::STATUS) | 1u << unsigned(L::StateBlock::FEEDBACK)),
              "FULL is ERRORS, MONITORS, STATUS and FEEDBACK");
static_assert(IMAGE == (FULL & ~(1u << unsigned(L::StateBlock::ERRORS))), "IMAGE drops ERRORS");
static_assert(ERROR_STATE == 1u << unsigned(L::StateBlock::ERRORS) &&
                  HISTORY_STATE == 1u << unsigned(L::StateBlock::ERROR_HISTORY),
              "ERROR_STATE and HISTORY_STATE are single blocks");
static_assert(INPUTS_STATE == (1u << unsigned(L::StateBlock::MONITORS) | 1u << unsigned(L::StateBlock::INPUTS)),
              "INPUTS_STATE is MONITORS and INPUTS");
static_assert(ALARM_STATE == (FULL | HISTORY_STATE), "ALARM_STATE is FULL and ERROR_HISTORY");
// The settings prerequisites, the prior group and then the state, must both be younger than this when
// the candidate is prepared and published: fourteen exchanges at the route budgets.
// IO_DI3 changes DI3: 2400:05 is its function (group field 5), and bit 3 of 2400:01 its polarity.
constexpr unsigned DI3 = 3;
constexpr uint64_t INPUT_POLL_US = 100000; // Acquisition spacing for this experiment, not a drive timing claim.
constexpr M::InputWiring FIXTURE_WIRING[7] = {M::InputWiring::UNCONNECTED, M::InputWiring::UNCONNECTED,
    M::InputWiring::UNCONNECTED, M::InputWiring::UNCONNECTED, M::InputWiring::UNCONNECTED,
    M::InputWiring::UNCONNECTED, M::InputWiring::UNCONNECTED};
// 6041 bits 0..6 of every measured release: 0x50, low bits 000 with bits 4 and 6 set (8050 at the end of
// trials 1704, 1883 and 1903; C050 in the checks of 1862 and 1902; 4050 in trial 308's, after 213).
// MODE_ONE's released start requires it.
constexpr uint16_t RELEASED_PATTERN_MASK = 0x007f, RELEASED_PATTERN = 0x0050;
// 1003:00 is one byte and each entry four, as the typed read declares them.
static_assert(L::OBJECT_1003_00.widthBytes == 1 && L::OBJECT_1003_01.widthBytes == 4,
              "history widths follow the generated declarations");
enum ReadMode : uint8_t { READ_STATE, READ_GROUP, READ_TUNING, READ_SINGLE, READ_IDENTITY };
// Typed reads whose context is the plain ReadContext; the others run through a DriverContext.
bool plainRead(uint8_t mode) { return mode == READ_STATE || mode == READ_IDENTITY; }
// Single granted uploads with no typed read. Widths: EDS 1017 U16 and 607A I32; 60FF has no
// generated declaration because its I32 and U32 claims conflict, and both are four bytes.
struct Single {
    uint16_t index;
    uint8_t width;
};
const Single singles[] = {{0x1017, 2}, {0x607a, 4}, {0x60ff, 4}};
static_assert(L::OBJECT_1017_00.widthBytes == 2 && L::OBJECT_607A_00.widthBytes == 4,
              "single upload widths follow the generated declarations");
// POSITION writes in MotionPreview's reviewed order: 607A, 6081, 6083, 6084, then the 001F trigger.
static_assert(L::OBJECT_607A_00.widthBytes == 4 && L::OBJECT_607A_00.signedValue &&
                  L::OBJECT_6081_00.widthBytes == 4 && L::OBJECT_6083_00.widthBytes == 4 &&
                  L::OBJECT_6084_00.widthBytes == 4 && L::OBJECT_6040_00.widthBytes == 2,
              "position write widths follow the generated declarations");
// REARM, RELEASED_QUICK and WORD67 write 6040 like the POSITION trigger, one word per step: REARM the
// word the move lifecycle uses as its rearm, RELEASED_QUICK the quick stop word, WORD67 the enable
// sequence's first two words. Each is its own operation under its own grant.
static_assert(L::OBJECT_6040_00.widthBytes == 2 && !L::OBJECT_6040_00.signedValue,
              "word write width follows the generated declaration");
// WORD_LINE is CONTROLWORD's word from the line, judged against its reviewed set; it has no WORDS entry.
enum Word : uint8_t { WORD_REARM, WORD_QUICK, WORD_SIX, WORD_SEVEN, WORD_LINE };
constexpr uint16_t WORDS[] = {0x000f, 0x000b, 0x0006, 0x0007};
static_assert(sizeof WORDS / sizeof WORDS[0] == WORD_LINE, "WORD_LINE is past the fixed words");
// CONTROLWORD's reviewed set (protocol 11): 0000 disable voltage, 0006 shutdown, 000B quick stop, 0080 fault reset.
// The CiA402 switch-on (0007) and enable-operation (000F) commands both need bits 0, 1 and 2; no reviewed word
// has all three. Which of them moves this firmware from low bits 000 to the released report is unmeasured.
constexpr uint16_t REVIEWED_CONTROLWORDS[] = {0x0000, 0x0006, 0x000b, 0x0080};
constexpr uint16_t SWITCH_ON_BITS = 0x0007;
constexpr bool nonEnabling(uint16_t word) { return (word & SWITCH_ON_BITS) != SWITCH_ON_BITS; }
static_assert(sizeof REVIEWED_CONTROLWORDS / sizeof REVIEWED_CONTROLWORDS[0] == 4 &&
                  nonEnabling(REVIEWED_CONTROLWORDS[0]) && nonEnabling(REVIEWED_CONTROLWORDS[1]) &&
                  nonEnabling(REVIEWED_CONTROLWORDS[2]) && nonEnabling(REVIEWED_CONTROLWORDS[3]) &&
                  !nonEnabling(0x0007) && !nonEnabling(0x000f) && !nonEnabling(0x001f) && !nonEnabling(0x010f),
              "no reviewed controlword can switch on or enable");
// CONTROLWORD's mark on a read after its word: 6041 bit 1 (switched on) or bit 2 (operation enabled). Low bits
// 001 (ready to switch on, 0x31 after word 6 from a release) is not marked.
constexpr uint16_t CONTROLWORD_ENABLED_BITS = 0x0006;
// 6041 bit 3 (ZH86 p12) or bit 7 (EN86 p12, OP86 p10), the alarm bits the alarm clear's completion judges.
constexpr uint16_t STATUSWORD_ALARM_BITS = 0x0088;
// STEP_OBSERVE's argument: every planned cycle, or WORD67's cycles after its 0006 only.
enum Observe : uint8_t { OBSERVE_ALL, OBSERVE_WORD_SIX, OBSERVE_BEFORE_CHANGE, OBSERVE_AFTER_FALL };
// MOVE takes these enumerations as numbers from the host line.
static_assert(unsigned(L::MoveSignalSource::STATUSWORD) == 1 && unsigned(L::MoveSignalSource::MONITOR) == 2 &&
                  unsigned(L::CompletionRule::AFTER_ABSENCE) == 1 &&
                  unsigned(L::CompletionRule::AFTER_ACCEPTANCE) == 2,
              "the host line numbers MoveSignalSource and CompletionRule as declared");
const char* const names[] = {"none",   "actions", "io",       "tuning", "mode1",
                             "enable", "stop",    "position", "rearm",  "move", "history",
                             "released-quick", "word67", "relative", "settings-2202", "io-di3",
                             "counter-zero", "clear-alarm", "mode3", "velocity", "home", "velocity-target",
                             "arm-move", "arm-velocity", "arm-witness", "subdivision", "controlword", "loop", "mode-probe",
                             "position-change", "velocity-change", "velocity-nmt", "arm-move-pair", "arm-velocity-pair",
                             "save", "release", "restore", "backup-compare", "limits-snapshot", "input-trial",
                             "acknowledge-standstill"};
static_assert(sizeof names / sizeof names[0] == unsigned(RouteKind::ACKNOWLEDGE_STANDSTILL) + 1,
              "one name per route");
// The 2300 commands (prompt 61): an explicit save or factory restore, counted and capped per node together.
bool isPersistence(RouteKind kind) { return kind == RouteKind::SAVE || kind == RouteKind::RESTORE; }
// MODE_ONE..MOVE and RELEASED_QUICK..RELATIVE: READ_HISTORY is a read, and the settings routes after
// RELATIVE change drive state without motion and have caps of their own.
// COUNTER_ZERO moves the position reference and CLEAR_ALARM may let a drive act again: motion class too.
// MODE_THREE changes the drive's mode and VELOCITY runs the motor. HOME writes nothing and VELOCITY_TARGET
// writes one target to a released drive: not motion. CONTROLWORD writes 6040 to move the drive's state
// machine, as RELEASED_QUICK and WORD67 do, and its 0080 may let a drive act again as CLEAR_ALARM's bit 7 may:
// motion class like every 6040 write. RELEASE writes one 6040 word that frees the shaft (fix round c): motion
// class too.
bool isMotion(RouteKind kind) {
    return (kind >= RouteKind::MODE_ONE && kind <= RouteKind::MOVE) ||
           (kind >= RouteKind::RELEASED_QUICK && kind <= RouteKind::RELATIVE) || kind == RouteKind::COUNTER_ZERO ||
           kind == RouteKind::CLEAR_ALARM || kind == RouteKind::MODE_THREE || kind == RouteKind::VELOCITY ||
           kind == RouteKind::CONTROLWORD || kind == RouteKind::POSITION_CHANGE || kind == RouteKind::VELOCITY_CHANGE || kind == RouteKind::VELOCITY_NMT ||
           kind == RouteKind::RELEASE;
}
bool isVelocity(RouteKind kind) { return kind == RouteKind::VELOCITY || kind == RouteKind::VELOCITY_CHANGE || kind == RouteKind::VELOCITY_NMT; }
bool isClear(RouteKind kind) { return kind == RouteKind::COUNTER_ZERO || kind == RouteKind::CLEAR_ALARM; }
// The library's settings transactions: one candidate, its writes and its readback, with a configuration
// epoch advance. SUBDIVISION is prompt 59's 2201 write, LOOP protocol 13's 2500 write.
bool isSettings(RouteKind kind) {
    return kind == RouteKind::SETTINGS_2202 || kind == RouteKind::IO_DI3 || kind == RouteKind::SUBDIVISION ||
           kind == RouteKind::LOOP || kind == RouteKind::INPUT_TRIAL;
}
// The console's arming: reads only, attended, no motion weight of its own.
bool isArm(RouteKind kind) { return isArming(kind); }
} // namespace
// HOME keeps its input mapping, state read and request in RouteWork, as a settings route keeps its prior; the
// velocity routes keep their request there, off BenchRoute's own block; SAVE and RESTORE their reservation and
// binding; an observed MOVE the observer's read context. VELOCITY_TARGET needs none.
bool routeNeedsWork(const RoutePlan& plan) noexcept {
    return isSettings(plan.kind) || isPersistence(plan.kind) || isVelocity(plan.kind) || plan.travelCase ||
           plan.kind == RouteKind::HOME || plan.kind == RouteKind::LIMITS_SNAPSHOT ||
           (plan.kind == RouteKind::MOVE && plan.observer);
}
namespace {
// Attended routes without motion weight, each with its own row of settingsCases_: the settings writes,
// HOME, which reads what requestHome consumes and is refused before any write, and VELOCITY_TARGET, one
// 60FF write to a drive that reports itself released. -1 for others.
int attendedCase(RouteKind kind) {
    return kind == RouteKind::SETTINGS_2202     ? 0
           : kind == RouteKind::IO_DI3          ? 1
           : kind == RouteKind::HOME            ? 2
           : kind == RouteKind::VELOCITY_TARGET ? 3
           : kind == RouteKind::SUBDIVISION     ? 4
           : kind == RouteKind::LOOP            ? 5
           : kind == RouteKind::SAVE            ? 16 // After MODE_PROBE's rows 6..15.
           : kind == RouteKind::RESTORE         ? 17
           : kind == RouteKind::INPUT_TRIAL     ? 18
                                                : -1;
}
// The two isolated experiments that write 607A, 6081, 6083, 6084 and a trigger themselves.
bool writesPosition(RouteKind kind) {
    return kind == RouteKind::POSITION || kind == RouteKind::RELATIVE || kind == RouteKind::POSITION_CHANGE;
}
// Routes that may plan a stop of their own, counted against STOP as well. A finite velocity always asks
// for its own stop at its due time.
bool plansStop(const RoutePlan& p) {
    return ((writesPosition(p.kind) || p.kind == RouteKind::MOVE) && p.stopKind) || isVelocity(p.kind);
}
// VELOCITY's running cycles: the library's maxPolls, the fewest whose spacing covers the duration.
uint32_t velocityPolls(const RoutePlan& p) { return (p.durationMs + p.intervalMs - 1) / p.intervalMs; }
// VELOCITY's scope: the library's attended experiment, which the attended flag opens as it opens ENABLE's.
// No line field can state a measured start or stop, because no record of this fixture holds one.
L::VelocityGate velocityGate(const RoutePlan& p) {
    return p.attended ? L::VelocityGate::ATTENDED_EXPERIMENT : L::VelocityGate::CLOSED;
}
// A truncated line is failed evidence, never a plausible shortened observation.
bool put(char* output, size_t size, const char* pattern, ...) ROUTE_PRINTF;
bool put(char* output, size_t size, const char* pattern, ...) {
    va_list arguments;
    va_start(arguments, pattern);
    const int count = std::vsnprintf(output, size, pattern, arguments);
    va_end(arguments);
    if (count < 0 || size_t(count) >= size) {
        static const char failure[] = "OUTPUT_FORMAT_ERROR; evidence incomplete\n";
        if (size >= sizeof failure)
            std::memcpy(output, failure, sizeof failure);
        else if (size)
            output[0] = 0;
    }
    return true;
}
// One request field: where it lives in RoutePlan, its width and its accepted range. A negative
// lower bound is the only thing that admits a leading minus, and it makes a four-byte field signed.
struct Field {
    uint16_t offset;
    uint8_t width;
    int64_t low, high;
};
struct Range {
    int64_t low, high;
};
#define ROUTE_FIELD(member, range)                                                                  \
    {                                                                                               \
        uint16_t(offsetof(RoutePlan, member)),                                                      \
            uint8_t(sizeof(static_cast<RoutePlan*>(nullptr)->member)), range.low, range.high        \
    }
constexpr Range NODE = {1, 127}, TRIAL = {1, UINT32_MAX}, FLAG = {0, 1}, SIGNED32 = {INT32_MIN, INT32_MAX};
constexpr Range ACTION_MS = {1, 55000}, OPTIONAL_MS = {0, 55000}, ACTION_INTERVAL = {10, 10000};
constexpr Range U16 = {0, UINT16_MAX}, MASK = {1, UINT16_MAX}, U32 = {0, UINT32_MAX}, SOURCE = {1, 2};
constexpr Range TARGET = {-1000000, 1000000}, CYCLE_MS = {20, 5000}, STOP_KIND = {0, 2};
constexpr Range STOP_AFTER = {0, 16}, STOP_INTERVAL = {0, 10000}, MODE_CYCLES = {1, 10};
// ENABLE's start: 1 NO_MOTION_WRITE_RECORDED under the attended gate, 2 RELEASED under MEASURED (EnableStart).
constexpr Range MODE_INTERVAL = {100, 5000}, CYCLES = {1, 16}, START = {1, 2}, SHAFT = {0, 2}, KIND = {1, 2};
constexpr Range WORD_CYCLES = {1, 4}, PREDECESSOR = {1, 3}, RELATIVE_BASE = {0, 2};
// 2202 codes 0 and 1 only (EN86/ZH86 p18); the EDS default 10 is not a documented code. DI3 cases 1..4.
constexpr Range LIMIT_CODE = {0, 1}, DI3_CASE = {1, 4}, OBSERVER = {0, 127};
// Documentary native ranges (EN86/ZH86 p11). A move admits what prepareMoveAbsolute does (Q11).
constexpr Range RPM = {0, 3000}, RAMP_MS = {0, 2000}, MOVE_RPM = {1, 3000}, MOVE_RAMP_MS = {1, 2000};
// VELOCITY's StatusLayout numbers, 1 EN86 to 4 OP86 (routePlanValid refuses 3, ZH57). HOME's Lichuan
// methods lie in 17..29; routePlanValid admits only the four with an 86C sequence (EN86/ZH86 p13-15).
constexpr Range LAYOUT = {1, 4}, METHOD = {17, 29};
// VELOCITY_TARGET's 60FF value: p13's documentary 0..3000 rpm, its negation, and 3001, one above it, the
// range probe (gate Q03). Wider values decide nothing more and are refused.
constexpr Range PROBE_VALUE = {-3000, 3001};
// CLEAR_ALARM's reset method on the line (protocol 10): 1 OBJECT_2301, 2 CONTROLWORD_BIT7, AlarmClearMethod
// plus one, as the line numbers stop kinds. No 0: the line always names it.
constexpr Range CLEAR_METHOD = {1, 2};
static_assert(unsigned(L::AlarmClearMethod::OBJECT_2301) == 0 && unsigned(L::AlarmClearMethod::CONTROLWORD_BIT7) == 1,
              "the host line numbers the alarm clear methods 1 and 2");
// VELOCITY's rate field: up to the prompt 59 range probe's ceiling, twice the documented 3000 rpm (project
// policy). routePlanValid keeps 1..3000 without the probe's flag, as before.
constexpr Range VELOCITY_RPM = {1, L::VELOCITY_RANGE_PROBE_MAXIMUM_RPM};
static_assert(L::VELOCITY_RANGE_PROBE_MAXIMUM_RPM == 6000, "the host's runner states 6000 rpm");
// CONTROLWORD's word field, decimal on the line: 0..128 bounds it, and routePlanValid admits only the reviewed
// set. Its cycles 1..ROUTE_CONTROLWORD_CYCLES at 100..2000 ms, host campaign policy.
constexpr Range CONTROLWORD_WORD = {0, 0x0080}, CONTROLWORD_CYCLES = {1, ROUTE_CONTROLWORD_CYCLES},
                CONTROLWORD_INTERVAL = {100, 2000};
// SUBDIVISION's 2201 value: the range both manual claims admit, as prepareSubdivisionSettings checks it.
constexpr Range SUBDIVISION_VALUE = {L::SUBDIVISION_MINIMUM, L::SUBDIVISION_MAXIMUM};
static_assert(L::SUBDIVISION_MINIMUM == 400 && L::SUBDIVISION_MAXIMUM == 51200, "the host's runner states 400..51200");
static_assert(L::OBJECT_2200_00.widthBytes == 2 && L::OBJECT_2201_00.widthBytes == 2,
              "SUBDIVISION keeps 2200 and 2201 readbacks in two bytes, as declared");
// LOOP's 2500 value: the three documented selectors (EN86/ZH86 p19) prepareControlSettings admits for CL86_C;
// the library refuses 2 itself while 2501 reads 0.
constexpr Range LOOP_VALUE = {unsigned(L::LoopMode::INEFFECTIVE), unsigned(L::LoopMode::CLOSED_LOOP)};
static_assert(unsigned(L::LoopMode::INEFFECTIVE) == 0 && unsigned(L::LoopMode::OPEN_LOOP) == 1 &&
                  unsigned(L::LoopMode::CLOSED_LOOP) == 2,
              "the host's runner states 2500 codes 0, 1 and 2");
static_assert(L::OBJECT_2500_00.widthBytes == 2 && L::OBJECT_2501_00.widthBytes == 2,
              "LOOP keeps 2500 and 2501 readbacks in two bytes, as declared");
// One fixed field list per route letter, in flash and in line order. The parser stores each field
// through it and routePlanValid reads the same fields back, so both judge the same ranges.
constexpr Field READ_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL)};
constexpr Range INPUT_TERMINAL = {0, 6}, INPUT_VALUE = {0, 13}, INPUT_EDIT = {0, 2};
constexpr Field INPUT_TRIAL_FIELDS[] = {
    ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL), ROUTE_FIELD(attended, FLAG),
    ROUTE_FIELD(input, INPUT_TERMINAL), ROUTE_FIELD(inputEdit, INPUT_EDIT), ROUTE_FIELD(inputValue, INPUT_VALUE),
    ROUTE_FIELD(inputBaseline[0], U16), ROUTE_FIELD(inputBaseline[1], U16), ROUTE_FIELD(inputBaseline[2], U16),
    ROUTE_FIELD(inputBaseline[3], U16), ROUTE_FIELD(inputBaseline[4], U16), ROUTE_FIELD(inputBaseline[5], U16),
    ROUTE_FIELD(inputBaseline[6], U16), ROUTE_FIELD(inputBaseline[7], U16), ROUTE_FIELD(inputBaseline[8], U16)};
constexpr Field MODE_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL), ROUTE_FIELD(attended, FLAG),
                                 ROUTE_FIELD(cycles, MODE_CYCLES), ROUTE_FIELD(intervalMs, MODE_INTERVAL)};
constexpr Range PROBE_MODE = {1, 10};
constexpr Field MODE_PROBE_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL),
                                       ROUTE_FIELD(attended, FLAG), ROUTE_FIELD(modeRaw, PROBE_MODE),
                                       ROUTE_FIELD(cycles, MODE_CYCLES), ROUTE_FIELD(intervalMs, MODE_INTERVAL)};
// The probe excludes homing (6) and candidate 5; documented 1/3 are explicit restoration only.
bool probeMode(uint8_t mode) {
    return mode == 1 || mode == 2 || mode == 3 || mode == 4 || mode == 7 || mode == 8 || mode == 9 || mode == 10;
}
constexpr Range CHANGE_CASE = {1, ROUTE_POSITION_CHANGE_CASES}, CHANGE_AFTER = {1, 14}, CHANGE_VALUE = {0, 3000};
// POSITION_CHANGE case groups. Same endpoint: one changed 6081 (5), 6083 (9) or 6084 (10), the move's own
// 607A again and 003F. Retarget: a new absolute 607A, with 003F (6), 001F (7) or bare (8).
bool sameEndpointChange(uint8_t selected) { return selected == 5 || selected == 9 || selected == 10; }
bool retargetChange(uint8_t selected) { return selected >= 6 && selected <= 8; }
bool rampChange(uint8_t selected) { return selected == 2 || selected == 3 || selected == 9 || selected == 10; }
constexpr Range CHANGE_DURATION = {1000, 20000};
constexpr Field CHANGE_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL),
    ROUTE_FIELD(attended, FLAG), ROUTE_FIELD(startPosition, SIGNED32), ROUTE_FIELD(target, TARGET),
    ROUTE_FIELD(rpm, MOVE_RPM), ROUTE_FIELD(rampUpMs, MOVE_RAMP_MS), ROUTE_FIELD(rampDownMs, MOVE_RAMP_MS),
    ROUTE_FIELD(changeCase, CHANGE_CASE), ROUTE_FIELD(changeAfterCycle, CHANGE_AFTER),
    ROUTE_FIELD(changeValue, CHANGE_VALUE), ROUTE_FIELD(replacementTarget, TARGET),
    ROUTE_FIELD(durationMs, CHANGE_DURATION), ROUTE_FIELD(cycles, CYCLES), ROUTE_FIELD(intervalMs, CYCLE_MS),
    ROUTE_FIELD(stopKind, KIND), ROUTE_FIELD(stopDeadlineMs, ACTION_MS), ROUTE_FIELD(bestEffortMs, OPTIONAL_MS),
    ROUTE_FIELD(stopIntervalMs, ACTION_INTERVAL)};
constexpr Field ENABLE_FIELDS[] = {ROUTE_FIELD(node, NODE),
                                   ROUTE_FIELD(trial, TRIAL),
                                   ROUTE_FIELD(attended, FLAG),
                                   ROUTE_FIELD(start, START),
                                   ROUTE_FIELD(shaft, SHAFT),
                                   ROUTE_FIELD(reviewedStatus, U16),
                                   ROUTE_FIELD(reviewedPositionTarget, SIGNED32),
                                   ROUTE_FIELD(reviewedVelocityTarget, SIGNED32),
                                   ROUTE_FIELD(deadlineMs, ACTION_MS),
                                   ROUTE_FIELD(intervalMs, ACTION_INTERVAL)};
constexpr Field STOP_FIELDS[] = {ROUTE_FIELD(node, NODE),           ROUTE_FIELD(trial, TRIAL),
                                 ROUTE_FIELD(attended, FLAG),       ROUTE_FIELD(stopKind, KIND),
                                 ROUTE_FIELD(deadlineMs, ACTION_MS), ROUTE_FIELD(bestEffortMs, OPTIONAL_MS),
                                 ROUTE_FIELD(intervalMs, ACTION_INTERVAL)};
constexpr Field POSITION_FIELDS[] = {ROUTE_FIELD(node, NODE),
                                     ROUTE_FIELD(trial, TRIAL),
                                     ROUTE_FIELD(attended, FLAG),
                                     ROUTE_FIELD(startPosition, SIGNED32),
                                     ROUTE_FIELD(target, TARGET),
                                     ROUTE_FIELD(rpm, RPM),
                                     ROUTE_FIELD(rampUpMs, RAMP_MS),
                                     ROUTE_FIELD(rampDownMs, RAMP_MS),
                                     ROUTE_FIELD(cycles, CYCLES),
                                     ROUTE_FIELD(intervalMs, CYCLE_MS),
                                     ROUTE_FIELD(stopKind, STOP_KIND),
                                     ROUTE_FIELD(stopAfter, STOP_AFTER),
                                     ROUTE_FIELD(stopDeadlineMs, OPTIONAL_MS),
                                     ROUTE_FIELD(bestEffortMs, OPTIONAL_MS),
                                     ROUTE_FIELD(stopIntervalMs, STOP_INTERVAL)};
constexpr Field REARM_FIELDS[] = {ROUTE_FIELD(node, NODE),         ROUTE_FIELD(trial, TRIAL),
                                  ROUTE_FIELD(attended, FLAG),     ROUTE_FIELD(predecessor, PREDECESSOR),
                                  ROUTE_FIELD(cycles, CYCLES),     ROUTE_FIELD(intervalMs, CYCLE_MS)};
constexpr Field QUICK_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL), ROUTE_FIELD(attended, FLAG),
                                  ROUTE_FIELD(cycles, CYCLES), ROUTE_FIELD(intervalMs, CYCLE_MS)};
constexpr Field WORD_FIELDS[] = {ROUTE_FIELD(node, NODE),          ROUTE_FIELD(trial, TRIAL),
                                 ROUTE_FIELD(attended, FLAG),      ROUTE_FIELD(wordCycles, WORD_CYCLES),
                                 ROUTE_FIELD(cycles, CYCLES),      ROUTE_FIELD(intervalMs, CYCLE_MS)};
constexpr Field LIMIT_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL), ROUTE_FIELD(attended, FLAG),
                                  ROUTE_FIELD(code, LIMIT_CODE)};
constexpr Field DI3_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL), ROUTE_FIELD(attended, FLAG),
                                ROUTE_FIELD(code, DI3_CASE)};
constexpr Field CLEAR_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL), ROUTE_FIELD(attended, FLAG),
                                  ROUTE_FIELD(deadlineMs, ACTION_MS), ROUTE_FIELD(intervalMs, ACTION_INTERVAL)};
// CLEAR_ALARM: COUNTER_ZERO's fields, then the reset method (protocol 10).
constexpr Field ALARM_FIELDS[] = {ROUTE_FIELD(node, NODE),
                                  ROUTE_FIELD(trial, TRIAL),
                                  ROUTE_FIELD(attended, FLAG),
                                  ROUTE_FIELD(deadlineMs, ACTION_MS),
                                  ROUTE_FIELD(intervalMs, ACTION_INTERVAL),
                                  ROUTE_FIELD(clearMethod, CLEAR_METHOD)};
constexpr Field MOVE_FIELDS[] = {ROUTE_FIELD(node, NODE),
                                 ROUTE_FIELD(trial, TRIAL),
                                 ROUTE_FIELD(attended, FLAG),
                                 ROUTE_FIELD(startPosition, SIGNED32),
                                 ROUTE_FIELD(target, TARGET),
                                 ROUTE_FIELD(rpm, MOVE_RPM),
                                 ROUTE_FIELD(rampUpMs, MOVE_RAMP_MS),
                                 ROUTE_FIELD(rampDownMs, MOVE_RAMP_MS),
                                 ROUTE_FIELD(deadlineMs, ACTION_MS),
                                 ROUTE_FIELD(intervalMs, CYCLE_MS),
                                 ROUTE_FIELD(record, TRIAL),
                                 ROUTE_FIELD(acceptSource, SOURCE),
                                 ROUTE_FIELD(acceptMask, MASK),
                                 ROUTE_FIELD(acceptValue, U16),
                                 ROUTE_FIELD(completeSource, SOURCE),
                                 ROUTE_FIELD(completeMask, MASK),
                                 ROUTE_FIELD(completeValue, U16),
                                 ROUTE_FIELD(rule, SOURCE),
                                 ROUTE_FIELD(firmware.deviceType, U32),
                                 ROUTE_FIELD(firmware.hardwareVersion, U16),
                                 ROUTE_FIELD(firmware.softwareVersion, U16),
                                 ROUTE_FIELD(firmware.vendorId, U32),
                                 ROUTE_FIELD(firmware.productCode, U32),
                                 ROUTE_FIELD(firmware.revision, U32),
                                 ROUTE_FIELD(firmware.modelCode, U16),
                                 ROUTE_FIELD(firmware.firmwareCode, U16),
                                 ROUTE_FIELD(relativeBase, RELATIVE_BASE),
                                 ROUTE_FIELD(base, SIGNED32),
                                 ROUTE_FIELD(observer, OBSERVER),
                                 ROUTE_FIELD(stopKind, STOP_KIND),
                                 ROUTE_FIELD(stopAfter, STOP_AFTER),
                                 ROUTE_FIELD(stopDeadlineMs, OPTIONAL_MS),
                                 ROUTE_FIELD(bestEffortMs, OPTIONAL_MS),
                                 ROUTE_FIELD(stopIntervalMs, STOP_INTERVAL)};
// VELOCITY: every evidence value is the host's, as for MOVE; none has a firmware default. The line
// has no start or stop flag: the route's scope is the library's ATTENDED_EXPERIMENT, which claims neither.
// After the identity come the prompt 59 range probe (protocol 9) and reverse probe (protocol 12), then the
// interval of the run's own stop at or after its due time (protocol 21, backlog S19): 0 keeps the run's interval.
constexpr Field VELOCITY_FIELDS[] = {ROUTE_FIELD(node, NODE),
                                     ROUTE_FIELD(trial, TRIAL),
                                     ROUTE_FIELD(attended, FLAG),
                                     ROUTE_FIELD(rpm, VELOCITY_RPM),
                                     ROUTE_FIELD(rampUpMs, MOVE_RAMP_MS),
                                     ROUTE_FIELD(rampDownMs, MOVE_RAMP_MS),
                                     ROUTE_FIELD(durationMs, ACTION_MS),
                                     ROUTE_FIELD(intervalMs, CYCLE_MS),
                                     ROUTE_FIELD(deadlineMs, ACTION_MS),
                                     ROUTE_FIELD(stopKind, KIND),
                                     ROUTE_FIELD(record, TRIAL),
                                     ROUTE_FIELD(layout, LAYOUT),
                                     ROUTE_FIELD(firmware.deviceType, U32),
                                     ROUTE_FIELD(firmware.hardwareVersion, U16),
                                     ROUTE_FIELD(firmware.softwareVersion, U16),
                                     ROUTE_FIELD(firmware.vendorId, U32),
                                     ROUTE_FIELD(firmware.productCode, U32),
                                     ROUTE_FIELD(firmware.revision, U32),
                                     ROUTE_FIELD(firmware.modelCode, U16),
                                     ROUTE_FIELD(firmware.firmwareCode, U16),
                                     ROUTE_FIELD(rangeProbe, FLAG),
                                     ROUTE_FIELD(reverse, FLAG),
                                     ROUTE_FIELD(stopIntervalMs, STOP_INTERVAL)};
constexpr Range CHANGE_RPM = {1, L::VELOCITY_EXPERIMENT_MAXIMUM_RPM}, CHANGE_AFTER_MS = {1, 19999};
constexpr Field VELOCITY_CHANGE_FIELDS[] = {ROUTE_FIELD(node, NODE),
                                     ROUTE_FIELD(trial, TRIAL),
                                     ROUTE_FIELD(attended, FLAG),
                                     ROUTE_FIELD(rpm, VELOCITY_RPM),
                                     ROUTE_FIELD(rampUpMs, MOVE_RAMP_MS),
                                     ROUTE_FIELD(rampDownMs, MOVE_RAMP_MS),
                                     ROUTE_FIELD(durationMs, ACTION_MS),
                                     ROUTE_FIELD(intervalMs, CYCLE_MS),
                                     ROUTE_FIELD(deadlineMs, ACTION_MS),
                                     ROUTE_FIELD(stopKind, KIND),
                                     ROUTE_FIELD(record, TRIAL),
                                     ROUTE_FIELD(layout, LAYOUT),
                                     ROUTE_FIELD(firmware.deviceType, U32),
                                     ROUTE_FIELD(firmware.hardwareVersion, U16),
                                     ROUTE_FIELD(firmware.softwareVersion, U16),
                                     ROUTE_FIELD(firmware.vendorId, U32),
                                     ROUTE_FIELD(firmware.productCode, U32),
                                     ROUTE_FIELD(firmware.revision, U32),
                                     ROUTE_FIELD(firmware.modelCode, U16),
                                     ROUTE_FIELD(firmware.firmwareCode, U16),
                                     ROUTE_FIELD(rangeProbe, FLAG),
                                     ROUTE_FIELD(reverse, FLAG),
                                     ROUTE_FIELD(stopIntervalMs, STOP_INTERVAL),
                                     ROUTE_FIELD(newPositiveRpm, CHANGE_RPM),
                                     ROUTE_FIELD(changeAfterMs, CHANGE_AFTER_MS)};
// HOME: the request requestHome would convert and check; with the closed gate none of it is reached.
constexpr Field HOME_FIELDS[] = {ROUTE_FIELD(node, NODE),          ROUTE_FIELD(trial, TRIAL),
                                 ROUTE_FIELD(attended, FLAG),      ROUTE_FIELD(method, METHOD),
                                 ROUTE_FIELD(searchRpm, MOVE_RPM), ROUTE_FIELD(creepRpm, MOVE_RPM),
                                 ROUTE_FIELD(homeRampMs, MOVE_RAMP_MS), ROUTE_FIELD(offset, TARGET)};
// VELOCITY_TARGET: the one signed value; nothing else on the line is written.
constexpr Field PROBE_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL), ROUTE_FIELD(attended, FLAG),
                                  ROUTE_FIELD(velocityValue, PROBE_VALUE)};
// RELEASE: the experiment flag and its word (0 or 6), then cycles and interval as the mode select's.
constexpr Range RELEASE_WORD = {0, 6};
constexpr Field RELEASE_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL), ROUTE_FIELD(attended, FLAG),
                                    ROUTE_FIELD(releaseExperiment, FLAG), ROUTE_FIELD(releaseWord, RELEASE_WORD),
                                    ROUTE_FIELD(cycles, CYCLES), ROUTE_FIELD(intervalMs, MODE_INTERVAL)};
// SAVE: nothing but the node, trial and attendance; the save writes only 2300=2.
constexpr Field SAVE_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL), ROUTE_FIELD(attended, FLAG)};
// SUBDIVISION: the one 2201 value; 2200 is read back, never written.
constexpr Field SUBDIVISION_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL),
                                        ROUTE_FIELD(attended, FLAG), ROUTE_FIELD(subdivision, SUBDIVISION_VALUE)};
// LOOP: the one 2500 value; 2501 is read back, never written.
constexpr Field LOOP_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL), ROUTE_FIELD(attended, FLAG),
                                 ROUTE_FIELD(loopMode, LOOP_VALUE)};
// ARM_MOVE: MOVE's start position, interval and evidence, without the request the console supplies, then
// the budgets of the console's later stops. Every evidence value is the host's, as for MOVE.
constexpr Field ARM_MOVE_FIELDS[] = {ROUTE_FIELD(node, NODE),
                                     ROUTE_FIELD(trial, TRIAL),
                                     ROUTE_FIELD(attended, FLAG),
                                     ROUTE_FIELD(startPosition, SIGNED32),
                                     ROUTE_FIELD(intervalMs, CYCLE_MS),
                                     ROUTE_FIELD(record, TRIAL),
                                     ROUTE_FIELD(acceptSource, SOURCE),
                                     ROUTE_FIELD(acceptMask, MASK),
                                     ROUTE_FIELD(acceptValue, U16),
                                     ROUTE_FIELD(completeSource, SOURCE),
                                     ROUTE_FIELD(completeMask, MASK),
                                     ROUTE_FIELD(completeValue, U16),
                                     ROUTE_FIELD(rule, SOURCE),
                                     ROUTE_FIELD(firmware.deviceType, U32),
                                     ROUTE_FIELD(firmware.hardwareVersion, U16),
                                     ROUTE_FIELD(firmware.softwareVersion, U16),
                                     ROUTE_FIELD(firmware.vendorId, U32),
                                     ROUTE_FIELD(firmware.productCode, U32),
                                     ROUTE_FIELD(firmware.revision, U32),
                                     ROUTE_FIELD(firmware.modelCode, U16),
                                     ROUTE_FIELD(firmware.firmwareCode, U16),
                                     ROUTE_FIELD(relativeBase, RELATIVE_BASE),
                                     ROUTE_FIELD(base, SIGNED32),
                                     ROUTE_FIELD(stopDeadlineMs, ACTION_MS),
                                     ROUTE_FIELD(bestEffortMs, OPTIONAL_MS),
                                     ROUTE_FIELD(stopIntervalMs, STOP_INTERVAL)};
// ARM_VELOCITY: VELOCITY's forward maximum, ramps, interval, evidence and stop kind (VelocityEvidence::stopKind,
// which the console's normal|fast must name too), without the duration and deadline the console supplies,
// then the budgets of the console's later stops.
constexpr Field ARM_VELOCITY_FIELDS[] = {ROUTE_FIELD(node, NODE),
                                         ROUTE_FIELD(trial, TRIAL),
                                         ROUTE_FIELD(attended, FLAG),
                                         ROUTE_FIELD(rpm, MOVE_RPM),
                                         ROUTE_FIELD(rampUpMs, MOVE_RAMP_MS),
                                         ROUTE_FIELD(rampDownMs, MOVE_RAMP_MS),
                                         ROUTE_FIELD(intervalMs, CYCLE_MS),
                                         ROUTE_FIELD(record, TRIAL),
                                         ROUTE_FIELD(layout, LAYOUT),
                                         ROUTE_FIELD(stopKind, KIND),
                                         ROUTE_FIELD(firmware.deviceType, U32),
                                         ROUTE_FIELD(firmware.hardwareVersion, U16),
                                         ROUTE_FIELD(firmware.softwareVersion, U16),
                                         ROUTE_FIELD(firmware.vendorId, U32),
                                         ROUTE_FIELD(firmware.productCode, U32),
                                         ROUTE_FIELD(firmware.revision, U32),
                                         ROUTE_FIELD(firmware.modelCode, U16),
                                         ROUTE_FIELD(firmware.firmwareCode, U16),
                                         ROUTE_FIELD(stopDeadlineMs, ACTION_MS),
                                         ROUTE_FIELD(bestEffortMs, OPTIONAL_MS),
                                         ROUTE_FIELD(stopIntervalMs, STOP_INTERVAL)};
// ARM_MOVE_PAIR: ARM_MOVE's fields for both nodes, then the other node's reviewed 6064: the same evidence,
// interval and stop budgets name both axes, as each would from its own TY line.
constexpr Field ARM_MOVE_PAIR_FIELDS[] = {ROUTE_FIELD(node, NODE),
                                          ROUTE_FIELD(trial, TRIAL),
                                          ROUTE_FIELD(attended, FLAG),
                                          ROUTE_FIELD(startPosition, SIGNED32),
                                          ROUTE_FIELD(intervalMs, CYCLE_MS),
                                          ROUTE_FIELD(record, TRIAL),
                                          ROUTE_FIELD(acceptSource, SOURCE),
                                          ROUTE_FIELD(acceptMask, MASK),
                                          ROUTE_FIELD(acceptValue, U16),
                                          ROUTE_FIELD(completeSource, SOURCE),
                                          ROUTE_FIELD(completeMask, MASK),
                                          ROUTE_FIELD(completeValue, U16),
                                          ROUTE_FIELD(rule, SOURCE),
                                          ROUTE_FIELD(firmware.deviceType, U32),
                                          ROUTE_FIELD(firmware.hardwareVersion, U16),
                                          ROUTE_FIELD(firmware.softwareVersion, U16),
                                          ROUTE_FIELD(firmware.vendorId, U32),
                                          ROUTE_FIELD(firmware.productCode, U32),
                                          ROUTE_FIELD(firmware.revision, U32),
                                          ROUTE_FIELD(firmware.modelCode, U16),
                                          ROUTE_FIELD(firmware.firmwareCode, U16),
                                          ROUTE_FIELD(relativeBase, RELATIVE_BASE),
                                          ROUTE_FIELD(base, SIGNED32),
                                          ROUTE_FIELD(stopDeadlineMs, ACTION_MS),
                                          ROUTE_FIELD(bestEffortMs, OPTIONAL_MS),
                                          ROUTE_FIELD(stopIntervalMs, STOP_INTERVAL),
                                          ROUTE_FIELD(pairStartPosition, SIGNED32)};
// ARM_WITNESS: the host's reviewed 6064 both reads must show; nothing else.
constexpr Field ARM_WITNESS_FIELDS[] = {ROUTE_FIELD(node, NODE), ROUTE_FIELD(trial, TRIAL), ROUTE_FIELD(attended, FLAG),
                                        ROUTE_FIELD(startPosition, SIGNED32)};
// CONTROLWORD: the one word, then its observation cycles and their spacing.
constexpr Field CONTROLWORD_FIELDS[] = {ROUTE_FIELD(node, NODE),
                                        ROUTE_FIELD(trial, TRIAL),
                                        ROUTE_FIELD(attended, FLAG),
                                        ROUTE_FIELD(controlword, CONTROLWORD_WORD),
                                        ROUTE_FIELD(cycles, CONTROLWORD_CYCLES),
                                        ROUTE_FIELD(intervalMs, CONTROLWORD_INTERVAL)};
constexpr Range TRAVEL_CASE = {1, 5};
constexpr Field TRAVEL_FIELDS[] = {ROUTE_FIELD(travelCase, TRAVEL_CASE), ROUTE_FIELD(travelMin, SIGNED32),
                                   ROUTE_FIELD(travelMax, SIGNED32)};
#undef ROUTE_FIELD
struct Grammar {
    char letter;
    RouteKind kind;
    const Field* fields;
    uint8_t count;
};
template <size_t N> constexpr uint8_t countOf(const Field (&)[N]) { return uint8_t(N); }
constexpr Grammar GRAMMARS[] = {{'A', RouteKind::READ_ACTIONS, READ_FIELDS, countOf(READ_FIELDS)},
                                {'I', RouteKind::READ_IO, READ_FIELDS, countOf(READ_FIELDS)},
                                {'U', RouteKind::READ_TUNING, READ_FIELDS, countOf(READ_FIELDS)},
                                {'M', RouteKind::MODE_ONE, MODE_FIELDS, countOf(MODE_FIELDS)},
                                {'E', RouteKind::ENABLE, ENABLE_FIELDS, countOf(ENABLE_FIELDS)},
                                {'S', RouteKind::STOP, STOP_FIELDS, countOf(STOP_FIELDS)},
                                {'P', RouteKind::POSITION, POSITION_FIELDS, countOf(POSITION_FIELDS)},
                                {'R', RouteKind::REARM, REARM_FIELDS, countOf(REARM_FIELDS)},
                                {'G', RouteKind::MOVE, MOVE_FIELDS, countOf(MOVE_FIELDS)},
                                {'H', RouteKind::READ_HISTORY, READ_FIELDS, countOf(READ_FIELDS)},
                                {'Q', RouteKind::RELEASED_QUICK, QUICK_FIELDS, countOf(QUICK_FIELDS)},
                                {'W', RouteKind::WORD67, WORD_FIELDS, countOf(WORD_FIELDS)},
                                {'L', RouteKind::RELATIVE, POSITION_FIELDS, countOf(POSITION_FIELDS)},
                                {'D', RouteKind::SETTINGS_2202, LIMIT_FIELDS, countOf(LIMIT_FIELDS)},
                                {'J', RouteKind::IO_DI3, DI3_FIELDS, countOf(DI3_FIELDS)},
                                {'Z', RouteKind::COUNTER_ZERO, CLEAR_FIELDS, countOf(CLEAR_FIELDS)},
                                {'C', RouteKind::CLEAR_ALARM, ALARM_FIELDS, countOf(ALARM_FIELDS)},
                                {'N', RouteKind::MODE_THREE, MODE_FIELDS, countOf(MODE_FIELDS)},
                                {'V', RouteKind::VELOCITY, VELOCITY_FIELDS, countOf(VELOCITY_FIELDS)},
                                {'O', RouteKind::HOME, HOME_FIELDS, countOf(HOME_FIELDS)},
                                {'F', RouteKind::VELOCITY_TARGET, PROBE_FIELDS, countOf(PROBE_FIELDS)},
                                {'Y', RouteKind::ARM_MOVE, ARM_MOVE_FIELDS, countOf(ARM_MOVE_FIELDS)},
                                {'B', RouteKind::ARM_VELOCITY, ARM_VELOCITY_FIELDS, countOf(ARM_VELOCITY_FIELDS)},
                                {'X', RouteKind::ARM_WITNESS, ARM_WITNESS_FIELDS, countOf(ARM_WITNESS_FIELDS)},
                                {'K', RouteKind::SUBDIVISION, SUBDIVISION_FIELDS, countOf(SUBDIVISION_FIELDS)},
                                // The last free capital: the line reads `TT...`, the command byte and then the route.
                                {'T', RouteKind::CONTROLWORD, CONTROLWORD_FIELDS, countOf(CONTROLWORD_FIELDS)},
                                // No capital is left: lowercase from protocol 13, the line reads `Tl...`.
                                {'l', RouteKind::LOOP, LOOP_FIELDS, countOf(LOOP_FIELDS)},
                                {'m', RouteKind::MODE_PROBE, MODE_PROBE_FIELDS, countOf(MODE_PROBE_FIELDS)},
                                {'p', RouteKind::POSITION_CHANGE, CHANGE_FIELDS, countOf(CHANGE_FIELDS)},
                                {'v', RouteKind::VELOCITY_CHANGE, VELOCITY_CHANGE_FIELDS, countOf(VELOCITY_CHANGE_FIELDS)},
                                {'n', RouteKind::VELOCITY_NMT, VELOCITY_FIELDS, countOf(VELOCITY_FIELDS)},
                                {'a', RouteKind::ARM_MOVE_PAIR, ARM_MOVE_PAIR_FIELDS, countOf(ARM_MOVE_PAIR_FIELDS)},
                                {'e', RouteKind::ARM_VELOCITY_PAIR, ARM_VELOCITY_FIELDS, countOf(ARM_VELOCITY_FIELDS)},
                                // Prompt 57: `Ts`, one explicit save parameters.
                                {'s', RouteKind::SAVE, SAVE_FIELDS, countOf(SAVE_FIELDS)},
                                // Prompt 57: `Tr`, the release trials.
                                {'r', RouteKind::RELEASE, RELEASE_FIELDS, countOf(RELEASE_FIELDS)},
                                // Prompt 61: `Tf`, one explicit factory restore; the save's fields.
                                // The optional last field replaceBackup (fix round f2), as TY's allowChanges.
                                {'f', RouteKind::RESTORE, SAVE_FIELDS, countOf(SAVE_FIELDS)},
                                // Fix round f2: `Tc`, the read-only backup compare; a read's fields.
                                {'c', RouteKind::BACKUP_COMPARE, READ_FIELDS, countOf(READ_FIELDS)},
                                {'i', RouteKind::LIMITS_SNAPSHOT, READ_FIELDS, countOf(READ_FIELDS)},
                                {'j', RouteKind::INPUT_TRIAL, INPUT_TRIAL_FIELDS, countOf(INPUT_TRIAL_FIELDS)},
                                // Protocol 21 (backlog S19): `Tk`, the read-only standstill acknowledgment;
                                // a save's fields and the optional last field acknowledgeFault (2026-12-10).
                                {'k', RouteKind::ACKNOWLEDGE_STANDSTILL, SAVE_FIELDS, countOf(SAVE_FIELDS)}};
static_assert(sizeof GRAMMARS / sizeof GRAMMARS[0] == unsigned(RouteKind::ACKNOWLEDGE_STANDSTILL),
              "one grammar per route");
// The host line numbers these as the library declares them.
static_assert(unsigned(L::StatusLayout::EN86) == 1 && unsigned(L::StatusLayout::ZH86) == 2 &&
                  unsigned(L::StatusLayout::ZH57) == 3 && unsigned(L::StatusLayout::OP86) == 4 &&
                  unsigned(L::StopKind::HALT) == 0 && unsigned(L::StopKind::QUICK_STOP) == 1 &&
                  unsigned(L::HomingMethod::NEGATIVE_LIMIT) == 17 && unsigned(L::HomingMethod::POSITIVE_LIMIT) == 18 &&
                  unsigned(L::HomingMethod::POSITIVE_ORIGIN) == 24 && unsigned(L::HomingMethod::NEGATIVE_ORIGIN) == 29,
              "the host line numbers StatusLayout and HomingMethod as declared; stop kinds are 1 and 2 on it");
// One field's value, read from or written to the plan through its declared width.
int64_t load(const RoutePlan& p, const Field& f) {
    const unsigned char* at = reinterpret_cast<const unsigned char*>(&p) + f.offset;
    if (f.width == 1) {
        uint8_t v;
        std::memcpy(&v, at, 1); // Also the bool attended, which holds 0 or 1.
        return v;
    }
    if (f.width == 2) {
        uint16_t v;
        std::memcpy(&v, at, 2);
        return v;
    }
    if (f.low < 0) {
        int32_t v;
        std::memcpy(&v, at, 4);
        return v;
    }
    uint32_t v;
    std::memcpy(&v, at, 4);
    return v;
}
void store(RoutePlan& p, const Field& f, int64_t value) {
    unsigned char* at = reinterpret_cast<unsigned char*>(&p) + f.offset;
    if (f.width == 1) {
        const uint8_t v = uint8_t(value);
        std::memcpy(at, &v, 1);
    } else if (f.width == 2) {
        const uint16_t v = uint16_t(value);
        std::memcpy(at, &v, 2);
    } else {
        const uint32_t v = uint32_t(value); // A signed field's two's complement, as int32_t holds it.
        std::memcpy(at, &v, 4);
    }
}
// One decimal field and its separator. Digits only, a minus only where signed, ten digits at most.
bool field(const char*& p, const char* end, const Field& spec, bool last, int64_t& output) {
    bool negative = false;
    if (spec.low < 0 && p < end && *p == '-') {
        negative = true;
        ++p;
    }
    if (p == end || *p < '0' || *p > '9')
        return false;
    int64_t value = 0;
    unsigned digits = 0;
    while (p < end && *p >= '0' && *p <= '9') {
        if (++digits > 10)
            return false;
        value = value * 10 + (*p++ - '0');
    }
    if (negative)
        value = -value;
    if (value < spec.low || value > spec.high)
        return false;
    if (last) {
        if (p != end)
            return false;
    } else {
        if (p == end || *p != ',')
            return false;
        ++p;
    }
    output = value;
    return true;
}
// A planned stop names all of its policy; no stop names none of it. `cycles` bounds stopAfter.
bool stopPolicyValid(const RoutePlan& p, unsigned cycles) {
    return p.stopKind ? p.stopAfter && p.stopAfter <= cycles && p.stopDeadlineMs && p.stopIntervalMs >= 10 &&
                            (!p.bestEffortMs || p.bestEffortMs >= p.stopDeadlineMs)
                      : !p.stopAfter && !p.stopDeadlineMs && !p.bestEffortMs && !p.stopIntervalMs;
}
// Terminals each plan can produce at most, against ROUTE_TERMINALS. A session action's observation
// cycles are bounded by its deadline over its interval, plus the immediate first cycle(s). A stop cycle
// reads MONITORS and STATUS, five fields, and two FEEDBACK fields more once a QUICK_STOP observes
// standstill by 6064 and 606C (released, low bits 000, running still set), so seven are bounded.
unsigned stopTerminals(uint32_t deadlineMs, uint32_t intervalMs) {
    return 1 + 7 * (1 + deadlineMs / intervalMs) + 2; // Word, cycles, a held best-effort pair.
}
// ENABLE start 2 (RELEASED): the QUICK_STOP the route sends itself once the enable failed
// after its word 15 may have reached the drive, which then may be enabled and moving to a retained 607A
// target. Application policy, not a drive timing: the planned stop budget record 2108's quick stop
// completed in (sd=1500, si=500), with the best-effort 000B allowed to the same deadline. Every start 2
// plan reserves its terminals and time, used or not.
constexpr uint32_t ENABLE_STOP_MS = 1500, ENABLE_STOP_INTERVAL_MS = 500;
bool enableStopPlanned(const RoutePlan& p) { return p.kind == RouteKind::ENABLE && p.start == 2; }
// MODE_ONE and MODE_THREE: the typed mode select's deadline after its request, in milliseconds. Its write and
// one seven-field cycle at the full route budgets always fit, then the stated cycles of intervals; the route
// withdraws it locally once the stated cycles reported no mode change (serviceAction).
uint64_t modeSelectSpanMs(const RoutePlan& p, uint32_t timeoutUs) {
    return 8 * M::serviceBudgetUs(timeoutUs) / 1000u + uint32_t(p.cycles) * p.intervalMs;
}
// VELOCITY, VELOCITY_CHANGE and VELOCITY_NMT: the interval between the observation cycles of the run's own
// stop at or after its due time, in milliseconds, as the library's velocityStopIntervalUs gives it; 0 on
// the line keeps the run's interval (protocol 21, backlog S19). S16's fallback stop reads at it too.
uint32_t velocityStopMs(const RoutePlan& p) { return p.stopIntervalMs ? p.stopIntervalMs : p.intervalMs; }
// The running and stop cycle starts a velocity plan can produce, for a plan routePlanValid admits. An early
// own stop keeps the run's interval and its original deadline: with the running cycles before it, at most
// ceil(deadline/interval). A stop at or after due follows at most ceil(duration/interval)-1 running cycles,
// each an interval after the last, and starts at most ceil((deadline-duration)/stop interval) of its own,
// the last perhaps cut short at the deadline. With the stop interval equal to the run's, the second bound
// never exceeds the first.
uint32_t velocityCycles(const RoutePlan& p) {
    const uint32_t stop = velocityStopMs(p);
    const uint32_t joint = (p.deadlineMs + p.intervalMs - 1) / p.intervalMs;
    const uint32_t due = (p.durationMs + p.intervalMs - 1) / p.intervalMs - 1 +
                         (p.deadlineMs - p.durationMs + stop - 1) / stop;
    return joint > due ? joint : due;
}
uint64_t stopSpanUs(const RoutePlan& p);
unsigned terminalBound(const RoutePlan& p) {
    switch (p.kind) {
    case RouteKind::READ_ACTIONS:
        return 9 + 3 + 3 + 7;
    case RouteKind::READ_IO:
        return 7 + 9 + 4 + 7 + 3 + 7;
    case RouteKind::READ_TUNING:
        return 7 + 6 + 6 + 12 + 7 + 7;
    case RouteKind::READ_HISTORY:
        // The full read, 1003:00 and at most four entries (a larger count fails the read), 1001 and 603F.
        return 9 + 1 + 4 + 2;
    case RouteKind::MODE_ONE:
        // Identity (prompt 57: the mode select compares it), the reads of READ_ACTIONS less its image, a
        // second full read, then the typed mode select: its 6060 and at most the stated seven-field cycles
        // (the route withdraws it after them), plus one cycle of margin.
        return 9 + 15 + 9 + 1 + 7u * (p.cycles + 1u);
    case RouteKind::ENABLE:
        // Identity (prompt 57: the enable compares it), the full read, 607A and 60FF, three words and their
        // cycles.
        return 9 + 9 + 2 + 3 + 7 * (3 + p.deadlineMs / p.intervalMs) +
               (enableStopPlanned(p) ? stopTerminals(ENABLE_STOP_MS, ENABLE_STOP_INTERVAL_MS) : 3);
    case RouteKind::STOP:
        return 5 + stopTerminals(p.deadlineMs, p.intervalMs);
    case RouteKind::POSITION_CHANGE:
        return 2 + 9 + 3 + 1 + 5 + 2 + 7 + 4 + 7u * p.cycles + stopTerminals(p.stopDeadlineMs, p.stopIntervalMs);
    case RouteKind::POSITION:
    case RouteKind::RELATIVE:
        return 2 + 9 + 3 + 1 + 5 + 7u * p.cycles +
               (p.stopKind ? stopTerminals(p.stopDeadlineMs, p.stopIntervalMs) : 0);
    case RouteKind::REARM:
        return 9 + 1 + 7u * p.cycles;
    case RouteKind::RELEASED_QUICK:
        // Two full reads, the 000B and its cycles.
        return 9 + 9 + 1 + 7u * p.cycles;
    case RouteKind::SETTINGS_2202:
        // SOFT_LIMITS (2202, 607D:00..02), STATUS and MONITORS, the 2202 write and the group's readback.
        return 4 + 5 + 1 + 4;
    case RouteKind::IO_DI3:
        // IO_INPUT_CONFIGURATION (2400:00..08), STATUS and MONITORS, the one changed field's write, the
        // group's readback, then MONITORS and INPUTS once.
        return 9 + 5 + 1 + 9 + 4;
    case RouteKind::SUBDIVISION:
        // DRIVER (2200, 2201), STATUS and MONITORS, the 2201 write, the group's readback, DRIVER once more.
        return 2 + 5 + 1 + 2 + 2;
    case RouteKind::LOOP:
        // CONTROL (2500, 2501), STATUS and MONITORS, the 2500 write, the group's readback, CONTROL once more.
        return 2 + 5 + 1 + 2 + 2;
    case RouteKind::WORD67:
        // Two full reads, the 0006 and its cycles, the 0007 and its cycles.
        return 9 + 9 + 1 + 7u * p.wordCycles + 1 + 7u * p.cycles;
    case RouteKind::MOVE:
        // Identity, full read (two for a relative move), four parameters, the trigger, the move's
        // cycles (one begins at most every interval, plus one cut short at the deadline) and its rearm.
        // An observer node adds its check read and one image cycle at most every interval while the
        // move or its planned stop runs, plus one cut short at the end.
        return 2 + 9 + 9 + (p.travelCase ? 31 : p.relativeBase ? 9 : 0) + 4 + 1 + 7 * (2 + p.deadlineMs / p.intervalMs) + 1 +
               (p.stopKind ? stopTerminals(p.stopDeadlineMs, p.stopIntervalMs) : 0) +
               (p.observer ? 9 + 7 * (2 + (p.deadlineMs + uint32_t(stopSpanUs(p) / 1000)) / p.intervalMs) : 0);
    case RouteKind::COUNTER_ZERO:
        // MONITORS, STATUS and FEEDBACK; 0, 1, 0; then cycles of the same seven fields to the deadline.
        return 7 + 3 + 7 * (2 + p.deadlineMs / p.intervalMs);
    case RouteKind::CLEAR_ALARM:
        // ERRORS, 1003:00 and at most four entries, MONITORS, STATUS and FEEDBACK; 1, 0; cycles of
        // MONITORS and STATUS to the deadline; then ERRORS once.
        return 2 + 5 + 5 + 2 + 2 + 5 * (2 + p.deadlineMs / p.intervalMs) + 2;
    case RouteKind::MODE_THREE:
        // Identity, two full reads, then the typed mode select, bounded as MODE_ONE's.
        return 9 + 9 + 9 + 1 + 7u * (p.cycles + 1u);
    case RouteKind::MODE_PROBE:
        // Two full reads, the 6060 write, then a full first cycle and image cycles.
        return 9 + 9 + 1 + 9 + 7u * (p.cycles - 1u);
    case RouteKind::VELOCITY_NMT:
    case RouteKind::VELOCITY_CHANGE:
    case RouteKind::VELOCITY:
        // Identity and full read; 60FF, 6083, 6084; 6, 7, 15, each followed by one seven-field cycle; at
        // most ROUTE_VELOCITY_WINDOW_CYCLES more after 15. RUNNING waits an interval; an early own stop
        // adds one immediate cycle but keeps the original deadline. velocityCycles bounds their cycle
        // starts, an incomplete final cycle included, and the own stop's at or after due at its own
        // interval (S19). S16's separate fallback has at most ceil(duration/interval)-1 running plus
        // ceil(stop span/stop interval) stop cycles, within the same bound. Three extra terminals cover a
        // stop word and held pair.
        // Up to five unsent stop attempts instead have no stop cycles: admitting the first drops
        // 000F evidence, and one unused seven-field cycle covers the two extra attempts. The drive
        // already reads mode 3, so no mode write or mode cycle. Runtime maxPolls is unchanged.
        return (p.kind == RouteKind::VELOCITY_CHANGE ? 8u : 0u) + (p.travelCase ? 22u : 0u) +
               2 + 9 + 9 + 3 + 3 + 7 * 3 + 7 * ROUTE_VELOCITY_WINDOW_CYCLES +
               7 * velocityCycles(p) + 3;
    case RouteKind::HOME:
        // Identity, IO_INPUT_CONFIGURATION (2400:00..08), the full read and DRIVER (2200, 2201). No write.
        return 9 + 9 + 9 + 2;
    case RouteKind::VELOCITY_TARGET:
        // Two full reads, the 60FF write, its upload, one more full read.
        return 9 + 9 + 1 + 1 + 9;
    case RouteKind::ARM_MOVE:
        // MOVE's identity and full read, two for a relative base; nothing else.
        return 2 + 9 + 9 + (p.relativeBase ? 9 : 0);
    case RouteKind::ARM_VELOCITY:
        return 2 + 9 + 9;
    case RouteKind::ARM_WITNESS:
        return 9 + 9;
    case RouteKind::ARM_MOVE_PAIR:
    case RouteKind::ARM_VELOCITY_PAIR:
        // Each node's identity and full read; absolute moves only, so one full read each.
        return 2 * (2 + 9 + 9);
    case RouteKind::CONTROLWORD:
        // The full read, the one word, seven-field cycles, the final full read.
        return 9 + 1 + 7u * p.cycles + 9;
    case RouteKind::SAVE:
        // Identity, STATUS and MONITORS, MOTION_PARAMETERS, the 2300 read, the one 2300 download, the 2300 read.
        return 9 + 5 + 3 + 1 + 1 + 1;
    case RouteKind::RESTORE:
        // DRIVER, SOFT_LIMITS, IO_INPUT_CONFIGURATION, CONTROL, identity, STATUS and MONITORS, MOTION_PARAMETERS,
        // the 2300 read, the one 2300 download, the 2300 read.
        return 2 + 4 + 9 + 2 + 9 + 5 + 3 + 1 + 1 + 1;
    case RouteKind::BACKUP_COMPARE:
        // DRIVER, SOFT_LIMITS, IO_INPUT_CONFIGURATION, CONTROL, MOTION_PARAMETERS; no write.
        return 2 + 4 + 9 + 2 + 3;
    case RouteKind::LIMITS_SNAPSHOT:
        // Identity, IO_INPUT_CONFIGURATION, full state plus raw 60FD, HOMING and SOFT_LIMITS.
        return 9 + 9 + 10 + 6 + 4;
    case RouteKind::INPUT_TRIAL:
        return 9 + 9 + 10 + 10 + 3 * 10 + 9 + 10 + 10 + 10;
    case RouteKind::ACKNOWLEDGE_STANDSTILL:
        // Two full reads; no write.
        return 9 + 9;
    case RouteKind::RELEASE:
        // Identity, CONTROL, the full read, the one word, at most the stated seven-field cycles and one of
        // margin.
        return 9 + 2 + 9 + 1 + 7u * (p.cycles + 1u);
    default:
        return ROUTE_TERMINALS + 1;
    }
}
// A planned stop's whole span after its request: the sequenced deadline or the later best effort.
uint64_t stopSpanUs(const RoutePlan& p) {
    return p.stopKind ? uint64_t(p.bestEffortMs > p.stopDeadlineMs ? p.bestEffortMs : p.stopDeadlineMs) * 1000 : 0;
}
// POSITION or RELATIVE with a planned stop: the latest that stop can end, after the first write. The
// writes share one operation deadline. Each route cycle before the stop begins at most an interval, or one read's
// operation deadline, after the previous one; a read that misses its deadline ends the route with no
// stop. The stop is asked for when cycle stopAfter has been read.
uint64_t positionStopUs(const RoutePlan& p) {
    const uint64_t interval = uint64_t(p.intervalMs) * 1000;
    const uint64_t cycle = interval > ROUTE_OPERATION_US ? interval : uint64_t(ROUTE_OPERATION_US);
    return ROUTE_OPERATION_US + p.stopAfter * cycle + stopSpanUs(p);
}
// Longest time a plan's own steps or session action can need after admission, in milliseconds.
uint64_t durationBound(const RoutePlan& p, uint32_t timeoutUs) {
    const uint32_t stop = uint32_t(stopSpanUs(p) / 1000);
    switch (p.kind) {
    case RouteKind::ENABLE:
        return p.deadlineMs + (enableStopPlanned(p) ? ENABLE_STOP_MS : 0);
    case RouteKind::COUNTER_ZERO:
    case RouteKind::CLEAR_ALARM:
    case RouteKind::VELOCITY_NMT:
    case RouteKind::VELOCITY_CHANGE:
    case RouteKind::VELOCITY:
        return p.deadlineMs;
    case RouteKind::STOP:
        return p.bestEffortMs > p.deadlineMs ? p.bestEffortMs : p.deadlineMs;
    case RouteKind::POSITION:
    case RouteKind::RELATIVE: {
        const uint32_t cycles = p.cycles * p.intervalMs + stop;
        const uint32_t planned = p.stopKind ? uint32_t(positionStopUs(p) / 1000) : 0;
        return cycles > planned ? cycles : planned;
    }
    case RouteKind::POSITION_CHANGE:
        return p.durationMs + stop;
    case RouteKind::MOVE:
        return p.deadlineMs + stop;
    case RouteKind::MODE_ONE:
    case RouteKind::MODE_THREE:
    case RouteKind::RELEASE:
        return modeSelectSpanMs(p, timeoutUs);
    case RouteKind::MODE_PROBE:
    case RouteKind::REARM:
    case RouteKind::RELEASED_QUICK:
    case RouteKind::CONTROLWORD:
        return p.cycles * p.intervalMs;
    case RouteKind::WORD67:
        return (p.wordCycles + p.cycles) * p.intervalMs;
    default:
        return 0;
    }
}
} // namespace

const char* routeName(RouteKind kind) noexcept {
    return unsigned(kind) < sizeof names / sizeof names[0] ? names[unsigned(kind)] : "none";
}
bool controlwordReviewed(uint16_t word) noexcept {
    for (uint16_t reviewed : REVIEWED_CONTROLWORDS)
        if (word == reviewed)
            return true;
    return false;
}
bool parseRouteCommand(const char* text, size_t size, RoutePlan& output) noexcept {
    if (!text || size < 2 || size > ROUTE_LINE)
        return false;
    const Grammar* grammar = nullptr;
    for (const Grammar& g : GRAMMARS)
        if (g.letter == text[0])
            grammar = &g;
    if (!grammar)
        return false;
    RoutePlan plan;
    plan.kind = grammar->kind;
    const char* p = text + 1;
    const char* end = text + size;
    const bool arm = plan.kind == RouteKind::ARM_MOVE || plan.kind == RouteKind::ARM_VELOCITY;
    // POSITION and RELATIVE take prompt 55's optional trigger response budget as one more last field.
    const bool position = plan.kind == RouteKind::POSITION || plan.kind == RouteKind::RELATIVE;
    unsigned commas = 0;
    for (const char* q = p; q != end; ++q)
        commas += *q == ',';
    const bool restore = plan.kind == RouteKind::RESTORE;
    // ACKNOWLEDGE_STANDSTILL's optional last field acknowledgeFault (2026-12-10, A3), as RESTORE's.
    const bool acknowledge = plan.kind == RouteKind::ACKNOWLEDGE_STANDSTILL;
    const bool guard = plan.kind == RouteKind::ENABLE || plan.kind == RouteKind::VELOCITY;
    const bool travel = (plan.kind == RouteKind::MOVE || plan.kind == RouteKind::VELOCITY) &&
                        commas == unsigned(grammar->count) + 2;
    const bool extra = travel || ((arm || position || restore || acknowledge || guard) && commas == grammar->count);
    for (unsigned i = 0; i < grammar->count; ++i) {
        int64_t value = 0;
        if (!field(p, end, grammar->fields[i], i + 1 == grammar->count && !extra, value))
            return false;
        store(plan, grammar->fields[i], value);
    }
    if (travel) {
        for (unsigned i = 0; i < 3; ++i) {
            int64_t value = 0;
            if (!field(p, end, TRAVEL_FIELDS[i], i == 2, value))
                return false;
            store(plan, TRAVEL_FIELDS[i], value);
        }
    } else if (extra && position) {
        int64_t value = 0;
        const Field trigger = {uint16_t(offsetof(RoutePlan, triggerResponseUs)),
                               uint8_t(sizeof(plan.triggerResponseUs)), ROUTE_TRIGGER_RESPONSE_MINIMUM_US,
                               ROUTE_TRIGGER_RESPONSE_MAXIMUM_US};
        if (!field(p, end, trigger, true, value))
            return false;
        store(plan, trigger, value);
    } else if (extra && guard) {
        int64_t value = 0;
        const Field flags = {uint16_t(offsetof(RoutePlan, guardExperiments)), 1, 0, 6};
        if (!field(p, end, flags, true, value))
            return false;
        store(plan, flags, value);
    } else if (extra && restore) {
        int64_t value = 0;
        const Field replace = {uint16_t(offsetof(RoutePlan, replaceBackup)), uint8_t(sizeof(plan.replaceBackup)), 0, 1};
        if (!field(p, end, replace, true, value))
            return false;
        store(plan, replace, value);
    } else if (extra && acknowledge) {
        int64_t value = 0;
        const Field fault = {uint16_t(offsetof(RoutePlan, acknowledgeFault)), uint8_t(sizeof(plan.acknowledgeFault)),
                             0, 1};
        if (!field(p, end, fault, true, value))
            return false;
        store(plan, fault, value);
    } else if (extra) {
        int64_t value = 0;
        const Field allow = {uint16_t(offsetof(RoutePlan, allowChanges)),
                             uint8_t(sizeof(plan.allowChanges)), 0, 1};
        if (!field(p, end, allow, true, value))
            return false;
        store(plan, allow, value);
    }
    if (!routePlanValid(plan))
        return false;
    output = plan;
    return true;
}
bool routePlanValid(const RoutePlan& p) noexcept {
    const Grammar* grammar = nullptr;
    for (const Grammar& g : GRAMMARS)
        if (g.kind == p.kind)
            grammar = &g;
    if (!grammar)
        return false;
    if (p.travelCase) {
        const bool move = p.kind == RouteKind::MOVE;
        if ((!move && p.kind != RouteKind::VELOCITY) || p.travelCase > 5 || move != (p.travelCase <= 3) ||
            p.travelMin > p.travelMax || !p.stopKind || p.rpm > 60 || p.guardExperiments || p.rangeProbe ||
            p.reverse || p.relativeBase || p.observer ||
            (move ? p.deadlineMs > 3000 || p.stopDeadlineMs > 3000 || p.bestEffortMs > 3000
                  : p.durationMs > 3000 || p.deadlineMs - p.durationMs > 3000 ||
                    uint64_t(p.rpm) * p.deadlineMs > 15000))
            return false;
        if (move) {
            const bool inside = p.target >= p.travelMin && p.target <= p.travelMax;
            const bool startInside = p.startPosition >= p.travelMin && p.startPosition <= p.travelMax;
            if (inside != (p.travelCase != 2) || startInside != (p.travelCase != 3) || p.target == p.startPosition)
                return false;
        }
    }
    for (unsigned i = 0; i < grammar->count; ++i) {
        const Field& f = grammar->fields[i];
        const int64_t value = load(p, f);
        if (value < f.low || value > f.high)
            return false;
    }
    if (p.guardExperiments &&
        (!p.attended || (p.guardExperiments > 3 &&
                         !(p.guardExperiments == 6 && p.kind == RouteKind::ENABLE && p.start == 2)) ||
         (p.kind != RouteKind::VELOCITY && p.kind != RouteKind::ENABLE) ||
         ((p.guardExperiments & 1u) && (p.kind != RouteKind::VELOCITY || !p.rangeProbe))))
        return false;
    if (p.allowChanges && p.kind != RouteKind::ARM_MOVE && p.kind != RouteKind::ARM_VELOCITY)
        return false;
    if (p.replaceBackup && p.kind != RouteKind::RESTORE)
        return false;
    if (p.acknowledgeFault && p.kind != RouteKind::ACKNOWLEDGE_STANDSTILL)
        return false;
    if (p.triggerResponseUs && (p.kind != RouteKind::POSITION && p.kind != RouteKind::RELATIVE))
        return false;
    if (p.triggerResponseUs &&
        (p.triggerResponseUs < ROUTE_TRIGGER_RESPONSE_MINIMUM_US || p.triggerResponseUs > ROUTE_TRIGGER_RESPONSE_MAXIMUM_US))
        return false;
    switch (p.kind) {
    case RouteKind::INPUT_TRIAL:
        if (p.inputEdit == 2)
            return p.attended && p.input < 3 && p.inputValue == 1;
        return p.attended && p.input >= 3 && (p.inputEdit ? p.inputValue <= 1 : p.inputValue <= 3 || p.inputValue >= 7);
    case RouteKind::POSITION_CHANGE: {
        const bool field = p.changeCase == 1 || p.changeCase == 5 ? p.changeValue >= 1 && p.changeValue <= 3000
                           : rampChange(p.changeCase)             ? p.changeValue >= 1 && p.changeValue <= 2000
                                                                  : p.changeValue == 0;
        const bool target = retargetChange(p.changeCase) ? p.replacementTarget > p.startPosition
                                                         : p.replacementTarget == 0;
        return p.target > p.startPosition && field && target && p.changeAfterCycle + 2u <= p.cycles &&
               ((p.changeCase > 3 && p.changeCase != 8) || p.stopKind == 2) &&
               p.bestEffortMs >= p.stopDeadlineMs;
    }
    case RouteKind::MODE_PROBE:
        return probeMode(p.modeRaw);
    case RouteKind::ENABLE:
        // A released start's shaft basis is the released report itself, so the line carries FREE: read
        // from the drive at the user's instruction of 2026-11-10, never felt. HOLDING would contradict it.
        // Start 1, the measured power-up start, consults no shaft: 0 records none (fix round c).
        return p.start != 2 || p.shaft == 1;
    case RouteKind::STOP:
        return !p.bestEffortMs || p.bestEffortMs >= p.deadlineMs;
    case RouteKind::POSITION:
        return stopPolicyValid(p, p.cycles);
    case RouteKind::RELATIVE:
        // A zero displacement writes nothing a base could be measured from (R-08).
        return p.target && stopPolicyValid(p, p.cycles);
    case RouteKind::MOVE: {
        // A signal value outside its own mask can never be reported; the library refuses it too. An
        // ACTUAL witness is the start position both fresh reads show, and an absolute move has none.
        const bool base = p.relativeBase == 0 ? p.base == 0 : p.relativeBase == 1 ? p.base == p.startPosition : true;
        // An observer is the other node, never the moving one.
        return !(p.acceptValue & ~p.acceptMask) && !(p.completeValue & ~p.completeMask) && base &&
               (!p.relativeBase || p.target) && p.observer != p.node && stopPolicyValid(p, 16);
    }
    case RouteKind::VELOCITY_NMT:
    case RouteKind::VELOCITY_CHANGE:
    case RouteKind::VELOCITY:
        // The duration starts at preparation and must end before the run's deadline; ZH57 is no 86C
        // dialect, which the library refuses too. Above the documented 3000 rpm only as the prompt 59 range
        // probe, whose ramps the library requires at least VELOCITY_RANGE_PROBE_MINIMUM_RAMP_MS: refused
        // here as the library would refuse it, before the line is counted.
        // A nonzero stop interval is at least the 10 ms every other planned stop needs. A QUICK_STOP needs two
        // checks after due (S19), so the time after due must exceed its stop interval; the library further
        // refuses one that cannot hold fifteen service budgets beside it, which needs the binding's timeout.
        return (p.kind != RouteKind::VELOCITY_NMT ||
                (p.rpm >= 6 && p.rpm <= 30 && !p.rangeProbe && !p.reverse && p.stopKind == 2 &&
                 p.intervalMs >= 4000 && p.trial <= (UINT32_MAX - 1u) / 2u)) &&
               (p.kind != RouteKind::VELOCITY_CHANGE ||
                (p.newPositiveRpm >= 1 && p.newPositiveRpm <= L::VELOCITY_EXPERIMENT_MAXIMUM_RPM &&
                 p.rpm <= L::VELOCITY_EXPERIMENT_MAXIMUM_RPM && !p.rangeProbe && !p.reverse &&
                 p.changeAfterMs < p.durationMs)) &&
               p.durationMs < p.deadlineMs && p.layout != unsigned(L::StatusLayout::ZH57) &&
               (!p.stopIntervalMs || p.stopIntervalMs >= 10) &&
               (p.stopKind != 2 || p.deadlineMs - p.durationMs > velocityStopMs(p)) &&
               (p.rangeProbe ? p.rampUpMs >= L::VELOCITY_RANGE_PROBE_MINIMUM_RAMP_MS &&
                                   p.rampDownMs >= L::VELOCITY_RANGE_PROBE_MINIMUM_RAMP_MS
                             : p.rpm <= 3000);
    case RouteKind::HOME:
        return p.method == 17 || p.method == 18 || p.method == 24 || p.method == 29;
    case RouteKind::RELEASE:
        // The experiment's two words only; no word without the experiment.
        return p.releaseExperiment ? p.releaseWord == 0 || p.releaseWord == 6 : p.releaseWord == 0;
    case RouteKind::ARM_MOVE: {
        // MOVE's own evidence rules, and a stop budget the console's stop requests can use whole.
        const bool base = p.relativeBase == 0 ? p.base == 0 : p.relativeBase == 1 ? p.base == p.startPosition : true;
        return !(p.acceptValue & ~p.acceptMask) && !(p.completeValue & ~p.completeMask) && base &&
               p.stopIntervalMs >= 10 && (!p.bestEffortMs || p.bestEffortMs >= p.stopDeadlineMs);
    }
    case RouteKind::ARM_VELOCITY:
    case RouteKind::ARM_VELOCITY_PAIR:
        return p.layout != unsigned(L::StatusLayout::ZH57) && p.stopIntervalMs >= 10 &&
               (!p.bestEffortMs || p.bestEffortMs >= p.stopDeadlineMs);
    case RouteKind::ARM_MOVE_PAIR:
        // ARM_MOVE's rules for an absolute move on each node: no relative base, whose witness a pair would
        // need twice.
        return !(p.acceptValue & ~p.acceptMask) && !(p.completeValue & ~p.completeMask) && !p.relativeBase &&
               !p.base && p.stopIntervalMs >= 10 && (!p.bestEffortMs || p.bestEffortMs >= p.stopDeadlineMs);
    case RouteKind::CONTROLWORD:
        // Only the reviewed set: 0..128 on the line also holds 0007, 000F, 001F and every unreviewed word.
        return controlwordReviewed(p.controlword);
    default:
        return true;
    }
}
uint32_t routeLineCrc(const char* text, size_t size) noexcept {
    // The command byte first, as the host sent it, then the line: the library's record CRC.
    return L::crc32Ieee(L::crc32Ieee(0, "T", 1), text, size);
}
bool checkRouteIntegrity(const char* text, size_t size, size_t& body) noexcept {
    // `,K` and eight lowercase hexadecimal digits close the line; nothing may follow them.
    if (!text || size < 11 || size > ROUTE_LINE)
        return false;
    const char* field = text + size - 10;
    if (field[0] != ',' || field[1] != 'K')
        return false;
    uint32_t stated = 0;
    for (unsigned i = 2; i < 10; ++i) {
        const char c = field[i];
        const unsigned digit = c >= '0' && c <= '9' ? unsigned(c - '0') : c >= 'a' && c <= 'f' ? unsigned(c - 'a' + 10) : 16u;
        if (digit > 15)
            return false;
        stated = stated << 4 | digit;
    }
    if (routeLineCrc(text, size - 10) != stated)
        return false;
    body = size - 10;
    return true;
}

bool parseTrialControl(const char* text, size_t size, char& action, unsigned& node, uint32_t& trial) noexcept {
    if (!text || size < 5 || text[0] != '!' || (text[1] != 'd' && text[1] != 'r')) return false;
    const char* p = text + 2;
    const char* end = text + size;
    int64_t address = 0, id = 0;
    const Field addressField = {0, 0, 1, 127}, trialField = {0, 0, 1, UINT32_MAX};
    if (!field(p, end, addressField, false, address) || !field(p, end, trialField, true, id)) return false;
    action = text[1];
    node = unsigned(address);
    trial = uint32_t(id);
    return true;
}
BenchRoute::BenchRoute(FirmwareProbe& firmware, C::SdoClient& services,
                       const RouteCallbacks& callbacks, RouteRecord* storage) noexcept
    : firmware_(firmware), services_(services), callbacks_(callbacks) { bindRecordStorage(storage); }
BenchRoute::~BenchRoute() {
    if (summaryStorage_) summaryAllocator_.release(summaryAllocator_.context, summaryStorage_);
}
uint8_t BenchRoute::pairNode(unsigned node) const noexcept {
    uint8_t other = 0;
    for (unsigned slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
        const auto* entry = firmware_.nodes().entry(slot);
        if (entry && entry->nodeId != node && firmware_.nodes().controlled(slot)) {
            if (other) return 0;
            other = entry->nodeId;
        }
    }
    return other;
}
bool BenchRoute::bindRecordStorage(RouteRecord* storage) noexcept {
    if (storage == record_)
        return true;
    if (occupied_ || (storage &&
        (reinterpret_cast<uintptr_t>(storage) % alignof(RouteRecord) ||
         storageOverlaps(storage, sizeof *storage, this, sizeof *this) ||
         storageOverlaps(storage, sizeof *storage, &firmware_, sizeof firmware_) ||
         storageOverlaps(storage, sizeof *storage, &services_, sizeof services_) ||
         (work_ && storageOverlaps(storage, sizeof *storage, work_, sizeof *work_)))))
        return false;
    for (unsigned i = 0; storage && i < BENCH_ROUTE_SLOTS; ++i)
        if (sessions_[i] && storageOverlaps(storage, sizeof *storage, sessions_[i], sizeof *sessions_[i]))
            return false;
    record_ = storage;
    return true;
}
bool BenchRoute::preflight(SequenceId sequence, const C::SdoTransfer& transfer,
                           uint64_t now) noexcept {
    // Positive ownership precedes the session's permissive preflight. An unrelated producer
    // cannot borrow a session's default acceptance to send an unnotified settings write.
    for (unsigned slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
        AxisSession* session = sessions_[slot];
        if (!session || !session->ownsDownload(sequence, transfer))
            continue;
        const bool routeWork = active() && pending_ && sameDownload(expected_, transfer);
        const bool actionWork =
            (session->enableActive() && transfer.operation == session->enableAction().operation) ||
            (session->clearActive() && transfer.operation == session->clearAction().operation) ||
            (session->moveActive() && transfer.operation == session->moveAction().operation) ||
            (session->velocityActive() && transfer.operation == session->velocityAction().operation) ||
            (session->homeActive() && transfer.operation == session->homeAction().operation) ||
            (session->stopActive() &&
             (transfer.operation == session->stopAction(L::StopKind::HALT).operation ||
              transfer.operation == session->stopAction(L::StopKind::QUICK_STOP).operation));
        if (!routeWork && !actionWork)
            return false;
        // The cancellation experiment must never reach 000F, even if a service
        // gap consumed the whole interval between observing 0007 and dispatch.
        if (active() && record_->plan.guardExperiments == 6 && session == &axis()) {
            if (session->enableActive() && transfer.index == 0x6040 && transfer.data[0] == 15)
                return false;
            if (session->clearActive()) {
                const auto& c = session->enableAction();
                const auto& step = c.enable.steps[1];
                if (!step.present || step.statusword != 0x8033 || step.monitor != 1 || step.velocity ||
                    c.outcome != M::ActionOutcome::CANCELLED || !c.commandHistory[1].protocolAcknowledged ||
                    c.commandHistory[2].transmissionPossible || transfer.index != 0x6040 ||
                    transfer.size != 2 || transfer.data[0] || transfer.data[1])
                    return false;
            }
        }
        if (active() && (record_->plan.travelCase == 2 || record_->plan.travelCase == 4) &&
            (session->moveActive() || session->velocityActive()) && !session->stopActive())
            return false; // Negative B4 cases must never hand a motion download to the controller.
        if (!session->preflight(sequence, transfer, now, unhandledFault(slot)))
            return false;
        if (routeWork && !checkPositionPulse(now))
            return false;
        if (routeWork && record_->plan.kind == RouteKind::POSITION_CHANGE) {
            if (now >= record_->changeStopDueUs)
                return false;
            if ((steps_[stepIndex_].kind == STEP_CHANGE_FALL || steps_[stepIndex_].kind == STEP_CHANGE_WRITES) &&
                checkPositionChange(now))
                return false;
        }
        if (routeWork && isSettings(record_->plan.kind)) {
            return noteSettings(sequence, transfer, now);
        }
        if (routeWork && isPersistence(record_->plan.kind))
            return noteSave(sequence, transfer, now);
        return true;
    }
    return false;
}
// The route's own EMCY policy, as capture() applies it: a nonzero error code is a fault, zero the
// no-error form. The node keeps only its newest EMCY, so several since the last handled one count
// as a fault unless that one alone arrived and is the no-error form. Outside a route there is no
// policy.
bool BenchRoute::unhandledFault(uint8_t slot) const noexcept {
    const C::NodeSnapshot* node = active() ? services_.node(slot) : nullptr;
    return node && node->emcyCount != emcyBaseline_[slot] &&
           (node->emcyCount != emcyBaseline_[slot] + 1 || node->emcy.errorCode != 0 ||
            ((inputRecoveryNode_ || record_->inputEdited) && record_->plan.kind == RouteKind::INPUT_TRIAL));
}
void BenchRoute::noteEmcyHandled() noexcept {
    for (uint8_t slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot)
        if (const C::NodeSnapshot* node = services_.node(slot))
            emcyBaseline_[slot] = node->emcyCount;
}
// The settings transaction's notice, just before its download may leave: the axis binding advances to
// the next configuration epoch once, so that anything prepared at the old epoch goes stale. The owner
// guards each download once. A refused notice withdraws the download, provably unsent.
bool BenchRoute::noteSettings(SequenceId sequence, const C::SdoTransfer& transfer, uint64_t now) noexcept {
    if (!occupied_ || record_->terminal || !isSettings(record_->plan.kind) || !work_ ||
        steps_[stepIndex_].kind != STEP_SETTINGS || !stepActive_)
        return false;
    const SequenceId own = axis().sequence();
    L::DriverSettingsContext& tx = work_->transaction;
    if (sequence.owner != own.owner || sequence.slot != own.slot || sequence.generation != own.generation ||
        transfer.direction != C::SdoDirection::DOWNLOAD || transfer.operation != tx.operation)
        return false;
    if (!L::noteDriverTransmission(tx, work_->live, work_->binding, now))
        return false;
    if (record_->plan.kind == RouteKind::INPUT_TRIAL) {
        inputRecoveryNode_ = record_->plan.node;
        record_->inputNeedsReview = true;
    }
    return true;
}
bool BenchRoute::attach(unsigned node, AxisSession& session) noexcept {
    if (slotFor(node) >= CAN_RUNTIME_AXES || slotFor(node) >= BENCH_ROUTE_SLOTS || sessions_[slotFor(node)] || session.isOpen() ||
        (record_ && storageOverlaps(record_, sizeof *record_, &session, sizeof session)))
        return false;
    sessions_[slotFor(node)] = &session;
    return true;
}
bool BenchRoute::attachSaveWork(SaveWork& work) noexcept {
    if (save_ || (record_ && storageOverlaps(record_, sizeof *record_, &work, sizeof work)))
        return false;
    save_ = &work;
    return true;
}
// The save's notice, just before its download may leave: the binding advances to the next configuration
// epoch once, so that anything prepared at the old epoch goes stale. A refused notice withdraws the download.
bool BenchRoute::noteSave(SequenceId sequence, const C::SdoTransfer& transfer, uint64_t now) noexcept {
    if (!occupied_ || record_->terminal || !isPersistence(record_->plan.kind) || !work_ || !save_ ||
        steps_[stepIndex_].kind != STEP_SAVE || !stepActive_)
        return false;
    const SequenceId own = axis().sequence();
    const L::PersistenceContext& c = save_->persistence;
    if (sequence.owner != own.owner || sequence.slot != own.slot || sequence.generation != own.generation ||
        transfer.direction != C::SdoDirection::DOWNLOAD || transfer.operation != c.operation)
        return false;
    return L::notePersistenceTransmission(save_->persistence, work_->live, work_->binding, now).isOk();
}
// Prompt 57: prepareSave from the three reads SaveWork holds, on the session's reservation, with no review
// guard set; then its one download, and the route ends with its terminal. Never a second download.
void BenchRoute::serviceSave(uint64_t now) noexcept {
    if (pending_ || record_->terminal)
        return;
    RouteWork& w = *work_;
    L::PersistenceContext& c = save_->persistence;
    if (!stepActive_) {
        if (record_->plan.kind == RouteKind::RESTORE) {
            const PersistenceBackup& b = backups_[slot()];
            record_->backupRecord = b.recordId == record_->plan.trial ? b.recordId : 0;
            record_->backupFields = b.fieldCount;
            record_->backupGroups = b.groupsRead;
            record_->backupUnknownGroups = b.groupsUnknown;
            record_->backupUnknown = b.unknown;
            record_->backupComplete = b.complete;
            // Fix round f2, F-H1: only a drive whose own MONITORS read (this route's STATE step) reports 2100
            // released, the evidence report's S5 condition. As for LOOP: both specimens hold torque at power-up
            // with bit 4 clear, and the factory values the restore writes are unknown (prompt 39).
            if (!(record_->last.monitor & L::MONITOR_RELEASED))
                return finish(RouteFailure::PREREQUISITE, "released", now);
            // F-M6: the backup's typed values reach the host before the download is requested. The hold is
            // bounded; past it the route ends here, before TX.
            if (!record_->backupPrinted) {
                if (!backupPrintDueUs_)
                    backupPrintDueUs_ = now + ROUTE_BACKUP_PRINT_US;
                if (now >= backupPrintDueUs_)
                    return finish(RouteFailure::DEADLINE, "backup-print", now);
                return;
            }
        }
        L::ReadTarget target;
        const SequenceId id = axis().sequence();
        const Sequence* held = firmware_.owner().sequence(id);
        if (!currentTarget(target) || !held)
            return finish(RouteFailure::INVALIDATED, "session", now);
        // The session's reservation, as startSettings builds it, acquired before the three reads.
        L::AxisReservation& live = w.live;
        live.target = target;
        live.model = L::SettingsModel::CL86_C;
        live.owner = firmware_.owner().identity();
        live.sequence = uint32_t(id.slot) + 1;
        live.generation = id.generation;
        live.acquiredUs = held->acquiredUs;
        w.binding = target.channel.binding;
        record_->configurationBefore = record_->configurationAfter = uint32_t(w.binding.configurationGeneration);
        const uint64_t deadline = now + ROUTE_OPERATION_US < cutoffUs_ ? now + ROUTE_OPERATION_US : cutoffUs_;
        const uint32_t operation = deadline > now ? axis().beginOperation(deadline, now) : 0;
        if (!operation)
            return finish(RouteFailure::INVALIDATED, "session", now);
        L::PersistenceReview review; // No review guard: the result names all four in guardsOff.
        review.target = target;
        const bool restore = record_->plan.kind == RouteKind::RESTORE;
        review.kind = restore ? L::PersistenceKind::FACTORY_RESTORE : L::PersistenceKind::SAVE;
        if (restore) {
            // The backup guard stays set. It names this node's backup only when every supported group was
            // recorded in this route; otherwise the record is none and the library refuses before TX.
            const PersistenceBackup& b = backups_[slot()];
            review.guards = L::PERSISTENCE_GUARD_BACKUP;
            review.backupRecord =
                b.recordId == record_->plan.trial && b.groupsRead == BACKUP_GROUPS_SUPPORTED ? b.recordId : 0;
        }
        L::ReadOptions options;
        options.responseTimeoutUs = timing().responseTimeoutUs;
        const M::Status status =
            restore ? L::prepareFactoryRestore(c, live, target, review, save_->prior, operation, record_->plan.trial,
                                               now, deadline, options, settingsAgeUs())
                    : L::prepareSave(c, live, target, review, save_->prior, operation, record_->plan.trial, now,
                                     deadline, options, settingsAgeUs());
        if (!status) {
            record_->statusPresent = true;
            record_->statusCode = uint8_t(status.code);
            record_->statusDetail = status.detail;
            record_->statusMessage = status.msg ? status.msg : "";
            return finish(RouteFailure::REFUSED, restore ? "restore" : "save", now);
        }
        record_->savePrepared = true;
        record_->saveGuardsOff = c.guardsOff;
        stepActive_ = true;
    }
    if (c.state != L::PersistenceState::WRITING) {
        // Acknowledged is protocol success only; a refused or lost reply stays uncertain and ends the route here,
        // where noteEnd records the result and the session follows the epoch. After an acknowledgement the owner
        // and the session follow first, so that 2300 is read at the epoch the download advanced to.
        if (c.state != L::PersistenceState::ACKNOWLEDGED)
            return finish(RouteFailure::SERVICE, c.uncertain ? "uncertain" : "save", now);
        record_->configurationAfter = uint32_t(w.binding.configurationGeneration);
        record_->configurationFollowed = followConfiguration(now);
        if (!record_->configurationFollowed)
            return finish(RouteFailure::INVALIDATED, "follow", now);
        nextStep(now);
        return;
    }
    L::PreparedRead next;
    if (!L::nextPersistence(c, w.live, w.binding, now, next)) {
        L::advancePersistence(c, now >= c.deadlineUs ? M::ReadOutcome::DEADLINE : M::ReadOutcome::INVALIDATED, now);
        finish(now >= c.deadlineUs ? RouteFailure::DEADLINE : RouteFailure::ADMISSION, "next", now);
        return;
    }
    if (next.ready)
        admit(next.transfer, now);
}
// Fix round f2 (F-M6): the re-read against this node's backup, then the typed re-apply plan. No I/O and no
// write: re-applying stays the operator's explicit typed settings writes.
void BenchRoute::compareDone(uint64_t now) noexcept {
    const PersistenceBackup& b = backups_[slot()];
    record_->compareBackupRecord = b.recordId;
    M::Status status = compareBackup(save_->comparison, b, save_->after);
    if (status)
        status = prepareBackupReapply(save_->reapply, b, save_->comparison);
    if (!status) {
        record_->statusPresent = true;
        record_->statusCode = uint8_t(status.code);
        record_->statusDetail = status.detail;
        record_->statusMessage = status.msg ? status.msg : "";
        return finish(RouteFailure::REFUSED, "compare", now);
    }
    record_->compared = true;
    nextStep(now);
}
bool BenchRoute::backupPrintPending() const noexcept {
    return occupied_ && save_ && !record_->terminal && record_->plan.kind == RouteKind::RESTORE &&
           steps_[stepIndex_].kind == STEP_SAVE && !stepActive_ && !record_->backupPrinted && backupPrintDueUs_;
}
bool BenchRoute::formatBackupLine(unsigned cursor, char* out, size_t size, bool* lastLine) const noexcept {
    if (lastLine)
        *lastLine = false;
    if (!backupPrintPending() || !out || size < 128)
        return false;
    const PersistenceBackup& b = backups_[slot()];
    const unsigned long trial = static_cast<unsigned long>(record_->plan.trial);
    // put() reports even an error line as printable. Only a complete backup line can advance the restore.
    int count;
    if (cursor == 0) {
        count = std::snprintf(out, size, "TRIAL_BACKUP_VALUES trial=%lu node=%u record=%lu fields=%u groups=%04x\n",
                              trial, unsigned(record_->plan.node), static_cast<unsigned long>(b.recordId),
                              unsigned(b.fieldCount), unsigned(b.groupsRead));
    } else {
        if (cursor > b.fieldCount || cursor > BACKUP_FIELDS)
            return false;
        const BackupField& f = b.fields[cursor - 1];
        count = std::snprintf(out, size, "BACKUP_FIELD trial=%lu n=%u object=%04x:%02x raw=%08lx write=%u\n",
                              trial, cursor - 1, unsigned(f.index), unsigned(f.subindex),
                              static_cast<unsigned long>(f.raw), unsigned(f.write));
    }
    if (count < 0 || size_t(count) >= size) {
        out[0] = 0;
        return false;
    }
    if (lastLine)
        *lastLine = cursor != 0 && cursor == b.fieldCount;
    return true;
}
void BenchRoute::noteBackupPrinted(uint64_t nowUs) noexcept {
    if (!backupPrintPending())
        return;
    record_->backupPrinted = true;
    record_->backupPrintedUs = nowUs;
}
bool BenchRoute::attachWork(RouteWork& work) noexcept {
    if (work_ || (record_ && storageOverlaps(record_, sizeof *record_, &work, sizeof work)))
        return false;
    work_ = &work;
    return true;
}
// Every use of work_ here runs while a record is held: release() clears occupied_ only after the terminal,
// with no request or observer read on its way. A session borrows a travel case's axis and witness until its
// move or velocity ends, which busy() covers. So once both are idle nothing points into the block.
bool BenchRoute::workIdle() const noexcept {
    if (occupied_)
        return false;
    for (unsigned i = 0; i < BENCH_ROUTE_SLOTS; ++i)
        if (sessions_[i] && sessions_[i]->busy())
            return false;
    return true;
}
RouteWork* BenchRoute::detachWork() noexcept {
    if (!work_ || !workIdle())
        return nullptr;
    RouteWork* const work = work_;
    work_ = nullptr;
    return work;
}
// SaveWork is read and written only while a record is held: the save's notice and service, the compare, the
// backup print and the record's lines all run then, and release() waits for the download's terminal. The
// backup records and restore flags that outlive a route are BenchRoute's own (backups_, restoreEffects_).
SaveWork* BenchRoute::detachSaveWork() noexcept {
    if (!save_ || !workIdle())
        return nullptr;
    SaveWork* const work = save_;
    save_ = nullptr;
    return work;
}
bool placeRouteWork(BenchRoute& route, const RoutePlan& plan, const BenchAllocator& allocator) noexcept {
    if (route.workAttached() || !routeNeedsWork(plan))
        return true;
    void* const memory =
        allocator.allocate ? allocator.allocate(allocator.context, alignof(RouteWork), sizeof(RouteWork)) : nullptr;
    if (!memory)
        return false;
    RouteWork* const work = new (memory) RouteWork();
    if (route.attachWork(*work))
        return true;
    work->~RouteWork();
    if (allocator.release)
        allocator.release(allocator.context, memory);
    return false;
}
bool releaseRouteWork(BenchRoute& route, const BenchAllocator& allocator) noexcept {
    if (!allocator.release)
        return false;
    RouteWork* const work = route.detachWork();
    if (!work)
        return false;
    work->~RouteWork();
    allocator.release(allocator.context, work);
    return true;
}
bool routeNeedsSaveWork(const RoutePlan& plan) noexcept {
    return isPersistence(plan.kind) || plan.kind == RouteKind::BACKUP_COMPARE;
}
bool placeSaveWork(BenchRoute& route, const RoutePlan& plan, const BenchAllocator& allocator) noexcept {
    if (route.saveWorkAttached() || !routeNeedsSaveWork(plan))
        return true;
    void* const memory =
        allocator.allocate ? allocator.allocate(allocator.context, alignof(SaveWork), sizeof(SaveWork)) : nullptr;
    if (!memory)
        return false;
    SaveWork* const work = new (memory) SaveWork();
    if (route.attachSaveWork(*work))
        return true;
    work->~SaveWork();
    if (allocator.release)
        allocator.release(allocator.context, memory);
    return false;
}
bool releaseSaveWork(BenchRoute& route, const BenchAllocator& allocator) noexcept {
    if (!allocator.release)
        return false;
    SaveWork* const work = route.detachSaveWork();
    if (!work)
        return false;
    work->~SaveWork();
    allocator.release(allocator.context, work);
    return true;
}
bool BenchRoute::currentTarget(L::ReadTarget& output) const noexcept {
    const C::SdoChannel* channel = services_.channel(slot());
    const C::NodeSnapshot* node = services_.node(slot());
    if (!channel || !node || node->exhausted)
        return false;
    output.channel = *channel;
    output.nodeGeneration = node->route.generation;
    return true;
}
bool BenchRoute::rememberLimits(unsigned node, const L::StopInputAssignment& assignment,
                                const L::SoftLimitObservation& soft) noexcept {
    const uint8_t slot = slotFor(node);
    const uint64_t earliest = assignment.window.earliestUs < soft.window.earliestUs
                                  ? assignment.window.earliestUs : soft.window.earliestUs;
    if (slot >= BENCH_ROUTE_SLOTS || earliest < limitSinceUs_[slot] ||
        !services_.observedAfterDrain(slot, earliest))
        return false;
    const C::SdoChannel* channel = services_.channel(slot);
    const auto current = [&](const L::ReadTarget& target) {
        return M::sameBinding(target.channel.binding, channel->binding) &&
               firmware_.owner().matchesChannel(target.channel, target.nodeGeneration);
    };
    if (!channel || !current(assignment.target) || !current(soft.target))
        return false;
    limitAssignment_[slot] = assignment;
    softObservation_[slot] = soft;
    limitRequalifications_[slot] = services_.requalifications(slot);
    return true;
}
bool BenchRoute::limitsCurrent(uint8_t slot) const noexcept {
    // Both projections were bound together. A drain can retire the session
    // without advancing either the configuration or node generation.
    if (slot >= BENCH_ROUTE_SLOTS || services_.unresolved(slot) ||
        services_.requalifications(slot) != limitRequalifications_[slot])
        return false;
    // The final check and the terminal can be on different owner turns.
    if (active() && record_->plan.kind == RouteKind::LIMITS_SNAPSHOT && slot == this->slot())
        return false;
    const auto& target = limitAssignment_[slot].target;
    const auto* channel = services_.channel(slot);
    return channel && M::sameBinding(target.channel.binding, channel->binding) &&
           firmware_.owner().matchesChannel(target.channel, target.nodeGeneration);
}
bool BenchRoute::copyLimits(unsigned node, L::StopInputAssignment& assignment,
                            L::SoftLimitObservation& soft) const noexcept {
    const uint8_t slot = slotFor(node);
    if (!limitsCurrent(slot))
        return false;
    assignment = limitAssignment_[slot];
    soft = softObservation_[slot];
    return true;
}
void BenchRoute::fixtureLimitOptions(const L::ReadTarget& target, const L::ReadContext& state,
                                     uint64_t now, uint64_t age, L::DriveInputFacts& facts,
                                     L::MotionLimitOptions& options) const noexcept {
    if (!limitsCurrent(slot()))
        return;
    if (L::getDriveInputFacts(limitAssignment_[slot()], state, target, FIXTURE_WIRING, now, age, facts))
        options.inputs = &facts;
    options.softObservation = &softObservation_[slot()];
}
M::TimingPolicy BenchRoute::timing(uint8_t channel) const noexcept {
    M::TimingPolicy policy;
    if (const C::SdoChannel* route = services_.channel(channel))
        firmware_.owner().timing(route->binding, policy);
    return policy;
}
void BenchRoute::refreshBindings() noexcept {
    for (unsigned slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
        const auto* row = firmware_.nodes().entry(slot);
        const uint32_t generation = row ? row->generation : 0;
        if (generation_[slot] == generation) continue;
        generation_[slot] = generation;
        lastTrial_[slot] = 0;
        triggerOperation_[slot] = haltOperation_[slot] = 0;
        commandedKnown_[slot] = false;
        limitAssignment_[slot] = L::StopInputAssignment();
        softObservation_[slot] = L::SoftLimitObservation();
        moveAxes_[slot] = M::AxisConfig();
        moveReferences_[slot] = M::AxisReference();
        holds_[slot] = EnableFaultHold();
        // The backup and its restore flag describe the old binding. Only the identity goes: a held compare record
        // still prints the fields.
        backups_[slot].recordId = 0;
        restoreEffects_[slot] = false;
        if (armed_ && (!row || slotFor(armedPlan_.node) == slot || slotFor(armedPlan_.node) >= BENCH_ROUTE_SLOTS ||
                       isArmingPair(armedPlan_.kind))) armed_ = false;
    }
}
namespace {
// A session with no current owner reservation admits no ordinary SDO work. One that this begin opened is
// closed again before the refusal, so that no refusal leaves such a session open; it took no reservation
// and runs nothing, so the close cannot fail. One that was already open lost its reservation when its
// route reopened (after a boot-up or a marker): only the explicit close (`x`) ends it, and the next route
// then opens it on the current route.
const char* reservationRefusal(const MotorControlCANOwner::CanBusOwner& owner, AxisSession& session, bool opened,
                               const char* openedToken, const char* staleToken) {
    if (owner.sequence(session.sequence()))
        return nullptr;
    if (opened)
        session.close();
    return opened ? openedToken : staleToken;
}
} // namespace
const char* BenchRoute::begin(const RoutePlan& plan, uint64_t now) noexcept {
    refreshBindings();
    if (occupied_)
        return "busy";
    if (!inputReviewAllows(plan))
        return "input-review";
    if (!record_)
        return "memory";
    // A plan built in code is judged as the parser judges a line, before any bound divides by it.
    if (!routePlanValid(plan))
        return "plan";
    const uint8_t index = slotFor(plan.node);
    if (index >= CAN_RUNTIME_AXES || !firmware_.nodes().controlled(index)) return "route";
    if (plan.observer && !firmware_.nodes().controlled(slotFor(plan.observer))) return "observer";
    if (isArmingPair(plan.kind) && !pairNode(plan.node)) return "pair";
    AxisSession* session = sessions_[index];
    if (!session)
        return "session";
    if (plan.trial <= lastTrial_[index])
        return "trial";
    MotorControlCANOwner::CanBusOwner& owner = firmware_.owner();
    if (now < lastUs_ || now < owner.lastTimeUs() || !firmware_.running() || firmware_.progressionFailed() ||
        (firmware_.app().readContext().state != M::ReadState::EMPTY &&
         firmware_.app().readContext().target.channel.binding.endpoint.address == plan.node))
        return "state";
    observeEnableFaults();
    const bool drivesAxis = isVelocity(plan.kind) || plan.kind == RouteKind::ENABLE || plan.kind == RouteKind::HOME ||
                            plan.kind == RouteKind::MOVE || plan.kind == RouteKind::POSITION ||
                            plan.kind == RouteKind::RELATIVE || plan.kind == RouteKind::POSITION_CHANGE ||
                            plan.kind == RouteKind::REARM || plan.kind == RouteKind::WORD67;
    if (drivesAxis && holds_[index].signal() != L::EnableFaultSignal::NONE)
        return "enable-fault";
    const bool motion = isMotion(plan.kind);
    // The settings writes and HOME: attended, counted per route and node, with no motion weight.
    const int attendedRow = plan.kind == RouteKind::MODE_PROBE ? 5 + plan.modeRaw : attendedCase(plan.kind);
    const bool settings = attendedRow >= 0;
    if ((motion || settings || isArm(plan.kind) || plan.kind == RouteKind::ACKNOWLEDGE_STANDSTILL) && !plan.attended)
        return "unattended";
    const unsigned stop = plansStop(plan) ? 1 : 0;
    const unsigned stopCase = unsigned(RouteKind::STOP);
    const unsigned settingsCase = settings ? unsigned(attendedRow) : 0;
    // The optional caps (RouteCaps, off by default): a zero cap refuses nothing.
    const auto over = [](unsigned count, unsigned add, uint8_t cap) { return cap && count + add > cap; };
    if (motion && (over(motionTotal_, 1u + stop, caps_.motionTotal) ||
                   over(plan.kind == RouteKind::POSITION_CHANGE ? positionChangeCases_[plan.changeCase - 1][index]
                                                               : motionCases_[unsigned(plan.kind)][index],
                        1u, caps_.motionPerCase) ||
                   over(motionCases_[stopCase][index], stop, caps_.motionPerCase)))
        return "budget";
    if (settings && !isPersistence(plan.kind) && over(settingsCases_[settingsCase][index], 1u, caps_.settingsPerCase))
        return "budget";
    // Saves have their own per-node cap (prompt 61): each admission may write 2300, whatever its route ends as.
    if (isPersistence(plan.kind) && over(persistence_[index], 1u, caps_.persistencePerNode))
        return "budget";
    // The one predicate the application allocates RouteWork by (routeNeedsWork).
    if (routeNeedsWork(plan) && !work_)
        return "memory";
    // SAVE holds its reservation and binding in RouteWork, its reads and context in SaveWork; BACKUP_COMPARE
    // re-reads into SaveWork (fix round f2). The one predicate the application allocates SaveWork by.
    if (routeNeedsSaveWork(plan) && !save_)
        return "memory";
    if (plan.kind == RouteKind::BACKUP_COMPARE && !backups_[index].recordId)
        return "backup"; // No RESTORE recorded a backup of this node since the firmware started or it rebound.
    // A backup whose restore may have taken effect is replaced only on the operator's explicit flag (F-M6).
    if (plan.kind == RouteKind::RESTORE && restoreEffects_[index] && !plan.replaceBackup)
        return "backup";
    if (terminalBound(plan) > ROUTE_TERMINALS)
        return "capacity";
    if (durationBound(plan, timing(index).responseTimeoutUs) > ROUTE_CUTOFF_MS - 5000)
        return "duration";
    const C::SdoChannel* channel = services_.channel(index);
    const C::NodeSnapshot* node = services_.node(index);
    if (!channel || !node || node->exhausted)
        return "route";
    L::ReadTarget target;
    target.channel = *channel;
    target.nodeGeneration = node->route.generation;
    if (plan.travelCase && (!travel_ || !travel_->record ||
        !M::sameBinding(travel_->target.channel.binding, target.channel.binding) ||
        travel_->target.nodeGeneration != target.nodeGeneration || travel_->qualifiedUs > now ||
        travel_->expiresUs <= now))
        return "travel-qualification";
    // A boot-up, a lost reply or a best-effort stop leaves the route unresolved until a marker reopens it
    // (the owner's own, or the explicit `y`/`z`). Nothing is opened before that: AxisSession::open would
    // succeed there with no reservation, and such a session would refuse every later route.
    if (services_.unresolved(index))
        return "unresolved";
    // The user confirmed both drives read CL86-C on their labels (docs/hardware_bench.md).
    const bool opened = !session->isOpen();
    if (opened && !firmware_.app().openAxis(*session, target, L::SettingsModel::CL86_C, now))
        return "session";
    if (session->busy())
        return "session";
    if (const char* refusal = reservationRefusal(owner, *session, opened, "session", "reservation"))
        return refusal;
    if (plan.kind == RouteKind::INPUT_TRIAL &&
        (session->velocityNeedsStop() || session->homeNeedsStop() || session->moveFenced() ||
         session->faultBlocked() || holds_[index].signal() != L::EnableFaultSignal::NONE))
        return "fenced";
    // MODE_ONE keeps no per-boot history rule since prompt 57: the library's fresh not-enabled check decides.
    // Start 1, the measured power-up enable, also keeps the session's own write record as this route's
    // policy (the power-up report after this library's own word 15 cannot be told apart); start 2 is the
    // measured released enable, judged on its fresh report alone (prompt 57).
    if (plan.kind == RouteKind::ENABLE && plan.start == 1 && session->motionHistoryWritten())
        return "history";
    // The session admits its enable words as ordinary SDO work, which needs a current NMT state or
    // service qualification. On this fixture a bounded SDO reply strictly after its handoff gives
    // the latter (docs/adapters/twai_receive_time.md).
    // A move's words and cycles are the session's own ordinary SDO work, as an enable's are.
    C::ServiceEligibility eligibility;
    // A clear's writes and reads are the session's own ordinary SDO work too, and so are a velocity's,
    // its stop included.
    // The console work an arming prepares is ordinary SDO work of the session too, and so is the owner's
    // configuration advance a witness serves (SdoClient::configurationEligible).
    if ((plan.kind == RouteKind::ENABLE || plan.kind == RouteKind::MOVE || isClear(plan.kind) ||
         isVelocity(plan.kind) || isArm(plan.kind)) &&
        (!C::serviceEligibility(*node, now, eligibility) || !eligibility.ordinarySdo))
        return "eligibility";
    // The observer is read on its own route and session, opened here if this is its first route.
    if (plan.kind == RouteKind::MOVE && plan.observer) {
        const uint8_t other = slotFor(plan.observer);
        AxisSession* watcher = sessions_[other];
        const C::SdoChannel* otherChannel = services_.channel(other);
        const C::NodeSnapshot* otherNode = services_.node(other);
        if (!watcher || !work_ || !otherChannel || !otherNode || otherNode->exhausted)
            return "observer";
        L::ReadTarget otherTarget;
        otherTarget.channel = *otherChannel;
        otherTarget.nodeGeneration = otherNode->route.generation;
        if (services_.unresolved(other))
            return "observer-unresolved";
        const bool watcherOpened = !watcher->isOpen();
        if (watcherOpened && !firmware_.app().openAxis(*watcher, otherTarget, L::SettingsModel::CL86_C, now))
            return "observer";
        if (watcher->busy())
            return "observer";
        if (const char* refusal = reservationRefusal(owner, *watcher, watcherOpened, "observer",
                                                     "observer-reservation"))
            return refusal;
    }
    const C::SdoCompletion* control = session->latestControl();
    if ((writesPosition(plan.kind) || plan.kind == RouteKind::MOVE || plan.kind == RouteKind::ARM_MOVE) &&
        (!control || control->transfer.data[0] != 0x0f || control->transfer.data[1] != 0))
        return "control";
    // Only the acknowledged predecessor the host named, of a finished record of this object: missing,
    // uncertain or any other latest word refuses, so a lost word can never be followed by a 000F.
    if (plan.kind == RouteKind::REARM && !rearmable(index, *session, plan.predecessor))
        return "control";
    // A trigger that may have moved the drive without an observed completion fences new moves.
    if ((plan.kind == RouteKind::MOVE || plan.kind == RouteKind::ARM_MOVE) && session->moveFenced())
        return "fenced";
    // A new 60FF value would become the target of anything still running, whatever a later report shows
    // (trial 1009 read idle after its 000F and ran): not while the session holds such a fact.
    if ((plan.kind == RouteKind::VELOCITY_TARGET || plan.kind == RouteKind::MODE_PROBE) &&
        (session->velocityNeedsStop() || session->homeNeedsStop() || session->moveFenced() || session->faultBlocked()))
        return "fenced";
    // A paired arming judges the other node as the line's: its own session, route, eligibility, latest
    // 000F for a move, and fence. Nothing of either node is changed by a refusal here.
    AxisSession* pair = nullptr;
    if (isArmingPair(plan.kind)) {
        const uint8_t other = slotFor(pairNode(plan.node));
        pair = sessions_[other];
        const C::SdoChannel* otherChannel = services_.channel(other);
        const C::NodeSnapshot* otherNode = services_.node(other);
        if (!pair || !otherChannel || !otherNode || otherNode->exhausted)
            return "pair";
        L::ReadTarget otherTarget;
        otherTarget.channel = *otherChannel;
        otherTarget.nodeGeneration = otherNode->route.generation;
        if (services_.unresolved(other))
            return "pair-unresolved";
        const bool pairOpened = !pair->isOpen();
        if (pairOpened && !firmware_.app().openAxis(*pair, otherTarget, L::SettingsModel::CL86_C, now))
            return "pair";
        if (pair->busy())
            return "pair";
        if (const char* refusal = reservationRefusal(owner, *pair, pairOpened, "pair", "pair-reservation"))
            return refusal;
        C::ServiceEligibility otherEligibility;
        if (!C::serviceEligibility(*otherNode, now, otherEligibility) || !otherEligibility.ordinarySdo)
            return "pair-eligibility";
        const C::SdoCompletion* otherControl = pair->latestControl();
        if (plan.kind == RouteKind::ARM_MOVE_PAIR &&
            (!otherControl || otherControl->transfer.data[0] != 0x0f || otherControl->transfer.data[1] != 0))
            return "pair-control";
        if (plan.kind == RouteKind::ARM_MOVE_PAIR && pair->moveFenced())
            return "pair-fenced";
    }
    // Last, so that a refusal above leaves every reservation's numbering as it was.
    if (!continueOperations(*session, index, now) ||
        (pair && !continueOperations(*pair, slotFor(pairNode(plan.node)), now)) ||
        (plan.kind == RouteKind::MOVE && plan.observer &&
         !continueOperations(*sessions_[slotFor(plan.observer)], slotFor(plan.observer), now)))
        return "session";
    frozenSummaries_ = 0;
    frozenBytes_ = 0;
    exportTail_ = ROUTE_TAIL + 1;
    lastTrial_[index] = plan.trial;
    if (plan.kind == RouteKind::LIMITS_SNAPSHOT || plan.travelCase) {
        // A failed replacement must not let a caller restore an earlier pair.
        limitSinceUs_[index] = now;
        limitAssignment_[index] = L::StopInputAssignment();
        softObservation_[index] = L::SoftLimitObservation();
    }
    backupPrintDueUs_ = 0;
    if (plan.kind == RouteKind::BACKUP_COMPARE)
        save_->after = PersistenceBackup(); // This route's re-read only.
    armed_ = false; // This route's reads replace any arming's, whatever it is.
    activeNode_ = 0; // The plan's node; a paired arming moves on to the other one at STEP_PAIR_NEXT.
    if (motion) {
        motionTotal_ = uint8_t(motionTotal_ + 1 + stop);
        if (plan.kind == RouteKind::POSITION_CHANGE)
            ++positionChangeCases_[plan.changeCase - 1][index];
        else
            ++motionCases_[unsigned(plan.kind)][index];
        motionCases_[stopCase][index] = uint8_t(motionCases_[stopCase][index] + stop);
    }
    if (settings)
        ++settingsCases_[settingsCase][index];
    if (isPersistence(plan.kind))
        ++persistence_[index];
    RouteRecord& r = *record_;
    r.plan = plan;
    r.pairedNode = pair ? pairNode(plan.node) : 0;
    r.failure = RouteFailure::NONE;
    r.why = "none";
    r.terminal = r.evidenceLost = r.lossCancel = r.tailOverflow = r.unsettled = false;
    r.step = 0;
    r.motionTotal = motionTotal_;
    // Only motion and settings routes have a row.
    r.caseCount = plan.kind == RouteKind::POSITION_CHANGE ? positionChangeCases_[plan.changeCase - 1][index]
                  : motion ? motionCases_[unsigned(plan.kind)][index] : settings ? settingsCases_[settingsCase][index] : 0;
    r.cycles = 0;
    r.startedUs = now;
    r.completedUs = r.maxServiceGapUs = 0;
    r.before = r.after = RouteResources();
    if (callbacks_.sample)
        callbacks_.sample(callbacks_.context, r.before);
    r.dropped = 0;
    r.admission = 0;
    r.terminalCount = r.tailCount = 0;
    r.trafficCount = 0;
    r.checkPresent = r.checkPassed = r.firstPresent = r.pairCheckPresent = false;
    r.limitsChecked = r.inputEdited = r.inputRestored = r.inputNeedsReview = false;
    r.first = r.check = r.last = r.pairCheck = RouteSnapshot();
    r.historyPresent = false;
    r.historyCount = 0;
    std::memset(r.history, 0, sizeof r.history);
    r.statusPresent = false;
    r.statusCode = 0;
    r.statusDetail = 0;
    r.statusMessage = "";
    r.changeStopDueUs = plan.kind == RouteKind::POSITION_CHANGE ? now + uint64_t(plan.durationMs) * 1000 : 0;
    r.changeStopEndUs = plan.kind == RouteKind::POSITION_CHANGE ? r.changeStopDueUs + uint64_t(plan.stopDeadlineMs) * 1000 : 0;
    r.velocityChangeAttempted = r.velocityChangeAccepted = false;
    r.changeTriggerPossible = r.changeStarted = false;
    r.changeWrites = 0;
    r.travelRecord = 0;
    r.enableRequested = r.stopRequested = false;
    r.stopRequestKind = r.stopPathRequested = 0;
    r.actionRequestedUs = 0;
    r.emcy = false;
    std::memset(r.emcyData, 0, sizeof r.emcyData);
    r.moveRequested = false;
    r.movePhases = 0;
    r.moveRequestedUs = 0;
    r.rearmFollows = plan.kind == RouteKind::REARM ? control->transfer.operation : 0;
    r.rearmFollowsUs = plan.kind == RouteKind::REARM ? control->completedUs : 0;
    r.rearmFollowsWord = plan.kind == RouteKind::REARM ? uint16_t(control->transfer.data[0] |
                                                                  unsigned(control->transfer.data[1]) << 8)
                                                       : 0;
    r.priorPresent = control != nullptr;
    r.priorWord = control ? uint16_t(control->transfer.data[0] | unsigned(control->transfer.data[1]) << 8) : 0;
    r.priorOperation = control ? control->transfer.operation : 0;
    r.priorUs = control ? control->completedUs : 0;
    r.targetReadPresent = false;
    r.targetRead = 0;
    r.standstillBefore = r.standstillAfter = 0xff;
    r.standstillAcknowledged = false;
    // Only a value acknowledged on the node epoch now current: a boot-up resets what the drive holds.
    r.commandedKnown = commandedKnown_[index] && commandedEpoch_[index] == uint32_t(target.nodeGeneration);
    r.commanded = r.commandedKnown ? commanded_[index] : 0;
    r.commandedTrial = r.commandedKnown ? commandedTrial_[index] : 0;
    r.commandedRelative = r.commandedKnown && commandedRelative_[index];
    r.witnessBasis = 0;
    r.witnessPosition = 0;
    r.settingsPrepared = r.settingsNoop = r.settingsEffects = r.settingsUncertain = false;
    r.settingsState = r.settingsOutcome = 0;
    r.settingsChanged = r.settingsConfirmed = 0;
    r.velocityNmt = NmtVelocityRecord();
    r.velocityNmtOffered = false;
    r.configurationBefore = r.configurationAfter = 0;
    r.configurationFollowed = false;
    r.groupPresent[0] = r.groupPresent[1] = false;
    std::memset(r.limitSelector, 0, sizeof r.limitSelector);
    std::memset(r.limitEntries, 0, sizeof r.limitEntries);
    std::memset(r.limitMinimum, 0, sizeof r.limitMinimum);
    std::memset(r.limitMaximum, 0, sizeof r.limitMaximum);
    std::memset(r.ioEntries, 0, sizeof r.ioEntries);
    std::memset(r.ioPolarity, 0, sizeof r.ioPolarity);
    std::memset(r.ioFunctions, 0, sizeof r.ioFunctions);
    r.inputsPresent = false;
    r.logicalInputs = 0;
    r.digitalInputs = 0;
    r.observerChecked = r.observerPassed = r.observerStopped = r.observerMoved = r.observerEmcy = false;
    r.observerWhy = "none";
    r.observerCycles = 0;
    r.observerMinimum = r.observerMaximum = r.observerVelocity = 0;
    r.observerMonitors = 0;
    std::memset(r.observerEmcyData, 0, sizeof r.observerEmcyData);
    r.observerCheck = r.observerLast = RouteSnapshot();
    std::memset(r.nodeRx, 0, sizeof r.nodeRx);
    std::memset(r.nodeUnmatched, 0, sizeof r.nodeUnmatched);
    const MotorControlCANOwner::Stats counters = owner.stats();
    r.droppedBefore = r.droppedAfter = counters.rxDropped;
    r.unmatchedBefore = r.unmatchedAfter = counters.unmatchedFrames;
    r.lostBefore = r.lostAfter = counters.rxLost;
    r.clearRequested = r.modeRequested = r.releaseRequested = r.releaseLoopPresent = false;
    r.releaseLoop = 0;
    r.savePrepared = r.saveUncertain = false;
    r.save2300Present[0] = r.save2300Present[1] = false;
    r.save2300[0] = r.save2300[1] = 0;
    r.backupRecord = 0;
    r.backupFields = r.backupUnknown = 0;
    r.backupGroups = r.backupUnknownGroups = 0;
    r.backupComplete = r.backupPrinted = r.compared = false;
    r.backupPrintedUs = 0;
    r.compareBackupRecord = 0;
    r.saveState = r.saveOutcome = r.saveExecution = r.saveAttempts = r.saveGuardsOff = 0;
    r.velocityRequested = false;
    r.velocityRequestedUs = 0;
    r.homeIdentity = r.homeDriverPresent = r.homeAdmitted = false;
    r.homeDirection = r.homeSubdivision = 0;
    r.probeWritten = r.probeAcknowledged = r.probeUncertain = r.probeReadPresent = false;
    r.probeOutcome = r.probeSize = r.probeAfter = 0;
    r.probeAbort = 0;
    std::memset(r.probeRead, 0, sizeof r.probeRead);
    std::memset(r.driverPresent, 0, sizeof r.driverPresent);
    std::memset(r.driverDirection, 0, sizeof r.driverDirection);
    std::memset(r.driverSubdivision, 0, sizeof r.driverSubdivision);
    r.driverReadback = 0;
    std::memset(r.controlPresent, 0, sizeof r.controlPresent);
    std::memset(r.controlLoop, 0, sizeof r.controlLoop);
    std::memset(r.controlEncoder, 0, sizeof r.controlEncoder);
    r.controlReadback = 0;
    for (RouteSnapshot& c : r.controlCycles)
        c = RouteSnapshot();
    std::memset(r.controlCycleUs, 0, sizeof r.controlCycleUs);
    r.controlMarked = 0;
    r.controlEnabled = r.controlMoving = false;
    // Older copies belong to earlier work; this record starts with an empty owner trace.
    for (unsigned i = 0; i < MotorControlCANOwner::CanBusOwner::TRACE_CAPACITY && owner.takeDiagnostic(diagnostic_);
         ++i) {
        if (tap_) tap_(tapContext_, diagnostic_);
    }
    overwritten_ = owner.stats().traceOverwritten;
    rxLost_ = owner.stats().rxLost;
    if (overwritten_ == UINT32_MAX || rxLost_ == UINT32_MAX)
        lose(1, false);
    static const Step actions[] = {{STEP_STATE, FULL},
                                   {STEP_GROUP, uint8_t(L::DriverGroup::MOTION_PARAMETERS)},
                                   {STEP_SINGLE, 0},
                                   {STEP_SINGLE, 1},
                                   {STEP_SINGLE, 2},
                                   {STEP_STATE, IMAGE},
                                   {STEP_END, 0}};
    static const Step io[] = {{STEP_STATE, IMAGE},
                              {STEP_GROUP, uint8_t(L::DriverGroup::IO_INPUT_CONFIGURATION)},
                              {STEP_GROUP, uint8_t(L::DriverGroup::IO_OUTPUT_CONFIGURATION)},
                              {STEP_GROUP, uint8_t(L::DriverGroup::IO_INPUT_FILTERS)},
                              {STEP_GROUP, uint8_t(L::DriverGroup::IO_OUTPUT_COMMAND)},
                              {STEP_STATE, IMAGE},
                              {STEP_END, 0}};
    static const Step tuning[] = {{STEP_STATE, IMAGE},
                                  {STEP_TUNING, uint8_t(L::TuningGroup::CURRENT_HOLDING)},
                                  {STEP_TUNING, uint8_t(L::TuningGroup::FILTER_POSITION)},
                                  {STEP_TUNING, uint8_t(L::TuningGroup::LOOP_GAINS)},
                                  {STEP_TUNING, uint8_t(L::TuningGroup::EDS_GAINS)},
                                  {STEP_STATE, IMAGE},
                                  {STEP_END, 0}};
    // The identity the mode select compares (prompt 57), then two fresh full reads, the second after the
    // readiness reads, so that the typed mode select judges a fresh state read: the first read's mode
    // chooses the check, and a released mode 3 standstill must repeat. The mode select runs its own cycles
    // and ends the route.
    static const Step mode[] = {{STEP_IDENTITY, 0},
                                {STEP_STATE, FULL},
                                {STEP_GROUP, uint8_t(L::DriverGroup::MOTION_PARAMETERS)},
                                {STEP_SINGLE, 0},
                                {STEP_SINGLE, 1},
                                {STEP_SINGLE, 2},
                                {STEP_SECOND, FULL},
                                {STEP_CHECK_MODE, 0},
                                {STEP_MODE_SELECT, 0}};
    static const Step enable[] = {{STEP_IDENTITY, 0}, {STEP_STATE, FULL}, {STEP_ENABLE, 0}};
    static const Step stopSteps[] = {{STEP_STATE, STOP_STATE}, {STEP_STOP, 0}};
    static const Step driver = {STEP_GROUP, uint8_t(L::DriverGroup::DRIVER)};
    static const Step position[] = {driver, {STEP_STATE, FULL},
                                    {STEP_CHECK_POSITION, 0},
                                    {STEP_GROUP, uint8_t(L::DriverGroup::MOTION_PARAMETERS)},
                                    {STEP_SINGLE, 1},
                                    {STEP_POSITION_WRITES, 0},
                                    {STEP_OBSERVE, 0}};
    static const Step rearm[] = {
        {STEP_STATE, FULL}, {STEP_CHECK_REARM, 0}, {STEP_WORD_WRITE, WORD_REARM}, {STEP_OBSERVE, OBSERVE_ALL}};
    static const Step move[] = {{STEP_IDENTITY, 0}, driver, {STEP_STATE, FULL}, {STEP_CHECK_MOVE, 0}, {STEP_MOVE, 0}};
    // A relative witness says the drive is stationary: two fresh reads must show the same idle state.
    static const Step moveObserved[] = {
        {STEP_IDENTITY, 0}, {STEP_OBSERVER_CHECK, 0}, driver, {STEP_STATE, FULL}, {STEP_CHECK_MOVE, 0}, {STEP_MOVE, 0}};
    static const Step moveRelativeObserved[] = {{STEP_IDENTITY, 0}, {STEP_OBSERVER_CHECK, 0}, driver, {STEP_STATE, FULL},
                                                {STEP_SECOND, FULL}, {STEP_CHECK_MOVE, 0},      {STEP_MOVE, 0}};
    // The library's own prerequisite reads, then its request; CLEAR_ALARM first needs the alarm.
    static const Step counter[] = {{STEP_STATE, IMAGE}, {STEP_CLEAR, 0}};
    static const Step alarm[] = {{STEP_STATE, ALARM_STATE}, {STEP_CHECK_ALARM, 0}, {STEP_CLEAR, 0}};
    static const Step moveRelative[] = {
        {STEP_IDENTITY, 0}, driver, {STEP_STATE, FULL}, {STEP_SECOND, FULL}, {STEP_CHECK_MOVE, 0}, {STEP_MOVE, 0}};
    // 1001 and 603F before and after the first 1003 read; the history is read alone between them.
    static const Step history[] = {
        {STEP_STATE, FULL}, {STEP_STATE, HISTORY_STATE}, {STEP_STATE, ERROR_STATE}, {STEP_END, 0}};
    static const Step quick[] = {{STEP_STATE, FULL},
                                 {STEP_SECOND, FULL},
                                 {STEP_CHECK_RELEASED, 0},
                                 {STEP_WORD_WRITE, WORD_QUICK},
                                 {STEP_OBSERVE, OBSERVE_ALL}};
    static const Step words[] = {{STEP_STATE, FULL},
                                 {STEP_SECOND, FULL},
                                 {STEP_CHECK_RELEASED, 0},
                                 {STEP_WORD_WRITE, WORD_SIX},
                                 {STEP_OBSERVE, OBSERVE_WORD_SIX},
                                 {STEP_WORD_WRITE, WORD_SEVEN},
                                 {STEP_OBSERVE, OBSERVE_ALL}};
    // The prior group, then a clean STATUS and MONITORS read, so the group is the older of the two, as
    // the library's prerequisites order them; then the one transaction.
    static const Step limits[] = {{STEP_PRIOR, uint8_t(L::DriverGroup::SOFT_LIMITS)},
                                  {STEP_STATE, STOP_STATE},
                                  {STEP_SETTINGS, 0},
                                  {STEP_END, 0}};
    static const Step di3[] = {{STEP_PRIOR, uint8_t(L::DriverGroup::IO_INPUT_CONFIGURATION)},
                               {STEP_STATE, STOP_STATE},
                               {STEP_SETTINGS, 0},
                               {STEP_STATE, INPUTS_STATE},
                               {STEP_END, 0}};
    // 2201 as 2202 is written, then DRIVER read once more at the epoch the write's notice reached.
    static const Step subdivision[] = {{STEP_PRIOR, uint8_t(L::DriverGroup::DRIVER)},
                                       {STEP_STATE, STOP_STATE},
                                       {STEP_SETTINGS, 0},
                                       {STEP_GROUP, uint8_t(L::DriverGroup::DRIVER)},
                                       {STEP_END, 0}};
    // 2500 as 2201 is written, then CONTROL read once more at the epoch the write's notice reached.
    static const Step loop[] = {{STEP_PRIOR, uint8_t(L::DriverGroup::CONTROL)},
                                {STEP_STATE, STOP_STATE},
                                {STEP_SETTINGS, 0},
                                {STEP_GROUP, uint8_t(L::DriverGroup::CONTROL)},
                                {STEP_END, 0}};
    // The identity, two fresh full reads of a released, stationary drive, then the typed mode select to 3.
    static const Step modeThree[] = {{STEP_IDENTITY, 0},
                                     {STEP_STATE, FULL},
                                     {STEP_SECOND, FULL},
                                     {STEP_CHECK_MODE_THREE, 0},
                                     {STEP_MODE_SELECT, 0}};
    // The identity and full read requestVelocity judges, the route's own check, then the request.
    static const Step velocity[] = {{STEP_IDENTITY, 0}, driver, {STEP_STATE, FULL}, {STEP_CHECK_VELOCITY, 0}, {STEP_VELOCITY, 0}};
    static const Step inputs = {STEP_PRIOR, uint8_t(L::DriverGroup::IO_INPUT_CONFIGURATION)};
    static const Step soft = {STEP_GROUP, uint8_t(L::DriverGroup::SOFT_LIMITS)};
    static const Step travelMove[] = {{STEP_IDENTITY, 0}, inputs, soft, driver, {STEP_STATE, FULL},
                                      {STEP_SECOND, FULL}, {STEP_CHECK_MOVE, 0}, {STEP_MOVE, 0},
                                      {STEP_STATE, FULL}, {STEP_STOP, 0}};
    static const Step travelVelocity[] = {{STEP_IDENTITY, 0}, inputs, soft, driver, {STEP_STATE, FULL},
                                          {STEP_SECOND, FULL}, {STEP_CHECK_VELOCITY, 0}, {STEP_VELOCITY, 0}};
    // What requestHome consumes: identity, input mapping, a full read with 2101, then 2200. The DRIVER group
    // is read last because its context is the one context_ still holds at the request.
    static const Step home[] = {{STEP_IDENTITY, 0},
                                {STEP_PRIOR, uint8_t(L::DriverGroup::IO_INPUT_CONFIGURATION)},
                                {STEP_HOME_STATE, FULL},
                                {STEP_GROUP, uint8_t(L::DriverGroup::DRIVER)},
                                {STEP_HOME, 0}};
    // Two fresh full reads of the released mode 3 standstill, the one 60FF write, then, only once it is
    // acknowledged, its upload and one more full read, judged against the check's.
    static const Step velocityTarget[] = {{STEP_STATE, FULL},           {STEP_SECOND, FULL},
                                          {STEP_CHECK_TARGET, 0},       {STEP_TARGET_WRITE, 0},
                                          {STEP_SINGLE, 2},             {STEP_STATE, FULL},
                                          {STEP_CHECK_TARGET_AFTER, 0}, {STEP_END, 0}};
    // The console's arming: the reads and check of MOVE or VELOCITY, then the end, with no write.
    static const Step armMove[] = {{STEP_IDENTITY, 0}, driver, {STEP_STATE, FULL}, {STEP_CHECK_MOVE, 0}, {STEP_END, 0}};
    static const Step armMoveRelative[] = {
        {STEP_IDENTITY, 0}, driver, {STEP_STATE, FULL}, {STEP_SECOND, FULL}, {STEP_CHECK_MOVE, 0}, {STEP_END, 0}};
    static const Step armVelocity[] = {{STEP_IDENTITY, 0}, driver, {STEP_STATE, FULL}, {STEP_CHECK_VELOCITY, 0}, {STEP_END, 0}};
    static const Step armWitness[] = {{STEP_STATE, FULL}, {STEP_SECOND, FULL}, {STEP_CHECK_WITNESS, 0}, {STEP_END, 0}};
    // A paired arming: the line's node, then the other node, each exactly as its single arming; no write.
    static const Step armMovePair[] = {{STEP_IDENTITY, 0}, driver, {STEP_STATE, FULL}, {STEP_CHECK_MOVE, 0},
                                       {STEP_PAIR_NEXT, 0}, {STEP_IDENTITY, 0}, driver, {STEP_STATE, FULL},
                                       {STEP_CHECK_MOVE, 0}, {STEP_END, 0}};
    static const Step armVelocityPair[] = {{STEP_IDENTITY, 0}, driver, {STEP_STATE, FULL}, {STEP_CHECK_VELOCITY, 0},
                                           {STEP_PAIR_NEXT, 0}, {STEP_IDENTITY, 0}, driver, {STEP_STATE, FULL},
                                           {STEP_CHECK_VELOCITY, 0}, {STEP_END, 0}};
    // One fresh full read and its check, the one line word, the cycles (each marked), one more full read
    // (marked too), then the end.
    static const Step controlword[] = {{STEP_STATE, FULL},           {STEP_CHECK_CONTROLWORD, 0},
                                       {STEP_WORD_WRITE, WORD_LINE}, {STEP_OBSERVE, OBSERVE_ALL},
                                       {STEP_STATE, FULL},           {STEP_CHECK_CONTROLWORD_AFTER, 0},
                                       {STEP_END, 0}};
    static const Step modeProbe[] = {{STEP_STATE, FULL}, {STEP_SECOND, FULL},
                                     {STEP_CHECK_MODE_PROBE, 0}, {STEP_MODE_WRITE, 0},
                                     {STEP_OBSERVE, OBSERVE_ALL}};
    // The identity the release compares (prompt 57), CONTROL for the table's row 2 (2500=1), then the full
    // read the release judges.
    static const Step release[] = {{STEP_IDENTITY, 0},
                                   {STEP_GROUP, uint8_t(L::DriverGroup::CONTROL)},
                                   {STEP_STATE, FULL},
                                   {STEP_RELEASE, 0}};
    // The save's prerequisites, each kept in SaveWork as its read completes, 2300 before, the save itself, and
    // 2300 after an acknowledgement (prompt 61).
    static const Step save[] = {{STEP_IDENTITY, 0},
                                {STEP_STATE, STOP_STATE},
                                {STEP_GROUP, uint8_t(L::DriverGroup::MOTION_PARAMETERS)},
                                {STEP_GROUP, uint8_t(L::DriverGroup::PERSISTENCE)},
                                {STEP_SAVE, 0},
                                {STEP_GROUP, uint8_t(L::DriverGroup::PERSISTENCE)},
                                {STEP_END, 0}};
    // Prompt 61: the backup's four groups first, then the restore's prerequisites as the save's (MOTION_PARAMETERS
    // also completes the backup), 2300 before, the restore itself, and 2300 after an acknowledgement.
    static const Step restore[] = {{STEP_GROUP, uint8_t(L::DriverGroup::DRIVER)},
                                   {STEP_GROUP, uint8_t(L::DriverGroup::SOFT_LIMITS)},
                                   {STEP_GROUP, uint8_t(L::DriverGroup::IO_INPUT_CONFIGURATION)},
                                   {STEP_GROUP, uint8_t(L::DriverGroup::CONTROL)},
                                   {STEP_IDENTITY, 0},
                                   {STEP_STATE, STOP_STATE},
                                   {STEP_GROUP, uint8_t(L::DriverGroup::MOTION_PARAMETERS)},
                                   {STEP_GROUP, uint8_t(L::DriverGroup::PERSISTENCE)},
                                   {STEP_SAVE, 0},
                                   {STEP_GROUP, uint8_t(L::DriverGroup::PERSISTENCE)},
                                   {STEP_END, 0}};
    // Fix round f2: the backup's groups read again, then the comparison; no write.
    static const Step compare[] = {{STEP_GROUP, uint8_t(L::DriverGroup::DRIVER)},
                                   {STEP_GROUP, uint8_t(L::DriverGroup::SOFT_LIMITS)},
                                   {STEP_GROUP, uint8_t(L::DriverGroup::IO_INPUT_CONFIGURATION)},
                                   {STEP_GROUP, uint8_t(L::DriverGroup::CONTROL)},
                                   {STEP_GROUP, uint8_t(L::DriverGroup::MOTION_PARAMETERS)},
                                   {STEP_COMPARE, 0},
                                   {STEP_END, 0}};
    static const Step positionChange[] = {driver, {STEP_STATE, FULL}, {STEP_CHECK_POSITION, 0},
        {STEP_GROUP, uint8_t(L::DriverGroup::MOTION_PARAMETERS)}, {STEP_SINGLE, 1},
        {STEP_POSITION_WRITES, 0}, {STEP_OBSERVE, OBSERVE_BEFORE_CHANGE}, driver, {STEP_STATE, IMAGE},
        {STEP_CHANGE_FALL, 0}, {STEP_OBSERVE, OBSERVE_AFTER_FALL},
        {STEP_CHANGE_WRITES, 0}, {STEP_OBSERVE, OBSERVE_ALL}};
    static const Step limitsSnapshot[] = {{STEP_IDENTITY, 0},
                                          {STEP_PRIOR, uint8_t(L::DriverGroup::IO_INPUT_CONFIGURATION)},
                                          {STEP_HOME_STATE, FULL | INPUTS_STATE},
                                          {STEP_GROUP, uint8_t(L::DriverGroup::HOMING)},
                                          {STEP_GROUP, uint8_t(L::DriverGroup::SOFT_LIMITS)},
                                          {STEP_CHECK_LIMITS, 0},
                                          {STEP_END, 0}};
    static const Step inputTrial[] = {{STEP_IDENTITY, 0},
                                      {STEP_PRIOR, uint8_t(L::DriverGroup::IO_INPUT_CONFIGURATION)},
                                      {STEP_INPUT_BASE, FULL | INPUTS_STATE}, {STEP_SETTINGS, 0},
                                      {STEP_INPUT_POLL, FULL | INPUTS_STATE}, {STEP_INPUT_POLL, FULL | INPUTS_STATE},
                                      {STEP_INPUT_POLL, FULL | INPUTS_STATE},
                                      {STEP_PRIOR, uint8_t(L::DriverGroup::IO_INPUT_CONFIGURATION)},
                                      {STEP_INPUT_STATE, FULL | INPUTS_STATE}, {STEP_SETTINGS, 1},
                                      {STEP_INPUT_STATE, FULL | INPUTS_STATE}, {STEP_END, 0}};
    // Protocol 21 (backlog S19): two fresh full reads, their check and the session's acknowledgment; no write.
    static const Step acknowledge[] = {{STEP_STATE, FULL}, {STEP_SECOND, FULL}, {STEP_ACKNOWLEDGE, 0}, {STEP_END, 0}};
    const Step* const tables[] = {nullptr, actions, io,    tuning, mode,     enable, stopSteps, position, rearm,
                                  move,    history, quick, words,  position, limits, di3,       counter,  alarm,
                                  modeThree, velocity, home, velocityTarget, armMove, armVelocity, armWitness,
                                  subdivision, controlword, loop, modeProbe, positionChange, velocity, velocity,
                                  armMovePair, armVelocityPair, save, release, restore, compare, limitsSnapshot,
                                  inputTrial, acknowledge};
    static_assert(sizeof tables / sizeof tables[0] == unsigned(RouteKind::ACKNOWLEDGE_STANDSTILL) + 1,
                  "one table per route");
    const Step* const moves[] = {move, moveRelative, moveObserved, moveRelativeObserved};
    steps_ = plan.travelCase ? (plan.kind == RouteKind::MOVE ? travelMove : travelVelocity)
             : plan.kind == RouteKind::MOVE       ? moves[(plan.relativeBase ? 1 : 0) + (plan.observer ? 2 : 0)]
             : plan.kind == RouteKind::ARM_MOVE && plan.relativeBase ? armMoveRelative
                                                                      : tables[unsigned(plan.kind)];
    stepIndex_ = subStep_ = 0;
    pending_ = stepActive_ = readActive_ = actionStarted_ = abortRequested_ = emcyHandled_ = false;
    lossHandled_ = stopAttempted_ = false;
    noteEmcyHandled(); // An EMCY before this route is not this route's.
    writtenOperation_ = 0;
    writtenUs_ = feedbackUs_ = 0;
    settingsSettled_ = ownerFollowed_ = false;
    observerPending_ = observerActive_ = false;
    observerNextUs_ = observerCycleUs_ = now;
    endFailure_ = RouteFailure::NONE;
    endWhy_ = "none";
    nextCycleUs_ = cycleStartUs_ = now;
    cutoffUs_ = now + uint64_t(ROUTE_CUTOFF_MS) * 1000;
    occupied_ = true;
    lastUs_ = now;
    return nullptr;
}
void BenchRoute::lose(uint32_t count, bool tail) noexcept {
    if (tail) {
        record_->tailOverflow = true;
        if (record_->plan.kind == RouteKind::INPUT_TRIAL && record_->inputEdited)
            inputRecoveryNode_ = record_->plan.node;
        return;
    }
    record_->evidenceLost = true;
    record_->dropped = UINT32_MAX - record_->dropped < count ? UINT32_MAX : record_->dropped + count;
}
void BenchRoute::copyTerminal(const Completion& done) noexcept {
    if (record_->terminalCount == ROUTE_TERMINALS) {
        lose(1, false);
        return;
    }
    const C::SdoCompletion& t = done.service;
    RouteTerminal& out = record_->terminals[record_->terminalCount++];
    out.admittedUs = t.admittedUs;
    out.completedUs = t.completedUs;
    out.operation = t.transfer.operation;
    out.request = t.transfer.request;
    out.ownerRequest = done.id.generation;
    out.step = t.transfer.step;
    out.abortCode = t.abortCode;
    out.nodeGeneration = uint32_t(t.nodeGeneration);
    out.index = t.transfer.index;
    out.subindex = t.transfer.subindex;
    out.direction = uint8_t(t.transfer.direction);
    out.outcome = uint8_t(t.outcome);
    out.flags = uint8_t(unsigned(t.protocolAcknowledged) | unsigned(t.effectPossible) << 1 |
                        unsigned(t.effectUncertain) << 2 | unsigned(t.clientAbortQueued) << 3);
    out.size = t.size;
    out.reason = uint8_t(done.reason);
    out.node = uint8_t((t.transfer.channel.clientToServerId - 0x600u) & 0x7fu);
    out.stages = uint8_t(unsigned(done.adapterAdmitted) | unsigned(done.controllerAccepted) << 1 |
                         unsigned(t.queued) << 2 | unsigned(t.transmissionPossible) << 3 |
                         unsigned(t.transmissionConfirmed) << 4 | unsigned(t.protocolAcknowledged) << 5 |
                         unsigned(t.effectUncertain) << 6 | unsigned(t.clientAbortQueued) << 7);
    std::memcpy(out.data, t.data, sizeof out.data);
}
void BenchRoute::copyTraffic(const Diagnostic& in, bool tail) noexcept {
    uint8_t& count = record_->tailCount;
    if (tail ? count == ROUTE_TAIL : record_->trafficCount == ROUTE_TRAFFIC) {
        lose(1, tail);
        return;
    }
    RouteTraffic& out = tail ? record_->tail[count++] : record_->traffic[record_->trafficCount++];
    out.processedUs = in.processedUs;
    out.receivedUs = in.receivedUs;
    out.earliestUs = in.receivedEarliestUs;
    out.latestUs = in.receivedLatestUs;
    out.id = in.frame.id;
    out.epoch = in.controllerEpoch;
    out.txKind = uint8_t(in.txId.kind);
    out.txRequest = in.txId.kind == TransportTxId::Kind::SYNC ? in.txId.sync.generation
                    : in.txId.kind == TransportTxId::Kind::NMT ? in.txId.nmt.generation
                                                            : in.txId.sdo.request.generation;
    out.txFrame = in.txId.sdo.frame;
    out.txChannel = in.txId.kind == TransportTxId::Kind::NMT ? 0 : in.txId.sdo.request.channel;
    // Copied frames per node, and those the owner's dispatch did not accept: CANopen identifiers carry
    // their node in the low seven bits.
    const unsigned from = in.frame.id & 0x7fu;
    if (!tail && in.kind == DiagnosticKind::RX && !in.frame.extended && in.frame.id >= 0x80 && in.frame.id < 0x780 &&
        slotFor(from) < BENCH_ROUTE_SLOTS) {
        ++record_->nodeRx[slotFor(from)];
        record_->nodeUnmatched[slotFor(from)] = uint16_t(record_->nodeUnmatched[slotFor(from)] + !in.accepted);
    }
    std::memcpy(out.data, in.frame.data, sizeof out.data);
    out.kind = uint8_t(in.kind);
    out.dlc = in.frame.dlc;
    out.flags = uint8_t(unsigned(in.frame.extended) | unsigned(in.frame.rtr) << 1 | unsigned(in.accepted) << 2 |
                        unsigned(in.receivedTimeKnown) << 3 | unsigned(in.receiveBoundsKnown) << 4);
    out.state = in.kind == DiagnosticKind::CONTROLLER ? uint8_t(in.controller)
                : in.kind == DiagnosticKind::RECOVERY ? uint8_t(in.recovery)
                : in.kind == DiagnosticKind::RESYNC   ? uint8_t(in.resync)
                : in.kind == DiagnosticKind::LISTENER ? uint8_t(in.noListener ? 1 : 0)
                                                      : 0;
    if (in.kind == DiagnosticKind::RESYNC)
        out.txChannel = in.channel;
    out.causes = uint8_t(unsigned(in.recoveryCauses.busOff) | unsigned(in.recoveryCauses.receiveLost) << 1 |
                         unsigned(in.recoveryCauses.txExpired) << 2);
}
void BenchRoute::capture(bool tail) noexcept {
    const MotorControlCANOwner::Stats stats = firmware_.owner().stats();
    if (stats.traceOverwritten < overwritten_ || stats.traceOverwritten == UINT32_MAX)
        lose(1, tail);
    else if (stats.traceOverwritten > overwritten_)
        lose(stats.traceOverwritten - overwritten_, tail);
    if (stats.rxLost < rxLost_ || stats.rxLost == UINT32_MAX)
        lose(1, tail);
    else if (stats.rxLost > rxLost_)
        lose(stats.rxLost - rxLost_, tail);
    overwritten_ = stats.traceOverwritten;
    rxLost_ = stats.rxLost;
    const uint32_t emcyId = 0x80u + record_->plan.node;
    for (unsigned i = 0; i < MotorControlCANOwner::CanBusOwner::TRACE_CAPACITY &&
                         firmware_.owner().takeDiagnostic(diagnostic_);
         ++i) {
        const Diagnostic& d = diagnostic_;
        if (tap_) tap_(tapContext_, d);
        if (d.kind == DiagnosticKind::TERMINAL) {
            if (!tail)
                copyTerminal(d.completion);
            continue; // Terminals after the record's own terminal stay in the owner, not here.
        }
        copyTraffic(d, tail);
        // A nonzero EMCY error code from this node ends the route. Zero is the no-error form.
        const bool inputEvent = (inputRecoveryNode_ || record_->inputEdited) &&
                                record_->plan.kind == RouteKind::INPUT_TRIAL && d.frame.dlc == 8;
        // The published terminal stays frozen. A same-node EMCY observed while its record
        // is held still ends the unattended series, including a zero error code.
        if (tail && inputEvent && d.kind == DiagnosticKind::RX && d.frame.id == emcyId &&
            !d.frame.extended && !d.frame.rtr && !d.frame.fd)
            inputRecoveryNode_ = record_->plan.node;
        const bool fault = !tail && d.kind == DiagnosticKind::RX && !d.frame.extended && !d.frame.rtr &&
                           d.frame.dlc >= 2 && ((d.frame.data[0] | d.frame.data[1]) || inputEvent);
        // A paired arming acquires on both nodes: a nonzero EMCY from either ends it.
        const bool pairNode = isArmingPair(record_->plan.kind) &&
                              d.frame.id == 0x80u + record_->pairedNode;
        if (fault && !record_->emcy && (d.frame.id == emcyId || pairNode)) {
            record_->emcy = true;
            std::memcpy(record_->emcyData, d.frame.data, sizeof record_->emcyData);
        }
        // One from an observer node ends only the observing: that node gets no request because of it.
        if (fault && record_->plan.observer && !record_->observerEmcy && d.frame.id == 0x80u + record_->plan.observer) {
            record_->observerEmcy = record_->observerStopped = true;
            record_->observerWhy = "emcy";
            observerActive_ = false;
            std::memcpy(record_->observerEmcyData, d.frame.data, sizeof record_->observerEmcyData);
        }
    }
}
void BenchRoute::finish(RouteFailure failure, const char* why, uint64_t now) noexcept {
    if (record_->terminal)
        return;
    // Once the initial trigger may have reached the drive, a failure cannot remove this experiment's stop.
    // Its first failure is retained while the outstanding exchange settles and the fixed stop runs.
    if (record_->plan.kind == RouteKind::POSITION_CHANGE && record_->changeTriggerPossible && !stopAttempted_ &&
        failure != RouteFailure::NONE && !record_->emcy && !firmware_.progressionFailed()) {
        endAfterSettling(failure, why);
        return;
    }
    if (record_->plan.kind == RouteKind::POSITION_CHANGE && endFailure_ != RouteFailure::NONE) {
        failure = endFailure_;
        why = endWhy_;
    }
    // Success is never recorded over a decided failure or lost evidence, whichever step got here.
    if (failure == RouteFailure::NONE && endFailure_ != RouteFailure::NONE) {
        failure = endFailure_;
        why = endWhy_;
    } else if (failure == RouteFailure::NONE && record_->evidenceLost) {
        failure = RouteFailure::EVIDENCE_LOSS;
        why = "lost";
    }
    if (failure == RouteFailure::NONE && record_->plan.kind == RouteKind::INPUT_TRIAL &&
        record_->inputRestored) {
        // The baseline readback alone cannot settle the trial. Its final state must also
        // match and every diagnostic through this terminal must have been accounted for.
        record_->inputNeedsReview = false;
        inputRecoveryNode_ = 0;
    }
    if (failure != RouteFailure::NONE && record_->plan.kind == RouteKind::LIMITS_SNAPSHOT) {
        const uint8_t index = slot();
        if (index < BENCH_ROUTE_SLOTS) {
            limitAssignment_[index] = L::StopInputAssignment();
            softObservation_[index] = L::SoftLimitObservation();
        }
    }
    record_->failure = failure;
    record_->why = why;
    record_->terminal = true;
    record_->completedUs = now;
    record_->step = stepIndex_;
    record_->unsettled = pending_ || observerPending_;
    const MotorControlCANOwner::Stats counters = firmware_.owner().stats();
    record_->droppedAfter = counters.rxDropped;
    record_->unmatchedAfter = counters.unmatchedFrames;
    record_->lostAfter = counters.rxLost;
    if (callbacks_.sample)
        callbacks_.sample(callbacks_.context, record_->after);
    services_.clearUploadExperiment(slot());
    if (isArmingPair(record_->plan.kind))
        services_.clearUploadExperiment(slotFor(record_->plan.node));
    noteEnd(now);
    // A successful arming leaves its checked reads in context_ and identity_ for armed().
    if (isArm(record_->plan.kind) && failure == RouteFailure::NONE) {
        armed_ = true;
        armedPlan_ = record_->plan;
        armedPartner_ = record_->pairedNode;
        armedPosition_ = record_->check.position;
        armedFeedbackUs_ = feedbackUs_;
    }
}
// What later routes on this node may follow or report, taken from the session's settled history at
// the terminal: the 010F of a POSITION's planned HALT, and the 607A a move wrote. A settings transaction
// the route left active is settled locally, nothing sent, and the session follows its epoch.
void BenchRoute::noteEnd(uint64_t now) noexcept {
    const RoutePlan& p = record_->plan;
    if (isSettings(p.kind) && work_ && record_->settingsPrepared && !settingsSettled_ && !pending_) {
        L::DriverSettingsContext& tx = work_->transaction;
        if (tx.state == L::SettingsState::WRITING || tx.state == L::SettingsState::READING_BACK) {
            const M::ReadOutcome reason = now >= tx.deadlineUs                     ? M::ReadOutcome::DEADLINE
                                          : record_->failure == RouteFailure::ABORTED ? M::ReadOutcome::CANCELLED
                                                                                     : M::ReadOutcome::INVALIDATED;
            L::advanceDriver(tx, reason, now);
        }
        settleSettings(now);
    }
    if (isPersistence(p.kind) && save_ && record_->savePrepared && !pending_) {
        // A save the route left before its download is withdrawn locally, nothing sent; then its result.
        L::PersistenceContext& c = save_->persistence;
        if (c.state == L::PersistenceState::WRITING)
            L::advancePersistence(c, now >= c.deadlineUs ? M::ReadOutcome::DEADLINE
                                     : record_->failure == RouteFailure::ABORTED ? M::ReadOutcome::CANCELLED
                                                                                 : M::ReadOutcome::INVALIDATED,
                                  now);
        record_->saveState = uint8_t(c.state);
        record_->saveOutcome = uint8_t(c.outcome);
        record_->saveExecution = uint8_t(c.execution);
        record_->saveAttempts = c.attempts;
        record_->saveUncertain = c.uncertain;
        record_->configurationAfter = uint32_t(work_->binding.configurationGeneration);
        if (c.effectsPossible && !record_->configurationFollowed)
            record_->configurationFollowed = followConfiguration(now);
    }
    // F-M6: a restore that may have taken effect, or whose download is still out, keeps this node's backup
    // from replacement without the operator's flag.
    if (p.kind == RouteKind::RESTORE && save_ && record_->savePrepared &&
        (pending_ || save_->persistence.effectsPossible || save_->persistence.uncertain))
        restoreEffects_[slot()] = true;
    const AxisSession& s = axis();
    if (p.kind == RouteKind::POSITION && record_->stopRequested && record_->stopRequestKind == 1 && !s.stopActive()) {
        // The latest word must be this stop's own acknowledged 010F, the slot-0 command of its context.
        const L::ActionContext& h = s.stopAction(L::StopKind::HALT);
        const C::SdoCompletion* c = s.latestControl();
        const C::SdoCompletion& word = h.commandHistory[0];
        if (c && (h.commandEvidenceMask & 1u) && h.state != M::ActionState::EMPTY &&
            h.startedUs >= record_->actionRequestedUs && c->transfer.operation == word.transfer.operation &&
            c->completedUs == word.completedUs && c->transfer.data[0] == 0x0f && c->transfer.data[1] == 0x01) {
            haltOperation_[slot()] = c->transfer.operation;
            haltUs_[slot()] = c->completedUs;
        }
    }
    if (record_->moveRequested && !s.moveActive()) {
        const L::MoveContext& m = s.moveAction();
        const C::SdoCompletion& h = m.setupHistory[0];
        if (m.startedUs >= record_->moveRequestedUs && (m.setupEvidenceMask & 1u) &&
            h.outcome == C::SdoOutcome::SUCCESS && h.protocolAcknowledged && !h.effectUncertain) {
            commanded_[slot()] = m.parameters.targetNative;
            commandedTrial_[slot()] = p.trial;
            commandedEpoch_[slot()] = uint32_t(h.nodeGeneration);
            commandedRelative_[slot()] = m.parameters.target.requested.relative;
            commandedKnown_[slot()] = true;
        }
    }
}
void BenchRoute::endAfterSettling(RouteFailure failure, const char* why) noexcept {
    if (endFailure_ == RouteFailure::NONE) {
        endFailure_ = failure;
        endWhy_ = why;
    }
}
// The session refuses a time behind its owner's, so withdraw at the latest time either has seen.
uint64_t BenchRoute::withdrawalTime(uint64_t now) const noexcept {
    uint64_t at = now < lastUs_ ? lastUs_ : now;
    if (at < firmware_.owner().lastTimeUs())
        at = firmware_.owner().lastTimeUs();
    return at;
}
void BenchRoute::observeEnableFaults() noexcept {
    for (unsigned i = 0; i < BENCH_ROUTE_SLOTS; ++i) {
        if (!sessions_[i])
            continue;
        const AxisSession& session = *sessions_[i];
        holds_[i].observe(session);
        if (holds_[i].signal() != L::EnableFaultSignal::NONE) {
            MotorControlCANOwner::Health health;
            if (firmware_.owner().health(session.binding(), health))
                holds_[i].observeBoot(health);
        }
    }
}
void BenchRoute::service(uint64_t now) noexcept {
    refreshBindings();
    observeEnableFaults();
    if (!occupied_ || now < lastUs_)
        return;
    if (record_->plan.kind == RouteKind::VELOCITY_NMT && record_->velocityRequested) {
        serviceNmtVelocity(record_->velocityNmt, axis(), firmware_.owner(), services_, now);
        if (record_->velocityNmt.failure != NmtVelocityFailure::NONE)
            endAfterSettling(RouteFailure::OBSERVATION, "velocity-nmt");
    }
    if (record_->terminal) {
        freezeSummary();
        capture(true);
        noteEmcyHandled();
        // Only a firmware failure ends a record with this route's request unsettled.
        C::SdoCompletion late;
        if (pending_ && axis().settle(late))
            pending_ = false;
        // An observer request still on its way when the route ended settles here too, as evidence only:
        // until it does, release() refuses.
        if (observerPending_ && observerAxis().settle(late))
            observerPending_ = false;
        lastUs_ = now;
        return;
    }
    if (now - lastUs_ > record_->maxServiceGapUs)
        record_->maxServiceGapUs = now - lastUs_;
    lastUs_ = now;
    capture(false);
    // Every EMCY received so far has now been copied, or its loss recorded, and is handled below.
    noteEmcyHandled();
    if (firmware_.progressionFailed()) {
        finish(RouteFailure::INVALIDATED, "firmware", now);
        return;
    }
    if (record_->emcy && !emcyHandled_) {
        emcyHandled_ = true;
        // At the latest time either clock has seen: the session refuses an earlier one, and the
        // withdrawal must not be lost to that.
        const uint64_t at = withdrawalTime(now);
        if (axis().enableActive())
            axis().cancelEnable(at, M::ActionOutcome::DRIVE_FAULT);
        if (axis().moveActive())
            axis().cancelMove(at, M::MoveInterruption::DRIVE_FAULT);
        if (axis().clearActive())
            axis().cancelClear(at, M::ActionOutcome::DRIVE_FAULT);
        // The drive's own fault report takes the session's checked fault path, as its preflight hold
        // does: no further velocity word leaves, and no stop is sent because of the fault.
        if (axis().velocityActive())
            axis().cancelVelocity(at, M::VelocityInterruption::DRIVE_FAULT);
        endAfterSettling(RouteFailure::OBSERVATION, "emcy");
    }
    if (record_->evidenceLost && !lossHandled_) {
        lossHandled_ = true;
        // The lost span may have held an EMCY or a status report that would have ended this work, so
        // withdraw an active enable or move locally, as an abort does: their unsent words and reads
        // are not admitted, and a request in flight settles first. Nothing is sent because of the
        // loss, and no stop.
        const uint64_t at = withdrawalTime(now);
        if (axis().enableActive() && axis().cancelEnable(at, M::ActionOutcome::CANCELLED))
            record_->lossCancel = true;
        if (axis().moveActive() && axis().cancelMove(at, M::MoveInterruption::CANCELLED))
            record_->lossCancel = true;
        if (axis().clearActive() && axis().cancelClear(at, M::ActionOutcome::CANCELLED))
            record_->lossCancel = true;
        // A velocity is not withdrawn: its stop at the due time is its only software bound, and a local
        // withdrawal would suppress it with nothing sent in its place. It runs to its own terminal.
        endAfterSettling(RouteFailure::EVIDENCE_LOSS, "lost");
    }
    if (pending_ && !settle(now))
        return;
    if (record_->terminal)
        return;
    if (record_->plan.kind == RouteKind::POSITION_CHANGE && !stopAttempted_ && record_->changeTriggerPossible &&
        !record_->emcy && (endFailure_ != RouteFailure::NONE || now >= record_->changeStopDueUs ||
                         record_->cycles >= record_->plan.cycles)) {
        startPositionChangeStop(now);
        return;
    }
    if (actionStarted_) {
        serviceAction(now);
        return;
    }
    if (endFailure_ != RouteFailure::NONE) {
        finish(endFailure_, endWhy_, now);
        return;
    }
    if (now >= cutoffUs_) {
        finish(RouteFailure::DEADLINE, "cutoff", now);
        return;
    }
    advanceStep(now);
}
const char* BenchRoute::abort(uint64_t now) noexcept {
    if (!active())
        return "none";
    if (axis().stopActive())
        return "stop";
    // A local withdrawal would suppress the run's own stop at its due time and send nothing instead: it
    // settles by itself, within its deadline. The attendant's cutoff is the immediate control.
    if (axis().velocityActive())
        return "velocity";
    if (abortRequested_)
        return "already";
    abortRequested_ = true;
    endAfterSettling(RouteFailure::ABORTED, "abort");
    const uint64_t at = withdrawalTime(now);
    if (axis().enableActive())
        axis().cancelEnable(at, M::ActionOutcome::CANCELLED);
    if (axis().moveActive())
        axis().cancelMove(at, M::MoveInterruption::CANCELLED);
    if (axis().clearActive())
        axis().cancelClear(at, M::ActionOutcome::CANCELLED);
    return nullptr;
}
bool BenchRoute::release() noexcept {
    if (!occupied_ || !record_->terminal || record_->velocityNmt.pending.owner || pending_ || observerPending_ || !firmware_.owner().localTxRetired(slot()))
        return false;
    if (summaryStorage_) {
        summaryAllocator_.release(summaryAllocator_.context, summaryStorage_);
        summaryStorage_ = nullptr;
    }
    occupied_ = false;
    return true;
}
// The channel grants an experiment only above its last grant, in authorization identity and in operation
// identity, whichever producer drew it (SdoClient::authorizeExperiment). K, H and the PDO lines draw theirs
// from main.cpp's counters, so after them the session's own numbering can lie below the channel's: the
// homing route's 2400 read was refused `why=grant` after K (trials 903 to 906). Raising the session's
// reservation to the channel's last granted operation makes its next operation continue above it. An
// owner operation with nothing admitted under it sends nothing.
bool BenchRoute::continueOperations(AxisSession& session, uint8_t slot, uint64_t now) noexcept {
    uint32_t authorization = 0, operation = 0;
    const uint32_t next = session.nextOperation();
    if (!next || !services_.lastExperiment(slot, authorization, operation))
        return false;
    return next > operation || firmware_.owner().beginOperation(session.sequence(), operation,
                                                                now + uint64_t(ROUTE_CUTOFF_MS) * 1000, now);
}
// The next grant identity on a slot: above this object's last, and above the channel's last, which K, H
// or a PDO line may have drawn from another range. Zero once exhausted.
uint32_t BenchRoute::nextGrant(uint8_t slot) const noexcept {
    uint32_t authorization = 0, operation = 0;
    const uint32_t last =
        services_.lastExperiment(slot, authorization, operation) && authorization > grant_ ? authorization : grant_;
    return last == UINT32_MAX ? 0 : last + 1;
}
namespace {
// A counter clear's 1, or a home's trigger, withdrew this axis's coordinates and moved its configuration
// epoch on; the session moves the owner's reservation there itself once nothing of it is outstanding, and
// until then it still reads on the clear's or home's original binding. AxisSession::close would drop that
// owed move with the history, leaving the adapter on the old epoch, so a close waits for it.
bool configurationOwed(const AxisSession& s) {
    const L::ActionContext& clear = s.clearAction();
    const L::HomeContext& home = s.homeAction();
    return (clear.coordinatesInvalidated && M::sameBinding(s.binding(), clear.reservation.target.channel.binding)) ||
           (home.coordinatesInvalidated && M::sameBinding(s.binding(), home.reservation.target.channel.binding));
}
} // namespace
const char* BenchRoute::closeSessions(uint8_t& closed) noexcept {
    closed = 0;
    if (occupied_)
        return "record";
    // The firmware's own read can share a session's reservation (ProbeApp::openAxis adopts it).
    if (firmware_.app().readContext().state != M::ReadState::EMPTY || firmware_.app().pendingRequest().owner)
        return "state";
    // Every check before the first close, so that a refusal closes nothing.
    for (uint8_t slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
        const AxisSession* s = sessions_[slot];
        if (!s || !s->isOpen())
            continue;
        if (s->busy() || !firmware_.owner().localTxRetired(slot))
            return "busy";
        if (configurationOwed(*s))
            return "configuration";
        // S34, runs 101 to 106: the close dropped node 1's acknowledged 000F while the drive stood enabled,
        // and every regular stop was then refused until an MCU restart. Keep the session while its latest
        // word is one a regular stop can follow; a stop or release first ends that.
        if (s->closeDropsStopEvidence())
            return "stop";
    }
    for (uint8_t slot = 0; slot < BENCH_ROUTE_SLOTS; ++slot) {
        AxisSession* s = sessions_[slot];
        if (!s || !s->isOpen())
            continue;
        if (!s->close())
            return "owner";
        if (slot < 8) closed = uint8_t(closed | 1u << slot);
        armed_ = false;
    }
    return nullptr;
}
uint8_t BenchRoute::kept(unsigned node) const noexcept {
    const AxisSession* s = session(node);
    if (!s)
        return 0;
    return uint8_t((s->moveFenced() ? KEPT_MOVE_FENCE : 0) | (s->clearBlocked() ? KEPT_CLEAR_BLOCK : 0) |
                   (s->faultBlocked() ? KEPT_FAULT_BLOCK : 0) | (s->velocityNeedsStop() ? KEPT_VELOCITY_STOP : 0) |
                   (s->homeNeedsStop() ? KEPT_HOME_STOP : 0) | (s->motionHistoryWritten() ? KEPT_WRITTEN : 0));
}
bool BenchRoute::armed(RouteArming& output) const noexcept {
    if (!armed_ || isArmingPair(armedPlan_.kind))
        return false;
    output.plan = armedPlan_;
    output.state = &context_.read;
    output.identity = &identity_;
    output.position = armedPosition_;
    output.feedbackUs = armedFeedbackUs_;
    return true;
}
bool BenchRoute::armedPair(RouteArming& first, RouteArming& second) const noexcept {
    if (!armed_ || !isArmingPair(armedPlan_.kind))
        return false;
    const RouteKind single = armedPlan_.kind == RouteKind::ARM_MOVE_PAIR ? RouteKind::ARM_MOVE : RouteKind::ARM_VELOCITY;
    first.plan = second.plan = armedPlan_;
    first.plan.kind = second.plan.kind = single;
    first.plan.pairStartPosition = second.plan.pairStartPosition = 0;
    second.plan.node = armedPartner_;
    second.plan.startPosition = armedPlan_.pairStartPosition;
    first.state = &pairRead_;
    first.identity = &pairIdentity_;
    first.position = pairPosition_;
    first.feedbackUs = pairFeedbackUs_;
    second.state = &context_.read;
    second.identity = &identity_;
    second.position = armedPosition_;
    second.feedbackUs = armedFeedbackUs_;
    return true;
}
// The console's motion counts as a route of the same kind: begin's caps, nothing else.
bool BenchRoute::consoleMotionAllowed(unsigned node, RouteKind kind) const noexcept {
    if (slotFor(node) >= BENCH_ROUTE_SLOTS || !isMotion(kind) || kind == RouteKind::STOP)
        return false;
    const unsigned index = slotFor(node), stop = kind == RouteKind::VELOCITY ? 1 : 0;
    const unsigned stopCase = unsigned(RouteKind::STOP);
    const auto within = [](unsigned count, unsigned add, uint8_t cap) { return !cap || count + add <= cap; };
    return within(motionTotal_, 1u + stop, caps_.motionTotal) &&
           within(motionCases_[unsigned(kind)][index], 1u, caps_.motionPerCase) &&
           within(motionCases_[stopCase][index], stop, caps_.motionPerCase);
}
void BenchRoute::countConsoleMotion(unsigned node, RouteKind kind) noexcept {
    if (slotFor(node) >= BENCH_ROUTE_SLOTS || !isMotion(kind))
        return;
    const auto add = [](uint8_t& value) {
        if (value != UINT8_MAX)
            ++value;
    };
    const unsigned index = slotFor(node);
    add(motionTotal_);
    add(motionCases_[unsigned(kind)][index]);
    if (kind == RouteKind::VELOCITY) { // Its own stop, as begin counts a velocity route's.
        add(motionTotal_);
        add(motionCases_[unsigned(RouteKind::STOP)][index]);
    }
}
bool formatSessionsLine(const BenchRoute* route, const char* refusal, uint8_t closed, char* output,
                        size_t size) noexcept {
    if (!output || !size)
        return false;
    const unsigned one = closed & 1u, two = (closed >> 1) & 1u;
    const int count =
        refusal ? std::snprintf(output, size, "SESSIONS refused reason=%s node1=%u node2=%u; nothing sent%s\n", refusal,
                                one, two, closed ? "; the sessions named stay closed" : ", nothing else changed")
                : std::snprintf(output, size,
                                "SESSIONS closed node1=%u node2=%u kept1=%02x kept2=%02x motion=%u; nothing sent; "
                                "latest controlwords dropped; fences, trials and caps kept\n",
                                one, two, route ? unsigned(route->kept(1)) : 0u, route ? unsigned(route->kept(2)) : 0u,
                                route ? unsigned(route->motionAdmissions()) : 0u);
    if (count < 0 || size_t(count) >= size) {
        output[0] = 0;
        return false;
    }
    return true;
}
// Consume this route's own terminal. False while it has not arrived.
bool BenchRoute::settle(uint64_t now) noexcept {
    C::SdoCompletion done;
    if (!axis().settle(done))
        return false;
    pending_ = false;
    const C::SdoTransfer& t = done.transfer;
    const C::SdoTransfer& e = expected_;
    if (t.operation != e.operation || t.request != e.request || t.step != e.step || t.index != e.index ||
        t.subindex != e.subindex || t.direction != e.direction || t.size != e.size ||
        (t.direction == C::SdoDirection::DOWNLOAD && std::memcmp(t.data, e.data, t.size))) {
        finish(RouteFailure::CORRELATION, "terminal", now);
        return true;
    }
    if (steps_[stepIndex_].kind == STEP_TARGET_WRITE ||
        (steps_[stepIndex_].kind == STEP_WORD_WRITE && record_->plan.kind == RouteKind::CONTROLWORD)) {
        // The probe's own result, whatever it is: an abort code is the measurement.
        record_->probeWritten = true;
        record_->probeOutcome = uint8_t(done.outcome);
        record_->probeAcknowledged = done.protocolAcknowledged;
        record_->probeUncertain = done.effectUncertain;
        record_->probeAbort = done.abortCode;
    }
    if (steps_[stepIndex_].kind == STEP_SAVE) {
        // The save's own terminal, raw, whatever it is; the context consumes it and keeps it uncertain when
        // it is not an acknowledgement. Nothing is resent.
        record_->probeWritten = true;
        record_->probeOutcome = uint8_t(done.outcome);
        record_->probeAcknowledged = done.protocolAcknowledged;
        record_->probeUncertain = done.effectUncertain;
        record_->probeAbort = done.abortCode;
        if (!L::advancePersistence(save_->persistence, work_->live, work_->binding, done, now))
            finish(RouteFailure::CORRELATION, "advance", now);
        return true;
    }
    if (steps_[stepIndex_].kind == STEP_SETTINGS) {
        // SUBDIVISION keeps its write's terminal and its readback's values raw, whatever the library then
        // judges: a drive that stores another 2201 than the one written is the measurement.
        if (record_->plan.kind == RouteKind::SUBDIVISION && t.subindex == 0 &&
            (t.index == L::OBJECT_2200_00.index || t.index == L::OBJECT_2201_00.index)) {
            const unsigned which = t.index == L::OBJECT_2201_00.index ? 1u : 0u;
            if (t.direction == C::SdoDirection::DOWNLOAD && which) {
                record_->probeWritten = true;
                record_->probeOutcome = uint8_t(done.outcome);
                record_->probeAcknowledged = done.protocolAcknowledged;
                record_->probeUncertain = done.effectUncertain;
                record_->probeAbort = done.abortCode;
            } else if (t.direction == C::SdoDirection::UPLOAD && done.outcome == C::SdoOutcome::SUCCESS &&
                       done.size == 2) {
                const uint16_t value = uint16_t(done.data[0] | unsigned(done.data[1]) << 8);
                (which ? record_->driverSubdivision : record_->driverDirection)[1] = value;
                record_->driverReadback = uint8_t(record_->driverReadback | 1u << which);
                record_->driverPresent[1] = record_->driverReadback == 3;
            }
        }
        // LOOP the same for 2500 and 2501: a drive that stores another selector than the one written is the
        // measurement.
        if (record_->plan.kind == RouteKind::LOOP && t.subindex == 0 &&
            (t.index == L::OBJECT_2500_00.index || t.index == L::OBJECT_2501_00.index)) {
            const unsigned which = t.index == L::OBJECT_2501_00.index ? 1u : 0u;
            if (t.direction == C::SdoDirection::DOWNLOAD && !which) {
                record_->probeWritten = true;
                record_->probeOutcome = uint8_t(done.outcome);
                record_->probeAcknowledged = done.protocolAcknowledged;
                record_->probeUncertain = done.effectUncertain;
                record_->probeAbort = done.abortCode;
            } else if (t.direction == C::SdoDirection::UPLOAD && done.outcome == C::SdoOutcome::SUCCESS &&
                       done.size == 2) {
                const uint16_t value = uint16_t(done.data[0] | unsigned(done.data[1]) << 8);
                (which ? record_->controlEncoder : record_->controlLoop)[1] = value;
                record_->controlReadback = uint8_t(record_->controlReadback | 1u << which);
                record_->controlPresent[1] = record_->controlReadback == 3;
            }
        }
        // The transaction consumes every terminal of its own, failures included, and decides what follows.
        RouteWork& w = *work_;
        if (w.transaction.state == L::SettingsState::READING_BACK) {
            // A boot between receipt and settlement can leave a successful upload
            // on a retired sequence. Keep the bytes without confirming restoration.
            const SequenceId id = axis().sequence();
            const Sequence* held = firmware_.owner().sequence(id);
            if (!held || uint32_t(id.slot) + 1 != w.live.sequence || id.generation != w.live.generation ||
                held->operation != w.transaction.operation || held->nodeGeneration != w.live.target.nodeGeneration ||
                !M::sameBinding(held->binding, w.binding))
                w.transaction.readback.read.invalidated = true;
        }
        if (!L::advanceDriver(w.transaction, w.live, w.binding, done, now))
            finish(RouteFailure::CORRELATION, "advance", now);
        return true;
    }
    if (done.outcome != C::SdoOutcome::SUCCESS) {
        // A lost or refused reply leaves its effect unknown; nothing is sent after it.
        finish(RouteFailure::SERVICE, done.effectUncertain ? "uncertain" : "terminal", now);
        return true;
    }
    if (t.direction == C::SdoDirection::DOWNLOAD) {
        ++subStep_;
        const uint8_t kind = steps_[stepIndex_].kind;
        if (kind == STEP_POSITION_WRITES && subStep_ == 1) {
            // The acknowledged 607A, for a later TRIAL_BASE: the target this object last wrote.
            commanded_[slot()] = record_->plan.target;
            commandedTrial_[slot()] = record_->plan.trial;
            commandedEpoch_[slot()] = uint32_t(done.nodeGeneration);
            commandedRelative_[slot()] = record_->plan.kind == RouteKind::RELATIVE;
            commandedKnown_[slot()] = true;
        }
        if (kind == STEP_POSITION_WRITES && subStep_ == 5) {
            // The acknowledged trigger a later REARM may follow, while it stays the latest word.
            triggerOperation_[slot()] = t.operation;
            triggerUs_[slot()] = done.completedUs;
        }
        if (kind == STEP_WORD_WRITE) {
            writtenOperation_ = t.operation;
            writtenUs_ = done.completedUs;
        }
        if (kind == STEP_CHANGE_FALL || kind == STEP_CHANGE_WRITES) {
            if (t.index == 0x607a) {
                commanded_[slot()] = sameEndpointChange(record_->plan.changeCase) ? record_->plan.target
                                                                                  : record_->plan.replacementTarget;
                commandedTrial_[slot()] = record_->plan.trial;
                commandedEpoch_[slot()] = uint32_t(done.nodeGeneration);
                commandedRelative_[slot()] = false;
                commandedKnown_[slot()] = true;
            }
            ++record_->changeWrites;
            const unsigned count = kind == STEP_CHANGE_FALL ? 1u : sameEndpointChange(record_->plan.changeCase) ? 3u
                                   : record_->plan.changeCase == 6 || record_->plan.changeCase == 7 ? 2u : 1u;
            if (subStep_ == count)
                nextStep(now);
            return true;
        }
        if (kind == STEP_MODE_WRITE || kind == STEP_WORD_WRITE || kind == STEP_TARGET_WRITE || subStep_ == 5)
            nextStep(now);
        return true;
    }
    if (readMode_ == READ_SINGLE) {
        if (t.index == L::OBJECT_607A_00.index && done.size == 4) {
            record_->targetReadPresent = true;
            record_->targetRead = int32_t(uint32_t(done.data[0]) | uint32_t(done.data[1]) << 8 |
                                         uint32_t(done.data[2]) << 16 | uint32_t(done.data[3]) << 24);
        }
        // VELOCITY_TARGET's readback, raw: which bytes the drive holds is the question, not their sign.
        if (record_->plan.kind == RouteKind::VELOCITY_TARGET && t.index == 0x60ff) {
            record_->probeReadPresent = true;
            record_->probeSize = done.size;
            std::memcpy(record_->probeRead, done.data, sizeof record_->probeRead);
        }
        readDone(now);
        return true;
    }
    const M::Status advanced = plainRead(readMode_) ? L::advanceRead(context_.read, done, now)
                                                    : L::advanceDriver(context_, done, now);
    if (!advanced) {
        finish(RouteFailure::CORRELATION, "advance", now);
        return true;
    }
    if (context_.read.state == M::ReadState::SUCCEEDED)
        readDone(now);
    else if (context_.read.state != M::ReadState::ACTIVE)
        finish(RouteFailure::SERVICE, "read", now);
    return true;
}
void BenchRoute::nextStep(uint64_t now) noexcept {
    (void)now;
    ++stepIndex_;
    record_->step = stepIndex_;
    subStep_ = 0;
    stepActive_ = readActive_ = false;
}
void BenchRoute::advanceStep(uint64_t now) noexcept {
    const Step& step = steps_[stepIndex_];
    const bool changeRoute = record_->plan.kind == RouteKind::POSITION_CHANGE;
    const bool bareChange = record_->plan.changeCase <= 3 || record_->plan.changeCase == 8;
    if (changeRoute && ((bareChange && (step.kind == STEP_CHANGE_FALL ||
                                       (step.kind == STEP_OBSERVE && step.arg == OBSERVE_AFTER_FALL))) ||
                        (record_->plan.changeCase == 4 && step.kind == STEP_CHANGE_WRITES))) {
        nextStep(now);
        return;
    }
    switch (step.kind) {
    case STEP_STATE:
    case STEP_SECOND:
    case STEP_HOME_STATE:
    case STEP_INPUT_BASE:
    case STEP_INPUT_POLL:
    case STEP_INPUT_STATE:
    case STEP_GROUP:
    case STEP_PRIOR:
    case STEP_TUNING:
    case STEP_SINGLE:
    case STEP_IDENTITY: {
        const bool second = step.kind == STEP_SECOND;
        const bool inputState = step.kind == STEP_INPUT_BASE || step.kind == STEP_INPUT_POLL ||
                                step.kind == STEP_INPUT_STATE;
        if (step.kind == STEP_INPUT_POLL && now < nextCycleUs_)
            return;
        if (step.kind == STEP_INPUT_POLL && now - nextCycleUs_ >= INPUT_POLL_US)
            return finish(RouteFailure::DEADLINE, "input-sample", now);
        const uint8_t mode = step.kind == STEP_STATE || second || step.kind == STEP_HOME_STATE || inputState ? READ_STATE
                             : step.kind == STEP_GROUP || step.kind == STEP_PRIOR ? READ_GROUP
                             : step.kind == STEP_TUNING                        ? READ_TUNING
                             : step.kind == STEP_IDENTITY                      ? READ_IDENTITY
                                                                               : READ_SINGLE;
        if (!readActive_ && second) {
            // The read before this one is the first of the pair; the check judges both.
            record_->first = record_->last;
            record_->firstPresent = true;
            // The session's two-read acknowledgment judges the first read's own evidence too, so it is
            // kept before the second acquisition reuses the context. Begin cleared any arming it held.
            if (record_->plan.kind == RouteKind::ACKNOWLEDGE_STANDSTILL)
                pairRead_ = context_.read;
        }
        if (!readActive_ && !startRead(mode, step.arg, now))
            return;
        serviceRead(now);
        return;
    }
    case STEP_CHECK_MODE:
    case STEP_CHECK_POSITION:
    case STEP_CHECK_REARM:
    case STEP_CHECK_MOVE:
    case STEP_CHECK_RELEASED:
    case STEP_CHECK_MODE_THREE:
    case STEP_CHECK_MODE_PROBE:
    case STEP_CHECK_VELOCITY:
    case STEP_CHECK_TARGET:
    case STEP_CHECK_WITNESS:
    case STEP_CHECK_CONTROLWORD: {
        record_->checkPresent = true;
        record_->check = record_->last;
        const char* why = step.kind == STEP_CHECK_MODE           ? checkMode()
                          : step.kind == STEP_CHECK_POSITION     ? checkPosition()
                          : step.kind == STEP_CHECK_REARM        ? checkRearm()
                          : step.kind == STEP_CHECK_MOVE         ? checkMove()
                          : step.kind == STEP_CHECK_MODE_THREE   ? checkModeThree()
                          : step.kind == STEP_CHECK_MODE_PROBE   ? checkModeProbe()
                          : step.kind == STEP_CHECK_VELOCITY     ? checkVelocity()
                          : step.kind == STEP_CHECK_TARGET       ? checkVelocityTarget()
                          : step.kind == STEP_CHECK_WITNESS      ? checkWitness()
                          : step.kind == STEP_CHECK_CONTROLWORD  ? checkControlword()
                                                                 : checkReleased();
        record_->checkPassed = why == nullptr;
        if (why)
            finish(RouteFailure::PREREQUISITE, why, now);
        else
            nextStep(now);
        return;
    }
    case STEP_ACKNOWLEDGE: {
        record_->checkPresent = true;
        record_->check = record_->last;
        const char* why = checkStandstill();
        record_->checkPassed = why == nullptr;
        if (why)
            return finish(RouteFailure::PREREQUISITE, why, now);
        AxisSession& session = axis();
        const auto fences = [&session]() {
            return uint8_t((session.moveFenced() ? 1u : 0u) | (session.velocityNeedsStop() ? 2u : 0u) |
                           (session.homeNeedsStop() ? 4u : 0u) | (session.faultBlocked() ? 8u : 0u));
        };
        record_->standstillBefore = fences();
        // Two nine-field reads and one turn for this check: the first read's oldest field may be that old.
        // The route's admission bounds the acquisitions from below; the session adds its own last write and,
        // for the fault fence, the time the fault was routed.
        const uint64_t age = 19 * M::serviceBudgetUs(timing().responseTimeoutUs);
        // The fault acknowledgment first: it judges everything the standstill one does on the same pair, so
        // once it holds the standstill one holds too, and its refusal leaves every fence as it was.
        const bool fault = !record_->plan.acknowledgeFault ||
                           session.acknowledgeFaultCleared(pairRead_, context_.read, age, now, record_->startedUs);
        record_->standstillAcknowledged =
            fault && session.acknowledgeStandstill(pairRead_, context_.read, age, now, record_->startedUs);
        record_->standstillAfter = fences();
        if (!record_->standstillAcknowledged)
            return finish(RouteFailure::REFUSED, fault ? "acknowledge" : "acknowledge-fault", now);
        nextStep(now);
        return;
    }
    case STEP_PAIR_NEXT: {
        // Keep the first node's checked reads, as armed() would name them, before the other node's
        // acquisition reuses the scratch; then act on the other node.
        pairRead_ = context_.read;
        pairIdentity_ = identity_;
        pairPosition_ = record_->check.position;
        pairFeedbackUs_ = feedbackUs_;
        record_->pairCheck = record_->check;
        record_->pairCheckPresent = true;
        // From here TRIAL_FIRST, TRIAL_CHECK and TRIAL_LAST are the other node's reads only (node= on them).
        record_->checkPresent = record_->checkPassed = record_->firstPresent = false;
        record_->first = record_->check = record_->last = RouteSnapshot();
        services_.clearUploadExperiment(slot());
        activeNode_ = record_->pairedNode;
        nextStep(now);
        return;
    }
    case STEP_MODE_WRITE:
    case STEP_POSITION_WRITES:
    case STEP_CHANGE_FALL:
    case STEP_CHANGE_WRITES:
    case STEP_WORD_WRITE:
    case STEP_TARGET_WRITE:
        if (!stepActive_ && !startWrite(now))
            return;
        stepActive_ = true;
        serviceWrite(now);
        return;
    case STEP_CHECK_TARGET_AFTER: {
        // The check's verdict stays the check's; this read is judged against it.
        const char* why = checkTargetAfter();
        record_->probeAfter = why ? 2 : 1;
        if (why)
            finish(RouteFailure::OBSERVATION, why, now);
        else
            nextStep(now);
        return;
    }
    case STEP_CHECK_CONTROLWORD_AFTER:
        // The final full read is marked as each cycle is; it counts as read cycles + 1.
        if (!markControlword(record_->last, uint8_t(record_->cycles + 1u), now))
            nextStep(now);
        return;
    case STEP_ENABLE:
        startEnable(now);
        return;
    case STEP_STOP:
        if (record_->plan.travelCase)
            startStop(record_->plan.stopKind, record_->plan.stopDeadlineMs, record_->plan.bestEffortMs,
                      record_->plan.stopIntervalMs, context_.read, now);
        else
            startStop(record_->plan.stopKind, record_->plan.deadlineMs, record_->plan.bestEffortMs,
                      record_->plan.intervalMs, context_.read, now);
        return;
    case STEP_MOVE:
        startMove(now);
        return;
    case STEP_SETTINGS:
        serviceSettings(now);
        return;
    case STEP_SAVE:
        serviceSave(now);
        return;
    case STEP_COMPARE:
        compareDone(now);
        return;
    case STEP_RELEASE:
        startRelease(now);
        return;
    case STEP_OBSERVER_CHECK:
        if (!observerActive_ && !observerPending_ && !startObserverRead(FULL, now)) {
            finish(RouteFailure::INVALIDATED, "observer", now);
            return;
        }
        serviceObserverRead(now);
        return;
    case STEP_CHECK_ALARM:
        // requestClearAlarm judges its own prerequisites; this route refuses first unless the fresh read
        // reports the alarm it is to clear.
        record_->checkPresent = true;
        record_->check = record_->last;
        record_->checkPassed = (record_->last.blocks & 0x0d) == 0x0d && (record_->last.monitor & L::MONITOR_ALARM);
        if (!record_->checkPassed)
            finish(RouteFailure::PREREQUISITE, (record_->last.blocks & 0x0d) == 0x0d ? "no-alarm" : "snapshot", now);
        else
            nextStep(now);
        return;
    case STEP_CLEAR:
        startClear(now);
        return;
    case STEP_MODE_SELECT:
        startModeSelect(now);
        return;
    case STEP_VELOCITY:
        startVelocity(now);
        return;
    case STEP_HOME:
        startHome(now);
        return;
    case STEP_CHECK_LIMITS:
        checkLimitsSnapshot(now);
        return;
    case STEP_OBSERVE:
        serviceObserve(now);
        return;
    default:
        finish(RouteFailure::NONE, "none", now);
        return;
    }
}
bool BenchRoute::startRead(uint8_t mode, uint8_t arg, uint64_t now) noexcept {
    L::ReadTarget target;
    if (!currentTarget(target)) {
        finish(RouteFailure::INVALIDATED, "route", now);
        return false;
    }
    uint64_t deadline = now + ROUTE_OPERATION_US < cutoffUs_ ? now + ROUTE_OPERATION_US : cutoffUs_;
    if (record_->plan.kind == RouteKind::POSITION_CHANGE && record_->changeStopDueUs < deadline)
        deadline = record_->changeStopDueUs;
    const uint32_t operation = deadline > now ? axis().beginOperation(deadline, now) : 0;
    if (!operation) {
        finish(RouteFailure::INVALIDATED, "session", now);
        return false;
    }
    L::ReadOptions options;
    options.responseTimeoutUs = timing().responseTimeoutUs;
    M::Status prepared;
    switch (mode) {
    case READ_STATE:
        prepared = L::prepareState(context_.read, target, operation, now, deadline, options, arg);
        break;
    case READ_IDENTITY:
        // Both bench specimens answer 1009 and 100A in one byte (packet 4), as the firmware's
        // identity experiments read them. A two-byte reply then fails, and nothing is moved.
        options.identityWidths = L::IdentityWidths::MEASURED_U8;
        prepared = L::prepareIdentity(context_.read, target, operation, now, deadline, options);
        break;
    case READ_GROUP:
        // The two bench specimens answer these counts in two bytes (2026-11-04 trials 303, 304,
        // 313, 315 and 2026-12-01 trials 7701, 7702). Child widths remain declared.
        if (arg == uint8_t(L::DriverGroup::SOFT_LIMITS) || arg == uint8_t(L::DriverGroup::IO_OUTPUT_COMMAND) ||
            arg == uint8_t(L::DriverGroup::HOMING))
            options.countWidths = L::CountWidths::MEASURED_U16;
        prepared = L::prepareDriverRead(context_, target, operation, now, deadline, options,
                                        static_cast<L::DriverGroup>(arg));
        break;
    case READ_TUNING:
        prepared = L::prepareTuningRead(context_, target, operation, now, deadline, options,
                                        static_cast<L::TuningGroup>(arg));
        break;
    default: {
        if (arg >= sizeof singles / sizeof singles[0]) {
            finish(RouteFailure::ADMISSION, "prepare", now);
            return false;
        }
        C::SdoTransfer& t = single_;
        t = C::SdoTransfer();
        t.channel = target.channel;
        t.operation = t.request = operation;
        t.step = 1;
        t.index = singles[arg].index;
        t.size = singles[arg].width;
        t.direction = C::SdoDirection::UPLOAD;
        t.readEffect = C::SdoReadEffect::UNQUALIFIED; // A one-use grant, never the accepted list.
        t.deadlineUs = deadline;
        t.responseTimeoutUs = options.responseTimeoutUs;
        singleAdmitted_ = false;
        break;
    }
    }
    if (!prepared) {
        finish(RouteFailure::ADMISSION, "prepare", now);
        return false;
    }
    readMode_ = mode;
    readArg_ = arg;
    readActive_ = true;
    return true;
}
void BenchRoute::serviceRead(uint64_t now) noexcept {
    if (pending_ || record_->terminal)
        return;
    if (readMode_ == READ_SINGLE) {
        if (!singleAdmitted_)
            admit(single_, now);
        return;
    }
    L::PreparedRead next;
    const M::Status yielded = plainRead(readMode_) ? L::nextRead(context_.read, now, next)
                                                   : L::nextDriver(context_, now, next);
    if (!yielded) {
        finish(now >= context_.read.deadlineUs ? RouteFailure::DEADLINE : RouteFailure::ADMISSION, "next", now);
        return;
    }
    if (!next.ready) {
        if (context_.read.state == M::ReadState::SUCCEEDED)
            readDone(now);
        else
            finish(RouteFailure::SERVICE, "read", now);
        return;
    }
    admit(next.transfer, now);
}
void BenchRoute::readDone(uint64_t now) noexcept {
    if (readMode_ == READ_STATE && !snapshot(readArg_, now)) {
        finish(RouteFailure::CORRELATION, "snapshot", now);
        return;
    }
    L::ReadTarget target;
    if (readMode_ == READ_IDENTITY &&
        (!currentTarget(target) || !L::getIdentity(context_.read, target, now, ROUTE_OPERATION_US, identity_))) {
        finish(RouteFailure::CORRELATION, "identity", now);
        return;
    }
    if (readMode_ == READ_IDENTITY) {
        const auto product = firmware_.app().checkDeclaredProduct(target, identity_, now, ROUTE_OPERATION_US);
        const RouteKind kind = record_->plan.kind;
        if (!product && (kind == RouteKind::LIMITS_SNAPSHOT || isArming(kind) || isMotion(kind) || isSettings(kind))) {
            finish(RouteFailure::PREREQUISITE, "product-identity", now);
            return;
        }
    }
    readActive_ = false;
    if (record_->plan.travelCase && readMode_ == READ_GROUP && readArg_ == uint8_t(L::DriverGroup::SOFT_LIMITS)) {
        L::StopInputAssignment assignment;
        L::SoftLimitObservation soft;
        if (!currentTarget(target) || !L::getIo(work_->prior, target, now, ROUTE_OPERATION_US, work_->io) ||
            !L::getStopInputs(work_->io, assignment) ||
            !L::getDriver(context_, target, now, ROUTE_OPERATION_US, work_->limits) ||
            !L::getSoftLimitObservation(work_->limits, soft) || !rememberLimits(record_->plan.node, assignment, soft))
            return finish(RouteFailure::CORRELATION, "travel-inputs", now);
    }
    if (record_->plan.kind == RouteKind::RELEASE && steps_[stepIndex_].kind == STEP_GROUP) {
        // The loop selector for the table's row 2; a failed or unpublished read leaves it absent, and that row
        // then refuses.
        record_->releaseLoopPresent =
            currentTarget(target) && L::getControl(context_, target, now, ROUTE_OPERATION_US, releaseLoop_).isOk();
        record_->releaseLoop = record_->releaseLoopPresent ? uint16_t(releaseLoop_.loopModeRaw) : 0;
    }
    if (record_->plan.kind == RouteKind::BACKUP_COMPARE && save_ && steps_[stepIndex_].kind == STEP_GROUP &&
        (!currentTarget(target) ||
         !recordBackupGroup(save_->after, record_->plan.trial, static_cast<L::DriverGroup>(steps_[stepIndex_].arg),
                            context_, target, now, ROUTE_OPERATION_US))) {
        finish(RouteFailure::CORRELATION, "re-read", now);
        return;
    }
    if (isPersistence(record_->plan.kind) && save_) {
        // Each prerequisite as the library takes it: the identity and state reads whole, the group read.
        const uint8_t kind = steps_[stepIndex_].kind;
        if (kind == STEP_IDENTITY)
            save_->prior.identity = context_.read;
        else if (kind == STEP_STATE)
            save_->prior.state = context_.read;
        else if (kind == STEP_GROUP && steps_[stepIndex_].arg == uint8_t(L::DriverGroup::PERSISTENCE)) {
            // 2300 before the save (0) or after its acknowledgement (1), raw; an unpublished read stays absent.
            const unsigned which = record_->savePrepared ? 1 : 0;
            L::DriverObservation raw;
            record_->save2300Present[which] = currentTarget(target) &&
                                              L::getDriver(context_, target, now, ROUTE_OPERATION_US, raw).isOk() &&
                                              raw.group == L::DriverGroup::PERSISTENCE;
            record_->save2300[which] = record_->save2300Present[which] ? raw.persistenceRaw : 0;
        } else if (kind == STEP_GROUP) {
            const L::DriverGroup group = static_cast<L::DriverGroup>(steps_[stepIndex_].arg);
            if (group == L::DriverGroup::MOTION_PARAMETERS)
                save_->prior.configuration = context_;
            // RESTORE: each typed group into this node's backup record, a fresh one per route, the trial its
            // identity. A group the record refuses ends the route before the restore.
            PersistenceBackup& b = backups_[slot()];
            if (record_->plan.kind == RouteKind::RESTORE) {
                if (b.recordId != record_->plan.trial) {
                    b = PersistenceBackup();
                    restoreEffects_[slot()] = false; // begin admitted the replacement.
                }
                if (!currentTarget(target) ||
                    !recordBackupGroup(b, record_->plan.trial, group, context_, target, now, ROUTE_OPERATION_US)) {
                    finish(RouteFailure::CORRELATION, "backup", now);
                    return;
                }
            }
        }
    }
    if (steps_[stepIndex_].kind == STEP_PRIOR)
        work_->prior = context_; // Assigned in place: the next read reuses context_.
    if (steps_[stepIndex_].kind == STEP_GROUP &&
        (record_->plan.kind == RouteKind::SUBDIVISION || record_->plan.kind == RouteKind::LOOP))
        publishGroup(2, &context_, now); // The DRIVER or CONTROL read after the transaction, at the new epoch.
    if (steps_[stepIndex_].kind == STEP_HOME_STATE)
        work_->observer = context_.read; // Keep fresh state while context_ is reused for later group reads.
    const uint8_t step = steps_[stepIndex_].kind;
    if (step == STEP_INPUT_BASE) {
        const RouteSnapshot& s = record_->last;
        if (s.errorRegister || s.errorCode || s.velocity || (s.statusword & CONTROLWORD_ENABLED_BITS) ||
            !(s.monitor & L::MONITOR_RELEASED) || (s.monitor & (L::MONITOR_RUNNING | L::MONITOR_ALARM)))
            return finish(RouteFailure::PREREQUISITE, "released-still", now);
        record_->first = s;
        record_->firstPresent = true;
    } else if (step == STEP_INPUT_POLL || step == STEP_INPUT_STATE) {
        const RouteSnapshot& a = record_->first;
        const RouteSnapshot& b = record_->last;
        if (a.monitor != b.monitor || a.statusword != b.statusword ||
            a.errorCode != b.errorCode || a.errorRegister != b.errorRegister || a.position != b.position ||
            a.mode != b.mode || b.velocity)
            return finish(RouteFailure::OBSERVATION, "input-state-changed", now);
        if (step == STEP_INPUT_POLL) {
            ++record_->cycles;
            nextCycleUs_ += INPUT_POLL_US;
        }
    }
    if (steps_[stepIndex_].kind == STEP_OBSERVE)
        observeDone(now);
    else
        nextStep(now);
}
bool BenchRoute::snapshot(uint8_t mask, uint64_t now) noexcept {
    L::ReadTarget target;
    if (!currentTarget(target))
        return false;
    // ERROR_HISTORY has no RouteSnapshot field: it is kept apart, and a read of it alone leaves the
    // latest snapshot as it was. The library publishes only the active entries; nothing else is copied.
    if (mask & HISTORY_STATE) {
        if (!L::getStateBlock(context_.read, L::StateBlock::ERROR_HISTORY, target, now, ROUTE_OPERATION_US, block_) ||
            block_.errorCount > 4)
            return false;
        record_->historyPresent = true;
        record_->historyCount = block_.errorCount;
        for (unsigned i = 0; i < 4; ++i)
            record_->history[i] = i < block_.errorCount ? block_.errorHistory[i] : 0;
        if (mask == HISTORY_STATE)
            return true;
    }
    RouteSnapshot s;
    uint64_t feedback = feedbackUs_;
    uint16_t logical = 0;
    uint32_t digital = 0;
    const L::StateBlock blocks[] = {L::StateBlock::ERRORS, L::StateBlock::MONITORS, L::StateBlock::STATUS,
                                    L::StateBlock::FEEDBACK, L::StateBlock::INPUTS};
    for (L::StateBlock block : blocks) {
        const uint8_t bit = uint8_t(1u << unsigned(block));
        if (!(mask & bit))
            continue;
        if (!L::getStateBlock(context_.read, block, target, now, ROUTE_OPERATION_US, block_))
            return false;
        s.blocks = uint8_t(s.blocks | bit);
        switch (block) {
        case L::StateBlock::ERRORS:
            s.errorRegister = block_.errorRegister;
            s.errorCode = block_.errorCode;
            break;
        case L::StateBlock::MONITORS:
            s.monitor = block_.monitor;
            s.logicalInputs = logical = block_.logicalInputs;
            break;
        case L::StateBlock::INPUTS:
            digital = block_.digitalInputs;
            break;
        case L::StateBlock::STATUS:
            s.statusword = block_.statusword;
            s.mode = block_.modeRaw;
            break;
        default:
            s.position = block_.actualPosition;
            s.velocity = block_.actualVelocity;
            // The conservative earliest bound: a witness from it can only look older than it is.
            feedback = block_.window.earliestUs;
            break;
        }
    }
    record_->last = s;
    feedbackUs_ = feedback;
    // 2101 and 60FD are kept only from a read that names INPUTS: IO_DI3's look after its readback.
    if (mask & (1u << unsigned(L::StateBlock::INPUTS))) {
        record_->inputsPresent = true;
        record_->logicalInputs = logical;
        record_->digitalInputs = digital;
    }
    return true;
}
void BenchRoute::admit(const C::SdoTransfer& transfer, uint64_t now) noexcept {
    // A reply can precede its final TX report; only the owner can say the last frame retired.
    if (!firmware_.owner().localTxRetired(slot()))
        return;
    // No exchange starts unless its whole queue and response budget fits before its own operation
    // deadline, which is never after the route cutoff: one cut there with its request possibly sent left
    // node 2's route unresolved until an MCU restart (trial 213). The route ends here instead, with
    // nothing in flight. A 000B is a stop word, and a stop word sent late is better than none.
    const bool stopWord = transfer.direction == C::SdoDirection::DOWNLOAD && transfer.index == 0x6040 &&
                          transfer.size == 2 && transfer.data[0] == 0x0b && transfer.data[1] == 0;
    const uint64_t budget = M::serviceBudgetUs(transfer.responseTimeoutUs);
    if (!stopWord && (transfer.deadlineUs <= now || transfer.deadlineUs - now < budget)) {
        finish(RouteFailure::DEADLINE, transfer.deadlineUs >= cutoffUs_ ? "cutoff" : "operation", now);
        return;
    }
    // Every unqualified upload and every write of this route's own takes an exact one-use grant,
    // as the PDO and heartbeat experiments do. The session's enable and stop words do not.
    const bool upload = transfer.direction == C::SdoDirection::UPLOAD;
    if ((!upload || transfer.readEffect == C::SdoReadEffect::UNQUALIFIED) &&
        !(grantedOperation_ == transfer.operation && grantedStep_ == transfer.step)) {
        L::ReadTarget target;
        const uint32_t grant = nextGrant(slot());
        if (!grant || !currentTarget(target) ||
            !(upload ? services_.authorizeUploadExperiment(slot(), transfer, target.nodeGeneration, grant, now)
                     : services_.authorizeDownloadExperiment(slot(), transfer, target.nodeGeneration, grant, now))) {
            finish(RouteFailure::AUTHORIZATION, "grant", now);
            return;
        }
        grant_ = grant;
        grantedOperation_ = transfer.operation;
        grantedStep_ = transfer.step;
    }
    const bool bareParameter = record_->plan.kind == RouteKind::POSITION_CHANGE &&
        steps_[stepIndex_].kind == STEP_CHANGE_WRITES &&
        (record_->plan.changeCase <= 3 || record_->plan.changeCase == 8);
    const BusAdmission admission = bareParameter
        ? axis().admitPositionChangeParameter(transfer, record_->plan.trial, now, settingsAgeUs())
        : axis().admitPrepared(transfer, now);
    if (admission == BusAdmission::RESULTS_FULL)
        return; // Unsent: the same work, under the same grant, is offered again.
    if (admission != BusAdmission::ACCEPTED) {
        record_->admission = uint8_t(admission);
        finish(RouteFailure::ADMISSION, "owner", now);
        return;
    }
    expected_ = transfer;
    pending_ = true;
    if (record_->plan.kind == RouteKind::POSITION_CHANGE && transfer.direction == C::SdoDirection::DOWNLOAD) {
        if (transfer.index == 0x607a)
            commandedKnown_[slot()] = false;
        if (steps_[stepIndex_].kind == STEP_POSITION_WRITES && transfer.index == 0x6040)
            record_->changeTriggerPossible = true;
        if (steps_[stepIndex_].kind == STEP_CHANGE_FALL || steps_[stepIndex_].kind == STEP_CHANGE_WRITES)
            record_->changeStarted = true;
    }
    if (readMode_ == READ_SINGLE && transfer.direction == C::SdoDirection::UPLOAD)
        singleAdmitted_ = true;
}
bool BenchRoute::checkPositionPulse(uint64_t now) noexcept {
    const auto step = steps_[stepIndex_].kind;
    if (step != STEP_POSITION_WRITES && step != STEP_CHANGE_WRITES && step != STEP_CHANGE_FALL)
        return true;
    const RoutePlan& plan = record_->plan;
    const uint32_t rpm = (plan.changeCase == 1 || plan.changeCase == 5) && plan.changeValue > plan.rpm
                             ? plan.changeValue : plan.rpm;
    const auto status = L::checkPulseRate(axis().reservation(), rpm, now, settingsAgeUs());
    if (!status) {
        record_->statusPresent = true;
        record_->statusCode = uint8_t(status.code);
        record_->statusDetail = status.detail;
        record_->statusMessage = status.msg;
    }
    return status.isOk();
}
bool BenchRoute::startWrite(uint64_t now) noexcept {
    if (!checkPositionPulse(now)) {
        finish(RouteFailure::REFUSED, "pulse-rate", now);
        return false;
    }
    // A planned stop refused for the cutoff would leave the trigger's motion running: refuse before
    // the first write unless the stop still fits when it is asked for at its latest.
    if (record_->plan.kind != RouteKind::POSITION_CHANGE && steps_[stepIndex_].kind == STEP_POSITION_WRITES && record_->plan.stopKind &&
        now + positionStopUs(record_->plan) > cutoffUs_) {
        finish(RouteFailure::REFUSED, "deadline", now);
        return false;
    }
    uint64_t deadline = now + ROUTE_OPERATION_US < cutoffUs_ ? now + ROUTE_OPERATION_US : cutoffUs_;
    if (record_->plan.kind == RouteKind::POSITION_CHANGE && record_->changeStopDueUs < deadline)
        deadline = record_->changeStopDueUs;
    const uint32_t operation = deadline > now ? axis().beginOperation(deadline, now) : 0;
    if (!operation) {
        finish(RouteFailure::INVALIDATED, "session", now);
        return false;
    }
    writeOperation_ = operation;
    writeDeadlineUs_ = deadline;
    subStep_ = 0;
    readMode_ = READ_STATE; // Not a read; settle uses the transfer direction.
    return true;
}
bool BenchRoute::writeTransfer(C::SdoTransfer& output) const noexcept {
    L::ReadTarget target;
    if (!currentTarget(target))
        return false;
    const RoutePlan& p = record_->plan;
    C::SdoTransfer t;
    t.channel = target.channel;
    t.operation = t.request = writeOperation_;
    t.step = subStep_ + 1u;
    t.direction = C::SdoDirection::DOWNLOAD;
    uint32_t value = 0;
    if (steps_[stepIndex_].kind == STEP_CHANGE_FALL || steps_[stepIndex_].kind == STEP_CHANGE_WRITES) {
        const uint8_t selected = p.changeCase;
        const bool fall = steps_[stepIndex_].kind == STEP_CHANGE_FALL;
        if (fall) {
            if (subStep_)
                return false;
            t.index = 0x6040;
            t.size = 2;
            value = 0x000f;
        } else if (selected <= 3 || selected == 8) {
            if (subStep_)
                return false;
            t.index = selected == 1 ? 0x6081 : selected == 2 ? 0x6083 : selected == 3 ? 0x6084 : 0x607a;
            t.size = 4;
            value = selected == 8 ? uint32_t(p.replacementTarget) : p.changeValue;
        } else if (sameEndpointChange(selected)) {
            // Case 5's sequence: the changed 6081 (5), 6083 (9) or 6084 (10), the move's own 607A again, then
            // 003F. Each write follows the previous acknowledgement; the written object is never restored.
            if (subStep_ >= 3)
                return false;
            const uint16_t changed = selected == 5 ? 0x6081 : selected == 9 ? 0x6083 : 0x6084;
            t.index = subStep_ == 0 ? changed : subStep_ == 1 ? 0x607a : 0x6040;
            t.size = subStep_ == 2 ? 2 : 4;
            value = subStep_ == 0 ? p.changeValue : subStep_ == 1 ? uint32_t(p.target) : 0x003f;
        } else {
            if (subStep_ >= 2)
                return false;
            t.index = subStep_ == 0 ? 0x607a : 0x6040;
            t.size = subStep_ == 0 ? 4 : 2;
            value = subStep_ == 0 ? uint32_t(p.replacementTarget) : selected == 6 ? 0x003f : 0x001f;
        }
    } else if (steps_[stepIndex_].kind == STEP_MODE_WRITE) {
        // MODE_PROBE only: 2F 60 60 00 <candidate> 00 00 00. MODE_ONE and MODE_THREE use the typed
        // prepareModeSelect through the session since prompt 57; undocumented codes stay here (D17).
        // EDS U8 WO against the manuals' I8 RW; every candidate is one positive byte either way.
        if (p.kind != RouteKind::MODE_PROBE)
            return false;
        t.index = 0x6060;
        t.size = 1;
        value = p.modeRaw;
    } else if (steps_[stepIndex_].kind == STEP_TARGET_WRITE) {
        // 23 FF 60 00 and the line's value in four bytes, two's complement: EDS [60FF] and EN86/ZH86 p17
        // declare I32, p13 U32, and both are these four bytes. 60FF has no generated declaration while the
        // claims conflict (gate Q03). One write, never a second.
        if (subStep_)
            return false;
        t.index = 0x60ff;
        t.size = 4;
        value = uint32_t(p.velocityValue);
    } else if (steps_[stepIndex_].kind == STEP_WORD_WRITE) {
        const uint8_t word = steps_[stepIndex_].arg;
        // CONTROLWORD's line word, judged against the reviewed set once more here, however the plan was built.
        const bool line = word == WORD_LINE && p.kind == RouteKind::CONTROLWORD && controlwordReviewed(p.controlword);
        if (subStep_ || (!line && word >= sizeof WORDS / sizeof WORDS[0]))
            return false; // One word, never a second.
        t.index = L::OBJECT_6040_00.index; // 2B 40 60 00 0F 00 00 00, 0B, 06 or 07; CONTROLWORD's 00, 06, 0B or 80.
        t.size = L::OBJECT_6040_00.widthBytes;
        value = line ? p.controlword : WORDS[word];
    } else {
        const L::ObjectDescriptor* const objects[] = {&L::OBJECT_607A_00, &L::OBJECT_6081_00,
                                                      &L::OBJECT_6083_00, &L::OBJECT_6084_00,
                                                      &L::OBJECT_6040_00};
        if (subStep_ >= 5)
            return false;
        t.index = objects[subStep_]->index;
        t.size = objects[subStep_]->widthBytes;
        // 15 to 31 for an absolute target, 15 to 95 for a relative one (bit 6, EN86/ZH86 p12).
        const uint32_t trigger = p.kind == RouteKind::RELATIVE ? 0x005f : 0x001f;
        const uint32_t values[] = {uint32_t(p.target), p.rpm, p.rampUpMs, p.rampDownMs, trigger};
        value = values[subStep_];
    }
    for (unsigned i = 0; i < t.size; ++i)
        t.data[i] = uint8_t(value >> (8 * i));
    t.deadlineUs = writeDeadlineUs_;
    t.responseTimeoutUs = timing().responseTimeoutUs;
    // Prompt 55's forced trigger timeout: only the POSITION or RELATIVE trigger word takes the line's budget.
    const bool triggerWord = steps_[stepIndex_].kind != STEP_CHANGE_FALL &&
                             steps_[stepIndex_].kind != STEP_CHANGE_WRITES &&
                             steps_[stepIndex_].kind != STEP_MODE_WRITE &&
                             steps_[stepIndex_].kind != STEP_TARGET_WRITE &&
                             steps_[stepIndex_].kind != STEP_WORD_WRITE && subStep_ == 4;
    if (triggerWord && p.triggerResponseUs &&
        (p.kind == RouteKind::POSITION || p.kind == RouteKind::RELATIVE))
        t.responseTimeoutUs = p.triggerResponseUs;
    // The public codec checks the exact expedited request these values make, as MotionPreview does.
    M::Frame frame;
    frame.id = t.channel.clientToServerId;
    frame.dlc = frame.payloadLength = 8;
    frame.data[0] = uint8_t(0x23u | (4u - t.size) << 2);
    frame.data[1] = uint8_t(t.index);
    frame.data[2] = uint8_t(t.index >> 8);
    frame.data[3] = t.subindex;
    std::memcpy(frame.data + 4, t.data, t.size);
    C::SdoExpectation expected;
    expected.channel = t.channel;
    expected.index = t.index;
    expected.subindex = t.subindex;
    expected.width = t.size;
    expected.direction = C::SdoDirection::DOWNLOAD;
    if (!C::checkRequest(frame, expected))
        return false;
    output = t;
    return true;
}
void BenchRoute::serviceWrite(uint64_t now) noexcept {
    if (pending_ || record_->terminal)
        return;
    const Step& step = steps_[stepIndex_];
    // The check step judged the predecessor on an earlier turn. It must still hold now, at each
    // offer of the first write of each step, or nothing is written.
    if (record_->plan.kind == RouteKind::POSITION_CHANGE &&
        (step.kind == STEP_CHANGE_FALL || step.kind == STEP_CHANGE_WRITES) && subStep_ == 0) {
        if (const char* why = checkPositionChange(now)) {
            finish(RouteFailure::PREREQUISITE, why, now);
            return;
        }
    }
    if (subStep_ == 0) {
        if (const char* why = predecessor(step.kind, step.arg)) {
            finish(RouteFailure::PREREQUISITE, why, now);
            return;
        }
    }
    C::SdoTransfer t;
    if (!writeTransfer(t)) {
        finish(RouteFailure::ADMISSION, "codec", now);
        return;
    }
    admit(t, now);
    if (pending_ && subStep_ == 0 && step.kind != STEP_MODE_WRITE) {
        // From here no earlier trigger or halt can be the latest word.
        triggerOperation_[slot()] = haltOperation_[slot()] = 0;
    }
    if (pending_ && subStep_ == 0 && step.kind == STEP_POSITION_WRITES)
        commandedKnown_[slot()] = false; // This 607A may reach the drive unacknowledged.
}
// The session history each write needs, judged at its check step and again when the write is offered.
// POSITION and RELATIVE: the session's acknowledged 000F. REARM: the acknowledged predecessor it names,
// of a finished record. WORD67's 0007: its own acknowledged 0006. RELEASED_QUICK's 000B, WORD67's 0006
// and the mode select of MODE_ONE and MODE_THREE follow any word, or none, but only the one recorded at
// admission: another writer since would make the check's reads stale. The mode select's own evidence is
// the drive's fresh report, judged by prepareModeSelect: no per-boot history since prompt 57.
const char* BenchRoute::predecessor(uint8_t write, uint8_t word) const noexcept {
    const C::SdoCompletion* control = axis().latestControl();
    if (write == STEP_CHANGE_FALL || write == STEP_CHANGE_WRITES) {
        const bool bare = record_->plan.changeCase <= 3 || record_->plan.changeCase == 8;
        const uint16_t expected = write == STEP_CHANGE_FALL || bare ? 0x001f : 0x000f;
        return control && control->transfer.data[0] == expected && control->transfer.data[1] == 0 ? nullptr : "control";
    }
    if (write == STEP_POSITION_WRITES)
        return control && control->transfer.data[0] == 0x0f && control->transfer.data[1] == 0 ? nullptr : "control";
    if (record_->plan.kind == RouteKind::REARM)
        return rearmable(slot(), axis(), record_->plan.predecessor) ? nullptr : "control";
    if (word == WORD_SEVEN)
        return control && control->transfer.operation == writtenOperation_ && control->completedUs == writtenUs_ &&
                       control->transfer.data[0] == 0x06 && control->transfer.data[1] == 0
                   ? nullptr
                   : "control";
    const RouteRecord& r = *record_;
    const bool same = control ? r.priorPresent && control->transfer.operation == r.priorOperation &&
                                    control->completedUs == r.priorUs
                              : !r.priorPresent;
    return same ? nullptr : "control";
}
// MODE_ONE's check of its two fresh full reads. A first read of mode 3 is the released start, judged on
// both. Otherwise the power-up baseline as packet 15 P2 states it, on both reads; prepareModeSelect then
// admits only its measured power-up report (6041 8037, 2100 0001) and judges the second read itself.
const char* BenchRoute::checkMode() const noexcept {
    if (const char* why = predecessor(STEP_MODE_SELECT))
        return why;
    if (!record_->firstPresent)
        return "snapshot";
    if (record_->first.mode == 3)
        return checkModeOneReleased();
    const RouteSnapshot* const reads[] = {&record_->first, &record_->check};
    for (const RouteSnapshot* s : reads) {
        if ((s->blocks & FULL) != FULL)
            return "snapshot";
        if (s->errorRegister)
            return "error-register";
        if (s->errorCode)
            return "fault-code";
        if (s->monitor & L::MONITOR_ALARM)
            return "alarm";
        if (s->monitor & L::MONITOR_RUNNING)
            return "running";
        if (s->velocity)
            return "velocity";
        if (s->mode != 0)
            return "mode"; // The packet 11 baseline read mode 0; anything else changed since.
    }
    return nullptr;
}
// MODE_ONE from the released mode 3 standstill a stop left, with the drives kept powered
// (2026-11-10), on both fresh reads: 2100 bit 4 released and alarm clear, 6041 bits 0..6 the release
// pattern 0x50, mode 3, 606C 0, 1001 and 603F 0, and the same 6064. 2100 running may stay latched with
// that release, as a moving quick stop leaves it (2100=0015, reads 1514 and 1608). The mode changes on
// no drive that reports itself enabled (Q11), as for MODE_THREE.
const char* BenchRoute::checkModeOneReleased() const noexcept {
    const RouteSnapshot* const reads[] = {&record_->first, &record_->check};
    for (const RouteSnapshot* s : reads) {
        if ((s->blocks & FULL) != FULL)
            return "snapshot";
        if (s->errorRegister)
            return "error-register";
        if (s->errorCode)
            return "fault-code";
        if (s->monitor & L::MONITOR_ALARM)
            return "alarm";
        if (!(s->monitor & L::MONITOR_RELEASED))
            return "unreleased";
        if ((s->statusword & RELEASED_PATTERN_MASK) != RELEASED_PATTERN)
            return "status";
        if (s->mode != 3)
            return "mode";
        if (s->velocity)
            return "velocity";
    }
    if (record_->first.position != record_->check.position)
        return "position";
    return nullptr;
}
// A fresh full read of an idle, enabled-looking drive in mode 1, from POSITION's prerequisite list.
// No mask beyond the documented 2100 bits and 6041 low bits is judged here.
const char* BenchRoute::checkIdle(const RouteSnapshot& s) const noexcept {
    if ((s.blocks & FULL) != FULL)
        return "snapshot";
    if (s.errorRegister)
        return "error-register";
    if (s.errorCode)
        return "fault-code";
    if (s.monitor & L::MONITOR_ALARM)
        return "alarm";
    if (s.monitor & L::MONITOR_RUNNING)
        return "running";
    if (s.monitor & L::MONITOR_RELEASED)
        return "released";
    if (s.mode != 1)
        return "mode";
    if ((s.statusword & L::STATUS_LOW_BITS) != L::STATUS_LOW_BITS)
        return "status";
    if (s.velocity)
        return "velocity";
    return nullptr;
}
const char* BenchRoute::checkPosition() const noexcept {
    if (const char* why = predecessor(STEP_POSITION_WRITES))
        return why;
    if (const char* why = checkIdle(record_->last))
        return why;
    if (record_->last.position != startPosition())
        return "position";
    return nullptr;
}
// Nothing about the position is asked: the 000F follows a finished experiment whose travel is the
// unknown. Every value read is kept in TRIAL_CHECK.
const char* BenchRoute::checkRearm() const noexcept {
    if (const char* why = predecessor(STEP_WORD_WRITE, WORD_REARM))
        return why;
    return checkIdle(record_->last);
}
// The route's own fail-closed check before the library's: the library judges the same 000F, mode,
// low bits and 2100 again with its own age, and the acceptance report against the host's mask. A
// relative witness also claims standstill, so its first read must pass the same check: two fresh reads
// with 606C 0 and the same reviewed 6064, running clear in both.
const char* BenchRoute::checkMove() const noexcept {
    if (axis().moveFenced())
        return "fenced";
    if (record_->plan.relativeBase || record_->plan.travelCase) {
        if (!record_->firstPresent)
            return "snapshot";
        if (const char* why = checkIdle(record_->first))
            return why;
        if (record_->first.position != record_->plan.startPosition)
            return "position";
    }
    return checkPosition();
}
// RELEASED_QUICK's and WORD67's prerequisite list, on both fresh reads. No predecessor: the drive's
// own report is the evidence of the released state, whatever led to it.
const char* BenchRoute::checkReleased() const noexcept {
    if (!record_->firstPresent)
        return "snapshot";
    const RouteSnapshot* const reads[] = {&record_->first, &record_->check};
    for (const RouteSnapshot* s : reads) {
        if ((s->blocks & FULL) != FULL)
            return "snapshot";
        if (s->errorRegister)
            return "error-register";
        if (s->errorCode)
            return "fault-code";
        if (s->monitor & L::MONITOR_ALARM)
            return "alarm";
        if (!(s->monitor & L::MONITOR_RELEASED))
            return "unreleased";
        if (s->mode != 1)
            return "mode";
        if (s->statusword & L::STATUS_LOW_BITS)
            return "status";
        if (s->velocity)
            return "velocity";
    }
    // 2100 bit 2 stayed set after a 000B stopped a 30 rpm move (trial 213), with the target not
    // reached: there it reports no motion. So it is admitted only with 6064 unchanged across the reads.
    if (((record_->first.monitor | record_->check.monitor) & L::MONITOR_RUNNING) &&
        record_->first.position != record_->check.position)
        return "running";
    return nullptr;
}
// MODE_THREE's prerequisite list, on both fresh reads: the drive reports itself released and stationary
// in a reviewed source mode, so the mode changes on no enabled drive (Q11). Low bits 000 and 001 are the
// released reports both specimens gave, after 000B and after word 6; 606C zero and 6064 the same in both.
// 2100 running may be the latch a moving 000B leaves (0014/0015 with 4050/C050, which stays for minutes):
// released, stationary and unchanged in both reads, as MODE_ONE's released start admits it. On 2026-11-11
// a console moving quick stop left node 2 latched, and this check was the only route back to a velocity
// run, which itself admits the latch (S18).
const char* BenchRoute::checkModeThree() const noexcept {
    if (const char* why = predecessor(STEP_MODE_SELECT))
        return why;
    if (!record_->firstPresent)
        return "snapshot";
    const RouteSnapshot* const reads[] = {&record_->first, &record_->check};
    for (const RouteSnapshot* s : reads) {
        if ((s->blocks & FULL) != FULL)
            return "snapshot";
        if (s->errorRegister)
            return "error-register";
        if (s->errorCode)
            return "fault-code";
        if (s->monitor & L::MONITOR_ALARM)
            return "alarm";
        if (!(s->monitor & L::MONITOR_RELEASED))
            return "unreleased";
        if ((s->statusword & L::STATUS_LOW_BITS) > 1)
            return "status";
        if (s->mode != 0 && s->mode != 1)
            return "mode";
        if (s->velocity)
            return "velocity";
    }
    if (record_->first.position != record_->check.position)
        return "position";
    return nullptr;
}
const char* BenchRoute::checkPositionChange(uint64_t now) noexcept {
    L::ReadTarget target;
    if (!currentTarget(target) || context_.read.state != M::ReadState::SUCCEEDED || context_.read.uncertain)
        return "snapshot";
    const L::StateBlock blocks[] = {L::StateBlock::MONITORS, L::StateBlock::STATUS, L::StateBlock::FEEDBACK};
    for (L::StateBlock block : blocks)
        if (!L::getStateBlock(context_.read, block, target, now,
                             7 * M::serviceBudgetUs(timing().responseTimeoutUs), block_))
            return "stale-change";
    const RouteSnapshot& s = record_->last;
    const RoutePlan& p = record_->plan;
    if ((s.blocks & IMAGE) != IMAGE || s.mode != 1 || (s.statusword & L::STATUS_LOW_BITS) != 7)
        return "snapshot";
    if ((s.monitor & (L::MONITOR_ALARM | L::MONITOR_RELEASED)) || !(s.monitor & L::MONITOR_RUNNING))
        return "not-running";
    if (s.velocity == 0)
        return "not-running";
    if (s.position < p.startPosition || s.velocity < 0 || s.position >= p.target)
        return "direction";
    if (retargetChange(p.changeCase) && p.replacementTarget <= s.position)
        return "target-behind";
    return nullptr;
}
void BenchRoute::startPositionChangeStop(uint64_t now) noexcept {
    readActive_ = stepActive_ = false;
    const RoutePlan& p = record_->plan;
    if (now >= record_->changeStopEndUs) {
        stopAttempted_ = true;
        finish(RouteFailure::DEADLINE, "stop-deadline", now);
        return;
    }
    const uint8_t kind = endFailure_ != RouteFailure::NONE ? 2 : p.stopKind;
    startStop(kind, p.stopDeadlineMs, p.bestEffortMs, p.stopIntervalMs, context_.read, now);
}
// Probe admission is a disabled-state experiment, independent of enabled mode-change claims.
// A latched running bit is admitted only beside repeated stationary position and released reports.
const char* BenchRoute::checkModeProbe() const noexcept {
    if (const char* why = predecessor(STEP_MODE_WRITE))
        return why;
    if (!record_->firstPresent)
        return "snapshot";
    const RouteSnapshot* const reads[] = {&record_->first, &record_->check};
    for (const RouteSnapshot* s : reads) {
        if ((s->blocks & FULL) != FULL)
            return "snapshot";
        if (s->errorRegister)
            return "error-register";
        if (s->errorCode)
            return "fault-code";
        if (s->monitor & L::MONITOR_ALARM)
            return "alarm";
        if (!(s->monitor & L::MONITOR_RELEASED))
            return "unreleased";
        if ((s->statusword & L::STATUS_LOW_BITS) > 1)
            return "status";
        if (s->velocity)
            return "velocity";
        if (s->mode != 0 && !probeMode(s->mode))
            return "mode";
    }
    if (record_->first.position != record_->check.position)
        return "position";
    if (record_->first.mode != record_->check.mode)
        return "mode";
    return nullptr;
}
const char* BenchRoute::checkModeProbeCycle(const RouteSnapshot& s) const noexcept {
    if ((s.blocks & IMAGE) != IMAGE)
        return "snapshot";
    if ((s.blocks & ERROR_STATE) && s.errorRegister)
        return "error-register";
    if ((s.blocks & ERROR_STATE) && s.errorCode)
        return "fault-code";
    if (!(s.monitor & L::MONITOR_RELEASED))
        return "unreleased";
    if ((s.statusword & L::STATUS_LOW_BITS) > 1)
        return "status";
    if (s.velocity)
        return "velocity";
    if (s.position != record_->check.position)
        return "position";
    if ((s.monitor & L::MONITOR_RUNNING) && !(record_->check.monitor & L::MONITOR_RUNNING))
        return "running";
    // Any displayed mode is evidence, including an ignored candidate; no motion capability opens.
    return nullptr;
}
// VELOCITY's own fail-closed check before the library's, which judges released standstill, alarm, the
// dialect and the mode again with its own age: released and stationary in mode 3, with 1001 and 603F
// zero, which the library does not read. Low bits 000, 001 or 011 as the library admits them.
const char* BenchRoute::checkVelocity() const noexcept {
    const RouteSnapshot& s = record_->last;
    if ((s.blocks & FULL) != FULL)
        return "snapshot";
    if (s.errorRegister)
        return "error-register";
    if (s.errorCode)
        return "fault-code";
    if (s.monitor & L::MONITOR_ALARM)
        return "alarm";
    if (!(s.monitor & L::MONITOR_RELEASED))
        return "unreleased";
    const uint16_t low = uint16_t(s.statusword & L::STATUS_LOW_BITS);
    // After a moving quick stop the release keeps 2100 running latched (2100=0015, 6041=C050, reads 1514
    // and 1608). The library admits that latch with low bits 000 in mode 3 only, and its word 6 cycle
    // must repeat this 6064.
    if ((s.monitor & L::MONITOR_RUNNING) && low != 0)
        return "running";
    if (low != 0 && low != 1 && low != 3)
        return "status";
    if (s.mode != 3)
        return "mode"; // MODE_THREE first: this route claims no mode change.
    if (s.velocity)
        return "velocity";
    return nullptr;
}
// ARM_WITNESS: both reads at the host's reviewed 6064, and both idle and enabled as MOVE's relative
// witness requires them, or both released as RELEASED_QUICK requires them. Either way two fresh reads with
// 606C 0 and the same 6064, which is what the witness claims: idle, stationary, that native position.
const char* BenchRoute::checkWitness() const noexcept {
    if (!record_->firstPresent)
        return "snapshot";
    if (record_->first.position != record_->plan.startPosition || record_->check.position != record_->plan.startPosition)
        return "position";
    if (!checkIdle(record_->first) && !checkIdle(record_->check))
        return nullptr;
    return checkReleased();
}
// VELOCITY_TARGET's report of one read: the released mode 3 standstill a velocity run starts from, with
// 1001 and 603F zero and low bits 000 only, so nothing is switched on while the target changes. 2100
// running may stay latched after a moving quick stop (2100=0015, 6041=C050, reads 1514 and 1608), as
// checkVelocity and the velocity admission admit it with low bits 000.
const char* BenchRoute::checkTargetState(const RouteSnapshot& s) const noexcept {
    if ((s.blocks & FULL) != FULL)
        return "snapshot";
    if (s.errorRegister)
        return "error-register";
    if (s.errorCode)
        return "fault-code";
    if (s.monitor & L::MONITOR_ALARM)
        return "alarm";
    if (!(s.monitor & L::MONITOR_RELEASED))
        return "unreleased";
    const uint16_t low = uint16_t(s.statusword & L::STATUS_LOW_BITS);
    if ((s.monitor & L::MONITOR_RUNNING) && low)
        return "running";
    if (low)
        return "status";
    if (s.mode != 3)
        return "mode";
    if (s.velocity)
        return "velocity";
    return nullptr;
}
// Both fresh reads report that standstill at one 6064, and the latest word recorded at admission is still
// the latest, as for MODE_THREE: another writer since would make the reads stale.
const char* BenchRoute::checkVelocityTarget() const noexcept {
    if (const char* why = predecessor(STEP_TARGET_WRITE))
        return why;
    if (!record_->firstPresent)
        return "snapshot";
    const RouteSnapshot* const reads[] = {&record_->first, &record_->check};
    for (const RouteSnapshot* s : reads)
        if (const char* why = checkTargetState(*s))
            return why;
    if (record_->first.position != record_->check.position)
        return "position";
    return nullptr;
}
// ACKNOWLEDGE_STANDSTILL's check of both fresh full reads (backlog S19): 2100 released, 6041 bits 1 and 2
// clear (neither switched on nor enabled), 606C 0, and one 6064 on both. 2100 running may be set, as the
// latch a moving quick stop leaves (2100=0015, reads 1514 and 1608); bit 0 and low bit 001 are admitted
// too, since neither enables anything. Without acknowledgeFault, 1001, 603F and the alarm bit are printed,
// not judged: a fault stays the session's faultBlocked(). With it (2026-12-10, A3) both reads must also
// report 1001 0, 603F 0, the 2100 alarm bit clear and 6041 bits 3 and 7 clear, as the node 2 clear left
// them in run c1210/205 (1001=00 603F=0000 2100=0011 6041=8050). The route still clears no drive fault. The
// latest word recorded at admission must still be the latest, as for VELOCITY_TARGET: another writer since
// would make the reads stale.
const char* BenchRoute::checkStandstill() const noexcept {
    if (const char* why = predecessor(STEP_ACKNOWLEDGE))
        return why;
    if (!record_->firstPresent)
        return "snapshot";
    const RouteSnapshot* const reads[] = {&record_->first, &record_->check};
    for (const RouteSnapshot* s : reads) {
        if ((s->blocks & FULL) != FULL)
            return "snapshot";
        if (!(s->monitor & L::MONITOR_RELEASED))
            return "unreleased";
        if (s->statusword & CONTROLWORD_ENABLED_BITS)
            return "status";
        if (s->velocity)
            return "velocity";
        if (record_->plan.acknowledgeFault) {
            if (s->errorRegister || s->errorCode)
                return "error";
            if (s->monitor & L::MONITOR_ALARM)
                return "alarm";
            if (s->statusword & STATUSWORD_ALARM_BITS)
                return "fault";
        }
    }
    if (record_->first.position != record_->check.position)
        return "position";
    return nullptr;
}
// The read after the readback: still that standstill, at the check's 6064.
const char* BenchRoute::checkTargetAfter() const noexcept {
    if (const char* why = checkTargetState(record_->last))
        return why;
    return record_->last.position != record_->check.position ? "position" : nullptr;
}
// CONTROLWORD's admission, on its one fresh full read: 6041 bits 0..2 clear (bit 3, the fault bit, either
// way), 2100 running clear, 606C 0 and a mode of 0, 1, 3 or 6. 1001, 603F, the 2100 alarm and released bits are
// recorded and not judged: the experiment starts from whatever low bits 000 state the drive reports (8010 with
// 2100=0001 after trial 5323's clear). Word 0000 alone is also admitted from low bits 001 or 011 (ready to
// switch on, switched on; never 111): node 2 stayed at 8033 with 2100=0001 after the velocity enable refused
// at word 7 in open loop (trial 5976, backlog S21), with no alarm to clear and no stop admitted, and 0000 is
// the CiA402 disable-voltage command, which enables nothing. The latest word recorded at admission must still
// be the latest, as for RELEASED_QUICK: another writer since would make the read stale.
const char* BenchRoute::checkControlword() const noexcept {
    if (const char* why = predecessor(STEP_WORD_WRITE, WORD_LINE))
        return why;
    const RouteSnapshot& s = record_->last;
    if ((s.blocks & FULL) != FULL)
        return "snapshot";
    if (!controlwordReviewed(record_->plan.controlword))
        return "word"; // routePlanValid refused it already; judged again before anything is written.
    const uint16_t low = s.statusword & L::STATUS_LOW_BITS;
    if (low && !(record_->plan.controlword == 0x0000 && (low == 0x0001 || low == 0x0003)))
        return "status";
    if (s.monitor & L::MONITOR_RUNNING)
        return "running";
    if (s.velocity)
        return "velocity";
    if (s.mode != 0 && s.mode != 1 && s.mode != 3 && s.mode != 6)
        return "mode";
    return nullptr;
}
// CONTROLWORD's mark on a read after its word: 6041 bit 1 (switched on) or bit 2 (enabled), or 606C nonzero.
// The first such read ends the route there with OBSERVATION and nothing more sent, so that the host's alert
// reaches the attendant at once: the drive may then hold torque or turn, and the cutoff is the control.
// which: 1..cycles an observation cycle, cycles + 1 the final full read.
bool BenchRoute::markControlword(const RouteSnapshot& s, uint8_t which, uint64_t now) noexcept {
    const bool enabled = (s.statusword & CONTROLWORD_ENABLED_BITS) != 0;
    const bool moving = s.velocity != 0;
    if (!enabled && !moving)
        return false;
    record_->controlMarked = which;
    record_->controlEnabled = enabled;
    record_->controlMoving = moving;
    finish(RouteFailure::OBSERVATION, enabled ? "enabled" : "velocity", now);
    return true;
}
// The acknowledged latest word of a finished record of this object on that node, as the host named
// it: 1 POSITION's 001F, 2 that record's planned HALT 010F, 3 RELATIVE's 005F. Its operation and
// completion time identify that terminal, so a later word of any writer is never mistaken for it.
bool BenchRoute::rearmable(uint8_t index, const AxisSession& session, uint8_t predecessor) const noexcept {
    const uint16_t words[] = {0x001f, 0x010f, 0x005f};
    if (predecessor < 1 || predecessor > 3)
        return false;
    const bool halt = predecessor == 2;
    const uint32_t operation = halt ? haltOperation_[index] : triggerOperation_[index];
    const uint64_t at = halt ? haltUs_[index] : triggerUs_[index];
    const uint16_t word = words[predecessor - 1];
    const C::SdoCompletion* c = session.latestControl();
    return c && operation && c->outcome == C::SdoOutcome::SUCCESS && c->protocolAcknowledged &&
           !c->effectUncertain && c->transfer.index == 0x6040 && !c->transfer.subindex && c->transfer.size == 2 &&
           c->transfer.data[0] == uint8_t(word) && c->transfer.data[1] == uint8_t(word >> 8) &&
           c->transfer.operation == operation && c->completedUs == at;
}
void BenchRoute::startEnable(uint64_t now) noexcept {
    const RoutePlan& p = record_->plan;
    L::ReadTarget target;
    const SequenceId id = axis().sequence();
    const Sequence* live = firmware_.owner().sequence(id);
    if (!currentTarget(target) || !live) {
        finish(RouteFailure::INVALIDATED, "session", now);
        return;
    }
    // The reservation and operation are binding facts the session holds. Every observation and
    // reviewed value comes from the host's command; none is made up here.
    // Both starts are the regular measured enable (prompt 57; start 1 since fix round c): the library judges
    // the fresh report alone, the measured power-up report for start 1 and the released standstill for
    // start 2, and does not consult the line's trial, shaft or reviewed values, which the record keeps.
    L::EnableEvidence evidence;
    evidence.gate = p.attended ? L::EnableGate::MEASURED : L::EnableGate::CLOSED;
    evidence.trial = p.trial;
    evidence.reservation.target = target;
    evidence.reservation.model = L::SettingsModel::CL86_C;
    evidence.reservation.owner = firmware_.owner().identity();
    evidence.reservation.sequence = uint32_t(id.slot) + 1;
    evidence.reservation.generation = id.generation;
    evidence.reservation.acquiredUs = live->acquiredUs;
    evidence.operation = axis().nextOperation();
    evidence.expiresUs = now + 1000000;
    evidence.start = p.start == 1   ? L::EnableStart::POWER_UP
                     : p.start == 2 ? L::EnableStart::RELEASED
                                    : L::EnableStart::UNKNOWN;
    evidence.powerUpShaft = p.shaft == 1   ? L::ShaftObservation::FREE
                            : p.shaft == 2 ? L::ShaftObservation::HOLDING
                                           : L::ShaftObservation::NONE;
    evidence.reviewed = true;
    evidence.reviewedStatusword = p.reviewedStatus;
    evidence.reviewedPositionTarget = p.reviewedPositionTarget;
    evidence.reviewedVelocityTarget = p.reviewedVelocityTarget;
    L::ActionOptions options;
    options.service.responseTimeoutUs = timing().responseTimeoutUs;
    options.observationIntervalUs = uint64_t(p.intervalMs) * 1000;
    options.maximumAgeUs = 9 * M::serviceBudgetUs(timing().responseTimeoutUs);
    options.wordSevenRelease.enabled = (p.guardExperiments & 2u) != 0;
    options.commandIntervalUs = L::ENABLE_WORD_INTERVAL_US;
    const uint64_t deadline = now + uint64_t(p.deadlineMs) * 1000;
    if (deadline > cutoffUs_) {
        finish(RouteFailure::REFUSED, "deadline", now);
        return;
    }
    const M::Status status = axis().requestEnable(context_.read, identity_, evidence, options, deadline, now);
    if (!status) {
        record_->statusPresent = true;
        record_->statusCode = uint8_t(status.code);
        record_->statusDetail = status.detail;
        record_->statusMessage = status.msg ? status.msg : "";
        finish(RouteFailure::REFUSED, "enable", now);
        return;
    }
    record_->enableRequested = true;
    record_->actionRequestedUs = now;
    actionStarted_ = true;
}
void BenchRoute::startStop(uint8_t kind, uint32_t deadlineMs, uint32_t bestEffortMs, uint32_t intervalMs,
                           const L::ReadContext& state, uint64_t now) noexcept {
    StopPolicy policy;
    policy.options.service.responseTimeoutUs = record_->plan.travelCase ? travel_->responseUs : timing().responseTimeoutUs;
    policy.options.observationIntervalUs = uint64_t(intervalMs) * 1000;
    policy.options.maximumAgeUs = timing().stopAgeUs;
    policy.deadlineUs = now + uint64_t(deadlineMs) * 1000;
    policy.bestEffortDeadlineUs = bestEffortMs ? now + uint64_t(bestEffortMs) * 1000 : 0;
    if (record_->plan.travelCase) {
        if (policy.deadlineUs > cutoffUs_)
            policy.deadlineUs = cutoffUs_;
        if (policy.bestEffortDeadlineUs > cutoffUs_)
            policy.bestEffortDeadlineUs = cutoffUs_;
    }
    if (record_->plan.kind == RouteKind::POSITION_CHANGE) {
        if (policy.deadlineUs > record_->changeStopEndUs)
            policy.deadlineUs = record_->changeStopEndUs;
        const uint64_t bestEnd = record_->changeStopDueUs + uint64_t(bestEffortMs) * 1000;
        if (policy.bestEffortDeadlineUs > bestEnd)
            policy.bestEffortDeadlineUs = bestEnd;
    }
    // An attended STOP line may take the one experiment 000B of a drive a velocity HALT left halted (S18).
    policy.attendedExperiment = record_->plan.kind == RouteKind::STOP && record_->plan.attended;
    record_->stopRequestKind = kind;
    // A move keeps its own request time until the stop is under way; the stop is matched to its own.
    const bool duringMove = record_->moveRequested;
    stopAttempted_ = true;
    if (policy.deadlineUs > cutoffUs_ || policy.bestEffortDeadlineUs > cutoffUs_) {
        // During a move nothing was asked of the session: the move runs to its own terminal first.
        if (duringMove)
            endAfterSettling(RouteFailure::REFUSED, "deadline");
        else
            finish(RouteFailure::REFUSED, "deadline", now);
        return;
    }
    M::Status refusal;
    StopPath path = axis().requestStop(kind == 1 ? L::StopKind::HALT : L::StopKind::QUICK_STOP,
                                      state, policy, now, &refusal);
    if (path == StopPath::NONE && record_->plan.kind == RouteKind::POSITION_CHANGE && kind == 1) {
        // The explicit pre-reserved fallback is one 000B when a failed/read-uncertain change prevents HALT.
        // Its deadline is the same fixed upper bound; neither a new enable nor a replay is involved.
        record_->stopRequestKind = 2;
        path = axis().requestStop(L::StopKind::QUICK_STOP, state, policy, now, &refusal);
    }
    record_->stopPathRequested = uint8_t(path);
    if (path == StopPath::NONE) {
        record_->statusPresent = true;
        record_->statusCode = uint8_t(refusal.code);
        record_->statusDetail = refusal.detail;
        record_->statusMessage = refusal.msg ? refusal.msg : "";
        // Even a refused stop ends an active move; its in-flight request settles into the move.
        if (duringMove)
            endAfterSettling(RouteFailure::REFUSED, "stop");
        else
            finish(RouteFailure::REFUSED, "stop", now);
        return;
    }
    // An enable's own stop keeps the enable's request time: the stop and its fallback start after it, so
    // TRIAL_ENABLE, TRIAL_STOP and TRIAL_BEST_EFFORT all still read as this record's own.
    if (!record_->enableRequested)
        record_->actionRequestedUs = now;
    record_->stopRequested = true;
    actionStarted_ = true;
}
bool BenchRoute::prepareTravel(const L::ReadTarget& target, uint64_t now) noexcept {
    const RoutePlan& p = record_->plan;
    const TravelQualification* q = travel_;
    const RouteSnapshot& a = record_->first;
    const RouteSnapshot& b = record_->last;
    const uint64_t span = uint64_t(p.deadlineMs) * 1000 + stopSpanUs(p);
    if (!q || !q->record || !M::sameBinding(q->target.channel.binding, target.channel.binding) ||
        q->target.channel.clientToServerId != target.channel.clientToServerId ||
        q->target.channel.serverToClientId != target.channel.serverToClientId ||
        q->target.nodeGeneration != target.nodeGeneration || q->qualifiedUs > now ||
        q->expiresUs <= now || q->expiresUs - now <= span ||
        !q->subdivision || q->subdivision != axis().reservation().subdivision.value ||
        q->commandStepsPerTurn.source != M::ScaleSource::QUALIFIED || !q->commandStepsPerTurn.numerator ||
        !q->commandStepsPerTurn.denominator ||
        !q->responseUs || q->responseUs > timing().responseTimeoutUs)
        return false;
    L::IdentityCheck identity;
    if (!L::checkIdentity(identity, identity_, target, q->firmware, L::IdentityBasis::MEASURED, now) ||
        !identity.expectedMatch || identity.firmwareUnqualified || !record_->firstPresent ||
        a.blocks != b.blocks || a.errorRegister || a.errorCode || a.velocity || a.position != b.position ||
        a.monitor != b.monitor || a.mode != b.mode || a.statusword != b.statusword)
        return false;
    const int64_t endpoint = p.kind == RouteKind::MOVE ? p.target : p.travelMax;
    const int64_t delta = endpoint - b.position;
    const uint64_t distance = uint64_t(delta < 0 ? -delta : delta);
    const uint64_t quarterTurn = q->commandStepsPerTurn.numerator / (4ull * q->commandStepsPerTurn.denominator);
    if (distance > quarterTurn || (p.travelCase == 4 && b.position < p.travelMax) ||
        (p.travelCase == 5 && (b.position < p.travelMin || b.position >= p.travelMax)))
        return false;
    M::AxisConfig& coordinates = work_->travelAxis;
    coordinates.binding = target.channel.binding;
    coordinates.units.commandStepsPerMotorTurn = q->commandStepsPerTurn;
    coordinates.softLimitsKnown = true;
    coordinates.softMinimum = p.travelMin;
    coordinates.softMaximum = p.travelMax;
    M::AxisReference& witness = work_->travelWitness;
    witness.binding = coordinates.binding;
    witness.referenceGeneration = coordinates.referenceGeneration;
    witness.basis = M::RelativeBasis::ACTUAL;
    witness.nativeKnown = witness.idle = witness.stationary = true;
    witness.nativePosition = b.position;
    witness.source = M::ScaleSource::QUALIFIED;
    witness.observedUs = feedbackUs_;
    witness.nowUs = now;
    witness.maximumAgeUs = timing().moveAgeUs;
    record_->travelRecord = q->record;
    return true;
}
void BenchRoute::startMove(uint64_t now) noexcept {
    const RoutePlan& p = record_->plan;
    L::ReadTarget target;
    if (!currentTarget(target) || axis().moveActive()) {
        finish(RouteFailure::INVALIDATED, "session", now);
        return;
    }
    // The session's own coordinates: exact STEPS in the native frame and rpm as motor turns per
    // minute need no scale, so none is claimed. Unchanged while this node's move borrows it. This is
    // the only writer of these members and it sets the same fields each time, so every other field
    // keeps its default from construction; nothing is reset through a stack temporary. A relative move
    // admits only the basis the host's record measured; an absolute move admits none, as before.
    const bool relative = p.relativeBase != 0;
    const M::RelativeBasis basis = p.relativeBase == 2 ? M::RelativeBasis::COMMANDED : M::RelativeBasis::ACTUAL;
    if (p.travelCase && !prepareTravel(target, now))
        return finish(RouteFailure::PREREQUISITE, "travel-qualification", now);
    M::AxisConfig& axisConfig = p.travelCase ? work_->travelAxis : moveAxes_[slot()];
    axisConfig.binding = axis().binding();
    axisConfig.nativeRateBasis = M::NativeRateBasis::MOTOR_TURNS;
    axisConfig.nativeVelocityTime = M::TimeUnit::MINUTE;
    axisConfig.supportedRelativeBases = relative ? uint8_t(1u << unsigned(basis)) : uint8_t(0);
    // Every evidence value is the host's, from its reviewed measurement record; none is made up here.
    L::MoveEvidence& evidence = moveEvidence_;
    evidence.gate = L::MoveGate::MEASURED;
    evidence.record = p.record;
    evidence.model = L::SettingsModel::CL86_C;
    evidence.firmware = p.firmware;
    evidence.acceptance.source = static_cast<L::MoveSignalSource>(p.acceptSource);
    evidence.acceptance.mask = p.acceptMask;
    evidence.acceptance.value = p.acceptValue;
    evidence.completion.source = static_cast<L::MoveSignalSource>(p.completeSource);
    evidence.completion.mask = p.completeMask;
    evidence.completion.value = p.completeValue;
    evidence.rule = static_cast<L::CompletionRule>(p.rule);
    evidence.relativeBase = !relative            ? L::RelativeBase::UNMEASURED
                            : p.relativeBase == 1 ? L::RelativeBase::ACTUAL
                                                  : L::RelativeBase::COMMANDED;
    M::MoveRequest& request = moveRequest_;
    request.position.value = M::Rational(p.target);
    request.position.relative = relative;
    request.position.basis = basis;
    request.position.configurationGeneration = axisConfig.binding.configurationGeneration;
    request.speed.value = M::Rational(int64_t(p.rpm));
    request.speed.unit = M::VelocityUnit(M::PositionUnit::TURNS, M::TimeUnit::MINUTE);
    request.speed.configurationGeneration = axisConfig.binding.configurationGeneration;
    L::MoveProfile& profile = moveProfile_;
    profile.rampUpTimeMs = p.rampUpMs;
    profile.rampDownTimeMs = p.rampDownMs;
    L::MoveOptions& options = moveOptions_;
    options.service.responseTimeoutUs = p.travelCase ? travel_->responseUs : timing().responseTimeoutUs;
    options.observationIntervalUs = uint64_t(p.intervalMs) * 1000;
    options.maximumAgeUs = timing().moveAgeUs;
    L::DriveInputFacts inputFacts;
    L::MotionLimitOptions limits;
    fixtureLimitOptions(target, context_.read, now, options.maximumAgeUs, inputFacts, limits);
    options.limits = &limits;
    // The planned stop is asked for before the move's deadline. Refused for the cutoff it would leave the
    // move running on, so refuse here, before any move write, unless its whole span fits behind that.
    const uint64_t deadline = now + uint64_t(p.deadlineMs) * 1000;
    if (deadline + stopSpanUs(p) > cutoffUs_) {
        finish(RouteFailure::REFUSED, "deadline", now);
        return;
    }
    M::Status status;
    if (relative) {
        // The witness of the request's basis. Idle and stationary rest on this route's check: two fresh
        // full reads after the latest acknowledged 000F, each with running, alarm and released clear,
        // mode 1, low bits 111, 606C 0 and the reviewed 6064. It is observed at the second read's
        // earliest FEEDBACK bound and expires with the move's own age cap, so it can only look older
        // than it is. ACTUAL is that 6064, read back; COMMANDED is the host's reviewed commanded
        // position, which no read here can show, so it is the host's stated assumption.
        M::AxisReference& witness = moveReferences_[slot()];
        witness.binding = axisConfig.binding;
        witness.referenceGeneration = axisConfig.referenceGeneration;
        witness.idle = witness.stationary = witness.nativeKnown = true;
        witness.nativePosition = p.relativeBase == 1 ? record_->check.position : p.base;
        witness.basis = basis;
        witness.source = p.relativeBase == 1 ? M::ScaleSource::READBACK : M::ScaleSource::ASSUMED;
        witness.observedUs = feedbackUs_;
        witness.nowUs = now;
        witness.maximumAgeUs = options.maximumAgeUs;
        record_->witnessBasis = p.relativeBase;
        record_->witnessPosition = int32_t(witness.nativePosition);
        status = axis().requestMoveRelative(context_.read, identity_, evidence, request, profile, nullptr, axisConfig,
                                            witness, options, deadline, now);
    } else {
        status = axis().requestMove(context_.read, identity_, evidence, request, profile, nullptr, axisConfig,
                                    p.travelCase ? &work_->travelWitness : nullptr, options, deadline, now);
    }
    if (!status) {
        record_->statusPresent = true;
        record_->statusCode = uint8_t(status.code);
        record_->statusDetail = status.detail;
        record_->statusMessage = status.msg ? status.msg : "";
        if (p.travelCase == 2 && status.code == M::Err::ILLEGAL_VALUE && status.detail == int32_t(M::MoveError::PARAMETER_ERROR_BASE) +
            int32_t(L::PositionParameterError::AXIS_ERROR_BASE) + int32_t(M::AxisError::LIMIT))
            return finish(RouteFailure::NONE, "travel-refused", now);
        finish(RouteFailure::REFUSED, "move", now);
        return;
    }
    if (p.travelCase == 2) {
        axis().cancelMove(now); // No owner service turn has occurred since preparation.
        return finish(RouteFailure::ACTION, "travel-accepted", now);
    }
    if (p.travelCase)
        cutoffUs_ = deadline + stopSpanUs(p);
    commandedKnown_[slot()] = false; // The move's 607A may reach the drive unacknowledged.
    observerNextUs_ = now;           // The observer's first cycle at once.
    record_->moveRequested = true;
    record_->actionRequestedUs = record_->moveRequestedUs = now;
    actionStarted_ = true;
}
// VELOCITY through the session, which then admits every write, cycle and its own stop itself. The
// evidence is the host's line, never defaulted; this route adds only what it can state: the attended
// experiment scope, which claims no start or stop qualification, the line's rpm as the whole forward
// range (and with the reverse probe as the whole reverse range), and neither a reverse qualification nor
// a mode change.
void BenchRoute::startVelocity(uint64_t now) noexcept {
    const RoutePlan& p = record_->plan;
    L::ReadTarget target;
    if (!currentTarget(target) || axis().velocityActive()) {
        finish(RouteFailure::INVALIDATED, "session", now);
        return;
    }
    // Exact integer rpm needs no scale: 60FF is motor turns per minute (A-01), so none is claimed.
    if (p.travelCase && !prepareTravel(target, now))
        return finish(RouteFailure::PREREQUISITE, "travel-qualification", now);
    M::AxisConfig& axisConfig = p.travelCase ? work_->travelAxis : moveAxes_[slot()];
    axisConfig.binding = axis().binding();
    axisConfig.nativeRateBasis = M::NativeRateBasis::MOTOR_TURNS;
    axisConfig.nativeVelocityTime = M::TimeUnit::MINUTE;
    RouteWork& w = *work_;
    L::VelocityEvidence& evidence = w.velocityEvidence;
    evidence.gate = velocityGate(p);
    evidence.record = p.record;
    evidence.model = L::SettingsModel::CL86_C;
    evidence.firmware.deviceType = p.firmware.deviceType;
    evidence.firmware.hardwareVersion = p.firmware.hardwareVersion;
    evidence.firmware.softwareVersion = p.firmware.softwareVersion;
    evidence.firmware.vendorId = p.firmware.vendorId;
    evidence.firmware.productCode = p.firmware.productCode;
    evidence.firmware.revision = p.firmware.revision;
    evidence.firmware.modelCode = p.firmware.modelCode;
    evidence.firmware.firmwareCode = p.firmware.firmwareCode;
    evidence.layout = static_cast<L::StatusLayout>(p.layout);
    // Nothing on this fixture measured either; this run is the experiment that measures them.
    evidence.startQualified = false;
    evidence.stopQualified = false;
    evidence.stopKind = p.stopKind == 2 ? L::StopKind::QUICK_STOP : L::StopKind::HALT;
    evidence.modeChangeQualified = false;
    evidence.modeChangeFromRaw = 0;
    evidence.reverseQualified = false;
    // Prompt 59's range probe, from the line only: the library then admits up to 6000 rpm with ramps of at
    // least 200 ms and still claims nothing. Without it the experiment's 60 rpm cap applies.
    evidence.rangeProbe = p.rangeProbe;
    evidence.allowPulseLimitExperiment = (p.guardExperiments & 1u) != 0;
    // Prompt 59 item 4's reverse probe, from the line only (protocol 12): the rate is then -rpm, which the
    // library writes as 60FF's two's complement I32, with the line's rpm as the reverse range; the library
    // ends the run on a 606C of the other sign from the enable report on. It claims nothing (Q03 open).
    evidence.reverseProbe = p.reverse;
    evidence.maximumForwardRpm = p.kind == RouteKind::VELOCITY_CHANGE && p.newPositiveRpm > p.rpm
                                     ? p.newPositiveRpm : p.rpm;
    evidence.maximumReverseRpm = p.reverse ? p.rpm : 0;
    M::FiniteVelocityRequest& request = w.velocityRequest;
    request.velocity.value = M::Rational(p.reverse ? -int64_t(p.rpm) : int64_t(p.rpm));
    request.velocity.unit = M::VelocityUnit(M::PositionUnit::TURNS, M::TimeUnit::MINUTE);
    request.velocity.configurationGeneration = axisConfig.binding.configurationGeneration;
    request.durationUs = uint64_t(p.durationMs) * 1000;
    L::VelocityProfile& profile = w.velocityProfile;
    profile.rampUpTimeMs = p.rampUpMs;
    profile.rampDownTimeMs = p.rampDownMs;
    L::VelocityOptions& options = w.velocityOptions;
    options.service.responseTimeoutUs = p.travelCase ? travel_->responseUs : timing().responseTimeoutUs;
    options.travelGuard = p.travelCase ? &w.travelWitness : nullptr;
    options.pollIntervalUs = uint64_t(p.intervalMs) * 1000;
    // The run's own stop at or after due reads at the line's stop interval; 0 keeps pollIntervalUs (S19).
    options.stopPollIntervalUs = uint64_t(p.stopIntervalMs) * 1000;
    // The scheduled change adds one immediate observation cycle; reserve it before preparation.
    options.maxPolls = velocityPolls(p) + (p.kind == RouteKind::VELOCITY_CHANGE ? 1u : 0u);
    // The admission read is nine fields at the route budgets, and each cycle seven; the library's stop
    // reserve is its own minimum, eight services, and every enable word waits its 10 ms.
    options.maximumAgeUs = timing().velocityAgeUs;
    options.requiredStopBudgetUs = 8 * (M::serviceBudgetUs(options.service.responseTimeoutUs));
    options.wordSevenRelease.enabled = (p.guardExperiments & 2u) != 0;
    options.commandIntervalUs = L::ENABLE_WORD_INTERVAL_US;
    options.stopKind = evidence.stopKind;
    // The attended experiment's chosen enable report window (S17), the application's bounded wait.
    options.enableWindowUs = uint64_t(ROUTE_VELOCITY_WINDOW_MS) * 1000;
    options.enableSpacingUs = uint64_t(ROUTE_VELOCITY_SPACING_MS) * 1000;
    L::DriveInputFacts inputFacts;
    L::MotionLimitOptions limits;
    fixtureLimitOptions(target, context_.read, now, options.maximumAgeUs, inputFacts, limits);
    options.limits = &limits;
    const uint64_t deadline = now + uint64_t(p.deadlineMs) * 1000;
    if (deadline > cutoffUs_) {
        finish(RouteFailure::REFUSED, "deadline", now);
        return;
    }
    const M::Status status =
        axis().requestVelocity(context_.read, identity_, evidence, request, profile, axisConfig, options, deadline, now);
    if (!status) {
        record_->statusPresent = true;
        record_->statusCode = uint8_t(status.code);
        record_->statusDetail = status.detail;
        record_->statusMessage = status.msg ? status.msg : "";
        if (p.travelCase == 4 && status.code == M::Err::INVALID_CONFIG && status.detail == int32_t(M::VelocityError::HOST_TRAVEL_LIMIT))
            return finish(RouteFailure::NONE, "travel-refused", now);
        finish(RouteFailure::REFUSED, "velocity", now);
        return;
    }
    if (p.travelCase == 4) {
        axis().cancelVelocity(now);
        return finish(RouteFailure::ACTION, "travel-accepted", now);
    }
    if (p.travelCase)
        cutoffUs_ = deadline;
    // The stop the run asks for at its due time is the session's stop context of this kind.
    record_->stopRequestKind = p.stopKind;
    record_->velocityRequested = true;
    record_->actionRequestedUs = record_->velocityRequestedUs = now;
    actionStarted_ = true;
}
// HOME: requestHome with everything it consumes, read fresh by this route, and a CLOSED HomeEvidence.
// No record establishes a homing method, its switch wiring, direction, offset or mode 6 enable on this
// fixture (docs/homing.md), so nothing here may open the gate: the library refuses before any write.
void BenchRoute::startHome(uint64_t now) noexcept {
    const RoutePlan& p = record_->plan;
    RouteWork& w = *work_;
    L::ReadTarget target;
    if (!currentTarget(target) || axis().homeActive()) {
        finish(RouteFailure::INVALIDATED, "session", now);
        return;
    }
    // The raw input mapping and 2200 for the record, through the library's own getters.
    publishGroup(0, &w.prior, now);
    L::DriverObservation& driver = w.limits;
    if (L::getDriver(context_, target, now, settingsAgeUs(), driver) && driver.group == L::DriverGroup::DRIVER) {
        record_->homeDriverPresent = true;
        record_->homeDirection = driver.directionRaw;
        record_->homeSubdivision = driver.subdivisionRaw;
    }
    record_->homeIdentity = true; // readDone published it, or the route had ended there.
    L::HomeEvidence& evidence = w.homeEvidence;
    evidence = L::HomeEvidence(); // CLOSED, every qualification false: the fixture has no homing record.
    L::HomeRequest& request = w.homeRequest;
    request.method = static_cast<L::HomingMethod>(p.method);
    request.searchSpeed.value = M::Rational(int64_t(p.searchRpm));
    request.searchSpeed.unit = M::VelocityUnit(M::PositionUnit::TURNS, M::TimeUnit::MINUTE);
    request.searchSpeed.configurationGeneration = axis().binding().configurationGeneration;
    request.creepSpeed = request.searchSpeed;
    request.creepSpeed.value = M::Rational(int64_t(p.creepRpm));
    request.rampTimeMs = p.homeRampMs;
    request.offsetNative = p.offset;
    L::HomeOptions& options = w.homeOptions;
    options.service.responseTimeoutUs = timing().responseTimeoutUs;
    options.pollIntervalUs = ROUTE_OPERATION_US / 10;
    options.maxPolls = 2;
    options.maximumAgeUs = settingsAgeUs();
    // The session's coordinates, borrowed only by an admitted home, which the closed gate never gives.
    M::AxisConfig& axisConfig = moveAxes_[slot()];
    axisConfig.binding = axis().binding();
    axisConfig.nativeRateBasis = M::NativeRateBasis::MOTOR_TURNS;
    axisConfig.nativeVelocityTime = M::TimeUnit::MINUTE;
    M::AxisReference& reference = moveReferences_[slot()];
    reference.nativeKnown = reference.idle = reference.stationary = false;
    uint64_t deadline = now + ROUTE_OPERATION_US < cutoffUs_ ? now + ROUTE_OPERATION_US : cutoffUs_;
    if (record_->plan.kind == RouteKind::POSITION_CHANGE && record_->changeStopDueUs < deadline)
        deadline = record_->changeStopDueUs;
    const M::Status status = axis().requestHome(w.observer, identity_, w.prior, context_, evidence, request,
                                                axisConfig, reference, options, deadline, now);
    if (status) {
        // Unreachable while the gate is closed. Withdrawn at once, before any service can admit a write.
        record_->homeAdmitted = true;
        axis().cancelHome(now);
        finish(RouteFailure::INVALIDATED, "home-admitted", now);
        return;
    }
    record_->statusPresent = true;
    record_->statusCode = uint8_t(status.code);
    record_->statusDetail = status.detail;
    record_->statusMessage = status.msg ? status.msg : "";
    finish(RouteFailure::REFUSED, "home", now);
}
// The retained S2 fixture has no external DI wiring on either identified CL86-C. This is a local check
// of the acquired image. Checking input witnesses cannot open the separately closed homing gate.
void BenchRoute::checkLimitsSnapshot(uint64_t now) noexcept {
    L::ReadTarget target;
    if (!currentTarget(target))
        return finish(RouteFailure::INVALIDATED, "route", now);
    const uint64_t age = 38 * M::serviceBudgetUs(timing().responseTimeoutUs);
    L::DriveInputFacts facts;
    const L::ReadContext& state = work_->observer;
    if (!L::getDriveInputFacts(work_->prior, state, target, FIXTURE_WIRING, now, age, facts) || !facts.digitalInputsKnown)
        return finish(RouteFailure::CORRELATION, "input-facts", now);
    L::SoftLimitObservation soft;
    if (!L::getDriver(context_, target, now, age, work_->limits) ||
        !L::getSoftLimitObservation(work_->limits, soft) || !rememberLimits(record_->plan.node, facts.assignment, soft))
        return finish(RouteFailure::CORRELATION, "soft-limits", now);
    L::MotionLimitOptions options;
    options.inputs = &facts;
    options.softLimits = &context_;
    L::MotionInputAdmission admission;
    record_->softLimitState = uint8_t(L::getSoftLimitState(context_, state, target, now, age));
    record_->limitCheckCode = uint8_t(L::checkMotionLimits(options, state, target, now, age, 0, false, admission).code);
    const L::HomingMethod methods[] = {L::HomingMethod::NEGATIVE_LIMIT, L::HomingMethod::POSITIVE_LIMIT,
        L::HomingMethod::POSITIVE_ORIGIN, L::HomingMethod::NEGATIVE_ORIGIN};
    const uint8_t masks[] = {facts.assignment.negativeLimits, facts.assignment.positiveLimits,
        facts.assignment.originInputs, facts.assignment.originInputs};
    for (unsigned i = 0; i < 4; ++i) {
        const M::Status result = L::checkHomeInputs(methods[i], facts);
        record_->homeCheckCode[i] = uint8_t(result.code);
        record_->homeCheckDetail[i] = result.detail;
        record_->homeSwitchMask[i] = masks[i];
    }
    record_->limitsChecked = true;
    nextStep(now);
}
M::Status BenchRoute::prepareInputTrial(const L::ReadTarget& target, uint32_t operation,
                                       uint64_t now, uint64_t deadline, const L::ReadOptions& options) noexcept {
    RouteWork& w = *work_;
    const RoutePlan& p = record_->plan;
    if (p.inputEdit == 2) {
        // O2 uses a full typed candidate on the isolated, open-terminal fixture.
        // The ordinary DI3..6 helper deliberately cannot make this change.
        const bool restoring = steps_[stepIndex_].arg != 0;
        const uint16_t bit = uint16_t(1u << p.input);
        const uint16_t* baseline = p.inputBaseline;
        if (baseline[1] || !baseline[p.input + 2] || baseline[p.input + 2] > 3 ||
            w.io.ioEntries != baseline[0] || w.io.inputPolarityRaw != (restoring ? bit : 0) ||
            std::memcmp(w.io.inputFunctionRaw, baseline + 2, sizeof w.io.inputFunctionRaw))
            return M::Status(M::Err::INVALID_CONFIG, 0, "O2 requires the exact configured baseline");
        L::IoSettings candidate;
        candidate.invertedInputs = restoring ? 0 : bit;
        for (unsigned i = 0; i < 7; ++i) {
            if (w.io.inputFunctions[i] == L::InputFunction::UNKNOWN)
                return M::Status(M::Err::INVALID_CONFIG, 0, "O2 cannot replace an unknown assignment");
            candidate.functions[i] = w.io.inputFunctions[i];
        }
        return L::prepareIoSettings(w.transaction, w.live, target, w.prior, context_.read, candidate,
                                    operation, now, deadline, options, settingsAgeUs());
    }
    L::InputEdit edit;
    if (steps_[stepIndex_].arg) {
        bool changed = false;
        const M::Status status = L::nextInputRestore(w.inputs, edit, changed);
        if (!status || !changed)
            return status ? M::Status(M::Err::INVALID_CONFIG, 0, "input restore has no matching edit") : status;
    } else {
        const uint16_t* baseline = p.inputBaseline;
        if (w.io.ioEntries != baseline[0] || w.io.inputPolarityRaw != baseline[1] ||
            std::memcmp(w.io.inputFunctionRaw, baseline + 2, sizeof w.io.inputFunctionRaw))
            return M::Status(M::Err::INVALID_CONFIG, 0, "fresh DI image differs from the retained baseline");
        const M::Status status = L::captureInputSettings(w.prior, target, now, settingsAgeUs(), w.inputs);
        if (!status)
            return status;
        edit.input = p.input;
        edit.kind = static_cast<L::InputEditKind>(p.inputEdit);
        edit.value = p.inputValue;
        const uint16_t existing = p.inputEdit ? uint16_t((baseline[1] >> p.input) & 1u) : baseline[p.input + 2];
        if (existing == edit.value)
            return M::Status(M::Err::INVALID_CONFIG, 0, "input experiment must change one field");
    }
    return L::prepareInputEdit(w.inputs, w.transaction, w.live, target, w.prior, context_.read,
                               edit, operation, now, deadline, options, settingsAgeUs());
}
// SETTINGS_2202 and IO_DI3: the one candidate through the library, on the session's reservation, from
// the prior group and the clean STATUS and MONITORS read the two earlier steps left.
void BenchRoute::startSettings(uint64_t now) noexcept {
    RouteWork& w = *work_;
    const RoutePlan& p = record_->plan;
    L::ReadTarget target;
    const SequenceId id = axis().sequence();
    const Sequence* held = firmware_.owner().sequence(id);
    if (!currentTarget(target) || !held) {
        finish(RouteFailure::INVALIDATED, "session", now);
        return;
    }
    // The session's reservation, as startEnable builds it: acquired at its open, before the prior reads.
    // Assigned field by field, in place, so the transaction's frozen copy is the same token throughout.
    L::AxisReservation& live = w.live;
    live.target = target;
    live.model = L::SettingsModel::CL86_C;
    live.owner = firmware_.owner().identity();
    live.sequence = uint32_t(id.slot) + 1;
    live.generation = id.generation;
    live.acquiredUs = held->acquiredUs;
    w.binding = target.channel.binding;
    if (p.kind == RouteKind::INPUT_TRIAL) {
        settingsSettled_ = ownerFollowed_ = record_->settingsPrepared = false;
        record_->configurationFollowed = false;
    }
    record_->configurationBefore = record_->configurationAfter = uint32_t(w.binding.configurationGeneration);
    publishGroup(0, &w.prior, now);
    if (!record_->groupPresent[0]) {
        finish(RouteFailure::PREREQUISITE, "prior", now);
        return;
    }
    // LOOP: this route's own rule, stricter than prepareControlSettings, which leaves 2100 bit 4 undecided. Both
    // specimens hold torque at power-up with bit 4 clear, and a selector change on an energized motor may snap
    // the rotor (docs/tuning.md), so the write goes only to a drive whose clean read reports released.
    if (p.kind == RouteKind::LOOP && !(record_->last.monitor & L::MONITOR_RELEASED))
        return finish(RouteFailure::PREREQUISITE, "released", now);
    L::InputEdit di3;
    if (p.kind == RouteKind::IO_DI3) {
        // One thing changes; every other field is the prior readback's. A stored undocumented function
        // code cannot be named by a candidate, so the library would replace it: refused instead.
        const L::IoObservation& prior = w.io;
        for (unsigned i = 0; i < 7; ++i)
            if (prior.inputFunctions[i] == L::InputFunction::UNKNOWN)
                return finish(RouteFailure::PREREQUISITE, "undocumented", now);
        const bool user0 = prior.inputFunctions[DI3] == L::InputFunction::USER0;
        const bool undefined = prior.inputFunctions[DI3] == L::InputFunction::UNDEFINED;
        const bool inverted = (prior.inputPolarityRaw >> DI3) & 1u;
        // Each case changes its field from the one state it names, never from another.
        if ((p.code == 1 && !undefined) || (p.code == 2 && !user0) || (p.code == 3 && inverted) ||
            (p.code == 4 && !inverted))
            return finish(RouteFailure::PREREQUISITE, "di3", now);
        di3.input = DI3;
        if (p.code <= 2) {
            di3.kind = L::InputEditKind::FUNCTION;
            di3.value = uint16_t(p.code == 1 ? L::InputFunction::USER0 : L::InputFunction::UNDEFINED);
        } else {
            di3.kind = L::InputEditKind::POLARITY;
            di3.value = p.code == 3 ? 1 : 0;
        }
    }
    uint64_t deadline = now + ROUTE_OPERATION_US < cutoffUs_ ? now + ROUTE_OPERATION_US : cutoffUs_;
    if (record_->plan.kind == RouteKind::POSITION_CHANGE && record_->changeStopDueUs < deadline)
        deadline = record_->changeStopDueUs;
    const uint32_t operation = deadline > now ? axis().beginOperation(deadline, now) : 0;
    if (!operation) {
        finish(RouteFailure::INVALIDATED, "session", now);
        return;
    }
    L::ReadOptions options;
    options.responseTimeoutUs = timing().responseTimeoutUs;
    M::Status status;
    if (p.kind == RouteKind::SETTINGS_2202) {
        L::SoftLimitSettings limits;
        limits.enable = static_cast<L::SoftLimitEnable>(p.code);
        options.countWidths = L::CountWidths::MEASURED_U16; // The readback's 607D:00, as the prior read it.
        status = L::prepareSoftLimitSettings(w.transaction, live, target, w.prior, context_.read, limits, operation, now,
                                             deadline, options, settingsAgeUs());
    } else if (p.kind == RouteKind::SUBDIVISION) {
        // The library's own rule decides: released, clean, and the value in 400..51200. No save follows.
        L::SubdivisionSettings subdivision;
        subdivision.subdivisionRaw = p.subdivision;
        status = L::prepareSubdivisionSettings(w.transaction, live, target, w.prior, context_.read, subdivision,
                                               operation, now, deadline, options, settingsAgeUs());
    } else if (p.kind == RouteKind::LOOP) {
        // The library's own rules decide the rest: a clean state with no running, alarm or undocumented 2100
        // bit, a documented selector, and closed loop only while 2501 reads nonzero. No save follows.
        L::ControlSettings control;
        control.loopMode = static_cast<L::LoopMode>(p.loopMode);
        status = L::prepareControlSettings(w.transaction, live, target, w.prior, context_.read, control, operation,
                                           now, deadline, options, settingsAgeUs());
    } else if (p.kind == RouteKind::INPUT_TRIAL) {
        status = prepareInputTrial(target, operation, now, deadline, options);
    } else {
        status = L::captureInputSettings(w.prior, target, now, settingsAgeUs(), w.inputs);
        if (status)
            status = L::prepareInputEdit(w.inputs, w.transaction, live, target, w.prior, context_.read, di3,
                                         operation, now, deadline, options, settingsAgeUs());
    }
    if (!status) {
        record_->statusPresent = true;
        record_->statusCode = uint8_t(status.code);
        record_->statusDetail = status.detail;
        record_->statusMessage = status.msg ? status.msg : "";
        finish(RouteFailure::REFUSED, "settings", now);
        return;
    }
    record_->settingsPrepared = true;
    const L::DriverSettingsContext& tx = w.transaction;
    // An unchanged candidate succeeds at once from the fresh prior, with nothing to write.
    record_->settingsNoop = tx.state == L::SettingsState::SUCCEEDED && !tx.changed;
    stepActive_ = true;
}
// One turn of the transaction: move the owner's reservation to the new epoch before the readback, offer
// the next write or readback upload, and end the step once the transaction is terminal.
void BenchRoute::serviceSettings(uint64_t now) noexcept {
    if (pending_ || record_->terminal)
        return;
    if (!stepActive_) {
        startSettings(now);
        return;
    }
    RouteWork& w = *work_;
    L::DriverSettingsContext& tx = w.transaction;
    if (tx.state != L::SettingsState::WRITING && tx.state != L::SettingsState::READING_BACK) {
        const bool followed = settleSettings(now);
        if (tx.state != L::SettingsState::SUCCEEDED)
            finish(RouteFailure::SERVICE, tx.uncertain ? "uncertain" : "settings", now);
        else if (!followed)
            finish(RouteFailure::INVALIDATED, "configuration", now);
        else if (record_->settingsNoop)
            finish(RouteFailure::NONE, "unchanged", now); // Nothing was sent, and nothing follows.
        else {
            if (record_->plan.kind == RouteKind::INPUT_TRIAL && !steps_[stepIndex_].arg)
                nextCycleUs_ = now + INPUT_POLL_US;
            nextStep(now);
        }
        return;
    }
    // The readback is at the new epoch, after the write's result was released: the owner's reservation
    // moves there first, as the library requires before it yields a readback upload.
    if (tx.state == L::SettingsState::READING_BACK && !ownerFollowed_) {
        if (!firmware_.owner().advanceConfiguration(axis().sequence(), w.binding, now)) {
            L::advanceDriver(tx, M::ReadOutcome::INVALIDATED, now);
            settleSettings(now);
            finish(RouteFailure::INVALIDATED, "configuration", now);
            return;
        }
        ownerFollowed_ = true;
    }
    L::PreparedRead next;
    if (!L::nextDriver(tx, w.live, w.binding, now, next)) {
        const bool late = now >= tx.deadlineUs;
        L::advanceDriver(tx, late ? M::ReadOutcome::DEADLINE : M::ReadOutcome::INVALIDATED, now);
        finish(late ? RouteFailure::DEADLINE : RouteFailure::ADMISSION, "next", now);
        return;
    }
    if (next.ready)
        admit(next.transfer, now);
}
// Record the transaction's result once, publish a matched readback while the reservation it was made
// under is still the session's, and move the owner and the session to the epoch a possible write
// reached. False when they cannot follow: later reads on this node would be at a withdrawn epoch.
bool BenchRoute::settleSettings(uint64_t now) noexcept {
    if (settingsSettled_)
        return !record_->settingsEffects || record_->configurationFollowed;
    settingsSettled_ = true;
    RouteWork& w = *work_;
    const L::DriverSettingsContext& tx = w.transaction;
    record_->settingsState = uint8_t(tx.state);
    record_->settingsOutcome = uint8_t(tx.outcome);
    record_->settingsChanged = tx.changed;
    record_->settingsConfirmed = tx.confirmed;
    record_->settingsEffects = tx.effectsPossible;
    record_->settingsUncertain = tx.uncertain;
    record_->configurationAfter = uint32_t(w.binding.configurationGeneration);
    if (tx.state == L::SettingsState::SUCCEEDED)
        publishGroup(1, nullptr, now);
    if (record_->plan.kind == RouteKind::INPUT_TRIAL) {
        L::ReadTarget current;
        const RoutePlan& plan = record_->plan;
        const bool isolated = plan.inputEdit == 2;
        const uint16_t expected = steps_[stepIndex_].arg ? 0 : uint16_t(1u << plan.input);
        const bool matched = currentTarget(current) && (isolated
            ? record_->groupPresent[1] && tx.changed && tx.confirmed == tx.changed &&
              w.io.inputPolarityRaw == expected && w.io.ioEntries == plan.inputBaseline[0] &&
              !std::memcmp(w.io.inputFunctionRaw, plan.inputBaseline + 2, sizeof w.io.inputFunctionRaw)
            : bool(L::advanceInputSettings(w.inputs, tx, w.live, current, now, settingsAgeUs())));
        if (matched && tx.state == L::SettingsState::SUCCEEDED) {
            if (!steps_[stepIndex_].arg) {
                record_->inputEdited = true;
            } else {
                L::InputEdit next;
                bool changed = true;
                if (!isolated && (!L::nextInputRestore(w.inputs, next, changed) || changed))
                    return false;
                record_->inputRestored = true;
            }
        } else if (tx.state == L::SettingsState::SUCCEEDED) {
            return false;
        } else if (!tx.effectsPossible && !record_->inputEdited) {
            record_->inputNeedsReview = false;
            inputRecoveryNode_ = 0;
        }
    }
    if (record_->configurationAfter == record_->configurationBefore)
        return true;
    record_->configurationFollowed = followConfiguration(now);
    return record_->configurationFollowed;
}
// The owner's reservation, then the session: AxisSession offers no epoch change of its own for a
// settings write, so it is closed, which keeps its object-life records (written motion, fences, blocked
// clears), and opened again on the current binding. A latest controlword does not survive an epoch
// change in any case. Nothing is sent.
bool BenchRoute::followConfiguration(uint64_t now) noexcept {
    AxisSession& session = axis();
    if (!ownerFollowed_) {
        if (!firmware_.owner().advanceConfiguration(session.sequence(), work_->binding, now))
            return false;
        ownerFollowed_ = true;
    }
    L::ReadTarget target;
    if (session.busy() || !session.close() || !currentTarget(target) ||
        !M::sameBinding(target.channel.binding, work_->binding))
        return false;
    return firmware_.app().openAxis(session, target, L::SettingsModel::CL86_C, now) != nullptr;
}
// Raw group values for the record: the prior read (`read`), or the transaction's matched readback.
// SUBDIVISION: also the DRIVER read after the transaction (which 2); its readback values are the raw
// uploads settle() kept, so the matched readback only confirms that the library published it. LOOP: the
// same with CONTROL.
void BenchRoute::publishGroup(unsigned which, const L::DriverContext* read, uint64_t now) noexcept {
    RouteWork& w = *work_;
    L::ReadTarget target;
    if (!currentTarget(target))
        return;
    RouteRecord& r = *record_;
    if (r.plan.kind == RouteKind::SUBDIVISION) {
        const M::Status ok = read ? L::getDriver(*read, target, now, settingsAgeUs(), w.limits)
                                  : L::getDriver(w.transaction, w.live, target, now, settingsAgeUs(), w.limits);
        if (!ok || w.limits.group != L::DriverGroup::DRIVER)
            return;
        if (which != 1) {
            r.driverDirection[which] = w.limits.directionRaw;
            r.driverSubdivision[which] = w.limits.subdivisionRaw;
            r.driverPresent[which] = true;
        }
        if (which < 2)
            r.groupPresent[which] = true;
        return;
    }
    if (r.plan.kind == RouteKind::LOOP) {
        // The same three entries for CONTROL (2500, 2501).
        const M::Status ok = read ? L::getControl(*read, target, now, settingsAgeUs(), w.control)
                                  : L::getControl(w.transaction, w.live, target, now, settingsAgeUs(), w.control);
        if (!ok)
            return;
        if (which != 1) {
            r.controlLoop[which] = w.control.loopModeRaw;
            r.controlEncoder[which] = w.control.encoderResolutionRaw;
            r.controlPresent[which] = true;
        }
        if (which < 2)
            r.groupPresent[which] = true;
        return;
    }
    if (r.plan.kind == RouteKind::SETTINGS_2202) {
        const M::Status ok = read ? L::getDriver(*read, target, now, settingsAgeUs(), w.limits)
                                  : L::getDriver(w.transaction, w.live, target, now, settingsAgeUs(), w.limits);
        if (!ok || w.limits.group != L::DriverGroup::SOFT_LIMITS)
            return;
        r.limitSelector[which] = w.limits.softLimitSelectorRaw;
        r.limitEntries[which] = w.limits.softLimitEntries;
        r.limitMinimum[which] = w.limits.minimumNative;
        r.limitMaximum[which] = w.limits.maximumNative;
    } else {
        const M::Status ok = read ? L::getIo(*read, target, now, settingsAgeUs(), w.io)
                                  : L::getIo(w.transaction, w.live, target, now, settingsAgeUs(), w.io);
        if (!ok || w.io.group != L::DriverGroup::IO_INPUT_CONFIGURATION)
            return;
        r.ioEntries[which] = w.io.ioEntries;
        r.ioPolarity[which] = w.io.inputPolarityRaw;
        for (unsigned i = 0; i < 7; ++i)
            r.ioFunctions[which][i] = w.io.inputFunctionRaw[i];
    }
    r.groupPresent[which] = true;
}
// While the session runs the move: note its phases, and ask for the planned stop once the stated number
// of cycles completed with no completion observed. The stop's state is the move's last complete cycle.
void BenchRoute::serviceMove(uint64_t now) noexcept {
    const L::MoveContext& m = axis().moveAction();
    if (!axis().moveActive())
        return;
    record_->movePhases = uint8_t(record_->movePhases | 1u << unsigned(m.phase));
    const RoutePlan& p = record_->plan;
    if (p.stopKind && !stopAttempted_ && endFailure_ == RouteFailure::NONE && m.observations >= p.stopAfter &&
        m.completion == M::ActionCompletion::NOT_OBSERVED &&
        (m.phase == L::MovePhase::WAITING || m.phase == L::MovePhase::OBSERVING))
        startStop(p.stopKind, p.stopDeadlineMs, p.bestEffortMs, p.stopIntervalMs, axis().moveObservation(), now);
}
// COUNTER_ZERO and CLEAR_ALARM through the session, which then admits every write and read itself.
void BenchRoute::startClear(uint64_t now) noexcept {
    const RoutePlan& p = record_->plan;
    L::ActionOptions options;
    options.service.responseTimeoutUs = timing().responseTimeoutUs;
    options.observationIntervalUs = uint64_t(p.intervalMs) * 1000;
    // The library's own floor: five fields of a clear's cycle, seven of a counter's.
    options.maximumAgeUs = (p.kind == RouteKind::COUNTER_ZERO ? 7 : 5) * M::serviceBudgetUs(timing().responseTimeoutUs);
    const uint64_t deadline = now + uint64_t(p.deadlineMs) * 1000;
    if (deadline > cutoffUs_) {
        finish(RouteFailure::REFUSED, "deadline", now);
        return;
    }
    M::Status status;
    if (p.kind == RouteKind::CLEAR_ALARM) {
        status = axis().requestClearAlarm(context_.read, options, deadline, now,
                                          L::AlarmClearMethod(p.clearMethod - 1u));
    } else {
        // The axis and witness the counter's 1 withdraws, borrowed until the clear is terminal: this
        // node's move configuration, at the session's binding, and a witness that knows no position.
        M::AxisConfig& axisConfig = moveAxes_[slot()];
        axisConfig.binding = axis().binding();
        axisConfig.nativeRateBasis = M::NativeRateBasis::MOTOR_TURNS;
        axisConfig.nativeVelocityTime = M::TimeUnit::MINUTE;
        M::AxisReference& reference = moveReferences_[slot()];
        reference.nativeKnown = reference.idle = reference.stationary = false;
        status = axis().requestCounterZero(context_.read, 0, axisConfig, reference, options, deadline, now);
    }
    if (!status) {
        record_->statusPresent = true;
        record_->statusCode = uint8_t(status.code);
        record_->statusDetail = status.detail;
        record_->statusMessage = status.msg ? status.msg : "";
        finish(RouteFailure::REFUSED, "clear", now);
        return;
    }
    record_->clearRequested = true;
    record_->actionRequestedUs = now;
    actionStarted_ = true;
}
// MODE_ONE and MODE_THREE through the session's typed mode select (prompt 57): one 6060 and the library's own
// cycles, every interval, until 6061 reports the mode, at most the stated number of cycles within
// modeSelectSpanMs. The route's check judged its reads; prepareModeSelect judges the later one again and
// refuses a drive that reports itself enabled, other than its measured power-up report to mode 1.
// RELEASE through the session (prompt 57): prepareRelease's table chooses the word from the fresh report, or
// nothing for an already released one, and refuses every other report before TX. The line's experiment admits
// 0x0000 or 0x0006 only where the library allows it. Then its own cycles, at most the stated number.
void BenchRoute::startRelease(uint64_t now) noexcept {
    const RoutePlan& p = record_->plan;
    const C::NodeSnapshot* node = services_.node(slot());
    C::ServiceEligibility eligibility;
    if (!node || !C::serviceEligibility(*node, now, eligibility) || !eligibility.ordinarySdo)
        return finish(RouteFailure::REFUSED, "eligibility", now);
    L::ActionOptions options;
    options.service.responseTimeoutUs = timing().responseTimeoutUs;
    options.observationIntervalUs = uint64_t(p.intervalMs) * 1000;
    options.maximumAgeUs = 7 * M::serviceBudgetUs(timing().responseTimeoutUs); // The library's floor.
    const uint64_t deadline = now + uint64_t(modeSelectSpanMs(p, timing().responseTimeoutUs)) * 1000;
    if (deadline > cutoffUs_)
        return finish(RouteFailure::REFUSED, "deadline", now);
    L::ReleaseExperiment experiment;
    experiment.enabled = p.releaseExperiment != 0;
    experiment.word = p.releaseWord;
    const M::Status status =
        axis().requestRelease(context_.read, identity_, record_->releaseLoopPresent ? &releaseLoop_ : nullptr,
                              experiment, options, deadline, now);
    if (!status) {
        record_->statusPresent = true;
        record_->statusCode = uint8_t(status.code);
        record_->statusDetail = status.detail;
        record_->statusMessage = status.msg ? status.msg : "";
        return finish(RouteFailure::REFUSED, "release", now);
    }
    record_->releaseRequested = true;
    record_->actionRequestedUs = now;
    actionStarted_ = true;
}
void BenchRoute::startModeSelect(uint64_t now) noexcept {
    const RoutePlan& p = record_->plan;
    // The latest controlword recorded at admission must still be the latest, as for RELEASED_QUICK.
    if (const char* why = predecessor(STEP_MODE_SELECT)) {
        finish(RouteFailure::PREREQUISITE, why, now);
        return;
    }
    // The session's write and reads are ordinary SDO work, which needs a current NMT state or service
    // qualification; on this fixture the route's own bounded replies give the latter.
    const C::NodeSnapshot* node = services_.node(slot());
    C::ServiceEligibility eligibility;
    if (!node || !C::serviceEligibility(*node, now, eligibility) || !eligibility.ordinarySdo) {
        finish(RouteFailure::REFUSED, "eligibility", now);
        return;
    }
    L::ActionOptions options;
    options.service.responseTimeoutUs = timing().responseTimeoutUs;
    options.observationIntervalUs = uint64_t(p.intervalMs) * 1000;
    // The library's floor: seven fields a cycle.
    options.maximumAgeUs = 7 * M::serviceBudgetUs(timing().responseTimeoutUs);
    const uint64_t deadline = now + uint64_t(modeSelectSpanMs(p, timing().responseTimeoutUs)) * 1000;
    if (deadline > cutoffUs_) {
        finish(RouteFailure::REFUSED, "deadline", now);
        return;
    }
    const M::Status status = axis().requestModeSelect(context_.read, identity_,
                                                      p.kind == RouteKind::MODE_THREE ? 3 : 1, options, deadline, now);
    if (!status) {
        record_->statusPresent = true;
        record_->statusCode = uint8_t(status.code);
        record_->statusDetail = status.detail;
        record_->statusMessage = status.msg ? status.msg : "";
        finish(RouteFailure::REFUSED, "mode", now);
        return;
    }
    record_->modeRequested = true;
    record_->actionRequestedUs = now;
    actionStarted_ = true;
}
// The observer node's state reads: its own read context, its own session and grants, never node A's.
bool BenchRoute::startObserverRead(uint8_t mask, uint64_t now) noexcept {
    const uint8_t other = slotFor(record_->plan.observer);
    const C::SdoChannel* channel = services_.channel(other);
    const C::NodeSnapshot* node = services_.node(other);
    if (!work_ || !channel || !node || node->exhausted)
        return false;
    L::ReadTarget target;
    target.channel = *channel;
    target.nodeGeneration = node->route.generation;
    uint64_t deadline = now + ROUTE_OPERATION_US < cutoffUs_ ? now + ROUTE_OPERATION_US : cutoffUs_;
    if (record_->plan.kind == RouteKind::POSITION_CHANGE && record_->changeStopDueUs < deadline)
        deadline = record_->changeStopDueUs;
    const uint32_t operation = deadline > now ? observerAxis().beginOperation(deadline, now) : 0;
    if (!operation)
        return false;
    L::ReadOptions options;
    options.responseTimeoutUs = timing(other).responseTimeoutUs;
    if (!L::prepareState(work_->observer, target, operation, now, deadline, options, mask))
        return false;
    observerActive_ = true;
    return true;
}
// Settle the observer's request, or offer its next field, as admit() and settle() do for node A. A
// failure before the move ends the route; once the move runs it ends only the observing.
void BenchRoute::serviceObserverRead(uint64_t now) noexcept {
    const bool checking = steps_[stepIndex_].kind == STEP_OBSERVER_CHECK;
    const auto fail = [this, checking, now](RouteFailure failure, const char* why) {
        observerActive_ = false;
        record_->observerWhy = why;
        if (checking)
            finish(failure, "observer", now);
        else
            record_->observerStopped = true;
    };
    L::ReadContext& read = work_->observer;
    AxisSession& watcher = observerAxis();
    const uint8_t other = slotFor(record_->plan.observer);
    if (observerPending_) {
        C::SdoCompletion done;
        if (!watcher.settle(done))
            return;
        observerPending_ = false;
        if (record_->terminal || record_->observerStopped)
            return; // Evidence only: the terminal is in the record's RESULT lines.
        const C::SdoTransfer& t = done.transfer;
        const C::SdoTransfer& e = observerExpected_;
        if (t.operation != e.operation || t.request != e.request || t.step != e.step || t.index != e.index ||
            t.subindex != e.subindex || t.direction != e.direction)
            return fail(RouteFailure::CORRELATION, "terminal");
        if (!L::advanceRead(read, done, now))
            return fail(RouteFailure::CORRELATION, "advance");
        if (read.state == M::ReadState::SUCCEEDED) {
            observerActive_ = false;
            observerReadDone(now);
        } else if (read.state != M::ReadState::ACTIVE) {
            fail(RouteFailure::SERVICE, "read");
        }
        return;
    }
    if (!observerActive_ || record_->terminal)
        return;
    L::PreparedRead next;
    if (!L::nextRead(read, now, next))
        return fail(now >= read.deadlineUs ? RouteFailure::DEADLINE : RouteFailure::ADMISSION, "next");
    if (!next.ready) {
        if (read.state == M::ReadState::SUCCEEDED) {
            observerActive_ = false;
            observerReadDone(now);
        } else {
            fail(RouteFailure::SERVICE, "read");
        }
        return;
    }
    const C::SdoTransfer& transfer = next.transfer;
    if (!firmware_.owner().localTxRetired(other))
        return;
    // The route's hold-back: no exchange whose budget does not fit before its deadline.
    const uint64_t budget = M::serviceBudgetUs(transfer.responseTimeoutUs);
    if (transfer.deadlineUs <= now || transfer.deadlineUs - now < budget)
        return fail(RouteFailure::DEADLINE, transfer.deadlineUs >= cutoffUs_ ? "cutoff" : "operation");
    if (transfer.readEffect == C::SdoReadEffect::UNQUALIFIED &&
        !(observerGrantOperation_ == transfer.operation && observerGrantStep_ == transfer.step)) {
        const C::NodeSnapshot* node = services_.node(other);
        const uint32_t grant = nextGrant(other);
        if (!grant || !node || !services_.authorizeUploadExperiment(other, transfer, node->route.generation, grant, now))
            return fail(RouteFailure::AUTHORIZATION, "grant");
        grant_ = grant;
        observerGrantOperation_ = transfer.operation;
        observerGrantStep_ = transfer.step;
    }
    const BusAdmission admission = watcher.admitPrepared(transfer, now);
    if (admission == BusAdmission::RESULTS_FULL)
        return;
    if (admission != BusAdmission::ACCEPTED)
        return fail(RouteFailure::ADMISSION, "owner");
    observerExpected_ = transfer;
    observerPending_ = true;
}
void BenchRoute::observerReadDone(uint64_t now) noexcept {
    const uint8_t other = slotFor(record_->plan.observer);
    const C::SdoChannel* channel = services_.channel(other);
    const C::NodeSnapshot* node = services_.node(other);
    RouteSnapshot s;
    const L::StateBlock blocks[] = {L::StateBlock::ERRORS, L::StateBlock::MONITORS, L::StateBlock::STATUS,
                                    L::StateBlock::FEEDBACK};
    bool ok = channel && node;
    L::ReadTarget target;
    if (ok) {
        target.channel = *channel;
        target.nodeGeneration = node->route.generation;
    }
    for (L::StateBlock block : blocks) {
        const uint8_t bit = uint8_t(1u << unsigned(block));
        if (!ok || !(work_->observer.blockMask & bit))
            continue;
        ok = L::getStateBlock(work_->observer, block, target, now, ROUTE_OPERATION_US, block_).isOk();
        if (!ok)
            break;
        s.blocks = uint8_t(s.blocks | bit);
        if (block == L::StateBlock::ERRORS) {
            s.errorRegister = block_.errorRegister;
            s.errorCode = block_.errorCode;
        } else if (block == L::StateBlock::MONITORS) {
            s.monitor = block_.monitor;
        } else if (block == L::StateBlock::STATUS) {
            s.statusword = block_.statusword;
            s.mode = block_.modeRaw;
        } else {
            s.position = block_.actualPosition;
            s.velocity = block_.actualVelocity;
        }
    }
    RouteRecord& r = *record_;
    if (steps_[stepIndex_].kind == STEP_OBSERVER_CHECK) {
        // Stationary as reported, released or not as found: no alarm, running clear, 606C 0.
        r.observerChecked = true;
        r.observerCheck = s;
        const char* why = !ok || (s.blocks & FULL) != FULL ? "snapshot"
                          : s.monitor & L::MONITOR_ALARM     ? "alarm"
                          : s.monitor & L::MONITOR_RUNNING   ? "running"
                          : s.velocity                       ? "velocity"
                                                             : nullptr;
        r.observerPassed = why == nullptr;
        r.observerWhy = why ? why : "none";
        r.observerMinimum = r.observerMaximum = s.position;
        if (why)
            finish(RouteFailure::PREREQUISITE, "observer", now);
        else
            nextStep(now);
        return;
    }
    if (!ok) {
        r.observerStopped = true;
        r.observerWhy = "snapshot";
        return;
    }
    // Recorded, never judged: what the other node reported while this one moved.
    ++r.observerCycles;
    r.observerLast = s;
    r.observerMonitors = uint16_t(r.observerMonitors | s.monitor);
    if (s.position < r.observerMinimum)
        r.observerMinimum = s.position;
    if (s.position > r.observerMaximum)
        r.observerMaximum = s.position;
    const int32_t speed = s.velocity < 0 ? -s.velocity : s.velocity;
    if (speed > r.observerVelocity)
        r.observerVelocity = speed;
    if (s.velocity || (s.monitor & L::MONITOR_RUNNING) || s.position != r.observerCheck.position)
        r.observerMoved = true;
    const uint64_t next = observerCycleUs_ + uint64_t(r.plan.intervalMs) * 1000;
    observerNextUs_ = next > now ? next : now;
}
// While node A's move or its planned stop runs, one image cycle of the observer at the move's interval.
void BenchRoute::serviceObserver(uint64_t now) noexcept {
    if (observerPending_ || observerActive_) {
        serviceObserverRead(now);
        return;
    }
    if (record_->observerStopped || !(axis().moveActive() || axis().stopActive()) || now < observerNextUs_)
        return;
    observerCycleUs_ = now;
    if (!startObserverRead(IMAGE, now)) {
        record_->observerStopped = true;
        record_->observerWhy = "session";
        return;
    }
    serviceObserverRead(now);
}
// The session advances its own action in ProbeApp::service; this only waits for it to end.
void BenchRoute::serviceAction(uint64_t now) noexcept {
    if (record_->plan.guardExperiments == 6 && record_->enableRequested && axis().enableActive() &&
        axis().enableAction().enable.steps[1].present)
        axis().cancelEnable(withdrawalTime(now), M::ActionOutcome::CANCELLED);
    const WordSevenGuard& guard = axis().wordSevenGuard();
    if ((record_->enableRequested || record_->velocityRequested) &&
        (guard.state == WordSevenGuardState::READING || guard.state == WordSevenGuardState::RELEASE))
        return;
    if (record_->releaseRequested) {
        const L::ActionContext& c = axis().clearAction();
        // As the mode select: at most the stated cycles, then a local withdrawal (no motor command); the word
        // is never written again.
        if (axis().clearActive() && c.phase == L::ActionPhase::WAITING && c.observations >= record_->plan.cycles)
            axis().cancelClear(withdrawalTime(now), M::ActionOutcome::CANCELLED);
        if (axis().clearActive())
            return;
        record_->cycles = uint16_t(c.observations > UINT16_MAX ? UINT16_MAX : c.observations);
        if (endFailure_ != RouteFailure::NONE)
            return finish(endFailure_, endWhy_, now);
        // Settled only by the row's released report, never by the acknowledgement.
        const bool ok = c.startedUs >= record_->actionRequestedUs && c.state == M::ActionState::SUCCEEDED;
        return finish(ok ? RouteFailure::NONE : RouteFailure::ACTION, ok ? "none" : "release", now);
    }
    if (record_->modeRequested) {
        const L::ActionContext& c = axis().clearAction();
        // At most the stated cycles: a select that waits for a further cycle after them is withdrawn locally
        // before that cycle is read. That is no motor command, and the 6060 is never written again.
        if (axis().clearActive() && c.phase == L::ActionPhase::WAITING && c.observations >= record_->plan.cycles)
            axis().cancelClear(withdrawalTime(now), M::ActionOutcome::CANCELLED);
        if (axis().clearActive())
            return;
        record_->cycles = uint16_t(c.observations > UINT16_MAX ? UINT16_MAX : c.observations);
        if (endFailure_ != RouteFailure::NONE) {
            finish(endFailure_, endWhy_, now);
            return;
        }
        // Settled only by the drive's own 6061 report, never by the acknowledgement.
        const bool ok = c.startedUs >= record_->actionRequestedUs && c.state == M::ActionState::SUCCEEDED;
        finish(ok ? RouteFailure::NONE : RouteFailure::ACTION, ok ? "none" : "mode", now);
        return;
    }
    if (record_->clearRequested) {
        if (axis().clearActive())
            return;
        if (endFailure_ != RouteFailure::NONE) {
            finish(endFailure_, endWhy_, now);
            return;
        }
        const L::ActionContext& c = axis().clearAction();
        const bool ok = c.startedUs >= record_->actionRequestedUs && c.state == M::ActionState::SUCCEEDED;
        finish(ok ? RouteFailure::NONE : RouteFailure::ACTION, ok ? "none" : "clear", now);
        return;
    }
    if (record_->velocityRequested) {
        const L::VelocityContext& running = axis().velocityAction();
        if (record_->plan.kind == RouteKind::VELOCITY_CHANGE && !record_->velocityChangeAttempted &&
            running.state == M::ActionState::ACTIVE && running.phase == L::VelocityPhase::WAITING &&
            running.observation == L::VelocityObservation::RUNNING && running.runningObserved &&
            running.runningPolls > 0 && running.latest.present &&
            running.latest.latestUs >= running.startedUs + uint64_t(record_->plan.changeAfterMs) * 1000 &&
            running.latest.earliestUs <= now && running.latest.latestUs <= now &&
            (!running.options.maximumAgeUs || now - running.latest.earliestUs <= running.options.maximumAgeUs) && now < running.stopDueUs) {
            // WAITING also follows the final-enable observation. With a long poll interval that sample
            // can be stale when the requested change time arrives: wait for a new complete RUNNING
            // cycle at/after that time before consuming the one permitted change attempt.
            record_->velocityChangeAttempted = true;
            M::VelocityRequest request;
            request.value = M::Rational(int64_t(record_->plan.newPositiveRpm));
            request.unit = M::VelocityUnit(M::PositionUnit::TURNS, M::TimeUnit::MINUTE);
            request.configurationGeneration = running.axis.binding.configurationGeneration;
            L::VelocityChangeEvidence evidence;
            evidence.gate = L::VelocityGate::ATTENDED_EXPERIMENT;
            evidence.record = record_->plan.record;
            evidence.model = running.evidence.model;
            evidence.firmware = running.evidence.firmware;
            evidence.maximumForwardRpm = running.evidence.maximumForwardRpm;
            const M::Status status = axis().requestVelocityChange(request, evidence, now);
            record_->velocityChangeAccepted = status.isOk();
            if (!status) {
                record_->statusPresent = true;
                record_->statusCode = uint8_t(status.code);
                record_->statusDetail = status.detail;
                record_->statusMessage = status.msg ? status.msg : "";
                endAfterSettling(RouteFailure::REFUSED, "velocity-change");
            }
        }
        if (record_->plan.kind == RouteKind::VELOCITY_NMT && !record_->velocityNmtOffered &&
            running.state == M::ActionState::ACTIVE && running.phase == L::VelocityPhase::WAITING &&
            running.observation == L::VelocityObservation::RUNNING && running.runningPolls) {
            record_->velocityNmtOffered = true;
            if (!firmware_.owner().localTxRetired(slot()) ||
                !prepareNmtVelocity(record_->velocityNmt, axis(), services_, record_->plan.trial, now)) {
                record_->velocityNmt.phase = NmtVelocityPhase::DONE;
                record_->velocityNmt.failure = NmtVelocityFailure::WINDOW;
                endAfterSettling(RouteFailure::PREREQUISITE, "nmt-window");
            }
        }
        // The run, then the stop it asked for, settle in the session; a stop still in flight ends first.
        if (axis().velocityActive() || axis().stopActive())
            return;
        const L::VelocityContext& v = axis().velocityAction();
        record_->cycles = uint16_t(v.observations > UINT16_MAX ? UINT16_MAX : v.observations);
        if (record_->plan.kind == RouteKind::VELOCITY_NMT &&
            (!record_->velocityNmtOffered || record_->velocityNmt.phase != NmtVelocityPhase::DONE ||
             !record_->velocityNmt.after.present))
            endAfterSettling(RouteFailure::OBSERVATION, "nmt-observation");
        if (record_->plan.kind == RouteKind::VELOCITY_CHANGE && !record_->velocityChangeAttempted)
            endAfterSettling(RouteFailure::REFUSED, "change-window");
        // Backlog S16 (trial 1009 left node 1 turning until the attendant opened the cutoff): a run whose
        // own stop could not be composed, such as after word 15's reply was lost, ends with the session's
        // needs-stop signal up and no stop of the run sent. The route acts on that signal once, before the
        // record ends: a QUICK_STOP whatever the plan's kind, with the best-effort 000B allowed up to the
        // same deadline, because a HALT has no best-effort path when the predecessor is unknown, and a 000B
        // released both specimens on every measured occasion (trials 124, 208, 213, 413, 713, 833, 1005 and
        // 1109, all in mode 1; none was measured in mode 3). The deadline is the plan's stop span after the
        // duration, cut to the time left before the cutoff so that startStop never refuses it for that.
        // A run withdrawn for the drive's own fault report keeps the EMCY policy: no stop follows it.
        if (!stopAttempted_ && guard.enableOperation != v.operation &&
            v.startedUs >= record_->velocityRequestedUs && axis().velocityNeedsStop() &&
            v.stopExecution == M::ActionExecution::NOT_TRANSMITTED &&
            v.interruption != M::VelocityInterruption::DRIVE_FAULT) {
            const uint32_t span = record_->plan.deadlineMs - record_->plan.durationMs;
            const uint64_t end = v.deadlineUs < cutoffUs_ ? v.deadlineUs : cutoffUs_;
            const uint64_t left = end > now ? (end - now) / 1000 : 0;
            const uint32_t ms = left < span ? uint32_t(left) : span;
            if (!ms) {
                // Nothing left to stop in: the record says so, and TRIAL_STOP shows that nothing left.
                stopAttempted_ = true;
                finish(RouteFailure::DEADLINE, "cutoff", now);
                return;
            }
            startStop(2, ms, ms, velocityStopMs(record_->plan), axis().velocityObservation(), now);
            return;
        }
        if (endFailure_ != RouteFailure::NONE) {
            finish(endFailure_, endWhy_, now);
            return;
        }
        // SUCCEEDED needs the run's own checked stop observation; a controller report only.
        const bool ok = record_->plan.travelCase == 5 ?
            v.startedUs >= record_->velocityRequestedUs && v.outcome == M::ActionOutcome::HOST_TRAVEL_LIMIT &&
            v.latest.present && v.latest.position > record_->plan.travelMax &&
            v.stopOutcome == M::ActionOutcome::OBSERVED && !v.needsStop && !axis().velocityNeedsStop() :
            v.startedUs >= record_->velocityRequestedUs && v.state == M::ActionState::SUCCEEDED;
        finish(ok ? RouteFailure::NONE : RouteFailure::ACTION, ok ? "none" : "velocity", now);
        return;
    }
    if (record_->moveRequested) {
        serviceMove(now);
        if (record_->plan.observer)
            serviceObserver(now);
        // The observer's cycle in progress completes, and its request settles, before the record ends.
        if (axis().moveActive() || axis().stopActive() || observerPending_ || observerActive_)
            return;
        const L::MoveContext& m = axis().moveAction();
        record_->cycles = uint16_t(m.observations > UINT16_MAX ? UINT16_MAX : m.observations);
    } else if (record_->stopRequested ? axis().stopActive() : axis().enableActive()) {
        return;
    }
    if (endFailure_ != RouteFailure::NONE) {
        finish(endFailure_, endWhy_, now);
        return;
    }
    const uint64_t at = record_->actionRequestedUs;
    if (record_->enableRequested) {
        const L::ActionContext& c = axis().enableAction();
        const bool own = c.startedUs >= at;
        const bool ok = own && c.state == M::ActionState::SUCCEEDED;
        // Start 2: an enable that failed by itself once its word 15 may have reached the drive leaves a
        // drive that may be enabled and moving to the 607A target it retains (an interrupted move's, too),
        // for instance after a 6064 or 606C change in word 15's cycle. The route asks once for a QUICK_STOP,
        // at once; the session takes the sequenced 000B after the acknowledged 000F or the DEC-2 000B, or
        // refuses on a fresh idle report outside the stop's states.
        // An abort or EMCY ended the route above and sends no stop, as everywhere. Its deadline is cut to
        // the time left before the cutoff, as the velocity's own stop is.
        if (!ok && own && !stopAttempted_ && enableStopPlanned(record_->plan) && (c.commandEvidenceMask & 4u) &&
            c.commandHistory[2].effectPossible) {
            const uint64_t left = cutoffUs_ > now ? (cutoffUs_ - now) / 1000 : 0;
            const uint32_t ms = left < ENABLE_STOP_MS ? uint32_t(left) : ENABLE_STOP_MS;
            if (!ms) {
                stopAttempted_ = true;
                finish(RouteFailure::DEADLINE, "cutoff", now);
                return;
            }
            // After an acknowledged 000F the enable's last cycle followed it, so the session judges the
            // drive by it. Without that acknowledgement every report is older than word 15: the session is
            // given none, so it takes the DEC-2 000B instead of trusting a report of the drive before it.
            const bool acknowledged = c.commandHistory[2].outcome == C::SdoOutcome::SUCCESS;
            if (!acknowledged)
                L::resetRead(context_.read);
            startStop(2, ms, ms, ENABLE_STOP_INTERVAL_MS, acknowledged ? c.read : context_.read, now);
            return;
        }
        finish(ok ? RouteFailure::NONE : RouteFailure::ACTION, ok ? "none" : "enable", now);
        return;
    }
    if (!record_->stopRequested) {
        // The move's own terminal, its rearm included. A completion is a controller report only.
        const L::MoveContext& m = axis().moveAction();
        if (record_->plan.travelCase && !stopAttempted_ && m.state == M::ActionState::SUCCEEDED) {
            // The rearm 000F superseded the move's last observation. The stop needs a later state.
            actionStarted_ = false;
            nextStep(now);
            return;
        }
        if (record_->plan.travelCase && !stopAttempted_ && m.effectsPossible) {
            const RoutePlan& p = record_->plan;
            startStop(p.stopKind, p.stopDeadlineMs, p.bestEffortMs, p.stopIntervalMs,
                      axis().moveObservation(), now);
            return;
        }
        const bool ok = m.startedUs >= record_->moveRequestedUs && m.state == M::ActionState::SUCCEEDED;
        finish(ok ? RouteFailure::NONE : RouteFailure::ACTION, ok ? "none" : "move", now);
        return;
    }
    const L::ActionContext& c =
        axis().stopAction(record_->stopRequestKind == 1 ? L::StopKind::HALT : L::StopKind::QUICK_STOP);
    const L::BestEffortStop& b = axis().bestEffort();
    const bool own = c.state != M::ActionState::EMPTY && c.startedUs >= at;
    const bool fallback = b.state != M::ActionState::EMPTY && b.startedUs >= at;
    const L::MoveContext& move = axis().moveAction();
    const bool arrived = !record_->plan.travelCase ||
        (move.state == M::ActionState::SUCCEEDED && move.completion == M::ActionCompletion::OBSERVED &&
         record_->last.position == record_->plan.target && !record_->last.velocity);
    const bool ok = own && c.state == M::ActionState::SUCCEEDED && !fallback && arrived;
    finish(ok ? RouteFailure::NONE : RouteFailure::ACTION, ok ? "none" : fallback ? "best-effort" : "stop",
           now);
}
void BenchRoute::serviceObserve(uint64_t now) noexcept {
    if (readActive_) {
        serviceRead(now);
        return;
    }
    if (record_->plan.kind == RouteKind::POSITION_CHANGE && record_->cycles >= record_->plan.cycles)
        return;
    if (now < nextCycleUs_)
        return;
    // The probe's fresh set includes 1001 and 603F; DEC-1 keeps them single reads, so only the first
    // cycle after the 6060 write reads them.
    const bool first = record_->plan.kind == RouteKind::MODE_PROBE && record_->cycles == 0;
    cycleStartUs_ = now;
    if (!startRead(READ_STATE, first ? FULL : IMAGE, now))
        return;
    serviceRead(now);
}
void BenchRoute::observeDone(uint64_t now) noexcept {
    ++record_->cycles;
    const RouteSnapshot& s = record_->last;
    const RoutePlan& p = record_->plan;
    if (p.kind == RouteKind::CONTROLWORD) {
        // Every cycle is kept and marked; an alarm or a changed 6064 is a fact to record, not an end, because the
        // word's effect on them is part of the question.
        const unsigned at = record_->cycles - 1u;
        if (at < ROUTE_CONTROLWORD_CYCLES) {
            record_->controlCycles[at] = s;
            record_->controlCycleUs[at] = now;
        }
        if (markControlword(s, uint8_t(record_->cycles), now) || endFailure_ != RouteFailure::NONE)
            return;
        if (record_->cycles >= p.cycles) {
            nextStep(now); // The final full read.
            return;
        }
        const uint64_t next = cycleStartUs_ + uint64_t(p.intervalMs) * 1000;
        nextCycleUs_ = next > now ? next : now;
        return;
    }
    const char* why = nullptr;
    // MODE_ONE and MODE_THREE have no route cycles: the typed mode select judges its own (prompt 57).
    if (s.monitor & L::MONITOR_ALARM)
        why = "alarm";
    else if (p.kind == RouteKind::MODE_PROBE)
        why = checkModeProbeCycle(s);
    if (why) {
        finish(RouteFailure::OBSERVATION, why, now);
        return;
    }
    // An abort, EMCY or lost evidence already ends the route: service() finishes it after this read,
    // and no planned stop or further cycle is asked for here.
    if (endFailure_ != RouteFailure::NONE)
        return;
    if (p.kind == RouteKind::POSITION_CHANGE) {
        if ((steps_[stepIndex_].arg == OBSERVE_BEFORE_CHANGE && record_->cycles == p.changeAfterCycle) ||
            steps_[stepIndex_].arg == OBSERVE_AFTER_FALL)
            nextStep(now);
        const uint64_t next = cycleStartUs_ + uint64_t(p.intervalMs) * 1000;
        nextCycleUs_ = next > now ? next : now;
        return;
    }
    if (writesPosition(p.kind) && p.stopKind && record_->cycles == p.stopAfter) {
        startStop(p.stopKind, p.stopDeadlineMs, p.bestEffortMs, p.stopIntervalMs, context_.read, now);
        return;
    }
    // WORD67 counts its cycles across both words: those after 0006 first, then those after 0007.
    const bool wordSix = steps_[stepIndex_].arg == OBSERVE_WORD_SIX;
    const unsigned planned = wordSix ? p.wordCycles : p.kind == RouteKind::WORD67 ? p.wordCycles + p.cycles : p.cycles;
    if (record_->cycles >= planned) {
        if (wordSix) {
            // 0007 follows only a last 0006 cycle in mode 1 with low bits 001; otherwise nothing more.
            const char* stop = s.mode != 1                                   ? "mode"
                               : (s.statusword & L::STATUS_LOW_BITS) != 0x0001 ? "status"
                                                                              : nullptr;
            if (stop)
                finish(RouteFailure::OBSERVATION, stop, now);
            else
                nextStep(now);
            return;
        }
        finish(RouteFailure::NONE, "none", now);
        return;
    }
    const uint64_t next = cycleStartUs_ + uint64_t(p.intervalMs) * 1000;
    nextCycleUs_ = next > now ? next : now;
}

// ------------------------------------------------------------------------------------- records
// TRIAL_MOVE_SAMPLE lines: admission, latest, acceptance, absence and completed.
constexpr unsigned MOVE_SAMPLES = 5;
// TRIAL_VELOCITY_SAMPLE lines: admission, latest, the first and last cycle that still showed word 7's
// report inside the enable report window, and the cycle that reported the enable.
constexpr unsigned VELOCITY_SAMPLES = 5;
unsigned BenchRoute::summaryCount() const noexcept {
    if (exportTail_ <= ROUTE_TAIL) return frozenSummaries_;
    const RouteRecord& r = *record_;
    // TRIAL_PAIR_CHECK: a paired arming's first node's checked read.
    unsigned count = 2 + r.pairCheckPresent + r.firstPresent + r.checkPresent + (r.last.blocks != 0) +
                     r.historyPresent + r.emcy + r.statusPresent + r.limitsChecked +
                     (r.plan.kind == RouteKind::INPUT_TRIAL) + (r.plan.travelCase != 0) +
                     (r.plan.kind == RouteKind::ACKNOWLEDGE_STANDSTILL); // TRIAL_STANDSTILL.
    // TRIAL_REARM, or TRIAL_CONTROL; then TRIAL_BASE.
    if (r.plan.kind == RouteKind::REARM || r.plan.kind == RouteKind::RELEASED_QUICK || r.plan.kind == RouteKind::WORD67 ||
        r.plan.kind == RouteKind::MODE_THREE || r.plan.kind == RouteKind::VELOCITY_TARGET ||
        r.plan.kind == RouteKind::CONTROLWORD)
        count += 1;
    // VELOCITY_TARGET: its write, readback and the read after it.
    if (r.plan.kind == RouteKind::VELOCITY_TARGET)
        count += 1;
    // CONTROLWORD: TRIAL_CONTROLWORD, then one TRIAL_CONTROLWORD_CYCLE per completed cycle.
    if (r.plan.kind == RouteKind::CONTROLWORD)
        count += 1 + (r.cycles < ROUTE_CONTROLWORD_CYCLES ? r.cycles : unsigned(ROUTE_CONTROLWORD_CYCLES));
    if (r.plan.kind == RouteKind::RELATIVE || (r.plan.kind == RouteKind::MOVE && r.plan.relativeBase))
        count += 1;
    // TRIAL_SETTINGS and the prior and readback group lines; then IO_DI3's TRIAL_INPUTS. SUBDIVISION: three
    // TRIAL_DRIVER lines (prior, readback, the read after) and TRIAL_SUBDIVISION; LOOP three TRIAL_CONTROL_GROUP
    // lines and TRIAL_LOOP.
    if (isSettings(r.plan.kind))
        count += r.plan.kind == RouteKind::SUBDIVISION || r.plan.kind == RouteKind::LOOP
                     ? 5
                     : 3 + (r.plan.kind == RouteKind::IO_DI3);
    // SAVE: TRIAL_SAVE; RELEASE: TRIAL_RELEASE once requested.
    if (isPersistence(r.plan.kind))
        count += r.plan.kind == RouteKind::RESTORE ? 2 : 1; // RESTORE: TRIAL_RESTORE and TRIAL_BACKUP.
    // BACKUP_COMPARE: TRIAL_COMPARE, then once compared one COMPARE_FIELD per backup field and COMPARE_REAPPLY.
    if (r.plan.kind == RouteKind::BACKUP_COMPARE)
        count += 1 + (r.compared && save_ ? save_->comparison.fieldCount + 1u : 0u);
    if (r.releaseRequested)
        count += 1;
    // TRIAL_OBSERVER, its check and last reads, and TRIAL_NODES.
    if (r.plan.kind == RouteKind::MOVE && r.plan.observer)
        count += 4;
    // TRIAL_CLEAR, three TRIAL_CLEAR_STEP, TRIAL_INCIDENT, TRIAL_BASELINE and TRIAL_EXTRA.
    if (r.clearRequested)
        count += 7;
    // TRIAL_MODE: the typed mode select's context.
    if (r.modeRequested)
        count += 1;
    // HOME: its input mapping as TRIAL_IO, then TRIAL_HOME.
    if (r.plan.kind == RouteKind::HOME)
        count += 2;
    // VELOCITY: the host's evidence; once requested, the run, its timing, its enable report window and
    // five kept samples.
    if (isVelocity(r.plan.kind))
        count += 1 + (r.velocityRequested ? 3 + VELOCITY_SAMPLES : 0);
    if (r.plan.kind == RouteKind::VELOCITY_NMT)
        count += 5;
    if (r.plan.kind == RouteKind::POSITION_CHANGE || r.plan.kind == RouteKind::VELOCITY_CHANGE)
        ++count;
    if (r.plan.kind == RouteKind::MOVE)
        count += 1 + (r.moveRequested ? 1 + MOVE_SAMPLES : 0);
    if (r.enableRequested || r.velocityRequested)
        count += 2;
    if (r.enableRequested)
        count += 4;
    // TRIAL_STOP and both TRIAL_BEST_EFFORT: a requested stop, or the stop a velocity asked for itself.
    if (r.stopRequested || r.velocityRequested)
        count += 3;
    return count;
}
bool BenchRoute::formatSummary(unsigned index, char* out, size_t size) const noexcept {
    const RouteRecord& r = *record_;
    const RoutePlan& p = r.plan;
    if (index == 0) {
        switch (p.kind) {
        case RouteKind::VELOCITY_NMT:
    case RouteKind::VELOCITY_CHANGE:
        case RouteKind::VELOCITY:
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u rpm=%lu up=%lu down=%lu dur=%lu interval=%lu "
                       "deadline=%lu kind=%u probe=%u reverse=%u si=%lu\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), static_cast<unsigned long>(p.rpm),
                       static_cast<unsigned long>(p.rampUpMs), static_cast<unsigned long>(p.rampDownMs),
                       static_cast<unsigned long>(p.durationMs), static_cast<unsigned long>(p.intervalMs),
                       static_cast<unsigned long>(p.deadlineMs), unsigned(p.stopKind), unsigned(p.rangeProbe),
                       unsigned(p.reverse), static_cast<unsigned long>(p.stopIntervalMs));
        case RouteKind::VELOCITY_TARGET:
            return put(out, size, "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u value=%ld\n", routeName(p.kind),
                       unsigned(p.node), static_cast<unsigned long>(p.trial), unsigned(p.attended),
                       static_cast<long>(p.velocityValue));
        case RouteKind::SUBDIVISION:
            return put(out, size, "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u value=%u\n", routeName(p.kind),
                       unsigned(p.node), static_cast<unsigned long>(p.trial), unsigned(p.attended),
                       unsigned(p.subdivision));
        case RouteKind::LOOP:
            return put(out, size, "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u value=%u\n", routeName(p.kind),
                       unsigned(p.node), static_cast<unsigned long>(p.trial), unsigned(p.attended),
                       unsigned(p.loopMode));
        case RouteKind::INPUT_TRIAL:
            return put(out, size, "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u di=%u edit=%u value=%u\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), unsigned(p.input), unsigned(p.inputEdit), unsigned(p.inputValue));
        case RouteKind::CONTROLWORD:
            return put(out, size, "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u word=%04x cycles=%u interval=%lu\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), unsigned(p.controlword), unsigned(p.cycles),
                       static_cast<unsigned long>(p.intervalMs));
        case RouteKind::HOME:
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u method=%u search=%lu creep=%lu ramp=%lu "
                       "offset=%ld\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), unsigned(p.method), static_cast<unsigned long>(p.searchRpm),
                       static_cast<unsigned long>(p.creepRpm), static_cast<unsigned long>(p.homeRampMs),
                       static_cast<long>(p.offset));
        case RouteKind::POSITION_CHANGE:
            return put(out, size, "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u sp=%ld target=%ld rpm=%lu "
                       "up=%lu down=%lu case=%u after=%u value=%lu replacement=%ld duration=%lu cycles=%u interval=%lu "
                       "stop=%u sd=%lu be=%lu si=%lu\n", routeName(p.kind), unsigned(p.node),
                       static_cast<unsigned long>(p.trial), unsigned(p.attended), static_cast<long>(p.startPosition),
                       static_cast<long>(p.target), static_cast<unsigned long>(p.rpm), static_cast<unsigned long>(p.rampUpMs),
                       static_cast<unsigned long>(p.rampDownMs), unsigned(p.changeCase), unsigned(p.changeAfterCycle),
                       static_cast<unsigned long>(p.changeValue), static_cast<long>(p.replacementTarget),
                       static_cast<unsigned long>(p.durationMs), unsigned(p.cycles), static_cast<unsigned long>(p.intervalMs),
                       unsigned(p.stopKind), static_cast<unsigned long>(p.stopDeadlineMs), static_cast<unsigned long>(p.bestEffortMs),
                       static_cast<unsigned long>(p.stopIntervalMs));
        case RouteKind::MODE_PROBE:
            return put(out, size, "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u mode=%u cycles=%u interval=%lu\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), unsigned(p.modeRaw), unsigned(p.cycles),
                       static_cast<unsigned long>(p.intervalMs));
        case RouteKind::RELEASE:
            // The fields in TRIAL_PLAN's order: cycles and interval, then the experiment's word and flag.
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u cycles=%u interval=%lu word=%04x "
                       "experiment=%u\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), unsigned(p.cycles), static_cast<unsigned long>(p.intervalMs),
                       unsigned(p.releaseWord), unsigned(p.releaseExperiment));
        case RouteKind::MODE_ONE:
        case RouteKind::MODE_THREE:
        case RouteKind::RELEASED_QUICK:
            return put(out, size, "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u cycles=%u interval=%lu\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), unsigned(p.cycles), static_cast<unsigned long>(p.intervalMs));
        case RouteKind::REARM:
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u pred=%u cycles=%u interval=%lu\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), unsigned(p.predecessor), unsigned(p.cycles),
                       static_cast<unsigned long>(p.intervalMs));
        case RouteKind::WORD67:
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u c6=%u cycles=%u interval=%lu\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), unsigned(p.wordCycles), unsigned(p.cycles),
                       static_cast<unsigned long>(p.intervalMs));
        case RouteKind::SETTINGS_2202:
        case RouteKind::IO_DI3:
            return put(out, size, "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u %s=%u\n", routeName(p.kind),
                       unsigned(p.node), static_cast<unsigned long>(p.trial), unsigned(p.attended),
                       p.kind == RouteKind::IO_DI3 ? "case" : "code", unsigned(p.code));
        case RouteKind::ENABLE:
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u start=%u shaft=%u status=%04x pt=%ld "
                       "vt=%ld deadline=%lu interval=%lu\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), unsigned(p.start), unsigned(p.shaft), unsigned(p.reviewedStatus),
                       static_cast<long>(p.reviewedPositionTarget), static_cast<long>(p.reviewedVelocityTarget),
                       static_cast<unsigned long>(p.deadlineMs), static_cast<unsigned long>(p.intervalMs));
        case RouteKind::STOP:
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u kind=%u deadline=%lu be=%lu "
                       "interval=%lu\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), unsigned(p.stopKind), static_cast<unsigned long>(p.deadlineMs),
                       static_cast<unsigned long>(p.bestEffortMs), static_cast<unsigned long>(p.intervalMs));
        case RouteKind::POSITION:
        case RouteKind::RELATIVE:
            if (p.triggerResponseUs) {
                // Prompt 55's forced trigger timeout: the line's budget and the route's reuse policy.
                MotorControlCANOwner::SdoReuse reuse;
                const C::SdoChannel* channel = services_.channel(slotFor(p.node));
                const bool known = channel && firmware_.owner().sdoReuse(channel->binding, reuse);
                const char* const policies[] = {"none", "marker", "nomarker"};
                return put(out, size,
                           "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u sp=%ld target=%ld rpm=%lu up=%lu "
                           "down=%lu cycles=%u interval=%lu kind=%u after=%u sd=%lu be=%lu si=%lu trigResp=%lu "
                           "reuse=%s\n",
                           routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                           unsigned(p.attended), static_cast<long>(p.startPosition), static_cast<long>(p.target),
                           static_cast<unsigned long>(p.rpm), static_cast<unsigned long>(p.rampUpMs),
                           static_cast<unsigned long>(p.rampDownMs), unsigned(p.cycles),
                           static_cast<unsigned long>(p.intervalMs), unsigned(p.stopKind), unsigned(p.stopAfter),
                           static_cast<unsigned long>(p.stopDeadlineMs), static_cast<unsigned long>(p.bestEffortMs),
                           static_cast<unsigned long>(p.stopIntervalMs), static_cast<unsigned long>(p.triggerResponseUs),
                           known && unsigned(reuse.policy) < 3 ? policies[unsigned(reuse.policy)] : "unknown");
            }
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u sp=%ld target=%ld rpm=%lu up=%lu "
                       "down=%lu cycles=%u interval=%lu kind=%u after=%u sd=%lu be=%lu si=%lu\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), static_cast<long>(p.startPosition), static_cast<long>(p.target),
                       static_cast<unsigned long>(p.rpm), static_cast<unsigned long>(p.rampUpMs),
                       static_cast<unsigned long>(p.rampDownMs), unsigned(p.cycles),
                       static_cast<unsigned long>(p.intervalMs), unsigned(p.stopKind), unsigned(p.stopAfter),
                       static_cast<unsigned long>(p.stopDeadlineMs), static_cast<unsigned long>(p.bestEffortMs),
                       static_cast<unsigned long>(p.stopIntervalMs));
        case RouteKind::MOVE:
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u sp=%ld target=%ld rpm=%lu up=%lu "
                       "down=%lu deadline=%lu interval=%lu kind=%u after=%u sd=%lu be=%lu si=%lu rel=%u base=%ld "
                       "obs=%u\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), static_cast<long>(p.startPosition), static_cast<long>(p.target),
                       static_cast<unsigned long>(p.rpm), static_cast<unsigned long>(p.rampUpMs),
                       static_cast<unsigned long>(p.rampDownMs), static_cast<unsigned long>(p.deadlineMs),
                       static_cast<unsigned long>(p.intervalMs), unsigned(p.stopKind), unsigned(p.stopAfter),
                       static_cast<unsigned long>(p.stopDeadlineMs), static_cast<unsigned long>(p.bestEffortMs),
                       static_cast<unsigned long>(p.stopIntervalMs), unsigned(p.relativeBase),
                       static_cast<long>(p.base), unsigned(p.observer));
        case RouteKind::COUNTER_ZERO:
            return put(out, size, "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u deadline=%lu interval=%lu\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), static_cast<unsigned long>(p.deadlineMs),
                       static_cast<unsigned long>(p.intervalMs));
        case RouteKind::CLEAR_ALARM:
            // method: the line's 1 (2301) or 2 (6040 bit 7), from protocol 10.
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u deadline=%lu interval=%lu method=%u\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), static_cast<unsigned long>(p.deadlineMs),
                       static_cast<unsigned long>(p.intervalMs), unsigned(p.clearMethod));
        case RouteKind::ARM_MOVE:
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u sp=%ld interval=%lu record=%lu as=%u am=%04x "
                       "av=%04x cs=%u cm=%04x cv=%04x rule=%u rel=%u base=%ld sd=%lu be=%lu si=%lu changes=%u\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), static_cast<long>(p.startPosition),
                       static_cast<unsigned long>(p.intervalMs), static_cast<unsigned long>(p.record),
                       unsigned(p.acceptSource), unsigned(p.acceptMask), unsigned(p.acceptValue),
                       unsigned(p.completeSource), unsigned(p.completeMask), unsigned(p.completeValue),
                       unsigned(p.rule), unsigned(p.relativeBase), static_cast<long>(p.base),
                       static_cast<unsigned long>(p.stopDeadlineMs), static_cast<unsigned long>(p.bestEffortMs),
                       static_cast<unsigned long>(p.stopIntervalMs), unsigned(p.allowChanges));
        case RouteKind::ARM_MOVE_PAIR:
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u pair=%u trial=%lu attended=%u sp=%ld sp2=%ld interval=%lu "
                       "record=%lu as=%u am=%04x av=%04x cs=%u cm=%04x cv=%04x rule=%u sd=%lu be=%lu si=%lu\n",
                       routeName(p.kind), unsigned(p.node), unsigned(r.pairedNode),
                       static_cast<unsigned long>(p.trial), unsigned(p.attended), static_cast<long>(p.startPosition),
                       static_cast<long>(p.pairStartPosition), static_cast<unsigned long>(p.intervalMs),
                       static_cast<unsigned long>(p.record), unsigned(p.acceptSource), unsigned(p.acceptMask),
                       unsigned(p.acceptValue), unsigned(p.completeSource), unsigned(p.completeMask),
                       unsigned(p.completeValue), unsigned(p.rule), static_cast<unsigned long>(p.stopDeadlineMs),
                       static_cast<unsigned long>(p.bestEffortMs), static_cast<unsigned long>(p.stopIntervalMs));
        case RouteKind::ARM_VELOCITY_PAIR:
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u pair=%u trial=%lu attended=%u rpm=%lu up=%lu down=%lu "
                       "interval=%lu record=%lu layout=%u kind=%u sd=%lu be=%lu si=%lu\n",
                       routeName(p.kind), unsigned(p.node), unsigned(r.pairedNode),
                       static_cast<unsigned long>(p.trial), unsigned(p.attended), static_cast<unsigned long>(p.rpm),
                       static_cast<unsigned long>(p.rampUpMs), static_cast<unsigned long>(p.rampDownMs),
                       static_cast<unsigned long>(p.intervalMs), static_cast<unsigned long>(p.record),
                       unsigned(p.layout), unsigned(p.stopKind), static_cast<unsigned long>(p.stopDeadlineMs),
                       static_cast<unsigned long>(p.bestEffortMs), static_cast<unsigned long>(p.stopIntervalMs));
        case RouteKind::ARM_VELOCITY:
            return put(out, size,
                       "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u rpm=%lu up=%lu down=%lu interval=%lu "
                       "record=%lu layout=%u kind=%u sd=%lu be=%lu si=%lu changes=%u\n",
                       routeName(p.kind), unsigned(p.node), static_cast<unsigned long>(p.trial),
                       unsigned(p.attended), static_cast<unsigned long>(p.rpm),
                       static_cast<unsigned long>(p.rampUpMs), static_cast<unsigned long>(p.rampDownMs),
                       static_cast<unsigned long>(p.intervalMs), static_cast<unsigned long>(p.record),
                       unsigned(p.layout), unsigned(p.stopKind), static_cast<unsigned long>(p.stopDeadlineMs),
                       static_cast<unsigned long>(p.bestEffortMs), static_cast<unsigned long>(p.stopIntervalMs), unsigned(p.allowChanges));
        default:
            return put(out, size, "TRIAL_PLAN route=%s node=%u trial=%lu attended=%u\n", routeName(p.kind),
                       unsigned(p.node), static_cast<unsigned long>(p.trial), unsigned(p.attended));
        }
    }
    if (index == 1)
        return put(out, size,
                   "TRIAL_RES stack0=%lu stack1=%lu heap0=%lu heap1=%lu heapMin=%lu largest=%lu gap=%llu "
                   "dropped=%lu admission=%u started=%llu completed=%llu tec0=%lu rec0=%lu tec1=%lu rec1=%lu\n",
                   static_cast<unsigned long>(r.before.stackFree), static_cast<unsigned long>(r.after.stackFree),
                   static_cast<unsigned long>(r.before.heapFree), static_cast<unsigned long>(r.after.heapFree),
                   static_cast<unsigned long>(r.after.heapMinimum), static_cast<unsigned long>(r.after.largestBlock),
                   static_cast<unsigned long long>(r.maxServiceGapUs), static_cast<unsigned long>(r.dropped),
                   unsigned(r.admission), static_cast<unsigned long long>(r.startedUs),
                   static_cast<unsigned long long>(r.completedUs),
                   static_cast<unsigned long>(r.before.txErrors), static_cast<unsigned long>(r.before.rxErrors),
                   static_cast<unsigned long>(r.after.txErrors), static_cast<unsigned long>(r.after.rxErrors));
    index -= 2;
    // A paired arming's first node: its checked read, kept when the route moved on to the other node. Its
    // check passed, or the route would have ended there.
    if (r.pairCheckPresent && !index--) {
        const RouteSnapshot& s = r.pairCheck;
        return put(out, size,
                   "TRIAL_PAIR_CHECK node=%u passed=1 blocks=%02x 1001=%02x 603f=%04x 2100=%04x 6041=%04x 6061=%02x "
                   "6064=%ld 606c=%ld\n",
                   unsigned(r.plan.node), unsigned(s.blocks), unsigned(s.errorRegister), unsigned(s.errorCode),
                   unsigned(s.monitor), unsigned(s.statusword), unsigned(s.mode), static_cast<long>(s.position),
                   static_cast<long>(s.velocity));
    }
    // The first of two check reads, the check's own read and the latest; passed is the check's verdict
    // on the reads it judged, and always 1 for the latest.
    const RouteSnapshot* shots[] = {r.firstPresent ? &r.first : nullptr, r.checkPresent ? &r.check : nullptr,
                                    r.last.blocks ? &r.last : nullptr};
    const char* labels[] = {"TRIAL_FIRST", "TRIAL_CHECK", "TRIAL_LAST"};
    // After a paired arming's STEP_PAIR_NEXT these are the other node's reads, and say so.
    char pairNode[8] = "";
    if (r.pairCheckPresent)
        put(pairNode, sizeof pairNode, " node=%u", unsigned(r.pairedNode));
    for (unsigned i = 0; i < 3; ++i) {
        if (!shots[i])
            continue;
        if (index--)
            continue;
        const RouteSnapshot& s = *shots[i];
        return put(out, size,
                   "%s passed=%u blocks=%02x 1001=%02x 603f=%04x 2100=%04x 6041=%04x 6061=%02x 6064=%ld "
                   "606c=%ld%s\n",
                   labels[i], unsigned(i < 2 ? r.checkPassed : 1), unsigned(s.blocks), unsigned(s.errorRegister),
                   unsigned(s.errorCode), unsigned(s.monitor), unsigned(s.statusword), unsigned(s.mode),
                   static_cast<long>(s.position), static_cast<long>(s.velocity), pairNode);
    }
    if (r.historyPresent && !index--) {
        // Raw 1003:00 and only the entries it names, never interpreted: an entry that was not read is
        // absent from the line, not printed as zero. Each " eN=xxxxxxxx" is twelve characters.
        constexpr int ENTRY = 12;
        char entries[4 * ENTRY + 1];
        put(entries, sizeof entries, " e1=%08lx e2=%08lx e3=%08lx e4=%08lx", static_cast<unsigned long>(r.history[0]),
            static_cast<unsigned long>(r.history[1]), static_cast<unsigned long>(r.history[2]),
            static_cast<unsigned long>(r.history[3]));
        const unsigned count = r.historyCount < 4 ? r.historyCount : 4u;
        return put(out, size, "TRIAL_HISTORY count=%u%.*s\n", unsigned(r.historyCount), ENTRY * int(count), entries);
    }
    if (r.emcy && !index--)
        return put(out, size, "TRIAL_EMCY data=%02x%02x%02x%02x%02x%02x%02x%02x\n", unsigned(r.emcyData[0]),
                   unsigned(r.emcyData[1]), unsigned(r.emcyData[2]), unsigned(r.emcyData[3]),
                   unsigned(r.emcyData[4]), unsigned(r.emcyData[5]), unsigned(r.emcyData[6]),
                   unsigned(r.emcyData[7]));
    if (r.statusPresent && !index--)
        return put(out, size, "TRIAL_STATUS code=%u detail=%ld; %s\n", unsigned(r.statusCode),
                   static_cast<long>(r.statusDetail), r.statusMessage);
    if (r.limitsChecked && !index--)
        return put(out, size,
                   "TRIAL_LIMIT_CHECK soft=%u guard=%u home17=%u detail17=%ld switch17=%02x "
                   "home18=%u detail18=%ld switch18=%02x home24=%u detail24=%ld switch24=%02x "
                   "home29=%u detail29=%ld switch29=%02x\n",
                   unsigned(r.softLimitState), unsigned(r.limitCheckCode),
                   unsigned(r.homeCheckCode[0]), long(r.homeCheckDetail[0]), unsigned(r.homeSwitchMask[0]),
                   unsigned(r.homeCheckCode[1]), long(r.homeCheckDetail[1]), unsigned(r.homeSwitchMask[1]),
                   unsigned(r.homeCheckCode[2]), long(r.homeCheckDetail[2]), unsigned(r.homeSwitchMask[2]),
                   unsigned(r.homeCheckCode[3]), long(r.homeCheckDetail[3]), unsigned(r.homeSwitchMask[3]));
    if (p.kind == RouteKind::INPUT_TRIAL && !index--)
        return put(out, size, "TRIAL_INPUT_EDIT edited=%u restored=%u review=%u samples=%u\n",
                   unsigned(r.inputEdited), unsigned(r.inputRestored), unsigned(r.inputNeedsReview),
                   unsigned(r.cycles));
    // The fences as bits (1 moveFenced, 2 velocityNeedsStop, 4 homeNeedsStop, 8 faultBlocked); ff before the
    // check passed. fault is the line's acknowledgeFault.
    if (p.kind == RouteKind::ACKNOWLEDGE_STANDSTILL && !index--)
        return put(out, size, "TRIAL_STANDSTILL before=%02x acknowledged=%u after=%02x fault=%u\n",
                   unsigned(r.standstillBefore), unsigned(r.standstillAcknowledged), unsigned(r.standstillAfter),
                   unsigned(p.acknowledgeFault));
    if (p.travelCase && !index--)
        return put(out, size, "TRIAL_TRAVEL case=%u min=%ld max=%ld qualification=%lu\n",
                   unsigned(p.travelCase), long(p.travelMin), long(p.travelMax),
                   static_cast<unsigned long>(r.travelRecord));
    // The session's latest word now: a lost word write leaves none.
    const C::SdoCompletion* latest = axis().latestControl();
    const unsigned latestWord =
        latest ? unsigned(latest->transfer.data[0] | unsigned(latest->transfer.data[1]) << 8) : 0u;
    if (p.kind == RouteKind::REARM && !index--) {
        // The predecessor this 000F followed, and the latest word after it.
        return put(out, size, "TRIAL_REARM pword=%04x predop=%lu predus=%llu latest=%u word=%04x latestop=%lu\n",
                   unsigned(r.rearmFollowsWord), static_cast<unsigned long>(r.rearmFollows),
                   static_cast<unsigned long long>(r.rearmFollowsUs), unsigned(latest != nullptr), latestWord,
                   static_cast<unsigned long>(latest ? latest->transfer.operation : 0));
    }
    if ((p.kind == RouteKind::RELEASED_QUICK || p.kind == RouteKind::WORD67 || p.kind == RouteKind::MODE_THREE ||
         p.kind == RouteKind::VELOCITY_TARGET || p.kind == RouteKind::CONTROLWORD) &&
        !index--) {
        // What the session knew at admission, which may be nothing, and the latest word after the route.
        return put(out, size,
                   "TRIAL_CONTROL prior=%u pword=%04x pop=%lu pus=%llu latest=%u word=%04x latestop=%lu\n",
                   unsigned(r.priorPresent), unsigned(r.priorWord), static_cast<unsigned long>(r.priorOperation),
                   static_cast<unsigned long long>(r.priorUs), unsigned(latest != nullptr), latestWord,
                   static_cast<unsigned long>(latest ? latest->transfer.operation : 0));
    }
    if (p.kind == RouteKind::VELOCITY_TARGET && !index--) {
        // The value as written, the download's terminal (outcome 255 while none settled), the upload's raw
        // bytes and whether they are the written ones, and the verdict on the read after it. Raw only: what
        // the bytes mean for the drive's signedness is the reviewer's, from the procedure's table.
        const uint32_t raw = uint32_t(p.velocityValue);
        const uint8_t* b = r.probeRead;
        const bool match = r.probeReadPresent && r.probeSize == 4 && b[0] == uint8_t(raw) &&
                           b[1] == uint8_t(raw >> 8) && b[2] == uint8_t(raw >> 16) && b[3] == uint8_t(raw >> 24);
        return put(out, size,
                   "TRIAL_VELOCITY_TARGET value=%ld tx=%02x%02x%02x%02x written=%u outcome=%u ack=%u uncertain=%u "
                   "abort=%08lx read=%u size=%u data=%02x%02x%02x%02x match=%u after=%u\n",
                   static_cast<long>(p.velocityValue), unsigned(raw & 0xffu), unsigned((raw >> 8) & 0xffu),
                   unsigned((raw >> 16) & 0xffu), unsigned(raw >> 24), unsigned(r.probeWritten),
                   r.probeWritten ? unsigned(r.probeOutcome) : 255u, unsigned(r.probeAcknowledged),
                   unsigned(r.probeUncertain), static_cast<unsigned long>(r.probeAbort),
                   unsigned(r.probeReadPresent), unsigned(r.probeSize), unsigned(b[0]), unsigned(b[1]),
                   unsigned(b[2]), unsigned(b[3]), unsigned(match), unsigned(r.probeAfter));
    }
    if (p.kind == RouteKind::CONTROLWORD) {
        if (!index--) {
            // The word and its exact request, the download's terminal (outcome 255 while none settled), the
            // completed cycles and the mark: the read that reported switched on, enabled or 606C nonzero (1..cycles
            // a cycle, cycles + 1 the final read, 0 none). alert repeats it for the host's cutoff alert.
            const unsigned w = p.controlword;
            return put(out, size,
                       "TRIAL_CONTROLWORD word=%04x tx=2b406000%02x%02x0000 written=%u outcome=%u ack=%u uncertain=%u "
                       "abort=%08lx cycles=%u marked=%u enabled=%u moving=%u alert=%u\n",
                       w, w & 0xffu, w >> 8, unsigned(r.probeWritten), r.probeWritten ? unsigned(r.probeOutcome) : 255u,
                       unsigned(r.probeAcknowledged), unsigned(r.probeUncertain), static_cast<unsigned long>(r.probeAbort),
                       unsigned(r.cycles), unsigned(r.controlMarked), unsigned(r.controlEnabled),
                       unsigned(r.controlMoving), unsigned(r.controlMarked != 0));
        }
        const unsigned kept = r.cycles < ROUTE_CONTROLWORD_CYCLES ? r.cycles : unsigned(ROUTE_CONTROLWORD_CYCLES);
        if (index < kept) {
            // Each cycle raw, with the read's completion time and its own mark bits.
            const RouteSnapshot& s = r.controlCycles[index];
            return put(out, size,
                       "TRIAL_CONTROLWORD_CYCLE which=%u us=%llu blocks=%02x 2100=%04x 6041=%04x 6061=%02x 6064=%ld "
                       "606c=%ld enabled=%u moving=%u\n",
                       index + 1u, static_cast<unsigned long long>(r.controlCycleUs[index]), unsigned(s.blocks),
                       unsigned(s.monitor), unsigned(s.statusword), unsigned(s.mode), static_cast<long>(s.position),
                       static_cast<long>(s.velocity), unsigned((s.statusword & CONTROLWORD_ENABLED_BITS) != 0),
                       unsigned(s.velocity != 0));
        }
        index -= kept;
    }
    if ((p.kind == RouteKind::RELATIVE || (p.kind == RouteKind::MOVE && p.relativeBase)) && !index--) {
        // The base the displacement meets: the 607A uploaded before the writes, this object's record of
        // the 607A it last had acknowledged on that node, and a relative move's witness. The start 6064
        // is in TRIAL_CHECK. None of these is a measurement of what the drive adds the displacement to.
        return put(out, size,
                   "TRIAL_BASE read=%u target=%ld known=%u prev=%ld prevTrial=%lu prevRelative=%u basis=%u "
                   "witness=%ld\n",
                   unsigned(r.targetReadPresent), static_cast<long>(r.targetRead), unsigned(r.commandedKnown),
                   static_cast<long>(r.commanded), static_cast<unsigned long>(r.commandedTrial),
                   unsigned(r.commandedRelative), unsigned(r.witnessBasis), static_cast<long>(r.witnessPosition));
    }
    if (r.releaseRequested && !index--) {
        // The session's release, raw: the table's row (1..4, 5 EXPERIMENT) and refusal, the word and whether one
        // was sent, the context's state, outcome and execution, its cycles, the one word's terminal (wout 255
        // when none is held), the admission report (s0, m0, v0, loop) and the settled report (s1, m1, v1). An
        // already released report sends nothing; no line claims standstill.
        const L::ActionContext& c = axis().clearAction();
        const L::ReleaseRecord& x = c.release;
        const bool held = (c.commandEvidenceMask & 1u) != 0;
        return put(out, size,
                   "TRIAL_RELEASE own=%u row=%u refusal=%u word=%04x send=%u experiment=%u state=%u outcome=%u exec=%u "
                   "completion=%u uncertain=%u observations=%lu wout=%u ack=%u s0=%04x m0=%04x v0=%ld loop=%d s1=%04x "
                   "m1=%04x v1=%ld running=%u alarm=%u fault=%u\n",
                   unsigned(c.state != M::ActionState::EMPTY && c.startedUs >= r.actionRequestedUs),
                   unsigned(x.decision.row), unsigned(x.decision.refusal), unsigned(x.decision.word),
                   unsigned(x.decision.send), unsigned(p.releaseExperiment), unsigned(c.state), unsigned(c.outcome),
                   unsigned(c.execution), unsigned(c.completion), unsigned(c.uncertain),
                   static_cast<unsigned long>(c.observations), held ? unsigned(c.commandHistory[0].outcome) : 255u,
                   unsigned(held && c.commandHistory[0].protocolAcknowledged), unsigned(x.startStatusword),
                   unsigned(x.startMonitor), static_cast<long>(x.startVelocity),
                   x.loopKnown ? int(x.loopModeRaw) : -1, unsigned(c.statusObservation.statusword),
                   unsigned(c.monitorObservation.monitor), static_cast<long>(x.settledVelocity),
                   unsigned(x.decision.running), unsigned(x.decision.alarm), unsigned(x.decision.fault));
    }
    if (p.kind == RouteKind::RESTORE && !index--)
        // The backup record the restore's guard named (prompt 61): its identity (0 when none was started), its
        // fields and groups, the groups and the scope it lists as unknown, and its complete flag, always 0.
        // printed: the application reported the backup's typed lines queued and drained before the download
        // (fix round f2), at printedUs.
        return put(out, size,
                   "TRIAL_BACKUP record=%lu fields=%u groups=%04x unknownGroups=%04x unknown=%02x complete=%u "
                   "printed=%u printedUs=%llu\n",
                   static_cast<unsigned long>(r.backupRecord), unsigned(r.backupFields), unsigned(r.backupGroups),
                   unsigned(r.backupUnknownGroups), unsigned(r.backupUnknown), unsigned(r.backupComplete),
                   unsigned(r.backupPrinted), static_cast<unsigned long long>(r.backupPrintedUs));
    if (p.kind == RouteKind::BACKUP_COMPARE) {
        const BackupComparison& c = save_->comparison;
        const bool compared = r.compared && save_;
        if (!index--)
            // The comparison (fix round f2): the node's backup record and this re-read's, whether compareBackup
            // and prepareBackupReapply succeeded, the counts by BackupChange and the typed writes with a
            // candidate. Never complete: an equal re-read proves only the recorded fields.
            return put(out, size,
                       "TRIAL_COMPARE record=%lu after=%lu compared=%u fields=%u unchanged=%u reapply=%u changed=%u "
                       "notReread=%u writes=%02x groupsUnknown=%04x complete=0\n",
                       static_cast<unsigned long>(r.compareBackupRecord), static_cast<unsigned long>(r.plan.trial),
                       unsigned(compared), compared ? unsigned(c.fieldCount) : 0u,
                       compared ? unsigned(c.unchanged) : 0u, compared ? unsigned(c.reapply) : 0u,
                       compared ? unsigned(c.changed) : 0u, compared ? unsigned(c.notReread) : 0u,
                       compared ? unsigned(save_->reapply.writes) : 0u, compared ? unsigned(c.groupsUnknown) : 0u);
        if (compared && index < c.fieldCount) {
            // One backup field: its recorded raw bits, the re-read's (0 with reread=0), the BackupChange
            // (0 unchanged, 1 reapply, 2 changed, 3 not re-read) and its BackupWrite.
            const BackupField& b = backups_[slot()].fields[index];
            const BackupField* a = nullptr;
            for (uint8_t i = 0; i < save_->after.fieldCount && i < BACKUP_FIELDS; ++i)
                if (save_->after.fields[i].index == b.index && save_->after.fields[i].subindex == b.subindex)
                    a = &save_->after.fields[i];
            return put(out, size,
                       "COMPARE_FIELD n=%u object=%04x:%02x backup=%08lx now=%08lx reread=%u change=%u write=%u\n",
                       index, unsigned(b.index), unsigned(b.subindex), static_cast<unsigned long>(b.raw),
                       static_cast<unsigned long>(a ? a->raw : 0u), unsigned(a != nullptr),
                       unsigned(c.change[index]), unsigned(b.write));
        }
        if (compared)
            index -= c.fieldCount;
        if (compared && !index--) {
            // The typed re-apply plan, never written by this route: the candidates of the writes named in
            // writes (bits 1 << BackupWrite); a write not named has no candidate and its values are defaults.
            const BackupReapply& x = save_->reapply;
            const auto fn = [&x](unsigned i) { return unsigned(x.io.functions[i]); };
            return put(out, size,
                       "COMPARE_REAPPLY writes=%02x rpm=%lu up=%lu down=%lu softLimit=%u subdivision=%u "
                       "inverted=%04x di1=%u di2=%u di3=%u di4=%u di5=%u di6=%u di7=%u loop=%u\n",
                       unsigned(x.writes), static_cast<unsigned long>(x.motion.positionSpeedRpm),
                       static_cast<unsigned long>(x.motion.rampUpTimeMs),
                       static_cast<unsigned long>(x.motion.rampDownTimeMs), unsigned(x.softLimit.enable),
                       unsigned(x.subdivision.subdivisionRaw), unsigned(x.io.invertedInputs), fn(0), fn(1), fn(2),
                       fn(3), fn(4), fn(5), fn(6), unsigned(x.control.loopMode));
        }
    }
    if (isPersistence(p.kind) && !index--)
        // The save's result: the context's state, outcome and execution, its one attempt, the guards it ran
        // without and its uncertainty; its download's raw terminal (outcome 255 while none settled); the
        // epochs and whether the owner and the session followed; the raw 2300 reads before the download and after
        // its acknowledgement, -1 when not held (prompt 61). An acknowledgement claims no durability.
        return put(out, size,
                   "%s prepared=%u state=%u outcome=%u exec=%u attempts=%u guardsOff=%02x uncertain=%u "
                   "written=%u wire=%u ack=%u abort=%08lx cfg0=%lu cfg1=%lu followed=%u r2300a=%ld r2300b=%ld\n",
                   p.kind == RouteKind::RESTORE ? "TRIAL_RESTORE" : "TRIAL_SAVE", unsigned(r.savePrepared), unsigned(r.saveState), unsigned(r.saveOutcome), unsigned(r.saveExecution),
                   unsigned(r.saveAttempts), unsigned(r.saveGuardsOff), unsigned(r.saveUncertain),
                   unsigned(r.probeWritten), r.probeWritten ? unsigned(r.probeOutcome) : 255u,
                   unsigned(r.probeAcknowledged), static_cast<unsigned long>(r.probeAbort),
                   static_cast<unsigned long>(r.configurationBefore), static_cast<unsigned long>(r.configurationAfter),
                   unsigned(r.configurationFollowed), r.save2300Present[0] ? long(r.save2300[0]) : -1L,
                   r.save2300Present[1] ? long(r.save2300[1]) : -1L);
    if (isSettings(p.kind)) {
        if (!index--)
            // The transaction's own result, the configuration epochs before and after, and whether the
            // owner's reservation and the session followed. Its terminals are the RESULT lines.
            return put(out, size,
                       "TRIAL_SETTINGS prepared=%u noop=%u state=%u outcome=%u changed=%x confirmed=%x effects=%u "
                       "uncertain=%u cfg0=%lu cfg1=%lu followed=%u\n",
                       unsigned(r.settingsPrepared), unsigned(r.settingsNoop), unsigned(r.settingsState),
                       unsigned(r.settingsOutcome), unsigned(r.settingsChanged), unsigned(r.settingsConfirmed),
                       unsigned(r.settingsEffects), unsigned(r.settingsUncertain),
                       static_cast<unsigned long>(r.configurationBefore),
                       static_cast<unsigned long>(r.configurationAfter), unsigned(r.configurationFollowed));
        if (p.kind == RouteKind::SUBDIVISION) {
            // Raw 2200 and 2201: 0 the prior read, 1 the readback uploads as delivered, 2 the read after the
            // transaction; an entry not held reads present=0. Then the 2201 download's own terminal (outcome
            // 255 while none settled). The epochs and the transaction's verdict are TRIAL_SETTINGS'.
            if (index < 3)
                return put(out, size, "TRIAL_DRIVER which=%u present=%u 2200=%04x 2201=%u\n", index,
                           unsigned(r.driverPresent[index]), unsigned(r.driverDirection[index]),
                           unsigned(r.driverSubdivision[index]));
            index -= 3;
            if (!index--)
                return put(out, size,
                           "TRIAL_SUBDIVISION requested=%u written=%u outcome=%u ack=%u uncertain=%u abort=%08lx\n",
                           unsigned(p.subdivision), unsigned(r.probeWritten),
                           r.probeWritten ? unsigned(r.probeOutcome) : 255u, unsigned(r.probeAcknowledged),
                           unsigned(r.probeUncertain), static_cast<unsigned long>(r.probeAbort));
        } else if (p.kind == RouteKind::LOOP) {
            // Raw 2500 and 2501 in the same three entries, then the 2500 download's own terminal (outcome 255
            // while none settled).
            if (index < 3)
                return put(out, size, "TRIAL_CONTROL_GROUP which=%u present=%u 2500=%u 2501=%u\n", index,
                           unsigned(r.controlPresent[index]), unsigned(r.controlLoop[index]),
                           unsigned(r.controlEncoder[index]));
            index -= 3;
            if (!index--)
                return put(out, size, "TRIAL_LOOP requested=%u written=%u outcome=%u ack=%u uncertain=%u abort=%08lx\n",
                           unsigned(p.loopMode), unsigned(r.probeWritten),
                           r.probeWritten ? unsigned(r.probeOutcome) : 255u, unsigned(r.probeAcknowledged),
                           unsigned(r.probeUncertain), static_cast<unsigned long>(r.probeAbort));
        } else {
            if (index < 2) {
                // Raw, 0 the prior read and 1 the matched readback; a value not published reads present=0.
                const unsigned w = index;
                if (p.kind == RouteKind::SETTINGS_2202)
                    return put(out, size, "TRIAL_LIMITS which=%u present=%u 2202=%04x entries=%u min=%ld max=%ld\n",
                               w, unsigned(r.groupPresent[w]), unsigned(r.limitSelector[w]),
                               unsigned(r.limitEntries[w]), static_cast<long>(r.limitMinimum[w]),
                               static_cast<long>(r.limitMaximum[w]));
                const uint16_t* f = r.ioFunctions[w];
                return put(out, size,
                           "TRIAL_IO which=%u present=%u entries=%u polarity=%04x di0=%04x di1=%04x di2=%04x di3=%04x "
                           "di4=%04x di5=%04x di6=%04x\n",
                           w, unsigned(r.groupPresent[w]), unsigned(r.ioEntries[w]), unsigned(r.ioPolarity[w]),
                           unsigned(f[0]), unsigned(f[1]), unsigned(f[2]), unsigned(f[3]), unsigned(f[4]),
                           unsigned(f[5]), unsigned(f[6]));
            }
            index -= 2;
            if (p.kind == RouteKind::IO_DI3 && !index--)
                return put(out, size, "TRIAL_INPUTS present=%u 2101=%04x 60fd=%08lx\n", unsigned(r.inputsPresent),
                           unsigned(r.logicalInputs), static_cast<unsigned long>(r.digitalInputs));
        }
    }
    if (p.kind == RouteKind::MOVE && p.observer) {
        if (!index--)
            // What the other node reported while this one moved: recorded, never judged. moved is any
            // cycle with 606C nonzero, 2100 running or a 6064 other than the check's.
            return put(out, size,
                       "TRIAL_OBSERVER node=%u checked=%u passed=%u why=%s cycles=%u stopped=%u moved=%u pmin=%ld "
                       "pmax=%ld vmax=%ld or2100=%04x emcy=%u edata=%02x%02x%02x%02x%02x%02x%02x%02x\n",
                       unsigned(p.observer), unsigned(r.observerChecked), unsigned(r.observerPassed),
                       r.observerWhy, unsigned(r.observerCycles), unsigned(r.observerStopped),
                       unsigned(r.observerMoved), static_cast<long>(r.observerMinimum),
                       static_cast<long>(r.observerMaximum), static_cast<long>(r.observerVelocity),
                       unsigned(r.observerMonitors), unsigned(r.observerEmcy), unsigned(r.observerEmcyData[0]),
                       unsigned(r.observerEmcyData[1]), unsigned(r.observerEmcyData[2]),
                       unsigned(r.observerEmcyData[3]), unsigned(r.observerEmcyData[4]),
                       unsigned(r.observerEmcyData[5]), unsigned(r.observerEmcyData[6]),
                       unsigned(r.observerEmcyData[7]));
        if (index < 2) {
            const RouteSnapshot& s = index ? r.observerLast : r.observerCheck;
            return put(out, size,
                       "%s passed=%u blocks=%02x 1001=%02x 603f=%04x 2100=%04x 6041=%04x 6061=%02x 6064=%ld "
                       "606c=%ld\n",
                       index ? "TRIAL_OBSERVER_LAST" : "TRIAL_OBSERVER_CHECK",
                       unsigned(index ? 1 : r.observerPassed), unsigned(s.blocks), unsigned(s.errorRegister),
                       unsigned(s.errorCode), unsigned(s.monitor), unsigned(s.statusword), unsigned(s.mode),
                       static_cast<long>(s.position), static_cast<long>(s.velocity));
        }
        index -= 2;
        if (!index--) {
            // Both nodes' copied RX frames and those dispatch did not accept, and the interface's own
            // counters at admission and terminal: a dropped frame has no node.
            const unsigned first = p.node < p.observer ? p.node : p.observer;
            const unsigned second = p.node < p.observer ? p.observer : p.node;
            const unsigned one = slotFor(first), two = slotFor(second);
            if (one >= BENCH_ROUTE_SLOTS || two >= BENCH_ROUTE_SLOTS) return false;
            char ids[20] = {};
            if (first != 1 || second != 2) put(ids, sizeof ids, " n1=%u n2=%u", first, second);
            return put(out, size,
                       "TRIAL_NODES gap=%llu n1rx=%u n1unmatched=%u n2rx=%u n2unmatched=%u dropped0=%lu dropped1=%lu "
                       "unmatched0=%lu unmatched1=%lu lost0=%lu lost1=%lu%s\n",
                       static_cast<unsigned long long>(r.maxServiceGapUs), unsigned(r.nodeRx[one]),
                       unsigned(r.nodeUnmatched[one]), unsigned(r.nodeRx[two]), unsigned(r.nodeUnmatched[two]),
                       static_cast<unsigned long>(r.droppedBefore), static_cast<unsigned long>(r.droppedAfter),
                       static_cast<unsigned long>(r.unmatchedBefore), static_cast<unsigned long>(r.unmatchedAfter),
                       static_cast<unsigned long>(r.lostBefore), static_cast<unsigned long>(r.lostAfter), ids);
        }
    }
    if (r.clearRequested) {
        const L::ActionContext& c = axis().clearAction();
        if (!index--)
            return put(out, size,
                       "TRIAL_CLEAR own=%u kind=%u state=%u outcome=%u exec=%u completion=%u uncertain=%u "
                       "effects=%u one=%u coords=%u final=%u observations=%lu op=%lu blocked=%u method=%u\n",
                       unsigned(c.state != M::ActionState::EMPTY && c.startedUs >= r.actionRequestedUs),
                       unsigned(c.actionKind), unsigned(c.state), unsigned(c.outcome), unsigned(c.execution),
                       unsigned(c.completion), unsigned(c.uncertain), unsigned(c.effectsPossible),
                       unsigned(c.valueOneMayRemain), unsigned(c.coordinatesInvalidated),
                       unsigned(c.finalErrorRead), static_cast<unsigned long>(c.observations),
                       static_cast<unsigned long>(c.operation), unsigned(axis().clearBlocked()),
                       unsigned(c.clearMethod)); // The library's AlarmClearMethod, 0 2301, 1 6040 bit 7.
        if (index < 3) {
            // Each write's terminal by slot: alarm 1 then 0 in slots 0 and 1, counter 0, 1, 0.
            const unsigned w = index;
            const C::SdoCompletion& h = c.commandHistory[w];
            const bool held = (c.commandEvidenceMask >> w) & 1u;
            return put(out, size,
                       "TRIAL_CLEAR_STEP slot=%u present=%u object=%04x:%02x value=%04x outcome=%u ack=%u "
                       "possible=%u uncertain=%u\n",
                       w, unsigned(held), unsigned(held ? h.transfer.index : 0), unsigned(held ? h.transfer.subindex : 0),
                       held ? unsigned(h.transfer.data[0] | unsigned(h.transfer.data[1]) << 8) : 0u,
                       unsigned(held ? unsigned(h.outcome) : 255u), unsigned(held && h.protocolAcknowledged),
                       unsigned(held && h.effectPossible), unsigned(held && h.effectUncertain));
        }
        index -= 3;
        if (!index--) {
            const L::AlarmIncident& a = c.incident;
            return put(out, size,
                       "TRIAL_INCIDENT present=%u 1001=%02x 603f=%04x count=%u 2100=%04x 2101=%04x 2102=%04x "
                       "6041=%04x 6061=%02x\n",
                       unsigned(a.present), unsigned(a.errorRegister), unsigned(a.errorCode), unsigned(a.errorCount),
                       unsigned(a.monitor), unsigned(a.logicalInputs), unsigned(a.logicalOutputs),
                       unsigned(a.statusword), unsigned(a.modeRaw));
        }
        if (!index--)
            return put(out, size, "TRIAL_BASELINE present=%u 6064=%ld 606c=%ld\n", unsigned(c.baseline.present),
                       static_cast<long>(c.baseline.startPosition), static_cast<long>(c.baseline.startVelocity));
        if (!index--) {
            // Selected by its block, which reads 0 (ERRORS) with no fields when unused.
            const L::StateObservation& x = c.extraObservation;
            return put(out, size, "TRIAL_EXTRA block=%u fields=%u 1001=%02x 603f=%04x 6064=%ld 606c=%ld\n",
                       unsigned(x.block), unsigned(x.fieldCount), unsigned(x.errorRegister), unsigned(x.errorCode),
                       static_cast<long>(x.actualPosition), static_cast<long>(x.actualVelocity));
        }
    }
    if (r.modeRequested && !index--) {
        // The session's mode select, raw: its start (1 NOT_ENABLED, 2 POWER_UP), the requested and start
        // 6061, its outcome, the one 6060 write's terminal (wout 255 when none is held) and acknowledgement,
        // the admission report (s0, m0, p0) and the last cycle (s1, m1, mode, p1, v1).
        const L::ActionContext& c = axis().clearAction();
        const L::ModeSelectRecord& m = c.modeSelect;
        const bool held = (c.commandEvidenceMask & 1u) != 0;
        return put(out, size,
                   "TRIAL_MODE own=%u start=%u requested=%u from=%u state=%u outcome=%u exec=%u completion=%u "
                   "uncertain=%u effects=%u observations=%lu op=%lu wout=%u ack=%u s0=%04x m0=%04x p0=%ld s1=%04x "
                   "m1=%04x mode=%u p1=%ld v1=%ld\n",
                   unsigned(c.state != M::ActionState::EMPTY && c.startedUs >= r.actionRequestedUs),
                   unsigned(m.start), unsigned(m.requestedModeRaw), unsigned(m.startModeRaw), unsigned(c.state),
                   unsigned(c.outcome), unsigned(c.execution), unsigned(c.completion), unsigned(c.uncertain),
                   unsigned(c.effectsPossible), static_cast<unsigned long>(c.observations),
                   static_cast<unsigned long>(c.operation),
                   held ? unsigned(c.commandHistory[0].outcome) : 255u,
                   unsigned(held && c.commandHistory[0].protocolAcknowledged), unsigned(m.startStatusword),
                   unsigned(m.startMonitor), static_cast<long>(m.startPosition),
                   unsigned(c.statusObservation.statusword), unsigned(c.monitorObservation.monitor),
                   unsigned(c.statusObservation.modeRaw), static_cast<long>(c.extraObservation.actualPosition),
                   static_cast<long>(c.extraObservation.actualVelocity));
    }
    if (p.kind == RouteKind::HOME) {
        if (!index--) {
            // The input mapping requestHome was given, raw: 2400:00, 2400:01 and DI0..DI6's functions.
            const uint16_t* f = r.ioFunctions[0];
            return put(out, size,
                       "TRIAL_IO which=0 present=%u entries=%u polarity=%04x di0=%04x di1=%04x di2=%04x di3=%04x "
                       "di4=%04x di5=%04x di6=%04x\n",
                       unsigned(r.groupPresent[0]), unsigned(r.ioEntries[0]), unsigned(r.ioPolarity[0]),
                       unsigned(f[0]), unsigned(f[1]), unsigned(f[2]), unsigned(f[3]), unsigned(f[4]), unsigned(f[5]),
                       unsigned(f[6]));
        }
        if (!index--)
            // gate=0: this route never opens HomeEvidence. 2101 from the full read; 2200 and 2201 raw.
            return put(out, size,
                       "TRIAL_HOME method=%u gate=0 identity=%u io=%u state=%u driver=%u 2101=%04x 2200=%04x "
                       "2201=%04x admitted=%u\n",
                       unsigned(p.method), unsigned(r.homeIdentity), unsigned(r.groupPresent[0]),
                       unsigned((r.last.blocks & FULL) == FULL), unsigned(r.homeDriverPresent),
                       unsigned(r.last.logicalInputs), unsigned(r.homeDirection), unsigned(r.homeSubdivision),
                       unsigned(r.homeAdmitted));
    }
    if (isVelocity(p.kind)) {
        if (!index--) {
            // The host's record as the firmware received it, and what this route adds: the experiment
            // gate (2, ATTENDED_EXPERIMENT), no start or stop qualification, the line's rpm as the whole
            // forward range, no reverse qualification (reverse=0) and no mode change, the line's range
            // probe and its reverse probe (protocol 12), with which the line's rpm is the reverse range
            // too. Never a firmware default.
            const L::MoveFirmware& f = p.firmware;
            return put(out, size,
                       "TRIAL_VELOCITY_EVIDENCE record=%lu layout=%u gate=%u start=0 stop=0 kind=%u max=%lu "
                       "reverse=0 modeChange=0 dt=%08lx hw=%04x sw=%04x vid=%08lx pc=%08lx rev=%08lx mc=%04x "
                       "fc=%04x probe=%u reverseProbe=%u\n",
                       static_cast<unsigned long>(p.record), unsigned(p.layout), unsigned(velocityGate(p)),
                       unsigned(p.stopKind),
                       static_cast<unsigned long>(p.kind == RouteKind::VELOCITY_CHANGE && p.newPositiveRpm > p.rpm
                                                      ? p.newPositiveRpm : p.rpm),
                       static_cast<unsigned long>(f.deviceType), unsigned(f.hardwareVersion),
                       unsigned(f.softwareVersion), static_cast<unsigned long>(f.vendorId),
                       static_cast<unsigned long>(f.productCode), static_cast<unsigned long>(f.revision),
                       unsigned(f.modelCode), unsigned(f.firmwareCode), unsigned(p.rangeProbe),
                       unsigned(p.reverse));
        }
        if (r.velocityRequested) {
            const L::VelocityContext& v = axis().velocityAction();
            if (!index--)
                return put(out, size,
                           "TRIAL_VELOCITY own=%u state=%u phase=%u outcome=%u first=%u int=%u setup=%u exec=%u "
                           "completion=%u stop=%u sexec=%u uncertain=%u effects=%u needs=%u fenced=%u running=%u "
                           "cycles=%lu polls=%lu op=%lu sop=%lu rpm=%ld code=%u detail=%ld\n",
                           unsigned(v.state != M::ActionState::EMPTY && v.startedUs >= r.velocityRequestedUs),
                           unsigned(v.state), unsigned(v.phase), unsigned(v.outcome), unsigned(v.firstFailure),
                           unsigned(v.interruption), unsigned(v.setup), unsigned(v.execution),
                           unsigned(v.completion), unsigned(v.stopOutcome), unsigned(v.stopExecution),
                           unsigned(v.uncertain), unsigned(v.effectsPossible), unsigned(v.needsStop),
                           unsigned(axis().velocityNeedsStop()), unsigned(v.runningObserved),
                           static_cast<unsigned long>(v.observations), static_cast<unsigned long>(v.runningPolls),
                           static_cast<unsigned long>(v.operation), static_cast<unsigned long>(v.stopOperation),
                           static_cast<long>(v.rate.effectiveNative), unsigned(v.status.code),
                           static_cast<long>(v.status.detail));
            if (!index--)
                // The preparation-anchored timeline: due is started plus the duration, never restarted.
                return put(out, size,
                           "TRIAL_VELOCITY_TIME started=%llu due=%llu deadline=%llu stopAt=%llu serviced=%llu "
                           "smask=%x cmask=%x\n",
                           static_cast<unsigned long long>(v.startedUs), static_cast<unsigned long long>(v.stopDueUs),
                           static_cast<unsigned long long>(v.deadlineUs),
                           static_cast<unsigned long long>(v.stopRequestedUs),
                           static_cast<unsigned long long>(v.servicedUs), unsigned(v.setupEvidenceMask),
                           unsigned(v.commandEvidenceMask));
            if (!index--) {
                // The enable report window as the run used it, and word 15's acknowledgement time (0 while
                // none): with which=3 and which=4 below it brackets the time to the enable report.
                const bool acknowledged = (v.commandEvidenceMask & 4u) &&
                                          v.commandHistory[2].outcome == C::SdoOutcome::SUCCESS;
                return put(out, size,
                           "TRIAL_VELOCITY_WINDOW window=%llu spacing=%llu cycles=%lu pending=%lu ack=%llu\n",
                           static_cast<unsigned long long>(v.options.enableWindowUs),
                           static_cast<unsigned long long>(v.options.enableSpacingUs),
                           static_cast<unsigned long>(v.options.enableWindowUs
                                                          ? v.options.enableWindowUs / v.options.enableSpacingUs
                                                          : 0),
                           static_cast<unsigned long>(v.enablePending),
                           static_cast<unsigned long long>(acknowledged ? v.commandHistory[2].completedUs : 0));
            }
            if (index < VELOCITY_SAMPLES) {
                const L::VelocitySample* const samples[VELOCITY_SAMPLES] = {&v.admission, &v.latest, &v.pendingFirst,
                                                                            &v.pendingLast, &v.enableReport};
                const L::VelocitySample& s = *samples[index];
                return put(out, size,
                           "TRIAL_VELOCITY_SAMPLE which=%u present=%u cycle=%lu status=%04x monitor=%04x mode=%02x "
                           "position=%ld velocity=%ld lo=%llu hi=%llu\n",
                           index, unsigned(s.present), static_cast<unsigned long>(s.cycle), unsigned(s.statusword),
                           unsigned(s.monitor), unsigned(s.modeRaw), static_cast<long>(s.position),
                           static_cast<long>(s.velocity), static_cast<unsigned long long>(s.earliestUs),
                           static_cast<unsigned long long>(s.latestUs));
            }
            index -= VELOCITY_SAMPLES;
        }
    }
    if (p.kind == RouteKind::VELOCITY_NMT) {
        const NmtVelocityRecord& n = r.velocityNmt;
        if (!index--)
            return put(out, size, "TRIAL_NMT offered=%u phase=%u failure=%u start=%llu stopEnd=%llu preopEnd=%llu resume=%llu due=%llu end=%llu\n",
                unsigned(r.velocityNmtOffered), unsigned(n.phase), unsigned(n.failure),
                static_cast<unsigned long long>(n.startedUs), static_cast<unsigned long long>(n.stopEndUs),
                static_cast<unsigned long long>(n.preopEndUs), static_cast<unsigned long long>(n.resumeUs),
                static_cast<unsigned long long>(n.stopDueUs), static_cast<unsigned long long>(n.deadlineUs));
        if (index < 2) {
            const C::NmtCompletion& c = n.result[index];
            return put(out, size, "TRIAL_NMT_STEP which=%u attempted=%u terminal=%u outcome=%u possible=%u confirmed=%u request=%lu deadline=%llu completed=%llu observed=%llu\n",
                index, unsigned(n.attempted[index]), unsigned(n.terminal[index]), unsigned(c.outcome),
                unsigned(c.transmissionPossible), unsigned(c.transmissionConfirmed),
                static_cast<unsigned long>(c.transfer.request), static_cast<unsigned long long>(c.transfer.deadlineUs),
                static_cast<unsigned long long>(c.completedUs), static_cast<unsigned long long>(index ? n.preoperationalUs : n.stoppedUs));
        }
        index -= 2;
        if (index < 2) {
            const L::VelocitySample& a = index ? n.after : n.before;
            return put(out, size, "TRIAL_NMT_SAMPLE which=%u present=%u cycle=%lu status=%04x monitor=%04x mode=%02x position=%ld velocity=%ld lo=%llu hi=%llu\n",
                index, unsigned(a.present), static_cast<unsigned long>(a.cycle), unsigned(a.statusword), unsigned(a.monitor),
                unsigned(a.modeRaw), static_cast<long>(a.position), static_cast<long>(a.velocity),
                static_cast<unsigned long long>(a.earliestUs), static_cast<unsigned long long>(a.latestUs));
        }
        index -= 2;
    }
    if (p.kind == RouteKind::VELOCITY_CHANGE && !index--) {
        const L::VelocityContext& run = axis().velocityAction();
        const bool own = r.velocityRequested && run.startedUs >= r.velocityRequestedUs;
        const L::VelocityChange& change = run.change;
        return put(out, size, "TRIAL_VELOCITY_CHANGE rpm=%lu after=%lu attempted=%u admitted=%u present=%u "
                   "terminal=%u exec=%u possible=%u uncertain=%u failure=%u\n",
                   static_cast<unsigned long>(p.newPositiveRpm), static_cast<unsigned long>(p.changeAfterMs),
                   unsigned(r.velocityChangeAttempted), unsigned(r.velocityChangeAccepted), unsigned(own && change.present),
                   unsigned(own && change.serviceEvidencePresent), unsigned(own ? change.execution : M::ActionExecution::NOT_TRANSMITTED),
                   unsigned(own && change.effectsPossible), unsigned(own && change.uncertain),
                   unsigned(own ? change.firstFailure : M::ActionOutcome::NONE));
    }
    if (p.kind == RouteKind::POSITION_CHANGE && !index--)
        return put(out, size, "TRIAL_CHANGE possible=%u started=%u writes=%u due=%llu end=%llu\n",
                   unsigned(r.changeTriggerPossible), unsigned(r.changeStarted), unsigned(r.changeWrites),
                   static_cast<unsigned long long>(r.changeStopDueUs), static_cast<unsigned long long>(r.changeStopEndUs));
    if (p.kind == RouteKind::MOVE && !index--) {
        // The host's measurement record as the firmware received it; never a firmware default.
        const L::MoveFirmware& f = p.firmware;
        return put(out, size,
                   "TRIAL_EVIDENCE record=%lu as=%u am=%04x av=%04x cs=%u cm=%04x cv=%04x rule=%u dt=%08lx hw=%04x "
                   "sw=%04x vid=%08lx pc=%08lx rev=%08lx mc=%04x fc=%04x rb=%u\n",
                   static_cast<unsigned long>(p.record), unsigned(p.acceptSource), unsigned(p.acceptMask),
                   unsigned(p.acceptValue), unsigned(p.completeSource), unsigned(p.completeMask),
                   unsigned(p.completeValue), unsigned(p.rule), static_cast<unsigned long>(f.deviceType),
                   unsigned(f.hardwareVersion), unsigned(f.softwareVersion), static_cast<unsigned long>(f.vendorId),
                   static_cast<unsigned long>(f.productCode), static_cast<unsigned long>(f.revision),
                   unsigned(f.modelCode), unsigned(f.firmwareCode), unsigned(p.relativeBase));
    }
    if (p.kind == RouteKind::MOVE && r.moveRequested) {
        const L::MoveContext& m = axis().moveAction();
        if (!index--)
            return put(out, size,
                       "TRIAL_MOVE own=%u state=%u phase=%u phases=%02x outcome=%u int=%u setup=%u exec=%u "
                       "completion=%u rearm=%u uncertain=%u readUnc=%u effects=%u cycles=%lu op=%lu target=%ld "
                       "mask=%x ev=%x trigger=%u rearmed=%u fenced=%u code=%u detail=%ld\n",
                       unsigned(m.state != M::ActionState::EMPTY && m.startedUs >= r.moveRequestedUs),
                       unsigned(m.state), unsigned(m.phase), unsigned(r.movePhases), unsigned(m.outcome),
                       unsigned(m.interruption), unsigned(m.setup), unsigned(m.execution), unsigned(m.completion),
                       unsigned(m.rearm), unsigned(m.uncertain), unsigned(m.readUncertain),
                       unsigned(m.effectsPossible), static_cast<unsigned long>(m.observations),
                       static_cast<unsigned long>(m.operation), static_cast<long>(m.parameters.targetNative),
                       unsigned(m.setupMask), unsigned(m.setupEvidenceMask), unsigned(m.triggerPresent),
                       unsigned(m.rearmPresent), unsigned(axis().moveFenced()), unsigned(m.status.code),
                       static_cast<long>(m.status.detail));
        if (index < MOVE_SAMPLES) {
            // Raw kept samples only: which cycle reported what under the host's masks is the move's.
            const L::MoveSample* const samples[] = {&m.admission, &m.latest, &m.acceptance, &m.absence,
                                                    &m.completed};
            const L::MoveSample& s = *samples[index];
            return put(out, size,
                       "TRIAL_MOVE_SAMPLE which=%u present=%u cycle=%lu status=%04x monitor=%04x mode=%02x "
                       "feedback=%u position=%ld velocity=%ld lo=%llu hi=%llu\n",
                       index, unsigned(s.present), static_cast<unsigned long>(s.cycle), unsigned(s.statusword),
                       unsigned(s.monitor), unsigned(s.modeRaw), unsigned(s.feedback), static_cast<long>(s.position),
                       static_cast<long>(s.velocity), static_cast<unsigned long long>(s.earliestUs),
                       static_cast<unsigned long long>(s.latestUs));
        }
        index -= MOVE_SAMPLES;
    }
    if (r.enableRequested || r.velocityRequested) {
        const uint32_t parent = r.enableRequested ? axis().enableAction().operation : axis().velocityAction().operation;
        const auto& saved = axis().wordSevenGuard();
        const WordSevenGuard guard = saved.enableOperation == parent ? saved : WordSevenGuard();
        const auto& release = axis().clearAction();
        const auto signal = r.enableRequested ? axis().enableAction().enableFault : axis().velocityAction().enableFault;
        const bool own = guard.releaseOperation && release.operation == guard.releaseOperation;
        if (!index--)
            return put(out, size, "TRIAL_GUARD state=%u enableOp=%lu releaseOp=%lu code=%u detail=%ld "
                       "releaseOutcome=%u releaseExec=%u uncertain=%u experiments=%u switchedOn=%u; %s\n",
                       unsigned(guard.state), static_cast<unsigned long>(guard.enableOperation),
                       static_cast<unsigned long>(guard.releaseOperation), unsigned(guard.status.code),
                       static_cast<long>(guard.status.detail), own ? unsigned(release.outcome) : 0u,
                       own ? unsigned(release.execution) : 0u, unsigned(own && release.uncertain),
                       unsigned(p.guardExperiments), unsigned(guard.reportedSwitchedOn), guard.status.msg ? guard.status.msg : "");
        if (!index--)
            return put(out, size, "TRIAL_ENABLE_FAULT signal=%u; %s\n",
                       unsigned(signal), L::enableFaultMessage(signal));
    }
    if (r.enableRequested) {
        const L::ActionContext& c = axis().enableAction();
        if (!index--)
            return put(out, size,
                       "TRIAL_ENABLE own=%u state=%u outcome=%u exec=%u completion=%u uncertain=%u effects=%u "
                       "mask=%02x cursor=%u observations=%lu op=%lu pt=%ld vt=%ld s0=%04x m0=%04x p0=%ld\n",
                       unsigned(c.startedUs >= r.actionRequestedUs), unsigned(c.state), unsigned(c.outcome),
                       unsigned(c.execution), unsigned(c.completion), unsigned(c.uncertain),
                       unsigned(c.effectsPossible), unsigned(c.commandEvidenceMask), unsigned(c.commandCursor),
                       static_cast<unsigned long>(c.observations), static_cast<unsigned long>(c.operation),
                       static_cast<long>(c.enable.positionTarget), static_cast<long>(c.enable.velocityTarget),
                       unsigned(c.enable.startStatusword), unsigned(c.enable.startMonitor),
                       static_cast<long>(c.enable.startPosition));
        if (index < 3) {
            const unsigned w = index;
            const L::EnableStepRecord& s = c.enable.steps[w];
            const C::SdoCompletion& h = c.commandHistory[w];
            const bool held = (c.commandEvidenceMask >> w) & 1u;
            const uint16_t words[] = {6, 7, 15};
            return put(out, size,
                       "TRIAL_ENABLE_STEP word=%u present=%u status=%04x monitor=%04x position=%ld velocity=%ld "
                       "history=%u outcome=%u ack=%u possible=%u uncertain=%u\n",
                       unsigned(words[w]), unsigned(s.present), unsigned(s.statusword), unsigned(s.monitor),
                       static_cast<long>(s.position), static_cast<long>(s.velocity), unsigned(held),
                       unsigned(held ? unsigned(h.outcome) : 255u), unsigned(held && h.protocolAcknowledged),
                       unsigned(held && h.effectPossible), unsigned(held && h.effectUncertain));
        }
        index -= 3;
    }
    if (r.stopRequested || r.velocityRequested) {
        const L::ActionContext& c =
            axis().stopAction(r.stopRequestKind == 1 ? L::StopKind::HALT : L::StopKind::QUICK_STOP);
        if (!index--)
            return put(out, size,
                       "TRIAL_STOP kind=%u path=%u final=%u own=%u state=%u outcome=%u exec=%u completion=%u "
                       "uncertain=%u effects=%u pred=%04x documented=%u basis=%u observations=%lu op=%lu\n",
                       unsigned(r.stopRequestKind), unsigned(r.stopPathRequested), unsigned(axis().stopPath()),
                       unsigned(c.state != M::ActionState::EMPTY && c.startedUs >= r.actionRequestedUs),
                       unsigned(c.state), unsigned(c.outcome), unsigned(c.execution), unsigned(c.completion),
                       unsigned(c.uncertain), unsigned(c.effectsPossible), unsigned(c.predecessorWord),
                       unsigned(c.predecessorDocumented), unsigned(c.predecessorBasis),
                       static_cast<unsigned long>(c.observations), static_cast<unsigned long>(c.operation));
        if (index < 2) {
            const L::BestEffortStop& b = index ? axis().firstBestEffort() : axis().bestEffort();
            return put(out, size,
                       "TRIAL_BEST_EFFORT which=%u own=%u state=%u outcome=%u exec=%u admitted=%u effects=%u "
                       "op=%lu\n",
                       index, unsigned(b.state != M::ActionState::EMPTY && b.startedUs >= r.actionRequestedUs),
                       unsigned(b.state), unsigned(b.outcome), unsigned(b.execution), unsigned(b.admitted),
                       unsigned(b.effectsPossible), static_cast<unsigned long>(b.operation));
        }
    }
    return false;
}
BenchTrialRows BenchRoute::exportRows() const noexcept {
    const RouteRecord& r = *record_;
    BenchTrialRows rows;
    rows.node = r.plan.node;
    rows.trial = r.plan.trial;
    rows.terminalCount = r.terminalCount;
    rows.trafficCount = r.trafficCount;
    const bool sealed = exportTail_ <= ROUTE_TAIL;
    rows.tailCount = sealed ? exportTail_ : r.tailCount;
    rows.tailOverflow = sealed ? exportTailOverflow_ : r.tailOverflow;
    rows.evidenceLost = r.evidenceLost;
    rows.terminals = r.terminals;
    rows.traffic = r.traffic;
    rows.tail = r.tail;
    return rows;
}
namespace {
bool formatRows(const BenchTrialRows& r, unsigned index, char* out, size_t size, bool* lastLine) {
    if (index < r.terminalCount) {
        const RouteTerminal& t = r.terminals[index];
        return put(out, size,
                   "RESULT op=%lu req=%lu oreq=%lu step=%lu object=%04x:%02x dir=%u outcome=%u ack=%u possible=%u "
                   "uncertain=%u abort=%08lx cleanup=%u size=%u data=%02x%02x%02x%02x admitted=%llu "
                   "completed=%llu ne=%lu reason=%u st=%02x node=%u\n",
                   static_cast<unsigned long>(t.operation), static_cast<unsigned long>(t.request),
                   static_cast<unsigned long>(t.ownerRequest), static_cast<unsigned long>(t.step),
                   unsigned(t.index), unsigned(t.subindex), unsigned(t.direction), unsigned(t.outcome),
                   unsigned(t.flags & 1u), unsigned((t.flags >> 1) & 1u), unsigned((t.flags >> 2) & 1u),
                   static_cast<unsigned long>(t.abortCode), unsigned((t.flags >> 3) & 1u), unsigned(t.size),
                   unsigned(t.data[0]), unsigned(t.data[1]), unsigned(t.data[2]), unsigned(t.data[3]),
                   static_cast<unsigned long long>(t.admittedUs), static_cast<unsigned long long>(t.completedUs),
                   static_cast<unsigned long>(t.nodeGeneration), unsigned(t.reason), unsigned(t.stages),
                   unsigned(t.node));
    }
    index -= r.terminalCount;
    const bool tail = index >= r.trafficCount;
    if (tail)
        index -= r.trafficCount;
    if (tail && index >= r.tailCount) {
        if (index != r.tailCount)
            return false;
        const bool formatted = put(out, size, "END trial terminals=%u traffic=%u tail=%u tailLost=%u lost=%u node=%u trial=%lu; r=release\n",
                   unsigned(r.terminalCount), unsigned(r.trafficCount), unsigned(r.tailCount),
                   unsigned(r.tailOverflow), unsigned(r.evidenceLost), unsigned(r.node),
                   static_cast<unsigned long>(r.trial));
        if (lastLine)
            *lastLine = formatted && size > 10 && std::strncmp(out, "END trial ", 10) == 0;
        return formatted;
    }
    const RouteTraffic& t = tail ? r.tail[index] : r.traffic[index];
    const char* label = tail ? "TAIL" : "TRAFFIC";
    char suffix[48];
    const DiagnosticKind kind = static_cast<DiagnosticKind>(t.kind);
    if (kind == DiagnosticKind::CONTROLLER)
        put(suffix, sizeof suffix, " ctrl=%u", unsigned(t.state));
    else if (kind == DiagnosticKind::RECOVERY)
        put(suffix, sizeof suffix, " rec=%u causes=%x", unsigned(t.state), unsigned(t.causes));
    else if (kind == DiagnosticKind::RESYNC)
        put(suffix, sizeof suffix, " rs=%u ch=%u", unsigned(t.state), unsigned(t.txChannel));
    else if (kind == DiagnosticKind::LISTENER)
        put(suffix, sizeof suffix, " nl=%u", unsigned(t.state));
    else if (kind == DiagnosticKind::TX || kind == DiagnosticKind::TX_REPORT || kind == DiagnosticKind::TX_EXPIRED)
        put(suffix, sizeof suffix, " txk=%u txr=%lu txf=%lu txc=%u", unsigned(t.txKind),
            static_cast<unsigned long>(t.txRequest), static_cast<unsigned long>(t.txFrame), unsigned(t.txChannel));
    else
        suffix[0] = 0;
    // Only the fields each kind defines, exactly as main.cpp prints owner traffic.
    return put(out, size,
               "%s k=%u p=%llu id=%lx ext=%u rtr=%u dlc=%u data=%02x%02x%02x%02x%02x%02x%02x%02x ok=%u exact=%u "
               "t=%llu bounds=%u lo=%llu hi=%llu epoch=%lu%s\n",
               label, unsigned(t.kind), static_cast<unsigned long long>(t.processedUs),
               static_cast<unsigned long>(t.id), unsigned(t.flags & 1u), unsigned((t.flags >> 1) & 1u),
               unsigned(t.dlc), unsigned(t.data[0]), unsigned(t.data[1]), unsigned(t.data[2]),
               unsigned(t.data[3]), unsigned(t.data[4]), unsigned(t.data[5]), unsigned(t.data[6]),
               unsigned(t.data[7]), unsigned((t.flags >> 2) & 1u), unsigned((t.flags >> 3) & 1u),
               static_cast<unsigned long long>(t.receivedUs), unsigned((t.flags >> 4) & 1u),
               static_cast<unsigned long long>(t.earliestUs), static_cast<unsigned long long>(t.latestUs),
               static_cast<unsigned long>(t.epoch), suffix);
}
}
bool BenchRoute::formatLine(unsigned cursor, char* out, size_t size, bool* lastLine) const noexcept {
    if (lastLine)
        *lastLine = false;
    if (!occupied_ || !record_->terminal || !out || !size)
        return false;
    const RouteRecord& r = *record_;
    const unsigned summaries = summaryCount();
    const auto rows = exportRows();
    if (cursor == 0)
        return put(out, size,
                   "TRIAL id=%lu node=%u route=%s failure=%u why=%s lost=%u terminals=%u traffic=%u tail=%u "
                   "tailLost=%u summaries=%u step=%u cycles=%u motion=%u case=%u unsettled=%u gap=%llu "
                   "lossCancel=%u\n",
                   static_cast<unsigned long>(r.plan.trial), unsigned(r.plan.node), routeName(r.plan.kind),
                   unsigned(r.failure), r.why, unsigned(r.evidenceLost), unsigned(r.terminalCount),
                   rows.trafficCount, rows.tailCount, unsigned(rows.tailOverflow), summaries,
                   unsigned(r.step), unsigned(r.cycles), unsigned(r.motionTotal), unsigned(r.caseCount),
                   unsigned(r.unsettled), static_cast<unsigned long long>(r.maxServiceGapUs),
                   unsigned(r.lossCancel));
    unsigned index = cursor - 1;
    if (index < frozenSummaries_) {
        const char* text = frozenText();
        for (unsigned i = 0; i < index; ++i) text += std::strlen(text) + 1;
        return put(out, size, "%s", text);
    }
    if (index < summaries) return formatSummary(index, out, size);
    index -= summaries;
    return formatRows(rows, index, out, size, lastLine);
}
const char* BenchRoute::frozenText() const noexcept {
    return summaryStorage_ ? summaryStorage_ : reinterpret_cast<const char*>(record_->traffic + record_->trafficCount);
}
void BenchRoute::freezeSummary() noexcept {
    const unsigned count = summaryCount();
    if (frozenSummaries_ >= count) return;
    // The executing route stops writing ordinary traffic at terminal. Its unused suffix can hold
    // summary bytes while late diagnostics continue in the independent tail array.
    const size_t room = sizeof(record_->traffic) - sizeof(RouteTraffic) * record_->trafficCount;
    if (frozenBytes_ >= room) return;
    char* buffer = reinterpret_cast<char*>(record_->traffic + record_->trafficCount);
    char line[256];
    if (!formatSummary(frozenSummaries_, line, sizeof line)) return;
    const size_t n = std::strlen(line) + 1;
    if (n > room - frozenBytes_) return;
    std::memcpy(buffer + frozenBytes_, line, n);
    frozenBytes_ += n;
    ++frozenSummaries_;
}
bool BenchRoute::sealExport(unsigned node, uint32_t trial, const BenchAllocator& allocator) noexcept {
    const auto* r = record();
    if (!r || !r->terminal || r->plan.node != node || r->plan.trial != trial) return false;
    if (exportTail_ <= ROUTE_TAIL) return true;
    const unsigned count = summaryCount();
    while (frozenSummaries_ < count) {
        const unsigned before = frozenSummaries_;
        freezeSummary();
        if (frozenSummaries_ == before) break;
    }
    if (frozenSummaries_ < count) {
        // A traffic-saturated record can still be exported. Allocate only the formatted summaries.
        if (!allocator.allocate || !allocator.release) return false;
        size_t bytes = frozenBytes_;
        char line[256];
        for (unsigned i = frozenSummaries_; i < count; ++i) {
            if (!formatSummary(i, line, sizeof line)) return false;
            bytes += std::strlen(line) + 1;
        }
        auto* storage = static_cast<char*>(allocator.allocate(allocator.context, alignof(RouteTraffic), bytes));
        if (!storage) return false;
        std::memcpy(storage, frozenText(), frozenBytes_);
        size_t used = frozenBytes_;
        for (unsigned i = frozenSummaries_; i < count; ++i) {
            if (!formatSummary(i, line, sizeof line) || std::strlen(line) + 1 > bytes - used) {
                allocator.release(allocator.context, storage);
                return false;
            }
            const size_t n = std::strlen(line) + 1;
            std::memcpy(storage + used, line, n);
            used += n;
        }
        summaryStorage_ = storage;
        summaryAllocator_ = allocator;
        frozenBytes_ = used;
        frozenSummaries_ = count;
    }
    exportTail_ = r->tailCount;
    exportTailOverflow_ = r->tailOverflow;
    return true;
}
bool BenchRoute::archive(BenchTrialArchive& out, const BenchAllocator& allocator) noexcept {
    const RouteRecord* r = record();
    if (!r || !r->terminal || r->unsettled || out.memory || !allocator.allocate || !allocator.release ||
        frozenSummaries_ != summaryCount()) return false;
    char header[256];
    if (!formatLine(0, header, sizeof header)) return false;
    const size_t headerBytes = std::strlen(header) + 1;
    const size_t termBytes = r->terminalCount * sizeof(RouteTerminal);
    auto rows = exportRows();
    const size_t trafficBytes = (rows.trafficCount + rows.tailCount) * sizeof(RouteTraffic);
    const size_t bytes = trafficBytes + termBytes + headerBytes + frozenBytes_;
    void* memory = allocator.allocate(allocator.context, alignof(RouteTraffic), bytes);
    if (!memory) return false;
    static_assert(alignof(RouteTraffic) >= alignof(RouteTerminal), "archive alignment");
    RouteTraffic* traffic = static_cast<RouteTraffic*>(memory);
    RouteTraffic* tail = traffic + r->trafficCount;
    RouteTerminal* terminals = reinterpret_cast<RouteTerminal*>(tail + rows.tailCount);
    for (unsigned i = 0; i < r->trafficCount; ++i) new (traffic + i) RouteTraffic(r->traffic[i]);
    for (unsigned i = 0; i < rows.tailCount; ++i) new (tail + i) RouteTraffic(r->tail[i]);
    for (unsigned i = 0; i < r->terminalCount; ++i) new (terminals + i) RouteTerminal(r->terminals[i]);
    char* prefix = reinterpret_cast<char*>(terminals + r->terminalCount);
    std::memcpy(prefix, header, headerBytes);
    std::memcpy(prefix + headerBytes, frozenText(), frozenBytes_);
    if (!release()) {
        allocator.release(allocator.context, memory);
        return false;
    }
    out.rows = rows;
    out.rows.traffic = traffic;
    out.rows.tail = tail;
    out.rows.terminals = terminals;
    out.prefix = prefix;
    out.prefixCount = frozenSummaries_ + 1;
    out.bytes = bytes;
    out.memory = memory;
    return true;
}
bool BenchTrialArchive::formatLine(unsigned cursor, char* out, size_t size, bool* last) const noexcept {
    if (last) *last = false;
    if (!memory || !out || !size) return false;
    if (cursor >= prefixCount) return formatRows(rows, cursor - prefixCount, out, size, last);
    const char* line = prefix;
    for (unsigned i = 0; i < cursor; ++i) line += std::strlen(line) + 1;
    const size_t n = std::strlen(line) + 1;
    if (n > size) return false;
    std::memcpy(out, line, n);
    return true;
}
void BenchTrialArchive::release(const BenchAllocator& allocator) noexcept {
    if (!memory || !allocator.release) return;
    allocator.release(allocator.context, memory);
    *this = BenchTrialArchive();
}
bool BenchRoute::rowIdle(unsigned slot) const noexcept {
    const auto* row = firmware_.nodes().entry(slot);
    if (!row) return true;
    if (record() && (record_->plan.node == row->nodeId || record_->plan.observer == row->nodeId ||
        record_->pairedNode == row->nodeId)) return false;
    const auto* session = sessions_[slot];
    return inputRecoveryNode_ != row->nodeId && (!session || (!session->busy() && !session->moveFenced() &&
            !session->velocityNeedsStop() && !session->homeNeedsStop() && !session->faultBlocked()));
}
} // namespace MotorControlCANExample
