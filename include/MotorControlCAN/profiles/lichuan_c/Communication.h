/** @file Communication.h
 * @brief Explicit communication acquisition and one reviewed heartbeat transition.
 * No I/O, clock, allocation or NMT. PDO templates/readbacks do not qualify live maps.
 * Only the explicit reviewed heartbeat workflow yields a download; reads never do.
 * All new PDO/2203 rows retain UNQUALIFIED/Q20 effects and need one-use reviewed acquisition
 * through the existing owner. NETWORK preserves the typed network-read semantics.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <MotorControlCAN/canopen/Network.h>
#include <MotorControlCAN/profiles/lichuan_c/Reads.h>
#include <MotorControlCAN/profiles/lichuan_c/Settings.h>

namespace MotorControlCAN {
namespace LICHUAN_C {
/** Finite native read groups; no generic object accessor or communication write permission. */
enum class CommunicationGroup : uint8_t {
    NETWORK,            ///< Existing 1005/1014/1017/1200 configuration read, six fields.
    NODE_SETTING,       ///< 2203 stored U16 selector, not the active node or DIP position.
    RPDO_COMMUNICATION, ///< One 1400..1403 record, :00..05, selected by options.pdoNumber.
    TPDO_COMMUNICATION, ///< One 1800..1803 record, :00..05.
    RPDO_MAPPING,       ///< One 1600..1603 record, :00..04, including inactive slots.
    TPDO_MAPPING,       ///< One 1A00..1A03 record, :00..04.
    /** One 1400..1403:01 COB-ID word alone, selected by options.pdoNumber: one upload with the same
     * generated row and one-use review as in its record. Only communication.cobIdRaw is published. */
    RPDO_COB_ID,
    TPDO_COB_ID         ///< One 1800..1803:01 COB-ID word alone, as RPDO_COB_ID.
};
/** Caller-owned finite read. Raw partial failure/effect evidence remains in read until reset. */
struct CommunicationReadContext {
    ReadContext read; ///< Same bounded service lifecycle, no duplicate SDO engine.
};
/** Raw communication record; native units/flags are not established live settings. */
struct PdoCommunicationObservation {
    uint8_t entriesRaw = 0; ///< :00 count, not an acquisition bound.
    uint32_t cobIdRaw = 0;  ///< :01 complete flags/identifier word, not active-route proof.
    uint8_t transmissionTypeRaw = 0; ///< :02 uninterpreted native value.
    uint16_t inhibitTimeRaw = 0;     ///< :03 raw units remain Q17 gated.
    uint8_t compatibilityRaw = 0;    ///< :04 preserved even when reserved/unused.
    uint16_t eventTimerRaw = 0;      ///< :05 raw units and zero semantics remain Q17 gated.
};
/** Raw mapping record, distinct from confirmed map contents and qualified PDO samples. */
struct PdoMappingObservation {
    uint8_t countRaw = 0; ///< :00 observed count; even invalid values are retained as raw evidence.
    uint32_t words[4] = {}; ///< :01..04 exact native words, including inactive entries.
};
/** Complete group publication, not an atomic device snapshot or persistence claim. */
struct CommunicationObservation {
    ReadTarget target; ///< Exact original channel, binding/configuration and node epochs.
    CommunicationGroup group = CommunicationGroup::NETWORK; ///< Which fields below are meaningful.
    uint8_t pdoNumber = 0;  ///< 1..4 for PDO groups, zero otherwise; profile-local capacity only.
    uint8_t fieldCount = 0; ///< 1, 5 or 6 independently acquired fields.
    ReadWindow window;      ///< Earliest/latest original evidence and skew, zero timestamps valid.
    ReadProvenance fields[6];  ///< Owned per-field provenance; only fieldCount entries meaningful.
    ConfigObservation network; ///< NETWORK only; includes raw 1017, not a vendor-confirmed ms unit.
    uint16_t nodeSettingRaw = 0; ///< NODE_SETTING only; zero/unknown values never create node zero.
    /** RPDO/TPDO_COMMUNICATION; for RPDO/TPDO_COB_ID only cobIdRaw, the other fields stay zero (not read). */
    PdoCommunicationObservation communication;
    PdoMappingObservation mapping;             ///< RPDO/TPDO_MAPPING only.
};
/** Prepare one explicit group without selecting, configuring or contacting a device.
 * @param[out] output Replaced only on success; overlap with inputs rejects unchanged.
 * @param[in] target Configured exact channel and nonzero node epoch.
 * @param[in] operation Nonzero caller identity, not a wire correlation token.
 * @param[in] nowUs Supplied monotonic microseconds, zero valid.
 * @param[in] deadlineUs Immutable future overall cutoff.
 * @param[in] options Nonzero queue/response budgets; pdoNumber 1..4 only for PDO groups.
 * @param[in] group Explicit finite record group; all inactive/reserved raw fields are acquired.
 * @return Local validation only. Q20 reviewed acquisition and native service eligibility remain
 * independent requirements at admission. No download, NMT, save, reset or guessed route.
 */
