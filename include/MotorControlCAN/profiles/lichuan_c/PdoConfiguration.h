/** @file PdoConfiguration.h
 * @brief Explicit bounded TPDO1 configuration with exact baseline and readback.
 * EN86 p16/EDS expose RW communication and mapping records; CiA's variable-mapping
 * procedure supplies the conditional order of the map change. The 1800:05 event-timer
 * transition rests on exact baseline, write and readback measurements in Pre-operational on
 * two CL86-C specimens of one firmware identity (bench continuation packet 6). Neither
 * qualifies every CL86-C firmware. The 1800:02 type 255/1 transition is closed without
 * explicit experiment or fixture review; EDS metadata does not establish synchronous
 * firmware behavior or sample provenance (Q27). No I/O, allocation, clock, NMT, motor command, retry,
 * rollback or save occurs here.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <MotorControlCAN/canopen/Network.h>
#include <MotorControlCAN/profiles/lichuan_c/Communication.h>
#include <MotorControlCAN/profiles/lichuan_c/Settings.h>

namespace MotorControlCAN {
namespace LICHUAN_C {
/** Admission provenance, never inferred from a successful service exchange. */
enum class PdoConfigurationScope : uint8_t {
    UNQUALIFIED,         ///< Invalid default; no work.
    ISOLATED_EXPERIMENT, ///< Explicit finite experiment, not a production capability.
    FIXTURE_QUALIFIED    ///< Caller-established exact fixture/firmware procedure qualification.
};
/** Caller attestations scoped to the actual reservation's specimen/firmware.
 * Record identifiers refer to retained external evidence, not wire tokens or
 * authentication. No success automatically promotes ISOLATED_EXPERIMENT.
 */
struct Tpdo1ConfigurationReview {
    ReadTarget target; ///< Exact original binding/channel/node epoch.
    PdoConfigurationScope scope = PdoConfigurationScope::UNQUALIFIED; ///< Explicit scope.
    uint32_t fixtureRecord = 0;       ///< Nonzero established fixture record.
    uint32_t firmwareRecord = 0;      ///< Nonzero exact raw firmware/specimen evidence record.
    uint32_t procedureRecord = 0;     ///< Nonzero source and independent procedure review record.
    uint32_t authorizationRecord = 0; ///< Nonzero explicit execution authorization record.
};
/** The one reviewed TPDO1 change a context carries. No other edit can be prepared. */
enum class Tpdo1Transition : uint8_t {
    NONE,         ///< Invalid default; preparation rejects it.
    MAP3_TO_MAP2, ///< Six writes: map [6041,6061,6064] to [6041,6064]; isolated node-1 experiment origin.
    EVENT_TIMER,  ///< One 1800:05 write between the two measured raw literals; all else kept.
    TRANSMISSION_TYPE ///< One experimental 1800:02 write between raw 255 and 1; all else kept.
};
/** Raw U16 values of TPDO1 event timer 1800:05 (EDS RW U16, not PDO-mappable) this profile writes.
 * These are raw values, not a time setting: no unit is established. On the two CL86-C bench
 * specimens, raw 100 gave periods of about 101 ms on the S2's clock while Operational, and
 * raw 0 gave no periodic frame while the drive stood still. Neither fact is claimed for other
 * firmware, other values, change-driven sending or persistence. Raw 0 to raw 100 and raw 100
 * to raw 0, with exact readback in Pre-operational, are the only transitions measured on both
 * specimens; 200 to 0 and 10 to 0 were measured on node 2 only and are not supported. No other
 * value can be prepared.
 */
enum class Tpdo1EventTimerRaw : uint16_t {
    RAW_0 = 0,    ///< Raw 0, the specimens' observed baseline; no claim about what zero means.
    RAW_100 = 100 ///< Raw 100; unit not established (see the enumeration note).
};
/** Exact U8 literals for the conditional 1800:02 experiment.
 * EDS [1800sub2] declares RW U8/default 255 without a supported range. Raw 1 is an
 * explicit synchronous-TPDO experiment, based on protocol mechanics only; stored
 * readback does not prove sampling at SYNC, one frame per cycle or physical timing.
 * No other transmission type, timer or PDO is authorized by these literals.
 */
