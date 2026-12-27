/** @file FirmwareBoard.h
 * @brief Compile fixture versus explicitly supplied controller configuration for the
 * current target. Include only from a firmware entry compiled with sdkconfig.h.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "FirmwareProbe.h"
#include "esp_bit_defs.h" // soc_caps.h masks use BIT22 etc. without including it.
#include "sdkconfig.h"
#include "soc/soc_caps.h"
#include "soc/spi_pins.h"
#include "soc/uart_pins.h" // Includes soc/io_mux_reg.h, which also names the S3 USB pads.

#if CONFIG_IDF_TARGET_ESP32S2
/** Console and system pin policy of the target this entry is compiled for. */
#define MOTORCONTROLCAN_FIRMWARE_TARGET ::MotorControlCANExample::FirmwareTarget::ESP32S2
#elif CONFIG_IDF_TARGET_ESP32S3
/** Console and system pin policy of the target this entry is compiled for. */
#define MOTORCONTROLCAN_FIRMWARE_TARGET ::MotorControlCANExample::FirmwareTarget::ESP32S3
#else
#error "Shared firmware board policy covers only reviewed ESP32-S2 and ESP32-S3 consoles"
#endif

#ifndef MOTORCONTROLCAN_COMPILE_FIXTURE
#error "Select compile-only fixture or explicitly supply controller configuration"
#endif

namespace MotorControlCANExample {
/** Compile-time board checks. Capability bits come from the pinned SDK's own soc_caps.h
 * for this target; the reservations come from the shared firmwareConsolePin and
 * firmwareSystemPin, whose literals are checked here against the SDK's pin constants. */
namespace board {
/** @param pin GPIO number. @return True when the SDK lists pin as a GPIO of this target. */
constexpr bool sdkGpio(int pin) {
    return pin >= 0 && pin < SOC_GPIO_PIN_COUNT && ((SOC_GPIO_VALID_GPIO_MASK >> pin) & 1) != 0;
}
/** @param pin GPIO number. @return True when the SDK lists pin as an output of this target. */
constexpr bool sdkOutput(int pin) {
    return pin >= 0 && pin < SOC_GPIO_PIN_COUNT &&
           ((SOC_GPIO_VALID_OUTPUT_GPIO_MASK >> pin) & 1) != 0;
}
/** @param pin GPIO number. @return True when pin is this target's console GPIO. */
constexpr bool consolePin(int pin) {
    return firmwareConsolePin(MOTORCONTROLCAN_FIRMWARE_TARGET, pin);
}
/** @param pin GPIO number. @return True when the chip drives pin itself (flash, ROM print). */
constexpr bool systemPin(int pin) {
    return firmwareSystemPin(MOTORCONTROLCAN_FIRMWARE_TARGET, pin);
}
/** @param pin GPIO number. @return True when pin is neither a console nor a system pin. */
constexpr bool freePin(int pin) {
    return !consolePin(pin) && !systemPin(pin);
}
// Checked in every real build, compile fixtures included. Over-reservation is the safe
// side, so only the SDK's named pins are required to be reserved.
#if CONFIG_IDF_TARGET_ESP32S2
static_assert(consolePin(U0TXD_GPIO_NUM) && consolePin(U0RXD_GPIO_NUM),
              "S2 console reservation must be the SDK's UART0 pins");
#else
static_assert(consolePin(USB_INT_PHY0_DM_GPIO_NUM) && consolePin(USB_INT_PHY0_DP_GPIO_NUM),
              "S3 console reservation must be the SDK's USB Serial/JTAG pads");
static_assert(systemPin(U0TXD_GPIO_NUM), "S3 ROM boot-message pin must be the SDK's U0TXD");
#endif
static_assert(systemPin(MSPI_IOMUX_PIN_NUM_CS1) && systemPin(MSPI_IOMUX_PIN_NUM_HD) &&
                  systemPin(MSPI_IOMUX_PIN_NUM_WP) && systemPin(MSPI_IOMUX_PIN_NUM_CS0) &&
                  systemPin(MSPI_IOMUX_PIN_NUM_CLK) && systemPin(MSPI_IOMUX_PIN_NUM_MISO) &&
                  systemPin(MSPI_IOMUX_PIN_NUM_MOSI),
              "Flash-bus reservation must cover the SDK's MSPI IOMUX pins");
} // namespace board
} // namespace MotorControlCANExample

