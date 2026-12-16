/** @file ProbeApp.h
 * @brief Explicit native read application over the sole existing CAN owner.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <LichuanAxisSession.h>
#include "CanBusOwner.h"
#include "ProbePlatform.h"
#include <MotorControlCAN/Axis.h>
#include <MotorControlCAN/profiles/lichuan_c/Tuning.h>

namespace MotorControlCANExample {
class NodeSupervisor;
class SupervisedTransfer;
class ProbeDevice;
class ProbeCommissioning;
class RuntimeNodeTable;
/** Check the four product fields of a typed observation against an explicit table declaration.
 * @param observed Product identity and original read window. @param current Current route and boot.
 * @param expected Declared product. Firmware comparison remains the native action's responsibility.
 * @param nowUs Current owner time. @param maximumAgeUs Maximum age of earliest field, zero disables age only.
 * @return Local refusal for another target, stale evidence or product mismatch. */
MotorControlCAN::Status checkNodeProduct(const MotorControlCAN::LICHUAN_C::IdentityObservation& observed,
    const MotorControlCAN::LICHUAN_C::ReadTarget& current, const MotorControlCAN::LICHUAN_C::IdentityValues& expected,
    uint64_t nowUs, uint64_t maximumAgeUs) noexcept;
using MotorControlCANOwner::CanBusOwner;
using MotorControlCANOwner::Health;
using MotorControlCANOwner::RequestId;
using MotorControlCANOwner::SequenceId;
/** Local coordinate command; never admits owner work or changes a drive. */
enum class HostAxisCommandKind : uint8_t {
    QUERY,     ///< Inspect cached offline interpretation.
    CONFIGURE, ///< Reconstruct explicit offline coordinate facts.
    ORIGIN,    ///< Establish host zero from supplied stationary evidence.
    PREPARE    ///< Preview target arithmetic without admitting motion.
};
/** Explicit host facts supported by the common AxisConfig. */
enum class HostAxisField : uint8_t {
    COMMAND_SCALE,    ///< Command increments per motor turn.
    GEAR,             ///< Motor turns per load turn.
    FULL_STEP_SCALE,  ///< Optional full motor steps per motor turn.
    LEAD,             ///< Millimetres of load travel per load turn.
    ENCODER_SCALE,    ///< Selected encoder counts per configured feedback basis.
    ENCODER_ID,       ///< Application identity of the feedback source.
    ENCODER_BASIS,    ///< Motor turn, load turn or millimetre feedback basis.
    ENCODER_POLARITY, ///< Feedback polarity, exactly +1 or -1.
    POLARITY,         ///< Command polarity, exactly +1 or -1.
    NATIVE_LIMITS,    ///< Inclusive absolute command-coordinate bounds.
    SOFT_LIMITS,      ///< Optional inclusive absolute command-coordinate bounds.
    RELATIVE_BASES    ///< Explicit actual/commanded/queued witness-policy bitmask.
};
/** Copied exact local intent. Unused fields do not affect a command. */
struct HostAxisCommand {
    HostAxisCommandKind kind = HostAxisCommandKind::QUERY; ///< Selected operation.
    HostAxisField field = HostAxisField::COMMAND_SCALE;    ///< CONFIGURE fact.
    MotorControlCAN::Rational value;       ///< Scale, integer setting or exact native origin.
    MotorControlCAN::Rational secondValue; ///< Inclusive maximum for a limits field.
    bool clear = false;                    ///< Clear optional scale or software limits only.
    MotorControlCAN::EncoderBasis encoderBasis = MotorControlCAN::EncoderBasis::
        MOTOR_TURN;                            ///< ENCODER_BASIS selection, not an inferred scale.
    MotorControlCAN::PositionRequest position; ///< PREPARE arithmetic intent.
};
/** Owned output, published only on successful local dispatch. */
struct HostAxisView {
    MotorControlCAN::AxisConfig configuration; ///< Active only when configured.
    MotorControlCAN::PreparedTarget prepared;  ///< Active for successful PREPARE.
    bool configured = false;                   ///< Explicit host interpretation exists.
    bool offline = true;         ///< This workspace is never the selected live binding.
    bool referenceKnown = false; ///< Stored qualified native witness; not a freshness claim.
};
/** Explicit application interface facts; unknown fields are not zero-valued evidence. */
struct HostInterfaceFacts {
    bool interfaceKnown = false;       ///< Qualifies interfaceId.
    uint32_t interfaceId = 0;          ///< Application physical-interface identity.
    bool bitrateKnown = false;         ///< Qualifies bitrateBitsPerSecond.
    uint32_t bitrateBitsPerSecond = 0; ///< Supplied controller configuration, never changed here.
};
/** Host wiring declaration only; no terminal function, electrical state or model claim. */
enum class HostWiringUse : uint8_t {
    UNKNOWN,  ///< No host wiring declaration exists.
    UNUSED,   ///< Application declares the host label unconnected.
    CONNECTED ///< Application declares a connection, without electrical qualification.
};
/** One selected target and one finite typed read. No startup request, command
 * parser or implicit motion. The application owns read stepping. A separately
 * attached SupervisedTransfer applies the selected node's explicit retry policy.
 * The owner receives and retains service terminals.
 * One cooperative caller serializes mutation, including platform callbacks.
 */
