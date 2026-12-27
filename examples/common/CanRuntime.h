/** @file CanRuntime.h
 * @brief Bounded application ingress shared by the host and the sole CAN worker.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "RuntimeCapacity.h"
#include "ReadRefusal.h"
#include <MotorControlCAN/ActionOperation.h>
#include <MotorControlCAN/Endpoint.h>
#include <MotorControlCAN/Status.h>
#include <stdint.h>
#include <type_traits>
#if MOTORCONTROLCAN_SDO_CHANNELS > 32
#include <bitset>
#endif

namespace MotorControlCANOwner { class CanBusOwner; }
namespace MotorControlCANExample {
/** One command/stop lane per physical channel, with the original two-lane executor minimum. */
constexpr unsigned CAN_RUNTIME_AXES = CAN_CONTROL_LANES < 2 ? 2 : CAN_CONTROL_LANES;
#if MOTORCONTROLCAN_SDO_CHANNELS <= 32
using CanAxisMask = std::conditional<CAN_RUNTIME_AXES <= 8, uint8_t, uint32_t>::type; ///< Runtime lane bits.
/** @param lane Runtime slot below CAN_RUNTIME_AXES. @return Just that lane's bit. */
inline CanAxisMask canAxisBit(unsigned lane) noexcept { return CanAxisMask(uint32_t(1) << lane); }
/** @return All and only representable runtime lanes. */
inline CanAxisMask canAllAxes() noexcept { return CanAxisMask(UINT32_MAX >> (32u - CAN_RUNTIME_AXES)); }
/** @param lanes Selected lanes. @return True when at least one lane is present. */
inline bool canAxisAny(CanAxisMask lanes) noexcept { return lanes != 0; }
/** @param lanes Selected lanes. @param word Zero-based group of 32 bits, low word first.
 * @return Raw word, zero for an absent word. */
inline uint32_t canAxisWord(CanAxisMask lanes, unsigned word) noexcept { return word ? 0 : lanes; }
#else
using CanAxisMask = std::bitset<CAN_RUNTIME_AXES>; ///< One bit per physical channel, including slots above 31.
/** @param lane Runtime slot below CAN_RUNTIME_AXES. @return Just that lane's bit. */
inline CanAxisMask canAxisBit(unsigned lane) noexcept { CanAxisMask one; one[lane] = true; return one; }
/** @return All and only representable runtime lanes. */
inline CanAxisMask canAllAxes() noexcept { return CanAxisMask().set(); }
/** @param lanes Selected lanes. @return True when at least one lane is present. */
inline bool canAxisAny(const CanAxisMask& lanes) noexcept { return lanes.any(); }
/** @param lanes Selected lanes. @param word Zero-based group of 32 bits, low word first.
 * @return Raw word, zero for an absent word. */
inline uint32_t canAxisWord(const CanAxisMask& lanes, unsigned word) noexcept {
    if (word > (CAN_RUNTIME_AXES - 1) / 32) return 0;
    uint32_t result = 0;
    for (unsigned bit = 0; bit < 32 && 32 * word + bit < CAN_RUNTIME_AXES; ++bit)
        if (lanes[32 * word + bit]) result |= uint32_t(1) << bit;
    return result;
}
#endif
constexpr unsigned CAN_COMMAND_CAPACITY = 4; ///< Ordinary commands queued for their first worker turn. Deferred work stays in its result slot.
constexpr unsigned CAN_EVENT_CAPACITY = 8; ///< Lossy notification capacity.
constexpr unsigned CAN_ORDINARY_RESULTS = 6; ///< Ordinary result reservations, including pending work.
constexpr unsigned CAN_RUNTIME_SLOTS = CAN_ORDINARY_RESULTS + 2 * CAN_RUNTIME_AXES + 2; ///< Includes urgent reservations.

