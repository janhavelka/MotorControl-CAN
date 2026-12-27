/** @file LichuanAxisSession.h
 * @brief One axis's application state: reservation, latest controlword, stop, enable, move and clear work.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "CanBusOwner.h"
#include <MotorControlCAN/profiles/lichuan_c/Actions.h>
#include <MotorControlCAN/profiles/lichuan_c/Homing.h>
#include <MotorControlCAN/profiles/lichuan_c/Position.h>
#include <MotorControlCAN/profiles/lichuan_c/Velocity.h>

namespace MotorControlCANExample {
/** Project a read terminal into an axis action result.
 * @param outcome Native read result. @return Matching common action outcome. */
MotorControlCAN::ActionOutcome readActionOutcome(MotorControlCAN::ReadOutcome outcome) noexcept;
/** Compare complete download identity, route, policy and bytes without I/O.
 * @param a First copied work. @param b Second copied work.
 * @return False for uploads, invalid payload bounds or any differing field.
 */
bool sameDownload(const MotorControlCAN::CANOPEN::SdoTransfer& a,
                  const MotorControlCAN::CANOPEN::SdoTransfer& b) noexcept;
/** Where a requested stop stands. Never a claim about the drive. */
enum class StopPath : uint8_t {
    NONE,        ///< No stop requested, or the request was refused with nothing changed.
    CONFIRMED,   ///< Sequenced stop in progress: stopAction(kind) holds its evidence.
    BEST_EFFORT, ///< The owner holds the 000B frame; only its terminal can settle it.
    HELD,        ///< This 000B has not been admitted; it waits for the owner or one recovery.
    FINISHED,    ///< Terminal; contexts keep every outcome. Only a new request can stop again.
    ACQUIRING    ///< Reading missing stop fields once through the reserved owner slot.
};
/** Disposition of the release considered after an acknowledged enable word seven. */
enum class WordSevenGuardState : uint8_t {
    NONE,     ///< No eligible failed prefix. A possibly submitted 000F always stays here.
    READING,  ///< Obtaining the missing ERRORS and one 2500 under the same reservation.
    REFUSED,  ///< No release was admitted. The retained status gives the reason.
    RELEASE,  ///< Separate ordinary release in progress.
    FINISHED  ///< Separate release terminal is available.
};
/** The original enable terminal and the release terminal have independent identities. */
struct WordSevenGuard {
    WordSevenGuardState state = WordSevenGuardState::NONE; ///< Current disposition.
    uint32_t enableOperation = 0;  ///< Source enable or finite velocity operation.
    uint32_t releaseOperation = 0; ///< Nonzero only for the release in clearAction().
    bool reportedSwitchedOn = false; ///< The refusing cycle read low bits 011 and 2100 released clear.
    ///< With REFUSED, no release was sent and this remains the last qualified report.
    MotorControlCAN::Status status; ///< Admission refusal or separate release terminal status.
};
/** Caller limits for one stop request, fixed for its whole life. */
struct StopPolicy {
    MotorControlCAN::LICHUAN_C::ActionOptions options; ///< Nonzero service and observation budgets.
    /** Exclusive cutoff of the sequenced stop, and of a held stop that came from it; future
     * and immutable. */
    uint64_t deadlineUs = 0;
    /** Exclusive cutoff for an explicitly selected QUICK_STOP when only an unconfirmed 000B
     * is possible. Zero disables that branch. A nonzero value must be at or after deadlineUs. */
    uint64_t bestEffortDeadlineUs = 0;
    /** The attendant's opt-in to the one experiment QUICK_STOP of a drive a velocity run's own HALT
     * left halted (validateHaltedVelocityQuickStop, backlog S18), or, with no controlword history in
     * this boot, to the best-effort 000B on exactly that halted report. False keeps every idle refusal. */
    bool attendedExperiment = false;
};
/** The application session of one axis over the sole owner. It keeps the history
 * prepareStop cannot see. Every command this axis sends goes through admitPrepared, so
 * the latest 6040 terminal here is the actual latest, and a copied terminal is never
 * authority. Writes outside the session need the reservation it holds. No clock, I/O,
 * retry or replay. One cooperative caller serializes all calls.
 *
 * Time: every member that takes a time refuses one before the later of this session's last time and
 * owner.lastTimeUs(), with nothing changed, because the owner would refuse it part way through.
 * requestStop alone still ends an active enable or move, at that later time.
 *
 * A stop waits for in-flight work to settle. HALT keeps its reviewed mode-specific controlword.
 * An expressly selected QUICK_STOP can wait for one controller recovery when its 000B
 * provably never left. A possibly sent frame is never repeated.
 *
 * Enable: EnableGate::MEASURED is the regular mode 1 enable (prompt 57), judged on the fresh report
 * alone; EnableGate::ATTENDED_EXPERIMENT stays the attended trial for unmeasured states. It takes one
 * member, one request, one service branch and one advance. Its words pass through the same path as
 * every other command, so an acknowledged 000F becomes the latest controlword that a stop may follow.
 * A stop request ends an active enable first, even if the stop itself is refused: no further word
 * follows it. A measured enable needs only a report taken after this session's latest write; no write
 * history or trial log of this object refuses it. An attended trial keeps both: the session refuses it
 * once it has itself admitted a write other than an acknowledged documented mode select (6060 = 1, 3 or
 * 6). That record lasts as long as this object, across close and open, because reopening cannot retire
 * earlier drive work. A new object knows nothing, as after an MCU restart, so the caller's
 * EnableEvidence must speak for that time.
 *
 * A failed enable after acknowledged 0007 can leave the drive switched on. Only while 000F is
 * definitely unsent, the same reservation still holds, and the original deadline and refusing
 * cycle remain fresh, service() obtains any missing ERRORS and reads 2500 once. The ordinary
 * release table decides the separate release, including any experiment requested for this enable.
 * Continue servicing while busy(), including after enableActive() or velocityActive() ends.
 * wordSevenGuard() identifies the separate release in clearAction(); neither operation erases or
 * settles the other. A stop intent preempts the guard. The owner callback to preflight() checks
 * age again before the release word can leave local staging.
 *
 * The absolute and relative moves are gated too. They share one member, one request path, one
 * service branch and one advance; only the trigger word differs. Observation cycles run in two
 * session-owned reads in turn, so the last complete cycle stays available to requestStop while the
 * next one runs: pass moveObservation(). A stop request ends an active move first, even if the stop
 * itself is refused, and the held trigger word is the stop's predecessor. Withdrawing a move cancels
 * a download the owner has not yet handed to the controller. Only a cancel the owner reports as won
 * proves it unsent; otherwise its own terminal settles into the move and says whether it left, and
 * preflight() refuses it if it comes up for transmission. A download that closed provably unsent
 * leaves the controlword before it as the latest. After a move whose trigger may have reached the
 * drive without an observed completion, moveFenced() blocks new motion until a qualifying
 * stop or acknowledgeStandstill() clears it. A relative request needs evidence naming the
 * drive's measured base; node 1's records name ACTUAL on one firmware, from drive reports only.
 *
 * The move's actual admission is rechecked when each parameter or trigger download is admitted:
 * the borrowed axis, the witness and the admission read's age. The owner hands the frame over at a
 * later turn. For the recheck to hold up to that moment, the application's Transport::beforeTransmit
 * must call preflight() of the session that holds the sequence. Without it the recheck holds only at
 * admission: an invalidateAxisReference, configureAxis or witness expiry in between does not stop that
 * frame, though it still refuses the next one.
 *
 * Alarm clear (6040 bit 7 by default, or 2301) and zero-only counter clear (2302) share one
 * slot and the same service and withdrawal paths. Each requires an explicit request. No write
 * is replayed. A stop request ends an active clear first, even if the stop itself is refused, and cancels
 * a write the owner has not yet handed to the controller, as for a move. A clear whose value 1 may still
 * be held by the drive (the context's valueOneMayRemain) blocks every later request but a stop for this
 * object's life, across result release, close and open, as MotorControl-RS's actionConflicts does. A
 * counter clear withdraws the borrowed axis's coordinates at the transmission notice for 2302=1.
 * Moving the owner's reservation to that new configuration epoch does not withdraw them again.
 *
 * Drive faults: the owner gives this session no EMCY view, so the application routes its own
 * checked fault decision here. cancelMove, cancelEnable, cancelVelocity or cancelHome with DRIVE_FAULT
 * fences the session across result release, close and open, as clearBlocked() does: every move,
 * velocity run, homing, enable and counter clear is refused, while a stop, an explicit
 * requestClearAlarm, a mode select, a release and the read-only acknowledgments stay admissible. A
 * clear-alarm success does not lift the fence by itself: resuming is the application's explicit
 * decision, made with acknowledgeFaultCleared on two fresh reads, taken after the fault was routed,
 * that report the fault gone and the drive released at rest (2026-12-10). That needs no new session
 * object and no MCU restart. The owner
 * receives before it transmits in one turn, so a download queued before the EMCY would leave in the
 * very turn that received it; the application's Transport::beforeTransmit therefore passes its
 * undecided-fault fact to preflight(), which holds that download back.
 */
