/** @file BenchNodes.h
 * @brief Number of specimens in the recorded fixed-fixture raw and commissioning recipes.
 * SPDX-License-Identifier: MIT
 *
 * Their capture files and wire addresses describe nodes 1 and 2. Typed T trials and console
 * motion resolve their wire addresses through FirmwareProbe's runtime node table.
 */
#pragma once

namespace MotorControlCANExample {
enum {
    BENCH_NODES = 2 ///< Fixture drives: node n on adapter slot n - 1.
};
} // namespace MotorControlCANExample
