/** @file StartupChecks.h
 * @brief Bounded application startup verification and reboot acknowledgment.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "AxisSettingsStore.h"
#include "CanRuntime.h"
#include "ProbeDevice.h"

namespace MotorControlCANExample {
/** Per-axis check disposition; passive hearing and native read failures are separate facts. */
enum class StartupOutcome : uint8_t {
    PENDING,           ///< Scheduled or checking; no positive current verdict.
    PASSED,            ///< Required startup reads and configured comparisons succeeded.
    UNAVAILABLE,       ///< The explicit presence probe timed out; absence is not established.
    IDENTITY_MISMATCH, ///< Current product identity differs from the table's reference.
    CONFIG_MISMATCH,   ///< One or more EXACT or RANGE field comparisons failed (blockingCount nonzero).
    UNRESOLVED,        ///< Readback, route eligibility, correlation or other prerequisites failed.
    ACK_REQUIRED,      ///< Recheck passed but explicit operator acknowledgement is still required.
    SKIPPED            ///< Empty, disabled or monitor-only declaration has no active startup check.
};
/** One acquired raw configuration field that differs from the table's expectation. */
struct StartupMismatch {
    uint16_t index = 0;   ///< Native object index.
    uint8_t subindex = 0; ///< Native object subindex.
    ExpectPolicy policy = ExpectPolicy::REPORT; ///< REPORT never blocks; EXACT and RANGE block motion.
    uint32_t expected = 0; ///< Table's raw value for REPORT and EXACT, or the inclusive range minimum for RANGE.
    uint32_t maximum = 0; ///< Inclusive range maximum for RANGE; equal to expected otherwise.
    uint32_t observed = 0; ///< Acquired raw value from the same typed read group.
};
/** Last complete check for one table lane, including unavailable or unresolved evidence. */
struct StartupAxisReport {
    StartupOutcome outcome = StartupOutcome::PENDING; ///< Current application readback disposition.
    bool heard = false; ///< Boot-up or heartbeat during the passive observation or scan.
    bool answered = false; ///< Explicit PROBE succeeded.
    bool unresolved = false; ///< Channel quarantine observed, independent of outcome.
    /** No reuse marker could reopen the quarantined route within this check, so it ended UNRESOLVED at once instead
     * of waiting out its budget: the binding's policy is NONE, its reuse is refused, or each listed marker object is
     * a retained or the last completed pair on an otherwise idle route. An observed boot-up retires the pairs
     * retained before it unless a request frame of the route was still in local TX (backlog S73), so this remains
     * for pairs exhausted without a boot-up. Only an explicit decision reopens it, CanBusOwner::reacceptReuse
     * (`reuse accept`): after a refusal, after a change from NONE, or after `reuse nomarker` (the accepted no-marker
     * reopening) when every listed object is retained. */
    bool markerUnavailable = false;
    bool rebooted = false; ///< Revalidation needs an operator acknowledgement.
    bool released = false; ///< Positive current-boot released observation, withdrawn on command or lifecycle change.
    uint64_t releaseUs = 0; ///< Earliest STATUS/MONITORS observation, meaningful while released.
    bool heartbeatKnown = false; ///< True when the producer heartbeat value was read successfully.
    uint16_t heartbeat = 0; ///< Raw 1017 readback, also reported on mismatch.
    MotorControlCAN::ReadOutcome readOutcome = MotorControlCAN::ReadOutcome::NONE; ///< Latest typed read's terminal outcome.
    ReadRefusal refusal; ///< Owner refusal for that read, if any. Step zero when absent.
    MotorControlCAN::LICHUAN_C::IdentityCheck identity; ///< Checked prompt 57 product and firmware comparison.
    static constexpr unsigned MAX_MISMATCHES = 52; ///< Mode, two ramps, eight DI words, heartbeat and eight five-word maps.
    StartupMismatch mismatches[MAX_MISMATCHES]; ///< Owned mismatch records, valid through mismatchCount only.
    uint8_t mismatchCount = 0; ///< Number of retained differing fields, reported and blocking, bounded by MAX_MISMATCHES.
    uint8_t blockingCount = 0; ///< Differing EXACT or RANGE fields; nonzero gives CONFIG_MISMATCH.
};
/** @param outcome Retained disposition. @return Stable report name. */
const char* startupOutcomeName(StartupOutcome outcome) noexcept;
/** How the host evidence-age cap of one startup lane (SdoClient::setServiceAge) was chosen. */
enum class StartupAgeSource : uint8_t {
    NONE,      ///< This startup does not set the lane's cap: not begun for the lane, or ended.
    QUIET,     ///< Automatic, no known nonzero producer heartbeat in the lane's current check: the quiet cap.
    HEARTBEAT, ///< Automatic, the larger of the quiet cap and 1.5 times the 1017:00 producer time the check read.
    SET        ///< The operator's explicit cap (StartupChecks::setAge).
};
/** @param source Cap source. @return Stable report name: "none", "auto-quiet", "auto-heartbeat" or "set". */
const char* startupAgeSourceName(StartupAgeSource source) noexcept;
/** Why StartupChecks::allReleased() holds or fails (backlog S31, 2026-12-15). The flash writes and `startup end`
 * name it. Checked in this order; a lane that fails for any other reason is named before a lane whose evidence is
 * only too old (STALE). */
