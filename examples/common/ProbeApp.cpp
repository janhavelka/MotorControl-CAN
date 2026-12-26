// SPDX-License-Identifier: MIT
#include "ProbeApp.h"
#include "ProbeCommissioning.h"
#include "SupervisedTransfer.h"
#include "RuntimeNodeTable.h"
#include "ProbeDevice.h"
#include <MotorControlCAN/profiles/lichuan_c/Communication.h>

namespace MotorControlCANExample {
using MotorControlCANOwner::BusAdmission;
using MotorControlCANOwner::BusRequest;
using MotorControlCANOwner::Cancel;
using MotorControlCANOwner::Completion;
using MotorControlCANOwner::Sequence;
using MotorControlCANOwner::ServiceBudget;
namespace M = MotorControlCAN;
namespace L = MotorControlCAN::LICHUAN_C;
static_assert(L::READ_FIELDS <= UINT8_MAX, "Every read step must fit the retained refusal");
const char* readAdmissionName(BusAdmission reason) noexcept {
    switch (reason) {
    case BusAdmission::ACCEPTED: return "ACCEPTED";
    case BusAdmission::INVALID: return "INVALID";
    case BusAdmission::EXPIRED: return "EXPIRED";
    case BusAdmission::RESULTS_FULL: return "RESULTS_FULL";
    case BusAdmission::IDS_EXHAUSTED: return "IDS_EXHAUSTED";
    case BusAdmission::INHIBITED: return "INHIBITED";
    case BusAdmission::NO_LISTENER: return "NO_LISTENER";
    case BusAdmission::NO_TRANSPORT: return "NO_TRANSPORT";
    case BusAdmission::INVALID_BINDING: return "INVALID_BINDING";
    case BusAdmission::ROUTE_BLOCKED: return "ROUTE_BLOCKED";
    case BusAdmission::NMT_BLOCKED: return "NMT_BLOCKED";
    case BusAdmission::URGENT_FULL: return "URGENT_FULL";
    }
    return "UNKNOWN";
}

bool ProbeApp::followSelectionConfiguration(const L::ReadTarget& previous,
                                            const L::ReadTarget& current) noexcept {
    if (!selected_ || previous.channel.binding.configurationGeneration == UINT32_MAX)
        return false;
    const auto sameRoute = [](const L::ReadTarget& a, const L::ReadTarget& b) {
        return a.nodeGeneration == b.nodeGeneration &&
               M::sameBinding(a.channel.binding, b.channel.binding) &&
               a.channel.clientToServerId == b.channel.clientToServerId &&
               a.channel.serverToClientId == b.channel.serverToClientId;
    };
    L::ReadTarget next = previous;
    ++next.channel.binding.configurationGeneration;
    if (!sameRoute(target_, previous) || !sameRoute(next, current) ||
        !owner_.matchesChannel(current.channel, current.nodeGeneration) ||
        !axis(current.channel.binding))
        return false;
    target_ = current;
    return true;
}
namespace {
bool same(SequenceId a, SequenceId b) {
    return a.owner == b.owner && a.slot == b.slot && a.generation == b.generation;
}
struct ReadPreparation {
    L::ReadKind kind;
    const L::ReadTarget& target;
    uint32_t operation;
    uint64_t now;
    uint64_t deadline;
    const L::ReadOptions& options;
    uint8_t mask;
};
// The public communication context owns exactly the same read lifecycle. Keep its
// bounded preparation frame out of requestAt, which holds the owner reservation.
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#elif defined(_MSC_VER)
__declspec(noinline)
#endif
M::Status prepareMappingRead(L::DriverContext& output, const ReadPreparation& request) {
    L::CommunicationReadContext candidate;
    const auto group = request.kind == L::ReadKind::RPDO_MAPPING ? L::CommunicationGroup::RPDO_MAPPING
                                                                : L::CommunicationGroup::TPDO_MAPPING;
    const auto status = L::prepareCommunicationRead(candidate, request.target, request.operation,
            request.now, request.deadline, request.options, group);
    if (status)
        output.read = candidate.read;
    return status;
}
M::Status prepareRead(L::DriverContext& output, const ReadPreparation& request) {
    const L::ReadKind kind = request.kind;
    const L::ReadTarget& target = request.target;
    const uint32_t operation = request.operation;
    const uint64_t now = request.now, deadline = request.deadline;
    const L::ReadOptions& options = request.options;
    switch (kind) {
    case L::ReadKind::PROBE:
        return L::prepareProbe(output.read, target, operation, now, deadline, options);
    case L::ReadKind::IDENTITY:
        return L::prepareIdentity(output.read, target, operation, now, deadline, options);
    case L::ReadKind::CONFIG:
        return L::prepareConfig(output.read, target, operation, now, deadline, options);
    case L::ReadKind::STATE:
        return L::prepareState(output.read, target, operation, now, deadline, options,
                               request.mask);
    default:
        break;
    }
    L::DriverGroup group;
    switch (kind) {
    case L::ReadKind::DRIVER:
        group = L::DriverGroup::DRIVER;
        break;
    case L::ReadKind::DRIVER_SOFT_LIMITS:
        group = L::DriverGroup::SOFT_LIMITS;
        break;
    case L::ReadKind::DRIVER_MOTION_PARAMETERS:
        group = L::DriverGroup::MOTION_PARAMETERS;
        break;
    case L::ReadKind::IO_INPUT_CONFIGURATION:
        group = L::DriverGroup::IO_INPUT_CONFIGURATION;
        break;
    case L::ReadKind::IO_OUTPUT_CONFIGURATION:
        group = L::DriverGroup::IO_OUTPUT_CONFIGURATION;
        break;
    case L::ReadKind::IO_INPUT_FILTERS:
        group = L::DriverGroup::IO_INPUT_FILTERS;
        break;
    case L::ReadKind::IO_OUTPUT_COMMAND:
        group = L::DriverGroup::IO_OUTPUT_COMMAND;
        break;
    case L::ReadKind::CONTROL:
        group = L::DriverGroup::CONTROL;
        break;
    case L::ReadKind::TUNING_CURRENT_HOLDING:
        group = L::DriverGroup::TUNING_CURRENT_HOLDING;
        break;
    case L::ReadKind::TUNING_FILTER_POSITION:
        group = L::DriverGroup::TUNING_FILTER_POSITION;
        break;
    case L::ReadKind::TUNING_LOOP_GAINS:
        group = L::DriverGroup::TUNING_LOOP_GAINS;
        break;
    case L::ReadKind::TUNING_EDS_GAINS:
        group = L::DriverGroup::TUNING_EDS_GAINS;
        break;
    case L::ReadKind::VELOCITY_TARGET:
        group = L::DriverGroup::VELOCITY_TARGET;
        break;
    case L::ReadKind::POSITION_TARGET:
        group = L::DriverGroup::POSITION_TARGET;
        break;
    case L::ReadKind::HOMING:
        group = L::DriverGroup::HOMING;
        break;
    case L::ReadKind::HALT_OPTION:
        group = L::DriverGroup::HALT_OPTION;
        break;
    case L::ReadKind::PERSISTENCE:
        group = L::DriverGroup::PERSISTENCE;
        break;
    default:
        return M::Status(M::Err::UNSUPPORTED, 0, "read kind has no application route");
    }
    return L::prepareDriverRead(output, target, operation, now, deadline, options, group);
}
// Inlining this 1944-byte target candidate into the owner-reservation frame breaches
// the measured 2048-byte target frame limit. Keep the two bounded frames separate.
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#elif defined(_MSC_VER)
__declspec(noinline)
#endif
M::Status
ordinaryReadPolicy(const ReadPreparation& request) {
    L::DriverContext candidate;
    const M::Status prepared = prepareRead(candidate, request);
    if (!prepared)
        return prepared;
    for (unsigned i = 0; i < candidate.read.count; ++i)
        if (candidate.read.values[i].object.readEffect != L::ReadEffect::ACCEPTED_UNQUALIFIED)
            return M::Status(M::Err::UNSUPPORTED, static_cast<int32_t>(M::ReadError::READ_EFFECT),
                             "Q20: read plan contains an object outside DEC-1; "
                             "reviewed acquisition required");
    return M::Ok();
}
} // namespace
ProbeApp::ProbeApp(CanBusOwner& owner, ProbePlatform& platform) noexcept
    : owner_(owner), platform_(platform) {}
void ProbeApp::attachTransferSupervisor(NodeSupervisor& supervisor, SupervisedTransfer* rows, unsigned count) noexcept {
    supervisor_ = &supervisor;
    transfers_ = rows;
    transferCount_ = rows ? count : 0;
    for (unsigned i = 0; i < transferCount_; ++i) rows[i].attachApplication(*this);
}
bool ProbeApp::setReadRepeatPermissions(const L::RepeatPermission* records, size_t count) noexcept {
    if (driverRead_.read.state == M::ReadState::ACTIVE || (!records && count) || count > L::REPEAT_PERMISSIONS) return false;
    for (size_t i = 0; i < count; ++i) {
        if (!records[i].index || !records[i].record) return false;
        for (size_t k = 0; k < i; ++k)
            if (records[k].index == records[i].index && records[k].subindex == records[i].subindex) return false;
    }
    permissions_ = records;
    permissionCount_ = count;
    return true;
}
M::Status checkNodeProduct(const L::IdentityObservation& observed, const L::ReadTarget& current,
                           const L::IdentityValues& expected, uint64_t now, uint64_t maximumAge) noexcept {
    L::IdentityCheck comparison;
    const auto checked = L::checkIdentity(comparison, observed, current, expected, L::IdentityBasis::MEASURED, now);
    if (!checked) return checked;
    if (maximumAge && now - observed.window.earliestUs > maximumAge)
        return M::Status(M::Err::INVALID_CONFIG, 0, "table_product_identity_stale");
    return comparison.expectedMatch ? M::Ok() : M::Status(M::Err::UNSUPPORTED, 0, "table_product_identity_mismatch");
}
bool ProbeApp::nodeWorkAllowed(uint32_t address) const noexcept {
    for (unsigned i = 0; i < RuntimeNodeTable::CAPACITY; ++i) {
        const auto* entry = nodeTable_ ? nodeTable_->entry(i) : nullptr;
        if (entry && (!address || entry->nodeId == address) && !entry->enabled) return false;
        const auto* row = supervisor_ ? supervisor_->status(i) : nullptr;
        if (row && row->configured && (!address || row->nodeId == address) && supervisor_->unavailable(i))
            return false;
    }
    return true;
}
void ProbeApp::setNodeTable(const RuntimeNodeTable& table) noexcept {
    if (nodeTable_ == &table) return;
    for (auto& witness : products_) witness = ProductWitness();
    nodeTable_ = &table;
}
bool ProbeApp::declaredTarget(const L::ReadTarget& current) const noexcept {
    const auto& binding = current.channel.binding;
    const unsigned slot = binding.logicalAxisId - 1;
    const auto* row = nodeTable_->entry(slot);
    return row && nodeTable_->controlled(slot) && row->nodeId == binding.endpoint.address &&
        row->generation == binding.bindingGeneration && owner_.matchesChannel(current.channel, current.nodeGeneration);
}
M::Status ProbeApp::checkDeclaredProduct(const L::ReadTarget& current, const L::IdentityObservation& observed,
                                         uint64_t now, uint64_t maximumAge) noexcept {
    if (!nodeTable_) return M::Ok();
    if (!declaredTarget(current))
        return M::Status(M::Err::INVALID_CONFIG, 0, "table_controlled_binding_required");
    const auto& binding = current.channel.binding;
    const unsigned slot = binding.logicalAxisId - 1;
    const auto checked = checkNodeProduct(observed, current, nodeTable_->entry(slot)->expectedIdentity, now, maximumAge);
    ProductWitness& witness = products_[slot];
    witness = ProductWitness();
    if (checked) {
        witness.earliestUs = observed.window.earliestUs;
        witness.binding = binding.bindingGeneration;
        witness.configuration = binding.configurationGeneration;
        witness.boot = current.nodeGeneration;
        witness.controller = owner_.controllerEpoch();
    }
    return checked;
}
M::Status ProbeApp::requireDeclaredProduct(const L::ReadTarget& current, uint64_t now, uint64_t maximumAge) const noexcept {
    if (!nodeTable_) return M::Ok();
    if (!declaredTarget(current)) return M::Status(M::Err::INVALID_CONFIG, 0, "table_controlled_binding_required");
    const auto& binding = current.channel.binding;
    const ProductWitness& witness = products_[binding.logicalAxisId-1];
    if (witness.binding != binding.bindingGeneration || witness.configuration != binding.configurationGeneration ||
        witness.boot != current.nodeGeneration || witness.controller != owner_.controllerEpoch() ||
        now < witness.earliestUs || (maximumAge && now - witness.earliestUs > maximumAge))
        return M::Status(M::Err::INVALID_CONFIG, 0, "fresh_table_product_identity_required");
    return M::Ok();
}
void ProbeApp::observeProduct(uint64_t now) noexcept {
    const auto& read = driverRead_.read;
    L::IdentityObservation observed;
    if (L::getIdentity(read, read.target, now, 0, observed))
        checkDeclaredProduct(read.target, observed, now, 0);
}
bool ProbeApp::attachDevice(ProbeDevice& device) noexcept {
    if ((device_ && device_ != &device) || !device.usesGraph(*this, owner_))
        return false;
    device_ = &device;
    return true;
}
AxisSession* ProbeApp::axis(const M::Binding& binding) noexcept {
    for (AxisSession* session : axes_)
        if (session && session->isOpen() && M::sameBinding(session->binding(), binding))
            return session;
    return nullptr;
}
bool ProbeApp::forgetClosedAxis(AxisSession& session) noexcept {
    if (session.isOpen()) return false;
    for (AxisSession*& held : axes_) if (held == &session) held = nullptr;
    return true;
}
uint8_t ProbeApp::producerFor(const M::Binding& binding) const noexcept {
    SequenceId existing;
    const Sequence* adopted = owner_.findSequence(binding, existing) ? owner_.sequence(existing) : nullptr;
    for (unsigned producer = 1; producer <= unsigned(CanBusOwner::PRODUCERS); ++producer) {
        if (adopted && adopted->producer != producer)
            continue;
        bool used = false;
        for (const AxisSession* session : axes_) {
            const Sequence* held = session && session->isOpen() ? owner_.sequence(session->sequence()) : nullptr;
            if (held && held->producer == producer && !M::sameBinding(session->binding(), binding))
                used = true;
        }
        const Sequence* read = readOwnsSequence_ ? owner_.sequence(sequence_) : nullptr;
        if (read && read->producer == producer && !same(sequence_, existing))
            used = true;
        if (!used)
            return uint8_t(producer);
    }
    return 0;
}
AxisSession* ProbeApp::openAxis(AxisSession& session, const L::ReadTarget& target,
                                L::SettingsModel model, uint64_t now) noexcept {
    if (!session.usesOwner(owner_) || axis(target.channel.binding))
        return nullptr;
    const uint8_t producer = producerFor(target.channel.binding);
    if (!producer)
        return nullptr;
    for (AxisSession*& held : axes_) {
        if (held && held->isOpen())
            continue;
        if (!session.open(target, model, producer, now))
            return nullptr;
        // A closed session may have occupied a later slot. Reopening it must not
        // leave two pointers that service the same context twice or consume two axes.
        for (AxisSession*& previous : axes_)
            if (previous == &session)
                previous = nullptr;
        held = &session;
        if (readOwnsSequence_ && driverRead_.read.state != M::ReadState::EMPTY &&
            same(session.sequence(), sequence_)) {
            session.adoptReservation();
            readOwnsSequence_ = false;
        }
        return &session;
    }
    return nullptr;
}
bool ProbeApp::select(const L::ReadTarget& target) noexcept {
    if (driverRead_.read.state != M::ReadState::EMPTY || !target.nodeGeneration ||
        !M::CANOPEN::validateSdoChannel(target.channel) ||
        !owner_.matchesChannel(target.channel, target.nodeGeneration))
        return false;
    target_ = target;
    selected_ = true;
    return true;
}
const L::ReadTarget* ProbeApp::selected() const noexcept {
    return selected_ ? &target_ : nullptr;
}
void ProbeApp::forgetSelection(const M::Binding& previous) noexcept {
    if (selected_ && M::sameBinding(previous, target_.channel.binding)) {
        selected_ = false;
        target_ = L::ReadTarget();
    }
}
bool ProbeApp::requestIdentity(uint64_t now, uint64_t deadline,
                               const L::ReadOptions& options) noexcept {
    return request(L::ReadKind::IDENTITY, now, deadline, options).isOk();
}
bool ProbeApp::requestProbe(uint64_t now, uint64_t deadline,
                            const L::ReadOptions& options) noexcept {
    return request(L::ReadKind::PROBE, now, deadline, options).isOk();
}
bool ProbeApp::requestConfig(uint64_t now, uint64_t deadline,
                             const L::ReadOptions& options) noexcept {
    return request(L::ReadKind::CONFIG, now, deadline, options).isOk();
}
bool ProbeApp::requestState(uint64_t now, uint64_t deadline, const L::ReadOptions& options,
                            uint8_t mask) noexcept {
    return request(L::ReadKind::STATE, now, deadline, options, mask).isOk();
}
M::Status ProbeApp::requestOrdinaryRead(L::ReadKind kind, uint64_t now, uint64_t deadline,
                                        const L::ReadOptions& options, uint8_t mask) noexcept {
    return request(kind, now, deadline, options, mask, true);
}
M::Status ProbeApp::requestRpdoInspection(ProbeCommissioning& commissioning, uint32_t trial, uint64_t now,
                                          uint64_t deadline, const L::ReadOptions& options) noexcept {
    const AxisSession* session = selected_ ? axis(target_.channel.binding) : nullptr;
    const auto& live = commissioning.target();
    if (!session || !commissioning.usesOwner(owner_) || !M::sameBinding(target_.channel.binding, live.channel.binding) ||
        target_.nodeGeneration != live.nodeGeneration || target_.channel.clientToServerId != live.channel.clientToServerId ||
        target_.channel.serverToClientId != live.channel.serverToClientId)
        return M::Status(M::Err::INVALID_CONFIG, 0, "select the current RPDO2 trial session");
    M::Status checked = commissioning.reviewTargetInspection(*session, trial, now);
    if (!checked)
        return checked;
    checked = requestAt(L::ReadKind::POSITION_TARGET, target_, now, deadline, options, 0, false);
    if (!checked)
        return checked;
    L::PreparedRead work;
    checked = L::nextDriver(driverRead_, now, work);
    if (checked && work.ready)
        checked = commissioning.reviewTargetInspection(*session, trial, now, &work.transfer);
    if (checked && work.ready)
        return checked;
    // Nothing reached the owner queue. Keep the shared session and retire only this read.
    cancelRead(now);
    releaseRead();
    return checked ? M::Status(M::Err::INVALID_CONFIG, 0, "target upload unavailable") : checked;
}
M::Status ProbeApp::requestStartupReadAt(L::ReadKind kind, const L::ReadTarget& target,
                                       uint64_t now, uint64_t deadline, const L::ReadOptions& options,
                                       uint8_t mask, uint32_t previousGrantOperation) noexcept {
    switch (kind) {
    case L::ReadKind::STATE:
    case L::ReadKind::CONFIG:
    case L::ReadKind::DRIVER_MOTION_PARAMETERS:
    case L::ReadKind::IO_INPUT_CONFIGURATION:
        return requestAt(kind, target, now, deadline, options, mask, false);
    case L::ReadKind::RPDO_MAPPING:
    case L::ReadKind::TPDO_MAPPING:
        return requestAt(kind, target, now, deadline, options, mask, false, previousGrantOperation);
    default:
        return M::Status(M::Err::UNSUPPORTED, 0, "startup read group required");
    }
}
M::Status ProbeApp::request(L::ReadKind kind, uint64_t now, uint64_t deadline,
                            const L::ReadOptions& options, uint8_t mask, bool ordinary) noexcept {
    if (!selected_)
        return M::Status(M::Err::INVALID_CONFIG, 0, "select an explicitly configured target first");
    return requestAt(kind, target_, now, deadline, options, mask, ordinary);
}
bool ProbeApp::requestDiscoveryRead(L::ReadKind kind, const L::ReadTarget& target,
                                     uint64_t now, uint64_t deadline,
                                     const L::ReadOptions& options) noexcept {
    return (kind == L::ReadKind::PROBE || kind == L::ReadKind::IDENTITY) &&
           requestAt(kind, target, now, deadline, options, 0, false).isOk();
}
M::Status ProbeApp::requestAt(L::ReadKind kind, const L::ReadTarget& target, uint64_t now,
                              uint64_t deadline, const L::ReadOptions& options, uint8_t mask,
                              bool ordinary, uint32_t previousGrantOperation) noexcept {
    if (!nodeWorkAllowed(target.channel.binding.endpoint.address))
        return M::Status(M::Err::INVALID_CONFIG, 0, "node_unavailable");
    if (driverRead_.read.state != M::ReadState::EMPTY)
        return M::Status(M::Err::INVALID_CONFIG, 0,
                         "release the retained read before another request");
    if (now < lastUs_ || now < owner_.lastTimeUs())
        return M::Status(M::Err::INVALID_CONFIG, 0, "read time precedes application or owner time");
    if (kind != L::ReadKind::STATE && mask)
        return M::Status(M::Err::INVALID_CONFIG, static_cast<int32_t>(M::ReadError::ARGUMENT),
                         "state mask is only valid for a state read");
    unsigned transferSlot = transferCount_;
    for (unsigned i = 0; supervisor_ && i < transferCount_; ++i) {
        const auto* row = supervisor_->status(i);
        if (!row || !M::sameBinding(row->binding,target.channel.binding)) continue;
        if (transfers_[i].busy())
            return M::Status(M::Err::INVALID_CONFIG, 0, "supervised transfer is busy");
        transferSlot = i;
        break;
    }
    // An open session holds the axis's reservation, and its stop outranks any read.
    const AxisSession* session = axis(target.channel.binding);
    if (session && session->busy())
        return M::Status(M::Err::INVALID_CONFIG, 0, "axis session is busy");
    SequenceId held;
    if (session)
        held = session->sequence();
    const Sequence* shared = session ? owner_.sequence(held) : nullptr;
    if (session && !shared)
        return M::Status(M::Err::INVALID_CONFIG, 0, "axis reservation is no longer current");
    uint32_t last = shared && shared->operation > operation_ ? shared->operation : operation_;
    if (previousGrantOperation > last)
        last = previousGrantOperation;
    if (last == UINT32_MAX)
        return M::Status(M::Err::ILLEGAL_VALUE, 0, "read operation identifiers exhausted");
    const M::Status validated =
        L::validateRead(kind, target, last + 1, now, deadline, options, mask);
    if (!validated)
        return validated;
    const ReadPreparation preparation = {kind, target, last + 1, now, deadline, options, mask};
    if (ordinary) {
        const M::Status permitted = ordinaryReadPolicy(preparation);
        if (!permitted)
            return permitted;
    }
    SequenceId sequence = held;
    if (!session && !owner_.beginSequence(target.channel.binding, producerFor(target.channel.binding), now, sequence))
        return M::Status(M::Err::INVALID_CONFIG, 0, "owner cannot reserve the selected binding");
    const Sequence* reservation = owner_.sequence(sequence);
    if (!reservation || reservation->nodeGeneration != target.nodeGeneration ||
        !owner_.beginOperation(sequence, last + 1, deadline, now)) {
        if (!session)
            owner_.releaseSequence(sequence);
        return M::Status(M::Err::INVALID_CONFIG, 0,
                         "selected binding or operation is no longer available");
    }
    sequence_ = sequence;
    readOwnsSequence_ = !session;
    // Whole-plan validation already succeeded; owner reservation changes none of these inputs.
    // Mapping acquisition is an explicit reviewed route. Keeping it out of prepareRead
    // avoids nesting its large typed context under ordinaryReadPolicy's own candidate.
    if (kind == L::ReadKind::RPDO_MAPPING || kind == L::ReadKind::TPDO_MAPPING)
        prepareMappingRead(driverRead_, preparation);
    else
        prepareRead(driverRead_, preparation);
    readWithdrawn_ = false;
    readEvidenceKnown_ = false;
    readRefusal_ = ReadRefusal();
    operation_ = last + 1;
    if (kind != L::ReadKind::POSITION_TARGET && transferSlot < transferCount_ &&
        (ordinary || kind == L::ReadKind::PROBE || permissionCount_) &&
        transfers_[transferSlot].beginRead(*supervisor_,transferSlot,driverRead_.read,permissions_,permissionCount_,now))
        managedRead_ = &transfers_[transferSlot];
    lastUs_ = now;
    return M::Ok();
}
bool ProbeApp::cancelRead(uint64_t now) noexcept {
    if (driverRead_.read.state != M::ReadState::ACTIVE || now < lastUs_ ||
        now < owner_.lastTimeUs())
        return false;
    if (pending_.owner) {
        // Withdrawing future fields does not interrupt correlation for bytes already sent.
        if (!owner_.mayHaveTransmitted(pending_) && owner_.cancel(pending_, now) == Cancel::INVALID)
            return false;
    } else if (!L::advanceRead(driverRead_.read, M::ReadOutcome::CANCELLED, now))
        return false;
    readWithdrawn_ = true;
    lastUs_ = now;
    return true;
}
bool ProbeApp::interruptRead(uint64_t now) noexcept {
    if (driverRead_.read.state != M::ReadState::ACTIVE || now < lastUs_ ||
        now < owner_.lastTimeUs())
        return false;
    if (pending_.owner) {
        if (owner_.cancel(pending_, now) == Cancel::INVALID)
            return false;
    } else if (!L::advanceRead(driverRead_.read, M::ReadOutcome::CANCELLED, now))
        return false;
    readWithdrawn_ = true;
    lastUs_ = now;
    return true;
}
bool ProbeApp::current() const noexcept {
    const Sequence* reservation = owner_.sequence(sequence_);
    const auto& target = driverRead_.read.target;
    return reservation && reservation->nodeGeneration == target.nodeGeneration &&
           M::sameBinding(reservation->binding, target.channel.binding);
}
bool ProbeApp::service(uint64_t now) noexcept {
    ServiceBudget budget;
    budget.rx = CanBusOwner::RX_LIMIT;
    budget.tx = CanBusOwner::TX_LIMIT;
    budget.events = CanBusOwner::EVENT_LIMIT;
    budget.starts = CanBusOwner::START_LIMIT;
    budget.recovery = 1;
    return service(now, budget);
}
bool ProbeApp::service(uint64_t now, const ServiceBudget& budget) noexcept {
    if (now < lastUs_)
        return false;
    if (device_ && !device_->beforeService(now))
        return false;
    if (!owner_.service(now, budget))
        return false;
    lastUs_ = now;
    const uint8_t queuedAfterTurn = owner_.resources().queued;
    for (AxisSession* session : axes_)
        if (session)
            session->service(now);
    if (managedRead_ && pending_.owner && owner_.result(pending_)) {
        const auto old = sequence_;
        retryWaiting_ = managedRead_->follow(owner_,pending_,sequence_,now,readWithdrawn_);
        if (old.generation != sequence_.generation) {
            if (readOwnsSequence_) owner_.releaseSequence(old);
            readOwnsSequence_ = true;
        }
    } else retryWaiting_ = false;
    if (driverRead_.read.state == M::ReadState::ACTIVE && !pending_.owner) {
        if (now >= driverRead_.read.deadlineUs) {
            L::advanceRead(driverRead_.read, M::ReadOutcome::DEADLINE, now);
        } else if (!current()) {
            L::advanceRead(driverRead_.read, M::ReadOutcome::INVALIDATED, now);
        } else if (readWithdrawn_) {
            L::advanceRead(driverRead_.read, M::ReadOutcome::CANCELLED, now);
        } else if (budget.starts) {
            L::PreparedRead prepared;
            if (!L::nextRead(driverRead_.read, now, prepared))
                return false;
            if (prepared.ready) {
                BusRequest work;
                work.sequence = sequence_;
                work.transfer = prepared.transfer;
                const BusAdmission admission = owner_.admit(work, now, pending_);
                if (admission == BusAdmission::ACCEPTED) {
                    if (managedRead_)
                        managedRead_->admitted(pending_, work.transfer);
                } else if (admission != BusAdmission::RESULTS_FULL) {
                    // This field has no owner terminal. Keep any earlier answer as history.
                    readRefusal_.reason = admission;
                    readRefusal_.step = static_cast<uint8_t>(prepared.transfer.step);
                    L::advanceRead(driverRead_.read, M::ReadOutcome::INVALIDATED, now);
                }
            }
        }
    }
    // Work admitted above would otherwise wait for the next turn, and its queue cutoff counts
    // from admission (C10). Work still queued from the owner turn keeps its place and budget.
    if (budget.tx && budget.starts && owner_.resources().queued > queuedAfterTurn &&
        !dispatch(now, budget))
        return false;
    platform_.service();
    if (managedRead_ && driverRead_.read.state != M::ReadState::ACTIVE) {
        managedRead_->finish(driverRead_.read.status,now,true);
        managedRead_ = nullptr;
    }
    return true;
}
bool ProbeApp::dispatch(uint64_t now) noexcept {
    ServiceBudget budget;
    budget.tx = CanBusOwner::TX_LIMIT;
    budget.starts = CanBusOwner::START_LIMIT;
    return dispatch(now, budget);
}
bool ProbeApp::dispatch(uint64_t now, const ServiceBudget& work) noexcept {
    // Only the owner moves here, so the owner's time is the bound. The app's own time may be
    // later (a read advanced at a fresh time) and is neither checked nor advanced.
    if (now < owner_.lastTimeUs())
        return false;
    if (device_ && !device_->beforeService(now))
        return false;
    ServiceBudget budget; // No receive, reports, retirement callbacks or recovery poll.
    budget.tx = work.tx;
    budget.starts = work.starts;
    return owner_.service(now, budget);
}
bool ProbeApp::advanceRead(uint64_t now) noexcept {
    const Completion* terminal = owner_.result(pending_);
    if (retryWaiting_ || !terminal || now < lastUs_ || now < terminal->service.completedUs)
        return false;
    // Release can refuse only inside an owner call, and the read is atomic on rejection.
    if (!owner_.canRelease(pending_))
        return false;
    // Owner-local closures also retain the exact transfer/epochs/times and honest
    // no-TX flags. Consume that evidence rather than relabel a queue timeout.
    const MotorControlCANOwner::EvidenceClass evidence = terminal->evidence;
    if (!L::advanceRead(driverRead_.read, terminal->service, now) || !owner_.release(pending_))
        return false;
    readEvidence_ = evidence;
    readEvidenceKnown_ = true;
    pending_ = RequestId();
    if (readWithdrawn_ && driverRead_.read.state == M::ReadState::ACTIVE)
        L::advanceRead(driverRead_.read, M::ReadOutcome::CANCELLED, now);
    if (managedRead_ && driverRead_.read.state != M::ReadState::ACTIVE) {
        managedRead_->finish(driverRead_.read.status,now,readWithdrawn_ || evidence == MotorControlCANOwner::EvidenceClass::LOCAL_END);
        managedRead_ = nullptr;
    }
    if (nodeTable_ && driverRead_.read.kind == L::ReadKind::IDENTITY && driverRead_.read.state == M::ReadState::SUCCEEDED)
        observeProduct(now);
    lastUs_ = now;
    return true;
}
bool ProbeApp::getIdentity(uint64_t now, uint64_t age,
                           L::IdentityObservation& output) const noexcept {
    return now >= lastUs_ && current() &&
           L::getIdentity(driverRead_.read, target_, now, age, output).isOk();
}
bool ProbeApp::getProbe(uint64_t now, uint64_t age, L::ProbeObservation& output) const noexcept {
    return now >= lastUs_ && current() &&
           L::checkProbe(driverRead_.read, target_, now, age, output).isOk();
}
bool ProbeApp::getConfig(uint64_t now, uint64_t age, L::ConfigObservation& output) const noexcept {
    return now >= lastUs_ && current() &&
           L::getConfig(driverRead_.read, target_, now, age, output).isOk();
}
bool ProbeApp::getStateBlock(L::StateBlock block, uint64_t now, uint64_t age,
                             L::StateObservation& output) const noexcept {
    return now >= lastUs_ && current() &&
           L::getStateBlock(driverRead_.read, block, target_, now, age, output).isOk();
}
bool ProbeApp::getDriver(uint64_t now, uint64_t age, L::DriverObservation& output) const noexcept {
    return now >= lastUs_ && current() &&
           L::getDriver(driverRead_, target_, now, age, output).isOk();
}
bool ProbeApp::getIo(uint64_t now, uint64_t age, L::IoObservation& output) const noexcept {
    return now >= lastUs_ && current() && L::getIo(driverRead_, target_, now, age, output).isOk();
}
bool ProbeApp::getControl(uint64_t now, uint64_t age,
                          L::ControlObservation& output) const noexcept {
    return now >= lastUs_ && current() &&
           L::getControl(driverRead_, target_, now, age, output).isOk();
}
bool ProbeApp::getTuning(uint64_t now, uint64_t age, L::TuningObservation& output) const noexcept {
    return now >= lastUs_ && current() &&
           L::getTuning(driverRead_, target_, now, age, output).isOk();
}
bool ProbeApp::health(Health& output) const noexcept {
    return selected_ && owner_.health(target_.channel.binding, output);
}
bool ProbeApp::releaseRead() noexcept {
    if (driverRead_.read.state == M::ReadState::EMPTY ||
        driverRead_.read.state == M::ReadState::ACTIVE || pending_.owner ||
        (readOwnsSequence_ && !owner_.releaseSequence(sequence_)))
        return false;
    if (managedRead_) {
        managedRead_->finish(driverRead_.read.status,lastUs_,true);
        managedRead_ = nullptr;
    }
    retryWaiting_ = false;
    readOwnsSequence_ = false;
    readWithdrawn_ = false;
    readEvidenceKnown_ = false;
    readRefusal_ = ReadRefusal();
    sequence_ = SequenceId();
    L::resetRead(driverRead_.read);
    return true;
}
} // namespace MotorControlCANExample
