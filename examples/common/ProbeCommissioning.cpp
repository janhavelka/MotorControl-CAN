// SPDX-License-Identifier: MIT
#include "ProbeCommissioning.h"
#include "SupervisedTransfer.h"
#include <new>

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace O = MotorControlCANOwner;
namespace {
M::Status refused(M::ReadError reason, const char* message) {
    return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(reason), message);
}
bool quietSync(const O::CanBusOwner& owner) {
    const auto r = owner.resources();
    return !r.syncArmed && !r.syncConflict && !r.syncPending && !r.syncTxPending &&
           !r.rpdoPending && !r.rpdoTxPending && !owner.pendingStartGeneration();
}
bool sameSequence(O::SequenceId a, O::SequenceId b) {
    return a.owner == b.owner && a.slot == b.slot && a.generation == b.generation;
}
bool sameReservation(const L::AxisReservation& a, const L::AxisReservation& b) {
    return a.owner == b.owner && a.sequence == b.sequence && a.generation == b.generation &&
           a.acquiredUs == b.acquiredUs && a.model == b.model &&
           a.target.nodeGeneration == b.target.nodeGeneration &&
           M::sameBinding(a.target.channel.binding, b.target.channel.binding) &&
           a.target.channel.clientToServerId == b.target.channel.clientToServerId &&
           a.target.channel.serverToClientId == b.target.channel.serverToClientId;
}
bool pristine(const L::CommunicationContext& c) {
    return c.state == L::CommunicationState::WRITING && c.outcome == M::ReadOutcome::NONE &&
           c.writeOutcome == M::ReadOutcome::NONE && !c.transmissionNoted && !c.effectsPossible &&
           !c.prerequisitesWithdrawn && !c.writeAcknowledged && !c.uncertain &&
           !c.writeEvidencePresent && !c.confirmationPresent && !c.readbackKnown &&
           !c.readbackMatched && c.stepStartedUs == c.startedUs;
}
bool pristine(const L::PersistenceContext& c) {
    return c.state == L::PersistenceState::WRITING && c.outcome == M::ReadOutcome::NONE &&
           c.execution == M::ActionExecution::NOT_TRANSMITTED && !c.transmissionNoted &&
           !c.effectsPossible && !c.prerequisitesWithdrawn && !c.uncertain && !c.attempts &&
           !c.writeEvidencePresent && !c.verificationKnown;
}
bool pristine(const L::Tpdo1ConfigurationContext& c) {
    return c.state == L::PdoConfigurationState::WRITING && c.outcome == M::ReadOutcome::NONE &&
           !c.cursor && !c.acknowledgedMask && !c.confirmedStep && !c.firstEffectStep &&
           !c.failedStep && !c.readbackCount && !c.transmissionNoted && !c.effectsPossible &&
           !c.uncertain && !c.mapConfirmed && !c.evidencePresent && !c.readbackStartedUs &&
           !c.readbackCompletedUs && c.stepStartedUs == c.startedUs;
}
bool ownTpdo1(const C::PdoRecord& record, const M::Binding& target) {
    M::Binding binding = record.map.route.binding;
    if (binding.configurationGeneration > target.configurationGeneration)
        return false;
    binding.configurationGeneration = target.configurationGeneration;
    return M::sameBinding(binding, target) &&
           record.map.route.layout.mapping.direction == C::PdoDirection::TPDO &&
           record.map.route.layout.mapping.number == 1;
}
} // namespace

ProbeCommissioning::ProbeCommissioning(O::CanBusOwner& owner, C::SdoClient& services,
                                       AxisSession& session, L::ReadTarget& current) noexcept
    : owner_(owner), services_(services), session_(session), current_(current) {}

M::Status ProbeCommissioning::armCommunication(const L::CommunicationContext& prepared) noexcept {
    if (kind_ != CommissioningKind::NONE || !pristine(prepared))
        return refused(M::ReadError::STATE,
                       "release the held context and supply pristine communication preparation");
    communication_ = prepared;
    kind_ = CommissioningKind::COMMUNICATION;
    return M::Ok();
}
M::Status ProbeCommissioning::armPersistence(const L::PersistenceContext& prepared) noexcept {
    if (kind_ != CommissioningKind::NONE || !pristine(prepared))
        return refused(M::ReadError::STATE,
                       "release the held context and supply pristine persistence preparation");
    persistence_ = prepared;
    kind_ = CommissioningKind::PERSISTENCE;
    return M::Ok();
}
M::Status ProbeCommissioning::armPdo(const L::Tpdo1ConfigurationContext& prepared) noexcept {
    if (kind_ != CommissioningKind::NONE || !pristine(prepared))
        return refused(M::ReadError::STATE,
                       "release the held context and supply pristine TPDO1 preparation");
    pdo_ = prepared;
    kind_ = CommissioningKind::PDO;
    return M::Ok();
}
const L::CommunicationContext* ProbeCommissioning::communication() const noexcept {
    return kind_ == CommissioningKind::COMMUNICATION ? &communication_ : nullptr;
}
const L::RpdoConfigurationContext* ProbeCommissioning::rpdo() const noexcept {
    return kind_ == CommissioningKind::RPDO ? &rpdo_ : nullptr;
}
const L::NodeSettingContext* ProbeCommissioning::nodeSetting() const noexcept {
    return kind_ == CommissioningKind::NODE_SETTING ? &node_ : nullptr;
}
const L::PersistenceContext* ProbeCommissioning::persistence() const noexcept {
    return kind_ == CommissioningKind::PERSISTENCE ? &persistence_ : nullptr;
}
const L::Tpdo1ConfigurationContext* ProbeCommissioning::pdo() const noexcept {
    return kind_ == CommissioningKind::PDO ? &pdo_ : nullptr;
}
bool ProbeCommissioning::timeValid(uint64_t now) const noexcept {
    return now >= lastUs_ && now >= owner_.lastTimeUs();
}
bool ProbeCommissioning::nativeActive() const noexcept {
    switch (kind_) {
    case CommissioningKind::COMMUNICATION:
        return communication_.state == L::CommunicationState::WRITING ||
               communication_.state == L::CommunicationState::AWAITING_CONFIRMATION ||
               communication_.state == L::CommunicationState::READING_BACK;
    case CommissioningKind::PERSISTENCE:
        return persistence_.state == L::PersistenceState::WRITING;
    case CommissioningKind::PDO:
        return pdo_.state == L::PdoConfigurationState::WRITING ||
               pdo_.state == L::PdoConfigurationState::READING_BACK;
    case CommissioningKind::NODE_SETTING:
        return node_.state == L::NodeSettingState::READING_BASELINE || node_.state == L::NodeSettingState::WRITING ||
               node_.state == L::NodeSettingState::READING_BACK || node_.confirmationActive;
    case CommissioningKind::RPDO:
        return rpdo_.state == L::PdoConfigurationState::WRITING ||
               rpdo_.state == L::PdoConfigurationState::READING_BACK;
    case CommissioningKind::NONE:
        return false;
    }
    return false;
}
bool ProbeCommissioning::active() const noexcept {
    return retained_ && (pending_ || nativeActive() || preparing_);
}
bool ProbeCommissioning::effectsPossible() const noexcept {
    switch (kind_) {
    case CommissioningKind::COMMUNICATION:
        return communication_.effectsPossible;
    case CommissioningKind::PERSISTENCE:
        return persistence_.effectsPossible;
    case CommissioningKind::PDO:
        return pdo_.effectsPossible;
    case CommissioningKind::NODE_SETTING:
        return node_.effectsPossible;
    case CommissioningKind::RPDO:
        return rpdo_.effectsPossible;
    case CommissioningKind::NONE:
        return false;
    }
    return false;
}
uint64_t ProbeCommissioning::deadline() const noexcept {
    switch (kind_) {
    case CommissioningKind::COMMUNICATION:
        return communication_.deadlineUs;
    case CommissioningKind::PERSISTENCE:
        return persistence_.deadlineUs;
    case CommissioningKind::PDO:
        return pdo_.deadlineUs;
    case CommissioningKind::NODE_SETTING:
        return node_.confirmationActive ? node_.confirmations[node_.confirmationsUsed - 1].deadlineUs
                                        : node_.deadlineUs;
    case CommissioningKind::RPDO:
        return rpdo_.deadlineUs;
    case CommissioningKind::NONE:
        return 0;
    }
    return 0;
}
uint32_t ProbeCommissioning::operation() const noexcept {
    switch (kind_) {
    case CommissioningKind::COMMUNICATION:
        return communication_.operation;
    case CommissioningKind::PERSISTENCE:
        return persistence_.operation;
    case CommissioningKind::PDO:
        return pdo_.operation;
    case CommissioningKind::NODE_SETTING:
        return node_.confirmationsUsed ? node_.confirmations[node_.confirmationsUsed - 1].operation : node_.operation;
    case CommissioningKind::RPDO:
        return rpdo_.operation;
    case CommissioningKind::NONE:
        return 0;
    }
    return 0;
}
const L::AxisReservation& ProbeCommissioning::reservation() const noexcept {
    switch (kind_) {
    case CommissioningKind::COMMUNICATION:
        return communication_.reservation;
    case CommissioningKind::PERSISTENCE:
        return persistence_.reservation;
    case CommissioningKind::PDO:
        return pdo_.reservation;
    case CommissioningKind::NODE_SETTING:
        return node_.reservation;
    case CommissioningKind::RPDO:
        return rpdo_.reservation;
    case CommissioningKind::NONE:
        return live_;
    }
    return live_;
}
int ProbeCommissioning::slot() const noexcept {
    const O::Sequence* held = owner_.sequence(session_.sequence());
    if (!held)
        return -1;
    for (uint8_t i = 0; i < C::SdoClient::CHANNELS; ++i) {
        const C::SdoChannel* route = services_.channel(i);
        if (route && M::sameBinding(route->binding, held->binding) &&
            route->clientToServerId == current_.channel.clientToServerId &&
            route->serverToClientId == current_.channel.serverToClientId)
            return i;
    }
    return -1;
}
bool ProbeCommissioning::reservationCurrent() const noexcept {
    if (!session_.isOpen() || !sameSequence(session_.sequence(), sequence_))
        return false;
    const O::Sequence* held = owner_.sequence(sequence_);
    const M::Binding& expected =
        ownerFollowed_ ? current_.channel.binding : live_.target.channel.binding;
    return held && held->acquiredUs == live_.acquiredUs && held->operation == operation() &&
           held->nodeGeneration == live_.target.nodeGeneration &&
           current_.nodeGeneration == live_.target.nodeGeneration &&
           M::sameBinding(held->binding, expected);
}
// A held setting's own evidence after it settled: the same reservation (sequence and acquisition), node epoch and
// configuration epoch as its readback. Unlike reservationCurrent it allows later operations on that shared
// reservation, the application's reads (ProbeApp::axis): they write nothing, and every typed configuration write
// advances the configuration epoch, which this still compares.
bool ProbeCommissioning::settingReservationCurrent() const noexcept {
    if (!session_.isOpen() || !sameSequence(session_.sequence(), sequence_))
        return false;
    const O::Sequence* held = owner_.sequence(sequence_);
    const M::Binding& expected =
        ownerFollowed_ ? current_.channel.binding : live_.target.channel.binding;
    return held && held->acquiredUs == live_.acquiredUs &&
           held->nodeGeneration == live_.target.nodeGeneration &&
           current_.nodeGeneration == live_.target.nodeGeneration &&
           M::sameBinding(held->binding, expected);
}
bool ProbeCommissioning::currentNmt(L::CommunicationNmt& output) const noexcept {
    const int channel = slot();
    const C::NodeSnapshot* node = channel < 0 ? nullptr : services_.node(uint8_t(channel));
    if (!node || node->exhausted || node->nmtOrderingUncertain || node->transitionPending)
        return false;
    L::CommunicationNmt candidate;
    candidate.known = node->nmtTime.present;
    if (candidate.known) {
        if (node->nmtTime.generation != node->route.generation)
            return false;
        candidate.state = node->nmt;
        candidate.time = node->nmtTime;
    }
    output = candidate;
    return true;
}
bool ProbeCommissioning::configurationEligible(uint64_t now) const noexcept {
    const int channel = slot();
    const O::Sequence* held = owner_.sequence(session_.sequence());
    return channel >= 0 && held &&
           services_.configurationEligible(uint8_t(channel), held->binding, now);
}