enum class StartupRelease : uint8_t {
    RELEASED,    ///< Every controlled lane has current, positive released evidence no older than the per-axis budget.
    NOT_STARTED, ///< No begin() has succeeded: no lane was ever checked.
    BUSY,        ///< The recipe runs (StartupChecks::busy()).
    CONTROLLER,  ///< The latest runtime status reported no ready controller, or the owner is inhibited.
    UNCHECKED,   ///< A controlled declaration outside the startup lanes (AxisSettingsTable::extra) has no release check.
    UNRESOLVED,  ///< The lane's check ended with its SDO channel quarantined, or the unchanged route is quarantined now.
    ROUTE,       ///< The lane's route is not the one its check read: controller epoch, target, binding or node
                 ///< generation changed, as after a drive boot-up (which also quarantines the channel).
    UNRELEASED,  ///< No positive released observation: the lane's check did not reach its state read, the drive
                 ///< reported itself not released, or a command, fault, boot-up or controller change withdrew it.
    STALE        ///< Positive released evidence, but read longer ago than the per-axis budget.
};
/** @param state Release verdict. @return Stable console reason: "released", "startup_not_started", "startup_busy",
 * "controller_not_ready", "release_unchecked", "release_unresolved", "release_route_changed", "release_unproven"
 * or "release_stale". */
const char* startupReleaseName(StartupRelease state) noexcept;
/** One release-evidence verdict (StartupChecks::releaseCheck). */
struct StartupReleaseCheck {
    StartupRelease state = StartupRelease::NOT_STARTED; ///< The first failing condition, or RELEASED.
    /** Runtime slot of the named lane for UNCHECKED, UNRESOLVED, ROUTE, UNRELEASED and STALE: below
     * AXIS_SETTINGS_CAPACITY for a startup lane, at or above it for UNCHECKED. Zero otherwise. */
    uint8_t lane = 0;
    uint64_t ageUs = 0;    ///< STALE: owner time minus the lane's earliest release observation, microseconds; else zero.
    uint64_t budgetUs = 0; ///< The per-axis budget (begin()'s axisBudgetUs) the age is compared with; zero before begin().
};
/** What a startup lane waits for (StartupChecks::wait, `startup show AXIS wait`; backlog S63 and S31, 2026-12-15).
 * Only the lane's own check stages (STEP, MARKER, PROBE, READ) run under the per-axis budget; the others can last
 * as long as their condition holds. */
enum class StartupWait : uint8_t {
    NONE,         ///< Not waiting in the recipe: not checked by this startup, its check finished, or the recipe is idle.
    PASSIVE,      ///< The passive listening window after begin(); nothing is sent before it ends.
    ADVANCE,      ///< The passive window has ended but advance() has not run since: the recipe is not being driven,
                  ///< or the owner time it receives is still behind the time begin() received.
    READ_CONTEXT, ///< The next check, or the end of the pass, waits for the application's shared read context to be
                  ///< empty: another owner's read runs, or its retained result has not been released.
    DISCOVERY,    ///< The same wait for a discovery scan that is active or holds a completed, unreleased result.
    QUEUED,       ///< Scheduled but not started. Check the active lane and commissioning owner.
    STEP,         ///< The lane's check waits before its next request: an axis session settles, a known Stopped state
                  ///< keeps the node from SDO service, or a quarantined route awaits its timeout resync, another
                  ///< owner's marker, or local work that refuses this check's marker for now. A route that no marker
                  ///< can reopen ends the check instead (StartupAxisReport::markerUnavailable).
    MARKER,       ///< The lane's check waits for its single explicit reuse marker's reply.
    PROBE,        ///< The lane's probe or identity discovery read runs.
    READ          ///< The lane's typed state or configuration read runs.
};
/** @param wait Lane wait. @return Stable report name: "none", "passive", "advance", "read_context", "discovery",
 * "queued", "step", "marker", "probe" or "read". */
