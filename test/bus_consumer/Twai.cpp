// SPDX-License-Identifier: MIT
#include <TwaiAdapter.h>

bool capacitiesMatch();
void checkMotionConsumer();
void checkTwoAxisApplication();
int main() {
    using namespace MotorControlCANExample;
    MotorControlCAN::CANOPEN::SdoClient services;
    unsigned starts = 0;
    TwaiDriver driver;
    driver.context = &starts;
    driver.start = [](void* context, const TwaiConfig& config, uint32_t epoch) {
        ++*static_cast<unsigned*>(context);
        return config.bitrate == 250000 && epoch == 7;
    };
    driver.stop = [](void*) { return true; };
    driver.submit = [](void*, const MotorControlCAN::Frame&, uint32_t) { return TwaiSubmit::FAILED_UNSENT; };
    driver.events = [](void*) { return TwaiEvents{}; };
    driver.receive = [](void*, ReceivedFrame&, uint64_t) { return false; };
    TwaiAdapter adapter(services, driver);
    TwaiConfig config;
    config.txPin = 4;
    config.rxPin = 5;
    config.bitrate = 250000;
    config.sdkTxQueueDepth = 1;
    config.rxQueueDepth = 2;
    if (!capacitiesMatch() || !adapter.start(config, 7) || starts != 1 || adapter.startedEpoch() != 7)
        return 1;
    if (!adapter.shutdown() || adapter.startedEpoch() != 0)
        return 2;
    checkMotionConsumer();
    checkTwoAxisApplication();
    return 0;
}
