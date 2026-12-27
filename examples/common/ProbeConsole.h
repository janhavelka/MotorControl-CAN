/** @file ProbeConsole.h
 * @brief Shared bounded ASCII console; application behavior stays in ProbeApp.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "MotionIntent.h"
#include "GroupStop.h"
#include "ProbeApp.h"
#include "ProbeCommissioning.h"
#include "ProbeDevice.h"
#include "ProbeMotion.h"
#include "ProbeSettings.h"
#include "DriveIo.h"
#include "ProbeSync.h"
#include "RecordStore.h"
#include "AxisSettingsStore.h"
#include "ApplicationEventLog.h"
#include "StartupChecks.h"

namespace MotorControlCANExample {
/** Actual per-slot storage in bytes. Core fixed-capacity arrays are reported separately. */
struct NodeMemory {
    size_t session = 0; ///< Placed native session.
    size_t motion = 0; ///< Placed motion helper.
    size_t axis = 0; ///< Board-specific axis attachment.
    size_t records = 0; ///< Placed operator arming records.
    size_t evidence = 0; ///< Legacy summary of board-specific evidence, overlapping the detailed fields.
    bool composite = false; ///< Axis allocation includes session, motion, records, commissioning and DriveIo helper.
    size_t commissioning = 0; ///< Placed commissioning helper.
    size_t driveIo = 0; ///< Placed drive-terminal helper.
    size_t driveIoWork = 0; ///< Additional independently allocated drive-terminal workspace.
    size_t archive = 0; ///< Independently allocated compact bench result.
    size_t exportBytes = 0; ///< Additional frozen live export bytes when the shared route buffer was full.
    size_t archiveDescriptor = 0; ///< Fixed per-slot bench archive metadata, even before a result exists.
    size_t boardSlot = 0; ///< Fixed board dispatch slot or session pointer, outside helper allocations.
    /** @return Bytes of placed blocks plus fixed archive metadata, counting each byte once. */
    size_t total() const noexcept {
        return boardSlot + axis + driveIoWork + archive + exportBytes + archiveDescriptor +
               (composite ? 0 : session + motion + records + commissioning + driveIo);
    }
};
/** One requested task page and the coverage of the running image's known task handles. */
struct TaskMemory {
    unsigned total = 0; ///< SDK task count, including any transient or unrecognized task.
    unsigned pages = 0; ///< Number of live named tasks this board can measure.
    const char* name = nullptr; ///< Stable SDK task name for the requested page, null outside the range.
    size_t stack = 0; ///< Configured task stack in bytes.
    size_t minimumFree = 0; ///< Measured lifetime minimum free stack in bytes.
    /** Count a present stationary SDK handle. Read its name and scan its stack only on its requested page.
     * @param index Requested zero-based page, or UINT32_MAX to count only.
     * @param handle SDK handle or null when the optional task is absent.
     * @param bytes Configured stack bytes. @param nameOf SDK name reader. @param minimum SDK high-water reader. */
    template<class Handle, class Name, class Minimum>
    void visit(unsigned index, Handle handle, size_t bytes, Name nameOf, Minimum minimum) noexcept {
        if (handle && pages++ == index) {
            name = nameOf(handle);
            stack = bytes;
            minimumFree = minimum(handle);
        }
    }
};
/** ESP heap capability views overlap. Stack sizes and minimum free quantities are in bytes. */
struct MemorySample {
    /** ESP-IDF allocation capability measurements, in bytes. */
    struct Heap {
        size_t total = 0; ///< Total allocatable heap.
        size_t free = 0; ///< Current unallocated bytes.
        size_t low = 0; ///< Minimum free over the measurement lifetime.
        size_t largest = 0; ///< Largest contiguous allocatable block.
    };
    Heap internal; ///< Internal-memory capability.
    Heap byteAccessible; ///< Byte-accessible capability.
    size_t canTaskStack = 0; ///< Configured application task stack.
    size_t canTaskMinimumFree = 0; ///< Measured minimum free stack.

};
class RuntimeNodeTable;
class ApplicationIo;
class HardwareWatchdog;
/** Effect classification used by this inventory and later device routes. */
enum class ConsoleEffect : uint8_t {
    CACHE,              ///< Inspect existing evidence; no device or host mutation.
    PURE,               ///< Checked arithmetic, with no admission or device traffic.
    HOST_CONFIGURATION, ///< Explicit host facts or result/counter storage only.
    LOCAL_CANCEL,       ///< Withdraw local work, preserving possible remote effects.
    HOST_RECOVERY,      ///< Explicit controller retirement/recovery; no device reset.
    DEVICE_READ,        ///< Explicit reviewed upload; read effects remain separately qualified.
    DEVICE_SETTING,     ///< Reviewed settings workflow, including partial/unknown effects.
    DEVICE_ACTION       ///< Explicit reviewed device action with separate completion evidence.
};
/** Immediate inspection, host mutation, or admitted asynchronous work. */
enum class ConsoleCompletion : uint8_t {
    REPLY,       ///< Synchronous local reply; no retained operation created.
    ASYNCHRONOUS ///< Local admission plus an independently retained terminal operation.
};
/** One canonical route. Gated rows have a reason/owner and cannot dispatch. */
struct ConsoleCommand {
    const char* name;       ///< Exact first token; static lifetime.
    const char* grammar;    ///< Complete working grammar, or future route label when gated.
    const char* api;        ///< Actual public/application path, or the named future obligation.
    const char* capability; ///< Requirement independent of installed hardware qualification.
    ConsoleEffect effect;   ///< Side effects; never inferred from a command name.
    ConsoleCompletion completion; ///< Local reply versus retained asynchronous operation.
    const char* help;             ///< Static human help text.
    const char* gate;             ///< Null for implemented rows; exact reason otherwise.
    uint8_t owner;                ///< Owning prompt, including outstanding gated routes.
};
/** @param count Receives finite row count. @return Static immutable inventory. */
const ConsoleCommand* consoleCommands(size_t& count) noexcept;
/** Console input line bytes, the NUL included (prompt 58): room for `@ID record load ` and the longest
 * record line (LICHUAN_C::RECORD_TEXT_CAPACITY), so 831 text bytes. It was 256 before prompt 58. */