const char* startupWaitName(StartupWait wait) noexcept;
/** Cached worker evidence for the last successful begin(). No clocks or I/O. */
struct StartupActivity {
    bool advanced = false; ///< At least one advance() accepted since begin().
    uint64_t lastAdvanceUs = 0; ///< Owner time of that call if advanced, including zero.
    uint32_t commissioningNode = 0; ///< Node reserved at that call, zero for none.
    int8_t activeLane = -1; ///< Zero-based lane under its own budget, or -1 between checks.
    uint64_t cutoffUs = 0; ///< Exclusive deadline in owner microseconds for activeLane only.
    RequestId marker; ///< Exact owner request while the active lane awaits its explicit marker.
};
/** Largest explicit evidence-age cap, 100 s in microseconds. It covers the automatic rule's largest value,
 * 1.5 times the largest 1017:00 producer time (65,535 ms), 98.3 s. A larger cap would keep a boot-up or
 * heartbeat observation current for minutes. */
constexpr uint64_t STARTUP_AGE_LIMIT_US = 100000000;

/** Single owner-task startup recipe. No receiver, controller, retry, downloads or automatic enable.
 * The caller drives the stop line to STOP before begin(), establishes the exclusive initial route
 * premise, and continues normal ProbeApp/ProbeConsole service between advance() calls. The caller
 * prevents foreign reads from taking the shared read slot while busy and gates every motion path. */