/** Independent request-ID namespaces. Every source can use the entire nonzero 32-bit range. */
enum class CanSource : uint8_t {
    CONSOLE, ///< Existing correlated console requests.
    JOB, ///< Headless job table executor.
    APPLICATION, ///< Upper firmware caller.
    CONSOLE_HUMAN, ///< Generated request ID for a console line without a caller-supplied ID.
    SUPERVISOR, ///< Startup/reboot policy stop requests.
    BOARD_IO, ///< Stop button and machine-axis limit/home inputs.
    SELF_REPAIR, ///< Reference policy's independently identified worker admissions.
};
/** Typed upper-firmware requests and the original console protocol. */
enum class CanCommandKind : uint8_t {
    READ_STATE, ///< Read fresh state for this axis.
    ENABLE, ///< Explicit enable through its native gate.
    MOVE_ABSOLUTE, ///< Move to a command-coordinate destination.
    MOVE_RELATIVE, ///< Move by a command-coordinate displacement.
    VELOCITY, ///< Run signed native velocity for a bounded duration.
    STOP, ///< One explicitly named axis stop.
    GROUP_STOP, ///< Stop all attached axes through their independent native attempts.
    RELEASE, ///< Explicitly release the drive.
    RECOVER, ///< Explicit controller recovery.
    CLEAR_ALARM, ///< Reference policy's qualified, limited fault-clear attempt.
    CONSOLE_LINE, ///< Dispatch the immutable original line from its producer slot.
};
/** Console ingress lane; typed requests derive it from their kind. */
enum class CanPriority : uint8_t {
    ORDINARY, ///< Bounded FIFO within a channel.
    AXIS_STOP, ///< One urgent axis lane per stop kind.
    GROUP_STOP, ///< Reserved group request.
    RECOVERY, ///< Reserved controller request.
};
/** Foreground reservation outcome. Only ACCEPTED assigns an identity. */
enum class CanAdmission : uint8_t {
    ACCEPTED, ///< Delivery and exactly one terminal reserved.
    INVALID, ///< Malformed identity, binding, time or command.
    DUPLICATE, ///< This source still owns the same request ID.
    QUEUE_FULL, ///< Zero-wait delivery unavailable.
    RESULTS_FULL, ///< The applicable retained slot is occupied.
    STOP_HELD, ///< A stop protects this axis.
    INHIBITED, ///< Native or unresolved motion evidence blocks new motion.
    IDS_EXHAUSTED, ///< No new nonwrapping token exists.
    UNAVAILABLE, ///< The reference presence policy has closed this destination to new work.
};
/** Terminal classification independent of the call status and wire acknowledgement. */
enum class CanOutcome : uint8_t {
    PENDING, ///< No terminal supplied.
    SUCCEEDED, ///< Backend reported completion.
    REFUSED, ///< Backend or dispatch validation refused the operation.
    FAILED, ///< Started operation ended unsuccessfully.
    CANCELLED, ///< Withdrawn or superseded.
    EXPIRED, ///< Original cutoff elapsed.
    INHIBITED, ///< A motion fence became active before dispatch.
};
/** Request IDs 1..UINT32_MAX are local to each producer. Submission assigns the never-reused token. */
struct CanIdentity {
    CanSource source = CanSource::APPLICATION; ///< Originating producer.
    uint32_t requestId = 0; ///< Nonzero caller-owned ID.
    uint64_t token = 0; ///< Zero before admission.
};
/** Owned bounded command copied on acceptance. No buffer pointer crosses the queue. */
struct CanCommand {
    CanIdentity id; ///< Source and request ID on input.
    CanCommandKind kind = CanCommandKind::READ_STATE; ///< Actual requested operation.
    uint8_t channel = 0; ///< Bounded application lane, distinct from the wire node and logical axis ID.
    MotorControlCAN::Binding binding; ///< Original destination and epochs, checked again by the backend.
    uint32_t nodeGeneration = 0; ///< Optional native lifecycle epoch; zero freezes the latest available snapshot.
    uint64_t submittedUs = 0; ///< Frozen by ingress at publication, microseconds; caller value ignored.
    uint64_t deadlineUs = 0; ///< Exclusive cutoff including queue residence.
    bool noDeadline = false; ///< Explicit no-cutoff move only (or an original console line).
    int32_t targetSteps = 0; ///< Destination or displacement in native command increments.
    int32_t speedRpm = 0; ///< Positive native move speed or signed native finite velocity.
    uint32_t durationMs = 0; ///< Nonzero finite velocity duration, milliseconds.
    bool fast = false; ///< Explicit fast stop, otherwise normal; also applies to a finite velocity's stop.
    uint16_t textSlot = 0; ///< CONSOLE_LINE only. Keep immutable until the worker consumes the line or a queued terminal retires it.
    CanPriority priority = CanPriority::ORDINARY; ///< Original console line classification; other kinds imply priority.
    bool inspectOnly = false; ///< Local console control/inspection can run while a stop is held.
    bool localPolicyAccess = false; ///< Console-only access to host state while a presence gate is closed.
    bool passiveQuery = false; ///< Reads cached evidence and cannot conflict with a standstill acquisition.
    bool motion = false; ///< CONSOLE_LINE classified as motion by its own parser (including enable).
    /** CONSOLE_LINE whose inventory row is an upload-only device read: it cannot change drive state, so an
     *  uncertain end does not fence motion. READ_STATE implies it; other kinds, motion and priority lines ignore it. */
    bool readOnly = false;
};
/** Immutable result retained until its exact identity is taken. A local refusal never proves standstill. */
struct CanTerminal {
    CanIdentity id; ///< Exact accepted command.
    CanCommandKind kind = CanCommandKind::READ_STATE; ///< Original operation.
    uint8_t channel = 0; ///< Original lane.
    ReadRefusal readRefusal; ///< READ_STATE owner refusal, if any. Step zero for all other results.
    MotorControlCAN::Binding binding; ///< Original frozen axis binding.
    CanOutcome outcome = CanOutcome::PENDING; ///< Service outcome.
    MotorControlCAN::Status status; ///< Native/local reason, with static diagnostic text.
    uint64_t guardUs = 0; ///< Positive age cap named by the board or motion refusal, in microseconds.
    uint64_t completedUs = 0; ///< Worker publication time, microseconds.
    uint32_t nativeOperation = 0; ///< Native operation identity, if one was created.
    uint32_t nodeGeneration = 0; ///< Native lifecycle identity frozen at ingress.
    uint64_t deadlineUs = 0; ///< Original cutoff, also bounding any independently identified repeat.
    bool axisStop = false; ///< An addressed urgent stop, including console stops.
    bool fast = false; ///< Quick stop when axisStop is set.
    MotorControlCAN::ActionOutcome nativeOutcome = MotorControlCAN::ActionOutcome::NONE; ///< Retained native cause.
    MotorControlCAN::ActionExecution execution = MotorControlCAN::ActionExecution::NOT_TRANSMITTED; ///< Command evidence.
    MotorControlCAN::ActionCompletion completion = MotorControlCAN::ActionCompletion::NOT_OBSERVED; ///< Native observation.
    bool abortKnown = false; ///< A full unsigned SDO abort code is available.
    uint32_t abortCode = 0; ///< Native abort when abortKnown.
    bool uncertain = false; ///< Possible effects without sufficient confirmation.
    bool checkedStandstill = false; ///< This named stop's own qualifying observation.
    CanAxisMask affectedMask = 0; ///< Group member lanes addressed.
    CanAxisMask uncertainMask = 0; ///< Group member lanes with possible unresolved effects.
    CanAxisMask checkedMask = 0; ///< Group member lanes with their own checked standstill.
    bool standstillKnown = false; ///< A fresh READ_STATE reported standstill evidence.
    bool standstill = false; ///< Meaningful only with standstillKnown.
    bool inputKnown = false; ///< A fresh READ_STATE acquired logical input levels.
    uint32_t inputs = 0; ///< Reported logical input word when inputKnown; CL86-C supplies 2101:00.
    uint32_t knownInputsMask = UINT32_MAX; ///< Bits the backend defines when inputKnown; CL86-C defines X0..X6.
};
/** Whole queue observation; counters saturate. */
struct CanQueueStats {
    uint32_t depth = 0; ///< Current occupancy.
    uint32_t capacity = 0; ///< Configured item capacity.
    uint32_t highWater = 0; ///< Greatest observed occupancy.
    uint32_t overflow = 0; ///< Refused or overwritten items as appropriate to the queue.
};
/** Application presence gate. An unattached runtime keeps its original native observations. */
enum class CanPresenceGate : uint8_t {
    UNMANAGED, ///< No supervisor attached to the binding.
    OBSERVING, ///< Admits ordinary work under existing command guards.
    OFFLINE, ///< Refuses new ordinary work while permitting urgent stops.
    DISABLED ///< Occupied, bus-silent node.
};
/** One lane's native presence observations and motion fences, sampled by the sole worker. */
struct CanAxisStatus {
    CanPresenceGate presenceGate = CanPresenceGate::UNMANAGED; ///< Repeat-aware application admission decision.
    MotorControlCAN::Binding binding; ///< Current logical axis and epochs.
    uint32_t nodeGeneration = 0; ///< Current native boot/lifecycle epoch when available.
    bool configured = false; ///< Binding supplied by the backend.
    bool fault = false; ///< Native fault presently observed.
    bool motionInhibited = false; ///< Native fence or unresolved unchecked/uncertain result of a command that can change drive state.
    bool bootKnown = false; ///< Boot-up processing time available, including zero.
    bool noResponseKnown = false; ///< No-response terminal processing time available.
    bool heartbeatKnown = false; ///< Native heartbeat observed.
    bool responseKnown = false; ///< Latest SDO response met any strict node boundary at delivery.
    uint64_t bootUs = 0; ///< Most recent observed boot-up.
    uint64_t noResponseUs = 0; ///< Most recent native no-response terminal.
    uint64_t heartbeatUs = 0; ///< Most recent observed heartbeat.
    uint64_t responseUs = 0; ///< Raw response processing time. Use responseKnown for presence.
    uint32_t faultGeneration = 0; ///< Saturating fault occurrence count or observed rising edges.
    uint32_t noResponseGeneration = 0; ///< Native no-response occurrences, independent of resettable diagnostic totals.
    uint32_t uncertaintyGeneration = 0; ///< Saturating count of uncertain terminals affecting this lane, read-only ones included.
    uint32_t inhibitGeneration = 0; ///< Saturating generation of unresolved effects, including subsequent stops and reads while inhibited.
    uint64_t inhibitedUs = 0; ///< Time of the newest unresolved effect, including subsequent uncertainty (a read's too) while inhibited.
    uint32_t standstillGeneration = 0; ///< Advances only on explicit successful acknowledgement for this binding.
};
/** Atomically published worker observation. */
struct CanRuntimeStatus {
    uint64_t publishedUs = 0; ///< Latest processing time, microseconds.
    bool controllerReady = false; ///< Backend controller readiness, independent of drive state.
    CanAxisStatus axes[CAN_RUNTIME_AXES]; ///< Separate facts per channel.
};
/** Passive runtime statistics. RX overflow remains a bus observation. */
struct CanRuntimeStats {
    CanQueueStats command; ///< Ordinary queue including staged undelivered work.
    CanQueueStats results; ///< Reserved results including active and terminal.
    CanQueueStats event; ///< Lossy notifications.
    CanQueueStats tx; ///< Adapter TX queue.
    CanQueueStats rx; ///< Adapter RX queue.
    CanQueueStats trace; ///< Diagnostic trace queue.
    uint64_t heartbeat = 0; ///< Saturating count, incremented on every worker pass.
    uint64_t lastServiceUs = 0; ///< Most recent service pass start.
    uint64_t worstServiceGapUs = 0; ///< Largest interval between pass starts.
    uint64_t maximumPassUs = 0; ///< Largest measured elapsed pass.
    uint32_t passesPerSecond = 0; ///< Last observation window of at least one second.
    uint32_t slowPasses = 0; ///< Measured passes exceeding the caller's threshold.
    uint32_t minimumStackFreeBytes = UINT32_MAX; ///< Smallest reported stack margin in bytes; UINT32_MAX until sampled.
    uint32_t initAttempts = 0; ///< Explicit controller installation attempts.
    uint32_t initFailures = 0; ///< Unsuccessful installation attempts.
    uint32_t refused = 0; ///< Refused foreground submissions.
    uint32_t lostRefusals = 0; ///< Undelivered rejection diagnostics for never-admitted commands.
    uint32_t lostDiagnostics = 0; ///< Overwritten notifications and explicitly reported diagnostic output loss.
};
/** Lossy notifications, independent of retained result ownership. */
enum class CanEventKind : uint8_t {
    TERMINAL, ///< A result is available.
    STATE, ///< Interface state changed.
    PRESENCE, ///< Binding or presence changed.
    FAULT, ///< A fault was observed.
    SELF_REPAIR, ///< An explicit supervisor notification.
};
/** One bounded, non-owning notification. */
struct CanEvent {
    CanEventKind kind = CanEventKind::STATE; ///< Notification category.
    CanIdentity id; ///< Exact result identity for TERMINAL.
    uint8_t channel = 0; ///< Related lane, zero for bus-only events.
    uint64_t atUs = 0; ///< Event processing time.
};
/** Platform integration, installed once. The host can omit all hooks. */
struct CanRuntimeHooks {
    void* context = nullptr; ///< Stationary callback state.
    void (*lock)(void*) = nullptr; ///< Enter the short ingress critical section.
    void (*unlock)(void*) = nullptr; ///< Leave the critical section.
    /** Both or neither. Called under the short ingress lock; zero wait and no reentry. */
    bool (*enqueue)(void*, const CanIdentity&) = nullptr;
    bool (*dequeue)(void*, CanIdentity&) = nullptr; ///< Nonblocking external queue receive.
    void (*wake)(void*) = nullptr; ///< Called after unlocking on accepted work/cancellation.
};
/** Sole-worker callbacks, always outside the ingress lock. start runs exactly once. True from
 * start/poll means terminal; false means the backend owns pending work. cancel requests local
 * withdrawal once and poll still settles actual effects. The backend checks the frozen binding
 * and original cutoff before transmission and preserves any uncertainty through settlement. */
