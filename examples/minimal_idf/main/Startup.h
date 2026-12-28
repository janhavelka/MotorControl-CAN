// SPDX-License-Identifier: MIT
#pragma once

#include <MotorControlCAN/AxisSession.h>

namespace AxisReadExample {

struct StartupResult {
    const char* message = nullptr;
    MotorControlCAN::AxisMode mode = MotorControlCAN::AxisMode::UNKNOWN;
    MotorControlCAN::AxisOperationResult read;
    bool attempted = false;
    bool retired = false;
};

// Run once at boot. Report whether controller retirement succeeded after an attempt.
StartupResult runStartup(bool readOnBoot, int node, int bitrate, int txPin, int rxPin);
StartupResult runConfiguredStartup();

} // namespace AxisReadExample
