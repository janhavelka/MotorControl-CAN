// SPDX-License-Identifier: MIT
// Console tests use the real application/owner and synthetic wire evidence only.
#include "FakeTransport.h"
#include "ProbeConsole.h"
#include "ProbeConsoleText.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace E = MotorControlCANExample;
namespace O = MotorControlCANOwner;
namespace {
unsigned checks = 0;
#define CHECK(condition)                                                                           \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(condition)) {                                                                        \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                   \
            std::abort();                                                                          \
        }                                                                                          \
    } while (false)
template <class T> struct Saved {
    unsigned char bytes[sizeof(T)];
    explicit Saved(const T& value) { std::memcpy(bytes, &value, sizeof value); }
    void unchanged(const T& value) const {
        const unsigned char* current = reinterpret_cast<const unsigned char*>(&value);
        for (size_t offset = 0; offset < sizeof value; ++offset) {
            if (bytes[offset] != current[offset]) {
                std::fprintf(
                    stderr, "Saved object changed: size=%zu offset=%zu old=%02x new=%02x\n",
                    sizeof value, offset, unsigned(bytes[offset]), unsigned(current[offset]));
                CHECK(false);
            }
        }
        CHECK(true);
    }
};
bool sameHostFacts(const E::HostInterfaceFacts& a, const E::HostInterfaceFacts& b) {
    return a.interfaceKnown == b.interfaceKnown && a.interfaceId == b.interfaceId &&
           a.bitrateKnown == b.bitrateKnown && a.bitrateBitsPerSecond == b.bitrateBitsPerSecond;
}
bool sameIoStats(const E::ProbeIoStats& a, const E::ProbeIoStats& b) {
    return a.inputDropped == b.inputDropped && a.outputRejected == b.outputRejected &&
           a.outputWritten == b.outputWritten && a.inputUsed == b.inputUsed &&
           a.outputUsed == b.outputUsed;
}
void valueCopiesComparePublicFields() {
    E::HostInterfaceFacts a, b;
    // Give independent object representations different fill bytes, then assign
    // every public field. Padding has no place in a returned value's contract.
    std::memset(static_cast<void*>(&a), 0x55, sizeof a);
    std::memset(static_cast<void*>(&b), 0xaa, sizeof b);
    a.interfaceKnown = b.interfaceKnown = true;
    a.interfaceId = b.interfaceId = 0;
    a.bitrateKnown = b.bitrateKnown = false;
    a.bitrateBitsPerSecond = b.bitrateBitsPerSecond = 250000;
    CHECK(sameHostFacts(a, b));
    b.interfaceKnown = false;
    CHECK(!sameHostFacts(a, b));
    b.interfaceKnown = true;
    b.interfaceId = 1;
    CHECK(!sameHostFacts(a, b));
    b.interfaceId = 0;
    b.bitrateKnown = true;
    CHECK(!sameHostFacts(a, b));
    b.bitrateKnown = false;
    b.bitrateBitsPerSecond = 500000;
    CHECK(!sameHostFacts(a, b));
    b.bitrateBitsPerSecond = 250000;
    CHECK(sameHostFacts(a, b));

    E::ProbeIoStats first, second;
    std::memset(static_cast<void*>(&first), 0x55, sizeof first);
    std::memset(static_cast<void*>(&second), 0xaa, sizeof second);
    first.inputDropped = second.inputDropped = 8;
    first.outputRejected = second.outputRejected = 2;
    first.outputWritten = second.outputWritten = 32;
    first.inputUsed = second.inputUsed = 64;
    first.outputUsed = second.outputUsed = 4;
    CHECK(sameIoStats(first, second));
    ++second.inputDropped;
    CHECK(!sameIoStats(first, second));
    --second.inputDropped;
    ++second.outputRejected;
    CHECK(!sameIoStats(first, second));
    --second.outputRejected;
    ++second.outputWritten;
    CHECK(!sameIoStats(first, second));
    --second.outputWritten;
    --second.inputUsed;
    CHECK(!sameIoStats(first, second));
    ++second.inputUsed;
    ++second.outputUsed;
    CHECK(!sameIoStats(first, second));
    --second.outputUsed;
    CHECK(sameIoStats(first, second));
}
struct Bytes {
    std::string input, output;
    size_t inputRead = 0;
    bool blocked = false;
    unsigned writes = 0;
    static bool read(void* context, uint8_t& value) {
        Bytes& bytes = *static_cast<Bytes*>(context);
        if (bytes.inputRead == bytes.input.size())
            return false;
        value = static_cast<uint8_t>(bytes.input[bytes.inputRead++]);
        return true;
    }
    static bool write(void* context, uint8_t value) {
        Bytes& bytes = *static_cast<Bytes*>(context);
        ++bytes.writes;
        if (bytes.blocked)
            return false;
        bytes.output += static_cast<char>(value);
        return true;
    }
    E::ProbeCallbacks callbacks() {
        E::ProbeCallbacks result;
        result.context = this;
        result.readByte = read;
        result.writeByte = write;
        return result;
    }
};
struct Wire {
    E::FakeTransport fake;
    unsigned begins = 0, polls = 0;
    bool beginAccepted = true;
    O::RecoveryProgress recovery = O::RecoveryProgress::PENDING;
    explicit Wire(E::FakeTransport::Mode mode) : fake(mode) {}
    static bool receive(void* context, O::ReceivedFrame& output) {
        E::FakeTransport& f = static_cast<Wire*>(context)->fake;
        return f.callbacks().receive(&f, output);
    }
    static bool transmit(void* context, const M::Frame& frame, O::TransportTxId id,
                         uint32_t epoch) {
        E::FakeTransport& f = static_cast<Wire*>(context)->fake;
        return f.callbacks().transmit(&f, frame, id, epoch);
    }
    static bool report(void* context, O::TxReport& output) {
        E::FakeTransport& f = static_cast<Wire*>(context)->fake;
        return f.callbacks().takeTxReport(&f, output);
    }
    static void observe(void* context, const O::ReceivedFrame& input, uint64_t now) {
        E::FakeTransport& f = static_cast<Wire*>(context)->fake;
        f.callbacks().observe(&f, input, now);
    }
    static bool begin(void* context, uint32_t) {
        Wire& wire = *static_cast<Wire*>(context);
        ++wire.begins;
        return wire.beginAccepted;
    }
    static O::RecoveryProgress poll(void* context, uint32_t) {
        Wire& wire = *static_cast<Wire*>(context);
        ++wire.polls;
        return wire.recovery;
    }
    O::Transport callbacks() {
        O::Transport result;
        result.context = this;
        result.receive = receive;
        result.transmit = transmit;
        result.takeTxReport = report;
        result.observe = observe;
        result.beginRecovery = begin;
        result.pollRecovery = poll;
        return result;
    }
};
L::ReadOptions options() {
    L::ReadOptions value;
    value.responseTimeoutUs = 20;
    return value;
}
struct Rig {
    C::SdoClient services;
    Wire wire;
    Bytes bytes;
    E::ProbePlatform platform;
    O::CanBusOwner owner;
    E::ProbeApp app;
    E::ProbeConsole console;
    uint64_t now = 0;
    explicit Rig(E::FakeTransport::Mode mode = E::FakeTransport::Mode::SUCCESS, uint32_t lastIssued = 0)
        : wire(mode), platform(bytes.callbacks()), owner(services, wire.callbacks(), 127, lastIssued),
          app(owner, platform), console(app, owner, platform) {
        const L::ReadTarget target = E::FakeTransport::target();
        // Explicit synthetic fixture premises; no real drive evidence is implied.
        CHECK(services.configure(0, target.channel, true, true));
        C::NetworkRoute network;
        network.binding = target.channel.binding;
        network.generation = target.nodeGeneration;
        network.heartbeatId = 0x705;
        network.emcyId = 0x85;
        CHECK(services.configureNetwork(0, network, C::NetworkObserver(), 0));
    }
    void feed(const std::string& text) {
        for (size_t i = 0; i < text.size(); ++i)
            console.feed(static_cast<uint8_t>(text[i]), now);
    }
    void line(const std::string& text) { feed(text + "\n"); }
    void turn() {
        ++now;
        CHECK(wire.fake.setTime(now));
        CHECK(app.service(now));
        console.service(now);
    }
    void drain(unsigned turns = 1000) {
        for (unsigned i = 0; i < turns; ++i)
            turn();
    }
    std::string command(const std::string& text, unsigned turns = 1000) {
        const size_t start = bytes.output.size();
        line(text);
        drain(turns);
        return bytes.output.substr(start);
    }
    void finishRead() {
        for (unsigned i = 0; i < 150 && app.readContext().state == M::ReadState::ACTIVE; ++i) {
            turn();
            if (owner.result(app.pendingRequest()))
                CHECK(app.advanceRead(now));
        }
        CHECK(app.readContext().state != M::ReadState::ACTIVE);
        drain();
    }
};
void wholeLineParser() {
    E::ConsoleLine line;
    CHECK(E::parseConsoleLine("\t @4294967295  status \t", 23, line));
    CHECK(line.json && line.id == UINT32_MAX && line.count == 1);
    CHECK(!std::strcmp(line.token(0), "status") && !std::strcmp(line.token(1), ""));
    char input[] = "@17 prepare 9007199254740993 steps native";
    CHECK(E::parseConsoleLine(input, sizeof input - 1, line));
    std::memset(input, 'x', sizeof input - 1);
    CHECK(!std::strcmp(line.token(1), "9007199254740993"));
    const Saved<E::ConsoleLine> saved(line);
    const char* invalid[] = {
        "",   " ",        "\t",       "@0 status", "@-1 status", "@+1 status", "@4294967296 status",
        "@1", "@ status", "status\r", "status\n",  "status\x7f", "status\x01", "status\x80"};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        CHECK(!E::parseConsoleLine(invalid[i], std::strlen(invalid[i]), line));
        saved.unchanged(line);
    }
    const char nul[] = {'s', 't', 'a', 't', 'u', 's', 0, 'x'};
    CHECK(!E::parseConsoleLine(nul, sizeof nul, line));
    saved.unchanged(line);
    CHECK(!E::parseConsoleLine(nullptr, 1, line));
    saved.unchanged(line);
    std::string maximum(E::CONSOLE_LINE_CAPACITY - 1, 'x');
    CHECK(E::parseConsoleLine(maximum.data(), maximum.size(), line));
    CHECK(line.count == 1 && std::strlen(line.token(0)) == E::CONSOLE_LINE_CAPACITY - 1);
    maximum += 'x';
    const Saved<E::ConsoleLine> boundary(line);
    CHECK(!E::parseConsoleLine(maximum.data(), maximum.size(), line));
    boundary.unchanged(line);
    std::string tokens = "@1";
    for (unsigned i = 0; i < E::ProbeConsole::TOKEN_CAPACITY; ++i)
        tokens += " x";
    CHECK(E::parseConsoleLine(tokens.data(), tokens.size(), line));
    CHECK(line.count == E::ProbeConsole::TOKEN_CAPACITY && line.json && line.id == 1);
    const Saved<E::ConsoleLine> full(line);
    tokens += " x";
    CHECK(!E::parseConsoleLine(tokens.data(), tokens.size(), line));
    full.unchanged(line);
}
void escapedStrings() {
    char text[100] = "sentinel";
    CHECK(E::consoleJsonString("a\"\\\n\r\t", text, sizeof text));
    CHECK(!std::strcmp(text, "\"a\\\"\\\\\\u000a\\u000d\\u0009\""));
    CHECK(E::consoleJsonString("", text, 3) && !std::strcmp(text, "\"\""));
    const Saved<decltype(text)> saved(text);
    CHECK(!E::consoleJsonString("", text, 2));
    saved.unchanged(text);
    CHECK(!E::consoleJsonString(nullptr, text, sizeof text));
    saved.unchanged(text);
    CHECK(!E::consoleJsonString("x", nullptr, sizeof text));
    CHECK(!E::consoleJsonString("x", text, 0));
    saved.unchanged(text);
    CHECK(E::consoleJsonString("\x01", text, sizeof text));
    CHECK(!std::strcmp(text, "\"\\u0001\""));
}
void contains(const std::string& output, const char* expected) {
    if (output.find(expected) == std::string::npos)
        std::fprintf(stderr, "Expected [%s] in output:\n%s\n", expected, output.c_str());
    CHECK(output.find(expected) != std::string::npos);
}
// A strict JSON reader that accepts exactly one value per call: enough to show that a console line parses.
struct JsonReader {
    const std::string& text;
    size_t at = 0;
    explicit JsonReader(const std::string& value) : text(value) {}
    void space() {
        while (at < text.size() && (text[at] == ' ' || text[at] == '\t' || text[at] == '\r' || text[at] == '\n'))
            ++at;
    }
    bool literal(const char* word) {
        const size_t size = std::strlen(word);
        if (text.compare(at, size, word) != 0)
            return false;
        at += size;
        return true;
    }
    bool string() {
        if (at >= text.size() || text[at++] != '"')
            return false;
        while (at < text.size()) {
            const unsigned char c = static_cast<unsigned char>(text[at++]);
            if (c == '"')
                return true;
            if (c < 32)
                return false;
            if (c == '\\') {
                if (at >= text.size())
                    return false;
                const char e = text[at++];
                if (e == 'u') {
                    for (int n = 0; n < 4; ++n)
                        if (at >= text.size() || !std::isxdigit(static_cast<unsigned char>(text[at++])))
                            return false;
                } else if (!std::strchr("\"\\/bfnrt", e) || !e)
                    return false;
            }
        }
        return false;
    }
    bool digits() {
        const size_t start = at;
        while (at < text.size() && std::isdigit(static_cast<unsigned char>(text[at])))
            ++at;
        return at > start;
    }
    bool number() {
        if (at < text.size() && text[at] == '-')
            ++at;
        if (at < text.size() && text[at] == '0')
            ++at;
        else if (!digits())
            return false;
        if (at < text.size() && text[at] == '.' && (++at, !digits()))
            return false;
        if (at < text.size() && (text[at] == 'e' || text[at] == 'E')) {
            ++at;
            if (at < text.size() && (text[at] == '+' || text[at] == '-'))
                ++at;
            if (!digits())
                return false;
        }
        return true;
    }
    bool value() {
        space();
        if (at >= text.size())
            return false;
        const char c = text[at];
        if (c == '{' || c == '[') {
            const char close = c == '{' ? '}' : ']';
            ++at;
            space();
            if (at < text.size() && text[at] == close)
                return ++at, true;
            for (;;) {
                if (c == '{') {
                    space();
                    if (!string())
                        return false;
                    space();
                    if (at >= text.size() || text[at++] != ':')
                        return false;
                }
                if (!value())
                    return false;
                space();
                if (at >= text.size())
                    return false;
                if (text[at] == close)
                    return ++at, true;
                if (text[at++] != ',')
                    return false;
            }
        }
        if (c == '"')
            return string();
        if (c == 't')
            return literal("true");
        if (c == 'f')
            return literal("false");
        if (c == 'n')
            return literal("null");
        return number();
    }
};
// One JSON object and its newline, nothing else.
void jsonLine(const std::string& output) {
    JsonReader reader(output);
    const bool object = !output.empty() && output[0] == '{';
    const bool parsed = object && reader.value() && reader.at + 1 == output.size() && output.back() == '\n';
    if (!parsed)
        std::fprintf(stderr, "Not one JSON line (stopped at %zu):\n%s\n", reader.at, output.c_str());
    CHECK(parsed);
}
void reply(const std::string& output, bool ok) {
    contains(output, "\"schema\":\"motorcontrolcan.console/1\"");
    contains(output, "\"protocol\":3");
    contains(output, "\"profile\":\"lichuan_c\"");
    contains(output, ok ? "\"ok\":true" : "\"ok\":false");
    CHECK(!output.empty() && output.back() == '\n');
}
void passiveRoutesAndGrammar() {
    Rig rig;
    const char* passive[] = {"version",
                             "profile list",
                             "caps",
                             "config",
                             "status",
                             "health",
                             "stats",
                             "drv",
                             "memory",
                             "result",
                             "stats reset",
                             "axis config",
                             "wiring",
                             "wiring di0 unknown",
                             "wiring di6 unconnected",
                             "wiring do0 connected",
                             "wiring do2 unknown"};
    for (size_t i = 0; i < sizeof passive / sizeof passive[0]; ++i)
        reply(rig.command(std::string("@10 ") + passive[i], 2000), true); // caps lists every row.
    CHECK(!rig.wire.fake.transmitCalls());
    const E::HostInterfaceFacts before = rig.app.hostInterfaceFacts();
    const char* invalid[] = {"reset",
                             "ping",
                             "ver",
                             "?",
                             "health check",
                             "help advanced",
                             "profile ess_rs",
                             "profile ess_rs enable",
                             "stop direct",
                             "motor stop",
                             "motor",
                             "version junk",
                             "profile",
                             "profile list junk",
                             "caps junk",
                             "config junk",
                             "status junk",
                             "drv junk",
                             "memory junk",
                             "stats clear",
                             "stats reset junk",
                             "result 0",
                             "result -1",
                             "result 1x",
                             "result 4294967296",
                             "result 1 extra",
                             "release",
                             "release 0",
                             "release 1 extra",
                             "cancel 0",
                             "cancel -1",
                             "cancel 1 extra",
                             "recover extra",
                             "wiring di7 connected",
                             "wiring do3 connected",
                             "wiring di0",
                             "wiring di0 enabled",
                             "wiring di0 connected extra",
                             "axis",
                             "axis config set",
                             "axis config set command",
                             "axis config set invalid 1",
                             "axis config set command 1 junk",
                             "axis origin",
                             "axis origin 1x",
                             "axis origin 1/2",
                             "prepare",
                             "prepare absolute",
                             "prepare absolute 1 steps",
                             "prepare absolute 1 steps bad",
                             "prepare absolute 1e2 steps native",
                             "prepare absolute 1/0 steps native",
                             "prepare absolute 9223372036854775808 steps native",
                             "prepare absolute 1 steps native bad",
                             "prepare absolute 1 steps native exact 0 extra extra",
                             "prepare relative 1 steps native",
                             "prepare relative 1 steps native bad",
                             "prepare angle 1 turn motor shortest",
                             "prepare angle 1 turn motor bad reject",
                             "prepare angle 1 turn motor shortest bad"};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i)
        reply(rig.command(std::string("@11 ") + invalid[i]), false);
    CHECK(!rig.wire.fake.transmitCalls());
    // An invalid complete mutation cannot publish any prefix of its candidate.
    E::HostWiringUse wiring;
    CHECK(rig.app.hostWiring(0, wiring) && wiring == E::HostWiringUse::UNKNOWN);
    const E::HostInterfaceFacts after = rig.app.hostInterfaceFacts();
    CHECK(sameHostFacts(before, after));
}
void inventoryAndHelp() {
    Rig rig;
    const std::string help = rig.command("@20 help", 3000); // The listings grow with the command table.
    const std::string caps = rig.command("@21 caps", 3000);
    size_t count = 0;
    const E::ConsoleCommand* commands = E::consoleCommands(count);
    CHECK(commands && count > 10);
    for (size_t i = 0; i < count; ++i) {
        const E::ConsoleCommand& command = commands[i];
        CHECK(command.name && command.grammar && command.api && command.capability && command.help);
        contains(caps, (std::string("\"command\":\"") + command.name + "\"").c_str());
        if (command.gate) {
            CHECK(command.owner > 40);
            contains(caps, command.gate);
            CHECK(help.find(std::string("\"command\":\"") + command.name + "\"") ==
                  std::string::npos);
            reply(rig.command(std::string("@22 ") + command.name), false);
        } else {
            contains(help, command.grammar);
            reply(rig.command(std::string("@23 help ") + command.name), true);
            // Every canonical grammar and its explanation must fit one bounded help record,
            // including the longest valid request identity. Long multi-route help once overflowed.
            const std::string widest = rig.command(std::string("@4294967295 help ") + command.name);
            reply(widest, true);
            contains(widest, command.grammar);
            CHECK(widest.size() < E::ProbeConsole::RECORD_CAPACITY);
        }
    }
    CHECK(!rig.wire.fake.transmitCalls());
}
void exactLocalTargets() {
    Rig rig;
    reply(rig.command("@30 axis config set command 1"), true);
    const char* settings[] = {"gear 1",
                              "fullsteps 200",
                              "lead 5/2",
                              "encoder-id 7",
                              "encoder-scale 1000",
                              "encoder-basis motor",
                              "encoder-polarity -1",
                              "polarity 1",
                              "native-limits -9223372036854775808 9223372036854775807",
                              "relative-bases 7",
                              "soft-limits -100 100",
                              "fullsteps none",
                              "lead none",
                              "encoder-scale none",
                              "soft-limits none"};
    for (size_t i = 0; i < sizeof settings / sizeof settings[0]; ++i)
        reply(rig.command(std::string("@31 axis config set ") + settings[i]), true);
    const M::AxisConfig* config = rig.app.axisConfig();
    CHECK(config && config->nativeMaximum == INT64_MAX && config->nativeMinimum == INT64_MIN);
    const std::string exact = rig.command("@32 prepare absolute 9007199254740993 steps native");
    reply(exact, true);
    contains(exact, "9007199254740993");
    contains(exact, "\"9007199254740993\"");
    const Saved<M::AxisConfig> old(*config);
    const char* invalid[] = {"command 0",
                             "command -1",
                             "gear 0",
                             "lead -1",
                             "polarity 0",
                             "encoder-polarity 2",
                             "encoder-id 4294967296",
                             "encoder-basis invalid",
                             "native-limits 2 1",
                             "native-limits 1/2 9",
                             "relative-bases 8"};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        reply(rig.command(std::string("@33 axis config set ") + invalid[i]), false);
        old.unchanged(*rig.app.axisConfig());
    }
    reply(rig.command("@34 axis origin 0"), false); // No stationary witness is fabricated.
    M::AxisReference reference;
    reference.binding = config->binding;
    reference.referenceGeneration = config->referenceGeneration;
    reference.idle = reference.stationary = reference.nativeKnown = true;
    reference.source = M::ScaleSource::QUALIFIED;
    reference.observedUs = reference.nowUs = rig.now;
    CHECK(rig.app.setHostAxisReference(reference));
    reply(rig.command("@35 axis origin 0"), true);
    reply(rig.command("@36 prepare relative 3/2 steps native actual nearest 1/2"), true);
    reply(rig.command("@37 prepare absolute 1 turn motor exact"), true);
    reply(rig.command("@38 prepare angle 90 deg motor shortest reject nearest 1/2"), true);
    const std::string approximate =
        rig.command("@39 prepare absolute 1 rad motor nearest 1 1/1000");
    reply(approximate, true);
    contains(approximate, "\"exact_arithmetic\":false");
    contains(approximate, "\"error_numerator\":null");
    contains(approximate, "\"error_denominator\":null");
    contains(approximate, "\"error_negative\":null");
    reply(rig.command("@40 prepare absolute 1 rad motor nearest 1"), false);
    CHECK(!rig.wire.fake.transmitCalls());
}
void roundingAndBinaryPreviews() {
    Rig integers;
    reply(integers.command("@41 axis config set command 1"), true);
    const char* request[] = {"3/2 steps native zero 1",  "-3/2 steps native zero 1",
                             "3/2 steps native floor 1", "-3/2 steps native floor 1",
                             "3/2 steps native ceil 1",  "-3/2 steps native ceil 1"};
    const char* expected[] = {"1", "-1", "1", "-2", "2", "-1"};
    for (size_t i = 0; i < sizeof request / sizeof request[0]; ++i) {
        const std::string output =
            integers.command(std::string("@42 prepare absolute ") + request[i]);
        reply(output, true);
        contains(output, (std::string("\"effective_native\":\"") + expected[i] + "\"").c_str());
    }
    Rig binary;
    M::AxisConfig config;
    config.binding.logicalAxisId = 99;
    config.binding.endpoint.protocol = M::Protocol::PROPRIETARY;
    config.binding.endpoint.profile = 99;
    config.binding.bindingGeneration = config.binding.configurationGeneration = 1;
    config.positionRepresentation = M::NativeRepresentation::BINARY32;
    CHECK(binary.app.establishHostAxis(config));
    const std::string output = binary.command("@43 prepare absolute 1/2 steps native");
    reply(output, true);
    contains(output, "\"effective_native\":null");
    contains(output, "\"effective_float\":0.5");
    contains(output, "\"error_numerator\":null");
    contains(output, "\"error_denominator\":null");
    contains(output, "\"error_negative\":null");
    const std::string human = binary.command("prepare absolute 1/2 steps native");
    contains(human, "binary32=0.5");
    CHECK(human.find("native=0") == std::string::npos);
    CHECK(!integers.wire.fake.transmitCalls() && !binary.wire.fake.transmitCalls());
}
void inputLossLatchPreservesBuffersAndCounters() {
    Bytes bytes;
    bytes.input = std::string(64, 'a') + std::string(8, 'b');
    bytes.blocked = true;
    E::ProbePlatform platform(bytes.callbacks());
    const uint8_t retained[] = {'k', 'e', 'p', 't'};
    CHECK(platform.writeOutput(retained, sizeof retained));
    CHECK(!platform.takeInputLoss());
    for (unsigned i = 0; i < 9; ++i)
        platform.service();
    CHECK(platform.stats().inputUsed == 64 && platform.stats().inputDropped == 8);
    const E::ProbeIoStats first = platform.stats();
    CHECK(platform.takeInputLoss());
    CHECK(!platform.takeInputLoss());
    const E::ProbeIoStats firstConsumed = platform.stats();
    CHECK(sameIoStats(first, firstConsumed));
    // Consuming the latch preserves the full FIFO and cumulative counters.
    // A later dropped span must publish another independent loss interval.
    bytes.input += std::string(8, 'c');
    platform.service();
    CHECK(platform.stats().inputUsed == 64 && platform.stats().inputDropped == 16);
    const E::ProbeIoStats second = platform.stats();
    CHECK(platform.takeInputLoss());
    CHECK(!platform.takeInputLoss());
    const E::ProbeIoStats secondConsumed = platform.stats();
    CHECK(sameIoStats(second, secondConsumed));
    for (unsigned i = 0; i < 64; ++i) {
        uint8_t byte = 0;
        CHECK(platform.takeInput(byte) && byte == 'a');
    }
    bytes.input += std::string(8, 'd');
    platform.service();
    CHECK(!platform.takeInputLoss() && platform.stats().inputDropped == 16);
    for (unsigned i = 0; i < 8; ++i) {
        uint8_t byte = 0;
        CHECK(platform.takeInput(byte) && byte == 'd');
    }
    CHECK(platform.stats().outputUsed == sizeof retained);
    bytes.blocked = false;
    platform.service();
    CHECK(bytes.output == "kept");
}
void damagedLinesNeverDispatch() {
    Rig rig;
    std::string overlong = "wiring di0 connected";
    overlong.append(E::CONSOLE_LINE_CAPACITY, ' ');
    rig.line(overlong);
    rig.line(std::string("wiring di0 connected\0", 21));
    rig.line("wiring di0 connected\x01");
    std::string tokens = "wiring di0 connected";
    for (unsigned i = 0; i < E::ProbeConsole::TOKEN_CAPACITY; ++i)
        tokens += " x";
    rig.line(tokens);
    rig.drain();
    E::HostWiringUse use;
    CHECK(rig.app.hostWiring(0, use) && use == E::HostWiringUse::UNKNOWN);
    CHECK(rig.console.stats().invalid >= 4 && !rig.wire.fake.transmitCalls());
    rig.feed("@50 version\r\n");
    rig.drain();
    contains(rig.bytes.output, "\"id\":50");
    Rig overflow;
    overflow.bytes.input = "wiring di0 connected" + std::string(200, ' ');
    // Deliberately starve console ingress while ordinary owner/platform service
    // fills the finite input queue. Its dropped suffix cannot become a command.
    for (unsigned i = 0; i < 20; ++i) {
        ++overflow.now;
        CHECK(overflow.wire.fake.setTime(overflow.now));
        CHECK(overflow.app.service(overflow.now));
    }
    CHECK(overflow.platform.stats().inputDropped > 0);
    overflow.drain();
    overflow.feed("\n");
    overflow.drain();
    CHECK(overflow.console.stats().inputLost > 0);
    CHECK(overflow.app.hostWiring(0, use) && use == E::HostWiringUse::UNKNOWN);
    Rig earlierLine;
    const std::string damaged = "axis config set command 1";
    const std::string prefix = "version\n";
    for (unsigned interval = 0; interval < 2; ++interval) {
        earlierLine.bytes.input +=
            prefix + std::string(64 - prefix.size() - damaged.size(), ' ') + damaged + "00000000";
        for (unsigned i = 0; i < 9; ++i) {
            ++earlierLine.now;
            CHECK(earlierLine.wire.fake.setTime(earlierLine.now));
            CHECK(earlierLine.app.service(earlierLine.now));
        }
        CHECK(earlierLine.platform.stats().inputUsed == 64 &&
              earlierLine.platform.stats().inputDropped == 8 * (interval + 1));
        earlierLine.bytes.input += '\n';
        earlierLine.console.service(earlierLine.now);
        earlierLine.drain();
        // The earlier intact newline precedes the loss. It cannot qualify a later
        // truncated numeric mutation: intended 100000000 must never become 1.
        CHECK(!earlierLine.app.axisConfig());
        CHECK(earlierLine.console.stats().inputLost == interval + 1);
        CHECK(!earlierLine.wire.fake.transmitCalls());
    }
}
void retainedReadCorrelation(E::FakeTransport::Mode mode) {
    Rig rig(mode);
    CHECK(rig.app.select(E::FakeTransport::target()));
    CHECK(!rig.console.trackRead(60, true, 700));
    CHECK(rig.app.requestProbe(0, 100000, options()));
    CHECK(rig.console.trackRead(60, true, 700));
    CHECK(!rig.console.trackRead(60, true, 701));
    CHECK(!rig.console.trackRead(61, true, 700));
    CHECK(!rig.console.trackRead(61, true, 701)); // Same underlying app work cannot be aliased.
    reply(rig.command("@61 result 999"), false);
    reply(rig.command("@62 release 700"), false); // A pending result is not releasable.
    const std::string pending = rig.command("@63 result 700");
    contains(pending, "pending");
    // Owner service may retain wire completion, but only explicit app advancement can
    // settle the typed read and permit a console terminal.
    CHECK(rig.app.readContext().state == M::ReadState::ACTIVE);
    CHECK(rig.owner.result(rig.app.pendingRequest()));
    CHECK(rig.bytes.output.find("\"type\":\"terminal\"") == std::string::npos);
    rig.command("version"); // Human output cannot change the admitted JSON mode.
    rig.finishRead();
    contains(rig.bytes.output, "\"type\":\"terminal\"");
    contains(rig.bytes.output, "\"id\":60");
    contains(rig.bytes.output, "\"command_id\":60");
    contains(rig.bytes.output, "\"operation_id\":700");
    const std::string retained = rig.command("@64 result 700");
    CHECK(retained.find("\"admission\":") == std::string::npos);
    contains(retained, "\"id\":64");
    contains(retained, "\"command_id\":60");
    contains(retained, "\"operation_id\":700");
    O::EvidenceClass evidenceClass = O::EvidenceClass::LOCAL_END;
    CHECK(rig.app.readEvidence(evidenceClass));
    if (mode == E::FakeTransport::Mode::ABORT) {
        CHECK(rig.app.readContext().state == M::ReadState::FAILED);
        CHECK(rig.app.readContext().evidence.abortCode == 0xfedcba98u);
        contains(retained, "4275878552");
        contains(retained, "PROTOCOL_REJECTED");
        // A server abort is an answer with an error (guide rule C3): present, not a miss.
        CHECK(evidenceClass == O::EvidenceClass::ANSWERED_WITH_ERROR);
        contains(retained, "\"evidence\":\"E\"");
    } else if (mode == E::FakeTransport::Mode::SILENT) {
        CHECK(rig.app.readContext().state == M::ReadState::FAILED);
        contains(retained, "\"uncertain\":true");
        CHECK(evidenceClass == O::EvidenceClass::NO_ANSWER);
        contains(retained, "\"evidence\":\"N\"");
    } else {
        CHECK(rig.app.readContext().state == M::ReadState::SUCCEEDED);
        contains(retained, "SUCCESS");
        CHECK(evidenceClass == O::EvidenceClass::ANSWERED);
        contains(retained, "\"evidence\":\"A\"");
    }
    // Prompt 55, default reuse policy: the silent probe's cleanup abort, then the owner's one marker
    // read, 1018:01 as 1000:00 is retained, which times out with its own abort. The marker is an
    // upload, so this fixture's passive traffic (one EMCY per upload) comes with it.
    const bool silent = mode == E::FakeTransport::Mode::SILENT;
    rig.drain();
    const unsigned uploads = silent ? 2u : 1u;
    CHECK(rig.wire.fake.clientAborts() == (silent ? 2u : 0u) && rig.owner.stats().markers == (silent ? 1u : 0u));
    CHECK(!silent || rig.wire.fake.lastUpload() == 0x101801u);
    CHECK(rig.services.node(0)->heartbeat.present && rig.services.node(0)->emcyCount == uploads);
    CHECK(rig.wire.fake.transmitted() == uploads && rig.wire.fake.observed() >= 3);
    const Saved<L::ReadContext> evidence(rig.app.readContext());
    reply(rig.command("@68 stats reset"), true);
    evidence.unchanged(rig.app.readContext());
    CHECK(rig.wire.fake.transmitted() == uploads); // Counters reset cannot replay a request.
    reply(rig.command("@65 release 701"), false);
    reply(rig.command("@66 release 700"), true);
    reply(rig.command("@67 result 700"), false);
    CHECK(rig.app.readContext().state == M::ReadState::EMPTY);
}
// Prompt 61, decision 5: `bitrate reopen`. 50 kbit/s, an unsupported value, a missing source and retained work
// are refused before anything is selected or opened; an accepted reopen selects the bitrate, then the owner's
// recovery runs as a new transport epoch, after which the old node epoch no longer matches.
struct BitrateSource {
    unsigned calls = 0;
    uint32_t bitrate = 250000;
    static bool select(void* context, uint32_t bits, uint32_t& previous) {
        BitrateSource& s = *static_cast<BitrateSource*>(context);
        ++s.calls;
        previous = s.bitrate;
        s.bitrate = bits;
        return true;
    }
    E::ConsoleBitrateSource source() {
        E::ConsoleBitrateSource value;
        value.context = this;
        value.select = select;
        return value;
    }
};
void bitrateReopen() {
    CHECK(E::checkHostBitrate(50000) == E::HostBitrateCheck::FIFTY_KBIT &&
          E::checkHostBitrate(300000) == E::HostBitrateCheck::UNSUPPORTED &&
          E::checkHostBitrate(1000000) == E::HostBitrateCheck::SUPPORTED);
    Rig rig;
    contains(rig.command("@80 bitrate reopen 500000"), "\"error\":\"bitrate_reopen_unavailable\"");
    BitrateSource source;
    CHECK(rig.console.attachBitrate(source.source()));
    contains(rig.command("@81 bitrate reopen 50000"), "\"error\":\"bitrate_50k_has_no_dip_setting\"");
    contains(rig.command("@82 bitrate reopen 300000"), "\"error\":\"bitrate_125k_250k_500k_or_1m_required\"");
    contains(rig.command("@83 bitrate reopen"), "\"error\":\"bitrate_reopen_bits_per_second_required\"");
    CHECK(source.calls == 0 && rig.wire.begins == 0);
    // Retained work refuses it: here a retained recovery result.
    reply(rig.command("@84 recover"), true);
    rig.wire.recovery = O::RecoveryProgress::RETIRED;
    rig.drain();
    contains(rig.command("@85 bitrate reopen 500000"), "\"error\":\"bitrate_reopen_refused_while_work_is_retained\"");
    CHECK(source.calls == 0 && rig.wire.begins == 1);
    reply(rig.command("@86 release 1"), true);
    // The node epoch current after that recovery: the reopen must advance it again.
    L::ReadTarget old = E::FakeTransport::target();
    uint32_t sessions = 0;
    CHECK(rig.owner.nodeEpochs(old.channel.binding, old.nodeGeneration, sessions));
    const uint32_t epoch = rig.owner.controllerEpoch();
    rig.wire.recovery = O::RecoveryProgress::PENDING; // Held until this test retires it.
    const std::string admitted = rig.command("@87 bitrate reopen 500000");
    reply(admitted, true);
    contains(admitted, "\"result\":\"accepted\"");
    CHECK(source.calls == 1 && source.bitrate == 500000 && rig.wire.begins == 2 && rig.owner.recoveryActive());
    rig.wire.recovery = O::RecoveryProgress::RETIRED;
    rig.drain();
    contains(rig.bytes.output, "\"command\":\"bitrate\"");
    contains(rig.bytes.output, "\"outcome\":\"RETIRED\"");
    CHECK(rig.owner.controllerEpoch() > epoch && !rig.owner.matchesChannel(old.channel, old.nodeGeneration));
    CHECK(!rig.wire.fake.transmitCalls());
}
void recoverCorrelationAndCapacity() {
    Rig rig;
    const std::string admitted = rig.command("@70 recover");
    reply(admitted, true);
    contains(admitted, "\"result\":\"accepted\"");
    contains(admitted, "\"operation_id\":1");
    CHECK(rig.wire.begins == 1 && rig.owner.recoveryActive());
    reply(rig.command("@70 version"), false); // Original request is reserved until release.
    const std::string pending = rig.command("@71 result 1");
    contains(pending, "\"result\":\"pending\"");
    rig.command("version");
    rig.wire.recovery = O::RecoveryProgress::RETIRED;
    rig.drain();
    contains(rig.bytes.output, "\"id\":70");
    contains(rig.bytes.output, "\"command_id\":70");
    contains(rig.bytes.output, "\"outcome\":\"RETIRED\"");
    const std::string retained = rig.command("@72 result 1");
    contains(retained, "\"id\":72");
    contains(retained, "\"command_id\":70");
    contains(retained, "RETIRED");
    reply(rig.command("@73 release 1"), true);
    reply(rig.command("@74 result 1"), false);
    CHECK(!rig.wire.fake.transmitCalls());
    Rig failed;
    failed.wire.beginAccepted = false;
    const std::string failure = failed.command("@75 recover");
    contains(failure, "\"result\":\"accepted\"");
    contains(failure, "\"type\":\"terminal\"");
    contains(failure, "\"outcome\":\"FAILED\"");
    CHECK(failed.wire.begins == 1 && failed.wire.polls == 0 && !failed.wire.fake.transmitCalls());
}
// Reserve the last owner serial for the sequence or for the first successful field.
// The console has its own operation ID. It must still deliver and retain the local refusal.
std::string retainedReadRefusal(bool json, bool afterFirst) {
    Rig rig(E::FakeTransport::Mode::SUCCESS, UINT32_MAX - (afterFirst ? 2 : 1));
    CHECK(rig.app.select(E::FakeTransport::target()));
    CHECK(rig.app.requestIdentity(0, 100000, options()));
    CHECK(rig.console.trackRead(json ? 15 : 0, json, UINT32_MAX));
    rig.finishRead();
    const std::string terminal = rig.bytes.output;
    CHECK(rig.wire.fake.transmitCalls() == (afterFirst ? 1u : 0u));
    CHECK(rig.app.readContext().values[0].valid == afterFirst);
    // Read storage can be reused before the operator looks up the retained console result.
    CHECK(rig.app.releaseRead());
    const std::string lookup = rig.command("@4294967295 result 4294967295");
    jsonLine(lookup);
    const std::string human = rig.command("result 4294967295");
    for (const auto* record : {&terminal, &lookup, &human}) {
        contains(*record, "\"outcome\":\"INVALIDATED\"");
        contains(*record, "\"admission\":\"IDS_EXHAUSTED\"");
        contains(*record, afterFirst ? "\"step\":2" : "\"step\":1");
        contains(*record, "\"abort_code\":null");
        contains(*record, "\"accepted_correlation\":false,\"evidence\":null");
    }
    CHECK(rig.wire.fake.transmitCalls() == (afterFirst ? 1u : 0u));
    reply(rig.command("@16 release 4294967295"), true);
    return terminal + lookup;
}
void humanOperationKeepsItsMode() {
    Rig rig;
    CHECK(rig.app.select(E::FakeTransport::target()));
    CHECK(rig.app.requestProbe(0, 100000, options()));
    CHECK(rig.console.trackRead(0, false, 900));
    reply(rig.command("@90 version"), true);
    const size_t begin = rig.bytes.output.size();
    rig.finishRead();
    const std::string terminal = rig.bytes.output.substr(begin);
    CHECK(!terminal.empty() && terminal.find('{') == std::string::npos);
    contains(terminal, "SUCCESS");
    const std::string lookedUp = rig.command("@91 result 900");
    contains(lookedUp, "\"id\":91");
    contains(lookedUp, "\"command_id\":0");
    contains(lookedUp, "\"operation_id\":900");
}
// The message appender's bounds: the whole text when it fits, a cut before a whole character or
// escape ending in "..." when it does not, and nothing when not even that fits, so that the
// record still publishes with every byte it had.
void statusMessageBounds() {
    E::ConsoleText text;
    text.message(nullptr, 100);
    CHECK(text.valid && !std::strcmp(text.bytes, ",\"message\":null"));
    text.reset();
    text.message("", 100);
    CHECK(text.valid && !std::strcmp(text.bytes, ",\"message\":null"));
    text.reset();
    text.message("a\"b\\c\n\x80", 100);
    CHECK(text.valid && !std::strcmp(text.bytes, ",\"message\":\"a\\\"b\\\\c\\u000a?\""));
    text.reset();
    text.message("abcdef", 19); // Exactly the whole text.
    CHECK(text.valid && !std::strcmp(text.bytes, ",\"message\":\"abcdef\"") && text.used == 19);
    text.reset();
    text.message("abcdef", 18);
    CHECK(text.valid && !std::strcmp(text.bytes, ",\"message\":\"ab...\"") && text.used == 18);
    text.reset();
    text.message("x\nyyyyyyyyyy", 22); // Six bytes of text room: the escape would take seven.
    CHECK(text.valid && !std::strcmp(text.bytes, ",\"message\":\"x...\""));
    text.reset();
    text.add("%s", std::string(90, 'x').c_str());
    text.message("abcdef", 106); // 16 bytes: too few for the whole text or a cut one.
    CHECK(text.valid && text.used == 90);
    text.message(nullptr, 104);
    CHECK(text.valid && text.used == 90);
    text.message(nullptr, 105);
    CHECK(text.valid && text.used == 105);
    text.message("abc", 1000); // Past the record: held at its capacity.
    CHECK(text.valid && text.used < E::ProbeConsole::RECORD_CAPACITY);
    // A body at the limit fits the widest terminal envelope and the widest `result` lookup exactly.
    const char* widest = "abcdefghijklmnopqrstuvw"; // An Operation keeps at most 23 command bytes.
    for (const char* command : {widest, "x"}) { // The terminal envelope is the wider, then the lookup.
        const std::string body(E::terminalBodyLimit(UINT32_MAX, command), 'x');
        E::ConsoleText terminal, lookup;
        terminal.start(true, UINT32_MAX, "terminal", command);
        lookup.start(true, UINT32_MAX, "reply", "result");
        for (E::ConsoleText* record : {&terminal, &lookup}) {
            record->add("%s", body.c_str());
            record->end(true);
            CHECK(record->valid && record->used < E::ProbeConsole::RECORD_CAPACITY);
        }
        CHECK((terminal.used > lookup.used ? terminal.used : lookup.used) == E::ProbeConsole::RECORD_CAPACITY - 1);
    }
}
// A terminal prints its library Status's message beside status and detail, null when the status has
// none, in both output modes; `result ID` prints the same text.
void terminalsCarryTheStatusMessage() {
    for (const bool json : {true, false}) {
        Rig rig(E::FakeTransport::Mode::ABORT);
        CHECK(rig.app.select(E::FakeTransport::target()));
        CHECK(rig.app.requestProbe(0, 100000, options()));
        CHECK(rig.console.trackRead(json ? 40 : 0, json, 400));
        const size_t begin = rig.bytes.output.size();
        rig.finishRead();
        const char* message = rig.app.readContext().status.msg;
        CHECK(message && *message);
        char escaped[200];
        CHECK(E::consoleJsonString(message, escaped, sizeof escaped));
        const std::string expected = std::string("\"message\":") + escaped;
        const std::string terminal = rig.bytes.output.substr(begin);
        contains(terminal, "PROTOCOL_REJECTED");
        contains(terminal, expected.c_str());
        CHECK(json == (terminal.find('{') != std::string::npos));
        if (json) // The admission reply, then the terminal.
            for (size_t at = 0, end; at < terminal.size(); at = end + 1) {
                end = terminal.find('\n', at);
                CHECK(end != std::string::npos);
                jsonLine(terminal.substr(at, end + 1 - at));
            }
        // Backlog S53: a JSON lookup of a read admitted in either mode is one JSON line, and both lookups
        // carry the read's retry facts as the same JSON fields as its terminal (an abort: evidence E).
        const std::string lookup = rig.command("@41 result 400");
        contains(lookup, expected.c_str());
        jsonLine(lookup);
        const std::string human = rig.command("result 400");
        contains(human, expected.c_str());
        for (const std::string* record : {&terminal, &lookup, &human}) {
            contains(*record, "\"retry_class\":\"R\",\"reuse_policy\":\"ACCEPTED_RISK_WITH_MARKER\","
                              "\"accepted_correlation\":false,\"evidence\":\"E\"");
            CHECK(record->find(" retry_class=") == std::string::npos);
        }
    }
    Rig rig;
    CHECK(rig.app.select(E::FakeTransport::target()));
    CHECK(rig.app.requestProbe(0, 100000, options()));
    CHECK(rig.console.trackRead(42, true, 401));
    rig.finishRead();
    contains(rig.bytes.output, "\"outcome\":\"SUCCESS\"");
    contains(rig.bytes.output, "\"message\":null");
}
void implicitLocalCancel() {
    Rig rig;
    CHECK(rig.app.select(E::FakeTransport::target()));
    CHECK(rig.app.requestProbe(0, 10000, options()));
    CHECK(rig.console.trackRead(95, true, 950));
    const std::string cancelled = rig.command("@96 cancel");
    reply(cancelled, true);
    CHECK(rig.app.readContext().outcome == M::ReadOutcome::CANCELLED);
    CHECK(!rig.wire.fake.transmitCalls());
    const std::string latest = rig.command("@97 result");
    contains(latest, "\"operation_id\":950");
    contains(latest, "\"command_id\":95");
    reply(rig.command("@98 release 950"), true);
    reply(rig.command("@99 cancel"), false);
}
void pressureAndLocalCancel() {
    Rig rig;
    CHECK(rig.app.select(E::FakeTransport::target()));
    CHECK(rig.app.requestProbe(0, 1000, options()));
    CHECK(rig.console.trackRead(80, true, 800));
    rig.bytes.blocked = true;
    const uint8_t filler[E::ProbePlatform::OUTPUT_CAPACITY] = {};
    CHECK(rig.platform.writeOutput(filler, sizeof filler));
    rig.turn();
    rig.turn();
    CHECK(rig.wire.fake.transmitted() == 1);
    rig.line("@81 version");
    rig.line("@82 status");
    const M::AxisConfig* before = rig.app.axisConfig();
    rig.line("@83 axis config set command 100");
    CHECK(rig.app.axisConfig() == before); // Ordinary queue pressure prevents mutation.
    CHECK(rig.console.stats().outputDropped > 0);
    rig.line("@84 cancel 800"); // Reserved control slot remains available.
    rig.drain(60);
    CHECK(rig.app.readContext().state != M::ReadState::ACTIVE ||
          rig.owner.result(rig.app.pendingRequest()));
    if (rig.owner.result(rig.app.pendingRequest()))
        CHECK(rig.app.advanceRead(rig.now));
    // The one-field probe was already transmitted. Its matched success settles despite the
    // local withdrawal; cancellation does not erase that evidence or quarantine the route.
    CHECK(rig.app.readContext().state == M::ReadState::SUCCEEDED &&
          rig.app.readContext().outcome == M::ReadOutcome::SUCCESS);
    CHECK(rig.wire.fake.transmitted() == 1 && !rig.services.unresolved(0));
    CHECK(rig.wire.fake.receiveCalls() > 0 && rig.wire.fake.observed() > 0 &&
          rig.console.stats().queued <= 4);
    rig.bytes.blocked = false;
    rig.drain();
    contains(rig.bytes.output, "\"id\":84");
    contains(rig.bytes.output, "\"command_id\":80");
    contains(rig.bytes.output, "SUCCESS");
    // All records after the deliberately queued non-JSON prefix remain whole lines.
    const size_t first = rig.bytes.output.find('{');
    CHECK(first != std::string::npos);
    size_t cursor = first;
    while (cursor < rig.bytes.output.size()) {
        const size_t end = rig.bytes.output.find('\n', cursor);
        CHECK(end != std::string::npos && rig.bytes.output[cursor] == '{' &&
              rig.bytes.output[end - 1] == '}');
        CHECK(end - cursor + 1 < E::ProbeConsole::RECORD_CAPACITY);
        cursor = end + 1;
    }
}
void releaseWaitsForPhysicalOutput() {
    Rig rig;
    rig.bytes.blocked = true;
    rig.line("@110 recover");
    rig.turn();
    rig.wire.recovery = O::RecoveryProgress::RETIRED;
    rig.drain(10);
    CHECK(rig.platform.stats().outputUsed && rig.platform.stats().outputWritten == 0);
    rig.line("@111 release 1");
    rig.drain(10);
    rig.bytes.blocked = false;
    rig.drain();
    contains(rig.bytes.output, "result_not_releasable");
    const std::string retained = rig.command("@112 result 1");
    contains(retained, "\"command_id\":110");
    contains(retained, "\"outcome\":\"RETIRED\"");
    reply(rig.command("@113 release 1"), true);
}
void externallyReleasedReadDoesNotOwnReplacement() {
    Rig rig;
    CHECK(rig.app.select(E::FakeTransport::target()));
    CHECK(rig.app.requestProbe(0, 10000, options()));
    CHECK(rig.console.trackRead(120, true, 1200));
    const uint32_t original = rig.app.readContext().operation;
    // Progress the ordinary application owner without polling the console. The
    // application is allowed to inspect and release its own retained context.
    for (unsigned i = 0; i < 100 && rig.app.readContext().state == M::ReadState::ACTIVE; ++i) {
        ++rig.now;
        CHECK(rig.wire.fake.setTime(rig.now));
        CHECK(rig.app.service(rig.now));
        if (rig.owner.result(rig.app.pendingRequest()))
            CHECK(rig.app.advanceRead(rig.now));
    }
    CHECK(rig.app.readContext().state == M::ReadState::SUCCEEDED);
    CHECK(rig.app.releaseRead());
    rig.console.service(rig.now);
    rig.drain();
    const std::string invalidated = rig.command("@121 result 1200");
    contains(invalidated, "\"outcome\":\"INVALIDATED\"");
    contains(invalidated, "\"command_id\":120");
    CHECK(rig.app.requestProbe(rig.now, rig.now + 10000, options()));
    const uint32_t replacement = rig.app.readContext().operation;
    CHECK(replacement != original && rig.app.readContext().state == M::ReadState::ACTIVE);
    reply(rig.command("@122 release 1200"), true);
    CHECK(rig.app.readContext().operation == replacement &&
          rig.app.readContext().state == M::ReadState::ACTIVE);
    reply(rig.command("@123 result 1200"), false);
    // The replacement still owns its real pending result and can finish normally.
    CHECK(rig.owner.result(rig.app.pendingRequest()));
    rig.finishRead();
    CHECK(rig.app.readContext().state == M::ReadState::SUCCEEDED && rig.app.releaseRead());
}
void axisListingOwnsItsSnapshot() {
    Rig rig;
    const char* settings[] = {"command 3/2",      "gear 5/7",          "lead 2",
                              "encoder-id 9",     "encoder-scale 100", "native-limits -1000 1000",
                              "soft-limits -9 11"};
    for (size_t i = 0; i < sizeof settings / sizeof settings[0]; ++i)
        reply(rig.command(std::string("@130 axis config set ") + settings[i]), true);
    const uint32_t generation = rig.app.axisConfig()->binding.configurationGeneration;
    const size_t begin = rig.bytes.output.size();
    rig.line("@131 axis config");
    E::HostAxisCommand mutation;
    mutation.kind = E::HostAxisCommandKind::CONFIGURE;
    mutation.field = E::HostAxisField::COMMAND_SCALE;
    mutation.value = M::Rational(99, 1);
    E::HostAxisView changed;
    CHECK(rig.app.executeHostAxis(mutation, rig.now, changed));
    CHECK(!rig.app.axisConfig()->softLimitsKnown);
    rig.drain();
    const std::string snapshot = rig.bytes.output.substr(begin);
    contains(snapshot, "\"command\":\"axis\"");
    contains(snapshot, "\"command_scale\":[\"3\",\"2\",1]");
    contains(snapshot, "\"gear\":[\"5\",\"7\",1]");
    contains(snapshot, "\"encoder_scale\":[\"100\",\"1\",1]");
    contains(snapshot, "\"encoder_id\":9");
    contains(snapshot, "\"native_minimum\":\"-1000\"");
    contains(snapshot, "\"soft_limits\":[\"-9\",\"11\"]");
    contains(snapshot,
             (std::string("\"configuration_generation\":") + std::to_string(generation)).c_str());
    contains(snapshot, "\"result\":\"complete\"");
    const std::string help = rig.command("@132 help", 2000);
    CHECK(rig.console.drained());
    contains(help, "\"type\":\"help\"");
    CHECK(help.find("\"type\":\"axis\"") == std::string::npos);
    const std::string caps = rig.command("@133 caps", 2000);
    contains(caps, "\"type\":\"capability\"");
    CHECK(caps.find("\"type\":\"axis\"") == std::string::npos);
    CHECK(!rig.wire.fake.transmitCalls());
}
// Prompt 55 console settings call the owner API only and send nothing; health link, stats and drv
// show the reuse, presence and TX lifetime facts; a read terminal names its retry class.
void selfRepairSettings() {
    Rig rig;
    contains(rig.command("@1 reuse"), "\"error\":\"no_binding\"");
    CHECK(rig.app.select(E::FakeTransport::target()));
    const M::Binding binding = E::FakeTransport::target().channel.binding;
    contains(rig.command("@101 timing"), "\"response_us\":100000");
    contains(rig.command("@102 timing response 20000"), "\"response_us\":20000");
    contains(rig.command("@103 timing arming-age 91000"), "\"arming_age_us\":\"91000\"");
    contains(rig.command("@104 health timing"), "\"arming_age_us\":\"91000\"");
    contains(rig.command("@105 timing arming-age off"), "\"arming_age_us\":\"0\"");
    contains(rig.command("@106 timing response 0"), "\"ok\":false");
    contains(rig.command("@107 timing factor 150"), "\"factor_percent\":150");
    contains(rig.command("@108 timing margin 0"), "\"margin_us\":\"0\"");
    contains(rig.command("@109 timing"), "\"response_us\":20000");
    // At the longest per-service timeout the minimum positive stop guard exceeds 32 bits.
    contains(rig.command("@110 timing response 4294967295"), "\"response_us\":4294967295");
    contains(rig.command("@111 timing stop-age 42949672949"), "requires at least 42949672950");
    contains(rig.command("@112 timing stop-age 42949672950"), "\"stop_age_us\":\"42949672950\"");
    contains(rig.command("@113 timing margin 18446744073709551615"), "\"margin_us\":\"18446744073709551615\"");
    contains(rig.command("@114 timing margin 18446744073709551616"), "\"ok\":false");
    contains(rig.command("@115 timing response 4294967296"), "\"ok\":false");
    contains(rig.command("@116 timing factor 4294967296"), "\"ok\":false");
    contains(rig.command("@117 health timing"), "\"response_us\":4294967295");
    std::string out = rig.command("@2 reuse");
    reply(out, true);
    contains(out, "\"reuse_policy\":\"ACCEPTED_RISK_WITH_MARKER\",\"markers\":[\"1000:00\",\"1018:01\","
                  "\"1018:02\",\"1018:03\"],\"marker_response_us\":\"0\","
                  "\"reuse_stopped\":false,\"resync_pending\":false,\"accepted_correlation\":false");
    contains(rig.command("@3 reuse none"), "\"reuse_policy\":\"NONE\"");
    O::SdoReuse reuse;
    CHECK(rig.owner.sdoReuse(binding, reuse) && reuse.policy == O::SdoReusePolicy::NONE &&
          reuse.markerCount == 4 && reuse.markers[0].index == 0x1000 && reuse.markers[1].index == 0x1018);
    // The marker budgets: API only, zero inherits the route's last request's budget.
    contains(rig.command("@20 reuse budget 200000"),
             "\"marker_response_us\":\"200000\"");
    CHECK(rig.owner.sdoReuse(binding, reuse) &&
          reuse.markerResponseTimeoutUs == 200000 && reuse.policy == O::SdoReusePolicy::NONE);
    contains(rig.command("@21 reuse budget 1 x"), "\"error\":\"invalid_arguments\"");
    contains(rig.command("@22 reuse budget 60000001"), "\"error\":\"invalid_arguments\"");
    contains(rig.command("@23 reuse budget 0"), "\"marker_response_us\":\"0\"");
    contains(rig.command("@4 reuse nomarker"), "\"reuse_policy\":\"ACCEPTED_RISK_WITHOUT_MARKER\"");
    contains(rig.command("@5 reuse marker"), "\"reuse_policy\":\"ACCEPTED_RISK_WITH_MARKER\"");
    // Nothing refused reuse, so there is nothing to re-accept: an owner refusal, not a success.
    contains(rig.command("@6 reuse accept"), "\"error\":\"refused\"");
    contains(rig.command("@7 reuse bogus"), "\"error\":\"invalid_arguments\"");
    contains(rig.command("@8 reuse marker extra"), "\"error\":\"invalid_arguments\"");
    contains(rig.command("@9 txlifetime"), "\"tx_lifetime_us\":\"100000\",\"no_listener\":false,"
                                           "\"tx_expired\":0,\"tx_expired_total\":0");
    contains(rig.command("@10 txlifetime 5000"), "\"tx_lifetime_us\":\"5000\"");
    CHECK(rig.owner.txLifetimeUs() == 5000);
    contains(rig.command("@11 txlifetime 60000001"), "\"error\":\"invalid_arguments\"");
    contains(rig.command("@12 txlifetime -1"), "\"error\":\"invalid_arguments\"");
    contains(rig.command("@13 txlifetime 0"), "\"tx_lifetime_us\":\"0\"");
    CHECK(rig.owner.txLifetimeUs() == 0);
    contains(rig.command("txlifetime 100000"), "txlifetime: OK txLifetimeUs=100000 noListener=false");
    CHECK(rig.owner.txLifetimeUs() == 100000);
    out = rig.command("@14 health link");
    reply(out, true);
    contains(out, "\"reusePolicy\":\"ACCEPTED_RISK_WITH_MARKER\",\"reuseStopped\":false,"
                  "\"resyncPending\":false,\"acceptedCorrelation\":false,\"noListener\":false,"
                  "\"lastResponseUs\":null,\"lastHeartbeatUs\":null,\"bootUps\":0,"
                  "\"lastBootUpUs\":null,\"consecutiveNoResponse\":0");
    contains(rig.command("@15 health links"), "\"error\":\"invalid_arguments\"");
    contains(rig.command("@16 stats"), "\"markers\":0,\"reuseStopped\":0,\"txExpired\":0,\"repair\":[0,0,0,0,0,0]}");
    contains(rig.command("@17 drv"), "\"noListener\":false,\"txExpired\":0,\"interface\":\"AVAILABLE\","
                                     "\"receiveLost\":false,\"offlineSinceUs\":null}");
    // Prompt 55 counters and evidence classes (guide rules C2, C3, C5, C13).
    contains(rig.command("@30 stats times"), "\"times\":[null,null,null,null,null,null,null,null,null]}");
    contains(rig.command("@31 health counts"), "\"known\":true,\"totalSuccess\":0,\"totalErrors\":0,\"totalMisses\":0,"
                                               "\"abortsSent\":0,\"lastAbortSentUs\":null,\"abortsReceived\":0,"
                                               "\"lastAbortReceivedUs\":null,\"resyncs\":0,\"lastResyncUs\":null}");
    contains(rig.command("@32 health"), "\"notObserved\":false,\"notObservedSinceUs\":null}");
    contains(rig.command("@33 drv bus"), "\"evidence\":\"bus\",\"available\":false}"); // No board source.
    contains(rig.command("@34 health count"), "\"error\":\"invalid_arguments\"");
    contains(rig.command("@35 drv bus x"), "\"error\":\"invalid_arguments\"");
    contains(rig.command("@36 stats times x"), "\"error\":\"invalid_arguments\"");
    contains(rig.command("stats times"), "stats: OK busOffUs=unknown recoveriesStartedUs=unknown");
    contains(rig.command("health counts"), "health: OK totalSuccess=0 totalErrors=0 totalMisses=0 abortsSent=0 "
                                          "lastAbortSentUs=unknown abortsReceived=0");
    contains(rig.command("stats"), " txExpired=0 repair=0,0,0,0,0,0\n");
    CHECK(!rig.wire.fake.transmitCalls()); // The settings sent nothing.
    // A probe of 1000:00 is a DEC-1 accepted read: R (REPEATABLE_READ) for an application's policy.
    CHECK(rig.app.requestProbe(rig.now, rig.now + 100000, options()));
    CHECK(rig.console.trackRead(18, true, 800));
    rig.finishRead();
    contains(rig.bytes.output, "\"retry_class\":\"R\",\"reuse_policy\":"
                               "\"ACCEPTED_RISK_WITH_MARKER\",\"accepted_correlation\":false,\"evidence\":\"A\"");
    contains(rig.command("@37 health counts"), "\"totalSuccess\":1,\"totalErrors\":0,\"totalMisses\":0,");
    // The probe's reply is a presence observation of the node; the fixture also sends a heartbeat.
    out = rig.command("@19 health link");
    CHECK(out.find("\"lastResponseUs\":null") == std::string::npos &&
          out.find("\"lastHeartbeatUs\":null") == std::string::npos);
    contains(out, "\"consecutiveNoResponse\":0");
    // The widest request identity still fits one bounded record.
    for (const char* form : {"@4294967295 health link", "@4294967295 health counts", "@4294967295 health",
                             "@4294967295 stats", "@4294967295 stats times", "@4294967295 drv",
                             "@4294967295 drv bus"}) {
        const std::string widest = rig.command(form);
        reply(widest, true);
        CHECK(widest.size() < E::ProbeConsole::RECORD_CAPACITY);
    }
}
// A board's controller error-counter source behind `drv bus`: bus evidence, read on request. The
// widest reading still fits one record.
struct BusSource {
    E::ConsoleBusEvidence value;
    bool refuse = false;
    unsigned reads = 0;
    uint64_t lastNow = 0;
    static bool read(void* context, uint64_t nowUs, E::ConsoleBusEvidence& output) {
        BusSource& self = *static_cast<BusSource*>(context);
        ++self.reads;
        self.lastNow = nowUs;
        if (self.refuse)
            return false;
        output = self.value;
        return true;
    }
    E::ConsoleBusSource source() {
        E::ConsoleBusSource value;
        value.context = this;
        value.read = read;
        return value;
    }
};
void busEvidenceSource() {
    Rig rig;
    BusSource bus;
    E::ConsoleBusSource none;
    CHECK(!rig.console.attachBus(none)); // A source needs its read function.
    CHECK(rig.console.attachBus(bus.source()));
    BusSource other;
    CHECK(!rig.console.attachBus(other.source())); // No replacement.
    CHECK(rig.console.attachBus(bus.source()));    // The same one again is accepted.
    bus.value.readUs = 5000;
    std::string out = rig.command("@1 drv bus");
    reply(out, true);
    contains(out, "\"evidence\":\"bus\",\"available\":true,\"readUs\":\"5000\",\"statusKnown\":false,"
                  "\"state\":\"UNKNOWN\",\"tec\":null,\"rec\":null,\"busErrors\":0,\"arbitrationLost\":0,"
                  "\"previousReadUs\":null,\"busErrorsDelta\":null,\"arbitrationLostDelta\":null,"
                  "\"previousState\":null,\"tecDelta\":null,\"recDelta\":null}");
    CHECK(bus.reads == 1 && bus.lastNow == rig.now - 1000); // Read once, at the command's turn.
    bus.value.statusKnown = bus.value.previousKnown = bus.value.statusDeltaKnown = true;
    bus.value.state = E::ConsoleBusState::PASSIVE;
    bus.value.previousState = E::ConsoleBusState::ACTIVE;
    bus.value.transmitErrors = 136;
    bus.value.receiveErrors = 2;
    bus.value.busErrors = 9;
    bus.value.arbitrationLost = 1;
    bus.value.previousReadUs = 4000;
    bus.value.busErrorsDelta = 8;
    bus.value.arbitrationLostDelta = 1;
    bus.value.transmitErrorsDelta = 128;
    bus.value.receiveErrorsDelta = -1;
    contains(rig.command("@2 drv bus"), "\"statusKnown\":true,\"state\":\"PASSIVE\",\"tec\":136,\"rec\":2,"
                                        "\"busErrors\":9,\"arbitrationLost\":1,\"previousReadUs\":\"4000\","
                                        "\"busErrorsDelta\":8,\"arbitrationLostDelta\":1,\"previousState\":"
                                        "\"ACTIVE\",\"tecDelta\":128,\"recDelta\":-1}");
    contains(rig.command("drv bus"), "drv: OK evidence=bus available=true readUs=5000 statusKnown=true state=PASSIVE "
                                     "tec=136 rec=2 busErrors=9 arbitrationLost=1 previousReadUs=4000 "
                                     "busErrorsDelta=8 arbitrationLostDelta=1 previousState=ACTIVE tecDelta=128 "
                                     "recDelta=-1\n");
    bus.value.readUs = bus.value.previousReadUs = UINT64_MAX;
    bus.value.state = bus.value.previousState = E::ConsoleBusState::WARNING;
    bus.value.transmitErrors = bus.value.receiveErrors = UINT16_MAX;
    bus.value.busErrors = bus.value.arbitrationLost = bus.value.busErrorsDelta = bus.value.arbitrationLostDelta =
        UINT32_MAX;
    bus.value.transmitErrorsDelta = bus.value.receiveErrorsDelta = INT32_MIN;
    for (const char* form : {"@4294967295 drv bus", "drv bus"}) {
        const std::string widest = rig.command(form);
        CHECK(widest.find("record_capacity") == std::string::npos);
        CHECK(widest.size() < E::ProbeConsole::RECORD_CAPACITY);
    }
    bus.refuse = true;
    contains(rig.command("@3 drv bus"), "\"error\":\"unavailable\"");
    CHECK(!rig.wire.fake.transmitCalls()); // Reading the counters sent nothing.
}
// A bus-level fault (guide rule C2): while the host recovery runs the interface is OFFLINE and the
// selected node's row keeps its last state, marked not observed; nothing marks the node OFFLINE.
void interfaceOfflineDuringRecovery() {
    Rig rig;
    CHECK(rig.app.select(E::FakeTransport::target()));
    contains(rig.command("@1 health"), "\"state\":\"UNINIT\"");
    reply(rig.command("@2 recover"), true);
    std::string out = rig.command("@3 drv");
    contains(out, "\"interface\":\"OFFLINE\",\"receiveLost\":false,\"offlineSinceUs\":\"");
    out = rig.command("@4 health");
    contains(out, "\"state\":\"UNINIT\"");
    contains(out, "\"notObserved\":true,\"notObservedSinceUs\":\"");
    rig.wire.recovery = O::RecoveryProgress::RETIRED;
    rig.drain();
    contains(rig.command("@5 drv"), "\"interface\":\"AVAILABLE\",\"receiveLost\":false,\"offlineSinceUs\":null}");
    contains(rig.command("@6 health"), "\"notObserved\":false,\"notObservedSinceUs\":null}");
    contains(rig.command("@7 stats"), "\"repair\":[1,0,0,0,0,0]}"); // One restart started, none failed.
}
// A silent node: the presence miss is counted, and the owner's one marker shows in stats.
void selfRepairObservationsOfASilentNode() {
    Rig rig(E::FakeTransport::Mode::SILENT);
    CHECK(rig.app.select(E::FakeTransport::target()));
    CHECK(rig.app.requestProbe(rig.now, rig.now + 100000, options()));
    CHECK(rig.console.trackRead(20, true, 801));
    rig.finishRead();
    rig.drain();
    contains(rig.bytes.output, "\"retry_class\":\"R\"");
    contains(rig.bytes.output, "\"evidence\":\"N\""); // The probe's terminal: no answer.
    // Two misses (the probe, then the owner's marker), each followed by its confirmed cleanup abort.
    contains(rig.command("@21 stats"), "\"markers\":1,\"reuseStopped\":0,\"txExpired\":0,\"repair\":[0,0,0,2,0,0]}");
    const std::string out = rig.command("@22 health link");
    contains(out, "\"lastResponseUs\":null");
    // The fixture's heartbeat 0x705 comes with every request. A heartbeat is an answer (guide rule
    // C3): the one with the marker's request (23 us) ended the probe's miss streak, so the streak
    // holds the marker's miss (42 us) alone, while the miss total holds both. Each request leaves
    // in the turn that admits it (probe 1 us, marker 22 us), so every time is one turn earlier
    // than when admitted work waited for the next owner turn.
    contains(out, "\"lastHeartbeatUs\":\"23\",\"bootUps\":0,\"lastBootUpUs\":null,\"consecutiveNoResponse\":1}");
    contains(rig.command("@23 health counts"), "\"totalSuccess\":0,\"totalErrors\":0,\"totalMisses\":2,"
                                               "\"abortsSent\":2,\"lastAbortSentUs\":\"43\",\"abortsReceived\":0,"
                                               "\"lastAbortReceivedUs\":null,\"resyncs\":0,\"lastResyncUs\":null}");
    // The failure streak counts errors and misses; only an answered service ends it.
    contains(rig.command("@24 health"), "\"state\":\"DEGRADED\",\"totalSuccess\":0,\"totalFailures\":2,"
                                        "\"consecutiveFailures\":2,\"lastError\":\"INVALID_CONFIG\"");
    contains(rig.command("@25 stats times"), "\"times\":[null,null,null,null,null,\"43\",null,null,null]}");
}
void jsonTranscript() {
    Rig rig;
    rig.command("@1 version");
    rig.command("@2 status");
    rig.command("@3 caps", 3000); // The listings grow with the command table.
    rig.command("@4 help", 3000);
    rig.command("@5 config");
    rig.command("@6 memory");
    rig.command("@7 axis config set command 1");
    rig.command("@8 prepare absolute 9007199254740993 steps native");
    rig.command("@9 wiring di0 connected");
    rig.command("@10 prepare absolute 1e2 steps native");
    rig.command("@11 recover");
    rig.wire.recovery = O::RecoveryProgress::RETIRED;
    rig.drain();
    rig.command("@12 result 1");
    rig.command("@13 release 1");
    rig.command("@14 axis config");
    rig.bytes.output += retainedReadRefusal(true, true);
    std::fwrite(rig.bytes.output.data(), 1, rig.bytes.output.size(), stdout);
}
} // namespace
int main(int argc, char** argv) {
    if (argc == 2 && !std::strcmp(argv[1], "--json-transcript")) {
#ifdef _WIN32
        CHECK(_setmode(_fileno(stdout), _O_BINARY) != -1);
#endif
        jsonTranscript();
        return 0;
    }
    wholeLineParser();
    valueCopiesComparePublicFields();
    escapedStrings();
    passiveRoutesAndGrammar();
    inventoryAndHelp();
    exactLocalTargets();
    roundingAndBinaryPreviews();
    inputLossLatchPreservesBuffersAndCounters();
    damagedLinesNeverDispatch();
    retainedReadCorrelation(E::FakeTransport::Mode::SUCCESS);
    retainedReadCorrelation(E::FakeTransport::Mode::ABORT);
    retainedReadCorrelation(E::FakeTransport::Mode::SILENT);
    recoverCorrelationAndCapacity();
    retainedReadRefusal(false, false);
    retainedReadRefusal(true, true);
    humanOperationKeepsItsMode();
    statusMessageBounds();
    terminalsCarryTheStatusMessage();
    implicitLocalCancel();
    pressureAndLocalCancel();
    releaseWaitsForPhysicalOutput();
    externallyReleasedReadDoesNotOwnReplacement();
    axisListingOwnsItsSnapshot();
    selfRepairSettings();
    bitrateReopen();
    selfRepairObservationsOfASilentNode();
    busEvidenceSource();
    interfaceOfflineDuringRecovery();
    std::printf("probe_console: %u checks\n", checks);
}