constexpr size_t CONSOLE_LINE_CAPACITY = MotorControlCAN::LICHUAN_C::RECORD_TEXT_CAPACITY + 64;
/** Whole-line pure parse result. Token pointers refer into owned text below. */
struct ConsoleLine {
    char text[CONSOLE_LINE_CAPACITY] = {}; ///< Owned ASCII text; at most CONSOLE_LINE_CAPACITY - 1 bytes.
    uint16_t offsets[32] = {}; ///< Up to 32 tokens, excluding the correlation prefix.
    uint8_t count = 0;         ///< Actual command token count.
    bool json = false;         ///< True only for strict nonzero correlation prefix.
    uint32_t id = 0;           ///< Request ID, distinct from asynchronous operation IDs.
    /** @param n Token index. @return Borrowed token, or empty text outside count. */
    const char* token(size_t n) const noexcept { return n < count ? text + offsets[n] : ""; }
};
/** Parse a complete borrowed span, without newline, I/O or application mutation.
 * Printable ASCII and TAB only; no quotes/escapes, NUL, trailing CR or truncation. After the tokens
 * `record load`, the rest of the line, from its first non-separator byte to the end, is one token kept
 * exactly as received, spaces included: the record line's CRC covers those bytes.
 * @param bytes Nonnull span of size bytes. @param size 1..CONSOLE_LINE_CAPACITY - 1 bytes.
 * @param output Owned candidate, unchanged on failure. @return Local parsing status.
 */
MotorControlCAN::Status parseConsoleLine(const char* bytes, size_t size,
                                         ConsoleLine& output) noexcept;
/** Bounded JSON string escaping, including surrounding quotes and NUL termination.
 * @param text Borrowed NUL-terminated ASCII text, at most 511 characters;
 * an unterminated input must provide 512 readable bytes.
 * @param output Destination, cannot overlap text.
 * @param capacity Available bytes. @return True complete; false leaves output unchanged.
 */
bool consoleJsonString(const char* text, char* output, size_t capacity) noexcept;
/** Controller fault-confinement state as `drv bus` names it (ISO 11898-1). The board's source maps
 * its controller's reading onto it; the console itself has no controller access. */
enum class ConsoleBusState : uint8_t {
    UNKNOWN, ///< Not read, or the controller did not answer.
    ACTIVE,  ///< TEC and REC below 96.
    WARNING, ///< TEC or REC at or above 96 and below 128.
    PASSIVE, ///< TEC or REC at or above 128 and below 256: no active error flags.
    BUS_OFF  ///< TEC at or above 256: the controller takes no part in bus traffic.
};
/** One controller error-counter reading for `drv bus`: bus evidence (guide rule C5). It names no
 * node and, unlike an EtherCAT port counter, locates no node or cable segment; it is never node
 * evidence. No threshold is applied. A board's source fills it (FirmwareProbe for TWAI). */
struct ConsoleBusEvidence {
    uint64_t readUs = 0;      ///< Supplied time of this reading.
    bool statusKnown = false; ///< The controller answered: state and both error counters are meaningful.
    ConsoleBusState state = ConsoleBusState::UNKNOWN; ///< Error state at the reading.
    uint16_t transmitErrors = 0;  ///< TEC at the reading.
    uint16_t receiveErrors = 0;   ///< REC at the reading.
    uint32_t busErrors = 0;       ///< Cumulative saturating error callbacks.
    uint32_t arbitrationLost = 0; ///< Cumulative saturating arbitration-lost callbacks, a subset of busErrors.
    bool previousKnown = false;   ///< An earlier reading exists: previousReadUs and both count deltas are meaningful.
    uint64_t previousReadUs = 0;  ///< Time of that earlier reading, by any reader of the same source.
    uint32_t busErrorsDelta = 0;       ///< Increase of busErrors since that reading.
    uint32_t arbitrationLostDelta = 0; ///< Increase of arbitrationLost since that reading.
    bool statusDeltaKnown = false; ///< Both readings had known status: the three fields below are meaningful.
    ConsoleBusState previousState = ConsoleBusState::UNKNOWN; ///< State at the earlier reading.
    int32_t transmitErrorsDelta = 0; ///< TEC change; TEC is a level, so it can fall.
    int32_t receiveErrorsDelta = 0;  ///< REC change.
};
/** Optional controller error-counter source of one board, borrowed by the console. */
struct ConsoleBusSource {
    void* context = nullptr; ///< Borrowed; outlives the console.
    /** Read once, on the owner's task, never from an ISR. Each successful reading becomes the
     * next one's delta base for every reader of the same source. False leaves output unchanged. */
    bool (*read)(void* context, uint64_t nowUs, ConsoleBusEvidence& output) = nullptr;
};
/** The host bitrates `bitrate reopen` admits (prompt 61, decision 5): the CL86-C DIP SW6/SW7 settings,
 * EN86/ZH86 p9. 50 kbit/s is refused although the EDS sets BaudRate_50: no DIP setting selects it. */
enum class HostBitrateCheck : uint8_t {
    SUPPORTED,  ///< 125000, 250000, 500000 or 1000000 bits/second.
    FIFTY_KBIT, ///< 50000: the EDS flag has no DIP setting.
    UNSUPPORTED ///< Any other value.
};
/** @param bitsPerSecond Requested host bitrate. @return Its HostBitrateCheck. */
inline HostBitrateCheck checkHostBitrate(uint32_t bitsPerSecond) noexcept {
    return bitsPerSecond == 125000 || bitsPerSecond == 250000 || bitsPerSecond == 500000 || bitsPerSecond == 1000000
               ? HostBitrateCheck::SUPPORTED
           : bitsPerSecond == 50000 ? HostBitrateCheck::FIFTY_KBIT
                                    : HostBitrateCheck::UNSUPPORTED;
}
/** The application's controller bitrate selection for `bitrate reopen` (prompt 61), for example
 * selectConsoleBitrate. */