enum class Tpdo1TransmissionTypeRaw : uint8_t {
    RAW_1 = 1,     ///< Candidate for one TPDO per SYNC; firmware effect remains Q27 gated.
    RAW_255 = 255  ///< Observed asynchronous baseline and explicit restoration candidate.
};
/** Small typed intent, copied and frozen at preparation. The default is invalid. */
struct Tpdo1ConfigurationRequest {
    Tpdo1Transition transition = Tpdo1Transition::NONE; ///< Explicit transition; NONE rejects.
    /** Raw 1800:05 literal the final readback must hold. EVENT_TIMER: the target, and the
     * baseline must read the other literal, so only 0 to 100 or 100 to 0. MAP3_TO_MAP2:
     * RAW_0, the value its baseline requires and the map change preserves.
     * TRANSMISSION_TYPE requires RAW_0 and preserves it.
     */
    Tpdo1EventTimerRaw eventTimer = Tpdo1EventTimerRaw::RAW_0;
    /** TRANSMISSION_TYPE: target literal, with the opposite type in the baseline.
     * Other transitions require RAW_255. Neither the default nor a successful
     * readback grants synchronous sample qualification or arms a SYNC producer.
     */
    Tpdo1TransmissionTypeRaw transmissionType = Tpdo1TransmissionTypeRaw::RAW_255;
};
/** Explicit finite sequence state, independent of native drive/NMT state. */
enum class PdoConfigurationState : uint8_t {
    EMPTY,        ///< Unprepared.
    WRITING,      ///< Ordered downloads pending: six for the map, one for timer or type.
    READING_BACK, ///< Nine exact final communication/mapping uploads pending.
    SUCCEEDED,    ///< Complete exact readback matched; samples still unqualified.
    FAILED        ///< First failure retained with partial/unknown effects.
};
/** Fixed caller-owned context. Do not edit active fields; serialize access.
 * Steps are numbered 1..W for the W downloads, then W+1..W+9 for the nine final uploads
 * 1800:01/02/03/05 and 1A00:00..04; W is 6 for MAP3_TO_MAP2 and 1 otherwise.
 * MAP3_TO_MAP2 writes disable, count0, slot1, slot2, count2, enable, and preserves COB-ID
 * flags, type255, inhibit100, event0 and inactive slots. EVENT_TIMER writes 1800:05 only.
 * TRANSMISSION_TYPE writes 1800:02 only, preserving the exact count3 map and event0.
 * One failed step never rolls back or replays; possible earlier effects stay retained.
 */
struct Tpdo1ConfigurationContext {
    AxisReservation reservation; ///< Actual continuous owner exclusion, frozen original route.
    Tpdo1ConfigurationReview review; ///< Owned admission provenance; never promoted automatically.
    Tpdo1ConfigurationRequest request; ///< Frozen copied intent; never changed after preparation.
    PdoConfigurationState state = PdoConfigurationState::EMPTY; ///< Current finite phase.
    ReadOutcome outcome = ReadOutcome::NONE; ///< Terminal cause, not health or motion.
    Status status;       ///< Retained operation status, distinct from progression call status.
    ReadOptions options; ///< Explicit nonzero service budgets, clamped to deadline.
    uint64_t maximumAgeUs = 0;  ///< Nonzero inclusive conservative NMT/baseline/result age policy.
    uint64_t startedUs = 0;     ///< Preparation processing time, zero valid.
    uint64_t servicedUs = 0;    ///< Last accepted mutation time.
    uint64_t stepStartedUs = 0; ///< Earliest admission of current step.
    uint64_t deadlineUs = 0;    ///< Immutable exclusive overall cutoff.
    uint64_t readbackStartedUs =
        0; ///< Earliest admitted final upload, meaningful after first read.
    uint64_t readbackCompletedUs = 0; ///< Latest final upload completion, not physical capture.
    uint32_t operation = 0;           ///< Nonzero live operation/request identity.
    uint32_t original[9] = {};        ///< Complete validated original communication/map snapshot.
    uint32_t readback[9] = {};        ///< Only readbackCount acquired values are meaningful.
    uint8_t cursor = 0;               ///< Index of the current write or read according to state.
    uint8_t acknowledgedMask = 0; ///< Bit k: write step k+1 acknowledged, even if then expired.
    uint8_t confirmedStep = 0; ///< Last step acknowledged or read back matching before the cutoff; 0 none.
    uint8_t firstEffectStep = 0; ///< Write step whose possible TX first withdrew the configuration; 0 none.
    /** FAILED only: the step current when the sequence ended, never confirmed. Its terminal
     * failed, mismatched or expired, or none was consumed (local withdrawal). A write step
     * noted as possibly sent without acknowledgement has an unknown effect. 0 otherwise.
     */
    uint8_t failedStep = 0;
    uint8_t readbackCount = 0;        ///< Exact acquired prefix count, 0..9.
    bool transmissionNoted = false;   ///< Current download crossed possible-TX boundary.
    bool effectsPossible = false;     ///< First possible write withdrew configuration epoch.
    bool uncertain = false;           ///< Unconfirmed write/read effects or incomplete map remain.
    bool mapConfirmed = false;        ///< Only full successful final readback sets true.
    CANOPEN::SdoCompletion evidence;  ///< Latest retained full terminal, including unsigned abort.
    bool evidencePresent = false;     ///< Makes evidence meaningful; no traffic implied by default.
    /** Set by successful preparation. MAP3_TO_MAP2: NOT_REPEATABLE, since its six writes disable
     * the PDO and zero its map count on the way, and a repeat would pass through those states
     * again. EVENT_TIMER and TRANSMISSION_TYPE: IDEMPOTENT_SETTING, one absolute value confirmed by
     * the nine-field readback. Neither changes the readback uploads' own readEffect. */
    RetryClass retryClass = RetryClass::NOT_REPEATABLE;
};
/** Prepare the fixed map3-to-map2 change; kept for existing callers.
 * Identical to the request overload with transition MAP3_TO_MAP2 and eventTimer RAW_0; see
 * that overload for every parameter, check and result.
 * @param[out] output Owned context, unchanged on failure.
 * @param[in] reservation Actual continuous CL86_C/OL86_C owner reservation.
 * @param[in] review Explicit exact fixture/firmware experiment or qualification records.
 * @param[in] baseline Nine successful EXACT SDO upload completions in documented order.
 * @param[in] count Exactly nine; null rejects.
 * @param[in] nmt Actual currently qualified NMT state; must be PRE_OPERATIONAL.
 * @param[in] preOperational Actual owner observation with exact capture or receive bounds.
 * @param[in] operation Nonzero unique live work identity.
 * @param[in] nowUs Supplied nondecreasing microseconds, zero valid.
 * @param[in] deadlineUs Exclusive immutable overall cutoff after nowUs.
 * @param[in] options Nonzero caller service budgets, not device timing guarantees.
 * @param[in] maximumAgeUs Nonzero inclusive earliest-bound age policy.
 * @return Local validation only, as for the request overload.
 */
