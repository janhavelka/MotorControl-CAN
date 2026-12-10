/** @file EspCanRuntime.h
 * @brief ESP-IDF and Arduino application-owned CanTask and bounded command ingress.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "CanRuntime.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

namespace MotorControlCANExample {
class CanRuntimeMotion;
class ProbeConsole;
class FirmwareProbe;
class IdfTwaiDriver;

/** Worker scheduling selected by the board. S2 has one core; the S3 default is core 1. */
struct CanWorkerBoard {
    /** Zero-based FreeRTOS core on which CanTask runs. */
    BaseType_t core =
#if defined(CONFIG_MOTORCONTROLCAN_WORKER_CORE)
        CONFIG_MOTORCONTROLCAN_WORKER_CORE;
#elif defined(MOTORCONTROLCAN_WORKER_CORE)
        MOTORCONTROLCAN_WORKER_CORE;
#else
        portNUM_PROCESSORS > 1 ? 1 : 0;
#endif
    /** Task priority, above idle and below configMAX_PRIORITIES. */
    UBaseType_t priority =
#if defined(CONFIG_MOTORCONTROLCAN_WORKER_PRIORITY)
        CONFIG_MOTORCONTROLCAN_WORKER_PRIORITY;
#elif defined(MOTORCONTROLCAN_WORKER_PRIORITY)
        MOTORCONTROLCAN_WORKER_PRIORITY;
#else
        1;
#endif
};
/** Stage preventing a watchdog feed. TEST_HELD records the explicit worker test hook. */
enum class CanWatchdogBlock : uint8_t {
    NONE,        ///< Worker is subscribed and can feed.
    SDK_DISABLED,///< Board SDK disabled the task watchdog.
    STATUS,      ///< Querying the task subscription returned an SDK error.
    INIT,        ///< The first initialization failed.
    RECONFIGURE, ///< Updating the existing task watchdog failed.
    SUBSCRIBE,   ///< Adding this task failed.
    TEST_HELD,   ///< The explicit test hook suppressed the feed.
    FEED         ///< Resetting this task's watchdog returned an SDK error.
};
/** One whole cached watchdog report, as of the most recently completed pass. */
struct CanWatchdogStatus {
    CanWatchdogBlock blocked = CanWatchdogBlock::SDK_DISABLED; ///< Most recent blocking stage.
    bool subscribed = false; ///< The task was successfully subscribed or already registered.
    int sdkError = 0; ///< Raw ESP-IDF status or zero when no SDK call failed.
    uint32_t feeds = 0; ///< Lifetime successful feeds, saturating at UINT32_MAX.
};
struct MemorySample;
struct TaskMemory;
/** Count live board task handles and sample at most one stack, on demand.
 * @param index Page, or UINT32_MAX for counts only. @param sample Receives counts and the selected row. */
void espReadTaskMemory(unsigned index, TaskMemory& sample) noexcept;
/** @param sample Receives heap capability and CanTask stack measurements, in bytes.
 * @return True after a running task was sampled. */
bool espReadMemory(MemorySample& sample) noexcept;
/** Create the sole named task and its static FreeRTOS command queue once from serialized startup.
 * @param worker Non-returning board service loop, run on the pinned CanTask.
 * @param board Explicit valid core and priority. @return True only after task creation. */
bool startEspCanTask(TaskFunction_t worker, CanWorkerBoard board) noexcept;
/** @return Producer ingress, or null until CanTask exists. Submit/inspect/take/cancel through CanRuntime.h. */
CanRuntimeDetail::IngressState* espCanRuntime() noexcept;
/** Install the stationary owner-task backend on the board's first console construction, or after
 * espCanDetach on the next one. A repeated call while attached returns the existing backend, still
 * bound to its first console. The node supervisor, repair and transfer rows are static and keep their
 * state across a detach. Call on the owner task.
 * @param console Stationary shared console. @param firmware Its stationary firmware assembly.
 * @return The sole backend for optional board admission gates. */
CanRuntimeMotion& espCanAttach(ProbeConsole& console, FirmwareProbe& firmware) noexcept;
/** End the backend's lifetime and restore the default executor, as before espCanAttach (2026-12-10,
 * the S2 bench's console close): runtime service then runs no executor callbacks, so supervision and
 * repair pause until the next espCanAttach. Call on the owner task, only after the backend's
 * CanRuntimeMotion::detachConsole succeeded, and before the next espCanService. No traffic. */
void espCanDetach() noexcept;
/** Publish owner state and progress the attached headless job before dispatching new work.
 * @param nowUs Current monotonic ESP timer microseconds. */
void espCanService(uint64_t nowUs) noexcept;
/** Publish queue state and pass/stack measurements and feed the subscribed watchdog on CanTask.
 * @param startedUs ESP timer microseconds at the beginning of this pass.
 * @param firmware Its sole owner and transport. @param driver The corresponding real RX FIFO. */
void espCanEndPass(uint64_t startedUs, FirmwareProbe& firmware, IdfTwaiDriver& driver) noexcept;
/** @return Whole cached task-watchdog status. No I/O. */
CanWatchdogStatus espCanWatchdogStatus() noexcept;
/** Fault-injection hook for a separately authorized watchdog trial.
 * @param enabled True suppresses feeding on future passes until cleared. A real TWDT may expire. */
void espCanWithholdWatchdogForTest(bool enabled) noexcept;
/** Explicit reset test callback for a checked, released application; never invoked at startup.
 * @param watchdog True selects actual task watchdog expiry; false requests esp_restart.
 * @return True when an enabled panic-on-timeout watchdog was armed, false if unavailable.
 * Software reset does not return; caller must have checked release and absence of SYNC. */
bool espCanResetTest(bool watchdog) noexcept;
} // namespace MotorControlCANExample
