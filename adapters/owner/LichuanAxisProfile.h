/** @file LichuanAxisProfile.h
 * @brief Lichuan operation table for an application-owned axis and CAN owner.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "LichuanAxisSession.h"
#include <MotorControlCAN/AxisSession.h>

namespace MotorControlCANOwner {
/** Signed physical quantity per native feedback unit. Its bounded factors keep
 * every product with a signed 32-bit drive report exactly representable. */
struct LichuanFeedbackFactor {
    int32_t numerator = 0; ///< Signed nonzero scale numerator, including polarity.
    uint32_t denominator = 0; ///< Positive exact denominator.
};
/** Application-qualified physical scales for this binding, configuration and drive boot.
 * The retained measurement must establish both scales independently of command settings.
 * Position is relative to the drive's reported zero. */
struct LichuanFeedbackCalibration {
    MotorControlCAN::Binding binding; ///< Exact logical axis, endpoint and configuration generations.
    MotorControlCAN::Generation nodeGeneration = 0; ///< Node generation of the qualification.
    uint32_t record = 0; ///< Nonzero identity of the application's qualification record.
    uint64_t qualifiedUs = 0; ///< Earliest valid monotonic time, inclusive.
    uint64_t expiresUs = 0; ///< Future exclusive cutoff for acquisition and publication.
    LichuanFeedbackFactor motorTurnsPerPositionUnit; ///< Motor turns per signed 6064 unit.
    LichuanFeedbackFactor motorTurnsPerSecondPerRateUnit; ///< Motor turns/second per signed 606C unit.
};
/** Selected Lichuan facts for the next preparation. A null required input refuses
 * that operation. The application can replace pointers between calls. The native
 * session keeps its documented axis, reference and settings borrows until terminal.
 * Selecting these facts never changes a drive or obtains evidence. */
struct LichuanAxisInputs {
    const MotorControlCAN::LICHUAN_C::ReadContext* state = nullptr; ///< Native admission report.
    const MotorControlCAN::LICHUAN_C::IdentityObservation* identity = nullptr; ///< Current identity.
    const MotorControlCAN::LICHUAN_C::ActionOptions* actionOptions = nullptr; ///< Action budgets.
    const MotorControlCAN::LICHUAN_C::EnableEvidence* enable = nullptr; ///< Explicit enable gate.
    const MotorControlCAN::LICHUAN_C::ReleaseExperiment* release = nullptr; ///< Optional release experiment.
    const MotorControlCAN::LICHUAN_C::ControlObservation* loop = nullptr; ///< Release loop evidence, if needed.
    MotorControlCAN::AxisConfig* axis = nullptr; ///< Stationary coordinate configuration.
    MotorControlCAN::AxisReference* reference = nullptr; ///< Stationary witness. Required for relative, angle and home.
    const MotorControlCAN::LICHUAN_C::MoveEvidence* move = nullptr; ///< Measured move scope.
    const MotorControlCAN::LICHUAN_C::MoveOptions* moveOptions = nullptr; ///< Move service and observation budgets.
    const MotorControlCAN::LICHUAN_C::MoveProfile* moveProfile = nullptr; ///< Native position setup.
    const MotorControlCAN::LICHUAN_C::DriverContext* stored = nullptr; ///< Retained stored parameter read, if selected.
    const MotorControlCAN::LICHUAN_C::VelocityEvidence* velocity = nullptr; ///< Velocity qualification.
    const MotorControlCAN::LICHUAN_C::VelocityOptions* velocityOptions = nullptr; ///< Finite-run budgets and stop.
    const MotorControlCAN::LICHUAN_C::VelocityProfile* velocityProfile = nullptr; ///< Native ramp policy.
    const MotorControlCAN::LICHUAN_C::HomeEvidence* home = nullptr; ///< Qualified homing scope.
    const MotorControlCAN::LICHUAN_C::HomeOptions* homeOptions = nullptr; ///< Homing budgets.
    const MotorControlCAN::LICHUAN_C::HomeRequest* homeParameters = nullptr; ///< Supplies native method, ramp and offset.
    const MotorControlCAN::LICHUAN_C::DriverContext* inputs = nullptr; ///< Input assignments read for homing.
    const MotorControlCAN::LICHUAN_C::DriverContext* driver = nullptr; ///< Driver configuration read for homing.
    const LichuanStopPolicy* stop = nullptr; ///< Native stop policy including fallback deadline.
    MotorControlCAN::LICHUAN_C::ReadContext* readStorage = nullptr; ///< Exclusive storage for common typed acquisitions.
    const MotorControlCAN::LICHUAN_C::ReadOptions* readOptions = nullptr; ///< Read queue and response budgets.
    const LichuanFeedbackCalibration* feedbackCalibration = nullptr; ///< Required only for common feedback acquisition.
    uint64_t maximumReadAgeUs = 0; ///< Inclusive age cap for the earliest read field, in microseconds.
};

