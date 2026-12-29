// SPDX-License-Identifier: MIT
// HOST_FAKE only. Typed acquisition and settings use the real owner/session boundary;
// this finite scalar dictionary is synthetic traffic, never device qualification.
#include "ProbeConsole.h"
#include "ProbeSettings.h"
#include "SelectedAxis.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace O = MotorControlCANOwner;
namespace E = MotorControlCANExample;
static unsigned checks = 0;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(c)) {                                                                                \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            std::abort();                                                                          \
        }                                                                                          \
    } while (false)
#include "support/OwnerRig.h"

namespace {
constexpr uint64_t DEADLINE = 100000;
constexpr uint64_t AGE = 10000;
constexpr uint8_t STATE =
    uint8_t((1u << unsigned(L::StateBlock::MONITORS)) | (1u << unsigned(L::StateBlock::STATUS)));
L::ReadOptions options() {
    L::ReadOptions value;
    value.responseTimeoutUs = 100;
    return value;
}
template <class T> struct Saved {
    unsigned char bytes[sizeof(T)];
    explicit Saved(const T& value) { std::memcpy(bytes, &value, sizeof value); }
    void unchanged(const T& value) const { CHECK(!std::memcmp(bytes, &value, sizeof value)); }
};
struct Entry {
    uint16_t index;
    uint8_t subindex, width;
    uint32_t raw;
};
// The same scalar, width-checked request/reply fixture as settings_owner_test, narrowed to
// the settings and prerequisites exercised here. An ACK is produced only for a received write.
struct Dictionary {
    Entry values[33] = {
        {0x2100, 0, 2, 1},           {0x2101, 0, 2, 0},      {0x2102, 0, 2, 0},
        {0x6041, 0, 2, 0x8037},      {0x6061, 0, 1, 1},      {0x6040, 0, 2, 0},
        {0x2202, 0, 2, 0},           {0x607d, 0, 1, 2},      {0x607d, 1, 4, 0x80000000u},
        {0x607d, 2, 4, 0x7fffffffu}, {0x6081, 0, 4, 60},     {0x6083, 0, 4, 100},
        {0x6084, 0, 4, 100},         {0x2400, 0, 2, 16},     {0x2400, 1, 2, 0xa500},
        {0x2400, 2, 2, 1},           {0x2400, 3, 2, 2},      {0x2400, 4, 2, 3},
        {0x2400, 5, 2, 0},           {0x2400, 6, 2, 0},      {0x2400, 7, 2, 0},
        {0x2400, 8, 2, 0},           {0x2500, 0, 2, 2},      {0x2501, 0, 2, 4000},
        {0x1000, 0, 4, 0x00040192},  {0x1009, 0, 2, 0x0c},   {0x100a, 0, 2, 0x20},
        {0x1018, 0, 1, 3},           {0x1018, 1, 4, 0x1000}, {0x1018, 2, 4, 1},
        {0x1018, 3, 4, 0},           {0x2000, 0, 2, 0x0400}, {0x2001, 0, 2, 0x0200}};
    unsigned downloads = 0, uploads = 0;
    uint16_t lostIndex = 0;
    uint8_t lostSubindex = 0;
    bool lostDownload = false;
    Entry& find(uint16_t index, uint8_t subindex = 0) {
        for (Entry& e : values)
            if (e.index == index && e.subindex == subindex)
                return e;
        CHECK(false);
        return values[0];
    }
    bool answer(const M::Frame& request, M::Frame& reply) {
        if (request.data[0] == 0x80)
            return false; // An actual client abort is cleanup, never another dictionary request.
        CHECK(request.id == 0x601 && request.payloadLength == 8);
        const uint16_t index = uint16_t(request.data[1] | (uint16_t(request.data[2]) << 8));
        Entry& e = find(index, request.data[3]);
        CHECK(e.width >= 1 && e.width <= 4);
        const bool download = request.data[0] != 0x40;
        if (download) {
            ++downloads;
            CHECK(request.data[0] == (e.width == 2 ? 0x2b : 0x23));
            e.raw = 0;
            for (unsigned i = 0; i < 4 && i < e.width; ++i)
                e.raw |= uint32_t(request.data[4 + i]) << (8 * i);
        } else
            ++uploads;
        if (lostIndex == index && lostSubindex == e.subindex && lostDownload == download)
            return false; // The request arrived; a download's effect survives its lost reply.
        reply = OwnerRig::frame(0x581, 8);
        reply.data[0] = download ? 0x60 : e.width == 1 ? 0x4f : e.width == 2 ? 0x4b : 0x43;
        reply.data[1] = request.data[1];
        reply.data[2] = request.data[2];
        reply.data[3] = request.data[3];
        if (!download)
            for (unsigned i = 0; i < 4 && i < e.width; ++i)
                reply.data[4 + i] = uint8_t(e.raw >> (8 * i));
        return true;
    }
};
struct Wire : OwnerRig::WireBase {
    E::ProbeSettings* settings = nullptr;
    E::AxisSession* session = nullptr;
    E::SelectedAxis* selected = nullptr;
    unsigned settingsGuards = 0;
    static bool guard(void* context, O::SequenceId sequence, const C::SdoTransfer& work,
                      uint64_t now) {
        Wire& wire = static_cast<Wire&>(*static_cast<OwnerRig::WireBase*>(context));
        if (wire.selected)
            return wire.selected->ownsDownload(sequence, work) && wire.selected->preflight(sequence, work, now, false);
        if (wire.settings && wire.settings->retained()) {
            ++wire.settingsGuards;
            return wire.settings->preflight(sequence, work, now);
        }
        return wire.session && wire.session->ownsDownload(sequence, work);
    }
    O::Transport transport() {
        O::Transport value = plumbing();
        value.beforeTransmit = guard;
        return value;
    }
};
struct Rig {
    // Experiment grants below belong exclusively to this HOST_FAKE fixture. They are never
    // installed in ProbeSettings and grant no production CLI or device read permission.
    enum class Environment { HOST_FAKE };
    const Environment environment = Environment::HOST_FAKE;
    C::SdoClient services;
    Wire wire;
    O::CanBusOwner owner;
    E::AxisSession session;
    L::ReadTarget current;
    E::ProbeSettings settings;
    Dictionary drive;
    uint64_t now = 0;
    uint32_t authorization = 0, grantedOperation = 0;
    uint8_t grantedStep = 0;
    unsigned served = 0;
    Rig()
        : owner(services, wire.transport(), 141), session(owner),
          settings(owner, services, session, current) {
        current.channel = OwnerRig::route();
        current.nodeGeneration = 11;
        CHECK(services.configure(0, current.channel, true, true));
        C::NetworkRoute network;
        network.binding = current.channel.binding;
        network.generation = 11;
        network.heartbeatId = 0x701;
        network.emcyId = 0x81;
        CHECK(services.configureNetwork(0, network, C::NetworkObserver(), 0));
        M::Frame heartbeat = OwnerRig::frame(0x701, 1);
        heartbeat.data[0] = 127;
        wire.push(heartbeat, 0);
        CHECK(owner.service(0, OwnerRig::budget()));
        CHECK(services.configurationEligible(0, current.channel.binding, 0));
        CHECK(session.open(current, L::SettingsModel::CL86_C, 1, 0));
        wire.session = &session;
        wire.settings = &settings;
    }
    void grant(const C::SdoTransfer& work) {
        if (work.direction != C::SdoDirection::UPLOAD ||
            work.readEffect != C::SdoReadEffect::UNQUALIFIED)
            return;
        if (work.operation == grantedOperation && work.step == grantedStep)
            return;
        CHECK(environment == Environment::HOST_FAKE);
        CHECK(services.authorizeUploadExperiment(0, work, current.nodeGeneration, ++authorization,
                                                 now));
        grantedOperation = work.operation;
        grantedStep = work.step;
    }
    void turn() {
        ++now;
        CHECK(owner.service(now, OwnerRig::budget()));
        answer();
        session.service(now);
    }
    void answer() {
        for (; served < wire.sentCount; ++served) {
            M::Frame reply;
            if (drive.answer(wire.sent[served], reply))
                wire.push(reply, now + 1);
        }
    }
    C::SdoCompletion exchange(const C::SdoTransfer& work) {
        grant(work);
        CHECK(session.admitPrepared(work, now) == O::BusAdmission::ACCEPTED);
        C::SdoCompletion completion;
        for (unsigned i = 0; i < 200; ++i) {
            turn();
            if (session.settle(completion))
                return completion;
        }
        CHECK(false);
        return completion;
    }
    void read(L::DriverContext& output, L::DriverGroup group) {
        const uint32_t operation = session.beginOperation(DEADLINE, now);
        CHECK(operation &&
              L::prepareDriverRead(output, current, operation, now, DEADLINE, options(), group));
        while (output.read.state == M::ReadState::ACTIVE) {
            L::PreparedRead next;
            CHECK(L::nextDriver(output, now, next) && next.ready);
            const C::SdoCompletion completion = exchange(next.transfer);
            CHECK(L::advanceDriver(output, completion, now));
        }
        CHECK(output.read.state == M::ReadState::SUCCEEDED);
    }
    void readState(L::ReadContext& output) {
        const uint32_t operation = session.beginOperation(DEADLINE, now);
        CHECK(operation &&
              L::prepareState(output, current, operation, now, DEADLINE, options(), STATE));
        while (output.state == M::ReadState::ACTIVE) {
            L::PreparedRead next;
            CHECK(L::nextRead(output, now, next) && next.ready);
            const C::SdoCompletion completion = exchange(next.transfer);
            CHECK(L::advanceRead(output, completion, now));
        }
        CHECK(output.state == M::ReadState::SUCCEEDED);
    }
    void readIdentity(L::ReadContext& output) {
        const uint32_t operation = session.beginOperation(DEADLINE, now);
        CHECK(operation &&
              L::prepareIdentity(output, current, operation, now, DEADLINE, options()));
        while (output.state == M::ReadState::ACTIVE) {
            L::PreparedRead next;
            CHECK(L::nextRead(output, now, next) && next.ready);
            const C::SdoCompletion completion = exchange(next.transfer);
            CHECK(L::advanceRead(output, completion, now));
        }
        CHECK(output.state == M::ReadState::SUCCEEDED);
    }
    L::AxisReservation reservation() {
        const O::SequenceId id = session.sequence();
        const O::Sequence* held = owner.sequence(id);
        CHECK(held && M::sameBinding(held->binding, current.channel.binding));
        L::AxisReservation result;
        result.target = current;
        result.model = L::SettingsModel::CL86_C;
        result.owner = owner.identity();
        result.sequence = uint32_t(id.slot) + 1;
        result.generation = id.generation;
        result.acquiredUs = held->acquiredUs;
        return result;
    }
    C::SdoCompletion acknowledgeControl() {
        C::SdoTransfer work;
        work.channel = current.channel;
        work.operation = work.request = session.beginOperation(DEADLINE, now);
        CHECK(work.operation);
        work.step = 1;
        work.index = 0x6040;
        work.direction = C::SdoDirection::DOWNLOAD;
        work.size = 2;
        work.data[0] = 0x0f;
        work.deadlineUs = DEADLINE;
        work.responseTimeoutUs = 100;
        const C::SdoCompletion result = exchange(work);
        CHECK(result.outcome == C::SdoOutcome::SUCCESS && result.protocolAcknowledged);
        CHECK(session.latestControl());
        return result;
    }
    void prerequisites(L::DriverContext& prior, L::ReadContext& state, L::DriverGroup group,
                       const C::SdoCompletion* control = nullptr) {
        read(prior, group);
        readState(state);
        CHECK(settings.setPrerequisites(prior, state, control, L::SettingsModel::CL86_C, options(),
                                        AGE));
    }
    void grantReadback() {
        // The bridge may already have queued the next typed readback. Authorize that exact
        // copied transfer before the ordinary owner performs native service admission.
        const L::DriverSettingsContext& context = settings.context();
        if (context.state == L::SettingsState::READING_BACK) {
            L::PreparedRead next;
            CHECK(L::nextDriver(context, context.reservation, current.channel.binding, now, next));
            if (next.ready)
                grant(next.transfer);
        }
    }
    void progress() {
        grantReadback();
        turn();
        const M::Status status = settings.service(now);
        CHECK(status || settings.context().state == L::SettingsState::FAILED);
    }
    void finish() {
        for (unsigned i = 0; i < 1000 && settings.active(); ++i)
            progress();
        CHECK(!settings.active());
    }
};
struct ConsoleFixture {
    struct Bytes {
        char output[8192] = {};
        size_t used = 0;
        uint64_t now = 0;
        static bool write(void* context, uint8_t byte) {
            Bytes& self = *static_cast<Bytes*>(context);
            CHECK(self.used + 1 < sizeof self.output);
            self.output[self.used++] = static_cast<char>(byte);
            self.output[self.used] = 0;
            return true;
        }
        static bool clock(void* context, uint64_t& output) {
            output = static_cast<Bytes*>(context)->now;
            return true;
        }
        E::ProbeCallbacks callbacks() {
            E::ProbeCallbacks value;
            value.context = this;
            value.writeByte = write;
            value.nowUs = clock;
            return value;
        }
    } bytes;
    Rig rig;
    E::ProbePlatform platform;
    E::ProbeApp app;
    E::ProbeConsole console;
    explicit ConsoleFixture(bool selectedAxis = false)
        : platform(bytes.callbacks()), app(rig.owner, platform), console(app, rig.owner, platform) {
        CHECK(app.select(rig.current));
        if (selectedAxis) CHECK(rig.session.close());
        else CHECK(console.attachSettings(rig.settings));
    }
    void command(const char* text) {
        for (const char* p = text; *p; ++p)
            console.feed(static_cast<uint8_t>(*p), rig.now);
        console.feed('\n', rig.now);
    }
    void turn() {
        if (rig.wire.selected) {
            bytes.now = ++rig.now;
            CHECK(app.service(rig.now));
            rig.answer();
            console.service(rig.now);
            return;
        }
        rig.grantReadback();
        rig.turn(); // Sole CAN service and session progression, independent of console output.
        bytes.now = rig.now;
        platform.service();
        console.service(rig.now); // The production console owns bridge progression in this path.
    }
    void drain(unsigned turns = 200) {
        for (unsigned i = 0; i < turns; ++i)
            turn();
        if (!console.drained() || platform.stats().outputUsed)
            std::fprintf(stderr, "Undrained console at %llu us:\n%s\n", static_cast<unsigned long long>(rig.now), bytes.output);
        CHECK(console.drained() && platform.stats().outputUsed == 0);
        CHECK(console.stats().outputDropped == 0);
        const char* begin = bytes.output;
        while (*begin) {
            const char* end = std::strchr(begin, '\n');
            CHECK(end && size_t(end - begin + 1) < E::ProbeConsole::RECORD_CAPACITY);
            CHECK(*begin == '{' && end[-1] == '}');
            begin = end + 1;
        }
    }
    void record(uint32_t id, const char* field) {
        char identity[40];
        std::snprintf(identity, sizeof identity, "\"id\":%lu,", static_cast<unsigned long>(id));
        const char* begin = std::strstr(bytes.output, identity);
        CHECK(begin);
        const char* end = std::strchr(begin, '\n');
        const char* found = std::strstr(begin, field);
        if (!found || !end || found >= end)
            std::fprintf(stderr, "Missing [%s] for %s in:\n%s", field, identity, bytes.output);
        CHECK(found && end && found < end);
    }
    void terminal(uint32_t id, const char* field) {
        char identity[40];
        std::snprintf(identity, sizeof identity, "\"id\":%lu,", static_cast<unsigned long>(id));
        for (const char* begin = bytes.output; *begin;) {
            const char* end = std::strchr(begin, '\n');
            CHECK(end);
            const char* type = std::strstr(begin, "\"type\":\"terminal\"");
            const char* request = std::strstr(begin, identity);
            if (type && type < end && request && request < end) {
                const char* found = std::strstr(begin, field);
                CHECK(found && found < end);
                return;
            }
            begin = end + 1;
        }
        std::fprintf(stderr, "Missing terminal %s in:\n%s", identity, bytes.output);
        CHECK(false);
    }
};
L::SoftLimitSettings limits() {
    L::SoftLimitSettings value;
    value.enable = L::SoftLimitEnable::AFTER_HOMING;
    return value;
}
L::IoSettings inputs() {
    L::IoSettings value;
    value.invertedInputs = 1;
    for (unsigned i = 0; i < 7; ++i)
        value.functions[i] = L::InputFunction::UNDEFINED;
    return value;
}
void invalidWholeCandidatesDoNotStartWork() {
    Rig rig;
    CHECK(!rig.settings.requestIo(inputs(), rig.now, DEADLINE));
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
    const uint32_t operation = rig.session.nextOperation();
    CHECK(!rig.settings.setPrerequisites(prior, state, nullptr, L::SettingsModel::OL86_C, options(),
                                         AGE));
    CHECK(!rig.settings.retained() && rig.session.nextOperation() == operation);
    const unsigned sent = rig.wire.sentCount;
    L::IoSettings bad = inputs();
    bad.functions[6] = L::InputFunction::UNKNOWN; // Last field invalid; no valid prefix may escape.
    CHECK(!rig.settings.requestIo(bad, rig.now, DEADLINE));
    CHECK(!rig.settings.retained() && rig.session.nextOperation() == operation);
    CHECK(!rig.session.busy() && rig.wire.settingsGuards == 0);
    rig.turn();
    CHECK(rig.wire.sentCount == sent && rig.drive.downloads == 0);
    L::ReadContext stale = state;
    ++stale.target.channel.binding.configurationGeneration;
    CHECK(rig.settings.setPrerequisites(prior, stale, nullptr, L::SettingsModel::CL86_C, options(),
                                        AGE));
    CHECK(!rig.settings.requestIo(inputs(), rig.now, DEADLINE));
    CHECK(!rig.settings.retained() && rig.session.nextOperation() == operation);
}
// O2 uses the full writer on a host fake. Preserve UNKNOWN so a trial cannot
// silently become a repair of an undocumented assignment.
L::IoSettings polarityTrial(const L::IoObservation& observed, unsigned input) {
    CHECK(input < 3);
    L::IoSettings candidate;
    candidate.invertedInputs =
        uint16_t((observed.inputPolarityRaw & L::INPUT_POLARITY_BITS) ^ (1u << input));
    for (unsigned i = 0; i < 7; ++i)
        candidate.functions[i] = observed.inputFunctions[i];
    return candidate;
}
void checkInputUploads(const Rig& rig, unsigned first) {
    for (unsigned sub = 0; sub <= 8; ++sub) {
        const auto& frame = rig.wire.sent[first + sub];
        CHECK(frame.data[0] == 0x40 && frame.data[1] == 0 && frame.data[2] == 0x24 &&
              frame.data[3] == sub);
    }
}
void checkTrialImage(const L::IoObservation& observed, uint16_t polarity) {
    const uint16_t functions[] = {1, 2, 3, 7, 0, 5, 13};
    CHECK(observed.ioEntries == 16 && observed.inputPolarityRaw == polarity);
    for (unsigned i = 0; i < 7; ++i)
        CHECK(observed.inputFunctionRaw[i] == functions[i]);
}
void seedTrial(Rig& rig) {
    // Include reserved bit 7 and upper bits, other polarity bits and non-default roles.
    rig.drive.find(0x2400, 1).raw = 0xa5c8;
    rig.drive.find(0x2400, 5).raw = 7;
    rig.drive.find(0x2400, 7).raw = 5;
    rig.drive.find(0x2400, 8).raw = 13;
}
void checkPolarityChange(Rig& rig, unsigned input, uint16_t before, uint16_t after) {
    const unsigned first = rig.wire.sentCount, grants = rig.authorization;
    const auto generation = rig.current.channel.binding.configurationGeneration;
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
    CHECK(rig.wire.sentCount == first + 14 && rig.authorization == grants + 9);
    checkInputUploads(rig, first);
    L::IoObservation observed;
    CHECK(L::getIo(prior, rig.current, rig.now, AGE, observed));
    checkTrialImage(observed, before);
    CHECK(rig.services.configurationEligible(0, rig.current.channel.binding, rig.now));
    CHECK(rig.settings.requestIo(polarityTrial(observed, input), rig.now, DEADLINE));
    const auto& result = rig.settings.context();
    CHECK(result.changed == 2 && result.requested[1] == after);
    rig.finish();
    CHECK(result.state == L::SettingsState::SUCCEEDED && result.confirmed == 2 &&
          result.effectsPossible && !result.uncertain && result.acknowledgedUs[1]);
    CHECK(rig.wire.sentCount == first + 24 && rig.authorization == grants + 18);
    const uint8_t bytes[] = {0x2b, 0, 0x24, 1, uint8_t(after), uint8_t(after >> 8), 0, 0};
    CHECK(!std::memcmp(rig.wire.sent[first + 14].data, bytes, sizeof bytes));
    checkInputUploads(rig, first + 15);
    CHECK(rig.current.channel.binding.configurationGeneration == generation + 1);
    CHECK(!L::getIo(prior, rig.current, rig.now, AGE, observed));
    CHECK(L::getIo(result, result.reservation, rig.current, rig.now, AGE, observed));
    checkTrialImage(observed, after);
    CHECK(rig.settings.finishBinding(rig.now) && rig.settings.release());
}
void trialAndRestoreOnePolarity() {
    const unsigned inputsInOrder[] = {1, 2, 0};
    for (unsigned input : inputsInOrder) {
        Rig rig;
        seedTrial(rig);
        const uint16_t baseline = 0xa5c8;
        const uint16_t trial = uint16_t(baseline | (1u << input));
        checkPolarityChange(rig, input, baseline, trial);
        // Verify a fresh image before preparing a distinct return on the new generation.
        checkPolarityChange(rig, input, trial, baseline);
        CHECK(rig.drive.downloads == 2 && rig.drive.uploads == 46 && rig.wire.settingsGuards == 2);
    }
}
void refusedPolarityTrials() {
    enum Case { STALE, UNKNOWN_CANDIDATE, UNKNOWN_BASELINE, INELIGIBLE };
    const Case cases[] = {STALE, UNKNOWN_CANDIDATE, UNKNOWN_BASELINE, INELIGIBLE};
    for (Case reason : cases) {
        Rig rig;
        if (reason == UNKNOWN_BASELINE)
            rig.drive.find(0x2400, 5).raw = 99;
        L::DriverContext prior;
        L::ReadContext state;
        rig.read(prior, L::DriverGroup::IO_INPUT_CONFIGURATION);
        L::IoObservation observed;
        CHECK(L::getIo(prior, rig.current, rig.now, AGE, observed));
        L::IoSettings candidate = polarityTrial(observed, 1);
        if (reason == UNKNOWN_BASELINE)
            CHECK(observed.inputFunctionRaw[3] == 99 &&
                  candidate.functions[3] == L::InputFunction::UNKNOWN);
        if (reason == UNKNOWN_CANDIDATE)
            candidate.functions[6] = static_cast<L::InputFunction>(14);
        if (reason == STALE)
            rig.now += AGE + 1; // Age only the configuration. Acquire fresh stopped state below.
        rig.readState(state);
        CHECK(rig.settings.setPrerequisites(prior, state, nullptr, L::SettingsModel::CL86_C,
                                            options(), AGE));
        if (reason == INELIGIBLE) {
            CHECK(rig.services.setServiceAge(0, 1, rig.now));
            rig.now += 2; // The last SDO reply can qualify service even after heartbeat expiry.
        }
        CHECK(rig.services.configurationEligible(0, rig.current.channel.binding, rig.now) ==
              (reason != INELIGIBLE));
        const auto operation = rig.session.nextOperation();
        const auto status = rig.settings.requestIo(candidate, rig.now, DEADLINE);
        CHECK(!status);
        if (reason == INELIGIBLE) {
            CHECK(status.code == M::Err::UNSUPPORTED);
            CHECK(status.detail == int32_t(M::ReadError::TARGET));
        } else {
            const auto error = reason == STALE ? M::ReadError::STATE : M::ReadError::VALUE;
            CHECK(status.detail == int32_t(error));
        }
        rig.turn();
        CHECK(!rig.settings.retained() && rig.session.nextOperation() == operation);
        CHECK(rig.wire.sentCount == 14 && !rig.wire.settingsGuards && !rig.drive.downloads &&
              rig.authorization == 9);
    }
}
void immediateInputTerminalsLeaveNoPendingEdit() {
    for (unsigned cancel = 0; cancel < 2; ++cancel) {
        Rig rig;
        L::DriverContext prior;
        L::ReadContext state;
        rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
        CHECK(rig.settings.captureInputs(rig.now));
        L::InputEdit edit;
        edit.input = 3;
        edit.value = cancel ? 7 : 0; // DI3 already has function zero.
        CHECK(rig.settings.requestInputEdit(edit, rig.now, DEADLINE));
        if (cancel)
            CHECK(rig.settings.cancel(rig.now));
        // A terminal can be released without a further service turn.
        CHECK(!rig.settings.active() && !rig.settings.context().effectsPossible);
        CHECK(rig.settings.context().outcome ==
              (cancel ? M::ReadOutcome::CANCELLED : M::ReadOutcome::SUCCESS));
        CHECK(!rig.settings.inputSnapshot().operation && !rig.settings.inputSnapshot().uncertain);
        CHECK(rig.settings.release());
        rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
        bool started = true;
        CHECK(!rig.settings.requestInputRestore(rig.now, rig.now, started) && started);
        CHECK(rig.settings.requestInputRestore(rig.now, DEADLINE, started) && !started);
        CHECK(rig.settings.captureInputs(rig.now) && !rig.drive.downloads);
    }
}
void inputConfirmationRequiresLiveReservation() {
    enum Change { BOOT, REOPEN, REUSE_OLD_READ };
    const Change changes[] = {BOOT, REOPEN, REUSE_OLD_READ};
    for (Change change : changes) {
        Rig rig;
        L::DriverContext prior;
        L::ReadContext state;
        rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
        CHECK(rig.settings.captureInputs(rig.now));
        const Saved<L::InputSettingsSnapshot> snapshot(rig.settings.inputSnapshot());
        const auto first = rig.wire.sentCount;
        if (change == BOOT) {
            rig.wire.push(OwnerRig::frame(0x701, 1), rig.now + 1);
            rig.turn();
            CHECK(!rig.owner.sequence(rig.session.sequence()));
        } else {
            CHECK(rig.session.close());
            CHECK(rig.session.open(rig.current, L::SettingsModel::CL86_C, 1, ++rig.now));
            if (change == REUSE_OLD_READ)
                CHECK(rig.settings.setPrerequisites(prior, state, nullptr, L::SettingsModel::CL86_C,
                                                    options(), AGE));
        }
        bool started = true;
        CHECK(!rig.settings.requestInputRestore(rig.now, DEADLINE, started) && started);
        CHECK(!rig.settings.captureInputs(rig.now));
        snapshot.unchanged(rig.settings.inputSnapshot());
        CHECK(!rig.settings.retained() && rig.wire.sentCount == first);
    }
}
void delayedPolarityTrial() {
    enum Delay { AT_CAP, BEFORE_ADMISSION, BEFORE_TX };
    const Delay delays[] = {AT_CAP, BEFORE_ADMISSION, BEFORE_TX};
    for (Delay delay : delays) {
        Rig rig;
        L::DriverContext prior;
        L::ReadContext state;
        rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
        L::IoObservation observed;
        CHECK(L::getIo(prior, rig.current, rig.now, AGE, observed));
        const auto generation = rig.current.channel.binding.configurationGeneration;
        rig.now = observed.window.earliestUs + AGE - (delay == AT_CAP ? 1 : 0);
        CHECK(rig.settings.requestIo(polarityTrial(observed, 1), rig.now, DEADLINE));
        if (delay != BEFORE_ADMISSION)
            CHECK(rig.settings.service(rig.now)); // Owner handoff is one turn later.
        CHECK(rig.services.configurationEligible(0, rig.current.channel.binding, rig.now + 1));
        rig.finish();
        const auto& result = rig.settings.context();
        if (delay == AT_CAP) {
            CHECK(result.state == L::SettingsState::SUCCEEDED && result.confirmed == 2);
            CHECK(rig.drive.downloads == 1 && rig.authorization == 18);
        } else {
            CHECK(result.state == L::SettingsState::FAILED && !result.effectsPossible);
            CHECK(!result.confirmed && !result.uncertain && !rig.drive.downloads);
            CHECK(rig.current.channel.binding.configurationGeneration == generation);
            CHECK(rig.wire.sentCount == 14 && rig.authorization == 9);
        }
    }
}
void failedPolarityTrialsStayRetained() {
    enum Failure { LOST_ACK, MISMATCH, LOST_RESTORE_ACK, RESTORE_MISMATCH };
    const Failure cases[] = {LOST_ACK, MISMATCH, LOST_RESTORE_ACK, RESTORE_MISMATCH};
    for (Failure failure : cases) {
        Rig rig;
        seedTrial(rig);
        const bool restore = failure == LOST_RESTORE_ACK || failure == RESTORE_MISMATCH;
        const bool lost = failure == LOST_ACK || failure == LOST_RESTORE_ACK;
        if (restore)
            checkPolarityChange(rig, 1, 0xa5c8, 0xa5ca);
        const uint16_t before = restore ? 0xa5ca : 0xa5c8;
        const uint16_t after = restore ? 0xa5c8 : 0xa5ca;
        const unsigned first = rig.wire.sentCount, grants = rig.authorization;
        const unsigned downloads = rig.drive.downloads;
        L::DriverContext prior;
        L::ReadContext state;
        rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
        L::IoObservation observed;
        CHECK(L::getIo(prior, rig.current, rig.now, AGE, observed));
        checkTrialImage(observed, before);
        if (lost) {
            rig.drive.lostIndex = 0x2400;
            rig.drive.lostSubindex = 1;
            rig.drive.lostDownload = true;
        }
        CHECK(rig.settings.requestIo(polarityTrial(observed, 1), rig.now, DEADLINE));
        const auto& result = rig.settings.context();
        if (!lost) {
            for (unsigned i = 0; i < 100 && result.state == L::SettingsState::WRITING; ++i)
                rig.progress();
            CHECK(result.state == L::SettingsState::READING_BACK && result.confirmed == 2);
            CHECK(rig.drive.find(0x2400, 1).raw == after);
            rig.drive.find(0x2400, 1).raw = before; // Contradict the acknowledged word.
        }
        rig.finish();
        CHECK(result.state == L::SettingsState::FAILED && result.effectsPossible);
        CHECK(result.evidence.transfer.index == 0x2400 && result.evidence.transfer.subindex == 1);
        CHECK(!L::getIo(result, result.reservation, rig.current, rig.now, AGE, observed));
        if (lost) {
            CHECK(result.evidence.transfer.direction == C::SdoDirection::DOWNLOAD);
            CHECK(result.evidence.transmissionPossible);
            CHECK(result.outcome == M::ReadOutcome::SERVICE_TIMEOUT && result.uncertain &&
                  !result.confirmed && !result.evidence.protocolAcknowledged);
            CHECK(rig.drive.find(0x2400, 1).raw == after && !rig.settings.finishBinding(rig.now));
            CHECK(rig.authorization == grants + 9);
        } else {
            CHECK(result.evidence.transfer.direction == C::SdoDirection::UPLOAD);
            CHECK(result.outcome == M::ReadOutcome::REPLY_ERROR && !result.uncertain &&
                  result.confirmed == 2 && result.acknowledgedUs[1]);
            CHECK(result.readback.read.values[1].raw == before && result.requested[1] == after);
            CHECK(rig.authorization == grants + 11);
        }
        CHECK(rig.wire.sentCount == first + (lost ? 16u : 17u));
        const Saved<L::DriverSettingsContext> saved(result);
        for (unsigned i = 0; i < 10; ++i)
            rig.progress();
        saved.unchanged(result);
        CHECK(rig.settings.retained() && rig.drive.downloads == downloads + 1);
        CHECK(rig.wire.sentCount == first + 17);
        if (lost) {
            // The timeout abort and the owner's drain marker do not reconcile the write.
            const uint8_t abort[] = {0x80, 0, 0x24, 1, 0, 0, 4, 5};
            const uint8_t marker[] = {0x40, 0, 0x10, 0, 0, 0, 0, 0};
            CHECK(!std::memcmp(rig.wire.sent[first + 15].data, abort, sizeof abort));
            CHECK(!std::memcmp(rig.wire.sent[first + 16].data, marker, sizeof marker));
            CHECK(rig.owner.stats().markers == 1);
        }
    }
}
void bootBeforeInputSettlement() {
    for (unsigned limited = 0; limited < 2; ++limited) {
        Rig rig;
        if (!limited) {
            seedTrial(rig);
            checkPolarityChange(rig, 1, 0xa5c8, 0xa5ca);
        }
        const unsigned first = rig.wire.sentCount;
        L::DriverContext prior;
        L::ReadContext state;
        rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
        L::IoObservation observed;
        CHECK(L::getIo(prior, rig.current, rig.now, AGE, observed));
        if (limited) {
            CHECK(rig.settings.captureInputs(rig.now));
            L::InputEdit edit;
            edit.input = 3;
            edit.value = 7;
            CHECK(rig.settings.requestInputEdit(edit, rig.now, DEADLINE));
        } else {
            CHECK(rig.settings.requestIo(polarityTrial(observed, 1), rig.now, DEADLINE));
        }
        for (unsigned i = 0; i < 100 && rig.wire.sentCount < first + 24; ++i)
            rig.progress();
        CHECK(rig.wire.sentCount == first + 24);
        const auto& write = rig.wire.sent[first + 14];
        const uint8_t expected[][8] = {{0x2b, 0, 0x24, 1, 0xc8, 0xa5, 0, 0},
                                       {0x2b, 0, 0x24, 5, 7, 0, 0, 0}};
        CHECK(write.id == 0x601 && write.payloadLength == 8 &&
              !std::memcmp(write.data, expected[limited], 8));
        checkInputUploads(rig, first + 15);
        rig.turn(); // Owner retains the last reply before the bridge consumes it.
        rig.wire.push(OwnerRig::frame(0x701, 1), rig.now + 1);
        rig.turn();
        CHECK(!rig.owner.sequence(rig.session.sequence()));
        rig.progress();
        const auto& result = rig.settings.context();
        const auto* last = rig.settings.lastCompletion();
        CHECK(last && last->outcome == C::SdoOutcome::SUCCESS &&
              last->transfer.index == 0x2400 && last->transfer.subindex == 8);
        CHECK(result.effectsPossible && result.confirmed == (limited ? 32 : 2) &&
              result.acknowledgedUs[limited ? 5 : 1] && !result.uncertain);
        const Saved<L::IoObservation> saved(observed);
        CHECK(!L::getIo(result, result.reservation, rig.current, rig.now, AGE, observed));
        saved.unchanged(observed);
        CHECK(result.state == L::SettingsState::FAILED && result.outcome == M::ReadOutcome::INVALIDATED);
        CHECK(result.readback.read.invalidated && result.readback.read.values[8].valid &&
              result.evidencePresent && result.evidence.completedUs == last->completedUs &&
              result.evidence.transfer.operation == result.operation &&
              result.evidence.transfer.step == last->transfer.step &&
              result.evidence.transfer.index == 0x2400 && result.evidence.transfer.subindex == 8);
        CHECK(!L::getIo(result.readback, rig.current, rig.now, AGE, observed));
        saved.unchanged(observed);
        if (limited) {
            const auto& snapshot = rig.settings.inputSnapshot();
            CHECK(!snapshot.operation && snapshot.uncertain);
            L::InputEdit next;
            bool changed = false;
            CHECK(!L::nextInputRestore(snapshot, next, changed));
        }
        CHECK(!rig.settings.finishBinding(rig.now));
        rig.progress();
        CHECK(rig.settings.retained() && !rig.settings.active() && rig.wire.sentCount == first + 24);
    }
}
void explicitSelectorRoundTripAndBindingFollow() {
    Rig rig;
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::SOFT_LIMITS);
    const M::Binding old = rig.current.channel.binding;
    const unsigned downloads = rig.drive.downloads, uploads = rig.drive.uploads;
    CHECK(rig.settings.requestSoftLimits(limits(), rig.now, DEADLINE));
    CHECK(rig.settings.retained() && rig.wire.settingsGuards == 0);
    CHECK(rig.settings.service(rig.now)); // Queue the real prepared write, without TX.
    L::PreparedRead expected;
    CHECK(L::nextDriver(rig.settings.context(), rig.settings.context().reservation,
                        rig.current.channel.binding, rig.now, expected) &&
          expected.ready);
    const Saved<L::DriverSettingsContext> retained(rig.settings.context());
    C::SdoTransfer wrong = expected.transfer;
    wrong.data[0] ^= 1;
    CHECK(!rig.settings.preflight(rig.session.sequence(), wrong, rig.now));
    O::SequenceId foreign = rig.session.sequence();
    ++foreign.generation;
    CHECK(!rig.settings.preflight(foreign, expected.transfer, rig.now));
    retained.unchanged(rig.settings.context());
    CHECK(M::sameBinding(old, rig.current.channel.binding));
    rig.finish();
    const L::DriverSettingsContext& result = rig.settings.context();
    CHECK(result.state == L::SettingsState::SUCCEEDED && result.confirmed == 1);
    CHECK(rig.wire.settingsGuards == 1 && rig.drive.downloads == downloads + 1);
    CHECK(rig.drive.uploads == uploads + 4 && rig.drive.find(0x2202).raw == 1);
    CHECK(rig.current.channel.binding.configurationGeneration == old.configurationGeneration + 1);
    CHECK(rig.owner.matchesChannel(rig.current.channel, rig.current.nodeGeneration));
    CHECK(rig.owner.sequence(rig.session.sequence())); // The original exclusion still holds.
    L::DriverObservation observed;
    CHECK(L::getDriver(result, result.reservation, rig.current, rig.now, AGE, observed));
    CHECK(observed.softLimitSelectorRaw == 1 && observed.minimumNative == INT32_MIN &&
          observed.maximumNative == INT32_MAX);
    CHECK(!M::sameBinding(rig.session.binding(), rig.current.channel.binding));
    CHECK(rig.settings.finishBinding(rig.now));
    CHECK(M::sameBinding(rig.session.binding(), rig.current.channel.binding));
    CHECK(!rig.session.latestControl());
    const unsigned sent = rig.wire.sentCount;
    CHECK(rig.settings.service(rig.now) && rig.settings.finishBinding(rig.now));
    CHECK(rig.settings.release() && !rig.settings.release());
    rig.turn();
    CHECK(rig.wire.sentCount == sent);
    CHECK(!rig.settings.requestSoftLimits(limits(), rig.now, DEADLINE)); // Borrow ended.
}
void partialAcknowledgementRetainsUnknownEffect() {
    Rig rig;
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
    rig.drive.lostIndex = 0x2400;
    rig.drive.lostSubindex = 2;
    rig.drive.lostDownload = true;
    const unsigned downloads = rig.drive.downloads;
    const M::Generation generation = rig.current.channel.binding.configurationGeneration;
    CHECK(rig.settings.requestIo(inputs(), rig.now, DEADLINE));
    rig.finish();
    const L::DriverSettingsContext& result = rig.settings.context();
    CHECK(result.state == L::SettingsState::FAILED &&
          result.outcome == M::ReadOutcome::SERVICE_TIMEOUT);
    CHECK(result.confirmed == 2 && result.effectsPossible && result.uncertain);
    CHECK(result.evidence.transfer.index == 0x2400 && result.evidence.transfer.subindex == 2);
    CHECK(result.evidence.transmissionPossible && !result.evidence.protocolAcknowledged);
    CHECK(rig.drive.downloads == downloads + 2 && rig.wire.settingsGuards == 2);
    CHECK(rig.drive.find(0x2400, 1).raw == 0xa501 && rig.drive.find(0x2400, 2).raw == 0);
    CHECK(rig.drive.find(0x2400, 3).raw == 2); // No third write after the lost reply.
    CHECK(rig.current.channel.binding.configurationGeneration == generation + 1);
    CHECK(!rig.settings.finishBinding(rig.now)); // The unresolved old route cannot migrate.
    const Saved<L::DriverSettingsContext> saved(result);
    for (unsigned i = 0; i < 10; ++i)
        CHECK(rig.settings.service(rig.now));
    saved.unchanged(rig.settings.context());
    CHECK(rig.drive.downloads == downloads + 2);
    CHECK(!rig.settings.requestIo(inputs(), rig.now, DEADLINE));
    const M::Status migration = rig.settings.bindingStatus();
    CHECK(rig.settings.release()); // Explicit history discard cannot repair the route.
    CHECK(rig.settings.bindingStatus().code == migration.code &&
          rig.settings.bindingStatus().detail == migration.detail);
    CHECK(rig.settings.setPrerequisites(prior, state, nullptr, L::SettingsModel::CL86_C, options(),
                                        AGE));
    CHECK(!rig.settings.requestIo(inputs(), rig.now, DEADLINE));
    CHECK(rig.drive.downloads == downloads + 2);
}
void acknowledgementDoesNotHideReadbackFailure() {
    Rig rig;
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::SOFT_LIMITS);
    rig.drive.lostIndex = 0x2202;
    rig.drive.lostDownload = false;
    CHECK(rig.settings.requestSoftLimits(limits(), rig.now, DEADLINE));
    rig.finish();
    const L::DriverSettingsContext& result = rig.settings.context();
    CHECK(result.state == L::SettingsState::FAILED && result.confirmed == 1);
    CHECK(result.outcome == M::ReadOutcome::SERVICE_TIMEOUT && result.uncertain);
    CHECK(result.evidence.transfer.direction == C::SdoDirection::UPLOAD);
    CHECK(rig.drive.downloads == 1 && rig.drive.find(0x2202).raw == 1);
    CHECK(rig.settings.lastCompletion() &&
          rig.settings.lastCompletion()->outcome == C::SdoOutcome::TIMEOUT);
    const unsigned sent = rig.wire.sentCount;
    for (unsigned i = 0; i < 5; ++i)
        CHECK(rig.settings.service(rig.now));
    CHECK(rig.wire.sentCount == sent && rig.drive.downloads == 1);
}
void driverRequiresActualControlAndCompleteCandidate() {
    Rig rig;
    const C::SdoCompletion actual = rig.acknowledgeControl();
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::MOTION_PARAMETERS, &actual);
    L::DriverSettings candidate;
    candidate.positionSpeedRpm = 120;
    candidate.rampUpTimeMs = 200;
    candidate.rampDownTimeMs = 300;
    const uint32_t operation = rig.session.nextOperation();
    const unsigned sent = rig.wire.sentCount;
    C::SdoCompletion fabricated = actual;
    ++fabricated.completedUs;
    CHECK(rig.settings.setPrerequisites(prior, state, &fabricated, L::SettingsModel::CL86_C,
                                        options(), AGE));
    CHECK(!rig.settings.requestDriver(candidate, rig.now, DEADLINE));
    CHECK(!rig.settings.retained() && rig.session.nextOperation() == operation);
    CHECK(rig.settings.setPrerequisites(prior, state, &actual, L::SettingsModel::CL86_C, options(),
                                        AGE));
    L::DriverSettings invalid = candidate;
    invalid.rampDownTimeMs = 2001;
    CHECK(!rig.settings.requestDriver(invalid, rig.now, DEADLINE));
    CHECK(rig.session.nextOperation() == operation && rig.wire.sentCount == sent);
    CHECK(rig.settings.requestDriver(candidate, rig.now, DEADLINE));
    rig.finish();
    const L::DriverSettingsContext& result = rig.settings.context();
    CHECK(result.state == L::SettingsState::SUCCEEDED && result.confirmed == 7);
    CHECK(rig.drive.downloads == 4); // The real prerequisite 000F plus three typed writes.
    CHECK(rig.drive.find(0x6081).raw == 120 && rig.drive.find(0x6083).raw == 200 &&
          rig.drive.find(0x6084).raw == 300);
    CHECK(rig.current.channel.binding.configurationGeneration ==
          prior.read.target.channel.binding.configurationGeneration + 1);
    L::DriverObservation observed;
    CHECK(rig.owner.sequence(rig.session.sequence()));
    CHECK(L::getDriver(result, result.reservation, rig.current, rig.now, AGE, observed));
    CHECK(observed.positionSpeedRpm == 120 && observed.rampUpTimeMs == 200 &&
          observed.rampDownTimeMs == 300);
    CHECK(rig.settings.finishBinding(rig.now) && rig.settings.release());
}
void withdrawalBeforeTransmissionChangesNoConfiguration() {
    Rig rig;
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::SOFT_LIMITS);
    const M::Binding before = rig.current.channel.binding;
    CHECK(rig.settings.requestSoftLimits(limits(), rig.now, DEADLINE));
    CHECK(rig.settings.service(rig.now)); // Admitted locally, before any owner TX turn.
    CHECK(!rig.settings.cancel(rig.now - 1));
    CHECK(rig.settings.cancel(rig.now));
    rig.finish();
    CHECK(rig.settings.context().state == L::SettingsState::FAILED);
    CHECK(rig.settings.context().outcome == M::ReadOutcome::CANCELLED);
    CHECK(!rig.settings.context().effectsPossible && !rig.settings.context().uncertain);
    CHECK(rig.settings.lastCompletion() && !rig.settings.lastCompletion()->transmissionPossible);
    CHECK(M::sameBinding(before, rig.current.channel.binding) && rig.drive.downloads == 0);
    CHECK(rig.settings.release());
}
void loopSelectorUsesTypedReadbackWithoutEncoderWrite() {
    Rig rig;
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::CONTROL);
    const uint32_t operation = rig.session.nextOperation();
    L::ControlSettings invalid;
    CHECK(!rig.settings.requestControl(invalid, rig.now, DEADLINE));
    CHECK(!rig.settings.retained() && rig.session.nextOperation() == operation);
    L::ControlSettings candidate;
    candidate.loopMode = L::LoopMode::OPEN_LOOP;
    CHECK(rig.settings.requestControl(candidate, rig.now, DEADLINE));
    rig.finish();
    const L::DriverSettingsContext& result = rig.settings.context();
    CHECK(result.state == L::SettingsState::SUCCEEDED && result.confirmed == 1);
    CHECK(rig.drive.downloads == 1 && rig.drive.find(0x2500).raw == 1);
    CHECK(rig.drive.find(0x2501).raw == 4000 && rig.wire.settingsGuards == 1);
    L::ControlObservation observed;
    CHECK(rig.owner.sequence(rig.session.sequence()));
    CHECK(L::getControl(result, result.reservation, rig.current, rig.now, AGE, observed));
    CHECK(observed.loopMode == L::LoopMode::OPEN_LOOP && observed.encoderResolutionRaw == 4000);
    CHECK(rig.settings.finishBinding(rig.now) && rig.settings.release());
}
void recordedReapplicationRequiresExactHelperPreparation() {
    Rig rig;
    L::ReadContext identity;
    L::DriverContext prior;
    rig.readIdentity(identity);
    rig.read(prior, L::DriverGroup::MOTION_PARAMETERS);
    const L::AxisReservation originalReservation = rig.reservation();
    E::ConfigurationRecord original;
    CHECK(E::captureConfiguration(original, originalReservation, rig.current, identity, prior, 1,
                                  10, 20, rig.now, AGE));
    const uint32_t originalGeneration = rig.current.channel.binding.configurationGeneration;

    // Change the live registers through the actual typed path; the retained record keeps
    // its older observation rather than pretending it was acquired at the new generation.
    C::SdoCompletion control = rig.acknowledgeControl();
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::MOTION_PARAMETERS, &control);
    L::DriverSettings changed;
    changed.positionSpeedRpm = 120;
    changed.rampUpTimeMs = 200;
    changed.rampDownTimeMs = 300;
    CHECK(rig.settings.requestDriver(changed, rig.now, DEADLINE));
    rig.finish();
    CHECK(rig.settings.finishBinding(rig.now) && rig.settings.release());

    control = rig.acknowledgeControl();
    rig.readIdentity(identity);
    rig.prerequisites(prior, state, L::DriverGroup::MOTION_PARAMETERS, &control);
    const L::AxisReservation live = rig.reservation();
    E::ConfigurationRestoreReview review;
    review.target = rig.current;
    review.fixtureRecord = 10;
    review.firmwareRecord = 20;
    review.routeRecord = 30;
    E::ConfigurationRestoreContext prepared;
    const uint32_t operation = rig.session.nextOperation();
    CHECK(E::prepareConfigurationRestore(prepared, original, review, live, rig.current, identity,
                                         prior, state, control, operation, rig.now, DEADLINE,
                                         options(), AGE));
    const Saved<E::ConfigurationRestoreContext> immutable(prepared);
    const unsigned sent = rig.wire.sentCount;
    for (unsigned field = 0; field < 4; ++field) {
        E::ConfigurationRestoreContext wrong = prepared;
        if (field == 0)
            ++wrong.settings.reservation.generation;
        else if (field == 1)
            ++wrong.settings.operation;
        else if (field == 2)
            --wrong.settings.startedUs;
        else
            --wrong.settings.deadlineUs;
        CHECK(!rig.settings.requestRestore(wrong, rig.now, DEADLINE));
        CHECK(!rig.settings.retained() && rig.session.nextOperation() == operation);
        CHECK(rig.wire.sentCount == sent);
    }
    immutable.unchanged(prepared);
    CHECK(rig.settings.requestRestore(prepared, rig.now, DEADLINE));
    rig.finish();
    CHECK(rig.settings.context().state == L::SettingsState::SUCCEEDED);
    CHECK(rig.settings.context().confirmed == 7 && rig.drive.downloads == 8);
    CHECK(rig.drive.find(0x6081).raw == 60 && rig.drive.find(0x6083).raw == 100 &&
          rig.drive.find(0x6084).raw == 100);
    CHECK(rig.current.channel.binding.configurationGeneration == originalGeneration + 2);
    CHECK(original.configuration.target.channel.binding.configurationGeneration ==
          originalGeneration);
    immutable.unchanged(prepared);
    CHECK(rig.settings.finishBinding(rig.now) && rig.settings.release());
}
void consoleSettingsRejectBeforeAdmissionAndRetainMatchedResult() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    const unsigned initialSent = rig.wire.sentCount;
    const uint32_t initialOperation = rig.session.nextOperation();
    fixture.command("@401 driver limits 1");
    fixture.drain();
    fixture.record(401, "\"ok\":false");
    CHECK(!rig.settings.retained() && rig.session.nextOperation() == initialOperation);
    CHECK(rig.wire.sentCount == initialSent && rig.drive.downloads == 0);

    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::SOFT_LIMITS);
    const unsigned sent = rig.wire.sentCount;
    const uint32_t operation = rig.session.nextOperation();
    fixture.command("@402 driver limits 2");
    fixture.drain();
    fixture.record(402, "native_settings_range");
    CHECK(!rig.settings.retained() && rig.session.nextOperation() == operation);
    CHECK(rig.wire.sentCount == sent);

    fixture.command("@403 driver limits 1");
    fixture.drain();
    fixture.record(403, "\"result\":\"accepted\",\"operation_id\":1");
    fixture.terminal(403, "\"outcome\":\"SETTINGS_READBACK_MATCHED\"");
    fixture.terminal(403, "\"detail\":1");
    fixture.terminal(403, "\"command_id\":403,\"operation_id\":1");
    CHECK(rig.settings.context().state == L::SettingsState::SUCCEEDED);
    CHECK(rig.settings.context().confirmed == 1 && rig.drive.downloads == 1);
    CHECK(rig.drive.find(0x2202).raw == 1 && rig.wire.settingsGuards == 1);
    CHECK(rig.settings.context().readback.read.state == M::ReadState::SUCCEEDED);

    fixture.command("@404 result 1");
    fixture.drain();
    fixture.record(404, "\"outcome\":\"SETTINGS_READBACK_MATCHED\"");
    fixture.record(404, "\"command_id\":403,\"operation_id\":1");
    CHECK(rig.settings.retained());
    CHECK(rig.settings.finishBinding(rig.now)); // Explicit application reconciliation, no traffic.
    fixture.command("@405 release 1");
    fixture.drain();
    fixture.record(405, "\"ok\":true");
    CHECK(!rig.settings.retained() && rig.drive.downloads == 1);
    fixture.command("@406 result 1");
    fixture.drain();
    fixture.record(406, "unknown_operation");
}
void consolePartialWriteKeepsUncertaintyThroughLookupAndRelease() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
    rig.drive.lostIndex = 0x2400;
    rig.drive.lostSubindex = 2;
    rig.drive.lostDownload = true;
    fixture.command("@501 io set 1 0 0 0 0 0 0 0");
    fixture.drain();
    fixture.record(501, "\"result\":\"accepted\",\"operation_id\":1");
    fixture.terminal(501, "\"outcome\":\"SETTINGS_FAILED\"");
    fixture.terminal(501, "\"uncertain\":true");
    fixture.terminal(501, "\"detail\":2");
    CHECK(rig.settings.context().outcome == M::ReadOutcome::SERVICE_TIMEOUT);
    CHECK(rig.settings.context().confirmed == 2 && rig.drive.downloads == 2);
    char nativeOutcome[48], statusDetail[48];
    std::snprintf(nativeOutcome, sizeof nativeOutcome, "\"native_outcome_code\":%u",
                  unsigned(rig.settings.context().outcome));
    std::snprintf(statusDetail, sizeof statusDetail, "\"status_detail\":%ld",
                  static_cast<long>(rig.settings.context().status.detail));
    fixture.terminal(501, nativeOutcome);
    fixture.terminal(501, statusDetail);
    const unsigned sent = rig.wire.sentCount;
    fixture.command("@502 result 1");
    fixture.drain();
    fixture.record(502, "\"outcome\":\"SETTINGS_FAILED\"");
    fixture.record(502, "\"uncertain\":true");
    fixture.record(502, "\"command_id\":501,\"operation_id\":1");
    fixture.record(502, nativeOutcome);
    fixture.record(502, statusDetail);
    CHECK(rig.wire.sentCount == sent && rig.settings.retained());
    fixture.command("@503 release 1");
    fixture.drain();
    fixture.record(503, "\"ok\":true");
    CHECK(!rig.settings.retained() && rig.wire.sentCount == sent);
    CHECK(!rig.owner.matchesChannel(rig.current.channel, rig.current.nodeGeneration));
    CHECK(rig.drive.find(0x2400, 3).raw == 2 && rig.drive.downloads == 2);
}
// Prompt 62: `io stop-input` builds the candidate from the fresh read, keeping the other terminals.
void consoleStopInputKeepsOtherTerminals() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
    const unsigned sent = rig.wire.sentCount;
    const char* const invalid[] = {"@540 io stop-input 7 5 1", "@541 io stop-input 5 4 1",
                                   "@542 io stop-input 5 6 2", "@543 io stop-input 5 6"};
    for (unsigned n = 0; n < 4; ++n) {
        fixture.command(invalid[n]);
        fixture.drain();
        fixture.record(540 + n, "stop_input_di_0_6_function_5_or_6_polarity_0_or_1_required");
    }
    fixture.command("@544 io stop-input 0 5 1"); // DI0 holds origin: freed explicitly first.
    fixture.drain();
    fixture.record(544, "terminal holds origin, a limit or enable");
    CHECK(rig.wire.sentCount == sent && !rig.settings.retained());
    fixture.command("@545 io stop-input 5 6 1");
    fixture.drain();
    fixture.record(545, "\"result\":\"accepted\",\"operation_id\":1");
    fixture.terminal(545, "\"outcome\":\"SETTINGS_READBACK_MATCHED\"");
    CHECK(rig.drive.find(0x2400, 1).raw == 0xa520 && rig.drive.find(0x2400, 7).raw == 6);
    CHECK(rig.drive.find(0x2400, 2).raw == 1 && rig.drive.find(0x2400, 3).raw == 2 &&
          rig.drive.find(0x2400, 4).raw == 3); // Origin and limits kept.
    CHECK(rig.drive.downloads == 2); // Polarity, then function; nothing else changed.
}
void consoleInputSnapshotRestoresOneReviewedFieldAtATime() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
    unsigned sent = rig.wire.sentCount;
    fixture.command("@546 io di 3 2");
    fixture.drain();
    fixture.record(546, "\"ok\":false");
    fixture.command("@547 io snapshot");
    fixture.drain();
    fixture.record(547, "\"input_snapshot\":true");
    fixture.command("@548 io di 3 5");
    fixture.drain();
    fixture.record(548, "\"ok\":false");
    CHECK(rig.wire.sentCount == sent && !rig.settings.retained());

    fixture.command("@549 io di 3 2");
    fixture.drain();
    fixture.terminal(549, "\"outcome\":\"SETTINGS_READBACK_MATCHED\"");
    CHECK(rig.drive.downloads == 1 && rig.drive.find(0x2400, 5).raw == 2);
    CHECK(unsigned(rig.settings.inputSnapshot().confirmed.functions[3]) == 2);
    CHECK(rig.settings.finishBinding(rig.now) && fixture.app.select(rig.current));
    fixture.command("@550 release 1");
    fixture.drain();
    fixture.record(550, "\"ok\":true");
    rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);

    sent = rig.wire.sentCount;
    fixture.command("@551 io polarity 3 1");
    fixture.drain();
    fixture.record(551, "\"ok\":false");
    fixture.command("@552 io snapshot");
    fixture.drain();
    fixture.record(552, "\"ok\":false");
    CHECK(rig.wire.sentCount == sent && !rig.settings.retained());
    fixture.command("@553 io restore");
    fixture.drain();
    fixture.terminal(553, "\"outcome\":\"SETTINGS_READBACK_MATCHED\"");
    CHECK(rig.drive.downloads == 2 && rig.drive.find(0x2400, 5).raw == 0);
    CHECK(rig.drive.find(0x2400, 1).raw == 0xa500);
    for (uint8_t input = 0; input < 3; ++input)
        CHECK(rig.drive.find(0x2400, uint8_t(2 + input)).raw == unsigned(input) + 1);
    CHECK(rig.settings.finishBinding(rig.now) && fixture.app.select(rig.current));
    fixture.command("@554 release 2");
    fixture.drain();
    fixture.record(554, "\"ok\":true");
    rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
    sent = rig.wire.sentCount;
    fixture.command("@555 io restore");
    fixture.drain();
    fixture.record(555, "\"input_snapshot_restored\":true");
    CHECK(rig.wire.sentCount == sent && !rig.settings.retained());
}