Status prepareTpdo1Configuration(Tpdo1ConfigurationContext& output,
                                 const AxisReservation& reservation,
                                 const Tpdo1ConfigurationReview& review,
                                 const CANOPEN::SdoCompletion* baseline, size_t count,
                                 CANOPEN::NmtState nmt,
                                 const CANOPEN::ObservationTime& preOperational, uint32_t operation,
                                 uint64_t nowUs, uint64_t deadlineUs, const ReadOptions& options,
                                 uint64_t maximumAgeUs) noexcept;
/** Validate a complete exact baseline and prepare one reviewed TPDO1 transition.
 * Every check below precedes any change to output; no work exists until nextPdoConfiguration.
 * @param[out] output Owned context, unchanged on failure; no overlap with inputs.
 * @param[in] reservation Actual continuous CL86_C/OL86_C owner reservation; EVENT_TIMER needs
 * CL86_C, the only model it was measured on. Its binding's profile identity must represent
 * the published map through pdoProfile().
 * @param[in] review Explicit exact fixture/firmware experiment or qualification records,
 * scope ISOLATED_EXPERIMENT or FIXTURE_QUALIFIED, target equal to the reservation's.
 * @param[in] request Copied intent. NONE and unknown literals reject. MAP3_TO_MAP2 and
 * TRANSMISSION_TYPE require eventTimer RAW_0. MAP3_TO_MAP2 and EVENT_TIMER require
 * transmissionType RAW_255. TRANSMISSION_TYPE permits only RAW_1 or RAW_255.
 * @param[in] baseline Nine successful EXACT SDO upload completions in documented order:
 * 1800:01/02/03/05, 1A00:00..04. All must carry requirePreOperational, follow reservation and
 * confirmed preOperational.processedUs, share its node epoch and original binding, be fresh,
 * sequential and have the EDS widths. All transitions require inhibit raw100,
 * count3 and 60410010,60610008,60640020,0. MAP3_TO_MAP2 also requires an enabled standard
 * COB-ID (bits 0..10 nonzero, bit 30 either value) and event raw0. EVENT_TIMER requires COB-ID
 * exactly 0x180 + node, the EDS $NODEID+0x180 rule (valid, standard, bit 30 clear; measured on
 * nodes 1 and 2), and event equal to the literal other than request.eventTimer. Both require
 * type255. TRANSMISSION_TYPE requires COB-ID exactly 0x180 + node, event raw0 and the
 * type opposite to request.transmissionType (255 to 1 or 1 to 255 only). No EDS default
 * substitution. Type 1 acceptance/effect and synchronous sampling remain Q27 experiments.
 * @param[in] count Exactly nine; null rejects.
 * @param[in] nmt Actual currently qualified NMT state; must be PRE_OPERATIONAL.
 * @param[in] preOperational Actual owner observation with exact capture OR conservative
 * receive bounds, matching node epoch; not an inferred SDO state or dequeue timestamp.
 * @param[in] operation Nonzero unique live work identity.
 * @param[in] nowUs Supplied nondecreasing microseconds, zero valid.
 * @param[in] deadlineUs Exclusive immutable overall cutoff after nowUs.
 * @param[in] options Nonzero caller service budgets, not device timing guarantees.
 * @param[in] maximumAgeUs Nonzero inclusive earliest-bound age policy.
 * @return Ok() when prepared; this admits and sends nothing. Otherwise Err::INVALID_CONFIG
 * with a ReadError detail, checked in this order: ARGUMENT for a null or short baseline;
 * OVERLAP; ARGUMENT for request, scope, records, reservation, NMT evidence, deadline or
 * budgets; then Err::UNSUPPORTED, detail ReadError::TARGET, for EVENT_TIMER on a model other
 * than CL86_C; CORRELATION for baseline provenance; VALUE for baseline values outside the
 * transition or a map the binding's profile cannot represent. All work uses existing
 * public SDO services; experiment scope grants no ordinary service permission or production
 * capability. Every yielded service carries requirePreOperational; the selected adapter must
 * enforce it again at admission, handoff and actual controller enqueue.
 */
Status prepareTpdo1Configuration(Tpdo1ConfigurationContext& output,
                                 const AxisReservation& reservation,
                                 const Tpdo1ConfigurationReview& review,
                                 const Tpdo1ConfigurationRequest& request,
                                 const CANOPEN::SdoCompletion* baseline, size_t count,
                                 CANOPEN::NmtState nmt,
                                 const CANOPEN::ObservationTime& preOperational, uint32_t operation,
                                 uint64_t nowUs, uint64_t deadlineUs, const ReadOptions& options,
                                 uint64_t maximumAgeUs) noexcept;
