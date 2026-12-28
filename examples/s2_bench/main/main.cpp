// SPDX-License-Identifier: MIT
// Finite board bring-up on OPTAK_FGI_2025. No motor command or startup CAN request.
#include "BenchConsole.h"
#include "BenchHeap.h"
#include "BenchRoute.h"
#include "CommunicationBench.h"
#include "ConsoleBaud.h"
#include "DiscoveryBench.h"
#include "EspProbeMain.h"
#include "EspCanRuntime.h"
#include "EspProbePlatform.h"
#include "EspRecordStore.h"
#include "EspApplicationStore.h"
#include "EspTransceiverPin.h"
#include "FirmwareProbe.h"
#include "IdfTwaiDriver.h"
#include "PdoCommand.h"
#include "PdoExperiment.h"
#include "PdoWatch.h"
#include "RawEvidence.h"
#include "ReadRefusalText.h"
#include "SilentCapture.h"
#include "Soak.h"
#include "LinkWatch.h"
#include "MixedFrames.h"
#include "PassMeter.h"
#include "driver/gpio.h"
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "sdkconfig.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <new>
#include <type_traits>

#if !CONFIG_IDF_TARGET_ESP32S2
#error "This fixture is the user's ESP32-S2 board"
#endif

namespace E = MotorControlCANExample;
namespace O = MotorControlCANOwner;
namespace C = MotorControlCAN::CANOPEN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace {
template <size_t N, size_t M> void label(char (&output)[N], const char (&value)[M]) {
    static_assert(M <= N, "Bench metadata must fit without truncation");
    std::memcpy(output, value, M);
}
// A truncated line is failed evidence, never a plausible shortened observation.
void formatLine(char* output, size_t capacity, const char* pattern, ...) {
    va_list arguments;
    va_start(arguments, pattern);
    const int count = std::vsnprintf(output, capacity, pattern, arguments);
    va_end(arguments);
    if (count < 0 || size_t(count) >= capacity) {
        static const char failure[] = "OUTPUT_FORMAT_ERROR; evidence incomplete\n";
        if (capacity >= sizeof failure)
            std::memcpy(output, failure, sizeof failure);
        else if (capacity)
            output[0] = 0;
    }
}

// Output is copied once into the ordinary bounded platform queue; CAN service never
// waits for serial output. A one-shot response that does not fit waits here, and no
// further command is taken until it has gone, so a response is not silently lost.
// Includes both bindings' maximum-width decimal timeout fields in PONG.
DRAM_ATTR char retainedResponse[E::ProbePlatform::OUTPUT_CAPACITY];
// Prompt 55's unplug check window (`U`), host policy: the user's 10 s unplug fits it with room to replug.
const uint32_t UNPLUG_WATCH_SECONDS = 120;
size_t retainedSize = 0;
uint32_t benchDiscards = 0;
uint32_t bindingTimeout(E::FirmwareProbe& firmware, uint8_t slot) {
    MotorControlCAN::TimingPolicy policy;
    const C::SdoChannel* channel = firmware.services().channel(slot);
    if (channel)
        firmware.owner().timing(channel->binding, policy);
    return policy.responseTimeoutUs;
}
bool written(E::FirmwareProbe& firmware, const char* text, size_t size) {
    return firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(text), size);
}
void line(E::FirmwareProbe& firmware, const char* text) {
    const size_t size = std::strlen(text);
    if (!retainedSize && written(firmware, text, size))
        return;
    if (!retainedSize && size < sizeof retainedResponse) {
        std::memcpy(retainedResponse, text, size);
        retainedSize = size;
    } else if (benchDiscards != UINT32_MAX) {
        ++benchDiscards;
    }
}
void flushResponse(E::FirmwareProbe& firmware) {
    if (retainedSize && written(firmware, retainedResponse, retainedSize))
        retainedSize = 0;
}
// The one path to GPIO18, the TJA1051 S input (high = transmitter off, receiver kept): boot, `c`,
// a progression failure and the capture all request its level here, so this one variable holds
// the last request. A request is what the GPIO driver accepted, never a measured pin or bus.
const int SILENT_GPIO = 18;
// The fixture's bitrate: the one controller configuration `c` applies, and the D line's interface fact.
const uint32_t BENCH_BITRATE = 1000000;
E::TransceiverState silentLevel = E::TransceiverState::NOT_CONTROLLED;
bool driveSilent(void*, int gpio, bool high) {
    const E::SilentPin pin = E::espSilentPin();
    const bool accepted = pin.drive(pin.context, gpio, high);
    silentLevel = !accepted ? E::TransceiverState::FAILED
                  : high    ? E::TransceiverState::SILENT_REQUESTED
                            : E::TransceiverState::NORMAL_REQUESTED;
    return accepted;
}
// Legacy raw/commissioning recipes carry measured physical fixture slot assumptions.
bool ensureRoute(E::FirmwareProbe& firmware, unsigned node, bool& configured, uint64_t now) {
    const unsigned slot = unsigned(firmware.nodes().slotFor(node));
    configured = node && slot == node - 1 && firmware.nodes().controlled(slot) && firmware.nodes().ensure(slot, now);
    return configured;
}
bool ensureFixtureRoutes(E::FirmwareProbe& firmware, bool (&configured)[E::BENCH_NODES], uint64_t now) {
    for (unsigned node = 1; node <= E::BENCH_NODES; ++node)
        if (!ensureRoute(firmware, node, configured[node - 1], now))
            return false;
    return true;
}
// Mutually exclusive large records share one reserved block (the heap plan below).
E::BenchArena benchArena;
// The sole task builds one reviewed experiment per admission, and the collector it goes to copies the plan
// before returning. The plan lives past that collector in the record arena, whose block is sized by the largest
// record (static_asserts below), instead of 1,016 bytes of static DRAM. A null result refuses the line before
// anything is sent.
template <class Plan> Plan* placePlan() {
    void* memory = benchArena.spare(sizeof(Plan), alignof(Plan));
    return memory ? new (memory) Plan() : nullptr;
}
static_assert(std::is_trivially_destructible<E::RawEvidencePlan>::value &&
                  std::is_trivially_destructible<E::PdoExperimentPlan>::value,
              "Changing the active temporary must not leave owned resources");
bool identity(E::FirmwareProbe& firmware, C::SdoClient& services, E::RawEvidence* raw, bool rawPlan,
              unsigned node, bool& configured, uint32_t id, uint64_t now, bool heartbeat = false,
              E::RawEvidenceInventory inventory = E::RawEvidenceInventory::IDENTITY_NETWORK,
              const E::PdoCommand* pdoCommand = nullptr,
              uint32_t pdoGrant = 0, E::AcquisitionRecord* typedRecord = nullptr) {
    // A raw plan needs the arena's raw collector; the typed plan runs through DeviceEvidence.
    if (!firmware.running() || firmware.evidence().record() || (rawPlan && !raw) ||
        (raw && raw->record()))
        return false;
    E::RawEvidencePlan* const placed = placePlan<E::RawEvidencePlan>();
    if (!placed || !ensureRoute(firmware, node, configured, now))
        return false;
    L::ReadTarget selected;
    selected.channel = *services.channel(node - 1);
    selected.nodeGeneration = services.node(node - 1)->route.generation;
    if (!firmware.app().select(selected))
        return false;
    E::RawEvidencePlan& plan = *placed;
    E::ReadExperiment& review = plan.review;
    review.plan.id = id;
    label(review.plan.fixtureId, "OPTAK-S2-20261102-two-CL86");
    label(review.plan.softwareRevision, MOTORCONTROLCAN_SOURCE_REVISION);
    label(review.plan.firmware, "unknown; exact binary hash in host record");
    label(review.plan.dialect, "raw; unresolved");
    label(review.plan.authorization, "user: upload, communicate and check both drives");
    label(review.plan.observations,
          "retain exact upload bytes/errors; no inferred motion or harmless-read qualification");
    review.plan.target = selected;
    review.plan.kind = L::ReadKind::IDENTITY;
    review.plan.deadlineUs = now + 5000000;
    // RawEvidence checks an exact reviewed plan. The typed identity service uses its binding.
    review.plan.options.responseTimeoutUs =
        rawPlan ? 250000 : bindingTimeout(firmware, uint8_t(node - 1));
    // Both bench specimens answer 1009 and 100A in one byte (packet 4). Nothing detects this.
    review.plan.options.identityWidths = L::IdentityWidths::MEASURED_U8;
    label(review.sourceReview, "EDS 1000/1009/100A/1018:0..3/2000/2001; Q20 remains open");
    label(review.independentReview, "bench_independent; retained review in board evidence report");
    label(review.fixtureReview, "hardware_bench; S2 TX17 RX16 S18; nodes1/2 1Mbit");
    label(review.independentControl,
          "No actuation writes; user reports bolted free shafts; no firmware stop claim");
    label(review.failurePlan,
          "One finite attempt; terminate on first failure; retain raw evidence; no retry");
    label(review.reconciliation,
          "Inspect retained outcome; unresolved SDO stays inhibited; no reset/replay");
    if (rawPlan) {
        label(review.sourceReview,
              "EDS identity/1800/1A00/6041/6061; actual width retained; Q01/Q17/Q20 open");
        label(review.independentControl,
              "User confirms drive power cutoff and bolted free shafts; no motion writes");
        plan.slot = node - 1;
        const bool motionReadiness = inventory == E::RawEvidenceInventory::MOTION_READINESS;
        const bool persistence = inventory == E::RawEvidenceInventory::PERSISTENCE_READ;
        plan.inventory = inventory;
        plan.firstAuthorizationId = motionReadiness ? 4000 : heartbeat ? 2000 : 1000;
        plan.includeState = plan.includeNetwork = !heartbeat && inventory == E::RawEvidenceInventory::IDENTITY_NETWORK;
        plan.enableHeartbeat = heartbeat;
        if (persistence) {
            label(review.sourceReview, "EDS 2300:00 U16 RW; EN86/ZH86 p18; Q20 effects unknown");
            label(review.plan.observations, "One raw 2300 upload only; no save or flash completion claim");
        } else if (motionReadiness) {
            label(review.plan.authorization,
                  "user: finite motion-readiness reads; no motor action");
            label(review.sourceReview,
                  "EDS motion/feedback/DI; EN86 p11/16-19; Q20 raw unknown effects");
            label(review.plan.observations, "Thirty raw uploads; retain widths/config/input state; "
                                            "no motion or scale inference");
        } else if (heartbeat) {
            label(review.plan.authorization,
                  "user: NMT, heartbeat evidence and limited TPDO experiment");
            label(review.sourceReview,
                  "EDS1017 U16 RW; CANopen heartbeat ms; exact0->1000 experiment");
        } else if (pdoCommand) {
            // The supplied PDO floor shares the channel history with every fixed raw inventory;
            // reserveRawExperimentIds raises it above grants retained from other producers.
            const bool write = pdoCommand->kind == E::PdoCommandKind::WRITE;
            plan.inventory =
                write ? E::RawEvidenceInventory::PDO_COMM_WRITE : E::RawEvidenceInventory::PDO_RECORD;
            plan.firstAuthorizationId = pdoGrant;
            plan.includeState = plan.includeNetwork = false;
            plan.pdo.transmit = pdoCommand->transmit;
            plan.pdo.set = pdoCommand->set;
            plan.pdo.subindex = pdoCommand->subindex;
            plan.pdo.baseline = pdoCommand->baseline;
            plan.pdo.value = pdoCommand->value;
            label(review.plan.authorization, "user 2026-11-06: PDO stream tests, start/stop, timings");
            if (write) {
                label(review.sourceReview,
                      "EDS1800..1803 RW; exact read, one write, readback; units/effects measured");
                label(review.plan.observations,
                      "Exact baseline, one write, exact readback; abort kept; no sample, unit or "
                      "effect claim");
            } else {
                label(review.sourceReview,
                      "EDS1400..1403/1600..1603/1800..1803/1A00..1A03; raw widths; Q17 open");
                label(review.plan.observations,
                      "Nine raw uploads of one PDO set; map and timing as read, unqualified");
            }
        }
        const uint32_t count = persistence ? 1
                               : motionReadiness ? 30
                               : pdoCommand ? (pdoCommand->kind == E::PdoCommandKind::WRITE ? 3 : 9)
                               : heartbeat ? 3 : 26;
        uint32_t operation = id - 1;
        if (!E::reserveRawExperimentIds(services, node, operation, plan.firstAuthorizationId, count))
            return false;
        plan.review.plan.id = operation;
        return raw->begin(plan, now) == E::EvidenceAdmission::ACCEPTED;
    }
    return firmware.evidence().bindRecordStorage(typedRecord) &&
           firmware.evidence().requestExperiment(review, now) == E::EvidenceAdmission::ACCEPTED;
}

