/** @file ProbeCommissioning.h
 * @brief Three explicit reviewed commissioning workflows over the existing axis/owner path.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <LichuanAxisSession.h>
#include <MotorControlCAN/profiles/lichuan_c/Communication.h>
#include <MotorControlCAN/profiles/lichuan_c/PdoConfiguration.h>
#include <MotorControlCAN/profiles/lichuan_c/Persistence.h>

namespace MotorControlCANExample {
class NodeSupervisor;
class SupervisedTransfer;
/** One armed or retained concrete workflow; never an unrestricted object sender. */
enum class CommissioningKind : uint8_t {
    NONE,          ///< No context is held.
    COMMUNICATION, ///< Native reviewed heartbeat transition and one confirmation.
    PERSISTENCE,   ///< Native one-attempt save or restore factory settings.
    PDO,           ///< Native exact TPDO1 map or event-timer transition and readback.
    NODE_SETTING,  ///< Prompt 61: one 2203 write, its readback and explicit confirmation slots.
    RPDO           ///< Prompt 61: one RPDO map and COB-ID setting with full readback, then explicit sends.
};
/** What startPersistence needs beyond the target: the caller's own command policy (prompt 57). */
struct PersistencePlan {
    /** Its kind selects SAVE or FACTORY_RESTORE; its target must be target(). Guards default as the
     * library's: no review guard, and the restore's backup guard set. */
    MotorControlCAN::LICHUAN_C::PersistenceReview review;
    /** Budgets of the three prerequisite reads. identityWidths applies to the identity read only; the
     * state and motion parameter reads use the declared widths. */
    MotorControlCAN::LICHUAN_C::ReadOptions reads;
    /** Budgets of the one 2300 write: nonzero, declared widths, no PDO. */
    MotorControlCAN::LICHUAN_C::ReadOptions write;
    uint64_t maximumAgeUs = 0;   ///< Nonzero inclusive prerequisite age cap, caller policy.
    uint32_t attemptOrdinal = 0; ///< Caller's nonzero cumulative command number; no hidden count.
};
/** PDO identifiers kept for one physical CAN interface beyond the EDS defaults (S25, 2026-12-16). The application
 * that owns the interface owns this list and keeps it for as long as the interface runs; every commissioning helper
 * on that interface borrows it (ProbeCommissioning::attachPdoIdentifiers, ProbeConsole::attachPdoIdentifiers), so a
 * helper that is replaced or placed again does not lose it. Fixed capacity, no heap. Each entry names one PDO
 * communication record (bus, node, direction and number) and an 11-bit identifier that record may hold.
 *
 * The helper writes it: startRpdo replaces the target node's entries with the live words it reads and adds the
 * identifier the setting writes, in one copy when the setting is requested; release drops what a confirmed
 * readback replaced. The helper reads only the node it sets, so an identifier another tool set on another node is
 * known only when the application adds it here, as an entry of that node; the helper declares every entry on the
 * target's bus. A plain value type: the application may read, add or clear entries while no helper holds a
 * workflow. Entries beyond count are ignored. */
struct KeptPdoIdentifiers {
    enum {
        CAPACITY = 16 ///< Entries; a setting that would need more is refused before any write.
    };
    /** One identifier a PDO communication record may hold. */
    struct Entry {
        uint32_t bus = 0;      ///< Endpoint bus of the node.
        uint32_t node = 0;     ///< Wire node 1..127.
        uint16_t cobId = 0;    ///< 11-bit identifier, 0x001..0x7FF.
        uint8_t number = 0;    ///< PDO 1..4.
        bool transmit = false; ///< True for a TPDO (18xx:01), false for an RPDO (14xx:01).
    };
    Entry entries[CAPACITY]; ///< The first count entries are in use.
    uint8_t count = 0;       ///< Entries in use, 0..CAPACITY.
};
/** What startRpdo needs beyond the target (prompt 61, decision 6). review.target, originalCobId, cobIdSource and the declared identifiers
 * are filled by the helper: every node of the configured SDO channels, every PDO route the services know, the
 * EDS default TPDO identifiers and other RPDO identifiers of those nodes, every identifier of the borrowed
 * KeptPdoIdentifiers on the target's bus, and the target node's live 1400..1403:01 and 1800..1803:01 words. */
