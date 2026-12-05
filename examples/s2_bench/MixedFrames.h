/** @file MixedFrames.h
 * @brief Prompt 63 item 6 on the S2 bench: a few reviewed non-CANopen frames on the CANopen fixture.
 * SPDX-License-Identifier: MIT
 *
 * Application only: no SDK headers, clock or retry. One cooperative caller services the firmware
 * first, then this object, on the owner task, and ends the pass with FirmwareProbe::dispatchAdmitted.
 * The run's storage comes from the caller's allocator only for the run's lifetime (MixedRun below), so
 * that between runs the bench keeps one pointer instead of about 5.7 KB of static RAM.
 *
 * The single byte `f` declares one shared raw protocol domain through the owner's reviewed plan API
 * (CanBusOwner::activateRawDomain, docs/can_owner.md "Raw protocol domains") whose ranges cover exactly
 * the frames below, sends each frame once through CanBusOwner::admitRaw, watches the bus for a fixed
 * window after each frame's terminal, and then releases every result and deactivates the domain, so that
 * the ordinary CANopen bench keeps working in the same boot. Nothing is retried, and nothing here is a
 * qualification: the end line's verdict is `observed` or `incomplete`.
 *
 * The reviewed frames, each DLC 8 data with the payload 40 00 10 00 00 00 00 00 (an SDO expedited
 * upload request for 1000:00 as CiA 301 lays it out; never a first byte an NMT command uses):
 *  - 0x18040601, 29-bit. Its base-ID field (bits 28..18) and its low 11 bits are both 0x601, so a
 *    device that ignores the format bit and reads either part as an 11-bit identifier sees node 1's
 *    SDO request for 1000:00, a harmless read whose 0x581 reply would show the confusion. A conforming
 *    CANopen device ignores the frame: no 0x581 reply is the expectation.
 *  - 0x680, 0x681, 0x682 and 0x6DF, 11-bit: function code 1101b, which the CiA 301 predefined
 *    connection set leaves unused, inside the block that IdentifierPlan's shared-mode check admits
 *    (it refuses 0x601-0x67F and 0x6E0-0x6FF). 0x680 and 0x6DF are the bounds of that block;
 *    0x681 and 0x682 carry the fixture nodes' numbers in their low seven bits, so a device decoding
 *    only the node bits would answer on 0x581 or 0x582. None is in the CL86-C EDS default set
 *    (docs/reference/vendor/LC_StepDriverCAN_V1.1.eds: $NODEID+0x80, 0x180..0x500, 0x580, 0x600) or
 *    the heartbeat 0x700+node.
 *
 * Refusals come before any owner call: a running controller, an open transmit gate, a free probe-drop
 * experiment, no SDO, NMT or SYNC request in flight, both fixture routes configured, a valid plan and
 * no planned identifier claimed by the CANopen side (SdoClient::canopenIdentifierClaimed). The owner's
 * own refusal of the activation is reported as such and never bypassed. The caller refuses the
 * bench's own holds (records, trials, soak, capture, PDO watch, console, NMT, dumps, link watch, marker).
 *
 * While a run is active the receive copies of SoakTwaiTap are this object's (the PDO watch and the
 * silent capture use the same single ring), and the tap's submission records are drained here. The
 * lines are taken one at a time by takeLine, in a fixed order; nothing is lost when the console is slow,
 * because every value is held in this object until its line is taken.
 *
 * What a line says is the local evidence: the owner's raw result (handoff, final controller report,
 * retirement), the submission copied at the SDK boundary, received frames copied at the driver boundary,
 * and the owner's and controller's counters before and after. Receiving no reply in a window proves
 * nothing about frames the controller may have filtered or lost; the counters show losses it reported.
 */
#pragma once
#include "BenchHeap.h"
#include "BenchNodes.h"
#include "FirmwareProbe.h"
#include "Soak.h"

