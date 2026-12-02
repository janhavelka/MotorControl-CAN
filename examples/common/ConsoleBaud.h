/** @file ConsoleBaud.h
 * @brief Application UART0 rate for the ESP32-S2 firmware and host tools.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/** PC-to-MCU UART0 bits per second. Override at build time for a measured fixture. */
#ifndef MOTORCONTROLCAN_CONSOLE_BAUD
#define MOTORCONTROLCAN_CONSOLE_BAUD 3000000
#endif
static_assert(MOTORCONTROLCAN_CONSOLE_BAUD > 0 && MOTORCONTROLCAN_CONSOLE_BAUD <= 5000000,
              "ESP32-S2 UART baud must be in 1..5000000");