void consoleInputSettingsRefuseRestorationAfterUnknownEffect() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::IO_INPUT_CONFIGURATION);
    fixture.command("@556 io snapshot");
    fixture.drain();
    fixture.record(556, "\"input_snapshot\":true");
    rig.drive.lostIndex = 0x2400;
    rig.drive.lostSubindex = 5;
    rig.drive.lostDownload = true;
    fixture.command("@557 io di 3 2");
    fixture.drain();
    fixture.terminal(557, "\"uncertain\":true");
    CHECK(rig.settings.inputSnapshot().uncertain && rig.drive.downloads == 1);
    fixture.command("@558 release 1");
    fixture.drain();
    fixture.record(558, "\"ok\":true");
    const unsigned sent = rig.wire.sentCount;
    fixture.command("@559 io restore");
    fixture.drain();
    fixture.record(559, "\"ok\":false");
    CHECK(rig.wire.sentCount == sent && rig.drive.downloads == 1);
}

void consoleCancelledSettingsRetainTheirNativeReasonWithoutTraffic() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::SOFT_LIMITS);
    const unsigned sent = rig.wire.sentCount;
    fixture.command("@521 driver limits 1");
    CHECK(rig.settings.retained() && rig.settings.active());
    fixture.command("@522 cancel 1"); // Withdraw before the next owner service can send it.
    fixture.drain();
    fixture.record(521, "\"result\":\"accepted\",\"operation_id\":1");
    fixture.record(522, "\"ok\":true");
    fixture.terminal(521, "\"outcome\":\"SETTINGS_FAILED\"");
    CHECK(rig.settings.context().outcome == M::ReadOutcome::CANCELLED);
    CHECK(rig.settings.context().outcome != M::ReadOutcome::SERVICE_TIMEOUT);
    CHECK(!rig.settings.context().uncertain && !rig.settings.context().effectsPossible);
    CHECK(rig.wire.sentCount == sent && rig.drive.downloads == 0);
    char nativeOutcome[48], statusDetail[48];
    std::snprintf(nativeOutcome, sizeof nativeOutcome, "\"native_outcome_code\":%u",
                  unsigned(rig.settings.context().outcome));
    std::snprintf(statusDetail, sizeof statusDetail, "\"status_detail\":%ld",
                  static_cast<long>(rig.settings.context().status.detail));
    fixture.terminal(521, nativeOutcome);
    fixture.terminal(521, statusDetail);
    CHECK(rig.settings.release()); // Lookup must use its frozen record after native storage is freed.
    fixture.command("@523 result 1");
    fixture.drain();
    fixture.record(523, "\"command_id\":521,\"operation_id\":1");
    fixture.record(523, nativeOutcome);
    fixture.record(523, statusDetail);
    fixture.record(523, "\"uncertain\":false");
    CHECK(rig.wire.sentCount == sent && rig.drive.downloads == 0);
}
void consoleDriverCandidateUsesTypedUnitsAndReadback() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    const C::SdoCompletion control = rig.acknowledgeControl();
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::MOTION_PARAMETERS, &control);
    const unsigned sent = rig.wire.sentCount;
    const unsigned downloads = rig.drive.downloads;
    const uint32_t operation = rig.session.nextOperation();
    const char* invalid[] = {"@601 driver set 3001 200 300",
                             "@601 driver set 120 2001 300",
                             "@601 driver set 120 200 2001",
                             "@601 driver set 120 200",
                             "@601 driver set 120 200 300 extra",
                             "@601 driver set 120 1.5 300"};
    for (const char* command : invalid) {
        const uint32_t rejected = fixture.console.stats().invalid;
        fixture.command(command);
        fixture.drain();
        CHECK(fixture.console.stats().invalid == rejected + 1);
        CHECK(!rig.settings.retained() && rig.session.nextOperation() == operation);
        CHECK(rig.wire.sentCount == sent && rig.drive.downloads == downloads);
    }
    fixture.record(601, "\"ok\":false");
    fixture.command("@602 driver set 120 200 300");
    fixture.drain();
    fixture.record(602, "\"result\":\"accepted\",\"operation_id\":1");
    fixture.terminal(602, "\"outcome\":\"SETTINGS_READBACK_MATCHED\"");
    CHECK(rig.settings.context().state == L::SettingsState::SUCCEEDED);
    CHECK(rig.drive.downloads == downloads + 3);
    CHECK(rig.drive.find(0x6081).raw == 120 && rig.drive.find(0x6083).raw == 200 &&
          rig.drive.find(0x6084).raw == 300);
    L::DriverObservation observed;
    CHECK(L::getDriver(rig.settings.context(), rig.settings.context().reservation, rig.current,
                       rig.now, AGE, observed));
    CHECK(observed.positionSpeedRpm == 120 && observed.rampUpTimeMs == 200 &&
          observed.rampDownTimeMs == 300);
    const unsigned completedSent = rig.wire.sentCount;
    fixture.command("@603 result 1");
    fixture.drain();
    fixture.record(603, "\"command_id\":602,\"operation_id\":1");
    CHECK(rig.wire.sentCount == completedSent);
}
void consoleControlCandidatePreservesEncoderAndRejectsInvalidInput() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    L::DriverContext prior;
    L::ReadContext state;
    rig.prerequisites(prior, state, L::DriverGroup::CONTROL);
    const unsigned sent = rig.wire.sentCount;
    const uint32_t operation = rig.session.nextOperation();
    const char* invalid[] = {"@611 control set 3", "@611 control set -1",
                             "@611 control set 1.5", "@611 control set",
                             "@611 control set 1 extra"};
    for (const char* command : invalid) {
        const uint32_t rejected = fixture.console.stats().invalid;
        fixture.command(command);
        fixture.drain();
        CHECK(fixture.console.stats().invalid == rejected + 1);
        CHECK(!rig.settings.retained() && rig.session.nextOperation() == operation);
        CHECK(rig.wire.sentCount == sent && rig.drive.downloads == 0);
    }
    fixture.record(611, "\"ok\":false");
    fixture.command("@612 control set 1");
    fixture.drain();
    fixture.record(612, "\"result\":\"accepted\",\"operation_id\":1");
    fixture.terminal(612, "\"outcome\":\"SETTINGS_READBACK_MATCHED\"");
    CHECK(rig.settings.context().state == L::SettingsState::SUCCEEDED);
    CHECK(rig.drive.downloads == 1 && rig.drive.find(0x2500).raw == 1);
    CHECK(rig.drive.find(0x2501).raw == 4000);
    L::ControlObservation observed;
    CHECK(L::getControl(rig.settings.context(), rig.settings.context().reservation, rig.current,
                        rig.now, AGE, observed));
    CHECK(observed.loopMode == L::LoopMode::OPEN_LOOP && observed.encoderResolutionRaw == 4000);
    const unsigned completedSent = rig.wire.sentCount;
    fixture.command("@613 result 1");
    fixture.drain();
    fixture.record(613, "\"command_id\":612,\"operation_id\":1");
    CHECK(rig.wire.sentCount == completedSent);
}
void sampledAssignmentsUseTheSelectedFirmwareAxis() {
    const unsigned functions[] = {1, 2, 3, 5, 6};
    for (unsigned function : functions) {
        ConsoleFixture fixture(true);
        Rig& rig = fixture.rig;
        E::SelectedAxis axis(fixture.app, rig.owner, rig.services, fixture.console, L::SettingsModel::CL86_C);
        CHECK(axis.follow(rig.now));
        rig.wire.selected = &axis;
        const unsigned beforeRefusals = rig.wire.sentCount;
        fixture.command("@1 io do 1 1");
        fixture.drain();
        CHECK(rig.wire.sentCount == beforeRefusals);
        fixture.command("@2 io 60fe 65536 65536");
        fixture.drain();
        CHECK(rig.wire.sentCount == beforeRefusals);
        fixture.command("@3 io assign 3 14 0");
        fixture.drain();
        fixture.record(1, "DO_write_gated_terminal_check_function_addresses_and_codes");
        fixture.record(2, "60FE_write_gated_terminal_check_function_addresses_value_and_mask");
        fixture.record(3, "\"ok\":false");
        fixture.command("@30 io filters set 2");
        fixture.drain();
        fixture.record(30, "invalid_complete_settings_candidate");
        fixture.command("@31 tuning set 8400");
        fixture.drain();
        fixture.record(31, "invalid_complete_settings_candidate");
        CHECK(rig.wire.sentCount == beforeRefusals);
        CHECK(!rig.drive.downloads && !rig.drive.uploads);

        fixture.command("@4 io sample configuration");
        fixture.drain(350); // Nine separate value records precede the terminal over the bounded UART.
        fixture.terminal(4, "\"outcome\":\"SUCCESS\"");
        CHECK(rig.drive.uploads == 9);
        fixture.command("@5 release 1");
        fixture.drain();
        fixture.bytes.used = 0;
        fixture.command("@6 io sample state");
        fixture.drain();
        fixture.terminal(6, "\"outcome\":\"SUCCESS\"");
        CHECK(std::strstr(fixture.bytes.output, "\"signal\":\"logical_inputs\"") &&
              std::strstr(fixture.bytes.output, "\"signal\":\"logical_outputs\""));
        fixture.command("@7 release 2");
        fixture.drain();
        fixture.command("@8 io assign 0 5 1"); // Do not repurpose the existing origin input.
        fixture.drain();
        fixture.record(8, "existing motion input");
        CHECK(!rig.drive.downloads);

        if (function == 1) {
            const unsigned sent = rig.wire.sentCount;
            fixture.command("@84 io assign 0 1 1"); // Same function, opposite polarity.
            fixture.drain();
            fixture.record(84, "existing motion input");
            fixture.command("@85 io wiring 0 unconnected");
            fixture.drain();
            fixture.record(85, "\"wiring\":\"unconnected\"");
            fixture.command("@86 io assign 0 1 1");
            fixture.drain();
            fixture.record(86, "existing motion input");
            CHECK(rig.wire.sentCount == sent && rig.drive.find(0x2400, 2).raw == 1);
        }
        if (function == 6) {
            rig.now += 1000001; // The configuration remains fresh but the state no longer qualifies.
            fixture.command("@81 io assign 3 6 1");
            fixture.drain();
            fixture.record(81, "stationary state first");
            CHECK(!rig.drive.downloads);
            fixture.bytes.used = 0;
            fixture.command("@82 io sample state");
            fixture.drain();
            fixture.terminal(82, "\"outcome\":\"SUCCESS\"");
            fixture.command("@83 release 3");
            fixture.drain();
        }

        const unsigned uploadsBefore = rig.drive.uploads;
        char command[40];
        std::snprintf(command, sizeof command, "@9 io assign 3 %u 1", function);
        fixture.command(command);
        fixture.drain();
        fixture.terminal(9, "SETTINGS_READBACK_MATCHED");
        CHECK(rig.drive.downloads == 2 && rig.drive.uploads == uploadsBefore + 9);
        CHECK(rig.drive.find(0x2400, 5).raw == function && rig.drive.find(0x2400, 1).raw == 0xa508);
        CHECK(rig.drive.find(0x2400, 2).raw == 1 && rig.drive.find(0x2400, 3).raw == 2 &&
              rig.drive.find(0x2400, 4).raw == 3 && rig.drive.find(0x6040).raw == 0);
        CHECK(fixture.app.selected()->channel.binding.configurationGeneration ==
              rig.current.channel.binding.configurationGeneration + 1);
        fixture.command(function == 6 ? "@10 release 4" : "@10 release 3");
        fixture.drain();
        fixture.command("@11 io assign 4 5 1");
        fixture.drain();
        fixture.record(11, "\"ok\":false"); // Both original samples are now from a retired epoch.
        CHECK(rig.drive.downloads == 2);
    }
}
void settingsEpochKeepsFaultEvidence() {
    C::NodeSnapshot node;
    node.route.binding = OwnerRig::route().binding;
    E::SelectedAxisFault fault;
    fault.attach(node.route.binding, &node);
    ++node.route.binding.configurationGeneration;
    CHECK(!E::SelectedAxisFault::sample(&fault, node.route.binding));
    ++node.emcyCount;
    node.emcy.errorCode = 0x1000;
    CHECK(E::SelectedAxisFault::sample(&fault, node.route.binding));
}
} // namespace
int main() {
    invalidWholeCandidatesDoNotStartWork();
    trialAndRestoreOnePolarity();
    refusedPolarityTrials();
    immediateInputTerminalsLeaveNoPendingEdit();
    inputConfirmationRequiresLiveReservation();
    delayedPolarityTrial();
    failedPolarityTrialsStayRetained();
    bootBeforeInputSettlement();
    explicitSelectorRoundTripAndBindingFollow();
    partialAcknowledgementRetainsUnknownEffect();
    acknowledgementDoesNotHideReadbackFailure();
    driverRequiresActualControlAndCompleteCandidate();
    withdrawalBeforeTransmissionChangesNoConfiguration();
    loopSelectorUsesTypedReadbackWithoutEncoderWrite();
    recordedReapplicationRequiresExactHelperPreparation();
    consoleSettingsRejectBeforeAdmissionAndRetainMatchedResult();
    consolePartialWriteKeepsUncertaintyThroughLookupAndRelease();
    consoleStopInputKeepsOtherTerminals();
    consoleInputSnapshotRestoresOneReviewedFieldAtATime();
    consoleInputSettingsRefuseRestorationAfterUnknownEffect();
    consoleCancelledSettingsRetainTheirNativeReasonWithoutTraffic();
    consoleDriverCandidateUsesTypedUnitsAndReadback();
    consoleControlCandidatePreservesEncoderAndRejectsInvalidInput();
    sampledAssignmentsUseTheSelectedFirmwareAxis();
    settingsEpochKeepsFaultEvidence();
    std::printf("probe_settings_app: %u checks passed (HOST_FAKE only)\n", checks);
}