#if !MOTORCONTROLCAN_COMPILE_FIXTURE
#if !defined(MOTORCONTROLCAN_CAN_TX_PIN) || !defined(MOTORCONTROLCAN_CAN_RX_PIN) ||                \
    !defined(MOTORCONTROLCAN_CAN_BITRATE) || !defined(MOTORCONTROLCAN_CAN_RX_DEPTH)
#error "Supply CAN TX/RX GPIOs, bitrate and RX depth for the actual board/transceiver"
#endif
#ifndef MOTORCONTROLCAN_CAN_SILENT_PIN
/** Transceiver silent-input GPIO; -1 means the board has none under application control. */
#define MOTORCONTROLCAN_CAN_SILENT_PIN -1
#endif
#ifndef MOTORCONTROLCAN_CAN_SILENT_LEVEL
/** Level (0 or 1) that silences the transceiver; -1 unknown, refused with a silent pin. */
#define MOTORCONTROLCAN_CAN_SILENT_LEVEL -1
#endif
static_assert(::MotorControlCANExample::board::sdkOutput(MOTORCONTROLCAN_CAN_TX_PIN) &&
                  ::MotorControlCANExample::board::sdkGpio(MOTORCONTROLCAN_CAN_RX_PIN),
              "CAN TX must be an SDK output GPIO and RX an SDK GPIO of this target");
static_assert(MOTORCONTROLCAN_CAN_TX_PIN != MOTORCONTROLCAN_CAN_RX_PIN,
              "CAN TX and RX must differ");
static_assert(::MotorControlCANExample::board::freePin(MOTORCONTROLCAN_CAN_TX_PIN) &&
                  ::MotorControlCANExample::board::freePin(MOTORCONTROLCAN_CAN_RX_PIN),
              "CAN pins cannot use this target's console, flash-bus or boot-output GPIOs");
static_assert(MOTORCONTROLCAN_CAN_BITRATE > 0 && MOTORCONTROLCAN_CAN_RX_DEPTH >= 1 &&
                  MOTORCONTROLCAN_CAN_RX_DEPTH <= 16,
              "Supply a nonzero bitrate and an RX depth of 1..16");
static_assert(MOTORCONTROLCAN_CAN_SILENT_PIN == -1 ||
                  (::MotorControlCANExample::board::sdkOutput(MOTORCONTROLCAN_CAN_SILENT_PIN) &&
                   ::MotorControlCANExample::board::freePin(MOTORCONTROLCAN_CAN_SILENT_PIN) &&
                   MOTORCONTROLCAN_CAN_SILENT_PIN != MOTORCONTROLCAN_CAN_TX_PIN &&
                   MOTORCONTROLCAN_CAN_SILENT_PIN != MOTORCONTROLCAN_CAN_RX_PIN),
              "A silent pin must be a free SDK output GPIO distinct from CAN TX/RX");
static_assert(MOTORCONTROLCAN_CAN_SILENT_PIN == -1
                  ? MOTORCONTROLCAN_CAN_SILENT_LEVEL == -1
                  : MOTORCONTROLCAN_CAN_SILENT_LEVEL == 0 || MOTORCONTROLCAN_CAN_SILENT_LEVEL == 1,
              "A silent pin needs its explicit silent level 0 or 1, and no pin needs none");
