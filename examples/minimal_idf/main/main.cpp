// SPDX-License-Identifier: MIT
#include <IdfTwaiDriver.h>
#include <LichuanAxisProfile.h>
#include "Startup.h"
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdkconfig.h>
#include <cstdio>

namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
namespace L = M::LICHUAN_C;
namespace O = MotorControlCANOwner;
namespace T = MotorControlCANExample;

namespace {
// Stationary storage outlives the controller callbacks, even if shutdown fails.
C::SdoClient services;
T::IdfTwaiDriver driver;
T::TwaiAdapter adapter(services, driver.driver());
O::CanBusOwner owner(services, adapter.transport(), 1);
O::LichuanAxisSession binding(owner);
L::ReadContext readStorage;
L::ReadOptions options;
O::LichuanAxisInputs inputs;
O::LichuanAxisProfile profile(binding, inputs);
M::AxisSession axis(profile);

bool availablePin(int gpio) {
    // Reserve UART0, native USB and the flash/PSRAM bus. Check board-specific wiring separately.
    return gpio >= 0 && gpio != 43 && gpio != 44 && gpio != 19 && gpio != 20 &&
           (gpio < 26 || gpio > 37);
}

bool bindAxis(uint8_t node, uint64_t now) {
    // One logical axis, using the CANopen predefined connection set on this interface.
    L::ReadTarget target;
    auto& channel = target.channel;
    channel.binding.logicalAxisId = 1;
    channel.binding.endpoint.profile = 1;
    channel.binding.endpoint.address = node;
    channel.binding.bindingGeneration = channel.binding.configurationGeneration = 1;
    channel.clientToServerId = 0x600u + node;
    channel.serverToClientId = 0x580u + node;
    C::NetworkRoute network;
    network.binding = channel.binding;
    network.generation = target.nodeGeneration = 1;
    network.heartbeatId = 0x700u + node;
    network.emcyId = 0x80u + node;
    O::SdoReuse reuse;
    reuse.policy = O::SdoReusePolicy::NONE;
    // The operator supplies a fresh, exclusive session. The first upload must prove the route.
    return services.configure(0, channel, false, true) &&
           services.configureNetwork(0, network, C::NetworkObserver(), now) &&
           owner.setSdoReuse(channel.binding, reuse, now) &&
           binding.open(target, L::SettingsModel::CL86_C, 1, now);
}

const char* readMode(uint8_t node, M::AxisMode& mode, M::AxisOperationResult& result) {
    const uint64_t start = esp_timer_get_time();
    const uint64_t deadline = start + 1000000; // Example application budget, in microseconds.
    if (!bindAxis(node, start))
        return "binding refused";
    inputs.readStorage = &readStorage;
    inputs.readOptions = &options;
    inputs.maximumReadAgeUs = deadline - start;
    if (!axis.prepareReadMode(deadline, start))
        return "read refused";

    O::ServiceBudget budget;
    budget.rx = budget.events = 8;
    budget.tx = budget.starts = 1;
    for (;;) {
        const uint64_t now = esp_timer_get_time();
        adapter.pollEvents(owner, now);
        if (!owner.service(now, budget))
            return "owner service failed";
        adapter.promote(owner, now);
        axis.service(now);
        if (!axis.inspect(M::AxisOperation::READ_MODE, result))
            return "read result unavailable";
        if (result.state != M::ActionState::ACTIVE)
            break;
        if (now >= deadline)
            return "read still pending at cutoff";
        vTaskDelay(1);
    }
    if (result.state != M::ActionState::SUCCEEDED || result.completion != M::ActionCompletion::OBSERVED)
        return "read failed";
    return axis.getMode(mode) ? nullptr : "mode expired or invalidated";
}

const char* modeName(M::AxisMode mode) {
    switch (mode) {
    case M::AxisMode::POSITION: return "position";
    case M::AxisMode::VELOCITY: return "velocity";
    case M::AxisMode::HOMING: return "homing";
    default: return "unknown";
    }
}
} // namespace

AxisReadExample::StartupResult AxisReadExample::runStartup(bool readOnBoot, int node, int bitrate,
                                                          int txPin, int rxPin) {
    StartupResult result;
    if (!readOnBoot) {
        result.message = "CAN inactive. Enable the single-axis read in menuconfig.";
        return result;
    }
    if (node < 1 || node > 127 || bitrate <= 0 || bitrate > 1000000 ||
        txPin == rxPin || !availablePin(txPin) || !availablePin(rxPin)) {
        result.message = "CAN inactive. Check the node, bitrate and GPIO settings.";
        return result;
    }
    T::TwaiConfig bus;
    bus.txPin = txPin;
    bus.rxPin = rxPin;
    bus.bitrate = bitrate;
    bus.sdkTxQueueDepth = 1;
    bus.rxQueueDepth = 16;
    result.attempted = true;
    result.message = adapter.start(bus) ? readMode(static_cast<uint8_t>(node), result.mode, result.read)
                                        : "TWAI start failed";
    result.read.native = M::AxisNativeEvidence();
    const bool invalidated = owner.reportController(C::ControllerState::RECOVERING, owner.lastTimeUs());
    const bool stopped = adapter.shutdown();
    result.retired = invalidated && stopped;
    return result;
}

AxisReadExample::StartupResult AxisReadExample::runConfiguredStartup() {
#ifdef CONFIG_AXIS_READ_ON_BOOT
    const bool readOnBoot = true;
#else
    const bool readOnBoot = false;
#endif
    return runStartup(readOnBoot, CONFIG_AXIS_NODE, CONFIG_AXIS_BITRATE, CONFIG_AXIS_TX_GPIO, CONFIG_AXIS_RX_GPIO);
}

extern "C" void app_main() {
    const auto result = AxisReadExample::runConfiguredStartup();
    if (!result.attempted) {
        std::puts(result.message);
        return;
    }
    const unsigned node = CONFIG_AXIS_NODE;
    if (result.message)
        std::printf("Node %u: %s (outcome %u, execution %u)\n", node, result.message,
                    unsigned(result.read.outcome), unsigned(result.read.execution));
    else
        std::printf("Node %u mode: %s\n", node, modeName(result.mode));
    if (!result.retired)
        std::puts("Controller retirement unconfirmed. Keep storage alive and investigate.");
}