Status prepareCommunicationRead(CommunicationReadContext& output, const ReadTarget& target,
                                uint32_t operation, uint64_t nowUs, uint64_t deadlineUs,
                                const ReadOptions& options, CommunicationGroup group) noexcept;
/** @param[in] context Prepared current group. @param[in] nowUs Supplied monotonic us.
 * @param[out] output Unchanged on error; ready=false for terminal context, as nextRead.
 * @return Next finite typed upload; no I/O and no automatic retry.
 */
Status nextCommunication(const CommunicationReadContext& context, uint64_t nowUs,
                         PreparedRead& output) noexcept;
/** @param[in,out] context Owned context. @param[in] input Exact matched service evidence.
 * @param[in] nowUs Supplied delivery us. @return Same atomic matching/failure contract as advanceRead.
 */
Status advanceCommunication(CommunicationReadContext& context, const CANOPEN::SdoCompletion& input,
                            uint64_t nowUs) noexcept;
/** @param[in,out] context Owned context. @param[in] reason Explicit local terminal reason.
 * @param[in] nowUs Supplied monotonic us. @return Retains partial values and unknown effects; no stop.
 */
Status advanceCommunication(CommunicationReadContext& context, ReadOutcome reason,
                            uint64_t nowUs) noexcept;
/** Publish a complete raw group with its original provenance and skew.
 * @param[in] context Successful correctly typed group; partial failure remains raw history there.
 * @param[in] current Exact current target/configuration/node epochs.
 * @param[in] nowUs Supplied publication us, no clock read.
 * @param[in] maximumAgeUs Inclusive earliest-evidence age cap. Zero disables the age guard.
 * @param[out] output Unchanged on wrong kind, overlap, incomplete, stale, invalidated or failed read.
 * @return Local checked publication only. Stored settings are not actual routes, persistent values,
 * DIP position, qualified maps or sample provenance; no I/O, write, NMT or implicit reconciliation.
 */
Status getCommunication(const CommunicationReadContext& context, const ReadTarget& current,
                        uint64_t nowUs, uint64_t maximumAgeUs,
                        CommunicationObservation& output) noexcept;
/** Explicit provenance for the single measured heartbeat transition. */
enum class CommunicationScope : uint8_t {
    UNQUALIFIED,         ///< Invalid default; no write work.
    ISOLATED_EXPERIMENT, ///< Caller-reviewed finite experiment; no production capability.
    FIXTURE_QUALIFIED    ///< Exact specimen/firmware procedure established externally.
};
/** Caller attestations, never inferred from SDO success or raw identity codes. */
struct CommunicationReview {
    ReadTarget target; ///< Exact original route, binding/configuration and node epochs.
    CommunicationScope scope = CommunicationScope::UNQUALIFIED; ///< Explicit acquisition scope.
    uint32_t fixtureRecord = 0;       ///< Nonzero retained actual fixture record.
    uint32_t firmwareRecord = 0;      ///< Nonzero exact firmware/specimen record.
    uint32_t procedureRecord = 0;     ///< Nonzero independently reviewed procedure record.
    uint32_t authorizationRecord = 0; ///< Nonzero execution authorization record.
};
/** One explicit native candidate; no bitrate, route, node or persistence setter. */
struct CommunicationRequest {
    uint16_t producerTimeRaw = UINT16_MAX; ///< Only 1000, from fresh raw 0, is supported.
};
/** Actual owner NMT observation, independent of service availability. */
struct CommunicationNmt {
    bool known = false; ///< False means unknown, not Operational; time is ignored then.
    CANOPEN::NmtState state = CANOPEN::NmtState::INITIALIZING; ///< Meaningful only when known.
    CANOPEN::ObservationTime time; ///< Qualified exact capture or receive bounds when known.
};
/** Finite local workflow phase, never a network or drive state. */
enum class CommunicationState : uint8_t {
    EMPTY,                 ///< Unprepared.
    WRITING,               ///< The one 1017:00 U16 download awaits a matched terminal.
    AWAITING_CONFIRMATION, ///< Acknowledged download; explicit confirmation preparation required.
    READING_BACK,          ///< One exact 1017:00 U16 upload at the next configuration epoch.
    SUCCEEDED,             ///< Acknowledged write plus matching stored-value readback.
    FAILED                 ///< Immutable failed intent; independent later reads cannot resume it.
};
/** Unknown device requirements stay separate from verified register contents. */
enum class CommunicationRequirement : uint8_t {
    UNKNOWN,     ///< Applicable activation/restart/persistence requirement is not established.
    REQUIRED,    ///< Reserved for source-established requirements; not inferred here.
    NOT_REQUIRED ///< Reserved for source-established absence; not inferred here.
};
/** Caller-owned single download and explicit single readback, using existing SDO services.
 * Exact supported change: CL86_C, 1017:00 U16 raw 0 to raw 1000, as observed on the
 * retained bench specimen. No claim covers arbitrary values, disable, other firmware,
 * host-loss action, motion stop or persistent activation. Effects and terminals survive
 * local failure until the caller explicitly replaces this context.
 */
