/** @file RuntimeCapacity.h
 * @brief Control lanes representable by the example runtime's group-stop evidence.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <Capacity.h>

namespace MotorControlCANExample {
/** Each physical adapter channel has its own control lane. */
constexpr unsigned CAN_CONTROL_LANES = MotorControlCAN::CANOPEN::AdapterCapacity::SDO_CHANNELS;
} // namespace MotorControlCANExample