struct RpdoPlan {
    MotorControlCAN::LICHUAN_C::RpdoConfigurationReview review;   ///< Scope and the four nonzero records.
    MotorControlCAN::LICHUAN_C::RpdoConfigurationRequest request; ///< RPDO, COB-ID, one reviewed mapping entry, type and timer.
    MotorControlCAN::LICHUAN_C::ReadOptions write;                ///< Budgets of every write and readback.
    uint64_t maximumAgeUs = 0; ///< Nonzero Pre-operational evidence age cap, caller policy.
};
/** What startNodeSetting needs beyond the target (prompt 61, decision 4). Every record is the operator's
 * explicit statement; the helper fills review.target and review.configured itself. */
struct NodeSettingPlan {
    /** dipAttestationRecord and routeBackRecord, both nonzero, and dipState (0 = DIP SW1-5 all OFF, 1..31 the
     * DIP node); target and configured are replaced by the current target and every node of the configured SDO
     * channels. */
    MotorControlCAN::LICHUAN_C::NodeSettingReview review;
    /** A new node 1..127, or restore with node set to the value to write back; for a restore the helper fills
     * recorded with its recordedNodeBaseline. */
    MotorControlCAN::LICHUAN_C::NodeSettingRequest request;
    MotorControlCAN::LICHUAN_C::ReadOptions reads; ///< Budgets of the STATUS and MONITORS read.
    MotorControlCAN::LICHUAN_C::ReadOptions write; ///< Budgets of the write, readback and confirmations.
    uint64_t maximumAgeUs = 0; ///< Nonzero inclusive state age cap, caller policy.
};
/** Optional stationary application storage for three native contexts, with at most one in use.
 * External application code prepares the actual typed context from reviewed specimen/baseline
 * evidence, then arms and explicitly requests it at that exact supplied preparation time. No
 * baseline/read grant, fixture review, model, NMT state or physical fact is manufactured here.
 *
 * Call service after the sole owner's application turn. Route this helper's exact downloads
 * through preflight in Transport::beforeTransmit. Service returns after consuming each terminal
 * and after migration/confirmation preparation, so an external reviewed caller can inspect the
 * native context and supply the exact next one-use service permission before the next admission.
 * This class never authorizes an experiment, services the owner, receives frames, retries, saves
 * implicitly, restores host records or installs/requalifies a PDO map/sample.
 *
 * At the first admitted download it conservatively withdraws affected adapter caches. At its
 * exact possible-TX boundary it invokes the native notice on the actual application binding.
 * Additional application coordinate/reference caches must reject that changed epoch. All calls
 * are serialized by one cooperative application context; resources and this object stay still.
 */
