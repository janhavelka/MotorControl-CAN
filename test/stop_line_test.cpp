// SPDX-License-Identifier: MIT
// Prompt 62: the example wired stop line on a fake GPIO and supplied time. HOST_FAKE: no pin,
// optocoupler, watchdog chip or drive is exercised; the trials are deferred to the bench.
#include "StopLine.h"
#include <cstdio>
#include <cstdlib>
#include <string>

namespace M = MotorControlCAN;
namespace E = MotorControlCANExample;
namespace {
unsigned checks = 0;
const char* scenario = "";
#define CHECK(condition)                                                                           \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(condition)) {                                                                        \
            std::fprintf(stderr, "%s:%d: %s [%s]\n", __FILE__, __LINE__, #condition, scenario);    \
            std::abort();                                                                          \
        }                                                                                          \
    } while (false)
// Fake board: run output, pulse output and permit input, each with a failure switch.
struct Board {
    bool run = false, pulse = false, permit = true;
    bool runFails = false, pulseFails = false, permitFails = false;
    unsigned runWrites = 0, runRaises = 0, pulseWrites = 0, permitReads = 0;
    static M::Status writeRun(void* p, bool level) {
        Board& b = *static_cast<Board*>(p);
        ++b.runWrites;
        if (level)
            ++b.runRaises;
        if (b.runFails)
            return M::Status(M::Err::INVALID_CONFIG, 3, "fake run write failed");
        b.run = level;
        return M::Ok();
    }
    static M::Status writePulse(void* p, bool level) {
        Board& b = *static_cast<Board*>(p);
        ++b.pulseWrites;
        if (b.pulseFails)
            return M::Status(M::Err::INVALID_CONFIG, 4, "fake pulse write failed");
        b.pulse = level;
        return M::Ok();
    }
    static M::Status readPermit(void* p, bool& permit) {
        Board& b = *static_cast<Board*>(p);
        ++b.permitReads;
        if (b.permitFails)
            return M::Status(M::Err::INVALID_CONFIG, 5, "fake permit read failed");
        permit = b.permit;
        return M::Ok();
    }
};
const uint64_t HALF = 100000, GAP = 500000;
E::StopLinePins pins(Board& b, bool pulse = true, bool permit = true) {
    E::StopLinePins p;
    p.context = &b;
    p.writeRun = Board::writeRun;
    if (pulse)
        p.writePulse = Board::writePulse;
    if (permit)
        p.readPermit = Board::readPermit;
    return p;
}
E::StopLineConfig timing(uint64_t half = HALF, uint64_t gap = GAP) {
    E::StopLineConfig c;
    c.pulseHalfPeriodUs = half;
    c.tripGapUs = gap;
    return c;
}
int32_t refusal(const M::Status& s) {
    return s.code == M::Err::INVALID_CONFIG ? s.detail : -1;
}
// Service at steady HALF steps until two edges have run; returns the time reached.
uint64_t warm(E::StopLine& line, uint64_t t) {
    for (unsigned i = 0; i < 3; ++i, t += HALF)
        CHECK(line.service(t, true));
    return t - HALF;
}

