/** @file Reads.h
 * @brief Finite raw Lichuan reads with checked current publication and no I/O.
 * Source applicability, interpretation and read effects remain independent.
 * Uploads carry UNQUALIFIED effects, or ACCEPTED_UNQUALIFIED for the owner's DEC-1
 * list, whose effects also stay unknown. UNQUALIFIED uploads require an already
 * usable service/channel. Nothing is inferred from a read-only flag.
 * Contexts/results own all bytes; one cooperative caller serializes mutation.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <MotorControlCAN/Timing.h>
#include <MotorControlCAN/ActionOperation.h>
#include <MotorControlCAN/ReadOperation.h>
#include <MotorControlCAN/canopen/PdoState.h>
#include <MotorControlCAN/profiles/lichuan_c/Objects.h>

namespace MotorControlCAN {
namespace LICHUAN_C {
/** Fixed capacities: all selected state fields, independently completed blocks. */
enum {
    READ_FIELDS = 15, ///< Maximum fields in one finite operation.
    STATE_BLOCKS = 6  ///< Error, history, monitors, status, feedback and inputs.
};
/** Concrete intent; these are raw reads, not model discovery or motion. */
enum class ReadKind : uint8_t {
    PROBE,              ///< Single 1000 upload, on the accepted read list; effect stays unknown.
    IDENTITY,           ///< Nine identity fields; no absent 1018:04.
    STATE,              ///< Explicit selected state blocks.
    CONFIG,             ///< Six communication configuration fields, no mutations.
    DRIVER,             ///< Two native driver fields; use DriverSettings.h wrappers.
    DRIVER_SOFT_LIMITS, ///< Four raw limit fields, without frame/enforcement inference.
    DRIVER_MOTION_PARAMETERS, ///< Three native speed/ramp fields, no motion execution.
    IO_INPUT_CONFIGURATION,   ///< Nine input configuration fields, no reassignment.
    IO_OUTPUT_CONFIGURATION,  ///< Four exact-address words, without a resolved output dialect.
    IO_INPUT_FILTERS,         ///< Seven U16 coefficients, not milliseconds.
    IO_OUTPUT_COMMAND,        ///< Three 60FE readback fields, not electrical output evidence.
    CONTROL,                  ///< 2500 loop selector and 2501 raw encoder convention.
    TUNING_CURRENT_HOLDING,   ///< 2502..2507 current/holding words, no inferred ranges.
    TUNING_FILTER_POSITION,   ///< 2508..250D filter/position words, partly unknown units.
    TUNING_LOOP_GAINS,        ///< 250E..2519 documented native loop words.
    TUNING_EDS_GAINS,         ///< 251A..2520 opaque EDS words, no semantic write permission.
    VELOCITY_TARGET,          ///< One raw 60FF word; EDS I32 is not reverse-motion qualification.
    HOMING,                   ///< Six raw homing fields, not motion completion or a home reference.
    COMMUNICATION_NODE,       ///< Stored 2203 selector, never proof of the active node.
    RPDO_COMMUNICATION,       ///< Six raw 1400..1403 fields; explicit pdoNumber selects one record.
    TPDO_COMMUNICATION,       ///< Six raw 1800..1803 fields, not confirmed live routing.
    RPDO_MAPPING,             ///< Five raw 1600..1603 fields, including all inactive slots.
    TPDO_MAPPING,             ///< Five raw 1A00..1A03 fields, not qualified map/sample evidence.
    PERSISTENCE,              ///< One raw 2300 U16 action word; exact one-use upload review required.
    RPDO_COB_ID,              ///< One raw 1400..1403:01 word alone; explicit pdoNumber selects the RPDO.
    TPDO_COB_ID,              ///< One raw 1800..1803:01 word alone, not confirmed live routing.
    POSITION_TARGET,          ///< One signed 607A pulse word. Exact one-use upload review required.
    HALT_OPTION,              ///< One signed 605D code. Exact one-use upload review required.
    ALARM_RESET,              ///< Raw 2301 U16. Exact one-use upload review required.
    POSITION_CLEAR            ///< Raw 2302 U16. Exact one-use upload review required.
};
/** Independent state blocks, each with at most five source fields. */
enum class StateBlock : uint8_t {
    ERRORS,        ///< 1001 and 603F raw errors.
    ERROR_HISTORY, ///< 1003 count and only its active entries, at most four.
    MONITORS,      ///< 2100..2102 raw logical monitor words.
    STATUS,        ///< 6041 raw word and 6061 raw mode byte.
    FEEDBACK,      ///< 6064/606C signed native values, physical scale unknown.
    INPUTS         ///< 60FD raw bits, not the 2101 layout.
};
/** Evidence source, below common motion. */
enum class ReadSource : uint8_t {
    SDO, ///< Qualified service terminal from the sole owner.
    TPDO, ///< Single actual-map observation, rechecked by the ordinary block getter.
    TPDO_DECISION ///< A decision-specific projection of qualified captures on one or more routes.
};
/** Copied current target; defaults are invalid, no device identity is inferred. */
struct ReadTarget {
    CANOPEN::SdoChannel
        channel; ///< Explicit configured channel and complete binding/configuration epochs.
    Generation nodeGeneration = 0; ///< Nonzero lifecycle epoch; reset invalidates getters and work.
};
/** Reply width of 1009 and 100A in a typed identity read. The EDS and measured specimens disagree.
 * Nothing detects this: an application selects it once it has established its fixture.
 */