struct CanExecutor {
    void* context = nullptr; ///< Stationary backend/supervisor state.
    void (*service)(void*, uint64_t) = nullptr; ///< Optional owner pass if the outer worker does not already perform it.
    bool (*start)(void*, const CanCommand&, uint64_t, CanTerminal&) = nullptr; ///< Dispatch once outside the ingress lock.
    bool (*poll)(void*, const CanCommand&, uint64_t, CanTerminal&) = nullptr; ///< Settle dispatched native work or resume a declared pre-effect wait after supervision.
    void (*cancel)(void*, const CanCommand&, uint64_t) = nullptr; ///< Withdraw locally and retain settlement.
    void (*snapshot)(void*, uint64_t, CanRuntimeStatus&) = nullptr; ///< Copy current backend observations.
    void* applicationContext = nullptr; ///< Stationary application-step context.
    void (*beforeDispatch)(void*, uint64_t) = nullptr; ///< Step producers after status and supervision, before selecting new work.
    MotorControlCANOwner::CanBusOwner* owner = nullptr; ///< Actual sole owner passed to the optional supervisor.
    /** One call per pass before new dispatch, with native presence and every newly settled terminal. */
    void (*supervise)(void*, MotorControlCANOwner::CanBusOwner*, const CanRuntimeStatus&,
                      const CanTerminal*, unsigned, uint64_t) = nullptr;
};
/** Storage shared by submitters and the sole worker. */
namespace CanRuntimeDetail {
/** @cond INTERNAL */
enum class Phase : uint8_t { FREE, ENQUEUED, READY, DEFERRED, DISPATCHING, ACTIVE, DONE };
struct Slot {
    // At active settlement the terminal takes over this same reservation. A DONE slot no
    // longer needs the payload, and taking it constructs fresh command storage for reuse.
    struct Work {
        CanCommand command;
        uint64_t dispatchPass = 0;
    };
    union {
        Work work;
        CanTerminal result;
    };
    Slot() noexcept : work() {}
    const CanIdentity& identity() const noexcept { return phase == Phase::DONE ? result.id : work.command.id; }
    Phase phase = Phase::FREE;
    bool cancel = false, cancelSent = false, overtakenBeforeDispatch = false;
};
/** @endcond */
/** Stationary caller-owned storage; use the free functions after construction. Do not copy/reset live work. */
struct IngressState {
    IngressState() noexcept; ///< Start with empty queues, results and observations.
    /** @cond INTERNAL */
    IngressState(const IngressState&) = delete;
    IngressState& operator=(const IngressState&) = delete;
    CanRuntimeHooks hooks;
    Slot slots[CAN_RUNTIME_SLOTS];
    CanEvent events[CAN_EVENT_CAPACITY];
    CanRuntimeStatus status;
#if MOTORCONTROLCAN_SDO_CHANNELS > 4
    CanRuntimeStatus workerSnapshot; // Bounded worker stack in large-capacity builds.
#endif
    CanRuntimeStats stats;
    bool configured = false, serviced = false, yieldDeferredRecovery = false;
    uint64_t lastToken = 0, stopCut[CAN_RUNTIME_AXES] = {}, fastCut[CAN_RUNTIME_AXES] = {};
    uint64_t checkedStopPass[CAN_RUNTIME_AXES] = {}, inhibitAfterPass[CAN_RUNTIME_AXES] = {};
    uint64_t rateStartUs = 0;
    uint32_t ratePasses = 0;
    bool nativeInhibit[CAN_RUNTIME_AXES] = {};
    unsigned pollCursor = 0, ordinaryCursor = 0, stopCursor = 0, eventHead = 0;
    MotorControlCAN::Binding groupBindings[CAN_RUNTIME_AXES];
    uint32_t groupNodes[CAN_RUNTIME_AXES] = {};
    CanAxisMask groupSuperseded = 0;
    unsigned editingNode = UINT32_MAX;
    CanTerminal lastDispatch;
    bool dispatchTerminal = false;
    /** @endcond */
};
} // namespace CanRuntimeDetail
/** Install paired lock/unlock and optional external queue hooks once, before concurrent use.
 * @param state Fresh stationary ingress. @param hooks Callbacks borrowed for its lifetime.
 * @return False without mutation for a live runtime, existing configuration or unpaired hooks. */
