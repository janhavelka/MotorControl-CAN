// SPDX-License-Identifier: MIT
#include "Application.h"
#include <initializer_list>
#include <MotorControlCAN/profiles/lichuan_c/Pdo.h>

namespace TwoAxisExample {
namespace {
constexpr uint64_t evidenceAgeUs = 1000000; // Example host decision age, not a drive timeout.
constexpr uint8_t rxBudget = 8;

M::Status refused(const char* reason) {
    return M::Status(M::Err::INVALID_CONFIG, 0, reason);
}

bool quickStop(const C::SdoTransfer& t) {
    return t.index == 0x6040 && !t.subindex && t.size == 2 && t.data[0] == 0x0b && !t.data[1];
}

bool active(const Result& r) {
    return r.request && r.value.state == M::ActionState::ACTIVE;
}
} // namespace

Application::Axis::Axis(O::CanBusOwner& owner)
    : native(owner), profile(native, inputs), common(profile) {
    reads.responseTimeoutUs = 100000;
    inputs.readStorage = &mode;
    inputs.readOptions = &reads;
    inputs.maximumReadAgeUs = evidenceAgeUs;
    inputs.state = &state;
    inputs.identity = &identity;
    inputs.stop = &stop;
    stop.options.maximumAgeUs = 2 * evidenceAgeUs;
    stop.options.service = reads;
    stop.options.observationIntervalUs = 10000;
    limits.inputs = &driveInputs;
    limits.softLimits = &softLimits;
}

Application::Application(T::TwaiDriver driver, Board board)
    : board_(board), adapter_(services_, driver), wire_(adapter_.transport()),
      owner_(services_, transport(), 1), first_(owner_), second_(owner_) {
    second_.slot = 1;
    adapter_.setDownloadInterlock(this, [](void* p, const C::SdoTransfer& t, uint64_t at) {
        return static_cast<Application*>(p)->promote(t, at);
    });
}

O::Transport Application::transport() {
    O::Transport wrapped;
    wrapped.context = this;
    wrapped.receive = [](void* p, O::ReceivedFrame& f) {
        auto& app = *static_cast<Application*>(p);
        const bool got = app.wire_.receive(app.wire_.context, f);
        app.drained_ = !got;
        return got;
    };
    wrapped.transmit = [](void* p, const M::Frame& f, O::TransportTxId id, uint32_t epoch) {
        auto& app = *static_cast<Application*>(p);
        auto& w = app.wire_;
        const bool enqueued = w.transmit(w.context, f, id, epoch);
        if (enqueued && app.counts_.enqueued != UINT32_MAX)
            ++app.counts_.enqueued;
        return enqueued;
    };
    wrapped.takeTxReport = [](void* p, O::TxReport& report) {
        auto& app = *static_cast<Application*>(p);
        auto& w = app.wire_;
        if (!w.takeTxReport(w.context, report))
            return false;
        if (report.provedUnsent && !report.transmitted && app.counts_.provedUnsent != UINT32_MAX)
            ++app.counts_.provedUnsent;
        return true;
    };
    wrapped.retire = [](void* p, O::TransportTxId id, uint32_t epoch) {
        auto& w = static_cast<Application*>(p)->wire_;
        return w.retire(w.context, id, epoch);
    };
    wrapped.beforeTransmit = [](void* p, O::SequenceId id, const C::SdoTransfer& t, uint64_t at) {
        return static_cast<Application*>(p)->beforeDownload(id, t, at);
    };
    return wrapped;
}

Application::Axis* Application::axis(unsigned slot) {
    return slot == 0 ? &first_ : slot == 1 ? &second_ : nullptr;
}

Application::Axis* Application::match(const M::Binding& binding) {
    for (Axis* a : {&first_, &second_})
        if (M::sameBinding(a->target.channel.binding, binding))
            return a;
    return nullptr;
}

bool Application::start(const T::TwaiConfig& config, uint8_t first, uint8_t second,
                        bool freshSessions, uint64_t now) {
    if (configured_ || !freshSessions || !first || !second || first > 127 ||
        second > 127 || first == second)
        return false;
    configured_ = true;
    const uint8_t nodes[] = {first, second};
    for (Axis* a : {&first_, &second_}) {
        const uint8_t address = nodes[a->slot];
        auto& ch = a->target.channel;
        ch.binding.logicalAxisId = a->slot + 1u;
        ch.binding.endpoint.profile = 1;
        ch.binding.endpoint.address = address;
        ch.binding.bindingGeneration = ch.binding.configurationGeneration = 1;
        ch.clientToServerId = 0x600u + address;
        ch.serverToClientId = 0x580u + address;
        C::NetworkRoute network;
        network.binding = ch.binding;
        network.generation = a->target.nodeGeneration = 1;
        network.heartbeatId = 0x700u + address;
        network.emcyId = 0x80u + address;
        O::SdoReuse reuse;
        reuse.policy = O::SdoReusePolicy::NONE;
        if (!services_.configure(a->slot, ch, false, freshSessions) ||
            !services_.configureNetwork(a->slot, network, C::NetworkObserver(), now) ||
            !owner_.setSdoReuse(ch.binding, reuse, now) || !open(*a, now))
            return false;
    }
    started_ = adapter_.start(config);
    return started_;
}

bool Application::open(Axis& a, uint64_t now) {
    const auto* snapshot = node(a.slot);
    if (!snapshot || snapshot->exhausted || services_.unresolved(a.slot))
        return false;
    a.target.nodeGeneration = snapshot->route.generation;
    if (!a.native.open(a.target, L::SettingsModel::CL86_C, a.slot + 1, now))
        return false;
    a.reopening = services_.requalifications(a.slot);
    a.controllerEpoch = owner_.controllerEpoch();
    a.emergency.route = snapshot->route;
    a.emergency.handledCount = 0;
    a.emergency.handledThroughUs = now;
    // A boot without unhandled emergencies can anchor a new tracker. A
    // prior ambiguous or faulted tracker stays latched across reopening.
    if (snapshot->emcyCount || snapshot->emcyTime.present)
        a.emergency.possibleFault = true;
    a.fresh = false;
    return true;
}

bool Application::observePdo(unsigned slot, const C::PdoMapEvidence& map, uint64_t now) {
    Axis* a = axis(slot);
    return a && commandTime(now) &&
           services_.configurePdo(a->slot, a->slot, map, L::pdoProfile(a->target.channel.binding.endpoint.profile),
                                  C::PdoObserver(), now);
}

bool Application::qualifyPdo(unsigned slot, const C::PdoQualification& proof, uint64_t now) {
    return axis(slot) && commandTime(now) && services_.qualifyPdo(static_cast<uint8_t>(slot), proof, now);
}

bool Application::current(const Axis& a) const {
    const auto* snapshot = node(a.slot);
    return snapshot && !snapshot->exhausted && a.emergency.matches(snapshot->route) &&
           a.reopening == services_.requalifications(a.slot) &&
           a.controllerEpoch == owner_.controllerEpoch() && owner_.sequence(a.native.sequence()) &&
           !services_.unresolved(a.slot) && !adapter_.diagnostics().inhibited;
}

bool Application::permit(const Axis& a, uint64_t now) const {
    return drained_ && !adapter_.diagnostics().rxDropped && a.fresh && now < a.fixture.expiresUs &&
           current(a) && board_.permit && board_.permit(board_.context, a.target.channel.binding, now);
}

bool Application::observeEmergency(Axis& a, uint64_t now) {
    if (current(a) && drained_ && !adapter_.diagnostics().rxDropped)
        a.emergency.observe(node(a.slot), now);
    return a.emergency.possibleFault;
}

bool Application::beforeDownload(O::SequenceId id, const C::SdoTransfer& t, uint64_t now) {
    Axis* a = match(t.channel.binding);
    if (!a || !a->native.ownsDownload(id, t))
        return false;
    if (board_.observeDownload)
        board_.observeDownload(board_.context, id, t, now);
    return downloadAllowed(*a, id, t, now);
}

bool Application::promote(const C::SdoTransfer& t, uint64_t now) {
    Axis* a = match(t.channel.binding);
    if (!a || !a->native.ownsDownload(a->native.sequence(), t))
        return false;
    if (quickStop(t))
        return true;
    // A held download can outlive its position witness even with a true board permit.
    return downloadAllowed(*a, a->native.sequence(), t, now);
}

bool Application::downloadAllowed(Axis& a, O::SequenceId id, const C::SdoTransfer& t, uint64_t now) {
    if (!a.native.preflight(id, t, now, observeEmergency(a, now)))
        return false;
    if (quickStop(t))
        return true;
    // Enable and release preflight checks withdrawal. The application still
    // owns the age of the decision. After each enable word use its accepted
    // observation, including the settled pair after word seven.
    if (a.ordinary.operation == Op::ENABLE || a.ordinary.operation == Op::RELEASE) {
        uint64_t earliest = a.identity.window.earliestUs;
        const auto& enable = a.native.enableAction();
        if (a.ordinary.operation == Op::ENABLE && enable.commandCursor) {
            const auto& step = enable.enable.steps[enable.commandCursor - 1];
            if (!step.present)
                return false;
            earliest = step.earliestUs;
        }
        if (now < earliest || now - earliest > evidenceAgeUs)
            return false;
    }
    return permit(a, now);
}

bool Application::turn(uint64_t now) {
    if (!commandTime(now))
        return false;
    drained_ = false;
    adapter_.pollEvents(owner_, now);
    O::ServiceBudget budget;
    budget.rx = budget.events = rxBudget;
    budget.tx = budget.starts = 2;
    if (!owner_.service(now, budget))
        return false;
    for (Axis* a : {&first_, &second_}) {
        if (!current(*a))
            a->fresh = false;
        observeEmergency(*a, now);
        a->common.service(now);
        serviceRead(*a, now);
        capture(*a, a->ordinary);
        capture(*a, a->stopping);
    }
    adapter_.promote(owner_, now);
    return true;
}

bool Application::commandTime(uint64_t now) const {
    return started_ && now >= owner_.lastTimeUs();
}

M::Status Application::request(unsigned slot, uint32_t id, Op op, uint64_t deadline,
                               uint64_t now, const Motion* motion) {
    Axis* a = axis(slot);
    if (!a || !commandTime(now) || id <= lastRequest_ || deadline <= now)
        return refused("request identity, axis or time");
    Result& result = op == Op::QUICK_STOP ? a->stopping : a->ordinary;
    if (result.request || a->phase != ReadPhase::NONE || (op != Op::QUICK_STOP && a->stopping.request))
        return refused("pending request or unread result");

    M::Status status;
    switch (op) {
    case Op::READ_MODE:
        status = a->common.prepareReadMode(deadline, now);
        break;
    case Op::QUICK_STOP:
        a->stop.bestEffortDeadlineUs = deadline;
        status = a->common.prepareStop(M::AxisStopKind::QUICK_STOP, deadline, now);
        break;
    case Op::ENABLE:
    case Op::MOVE_ABSOLUTE:
    case Op::VELOCITY:
    case Op::RELEASE:
        if (!motion || motion->specimen != a->fixture.specimen ||
            motion->inspection != a->latestInspection || !permit(*a, now) || observeEmergency(*a, now))
            return refused("motion evidence or board interlock unavailable");
        status = prepareMotion(*a, op, *motion, deadline, now);
        break;
    default:
        return M::Status(M::Err::UNSUPPORTED, 0, "operation unavailable in this consumer");
    }
    if (!status)
        return status;
    result = Result();
    result.request = lastRequest_ = id;
    result.target = a->target;
    result.operation = op;
    capture(*a, result);
    return status;
}

M::Status Application::prepareMotion(Axis& a, Op op, const Motion& intent,
                                     uint64_t deadline, uint64_t now) {
    a.motion = intent;
    auto& m = a.motion;
    m.record = nullptr;
    auto& in = a.inputs;
    m.action.maximumAgeUs = evidenceAgeUs;
    // This consumer allows only ordinary, non-experimental action options.
    m.action.identityReference = L::IdentityReference();
    m.action.wordSevenRelease = L::ReleaseExperiment();
    in.actionOptions = &m.action;
    in.loop = a.loopKnown ? &a.loop : nullptr;
    in.axis = &m.axis;
    in.reference = &m.reference;
    if (op == Op::RELEASE) {
        L::StateObservation status;
        if (!L::getStateBlock(a.state, L::StateBlock::STATUS, a.target, now, evidenceAgeUs, status) ||
            status.modeRaw != 1)
            return refused("only ordinary mode-1 release is selected");
        return a.common.prepareRelease(deadline, now);
    }
    if (!intent.record || intent.record->model != L::SettingsModel::CL86_C)
        return refused("bound measured record required");
    const auto& record = *intent.record;
    L::IdentityCheck comparison;
    if (!L::getIdentity(a.identityRead, a.target, now, evidenceAgeUs, a.identity) ||
        !L::checkIdentity(comparison, a.identity, a.target, record.identity, L::IdentityBasis::MEASURED, now) ||
        !comparison.expectedMatch || comparison.firmwareUnqualified)
        return refused("record identity differs from current specimen observation");

    M::Status checked;
    if (op == Op::ENABLE) {
        checked = L::makeEnableEvidence(a.enable, a.enableIdentity, record, a.native.nextOperation());
        if (!checked)
            return checked;
        m.action.identityReference = a.enableIdentity;
        in.enable = &a.enable;
        checked = L::checkRecordEnable(record, a.enable, m.action, a.state, a.identity, a.target, now);
        return checked ? a.common.prepareEnable(deadline, now) : checked;
    }
    if (!M::sameBinding(m.axis.binding, a.target.channel.binding))
        return refused("axis configuration belongs to another binding");
    if (op == Op::MOVE_ABSOLUTE) {
        if (m.reference.observedUs < a.identity.window.earliestUs ||
            !M::sameBinding(m.reference.binding, a.target.channel.binding))
            return refused("current position reference required");
        m.positionOptions.limits = &a.limits;
        in.moveOptions = &m.positionOptions;
        in.moveProfile = &m.positionProfile;
        in.move = &a.move;
        checked = L::makeMoveEvidence(a.move, record);
        if (checked)
            checked = L::checkRecordMove(record, a.move, m.move, m.positionProfile, m.axis, &m.reference, now);
        return checked ? a.common.prepareMoveAbsolute(m.move, deadline, now) : checked;
    }
    m.velocityOptions.limits = &a.limits;
    in.velocityOptions = &m.velocityOptions;
    in.velocityProfile = &m.velocityProfile;
    in.velocity = &a.velocity;
    checked = L::makeVelocityEvidence(a.velocity, record, m.velocityOptions.stopKind);
    if (checked)
        checked = L::checkForwardVelocityTrial(record, a.velocity, m.velocity, m.velocityProfile,
                                               m.axis, a.state, a.native.reservation(), a.identity,
                                               in.loop, now, deadline, m.velocityOptions);
    return checked ? a.common.prepareVelocity(m.velocity, deadline, now) : checked;
}

void Application::capture(Axis& a, Result& r) {
    if (!r.request || (r.value.operationId && !active(r)))
        return;
    M::AxisOperationResult value;
    if (!a.common.inspect(r.operation, value))
        return;
    if (value.state != M::ActionState::ACTIVE) {
        if (const auto* move = value.native.get<L::MoveContext>()) {
            r.error = move->status;
            r.effectsPossible = move->uncertain;
        } else if (const auto* velocity = value.native.get<L::VelocityContext>()) {
            r.error = velocity->status;
            r.effectsPossible = velocity->uncertain;
        } else if (const auto* action = value.native.get<L::ActionContext>()) {
            r.error = action->status;
            r.effectsPossible = action->uncertain;
        } else if (const auto* stop = value.native.get<L::BestEffortStop>()) {
            r.error = stop->status;
            r.effectsPossible = stop->effectsPossible;
        } else if (const auto* read = value.native.get<L::ReadContext>()) {
            r.error = read->status;
            r.effectsPossible = read->uncertain;
            if (r.operation == Op::READ_MODE)
                a.common.getMode(r.mode);
        }
    }
    value.native = M::AxisNativeEvidence();
    r.value = value;
}

bool Application::take(unsigned slot, uint32_t id, Result& output) {
    Axis* a = axis(slot);
    if (!a || !id)
        return false;
    Result& r = a->ordinary.request == id ? a->ordinary : a->stopping;
    if (r.request != id || !r.value.operationId || active(r))
        return false;
    output = r;
    r = Result();
    return true;
}

bool Application::resynchronize(unsigned slot, uint64_t now) {
    Axis* a = axis(slot);
    if (!a || !commandTime(now) || active(a->ordinary) || active(a->stopping) ||
        a->phase != ReadPhase::NONE || !services_.unresolved(slot))
        return false;
    a->fresh = false;
    O::SdoReuse reuse;
    reuse.policy = O::SdoReusePolicy::ACCEPTED_RISK_WITH_MARKER;
    const auto& binding = a->target.channel.binding;
    return owner_.setSdoReuse(binding, reuse, now) && owner_.reacceptReuse(binding, now);
}

bool Application::reopen(unsigned slot, uint64_t now) {
    Axis* a = axis(slot);
    if (!a || !commandTime(now) || active(a->ordinary) || active(a->stopping) ||
        a->phase != ReadPhase::NONE || current(*a) || services_.unresolved(slot))
        return false;
    a->fresh = false;
    O::SdoReuse reuse;
    reuse.policy = O::SdoReusePolicy::NONE;
    return owner_.setSdoReuse(a->target.channel.binding, reuse, now) &&
           (!a->native.isOpen() || a->native.close()) && open(*a, now);
}
} // namespace TwoAxisExample