enum class IdentityWidths : uint8_t {
    DECLARED_U16, ///< EDS U16. A one-byte reply fails as a wrong width.
    MEASURED_U8   ///< One byte, as two CL86-C specimens replied. A two-byte reply fails.
};
/** Reply width of array counts 607D:00, 60FE:00 and 6099:00 in their typed groups.
 * The EDS declares all three RO U8 with default 2. On 2026-11-04 two CL86-C specimens of one firmware
 * identity (1000=00040192, 1009=0C, 100A=20, 1018:01..03=1000/1/0, 2000=0400, 2001=0200)
 * gave a two-byte expedited upload of 0 for 607D:00 and 60FE:00. Both gave the same width and
 * value for 6099:00 on 2026-12-01 (`4B 99 60 00 00 00 00 00`).
 * Nothing detects this: an application selects it once it has established its fixture, and no other
 * object's width changes. Unknown: whether the firmware holds a U16 or pads a U8, what a count of 0
 * means while 607D:01/:02 still answer as I32 (60FE:01/:02, read on both specimens under this
 * option, answer as U32), and every other firmware. The count stays a raw observation, never a
 * discovery bound.
 */
enum class CountWidths : uint8_t {
    DECLARED_U8, ///< EDS U8. A two-byte reply fails as a wrong width.
    MEASURED_U16 ///< Two bytes, as both specimens replied. A one-byte reply fails.
};
/** One host SDO timeout for queue/handoff and then reply, clamped by an earlier operation cutoff. */
struct ReadOptions {
    uint32_t responseTimeoutUs = DEFAULT_RESPONSE_TIMEOUT_US; ///< Nonzero caller policy, not producer heartbeat timing.
    IdentityWidths identityWidths = IdentityWidths::DECLARED_U16; ///< Identity reads only.
    /** DRIVER_SOFT_LIMITS, IO_OUTPUT_COMMAND and HOMING reads only. */
    CountWidths countWidths = CountWidths::DECLARED_U8;
    bool noDeadline = false; ///< State observations of an unbounded move or home use finite service attempts.
    uint8_t pdoNumber = 0; ///< 1..4 for a PDO record read, zero for every other kind; no default map.
};
/** Conservative acquisition interval, never an atomic device snapshot. */
struct ReadWindow {
    uint64_t earliestUs = 0; ///< Earliest service admission or actual qualified PDO capture.
    uint64_t latestUs = 0;   ///< Latest service completion or PDO capture.
    uint64_t skewUs = 0;     ///< latest-earliest, including service duration/queue age.
};
/** Per-field provenance; zero time is valid, no hidden clock is read. */
struct ReadProvenance {
    Binding binding;               ///< Frozen full target/configuration identity.
    Generation nodeGeneration = 0; ///< Lifecycle epoch of service admission or PDO qualification.
    Generation mappingGeneration = 0;    ///< PDO epoch only; zero for an SDO value.
    ReadSource source = ReadSource::SDO; ///< Service interval versus source capture.
    uint16_t cobId = 0;                  ///< Source TPDO wire identifier, zero for an SDO field.
    uint16_t index = 0;                  ///< Native object index.
    uint8_t subindex = 0;                ///< Exact subindex.
    uint64_t earliestUs = 0;   ///< Conservative earliest observation bound; not invented capture.
    uint64_t latestUs = 0;     ///< Latest completion/capture bound.
    uint64_t deliveredUs = 0;  ///< Supplied local consumption time, does not renew age.
    bool acceptedCorrelation = false; ///< SDO correlation rests on an explicitly accepted route-reopening risk.
    bool captureKnown = false; ///< Only true for qualified PDO source capture.
    uint32_t evidenceId = 0;   ///< PDO producer/ingress record, zero for SDO; never a wire tag.
};
/** One native value; RAW representation deliberately has no signed interpretation. */
struct ReadValue {
    ReadDescriptor object = {}; ///< Generated read-owner/type/access facts.
    bool valid = false;         ///< Whole field acquired and checked.
    uint32_t raw = 0;           ///< Entire little-endian source bits.
    ReadProvenance provenance;  ///< Owned acquisition evidence.
};
/** Concrete bounded lifecycle; public history survives failure and invalidation.
 * Callers inspect historical fields directly; checked getters require current
 * evidence. No field is a generic health, position scale or completion state.
 */