struct ConsoleBitrateSource {
    void* context = nullptr; ///< Borrowed; outlives the console.
    /** Select the bitrate the next owner recovery reopens the controller at; previous receives the one
     * it replaced. False changes nothing. */
    bool (*select)(void* context, uint32_t bitrate, uint32_t& previous) = nullptr;
};
/** Cached pressure counters; saturating except the current storage sizes. */
struct ConsoleStats {
    uint32_t lines = 0;         ///< Complete nonempty input lines, including rejected lines.
    uint32_t invalid = 0;       ///< Invalid characters, lengths, grammar or exact values.
    uint32_t outputDropped = 0; ///< Whole ordinary replies refused before any local mutation.
    uint32_t inputLost = 0;     ///< Platform overflow incidents; discard through next terminator.
    uint16_t queued = 0;        ///< Complete records retained locally, including per-axis stop reserves.
};
/** One cooperative application console. No CAN receiver, clock, allocation, retry
 * or independent operation executor. Call app.service(now) first, then console.service(now).
 * Records include their newline and are copied atomically into ProbePlatform.
 * Physical byte writes can be partial; the suffix is retained without interleaving.
 * Ordinary pressure never consumes local-control, per-axis stop or group stop reply storage.
 * All borrowed resources outlive this stationary object; callbacks cannot reenter.
 */
