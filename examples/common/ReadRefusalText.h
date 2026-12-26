// SPDX-License-Identifier: MIT
#pragma once
#include "ProbeApp.h"
#include <cstdio>

namespace MotorControlCANExample {
/** Optional suffix for the firmware's plain-text read reports. */
struct ReadRefusalText {
    char text[48] = {};
    explicit ReadRefusalText(const ReadRefusal& refusal) noexcept {
        if (!refusal.step)
            return;
        const int n = std::snprintf(text, sizeof text, " admission=%s step=%u",
                                    readAdmissionName(refusal.reason), unsigned(refusal.step));
        if (n < 0 || size_t(n) >= sizeof text)
            std::snprintf(text, sizeof text, " OUTPUT_FORMAT_ERROR");
    }
};
} // namespace MotorControlCANExample
