// SPDX-License-Identifier: MIT
#include "EspProbeMain.h"
#include "EspCanRuntime.h"
#include "CanRuntimeMotion.h"
#include "EspProbePlatform.h"
#include "EspRecordStore.h"
#include "EspApplicationStore.h"
#include <cstdio>
#include "EspStopLine.h"
#include "EspApplicationIo.h"
#include "EspWatchdog.h"
#include "driver/gpio.h"
#include "EspTransceiverPin.h"
#include "IdfTwaiDriver.h"
#include "ProbeConsole.h"
#include "SelectedAxis.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "sdkconfig.h"
#include <atomic>
#include <new>

#if !configSUPPORT_STATIC_ALLOCATION || portNUM_PROCESSORS < 1
#error "This example requires static task allocation and an owner core"
#endif
// Check the target defaults independently of explicit board placement.
#if CONFIG_IDF_TARGET_ESP32S2 || CONFIG_FREERTOS_UNICORE
static_assert(MotorControlCANExample::FIRMWARE_OWNER_CORE == 0, "Single-core boards default to core 0");
#elif CONFIG_IDF_TARGET_ESP32S3
static_assert(MotorControlCANExample::FIRMWARE_OWNER_CORE == 1, "S3 owner defaults to core 1");
#endif

namespace MotorControlCANExample {
namespace {
DRAM_ATTR FirmwareConfig configuration;
FirmwareTurnHook turnHook;
std::atomic<FirmwareBootStatus> boot(FirmwareBootStatus::NOT_STARTED);
bool attempted = false;
void write(FirmwareProbe& firmware, const char* message) {
    size_t length = 0;
    while (message[length])
        ++length; // Fixed bounded messages, each shorter than 96 bytes.
    firmware.platform().writeOutput(reinterpret_cast<const uint8_t*>(message), length);
}
struct SelectedDispatch {
    struct Slot {
        SelectedAxis* axis = nullptr;
        SelectedAxisFault fault;
        uint32_t generation = 0;
        bool placementRefused = false;
    } slots[RuntimeNodeTable::CAPACITY];
    static bool fault(void* context, const MotorControlCAN::Binding& binding) {
        if (!binding.logicalAxisId || binding.logicalAxisId > RuntimeNodeTable::CAPACITY) return true;
        auto& slot = static_cast<SelectedDispatch*>(context)->slots[binding.logicalAxisId - 1];
        return SelectedAxisFault::sample(&slot.fault, binding);
    }
    SelectedAxis* forBinding(const MotorControlCAN::Binding& binding) const {
        if (!binding.logicalAxisId || binding.logicalAxisId > RuntimeNodeTable::CAPACITY) return nullptr;
        const auto& slot = slots[binding.logicalAxisId - 1];
        return slot.generation == binding.bindingGeneration ? slot.axis : nullptr;
    }
    void follow(FirmwareProbe& firmware, MotorControlCAN::CANOPEN::SdoClient& services,
                ProbeConsole& console, uint64_t now) {
        const auto* target = firmware.app().selected();
        for (unsigned i = 0; i < RuntimeNodeTable::CAPACITY; ++i) {
            auto& slot = slots[i];
            const auto* row = firmware.nodes().entry(i);
            if (slot.axis && (!row || slot.generation != row->generation || !firmware.nodes().controlled(i))) {
                if (!slot.axis->retire()) continue;
                slot.axis->~SelectedAxis();
                heap_caps_free(slot.axis);
                slot = Slot();
            }
            if (i >= CAN_RUNTIME_AXES || !target || !row || !firmware.nodes().controlled(i) || target->channel.binding.logicalAxisId != i + 1 ||
                target->channel.binding.endpoint.address != row->nodeId || target->channel.binding.bindingGeneration != row->generation) {
                slot.placementRefused = false; // Another explicit selection can retry after memory becomes available.
                continue;
            }
            if (!slot.axis) {
                if (slot.placementRefused && slot.generation == row->generation) continue;
                slot.generation = row->generation;
                void* memory = heap_caps_aligned_alloc(alignof(SelectedAxis), sizeof(SelectedAxis),
                                                      MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
                if (!memory) {
                    slot.placementRefused = true;
                    write(firmware, "MotorControl-CAN: no memory for selected axis helpers.\n");
                    continue;
                }
                slot.axis = new (memory) SelectedAxis(firmware.app(), firmware.owner(), services, console,
                                                      MotorControlCAN::LICHUAN_C::SettingsModel::CL86_C);
            }
            const bool opening = slot.axis->needsFollow();
            slot.axis->follow(now);
            if (opening && slot.axis->attached() && !slot.axis->needsFollow())
                slot.fault.attach(target->channel.binding, services.node(uint8_t(i)));
        }
    }
};
// Inspect every role before any GPIO is changed, including a board-header override.
bool validBoardPins(const FirmwareConfig& cfg, bool& hasIo) {
#if CONFIG_IDF_TARGET_ESP32S2
    constexpr FirmwareTarget target = FirmwareTarget::ESP32S2;
#else
    constexpr FirmwareTarget target = FirmwareTarget::ESP32S3;
#endif
    // Board-header overrides and direct callers cannot select another chip's reservations.
    if (cfg.target != target && (cfg.configured || cfg.target != FirmwareTarget::UNSPECIFIED)) return false;
    const auto& io = cfg.applicationIo;
    const auto& line = cfg.stopLine;
    auto valid = [&](int pin, bool output) {
        return pin >= 0 && pin < GPIO_NUM_MAX &&
            (output ? GPIO_IS_VALID_OUTPUT_GPIO(pin) : GPIO_IS_VALID_GPIO(pin)) &&
            !firmwareConsolePin(target, pin) && !firmwareSystemPin(target, pin) &&
            pin != cfg.controller.txPin && pin != cfg.controller.rxPin && pin != cfg.transceiver.silentPin;
    };
    const int pins[] = {line.runPin, line.pulsePin, line.permitPin};
    for (unsigned i = 0; i < 3; ++i) {
        if (pins[i] == -1) continue;
        if (!valid(pins[i], i < 2) || firmwareStrappingPin(target, pins[i]) ||
            io.usesPin(pins[i])) return false;
        for (unsigned j = 0; j < i; ++j) if (pins[i] == pins[j]) return false;
    }
    for (unsigned i = 0; i < 13; ++i) {
        const auto& p = i < 6 ? io.inputs[i] : io.outputs[i-6];
        if (p.gpio == -1 && p.activeLevel == -1) continue;
        hasIo = true;
        if (!valid(p.gpio, i >= 6)) return false;
    }
    return cfg.ioObservationAgeUs || (io.outputs[1].gpio < 0 && io.outputs[2].gpio < 0);
}
WatchdogHealth workerHealth(FirmwareProbe& firmware, const MotorControlCAN::CANOPEN::SdoClient& services,
                            const CanRuntimeMotion& backend, bool progressed) {
    WatchdogHealth health;
    const auto resources = firmware.owner().resources();
    health.serviced = progressed && firmware.running() && !resources.inhibited && !resources.noListener &&
                      !resources.recoveryPending && !resources.receiveLost;
    health.lastServiceUs = firmware.owner().lastTimeUs();
    health.stuckChannel = resources.txExpired != 0;
    for (uint8_t i = 0; i < services.CHANNELS; ++i)
        if (services.channel(i) && services.unresolved(i)) health.stuckChannel = true;
    health.unrecoverableAxis = backend.boardAxisBlocked();
    return health;
}
void ownerTask(void*) {
    // Lifetime continues even after failed initialization/deletion. SDK callback
    // storage never resides in optional PSRAM or on a returning task stack.
    static DRAM_ATTR MotorControlCAN::CANOPEN::SdoClient services;
    static DRAM_ATTR IdfTwaiDriver driver;
    static DRAM_ATTR EspProbePlatform console;
    static DRAM_ATTR AcquisitionRecord acquisitionStorage;
    // Prompt 56: TX done and RX end console.idle()'s wait early; nothing else on this task takes
    // notifications.
    driver.setOwnerWake(true);
    static DRAM_ATTR FirmwareProbe firmware(services, driver.driver(), console.callbacks(),
                                            &acquisitionStorage, espSilentPin());
    static DRAM_ATTR ProbeConsole commands(firmware.app(), firmware.owner(), firmware.platform());
    static DRAM_ATTR ProbeDevice device(firmware.app(), firmware.owner(), services,
                                        &firmware.evidence());
    static DRAM_ATTR ProbeSync sync(firmware.owner());
    static DRAM_ATTR GroupStopMember groupRows[MotorControlCAN::CANOPEN::SdoClient::CHANNELS];
    static DRAM_ATTR GroupStop groupStop(firmware.app(), firmware.owner(), groupRows,
                                          MotorControlCAN::CANOPEN::SdoClient::CHANNELS);
    // Prompt 62: the optional wired stop line. The board's bias resistor holds it at stop until
    // begin() writes stop below (a warm reset can keep the old level until then); only
    // `stopline release` raises it.
    static DRAM_ATTR EspStopLine lineHooks;
    lineHooks = espStopLine(configuration.stopLine);
    static DRAM_ATTR StopLine line(lineHooks.pins, lineHooks.config);
    bool hasIo = false;
    const bool pinsValid = validBoardPins(configuration, hasIo) &&
        (!configuration.configured || checkFirmwareConfig(configuration, true) == FirmwareConfigCheck::OK);
    const bool lineFitted = pinsValid && line.configured();
    static HardwareWatchdog watchdog(line, configuration.stopLine, configuration.watchdog,
                                     espWatchdogTrialHooks(configuration.stopLine));
    const bool hasWatchdog = configuration.watchdog.chip != WatchdogChip::NONE;
    static ApplicationIo boardIo;
    static ApplicationEventLog eventLog;
    const uint64_t bootUs = uint64_t(esp_timer_get_time());
    EspApplicationStore::recordReset(eventLog, bootUs);
    const bool lineReady = pinsValid && (hasWatchdog
        ? bool(watchdog.begin(bootUs, eventLog.resetReason() != McuResetReason::POWER_ON))
        : !lineHooks.fitted || (lineFitted && line.begin(bootUs)));
    const bool ioReady = lineReady && (!hasIo || (configuration.configured &&
        boardIo.begin(configuration.applicationIo, espApplicationIoHooks(), bootUs)));
    if (!ioReady || !lineReady) {
        configuration.configured = false;
        write(firmware, "MotorControl-CAN: board I/O configuration refused; CAN disabled.\n");
    }
    commands.attachApplicationIo(hasIo ? &boardIo : nullptr, hasWatchdog ? &watchdog : nullptr,
                                 configuration.ioObservationAgeUs);
    if (lineFitted) {
        groupStop.attachLine(line);
        commands.attachStopLine(line);
    }
    commands.attachSync(sync);
    commands.attachGroupStop(groupStop);
    commands.attachDevice(device);
    // S25: this TWAI interface's PDO identifiers outlive every SelectedAxis helper (RAM only, empty after restart).
    static DRAM_ATTR KeptPdoIdentifiers pdoIdentifiers;
    commands.attachPdoIdentifiers(pdoIdentifiers);
    static DRAM_ATTR SelectedDispatch selected;
    CanRuntimeMotion::Board policy;
    policy.context = &selected;
    policy.fault = SelectedDispatch::fault;
    auto& backend = espCanAttach(commands, firmware);
    backend.setBoard(policy);
    ConsoleBusSource bus; // `drv bus`: the TWAI error counters, bus evidence.
    bus.context = &firmware;
    bus.read = readConsoleBus;
    commands.attachBus(bus);
    ConsoleBitrateSource rate; // `bitrate reopen` (prompt 61): the next recovery's controller bitrate.
    rate.context = &firmware;
    rate.select = selectConsoleBitrate;
    commands.attachBitrate(rate);
    // Prompt 58: record lines in NVS (Preferences in an Arduino build), on `record save` and `record restore`
    // only; attaching touches no flash and nothing is restored at boot.
    static EspRecordStore recordStore;
    commands.attachRecordStore(recordStore.store());
    // Every ordinary download is the attached axis's or refused unsent: no other producer downloads here.
    DownloadPreflight preflight;
    preflight.context = &selected;
    preflight.check = [](void* context, MotorControlCANOwner::SequenceId sequence,
                         const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t now) {
        SelectedDispatch& d = *static_cast<SelectedDispatch*>(context);
        auto* axis = d.forBinding(transfer.channel.binding);
        return axis && axis->ownsDownload(sequence, transfer) &&
               axis->preflight(sequence, transfer, now, SelectedDispatch::fault(context, transfer.channel.binding));
    };
    firmware.setPreflight(preflight);
    firmware.transport().setDownloadInterlock(&selected, [](void* context,
        const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t now) {
        const auto& d = *static_cast<const SelectedDispatch*>(context);
        auto* axis = d.forBinding(transfer.channel.binding);
        return axis && axis->motion().boardAllowsDownload(transfer, now) &&
               axis->commissioning().trialAllowsDownload(transfer);
    });
    // Silence a configured transceiver before anything else; the controller stays closed.
    firmware.prepare(configuration);
    if (firmware.prepared()) {
        HostInterfaceFacts facts;
        facts.interfaceKnown = true;
        facts.interfaceId = 0; // This assembly's one local physical interface.
        facts.bitrateKnown = configuration.controller.bitrate != 0;
        facts.bitrateBitsPerSecond = configuration.controller.bitrate;
        firmware.app().setHostInterfaceFacts(facts);
    }
    static EspApplicationStore applicationStore;
    static AxisSettingsStore settingsStore(applicationStore.settings());
    static AxisSettingsTable axisTable;
    static StartupChecks startup(firmware.app(), device, firmware.owner(), services);

    // Initialize before starting CAN. No automatic record write or erase is attempted.
    if (!turnHook.turn && configuration.configured) applicationStore.initialize();
    if (!turnHook.turn) {
        commands.setMemorySource(espReadMemory);
        commands.setTaskMemorySource(espReadTaskMemory);
        commands.setNodeMemorySource(&selected, [](void* context, unsigned i, NodeMemory& out) {
            if (i >= RuntimeNodeTable::CAPACITY) return false;
            const auto* axis = static_cast<SelectedDispatch*>(context)->slots[i].axis;
            out.composite = true;
            out.boardSlot = sizeof(SelectedDispatch::Slot);
            if (axis) {
                out.axis = sizeof(SelectedAxis);
                out.session = sizeof(AxisSession);
                out.motion = sizeof(ProbeMotion);
                out.records = sizeof(AxisRecords);
                out.evidence = axis->evidenceBytes();
                out.commissioning = sizeof(ProbeCommissioning);
                out.driveIo = sizeof(DriveIo);
                out.driveIoWork = axis->driveIoWorkspaceBytes();
            }
            return true;
        });
        firmware.nodes().setEditGuard(&selected, [](void* context, unsigned i) {
            auto* axis = static_cast<SelectedDispatch*>(context)->slots[i].axis;
            return !axis || axis->idleForEdit();
        });
        commands.attachNodeTable(firmware.nodes());
        commands.attachStartup(startup, axisTable, settingsStore, eventLog, applicationStore.events());
        commands.setResetTest(espCanResetTest);
    }
    if (!turnHook.turn && configuration.configured) {
        struct StartupBoard { FirmwareProbe* firmware; ProbeDevice* device; };
        static StartupBoard startupBoard = {&firmware, &device};
        commands.setStartupOpen(&startupBoard, [](void* p) {
            auto& board = *static_cast<StartupBoard*>(p);
            MotorControlCAN::LICHUAN_C::ReadOptions reads;
            reads.identityWidths = MotorControlCAN::LICHUAN_C::IdentityWidths::MEASURED_U8;
            return board.device->setReadOptions(reads) && (board.firmware->running() || board.firmware->start());
        });
        startup.setPdoReadReview([](void* context, const MotorControlCAN::CANOPEN::SdoTransfer& transfer,
                                   MotorControlCAN::Generation generation, uint8_t channel, uint64_t now) {
            auto& client = *static_cast<MotorControlCAN::CANOPEN::SdoClient*>(context);
            // The measured two-specimen PDO map records supply this narrow read review.
            if (!((transfer.index >= 0x1600 && transfer.index <= 0x1603) ||
                  (transfer.index >= 0x1a00 && transfer.index <= 0x1a03)) || transfer.subindex > 4) return false;
            uint32_t serial = 0, operation = 0;
            client.lastExperiment(channel, serial, operation);
            return serial != UINT32_MAX && client.authorizeUploadExperiment(channel, transfer, generation, serial + 1, now);
        }, &services);
    }
    const bool platformReady = console.begin();
    if (configuration.startupChecks && !turnHook.turn) {
        commands.requireStartup();
    }
    if (configuration.startupChecks && platformReady && firmware.prepared() && !turnHook.turn) {
        commands.beginStartup(uint64_t(esp_timer_get_time()));
    }
    FirmwareBootStatus status = firmwareStatus(firmware, platformReady);
    boot.store(status);
    write(firmware,
          status == FirmwareBootStatus::RUNNING
              ? "MotorControl-CAN: checked startup running.\n"
              : status == FirmwareBootStatus::INACTIVE
              ? "MotorControl-CAN: board accepted; CAN inactive until explicit start.\n"
          : status == FirmwareBootStatus::CONFIGURATION_REQUIRED
              ? "MotorControl-CAN: compile fixture; CAN disabled, configuration required.\n"
          : status == FirmwareBootStatus::TRANSCEIVER_FAILED
              ? "MotorControl-CAN: transceiver silent level refused; CAN disabled.\n"
          : status == FirmwareBootStatus::PLATFORM_FAILED
              ? "MotorControl-CAN: platform refused; CAN disabled.\n"
              : "MotorControl-CAN: board configuration refused; CAN disabled.\n");
    char resetText[96];
    std::snprintf(resetText, sizeof resetText, "MotorControl-CAN: reset reason=%s raw=%lu\n",
                  mcuResetReasonName(eventLog.resetReason()), (unsigned long)eventLog.rawResetReason());
    write(firmware, resetText);
    if (lineHooks.fitted && !lineFitted)
        write(firmware, "MotorControl-CAN: stop line pins or timing refused; no stop line.\n");
    bool failureReported = false;
    for (;;) {
        const uint64_t passStartUs = uint64_t(esp_timer_get_time());
        backend.sampleBoardInputs(passStartUs);
        const bool progressed = firmware.service();
        if (!turnHook.turn) {
            // Right after the owner turn: consume the SYNC slot report it finished and admit a
            // due slot, then hand that off now rather than after the console's later turn.
            uint64_t now = 0;
            if (firmware.platform().nowUs(now) && commands.serviceSync(now))
                firmware.dispatchAdmitted();
        }
        if (hasWatchdog || hasIo || lineFitted) {
            // A failed clock must still drop RUN and withhold WDI. Keep the last line time
            // for that write instead of converting an invalid sample to unsigned time.
            uint64_t now = line.status().latestUs;
            const bool clockReady = firmware.platform().nowUs(now);
            const WatchdogHealth health = workerHealth(firmware, services, backend, progressed && clockReady);
            if (hasWatchdog) watchdog.service(now, health);
            else if (lineFitted) line.service(now, clockReady && progressed && !firmware.progressionFailed());
            backend.updateBoardLeds(health.serviced && !health.stuckChannel && !health.unrecoverableAxis, now);
        }
        if (turnHook.turn)
            turnHook.turn(turnHook.context, firmware);
        else {
            // Test hooks own their input exclusively. Ordinary Arduino/IDF entries
            // share this console, including while CAN remains explicitly inactive.
            uint64_t now = 0;
            if (firmware.platform().nowUs(now)) {
                commands.service(now);
                selected.follow(firmware, services, commands, now);
            }
        }
        // The application, console, runtime and job share one owner. Install failure stays
        // serviceable for an explicit recovery, and queue deadlines progress with the bus down.
        uint64_t runtimeUs = line.status().latestUs;
        if (!lineFitted)
            runtimeUs = uint64_t(esp_timer_get_time());
        else if (!firmware.platform().nowUs(runtimeUs))
            line.service(runtimeUs, false);
        else if (!hasWatchdog && !configuration.stopLine.tripGapUs && line.status().healthy)
            // No age budget: check the line again at this pass's exact command dispatch time.
            line.service(runtimeUs, true, false);
        espCanService(runtimeUs);
        if (!turnHook.turn) {
            // The pass's last SYNC turn: a slot that fell due during the pass is admitted here
            // and handed off below, not a pass later.
            uint64_t now = 0;
            if (firmware.platform().nowUs(now))
                commands.serviceSync(now);
        }
        // After the pass's last admission: hand it off now, not a pass later, since the
        // owner's queue cutoff counts from admission.
        firmware.dispatchAdmitted();
        if (lineFitted && line.status().healthy && console.diagnostics().clockFailed)
            line.service(line.status().latestUs, false);
        const FirmwareBootStatus next = firmwareStatus(firmware, platformReady);
        if (next != status) {
            status = next;
            boot.store(status);
        }
        if (firmware.progressionFailed() && !failureReported) {
            failureReported = true;
            write(firmware,
                  firmware.failure() == FirmwareFailure::CLOCK
                      ? "MotorControl-CAN: clock fault; controller inhibited.\n"
                  : firmware.failure() == FirmwareFailure::APPLICATION
                      ? "MotorControl-CAN: application service rejected; controller inhibited.\n"
                      : "MotorControl-CAN: evidence service rejected; controller inhibited.\n");
        }
        // ProbeCallbacks.idle is null. Scheduling follows owner + transport.
        espCanEndPass(passStartUs, firmware, driver);
        if (platformReady)
            console.idle();
        else
            vTaskDelay(1); // Failed console setup must not create a busy loop.
    }
}
} // namespace
bool startProbeFirmware(const FirmwareConfig& config, const FirmwareTurnHook& hook) noexcept {
    if (attempted)
        return false;
    attempted = true;
    configuration = config;
    turnHook = hook;
    if (!startEspCanTask(ownerTask, CanWorkerBoard())) {
        boot.store(FirmwareBootStatus::TASK_FAILED);
        return false;
    }
    return true;
}
FirmwareBootStatus firmwareBootStatus() noexcept {
    return boot.load();
}
} // namespace MotorControlCANExample