namespace MotorControlCANExample {
enum {
    MIXED_FRAMES = 5,            ///< Reviewed frames, sent in order, each at most once.
    MIXED_WINDOW_US = 200000,    ///< Watch window after each frame's terminal, microseconds.
    MIXED_DEADLINE_US = 100000,  ///< Each frame's owner deadline after its admission, microseconds.
    MIXED_RELEASE_US = 1000000,  ///< Bound on releasing results and deactivating before the end line.
    MIXED_SEEN = 16,             ///< Watched received frames listed; later ones are only counted.
    MIXED_PER_NODE = 12,         ///< Reviewed CANopen identifiers of one fixture drive.
    MIXED_REVIEWED = MIXED_PER_NODE * BENCH_NODES, ///< Reviewed CANopen identifiers of the fixture drives.
    MIXED_LINE_BYTES = 448       ///< Buffer size takeLine requires; every line fits it whole.
};
/** Fixture review identity passed to activateRawDomain: the review of 2026-12-05 covering the two
 * CL86-C drives at nodes 1 and 2, their EDS default identifiers and the frames above. */
const uint32_t MIXED_REVIEW = 0x20261205u;

/** @param index 0..MIXED_FRAMES - 1, in send order. @param output The reviewed frame, published only on
 * true. @return False past the table. */
bool mixedFrame(unsigned index, MotorControlCAN::Frame& output) noexcept;
/** @return The shared plan covering exactly the reviewed frames: 0x680-0x682, 0x6DF and 0x18040601. */
MotorControlCANOwner::IdentifierPlan mixedPlan() noexcept;
/** Fill the fixture review's CANopen identifiers: for nodes 1..BENCH_NODES, the CL86-C EDS defaults
 * (EMCY, TPDO1-4, RPDO1-4, SDO response and request) and the heartbeat, all 11-bit.
 * @param output MIXED_REVIEWED entries, overwritten. @return MIXED_REVIEWED. */
size_t mixedReviewedIds(MotorControlCANOwner::IdentifierRange (&output)[MIXED_REVIEWED]) noexcept;

/** One fixture node as the owner and the network state held it at a snapshot. */
struct MixedNode {
    bool configured = false;  ///< Channel, node view and owner health existed.
    uint8_t nmt = 0;          ///< NodeSnapshot::nmt as a raw state value.
    bool nmtSeen = false;     ///< NodeSnapshot::nmtTime.present.
    bool heartbeat = false;   ///< Health::lastHeartbeatKnown.
    uint64_t lastHeartbeatUs = 0; ///< Health::lastHeartbeatUs.
    uint32_t bootUps = 0;     ///< Health::bootUps.
    uint32_t emcy = 0;        ///< NodeSnapshot::emcyCount, accepted EMCY frames.
    uint32_t sessions = 0;    ///< NodeSnapshot::serverSessions.
    bool unresolved = false;  ///< SdoClient::unresolved.
    bool stopped = false;     ///< Health::reuseStopped.
};
/** Counters at one point of the run: before the activation or after the deactivation attempt. */
struct MixedSnapshot {
    uint64_t atUs = 0;  ///< Owner time of the snapshot.
    MotorControlCANOwner::Stats stats; ///< Owner counters, copied.
    bool busRead = false; ///< FirmwareProbe::readBusCounters returned true.
    TwaiErrorCounters bus; ///< TWAI state, TEC, REC, bus errors and arbitration losses, when read.
    MixedNode nodes[BENCH_NODES]; ///< Node n at index n - 1.
};
/** One reviewed frame's local evidence. */
struct MixedFrameRecord {
    bool attempted = false; ///< admitRaw was called for it.
    MotorControlCANOwner::BusAdmission admission = MotorControlCANOwner::BusAdmission::INVALID; ///< When attempted.
    bool terminal = false;  ///< The owner's result became terminal, copied into result.
    bool released = false;  ///< releaseRaw succeeded.
    bool closed = false;    ///< Its window ended, or it will not be sent.
    /** Owner times: admission, the service that first saw the terminal, and the window. The window
     * runs from the previous frame's window end (the run's start for frame 0) to this frame's. */
    uint64_t admittedUs = 0, terminalUs = 0, windowStartUs = 0, windowEndUs = 0;
    MotorControlCANOwner::RawRequestId id; ///< Exact admission, when accepted.
    MotorControlCANOwner::RawResult result; ///< Last copy before its release.
    bool sdkKnown = false;  ///< A SoakTwaiTap submission record matched this frame.
    TwaiSubmit sdk = TwaiSubmit::DEFERRED; ///< That record's SDK boundary result.
    uint32_t serial = 0;    ///< That record's adapter handoff serial.
    uint16_t sdo[BENCH_NODES] = {};  ///< Frames received on 0x580 + node in its window.
    uint16_t emcy[BENCH_NODES] = {}; ///< Frames received on 0x80 + node.
    uint16_t boot = 0;      ///< Boot-up frames (0x700 + node, first byte 0).
    uint16_t heartbeats = 0; ///< Other frames on 0x700 + node.
    uint16_t raw = 0;       ///< Raw-domain receive callbacks: plan frames CANopen did not accept.
    uint16_t other = 0;     ///< Every other received frame.
};
/** One listed received frame: a copy from the driver boundary and why it was listed. */
struct MixedSeen {
    MotorControlCANOwner::ReceivedFrame frame; ///< Copied frame and its capture bounds.
    uint8_t index = 0; ///< Frame record whose window it arrived in.
    uint8_t why = 0;   ///< Classification, see MixedFrames.cpp.
};

/** The `f` run; see the file comment. Allocates nothing itself. Stationary: from begin until the domain
 * is deactivated the owner's raw callbacks and the tap's receive copies borrow its address. */
class MixedFrames {
  public:
    /** @param firmware Assembly whose owner carries the domain. @param tap The assembly's driver tap. */
    MixedFrames(FirmwareProbe& firmware, SoakTwaiTap& tap) noexcept;
    MixedFrames(const MixedFrames&) = delete;            ///< The owner borrows this address.
    MixedFrames& operator=(const MixedFrames&) = delete; ///< The owner borrows this address.
    /** Check the module's own preconditions, take the before snapshot and activate the domain.
     * The caller has already refused its bench holds and configured the fixture routes.
     * @param nowUs Owner time. @return nullptr when the run started, else a refusal word; nothing sent
     * either way. "claimed" names the identifier in claimedId(). */
    const char* begin(uint64_t nowUs) noexcept;
    /** After the firmware turn: copy evidence and advance one step; admits at most one frame.
     * @param nowUs Owner time, or a later platform time after an owner progression failure. */
    void service(uint64_t nowUs) noexcept;
    /** Take the next evidence line.
     * @param out Buffer of at least MIXED_LINE_BYTES. @param size Its size; smaller is refused, never cut.
     * @return True when out holds one whole line ending in LF. */
    bool takeLine(char* out, size_t size) noexcept;
    /** @return True from begin until the end line has been taken: the bench admits only inspection. */
    bool active() const noexcept { return started_ && !endTaken_; }
    /** @return True after an end line that reported the domain still held, until it is deactivated. */
    bool holding() const noexcept { return phase_ == Phase::HELD; }
    /** @return True once a started run has deactivated its domain, stopped copying received frames and
     * handed out its last line (the end line, or the later released line): nothing borrows it any more. */
    bool finished() const noexcept {
        return started_ && endTaken_ && phase_ == Phase::IDLE && deactivated_ && !copying_ && !releasedLine_;
    }
    /** @return Identifier of the last "claimed" refusal. */
    uint32_t claimedId() const noexcept { return claimed_; }

