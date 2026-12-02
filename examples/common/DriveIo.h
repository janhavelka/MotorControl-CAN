/** @file DriveIo.h
 * @brief Upper-firmware example for explicit volatile inputs on one selected Lichuan drive.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "ProbeApp.h"
#include "ProbeSettings.h"

namespace MotorControlCANExample {
/** Sample through the sole owner, retain both sample times, then edit one terminal.
 * Construction sends nothing. The first explicit sample allocates the bounded workspace once.
 * The application owns this stationary helper and serializes it with its CAN worker.
 */
class DriveIo {
  public:
    /** @param nowUs Owner time. @return Matching current product within the DI configuration age policy. */
    bool productCurrent(uint64_t nowUs) const noexcept;
    /** @return Additional live heap bytes owned by this slot's sampled configuration and state. */
    size_t allocatedBytes() const noexcept;
    /** Borrow the selected axis's stationary resources. All must outlive this helper.
     * @param app Shared application. @param owner Its sole CAN owner.
     * @param services Owner's SDO store. @param session Registered axis session.
     * @param target Live target and configuration epoch. @param axis Live coordinate configuration.
     * @param reference Its current coordinate evidence. */
    DriveIo(ProbeApp& app, CanBusOwner& owner, MotorControlCAN::CANOPEN::SdoClient& services,
            AxisSession& session, MotorControlCAN::LICHUAN_C::ReadTarget& target,
            MotorControlCAN::AxisConfig& axis, MotorControlCAN::AxisReference& reference) noexcept;
    ~DriveIo(); ///< Release the application workspace at shutdown after all work settles.
    DriveIo(const DriveIo&) = delete; ///< Borrows stationary storage.
    DriveIo& operator=(const DriveIo&) = delete; ///< Cannot move an active attachment.

    /** Start one explicit input configuration or STATUS + MONITORS acquisition on the current
     * open reservation. now and deadline are absolute supplied microseconds. An accepted sample
     * invalidates its previous copy immediately. The ordinary console drives and reports the read.
     * @param configuration True selects 2400 input configuration, false selects the state blocks.
     * @param now Current supplied time. @param deadline Exclusive cutoff. @param options Per-service timing.
     * @return Immediate preparation status. A failed preparation admits no work. */
    MotorControlCAN::Status sample(bool configuration, uint64_t now, uint64_t deadline,
                                  const MotorControlCAN::LICHUAN_C::ReadOptions& options) noexcept;
    /** Copy one complete sample before its console result is released. The stored read keeps its
     * original provenance. A partial or superseded read leaves the sample unavailable.
     * @param operation Exact acquired read identity. @return True only for a matching completed sample. */
    bool capture(uint32_t operation) noexcept;
    /** Explicitly assign one unused/user terminal to origin, a limit or a stop. A matching existing
     * assignment can retain its original polarity. Age caps are 30 s on the configuration and 1 s on
     * the stationary report. The native settings context checks the reservation and full readback.
     * @param input Terminal DI0..6. @param function One of 1, 2, 3, 5 or 6.
     * @param inverted Zero for documented default polarity, one for reversed.
     * @param now Supplied microseconds. @param deadline Exclusive cutoff in the same clock.
     * @return Immediate admission status. Inspect the retained settings terminal for later effects. */
    MotorControlCAN::Status assign(uint32_t input, uint32_t function, uint32_t inverted,
                                  uint64_t now, uint64_t deadline) noexcept;
    /** @return The bridge once sampled, or null before allocation. Borrowed until destruction. */
    ProbeSettings* settings() noexcept;
    /** Follow a successful change once, after matching register readback. This is local binding
     * bookkeeping. Withdraw stale position/reference evidence. No enable, clear or save is sent.
     * @param now Current supplied microseconds. @return Local binding reconciliation status. */
    MotorControlCAN::Status finish(uint64_t now) noexcept;
    /** @param sequence Actual reservation. @param transfer Borrowed proposed download.
     * @return True only for the retained assignment's exact pending download. */
    bool ownsDownload(MotorControlCANOwner::SequenceId sequence,
                      const MotorControlCAN::CANOPEN::SdoTransfer& transfer) const noexcept;
    /** @param app Expected application. @param owner Expected sole owner.
     * @return True only for this exact application and owner. */
    bool uses(const ProbeApp& app, const CanBusOwner& owner) const noexcept {
        return &app == &app_ && &owner == &owner_;
    }

  private:
    struct Workspace;
    ProbeApp& app_;
    CanBusOwner& owner_;
    MotorControlCAN::CANOPEN::SdoClient& services_;
    AxisSession& session_;
    MotorControlCAN::LICHUAN_C::ReadTarget& target_;
    MotorControlCAN::AxisConfig& axis_;
    MotorControlCAN::AxisReference& reference_;
    Workspace* work_ = nullptr;
};
} // namespace MotorControlCANExample
