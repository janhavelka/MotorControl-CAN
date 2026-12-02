/** @file SelectedAxis.h
 * @brief The axis a console application's regular commands and persistence act on (prompt 57).
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "ProbeConsole.h"

namespace MotorControlCANExample {
/** Worker-local EMCY evidence for the axis attached by the Arduino and ESP-IDF examples. */
class SelectedAxisFault {
  public:
    /** Capture the attachment boundary.
     * @param binding Selected axis binding, copied. @param node Its stationary live network snapshot, possibly absent. */
    void attach(const MotorControlCAN::Binding& binding, const MotorControlCAN::CANOPEN::NodeSnapshot* node) noexcept {
        binding_ = binding;
        node_ = node;
        baseline_ = node ? node->emcyCount : 0;
    }
    /** Sample the attached axis even while no download is pending. One newly received zero-code
     * EMCY is a reset indication; multiple EMCYs may include a fault preceding that reset.
     * @param context This observation. @param binding Binding queried by the worker.
     * @return True for an attached axis with missing route evidence or a possible fault. */
    static bool sample(void* context, const MotorControlCAN::Binding& binding) noexcept {
        const auto& self = *static_cast<const SelectedAxisFault*>(context);
        // A confirmed local settings edit advances configuration on this same node. Keep the
        // EMCY baseline from the original attachment across that change.
        MotorControlCAN::Binding attachment = self.binding_;
        attachment.configurationGeneration = binding.configurationGeneration;
        if (!attachment.logicalAxisId || !MotorControlCAN::sameBinding(attachment, binding)) return false;
        const auto* node = self.node_;
        return !node || !MotorControlCAN::sameBinding(node->route.binding, binding) ||
               (node->emcyCount != self.baseline_ &&
                (node->emcyCount != self.baseline_ + 1 || node->emcy.errorCode != 0));
    }
  private:
    MotorControlCAN::Binding binding_;
    const MotorControlCAN::CANOPEN::NodeSnapshot* node_ = nullptr;
    uint32_t baseline_ = 0;
};

/** One runtime table slot of a shipped console: one AxisSession, one ProbeMotion and one
 * ProbeCommissioning over one live target, so that `enable AXIS_ID`, `mode AXIS_ID 1|3|6`,
 * `motor-release AXIS_ID` and `persistence save parameters` reach the library with their own fresh reads
 * (ProbeMotion::startAction, ProbeCommissioning::startPersistence) and no externally set prerequisites.
 *
 * follow() attaches it on the first selection (`useaddr`, `host`): it copies that target, opens the
 * session with the application's declared model and attaches both helpers to the console. Opening a
 * session and attaching send nothing: no read, enable, mode write, release, save, NMT command or retry
 * happens here or on any later selection. Motion registrations remain independent across slots.
 * The selected slot supplies its commissioning and I/O helpers after previous work is released.
 * A checked reboot may retire the session;
 * after acknowledgment an explicit current selection of the same axis can reopen it with stop fences intact. The declared model selects the
 * profile; the commands' own identity reads only confirm it, and a product that differs is refused
 * before any write. Stationary: the helpers borrow its members, so it is never copied or moved, and
 * the application, owner, service store and console outlive it. Serialize with the owner's turns.
 * Its size is dominated by the session; about 60 KB on the host build, estimated and not measured on a
 * board, of which 1408 bytes are the axis's measured record slots (AxisRecords, prompt 58), held in RAM
 * only and empty after every restart. An application that cannot place it attaches nothing: the console then refuses those commands at
 * once with `axis_id_of_an_attached_axis_required` (persistence with its prerequisite reason), never admits
 * them and transmits nothing.
 */
