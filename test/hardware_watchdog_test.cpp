// SPDX-License-Identifier: MIT
#include "HardwareWatchdog.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace E = MotorControlCANExample;
namespace M = MotorControlCAN;
namespace {
unsigned checks;
#define CHECK(condition) do { ++checks; if (!(condition)) { \
    std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); std::abort(); } } while (false)

const uint64_t HALF = 100000;
const uint64_t MIN_TIMEOUT = 1000000;

// Model the independent RUN output, the series gate and the timer clearing conditions of
// SP706R table 4 and figures 18/19. Advance its time even when nobody calls firmware.
struct Fake706 {
    uint64_t now = 0, clearedAt = 0;
    bool run = false, wdi = false, driven = false, timedOut = false, goodSupply = true;
    bool resetToEn = false, wdoToMr = false, lowWireSeen = false, failedStop = false;
    unsigned pulseWrites = 0, raises = 0, resets = 0;
    bool wdo() const { return goodSupply && !timedOut; }
    bool line() const { return wdo() && run; }
    void reset() {
        ++resets;
        timedOut = false;
        clearedAt = now;
        if (resetToEn) {
            run = false; // External pull-down while EN holds MCU outputs high impedance.
            driven = false;
        }
    }
    void at(uint64_t time) {
        now = time;
        if (goodSupply && driven && now - clearedAt >= MIN_TIMEOUT) {
            timedOut = true;
            lowWireSeen = !line();
            if (wdoToMr)
                reset();
        }
    }
    void supply(bool good) {
        goodSupply = good;
        if (!good)
            reset();
    }
    static M::Status writeRun(void* context, bool high) {
        auto& f = *static_cast<Fake706*>(context);
        if (!high && f.failedStop)
            return M::Status(M::Err::INVALID_CONFIG, 0, "fake RUN write failed");
        f.run = high;
        if (high)
            ++f.raises;
        return M::Ok();
    }
    static M::Status writeWdi(void* context, bool high) {
        auto& f = *static_cast<Fake706*>(context);
        ++f.pulseWrites;
        if (!f.driven || f.wdi != high) {
            f.clearedAt = f.now;
            f.timedOut = false;
        }
        f.driven = true;
        f.wdi = high;
        return M::Ok();
    }
    static M::Status readWdo(void* context, bool& result) {
        result = static_cast<Fake706*>(context)->wdo();
        return M::Ok();
    }
    static M::Status floatWdi(void* context) {
        auto& f = *static_cast<Fake706*>(context);
        CHECK(!f.run); // Clearing WDO must never raise the physical line.
        f.driven = false;
        f.timedOut = false;
        return M::Ok();
    }
    static void freeze(void* context) {
        auto& f = *static_cast<Fake706*>(context);
        CHECK(f.line()); // The CPU holds RUN high until external hardware intervenes.
        f.at(f.now + MIN_TIMEOUT);
        CHECK(f.lowWireSeen && !f.line());
    }
};