bool canRuntimeConfigure(CanRuntimeDetail::IngressState& state, const CanRuntimeHooks& hooks) noexcept;
/** Publish the worker's application presence decision before the next dispatch.
 * @param state Stationary ingress. @param channel Runtime lane. @param gate New decision. */
void canRuntimeSetPresence(CanRuntimeDetail::IngressState& state, unsigned channel, CanPresenceGate gate) noexcept;
/** Reserve delivery and one terminal in a single transaction.
 * @param state Stationary ingress. @param command Original source, binding, payload and cutoff.
 * @param nowUs Supplied submission time in microseconds. @param id Exact identity; unchanged on rejection.
 * @return Immediate reservation outcome. No motor work occurs in this caller. */
CanAdmission canRuntimeSubmit(CanRuntimeDetail::IngressState& state, const CanCommand& command,
                              uint64_t nowUs, CanIdentity& id) noexcept;
/** Inspect the ingress reservations and unresolved effects that a node-table edit must preserve.
 * @param state Stationary ingress. @param channel Zero-based runtime table slot. Extra monitor
 * slots can have addressed console work and share the controller recovery boundary.
 * @param editing Optional exact identity of the ordinary console edit currently dispatching.
 * @return True when no applicable work, unread terminal or motion inhibit is held at the instant
 * of the check. The caller serializes the edit with further admissions and checks other owners.
 */