class ProbeCommissioning {
  public:
    enum {
        RPDO_LIVE_READS = 8 ///< startRpdo's live COB-ID reads: 1400..1403:01, then 1800..1803:01 (S25).
    };
    /** Attach the worker's existing per-route policy/attempt storage.
     * @param supervisor Current node policies. @param rows Stationary shared rows. @param count Number of rows. */
    void attachTransferSupervisor(NodeSupervisor& supervisor, SupervisedTransfer* rows, unsigned count) noexcept {
        supervisor_ = &supervisor;
        transfers_ = rows;
        transferCount_ = count;
    }
    /** Borrow the same stationary owner graph; construction performs no work.
     * @param[in] owner Sole physical CAN owner, outlives this helper.
     * @param[in] services The exact service store owned by owner, outlives this helper.
     * @param[in,out] session Open existing axis session; used exclusively while retained.
     * @param[in,out] current Actual application target, advanced once before possible write TX.
     * It outlives this helper; do not pass a disposable copy or replace it during active work.
     */
    ProbeCommissioning(MotorControlCANOwner::CanBusOwner& owner,
                       MotorControlCAN::CANOPEN::SdoClient& services, AxisSession& session,
                       MotorControlCAN::LICHUAN_C::ReadTarget& current) noexcept;
    /** @param owner Expected sole owner. @return True only for this exact owner/native graph. */
    bool usesOwner(const MotorControlCANOwner::CanBusOwner& owner) const noexcept {
        return &owner == &owner_ && owner_.usesServices(services_) && session_.usesOwner(owner_);
    }
    ProbeCommissioning(const ProbeCommissioning&) = delete;            ///< Stationary resources.
    ProbeCommissioning& operator=(const ProbeCommissioning&) = delete; ///< No live-handle copies.
    /** Copy one actual pristine output of prepareCommunication, without owner admission.
     * @param[in] prepared Immutable externally prepared context; borrowed only during this call.
     * @return Local status; unchanged while another context is held or for a progressed context.
     * Exact owner/time/native checks follow at requestCommunication. External metadata remains
     * caller evidence; arming cannot authenticate it or grant service permission.
     */
    MotorControlCAN::Status
    armCommunication(const MotorControlCAN::LICHUAN_C::CommunicationContext& prepared) noexcept;
    /** Copy one actual pristine output of prepareSave or prepareFactoryRestore.
     * @param[in] prepared Immutable external context with its distinct kind and full review.
     * @return Same atomic copy-only arming contract as armCommunication. No save/restore occurs.
     */
    MotorControlCAN::Status
    armPersistence(const MotorControlCAN::LICHUAN_C::PersistenceContext& prepared) noexcept;
    /** Copy one actual pristine output of prepareTpdo1Configuration.
     * @param[in] prepared Immutable external exact-transition context and baseline-derived plan.
     * @return Same atomic copy-only arming contract as armCommunication. No map is installed.
     */
    MotorControlCAN::Status
    armPdo(const MotorControlCAN::LICHUAN_C::Tpdo1ConfigurationContext& prepared) noexcept;
    /** Start the armed communication context at its exact external preparation time.
     * @param[in] nowUs Nondecreasing nonwrapping supplied us, zero valid, at least owner time;
     * exactly the armed context's startedUs and servicedUs.
     * @param[in] deadlineUs Exactly its immutable exclusive future cutoff, including confirmation.
     * @return Local/native validation status. Rejection preserves the armed context and owner
     * operation. Success begins the actual next session operation, retains the context and admits
     * no frame yet. Ordinary migration premises are required before the first write can leave.
     */
    MotorControlCAN::Status requestCommunication(uint64_t nowUs, uint64_t deadlineUs) noexcept;
    /** Start the armed distinct persistence intent; success never proves durability.
     * @param[in] nowUs As requestCommunication. @param[in] deadlineUs As requestCommunication.
     * @return Same atomic request contract. Factory restore's external backup/recommissioning
     * review comes from its actual native preparation. A factory restore whose prepared 2100 report
     * (PersistenceContext::before.monitors) is not released is refused with ReadError::STATE before
     * any write, also when startPersistence prepared it. One write only; no rearm/readback/restart.
     */
    MotorControlCAN::Status requestPersistence(uint64_t nowUs, uint64_t deadlineUs) noexcept;
    /** Prepare and start a save or a factory restore here, with no external arm (prompt 57). Only this
     * call starts it: nothing here saves on startup, selection, probe or recovery. The helper reads
     * identity, then STATUS and MONITORS, then MOTION_PARAMETERS through the session, each under its own
     * operation, and when the last read completes prepares the context with prepareSave or
     * prepareFactoryRestore and requests it at that time. Everything runs under deadlineUs; service
     * drives it. A read failure or a preparation refusal ends it before any write, with
     * preparationStatus. The write then follows requestPersistence's contract: one 2300 write, never
     * repeated, its acknowledgement not persistence.
     * @param[in] plan Copied review, budgets, age cap and attempt number.
     * @param[in] nowUs Nondecreasing supplied us, at least owner time.
     * @param[in] deadlineUs Immutable exclusive cutoff of the reads and the write together.
     * @return Local status; the review is checked first (validatePersistenceReview), so a set guard
     * without its record, such as the restore's default backup guard, refuses before any read. Refused
     * while another context is held or the session is busy. Success admits nothing yet.
     */
    MotorControlCAN::Status startPersistence(const PersistencePlan& plan, uint64_t nowUs,
                                             uint64_t deadlineUs) noexcept;
    /** Start the armed exact TPDO1 transition; no arbitrary map, value or identifier edit exists.
     * @param[in] nowUs As requestCommunication. @param[in] deadlineUs As requestCommunication.
     * @return Same atomic request contract. Native current qualified Pre-operational evidence
     * and ordinary migration premises are rechecked; map contents never qualify delayed samples.
     */
    MotorControlCAN::Status requestPdo(uint64_t nowUs, uint64_t deadlineUs) noexcept;
    /** Prepare and start one explicit 2203 node setting here (prompt 61). The helper reads STATUS and MONITORS
     * through the session under its own operation, then prepares with prepareNodeSetting at that time and
     * requests it, as startPersistence does. A failed read or a refusal ends it before any write, with
     * preparationStatus. The console command is the explicit authority for exactly these transfers: the
     * helper grants each one once. The 2203 baseline read, one download, its readback at the next epoch;
     * nothing is resent. A restore writes recordedNodeBaseline back and is refused while none is recorded,
     * also after a released STORED restore retired it (nodeBaselineRetired).
     * @param[in] plan Copied records, node, budgets and age cap.
     * @param[in] nowUs Nondecreasing supplied us, at least owner time.
     * @param[in] deadlineUs Immutable exclusive cutoff of the read, the write and its readback.
     * @return Local status; refused while another context is held or the session is busy.
     */
    MotorControlCAN::Status startNodeSetting(const NodeSettingPlan& plan, uint64_t nowUs,
                                             uint64_t deadlineUs) noexcept;
    /** Arm one read-only slot on the current session. The console can carry a released terminal
     * to the same axis after an explicit host rebind and an independent identity check.
     * No implicit switch, scan, write or inference of activation.
     * @param[in] which The candidate. @param[in] nowUs Supplied us.
     * @param[in] deadlineUs Exclusive cutoff for the new session operation, independent of the write.
     * @return Local status; service then reads the slot to its terminal.
     */
    MotorControlCAN::Status confirmNodeSetting(MotorControlCAN::LICHUAN_C::NodeSettingCandidate which,
                                               uint64_t nowUs, uint64_t deadlineUs) noexcept;
    /** Prepare and start one RPDO setting here (prompt 61, S25): check it against every identifier known, read the
     * target node's live COB-IDs, check it again with them, then prepareRpdoConfiguration on the current target
     * with current qualified Pre-operational evidence and the request at once. The helper grants each transfer
     * once, as for the node setting. Nothing is saved.
     *
     * First the request is checked (checkRpdoConfiguration, without preparing work) against the identifiers RpdoPlan
     * names without the live words; a collision with any of them refuses here, before any read. Then eight
     * reads, each under its own session operation and one-use grant: 1400..1403:01, then 1800..1803:01, each the
     * :01 word alone (CommunicationGroup::RPDO_COB_ID and TPDO_COB_ID). A failed read ends it before any write,
     * with preparationStatus. A live word with bit 29 set (a 29-bit frame) is never an 11-bit identifier and is
     * not declared; one with bit 29 clear and any of bits 11..28 set ends it before any write (ReadError::VALUE).
     * Every other live identifier is declared, enabled or not, except the RPDO being set, whose value this
     * setting replaces. Its fresh SDO word supplies the old ID for invalidation. The EDS defaults stay declared, because whether 14xx:01 or 18xx:01 survives a restart is
     * not established. The final prepareRpdoConfiguration refuses a collision with a live identifier before any
     * write, as preparationStatus (ReadError::CORRELATION).
     *
     * The borrowed KeptPdoIdentifiers (attachPdoIdentifiers) is published in one copy when the request
     * succeeds: the target node's entries are replaced by its live identifiers that differ from the EDS default,
     * and both its original and requested identifiers stay reserved during the change. When
     * the setting is released, a full matching readback removes that RPDO's other entries; a setting whose
     * first write never left removes the entry this start added; any other ending keeps both, since the RPDO
     * may hold either value.
     * @param[in] plan Copied review, request, budgets (also of the eight reads) and age cap.
     * @param[in] nowUs Supplied us. @param[in] deadlineUs Cutoff of the reads, the writes and the readback.
     * @return Local status; a refusal leaves nothing held and nothing read. Refused (ReadError::ARGUMENT) with
     * no attached list. More identifiers in use than RPDO_DECLARED_PDO_IDS are refused (ReadError::ARGUMENT),
     * never cut, here or after the reads. A list that cannot take this node's live identifiers and the new one
     * (KeptPdoIdentifiers::CAPACITY) ends it after the reads, before any write (ReadError::ARGUMENT). */
    MotorControlCAN::Status startRpdo(const RpdoPlan& plan, uint64_t nowUs, uint64_t deadlineUs) noexcept;
    /** Borrow the application's identifier list for this physical CAN interface (S25). startRpdo refuses until
     * one is attached. Sends nothing.
     * @param identifiers Stationary application storage that outlives this helper.
     * @return False, unchanged, while a workflow is held and the list differs from the one attached. */
    bool attachPdoIdentifiers(KeptPdoIdentifiers& identifiers) noexcept {
        if (identifiers_ != &identifiers && kind_ != CommissioningKind::NONE)
            return false;
        identifiers_ = &identifiers;
        return true;
    }
    /** @return The borrowed identifier list, or null before attachPdoIdentifiers. */
    const KeptPdoIdentifiers* pdoIdentifiers() const noexcept { return identifiers_; }
    /** Admit one controlword frame on the held, confirmed RPDO (prepareRpdoControlword, CanBusOwner::admitRpdo).
     * Refused before TX unless the held RPDO setting of that number succeeded with a controlword-only readback on
     * this binding and node epoch and the owner still holds its reservation: a boot-up after the readback refuses
     * it, also when the application has moved its target to the new epoch. Reads the application ran on that
     * shared reservation since do not end it; a new configuration epoch or a reopened session does. A transmitted
     * frame is controller evidence only, never drive acceptance.
     * @param[in] number RPDO 1..4, the held setting's. @param[in] word 0006 or 000B.
     * @param[in] nowUs Supplied us. @param[in] deadlineUs Handoff cutoff.
     * @param[out] output The owner's admission on success. @return Local status. */
    MotorControlCAN::Status sendRpdo(uint8_t number, MotorControlCAN::LICHUAN_C::RpdoControlword word,
                                     uint64_t nowUs, uint64_t deadlineUs,
                                     MotorControlCANOwner::RpdoRequestId& output) noexcept;
    /** Submit one isolated target-only RPDO2 on the confirmed route. No SYNC or controlword is sent.
     * @param[in] trialRecord Current external release and standstill attestation for this trial.
     * @param[in] pulses Signed marker, -1, 0 or 1 command pulses.
     * @param[in] nowUs Current time in us. @param[in] deadlineUs Handoff cutoff.
     * @param[out] output Owner admission, unchanged on failure.
     * @return Local status only. Check final transmission before any explicit SYNC.
     */
    MotorControlCAN::Status sendTargetMarker(uint32_t trialRecord, int32_t pulses, uint64_t nowUs,
                                            uint64_t deadlineUs, MotorControlCANOwner::RpdoRequestId& output) noexcept;
    /** Admit the isolated RPDO4 experiment once, after a fresh Operational heartbeat with SYNC disarmed.
     * @param trialRecord Matching map's nonzero trial ID.
     * @param released8050Record External fresh standstill and release evidence for prepareRpdoShutdownTrial.
     * @param nowUs Current owner time in microseconds.
     * @param deadlineUs Exclusive local submission cutoff. Cannot retract a submitted frame.
     * @param[out] output Owner admission, unchanged on refusal.
     * @return Local status only. Check final TX before any explicit SYNC. No automatic replay. */
    MotorControlCAN::Status sendShutdownTrial(uint32_t trialRecord, uint32_t released8050Record, uint64_t nowUs,
                                             uint64_t deadlineUs, MotorControlCANOwner::RpdoRequestId& output) noexcept;
    /** Check the held RPDO2 experiment before the application starts a read, then grant
     * only its exact 607A upload. The read cannot establish when a marker took effect.
     * @param session Selected axis sharing the held map's reservation.
     * @param trialRecord Fresh external attestation of release and standstill for this trial.
     * @param nowUs Current owner time in microseconds.
     * @param upload Null for preflight, otherwise the single prepared upload.
     * @return Refusal before TX on wrong trial, stale binding, unqualified state or grant failure.
     */
    MotorControlCAN::Status reviewTargetInspection(const AxisSession& session, uint32_t trialRecord,
        uint64_t nowUs, const MotorControlCAN::CANOPEN::SdoTransfer* upload = nullptr) noexcept;
    /** Progress one concrete phase after the ordinary application owner/session service turn.
     * @param[in] nowUs Nondecreasing supplied us, at least owner time. Cutoff equality is expired.
     * @return Local progression status, separate from native terminal outcome. Consumes at most
     * one exact terminal, or migrates/prepares confirmation, or admits one yielded service per
     * call. Retained native write/partial effects and uncertainty survive every later failure.
     * Full result capacity waits under the original cutoff. No owner service or permission grant.
     */
    MotorControlCAN::Status service(uint64_t nowUs) noexcept;
    /** Exact handoff guard; call inside owner's beforeTransmit for this helper's work.
     * @param[in] sequence Actual reservation of the pending work.
     * @param[in] transfer Exact borrowed pending download; unrelated work is rejected.
     * @param[in] nowUs Owner turn's supplied us.
     * @return True only after current owner/native checks and the appropriate note...Transmission
     * updated the actual binding. Performs no owner/service-store mutation or I/O. A false result
     * must not be overridden by a permissive session fallback for the same download.
     */
    bool preflight(MotorControlCANOwner::SequenceId sequence,
                   const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t nowUs) noexcept;
    /** Recheck SYNC exclusion before submitting an adapter-held trial download.
     * @param[in] transfer Exact borrowed download, after preflight.
     * @return False if this trial lost exclusion or was withdrawn. Unrelated transfers
     * pass this check and still require their own permissions. No TX notice or I/O. */
    bool trialAllowsDownload(const MotorControlCAN::CANOPEN::SdoTransfer& transfer) const noexcept;
    /** Withdraw remaining local intent; never a motor stop, rollback or command replay.
     * @param[in] nowUs Nondecreasing supplied us, at least owner time.
     * @return False unchanged unless active. An admitted terminal stays correlated until it
     * settles; preflight refuses any still-unsent download. Current uploads may settle/timeout
     * under the original deadline before local withdrawal finishes.
     */
    bool cancel(uint64_t nowUs) noexcept;
    /** Explicitly follow terminal configuration with the same AxisSession object.
     * @param[in] nowUs Nondecreasing supplied us, at least owner time.
     * @return Local status. Waits for actual local TX retirement, then advances an eligible idle
     * owner and closes/reopens the session on current, preserving object-life motion fences.
     * A changed/uncertain restore route needs external reconciliation; no route is guessed.
     * ProbeApp selection separately adopts current. No PDO evidence/producer timing is reinstated.
     */
    MotorControlCAN::Status finishBinding(uint64_t nowUs) noexcept;
    /** Discard inspected armed or terminal history; never active/pending work.
     * @return False unchanged while active. Success does not repair binding/uncertainty,
     * quarantine, durable state or PDO sample qualification; bindingStatus remains visible.
     * A released RPDO setting's identifier stays in the borrowed KeptPdoIdentifiers (startRpdo); a full
     * matching readback removes that RPDO's other entries, a setting whose first write never left removes its own.
     */
    bool release() noexcept;
    /** @return Which concrete native context is held, including an armed unrequested plan. */
    CommissioningKind kind() const noexcept { return kind_; }
    /** @return True while an unrequested pristine context is held. */
    bool armed() const noexcept { return kind_ != CommissioningKind::NONE && !retained_; }
    /** @return True while startPersistence's, startNodeSetting's or startRpdo's own reads run, before its context
     * exists. */
    bool preparing() const noexcept { return preparing_; }
    /** @return Why a self-prepared persistence, node setting or RPDO setting ended before its write was prepared
     * or requested; OK otherwise. persistence(), nodeSetting() or rpdo() then returns an EMPTY context. Expires on
     * release. */
    const MotorControlCAN::Status& preparationStatus() const noexcept { return preparationStatus_; }
    /** @return The operation identity of the held workflow: the armed or retained context's, or for a
     * self-prepared persistence, node setting or RPDO setting while it reads or after it ended before its write,
     * the identity its first write runs or would have run under; zero when none. */
    uint32_t heldOperation() const noexcept {
        return preparing_ || !preparationStatus_.isOk() ? plannedOperation_ : operation();
    }
    /** @return True from successful request through explicit release. */
    bool retained() const noexcept { return retained_; }
    /** @return True while native intent or one admitted terminal is unsettled. */
    bool active() const noexcept;
    /** @return Borrowed matching armed/retained context, otherwise null; expires on release.
     * Native original write evidence, scope, partial effects and unknown requirements remain intact.
     */
    const MotorControlCAN::LICHUAN_C::CommunicationContext* communication() const noexcept;
    /** @return The held node-setting context, or nullptr for another kind. */
    const MotorControlCAN::LICHUAN_C::NodeSettingContext* nodeSetting() const noexcept;
    /** @return The 2203 baseline of the last released new node setting that read one, including a released
     * confirmation answered on a newly identified route, or the one taken with adoptNodeBaseline.
     * Unknown initially. It names the drive and boot it was read on. A restore writes it
     * back and never replaces it with another value. Releasing a restore that ended STORED (acknowledged and
     * read back equal on the original route) retires it (2026-12-11): it becomes known false and
     * nodeBaselineRetired() true, because nothing is left to write back. A restore that failed, stayed
     * uncertain or never prepared keeps it. */
    const MotorControlCAN::LICHUAN_C::NodeSettingBaseline& recordedNodeBaseline() const noexcept {
        return recordedBaseline_;
    }
    /** @return Host binding generation that may restore this baseline, zero when unknown. */
    uint32_t baselineBindingGeneration() const noexcept { return baselineGeneration_; }
    /** @return True when the last recorded or adopted baseline was retired by a released, STORED restore; false
     * before any baseline and from the next released new setting that records one or the next successful
     * adoptNodeBaseline. Tells a retired baseline apart from one never recorded, so that an application that
     * keeps a copy (BenchConsole::keptBaseline) can drop it: a helper that never held one, for example after
     * a refused adoption, reports false. A refused adoption or a set whose baseline read failed leaves it
     * unchanged. Pure. */
    bool nodeBaselineRetired() const noexcept { return baselineRetired_; }
    /** Take a baseline that an earlier helper recorded and its application kept after that helper ended
     * (2026-12-10: the S2 keeps one per node while its record arena serves other records). A later
     * `node-setting restore` then writes it back as if this helper had recorded it. Sends nothing.
     * Refused, unchanged, unless this helper is idle (no context, nothing retained or preparing, no
     * preparation failure) and holds no known baseline of its own (one retired by a restore does not count),
     * and unless the baseline is known and passes the drive checks prepareNodeSetting makes for a restore:
     * the same bus as this helper's target, whose node is the node the baseline was read on or the node its
     * setting requested. The value and the drive's state are checked again by that preparation, as for an
     * own baseline.
     * @param baseline A recordedNodeBaseline() of an earlier helper, copied.
     * @return True when it is now recordedNodeBaseline(); nodeBaselineRetired() is then false. */
    bool adoptNodeBaseline(const MotorControlCAN::LICHUAN_C::NodeSettingBaseline& baseline) noexcept;
    /** @return The held RPDO context, or nullptr for another kind. */
    const MotorControlCAN::LICHUAN_C::RpdoConfigurationContext* rpdo() const noexcept;
    /** @return Matching armed/retained native history, otherwise null; expires on release.
     * Verification remains a separate call to verifyPersistence on caller-owned history/evidence.
     */
    const MotorControlCAN::LICHUAN_C::PersistenceContext* persistence() const noexcept;
    /** @return Matching armed/retained native history, otherwise null; expires on release. */
    const MotorControlCAN::LICHUAN_C::Tpdo1ConfigurationContext* pdo() const noexcept;
    /** @return Borrowed actual application target, including a withdrawn configuration epoch. */
    const MotorControlCAN::LICHUAN_C::ReadTarget& target() const noexcept { return current_; }
    /** @return Exact last consumed native terminal, or null; expires on release/request. */
    const MotorControlCAN::CANOPEN::SdoCompletion* lastCompletion() const noexcept {
        return completionPresent_ ? &completion_ : nullptr;
    }
    /** @return Last application-boundary refusal, independent of native outcome/health. */
    const MotorControlCAN::Status& bindingStatus() const noexcept { return bindingStatus_; }

