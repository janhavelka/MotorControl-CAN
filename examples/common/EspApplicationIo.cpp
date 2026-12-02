// SPDX-License-Identifier: MIT
#include "EspApplicationIo.h"
#include "driver/gpio.h"

namespace MotorControlCANExample {
namespace {
bool valid(void*, int pin, bool output) {
    return pin >= 0 && pin < GPIO_NUM_MAX &&
           (output ? GPIO_IS_VALID_OUTPUT_GPIO(pin) : GPIO_IS_VALID_GPIO(pin));
}
bool configureInput(void*, int pin, bool openHigh) {
    const gpio_num_t gpio = static_cast<gpio_num_t>(pin);
    return gpio_set_direction(gpio, GPIO_MODE_INPUT) == ESP_OK &&
           gpio_set_pull_mode(gpio, openHigh ? GPIO_PULLUP_ONLY : GPIO_PULLDOWN_ONLY) == ESP_OK;
}
bool read(void*, int pin, bool& high) {
    high = gpio_get_level(static_cast<gpio_num_t>(pin)) != 0;
    return true;
}
bool write(void*, int pin, bool high) {
    const gpio_num_t gpio = static_cast<gpio_num_t>(pin);
    return gpio_set_level(gpio, high ? 1u : 0u) == ESP_OK &&
           gpio_set_direction(gpio, GPIO_MODE_OUTPUT) == ESP_OK;
}
} // namespace

AppIoHooks espApplicationIoHooks() noexcept {
    AppIoHooks hooks;
    hooks.valid = valid;
    hooks.configureInput = configureInput;
    hooks.read = read;
    hooks.write = write;
    return hooks;
}
} // namespace MotorControlCANExample
