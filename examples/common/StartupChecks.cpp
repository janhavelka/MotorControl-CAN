// SPDX-License-Identifier: MIT
#include "StartupChecks.h"
#include <MotorControlCAN/profiles/lichuan_c/State.h>
#include <new>

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace L = M::LICHUAN_C;
namespace C = M::CANOPEN;
namespace {
constexpr uint8_t stateMask = (1u << unsigned(L::StateBlock::STATUS)) |
                              (1u << unsigned(L::StateBlock::MONITORS));
uint8_t bit(unsigned channel) { return uint8_t(1u << channel); }
bool controlled(const RuntimeNodeEntry& row) { return row.nodeId && row.enabled && row.role == NodeRole::CONTROLLED; }
}
const char* startupOutcomeName(StartupOutcome outcome) noexcept {
    switch (outcome) {
    case StartupOutcome::PENDING: return "pending";
    case StartupOutcome::PASSED: return "passed";
    case StartupOutcome::UNAVAILABLE: return "unavailable";
    case StartupOutcome::IDENTITY_MISMATCH: return "identity_mismatch";
    case StartupOutcome::CONFIG_MISMATCH: return "config_mismatch";
    case StartupOutcome::UNRESOLVED: return "unresolved";
    case StartupOutcome::ACK_REQUIRED: return "ack_required";
    case StartupOutcome::SKIPPED: return "skipped";
    }
    return "unknown";
}
const char* startupAgeSourceName(StartupAgeSource source) noexcept {
    switch (source) {
    case StartupAgeSource::NONE: return "none";
    case StartupAgeSource::QUIET: return "auto-quiet";
    case StartupAgeSource::HEARTBEAT: return "auto-heartbeat";
    case StartupAgeSource::SET: return "set";
    }
    return "unknown";
}
const char* startupReleaseName(StartupRelease state) noexcept {
    switch (state) {
    case StartupRelease::RELEASED: return "released";
    case StartupRelease::NOT_STARTED: return "startup_not_started";
    case StartupRelease::BUSY: return "startup_busy";
    case StartupRelease::CONTROLLER: return "controller_not_ready";
    case StartupRelease::UNCHECKED: return "release_unchecked";
    case StartupRelease::UNRESOLVED: return "release_unresolved";
    case StartupRelease::ROUTE: return "release_route_changed";
    case StartupRelease::UNRELEASED: return "release_unproven";
    case StartupRelease::STALE: return "release_stale";
    }
    return "unknown";
}
const char* startupWaitName(StartupWait wait) noexcept {
    switch (wait) {
    case StartupWait::NONE: return "none";
    case StartupWait::PASSIVE: return "passive";
    case StartupWait::ADVANCE: return "advance";
    case StartupWait::READ_CONTEXT: return "read_context";
    case StartupWait::DISCOVERY: return "discovery";
    case StartupWait::QUEUED: return "queued";
    case StartupWait::STEP: return "step";
    case StartupWait::MARKER: return "marker";
    case StartupWait::PROBE: return "probe";
    case StartupWait::READ: return "read";
    }
    return "unknown";
}
StartupChecks::StartupChecks(ProbeApp& app, ProbeDevice& device, CanBusOwner& owner,
                             C::SdoClient& services) noexcept
    : app_(app), device_(device), owner_(owner), services_(services) {}