M::Status ProbeCommissioning::next(uint64_t now, L::PreparedRead& output) const noexcept {
    const L::AxisReservation& live = retained_ ? live_ : reservation();
    if (kind_ == CommissioningKind::PERSISTENCE)
        return L::nextPersistence(persistence_, live, current_.channel.binding, now, output);
    if (kind_ == CommissioningKind::NODE_SETTING)
        return L::nextNodeSetting(node_, live, current_.channel.binding, now, output);
    L::CommunicationNmt nmt;
    if (!currentNmt(nmt))
        return refused(M::ReadError::TARGET, "current qualified owner NMT evidence is unavailable");
    if (kind_ == CommissioningKind::COMMUNICATION)
        return L::nextCommunication(communication_, live, current_.channel.binding, nmt, now,
                                    output);
    if (kind_ == CommissioningKind::PDO && nmt.known)
        return L::nextPdoConfiguration(pdo_, live, current_.channel.binding, nmt.state, nmt.time,
                                       now, output);
    if (kind_ == CommissioningKind::RPDO && nmt.known)
        return L::nextPdoConfiguration(rpdo_, live, current_.channel.binding, nmt.state, nmt.time, now, output);
    return refused(M::ReadError::STATE,
                   "one prepared workflow and current Pre-operational evidence required");
}