class StartupChecks {
  public:
    /** All borrowed objects must outlive this worker-local application.
     * @param app Shared application read workspace.
     * @param device Attached discovery and configured target owner.
     * @param owner Sole CAN interface owner.
     * @param services Owner's existing CANopen service storage. */
    StartupChecks(ProbeApp& app, ProbeDevice& device, CanBusOwner& owner,
                  MotorControlCAN::CANOPEN::SdoClient& services) noexcept;
    /** Copy an explicit table and start bounded passive listening, then a per-axis read budget.
     * Empty slots receive the board's explicitly selected predefined CANopen identifiers; existing
     * routes must match the table. No network request is generated here.
     *
     * Each controlled lane's host evidence-age cap (SdoClient::setServiceAge) is then this startup's,
     * until end(). The value a lane had before the first begin() that set it is kept for end().
     * A lane starts each check at quietAgeUs, or at its explicit setAge() value. When the check
     * reads a nonzero producer heartbeat time h (1017:00, milliseconds), the lane's automatic cap
     * becomes the larger of quietAgeUs and 1.5 h, as a heartbeat consumer time is sized. CiA 301
     * only requires a consumer time longer than the producer time; the factor 1.5 is a common
     * choice, not a number the standard sets. A lane whose heartbeat is disabled (0) or unknown keeps
     * quietAgeUs, so that an older NMT observation does not stay current forever (a boot-up leaves
     * the exact state unknown, see CANOPEN::serviceEligibility). The cap follows the 1017:00 value
     * the lane's latest check read; a later change of that object takes effect at the next check
     * or through setAge().
     * @param table Validated application table, copied on admission.
     * @param nowUs Nondecreasing supplied owner time in microseconds.
     * @param passiveUs Board-selected nonzero passive listening window, microseconds.
     * @param axisBudgetUs Nonzero maximum check budget per axis, also the cap on positive release evidence age.
     * @param stopOthers True requests an explicit stop of other axes on a later reboot or loss; false leaves their policy unchanged.
     * @param quietAgeUs Nonzero host evidence-age cap, microseconds, for a lane with no known nonzero
     * producer heartbeat, at most STARTUP_AGE_LIMIT_US.
     * @return True when the passive verification started. False for an unread lane event or
     * stop-others mask (as for end()), invalid/busy storage, a cap the
     * service store refused (no lane's cap changed then) or route setup failure. */
    bool begin(const AxisSettingsTable& table, uint64_t nowUs, uint64_t passiveUs,
               uint64_t axisBudgetUs, bool stopOthers, uint64_t quietAgeUs) noexcept;
    /** End this startup's control of the evidence-age caps: give each lane the cap it had before the
     * first begin() that set it. Sends nothing and changes no report, table, outcome, acknowledgement or release evidence, so
     * report() stays readable. The caller stops calling advance() and applying the motion gate; a
     * later begin() runs the whole recipe again. A lane outage still open ends without a mask.
     * @param nowUs Supplied time, not before the service store's last time.
     * @return False, unchanged, while busy(), while a reboot's stop-others request (takeStopOthersMask) or
     * lane event (takeRebootMask, takeLossMask, takeReturnMask) is not yet taken, or when the service store
     * refused the time. */
    bool end(uint64_t nowUs) noexcept;
    /** Choose a lane's evidence-age cap explicitly, or return it to the automatic rule (begin()).
     * RAM only: a later begin() keeps it and an MCU reset loses it. It applies at once while this
     * startup sets the lane's cap (after a begin() that controlled the lane and before end()), and
     * otherwise from the next begin() that controls the lane. Sends nothing.
     * @param channel Zero-based lane below AXIS_SETTINGS_CAPACITY.
     * @param ageUs Zero for the automatic rule, else 1..STARTUP_AGE_LIMIT_US microseconds.
     * @param nowUs Supplied time, not before the service store's last time.
     * @return False, unchanged, for an invalid lane or age, or when the service store refused the cap. */
    bool setAge(unsigned channel, uint64_t ageUs, uint64_t nowUs) noexcept;
    /** @param channel Zero-based lane. @return The explicit cap in microseconds, zero for the automatic rule. */
    uint64_t ageSetting(unsigned channel) const noexcept {
        return channel < AXIS_SETTINGS_CAPACITY ? ageSetUs_[channel] : 0;
    }
    /** @param channel Zero-based lane. @return How this startup chose the lane's current cap, NONE when it does not set it. */
    StartupAgeSource ageSource(unsigned channel) const noexcept;
    /** @param channel Zero-based lane. @return The lane's current host evidence-age cap in the service store,
     * in microseconds (UINT64_MAX selects lifecycle-only validity), or zero without a node route. */
    uint64_t serviceAge(unsigned channel) const noexcept;
    /** Advance once after the ordinary owner and device pass; no nested receive or service call.
     * @param nowUs Same monotonic processing microseconds as the completed owner turn.
     * @param status Latest runtime observations, copied for change detection during this call.
     * @param commissioningNode Node still reserved by commissioning, or zero. Observe changes
     * immediately, but leave that node's recheck queued until its workflow has settled. */
    void advance(uint64_t nowUs, const CanRuntimeStatus& status, uint32_t commissioningNode = 0) noexcept;
    /** @return True while the startup sequence reserves its shared read workspace. */
    bool busy() const noexcept { return phase_ != Phase::IDLE; }
    /** @param channel Runtime node slot. @return True while this startup pass owns a pending
     * or executing check on that slot, including time spent listening or awaiting a reply. */
    bool holdsNode(unsigned channel) const noexcept;
    /** Withdraw the previous binding's startup and release evidence after an idle table edit.
     * A new controlled entry requires a new explicit startup check. No traffic is scheduled here.
     * @param channel Edited slot. @param after Valid committed declaration, empty for removal. */
    void nodeEdited(unsigned channel, const RuntimeNodeEntry& after) noexcept;
    /** @return True after a valid startup table was selected at least once. */
    bool started() const noexcept { return started_; }
    /** @return True once every required axis has passed and any optional missing axis is excluded. */
    bool ready() const noexcept;
    /** @param channel Zero-based fixed lane index.
     * @return True only when the initial required gate and current per-axis pass permit motion admission. */
    bool allowsMotion(unsigned channel) const noexcept;
    /** Accept only an explicitly passed reboot check for this current lane. No motor I/O.
     * @param channel Zero-based fixed lane index.
     * @return True once a passed current recheck has been acknowledged. */
    bool acknowledge(unsigned channel) noexcept;
    /** @param channel Zero-based lane index, caller must provide a value less than AXIS_SETTINGS_CAPACITY.
     * @return Borrowed lane report, valid until next mutation. */
    const StartupAxisReport& report(unsigned channel) const noexcept { return reports_[channel]; }
    /** @return Borrowed frozen table, valid until a later successful begin. */
    const AxisSettingsTable& table() const noexcept { return table_; }
    /** @return True only with positive, current and recent released evidence for every configured axis:
     * releaseCheck() reports RELEASED. */
    bool allReleased() const noexcept;
    /** Name why allReleased() holds or fails, at the owner's last time. Pure: no I/O and no state change.
     * @return The verdict, its lane and, for STALE, the evidence age and the per-axis budget. */
    StartupReleaseCheck releaseCheck() const noexcept;
    /** What a lane waits for. Pure. Each advance() records when a lane's wait began; a wait that began after the
     * last advance() reports that advance() time, at most one service turn early.
     * @param channel Zero-based lane; others report NONE.
     * @param nowUs The caller's current time, in advance()'s time domain; decides ADVANCE.
     * @param[out] sinceUs When the lane entered the wait (for ADVANCE, the end of the passive window); zero for NONE.
     * @return The lane's current wait. */
    StartupWait wait(unsigned channel, uint64_t nowUs, uint64_t& sinceUs) const noexcept;
    /** @return Current recipe activity. Reading it never advances a lane or takes a result. */
    StartupActivity activity() const noexcept;
    /** @return The passive listening window of the last successful begin(), microseconds; zero before it. Only a
     * boot-up or heartbeat in this window, or one the lane's own probe or check observes, sets
     * StartupAxisReport::heard, so a producer heartbeat period longer than the window can leave it false. */
    uint64_t passiveUs() const noexcept { return started_ ? passiveUntil_ - startedUs_ : 0; }
    /** Withdraw positive release evidence before admitting a command that may change it.
     * @param channel Zero-based lane index; values outside the table are ignored. */
    void invalidateRelease(unsigned channel) noexcept;
    /** @return One-shot mask of other lanes requested to stop; the caller owns stop execution and evidence. */
    uint8_t takeStopOthersMask() noexcept;
    /** The three one-shot masks below report a checked lane's presence outages (backlog S74). An outage begins
     * with an owner no-response that nothing heard has followed: a presence miss outside the lane's own check, or
     * the lane's own check ending unavailable or unresolved while it is silent. Each outage ends exactly once,
     * when the lane is heard again: takeRebootMask() when a boot-up was observed during it, otherwise
     * takeReturnMask(). Further misses inside the same outage add nothing and do not suppress that end, as
     * heartbeat consumers report an outage (CiA 301; CANopenNode's CO_HBconsumer signals one timeout, then one
     * start or remote reset) and as an ISA-18.2 / IEC 62682 alarm has one activation and one return to normal
     * per episode. A boot-up of a passed or acknowledged lane is
     * also reported. A configuration change alone queues a recheck without consuming the next
     * loss or boot notification. The first loss or boot requests a peer stop under the stop-others
     * policy. Further observations coalesce until a check passes. The lane needs acknowledgement
     * (StartupAxisReport::rebooted). begin() keeps open outages of the lanes it checks; end() and a node edit
     * close them without a mask.
     * @return One-shot mask of lanes with a newly observed boot-up (a boot-up frame or the owner's boot-up
     * count) of a passed or acknowledged lane or during an outage; this alone establishes a drive reboot. */
    uint8_t takeRebootMask() noexcept;
    /** @return One-shot mask of lanes whose outage began with a presence miss (an owner no-response) outside
     * their own check; no reboot is established. A check that itself ends unavailable or unresolved on a silent
     * lane begins the outage without this mask: its own read's no-response is in the owner's health, from which
     * an application logs it (ProbeConsole logs presence_lost). */
    uint8_t takeLossMask() noexcept;
    /** @return One-shot mask of lanes whose outage ended with an answer (an SDO response or a heartbeat) and no
     * boot-up observed during it. A boot-up can go unseen while a lane is silent, so the recheck still requires
     * the acknowledgement, but no reboot is established. */
    uint8_t takeReturnMask() noexcept;
    /** Install an external review hook for exact single-use PDO map upload grants. The hook must
     * record the actual reviewed fixture and finite intent and authorize only the supplied transfer.
     * Null or refusal leaves the requested PDO readback unresolved. */
    using PdoReadReview = bool (*)(void*, const MotorControlCAN::CANOPEN::SdoTransfer&,
                                  MotorControlCAN::Generation, uint8_t, uint64_t);
    /** @param review Callback authorizing exactly the selected current-epoch upload; null removes it.
     * @param context Borrowed stationary callback state, which must outlive the registered hook. */
    void setPdoReadReview(PdoReadReview review, void* context) noexcept { review_ = review; reviewContext_ = context; }
  private:
    enum class Phase : uint8_t { IDLE, PASSIVE, START_AXIS, WAIT_STEP, DRAIN, DISCOVERY, READBACK };
    ProbeApp& app_;
    ProbeDevice& device_;
    CanBusOwner& owner_;
    MotorControlCAN::CANOPEN::SdoClient& services_;
    AxisSettingsTable table_;
    StartupAxisReport reports_[AXIS_SETTINGS_CAPACITY];
    struct PreviousChecks {
        CanAxisStatus axes[AXIS_SETTINGS_CAPACITY];
        bool controllerReady = false;
    } previous_;
    uint32_t previousBootUps_[AXIS_SETTINGS_CAPACITY] = {};
    Phase phase_ = Phase::IDLE;
    bool advanced_ = false;
    uint32_t commissioningNode_ = 0;
    bool started_ = false, initial_ = true, initialReady_ = false, stopOthers_ = true;
    uint8_t channel_ = 0, step_ = 0, pending_ = 0, lost_ = 0, stopMask_ = 0, rebootMask_ = 0, lossMask_ = 0;
    uint8_t returnMask_ = 0;
    uint8_t outage_ = 0; // Lanes in a presence outage whose end is not yet reported (takeRebootMask, takeReturnMask).
    uint8_t lossReported_ = 0; // Loss or boot already handled since the lane's last pass.
    uint8_t bootRepair_ = 0; // An observed boot permits one explicit marker under the existing reuse policy.
    uint8_t checkedLanes_ = 0; // Controlled lanes included in this boot's explicit startup recipe.
    RequestId marker_;
    uint32_t markerSerial_ = 0;
    uint32_t controllerEpoch_ = 0;
    uint64_t lastUs_ = 0, startedUs_ = 0, passiveUntil_ = 0, budgetUs_ = 0, cutoffUs_ = 0;
    PdoReadReview review_ = nullptr;
    void* reviewContext_ = nullptr;
    // Evidence-age caps: the operator's explicit values (zero is automatic), the caps to give back at end(), the
    // lanes whose cap this startup sets, and how each current cap was chosen.
    uint64_t quietUs_ = 0;
    uint64_t ageSetUs_[AXIS_SETTINGS_CAPACITY] = {};
    uint64_t restoreAgeUs_[AXIS_SETTINGS_CAPACITY] = {};
    StartupAgeSource ageSource_[AXIS_SETTINGS_CAPACITY] = {};
    uint8_t ageLanes_ = 0;
    // Each lane's wait as the last begin() or advance() saw it, and since when (wait()).
    StartupWait waits_[AXIS_SETTINGS_CAPACITY] = {};
    uint64_t waitSinceUs_[AXIS_SETTINGS_CAPACITY] = {};
    bool checkingLane() const noexcept;
    StartupWait laneWait(unsigned channel) const noexcept;
    void noteWaits(uint64_t nowUs) noexcept;
    void run(uint64_t nowUs, const CanRuntimeStatus& status, uint32_t commissioningNode) noexcept;
    uint64_t laneAge(unsigned channel, StartupAgeSource& source) const noexcept;
    bool applyAge(unsigned channel, uint64_t nowUs) noexcept;
    bool ensureRoutes(const AxisSettingsTable&, uint64_t nowUs) noexcept;
    bool sameRoute(unsigned channel) const noexcept; // The checked controller epoch, target, binding and generation.
    bool currentRoute(unsigned channel) const noexcept;
    void observe(uint64_t nowUs, const CanRuntimeStatus&) noexcept;
    // What a withdrawn check reports: nothing (a controller or route change), or one of the one-shot masks.
    enum class LaneEvent : uint8_t { NONE, BOOT, LOSS, RETURN };
    void reboot(unsigned channel, bool returned, LaneEvent event) noexcept;
    bool silent(unsigned channel) const noexcept; // The lane's latest owner evidence is a no-response.
    void finish(StartupOutcome) noexcept;
    void startStep(uint64_t nowUs) noexcept;
    void startDrain(const MotorControlCAN::LICHUAN_C::ReadTarget&, uint64_t nowUs, bool send) noexcept;
    void finishDrain(uint64_t nowUs) noexcept;
    void finishDiscovery(uint64_t nowUs) noexcept;
    void finishReadback(uint64_t nowUs) noexcept;
    bool grantNext(uint64_t nowUs) noexcept;
    void compare(ExpectPolicy policy, uint16_t index, uint8_t subindex, uint32_t expected, uint32_t observed,
                 uint32_t minimum = 0, uint32_t maximum = UINT32_MAX) noexcept;
};
} // namespace MotorControlCANExample