struct ReadContext {
    ReadTarget target;               ///< Immutable admission target/epochs.
    uint32_t operation = 0;          ///< Nonzero caller identity, unique while old work may exist.
    ReadKind kind = ReadKind::PROBE; ///< Selected intent.
    ReadSource source = ReadSource::SDO;     ///< Explicit active service or passive source.
    ReadState state = ReadState::EMPTY;      ///< Current finite phase.
    ReadOutcome outcome = ReadOutcome::NONE; ///< Retained terminal result.
    Status status;          ///< Last operation/step result, distinct from advance call status.
    uint64_t startedUs = 0; ///< Supplied preparation microseconds, zero valid.
    uint64_t deadlineUs =
        0; ///< Immutable overall processing-time cutoff; `now >= deadlineUs` expires.
    uint64_t servicedUs = 0;               ///< Last mutation/step preparation time.
    ReadOptions options;                   ///< Copied service budgets.
    uint8_t count = 0;                     ///< Selected bounded field slots, at most READ_FIELDS.
    uint8_t cursor = 0;                    ///< Current slot; equals count at success.
    uint8_t blockMask = 0;                 ///< STATE selection bits, all other kinds zero.
    uint8_t blockStart[STATE_BLOCKS] = {}; ///< First slot per selected block.
    uint8_t blockLength[STATE_BLOCKS] =
        {};                        ///< Source slots; history count determines active subset.
    ReadValue values[READ_FIELDS]; ///< Owned raw values and per-field validity.
    CANOPEN::PdoRoute pdoRoute;    ///< Explicit expected actual-map route for TPDO only.
    CANOPEN::SdoCompletion
        evidence; ///< Last owned terminal, including full unsigned abort/effect evidence.
    bool evidencePresent = false; ///< Makes service terminal meaningful.
    bool uncertain =
        false; ///< Possible effects survive failed unqualified uploads/local withdrawal.
    bool invalidated =
        false; ///< Known lifecycle withdrawal blocks current publication even when deadline wins the outcome.
    /** Set by successful preparation from the selected fields' read effects, TPDO-sourced reads
     * included: REPEATABLE_READ only when every one is ACCEPTED_UNQUALIFIED (DEC-1), the one
     * repeatable effect this profile's ledger records, otherwise NOT_REPEATABLE. No readEffect is
     * changed. classifyRead adds an application's explicit permissions without changing this
     * field. */
    RetryClass retryClass = RetryClass::NOT_REPEATABLE;
};
/** Complete owned work candidate; terminal/passive next calls only set ready=false. */
struct PreparedRead {
    bool ready = false; ///< True means copied SDO work is available, not admitted/transmitted.
    CANOPEN::SdoTransfer
        transfer; ///< Repeated next calls yield the same operation/step; owner prevents replay.
};
/** One application decision to count one named upload as repeatable when classifying a read.
 * It names exactly one object, so a read with two unqualified uploads needs two permissions. It
 * records the application's acceptance, not evidence: the object's readEffect, every yielded
 * upload's SdoReadEffect and every possible effect stay as they were. The library never makes one.
 */
struct RepeatPermission {
    uint16_t index = 0;   ///< Native object index the decision names.
    uint8_t subindex = 0; ///< Exact subindex; no other subindex of the index is covered.
    uint32_t record = 0;  ///< Nonzero identity of the application's retained decision record.
};
/** Most permissions one classifyRead call takes: one for each field a read can hold. */
constexpr unsigned REPEAT_PERMISSIONS = READ_FIELDS;
/** Checked successful minimal presence observation, never model or firmware identification. */
struct ProbeObservation {
    ReadTarget target;         ///< Full frozen route/configuration/node provenance.
    uint32_t deviceType = 0;   ///< Raw 1000 U32; generic values are not unique identity.
    ReadProvenance provenance; ///< Original service observation, not getter time.
    ReadWindow window;         ///< Admission/completion bounds, no fabricated wire capture.
};
/** Raw identity result; values and source scope do not establish a supported model. */
struct IdentityObservation {
    ReadTarget target;            ///< Frozen target, checked against supplied current provenance.
    uint32_t deviceType = 0;      ///< 1000 raw U32.
    uint16_t hardwareVersion = 0; ///< 1009 raw value, not a string or a version.
    uint8_t hardwareVersionWidth = 0; ///< Actual 1009 reply bytes under the selected widths.
    uint16_t softwareVersion = 0;     ///< 100A raw value, not a string or a version.
    uint8_t softwareVersionWidth = 0; ///< Actual 100A reply bytes under the selected widths.
    uint8_t identityEntries = 0;      ///< 1018:00 raw count; never implies absent :04.
    uint32_t vendorId = 0;            ///< 1018:01 raw vendor code.
    uint32_t productCode = 0;         ///< 1018:02 raw product code.
    uint32_t revision = 0;            ///< 1018:03 raw revision.
    uint16_t modelCode = 0;           ///< 2000 raw code, no model-number guessing.
    uint16_t firmwareCode = 0;        ///< 2001 raw code, no firmware applicability inference.
    bool modelMatched = false;        ///< Remains false; Q01 identification evidence is unresolved.
    ReadWindow window;                ///< Aggregate acquisition/skew, not atomic snapshot.
    ReadProvenance fields[9];         ///< Source evidence in the order of fields above.
};
/** Where an identity reference's values come from (prompt 57 identity policy). */
enum class IdentityBasis : uint8_t {
    NONE,       ///< No reference: nothing was compared.
    DOCUMENTED, ///< The EDS DefaultValue entries: documentedIdentity().
    /** A retained read of a specimen: an operation's measured evidence record, or measuredIdentity(). */
    MEASURED
};
/** Identity outcome of the prompt 57 policy, as far as this one profile uses it. The application's
 * declared binding selects the profile and model; the identity read only confirms it and never
 * selects or changes a declaration. This profile takes no candidate set, so the declared model is the
 * only candidate, and CONTRADICTED, which needs another candidate's matching reference, is never
 * produced here. The family promptsets lichuan_c_extensions and lichuan_ds2_canopen extend this same
 * comparison with their model-scoped references and the candidate set. */