bool canRuntimeNodeIdle(CanRuntimeDetail::IngressState& state, unsigned channel,
                        const CanIdentity& editing = CanIdentity()) noexcept;
/** Inspect unsettled commands before a worker-side repair decision. Completed results stay retained.
 * @param state Stationary ingress. @param channel Runtime lane. @param except Exact command making this check.
 * @return True when a pending axis, group or controller request can still affect the lane. */
bool canRuntimeLaneInFlight(CanRuntimeDetail::IngressState& state, unsigned channel,
                            const CanIdentity& except = CanIdentity()) noexcept;
/** @param state Stationary ingress. @param channel Runtime lane.
 * @return Coherent snapshot of one lane, or an empty row outside capacity. */
CanAxisStatus canRuntimeAxisStatus(CanRuntimeDetail::IngressState& state, unsigned channel) noexcept;
/** @param state Stationary ingress. @return True while any axis or group stop awaits retirement. */
bool canRuntimeStopPending(CanRuntimeDetail::IngressState& state) noexcept;
/** Atomically check idleness and reserve a short node-table edit against new admissions.
 * The owner checks all other application and native state outside the ingress lock.
 * @param state Stationary ingress. @param channel Zero-based node table slot.
 * @param editing Optional exact dispatching console edit.
 * @param policyOnly Allow idle policy changes with an existing inhibit. The caller preserves that inhibit and binding.
 * @return True when reserved. */