M::Status ProbeCommissioning::request(CommissioningKind requested, uint64_t now,
                                      uint64_t cutoff) noexcept {
    if (!usesOwner(owner_) || kind_ != requested || retained_ || !session_.isOpen() ||
        session_.busy() || session_.clearBlocked())
        return refused(M::ReadError::STATE,
                       "matching armed workflow and idle open axis session required");
    const int channel = slot();
    if (channel >= 0 && unsigned(channel) < transferCount_ && transfers_[channel].busy())
        return refused(M::ReadError::STATE, "supervised transfer is busy");
    if (!timeValid(now) || cutoff <= now || cutoff != deadline())
        return refused(M::ReadError::TIME,
                       "request needs the original fixed future cutoff and monotonic time");
    const uint64_t started = requested == CommissioningKind::COMMUNICATION  ? communication_.startedUs
                             : requested == CommissioningKind::PERSISTENCE  ? persistence_.startedUs
                             : requested == CommissioningKind::NODE_SETTING ? node_.startedUs
                             : requested == CommissioningKind::RPDO         ? rpdo_.startedUs
                                                                            : pdo_.startedUs;
    const uint64_t serviced = requested == CommissioningKind::COMMUNICATION  ? communication_.servicedUs
                              : requested == CommissioningKind::PERSISTENCE  ? persistence_.servicedUs
                              : requested == CommissioningKind::NODE_SETTING ? node_.servicedUs
                              : requested == CommissioningKind::RPDO         ? rpdo_.servicedUs
                                                                             : pdo_.servicedUs;
    if (started != now || serviced != now)
        return refused(M::ReadError::TIME, "request must use the actual external preparation time");
    const O::SequenceId id = session_.sequence();
    const O::Sequence* held = owner_.sequence(id);
    L::AxisReservation actual;
    const M::Status currentReservation = sessionReservation(actual);
    if (!currentReservation)
        return currentReservation;
    if (!sameReservation(actual, reservation()) || operation() != session_.nextOperation())
        return refused(M::ReadError::CORRELATION,
                       "prepared workflow names another owner reservation or operation");
    L::PreparedRead work;
    const M::Status checked = next(now, work);
    if (!checked)
        return checked;
    // The node setting reads its 2203 baseline first; every other workflow starts with its download.
    const C::SdoDirection first =
        requested == CommissioningKind::NODE_SETTING ? C::SdoDirection::UPLOAD : C::SdoDirection::DOWNLOAD;
    if (!work.ready || work.transfer.direction != first)
        return refused(M::ReadError::STATE,
                       "pristine workflow must yield its first explicit step");
    if (requested != CommissioningKind::PERSISTENCE && !configurationEligible(now))
        return M::Status(M::Err::UNSUPPORTED, static_cast<int32_t>(M::ReadError::TARGET),
                         "ordinary node premises for later configuration migration required");
    // Fix round f2 (F-H1): a factory restore may rewrite the loop selector, subdivision and current at once, so
    // it goes only to a drive whose prepared 2100 report is released (the configuration evidence report's S5),
    // as the bench route's `Tf`. The library itself refuses only running, alarm and undocumented bits.
    if (requested == CommissioningKind::PERSISTENCE && persistence_.kind == L::PersistenceKind::FACTORY_RESTORE &&
        !(persistence_.before.monitors.monitor & L::MONITOR_RELEASED))
        return refused(M::ReadError::STATE, "factory restore refused unless 2100 reports released");
    const uint8_t producer = held->producer;
    if (session_.beginOperation(cutoff, now) != operation())
        return refused(M::ReadError::STATE, "session cannot begin the exact prepared operation");
    live_ = actual;
    sequence_ = id;
    producer_ = producer;
    submittedBinding_ = current_.channel.binding;
    retained_ = true;
    pending_ = withdrawn_ = ownerFollowed_ = sessionFollowed_ = snapshotsWithdrawn_ = false;
    completionPresent_ = false;
    bindingStatus_ = M::Ok();
    lastUs_ = now;
    return M::Ok();
}
M::Status ProbeCommissioning::sessionReservation(L::AxisReservation& output) const noexcept {
    const O::SequenceId id = session_.sequence();
    const O::Sequence* held = owner_.sequence(id);
    if (!held || !M::sameBinding(session_.binding(), current_.channel.binding) ||
        !M::sameBinding(held->binding, current_.channel.binding) ||
        held->nodeGeneration != current_.nodeGeneration ||
        !owner_.matchesChannel(current_.channel, current_.nodeGeneration))
        return refused(M::ReadError::TARGET,
                       "commissioning target or actual session reservation is stale");
    L::AxisReservation actual;
    actual.target = current_;
    actual.model = session_.model(); // The prepared plan must agree with the existing model fact.
    actual.owner = owner_.identity();
    actual.sequence = uint32_t(id.slot) + 1;
    actual.generation = id.generation;
    actual.acquiredUs = held->acquiredUs;
    output = actual;
    return M::Ok();
}
M::Status ProbeCommissioning::startPersistence(const PersistencePlan& plan, uint64_t now,
                                               uint64_t cutoff) noexcept {
    if (!usesOwner(owner_) || kind_ != CommissioningKind::NONE || !session_.isOpen() ||
        session_.busy() || session_.clearBlocked())
        return refused(M::ReadError::STATE, "no held workflow and an idle open axis session required");
    if (!timeValid(now) || cutoff <= now)
        return refused(M::ReadError::TIME, "a future cutoff and monotonic time are required");
    // The review first, so that a set guard without its record reads nothing.
    const M::Status admitted = L::validatePersistenceReview(plan.review, current_, plan.review.kind);
    if (!admitted)
        return admitted;
    L::AxisReservation actual;
    const M::Status currentReservation = sessionReservation(actual);
    if (!currentReservation)
        return currentReservation;
    if (!plan.maximumAgeUs || !plan.attemptOrdinal ||
        !plan.reads.responseTimeoutUs)
        return refused(M::ReadError::ARGUMENT, "persistence plan needs budgets, an age cap and an attempt number");
    const uint32_t first = session_.nextOperation();
    if (!first || first > UINT32_MAX - 3)
        return refused(M::ReadError::STATE, "operation identities exhausted");
    plan_ = plan;
    planDeadlineUs_ = cutoff;
    plannedOperation_ = first + 3; // Three reads, then the write.
    prepareStep_ = 0;
    preparationStatus_ = M::Ok();
    const M::Status started = startPrerequisite(now);
    if (!started)
        return started;
    kind_ = CommissioningKind::PERSISTENCE;
    retained_ = preparing_ = true;
    readPending_ = withdrawn_ = false;
    completionPresent_ = false;
    bindingStatus_ = M::Ok();
    lastUs_ = now;
    return M::Ok();
}
M::Status ProbeCommissioning::startNodeSetting(const NodeSettingPlan& plan, uint64_t now, uint64_t cutoff) noexcept {
    if (!usesOwner(owner_) || kind_ != CommissioningKind::NONE || !session_.isOpen() || session_.busy() ||
        session_.clearBlocked())
        return refused(M::ReadError::STATE, "no held workflow and an idle open axis session required");
    if (!timeValid(now) || cutoff <= now)
        return refused(M::ReadError::TIME, "a future cutoff and monotonic time are required");
    // Every statement named before anything is read: the library checks them again at preparation.
    if (!plan.review.dipAttestationRecord || plan.review.dipState > 31 || !plan.review.routeBackRecord ||
        (!plan.request.restore && !plan.request.node) || plan.request.node > 127 || !plan.maximumAgeUs ||
        !plan.reads.responseTimeoutUs)
        return refused(M::ReadError::ARGUMENT, "node setting needs its node, DIP and route-back records and budgets");
    if (plan.request.restore && (!recordedBaseline_.known ||
        baselineGeneration_ != current_.channel.binding.bindingGeneration))
        return refused(M::ReadError::ARGUMENT, "a restore needs a node baseline for this binding");
    L::AxisReservation actual;
    const M::Status currentReservation = sessionReservation(actual);
    if (!currentReservation)
        return currentReservation;
    const uint32_t first = session_.nextOperation();
    if (!first || first > UINT32_MAX - 1)
        return refused(M::ReadError::STATE, "operation identities exhausted");
    nodePlan_ = plan;
    if (plan.request.restore)
        nodePlan_.request.recorded = recordedBaseline_; // The library checks the drive, bus and value.
    nodePlan_.review.target = current_;
    nodePlan_.review.configured = L::NodeSet();
    for (uint8_t i = 0; i < C::SdoClient::CHANNELS; ++i) // Every node this interface is configured for.
        if (const C::SdoChannel* route = services_.channel(i))
            if (route->binding.endpoint.bus == current_.channel.binding.endpoint.bus &&
                route->binding.endpoint.address < 128)
                nodePlan_.review.configured.words[route->binding.endpoint.address / 32] |=
                    1u << (route->binding.endpoint.address % 32);
    plan_ = PersistencePlan();
    plan_.reads = plan.reads;
    planDeadlineUs_ = cutoff;
    plannedOperation_ = first + 1; // The state read, then the write.
    prepareStep_ = 1;              // STATUS and MONITORS only.
    preparationStatus_ = M::Ok();
    const M::Status started = startPrerequisite(now);
    if (!started)
        return started;
    kind_ = CommissioningKind::NODE_SETTING;
    retained_ = preparing_ = true;
    readPending_ = withdrawn_ = false;
    completionPresent_ = false;
    bindingStatus_ = M::Ok();
    lastUs_ = now;
    return M::Ok();
}
// What every RPDO check declares (prompt 61, S25): every node of the configured SDO channels with its EDS default TPDO
// and other RPDO identifiers, every non-extended PDO route the services know, and every entry of the application's
// list on this bus. With live, the target node's eight words replace that node's entries and are declared as read.
// The RPDO being set is left out in every form: this setting replaces whatever it holds. False when one does not fit.
bool ProbeCommissioning::rpdoIdentifiers(const L::RpdoConfigurationRequest& request, bool live,
                                         L::RpdoInterfaceIdentifiers& output) const noexcept {
    const uint32_t bus = current_.channel.binding.endpoint.bus, node = current_.channel.binding.endpoint.address;
    L::RpdoInterfaceIdentifiers ids;
    bool overflow = false; // An identifier that does not fit is never dropped from the collision check.
    const auto declare = [&](uint32_t id) {
        if (!id || id > 0x7ff)
            return;
        for (uint8_t i = 0; i < ids.pdoCount; ++i)
            if (ids.pdoIds[i] == id)
                return; // Already declared; a repeat would only take capacity.
        if (ids.pdoCount < L::RPDO_DECLARED_PDO_IDS)
            ids.pdoIds[ids.pdoCount++] = uint16_t(id);
        else
            overflow = true;
    };
    for (uint8_t i = 0; i < C::SdoClient::CHANNELS; ++i)
        if (const C::SdoChannel* route = services_.channel(i)) {
            const uint32_t n = route->binding.endpoint.address;
            if (n < 1 || n > 127)
                continue;
            ids.nodes.words[n / 32] |= 1u << (n % 32);
            for (uint32_t k = 0; k < 4; ++k) { // EDS defaults: TPDOs, and the other RPDOs of every node.
                declare(0x180 + 0x100 * k + n);
                if (n != node || k + 1 != request.number)
                    declare(0x200 + 0x100 * k + n);
            }
        }
    for (uint8_t i = 0; i < C::SdoClient::PDO_ROUTES; ++i)
        if (const C::PdoRecord* record = services_.pdo(i))
            if (!record->map.route.extended)
                declare(record->map.route.cobId);
    const KeptPdoIdentifiers& kept = *identifiers_;
    if (kept.count > KeptPdoIdentifiers::CAPACITY)
        return false;
    for (uint8_t i = 0; i < kept.count; ++i) {
        const KeptPdoIdentifiers::Entry& entry = kept.entries[i];
        if (entry.bus != bus || (live && entry.node == node) ||
            (entry.node == node && !entry.transmit && entry.number == request.number))
            continue;
        declare(entry.cobId);
    }
    if (live)
        for (unsigned k = 0; k < RPDO_LIVE_READS; ++k)
            if (k + 1 != request.number && !(liveCobIds_[k] & (1u << 29))) // A 29-bit frame is never 11-bit.
                declare(liveCobIds_[k] & 0x7ff);
    if (overflow)
        return false;
    output = ids;
    return true;
}
M::Status ProbeCommissioning::startRpdo(const RpdoPlan& plan, uint64_t now, uint64_t cutoff) noexcept {
    if (!usesOwner(owner_) || kind_ != CommissioningKind::NONE || !session_.isOpen() || session_.busy() ||
        session_.clearBlocked())
        return refused(M::ReadError::STATE, "no held workflow and an idle open axis session required");
    if (!timeValid(now) || cutoff <= now)
        return refused(M::ReadError::TIME, "a future cutoff and monotonic time are required");
    if (!identifiers_)
        return refused(M::ReadError::ARGUMENT, "the application's PDO identifier list is not attached");
    L::AxisReservation actual;
    const M::Status currentReservation = sessionReservation(actual);
    if (!currentReservation)
        return currentReservation;
    L::CommunicationNmt nmt;
    if (!currentNmt(nmt) || !nmt.known)
        return refused(M::ReadError::TARGET, "current qualified Pre-operational evidence required");
    const uint32_t first = session_.nextOperation();
    if (!first || first > UINT32_MAX - RPDO_LIVE_READS)
        return refused(M::ReadError::STATE, "operation identities exhausted");
    if ((plan.review.targetTrialRecord || plan.review.shutdownTrialRecord) && !quietSync(owner_))
        return refused(M::ReadError::STATE, "RPDO trial requires exclusive, disarmed SYNC");
    RpdoPlan p = plan;
    p.review.target = current_;
    L::RpdoInterfaceIdentifiers ids;
    if (!rpdoIdentifiers(p.request, false, ids))
        return refused(M::ReadError::ARGUMENT, "more PDO identifiers in use than the RPDO collision check can hold");
    // Check known allocations before the first upload. The live sweep can reveal more collisions.
    const M::Status checked =
        L::checkRpdoConfiguration(actual, p.review, p.request, ids, nmt.state, nmt.time,
                                  first + RPDO_LIVE_READS, now, cutoff, p.write, p.maximumAgeUs);
    if (!checked)
        return checked;
    rpdoPlan_ = p;
    shutdownPhase_ = ShutdownPhase::READY;
    shutdownGeneration_ = 0;
    planDeadlineUs_ = cutoff;
    plannedOperation_ = first + RPDO_LIVE_READS; // Eight live reads, then the writes.
    prepareStep_ = 0;
    preparationStatus_ = M::Ok();
    rpdoAdded_ = false;
    kind_ = CommissioningKind::RPDO; // startPrerequisite reads the RPDO's live words.
    const M::Status started = startPrerequisite(now);
    if (!started) {
        kind_ = CommissioningKind::NONE;
        new (static_cast<void*>(&liveRead_)) L::CommunicationReadContext();
        return started;
    }
    retained_ = preparing_ = true;
    readPending_ = withdrawn_ = false;
    completionPresent_ = false;
    bindingStatus_ = M::Ok();
    lastUs_ = now;
    return M::Ok();
}
// S25: the live words are read; check them, build the list this setting leaves, prepare with every identifier
// declared and request at once. The list is published only when the request succeeds, in one copy.
M::Status ProbeCommissioning::finishRpdoPreparation(uint64_t now) noexcept {
    L::AxisReservation actual;
    M::Status s = sessionReservation(actual);
    if (s && session_.nextOperation() != plannedOperation_)
        s = refused(M::ReadError::CORRELATION, "another operation began during the RPDO live reads");
    L::CommunicationNmt nmt;
    if (s && (!currentNmt(nmt) || !nmt.known))
        s = refused(M::ReadError::TARGET, "current qualified Pre-operational evidence required");
    if (!s)
        return failPreparation(s);
    const L::RpdoConfigurationRequest& wanted = rpdoPlan_.request;
    const uint32_t bus = current_.channel.binding.endpoint.bus, node = current_.channel.binding.endpoint.address;
    KeptPdoIdentifiers next;
    const KeptPdoIdentifiers& kept = *identifiers_;
    for (uint8_t i = 0; i < kept.count && i < KeptPdoIdentifiers::CAPACITY; ++i)
        if (kept.entries[i].bus != bus || kept.entries[i].node != node) // This node's entries: the live words.
            next.entries[next.count++] = kept.entries[i];
    bool fits = true, added = false;
    const auto keep = [&](uint16_t id, uint8_t number, bool transmit) {
        for (uint8_t i = 0; i < next.count; ++i) {
            const KeptPdoIdentifiers::Entry& entry = next.entries[i];
            if (entry.bus == bus && entry.node == node && entry.number == number && entry.transmit == transmit &&
                entry.cobId == id)
                return false;
        }
        if (next.count == KeptPdoIdentifiers::CAPACITY) {
            fits = false;
            return false;
        }
        KeptPdoIdentifiers::Entry& entry = next.entries[next.count++];
        entry.bus = bus;
        entry.node = node;
        entry.cobId = id;
        entry.number = number;
        entry.transmit = transmit;
        return true;
    };
    for (unsigned k = 0; k < RPDO_LIVE_READS; ++k) {
        const uint32_t raw = liveCobIds_[k];
        if (raw & (1u << 29))
            continue; // A 29-bit frame never carries an 11-bit identifier.
        if (raw & 0x1ffff800u)
            return failPreparation(refused(M::ReadError::VALUE, "a live PDO COB-ID has bits 11..28 set in an 11-bit word"));
        const bool transmit = k >= 4;
        const uint32_t id = raw & 0x7ff, standard = (transmit ? 0x180 : 0x200) + 0x100 * (k % 4) + node;
        if (id && id != standard) // The EDS defaults are declared anyway.
            keep(uint16_t(id), uint8_t(k % 4 + 1), transmit);
    }
    added = keep(wanted.cobId, wanted.number, false); // Reserve both IDs until full readback.
    if (!fits)
        return failPreparation(refused(M::ReadError::ARGUMENT,
                                       "the PDO identifier list cannot take this node's live identifiers and the new one"));
    L::RpdoInterfaceIdentifiers ids;
    if (!rpdoIdentifiers(wanted, true, ids))
        return failPreparation(refused(M::ReadError::ARGUMENT,
                                       "more PDO identifiers in use than the RPDO collision check can hold"));
    s = L::prepareRpdoConfiguration(rpdo_, actual, rpdoPlan_.review, wanted, ids, nmt.state, nmt.time,
                                    plannedOperation_, now, planDeadlineUs_, rpdoPlan_.write, rpdoPlan_.maximumAgeUs);
    if (!s)
        return failPreparation(s);
    preparing_ = false;
    retained_ = false; // Requested exactly as an armed pristine context.
    s = request(CommissioningKind::RPDO, now, planDeadlineUs_);
    if (!s) {
        retained_ = true;
        preparing_ = true; // failPreparation clears it with the context.
        return failPreparation(s);
    }
    *identifiers_ = next;
    rpdoAdded_ = added;
    return M::Ok();
}
M::Status ProbeCommissioning::sendRpdo(uint8_t number, L::RpdoControlword word, uint64_t now, uint64_t cutoff,
                                       O::RpdoRequestId& output) noexcept {
    return submitRpdo(number, word, 0, 0, 0, now, cutoff, output);
}
M::Status ProbeCommissioning::trialOperational(uint64_t now) const noexcept {
    L::CommunicationNmt nmt;
    if (!currentNmt(nmt) || !nmt.known || nmt.state != C::NmtState::OPERATIONAL)
        return refused(M::ReadError::STATE, "RPDO trial needs an observed Operational heartbeat");
    const auto& t = nmt.time;
    const uint64_t first = t.receivedTimeKnown ? t.receivedUs : t.receivedEarliestUs;
    const uint64_t last = t.receivedTimeKnown ? t.receivedUs : t.receivedLatestUs;
    if (t.receivedTimeKnown == t.receiveBoundsKnown || first < rpdo_.readbackCompletedUs || first > last ||
        last > t.processedUs || t.processedUs > now || now - first > rpdo_.maximumAgeUs)
        return refused(M::ReadError::TIME, "need fresh Operational evidence after the trial map readback");
    return M::Ok();
}
M::Status ProbeCommissioning::sendTargetMarker(uint32_t trial, int32_t pulses, uint64_t now, uint64_t cutoff,
                                               O::RpdoRequestId& output) noexcept {
    if (!trial || !quietSync(owner_))
        return refused(M::ReadError::STATE, "target marker requires an isolated trial and disarmed SYNC");
    const auto ready = trialOperational(now);
    if (!ready) return ready;
    return submitRpdo(2, L::RpdoControlword{}, trial, pulses, 0, now, cutoff, output);
}
bool ProbeCommissioning::shutdownSyncAllowed(uint64_t now) const noexcept {
    return shutdownTrial() && retained_ && !active() && timeValid(now) && rpdo_.mapConfirmed &&
           (shutdownPhase_ == ShutdownPhase::READY || shutdownPhase_ == ShutdownPhase::SENT) &&
           settingReservationCurrent() && trialOperational(now);
}
M::Status ProbeCommissioning::sendShutdownTrial(uint32_t trial, uint32_t released, uint64_t now, uint64_t cutoff,
                                                O::RpdoRequestId& output) noexcept {
    if (!shutdownTrial() || !trial || !released || !quietSync(owner_) ||
        (shutdownPhase_ != ShutdownPhase::READY && shutdownPhase_ != ShutdownPhase::PRIMED))
        return refused(M::ReadError::STATE, "need unused RPDO4 trial, fresh 8050 release and quiet SYNC");
    const auto ready = trialOperational(now);
    if (!ready) return ready;
    const auto sent = submitRpdo(4, L::RpdoControlword::SHUTDOWN, trial, 0, released, now, cutoff, output);
    if (sent) {
        shutdownPhase_ = ShutdownPhase::SUBMITTED;
        shutdownGeneration_ = output.generation;
    }
    return sent;
}
M::Status ProbeCommissioning::reviewTargetInspection(const AxisSession& session, uint32_t trial, uint64_t now,
                                                     const C::SdoTransfer* upload) noexcept {
    if (&session != &session_ || kind_ != CommissioningKind::RPDO || !retained_ || active() ||
        !timeValid(now) || !trial || trial != rpdo_.review.targetTrialRecord ||
        !settingReservationCurrent() || !quietSync(owner_))
        return refused(M::ReadError::STATE, "need the held RPDO2 trial and disarmed SYNC");
    L::RpdoConfigurationResult map;
    if (!L::getRpdoConfiguration(rpdo_, live_, current_.channel.binding, now, map) ||
        map.number != 2 || map.count != 1 || map.words[0] != L::RPDO_TARGET_POSITION_WORD ||
        map.transmissionType != 1 || map.eventTimer != 1000)
        return refused(M::ReadError::TARGET, "confirmed target-only RPDO2 required");
    L::CommunicationNmt nmt;
    if (!currentNmt(nmt) || !nmt.known ||
        (nmt.state != C::NmtState::PRE_OPERATIONAL && nmt.state != C::NmtState::OPERATIONAL))
        return refused(M::ReadError::STATE, "need observed Pre-operational or Operational state");
    const auto& t = nmt.time;
    const uint64_t first = t.receivedTimeKnown ? t.receivedUs : t.receivedEarliestUs;
    const uint64_t last = t.receivedTimeKnown ? t.receivedUs : t.receivedLatestUs;
    if (t.receivedTimeKnown == t.receiveBoundsKnown || first > last || last > t.processedUs ||
        t.processedUs > now || now - first > rpdo_.maximumAgeUs ||
        (nmt.state == C::NmtState::OPERATIONAL && first < rpdo_.readbackCompletedUs))
        return refused(M::ReadError::TIME, "need fresh NMT evidence for target inspection");
    if (!upload)
        return M::Ok();
    const auto* held = owner_.sequence(sequence_);
    if (!held || upload->operation != held->operation || upload->request != held->operation ||
        upload->step != 1 || upload->direction != C::SdoDirection::UPLOAD || upload->index != 0x607a ||
        upload->subindex || upload->size != 4 || upload->uploadSize != C::SdoUploadSize::EXACT ||
        !upload->requireUploadReview || upload->readEffect != C::SdoReadEffect::UNQUALIFIED ||
        !grantNodeSetting(*upload, now))
        return refused(M::ReadError::STATE, "exact target upload grant refused");
    return M::Ok();
}
M::Status ProbeCommissioning::submitRpdo(uint8_t number, L::RpdoControlword word, uint32_t trial, int32_t pulses,
                                        uint32_t released,
                                        uint64_t now, uint64_t cutoff, O::RpdoRequestId& output) noexcept {
    if (kind_ != CommissioningKind::RPDO || !retained_ || active() || !timeValid(now) ||
        rpdo_.state != L::PdoConfigurationState::SUCCEEDED || rpdo_.request.number != number)
        return refused(M::ReadError::STATE, "a held RPDO setting of that number confirmed by readback is required");
    // The owner still holds the setting's reservation on the same node epoch; a boot-up after the readback
    // ends it even when the application has already moved its target to the new epoch.
    if (!settingReservationCurrent())
        return refused(M::ReadError::TARGET, "the RPDO setting's reservation or node epoch is no longer current");
    const int channel = slot();
    const C::SdoChannel* route = channel < 0 ? nullptr : services_.channel(uint8_t(channel));
    const C::NodeSnapshot* node = channel < 0 ? nullptr : services_.node(uint8_t(channel));
    if (!route || !node)
        return refused(M::ReadError::TARGET, "the RPDO's route is no longer configured");
    M::Frame frame;
    const M::Status built = released
        ? L::prepareRpdoShutdownTrial(frame, rpdo_, live_, current_.channel.binding, node->route.generation, now,
                                      trial, released)
        : trial
        ? L::prepareRpdoTargetMarker(frame, rpdo_, live_, current_.channel.binding, node->route.generation, now,
                                     trial, pulses)
        : L::prepareRpdoControlword(frame, rpdo_, live_, current_.channel.binding, node->route.generation, now, word);
    if (!built)
        return built;
    O::RpdoWork work;
    work.binding = route->binding;
    work.nodeGeneration = node->route.generation;
    work.frame = frame;
    // The checked builders above allow only a target marker or 0006/000B on the confirmed single-field map.
    work.syncPolicy = trial ? O::RpdoSyncPolicy::ISOLATED_TRIAL : O::RpdoSyncPolicy::ASYNCHRONOUS;
    work.expiresUs = cutoff;
    O::RpdoRequestId id;
    if (owner_.admitRpdo(work, now, id) != O::BusAdmission::ACCEPTED)
        return refused(M::ReadError::STATE, "the owner refused the RPDO frame");
    output = id;
    lastUs_ = now;
    return M::Ok();
}
M::Status ProbeCommissioning::confirmNodeSetting(L::NodeSettingCandidate which, uint64_t now, uint64_t cutoff) noexcept {
    if (kind_ != CommissioningKind::NODE_SETTING || !retained_ || active() || !timeValid(now))
        return refused(M::ReadError::STATE, "a held settled node setting is required");
    if (!settingReservationCurrent() || !followOwner(now))
        return refused(M::ReadError::TARGET, "the node setting needs a current, retired route");
    return beginNodeConfirmation(node_, which, now, cutoff);
}
M::Status ProbeCommissioning::beginNodeConfirmation(L::NodeSettingContext& retained, L::NodeSettingCandidate which,
                                                   uint64_t now, uint64_t cutoff) noexcept {
    const bool resume = &retained != &node_;
    L::AxisReservation actual;
    if ((resume && kind_ != CommissioningKind::NONE) || !usesOwner(owner_) || !timeValid(now) ||
        !session_.isOpen() || session_.busy() || session_.clearBlocked() || !sessionReservation(actual) ||
        actual.owner != retained.reservation.owner || actual.model != retained.reservation.model)
        return refused(M::ReadError::TARGET, "idle candidate session on the same owner required");
    if (resume && recordedBaseline_.known && !retained.request.restore &&
        (!M::sameBinding(recordedBaseline_.target.channel.binding, retained.baseline.target.channel.binding) ||
         recordedBaseline_.target.nodeGeneration != retained.baseline.target.nodeGeneration ||
         recordedBaseline_.requestedNode != retained.baseline.requestedNode ||
         recordedBaseline_.raw != retained.baseline.raw))
        return refused(M::ReadError::TARGET, "candidate already holds a different node baseline");
    const int channel = slot();
    const uint32_t next = session_.nextOperation();
    if (!next || channel < 0 || !owner_.localTxRetired(uint8_t(channel)))
        return refused(M::ReadError::STATE, "previous handoff must retire before confirmation");
    const uint64_t previous = retained.servicedUs;
    const M::Status armed = L::prepareNodeSettingConfirmation(retained, current_, which, now, cutoff, next);
    if (!armed)
        return armed;
    if (session_.beginOperation(cutoff, now) != next) {
        retained.confirmationActive = false;
        retained.confirmations[--retained.confirmationsUsed] = L::NodeSettingConfirmation();
        retained.servicedUs = previous;
        return refused(M::ReadError::STATE, "candidate session cannot start confirmation");
    }
    if (resume) {
        node_ = retained;
        kind_ = CommissioningKind::NODE_SETTING;
        retained_ = resumedNode_ = ownerFollowed_ = sessionFollowed_ = true;
        preparationStatus_ = bindingStatus_ = M::Ok();
    }
    live_ = actual;
    sequence_ = session_.sequence();
    // An unsent slot has no completion. Keep the write's abort only in writeEvidence.
    pending_ = withdrawn_ = completionPresent_ = false;
    lastUs_ = now;
    return M::Ok();
}
bool ProbeCommissioning::grantNodeSetting(const C::SdoTransfer& t, uint64_t now) noexcept {
    const int channel = slot();
    if (channel < 0)
        return false;
    if (grantOperation_ == t.operation && grantStep_ == t.step)
        return true;
    uint32_t authorization = 0, operation = 0;
    services_.lastExperiment(uint8_t(channel), authorization, operation);
    if (authorization == UINT32_MAX)
        return false;
    const bool granted =
        t.direction == C::SdoDirection::UPLOAD
            ? services_.authorizeUploadExperiment(uint8_t(channel), t, current_.nodeGeneration, authorization + 1, now)
            : services_.authorizeDownloadExperiment(uint8_t(channel), t, current_.nodeGeneration, authorization + 1,
                                                    now);
    if (granted) {
        grantOperation_ = t.operation;
        grantStep_ = t.step;
    }
    return granted;
}
L::ReadContext& ProbeCommissioning::prerequisite() noexcept {
    if (kind_ == CommissioningKind::RPDO)
        return liveRead_.read;
    return prepareStep_ == 0 ? prior_.identity : prepareStep_ == 1 ? prior_.state : prior_.configuration.read;
}
M::Status ProbeCommissioning::startPrerequisite(uint64_t now) noexcept {
    const uint32_t operation = session_.beginOperation(planDeadlineUs_, now);
    if (!operation)
        return refused(M::ReadError::STATE, "session cannot begin a commissioning prerequisite read");
    L::ReadOptions declared = plan_.reads;
    declared.identityWidths = L::IdentityWidths::DECLARED_U16;
    declared.countWidths = L::CountWidths::DECLARED_U8;
    declared.pdoNumber = 0;
    const uint8_t blocks = uint8_t((1u << unsigned(L::StateBlock::STATUS)) |
                                   (1u << unsigned(L::StateBlock::MONITORS)));
    if (kind_ == CommissioningKind::RPDO) { // S25: 1400..1403:01, then 1800..1803:01, each word alone.
        L::ReadOptions live = rpdoPlan_.write;
        live.identityWidths = L::IdentityWidths::DECLARED_U16;
        live.countWidths = L::CountWidths::DECLARED_U8;
        live.pdoNumber = uint8_t(prepareStep_ % 4 + 1);
        return L::prepareCommunicationRead(liveRead_, current_, operation, now, planDeadlineUs_, live,
                                           prepareStep_ < 4 ? L::CommunicationGroup::RPDO_COB_ID
                                                            : L::CommunicationGroup::TPDO_COB_ID);
    }
    return prepareStep_ == 0
               ? L::prepareIdentity(prior_.identity, current_, operation, now, planDeadlineUs_, plan_.reads)
           : prepareStep_ == 1
               ? L::prepareState(prior_.state, current_, operation, now, planDeadlineUs_, declared, blocks)
               : L::prepareDriverRead(prior_.configuration, current_, operation, now, planDeadlineUs_,
                                      declared, L::DriverGroup::MOTION_PARAMETERS);
}
M::Status ProbeCommissioning::failPreparation(const M::Status& status) noexcept {
    preparationStatus_ = status ? refused(M::ReadError::STATE, "commissioning preparation ended") : status;
    preparing_ = readPending_ = false;
    new (static_cast<void*>(&persistence_)) L::PersistenceContext();
    new (static_cast<void*>(&node_)) L::NodeSettingContext();
    new (static_cast<void*>(&rpdo_)) L::RpdoConfigurationContext();
    return preparationStatus_;
}
// One live word through the checked getter; its own frame, apart from the preparation that follows.
M::Status ProbeCommissioning::publishLiveCobId(uint64_t now) noexcept {
    L::CommunicationObservation observed;
    const M::Status published = L::getCommunication(liveRead_, current_, now, 0, observed);
    if (published) {
        liveCobIds_[prepareStep_] = observed.communication.cobIdRaw;
        if (prepareStep_ + 1u == rpdoPlan_.request.number) {
            rpdoPlan_.review.originalCobId = observed.communication.cobIdRaw;
            rpdoPlan_.review.cobIdSource = observed.fields[0];
        }
    }
    return published;
}
M::Status ProbeCommissioning::servicePreparation(uint64_t now) noexcept {
    L::ReadContext& read = prerequisite();
    if (readPending_) {
        C::SdoCompletion terminal;
        if (!session_.settle(terminal))
            return M::Ok(); // The owner settles it under the read's own deadline.
        readPending_ = false;
        completion_ = terminal;
        completionPresent_ = true;
        const M::Status consumed = L::advanceRead(read, terminal, now);
        if (!consumed)
            return failPreparation(consumed);
    }
    if (withdrawn_)
        return failPreparation(refused(M::ReadError::STATE, "commissioning preparation cancelled"));
    if (now >= planDeadlineUs_)
        return failPreparation(refused(M::ReadError::TIME, "commissioning preparation reached its cutoff"));
    if (read.state == M::ReadState::ACTIVE) {
        L::PreparedRead work;
        const M::Status yielded = L::nextRead(read, now, work);
        if (!yielded)
            return failPreparation(yielded);
        if (!work.ready)
            return M::Ok();
        // The RPDO command is the authority for exactly its live reads, each a reviewed one-use upload.
        if (kind_ == CommissioningKind::RPDO && !grantNodeSetting(work.transfer, now))
            return failPreparation(refused(M::ReadError::STATE, "the channel refused an RPDO live read's one-use grant"));
        const O::BusAdmission admitted = session_.admitPrepared(work.transfer, now);
        if (admitted == O::BusAdmission::RESULTS_FULL)
            return M::Ok();
        if (admitted != O::BusAdmission::ACCEPTED)
            return failPreparation(refused(M::ReadError::STATE, "owner refused a commissioning prerequisite read"));
        readPending_ = true;
        return M::Ok();
    }
    if (read.state != M::ReadState::SUCCEEDED)
        return failPreparation(read.status ? refused(M::ReadError::STATE, "commissioning prerequisite read failed")
                                           : read.status);
    if (kind_ == CommissioningKind::RPDO) {
        const M::Status published = publishLiveCobId(now);
        if (!published)
            return failPreparation(published);
        if (prepareStep_ + 1u < RPDO_LIVE_READS) {
            ++prepareStep_;
            const M::Status started = startPrerequisite(now);
            return started ? M::Ok() : failPreparation(started);
        }
        return finishRpdoPreparation(now);
    }
    if (prepareStep_ < 2 && kind_ != CommissioningKind::NODE_SETTING) {
        ++prepareStep_;
        const M::Status started = startPrerequisite(now);
        return started ? M::Ok() : failPreparation(started);
    }
    // Every read completed: prepare at this time and request at once, as an external arm would.
    L::AxisReservation actual;
    M::Status s = sessionReservation(actual);
    if (s && session_.nextOperation() != plannedOperation_)
        s = refused(M::ReadError::CORRELATION, "another operation began during the commissioning reads");
    const bool node = kind_ == CommissioningKind::NODE_SETTING;
    if (s && node)
        s = L::prepareNodeSetting(node_, actual, nodePlan_.review, nodePlan_.request, prior_.state, plannedOperation_,
                                  now, planDeadlineUs_, nodePlan_.write, nodePlan_.maximumAgeUs);
    else if (s)
        s = plan_.review.kind == L::PersistenceKind::SAVE
                ? L::prepareSave(persistence_, actual, current_, plan_.review, prior_, plannedOperation_,
                                 plan_.attemptOrdinal, now, planDeadlineUs_, plan_.write, plan_.maximumAgeUs)
                : L::prepareFactoryRestore(persistence_, actual, current_, plan_.review, prior_,
                                           plannedOperation_, plan_.attemptOrdinal, now, planDeadlineUs_,
                                           plan_.write, plan_.maximumAgeUs);
    if (!s)
        return failPreparation(s);
    preparing_ = false;
    retained_ = false; // Requested exactly as an armed pristine context.
    s = request(node ? CommissioningKind::NODE_SETTING : CommissioningKind::PERSISTENCE, now, planDeadlineUs_);
    if (!s) {
        retained_ = true;
        preparing_ = true; // failPreparation clears it with the context.
        return failPreparation(s);
    }
    return M::Ok();
}
M::Status ProbeCommissioning::requestCommunication(uint64_t now, uint64_t cutoff) noexcept {
    return request(CommissioningKind::COMMUNICATION, now, cutoff);
}
M::Status ProbeCommissioning::requestPersistence(uint64_t now, uint64_t cutoff) noexcept {
    return request(CommissioningKind::PERSISTENCE, now, cutoff);
}
M::Status ProbeCommissioning::requestPdo(uint64_t now, uint64_t cutoff) noexcept {
    return request(CommissioningKind::PDO, now, cutoff);
}

