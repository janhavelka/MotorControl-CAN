// SPDX-License-Identifier: MIT
#pragma once
#include "EmergencyGuard.h"
#include <LichuanAxisProfile.h>
#include <MotorControlCAN/profiles/lichuan_c/Records.h>
#include <MotorControlCAN/profiles/lichuan_c/Tuning.h>

namespace TwoAxisExample {
namespace L = M::LICHUAN_C;
namespace O = MotorControlCANOwner;
namespace T = MotorControlCANExample;
using Op = M::AxisOperation;

// Supplied by a board integrator after independent fixture identification.
// Equal drive tuples cannot supply either specimen or inspection.
struct Fixture {
    M::Binding binding;
    M::Generation boot = 0;
    uint32_t specimen = 0;
    uint32_t inspection = 0;
    uint64_t expiresUs = 0;
    L::IdentityValues expected;
    bool observedWidths = false;
    M::InputWiring wiring[7] = {};
};

struct Board {
    void* context = nullptr;
    bool (*permit)(void*, const M::Binding&, uint64_t) = nullptr;
    // Consume an external review for exactly this request and typed upload.
    // Return zero in the absence of an unused review scoped to this specimen.
    uint32_t (*consumeReadReview)(void*, uint32_t, const Fixture&, const C::SdoTransfer&,
                                 uint64_t) = nullptr;
    // Optional bounded trace of a checked owner handoff. Copy any evidence
    // needed later. The observer may not reenter the application.
    void (*observeDownload)(void*, O::SequenceId, const C::SdoTransfer&, uint64_t) = nullptr;
};

struct Motion {
    const L::MeasuredRecord* record = nullptr; // Borrowed for request only.
    uint32_t specimen = 0;                    // Scope of the caller's command qualification.
    uint32_t inspection = 0;                 // The current independently inspected fixture.
    M::AxisConfig axis;
    M::AxisReference reference;
    M::MoveRequest move;
    M::FiniteVelocityRequest velocity;
    L::MoveProfile positionProfile;
    L::VelocityProfile velocityProfile;
    L::MoveOptions positionOptions;
    L::VelocityOptions velocityOptions;
    L::ActionOptions action;
};

struct Result {
    uint32_t request = 0;
    L::ReadTarget target;
    Op operation = Op::READ_MODE;
    M::AxisOperationResult value;
    M::Status error;
    bool effectsPossible = false;
    M::AxisMode mode = M::AxisMode::UNKNOWN;
};

struct TransportCounts {
    uint32_t enqueued = 0;
    uint32_t provedUnsent = 0;
};

struct RefreshResult {
    uint32_t request = 0;
    L::ReadTarget target;
    M::Status status;
    M::ReadOutcome outcome = M::ReadOutcome::NONE;
    bool complete = false;
    bool uncertain = false;
    uint32_t abortCode = 0;
};

// One stationary instance, serviced and commanded by one task with supplied time.
class Application {
  public:
    Application(T::TwaiDriver driver, Board board);
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    // Explicit controller selection. Both servers must be exclusive and fresh
    // under the installed SDO adapter's documented route premises.
    bool start(const T::TwaiConfig& config, uint8_t first, uint8_t second,
               bool freshSessions, uint64_t now);
    bool turn(uint64_t now);
    // App request IDs increase across all accepted read/motion/stop/refresh requests.
    M::Status request(unsigned slot, uint32_t id, Op operation, uint64_t deadline,
                      uint64_t now, const Motion* motion = nullptr);
    bool take(unsigned slot, uint32_t id, Result& output);
    bool refresh(unsigned slot, uint32_t id, const Fixture& proof, bool includeControl,
                 uint64_t deadline, uint64_t now);
    bool takeRefresh(unsigned slot, uint32_t id, RefreshResult& output);
    // Accept the ordered, exclusive server premise explicitly, then service
    // a marker. Reopen separately after it settles. Physical identity is still absent.
    bool resynchronize(unsigned slot, uint64_t now);
    bool reopen(unsigned slot, uint64_t now);
    bool acknowledgeStandstill(unsigned slot, uint64_t now);

    // Transport callback. Only an exact live reservation and download can
    // reach session preflight. Exposed for caller-side transport composition.
    bool beforeDownload(O::SequenceId id, const C::SdoTransfer& transfer, uint64_t now);

    // Publish separately reviewed map and sample evidence. Map confirmation
    // alone does not qualify observations after a route is reused.
    bool observePdo(unsigned slot, const C::PdoMapEvidence& map, uint64_t now);
    bool qualifyPdo(unsigned slot, const C::PdoQualification& proof, uint64_t now);
    const C::PdoRecord* pdo(unsigned slot) const {
        return slot < 2 ? services_.pdo(slot) : nullptr;
    }
    TransportCounts transportCounts() const { return counts_; }
    const C::NodeSnapshot* node(unsigned slot) const { return slot < 2 ? services_.node(slot) : nullptr; }

  private:
    enum class ReadPhase { NONE, IDENTITY, ASSIGNMENTS, LIMITS, STATE, DRIVER, CONTROL };
    struct Axis {
        explicit Axis(O::CanBusOwner& owner);
        O::LichuanAxisSession native;
        O::LichuanAxisInputs inputs;
        O::LichuanAxisProfile profile;
        M::AxisSession common;
        L::ReadTarget target;
        EmergencyGuard emergency;
        Fixture fixture;
        uint32_t latestInspection = 0;
        uint32_t reopening = 0;
        uint32_t controllerEpoch = 0;
        uint8_t slot = 0;
        bool fresh = false;
        L::ReadOptions reads;
        L::ReadContext mode, state, identityRead;
        L::DriverContext assignments, softLimits, driver, control;
        L::IdentityObservation identity;
        L::ControlObservation loop;
        bool loopKnown = false;
        L::DriveInputFacts driveInputs;
        L::MotionLimitOptions limits;
        L::EnableEvidence enable;
        L::IdentityReference enableIdentity;
        L::MoveEvidence move;
        L::VelocityEvidence velocity;
        Motion motion;
        O::LichuanStopPolicy stop;
        Result ordinary, stopping;
        RefreshResult snapshot;
        ReadPhase phase = ReadPhase::NONE;
        bool readPending = false;
        bool includeControl = false;
        uint64_t readDeadline = 0;
    };

    Axis* axis(unsigned slot);
    Axis* match(const M::Binding& binding);
    bool open(Axis& a, uint64_t now);
    bool current(const Axis& a) const;
    bool permit(const Axis& a, uint64_t now) const;
    bool downloadAllowed(Axis& a, O::SequenceId id, const C::SdoTransfer& t, uint64_t now);
    bool observeEmergency(Axis& a, uint64_t now);
    bool promote(const C::SdoTransfer& transfer, uint64_t now);
    O::Transport transport();
    L::ReadContext& reading(Axis& a);
    bool prepareRead(Axis& a, uint64_t now);
    void serviceRead(Axis& a, uint64_t now);
    void finishRead(Axis& a, M::Status status, M::ReadOutcome outcome);
    bool publish(Axis& a, uint64_t now);
    M::Status prepareMotion(Axis& a, Op operation, const Motion& motion,
                            uint64_t deadline, uint64_t now);
    void capture(Axis& a, Result& result);
    bool commandTime(uint64_t now) const;

    Board board_;
    TransportCounts counts_;
    C::SdoClient services_;
    T::TwaiAdapter adapter_;
    O::Transport wire_;
    O::CanBusOwner owner_;
    Axis first_, second_;
    bool started_ = false, configured_ = false, drained_ = false;
    uint32_t lastRequest_ = 0;
};
} // namespace TwoAxisExample