bool canRuntimeBeginNodeEdit(CanRuntimeDetail::IngressState& state, unsigned channel,
                             const CanIdentity& editing = CanIdentity(), bool policyOnly = false) noexcept;
/** Release a successful begin after the edit or a later refusal. @param state Same ingress.
 * @param channel Exact slot passed to the successful begin. */
void canRuntimeEndNodeEdit(CanRuntimeDetail::IngressState& state, unsigned channel) noexcept;
/** Inspect a retained terminal. @param state Ingress. @param id Exact admitted identity.
 * @param result Copied terminal; unchanged on failure. @return True while this exact terminal is retained. */
bool canRuntimeInspect(CanRuntimeDetail::IngressState& state, const CanIdentity& id, CanTerminal& result) noexcept;
/** Release exactly one retained terminal. @param state Ingress. @param id Exact admitted identity.
 * @param result Copied terminal; unchanged on failure. @return True when the terminal was transferred. */
bool canRuntimeTake(CanRuntimeDetail::IngressState& state, const CanIdentity& id, CanTerminal& result) noexcept;
/** Request local withdrawal. Dispatched finite velocity, stop and recovery retain their own
 * settlement. Dispatched console operations use the console's native cancellation command.
 * @param state Ingress. @param id Exact admitted identity. @return True on the first pending withdrawal. */
