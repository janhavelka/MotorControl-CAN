/** @file LichuanAxisProfile.h
 * @brief Lichuan operation table for an application-owned axis and CAN owner.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "LichuanAxisSession.h"
#include <MotorControlCAN/AxisSession.h>

namespace MotorControlCANOwner {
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
 * A stop withdraws further uploads while an admitted upload settles through the owner. */
class LichuanAxisProfile {
  public:
    /** @param native Open Lichuan session on the sole CAN owner, borrowed throughout.
     * @param inputs Application-selected facts, borrowed throughout. */
    LichuanAxisProfile(LichuanAxisSession& native, const LichuanAxisInputs& inputs) noexcept
        : native_(native), inputs_(inputs) {}
    LichuanAxisProfile(const LichuanAxisProfile&) = delete; ///< One service owner for pending read work.
    LichuanAxisProfile& operator=(const LichuanAxisProfile&) = delete; ///< Stationary borrowed storage.
    /** @return The statically linked Lichuan dispatch table. */
    static const MotorControlCAN::AxisProfileTable& table() noexcept;

  private:
    LichuanAxisSession& native_;
    const LichuanAxisInputs& inputs_;
    MotorControlCAN::LICHUAN_C::ReadContext* read_ = nullptr;
    uint64_t readAgeUs_ = 0;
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
