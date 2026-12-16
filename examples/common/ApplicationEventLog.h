/** @file ApplicationEventLog.h
 * @brief A bounded example-owned event history and explicit diagnostic snapshot.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace MotorControlCANExample {
constexpr size_t APPLICATION_EVENT_CAPACITY = 16; ///< The newest sixteen events are retained.
constexpr size_t APPLICATION_EVENT_BYTES = 16 + 14 * APPLICATION_EVENT_CAPACITY; ///< Encoded snapshot size in bytes.
constexpr uint8_t APPLICATION_EVENT_BUS = UINT8_MAX; ///< Event relates to the MCU, bus or entire application.

/** MCU reset categories reported by the platform. The original platform reason is retained separately. */
enum class McuResetReason : uint8_t {
    UNKNOWN, ///< No recognized platform category.
    POWER_ON, ///< Power-on reset.
    BROWNOUT, ///< Brownout reset.
    PANIC, ///< Panic or fatal exception.
    TASK_WATCHDOG, ///< Task watchdog reset.
    INTERRUPT_WATCHDOG, ///< Interrupt watchdog reset.
    SOFTWARE, ///< Software-requested reset.
    OTHER_WATCHDOG, ///< Other watchdog reset.
    OTHER ///< Other platform reset category.
};

/** Reported application events. A stop event alone establishes no motor state. */
enum class ApplicationEventKind : uint8_t {
    RESET, ///< MCU reset reason; detail contains the original platform code.
    EMCY, ///< Drive emergency observation; detail contains its emergency error code.
    ALARM, ///< Drive alarm/fault observation; detail contains the reported code, zero if unavailable.
    PRESENCE_LOST, ///< Presence was lost under the application's observation policy (ProbeConsole: an owner
                   ///< no-response on an attached axis, or a checked startup lane's presence miss).
    PRESENCE_RETURNED, ///< Presence was observed after a loss.
    SELF_REPAIR, ///< Explicit supervisor repair notification.
    STOP, ///< Stop operation observation; detail is supplied by the caller.
    DRIVE_REBOOT, ///< Drive boot-up observation: a boot-up frame or the owner's boot-up count. A return
                  ///< without one is not a reboot (LANE_RETURNED).
    STARTUP, ///< Startup check or explicit configuration action; detail is supplied by the caller
             ///< (ProbeConsole: 1 started, 0 refused, 2 ended with `startup end`).
    LANE_RETURNED ///< A lane that checked startup had lost (a check that ended unavailable or unresolved on a
                  ///< silent lane, or a presence miss) answered again with no boot-up observed; it is rechecked and
                  ///< needs the acknowledgement as after a reboot, but no reboot is established
                  ///< (StartupChecks::takeReturnMask). Each such outage ends in exactly one LANE_RETURNED or
                  ///< DRIVE_REBOOT, however many misses it held.
};

/** One observation in application processing order. */
struct ApplicationEvent {
    uint64_t atUs = 0; ///< Caller-supplied monotonic processing time in microseconds; zero valid.
    uint32_t detail = 0; ///< Event-specific information; see ApplicationEventKind.
    ApplicationEventKind kind = ApplicationEventKind::RESET; ///< Observation category.
    uint8_t channel = APPLICATION_EVENT_BUS; ///< Zero-based application lane or APPLICATION_EVENT_BUS.
};

/** Result of an explicit snapshot copy. */
enum class ApplicationEventSaveStatus : uint8_t {
    OK, ///< Medium acknowledged the copy.
    NOT_RELEASED, ///< Current release evidence is missing for one or more axes.
    SYNC_RUNNING, ///< Host SYNC production prevents the flash operation.
    UNAVAILABLE, ///< No storage hook is attached.
    FAILED ///< Medium failed; its contents may have changed.
};

/** Synchronous, explicitly requested storage hook. Nothing is written at construction or on append. */
struct ApplicationEventStore {
    void* context = nullptr; ///< Stationary caller-owned context.
    /** Write one canonical diagnostic snapshot. The caller serializes this with owner dispatch.
     * @param context Borrowed storage context.
     * @param bytes Borrowed fixed-size snapshot, valid during the call only.
     * @param size Always APPLICATION_EVENT_BYTES.
     * @return True on successful storage, false on refusal or failure. */
    bool (*write)(void* context, const uint8_t* bytes, size_t size) = nullptr;
};