enum class IdentityOutcome : uint8_t {
    NONE, ///< No current comparison. A new enable write requires identity.
    /** A MEASURED reference of the declared model matches on 1000, 1018:01, 1018:02 and 2000: the
     * operation's own reference (expectedMatch) or the application's (applicationMatch). It means unique
     * among the supplied references only, not physical proof of the model: the Lichuan DS-C and TL-C
     * EDS files declare the same 1000, 1018:01 and 1018:02 (backlog D18). */
    CONFIRMED,
    /** No MEASURED reference of the declared model matches on those fields. Enable and motion refuse. A
     * match of the documented reference alone stays UNCONFIRMED, with documentedMatch set: every gate of
     * this profile refuses it, because no record was made on such a drive. */
    UNCONFIRMED,
    CONTRADICTED ///< Another candidate's reference matches. Reserved: never produced by this profile.
};
/** One raw identity tuple. The product fields 1000, 1018:01, 1018:02 and 2000 say which product it
 * is: another product is another profile. The firmware fields 1009, 100A, 1018:03 and 2001 say which
 * firmware, and never refuse. Member names equal those of MoveFirmware, VelocityFirmware and
 * HomeFirmware, which keep their own types. No value is decoded into a model or version number. */
struct IdentityValues {
    uint32_t deviceType = 0;      ///< 1000 raw; product field.
    uint16_t hardwareVersion = 0; ///< 1009 raw value; firmware field.
    uint16_t softwareVersion = 0; ///< 100A raw value; firmware field.
    uint32_t vendorId = 0;        ///< 1018:01 raw; product field.
    uint32_t productCode = 0;     ///< 1018:02 raw; product field.
    uint32_t revision = 0;        ///< 1018:03 raw; firmware field.
    uint16_t modelCode = 0;       ///< 2000 raw; product field.
    uint16_t firmwareCode = 0;    ///< 2001 raw; firmware field.
};
/** An application's MEASURED identity reference for its own specimen (prompt 57: when no reference of
 * the declared model matches, the application supplies one; no caller acceptance replaces it). Its
 * product fields admit like the operation's own reference; its firmware fields decide nothing, because
 * the operation's qualification belongs to the firmware its record was made on, so firmwareUnqualified
 * still compares with that record. The library never fills one in. */
struct IdentityReference {
    bool present = false;  ///< False: only the operation's own reference admits.
    IdentityValues values; ///< Raw tuple the application read from its specimen; MEASURED basis.
};
/** One identity comparison. Enable, the position moves, velocity and homing freeze theirs into the
 * context at preparation, so every terminal result carries it; their stops make none. */
struct IdentityCheck {
    /** CONFIRMED when expectedMatch or applicationMatch, otherwise UNCONFIRMED, once a current observation
     * was compared; NONE before. */
    IdentityOutcome outcome = IdentityOutcome::NONE;
    IdentityBasis basis = IdentityBasis::NONE; ///< Basis of expected.
    /** expected's product fields equal observed's. Every gate of this profile requires it or
     * applicationMatch: an operation's measured record names the product it was measured on, so a
     * documented match alone admits nothing (a family may refuse more than the policy with recorded
     * evidence). */
    bool expectedMatch = false;
    /** An application reference was supplied (IdentityReference::present) and its product fields equal
     * observed's. False when none was supplied. */
    bool applicationMatch = false;
    /** documentedIdentity()'s product fields equal observed's. Reported only. False on both measured
     * CL86-C specimens: their 2000 reads 0x0400 where the EDS default is 1. */
    bool documentedMatch = false;
    /** "Firmware unqualified": observed's 1009, 100A, 1018:03 or 2001 differs from expected's. The
     * operation still runs; its qualification belongs to expected's firmware, not to this one. */
    bool firmwareUnqualified = false;
    IdentityValues expected; ///< The reference the operation's qualification was made on.
    IdentityValues observed; ///< The live fields of the compared observation.
    IdentityReference application; ///< The application's reference as supplied; present false for none.
};
/** The documented reference: the DefaultValue entries of LC_StepDriverCAN_V1.1.eds, 1000=0x00040192,
 * 1009=0x2608, 100A=0x0001, 1018:01=0x00001000, 1018:02=0x00000001, 1018:03=0, 2000=0x0001, 2001=0.
 * That EDS is family-unbound and the CL86-C/OL86-C manual (EN86/ZH86 pp15, 17) gives no values; no
 * published table maps 2000 or 2001 codes to models or firmware.
 * @return The values; the same for CL86_C and OL86_C. */
IdentityValues documentedIdentity() noexcept;
/** The measured reference: both CL86-C specimens, one firmware, read since 2026-11-04 under
 * IdentityWidths::MEASURED_U8 (docs/device_conflicts.md Q01): 1000=0x00040192, 1009=0x0C, 100A=0x20,
 * 1018:01=0x00001000, 1018:02=0x00000001, 1018:03=0, 2000=0x0400, 2001=0x0200. Every reviewed record
 * of the regular enable was made on it, so prepareEnable compares with it. No OL86-C identity is
 * documented or measured; an OL86_C binding is compared with the same values.
 * @return The values. */
IdentityValues measuredIdentity() noexcept;
/** Compare one current identity observation with an operation's expected reference and the
 * documented one. A product-field difference from expected makes the outcome UNCONFIRMED, whether or
 * not the documented reference matches (documentedMatch then names it); a firmware-field difference only
 * sets firmwareUnqualified. A field that could not be read leaves no observation: getIdentity publishes
 * only a complete read.
 * @param[out] output Written only on success; must not overlap an input.
 * @param[in] observed Identity from getIdentity; current when its target equals current and its window
 * is ordered and ends no later than nowUs. An older boot, binding or configuration is never current.
 * @param[in] current Actual current route and epochs, as the reservation holds them.
 * @param[in] expected The reference the caller's operation is qualified on.
 * @param[in] basis DOCUMENTED or MEASURED, the basis of expected.
 * @param[in] nowUs Caller time, in the observation's clock domain.
 * @return OK with output written whatever the outcome; INVALID_CONFIG with ReadError::TARGET for an
 * observation that is not current, TIME for a window after nowUs, ARGUMENT for basis NONE or out of
 * range, and OVERLAP, each leaving output unchanged. No I/O; a result is never model detection. */
