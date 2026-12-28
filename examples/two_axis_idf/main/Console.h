// SPDX-License-Identifier: MIT
#pragma once
#include "Application.h"
#include <cstring>

namespace TwoAxisExample {
// The read-only entry is the sole source of application request IDs.
class Console {
  public:
    // A null response means an admitted read. Poll take() for its terminal result.
    const char* command(Application& app, const char* line, uint64_t now) {
        const char* text = line;
        spaces(text);
        unsigned tx, rx, rate, first, second, selected;
        if (std::strncmp(text, "start-exclusive", 15) == 0) {
            text += 15;
            if (!number(text, 48, tx) || !number(text, 48, rx) || !number(text, 1000000, rate) ||
                !number(text, 127, first) || !number(text, 127, second) || !end(text) ||
                tx == rx || !availablePin(tx) || !availablePin(rx) || !rate)
                return "controller start refused";
            T::TwaiConfig bus;
            bus.txPin = tx;
            bus.rxPin = rx;
            bus.bitrate = rate;
            bus.sdkTxQueueDepth = 1;
            bus.rxQueueDepth = 16;
            return app.start(bus, uint8_t(first), uint8_t(second), true, now)
                       ? "controller started" : "controller start refused";
        }
        if (std::strncmp(text, "mode", 4) == 0) {
            text += 4;
            if (number(text, 2, selected) && selected && end(text) &&
                next_ != UINT32_MAX && now <= UINT64_MAX - 1000000) {
                const unsigned slot = selected - 1;
                const auto status = app.request(slot, next_, Op::READ_MODE, now + 1000000, now);
                if (!status)
                    return status.msg;
                pending_[slot] = next_++;
                return nullptr;
            }
        }
        return "Commands: start-exclusive TX RX BITRATE NODE1 NODE2, mode AXIS";
    }

    bool take(Application& app, unsigned slot, Result& result) {
        if (slot >= 2 || !app.take(slot, pending_[slot], result))
            return false;
        pending_[slot] = 0;
        return true;
    }

  private:
    uint32_t next_ = 1, pending_[2] = {};

    static bool availablePin(unsigned pin) {
        return pin != 19 && pin != 20 && pin != 43 && pin != 44 && (pin < 26 || pin > 37);
    }
    static void spaces(const char*& p) {
        while (*p == ' ' || *p == '\t')
            ++p;
    }
    static bool end(const char*& p) {
        spaces(p);
        return !*p;
    }
    static bool number(const char*& p, unsigned limit, unsigned& value) {
        const char* separator = p;
        spaces(p);
        if (separator == p || *p < '0' || *p > '9')
            return false;
        value = 0;
        do {
            const unsigned digit = unsigned(*p++ - '0');
            if (value > limit / 10 || (value == limit / 10 && digit > limit % 10))
                return false;
            value = value * 10 + digit;
        } while (*p >= '0' && *p <= '9');
        return true;
    }
};
} // namespace TwoAxisExample