// Emit one complete retained record line per turn. No diagnostic queue is
// drained here: DeviceEvidence already copied the sole owner's observations.
void trafficLine(char* out, size_t size, const E::EvidenceTraffic& t, const char* label) {
    formatLine(out, size,
               "%s k=%u p=%llu id=%lx ext=%u rtr=%u dlc=%u data=%02x%02x%02x%02x%02x%02x%02x%02x "
               "ok=%u exact=%u t=%llu bounds=%u lo=%llu hi=%llu epoch=%lu",
               label, unsigned(t.kind), static_cast<unsigned long long>(t.processedUs),
               static_cast<unsigned long>(t.frame.id), unsigned(t.frame.extended),
               unsigned(t.frame.rtr), unsigned(t.frame.dlc), unsigned(t.frame.data[0]),
               unsigned(t.frame.data[1]), unsigned(t.frame.data[2]), unsigned(t.frame.data[3]),
               unsigned(t.frame.data[4]), unsigned(t.frame.data[5]), unsigned(t.frame.data[6]),
               unsigned(t.frame.data[7]), unsigned(t.accepted), unsigned(t.receivedTimeKnown),
               static_cast<unsigned long long>(t.receivedUs), unsigned(t.receiveBoundsKnown),
               static_cast<unsigned long long>(t.receivedEarliestUs),
               static_cast<unsigned long long>(t.receivedLatestUs),
               static_cast<unsigned long>(t.controllerEpoch));
    const size_t used = std::strlen(out);
    // Only the fields this kind defines: a default state is not an observed one.
    if (t.kind == E::DiagnosticKind::CONTROLLER)
        formatLine(out + used, size - used, " ctrl=%u\n", unsigned(t.controller));
    else if (t.kind == E::DiagnosticKind::RECOVERY)
        formatLine(out + used, size - used, " rec=%u causes=%x\n", unsigned(t.recovery),
                   unsigned(t.recoveryCauses));
    else if (t.kind == E::DiagnosticKind::RESYNC)
        formatLine(out + used, size - used, " rs=%u ch=%u\n", unsigned(t.resync), unsigned(t.channel));
    else if (t.kind == E::DiagnosticKind::LISTENER)
        formatLine(out + used, size - used, " nl=%u\n", unsigned(t.noListener));
    else if (t.kind == E::DiagnosticKind::TX || t.kind == E::DiagnosticKind::TX_REPORT ||
             t.kind == E::DiagnosticKind::TX_EXPIRED)
        formatLine(out + used, size - used, " txk=%u txr=%lu txf=%lu\n", unsigned(t.txId.kind),
                   static_cast<unsigned long>(t.txId.kind == O::TransportTxId::Kind::SYNC
                                                     ? t.txId.sync.generation
                                                     : t.txId.kind == O::TransportTxId::Kind::NMT
                                                  ? t.txId.nmt.generation
                                                  : t.txId.sdo.request.generation),
                   static_cast<unsigned long>(t.txId.sdo.frame));
    else
        formatLine(out + used, size - used, "\n");
}
// Every stage the terminal can name: owner request, reservation epoch, local closure and
// the progress of its frame (st bits: adapter admitted, controller accepted, queued,
// possible TX, confirmed TX, acknowledged, uncertain, cleanup queued).
void resultLine(char* out, size_t size, const O::Completion& done) {
    const C::SdoCompletion& t = done.service;
    const unsigned stages =
        unsigned(done.adapterAdmitted) | unsigned(done.controllerAccepted) << 1 |
        unsigned(t.queued) << 2 | unsigned(t.transmissionPossible) << 3 |
        unsigned(t.transmissionConfirmed) << 4 | unsigned(t.protocolAcknowledged) << 5 |
        unsigned(t.effectUncertain) << 6 | unsigned(t.clientAbortQueued) << 7;
    formatLine(out, size,
               "RESULT op=%lu req=%lu oreq=%lu step=%lu object=%04x:%02x dir=%u outcome=%u ack=%u "
               "possible=%u uncertain=%u abort=%08lx cleanup=%u size=%u data=%02x%02x%02x%02x "
               "admitted=%llu completed=%llu ne=%lu reason=%u st=%02x\n",
               static_cast<unsigned long>(t.transfer.operation),
               static_cast<unsigned long>(t.transfer.request),
               static_cast<unsigned long>(done.id.generation),
               static_cast<unsigned long>(t.transfer.step), unsigned(t.transfer.index),
               unsigned(t.transfer.subindex), unsigned(t.transfer.direction), unsigned(t.outcome),
               unsigned(t.protocolAcknowledged), unsigned(t.effectPossible),
               unsigned(t.effectUncertain), static_cast<unsigned long>(t.abortCode),
               unsigned(t.clientAbortQueued), unsigned(t.size), unsigned(t.data[0]),
               unsigned(t.data[1]), unsigned(t.data[2]), unsigned(t.data[3]),
               static_cast<unsigned long long>(t.admittedUs),
               static_cast<unsigned long long>(t.completedUs),
               static_cast<unsigned long>(t.nodeGeneration), unsigned(done.reason), stages);
}
bool dumpNetwork(E::FirmwareProbe& firmware, C::SdoClient& services, unsigned& cursor) {
    char out[240] = {};
    if (cursor < 2) {
        const auto* n = services.node(cursor);
        C::ServiceEligibility eligibility;
        if (n && C::serviceEligibility(*n, firmware.owner().lastTimeUs(), eligibility)) {
            formatLine(out, sizeof out,
                       "NETWORK node=%u epoch=%lu state=%u qualified=%u producerKnown=%u ms=%u "
                       "pending=%u observed=%u expired=%u exact=%u bounds=%u lo=%llu hi=%llu "
                       "p=%llu dropped=%lu\n",
                       cursor + 1, static_cast<unsigned long>(n->route.generation),
                       unsigned(n->nmt), unsigned(eligibility.exactNmtKnown),
                       unsigned(n->producerKnown), unsigned(n->producerTimeMs),
                       unsigned(n->transitionPending), unsigned(n->transitionObserved),
                       unsigned(n->transitionExpired), unsigned(n->nmtTime.receivedTimeKnown),
                       unsigned(n->nmtTime.receiveBoundsKnown),
                       static_cast<unsigned long long>(n->nmtTime.receivedEarliestUs),
                       static_cast<unsigned long long>(n->nmtTime.receivedLatestUs),
                       static_cast<unsigned long long>(n->nmtTime.processedUs),
                       static_cast<unsigned long>(services.droppedNetworkObservations()));
        } else {
            formatLine(out, sizeof out, "NETWORK node=%u unconfigured\n", cursor + 1);
        }
        if (!written(firmware, out, std::strlen(out)))
            return true;
        ++cursor;
        return true;
    }
    // Hold one consumed observer copy until its complete line fits the output queue.
    static C::NetworkObservation observation;
    static bool pending = false;
    if (!pending && cursor < 10)
        pending = services.takeNetworkObservation(observation);
    if (!pending) {
        // A refused END keeps this listing open, so the record cannot end without it.
        static const char end[] =
            "END network; boot-up requires an actual observed00 frame; no inferred reset\n";
        return !written(firmware, end, sizeof end - 1);
    }
    const auto& t = observation.time;
    formatLine(out, sizeof out,
               "EVENT id=%lx dlc=%u data=%02x%02x%02x%02x%02x%02x%02x%02x disposition=%u "
               "decoded=%u kind=%u p=%llu exact=%u bounds=%u lo=%llu hi=%llu\n",
               static_cast<unsigned long>(observation.frame.id), unsigned(observation.frame.dlc),
               unsigned(observation.frame.data[0]), unsigned(observation.frame.data[1]),
               unsigned(observation.frame.data[2]), unsigned(observation.frame.data[3]),
               unsigned(observation.frame.data[4]), unsigned(observation.frame.data[5]),
               unsigned(observation.frame.data[6]), unsigned(observation.frame.data[7]),
               unsigned(observation.disposition), unsigned(observation.decoded),
               unsigned(observation.event.kind), static_cast<unsigned long long>(t.processedUs),
               unsigned(t.receivedTimeKnown), unsigned(t.receiveBoundsKnown),
               static_cast<unsigned long long>(t.receivedEarliestUs),
               static_cast<unsigned long long>(t.receivedLatestUs));
    if (firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(out), std::strlen(out))) {
        pending = false;
        ++cursor;
    }
    return true;
}
bool dump(E::FirmwareProbe& firmware, unsigned& cursor) {
    const E::AcquisitionRecord* r = firmware.evidence().record();
    if (!r || !r->terminal)
        return false;
    char out[256] = {};
    if (cursor == 0) {
        formatLine(out, sizeof out,
                   "EVIDENCE id=%lu node=%lu outcome=%u uncertain=%u lost=%u terminals=%u "
                   "traffic=%u gap=%llu%s\n",
                   static_cast<unsigned long>(r->plan.id),
                   static_cast<unsigned long>(r->plan.target.channel.binding.endpoint.address),
                   unsigned(r->read.outcome), unsigned(r->read.uncertain),
                   unsigned(r->evidenceLost), unsigned(r->terminalCount), unsigned(r->trafficCount),
                   static_cast<unsigned long long>(r->maxServiceGapUs),
                   E::ReadRefusalText(r->refusal).text);
    } else if (cursor <= r->terminalCount) {
        resultLine(out, sizeof out, r->terminals[cursor - 1]);
    } else if (cursor <= unsigned(r->terminalCount) + r->trafficCount) {
        const E::EvidenceTraffic& t = r->traffic[cursor - r->terminalCount - 1];
        trafficLine(out, sizeof out, t, "TRAFFIC");
    } else {
        label(out, "END evidence retained; r=release\n");
    }
    if (!firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(out), std::strlen(out)))
        return true;
    return ++cursor <= unsigned(r->terminalCount) + r->trafficCount + 1;
}
bool dumpRaw(E::FirmwareProbe& firmware, E::RawEvidence& raw, unsigned& cursor) {
    const E::RawEvidenceRecord* r = raw.record();
    if (!r || !r->terminal)
        return false;
    char out[256] = {};
    if (cursor == 0) {
        formatLine(
            out, sizeof out,
            "RAW id=%lu node=%lu failure=%u lost=%u terminals=%u traffic=%u tail=%u tailLost=%u "
            "gap=%llu\n",
            static_cast<unsigned long>(r->plan.review.plan.id),
            static_cast<unsigned long>(r->plan.review.plan.target.channel.binding.endpoint.address),
            unsigned(r->failure), unsigned(r->evidenceLost), unsigned(r->terminalCount),
            unsigned(r->trafficCount), unsigned(r->tailCount), unsigned(r->tailOverflow),
            static_cast<unsigned long long>(r->maxServiceGapUs));
    } else if (cursor <= r->terminalCount) {
        resultLine(out, sizeof out, r->terminals[cursor - 1]);
    } else if (cursor <= unsigned(r->terminalCount) + r->trafficCount + r->tailCount) {
        const unsigned index = cursor - r->terminalCount - 1;
        const bool tail = index >= r->trafficCount;
        const E::EvidenceTraffic& t = tail ? r->tail[index - r->trafficCount] : r->traffic[index];
        trafficLine(out, sizeof out, t, tail ? "TAIL" : "TRAFFIC");
    } else {
        formatLine(out, sizeof out,
                   "END raw terminals=%u traffic=%u tail=%u tailLost=%u lost=%u; r=release\n",
                   unsigned(r->terminalCount), unsigned(r->trafficCount), unsigned(r->tailCount),
                   unsigned(r->tailOverflow), unsigned(r->evidenceLost));
    }
    if (!firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(out), std::strlen(out)))
        return true;
    return ++cursor <= unsigned(r->terminalCount) + r->trafficCount + r->tailCount + 1;
}
bool startMap(E::FirmwareProbe& firmware, C::SdoClient& services, E::PdoExperiment* pdo,
              uint32_t operation, uint32_t firstGrant, uint64_t now) {
    const auto* channel = services.channel(0);
    const auto* node = services.node(0);
    E::PdoExperimentPlan* const placed = placePlan<E::PdoExperimentPlan>();
    if (firmware.nodes().slotFor(1) != 0 || !firmware.nodes().controlled(0) ||
        !pdo || !channel || !node || now > UINT64_MAX - 8000000 || !placed)
        return false;
    E::PdoExperimentPlan& plan = *placed;
    auto& r = plan.review;
    r.plan.id = operation;
    r.plan.target.channel = *channel;
    r.plan.target.nodeGeneration = node->route.generation;
    r.plan.kind = L::ReadKind::IDENTITY;
    r.plan.deadlineUs = now + 8000000;
    r.plan.options.responseTimeoutUs = 250000;
    label(r.plan.fixtureId, "OPTAK-S2-20261102-two-CL86");
    label(r.plan.softwareRevision, MOTORCONTROLCAN_SOURCE_REVISION);
    label(r.plan.firmware, "CL86-C raw0C/20/0400/0200; evidence record2");
    label(r.plan.dialect, "raw; status dialect unresolved");
    label(r.plan.authorization, "user: reviewed limited TPDO1 configuration experiment");
    label(r.plan.observations,
          "24 exact services; retained wire traffic and partial effects; no motion");
    label(r.sourceReview,
          "2026-11-02_pdo_motion_plan; EN86p16/EDS1800/1A00; conditional CiA order");
    label(r.independentReview, "nmt_owner_path: sequence/grants/TX-state review");
    label(r.fixtureReview, "S2 TX17 RX16 S18; CL86-C node1; LC60H2127 bolted/free");
    label(r.independentControl,
          "User-confirmed independent drive power cutoff; no firmware stop assumption");
    label(r.failurePlan,
          "First failure ends sequence; retain partial map/uncertainty; no rollback/replay");
    label(r.reconciliation,
          "Read retained exact outcome; quarantine remains; no automatic reset or save");
    plan.configurationReview.target = r.plan.target;
    plan.configurationReview.scope = L::PdoConfigurationScope::ISOLATED_EXPERIMENT;
    plan.configurationReview.fixtureRecord = 20261102;
    plan.configurationReview.firmwareRecord = 2;
    plan.configurationReview.procedureRecord = 18;
    plan.configurationReview.authorizationRecord = 20261102;
    plan.request.transition = L::Tpdo1Transition::MAP3_TO_MAP2;
    plan.request.eventTimer = L::Tpdo1EventTimerRaw::RAW_0;
    plan.slot = 0;
    plan.firstAuthorizationId = firstGrant;
    plan.maximumAgeUs = 3000000;
    // Freeze the same conservative age policy through native handoff and SDK
    // submission, not just in the collector's pre-admission snapshot check. A refusal restores it.
    return firmware.running() &&
           pdo->beginWithServiceAge(plan, now) == E::EvidenceAdmission::ACCEPTED;
}
// The supported TPDO1 event-timer change (`E`): the same harness and owner as `m`, on node 1 or 2,
// through the profile's typed lifecycle, never the raw `W` experiment. Its nineteen grants follow
// the same slot's R, W and m grants. Like `m`, an accepted line sets the node's service evidence age to 3 s
// for the boot; a refused one leaves it as it was.
bool startConfig(E::FirmwareProbe& firmware, C::SdoClient& services, E::PdoExperiment* pdo,
                 bool& configured, unsigned node, uint16_t eventTimer, uint32_t operation,
                 uint32_t firstGrant, uint64_t now, bool transmissionType = false) {
    const unsigned slot = node - 1;
    E::PdoExperimentPlan* const placed = placePlan<E::PdoExperimentPlan>();
    if (!pdo || !placed || !firmware.running() || now > UINT64_MAX - 8000000 ||
        (transmissionType ? (eventTimer != 1 && eventTimer != 255)
                          : (eventTimer != 0 && eventTimer != 100)) ||
        !ensureRoute(firmware, node, configured, now))
        return false;
    const auto* channel = services.channel(slot);
    const auto* state = services.node(slot);
    if (!channel || !state)
        return false;
    E::PdoExperimentPlan& plan = *placed;
    auto& r = plan.review;
    r.plan.id = operation;
    r.plan.target.channel = *channel;
    r.plan.target.nodeGeneration = state->route.generation;
    r.plan.kind = L::ReadKind::IDENTITY;
    r.plan.stateMask = 0;
    r.plan.deadlineUs = now + 8000000;
    r.plan.options = L::ReadOptions();
    r.plan.options.responseTimeoutUs = 250000;
    label(r.plan.fixtureId, "OPTAK-S2-20261102-two-CL86");
    label(r.plan.softwareRevision, MOTORCONTROLCAN_SOURCE_REVISION);
    label(r.plan.firmware, "CL86-C raw0C/20/0400/0200; packet6 record");
    label(r.plan.dialect, "raw; status dialect unresolved");
    label(r.plan.authorization, "user: bench continuation, TPDO1 1800:05 0<->100 only");
    label(r.plan.observations,
          "19 exact services, one 1800:05 write; traffic and effects retained; no motion");
    label(r.sourceReview,
          "EDS 1800:05 RW U16; packet6 1302Z/1315Z/1316Z/1317Z exact readback; unit open");
    label(r.independentReview, "packet6 transition record; packet7 core and owner vectors");
    label(r.fixtureReview, "S2 TX17 RX16 S18; CL86-C nodes1/2 1Mbit; LC60H2127");
    label(r.independentControl,
          "User-confirmed independent drive power cutoff; no firmware stop assumption");
    label(r.failurePlan,
          "First failure ends sequence; retain write uncertainty; no rollback/replay");
    label(r.reconciliation,
          "Read retained exact outcome; a restoration is a separate explicit E line");
    plan.configurationReview.target = r.plan.target;
    plan.configurationReview.scope = L::PdoConfigurationScope::FIXTURE_QUALIFIED;
    plan.configurationReview.fixtureRecord = 20261102;
    plan.configurationReview.firmwareRecord = 6;
    plan.configurationReview.procedureRecord = 7;
    plan.configurationReview.authorizationRecord = 20261106;
    plan.request.transition = L::Tpdo1Transition::EVENT_TIMER;
    plan.request.eventTimer =
        eventTimer ? L::Tpdo1EventTimerRaw::RAW_100 : L::Tpdo1EventTimerRaw::RAW_0;
    plan.slot = uint8_t(slot);
    plan.firstAuthorizationId = firstGrant;
    if (transmissionType) {
        plan.configurationReview.scope = L::PdoConfigurationScope::ISOLATED_EXPERIMENT;
        plan.configurationReview.procedureRecord = 51;
        plan.configurationReview.authorizationRecord = 20261116;
        plan.request.transition = L::Tpdo1Transition::TRANSMISSION_TYPE;
        plan.request.eventTimer = L::Tpdo1EventTimerRaw::RAW_0;
        plan.request.transmissionType = eventTimer == 1 ? L::Tpdo1TransmissionTypeRaw::RAW_1
                                                       : L::Tpdo1TransmissionTypeRaw::RAW_255;
        label(r.plan.authorization, "user prompt51 explicit synchronous TPDO experiment");
        label(r.plan.observations, "19 exact services; one 1800:02 write; no sample qualification");
        label(r.sourceReview, "EDS1800sub2 RW U8 default255; type1 behavior unknown Q27");
        label(r.independentReview, "prompt51 source and owner reviews; typed fake tests");
        label(r.reconciliation, "Failure retains effects; restore only by separate Jnode,255");
    } else {
        plan.request.transmissionType = L::Tpdo1TransmissionTypeRaw::RAW_255;
    }
    plan.maximumAgeUs = 3000000;
    return pdo->beginWithServiceAge(plan, now) == E::EvidenceAdmission::ACCEPTED;
}
bool dumpPdo(E::FirmwareProbe& firmware, E::PdoExperiment& pdo, unsigned& cursor) {
    const auto* r = pdo.record();
    if (!r || !r->terminal)
        return false;
    char out[256] = {};
    if (!cursor) {
        // transition: 1 map3-to-map2, 2 event timer; raw: the requested 1800:05 literal, no unit.
        // lastStep, effectStep and failedStep are the core's confirmedStep, firstEffectStep and
        // failedStep, step 1 being the first write; 0 means none.
        const auto& c = r->configuration;
        formatLine(
            out, sizeof out,
            "PDO failure=%u lost=%u terminals=%u traffic=%u tail=%u tailLost=%u "
            "confirmed=%u effects=%u uncertain=%u ackMask=%02x cfg=%lu migrated=%u gap=%llu "
            "node=%lu transition=%u raw=%u lastStep=%u effectStep=%u failedStep=%u\n",
            unsigned(r->failure), unsigned(r->evidenceLost), unsigned(r->terminalCount),
            unsigned(r->trafficCount), unsigned(r->tailCount), unsigned(r->tailOverflow),
            unsigned(c.mapConfirmed), unsigned(c.effectsPossible), unsigned(c.uncertain),
            unsigned(c.acknowledgedMask),
            static_cast<unsigned long>(r->current.configurationGeneration),
            unsigned(r->configurationMigrated),
            static_cast<unsigned long long>(r->maxServiceGapUs),
            static_cast<unsigned long>(r->plan.review.plan.target.channel.binding.endpoint.address),
            unsigned(r->plan.request.transition),
            unsigned(r->plan.request.transition == L::Tpdo1Transition::TRANSMISSION_TYPE
                         ? uint16_t(r->plan.request.transmissionType)
                         : uint16_t(r->plan.request.eventTimer)),
            unsigned(c.confirmedStep), unsigned(c.firstEffectStep), unsigned(c.failedStep));
    } else if (cursor <= r->terminalCount) {
        resultLine(out, sizeof out, r->terminals[cursor - 1]);
    } else if (cursor <= unsigned(r->terminalCount) + r->trafficCount + r->tailCount) {
        const unsigned index = cursor - r->terminalCount - 1;
        const bool tail = index >= r->trafficCount;
        trafficLine(out, sizeof out, tail ? r->tail[index - r->trafficCount] : r->traffic[index],
                    tail ? "TAIL" : "TRAFFIC");
    } else
        label(out, "END PDO; map readback and sample qualification are separate; r=release\n");
    if (!firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(out), std::strlen(out)))
        return true;
    return ++cursor <= unsigned(r->terminalCount) + r->trafficCount + r->tailCount + 1;
}
// Soak resources. The high-water scan is why this runs per summary, not per turn.
void soakSample(void* context, E::SoakResources& output) {
    static_cast<const E::IdfTwaiDriver*>(context)->errorCounters(output.txErrors, output.rxErrors);
    output.stackFree = uint32_t(uxTaskGetStackHighWaterMark(nullptr));
    output.heapFree = uint32_t(heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    output.heapMinimum = uint32_t(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
}
// The soak lives in the shared record arena (the heap plan, below), placed by the owner loop's soakStorage.
// storage() returns the arena's soak, or null when the arena holds another kind's record or has no memory.
template <class SoakStorage>
const char* startSoak(E::FirmwareProbe& firmware, E::Soak*& soak, SoakStorage storage,
                      bool (&configured)[E::BENCH_NODES], const char* text, size_t size, uint64_t now) {
    E::SoakPlan plan;
    if (!E::parseSoakCommand(text, size, plan))
        return "parse";
    if (plan.backgroundPdo)
        return "background-pdo-unsupported";
    if (!ensureFixtureRoutes(firmware, configured, now))
        return "route";
    // Prompt 55's absent node 3 (nodes bit 2) on the image's third SDO channel, configured on the first plan
    // that names it and only then, like the fixture routes: no drive answers it on this fixture.
    static bool absentConfigured = false;
    if ((plan.nodes & 4) && unsigned(C::SdoClient::CHANNELS) > unsigned(E::BENCH_NODES) &&
        !ensureRoute(firmware, E::SOAK_ABSENT_NODE, absentConfigured, now))
        return "route";
    soak = storage();
    if (!soak)
        return "memory";
    switch (soak->begin(plan, now)) {
    case E::SoakAdmission::ACCEPTED:
        return nullptr;
    case E::SoakAdmission::BUSY:
        return "busy";
    default:
        return "invalid";
    }
}
// The watch copies frames at the driver tap, so it can run beside any record, NMT request or soak.
bool watchWrite(void* context, const char* text, size_t size) {
    return static_cast<E::FirmwareProbe*>(context)->platform().writeOutput(
        reinterpret_cast<const uint8_t*>(text), size);
}
// One watch block from the ordinary heap, placed by the first PDOW line after boot or after `u` gave the last one
// back (ownerTask keeps the pointer); a failure refuses the line.
E::PdoWatch* watchStorage(E::FirmwareProbe& firmware, E::SoakTwaiTap& tap) {
    void* memory = heap_caps_aligned_alloc(alignof(E::PdoWatch), sizeof(E::PdoWatch),
                                           MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!memory)
        return nullptr;
    E::PdoWatchOutput output;
    output.context = &firmware;
    output.write = watchWrite;
    return new (memory) E::PdoWatch(tap, output);
}
// One addressed NMT request: q and w send Pre-operational, an N line any of its five commands. Reset
// Node and Reset Communication come only from an N line (pdo=5); nothing else here sends either.
bool admitNmt(E::FirmwareProbe& firmware, C::SdoClient& services, unsigned slot,
              C::NmtCommand command, uint32_t id, C::NmtRequestId& output, uint64_t& admittedUs) {
    const auto* node = services.node(slot);
    if (!node || firmware.nodes().slotFor(slot + 1) != int(slot) || !firmware.nodes().controlled(slot))
        return false;
    C::NmtTransfer work;
    work.target = node->route;
    work.command = command;
    work.bus = work.target.binding.endpoint.bus;
    work.request = id;
    work.queueTimeoutUs = 250000;
    uint64_t now = 0;
    if (!firmware.platform().nowUs(now) || now >= UINT64_MAX - 5000000)
        return false;
    work.deadlineUs = now + 5000000;
    if (!firmware.owner().admitNmt(work, now, output))
        return false;
    admittedUs = now;
    return true;
}
// The heap plan (BenchHeap.h). The internal heap is a few regions, allocated first-fit, and the
// route, its two sessions and the shared record arena are each a large share of the largest region:
// with AxisSession at 35592 bytes, a second session allocated after the route and the first no longer
// found a region that held it (2026-11-09, TRIAL_REFUSED reason=memory). So these blocks are reserved
// once, largest first, at the start of the owner task, before the console, the controller or any
// command allocates. Raw, PDO, D, K and H collectors and the typed acquisition and route records
// share this block: a new kind is constructed only after explicit release of its predecessor.
// The soak shares it too (S29, 2026-12-07). A soak starts only without a trial, typed, raw, PDO, D, K or H record,
// and none of those starts while a soak runs (trialLineRefusal, the PDO_LINE and capture gates), so the two never
// need the block at once. Until then the soak took its own 11,312 bytes of heap on first use and never gave them
// back: with the console open (27,216 bytes free on image G, d05b3787) the soak and both console armings (23,944
// bytes) did not fit together. The soak gives the block up only once settled (SOAK_END written and no started
// operation left), and a soak rebuilt after another record keeps the boot's last trial identity.
// The console's commissioning helper (15,728 bytes at fbb506ac) shares it too (2026-12-10). It was a heap block
// placed after every controlled node had armed, and on image K (65cc7e97) the heap after `o` and two armings had
// 2,784 bytes free (largest 1,280), so persistence, node-setting and RPDO lines were always refused. A
// commissioning line now places it over the selected axis when the arena holds no record; it pins the arena
// while it holds a context, a retained result or a preparation failure (BenchConsole::commissioningHeld), and T
// lines and the soak are then refused `commissioning`. An idle helper is replaced like any idle record. A recorded
// node-setting baseline no longer pins it (2026-12-10): the console keeps it per node when the helper is detached
// and hands it to the next helper placed for that node (BenchConsole::keptBaseline), for `node-setting restore`.
// Route/evidence collectors and their admission, grant and control histories stay stationary.
// The watch, capture and RouteWork stay lazy. RouteWork (9,408 bytes at fbb506ac) was the fifth
// reservation until 2026-12-05: no arming needs it, and two console armings after `o` need 23,944 bytes in
// blocks of 7,448, 3,104 and 1,408 per axis, which the boot block left too little of (TRIAL_REFUSED
// reason=memory on the second arming, `.build/c1205`). It is now allocated for each route that needs it and
// given back once that route's record is released (workStorage and releaseWork, below), so a limits snapshot
// taken and released before `o` holds nothing through the armings. The armings' blocks were never given back,
// so after a console session RouteWork no longer fitted (2026-12-10: HEAP free=14788 largest=7680 and
// TRIAL_REFUSED reason=memory, .build/c1210). `u` (2026-12-10, BenchConsole::disarmAxis) gives back each axis that holds
// nothing; the next arming places it again. That still left the console's own three blocks (ProbeDevice, ProbeConsole
// and BenchConsole) for the rest of the boot: on image M (d1877159) `o` took the heap from free=56912 largest=43008 to
// free=21428 largest=8192, and after `u` (node1=freed node2=none) it read free=21428 largest=8192 again, below RouteWork's
// 9,416 bytes, so T was still refused reason=memory. So `u` then closes the console too, once no axis is left and it
// holds nothing (BenchConsole::close, console=closed on the DISARM line; otherwise console=kept:REASON), and the next
// `o` or `@` places a new one. IDF's TLSF heap merges a freed block with its free physical neighbours at once, so with
// nothing allocated after `o` still held beside them the heap returns to its layout before `o`. A block allocated after
// `o` and never freed can sit in a remainder and split it; the DISARM line's free and largest measure the result after
// the close. SaveWork kept that way after the first persistence route until 2026-12-11 (after `u`, a restore and a
// save on image P: free=44244 largest=26624, `o` refused reason=memory); it now goes back with RouteWork (saveStorage),
// and `u` gives back an idle watch with the console. The capture keeps its boot latch and numbering and stays; NVS
// internals are the SDK's.
enum ArenaKind : unsigned {
    ARENA_RAW = 1, ARENA_PDO, ARENA_DISCOVERY, ARENA_COMM, ARENA_HEARTBEAT, ARENA_ACQUISITION, ARENA_ROUTE, ARENA_SOAK,
    ARENA_COMMISSIONING
};
template <class A, class B> constexpr size_t larger(A a, B b) { return a > b ? size_t(a) : size_t(b); }
const size_t ARENA_BYTES =
    larger(larger(larger(larger(sizeof(E::RawEvidence), sizeof(E::PdoExperiment)),
                         larger(sizeof(E::DiscoveryBench), sizeof(E::CommunicationReads))),
                  sizeof(E::HeartbeatCommission)),
           larger(larger(larger(sizeof(E::AcquisitionRecord), sizeof(E::RouteRecord)), sizeof(E::Soak)),
                  sizeof(E::ProbeCommissioning)));
const size_t ARENA_ALIGN =
    larger(larger(larger(larger(alignof(E::RawEvidence), alignof(E::PdoExperiment)),
                         larger(alignof(E::DiscoveryBench), alignof(E::CommunicationReads))),
                  alignof(E::HeartbeatCommission)),
           larger(larger(larger(alignof(E::AcquisitionRecord), alignof(E::RouteRecord)), alignof(E::Soak)),
                  alignof(E::ProbeCommissioning)));
// placePlan's room: the arena's tail past each record whose begin takes a plan.
static_assert(sizeof(E::RawEvidence) + sizeof(E::RawEvidencePlan) + alignof(E::RawEvidencePlan) <= ARENA_BYTES &&
                  sizeof(E::AcquisitionRecord) + sizeof(E::RawEvidencePlan) + alignof(E::RawEvidencePlan) <= ARENA_BYTES &&
                  sizeof(E::PdoExperiment) + sizeof(E::PdoExperimentPlan) + alignof(E::PdoExperimentPlan) <= ARENA_BYTES,
              "An experiment plan must fit past the arena record that copies it");
// Bit order of BenchMemory::granted and HEAP reserved=: route, session 1, session 2, arena (0f when all are
// granted; images before 2026-12-05 had a fifth bit for RouteWork and printed 1f).
enum { RESERVE_ROUTE, RESERVE_SESSION1, RESERVE_SESSION2, RESERVE_ARENA, RESERVE_COUNT };
// Two large boot reservations match the measured S2 heap. Either may serve any runtime slot.
struct BenchMemory {
    E::BenchBlock blocks[RESERVE_COUNT];
    uint32_t granted = 0;
};
BenchMemory benchMemory;
void* internalAllocate(void*, size_t alignment, size_t size) {
    return heap_caps_aligned_alloc(alignment, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}
void reserveBenchHeap(E::BenchArena& arena, const E::RuntimeNodeTable& nodes) {
    E::BenchBlock* b = benchMemory.blocks;
    b[RESERVE_ROUTE].size = sizeof(E::BenchRoute);
    b[RESERVE_ROUTE].alignment = alignof(E::BenchRoute);
    unsigned reservation = RESERVE_SESSION1;
    for (unsigned slot = 0; slot < E::BENCH_ROUTE_SLOTS && reservation <= RESERVE_SESSION2; ++slot) {
        if (!nodes.controlled(slot)) continue;
        b[reservation].size = sizeof(E::AxisSession);
        b[reservation++].alignment = alignof(E::AxisSession);
    }
    b[RESERVE_ARENA].size = ARENA_BYTES;
    b[RESERVE_ARENA].alignment = ARENA_ALIGN;
    E::BenchAllocator allocator;
    allocator.allocate = internalAllocate;
    benchMemory.granted = E::reserveLargestFirst(allocator, b, RESERVE_COUNT);
    arena.adopt(b[RESERVE_ARENA].memory, ARENA_BYTES);
}
// A reserved block, taken once; afterwards, or when its reservation was refused, the ordinary heap.
void* benchBlock(unsigned which, size_t alignment, size_t size) {
    E::BenchBlock& b = benchMemory.blocks[which];
    void* memory = b.memory;
    b.memory = nullptr;
    return memory ? memory : internalAllocate(nullptr, alignment, size);
}
// One HEAP line: totals, then each internal region in SDK heap-walk order as
// start:size:free:largest-free-block, the reservation mask, the arena's occupant and the RouteWork bytes
// held now (0 when none is placed).
struct HeapRegions {
    enum { CAPACITY = 4 }; // Four regions at their widest still fit the command's response buffer.
    unsigned count = 0;
    intptr_t start[CAPACITY] = {}, end[CAPACITY] = {};
    size_t free[CAPACITY] = {}, largest[CAPACITY] = {};
    unsigned overflow = 0;
};
bool walkHeap(walker_heap_into_t heap, walker_block_info_t block, void* context) {
    HeapRegions& r = *static_cast<HeapRegions*>(context);
    unsigned i = 0;
    while (i < r.count && r.start[i] != heap.start)
        ++i;
    if (i == r.count) {
        if (r.count == HeapRegions::CAPACITY) {
            ++r.overflow;
            return true;
        }
        r.start[i] = heap.start;
        r.end[i] = heap.end;
        ++r.count;
    }
    if (!block.used) {
        r.free[i] += block.size;
        if (block.size > r.largest[i])
            r.largest[i] = block.size;
    }
    return true;
}
void heapLine(char* out, size_t size, const E::BenchArena& arena, const E::BenchRoute* route) {
    static HeapRegions regions;
    regions = HeapRegions();
    heap_caps_walk(MALLOC_CAP_INTERNAL, walkHeap, &regions);
    formatLine(out, size, "HEAP free=%lu largest=%lu minimum=%lu regions=%u",
               static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
               static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)),
               static_cast<unsigned long>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
               regions.count + regions.overflow);
    for (unsigned i = 0; i < regions.count; ++i) {
        const size_t used = std::strlen(out);
        formatLine(out + used, size - used, " r%u=%lx:%lu:%lu:%lu", i,
                   static_cast<unsigned long>(regions.start[i]),
                   static_cast<unsigned long>(regions.end[i] - regions.start[i]),
                   static_cast<unsigned long>(regions.free[i]),
                   static_cast<unsigned long>(regions.largest[i]));
    }
    const size_t used = std::strlen(out);
    formatLine(out + used, size - used, " reserved=%02lx arena=%u arenaBytes=%lu work=%lu\n",
               static_cast<unsigned long>(benchMemory.granted), arena.kind(),
               static_cast<unsigned long>(arena.capacity()),
               static_cast<unsigned long>(route && route->workAttached() ? sizeof(E::RouteWork) : 0));
}
// Route resources, sampled at admission and at the terminal: the high-water mark is the least
// stack ever free, so a lower value at the terminal was reached during that route.
void routeSample(void* context, E::RouteResources& output) {
    static_cast<const E::IdfTwaiDriver*>(context)->errorCounters(output.txErrors, output.rxErrors);
    output.stackFree = uint32_t(uxTaskGetStackHighWaterMark(nullptr));
    output.heapFree = uint32_t(heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    output.heapMinimum = uint32_t(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    output.largestBlock = uint32_t(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
}
// Like the soak: one allocation on the first explicit route request and one per node's first
// route, never freed, because dram0_0_seg cannot hold them. A failure refuses the route.
E::BenchRoute* routeStorage(E::FirmwareProbe& firmware, C::SdoClient& services, E::IdfTwaiDriver& driver) {
    static E::BenchRoute* route = nullptr;
    if (route)
        return route;
    void* memory = benchBlock(RESERVE_ROUTE, alignof(E::BenchRoute), sizeof(E::BenchRoute));
    if (!memory)
        return nullptr;
    E::RouteCallbacks callbacks;
    callbacks.context = &driver;
    callbacks.sample = routeSample;
    route = new (memory) E::BenchRoute(firmware, services, callbacks, nullptr);
    return route;
}
// Each node's session as placed, for that node's console motion attachment (BenchConsole.h).
E::AxisSession* placedSessions[E::BENCH_ROUTE_SLOTS] = {};
E::BenchTrialArchive archives[E::BENCH_ROUTE_SLOTS];
bool sessionStorage(E::FirmwareProbe& firmware, E::BenchRoute& route, unsigned node) {
    if (route.attached(node))
        return true;
    const unsigned slot = unsigned(firmware.nodes().slotFor(node));
    if (slot >= E::BENCH_ROUTE_SLOTS) return false;
    void* memory = nullptr;
    for (unsigned i = RESERVE_SESSION1; !memory && i <= RESERVE_SESSION2; ++i) {
        memory = benchMemory.blocks[i].memory;
        benchMemory.blocks[i].memory = nullptr;
    }
    if (!memory) memory = internalAllocate(nullptr, alignof(E::AxisSession), sizeof(E::AxisSession));
    if (!memory)
        return false;
    E::AxisSession* session = new (memory) E::AxisSession(firmware.owner());
    placedSessions[slot] = session;
    return route.attach(node, *session);
}
// Each console axis allocates its blocks with 8-byte alignment, for which the SDK's TLSF (IDF 5.5.5) looks for
// size + 24 bytes rounded up to the next size class, so a block is found only in a class at or above that one.
// After `o` on fbb506ac (HEAP, .build/c1205) the extents the armings rely on were RTC fast 7,780 (class
// 7,680..8,191) for one motion object and an ordinary-RAM 4,436 (class 4,352..4,607) for one arming state; on
// 27b439ea the record slots used a 2,532-byte extent (class 2,432..2,559). A larger object misses that extent.
// Whether both armings fit also depends on the rest of the runtime layout, which only the HEAP line measures.
static_assert(sizeof(E::ProbeMotion) + 24 <= 7680 && sizeof(E::BenchAxis) + 24 <= 4352 &&
                  sizeof(E::AxisRecords) + 24 <= 2432,
              "The second S2 console axis must fit its measured fragmented heap");
// The ordinary internal heap for blocks placed and given back at run time: console axes and RouteWork.
E::BenchAllocator heapAllocator() {
    E::BenchAllocator allocator;
    allocator.allocate = internalAllocate;
    allocator.release = [](void*, void* memory) { heap_caps_free(memory); };
    return allocator;
}
bool axisStorage(E::FirmwareProbe& firmware, E::BenchConsole& console, E::BenchRoute& route, unsigned node) {
    if (console.hasAxis(node))
        return true;
    E::AxisSession* session = placedSessions[firmware.nodes().slotFor(node)];
    return session && console.placeAxis(node, *session, route.enableFaultHold(node), heapAllocator());
}
// Checked startup (2026-12-11, image P): startup refuses `T` routes, and with them the armings that attach a
// console axis, so `motor-release 2` was refused runtime_axis_lane_unavailable until an MCU reset. Each startup-table
// node now gets its route, session and axis blocks the way an arming places them, once the recipe no longer holds
// it (BenchConsole::followStartupAxes, which also attaches the axis again after a drive boot-up and lets the
// selected node take the heap of an idle one). Placing, opening and attaching send nothing. After a granted
// `startup end` (2026-12-14) the same call gives each startup-placed axis that no arming named back to the heap
// (disarmAxis), so that the raw letters and `T` routes, admitted again, find it; the route sessions stay.
void followStartupAxes(E::FirmwareProbe& firmware, C::SdoClient& services, E::IdfTwaiDriver& driver,
                       E::BenchRoute*& route, E::BenchConsole& console, uint64_t now) {
    struct Storage {
        E::FirmwareProbe& firmware;
        C::SdoClient& services;
        E::IdfTwaiDriver& driver;
        E::BenchRoute*& route;
        E::BenchConsole& console;
    } storage{firmware, services, driver, route, console};
    E::StartupPlacement placement;
    placement.context = &storage;
    placement.place = [](void* context, unsigned node) {
        Storage& s = *static_cast<Storage*>(context);
        s.route = routeStorage(s.firmware, s.services, s.driver);
        return s.route && sessionStorage(s.firmware, *s.route, node) && s.console.attachRoute(*s.route) &&
               axisStorage(s.firmware, s.console, *s.route, node);
    };
    console.followStartupAxes(placement, now);
}
// RouteWork: from the ordinary heap for a route that needs it (E::routeNeedsWork, the predicate
// BenchRoute::begin refuses by). A failed allocation refuses the route with reason=memory before anything is
// sent; after both console armings the heap may no longer hold the block.
bool workStorage(E::BenchRoute& route, const E::RoutePlan& plan) {
    return E::placeRouteWork(route, plan, heapAllocator());
}
// RouteWork and SaveWork back to the heap once nothing can reference them: no record held and no route session
// busy (BenchRoute::detachWork, detachSaveWork); otherwise nothing changes. Only this owner task calls it: after
// each route service and before a route that does not need a block places anything, so a released limits
// snapshot does not leave its block between the console armings after it. The next route that needs one
// allocates it again.
void releaseWork(E::BenchRoute& route) {
    E::releaseRouteWork(route, heapAllocator());
    E::releaseSaveWork(route, heapAllocator());
}
// SaveWork (prompt 57), from the ordinary heap for each save, restore or backup compare route
// (E::routeNeedsSaveWork) and given back with RouteWork. Until 2026-12-11 it was allocated on the first such
// route and kept for the boot, because it also held each node's backup record: after `u`, a restore and a save
// on image P the heap read free=44244 largest=26624 and `o` was refused reason=memory (.build/c1210). The backup
// records and restore flags are now BenchRoute's (936 more bytes in its boot reservation), so nothing stays behind.
bool saveStorage(E::BenchRoute& route, const E::RoutePlan& plan) {
    return E::placeSaveWork(route, plan, heapAllocator());
}
const char* startRoute(E::FirmwareProbe& firmware, C::SdoClient& services, E::IdfTwaiDriver& driver,
                       E::BenchRoute*& route, E::BenchConsole* console, const E::RoutePlan& plan,
                       uint64_t now, E::RouteRecord* recordStorage) {
    if (route && !route->inputReviewAllows(plan)) return "input-review";
    const auto ensure = [&](unsigned node) {
        const unsigned slot = unsigned(firmware.nodes().slotFor(node));
        return firmware.nodes().controlled(slot) && firmware.nodes().ensure(slot, now);
    };
    if (!ensure(plan.node)) return "route";
    route = routeStorage(firmware, services, driver);
    if (!route) return "memory";
    const bool pair = E::isArmingPair(plan.kind);
    const unsigned partner = pair ? route->pairNode(plan.node) : 0;
    const unsigned observer = plan.kind == E::RouteKind::MOVE ? plan.observer : 0;
    if (pair && (!partner || !ensure(partner))) return "pair";
    if (observer && !ensure(observer)) return "observer";
    if (console && (console->axisHeld(plan.node) || (partner && console->axisHeld(partner)) ||
                    (observer && console->axisHeld(observer)))) return "console";
    // A record released or archived in this same pass has left its RouteWork or SaveWork placed: give back
    // each block this route does not need before it places an arming's blocks.
    if (!E::routeNeedsWork(plan))
        E::releaseRouteWork(*route, heapAllocator());
    if (!E::routeNeedsSaveWork(plan))
        E::releaseSaveWork(*route, heapAllocator());
    if (!route || !route->bindRecordStorage(recordStorage) || !recordStorage ||
        !sessionStorage(firmware, *route, plan.node) ||
        (observer && !sessionStorage(firmware, *route, observer)) ||
        (pair && !sessionStorage(firmware, *route, partner)) || !workStorage(*route, plan) ||
        !saveStorage(*route, plan))
        return "memory";
    // An arming hands its reads to the shared console (BenchConsole.h): it needs the console (`o`) and
    // that node's motion attachment first, so that a successful record is never left unconsumed.
    const bool arming = E::isArming(plan.kind);
    if (arming && !console)
        return "console";
    if (console)
        console->attachRoute(*route);
    if (arming && (!axisStorage(firmware, *console, *route, plan.node) ||
                   (pair && !axisStorage(firmware, *console, *route, partner))))
        return "memory";
    // The console's commissioning helper is not placed here: a commissioning line places it in the record
    // arena when it arrives (BenchConsole::setCommissioningPlacement and the owner loop's placement).
    return route->begin(plan, now);
}
// One record line per turn, only when it fits the output queue whole.
template<class Record> bool dumpTrial(E::FirmwareProbe& firmware, const Record& route, unsigned& cursor) {
    char out[256];
    bool lastLine = false;
    if (!route.formatLine(cursor, out, sizeof out, &lastLine))
        return false;
    if (firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(out), std::strlen(out))) {
        ++cursor;
        return !lastLine;
    }
    return true;
}
// Capture counters at its begin and end only: twai_node_get_info, never per turn.
void captureSample(void* context, E::CaptureSample& output) {
    output.counters =
        static_cast<const E::IdfTwaiDriver*>(context)->errorCounters(output.tec, output.rec);
}
// One heap allocation on the first capture request, because dram0_0_seg cannot hold it, kept for the boot:
// it holds the TX gate's boot latch and the last capture number (unlike the watch, which `u` gives back).
// A failure refuses the capture; nothing else depends on it.
E::SilentCapture* captureStorage(E::FirmwareProbe& firmware, C::SdoClient& services,
                                 E::SoakTwaiTap& tap, E::IdfTwaiDriver& driver) {
    static E::SilentCapture* capture = nullptr;
    static char image[65] = {};
    if (capture)
        return capture;
    void* memory = heap_caps_aligned_alloc(alignof(E::SilentCapture), sizeof(E::SilentCapture),
                                           MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!memory)
        return nullptr;
    const esp_app_desc_t* app = esp_app_get_description();
    for (unsigned i = 0; i < 32; ++i)
        formatLine(image + i * 2, 3, "%02x", unsigned(app->app_elf_sha256[i]));
    E::CaptureTransceiver transceiver;
    transceiver.gpio = SILENT_GPIO;
    transceiver.level = E::SilentLevel::HIGH;
    transceiver.pin.drive = driveSilent;
    E::CaptureCallbacks callbacks;
    callbacks.context = &driver;
    callbacks.sample = captureSample;
    capture = new (memory) E::SilentCapture(firmware, services, tap, transceiver, callbacks,
                                            MOTORCONTROLCAN_SOURCE_REVISION, image);
    return capture;
}
bool dumpCapture(E::FirmwareProbe& firmware, const E::SilentCapture& capture, unsigned& cursor) {
    char out[E::CAPTURE_LINE_BYTES];
    if (!capture.formatLine(cursor, out, sizeof out))
        return false;
    if (firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(out), std::strlen(out)))
        ++cursor;
    return true;
}
// The shared console (BenchConsole.h): allocated on the first `o` or `@` line, because dram0_0_seg cannot
// hold it, and since 2026-12-10 given back by `u` once it holds nothing (BenchConsole::close); the next `o`
// or `@` allocates a new one. Three blocks, ProbeDevice, ProbeConsole and the rest, largest first
// (BenchConsole::place): the trace ring makes ProbeConsole larger than ProbeDevice, and allocating the
// device first can consume the only block that holds the console. A failure frees what it took
// and refuses the console;
// nothing else depends on it, and an image that never sees either byte allocates nothing and attaches
// no device.
// Application persistence is initialized once before CAN opens. The legacy bench
// does not execute the startup recipe until an explicit console request.
E::EspApplicationStore applicationStore;
E::ApplicationEventLog applicationEvents;
// These A/B decoder buffers live only during boot, before reservations fragment internal memory.
bool loadBootNodes(E::FirmwareProbe& firmware) {
    struct Settings {
        E::AxisSettingsStore store;
        E::AxisSettingsTable table;
        Settings() : store(applicationStore.settings()) {}
    };
    void* memory = internalAllocate(nullptr, alignof(Settings), sizeof(Settings));
    if (!memory) return false;
    auto* settings = new (memory) Settings;
    settings->store.load(settings->table);
    const bool ready = firmware.nodes().loadStartup(settings->table, uint64_t(esp_timer_get_time()));
    settings->~Settings();
    heap_caps_free(memory);
    return ready;
}
struct BenchStartup {
    E::AxisSettingsStore store;
    E::AxisSettingsTable table;
    E::StartupChecks checks;
    BenchStartup(E::FirmwareProbe& firmware, E::ProbeDevice& device, C::SdoClient& services)
        : store(applicationStore.settings()), checks(firmware.app(), device, firmware.owner(), services) {
        checks.setPdoReadReview([](void* p, const C::SdoTransfer& transfer, MotorControlCAN::Generation generation,
                                   uint8_t slot, uint64_t now) {
            auto& client = *static_cast<C::SdoClient*>(p);
            if (!((transfer.index >= 0x1600 && transfer.index <= 0x1603) ||
                  (transfer.index >= 0x1a00 && transfer.index <= 0x1a03)) || transfer.subindex > 4) return false;
            uint32_t serial = 0, operation = 0;
            client.lastExperiment(slot, serial, operation);
            return serial != UINT32_MAX && client.authorizeUploadExperiment(slot, transfer, generation, serial + 1, now);
        }, &services);
    }
};
// Called only while the owner loop has no console: every attachment below is made again for each new one.
E::BenchConsole* consoleStorage(E::FirmwareProbe& firmware, C::SdoClient& services, E::BenchRoute* route) {
    E::BenchConsole* console = E::BenchConsole::place(firmware, services, heapAllocator());
    if (!console)
        return nullptr;
    // A new runtime executor over this console (espCanDetach ended the previous one at its close).
    console->attachRuntimeMotion(E::espCanAttach(console->console(), firmware));
    console->console().setMemorySource(E::espReadMemory);
    console->console().setTaskMemorySource(E::espReadTaskMemory);
    console->console().setNodeMemorySource(console, [](void* context, unsigned slot, E::NodeMemory& out) {
        if (slot >= E::BENCH_ROUTE_SLOTS) return false;
        const auto& bench = *static_cast<E::BenchConsole*>(context);
        const bool axis = bench.axisPlaced(slot);
        out.session = placedSessions[slot] ? sizeof(E::AxisSession) : 0;
        out.motion = axis ? sizeof(E::ProbeMotion) : 0;
        out.axis = axis ? sizeof(E::BenchAxis) : 0;
        out.records = axis ? sizeof(E::AxisRecords) : 0;
        out.evidence = archives[slot].bytes;
        // The helper now lives in the shared record arena (HEAP arenaBytes), not in a block of its own.
        out.commissioning = bench.commissioningSlot() == slot ? sizeof(E::ProbeCommissioning) : 0;
        out.archive = archives[slot].bytes;
        out.exportBytes = bench.exportStorageBytes(slot);
        out.archiveDescriptor = sizeof(archives[slot]);
        out.boardSlot = sizeof(placedSessions[slot]);
        return true;
    });
    if (route)
        console->attachRoute(*route);
    // Prompt 58: record lines in NVS, on `record save` and `record restore` only; attaching touches no
    // flash and nothing is restored at boot.
    static E::EspRecordStore recordStore;
    console->attachRecordStore(recordStore.store());
    // S25: the TWAI interface's PDO identifiers, held here for the boot (RAM only, empty after restart) so that a
    // commissioning helper placed again in the arena, a helper of the other node or the next console keeps what
    // earlier ones set.
    static E::KeptPdoIdentifiers pdoIdentifiers;
    console->console().attachPdoIdentifiers(pdoIdentifiers);
    console->console().attachApplicationLog(applicationEvents, applicationStore.events());
    console->console().setResetTest(E::espCanResetTest);
    // Static, so the callback context outlives this call; it names the current console, set on each placement.
    // startup is the recipe this console placed, if any; close() gives it back (releaseStartup) before the console.
    struct Placement { E::FirmwareProbe* firmware; E::BenchConsole* console; C::SdoClient* services; BenchStartup* startup; };
    static Placement placement;
    placement = {&firmware, console, &services, nullptr};
    console->console().setStartupPlacement(&placement, [](void* context) {
        auto& p = *static_cast<Placement*>(context);
        void* memory = heap_caps_aligned_alloc(alignof(BenchStartup), sizeof(BenchStartup), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (!memory) return false;
        auto* startup = new (memory) BenchStartup(*p.firmware, p.console->device(), *p.services);
        if (p.console->console().attachStartup(startup->checks, startup->table, startup->store, applicationEvents, applicationStore.events())) {
            p.startup = startup;
            return true;
        }
        startup->~BenchStartup();
        heap_caps_free(memory);
        return false;
    }, [](void* context) {
        // Backlog S71 (2026-12-14): the console has dropped its pointers into the recipe; the block goes back.
        auto& p = *static_cast<Placement*>(context);
        if (!p.startup) return;
        p.startup->~BenchStartup();
        heap_caps_free(p.startup);
        p.startup = nullptr;
    });
    return console;
}
// One record line per turn, only when it fits the output queue whole.
template <class T> bool dumpLines(E::FirmwareProbe& firmware, const T& source, unsigned& cursor) {
    char out[E::COMMUNICATION_LINE];
    if (!source.formatLine(cursor, out, sizeof out))
        return false;
    if (firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(out), std::strlen(out)))
        ++cursor;
    return true;
}
// Prompt 56's pass-cost window, printed after `s` as four TIMING lines, one per turn. Cycles are
// this core's counter at CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ; the TWAI times are ESP timer microseconds.
struct TimingWindow {
    E::PassMeter pass;
    E::FirmwarePhaseTiming phase;
    E::PassPhases phases; // Backlog S33: the whole pass by phase.
    E::TwaiTiming twai;
    E::CanRuntimeStats runtime;
    E::CanWatchdogStatus watchdog;
    uint64_t atUs = 0;
};
enum { TIMING_LINES = 11 }; // Four timing windows, one worker row, six queue rows.
unsigned long mean(uint64_t sum, uint32_t count) {
    return count ? static_cast<unsigned long>(sum / count) : 0ul;
}
unsigned long least(uint32_t value) {
    return value == UINT32_MAX ? 0ul : static_cast<unsigned long>(value);
}
void formatTiming(const TimingWindow& w, unsigned index, char* out, size_t size) {
    if (index == 0) {
        const E::PassMeter& p = w.pass;
        formatLine(out, size,
                   "TIMING pass t=%llu window=%llu passes=%lu workMin=%lu workMean=%lu workMax=%lu "
                   "periodMax=%lu h1=%lu h2=%lu h3=%lu h5=%lu hLong=%lu queuedHigh=%u activeHigh=%u "
                   "retainedHigh=%u\n",
                   static_cast<unsigned long long>(w.atUs),
                   static_cast<unsigned long long>(p.passes ? p.lastStartUs - p.windowStartUs : 0),
                   static_cast<unsigned long>(p.passes), least(p.workMinUs), mean(p.workSumUs, p.passes),
                   static_cast<unsigned long>(p.workMaxUs), static_cast<unsigned long>(p.periodMaxUs),
                   static_cast<unsigned long>(p.histogram[0]), static_cast<unsigned long>(p.histogram[1]),
                   static_cast<unsigned long>(p.histogram[2]), static_cast<unsigned long>(p.histogram[3]),
                   static_cast<unsigned long>(p.histogram[4]), unsigned(p.queuedHigh),
                   unsigned(p.activeHigh), unsigned(p.retainedHigh));
    } else if (index == 1) {
        const E::FirmwarePhaseTiming& f = w.phase;
        using F = E::FirmwarePhaseTiming;
        formatLine(out, size,
                   "TIMING phase cpuMhz=%u turns=%lu pollMean=%lu pollMax=%lu appMean=%lu appMax=%lu "
                   "promoteMean=%lu promoteMax=%lu evidenceMean=%lu evidenceMax=%lu dispatches=%lu "
                   "dispatchMean=%lu dispatchMax=%lu\n",
                   unsigned(CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ), static_cast<unsigned long>(f.turns),
                   mean(f.sum[F::POLL], f.turns), static_cast<unsigned long>(f.max[F::POLL]),
                   mean(f.sum[F::APP], f.turns), static_cast<unsigned long>(f.max[F::APP]),
                   mean(f.sum[F::PROMOTE], f.turns), static_cast<unsigned long>(f.max[F::PROMOTE]),
                   mean(f.sum[F::EVIDENCE], f.turns), static_cast<unsigned long>(f.max[F::EVIDENCE]),
                   static_cast<unsigned long>(f.dispatches), mean(f.dispatchSum, f.dispatches),
                   static_cast<unsigned long>(f.dispatchMax));
    } else if (index == 2) {
        const E::TwaiTiming& d = w.twai;
        formatLine(out, size,
                   "TIMING twai txDone=%lu submitMin=%lu submitMean=%lu submitMax=%lu replies=%lu "
                   "replyMin=%lu replyMean=%lu replyMax=%lu rxHigh=%u\n",
                   static_cast<unsigned long>(d.txDone), least(d.submitToDoneMinUs),
                   mean(d.submitToDoneSumUs, d.txDone), static_cast<unsigned long>(d.submitToDoneMaxUs),
                   static_cast<unsigned long>(d.replies), least(d.doneToReplyMinUs),
                   mean(d.doneToReplySumUs, d.replies), static_cast<unsigned long>(d.doneToReplyMaxUs),
                   unsigned(d.rxHighWater));
    } else if (index == 3) {
        // Backlog S33: microseconds per pass phase, mean/max, converted from CPU cycles.
        const E::PassPhases& p = w.phases;
        using P = E::PassPhases;
        static_assert(P::PHASES == 9, "TIMING bench names every phase");
        const unsigned long mhz = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ;
        const auto meanUs = [&](P::Phase n) { return mean(p.sum[n], p.passes) / mhz; };
        const auto maxUs = [&](P::Phase n) { return static_cast<unsigned long>(p.max[n] / mhz); };
        formatLine(out, size,
                   "TIMING bench passes=%lu fw=%lu/%lu sync1=%lu/%lu records=%lu/%lu console=%lu/%lu "
                   "tail=%lu/%lu runtime=%lu/%lu sync2=%lu/%lu dispatch=%lu/%lu end=%lu/%lu\n",
                   static_cast<unsigned long>(p.passes), meanUs(P::FIRMWARE), maxUs(P::FIRMWARE),
                   meanUs(P::SYNC_EARLY), maxUs(P::SYNC_EARLY), meanUs(P::RECORDS), maxUs(P::RECORDS),
                   meanUs(P::CONSOLE), maxUs(P::CONSOLE), meanUs(P::TAIL), maxUs(P::TAIL),
                   meanUs(P::RUNTIME), maxUs(P::RUNTIME), meanUs(P::SYNC_LATE), maxUs(P::SYNC_LATE),
                   meanUs(P::DISPATCH), maxUs(P::DISPATCH), meanUs(P::END), maxUs(P::END));
    } else if (index == 4) {
        const auto& s = w.runtime;
        const auto& d = w.watchdog;
        formatLine(out, size,
                   "CAN_TASK name=CanTask passes=%llu hz=%lu lastUs=%llu maxGapUs=%llu maxPassUs=%llu slow=%lu "
                   "stackMin=%lu init=%lu initFailed=%lu wdt=%u blocked=%u sdk=%d feeds=%lu\n",
                   static_cast<unsigned long long>(s.heartbeat), static_cast<unsigned long>(s.passesPerSecond),
                   static_cast<unsigned long long>(s.lastServiceUs),
                   static_cast<unsigned long long>(s.worstServiceGapUs), static_cast<unsigned long long>(s.maximumPassUs),
                   static_cast<unsigned long>(s.slowPasses), static_cast<unsigned long>(s.minimumStackFreeBytes),
                   static_cast<unsigned long>(s.initAttempts), static_cast<unsigned long>(s.initFailures),
                   unsigned(d.subscribed), unsigned(d.blocked), d.sdkError, static_cast<unsigned long>(d.feeds));
    } else {
        // One row index for both tables. 9f9d5c0e moved the queue rows from 4 to 5 for only one of
        // them, so the last row read past `names` and `s` panicked the MCU (2026-12-07, runs 031/032).
        const unsigned firstQueueLine = 5, queueLines = unsigned(TIMING_LINES) - firstQueueLine;
        const auto& s = w.runtime;
        static const char* const names[] = {"command", "result", "event", "tx", "rx", "trace"};
        const E::CanQueueStats* const queues[] = {&s.command, &s.results, &s.event, &s.tx, &s.rx, &s.trace};
        static_assert(sizeof names / sizeof names[0] == queueLines, "one name per queue row");
        static_assert(sizeof queues / sizeof queues[0] == queueLines, "one queue per row");
        const unsigned row = index - firstQueueLine;
        if (index < firstQueueLine || row >= queueLines) {
            formatLine(out, size, "TIMING unknown row=%u\n", index);
            return;
        }
        const auto& q = *queues[row];
        formatLine(out, size, "CAN_QUEUE name=%s depth=%lu capacity=%lu high=%lu overflow=%lu\n", names[row],
                   static_cast<unsigned long>(q.depth), static_cast<unsigned long>(q.capacity),
                   static_cast<unsigned long>(q.highWater), static_cast<unsigned long>(q.overflow));
    }
}
void ownerTask(void*) {
    // Both axes need contiguous heap blocks. Keep this scratch line in the existing task stack.
    // Each consumer copies it before reuse. Only retainedResponse persists across output backpressure.
    char ownerLine[sizeof retainedResponse];
    static DRAM_ATTR C::SdoClient services;
    static DRAM_ATTR E::IdfTwaiDriver driver;
    static DRAM_ATTR E::EspProbePlatform console;
    // Prompt 56: TX done and RX end console.idle()'s wait early; nothing else on this task takes
    // notifications.
    driver.setOwnerWake(true);
    static DRAM_ATTR E::SoakTwaiTap tap(driver.driver());
    E::SilentPin silent;
    silent.drive = driveSilent;
    // Constructed in place and never destroyed: this task never returns. A function-local static of a type
    // with a destructor registers it through __cxa_atexit, which links newlib's atexit tables (408 bytes of
    // .bss on fbb506ac, where this was the image's only registration) for nothing.
    alignas(E::FirmwareProbe) static DRAM_ATTR unsigned char firmwareStorage[sizeof(E::FirmwareProbe)];
    static E::FirmwareProbe& firmware =
        *new (firmwareStorage) E::FirmwareProbe(services, tap.driver(), console.callbacks(), nullptr, silent);
    // Prompt 55's unplug check (`U`): one restart on TX lifetime expiry, in a bounded window.
    static E::LinkWatch linkWatch(firmware, services);
    // Prompt 55's explicit marker (`y` node 1, `z` node 2): the application's own repair decision.
    static E::MarkerCommand markerCommand(firmware, services);
    // Prompt 63 item 6 (`f`): five reviewed non-CANopen frames through one shared raw domain, each sent once.
    // Its state and line buffer are allocated at `f` and freed after the run (MixedRun); only this pointer stays.
    E::MixedRun* mixedRun = nullptr;
    // The next `L` line, one per turn so that a full console never drops one; past the last, none.
    unsigned linkNext = E::LINK_LINES;
    // Mutually exclusive large records share one reserved block (the heap plan above); plans use its tail.
    static E::BenchArena& arena = benchArena;
    // TJA1051 S=1 requests silence. espSilentPin latches the level before enabling the output.
    const bool silentReady = driveSilent(nullptr, SILENT_GPIO, true);
    E::EspApplicationStore::recordReset(applicationEvents, uint64_t(esp_timer_get_time()));
    applicationStore.initialize();
    const bool bootNodesReady = loadBootNodes(firmware);
    reserveBenchHeap(arena, firmware.nodes());
    if (!console.begin()) {
        for (;;) {
            const uint64_t now = uint64_t(esp_timer_get_time());
            E::espCanService(now);
            E::espCanEndPass(now, firmware, driver);
            vTaskDelay(1);
        }
    }
    #define BENCH_STRINGIFY_I(value) #value
#define BENCH_STRINGIFY(value) BENCH_STRINGIFY_I(value)
    line(firmware, "S2_BENCH ready; UART" BENCH_STRINGIFY(MOTORCONTROLCAN_CONSOLE_BAUD) "; CAN disabled; p=ping c=start s=stats 3/4=raw "
                   "v/b=motion-reads S=soak X=soak-stop T=trial A=trial-abort\n");
    char resetText[96];
    formatLine(resetText, sizeof resetText, "MCU reset reason=%s raw=%lu\n", E::mcuResetReasonName(applicationEvents.resetReason()),
               (unsigned long)applicationEvents.rawResetReason());
    line(firmware, resetText);
    bool attempted = false, configured[E::BENCH_NODES] = {}, used[E::BENCH_NODES] = {},
         heartbeatUsed[E::BENCH_NODES] = {}, readinessUsed[E::BENCH_NODES] = {},
         persistenceReadUsed[E::BENCH_NODES] = {}, dumping = false, reported = false,
         pairUndumped = false; // A terminal paired arming record that `d` has not dumped yet.
    C::NmtRequestId nmtRequest;
    // Admission time of the retained NMT request. A frame received between it and the TX completion
    // may precede or follow the NMT frame on the wire; the result line prints both.
    uint64_t nmtAdmittedUs = 0;
    bool nmtReported = false, networkDump = false;
    bool pdoUsed = false;
    unsigned networkCursor = 0;
    bool controllerReady = false;
    uint32_t acquisition = 0, grantedOperation[E::BENCH_NODES] = {},
             grantedStep[E::BENCH_NODES] = {};
    unsigned dumpCursor = 0;
    unsigned backupCursor = 0;  // Tf's backup lines queued so far (fix round f2).
    bool backupQueued = false;  // Its last line is queued; the route waits for the output to drain.
    E::Soak* soak = nullptr; // The arena's soak, refreshed by occupant() below.
    uint32_t soakLastTrial = 0; // Carried into a soak rebuilt after another arena record.
    E::PdoWatch* watch = nullptr;
    // The bounded silent capture (SilentCapture.h, the C line): allocated on its first request.
    E::SilentCapture* capture = nullptr;
    // N, P, R, W, E and C lines (PdoCommand.h), collected whole like the soak and trial requests.
    char pdoText[48] = {};
    size_t pdoLength = 0;
    bool pdoCollecting = false;
    uint64_t pdoCollectUs = 0;
    // PDO record, write and E-line grants follow every fixed experiment's grants on the slot.
    uint32_t pdoGrant[E::BENCH_NODES];
    for (uint32_t& grant : pdoGrant)
        grant = 10000;
    // The soak request is the one multi-byte command: `S` then text up to a line end.
    char soakText[40] = {};
    size_t soakLength = 0;
    bool soakCollecting = false;
    uint64_t soakCollectUs = 0;
    // The trial request is the other multi-byte command: `T` then text up to a line end. It is
    // drained whole each turn, because it can be longer than the platform's 64-byte input ring; a
    // move line is the longest, within E::ROUTE_LINE with its integrity field. A longer one is
    // refused whole, never cut. `routes=21` in PONG names this line protocol: the CRC-32 field (3), the
    // rearm's predecessor, the move's relative base and the Q, W and L routes (4), then the D and J
    // settings routes and the move's observer node (5), then the N, V and O routes of prompts 35 and
    // 36 (6), then the V line without the host's start and stop flags, run as the library's attended
    // experiment (7), then the F route, gate Q03's one 60FF write and readback on a released drive (8),
    // then prompt 59's range-probe field at the end of the V line and the K route, one 2201 write (9),
    // then the C line's reset method at its end, 2301 or 6040 bit 7 (10), then the T route (`TT`), one
    // reviewed non-enabling 6040 word on a drive that reports low bits 000 and its observation cycles (11),
    // then the V line's reverse field at its end, prompt 59's reverse probe (12), then the l route (`Tl`, lowercase:
    // no capital is left), one 2500 loop selector write on a released drive (13), and explicit
    // mode-display / finite position-change / velocity-change experiments m/p/v (14), and
    // the finite velocity NMT Stop/Pre-operational experiment n (15), then the paired armings a and e, whose
    // terminal record prints one TRIAL_PAIR summary and waits for `d` (16), attended enable guard flags (17),
    // and the read-only snapshot `Ti` and volatile input trial `Tj` (18), the B4 host-window suffixes on the
    // move and velocity lines (19), runtime node IDs and addressed retained records (20), then the stop
    // interval field at the end of the V, v and n lines and the read-only standstill acknowledgment `Tk`
    // (21, backlog S19).
    E::BenchRoute* route = nullptr;
    // The arena's current occupant, refreshed each turn and after each acquisition. D and K never
    // download, so the dispatcher below asks only for the raw, PDO and H collectors: a download of
    // anything else is refused unsent.
    E::RawEvidence* raw = nullptr;
    E::PdoExperiment* pdo = nullptr;
    E::DiscoveryBench* discovery = nullptr;
    E::CommunicationReads* comm = nullptr;
    E::HeartbeatCommission* heartbeat = nullptr;
    auto occupant = [&]() {
        raw = arena.get<E::RawEvidence>(ARENA_RAW);
        pdo = arena.get<E::PdoExperiment>(ARENA_PDO);
        discovery = arena.get<E::DiscoveryBench>(ARENA_DISCOVERY);
        comm = arena.get<E::CommunicationReads>(ARENA_COMM);
        heartbeat = arena.get<E::HeartbeatCommission>(ARENA_HEARTBEAT);
        soak = arena.get<E::Soak>(ARENA_SOAK);
        firmware.evidence().bindRecordStorage(arena.get<E::AcquisitionRecord>(ARENA_ACQUISITION));
        if (route)
            route->bindRecordStorage(arena.get<E::RouteRecord>(ARENA_ROUTE));
    };
    // The shared console (BenchConsole.h): allocated on the first `o` or `@`, and null again after `u` closed it
    // (every use below checks). A line starting with `@` belongs to it whole; consoleDiscard swallows such a line
    // when the console has no memory, so that none of its bytes is ever taken as a bench command.
    E::BenchConsole* commands = nullptr;
    // Whether the arena's occupant holds anything: a typed, raw, PDO, D, K or H record, running or retained,
    // an unsettled soak, or the console's commissioning work (BenchConsole::commissioningHeld). Read fresh:
    // the console places its helper from inside its own dispatch, later in the turn than arenaIdle below.
    auto arenaHeld = [&]() {
        return firmware.evidence().record() || (route && route->record()) || (raw && raw->record()) ||
               (pdo && pdo->record()) || (discovery && discovery->record()) || (comm && comm->record()) ||
               (heartbeat && heartbeat->record()) || (soak && !soak->settled()) ||
               (commands && commands->commissioningHeld());
    };
    // End each idle borrow before acquire destroys its old typed object: keep the soak's last trial,
    // unbind the record storage and detach an idle commissioning helper from the console. A held
    // occupant refuses here, before either pointer or the arena's existing contents can change.
    auto vacateArena = [&]() {
        if (arenaHeld())
            return false;
        if (soak)
            soakLastTrial = soak->lastTrial();
        if (arena.kind() == ARENA_COMMISSIONING && commands && !commands->detachCommissioning())
            return false;
        return firmware.evidence().bindRecordStorage(nullptr) && (!route || route->bindRecordStorage(nullptr));
    };
    // A commissioning helper that keeps the arena: the reason T lines and the soak name when refused.
    auto commissioningPinned = [&]() {
        return arena.kind() == ARENA_COMMISSIONING && commands && commands->commissioningHeld();
    };
    // The console's commissioning helper (BenchConsole::CommissioningPlacement, 2026-12-10): built in the arena
    // over the selected axis's session and target when a commissioning line is dispatched and the arena holds
    // nothing, replacing any idle record or helper there. A later record replaces an idle helper the same way.
    auto placeCommissioning = [&](const E::AxisSession& axisSession, L::ReadTarget& target) -> E::ProbeCommissioning* {
        E::AxisSession* session = nullptr;
        for (E::AxisSession* placed : placedSessions)
            if (placed == &axisSession) session = placed;
        if (!session || !vacateArena() || !arena.clear(true))
            return nullptr;
        E::ProbeCommissioning* helper = arena.acquire<E::ProbeCommissioning>(
            ARENA_COMMISSIONING, true, firmware.owner(), services, *session, target);
        occupant();
        return helper;
    };
    E::BenchConsole::CommissioningPlacement commissioningPlacement;
    commissioningPlacement.context = &placeCommissioning;
    commissioningPlacement.place = [](void* context, const E::AxisSession& session, L::ReadTarget& target) {
        return (*static_cast<decltype(placeCommissioning)*>(context))(session, target);
    };
    auto openConsole = [&]() {
        if (!commands && (commands = consoleStorage(firmware, services, route)))
            commands->setCommissioningPlacement(commissioningPlacement);
    };
    E::BenchTrialArchive* archivedDump = nullptr;
    E::BenchAllocator archiveAllocator;
    archiveAllocator.allocate = internalAllocate;
    archiveAllocator.release = [](void*, void* p) { heap_caps_free(p); };
    bool consoleDiscard = false;
    bool pendingByte = false;
    uint8_t heldByte = 0;
    // One bounded dispatcher owns ordinary download authorization. Constructing a later
    // route cannot replace it or silently authorize another producer's work.
    struct DownloadDispatch {
        E::BenchArena* arena;
        E::BenchRoute** route;
        E::BenchConsole** console;
    } downloads = {&arena, &route, &commands};
    auto rowIdle = [&](unsigned slot) {
        const auto* row = firmware.nodes().entry(slot);
        if (!row) return true;
        const unsigned node = row->nodeId;
        if (archives[slot].memory || (route && !route->rowIdle(slot)) || (commands && commands->axisHeld(node)))
            return false;
        const auto* sample = firmware.evidence().record();
        if (sample && sample->plan.target.channel.binding.endpoint.address == node) return false;
        if (raw && raw->record() && raw->record()->plan.slot == slot) return false;
        if (pdo && pdo->record() && pdo->record()->plan.slot == slot) return false;
        if (comm && comm->record() && comm->record()->request.node == node) return false;
        if (heartbeat && heartbeat->record() && heartbeat->record()->request.node == node) return false;
        // These captures drain interface-wide traffic, and the fixture scan owns both specimen slots.
        return !(soak && soak->active()) && !(capture && capture->blocking()) &&
               (slot >= E::BENCH_NODES || (!(watch && watch->active()) && !(discovery && discovery->record()) &&
                                           !nmtRequest.owner));
    };
    firmware.nodes().setEditGuard(&rowIdle, [](void* context, unsigned slot) {
        return (*static_cast<decltype(rowIdle)*>(context))(slot);
    });
    E::DownloadPreflight preflight;
    preflight.context = &downloads;
    preflight.check = [](void* context, MotorControlCANOwner::SequenceId sequence,
                         const C::SdoTransfer& transfer, uint64_t now) {
        DownloadDispatch& d = *static_cast<DownloadDispatch*>(context);
        // The console's own motion downloads first, with its own fault decision: the route's check would
        // accept any session action download, with no fault policy outside a route. Never fall through.
        if (*d.console && (*d.console)->ownsDownload(sequence, transfer))
            return (*d.console)->preflight(sequence, transfer, now);
        const E::RawEvidence* raw = d.arena->get<E::RawEvidence>(ARENA_RAW);
        const E::PdoExperiment* pdo = d.arena->get<E::PdoExperiment>(ARENA_PDO);
        const E::HeartbeatCommission* heartbeat = d.arena->get<E::HeartbeatCommission>(ARENA_HEARTBEAT);
        return (raw && raw->preflight(sequence, transfer, now)) ||
               (pdo && pdo->preflight(sequence, transfer, now)) ||
               (*d.route && (*d.route)->preflight(sequence, transfer, now)) ||
               (heartbeat && heartbeat->preflight(sequence, transfer, now));
    };
    firmware.setPreflight(preflight);
    firmware.transport().setDownloadInterlock(&arena, [](void* context, const C::SdoTransfer& transfer, uint64_t) {
        const auto* helper = static_cast<E::BenchArena*>(context)->get<E::ProbeCommissioning>(ARENA_COMMISSIONING);
        return !helper || helper->trialAllowsDownload(transfer);
    });
    char trialText[E::ROUTE_LINE] = {};
    size_t trialLength = 0;
    bool trialCollecting = false;
    uint64_t trialCollectUs = 0;
    // The rest of a line whose first byte was refused, or of the line open at an input loss: discarded
    // through its line end, so that none of its bytes is taken as a single-byte bench command. A quiet
    // input for 2 s, as long as a collector waits for a line, ends it too.
    bool lineDiscard = false;
    uint64_t lineDiscardUs = 0;
    // The report of an input loss, printed once the retained one-shot response has gone.
    const char* lossReport = nullptr;
    // Prompt 56's pass-cost meter (static: the owner task's stack stays as it was).
    static E::PassMeter passMeter;
    auto probeDropAvailable = [&]() {
        return commands && !commands->hasAxis(1) && !commands->hasAxis(2) &&
            !commands->console().startupEngaged() && !linkWatch.active() && !markerCommand.active() &&
            !mixedRun && !services.unresolved(0) && rowIdle(0) && rowIdle(1);
    };
    static TimingWindow timing;
    unsigned timingNext = TIMING_LINES;
    // Backlog S33's phase window and this pass's boundaries (static: the owner task's stack stays
    // as it was). A boundary that cannot be sampled leaves the pass out of the window.
    static E::PassPhases passPhases;
    static uint32_t phaseMark[E::PassPhases::PHASES + 1];
    bool phaseTimed = false;
    const auto phaseEnd = [&](E::PassPhases::Phase phase) {
        phaseTimed = phaseTimed && firmware.platform().cycles(phaseMark[phase + 1]);
    };
    for (;;) {
        const int64_t passStartUs = esp_timer_get_time();
        phaseTimed = firmware.platform().cycles(phaseMark[0]);
        uint64_t now = 0;
        if (firmware.platform().nowUs(now)) {
            const L::ReadContext& read = firmware.app().readContext();
            if (tap.watchingProbe()) {
                tap.trackProbeDrop(read, firmware.app().pendingRequest(), firmware.owner().controllerEpoch(), now,
                                  probeDropAvailable());
            }
            // Only the held RPDO2 experiment can grant a target inspection.
            if (read.state == MotorControlCAN::ReadState::ACTIVE && read.kind != L::ReadKind::POSITION_TARGET &&
                !firmware.app().pendingRequest().owner) {
                L::PreparedRead next;
                if (L::nextRead(read, now, next) && next.ready) {
                    const unsigned slot = read.target.channel.binding.endpoint.address - 1;
                    if (slot < E::BENCH_NODES && next.transfer.readEffect == C::SdoReadEffect::UNQUALIFIED &&
                        (next.transfer.operation != grantedOperation[slot] ||
                         next.transfer.step != grantedStep[slot])) {
                        // Configuration and raw acquisition share the channel's grant serial.
                        uint32_t serial = 0, operation = 0;
                        if (!services.lastExperiment(slot, serial, operation) || serial == UINT32_MAX ||
                            !services.authorizeUploadExperiment(slot, next.transfer,
                                                                read.target.nodeGeneration,
                                                                serial + 1, now)) {
                            firmware.evidence().interrupt(now);
                        } else {
                            grantedOperation[slot] = next.transfer.operation;
                            grantedStep[slot] = next.transfer.step;
                        }
                    }
                }
            }
        }
        firmware.service();
        controllerReady = firmware.running();
        occupant();
        phaseEnd(E::PassPhases::FIRMWARE);
        {
            // Backlog S33: right after the owner turn, consume the SYNC slot report that turn
            // finished and admit a due slot, then hand it off now. The console's own SYNC turn
            // comes later in the pass; waiting for it cost up to two passes per slot.
            uint64_t syncNow = 0;
            if (commands && firmware.platform().nowUs(syncNow) && commands->console().serviceSync(syncNow))
                firmware.dispatchAdmitted();
        }
        phaseEnd(E::PassPhases::SYNC_EARLY);
        // After the firmware turn, as every record: each consumes at most one terminal per turn.
        if (raw)
            raw->service(firmware.owner().lastTimeUs());
        if (pdo)
            pdo->service(firmware.owner().lastTimeUs());
        if (discovery)
            discovery->service(firmware.owner().lastTimeUs());
        if (comm)
            comm->service(firmware.owner().lastTimeUs());
        if (heartbeat)
            heartbeat->service(firmware.owner().lastTimeUs());
        if (soak) {
            // After a progression failure the owner's time stops, and the soak still reports.
            uint64_t clock = firmware.owner().lastTimeUs(), sample = 0;
            if (firmware.platform().nowUs(sample) && sample > clock)
                clock = sample;
            soak->service(clock, retainedSize != 0);
        }
        if (route) {
            route->service(firmware.owner().lastTimeUs());
            releaseWork(*route); // Once its record is released and the sessions are idle; else nothing.
        }
        // Tf (fix round f2, F-M6): the backup's typed values, one line per turn, before the route may request
        // 2300=1; it holds, bounded, until the last line has left the output queue.
        if (route && route->backupPrintPending()) {
            char* const backupLine = ownerLine;
            bool last = false;
            if (!backupQueued && route->formatBackupLine(backupCursor, backupLine, 128, &last) &&
                firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(backupLine),
                                                std::strlen(backupLine))) {
                ++backupCursor;
                backupQueued = last;
            } else if (backupQueued && !firmware.platform().stats().outputUsed) {
                route->noteBackupPrinted(firmware.owner().lastTimeUs());
            }
        } else {
            backupCursor = 0;
            backupQueued = false;
        }
        // After the soak, whose reads are the unplug check's traffic. One line per turn, never over a
        // retained response; the watch's state does not wait for output.
        linkWatch.service(firmware.owner().lastTimeUs());
        {
            // After a progression failure the owner's time stops; the run still ends and reports.
            uint64_t clock = firmware.owner().lastTimeUs(), sample = 0;
            if (firmware.platform().nowUs(sample) && sample > clock)
                clock = sample;
            // A finished run's block returns to the internal heap here, after its last line was printed.
            E::serviceMixedRun(mixedRun, archiveAllocator, clock);
        }
        char* const linkLine = ownerLine;
        const size_t linkCapacity = 320;
        if (!retainedSize && linkNext < E::LINK_LINES) {
            if (E::formatLink(firmware, services, linkNext, linkLine, linkCapacity))
                line(firmware, linkLine);
            ++linkNext;
        } else if (!retainedSize && linkWatch.takeLine(linkLine, linkCapacity)) {
            line(firmware, linkLine);
        } else if (!retainedSize && markerCommand.service(firmware.owner().lastTimeUs(), linkLine, linkCapacity)) {
            line(firmware, linkLine);
        } else if (!retainedSize && E::takeMixedLine(mixedRun)) {
            line(firmware, mixedRun->line);
        } else if (!retainedSize && timingNext < TIMING_LINES) {
            formatTiming(timing, timingNext++, linkLine, linkCapacity);
            line(firmware, linkLine);
        }
        // The watch holds its lines while a one-shot response, a record dump, a network listing or
        // an NMT result waits for room: a stream can fill the console alone (2026-11-06, a 10 ms
        // TPDO starved a write record's dump for 15 s). Held frames still count; the flags are the
        // previous turn's, which only delays the hold by one turn.
        if (watch)
            watch->service(firmware.owner().lastTimeUs(),
                           retainedSize != 0 || dumping || networkDump ||
                               (nmtRequest.owner && !nmtReported));
        // Two 100 Hz compact TPDO streams exceed 16 bytes per ~2 ms turn.
        // The ordinary turn already offered 16 bytes: at most 48 more here,
        // without input, idle, waits or CAN work. UART refusal preserves suffixes.
        if (watch && watch->compactActive())
            for (unsigned extra = 0; extra < 3 && firmware.platform().stats().outputUsed; ++extra)
                if (!firmware.platform().drainOutput())
                    break;
        if (capture) {
            // After a progression failure the owner's time stops; the capture then ends at once.
            uint64_t clock = firmware.owner().lastTimeUs(), sample = 0;
            if (!firmware.running() && firmware.platform().nowUs(sample) && sample > clock)
                clock = sample;
            capture->service(clock);
        }
        if (firmware.progressionFailed() && silentLevel != E::TransceiverState::SILENT_REQUESTED)
            driveSilent(nullptr, SILENT_GPIO, true);
        const E::AcquisitionRecord* record = firmware.evidence().record();
        const E::RawEvidenceRecord* rawRecord = raw ? raw->record() : nullptr;
        const E::PdoExperimentRecord* pdoRecord = pdo ? pdo->record() : nullptr;
        const E::RouteRecord* trialRecord = route ? route->record() : nullptr;
        const E::CaptureRecord* captureRecord = capture ? capture->record() : nullptr;
        const E::DiscoveryBenchRecord* discoveryRecord = discovery ? discovery->record() : nullptr;
        const E::CommunicationBenchRecord* commRecord = comm ? comm->record() : nullptr;
        const E::HeartbeatBenchRecord* heartbeatRecord = heartbeat ? heartbeat->record() : nullptr;
        // A D, K or H record, running or held, admits nothing else but inspection and release.
        const bool commissionHeld = discoveryRecord || commRecord || heartbeatRecord;
        // The arena may change occupant only while its occupant holds no record, a soak only once settled and
        // the console's commissioning helper only while it holds nothing (arenaHeld).
        const bool arenaIdle = !arenaHeld();
        auto prepareArena = [&](unsigned kind) {
            return arena.kind() == kind || (arenaIdle && vacateArena());
        };
        auto soakStorage = [&]() {
            E::SoakCallbacks callbacks;
            callbacks.context = &driver;
            callbacks.sample = soakSample;
            E::Soak* s = prepareArena(ARENA_SOAK)
                ? arena.acquire<E::Soak>(ARENA_SOAK, arenaIdle, firmware, services, tap, callbacks,
                                         MOTORCONTROLCAN_SOURCE_REVISION, soakLastTrial) : nullptr;
            occupant();
            return s;
        };
        auto rawStorage = [&]() {
            E::RawEvidence* r =
                prepareArena(ARENA_RAW)
                    ? arena.acquire<E::RawEvidence>(ARENA_RAW, arenaIdle, firmware.owner(), services) : nullptr;
            occupant();
            return r;
        };
        auto pdoStorage = [&]() {
            E::PdoExperiment* r =
                prepareArena(ARENA_PDO)
                    ? arena.acquire<E::PdoExperiment>(ARENA_PDO, arenaIdle, firmware.owner(), services) : nullptr;
            occupant();
            return r;
        };
        auto acquisitionStorage = [&]() {
            E::AcquisitionRecord* r = prepareArena(ARENA_ACQUISITION)
                ? arena.acquire<E::AcquisitionRecord>(ARENA_ACQUISITION, arenaIdle) : nullptr;
            occupant();
            return r;
        };
        auto routeRecordStorage = [&]() {
            E::RouteRecord* r = prepareArena(ARENA_ROUTE)
                ? arena.acquire<E::RouteRecord>(ARENA_ROUTE, arenaIdle) : nullptr;
            occupant();
            return r;
        };
        const bool commissionTerminal = (discoveryRecord && discoveryRecord->terminal) ||
                                        (commRecord && commRecord->terminal) ||
                                        (heartbeatRecord && heartbeatRecord->terminal);
        if (nmtRequest.owner && !nmtReported) {
            const auto* result = firmware.owner().nmtResult(nmtRequest);
            if (result) {
                char out[220];
                formatLine(
                    out, sizeof out,
                    "NMT request=%lu target=%lu cmd=%u outcome=%u possible=%u txConfirmed=%u "
                    "completed=%llu admitted=%llu; retained; network observation separate\n",
                    static_cast<unsigned long>(result->transfer.request),
                    static_cast<unsigned long>(result->transfer.target.binding.endpoint.address),
                    unsigned(result->transfer.command), unsigned(result->outcome),
                    unsigned(result->transmissionPossible), unsigned(result->transmissionConfirmed),
                    static_cast<unsigned long long>(result->completedUs),
                    static_cast<unsigned long long>(nmtAdmittedUs));
                nmtReported = firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(out),
                                                              std::strlen(out));
            }
        }
        // A paired arming's summary is one line(), which drops a line while another is retained: it waits.
        const bool pairRecord = trialRecord && E::isArmingPair(trialRecord->plan.kind);
        if (((record && record->terminal) || (rawRecord && rawRecord->terminal) ||
             (pdoRecord && pdoRecord->terminal) || (trialRecord && trialRecord->terminal) ||
             (captureRecord && captureRecord->terminal) || commissionTerminal) &&
            !reported && !dumping && !(pairRecord && retainedSize)) {
            reported = true;
            if (!trialRecord) {
                services.clearUploadExperiment(0);
                services.clearUploadExperiment(1);
            }
            // A paired arming (Ta, Te): one summary line now, and the record retained for `d`. Its dump would
            // hold every console reply behind it for seconds, while both armings' age caps run (2026-11-16:
            // a single arming's dump took about 2.7 s against a 3.15 s cap). Nothing of it is discarded:
            // `r` is refused until `d` has dumped it.
            if (pairRecord) {
                pairUndumped = true;
                // Off the task stack: the main loop's frame is part of the console's measured chain.
                char* const summary = ownerLine;
                formatLine(summary, 256,
                           "TRIAL_PAIR id=%lu nodes=%u,%u route=%s failure=%u why=%s terminals=%u traffic=%u "
                           "lost=%u; full record retained: d dumps it, r only after that\n",
                           static_cast<unsigned long>(trialRecord->plan.trial), unsigned(trialRecord->plan.node),
                           unsigned(trialRecord->pairedNode), E::routeName(trialRecord->plan.kind),
                           unsigned(trialRecord->failure), trialRecord->why, unsigned(trialRecord->terminalCount),
                           unsigned(trialRecord->trafficCount), unsigned(trialRecord->evidenceLost));
                line(firmware, summary);
            } else {
                dumping = true;
                dumpCursor = 0;
            }
        }
        flushResponse(firmware);
        uint8_t command = 0;
        const bool soakActive = soak && soak->active();
        if (soakCollecting && firmware.platform().nowUs(now) && now - soakCollectUs > 2000000) {
            soakCollecting = false;
            line(firmware, "SOAK_REFUSED reason=incomplete; no work\n");
        }
        if (trialCollecting && firmware.platform().nowUs(now) && now - trialCollectUs > 2000000) {
            trialCollecting = false;
            line(firmware, "TRIAL_REFUSED reason=incomplete; no work\n");
        }
        if (pdoCollecting && firmware.platform().nowUs(now) && now - pdoCollectUs > 2000000) {
            pdoCollecting = false;
            line(firmware, "PDO_LINE refused reason=incomplete; no work\n");
        }
        // A trial record, active or retained, admits nothing else but inspection and release.
        const bool trialHeld = trialRecord != nullptr;
        // A capture collecting, its record held or its gate still closed: only p, s, n, d, r and
        // the C0 stop line are served; whole lines are still collected and then refused.
        const char* captureBlock = capture ? capture->blocking() : nullptr;
        // The shared console's turn, after the firmware's and every bench record's (BenchConsole.h).
        // wire: the bench holds or may use the owner, and the console refuses all but inspection.
        // Its records wait while a bench record dump, listing, one-shot response or NMT result does.
        // A terminal, settled arming record holds only its dump: the console's motion it armed may run.
        // The policy is BenchConsole.h's, which the native console suite drives too.
        E::BenchHolds holds;
        holds.trial = trialRecord;
        holds.records = record || rawRecord || pdoRecord || commissionHeld;
        // Prompt 63 item 6: a mixed-frame run holds the raw domain like a record until it deactivates it.
        holds.records = holds.records || E::mixedRunActive(mixedRun) || E::mixedRunHolding(mixedRun);
        holds.soak = soakActive;
        holds.nmt = nmtRequest.owner != nullptr;
        holds.nmtUnreported = !nmtReported;
        holds.capture = captureBlock != nullptr;
        holds.dumping = dumping;
        holds.listing = networkDump;
        holds.retained = retainedSize != 0;
        holds.controller = controllerReady;
        const E::BenchActivity activity = E::benchActivity(holds);
        phaseEnd(E::PassPhases::RECORDS);
        if (commands && firmware.platform().nowUs(now)) {
            if (commands->expire(now))
                line(firmware, "CONSOLE_REFUSED reason=incomplete; no work\n");
            commands->service(now, activity);
            // An arming's or a startup axis's handoff line, as a one-shot response once the retained one has gone
            // and no console record is half handed over to the UART queue, which the line would split.
            if (commands->notice() && !retainedSize && !commands->outputPending()) {
                line(firmware, commands->notice());
                commands->clearNotice();
            }
            // Checked startup: the startup table's console axes, without a T arming, given back after `startup
            // end`; nothing is sent.
            followStartupAxes(firmware, services, driver, route, *commands, now);
        }
        phaseEnd(E::PassPhases::CONSOLE);
        // The console retains an operation, traces or scans: the bench admits no owner work of its own.
        const auto io = firmware.platform().stats();
        if (!retainedSize && !io.inputUsed && !io.outputUsed && (!commands || !commands->outputPending())) {
            if (dumping)
                dumping = archivedDump      ? dumpTrial(firmware, *archivedDump, dumpCursor)
                          : trialRecord       ? dumpTrial(firmware, *route, dumpCursor)
                          : pdoRecord       ? dumpPdo(firmware, *pdo, dumpCursor)
                          : rawRecord       ? dumpRaw(firmware, *raw, dumpCursor)
                          : captureRecord   ? dumpCapture(firmware, *capture, dumpCursor)
                          : discoveryRecord ? dumpLines(firmware, *discovery, dumpCursor)
                          : commRecord      ? dumpLines(firmware, *comm, dumpCursor)
                          : heartbeatRecord ? dumpLines(firmware, *heartbeat, dumpCursor)
                                            : dump(firmware, dumpCursor);
            else if (networkDump)
                networkDump = dumpNetwork(firmware, services, networkCursor);
            if (!dumping) archivedDump = nullptr;
        }
        const bool consoleHeld = commands && commands->holds();
        holds.console = consoleHeld;
        // An input loss: the platform's ring was full and dropped the newest bytes. As ProbeConsole does
        // after a loss, every buffered byte predates it and is retired unserved, the line open at the
        // boundary is dropped with its own refusal, and input is discarded through the next line end. A
        // console line's refusal names its @ID when that prefix arrived whole (BenchConsole::abandon).
        if (firmware.platform().nowUs(now) && firmware.platform().takeInputLoss()) {
            pendingByte = false;
            char open = consoleDiscard ? '#'
                        : commands && commands->collecting() ? '@'
                        : trialCollecting                    ? 'T'
                        : soakCollecting                     ? 'S'
                        : pdoCollecting                      ? 'N'
                                                             : 0;
            consoleDiscard = trialCollecting = soakCollecting = pdoCollecting = false;
            uint8_t byte = 0;
            for (unsigned n = 0; n < E::ProbePlatform::INPUT_CAPACITY && firmware.platform().takeInput(byte); ++n) {
                if (byte == '\r' || byte == '\n') {
                    if (commands && commands->collecting())
                        (void)commands->abandon(); // A whole line before the boundary: retired too.
                    open = 0;
                    continue;
                }
                if (!open) // A single-byte command is retired; a line start opens that line.
                    open = byte == '@' ? (commands ? '@' : '#')
                           : byte == 'T' || byte == 'S' ? char(byte)
                           : byte && std::strchr("NPRWECDKHJ", byte) ? 'N'
                                                            : 0;
                if (open == '@')
                    (void)commands->take(byte, now, activity); // No line end: only its @ID prefix is kept.
            }
            lossReport = open == '@'   ? commands->abandon()
                         : open == '#' ? "CONSOLE_REFUSED reason=input-loss; no work\n"
                         : open == 'T' ? "TRIAL_REFUSED reason=input-loss; no work\n"
                         : open == 'S' ? "SOAK_REFUSED reason=input-loss; no work\n"
                         : open == 'N' ? "PDO_LINE refused reason=input-loss; no work\n"
                                       : "INPUT_LOST; buffered input retired through the next line end, no work\n";
            lineDiscard = true;
            lineDiscardUs = now;
        }
        if (lossReport && !retainedSize) {
            line(firmware, lossReport);
            lossReport = nullptr;
        }
        if (lineDiscard && firmware.platform().nowUs(now) && now - lineDiscardUs > 2000000)
            lineDiscard = false;
        // The shared console has independent reserved result storage. Its stops can enter while
        // a bench response is retained. A new bench command waits for its own reply reservation.
        if (!pendingByte) pendingByte = firmware.platform().takeInput(heldByte);
        if (pendingByte && !lossReport && (!retainedSize || heldByte == '@' || (commands && commands->collecting()))) {
            command = heldByte;
            pendingByte = false;
            // Typed sessions and raw collectors share each channel's retained grant history.
            // Releasing their records never makes an earlier operation identity reusable.
            for (unsigned node = 1; node <= E::BENCH_NODES; ++node)
                E::refreshExperimentIds(services, node, acquisition, pdoGrant[node - 1]);
            char (&output)[sizeof retainedResponse] = ownerLine;
            if (lineDiscard) {
                uint8_t byte = command;
                do {
                    lineDiscardUs = now;
                    lineDiscard = byte != '\r' && byte != '\n';
                } while (lineDiscard && firmware.platform().takeInput(byte));
            } else if (consoleDiscard || (commands && commands->collecting())) {
                // One `@` line, drained whole: no byte of it is a bench command.
                const bool discarding = consoleDiscard;
                E::ConsoleInput taken = E::ConsoleInput::COLLECTING;
                uint8_t byte = command;
                do {
                    if (discarding)
                        consoleDiscard = byte != '\r' && byte != '\n';
                    else
                        taken = commands->take(byte, now, activity);
                } while ((discarding ? consoleDiscard : taken == E::ConsoleInput::COLLECTING) &&
                         firmware.platform().takeInput(byte));
                if (discarding && !consoleDiscard)
                    line(firmware, "CONSOLE_REFUSED reason=memory; no work\n");
                else if (!discarding && taken == E::ConsoleInput::REFUSED)
                    line(firmware, commands->reply());
            } else if (trialCollecting) {
                bool ended = false;
                uint8_t byte = command;
                do {
                    if (byte == '\r' || byte == '\n') {
                        ended = true;
                        break;
                    }
                    if (trialLength < sizeof trialText)
                        trialText[trialLength] = char(byte);
                    if (trialLength <= sizeof trialText)
                        ++trialLength;
                } while (firmware.platform().takeInput(byte));
                if (ended) {
                    trialCollecting = false;
                    size_t body = 0;
                    E::RoutePlan plan;
                    char action = 0;
                    unsigned node = 0;
                    uint32_t trial = 0;
                    const char* refusal = trialLength > sizeof trialText ? "length" :
                        !E::checkRouteIntegrity(trialText, trialLength, body) ? "crc" : nullptr;
                    if (!refusal && E::parseTrialControl(trialText, body, action, node, trial)) {
                        const unsigned slot = unsigned(firmware.nodes().slotFor(node));
                        auto* archive = slot < E::BENCH_ROUTE_SLOTS && archives[slot].memory ? &archives[slot] : nullptr;
                        const bool live = trialRecord && trialRecord->terminal && trialRecord->plan.node == node &&
                                          trialRecord->plan.trial == trial;
                        const bool saved = archive && archive->rows.trial == trial;
                        refusal = "record";
                        if (live && action == 'd' && !dumping && !route->sealExport(node, trial, archiveAllocator)) {
                            refusal = "record-export-storage";
                        } else if ((live || saved) && action == 'd' && !dumping) {
                            dumping = true;
                            archivedDump = saved ? archive : nullptr;
                            dumpCursor = 0;
                            if (live) pairUndumped = false;
                            refusal = nullptr;
                        } else if (saved && action == 'r' && archivedDump != archive) {
                            archive->release(archiveAllocator);
                            refusal = nullptr;
                        } else if (live && action == 'r' && !pairUndumped && (!dumping || archivedDump) && route->release()) {
                            refusal = nullptr;
                        }
                        if (!refusal)
                            formatLine(output, sizeof output, "%s trial node=%u trial=%lu\n",
                                       action == 'd' ? "DUMP" : "RELEASED", node, static_cast<unsigned long>(trial));
                    } else if (!refusal && !E::parseRouteCommand(trialText, body, plan)) {
                        refusal = "parse";
                    } else if (!refusal) {
                        node = plan.node;
                        trial = plan.trial;
                        const unsigned slot = unsigned(firmware.nodes().slotFor(node));
                        E::BenchHolds scope = holds;
                        scope.console = commands && (commands->scanning() || commands->axisHeld(node));
                        scope.trial = nullptr;
                        scope.dumping = dumping && !archivedDump && !trialRecord;
                        refusal = E::startupBenchRefusal(commands && commands->console().startupEngaged(), 'T', true);
                        if (!refusal)
                            refusal = E::trialLineRefusal(scope);
                        if (!refusal && (!firmware.nodes().controlled(slot) || archives[slot].memory))
                            refusal = "record";
                        if (!refusal && E::isArmingPair(plan.kind))
                            for (const auto& saved : archives)
                                if (saved.memory) refusal = "record";
                        if (!refusal && trialRecord) {
                            const unsigned old = unsigned(firmware.nodes().slotFor(trialRecord->plan.node));
                            if (slot == old || !trialRecord->terminal || pairUndumped || E::isArmingPair(plan.kind))
                                refusal = "record";
                            else if (!route->archive(archives[old], archiveAllocator)) refusal = "record-memory-or-busy";
                            else if (dumping && !archivedDump) archivedDump = &archives[old];
                        }
                        if (!refusal && commissioningPinned())
                            refusal = "commissioning";
                        if (!refusal)
                            refusal = firmware.platform().nowUs(now)
                                          ? startRoute(firmware, services, driver, route, commands, plan, now, routeRecordStorage())
                                          : "state";
                        if (!refusal) {
                            reported = false;
                            const E::RouteRecord& admitted = *route->record();
                            formatLine(output, sizeof output,
                                       "TRIAL admitted route=%s node=%u trial=%lu motion=%u case=%u; "
                                       "finite typed route, no retry\n",
                                       E::routeName(admitted.plan.kind), unsigned(admitted.plan.node),
                                       static_cast<unsigned long>(admitted.plan.trial),
                                       unsigned(admitted.motionTotal), unsigned(admitted.caseCount));
                        }
                    }
                    if (refusal) {
                        if (node)
                            formatLine(output, sizeof output, "TRIAL_REFUSED reason=%s node=%u trial=%lu; no work\n",
                                       refusal, node, static_cast<unsigned long>(trial));
                        else formatLine(output, sizeof output, "TRIAL_REFUSED reason=%s; no work\n", refusal);
                    }
                    line(firmware, output);
                }
            } else if (pdoCollecting) {
                bool ended = false;
                uint8_t byte = command;
                do {
                    if (byte == '\r' || byte == '\n') {
                        ended = true;
                        break;
                    }
                    if (pdoLength < sizeof pdoText)
                        pdoText[pdoLength] = char(byte);
                    if (pdoLength <= sizeof pdoText)
                        ++pdoLength;
                } while (firmware.platform().takeInput(byte));
                if (ended) {
                    pdoCollecting = false;
                    E::PdoCommand parsed;
                    const bool parsedPdo = pdoLength <= sizeof pdoText &&
                                           E::parsePdoCommand(pdoText, pdoLength, parsed);
                    if (!parsedPdo) {
                        line(firmware, "PDO_LINE refused reason=syntax; no work\n");
                    } else if (parsed.kind == E::PdoCommandKind::CAPTURE && !parsed.capture) {
                        line(firmware, capture && capture->requestStop()
                                           ? "CAP_STOPPING; the record follows; nothing sent\n"
                                           : "CAP_STOP refused; none running\n");
                    } else if (parsed.kind == E::PdoCommandKind::CAPTURE) {
                        // The owner, adapter and tap evidence is checked by begin itself; here only
                        // the bench's own activities, each of which can still send or share the ring.
                        const char* refusal = captureBlock ? "busy" : consoleHeld ? "console" : "state";
                        if (!captureBlock && !consoleHeld && controllerReady && !soakActive && !trialHeld &&
                            !(watch && watch->active()) && !dumping && !networkDump &&
                            !nmtRequest.owner && !record && !rawRecord && !pdoRecord &&
                            !commissionHeld && firmware.platform().nowUs(now)) {
                            if (!capture)
                                capture = captureStorage(firmware, services, tap, driver);
                            refusal = "memory";
                            if (capture) {
                                E::CapturePlan plan;
                                plan.id = parsed.capture;
                                plan.seconds = parsed.seconds;
                                plan.frames = parsed.frames;
                                const E::CaptureAdmission admitted = capture->begin(plan, now);
                                refusal = admitted == E::CaptureAdmission::ACCEPTED
                                              ? nullptr
                                              : E::captureAdmissionName(admitted);
                            }
                        }
                        if (refusal) {
                            formatLine(output, sizeof output, "CAP refused reason=%s; no work\n",
                                       refusal);
                        } else {
                            reported = false;
                            formatLine(output, sizeof output,
                                       "CAP admitted cap=%lu seconds=%lu frames=%u gpio=%d "
                                       "silentHigh=1; TX gate closed, silent level requested, "
                                       "nothing sent\n",
                                       static_cast<unsigned long>(parsed.capture),
                                       static_cast<unsigned long>(parsed.seconds),
                                       unsigned(parsed.frames), SILENT_GPIO);
                        }
                        line(firmware, output);
                    } else if (captureBlock) {
                        // The watch shares the capture's tap ring; every other line can send.
                        line(firmware, "PDO_LINE refused reason=capture; no work\n");
                    } else if (parsed.kind == E::PdoCommandKind::WATCH) {
                        if (!parsed.seconds) {
                            line(firmware, watch && watch->requestStop()
                                               ? "PDOW_STOPPING; final summaries follow\n"
                                               : "PDOW_STOP refused; none running\n");
                        } else {
                            if (!watch)
                                watch = watchStorage(firmware, tap);
                            const char* refusal = "memory";
                            if (watch && firmware.platform().nowUs(now)) {
                                switch (watch->begin(parsed.seconds, now, parsed.compact)) {
                                case E::PdoWatchAdmission::ACCEPTED:
                                    refusal = nullptr;
                                    break;
                                case E::PdoWatchAdmission::BUSY:
                                    refusal = "busy";
                                    break;
                                default:
                                    refusal = "invalid";
                                }
                            }
                            if (refusal)
                                formatLine(output, sizeof output,
                                           "PDOW refused reason=%s; no work\n", refusal);
                            else
                                formatLine(output, sizeof output,
                                           "PDOW admitted seconds=%lu; copies received frames, "
                                           "sends nothing\n",
                                           static_cast<unsigned long>(parsed.seconds));
                            line(firmware, output);
                        }
                    } else if (soakActive || trialHeld || commissionHeld) {
                        line(firmware, "PDO_LINE refused reason=active; no work\n");
                    } else if (consoleHeld) {
                        // D, K, H, E, N, R and W all admit owner work.
                        line(firmware, "PDO_LINE refused reason=console; no work\n");
                    } else if (parsed.kind == E::PdoCommandKind::DISCOVER) {
                        // Both configured slots, through the firmware's own app and owner; the
                        // scan sends uploads only in p and i modes and nothing in o.
                        const char* refusal = "state";
                        if (controllerReady && !dumping && !networkDump && !nmtRequest.owner &&
                            !record && !rawRecord && !pdoRecord && acquisition != UINT32_MAX &&
                            firmware.platform().nowUs(now)) {
                            refusal = "route";
                            if (ensureFixtureRoutes(firmware, configured, now)) {
                                discovery = prepareArena(ARENA_DISCOVERY) ? arena.acquire<E::DiscoveryBench>(
                                    ARENA_DISCOVERY, arenaIdle, firmware.app(), firmware.owner(),
                                    services) : nullptr;
                                occupant();
                                refusal = discovery ? nullptr : "memory";
                                if (!refusal) {
                                    E::DiscoveryBenchRequest request;
                                    request.id = acquisition + 1;
                                    request.mode = E::DiscoveryMode(parsed.discovery);
                                    request.seconds = parsed.seconds;
                                    request.select = parsed.select;
                                    request.expect = parsed.expect;
                                    // The running controller's: `c` started it at BENCH_BITRATE, a console
                                    // `bitrate reopen` may have reopened it at another since.
                                    request.bitrate = firmware.transport().bitrate();
                                    refusal = discovery->begin(request, now);
                                }
                            }
                        }
                        if (refusal) {
                            formatLine(output, sizeof output, "DISC refused reason=%s; no work\n",
                                       refusal);
                        } else {
                            ++acquisition;
                            reported = false;
                            formatLine(output, sizeof output,
                                       "DISC admitted mode=%u seconds=%lu select=%u expect=%u; "
                                       "uploads only, selection sends nothing; no retry\n",
                                       unsigned(parsed.discovery),
                                       static_cast<unsigned long>(parsed.seconds),
                                       unsigned(parsed.select), unsigned(parsed.expect));
                        }
                        line(firmware, output);
                    } else if (parsed.kind == E::PdoCommandKind::COMMUNICATION ||
                               parsed.kind == E::PdoCommandKind::HEARTBEAT) {
                        // Grants as R, W and E: from this slot's next grant, 95 or 3 of them.
                        const bool reads = parsed.kind == E::PdoCommandKind::COMMUNICATION;
                        const unsigned slot = parsed.node - 1;
                        const uint32_t operations = reads ? 18 : 2, fields = reads ? 95 : 3;
                        const uint64_t window = reads ? 15000000 : 5000000;
                        const char* refusal = "state";
                        if (controllerReady && !dumping && !networkDump && !nmtRequest.owner &&
                            !record && !rawRecord && !pdoRecord &&
                            acquisition <= UINT32_MAX - operations &&
                            pdoGrant[slot] <= UINT32_MAX - fields && firmware.platform().nowUs(now) &&
                            now <= UINT64_MAX - window) {
                            refusal = "route";
                            if (ensureRoute(firmware, parsed.node, configured[slot], now)) {
                                refusal = "memory";
                                if (reads && prepareArena(ARENA_COMM) && (comm = arena.acquire<E::CommunicationReads>(
                                                  ARENA_COMM, arenaIdle, firmware.owner(), services))) {
                                    E::CommunicationBenchRequest request;
                                    request.id = acquisition + 1;
                                    request.node = parsed.node;
                                    request.firstGrant = pdoGrant[slot] + 1;
                                    request.deadlineUs = now + window;
                                    occupant();
                                    refusal = comm->begin(request, now);
                                } else if (!reads && prepareArena(ARENA_HEARTBEAT) &&
                                           (heartbeat = arena.acquire<E::HeartbeatCommission>(
                                                ARENA_HEARTBEAT, arenaIdle, firmware.owner(), services))) {
                                    E::HeartbeatBenchRequest request;
                                    request.id = acquisition + 1;
                                    request.node = parsed.node;
                                    request.producerTimeRaw = parsed.producerTime;
                                    request.firstGrant = pdoGrant[slot] + 1;
                                    request.deadlineUs = now + window;
                                    occupant();
                                    refusal = heartbeat->begin(request, now);
                                }
                            }
                        }
                        if (refusal) {
                            formatLine(output, sizeof output, "%s refused reason=%s; no work\n",
                                       reads ? "COMM" : "HB", refusal);
                        } else {
                            acquisition += operations;
                            pdoGrant[slot] += fields;
                            reported = false;
                            if (reads)
                                formatLine(output, sizeof output,
                                           "COMM admitted node=%u groups=18 uploads=95; typed reads "
                                           "only, no write; no retry\n",
                                           unsigned(parsed.node));
                            else
                                formatLine(output, sizeof output,
                                           "HB admitted node=%u raw=%u; exact baseline 0, one "
                                           "1017:00 write, exact readback; no save, reset or "
                                           "retry\n",
                                           unsigned(parsed.node), unsigned(parsed.producerTime));
                        }
                        line(firmware, output);
                    } else if (parsed.kind == E::PdoCommandKind::CONFIGURE ||
                               parsed.kind == E::PdoCommandKind::TRANSMISSION_TYPE) {
                        const bool type = parsed.kind == E::PdoCommandKind::TRANSMISSION_TYPE;
                        // Grant sequencing as R and W: nineteen from this slot's next grant.
                        const unsigned slot = parsed.node - 1;
                        const bool accepted =
                            controllerReady && !pdoRecord && !dumping && !networkDump &&
                            !nmtRequest.owner && !record && !rawRecord &&
                            acquisition < UINT32_MAX - 1 && pdoGrant[slot] <= UINT32_MAX - 19 &&
                            firmware.platform().nowUs(now) &&
                            startConfig(firmware, services, pdoStorage(), configured[slot], parsed.node,
                                        type ? parsed.transmissionType : parsed.eventTimer, acquisition + 1, pdoGrant[slot] + 1,
                                        now, type);
                        if (accepted) {
                            acquisition += 2;
                            pdoGrant[slot] += 19;
                            reported = false;
                            formatLine(output, sizeof output,
                                       "PDO_CONFIG admitted node=%u raw=%u; TPDO1 explicit raw "
                                       "only: nine exact reads, one write, nine exact reads; no "
                                       "retry\n",
                                       unsigned(parsed.node), unsigned(type ? parsed.transmissionType : parsed.eventTimer));
                        } else {
                            formatLine(output, sizeof output, "PDO_CONFIG refused; no work\n");
                        }
                        line(firmware, output);
                    } else if (parsed.kind == E::PdoCommandKind::NMT) {
                        const bool accepted =
                            acquisition != UINT32_MAX && controllerReady && !dumping &&
                            !networkDump && !rawRecord && !record && !pdoRecord &&
                            !nmtRequest.owner &&
                            admitNmt(firmware, services, parsed.node - 1,
                                     C::NmtCommand(parsed.nmt), acquisition + 1, nmtRequest,
                                     nmtAdmittedUs);
                        if (accepted) {
                            ++acquisition;
                            nmtReported = false;
                            formatLine(output, sizeof output,
                                       "NMT admitted node=%u cmd=%u; addressed, no drive-stop "
                                       "claim; network observation separate\n",
                                       unsigned(parsed.node), unsigned(parsed.nmt));
                            line(firmware, output);
                        } else {
                            line(firmware, "NMT refused; no work\n");
                        }
                    } else {
                        const bool write = parsed.kind == E::PdoCommandKind::WRITE;
                        const unsigned slot = parsed.node - 1;
                        const uint32_t fields = write ? 3 : 9;
                        const bool accepted =
                            controllerReady && !pdoRecord && !dumping && !networkDump &&
                            !nmtRequest.owner && acquisition != UINT32_MAX &&
                            pdoGrant[slot] <= UINT32_MAX - fields &&
                            firmware.platform().nowUs(now) &&
                            identity(firmware, services, rawStorage(), true, parsed.node,
                                     configured[slot], acquisition + 1, now, false, E::RawEvidenceInventory::IDENTITY_NETWORK,
                                     &parsed, pdoGrant[slot] + 1);
                        if (accepted) {
                            ++acquisition;
                            pdoGrant[slot] += fields;
                            reported = false;
                        }
                        if (!accepted)
                            formatLine(output, sizeof output, "%s refused; no work\n",
                                       write ? "PDO_WRITE" : "PDO_READ");
                        else if (write)
                            formatLine(output, sizeof output,
                                       "PDO_WRITE admitted node=%u set=%u sub=%u baseline=%lu "
                                       "value=%lu; exact read, one write, exact readback; no "
                                       "retry\n",
                                       unsigned(parsed.node), unsigned(parsed.set),
                                       unsigned(parsed.subindex),
                                       static_cast<unsigned long>(parsed.baseline),
                                       static_cast<unsigned long>(parsed.value));
                        else
                            formatLine(output, sizeof output,
                                       "PDO_READ admitted node=%u dir=%c set=%u; nine uploads, "
                                       "no write\n",
                                       unsigned(parsed.node), parsed.transmit ? 't' : 'r',
                                       unsigned(parsed.set));
                        line(firmware, output);
                    }
                }
            } else if (soakCollecting) {
                if (command != '\r' && command != '\n') {
                    if (soakLength < sizeof soakText)
                        soakText[soakLength] = char(command);
                    ++soakLength;
                } else {
                    soakCollecting = false;
                    const char* refusal = "active";
                    if (!soakActive) {
                        const bool pinned = commissioningPinned();
                        refusal = consoleHeld ? "console" : captureBlock ? "capture" : pinned ? "commissioning" : "state";
                        if (!consoleHeld && !captureBlock && !pinned && soakLength <= sizeof soakText && controllerReady && !dumping &&
                            !networkDump && !nmtRequest.owner && !record && !rawRecord &&
                            !pdoRecord && !trialHeld && !commissionHeld &&
                            firmware.platform().nowUs(now))
                            refusal = startSoak(firmware, soak, soakStorage, configured, soakText, soakLength,
                                                now);
                    }
                    if (refusal) {
                        formatLine(output, sizeof output, "SOAK_REFUSED reason=%s; no work\n",
                                   refusal);
                        line(firmware, output);
                    }
                }
            } else if (route && route->inputReviewNode() && !route->active() &&
                       command != 'T' && command != '@' && command != 'p' && command != 'd' && command != 'r' &&
                       command != 'A' && command != 'M' && command != 'n') {
                // An uncertain input edit fences new console/PDO/bench work until an operator reviews
                // the retained baseline. Consume multi-byte requests whole so their payload cannot dispatch.
                lineDiscard = command == 'S' || command == 'N' || command == 'P' ||
                              command == 'R' || command == 'W' || command == 'E' || command == 'C' ||
                              command == 'D' || command == 'K' || command == 'H' || command == 'J';
                lineDiscardUs = now;
                line(firmware, "REFUSED reason=input-review; no work\n");
            } else if (command == '@') {
                // A console line, in every bench state: before any hold below could refuse its first
                // byte and then serve the rest of the line as bench commands.
                openConsole();
                if (commands)
                    commands->take(command, now, activity);
                else
                    consoleDiscard = true;
            } else if (E::startupBenchRefusal(commands && commands->console().startupEngaged(), command)) {
                // Checked application mode uses the shared runtime only. Do not let the raw
                // experimental bench producer bypass its startup/reboot gate. The startup table's
                // console axes are attached without an arming (followStartupAxes).
                lineDiscard = command == 'T' || command == 'S' || command == 'N' || command == 'P' ||
                              command == 'R' || command == 'W' || command == 'E' || command == 'C' ||
                              command == 'D' || command == 'K' || command == 'H' || command == 'J';
                lineDiscardUs = now;
                line(firmware, "REFUSED reason=startup-policy; use shared console\n");
            } else if (E::mixedRunActive(mixedRun) && command != 'p' && command != 's' && command != 'L' &&
                       command != '\r' && command != '\n') {
                // Prompt 63 item 6: until its end line the mixed-frame run admits only inspection. A refused
                // line command is consumed whole, so that none of its bytes is served as a command.
                lineDiscard = command == 'T' || command == 'S' || command == 'N' || command == 'P' ||
                              command == 'R' || command == 'W' || command == 'E' || command == 'C' ||
                              command == 'D' || command == 'K' || command == 'H' || command == 'J';
                lineDiscardUs = now;
                line(firmware, "MIXED_ACTIVE refused; only p, s and L until MIXED end, no work\n");
            } else if (command == 'X') {
                line(firmware, soak && soak->requestStop()
                                   ? "SOAK_STOPPING; a started read settles first\n"
                                   : "SOAK_STOP refused; none running\n");
            } else if (command == 'S') {
                soakCollecting = true;
                soakLength = 0;
                soakCollectUs = firmware.platform().nowUs(now) ? now : 0;
            } else if (command == 'N' || command == 'P' || command == 'R' || command == 'W' ||
                       command == 'E' || command == 'C' || command == 'D' || command == 'K' ||
                       command == 'H' || command == 'J') {
                // A soak or a trial admits only the watch line; the collector refuses the rest.
                pdoCollecting = true;
                pdoText[0] = char(command);
                pdoLength = 1;
                pdoCollectUs = firmware.platform().nowUs(now) ? now : 0;
            } else if (command == '[') {
                const auto resources = firmware.owner().resources();
                const bool idle = controllerReady && probeDropAvailable() && !consoleHeld && !trialHeld &&
                    !dumping && !networkDump && !resources.syncPending && !resources.syncTxPending &&
                    resources.interfaceState == O::InterfaceState::AVAILABLE &&
                    !resources.inhibited && !resources.recoveryPending && !resources.syncArmed &&
                    !resources.queued && !resources.active && !resources.retained && !resources.reservations &&
                    firmware.nodes().slotFor(1) == 0 && firmware.nodes().controlled(0);
                line(firmware, idle && tap.armProbeDrop(firmware.owner().controllerEpoch(), now, services.acceptedCorrelation(0))
                    ? "PROBE_DROP armed node=1 index=1000:00 windowUs=10000000; no work sent\n"
                    : "PROBE_DROP refused reason=busy-route-or-used; no work sent\n");
            } else if (command == ']') {
                const auto& d = tap.probeDrop();
                const auto& f = d.reply;
                const auto* b = f.frame.data;
                formatLine(output, sizeof output, "PROBE_DROP status phase=%u epoch=%lu acceptedAtArm=%u orderedPremise=1 op=%lu slot=%u ticket=%lu "
                    "serial=%lu handoffTurnUs=%llu excluded=%u rxId=%lx data=%02x%02x%02x%02x%02x%02x%02x%02x "
                    "exact=%u receivedUs=%llu bounds=%u earliest=%llu latest=%llu consumedUs=%llu\n",
                    unsigned(d.phase), (unsigned long)d.epoch, unsigned(d.acceptedAtArm), (unsigned long)d.operation, unsigned(d.ticket.slot),
                    (unsigned long)d.ticket.generation, (unsigned long)d.serial, (unsigned long long)d.handoffTurnUs,
                    unsigned(d.phase == E::ProbeDrop::DROPPED), (unsigned long)f.frame.id, unsigned(b[0]), unsigned(b[1]),
                    unsigned(b[2]), unsigned(b[3]), unsigned(b[4]), unsigned(b[5]), unsigned(b[6]), unsigned(b[7]),
                    unsigned(f.receivedTimeKnown), (unsigned long long)f.receivedUs, unsigned(f.receiveBoundsKnown),
                    (unsigned long long)f.receivedEarliestUs, (unsigned long long)f.receivedLatestUs, (unsigned long long)d.consumedUs);
                line(firmware, output);
            } else if (command == 'x') {
                // Close the idle route sessions (backlog S15), so that K, H and the raw and PDO
                // experiments can reserve those nodes again in this boot. Sends nothing; not a stop.
                // Its own reply in every state: no T line, PDO line or soak line contains an x.
                uint8_t closed = 0;
                const char* refusal = consoleHeld ? "console" : "state";
                if (!consoleHeld && !captureBlock && !soakActive && !dumping && !networkDump &&
                    !nmtRequest.owner && !record && !rawRecord && !pdoRecord && !commissionHeld)
                    refusal = route ? route->closeSessions(closed) : "none";
                E::formatSessionsLine(route, refusal, closed, output, sizeof output);
                line(firmware, output);
            } else if (command == 'u') {
                // 2026-12-10: give each console axis's heap blocks back (BenchConsole::disarmAxis), then the console's
                // own three blocks, about 35 KB, once no axis is left and it holds nothing (BenchConsole::close), so
                // that T routes that need RouteWork and the soak find the heap again in this boot. Sends nothing and is
                // no stop, release or disable; route sessions, fences and holds stay. An axis that holds anything
                // stays, with its reason; a later arming places it again. The console reports console=closed, or
                // console=kept:REASON with close's reason; after a close the next `o` or `@` places a new console.
                // "DISARM freed" when no table node keeps an axis, "DISARM kept" when one does. A single byte with no
                // T line, PDO line or soak line containing it; the states above that refuse those lines (soak, trial,
                // capture, mixed run) refuse it too.
                if (!commands) {
                    line(firmware, "DISARM refused reason=no-console; nothing sent\n");
                } else {
                    const char* results[E::BENCH_ROUTE_SLOTS] = {};
                    unsigned nodes[E::BENCH_ROUTE_SLOTS] = {}; // The table's nodes, read while the console exists.
                    bool kept = false;
                    for (unsigned slot = 0; slot < E::BENCH_ROUTE_SLOTS; ++slot) {
                        nodes[slot] = commands->nodeAt(slot);
                        results[slot] = nodes[slot] ? commands->disarmAxis(nodes[slot]) : nullptr;
                        kept = kept || (results[slot] && std::strcmp(results[slot], "none") != 0);
                    }
                    // Refused, with its reason, while any axis stays or the console holds anything; on success
                    // commands is null and the runtime executor, which borrowed the console, ends too.
                    const char* closed = E::BenchConsole::close(commands);
                    if (!closed)
                        E::espCanDetach();
                    // 2026-12-11: with the console closed, an idle watch's block goes back too. Kept for the boot,
                    // a watch first placed after `o` sat between the console's freed blocks and the rest of the
                    // heap. An idle watch has stopped the tap's copies and keeps nothing for the next PDOW line,
                    // which places a new one. A running watch stays, for the next `u`.
                    if (!closed && watch && !watch->active()) {
                        watch->~PdoWatch();
                        heap_caps_free(watch);
                        watch = nullptr;
                    }
                    formatLine(output, sizeof output, kept ? "DISARM kept" : "DISARM freed");
                    for (unsigned slot = 0; slot < E::BENCH_ROUTE_SLOTS; ++slot) {
                        if (!nodes[slot]) continue;
                        const size_t used = std::strlen(output);
                        formatLine(output + used, sizeof output - used, " node%u=%s", nodes[slot],
                                   results[slot] ? results[slot] : "freed");
                    }
                    const size_t used = std::strlen(output);
                    formatLine(output + used, sizeof output - used,
                               " console=%s%s free=%lu largest=%lu routeWork=%lu; nothing sent\n",
                               closed ? "kept:" : "closed", closed ? closed : "",
                               static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                               static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)),
                               static_cast<unsigned long>(sizeof(E::RouteWork)));
                    line(firmware, output);
                }
            } else if (command == 'L') {
                // Prompt 55: the owner's cached link facts, in every state, one line per turn from the
                // interface line on. Sends nothing.
                linkNext = 0;
            } else if (command == 'y' || command == 'z') {
                // Prompt 55: one explicit marker read on node 1 (y) or 2 (z), for a route no owner resync
                // step reopens (after a best-effort stop or a client abort). Single bytes with no digit,
                // so that an older image answers UNKNOWN and never reads an identity.
                const unsigned slot = command == 'y' ? 0u : 1u;
                const char* refusal = firmware.nodes().slotFor(slot + 1) != int(slot) || !firmware.nodes().controlled(slot)
                                          ? "route" : consoleHeld        ? "console"
                                      : captureBlock     ? "capture"
                                      : trialHeld        ? "trial"
                                      : commissionHeld   ? "record"
                                      : soakActive       ? "soak"
                                      : nmtRequest.owner ? "nmt"
                                                         : nullptr;
                if (refusal)
                    formatLine(output, sizeof output, "MARKER refused node=%u reason=%s; nothing sent\n",
                               command == 'y' ? 1u : 2u, refusal);
                else
                    markerCommand.begin(command == 'y' ? 1u : 2u, firmware.owner().lastTimeUs(), output,
                                        sizeof output);
                line(firmware, output);
            } else if (command == 'U') {
                // Prompt 55's unplug check, beside a soak at most: the image restarts the controller
                // itself, once, if a TX lifetime expires in the window. Sends nothing by itself.
                const char* refusal = consoleHeld        ? "console"
                                      : captureBlock     ? "capture"
                                      : trialHeld        ? "trial"
                                      : commissionHeld   ? "record"
                                      : nmtRequest.owner ? "nmt"
                                                         : linkWatch.begin(UNPLUG_WATCH_SECONDS,
                                                                           firmware.owner().lastTimeUs());
                if (refusal) {
                    formatLine(output, sizeof output, "LINK_WATCH refused reason=%s; nothing armed\n", refusal);
                    line(firmware, output);
                }
            } else if (command == 'f') {
                // Prompt 63 item 6: five reviewed non-CANopen frames on the CANopen fixture (MixedFrames.h),
                // each sent once through one shared raw domain that the run releases at its end. Only on a
                // quiet bench: no hold, record, stream, watch or console axis, and both fixture routes.
                const bool consoleAxes = commands && (commands->hasAxis(1) || commands->hasAxis(2));
                const char* refusal = !controllerReady                       ? "controller"
                                      : (consoleHeld || consoleAxes)         ? "console"
                                      : captureBlock                         ? "capture"
                                      : trialHeld                            ? "trial"
                                      : (record || rawRecord || pdoRecord ||
                                         commissionHeld)                     ? "record"
                                      : soakActive                           ? "soak"
                                      : nmtRequest.owner                     ? "nmt"
                                      : (dumping || networkDump ||
                                         linkNext < E::LINK_LINES)           ? "output"
                                      : (watch && watch->active())           ? "watch"
                                      : linkWatch.active()                   ? "link-watch"
                                      : markerCommand.active()               ? "marker"
                                      : (!rowIdle(0) || !rowIdle(1))         ? "row"
                                                                             : nullptr;
                if (!refusal && !ensureFixtureRoutes(firmware, configured, now))
                    refusal = "route";
                // The run's block comes from the internal heap now; "memory" when it does not fit.
                uint32_t claimed = 0;
                if (!refusal)
                    refusal = E::beginMixedRun(mixedRun, firmware, tap, archiveAllocator, firmware.owner().lastTimeUs(),
                                               claimed);
                if (refusal) {
                    if (std::strcmp(refusal, "claimed") == 0)
                        formatLine(output, sizeof output, "MIXED refused reason=claimed id=%lx; nothing sent\n",
                                   static_cast<unsigned long>(claimed));
                    else
                        formatLine(output, sizeof output, "MIXED refused reason=%s; nothing sent\n", refusal);
                    line(firmware, output);
                }
            } else if (captureBlock && command != 'p' && command != 's' && command != 'n' &&
                       command != 'd' && command != 'r' && command != 'T' && command != '\r' &&
                       command != '\n') {
                formatLine(output, sizeof output, "CAP refused reason=%s; no work\n", captureBlock);
                line(firmware, output);
            } else if (soakActive && command != 'p' && command != 's' && command != 'T' && command != '\r' &&
                       command != '\n') {
                line(firmware, "SOAK_REFUSED reason=active; no work\n");
                // A refused T opens a line: its rest is discarded, never served byte by byte.
                lineDiscard = command == 'T';
                lineDiscardUs = now;
            } else if (trialHeld && command != 'p' && command != 's' && command != 'd' &&
                       command != 'r' && command != 'A' && command != 'T' && command != '\r' && command != '\n') {
                line(firmware, "TRIAL_REFUSED reason=active; no work\n");
                lineDiscard = command == 'T';
                lineDiscardUs = now;
            } else if (command == 'T') {
                trialCollecting = true;
                trialLength = 0;
                trialCollectUs = firmware.platform().nowUs(now) ? now : 0;
            } else if (command == 'A') {
                const char* refusal =
                    route && route->active() ? route->abort(firmware.owner().lastTimeUs()) : "none";
                if (refusal)
                    formatLine(output, sizeof output,
                               "TRIAL_ABORT refused reason=%s; nothing changed\n", refusal);
                else
                    formatLine(output, sizeof output,
                               "TRIAL_ABORTING; local only, no stop sent; a request on its way "
                               "settles first\n");
                line(firmware, output);
            } else if (command == 'o') {
                // The console premise (BenchConsole.h): both nodes' bench routes, configured exactly
                // as every bench command configures its node on first use, and the controller's
                // interface facts. Local configuration only: nothing is sent, selected or granted.
                const char* refusal = "state";
                if (controllerReady && firmware.platform().nowUs(now)) {
                    refusal = "route";
                    bool ready = true;
                    for (unsigned slot = 0; slot < E::BENCH_ROUTE_SLOTS; ++slot) {
                        const auto* row = firmware.nodes().entry(slot);
                        if (row && row->enabled && !firmware.nodes().ensure(slot, now)) ready = false;
                    }
                    if (ready) {
                        openConsole();
                        // The host facts name the running controller's bitrate, which a console
                        // `bitrate reopen` may have changed from BENCH_BITRATE in this boot.
                        refusal = !commands                                          ? "memory"
                                  : !commands->open(firmware.transport().bitrate()) ? "facts"
                                                                                      : nullptr;
                    }
                }
                if (refusal)
                    formatLine(output, sizeof output, "CONSOLE refused reason=%s; no work\n", refusal);
                else
                    formatLine(output, sizeof output,
                               "CONSOLE open bitrate=%lu; routes configured, "
                               "nothing sent or selected\n",
                               static_cast<unsigned long>(firmware.transport().bitrate()));
                line(firmware, output);
            } else if (command == 'v' || command == 'b' || command == '5' || command == '6') {
                const bool persistence = command == '5' || command == '6';
                const unsigned node = command == 'v' || command == '5' ? 1 : 2;
                bool& taken = persistence ? persistenceReadUsed[node - 1] : readinessUsed[node - 1];
                const auto inventory = persistence ? E::RawEvidenceInventory::PERSISTENCE_READ
                                                   : E::RawEvidenceInventory::MOTION_READINESS;
                const bool accepted =
                    controllerReady && !consoleHeld && !pdoRecord && !dumping && !networkDump && !commissionHeld &&
                    !nmtRequest.owner && !taken && acquisition != UINT32_MAX &&
                    firmware.platform().nowUs(now) &&
                    identity(firmware, services, rawStorage(), true, node, configured[node - 1],
                             acquisition + 1, now, false, inventory);
                if (accepted) {
                    ++acquisition;
                    taken = true;
                    reported = false;
                }
                if (persistence)
                    line(firmware, accepted ? "PERSISTENCE_READ admitted: one 2300 upload only\n"
                                            : "PERSISTENCE_READ refused; no work\n");
                else
                    line(firmware, accepted ? "MOTION_READINESS admitted: thirty uploads only; no "
                                              "enable/target/stop/save/retry\n"
                                            : "MOTION_READINESS refused; no work\n");
            } else if (command == 'm') {
                // Draw above every producer on slot zero. Commit both ranges only on admission.
                uint32_t operation = acquisition, firstGrant = pdoGrant[0] + 1;
                const bool accepted = controllerReady && !consoleHeld && !pdoUsed && !dumping && !networkDump &&
                                      !nmtRequest.owner && !record && !rawRecord && !pdoRecord &&
                                      !commissionHeld &&
                                      E::reserveRawExperimentIds(services, 1, operation, firstGrant, 24) &&
                                      operation < UINT32_MAX &&
                                      firmware.platform().nowUs(now) &&
                                      startMap(firmware, services, pdoStorage(), operation, firstGrant, now);
                if (accepted) {
                    acquisition = operation + 1;
                    pdoGrant[0] = firstGrant + 23;
                    pdoUsed = true;
                    reported = false;
                }
                line(firmware, accepted ? "PDO admitted: node1 fixed TPDO1 status+position; six "
                                          "writes; no motion/save/retry\n"
                                        : "PDO refused; no work\n");
            } else if (command == 'h' || command == 'j') {
                const unsigned node = command == 'h' ? 1 : 2;
                const bool accepted = controllerReady && !consoleHeld && !pdoRecord && !dumping && !networkDump &&
                                      !commissionHeld && !nmtRequest.owner &&
                                      !heartbeatUsed[node - 1] &&
                                      acquisition != UINT32_MAX && firmware.platform().nowUs(now) &&
                                      identity(firmware, services, rawStorage(), true, node,
                                               configured[node - 1], acquisition + 1, now, true);
                if (accepted) {
                    ++acquisition;
                    heartbeatUsed[node - 1] = true;
                    reported = false;
                }
                line(firmware, accepted ? "HEARTBEAT experiment admitted: exact1017 zero->1000ms "
                                          "thenreadback; no retry\n"
                                        : "HEARTBEAT refused; no work\n");
            } else if (command == 'q' || command == 'w') {
                const unsigned slot = command == 'q' ? 0 : 1;
                const bool accepted = acquisition != UINT32_MAX && controllerReady && !consoleHeld && !dumping &&
                                      !networkDump && !rawRecord && !record && !pdoRecord &&
                                      !commissionHeld && !nmtRequest.owner &&
                                      admitNmt(firmware, services, slot,
                                               C::NmtCommand::PRE_OPERATIONAL, acquisition + 1,
                                               nmtRequest, nmtAdmittedUs);
                if (accepted) {
                    ++acquisition;
                    nmtReported = false;
                }
                line(firmware, accepted ? "NMT Pre-operational admitted; no drive-stop claim\n"
                                        : "NMT refused; no work\n");
            } else if (command == 'n') {
                // A running scan's passive evidence is the network observer history this listing
                // drains: the listing waits until the scan, the bench's or the console's, has ended.
                if ((discovery && discovery->active()) || (commands && commands->scanning())) {
                    line(firmware, "NETWORK refused reason=discovery; no listing\n");
                } else if (!dumping && !networkDump) {
                    networkDump = true;
                    networkCursor = 0;
                }
            } else if (command >= '1' && command <= '4') {
                const bool rawPlan = command >= '3';
                const unsigned node = command - (rawPlan ? '2' : '0');
                const bool accepted = controllerReady && !consoleHeld && !pdoRecord && !dumping && !networkDump &&
                                      !commissionHeld && !nmtRequest.owner && !used[node - 1] &&
                                      acquisition != UINT32_MAX && firmware.platform().nowUs(now) &&
                                      identity(firmware, services, rawPlan ? rawStorage() : nullptr, rawPlan, node,
                                               configured[node - 1], acquisition + 1, now, false,
                                               E::RawEvidenceInventory::IDENTITY_NETWORK,
                                               nullptr, 0, rawPlan ? nullptr : acquisitionStorage());
                if (accepted) {
                    ++acquisition;
                    used[node - 1] = true;
                    reported = false;
                }
                line(firmware, accepted
                                   ? "IDENTITY admitted; finite experimental uploads; no retry\n"
                                   : "IDENTITY refused; no work\n");
            } else if ((command == 'd' || command == 'r') && !record && !rawRecord && !pdoRecord &&
                       !captureRecord && !commissionHeld && !nmtRequest.owner &&
                       [&]() { for (const auto& archive : archives) if (archive.memory) return true; return false; }()) {
                unsigned count = trialRecord ? 1u : 0u;
                E::BenchTrialArchive* only = nullptr;
                for (auto& saved : archives)
                    if (saved.memory) { only = &saved; ++count; }
                if (count != 1)
                    line(firmware, "TRIAL_REFUSED reason=select-record; use T!d or T!r with node and trial\n");
                else if (dumping)
                    line(firmware, "TRIAL_REFUSED reason=dumping; no work\n");
                else if (command == 'd') {
                    archivedDump = only;
                    dumping = true;
                    dumpCursor = 0;
                } else {
                    only->release(archiveAllocator);
                    line(firmware, "TRIAL record released; sessions and uncertainty retained\n");
                }
            } else if (command == 'd') {
                const char* refusal = E::dumpRefusal(
                    holds, (record && record->terminal) || (rawRecord && rawRecord->terminal) ||
                               (pdoRecord && pdoRecord->terminal) || (trialRecord && trialRecord->terminal) ||
                               (captureRecord && captureRecord->terminal) || commissionTerminal);
                if (!refusal) {
                    dumping = true;
                    dumpCursor = 0;
                    pairUndumped = false; // `r` needs !dumping too: it waits for this dump's end.
                } else {
                    line(firmware, std::strcmp(refusal, "console") == 0
                                       ? "DUMP refused reason=console; release the console's results first\n"
                                       : "DUMP unavailable\n");
                }
            } else if (command == 'r') {
                if (captureRecord) {
                    line(firmware, !dumping && capture->release()
                                       ? "CAP record released; level, gate and SDO state unchanged\n"
                                       : "CAP release refused\n");
                } else if (trialRecord) {
                    line(firmware, pairUndumped ? "TRIAL release refused reason=undumped; d first\n"
                                   : !dumping && route->release()
                                       ? "TRIAL record released; sessions and uncertainty retained\n"
                                       : "TRIAL release refused\n");
                } else if (pdoRecord) {
                    line(firmware, !dumping && pdo->release()
                                       ? "PDO record released; configuration/uncertainty retained\n"
                                       : "PDO release refused\n");
                } else if (discoveryRecord) {
                    line(firmware, !dumping && discovery->release()
                                       ? "DISC record released; routes, epochs and quarantine "
                                         "unchanged\n"
                                       : "DISC release refused\n");
                } else if (commRecord) {
                    line(firmware, !dumping && comm->release()
                                       ? "COMM record released; channel uncertainty unchanged\n"
                                       : "COMM release refused\n");
                } else if (heartbeatRecord) {
                    line(firmware, !dumping && heartbeat->release()
                                       ? "HB record released; configuration and uncertainty "
                                         "retained, producer interval stays withdrawn\n"
                                       : "HB release refused\n");
                } else if (nmtRequest.owner) {
                    if (firmware.owner().releaseNmt(nmtRequest)) {
                        nmtRequest = C::NmtRequestId();
                        line(firmware, "NMT result released; state/uncertainty retained\n");
                    } else
                        line(firmware, "NMT release refused\n");
                } else {
                    if (rawRecord && rawRecord->terminal &&
                        rawRecord->failure == E::RawEvidenceFailure::NONE) {
                        for (unsigned i = 0; i < rawRecord->terminalCount; ++i) {
                            const auto& done = rawRecord->terminals[i].service;
                            if (done.transfer.index == 0x1017 &&
                                done.transfer.direction == C::SdoDirection::UPLOAD && done.size == 2) {
                                const unsigned slot = rawRecord->plan.slot;
                                const auto* node = services.node(slot);
                                if (node && done.nodeGeneration == node->route.generation &&
                                    MotorControlCAN::sameBinding(done.transfer.channel.binding,
                                                                 node->route.binding))
                                    services.setProducerInterval(
                                        slot, node->route,
                                        uint16_t(done.data[0] | uint16_t(done.data[1]) << 8),
                                        firmware.owner().lastTimeUs());
                            }
                        }
                    }
                    line(firmware,
                         !dumping && (rawRecord ? raw->release() : firmware.evidence().release())
                             ? "RELEASED record; channel uncertainty unchanged\n"
                             : "RELEASE refused\n");
                }
            } else if (command == 'p') {
                const esp_app_desc_t* app = esp_app_get_description();
                char hash[65] = {};
                for (unsigned i = 0; i < 32; ++i)
                    formatLine(hash + i * 2, 3, "%02x", unsigned(app->app_elf_sha256[i]));
                static char controlled[12], records[45];
                bool listed = true;
                controlled[0] = records[0] = 0;
                bool anyTrial = trialHeld;
                for (unsigned slot = 0; slot < E::BENCH_ROUTE_SLOTS; ++slot) {
                    const auto* entry = firmware.nodes().entry(slot);
                    if (!entry) continue;
                    if (firmware.nodes().controlled(slot)) {
                        const size_t n = std::strlen(controlled);
                        const int count = std::snprintf(controlled+n, sizeof controlled-n, "%s%u",
                                                        n ? "," : "", unsigned(entry->nodeId));
                        listed = listed && count > 0 && size_t(count) < sizeof controlled - n;
                    }
                    const uint32_t trial = archives[slot].memory ? archives[slot].rows.trial :
                        trialRecord && trialRecord->plan.node == entry->nodeId ? trialRecord->plan.trial : 0;
                    if (trial) {
                        anyTrial = true;
                        const size_t n = std::strlen(records);
                        const int count = std::snprintf(records+n, sizeof records-n, "%s%u:%lu", n ? "," : "",
                                                        unsigned(entry->nodeId), static_cast<unsigned long>(trial));
                        listed = listed && count > 0 && size_t(count) < sizeof records - n;
                    }
                }
                formatLine(output, sizeof(output),
                           "PONG target=esp32s2 base=%s elf=%s sdk=%s running=%u active=%u "
                           "silent=%u pinsReady=%u soak=%u t=%llu routes=21 trial=%u motion=%u pdo=8 "
                           "watch=%u capture=%u response1Us=%lu response2Us=%lu controlled=%s records=%s baud=%u\n",
                           MOTORCONTROLCAN_SOURCE_REVISION, hash, app->idf_ver,
                           unsigned(firmware.running()), unsigned(controllerReady),
                           unsigned(silentLevel != E::TransceiverState::NORMAL_REQUESTED),
                           unsigned(silentReady), unsigned(soakActive),
                           static_cast<unsigned long long>(firmware.owner().lastTimeUs()),
                           unsigned(anyTrial), unsigned(route ? route->motionAdmissions() : 0),
                           unsigned(watch && watch->active()), unsigned(captureBlock != nullptr),
                           static_cast<unsigned long>(bindingTimeout(firmware, 0)),
                           static_cast<unsigned long>(bindingTimeout(firmware, 1)),
                           controlled[0] ? controlled : "-", records[0] ? records : "-", MOTORCONTROLCAN_CONSOLE_BAUD);
                line(firmware, listed ? output : "PONG_REFUSED reason=capacity; use nodes slot for inventory\n");
            } else if (command == 'M') {
                // Heap only: no CAN traffic, no allocation, no record.
                heapLine(output, sizeof output, arena, route);
                line(firmware, output);
            } else if (command == 'c') {
                bool ready = false;
                if (!attempted && silentReady && bootNodesReady) {
                    attempted = true;
                    E::FirmwareConfig config;
                    config.configured = true;
                    config.controller.txPin = 17;
                    config.controller.rxPin = 16;
                    config.controller.bitrate = BENCH_BITRATE;
                    config.controller.sdkTxQueueDepth = 1;
                    config.controller.rxQueueDepth = 16;
                    config.transceiver.silentPin = SILENT_GPIO;
                    config.transceiver.silentLevel = E::SilentLevel::HIGH;
                    ready = firmware.begin(config);
                    controllerReady = ready;
                }
                // Prompt 55: the image names its reuse policy, read back from the owner for the first bench
                // route, and the TX lifetime it starts with. Routes are configured on first use; before that
                // the line says marker-default: the owner's documented default applies to every new route.
                if (ready) {
                    O::SdoReuse reuse;
                    const C::SdoChannel* first = services.channel(0);
                    const bool known = first && firmware.owner().sdoReuse(first->binding, reuse);
                    const char* const policies[] = {"none", "marker", "nomarker"};
                    formatLine(output, sizeof output,
                               "CAN ready bitrate=1000000 TX17 RX16 S18 reuse=%s lifetime=%llu; no request\n",
                               known && unsigned(reuse.policy) < 3 ? policies[unsigned(reuse.policy)] : "marker-default",
                               static_cast<unsigned long long>(firmware.owner().txLifetimeUs()));
                    line(firmware, output);
                } else {
                    line(firmware, "CAN start refused or failed; no automatic retry\n");
                }
            } else if (command == 's') {
                const E::TwaiDiagnostics diagnostics = firmware.transport().diagnostics();
                const O::Stats stats = firmware.owner().stats();
                formatLine(output, sizeof(output),
                           "STATS running=%u inhibited=%u rx=%lu tx=%lu dropped=%lu errors=%lu "
                           "flags=%08lx stackFree=%lu t=%llu txRej=%lu rxLost=%lu unmatched=%lu "
                           "traceOver=%lu ownerGap=%llu conRej=%lu benchDiscard=%lu\n",
                           unsigned(firmware.running()), unsigned(diagnostics.inhibited),
                           static_cast<unsigned long>(stats.rxFrames),
                           static_cast<unsigned long>(stats.txFrames),
                           static_cast<unsigned long>(diagnostics.rxDropped),
                           static_cast<unsigned long>(diagnostics.busErrors),
                           static_cast<unsigned long>(diagnostics.errorFlags),
                           static_cast<unsigned long>(uxTaskGetStackHighWaterMark(nullptr)),
                           static_cast<unsigned long long>(firmware.owner().lastTimeUs()),
                           static_cast<unsigned long>(stats.txRejected),
                           static_cast<unsigned long>(stats.rxLost),
                           static_cast<unsigned long>(stats.unmatchedFrames),
                           static_cast<unsigned long>(stats.traceOverwritten),
                           static_cast<unsigned long long>(stats.maxServiceGapUs),
                           static_cast<unsigned long>(firmware.platform().stats().outputRejected),
                           static_cast<unsigned long>(benchDiscards));
                line(firmware, output);
                // The TIMING lines follow, one per turn; the windows restart here.
                timing.pass = passMeter;
                passMeter = E::PassMeter();
                timing.phase = firmware.takePhaseTiming();
                timing.twai = E::TwaiTiming();
                driver.takeTiming(timing.twai);
                timing.runtime = E::canRuntimeStats(*E::espCanRuntime());
                timing.watchdog = E::espCanWatchdogStatus();
                timing.atUs = firmware.owner().lastTimeUs();
                timing.phases = passPhases;
                passPhases = E::PassPhases();
                timingNext = 0;
            } else if (command != '\r' && command != '\n') {
                line(firmware, "UNKNOWN command; no action\n");
            }
        }
        {
            phaseEnd(E::PassPhases::TAIL);
            E::espCanService(uint64_t(esp_timer_get_time()));
            // S44: the runtime's notifications have no reader on this image. The console polls the retained
            // terminals it owns (CanRuntimeMotion::deliverConsole) and reads node facts from the published status,
            // so a notification tells it nothing it lacks, and losing one changes no result (docs/can_owner.md).
            // Left untaken, the eight-entry queue filled in the first console cycle of prompt 66 segment B, and its
            // overflow and lost_diagnostics then counted every later notification. Taking them all after each
            // runtime pass leaves both counting only a pass that published more than eight.
            E::CanEvent notification;
            for (unsigned n = 0; n < E::CAN_EVENT_CAPACITY && E::canRuntimeTakeEvent(*E::espCanRuntime(), notification);
                 ++n) {
            }
            phaseEnd(E::PassPhases::RUNTIME);
            // Backlog S33: the pass's last SYNC turn, after every other admission, so a slot that
            // fell due during this pass is admitted and handed off below instead of a pass later.
            uint64_t syncNow = 0;
            if (commands && firmware.platform().nowUs(syncNow))
                commands->console().serviceSync(syncNow);
            phaseEnd(E::PassPhases::SYNC_LATE);
            // After the last admission of the pass (records, console, runtime, SYNC): hand that
            // work off now. Its queue cutoff counts from admission, and the next service turn
            // is a pass away.
            firmware.dispatchAdmitted();
            phaseEnd(E::PassPhases::DISPATCH);
            const O::OwnerResources resources = firmware.owner().resources();
            passMeter.sample(resources.queued, resources.active, resources.retained);
            E::espCanEndPass(uint64_t(passStartUs), firmware, driver);
            phaseEnd(E::PassPhases::END);
            passMeter.record(uint64_t(passStartUs), uint64_t(esp_timer_get_time()));
            if (phaseTimed)
                passPhases.record(phaseMark);
        }
        console.idle();
    }
}
} // namespace
extern "C" void app_main() {
    E::startEspCanTask(ownerTask, E::CanWorkerBoard());
}