Status checkIdentity(IdentityCheck& output, const IdentityObservation& observed, const ReadTarget& current,
                     const IdentityValues& expected, IdentityBasis basis, uint64_t nowUs) noexcept;
/** checkIdentity with an application's MEASURED reference beside expected: its product fields also
 * confirm (applicationMatch), and firmwareUnqualified still compares with expected.
 * @param[out] output As checkIdentity's; must not overlap an input.
 * @param[in] observed As checkIdentity's. @param[in] current As checkIdentity's.
 * @param[in] expected As checkIdentity's. @param[in] basis As checkIdentity's.
 * @param[in] application The application's reference; present false behaves as checkIdentity.
 * @param[in] nowUs As checkIdentity's.
 * @return As checkIdentity's, OVERLAP including application. */
Status checkIdentity(IdentityCheck& output, const IdentityObservation& observed, const ReadTarget& current,
                     const IdentityValues& expected, IdentityBasis basis, const IdentityReference& application,
                     uint64_t nowUs) noexcept;
/** One complete state block, independently available after a later block fails.
 * Only fields selected by block are meaningful; raw success does not interpret
 * disputed status bits, mode signedness, I/O assignment or physical scale.
 */
struct StateObservation {
    ReadTarget target;                     ///< Frozen target/epochs.
    StateBlock block = StateBlock::ERRORS; ///< Selects the meaningful fields.
    uint8_t errorRegister = 0;             ///< ERRORS: 1001 U8.
    uint16_t errorCode = 0;                ///< ERRORS: 603F U16, never a clear operation.
    uint8_t errorCount = 0;                ///< ERROR_HISTORY: active entries, 0..4.
    uint32_t errorHistory[4] = {}; ///< ERROR_HISTORY: native error values, no invented clearing.
    uint16_t monitor = 0;          ///< MONITORS: 2100 raw bits, no dialect merging.
    uint16_t logicalInputs = 0;    ///< MONITORS: 2101 raw logical inputs.
    uint16_t logicalOutputs = 0;   ///< MONITORS: 2102 raw logical outputs.
    uint16_t statusword = 0;       ///< STATUS: 6041 raw bits.
    uint8_t modeRaw = 0;        ///< STATUS: 6061 complete byte; high-bit sign remains unresolved.
    int32_t actualPosition = 0; ///< FEEDBACK: signed native 6064, no confirmed physical scale.
    int32_t actualVelocity = 0; ///< FEEDBACK: signed native 606C, no generic unit conversion.
    uint32_t digitalInputs = 0; ///< INPUTS: 60FD raw bits; terminal mapping unresolved.
    bool interpreted = false; ///< Remains false; interpreted dialect/state is separate later work.
    uint8_t fieldCount = 0;   ///< Number of acquired fields in this block, at most five.
    ReadProvenance fields[5]; ///< Per-field evidence; no torn block is published.
    ReadWindow window;        ///< Earliest/latest/skew across this block.
};
/** Six read-only communication observations; no route is adopted automatically. */
struct ConfigObservation {
    ReadTarget target;      ///< Frozen target/epochs.
    uint32_t syncCobId = 0; ///< 1005 raw field, not configured host SYNC.
    uint32_t emcyCobId = 0; ///< 1014 raw field, not permission to switch routing.
    uint16_t producerTimeMs =
        0; ///< 1017 raw value; milliseconds follow CiA 301, not a vendor-wide timing guarantee.
    uint8_t sdoEntries = 0; ///< 1200:00 raw declared count.
    uint32_t clientToServer = 0; ///< 1200:01 raw field, no automatic channel rebind.
    uint32_t serverToClient = 0; ///< 1200:02 raw field, no automatic channel rebind.
    ReadProvenance fields[6];    ///< Per-object evidence in the order above.
    ReadWindow window;           ///< Conservative aggregate interval/skew.
};

/** Prepare the single 1000 upload, on the owner's accepted read list (DEC-1).
 * The upload's effect stays unknown: acceptance is risk acceptance, not evidence.
 * @param[out] output Context, unchanged on failure; no overlap with target/options.
 * @param[in] target Valid explicit CANopen channel and nonzero node epoch.
 * @param[in] operation Nonzero local identity, not a wire transaction identifier.
 * @param[in] nowUs Nonwrapping monotonic preparation microseconds, zero valid.
 * @param[in] deadlineUs Immutable cutoff, strictly after nowUs; `now >= deadlineUs` expires.
 * @param[in] options Bounded per-node service response time in microseconds.
 * @return UNSUPPORTED/READ_EFFECT without work if the ledger stops listing 1000.
 */
Status prepareProbe(ReadContext& output, const ReadTarget& target, uint32_t operation,
                    uint64_t nowUs, uint64_t deadlineUs, const ReadOptions& options) noexcept;
