/** @file ConsoleBaud.h
 * @brief Application UART0 rate for the ESP32-S2 firmware and host tools.
 * SPDX-License-Identifier: MIT
 */
#pragma once

/** PC-to-MCU UART0 bits per second. Override at build time for a measured fixture.
 * 2,000,000 divides the S2's 80 MHz UART clock exactly (divisor 40); 3,000,000 needs a
 * fractional divisor (26.625, +0.16 %). Backlog S45 compares the two on the bench. */
#ifndef MOTORCONTROLCAN_CONSOLE_BAUD
#define MOTORCONTROLCAN_CONSOLE_BAUD 2000000
#endif
static_assert(MOTORCONTROLCAN_CONSOLE_BAUD > 0 && MOTORCONTROLCAN_CONSOLE_BAUD <= 5000000,
              "ESP32-S2 UART baud must be in 1..5000000");
