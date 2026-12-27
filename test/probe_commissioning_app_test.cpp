// SPDX-License-Identifier: MIT
// HOST_FAKE only. Actual typed preparation, owner dispatch and native terminals exercise
// the application bridge; the scalar dictionary supplies synthetic wire traffic only.
#include "ProbeCommissioning.h"
#include "SupervisedTransfer.h"
#include "ProbeConsole.h"
#include "ProbeMotion.h"
#include "RuntimeNodeTable.h"
#include <MotorControlCAN/profiles/lichuan_c/State.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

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
    L::ReadOptions result;
    result.responseTimeoutUs = 100;
    return result;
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
struct Dictionary {
    Entry entries[58] = {
        {0x1000, 0, 4, 0x00040192}, {0x1009, 0, 2, 0x0c},       {0x100a, 0, 2, 0x20},
        {0x1018, 0, 1, 3},          {0x1018, 1, 4, 0x1000},     {0x1018, 2, 4, 1},
        {0x1018, 3, 4, 0},          {0x2000, 0, 2, 0x400},      {0x2001, 0, 2, 0x200},
        {0x2100, 0, 2, 1},          {0x2101, 0, 2, 0},          {0x2102, 0, 2, 0},
        {0x6041, 0, 2, 0x8037},     {0x6061, 0, 1, 1},          {0x6081, 0, 4, 60},
        {0x6083, 0, 4, 100},        {0x6084, 0, 4, 100},        {0x1017, 0, 2, 0},
        {0x2300, 0, 2, 0},          {0x1800, 1, 4, 0x181},      {0x1800, 2, 1, 255},
        {0x1800, 3, 2, 100},        {0x1800, 5, 2, 0},          {0x1a00, 0, 1, 3},
        {0x1a00, 1, 4, 0x60410010}, {0x1a00, 2, 4, 0x60610008}, {0x1a00, 3, 4, 0x60640020},
        {0x1a00, 4, 4, 0},          {0x2203, 0, 2, 0},          {0x1403, 1, 4, 0x80000501u},
        {0x1403, 2, 1, 255},        {0x1403, 5, 2, 1000},       {0x1603, 0, 1, 0},
        {0x1603, 1, 4, 0},
        {0x1401, 2, 1, 255}, {0x1401, 5, 2, 1000}, {0x1601, 0, 1, 0}, {0x1601, 1, 4, 0},
        // RPDO3 for the S25 collision check, disabled with its EDS default identifier as RPDO4 above.
        {0x1402, 1, 4, 0x80000401u}, {0x1402, 2, 1, 255},     {0x1402, 5, 2, 1000},
        {0x1602, 0, 1, 0},           {0x1602, 1, 4, 0},
        // S25: the other live COB-IDs startRpdo reads, at their EDS default identifiers (RPDO1 and TPDO1 enabled).
        {0x1400, 1, 4, 0x201},       {0x1401, 1, 4, 0x80000301u}, {0x1801, 1, 4, 0x80000281u},
        {0x1802, 1, 4, 0x80000381u}, {0x1803, 1, 4, 0x80000481u},
        // ProbeMotion's regular actions: ERRORS and FEEDBACK, CONTROL for a release, the words they write and the
        // targets an enable writes first.
        {0x1001, 0, 1, 0},          {0x603f, 0, 2, 0},          {0x6064, 0, 4, 0},
        {0x606c, 0, 4, 0},          {0x2500, 0, 2, 0},          {0x2501, 0, 2, 0},
        {0x6060, 0, 1, 1},          {0x6040, 0, 2, 0},          {0x607a, 0, 4, 0},
        {0x60ff, 0, 4, 0}};
    enum class Fault { NONE, LOST, ABORT };
    Fault fault = Fault::NONE;
    uint16_t faultIndex = 0;
    uint8_t faultSubindex = 0;
    bool faultDownload = true, wrongReplyRoute = false;
    // Manufactured, as MoveRig's followEnable and followRelease: 6040 words 6, 7 and 15 set the 6041 low bits to
    // 1, 3 and 7, word 6 also reports released (2100 bit 4) and 15 clears it; a 6060 write shows in 6061.
    bool followWords = false;
    unsigned uploads = 0, downloads = 0;
    uint32_t cobWrites[32] = {};
    unsigned cobCount = 0;
    unsigned failCobWrite = 0;
    unsigned node = 1;
    Entry& find(uint16_t index, uint8_t subindex = 0) {
        for (Entry& entry : entries)
            if (entry.index == index && entry.subindex == subindex)
                return entry;
        CHECK(false);
        return entries[0];
    }
    bool answer(const M::Frame& request, M::Frame& reply) {
        if (request.data[0] == 0x80)
            return false;
        if (request.id == 0x80 && !request.dlc) // The fake does not model drive-side SYNC processing.
            return false;
        if (request.id == 0x501 || request.id == 0x301) // An RPDO frame (prompt 61): this fake drive takes it silently.
            return false;
        CHECK(request.id == 0x600 + node && request.payloadLength == 8);
        const uint16_t index = uint16_t(request.data[1] | (uint16_t(request.data[2]) << 8));
        Entry& entry = find(index, request.data[3]);
        CHECK(entry.width == 1 || entry.width == 2 || entry.width == 4);
        const bool download = request.data[0] != 0x40;
        bool invalidChange = false;
        if (download && index >= 0x1400 && index <= 0x1403 && entry.subindex == 1) {
            uint32_t word = 0;
            for (unsigned i = 0; i < 4; ++i)
                word |= uint32_t(request.data[4 + i]) << (8 * i);
            invalidChange = !(entry.raw & 0x80000000u) && ((word ^ entry.raw) & 0x3fffffffu);
            CHECK(cobCount < 32);
            cobWrites[cobCount++] = word;
        }
        const bool selected = fault != Fault::NONE && index == faultIndex &&
                              entry.subindex == faultSubindex && download == faultDownload &&
                              (!failCobWrite || failCobWrite == cobCount);
        reply = OwnerRig::frame(wrongReplyRoute ? 0x582 : 0x580 + node, 8);
        reply.data[1] = request.data[1];
        reply.data[2] = request.data[2];
        reply.data[3] = request.data[3];
        (download ? downloads : uploads)++;
        if (invalidChange || (selected && fault == Fault::ABORT)) {
            reply.data[0] = 0x80;
            const uint32_t abort = 0xf1234567;
            for (unsigned i = 0; i < 4; ++i)
                reply.data[4 + i] = uint8_t(abort >> (8 * i));
            return true;
        }
        if (download) {
            CHECK(request.data[0] == (entry.width == 1 ? 0x2f : entry.width == 2 ? 0x2b : 0x23));
            entry.raw = 0;
            for (unsigned i = 0; i < 4 && i < entry.width; ++i)
                entry.raw |= uint32_t(request.data[4 + i]) << (8 * i);
            if (followWords && index == 0x6060)
                find(0x6061).raw = entry.raw;
            if (followWords && index == 0x6040 && (entry.raw == 6 || entry.raw == 7 || entry.raw == 15)) {
                Entry& status = find(0x6041);
                Entry& monitor = find(0x2100);
                status.raw = (status.raw & ~uint32_t(L::STATUS_LOW_BITS)) |
                             (entry.raw == 6 ? 1u : entry.raw == 7 ? 3u : 7u);
                if (entry.raw == 6)
                    monitor.raw |= L::MONITOR_RELEASED;
                else if (entry.raw == 15)
                    monitor.raw &= ~uint32_t(L::MONITOR_RELEASED);
            }
        }
        if (selected && fault == Fault::LOST)
            return false;
        reply.data[0] = download ? 0x60 : entry.width == 1 ? 0x4f : entry.width == 2 ? 0x4b : 0x43;
        if (!download)
            for (unsigned i = 0; i < 4 && i < entry.width; ++i)
                reply.data[4 + i] = uint8_t(entry.raw >> (8 * i));
        return true;
    }
};
struct Wire : OwnerRig::WireBase {
    E::ProbeCommissioning* commissioning = nullptr;
    E::ProbeMotion* motion = nullptr; // Dispatched first by ownership, as an image's preflight does.
    unsigned guards = 0;
    static bool guard(void* context, O::SequenceId sequence, const C::SdoTransfer& transfer,
                      uint64_t now) {
        Wire& wire = static_cast<Wire&>(*static_cast<OwnerRig::WireBase*>(context));
        ++wire.guards;
        if (wire.motion && wire.motion->ownsDownload(sequence, transfer))
            return wire.motion->preflight(sequence, transfer, now, false);
        return wire.commissioning && wire.commissioning->preflight(sequence, transfer, now);
    }
    O::Transport transport() {
        O::Transport result = plumbing();
        result.beforeTransmit = guard;
        return result;
    }
};
struct Rig {
    enum class Environment { HOST_FAKE };
    const Environment environment = Environment::HOST_FAKE;
    C::SdoClient services;
    Wire wire;
    O::CanBusOwner owner;
    E::AxisSession session;
    L::ReadTarget current;
    E::ProbeCommissioning commissioning;
    Dictionary drive;
    uint64_t now = 10;
    uint32_t authorization = 0, grantOperation = 0, grantStep = 0;
    unsigned served = 0;
    explicit Rig(bool table = false)
        : owner(services, wire.transport(), 151), session(owner),
          commissioning(owner, services, session, current) {
        current.channel = OwnerRig::route();
        if (table) {
            current.channel.binding.logicalAxisId = 1;
            current.channel.binding.endpoint.profile = 1;
            current.channel.binding.bindingGeneration = 1;
            current.channel.binding.configurationGeneration = 1;
        }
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
        wire.push(heartbeat, now); // The actual observation is not older than the reservation.
        CHECK(owner.service(now, OwnerRig::budget()));
        CHECK(services.configurationEligible(0, current.channel.binding, now));
        CHECK(session.open(current, L::SettingsModel::CL86_C, 1, now));
        wire.commissioning = &commissioning;
    }
    L::AxisReservation reservation() {
        const O::SequenceId id = session.sequence();
        const O::Sequence* sequence = owner.sequence(id);
        CHECK(sequence && M::sameBinding(sequence->binding, current.channel.binding));
        L::AxisReservation result;
        result.target = current;
        result.model = L::SettingsModel::CL86_C;
        result.owner = owner.identity();
        result.sequence = uint32_t(id.slot) + 1;
        result.generation = id.generation;
        result.acquiredUs = sequence->acquiredUs;
        return result;
    }
    L::CommunicationNmt nmt() const {
        const C::NodeSnapshot* node = services.node(0);
        CHECK(node && node->nmtTime.present);
        L::CommunicationNmt result;
        result.known = true;
        result.state = node->nmt;
        result.time = node->nmtTime;
        return result;
    }
    void grant(const C::SdoTransfer& transfer) {
        if (transfer.direction == C::SdoDirection::UPLOAD &&
            transfer.readEffect != C::SdoReadEffect::UNQUALIFIED)
            return;
        if (grantOperation == transfer.operation && grantStep == transfer.step)
            return;
        CHECK(environment == Environment::HOST_FAKE);
        CHECK(transfer.direction == C::SdoDirection::UPLOAD
                  ? services.authorizeUploadExperiment(0, transfer, current.nodeGeneration,
                                                       ++authorization, now)
                  : services.authorizeDownloadExperiment(0, transfer, current.nodeGeneration,
                                                         ++authorization, now));
        grantOperation = transfer.operation;
        grantStep = transfer.step;
    }
    void tick() {
        CHECK(owner.service(++now, OwnerRig::budget()));
        answer();
        session.service(now);
    }
    // Replies carry the next turn's time: an owner turn at the current time would see them as future frames.
    void answer() {
        for (; served < wire.sentCount; ++served) {
            M::Frame reply;
            if (drive.answer(wire.sent[served], reply))
                wire.push(reply, now + 1);
        }
    }
    C::SdoCompletion exchange(const C::SdoTransfer& transfer) {
        grant(transfer);
        CHECK(session.admitPrepared(transfer, now) == O::BusAdmission::ACCEPTED);
        C::SdoCompletion result;
        for (unsigned i = 0; i < 200; ++i) {
            tick();
            if (session.settle(result))
                return result;
        }
        CHECK(false);
        return result;
    }
    C::SdoCompletion upload(uint16_t index, uint8_t subindex, uint8_t width, uint32_t operation,
                            uint32_t step) {
        // Exact documented scalar baseline through the public native service boundary;
        // no arbitrary object route is exposed to a console or installed profile.
        C::SdoTransfer transfer;
        transfer.channel = current.channel;
        transfer.operation = transfer.request = operation;
        transfer.step = step;
        transfer.index = index;
        transfer.subindex = subindex;
        transfer.size = width;
        transfer.requirePreOperational = true;
        transfer.requireUploadReview = true;
        transfer.deadlineUs = DEADLINE;
        transfer.responseTimeoutUs = 100;
        return exchange(transfer);
    }
    void acquire(L::ReadContext& read) {
        while (read.state == M::ReadState::ACTIVE) {
            L::PreparedRead next;
            CHECK(L::nextRead(read, now, next) && next.ready);
            const C::SdoCompletion result = exchange(next.transfer);
            CHECK(L::advanceRead(read, result, now));
        }
        CHECK(read.state == M::ReadState::SUCCEEDED);
    }
    void persistencePrerequisites(L::PersistencePrerequisites& result) {
        uint32_t operation = session.beginOperation(DEADLINE, now);
        CHECK(operation &&
              L::prepareIdentity(result.identity, current, operation, now, DEADLINE, options()));
        acquire(result.identity);
        operation = session.beginOperation(DEADLINE, now);
        CHECK(operation &&
              L::prepareState(result.state, current, operation, now, DEADLINE, options(), STATE));
        acquire(result.state);
        operation = session.beginOperation(DEADLINE, now);
        CHECK(operation &&
              L::prepareDriverRead(result.configuration, current, operation, now, DEADLINE,
                                   options(), L::DriverGroup::MOTION_PARAMETERS));
        acquire(result.configuration.read);
    }
    void prepareCommunication(L::CommunicationContext& output, uint32_t timeoutMs = 0) {
        const uint32_t baselineOperation = session.beginOperation(DEADLINE, now);
        CHECK(baselineOperation);
        const C::SdoCompletion baseline = upload(0x1017, 0, 2, baselineOperation, 1);
        CHECK(baseline.outcome == C::SdoOutcome::SUCCESS && baseline.size == 2);
        const L::AxisReservation held = reservation();
        L::CommunicationReview review;
        review.target = current;
        review.scope = L::CommunicationScope::ISOLATED_EXPERIMENT;
        review.fixtureRecord = 11;
        review.firmwareRecord = 22;
        review.procedureRecord = 33;
        review.authorizationRecord = 44;
        L::CommunicationRequest request;
        request.producerTimeRaw = 1000;
        const uint64_t cutoff = timeoutMs ? now + uint64_t(timeoutMs) * 1000 : DEADLINE;
        CHECK(L::prepareCommunication(output, held, review, request, baseline, nmt(),
                                      session.nextOperation(), now, cutoff, options(), AGE));
    }
    void preparePersistence(L::PersistenceContext& output, bool factory = false,
                            uint32_t timeoutMs = 0) {
        L::PersistencePrerequisites prior;
        persistencePrerequisites(prior);
        const L::AxisReservation held = reservation();
        L::PersistenceReview review;
        review.target = current;
        review.kind = factory ? L::PersistenceKind::FACTORY_RESTORE : L::PersistenceKind::SAVE;
        review.fixtureRecord = 11;
        review.firmwareRecord = 22;
        review.procedureRecord = 33;
        review.authorizationRecord = 44;
        review.backupRecord = 55;
        review.routeBackRecord = 66;
        const auto prepare = factory ? L::prepareFactoryRestore : L::prepareSave;
        const uint64_t cutoff = timeoutMs ? now + uint64_t(timeoutMs) * 1000 : DEADLINE;
        CHECK(prepare(output, held, current, review, prior, session.nextOperation(), 1, now, cutoff,
                      options(), AGE));
    }
    void preparePdo(L::Tpdo1ConfigurationContext& output, bool map = false,
                    uint32_t timeoutMs = 0) {
        static const uint16_t indices[9] = {0x1800, 0x1800, 0x1800, 0x1800, 0x1a00,
                                            0x1a00, 0x1a00, 0x1a00, 0x1a00};
        static const uint8_t subindices[9] = {1, 2, 3, 5, 0, 1, 2, 3, 4};
        static const uint8_t widths[9] = {4, 1, 2, 2, 1, 4, 4, 4, 4};
        const uint32_t baselineOperation = session.beginOperation(DEADLINE, now);
        CHECK(baselineOperation);
        C::SdoCompletion baseline[9];
        for (unsigned i = 0; i < 9; ++i) {
            baseline[i] = upload(indices[i], subindices[i], widths[i], baselineOperation, i + 1);
            CHECK(baseline[i].outcome == C::SdoOutcome::SUCCESS);
        }
        const L::AxisReservation held = reservation();
        L::Tpdo1ConfigurationReview review;
        review.target = current;
        review.scope = L::PdoConfigurationScope::ISOLATED_EXPERIMENT;
        review.fixtureRecord = 11;
        review.firmwareRecord = 22;
        review.procedureRecord = 33;
        review.authorizationRecord = 44;
        L::Tpdo1ConfigurationRequest request;
        request.transition =
            map ? L::Tpdo1Transition::MAP3_TO_MAP2 : L::Tpdo1Transition::EVENT_TIMER;
        request.eventTimer = map ? L::Tpdo1EventTimerRaw::RAW_0 : L::Tpdo1EventTimerRaw::RAW_100;
        const L::CommunicationNmt observed = nmt();
        const uint64_t cutoff = timeoutMs ? now + uint64_t(timeoutMs) * 1000 : DEADLINE;
        CHECK(L::prepareTpdo1Configuration(output, held, review, request, baseline, 9,
                                           observed.state, observed.time, session.nextOperation(),
                                           now, cutoff, options(), AGE));
    }
    void grantNext() {
        if (!commissioning.retained())
            return;
        L::PreparedRead next;
        if (const L::CommunicationContext* context = commissioning.communication()) {
            const L::CommunicationNmt observed = nmt();
            CHECK(L::nextCommunication(*context, context->reservation, current.channel.binding,
                                       observed, now, next));
        } else if (const L::PersistenceContext* context = commissioning.persistence()) {
            // A self-prepared save has no context while its reads run, or after it ended unprepared.
            if (context->state != L::PersistenceState::EMPTY)
                CHECK(L::nextPersistence(*context, context->reservation, current.channel.binding, now,
                                         next));
        } else if (const L::Tpdo1ConfigurationContext* context = commissioning.pdo()) {
            const L::CommunicationNmt observed = nmt();
            CHECK(L::nextPdoConfiguration(*context, context->reservation, current.channel.binding,
                                          observed.state, observed.time, now, next));
        }
        if (next.ready && owner.matchesChannel(next.transfer.channel, current.nodeGeneration))
            grant(next.transfer);
    }
    void progress() {
        grantNext();
        tick();
        CHECK(commissioning.service(now));
    }
    void finish() {
        for (unsigned i = 0; i < 1000 && commissioning.active(); ++i)
            progress();
        CHECK(!commissioning.active());
    }
};
struct ConsoleFixture {
    struct Bytes {
        char output[16384] = {}; // Whole fixture output; terminals carry their status messages.
        size_t used = 0;
        static bool write(void* context, uint8_t byte) {
            Bytes& bytes = *static_cast<Bytes*>(context);
            CHECK(bytes.used + 1 < sizeof bytes.output);
            bytes.output[bytes.used++] = static_cast<char>(byte);
            bytes.output[bytes.used] = 0;
            return true;
        }
        E::ProbeCallbacks callbacks() {
            E::ProbeCallbacks result;
            result.context = this;
            result.writeByte = write;
            return result;
        }
    } bytes;
    Rig rig;
    E::ProbePlatform platform;
    E::ProbeApp app;
    E::KeptPdoIdentifiers pdoIdentifiers; // The application's list for this interface (S25).
    E::ProbeConsole console;
    // Set once the session is registered with the application: its reads then share the session's reservation
    // and advance in app.service, which services the owner and the session and which a real image calls before
    // console.service.
    bool serviceApp = false;
    // attached false: what a shipped image's console sees when its helpers could not be placed (the probe
    // firmware's SelectedAxis block or the S2 bench console's commissioning block, fix round c).
    explicit ConsoleFixture(bool attached = true, bool table = false)
        : rig(table), platform(bytes.callbacks()), app(rig.owner, platform), console(app, rig.owner, platform) {
        CHECK(app.select(rig.current));
        CHECK(console.attachPdoIdentifiers(pdoIdentifiers));
        if (attached)
            CHECK(console.attachCommissioning(rig.commissioning));
    }
    void command(const char* text) {
        for (const char* p = text; *p; ++p)
            console.feed(static_cast<uint8_t>(*p), rig.now);
        console.feed('\n', rig.now);
    }
    void turn() {
        rig.grantNext();
        if (serviceApp) {
            CHECK(app.service(++rig.now));
            rig.answer();
        } else {
            rig.tick();
        }
        platform.service();
        console.service(rig.now); // Sole bridge progression in this path.
    }
    void drain(unsigned turns = 400) {
        for (unsigned i = 0; i < turns; ++i)
            turn();
        CHECK(console.drained() && platform.stats().outputUsed == 0);
        CHECK(console.stats().outputDropped == 0);
        for (const char* line = bytes.output; *line;) {
            const char* end = std::strchr(line, '\n');
            CHECK(end && size_t(end - line + 1) < E::ProbeConsole::RECORD_CAPACITY);
            CHECK(*line == '{' && end[-1] == '}');
            line = end + 1;
        }
    }
    void record(uint32_t id, const char* field, bool terminal = false) {
        char identity[40];
        std::snprintf(identity, sizeof identity, "\"id\":%lu,", static_cast<unsigned long>(id));
        for (const char* line = bytes.output; *line;) {
            const char* end = std::strchr(line, '\n');
            CHECK(end);
            const char* request = std::strstr(line, identity);
            const char* type = std::strstr(line, "\"type\":\"terminal\"");
            if (request && request < end && (!terminal || (type && type < end))) {
                const char* found = std::strstr(line, field);
                if (!found || found >= end)
                    std::fprintf(stderr, "Missing [%s] for %s:\n%s", field, identity, bytes.output);
                CHECK(found && found < end);
                return;
            }
            line = end + 1;
        }
        std::fprintf(stderr, "Missing record %s in:\n%s", identity, bytes.output);
        CHECK(false);
    }
    // Release the console result of request id through the operation_id its first such record names; the
    // release line's own id is 9000 + id.
    void release(uint32_t id) {
        char identity[40];
        std::snprintf(identity, sizeof identity, "\"id\":%lu,", static_cast<unsigned long>(id));
        for (const char* line = bytes.output; *line;) {
            const char* end = std::strchr(line, '\n');
            CHECK(end);
            const char* request = std::strstr(line, identity);
            const char* operation = std::strstr(line, "\"operation_id\":");
            if (request && request < end && operation && operation < end) {
                char text[64];
                std::snprintf(text, sizeof text, "@%lu release %lu", static_cast<unsigned long>(9000 + id),
                              std::strtoul(operation + 15, nullptr, 10));
                command(text);
                drain();
                record(9000 + id, "\"ok\":true");
                return;
            }
            line = end + 1;
        }
        std::fprintf(stderr, "No operation for %s in:\n%s", identity, bytes.output);
        CHECK(false);
    }
};
void invalidPreparedKindAndIdentityDoNotAdmitWork() {
    Rig rig;
    L::CommunicationContext prepared;
    rig.prepareCommunication(prepared);
    const uint32_t operation = rig.session.nextOperation();
    const unsigned sent = rig.wire.sentCount;
    CHECK(rig.commissioning.armCommunication(prepared));
    const Saved<L::CommunicationContext> armed(*rig.commissioning.communication());
    CHECK(!rig.commissioning.requestPersistence(rig.now, DEADLINE));
    CHECK(!rig.commissioning.requestPdo(rig.now, DEADLINE));
    CHECK(!rig.commissioning.requestCommunication(rig.now + 1, DEADLINE));
    CHECK(!rig.commissioning.requestCommunication(rig.now, DEADLINE - 1));
    // An armed helper never takes a kept node baseline (BenchConsole::keptBaseline), even one read on its node.
    L::NodeSettingBaseline baseline;
    baseline.known = true;
    baseline.target = rig.current;
    baseline.requestedNode = 5;
    CHECK(!rig.commissioning.adoptNodeBaseline(baseline) && !rig.commissioning.recordedNodeBaseline().known);
    armed.unchanged(*rig.commissioning.communication());
    CHECK(rig.commissioning.armed() && !rig.commissioning.retained());
    CHECK(rig.session.nextOperation() == operation && rig.wire.sentCount == sent);
    CHECK(rig.commissioning.release());
    L::CommunicationContext invalid = prepared;
    invalid.reservation.model = L::SettingsModel::OL86_C;
    CHECK(rig.commissioning.armCommunication(invalid));
    CHECK(!rig.commissioning.requestCommunication(rig.now, DEADLINE));
    CHECK(rig.session.nextOperation() == operation && rig.wire.sentCount == sent);
    CHECK(rig.commissioning.release());
    invalid = prepared;
    ++invalid.operation;
    CHECK(rig.commissioning.armCommunication(invalid));
    CHECK(!rig.commissioning.requestCommunication(rig.now, DEADLINE));
    CHECK(rig.session.nextOperation() == operation && rig.wire.sentCount == sent);
    CHECK(rig.commissioning.release());
    invalid = prepared;
    invalid.transmissionNoted = true;
    CHECK(!rig.commissioning.armCommunication(invalid));
    CHECK(rig.wire.guards == 0 && rig.drive.downloads == 0);
}
void heartbeatActualHandoffConfirmationAndFollow() {
    Rig rig;
    L::CommunicationContext prepared;
    rig.prepareCommunication(prepared);
    const Saved<L::CommunicationContext> original(prepared);
    const M::Binding before = rig.current.channel.binding;
    const unsigned uploads = rig.drive.uploads;
    CHECK(rig.commissioning.armCommunication(prepared));
    CHECK(rig.commissioning.requestCommunication(rig.now, DEADLINE));
    rig.grantNext();
    CHECK(rig.commissioning.service(rig.now)); // Queue only, without possible-TX notice.
    CHECK(M::sameBinding(before, rig.current.channel.binding));
    L::PreparedRead next;
    CHECK(L::nextCommunication(*rig.commissioning.communication(), prepared.reservation,
                               rig.current.channel.binding, rig.nmt(), rig.now, next) &&
          next.ready);
    C::SdoTransfer wrong = next.transfer;
    wrong.data[0] ^= 1;
    CHECK(!rig.commissioning.preflight(rig.session.sequence(), wrong, rig.now));
    CHECK(!rig.commissioning.communication()->transmissionNoted);
    rig.finish();
    const L::CommunicationContext& result = *rig.commissioning.communication();
    CHECK(result.state == L::CommunicationState::SUCCEEDED && result.writeAcknowledged);
    CHECK(result.readbackMatched && result.readbackRaw == 1000);
    CHECK(result.writeOutcome == M::ReadOutcome::SUCCESS && result.confirmationPresent);
    CHECK(result.restart == L::CommunicationRequirement::UNKNOWN &&
          result.persistence == L::CommunicationRequirement::UNKNOWN);
    CHECK(rig.drive.downloads == 1 && rig.drive.uploads == uploads + 1 && rig.wire.guards == 1);
    CHECK(rig.current.channel.binding.configurationGeneration ==
          before.configurationGeneration + 1);
    CHECK(rig.owner.matchesChannel(rig.current.channel, rig.current.nodeGeneration));
    // The idle session followed in place on the same reservation (2026-12-10): reads on the new epoch share it.
    CHECK(M::sameBinding(rig.session.binding(), rig.current.channel.binding));
    L::CommunicationResult observation;
    CHECK(L::getCommunication(result, result.reservation, rig.current, rig.now, observation));
    CHECK(observation.producerTimeRaw == 1000);
    const unsigned sent = rig.wire.sentCount;
    CHECK(rig.commissioning.finishBinding(rig.now) && rig.commissioning.release());
    CHECK(M::sameBinding(rig.session.binding(), rig.current.channel.binding));
    CHECK(!rig.commissioning.communication() && rig.wire.sentCount == sent);
    original.unchanged(prepared);
}
void supervisedHeartbeatRepeatsOnlyUnsentOriginal(bool occupiedAfterRequest) {
    Rig rig;
    E::NodeSupervisorSlot row;
    E::NodeSupervisor supervisor(rig.owner,rig.services,&row,1,nullptr,0);
    E::CanRuntimeStatus state;
    state.controllerReady = true;
    supervisor.service(state,E::CanRuntimeStats(),rig.now);
    auto policy = *supervisor.policy(0);
    policy.writeRetries = 1;
    policy.retryBackoffUs = 10;
    CHECK(supervisor.stage(0,policy) && supervisor.apply(0,rig.now,true));
    E::SupervisedTransfer transfer;
    rig.commissioning.attachTransferSupervisor(supervisor,&transfer,1);
    L::CommunicationContext prepared;
    rig.prepareCommunication(prepared);
    CHECK(rig.commissioning.armCommunication(prepared));
    CHECK(transfer.begin(supervisor,0,M::RetryClass::REPEATABLE_READ,DEADLINE,rig.now));
    const M::Status refused = rig.commissioning.requestCommunication(rig.now,DEADLINE);
    CHECK(!refused && std::strcmp(refused.msg,"supervised transfer is busy") == 0);
    CHECK(!rig.commissioning.retained() && !rig.session.pendingRequest().owner);
    transfer.finish(M::Ok(),rig.now,true);
    CHECK(rig.commissioning.requestCommunication(rig.now,DEADLINE));
    if (occupiedAfterRequest) {
        CHECK(transfer.begin(supervisor,0,M::RetryClass::REPEATABLE_READ,DEADLINE,rig.now));
        rig.grantNext();
        const unsigned sent = rig.wire.sentCount;
        const M::Status collision = rig.commissioning.service(rig.now);
        CHECK(!collision && std::strcmp(collision.msg,"supervised transfer is busy") == 0);
        CHECK(!rig.session.pendingRequest().owner && rig.wire.sentCount == sent);
        transfer.finish(M::Ok(),rig.now,true);
        return;
    }
    rig.grantNext();
    CHECK(rig.commissioning.service(rig.now));
    const unsigned sent = rig.wire.sentCount;
    rig.now += 101;
    CHECK(rig.owner.service(rig.now,OwnerRig::budget(8,0,8,0)));
    CHECK(rig.commissioning.service(rig.now) && transfer.busy() && rig.wire.sentCount == sent);
    rig.finish();
    const auto& report = transfer.report();
    CHECK(rig.commissioning.communication()->state == L::CommunicationState::SUCCEEDED);
    CHECK(report.count == 2 && !report.attempts[0].possible && !report.attempts[0].uncertain);
    CHECK(report.attempts[1].repeatOf.generation == report.attempts[0].id.generation);
    CHECK(report.readbackKnown && report.readbackMatched && report.readbackRaw == 1000 && !transfer.busy());
}
void lostHeartbeatReplyRetainsOneAttempt() {
    Rig rig;
    L::CommunicationContext prepared;
    rig.prepareCommunication(prepared);
    rig.drive.fault = Dictionary::Fault::LOST;
    rig.drive.faultIndex = 0x1017;
    CHECK(rig.commissioning.armCommunication(prepared));
    CHECK(rig.commissioning.requestCommunication(rig.now, DEADLINE));
    rig.finish();
    const L::CommunicationContext& result = *rig.commissioning.communication();
    CHECK(result.state == L::CommunicationState::FAILED && result.uncertain &&
          result.effectsPossible);
    CHECK(result.writeOutcome == M::ReadOutcome::SERVICE_TIMEOUT && !result.confirmationPresent);
    CHECK(result.writeEvidence.transmissionPossible && !result.writeAcknowledged);
    CHECK(rig.drive.find(0x1017).raw == 1000 && rig.drive.downloads == 1);
    const Saved<L::CommunicationContext> retained(result);
    const unsigned sent = rig.wire.sentCount;
    for (unsigned i = 0; i < 5; ++i)
        CHECK(rig.commissioning.service(rig.now));
    retained.unchanged(*rig.commissioning.communication());
    CHECK(rig.wire.sentCount == sent);
    CHECK(!rig.commissioning.requestCommunication(rig.now, DEADLINE));
    CHECK(!rig.commissioning.finishBinding(rig.now));
    CHECK(rig.commissioning.release());
    CHECK(!rig.owner.matchesChannel(rig.current.channel, rig.current.nodeGeneration));
}
void saveAndFactoryKeepDistinctLiteralAndKnowledge() {
    for (unsigned factory = 0; factory < 2; ++factory) {
        Rig rig;
        if (factory) {
            // Fix round f2 (F-H1): an armed restore prepared on the power-up report (2100=0001, not released) is
            // refused before any write; prepared again on a released report it is requested.
            L::PersistenceContext held;
            rig.preparePersistence(held, true);
            CHECK(rig.commissioning.armPersistence(held));
            const unsigned before = rig.wire.sentCount;
            const M::Status refusedRestore = rig.commissioning.requestPersistence(rig.now, DEADLINE);
            CHECK(!refusedRestore && refusedRestore.detail == int32_t(M::ReadError::STATE) &&
                  std::strcmp(refusedRestore.msg, "factory restore refused unless 2100 reports released") == 0);
            CHECK(rig.drive.downloads == 0 && rig.wire.sentCount == before && rig.commissioning.release());
            rig.drive.find(0x2100).raw = 0x0011; // Released.
        }
        L::PersistenceContext prepared;
        rig.preparePersistence(prepared, factory != 0);
        const Saved<L::PersistenceContext> original(prepared);
        CHECK(rig.commissioning.armPersistence(prepared));
        CHECK(rig.commissioning.requestPersistence(rig.now, DEADLINE));
        const M::Generation generation = rig.current.channel.binding.configurationGeneration;
        rig.finish();
        const L::PersistenceContext& result = *rig.commissioning.persistence();
        CHECK(result.state == L::PersistenceState::ACKNOWLEDGED && result.attempts == 1);
        CHECK(result.execution == M::ActionExecution::ACKNOWLEDGED && result.writeEvidencePresent);
        CHECK(result.kind ==
              (factory ? L::PersistenceKind::FACTORY_RESTORE : L::PersistenceKind::SAVE));
        CHECK(rig.drive.find(0x2300).raw == (factory ? 1u : 2u) && rig.drive.downloads == 1);
        CHECK(!result.verificationKnown && result.survivedRestart == 0);
        CHECK(result.restart == L::PersistenceRequirement::UNKNOWN &&
              result.completeSavedSet == L::PersistenceRequirement::UNKNOWN);
        CHECK(rig.current.channel.binding.configurationGeneration == generation + 1);
        const unsigned sent = rig.wire.sentCount;
        CHECK(rig.commissioning.service(rig.now) && rig.commissioning.finishBinding(rig.now));
        CHECK(rig.commissioning.release() && rig.wire.sentCount == sent);
        original.unchanged(prepared);
    }
}
void pdoTimerRoundTripKeepsSampleQualificationSeparate() {
    Rig rig;
    L::Tpdo1ConfigurationContext prepared;
    rig.preparePdo(prepared);
    const unsigned uploads = rig.drive.uploads;
    const M::Generation generation = rig.current.channel.binding.configurationGeneration;
    CHECK(rig.commissioning.armPdo(prepared));
    CHECK(rig.commissioning.requestPdo(rig.now, DEADLINE));
    rig.finish();
    const L::Tpdo1ConfigurationContext& result = *rig.commissioning.pdo();
    CHECK(result.state == L::PdoConfigurationState::SUCCEEDED && result.mapConfirmed);
    CHECK(result.acknowledgedMask == 1 && result.readbackCount == 9 && !result.uncertain);
    CHECK(rig.drive.downloads == 1 && rig.drive.uploads == uploads + 9);
    CHECK(rig.drive.find(0x1800, 5).raw == 100 && rig.drive.find(0x1a00).raw == 3);
    CHECK(rig.current.channel.binding.configurationGeneration == generation + 1);
    C::PdoMapEvidence contents;
    L::Tpdo1EventTimerRaw timer;
    CHECK(L::getTpdo1Configuration(result, result.reservation, rig.current.channel.binding, rig.now,
                                   2, 700, contents, timer));
    CHECK(timer == L::Tpdo1EventTimerRaw::RAW_100);
    CHECK(!rig.services.pdo(0)); // The bridge never installs a map or qualifies samples.
    CHECK(rig.commissioning.finishBinding(rig.now) && rig.commissioning.release());
}
void missingConfirmationPermissionLeavesNoOrphan() {
    Rig rig;
    L::CommunicationContext prepared;
    rig.prepareCommunication(prepared);
    CHECK(rig.commissioning.armCommunication(prepared));
    CHECK(rig.commissioning.requestCommunication(rig.now, DEADLINE));
    for (unsigned i = 0;
         i < 20 && rig.commissioning.communication()->state != L::CommunicationState::READING_BACK;
         ++i)
        rig.progress();
    CHECK(rig.commissioning.communication()->state == L::CommunicationState::READING_BACK);
    CHECK(rig.commissioning.communication()->writeAcknowledged && !rig.session.busy());
    // This exact Q20 confirmation requires its own grant. Deliberately omit it.
    CHECK(!rig.commissioning.service(rig.now));
    const L::CommunicationContext& result = *rig.commissioning.communication();
    CHECK(!rig.commissioning.active() && !rig.session.busy());
    CHECK(result.state == L::CommunicationState::FAILED && result.writeAcknowledged);
    CHECK(result.writeOutcome == M::ReadOutcome::SUCCESS && result.uncertain);
    CHECK(!result.confirmationPresent && rig.drive.downloads == 1 && rig.drive.uploads == 1);
    const O::OwnerResources resources = rig.owner.resources();
    CHECK(resources.queued == 0 && resources.active == 0 && resources.retained == 0);
    CHECK(rig.commissioning.release());
}
void controllerRetirementPrecedesConfirmation() {
    Rig rig;
    L::CommunicationContext prepared;
    rig.prepareCommunication(prepared);
    const unsigned downloadFrame = rig.wire.sentCount;
    rig.wire.autoReport = false;
    rig.wire.retirement = false;
    CHECK(rig.commissioning.armCommunication(prepared));
    CHECK(rig.commissioning.requestCommunication(rig.now, DEADLINE));
    for (unsigned i = 0; i < 20 && rig.commissioning.communication()->state !=
                                       L::CommunicationState::AWAITING_CONFIRMATION;
         ++i)
        rig.progress();
    CHECK(rig.commissioning.communication()->writeAcknowledged);
    CHECK(!rig.owner.localTxRetired(0));
    CHECK(rig.commissioning.service(rig.now));
    CHECK(rig.commissioning.communication()->state == L::CommunicationState::AWAITING_CONFIRMATION);
    CHECK(!rig.owner.matchesChannel(rig.current.channel, rig.current.nodeGeneration));
    CHECK(rig.drive.uploads == 1 && rig.drive.downloads == 1);
    rig.wire.report(downloadFrame);
    rig.wire.autoReport = true;
    rig.wire.retirement = true;
    rig.finish();
    CHECK(rig.commissioning.communication()->state == L::CommunicationState::SUCCEEDED);
    CHECK(rig.drive.downloads == 1 && rig.drive.uploads == 2);
    CHECK(rig.owner.localTxRetired(0) && !rig.session.busy());
}
void lostSaveReplyCannotBeReplayed() {
    Rig rig;
    L::PersistenceContext prepared;
    rig.preparePersistence(prepared);
    rig.drive.fault = Dictionary::Fault::LOST;
    rig.drive.faultIndex = 0x2300;
    CHECK(rig.commissioning.armPersistence(prepared));
    CHECK(rig.commissioning.requestPersistence(rig.now, DEADLINE));
    rig.finish();
    const L::PersistenceContext& result = *rig.commissioning.persistence();
    CHECK(result.state == L::PersistenceState::FAILED && result.attempts == 1);
    CHECK(result.execution == M::ActionExecution::UNKNOWN && result.uncertain &&
          result.effectsPossible);
    CHECK(result.outcome == M::ReadOutcome::SERVICE_TIMEOUT && result.writeEvidencePresent);
    CHECK(rig.drive.find(0x2300).raw == 2 && rig.drive.downloads == 1);
    const Saved<L::PersistenceContext> retained(result);
    const unsigned sent = rig.wire.sentCount;
    CHECK(rig.commissioning.service(rig.now));
    CHECK(!rig.commissioning.requestPersistence(rig.now, DEADLINE));
    CHECK(!rig.commissioning.finishBinding(rig.now));
    retained.unchanged(*rig.commissioning.persistence());
    CHECK(rig.commissioning.release() && rig.wire.sentCount == sent);
}
void pdoPartialMapAbortKeepsUnsignedNativeEvidence() {
    Rig rig;
    L::Tpdo1ConfigurationContext prepared;
    rig.preparePdo(prepared, true);
    rig.drive.fault = Dictionary::Fault::ABORT;
    rig.drive.faultIndex = 0x1a00;
    rig.drive.faultSubindex = 0;
    const M::Generation generation = rig.current.channel.binding.configurationGeneration;
    CHECK(rig.commissioning.armPdo(prepared));
    CHECK(rig.commissioning.requestPdo(rig.now, DEADLINE));
    rig.finish();
    const L::Tpdo1ConfigurationContext& result = *rig.commissioning.pdo();
    CHECK(result.state == L::PdoConfigurationState::FAILED && result.acknowledgedMask == 1);
    CHECK(result.failedStep == 2 && result.firstEffectStep == 1 && result.uncertain);
    CHECK(result.outcome == M::ReadOutcome::PROTOCOL_REJECTED && !result.mapConfirmed);
    CHECK(result.evidence.abortValid && result.evidence.abortCode == 0xf1234567u);
    CHECK(rig.drive.find(0x1800, 1).raw == 0x80000181u);
    CHECK(rig.drive.find(0x1a00).raw == 3 && rig.drive.downloads == 2);
    CHECK(rig.current.channel.binding.configurationGeneration == generation + 1);
    CHECK(!rig.session.busy() && rig.owner.resources().retained == 0);
    const unsigned sent = rig.wire.sentCount;
    CHECK(rig.commissioning.service(rig.now));
    CHECK(rig.commissioning.release() && rig.wire.sentCount == sent);
}
void bootAfterPossibleSavePreservesNativeFailure() {
    Rig rig;
    L::PersistenceContext prepared;
    rig.preparePersistence(prepared);
    rig.drive.fault = Dictionary::Fault::LOST;
    rig.drive.faultIndex = 0x2300;
    CHECK(rig.commissioning.armPersistence(prepared));
    CHECK(rig.commissioning.requestPersistence(rig.now, DEADLINE));
    rig.progress(); // Queue the exact prepared write.
    rig.progress(); // Actual possible TX, with its reply deliberately missing.
    CHECK(rig.commissioning.active() && rig.drive.downloads == 1);
    CHECK(rig.commissioning.persistence()->effectsPossible);
    M::Frame boot = OwnerRig::frame(0x701, 1);
    rig.wire.push(boot, rig.now + 1);
    rig.tick();
    CHECK(rig.commissioning.service(rig.now));
    const L::PersistenceContext& result = *rig.commissioning.persistence();
    CHECK(result.state == L::PersistenceState::FAILED && !rig.commissioning.active());
    CHECK(result.writeEvidencePresent && result.writeEvidence.outcome == C::SdoOutcome::REBOOT);
    CHECK(result.execution == M::ActionExecution::UNKNOWN && result.uncertain &&
          result.attempts == 1);
    CHECK(result.before.identity.deviceType == 0x00040192 && result.review.fixtureRecord == 11);
    CHECK(rig.commissioning.lastCompletion() &&
          rig.commissioning.lastCompletion()->outcome == C::SdoOutcome::REBOOT);
    CHECK(!rig.commissioning.finishBinding(rig.now));
    CHECK(rig.commissioning.release() && rig.drive.downloads == 1);
}
void consolePreparedFamiliesRetainSuccessAndUncertainty() {
    for (unsigned family = 0; family < 3; ++family)
        for (unsigned lost = 0; lost < 2; ++lost) {
            ConsoleFixture fixture;
            Rig& rig = fixture.rig;
            const char* wrong = nullptr;
            const char* command = nullptr;
            const char* success = nullptr;
            const char* failure = nullptr;
            if (family == 0) {
                L::CommunicationContext prepared;
                rig.prepareCommunication(prepared, 1000);
                CHECK(rig.commissioning.armCommunication(prepared));
                wrong = "@601 persistence save parameters";
                command = "@602 communication heartbeat 1000";
                success = "\"outcome\":\"READBACK_MATCHED\"";
                failure = "\"outcome\":\"COMMUNICATION_FAILED\"";
                rig.drive.faultIndex = 0x1017;
            } else if (family == 1) {
                L::PersistenceContext prepared;
                rig.preparePersistence(prepared, false, 1000);
                CHECK(rig.commissioning.armPersistence(prepared));
                wrong = "@601 persistence restore factory settings";
                command = "@602 persistence save parameters";
                success = "\"outcome\":\"ACKNOWLEDGED\"";
                failure = "\"outcome\":\"PERSISTENCE_FAILED\"";
                rig.drive.faultIndex = 0x2300;
            } else {
                L::Tpdo1ConfigurationContext prepared;
                rig.preparePdo(prepared, false, 1000);
                CHECK(rig.commissioning.armPdo(prepared));
                wrong = "@601 pdo apply timer 0";
                command = "@602 pdo apply timer 100";
                success = "\"outcome\":\"PDO_READBACK_MATCHED\"";
                failure = "\"outcome\":\"PDO_CONFIGURATION_FAILED\"";
                rig.drive.faultIndex = 0x1800;
                rig.drive.faultSubindex = 5;
            }
            if (lost)
                rig.drive.fault = Dictionary::Fault::LOST;
            const uint32_t operation = rig.session.nextOperation();
            const unsigned sent = rig.wire.sentCount;
            fixture.command(wrong);
            CHECK(rig.commissioning.armed() && rig.session.nextOperation() == operation);
            CHECK(rig.wire.sentCount == sent && rig.drive.downloads == 0);
            fixture.command(
                command); // Same externally prepared instant, after the rejected intent.
            fixture.drain();
            fixture.record(601, "\"ok\":false");
            fixture.record(602, "\"result\":\"accepted\",\"operation_id\":1");
            fixture.record(602, lost ? failure : success, true);
            fixture.record(602, lost ? "\"uncertain\":true" : "\"ok\":true", true);
            fixture.record(602, "\"command_id\":602,\"operation_id\":1", true);
            CHECK(rig.drive.downloads == 1 && rig.wire.guards == 1 && rig.commissioning.retained());
            const M::ReadOutcome nativeOutcome =
                family == 0 ? rig.commissioning.communication()->outcome
                : family == 1 ? rig.commissioning.persistence()->outcome
                              : rig.commissioning.pdo()->outcome;
            const M::Status nativeStatus =
                family == 0 ? rig.commissioning.communication()->status
                : family == 1 ? rig.commissioning.persistence()->status
                              : rig.commissioning.pdo()->status;
            CHECK(nativeOutcome == (lost ? M::ReadOutcome::SERVICE_TIMEOUT
                                          : M::ReadOutcome::SUCCESS));
            char outcomeField[48], detailField[48];
            std::snprintf(outcomeField, sizeof outcomeField, "\"native_outcome_code\":%u",
                          unsigned(nativeOutcome));
            std::snprintf(detailField, sizeof detailField, "\"status_detail\":%ld",
                          static_cast<long>(nativeStatus.detail));
            fixture.record(602, outcomeField, true);
            fixture.record(602, detailField, true);
            if (family == 0) {
                fixture.record(
                    602, lost ? "\"write_acknowledged\":false" : "\"write_acknowledged\":true",
                    true);
                fixture.record(
                    602, lost ? "\"readback_matched\":false" : "\"readback_matched\":true", true);
                fixture.record(602, "\"restart\":null,\"persistent\":null", true);
            } else if (family == 1) {
                fixture.record(602, "\"attempts\":1,\"durability_known\":false,\"restart\":null",
                               true);
                CHECK(rig.commissioning.persistence()->attempts == 1);
            } else {
                fixture.record(602, lost ? "\"acknowledged_mask\":0" : "\"acknowledged_mask\":1",
                               true);
                fixture.record(602, lost ? "\"map_confirmed\":false" : "\"map_confirmed\":true",
                               true);
                fixture.record(602, "\"samples_qualified\":false", true);
            }
            const unsigned finalSent = rig.wire.sentCount;
            fixture.command("@603 result 1");
            fixture.drain();
            fixture.record(603, lost ? failure : success);
            fixture.record(603, "\"command_id\":602,\"operation_id\":1");
            fixture.record(603, outcomeField);
            fixture.record(603, detailField);
            CHECK(rig.wire.sentCount == finalSent);
            fixture.command("@604 release 1");
            fixture.drain();
            fixture.record(604, "\"ok\":true");
            CHECK(!rig.commissioning.retained() && rig.wire.sentCount == finalSent);
        }
}
void staleConsoleNodeEpochCannotStartCurrentPreparedWork() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    const M::Generation selectedEpoch = fixture.app.selected()->nodeGeneration;
    M::Frame boot = OwnerRig::frame(0x701, 1);
    rig.wire.push(boot, rig.now + 1);
    rig.tick();
    CHECK(rig.session.close());
    rig.current.nodeGeneration = rig.services.node(0)->route.generation;
    CHECK(rig.current.nodeGeneration != selectedEpoch);

    // Reconcile the real quarantined channel through its explicit accepted drain marker. The
    // binding's default reuse policy (prompt 55, ACCEPTED_RISK_WITH_MARKER) states the sole-client
    // and ordered-server premises as accepted, never established.
    M::Frame preop = OwnerRig::frame(0x701, 1);
    preop.data[0] = 127;
    rig.wire.push(preop, rig.now + 1);
    rig.tick();
    L::ReadContext marker;
    CHECK(L::prepareProbe(marker, rig.current, 1, rig.now, DEADLINE, options()));
    L::PreparedRead work;
    CHECK(L::nextRead(marker, rig.now, work) && work.ready);
    work.transfer.allowSegmentedUpload = false; // The bounded drain marker requires scalar-only.
    O::RequestId id;
    CHECK(rig.owner.admitDrainMarker(work.transfer, rig.now, id) == O::BusAdmission::ACCEPTED);
    for (unsigned i = 0; i < 20 && !rig.owner.result(id); ++i)
        rig.tick();
    CHECK(rig.owner.result(id) && rig.owner.result(id)->service.outcome == C::SdoOutcome::SUCCESS);
    CHECK(rig.owner.release(id) && !rig.services.unresolved(0));
    CHECK(rig.session.open(rig.current, L::SettingsModel::CL86_C, 1, rig.now));
    rig.wire.push(preop, rig.now + 1); // Actual fresh NMT evidence under the new reservation.
    rig.tick();
    L::CommunicationContext prepared;
    rig.prepareCommunication(prepared, 1000);
    CHECK(rig.commissioning.armCommunication(prepared));
    CHECK(fixture.app.selected()->nodeGeneration == selectedEpoch);
    CHECK(M::sameBinding(fixture.app.selected()->channel.binding, rig.current.channel.binding));
    CHECK(rig.owner.matchesChannel(rig.current.channel, rig.current.nodeGeneration));
    const uint32_t operation = rig.session.nextOperation();
    const unsigned sent = rig.wire.sentCount;
    const Saved<L::CommunicationContext> armed(*rig.commissioning.communication());
    fixture.command("@701 communication heartbeat 1000");
    CHECK(rig.commissioning.armed() && !rig.commissioning.retained());
    CHECK(rig.session.nextOperation() == operation && rig.wire.sentCount == sent);
    fixture.drain();
    fixture.record(701, "\"ok\":false");
    armed.unchanged(*rig.commissioning.communication());
    CHECK(rig.drive.downloads == 0 && rig.wire.sentCount == sent);
}
void oldConsoleCancelAndReleaseCannotTouchReplacement() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    L::PersistenceContext original;
    rig.preparePersistence(original, false, 1000);
    CHECK(rig.commissioning.armPersistence(original));
    fixture.command("@801 persistence save parameters");
    CHECK(rig.commissioning.retained());
    const uint32_t oldOperation = rig.commissioning.persistence()->operation;
    rig.finish(); // Settle the actual old helper without giving console.poll a turn.
    CHECK(rig.commissioning.persistence()->state == L::PersistenceState::ACKNOWLEDGED);
    CHECK(rig.commissioning.finishBinding(rig.now) && rig.commissioning.release());

    L::PersistenceContext replacement;
    rig.preparePersistence(replacement);
    CHECK(rig.commissioning.armPersistence(replacement));
    CHECK(rig.commissioning.requestPersistence(rig.now, DEADLINE));
    CHECK(rig.commissioning.persistence()->operation != oldOperation);
    const Saved<L::PersistenceContext> retained(*rig.commissioning.persistence());
    const uint32_t currentOperation = rig.owner.sequence(rig.session.sequence())->operation;
    const unsigned sent = rig.wire.sentCount;
    fixture.command("@802 cancel 1"); // Public direct ingress, deliberately before console.poll.
    retained.unchanged(*rig.commissioning.persistence());
    CHECK(rig.commissioning.active() && rig.wire.sentCount == sent);
    CHECK(rig.owner.sequence(rig.session.sequence())->operation == currentOperation);
    fixture.drain();
    fixture.record(802, "operation_context_replaced");
    fixture.record(801, "\"outcome\":\"INVALIDATED\"", true);
    retained.unchanged(*rig.commissioning.persistence());
    CHECK(rig.commissioning.active() && rig.drive.downloads == 1 && rig.wire.sentCount == sent);

    fixture.command("@803 release 1");
    fixture.drain();
    fixture.record(803, "\"ok\":true");
    retained.unchanged(*rig.commissioning.persistence());
    CHECK(rig.commissioning.retained() && rig.commissioning.active());
    CHECK(rig.owner.resources().queued == 0 && rig.owner.resources().active == 0);
    CHECK(rig.wire.sentCount == sent && rig.drive.downloads == 1);
    CHECK(rig.commissioning.cancel(rig.now) && rig.commissioning.release());
}
} // namespace
unsigned saveFrames(const Rig& rig) {
    unsigned count = 0;
    for (unsigned i = 0; i < rig.wire.sentCount; ++i)
        if (rig.wire.sent[i].data[0] != 0x40 && rig.wire.sent[i].data[0] != 0x80 &&
            rig.wire.sent[i].data[1] == 0x00 && rig.wire.sent[i].data[2] == 0x23)
            ++count;
    return count;
}
// Prompt 57: the console's save prepares its own context, from its own fresh identity, state and motion
// parameter reads, with no external arm and the library's default guards. Nothing else saves: selection,
// a probe and an identity read send no 2300.
void consoleSavePreparesItsOwnContext() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    fixture.command("@700 read identity");
    fixture.command("@701 probe");
    fixture.drain();
    CHECK(rig.drive.downloads == 0 && saveFrames(rig) == 0 && rig.commissioning.kind() == E::CommissioningKind::NONE);
    const unsigned uploads = rig.drive.uploads;
    fixture.console.setPersistenceCap(1);
    fixture.command("@702 persistence save parameters");
    fixture.drain(2000);
    fixture.record(702, "\"result\":\"accepted\"");
    fixture.record(702, "\"outcome\":\"ACKNOWLEDGED\"", true);
    const L::PersistenceContext& c = *rig.commissioning.persistence();
    CHECK(c.state == L::PersistenceState::ACKNOWLEDGED && c.kind == L::PersistenceKind::SAVE && c.attempts == 1);
    CHECK(c.guardsOff == L::PERSISTENCE_GUARDS_REVIEW && !c.review.fixtureRecord && !c.review.authorizationRecord);
    CHECK(c.before.identity.deviceType == 0x00040192 && c.before.configuration.positionSpeedRpm == 60);
    CHECK(rig.drive.uploads - uploads == 9 + 5 + 3); // Identity, STATUS and MONITORS, MOTION_PARAMETERS.
    CHECK(rig.drive.downloads == 1 && saveFrames(rig) == 1 && rig.drive.find(0x2300).raw == 2);
    CHECK(!rig.commissioning.preparing() && rig.commissioning.preparationStatus().isOk());
    CHECK(rig.commissioning.finishBinding(rig.now) && rig.commissioning.release());
    CHECK(fixture.app.select(rig.current));
    fixture.command("@703 persistence save parameters");
    fixture.drain();
    fixture.record(703, "persistence_cap_reached");
    CHECK(fixture.console.persistenceAttempts(1) == 1 && rig.drive.uploads == uploads + 17 && saveFrames(rig) == 1);
    fixture.console.setPersistenceCap(0);
    fixture.command("@704 persistence save parameters");
    fixture.drain(2000);
    fixture.record(704, "ACKNOWLEDGED", true);
    CHECK(fixture.console.persistenceAttempts(1) == 2 && saveFrames(rig) == 2);
}
// A refused or unacknowledged 2300 stays uncertain and is never repeated; a failed prerequisite read ends
// the save before any write.
void consoleSaveFailuresAreNotRepeated() {
    for (unsigned variant = 0; variant < 3; ++variant) {
        ConsoleFixture fixture;
        Rig& rig = fixture.rig;
        rig.drive.fault = variant == 1 ? Dictionary::Fault::LOST : Dictionary::Fault::ABORT;
        rig.drive.faultIndex = variant == 2 ? 0x6083 : 0x2300;
        rig.drive.faultDownload = variant != 2;
        fixture.command("@710 persistence save parameters");
        for (unsigned i = 0; i < 2000; ++i) {
            if (i == 1000)
                rig.now += 150000; // Past the console's 100 ms response budget: the lost reply times out.
            rig.grantNext();
            rig.tick();
            fixture.platform.service();
            fixture.console.service(rig.now);
        }
        fixture.drain(400);
        if (variant == 2) {
            fixture.record(710, "\"outcome\":\"PERSISTENCE_PREPARATION_FAILED\"", true);
            CHECK(rig.drive.downloads == 0 && saveFrames(rig) == 0);
            CHECK(!rig.commissioning.preparationStatus().isOk() && !rig.commissioning.active());
            CHECK(rig.commissioning.persistence()->state == L::PersistenceState::EMPTY);
        } else {
            fixture.record(710, "\"outcome\":\"PERSISTENCE_FAILED\"", true);
            fixture.record(710, "\"uncertain\":true", true);
            const L::PersistenceContext& c = *rig.commissioning.persistence();
            CHECK(c.state == L::PersistenceState::FAILED && c.uncertain && c.attempts == 1 &&
                  c.execution == (variant == 0 ? M::ActionExecution::REJECTED : M::ActionExecution::UNKNOWN));
            CHECK(rig.drive.downloads == 1 && saveFrames(rig) == 1); // One write, no repeat.
        }
        CHECK(rig.commissioning.release());
    }
}
// The restore keeps its backup guard by default: refused before any read or write. Cleared, the restore is
// admitted and names it; with a backup record it is admitted with the guard set.
void restoreBackupGuard() {
    {
        ConsoleFixture fixture;
        Rig& rig = fixture.rig;
        const unsigned node = unsigned(rig.current.channel.binding.endpoint.address);
        fixture.command("@720 persistence restore factory settings");
        fixture.drain();
        fixture.record(720, "\"ok\":false");
        CHECK(rig.drive.uploads == 0 && rig.drive.downloads == 0 && rig.commissioning.kind() == E::CommissioningKind::NONE);
        // Fix round f2 (O-L6): a command refused before any read is not counted against the per-node cap.
        CHECK(fixture.console.persistenceAttempts(node) == 0);
        // Fix round f2 (F-H1): on the power-up report (2100=0001, not released) the restore reads its prerequisites
        // and ends before any write; admitted, it counts.
        fixture.command("@723 persistence restore factory settings without-backup");
        fixture.drain(2000);
        fixture.record(723, "\"outcome\":\"PERSISTENCE_PREPARATION_FAILED\"", true);
        CHECK(rig.drive.downloads == 0 && rig.drive.uploads > 0 && fixture.console.persistenceAttempts(node) == 1);
        CHECK(!rig.commissioning.preparationStatus() &&
              std::strcmp(rig.commissioning.preparationStatus().msg,
                          "factory restore refused unless 2100 reports released") == 0);
        CHECK(rig.commissioning.release());
        rig.drive.find(0x2100).raw = 0x0011; // Released.
        // Prompt 57: without-backup clears the guard explicitly, and the result names it (31: every guard off).
        fixture.command("@721 persistence restore factory settings without-backup");
        fixture.drain(2000);
        fixture.record(721, "\"outcome\":\"ACKNOWLEDGED\"", true);
        fixture.record(721, "\"guards_off\":31", true);
        CHECK(fixture.console.persistenceAttempts(node) == 2);
        CHECK(rig.drive.find(0x2300).raw == 1 && rig.drive.downloads == 1);
        CHECK(rig.commissioning.persistence()->kind == L::PersistenceKind::FACTORY_RESTORE &&
              rig.commissioning.persistence()->guardsOff == L::PERSISTENCE_GUARDS_ALL);
        CHECK(rig.commissioning.finishBinding(rig.now) && rig.commissioning.release());
    }
    {
        ConsoleFixture fixture; // The option belongs to a console-prepared restore, never to an armed one.
        Rig& rig = fixture.rig;
        L::PersistenceContext prepared;
        rig.preparePersistence(prepared, true, 1000);
        CHECK(rig.commissioning.armPersistence(prepared));
        fixture.command("@722 persistence restore factory settings without-backup");
        fixture.drain();
        fixture.record(722, "without_backup_applies_to_a_console_prepared_restore");
        CHECK(rig.drive.downloads == 0 && rig.commissioning.armed());
    }
    for (unsigned variant = 0; variant < 2; ++variant) {
        Rig rig;
        rig.drive.find(0x2100).raw = 0x0011; // Released (fix round f2, F-H1).
        E::PersistencePlan plan;
        plan.review.target = rig.current;
        plan.review.kind = L::PersistenceKind::FACTORY_RESTORE;
        if (variant)
            plan.review.backupRecord = 55;
        else
            plan.review.guards = 0;
        plan.reads = plan.write = options();
        plan.maximumAgeUs = AGE;
        plan.attemptOrdinal = 1;
        CHECK(rig.commissioning.startPersistence(plan, rig.now, DEADLINE));
        CHECK(rig.commissioning.preparing() && rig.commissioning.active() && !rig.commissioning.armed());
        CHECK(rig.commissioning.heldOperation() == rig.session.nextOperation() + 2);
        rig.finish();
        const L::PersistenceContext& c = *rig.commissioning.persistence();
        CHECK(c.state == L::PersistenceState::ACKNOWLEDGED && c.kind == L::PersistenceKind::FACTORY_RESTORE);
        CHECK(c.guardsOff == (variant ? L::PERSISTENCE_GUARDS_REVIEW : L::PERSISTENCE_GUARDS_ALL));
        CHECK(rig.drive.find(0x2300).raw == 1 && rig.drive.downloads == 1);
        CHECK(c.completeSavedSet == L::PersistenceRequirement::UNKNOWN && !c.verificationKnown);
    }
    Rig rig; // The set backup guard without a record refuses before anything is read.
    E::PersistencePlan plan;
    plan.review.target = rig.current;
    plan.review.kind = L::PersistenceKind::FACTORY_RESTORE;
    plan.reads = plan.write = options();
    plan.maximumAgeUs = AGE;
    plan.attemptOrdinal = 1;
    const uint32_t operation = rig.session.nextOperation();
    const M::Status s = rig.commissioning.startPersistence(plan, rig.now, DEADLINE);
    CHECK(!s && s.code == M::Err::UNSUPPORTED && rig.wire.sentCount == 0);
    CHECK(rig.session.nextOperation() == operation && rig.commissioning.kind() == E::CommissioningKind::NONE);
}