/** Check successful minimal PROBE evidence from the ordinary read lifecycle.
 * @param[in] context Completed PROBE context; failures retain their own outcome/evidence there.
 * @param[in] current Exact current channel and node epoch.
 * @param[in] nowUs Supplied nondecreasing monotonic publication time, zero valid.
 * @param[in] maximumAgeUs Optional inclusive age cap (zero disables expiry) from original service admission.
 * @param[out] output Owned observation, unchanged on failure or input overlap.
 * @return OK proves a matching responder only. Wrong kind, incomplete, stale, invalidated or failed
 * context refuses. No read, download, NMT, model selection or non-changing guarantee is produced.
 */
Status checkProbe(const ReadContext& context, const ReadTarget& current, uint64_t nowUs,
                  uint64_t maximumAgeUs, ProbeObservation& output) noexcept;
/** Prepare nine finite raw identity uploads with unknown read effects.
 * @param[out] output Atomically replaced valid context; no overlap with inputs.
 * @param[in] target Explicit usable channel/binding/node epoch, not validated model identity.
 * @param[in] operation Nonzero caller identity.
 * @param[in] nowUs Supplied monotonic microseconds, zero valid.
 * @param[in] deadlineUs Immutable future cutoff for the whole operation; `now >= deadlineUs` expires.
 * @param[in] options Bounded service response time; no retries or bootstrap probe.
 * @return OK prepares finite reads only. Invalid input uses ReadError details;
 * no device access, enabling or configuration occurs.
 */
Status prepareIdentity(ReadContext& output, const ReadTarget& target, uint32_t operation,
                       uint64_t nowUs, uint64_t deadlineUs, const ReadOptions& options) noexcept;
/** Prepare explicitly selected independent raw state blocks.
 * @param[out] output Atomically replaced context; no overlap with inputs.
 * @param[in] target Explicit current channel/binding/node epoch.
 * @param[in] operation Nonzero caller identity.
 * @param[in] nowUs Supplied nonwrapping preparation time.
 * @param[in] deadlineUs Overall cutoff, greater than nowUs; `now >= deadlineUs` expires.
 * @param[in] options Nonzero service budgets even for a passive context.
 * @param[in] blockMask Nonzero bits 0..5 corresponding to StateBlock.
 * @param[in] pdoRoute Null selects SDO. Otherwise a borrowed reviewed TPDO
 * layout containing every selected field is copied; no template is qualified.
 * @return OK prepares only. Invalid layouts/access reject atomically; unknown
 * signedness remains raw. Q02/Q04 do not block known raw field representation.
 */
Status prepareState(ReadContext& output, const ReadTarget& target, uint32_t operation,
                    uint64_t nowUs, uint64_t deadlineUs, const ReadOptions& options,
                    uint8_t blockMask, const CANOPEN::PdoRoute* pdoRoute = nullptr) noexcept;
/** Prepare six finite communication-record uploads, never configuration writes.
 * @param[out] output Atomically replaced context, no overlap with inputs.
 * @param[in] target Explicit usable channel and current epochs.
 * @param[in] operation Nonzero caller identity.
 * @param[in] nowUs Supplied monotonic preparation microseconds.
 * @param[in] deadlineUs Immutable future cutoff; `now >= deadlineUs` expires.
 * @param[in] options Bounded per-node service response time in microseconds.
 * @return OK prepares finite raw configuration reads. PDO communication/maps use
 * prepareCommunicationRead; native settings groups use their typed read APIs.
 */
Status prepareConfig(ReadContext& output, const ReadTarget& target, uint32_t operation,
                     uint64_t nowUs, uint64_t deadlineUs, const ReadOptions& options) noexcept;
/** Report what preparing this read would refuse, changing nothing. For a caller that must
 * know before it moves other state, and only then writes a context.
 * @param[in] kind Read to prepare; IDENTITY, CONFIG, PROBE, STATE and driver kinds alike.
 * @param[in] target As the prepare call.
 * @param[in] operation As the prepare call.
 * @param[in] nowUs As the prepare call.
 * @param[in] deadlineUs As the prepare call.
 * @param[in] options As the prepare call.
 * @param[in] blockMask StateBlock bits for STATE, zero for every other kind.
 * @return The status the prepare call would give, overlap with its output aside. OK means that
 * call with these same unchanged SDO values cannot refuse. TPDO routes are not checked here.
 */
Status validateRead(ReadKind kind, const ReadTarget& target, uint32_t operation, uint64_t nowUs,
                    uint64_t deadlineUs, const ReadOptions& options,
                    uint8_t blockMask = 0) noexcept;
/** Return a context to EMPTY in place. `context = ReadContext()` builds a stack temporary.
 * @param[out] context Context to reset; its retained history is gone.
 */
void resetRead(ReadContext& context) noexcept;
/** Yield current owned work without admission, I/O or mutation.
 * @param[in] context Prepared context; EMPTY is invalid.
 * @param[in] nowUs Supplied time at least servicedUs; active calls precede deadline.
 * @param[out] output No overlap with context. On success terminal/passive calls
 * set ready=false only; active SDO calls replace the complete candidate.
 * @return Local OK is neither service success nor harmless-read permission.
 * Errors preserve output; repeated ready work is not permission to replay.
 */
Status nextRead(const ReadContext& context, uint64_t nowUs, PreparedRead& output) noexcept;
/** Consume one sole-owner qualified terminal, copying input before publication.
 * @param[in,out] context Active SDO context, unchanged on invalid evidence.
 * @param[in] evidence Borrowed retained terminal from the actual channel owner;
 * full request, node epoch and admission must match. Host tokens do not prove
 * wire freshness; the owner's session/quarantine contract remains required.
 * @param[in] nowUs Supplied consumption time, not before completion/last mutation.
 * @return OK consumes valid evidence including failures; full unsigned abort and
 * possible effects survive. No part of evidence may overlap context. Completion
 * or consumption at the overall cutoff settles DEADLINE without publishing data.
 */