class ProbeConsole {
    friend class CanRuntimeMotion;
    friend class BenchConsole;
  public:
    enum {
        LINE_CAPACITY = int(CONSOLE_LINE_CAPACITY), ///< Includes NUL; at most 831 input text bytes.
        TOKEN_CAPACITY = 32,    ///< Command tokens excluding optional correlation prefix.
        RECORD_CAPACITY = 512,  ///< Includes NUL; at most 511 record bytes including newline.
        ORDINARY_REPLIES = 2,   ///< Complete ordinary records; no partial overwrite.
        CONTROL_REPLIES = 2,    ///< Additional records reserved for local cancel/recover replies.
        INPUT_BUDGET = 32,      ///< Maximum buffered input bytes consumed per service turn.
        TRACE_CAPACITY = 80,    ///< Application diagnostic copies; independent of UART pressure.
        MOTION_CAPACITY = MotorControlCAN::CANOPEN::SdoClient::CHANNELS, ///< Registered actual axes.
        OPERATION_CAPACITY = 2 * MOTION_CAPACITY, ///< Two ordinary correlations per configured axis.
        STOP_REPLY_CAPACITY = 2 * MOTION_CAPACITY, ///< Normal and fast output reserves per axis.
        GROUP_OPERATION_SLOT = OPERATION_CAPACITY + STOP_REPLY_CAPACITY, ///< Independently reserved group stop.
        TOTAL_OPERATION_CAPACITY = GROUP_OPERATION_SLOT + 2 ///< Group stop plus host recovery.
    };
    /** Largest `txlifetime` the console accepts, 60 s: console policy, not an owner bound. */
    static constexpr uint32_t TX_LIFETIME_MAXIMUM_US = 60000000;
    /** Borrow existing application/owner/platform; construction performs no I/O.
     * @param app Existing stationary shared application, outlives the console.
     * @param owner Its sole receive owner, outlives the console.
     * @param platform Its stationary byte buffers, outlives the console.
     */
    ProbeConsole(ProbeApp& app, CanBusOwner& owner, ProbePlatform& platform) noexcept;
    /** Attach existing optional device facilities; no selection, I/O or permission is created.
     * @param device Stationary helper sharing this application/owner, outlives the console.
     * @return False unchanged for a different graph or an already attached helper. */
    bool attachDevice(ProbeDevice& device) noexcept {
        if ((device_ && device_ != &device) || !device.matches(app_, owner_))
            return false;
        device_ = &device;
        return true;
    }
    /** Borrow an explicitly configured settings bridge; no prerequisite/read grant is created.
     * @param settings Stationary actual axis/session bridge, outlives this console.
     * @return False unchanged for a different owner graph or replacement attachment. */
    bool attachSettings(ProbeSettings& settings) noexcept {
        if ((settings_ && settings_ != &settings) || !settings.usesOwner(owner_))
            return false;
        settings_ = &settings;
        return true;
    }
    /** Set the optional per-node cap on the `persistence` route's save and restore commands (prompt 61,
     * decision 2): project policy against unknown flash endurance, never a manufacturer limit. Counts made so
     * far stay and are judged against the new cap from the next command on. @param perNode 0 turns it off. */
    void setPersistenceCap(uint8_t perNode) noexcept { persistenceCap_ = perNode; }
    /** @param node Server node 1..127. @return Save and restore commands admitted on it; 0 for another. */
    uint32_t persistenceAttempts(unsigned node) const noexcept {
        return node >= 1 && node <= 127 ? persistenceAttempts_[node] : 0;
    }
    /** Borrow an externally armed typed commissioning bridge; no review/grant is invented.
     * @param commissioning Stationary same-selected-axis bridge, outlives the console.
     * @return False unchanged for a different owner graph or replacement attachment. */
    bool attachCommissioning(ProbeCommissioning& commissioning) noexcept {
        if ((commissioning_ && commissioning_ != &commissioning) ||
            !commissioning.usesOwner(owner_) ||
            (pdoIdentifiers_ && !commissioning.attachPdoIdentifiers(*pdoIdentifiers_)))
            return false;
        commissioning_ = &commissioning;
        attachRepairCommissioning();
        return true;
    }
    /** Borrow the application's PDO identifier list for this console's CAN interface (S25) and attach it to the
     * current commissioning helper and to every helper attached or selected later (attachCommissioning,
     * selectAxisServices), so that a replaced or re-placed helper keeps what earlier ones set. Without it
     * `rpdo configure` is refused before any read. Sends nothing.
     * @param identifiers Stationary application storage that outlives this console and its helpers.
     * @return False, unchanged, when the current helper holds a workflow under another list. */
    bool attachPdoIdentifiers(KeptPdoIdentifiers& identifiers) noexcept {
        if (commissioning_ && !commissioning_->attachPdoIdentifiers(identifiers))
            return false;
        pdoIdentifiers_ = &identifiers;
        return true;
    }
    /** Register one actual axis attachment without selecting it or creating qualification.
     * @param motion Stationary same application/owner attachment; outlives this console.
     * @return False unchanged for duplicate logical axis ID, another graph or full storage. */
    bool attachMotion(ProbeMotion& motion) noexcept;
    /** Select one stationary axis's commissioning and input-assignment helpers. Their shared
     * retained console work pins the previous pair until explicit release. Motion remains per axis.
     * @param commissioning Selected commissioning helper, null to detach. @param io Its same-owner
     * input helper, null to detach. @return True only if both are selected together. */
    bool selectAxisServices(ProbeCommissioning* commissioning, DriveIo* io) noexcept;
    /** @param io Previously registered helper. @return True if the pair can be retired or another
     * axis currently provides these services. Refuses an occupied pair without losing ownership. */
    bool forgetAxisServices(DriveIo& io) noexcept;
    /** Application lookup for drives available before the console's motion attachment is armed. */
    using FaultHoldLookup = EnableFaultHold* (*)(void*, uint32_t);
    /** @param context Stationary application owning the axis holds.
     * @param lookup Return the requested logical axis's hold, or null for an unknown axis. */
    void setFaultHoldLookup(void* context, FaultHoldLookup lookup) noexcept {
        faultContext_ = context;
        faultLookup_ = lookup;
    }
    /** Inspect a registered logical axis, independently of node IDs or the current selection.
     * @param axisId Nonzero logical identity. @return Borrowed registered helper or null. */
    ProbeMotion* motionForAxis(uint32_t axisId) const noexcept;
    /** Resolve a change route's retained operation ID, independently of selection.
     * @param line Parsed velocity-change or move speed/ramps/retarget request.
     * @return Borrowed attachment or null for another route or unknown/non-motion ID.
     * Performs no admission, mutation or I/O; the operation still validates its state. */
    ProbeMotion* motionForChange(const ConsoleLine& line) const noexcept;
    /** @return Registered helper matching the exact current application selection, or null.
     * With no application selection, a sole attachment preserves the legacy one-axis route. */
    ProbeMotion* selectedMotion() const noexcept;
    /** Borrow caller-owned group storage and graph; no stop or result is created.
     * @param group Stationary same-graph helper. @return False for another graph or helper. */
    bool attachGroupStop(GroupStop& group) noexcept {
        if ((groupStop_ && groupStop_ != &group) || !group.matches(app_, owner_))
            return false;
        groupStop_ = &group;
        return true;
    }
    /** Borrow the board's optional I/O on the sole worker before attaching axes.
     * @param io Input and output policy, or null on boards without it.
     * @param watchdog External WDI supervisor or null. @param ageUs Board feedback validity in microseconds. */
    void attachApplicationIo(ApplicationIo* io, HardwareWatchdog* watchdog, uint64_t ageUs) noexcept {
        boardIo_ = io;
        watchdog_ = watchdog;
        feedbackAgeUs_ = ageUs;
    }
    /** Borrow the application's wired stop line for `stopline` and line-trip group stops (prompt 62).
     * The application services the line; the console only reads its status, stops or releases it on
     * command, and starts a fast group stop (GroupStopCause::LINE_TRIP) over every attached axis when
     * the line's trip count grows. While the group slot holds an earlier group (until its `release`)
     * the trip stays pending, reported once by a `stop_line_trip` record, and starts when the slot
     * frees; a refusal by GroupStop itself is reported and not retried. No I/O here. @param line Stationary; outlives this console.
     * @return False unchanged for a replacement attachment. */
    bool attachStopLine(StopLine& line) noexcept {
        if (stopLine_ && stopLine_ != &line)
            return false;
        if (!stopLine_)
            stopLineTrips_ = line.status().trips;
        stopLine_ = &line;
        return true;
    }
    /** Borrow a finite SYNC helper; no arm, producer grant or traffic is created.
     * @param sync Stationary same-owner helper, outlives this console.
     * @return False unchanged for replacement attachment or a different owner graph. */
    bool attachSync(ProbeSync& sync) noexcept {
        if ((sync_ && sync_ != &sync) || !sync.usesOwner(owner_))
            return false;
        sync_ = &sync;
        return true;
    }
    /** Progress the attached finite SYNC helper once, exactly as service() does, without the
     * rest of a console turn. An application calls it right after its owner turn and again
     * after its last admission of the pass, each followed by its owner handoff
     * (FirmwareProbe::dispatchAdmitted), so a finished slot report is consumed, and a due slot
     * admitted and handed off, in the pass where that becomes possible rather than at the
     * console's later point in that pass or the next one. Slot windows, the processing-time
     * cutoff and MISSED_DEADLINE evidence are unchanged. While the node table or supervisor
     * withholds node work, an active schedule is cancelled locally (not a motor stop).
     * No input, output, allocation or retry.
     * @param now Supplied monotonic microseconds, at least the owner's latest time;
     * backwards time changes neither the schedule nor its owner request.
     * @return True while the attached schedule still needs progression (ProbeSync::active()),
     * so the caller can skip its handoff check otherwise. */
    bool serviceSync(uint64_t now) noexcept;
    /** Borrow the application's controller bitrate selection for `bitrate reopen` (prompt 61). Without one
     * the command answers that no reopen is available.
     * @param source Select function and its context, both outliving this console.
     * @return False unchanged for a missing function or a replacement attachment. */
    bool attachBitrate(ConsoleBitrateSource source) noexcept {
        if (!source.select ||
            (bitrate_.select && (bitrate_.select != source.select || bitrate_.context != source.context)))
            return false;
        bitrate_ = source;
        return true;
    }
    /** Borrow the board's controller error-counter source for `drv bus`; nothing is read here.
     * Without one, `drv bus` answers that no controller counters are available.
     * @param source Read function and its context, both outliving this console.
     * @return False unchanged for a missing function or a replacement attachment. */
    bool attachBus(ConsoleBusSource source) noexcept {
        if (!source.read || (bus_.read && (bus_.read != source.read || bus_.context != source.context)))
            return false;
        bus_ = source;
        return true;
    }
    /** Borrow the application's record line storage for `record save` and `record restore` (prompt 58);
     * nothing is read or written here, and nothing is ever restored without that explicit command.
     * Without one both commands answer `no_record_storage`.
     * @param store Hook functions and their context, all outliving this console.
     * @return False unchanged for a missing function or a replacement attachment. */
    bool attachRecordStore(const RecordStore& store) noexcept {
        if (!store.save || !store.restore ||
            (recordStore_.save && (recordStore_.save != store.save || recordStore_.context != store.context)))
            return false;
        recordStore_ = store;
        return true;
    }
    /** Attach application-owned startup settings, checks and event history. Reads storage only.
     * @param checks Stationary startup checker. @param table Pending RAM table, replaced by load.
     * @param store Stationary A/B store. @param events Stationary history.
     * @param eventStore Borrowed optional snapshot callback.
     * @return True if attached to the worker runtime; false unchanged for duplicate or absent runtime. */
    bool attachStartup(StartupChecks& checks, AxisSettingsTable& table, AxisSettingsStore& store,
                       ApplicationEventLog& events, const ApplicationEventStore& eventStore) noexcept;
    /** Start an explicit checked startup after the application has opened the controller.
     * Appends an ApplicationEventKind::STARTUP event on the bus channel, detail 1 when started and 0 when refused.
     * @param nowUs Supplied monotonic microseconds. @param passiveUs Passive observation interval.
     * @param axisBudgetUs Finite per-axis read budget in microseconds.
     * @param stopOthers Request one stop on other axes after reboot or loss when true.
     * @param quietAgeUs Host evidence-age cap for a lane with no known nonzero producer heartbeat
     * (StartupChecks::begin), microseconds.
     * @return True when a finite verification was started; no drive command is sent here. */
    bool beginStartup(uint64_t nowUs, uint64_t passiveUs = 500000, uint64_t axisBudgetUs = 10000000, bool stopOthers = true,
                      uint64_t quietAgeUs = 500000) noexcept;
    /** Leave checked startup explicitly (`startup end`, backlog S70), returning the console to the policy
     * it has without a startup. Sends nothing to any drive. Clears no fault, execution uncertainty,
     * stop-line state, acknowledgement or report, so `startup show` stays readable, and enables nothing.
     * Each controlled lane gets back the host evidence-age cap it had before the startup
     * (StartupChecks::end). The startup gate, the reboot recheck and its stop-other-axes request end with
     * it. Appends an ApplicationEventKind::STARTUP event on the bus channel with detail 2. A later
     * beginStartup runs every check again. Allowed after a configuration mismatch outcome.
     * @param nowUs Supplied time, at least the owner's.
     * @return Null when ended. Otherwise nothing changed, and the reason: "startup_not_engaged",
     * "startup_busy" (the recipe runs), "owner_busy" (owner work active or queued, or NMT pending),
     * "sync_active" (SYNC armed, pending or producing), "runtime_busy" (a runtime job runs or a typed
     * command is pending), "operation_retained" (a console operation or its result is retained:
     * release it), "controller_inhibited", the StartupChecks::releaseCheck reason when allReleased fails
     * (startupReleaseName: "startup_not_started", "controller_not_ready", "release_unchecked",
     * "release_unresolved", "release_route_changed", "release_unproven" for a lane without positive
     * released evidence, or "release_stale" for evidence older than the per-axis budget; backlog S31) or
     * "startup_refused" (StartupChecks::end refused: a reboot's stop-others request or event not yet
     * taken, or a time the service store refused). The flash writes name the same reasons, without the
     * runtime and retained-operation ones. */
    const char* endStartup(uint64_t nowUs) noexcept;
    /** Attach the boot log even when the larger startup recipe is placed on demand. `log show` reads the RAM
     * history only; `log save` writes the snapshot through the hook, and nothing reads it back (backlog S30).
     * @param events Stationary history. @param store Optional write-only snapshot hook. */
    void attachApplicationLog(ApplicationEventLog& events, const ApplicationEventStore& store) noexcept {
        eventLog_ = &events; eventStore_ = store;
    }
    /** Install a worker-local lazy placement callback for a constrained example.
     * @param context Stationary application context. @param place Callback to construct and attach once.
     * @param release Optional callback that ends what place() constructed, called only by releaseStartup() after
     * the console has dropped every pointer into it; null keeps a placed recipe for the console's life. */
    void setStartupPlacement(void* context, bool (*place)(void*), void (*release)(void*) = nullptr) noexcept {
        startupPlacement_ = context; placeStartup_ = place; startupRelease_ = release;
    }
    /** Why a placed startup recipe must stay with this console (backlog S71, 2026-12-14). Pure.
     * @return Null when no recipe is attached or releaseStartup() would give it back; "startup" while checked
     * startup is engaged, its recipe runs, or no release callback was installed (an attachStartup recipe);
     * "config" while the startup table holds a `config set` or `config defaults` edit that neither `config save`
     * nor `config load` has settled since. */
    const char* startupKeeps() const noexcept;
    /** Give a placed, idle recipe back to the application (backlog S71): drop the console's pointers to the
     * checks, table and store, then call the release callback. Sends nothing and changes nothing in the owner,
     * the service store or the event log. The reports, the `startup age` settings and the load report go with
     * the recipe; the next `startup` or `config` line places a new one, which reads the store again.
     * @return True when nothing is attached or it was given back; false, with nothing changed, when
     * startupKeeps() names a reason. */
    bool releaseStartup() noexcept;
    /** Install an explicit local-controller opening hook for the checked recipe.
     * @param context Stationary board assembly. @param open Open or confirm the configured local controller. */
    void setStartupOpen(void* context, bool (*open)(void*)) noexcept { startupOpenContext_ = context; startupOpen_ = open; }
    /** Attach an explicitly authorized MCU reset test hook; no reset at attachment.
     * @param test Function returning true when the test was armed; true argument requests TWDT expiry. */
    void setResetTest(bool (*test)(bool)) noexcept { resetTest_ = test; }
    /** Enforce the checked startup gate even before local controller installation succeeds. */
    void requireStartup() noexcept { if (startup_) startupEngaged_ = true; }
    /** @return True after the application has selected the checked-startup policy. */
    bool startupEngaged() const noexcept { return startupEngaged_; }
    /** @param binding Current selected binding. @return True outside checked startup or after this axis passes and is acknowledged. */
    bool startupMotionAllowed(const MotorControlCAN::Binding& binding) const noexcept;
    /** @param binding Current exact application lane. @return Frozen selected table entry, or null. */
    const AxisSettings* startupAxisSettings(const MotorControlCAN::Binding& binding) const noexcept;
    /** Bind the stationary runtime inventory. @param table Owner-serialized table, borrowed for this console's lifetime. */
    void attachNodeTable(RuntimeNodeTable& table) noexcept;
    /** @param read Optional nonblocking heap/task measurement source. */
    void setMemorySource(bool (*read)(MemorySample&)) noexcept { readMemory_ = read; }
    /** @param read Optional board task inventory. UINT32_MAX counts handles without scanning any stack. */
    void setTaskMemorySource(void (*read)(unsigned, TaskMemory&)) noexcept { readTaskMemory_ = read; }
    /** @param context Borrowed board placement state. @param read Nonblocking per-slot measurement callback. */
    void setNodeMemorySource(void* context, bool (*read)(void*, unsigned, NodeMemory&)) noexcept {
        memoryContext_ = context; readNodeMemory_ = read;
    }
    /** @return True while the startup application owns the shared read workspace. */
    bool startupBusy() const noexcept { return startupEngaged_ && startup_->busy(); }
    /** Withdraw the selected attachment, or the sole attachment when none is selected.
     * No traffic; the attachment's own results and native contexts stay as they are.
     * @return False unchanged while its console correlation is retained or selection is ambiguous. */
    bool detachMotion() noexcept;
    /** Withdraw one logical axis without affecting others. Retained correlations prevent removal.
     * @param axisId Actual logical identity. @return False unchanged when absent or retained. */
    bool detachMotion(uint32_t axisId) noexcept;
    ProbeConsole(const ProbeConsole&) = delete; ///< Stationary retained identities and buffers.
    ProbeConsole& operator=(const ProbeConsole&) = delete; ///< No mutable copies.
    /** Consume one byte. Invalid/overlong lines discard through CR/LF before dispatch.
     * @param byte Borrowed ASCII ingress value. @param nowUs Supplied monotonic us.
     * No owner progression; caller services owner independently of output pressure.
     */
    void feed(uint8_t byte, uint64_t nowUs) noexcept;
    /** Poll retained operations, drain at most one complete record and consume at
     * most INPUT_BUDGET buffered bytes. No clock, CAN receive or owner service.
     * @param nowUs Supplied nondecreasing us; zero valid. Backward time does nothing.
     */
    void service(uint64_t nowUs) noexcept;
    /** Associate an externally admitted typed read with its console correlation.
     * The app continues owning its context and advancement; no synthetic success.
     * @param requestId Original nonzero correlation ID, or zero for human mode.
     * @param json Frozen output mode. @param operationId Nonzero console operation ID.
     * @return False unchanged if no active read, duplicate identity or capacity exhausted.
     */
    bool trackRead(uint32_t requestId, bool json, uint32_t operationId) noexcept;
    /** @return Cached pressure copy; performs no I/O or progress. */
    ConsoleStats stats() const noexcept;
    /** @return True after complete input/output progression; delivered retained results
     * do not block it. No clock, I/O, release or mutation. Platform output is separate. */
    bool drained() const noexcept;
    /** @return True from an operation's admission until its explicit release, whether it is
     * active or terminal, delivered or not. An application that shares the owner with other
     * request producers keeps them off meanwhile. No clock, I/O or mutation. */
    bool retainsOperation() const noexcept;
    /** @return True while capturing or retaining copied diagnostics for output.
     * Other diagnostic consumers must wait; no I/O or mutation. */
    bool tracing() const noexcept { return debug_ != 0 || traceCount_ != 0; }
    /** Copy one owner diagnostic from an application collector. Disabled tracing ignores it.
     * A full diagnostic queue counts the discarded record. @param copy Diagnostic observed by the owner. */
    void observeDiagnostic(const MotorControlCANOwner::Diagnostic& copy) noexcept;
    /** @param ready Downstream transport can accept a diagnostic before this service turn. Capture continues while output waits. */
    void setDiagnosticOutputReady(bool ready) noexcept { diagnosticOutputReady_ = ready; }