struct CommunicationContext {
    AxisReservation reservation;  ///< Actual continuous exclusion, original route frozen.
    CommunicationReview review;   ///< Owned original review; success never promotes its scope.
    CommunicationRequest request; ///< Owned exact candidate, frozen at preparation.
    CommunicationState state = CommunicationState::EMPTY; ///< Current finite phase.
    ReadOutcome outcome = ReadOutcome::NONE;      ///< Workflow result, separate from write result.
    ReadOutcome writeOutcome = ReadOutcome::NONE; ///< Immutable after the download terminal.
    Status status;              ///< Workflow status, never a health or motion-completion claim.
    Status writeStatus;         ///< Original download status, retained through readback failure.
    ReadOptions options;        ///< Nonzero caller queue/response budgets, not device guarantees.
    uint64_t maximumAgeUs = 0;  ///< Nonzero inclusive baseline/NMT/readback age policy.
    uint64_t startedUs = 0;     ///< Supplied preparation time; zero valid.
    uint64_t servicedUs = 0;    ///< Last accepted mutation time.
    uint64_t stepStartedUs = 0; ///< Earliest allowed admission of current native step.
    uint64_t deadlineUs = 0;    ///< Immutable exclusive cutoff; confirmation cannot extend it.
    uint32_t operation = 0;     ///< Nonzero caller operation/request identity, not on the wire.
    bool requirePreOperational =
        false;                      ///< Frozen service prerequisite; unknown is not Operational.
    bool transmissionNoted = false; ///< Pre-handoff download notice accepted exactly once.
    bool effectsPossible = false;   ///< Possible download withdrew dependent configuration.
    bool prerequisitesWithdrawn = false; ///< Caller must withdraw producer/maps/reference/work too.
    bool writeAcknowledged = false;      ///< Matched SDO acknowledgement, not physical activation.
    bool uncertain = false;     ///< Unknown write/read effects or incomplete register confirmation.
    bool readbackKnown = false; ///< Raw successful upload is retained even on mismatch.
    bool readbackMatched = false; ///< Exact raw 1000 readback before the immutable cutoff.
    uint16_t readbackRaw = 0;     ///< Meaningful only with readbackKnown; not a persistence claim.
    CommunicationRequirement restart = CommunicationRequirement::UNKNOWN; ///< Always unknown here.
    CommunicationRequirement persistence =
        CommunicationRequirement::UNKNOWN; ///< Always unknown here.
    CANOPEN::SdoCompletion baseline;       ///< Owned exact fresh 1017 raw 0 upload, original epoch.
    CANOPEN::SdoCompletion
        writeEvidence; ///< Owned download terminal, meaningful if writeEvidencePresent.
    bool writeEvidencePresent =
        false; ///< Local withdrawal alone does not fabricate a native terminal.
    CANOPEN::SdoCompletion
        confirmationEvidence;         ///< Owned upload terminal when confirmationPresent.
    bool confirmationPresent = false; ///< Confirmation evidence is meaningful.
    /** IDEMPOTENT_SETTING once prepareCommunication succeeds: one absolute 1017 value, confirmed
     * by the explicit readback; writing 1000 again leaves 1000. A repeat needs a new preparation,
     * whose baseline must read raw 0 again. The confirmation step leaves the class unchanged. */
    RetryClass retryClass = RetryClass::NOT_REPEATABLE;
};
/** Checked stored configuration observation, never an effective producer or persistent setting. */
struct CommunicationResult {
    ReadTarget target; ///< Exact next configuration epoch and unchanged route/node epoch.
    uint16_t producerTimeRaw = 0; ///< Matching stored raw 1000; timing remains specimen scoped.
    ReadWindow window; ///< Original confirmation service interval; zero timestamps valid.
    CommunicationScope scope = CommunicationScope::UNQUALIFIED; ///< Original caller review scope.
    CommunicationRequirement restart = CommunicationRequirement::UNKNOWN;     ///< Still unresolved.
    CommunicationRequirement persistence = CommunicationRequirement::UNKNOWN; ///< Still unresolved.
};
/** Prepare only the exact reviewed 1017 raw 0 to 1000 transition, without I/O.
 * @param[out] output Replaced only on success; no input overlap.
 * @param[in] reservation Actual continuous CL86_C owner exclusion, acquired before baseline.
 * @param[in] review Exact target and nonzero fixture/firmware/procedure/authorization records.
 * @param[in] request Only producerTimeRaw=1000; no implicit default or reverse transition.
 * @param[in] baseline Fresh exact U16 successful unqualified/accepted 1017:00 upload of raw 0.
 * @param[in] nmt Actual state; unknown permits only ISOLATED_EXPERIMENT with this service baseline;
 * known state must be fresh qualified PRE_OPERATIONAL. Stopped never becomes serviceable by a read.
 * @param[in] operation Nonzero unique live operation/request identity.
 * @param[in] nowUs Supplied monotonic microseconds, zero valid.
 * @param[in] deadlineUs Immutable exclusive cutoff after nowUs, including queue/response budgets.
 * @param[in] options Nonzero budgets; no identity/count width override or PDO selector.
 * @param[in] maximumAgeUs Nonzero inclusive baseline/NMT/result age cap.
 * @return Local validation only. No write permission, owner reservation, NMT or model is fabricated.
 * Owner premise this profile cannot see: confirmation needs the application's owner to move its
 * reservation to the next configuration epoch after the acknowledged write, and the reference
 * adapter refuses that without current ordinary SDO service or with a pending NMT transition for
 * the node (SdoClient::configurationEligible). Neither follows from the granted baseline or the
 * write. Check it before the download is admitted: after a possible TX a refused migration leaves
 * the write acknowledged, FAILED and uncertain, never confirmed.
 */