Status advanceRead(ReadContext& context, const CANOPEN::SdoCompletion& evidence,
                   uint64_t nowUs) noexcept;
/** Consume a current independently qualified actual-map sample, with no upload.
 * @param[in,out] context Active TPDO context; malformed/stale data leave it unchanged.
 * @param[in] evidence Copied/borrowed actual PdoRecord from the sole receive owner,
 * not a caller-created template. Confirmation, qualification, node/map/binding,
 * capture boundary, route and complete decoded frame are checked independently.
 * @param[in] nowUs Monotonic consumption time before the immutable deadline.
 * @return OK publishes every selected field atomically; no NMT/scale/completion
 * is inferred. Input cannot overlap context; buffers are borrowed only this call.
 */
Status advanceRead(ReadContext& context, const CANOPEN::PdoRecord& evidence,
                   uint64_t nowUs) noexcept;
/** Settle local waiting/withdrawal after retiring any separately admitted work.
 * @param[in,out] context Active context; history remains retained.
 * @param[in] outcome Only CANCELLED, DEADLINE or INVALIDATED are accepted.
 * @param[in] nowUs Supplied monotonic time. DEADLINE requires cutoff reached;
 * the overall cutoff wins over any other local cause at equality.
 * @return OK for a terminal transition; invalid calls preserve context. This
 * cannot retire controller work or stop a motor. Without owner evidence an SDO
 * withdrawal conservatively retains uncertainty about possible read effects.
 */
Status advanceRead(ReadContext& context, ReadOutcome outcome, uint64_t nowUs) noexcept;
/** Publish complete current identity atomically.
 * @param[in] context Successful IDENTITY context.
 * @param[in] current Full current channel/binding/node epochs.
 * @param[in] nowUs Supplied nonwrapping time at least all retained delivery times.
 * @param[in] maximumAgeUs Optional inclusive age cap (zero disables expiry) measured from earliest observation bound.
 * @param[out] output Owned typed result, unchanged on failure; no overlap with inputs.
 * @return OK proves raw field acquisition/currentness only; modelMatched remains false.
 */
Status getIdentity(const ReadContext& context, const ReadTarget& current, uint64_t nowUs,
                   uint64_t maximumAgeUs, IdentityObservation& output) noexcept;
/** Publish one complete current state block, even if a later block failed.
 * @param[in] context STATE context with an independently completed selected block.
 * @param[in] block Required selected block 0..5.
 * @param[in] current Full current channel/binding/node epochs.
 * @param[in] nowUs Supplied time at least retained delivery times.
 * @param[in] maximumAgeUs Optional inclusive age (zero disables expiry) of each field's earliest bound.
 * @param[out] output Atomically published typed raw block, no overlap with inputs.
 * @param[in] currentPdo Required live record for TPDO contexts; null for SDO.
 * It must still qualify this map/sample evidence; a copied old epoch is not current.
 * @return OK proves one complete raw block only; interpreted remains false.
 */
Status getStateBlock(const ReadContext& context, StateBlock block, const ReadTarget& current,
                     uint64_t nowUs, uint64_t maximumAgeUs, StateObservation& output,
                     const CANOPEN::PdoRecord* currentPdo = nullptr) noexcept;
/** Report what getStateBlock would refuse, publishing nothing.
 * @param[in] context As getStateBlock.
 * @param[in] block As getStateBlock.
 * @param[in] current As getStateBlock.
 * @param[in] nowUs As getStateBlock.
 * @param[in] maximumAgeUs As getStateBlock.
 * @param[out] window Earliest, latest and skew of the block's required fields; set only on OK.
 * @param[in] currentPdo As getStateBlock.
 * @return The status getStateBlock would give, overlap with its output aside. OK means that call
 * with these same unchanged values cannot refuse.
 */
Status validateStateBlock(const ReadContext& context, StateBlock block, const ReadTarget& current,
                          uint64_t nowUs, uint64_t maximumAgeUs, ReadWindow& window,
                          const CANOPEN::PdoRecord* currentPdo = nullptr) noexcept;
/** Publish the complete current six-field communication configuration read.
 * @param[in] context Successful CONFIG context; partial values remain historical only.
 * @param[in] current Full current channel/binding/node epochs.
 * @param[in] nowUs Supplied monotonic time, not before delivery.
 * @param[in] maximumAgeUs Optional inclusive age per field (zero disables expiry), never renewed by heartbeat.
 * @param[out] output Owned raw configuration, unchanged on failure or overlap.
 * @return OK proves observations only, never configures routes/heartbeat/SYNC.
 */
Status getConfig(const ReadContext& context, const ReadTarget& current, uint64_t nowUs,
                 uint64_t maximumAgeUs, ConfigObservation& output) noexcept;
