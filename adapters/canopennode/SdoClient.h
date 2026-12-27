/** @file SdoClient.h
 * @brief Optional cooperative CANopenNode adapter; not an installed-core dependency.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <MotorControlCAN/canopen/SdoTransfer.h>
#include "Capacity.h"
#include "NetworkState.h"
#include "Nmt.h"
#include "PdoState.h"
#include "301/CO_SDOclient.h"
#include "301/CO_NMT_Heartbeat.h"

namespace MotorControlCANOwner { class CanBusOwner; }

namespace MotorControlCAN {
namespace CANOPEN {
class SdoClient;
/** Nonwrapping local handle; no field is transmitted on CAN. */
struct SdoRequestId {
    const SdoClient* owner = nullptr; ///< Stationary originating adapter, valid for its lifetime.
    uint8_t channel = 0; ///< Fixed physical channel slot.
    uint32_t generation = 0; ///< Nonzero local admission number; exhaustion rejects admission.
};
/** Per-frame handoff identity, protecting controller reports from stale work. */
struct SdoTxId {
    SdoRequestId request; ///< Exact owning admission.
    uint32_t frame = 0; ///< Nonzero monotonic frame number within this admission.
};
/** What the server did for one terminal, before bus-level faults are considered (prompt 55,
 * guide rule C3). The application owner adds those and the local closure reason and publishes
 * the evidence class; this adapter states only what it saw on the request's own route.
 */
enum class SdoAnswer : uint8_t {
    NONE,    ///< No frame from the server after a request frame possibly left, and no confirmed frame waited for one: a local end.
    FRAME,   ///< A frame on the response identifier arrived after the latest request frame possibly left (not after a best-effort stop): the server is present, whatever the frame said.
    NO_FRAME ///< A response timeout while the latest request frame, confirmed by a positive TX report, waited, with no frame on the response identifier since it left.
};
/** Premises a reopening (a drain marker or the accepted no-marker settlement) rests on.
 * Both default false, so a route stays blocked unless they are stated. No retained source
 * establishes the second (Q18): the application owner's CanBusOwner reuse policy states both as
 * an accepted risk, never as established fact, and this adapter cannot tell the difference.
 */
struct SdoDrainPremises {
    bool soleClient = false;    ///< This host is the only SDO client on these COB-IDs.
    bool orderedServer = false; ///< The server answers one request at a time and in order (Q18).
};
/** Bounded optional stack adapter extracted from the prompt-6 channel storage.
 * CHANNELS physical channels (Capacity.h, default two), each with one active/retained request, one 32-byte
 * upstream FIFO, owned 32-byte upload and retirable software TX staging.
 * One cooperative application context dispatches every frame on this interface.
 * No controller I/O, heap, clock reads, automatic retries, ISR use or reentrancy.
 * Contexts cannot move while callback pointers/handles exist. Application TX
 * acceptance may already permit transmission; nextTx conservatively marks that
 * boundary before returning bytes. Quarantine survives release and all tokens; only
 * a reopening on stated premises ends it: a drain marker, or the accepted no-marker
 * settlement (settleWithoutMarker), each followed by reopenAfterDrain.
 * A response timeout after possible transmission stages one client abort 0x05040000
 * (cleanup only; see nextTx and SdoCompletion::clientAbortQueued).
 * Every exchange requires a qualified peer/controller premise that old responses
 * cannot arrive as a later exchange's reply. This includes individual segments
 * within one transfer; a repeated toggle or host token cannot establish freshness.
 */
class SdoClient {
public:
    /** Fixed storage capacities, independent of the number of network nodes or PDOs.
     * CHANNELS and PDO_ROUTES come from the application's capacity set (Capacity.h); the whole
     * application is compiled with one set. NETWORK_HISTORY is a fixed diagnostic bound.
     */
    enum { CHANNELS = AdapterCapacity::SDO_CHANNELS, ///< Channels on this physical interface, slots 0..CHANNELS-1.
           NETWORK_HISTORY = 4, ///< Copied passive/unknown frame records; overflow drops newest.
           PDO_ROUTES = AdapterCapacity::PDO_ROUTES ///< Permanently bound PDO wire routes on this interface; distinct from profile set count.
    };
    SdoClient() = default; ///< Initializes storage without configuring or transmitting a route.
    SdoClient(const SdoClient&) = delete; ///< Callback addresses and owner identities cannot be copied.
    SdoClient& operator=(const SdoClient&) = delete; ///< Assignment cannot transfer live ownership.

    /** @return True for a configured network, SDO or PDO route, or a reserved node address.
     * Includes routes that have no application sequence or bound axis. No time, I/O or mutation.
     */
    bool hasCanopenConfiguration() const noexcept;
    /** Report a claimed identifier at this adapter boundary.
     * Includes configured routes, fixed standard service identifiers and the default set of
     * each configured or reserved node. Unconfigured remote COB-IDs still need actual readback.
     * @param id Classical CAN identifier. @param extended True for 29-bit format.
     * @return True if the specified identifier and format are reserved locally.
     */
    bool canopenIdentifierClaimed(uint32_t id, bool extended) const noexcept;

