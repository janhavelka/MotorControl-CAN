// SPDX-License-Identifier: MIT
#include "EspCanRuntime.h"
#include "CanRuntimeMotion.h"
#include "EspProbeMain.h"
#include "HeadlessJob.h"
#include "NodeSupervisor.h"
#include "SupervisorRecovery.h"
#include "SupervisedTransfer.h"
#include "IdfTwaiDriver.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_task.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/queue.h"
#include "freertos/timers.h"
#include "sdkconfig.h"
#include <atomic>
#include <new>
#include <type_traits>
#ifdef ARDUINO
#include <Arduino.h>
#endif

namespace MotorControlCANExample {
namespace {
constexpr unsigned kWorkerStackBytes = FIRMWARE_STACK_BYTES;
constexpr uint32_t kSlowPassUs = 2000; // Application diagnostics, same first long-pass boundary as PassMeter.
DRAM_ATTR StackType_t g_workerStack[kWorkerStackBytes / sizeof(StackType_t)];
DRAM_ATTR StaticTask_t g_workerState;
DRAM_ATTR StaticQueue_t g_commandQueueControl;
DRAM_ATTR uint8_t g_commandQueueStorage[CAN_COMMAND_CAPACITY * sizeof(CanIdentity)];
static_assert(std::is_trivially_copyable<CanIdentity>::value, "FreeRTOS copies only the exact identity");
QueueHandle_t g_commandQueue = nullptr;
std::atomic<TaskHandle_t> g_workerHandle(nullptr);
portMUX_TYPE g_statsMux = portMUX_INITIALIZER_UNLOCKED;
DRAM_ATTR CanRuntimeDetail::IngressState g_ingress;
HeadlessJob g_job(g_ingress);
CanExecutor g_executor;
CanRuntimeMotion* g_backend = nullptr; // espCanAttach's executor until espCanDetach.
TaskFunction_t g_worker = nullptr;
CanWatchdogStatus g_watchdog;
std::atomic<bool> g_withhold(false);
uint32_t g_installAttempts = 0;
uint32_t g_installFailures = 0;
// The stack high-water mark is already the task's lifetime minimum, but reading it scans the unused
// stack byte by byte. Reading it once per kStackSampleUs keeps the reported minimum exact (at most
// that late) without the scan on every owner pass (backlog S33).
constexpr int64_t kStackSampleUs = 100000;
int64_t g_stackSampledUs = -1;
uint32_t g_stackFree = UINT32_MAX;

void lock(void*) { portENTER_CRITICAL(&g_statsMux); }
void unlock(void*) { portEXIT_CRITICAL(&g_statsMux); }
bool enqueue(void*, const CanIdentity& id) { return xQueueSend(g_commandQueue, &id, 0) == pdTRUE; }
bool dequeue(void*, CanIdentity& id) { return xQueueReceive(g_commandQueue, &id, 0) == pdTRUE; }
void wake(void*) {
    TaskHandle_t task = g_workerHandle.load();
    if (task)
        xTaskNotifyGive(task);
}
CanWatchdogStatus subscribeWatchdog() {
    CanWatchdogStatus watchdog;
#if CONFIG_ESP_TASK_WDT_EN
    // Keep this board's SDK idle subscriptions and panic policy when configuring the shared TWDT.
    esp_task_wdt_config_t config = {};
#if CONFIG_ESP_TASK_WDT_INIT
    config.timeout_ms = 1000u * CONFIG_ESP_TASK_WDT_TIMEOUT_S;
#else
    config.timeout_ms = 5000; // Application default when the board deferred TWDT initialization.
#endif
#if CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0
    config.idle_core_mask |= 1u;
#endif
#if CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1
    config.idle_core_mask |= 2u;
#endif
#if CONFIG_ESP_TASK_WDT_PANIC
    config.trigger_panic = true;
#endif
    const esp_err_t status = esp_task_wdt_status(nullptr);
    if (status == ESP_ERR_INVALID_STATE) {
        watchdog.blocked = CanWatchdogBlock::INIT;
        watchdog.sdkError = esp_task_wdt_init(&config);
    } else if (status == ESP_OK || status == ESP_ERR_NOT_FOUND) {
        watchdog.blocked = CanWatchdogBlock::RECONFIGURE;
        watchdog.sdkError = esp_task_wdt_reconfigure(&config);
    } else {
        watchdog.blocked = CanWatchdogBlock::STATUS;
        watchdog.sdkError = status;
        return watchdog;
    }
    if (watchdog.sdkError != ESP_OK)
        return watchdog;
    if (status != ESP_OK) {
        watchdog.blocked = CanWatchdogBlock::SUBSCRIBE;
        watchdog.sdkError = esp_task_wdt_add(nullptr);
        if (watchdog.sdkError != ESP_OK)
            return watchdog;
    }
    watchdog.subscribed = true;
    watchdog.blocked = CanWatchdogBlock::NONE;
#endif
    return watchdog;
}
void run(void*) {
    const CanWatchdogStatus watchdog = subscribeWatchdog();
    lock(nullptr);
    g_watchdog = watchdog;
    unlock(nullptr);
    g_workerHandle.store(xTaskGetCurrentTaskHandle());
    g_worker(nullptr);
    configASSERT(false); // Board loops must keep the subscribed task alive, even on an install failure.
}
}

bool espReadMemory(MemorySample& sample) noexcept {
    const auto heap = [](uint32_t caps, MemorySample::Heap& result) {
        multi_heap_info_t info = {};
        heap_caps_get_info(&info, caps);
        result.total = heap_caps_get_total_size(caps);
        result.free = info.total_free_bytes;
        result.low = info.minimum_free_bytes;
        result.largest = info.largest_free_block;
    };
    heap(MALLOC_CAP_INTERNAL, sample.internal);
    heap(MALLOC_CAP_8BIT, sample.byteAccessible);
    const auto task = g_workerHandle.load();
    if (task) {
        sample.canTaskStack = kWorkerStackBytes;
        sample.canTaskMinimumFree = uxTaskGetStackHighWaterMark(task);
    }
    return true;
}
void espReadTaskMemory(unsigned index, TaskMemory& sample) noexcept {
    sample = TaskMemory();
    sample.total = uxTaskGetNumberOfTasks();
    const auto visit = [&](TaskHandle_t handle, size_t bytes) {
        sample.visit(index,handle,bytes,pcTaskGetName,uxTaskGetStackHighWaterMark);
    };
    visit(g_workerHandle.load(),kWorkerStackBytes);
    for (unsigned core = 0; core < portNUM_PROCESSORS; ++core)
        visit(xTaskGetIdleTaskHandleForCore(core),configMINIMAL_STACK_SIZE);
#if configUSE_TIMERS
    visit(xTimerGetTimerDaemonTaskHandle(),configTIMER_TASK_STACK_DEPTH);
#endif
#if CONFIG_ESP_IPC_ENABLE
    // esp_system/esp_ipc.c reserves 256 extra bytes in unoptimized SDK builds.
#if CONFIG_COMPILER_OPTIMIZATION_NONE
    constexpr size_t ipcStack = CONFIG_ESP_IPC_TASK_STACK_SIZE + 256;
#else
    constexpr size_t ipcStack = CONFIG_ESP_IPC_TASK_STACK_SIZE;
#endif
    for (unsigned core = 0; core < portNUM_PROCESSORS; ++core) {
        char name[] = "ipc0";
        name[3] = char('0' + core);
        visit(xTaskGetHandle(name),ipcStack);
    }
#endif
    // Only linked timer services create this persistent task. Reading the clock alone does not.
    visit(xTaskGetHandle("esp_timer"),ESP_TASK_TIMER_STACK);
#ifdef ARDUINO
    visit(xTaskGetHandle("loopTask"),getArduinoLoopTaskStackSize());
#endif
}
bool startEspCanTask(TaskFunction_t worker, CanWorkerBoard board) noexcept {
    if (g_worker || !worker || board.core < 0 || board.core >= portNUM_PROCESSORS ||
        !board.priority || board.priority >= configMAX_PRIORITIES)
        return false;
    g_worker = worker;
    g_commandQueue = xQueueCreateStatic(CAN_COMMAND_CAPACITY, sizeof(CanIdentity),
                                        g_commandQueueStorage, &g_commandQueueControl);
    CanRuntimeHooks hooks;
    hooks.lock = lock;
    hooks.unlock = unlock;
    hooks.enqueue = enqueue;
    hooks.dequeue = dequeue;
    hooks.wake = wake;
    if (!g_commandQueue || !canRuntimeConfigure(g_ingress, hooks))
        return false;
    return xTaskCreateStaticPinnedToCore(run, "CanTask", kWorkerStackBytes, nullptr, board.priority,
                                         g_workerStack, &g_workerState, board.core) != nullptr;
}
CanRuntimeDetail::IngressState* espCanRuntime() noexcept {
    return g_workerHandle.load() ? &g_ingress : nullptr;
}
CanRuntimeMotion& espCanAttach(ProbeConsole& console, FirmwareProbe& firmware) noexcept {
    // The executor binds one console for its lifetime; espCanDetach ends it, so a console placed again
    // (the S2 bench's console close and reopen) gets a new one here. Static storage: no heap.
    alignas(CanRuntimeMotion) static unsigned char storage[sizeof(CanRuntimeMotion)];
    if (!g_backend)
        g_backend = new (storage) CanRuntimeMotion(console, firmware.owner(), g_ingress, g_job);
    CanRuntimeMotion& backend = *g_backend;
    // The supervisor, its trace, the repair rows and the transfer rows keep their state across a reopen.
    static NodeSupervisorSlot nodes[CAN_RUNTIME_AXES];
    static SupervisorEvent trace[8];
    static NodeSupervisor supervisor(firmware.owner(), firmware.services(), nodes, CAN_RUNTIME_AXES, trace, 8);
    static SupervisorRepairSlot repairs[CAN_RUNTIME_AXES];
    static SupervisedTransfer transfers[CAN_RUNTIME_AXES];
    static SupervisorRecovery recovery(firmware.owner(), g_ingress, repairs, CAN_RUNTIME_AXES);
    supervisor.attachInventory(&firmware.nodes());
    backend.attachRepair(supervisor, recovery, transfers, firmware.services(), &firmware,
                         [](void* p) { return static_cast<FirmwareProbe*>(p)->recoverableInstall(); });
    backend.setControllerReady(&firmware, [](void* p) { return static_cast<FirmwareProbe*>(p)->running(); });
    g_executor = backend.executor();
    return backend;
}
void espCanDetach() noexcept {
    // The executor's callbacks borrow the backend: the default executor first, as before any attachment.
    g_executor = CanExecutor();
    if (g_backend) {
        g_backend->~CanRuntimeMotion();
        g_backend = nullptr;
    }
}
void espCanService(uint64_t nowUs) noexcept {
    canRuntimeService(g_ingress, g_executor, nowUs);
}
void espCanEndPass(uint64_t startedUs, FirmwareProbe& firmware, IdfTwaiDriver& driver) noexcept {
    CanQueueStats tx, rx, trace;
    const auto diagnostics = firmware.transport().diagnostics();
    tx.depth = firmware.transport().txDepth();
    tx.capacity = TwaiAdapter::TX_CAPACITY + TwaiAdapter::RAW_TX_CAPACITY;
    tx.highWater = diagnostics.txHighWater;
    tx.overflow = diagnostics.txFull;
    uint8_t depth = 0, capacity = 0, highWater = 0;
    driver.rxQueueHealth(depth, capacity, highWater, rx.overflow);
    rx.depth = depth;
    rx.capacity = capacity;
    rx.highWater = highWater;
    const auto resources = firmware.owner().resources();
    trace.depth = resources.traceUsed;
    trace.capacity = CanBusOwner::TRACE_CAPACITY;
    trace.highWater = resources.traceHighWater;
    trace.overflow = firmware.owner().stats().traceOverwritten;
    canRuntimeQueueHealth(g_ingress, tx, rx, trace);
    if (diagnostics.installAttempts != g_installAttempts) {
        canRuntimeNoteInit(g_ingress, diagnostics.installFailures == g_installFailures);
        g_installAttempts = diagnostics.installAttempts;
        g_installFailures = diagnostics.installFailures;
    }
    CanWatchdogStatus watchdog = espCanWatchdogStatus();
    if (watchdog.subscribed) {
        if (g_withhold.load()) {
            watchdog.blocked = CanWatchdogBlock::TEST_HELD;
        } else {
#if CONFIG_ESP_TASK_WDT_EN
            watchdog.sdkError = esp_task_wdt_reset();
            watchdog.blocked = watchdog.sdkError == ESP_OK ? CanWatchdogBlock::NONE : CanWatchdogBlock::FEED;
            if (watchdog.sdkError == ESP_OK && watchdog.feeds != UINT32_MAX)
                ++watchdog.feeds;
#endif
        }
        lock(nullptr);
        g_watchdog = watchdog;
        unlock(nullptr);
    }
    const int64_t sampled = esp_timer_get_time();
    if (g_stackSampledUs < 0 || sampled - g_stackSampledUs >= kStackSampleUs) {
        // The pinned IDF FreeRTOS port reports the minimum free stack in bytes.
        g_stackFree = uxTaskGetStackHighWaterMark(nullptr);
        g_stackSampledUs = sampled;
    }
    const int64_t end = esp_timer_get_time();
    if (end >= 0)
        canRuntimeServiceHealth(g_ingress, startedUs, uint64_t(end), g_stackFree, kSlowPassUs);
}
CanWatchdogStatus espCanWatchdogStatus() noexcept {
    lock(nullptr);
    const CanWatchdogStatus watchdog = g_watchdog;
    unlock(nullptr);
    return watchdog;
}
void espCanWithholdWatchdogForTest(bool enabled) noexcept { g_withhold.store(enabled); }
bool espCanResetTest(bool watchdog) noexcept {
    if (!watchdog) esp_restart();
#if CONFIG_ESP_TASK_WDT_EN && CONFIG_ESP_TASK_WDT_PANIC
    if (!espCanWatchdogStatus().subscribed) return false;
    espCanWithholdWatchdogForTest(true);
    return true;
#else
    return false;
#endif
}
} // namespace MotorControlCANExample