void configuration() {
    scenario = "hooks and timing are board facts with no defaults";
    Board b;
    CHECK(!E::StopLine(E::StopLinePins(), E::StopLineConfig()).configured());
    CHECK(E::StopLine(pins(b, false, false), E::StopLineConfig()).configured());
    CHECK(E::StopLine(pins(b, false, false), timing(0, GAP)).configured()); // Gap only: allowed.
    CHECK(!E::StopLine(pins(b, false, false), timing(HALF, GAP)).configured()); // Period without pulse.
    CHECK(!E::StopLine(pins(b), timing(0, GAP)).configured());
    CHECK(!E::StopLine(pins(b), timing(HALF, HALF)).configured()); // Gap must exceed the half period.
    CHECK(!E::StopLine(pins(b), timing(HALF, 0)).configured());
    E::StopLine none{E::StopLinePins(), E::StopLineConfig()};
    CHECK(refusal(none.begin(0)) == int32_t(E::StopLineRefusal::NOT_CONFIGURED));
    CHECK(refusal(none.stop(E::StopLineCause::REQUEST, 0)) == int32_t(E::StopLineRefusal::NOT_CONFIGURED));
    CHECK(refusal(none.release(0)) == int32_t(E::StopLineRefusal::NOT_CONFIGURED));
    CHECK(!none.service(0, true));
}
void bootAndRelease() {
    scenario = "boot is stopped; release needs a written stop, health, time, pulse and permit";
    Board b;
    E::StopLine line(pins(b), timing());
    CHECK(line.status().state == E::StopLineState::STOPPED && line.status().cause == E::StopLineCause::BOOT);
    CHECK(b.runWrites == 0 && !line.status().driven); // Construction performs no I/O.
    CHECK(refusal(line.release(10)) == int32_t(E::StopLineRefusal::NOT_STOPPED)); // Nothing written yet.
    CHECK(line.begin(10));
    CHECK(b.runWrites == 1 && !b.run && line.status().driven && line.status().cause == E::StopLineCause::BOOT);
    CHECK(refusal(line.release(10)) == int32_t(E::StopLineRefusal::UNHEALTHY)); // No service yet.
    b.pulse = true; // The pulse pin already sits high: the first write is no edge.
    CHECK(line.service(20, true) && b.pulseWrites == 1 && line.status().pulseRun == 1 && b.pulse);
    CHECK(refusal(line.release(20)) == int32_t(E::StopLineRefusal::PULSE)); // Baseline only.
    CHECK(line.service(20 + HALF - 1, true) && line.status().pulseRun == 1); // Not yet due.
    CHECK(line.service(20 + HALF, true) && line.status().pulseRun == 2 && b.pulse == false);
    CHECK(refusal(line.release(20 + HALF)) == int32_t(E::StopLineRefusal::PULSE)); // One edge.
    const uint64_t ready = 20 + 2 * HALF;
    CHECK(line.service(ready, true) && line.status().pulseRun == 3 && b.pulse);
    CHECK(refusal(line.release(ready - 1)) == int32_t(E::StopLineRefusal::TIME)); // Before the service.
    const auto pending = line.releaseGeneration();
    b.permit = false;
    CHECK(refusal(line.release(ready)) == int32_t(E::StopLineRefusal::PERMIT));
    CHECK(line.status().permitKnown && !line.status().permit && line.status().stopGeneration != pending);
    b.permit = true;
    CHECK(line.service(ready, true));
    const auto recovered = line.releaseGeneration();
    CHECK(recovered != UINT64_MAX && recovered != pending);
    b.permitFails = true;
    CHECK(refusal(line.release(ready + 1)) == int32_t(E::StopLineRefusal::PERMIT));
    CHECK(!line.status().permitKnown && line.status().stopGeneration != recovered);
    b.permitFails = false;
    CHECK(refusal(line.release(ready)) == int32_t(E::StopLineRefusal::TIME));
    CHECK(b.runRaises == 0); // No refusal touched RUN.
    CHECK(line.release(ready + 1));
    CHECK(b.run && b.runRaises == 1 && line.status().state == E::StopLineState::RELEASED);
    CHECK(line.status().changedUs == ready + 1);
    CHECK(refusal(line.release(ready + 1)) == int32_t(E::StopLineRefusal::NOT_STOPPED));
    CHECK(line.stop(E::StopLineCause::REQUEST, ready + 1));
    CHECK(refusal(line.release(ready + GAP)) == int32_t(E::StopLineRefusal::TIME)); // Edge too old.
    CHECK(refusal(line.release(ready + GAP - 1)) == int32_t(E::StopLineRefusal::TIME));
    CHECK(!b.run && b.runRaises == 1);
}
void unhealthyRefusal() {
    scenario = "an unhealthy service blocks release and stops the pulse";
    Board b;
    E::StopLine line(pins(b), timing());
    CHECK(line.begin(0));
    uint64_t t = warm(line, 0);
    CHECK(line.service(t + 1, false) && line.status().pulseRun == 0);
    const unsigned pulses = b.pulseWrites;
    CHECK(line.service(t + HALF, false) && b.pulseWrites == pulses); // No feed while unhealthy.
    CHECK(refusal(line.release(t + HALF)) == int32_t(E::StopLineRefusal::UNHEALTHY));
    CHECK(line.status().trips == 0); // A stopped line has nothing to trip.
}
void trips() {
    scenario = "every trip latches stop and nothing restores run by itself";
    struct Case {
        const char* name;
        E::StopLineCause cause;
    };
    const Case cases[] = {{"gap", E::StopLineCause::WATCHDOG_GAP},
                          {"unhealthy", E::StopLineCause::UNHEALTHY},
                          {"permit", E::StopLineCause::READBACK},
                          {"permit-read", E::StopLineCause::READBACK},
                          {"pulse", E::StopLineCause::PULSE_FAILURE},
                          {"time", E::StopLineCause::TIME}};
    for (const Case& c : cases) {
        scenario = c.name;
        Board b;
        E::StopLine line(pins(b), timing());
        CHECK(line.begin(1000));
        uint64_t t = warm(line, 1000);
        CHECK(line.release(t) && b.run);
        const unsigned raises = b.runRaises;
        bool healthy = true;
        if (c.cause == E::StopLineCause::WATCHDOG_GAP)
            t += GAP; // Exactly the gap trips.
        else if (c.cause == E::StopLineCause::UNHEALTHY)
            healthy = false;
        else if (c.cause == E::StopLineCause::READBACK && c.name[6] == 0)
            b.permit = false;
        else if (c.cause == E::StopLineCause::READBACK)
            b.permitFails = true;
        else if (c.cause == E::StopLineCause::PULSE_FAILURE) {
            b.pulseFails = true;
            t += HALF;
        } else
            t -= 1;
        CHECK(line.service(t, healthy));
        CHECK(!b.run && line.status().state == E::StopLineState::STOPPED);
        CHECK(line.status().cause == c.cause && line.status().trips == 1 && line.status().changedUs == t);
        // Everything returns to normal: the line stays stopped.
        b.permit = true;
        b.permitFails = b.pulseFails = false;
        for (unsigned i = 1; i <= 8; ++i)
            CHECK(line.service(t + i * HALF, true));
        CHECK(!b.run && b.runRaises == raises && line.status().state == E::StopLineState::STOPPED);
        CHECK(line.status().trips == 1 && line.status().cause == c.cause);
        // An explicit release is the only way back, after two fresh edges.
        CHECK(line.status().pulseRun >= 3);
        CHECK(line.release(t + 8 * HALF) && b.run);
    }
}
void gapBelowLimit() {
    scenario = "a gap just below the trip gap keeps a released line";
    Board b;
    E::StopLine line(pins(b), timing());
    CHECK(line.begin(0));
    uint64_t t = warm(line, 0);
    CHECK(line.release(t));
    CHECK(line.service(t + GAP - 1, true) && line.status().state == E::StopLineState::RELEASED);
}
void requestsAndFailures() {
    scenario = "explicit stops always write; failed writes leave UNKNOWN until a stop succeeds";
    Board b;
    E::StopLine line(pins(b, true, false), timing());
    CHECK(line.begin(0));
    uint64_t t = warm(line, 0);
    CHECK(line.release(t));
    CHECK(line.stop(E::StopLineCause::GROUP_STOP, t) && !b.run);
    CHECK(line.status().cause == E::StopLineCause::GROUP_STOP && line.status().trips == 0);
    const unsigned writes = b.runWrites;
    CHECK(line.stop(E::StopLineCause::REQUEST, t)); // Already stopped: still written, cause kept.
    CHECK(b.runWrites == writes + 1 && line.status().cause == E::StopLineCause::GROUP_STOP);
    CHECK(line.stop(E::StopLineCause::REQUEST, t - 5)); // Never refused for time.
    // A failed stop write: UNKNOWN, retried at every service, release refused.
    b.runFails = true;
    CHECK(!line.stop(E::StopLineCause::REQUEST, t));
    CHECK(line.status().state == E::StopLineState::UNKNOWN && !line.status().lastWrite);
    CHECK(refusal(line.release(t)) == int32_t(E::StopLineRefusal::NOT_STOPPED));
    const unsigned failed = b.runWrites, fed = b.pulseWrites;
    for (unsigned i = 1; i <= 4; ++i) // RUN may be high: every service rewrites stop, none feeds the chip.
        CHECK(line.service(t + i * HALF, true) && line.status().state == E::StopLineState::UNKNOWN);
    CHECK(b.runWrites == failed + 4 && b.pulseWrites == fed && line.status().pulseRun == 0);
    CHECK(line.status().trips == 0);
    b.runFails = false;
    CHECK(line.service(t + 5 * HALF, true) && line.status().state == E::StopLineState::STOPPED && !b.run);
    CHECK(b.pulseWrites == fed + 1 && line.status().pulseRun == 1); // A new baseline.
    // A failed raise: the line is written to stop again, OUTPUT_FAILURE recorded.
    struct FailRaise {
        static M::Status write(void* p, bool level) {
            Board& b = *static_cast<Board*>(p);
            ++b.runWrites;
            if (level)
                return M::Status(M::Err::INVALID_CONFIG, 6, "fake raise failed");
            b.run = false;
            return M::Ok();
        }
    };
    Board c;
    E::StopLinePins p = pins(c, true, false);
    p.writeRun = FailRaise::write;
    E::StopLine raise(p, timing());
    CHECK(raise.begin(0));
    uint64_t u = warm(raise, 0);
    const M::Status s = raise.release(u);
    CHECK(!s && s.detail == 6 && !c.run);
    CHECK(raise.status().state == E::StopLineState::STOPPED && raise.status().cause == E::StopLineCause::OUTPUT_FAILURE);
    CHECK(raise.status().lastWrite); // The stop write that followed; the raise failure was returned.
}
void releasedTripWithFailedStop() {
    scenario = "a trip whose stop write fails is counted once and withholds the pulse";
    Board b;
    E::StopLine line(pins(b, true, false), timing());
    CHECK(line.begin(0));
    uint64_t t = warm(line, 0);
    CHECK(line.release(t) && b.run);
    b.runFails = true;
    const unsigned fed = b.pulseWrites;
    CHECK(line.service(t + HALF, false) && line.status().state == E::StopLineState::UNKNOWN);
    for (unsigned i = 2; i <= 5; ++i)
        CHECK(line.service(t + i * HALF, true));
    CHECK(b.run && b.pulseWrites == fed && line.status().trips == 1);
    CHECK(line.status().cause == E::StopLineCause::UNHEALTHY);
}
void timeAcrossCalls() {
    scenario = "time earlier than any previous call trips or refuses";
    Board b;
    E::StopLineConfig config;
    config.tripGapUs = 100;
    E::StopLine line(pins(b, false, false), config);
    CHECK(line.begin(0) && line.service(100, true));
    CHECK(line.release(110) && b.run);
    CHECK(line.service(105, true) && !b.run && line.status().cause == E::StopLineCause::TIME);
    CHECK(line.status().trips == 1 && line.status().latestUs == 105); // A new time epoch.
    CHECK(line.release(106) && b.run); // Qualified again by the healthy service at 105.
    CHECK(line.stop(E::StopLineCause::REQUEST, 200) && !b.run);
    const unsigned raises = b.runRaises;
    CHECK(refusal(line.release(150)) == int32_t(E::StopLineRefusal::TIME));
    CHECK(b.runRaises == raises);
}
void releaseWithoutGapNeedsCurrentHealth() {
    scenario = "without a configured age limit, a past service cannot authorize RUN";
    Board b;
    E::StopLine line(pins(b, false, false), E::StopLineConfig());
    CHECK(line.begin(1) && line.service(2, true));
    CHECK(refusal(line.release(3)) == int32_t(E::StopLineRefusal::TIME));
    CHECK(refusal(line.release(2)) == int32_t(E::StopLineRefusal::TIME));
    CHECK(!b.run && !b.runRaises);
    // The ESP owner rechecks a healthy no-gap line at command dispatch in the same pass.
    CHECK(line.service(3, true, false) && line.release(3) && b.run);
    CHECK(line.stop(E::StopLineCause::REQUEST, 4));
    CHECK(refusal(line.release(4)) == int32_t(E::StopLineRefusal::TIME));
    CHECK(!b.run && b.runRaises == 1);
}
void releaseAtServiceGap() {
    scenario = "without WDI a configured gap ages from service, even after a later STOP write";
    Board b;
    E::StopLine line(pins(b, false, false), timing(0, GAP));
    CHECK(line.begin(0) && line.service(0, true));
    CHECK(line.release(GAP - 1) && b.run);
    CHECK(line.stop(E::StopLineCause::REQUEST, GAP - 1));
    CHECK(refusal(line.release(GAP)) == int32_t(E::StopLineRefusal::TIME));
    CHECK(!b.run && b.runRaises == 1);
    CHECK(line.service(GAP, true) && !b.run && line.release(GAP));
    CHECK(line.service(2 * GAP, true) && !b.run && b.runRaises == 2);
    CHECK(line.status().cause == E::StopLineCause::WATCHDOG_GAP && line.status().trips == 1);
}
void queuedReleaseGeneration() {
    scenario = "STOP attempts and failed permit samples supersede queued RUN";
    Board b;
    E::StopLine line(pins(b), timing());
    CHECK(line.begin(0) && line.service(0, true));
    CHECK(line.releaseGeneration() == UINT64_MAX); // No two WDI edges yet.
    const auto now = warm(line, HALF);
    const auto first = line.releaseGeneration();
    CHECK(first != UINT64_MAX);
    b.permit = false;
    CHECK(line.service(now, true) && line.releaseGeneration() == UINT64_MAX);
    b.permit = true;
    CHECK(line.service(now, true) && line.releaseGeneration() != first);
    const auto next = line.releaseGeneration();
    b.runFails = true;
    CHECK(!line.stop(E::StopLineCause::GROUP_STOP, now));
    CHECK(line.status().stopGeneration != next && line.releaseGeneration() == UINT64_MAX);
    b.runFails = false;
    const auto later = warm(line, now);
    CHECK(line.releaseGeneration() != UINT64_MAX && !b.runRaises);
    // Seed the last usable generation on the non-const test object.
    const_cast<E::StopLineStatus&>(line.status()).stopGeneration = UINT64_MAX - 1;
    CHECK(line.stop(E::StopLineCause::REQUEST, later) && line.releaseGeneration() == UINT64_MAX);
    CHECK(line.stop(E::StopLineCause::REQUEST, later) && line.releaseGeneration() == UINT64_MAX);
    CHECK(!line.status().trips && !b.runRaises);
}
void edgeAge() {
    scenario = "an old last edge trips although each service gap is short";
    Board b;
    E::StopLine line(pins(b, true, false), timing());
    CHECK(line.begin(0));
    uint64_t t = warm(line, 0);
    CHECK(line.release(t));
    CHECK(line.service(t + HALF - 1, true) && line.status().state == E::StopLineState::RELEASED); // Not due.
    // Service gap GAP - HALF + 1 < GAP, but the chip has seen no edge for GAP.
    CHECK(line.service(t + GAP, true) && !b.run && line.status().cause == E::StopLineCause::WATCHDOG_GAP);
}
void begunUnknown() {
    scenario = "a failed boot write is UNKNOWN and every service writes stop";
    Board b;
    b.runFails = true;
    E::StopLine line(pins(b, false, false), E::StopLineConfig());
    CHECK(!line.begin(0) && line.status().state == E::StopLineState::UNKNOWN);
    CHECK(line.status().cause == E::StopLineCause::BOOT);
    b.runFails = false;
    CHECK(line.service(1, true) && line.status().state == E::StopLineState::STOPPED);
    // Without a pulse or gap, release needs only a healthy recent service.
    CHECK(line.release(1) && b.run);
    CHECK(line.service(1000000000, true) && line.status().state == E::StopLineState::RELEASED);
    CHECK(line.service(1000000001, false) && !b.run && line.status().cause == E::StopLineCause::UNHEALTHY);
}
void names() {
    scenario = "stable console names";
    CHECK(std::string(E::stopLineStateName(E::StopLineState::UNKNOWN)) == "unknown");
    CHECK(std::string(E::stopLineCauseName(E::StopLineCause::WATCHDOG_GAP)) == "watchdog-gap");
    CHECK(std::string(E::stopLineCauseName(static_cast<E::StopLineCause>(77))) == "invalid");
}
} // namespace

int main() {
    configuration();
    bootAndRelease();
    unhealthyRefusal();
    trips();
    gapBelowLimit();
    requestsAndFailures();
    begunUnknown();
    releasedTripWithFailedStop();
    timeAcrossCalls();
    releaseWithoutGapNeedsCurrentHealth();
    releaseAtServiceGap();
    queuedReleaseGeneration();
    edgeAge();
    names();
    std::printf("stop line: %u checks passed\n", checks);
}