    /** Admit one explicit manager request, without TX or remote state changes.
     * @param[in] work Copied command, bus/target and immutable future budgets.
     * Every local SDO binding must have an existing network anchor. Membership
     * is frozen until release; no node-zero binding is created for broadcast.
     * @param[in] nowUs Nondecreasing caller microseconds.
     * @param[out] id Published on success only; no overlap with work or owner.
     * @return False atomically on invalid target, occupied result, pending target,
     * stale epoch, controller failure, invalid budget, a retry class other than
     * RetryClass::MOTION_LIKE, or generation exhaustion.
     */
    bool admitNmt(const NmtTransfer& work, uint64_t nowUs, NmtRequestId& id);
    /** Yield the one native-producer frame, conservatively marking possible TX.
     * @param[in] id Exact live admission.
     * @param[in] nowUs Same clock; cutoffs win at equality.
     * @param[out] frame Owned copy, unchanged on failure; no overlap with owner/id.
     * @return True once only. Lifecycle effects execute before returning bytes.
     * Serialize canTransmitNmt/enqueue with receive/lifecycle; never replay.
     */
    bool nextNmtTx(NmtRequestId id, uint64_t nowUs, Frame& frame);
    /** Check an unconfirmed live NMT handoff without mutation or clock reads.
     * @param[in] id Exact current handoff/admission.
     * @param[in] nowUs Same clock, at least last mutation and before deadline.
     * @return False after cancellation, deadline, TX confirmation or invalidation.
     */
    bool canTransmitNmt(NmtRequestId id, uint64_t nowUs) const;
    /** Record actual TX and publish local TRANSMITTED terminal, never remote state.
     * @param[in] id Exact live handed-off request.
     * @param[in] nowUs Same clock; deadline priority applies.
     * @return True only for first valid confirmation; result remains until release.
     */
    bool confirmNmtTx(NmtRequestId id, uint64_t nowUs);
    /** Record failed/uncertain external handoff without inventing nontransmission.
     * @param id Exact live handed-off admission.
     * @param nowUs Same supplied clock; expiration takes precedence.
     * @return True only for first terminal; possible effects remain in retained result.
     */
    bool transportFailureNmt(NmtRequestId id, uint64_t nowUs);
    /** Mark the current NMT handoff as held by a controller adapter, short of its SDK.
     * Clears possible transmission and the node's transition intent, so a later
     * heartbeat cannot confirm a frame that never left. Host node evidence withdrawn
     * at handoff stays withdrawn, which is the conservative direction.
     * Call it in the same cooperative step as the handoff.
     * @param[in] id Exact request just handed off.
     * @return False for a stale, terminal or already held request.
     */
    bool holdNmtHandoff(NmtRequestId id);
    /** Record that a held NMT frame reached the SDK, or may have.
     * Restores possible transmission and transition intent at this actual boundary.
     * @param[in] id Exact request held.
     * @param[in] nowUs Same supplied time.
     * @return False when no such request is held.
     */
    bool noteNmtSubmitted(NmtRequestId id, uint64_t nowUs);
    /** Report a held NMT frame the adapter proved never reached its SDK.
     * Ends with TRANSPORT_ERROR and no possible transmission.
     * @param[in] id Exact request still held.
     * @param[in] nowUs Same supplied time.
     * @return True only for the first terminal of a matching request.
     */
    bool withdrawNmtUnsent(NmtRequestId id, uint64_t nowUs);
    /** Cancel local work without transmitting a network/motor stop.
     * @param[in] id Exact nonterminal request.
     * @param[in] nowUs Same supplied clock; expiration takes precedence.
     * @return True if cancellation wins; possible earlier effects remain possible.
     */
    bool cancelNmt(NmtRequestId id, uint64_t nowUs);
    /** Inspect immutable local terminal; borrowed until release/destruction.
     * @param[in] id Exact retained admission.
     * @return Null while pending or for stale/foreign IDs; no observation is consumed.
     */
    const NmtCompletion* nmtResult(NmtRequestId id) const;
    /** Release only the retained local result; intent/evidence are independent.
     * @param[in] id Exact terminal admission.
     * @return False unchanged for invalid/pending IDs; never requalifies a node/channel.
     */
    bool releaseNmt(NmtRequestId id);
    /** Inspect native producer staging for application diagnostics/preflight.
     * @return Borrowed fixed port for owner lifetime; no RX callback is registered.
     */
    const CO_CANmodule_t* nmtPort() const { return &nmtPort_; }
    /** Select explicit inclusive evidence age, independently of heartbeat producer timing.
     * @param[in] slot Node anchor or its SDO slot.
     * @param[in] maximumAgeUs Nonzero microseconds; UINT64_MAX selects lifecycle-only validity.
     * @param[in] nowUs Same clock; this does not refresh observations.
     * @return False atomically for invalid slot/age/time.
     */
    bool setServiceAge(uint8_t slot, uint64_t maximumAgeUs, uint64_t nowUs);
    /** Install explicitly established actual map contents, without any writes or automatic sample qualification.
     * @param[in] slot PDO route slot 0..PDO_ROUTES-1. Once bound, its identifier/frame kind cannot be reused/rebound.
     * @param[in] nodeSlot Existing shared node/SDO slot, with exactly matching binding.
     * @param[in] evidence Owned actual-map candidate, complete communication facts and nonzero evidence identity.
     * Template provenance rejects. Replacement mapping epoch must strictly increase;
     * evidence time cannot predate the node/route boundary or lie in the future.
     * After advanceConfiguration, explicit invalidatePdo(slot, true) permits
     * fresh map evidence for a strictly newer current configuration epoch with all other
     * binding fields unchanged. Old map/sample provenance is never retagged;
     * independent producer/ingress retirement still gates new samples.
     * @param[in] profile Call-only reviewed layout facts; no pointer is retained.
     * @param[in] observer Borrowed stationary bounded cache consumer/invalidator.
     * @param[in] nowUs Supplied nondecreasing monotonic microseconds.
     * @return False atomically for incomplete/stale/invalid evidence, collision,
     * occupied NMT membership, invalid observer or exhausted epoch. Success
     * revokes prior sample validity and notifies its consumer, never confirms a sample.
     */
    bool configurePdo(uint8_t slot, uint8_t nodeSlot, const PdoMapEvidence& evidence,
                      const PdoProfile& profile, PdoObserver observer, uint64_t nowUs);
    /** Establish external sample provenance independently of actual-map contents.
     * @param[in] slot Bound PDO route with current confirmed map.
     * @param[in] evidence Exact route/lifecycle scope, nonzero source record and
     * reviewed producer+all-ingress retirement or genuinely distinct non-reused
     * route premise. A new host epoch, readback or timestamp alone is insufficient.
     * After map replacement/lifecycle/NMT withdrawal, this fixed reused route
     * requires producer+ingress retirement; distinct-route proof cannot reopen it.
     * @param[in] nowUs Same clock; evidence boundary must be current, not future.
     * @return False atomically on invalid/stale evidence or an already qualified
     * route; explicitly invalidatePdo(false) before replacing its proof, so
     * dependent consumers are revoked too. Success affects only
     * future frames with known capture strictly after its boundary; no diagnostic
     * or old accepted sample is promoted retroactively.
     */
    bool qualifyPdo(uint8_t slot, const PdoQualification& evidence, uint64_t nowUs);
    /** Withdraw one uncertain map or its sample provenance; other routes stay independent.
     * @param[in] slot Bound PDO route.
     * @param[in] mapUncertain True revokes map confirmation too; false preserves map contents.
     * @param[in] nowUs Same supplied clock; raw observation history remains retained.
     * @return False atomically on invalid slot/time; no reconfiguration, traffic or retry.
     */
    bool invalidatePdo(uint8_t slot, bool mapUncertain, uint64_t nowUs);
    /** Inspect confirmed-map/sample/history facts without I/O or mutation.
     * @param[in] slot Bound PDO route.
     * @return Borrowed record until destruction; subsequent mutation overwrites it, so copy retained history.
     */
    const PdoRecord* pdo(uint8_t slot) const;