// Fix round c, follow-up (c): when a shipped image could not place its helpers, the regular commands and the
// console's own persistence are refused at once with a reason, never admitted, and nothing is transmitted.
// Prompt 61: the console's node setting. A line without every prerequisite is refused before any read; a
// current node or an enabled drive ends at preparation before any TX; then one 2203 download and its readback,
// whose acknowledgement is not activation. confirm before reads one exact slot (answered, then not answered),
// confirm requested is refused without a route switch, and no third slot exists.
void consoleNodeSetting() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    fixture.command("@728 read identity");
    fixture.command("@729 probe");
    fixture.drain();
    const unsigned base = rig.drive.uploads;
    // F-M5: the DIP key carries its record and the attested state, dip=RECORD:STATE with STATE 0..31. A restore
    // with nothing recorded is refused before any read.
    const char* incomplete[] = {"@730 node-setting set 5", "@731 node-setting set 5 released-state dip=0:0 route-back=2",
                                "@732 node-setting set 5 released-state dip=1:0",
                                "@733 node-setting set 5 dip=1:0 route-back=2 released-state",
                                "@734 node-setting set 0 released-state dip=1:0 route-back=2",
                                "@735 node-setting confirm before", "@736 node-setting confirm elsewhere",
                                "@746 node-setting set 5 released-state dip-off=1 route-back=2",
                                "@747 node-setting set 5 released-state dip=1:32 route-back=2",
                                "@748 node-setting set 5 released-state dip=1 route-back=2",
                                "@749 node-setting restore 0 released-state dip=1:0 route-back=2"};
    for (const char* line : incomplete) {
        fixture.command(line);
        fixture.drain();
    }
    const uint32_t refusedIds[] = {730, 731, 732, 733, 734, 735, 736, 746, 747, 748, 749};
    for (uint32_t id : refusedIds)
        fixture.record(id, "\"ok\":false");
    CHECK(rig.drive.uploads == base && rig.drive.downloads == 0 && rig.commissioning.kind() == E::CommissioningKind::NONE);
    // The current node, then an enabled drive (2100 without its released bit): refused at preparation, no TX.
    fixture.command("@737 node-setting set 1 released-state dip=1:0 route-back=2");
    fixture.drain(2000);
    fixture.record(737, "\"outcome\":\"NODE_SETTING_PREPARATION_FAILED\"", true);
    CHECK(rig.drive.downloads == 0 && rig.commissioning.release());
    fixture.command("@738 node-setting set 5 released-state dip=1:0 route-back=2");
    fixture.drain(2000);
    fixture.record(738, "\"outcome\":\"NODE_SETTING_PREPARATION_FAILED\"", true);
    CHECK(rig.drive.downloads == 0 && rig.commissioning.release());
    rig.drive.find(0x2100).raw = 0x0011; // Released.
    const unsigned uploads = rig.drive.uploads;
    fixture.command("@739 node-setting set 5 released-state dip=1:0 route-back=2 30000");
    fixture.drain(2000);
    fixture.record(739, "\"outcome\":\"NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN\"", true);
    // F-M4 and F-M5: the attested DIP state and the 2203 baseline read before the write are reported.
    fixture.record(739, "\"restore\":false,\"dip_state\":0,\"node\":5,\"baseline_raw\":0", true);
    const L::NodeSettingContext& c = *rig.commissioning.nodeSetting();
    CHECK(c.state == L::NodeSettingState::STORED && c.writeAcknowledged && c.readbackRaw == 5 && !c.uncertain);
    CHECK(c.activation == L::CommunicationRequirement::UNKNOWN && c.persistence == L::CommunicationRequirement::UNKNOWN);
    CHECK(c.baseline.known && c.baseline.raw == 0 && c.review.dipState == 0);
    // The state reads, the baseline read and the readback.
    CHECK(rig.drive.downloads == 1 && rig.drive.find(0x2203).raw == 5 && rig.drive.uploads - uploads == 5 + 2);
    // The requested route needs the application's own switched route: refused before TX.
    fixture.command("@740 node-setting confirm requested");
    fixture.drain();
    fixture.record(740, "\"ok\":false");
    CHECK(rig.drive.uploads - uploads == 7 && !c.confirmationsUsed);
    rig.now = c.deadlineUs + 1;
    fixture.command("@741 node-setting confirm before");
    fixture.drain(2000);
    fixture.record(741, "\"outcome\":\"NODE_ANSWERED_ON_BEFORE\"", true);
    fixture.command("@744 release 1"); // Retained results: the read and the probe of the selection.
    fixture.command("@745 release 2");
    fixture.drain();
    rig.drive.fault = decltype(rig.drive.fault)::ABORT;
    rig.drive.faultIndex = 0x2203;
    rig.drive.faultDownload = false; // The confirmation upload.
    fixture.command("@742 node-setting confirm before");
    fixture.drain(2000);
    fixture.record(742, "\"outcome\":\"NODE_NOT_ANSWERED\"", true);
    fixture.command("@743 node-setting confirm before");
    fixture.drain();
    fixture.record(743, "\"ok\":false"); // Two slots at most.
    L::NodeSettingResult result;
    CHECK(L::getNodeSetting(c, result) && result.before == L::NodeSettingAnswer::NOT_ANSWERED &&
          result.requested == L::NodeSettingAnswer::NONE && !result.answeredOnRequested && result.confirmationsUsed == 2);
    CHECK(rig.drive.downloads == 1); // Never a second 2203 write.
    // F-M4: releasing the setting keeps its baseline; only an explicit restore of exactly that value writes it.
    rig.drive.fault = Dictionary::Fault::NONE;
    CHECK(rig.commissioning.finishBinding(rig.now) && rig.commissioning.release());
    const L::NodeSettingBaseline& recorded = rig.commissioning.recordedNodeBaseline();
    CHECK(recorded.known && recorded.raw == 0 && recorded.requestedNode == 5);
    CHECK(!rig.commissioning.nodeBaselineRetired());
    // 2026-12-10: an application keeps the baseline after this helper ends and offers it to the next helper of the
    // drive (BenchConsole::keptBaseline). A helper that recorded its own never takes another.
    const L::NodeSettingBaseline kept = recorded;
    L::NodeSettingBaseline other = kept;
    other.raw = 7;
    CHECK(!rig.commissioning.adoptNodeBaseline(other) && rig.commissioning.recordedNodeBaseline().raw == 0);
    // The application follows the configuration epoch the write advanced to (useaddr on the bench).
    CHECK(fixture.app.select(rig.commissioning.target()));
    fixture.command("@761 node-setting restore 1 released-state dip=1:0 route-back=2 30000");
    fixture.drain(2000);
    fixture.record(761, "\"outcome\":\"NODE_SETTING_PREPARATION_FAILED\"", true);
    CHECK(rig.drive.downloads == 1 && rig.commissioning.release());
    // A restore that never prepared keeps the baseline.
    CHECK(rig.commissioning.recordedNodeBaseline().known && !rig.commissioning.nodeBaselineRetired());
    fixture.command("@763 release 3"); // Retained results: the set and its first confirmation.
    fixture.command("@764 release 4");
    fixture.drain();
    // 2026-12-11: a restore whose write the drive aborts ends FAILED and uncertain; it keeps the baseline, so the
    // same restore can be sent again explicitly.
    rig.drive.fault = Dictionary::Fault::ABORT;
    rig.drive.faultIndex = 0x2203;
    rig.drive.faultDownload = true;
    fixture.command("@765 node-setting restore 0 released-state dip=1:0 route-back=2 30000");
    fixture.drain(2000);
    fixture.record(765, "\"outcome\":\"NODE_SETTING_FAILED\"", true);
    CHECK(rig.drive.downloads == 2 && rig.drive.find(0x2203).raw == 5);
    CHECK(rig.commissioning.nodeSetting()->state == L::NodeSettingState::FAILED &&
          rig.commissioning.nodeSetting()->request.restore && rig.commissioning.nodeSetting()->uncertain);
    rig.drive.fault = Dictionary::Fault::NONE;
    CHECK(rig.commissioning.finishBinding(rig.now) && rig.commissioning.release());
    CHECK(rig.commissioning.recordedNodeBaseline().known && rig.commissioning.recordedNodeBaseline().raw == 0 &&
          !rig.commissioning.nodeBaselineRetired());
    CHECK(fixture.app.select(rig.commissioning.target()));
    fixture.release(761);
    fixture.release(765);
    fixture.command("@762 node-setting restore 0 released-state dip=1:0 route-back=2 30000");
    fixture.drain(2000);
    fixture.record(762, "\"outcome\":\"NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN\"", true);
    fixture.record(762, "\"restore\":true,\"dip_state\":0,\"node\":0,\"baseline_raw\":5", true);
    CHECK(rig.drive.downloads == 3 && rig.drive.find(0x2203).raw == 0);
    // 2026-12-11: the stored restore wrote the baseline back, so releasing it retires the baseline: nothing is left
    // to restore, and an application keeping a copy (BenchConsole::keptBaseline) can tell that from "never
    // recorded". Another restore is refused before any read.
    CHECK(rig.commissioning.release() && !rig.commissioning.recordedNodeBaseline().known &&
          rig.commissioning.nodeBaselineRetired());
    CHECK(fixture.app.select(rig.commissioning.target()));
    fixture.release(762);
    const unsigned beforeRefusal = rig.drive.uploads + rig.drive.downloads;
    fixture.command("@769 node-setting restore 0 released-state dip=1:0 route-back=2 30000");
    fixture.drain();
    fixture.record(769, "\"ok\":false");
    CHECK(rig.drive.uploads + rig.drive.downloads == beforeRefusal && rig.commissioning.kind() == E::CommissioningKind::NONE);
    // A retired helper holds no baseline, so it may take a kept one again, which ends the retirement; that
    // baseline's own stored restore (the S2 case: a new helper adopted it) retires it in turn.
    CHECK(rig.commissioning.adoptNodeBaseline(kept) && rig.commissioning.recordedNodeBaseline().requestedNode == 5 &&
          !rig.commissioning.nodeBaselineRetired());
    fixture.command("@770 node-setting restore 0 released-state dip=1:0 route-back=2 30000");
    fixture.drain(2000);
    fixture.record(770, "\"outcome\":\"NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN\"", true);
    CHECK(rig.drive.downloads == 4 && rig.commissioning.release() && !rig.commissioning.recordedNodeBaseline().known &&
          rig.commissioning.nodeBaselineRetired());
    CHECK(fixture.app.select(rig.commissioning.target()));
    fixture.release(770);
    // A later released set records its own baseline and ends the retirement.
    fixture.command("@771 node-setting set 5 released-state dip=1:0 route-back=2 30000");
    fixture.drain(2000);
    fixture.record(771, "\"outcome\":\"NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN\"", true);
    CHECK(rig.drive.downloads == 5 && rig.drive.find(0x2203).raw == 5);
    CHECK(rig.commissioning.finishBinding(rig.now) && rig.commissioning.release());
    CHECK(rig.commissioning.recordedNodeBaseline().known && rig.commissioning.recordedNodeBaseline().raw == 0 &&
          !rig.commissioning.nodeBaselineRetired());
    const unsigned sent = rig.drive.uploads + rig.drive.downloads;
    std::unique_ptr<E::ProbeCommissioning> next(
        new E::ProbeCommissioning(rig.owner, rig.services, rig.session, rig.current));
    // Refused, unchanged: unknown, another bus, or a drive at neither the node it was read on nor the requested one.
    L::NodeSettingBaseline unknown = kept;
    unknown.known = false;
    L::NodeSettingBaseline bus = kept;
    ++bus.target.channel.binding.endpoint.bus;
    L::NodeSettingBaseline elsewhere = kept;
    elsewhere.target.channel.binding.endpoint.address = uint8_t(rig.current.channel.binding.endpoint.address + 1);
    elsewhere.requestedNode = uint8_t(rig.current.channel.binding.endpoint.address + 2);
    for (const L::NodeSettingBaseline* refused : {&unknown, &bus, &elsewhere})
        CHECK(!next->adoptNodeBaseline(*refused) && !next->recordedNodeBaseline().known);
    // The drive now at the requested node passes the library's restore check, as at preparation.
    L::NodeSettingBaseline moved = kept;
    moved.target.channel.binding.endpoint.address = uint8_t(rig.current.channel.binding.endpoint.address + 1);
    moved.requestedNode = uint8_t(rig.current.channel.binding.endpoint.address);
    CHECK(next->adoptNodeBaseline(moved) && next->recordedNodeBaseline().requestedNode == moved.requestedNode);
    // Taken once: it now holds its own.
    CHECK(!next->adoptNodeBaseline(kept) && next->recordedNodeBaseline().target.channel.binding.endpoint.address ==
                                                moved.target.channel.binding.endpoint.address);
    // A fresh helper on the same node takes it as it was recorded (an armed helper refuses: see
    // invalidPreparedKindAndIdentityDoNotAdmitWork). Adoption sends nothing.
    next.reset(new E::ProbeCommissioning(rig.owner, rig.services, rig.session, rig.current));
    CHECK(next->adoptNodeBaseline(kept) && next->recordedNodeBaseline().raw == 0 &&
          next->recordedNodeBaseline().requestedNode == 5 && next->kind() == E::CommissioningKind::NONE);
    CHECK(rig.drive.uploads + rig.drive.downloads == sent);
}
// Exercise the real table's retirement checks. The fake peer is isolated and
// its identity is acquired separately from either 2203 observation.
enum class NodeWriteCase { STORED, MISMATCH, ABORTED, LOST, REPLACED, LAST_EXPIRED };
void switchedNodeConfirmation(NodeWriteCase scenario) {
    const bool unconfirmed = scenario == NodeWriteCase::ABORTED || scenario == NodeWriteCase::LOST;
    const bool uncertain = unconfirmed || scenario == NodeWriteCase::MISMATCH;
    ConsoleFixture fixture(true, true);
    Rig& rig = fixture.rig;
    E::RuntimeNodeTable nodes(rig.owner, rig.services, fixture.app);
    fixture.console.attachNodeTable(nodes);
    CHECK(rig.session.close());
    CHECK(fixture.app.openAxis(rig.session, rig.current, L::SettingsModel::CL86_C, rig.now));
    fixture.serviceApp = true;
    rig.drive.find(0x2100).raw = 0x11;
    fixture.command("@780 node-setting set 2 released-state dip=1:0 route-back=2");
    fixture.drain();
    fixture.record(780, "node_already_declared");
    CHECK(!rig.drive.uploads && !rig.drive.downloads);
    if (unconfirmed) {
        rig.drive.fault = scenario == NodeWriteCase::LOST ? Dictionary::Fault::LOST : Dictionary::Fault::ABORT;
        rig.drive.faultIndex = 0x2203;
    }
    fixture.command("@781 node-setting set 5 released-state dip=1:0 route-back=2");
    CHECK(rig.commissioning.active() && !rig.drive.downloads);
    fixture.command("@793 nodes rebind 2 5");
    if (scenario == NodeWriteCase::MISMATCH) {
        // A transport acknowledgement can coexist with an unexpected stored value.
        for (unsigned i = 0; i < 2000 && !rig.drive.downloads; ++i)
            fixture.turn();
        CHECK(rig.drive.downloads == 1 && rig.drive.find(0x2203).raw == 5);
        rig.drive.find(0x2203).raw = 0;
    }
    if (scenario == NodeWriteCase::LOST) {
        for (unsigned i = 0; i < 2000 && !rig.drive.downloads; ++i)
            fixture.turn();
        CHECK(rig.drive.downloads == 1);
        rig.now += 200000;
    }
    fixture.drain(2000);
    fixture.record(793, "node_busy");
    CHECK(nodes.slotFor(2) == 1 && nodes.slotFor(5) < 0);
    const auto* written = rig.commissioning.nodeSetting();
    CHECK(written && written->effectsPossible && written->uncertain == uncertain);
    CHECK(written->writeAcknowledged == !unconfirmed);
    if (scenario == NodeWriteCase::MISMATCH)
        CHECK(written->readbackKnown && written->readbackRaw == 0);
    const auto write = written->writeEvidence;
    if (scenario == NodeWriteCase::LOST) {
        CHECK(write.effectUncertain && write.outcome == C::SdoOutcome::TIMEOUT);
        fixture.release(781);
        const auto sent = rig.wire.sentCount;
        fixture.command("@794 nodes rebind 1 5");
        fixture.drain();
        fixture.record(794, "\"ok\":false");
        CHECK(nodes.slotFor(1) == 0 && rig.wire.sentCount == sent && rig.drive.downloads == 1);
        return;
    }
    rig.now = written->deadlineUs + 1;
    rig.drive.fault = Dictionary::Fault::NONE;
    fixture.command("@782 nodes rebind 1 5");
    fixture.drain();
    fixture.record(782, "node_busy");
    CHECK(nodes.slotFor(1) == 0 && rig.session.isOpen());
    const bool twoRequested = scenario == NodeWriteCase::LAST_EXPIRED;
    if (twoRequested) {
        fixture.release(781);
    } else {
        fixture.command("@783 node-setting confirm before 500");
        if (scenario == NodeWriteCase::ABORTED) {
            CHECK(!rig.commissioning.lastCompletion());
            rig.now += 500000; // Expire before the first upload. The write's abort belongs to 781.
        }
        fixture.drain(2000);
        if (scenario == NodeWriteCase::ABORTED) {
            fixture.record(783, "NODE_NOT_ANSWERED", true);
            fixture.record(783, "\"abort_code\":null", true);
            CHECK(!written->confirmations[0].evidencePresent && written->writeEvidence.abortValid);
        } else {
            fixture.record(783, "NODE_ANSWERED_ON_BEFORE", true);
        }
        CHECK(written->confirmationsUsed == 1 && written->confirmations[0].startedUs > written->deadlineUs);
        fixture.release(781);
        fixture.release(783);
    }
    fixture.command("@784 nodes rebind 1 2");
    fixture.drain();
    fixture.record(784, "\"ok\":false");
    CHECK(nodes.slotFor(1) == 0 && rig.session.isOpen());
    const auto sent = rig.wire.sentCount;
    if (scenario == NodeWriteCase::REPLACED) {
        fixture.command("@795 nodes remove 1");
        fixture.drain();
        fixture.record(795, "\"ok\":true");
        fixture.command("@785 nodes add 5 controlled");
    } else {
        fixture.command("@785 nodes rebind 1 5");
    }
    fixture.drain();
    if (scenario == NodeWriteCase::ABORTED) {
        // Releasing records and reading on the original route cannot retire
        // the SDO client's unconfirmed download.
        CHECK(write.effectUncertain && write.abortCode == 0xf1234567);
        fixture.record(785, "node_busy_or_route_conflict");
        CHECK(nodes.slotFor(1) == 0 && nodes.slotFor(5) < 0 && rig.session.isOpen());
        CHECK(rig.wire.sentCount == sent && rig.drive.downloads == 1);
        return;
    }
    fixture.record(785, "\"ok\":true");
    CHECK(nodes.slotFor(1) < 0 && !rig.session.isOpen() && !fixture.app.selected());
    rig.drive.node = 5;
    rig.current.channel = *rig.services.channel(0);
    rig.current.nodeGeneration = rig.services.node(0)->route.generation;
    CHECK(fixture.app.select(rig.current));
    CHECK(fixture.app.openAxis(rig.session, rig.current, L::SettingsModel::CL86_C, rig.now));
    // Board placement destroys the original helper when the old axis is detached.
    CHECK(fixture.console.selectAxisServices(nullptr, nullptr));
    E::ProbeCommissioning rebound(rig.owner, rig.services, rig.session, rig.current);
    rig.wire.commissioning = &rebound;
    CHECK(fixture.console.attachCommissioning(rebound));
    const auto beforeIdentity = rig.drive.uploads;
    if (scenario == NodeWriteCase::REPLACED) {
        fixture.command("@796 read identity");
        fixture.drain(2000);
        fixture.release(796);
        CHECK(fixture.app.requireDeclaredProduct(rig.current, rig.now, 500000));
        fixture.command("@797 node-setting confirm requested");
        fixture.drain();
        fixture.record(797, "released_node_setting_required");
        CHECK(rig.drive.uploads == beforeIdentity + 9 && rig.drive.downloads == 1);
        return;
    }
    fixture.command("@786 node-setting confirm requested");
    fixture.drain();
    fixture.record(786, "fresh_table_product_identity_required");
    CHECK(rig.drive.uploads == beforeIdentity);
    rig.drive.find(0x1018, 2).raw = 99;
    fixture.command("@787 read identity");
    fixture.drain(2000);
    fixture.release(787);
    fixture.command("@788 node-setting confirm requested");
    fixture.drain();
    fixture.record(788, "fresh_table_product_identity_required");
    CHECK(rig.drive.uploads == beforeIdentity + 9);
    rig.drive.find(0x1018, 2).raw = 1;
    fixture.command("@789 read identity");
    fixture.drain(2000);
    fixture.release(789);
    fixture.command("@790 node-setting confirm before");
    fixture.drain();
    fixture.record(790, "\"ok\":false");
    const auto start = rig.now;
    fixture.command("@791 node-setting confirm requested 800");
    fixture.drain(2000);
    fixture.record(791, "NODE_ANSWERED_ON_REQUESTED", true);
    fixture.record(791, "\"status\":\"OK\"", true);
    const auto* c = rebound.nodeSetting();
    CHECK(c && c->confirmationsUsed == (twoRequested ? 1 : 2) && c->uncertain == uncertain && c->baseline.known);
    CHECK(c->writeEvidence.outcome == write.outcome && c->writeEvidence.abortCode == write.abortCode &&
          c->writeEvidence.transfer.channel.clientToServerId == 0x601 && c->operation == write.transfer.operation);
    const auto& last = c->confirmations[c->confirmationsUsed - 1];
    CHECK(last.deadlineUs == start + 800000 && last.evidencePresent && last.raw == (uncertain ? 0 : 5));
    CHECK(last.evidence.transfer.channel.clientToServerId == 0x605 &&
          last.evidence.transfer.channel.serverToClientId == 0x585 && last.evidence.transfer.step == (twoRequested ? 4 : 5));
    L::NodeSettingResult result;
    CHECK(L::getNodeSetting(*c, result) && result.answeredOnRequested == !uncertain &&
          result.activation == L::CommunicationRequirement::UNKNOWN);
    if (twoRequested) {
        fixture.command("@800 node-setting confirm requested 800");
        rig.now += 800000;
        fixture.drain();
        fixture.record(800, "NODE_NOT_ANSWERED", true);
        CHECK(c->confirmationsUsed == 2 && !c->confirmations[1].evidencePresent);
        fixture.release(800);
    }
    fixture.release(791);
    fixture.command("@792 node-setting confirm requested");
    fixture.drain();
    fixture.record(792, "\"ok\":false");
    CHECK(rig.drive.uploads == beforeIdentity + 19 && rig.drive.downloads == 1);
    CHECK(rebound.recordedNodeBaseline().known && rebound.recordedNodeBaseline().raw == 0);
    if (scenario == NodeWriteCase::STORED) {
        fixture.command("@798 node-setting restore 0 released-state dip=1:0 route-back=2");
        fixture.drain(2000);
        fixture.record(798, "NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN", true);
        const auto sentBefore = rig.wire.sentCount;
        fixture.command("@799 node-setting confirm requested");
        fixture.drain();
        fixture.record(799, "\"ok\":false");
        CHECK(rig.wire.sentCount == sentBefore && rig.drive.downloads == 2 && !rig.drive.find(0x2203).raw);
        fixture.release(798);
        CHECK(rebound.nodeBaselineRetired());
    }
}
// Prompt 61, decisions 6 and 7: the console's RPDO commands. A line without every prerequisite, an object or an
// identifier the library refuses, and a send with no confirmed setting are refused before any TX; then the seven
// writes and five readbacks; then one 000B frame on the stored COB-ID, reported as controller evidence only and
// never repeated.
enum class ClockTrial { NONE, SUCCESS, LOST_SYNC, RETIRED_RPDO, FAILED_RPDO, READ_ABORT, DISARM };
void consoleRpdoShutdownTrial(bool prime, bool loseTx, ClockTrial mode = ClockTrial::NONE) {
    const bool clocked = mode != ClockTrial::NONE;
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    if (clocked) {
        CHECK(rig.session.close());
        CHECK(fixture.app.openAxis(rig.session, rig.current, L::SettingsModel::CL86_C, rig.now) == &rig.session);
        fixture.serviceApp = true;
    }
    E::ProbeSync sync(rig.owner);
    CHECK(fixture.console.attachSync(sync));
    E::HostInterfaceFacts facts;
    facts.interfaceKnown = facts.bitrateKnown = true;
    facts.interfaceId = rig.current.channel.binding.endpoint.bus;
    facts.bitrateBitsPerSecond = 1000000;
    CHECK(fixture.app.setHostInterfaceFacts(facts));
    const auto command = [&](const char* text, unsigned id, const char* field) {
        fixture.command(text);
        fixture.drain(1200);
        fixture.record(id, field);
    };
    const char* const refused = "\"ok\":false";
    const char* const ok = "\"ok\":true";
    command("@880 help rpdo", 880, "shutdown-map");
    command("@881 rpdo shutdown-map 4 cobid=0x501 event=1000 fixture=1 firmware=2 procedure=3 authorization=4",
            881, refused);
    CHECK(!rig.wire.sentCount);
    command("@882 rpdo shutdown-map 4 cobid=0x501 event=1000 fixture=1 firmware=2 procedure=3 authorization=4 "
            "trial=11 5000", 882, ok);
    fixture.record(882, "RPDO_READBACK_MATCHED", true);
    CHECK(rig.drive.downloads == 7 && rig.drive.find(0x1403, 2).raw == 1 &&
          rig.drive.find(0x1603, 0).raw == 1 && rig.drive.find(0x1603, 1).raw == 0x60400010);
    const unsigned mapped = rig.wire.sentCount;
    command("@883 rpdo shutdown 4 trial=11 released8050=17", 883, refused); // Still Pre-operational.
    command("@884 sync arm", 884, refused);
    M::Frame heartbeat = OwnerRig::frame(0x701, 1);
    heartbeat.data[0] = 5;
    rig.wire.push(heartbeat, rig.now + 1);
    fixture.turn();
    O::RpdoRequestId untouched;
    untouched.generation = 99;
    const uint64_t stale = rig.now + 5000001;
    CHECK(!rig.commissioning.sendShutdownTrial(11, 17, stale, stale + 1000, untouched) &&
          untouched.generation == 99);
    command("@885 rpdo shutdown 4 trial=11", 885, refused);
    command("@886 rpdo shutdown 4 trial=11 released8050=0", 886, refused);
    command("@887 rpdo shutdown 4 trial=8 released8050=17", 887, refused);
    command("@888 rpdo send 4 0006", 888, refused);
    command("@889 rpdo send 4 000B", 889, refused);
    command("@890 rpdo send 4 001F", 890, refused);
    CHECK(rig.wire.sentCount == mapped);
    if (clocked) {
        command("@905 rpdo shutdown10 4 trial=11 released8050=17", 905, refused);
        command("@906 sync arm", 906, ok);
        command("@907 rpdo shutdown10 4 trial=12 released8050=17", 907, refused);
        command("@908 rpdo shutdown10 4 trial=11 released8050=0", 908, refused);
        command("@909 rpdo shutdown10 4 trial=11 released8050=17 100", 909, refused);
        CHECK(rig.wire.sentCount == mapped);
        if (mode == ClockTrial::READ_ABORT) {
            rig.drive.fault = Dictionary::Fault::ABORT;
            rig.drive.faultIndex = 0x6041;
            rig.drive.faultDownload = false;
        }
        if (mode == ClockTrial::FAILED_RPDO)
            rig.wire.retirement = false;
        fixture.command("@910 rpdo shutdown10 4 trial=11 released8050=17 1000");
        fixture.command("@911 release 1");
        for (unsigned i = 0; i < 400; ++i) {
            rig.now += 499;
            fixture.turn();
            if ((mode == ClockTrial::LOST_SYNC && rig.wire.sentCount == mapped + 9) ||
                ((mode == ClockTrial::FAILED_RPDO || mode == ClockTrial::RETIRED_RPDO) &&
                 rig.wire.sentCount == mapped + 10))
                rig.wire.autoReport = false;
            if (mode == ClockTrial::DISARM && i == 10)
                fixture.command("@914 sync disarm");
        }
        // The RPDO deadline bounds handoff. Once handed off the owner waits for a final report.
        if (mode == ClockTrial::FAILED_RPDO) {
            CHECK(rig.wire.sentCount == mapped + 11 && !fixture.console.drained());
            rig.wire.report(mapped + 10, false);
        }
        rig.wire.autoReport = true;
        fixture.drain(1200);
        fixture.record(910, ok);
        fixture.record(911, "clocked_shutdown_in_progress");
        const bool sent = mode == ClockTrial::SUCCESS || mode == ClockTrial::READ_ABORT ||
                          mode == ClockTrial::FAILED_RPDO || mode == ClockTrial::RETIRED_RPDO;
        if (mode == ClockTrial::RETIRED_RPDO || mode == ClockTrial::FAILED_RPDO) {
            CHECK(rig.wire.retireCalls == 1 && !rig.wire.pending[mapped + 10]);
            fixture.record(910, "TRANSPORT_ERROR", true);
            fixture.record(910, "\"uncertain\":true", true);
        }
        fixture.record(910, mode == ClockTrial::SUCCESS ? "SUCCESS" : refused, true);
        if (!sent)
            fixture.record(910, "CLOCKED_SHUTDOWN_NOT_SUBMITTED", true);
        if (mode == ClockTrial::READ_ABORT) {
            fixture.record(910, "\"uncertain\":true", true);
            fixture.record(910, "\"shutdown_local_tx\":true", true);
        }
        CHECK(!rig.owner.syncArmed());
        const unsigned syncs = mode == ClockTrial::DISARM ? 1u : 10u;
        const unsigned reads = mode == ClockTrial::SUCCESS ? 2u : mode == ClockTrial::READ_ABORT ? 1u : 0u;
        for (unsigned i = 0; i < syncs; ++i)
            CHECK(rig.wire.sent[mapped + i].id == 0x80 && !rig.wire.sent[mapped + i].dlc);
        CHECK(rig.wire.sentCount == mapped + syncs + unsigned(sent) + reads);
        if (sent) {
            const M::Frame& word = rig.wire.sent[mapped + 10];
            CHECK(word.id == 0x501 && word.dlc == 2 && word.data[0] == 6 && !word.data[1]);
            for (unsigned i = 0; i < reads; ++i) {
                const M::Frame& read = rig.wire.sent[mapped + 11 + i];
                CHECK(read.id == 0x601 && read.data[0] == 0x40 && read.data[1] == (i ? 0x61 : 0x41) &&
                      read.data[2] == 0x60 && read.data[3] == 0);
            }
        }
        fixture.release(910);
        command("@912 rpdo shutdown10 4 trial=11 released8050=17", 912, refused);
        command("@913 rpdo shutdown 4 trial=11 released8050=17", 913, refused);
        command("@915 sync arm", 915, mode == ClockTrial::SUCCESS ? ok : refused);
        if (mode == ClockTrial::SUCCESS)
            command("@916 sync disarm", 916, ok);
        return;
    }
    if (prime) {
        command("@891 sync arm", 891, ok);
        command("@892 sync period 10 1", 892, refused);
        command("@893 rpdo shutdown 4 trial=11 released8050=17", 893, refused);
        command("@894 sync once", 894, ok);
        fixture.record(894, ok, true);
        command("@895 sync disarm", 895, ok);
        fixture.release(894);
        command("@896 sync arm", 896, refused);
        CHECK(rig.wire.sentCount == mapped + 1 && rig.wire.sent[mapped].id == 0x80);
    }
    const unsigned before = rig.wire.sentCount;
    rig.wire.autoReport = !loseTx;
    fixture.command("@897 rpdo shutdown 4 trial=11 released8050=17 5000");
    if (loseTx) {
        // The adapter accepted the RPDO but has yet to confirm transmission.
        for (unsigned i = 0; i < 400; ++i) fixture.turn();
        fixture.command("@904 sync arm");
        for (unsigned i = 0; i < 400; ++i) fixture.turn();
        fixture.record(904, refused);
        rig.wire.report(before, false);
    }
    fixture.drain(1200);
    fixture.record(897, ok);
    fixture.record(897, loseTx ? refused : "LOCAL_TX_NOT_DRIVE_ACCEPTANCE", true);
    rig.wire.autoReport = true;
    CHECK(rig.wire.sentCount == before + 1 && rig.wire.sent[before].id == 0x501 &&
          rig.wire.sent[before].dlc == 2 && rig.wire.sent[before].data[0] == 6 && !rig.wire.sent[before].data[1]);
    fixture.release(897);
    command("@898 rpdo shutdown 4 trial=11 released8050=18", 898, refused);
    command("@899 sync arm", 899, loseTx ? refused : ok);
    if (!loseTx) {
        command("@900 sync period 10 1", 900, refused);
        command("@901 sync once", 901, ok);
        fixture.record(901, ok, true);
        fixture.release(901);
        command("@902 sync once", 902, refused);
        command("@903 sync disarm", 903, ok);
        CHECK(rig.wire.sent[before + 1].id == 0x80 && !rig.wire.sent[before + 1].dlc);
    }
    CHECK(rig.wire.sentCount == before + (loseTx ? 1u : 2u));
}
void consoleRpdoTargetTrial() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    fixture.command("@850 read identity");
    fixture.command("@851 probe");
    fixture.drain();
    const unsigned before = rig.wire.sentCount;
    fixture.command("@852 rpdo target-map 2 cobid=0x301 event=1000 fixture=1 firmware=2 procedure=3 authorization=4");
    fixture.drain();
    fixture.record(852, "rpdo2_released_trial_record_required");
    CHECK(rig.wire.sentCount == before);
    fixture.command("@853 rpdo target-map 2 cobid=0x301 event=1000 fixture=1 firmware=2 procedure=3 authorization=4 "
                    "trial=5 5000");
    fixture.drain(3000);
    fixture.record(853, "RPDO_READBACK_MATCHED", true);
    CHECK(rig.drive.find(0x1401, 2).raw == 1 && rig.drive.find(0x1601, 0).raw == 1 &&
          rig.drive.find(0x1601, 1).raw == 0x607a0020);
    const unsigned mapped = rig.wire.sentCount;
    fixture.command("@854 rpdo marker 2 -1 trial=5"); // Still Pre-operational.
    fixture.drain();
    M::Frame operational = OwnerRig::frame(0x701, 1);
    operational.data[0] = 5;
    rig.wire.push(operational, rig.now + 1);
    rig.tick();
    fixture.command("@855 rpdo marker 2 -1 trial=6");
    fixture.drain();
    fixture.command("@856 rpdo marker 2 2 trial=5");
    fixture.drain();
    fixture.command("@857 rpdo send 2 000B");
    fixture.drain();
    for (unsigned id = 854; id <= 857; ++id)
        fixture.record(id, "\"ok\":false");
    CHECK(rig.wire.sentCount == mapped);
    fixture.command("@858 rpdo marker 2 -1 trial=5");
    fixture.drain(2000);
    fixture.record(858, "LOCAL_TX_NOT_DRIVE_ACCEPTANCE", true);
    CHECK(rig.wire.sentCount == mapped + 1 && rig.wire.sent[mapped].id == 0x301 && rig.wire.sent[mapped].dlc == 4);
    for (unsigned i = 0; i < 4; ++i)
        CHECK(rig.wire.sent[mapped].data[i] == 255);
    fixture.command("@860 rpdo inspect 2 trial=5"); // Session not registered with ProbeApp.
    fixture.drain();
    fixture.record(860, "\"ok\":false");
    CHECK(rig.owner.armSync(0x80, rig.now));
    fixture.command("@859 rpdo marker 2 1 trial=5");
    fixture.drain();
    fixture.record(859, "\"ok\":false");
    CHECK(rig.wire.sentCount == mapped + 1);
}