bool StartupChecks::ensureRoutes(const AxisSettingsTable& table, uint64_t now) noexcept {
    const auto facts = app_.hostInterfaceFacts();
    if (!facts.interfaceKnown || !facts.bitrateKnown || !facts.bitrateBitsPerSecond)
        return false;
    // Validate existing slots before adding any new routes. Do not reinterpret a configured axis.
    for (unsigned ch = 0; ch < AXIS_SETTINGS_CAPACITY; ++ch) {
        if (!controlled(table.axes[ch])) continue;
        if (ch >= C::SdoClient::CHANNELS) return false;
        const auto node = table.axes[ch].nodeId;
        const auto* route = services_.channel(uint8_t(ch));
        if (route) {
            const auto& binding = route->binding;
            if (binding.logicalAxisId != ch + 1 || binding.endpoint.address != node ||
                binding.endpoint.bus != facts.interfaceId || binding.endpoint.profile != 1 ||
                !services_.node(uint8_t(ch)))
                return false;
        } else if (services_.node(uint8_t(ch))) {
            return false;
        }
    }
    for (unsigned ch = 0; ch < AXIS_SETTINGS_CAPACITY; ++ch) {
        if (!controlled(table.axes[ch]) || services_.channel(uint8_t(ch)))
            continue;
        const auto node = table.axes[ch].nodeId;
        C::SdoChannel channel;
        channel.binding.logicalAxisId = ch + 1;
        channel.binding.endpoint.bus = facts.interfaceId;
        channel.binding.endpoint.profile = 1;
        channel.binding.endpoint.address = node;
        channel.binding.bindingGeneration = channel.binding.configurationGeneration = 1;
        channel.clientToServerId = 0x600u + node;
        channel.serverToClientId = 0x580u + node;
        C::NetworkRoute network;
        network.binding = channel.binding;
        network.generation = 1;
        network.heartbeatId = 0x700u + node;
        network.emcyId = 0x80u + node;
        // Explicit example premise (same as FirmwareSmoke): the board owns an exclusive,
        // initially unused SDO session. PROBE must still confirm that route.
        if (!services_.configure(uint8_t(ch), channel, false, true) ||
            !services_.configureNetwork(uint8_t(ch), network, C::NetworkObserver(), now))
            return false;
    }
    return true;
}
uint64_t StartupChecks::laneAge(unsigned ch, StartupAgeSource& source) const noexcept {
    if (ageSetUs_[ch]) {
        source = StartupAgeSource::SET;
        return ageSetUs_[ch];
    }
    const auto& r = reports_[ch];
    if (!r.heartbeatKnown || !r.heartbeat) {
        source = StartupAgeSource::QUIET;
        return quietUs_;
    }
    // Sized as a heartbeat consumer time. CiA 301 only requires the consumer time to exceed the producer
    // time; 1.5 times the producer time is a common choice, not a number the standard sets.
    source = StartupAgeSource::HEARTBEAT;
    const uint64_t consumer = uint64_t(r.heartbeat) * 1500u;
    return consumer > quietUs_ ? consumer : quietUs_;
}
bool StartupChecks::applyAge(unsigned ch, uint64_t now) noexcept {
    if (ch >= AXIS_SETTINGS_CAPACITY || !(ageLanes_ & bit(ch)))
        return true; // Not this startup's cap now: the next begin() that controls the lane applies it.
    StartupAgeSource source = StartupAgeSource::NONE;
    const uint64_t age = laneAge(ch, source);
    if (!services_.setServiceAge(uint8_t(ch), age, now))
        return false;
    ageSource_[ch] = source;
    return true;
}
bool StartupChecks::begin(const AxisSettingsTable& table, uint64_t now, uint64_t passiveUs,
                          uint64_t axisBudgetUs, bool stopOthers, uint64_t quietAgeUs) noexcept {
    // Like end(), never consume an undelivered lane event or peer stop request.
    if (busy() || stopMask_ || rebootMask_ || lossMask_ || returnMask_ ||
        !validAxisSettings(table) || !passiveUs || !axisBudgetUs || !quietAgeUs ||
        quietAgeUs > STARTUP_AGE_LIMIT_US || now < lastUs_ || now < owner_.lastTimeUs() ||
        now > uint64_t(INT64_MAX) || passiveUs > uint64_t(INT64_MAX) - now ||
        axisBudgetUs > uint64_t(INT64_MAX) - now - passiveUs ||
        app_.readContext().state != M::ReadState::EMPTY || device_.discovery().active() ||
        device_.discovery().complete() || !ensureRoutes(table, now))
        return false;
    // Each controlled lane starts at the quiet cap, or its explicit one, until its check reads 1017:00. A lane's cap
    // before the first begin that set it is what end() gives back; one no longer controlled gets it back now.
    // A refusal gives the lanes set so far their caps back.
    uint64_t previous[AXIS_SETTINGS_CAPACITY] = {};
    uint8_t lanes = 0;
    for (uint8_t ch = 0; ch < AXIS_SETTINGS_CAPACITY; ++ch) {
        if (!controlled(table.axes[ch]))
            continue;
        const auto* node = services_.node(ch);
        if (node)
            previous[ch] = node->maximumEvidenceAgeUs;
        if (!node || !services_.setServiceAge(ch, ageSetUs_[ch] ? ageSetUs_[ch] : quietAgeUs, now)) {
            for (uint8_t i = 0; i < ch; ++i)
                if (lanes & bit(i))
                    services_.setServiceAge(i, previous[i], now);
            return false;
        }
        lanes |= bit(ch);
    }
    for (uint8_t ch = 0; ch < AXIS_SETTINGS_CAPACITY; ++ch) {
        if (lanes & bit(ch)) {
            if (!(ageLanes_ & bit(ch)))
                restoreAgeUs_[ch] = previous[ch];
            ageSource_[ch] = ageSetUs_[ch] ? StartupAgeSource::SET : StartupAgeSource::QUIET;
        } else if (!(ageLanes_ & bit(ch)) || services_.setServiceAge(ch, restoreAgeUs_[ch], now)) {
            ageSource_[ch] = StartupAgeSource::NONE;
        } else {
            lanes |= bit(ch); // Kept for end(), with the cap it has.
        }
    }
    ageLanes_ = lanes;
    quietUs_ = quietAgeUs;
    table_ = table;
    checkedLanes_ = bootRepair_ = 0;
    unsigned row = 0;
    for (auto& report : reports_) {
        // Re-running the same recipe cannot grant the operator acknowledgement.
        const bool needsAck = report.rebooted;
        new (&report) StartupAxisReport();
        if (controlled(table.axes[row])) {
            checkedLanes_ |= bit(row);
            report.rebooted = needsAck;
            if (needsAck) bootRepair_ |= bit(row);
        } else report.outcome = StartupOutcome::SKIPPED;
        ++row;
    }
    previous_ = PreviousChecks();
    for (auto& count : previousBootUps_)
        count = 0;
    started_ = initial_ = true;
    initialReady_ = false;
    stopOthers_ = stopOthers;
    lost_ = 0;
    // An outage of a lane checked again is still to end with one event (backlog S74); the lane's new check or a
    // boot-up observed since this begin ends it.
    outage_ &= checkedLanes_;
    lossReported_ &= checkedLanes_;
    pending_ = checkedLanes_;
    advanced_ = false;
    commissioningNode_ = 0;
    lastUs_ = startedUs_ = now;
    controllerEpoch_ = owner_.controllerEpoch();
    passiveUntil_ = now + passiveUs;
    budgetUs_ = axisBudgetUs;
    phase_ = Phase::PASSIVE;
    noteWaits(now);
    return true;
}
bool StartupChecks::end(uint64_t now) noexcept {
    // A reboot's stop-others request or event not yet taken is the caller's to act on first.
    if (busy() || stopMask_ || rebootMask_ || lossMask_ || returnMask_)
        return false;
    // The store refuses only an earlier time, which the first call would show: a refusal changed no lane. A lane
    // whose network route is gone has no cap left to give back.
    for (uint8_t ch = 0; ch < AXIS_SETTINGS_CAPACITY; ++ch)
        if ((ageLanes_ & bit(ch)) && services_.node(ch) && !services_.setServiceAge(ch, restoreAgeUs_[ch], now))
            return false;
    ageLanes_ = 0;
    for (auto& source : ageSource_)
        source = StartupAgeSource::NONE;
    outage_ = lossReported_ = 0; // No longer advanced, so no lane event can end it.
    return true;
}
bool StartupChecks::setAge(unsigned ch, uint64_t ageUs, uint64_t now) noexcept {
    if (ch >= AXIS_SETTINGS_CAPACITY || ageUs > STARTUP_AGE_LIMIT_US)
        return false;
    const uint64_t previous = ageSetUs_[ch];
    ageSetUs_[ch] = ageUs;
    if (applyAge(ch, now))
        return true;
    ageSetUs_[ch] = previous;
    return false;
}
StartupAgeSource StartupChecks::ageSource(unsigned ch) const noexcept {
    return ch < AXIS_SETTINGS_CAPACITY && (ageLanes_ & bit(ch)) ? ageSource_[ch] : StartupAgeSource::NONE;
}
uint64_t StartupChecks::serviceAge(unsigned ch) const noexcept {
    const auto* node = ch < AXIS_SETTINGS_CAPACITY ? services_.node(uint8_t(ch)) : nullptr;
    return node ? node->maximumEvidenceAgeUs : 0;
}
bool StartupChecks::checkingLane() const noexcept {
    // START_AXIS can wait indefinitely for shared storage. channel_ still names
    // the previous check there, so a new miss on that lane belongs to supervision.
    return phase_ == Phase::WAIT_STEP || phase_ == Phase::DRAIN ||
           phase_ == Phase::DISCOVERY || phase_ == Phase::READBACK;
}
bool StartupChecks::holdsNode(unsigned channel) const noexcept {
    if (!started_ || channel >= AXIS_SETTINGS_CAPACITY) return false;
    return (pending_ & bit(channel)) || (checkingLane() && channel_ == channel);
}
void StartupChecks::nodeEdited(unsigned ch, const RuntimeNodeEntry& after) noexcept {
    if (!started_ || holdsNode(ch) || !setAxisSettingsNode(table_, ch, after) || ch >= AXIS_SETTINGS_CAPACITY) return;
    const uint8_t keep = uint8_t(~bit(ch));
    checkedLanes_ &= keep;
    lost_ &= keep;
    bootRepair_ &= keep;
    rebootMask_ &= keep;
    lossMask_ &= keep;
    returnMask_ &= keep;
    outage_ &= keep;
    lossReported_ &= keep;
    stopMask_ &= keep;
    previousBootUps_[ch] = 0;
    previous_.axes[ch] = CanAxisStatus();
    new (&reports_[ch]) StartupAxisReport();
    reports_[ch].outcome = controlled(after) ? StartupOutcome::PENDING : StartupOutcome::SKIPPED;
}
bool StartupChecks::ready() const noexcept {
    if (!started_ || busy() || !previous_.controllerReady || owner_.resources().inhibited)
        return false;
    for (unsigned ch = 0; ch < AXIS_SETTINGS_CAPACITY; ++ch) {
        if (!controlled(table_.axes[ch])) continue;
        if (reports_[ch].outcome == StartupOutcome::PASSED && !currentRoute(ch))
            return false;
        if (reports_[ch].outcome != StartupOutcome::PASSED &&
            (table_.axes[ch].required || reports_[ch].outcome != StartupOutcome::UNAVAILABLE))
            return false;
    }
    return true;
}
bool StartupChecks::sameRoute(unsigned ch) const noexcept {
    L::ReadTarget target;
    return owner_.controllerEpoch() == controllerEpoch_ && device_.target(ch, target) &&
           target.nodeGeneration == previous_.axes[ch].nodeGeneration &&
           M::sameBinding(target.channel.binding, previous_.axes[ch].binding);
}
bool StartupChecks::currentRoute(unsigned ch) const noexcept {
    return sameRoute(ch) && !services_.unresolved(uint8_t(ch));
}
bool StartupChecks::allowsMotion(unsigned ch) const noexcept {
    return started_ && initialReady_ && previous_.controllerReady && !owner_.resources().inhibited && ch < AXIS_SETTINGS_CAPACITY &&
           reports_[ch].outcome == StartupOutcome::PASSED && currentRoute(ch);
}
bool StartupChecks::acknowledge(unsigned ch) noexcept {
    if (ch >= AXIS_SETTINGS_CAPACITY || reports_[ch].outcome != StartupOutcome::ACK_REQUIRED ||
        ((lost_ | pending_) & bit(ch)) || !previous_.controllerReady || owner_.resources().inhibited || !currentRoute(ch))
        return false;
    reports_[ch].outcome = StartupOutcome::PASSED;
    reports_[ch].rebooted = false;
    if (ready())
        initialReady_ = true;
    return true;
}
bool StartupChecks::allReleased() const noexcept {
    return releaseCheck().state == StartupRelease::RELEASED;
}
StartupReleaseCheck StartupChecks::releaseCheck() const noexcept {
    StartupReleaseCheck check;
    check.budgetUs = budgetUs_;
    if (!started_)
        return check;
    check.state = StartupRelease::BUSY;
    if (busy())
        return check;
    check.state = StartupRelease::CONTROLLER;
    if (!previous_.controllerReady || owner_.resources().inhibited)
        return check;
    for (unsigned i = 0; i < table_.extra.size(); ++i) {
        if (controlled(table_.extra[i])) {
            check.state = StartupRelease::UNCHECKED;
            check.lane = uint8_t(AXIS_SETTINGS_CAPACITY + i);
            return check;
        }
    }
    // Any other failure is named before evidence that is only too old, which a new check alone renews.
    const auto now = owner_.lastTimeUs();
    StartupReleaseCheck stale;
    for (unsigned ch = 0; ch < AXIS_SETTINGS_CAPACITY; ++ch) {
        if (!controlled(table_.axes[ch])) continue;
        const auto& r = reports_[ch];
        check.lane = uint8_t(ch);
        // A boot-up both changes the route and quarantines its SDO channel; the route change is named.
        if (r.unresolved)
            check.state = StartupRelease::UNRESOLVED;
        else if (!sameRoute(ch))
            check.state = StartupRelease::ROUTE;
        else if (services_.unresolved(uint8_t(ch)))
            check.state = StartupRelease::UNRESOLVED;
        else if (!r.released || now < r.releaseUs)
            check.state = StartupRelease::UNRELEASED;
        else {
            if (now - r.releaseUs > budgetUs_ && stale.state != StartupRelease::STALE) {
                stale = check;
                stale.state = StartupRelease::STALE;
                stale.ageUs = now - r.releaseUs;
            }
            continue;
        }
        return check;
    }
    if (stale.state == StartupRelease::STALE)
        return stale;
    check.state = StartupRelease::RELEASED;
    check.lane = 0;
    return check;
}
StartupWait StartupChecks::laneWait(unsigned ch) const noexcept {
    if (!started_ || ch >= AXIS_SETTINGS_CAPACITY || !(checkedLanes_ & bit(ch)))
        return StartupWait::NONE;
    const bool scheduled = (pending_ & bit(ch)) != 0;
    switch (phase_) {
    case Phase::PASSIVE:
        return StartupWait::PASSIVE;
    case Phase::IDLE:
    case Phase::START_AXIS:
        // advance() starts the next scheduled check, or ends a pass, only with an empty read context and no
        // discovery (START_AXIS). Idle with a scheduled lane enters START_AXIS at the next advance(). A lane that is
        // not scheduled waits only for the end of a pass that has no scheduled lane left.
        if (!scheduled && (phase_ == Phase::IDLE || pending_))
            return StartupWait::NONE;
        if (app_.readContext().state != M::ReadState::EMPTY)
            return StartupWait::READ_CONTEXT;
        if (device_.discovery().active() || device_.discovery().complete())
            return StartupWait::DISCOVERY;
        return scheduled ? StartupWait::QUEUED : StartupWait::NONE;
    case Phase::WAIT_STEP:
    case Phase::DRAIN:
    case Phase::DISCOVERY:
    case Phase::READBACK:
        if (ch != channel_)
            return scheduled ? StartupWait::QUEUED : StartupWait::NONE;
        return phase_ == Phase::WAIT_STEP ? StartupWait::STEP : phase_ == Phase::DRAIN ? StartupWait::MARKER :
               phase_ == Phase::DISCOVERY ? StartupWait::PROBE : StartupWait::READ;
    }
    return StartupWait::NONE;
}
void StartupChecks::noteWaits(uint64_t now) noexcept {
    for (unsigned ch = 0; ch < AXIS_SETTINGS_CAPACITY; ++ch) {
        const StartupWait current = laneWait(ch);
        if (current != waits_[ch]) {
            waits_[ch] = current;
            waitSinceUs_[ch] = now;
        }
    }
}
StartupWait StartupChecks::wait(unsigned ch, uint64_t now, uint64_t& sinceUs) const noexcept {
    sinceUs = 0;
    const StartupWait current = laneWait(ch);
    if (current == StartupWait::NONE)
        return current;
    // advance() leaves PASSIVE at its first call at or after the window's end; still PASSIVE later means none ran.
    if (current == StartupWait::PASSIVE && now >= passiveUntil_) {
        sinceUs = passiveUntil_;
        return StartupWait::ADVANCE;
    }
    sinceUs = current == waits_[ch] ? waitSinceUs_[ch] : lastUs_;
    return current;
}
StartupActivity StartupChecks::activity() const noexcept {
    StartupActivity result;
    result.advanced = advanced_;
    if (advanced_) {
        result.lastAdvanceUs = lastUs_;
        result.commissioningNode = commissioningNode_;
    }
    if (checkingLane()) {
        result.activeLane = int8_t(channel_);
        result.cutoffUs = cutoffUs_;
        if (phase_ == Phase::DRAIN)
            result.marker = marker_;
    }
    return result;
}
void StartupChecks::invalidateRelease(unsigned ch) noexcept {
    if (ch < AXIS_SETTINGS_CAPACITY)
        reports_[ch].released = false;
}
uint8_t StartupChecks::takeStopOthersMask() noexcept { const auto mask = stopMask_; stopMask_ = 0; return mask; }
uint8_t StartupChecks::takeRebootMask() noexcept { const auto mask = rebootMask_; rebootMask_ = 0; return mask; }
uint8_t StartupChecks::takeLossMask() noexcept { const auto mask = lossMask_; lossMask_ = 0; return mask; }
uint8_t StartupChecks::takeReturnMask() noexcept { const auto mask = returnMask_; returnMask_ = 0; return mask; }
void StartupChecks::reboot(unsigned ch, bool returned, LaneEvent event) noexcept {
    // Callers pass a lane below the capacity. The guard states it for GCC, whose UBSan shift check in bit()
    // otherwise left a path with ch == 32 that -O3 -Warray-bounds reported (CI run 49802108807).
    if (ch >= AXIS_SETTINGS_CAPACITY)
        return;
    auto& r = reports_[ch];
    // A changed configuration also needs acknowledgement. It cannot consume
    // the first real loss or boot while commissioning still holds this lane.
    const bool newLoss = !(lossReported_ & bit(ch));
    const bool open = (outage_ & bit(ch)) != 0;
    r.released = false;
    r.rebooted = true;
    r.outcome = StartupOutcome::UNAVAILABLE;
    lost_ |= bit(ch);
    if (returned) {
        lost_ &= uint8_t(~bit(ch));
        pending_ |= bit(ch);
    }
    // Only an observed boot-up names a reboot; a return after a loss can follow one that went unseen, but does
    // not establish it (backlog S74: node 1's return after a lost check was logged as drive_reboot). An outage
    // starts once and ends once: a further miss inside it adds nothing, and its end is reported even when
    // further misses came first (image Z, 2026-12-15: the owner's timeout marker missed too, and the return
    // went unreported).
    if (event == LaneEvent::BOOT && (newLoss || open))
        rebootMask_ |= bit(ch);
    else if (event == LaneEvent::LOSS && !open)
        lossMask_ |= bit(ch);
    else if (event == LaneEvent::RETURN && open)
        returnMask_ |= bit(ch);
    if (event == LaneEvent::LOSS)
        outage_ |= bit(ch);
    else if (event != LaneEvent::NONE)
        outage_ &= uint8_t(~bit(ch));
    if (newLoss && event != LaneEvent::NONE) {
        lossReported_ |= bit(ch);
        if (stopOthers_)
            stopMask_ |= checkedLanes_ & uint8_t(~bit(ch));
    }
}
bool StartupChecks::silent(unsigned ch) const noexcept {
    const auto& a = previous_.axes[ch];
    return a.noResponseKnown && (!a.responseKnown || a.responseUs <= a.noResponseUs) &&
           (!a.heartbeatKnown || a.heartbeatUs <= a.noResponseUs) && (!a.bootKnown || a.bootUs <= a.noResponseUs);
}
void StartupChecks::observe(uint64_t, const CanRuntimeStatus& status) noexcept {
    const bool controllerChanged = controllerEpoch_ != owner_.controllerEpoch();
    controllerEpoch_ = owner_.controllerEpoch();
    for (unsigned ch = 0; ch < AXIS_SETTINGS_CAPACITY; ++ch) {
        if (!(checkedLanes_ & bit(ch))) continue;
        const auto old = previous_.axes[ch];
        auto axis = status.axes[ch];
        const auto* native = services_.node(uint8_t(ch));
        // Observe the configured owner route even if a motion session was never attached (for
        // example a missing optional drive that returns). No second receiver or health policy.
        L::ReadTarget target;
        MotorControlCANOwner::Health health;
        bool observedBoot = false;
        if (device_.target(ch, target) && owner_.health(target.channel.binding, health)) {
            axis.binding = target.channel.binding;
            axis.nodeGeneration = target.nodeGeneration;
            axis.bootKnown = health.lastBootUpKnown; axis.bootUs = health.lastBootUpUs;
            axis.noResponseKnown = health.noResponseGeneration != 0;
            axis.noResponseGeneration = health.noResponseGeneration; axis.noResponseUs = health.lastNoResponseUs;
            // A late delivery from the recovery boundary cannot end a newer outage.
            axis.responseKnown = health.lastResponseKnown && health.lastResponseBoundaryMet;
            axis.responseUs = health.lastResponseUs;
            axis.heartbeatKnown = health.lastHeartbeatKnown; axis.heartbeatUs = health.lastHeartbeatUs;
            observedBoot = health.bootUps > previousBootUps_[ch];
            previousBootUps_[ch] = health.bootUps;
        }
        previous_.axes[ch] = axis;
        // A delayed advance can still be in PASSIVE after its window closed.
        // Date the observation by the owner's processing time, not this turn.
        if (phase_ == Phase::PASSIVE && native) {
            const auto inWindow = [this](uint64_t time) {
                return time >= startedUs_ && time < passiveUntil_;
            };
            auto& report = reports_[ch];
            report.heard |= (native->heartbeat.present && inWindow(native->heartbeat.processedUs)) ||
                            (axis.heartbeatKnown && inWindow(axis.heartbeatUs)) ||
                            (axis.bootKnown && inWindow(axis.bootUs)) ||
                            (native->nmtTime.present && inWindow(native->nmtTime.processedUs) &&
                             native->nmt == C::NmtState::INITIALIZING);
        }
        if (controllerChanged || !status.controllerReady)
            invalidateRelease(ch);
        if (axis.fault)
            invalidateRelease(ch);
        const bool boot = axis.bootKnown && (!old.bootKnown || axis.bootUs != old.bootUs || observedBoot);
        if (boot && axis.bootUs >= startedUs_)
            bootRepair_ |= bit(ch);
        const bool lifecycleChanged = old.nodeGeneration && axis.nodeGeneration &&
            (axis.nodeGeneration != old.nodeGeneration || !M::sameBinding(axis.binding, old.binding));
        if (initial_) {
            // An outage carried into this startup ends at a boot-up observed since begin(). The first observation
            // after begin() can name an older boot-up, which that outage would have ended already.
            if (boot && axis.bootUs >= startedUs_ && (outage_ & bit(ch))) {
                rebootMask_ |= bit(ch);
                outage_ &= uint8_t(~bit(ch));
            }
            // A startup boot during passive listening is expected. Once reads start, a later
            // controller or drive epoch must retire both current and earlier completed checks.
            if (phase_ != Phase::PASSIVE && (boot || controllerChanged || lifecycleChanged)) {
                auto& report = reports_[ch];
                report.heard |= boot;
                if (report.outcome == StartupOutcome::PASSED || report.outcome == StartupOutcome::ACK_REQUIRED) {
                    report.rebooted = true;
                    if (boot)
                        rebootMask_ |= bit(ch);
                }
                report.outcome = StartupOutcome::PENDING;
                invalidateRelease(ch);
                pending_ |= bit(ch);
            }
            continue;
        }
        const bool miss = axis.noResponseKnown && (!old.noResponseKnown ||
                         axis.noResponseGeneration != old.noResponseGeneration || axis.noResponseUs != old.noResponseUs);
        const bool returned = (axis.responseKnown && (!old.responseKnown || axis.responseUs != old.responseUs)) ||
                              (axis.heartbeatKnown && (!old.heartbeatKnown || axis.heartbeatUs != old.heartbeatUs));
        // During a recheck a failed read is already classified by its own terminal. A boot can
        // arrive during it: never publish that old epoch's successful prefix as a new pass.
        if (boot || controllerChanged || lifecycleChanged) {
            reports_[ch].heard |= boot;
            reboot(ch, true, boot ? LaneEvent::BOOT : LaneEvent::NONE);
        } else if (miss && !(checkingLane() && ch == channel_)) {
            const bool afterMiss = returned && ((axis.responseKnown && axis.responseUs > axis.noResponseUs) ||
                                               (axis.heartbeatKnown && axis.heartbeatUs > axis.noResponseUs));
            if (afterMiss)
                outage_ |= bit(ch); // The miss and the answer in one observation: an outage that ended already.
            reboot(ch, afterMiss, afterMiss ? LaneEvent::RETURN : LaneEvent::LOSS);
        } else if ((lost_ & bit(ch)) && returned) {
            reports_[ch].heard |= axis.heartbeatKnown && (!old.heartbeatKnown || axis.heartbeatUs != old.heartbeatUs);
            reboot(ch, true, LaneEvent::RETURN);
        } else if ((outage_ & bit(ch)) && returned) {
            // Heard while not lost, such as during its recheck after a controller or route change: the outage
            // ended, and the check already runs.
            returnMask_ |= bit(ch);
            outage_ &= uint8_t(~bit(ch));
        }
    }
    previous_.controllerReady = status.controllerReady;
}
void StartupChecks::finish(StartupOutcome outcome) noexcept {
    auto& r = reports_[channel_];
    r.unresolved = services_.unresolved(channel_);
    if (outcome == StartupOutcome::PASSED) {
        lossReported_ &= uint8_t(~bit(channel_));
        if (r.rebooted)
            outcome = StartupOutcome::ACK_REQUIRED;
    }
    r.outcome = outcome;
    if (outcome != StartupOutcome::PASSED && outcome != StartupOutcome::ACK_REQUIRED &&
        outcome != StartupOutcome::CONFIG_MISMATCH)
        r.released = false;
    const bool lost = outcome == StartupOutcome::UNAVAILABLE || r.unresolved;
    if (lost)
        lost_ |= bit(channel_);
    else if (r.answered)
        lost_ &= uint8_t(~bit(channel_));
    // A check that ends lost while the lane is silent begins an outage. Its own no-response is in the owner's
    // health, which the application logs, so no mask is set here. A lane heard again, here or during the
    // initial pass, which observe() leaves to the checks, ends an outage still open (backlog S74).
    if (silent(channel_)) {
        if (lost)
            outage_ |= bit(channel_);
    } else if (outage_ & bit(channel_)) {
        returnMask_ |= bit(channel_);
        outage_ &= uint8_t(~bit(channel_));
    }
    phase_ = Phase::START_AXIS;
}
// Raw unsigned comparison: every RANGE field (6083, 6084, 1017) is an unsigned integer object.
void StartupChecks::compare(ExpectPolicy policy, uint16_t index, uint8_t subindex, uint32_t expected,
                            uint32_t observed, uint32_t minimum, uint32_t maximum) noexcept {
    const bool range = policy == ExpectPolicy::RANGE;
    if (policy == ExpectPolicy::OFF || (range ? observed >= minimum && observed <= maximum : observed == expected))
        return;
    auto& r = reports_[channel_];
    // Count a blocking difference even if the list were full, so it can never pass unnoticed.
    if (policy != ExpectPolicy::REPORT && r.blockingCount < UINT8_MAX)
        ++r.blockingCount;
    if (r.mismatchCount == StartupAxisReport::MAX_MISMATCHES)
        return;
    auto& m = r.mismatches[r.mismatchCount++];
    m.index = index; m.subindex = subindex; m.policy = policy; m.observed = observed;
    m.expected = range ? minimum : expected;
    m.maximum = range ? maximum : expected;
}
void StartupChecks::startStep(uint64_t now) noexcept {
    L::ReadTarget target;
    if (now >= cutoffUs_ || !device_.target(channel_, target)) {
        finish(StartupOutcome::UNRESOLVED);
        return;
    }
    if (!app_.nodeWorkAllowed(target.channel.binding.endpoint.address)) {
        finish(StartupOutcome::UNAVAILABLE);
        return;
    }
    // A lifecycle withdrawal never makes the old session or its result current. Let its
    // ordinary terminal settle, then retire its stale reservation before standalone reads.
    if (auto* session = app_.axis(target.channel.binding)) {
        if (session->busy() || (!owner_.sequence(session->sequence()) && !session->close())) {
            phase_ = Phase::WAIT_STEP;
            return;
        }
    }
    if (services_.unresolved(channel_)) {
        // An observed boot permits this check's single explicit marker. Otherwise an existing timeout resync,
        // or another owner's marker, may still retire the route.
        startDrain(target, now, step_ == 0 && (bootRepair_ & bit(channel_)));
        return;
    }
    const auto& a = table_.axes[channel_];
    if (step_ < 2) {
        const auto* node = services_.node(channel_);
        C::ServiceEligibility eligibility;
        // A current known Stopped inhibits SDOs (a boot-up does not, backlog S64). Wait for
        // current service eligibility within this check's original budget, without changing
        // NMT or 1017.
        if (node && C::serviceEligibility(*node, now, eligibility) && !eligibility.probeUpload) {
            phase_ = Phase::WAIT_STEP;
            return;
        }
        const auto mode = step_ == 0 ? DiscoveryMode::PROBE : DiscoveryMode::IDENTITY;
        const auto kind = step_ == 0 ? L::ReadKind::PROBE : L::ReadKind::IDENTITY;
        if (!device_.discover(mode, &channel_, 1, now, cutoffUs_, device_.readOptions(kind, false))) {
            finish(StartupOutcome::UNRESOLVED);
            return;
        }
        phase_ = Phase::DISCOVERY;
        return;
    }
    L::ReadKind kind = L::ReadKind::STATE;
    uint8_t mask = 0, pdo = 0;
    // Skip unchecked fields where the application has no explicit expected values. Always
    // read STATUS/MONITORS and heartbeat so the report retains their observed values.
    for (; step_ < 14; ++step_) {
        if (step_ == 2) { kind = L::ReadKind::STATE; mask = stateMask; break; }
        if (step_ == 3) { kind = L::ReadKind::CONFIG; break; }
        if (step_ == 4 && a.expectRamps != ExpectPolicy::OFF) { kind = L::ReadKind::DRIVER_MOTION_PARAMETERS; break; }
        if (step_ == 5 && a.expectInputs != ExpectPolicy::OFF) { kind = L::ReadKind::IO_INPUT_CONFIGURATION; break; }
        if (step_ >= 6 && step_ < 10 && a.expectRpdo != ExpectPolicy::OFF && (a.expectRpdoMask & bit(step_ - 6))) {
            kind = L::ReadKind::RPDO_MAPPING; pdo = step_ - 5; break;
        }
        if (step_ >= 10 && a.expectTpdo != ExpectPolicy::OFF && (a.expectTpdoMask & bit(step_ - 10))) {
            kind = L::ReadKind::TPDO_MAPPING; pdo = step_ - 9; break;
        }
    }
    if (step_ == 14) {
        finish(reports_[channel_].blockingCount ? StartupOutcome::CONFIG_MISMATCH : StartupOutcome::PASSED);
        return;
    }
    auto options = device_.readOptions(kind, false);
    options.pdoNumber = pdo;
    M::TimingPolicy timing;
    if (owner_.timingConfigured(target.channel.binding) && owner_.timing(target.channel.binding, timing))
        options.responseTimeoutUs = timing.responseTimeoutUs;
    // A previous inventory may have released its reservation. The SDO channel still
    // rejects an older operation, even with a new one-use grant serial.
    uint32_t serial = 0, previousGrantOperation = 0;
    if ((pdo && !services_.lastExperiment(channel_, serial, previousGrantOperation)) ||
        !app_.requestStartupReadAt(kind, target, now, cutoffUs_, options, mask, previousGrantOperation)) {
        finish(StartupOutcome::UNRESOLVED);
        return;
    }
    phase_ = Phase::READBACK;
    if (!grantNext(now))
        app_.cancelRead(now);
}
void StartupChecks::startDrain(const L::ReadTarget& target, uint64_t now, bool send) noexcept {
    phase_ = Phase::WAIT_STEP;
    MotorControlCANOwner::SdoReuse reuse;
    // Under NONE or refused reuse no marker or resync step can come without an explicit decision.
    if (!owner_.sdoReuse(target.channel.binding, reuse) ||
        reuse.policy == MotorControlCANOwner::SdoReusePolicy::NONE || services_.reuseRefused(channel_) ||
        (send && markerSerial_ == UINT32_MAX)) {
        reports_[channel_].markerUnavailable = true;
        finish(StartupOutcome::UNRESOLVED);
        return;
    }
    // A new boot quarantines the previous session. This is the application's single explicit
    // marker attempt, using the configured accepted-risk policy; no timeout or motion is replayed.
    C::SdoTransfer marker;
    marker.channel = target.channel;
    marker.operation = marker.request = marker.step = markerSerial_ + 1;
    marker.direction = C::SdoDirection::UPLOAD;
    marker.readEffect = C::SdoReadEffect::ACCEPTED_UNQUALIFIED;
    marker.uploadSize = C::SdoUploadSize::EXACT;
    marker.allowSegmentedUpload = false;
    marker.deadlineUs = cutoffUs_;
    marker.responseTimeoutUs = reuse.markerResponseTimeoutUs ? reuse.markerResponseTimeoutUs :
                              device_.readOptions(L::ReadKind::PROBE, false).responseTimeoutUs;
    C::SdoDrainPremises accepted;
    accepted.soleClient = accepted.orderedServer = true; // Existing policy's stated, unproved risk.
    for (unsigned i = 0; i < reuse.markerCount; ++i) {
        marker.index = reuse.markers[i].index;
        marker.subindex = reuse.markers[i].subindex;
        marker.size = reuse.markers[i].size;
        if (!services_.checkDrain(channel_, marker, accepted, now))
            continue;
        if (!send)
            return; // Another owner's marker can still reopen the route.
        if (owner_.admitDrainMarker(marker, now, marker_) == MotorControlCANOwner::BusAdmission::ACCEPTED) {
            bootRepair_ &= uint8_t(~bit(channel_));
            ++markerSerial_;
            phase_ = Phase::DRAIN;
        }
        return;
    }
    // No listed object passed. Local work, a pending owner step or the controller or NMT state can refuse
    // them for a while; on an otherwise idle route that state would allow a read on, the refusal lasts: each
    // object is a retained or the last completed pair, so no marker, this check's or another owner's, can
    // reopen the route. On the S2 bench (image X, 2026-12-15) a powered-off node's probe (1000:00), the
    // owner's marker and two presence probe markers retained all four, the boot-up kept them, and the
    // recheck waited out its budget. An observed boot-up now retires such pairs when no frame of the route
    // was in local TX (SdoClient::reboot, backlog S73), so this remains for pairs exhausted without one.
    // Only an explicit decision can start a step there (CanBusOwner::reacceptReuse), and the console
    // refuses it while the recipe runs, so the check ends now and says so.
    const auto* session = app_.axis(target.channel.binding);
    if (owner_.nodeRepairIdle(channel_, session ? session->sequence() : SequenceId()) &&
        owner_.localTxRetired(channel_) && services_.bestEffortEligible(channel_, now)) {
        reports_[channel_].markerUnavailable = true;
        finish(StartupOutcome::UNRESOLVED);
    }
}
void StartupChecks::finishDrain(uint64_t now) noexcept {
    const auto* result = owner_.result(marker_);
    if (!result)
        return;
    const bool success = result->service.outcome == C::SdoOutcome::SUCCESS;
    if (!owner_.release(marker_))
        return;
    marker_ = RequestId();
    if (!success) {
        finish(StartupOutcome::UNRESOLVED);
        return;
    }
    phase_ = Phase::WAIT_STEP;
    startStep(now);
}
void StartupChecks::finishDiscovery(uint64_t now) noexcept {
    auto& scan = device_.discovery();
    if (!scan.complete())
        return;
    const auto* finding = scan.result(0);
    auto& r = reports_[channel_];
    // Discovery also copies cached observations from before this lane's probe.
    const uint64_t probeSince = waitSinceUs_[channel_];
    r.heard |= (finding->heartbeat.present && finding->heartbeat.processedUs >= probeSince) ||
               (finding->bootup.present && finding->bootup.processedUs >= probeSince);
    r.readOutcome = finding->read.outcome;
    r.refusal = finding->refusal;
    const auto outcome = finding->outcome;
    bool passed = outcome == DiscoveryOutcome::PRESENCE || outcome == DiscoveryOutcome::GENERIC_IDENTITY;
    StartupOutcome failure = outcome == DiscoveryOutcome::NO_RESPONSE ? StartupOutcome::UNAVAILABLE : StartupOutcome::UNRESOLVED;
    if (passed && step_ == 0)
        r.answered = true;
    if (passed && step_ == 1) {
        L::ReadTarget current;
        L::IdentityObservation observed;
        passed = device_.target(channel_, current) &&
                 L::getIdentity(finding->read, current, now, budgetUs_, observed) &&
                 L::checkIdentity(r.identity, observed, current, table_.axes[channel_].expectedIdentity,
                                  L::IdentityBasis::MEASURED, now);
        if (passed && r.identity.outcome != L::IdentityOutcome::CONFIRMED) {
            passed = false;
            failure = StartupOutcome::IDENTITY_MISMATCH;
        }
    }
    scan.release();
    if (!passed) {
        finish(failure);
        return;
    }
    ++step_;
    startStep(now);
}
bool StartupChecks::grantNext(uint64_t now) noexcept {
    L::PreparedRead next;
    const auto& read = app_.readContext();
    if (!L::nextRead(read, now, next) || !next.ready)
        return false;
    return !next.transfer.requireUploadReview ||
           (review_ && review_(reviewContext_, next.transfer, read.target.nodeGeneration, channel_, now));
}
void StartupChecks::finishReadback(uint64_t now) noexcept {
    if (app_.pendingRequest().owner && owner_.result(app_.pendingRequest())) {
        if (!app_.advanceRead(now))
            return;
        if (app_.readContext().state == M::ReadState::ACTIVE && !grantNext(now))
            app_.cancelRead(now);
    }
    const auto& read = app_.readContext();
    if (read.state == M::ReadState::ACTIVE)
        return;
    auto& r = reports_[channel_];
    r.readOutcome = read.outcome;
    if (!app_.readRefusal(r.refusal))
        r.refusal = ReadRefusal();
    const auto& a = table_.axes[channel_];
    L::ReadTarget current;
    bool passed = read.state == M::ReadState::SUCCEEDED && !read.invalidated &&
                 device_.target(channel_, current) && owner_.matchesChannel(read.target.channel, read.target.nodeGeneration) &&
                 M::sameBinding(read.target.channel.binding, current.channel.binding) && read.target.nodeGeneration == current.nodeGeneration;
    if (passed) {
        if (step_ == 2) {
            L::StateObservation status, monitors;
            passed = L::getStateBlock(read, L::StateBlock::STATUS, current, now, budgetUs_, status) &&
                     L::getStateBlock(read, L::StateBlock::MONITORS, current, now, budgetUs_, monitors);
            if (passed) {
                r.released = (monitors.monitor & L::MONITOR_RELEASED) != 0 &&
                             (status.statusword & L::STATUS_LOW_BITS) <= 1;
                r.releaseUs = monitors.window.earliestUs < status.window.earliestUs ?
                              monitors.window.earliestUs : status.window.earliestUs;
                compare(a.expectMode, 0x6061, 0, uint8_t(a.mode), status.modeRaw);
            }
        } else {
            // These values came from a completed, current, finite typed group. The comparison
            // is raw equality only; it cannot qualify a live PDO map or electrical input.
            for (unsigned i = 0; i < read.count; ++i) {
                const auto& v = read.values[i];
                if (step_ == 3 && v.object.index == 0x1017) {
                    r.heartbeatKnown = true; r.heartbeat = uint16_t(v.raw);
                    compare(a.expectHeartbeat, v.object.index, v.object.subindex, a.heartbeat, v.raw, a.heartbeatMin,
                            a.heartbeatMax);
                    // The read producer time sizes the lane's automatic evidence-age cap (begin()).
                    applyAge(channel_, now);
                } else if (step_ == 4 && (v.object.index == 0x6083 || v.object.index == 0x6084)) {
                    const bool accel = v.object.index == 0x6083;
                    compare(a.expectRamps, v.object.index, 0, accel ? a.accelerationMs : a.decelerationMs, v.raw,
                            accel ? a.accelerationMinMs : a.decelerationMinMs, accel ? a.accelerationMaxMs : a.decelerationMaxMs);
                } else if (step_ == 5 && v.object.subindex) {
                    compare(a.expectInputs, v.object.index, v.object.subindex, v.object.subindex == 1 ? a.inputPolarity : a.inputFunctions[v.object.subindex - 2], v.raw);
                } else if (step_ >= 6) {
                    const auto& map = step_ < 10 ? a.rpdo[step_ - 6] : a.tpdo[step_ - 10];
                    compare(step_ < 10 ? a.expectRpdo : a.expectTpdo, v.object.index, v.object.subindex,
                            v.object.subindex ? map.words[v.object.subindex - 1] : map.countRaw, v.raw);
                }
            }
        }
    }
    if (!app_.releaseRead())
        return;
    if (!passed) {
        finish(StartupOutcome::UNRESOLVED);
        return;
    }
    ++step_;
    startStep(now);
}
void StartupChecks::advance(uint64_t now, const CanRuntimeStatus& status, uint32_t commissioningNode) noexcept {
    if (!started_ || now < lastUs_ || now != owner_.lastTimeUs())
        return;
    advanced_ = true;
    commissioningNode_ = commissioningNode;
    lastUs_ = now;
    run(now, status, commissioningNode);
    noteWaits(now);
}
void StartupChecks::run(uint64_t now, const CanRuntimeStatus& status, uint32_t commissioningNode) noexcept {
    observe(now, status);
    if (phase_ == Phase::PASSIVE) {
        if (now < passiveUntil_)
            return;
        phase_ = Phase::START_AXIS;
    }
    if (phase_ == Phase::IDLE && pending_)
        phase_ = Phase::START_AXIS;
    if (phase_ == Phase::START_AXIS) {
        // A foreign retained result may exist when a reboot is noticed. Wait for its ordinary
        // settlement; never consume or clear somebody else's read or discovery context.
        if (app_.readContext().state != M::ReadState::EMPTY || device_.discovery().active() || device_.discovery().complete())
            return;
        if (!pending_) {
            phase_ = Phase::IDLE;
            initial_ = false;
            if (ready()) initialReady_ = true;
            return;
        }
        // A configuration change queues a recheck before its readback finishes. Even
        // between transfers the commissioning operation still owns the axis sequence.
        uint8_t next = 0;
        for (; next < AXIS_SETTINGS_CAPACITY; ++next)
            if ((pending_ & bit(next)) && table_.axes[next].nodeId != commissioningNode) break;
        if (next == AXIS_SETTINGS_CAPACITY)
            return;
        channel_ = next;
        pending_ &= uint8_t(~bit(channel_));
        auto& r = reports_[channel_];
        const bool heard = r.heard, rebooted = r.rebooted;
        new (&r) StartupAxisReport();
        r.heard = heard; r.rebooted = rebooted;
        applyAge(channel_, now); // A new check has read no producer time yet: the quiet or explicit cap.
        cutoffUs_ = budgetUs_ <= uint64_t(INT64_MAX) - now ? now + budgetUs_ : uint64_t(INT64_MAX);
        step_ = 0;
        startStep(now);
    } else if (phase_ == Phase::WAIT_STEP) {
        startStep(now);
    } else if (phase_ == Phase::DRAIN) {
        finishDrain(now);
    } else if (phase_ == Phase::DISCOVERY) {
        finishDiscovery(now);
    } else if (phase_ == Phase::READBACK) {
        finishReadback(now);
    }
}
} // namespace MotorControlCANExample