    /** Configure a previously unused slot, with no traffic or guessed default IDs.
     * Duplicate/crossing CAN-IDs or aliases of the same peer node/server channel
     * reject, irrespective of logical axis/subaxis/host epochs. A configured slot
     * cannot be rebound or reopened. Distinct server channels need device evidence.
     * @param[in] slot Fixed slot 0..CHANNELS-1.
     * @param[in] channel Source-backed route; copied after full validation.
     * @param[in] externallyConfirmed True only for an externally established fresh
     * route/session premise plus bounded reviewed non-changing confirmation.
     * Its conservative timestamp is the owner's last supplied processing time;
     * installing a network anchor later does not refresh that evidence.
     * False admits only a reviewed non-changing upload until one succeeds.
     * No current Lichuan read is thereby declared qualified.
     * @param[in] freshSessionQualified Required external premise that the local
     * TX/RX queues and remote session contain no indistinguishable old work.
     * A fresh C++ object or successful probe cannot establish this premise.
     * Also requires no delayed duplicate response from any completed initiation or
     * segment exchange, and exclusive ownership of this peer's SDO server channel.
     * These premises apply during a transfer as well as between transfers.
     * A different host epoch is not a new server.
     * @return False atomically for invalid, duplicate or already configured route.
     */
    bool configure(uint8_t slot, const SdoChannel& channel, bool externallyConfirmed,
                   bool freshSessionQualified);
    /** Authorize one explicitly reviewed unknown-effect upload through the ordinary owner.
     * This experimental permission never declares a read non-changing or confirms a
     * service session. The configured fresh-session/exclusive-server premise still applies.
     * @param[in] slot Configured channel with a current passive node anchor.
     * @param[in] exactUpload Complete copied UNQUALIFIED upload, including identities,
     * object, exact width or raw capacity, transfer policy and immutable deadline.
     * SERVER_INDICATED permits bounded raw bytes, never a typed-object interpretation;
     * an expedited response must indicate its size. No pointer is retained.
     * Operation identities increase; within one operation each granted step increases.
     * Clearing or cancelling a grant never permits the same step to be granted again.
     * @param[in] nodeGeneration Exact current nonzero lifecycle epoch.
     * @param[in] authorizationId Nonzero strictly increasing per-channel review serial.
     * The application retains its finite experiment/review record under this identity.
     * @param[in] nowUs Nondecreasing caller time before the upload deadline.
     * @return False unchanged for invalid, busy, unresolved or inhibited state.
     * The grant is consumed once at service admission; only that accepted transfer
     * retains permission through handoff. A failed attempt is never replayed.
     */
    bool authorizeUploadExperiment(uint8_t slot, const SdoTransfer& exactUpload,
                                   Generation nodeGeneration, uint32_t authorizationId,
                                   uint64_t nowUs);
    /** Authorize one reviewed experimental scalar download, never a production capability.
     * The application retains the independently reviewed exact action, source basis,
     * fixture, bounds, authorization and independent control/reconciliation plan.
     * Same one-use identity, ownership, time, fresh-session and quarantine rules as
     * authorizeUploadExperiment; payload bytes are copied and matched before admission.
     * @param slot Configured exclusive channel; known Stopped inhibits work (a boot-up does not).
     * @param exactDownload Exact DOWNLOAD, size1..4, EXACT policy and UNQUALIFIED effect.
     * This narrow service gate does not validate a drive action: callers must use its
     * checked typed sequence. It never enables hidden retry or future ordinary writes.
     * @param nodeGeneration Current nonzero node lifecycle epoch.
     * @param authorizationId Strictly increasing one-use review serial.
     * @param nowUs Nondecreasing caller microseconds before the immutable deadline.
     * @return False atomically for invalid, busy, unresolved or inhibited input.
     */
    bool authorizeDownloadExperiment(uint8_t slot, const SdoTransfer& exactDownload,
                                     Generation nodeGeneration, uint32_t authorizationId,
                                     uint64_t nowUs);
    /** Withdraw an unused experimental grant; no I/O, recovery or admitted-work cancellation.
     * @param[in] slot Channel slot; invalid slots are ignored. The owner must separately
     * cancel any admitted request before ending an experiment. A consumed ID cannot be reused.
     */
    void clearUploadExperiment(uint8_t slot);
    /** Report the last experimental grant this channel accepted, upload or download, so that an
     * application with several grant producers on one channel can draw its next identities above
     * it: a new grant needs a larger authorization identity and an operation identity that does not
     * decrease (a larger step within the same operation). Grants nothing, renews nothing, no I/O.
     * @param[in] slot Channel slot.
     * @param[out] authorizationId Last accepted authorization identity; zero before the first grant.
     * @param[out] operation That grant's operation identity; zero before the first grant.
     * @return False for an invalid or unconfigured slot or an output inside this object, with both
     * outputs unchanged.
     */
    bool lastExperiment(uint8_t slot, uint32_t& authorizationId, uint32_t& operation) const;
    /** Advance only a completed settings transaction's local configuration epoch.
     * Requires a usable SDO channel and current ordinary-service evidence (for
     * example a fresh Pre-operational heartbeat). An experimentally used channel
     * remains unconfirmed; this local epoch change never promotes its permissions.
     * Every channel of the physical node must have exactly previous's binding and
     * be idle, with terminals released and all staging/cleanup/handoffs retired.
     * No occupied NMT result or pending node transition is allowed. This is not
     * recovery, route rebinding, a device write or a fresh-session qualification.
     * configurationEligible reports every one of these premises except idleness in
     * advance; check it before the settings download is admitted.
     * @param[in] slot Configured SDO channel whose exact binding is previous.
     * @param[in] previous Original binding, borrowed only for this call; no owner overlap.
     * @param[in] current Same binding with configurationGeneration increased by exactly one.
     * The application already withdrew old configuration evidence before possible
     * settings TX; this call synchronizes the idle adapter with that actual epoch.
     * @param[in] nowUs Nondecreasing supplied microseconds; no observation is renewed.
     * @return False atomically for invalid scope, time, busy/unqualified channels,
     * stale generations or exhaustion. Success revokes PDO sample qualification
     * and notifies distinct network observers with CONFIGURATION before publishing
     * the new binding. Node generation, NMT/liveness/service times and historical
     * evidence retain their original provenance. Cache callbacks must recognize
     * the application's already advanced epoch rather than incrementing it again.
     */
    bool advanceConfiguration(uint8_t slot, const Binding& previous, const Binding& current,
                              uint64_t nowUs);
    /** Report whether advanceConfiguration's node premises hold now; no mutation or I/O.
     * Check before admitting a settings download whose configuration epoch the application
     * synchronizes afterwards: once that download may have left, a refused migration cannot
     * be undone and the write stays unconfirmed. The premises are exactly those of
     * advanceConfiguration apart from idleness: a usable controller; no occupied NMT result;
     * no pending node transition, which an NMT intent sets at its possible TX until a
     * matching heartbeat or boot-up is observed or until the first service at or after the
     * intent's own deadline (a node that produces no heartbeat clears it only then);
     * current ordinary-service evidence from serviceEligibility, of which a pending
     * transition is no part; and every configured channel of the physical node on exactly
     * this binding and not unresolved. A later boot-up, evidence-age expiry, new NMT request,
     * Stopped heartbeat or quarantine can still withdraw them before the migration. Idleness
     * (released terminals, retired staging, no cleanup or handoff) is the caller's own work
     * and only advanceConfiguration checks it.
     * @param[in] slot Configured SDO channel whose exact binding is binding.
     * @param[in] binding Its current binding, read during this call only; channel(slot)'s own
     * binding may be passed.
     * @param[in] nowUs Supplied microseconds, not before the adapter's last time.
     * @return True only when every node premise holds now. Grants nothing, renews nothing.
     */
    bool configurationEligible(uint8_t slot, const Binding& binding, uint64_t nowUs) const;
    /** Configure passive routing in an existing unused network slot, without I/O.
     * A passive-only slot needs no SDO session premise. One route per physical
     * node; other SDO channels share that anchor. All identifiers must be unique
     * across network and SDO routes on this interface, in either configure order.
     * @param[in] slot Fixed channel slot; existing SDO binding must match route.
     * @param[in] route Explicit current binding, event epoch and actual identifiers.
     * @param[in] observer Borrowed stationary cache invalidator; no reentrancy/I/O.
     * @param[in] nowUs Nondecreasing monotonic microseconds; establishes the boundary.
     * Existing usable SDO service evidence retains its original time and origin;
     * unknown capture remains unknown and quarantined channels supply no premise.
     * @return False atomically for invalid/duplicate route, observer or time.
     */
    bool configureNetwork(uint8_t slot, const NetworkRoute& route, NetworkObserver observer, uint64_t nowUs);
    /** Attach one invalidator to a configured SDO channel sharing its node anchor.
     * @param[in] slot Existing SDO/network slot.
     * @param[in] observer Stationary borrowed context/callback; both null detaches.
     * @return False for invalid slot/observer; no callback is invoked on attachment.
     */
    bool setNetworkObserver(uint8_t slot, NetworkObserver observer);
    /** Inspect shared physical-node facts without clocks or I/O.
     * @param[in] slot Passive or SDO slot with a configured network anchor.
     * @return Borrowed view until destruction; mutations overwrite fields, so copy history.
     */
    const NodeSnapshot* node(uint8_t slot) const;
    /** Accept explicit earliest-ingress provenance for a passive frame.
     * @param[in] frame Borrowed once; copied before mutation.
     * @param[in] source Binding/epoch captured at ingress, not a wire generation tag.
     * @param[in] receivedUs Source-qualified capture microseconds, at most nowUs.
     * @param[in] nowUs Nondecreasing processing time. Future time rejects atomically.
     * @return True only for a checked current event; stale/rejected data remain diagnostic.
     */
    bool receiveNetwork(const Frame& frame, const NetworkRoute& source, uint64_t receivedUs, uint64_t nowUs);
    /** Set externally established effective producer timing, without writing a node.
     * @param[in] slot Node anchor or one of its SDO slots.
     * @param[in] source Exact current route binding/epoch.
     * @param[in] milliseconds Effective U16 interval, zero explicitly disables production.
     * @param[in] nowUs Same supplied processing clock.
     * @return False atomically for stale/invalid input; heartbeat facts are not renewed.
     */
    bool setProducerInterval(uint8_t slot, const NetworkRoute& source, uint16_t milliseconds, uint64_t nowUs);
    /** Withdraw effective producer timing before an explicit change can transmit.
     * No I/O, retry, generation advance or channel quarantine occurs. The old raw
     * interval and received events remain history; fresh readback can establish
     * a new interval with setProducerInterval.
     * @param slot Configured node or associated SDO channel slot.
     * @param source Current complete network route; borrowed during this call.
     * @param nowUs Nondecreasing owner microseconds, zero valid.
     * @return True after withdrawing producerKnown. Invalid route/slot/epoch/time
     * returns false without mutation.
     */
    bool invalidateProducerInterval(uint8_t slot, const NetworkRoute& source, uint64_t nowUs);
    /** Revoke node-dependent evidence and all its SDO channels, with no reopening.
     * Synchronous callbacks run before later TX and regardless of history capacity.
     * @param[in] slot Node anchor or matching SDO slot.
     * @param[in] cause Explicit reset/binding/dialect/configuration/recovery reason.
     * @param[in] nowUs Same processing clock; epochs never wrap, exhaustion fails closed.
     * @return False atomically for invalid slot/reason/time; otherwise invalidates.
     */
    bool invalidateNetwork(uint8_t slot, NetworkInvalidation cause, uint64_t nowUs);
    /** Report controller state independently of NMT/drive state; no I/O occurs.
     * @param[in] state Application-reported controller state.
     * @param[in] nowUs Same clock. BUS_OFF/RECOVERING revoke every node/channel;
     * AVAILABLE restores no node evidence or service qualification.
     * @return False atomically for invalid state/backward time.
     */
    bool reportController(ControllerState state, uint64_t nowUs);
    /** @return Cached application-reported controller state; never probes hardware. */
    ControllerState controllerState() const { return controllerState_; }
    /** Consume one copied observer record, independent of results and lifecycle.
     * @param[out] output Owned copy on success; unchanged if empty or overlapping owner.
     * @return True when one record was copied; never calls a controller or callback.
     */
    bool takeNetworkObservation(NetworkObservation& output);
    /** @return Saturating count of newest observer records dropped on full history. */
    uint32_t droppedNetworkObservations() const { return networkDropped_; }
    /** Copy complete work and reserve its result, without initiating TX.
     * @param[in] slot Configured unique channel, not unresolved or occupied.
     * @param[in] transfer Borrowed complete request with explicit size 1..32,
     * nonzero identities and response timeout. A finite deadline must be in the future;
     * noDeadline requires deadlineUs zero and leaves queue, handoff and reply cutoffs finite.
     * Download data are copied before return. Block and larger forms reject.
     * @param[in] nowUs Nondecreasing supplied microseconds, including zero; never wraps.
     * @param[out] id Published only on success; no alias with input or adapter storage.
     * @param[in] initialQueueDeadlineUs Optional exclusive outer-owner queue cutoff;
     * clamps the first frame without rewriting the copied transfer/budgets. UINT64_MAX
     * leaves the ordinary admission cutoff intact. Must be strictly after nowUs.
     * @return False leaves all storage/output unchanged, including admission refusal.
     */
    bool admit(uint8_t slot, const SdoTransfer& transfer, uint64_t nowUs, SdoRequestId& id,
               uint64_t initialQueueDeadlineUs = UINT64_MAX);
    /** Check route, service policy and complete request shape without reserving storage.
     * @param[in] slot Existing configured channel; occupancy is deliberately ignored.
     * @param[in] transfer Complete queued request candidate, borrowed for this call.
     * @param[in] nowUs Nondecreasing supplied time before the overall deadline.
     * @return True only for admissible policy/shape; actual admit additionally checks
     * occupied terminal/active storage and cleanup. No state or output is changed.
     */
    bool checkAdmission(uint8_t slot, const SdoTransfer& transfer, uint64_t nowUs) const;
    /** Inspect only the local history used by checkDrain. No traffic or state change.
     * @param[in] slot Configured channel.
     * @param[in] index Object index of a candidate marker.
     * @param[in] subindex Object subindex of that marker.
     * @return True for a retained pair or the last completed pair. False for other pairs,
     * invalid or unconfigured slots. A false result alone grants no permission to transmit.
     */
    bool drainPairExcluded(uint8_t slot, uint16_t index, uint8_t subindex) const;
    /** Check one drain marker for an unresolved route (DEC-3, amended by prompt 55).
     * The marker is one accepted upload whose object differs from every pair retained on
     * this route and from the last completed pair. All local TX must be retired. It settles
     * the channel only: earlier effects stay uncertain. Quiet time, heartbeat, epochs and
     * same-object readback are not substitutes. An observed boot-up of the node retires the
     * pairs retained before it when no request or abort frame of the channel was in local TX
     * (staged, held, handed off or without a final TX report); a request in flight at the
     * boot-up keeps its pair (backlog S73, CiA 301). This adapter never issues one itself: the
     * application owner does, explicitly or as its reuse policy's resync step.
     * @param[in] slot Unresolved configured channel.
     * @param[in] transfer Marker upload with its own finite deadline.
     * @param[in] premises Both must hold; the ordered-server premise is Q18, stated as accepted.
     * @param[in] nowUs Same supplied time.
     * @return False on refused reuse (overflowed or unidentifiable history, or an unexpected
     * frame after a reopening), a retained pair, live local work, an ineligible controller or
     * NMT state, or a stale binding. Pure check: no state changes.
     */
    bool checkDrain(uint8_t slot, const SdoTransfer& transfer, const SdoDrainPremises& premises,
                    uint64_t nowUs) const;
    /** Check one explicit best-effort stop: scalar U16 download `6040:00=000B` only (DEC-2).
     * It may go out on an unresolved or unconfirmed route, because that is when a host most
     * needs a stop. Its reply can never qualify, so its route ends unresolved. It is best
     * effort and no safety function. This is validBestEffortStop and bestEffortEligible
     * plus a channel with no live local work.
     * @param[in] slot Configured channel.
     * @param[in] transfer The exact stop download with its own finite deadline.
     * @param[in] nowUs Same supplied time.
     * @return True when the stop could be admitted now.
     */
    bool checkBestEffortStop(uint8_t slot, const SdoTransfer& transfer, uint64_t nowUs) const;
    /** Check only that a transfer is the exact stop, with a current route and a finite deadline.
     * @param[in] slot Configured channel.
     * @param[in] transfer Candidate download.
     * @param[in] nowUs Same supplied time.
     * @return True for `6040:00=000B` alone.
     */
    bool validBestEffortStop(uint8_t slot, const SdoTransfer& transfer, uint64_t nowUs) const;
    /** Check only that controller and network state allow a best-effort stop to go out.
     * Bus-off, recovery, known STOPPED and an exhausted node refuse it. A boot-up without a
     * later state report does not: it ends Initializing (serviceEligibility).
     * @param[in] slot Configured channel.
     * @param[in] nowUs Same supplied time.
     * @return True when that state does not refuse it.
     */
    bool bestEffortEligible(uint8_t slot, uint64_t nowUs) const;
    /** Admit the stop checkBestEffortStop accepts. One request, one transmission, no resend.
     * @param[in] slot Configured channel.
     * @param[in] transfer The exact stop download.
     * @param[in] nowUs Same supplied time.
     * @param[out] id Published only on success.
     * @param[in] initialQueueDeadline Queue cutoff, after nowUs.
     * @return True when admitted.
     */
    bool admitBestEffortStop(uint8_t slot, const SdoTransfer& transfer, uint64_t nowUs,
                             SdoRequestId& id, uint64_t initialQueueDeadline);
    /** Admit the marker checkDrain accepts. Each attempt is new explicit intent, never a retry.
     * @param[in] slot Unresolved configured channel.
     * @param[in] transfer Marker upload.
     * @param[in] premises As checkDrain.
     * @param[in] nowUs Same supplied time.
     * @param[out] id Published only on success.
     * @param[in] initialQueueDeadline Queue cutoff, after nowUs.
     * @return True when admitted.
     */
    bool admitDrain(uint8_t slot, const SdoTransfer& transfer, const SdoDrainPremises& premises,
                    uint64_t nowUs, SdoRequestId& id, uint64_t initialQueueDeadline);
    /** Record a final report or proved retirement for a frame, even after its transfer ended.
     * Local TX evidence only. It never reopens a route or settles a remote effect.
     * @param[in] id Exact most recent handoff of the channel.
     * @return False for a stale or foreign identity.
     */
    bool noteTxRetired(SdoTxId id);
    /** Query possible transmission.
     * @param[in] id Live request.
     * @return True if a frame of it may have reached a controller.
     */
    bool transmissionPossible(SdoRequestId id) const;
    /** Settle an unresolved route without a marker, on accepted premises (prompt 55's
     * ACCEPTED_RISK_WITHOUT_MARKER, as CANopenNode and python-canopen reuse a channel).
     * Requires the same local retirement a marker needs: no request, staging, cleanup abort,
     * live handoff or controller-owned frame (txLive) on this route, an available controller
     * and an unexhausted node. It only marks the route settled, exactly as a successful marker
     * does; reopenAfterDrain then applies the one reopening with its usual effects. Nothing
     * is sent and no remote retirement is claimed: a delayed reply naming the same object as
     * a later request can still complete that request.
     * @param[in] slot Unresolved configured channel.
     * @param[in] premises Both must be stated; they stay accepted, never established.
     * @param[in] nowUs Same supplied nondecreasing time.
     * @return False, with nothing changed, for refused reuse, live local work, an already
     * settled or open route, a controller event or exhausted counts.
     */
    bool settleWithoutMarker(uint8_t slot, const SdoDrainPremises& premises, uint64_t nowUs);
    /** Query whether observed traffic stopped route reuse: retained-pair overflow, a frame with
     * no multiplexer, or an unexpected frame after a reopening. Cached, no I/O.
     * @param[in] slot Channel.
     * @return True while refused; false for an invalid or unconfigured slot.
     */
    bool reuseRefused(uint8_t slot) const;
    /** Withdraw a reuse refusal on the application's explicit decision; never automatic.
     * The route stays unresolved and keeps its retained pairs, so a later marker still avoids
     * them. Nothing is sent. A further contradicting frame refuses reuse again.
     * @param[in] slot Channel whose reuse is refused.
     * @return True when a refusal was withdrawn; false, unchanged, otherwise.
     */
    bool reacceptReuse(uint8_t slot);
    /** Query a channel's settled marker.
     * @param[in] slot Channel.
     * @return True after a matched marker success or settleWithoutMarker, until
     * reopenAfterDrain or a later local boundary. Stays unresolved meanwhile.
     */
    bool drainSettled(uint8_t slot) const;
    /** Reopen a settled route. The caller must first invalidate every reservation on its node,
     * or an old reservation and its old command history become live again.
     * After a marker the retained pairs are cleared: the marker's reply followed theirs under
     * the stated premise, so a later frame naming one refuses reuse. After settleWithoutMarker
     * nothing has shown that, so the pairs retained before the reopening are kept until the
     * route's first successful exchange. Until then a frame naming one is the accepted risk:
     * absorbed when it cannot be the awaited reply, and able to complete a waiting request for
     * the same object; it never refuses reuse. Armed experiment grants are void either way.
     * Later results on the route carry SdoCompletion::acceptedCorrelation for the rest of the
     * node's server session. A route left unresolved only by an observed boot-up, with no client
     * frame in local TX, no request in flight, no retained pair and no refusal, reopens unmarked:
     * the boot-up retired the old session (CiA 301), not the accepted premise (backlog S75).
     * @param[in] slot Channel whose marker succeeded or that settleWithoutMarker settled.
     * @return True when reopened; requalifications then counts it.
     */
    bool reopenAfterDrain(uint8_t slot);
    /** Query the accepted-correlation mark: the route was reopened (reopenAfterDrain) on stated,
     * not established, premises in the node's current server session. A boot-up, rebinding or
     * reset (a new server session) clears it, and a reopening that rests on a clean boot-up alone
     * sets none (backlog S75); a local controller event does not clear it. No detection
     * of a delayed same-object reply is implied either way. Cached, no I/O.
     * @param[in] slot Channel.
     * @return True while marked; false for an invalid or unconfigured slot.
     */
    bool acceptedCorrelation(uint8_t slot) const;
    /** Report the server's part in a terminal (guide rule C3). A frame arriving after the latest
     * request frame left is FRAME even when it ended nothing (another object, a retained pair);
     * a segment's reply does not count for a later segment. The client's own cleanup abort is
     * not evidence and changes nothing here.
     * @param[in] id Exact terminal admission, before release.
     * @return The terminal's answer; NONE for a pending, stale or foreign handle.
     */
    SdoAnswer answer(SdoRequestId id) const;
    /** Retire an unsent cleanup abort so that a best-effort stop on this channel goes first.
     * The abort is cleanup only and settles nothing, so dropping it changes no evidence; one
     * already handed off stays live local work until its report. Nothing is sent.
     * @param[in] slot Channel.
     * @return True when a staged, not yet handed off abort was retired.
     */
    bool dropCleanup(uint8_t slot);
    /** Report where the TX lifetime of the channel's latest handoff starts.
     * A handoff an adapter holds short of its SDK (holdHandoff) has not started; after
     * noteSubmitted it starts at that submission; otherwise at the handoff itself.
     * @param[in] id Exact latest handoff of its channel.
     * @param[out] startUs Start time on success, unchanged otherwise.
     * @return False while held or for a stale or foreign handoff.
     */
    bool txStart(SdoTxId id, uint64_t& startUs) const;
    /** The same for the one NMT handoff: false while held by an adapter.
     * @param[in] id Exact NMT admission.
     * @param[out] startUs Handoff or submission time on success, unchanged otherwise.
     * @return False while held, before any handoff or for a stale identity.
     */
    bool nmtTxStart(NmtRequestId id, uint64_t& startUs) const;
    /** Query a route's reopening count.
     * @param[in] slot Channel.
     * @return Marker reopenings on this route, retained across results. Zero for a bad slot.
     */
    uint32_t requalifications(uint8_t slot) const;
    /** Check whether a retained observation is newer than the last reopening.
     * @param slot Configured SDO channel.
     * @param earliestUs Earliest acquisition time in the adapter's monotonic clock.
     * @return True for a configured channel with no reopening at or after earliestUs.
     * Quarantine, binding, node generation and freshness still require separate checks. */
    bool observedAfterDrain(uint8_t slot, uint64_t earliestUs) const;
    /** Inspect the authoritative configured channel, never a duplicate node registry.
     * @param[in] slot Fixed channel slot.
     * @return Borrowed immutable route until explicit configuration change/destruction;
     * null for invalid/unconfigured slots. Copy retained provenance.
     */
    const SdoChannel* channel(uint8_t slot) const;
    /** @return Bytes of an adapter channel including its native engine, network evidence and write policy. */
    static size_t channelStorageBytes() { return sizeof(channels_[0]) + sizeof(restrictedNodes_[0]); }
    /** Preflight an application inventory edit without changing evidence. Replacement, when
     * supplied, uses the standard SDO/heartbeat/EMCY identifiers. Refuses unresolved work,
     * live or retained services, other bindings on the same node, and identifier conflicts.
     * @param slot Host channel index. @param replacement New local route, or null to remove.
     * @param nowUs Monotonic owner time. @return True if the edit can proceed unchanged at this time. */
    bool canReplaceNode(uint8_t slot, const NetworkRoute* replacement, uint64_t nowUs) const;
    /** Commit a preflighted edit on the serialized owner. Revokes dependent observations,
     * preserves request generations and retired PDO identifiers, and sends nothing. A zero
     * restricted address permits writes. Otherwise the address refuses NMT/RPDO and downloads.
     * @param slot Host channel index. @param replacement New local route, or null to remove.
     * @param restrictedAddress Node protected against writes, or zero. @param nowUs Monotonic owner time.
     * @return True after the new local route and write policy have been installed. */
    bool replaceNode(uint8_t slot, const NetworkRoute* replacement, uint8_t restrictedAddress, uint64_t nowUs);
    /** @param address Destination node, or zero for broadcast. @return Whether inventory policy allows device-changing traffic. */
    bool permitsNodeWrite(unsigned address) const;
    /** At most one initiation, two engine progression calls and one FIFO drain per channel.
     * Overall expiry wins at equality, before queue/response work. All subcutoffs
     * use remaining-budget subtraction, so UINT64_MAX cannot overflow additions.
     * @param[in] nowUs Same nondecreasing clock; backward input changes nothing.
     * @return False only for invalid time; terminal results remain immutable.
     */
    bool service(uint64_t nowUs);
    /** Sole application dispatcher offers one borrowed frame; no RX pointer retained.
     * Bounded by service for both channels plus one receive callback, two engine
     * progression calls and one FIFO drain on the selected channel.
     * Unmatched IDs, extended/RTR and other nodes remain available to the caller.
     * A matching malformed envelope fails locally; wrong-object replies are ignored.
     * A matching abort after possible TX retires even a not-yet-handed-off next segment.
     * @param[in] frame Borrowed frame; copied before any selected-engine callback.
     * @param[in] nowUs Processing time; deadline wins before callback at equality.
     * Capture time is unknown in this overload, never inferred from processing time.
     * @return True only if live protocol validation consumed the frame. False can
     * still retain a raw observation or quarantine unsolicited/late route traffic.
     */
    bool receive(const Frame& frame, uint64_t nowUs);
    /** Offer one frame with an externally qualified capture time in the same clock domain.
     * Processing-time expiry still wins even if capture preceded the cutoff.
     * Capture before the relevant handoff proves stale traffic and quarantines;
     * equality cannot resolve ordering finer than the timestamp resolution.
     * @param[in] frame Borrowed raw frame, copied before any mutation/callback.
     * @param[in] receivedUs Nonwrapping capture microseconds; zero valid, at most nowUs.
     * @param[in] nowUs Nondecreasing processing time; no cutoff can be backdated.
     * @return True only for a live response consumed by protocol validation. Invalid
     * time rejects without mutation; late/unexpected traffic may be retained and
     * quarantine its route while returning false. Neither overload reopens a channel.
     */
    bool receive(const Frame& frame, uint64_t receivedUs, uint64_t nowUs);
    /** Offer one frame with conservative completed-frame ingress bounds.
     * Bounds may qualify passive network evidence without claiming exact capture.
     * SDO still requires its existing external correlation premise and processing
     * deadlines; a definitely pre-handoff interval quarantines the channel. A checked
     * reply that would record service evidence with an exact capture records it from
     * an interval only when earliestUs is strictly after its own handoff and after the
     * node boundary (strictly after an invalidation). earliestUs then orders it against
     * retained evidence and sets its age; latestUs never makes it newer. Any other
     * interval still settles the request but records no service evidence. PDO
     * capture/route qualification is unchanged and receives unknown capture.
     * @param frame Borrowed frame, copied before mutation or callbacks.
     * @param earliestUs Inclusive lower receive bound in the owner clock domain.
     * @param latestUs Inclusive upper bound, at least earliestUs and at most nowUs.
     * @param nowUs Nondecreasing processing time; deadlines win at equality.
     * @return True only if consumed. Invalid bounds/time change nothing; a valid
     * but unqualified frame can retain diagnostics or invalidate dependent work.
     */
    bool receive(const Frame& frame, uint64_t earliestUs, uint64_t latestUs, uint64_t nowUs);
    /** Hand off at most one staged request/cleanup frame, marking possible TX.
     * Caller must never transmit cached bytes after a failed call or replay them.
     * Queue acceptance/CAN ACK cannot produce protocol success. A pending cleanup
     * abort is bounded by the original deadline and never reopens its channel.
     * @param[in] slot Configured channel to service.
     * @param[in] nowUs Same supplied time; expiry retires software staging first.
     * @param[out] frame Owned copy on success; unchanged on failure.
     * @param[out] id Handoff identity on success; unchanged on failure.
     * @return False for invalid slot/time, no eligible TX, overlap or expired work.
     */
    bool nextTx(uint8_t slot, uint64_t nowUs, Frame& frame, SdoTxId& id);
    /** Recheck copied TX eligibility immediately before an application/controller enqueue.
     * Pure check: no progression, queue mutation, time acquisition or physical retirement.
     * Caller serializes check/enqueue with lifecycle events and enqueues each handoff
     * at most once. True is not permission to replay a previously accepted frame.
     * @param[in] id Exact most recent live handoff, including bounded cleanup after release.
     * @param[in] nowUs Same processing clock, before its cutoff. Values before the
     * last mutating entry reject; this pure check does not advance that clock.
     * The caller must still supply nondecreasing time across its calls.
     * @return False after reply, confirmation, cancellation, expiry, invalidation or
     * superseding handoff. A controller's already accepted queue still needs actual
     * retirement evidence; this function cannot recall bytes outside the adapter.
     */
    bool canTransmit(SdoTxId id, uint64_t nowUs) const;
    /** Identify the application download held short of the controller for a final interlock check.
     * @param id Exact staged frame, including channel, request generation and frame number.
     * @return Borrowed transfer until the next client mutation, or null for a stale handoff,
     * upload, abort cleanup or best-effort stop. Use canTransmit() separately for time and route validity.
     */
    const SdoTransfer* heldDownload(SdoTxId id) const;
    /** Mark the current handoff as held by a controller adapter, short of its SDK.
     * Called by an adapter that queues a handoff itself. While held the frame has no
     * possible effect, so this restores the earlier possible-TX fact, stops the response
     * clock and leaves only the queue and overall cutoffs. Its expiry needs no
     * quarantine. An unsolicited frame while held still ends correlation.
     * Identity alone decides: call it in the same cooperative step as the handoff.
     * @param[in] id Exact most recent live handoff.
     * @return False for a stale or foreign handoff; nothing changes.
     */
    bool holdHandoff(SdoTxId id);
    /** Record that a held handoff reached the SDK, or may have: effects are possible now.
     * Starts the response clock at this actual boundary, not at adapter handoff.
     * @param[in] id Exact handoff previously held.
     * @param[in] nowUs Same supplied time.
     * @return False when no such handoff is held.
     */
    bool noteSubmitted(SdoTxId id, uint64_t nowUs);
    /** Withdraw a held handoff the adapter proved never reached the SDK.
     * Ends the transfer with TRANSPORT_ERROR and no new possible effect, so a first
     * frame leaves the route open. Effects of earlier confirmed frames still quarantine.
     * Never use this for a frame the SDK may have accepted.
     * @param[in] id Exact handoff still held.
     * @param[in] nowUs Same supplied time.
     * @return True only for the first terminal of a matching held handoff.
     */
    bool withdrawUnsent(SdoTxId id, uint64_t nowUs);
    /** Record actual controller TX/ACK separately from protocol confirmation.
     * A report can follow a nonfinal reply until the next frame handoff supersedes
     * its token. Recording it neither renews a cutoff nor rewrites a terminal.
     * @param[in] id Most recent live request frame handoff; stale/foreign reports reject.
     * @param[in] nowUs Same supplied time; deadline has priority.
     * @return True on recorded confirmation; terminal evidence is never rewritten.
     */
    bool confirmTx(SdoTxId id, uint64_t nowUs);
    /** Local cancel without pumping unsent work or sending a motor stop.
     * @param[in] id Current nonterminal request.
     * @param[in] nowUs Same time; cutoff closure has priority over cancellation.
     * @return True only if cancellation won; queued software TX is retired.
     */
    bool cancel(SdoRequestId id, uint64_t nowUs);
    /** Report controller failure on this interface; retire local staging, never replay.
     * @param[in] nowUs Supplied monotonic time.
     * @return False for backward time; otherwise channels with possible work quarantine.
     */
    bool busOff(uint64_t nowUs);
    /** Invalidate every channel of a rebooted node, independent of event-ring space.
     * A channel with no request or abort frame in local TX loses the drain pairs retained
     * before the boot-up; a request in flight keeps its pair (checkDrain, backlog S73).
     * Reuse refusal (reuseRefused) and the last completed pair are kept.
     * @param[in] node Explicit CANopen node 1..127, not a generic axis identity.
     * @param[in] nowUs Same supplied time.
     * @return False for invalid node/time; first terminal results remain stable.
     */
    bool reboot(uint8_t node, uint64_t nowUs);
    /** Withdraw one binding without overwriting the route or clearing possible effects.
     * @param[in] slot Configured fixed channel; other physical nodes remain independent.
     * @param[in] nowUs Same processing clock; expiry wins before invalidation.
     * @return False atomically for invalid slot/time; true quarantines the route,
     * retires local staging and closes live work. With a passive anchor, shared
     * node-dependent evidence and its channels are revoked too. Other physical
     * nodes and existing terminals stay independent/immutable.
     */
    bool invalidate(uint8_t slot, uint64_t nowUs);
    /** Retain an adapter/controller failure without implicit retry or requalification.
     * @param[in] id Current nonterminal request.
     * @param[in] nowUs Same supplied time; timeouts take priority.
     * @return True when the failure terminates work, false for stale/expired handles.
     */
    bool transportFailure(SdoRequestId id, uint64_t nowUs);
    /** Non-consuming immutable result, valid until release or adapter destruction.
     * @param[in] id Current admitted handle.
     * @return Null for pending/stale/foreign; never changes time or storage.
     */
    const SdoCompletion* result(SdoRequestId id) const;
    /** Inspect the latest raw observation for a configured response identifier.
     * Storage is separate from terminal results and survives release/new admission.
     * @param[in] slot Fixed channel slot.
     * @return Null before any observation or for invalid/unconfigured slots; otherwise
     * a borrowed view valid until the next observation on this route or destruction.
     * Copy it for history. Reading performs no I/O, clock read or consumption.
     */
    const SdoRxObservation* observation(uint8_t slot) const;
    /** Release terminal result only; quarantine and bounded cleanup remain independent.
     * @param[in] id Exact current terminal handle.
     * @return False leaves storage unchanged; true invalidates its borrowed result view.
     */
    bool release(SdoRequestId id);
    /** Inspect persistent ambiguity; never infers recovery from time or client abort.
     * @param[in] slot Fixed channel slot.
     * @return True for an invalid, unconfigured or unresolved channel.
     */
    bool unresolved(uint8_t slot) const;
    /** Read-only stack-port staging inspection; no controller/SDK is owned here.
     * @param[in] slot Valid configured slot; invalid slot returns null.
     * @return Borrowed native staging view for the stationary adapter lifetime.
     */
    const CO_CANmodule_t* port(uint8_t slot) const;

private:
    friend class ::MotorControlCANOwner::CanBusOwner;
    enum class ProtocolMode : uint8_t { CANOPEN, SHARED, EXCLUSIVE };
    bool lockCanopenConfiguration(bool exclusive) noexcept;
    void unlockCanopenConfiguration() noexcept { protocolMode_ = ProtocolMode::CANOPEN; }
    bool rawConfigurationCurrent() const noexcept {
        return protocolMode_ != ProtocolMode::SHARED || rawConfigurationCurrent_;
    }
    void invalidateRawConfiguration() noexcept { rawConfigurationCurrent_ = false; }
    bool permitsProtocolTransfer(const SdoTransfer& work) const noexcept;
    bool configureService(uint8_t slot, const SdoChannel& route, bool confirmed, bool fresh);
    bool nmtHoldsAddress(unsigned address) const;
    struct Channel {
        CO_CANmodule_t port = {};
        CO_SDOclient_t engine = {};
        SdoChannel route;
        bool configured = false, confirmed = false, unresolved = false;
        bool unconfirmedWrite = false; // Survives terminal release and local SDO resynchronization.
        bool occupied = false, terminal = false, started = false, awaiting = false;
        bool queued = false, possible = false, txConfirmed = false, cleanup = false;
        bool unsizedExpedited = false;
        bool handoffLive = false, observationValid = false;
        bool held = false, withdrawn = false, possibleBeforeHandoff = false, txLive = false;
        bool abortClean = false, bestEffort = false;
        // Drain marker history: object pairs that may still answer on this route. An observed
        // boot-up with local TX retired clears them (retireBootPairs, backlog S73).
        enum { RETAINED_PAIRS = 4 };
        /** One SDO object address. */
        struct Pair {
            uint16_t index = 0;   ///< Object index.
            uint8_t subindex = 0; ///< Object subindex.
        } retained[RETAINED_PAIRS];
        Pair lastCompleted;
        bool lastCompletedValid = false;
        uint8_t retainedCount = 0;
        bool drainRefused = false, drainActive = false, drainSuccess = false;
        // Prompt 55: a no-marker settlement keeps the pre-reopening pairs until a success.
        bool settledWithoutMarker = false, keepRetained = false;
        // Accepted-correlation mark of the current server session, and its copy per request.
        bool marked = false, markedAtAdmission = false;
        // Unresolved only by an observed boot-up that left no client frame in local TX, no retained
        // pair and no refusal: the next reopening rests on that boundary, not on the accepted
        // premise, so it sets no mark (backlog S75). Anything that adds risk clears it.
        bool bootBoundary = false;
        uint32_t markSessions = 0;
        uint32_t requalifications = 0;
        uint64_t reopenedUs = 0;
        uint64_t firstTxReportUs = 0;
        uint64_t txStartUs = 0; // Handoff, or SDK submission when an adapter reported it.
        // Evidence of the latest request frame (rule C3): a positive TX report, a server frame.
        bool frameConfirmed = false, frameAnswered = false;
        SdoAnswer evidence = SdoAnswer::NONE; // Of the current terminal.
        bool txUnsubmitted = false; // Held short of the SDK and not since submitted, terminal or not.
        bool experimentArmed = false, experimentActive = false;
        uint32_t experimentAuthorization = 0;
        Generation experimentNodeGeneration = 0;
        SdoTransfer experimentUpload;
        uint32_t generation = 0, frame = 0;
        uint64_t queueCutoff = 0, responseCutoff = 0;
        uint64_t handoffUs = 0, handoffCutoff = 0;
        uint64_t admittedUs = 0;
        Generation nodeGeneration = 0;
        SdoTransfer work;
        SdoCompletion completion;
        uint8_t upload[32] = {}, uploaded = 0;
        Frame lastReply;
        bool replyValid = false;
        SdoRxObservation observation;
        // Before passive routing exists, retain service provenance for initial attachment.
        // It is consumed when a node anchor is installed, not a second current cache.
        ObservationTime unanchoredService;
        ObservationTime unanchoredSdo;
        bool unanchoredServiceFromSdo = false;
        bool networkConfigured = false;
        NodeSnapshot network;
        NetworkObserver observer;
    } channels_[CHANNELS];
    uint8_t restrictedNodes_[CHANNELS] = {};
    uint64_t lastUs_ = 0;
    ControllerState controllerState_ = ControllerState::UNKNOWN;
    ProtocolMode protocolMode_ = ProtocolMode::CANOPEN;
    bool rawConfigurationCurrent_ = true;
    NetworkObservation networkHistory_[NETWORK_HISTORY];
    uint8_t networkHead_ = 0, networkCount_ = 0;
    uint32_t networkDropped_ = 0;
    CO_NMT_t nmtEngine_ = {};
    CO_CANmodule_t nmtPort_ = {};
    NmtCompletion nmtCompletion_;
    bool nmtOccupied_ = false, nmtTerminal_ = false, nmtHeld_ = false;
    uint32_t nmtGeneration_ = 0;
    uint64_t nmtQueueCutoff_ = 0;
    uint64_t nmtTxStartUs_ = 0; // Handoff, or SDK submission when an adapter reported it.
    bool validNmt(NmtRequestId id) const;
    void serviceNmt(uint64_t nowUs);
    void expireNmt(uint64_t nowUs);
    void finishNmt(NmtOutcome outcome, uint64_t nowUs);
    void recordNmtIntent(uint64_t nowUs, bool present);
    bool checkWork(uint8_t slot, const SdoTransfer& work, uint64_t nowUs) const;
    bool checkShape(const Channel& channel, const SdoTransfer& work, uint64_t nowUs) const;
    bool workEligible(uint8_t slot, const Channel& channel, uint64_t nowUs) const;
    bool start(uint8_t slot, const SdoTransfer& work, uint64_t nowUs, SdoRequestId& id,
               uint64_t initialQueueDeadline);
    static bool possibleWork(const Channel& channel);
    static bool localTxRetired(const Channel& channel);
    static void retireBootPairs(Channel& channel);
    static void retainPair(Channel& channel, uint16_t index, uint8_t subindex);
    static void retainFrame(Channel& channel, const Frame& frame);
    static bool retainedFrame(const Channel& channel, const Frame& frame);
    void applyNmt(uint64_t nowUs);
    void observeNmt(NodeSnapshot& state, const ObservationTime& time, NmtState observed);
    bool eligibleSdo(uint8_t slot, const SdoTransfer& work, uint64_t nowUs) const;
    bool configurationPremises(uint8_t slot, const Binding& previous, uint64_t nowUs) const;
    bool authorizeExperiment(uint8_t slot, const SdoTransfer& work, Generation nodeGeneration,
                             uint32_t authorizationId, uint64_t nowUs);
    bool experimentMatches(uint8_t slot, const SdoTransfer& work, uint64_t nowUs,
                           bool admitted) const;
    struct PdoSlot {
        bool bound = false, reused = false;
        // Only an explicit map withdrawal permits checked replacement at the
        // newer current configuration epoch; lifecycle revocation is not that request.
        bool configurationReplacementAllowed = false;
        uint8_t anchor = 0;
        PdoRecord record;
        PdoObserver observer;
    } pdos_[PDO_ROUTES];
    void revokePdo(unsigned slot, bool mapUncertain, uint64_t nowUs);
    void revokeNodePdos(unsigned anchor, bool mapUncertain, uint64_t nowUs);
    bool currentPdoBinding(unsigned anchor, const Binding& binding) const;
    bool dispatchPdo(const Frame& frame, bool timeKnown, uint64_t receivedUs, uint64_t nowUs, bool& matched);
    bool pdoIdentifier(uint32_t id, bool extended) const;
    bool valid(SdoRequestId id) const;
    void expire(Channel& c, uint64_t nowUs);
    void pump(Channel& c, uint64_t nowUs);
    void finish(Channel& c, SdoOutcome outcome, uint64_t nowUs, int32_t returned = 0,
                bool abortValid = false, uint32_t abortCode = 0);
    void abort(Channel& c, SdoOutcome outcome, uint32_t code, uint64_t nowUs);
    int32_t stageAbort(Channel& c, uint32_t code, uint64_t nowUs);
    void retire(Channel& c);
    bool receiveFrame(const Frame& frame, bool receivedTimeKnown, uint64_t receivedUs, uint64_t nowUs,
                      bool boundsKnown = false, uint64_t earliestUs = 0, uint64_t latestUs = 0);
    int networkAnchor(uint8_t slot) const;
    void recordNetwork(const NetworkObservation& observation);
    bool dispatchNetwork(const Frame& frame, const NetworkRoute* source, bool timeKnown,
                         uint64_t receivedUs, uint64_t nowUs, bool boundsKnown = false,
                         uint64_t earliestUs = 0, uint64_t latestUs = 0);
    void invalidateNode(unsigned anchor, NetworkInvalidation cause, uint64_t nowUs, bool resetObserved = false);
    void stopSdo(unsigned anchor, uint64_t nowUs);
    void recordSdo(Channel& channel, const ObservationTime& time);
};
} // namespace CANOPEN
} // namespace MotorControlCAN