void consoleRpdoTargetInspection() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    CHECK(rig.session.close());
    CHECK(fixture.app.openAxis(rig.session, rig.current, L::SettingsModel::CL86_C, rig.now) == &rig.session);
    fixture.serviceApp = true;
    fixture.command("@861 rpdo inspect 2 trial=5");
    fixture.drain();
    fixture.record(861, "\"ok\":false");
    CHECK(!rig.wire.sentCount);
    fixture.command("@862 rpdo target-map 2 cobid=0x301 event=1000 fixture=1 firmware=2 procedure=3 authorization=4 "
                    "trial=5 5000");
    fixture.drain(3000);
    fixture.record(862, "RPDO_READBACK_MATCHED", true);
    const unsigned mapped = rig.wire.sentCount;
    fixture.command("@863 rpdo inspect 2 trial=6");
    fixture.drain();
    fixture.command("@864 rpdo inspect 3 trial=5");
    fixture.drain();
    fixture.command("@865 rpdo inspect 2");
    fixture.drain();
    for (unsigned id = 863; id <= 865; ++id)
        fixture.record(id, "\"ok\":false");
    CHECK(rig.wire.sentCount == mapped);
    const auto inspect = [&](const char* command, uint32_t id, int32_t expected) {
        const unsigned before = rig.wire.sentCount;
        fixture.command(command);
        fixture.drain(1200);
        fixture.record(id, "\"ok\":true");
        CHECK(rig.wire.sentCount == before + 1);
        const M::Frame& upload = rig.wire.sent[before];
        CHECK(upload.id == 0x601 && upload.dlc == 8 && upload.data[0] == 0x40 && upload.data[1] == 0x7a &&
              upload.data[2] == 0x60 && upload.data[3] == 0);
        L::DriverObservation observed;
        CHECK(fixture.app.getDriver(rig.now, 1000000, observed) && observed.positionTargetRaw == expected);
        fixture.release(id);
        CHECK(rig.commissioning.retained() && rig.wire.sentCount == before + 1);
    };
    rig.drive.find(0x607a).raw = uint32_t(-2000);
    inspect("@866 rpdo inspect 2 trial=5", 866, -2000);
    CHECK(std::strstr(fixture.bytes.output, "\"native_signed\":\"-2000\""));
    M::Frame operational = OwnerRig::frame(0x701, 1);
    operational.data[0] = 5;
    rig.wire.push(operational, rig.now + 1);
    fixture.turn();
    fixture.command("@867 rpdo marker 2 -1 trial=5");
    fixture.drain();
    fixture.record(867, "LOCAL_TX_NOT_DRIVE_ACCEPTANCE", true);
    inspect("@868 rpdo inspect 2 trial=5 5000", 868, -2000);
    CHECK(rig.owner.armSync(0x80, rig.now));
    fixture.command("@869 rpdo inspect 2 trial=5");
    fixture.drain();
    fixture.record(869, "\"ok\":false");
    CHECK(rig.wire.sentCount == mapped + 3);
    C::SyncWork sync;
    sync.available = true;
    sync.generation = 1;
    sync.dueUs = rig.now;
    sync.expiresUs = rig.now + 100;
    sync.frame.id = 0x80;
    O::SyncRequestId syncId;
    CHECK(rig.owner.admitSync(sync, rig.now, syncId) == O::BusAdmission::ACCEPTED);
    fixture.drain();
    CHECK(rig.wire.sentCount == mapped + 4 && rig.wire.sent[mapped + 3].id == 0x80);
    CHECK(rig.owner.releaseSync(syncId) && rig.owner.disarmSync(rig.now));
    // The test supplies a new dictionary value independently of the marker and SYNC.
    rig.drive.find(0x607a).raw = 17;
    inspect("@870 rpdo inspect 2 trial=5", 870, 17);
    CHECK(std::strstr(fixture.bytes.output, "\"native_signed\":\"17\""));
    rig.wire.push(OwnerRig::frame(0x701, 1), rig.now + 1); // Boot-up invalidates the trial.
    fixture.turn();
    rig.wire.push(operational, rig.now + 1);
    fixture.turn();
    fixture.command("@871 rpdo inspect 2 trial=5");
    fixture.drain();
    fixture.record(871, "\"ok\":false");
    CHECK(rig.wire.sentCount == mapped + 5);
}