/** Yield copied work, without admission or transmission.
 * @param[in] context Prepared fixed sequence. @param[in] live Actual continuous reservation.
 * @param[in] current Actual binding; original epoch before first possible TX, next afterwards.
 * @param[in] nmt Current actual qualified state; PRE_OPERATIONAL while active.
 * @param[in] preOperational Current actual owner observation with qualified bounds/capture.
 * @param[in] nowUs Supplied nondecreasing time; active calls at cutoff reject.
 * @param[out] output Unchanged on rejection, ready=false at terminal; no input overlap.
 * @return Local status. Downloads retain old transport epoch; final uploads use
 * next epoch after owner retirement/reconciliation. Owner checks NMT before enqueue too.
 * The EVENT_TIMER download is 1800:05, two bytes, the requested literal little-endian.
 * The TRANSMISSION_TYPE download is 1800:02, one byte, the requested literal.
 */
Status nextPdoConfiguration(const Tpdo1ConfigurationContext& context,
                            const AxisReservation& live, const Binding& current,
                            CANOPEN::NmtState nmt, const CANOPEN::ObservationTime& preOperational,
                            uint64_t nowUs, PreparedRead& output) noexcept;
/** Record possible download TX before owner handoff, never send or retry.
 * @param[in,out] context Active download, one notice per step. The first notice also sets
 * firstEffectStep.
 * @param[in] live Actual reservation. @param[in,out] current Actual binding configuration
 * advances exactly once. Withdraw dependent maps/samples immediately; no sample proof follows.
 * @param[in] nmt Actual current state. @param[in] preOperational Current qualified observation.
 * @param[in] nowUs Supplied nondecreasing time before cutoff.
 * @return Atomic validation status; mutable arguments and live/time must not overlap.
 */
Status notePdoConfigurationTransmission(Tpdo1ConfigurationContext& context,
                                        const AxisReservation& live, Binding& current,
                                        CANOPEN::NmtState nmt,
                                        const CANOPEN::ObservationTime& preOperational,
                                        uint64_t nowUs) noexcept;
/** Consume one actual matching retained owner terminal, not a fabricated response.
 * @param[in,out] context Active context. @param[in] live Actual continuous reservation.
 * @param[in] current Actual current binding. @param[in] evidence Borrowed full terminal.
 * @param[in] nowUs Supplied processing time at least terminal and previous progression.
 * @return Local validation, unchanged on invalid evidence/overlap. Valid failure
 * settles context without rollback and records failedStep. Caller revokes reservation on
 * NMT/lifecycle change; admission/enqueue checks current NMT separately. Deadline wins at
 * equality.
 */
Status advancePdoConfiguration(Tpdo1ConfigurationContext& context, const AxisReservation& live,
                               const Binding& current, const CANOPEN::SdoCompletion& evidence,
                               uint64_t nowUs) noexcept;
/** Local withdrawal after separately retiring owner work; never a motor stop.
 * @param[in,out] context Active sequence, prior effects/history retained.
 * @param[in] reason CANCELLED, DEADLINE or INVALIDATED.
 * @param[in] nowUs Supplied nondecreasing time; deadline has precedence.
 * @return Atomic validation status; terminal cannot be rewritten.
 */
Status advancePdoConfiguration(Tpdo1ConfigurationContext& context, ReadOutcome reason,
                               uint64_t nowUs) noexcept;
/** Publish only complete exact readback contents, never sample qualification.
 * MAP3_TO_MAP2 publishes count2 [6041,6064]; other transitions publish the unchanged count3
 * [6041,6061,6064] map. Evidence carries the original COB-ID parameter and confirmed type
 * (1 or 255 for TRANSMISSION_TYPE, 255 otherwise). Experiment scope never promotes itself.
 * @param[in] context Successful sequence. @param[in] live Actual reservation.
 * @param[in] current Actual next-generation binding. @param[in] nowUs Supplied time.
 * @param[in] mappingGeneration New nonzero mapping epoch allocated by sole owner.
 * @param[in] evidenceId Nonzero retained readback record identity, not a wire tag.
 * @param[out] output Owned map evidence, unchanged on failure/no input overlap.
 * @return Local current/fresh contents validation. No retirement boundary, physical
 * capture, NMT inference, device firmware capability or old-frame qualification follows.
 */
Status getTpdo1Configuration(const Tpdo1ConfigurationContext& context,
                             const AxisReservation& live, const Binding& current,
                             uint64_t nowUs, Generation mappingGeneration, uint32_t evidenceId,
                             CANOPEN::PdoMapEvidence& output) noexcept;
/** Publish the same checked map evidence together with the confirmed 1800:05 literal.
 * Both outputs change together on success and neither changes on failure.
 * @param[in] context Successful sequence. @param[in] live Actual reservation.
 * @param[in] current Actual next-generation binding. @param[in] nowUs Supplied time.
 * @param[in] mappingGeneration New nonzero mapping epoch allocated by sole owner.
 * @param[in] evidenceId Nonzero retained readback record identity, not a wire tag.
 * @param[out] output Owned map evidence; no overlap with inputs or eventTimer.
 * @param[out] eventTimer Raw 1800:05 literal the final exact readback returned; a raw value
 * whose unit is not established, not a period.
 * @return As the overload without eventTimer; overlap of the two outputs also rejects.
 */