  private:
    struct Record {
        char text[RECORD_CAPACITY] = {};
        uint16_t length = 0;
        uint32_t request = 0, terminal = 0;
    };
    struct Operation {
        bool used = false, json = false, terminal = false, delivered = false, recovery = false,
             queuedTerminal = false, deliveryPending = false;
        uint32_t request = 0, id = 0, readOperation = 0, nativeOperation = 0;
        bool succeeded = false, uncertain = false;
        uint32_t originalMotion = 0, replacementMotion = 0; ///< Retained console relation, not wire tags.
        uint32_t deliveryEnd =
            0; ///< Modulo outputWritten position after the complete terminal line.
        MotorControlCANOwner::RecoveryId recoveryId;
        bool rpdo = false;                       ///< An `rpdo send` frame (prompt 61).
        MotorControlCANOwner::RpdoRequestId rpdoId; ///< Its owner admission.
        MotorControlCAN::CANOPEN::NmtRequestId nmtId;
        bool groupStop = false, automatic = false, discovery = false, capture = false, monitor = false,
             settings = false, commissioning = false, motion = false, sync = false;
        bool ioSample = false, ioAssignment = false;
        uint32_t axisId = 0; ///< Captured logical identity, independent of address and selection.
        ProbeMotion* attachment = nullptr; ///< Frozen actual helper; selection changes cannot redirect results.
        uint8_t stop = 0; ///< Zero ordinary, one HALT, two QUICK_STOP; per-axis retained slots.
        const char* deadlineSource = nullptr; ///< Static policy name captured at admission.
        uint8_t valueCursor = 0;
        bool guardReported = false;
        char command[24] = "read";
        char terminalRecord[RECORD_CAPACITY] = {};
    } operations_[TOTAL_OPERATION_CAPACITY];
    class CanRuntimeMotion* runtime_ = nullptr;
    bool (*readMemory_)(MemorySample&) = nullptr;
    void (*readTaskMemory_)(unsigned, TaskMemory&) = nullptr;
    void* memoryContext_ = nullptr;
    bool (*readNodeMemory_)(void*, unsigned, NodeMemory&) = nullptr;
    void dispatchMemory(const ConsoleLine&) noexcept;
    RuntimeNodeTable* nodes_ = nullptr;
    CanIdentity executingLine_;
    void dispatchNodes(const ConsoleLine&, uint64_t) noexcept;
    void dispatchRepair(const ConsoleLine&, uint64_t) noexcept;
    void attachRepairCommissioning() noexcept;
    bool beginNodeEdit(unsigned slot, bool policyOnly = false) noexcept;
    void finishNodeEdit(unsigned slot) noexcept;
    bool dispatchError_ = false;
    uint64_t queuedUs_ = 0; // Time already spent waiting by the current runtime command.
    uint64_t queuedDeadlineUs_ = 0; // Original cutoff of the command being dispatched.
    ProbeDevice* device_ = nullptr;
    ProbeSettings* settings_ = nullptr;
    DriveIo* driveIo_ = nullptr;
    ProbeCommissioning* commissioning_ = nullptr;
    // One released terminal survives destruction of the axis helper during a table rebind.
    MotorControlCAN::LICHUAN_C::NodeSettingContext releasedNode_;
    MotorControlCAN::LICHUAN_C::IdentityValues releasedProduct_;
    bool nodeConfirmationAvailable_ = false;
    bool releaseCommissioning() noexcept;
    MotorControlCAN::Status confirmNode(MotorControlCAN::LICHUAN_C::NodeSettingCandidate which,
                                        uint64_t now, uint64_t cutoff) noexcept;
    KeptPdoIdentifiers* pdoIdentifiers_ = nullptr; // attachPdoIdentifiers: lent to every commissioning helper.
    /** Save and restore commands this object admitted, per server node 1..127 (prompt 61): the cumulative
     * attempt number of a self-prepared command. A command refused before its first read or request is not
     * counted; one admitted and later refused or failed is. The library keeps no count. */
    uint32_t persistenceAttempts_[128] = {};
    uint8_t persistenceCap_ = 0; ///< Optional per-node cap on those commands; 0 is off (setPersistenceCap).
    ConsoleBusSource bus_;
    ConsoleBitrateSource bitrate_; // `bitrate reopen`'s controller selection (prompt 61).
    RecordStore recordStore_;
    StartupChecks* startup_ = nullptr;
    AxisSettingsTable* axisSettings_ = nullptr;
    AxisSettingsStore* axisSettingsStore_ = nullptr;
    ApplicationEventLog* eventLog_ = nullptr;
    ApplicationEventStore eventStore_;
    AxisSettingsLoadReport startupLoad_;
    bool startupEngaged_ = false;
    bool resetTestPending_ = false;
    bool (*resetTest_)(bool) = nullptr;
    void* startupPlacement_ = nullptr;
    bool (*placeStartup_)(void*) = nullptr;
    void (*startupRelease_)(void*) = nullptr;
    bool startupTableEdited_ = false; ///< A `config set`/`config defaults` edit not yet saved or reloaded.
    void* startupOpenContext_ = nullptr;
    bool (*startupOpen_)(void*) = nullptr;
    uint32_t eventEmcy_[CAN_RUNTIME_AXES] = {}, eventRepair_[CAN_RUNTIME_AXES] = {};
    CanAxisStatus eventAxes_[CAN_RUNTIME_AXES];
    bool eventLost_[CAN_RUNTIME_AXES] = {};
    void dispatchStartup(const ConsoleLine&, uint64_t) noexcept;
    void startupActivity(struct ConsoleText&, bool json, unsigned lane, uint64_t now) const noexcept;
    // The one gate of `startup end`, the flash writes and the reset test (backlog S31): null when every
    // condition holds, else the reason; release fills the lane fields for a releaseCheck reason.
    const char* releaseRefusal(bool ending, StartupReleaseCheck& release) const noexcept;
    const char* leaveStartup(uint64_t nowUs, StartupReleaseCheck& release) noexcept; // endStartup's body.
    void refuseRelease(uint32_t id, bool json, const char* command, const char* reason,
                       const StartupReleaseCheck& release, MotorControlCAN::Err code) noexcept;
    bool startupAllowsDispatch(const CanCommand&, const ConsoleLine*) noexcept;
    void observeApplication(const CanRuntimeStatus&, const CanTerminal*, unsigned, uint64_t) noexcept;

