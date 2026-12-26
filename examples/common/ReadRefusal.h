/** @file ReadRefusal.h
 * @brief Owner admission evidence retained by the application and its command results.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <stdint.h>

namespace MotorControlCANOwner {
enum class BusAdmission : uint8_t;
}
namespace MotorControlCANExample {
/** Local refusal of a prepared field before the owner reserved a request. */
struct ReadRefusal {
    MotorControlCANOwner::BusAdmission reason{}; ///< Valid only with a nonzero step.
    uint8_t step = 0; ///< One-based field in the read plan. Zero means no refusal.
};
} // namespace MotorControlCANExample