Status getTpdo1Configuration(const Tpdo1ConfigurationContext& context,
                             const AxisReservation& live, const Binding& current,
                             uint64_t nowUs, Generation mappingGeneration, uint32_t evidenceId,
                             CANOPEN::PdoMapEvidence& output,
                             Tpdo1EventTimerRaw& eventTimer) noexcept;
// Prompt 61, decision 6: one explicit RPDO map and COB-ID setting on this engine. The EDS lists RPDO1..4
// (1400..1403, 1600..1603, 0..4 entries; COB-ID defaults $NODEID+0x200/0x300/0x400/0x500, type 255, event
// timer 1000). Both 86C manuals list mapping entries on PDF pages 15–16. Neither establishes
// the active map or the receiver's response to a timer expiry.
/** Controlword mapping: 6040:00, 16 bits (EDS U16). */
constexpr uint32_t RPDO_CONTROLWORD_WORD = 0x60400010u;
/** Q28 isolated RPDO2 experiment only: target position 607A:00, signed 32-bit command pulses. */
constexpr uint32_t RPDO_TARGET_POSITION_WORD = 0x607a0020u;
/** Caller attestations for an RPDO change, as Tpdo1ConfigurationReview. */
struct RpdoConfigurationReview {
    ReadTarget target; ///< Exact original binding/channel/node epoch.
    PdoConfigurationScope scope = PdoConfigurationScope::UNQUALIFIED; ///< Explicit scope.
    uint32_t fixtureRecord = 0;       ///< Nonzero established fixture record.
    uint32_t firmwareRecord = 0;      ///< Nonzero exact firmware/specimen evidence record.
    uint32_t procedureRecord = 0;     ///< Nonzero reviewed procedure record.
    uint32_t authorizationRecord = 0; ///< Nonzero explicit execution authorization record.
    /** Q28 only. A nonzero record attests an isolated, released, stationary CL86-C, no pending motion,
     * one producer, captured original map and a plan to retire buffered targets before any enable or save.
     * The caller must keep these conditions true through the experiment. Zero for controlword maps. */
    uint32_t targetTrialRecord = 0;
    /** Q28 only. Nonzero for an isolated RPDO4 Shutdown experiment on a released, stationary
     * CL86-C with no pending motion, one SYNC producer and a reviewed restoration procedure.
     * Mutually exclusive with targetTrialRecord. Never authorizes a start or stop. */
    uint32_t shutdownTrialRecord = 0;
    /** Selected RPDO_COB_ID upload from getCommunication on target under continuous exclusion.
     * Copy communication.cobIdRaw and fields[0] together. No EDS or identifier-list fallback. */
    uint32_t originalCobId = 0;
    ReadProvenance cobIdSource; ///< SDO :01 of the selected 14xx, including configuration and node epochs.
};
/** Most PDO identifiers a caller can declare in use on the interface; a longer list is refused, never cut. */
constexpr uint8_t RPDO_DECLARED_PDO_IDS = 32;
/** Every identifier the caller declares configured on the interface. The check adds, for each declared node n,
 * SDO 0x580 + n and 0x600 + n, EMCY 0x80 + n and heartbeat 0x700 + n, and always NMT 0x000 and SYNC 0x080. */
struct RpdoInterfaceIdentifiers {
    NodeSet nodes;                                ///< Every node on the interface, this drive's included.
    uint16_t pdoIds[RPDO_DECLARED_PDO_IDS] = {};  ///< TPDO and other RPDO identifiers in use, 11-bit.
    /** Meaningful pdoIds entries, at most RPDO_DECLARED_PDO_IDS. A caller with more identifiers in use than that
     * cannot declare them all and is refused (ReadError::ARGUMENT). */
    uint8_t pdoCount = 0;
};
/** One explicit RPDO setting; nothing is defaulted. */
struct RpdoConfigurationRequest {
    uint8_t number = 0; ///< RPDO 1..4: 1400 + number - 1 and 1600 + number - 1.
    /** 11-bit identifier the RPDO receives, written with bits 29..31 clear. It must lie in a CiA 301 predefined
     * RPDO function range (0x201..0x27F, 0x301..0x37F, 0x401..0x47F or 0x501..0x57F) and outside every declared
     * identifier: an EMCY, TIME or TPDO identifier of an undeclared node could otherwise reach 6040. */
    uint16_t cobId = 0;
    uint8_t count = 0;      ///< Mapping entries; exactly 1 in this prompt.
    uint32_t words[4] = {}; ///< Mapping words; one controlword or an isolated RPDO2 target.
    /** 14xx:02 raw: 254 or 255 for ordinary controlwords. Type 1 only for an isolated trial. */
    uint8_t transmissionType = 0;
    /** 14xx:05 raw U16 (EDS default 1000). CiA 301 specifies milliseconds.
     * The CL86-C receiver's timing and expiry action remain unverified (Q17). */
    uint16_t eventTimer = 0;
};
/** Caller-owned RPDO sequence. Disable a valid route with its original ID before changing it
 * (CiA 301 v4.2.0 section 7.5.2.35). Write the requested ID while disabled, clear the count,
 * write the entry, set count, type and event timer, then enable. Seven writes for the same ID
 * or an already invalid route, eight for a valid changed ID. Read back 14xx:01/:02/:05,
 * 16xx:00 and each active entry at the next epoch. Steps are one-based across both phases.
 * No save, rollback or replay. Fields are read-only between calls.
 */