  private:
    NodeSupervisor* supervisor_ = nullptr;
    SupervisedTransfer* transfers_ = nullptr;
    SupervisedTransfer* managedWrite_ = nullptr;
    unsigned transferCount_ = 0;
    MotorControlCANOwner::CanBusOwner& owner_;
    MotorControlCAN::CANOPEN::SdoClient& services_;
    AxisSession& session_;
    MotorControlCAN::LICHUAN_C::ReadTarget& current_;
    MotorControlCAN::LICHUAN_C::CommunicationContext communication_;
    MotorControlCAN::LICHUAN_C::NodeSettingContext node_; // NODE_SETTING's context.
    MotorControlCAN::LICHUAN_C::RpdoConfigurationContext rpdo_; // RPDO's context.
    KeptPdoIdentifiers* identifiers_ = nullptr; // The application's list (attachPdoIdentifiers).
    RpdoPlan rpdoPlan_;                          // startRpdo's copied plan while the live reads run.
    MotorControlCAN::LICHUAN_C::CommunicationReadContext liveRead_; // The current live COB-ID read.
    uint32_t liveCobIds_[RPDO_LIVE_READS] = {}; // 1400..1403:01, then 1800..1803:01, as read.
    bool rpdoAdded_ = false; // startRpdo added the setting's own entry to identifiers_.
    // The console can request one priming SYNC and one after a successful 0006 TX.
    // A failed or uncertain transmission consumes its slot. Releasing its result cannot rearm it.
    friend class ProbeConsole;
    MotorControlCAN::Status beginNodeConfirmation(MotorControlCAN::LICHUAN_C::NodeSettingContext& retained,
        MotorControlCAN::LICHUAN_C::NodeSettingCandidate which, uint64_t now, uint64_t cutoff) noexcept;
    enum class ShutdownPhase : uint8_t { READY, PRIMING, PRIMED, SUBMITTED, SENT, FINISHED };
    ShutdownPhase shutdownPhase_ = ShutdownPhase::READY;
    uint32_t shutdownGeneration_ = 0;
    bool shutdownTrial() const noexcept {
        return kind_ == CommissioningKind::RPDO && rpdoPlan_.review.shutdownTrialRecord;
    }
    bool shutdownSyncAllowed(uint64_t nowUs) const noexcept;
    MotorControlCAN::Status trialOperational(uint64_t nowUs) const noexcept;
    void keepRpdo() noexcept;
    MotorControlCAN::Status submitRpdo(uint8_t number, MotorControlCAN::LICHUAN_C::RpdoControlword word,
                                      uint32_t trialRecord, int32_t pulses, uint32_t released8050Record,
                                      uint64_t nowUs, uint64_t deadlineUs,
                                      MotorControlCANOwner::RpdoRequestId& output) noexcept;
    bool rpdoIdentifiers(const MotorControlCAN::LICHUAN_C::RpdoConfigurationRequest& request, bool live,
                         MotorControlCAN::LICHUAN_C::RpdoInterfaceIdentifiers& output) const noexcept;
    MotorControlCAN::Status finishRpdoPreparation(uint64_t nowUs) noexcept;
    MotorControlCAN::Status publishLiveCobId(uint64_t nowUs) noexcept;
    NodeSettingPlan nodePlan_;                           // startNodeSetting's copied plan.
    MotorControlCAN::LICHUAN_C::NodeSettingBaseline recordedBaseline_; // Kept at release of a new setting.
    uint32_t baselineGeneration_ = 0;
    bool baselineRetired_ = false; // A released STORED restore wrote recordedBaseline_ back and cleared it.
    uint32_t grantOperation_ = 0;                        // The last node-setting transfer granted.
    uint8_t grantStep_ = 0;
    bool grantNodeSetting(const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t nowUs) noexcept;
    MotorControlCAN::LICHUAN_C::PersistenceContext persistence_;
    MotorControlCAN::LICHUAN_C::Tpdo1ConfigurationContext pdo_;
    MotorControlCAN::LICHUAN_C::PersistencePrerequisites prior_; ///< startPersistence's own reads.
    PersistencePlan plan_;
    MotorControlCAN::Status preparationStatus_;
    uint64_t planDeadlineUs_ = 0;
    uint32_t plannedOperation_ = 0;
    uint8_t prepareStep_ = 0; ///< 0 identity, 1 state, 2 motion parameters; for RPDO the live read 0..7.
    bool preparing_ = false;
    bool readPending_ = false;
    MotorControlCAN::LICHUAN_C::AxisReservation live_;
    MotorControlCANOwner::SequenceId sequence_;
    MotorControlCAN::CANOPEN::SdoTransfer expected_;
    MotorControlCAN::CANOPEN::SdoCompletion completion_;
    MotorControlCAN::Binding submittedBinding_;
    MotorControlCAN::Status bindingStatus_;
    CommissioningKind kind_ = CommissioningKind::NONE;
    uint64_t lastUs_ = 0;
    uint8_t producer_ = 0;
    bool retained_ = false;
    bool pending_ = false;
    bool withdrawn_ = false;
    bool ownerFollowed_ = false;
    bool sessionFollowed_ = false;
    bool resumedNode_ = false; // A released write now being observed on a successor binding.
    bool snapshotsWithdrawn_ = false;
    bool completionPresent_ = false;
    bool timeValid(uint64_t nowUs) const noexcept;
    bool nativeActive() const noexcept;
    bool effectsPossible() const noexcept;
    uint64_t deadline() const noexcept;
    uint32_t operation() const noexcept;
    const MotorControlCAN::LICHUAN_C::AxisReservation& reservation() const noexcept;
    int slot() const noexcept;
    bool reservationCurrent() const noexcept;
    bool settingReservationCurrent() const noexcept;
    bool currentNmt(MotorControlCAN::LICHUAN_C::CommunicationNmt& output) const noexcept;
    bool configurationEligible(uint64_t nowUs) const noexcept;
    MotorControlCAN::Status request(CommissioningKind kind, uint64_t nowUs,
                                    uint64_t deadlineUs) noexcept;
    MotorControlCAN::Status sessionReservation(MotorControlCAN::LICHUAN_C::AxisReservation& output) const noexcept;
    MotorControlCAN::LICHUAN_C::ReadContext& prerequisite() noexcept;
    MotorControlCAN::Status startPrerequisite(uint64_t nowUs) noexcept;
    MotorControlCAN::Status servicePreparation(uint64_t nowUs) noexcept;
    MotorControlCAN::Status failPreparation(const MotorControlCAN::Status& status) noexcept;
    MotorControlCAN::Status next(uint64_t nowUs,
                                 MotorControlCAN::LICHUAN_C::PreparedRead& output) const noexcept;
    MotorControlCAN::Status withdraw(MotorControlCAN::ReadOutcome reason, uint64_t nowUs) noexcept;
    MotorControlCAN::Status withdrawSnapshots(uint64_t nowUs) noexcept;
    MotorControlCAN::Status followOwner(uint64_t nowUs) noexcept;
};
} // namespace MotorControlCANExample