E::StopLineBoard pins(bool readback) {
    E::StopLineBoard b;
    b.runPin = 11;
    b.runLevel = 1;
    b.pulsePin = 12;
    b.permitPin = readback ? 13 : -1;
    b.permitLevel = readback ? 1 : -1;
    b.pulseHalfPeriodUs = HALF;
    b.tripGapUs = MIN_TIMEOUT;
    return b;
}
E::HardwareWatchdogBoard board(bool en, bool mr, bool readback) {
    E::HardwareWatchdogBoard b;
    b.chip = E::WatchdogChip::SP706REN_L_TR;
    b.minimumTimeoutUs = MIN_TIMEOUT;
    b.resetToEn = en;
    b.wdoToMr = mr;
    b.wdoReadback = readback;
    return b;
}
E::StopLinePins hooks(Fake706& f, bool readback) {
    E::StopLinePins p;
    p.context = &f;
    p.writeRun = Fake706::writeRun;
    p.writePulse = Fake706::writeWdi;
    p.readPermit = readback ? Fake706::readWdo : nullptr;
    return p;
}
E::StopLineConfig timing() {
    E::StopLineConfig t;
    t.pulseHalfPeriodUs = HALF;
    t.tripGapUs = MIN_TIMEOUT;
    return t;
}
E::WatchdogTrialHooks trials(Fake706& f) {
    E::WatchdogTrialHooks h;
    h.context = &f;
    h.attended = true;
    h.highImpedance = Fake706::floatWdi;
    h.freeze = Fake706::freeze;
    return h;
}
E::WatchdogHealth healthy(uint64_t now) {
    E::WatchdogHealth h;
    h.serviced = true;
    h.lastServiceUs = now;
    return h;
}
struct Fixture {
    Fake706 chip;
    E::StopLine line;
    E::HardwareWatchdog watchdog;
    Fixture(bool en, bool mr, bool readback)
        : line(hooks(chip, readback), timing()),
          watchdog(line, pins(readback), board(en, mr, readback), trials(chip)) {
        chip.resetToEn = en;
        chip.wdoToMr = mr;
        CHECK(watchdog.configured());
        CHECK(watchdog.begin(chip.now, false));
        CHECK(!chip.run && !watchdog.release(chip.now));
    }
    void warm() {
        const unsigned raises = chip.raises;
        for (int i = 0; i < 4; ++i) {
            chip.at(chip.now + HALF);
            CHECK(watchdog.service(chip.now, healthy(chip.now)));
            CHECK(!chip.line() && chip.raises == raises);
        }
    }
    void release() {
        warm();
        CHECK(watchdog.release(chip.now) && chip.line());
    }
};