class ProbeApp {
  public:
    /** Borrow stationary resources; construction performs no I/O or selection.
     * @param[in] owner Sole CAN receive/scheduling owner, outlives this application.
     * @param[in] platform Bounded byte/time facility, outlives this application.
     */
    ProbeApp(CanBusOwner& owner, ProbePlatform& platform) noexcept;
    /** Bind the one optional application device helper, without traffic.
     * @param device Stationary same-owner helper. Existing different attachment is refused.
     * @return True for the sole attachment; borrowed until app destruction or detachDevice. */
    bool attachDevice(ProbeDevice& device) noexcept;
    /** @param device Helper about to end its lifetime. Other attachments remain intact; a later
     * attachDevice may bind another helper. No traffic. */
    void detachDevice(const ProbeDevice& device) noexcept { if (device_ == &device) device_ = nullptr; }
    /** Check admission for ordinary addressed work, including each member of a discovery plan.
     * Passive observation, the supervisor's due probe and checked stops have distinct paths.
     * @param address CANopen node ID, or zero to check every declaration before broadcast.
     * @return False for any matching disabled or Offline node. */
    bool nodeWorkAllowed(uint32_t address) const noexcept;
    /** @param table Sole application node table, borrowed until its destructor clears this attachment. */
    void setNodeTable(const RuntimeNodeTable& table) noexcept;
    /** @param table Table about to end its lifetime. Other attachments remain intact. */
    void clearNodeTable(const RuntimeNodeTable& table) noexcept { if (nodeTable_ == &table) nodeTable_ = nullptr; }
    /** @param current Native target. @param observed Checked identity acquired for that target.
     * @param nowUs Owner time. @param maximumAgeUs Inclusive native age guard, zero disables age only.
     * @return Table product check for a controlled binding. An application without a table uses its native gates. */
    MotorControlCAN::Status checkDeclaredProduct(const MotorControlCAN::LICHUAN_C::ReadTarget& current,
        const MotorControlCAN::LICHUAN_C::IdentityObservation& observed, uint64_t nowUs, uint64_t maximumAgeUs) noexcept;
    /** Check the last matching typed identity on this exact controlled slot and controller epoch.
     * @param current Current route, binding, configuration and boot. @param nowUs Owner time.
     * @param maximumAgeUs Inclusive age from the first observed field, zero disables age only.
     * @return OK for fresh matching evidence or for a graph without a node table. */
    MotorControlCAN::Status requireDeclaredProduct(const MotorControlCAN::LICHUAN_C::ReadTarget& current,
            uint64_t nowUs, uint64_t maximumAgeUs) const noexcept;
    /** @param owner Expected sole owner. @return True only for this stationary owner graph. */
    bool usesOwner(const CanBusOwner& owner) const noexcept { return &owner == &owner_; }
    ProbeApp(const ProbeApp&) = delete;            ///< No copying live reservation/result handles.
    ProbeApp& operator=(const ProbeApp&) = delete; ///< Stationary application storage.
    /** @return Borrowed offline interpretation, null before explicit initialization. */
    const MotorControlCAN::AxisConfig* axisConfig() const noexcept;
    /** @return Borrowed stored witness, null before a qualified native relation is supplied. */
    const MotorControlCAN::AxisReference* axisReference() const noexcept;
    /** Establish an explicit offline arithmetic workspace without geometry or position evidence.
     * The synthetic identity never adopts selected(), reserves work or enters a live session.
     * @return Local validation status; unchanged if already initialized.
     */
    MotorControlCAN::Status initializeOfflineAxis() noexcept;
    /** Copy an initial explicit host interpretation, isolated from all live bindings.
     * @param config Valid caller facts; origins/soft limits must be unknown.
     * @return Local status; atomic failure, including an already established workspace.
     */
    MotorControlCAN::Status establishHostAxis(const MotorControlCAN::AxisConfig& config) noexcept;
    /** Checked core reconfiguration with caller-qualified evidence; never synthesizes standstill.
     * @param candidate Desired facts with current epochs. @param evidence Current witness.
     * @return configureAxis status; configuration and retained witness atomic on failure.
     */
    MotorControlCAN::Status
    configureHostAxis(const MotorControlCAN::AxisConfig& candidate,
                      const MotorControlCAN::AxisReference& evidence) noexcept;
    /** Retain a checked caller position witness with its original observation time.
     * @param reference Matching current native relation; supplied time/age retained unchanged.
     * @return Core validation status; no inference of idle, stationary or physical evidence.
     */
    MotorControlCAN::Status
    setHostAxisReference(const MotorControlCAN::AxisReference& reference) noexcept;
    /** Establish a host zero using the ordinary checked core API.
     * @param native Exact native coordinate of zero. @param evidence Qualified stationary witness.
     * @return Core status; atomic failure, no device-counter change.
     */
    MotorControlCAN::Status
    setHostAxisOrigin(int64_t native, const MotorControlCAN::AxisReference& evidence) noexcept;
    /** Pure target arithmetic with stored evidence only when required.
     * @param request Exact intent, including current configuration generation.
     * @param nowUs Supplied preparation microseconds, no observation-time renewal.
     * @param output Owned target, unchanged on failure. @return preparePosition status.
     */
    MotorControlCAN::Status previewPosition(const MotorControlCAN::PositionRequest& request,
                                            uint64_t nowUs,
                                            MotorControlCAN::PreparedTarget& output) const noexcept;
    /** Dispatch host commands. CONFIGURE edits an offline workspace by explicit reconstruction;
     * it cannot establish origin, reference or drive applicability. ORIGIN requires a supplied
     * stationary witness. PREPARE fills the current generation, never admits motion.
     * @param command Copied local intent. @param nowUs Supplied nondecreasing us for evidence.
     * @param output Owned snapshot, unchanged on failure. @return Local/core status.
     */
    MotorControlCAN::Status executeHostAxis(const HostAxisCommand& command, uint64_t nowUs,
                                            HostAxisView& output) noexcept;
    /** @param facts Explicit firmware/application facts; no controller configuration occurs.
     * @return False unchanged for known zero bitrate; unknown payload fields are ignored.
     */
    bool setHostInterfaceFacts(const HostInterfaceFacts& facts) noexcept;
    /** @return Cached application facts, with explicit unknown flags; no I/O. */
    HostInterfaceFacts hostInterfaceFacts() const noexcept { return hostInterface_; }
    /** Host labels di0..di6 use slots 0..6; do0..do2 use slots 7..9.
     * @param terminal Finite label slot, below 10. @param use Explicit host declaration.
     * @return False unchanged for invalid slot/value. No model/electrical claim or I/O.
     */
    bool setHostWiring(uint8_t terminal, HostWiringUse use) noexcept;
    /** @param terminal Slot below 10. @param output Declaration, unchanged for invalid slot.
     * @return True for a valid host label, independent of selected model applicability.
     */
    bool hostWiring(uint8_t terminal, HostWiringUse& output) const noexcept;
    /** Select explicit configured route facts without device traffic.
     * @param[in] target Copied valid channel/node epoch; no presence/model claim.
     * @return False unchanged while a read is retained or for invalid/unknown binding.
     * Channel currentness and session eligibility are additionally checked at admission.
     */
    bool select(const MotorControlCAN::LICHUAN_C::ReadTarget& target) noexcept;
    /** Follow the selected axis's own checked host/native configuration advance.
     * @param previous Exact selection before the advance.
     * @param current Same route/node/binding with exactly the next configuration epoch,
     * already adopted by the sole owner and its registered axis session.
     * @return False unchanged for any mismatch. Success changes selection only; retained
     * reads keep their original provenance and become stale, rather than being renewed or
     * discarded. No selection of another axis, reservation, command or I/O is performed. */
    bool
    followSelectionConfiguration(const MotorControlCAN::LICHUAN_C::ReadTarget& previous,
                                 const MotorControlCAN::LICHUAN_C::ReadTarget& current) noexcept;
    /** @return Borrowed selection until successful select/destruction; null before selection. */
    const MotorControlCAN::LICHUAN_C::ReadTarget* selected() const noexcept;
    /** @param previous Retired binding to deselect. Copied results keep their provenance. */
    void forgetSelection(const MotorControlCAN::Binding& previous) noexcept;
    /** Explicitly prepare finite raw identity reads, without transmitting.
     * @param[in] nowUs Nondecreasing supplied monotonic us; zero valid.
     * @param[in] deadlineUs Exclusive immutable overall cutoff, greater than nowUs.
     * @param[in] options Copied nonzero queue/response budgets; not vendor timing.
     * @return False unchanged for no selection, retained read, stale reservation,
     * invalid budgets or exhausted operation IDs. No bootstrap permission is implied.
     */
    bool requestIdentity(uint64_t nowUs, uint64_t deadlineUs,
                         const MotorControlCAN::LICHUAN_C::ReadOptions& options) noexcept;
    /** Explicit minimal 1000 upload, not an identity sweep or non-changing-read assertion.
     * @param nowUs As requestIdentity. @param deadlineUs As requestIdentity.
     * @param options As requestIdentity. @return Same preparation/retention contract.
     */
    bool requestProbe(uint64_t nowUs, uint64_t deadlineUs,
                      const MotorControlCAN::LICHUAN_C::ReadOptions& options) noexcept;
    /** Explicitly prepare six raw communication configuration uploads, never writes.
     * @param[in] nowUs Same monotonic time domain as requestIdentity.
     * @param[in] deadlineUs Exclusive future overall cutoff.
     * @param[in] options Copied nonzero queue/response budgets.
     * @return Same atomic local-preparation contract as requestIdentity.
     */
    bool requestConfig(uint64_t nowUs, uint64_t deadlineUs,
                       const MotorControlCAN::LICHUAN_C::ReadOptions& options) noexcept;
    /** Prepare explicit raw state blocks, with no status dialect or harmless-read inference.
     * @param nowUs Same supplied monotonic microseconds.
     * @param deadlineUs Exclusive immutable future cutoff.
     * @param options Copied nonzero queue/response budgets.
     * @param blockMask Nonzero StateBlock bits 0..5, no implicit selection.
     * @return Same atomic preparation contract as requestIdentity; no traffic yet.
     */
    bool requestState(uint64_t nowUs, uint64_t deadlineUs,
                      const MotorControlCAN::LICHUAN_C::ReadOptions& options,
                      uint8_t blockMask) noexcept;
    /** Prepare an ordinary finite read after checking every field against DEC-1.
     * @param kind PROBE, IDENTITY, CONFIG, STATE or a typed native driver read kind.
     * @param nowUs Nondecreasing supplied monotonic us, zero valid.
     * @param deadlineUs Exclusive immutable future cutoff.
     * @param options Explicit queue/response budgets and applicable width policy.
     * @param stateMask Nonzero StateBlock bits for STATE, zero for every other kind.
     * @return Local status. UNSUPPORTED/READ_EFFECT means Q20 refuses the complete plan,
     * before any reservation, operation or read publication. All refusal paths preserve
     * the retained read and admit no work. A configured repeat preserves unknown effects.
     * Reviewed experiment callers retain the separate requestIdentity/config/state path.
     */
    MotorControlCAN::Status
    requestOrdinaryRead(MotorControlCAN::LICHUAN_C::ReadKind kind, uint64_t nowUs,
                        uint64_t deadlineUs, const MotorControlCAN::LICHUAN_C::ReadOptions& options,
                        uint8_t stateMask = 0) noexcept;
    /** Request a single reviewed target read in a held RPDO2 experiment.
     * @param commissioning Helper that retained the confirmed target-only map.
     * @param trialRecord Current external release and standstill attestation.
     * @param nowUs Monotonic time in microseconds. @param deadlineUs Exclusive cutoff.
     * @param options Explicit response budget. No repeat or automatic SYNC.
     * @return Admission only. Service the owner and check getDriver before using the result.
     */
    MotorControlCAN::Status requestRpdoInspection(ProbeCommissioning& commissioning,
        uint32_t trialRecord, uint64_t nowUs, uint64_t deadlineUs,
        const MotorControlCAN::LICHUAN_C::ReadOptions& options) noexcept;
    /** Prepare a checked ordinary read for an explicit current axis without changing selection.
     * Parameters and failure atomicity match requestOrdinaryRead and requestOrdinaryStateAt.
     * The read remains subject to the same reviewed ordinary-read policy.
     * @param kind Explicit finite read kind available through the ordinary application.
     * @param target Explicit configured route with current node and binding generations.
     * @param nowUs Owner monotonic admission time in microseconds.
     * @param deadlineUs Absolute operation cutoff in the same clock.
     * @param options Per-service timing and read permissions.
     * @param mask Requested STATE blocks, zero for other read kinds.
     * @return Admission status; rejection preserves the preceding read. */
    MotorControlCAN::Status requestOrdinaryReadAt(MotorControlCAN::LICHUAN_C::ReadKind kind,
            const MotorControlCAN::LICHUAN_C::ReadTarget& target, uint64_t nowUs, uint64_t deadlineUs,
            const MotorControlCAN::LICHUAN_C::ReadOptions& options, uint8_t mask = 0) noexcept {
        return requestAt(kind, target, nowUs, deadlineUs, options, mask, true);
    }
    /** Prepare an explicitly selected startup readback group on a current route. The caller owns
     * the configured review intent and any exact upload grant required by the owner. Does not
     * change the ordinary read policy or establish harmless effects. No selection change.
     * @param kind STATE, CONFIG, DRIVER_MOTION_PARAMETERS, IO_INPUT_CONFIGURATION or PDO mapping.
     * @param target Current explicit target. @param nowUs Owner time in microseconds.
     * @param deadlineUs Exclusive operation cutoff. @param options Service policy, including PDO number.
     * @param mask STATE block selection, zero otherwise.
     * @param previousGrantOperation Last operation granted on the map's channel, zero without prior grants.
     * @return Local preparation status. */
    MotorControlCAN::Status requestStartupReadAt(MotorControlCAN::LICHUAN_C::ReadKind kind,
            const MotorControlCAN::LICHUAN_C::ReadTarget& target, uint64_t nowUs, uint64_t deadlineUs,
            const MotorControlCAN::LICHUAN_C::ReadOptions& options, uint8_t mask = 0,
            uint32_t previousGrantOperation = 0) noexcept;
    /** Sample the nine documented input configuration fields on an explicitly selected Lichuan
     * axis. Uses the same reviewed finite plan as the checked startup recipe. Requires a usable
     * channel. Effects remain unqualified and no upload permission is granted by this call.
     * @param target Current axis. @param nowUs Owner time. @param deadlineUs Exclusive cutoff.
     * @param options Per-service timing. @return Local admission status. */
    MotorControlCAN::Status requestInputConfigurationAt(const MotorControlCAN::LICHUAN_C::ReadTarget& target,
            uint64_t nowUs, uint64_t deadlineUs, const MotorControlCAN::LICHUAN_C::ReadOptions& options) noexcept {
        return requestAt(MotorControlCAN::LICHUAN_C::ReadKind::IO_INPUT_CONFIGURATION, target, nowUs,
                         deadlineUs, options, 0, false);
    }
    /** Prepare a checked state read for an explicit current axis without changing console selection.
     * @param target Explicit configured route with current node and binding generations.
     * @param nowUs Owner monotonic admission time in microseconds.
     * @param deadlineUs Absolute operation cutoff in the same clock.
     * @param options Per-service timing and read permissions.
     * @param mask Requested state blocks.
     * @return Admission status; rejection preserves the preceding read. */
    MotorControlCAN::Status requestOrdinaryStateAt(const MotorControlCAN::LICHUAN_C::ReadTarget& target,
            uint64_t nowUs, uint64_t deadlineUs, const MotorControlCAN::LICHUAN_C::ReadOptions& options,
            uint8_t mask) noexcept {
        return requestAt(MotorControlCAN::LICHUAN_C::ReadKind::STATE, target, nowUs, deadlineUs, options, mask, true);
    }
    /** Prepare an explicitly requested discovery read without changing host selection.
     * @param kind PROBE or IDENTITY; other read kinds are rejected before reservation.
     * @param target Copied configured route/node epochs, independent of selected().
     * @param nowUs Nondecreasing supplied microseconds, zero valid.
     * @param deadlineUs Exclusive immutable future cutoff.
     * @param options Explicit reviewed acquisition budgets/width policy, not read permission.
     * @return Same preparation/retention contract as requestIdentity, except that no host
     * selection is required or published. Discovery consumes the typed read context directly;
     * selected-target getters still require their matching host selection. Preparation issues no I/O.
     */
    bool requestDiscoveryRead(MotorControlCAN::LICHUAN_C::ReadKind kind,
                              const MotorControlCAN::LICHUAN_C::ReadTarget& target,
                              uint64_t nowUs, uint64_t deadlineUs,
                              const MotorControlCAN::LICHUAN_C::ReadOptions& options) noexcept;
    /** Cancel the current read locally, retaining any pending owner terminal for advanceRead.
     * @param nowUs Nondecreasing supplied microseconds; earlier terminal/deadline wins.
     * @return False for no active read or invalid time; true performs no receive/new TX.
     * Between fields, settles the typed context directly. After possible TX, the exact
     * pending service settles normally, then cancellation withdraws any remaining fields.
     * No later field can be admitted after withdrawal; this never means motor stop.
     */
    bool cancelRead(uint64_t nowUs) noexcept;
    /** Interrupt an acquisition's current native service as well as withdrawing later fields.
     * Unlike ordinary console withdrawal, this deliberately settles possible TX as uncertain
     * and can quarantine its channel. It is used by explicit diagnostic experiment interruption.
     * @param nowUs Nondecreasing supplied us. @return False unchanged without active read or
     * on invalid time; retained native terminal/deadline wins. Never a motor stop or retry. */
    bool interruptRead(uint64_t nowUs) noexcept;
    /** Run owner first with fixed nonzero budgets, then bounded platform I/O.
     * @param[in] nowUs Supplied nondecreasing us; callers may acquire it via platform.nowUs.
     * @return False for backward time/owner rejection, with no platform callbacks.
     * At most one new read field is admitted per turn. Full result capacity waits
     * within the original deadline. An attached supervisor can transfer a failed
     * field's terminal to its attempt history and admit an eligible repeat. The
     * final field terminal remains for advanceRead. Output pressure never gates service.
     * When the turn's sessions, supervisor or read admitted SDO work after the owner turn,
     * a dispatch turn (see dispatch) hands it off at the same nowUs: the owner's queue cutoff
     * counts from admission, so a response timeout shorter than the gap between turns must
     * not spend it waiting for the next turn.
     */
    bool service(uint64_t nowUs) noexcept;
    /** Service with explicit owner work bounds instead of the default nonzero budgets.
     * @param nowUs Supplied nondecreasing microseconds.
     * @param budget Caller work bounds, clamped/validated by the same owner; zero work stays zero.
     * The same-turn dispatch uses only this budget's tx and starts, and runs only when both are
     * nonzero.
     * @return Same service result/retention contract; at most one read field is admitted.
     */
    bool service(uint64_t nowUs, const MotorControlCANOwner::ServiceBudget& budget) noexcept;
    /** Hand off work admitted since the last owner turn, without receiving or settling.
     * One owner turn with only TX and start budgets: no receive, no TX reports or retirement
     * callbacks, no recovery poll. At the owner's own last time (an equal time is valid) it
     * moves no cutoff, and work admitted at that time cannot expire in it: its queue cutoff
     * and deadline lie later. The attached device's interface check runs first, as before
     * every owner turn. Sessions, the read and the platform are not advanced, and the app's
     * own time is neither checked nor advanced; the next service turn does that.
     * @param nowUs At least CanBusOwner::lastTimeUs; normally exactly that time.
     * @return False for a time before the owner's, a failed device withdrawal or owner
     * rejection; then nothing is handed off. A transport that needs a separate submission
     * step (TwaiAdapter promote) still needs it after this call.
     */
    bool dispatch(uint64_t nowUs) noexcept;
    /** Open one axis's session: latest controlword and stop work. An active read's
     * reservation passes to the session, and later reads use the session's. Each
     * open session has a distinct fairness producer; a read reserves an unused
     * producer until its reservation is released or adopted by that session.
     * @param[in] session Caller-owned closed session, borrowed until closed. Sessions are
     * large, so an application that sends no commands stores none.
     * @param[in] target Current route and node epoch.
     * @param[in] model Applicable model, supplied from application evidence.
     * @param[in] nowUs Supplied nondecreasing us.
     * @return The session, or null when session/producer capacity is full, this
     * binding has one, or the target is stale. Capacity comes from Capacity.h.
     */
    AxisSession* openAxis(AxisSession& session,
                          const MotorControlCAN::LICHUAN_C::ReadTarget& target,
                          MotorControlCAN::LICHUAN_C::SettingsModel model, uint64_t nowUs) noexcept;
    /** @param[in] binding Exact axis binding.
     * @return Open session of that binding, or null. Sessions advance in service.
     */
    AxisSession* axis(const MotorControlCAN::Binding& binding) noexcept;
    /** Forget a closed session before its caller-owned storage is released or reconstructed.
     * @param session Stationary session from this graph. @return False while it remains open. */
    bool forgetClosedAxis(AxisSession& session) noexcept;
    /** @return Current owner request handle by value; default invalid between fields. */
    RequestId pendingRequest() const noexcept { return retryWaiting_ ? RequestId() : pending_; }
    /** Attach caller-owned policy and one stationary retry/probe row per configured lane.
     * @param supervisor Owner-task policy. @param rows Caller-owned array. @param count Array length. */
    void attachTransferSupervisor(NodeSupervisor& supervisor, SupervisedTransfer* rows, unsigned count) noexcept;
    /** Set borrowed, stationary per-object retry decisions for later explicitly requested
     * reads. No access grant, first read or effect reclassification follows from this call.
     * @param records Caller-owned array, immutable until replaced while idle. @param count Record count.
     * @return False without mutation for an active read, duplicate object, zero record or excess count. */
    bool setReadRepeatPermissions(const MotorControlCAN::LICHUAN_C::RepeatPermission* records, size_t count) noexcept;
    /** Evidence class of the latest owner terminal the current read consumed (prompt 55, guide rule
     * C3): the step that ended the read, or the latest one while it is active.
     * @param[out] output Copied class, unchanged when the read consumed no terminal yet.
     * @return False before the first consumed terminal of the current read. Cached, no I/O. */
    bool readEvidence(MotorControlCANOwner::EvidenceClass& output) const noexcept {
        if (!readEvidenceKnown_)
            return false;
        output = readEvidence_;
        return true;
    }
    /** Explicitly consume an inspected pending terminal and release its owner slot.
     * @param[in] nowUs Same nondecreasing us, at least terminal delivery time.
     * @return True advances the typed context, including failure, then releases the
     * service result. False leaves it retained. Borrowed owner result pointers expire
     * on success; context-owned raw evidence remains until releaseRead.
     */
    bool advanceRead(uint64_t nowUs) noexcept;
    /** @return Borrowed concrete context/history until next advance/release/destruction.
     * Use checked typed getters below for current observations; history is not freshness.
     */
    const MotorControlCAN::LICHUAN_C::ReadContext& readContext() const noexcept {
        return driverRead_.read;
    }
    /** Publish current successful raw identity, not model applicability.
     * @param[in] nowUs Nondecreasing supplied us.
     * @param[in] maximumAgeUs Nonzero inclusive per-field age.
     * @param[out] output Owned copy, unchanged for incomplete/wrong/stale read.
     * @return True only with a still-current reservation and checked typed evidence.
     */
    bool getIdentity(uint64_t nowUs, uint64_t maximumAgeUs,
                     MotorControlCAN::LICHUAN_C::IdentityObservation& output) const noexcept;
    /** Publish current successful minimal presence, not model/firmware qualification.
     * @param nowUs Supplied nondecreasing us. @param maximumAgeUs Nonzero original-observation age.
     * @param output Owned result unchanged on failure. @return Checked current PROBE only; no I/O.
     */
    bool getProbe(uint64_t nowUs, uint64_t maximumAgeUs,
                  MotorControlCAN::LICHUAN_C::ProbeObservation& output) const noexcept;
    /** Publish current six-field raw configuration, without adopting routes/timing.
     * @param[in] nowUs Nondecreasing supplied us.
     * @param[in] maximumAgeUs Nonzero inclusive per-field age.
     * @param[out] output Owned copy, unchanged on wrong/incomplete/stale context.
     * @return True only for checked current CONFIG evidence.
     */
    bool getConfig(uint64_t nowUs, uint64_t maximumAgeUs,
                   MotorControlCAN::LICHUAN_C::ConfigObservation& output) const noexcept;
    /** Publish one complete current raw state block without interpreted motion semantics.
     * @param block Exact selected StateBlock.
     * @param nowUs Supplied nondecreasing microseconds.
     * @param maximumAgeUs Nonzero inclusive per-field age.
     * @param output Owned result, unchanged on incomplete/stale/wrong evidence.
     * @return True only for checked typed evidence and a still-current reservation.
     */
    bool getStateBlock(MotorControlCAN::LICHUAN_C::StateBlock block, uint64_t nowUs,
                       uint64_t maximumAgeUs,
                       MotorControlCAN::LICHUAN_C::StateObservation& output) const noexcept;
    /** Publish a complete current native driver group; no units or applicability are inferred.
     * @param nowUs Supplied nondecreasing us. @param maximumAgeUs Nonzero original-evidence age.
     * @param output Owned typed observation, unchanged on refusal.
     * @return True only for a successful matching group under the still-current reservation.
     */
    bool getDriver(uint64_t nowUs, uint64_t maximumAgeUs,
                   MotorControlCAN::LICHUAN_C::DriverObservation& output) const noexcept;
    /** Publish a complete current I/O group, without electrical or terminal-layout inference.
     * @param nowUs Supplied nondecreasing us. @param maximumAgeUs Nonzero evidence age.
     * @param output Owned observation, unchanged on refusal. @return Checked current I/O only.
     */
    bool getIo(uint64_t nowUs, uint64_t maximumAgeUs,
               MotorControlCAN::LICHUAN_C::IoObservation& output) const noexcept;
    /** Publish complete current raw control words, without physical loop/encoder claims.
     * @param nowUs Supplied nondecreasing us. @param maximumAgeUs Nonzero evidence age.
     * @param output Owned observation, unchanged on refusal. @return Checked current CONTROL only.
     */
    bool getControl(uint64_t nowUs, uint64_t maximumAgeUs,
                    MotorControlCAN::LICHUAN_C::ControlObservation& output) const noexcept;
    /** Publish one complete current tuning group, retaining unknown ranges and units.
     * @param nowUs Supplied nondecreasing us. @param maximumAgeUs Nonzero evidence age.
     * @param output Owned observation, unchanged on refusal. @return Checked current tuning only.
     */
    bool getTuning(uint64_t nowUs, uint64_t maximumAgeUs,
                   MotorControlCAN::LICHUAN_C::TuningObservation& output) const noexcept;
    /** @param[out] output Cached selected-binding health; unchanged without a current binding.
     * @return Owner cached health result; no clock, I/O or service progress.
     */
    bool health(Health& output) const noexcept;
    /** Release a terminal read/reservation after inspection, never cancel active work.
     * @return True clears local history only when no pending request remains and
     * owner reservation release succeeds. A reservation held by an axis session stays
     * with the session. Does not clear quarantine or uncertainty.
     */
    bool releaseRead() noexcept;

