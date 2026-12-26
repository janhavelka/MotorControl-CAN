/** @file ProbeConsoleText.h
 * @brief Internal complete-record formatter shared by console dispatch paths.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "ProbeConsole.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace MotorControlCANExample {
/** Internal candidate: a failed append never publishes a truncated record. */
struct ConsoleText {
    char bytes[ProbeConsole::RECORD_CAPACITY] = {};
    size_t used = 0;
    bool valid = true;
    void add(const char* format, ...) {
        if (!valid)
            return;
        va_list arguments;
        va_start(arguments, format);
        const int size = std::vsnprintf(bytes + used, sizeof bytes - used, format, arguments);
        va_end(arguments);
        if (size < 0 || static_cast<size_t>(size) >= sizeof bytes - used)
            valid = false;
        else
            used += static_cast<size_t>(size);
    }
    /** Optional local refusal for a prepared field. Retained terminal bodies always use JSON. */
    void readRefusal(bool json, const ReadRefusal& refusal);
    void string(const char* value) {
        if (!valid)
            return;
        if (!consoleJsonString(value, bytes + used, sizeof bytes - used))
            valid = false;
        else
            used += std::strlen(bytes + used);
    }
    void start(bool json, uint32_t id, const char* type, const char* command) {
        if (json) {
            add("{\"schema\":\"motorcontrolcan.console/"
                "1\",\"protocol\":3,\"profile\":\"lichuan_c\",\"type\":\"%s\",\"id\":%lu,"
                "\"command\":",
                type, static_cast<unsigned long>(id));
            string(command);
        } else
            add("%s: ", command);
    }
    void end(bool json) { add(json ? "}\n" : "\n"); }
    /** Append `,"message":` with a status message as a JSON string, or `null` for none or an empty one,
     * keeping `used` at or below `limit`. Text without room for all of it is cut before a whole
     * character or escape and ends in `...`; the field is left out when not even that fits, so the
     * record it belongs to still publishes. A byte above 127 prints as `?`. */
    void message(const char* value, size_t limit) {
        static const char none[] = ",\"message\":null", head[] = ",\"message\":\"", cut[] = "...";
        if (limit > sizeof bytes - 1)
            limit = sizeof bytes - 1;
        if (!valid || used > limit)
            return;
        const size_t room = limit - used;
        if (!value || !*value) {
            if (room >= sizeof none - 1)
                add("%s", none);
            return;
        }
        size_t whole = sizeof head; // The head and the closing quote.
        size_t length = 0;
        for (; value[length] && whole <= room; ++length)
            whole += escapedWidth(value[length]);
        const bool shortened = value[length] || whole > room;
        const size_t marker = shortened ? sizeof cut - 1 : 0;
        if (room < sizeof head + marker + 1)
            return;
        const size_t text = room - sizeof head - marker;
        add("%s", head);
        static const char hex[] = "0123456789abcdef";
        for (size_t n = 0, written = 0; value[n] && written + escapedWidth(value[n]) <= text; ++n) {
            const unsigned char c = static_cast<unsigned char>(value[n]);
            written += escapedWidth(value[n]);
            if (c < 32) {
                std::memcpy(bytes + used, "\\u00", 4);
                bytes[used + 4] = hex[c >> 4];
                bytes[used + 5] = hex[c & 15];
                used += 6;
                continue;
            }
            if (c == '"' || c == '\\')
                bytes[used++] = '\\';
            bytes[used++] = c > 127 ? '?' : static_cast<char>(c);
        }
        bytes[used] = 0;
        if (shortened)
            add("%s", cut);
        add("\"");
    }
    /** Bytes one message character takes in a JSON string. */
    static size_t escapedWidth(char value) {
        const unsigned char c = static_cast<unsigned char>(value);
        return c < 32 ? 6 : c == '"' || c == '\\' ? 2 : 1;
    }
    /** Start a new candidate in the same storage, as a fresh object would. */
    void reset() {
        used = 0;
        valid = true;
        bytes[0] = 0;
    }
};
/** Largest body a retained terminal may hold. Its record must fit the terminal envelope of the admitting
 * `request` and `command` and also any later `result` lookup, whose own request ID may reach UINT32_MAX.
 * The human forms are shorter than the JSON ones. Zero when the envelope itself does not fit. */
inline size_t terminalBodyLimit(uint32_t request, const char* command) {
    ConsoleText terminal, lookup;
    terminal.start(true, request, "terminal", command);
    terminal.end(true);
    lookup.start(true, UINT32_MAX, "reply", "result");
    lookup.end(true);
    const size_t envelope = terminal.used > lookup.used ? terminal.used : lookup.used;
    return terminal.valid && lookup.valid ? sizeof terminal.bytes - 1 - envelope : 0;
}
} // namespace MotorControlCANExample