bool canRuntimeCancel(CanRuntimeDetail::IngressState& state, const CanIdentity& id) noexcept;
/** Withdraw an exact command while queued or deferred before its first native dispatch.
 * The worker publishes the reserved CANCELLED terminal through normal service. Repeating
 * the call while the command remains queued or deferred confirms the same withdrawal.
 * @param state Ingress. @param id Exact admitted identity.
 * @return True when the worker cannot have started this command's native operation and
 * cannot start it later. False leaves active dispatch, native work and retained results alone. */
bool canRuntimeWithdrawBeforeDispatch(CanRuntimeDetail::IngressState& state, const CanIdentity& id) noexcept;
/** Recheck the selected dispatch immediately before its first native effect. A deferred backend
 * calls this again when the worker selects it after supervision. Once a native request exists, settle it
 * normally so that later cancellation cannot discard an in-flight command's uncertainty.
 * @param state Worker ingress. @param command Unmodified command supplied by start/poll.
 * @param nowUs Current worker time, microseconds. @param refusal Unchanged on success; on
 * failure the exact local terminal to return, including identity and frozen binding.
 * @return True when the current reservation still permits first dispatch. The executor checks
 * live controller, binding and drive prerequisites as usual. */
bool canRuntimeMayDispatch(CanRuntimeDetail::IngressState& state, const CanCommand& command,
                           uint64_t nowUs, CanTerminal& refusal) noexcept;
