/** @file BenchConsole.h
 * @brief The shared JSONL console on the S2 bench image, beside the bench's own line protocol.
 * SPDX-License-Identifier: MIT
 *
 * Application only: no SDK headers, heap, clock, retries or writes of its own. One ProbeConsole
 * with one ProbeDevice runs over the firmware's own application, owner and service store, exactly
 * as EspProbeMain wires them; nothing here sends a frame. Every console request still goes through
 * the console's own typed routes, read-effect gate and retained results.
 *
 * Input. main.cpp keeps the bench's single-byte commands and its collected lines unchanged. A
 * line whose first byte at idle is `@` is collected here whole, up to its CR or LF, and only then
 * classified and either fed to the console or refused here (benchConsoleGate). A line longer than
 * LINE_CAPACITY - 1 bytes, or one still incomplete after COLLECT_TIMEOUT_US, is dropped unseen by
 * the console: a partial command is never dispatched.
 *
 * Output. Each JSONL row is copied whole to the platform queue. Console and urgent replies
 * have priority over low-priority bench dumps. While a trial consumes owner diagnostics it
 * forwards a copy to the console's bounded trace queue.

 *
 * Each active trial owns its primary address and any partner or observer. Console operations
 * on another controlled row can proceed. Interface-wide captures and discovery share the owner.
 * An explicit stop uses its own axis attachment and budget. A changed console selection must
 * be selected again before a new ordinary operation.
 *
 * Paired arming (2026-11-16). ARM_MOVE_PAIR (`Ta`) and ARM_VELOCITY_PAIR (`Te`) acquire both nodes' reads in
 * one record; service() then arms each axis exactly as from its own TY or TB, the first node and then
 * the second, and reports one notice: `CONSOLE armed pair nodes=1,2 ...` or `CONSOLE arm refused node=N
 * ...; pair: this trial armed neither node`. A retained operation on either axis refuses both before
 * anything is named; a refusal of the second withdraws the first's motion prerequisites (armedTrial 0)
 * and keeps its stop named. main.cpp prints a one-line summary of that record instead of dumping it, so
 * neither the dump nor a second arming line delays the motion lines: both axes are armed before either
 * moves, within each arming's age cap. The full record stays retained: `d` dumps it once the console
 * retains no operation (dumpRefusal), and `r` is refused before that dump. Admissions and results stay
 * per axis: paired arming claims no simultaneous or atomic motion.
 *
 * Motion. The console's motion routes act on one BenchAxis per node: a ProbeMotion over the bench
 * route's own AxisSession of that node, with its live route, AxisConfig and AxisReference. Nothing
 * here acquires a prerequisite: a successful ARM_MOVE or ARM_VELOCITY route (BenchRoute.h) acquires
 * the identity and full read(s) exactly as MOVE and VELOCITY do, and service() then names them, with
 * the arming line's evidence, through ProbeMotion's setters, attaches that node's ProbeMotion to the
 * console and reports one notice line. ARM_WITNESS's two reads only give the AxisReference the console's
 * stepsperturn and axis origin consume; it names no motion prerequisite. Each axis owns copies of
 * its acquired reads and their original times; another axis may reuse the route scratch. A motion
 * line still needs current native prerequisites and any per-boot caps the route has set (RouteCaps, off by
 * default); each admission the
 * console then makes is counted with the bench routes' (BenchRoute::countConsoleMotion). Before a
 * `stop` is fed, the stop prerequisites are named again, from the arming's stop budgets and the
 * latest complete state: the session's last move or velocity cycle, else the arming's read while it
 * stands, else the session's empty read, which leaves only the policy's best-effort fallback.
 */
#pragma once
#include "BenchHeap.h"
#include "BenchRoute.h"
#include "ProbeConsole.h"
#include "CanRuntimeMotion.h"

