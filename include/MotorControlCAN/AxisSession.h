/** @file AxisSession.h
 * @brief Common axis operations over a statically selected, caller-owned profile.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <MotorControlCAN/MoveOperation.h>
#include <MotorControlCAN/VelocityOperation.h>
#include <type_traits>

namespace MotorControlCAN {
/** Semantic mode selection. Native mode encodings belong to the profile. */
enum class AxisMode : uint8_t {
    UNKNOWN,  ///< An observed native mode has no common interpretation.
    POSITION, ///< Profile position.
    VELOCITY, ///< Profile velocity.
    HOMING    ///< Qualified homing method.
};
/** Distinct explicit requests. Each profile documents its supported stop effects. */
enum class AxisStopKind : uint8_t {
    HALT,      ///< Request the selected profile's controlled halt.
    QUICK_STOP ///< Request its quick stop.
};
/** Operation selected by a typed call. An axis may support any subset. */
enum class AxisOperation : uint8_t {
    ENABLE,          ///< Enable under the profile's current evidence.
    RELEASE,         ///< Release the drive.
    SELECT_POSITION, ///< Select position mode.
    SELECT_VELOCITY, ///< Select velocity mode.
    SELECT_HOMING,   ///< Select homing mode.
    MOVE_ABSOLUTE,   ///< Finite absolute move.
    MOVE_RELATIVE,   ///< Finite relative move.
    MOVE_ANGLE,      ///< Wrapped absolute angle with explicit path.
    VELOCITY,        ///< Finite velocity run.
    HOME,            ///< Home with the qualified method.
    HALT,            ///< Controlled halt.
    QUICK_STOP,      ///< Quick stop.
    READ_FEEDBACK,   ///< Read actual position and velocity.
    READ_MODE        ///< Read the current mode.
};
/** Homing rates in exact engineering units. The selected profile supplies the method,
 * input wiring, ramp, offset and evidence for establishment of a reference. */
struct AxisHomeRequest {
    VelocityRequest searchSpeed; ///< Search rate including frame, unit and rounding.
    VelocityRequest creepSpeed;  ///< Approach rate with its own conversion policy.
};
/** Exact motor-shaft feedback. The profile qualifies each reported scale and direction.
 * The native read context retains the original measurements and their acquisition times. */
struct AxisFeedback {
    Rational actualPosition; ///< Motor turns relative to the drive's feedback zero.
    Rational actualVelocity; ///< Signed motor turns per second, in the same physical direction.
};
/** Type-checked, read-only view of evidence owned by the selected profile. Copying
 * this view does not extend the native result's lifetime. Inspect or copy the typed
 * record before replacing or retiring that operation. */
class AxisNativeEvidence {
  public:
    /** Borrow a stationary record until its owner replaces it.
     * @tparam T Concrete native evidence type. @param record Retained profile storage.
     */
    template <class T> void set(const T& record) noexcept {
        address_ = &record;
        type_ = typeKey<T>();
    }
    /** Temporary records cannot outlive this call. */
    template <class T> void set(const T&&) = delete;
    /** Inspect a retained native record.
     * @tparam T Expected native type. @return Null for empty evidence or a different type.
     */
    template <class T> const T* get() const noexcept {
        return type_ == typeKey<T>() ? static_cast<const T*>(address_) : nullptr;
    }
  private:
    template <class T> static const void* typeKey() noexcept {
        static const char key = 0;
        return &key;
    }
    const void* address_ = nullptr;
    const void* type_ = nullptr;
};
/** Snapshot of operation progress. The profile defines the exact qualifying observation. */
struct AxisOperationResult {
    uint32_t operationId = 0; ///< Profile's local identity, meaningful within its binding.
    ActionState state = ActionState::EMPTY; ///< Local lifecycle.
    ActionOutcome outcome = ActionOutcome::NONE; ///< Terminal reason or NONE.
    ActionExecution execution = ActionExecution::NOT_TRANSMITTED; ///< Command execution evidence.
    ActionCompletion completion = ActionCompletion::NOT_OBSERVED; ///< Controller observation.
    AxisNativeEvidence native; ///< Borrowed original record including uncertainty and native errors.
};
/** Borrowed arguments delivered only to the selected adapter during preparation.
 * Exactly the payload required by operation is supplied. No pointer here grants later ownership. */
struct AxisInvocation {
    AxisOperation operation; ///< Selected typed entry point.
    const MoveRequest* move; ///< Non-null only for absolute, relative and wrapped moves.
    const FiniteVelocityRequest* velocity; ///< Non-null only for finite velocity.
    const AxisHomeRequest* home; ///< Non-null only for homing.
    uint64_t deadlineUs; ///< Exclusive cutoff in microseconds for this sequence. See prepareStop for fallback.
    uint64_t nowUs; ///< Caller-supplied monotonic processing time in microseconds.
};
/** Static table for one profile type. Each callback receives the same stationary instance.
 * All six callbacks must be present and must not throw. supports checks operation availability without modifying the profile or owner. prepare
 * applies live prerequisites and all native admission checks. service advances this one
 * axis after the owner's turn. Getters publish complete outputs only on success. */
struct AxisProfileTable {
    Status (*supports)(const void*, AxisOperation); ///< Pure check with an operation-specific refusal.
    Status (*prepare)(void*, const AxisInvocation&); ///< Translate intent and prepare native work.
    void (*service)(void*, uint64_t); ///< Advance native work at supplied monotonic microseconds.
    Status (*inspect)(const void*, AxisOperation, AxisOperationResult&); ///< Inspect the specified retained context.
    Status (*getFeedback)(const void*, AxisFeedback&); ///< Checked feedback getter.
    Status (*getMode)(const void*, AxisMode&); ///< Checked observed mode getter.
};
/** View of one statically selected axis and its caller-owned context. Construction performs
 * no discovery, reservation or device action. One cooperative owner dispatches the bus.
 * The profile keeps each operation's native storage, timing, cancellation and preflight rules. */