/** Stationary profile instance. The sole bus owner is serviced by the application.
 * Service this instance after the owner and route its pending downloads through
 * the native session's preflight. Keep the current read storage alive until the
 * next accepted read or destruction. While a read is active this instance owns
 * its ordinary operation and consumes its terminal. Route other preparations and
 * stops through this instance. Finish pending work before destruction.
 * A result borrows its native context until that slot is reused. For a typed
 * acquisition, ACKNOWLEDGED covers all selected uploads, REJECTED records a
 * checked abort and UNKNOWN covers a partial or possibly transmitted acquisition.
 * Feedback preparation copies the full calibration record and limits acquisition
 * to the earlier of the requested deadline and the calibration expiry. Publication
 * requires both the acquisition and calibration to remain current.
 * A supported stop withdraws further ordinary work even when missing stop inputs
 * prevent stop admission. An admitted upload settles through the owner. */
class LichuanAxisProfile {
  public:
    /** @param native Open Lichuan session on the sole CAN owner, borrowed throughout.
     * @param inputs Application-selected facts, borrowed throughout. */
    LichuanAxisProfile(LichuanAxisSession& native, const LichuanAxisInputs& inputs) noexcept
        : native_(native), inputs_(inputs) {}
    LichuanAxisProfile(LichuanAxisSession&, const LichuanAxisInputs&&) = delete; ///< Inputs must outlive the binding.
    LichuanAxisProfile(const LichuanAxisProfile&) = delete; ///< One service owner for pending read work.
    LichuanAxisProfile& operator=(const LichuanAxisProfile&) = delete; ///< Stationary borrowed storage.
    /** @return The statically linked Lichuan dispatch table. */
    static const MotorControlCAN::AxisProfileTable& table() noexcept;
    /** Inspect the calibration used for one retained feedback read, including after
     * expiry. This historical record does not establish current feedback validity.
     * @param operationId Identity returned by inspecting READ_FEEDBACK.
     * @return Borrowed record until the next accepted read or destruction, or null
     * when the requested feedback operation is absent or has been replaced. */
    const LichuanFeedbackCalibration* feedbackCalibration(uint32_t operationId) const noexcept;

  private:
    LichuanAxisSession& native_;
    const LichuanAxisInputs& inputs_;
    MotorControlCAN::LICHUAN_C::ReadContext* read_ = nullptr;
    uint64_t readAgeUs_ = 0;
    LichuanFeedbackCalibration readCalibration_;
    bool readPending_ = false;
    bool withdrawRead_ = false;
    uint32_t stopIds_[2] = {};
    MotorControlCAN::Status prepare(const MotorControlCAN::AxisInvocation& call) noexcept;
    MotorControlCAN::Status startRead(const MotorControlCAN::AxisInvocation& call) noexcept;
    void service(uint64_t nowUs) noexcept;
    MotorControlCAN::Status inspect(MotorControlCAN::AxisOperation op, MotorControlCAN::AxisOperationResult& result) const noexcept;
    MotorControlCAN::Status block(MotorControlCAN::LICHUAN_C::StateBlock selected,
                                  MotorControlCAN::LICHUAN_C::StateObservation& observation) const noexcept;
};
} // namespace MotorControlCANOwner