class SelectedAxis {
  public:
    /** Borrow the stationary graph; construction opens nothing and sends nothing.
     * @param app The console's application. @param owner Its sole owner.
     * @param services That owner's service store. @param console The console to attach to.
     * @param model The application's declared model, applied when the session opens. */
    SelectedAxis(ProbeApp& app, MotorControlCANOwner::CanBusOwner& owner,
                 MotorControlCAN::CANOPEN::SdoClient& services, ProbeConsole& console,
                 MotorControlCAN::LICHUAN_C::SettingsModel model) noexcept
        : app_(app), console_(console), model_(model), session_(owner),
          motion_(app, owner, session_, live_, axis_, reference_),
          commissioning_(owner, services, session_, live_),
          driveIo_(app, owner, services, session_, live_, axis_, reference_) {
        motion_.attachRecords(records_);
    }
    SelectedAxis(const SelectedAxis&) = delete;            ///< The helpers borrow the members.
    SelectedAxis& operator=(const SelectedAxis&) = delete; ///< The helpers borrow the members.
    /** Attach on the first selection with a nonzero logical axis ID; nothing before it, nothing again.
     * @param nowUs Supplied nondecreasing microseconds, at least owner time.
     * @return True once attached (now or earlier); false while nothing is selected, or when the session
     * cannot open (capacity, a stale target) or the console refuses the motion attachment, each retried
     * only by the application's next call. */
    bool follow(uint64_t nowUs) noexcept {
        const MotorControlCAN::LICHUAN_C::ReadTarget* selected = app_.selected();
        if (!selected || !selected->channel.binding.logicalAxisId)
            return false;
        if (attached_ && session_.isOpen())
            return MotorControlCAN::sameBinding(selected->channel.binding, live_.channel.binding) &&
                   selected->nodeGeneration == live_.nodeGeneration &&
                   console_.selectAxisServices(&commissioning_, &driveIo_);
        if (attached_ && (!MotorControlCAN::sameBinding(selected->channel.binding, live_.channel.binding) ||
                          !console_.startupMotionAllowed(selected->channel.binding) || motion_.retained()))
            return false;
        if (!session_.isOpen()) {
            live_ = *selected;
            axis_ = MotorControlCAN::AxisConfig();
            reference_ = MotorControlCAN::AxisReference();
            axis_.binding = live_.channel.binding;
            if (const auto* settings = console_.startupAxisSettings(axis_.binding)) {
                axis_.units = settings->units;
                axis_.nativeMinimum = settings->minimumSteps;
                axis_.nativeMaximum = settings->maximumSteps;
                if (!MotorControlCAN::validateAxisConfig(axis_)) return false;
            }
            if (app_.openAxis(session_, live_, model_, nowUs) != &session_)
                return false;
        }
        // Reopening the existing session preserves its stop fences and the console's
        // registered motion helper. The operator still has to request an explicit enable.
        if (!attached_ && !console_.attachMotion(motion_))
            return false;
        attached_ = true;
        return console_.selectAxisServices(&commissioning_, &driveIo_);
    }
    /** @return True when all helper-owned effects/results on this slot are settled and released. */
    bool idleForEdit() noexcept {
        using MotorControlCAN::LICHUAN_C::StopKind;
        return !motion_.retained() && !motion_.stopRetained(StopKind::HALT) &&
            !motion_.stopRetained(StopKind::QUICK_STOP) && !commissioning_.retained() &&
            (!driveIo_.settings() || !driveIo_.settings()->retained());
    }
    /** After structural table retirement, drop borrowed console/app registrations before destruction.
     * @return True when the caller can release this storage. Sends nothing. */
    bool retire() noexcept {
        if (session_.isOpen() || !idleForEdit() || !console_.forgetAxisServices(driveIo_)) return false;
        if (attached_ && !console_.detachMotion(live_.channel.binding.logicalAxisId)) return false;
        attached_ = false;
        return app_.forgetClosedAxis(session_);
    }
    /** @return True when a first attachment or an explicitly reselected retired session needs follow(). */
    bool needsFollow() const noexcept { return !attached_ || !session_.isOpen(); }
    /** @return True once follow() attached both helpers. */
    bool attached() const noexcept { return attached_; }
    /** @param sequence Actual reservation. @param transfer Exact borrowed pending download.
     * @return True for a download of the motion helper's work, or of the commissioning helper's held
     * operation on this session: route it to preflight and never fall through to another check. */
    bool ownsDownload(MotorControlCANOwner::SequenceId sequence,
                      const MotorControlCAN::CANOPEN::SdoTransfer& transfer) const noexcept {
        return attached_ && (motion_.ownsDownload(sequence, transfer) || driveIo_.ownsDownload(sequence, transfer) ||
                             (commissioning_.retained() && transfer.operation == commissioning_.heldOperation() &&
                              session_.ownsDownload(sequence, transfer)));
    }
    /** The owner handoff check of an owned download, inside the owner's beforeTransmit.
     * @param sequence Actual reservation. @param transfer Exact borrowed pending download.
     * @param nowUs Owner processing time. @param driveFault The application's actual unhandled or
     * maybe-fault decision for this axis, which refuses the motion helper's downloads.
     * @return ProbeMotion::preflight or ProbeCommissioning::preflight; false for anything else. */
    bool preflight(MotorControlCANOwner::SequenceId sequence, const MotorControlCAN::CANOPEN::SdoTransfer& transfer,
                   uint64_t nowUs, bool driveFault) noexcept {
        if (!attached_)
            return false;
        if (motion_.ownsDownload(sequence, transfer))
            return motion_.preflight(sequence, transfer, nowUs, driveFault);
        if (driveIo_.ownsDownload(sequence, transfer))
            return !driveFault && driveIo_.productCurrent(nowUs) &&
                   driveIo_.settings()->preflight(sequence, transfer, nowUs);
        if (const auto* persistence = commissioning_.persistence()) {
            if (!app_.checkDeclaredProduct(live_, persistence->before.identity, nowUs, persistence->maximumAgeUs)) return false;
        } else {
            const auto* communication = commissioning_.communication();
            const auto* node = commissioning_.nodeSetting();
            const auto* pdo = commissioning_.pdo();
            const auto* rpdo = commissioning_.rpdo();
            const uint64_t age = communication ? communication->maximumAgeUs : node ? node->maximumAgeUs :
                                 pdo ? pdo->maximumAgeUs : rpdo ? rpdo->maximumAgeUs : 0;
            // A multi-download configuration withdraws its future readback epoch on its first
            // write. Every remaining download still targets the originally reserved wire route.
            MotorControlCAN::LICHUAN_C::ReadTarget submitted = live_;
            submitted.channel = transfer.channel;
            if (!age || !app_.requireDeclaredProduct(submitted, nowUs, age)) return false;
        }
        return commissioning_.preflight(sequence, transfer, nowUs);
    }
    /** @return The live target the helpers act on; meaningful once attached(). */
    const MotorControlCAN::LICHUAN_C::ReadTarget& target() const noexcept { return live_; }
    /** @return The attached motion helper, for an application's own inspection. */
    const ProbeMotion& motion() const noexcept { return motion_; }
    /** @return The motion helper, for this axis's measured records (ProbeMotion::loadRecord, useRecord,
     * showRecord, dropRecord; prompt 58). Motion commands go through the console. */
    ProbeMotion& motion() noexcept { return motion_; }
    /** @return The attached commissioning helper, for an application's own inspection. */
    const ProbeCommissioning& commissioning() const noexcept { return commissioning_; }
    /** @return Allocated commissioning and DI evidence bytes for the per-node memory report. */
    size_t evidenceBytes() const noexcept { return sizeof commissioning_ + driveIo_.allocatedBytes(); }
    /** @return Additional independent workspace bytes beyond this composite axis allocation. */
    size_t driveIoWorkspaceBytes() const noexcept { return driveIo_.allocatedBytes(); }

  private:
    ProbeApp& app_;
    ProbeConsole& console_;
    MotorControlCAN::LICHUAN_C::SettingsModel model_;
    MotorControlCAN::LICHUAN_C::ReadTarget live_;
    MotorControlCAN::AxisConfig axis_;
    MotorControlCAN::AxisReference reference_;
    AxisRecords records_; // This axis's record slots, RAM only (ProbeMotion::attachRecords).
    AxisSession session_;
    ProbeMotion motion_;
    ProbeCommissioning commissioning_;
    DriveIo driveIo_;
    bool attached_ = false;
};
} // namespace MotorControlCANExample