Status prepareCommunication(CommunicationContext& output, const AxisReservation& reservation,
                            const CommunicationReview& review, const CommunicationRequest& request,
                            const CANOPEN::SdoCompletion& baseline, const CommunicationNmt& nmt,
                            uint32_t operation, uint64_t nowUs, uint64_t deadlineUs,
                            const ReadOptions& options, uint64_t maximumAgeUs) noexcept;
/** Arm one explicit confirmation after the acknowledged write and actual owner epoch update.
 * @param[in,out] context AWAITING_CONFIRMATION only; failed operations cannot resume.
 * @param[in] live Actual same continuous reservation, not a stale copied lease.
 * @param[in] current Actual adapter target after owner.advanceConfiguration; exactly next config
 * epoch, frozen channel COB-IDs and unchanged node/binding epochs. Core cannot update owner storage;
 * that migration has its own premises (see prepareCommunication).
 * @param[in] nmt Current qualified Pre-operational or experiment's unknown serviceable state.
 * @param[in] nowUs Monotonic supplied time; original deadline and budgets remain unchanged.
 * @return Atomic status. Caller first releases native write result and establishes local retirement.
 */
Status prepareCommunicationConfirmation(CommunicationContext& context, const AxisReservation& live,
                                        const ReadTarget& current, const CommunicationNmt& nmt,
                                        uint64_t nowUs) noexcept;
/** Yield the current single native step, without admission, replay or I/O.
 * @param[in] context Prepared write, explicitly armed readback or terminal context.
 * @param[in] live Actual same reservation.
 * @param[in] current Actual current binding: original before notice, next afterwards.
 * @param[in] nmt Actual current state, rechecked independently by owner before enqueue.
 * @param[in] nowUs Nondecreasing time before active deadline; finite service budgets must fit.
 * @param[out] output Unchanged on refusal; ready=false while awaiting confirmation or terminal.
 * @return Local status; step1 download uses original route/epoch, step2 upload uses next epoch.
 */
Status nextCommunication(const CommunicationContext& context, const AxisReservation& live,
                         const Binding& current, const CommunicationNmt& nmt, uint64_t nowUs,
                         PreparedRead& output) noexcept;
/** Withdraw configuration before possible download handoff, exactly once.
 * @param[in,out] context Active download, untouched on refusal.
 * @param[in] live Actual continuous reservation.
 * @param[in,out] current Actual application binding; configuration generation advances once.
 * @param[in] nmt Actual current state with applicable evidence.
 * @param[in] nowUs Supplied monotonic time before original cutoff, with service budget remaining.
 * @return Atomic local status. Call after admission and before SdoClient::nextTx/handoff.
 * Caller withdraws effective producer confidence, mappings, reference and prepared work at this
 * boundary. This function sends nothing, clears no quarantine and does not update adapter storage.
 */
Status noteCommunicationTransmission(CommunicationContext& context, const AxisReservation& live,
                                     Binding& current, const CommunicationNmt& nmt,
                                     uint64_t nowUs) noexcept;