    /** `record show`'s canonical line, emitted after its reply as record_line parts of at most
     * RECORD_LINE_PART bytes, each a complete record; save and restore use the same buffer. */
    struct RecordLine {
        bool active = false, json = false;
        uint32_t id = 0;
        uint8_t slot = 0, part = 0, parts = 0;
        uint16_t length = 0;
        char text[MotorControlCAN::LICHUAN_C::RECORD_TEXT_CAPACITY + 1] = {};
    } recordLine_;
    struct MotionAttachment {
        ProbeMotion* motion = nullptr;
        SimpleMoveIntent intent;
    } motions_[MOTION_CAPACITY];
    FaultHoldLookup faultLookup_ = nullptr;
    void* faultContext_ = nullptr;
    ProbeSync* sync_ = nullptr;
    // One retained operation owns the finite primer, Shutdown and status upload in succession.
    struct ClockedShutdown {
        uint64_t deadline = 0;
        uint32_t operation = 0, trial = 0, released = 0;
    } clocked_;
    bool submitClockedShutdown(Operation& op, uint64_t now) noexcept;
    bool readClockedStatus(Operation& op, uint64_t now) noexcept;
    GroupStop* groupStop_ = nullptr;
    ApplicationIo* boardIo_ = nullptr;
    HardwareWatchdog* watchdog_ = nullptr;
    uint64_t feedbackAgeUs_ = 0;
    void dispatchBoardIo(const ConsoleLine&, uint64_t) noexcept;
    StopLine* stopLine_ = nullptr;
    uint32_t stopLineTrips_ = 0;  // Trip count already answered with a group stop.
    bool stopLineJson_ = true;    // Output form of line-trip records: the last `stopline` command's.
    bool stopLinePending_ = false;  // A trip waits for the group slot.
    bool stopLineReported_ = false; // Its waiting record was emitted.
    ProbeMotion* groupMembers_[MOTION_CAPACITY] = {};
    bool groupMemberPrinted_[MOTION_CAPACITY] = {};
    Record groupReply_;
    bool groupReplyUsed_ = false;
    SimpleMoveIntent intent_;
    /** The last acceleration-form conversion (prepareAccelerationRamp), printed as one ramp_value record
     * after the accepted reply of the operation that used it. rampField_: 0 none, 1 6083 of a move, 2 both
     * ramps of a velocity run. Its source goes into the profile with the time. */
    MotorControlCAN::LICHUAN_C::PreparedAccelerationRamp ramp_;
    uint8_t rampField_ = 0;
    uint8_t debug_ = 0;
    // Only the fields the console publishes. Keeping Completion out saves scarce S2 RAM.
    struct TraceRecord {
        uint64_t processedUs = 0;
        uint32_t id = 0;
        uint8_t data[8] = {};
        uint8_t kind = 0, dlc = 0, payloadLength = 0, flags = 0;
    } trace_[TRACE_CAPACITY];
    uint8_t traceHead_ = 0;
    uint16_t traceCount_ = 0;
    uint32_t traceDropped_ = 0;
    bool diagnosticOutputReady_ = true;
    ProbeApp& app_;
    CanBusOwner& owner_;
    ProbePlatform& platform_;
    char line_[LINE_CAPACITY] = {};
    ConsoleLine parsed_; // Worker-only scratch shared by the console and its deferred dispatcher.
    uint16_t used_ = 0;
    bool discard_ = false, previousCr_ = false;
    uint64_t lastUs_ = 0;
    uint32_t nextOperation_ = 0;
    ConsoleStats stats_;
    Record ordinary_[ORDINARY_REPLIES], control_[CONTROL_REPLIES];
    Record stopReplies_[STOP_REPLY_CAPACITY];
    bool stopReplyUsed_[STOP_REPLY_CAPACITY] = {};
    unsigned nextStopReply_ = 0;
    uint8_t ordinaryCount_ = 0, controlCount_ = 0;
    struct Listing {
        bool active = false, caps = false, json = false, axis = false;
        bool configured = false, referenceKnown = false;
        uint32_t id = 0;
        size_t next = 0;
        MotorControlCAN::AxisConfig configuration;
    } listing_;
    bool enqueue(const char* text, bool control = false, uint32_t request = 0,
                 uint32_t terminal = 0) noexcept;
    void dispatch(ConsoleLine& line, uint64_t now) noexcept;
    static uint64_t lineDeadline(const ConsoleLine& line, uint64_t receivedUs) noexcept;
    void dispatchLocal(const ConsoleLine& line, uint64_t now, size_t index) noexcept;
    void dispatchTiming(const ConsoleLine& line, uint64_t now) noexcept;
    void dispatchLink(const ConsoleLine& line, uint64_t now) noexcept;
    // A RAM discard can outlive a node restart. All other routes require the current generation.
    ProbeMotion* motionForRecordDrop() const noexcept;
    void dispatchRecord(const ConsoleLine& line, uint64_t now) noexcept;
    void recordLineNext() noexcept;
    void error(uint32_t id, bool json, const char* command, const char* reason,
               bool control = false,
               MotorControlCAN::Err code = MotorControlCAN::Err::ILLEGAL_VALUE,
               int32_t detail = 0, const char* guard = nullptr, uint64_t guardUs = 0) noexcept;
    void poll(uint64_t now) noexcept;
    void dispatchDevice(const ConsoleLine& line, uint64_t now) noexcept;
    void reportEnableFaults() noexcept;
    void dispatchEnableFault(const ConsoleLine& line) noexcept;
    void dispatchMotion(ConsoleLine& line, uint64_t now) noexcept;
    MotorControlCAN::Status prepareMoveLine(const ConsoleLine& line, const SimpleMoveIntent& intent,
        const MotorControlCAN::AxisConfig& axis, MotorControlCAN::MoveRequest& request,
        MotorControlCAN::LICHUAN_C::MoveProfile& profile, MotorControlCAN::LICHUAN_C::PreparedAccelerationRamp& convertedRamp,
        uint8_t& rampField) noexcept;
    MotorControlCAN::Status estimateLineDeadline(const ConsoleLine& line, ProbeMotion& motion,
                                                 uint64_t now, uint64_t& cutoff) noexcept;
    void dispatchLimits(const ConsoleLine& line, uint64_t now) noexcept;
    void velocityChangeAccepted(const ConsoleLine& line, uint32_t operation) noexcept;
    void motionIntentReply(const ConsoleLine& line, bool inspect) noexcept;
    void motionAccepted(Operation& operation) noexcept;
    void rampAccepted(const Operation& operation) noexcept;
    MotorControlCAN::Status moveRamp(uint8_t kind, const MotorControlCAN::AccelerationRequest& acceleration,
                                     const MotorControlCAN::VelocityRequest& speed,
                                     const MotorControlCAN::AxisConfig& axis,
                                     MotorControlCAN::LICHUAN_C::MoveProfile& profile,
                                     MotorControlCAN::LICHUAN_C::PreparedAccelerationRamp& convertedRamp,
                                     uint8_t& rampField) noexcept;
    MotorControlCAN::Status requestAction(ProbeMotion& motion, MotionKind kind, uint8_t mode,
                                         uint64_t nowUs, uint64_t deadlineUs) noexcept;
    bool motionValues(Operation& operation) noexcept;
    bool motionTerminal(Operation& operation) noexcept;
    void dispatchGroupStop(const ConsoleLine& line, uint64_t now) noexcept;
    void dropRefusedStop(const ConsoleLine& line, uint64_t now) noexcept;
    MotorControlCAN::Status startGroupStop(bool json, uint32_t request,
                                           MotorControlCAN::LICHUAN_C::StopKind kind,
                                           GroupStopCause cause, uint64_t now) noexcept;
    void dispatchStopLine(const ConsoleLine& line, uint64_t now) noexcept;
    bool stopLineReply(bool json, uint32_t id, const StopLineStatus& state,
                       MotorControlCAN::Status status, bool control) noexcept;
    void serviceStopLine(uint64_t now) noexcept;
    bool groupStopTerminal(Operation& operation) noexcept;
    bool enqueueGroupStop(const char* text, uint32_t request, uint32_t terminal = 0) noexcept;
    unsigned motionSlot(const ProbeMotion* motion) const noexcept;
    SimpleMoveIntent& motionIntent() noexcept;
    bool enqueueStop(const char* text, ProbeMotion* motion, uint8_t stop, uint32_t request,
                     uint32_t terminal = 0) noexcept;
    void diagnostic(uint64_t now) noexcept;
    void captureDiagnostics() noexcept;
    bool readValues(Operation& operation, uint64_t now) noexcept;
    void listNext() noexcept;
    Operation* operation(uint32_t id) noexcept;
    bool requestInUse(uint32_t id) const noexcept;
};
} // namespace MotorControlCANExample