M::Status ProbeCommissioning::withdraw(M::ReadOutcome reason, uint64_t now) noexcept {
    switch (kind_) {
    case CommissioningKind::COMMUNICATION:
        return L::advanceCommunication(communication_, reason, now);
    case CommissioningKind::PERSISTENCE:
        return L::advancePersistence(persistence_, reason, now);
    case CommissioningKind::PDO:
        return L::advancePdoConfiguration(pdo_, reason, now);
    case CommissioningKind::NODE_SETTING:
        return L::advanceNodeSetting(node_, reason, now);
    case CommissioningKind::RPDO:
        return L::advancePdoConfiguration(rpdo_, reason, now);
    case CommissioningKind::NONE:
        return refused(M::ReadError::STATE, "no commissioning workflow to withdraw");
    }
    return refused(M::ReadError::STATE, "unknown commissioning workflow");
}
M::Status ProbeCommissioning::withdrawSnapshots(uint64_t now) noexcept {
    if (snapshotsWithdrawn_)
        return M::Ok();
    const int channel = slot();
    const C::NodeSnapshot* node = channel < 0 ? nullptr : services_.node(uint8_t(channel));
    if (!node)
        return refused(M::ReadError::TARGET,
                       "current adapter node required to withdraw commissioning caches");
    if (kind_ != CommissioningKind::PDO &&
        !services_.invalidateProducerInterval(uint8_t(channel), node->route, now))
        return refused(M::ReadError::TARGET, "could not withdraw effective producer timing");
    const M::Binding& original = live_.target.channel.binding;
    for (uint8_t i = 0; i < C::SdoClient::PDO_ROUTES; ++i) {
        const C::PdoRecord* record = services_.pdo(i);
        if (!record)
            continue;
        const M::Endpoint& endpoint = record->map.route.binding.endpoint;
        const bool affected = kind_ == CommissioningKind::PDO
                                  ? ownTpdo1(*record, original)
                                  : endpoint.bus == original.endpoint.bus &&
                                        endpoint.address == original.endpoint.address;
        if (affected && !services_.invalidatePdo(i, true, now))
            return refused(M::ReadError::TARGET,
                           "could not withdraw affected PDO map/sample evidence");
    }
    snapshotsWithdrawn_ = true;
    return M::Ok();
}

