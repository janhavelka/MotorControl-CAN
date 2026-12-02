// SPDX-License-Identifier: MIT
#include "EspWatchdog.h"
#include "driver/gpio.h"

namespace MotorControlCANExample {
#if defined(MOTORCONTROLCAN_WATCHDOG_TRIALS) && MOTORCONTROLCAN_WATCHDOG_TRIALS
namespace {
MotorControlCAN::Status highImpedance(void* context) {
    const int gpio = static_cast<const StopLineBoard*>(context)->pulsePin;
    if (gpio >= 0 && gpio < GPIO_NUM_MAX && GPIO_IS_VALID_OUTPUT_GPIO(gpio)) {
        const gpio_num_t pin = static_cast<gpio_num_t>(gpio);
        if (gpio_set_pull_mode(pin, GPIO_FLOATING) == ESP_OK &&
            gpio_set_direction(pin, GPIO_MODE_DISABLE) == ESP_OK)
            return MotorControlCAN::Ok();
    }
    return MotorControlCAN::Status(MotorControlCAN::Err::INVALID_CONFIG, 0, "WDI high impedance refused");
}
void freeze(void*) {
    // The test takes place on the CAN owner, leaving the output latches unchanged.
    for (;;)
        asm volatile("nop");
}
} // namespace
#endif

WatchdogTrialHooks espWatchdogTrialHooks(const StopLineBoard& board) noexcept {
    WatchdogTrialHooks hooks;
#if defined(MOTORCONTROLCAN_WATCHDOG_TRIALS) && MOTORCONTROLCAN_WATCHDOG_TRIALS
    hooks.context = const_cast<StopLineBoard*>(&board);
    hooks.attended = true;
    hooks.highImpedance = highImpedance;
    hooks.freeze = freeze;
#else
    (void)board;
#endif
    return hooks;
}
} // namespace MotorControlCANExample