/** Classify a prepared read for an application's repeat policy, counting its explicit permissions.
 * Pure: no I/O, clock or allocation, and nothing borrowed is changed or retained. The context's
 * retryClass, its descriptors' readEffect and the work nextRead yields stay as they were, so an
 * admitted repeat still carries its unqualified effect. Repeating stays the application's act: it
 * prepares a new read under a new operation identity and its own deadline.
 * @param[in] context Prepared read in any phase but EMPTY, also the `read` of a DriverContext or
 * CommunicationReadContext.
 * @param[in] permissions Borrowed array of count entries; null only when count is zero. An entry
 * that names no field of this read is ignored.
 * @param[in] count Entries in permissions, 0..REPEAT_PERMISSIONS.
 * @param[out] output REPEATABLE_READ when every selected field's readEffect is ACCEPTED_UNQUALIFIED
 * (DEC-1) or a permission names its exact index and subindex, NOT_REPEATABLE otherwise. Unchanged
 * on failure; must not overlap context or permissions.
 * @return OK. INVALID_CONFIG with ReadError::OVERLAP for output aliasing the context or the entries
 * it would read, STATE for an EMPTY or malformed context, ARGUMENT for a null array with entries,
 * more than REPEAT_PERMISSIONS entries or an entry with record zero, checked in that order.
 */
Status classifyRead(const ReadContext& context, const RepeatPermission* permissions, size_t count,
                    RetryClass& output) noexcept;
/** Bits selecting native quantities required by one motion decision. */
enum DecisionField : uint8_t {
    DECISION_MONITOR = 1, ///< 2100.
    DECISION_INPUTS = 2, ///< 2101.
    DECISION_STATUS = 4, ///< 6041.
    DECISION_MODE = 8, ///< 6061.
    DECISION_POSITION = 16, ///< 6064.
    DECISION_VELOCITY = 32, ///< 606C.
    DECISION_STOP = DECISION_MONITOR | DECISION_STATUS | DECISION_MODE, ///< Stop naming.
    DECISION_MOTION = DECISION_STOP | DECISION_POSITION | DECISION_VELOCITY ///< Motion cycle without DI.
};
/** Project one decision from the sole owner's current qualified routes. Prefer a single
 * complete frame, then latest eligible capture per required field. Sample times from
 * distinct routes bound a window; they do not establish device simultaneity.
 * @param[out] output Owned snapshot on success only. Never aliases inputs.
 * @param target Current axis, binding, configuration and node generation.
 * @param operation Nonzero host operation using the projection.
 * @param fields Nonempty set of DecisionField bits.
 * @param records Borrowed live route records for this axis; no implicit remapping.
 * @param count Zero through four records (one per Lichuan TPDO set).
 * @param afterUs Every capture must be strictly later than this acknowledgement or lifecycle boundary.
 * @param previous Optional previous cycle. Every previously used component must have advanced.
 * @param nowUs Current host processing time in the capture clock domain.
 * @param maximumAgeUs Inclusive oldest-component guard, zero disables age checking.
 * @return OK for a complete projection, otherwise the name of the missing or stale input. */
Status assembleDecisionState(ReadContext& output, const ReadTarget& target, uint32_t operation,
                             uint8_t fields, const CANOPEN::PdoRecord* const* records, uint8_t count,
                             uint64_t afterUs, const ReadContext* previous, uint64_t nowUs,
                             uint64_t maximumAgeUs) noexcept;
/** Recheck the retained source epochs before a later decision or TX.
 * @param report Owned projection previously acquired for this axis.
 * @param target Current node/route identity. @param records Live PDO records. @param count At most four.
 * @param nowUs Processing time at recheck. @return True while every original route remains qualified. */
bool decisionRoutesCurrent(const ReadContext& report, const ReadTarget& target,
                           const CANOPEN::PdoRecord* const* records, uint8_t count, uint64_t nowUs) noexcept;
/** Record the last capture of each required field for a later observation.
 * @param context One complete decision or SDO cycle. @param fields Required DecisionField mask.
 * @param afterUs Acknowledgement/lifecycle lower bound. TPDO captures must be strictly later.
 * @param[in,out] capturesUs Previous per-field bounds. All advance together on success.
 * @return False without mutation for a missing field, duplicate or pre-command capture. */
bool advanceDecisionCaptures(const ReadContext& context, uint8_t fields, uint64_t afterUs,
                             uint64_t (&capturesUs)[6]) noexcept;
/** Obtain the acquisition bounds for a decision's required fields of a block. Ordinary
 * SDO input still requires its complete original block. The ordinary full block getter
 * never accepts this narrower representation.
 * @param context Borrowed complete decision cycle or SDO read.
 * @param block Selected block. @param target Current node and binding.
 * @param nowUs Processing time. @param maximumAgeUs Inclusive oldest age, zero disables.
 * @param[out] window Written only on success. @param fields Required DecisionField bits.
 * @return OK or a specific scope/age refusal. */
Status validateDecisionBlock(const ReadContext& context, StateBlock block, const ReadTarget& target,
                             uint64_t nowUs, uint64_t maximumAgeUs, ReadWindow& window,
                             uint8_t fields) noexcept;
/** Copy the named fields and their original acquisition evidence.
 * @param context Borrowed decision cycle or SDO read. @param block Selected native block.
 * @param target Current node and binding. @param nowUs Processing time.
 * @param maximumAgeUs Inclusive age guard, zero disables. @param[out] output Written only on success.
 * @param fields Required DecisionField bits; only selected fields of the block are meaningful.
 * @return OK or validation refusal. */
Status getDecisionBlock(const ReadContext& context, StateBlock block, const ReadTarget& target,
                        uint64_t nowUs, uint64_t maximumAgeUs, StateObservation& output,
                        uint8_t fields) noexcept;
} // namespace LICHUAN_C
} // namespace MotorControlCAN