namespace MotorControlCANExample {
/** What the bench holds in this turn, as main.cpp derives it from its own flags. */
struct BenchActivity {
    /** A bench record (route, raw, PDO, D, K, H, identity), retained NMT request, soak or capture
     * holds or may use the owner. A terminal settled arming record does not. */
    unsigned routeNode = 0, observerNode = 0, pairedNode = 0; ///< Active trial addresses, zero if absent.
    bool wire = false;
    bool listing = false;    ///< A bench network listing (`n`) drains network observations.
    bool holdOutput = false; ///< A bench record dump, listing, response or NMT result waits for room.
};
/** One turn's bench facts as main.cpp's own flags hold them. benchActivity, trialLineRefusal and dumpRefusal
 * are that image's admission policy (2026-11-16); the native console suite drives the same functions. */
struct BenchHolds {
    const RouteRecord* trial = nullptr; ///< BenchRoute's record, active or retained.
    /** An identity, raw, PDO or commissioning (D, K, H) record, active or retained, or a mixed-frame
     * run (`f`) active or holding its raw domain. */
    bool records = false;
    bool soak = false;          ///< A soak runs.
    bool nmt = false;           ///< An NMT request is retained.
    bool nmtUnreported = false; ///< That request's result line has not been written yet.
    bool capture = false;       ///< A capture blocks owner work (SilentCapture::blocking).
    bool dumping = false;       ///< A bench record dump is in progress.
    bool listing = false;       ///< A bench network listing (`n`) is in progress.
    bool retained = false;      ///< A one-shot response waits for UART room; no input is taken meanwhile.
    bool console = false;       ///< BenchConsole::holds(), after the console's turn.
    bool controller = false;    ///< The CAN controller is ready.
};
/** @return What the console sees of the bench in this turn. A terminal settled arming record, single or
 * paired, holds only its dump: the console's motion it armed may run. Pure. */
BenchActivity benchActivity(const BenchHolds& holds) noexcept;
/** @return Refusal for the incoming trial's addressed rows and any interface-wide collector. */
const char* trialLineRefusal(const BenchHolds& holds) noexcept;
/** @return Refusal when another dump owns the single UART cursor or there is no terminal. */
const char* dumpRefusal(const BenchHolds& holds, bool terminal) noexcept;
/** How a complete console line may pass the bench. */
enum class ConsoleGate : uint8_t {
    ALWAYS,       ///< Inspection, local host intent, or the console's own retained results.
    IDLE_BENCH,   ///< Owner work or shared-state change: refused while the bench holds wire work.
    IDLE_LISTING, ///< Discovery: as IDLE_BENCH, and refused during a bench network listing.
    NEVER         ///< Host recovery: this image has none.
};
/** @param line Parsed console line. @return Its gate on this image; pure. Unknown names are ALWAYS:
 * the console itself refuses them. */
ConsoleGate benchConsoleGate(const ConsoleLine& line) noexcept;
/** What take() did with a byte. */
enum class ConsoleInput : uint8_t {
    COLLECTING, ///< The line continues.
    FORWARDED,  ///< The complete line went to the console, which replies itself.
    REFUSED,    ///< The line reached nothing; reply() holds the one-shot response to print.
};
/** One node's console motion attachment, placed once by the caller on that node's first arming. */
struct BenchAxis {
    MotorControlCAN::LICHUAN_C::ReadTarget target; ///< ProbeMotion's live route, set at each arming.
    /** Live conversion facts: the session's binding and integer motor rpm, until the console's
     * `stepsperturn` or `axis origin` adds a scale or origin through ProbeMotion. */
    MotorControlCAN::AxisConfig axis;
    /** The relative arming's stationary witness (two fresh reads, as MOVE takes one); none otherwise. */
    MotorControlCAN::AxisReference reference;
    /** Owned arming evidence. Another axis's acquisition may reuse the route's scratch,
     * but never these reads or their original timestamps. */
    MotorControlCAN::LICHUAN_C::ReadContext armedState;
    MotorControlCAN::LICHUAN_C::IdentityObservation armedIdentity;
    uint32_t armedTrial = 0; ///< Zero before a successful arming; never an observation refresh.
    RouteKind armedKind = RouteKind::NONE; ///< Exact prerequisite acquisition kind.
    /** Over the bench route's own session. Only an explicit TY/TB allowChanges flag installs
     * ATTENDED_EXPERIMENT change prerequisites, scoped to that fresh arming trial/firmware;
     * every ordinary rearming closes both change kinds. No feedback relation is invented. */
    ProbeMotion& motion;
    /** @param firmware The assembly. @param session The route's session of this node.
     * @param motionStorage Stationary storage aligned and sized for ProbeMotion; borrowed for this object's life.
     * @param records This node's separate stationary record slots, borrowed for the same lifetime.
     * @param hold Shared operator hold for this node. */
    BenchAxis(FirmwareProbe& firmware, AxisSession& session, void* motionStorage, AxisRecords& records,
              EnableFaultHold* hold = nullptr) noexcept
        : motion(*new (motionStorage) ProbeMotion(firmware.app(), firmware.owner(), session, target, axis, reference, hold)) {
        motion.attachRecords(records);
    }
    ~BenchAxis() { motion.~ProbeMotion(); }
    BenchAxis(const BenchAxis&) = delete;            ///< ProbeMotion borrows the members.
    BenchAxis& operator=(const BenchAxis&) = delete; ///< ProbeMotion borrows the members.
};
/** The two large parts, each placed by the caller in a block of its own: on the S2 the largest free
 * internal heap block can be smaller than the whole console. The constructor borrows them for the
 * console's lifetime; only a console made by BenchConsole::place gives them back (close). */
struct BenchConsoleStorage {
    void* device = nullptr;  ///< sizeof(ProbeDevice) bytes, aligned for it.
    void* console = nullptr; ///< sizeof(ProbeConsole) bytes, aligned for it.
};
/** The bench's console facility. Stationary. The S2 places it with place() on the first `o` or `@` line and
 * gives it back with close() (`u`, 2026-12-10) once it holds nothing; the next `o` or `@` places a new one. */
class BenchConsole {
  public:
    enum {
        LINE_CAPACITY = ProbeConsole::LINE_CAPACITY, ///< With its NUL: at most 831 line bytes (prompt 58).
        REPLY_CAPACITY = 320, ///< With its NUL; main.cpp's one-shot response buffer is as large.
        NOTICE_CAPACITY = 192, ///< With its NUL: one arming notice.
        /** A console line still open this long after its `@` is dropped, as a T line is after 2 s. */
        COLLECT_TIMEOUT_US = 2000000,
        /** Console platform turns per service, each OUTPUT_BUDGET bytes: one whole record. */
        DRAIN_TURNS = unsigned(ProbeConsole::RECORD_CAPACITY) / unsigned(ProbePlatform::OUTPUT_BUDGET) + 1
    };
    /** Borrow the firmware's assembly; construction places the device helper and the console in the
     * caller's blocks, attaches the helper to the application and sets the read policy below. No
     * route, selection, request or output.
     * @param firmware Stationary assembly whose application and owner the console uses.
     * @param services That assembly's service store.
     * @param storage Two distinct blocks, borrowed for this object's life.
     */
    BenchConsole(FirmwareProbe& firmware, MotorControlCAN::CANOPEN::SdoClient& services,
                 const BenchConsoleStorage& storage) noexcept;
    /** Withdraw what names this object, its console or its device helper: the route's diagnostic tap, the node
     * table's change observer and edit guard and the application's device attachment. Then end the console's
     * and the helper's lifetimes in their blocks, which stay the caller's. Sends nothing. A runtime executor
     * (attachRuntimeMotion) must have been detached first (close does that). */
    ~BenchConsole();
    /** Place a console in three blocks from the allocator (ProbeDevice, ProbeConsole and this object), largest
     * first as the S2 heap plan needs, and construct it as the constructor does (2026-12-10).
     * @param firmware Stationary assembly. @param services Its service store.
     * @param allocator Supplies the blocks and, for close, their release; it outlives the console.
     * @return The console, or null for an allocator without release or a refused block, with every block
     * granted so far given back. */
    static BenchConsole* place(FirmwareProbe& firmware, MotorControlCAN::CANOPEN::SdoClient& services,
                               const BenchAllocator& allocator) noexcept;
    /** @return Why close() would refuse now (its reasons), or null when it would give the console back. Pure. */
    const char* closeRefusal() const noexcept;
    /** Give a placed console's three blocks back (2026-12-10, `u` on the S2 after every axis was disarmed), so that
     * routes that need RouteWork find the heap again in the same MCU boot. Sends nothing and changes nothing on a
     * drive or in the owner, the route, its sessions, the node table or the firmware's evidence.
     * Refused, with nothing changed, for: "none" (null), "fixed" (constructed in the caller's storage, not placed),
     * "commissioning" (a helper is attached), "axis" (an axis is attached or placed: disarm it first), "baseline"
     * (a node-setting baseline is kept, which the next helper would need for a restore; a confirmed restore
     * retires it when its helper is detached, see detachCommissioning, 2026-12-11), "persistence" (a
     * `persistence` save or restore was admitted: its per-node attempt count would restart), "startup" (the
     * checked-startup recipe was placed: it borrows the device helper), "console" (holds(): an operation, trace,
     * monitor or scan), "sync" (SYNC production active or a SYNC result retained), "group" (group stop members),
     * "runtime" (CanRuntimeMotion::idle is false: a runtime line, job, stop, queued command, result, supervised
     * transfer or repair), "input" (a line is being collected) or "output" (a record, reply or notice is
     * not yet out).
     * On success the attached runtime executor is detached (CanRuntimeMotion::detachConsole); the caller then
     * restores its default executor and ends the runtime object before the next runtime service (espCanDetach).
     * @param console Placed console; set to null on success. @return Null when closed, else the reason. */
    static const char* close(BenchConsole*& console) noexcept;
    BenchConsole(const BenchConsole&) = delete;            ///< Borrowed by its platform callbacks.
    BenchConsole& operator=(const BenchConsole&) = delete; ///< Holds live console state.
    /** The explicit console premise step (`o`), after main.cpp configured both bench routes:
     * record the controller's interface facts in the application. Sends nothing.
     * @param bitrate The bitrate `c` started the controller with. @return False for zero.
     */
    bool open(uint32_t bitrate) noexcept;
    /** Borrow the bench's route object, whose arming records this console consumes.
     * @param route Stationary, outliving this object. @return False for a different one. */
    bool attachRoute(BenchRoute& route) noexcept;
    /** Borrow one node's motion attachment, once. @param node 1 or 2. @param axis Stationary, over
     * that node's route session. @return False for an invalid node or a second attachment. */
    bool attachAxis(unsigned node, BenchAxis& axis) noexcept;
    /** Return the existing attachment or place its motion, arming evidence and record slots separately.
     * @param node Fixture node 1 or 2. @param session Its stationary session over this firmware owner.
     * @param hold Its shared operator hold. @param allocator Supplies both allocation and partial-failure
     * release, and later disarmAxis's release; it outlives the placement.
     * @return Attached axis, or null with no new attachment or retained allocation. */
    BenchAxis* placeAxis(unsigned node, AxisSession& session, EnableFaultHold& hold, const BenchAllocator& allocator) noexcept;
    /** Give a placed axis's three blocks back to the allocator that placed them (2026-12-10, `u` on the S2), so
     * that later routes find the heap again in the same MCU boot. Sends nothing and changes nothing on a drive:
     * it is not a stop, release or disable, and the node's route session, its fences, needs-stop facts and
     * enable hold stay with the bench route as they were. The node's console motion lines are then refused for
     * want of an attachment until a new arming (TY, TB, Ta or Te) places the axis again; its stop is then
     * the bench route's stop only, as before the first arming.
     * @param node Wire node of the table's current slot.
     * @return Null when the blocks were given back. Otherwise unchanged, with the reason: "node" (not in the
     * table), "none" (no axis), "fixed" (attached with attachAxis, not placed), "console" (holds(), or the
     * console or a group stop still refers to the attachment), "axis" (axisHeld: a retained ordinary result or
     * stop, or a busy session; or a startAction preparation), "records" (an operator record is loaded: drop it
     * first), "commissioning" (the helper over this node holds work, see commissioningHeld), "route" (a bench
     * route record of this node, its observer or its pair is held). An idle helper over this node is
     * detached before the console attachment is withdrawn, its baseline kept (detachCommissioning); a
     * "console" refusal after that leaves it detached, which loses nothing: the next commissioning line
     * places a helper again. */
    const char* disarmAxis(unsigned node) noexcept;
    /** @return Adapter slot of the wire address or an out-of-range value if absent. */
    unsigned slotFor(unsigned node) const noexcept { return unsigned(firmware_.nodes().slotFor(node)); }
    /** @return Configured CANopen address for a slot, or zero when empty. */
    unsigned nodeAt(unsigned slot) const noexcept {
        const auto* entry = firmware_.nodes().entry(slot);
        return entry ? entry->nodeId : 0;
    }
    /** @return True when arming this wire address would replace evidence still held by its console worker. */
    bool axisHeld(unsigned node) const noexcept;
    /** @return True while a console publication is waiting for transport capacity. */
    bool outputPending() const noexcept { return stagedSize_ || platform_.stats().outputUsed; }
    /** @return Whether this wire address has a motion attachment in its current table slot. */
    bool hasAxis(unsigned node) const noexcept { return slotFor(node) < BENCH_ROUTE_SLOTS && axes_[slotFor(node)]; }
    /** @param slot Physical slot, independent of the current declaration. @return Whether its blocks were placed. */
    bool axisPlaced(unsigned slot) const noexcept { return slot < BENCH_ROUTE_SLOTS && axes_[slot]; }
    /** @param slot Physical slot. @return Additional independently allocated live export storage. */
    size_t exportStorageBytes(unsigned slot) const noexcept {
        return route_ ? route_->exportStorageBytes(nodeAt(slot)) : 0;
    }
    /** Borrow the console's one commissioning helper (prompts 57 and 61), over node's route session and that
     * node's BenchAxis target, and attach it to the console: `persistence`, `communication`, `rpdo`,
     * `node-setting` and `pdo apply` then act on that node. Sends nothing. Without a helper those commands
     * are refused at once with their reason and nothing is transmitted.
     * @param node 1 or 2, with an attached axis. @param commissioning Stationary until detachCommissioning,
     * over that axis's session and target. @return False for an invalid node, no axis there, a helper
     * already attached or another owner graph. */
    bool attachCommissioning(unsigned node, ProbeCommissioning& commissioning) noexcept;
    /** Where the commissioning helper is built (2026-12-10). The S2 places it in the bench's shared record
     * arena, not in the heap: after `o` and two armings the heap has no 15,728-byte block left (image K), and a
     * commissioning line never runs beside a bench record, so the two never need the arena at once. */
    struct CommissioningPlacement {
        void* context = nullptr; ///< Passed back to place.
        /** Build a helper over the caller's own session that the selected axis uses (ProbeMotion lends it only
         * as const) and over that axis's target, in memory that stays put until the caller's next placement or
         * until main.cpp's arena takes another record. Called only with no helper attached.
         * @return The helper, or null for a session the caller does not own or when the memory holds a record
         * or is missing; sends nothing. */
        ProbeCommissioning* (*place)(void* context, const AxisSession& session,
                                     MotorControlCAN::LICHUAN_C::ReadTarget& target) = nullptr;
    };
    /** Set the placement. A commissioning line (see attachCommissioning) then places and attaches the helper
     * over the selected node's axis just before the line is dispatched, when none is attached or the attached
     * one serves another node and holds nothing; a placement that fails refuses the line with
     * `commissioning_needs_record_arena_release_bench_record`, before anything is sent. */
    void setCommissioningPlacement(const CommissioningPlacement& placement) noexcept { placement_ = placement; }
    /** @return True while the attached helper holds anything that must survive: a context (armed, preparing,
     * requested or terminal), a retained result or a preparation failure. Its recorded 2203 baseline (the value
     * a later `node-setting restore` writes back) no longer counts (2026-12-10): detachCommissioning keeps it
     * for its node in this object. It still counts in the one case where it cannot be kept: every keeping
     * entry holds another node's baseline. */
    bool commissioningHeld() const noexcept;
    /** Detach the helper from the console so that its memory can take another record. Sends nothing.
     * A baseline the helper recorded (ProbeCommissioning::recordedNodeBaseline) is first copied to this
     * object's entry for the helper's node, replacing an older one of that node (a later `node-setting set`
     * replaces the helper's own the same way); keptBaseline shows it. When the helper instead reports its
     * baseline retired (ProbeCommissioning::nodeBaselineRetired: a released restore ended STORED, so the value
     * was written back and read back equal), the entry for the helper's node is removed (2026-12-11). A helper
     * that holds no baseline for another reason, such as a refused adoption, leaves the entry unchanged.
     * @return True when none is attached now; false, unchanged, while commissioningHeld() or while the
     * console still refers to it (ProbeConsole::selectAxisServices). The caller destroys the object. */
    bool detachCommissioning() noexcept;
    /** The node-setting baseline kept for a node after its helper was detached (2026-12-10). It is offered
     * to the next helper attached for that same wire node (attachCommissioning), which takes it only while
     * idle with no baseline of its own and only if it passes the library's restore drive checks
     * (ProbeCommissioning::adoptNodeBaseline); a helper for any other node never sees it. It is kept
     * across a drive power cycle, a boot-up and a configuration epoch change, as the helper's own baseline
     * was: the restore's preparation checks the drive and its state again. A table edit does not move it:
     * it stays with the node number it was recorded for, and is offered again when that node is attached
     * again. close() refuses while one is kept. It goes when a helper whose confirmed restore retired it is
     * detached (detachCommissioning, 2026-12-11); otherwise on the S2 it lasts until an MCU reset.
     * @param node Wire node. @return The kept baseline, or null when none is kept for that node. */
    const MotorControlCAN::LICHUAN_C::NodeSettingBaseline* keptBaseline(unsigned node) const noexcept;
    /** @return The node the attached commissioning helper acts on, or zero without one. */
    unsigned commissioningNode() const noexcept { return commissioning_ ? commissioningNode_ : 0; }
    /** @return Physical slot whose axis the attached helper uses, or BENCH_ROUTE_SLOTS without one. */
    unsigned commissioningSlot() const noexcept { return commissioning_ ? commissioningSlot_ : unsigned(BENCH_ROUTE_SLOTS); }
    /** Borrow the application's record line storage for the console's `record save` and `record restore`
     * (prompt 58; ProbeConsole::attachRecordStore). main.cpp attaches the ESP-IDF NVS store; attaching
     * touches no flash, and nothing is saved or restored without that explicit command.
     * @param store Hook functions and their context, outliving this object.
     * @return False unchanged for a missing function or a replacement attachment. */
    bool attachRecordStore(const RecordStore& store) noexcept { return console_.attachRecordStore(store); }
    /** Take one input byte; the first byte of a line must be `@`.
     * @param byte Input byte. @param nowUs Supplied platform time.
     * @param bench The bench's activity, judged when the line ends.
     * @return COLLECTING until CR or LF; then FORWARDED or REFUSED.
     */
    ConsoleInput take(uint8_t byte, uint64_t nowUs, const BenchActivity& bench) noexcept;
    /** @return After REFUSED, the response line with its newline, until the next take. */
    const char* reply() const noexcept { return reply_; }
    /** @return True while a line is being collected. */
    bool collecting() const noexcept { return collecting_; }
    /** Drop the line being collected after an input loss: its bytes may be spliced. The caller retires the
     * buffered input and discards through the next line end, as ProbeConsole does after a loss.
     * @return The refusal to print: the console's own form correlated by the line's @ID when its prefix
     * arrived whole (`"command":"input"`, `"error":"input_lost"`), else `CONSOLE_REFUSED reason=input-loss`. */
    const char* abandon() noexcept;
    /** Drop a line still open after COLLECT_TIMEOUT_US; the console never sees it.
     * @param nowUs Supplied platform time. @return True when a line was dropped now. */
    bool expire(uint64_t nowUs) noexcept;
    /** One turn after the firmware's and the route's: a new arming's handoff, console service, then
     * its records to the UART queue.
     * @param nowUs Supplied platform time, nondecreasing. @param bench The bench's activity.
     */
    void service(uint64_t nowUs, const BenchActivity& bench) noexcept;
    /** @return The pending arming notice line with its newline, or null. */
    const char* notice() const noexcept { return notice_[0] ? notice_ : nullptr; }
    /** Mark the notice printed. */
    void clearNotice() noexcept { notice_[0] = 0; }
    /** @return True while the console retains an operation, traces owner diagnostics, monitors or
     * scans: the bench then admits no owner work of its own. */
    bool holds() const noexcept;
    /** @return True while the console's discovery scan drains network observations. */
    bool scanning() const noexcept { return device_.discovery().active(); }
    /** @param sequence Reservation. @param transfer Pending download.
     * @return True when it is one of this console's motion attachments' own downloads, or the commissioning
     * helper's held operation on its node's session. */
    bool ownsDownload(MotorControlCANOwner::SequenceId sequence,
                      const MotorControlCAN::CANOPEN::SdoTransfer& transfer) const noexcept;
    /** The owner handoff check of an owned download: ProbeMotion::preflight with this node's fault
     * decision: more than one EMCY since the arming, or one with a nonzero code. Stricter than
     * BenchRoute's own rule, which applies the same test per service turn and then moves its baseline:
     * this baseline is set once, at the node's successful move or velocity arming, so two no-error
     * (code 0) EMCYs at any time after it hold every later download too.
     * main.cpp returns this result and never falls through to a more permissive check.
     * @param sequence Reservation. @param transfer Pending download. @param nowUs Owner time.
     * @return False withdraws the download unsent. */
    bool preflight(MotorControlCANOwner::SequenceId sequence,
                   const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t nowUs) noexcept;
    /** @return The shared console, for inspection. */
    const ProbeConsole& console() const noexcept { return console_; }
    ProbeConsole& console() noexcept { return console_; }
    void attachRuntimeMotion(CanRuntimeMotion&) noexcept;
    /** @return The device helper, for inspection. */
    const ProbeDevice& device() const noexcept { return device_; }
    ProbeDevice& device() noexcept { return device_; } ///< Worker-local application attachment.
    /** @return The node whose motion the console's motion routes act on, 0 before any arming. */
    unsigned armedNode() const noexcept { return attached_; }