bool ProbeCommissioning::trialAllowsDownload(const C::SdoTransfer& transfer) const noexcept {
    if (kind_ != CommissioningKind::RPDO || !pending_ || !sameDownload(expected_, transfer) ||
        !(rpdo_.review.targetTrialRecord || rpdo_.review.shutdownTrialRecord))
        return true;
    return !withdrawn_ && quietSync(owner_);
}

bool ProbeCommissioning::preflight(O::SequenceId sequence, const C::SdoTransfer& transfer,
                                   uint64_t now) noexcept {
    if (!retained_ || !pending_ || withdrawn_ || !nativeActive() || !snapshotsWithdrawn_ ||
        !timeValid(now) || !sameSequence(sequence, sequence_) ||
        !sameDownload(expected_, transfer) || !session_.ownsDownload(sequence, transfer) ||
        !reservationCurrent() || !trialAllowsDownload(transfer))
        return false;
    if (kind_ != CommissioningKind::PERSISTENCE && !configurationEligible(now)) {
        bindingStatus_ =
            refused(M::ReadError::TARGET, "migration premises changed before commissioning TX");
        return false;
    }
    M::Status status;
    if (kind_ == CommissioningKind::PERSISTENCE) {
        status = L::notePersistenceTransmission(persistence_, live_, current_.channel.binding, now);
    } else if (kind_ == CommissioningKind::NODE_SETTING) {
        status = L::noteNodeSettingTransmission(node_, live_, current_.channel.binding, now);
    } else {
        L::CommunicationNmt nmt;
        if (!currentNmt(nmt)) {
            bindingStatus_ = refused(M::ReadError::TARGET,
                                     "actual NMT evidence changed before commissioning TX");
            return false;
        }
        status =
            kind_ == CommissioningKind::RPDO
                ? (nmt.known ? L::notePdoConfigurationTransmission(rpdo_, live_, current_.channel.binding, nmt.state,
                                                                   nmt.time, now)
                             : refused(M::ReadError::TARGET, "RPDO write requires observed Pre-operational"))
            : kind_ == CommissioningKind::COMMUNICATION
                ? L::noteCommunicationTransmission(communication_, live_, current_.channel.binding,
                                                   nmt, now)
            : nmt.known
                ? L::notePdoConfigurationTransmission(pdo_, live_, current_.channel.binding,
                                                      nmt.state, nmt.time, now)
                : refused(M::ReadError::TARGET, "TPDO1 write requires observed Pre-operational");
    }
    if (!status) {
        bindingStatus_ = status;
        return false;
    }
    submittedBinding_ = current_.channel.binding;
    return true;
}