/** Consume one exact current retained owner terminal, preserving original download evidence.
 * @param[in,out] context WRITING or READING_BACK; invalid input leaves it unchanged.
 * @param[in] live Actual continuous reservation; revoke on reset/rebind/state contradiction.
 * @param[in] current Actual expected application binding.
 * @param[in] evidence Exact matched original/native work, including unsigned abort and effects.
 * @param[in] nowUs Supplied time at least completion and prior mutation; cutoff wins at equality.
 * @return Local consumption status. A failed terminal ends intent permanently, without retry,
 * guessed route, implicit NMT/save/reset or automatic readback. ACK alone awaits explicit work.
 */
Status advanceCommunication(CommunicationContext& context, const AxisReservation& live,
                            const Binding& current, const CANOPEN::SdoCompletion& evidence,
                            uint64_t nowUs) noexcept;
/** Withdraw host work after the owner separately establishes its retirement.
 * @param[in,out] context Nonterminal prepared workflow; terminal contexts cannot be rewritten.
 * @param[in] reason CANCELLED, DEADLINE or INVALIDATED; never a motor stop.
 * @param[in] nowUs Nondecreasing supplied time; deadline wins at equality.
 * @return Atomic local status; possible effects and all earlier terminals remain retained.
 */
Status advanceCommunication(CommunicationContext& context, ReadOutcome reason,
                            uint64_t nowUs) noexcept;
/** Publish only matching complete current stored-value confirmation.
 * @param[in] context Successful acknowledged-and-confirmed workflow.
 * @param[in] live Actual continuous reservation.
 * @param[in] current Actual next-epoch adapter route and unchanged node epoch.
 * @param[in] nowUs Supplied publication time, not before confirmation delivery.
 * @param[out] output Unchanged on failure, staleness, invalidation or overlap.
 * @return Checked raw observation, not active timing, persistence, identity or host-loss behavior.
 */
Status getCommunication(const CommunicationContext& context, const AxisReservation& live,
                        const ReadTarget& current, uint64_t nowUs,
                        CommunicationResult& output) noexcept;

// Prompt 61 node setting (decision 4): one explicit 2203 "CAN ID" write (EN86/ZH86 p18, U16 RW 0..127),
// after a 2203 baseline read. DIP SW1-5 select nodes 1..31 and all OFF means user-defined (p10); DIP
// precedence, when a stored 2203 takes effect and whether a save is needed are documented nowhere, so they
// stay UNKNOWN. Both bench drives read 2203 = 0 at their DIP nodes 1 and 2; trial N3 returns a drive to it.
/** Nodes the caller declares configured on the interface: node n is bit n % 32 of words[n / 32]. */
struct NodeSet {
    uint32_t words[4] = {}; ///< Nodes 0..127; bit 0 of words[0] (node 0) is ignored.
};
/** Caller statements a node setting needs, never inferred from SDO success or reads. */
struct NodeSettingReview {
    ReadTarget target; ///< Exact original route; its endpoint address is the drive's current node.
    /** Nonzero retained operator record of the DIP SW1-5 state below. An explicit statement; no read
     * establishes it. */
    uint32_t dipAttestationRecord = 0;
    /** The attested DIP SW1-5 state as the node it selects: 0 = all OFF (2203 selects the node, p10), 1..31 =
     * the DIP node. Any other value is refused. Recorded and reported only: whether the DIP switches or 2203
     * take precedence is documented nowhere, so no state is refused for it. */
    uint8_t dipState = UINT8_MAX;
    /** Nonzero recorded route back to the current node (the DIP setting or a later 2203 write and how the
     * host reaches the drive meanwhile). */
    uint32_t routeBackRecord = 0;
    NodeSet configured; ///< Every node configured on this interface; the requested node must be absent.
};
/** The 2203 value a node setting read on its original route before its write: the measured value a later
 * explicit restore may write back. */