void consoleRpdo() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    fixture.command("@750 read identity");
    fixture.command("@751 probe");
    fixture.drain();
    const unsigned downloads = rig.drive.downloads, sent = rig.wire.sentCount;
    const char* refused[] = {
        "@752 rpdo configure 4 cobid=0x501 event=1000 fixture=1 firmware=2 procedure=3",
        "@753 rpdo configure 5 cobid=0x501 event=1000 fixture=1 firmware=2 procedure=3 authorization=4",
        "@754 rpdo configure 4 cobid=0x581 event=1000 fixture=1 firmware=2 procedure=3 authorization=4",
        "@755 rpdo configure 4 cobid=0x181 event=1000 fixture=1 firmware=2 procedure=3 authorization=4",
        "@756 rpdo send 4 000B", "@757 rpdo send 4 000F"};
    for (const char* line : refused) {
        fixture.command(line);
        fixture.drain();
    }
    for (uint32_t id = 752; id <= 757; ++id)
        fixture.record(id, "\"ok\":false");
    CHECK(rig.drive.downloads == downloads && rig.wire.sentCount == sent);
    fixture.command("@758 rpdo configure 4 cobid=0x501 event=1000 fixture=1 firmware=2 procedure=3 authorization=4 "
                    "5000");
    fixture.drain(3000);
    fixture.record(758, "\"outcome\":\"RPDO_READBACK_MATCHED\"", true);
    fixture.record(758, "\"confirmed_step\":12,\"failed_step\":0,\"effects_possible\":true", true);
    CHECK(rig.drive.downloads == downloads + 7);
    CHECK(rig.drive.find(0x1403, 1).raw == 0x501 && rig.drive.find(0x1603, 0).raw == 1 &&
          rig.drive.find(0x1603, 1).raw == 0x60400010u && rig.drive.find(0x1403, 5).raw == 1000);
    const unsigned before = rig.wire.sentCount;
    fixture.command("@759 rpdo send 4 000B");
    fixture.drain(2000);
    // The accepted reply comes first (bench run 313: it was dropped and the runner waited for it).
    fixture.record(759, "\"type\":\"reply\",\"id\":759,\"command\":\"rpdo\",\"ok\":true,\"status\":\"OK\","
                        "\"result\":\"accepted\"");
    fixture.record(759, "\"outcome\":\"LOCAL_TX_NOT_DRIVE_ACCEPTANCE\"", true);
    unsigned frames = 0;
    for (unsigned i = before; i < rig.wire.sentCount; ++i)
        if (rig.wire.sent[i].id == 0x501) {
            CHECK(rig.wire.sent[i].dlc == 2 && rig.wire.sent[i].data[0] == 0x0b && rig.wire.sent[i].data[1] == 0);
            ++frames;
        }
    CHECK(frames == 1);
    fixture.drain(2000);
    frames = 0;
    for (unsigned i = before; i < rig.wire.sentCount; ++i)
        frames += rig.wire.sent[i].id == 0x501;
    CHECK(frames == 1); // Never repeated.
    fixture.command("@760 rpdo send 3 000B"); // Not the held setting's number.
    fixture.drain();
    fixture.record(760, "\"ok\":false");
    CHECK(rig.drive.downloads == downloads + 7);
}
// Fix round (c), O-M1: a boot-up after the RPDO readback ends the setting's evidence. Even after the application
// moves its target to the new node epoch, the held setting sends nothing: the stored map may be gone.
void rpdoSendAfterBootupIsRefused() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    fixture.command("@770 read identity");
    fixture.command("@771 probe");
    fixture.drain();
    fixture.command("@772 rpdo configure 4 cobid=0x501 event=1000 fixture=1 firmware=2 procedure=3 authorization=4 "
                    "5000");
    fixture.drain(3000);
    fixture.record(772, "\"outcome\":\"RPDO_READBACK_MATCHED\"", true);
    const M::Generation configured = rig.current.nodeGeneration;
    M::Frame boot = OwnerRig::frame(0x701, 1);
    rig.wire.push(boot, rig.now + 1);
    rig.tick();
    rig.current.nodeGeneration = rig.services.node(0)->route.generation;
    CHECK(rig.current.nodeGeneration != configured);
    const unsigned before = rig.wire.sentCount;
    fixture.command("@773 rpdo send 4 000B");
    fixture.drain(2000);
    fixture.record(773, "\"ok\":false");
    for (unsigned i = before; i < rig.wire.sentCount; ++i)
        CHECK(rig.wire.sent[i].id != 0x501);
    // The application then reconciles the channel and opens a new session on the new epoch, so the helper's
    // route lookup succeeds again: the held setting still sends nothing.
    CHECK(rig.session.close());
    M::Frame preop = OwnerRig::frame(0x701, 1);
    preop.data[0] = 127;
    rig.wire.push(preop, rig.now + 1);
    rig.tick();
    L::ReadContext marker;
    CHECK(L::prepareProbe(marker, rig.current, 1, rig.now, DEADLINE, options()));
    L::PreparedRead work;
    CHECK(L::nextRead(marker, rig.now, work) && work.ready);
    work.transfer.allowSegmentedUpload = false;
    O::RequestId drain;
    CHECK(rig.owner.admitDrainMarker(work.transfer, rig.now, drain) == O::BusAdmission::ACCEPTED);
    for (unsigned i = 0; i < 20 && !rig.owner.result(drain); ++i)
        rig.tick();
    CHECK(rig.owner.result(drain) && rig.owner.release(drain) && !rig.services.unresolved(0));
    CHECK(rig.session.open(rig.current, L::SettingsModel::CL86_C, 1, rig.now));
    O::RpdoRequestId id;
    const M::Status sent = rig.commissioning.sendRpdo(4, L::RpdoControlword::QUICK_STOP, rig.now, rig.now + 1000, id);
    CHECK(!sent && sent.code == M::Err::INVALID_CONFIG && sent.detail == int32_t(M::ReadError::TARGET));
    for (unsigned i = 0; i < 20; ++i)
        rig.tick();
    for (unsigned i = before; i < rig.wire.sentCount; ++i)
        CHECK(rig.wire.sent[i].id != 0x501);
}
// S25 (prompt 61 F-L3): the collision check declares the helper's own earlier RPDO settings, not only the EDS
// defaults, after their contexts were released. Before the fix RPDO4 took the identifier RPDO3 already held.
void rpdoCollisionCheckKeepsEarlierSettings() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    uint32_t id = 792;
    enum class Result { REFUSED, MATCHED, FAILED };
    // One line. A refusal comes before any TX. An admitted setting runs to its terminal and is released; a
    // matched one moved the session in place, a failed one is followed by finishBinding, whose reopened session
    // needs a Pre-operational report newer than its reservation.
    const auto configure = [&](unsigned number, unsigned cobId, Result result) {
        char line[160];
        std::snprintf(line, sizeof line,
                      "@%lu rpdo configure %u cobid=0x%x event=1000 fixture=1 firmware=2 procedure=3 "
                      "authorization=4 5000",
                      static_cast<unsigned long>(id), number, cobId);
        const unsigned uploads = rig.drive.uploads, downloads = rig.drive.downloads, sent = rig.wire.sentCount;
        fixture.command(line);
        if (result == Result::REFUSED) {
            fixture.drain();
            fixture.record(id, "\"ok\":false");
            fixture.record(id, "already in use");
            CHECK(rig.drive.uploads == uploads && rig.drive.downloads == downloads && rig.wire.sentCount == sent);
            CHECK(rig.commissioning.kind() == E::CommissioningKind::NONE);
        } else {
            fixture.drain(3000);
            fixture.record(id,
                           result == Result::MATCHED ? "\"outcome\":\"RPDO_READBACK_MATCHED\""
                                                     : "\"outcome\":\"RPDO_CONFIGURATION_FAILED\"",
                           true);
            CHECK(rig.drive.downloads > downloads);
            if (result == Result::FAILED) {
                CHECK(rig.commissioning.finishBinding(rig.now));
                M::Frame preop = OwnerRig::frame(0x701, 1);
                preop.data[0] = 127;
                rig.wire.push(preop, rig.now + 1);
                rig.tick();
            }
            CHECK(rig.commissioning.release());
            CHECK(fixture.app.select(rig.commissioning.target()));
            fixture.release(id);
        }
        ++id;
    };
    configure(3, 0x260, Result::MATCHED);
    CHECK(rig.drive.find(0x1402, 1).raw == 0x260 && rig.drive.find(0x1602, 1).raw == 0x60400010u);
    configure(4, 0x260, Result::REFUSED); // RPDO3 holds it: refused, nothing sent.
    configure(3, 0x260, Result::MATCHED); // The same RPDO may take its own identifier again.
    CHECK(rig.drive.cobCount == 4 && rig.drive.cobWrites[0] == 0x80000260u); // Initially disabled.
    configure(3, 0x261, Result::MATCHED);
    CHECK(rig.drive.cobCount == 7 && rig.drive.cobWrites[4] == 0x80000260u &&
          rig.drive.cobWrites[5] == 0x80000261u && rig.drive.cobWrites[6] == 0x261);
    configure(4, 0x261, Result::REFUSED);
    // A refused write after the first possible TX leaves RPDO3 holding either identifier: both stay declared.
    rig.drive.fault = Dictionary::Fault::ABORT;
    rig.drive.faultIndex = 0x1402;
    rig.drive.faultSubindex = 1;
    configure(3, 0x262, Result::FAILED);
    rig.drive.fault = Dictionary::Fault::NONE;
    CHECK(rig.drive.find(0x1402, 1).raw == 0x261);
    configure(4, 0x261, Result::REFUSED);
    configure(4, 0x262, Result::REFUSED);
    // 0x260 is free again: RPDO3's readback moved it to 0x261.
    configure(4, 0x260, Result::MATCHED);
    CHECK(rig.drive.find(0x1403, 1).raw == 0x260 && rig.drive.find(0x1402, 1).raw == 0x261);
}
void rpdoChangedIdFailure() {
    for (auto fault : {Dictionary::Fault::ABORT, Dictionary::Fault::LOST}) {
        ConsoleFixture fixture;
        Rig& r = fixture.rig;
        r.drive.find(0x1403, 1).raw = 0x264;
        r.drive.fault = fault;
        r.drive.faultIndex = 0x1403;
        r.drive.faultSubindex = 1;
        r.drive.failCobWrite = 2;
        fixture.command("@821 rpdo configure 4 cobid=0x265 event=1000 fixture=1 firmware=2 procedure=3 "
                        "authorization=4 5000");
        for (unsigned i = 0; i < 500 && r.drive.downloads < 2; ++i)
            fixture.turn();
        CHECK(r.drive.downloads == 2);
        if (fault == Dictionary::Fault::LOST) {
            fixture.turn(); // Let the owner account for local TX before the response cutoff.
            r.now += r.commissioning.rpdo()->options.responseTimeoutUs;
        }
        fixture.drain(3000);
        fixture.record(821, "RPDO_CONFIGURATION_FAILED", true);
        fixture.record(821, "\"confirmed_step\":1,\"failed_step\":2,\"effects_possible\":true", true);
        fixture.record(821, "\"uncertain\":true", true);
        const auto* c = r.commissioning.rpdo();
        CHECK(c && c->confirmedStep == 1 && c->failedStep == 2 && c->uncertain && c->effectsPossible);
        CHECK(r.drive.downloads == 2 && r.drive.cobWrites[0] == 0x80000264u && r.drive.cobWrites[1] == 0x80000265u);
        CHECK(r.drive.find(0x1403, 1).raw == (fault == Dictionary::Fault::LOST ? 0x80000265u : 0x80000264u));
        CHECK(fixture.pdoIdentifiers.count == 2);
    }
    ConsoleFixture fixture;
    auto& kept = fixture.pdoIdentifiers;
    auto& peer = kept.entries[kept.count++];
    peer.bus = fixture.rig.commissioning.target().channel.binding.endpoint.bus;
    peer.node = 2;
    peer.number = 1;
    peer.transmit = true;
    peer.cobId = 0x265;
    fixture.command("@822 rpdo configure 4 cobid=0x265 event=1000 fixture=1 firmware=2 procedure=3 "
                    "authorization=4 5000");
    fixture.drain();
    fixture.record(822, "already in use");
    CHECK(!fixture.rig.drive.downloads && !fixture.rig.drive.uploads);
}
// The console's own plan for `rpdo configure <number> cobid=<cobId> event=1000 fixture=1 firmware=2 procedure=3
// authorization=4 5000` at the rig's time.
E::RpdoPlan rpdoPlan(const Rig& rig, unsigned number, unsigned cobId) {
    E::RpdoPlan plan;
    plan.review.scope = L::PdoConfigurationScope::ISOLATED_EXPERIMENT;
    plan.review.fixtureRecord = 1;
    plan.review.firmwareRecord = 2;
    plan.review.procedureRecord = 3;
    plan.review.authorizationRecord = 4;
    plan.request.number = uint8_t(number);
    plan.request.cobId = uint16_t(cobId);
    plan.request.count = 1;
    plan.request.words[0] = L::RPDO_CONTROLWORD_WORD;
    plan.request.transmissionType = 255;
    plan.request.eventTimer = 1000;
    plan.write.responseTimeoutUs = 1000; // Within the rig's DEADLINE.
    plan.maximumAgeUs = DEADLINE - rig.now;
    return plan;
}
void rpdoTrialNeedsNoPendingStart() {
    ConsoleFixture fixture;
    auto& r = fixture.rig;
    O::RpdoWork raw;
    raw.binding = r.current.channel.binding;
    raw.nodeGeneration = r.current.nodeGeneration;
    raw.frame = OwnerRig::frame(0x501, 2);
    raw.frame.data[0] = 0x1f; // Transport injection only, never built by the profile.
    raw.expiresUs = DEADLINE;
    O::RpdoRequestId ticket;
    CHECK(r.owner.admitRpdo(raw, r.now, ticket) == O::BusAdmission::ACCEPTED);
    auto plan = rpdoPlan(r, 4, 0x501);
    plan.review.shutdownTrialRecord = 17;
    plan.request.transmissionType = 1;
    CHECK(!r.commissioning.startRpdo(plan, r.now, DEADLINE)); // Still queued.
    r.tick();
    r.tick();
    CHECK(r.owner.releaseRpdo(ticket) && r.owner.pendingStartGeneration() == ticket.generation);
    CHECK(!r.commissioning.startRpdo(plan, r.now, DEADLINE));
    CHECK(!r.drive.uploads && !r.drive.downloads && r.wire.sentCount == 1);
}
void trialWaitsForOutstandingControllerFrame() {
    ConsoleFixture fixture;
    auto& r = fixture.rig;
    r.wire.autoReport = r.wire.retirement = false;
    O::RpdoWork previous;
    previous.binding = r.current.channel.binding;
    previous.nodeGeneration = r.current.nodeGeneration;
    previous.frame = OwnerRig::frame(0x501, 2);
    previous.frame.data[0] = 6;
    previous.syncPolicy = O::RpdoSyncPolicy::ISOLATED_TRIAL;
    previous.expiresUs = DEADLINE;
    O::RpdoRequestId ticket;
    CHECK(r.owner.admitRpdo(previous, r.now, ticket) == O::BusAdmission::ACCEPTED);
    r.tick();
    r.wire.push(OwnerRig::frame(0x80, 0), r.now + 1);
    r.tick();
    CHECK(r.owner.releaseRpdo(ticket) && r.owner.resolveSyncConflict(1, r.now));
    auto plan = rpdoPlan(r, 4, 0x501);
    plan.review.shutdownTrialRecord = 17;
    plan.request.transmissionType = 1;
    // The conflict is resolved, but reconfiguring the receiver could reinterpret the old frame.
    CHECK(!r.commissioning.startRpdo(plan, r.now, DEADLINE));
    CHECK(!r.drive.uploads && !r.drive.downloads && r.wire.sentCount == 1);
    r.wire.report(0);
    r.tick();
    CHECK(r.commissioning.startRpdo(plan, r.now, DEADLINE));
}
void rpdoOversizedPeerList() {
    ConsoleFixture fixture;
    auto& r = fixture.rig;
    auto& kept = fixture.pdoIdentifiers;
    kept.count = E::KeptPdoIdentifiers::CAPACITY + 1;
    const auto plan = rpdoPlan(r, 3, 0x265);
    CHECK(!r.commissioning.startRpdo(plan, r.now, DEADLINE));
    CHECK(!r.wire.sentCount && !r.commissioning.active() && kept.count == E::KeptPdoIdentifiers::CAPACITY + 1);
}
void rpdoQueuedTrial() {
    for (unsigned scenario = 0; scenario < 4; ++scenario) {
        ConsoleFixture fixture;
        auto& r = fixture.rig;
        auto plan = rpdoPlan(r, 4, 0x501);
        plan.maximumAgeUs = 100;
        plan.review.shutdownTrialRecord = 17;
        plan.request.transmissionType = 1;
        CHECK(r.commissioning.startRpdo(plan, r.now, DEADLINE));
        for (unsigned i = 0; i < 200; ++i) {
            r.tick();
            CHECK(r.commissioning.service(r.now));
            if (r.drive.uploads == 8 && r.owner.resources().queued)
                break;
        }
        CHECK(r.drive.uploads == 8 && !r.drive.downloads && r.owner.resources().queued);
        const auto& c = *r.commissioning.rpdo();
        if (scenario == 0) {
            // A transport can hold the download after preflight, before SDK submission.
            r.wire.autoReport = false;
            CHECK(r.owner.service(++r.now, OwnerRig::budget()));
            CHECK(r.wire.sentCount == 9);
            const auto id = r.wire.ids[8].sdo;
            CHECK(r.services.holdHandoff(id));
            const auto* held = r.services.heldDownload(id);
            const auto expiry = c.review.cobIdSource.earliestUs + c.maximumAgeUs + 1;
            CHECK(held && held->deadlineUs == expiry && r.services.canTransmit(id, expiry - 1));
            CHECK(!r.services.canTransmit(id, expiry));
            CHECK(r.commissioning.trialAllowsDownload(*held));
            CHECK(r.owner.armSync(0x80, r.now) && !r.commissioning.trialAllowsDownload(*held));
            continue;
        }
        if (scenario == 1) {
            CHECK(r.owner.armSync(0x80, r.now));
        } else if (scenario == 2) {
            r.wire.push(OwnerRig::frame(0x80, 0), r.now + 1);
        } else {
            O::RpdoWork raw;
            raw.binding = r.current.channel.binding;
            raw.nodeGeneration = r.current.nodeGeneration;
            raw.frame = OwnerRig::frame(0x501, 2);
            raw.frame.data[0] = 0x1f;
            raw.expiresUs = DEADLINE;
            O::RpdoRequestId ticket;
            CHECK(r.owner.admitRpdo(raw, r.now, ticket) == O::BusAdmission::ACCEPTED);
        }
        r.tick();
        CHECK(!r.drive.downloads && !c.effectsPossible);
        CHECK(r.commissioning.service(r.now));
        CHECK(!r.commissioning.active() && !c.confirmedStep && !c.effectsPossible);
    }
}
void rpdoExpiredDuringSweep() {
    ConsoleFixture fixture;
    auto& r = fixture.rig;
    auto plan = rpdoPlan(r, 3, 0x265);
    plan.maximumAgeUs = 10;
    CHECK(r.commissioning.startRpdo(plan, r.now, DEADLINE));
    for (unsigned i = 0; i < 200 && r.commissioning.active(); ++i) {
        auto heartbeat = OwnerRig::frame(0x701, 1);
        heartbeat.data[0] = 127;
        r.wire.push(heartbeat, r.now + 1);
        r.tick();
        if (!r.commissioning.service(r.now))
            break;
    }
    CHECK(r.drive.uploads == 8 && !r.drive.downloads && !r.commissioning.active());
    CHECK(r.commissioning.preparationStatus().detail == int32_t(M::ReadError::CORRELATION));
    CHECK(!fixture.pdoIdentifiers.count);
}
// S25 (2026-12-16): the identifier list is the application's, per interface, not the helper's. A helper object that
// replaces the one which set RPDO3 to 0x260 borrows the same list and refuses RPDO4 at 0x260 before any read;
// before the fix the new helper's own list started empty and the setting went on to the drive. 0x260 is no EDS
// default. A helper given no list refuses every RPDO setting, also before any read.
void rpdoReplacedHelperKeepsIdentifiers() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    fixture.command("@830 read identity");
    fixture.command("@831 probe");
    fixture.drain();
    fixture.command("@832 rpdo configure 3 cobid=0x260 event=1000 fixture=1 firmware=2 procedure=3 authorization=4 "
                    "5000");
    fixture.drain(3000);
    fixture.record(832, "\"outcome\":\"RPDO_READBACK_MATCHED\"", true);
    CHECK(rig.commissioning.release());
    CHECK(fixture.app.select(rig.commissioning.target()));
    fixture.release(832);
    const E::KeptPdoIdentifiers& kept = fixture.pdoIdentifiers;
    CHECK(kept.count == 1 && kept.entries[0].node == 1 && kept.entries[0].number == 3 && !kept.entries[0].transmit &&
          kept.entries[0].cobId == 0x260);
    CHECK(rig.commissioning.pdoIdentifiers() == &fixture.pdoIdentifiers);
    const unsigned uploads = rig.drive.uploads, downloads = rig.drive.downloads, sent = rig.wire.sentCount;
    const uint32_t operation = rig.session.nextOperation();
    const E::RpdoPlan plan = rpdoPlan(rig, 4, 0x260);
    E::ProbeCommissioning bare(rig.owner, rig.services, rig.session, rig.current);
    M::Status s = bare.startRpdo(plan, rig.now, DEADLINE);
    CHECK(!s && s.code == M::Err::INVALID_CONFIG && s.detail == int32_t(M::ReadError::ARGUMENT));
    CHECK(bare.kind() == E::CommissioningKind::NONE && !bare.retained() && !bare.pdoIdentifiers());
    E::ProbeCommissioning replacement(rig.owner, rig.services, rig.session, rig.current);
    CHECK(replacement.attachPdoIdentifiers(fixture.pdoIdentifiers));
    s = replacement.startRpdo(plan, rig.now, DEADLINE);
    CHECK(!s && s.code == M::Err::INVALID_CONFIG && s.detail == int32_t(M::ReadError::CORRELATION) && s.msg &&
          std::strstr(s.msg, "already in use"));
    CHECK(replacement.kind() == E::CommissioningKind::NONE && !replacement.retained() && !replacement.preparing());
    CHECK(rig.drive.uploads == uploads && rig.drive.downloads == downloads && rig.wire.sentCount == sent);
    CHECK(rig.session.nextOperation() == operation);
    CHECK(kept.count == 1 && kept.entries[0].cobId == 0x260);
}
// S25 (2026-12-16): startRpdo reads the target node's eight live COB-ID words before its first write and declares
// them. Another tool set RPDO2 to 0x270 (disabled) and TPDO3 to 0x275 on this node; neither is in the application's
// list, so only the live reads find them: RPDO3 at either ends RPDO_PREPARATION_FAILED "already in use" after the
// eight uploads and before any download, and the list stays as it was. A 29-bit word carries no 11-bit identifier;
// an 11-bit word with bits 11..28 set ends the setting with VALUE before any write.
void rpdoLiveIdentifiersAreDeclared() {
    ConsoleFixture fixture;
    Rig& rig = fixture.rig;
    fixture.command("@840 read identity");
    fixture.command("@841 probe");
    fixture.drain();
    rig.drive.find(0x1401, 1).raw = 0x80000270u; // RPDO2, not its EDS default 0x301.
    rig.drive.find(0x1802, 1).raw = 0x00000275u; // TPDO3, not its EDS default 0x381.
    rig.drive.find(0x1803, 1).raw = 0xa0000260u; // TPDO4 on the 29-bit identifier 0x260.
    const E::KeptPdoIdentifiers& kept = fixture.pdoIdentifiers;
    uint32_t id = 842;
    const auto configure = [&](unsigned cobId, const char* outcome, const char* message) {
        char line[160];
        std::snprintf(line, sizeof line,
                      "@%lu rpdo configure 3 cobid=0x%x event=1000 fixture=1 firmware=2 procedure=3 "
                      "authorization=4 5000",
                      static_cast<unsigned long>(id), cobId);
        const unsigned uploads = rig.drive.uploads, downloads = rig.drive.downloads;
        const uint32_t before = rig.drive.find(0x1402, 1).raw;
        const E::KeptPdoIdentifiers list = kept;
        fixture.command(line);
        char timestamp[56] = {};
        if (message) {
            for (unsigned i = 0; i < 300 && rig.commissioning.preparationStatus(); ++i)
                fixture.turn();
            CHECK(!rig.commissioning.preparationStatus());
            std::snprintf(timestamp, sizeof timestamp, "\"completed_us\":\"%llu\"",
                          static_cast<unsigned long long>(rig.now));
        }
        fixture.drain(3000);
        fixture.record(id, outcome, true);
        if (message) {
            fixture.record(id, timestamp, true);
            fixture.record(id, "\"confirmed_step\":0,\"failed_step\":0,\"effects_possible\":false", true);
            fixture.record(id, message, true);
            CHECK(rig.drive.uploads == uploads + E::ProbeCommissioning::RPDO_LIVE_READS &&
                  rig.drive.downloads == downloads && rig.drive.find(0x1402, 1).raw == before);
            CHECK(!rig.commissioning.preparationStatus().isOk() && !rig.commissioning.active());
            CHECK(kept.count == list.count && !std::memcmp(kept.entries, list.entries, sizeof kept.entries));
        }
        CHECK(rig.commissioning.release());
        CHECK(fixture.app.select(rig.commissioning.target()));
        fixture.release(id);
        ++id;
    };
    configure(0x270, "\"outcome\":\"RPDO_PREPARATION_FAILED\"", "already in use");
    configure(0x275, "\"outcome\":\"RPDO_PREPARATION_FAILED\"", "already in use");
    // TPDO4's 29-bit word leaves the 11-bit identifier 0x260 free. The list now holds this node's live
    // identifiers that differ from their EDS defaults, and the new one.
    configure(0x260, "\"outcome\":\"RPDO_READBACK_MATCHED\"", nullptr);
    CHECK(rig.drive.find(0x1402, 1).raw == 0x260);
    CHECK(kept.count == 3);
    bool rpdo2 = false, tpdo3 = false, rpdo3 = false;
    for (unsigned i = 0; i < kept.count; ++i) {
        const E::KeptPdoIdentifiers::Entry& e = kept.entries[i];
        CHECK(e.node == 1);
        rpdo2 = rpdo2 || (e.number == 2 && !e.transmit && e.cobId == 0x270);
        tpdo3 = tpdo3 || (e.number == 3 && e.transmit && e.cobId == 0x275);
        rpdo3 = rpdo3 || (e.number == 3 && !e.transmit && e.cobId == 0x260);
    }
    CHECK(rpdo2 && tpdo3 && rpdo3);
    // Bit 11 set and bit 29 clear: no 11-bit identifier, so nothing is written.
    rig.drive.find(0x1803, 1).raw = 0x80000c81u;
    configure(0x261, "\"outcome\":\"RPDO_PREPARATION_FAILED\"", "bits 11..28 set");
    CHECK(rig.commissioning.preparationStatus().isOk()); // Released.
}
void unplacedHelpersRefuseCleanly() {
    ConsoleFixture fixture(false);
    const unsigned sent = fixture.rig.wire.sentCount;
    const uint32_t axis = fixture.rig.current.channel.binding.logicalAxisId;
    char line[64];
    fixture.command("@801 persistence save parameters");
    fixture.drain();
    std::snprintf(line, sizeof line, "@802 mode %lu 3", static_cast<unsigned long>(axis));
    fixture.command(line);
    fixture.drain();
    std::snprintf(line, sizeof line, "@803 enable %lu", static_cast<unsigned long>(axis));
    fixture.command(line);
    fixture.drain();
    std::snprintf(line, sizeof line, "@804 motor-release %lu", static_cast<unsigned long>(axis));
    fixture.command(line);
    fixture.drain();
    fixture.record(801, "\"ok\":false");
    fixture.record(801, "exact_externally_reviewed_plan_prerequisites_and_handoff_guard_required");
    for (uint32_t id = 802; id <= 804; ++id) {
        fixture.record(id, "\"ok\":false");
        fixture.record(id, "axis_id_of_an_attached_axis_required");
    }
    CHECK(!std::strstr(fixture.bytes.output, "\"type\":\"terminal\"")); // Never admitted.
    CHECK(fixture.rig.wire.sentCount == sent);
}
// ProbeMotion and an in-place configuration step (bench image N, prompt 61 R2 step 3). The commissioning helper and
// the motion share one live target, as SelectedAxis and the S2 BenchAxis do; `rpdo configure` moves it and, in place
// on the same reservation, the session to the next configuration epoch.
constexpr uint8_t ACTION_STATE =
    uint8_t((1u << unsigned(L::StateBlock::ERRORS)) | (1u << unsigned(L::StateBlock::MONITORS)) |
            (1u << unsigned(L::StateBlock::STATUS)) | (1u << unsigned(L::StateBlock::FEEDBACK)));