struct RpdoConfigurationContext {
    AxisReservation reservation;      ///< Actual continuous owner exclusion, frozen original route.
    RpdoConfigurationReview review;   ///< Owned admission provenance.
    RpdoConfigurationRequest request; ///< Frozen copied intent.
    PdoConfigurationState state = PdoConfigurationState::EMPTY; ///< Current finite phase.
    ReadOutcome outcome = ReadOutcome::NONE; ///< Terminal cause.
    Status status;                   ///< Retained operation status.
    ReadOptions options;             ///< Explicit nonzero service budgets.
    uint64_t maximumAgeUs = 0;       ///< Nonzero inclusive Pre-operational evidence age policy.
    uint64_t startedUs = 0;          ///< Preparation time.
    uint64_t servicedUs = 0;         ///< Last accepted mutation time.
    uint64_t stepStartedUs = 0;      ///< Earliest admission of the current step.
    uint64_t deadlineUs = 0;         ///< Immutable exclusive overall cutoff.
    uint64_t readbackStartedUs = 0;  ///< Earliest admitted readback upload.
    uint64_t readbackCompletedUs = 0; ///< Latest readback completion.
    uint32_t operation = 0;          ///< Nonzero live operation identity.
    uint32_t readback[8] = {};       ///< Readback values in step order; readbackCount meaningful.
    uint8_t cursor = 0;              ///< Current write or read index according to state.
    uint16_t acknowledgedMask = 0;   ///< Bit k: write step k+1 acknowledged.
    uint8_t confirmedStep = 0;       ///< Last step accepted in time (matching value for reads). Zero if none.
    uint8_t firstEffectStep = 0;     ///< Write step whose possible TX first withdrew the configuration.
    uint8_t failedStep = 0;          ///< FAILED only: the step current when the sequence ended.
    uint8_t readbackCount = 0;       ///< Exact acquired prefix count.
    bool transmissionNoted = false;  ///< Current download crossed the possible-TX boundary.
    bool effectsPossible = false;    ///< First possible write withdrew the configuration epoch.
    bool uncertain = false;          ///< Unconfirmed write effects remain; a lost reply keeps it.
    bool mapConfirmed = false;       ///< Only a full matching readback sets it.
    CANOPEN::SdoCompletion evidence; ///< Latest retained terminal.
    bool evidencePresent = false;    ///< Makes evidence meaningful.
    /** NOT_REPEATABLE: the sequence disables the RPDO and empties its map on the way. */
    RetryClass retryClass = RetryClass::NOT_REPEATABLE;
};
/** Checked stored RPDO setting, read back on the original route; not proof the drive acts on a frame. */
struct RpdoConfigurationResult {
    ReadTarget target;            ///< Next-epoch target the readback used.
    uint8_t number = 0;           ///< RPDO 1..4.
    uint16_t cobId = 0;           ///< Stored enabled 11-bit identifier.
    uint8_t transmissionType = 0; ///< Stored 14xx:02.
    uint16_t eventTimer = 0;      ///< Stored 14xx:05 raw. Readback alone establishes no expiry action.
    uint8_t count = 0;            ///< Stored 16xx:00.
    uint32_t words[4] = {};       ///< Stored mapping words.
    bool controlwordOnly = false; ///< The map is exactly [6040:00 U16].
    ReadWindow window;            ///< Readback service interval.
};
/** Check request scope, timing and known collisions before acquiring the live identifiers.
 * @param[in] reservation Actual continuous owner reservation.
 * @param[in] review Target and review records. The old word and source are ignored here.
 * @param[in] request Explicit map, type, timer and identifier as for prepareRpdoConfiguration.
 * @param[in] identifiers Known allocations on the interface, excluding this RPDO.
 * @param[in] nmt Qualified Pre-operational state.
 * @param[in] preOperational Corresponding owner observation.
 * @param[in] operation Nonzero planned operation identity.
 * @param[in] nowUs Current monotonic microseconds.
 * @param[in] deadlineUs Exclusive cutoff in the same time domain.
 * @param[in] options Nonzero service budgets.
 * @param[in] maximumAgeUs Nonzero inclusive Pre-operational age cap.
 * @return OK for a candidate only, or the corresponding preparation error. No work or I/O.
 */
Status checkRpdoConfiguration(const AxisReservation& reservation, const RpdoConfigurationReview& review,
                              const RpdoConfigurationRequest& request, const RpdoInterfaceIdentifiers& identifiers,
                              CANOPEN::NmtState nmt, const CANOPEN::ObservationTime& preOperational,
                              uint32_t operation, uint64_t nowUs, uint64_t deadlineUs, const ReadOptions& options,
                              uint64_t maximumAgeUs) noexcept;