/** Declare that dispatch is waiting on a local prerequisite and has admitted no native work.
 * Call only from the selected start/resumption and then return pending. The worker resumes it
 * through poll in a later post-supervisor dispatch slot with the original cutoff and priority.
 * @param state Worker ingress. @param id Exact dispatch being deferred.
 * @return True when deferred. A native operation already in flight cannot be deferred. */
bool canRuntimeDeferDispatch(CanRuntimeDetail::IngressState& state, const CanIdentity& id) noexcept;
/** One owner service, at most two pending polls, one supervisor call, one optional application step, then at most one first-effect dispatch or resumption (stop first).
 * Only the worker calls this function. Foreground operations use the short configured lock.
 * @param state Ingress. @param executor Backend, stable while work is pending.
 * @param nowUs Supplied monotonic processing time, microseconds. @return False on time reversal. */
bool canRuntimeService(CanRuntimeDetail::IngressState& state, const CanExecutor& executor, uint64_t nowUs) noexcept;
/** @param state Ingress. @return Atomic copy of the queue, timing, resource and loss counters. */
CanRuntimeStats canRuntimeStats(CanRuntimeDetail::IngressState& state) noexcept;
/** @param state Ingress. @return Atomic copy of the last worker-published status, including inhibits. */
CanRuntimeStatus canRuntimeStatus(CanRuntimeDetail::IngressState& state) noexcept;
/** Copy a whole status snapshot atomically into caller-owned storage.
 * @param state Stationary ingress. @param out Destination, distinct from its published status. */
void canRuntimeStatus(CanRuntimeDetail::IngressState& state, CanRuntimeStatus& out) noexcept;
/** Inspect one current binding for application brake release without copying every axis.
 * @param state Stationary ingress. @param binding Requested configured binding. @param node Current boot.
 * @return True only for a ready controller and a current lane with no motion inhibit or fault. */
bool canRuntimeBrakeReady(CanRuntimeDetail::IngressState& state, const MotorControlCAN::Binding& binding,
                          uint32_t node) noexcept;
/** Consume the oldest notification. @param state Ingress. @param event Unchanged when empty.
 * @return True when a notification was available. No result slot is touched. */
bool canRuntimeTakeEvent(CanRuntimeDetail::IngressState& state, CanEvent& event) noexcept;
/** Publish a diagnostic notification, overwriting and counting the oldest on overflow. Only the worker publishes TERMINAL.
 * @param state Ingress. @param event Owned value copied during the call. */
void canRuntimeNotify(CanRuntimeDetail::IngressState& state, const CanEvent& event) noexcept;
/** Publish the adapter's own measured queue facts together. @param state Ingress.
 * @param tx TX queue facts. @param rx RX queue facts. @param trace Trace queue facts. */
void canRuntimeQueueHealth(CanRuntimeDetail::IngressState& state, const CanQueueStats& tx,
                           const CanQueueStats& rx, const CanQueueStats& trace) noexcept;
/** Record an actual pass duration and stack watermark. @param state Ingress.
 * @param startedUs Supplied start time. @param endedUs End time; a backward interval is ignored.
 * @param stackFreeBytes Measured free task stack in bytes. @param slowThresholdUs Slow-pass threshold; zero disables. */
void canRuntimeServiceHealth(CanRuntimeDetail::IngressState& state, uint64_t startedUs, uint64_t endedUs,
                             uint32_t stackFreeBytes, uint32_t slowThresholdUs) noexcept;
/** @param state Ingress. @param succeeded Whether the explicit installation attempt succeeded. */
void canRuntimeNoteInit(CanRuntimeDetail::IngressState& state, bool succeeded) noexcept;
/** @param state Ingress. @param refusedAdmission True for an undelivered rejection of never-admitted
 * work, false for a diagnostic notification discarded outside the event queue. */
void canRuntimeNoteOutputLoss(CanRuntimeDetail::IngressState& state, bool refusedAdmission) noexcept;
} // namespace MotorControlCANExample