struct NodeSettingBaseline {
    bool known = false;        ///< A successful 2203 upload before the write supplied raw.
    uint16_t raw = 0;          ///< Raw 2203 before the write; the EDS range is 0..127.
    ReadTarget target;         ///< The original route and node epoch it was read on.
    uint8_t requestedNode = 0; ///< The node the setting that read it requested.
};
/** One explicit candidate; no scan, range sweep or default. */
struct NodeSettingRequest {
    /** New setting: node 1..127, neither the current nor a configured node. Restore: recorded.raw, 0 included. */
    uint8_t node = 0;
    /** Write a recorded baseline back (the measured 2203 = 0, trial N3) instead of a new node: the only way to
     * write 0, the current node or a node the setting moved away from. The same single write, readback and
     * confirmations. */
    bool restore = false;
    /** Restore only: the baseline an earlier node setting read (NodeSettingResult::baseline), known and on the
     * same bus. The drive must now be at the node it was read on or at the node that setting requested. */
    NodeSettingBaseline recorded;
};
/** Finite local workflow phase of the write, never an NMT, route or drive state. */
enum class NodeSettingState : uint8_t {
    EMPTY,            ///< Unprepared.
    READING_BASELINE, ///< The one 2203:00 upload on the original route before the write; nothing written yet.
    WRITING,          ///< The one 2203:00 U16 download on the original route awaits its terminal.
    READING_BACK,     ///< Acknowledged; the one 2203:00 upload on the original route, at the next epoch.
    STORED,           ///< Acknowledged and read back equal on the original route; activation unknown.
    FAILED            ///< Immutable failed intent; nothing is resent.
};
/** The two exact candidates a confirmation may read: never a scan. */
enum class NodeSettingCandidate : uint8_t {
    BEFORE,   ///< The original node on the original route's identifiers.
    REQUESTED ///< The requested node on its default SDO identifiers 0x600 + node and 0x580 + node.
};
/** What one confirmation slot observed. */
enum class NodeSettingAnswer : uint8_t {
    NONE,        ///< Slot unused or still active.
    ANSWERED,    ///< A successful 2203 upload on that candidate route, raw value in raw.
    NOT_ANSWERED ///< The upload failed or was withdrawn: outcome says how; nothing is inferred.
};
/** Most confirmation slots one node setting has (MotorControl-RS prepareCommunicationConfirmation). */
constexpr uint8_t NODE_SETTING_CONFIRMATIONS = 2;
/** One read-only confirmation slot with its own deadline. */
struct NodeSettingConfirmation {
    NodeSettingCandidate candidate = NodeSettingCandidate::BEFORE; ///< The exact candidate read.
    uint32_t operation = 0; ///< Session operation for this upload, separate from the retained write.
    ReadTarget target;       ///< The application's switched host route for that candidate.
    uint64_t startedUs = 0;  ///< Supplied preparation time of the slot.
    uint64_t deadlineUs = 0; ///< The slot's own exclusive cutoff.
    NodeSettingAnswer answer = NodeSettingAnswer::NONE; ///< The slot's observation.
    ReadOutcome outcome = ReadOutcome::NONE;            ///< The slot's terminal cause.
    uint16_t raw = 0;            ///< ANSWERED: the raw 2203 value on that route.
    bool evidencePresent = false; ///< evidence below is meaningful.
    CANOPEN::SdoCompletion evidence; ///< The slot's exact upload terminal.
};
/** Caller-owned 2203 baseline read, single 2203 write, its readback and at most two confirmation slots.
 * All public fields are read-only between calls. */