/** Validate one explicit RPDO setting and prepare its sequence atomically; no work exists until next.
 * @param[out] output Owned context, unchanged on failure; no overlap with inputs.
 * @param[in] reservation Actual continuous CL86_C/OL86_C owner reservation.
 * @param[in] review Exact target, scope ISOLATED_EXPERIMENT or FIXTURE_QUALIFIED and four nonzero records.
 * Supply the fresh selected 14xx:01 SDO word and its provenance. Only standard IDs are supported.
 * @param[in] request One entry on a free identifier. RPDO 1..4 admits 6040:00 at type 254 or 255.
 * Only an ISOLATED_EXPERIMENT on CL86_C with targetTrialRecord admits RPDO2 at 0x300 + node,
 * 607A:00 alone, type 1, raw event timer 1000. With shutdownTrialRecord instead, the same restrictions
 * admit RPDO4 at 0x500 + node, 6040:00 alone. No start command is emitted. Device effects remain unqualified.
 * @param[in] identifiers Every identifier the caller declares configured on the interface.
 * @param[in] nmt Actual currently qualified NMT state; must be PRE_OPERATIONAL.
 * @param[in] preOperational Actual owner observation with exact capture or receive bounds.
 * @param[in] operation Nonzero unique live work identity.
 * @param[in] nowUs Supplied nondecreasing microseconds.
 * @param[in] deadlineUs Exclusive immutable overall cutoff after nowUs.
 * @param[in] options Nonzero service budgets.
 * @param[in] maximumAgeUs Inclusive nonzero age limit for Pre-operational evidence and the
 * original COB-ID, in microseconds. The first download and its reply must fit within
 * the original word's age limit measured from upload admission, even after adapter staging.
 * @return OK; otherwise INVALID_CONFIG with ReadError::OVERLAP, ARGUMENT (number, scope, records,
 * reservation, NMT evidence, deadline, budgets or more than RPDO_DECLARED_PDO_IDS declared identifiers), VALUE
 * for any other mapping, count, transmission type or trial condition, or
 * CORRELATION for an identifier outside the four RPDO function ranges or already declared in use, or missing, stale or mismatched baseline.
 */
Status prepareRpdoConfiguration(RpdoConfigurationContext& output, const AxisReservation& reservation,
                                const RpdoConfigurationReview& review, const RpdoConfigurationRequest& request,
                                const RpdoInterfaceIdentifiers& identifiers, CANOPEN::NmtState nmt,
                                const CANOPEN::ObservationTime& preOperational, uint32_t operation,
                                uint64_t nowUs, uint64_t deadlineUs, const ReadOptions& options,
                                uint64_t maximumAgeUs) noexcept;
/** Yield the RPDO sequence's current step, as the TPDO1 overload.
 * @param[in] context Prepared sequence. @param[in] live Actual continuous reservation.
 * @param[in] current Actual binding; original epoch before the first possible TX, next afterwards.
 * @param[in] nmt Current qualified state; PRE_OPERATIONAL while active.
 * @param[in] preOperational Current owner observation. @param[in] nowUs Supplied time.
 * @param[out] output Unchanged on rejection; ready=false at terminal.
 * @return Local status; every service carries requirePreOperational.
 */
Status nextPdoConfiguration(const RpdoConfigurationContext& context, const AxisReservation& live,
                            const Binding& current, CANOPEN::NmtState nmt,
                            const CANOPEN::ObservationTime& preOperational, uint64_t nowUs,
                            PreparedRead& output) noexcept;
/** Record a possible RPDO download TX before handoff, as the TPDO1 overload.
 * @param[in,out] context Active download. @param[in] live Actual reservation.
 * @param[in,out] current Actual binding; its configuration advances once, at the first notice.
 * @param[in] nmt Actual current state. @param[in] preOperational Current observation.
 * @param[in] nowUs Supplied time. @return Atomic validation status.
 */
Status notePdoConfigurationTransmission(RpdoConfigurationContext& context, const AxisReservation& live,
                                        Binding& current, CANOPEN::NmtState nmt,
                                        const CANOPEN::ObservationTime& preOperational,
                                        uint64_t nowUs) noexcept;
/** Consume the exact terminal of the current RPDO step, as the TPDO1 overload. A readback that differs from the
 * written value fails the sequence; a failed or lost write stays uncertain and is never resent.
 * @param[in,out] context Active context. @param[in] live Actual reservation.
 * @param[in] current Actual binding. @param[in] evidence Borrowed full terminal.
 * @param[in] nowUs Supplied time; the deadline wins at equality. @return Local validation status.
 */
Status advancePdoConfiguration(RpdoConfigurationContext& context, const AxisReservation& live,
                               const Binding& current, const CANOPEN::SdoCompletion& evidence,
                               uint64_t nowUs) noexcept;
/** Local withdrawal of the RPDO sequence after the owner retired its work; never a motor stop.
 * @param[in,out] context Active sequence. @param[in] reason CANCELLED, DEADLINE or INVALIDATED.
 * @param[in] nowUs Supplied time. @return Atomic validation status.
 */
Status advancePdoConfiguration(RpdoConfigurationContext& context, ReadOutcome reason,
                               uint64_t nowUs) noexcept;
