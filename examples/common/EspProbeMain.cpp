// SPDX-License-Identifier: MIT
#include "EspProbeMain.h"
#include "EspCanRuntime.h"
#include "CanRuntimeMotion.h"
#include "EspProbePlatform.h"
#include "EspRecordStore.h"
#include "EspApplicationStore.h"
#include <cstdio>
#include "EspStopLine.h"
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
// Prompt 57: the console's regular commands and persistence act on the first selected axis. Its storage
// (session, motion and commissioning helpers, about 60 KB) is placed in internal RAM on that first
// selection, never at boot, and never freed; when it cannot be placed those commands keep refusing.
struct SelectedDispatch {
    SelectedAxis* axis = nullptr;
    SelectedAxisFault fault;
};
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
    const bool lineFitted = line.configured();
    if (lineFitted) {
        groupStop.attachLine(line);
        commands.attachStopLine(line);
    }
    commands.attachSync(sync);
    commands.attachGroupStop(groupStop);
    commands.attachDevice(device);
    static DRAM_ATTR SelectedDispatch selected;
    CanRuntimeMotion::Board policy;
    policy.context = &selected.fault;
    policy.fault = SelectedAxisFault::sample;
    espCanAttach(commands, firmware).setBoard(policy);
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
        return d.axis && d.axis->ownsDownload(sequence, transfer) &&
               d.axis->preflight(sequence, transfer, now, SelectedAxisFault::sample(&d.fault, transfer.channel.binding));
    };
    firmware.setPreflight(preflight);
    bool selectedRefused = false;
    // Silence a configured transceiver before anything else; the controller stays closed.
    firmware.prepare(configuration);
    if (lineFitted) {
        uint64_t startUs = 0;
        (void)firmware.platform().nowUs(startUs);
        (void)line.begin(startUs); // A failure leaves UNKNOWN; every service writes stop again.
    }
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
    static ApplicationEventLog eventLog;
    static StartupChecks startup(firmware.app(), device, firmware.owner(), services);
    EspApplicationStore::recordReset(eventLog, uint64_t(esp_timer_get_time()));
    // Initialize before starting CAN. No automatic record write or erase is attempted.
    if (!turnHook.turn && configuration.configured) applicationStore.initialize();
    if (!turnHook.turn) {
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
        firmware.service();
        if (turnHook.turn)
            turnHook.turn(turnHook.context, firmware);
        else {
            // Test hooks own their input exclusively. Ordinary Arduino/IDF entries
            // share this console, including while CAN remains explicitly inactive.
            uint64_t now = 0;
            if (firmware.platform().nowUs(now)) {
                // The line's health decision: the owner's progression has not failed. It runs before
                // console work, so each edge is written at its stamped time and a release in this
                // turn sees this turn's health. A turn that never comes (stalled task, test hook,
                // clock fault) stops the pulse instead.
                if (lineFitted)
                    line.service(now, !firmware.progressionFailed());
                commands.service(now);
                if (!selected.axis && !selectedRefused && firmware.app().selected()) {
                    void* memory = heap_caps_aligned_alloc(alignof(SelectedAxis), sizeof(SelectedAxis),
                                                           MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
                    if (memory) {
                        selected.axis = new (memory) SelectedAxis(firmware.app(), firmware.owner(), services,
                                                                 commands, MotorControlCAN::LICHUAN_C::SettingsModel::CL86_C);
                    } else {
                        selectedRefused = true;
                        write(firmware, "MotorControl-CAN: no memory for the selected axis; its commands refuse.\n");
                    }
                }
                if (selected.axis && selected.axis->needsFollow() && selected.axis->follow(now)) {
                    selected.fault.attach(selected.axis->target().channel.binding, device.node());
                }
            }
        }
        // The application, console, runtime and job share one owner. Install failure stays
        // serviceable for an explicit recovery, and queue deadlines progress with the bus down.
        espCanService(uint64_t(esp_timer_get_time()));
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