struct NodeSettingContext {
    AxisReservation reservation; ///< Actual continuous exclusion on the original route, frozen.
    NodeSettingReview review;    ///< Owned original review.
    NodeSettingRequest request;  ///< Owned exact candidate.
    uint8_t beforeNode = 0;      ///< The original route's node, from its endpoint address.
    NodeSettingBaseline baseline; ///< The 2203 value read before the write; known once that read succeeded.
    bool baselineEvidencePresent = false;    ///< baselineEvidence is meaningful.
    CANOPEN::SdoCompletion baselineEvidence; ///< The baseline upload's exact terminal.
    NodeSettingState state = NodeSettingState::EMPTY; ///< Write workflow phase.
    ReadOutcome outcome = ReadOutcome::NONE;      ///< Write workflow result.
    ReadOutcome writeOutcome = ReadOutcome::NONE; ///< Immutable after the download terminal.
    Status status;              ///< Write workflow status, never activation or health.
    ReadOptions options;        ///< Nonzero queue/response budgets, also of every confirmation.
    uint64_t maximumAgeUs = 0;  ///< Nonzero inclusive state-read age policy.
    uint64_t startedUs = 0;     ///< Supplied preparation time.
    uint64_t servicedUs = 0;    ///< Last accepted mutation time.
    uint64_t stepStartedUs = 0; ///< Earliest admission of the current write-workflow step.
    uint64_t deadlineUs = 0;    ///< Immutable exclusive cutoff of the write and its readback.
    uint32_t operation = 0;     ///< Nonzero caller identity, not on the wire.
    bool transmissionNoted = false;      ///< Pre-handoff download notice accepted exactly once.
    bool effectsPossible = false;        ///< The download may have reached the drive.
    bool prerequisitesWithdrawn = false; ///< Dependent configuration, maps and work must be retired.
    bool writeAcknowledged = false;      ///< Matched SDO acknowledgement on the old route, not activation.
    bool uncertain = false;              ///< Unconfirmed stored value; a lost reply keeps it.
    bool readbackKnown = false;          ///< readbackRaw holds the original-route upload.
    uint16_t readbackRaw = 0;            ///< Raw 2203 read back on the original route.
    bool writeEvidencePresent = false;   ///< writeEvidence is meaningful.
    CANOPEN::SdoCompletion writeEvidence; ///< The download's exact terminal.
    uint8_t confirmationsUsed = 0;  ///< Slots consumed, 0..NODE_SETTING_CONFIRMATIONS; never more.
    bool confirmationActive = false; ///< The last slot's upload is active.
    NodeSettingConfirmation confirmations[NODE_SETTING_CONFIRMATIONS]; ///< The slots in order.
    /** Whether the drive needs a restart or another step before it answers at the stored node: no source
     * states it, so always UNKNOWN. */
    CommunicationRequirement activation = CommunicationRequirement::UNKNOWN;
    CommunicationRequirement persistence = CommunicationRequirement::UNKNOWN; ///< Save needed: UNKNOWN.
    /** NOT_REPEATABLE: a node change can move the drive away from the route that would repeat it. */
    RetryClass retryClass = RetryClass::NOT_REPEATABLE;
};
/** Checked result of a node setting; an acknowledgement on the old route is never activation. */
struct NodeSettingResult {
    uint8_t beforeNode = 0;     ///< The original node.
    uint8_t requestedNode = 0;  ///< The requested node, or the restored value.
    bool restore = false;       ///< The write restored a recorded baseline.
    uint8_t dipState = 0;       ///< The attested DIP SW1-5 state (0 all OFF, 1..31 the DIP node).
    /** The 2203 value read before the write; known false when that read failed and nothing was written. */
    NodeSettingBaseline baseline;
    NodeSettingState state = NodeSettingState::EMPTY; ///< Write workflow phase, STORED or FAILED.
    bool writeAcknowledged = false; ///< The download was acknowledged on the old route.
    bool stored = false;        ///< STORED: the old route read back the requested value.
    bool uncertain = false;     ///< The stored value is unconfirmed.
    uint8_t confirmationsUsed = 0; ///< Slots consumed.
    NodeSettingAnswer before = NodeSettingAnswer::NONE;    ///< Latest BEFORE slot's observation.
    NodeSettingAnswer requested = NodeSettingAnswer::NONE; ///< Latest REQUESTED slot's observation.
    /** At least one REQUESTED slot returned the requested 2203 value. This does not
     * establish peer identity, activation or persistence. Check requested for the latest answer. */
    bool answeredOnRequested = false;
    CommunicationRequirement activation = CommunicationRequirement::UNKNOWN;  ///< Always UNKNOWN.
    CommunicationRequirement persistence = CommunicationRequirement::UNKNOWN; ///< Always UNKNOWN.
};
/** Prepare one explicit 2203 node setting atomically, without I/O. The workflow reads the 2203 baseline on
 * the original route first, then writes once and reads back; a failed baseline read ends it before any write.
 * @param[out] output Replaced only on success; no input overlap.
 * @param[in] reservation Actual continuous owner exclusion on the original route, acquired before state.
 * @param[in] review Exact target, nonzero DIP attestation and route-back records, DIP state 0..31, configured
 * nodes.
 * @param[in] request A new setting: node 1..127, neither the current node nor a configured one. A restore:
 * a known recorded baseline on this bus whose node or requested node is the current node, node equal to its
 * raw value (0..127; 0 and the current node admitted), and not another configured node.
 * @param[in] state Fresh clean STATUS and MONITORS read of this boot (the reservation's node epoch)
 * under the reservation: 2100 reports released, with no running, alarm or undocumented bit (project
 * policy: no source gives a state for 2203; a released drive cannot hold torque through a route change).
 * @param[in] operation Nonzero unique live identity.
 * @param[in] nowUs Supplied monotonic microseconds, zero valid.
 * @param[in] deadlineUs Immutable exclusive cutoff of the write and its readback.
 * @param[in] options Nonzero budgets; no width override or PDO selector.
 * @param[in] maximumAgeUs Nonzero inclusive state age cap.
 * @return OK; INVALID_CONFIG with ReadError::ARGUMENT for a missing record, budget, DIP state or candidate or a
 * restore without a known baseline, ReadError::VALUE for a new node 0, above 127, the current or a configured
 * node or a restore value other than the recorded one, ReadError::TARGET for a baseline of another bus or
 * drive, ReadError::STATE for a stale, unclean, enabled or other-boot state read, ReadError::OVERLAP;
 * UNSUPPORTED for another model.
 */
