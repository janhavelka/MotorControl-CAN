/** @file ApplicationIo.h
 * @brief Upper-firmware GPIO for the two-axis example. Use only from the CAN owner task.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <stdint.h>

namespace MotorControlCANExample {
/** Wired input roles. Each asserted limit/home belongs to the board's corresponding logical axis. */
enum class AppInput : uint8_t {
    STOP_BUTTON, ///< Normally closed loop. An open loop requests the group stop.
    ENABLE_PERMIT, ///< Open circuit inhibits enable.
    LIMIT_0, ///< First configured axis limit switch.
    HOME_0, ///< First configured axis home switch.
    LIMIT_1, ///< Second configured axis limit switch.
    HOME_1 ///< Second configured axis home switch.
};
/** Energized functions. Brake outputs release spring-applied brakes. */
enum class AppOutput : uint8_t {
    SUPPLY_RELAY, ///< Motor supply contactor.
    BRAKE_0, ///< First configured axis brake release.
    BRAKE_1, ///< Second configured axis brake release.
    READY_LED, ///< Ready indication.
    MOVING_LED, ///< Observed motion indication.
    FAULT_LED, ///< Fault indication.
    CAN_LED ///< CAN owner health indication.
};
/** GPIO and its asserted electrical level. */
struct AppIoPin {
    /** @param pin Supplied pin or -1 for no connection. @param level Asserted level 0/1, or -1 if absent. */
    constexpr AppIoPin(int pin = -1, int level = -1) noexcept : gpio(pin), activeLevel(level) {}
    int gpio; ///< Application GPIO number.
    int activeLevel; ///< Electrical level when the logical function is active.
};
/** Fixed board facts. Set timing explicitly for each fitted switch and brake. */
struct ApplicationIoBoard {
    AppIoPin inputs[6]; ///< In AppInput order; an open stop, limit or home wire asserts the input.
    AppIoPin outputs[7]; ///< In AppOutput order; all outputs must have external inactive reset levels.
    uint32_t logicalAxisId[2] = {}; ///< Nonzero unique machine identity per wired switch/brake axis.
    uint32_t debounceUs[6] = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX}; ///< Stable interval; UINT32_MAX is unspecified.
    uint32_t brakeEngageUs[2] = {UINT32_MAX, UINT32_MAX}; ///< Required wait before removing torque.
    uint32_t brakeReleaseUs[2] = {UINT32_MAX, UINT32_MAX}; ///< Required wait before admitting motion.
    uint32_t responseBudgetUs[2] = {}; ///< Optional input-edge to observed-standstill budget. Zero disables.
    /** @param pin Pin to check against CAN, console, stop-line and other board reservations.
     * @return True when a fitted application endpoint uses this pin. */
    bool usesPin(int pin) const noexcept;
};
/** GPIO operations borrow the supplied context for the module's lifetime. */
struct AppIoHooks {
    void* context = nullptr; ///< Stationary platform context; may be null for stateless hooks.
    bool (*valid)(void*, int, bool) = nullptr; ///< Pin capability check before I/O, true for output.
    bool (*configureInput)(void*, int, bool) = nullptr; ///< Set input with pull toward the supplied open-wire level.
    bool (*read)(void*, int, bool&) = nullptr; ///< Sample an input electrical level.
    bool (*write)(void*, int, bool) = nullptr; ///< Latch an electrical level before enabling GPIO output.
};
/** Last raw sample and qualified logical state. */
struct AppInputState {
    bool fitted = false; ///< Board supplies this pin.
    bool known = false; ///< Stable level qualified and latest read succeeded.
    bool active = false; ///< Last qualified logical state.
    bool rawActive = false; ///< Most recent raw logical level (conservative level after read failure).
    uint64_t rawChangedUs = 0; ///< Supplied time of first sample of this raw level.
};
/** Last requested GPIO state. No contact or brake position feedback is implied. */
struct AppOutputState {
    bool fitted = false; ///< Board supplies this pin.
    bool known = false; ///< Last write succeeded.
    bool active = false; ///< Last successful commanded state; use only when known.
    uint64_t changedUs = 0; ///< Supplied time of last successful change.
};
/** Most recent stop-producing assertion of one input. Each flag qualifies its own timestamp. */
struct AppStopEvidence {
    bool edge = false; ///< Debounced assertion or failed input read.
    bool requested = false; ///< Stop request attempted.
    bool tx = false; ///< Owner confirmed a stop frame's transmission.
    bool terminal = false; ///< Request was refused or its retained result reached terminal.
    bool standstill = false; ///< Matching native result reported qualified standstill.
    bool budgetExceeded = false; ///< Qualified standstill exceeded the nonzero configured budget.
    uint64_t edgeUs = 0; ///< First sample of the asserting edge after bouncing ceased.
    uint64_t requestUs = 0; ///< Time request was attempted.
    uint64_t txUs = 0; ///< Earliest positive controller TX report processing time among matching stop frames.
    uint64_t terminalUs = 0; ///< Time of refusal or native terminal observation.
    uint64_t token = 0; ///< Correlated stop identity; zero for refused admission.
};
/** Controller-side GPIO logic. No call submits drive work or clears a fault.
 * The owner dispatches asserted inputs, checks the permit before enable, and waits for brake
 * timing before releasing drive torque or moving. No clock, scheduler or I/O in construction. */
