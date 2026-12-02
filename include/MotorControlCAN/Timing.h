/** @file Timing.h
 * @brief Application timing policy for a drive binding. All durations use microseconds.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <stdint.h>

namespace MotorControlCAN {

/** Project default SDO timeout. The S2 throughput trial measured 0.15 to 0.26 ms
 * from TX done to the next reception, with soak reads averaging 4.22 ms end to end.
 * 100 ms allows scheduling and bus contention.
 * Applications can select a shorter or longer interval for their own interface. */
constexpr uint32_t DEFAULT_RESPONSE_TIMEOUT_US = 100000;

/** Check the supported per-frame interval, 1 through UINT32_MAX microseconds.
 * @param[in] timeoutUs Host-selected interval.
 * @return True for a finite nonzero interval. */
constexpr bool validResponseTimeout(uint32_t timeoutUs) noexcept { return timeoutUs != 0; }

/** Worst-case budget for one expedited exchange, including the first queue admission,
 * staging and pending TX in one shared interval, followed by one reply interval.
 * @param[in] timeoutUs Binding's response timeout in microseconds.
 * @return Total in microseconds, widened before multiplication. */
constexpr uint64_t serviceBudgetUs(uint32_t timeoutUs) noexcept { return uint64_t(timeoutUs) * 2; }

/** Lower bound on an enabled stop age cap for the five-field Lichuan SDO stop-state cycle.
 * @param[in] timeoutUs Binding's service timeout, in microseconds.
 * @return Five complete expedited exchange budgets in microseconds. */
constexpr uint64_t minimumStopAgeUs(uint32_t timeoutUs) noexcept { return 5 * serviceBudgetUs(timeoutUs); }

/** Whether the oldest capture exceeds an optional, inclusive age cap. The
 * caller separately validates acquisition ordering and rejects future windows.
 * @param[in] earliestUs Earliest capture in the complete decision window.
 * @param[in] nowUs Owner decision time in the same monotonic domain.
 * @param[in] maximumAgeUs Maximum permitted age, zero disables the guard.
 * @return True only for a past window older than the configured nonzero cap. */
constexpr bool ageGuardExceeded(uint64_t earliestUs, uint64_t nowUs, uint64_t maximumAgeUs) noexcept {
    return maximumAgeUs && earliestUs <= nowUs && nowUs - earliestUs > maximumAgeUs;
}

/** Host policy copied when preparing work. Zero disables each independent age guard.
 * Capture order, binding and cycle membership are checked for every setting. */
struct TimingPolicy {
    uint32_t responseTimeoutUs = DEFAULT_RESPONSE_TIMEOUT_US; ///< Per-frame queue and reply interval.
    uint32_t estimateFactorPercent = 200; ///< Positive multiplier as percent of predicted travel and ramp duration.
    uint64_t estimateMarginUs = 5000000; ///< Additional time, covering 21 default SDO budgets.
    uint64_t moveAgeUs = 0; ///< Oldest allowed move evidence age, inclusive.
    uint64_t velocityAgeUs = 0; ///< Oldest allowed velocity evidence age, inclusive.
    uint64_t homeAgeUs = 0; ///< Oldest allowed homing evidence age, inclusive.
    uint64_t stopAgeUs = 0; ///< Zero or at least minimumStopAgeUs(responseTimeoutUs).
    uint64_t armingAgeUs = 0; ///< Oldest allowed console admission evidence, inclusive.
    uint64_t pdoAgeUs = 0; ///< Oldest allowed component in a qualified PDO report, inclusive.
};

} // namespace MotorControlCAN
