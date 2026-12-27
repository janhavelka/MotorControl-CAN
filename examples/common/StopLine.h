/** @file StopLine.h
 * @brief Example wired stop line: one MCU output energized to run, an optional watchdog pulse and
 * an optional permit readback, behind platform hooks. Not safety-rated; no drive I/O.
 * SPDX-License-Identifier: MIT
 *
 * The usual circuit (docs/host_loss.md): the RUN output lights the LED of an optocoupler whose output
 * feeds each drive's stop DI, configured with LICHUAN_C::prepareStopInput so that an open input reads
 * as stop. A watchdog chip in series with RUN needs the pulse output to keep changing, so a frozen MCU
 * that holds RUN high still drops the line. This class keeps the firmware side of that rule:
 * - STOPPED at construction, after begin and after every trip; only release() leaves it.
 * - A trip is an explicit stop, a group stop, a pulse edge (or, without a pulse, a service) at least
 *   the trip gap old, an unhealthy report, a permit readback at the stop level or a failed read, a
 *   failed pulse write or time earlier than any previous call. Nothing that returns to the run level by itself (the watchdog output, the readback, the
 *   pulse resuming, health returning) releases the line.
 * - UNKNOWN after a failed output write: the electrical level is not known. Only a successful stop
 *   leaves it; every service attempts one and withholds the pulse, so the chip can drop the line.
 * - Releasing never enables a drive, clears a fault, restarts motion or replays a command: the
 *   class reaches no drive. What a drive does when its stop input drops or returns is unmeasured
 *   (backlog M15); the application reads the drive afterwards.
 * Pins, levels, pulse period and trip gap are board facts with no default. One cooperative owner task
 * calls every method; the pulse is toggled only from service(), never from a timer or interrupt,
 * so a stalled task stops the pulse.
 */
#pragma once
#include <MotorControlCAN/Status.h>
#include <stdint.h>