class AxisSession {
  public:
    /** Bind an existing profile. The instance and its immutable table outlive this view.
     * @tparam Profile Type providing table() for callbacks on Profile.
     * @param profile Stationary caller-owned profile, bound to one axis and owner.
     */
    template <class Profile, class = decltype(Profile::table())>
    explicit AxisSession(Profile& profile) noexcept
        : profile_(&profile), table_(Profile::table()) {
        static_assert(std::is_same<decltype(Profile::table()), const AxisProfileTable&>::value,
                      "Profile::table() must return a reference to the immutable profile table");
    }
    /** Check the selected axis's declared support without admitting work.
     * @param operation Requested capability. @return Local status with refusal reason.
     */
    Status supports(AxisOperation operation) const noexcept;
    /** Start the selected profile's explicit enable sequence.
     * @param deadlineUs Exclusive processing cutoff in microseconds.
     * @param nowUs Supplied monotonic processing time in microseconds.
     * @return Local preparation status including the profile's refusal reason.
     */
    Status prepareEnable(uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Request electrical release. Completion does not establish standstill.
     * @param deadlineUs Exclusive processing cutoff in microseconds.
     * @param nowUs Supplied monotonic processing time in microseconds.
     * @return Local preparation status including the profile's refusal reason.
     */
    Status prepareRelease(uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Prepare an absolute position and positive profile speed.
     * @param request Exact engineering intent, borrowed for this call.
     * @param deadlineUs Exclusive processing cutoff in microseconds.
     * @param nowUs Supplied monotonic processing time in microseconds.
     * @return Local preparation status including the profile's refusal reason.
     */
    Status prepareMoveAbsolute(const MoveRequest& request, uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Prepare a displacement under the profile's evidenced relative basis.
     * @param request Exact engineering intent, borrowed for this call.
     * @param deadlineUs Exclusive processing cutoff in microseconds.
     * @param nowUs Supplied monotonic processing time in microseconds.
     * @return Local preparation status including the profile's refusal reason.
     */
    Status prepareMoveRelative(const MoveRequest& request, uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Prepare a wrapped target with the request's path and tie policy.
     * @param request Exact engineering intent, borrowed for this call.
     * @param deadlineUs Exclusive processing cutoff in microseconds.
     * @param nowUs Supplied monotonic processing time in microseconds.
     * @return Local preparation status including the profile's refusal reason.
     */
    Status prepareMoveAngle(const MoveRequest& request, uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Prepare a bounded velocity run, including the profile's stop contract.
     * @param request Exact engineering intent, borrowed for this call.
     * @param deadlineUs Exclusive processing cutoff in microseconds.
     * @param nowUs Supplied monotonic processing time in microseconds.
     * @return Local preparation status including the profile's refusal reason.
     */
    Status prepareVelocity(const FiniteVelocityRequest& request, uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Prepare homing under the profile's qualified method, offset and ramp.
     * @param request Exact engineering intent, borrowed for this call.
     * @param deadlineUs Exclusive processing cutoff in microseconds.
     * @param nowUs Supplied monotonic processing time in microseconds.
     * @return Local preparation status including the profile's refusal reason.
     */
    Status prepareHome(const AxisHomeRequest& request, uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Request a controller position and velocity observation.
     * @param deadlineUs Exclusive processing cutoff in microseconds.
     * @param nowUs Supplied monotonic processing time in microseconds.
     * @return Local preparation status including the profile's refusal reason.
     */
    Status prepareReadFeedback(uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Request a fresh observation of the selected operating mode.
     * @param deadlineUs Exclusive processing cutoff in microseconds.
     * @param nowUs Supplied monotonic processing time in microseconds.
     * @return Local preparation status including the profile's refusal reason.
     */
    Status prepareReadMode(uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Select an explicitly supported operating mode.
     * @param mode Requested mode. @param deadlineUs Exclusive cutoff in microseconds.
     * @param nowUs Supplied processing time in microseconds. @return Local preparation status.
     */
    Status prepareModeSelect(AxisMode mode, uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Request the chosen stop. A supported native stop can withdraw active motion even
     * when its evidence later refuses the stop. Unsupported stop kinds never reach the profile's preparation.
     * A profile can use a separately authorized fallback with its own cutoff (LichuanStopPolicy).
     * @param kind Requested stop. @param deadlineUs Exclusive cutoff for the requested sequence in microseconds.
     * @param nowUs Supplied processing time in microseconds. @return Local preparation status.
     */
    Status prepareStop(AxisStopKind kind, uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Advance after the shared owner dispatches. @param nowUs Monotonic processing time in microseconds. */
    void service(uint64_t nowUs) noexcept { table_.service(profile_, nowUs); }
    /** Inspect a particular operation, including interrupted motion independently of a stop.
     * @param operation Operation to inspect. @param[out] output Unchanged on refusal.
     * @return Local access status. A successful inspection can describe a failed operation.
     */
    Status inspect(AxisOperation operation, AxisOperationResult& output) const noexcept;
    /** Copy checked feedback of the selected axis.
     * @param[out] output Unchanged on refusal. @return Local access/freshness status.
     */
    Status getFeedback(AxisFeedback& output) const noexcept;
    /** Copy checked mode of the selected axis.
     * @param[out] output Unchanged on refusal. @return Local access/freshness status.
     */
    Status getMode(AxisMode& output) const noexcept;

  private:
    Status start(const AxisInvocation& request) noexcept;
    void* profile_;
    const AxisProfileTable& table_;
};
} // namespace MotorControlCAN