#ifndef MOTORCONTROLCAN_STOP_RUN_PIN
/** Wired stop line run output (prompt 62); -1 means the board has no line. */
#define MOTORCONTROLCAN_STOP_RUN_PIN -1
#endif
#ifndef MOTORCONTROLCAN_STOP_RUN_LEVEL
/** Electrical level (0 or 1) that energizes the line; -1 with no run pin. */
#define MOTORCONTROLCAN_STOP_RUN_LEVEL -1
#endif
#ifndef MOTORCONTROLCAN_STOP_PULSE_PIN
/** Watchdog input of the line; -1 none. */
#define MOTORCONTROLCAN_STOP_PULSE_PIN -1
#endif
#ifndef MOTORCONTROLCAN_STOP_PULSE_HALF_US
/** Microseconds between watchdog edges; 0 without a pulse pin. */
#define MOTORCONTROLCAN_STOP_PULSE_HALF_US 0
#endif
#ifndef MOTORCONTROLCAN_STOP_TRIP_GAP_US
/** Owner-turn gap in microseconds that latches stop; at most the chip's minimum timeout. */
#define MOTORCONTROLCAN_STOP_TRIP_GAP_US 0
#endif
#ifndef MOTORCONTROLCAN_STOP_PERMIT_PIN
/** Line readback input (for example the watchdog output); -1 none. */
#define MOTORCONTROLCAN_STOP_PERMIT_PIN -1
#endif
#ifndef MOTORCONTROLCAN_STOP_PERMIT_LEVEL
/** Electrical level (0 or 1) at which the readback permits run; -1 with no readback pin. */
#define MOTORCONTROLCAN_STOP_PERMIT_LEVEL -1
#endif
#endif

// An IDF compile fixture can exercise fitted pin checks without installing
// any GPIO hooks or controller settings in firmwareBoardConfig(). It must
// get the actual pin macros from CMake, without the fallbacks above.
#if !MOTORCONTROLCAN_COMPILE_FIXTURE || (defined(CONFIG_MOTORCONTROLCAN_STOP_RUN_PIN) && \
                                        CONFIG_MOTORCONTROLCAN_STOP_RUN_PIN >= 0)
namespace MotorControlCANExample {
namespace board {
/** Stop line pin check for the static assertions below.
 * @param gpio Pin number, or -1 for none. @param output True for an output pin.
 * @return True for -1 or a free non-strapping pin distinct from CAN TX/RX and the silent pin. */
constexpr bool stopLinePin(int gpio, bool output) noexcept {
    return gpio == -1 ||
           ((output ? sdkOutput(gpio) : sdkGpio(gpio)) && freePin(gpio) &&
            !firmwareStrappingPin(MOTORCONTROLCAN_FIRMWARE_TARGET, gpio) &&
            gpio != MOTORCONTROLCAN_CAN_TX_PIN && gpio != MOTORCONTROLCAN_CAN_RX_PIN &&
            gpio != MOTORCONTROLCAN_CAN_SILENT_PIN);
}
} // namespace board
} // namespace MotorControlCANExample
static_assert(::MotorControlCANExample::board::stopLinePin(MOTORCONTROLCAN_STOP_RUN_PIN, true) &&
                  ::MotorControlCANExample::board::stopLinePin(MOTORCONTROLCAN_STOP_PULSE_PIN, true) &&
                  ::MotorControlCANExample::board::stopLinePin(MOTORCONTROLCAN_STOP_PERMIT_PIN, false),
              "Stop line pins must be free non-strapping GPIOs distinct from the CAN and silent pins");
static_assert((MOTORCONTROLCAN_STOP_RUN_PIN == -1 ||
               (MOTORCONTROLCAN_STOP_RUN_PIN != MOTORCONTROLCAN_STOP_PULSE_PIN &&
                MOTORCONTROLCAN_STOP_RUN_PIN != MOTORCONTROLCAN_STOP_PERMIT_PIN)) &&
                  (MOTORCONTROLCAN_STOP_PULSE_PIN == -1 ||
                   MOTORCONTROLCAN_STOP_PULSE_PIN != MOTORCONTROLCAN_STOP_PERMIT_PIN),
              "Stop line run, pulse and permit pins must differ");