namespace MotorControlCANExample {
/** Line state as the firmware last drove it; not a drive observation. */
enum class StopLineState : uint8_t {
    STOPPED,  ///< RUN written to its stop level (or the boot state before begin()).
    RELEASED, ///< RUN written to its run level by an explicit release().
    UNKNOWN   ///< The last output write failed; the electrical level is not known.
};
/** Why the line last stopped. */
enum class StopLineCause : uint8_t {
    BOOT,          ///< Construction and begin(): every boot starts stopped.
    REQUEST,       ///< Explicit application stop().
    GROUP_STOP,    ///< GroupStop dropped the line before its per-axis stops.
    WATCHDOG_GAP,  ///< The last pulse edge (or service, without a pulse) reached the trip gap: the chip may have tripped.
    UNHEALTHY,     ///< The application reported itself unhealthy to service().
    READBACK,      ///< The permit read back at the stop level, or the read failed.
    PULSE_FAILURE, ///< A pulse write failed.
    TIME,          ///< Supplied time was earlier than a previous call's.
    OUTPUT_FAILURE ///< release()'s run write failed and stop was written again (UNKNOWN if that failed).
};
/** Status detail of a refused begin(), stop() or release(); all use Err::INVALID_CONFIG. */
enum class StopLineRefusal : int32_t {
    NOT_CONFIGURED = 1, ///< Hooks or timing incomplete (configured() is false).
    NOT_STOPPED,        ///< release() outside STOPPED, or before any successful RUN write.
    UNHEALTHY,          ///< release() before a service, or the last service reported unhealthy.
    TIME,               ///< release() earlier than a previous call, or the trip gap after the last edge or service.
    PULSE,              ///< release() before two pulse edges after the baseline write.
    PERMIT,             ///< release() with the permit readback failed or at stop.
    STALE_REQUEST       ///< Queued release predates a stop or trip, or has no usable generation.
};
/** Platform hooks; the board configuration maps logical levels to pins and electrical levels.
 * Each call is bounded and nonblocking. A failed write leaves its output level uncertain. */
struct StopLinePins {
    void* context = nullptr; ///< Borrowed for the line's lifetime.
    /** Required: drive RUN, true energizes the line (run), false drops it (stop). */
    MotorControlCAN::Status (*writeRun)(void*, bool run) = nullptr;
    /** Optional watchdog input (for example a 706-type WDI); null when the board has none. */
    MotorControlCAN::Status (*writePulse)(void*, bool high) = nullptr;
    /** Optional permit readback (for example the watchdog output): true when it allows run. */
    MotorControlCAN::Status (*readPermit)(void*, bool& permit) = nullptr;
};
/** Board timing in supplied microseconds; zero means not configured. */
struct StopLineConfig {
    /** Time between pulse edges. Nonzero exactly when writePulse is supplied. */
    uint64_t pulseHalfPeriodUs = 0;
    /** With a pulse: a last edge at least this old latches STOP before the next edge is written.
     * Required, greater than pulseHalfPeriodUs, and no longer than the chip's minimum timeout (1.00 s
     * for SP706R), so a chip timeout is always latched by the firmware before edges resume. Edges come
     * at services: keep pulseHalfPeriodUs plus the longest normal owner turn below it, or healthy turns
     * trip. Without a pulse, zero disables automatic gap trips. In that case release() needs
     * a healthy service at the same supplied time. */
    uint64_t tripGapUs = 0;
};
/** Owned status snapshot. */
struct StopLineStatus {
    StopLineState state = StopLineState::STOPPED; ///< Current state.
    StopLineCause cause = StopLineCause::BOOT;     ///< Why the line last stopped.
    uint64_t changedUs = 0;      ///< Supplied time of the last state change, zero before one.
    bool driven = false;         ///< A RUN write has succeeded since construction.
    MotorControlCAN::Status lastWrite; ///< Last RUN write result (after a failed release, its stop write).
    uint32_t trips = 0;          ///< Stops of a released line not asked for (gap, health, readback,
                                 ///< pulse, time); saturates. An application watches it.
    uint64_t stopGeneration = 0; ///< Advances on each STOP attempt and trip, even while stopped.
                                 ///< UINT64_MAX is exhausted and cannot authorize a queued release.
    bool serviced = false;       ///< service() has run once.
    uint64_t lastServiceUs = 0;  ///< Owner evidence time or the boundary for qualification after a loss.
    bool healthy = false;        ///< Health reported at the last service.
    bool pulseLevel = false;     ///< Last level written to the pulse output.
    uint64_t lastPulseUs = 0;    ///< Time of the last successful pulse write.
    uint32_t pulseRun = 0;       ///< Successful pulse writes since the pulse last stopped (gap, health,
                                 ///< failure, unknown RUN); the first sets a known level, each later one
                                 ///< is an edge. Saturates.
    bool timed = false;          ///< A call has supplied a time.
    uint64_t latestUs = 0;       ///< Latest time supplied to any call in the current time epoch.
    bool permitKnown = false;    ///< The last permit read succeeded.
    bool permit = false;         ///< Its value when permitKnown.
};
/** One wired stop line. Stationary; copying would duplicate the output's owner. */
class StopLine {
  public:
    /** No I/O. The state is STOPPED with cause BOOT, a software state: the board must bias RUN to its
     * stop level until begin() drives it (a warm reset can keep the previous output level). @param pins Copied hooks, borrowed context. @param config Copied timing. */
    StopLine(const StopLinePins& pins, const StopLineConfig& config) noexcept;
    StopLine(const StopLine&) = delete;
    StopLine& operator=(const StopLine&) = delete;
    /** @return True when the hooks and timing are complete and consistent. */
    bool configured() const noexcept;
    /** @param halfPeriodUs Board interval between WDI edges in microseconds.
     * @param tripGapUs Board threshold for missed WDI edges in microseconds.
     * @param requireReadback Whether this board declares a sampled WDO.
     * @return True when the actual installed hooks and timing support these watchdog facts. */
    bool hasWatchdog(uint64_t halfPeriodUs, uint64_t tripGapUs, bool requireReadback) const noexcept {
        return configured() && pins_.writePulse && (!requireReadback || pins_.readPermit) &&
               config_.pulseHalfPeriodUs == halfPeriodUs && config_.tripGapUs == tripGapUs;
    }
    /** Drive STOP at boot, start a new time epoch and discard prior health and pulse qualification.
     * @param nowUs Supplied time. @return The write result; INVALID_CONFIG with NOT_CONFIGURED when
     * not configured. */
    MotorControlCAN::Status begin(uint64_t nowUs) noexcept;
    /** Drop the line. Always writes, even when already stopped, and is never refused for time.
     * @param cause Recorded only when the line leaves RELEASED; a stopped or unknown line keeps the
     * cause it has.
     * @param nowUs Supplied time. @return The write result; a failure leaves UNKNOWN. */
    MotorControlCAN::Status stop(StopLineCause cause, uint64_t nowUs) noexcept;
    /** Raise RUN on explicit application request only.
     * Refused unless STOPPED after a successful write, time not earlier than any previous call, the
     * last service healthy and, with a trip gap, the last edge (or service) younger than it, with a
     * pulse two edges after its baseline, and with a readback the permit read now at run. A failed RUN
     * write is followed by a stop write. Refused requests also count for time ordering.
     * Without a trip gap, supply this turn's service() timestamp.
     * @param nowUs Supplied time. @return OK when RELEASED; otherwise the refusal or write failure. */
    MotorControlCAN::Status release(uint64_t nowUs) noexcept;
    /** Capture the current STOP for a queued release without touching GPIOs.
     * @return UINT64_MAX when the line lacks a qualified stop or the counter is exhausted.
     * Otherwise compare the value with status().stopGeneration at dispatch. A match still
     * requires release() to check current time, health, edges and permit. */
    uint64_t releaseGeneration() const noexcept {
        return status_.state == StopLineState::STOPPED && status_.driven && status_.healthy &&
               (!pins_.writePulse || status_.pulseRun >= 3) && (!pins_.readPermit || status_.permit)
                   ? status_.stopGeneration : UINT64_MAX;
    }
    /** Service a board line directly from a completed owner pass.
     * @param nowUs Current pin service time in microseconds.
     * @param ownerUs Time the CAN owner was serviced, in the same clock.
     * @param healthy Current controller, channel and axis health.
     * @return False when unconfigured. A configured gap bounds both owner and
     * pulse age. After health loss a pass must have completed strictly later.
     * Rechecking an old pass cannot feed WDI. With no gap the
     * application must still service at the exact release timestamp. */
    bool serviceOwner(uint64_t nowUs, uint64_t ownerUs, bool healthy) noexcept;
    /** One turn from the owner task, with a fresh time, before work that can take long: checks time
     * and edge age, then health, then the readback, rewrites stop when UNKNOWN, then toggles the pulse
     * when due (healthy and not UNKNOWN only; the baseline write after the pulse stopped is immediate).
     * Any trip drops a released line. It never raises RUN. @param nowUs Supplied time. @param healthy The application's decision
     * that it may keep the line (for example its CAN task ran and no axis is unrecoverable).
     * @param newPass Whether a new completed owner pass may feed WDI. Rechecking old evidence
     * still checks edge age and readback and retries an unknown STOP output.
     * @return False when not configured; true otherwise. */
    bool service(uint64_t nowUs, bool healthy, bool newPass = true) noexcept;
    /** @return Owned status. */
    const StopLineStatus& status() const noexcept { return status_; }

  private:
    void noteTime(uint64_t nowUs) noexcept;
    MotorControlCAN::Status write(bool run, uint64_t nowUs) noexcept;
    void enter(StopLineState state, uint64_t nowUs) noexcept;
    void invalidateRelease() noexcept;
    void trip(StopLineCause cause, uint64_t nowUs) noexcept;
    uint64_t evidenceUs() const noexcept;
    StopLinePins pins_;
    StopLineConfig config_;
    StopLineStatus status_;
};
/** @param state Line state. @return Stable lower-case name for console output. */
const char* stopLineStateName(StopLineState state) noexcept;
/** @param cause Stop cause. @return Stable lower-case name for console output. */
const char* stopLineCauseName(StopLineCause cause) noexcept;
} // namespace MotorControlCANExample