const char* const RPDO_LINE =
    "rpdo configure 4 cobid=0x501 event=1000 fixture=1 firmware=2 procedure=3 authorization=4 5000";
bool finished(M::ActionState state) {
    return state == M::ActionState::SUCCEEDED || state == M::ActionState::FAILED;
}
unsigned downloadsOf(const Rig& rig, unsigned first, uint16_t index) {
    unsigned count = 0;
    for (unsigned i = first; i < rig.wire.sentCount; ++i) {
        const M::Frame& f = rig.wire.sent[i];
        count += f.id == 0x601 && f.data[0] != 0x40 && f.data[0] != 0x80 &&
                 uint16_t(f.data[1] | (uint16_t(f.data[2]) << 8)) == index;
    }
    return count;
}
L::ActionOptions actionPolicy() {
    L::ActionOptions policy;
    policy.service = options();
    policy.service.identityWidths = L::IdentityWidths::DECLARED_U16;
    policy.service.countWidths = L::CountWidths::DECLARED_U8;
    policy.observationIntervalUs = 1000;
    policy.maximumAgeUs = 10000000; // This fake's named report stays current.
    policy.commandIntervalUs = L::ENABLE_WORD_INTERVAL_US;
    return policy;
}
E::StopPolicy stopPolicy(uint64_t now) {
    E::StopPolicy policy;
    policy.options.service = options();
    policy.options.observationIntervalUs = 1000;
    policy.options.maximumAgeUs = 60000;
    policy.deadlineUs = policy.bestEffortDeadlineUs = now + DEADLINE;
    return policy;
}
struct MotionFixture : ConsoleFixture {
    M::AxisConfig axis;
    M::AxisReference reference;
    E::ProbeMotion motion;
    // attached false: only explicit motion.service calls progress the helper, so a test can place a boot-up or a
    // second step before it looks. The helper has seen its reservation current once either way.
    explicit MotionFixture(bool attached = true)
        : motion(app, rig.owner, rig.session, rig.current, axis, reference) {
        axis.binding = rig.current.channel.binding;
        CHECK(rig.session.close()); // An image registers its session with the application.
        CHECK(app.openAxis(rig.session, rig.current, L::SettingsModel::CL86_C, rig.now) == &rig.session);
        CHECK(motion.current() && motion.service(rig.now));
        if (attached)
            CHECK(console.attachMotion(motion));
        serviceApp = true;
        rig.wire.motion = &motion;
        rig.drive.followWords = true;
    }
    void settle() {
        for (unsigned i = 0; i < 60000 && !(motion.retained() && finished(motion.normalResult().state)); ++i)
            turn();
        CHECK(motion.retained() && finished(motion.normalResult().state));
        drain();
    }
    // A named report on the live target: identity, then the state a regular action judges.
    void report(L::ReadContext& identityRead, L::IdentityObservation& identity, L::ReadContext& state) {
        L::ReadOptions declared = options();
        declared.identityWidths = L::IdentityWidths::DECLARED_U16;
        declared.countWidths = L::CountWidths::DECLARED_U8;
        const uint64_t cutoff = rig.now + DEADLINE;
        uint32_t operation = rig.session.beginOperation(cutoff, rig.now);
        CHECK(operation && L::prepareIdentity(identityRead, rig.current, operation, rig.now, cutoff, options()));
        rig.acquire(identityRead);
        CHECK(L::getIdentity(identityRead, rig.current, rig.now, AGE, identity));
        operation = rig.session.beginOperation(cutoff, rig.now);
        CHECK(operation &&
              L::prepareState(state, rig.current, operation, rig.now, cutoff, declared, ACTION_STATE));
        rig.acquire(state);
    }
    void configureRpdo(uint32_t id) {
        char line[160];
        std::snprintf(line, sizeof line, "@%lu %s", static_cast<unsigned long>(id), RPDO_LINE);
        command(line);
        drain(3000);
        record(id, "\"outcome\":\"RPDO_READBACK_MATCHED\"", true);
    }
    void refusedOnOldEpoch(const M::Binding& old) {
        const unsigned sent = rig.wire.sentCount;
        CHECK(!motion.current() && M::sameBinding(axis.binding, old));
        const M::Status status = motion.requestModeSelect(1, rig.now, rig.now + DEADLINE);
        CHECK(!status && status.detail == int32_t(M::ActionError::TARGET));
        CHECK(rig.wire.sentCount == sent && !motion.retained());
    }
};
// After the setting, mode and enable are admitted again, on fresh reads only: a report named on the old epoch is
// forgotten, and naming it again does not carry it across. The witness is withdrawn; units and origins stay.
void motionFollowsRpdoConfigurationStep() {
    MotionFixture f;
    Rig& rig = f.rig;
    rig.drive.find(0x6041).raw = 0x8050; // A released report (2100 bit 4): a mode select may write 6060.
    rig.drive.find(0x2100).raw = L::MONITOR_RELEASED | L::MONITOR_POSITION_COMPLETE;
    rig.drive.find(0x6061).raw = 3; // Profile velocity: selecting mode 1 needs one 6060 write.
    const M::Binding old = rig.session.binding();
    L::ReadContext oldIdentityRead, oldState;
    L::IdentityObservation oldIdentity;
    f.report(oldIdentityRead, oldIdentity, oldState);
    CHECK(f.motion.setActionPrerequisites(oldState, oldIdentity, nullptr, actionPolicy()));
    f.axis.originKnown = true;
    f.axis.originNative = 1234;
    f.reference.binding = old;
    f.reference.referenceGeneration = f.axis.referenceGeneration;
    f.reference.idle = f.reference.stationary = f.reference.nativeKnown = true;
    const unsigned beforeSetting = rig.wire.sentCount;
    f.configureRpdo(782);
    CHECK(downloadsOf(rig, beforeSetting, 0x6040) == 0 && downloadsOf(rig, beforeSetting, 0x6060) == 0);
    M::Binding next = old;
    ++next.configurationGeneration;
    CHECK(M::sameBinding(rig.session.binding(), next) && M::sameBinding(rig.current.channel.binding, next));
    CHECK(f.motion.current());
    CHECK(M::sameBinding(f.axis.binding, next) && f.axis.originKnown && f.axis.originNative == 1234);
    CHECK(!f.reference.nativeKnown && !f.reference.binding.logicalAxisId);
    CHECK(f.app.selected() && M::sameBinding(f.app.selected()->channel.binding, next));
    CHECK(!f.motion.actionReportNamed());
    const unsigned sent = rig.wire.sentCount;
    const M::Status missing = f.motion.requestModeSelect(1, rig.now, rig.now + DEADLINE);
    CHECK(!missing && missing.detail == int32_t(M::ActionError::STATE));
    CHECK(f.motion.setActionPrerequisites(oldState, oldIdentity, nullptr, actionPolicy()));
    CHECK(!f.motion.requestModeSelect(1, rig.now, rig.now + DEADLINE));
    CHECK(rig.wire.sentCount == sent && !f.motion.retained());
    f.motion.forgetPrerequisites();
    const unsigned uploads = rig.drive.uploads;
    f.command("@783 mode 101 1");
    f.settle();
    f.record(783, "\"result\":\"accepted\"");
    CHECK(f.motion.normalResult().kind == E::MotionKind::MODE_SELECT &&
          f.motion.normalResult().state == M::ActionState::SUCCEEDED);
    CHECK(rig.drive.uploads > uploads);
    CHECK(downloadsOf(rig, sent, 0x6060) == 1 && rig.drive.find(0x6061).raw == 1);
    CHECK(f.motion.releaseNormal());
    rig.drive.find(0x6041).raw = 0x8037; // The power-up report: the measured enable, words 6, 7 and 15.
    rig.drive.find(0x2100).raw = L::MONITOR_POSITION_COMPLETE;
    f.command("@784 enable 101");
    f.settle();
    f.record(784, "\"result\":\"accepted\"");
    CHECK(f.motion.normalResult().kind == E::MotionKind::ENABLE &&
          f.motion.normalResult().state == M::ActionState::SUCCEEDED);
}
// The reads a test names as stop state; ProbeMotion keeps the reference, so they outlive every later stop request.
struct StopReads {
    L::ReadContext identityRead, state;
    L::IdentityObservation identity;
};
// An enabled axis across the setting: the terminal enable stays retained and frozen through the follow and the
// setting writes no controlword or mode. Returns the first frame index after the enable.
unsigned enableThenConfigure(MotionFixture& f, uint32_t enable, uint32_t setting, StopReads& reads,
                             E::MotionResult& enabled) {
    Rig& rig = f.rig;
    char line[32];
    std::snprintf(line, sizeof line, "@%lu enable 101", static_cast<unsigned long>(enable));
    f.command(line);
    f.settle();
    CHECK(f.motion.normalResult().kind == E::MotionKind::ENABLE &&
          f.motion.normalResult().state == M::ActionState::SUCCEEDED);
    enabled = f.motion.normalResult();
    f.report(reads.identityRead, reads.identity, reads.state);
    CHECK(f.motion.setStopPrerequisites(reads.state, stopPolicy(rig.now)));
    const unsigned first = rig.wire.sentCount;
    f.configureRpdo(setting);
    CHECK(f.motion.current());
    const E::MotionResult& kept = f.motion.normalResult();
    CHECK(kept.id == enabled.id && kept.kind == enabled.kind && kept.nativeOperation == enabled.nativeOperation &&
          kept.state == enabled.state && kept.outcome == enabled.outcome && kept.execution == enabled.execution &&
          kept.completion == enabled.completion && kept.uncertain == enabled.uncertain &&
          kept.completedUs == enabled.completedUs);
    CHECK(downloadsOf(rig, first, 0x6040) == 0 && downloadsOf(rig, first, 0x6060) == 0);
    return first;
}
// Bench image N: the release that `mode` and `motor-release` were refused for. It is admitted on fresh reads after
// the follow and writes the one shutdown word.
void enabledAxisReleasesAfterRpdoConfiguration() {
    StopReads reads; // Declared first: the motion names it until the fixture is gone.
    MotionFixture f;
    Rig& rig = f.rig;
    E::MotionResult enabled;
    const unsigned first = enableThenConfigure(f, 790, 791, reads, enabled);
    CHECK(f.motion.releaseNormal());
    f.command("@792 motor-release 101");
    f.settle();
    f.record(792, "\"result\":\"accepted\"");
    CHECK(f.motion.normalResult().kind == E::MotionKind::RELEASE &&
          f.motion.normalResult().state == M::ActionState::SUCCEEDED);
    CHECK(downloadsOf(rig, first, 0x6040) == 1 && rig.drive.find(0x6040).raw == 6 &&
          (rig.drive.find(0x2100).raw & L::MONITOR_RELEASED));
}
// The armed stop keeps its old-epoch state, as after followCoordinates. The session's in-place follow dropped its
// acknowledged controlword history (AxisSession::followHostConfiguration), since an RPDO on 6040 can now change the
// word outside it: a normal stop has no sequenced predecessor and is refused unsent, and the fast stop sends its
// best-effort 000B, which no reply can confirm.
void enabledAxisKeepsFastStopAfterRpdoConfiguration() {
    StopReads reads; // Declared first: the motion names it until the fixture is gone.
    MotionFixture f;
    Rig& rig = f.rig;
    E::MotionResult enabled;
    const unsigned first = enableThenConfigure(f, 795, 796, reads, enabled);
    const unsigned before = rig.wire.sentCount;
    CHECK(!f.motion.requestStop(L::StopKind::HALT, rig.now, rig.now + DEADLINE));
    CHECK(rig.wire.sentCount == before && !f.motion.stopRetained(L::StopKind::HALT));
    CHECK(f.motion.requestStop(L::StopKind::QUICK_STOP, rig.now, rig.now + DEADLINE));
    for (unsigned i = 0; i < 60000 && !finished(f.motion.stopResult(L::StopKind::QUICK_STOP)->result.state); ++i)
        f.turn();
    const E::MotionStopResult& stop = *f.motion.stopResult(L::StopKind::QUICK_STOP);
    CHECK(finished(stop.result.state) && stop.result.uncertain);
    CHECK(downloadsOf(rig, first, 0x6040) == 1 && rig.drive.find(0x6040).raw == 0x000b);
    CHECK(f.motion.normalResult().id == enabled.id); // The frozen enable result is still the retained one.
}
// A boot-up ends the reservation the helper followed on. Even after the application moves the target to the new node
// epoch and opens the session again on the next configuration epoch, the helper does not follow.
void bootupIsNotFollowed() {
    MotionFixture f(false);
    Rig& rig = f.rig;
    const M::Binding old = rig.session.binding();
    f.configureRpdo(801);
    M::Frame boot = OwnerRig::frame(0x701, 1);
    rig.wire.push(boot, rig.now + 1);
    rig.tick();
    const M::Generation configured = rig.current.nodeGeneration;
    rig.current.nodeGeneration = rig.services.node(0)->route.generation;
    CHECK(rig.current.nodeGeneration != configured);
    CHECK(f.motion.service(rig.now));
    f.refusedOnOldEpoch(old);
    CHECK(rig.session.close());
    M::Frame preop = OwnerRig::frame(0x701, 1);
    preop.data[0] = 127;
    rig.wire.push(preop, rig.now + 1);
    rig.tick();
    L::ReadContext marker;
    CHECK(L::prepareProbe(marker, rig.current, 1, rig.now, rig.now + DEADLINE, options()));
    L::PreparedRead work;
    CHECK(L::nextRead(marker, rig.now, work) && work.ready);
    work.transfer.allowSegmentedUpload = false;
    O::RequestId drain;
    CHECK(rig.owner.admitDrainMarker(work.transfer, rig.now, drain) == O::BusAdmission::ACCEPTED);
    for (unsigned i = 0; i < 20 && !rig.owner.result(drain); ++i)
        rig.tick();
    CHECK(rig.owner.result(drain) && rig.owner.release(drain) && !rig.services.unresolved(0));
    CHECK(f.app.openAxis(rig.session, rig.current, L::SettingsModel::CL86_C, rig.now) == &rig.session);
    M::Binding next = old;
    ++next.configurationGeneration;
    CHECK(M::sameBinding(rig.session.binding(), next));
    rig.tick();
    CHECK(f.motion.service(rig.now));
    f.refusedOnOldEpoch(old);
}
// Exactly one in-place step on the reservation the helper last saw current is followed; two steps, a live target
// on another binding, or a session reopened on the next epoch (a settings write's follow, whose values may change
// the coordinates) are not.
enum class Step { ONE, TWO, OTHER_TARGET, REOPENED };
void followsOnlyOneInPlaceStep(Step step) {
    MotionFixture f(false);
    Rig& rig = f.rig;
    const M::Binding old = rig.session.binding();
    M::Binding next = old;
    ++next.configurationGeneration;
    if (step == Step::REOPENED) {
        CHECK(rig.owner.advanceConfiguration(rig.session.sequence(), next, rig.now));
        rig.current.channel.binding = next;
        CHECK(rig.session.close());
        CHECK(f.app.openAxis(rig.session, rig.current, L::SettingsModel::CL86_C, rig.now) == &rig.session);
    } else {
        CHECK(rig.session.followHostConfiguration(next, rig.now));
        rig.current.channel.binding = next;
    }
    if (step == Step::TWO) {
        ++next.configurationGeneration;
        CHECK(rig.session.followHostConfiguration(next, rig.now));
        rig.current.channel.binding = next;
    } else if (step == Step::OTHER_TARGET) {
        ++rig.current.channel.binding.bindingGeneration;
    }
    rig.tick();
    const unsigned sent = rig.wire.sentCount;
    CHECK(f.motion.service(rig.now) && rig.wire.sentCount == sent);
    if (step != Step::ONE)
        return f.refusedOnOldEpoch(old);
    CHECK(f.motion.current() && M::sameBinding(f.axis.binding, next));
    CHECK(f.app.selected() && M::sameBinding(f.app.selected()->channel.binding, next));
}
int main() {
    supervisedHeartbeatRepeatsOnlyUnsentOriginal(false);
    supervisedHeartbeatRepeatsOnlyUnsentOriginal(true);
    unplacedHelpersRefuseCleanly();
    invalidPreparedKindAndIdentityDoNotAdmitWork();
    heartbeatActualHandoffConfirmationAndFollow();
    lostHeartbeatReplyRetainsOneAttempt();
    saveAndFactoryKeepDistinctLiteralAndKnowledge();
    pdoTimerRoundTripKeepsSampleQualificationSeparate();
    missingConfirmationPermissionLeavesNoOrphan();
    controllerRetirementPrecedesConfirmation();
    lostSaveReplyCannotBeReplayed();
    pdoPartialMapAbortKeepsUnsignedNativeEvidence();
    bootAfterPossibleSavePreservesNativeFailure();
    consolePreparedFamiliesRetainSuccessAndUncertainty();
    staleConsoleNodeEpochCannotStartCurrentPreparedWork();
    oldConsoleCancelAndReleaseCannotTouchReplacement();
    consoleSavePreparesItsOwnContext();
    consoleSaveFailuresAreNotRepeated();
    restoreBackupGuard();
    consoleNodeSetting();
    switchedNodeConfirmation(NodeWriteCase::STORED);
    switchedNodeConfirmation(NodeWriteCase::MISMATCH);
    switchedNodeConfirmation(NodeWriteCase::ABORTED);
    switchedNodeConfirmation(NodeWriteCase::LOST);
    switchedNodeConfirmation(NodeWriteCase::REPLACED);
    switchedNodeConfirmation(NodeWriteCase::LAST_EXPIRED);
    consoleRpdo();
    consoleRpdoShutdownTrial(true, false);
    consoleRpdoShutdownTrial(false, false);
    consoleRpdoShutdownTrial(true, true);
    for (const auto mode : {ClockTrial::SUCCESS, ClockTrial::LOST_SYNC, ClockTrial::RETIRED_RPDO, ClockTrial::FAILED_RPDO,
                            ClockTrial::READ_ABORT, ClockTrial::DISARM})
        consoleRpdoShutdownTrial(false, false, mode);
    consoleRpdoTargetTrial();
    consoleRpdoTargetInspection();
    rpdoSendAfterBootupIsRefused();
    rpdoTrialNeedsNoPendingStart();
    trialWaitsForOutstandingControllerFrame();
    rpdoQueuedTrial();
    rpdoOversizedPeerList();
    rpdoExpiredDuringSweep();
    rpdoChangedIdFailure();
    rpdoCollisionCheckKeepsEarlierSettings();
    rpdoReplacedHelperKeepsIdentifiers();
    rpdoLiveIdentifiersAreDeclared();
    followsOnlyOneInPlaceStep(Step::ONE);
    followsOnlyOneInPlaceStep(Step::TWO);
    followsOnlyOneInPlaceStep(Step::OTHER_TARGET);
    followsOnlyOneInPlaceStep(Step::REOPENED);
    bootupIsNotFollowed();
    motionFollowsRpdoConfigurationStep();
    enabledAxisReleasesAfterRpdoConfiguration();
    enabledAxisKeepsFastStopAfterRpdoConfiguration();
    std::printf("probe_commissioning_app: %u checks passed (HOST_FAKE only)\n", checks);
}