class AxisSession {
  public:
    /** Borrow the owner; construction performs no I/O or reservation.
     * @param[in] owner Sole CAN owner, outlives this session.
     */
    AxisSession(MotorControlCANOwner::CanBusOwner& owner) noexcept : owner_(owner) {}
    /** @param owner Expected sole owner. @return Exact stationary graph, independent of open state. */
    bool usesOwner(const MotorControlCANOwner::CanBusOwner& owner) const noexcept {
        return &owner == &owner_;
    }
    AxisSession(const AxisSession&) = delete;            ///< Live handles are not copyable.
    AxisSession& operator=(const AxisSession&) = delete; ///< Stationary application storage.
    /** Open on the axis's usable reservation, or take a new one for producer. With none
     * available, as on an unresolved route, only the best-effort branch can run.
     * @param[in] target Current route and node epoch.
     * @param[in] model Applicable model, supplied by the application from its evidence.
     * @param[in] producer Fairness identity for a new reservation.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     * @return False unchanged when already open or the target is not current.
     */
    bool open(const MotorControlCAN::LICHUAN_C::ReadTarget& target,
              MotorControlCAN::LICHUAN_C::SettingsModel model, uint8_t producer,
              uint64_t nowUs) noexcept;
    /** Close after every result is consumed. Home terminals and unresolved-effect fences survive.
     * The latest acknowledged controlword does not: a later open starts without it, and requestStop
     * then refuses every regular stop for missing history, leaving only the best-effort branch until
     * the session acknowledges a controlword of its own again or a new object starts, as after an MCU
     * restart. A local close is not a motor stop. An application that must keep a regular stop
     * possible checks closeDropsStopEvidence() first and stops or releases the axis before it closes
     * (backlog S34). Releases only a
     * reservation this session took. A counter clear's owner synchronization that service() could not
     * yet make is dropped with that history: the application then calls
     * CanBusOwner::advanceConfiguration itself before it opens on the axis's new binding.
     * @return False unchanged while a command or stop is live or its result is unread.
     */
    bool close() noexcept;
    /** Take over an adopted reservation, so that close releases it. */
    void adoptReservation() noexcept { ownsReservation_ = sequence_.owner != nullptr; }
    /** @return True between a successful open and close. */
    bool isOpen() const noexcept { return open_; }
    /** @return Explicit model fact used at open; meaningful only while open, never autodetected. */
    MotorControlCAN::LICHUAN_C::SettingsModel model() const noexcept { return reservation_.model; }
    /** @return The binding this session was opened on; meaningful only while open. */
    const MotorControlCAN::Binding& binding() const noexcept { return target_.channel.binding; }
    /** @return The reservation this session uses; meaningful only while open. */
    MotorControlCANOwner::SequenceId sequence() const noexcept { return sequence_; }
    /** @return True when this session can relinquish its binding without losing a stop or write fence. */
    bool canRetireBinding() const noexcept {
        return !busy() && ownsReservation_ && !moveFenced_ && !clearBlocked_ && !faultBlocked_ &&
               !velocityNeedsStop_ && !homeNeedsStop_ && !unqualifiedStop_;
    }
    /** Report whether close() would discard the evidence a regular stop needs (backlog S34). Changes
     * nothing; close() itself does not consult it.
     * @return True while open and the latest acknowledged controlword is one a regular stop may
     * follow: 000F, 001F, 003F, 005F or 007F, or 010F for a QUICK_STOP only. The word must also be
     * current: acknowledged on this session's still usable reservation, in the owner's current
     * controller epoch. A word that fails those checks is withdrawn at the next request anyway, and
     * a word no stop follows (000B, 0006, 0007, 0000, 0080) supports none, so closing then loses
     * nothing a stop needs. A true result is conservative: it judges the word only, not the mode,
     * fresh report or fences that prepareStop also checks, so a stop it keeps possible may still be
     * refused. After a checked QUICK_STOP (000B) or a release word it is false.
     */
    bool closeDropsStopEvidence() const noexcept;
    /** Borrow the current reservation and its observed subdivision for read-only native views.
     * @return Current native reservation, valid only while the session owns its sequence.
     * Never retain across session operations. */
    const MotorControlCAN::LICHUAN_C::AxisReservation& reservation() const noexcept { return reservation_; }
    /** Select a currently qualified TPDO projection or the caller's SDO fallback.
     * @param fallback Existing SDO cycle. @param fields Required Lichuan decision quantities.
     * @param nowUs Current host decision time. @param maximumAgeUs Optional operation guard.
     * @param earliestUs Inclusive earliest capture of any candidate TPDO field.
     * @return Borrowed until the next decision; never retain it as an input to a later call. */
    const MotorControlCAN::LICHUAN_C::ReadContext& decisionState(
        const MotorControlCAN::LICHUAN_C::ReadContext& fallback, uint8_t fields,
        uint64_t nowUs, uint64_t maximumAgeUs, uint64_t earliestUs = 0) noexcept;
    /** Follow an explicit idle host coordinate change without closing/reopening the session.
     * @param next Same binding with exactly the next configuration epoch.
     * @param nowUs Supplied monotonic microseconds, at least owner/session time.
     * @return False unchanged unless the sole owner can atomically migrate the idle node.
     * Success withdraws old controlword currentness, cached map evidence and prerequisites,
     * preserving historical terminals, reservation identity and unresolved-effect fences.
     * It performs no device I/O and cannot clear quarantine or manufacture standstill. */
    bool followHostConfiguration(const MotorControlCAN::Binding& next, uint64_t nowUs) noexcept;
    /** Copy the current native read target while the owner reservation is usable.
     * @param[out] output Unchanged on refusal.
     * @return True only for the current reservation and binding.
     */
    bool currentReadTarget(MotorControlCAN::LICHUAN_C::ReadTarget& output) const noexcept {
        if (!usable())
            return false;
        output = target_;
        return true;
    }
    /** @return Later of the session and owner processing times, in microseconds. */
    uint64_t currentTimeUs() const noexcept { return latestUs(); }
    /** @param operation Identity previously issued by this session.
     * @return True while the open interval in which it was issued still holds.
     * Does not establish binding freshness, completion or permission to send. */
    bool inCurrentOpen(uint32_t operation) const noexcept {
        return open_ && operation > openedAfterOperation_ && operation <= operation_;
    }
    /** @return Operation of the most recently admitted 6060:00 download, or zero before one.
     * An older mode observation is historical once this write can go to the controller. */
    uint32_t lastModeWriteOperation() const noexcept { return lastModeWriteOperation_; }
    /** @return Initial native identity of the latest accepted stop request, or zero before one.
     * Unlike a service operation ID, this stays fixed across fallback and held recovery.
     * It is local correlation only and never disambiguates a CANopen reply. */
    uint32_t stopRequestOperation() const noexcept { return stopRequest_; }
    /** Exact pending download owned by this open session; no authorization of other work.
     * @param sequence Owner reservation identity. @param transfer Complete copied work.
     * @return True only for the current ordinary or urgent admission, without I/O.
     */
    bool ownsDownload(MotorControlCANOwner::SequenceId sequence,
                      const MotorControlCAN::CANOPEN::SdoTransfer& transfer) const noexcept;
    /** @return True when a stop is in progress. */
    bool stopActive() const noexcept {
        return path_ != StopPath::NONE && path_ != StopPath::FINISHED;
    }
    /** @return Latest eligible guard outcome. REFUSED leaves the drive in its last reported state.
     * FINISHED reports the release alone and never establishes standstill. */
    const WordSevenGuard& wordSevenGuard() const noexcept { return guard_; }
    /** @return True while an enable is neither finished nor failed. */
    bool enableActive() const noexcept {
        return enable_.state == MotorControlCAN::ActionState::ACTIVE;
    }
    /** @return True while a move is neither finished nor failed. */
    bool moveActive() const noexcept {
        return activeMove().state == MotorControlCAN::ActionState::ACTIVE;
    }
    /** @return True while the finite velocity run or its requested stop is unsettled. */
    bool velocityActive() const noexcept {
        return motionKind_ == MotionStorageKind::VELOCITY &&
               motion_.velocity.state == MotorControlCAN::ActionState::ACTIVE;
    }
    /** @return True while a home has admitted or eligible work. */
    bool homeActive() const noexcept {
        return motionKind_ == MotionStorageKind::HOME &&
               motion_.home.state == MotorControlCAN::ActionState::ACTIVE;
    }
    /** @return True while an alarm clear, counter clear, mode select or release is neither finished nor
     * failed. */
    bool clearActive() const noexcept {
        return clear_.state == MotorControlCAN::ActionState::ACTIVE;
    }
    /** @return True with a stop, enable, move or clear in progress or a request unsettled, which excludes
     * new operations and reads: starting one would orphan that terminal's history. */
    bool busy() const noexcept {
        return guard_.state == WordSevenGuardState::READING || stopActive() || enableActive() || moveActive() || velocityActive() || homeActive() ||
               clearActive() || pending_.owner || urgent_.owner || superseded_.owner;
    }
    /** Start a new operation for the next commands on this reservation.
     * @param[in] deadlineUs Immutable exclusive future cutoff.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     * @return Operation identity to put in the commands; zero when refused, including
     * while earlier work is live or a stop is active.
     */
    uint32_t beginOperation(uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Admit one yielded command. A download withdraws the latest controlword at once,
     * because from here it may reach the drive before any report says so.
     * @param[in] transfer Complete yielded work for the current operation.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     * @return Owner admission. INVALID while another command is unread or a stop is active.
     */
    MotorControlCANOwner::BusAdmission
    admitPrepared(const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t nowUs) noexcept;
    /** Admit one explicitly recorded bare position-parameter experiment while the last acknowledged
     * controlword is 001F. Only four-byte 607A/6081/6083/6084 subindex-zero downloads are accepted.
     * Like admitPrepared, this withdraws the controlword until settlement. Its exact successful ACK
     * restores that same last-sent 6040 evidence; no parameter effect or drive acceptance is inferred.
     * Unknown, aborted, superseded or epoch-invalid work never restores it. The caller retains fresh
     * moving-state, native-value, direction and finite-stop checks and the exact experiment grant.
     * @param transfer Exact current-operation work. @param experiment Nonzero retained experiment record.
     * @param nowUs Nondecreasing processing microseconds.
     * @param maximumSubdivisionAgeUs Inclusive age of the reservation's checked 2201 read, in microseconds.
     * A 6081 write requires a nonzero bound, including at handoff.
     * @return Owner admission; refusal sends nothing. */
    MotorControlCANOwner::BusAdmission
    admitPositionChangeParameter(const MotorControlCAN::CANOPEN::SdoTransfer& transfer,
                                 uint32_t experiment, uint64_t nowUs, uint64_t maximumSubdivisionAgeUs = 0) noexcept;
    /** Consume the terminal of the admitted command and release its slot.
     * A 6040 acknowledgement of the current operation becomes the latest controlword.
     * @param[out] output Owned copy, published only when true.
     * @return False while no terminal is available, or while an enable owns the request.
     */
    bool settle(MotorControlCAN::CANOPEN::SdoCompletion& output) noexcept;
    /** @return Owner identity of the pending ordinary request, for non-consuming supervision. */
    MotorControlCANOwner::RequestId pendingRequest() const noexcept { return pending_; }
    /** Admit the documented 1017 heartbeat setting or named TPDO1 type/timer scalar
     * with its typed confirmation. Only a granted literal of those W workflows qualifies.
     * @param transfer Exact prepared native field. @param nowUs Owner time.
     * @return Ordinary admission; no permission for an unconfirmed download to repeat. */
    MotorControlCANOwner::BusAdmission admitPreparedSetting(const MotorControlCAN::CANOPEN::SdoTransfer& transfer,
                                                            uint64_t nowUs) noexcept;
    /** Admit the current proven-unsent setting again after the application has checked its
     * native W class, original deadline and readback policy. Current action/stop work excludes it.
     * @param previous Exact pending owner ticket. @param nowUs Owner time.
     * @param[out] sequence Same live reservation on success. @param[out] next New request ticket.
     * @return Local admission. The caller retains and releases the previous result. */
    MotorControlCANOwner::BusAdmission repeatPreparedSetting(MotorControlCANOwner::RequestId previous, uint64_t nowUs,
        MotorControlCANOwner::SequenceId& sequence, MotorControlCANOwner::RequestId& next) noexcept;
    /** Withdraw further ordinary action steps after an explicit stop intent. requestStop
     * does this before validating the stop. An adapter that lacks its required stop
     * inputs can perform the same withdrawal while retaining any admitted work's
     * settlement. This sends no stop and makes no claim about standstill.
     * @param nowUs Supplied processing time, clamped to the latest owner/session time.
     */
    void withdrawForStop(uint64_t nowUs) noexcept;
    /** Request a stop on this axis.
     * Upward only: QUICK_STOP may replace a running HALT, and nothing else replaces a
     * running stop. Queued work retires with explicit results; in-flight work settles.
     * A sequenced stop uses the acknowledged predecessor and fresh, causal 2100, 6041 and 6061.
     * With a permitted predecessor and missing state it reads STATUS and MONITORS once through the
     * reserved SDO slot. Escalation uses the running HALT's own acknowledgement and latest cycle.
     * Ordinary fallback to an unconfirmed 000B requires an explicit QUICK_STOP and a
     * best-effort deadline. A sequenced QUICK_STOP proved unsent on controller fault can
     * instead wait for one explicit recovery under its original deadlineUs.
     * @param[in] kind Native stop selection preserved throughout the operation.
     * @param[in] state Application's latest complete state. The session also considers its retained
     * motion and stop reports and current qualified TPDOs. A missing report can be acquired by SDO.
     * @param[in] policy Copied caller limits; invalid budgets refuse the request. Its identity and
     * count width settings are ignored, so options shared with those reads cannot refuse a stop.
     * @param[in] nowUs Nondecreasing supplied microseconds. A time before this session's or the
     * owner's last time refuses the stop but still ends an active enable, move or clear, at the later
     * of those two times, where the owner can still cancel the move's or clear's unsent download.
     * @return The path taken; NONE when refused, with only a stale controlword withdrawn and an
     * active enable, move or clear ended, because asking for a stop means no further word of theirs. A
     * read held in enableAction() or clearAction() is judged after that action has ended. A stop
     * requested during a clear usually finds no latest controlword, since the clear's writes withdrew
     * it, so only an expressly selected QUICK_STOP can take the unconfirmed branch; fresh state reporting an idle alarmed
     * drive refuses it.
     *
     * After a finite velocity run: while velocityNeedsStop() holds, no idle report refuses either
     * path, because a report after a velocity word need not show it yet (trial 1009 read 6041 8033
     * after its acknowledged 000F and was found running 37 s later). When the run's acknowledged 000F
     * is still the latest controlword and the fresh-state admission refuses, the sequenced path takes
     * that word's own stop instead (validateVelocityStop): 010F or 000B, whatever the report says.
     * Its observation is unqualified: it never clears velocityNeedsStop(). The run's own stop at due
     * or after a failure takes this request too, with the run's kind and deadline.
     *
     * A QUICK_STOP that the fresh-state admission takes in mode 3 (a fresh running report after the
     * run's 000F), or the run's own QUICK_STOP after a running report, also settles on a released
     * standstill (backlog S18): two released cycles in a row with 606C zero and 6064 unchanged, which
     * then clears velocityNeedsStop() as any checked stop does.
     *
     * With policy.attendedExperiment, a QUICK_STOP of a drive that an attended velocity run's own HALT
     * left halted (its acknowledged 010F still the latest word, a fresh report of exactly 6041 9437,
     * 2100 0001, mode 3) sends one 000B (validateHaltedVelocityQuickStop) where the idle report would
     * otherwise refuse. Its result is unqualified and clears no fence. With the same flag, no latest
     * controlword and no write of this object in this boot but a mode selection (motionHistoryWritten()
     * false, as after an MCU restart), exactly that halted report
     * (validateHaltedVelocityReport) lets a QUICK_STOP take the best-effort 000B when
     * policy.bestEffortDeadlineUs allows it; that path never succeeds, may leave the route unresolved
     * until a restart, and clears no fence. Both halted exceptions require current evidence.
     * TPDO reports must still use qualified routes and meet the binding's pdoAgeUs limit.
     * @param[out] refusal Optional separate output receiving the local reason when admission is refused.
     */
    StopPath requestStop(MotorControlCAN::LICHUAN_C::StopKind kind,
                         const MotorControlCAN::LICHUAN_C::ReadContext& state,
                         const StopPolicy& policy, uint64_t nowUs, MotorControlCAN::Status* refusal = nullptr) noexcept;
    /** Request the position-mode enable sequence on this axis: regular under EnableGate::MEASURED, an
     * attended trial under ATTENDED_EXPERIMENT. Starts a new owner operation, then prepares in place.
     * Yields no traffic here: service() does.
     * @param[in] state Complete fresh SDO read under this reservation, as prepareEnable requires,
     * and not held inside enableAction(). Under MEASURED its STATUS and MONITORS must begin after this
     * session's latest write.
     * @param[in] identity Current identity read of this boot, as prepareEnable requires: product fields
     * that differ refuse, firmware fields that differ flag enableAction().enable.identity.
     * @param[in] evidence Under MEASURED the gate, mode 1, operation (use nextOperation) and an optional
     * expected start; nothing else is consulted, and the session keeps no history or trial log for it.
     * Under ATTENDED_EXPERIMENT the caller's explicit trial, reservation, operation, expiry, start
     * record, shaft observation and exact reviewed values; the session adds its own record: it refuses
     * after any write of its own other than an acknowledged documented mode select, and it consumes each
     * trial identity once, in rising order, for this object's life, for either start.
     * @param[in] options Copied budgets, as prepareEnable requires.
     * @param[in] deadlineUs Immutable exclusive cutoff of the whole sequence.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     * @return prepareEnable's status, or a local refusal with ActionError::STATE, TARGET or TIME,
     * which includes clearBlocked() and faultBlocked(). Under EnableGate::MEASURED, while latestControl()
     * is an acknowledged 000F under this reservation and the fresh report reads the enabled pattern, the
     * library answers already enabled (LICHUAN_C::alreadyEnabled): enableAction() is SUCCEEDED at once with
     * enable.alreadyEnabled and execution NOT_TRANSMITTED, no owner operation is started and nothing is
     * sent, because word 6 would drop the holding torque. On any refusal nothing changes, and on success
     * no word has yet been admitted.
     */
    MotorControlCAN::Status
    requestEnable(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                  const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
                  const MotorControlCAN::LICHUAN_C::EnableEvidence& evidence,
                  const MotorControlCAN::LICHUAN_C::ActionOptions& options, uint64_t deadlineUs,
                  uint64_t nowUs) noexcept;
    /** Withdraw an active enable locally: no further word or read is admitted. It sends no stop and
     * undoes nothing. A request in flight settles into the context on a later service, as evidence
     * only: it cannot complete the enable, which ends with this reason. The owner
     * gives this session no EMCY view, so an application that routes a drive fault reports it here.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     * @param[in] reason CANCELLED, or DRIVE_FAULT for an independently routed checked fault, which
     * also sets faultBlocked().
     * @return False when no enable is active, the reason is another value or time moved backward.
     */
    bool cancelEnable(uint64_t nowUs, MotorControlCAN::ActionOutcome reason =
                                          MotorControlCAN::ActionOutcome::CANCELLED) noexcept;
    /** Request the gated finite absolute move on this axis. Both specimens have run it on one
     * firmware, reported by the drives only, with no shaft observed. Starts a new owner operation,
     * then prepares in place. Yields no traffic here: service() does.
     * The session supplies the reservation, its actual latest acknowledged controlword, which must be
     * 000F, and the operation identity; prepareMoveAbsolute refuses anything else.
     * @param[in] state Complete fresh SDO read under this reservation after that 000F, as
     * prepareMoveAbsolute requires.
     * @param[in] identity Current identity read on this route and node epoch.
     * @param[in] evidence Caller's capability evidence; a closed gate refuses with UNSUPPORTED.
     * @param[in] request Unwrapped absolute target and positive speed.
     * @param[in] profile Native ramps and policies.
     * @param[in] stored MOTION_PARAMETERS read for REUSE_STORED, or null. For REUSE_STORED it must be
     * one of the contexts named with retainSettings, so every move write retires it.
     * @param[in] axis The application's coordinate configuration of this axis. Borrowed until the move
     * is terminal: every parameter and trigger admission, and preflight() when it is wired, rechecks
     * the move against it, so keep it stationary and current, and a later configureAxis or
     * invalidateAxisReference reaches the move.
     * @param[in] reference Optional idle stationary witness, or null; borrowed like axis when supplied.
     * @param[in] options Copied budgets.
     * @param[in] deadlineUs Immutable exclusive cutoff of the whole move.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     * @return prepareMoveAbsolute's status, or a local refusal with MoveError::STATE, TARGET or
     * TIME, which includes moveFenced(), clearBlocked() and faultBlocked(). On any refusal nothing
     * changes, and on success nothing has been admitted.
     */
    MotorControlCAN::Status
    requestMove(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
                const MotorControlCAN::LICHUAN_C::MoveEvidence& evidence,
                const MotorControlCAN::MoveRequest& request,
                const MotorControlCAN::LICHUAN_C::MoveProfile& profile,
                const MotorControlCAN::LICHUAN_C::DriverContext* stored,
                const MotorControlCAN::AxisConfig& axis,
                const MotorControlCAN::AxisReference* reference,
                const MotorControlCAN::LICHUAN_C::MoveOptions& options, uint64_t deadlineUs,
                uint64_t nowUs) noexcept;
    /** Request the gated finite relative move on this axis, through the same path as requestMove.
     * It refuses with UNSUPPORTED unless the caller's evidence names the drive's measured base;
     * only node 1 has one, ACTUAL, on one firmware, from drive reports only. Each call is one new
     * explicitly admitted edge: identical values twice are two moves with two witnesses, never a
     * retry.
     * @param[in] state As requestMove.
     * @param[in] identity As requestMove.
     * @param[in] evidence As requestMove, with the measured relativeBase.
     * @param[in] request Unwrapped relative position whose basis is that base, and positive speed.
     * @param[in] profile As requestMove.
     * @param[in] stored As requestMove.
     * @param[in] axis As requestMove, borrowed until the move is terminal.
     * @param[in] reference Required host witness of the request's basis, observed after the latest
     * acknowledged 000F; borrowed until the move is terminal and rechecked at every parameter and
     * trigger admission. A witness from before an earlier move is refused.
     * @param[in] options As requestMove.
     * @param[in] deadlineUs As requestMove.
     * @param[in] nowUs As requestMove.
     * @return prepareMoveRelative's status, or a local refusal as requestMove's.
     */
    MotorControlCAN::Status
    requestMoveRelative(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                        const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
                        const MotorControlCAN::LICHUAN_C::MoveEvidence& evidence,
                        const MotorControlCAN::MoveRequest& request,
                        const MotorControlCAN::LICHUAN_C::MoveProfile& profile,
                        const MotorControlCAN::LICHUAN_C::DriverContext* stored,
                        const MotorControlCAN::AxisConfig& axis,
                        const MotorControlCAN::AxisReference& reference,
                        const MotorControlCAN::LICHUAN_C::MoveOptions& options, uint64_t deadlineUs,
                        uint64_t nowUs) noexcept;
    /** Request a wrapped angle through prepareMoveAngle and the ordinary finite move/owner path.
     * Conversion and validation precede owner admission; a refusal preserves queued work and the
     * retained move. The axis and reference are borrowed until terminal, as for requestMoveRelative.
     * @param[in] state As requestMove. @param[in] identity As requestMove.
     * @param[in] evidence As requestMove, using absolute-trigger evidence.
     * @param[in] request Wrapped absolute MOTOR/LOAD angle with explicit path/tie/error policy.
     * @param[in] profile As requestMove. @param[in] stored As requestMove.
     * @param[in] axis Current command scale, origin, limits and explicit ACTUAL basis policy.
     * @param[in] reference Fresh idle stationary ACTUAL multi-turn command witness with age cap.
     * @param[in] options As requestMove. @param[in] deadlineUs As requestMove.
     * @param[in] nowUs As requestMove.
     * @return prepareMoveAngle's status, or the same local owner refusals as requestMove.
     */
    MotorControlCAN::Status
    requestMoveAngle(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                     const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
                     const MotorControlCAN::LICHUAN_C::MoveEvidence& evidence,
                     const MotorControlCAN::MoveRequest& request,
                     const MotorControlCAN::LICHUAN_C::MoveProfile& profile,
                     const MotorControlCAN::LICHUAN_C::DriverContext* stored,
                     const MotorControlCAN::AxisConfig& axis,
                     const MotorControlCAN::AxisReference& reference,
                     const MotorControlCAN::LICHUAN_C::MoveOptions& options, uint64_t deadlineUs,
                     uint64_t nowUs) noexcept;
    /** Withdraw an active move locally: no further download or read is admitted, and one the owner has
     * not yet handed to the controller is cancelled. It sends no stop, rearm or replay, so the drive
     * may still be moving. A request in flight, or one whose cancel the owner did not report as won,
     * settles into the context later as evidence only, and its terminal says whether it left. An
     * application that routes a drive fault reports it here.
     * @param[in] nowUs Nondecreasing supplied microseconds, at or after owner.lastTimeUs().
     * @param[in] reason CANCELLED, or DRIVE_FAULT for an independently routed checked fault, which
     * also sets faultBlocked().
     * @return False, with nothing changed, when no move is active, the reason is another value or the
     * time is behind this session's or the owner's last time.
     */
    bool cancelMove(uint64_t nowUs, MotorControlCAN::MoveInterruption reason =
                                        MotorControlCAN::MoveInterruption::CANCELLED) noexcept;
    /** Request a finite velocity run, initially released and stationary under explicit firmware
     * evidence. No traffic occurs until service(). Preparation time anchors the duration; admission
     * and setup consume it. The original deadline also bounds the internally requested urgent stop.
     * Once the run's 000F is acknowledged, that stop leaves at due or after any failure that asks for
     * it, whatever the drive then reports (requestStop); when no stop can be composed the run records
     * it and velocityNeedsStop() stays, for the application to act on.
     * @param[in] state Fresh MONITORS/STATUS/FEEDBACK cycle, borrowed during this call only.
     * @param[in] identity Current raw identity on this binding and node epoch.
     * @param[in] evidence Explicit startup, direction and stop qualification, or the attended experiment
     * scope that claims none of them; closed by default and kept in velocityAction().
     * @param[in] request Signed engineering rate and nonzero finite duration in microseconds.
     * @param[in] profile Reviewed native ramp times in milliseconds.
     * @param[in] axis Borrowed stationary configuration through terminal settlement. Its generation
     * and native rate destination are rechecked at admission and by preflight at controller handover.
     * @param[in] options Fixed polling, service and stop settlement budgets. The requested stop reads
     * the drive every velocityStopIntervalUs: options.stopPollIntervalUs (or pollIntervalUs when zero)
     * for the stop at or after due, pollIntervalUs for an earlier one after a failure.
     * @param[in] deadlineUs Exclusive immutable processing-time cutoff in microseconds.
     * @param[in] nowUs Nondecreasing preparation time in microseconds.
     * @return Preparation status; refusal publishes nothing and admits no work.
     */
    MotorControlCAN::Status
    requestVelocity(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                    const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
                    const MotorControlCAN::LICHUAN_C::VelocityEvidence& evidence,
                    const MotorControlCAN::FiniteVelocityRequest& request,
                    const MotorControlCAN::LICHUAN_C::VelocityProfile& profile,
                    const MotorControlCAN::AxisConfig& axis,
                    const MotorControlCAN::LICHUAN_C::VelocityOptions& options, uint64_t deadlineUs,
                    uint64_t nowUs) noexcept;
    /** Admit one positive rate change between complete observation cycles. No new owner operation,
     * stop budget or deadline is created. Refusal changes nothing and sends nothing.
     * @param request Exact signed engineering rate. @param evidence Explicit change scope, closed by default.
     * @param nowUs Nondecreasing processing microseconds. @return Native validation or busy refusal. */
    MotorControlCAN::Status
    requestVelocityChange(const MotorControlCAN::VelocityRequest& request,
                          const MotorControlCAN::LICHUAN_C::VelocityChangeEvidence& evidence,
                          uint64_t nowUs) noexcept;
    /** Replace the active absolute move at a clean observation boundary, retaining both contexts.
     * Only one replacement is retained; a stop request always prevents this handoff. The original
     * and replacement contexts stay until the next successful ordinary move admission or reopen.
     * @param request Exact changed fields and edge policy. @param evidence Explicit per-field scope.
     * @param feedback Independent command/feedback relation, required for a changed endpoint.
     * @param nowUs Nondecreasing processing microseconds. @return Atomic validation/admission status. */
    MotorControlCAN::Status
    requestMoveReplacement(const MotorControlCAN::LICHUAN_C::MoveReplacementRequest& request,
                           const MotorControlCAN::LICHUAN_C::MoveReplacementEvidence& evidence,
                           const MotorControlCAN::LICHUAN_C::MoveFeedbackRelation* feedback,
                           uint64_t nowUs) noexcept;
    /** @return Original retained move, including its independent outcome after replacement. */
    const MotorControlCAN::LICHUAN_C::MoveContext& originalMoveAction() const noexcept {
        return move_;
    }
    /** Withdraw finite velocity locally, without a stop or replay. Queued unsent work is cancelled;
     * an accepted transfer retains its own terminal evidence. A checked fault fences later motion.
     * @param[in] nowUs Nondecreasing processing time in microseconds.
     * @param[in] reason CANCELLED or DRIVE_FAULT.
     * @return False unchanged for no active run, invalid reason or backward time.
     */
    bool cancelVelocity(uint64_t nowUs,
                        MotorControlCAN::VelocityInterruption reason =
                            MotorControlCAN::VelocityInterruption::CANCELLED) noexcept;
    /** @return Concrete retained velocity context, or immutable EMPTY when none is stored.
     * Velocity and home share one slot. A successful home admission ends this reference's
     * lifetime; refusal and separate stops preserve it. Copy needed history before that admission.
     * Reopening clears velocity context as before; its unresolved-stop fence survives. */
    const MotorControlCAN::LICHUAN_C::VelocityContext& velocityAction() const noexcept;
    /** @return Last complete velocity observation, never the read in progress. The two read buffers
     * are shared with moves; starting either operation invalidates this view's former contents. */
    const MotorControlCAN::LICHUAN_C::ReadContext& velocityObservation() const noexcept {
        return moveReads_[moveComplete_];
    }
    /** @return True after a possibly starting velocity write without checked stop observation.
     * Recovery, reopen and best-effort transmission cannot clear it, nor can a stop admitted on the
     * run's 000F alone. This is the application's signal, and it must act on it: the drive may start
     * or keep running. When velocityAction().stopExecution is NOT_TRANSMITTED no stop of the run left
     * (a local cancel, a withdrawal, the deadline, or a requested stop recorded with stopOutcome and
     * stopOperation zero because it could not be composed): stop the axis with requestStop, or by the
     * independent cutoff when that refuses. Otherwise a stop left but did not establish that the
     * drive stopped. */
    bool velocityNeedsStop() const noexcept { return velocityNeedsStop_; }
    /** @return Retained reason an admission or handover recheck refused the latest velocity write. */
    const MotorControlCAN::Status& velocityRefusal() const noexcept { return velocityRefusal_; }
    /** Request conditional mode6 homing without changing mode or enabling.
     * The session supplies its actual latest acknowledged 000F and a new operation identity.
     * All acquired prerequisites must match the current binding and exact qualification record.
     * The mutable axis/reference are borrowed until terminal; the trigger withdraws coordinates
     * once and synchronizes the owner before transmission on the new configuration epoch.
     * @param[in] state Complete enabled stationary mode6 state after the latest 000F.
     * @param[in] identity Acquired specimen identity, compared as prepareHome requires.
     * @param[in] inputs Reviewed input mapping/polarity acquisition.
     * @param[in] driver Fresh raw direction acquisition.
     * @param[in] evidence Exact selected-firmware qualification.
     * @param[in] request Method, engineering rates, ramp time and offset.
     * @param[in,out] axis Borrowed current host configuration.
     * @param[in,out] reference Borrowed witness withdrawn before a possible trigger.
     * @param[in] options Fixed caller budgets.
     * @param[in] deadlineUs Immutable exclusive cutoff.
     * @param[in] nowUs Nondecreasing processing time.
     * @return Checked preparation status; refusal changes no outputs or owner operation.
     */
    MotorControlCAN::Status
    requestHome(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
                const MotorControlCAN::LICHUAN_C::DriverContext& inputs,
                const MotorControlCAN::LICHUAN_C::DriverContext& driver,
                const MotorControlCAN::LICHUAN_C::HomeEvidence& evidence,
                const MotorControlCAN::LICHUAN_C::HomeRequest& request,
                MotorControlCAN::AxisConfig& axis, MotorControlCAN::AxisReference& reference,
                const MotorControlCAN::LICHUAN_C::HomeOptions& options, uint64_t deadlineUs,
                uint64_t nowUs) noexcept;
    /** Withdraw locally; queued work retires, possible writes remain uncertain, and no stop is sent.
     * @param[in] nowUs Nondecreasing processing time.
     * @param[in] reason CANCELLED or independently established DRIVE_FAULT.
     * @return False unchanged for invalid time, reason or inactive home.
     */
    bool cancelHome(uint64_t nowUs, MotorControlCAN::HomeInterruption reason =
                                        MotorControlCAN::HomeInterruption::CANCELLED) noexcept;
    /** @return Retained concrete home, or immutable EMPTY when none is stored.
     * A successful velocity admission retires this native context and ends borrowed references
     * to it; failed admission, separate stops and reopen preserve it. Published caller-owned
     * AxisReference and persistent fences are independent of this shared storage. */
    const MotorControlCAN::LICHUAN_C::HomeContext& homeAction() const noexcept;
    /** @return Last complete home cycle; shares the two motion observation buffers. */
    const MotorControlCAN::LICHUAN_C::ReadContext& homeObservation() const noexcept {
        return moveReads_[moveComplete_];
    }
    /** @return Persistent possible-motion fence, cleared by a later checked stop or by
     * acknowledgeStandstill. A final upload retained before reservation loss cannot
     * establish home or stop completion when the session processes it after that loss. */
    bool homeNeedsStop() const noexcept { return homeNeedsStop_; }
    /** @return Latest failed home admission/handover check; no motor or protocol outcome. */
    const MotorControlCAN::Status& homeRefusal() const noexcept { return homeRefusal_; }
    /** Request one explicit alarm clear on this axis through prepareClearAlarm: by default
     * (AlarmClearMethod::CONTROLWORD_BIT7, since 2026-11-13) 6040 U16 0x0080, then 0x0000 after the
     * 0x0080's acknowledgement; with AlarmClearMethod::OBJECT_2301, 2301 U16 1, then 0 after the 1's
     * acknowledgement. A clear report can precede release. See AlarmClearMethod for the separate
     * follow-up observations on mode 3 FF05. Starts a new owner operation, then prepares
     * clearAction() in place. Yields no traffic here: service() admits each write and read on this
     * reservation, as for an enable. After the second acknowledgement it reads MONITORS and STATUS until
     * they report the completion prepareClearAlarm describes, then ERRORS once. An alarm that persists
     * after both acknowledgements is that result: it is repolled until the deadline and never written
     * again. Nothing follows the clear: no enable, mode, target, save or resume, and requestEnable stays
     * refused because this session has written. The controlword method's acknowledged words become this
     * session's latest controlword like any other, ending at 0x0000, which stopPredecessorAllowed does not
     * list, so requestStop then treats it as requestStop describes an unsupported predecessor. An observed
     * clear is a drive report, not proof that the cause is gone.
     * @param[in] state Complete fresh SDO read of ERRORS, ERROR_HISTORY, MONITORS and STATUS under this
     * reservation, as prepareClearAlarm requires: 2100 alarm set, raw 603F FF05, and mode 1 with
     * running clear or mode 3 released. Running in mode 3 also needs FEEDBACK reading 606C zero in
     * the same read (the latched release). Not held inside clearAction(). Its raw values stay in
     * clearAction().incident, whose codeLink is UNRESOLVED: the code does not identify the alarm.
     * @param[in] options Copied budgets, as prepareClearAlarm requires.
     * @param[in] deadlineUs Immutable exclusive cutoff of both writes and every observation.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     * @param[in] method prepareClearAlarm's reset route, with its default, CONTROLWORD_BIT7; a caller
     * that needs the 2301 writes, the default before 2026-11-13, names OBJECT_2301.
     * @return prepareClearAlarm's status, or a local refusal with ActionError::STATE (busy, clearBlocked()
     * or identities exhausted), TARGET (no usable reservation) or TIME. On such a refusal nothing
     * changes, and on success nothing has been admitted. If the owner then refuses the operation, which
     * only work admitted around this session can cause, the prepared context ends INVALIDATED with
     * nothing sent and STATE is returned. The owner keeps only the latest EMCY: an application that
     * needs the incident's EMCY copies it before this call, and routes a later one to cancelClear.
     */
    MotorControlCAN::Status
    requestClearAlarm(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                      const MotorControlCAN::LICHUAN_C::ActionOptions& options, uint64_t deadlineUs,
                      uint64_t nowUs,
                      MotorControlCAN::LICHUAN_C::AlarmClearMethod method =
                          MotorControlCAN::LICHUAN_C::AlarmClearMethod::CONTROLWORD_BIT7) noexcept;
    /** Request one explicit zero-only device counter clear on this axis through
     * prepareSetDevicePosition: 2302 U16 0, 1, 0, each after the previous acknowledgement, all on the
     * original binding. Starts a new owner operation, then prepares
     * clearAction() in place. Yields no traffic here: service() admits each write. When the 1 is
     * admitted, before any owner turn could carry it, the axis-aware notice withdraws axis's origins and
     * soft-limit qualification and reference's witness and advances both axis epochs, exactly once;
     * configured limit values and units stay. That withdrawal stays whatever follows, even when the 1
     * is then cancelled unsent. Once the last write is acknowledged and released, service() moves the
     * owner's reservation to the new configuration epoch with CanBusOwner::advanceConfiguration, then
     * reads MONITORS, STATUS and FEEDBACK on it until raw 6064 reads 0. After any other end once the 1
     * was admitted, it makes the same move once nothing of this session is outstanding; an unresolved
     * route never moves. That synchronization withdraws no coordinates: an application observer
     * receiving its CONFIGURATION notice finds the axis already advanced and must not advance it again.
     * A raw zero is no home, host origin or counter mapping, and no save, enable or resumed target
     * follows.
     * @param[in] state Complete fresh SDO read of MONITORS, STATUS and FEEDBACK under this reservation,
     * as prepareSetDevicePosition requires: mode 1, 2100 running and alarm clear, 606C raw 0. Not held
     * inside clearAction(). This is the library's stationarity evidence, not an observed shaft.
     * @param[in] nativePosition Requested native device position. Only exactly 0 is supported; any
     * other value refuses with UNSUPPORTED, unchanged, before any state, axis or budget check.
     * @param[in,out] axis The application's coordinate configuration of this axis, matching this
     * reservation's binding with room in both epochs. Borrowed until the clear is terminal: every write's
     * notice checks it, and the 1's notice withdraws it. Change nothing in it meanwhile, or the next
     * write's notice refuses, that write is cancelled and the clear ends INVALIDATED.
     * @param[in,out] reference The application's position witness of this axis, withdrawn with the axis;
     * one with nativeKnown false when it keeps none. Borrowed like axis.
     * @param[in] options Copied budgets; maximumAgeUs must cover seven fields.
     * @param[in] deadlineUs Immutable exclusive cutoff of the writes, the synchronization and every
     * observation.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     * @return prepareSetDevicePosition's status, or a local refusal as requestClearAlarm's, which
     * here includes faultBlocked().
     */
    MotorControlCAN::Status
    requestCounterZero(const MotorControlCAN::LICHUAN_C::ReadContext& state, int64_t nativePosition,
                       MotorControlCAN::AxisConfig& axis, MotorControlCAN::AxisReference& reference,
                       const MotorControlCAN::LICHUAN_C::ActionOptions& options,
                       uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Request one documented operating-mode selection on this axis through prepareModeSelect: a single
     * 6060:00 byte of 1, 3 or 6, then MONITORS, STATUS and FEEDBACK cycles until 6061 reports that mode.
     * The judgment is the fresh report alone: a drive that reports itself not enabled (2100 released, 6041
     * low bits 000 or 001) or the measured power-up report to mode 1. No per-boot history of earlier words
     * or writes is consulted. Starts a new owner operation, then prepares clearAction() in place: the mode
     * select shares the clears' slot, service branch, withdrawal (cancelClear) and fault hold, so a stop
     * request ends it first. Yields no traffic here: service() admits the write and each read. An
     * acknowledged 6060 of 1, 3 or 6 leaves motionHistoryWritten() as it was; one that may have landed
     * unacknowledged sets it. The write withdraws the latest
     * controlword like every download. Never enables, never reads 6060, never writes 6061, never resends.
     * When the not-enabled report already shows 6061 equal to modeRaw, clearAction() is SUCCEEDED at
     * once with modeSelect.alreadySelected and execution NOT_TRANSMITTED: no owner operation is started
     * and nothing is sent.
     * @param[in] state Complete fresh SDO read of ERRORS, MONITORS, STATUS and FEEDBACK under this
     * reservation, as prepareModeSelect requires, whose STATUS and MONITORS began after this session's
     * latest write. Not held inside clearAction().
     * @param[in] identity Current identity read of this boot, borrowed for this call: prepareModeSelect
     * refuses differing product fields and flags a differing firmware (modeSelect.identity); an already
     * selected mode is answered without it.
     * @param[in] modeRaw The 6060 code, 1, 3 or 6; any other value refuses with prepareModeSelect's
     * UNSUPPORTED, unchanged, once the session's own checks below pass.
     * @param[in] options Copied budgets, as prepareModeSelect requires (maximumAgeUs covering seven
     * fields).
     * @param[in] deadlineUs Immutable exclusive cutoff of the write and every observation.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     * @return prepareModeSelect's status, or a local refusal with ActionError::STATE (busy, clearBlocked(),
     * velocityNeedsStop(), homeNeedsStop(), identities exhausted, or a report older than this session's
     * latest write), TARGET (no usable reservation) or TIME. faultBlocked() alone does not refuse it. On
     * such a refusal nothing changes, and on success nothing has been admitted; an owner refusal of the
     * operation ends the context INVALIDATED with nothing sent, as for requestClearAlarm.
     */
    MotorControlCAN::Status
    requestModeSelect(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                      const MotorControlCAN::LICHUAN_C::IdentityObservation& identity, uint8_t modeRaw,
                      const MotorControlCAN::LICHUAN_C::ActionOptions& options, uint64_t deadlineUs,
                      uint64_t nowUs) noexcept;
    /** Request a release (free the shaft) on this axis through prepareRelease and its release table: one
     * 6040 word, the row's (0x0006, 0x0000 or 0x0080) or an explicit experiment's, then MONITORS, STATUS and
     * FEEDBACK cycles until the row's released report arrives. It shares the clears' slot, service branch,
     * withdrawal (cancelClear) and fault hold, so a stop request ends it first. An already released report
     * answers at once: clearAction() SUCCEEDED, execution NOT_TRANSMITTED, no owner operation, nothing sent.
     * A release is no stop and never claims standstill; the acknowledged word becomes this session's
     * latest controlword like any other, which no stop follows. Never resends.
     * @param[in] state Complete fresh SDO read of ERRORS, MONITORS, STATUS and FEEDBACK under this
     * reservation, whose STATUS and MONITORS began after this session's latest write. Not held inside
     * clearAction().
     * @param[in] identity Current identity read of this boot, borrowed for this call: prepareRelease
     * refuses differing product fields and flags a differing firmware (release.identity); row 4 is
     * answered without it.
     * @param[in] loop Optional fresh CONTROL observation for row 2's 2500=1, borrowed for this call; its
     * window must also begin after this session's latest write, or the request is refused unchanged.
     * @param[in] experiment Off by default; see LICHUAN_C::ReleaseExperiment.
     * @param[in] options Copied budgets, as prepareRelease requires (maximumAgeUs covering seven fields).
     * @param[in] deadlineUs Immutable exclusive cutoff of the word and every observation.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     * @return prepareRelease's status, with the table's refusal reason, or a local refusal as
     * requestModeSelect's. On a refusal nothing changes, and on success nothing has been admitted.
     */
    MotorControlCAN::Status
    requestRelease(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                   const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
                   const MotorControlCAN::LICHUAN_C::ControlObservation* loop,
                   const MotorControlCAN::LICHUAN_C::ReleaseExperiment& experiment,
                   const MotorControlCAN::LICHUAN_C::ActionOptions& options, uint64_t deadlineUs,
                   uint64_t nowUs) noexcept;
    /** Withdraw an active alarm clear, counter clear or mode select locally: no further write or read is
     * admitted, and
     * a write the owner has not yet handed to the controller is cancelled. It sends no stop and undoes
     * nothing: a coordinate withdrawal stays, and a 1 that may have landed without an acknowledged 0
     * leaves valueOneMayRemain and clearBlocked(). A request in flight, or one whose cancel the owner did
     * not report as won, settles into the context later as evidence only. The owner gives this session no
     * EMCY view, so an application that routes a drive fault, such as an EMCY during the clear, reports it
     * here; whether that EMCY is a new fault is its policy, and its copy stays with it.
     * @param[in] nowUs Nondecreasing supplied microseconds, at or after owner.lastTimeUs().
     * @param[in] reason CANCELLED, or DRIVE_FAULT for an independently routed checked fault.
     * @return False, with nothing changed, when no clear is active, the reason is another value or the
     * time is behind this session's or the owner's last time.
     */
    bool cancelClear(uint64_t nowUs, MotorControlCAN::ActionOutcome reason =
                                         MotorControlCAN::ActionOutcome::CANCELLED) noexcept;
    /** The pre-transmit recheck of this session's move downloads. Call it from the application's
     * Transport::beforeTransmit, for the session that holds the sequence, and return its result. It
     * runs inside the owner's service turn, performs no owner call and keeps only a refusal reason.
     * For a parameter or trigger download of the active move it reruns, at this time, the library
     * recheck its admission ran, validateMoveAdmission: the borrowed axis and witness by
     * validatePreparedTarget, an idle stationary witness and the admission read's age. A download
     * of a withdrawn move is refused too, so it never leaves after the withdrawal even if its
     * cancel did not win. The owner then closes the download with
     * CompletionReason::PREFLIGHT_REJECTED, provably unsent, and the move ends INVALIDATED, or with its
     * withdrawal's reason, and moveRefusal() keeps why. A word of a withdrawn enable and a write of
     * a withdrawn clear are refused the same way, and the action ends with its withdrawal's reason.
     *
     * A move, velocity or home download that reuses a TPDO decision also rechecks the binding's
     * inclusive PDO age cap at handoff. A home's own coordinate change preserves the original
     * capture time for this check. A sequenced stop checks age at admission.
     * Handoff still requires its TPDO decision routes to remain qualified.
     *
     * The application's obligation for faults: the owner receives before it transmits in one turn,
     * so an EMCY received in a turn does not by itself stop a download queued before it from
     * leaving in that same turn, before any application code runs. The application therefore
     * keeps, per node, the EMCY it last handled (for example a baseline of the node's emcyCount) and passes
     * driveFault true while that node has an unhandled EMCY its policy counts as a fault, or
     * cannot yet judge.
     * The download is then refused, and its action withdrawn with DRIVE_FAULT as cancelEnable,
     * cancelMove or cancelClear would withdraw it; a move or an enable sets faultBlocked(). A frame
     * already handed over is not recalled: its terminal settles as evidence.
     * @param[in] sequence Reservation of the work about to be handed over.
     * @param[in] transfer Its download, borrowed for this call.
     * @param[in] nowUs The owner turn's processing time.
     * @param[in] driveFault The application's fact that this axis's node has an unhandled EMCY
     * that is, or may be, a drive fault. It holds back this session's enable, move and clear
     * downloads only. This flag alone never withholds a stop.
     * @return False to withdraw the download. Other sequences and uploads pass.
     */
    bool preflight(MotorControlCANOwner::SequenceId sequence,
                   const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t nowUs,
                   bool driveFault = false) noexcept;
    /** @return Why the latest move's actual admission refused a download: the status
     * noteMoveTransmission gave at admission, or the same recheck in preflight() just before
     * transmission. Its detail is noteMoveTransmission's: an AxisError plus PARAMETER_ERROR_BASE and
     * PositionParameterError::AXIS_ERROR_BASE for a changed, aged or invalidated target or witness,
     * REFERENCE for a moving witness, STATE for an aged admission read. A transmit guard of the
     * application's own that withdrew the download gives STATE. OK when no recheck refused. A refused
     * recheck ends the move INVALIDATED, with nothing of that download sent. Reset when a move starts. */
    const MotorControlCAN::Status& moveRefusal() const noexcept { return moveRefusal_; }
    /** Name the retained settings contexts of this axis that a move's parameter writes must retire.
     * Each is borrowed until replaced and must outlive this session's moves. Include a finished
     * settings context's readback. A context not named here cannot be reached.
     * @param[in] contexts Up to four non-null contexts, or null with count zero.
     * @param[in] count Entries in contexts.
     * @return False, with nothing changed, while busy or for an invalid list.
     */
    bool retainSettings(MotorControlCAN::LICHUAN_C::DriverContext* const* contexts,
                        uint8_t count) noexcept;
    /** @return Retained context of the latest move; EMPTY if never prepared. */
    const MotorControlCAN::LICHUAN_C::MoveContext& moveAction() const noexcept {
        return activeMove();
    }
    /** @return The move's last complete observation cycle, or an EMPTY read before the first one. A
     * valid requestStop state once fresh; never the cycle in progress. */
    const MotorControlCAN::LICHUAN_C::ReadContext& moveObservation() const noexcept {
        return moveReads_[moveComplete_];
    }
    /** @return True once a move's trigger may have reached the drive without an observed completion and
     * no checked stop has followed it. New moves, velocity runs and homing are refused meanwhile. A
     * checked stop (SUCCEEDED, completion OBSERVED) prepared at or after that move's start clears it,
     * also when the stop settled before the move's own terminal; so does acknowledgeStandstill. */
    bool moveFenced() const noexcept { return moveFenced_; }
    /** Clear the possible-motion fences, moveFenced(), velocityNeedsStop() and homeNeedsStop(), on the
     * application's own fresh evidence that the drive stands still (2026-11-17). The caller takes the
     * responsibility a checked stop would otherwise carry; this sends nothing and claims no physical
     * reference or position. faultBlocked() and clearBlocked() are not standstill facts and stay; see
     * acknowledgeFaultCleared for the former.
     * @param[in] state A complete read of this axis whose MONITORS report running clear and whose
     * FEEDBACK report 606C 0, each block younger than maximumAgeUs and acquired after this session's
     * latest write.
     * @param[in] maximumAgeUs Inclusive age guard for that read in microseconds, or zero to disable expiry.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     * @param[in] earliestUs Inclusive earliest acquisition timestamp for both fields, including TPDO substitution.
     * @return True when the fences are clear. False, with nothing changed, while an operation is active
     * or for a read that is older, of another binding, earlier than the latest write, or that reports
     * running or a nonzero velocity. */
    bool acknowledgeStandstill(const MotorControlCAN::LICHUAN_C::ReadContext& state, uint64_t maximumAgeUs,
                               uint64_t nowUs, uint64_t earliestUs = 0) noexcept;
    /** Clear the same fences on two fresh reads that both report a released drive at rest (backlog S19).
     * 2100 running may stay set: after a moving quick stop both specimens kept it latched with the drive
     * released (2100=0015, 6041=C050, 606C 0 and 6064 still; reads 1514 and 1608, prompt 66 trial 1370), and
     * the latch stays for minutes, so the one-read form refuses that drive. Here the drive's own release
     * report, the absent switch-on and enable bits and a 6064 repeated across the two reads stand for it, as
     * a velocity run's own mode 3 quick stop settles on them. The caller takes the same responsibility as
     * with the one-read form; this sends nothing, claims no position, and faultBlocked() and clearBlocked()
     * stay. acknowledgeFaultCleared judges the same two reads for the fault fence.
     * @param[in] earlier The first complete SDO read of this axis: MONITORS, STATUS and FEEDBACK, each block
     * younger than maximumAgeUs and acquired after this session's latest write and earliestUs.
     * @param[in] later The second such read, every block acquired after the last of earlier's. A TPDO
     * decision substitutes for neither.
     * @param[in] maximumAgeUs Inclusive age guard for every block of both reads in microseconds, or zero to
     * disable expiry.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     * @param[in] earliestUs Inclusive earliest acquisition timestamp for every block of both reads.
     * @return True when the fences are clear. False, with nothing changed, while an operation is active or
     * unless both reads report 2100 bit 4 (released) set, 6041 bits 1 and 2 (switched on, operation enabled)
     * clear and 606C 0, with one 6064. */
    bool acknowledgeStandstill(const MotorControlCAN::LICHUAN_C::ReadContext& earlier,
                               const MotorControlCAN::LICHUAN_C::ReadContext& later, uint64_t maximumAgeUs,
                               uint64_t nowUs, uint64_t earliestUs = 0) noexcept;
    /** Lift faultBlocked() on the application's explicit decision and two fresh reads that report the fault
     * gone and the drive released at rest (2026-12-10). Both reads are judged as the two-read
     * acknowledgeStandstill judges them, and each must also report 1001 0, 603F 0, 2100 bit 3 (alarm) clear
     * and 6041 bits 3 and 7 clear, the alarm bits ZH86 p12 and EN86 p12 (OP86 p10) name, which the alarm
     * clear's completion also judges. This sends nothing and never enables, moves or clears a fault. The caller
     * takes the responsibility for resuming: the reads cannot show a drive-internal condition they do not
     * report, such as the enable fault state after FF05 above the pulse ceiling (backlog S21), which only a
     * drive power cycle has cleared and which the next enable's word-seven guard reports. The possible-motion
     * fences stay; acknowledgeStandstill clears them on the same two reads.
     * @param[in] earlier The first complete SDO read of this axis: ERRORS, MONITORS, STATUS and FEEDBACK,
     * each block younger than maximumAgeUs and acquired at or after this session's latest write, the latest
     * routed fault and earliestUs.
     * @param[in] later The second such read, its MONITORS, STATUS and FEEDBACK acquired after the last of
     * earlier's, as for acknowledgeStandstill; its ERRORS may share a turn with earlier's last reply. A TPDO
     * decision substitutes for neither.
     * @param[in] maximumAgeUs Inclusive age guard for every block of both reads in microseconds, or zero to
     * disable expiry.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     * @param[in] earliestUs Inclusive earliest acquisition timestamp for every block of both reads. An
     * application that received a fault report after the routed fault passes a time after that report.
     * @return True when faultBlocked() is clear, also when it already was. False, with nothing changed, while
     * an operation is active or clearBlocked() stands, for reads of another binding or node epoch, or unless
     * both reads report all of the above with one 6064. */
    bool acknowledgeFaultCleared(const MotorControlCAN::LICHUAN_C::ReadContext& earlier,
                                 const MotorControlCAN::LICHUAN_C::ReadContext& later, uint64_t maximumAgeUs,
                                 uint64_t nowUs, uint64_t earliestUs = 0) noexcept;
    /** @return Retained context of the latest requestClearAlarm, requestCounterZero, requestModeSelect or
     * requestRelease; EMPTY if none was prepared since open. They share this one slot, so a new request of
     * any kind replaces it: actionKind is CLEAR_ALARM, SET_DEVICE_POSITION, SELECT_MODE or RELEASE, and
     * clearActive() is
     * true while any of them runs. commandHistory keeps every write's terminal, failure included;
     * execution describes the 1, the 6060 or the release word; valueOneMayRemain and uncertain record
     * what may have landed. A read held in it and passed to requestStop is judged after that action has ended. */
    const MotorControlCAN::LICHUAN_C::ActionContext& clearAction() const noexcept { return clear_; }
    /** @return True once a clear ended with valueOneMayRemain: its 1 may have reached the drive and its 0
     * has no positive acknowledgement, so 2301 or 2302 may still hold 1, with undocumented effect.
     * Every later request but a stop is then refused for this object's life, across result release,
     * close and open; nothing here resends either value or can show that the object returned to 0. A new
     * object, as after an MCU restart, knows nothing, so the application's own record must carry it.
     * acknowledgeFaultCleared is refused while it stands: fault-free reads of 1001, 603F, 2100 and 6041 do
     * not show either object back at 0, and a held 1 has undocumented effect on a later alarm or count. */
    bool clearBlocked() const noexcept { return clearBlocked_; }
    /** @return True once a move, velocity run, homing or enable was withdrawn for a reported drive fault,
     * through cancelMove, cancelVelocity, cancelHome or cancelEnable with DRIVE_FAULT or preflight()'s
     * driveFault. Every move, velocity run, homing, enable and counter clear is then refused, across result
     * release, close and open; a stop, requestClearAlarm, a mode select and a release stay admissible. A
     * clear's success alone does not lift it; acknowledgeFaultCleared does, on two fresh reads that report
     * the fault gone. A new object knows nothing, so the application's own record must carry the fault
     * across an MCU restart. */
    bool faultBlocked() const noexcept { return faultBlocked_; }
    /** @return The operation identity requestEnable would run under now, for EnableEvidence::operation;
     * zero without a usable reservation or with identities exhausted. */
    uint32_t nextOperation() const noexcept;
    /** Advance session work after an owner service turn; performs no owner service.
     * Also withdraws the latest controlword when its route, reservation or epochs change, and moves
     * the reservation to a counter clear's new configuration epoch once nothing of it is outstanding.
     * @param[in] nowUs Nondecreasing supplied microseconds.
     */
    void service(uint64_t nowUs) noexcept;
    /** @return Current stop path. */
    StopPath stopPath() const noexcept { return path_; }
    /** @param[in] kind Selection to inspect.
     * @return Retained context of that sequenced stop; EMPTY if never prepared.
     */
    const MotorControlCAN::LICHUAN_C::ActionContext&
    stopAction(MotorControlCAN::LICHUAN_C::StopKind kind) const noexcept {
        return stops_[static_cast<unsigned>(kind)];
    }
    /** @return Retained context of the latest enable; EMPTY if never prepared. Its read is a
     * valid state argument for requestStop once a cycle after the acknowledged 000F has finished. */
    const MotorControlCAN::LICHUAN_C::ActionContext& enableAction() const noexcept {
        return enable_;
    }
    /** @return True once this object has admitted a write other than an acknowledged documented mode
     * select (6060 = 1, 3 or 6). It refuses a later attended enable trial and the halted best-effort
     * stop path; a measured enable does not consult it. */
    bool motionHistoryWritten() const noexcept { return motionWritten_; }
    /** @return Retained context of the best-effort branch; EMPTY if never taken. */
    const MotorControlCAN::LICHUAN_C::BestEffortStop& bestEffort() const noexcept {
        return bestEffort_;
    }
    /** @return Exact parent request of bestEffort(), or zero before a retained attempt exists.
     * A later sequenced stop leaves this association intact. Opening clears the slot. */
    uint32_t bestEffortRequestOperation() const noexcept { return bestEffortRequest_; }
    /** @param kind Sequenced stop slot.
     * @return True when that sequenced attempt continued into a best-effort stop.
     * Its original command history alone cannot describe the full request. */
    bool sequencedStopUsedFallback(MotorControlCAN::LICHUAN_C::StopKind kind) const noexcept {
        return kind <= MotorControlCAN::LICHUAN_C::StopKind::QUICK_STOP &&
               sequencedFallback_[static_cast<unsigned>(kind)];
    }
    /** @return Earlier best-effort attempt a controller fault ended unsent; EMPTY if none. */
    const MotorControlCAN::LICHUAN_C::BestEffortStop& firstBestEffort() const noexcept {
        return firstBestEffort_;
    }
    /** @return Latest acknowledged controlword terminal, or null once withdrawn. */
    const MotorControlCAN::CANOPEN::SdoCompletion* latestControl() const noexcept {
        return controlPresent_ ? &control_ : nullptr;
    }

  private:
    WordSevenGuard guard_;
    MotorControlCAN::LICHUAN_C::IdentityObservation guardIdentity_;
    uint32_t guardParent_ = 0; // Armed only until that specific enable ends or a stop supersedes it.
    bool guardVelocity_ = false, guardWithdrawn_ = false;
    uint64_t guardEarliestUs_ = 0; // Earliest field of the release prerequisite, for TX preflight.
    void armWordSevenGuard(const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
                           uint32_t parent, bool velocity) noexcept;
    void serviceWordSevenGuard(uint64_t nowUs) noexcept;
    void refuseWordSevenGuard(const char* reason) noexcept;
    uint32_t stopRequest_ = 0; // Initial accepted stop identity; fallback does not replace it.
    uint32_t bestEffortRequest_ = 0;
    bool sequencedFallback_[2] = {}; // Belongs to the sequenced slot even after its fallback is overwritten.
    uint32_t openedAfterOperation_ = 0; // Native operation identities never wrap or restart at open.
    MotorControlCANOwner::CanBusOwner& owner_;
    MotorControlCAN::LICHUAN_C::ReadTarget target_;
    MotorControlCAN::LICHUAN_C::AxisReservation reservation_;
    MotorControlCANOwner::SequenceId sequence_;
    MotorControlCANOwner::RequestId pending_, urgent_, superseded_;
    MotorControlCANOwner::RequestId
        positionParameter_; ///< Exact explicitly admitted bare experiment ticket.
    uint64_t positionSubdivisionAgeUs_ = 0; // Preflight limit for that ticket's 6081 write.
    MotorControlCAN::CANOPEN::SdoTransfer pendingWork_, urgentWork_;
    // The admitted download that withdrew a present control_; if it closes provably unsent, control_
    // is the latest again. Cleared by any other change of the latest word.
    MotorControlCANOwner::RequestId suspended_;
    MotorControlCAN::CANOPEN::SdoCompletion control_;
    MotorControlCAN::LICHUAN_C::ActionContext stops_[2];
    MotorControlCAN::LICHUAN_C::ActionContext enable_;
    MotorControlCAN::LICHUAN_C::BestEffortStop bestEffort_, firstBestEffort_;
    StopPolicy policy_;
    MotorControlCAN::LICHUAN_C::StopKind activeKind_ = MotorControlCAN::LICHUAN_C::StopKind::HALT;
    StopPath path_ = StopPath::NONE;
    uint64_t lastUs_ = 0;
    uint32_t operation_ = 0;
    uint32_t lastModeWriteOperation_ = 0;
    uint32_t controllerEpoch_ = 0, epochLimit_ = 0;
    uint32_t serverSessions_ = 0;
    bool open_ = false, ownsReservation_ = false, controlPresent_ = false, recoveryUsed_ = false;
    bool motionWritten_ = false;
    uint32_t lastTrial_ = 0;
    MotorControlCAN::ActionOutcome enableWithdrawn_ = MotorControlCAN::ActionOutcome::NONE;
    MotorControlCAN::LICHUAN_C::MoveContext move_, replacement_;
    bool replacementActive_ = false;
    MotorControlCAN::LICHUAN_C::MoveContext& activeMove() noexcept {
        return replacementActive_ ? replacement_ : move_;
    }
    const MotorControlCAN::LICHUAN_C::MoveContext& activeMove() const noexcept {
        return replacementActive_ ? replacement_ : move_;
    }
    // Both admissions reject every unresolved motion fence. Clear cannot share this storage:
    // an alarm clear is permitted while an older velocity/home still needs a stop. Enable stays
    // separate because callers borrow enableAction().read into later motion/stop admission.
    enum class MotionStorageKind : uint8_t { EMPTY, VELOCITY, HOME };
    union MotionStorage {
        MotorControlCAN::LICHUAN_C::VelocityContext velocity;
        MotorControlCAN::LICHUAN_C::HomeContext home;
        MotionStorage() noexcept {}
        ~MotionStorage() noexcept {}
    } motion_;
    MotionStorageKind motionKind_ = MotionStorageKind::EMPTY;
    MotorControlCAN::LICHUAN_C::AxisReservation homeReservation_;
    MotorControlCAN::LICHUAN_C::ReadTarget homeTarget_;
    MotorControlCAN::AxisConfig* homeAxis_ = nullptr;
    MotorControlCAN::AxisReference* homeReference_ = nullptr;
    MotorControlCAN::HomeInterruption homeWithdrawn_ = MotorControlCAN::HomeInterruption::NONE;
    MotorControlCAN::Status homeRefusal_;
    bool homeNeedsStop_ = false;
    uint64_t homeCommandAfterUs_ = 0;
    uint32_t homeStopOperation_ = 0;
    const MotorControlCAN::AxisConfig* velocityAxis_ = nullptr;
    MotorControlCAN::VelocityInterruption velocityWithdrawn_ =
        MotorControlCAN::VelocityInterruption::NONE;
    MotorControlCAN::Status velocityRefusal_;
    bool velocityNeedsStop_ = false, scheduledVelocityStop_ = false;
    // requestingVelocityStop_: the run's own requested stop is being composed. unqualifiedStop_: the
    // current sequenced stop was admitted on the run's acknowledged 000F alone (validateVelocityStop),
    // or is the experiment 000B after the run's own HALT (validateHaltedVelocityQuickStop).
    bool requestingVelocityStop_ = false, unqualifiedStop_ = false;
    uint64_t velocityCommandAfterUs_ = 0;
    uint64_t suspendedWriteUs_ = 0; // Restored with the predecessor if a queued download never left.
    uint64_t lastWriteUs_ = 0; // New velocity state must postdate this session's writes.
    // Observation cycles alternate between these, so the last complete one survives the next.
    MotorControlCAN::LICHUAN_C::ReadContext moveReads_[2];
    MotorControlCAN::LICHUAN_C::ReadContext pdoRead_;
    bool admissionPdo_ = false;
    bool stopAdmissionPdo_ = false;
    void serviceStopRead(uint64_t nowUs) noexcept;
    void endStopRead(MotorControlCAN::ActionOutcome reason, MotorControlCAN::Status status, uint64_t nowUs) noexcept;
    bool decisionCurrent(const MotorControlCAN::LICHUAN_C::ReadContext& report, uint64_t nowUs) const noexcept;
    MotorControlCAN::Status checkPdoAge(MotorControlCAN::LICHUAN_C::ReadSource source, uint64_t earliestUs,
                                        uint64_t nowUs, int32_t error) const noexcept;
    MotorControlCAN::Status decisionReusable(const MotorControlCAN::LICHUAN_C::ReadContext& report,
                                             uint64_t nowUs, int32_t error) const noexcept;
    uint8_t decisionRecords(const MotorControlCAN::CANOPEN::PdoRecord* (&records)[4]) const noexcept;
    bool pdoCycle(MotorControlCAN::LICHUAN_C::ReadContext& output, uint8_t fields, uint32_t operation,
                  const MotorControlCAN::LICHUAN_C::ReadContext* previous, uint64_t nowUs,
                  uint64_t maximumAgeUs, uint64_t earliestUs = 0) const noexcept;
    uint8_t moveRead_ = 0, moveComplete_ = 1;
    MotorControlCAN::MoveInterruption moveWithdrawn_ = MotorControlCAN::MoveInterruption::NONE;
    MotorControlCAN::Status moveRefusal_;
    bool moveFenced_ = false;
    // The latest checked stop's preparation time (checkedStopPresent_), and the fenced move's start: a
    // checked stop prepared at or after that start clears the fence, in either completion order.
    bool checkedStopPresent_ = false;
    uint64_t checkedStopUs_ = 0, moveFenceAfterUs_ = 0;
    // The application's axis and witness, borrowed for the active move's admission rechecks only.
    const MotorControlCAN::AxisConfig* moveAxis_ = nullptr;
    const MotorControlCAN::AxisReference* moveReference_ = nullptr;
    MotorControlCAN::LICHUAN_C::DriverContext* retained_[4] = {};
    uint8_t retainedCount_ = 0;
    // The latest alarm clear, counter clear, mode select or release. One slot for all four: they exclude
    // each other, and a second ActionContext would cost its whole size again in every session.
    MotorControlCAN::LICHUAN_C::ActionContext clear_;
    // The clear's current target: its frozen reservation's, until a counter clear's 1 notice advances the
    // configuration epoch. It cannot be reservation_.target, which that notice must not overlap.
    MotorControlCAN::LICHUAN_C::ReadTarget clearTarget_;
    // The application's axis and witness, borrowed for a counter clear's notices only.
    MotorControlCAN::AxisConfig* clearAxis_ = nullptr;
    MotorControlCAN::AxisReference* clearReference_ = nullptr;
    MotorControlCAN::ActionOutcome clearWithdrawn_ = MotorControlCAN::ActionOutcome::NONE;
    bool clearBlocked_ = false;
    // A move, velocity run, homing or enable was withdrawn for a reported drive fault, at
    // faultBlockedUs_ (the latest such withdrawal); lasts until acknowledgeFaultCleared.
    bool faultBlocked_ = false;
    uint64_t faultBlockedUs_ = 0;
    bool velocityFaultWindow_ = false; // A subsequent independent command ends alarm attribution.

    bool usable() const noexcept;
    bool motionStorageReusable() const noexcept;
    uint64_t latestUs() const noexcept;
    void dropControl() noexcept;
    void keepUnsentControl(const MotorControlCAN::CANOPEN::SdoCompletion& terminal) noexcept;
    MotorControlCANOwner::BusAdmission
    admitWork(const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t nowUs) noexcept;
    bool takeTerminal(MotorControlCAN::CANOPEN::SdoCompletion& output) noexcept;
    void withdrawEnable(MotorControlCAN::ActionOutcome reason, uint64_t nowUs) noexcept;
    void serviceEnable(uint64_t nowUs) noexcept;
    enum class MoveForm { ABSOLUTE, RELATIVE, ANGLE };
    MotorControlCAN::Status
    startMove(MoveForm form, const MotorControlCAN::LICHUAN_C::ReadContext& state,
              const MotorControlCAN::LICHUAN_C::IdentityObservation& identity,
              const MotorControlCAN::LICHUAN_C::MoveEvidence& evidence,
              const MotorControlCAN::MoveRequest& request,
              const MotorControlCAN::LICHUAN_C::MoveProfile& profile,
              const MotorControlCAN::LICHUAN_C::DriverContext* stored,
              const MotorControlCAN::AxisConfig& axis,
              const MotorControlCAN::AxisReference* reference,
              const MotorControlCAN::LICHUAN_C::MoveOptions& options, uint64_t deadlineUs,
              uint64_t nowUs) noexcept;
    void withdrawMove(MotorControlCAN::MoveInterruption reason, uint64_t nowUs) noexcept;
    bool holdForFault(const MotorControlCAN::CANOPEN::SdoTransfer& transfer,
                      uint64_t nowUs) noexcept;
    void endMove(MotorControlCAN::MoveInterruption reason, uint64_t nowUs) noexcept;
    void afterMove() noexcept;
    void serviceMove(uint64_t nowUs) noexcept;
    void serviceVelocity(uint64_t nowUs) noexcept;
    void withdrawVelocity(MotorControlCAN::VelocityInterruption reason, uint64_t nowUs) noexcept;
    void endVelocity(MotorControlCAN::VelocityInterruption reason, uint64_t nowUs) noexcept;
    void afterVelocity() noexcept;
    void settleVelocityStop(uint64_t nowUs) noexcept;
    void serviceHome(uint64_t nowUs) noexcept;
    void withdrawHome(MotorControlCAN::HomeInterruption reason, uint64_t nowUs) noexcept;
    void endHome(MotorControlCAN::HomeInterruption reason, uint64_t nowUs) noexcept;
    void afterHome() noexcept;
    bool syncHome(uint64_t nowUs) noexcept;
    void settleHomeStop(uint64_t nowUs) noexcept;
    MotorControlCAN::Status refuseSlot(bool changing, bool fault, uint64_t nowUs,
                                       uint32_t& next) const noexcept;
    MotorControlCAN::Status beginSlot(uint32_t next, uint64_t deadlineUs, uint64_t nowUs,
                                      MotorControlCAN::AxisConfig* axis,
                                      MotorControlCAN::AxisReference* reference) noexcept;
    MotorControlCAN::Status
    startClear(const MotorControlCAN::LICHUAN_C::ReadContext& state, int64_t nativePosition,
               MotorControlCAN::AxisConfig* axis, MotorControlCAN::AxisReference* reference,
               const MotorControlCAN::LICHUAN_C::ActionOptions& options, uint64_t deadlineUs,
               uint64_t nowUs, MotorControlCAN::LICHUAN_C::AlarmClearMethod method) noexcept;
    void withdrawClear(MotorControlCAN::ActionOutcome reason, uint64_t nowUs) noexcept;
    void endClear(MotorControlCAN::ActionOutcome reason, uint64_t nowUs) noexcept;
    void afterClear() noexcept;
    bool syncCounter(uint64_t nowUs) noexcept;
    void serviceClear(uint64_t nowUs) noexcept;
    bool stateRefuses(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                      const StopPolicy& policy, uint64_t nowUs) const noexcept;
    bool freshlyIdle(const MotorControlCAN::LICHUAN_C::ReadContext& state, const StopPolicy& policy,
                     uint64_t nowUs) const noexcept;
    bool stopState(const MotorControlCAN::LICHUAN_C::ReadContext& state, uint64_t maximumAgeUs,
                   uint64_t nowUs, uint64_t& at) const noexcept;
    void noteFault(uint64_t nowUs) noexcept;
    bool releasedAtRest(const MotorControlCAN::LICHUAN_C::ReadContext& earlier,
                        const MotorControlCAN::LICHUAN_C::ReadContext& later, uint64_t maximumAgeUs,
                        uint64_t nowUs, uint64_t earliestUs, bool faultFree) const noexcept;
    const MotorControlCAN::LICHUAN_C::ReadContext&
    freshestStopState(const MotorControlCAN::LICHUAN_C::ReadContext& state,
                      MotorControlCAN::LICHUAN_C::StopKind kind, uint64_t maximumAgeUs,
                      uint64_t nowUs) const noexcept;
    bool controllerMoved(MotorControlCAN::Generation before) const noexcept;
    void settleSuperseded(uint64_t nowUs) noexcept;
    bool prepareHeld(uint64_t nowUs, uint64_t deadlineUs) noexcept;
    void withdrawIfStale() noexcept;
    void serviceConfirmed(uint64_t nowUs) noexcept;
    void serviceBestEffort(uint64_t nowUs) noexcept;
    void serviceHeld(uint64_t nowUs) noexcept;
    void afterConfirmedEnd(uint64_t nowUs) noexcept;
    bool startBestEffort(uint64_t nowUs) noexcept;
    void hold(uint64_t nowUs, uint64_t deadlineUs) noexcept;
    void endHeld(MotorControlCAN::ActionOutcome reason, uint64_t nowUs) noexcept;
};
} // namespace MotorControlCANExample

namespace MotorControlCANOwner {
/** Lichuan's stationary command and transmit-preflight context on one owner reservation.
 * Existing applications can continue to use the original example spelling. */
using LichuanAxisSession = MotorControlCANExample::AxisSession;
/** Lichuan stop observation budgets, deadlines and optional experiment selection. */
using LichuanStopPolicy = MotorControlCANExample::StopPolicy;
/** Admission and service path of a Lichuan stop request. */
using LichuanStopPath = MotorControlCANExample::StopPath;
} // namespace MotorControlCANOwner