  private:
    uint8_t producerFor(const MotorControlCAN::Binding& binding) const noexcept;
    ProbeDevice* device_ = nullptr;
    const RuntimeNodeTable* nodeTable_ = nullptr;
    struct ProductWitness {
        uint64_t earliestUs = 0;
        uint32_t binding = 0, configuration = 0, boot = 0, controller = 0;
    } products_[MotorControlCAN::CANOPEN::SdoClient::CHANNELS];
    bool declaredTarget(const MotorControlCAN::LICHUAN_C::ReadTarget& current) const noexcept;
    void observeProduct(uint64_t nowUs) noexcept;
    CanBusOwner& owner_;
    ProbePlatform& platform_;
    MotorControlCAN::AxisConfig hostAxis_;
    MotorControlCAN::AxisReference hostReference_;
    HostInterfaceFacts hostInterface_;
    HostWiringUse hostWiring_[10] = {};
    bool hostAxisConfigured_ = false;
    AxisSession* axes_[CanBusOwner::SEQUENCES] = {}; // One open session per reservation.
    MotorControlCAN::LICHUAN_C::ReadTarget target_;
    MotorControlCAN::LICHUAN_C::DriverContext driverRead_;
    SequenceId sequence_;
    RequestId pending_;
    NodeSupervisor* supervisor_ = nullptr;
    SupervisedTransfer* transfers_ = nullptr;
    SupervisedTransfer* managedRead_ = nullptr;
    unsigned transferCount_ = 0;
    bool retryWaiting_ = false;
    const MotorControlCAN::LICHUAN_C::RepeatPermission* permissions_ = nullptr;
    size_t permissionCount_ = 0;
    uint64_t lastUs_ = 0;
    uint32_t operation_ = 0;
    bool selected_ = false;
    bool readOwnsSequence_ = false;
    bool readWithdrawn_ = false;
    bool readEvidenceKnown_ = false;
    MotorControlCANOwner::EvidenceClass readEvidence_ = MotorControlCANOwner::EvidenceClass::LOCAL_END;
    MotorControlCAN::Status request(MotorControlCAN::LICHUAN_C::ReadKind kind, uint64_t nowUs,
                                    uint64_t deadlineUs,
                                    const MotorControlCAN::LICHUAN_C::ReadOptions& options,
                                    uint8_t mask = 0, bool ordinary = false) noexcept;
    MotorControlCAN::Status requestAt(MotorControlCAN::LICHUAN_C::ReadKind kind,
                                      const MotorControlCAN::LICHUAN_C::ReadTarget& target,
                                      uint64_t nowUs, uint64_t deadlineUs,
                                      const MotorControlCAN::LICHUAN_C::ReadOptions& options,
                                      uint8_t mask, bool ordinary, uint32_t previousGrantOperation = 0) noexcept;
    bool current() const noexcept;
    bool dispatch(uint64_t nowUs, const MotorControlCANOwner::ServiceBudget& work) noexcept;
};
} // namespace MotorControlCANExample