/** Publish the stored RPDO setting after a complete matching readback.
 * @param[in] context Successful sequence. @param[in] live Actual reservation.
 * @param[in] current Actual next-epoch binding. @param[in] nowUs Supplied time.
 * @param[out] output Unchanged on failure.
 * @return OK, or INVALID_CONFIG with ReadError::STATE or OVERLAP.
 */
Status getRpdoConfiguration(const RpdoConfigurationContext& context, const AxisReservation& live,
                            const Binding& current, uint64_t nowUs, RpdoConfigurationResult& output) noexcept;
/** The controlwords an RPDO may carry in this prompt (prompt 61, decision 7); no motion word. */
enum class RpdoControlword : uint16_t {
    SHUTDOWN = 0x0006,  ///< 0006.
    QUICK_STOP = 0x000B ///< 000B, the trial's word. On any problem the application uses the urgent SDO quick stop.
};
/** Build the asynchronous controlword frame for a host RPDO send (CanBusOwner::admitRpdo), without I/O.
 * Refused before any TX unless context is a complete matching readback of a controlword-only map on the
 * current binding and node epoch: an unconfirmed, failed or other map (the drive's own RPDO1 maps 6040, 6060,
 * 6098 and 607A and is never sent here), a stale epoch and any word but 0006 or 000B are refused. A transmitted
 * frame is controller evidence only, never drive acceptance or a state change. The readback has no age limit:
 * the stored setting stays usable until the binding or node epoch changes.
 * @param[out] output Standard data frame: the stored COB-ID, length 2, the word little-endian; unchanged on refusal.
 * @param[in] context The RPDO configuration, SUCCEEDED.
 * @param[in] live The reservation the setting ran under, compared with context. The caller checks that its
 * owner still holds it; this copy alone cannot show that the drive rebooted or the hold ended.
 * @param[in] current Actual next-epoch binding.
 * @param[in] nodeGeneration Actual current node (boot/route) epoch from the owner; it must equal the epoch the
 * setting ran under, so a boot-up after the readback refuses the send.
 * @param[in] nowUs Supplied time.
 * @param[in] word The controlword.
 * @return OK; INVALID_CONFIG with ReadError::VALUE for another word, STATE for an unconfirmed or other map,
 * TARGET for another binding, reservation or node epoch, OVERLAP.
 */
Status prepareRpdoControlword(Frame& output, const RpdoConfigurationContext& context, const AxisReservation& live,
                              const Binding& current, Generation nodeGeneration, uint64_t nowUs,
                              RpdoControlword word) noexcept;
/** Build only 0006 for the isolated type-1 RPDO4 trial. No I/O, SYNC, enabling edge or stop.
 * The application checks fresh Operational evidence, sends at most once with SYNC disarmed and
 * observes the drive independently. Local TX cannot establish drive acceptance or buffer retirement.
 * @param[out] output Standard two-byte frame, unchanged on refusal.
 * @param[in] context Successful trial map and readback.
 * @param[in] live Actual continuous reservation, verified by the caller.
 * @param[in] current Current post-configuration binding.
 * @param[in] nodeGeneration Current owner node epoch.
 * @param[in] nowUs Monotonic supplied microseconds.
 * @param[in] trialRecord Nonzero record matching the held map.
 * @param[in] released8050Record Nonzero external attestation of fresh post-map mode 1,
 * 6041=8050 and 2100=0011 (hex), no errors, zero velocity and a stationary released shaft.
 * @return Local preparation status only. The caller must keep those conditions true through TX. */
Status prepareRpdoShutdownTrial(Frame& output, const RpdoConfigurationContext& context, const AxisReservation& live,
                                const Binding& current, Generation nodeGeneration, uint64_t nowUs,
                                uint32_t trialRecord, uint32_t released8050Record) noexcept;
/** Build one isolated RPDO2 target marker without transmitting, enabling, starting or emitting SYNC.
 * The application must keep the drive released, suspend unrelated writers and stop on ambiguous TX.
 * A local transmission proves neither buffering nor withdrawal. Verify 607A separately before and after
 * an explicit SYNC. Retire the pending target and restore the original settings before resuming operation.
 * @param[out] output Four little-endian data bytes on the confirmed identifier. Unchanged on failure.
 * @param[in] context Successful isolated target-only configuration and matching readback.
 * @param[in] live Continuous owner reservation, still held by the caller.
 * @param[in] current Current post-configuration binding.
 * @param[in] nodeGeneration Actual live node epoch. A reboot invalidates this configuration.
 * @param[in] nowUs Supplied nondecreasing time in microseconds.
 * @param[in] trialRecord Nonzero record matching the still-applicable target trial.
 * @param[in] pulses Signed 607A marker in command pulses, restricted to -1, 0 or 1 for this experiment.
 * @return OK or INVALID_CONFIG for a wrong record, value, map, epoch, time or overlapping storage.
 */
Status prepareRpdoTargetMarker(Frame& output, const RpdoConfigurationContext& context, const AxisReservation& live,
                               const Binding& current, Generation nodeGeneration, uint64_t nowUs,
                               uint32_t trialRecord, int32_t pulses) noexcept;
} // namespace LICHUAN_C
} // namespace MotorControlCAN
