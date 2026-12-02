// SPDX-License-Identifier: MIT
// Host GPIO; supplied microsecond times. A write is electrical command evidence only.
#include "ApplicationIo.h"
#include <cstdio>
#include <cstdlib>

namespace {
using namespace MotorControlCANExample;
unsigned checks = 0;
#define CHECK(condition) do { ++checks; if (!(condition)) { \
    std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); std::abort(); \
} } while (false)

struct Board {
    bool level[16] = {}, openHigh[16] = {};
    bool failOutput = false, failRead = false;
    unsigned writes = 0;
    AppIoHooks hooks() {
        AppIoHooks h;
        h.context = this;
        h.valid = [](void*, int gpio, bool) { return gpio >= 0 && gpio < 16; };
        h.configureInput = [](void* ctx, int pin, bool pullHigh) {
            static_cast<Board*>(ctx)->openHigh[pin] = pullHigh;
            return true;
        };
        h.read = [](void* ctx, int pin, bool& high) {
            Board& b = *static_cast<Board*>(ctx);
            high = b.level[pin];
            return !b.failRead;
        };
        h.write = [](void* ctx, int pin, bool high) {
            Board& b = *static_cast<Board*>(ctx);
            ++b.writes;
            if (b.failOutput) return false;
            b.level[pin] = high;
            return true;
        };
        return h;
    }
};
ApplicationIoBoard config() {
    ApplicationIoBoard b;
    for (unsigned i = 0; i < 6; ++i) {
        b.inputs[i] = AppIoPin(static_cast<int>(i), i == 2 ? 0 : 1);
        b.debounceUs[i] = 10;
    }
    for (unsigned i = 0; i < 7; ++i)
        b.outputs[i] = AppIoPin(static_cast<int>(6 + i), i == 1 ? 0 : 1);
    b.logicalAxisId[0] = 42;
    b.logicalAxisId[1] = 24;
    b.brakeEngageUs[0] = b.brakeEngageUs[1] = 13;
    b.brakeReleaseUs[0] = b.brakeReleaseUs[1] = 11;
    b.responseBudgetUs[0] = 40;
    return b;
}
void validation() {
    auto b = config();
    Board gpio;
    ApplicationIo io;
    CHECK(b.usesPin(12) && !b.usesPin(-1) && !b.usesPin(13));
    b.inputs[0].gpio = b.outputs[3].gpio;
    CHECK(!io.begin(b, gpio.hooks(), 0) && !gpio.writes);
    b = config();
    b.brakeEngageUs[0] = UINT32_MAX;
    CHECK(!io.begin(b, gpio.hooks(), 0) && !gpio.writes);
    b = config();
    b.debounceUs[1] = UINT32_MAX;
    CHECK(!io.begin(b, gpio.hooks(), 0) && !gpio.writes);
    b = config();
    b.logicalAxisId[0] = 0;
    CHECK(!io.begin(b, gpio.hooks(), 0) && !gpio.writes);
    b.logicalAxisId[0] = b.logicalAxisId[1];
    CHECK(!io.begin(b, gpio.hooks(), 0));
    b = config();
    b.inputs[4].gpio = 99;
    CHECK(!io.begin(b, gpio.hooks(), 0));
    gpio.failOutput = true;
    CHECK(!io.begin(config(), gpio.hooks(), 0) && gpio.writes == 7);
    CHECK(!io.enablePermitted() && !io.setRelay(true));
    gpio.failOutput = false;
    CHECK(io.begin(config(), gpio.hooks(), 0));
    CHECK(!io.begin(config(), gpio.hooks(), 0));
    CHECK(io.slotForAxis(42) == 0 && io.slotForAxis(24) == 1 && io.slotForAxis(1) == -1);
    CHECK(gpio.openHigh[0] && !gpio.openHigh[1] && !gpio.openHigh[2]);
    CHECK(!gpio.level[6] && gpio.level[7] && !gpio.level[8]); // relay off, both brakes engaged
    CHECK(!io.enablePermitted() && !io.releaseBrake(0, true, 0));
    ApplicationIo unmapped;
    CHECK(unmapped.begin(ApplicationIoBoard(), AppIoHooks(), 0));
    CHECK(!unmapped.enablePermitted() && !unmapped.setRelay(true));
    CHECK(unmapped.beforeDisable(0, 0) && unmapped.motionPermitted(0, 0));
}
void inputsAndEvidence() {
    Board gpio;
    ApplicationIo io;
    gpio.level[1] = gpio.level[2] = true; // permit active, NC limit inactive
    CHECK(io.begin(config(), gpio.hooks(), 0));
    CHECK(!io.sample(0) && !io.enablePermitted());
    CHECK(io.sample(10) == 2 && io.enablePermitted());
    gpio.level[0] = true;
    CHECK(!io.sample(11) && !io.stopButtonClear() && !io.enablePermitted());
    gpio.level[0] = false;
    CHECK(!io.sample(15) && !io.stopButtonClear());
    gpio.level[0] = true;
    CHECK(!io.sample(20) && !io.sample(29) && io.sample(30) == 1);
    CHECK(io.evidence(AppInput::STOP_BUTTON).edgeUs == 20 && !io.sample(31));
    io.recordRequest(AppInput::STOP_BUTTON, 0, 31);
    CHECK(io.evidence(AppInput::STOP_BUTTON).terminal && !io.evidence(AppInput::STOP_BUTTON).standstill);

    gpio.level[0] = false;
    gpio.level[1] = false;
    CHECK(!io.sample(35) && !io.enablePermitted());
    gpio.level[1] = true;
    CHECK(!io.sample(36) && !io.enablePermitted());
    CHECK(!io.sample(45) && !io.enablePermitted());
    CHECK(!io.sample(46) && io.enablePermitted());

    gpio.level[2] = false;
    CHECK(!io.sample(50) && !io.sample(59));
    CHECK(io.sample(60) == (1u << 2) && !io.motionPermitted(0, 60));
    const auto role = AppInput::LIMIT_0;
    const auto& e = io.evidence(role);
    CHECK(e.edge && e.edgeUs == 50 && !e.requested && !e.tx && !e.standstill);
    io.recordRequest(role, 7, 61);
    CHECK(e.requested && e.token == 7 && !e.tx);
    io.recordTx(role, 99, 65); // another transaction settled on the occupied channel
    io.recordTx(role, 7, 59);  // pre-admission evidence
    CHECK(!e.tx);
    io.recordTx(role, 7, 80);
    io.recordTx(role, 7, 81);
    CHECK(e.tx && e.txUs == 80 && !e.terminal && !e.standstill);
    io.recordTerminal(role, 7, true, 106);
    CHECK(e.standstill && e.terminalUs == 106 && e.budgetExceeded);
    gpio.level[2] = true;
    CHECK(!io.sample(107) && !io.sample(117));
    gpio.level[2] = false;
    CHECK(!io.sample(120) && io.sample(130) == (1u << 2));
    io.recordRequest(role, 8, 131);
    io.recordTerminal(role, 7, true, 132); // late evidence for retired assertion
    io.recordTerminal(role, 8, false, 150); // failed delivery
    CHECK(e.terminal && !e.standstill && !e.tx && !e.budgetExceeded);
    io.recordTx(role, 8, 151);
    CHECK(!e.tx);
    gpio.failRead = true;
    const unsigned failed = io.sample(160);
    CHECK((failed & 1u) && !(failed & (1u << 2)) && !io.enablePermitted());
    CHECK(!io.input(AppInput::STOP_BUTTON).known && !io.sample(161));
    gpio.failRead = false;
    CHECK(!io.sample(162) && !io.stopButtonClear());
    CHECK(io.sample(172) == 2 && io.stopButtonClear());
    io.sample(100); // reversed owner time invalidates qualified inputs
    CHECK(!io.enablePermitted() && !io.stopButtonClear());
}
void outputs() {
    Board gpio;
    ApplicationIo io;
    gpio.level[1] = gpio.level[2] = true;
    CHECK(io.begin(config(), gpio.hooks(), 0));
    io.sample(0);
    io.sample(10);
    CHECK(!io.releaseBrake(0, false, 10));
    CHECK(!io.releaseBrake(0, true, 10)); // No torque while the fitted supply relay is off.
    CHECK(!io.beforeDisable(0, 12) && io.beforeDisable(0, 13));
    CHECK(io.setRelay(true) && gpio.level[6]);
    CHECK(io.releaseBrake(0, true, 14) && !gpio.level[7]);
    CHECK(!io.motionPermitted(0, 24) && io.motionPermitted(0, 25));
    gpio.failOutput = true;
    CHECK(!io.beforeDisable(0, 26) && !io.output(AppOutput::BRAKE_0).known);
    CHECK(!io.motionPermitted(0, 26));
    gpio.failOutput = false;
    CHECK(!io.beforeDisable(0, 27) && gpio.level[7]);
    CHECK(!io.beforeDisable(0, 39) && io.beforeDisable(0, 40));
    CHECK(io.releaseBrake(1, true, 41) && gpio.level[8]);
    CHECK(!io.setRelay(false) && !gpio.level[8] && gpio.level[6]);
    io.sample(54);
    CHECK(io.setRelay(false) && !gpio.level[6]);
    CHECK(io.setLeds(true, false, true, true));
    CHECK(gpio.level[9] && !gpio.level[10] && gpio.level[11] && gpio.level[12]);
    const unsigned writes = gpio.writes;
    CHECK(io.setLeds(true, false, true, true) && writes == gpio.writes);
}
} // namespace
int main() {
    validation();
    inputsAndEvidence();
    outputs();
    std::printf("application IO: %u checks passed\n", checks);
}