void stalledOwner() {
    Fixture f(false, false, false);
    CHECK(f.watchdog.supplyDipUnobserved() && !f.watchdog.frozenRunPulse());
    f.release();
    const E::WatchdogHealth last = healthy(f.chip.now);
    const unsigned writes = f.chip.pulseWrites;
    f.chip.at(f.chip.now + HALF);
    CHECK(f.watchdog.service(f.chip.now, last) && f.chip.pulseWrites == writes);
    f.chip.at(last.lastServiceUs + MIN_TIMEOUT); // Frozen MCU still holds RUN high.
    CHECK(f.chip.run && !f.chip.line() && f.chip.timedOut);
    CHECK(f.watchdog.service(f.chip.now, healthy(f.chip.now)));
    CHECK(f.chip.wdo() && !f.chip.line() && !f.chip.run); // WDI clear after RUN fell.
    CHECK(f.line.status().cause == E::StopLineCause::WATCHDOG_GAP);
    f.release();
    const E::WatchdogHealth stale = healthy(f.chip.now);
    f.chip.at(f.chip.now + MIN_TIMEOUT);
    const unsigned before = f.chip.pulseWrites;
    CHECK(f.watchdog.service(f.chip.now, stale) && !f.chip.run && f.chip.pulseWrites == before);
    CHECK(!f.watchdog.release(f.chip.now));
}
void unhealthyChannelsAndAxes() {
    // On clock failure the owner can still report an unhealthy pass at the last known time.
    Fixture failedClock(false, false, true);
    failedClock.release();
    const auto at = failedClock.line.status().latestUs;
    const unsigned edges = failedClock.chip.pulseWrites;
    CHECK(failedClock.watchdog.service(at, E::WatchdogHealth()));
    CHECK(!failedClock.chip.run && failedClock.chip.pulseWrites == edges && !failedClock.watchdog.release(at));
    for (int i = 0; i < 4; ++i) {
        Fixture f(false, false, true);
        f.release();
        f.chip.at(f.chip.now + HALF);
        E::WatchdogHealth h = healthy(f.chip.now);
        if (i == 0) h.stuckChannel = true;
        if (i == 1) h.unrecoverableAxis = true;
        if (i == 2) h.serviced = false;
        if (i == 3) ++h.lastServiceUs;
        const unsigned before = f.chip.pulseWrites;
        CHECK(f.watchdog.service(f.chip.now, h));
        CHECK(!f.chip.run && f.chip.pulseWrites == before && !f.watchdog.release(f.chip.now));
        f.release();
    }
}
// An intervening health failure cannot make the last completed CAN pass new.
void repeatedPassAfterLoss() {
    enum Loss { NO_PASS, REGRESSION, FUTURE, STUCK, TRIAL };
    for (Loss loss : {NO_PASS, REGRESSION, FUTURE, STUCK, TRIAL}) {
        Fixture f(false, false, true);
        f.release();
        const auto last = healthy(f.chip.now);
        auto lost = last;
        if (loss == REGRESSION)
            --lost.lastServiceUs;
        else if (loss == FUTURE)
            lost.lastServiceUs = UINT64_MAX;
        else if (loss == STUCK)
            lost.stuckChannel = true;
        else if (loss == NO_PASS)
            lost.serviced = false;
        const auto pulses = f.chip.pulseWrites;
        if (loss == TRIAL) {
            CHECK(f.watchdog.trial(E::WatchdogTrial::HOLD, f.chip.now));
            CHECK(f.watchdog.trial(E::WatchdogTrial::RESUME, f.chip.now));
        } else {
            CHECK(f.watchdog.service(f.chip.now, lost));
        }
        CHECK(!f.chip.run && !f.watchdog.release(f.chip.now));
        f.chip.at(f.chip.now + HALF);
        CHECK(f.watchdog.service(f.chip.now, last));
        CHECK(f.chip.pulseWrites == pulses && !f.chip.run);
        CHECK(!f.line.status().healthy && !f.watchdog.release(f.chip.now));
        // A later completed pass can establish a new baseline. It takes
        // two more edges and a fresh explicit request to raise RUN.
        for (unsigned i = 1; i <= 3; ++i) {
            f.chip.at(f.chip.now + HALF);
            CHECK(f.watchdog.service(f.chip.now, healthy(f.chip.now)));
            CHECK(f.chip.pulseWrites == pulses + i && f.chip.raises == 1 && !f.chip.run);
            if (i < 3)
                CHECK(!f.watchdog.release(f.chip.now));
        }
        CHECK(f.watchdog.release(f.chip.now) && f.chip.line() && f.chip.raises == 2);
    }
}
void delayedPassAfterLoss(bool trial) {
    Fixture f(false, false, true);
    f.release();
    const auto pulses = f.chip.pulseWrites;
    const uint64_t lost = f.chip.now + 5 * HALF;
    f.chip.at(lost);
    if (trial) {
        CHECK(f.watchdog.trial(E::WatchdogTrial::HOLD, lost));
        CHECK(f.watchdog.trial(E::WatchdogTrial::RESUME, lost));
    } else {
        CHECK(f.watchdog.service(lost, E::WatchdogHealth()));
    }
    // These passes are newer than the last good one, but none follows the loss.
    for (unsigned i = 0; i < 3; ++i) {
        f.chip.at(f.chip.now + HALF);
        CHECK(f.watchdog.service(f.chip.now, healthy(lost - (2 - i) * HALF)));
    }
    CHECK(f.chip.pulseWrites == pulses && !f.watchdog.release(f.chip.now));
    // Last rejected sample arrived three half periods after the loss.
    // A genuinely newer pass still counts even with a longer delivery delay.
    for (unsigned i = 1; i <= 3; ++i) {
        f.chip.at(f.chip.now + HALF);
        CHECK(f.watchdog.service(f.chip.now, healthy(lost + i * HALF)));
        CHECK(f.chip.pulseWrites == pulses + i && !f.chip.run);
    }
    CHECK(f.watchdog.release(f.chip.now) && f.chip.line());
}
// A healthy pass can predate the GPIO service that uses it. Expire the
// owner evidence even when the last WDI edge remains within its budget.
void ownerAgeAtEquality() {
    Fixture f(false, false, false);
    for (unsigned i = 0; i < 3; ++i) {
        f.chip.at((i + 1) * HALF);
        CHECK(f.watchdog.service(f.chip.now, healthy(i * HALF)));
    }
    CHECK(f.chip.pulseWrites == 3 && !f.chip.run);
    const uint64_t expiry = 2 * HALF + MIN_TIMEOUT;
    f.chip.at(expiry - 1);
    CHECK(f.watchdog.release(f.chip.now) && f.chip.line());
    CHECK(f.line.stop(E::StopLineCause::REQUEST, f.chip.now));
    f.chip.at(expiry);
    CHECK(f.chip.wdo() && !f.watchdog.release(f.chip.now));
    CHECK(!f.watchdog.release(expiry - 1)); // A refusal cannot be undone by rolling the clock back.
    CHECK(!f.chip.run && f.chip.raises == 1 && f.chip.pulseWrites == 3);
}
void resetAndSupply() {
    Fixture en(true, true, false);
    en.release();
    en.chip.at(en.chip.now + MIN_TIMEOUT);
    CHECK(en.chip.lowWireSeen && en.chip.resets == 1 && en.chip.wdo() && !en.chip.line());
    CHECK(en.watchdog.begin(en.chip.now, true) && en.watchdog.resetReported());
    CHECK(!en.watchdog.release(en.chip.now));
    en.release();
    en.chip.supply(false);
    CHECK(!en.chip.wdo() && !en.chip.line());
    en.chip.supply(true);
    CHECK(en.chip.wdo() && !en.chip.line()); // WDO rises immediately, RUN stays pulled low.
    CHECK(en.watchdog.begin(en.chip.now, true));
    en.release();
    en.chip.reset();
    CHECK(en.chip.wdo() && !en.chip.run);
    CHECK(en.watchdog.begin(en.chip.now, true));
    en.warm();
    // A reboot can restart the MCU's clock while the external chip keeps time.
    const unsigned beforeBoot = en.chip.pulseWrites;
    CHECK(en.watchdog.begin(0, true) && !en.watchdog.release(0));
    CHECK(en.watchdog.service(0, healthy(0)));
    CHECK(en.chip.pulseWrites == beforeBoot + 1 && !en.watchdog.release(0));
    Fixture sampled(false, false, true);
    sampled.release();
    const auto previousService = healthy(sampled.chip.now);
    const unsigned previousWrites = sampled.chip.pulseWrites;
    sampled.chip.at(sampled.chip.now + 1);
    sampled.chip.supply(false);
    CHECK(sampled.chip.run && !sampled.chip.line()); // MCU survived, WDO currently low.
    CHECK(sampled.watchdog.service(sampled.chip.now, previousService));
    CHECK(sampled.chip.pulseWrites == previousWrites);
    CHECK(sampled.line.status().cause == E::StopLineCause::READBACK && !sampled.chip.run);
    sampled.chip.supply(true);
    CHECK(sampled.chip.wdo() && !sampled.chip.line());
    sampled.release();
}
void pulseOnlyWiring() {
    Fixture f(false, true, true);
    f.warm();
    CHECK(f.watchdog.frozenRunPulse() && !f.watchdog.release(f.chip.now));
    // Independent circuit counterexample: even a readback cannot retain this pulse on a frozen MCU.
    f.chip.run = true;
    f.chip.at(f.chip.now + MIN_TIMEOUT);
    CHECK(f.chip.lowWireSeen && f.chip.resets == 1 && f.chip.line());
}
void attendedTests() {
    Fixture f(false, false, true);
    f.release();
    CHECK(f.watchdog.trial(E::WatchdogTrial::HOLD, f.chip.now) && !f.chip.run);
    const unsigned before = f.chip.pulseWrites;
    f.chip.at(f.chip.now + MIN_TIMEOUT);
    CHECK(f.chip.timedOut && !f.chip.wdo());
    CHECK(f.watchdog.service(f.chip.now, healthy(f.chip.now)) && f.chip.pulseWrites == before);
    CHECK(!f.watchdog.release(f.chip.now));
    CHECK(f.watchdog.trial(E::WatchdogTrial::HIGH_IMPEDANCE, f.chip.now));
    CHECK(!f.chip.driven && f.chip.wdo() && !f.chip.line());
    f.chip.at(f.chip.now + 2 * MIN_TIMEOUT);
    CHECK(f.watchdog.service(f.chip.now, healthy(f.chip.now)) && !f.chip.driven);
    CHECK(f.watchdog.trial(E::WatchdogTrial::RESUME, f.chip.now));
    CHECK(!f.watchdog.release(f.chip.now));
    f.release();
    f.chip.failedStop = true;
    CHECK(!f.watchdog.trial(E::WatchdogTrial::HIGH_IMPEDANCE, f.chip.now) && f.chip.driven);
    f.chip.failedStop = false;
    CHECK(f.watchdog.trial(E::WatchdogTrial::RESUME, f.chip.now));
    f.release();
    CHECK(f.watchdog.trial(E::WatchdogTrial::FREEZE, f.chip.now));
    CHECK(!f.chip.run && !f.chip.line());
}
void rejectedConfiguration() {
    Fake706 chip;
    E::StopLine line(hooks(chip, true), timing());
    E::HardwareWatchdogBoard config = board(false, false, true);
    config.minimumTimeoutUs = 1600000; // Typical used as a guarantee.
    E::HardwareWatchdog bad(line, pins(true), config, trials(chip));
    CHECK(!bad.configured() && !bad.begin(0, false) && !bad.release(0));
    CHECK(!bad.service(0, healthy(0)) && chip.pulseWrites == 0);
    config.minimumTimeoutUs = MIN_TIMEOUT;
    auto inverted = pins(true);
    inverted.permitLevel = 0;
    E::HardwareWatchdog wrongWdo(line, inverted, config, trials(chip));
    CHECK(!wrongWdo.configured() && !wrongWdo.begin(0, false));
    auto shared = pins(true);
    shared.permitPin = shared.runPin;
    E::HardwareWatchdog onRun(line, shared, config, trials(chip));
    CHECK(!onRun.configured() && !onRun.begin(0, false));
    shared.permitPin = shared.pulsePin;
    E::HardwareWatchdog onWdi(line, shared, config, trials(chip));
    CHECK(!onWdi.configured() && !onWdi.begin(0, false));
    E::HardwareWatchdog noTrials(line, pins(true), config, E::WatchdogTrialHooks());
    CHECK(noTrials.begin(0, false) && !noTrials.trial(E::WatchdogTrial::HOLD, 0));
    E::HardwareWatchdog noReadback(line, pins(false), config, trials(chip));
    CHECK(!noReadback.configured() && !noReadback.begin(0, false));
    E::StopLine missingHook(hooks(chip, false), timing());
    E::HardwareWatchdog unwired(missingHook, pins(true), config, trials(chip));
    CHECK(!unwired.configured());
    E::StopLineConfig late = timing();
    late.tripGapUs = 1600000;
    E::StopLine lateLine(hooks(chip, true), late);
    E::HardwareWatchdog mismatch(lateLine, pins(true), config, trials(chip));
    CHECK(!mismatch.configured());
}
} // namespace
int main() {
    stalledOwner();
    unhealthyChannelsAndAxes();
    repeatedPassAfterLoss();
    delayedPassAfterLoss(false);
    delayedPassAfterLoss(true);
    ownerAgeAtEquality();
    resetAndSupply();
    pulseOnlyWiring();
    attendedTests();
    rejectedConfiguration();
    std::printf("hardware watchdog: %u checks passed\n", checks);
}
