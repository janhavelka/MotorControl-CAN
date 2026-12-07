/** @file SupervisedTransfer.h
 * @brief Bounded application retry evidence and ordinary/marker probe on one owner route.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "NodeSupervisor.h"
#include "LichuanAxisSession.h"
#include <MotorControlCAN/profiles/lichuan_c/Reads.h>

namespace MotorControlCANExample {
using MotorControlCANOwner::CanBusOwner;
class ProbeApp;
/** Immutable evidence of one admitted attempt. Identifiers are owner tickets, never wire tags. */
struct TransferAttempt {
    MotorControlCANOwner::RequestId id; ///< Actual retained owner ticket.
    MotorControlCANOwner::RequestId repeatOf; ///< Preceding attempt of this field, empty on the original.
    uint64_t completedUs = 0; ///< Processing timestamp; valid when settled.
    uint16_t index = 0; ///< Object index.
    uint8_t subindex = 0; ///< Object subindex.
    MotorControlCAN::CANOPEN::SdoReadEffect effect = MotorControlCAN::CANOPEN::SdoReadEffect::UNQUALIFIED; ///< Frozen native effect.
    MotorControlCAN::CANOPEN::SdoOutcome outcome = MotorControlCAN::CANOPEN::SdoOutcome::TRANSPORT_ERROR; ///< Meaningful when settled.
    MotorControlCANOwner::EvidenceClass evidence = MotorControlCANOwner::EvidenceClass::LOCAL_END; ///< Actual attempt classification.
    bool settled = false; ///< Native terminal copied.
    bool possible = false; ///< Device-changing effects possible.
    bool uncertain = false; ///< Native operation left effects uncertain.
    bool transmissionPossible = false; ///< The request might have reached the controller.
    bool acceptedCorrelation = false; ///< Reply provenance depends on accepted reuse premises.
    bool abortKnown = false; ///< Native abortCode is present.
    uint32_t abortCode = 0; ///< Actual unsigned server/client abort when known.
};
/** Latest supervised operation, retained through completion until another operation begins. */
struct TransferReport {
    TransferAttempt attempts[4]; ///< Failed original (or first attempt) and up to three actual repeats.
    uint64_t deadlineUs = 0; ///< Original exclusive operation cutoff.
    MotorControlCAN::RetryClass retryClass = MotorControlCAN::RetryClass::NOT_REPEATABLE; ///< Whole native operation class.
    uint8_t count = 0; ///< Populated attempt entries.
    bool exhausted = false; ///< Repeat count or immutable deadline exhausted.
    bool permitted = false; ///< A named per-object decision contributed to the read classification.
    bool probe = false; ///< Scheduled presence probe (NodeSupervisor::probeDue).
    bool marker = false; ///< The probe used the configured P55 drain marker.
    bool readbackKnown = false; ///< A separate upload supplied the setting's value.
    bool readbackMatched = false; ///< Checked setting comparison, valid when readbackKnown.
    uint32_t readbackRaw = 0; ///< Actual little-endian scalar when readbackKnown.
    MotorControlCANOwner::RequestId readbackId; ///< Separately admitted read of an uncertain setting.
    bool readbackUnavailable = false; ///< Confirmation was precluded by node availability.
};
/** Sole-worker object shared by the read, commissioning and presence-probe paths for one binding. */
class SupervisedTransfer {
  public:
    /** @param app Owner-task application. A probe can borrow its idle axis reservation. */
    void attachApplication(ProbeApp& app) noexcept { app_ = &app; }
    /** @return Current retained evidence. */
    const TransferReport& report() const noexcept { return report_; }
    /** @return True while an admitted operation owns the row. */
    bool busy() const noexcept { return active_ || readbackPending_; }
    /** Open accounting for one admitted logical operation. No I/O.
     * @param supervisor Current application policy. @param slot Its exact row.
     * @param kind Whole operation's reviewed class. @param deadlineUs Immutable cutoff.
     * @param nowUs Actual admission.
     * @return True when the row was acquired. */
    bool begin(NodeSupervisor& supervisor, unsigned slot, MotorControlCAN::RetryClass kind,
               uint64_t deadlineUs, uint64_t nowUs) noexcept;
    /** Derive the whole read class from its prepared profile context and exact application
     * decision records. Permissions are borrowed unchanged until finish; they do not
     * replace a native one-use acquisition grant or qualify effects.
     * @param supervisor Current application policy. @param slot Its row. @param read Prepared read.
     * @param permissions Stationary application decisions, null for none. @param count Number of records.
     * @param nowUs Owner time. @return True when the validated operation acquired the row. */
    bool beginRead(NodeSupervisor& supervisor, unsigned slot, const MotorControlCAN::LICHUAN_C::ReadContext& read,
                   const MotorControlCAN::LICHUAN_C::RepeatPermission* permissions, size_t count, uint64_t nowUs) noexcept;
    /** Publish the first actual owner ticket without waiting for its terminal.
     * @param id Accepted owner identity. @param work Native field with its frozen effect. */
    void admitted(MotorControlCANOwner::RequestId id, const MotorControlCAN::CANOPEN::SdoTransfer& work) noexcept;
    /** Record a settled field and apply the frozen retry settings. While true the caller keeps the
     * field pending. After an actual repeat, pending and sequence are replaced together, and the
     * prior terminal has been copied and released. Otherwise the caller consumes its own terminal.
     * @param owner Sole owner. @param pending Exact retained owner ticket. @param sequence Its reservation.
     * @param nowUs Monotonic supplied time. @param withdrawn Prevent further admissions.
     * @param session Optional native session owning a commissioning download.
     * @return True while waiting for backoff, route reopening, or the new admission's result. */
    bool follow(CanBusOwner& owner, MotorControlCANOwner::RequestId& pending,
                MotorControlCANOwner::SequenceId& sequence, uint64_t nowUs, bool withdrawn,
                AxisSession* session = nullptr) noexcept;
    /** End logical accounting only after its native terminal. @param error Operation status.
     * @param nowUs Owner time. @param localEnd Local withdrawal, invalidation or expiry before the next field. */
    void finish(MotorControlCAN::Status error, uint64_t nowUs, bool localEnd = false) noexcept;
    /** Service at most one scheduled presence probe: an ordinary 1000:00 read on an Offline row's open
     * route, or the configured marker on an unresolved route. Its terminal is the row's one logical
     * operation, so an unanswered probe is one miss. It never repeats the operation that left the route
     * unresolved and changes none of that operation's evidence.
     * @param owner Sole owner. @param services Its CANopen adapter. @param supervisor Scheduling policy.
     * @param slot Adapter/supervisor row. @param nowUs Owner time. @param stopsPending Urgent work precedes repair. */
    void serviceProbe(CanBusOwner& owner, MotorControlCAN::CANOPEN::SdoClient& services, NodeSupervisor& supervisor,
                      unsigned slot, uint64_t nowUs, bool stopsPending) noexcept;
    /** Retain the checked scalar setting readback. @param value Actual raw value. @param expected Requested value. */
    void readback(uint32_t value, uint32_t expected) noexcept;
  private:
    TransferReport report_;
    NodeSupervisor* supervisor_ = nullptr;
    ProbeApp* app_ = nullptr;
    unsigned slot_ = 0;
    uint32_t backoffUs_ = 0;
    uint8_t limit_ = 0, repeats_ = 0;
    const MotorControlCAN::LICHUAN_C::RepeatPermission* permissions_ = nullptr;
    size_t permissionCount_ = 0;
    bool active_ = false, answered_ = false, answerError_ = false, missed_ = false, withdrawn_ = false;
    MotorControlCANOwner::RequestId probeId_;
    MotorControlCANOwner::SequenceId probeSequence_;
    uint32_t probeSerial_ = 0;
    MotorControlCAN::CANOPEN::SdoTransfer settingReadback_;
    MotorControlCANOwner::SequenceId settingSequence_;
    uint32_t settingEpoch_ = 0, settingController_ = 0, expectedValue_ = 0;
    bool readbackPending_ = false, probeOwnsSequence_ = false;
    void serviceReadback(CanBusOwner&, MotorControlCAN::CANOPEN::SdoClient&, unsigned, uint64_t, bool) noexcept;
};
} // namespace MotorControlCANExample