M::Status ProbeCommissioning::followOwner(uint64_t now) noexcept {
    if (!effectsPossible() || ownerFollowed_)
        return M::Ok();
    const int channel = slot();
    if (channel < 0 || !owner_.localTxRetired(uint8_t(channel))) {
        bindingStatus_ = refused(M::ReadError::STATE,
                                 "previous commissioning controller handoff is not retired");
        return bindingStatus_;
    }
    // An idle session follows in place on the same reservation: an RPDO send still needs that reservation, and
    // the application's reads on the new epoch share it (ProbeApp::axis). A busy one leaves the owner to follow
    // alone, as before, and finishBinding later closes and reopens it. Either way nothing is sent.
    if (!reservationCurrent() ||
        (!session_.followHostConfiguration(current_.channel.binding, now) &&
         !owner_.advanceConfiguration(sequence_, current_.channel.binding, now))) {
        bindingStatus_ = refused(M::ReadError::TARGET,
                                 "owner cannot follow withdrawn commissioning configuration");
        return bindingStatus_;
    }
    ownerFollowed_ = true;
    bindingStatus_ = M::Ok();
    return M::Ok();
}

M::Status ProbeCommissioning::service(uint64_t now) noexcept {
    if (!timeValid(now))
        return refused(M::ReadError::TIME, "commissioning time precedes application or owner time");
    if (!retained_)
        return M::Ok();
    lastUs_ = now;
    if (preparing_)
        return servicePreparation(now);
    if (pending_) {
        if (managedWrite_) {
            auto ticket = session_.pendingRequest();
            auto sequence = sequence_;
            if (managedWrite_->follow(owner_,ticket,sequence,now,withdrawn_,&session_)) return M::Ok();
        }
        C::SdoCompletion terminal;
        if (!session_.settle(terminal))
            return M::Ok();
        completion_ = terminal;
        completionPresent_ = true;
        pending_ = false;
        // This frozen submission binding correlates the terminal only. A reboot/route change
        // must not erase native failure evidence; reservationCurrent still forbids further work.
        M::Status consumed;
        switch (kind_) {
        case CommissioningKind::COMMUNICATION:
            consumed =
                L::advanceCommunication(communication_, live_, submittedBinding_, terminal, now);
            break;
        case CommissioningKind::PERSISTENCE:
            consumed = L::advancePersistence(persistence_, live_, submittedBinding_, terminal, now);
            break;
        case CommissioningKind::PDO:
            consumed = L::advancePdoConfiguration(pdo_, live_, submittedBinding_, terminal, now);
            break;
        case CommissioningKind::NODE_SETTING: {
            // Correlate with the frozen write reservation even after switching sessions.
            const L::AxisReservation original = node_.reservation;
            consumed = L::advanceNodeSetting(node_, original, terminal, now);
            break;
        }
        case CommissioningKind::RPDO:
            consumed = L::advancePdoConfiguration(rpdo_, live_, submittedBinding_, terminal, now);
            break;
        case CommissioningKind::NONE:
            consumed =
                refused(M::ReadError::STATE, "pending terminal has no commissioning context");
            break;
        }
        if (!consumed) {
            bindingStatus_ = consumed;
            if (nativeActive())
                withdraw(M::ReadOutcome::INVALIDATED, now);
        } else if (nativeActive() && withdrawn_) {
            withdraw(M::ReadOutcome::CANCELLED, now);
        }
        if (managedWrite_ && !nativeActive()) {
            const auto outcome = kind_ == CommissioningKind::COMMUNICATION ? communication_.status :
                                 kind_ == CommissioningKind::PDO ? pdo_.status : rpdo_.status;
            managedWrite_->finish(outcome,now,withdrawn_);
            managedWrite_ = nullptr;
        }
        return consumed;
    }
    if (!nativeActive())
        return M::Ok();
    if (now >= deadline())
        return withdraw(M::ReadOutcome::DEADLINE, now);
    if (withdrawn_)
        return withdraw(M::ReadOutcome::CANCELLED, now);
    if (!reservationCurrent())
        return withdraw(M::ReadOutcome::INVALIDATED, now);
    const int channel = slot();
    if (channel < 0)
        return withdraw(M::ReadOutcome::INVALIDATED, now);
    if (!owner_.localTxRetired(uint8_t(channel)))
        return M::Ok();
    const bool communicationConfirmation =
        kind_ == CommissioningKind::COMMUNICATION &&
        communication_.state == L::CommunicationState::AWAITING_CONFIRMATION;
    const bool pdoReadback = kind_ == CommissioningKind::PDO &&
                             pdo_.state == L::PdoConfigurationState::READING_BACK &&
                             !ownerFollowed_;
    // Node setting: the readback is at the epoch the download advanced to; the owner follows first.
    if (((kind_ == CommissioningKind::NODE_SETTING && node_.state == L::NodeSettingState::READING_BACK) ||
         (kind_ == CommissioningKind::RPDO && rpdo_.state == L::PdoConfigurationState::READING_BACK)) &&
        !ownerFollowed_) {
        const M::Status followed = followOwner(now);
        if (!followed) {
            withdraw(M::ReadOutcome::INVALIDATED, now);
            return followed;
        }
    }
    if (communicationConfirmation || pdoReadback) {
        const M::Status followed = followOwner(now);
        if (!followed) {
            withdraw(M::ReadOutcome::INVALIDATED, now);
            return followed;
        }
        if (communicationConfirmation) {
            L::CommunicationNmt nmt;
            const M::Status prepared =
                currentNmt(nmt)
                    ? L::prepareCommunicationConfirmation(communication_, live_, current_, nmt, now)
                    : refused(M::ReadError::TARGET,
                              "actual NMT evidence unavailable for communication confirmation");
            if (!prepared) {
                bindingStatus_ = prepared;
                withdraw(M::ReadOutcome::INVALIDATED, now);
            }
            return prepared;
        }
        return M::Ok(); // New-epoch read permission is supplied outside this service phase.
    }
    L::PreparedRead work;
    const M::Status yielded = next(now, work);
    if (!yielded) {
        bindingStatus_ = yielded;
        withdraw(M::ReadOutcome::INVALIDATED, now);
        return yielded;
    }
    if (!work.ready)
        return M::Ok();
    if (kind_ == CommissioningKind::RPDO && (rpdoPlan_.review.targetTrialRecord || shutdownTrial()) &&
        !quietSync(owner_)) {
        bindingStatus_ = refused(M::ReadError::STATE, "SYNC activity interrupted the RPDO trial");
        withdraw(M::ReadOutcome::INVALIDATED, now);
        return bindingStatus_;
    }
    if (work.transfer.direction == C::SdoDirection::DOWNLOAD &&
        kind_ != CommissioningKind::PERSISTENCE && !configurationEligible(now)) {
        bindingStatus_ = refused(M::ReadError::TARGET,
                                 "migration premises changed before commissioning admission");
        withdraw(M::ReadOutcome::INVALIDATED, now);
        return bindingStatus_;
    }
    const auto retry = kind_ == CommissioningKind::COMMUNICATION ? communication_.retryClass :
                       kind_ == CommissioningKind::PDO ? pdo_.retryClass :
                       kind_ == CommissioningKind::RPDO ? rpdo_.retryClass : M::RetryClass::NOT_REPEATABLE;
    const bool setting = retry == M::RetryClass::IDEMPOTENT_SETTING && work.transfer.direction == C::SdoDirection::DOWNLOAD;
    if (setting && !managedWrite_ && channel >= 0 && unsigned(channel) < transferCount_ && transfers_[channel].busy()) {
        bindingStatus_ = refused(M::ReadError::STATE, "supervised transfer is busy");
        withdraw(M::ReadOutcome::INVALIDATED, now);
        return bindingStatus_;
    }
    // The node setting's and the RPDO setting's console commands are the authority for exactly their transfers.
    if ((kind_ == CommissioningKind::NODE_SETTING || kind_ == CommissioningKind::RPDO) &&
        !grantNodeSetting(work.transfer, now)) {
        withdraw(M::ReadOutcome::INVALIDATED, now);
        bindingStatus_ = refused(M::ReadError::STATE, "the channel refused the node setting's one-use grant");
        return bindingStatus_;
    }
    const O::BusAdmission admitted = setting ? session_.admitPreparedSetting(work.transfer,now) :
                                               session_.admitPrepared(work.transfer,now);
    if (admitted == O::BusAdmission::RESULTS_FULL)
        return M::Ok();
    if (admitted != O::BusAdmission::ACCEPTED) {
        withdraw(M::ReadOutcome::INVALIDATED, now);
        bindingStatus_ =
            refused(M::ReadError::STATE, "owner refused exact commissioning service; actual "
                                         "one-use permission and current route required");
        return bindingStatus_;
    }
    expected_ = work.transfer;
    submittedBinding_ = current_.channel.binding;
    pending_ = true;
    if (supervisor_ && !managedWrite_ && work.transfer.direction == C::SdoDirection::DOWNLOAD) {
        if (retry == M::RetryClass::IDEMPOTENT_SETTING && unsigned(channel) < transferCount_ &&
            transfers_[channel].begin(*supervisor_,unsigned(channel),retry,deadline(),now)) {
            managedWrite_ = &transfers_[channel];
            managedWrite_->admitted(session_.pendingRequest(),work.transfer);
        }
    }
    if (work.transfer.direction == C::SdoDirection::DOWNLOAD && !snapshotsWithdrawn_) {
        const M::Status invalidated = withdrawSnapshots(now);
        if (!invalidated) {
            withdrawn_ = true; // Exact guard refuses it; its own owner terminal still settles.
            bindingStatus_ = invalidated;
            return invalidated;
        }
    }
    return M::Ok();
}