  private:
    static bool clock(void* context, uint64_t& output); ///< The firmware platform's clock.
    static bool write(void* context, uint8_t byte);
    void refuse(const ConsoleLine& line, const char* reason, uint64_t guardUs) noexcept;
    void remember() noexcept;
    bool sameSelection() const noexcept;
    bool policy() noexcept;
    const char* motionRefusal(const ConsoleLine& line, uint64_t now, uint64_t& guardUs) noexcept;
    const char* motionRefusal(unsigned node, RouteKind kind, bool change, uint64_t now, uint64_t& guardUs) noexcept;
    void nameStop(unsigned node, uint64_t nowUs) noexcept;
    unsigned selectedNode() const noexcept;
    void applyArming(uint64_t nowUs) noexcept;
    const char* arm(BenchAxis& axis, uint64_t nowUs) noexcept;
    bool fault(unsigned node) const noexcept;
    const char* lineGate(const ConsoleLine&, uint64_t, const BenchActivity&, uint64_t&) noexcept;
    const char* placeCommissioning() noexcept;
    const char* checkRuntime(const CanCommand&, const ConsoleLine*, uint64_t, uint64_t&) noexcept;
    void acceptedRuntime(const CanCommand&, const ConsoleLine*) noexcept;
    CanRuntimeMotion* runtime_ = nullptr;
    BenchActivity activity_;
    uint32_t previousOrdinary_[BENCH_ROUTE_SLOTS] = {}, previousHalt_[BENCH_ROUTE_SLOTS] = {}, previousFast_[BENCH_ROUTE_SLOTS] = {};
    bool armingCurrent(unsigned node, RouteKind kind) noexcept;
    FirmwareProbe& firmware_;
    ProbePlatform platform_; // The console's own byte queue; never the UART's.
    ProbeDevice& device_;
    ProbeConsole& console_;
    ProbeSync sync_; // Same sole owner; construction is passive.
    GroupStopMember groupRows_[BENCH_ROUTE_SLOTS]; // Reserved independently of normal console pressure.
    GroupStop groupStop_;
    char line_[LINE_CAPACITY] = {};
    uint16_t used_ = 0;
    bool collecting_ = false, overlong_ = false, hold_ = false;
    bool policySet_ = false; // The measured identity width policy reached the device helper.
    uint64_t startedUs_ = 0;
    char reply_[REPLY_CAPACITY] = {};
    char notice_[NOTICE_CAPACITY] = {};
    // One record as the console's platform writes it, until its newline is queued for the UART.
    uint8_t staged_[ProbeConsole::RECORD_CAPACITY] = {};
    uint16_t stagedSize_ = 0;
    // The application's selection after the console's last line: what the console selected.
    MotorControlCAN::LICHUAN_C::ReadTarget selection_;
    bool selected_ = false;
    // Motion: the route whose arming records are consumed, one attachment per node, the node the
    // console's motion routes act on, the last arming consumed and its line, scratch for armed().
    BenchRoute* route_ = nullptr;
    BenchAxis* axes_[BENCH_ROUTE_SLOTS] = {};
    // placeAxis's record slots and allocator per slot, for disarmAxis; records is null for an attachAxis axis.
    AxisRecords* records_[BENCH_ROUTE_SLOTS] = {};
    BenchAllocator placedBy_[BENCH_ROUTE_SLOTS];
    BenchAllocator heap_; // place()'s allocator, for close(); no release for a console built in the caller's storage.
    // detachCommissioning's kept baselines, one entry per node; node zero marks a free entry.
    struct KeptBaseline {
        unsigned node = 0;
        MotorControlCAN::LICHUAN_C::NodeSettingBaseline baseline;
    } kept_[BENCH_ROUTE_SLOTS];
    unsigned keepEntry(unsigned node) const noexcept; // The node's entry, else a free one, else BENCH_ROUTE_SLOTS.
    ProbeCommissioning* commissioning_ = nullptr; ///< attachCommissioning's helper, over commissioningNode_.
    unsigned commissioningNode_ = 0;
    unsigned commissioningSlot_ = BENCH_ROUTE_SLOTS; // Its physical slot; the table may be edited later.
    CommissioningPlacement placement_;
    unsigned attached_ = 0;
    uint32_t generation_[BENCH_ROUTE_SLOTS] = {};
    uint32_t consumedTrial_[BENCH_ROUTE_SLOTS] = {}; // The last arming record looked at, whatever its outcome.
    struct StopBudget {
        bool named = false; // A successful move or velocity arming of this node gave them.
        uint32_t deadlineMs = 0, bestEffortMs = 0, intervalMs = 0;
    } budgets_[BENCH_ROUTE_SLOTS];
    RouteArming arming_;
    RouteArming pairArming_; // A paired arming's second node, off the stack.
    uint32_t emcyBaseline_[BENCH_ROUTE_SLOTS] = {};
};
} // namespace MotorControlCANExample