Status prepareNodeSetting(NodeSettingContext& output, const AxisReservation& reservation,
                          const NodeSettingReview& review, const NodeSettingRequest& request,
                          const ReadContext& state, uint32_t operation, uint64_t nowUs,
                          uint64_t deadlineUs, const ReadOptions& options,
                          uint64_t maximumAgeUs) noexcept;
/** Arm one read-only confirmation slot after the write's terminal (MotorControl-RS two-slot rule): an
 * exact candidate, its own deadline, no scan, switch or replay. The application switches its host route
 * first; the candidate is that route.
 * @param[in,out] context STORED, or FAILED after a possible download; no slot active; a slot left.
 * @param[in] candidate The application's route: BEFORE the original identifiers and node, REQUESTED the
 * requested node with identifiers 0x600 + node and 0x580 + node; nonzero node epoch.
 * @param[in] which The candidate it is; REQUESTED is refused for a restored value 0, which has no SDO route.
 * @param[in] nowUs Supplied monotonic time.
 * @param[in] deadlineUs The slot's own exclusive cutoff, with the context's budgets fitting.
 * @param[in] operation Candidate session operation. Zero reuses the original caller identity.
 * @return Atomic status; INVALID_CONFIG with ReadError::STATE without a terminal write, with an active or
 * no remaining slot, ReadError::TARGET for another route, ReadError::TIME for a short deadline.
 */
Status prepareNodeSettingConfirmation(NodeSettingContext& context, const ReadTarget& candidate,
                                      NodeSettingCandidate which, uint64_t nowUs,
                                      uint64_t deadlineUs, uint32_t operation = 0) noexcept;
/** Yield the current single native step without admission, replay or I/O.
 * @param[in] context Prepared write, its readback, an active confirmation or a terminal context.
 * @param[in] live Actual same reservation, checked for the write and its readback; a confirmation slot
 * reads on the application's candidate route and checks only that route's binding.
 * @param[in] current The write's binding (original before the notice, the next configuration epoch
 * afterwards, after the owner moved there) or the active confirmation's route binding.
 * @param[in] nowUs Supplied time before the active deadline with the budgets fitting.
 * @param[out] output Unchanged on refusal; ready=false when nothing is active.
 * @return Local status. Step 1 reads the 2203 baseline, step 2 downloads 2203, step 3 reads it back, steps 4
 * and 5 are the slots.
 */
Status nextNodeSetting(const NodeSettingContext& context, const AxisReservation& live,
                       const Binding& current, uint64_t nowUs, PreparedRead& output) noexcept;
/** Withdraw dependent configuration before the possible download handoff, exactly once.
 * @param[in,out] context WRITING, untouched on refusal.
 * @param[in] live Actual continuous reservation.
 * @param[in,out] current Actual binding; its configuration generation advances once.
 * @param[in] nowUs Supplied time before the cutoff with the budgets remaining.
 * @return Atomic local status; sends nothing.
 */
Status noteNodeSettingTransmission(NodeSettingContext& context, const AxisReservation& live,
                                   Binding& current, uint64_t nowUs) noexcept;
/** Consume the exact terminal of the active step, write, readback or confirmation.
 * @param[in,out] context Active step; invalid input leaves it unchanged.
 * @param[in] original The frozen original reservation; it need not stay live for a confirmation.
 * @param[in] evidence The exact owner terminal of that step.
 * @param[in] nowUs Supplied time at least completion; the active cutoff wins at equality.
 * @return Local status. A failed baseline read ends the intent before any write. A failed write or readback
 * ends it, uncertain after a possible TX, never resent; an acknowledgement on the old route is not
 * activation. A slot's failure is recorded as NOT_ANSWERED and nothing else is yielded.
 */
Status advanceNodeSetting(NodeSettingContext& context, const AxisReservation& original,
                          const CANOPEN::SdoCompletion& evidence, uint64_t nowUs) noexcept;
/** Withdraw the active step after the owner retired it; never a motor command.
 * @param[in,out] context Active step. @param[in] reason CANCELLED, DEADLINE or INVALIDATED.
 * @param[in] nowUs Supplied nondecreasing time; the cutoff wins.
 * @return Atomic status; possible effects and earlier terminals are kept.
 */
Status advanceNodeSetting(NodeSettingContext& context, ReadOutcome reason, uint64_t nowUs) noexcept;
/** Publish the checked node-setting result.
 * @param[in] context A context whose write workflow is STORED or FAILED and no slot is active.
 * @param[out] output Unchanged on refusal.
 * @return OK, or INVALID_CONFIG with ReadError::STATE. Activation and persistence stay UNKNOWN.
 */
Status getNodeSetting(const NodeSettingContext& context, NodeSettingResult& output) noexcept;

} // namespace LICHUAN_C
} // namespace MotorControlCAN