static_assert(MOTORCONTROLCAN_STOP_RUN_PIN == -1
                  ? MOTORCONTROLCAN_STOP_RUN_LEVEL == -1 && MOTORCONTROLCAN_STOP_PULSE_PIN == -1 &&
                        MOTORCONTROLCAN_STOP_PERMIT_PIN == -1 && MOTORCONTROLCAN_STOP_TRIP_GAP_US == 0
                  : MOTORCONTROLCAN_STOP_RUN_LEVEL == 0 || MOTORCONTROLCAN_STOP_RUN_LEVEL == 1,
              "A stop line needs its run pin and run level 0 or 1; no run pin needs no other stop pin");
static_assert(MOTORCONTROLCAN_STOP_PULSE_PIN == -1
                  ? MOTORCONTROLCAN_STOP_PULSE_HALF_US == 0
                  : MOTORCONTROLCAN_STOP_PULSE_HALF_US > 0 &&
                        MOTORCONTROLCAN_STOP_TRIP_GAP_US > MOTORCONTROLCAN_STOP_PULSE_HALF_US,
              "A watchdog pulse needs a half period and a longer trip gap");
static_assert(MOTORCONTROLCAN_STOP_PERMIT_PIN == -1
                  ? MOTORCONTROLCAN_STOP_PERMIT_LEVEL == -1
                  : MOTORCONTROLCAN_STOP_PERMIT_LEVEL == 0 || MOTORCONTROLCAN_STOP_PERMIT_LEVEL == 1,
              "A permit readback needs its level 0 or 1, and no readback needs none");
#endif

// A board header may define configureApplicationIo(FirmwareConfig&) in MotorControlCANExample.
#ifdef MOTORCONTROLCAN_APPLICATION_IO_HEADER
#include MOTORCONTROLCAN_APPLICATION_IO_HEADER
#endif

namespace MotorControlCANExample {
/** Build configuration only, without probing a board or opening a controller.
 * @return The compile fixture's disabled configuration, or the explicitly supplied
 * local facts for this target. No target node or live device evidence exists.
 */
inline FirmwareConfig firmwareBoardConfig() noexcept {
    FirmwareConfig config;
    config.target = MOTORCONTROLCAN_FIRMWARE_TARGET;
#if !MOTORCONTROLCAN_COMPILE_FIXTURE
    config.configured = true;
#if defined(CONFIG_MOTORCONTROLCAN_STARTUP_CHECKS) || defined(MOTORCONTROLCAN_STARTUP_CHECKS)
    config.startupChecks = true;
#endif
    config.controller.txPin = MOTORCONTROLCAN_CAN_TX_PIN;
    config.controller.rxPin = MOTORCONTROLCAN_CAN_RX_PIN;
    config.controller.bitrate = MOTORCONTROLCAN_CAN_BITRATE;
    config.controller.sdkTxQueueDepth = 1;
    config.controller.rxQueueDepth = MOTORCONTROLCAN_CAN_RX_DEPTH;
    config.transceiver.silentPin = MOTORCONTROLCAN_CAN_SILENT_PIN;
    config.transceiver.silentLevel = MOTORCONTROLCAN_CAN_SILENT_LEVEL == 1   ? SilentLevel::HIGH
                                     : MOTORCONTROLCAN_CAN_SILENT_LEVEL == 0 ? SilentLevel::LOW
                                                                             : SilentLevel::NONE;
    config.stopLine.runPin = MOTORCONTROLCAN_STOP_RUN_PIN;
    config.stopLine.runLevel = MOTORCONTROLCAN_STOP_RUN_LEVEL;
    config.stopLine.pulsePin = MOTORCONTROLCAN_STOP_PULSE_PIN;
    config.stopLine.permitPin = MOTORCONTROLCAN_STOP_PERMIT_PIN;
    config.stopLine.permitLevel = MOTORCONTROLCAN_STOP_PERMIT_LEVEL;
    config.stopLine.pulseHalfPeriodUs = MOTORCONTROLCAN_STOP_PULSE_HALF_US;
    config.stopLine.tripGapUs = MOTORCONTROLCAN_STOP_TRIP_GAP_US;
#ifdef MOTORCONTROLCAN_APPLICATION_IO_HEADER
    configureApplicationIo(config);
#endif
#endif
    return config;
}
} // namespace MotorControlCANExample
