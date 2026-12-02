/** @file EspApplicationIo.h
 * @brief Shared Arduino and ESP-IDF board GPIO hooks.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "ApplicationIo.h"

namespace MotorControlCANExample {
/** Build stateless GPIO callbacks; does no I/O. The board owns external bias and reset levels.
 * @return GPIO hooks for use by ApplicationIo on the sole owner task. */
AppIoHooks espApplicationIoHooks() noexcept;
} // namespace MotorControlCANExample
