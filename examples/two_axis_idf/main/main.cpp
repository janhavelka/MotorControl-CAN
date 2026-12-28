// SPDX-License-Identifier: MIT
#include "Application.h"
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

namespace {
bool availablePin(int pin) {
    return pin >= 0 && pin <= 48 && pin != 19 && pin != 20 && pin != 43 && pin != 44 &&
           (pin < 26 || pin > 37);
}

void command(const char* line, uint64_t now, uint32_t& next, uint32_t (&pending)[2]) {
    int tx = 0, rx = 0, rate = 0, first = 0, second = 0;
    char extra = 0;
    if (std::sscanf(line, " start-exclusive %d %d %d %d %d %c",
                    &tx, &rx, &rate, &first, &second, &extra) == 5) {
        E::T::TwaiConfig bus;
        bus.txPin = tx;
        bus.rxPin = rx;
        bus.bitrate = rate > 0 ? static_cast<uint32_t>(rate) : 0;
        bus.sdkTxQueueDepth = 1;
        bus.rxQueueDepth = 16;
        const bool ok = tx != rx && availablePin(tx) && availablePin(rx) && rate > 0 &&
                        rate <= 1000000 && first >= 1 && first <= 127 && second >= 1 && second <= 127 &&
                        twoAxisApplication.start(bus, uint8_t(first), uint8_t(second), true, now);
        std::puts(ok ? "controller started" : "controller start refused");
        return;
    }
    int selected = 0;
    if (std::sscanf(line, " mode %d %c", &selected, &extra) == 1 && selected >= 1 && selected <= 2 &&
        next != UINT32_MAX) {
        const unsigned slot = unsigned(selected - 1);
        const auto status = twoAxisApplication.request(slot, next, E::Op::READ_MODE, now + 1000000, now);
        if (status)
            pending[slot] = next++;
        else
            std::puts(status.msg);
        return;
    }
    std::puts("Commands: start-exclusive TX RX BITRATE NODE1 NODE2, mode AXIS");
}
} // namespace

extern "C" void app_main() {
    // All input is explicit. Never block the sole receive owner on the console.
    if (fcntl(STDIN_FILENO, F_SETFL, O_NONBLOCK) < 0) {
        std::puts("CAN inactive. Nonblocking console unavailable.");
        return;
    }
    std::puts("CAN inactive. Supply an exclusive fresh session before start-exclusive.");
    uint32_t next = 1, pending[2] = {};
    char line[80] = {};
    size_t used = 0;
    bool overflow = false;
    for (;;) {
        const uint64_t now = esp_timer_get_time();
        twoAxisApplication.turn(now);
        for (unsigned slot = 0; slot < 2; ++slot) {
            E::Result result;
            if (twoAxisApplication.take(slot, pending[slot], result)) {
                std::printf("axis %u request %lu mode %u outcome %u execution %u\n",
                            slot + 1, static_cast<unsigned long>(result.request), unsigned(result.mode),
                            unsigned(result.value.outcome), unsigned(result.value.execution));
                pending[slot] = 0;
            }
        }
        // Consume one character per turn. Reject an overlong line as a whole.
        char c;
        if (read(STDIN_FILENO, &c, 1) == 1) {
            if (c == '\n' || c == '\r') {
                line[used] = '\0';
                if (!overflow && used)
                    command(line, now, next, pending);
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