class ApplicationIo {
  public:
    /** Initialize all fitted outputs inactive. No operation can energize a pin after failed setup.
     * @param board Board facts copied on success. @param hooks Platform callbacks.
     * @param nowUs Owner time in monotonic microseconds. @return True after all GPIO setup succeeded.
     * A live module refuses a second initialization without touching any pin. */
    bool begin(const ApplicationIoBoard& board, const AppIoHooks& hooks, uint64_t nowUs) noexcept;
    /** @return Configured pins, logical identities and timing, borrowed for this object's lifetime. */
    const ApplicationIoBoard& board() const noexcept { return board_; }
    /** @param nowUs Owner time, microseconds. @return Bit per newly asserted AppInput; each stop
     * trigger is emitted once until qualified inactive. A failed stop/switch read trips immediately.
     * Poll before owner work, including any outgoing enable. */
    uint8_t sample(uint64_t nowUs) noexcept;
    /** @return True only with an asserted qualified permit, clear button and current raw agreement. */
    bool enablePermitted() const noexcept;
    /** @return True if the button is absent, or its latest raw and qualified states both permit RUN. */
    bool stopButtonClear() const noexcept;
    /** @param id Application logical axis ID. @return Board slot, or -1 for an unmapped axis. */
    int slotForAxis(uint32_t id) const noexcept;
    /** @param active Commanded coil state. @return True for successful explicit relay control.
     * Removing supply first engages both fitted brakes and waits their configured delays. */
    bool setRelay(bool active) noexcept;
    /** @param slot Board axis slot (0/1). @param nowUs Owner time, microseconds.
     * @return True when a fitted brake was commanded engaged. No transmission to any drive. */
    bool engageBrake(unsigned slot, uint64_t nowUs) noexcept;
    /** @param slot Board axis slot. @param currentOperationEnabled Current qualified operation-enabled
     * observation for this exact axis, binding, controller and node epoch, invalidated on change.
     * A fitted motor supply relay must be commanded on.
     * @param nowUs Owner time, microseconds. @return True after explicit brake release output succeeds. */
    bool releaseBrake(unsigned slot, bool currentOperationEnabled, uint64_t nowUs) noexcept;
    /** Engage the brake if fitted and wait for its engagement time before any drive release/disable.
     * @param slot Board axis slot. @param nowUs Owner time, microseconds.
     * @return True if the drive may remove torque. False until engagement delay elapsed. */
    bool beforeDisable(unsigned slot, uint64_t nowUs) noexcept;
    /** @param slot Board axis slot. @param nowUs Owner time, microseconds.
     * @return True for a clear switch path and an absent or fully released brake. */
    bool motionPermitted(unsigned slot, uint64_t nowUs) const noexcept;
    /** @param ready Ready indication. @param moving Observed motion. @param fault Reported fault.
     * @param canHealthy CAN service health. @return All fitted LED writes accepted. */
    bool setLeds(bool ready, bool moving, bool fault, bool canHealthy) noexcept;
    /** @param role Input role. @return Latest input state, empty for an invalid role. */
    AppInputState input(AppInput role) const noexcept;
    /** @param role Output role. @return Latest output command evidence, empty for an invalid role. */
    AppOutputState output(AppOutput role) const noexcept;
    /** @param role Input role. @return Latest assertion's stop evidence, empty for an invalid role. */
    const AppStopEvidence& evidence(AppInput role) const noexcept;
    /** @param role Triggering input. @param token Exact stop token or zero for refusal.
     * @param nowUs Supplied dispatch time; call once for the assertion emitted by sample(). */
    void recordRequest(AppInput role, uint64_t token, uint64_t nowUs) noexcept;
    /** @param role Triggering input. @param token Exact stop token.
     * @param nowUs Confirmed TX time from the owner for the matching effecting frame. */
    void recordTx(AppInput role, uint64_t token, uint64_t nowUs) noexcept;
    /** @param role Triggering input. @param token Exact stop token. @param observedStandstill True
     * only for the matching native stop's qualified standstill. @param nowUs Native terminal time. */
    void recordTerminal(AppInput role, uint64_t token, bool observedStandstill, uint64_t nowUs) noexcept;

  private:
    bool drive(unsigned index, bool active, uint64_t nowUs) noexcept;
    bool clearSwitch(unsigned index) const noexcept;
    ApplicationIoBoard board_;
    AppIoHooks hooks_;
    AppInputState inputs_[6];
    AppOutputState outputs_[7];
    AppStopEvidence evidence_[6];
    bool sampled_[6] = {}, asserted_[6] = {};
    bool initialized_ = false, clockOk_ = false;
    uint64_t nowUs_ = 0;
};
} // namespace MotorControlCANExample