bool ProbeCommissioning::cancel(uint64_t now) noexcept {
    if (!active() || !timeValid(now))
        return false;
    withdrawn_ = true;
    lastUs_ = now;
    if (preparing_) {
        if (!readPending_) // A read in flight settles first; nothing is written either way.
            failPreparation(refused(M::ReadError::STATE, "commissioning preparation cancelled"));
        return true;
    }
    if (!pending_)
        withdraw(M::ReadOutcome::CANCELLED, now);
    return true;
}
M::Status ProbeCommissioning::finishBinding(uint64_t now) noexcept {
    if (!timeValid(now))
        return refused(M::ReadError::TIME,
                       "commissioning follow time precedes application or owner time");
    if (!retained_ || active())
        return refused(M::ReadError::STATE,
                       "settled commissioning result required before binding follow");
    if (!effectsPossible() || sessionFollowed_)
        return M::Ok();
    const M::Status followed = followOwner(now);
    if (!followed)
        return followed;
    if (session_.busy() || !reservationCurrent() || !session_.close()) {
        bindingStatus_ = refused(M::ReadError::STATE,
                                 "commissioning session cannot close for configuration follow");
        return bindingStatus_;
    }
    if (!session_.open(current_, live_.model, producer_, now)) {
        bindingStatus_ =
            refused(M::ReadError::TARGET, "commissioning session cannot reopen on current target");
        return bindingStatus_;
    }
    sessionFollowed_ = true;
    lastUs_ = now;
    bindingStatus_ = M::Ok();
    return M::Ok();
}
// The drive facts are exactly prepareNodeSetting's restore checks (the same bus, the node it was read on or the
// node its setting requested); nothing stricter is invented and none is dropped. The restore checks them again.
bool ProbeCommissioning::adoptNodeBaseline(const L::NodeSettingBaseline& baseline) noexcept {
    const M::Binding& actual = current_.channel.binding;
    const M::Binding& read = baseline.target.channel.binding;
    if (kind_ != CommissioningKind::NONE || retained_ || preparing_ || !preparationStatus_.isOk() ||
        recordedBaseline_.known || !baseline.known || read.endpoint.bus != actual.endpoint.bus ||
        (actual.endpoint.address != read.endpoint.address && actual.endpoint.address != baseline.requestedNode))
        return false;
    recordedBaseline_ = baseline;
    baselineGeneration_ = actual.bindingGeneration;
    baselineRetired_ = false;
    return true;
}
// A partial change can leave either identifier disabled. Drop the old allocation only after
// full readback, or the newly reserved one if no download could have left.
void ProbeCommissioning::keepRpdo() noexcept {
    if (!identifiers_ || rpdo_.state == L::PdoConfigurationState::EMPTY)
        return; // Ended before its request: nothing was published.
    const M::Binding& binding = rpdo_.reservation.target.channel.binding;
    const bool confirmed = rpdo_.state == L::PdoConfigurationState::SUCCEEDED && rpdo_.mapConfirmed && !rpdo_.uncertain;
    const bool unwritten = !rpdo_.effectsPossible && rpdoAdded_;
    if (!confirmed && !unwritten)
        return;
    KeptPdoIdentifiers& kept = *identifiers_;
    uint8_t count = 0;
    for (uint8_t i = 0; i < kept.count && i < KeptPdoIdentifiers::CAPACITY; ++i) {
        const KeptPdoIdentifiers::Entry entry = kept.entries[i];
        const bool same = entry.bus == binding.endpoint.bus && entry.node == binding.endpoint.address &&
                          !entry.transmit && entry.number == rpdo_.request.number;
        if (same && (entry.cobId == rpdo_.request.cobId) == unwritten)
            continue; // The readback replaced it, or no write left to put it there.
        kept.entries[count++] = entry;
    }
    kept.count = count;
}
bool ProbeCommissioning::release() noexcept {
    if (kind_ == CommissioningKind::NONE || active())
        return false;
    if (managedWrite_) {
        managedWrite_->finish(bindingStatus_,lastUs_,true);
        managedWrite_ = nullptr;
    }
    switch (kind_) {
    case CommissioningKind::COMMUNICATION:
        new (static_cast<void*>(&communication_)) L::CommunicationContext();
        break;
    case CommissioningKind::PERSISTENCE:
        new (static_cast<void*>(&persistence_)) L::PersistenceContext();
        break;
    case CommissioningKind::PDO:
        new (static_cast<void*>(&pdo_)) L::Tpdo1ConfigurationContext();
        break;
    case CommissioningKind::NODE_SETTING: {
        // A new setting's baseline is what a later restore writes back. A restore never replaces it with
        // another value, but one that ended STORED (acknowledged and read back equal on the original route)
        // has written it back, so it is retired: an application keeping a copy can drop it (2026-12-11, the S2
        // console's close refused "baseline" for the rest of the boot). A failed or uncertain restore keeps it.
        // A rebuilt helper receives the way back only after the identified candidate
        // answered. An unsuccessful confirmation cannot replace a local baseline.
        bool answeredHere = false;
        for (unsigned i = 0; i < node_.confirmationsUsed; ++i) {
            const auto& slot = node_.confirmations[i];
            if (slot.answer == L::NodeSettingAnswer::ANSWERED &&
                slot.target.nodeGeneration == current_.nodeGeneration &&
                M::sameBinding(slot.target.channel.binding, current_.channel.binding))
                answeredHere = true;
        }
        if (!node_.request.restore && node_.baseline.known && (!resumedNode_ || answeredHere)) {
            recordedBaseline_ = node_.baseline;
            baselineGeneration_ = current_.channel.binding.bindingGeneration;
            baselineRetired_ = false;
        } else if (!resumedNode_ && node_.request.restore && node_.state == L::NodeSettingState::STORED && !node_.uncertain) {
            recordedBaseline_ = L::NodeSettingBaseline();
            baselineGeneration_ = 0;
            baselineRetired_ = true;
        }
        resumedNode_ = false;
        new (static_cast<void*>(&node_)) L::NodeSettingContext();
        break;
    }
    case CommissioningKind::RPDO:
        keepRpdo();
        new (static_cast<void*>(&rpdo_)) L::RpdoConfigurationContext();
        break;
    case CommissioningKind::NONE:
        break;
    }
    kind_ = CommissioningKind::NONE;
    retained_ = pending_ = withdrawn_ = ownerFollowed_ = sessionFollowed_ = false;
    snapshotsWithdrawn_ = completionPresent_ = false;
    preparing_ = readPending_ = false;
    preparationStatus_ = M::Ok();
    plannedOperation_ = 0;
    prepareStep_ = 0;
    grantOperation_ = 0;
    grantStep_ = 0;
    rpdoAdded_ = false;
    new (static_cast<void*>(&liveRead_)) L::CommunicationReadContext();
    live_ = L::AxisReservation();
    sequence_ = O::SequenceId();
    expected_ = C::SdoTransfer();
    completion_ = C::SdoCompletion();
    submittedBinding_ = M::Binding();
    return true;
}
} // namespace MotorControlCANExample
