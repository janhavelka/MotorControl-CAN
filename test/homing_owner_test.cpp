// SPDX-License-Identifier: MIT
// Synthetic homing through the real owner; no fixture or firmware qualification.
#include <cstdio>
#include <cstdlib>
static unsigned checks = 0;
static const char* scenario = "";
#define CHECK(condition)                                                                           \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(condition)) {                                                                        \
            std::fprintf(stderr, "%s:%d: %s [%s]\n", __FILE__, __LINE__, #condition, scenario);    \
            std::abort();                                                                          \
        }                                                                                          \
    } while (false)
#include "support/VelocityRig.h"
#include "LichuanAxisProfile.h"
#include "ProbeSettings.h"
#include "support/MotionPdoRig.h"
namespace {
namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace E = MotorControlCANExample;
namespace O = MotorControlCANOwner;
using VelocityRig::indexOf;
using VelocityRig::reads;
using VelocityRig::Saved;
using VelocityRig::target;
using VelocityRig::valueOf;
const uint64_t DEADLINE = 300000;
struct Drive {
    uint16_t monitor = 0, status = 7, inputs = 0;
    int32_t velocity = 0, position = 0;
    unsigned cycle = 0, downloads = 0;
    uint16_t selector = 0;
    uint8_t method = 24;
    bool muteMethod = false;
    bool triggered = false, complete = true, muteTrigger = false, muteStop = false;
    // Client aborts received (prompt 55's one 0x05040000 abort after a response timeout). An
    // abort is no download, and a server never answers one.
    unsigned clientAborts = 0;
    M::Frame lastClientAbort;
    bool respond(const M::Frame& sent, M::Frame& out) {
        if (sent.data[0] == 0x80) {
            ++clientAborts;
            lastClientAbort = sent;
            return false;
        }
        const uint16_t index = indexOf(sent);
        const uint8_t sub = sent.data[3];
        out = OwnerRig::frame(sent.id - 0x600 + 0x580, 8);
        out.data[1] = sent.data[1];
        out.data[2] = sent.data[2];
        out.data[3] = sub;
        if (sent.data[0] != 0x40) {
            ++downloads;
            if (index == 0x2202) {
                CHECK(sent.data[0] == 0x2b && !sub && valueOf(sent) <= 1);
                selector = uint16_t(valueOf(sent));
            } else if (index == 0x6098) {
                CHECK(sent.data[0] == 0x2f && !sub);
                method = sent.data[4];
                if (muteMethod)
                    return false;
            } else if (index == 0x6040) {
                const uint32_t word = valueOf(sent);
                if (word == 0x001f) {
                    triggered = true;
                    cycle = 0;
                    monitor = L::MONITOR_RUNNING;
                    status = 7;
                    velocity = 120;
                    if (muteTrigger)
                        return false;
                } else if (word == 0x000f || word == 0x000b) {
                    triggered = false;
                    monitor = 0;
                    status = 7;
                    velocity = 0;
                    if (muteStop)
                        return false;
                } else
                    CHECK(false);
            } else
                CHECK(index == 0x6099 || index == 0x609a || index == 0x607c);
            out.data[0] = 0x60;
            return true;
        }
        uint32_t raw = 0;
        unsigned size = 2;
        switch (index) {
        case 0x1000:
            raw = VelocityRig::DEVICE_TYPE;
            size = 4;
            break;
        case 0x1009:
            raw = VelocityRig::HARDWARE;
            break;
        case 0x100a:
            raw = VelocityRig::SOFTWARE;
            break;
        case 0x1018:
            size = sub ? 4 : 1;
            raw = !sub       ? 3
                  : sub == 1 ? VelocityRig::VENDOR
                  : sub == 2 ? VelocityRig::PRODUCT
                             : VelocityRig::REVISION;
            break;
        case 0x2000:
            raw = VelocityRig::MODEL;
            break;
        case 0x2001:
            raw = VelocityRig::FIRMWARE;
            break;
        case 0x2100:
            if (triggered) {
                ++cycle;
                if (complete && cycle >= 3) {
                    monitor = L::MONITOR_HOMING_COMPLETE;
                    status = 0x107;
                    velocity = 0;
                    inputs = 0;
                } else {
                    monitor = L::MONITOR_RUNNING;
                    status = 7;
                    velocity = 120;
                    inputs = 1;
                }
            }
            raw = monitor;
            break;
        case 0x2101:
            raw = inputs;
            break;
        case 0x2102:
            break;
        case 0x6041:
            raw = status;
            break;
        case 0x6061:
            raw = 6;
            size = 1;
            break;
        case 0x6064:
            raw = uint32_t(position);
            size = 4;
            break;
        case 0x606c:
            raw = uint32_t(velocity);
            size = 4;
            break;
        case 0x2200:
            break;
        case 0x2201:
            raw = 3200;
            break;
        case 0x2202:
            raw = selector;
            break;
        case 0x607c:
            size = 4;
            break;
        case 0x6098:
            raw = method;
            size = 1;
            break;
        case 0x6099:
            CHECK(sub <= 2);
            raw = !sub ? 2 : sub == 1 ? 120 : 60;
            size = sub ? 4 : 1;
            break;
        case 0x609a:
            raw = 100;
            size = 4;
            break;
        case 0x607d:
            CHECK(sub <= 2);
            size = sub ? 4 : 1;
            raw = !sub ? 2 : sub == 1 ? uint32_t(-40) : 90;
            break;
        case 0x2400:
            raw = !sub ? 16 : sub == 2 ? 1 : 0;
            break;
        default:
            CHECK(false);
        }
        out.data[0] = size == 1 ? 0x4f : size == 2 ? 0x4b : 0x43;
        for (unsigned i = 0; i < 4; ++i)
            out.data[4 + i] = uint8_t(raw >> (8 * i));
        return true;
    }
};
struct Rig {
    C::SdoClient services;
    VelocityRig::Wire wire;
    O::CanBusOwner owner;
    E::AxisSession session;
    Drive drive;
    L::ReadContext state, identityRead;
    L::IdentityObservation identity;
    L::DriverContext inputs, driver;
    MotionLimitsRig::Evidence limits;
    M::AxisConfig axis = VelocityRig::axisConfig();
    M::AxisReference reference;
    uint64_t now = 0;
    unsigned served = 0, startFrame = 0;
    explicit Rig(uint32_t lastIssued = 0) : owner(services, wire.callbacks(), 73, lastIssued), session(owner) {
        wire.session = &session;
        wire.services = &services;
        CHECK(services.configure(0, target().channel, true, true));
        C::NetworkRoute network;
        network.binding = target().channel.binding;
        network.generation = 11;
        network.heartbeatId = 0x701;
        network.emcyId = 0x81;
        CHECK(services.configureNetwork(0, network, C::NetworkObserver(), 0));
        reference.nativeKnown = reference.idle = reference.stationary = true;
        reference.binding = axis.binding;
        reference.referenceGeneration = axis.referenceGeneration;
    }
    void serviceOwner() {
        now += 500;
        if (wire.rxRead == wire.rxWrite)
            wire.rxRead = wire.rxWrite = 0;
        for (; served < wire.sentCount; ++served) {
            if (wire.pending[served])
                break;
            M::Frame reply;
            if (drive.respond(wire.sent[served], reply))
                wire.push(reply, now, owner.controllerEpoch());
        }
        CHECK(owner.service(now, OwnerRig::budget()));
    }
    void step(M::AxisSession* common = nullptr) {
        serviceOwner();
        if (common)
            common->service(now);
        else
            session.service(now);
    }
    L::ReadTarget current() const {
        L::ReadTarget t = target();
        t.channel.binding = session.binding();
        return t;
    }
    void read(L::ReadContext& into) {
        for (unsigned i = 0; into.state == M::ReadState::ACTIVE && i < 32; ++i) {
            L::PreparedRead work;
            CHECK(L::nextRead(into, now, work) && work.ready);
            CHECK(session.admitPrepared(work.transfer, now) == O::BusAdmission::ACCEPTED);
            step();
            step();
            C::SdoCompletion terminal;
            CHECK(session.settle(terminal) && L::advanceRead(into, terminal, now));
        }
        CHECK(into.state == M::ReadState::SUCCEEDED);
    }
    void readState() {
        const uint32_t op = session.beginOperation(now + DEADLINE, now);
        CHECK(op);
        const uint8_t mask = uint8_t((1u << unsigned(L::StateBlock::MONITORS)) |
                                     (1u << unsigned(L::StateBlock::STATUS)) |
                                     (1u << unsigned(L::StateBlock::FEEDBACK)));
        CHECK(L::prepareState(state, current(), op, now, now + DEADLINE, reads(), mask));
        read(state);
    }
    void ready() {
        CHECK(session.open(target(), L::SettingsModel::CL86_C, 1, now));
        homePrerequisites();
    }
    void homePrerequisites() {
        uint32_t op = session.beginOperation(now + DEADLINE, now);
        CHECK(op);
        C::SdoTransfer word;
        word.channel = current().channel;
        word.operation = word.request = op;
        word.step = 1;
        word.index = 0x6040;
        word.direction = C::SdoDirection::DOWNLOAD;
        word.size = 2;
        word.data[0] = 15;
        word.deadlineUs = now + DEADLINE;
        word.responseTimeoutUs = 1000;
        CHECK(session.admitPrepared(word, now) == O::BusAdmission::ACCEPTED);
        step();
        step();
        C::SdoCompletion terminal;
        CHECK(session.settle(terminal));
        op = session.beginOperation(now + DEADLINE, now);
        CHECK(op);
        CHECK(L::prepareIdentity(identityRead, current(), op, now, now + DEADLINE, reads()));
        read(identityRead);
        CHECK(L::getIdentity(identityRead, current(), now, DEADLINE, identity));
        op = session.beginOperation(now + DEADLINE, now);
        CHECK(op);
        CHECK(L::prepareDriverRead(inputs, current(), op, now, now + DEADLINE, reads(),
                                   L::DriverGroup::IO_INPUT_CONFIGURATION));
        read(inputs.read);
        op = session.beginOperation(now + DEADLINE, now);
        CHECK(op);
        CHECK(L::prepareDriverRead(driver, current(), op, now, now + DEADLINE, reads(),
                                   L::DriverGroup::DRIVER));
        read(driver.read);
        readState();
    }
    L::HomeEvidence evidence() const {
        L::HomeEvidence e;
        e.gate = L::HomeGate::MEASURED;
        e.record = 361;
        e.model = L::SettingsModel::CL86_C;
        e.specimen = current();
        e.method = L::HomingMethod::NEGATIVE_ORIGIN;
        e.layout = L::StatusLayout::ZH86;
        e.searchSpeedRpm = 120;
        e.creepSpeedRpm = 60;
        e.rampTimeMs = 100;
        e.inputFunctions[0] = 1;
        e.wiredInputs = 1;
        e.methodQualified = e.parametersQualified = e.inputsQualified = e.referenceQualified = true;
        const L::VelocityFirmware f = VelocityRig::evidence().firmware;
        e.firmware.deviceType = f.deviceType;
        e.firmware.hardwareVersion = f.hardwareVersion;
        e.firmware.softwareVersion = f.softwareVersion;
        e.firmware.vendorId = f.vendorId;
        e.firmware.productCode = f.productCode;
        e.firmware.revision = f.revision;
        e.firmware.modelCode = f.modelCode;
        e.firmware.firmwareCode = f.firmwareCode;
        return e;
    }
    L::HomeRequest request() const {
        L::HomeRequest q;
        q.method = L::HomingMethod::NEGATIVE_ORIGIN;
        q.searchSpeed = VelocityRig::request(120).velocity;
        q.creepSpeed = VelocityRig::request(60).velocity;
        q.searchSpeed.configurationGeneration = q.creepSpeed.configurationGeneration =
            axis.binding.configurationGeneration;
        q.rampTimeMs = 100;
        return q;
    }
    L::HomeOptions options() {
        L::HomeOptions o;
        o.service = reads();
        o.pollIntervalUs = 10000;
        o.maxPolls = 10;
        o.maximumAgeUs = DEADLINE;
        const M::InputWiring wiring[7] = {M::InputWiring::CONNECTED};
        return limits.attach(o, state, &inputs, wiring);
    }
    M::Status start() {
        const unsigned first = wire.sentCount;
        const M::Status status =
            session.requestHome(state, identity, inputs, driver, evidence(), request(), axis,
                                reference, options(), now + DEADLINE, now);
        if (status)
            startFrame = first;
        return status;
    }
    void finish() {
        for (unsigned i = 0; session.busy() && i < 1000; ++i)
            step();
        CHECK(!session.busy());
    }
    unsigned writes(uint16_t index, uint32_t value) const {
        unsigned count = 0;
        for (unsigned i = startFrame; i < wire.sentCount; ++i)
            count += wire.sent[i].data[0] != 0x40 && indexOf(wire.sent[i]) == index &&
                     valueOf(wire.sent[i]) == value;
        return count;
    }
    void running() {
        for (unsigned i = 0;
             i < 250 && !session.homeAction().activity.present && session.homeActive(); ++i)
            step();
        CHECK(session.homeActive() && session.homeAction().activity.present);
    }
    E::StopPolicy stopPolicy(bool bestEffort = false) const {
        E::StopPolicy p;
        p.options.service = reads();
        p.options.observationIntervalUs = 10000;
        p.options.maximumAgeUs = DEADLINE;
        p.deadlineUs = now + 100000;
        p.bestEffortDeadlineUs = bestEffort ? p.deadlineUs : 0;
        return p;
    }
};
// Both orders use the same owner, actual acknowledged controlword and current input reads.
// Substitute the acquired selector for the fixture's usual disabled-limit placeholder.
L::DriverContext readSelector(Rig& r) {
    L::DriverContext limits;
    const auto op = r.session.beginOperation(r.now + DEADLINE, r.now);
    CHECK(op && L::prepareDriverRead(limits, r.current(), op, r.now, r.now + DEADLINE, reads(),
                                     L::DriverGroup::SOFT_LIMITS));
    r.read(limits.read);
    return limits;
}
M::Status homeWithSelector(Rig& r, const L::DriverContext& limits) {
    const auto options = r.options();
    r.limits.softLimits = limits;
    return r.session.requestHome(r.state, r.identity, r.inputs, r.driver, r.evidence(), r.request(),
                                 r.axis, r.reference, options, r.now + DEADLINE, r.now);
}
M::Status changeSelector(Rig& r, L::SoftLimitEnable enable) {
    auto current = r.current();
    E::ProbeSettings settings(r.owner, r.services, r.session, current);
    const auto prior = readSelector(r);
    r.readState();
    CHECK(settings.setPrerequisites(prior, r.state, nullptr, L::SettingsModel::CL86_C, reads(),
                                    DEADLINE));
    L::SoftLimitSettings candidate;
    candidate.enable = enable;
    const unsigned first = r.wire.sentCount;
    const auto status = settings.requestSoftLimits(candidate, r.now, r.now + DEADLINE);
    if (!status) {
        r.step();
        CHECK(!settings.retained() && r.wire.sentCount == first);
        return status;
    }

    struct Guard {
        E::ProbeSettings& settings;
        O::SequenceId sequence;
    } guard{settings, r.session.sequence()};
    r.wire.boardContext = &guard;
    r.wire.boardAllowsDownload = [](void* context, const C::SdoTransfer& work, uint64_t now) {
        auto& g = *static_cast<Guard*>(context);
        return g.settings.preflight(g.sequence, work, now);
    };
    for (unsigned i = 0; i < 32 && settings.active(); ++i) {
        CHECK(settings.service(r.now));
        r.step();
    }
    r.wire.boardAllowsDownload = nullptr;
    r.wire.boardContext = nullptr;
    const auto& result = settings.context();
    CHECK(result.state == L::SettingsState::SUCCEEDED && result.changed == 1 &&
          result.confirmed == 1 && !result.uncertain);
    CHECK(r.wire.sentCount == first + 5 && indexOf(r.wire.sent[first]) == 0x2202);
    L::DriverObservation observed;
    CHECK(L::getDriver(result, result.reservation, current, r.now, DEADLINE, observed));
    CHECK(observed.softLimitSelectorRaw == uint16_t(enable) &&
          observed.minimumNative == -40 && observed.maximumNative == 90);
    CHECK(settings.finishBinding(r.now) && settings.release());
    CHECK(!r.session.latestControl());
    r.axis.binding = current.channel.binding;
    r.reference = M::AxisReference();
    return status;
}
void selectorAndHomeOrders() {
    scenario = "completed home blocks selector arming";
    {
        Rig r;
        r.ready();
        const auto limits = readSelector(r);
        CHECK(homeWithSelector(r, limits));
        r.finish();
        CHECK(r.session.homeAction().state == M::ActionState::SUCCEEDED);
        CHECK(r.drive.monitor & L::MONITOR_HOMING_COMPLETE);
        // One explicit 000F, five home parameters and the trigger preceded the refusal.
        const auto earlier = r.drive.downloads;
        CHECK(earlier == 7 && r.writes(0x6040, 15) == 1 && r.writes(0x6040, 31) == 1);
        const auto refused = changeSelector(r, L::SoftLimitEnable::AFTER_HOMING);
        CHECK(!refused && refused.detail == int32_t(M::ReadError::STATE));
        CHECK(std::strstr(refused.msg, "homing complete"));
        CHECK(!r.drive.selector && r.drive.downloads == earlier);
    }
    scenario = "armed selector blocks home until explicitly disabled";
    Rig r;
    CHECK(r.session.open(target(), L::SettingsModel::CL86_C, 1, r.now));
    CHECK(changeSelector(r, L::SoftLimitEnable::AFTER_HOMING));
    CHECK(r.drive.downloads == 1);
    r.homePrerequisites();
    const auto armed = readSelector(r);
    CHECK(L::getSoftLimitState(armed, r.state, r.current(), r.now, DEADLINE) ==
          L::SoftLimitState::UNKNOWN);
    const auto first = r.wire.sentCount;
    const auto refused = homeWithSelector(r, armed);
    CHECK(!refused && refused.detail == int32_t(M::HomeError::INPUT));
    CHECK(std::strstr(refused.msg, "soft limits"));
    r.step();
    CHECK(!r.session.homeActive() && r.wire.sentCount == first && r.drive.downloads == 2);
    CHECK(changeSelector(r, L::SoftLimitEnable::LIMITS_OFF));
    CHECK(r.drive.downloads == 3);
    r.homePrerequisites();
    const auto disabled = readSelector(r);
    CHECK(L::getSoftLimitState(disabled, r.state, r.current(), r.now, DEADLINE) ==
          L::SoftLimitState::KNOWN_DISABLED);
    CHECK(r.drive.downloads == 4 && homeWithSelector(r, disabled));
    CHECK(r.session.cancelHome(r.now));
    r.finish();
    CHECK(r.drive.downloads == 4 && r.writes(0x6040, 15) == 2 && !r.writes(0x6040, 31));
}

void commonHomingMatchesNative() {
    scenario = "common and native homing traffic and reference epochs";
    Rig direct, selected;
    direct.ready();
    selected.ready();
    auto parameters = selected.request();
    M::AxisHomeRequest request;
    request.searchSpeed = parameters.searchSpeed;
    request.creepSpeed = parameters.creepSpeed;
    // These two native input fields must be supplied by the common caller.
    parameters.searchSpeed.value = parameters.creepSpeed.value = M::Rational(0);
    const auto evidence = selected.evidence();
    const auto options = selected.options();
    O::LichuanAxisInputs facts;
    facts.state = &selected.state;
    facts.identity = &selected.identity;
    facts.axis = &selected.axis;
    facts.reference = &selected.reference;
    facts.home = &evidence;
    facts.homeOptions = &options;
    facts.homeParameters = &parameters;
    facts.inputs = &selected.inputs;
    facts.driver = &selected.driver;
    O::LichuanAxisProfile profile(selected.session, facts);
    M::AxisSession common(profile);
    CHECK(direct.start());
    CHECK(common.prepareHome(request, selected.now + DEADLINE, selected.now));
    unsigned compared = direct.startFrame;
    for (unsigned i = 0; i < 1000 && direct.session.busy(); ++i) {
        direct.step();
        selected.step(&common);
        M::AxisOperationResult result;
        CHECK(common.inspect(M::AxisOperation::HOME, result));
        CHECK(result.native.get<L::HomeContext>() == &selected.session.homeAction());
        const auto& action = direct.session.homeAction();
        CHECK(result.state == action.state && result.outcome == action.outcome &&
              result.execution == action.execution && result.completion == action.completion);
        CHECK(selected.wire.sentCount == direct.wire.sentCount);
        for (; compared < direct.wire.sentCount; ++compared) {
            const M::Frame& a = direct.wire.sent[compared];
            const M::Frame& b = selected.wire.sent[compared];
            CHECK(a.id == b.id && a.extended == b.extended && a.rtr == b.rtr && a.fd == b.fd &&
                  a.brs == b.brs && a.esi == b.esi && a.dlc == b.dlc && a.payloadLength == b.payloadLength);
            CHECK(!std::memcmp(a.data, b.data, a.payloadLength));
        }
    }
    CHECK(compared > direct.startFrame && selected.session.homeAction().state == M::ActionState::SUCCEEDED);
    CHECK(selected.axis.binding.configurationGeneration == direct.axis.binding.configurationGeneration &&
          selected.axis.referenceGeneration == direct.axis.referenceGeneration);
}
enum class HomePdoCase { COMPLETE, WITHDRAW_ROUTE, EXPIRE_SETUP, EXPIRE_TRIGGER };
void homeFromTwoQualifiedRoutes(HomePdoCase trial) {
    scenario = "qualified admission and the home's own coordinate invalidation";
    if (C::SdoClient::PDO_ROUTES < 2)
        return;
    Rig r;
    r.ready();
    const auto t = r.current();
    MotionPdoRig::install(r.services, t, r.now, 2);
    auto status = OwnerRig::frame(0x181, 7);
    status.data[4] = 7;
    status.data[6] = 6;
    r.wire.push(status, r.now + 500, r.owner.controllerEpoch());
    r.wire.push(OwnerRig::frame(0x281, 8), r.now + 500, r.owner.controllerEpoch());
    r.step();
    auto options = r.options();
    options.noDeadline = true;
    options.service.responseTimeoutUs = 100000;
    M::TimingPolicy timing;
    if (trial == HomePdoCase::EXPIRE_SETUP || trial == HomePdoCase::EXPIRE_TRIGGER) {
        timing.pdoAgeUs = trial == HomePdoCase::EXPIRE_SETUP ? 500 : 100000;
        CHECK(r.owner.setTiming(t.channel.binding, timing, r.now));
    }
    const auto attempt = [&]() {
        return r.session.requestHome(r.state, r.identity, r.inputs, r.driver, r.evidence(), r.request(),
                                     r.axis, r.reference, options, 0, r.now);
    };
    options.maximumAgeUs = r.now - r.identity.window.earliestUs - 1;
    const auto expired = attempt();
    CHECK(!expired && std::strstr(expired.msg, "maximumAgeUs"));
    // A positive operation cap can be smaller than one service allowance. With it off, PDO age still applies.
    options.maximumAgeUs = timing.pdoAgeUs ? 0 : 100000;
    r.startFrame = r.wire.sentCount;
    CHECK(attempt());
    const auto& home = r.session.homeAction();
    CHECK(home.admission.source == L::ReadSource::TPDO_DECISION);
    if (timing.pdoAgeUs) {
        if (trial == HomePdoCase::EXPIRE_TRIGGER) {
            for (unsigned i = 0; i < 100 && !home.coordinatesInvalidated; ++i)
                r.step();
            CHECK(home.coordinatesInvalidated && !r.writes(0x6040, 0x001f));
            CHECK(r.now < home.admission.earliestUs + timing.pdoAgeUs);
            r.now = home.admission.earliestUs + timing.pdoAgeUs;
        } else {
            r.step(); // At the inclusive age limit the axis may queue the first parameter.
        }
        r.finish();
        CHECK(home.state == M::ActionState::FAILED && !r.writes(0x6040, 0x001f));
        CHECK(r.writes(0x6098, 29) == (trial == HomePdoCase::EXPIRE_TRIGGER ? 1u : 0u));
        CHECK(std::strstr(r.session.homeRefusal().msg, "pdoAgeUs"));
        return;
    }
    if (trial == HomePdoCase::WITHDRAW_ROUTE) {
        CHECK(r.services.invalidatePdo(0, false, r.now));
        r.finish();
        CHECK(home.state == M::ActionState::FAILED && !r.writes(0x6040, 0x001f));
        return;
    }
    r.finish();
    CHECK(home.state == M::ActionState::SUCCEEDED && r.writes(0x6040, 0x001f) == 1);
    CHECK(home.trigger.transfer.channel.binding.configurationGeneration == t.channel.binding.configurationGeneration + 1);
    CHECK(!r.services.pdo(0)->qualified && !r.services.pdo(1)->qualified);
    CHECK(home.completed.source == L::ReadSource::SDO && home.completed.present);
}

void unboundedHomeExhaustsOwnerRequests() {
    scenario = "unbounded active home retains trigger on owner request identity exhaustion";
    unsigned framesUntilRunning;
    {
        Rig baseline;
        baseline.ready();
        CHECK(baseline.start());
        baseline.running();
        framesUntilRunning = baseline.wire.sentCount;
    }
    // Opening consumes one sequence identity. Each acknowledged transfer then uses one request.
    Rig r(UINT32_MAX - 1 - framesUntilRunning);
    r.ready();
    auto options = r.options();
    options.noDeadline = true;
    options.maxPolls = 0;
    r.startFrame = r.wire.sentCount;
    CHECK(r.session.requestHome(r.state, r.identity, r.inputs, r.driver, r.evidence(), r.request(),
                                r.axis, r.reference, options, 0, r.now));
    r.running();
    r.finish();
    const auto& home = r.session.homeAction();
    CHECK(home.state == M::ActionState::FAILED && home.outcome == M::ActionOutcome::IDS_EXHAUSTED);
    CHECK(home.trigger.transfer.noDeadline && home.completion == M::ActionCompletion::NOT_OBSERVED);
    CHECK(home.activity.present && r.session.homeNeedsStop() && r.writes(0x6040, 31) == 1);
    CHECK(r.wire.sentCount == framesUntilRunning);
}

void signedSetupThroughOwner() {
    scenario = "five acknowledged setup writes precede trigger invalidation";
    Rig r;
    r.ready();
    const unsigned first = r.wire.sentCount;
    const auto original = r.axis.binding;
    const auto generation = r.axis.referenceGeneration;
    const Saved<M::AxisReference> reference(r.reference);
    auto evidence = r.evidence();
    auto request = r.request();
    request.offsetNative = evidence.offsetNative = -123456;
    CHECK(r.session.requestHome(r.state, r.identity, r.inputs, r.driver, evidence,
                                request, r.axis, r.reference, r.options(),
                                r.now + DEADLINE, r.now));

    for (unsigned i = 0; i < 100 && r.wire.sentCount < first + 5; ++i) {
        r.step();
        CHECK(!r.session.homeAction().coordinatesInvalidated);
        CHECK(M::sameBinding(r.axis.binding, original) &&
              r.axis.referenceGeneration == generation);
        reference.unchanged(r.reference);
    }
    CHECK(r.wire.sentCount == first + 5);
    const uint16_t indices[] = {0x6098, 0x6099, 0x6099, 0x609a, 0x607c};
    const uint8_t subindices[] = {0, 1, 2, 0, 0};
    const uint32_t values[] = {29, 120, 60, 100, 0xfffe1dc0};
    for (unsigned i = 0; i < 5; ++i) {
        const auto& frame = r.wire.sent[first + i];
        CHECK(OwnerRig::sdoFrame(frame, 0x601, i == 0 ? 0x2f : 0x23,
                                 indices[i], subindices[i]));
        CHECK(valueOf(frame) == values[i]);
    }

    r.step();
    const auto& home = r.session.homeAction();
    CHECK(r.wire.sentCount == first + 5 && home.setupEvidenceMask == 31 &&
          home.setup == M::ActionExecution::ACKNOWLEDGED);
    for (const auto& terminal : home.setupHistory)
        CHECK(terminal.outcome == C::SdoOutcome::SUCCESS && terminal.protocolAcknowledged &&
              M::sameBinding(terminal.transfer.channel.binding, original));
    CHECK(home.coordinatesInvalidated && !r.reference.nativeKnown &&
          r.axis.referenceGeneration == generation + 1 &&
          r.axis.binding.configurationGeneration == original.configurationGeneration + 1);
    r.finish();
    const auto& trigger = r.wire.sent[first + 5];
    CHECK(OwnerRig::sdoFrame(trigger, 0x601, 0x2b, 0x6040, 0) && valueOf(trigger) == 0x001f);
    CHECK(home.trigger.protocolAcknowledged &&
          M::sameBinding(home.trigger.transfer.channel.binding, r.axis.binding));
}

void completeHomeHasRealNewEpochEvidence() {
    scenario = "method29 real owner and reference";
    Rig r;
    r.ready();
    CHECK(r.start());
    r.finish();
    const L::HomeContext& c = r.session.homeAction();
    if (c.state != M::ActionState::SUCCEEDED)
        std::fprintf(stderr, "home phase%u outcome%u: %s\n", unsigned(c.phase), unsigned(c.outcome),
                     c.status.msg);
    CHECK(c.state == M::ActionState::SUCCEEDED && c.completion == M::ActionCompletion::OBSERVED);
    CHECK(c.absence.present && c.activity.present && c.requiredInputObserved &&
          !c.completed.logicalInputs);
    CHECK(r.axis.binding.configurationGeneration == 8 && r.axis.referenceGeneration == 2 &&
          !r.reference.nativeKnown);
    CHECK(c.trigger.transfer.channel.binding.configurationGeneration == 8 &&
          c.observationEvidence.transfer.channel.binding.configurationGeneration == 8 &&
          c.reservation.target.channel.binding.configurationGeneration == 7);
    CHECK(r.session.binding().configurationGeneration == 8 && r.session.latestControl() &&
          r.session.latestControl()->transfer.channel.binding.configurationGeneration == 8);
    CHECK(!r.session.homeNeedsStop() && r.writes(0x6040, 31) == 1 && !r.writes(0x6040, 15));
    M::AxisReference result;
    CHECK(L::getHomeReference(c, r.current(), r.axis, r.now, DEADLINE, result) &&
          result.nativeKnown);
    const Saved<M::AxisReference> saved(result);
    auto rebooted = r.current();
    ++rebooted.nodeGeneration;
    CHECK(!L::getHomeReference(c, rebooted, r.axis, r.now, DEADLINE, result));
    saved.unchanged(result);
    CHECK(M::invalidateAxisReference(r.axis, r.reference, M::ReferenceLoss::COORDINATES));
    CHECK(!L::getHomeReference(c, r.current(), r.axis, r.now, DEADLINE, result));
    saved.unchanged(result);
}
void explicitStopKeepsHomeAndStopSeparate() {
    scenario = "mode6 stop uses current reservation";
    Rig r;
    r.drive.complete = false;
    r.ready();
    CHECK(r.start());
    r.running();
    CHECK(r.session.requestStop(L::StopKind::HALT, r.session.homeObservation(), r.stopPolicy(),
                                r.now) == E::StopPath::CONFIRMED);
    r.finish();
    const L::HomeContext& c = r.session.homeAction();
    CHECK(c.state == M::ActionState::FAILED && c.interruption == M::HomeInterruption::STOP);
    CHECK(c.stopOperation > c.operation && c.stopExecution == M::ActionExecution::ACKNOWLEDGED);
    CHECK(c.stopEvidence.transfer.channel.binding.configurationGeneration == 8);
    CHECK(r.writes(0x6040, 15) == 1 && r.writes(0x6040, 31) == 1 && !r.session.homeNeedsStop());
}
void cancelledSetupKeepsOriginalReference() {
    scenario = "withdraw before final setup acknowledgement and trigger invalidation";
    Rig r;
    r.ready();
    const auto original = r.axis.binding;
    const auto generation = r.axis.referenceGeneration;
    const Saved<M::AxisReference> reference(r.reference);
    CHECK(r.start());
    for (unsigned i = 0; i < 100 && !r.writes(0x607c, 0); ++i)
        r.step();
    CHECK(r.writes(0x607c, 0) == 1 && r.session.homeAction().setupEvidenceMask == 15);
    CHECK(r.session.cancelHome(r.now));
    r.finish();
    const auto& home = r.session.homeAction();
    CHECK(home.state == M::ActionState::FAILED && home.effectsPossible &&
          !home.coordinatesInvalidated && home.execution == M::ActionExecution::NOT_TRANSMITTED);
    CHECK(M::sameBinding(r.axis.binding, original) &&
          r.axis.referenceGeneration == generation);
    reference.unchanged(r.reference);
    CHECK(!r.writes(0x6040, 31) && !r.session.homeNeedsStop());
}
void interruptedSetupRetiresHomeRead() {
    scenario = "method changed before trigger, old coordinates still valid";
    for (unsigned lost = 0; lost < 2; ++lost) {
        Rig r;
        r.ready();
        L::DriverContext prior;
        const auto op = r.session.beginOperation(r.now + DEADLINE, r.now);
        CHECK(op && L::prepareDriverRead(prior, r.current(), op, r.now, r.now + DEADLINE,
                                        reads(), L::DriverGroup::HOMING));
        r.read(prior.read);
        L::DriverObservation observed;
        CHECK(L::getDriver(prior, r.current(), r.now, DEADLINE, observed) &&
              observed.homeMethodRaw == 24);
        L::DriverContext* retained[] = {&prior, &r.driver};
        CHECK(r.session.retainSettings(retained, 2));
        const Saved<M::AxisReference> reference(r.reference);
        r.drive.muteMethod = lost;
        CHECK(r.start());
        for (unsigned i = 0; i < 100 && !r.writes(0x6098, 29); ++i)
            r.step();
        CHECK(r.writes(0x6098, 29) == 1);
        if (!lost)
            CHECK(r.session.cancelHome(r.now));
        r.finish();
        const auto& home = r.session.homeAction();
        CHECK(r.drive.method == 29 && r.drive.downloads == 2 && !r.writes(0x6040, 31));
        CHECK(home.state == M::ActionState::FAILED && home.effectsPossible &&
              !home.coordinatesInvalidated && home.setupEvidenceMask == 1);
        CHECK(home.uncertain == bool(lost));
        reference.unchanged(r.reference);
        observed.homeMethodRaw = 99;
        const Saved<L::DriverObservation> saved(observed);
        CHECK(!L::getDriver(prior, r.current(), r.now, DEADLINE, observed));
        saved.unchanged(observed);
        CHECK(prior.read.invalidated && prior.read.values[1].raw == 24);
        CHECK(L::getDriver(r.driver, r.current(), r.now, DEADLINE, observed));
    }
}
void cancelledQueuedTriggerKeepsWithdrawalWithoutMotion() {
    scenario = "queued trigger cancellation boundary";
    Rig r;
    r.ready();
    CHECK(r.start());
    for (unsigned i = 0; i < 100 && !r.session.homeAction().coordinatesInvalidated; ++i)
        r.step();
    CHECK(r.session.homeAction().coordinatesInvalidated && r.session.homeActive());
    CHECK(r.session.cancelHome(r.now));
    r.finish();
    CHECK(r.axis.binding.configurationGeneration == 8 && !r.reference.nativeKnown &&
          !r.writes(0x6040, 31));
    CHECK(r.session.homeAction().execution == M::ActionExecution::NOT_TRANSMITTED &&
          !r.session.homeNeedsStop());
}
void escalationRetainsTheFirstStopFailure() {
    scenario = "first HALT failure survives explicit best-effort escalation";
    Rig r;
    r.drive.complete = false;
    r.ready();
    CHECK(r.start());
    r.running();
    CHECK(r.session.requestStop(L::StopKind::HALT, r.session.homeObservation(), r.stopPolicy(true),
                                r.now) == E::StopPath::CONFIRMED);
    const uint32_t first = r.session.stopAction(L::StopKind::HALT).operation;
    CHECK(r.session.requestStop(L::StopKind::QUICK_STOP, r.session.homeObservation(),
                                r.stopPolicy(true), r.now) != E::StopPath::NONE);
    r.finish();
    CHECK(r.session.homeAction().stopOperation == first &&
          r.session.homeAction().stopOutcome == M::ActionOutcome::CANCELLED);
    CHECK(r.session.homeAction().interruption == M::HomeInterruption::STOP &&
          r.session.homeNeedsStop());
    CHECK(r.writes(0x6040, 11) == 1);
}
void unknownTriggerSurvivesReopenAndBestEffortStop() {
    scenario = "lost trigger reply persistent uncertainty";
    Rig r;
    r.drive.muteTrigger = true;
    r.ready();
    CHECK(r.start());
    r.finish();
    const L::HomeContext& c = r.session.homeAction();
    CHECK(c.state == M::ActionState::FAILED && c.execution == M::ActionExecution::UNKNOWN &&
          r.session.homeNeedsStop());
    CHECK(r.writes(0x6040, 31) == 1 && !r.start());
    CHECK(r.session.requestStop(L::StopKind::QUICK_STOP, r.session.homeObservation(),
                                r.stopPolicy(true), r.now) != E::StopPath::NONE);
    r.finish();
    CHECK(r.session.homeNeedsStop() &&
          r.session.homeAction().execution == M::ActionExecution::UNKNOWN);
    CHECK(r.writes(0x6040, 31) == 1 && r.writes(0x6040, 11) == 1);
    const Saved<L::HomeContext> terminal(r.session.homeAction());
    CHECK(r.session.close());
    CHECK(r.session.open(r.current(), L::SettingsModel::CL86_C, 1, r.now));
    terminal.unchanged(r.session.homeAction());
    CHECK(r.session.homeNeedsStop() && !r.start());
    // Prompt 55, default reuse policy. The trigger's response timeout staged one cleanup abort
    // naming 6040:00, handed off directly after it and so still ahead of the explicit 000B. The
    // accepted best-effort stop ended the node's pending resync: no marker follows it, even after
    // its result is released, since its own reply could still confirm a later 6040 write;
    // reopening is explicit intent. The route stays quarantined, nothing is resent and the
    // uncertain home stays fenced.
    for (unsigned i = 0; i < 10; ++i)
        r.step();
    unsigned trigger = r.startFrame;
    while (trigger < r.wire.sentCount &&
           !(OwnerRig::sdoFrame(r.wire.sent[trigger], 0x601, 0x2b, 0x6040, 0) &&
             valueOf(r.wire.sent[trigger]) == 0x001f))
        ++trigger;
    CHECK(r.wire.sentCount == trigger + 3 &&
          OwnerRig::isTimeoutAbort(r.wire.sent[trigger + 1], 0x601, 0x6040) &&
          OwnerRig::sdoFrame(r.wire.sent[trigger + 2], 0x601, 0x2b, 0x6040, 0) &&
          valueOf(r.wire.sent[trigger + 2]) == 0x000b);
    CHECK(r.drive.clientAborts == 1 &&
          OwnerRig::isTimeoutAbort(r.drive.lastClientAbort, 0x601, 0x6040));
    CHECK(r.services.unresolved(0) && r.services.requalifications(0) == 0 &&
          r.owner.stats().markers == 0);
    O::Health health;
    CHECK(r.owner.health(r.current().channel.binding, health) && !health.acceptedCorrelation &&
          !health.resyncPending);
    terminal.unchanged(r.session.homeAction());
    CHECK(r.session.homeNeedsStop() && !r.start() && r.writes(0x6040, 31) == 1 &&
          r.writes(0x6040, 11) == 1);
}
void handoverRejectsChangedAxis() {
    scenario = "configuration mutation before controller handover";
    Rig r;
    r.ready();
    CHECK(r.start());
    r.session.service(r.now);
    ++r.axis.binding.configurationGeneration;
    r.finish();
    CHECK(r.session.homeAction().state == M::ActionState::FAILED && r.wire.preflightRefusals == 1);
    CHECK(!r.session.homeRefusal().isOk() && !r.writes(0x6098, 29));
}
void staleReferenceRefusesBeforeAnySetup() {
    scenario = "known stale trigger witness refuses atomically before setup";
    Rig r;
    r.ready();
    ++r.reference.referenceGeneration;
    const unsigned frames = r.wire.sentCount;
    const uint32_t operation = r.session.nextOperation();
    const Saved<L::HomeContext> before(r.session.homeAction());
    CHECK(!r.start());
    before.unchanged(r.session.homeAction());
    CHECK(r.session.nextOperation() == operation && r.wire.sentCount == frames &&
          !r.session.busy());
    r.step();
    CHECK(r.wire.sentCount == frames);
}
void lostStopReplyKeepsIndependentFailure() {
    scenario = "lost mode6 interrupt reply keeps home and stop uncertainty";
    Rig r;
    r.drive.complete = false;
    r.ready();
    CHECK(r.start());
    r.running();
    r.drive.muteStop = true;
    CHECK(r.session.requestStop(L::StopKind::HALT, r.session.homeObservation(), r.stopPolicy(),
                                r.now) == E::StopPath::CONFIRMED);
    r.finish();
    const L::HomeContext& c = r.session.homeAction();
    CHECK(c.interruption == M::HomeInterruption::STOP && c.stopOperation > c.operation &&
          c.execution == M::ActionExecution::ACKNOWLEDGED && c.trigger.protocolAcknowledged &&
          c.stopExecution == M::ActionExecution::UNKNOWN && !c.stopStatus.isOk() &&
          r.session.homeNeedsStop());
    CHECK(r.writes(0x6040, 15) == 1 && !r.writes(0x6040, 11) && !r.start());
}
void bootUpRevokesTheRunningHome() {
    scenario = "boot-up invalidates possible home execution";
    Rig r;
    r.drive.complete = false;
    r.ready();
    CHECK(r.start());
    r.running();
    M::Frame boot = OwnerRig::frame(0x701, 1);
    boot.data[0] = 0;
    r.wire.push(boot, r.now + 500, r.owner.controllerEpoch());
    r.step();
    r.finish();
    const L::HomeContext& c = r.session.homeAction();
    CHECK(c.state == M::ActionState::FAILED && c.completion == M::ActionCompletion::NOT_OBSERVED &&
          r.session.homeNeedsStop() && !r.reference.nativeKnown);
    CHECK(r.writes(0x6040, 31) == 1 && !r.writes(0x6040, 15) && !r.writes(0x6040, 11));
    M::AxisReference reference;
    reference.nativePosition = 123;
    const Saved<M::AxisReference> saved(reference);
    CHECK(!L::getHomeReference(c, r.current(), r.axis, r.now, DEADLINE, reference));
    saved.unchanged(reference);
}
// Delay the session for one owner turn after the final feedback reply.
void rebootBeforeSettlement(Rig& r, unsigned finalCycle) {
    for (unsigned i = 0; i < 250 && r.session.busy(); ++i) {
        if (r.drive.cycle == finalCycle && r.served < r.wire.sentCount &&
            OwnerRig::sdoFrame(r.wire.sent[r.served], 0x601, 0x40, 0x606c, 0))
            break;
        r.step();
    }
    CHECK(r.drive.cycle == finalCycle && r.served + 1 == r.wire.sentCount &&
          OwnerRig::sdoFrame(r.wire.sent[r.served], 0x601, 0x40, 0x606c, 0));
    r.serviceOwner();
    CHECK(r.session.busy() && r.owner.sequence(r.session.sequence()));
    M::Frame boot = OwnerRig::frame(0x701, 1);
    boot.data[0] = 0;
    r.wire.push(boot, r.now + 500, r.owner.controllerEpoch());
    r.step();
    CHECK(!r.owner.sequence(r.session.sequence()));
}
void bootUpBeforeStopSettlement() {
    scenario = "boot-up between the final HALT upload and stop settlement";
    Rig r;
    r.ready();
    CHECK(r.start());
    r.running();
    CHECK(r.session.requestStop(L::StopKind::HALT, r.session.homeObservation(), r.stopPolicy(),
                                r.now) == E::StopPath::CONFIRMED);
    rebootBeforeSettlement(r, r.drive.cycle);
    const auto& stop = r.session.stopAction(L::StopKind::HALT);
    CHECK(stop.observationEvidencePresent && stop.observationEvidence.transfer.index == 0x606c &&
          stop.observationEvidence.outcome == C::SdoOutcome::SUCCESS);
    CHECK(stop.state == M::ActionState::FAILED && stop.outcome == M::ActionOutcome::INVALIDATED &&
          stop.completion == M::ActionCompletion::NOT_OBSERVED);
    const auto& home = r.session.homeAction();
    CHECK(home.interruption == M::HomeInterruption::STOP && home.stopOperation == stop.operation &&
          home.stopExecution == M::ActionExecution::ACKNOWLEDGED &&
          home.stopOutcome == M::ActionOutcome::INVALIDATED && home.needsStop &&
          r.session.homeNeedsStop());
    const unsigned sent = r.wire.sentCount;
    r.step();
    CHECK(!r.session.busy() && r.wire.sentCount == sent && r.writes(0x6040, 31) == 1 &&
          r.writes(0x6040, 15) == 1 && !r.writes(0x6040, 11));
}
void bootUpBeforeHomeSettlement() {
    scenario = "boot-up after the last upload but before session settlement";
    Rig r;
    r.ready();
    CHECK(r.start());
    r.running();
    const auto targetBeforeBoot = r.current();
    rebootBeforeSettlement(r, 3);
    const auto& home = r.session.homeAction();
    CHECK(home.observationEvidencePresent && home.observationEvidence.transfer.index == 0x606c &&
          home.observationEvidence.outcome == C::SdoOutcome::SUCCESS);
    CHECK(home.state == M::ActionState::FAILED &&
          home.interruption == M::HomeInterruption::INVALIDATED &&
          home.completion == M::ActionCompletion::NOT_OBSERVED && !home.completed.present);
    CHECK(home.execution == M::ActionExecution::ACKNOWLEDGED && r.session.homeNeedsStop());
    M::AxisReference result;
    result.nativePosition = 123;
    const Saved<M::AxisReference> saved(result);
    CHECK(!L::getHomeReference(home, targetBeforeBoot, r.axis, r.now, DEADLINE, result));
    saved.unchanged(result);
    const unsigned sent = r.wire.sentCount;
    r.step();
    CHECK(!r.session.busy() && r.wire.sentCount == sent && r.writes(0x6040, 31) == 1 &&
          !r.writes(0x6040, 15) && !r.writes(0x6040, 11));
}
void controllerLossRetainsTheLaterStopFailure() {
    scenario = "bus-off home failure and later held-stop failure remain separate";
    Rig r;
    r.drive.complete = false;
    r.ready();
    CHECK(r.start());
    r.running();
    CHECK(r.owner.reportController(C::ControllerState::BUS_OFF, r.now));
    r.session.service(r.now);
    r.finish();
    const M::ActionOutcome homeOutcome = r.session.homeAction().outcome;
    const M::HomeInterruption homeInterruption = r.session.homeAction().interruption;
    CHECK(r.session.homeAction().state == M::ActionState::FAILED && r.session.homeNeedsStop());
    M::Status why;
    CHECK(r.session.requestStop(L::StopKind::QUICK_STOP, r.session.homeObservation(),
                                r.stopPolicy(true), r.now, &why) == E::StopPath::NONE);
    CHECK(why.msg && std::strstr(why.msg, "INHIBITED"));
    const L::HomeContext& home = r.session.homeAction();
    CHECK(home.stopOperation == 0 && r.session.bestEffort().state == M::ActionState::EMPTY);
    CHECK(home.outcome == homeOutcome && home.interruption == homeInterruption &&
          home.state == M::ActionState::FAILED && r.session.homeNeedsStop());
    CHECK(r.writes(0x6040, 31) == 1 && !r.writes(0x6040, 15) && !r.writes(0x6040, 11));
}
void routedFaultAndPreflightNeverResumeHome() {
    scenario = "routed home fault and guard withdrawal";
    for (unsigned late = 0; late < 2; ++late) {
        Rig r;
        r.drive.complete = false;
        r.ready();
        CHECK(r.start());
        if (late) {
            r.running();
            CHECK(r.session.cancelHome(r.now, M::HomeInterruption::DRIVE_FAULT));
        } else {
            r.session.service(r.now);
            r.wire.driveFault = true;
        }
        r.finish();
        CHECK(r.session.faultBlocked() && r.session.homeAction().state == M::ActionState::FAILED &&
              r.session.homeAction().interruption == M::HomeInterruption::DRIVE_FAULT);
        CHECK(r.session.homeNeedsStop() == bool(late) && !r.writes(0x6040, 15) &&
              !r.writes(0x6040, 11));
        if (!late)
            CHECK(r.wire.preflightRefusals == 1 && !r.writes(0x6098, 29));
        const unsigned frames = r.wire.sentCount;
        r.step();
        CHECK(r.wire.sentCount == frames && !r.start());
    }
}
void deadlineAfterStartCannotPublishReference() {
    scenario = "processing cutoff after possible home trigger";
    Rig r;
    r.drive.complete = false;
    r.ready();
    CHECK(r.start());
    r.running();
    r.now = r.session.homeAction().deadlineUs - 500;
    r.step();
    r.finish();
    const L::HomeContext& c = r.session.homeAction();
    CHECK(c.state == M::ActionState::FAILED && c.outcome == M::ActionOutcome::DEADLINE &&
          r.session.homeNeedsStop() && c.completion == M::ActionCompletion::NOT_OBSERVED);
    CHECK(r.writes(0x6040, 31) == 1 && !r.writes(0x6040, 15) && !r.writes(0x6040, 11));
}
} // namespace
int main() {
    selectorAndHomeOrders();
    commonHomingMatchesNative();
    signedSetupThroughOwner();
    completeHomeHasRealNewEpochEvidence();
    unboundedHomeExhaustsOwnerRequests();
    homeFromTwoQualifiedRoutes(HomePdoCase::COMPLETE);
    homeFromTwoQualifiedRoutes(HomePdoCase::WITHDRAW_ROUTE);
    homeFromTwoQualifiedRoutes(HomePdoCase::EXPIRE_SETUP);
    homeFromTwoQualifiedRoutes(HomePdoCase::EXPIRE_TRIGGER);
    explicitStopKeepsHomeAndStopSeparate();
    cancelledSetupKeepsOriginalReference();
    interruptedSetupRetiresHomeRead();
    cancelledQueuedTriggerKeepsWithdrawalWithoutMotion();
    escalationRetainsTheFirstStopFailure();
    unknownTriggerSurvivesReopenAndBestEffortStop();
    handoverRejectsChangedAxis();
    staleReferenceRefusesBeforeAnySetup();
    lostStopReplyKeepsIndependentFailure();
    bootUpRevokesTheRunningHome();
    bootUpBeforeStopSettlement();
    bootUpBeforeHomeSettlement();
    controllerLossRetainsTheLaterStopFailure();
    routedFaultAndPreflightNeverResumeHome();
    deadlineAfterStartCannotPublishReference();
    std::printf("homing owner: %u checks passed\n", checks);
}