  private:
    enum class Phase : uint8_t { IDLE, SEND, WAIT, WATCH, RELEASE, HELD };
    static void received(void* context, const MotorControlCANOwner::ReceivedFrame& frame, uint64_t nowUs);
    static void controller(void* context, MotorControlCAN::CANOPEN::ControllerState state, uint32_t epoch,
                           uint64_t nowUs);
    void snapshot(MixedSnapshot& output, uint64_t nowUs) noexcept;
    void drain() noexcept;
    void classify(const MotorControlCANOwner::ReceivedFrame& frame) noexcept;
    void admit(uint64_t nowUs) noexcept;
    void closeWindow(uint64_t nowUs) noexcept;
    void stopSending(uint64_t nowUs) noexcept;
    bool retire(uint64_t nowUs) noexcept;
    void finish(uint64_t nowUs) noexcept;
    bool frameFinal(unsigned index) const noexcept;
    bool observed() const noexcept;
    bool formatNext(char* out, size_t size, bool& written) noexcept;

    FirmwareProbe& firmware_;
    SoakTwaiTap& tap_;
    Phase phase_ = Phase::IDLE;
    bool started_ = false, endReady_ = false, endTaken_ = false, copying_ = false;
    bool deactivated_ = false, releasedLine_ = false;
    unsigned current_ = 0;  ///< Frame being sent or watched; MIXED_FRAMES once sending stopped.
    uint64_t beginUs_ = 0, watchUntilUs_ = 0, releaseByUs_ = 0, endUs_ = 0, releasedUs_ = 0;
    uint32_t claimed_ = 0, controllerEvents_ = 0, stale_ = 0, otherSubmissions_ = 0, seenLost_ = 0;
    uint32_t ringDropped_ = 0, rawTotal_ = 0;
    MixedSnapshot before_, after_;
    MixedFrameRecord frames_[MIXED_FRAMES];
    MixedSeen seen_[MIXED_SEEN];
    unsigned seenCount_ = 0;
    ReceiveRing ring_;
    MotorControlCANOwner::IdentifierRange reviewed_[MIXED_REVIEWED];
    // Line cursor: section, item within it, and the listed frames already printed.
    unsigned section_ = 0, item_ = 0, seenCursor_ = 0;
};

/** One `f` run's storage: the run and its line buffer in one block from the caller's allocator, placed
 * by beginMixedRun and freed by serviceMixedRun once the run is finished. */
struct MixedRun {
    /** @param firmware Assembly whose owner carries the domain. @param tap The assembly's driver tap. */
    MixedRun(FirmwareProbe& firmware, SoakTwaiTap& tap) noexcept : frames(firmware, tap) {}
    MixedFrames frames;          ///< The run itself.
    char line[MIXED_LINE_BYTES]; ///< The line takeMixedLine last produced.
};
/** @return Bytes beginMixedRun requests for one run, sizeof(MixedRun), at alignment alignof(MixedRun). */
size_t mixedRunBytes() noexcept;
/** Start an `f` run in a block allocated for it. A finished run's block is freed first. A run still
 * active, holding its domain or owing its released line keeps its block and is refused by MixedFrames.
 * @param run Null, or the current run; set to the new block only when the run started.
 * @param firmware Assembly whose owner carries the domain. @param tap The assembly's driver tap.
 * @param allocator Allocator and release both required. A refused block is "memory"; never retried.
 * @param nowUs Owner time. @param claimed Set to the identifier named by a "claimed" refusal.
 * @return nullptr when the run started, else a refusal word; nothing sent either way. A refused new run's
 * block is freed before the return. */
const char* beginMixedRun(MixedRun*& run, FirmwareProbe& firmware, SoakTwaiTap& tap, const BenchAllocator& allocator,
                          uint64_t nowUs, uint32_t& claimed) noexcept;
/** Service the run after the firmware turn (MixedFrames::service), or free its block when it is finished
 * and set run to null. Never frees while the domain is active, a raw result is held or a line is owed.
 * @param run Null or the current run. @param allocator The allocator that granted it. @param nowUs As service. */
void serviceMixedRun(MixedRun*& run, const BenchAllocator& allocator, uint64_t nowUs) noexcept;
/** @param run Null or the current run. @return True when run->line holds the next whole line ending in LF,
 * valid until the next call on the run; the caller prints or copies it before the next serviceMixedRun. */
bool takeMixedLine(MixedRun* run) noexcept;
/** @return True while a run exists and is active (MixedFrames::active). */
inline bool mixedRunActive(const MixedRun* run) noexcept { return run && run->frames.active(); }
/** @return True while a run exists and holds its domain after its end line (MixedFrames::holding). */
inline bool mixedRunHolding(const MixedRun* run) noexcept { return run && run->frames.holding(); }
} // namespace MotorControlCANExample
