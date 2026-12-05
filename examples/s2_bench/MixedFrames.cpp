// SPDX-License-Identifier: MIT
#include "MixedFrames.h"
#include <cstdio>
#include <cstring>

namespace MotorControlCANExample {
namespace C = MotorControlCAN::CANOPEN;
namespace O = MotorControlCANOwner;
using MotorControlCAN::Frame;

static_assert(BENCH_NODES == 2, "The reviewed frames, identifiers and line fields name nodes 1 and 2");
static_assert(unsigned(MIXED_LINE_BYTES) <= unsigned(ProbePlatform::OUTPUT_CAPACITY),
              "One line is one platform output submission");

namespace {
struct Reviewed {
    uint32_t id;
    bool extended;
};
// Send order; MixedFrames.h gives each identifier's reason.
const Reviewed FRAMES[MIXED_FRAMES] = {
    {0x18040601u, true}, {0x680u, false}, {0x681u, false}, {0x682u, false}, {0x6dfu, false}};
// CiA 301 SDO expedited upload request for 1000:00: command 0x40, index LSB first, subindex, four zeros.
const uint8_t PAYLOAD[8] = {0x40, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00};
// docs/reference/vendor/LC_StepDriverCAN_V1.1.eds DefaultValue $NODEID+base: EMCY, TPDO1, RPDO1, TPDO2,
// RPDO2, TPDO3, RPDO3, TPDO4, RPDO4, SDO server response and request; then the heartbeat 0x700+node.
const uint16_t REVIEWED_BASES[MIXED_PER_NODE] = {
    0x080, 0x180, 0x200, 0x280, 0x300, 0x380, 0x400, 0x480, 0x500, 0x580, 0x600, 0x700};
// Why a received frame was listed: a reply on a fixture node's SDO response, EMCY or boot-up
// identifier, or a frame on one of the plan's own identifiers.
enum Why : uint8_t { WHY_SDO = 0, WHY_EMCY = WHY_SDO + BENCH_NODES, WHY_BOOT = WHY_EMCY + BENCH_NODES,
                     WHY_PLAN = WHY_BOOT + BENCH_NODES };
const char* const WHY_NAMES[] = {"sdo1", "sdo2", "emcy1", "emcy2", "boot1", "boot2", "plan"};
// Line cursor sections, in output order.
enum Section : unsigned { BEGIN, BEFORE_COUNTERS, BEFORE_BUS, BEFORE_NODES, FRAME_LINES, AFTER_COUNTERS,
                          AFTER_BUS, AFTER_NODES, END_LINE, RELEASED_LINE, DONE };
// Each frame prints its frame line, its window line (when attempted) and its listed received frames.
const unsigned PARTS = 3;

bool put(size_t size, int written) noexcept {
    return written > 0 && size_t(written) < size;
}
void bump(uint16_t& value) noexcept {
    if (value != UINT16_MAX)
        ++value;
}
void bump(uint32_t& value) noexcept {
    if (value != UINT32_MAX)
        ++value;
}
uint64_t ownerTime(O::CanBusOwner& owner, uint64_t nowUs) noexcept {
    return nowUs > owner.lastTimeUs() ? nowUs : owner.lastTimeUs();
}
const char* admissionName(O::BusAdmission admission) noexcept {
    static const char* const names[] = {"accepted",       "invalid",     "expired",      "results-full",
                                        "ids-exhausted",  "inhibited",   "no-listener",  "no-transport",
                                        "invalid-binding", "route-blocked", "nmt-blocked", "urgent-full"};
    const unsigned index = static_cast<unsigned>(admission);
    return index < sizeof names / sizeof names[0] ? names[index] : "unknown";
}
const char* outcomeName(O::RawOutcome outcome) noexcept {
    static const char* const names[] = {"pending",    "local-tx",    "failed",    "deadline",
                                        "superseded", "invalidated", "controller"};
    const unsigned index = static_cast<unsigned>(outcome);
    return index < sizeof names / sizeof names[0] ? names[index] : "unknown";
}
const char* sdkName(bool known, TwaiSubmit result) noexcept {
    static const char* const names[] = {"sent", "deferred", "failed-unsent", "failed-uncertain"};
    const unsigned index = static_cast<unsigned>(result);
    return !known ? "none" : index < sizeof names / sizeof names[0] ? names[index] : "unknown";
}
const char* stateName(TwaiErrorState state) noexcept {
    static const char* const names[] = {"unknown", "active", "warning", "passive", "busoff"};
    const unsigned index = static_cast<unsigned>(state);
    return index < sizeof names / sizeof names[0] ? names[index] : "unknown";
}
// Lower-case payload hex, two digits per byte; empty for no payload.
void payloadHex(const Frame& frame, char (&out)[17]) noexcept {
    static const char digits[] = "0123456789abcdef";
    const unsigned count = frame.payloadLength <= 8 ? frame.payloadLength : 8;
    for (unsigned i = 0; i < count; ++i) {
        out[2 * i] = digits[frame.data[i] >> 4];
        out[2 * i + 1] = digits[frame.data[i] & 15];
    }
    out[2 * count] = 0;
}
bool sameFrame(const Frame& a, const Frame& b) noexcept {
    return a.id == b.id && a.extended == b.extended && a.rtr == b.rtr && a.dlc == b.dlc &&
           a.payloadLength == b.payloadLength && a.payloadLength <= 8 &&
           std::memcmp(a.data, b.data, a.payloadLength) == 0;
}
bool reviewedFrame(const Frame& frame) noexcept {
    for (const Reviewed& r : FRAMES)
        if (frame.id == r.id && frame.extended == r.extended)
            return true;
    return false;
}
int countersLine(char* out, size_t size, const char* at, const MixedSnapshot& s) noexcept {
    const O::Stats& c = s.stats;
    return std::snprintf(out, size,
                         "MIXED counters at=%s t=%llu rx=%lu tx=%lu txRej=%lu dropped=%lu rxLost=%lu unmatched=%lu "
                         "busOff=%lu txExpired=%lu reuseStopped=%lu abortsReceived=%lu resyncs=%lu\n",
                         at, static_cast<unsigned long long>(s.atUs), static_cast<unsigned long>(c.rxFrames),
                         static_cast<unsigned long>(c.txFrames), static_cast<unsigned long>(c.txRejected),
                         static_cast<unsigned long>(c.rxDropped), static_cast<unsigned long>(c.rxLost),
                         static_cast<unsigned long>(c.unmatchedFrames), static_cast<unsigned long>(c.busOffEvents),
                         static_cast<unsigned long>(c.txExpired), static_cast<unsigned long>(c.reuseStopped),
                         static_cast<unsigned long>(c.abortsReceived), static_cast<unsigned long>(c.resyncs));
}
int busLine(char* out, size_t size, const char* at, const MixedSnapshot& s) noexcept {
    if (!s.busRead)
        return std::snprintf(out, size, "MIXED bus at=%s read=0\n", at);
    const TwaiErrorCounters& b = s.bus;
    return std::snprintf(out, size,
                         "MIXED bus at=%s read=1 t=%llu known=%u state=%s tec=%u rec=%u busErrors=%lu arbLost=%lu\n",
                         at, static_cast<unsigned long long>(b.readUs), unsigned(b.statusKnown),
                         b.statusKnown ? stateName(b.state) : "unknown", unsigned(b.transmitErrors),
                         unsigned(b.receiveErrors), static_cast<unsigned long>(b.busErrors),
                         static_cast<unsigned long>(b.arbitrationLost));
}
int nodeLine(char* out, size_t size, const char* at, const MixedSnapshot& s, unsigned index) noexcept {
    const MixedNode& n = s.nodes[index];
    if (!n.configured)
        return std::snprintf(out, size, "MIXED node=%u at=%s configured=0\n", index + 1, at);
    return std::snprintf(out, size,
                         "MIXED node=%u at=%s configured=1 nmt=%u nmtSeen=%u heartbeat=%u lastHeartbeat=%llu "
                         "bootUps=%lu emcy=%lu sessions=%lu unresolved=%u stopped=%u\n",
                         index + 1, at, unsigned(n.nmt), unsigned(n.nmtSeen), unsigned(n.heartbeat),
                         static_cast<unsigned long long>(n.lastHeartbeatUs), static_cast<unsigned long>(n.bootUps),
                         static_cast<unsigned long>(n.emcy), static_cast<unsigned long>(n.sessions),
                         unsigned(n.unresolved), unsigned(n.stopped));
}
} // namespace

bool mixedFrame(unsigned index, Frame& output) noexcept {
    if (index >= MIXED_FRAMES)
        return false;
    Frame frame;
    frame.id = FRAMES[index].id;
    frame.extended = FRAMES[index].extended;
    frame.dlc = frame.payloadLength = 8;
    std::memcpy(frame.data, PAYLOAD, sizeof PAYLOAD);
    output = frame;
    return true;
}

O::IdentifierPlan mixedPlan() noexcept {
    O::IdentifierPlan plan;
    plan.ranges[0].first = 0x680;
    plan.ranges[0].last = 0x682;
    plan.ranges[1].first = plan.ranges[1].last = 0x6df;
    plan.ranges[2].first = plan.ranges[2].last = 0x18040601u;
    plan.ranges[2].extended = true;
    plan.count = 3;
    plan.formatBlind = false; // Shared mode refuses a format-blind plan; the CANopen side is standard only.
    plan.exclusive = false;
    return plan;
}

size_t mixedReviewedIds(O::IdentifierRange (&output)[MIXED_REVIEWED]) noexcept {
    const unsigned perNode = MIXED_PER_NODE;
    for (unsigned node = 1; node <= BENCH_NODES; ++node)
        for (unsigned i = 0; i < perNode; ++i) {
            O::IdentifierRange& claim = output[(node - 1) * perNode + i];
            claim = O::IdentifierRange();
            claim.first = claim.last = REVIEWED_BASES[i] + node;
        }
    return MIXED_REVIEWED;
}

MixedFrames::MixedFrames(FirmwareProbe& firmware, SoakTwaiTap& tap) noexcept : firmware_(firmware), tap_(tap) {}

void MixedFrames::received(void* context, const O::ReceivedFrame&, uint64_t) {
    MixedFrames& self = *static_cast<MixedFrames*>(context);
    bump(self.rawTotal_);
    if (self.current_ < MIXED_FRAMES)
        bump(self.frames_[self.current_].raw);
}

void MixedFrames::controller(void* context, C::ControllerState, uint32_t, uint64_t) {
    bump(static_cast<MixedFrames*>(context)->controllerEvents_);
}

const char* MixedFrames::begin(uint64_t nowUs) noexcept {
    if (active() || releasedLine_)
        return "active";
    if (phase_ == Phase::HELD)
        return "held";
    if (!firmware_.running())
        return "controller";
    if (tap_.transmitClosed())
        return "transmit-gate";
    if (tap_.watchingProbe())
        return "probe-drop";
    O::CanBusOwner& owner = firmware_.owner();
    const O::OwnerResources r = owner.resources();
    if (r.inhibited || r.recoveryPending || r.noListener || r.receiveLost ||
        r.interfaceState != O::InterfaceState::AVAILABLE)
        return "interface";
    // Nothing of the bench's own in flight, so that the windows hold only replies to these frames.
    if (r.queued || r.active || r.nmtPending || r.nmtTxPending || r.syncArmed || r.syncPending ||
        r.syncTxPending || r.txExpired)
        return "owner-busy";
    C::SdoClient& services = firmware_.services();
    for (uint8_t slot = 0; slot < BENCH_NODES; ++slot)
        if (!services.channel(slot) || !services.node(slot))
            return "route";
    const O::IdentifierPlan plan = mixedPlan();
    if (!O::validateIdentifierPlan(plan))
        return "plan";
    // The owner refuses these too; named here so that the line says which identifier it was.
    for (const Reviewed& f : FRAMES)
        if (services.canopenIdentifierClaimed(f.id, f.extended)) {
            claimed_ = f.id;
            return "claimed";
        }
    const uint64_t now = ownerTime(owner, nowUs);
    for (MixedFrameRecord& f : frames_)
        f = MixedFrameRecord();
    seenCount_ = 0;
    controllerEvents_ = stale_ = otherSubmissions_ = seenLost_ = ringDropped_ = rawTotal_ = 0;
    // Submission records left by earlier work are not this run's; they are counted, never matched.
    SoakSubmission old;
    while (tap_.take(old))
        bump(stale_);
    snapshot(before_, now);
    mixedReviewedIds(reviewed_);
    O::RawDomainCallbacks callbacks;
    callbacks.context = this;
    callbacks.receive = received;
    callbacks.controller = controller;
    if (!owner.activateRawDomain(plan, callbacks, now, reviewed_, MIXED_REVIEWED, MIXED_REVIEW))
        return "owner";
    tap_.copyReceives(&ring_);
    copying_ = true;
    started_ = true;
    endReady_ = endTaken_ = deactivated_ = false;
    current_ = 0;
    beginUs_ = now;
    frames_[0].windowStartUs = now;
    section_ = item_ = seenCursor_ = 0;
    phase_ = Phase::SEND;
    return nullptr;
}

void MixedFrames::service(uint64_t nowUs) noexcept {
    if (phase_ == Phase::IDLE)
        return;
    O::CanBusOwner& owner = firmware_.owner();
    const uint64_t now = ownerTime(owner, nowUs);
    if (phase_ == Phase::HELD) {
        // After the end line only, so that it reports the state at its own time; then the released line.
        if (endTaken_ && retire(now)) {
            deactivated_ = releasedLine_ = true;
            releasedUs_ = now;
            phase_ = Phase::IDLE;
        }
        return;
    }
    drain();
    switch (phase_) {
    case Phase::SEND:
        admit(now);
        break;
    case Phase::WAIT: {
        MixedFrameRecord& r = frames_[current_];
        if (const O::RawResult* result = owner.rawResult(r.id)) {
            r.result = *result;
            r.terminal = true;
            r.terminalUs = now;
            watchUntilUs_ = now + MIXED_WINDOW_US;
            phase_ = Phase::WATCH;
        } else if (now - r.admittedUs > uint64_t(MIXED_DEADLINE_US) + MIXED_WINDOW_US) {
            // The owner ends work at its deadline; no terminal well after it means its turns stopped.
            stopSending(now);
        }
        break;
    }
    case Phase::WATCH:
        if (now >= watchUntilUs_)
            closeWindow(now);
        break;
    case Phase::RELEASE:
        if (retire(now)) {
            deactivated_ = true;
            finish(now);
        } else if (now >= releaseByUs_) {
            finish(now);
        }
        break;
    default:
        break;
    }
}

void MixedFrames::drain() noexcept {
    SoakSubmission submission;
    while (tap_.take(submission)) {
        Frame expected;
        MixedFrameRecord* r = current_ < MIXED_FRAMES ? &frames_[current_] : nullptr;
        if (r && r->attempted && r->admission == O::BusAdmission::ACCEPTED && !r->sdkKnown &&
            mixedFrame(current_, expected) && sameFrame(submission.frame, expected)) {
            r->sdkKnown = true;
            r->sdk = submission.result;
            r->serial = submission.serial;
        } else {
            bump(otherSubmissions_);
        }
    }
    O::ReceivedFrame copy;
    while (copying_ && tap_.takeReceived(copy))
        classify(copy);
}

void MixedFrames::classify(const O::ReceivedFrame& received) noexcept {
    // Copying stops when sending stops, so current_ names a frame here; the guard keeps the index valid.
    const unsigned index = current_ < MIXED_FRAMES ? current_ : MIXED_FRAMES - 1;
    MixedFrameRecord& r = frames_[index];
    const Frame& f = received.frame;
    int why = -1;
    if (reviewedFrame(f)) {
        why = WHY_PLAN;
    } else if (!f.extended) {
        for (unsigned node = 1; node <= BENCH_NODES && why < 0; ++node) {
            if (f.id == 0x580u + node) {
                bump(r.sdo[node - 1]);
                why = WHY_SDO + int(node) - 1;
            } else if (f.id == 0x80u + node) {
                bump(r.emcy[node - 1]);
                why = WHY_EMCY + int(node) - 1;
            } else if (f.id == 0x700u + node) {
                if (!f.rtr && f.payloadLength == 1 && f.data[0] == 0) {
                    bump(r.boot);
                    why = WHY_BOOT + int(node) - 1;
                } else {
                    bump(r.heartbeats);
                    return;
                }
            }
        }
    }
    if (why < 0) {
        bump(r.other);
        return;
    }
    if (seenCount_ >= MIXED_SEEN) {
        bump(seenLost_);
        return;
    }
    MixedSeen& seen = seen_[seenCount_++];
    seen.frame = received;
    seen.index = uint8_t(index);
    seen.why = uint8_t(why);
}

void MixedFrames::admit(uint64_t now) noexcept {
    MixedFrameRecord& r = frames_[current_];
    O::RawWork work;
    mixedFrame(current_, work.frame);
    work.deadlineUs = now + MIXED_DEADLINE_US;
    r.attempted = true;
    r.admittedUs = now;
    O::RawRequestId id;
    r.admission = firmware_.owner().admitRaw(work, now, id);
    if (r.admission != O::BusAdmission::ACCEPTED) {
        stopSending(now);
        return;
    }
    r.id = id;
    phase_ = Phase::WAIT;
}

void MixedFrames::closeWindow(uint64_t now) noexcept {
    O::CanBusOwner& owner = firmware_.owner();
    MixedFrameRecord& r = frames_[current_];
    if (const O::RawResult* result = owner.rawResult(r.id))
        r.result = *result; // A late report may refine the disposition.
    r.released = owner.releaseRaw(r.id);
    r.closed = true;
    r.windowEndUs = now;
    const bool transmitted = r.result.outcome == O::RawOutcome::LOCAL_TX && r.result.reportKnown &&
                             r.result.report.transmitted;
    ++current_;
    // The next frame only after a confirmed, released transmission and an undisturbed controller.
    if (!transmitted || !r.released || controllerEvents_ || current_ >= MIXED_FRAMES) {
        stopSending(now);
        return;
    }
    frames_[current_].windowStartUs = now;
    admit(now);
}

void MixedFrames::stopSending(uint64_t now) noexcept {
    for (unsigned i = current_; i < MIXED_FRAMES; ++i) {
        MixedFrameRecord& r = frames_[i];
        if (!r.closed) {
            r.closed = true;
            if (r.attempted)
                r.windowEndUs = now;
        }
    }
    ringDropped_ = ring_.dropped;
    tap_.copyReceives(nullptr);
    copying_ = false;
    current_ = MIXED_FRAMES;
    releaseByUs_ = now + MIXED_RELEASE_US;
    phase_ = Phase::RELEASE;
}

bool MixedFrames::retire(uint64_t now) noexcept {
    O::CanBusOwner& owner = firmware_.owner();
    for (unsigned i = 0; i < MIXED_FRAMES; ++i) {
        MixedFrameRecord& r = frames_[i];
        if (!r.attempted || r.admission != O::BusAdmission::ACCEPTED || r.released)
            continue;
        if (const O::RawResult* result = owner.rawResult(r.id)) {
            r.result = *result;
            if (!r.terminal) {
                r.terminal = true;
                r.terminalUs = now;
            }
        }
        r.released = owner.releaseRaw(r.id);
    }
    return owner.deactivateRawDomain(now);
}

void MixedFrames::finish(uint64_t now) noexcept {
    snapshot(after_, now);
    endUs_ = now;
    endReady_ = true;
    phase_ = deactivated_ ? Phase::IDLE : Phase::HELD;
}

void MixedFrames::snapshot(MixedSnapshot& output, uint64_t now) noexcept {
    O::CanBusOwner& owner = firmware_.owner();
    C::SdoClient& services = firmware_.services();
    output.atUs = now;
    output.stats = owner.stats();
    output.busRead = firmware_.readBusCounters(now, output.bus);
    for (unsigned index = 0; index < BENCH_NODES; ++index) {
        MixedNode& node = output.nodes[index];
        node = MixedNode();
        const C::SdoChannel* channel = services.channel(uint8_t(index));
        const C::NodeSnapshot* view = services.node(uint8_t(index));
        O::Health health;
        if (!channel || !view || !owner.health(channel->binding, health))
            continue;
        node.configured = true;
        node.nmt = uint8_t(view->nmt);
        node.nmtSeen = view->nmtTime.present;
        node.heartbeat = health.lastHeartbeatKnown;
        node.lastHeartbeatUs = health.lastHeartbeatUs;
        node.bootUps = health.bootUps;
        node.emcy = view->emcyCount;
        node.sessions = view->serverSessions;
        node.unresolved = services.unresolved(uint8_t(index));
        node.stopped = health.reuseStopped;
    }
}

bool MixedFrames::frameFinal(unsigned index) const noexcept {
    const MixedFrameRecord& r = frames_[index];
    return r.closed && (endReady_ || r.released || !r.attempted || r.admission != O::BusAdmission::ACCEPTED);
}

bool MixedFrames::observed() const noexcept {
    for (const MixedFrameRecord& r : frames_)
        if (!r.attempted || r.admission != O::BusAdmission::ACCEPTED || r.result.outcome != O::RawOutcome::LOCAL_TX ||
            !r.result.reportKnown || !r.result.report.transmitted || !r.released)
            return false;
    return deactivated_ && !controllerEvents_ && !ringDropped_ && after_.stats.rxLost == before_.stats.rxLost;
}

bool MixedFrames::takeLine(char* out, size_t size) noexcept {
    if (!out || size < MIXED_LINE_BYTES || !started_)
        return false;
    bool written = false;
    while (!written)
        if (!formatNext(out, size, written))
            return false;
    return true;
}

// One cursor step. @return False while the next line's facts are not final yet; true after a step,
// with written set when out holds a line.
bool MixedFrames::formatNext(char* out, size_t size, bool& written) noexcept {
    int n = -1;
    char data[17];
    switch (section_) {
    case BEGIN:
        n = std::snprintf(out, size,
                          "MIXED begin frames=%u plan=shared ranges=%u review=%08lx reviewed=%u windowUs=%lu "
                          "deadlineUs=%lu t=%llu; each frame sent once, no retry\n",
                          unsigned(MIXED_FRAMES), unsigned(mixedPlan().count), static_cast<unsigned long>(MIXED_REVIEW),
                          unsigned(MIXED_REVIEWED), static_cast<unsigned long>(MIXED_WINDOW_US),
                          static_cast<unsigned long>(MIXED_DEADLINE_US), static_cast<unsigned long long>(beginUs_));
        section_ = BEFORE_COUNTERS;
        break;
    case BEFORE_COUNTERS:
        n = countersLine(out, size, "before", before_);
        section_ = BEFORE_BUS;
        break;
    case BEFORE_BUS:
        n = busLine(out, size, "before", before_);
        section_ = BEFORE_NODES;
        item_ = 0;
        break;
    case BEFORE_NODES:
        n = nodeLine(out, size, "before", before_, item_);
        if (++item_ >= BENCH_NODES) {
            section_ = FRAME_LINES;
            item_ = 0;
        }
        break;
    case FRAME_LINES: {
        const unsigned index = item_ / PARTS, part = item_ % PARTS;
        if (index >= MIXED_FRAMES) {
            section_ = AFTER_COUNTERS;
            item_ = 0;
            return true;
        }
        if (!frameFinal(index))
            return false;
        const MixedFrameRecord& r = frames_[index];
        if (part == 0) {
            Frame frame;
            mixedFrame(index, frame);
            payloadHex(frame, data);
            ++item_;
            if (!r.attempted || r.admission != O::BusAdmission::ACCEPTED) {
                n = std::snprintf(out, size, "MIXED frame=%u id=%lx ext=%u dlc=%u data=%s admission=%s\n", index,
                                  static_cast<unsigned long>(frame.id), unsigned(frame.extended), unsigned(frame.dlc),
                                  data, r.attempted ? admissionName(r.admission) : "skipped");
                break;
            }
            const O::RawResult& x = r.result;
            n = std::snprintf(out, size,
                              "MIXED frame=%u id=%lx ext=%u dlc=%u data=%s admission=accepted admitted=%llu "
                              "outcome=%s terminal=%llu handed=%u enqueued=%u handoff=%llu retired=%u retiredAt=%llu "
                              "unsent=%u report=%u transmitted=%u earliest=%llu latest=%llu sdk=%s serial=%lu "
                              "released=%u\n",
                              index, static_cast<unsigned long>(frame.id), unsigned(frame.extended),
                              unsigned(frame.dlc), data, static_cast<unsigned long long>(r.admittedUs),
                              outcomeName(x.outcome), static_cast<unsigned long long>(r.terminalUs),
                              unsigned(x.handed), unsigned(x.enqueueAccepted),
                              static_cast<unsigned long long>(x.handoffUs), unsigned(x.retired),
                              static_cast<unsigned long long>(x.retiredUs), unsigned(x.provedUnsent),
                              unsigned(x.reportKnown), unsigned(x.reportKnown && x.report.transmitted),
                              static_cast<unsigned long long>(x.completionEarliestUs),
                              static_cast<unsigned long long>(x.completionLatestUs), sdkName(r.sdkKnown, r.sdk),
                              static_cast<unsigned long>(r.serial), unsigned(r.released));
        } else if (part == 1) {
            ++item_;
            if (!r.attempted)
                return true;
            n = std::snprintf(out, size,
                              "MIXED window frame=%u from=%llu end=%llu sdo1=%u sdo2=%u emcy1=%u emcy2=%u boot=%u "
                              "heartbeats=%u raw=%u other=%u\n",
                              index, static_cast<unsigned long long>(r.windowStartUs),
                              static_cast<unsigned long long>(r.windowEndUs), unsigned(r.sdo[0]), unsigned(r.sdo[1]),
                              unsigned(r.emcy[0]), unsigned(r.emcy[1]), unsigned(r.boot), unsigned(r.heartbeats),
                              unsigned(r.raw), unsigned(r.other));
        } else {
            if (seenCursor_ >= seenCount_ || seen_[seenCursor_].index != index) {
                ++item_;
                return true;
            }
            const MixedSeen& s = seen_[seenCursor_++];
            const O::ReceivedFrame& f = s.frame;
            payloadHex(f.frame, data);
            char field[24] = "";
            if (data[0])
                std::snprintf(field, sizeof field, " data=%s", data);
            n = std::snprintf(out, size,
                              "MIXED rx frame=%u why=%s id=%lx ext=%u rtr=%u dlc=%u%s exact=%u t=%llu bounds=%u "
                              "lo=%llu hi=%llu epoch=%lu\n",
                              index, s.why <= WHY_PLAN ? WHY_NAMES[s.why] : "unknown",
                              static_cast<unsigned long>(f.frame.id), unsigned(f.frame.extended),
                              unsigned(f.frame.rtr), unsigned(f.frame.dlc), field, unsigned(f.receivedTimeKnown),
                              static_cast<unsigned long long>(f.receivedUs), unsigned(f.receiveBoundsKnown),
                              static_cast<unsigned long long>(f.receivedEarliestUs),
                              static_cast<unsigned long long>(f.receivedLatestUs),
                              static_cast<unsigned long>(f.controllerEpoch));
        }
        break;
    }
    case AFTER_COUNTERS:
        if (!endReady_)
            return false;
        n = countersLine(out, size, "after", after_);
        section_ = AFTER_BUS;
        break;
    case AFTER_BUS:
        n = busLine(out, size, "after", after_);
        section_ = AFTER_NODES;
        item_ = 0;
        break;
    case AFTER_NODES:
        n = nodeLine(out, size, "after", after_, item_);
        if (++item_ >= BENCH_NODES) {
            section_ = END_LINE;
            item_ = 0;
        }
        break;
    case END_LINE: {
        unsigned sent = 0, transmitted = 0, released = 0;
        uint32_t replies = 0, emcy = 0, boot = 0;
        for (const MixedFrameRecord& r : frames_) {
            sent += r.attempted && r.admission == O::BusAdmission::ACCEPTED;
            transmitted += r.result.outcome == O::RawOutcome::LOCAL_TX && r.result.reportKnown &&
                           r.result.report.transmitted;
            released += r.released;
            for (unsigned node = 0; node < BENCH_NODES; ++node) {
                replies += r.sdo[node];
                emcy += r.emcy[node];
            }
            boot += r.boot;
        }
        const bool quiet = !replies && !emcy && !boot && !rawTotal_;
        n = std::snprintf(out, size,
                          "MIXED end verdict=%s frames=%u sent=%u transmitted=%u released=%u deactivated=%u "
                          "replies=%lu emcy=%lu bootUps=%lu raw=%lu seen=%u seenLost=%lu ringDropped=%lu "
                          "controller=%lu stale=%lu otherTx=%lu quiet=%u t=%llu; observation only, no qualification\n",
                          observed() ? "observed" : "incomplete", unsigned(MIXED_FRAMES), sent, transmitted, released,
                          unsigned(deactivated_), static_cast<unsigned long>(replies),
                          static_cast<unsigned long>(emcy), static_cast<unsigned long>(boot),
                          static_cast<unsigned long>(rawTotal_), seenCount_, static_cast<unsigned long>(seenLost_),
                          static_cast<unsigned long>(ringDropped_), static_cast<unsigned long>(controllerEvents_),
                          static_cast<unsigned long>(stale_), static_cast<unsigned long>(otherSubmissions_),
                          unsigned(quiet), static_cast<unsigned long long>(endUs_));
        endTaken_ = true;
        section_ = RELEASED_LINE;
        break;
    }
    case RELEASED_LINE:
        if (!releasedLine_) {
            if (phase_ == Phase::HELD)
                return false;
            section_ = DONE;
            return true;
        }
        n = std::snprintf(out, size,
                          "MIXED released t=%llu; raw domain deactivated, CANopen configuration unlocked\n",
                          static_cast<unsigned long long>(releasedUs_));
        releasedLine_ = false;
        section_ = DONE;
        break;
    default:
        return false;
    }
    written = true;
    if (!put(size, n)) {
        static const char failure[] = "OUTPUT_FORMAT_ERROR; evidence incomplete\n";
        std::memcpy(out, failure, sizeof failure); // size >= MIXED_LINE_BYTES holds it.
    }
    return true;
}

namespace {
void freeRun(MixedRun*& run, const BenchAllocator& allocator) noexcept {
    run->~MixedRun();
    allocator.release(allocator.context, run);
    run = nullptr;
}
} // namespace

size_t mixedRunBytes() noexcept {
    return sizeof(MixedRun);
}

const char* beginMixedRun(MixedRun*& run, FirmwareProbe& firmware, SoakTwaiTap& tap, const BenchAllocator& allocator,
                          uint64_t nowUs, uint32_t& claimed) noexcept {
    if (!allocator.allocate || !allocator.release)
        return "memory";
    if (run && run->frames.finished())
        freeRun(run, allocator);
    if (run) {
        // Still active, holding its domain or owing its released line: its own refusal, and its block stays.
        const char* refusal = run->frames.begin(nowUs);
        claimed = run->frames.claimedId();
        return refusal;
    }
    void* block = allocator.allocate(allocator.context, alignof(MixedRun), sizeof(MixedRun));
    if (!block)
        return "memory";
    MixedRun* fresh = new (block) MixedRun(firmware, tap);
    const char* refusal = fresh->frames.begin(nowUs);
    if (refusal) {
        // Nothing was activated or sent, so nothing borrows the block.
        claimed = fresh->frames.claimedId();
        freeRun(fresh, allocator);
        return refusal;
    }
    run = fresh;
    return nullptr;
}

void serviceMixedRun(MixedRun*& run, const BenchAllocator& allocator, uint64_t nowUs) noexcept {
    if (!run)
        return;
    // Finished means deactivated, which the owner grants only with every raw result released; its
    // callbacks are cleared then, and the tap stopped copying into the ring before the release began.
    if (run->frames.finished())
        freeRun(run, allocator);
    else
        run->frames.service(nowUs);
}

bool takeMixedLine(MixedRun* run) noexcept {
    return run && run->frames.takeLine(run->line, sizeof run->line);
}
} // namespace MotorControlCANExample
