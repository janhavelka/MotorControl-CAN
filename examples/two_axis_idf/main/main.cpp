// SPDX-License-Identifier: MIT
#include "Console.h"
#include <IdfTwaiDriver.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdio>

namespace E = TwoAxisExample;
extern "C" {
// Internal DRAM, stationary for the lifetime of the controller and callbacks.
E::T::IdfTwaiDriver twoAxisDriver;
E::Application twoAxisApplication(twoAxisDriver.driver(), E::Board());
}

extern "C" void app_main() {
    // All input is explicit. Never block the sole receive owner on the console.
    if (fcntl(STDIN_FILENO, F_SETFL, O_NONBLOCK) < 0) {
        std::puts("CAN inactive. Nonblocking console unavailable.");
        return;
    }
    std::puts("CAN inactive. Supply an exclusive fresh session before start-exclusive.");
    E::Console console;
    char line[80] = {};
    size_t used = 0;
    bool overflow = false;
    for (;;) {
        const uint64_t now = esp_timer_get_time();
        twoAxisApplication.turn(now);
        for (unsigned slot = 0; slot < 2; ++slot) {
            E::Result result;
            if (console.take(twoAxisApplication, slot, result)) {
                std::printf("axis %u request %lu mode %u outcome %u execution %u\n",
                            slot + 1, static_cast<unsigned long>(result.request), unsigned(result.mode),
                            unsigned(result.value.outcome), unsigned(result.value.execution));
            }
        }
        // Consume one character per turn. Reject an overlong line as a whole.
        char c;
        if (read(STDIN_FILENO, &c, 1) == 1) {
            if (c == '\n' || c == '\r') {
                line[used] = '\0';
                if (!overflow && used) {
                    if (const char* response = console.command(twoAxisApplication, line, now))
                        std::puts(response);
                }
                used = 0;
                overflow = false;
            } else if (used < sizeof(line) - 1 && c) {
                line[used++] = c;
            } else {
                overflow = true;
            }
        }
        vTaskDelay(1);
    }
}