/** @param reason Platform reset category. @return Static label for human output. */
const char* mcuResetReasonName(McuResetReason reason) noexcept;
/** @param kind Event category. @return Static label for human output. */
const char* applicationEventName(ApplicationEventKind kind) noexcept;

/** Worker-owned, allocation-free history. Append, inspection, clear and copy are serialized by the
 * application on the same context. They do not acquire time, consume CAN traffic or request motor actions.
 * Appending never writes to flash and cannot block on storage. The history lives in RAM only: it starts
 * empty at each boot, and nothing loads a saved snapshot back (see save()). */
class ApplicationEventLog {
  public:
    /** Append one event, evicting the oldest if full.
     * @param kind Observation category.
     * @param atUs Application processing time in microseconds.
     * @param channel Zero-based lane, or APPLICATION_EVENT_BUS for application events.
     * @param detail Event-specific raw value. */
    void append(ApplicationEventKind kind, uint64_t atUs, uint8_t channel = APPLICATION_EVENT_BUS,
                uint32_t detail = 0) noexcept;
    /** Retain the boot reason outside the evictable ring and append a RESET event.
     * @param reason Platform's interpreted reason.
     * @param raw Unmodified platform reason value.
     * @param atUs Processing time in microseconds. */
    void recordReset(McuResetReason reason, uint32_t raw, uint64_t atUs) noexcept;
    /** @return Number of currently retained events, at most APPLICATION_EVENT_CAPACITY. */
    size_t size() const noexcept { return count_; }
    /** Inspect the RAM ring (ProbeConsole `log show INDEX`). After an MCU reset it holds only the new boot's
     * events, starting with its RESET; a snapshot saved before the reset is not read back.
     * @param index Zero-based index in oldest-to-newest order.
     * @return Borrowed event until next change, or null for an out-of-range index. */
    const ApplicationEvent* event(size_t index) const noexcept;
    /** @return Saturating count of overwritten events since construction or clear. */
    uint32_t overwritten() const noexcept { return overwritten_; }
    /** Remove RAM events and reset the overwrite count. The captured MCU reset reason survives. */
    void clear() noexcept;
    /** @return True when recordReset supplied a reason, even if its category was UNKNOWN. */
    bool resetKnown() const noexcept { return resetKnown_; }
    /** @return Captured MCU reset category; UNKNOWN before recordReset. */
    McuResetReason resetReason() const noexcept { return resetReason_; }
    /** @return Captured raw platform reason, meaningful when resetKnown(). */
    uint32_t rawResetReason() const noexcept { return rawResetReason_; }
    /** Copy a deterministic, fixed-size little-endian snapshot to the attached medium. This is an
     * explicit diagnostic export, with no automatic load or erase. The byte layout starts with
     * magic `MCLG`, version 1, count, reset-known, reset category, raw reset (4 bytes), overwrite
     * count (4 bytes), then each event's category, channel, detail (4 bytes), and time (8 bytes).
     * Unused entries are zeroed. The copy is write-only in this example: no reader or load exists, and
     * ProbeConsole `log show` reads the RAM ring only, so after an MCU reset it lists only the new boot
     * (backlog S30). Reading the export back, for example to show the events before a reset, is separate
     * work that is not implemented.
     * @param store Borrowed synchronous writer hook.
     * @param everyAxisReleased True only with current release evidence for every configured axis.
     * @param syncRunning True while the host produces SYNC. Both safety guards remain valid until
     * the callback returns, by serialization with state-changing work on the owner.
     * @return Copy outcome. No call to the medium on refusal. RAM history is unchanged. */
    ApplicationEventSaveStatus save(const ApplicationEventStore& store, bool everyAxisReleased,
                                    bool syncRunning) const noexcept;
  private:
    ApplicationEvent events_[APPLICATION_EVENT_CAPACITY];
    size_t head_ = 0;
    size_t count_ = 0;
    uint32_t overwritten_ = 0;
    uint32_t rawResetReason_ = 0;
    McuResetReason resetReason_ = McuResetReason::UNKNOWN;
    bool resetKnown_ = false;
};
} // namespace MotorControlCANExample
