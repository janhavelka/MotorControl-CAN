// SPDX-License-Identifier: MIT
#include "EspStopLine.h"
#include "driver/gpio.h"

namespace MotorControlCANExample {
namespace {
using MotorControlCAN::Err;
using MotorControlCAN::Status;
Status failed(const char* message) {
    return Status(Err::INVALID_CONFIG, 0, message);
}
bool validPin(int gpio, bool output) {
    // The SDK capability macros shift by the pin number: bound it before evaluating them.
    return gpio >= 0 && gpio < GPIO_NUM_MAX &&
           (output ? GPIO_IS_VALID_OUTPUT_GPIO(gpio) : GPIO_IS_VALID_GPIO(gpio));
}
Status drive(int gpio, bool high) {
    if (!validPin(gpio, true))
        return failed("stop line output pin invalid");
    const gpio_num_t pin = static_cast<gpio_num_t>(gpio);
    // Latch first, then route the output, so the reset level is never driven.
    return gpio_set_level(pin, high ? 1u : 0u) == ESP_OK &&
                   gpio_set_direction(pin, GPIO_MODE_OUTPUT) == ESP_OK
               ? MotorControlCAN::Ok()
               : failed("stop line GPIO write refused");
}
Status writeRun(void* context, bool run) {
    const StopLineBoard& b = *static_cast<const StopLineBoard*>(context);
    return drive(b.runPin, run == (b.runLevel == 1));
}
Status writePulse(void* context, bool high) {
    return drive(static_cast<const StopLineBoard*>(context)->pulsePin, high);
}
Status readPermit(void* context, bool& permit) {
    const StopLineBoard& b = *static_cast<const StopLineBoard*>(context);
    if (!validPin(b.permitPin, false))
        return failed("stop line readback pin invalid");
    const gpio_num_t pin = static_cast<gpio_num_t>(b.permitPin);
    // Pull toward the stop level, so a broken readback wire never reads as permit.
    if (gpio_set_direction(pin, GPIO_MODE_INPUT) != ESP_OK ||
        gpio_set_pull_mode(pin, b.permitLevel == 1 ? GPIO_PULLDOWN_ONLY : GPIO_PULLUP_ONLY) != ESP_OK)
        return failed("stop line readback GPIO refused");
    permit = gpio_get_level(pin) == b.permitLevel;
    return MotorControlCAN::Ok();
}
bool level(int value) {
    return value == 0 || value == 1;
}
} // namespace
EspStopLine espStopLine(const StopLineBoard& board) noexcept {
    EspStopLine result;
    result.fitted = board.runPin >= 0;
    // Any invalid fitted fact leaves no hooks at all: never a line without its readback or with
    // the pulse on the RUN pin.
    const bool pulse = board.pulsePin >= 0, permit = board.permitPin >= 0;
    if (!result.fitted || !level(board.runLevel) || (pulse && board.pulsePin == board.runPin) ||
        (permit && (!level(board.permitLevel) || board.permitPin == board.runPin ||
                    board.permitPin == board.pulsePin)))
        return result;
    result.pins.context = const_cast<StopLineBoard*>(&board);
    result.pins.writeRun = writeRun;
    if (pulse)
        result.pins.writePulse = writePulse;
    if (permit)
        result.pins.readPermit = readPermit;
    result.config.pulseHalfPeriodUs = board.pulseHalfPeriodUs;
    result.config.tripGapUs = board.tripGapUs;
    return result;
}
} // namespace MotorControlCANExample
