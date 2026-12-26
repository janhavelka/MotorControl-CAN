// SPDX-License-Identifier: MIT
#include <MotorControlCAN/profiles/lichuan_c/DriverSettings.h>
#include <cinttypes>
#include <cstdio>

namespace M = MotorControlCAN;
namespace C = MotorControlCAN::CANOPEN;
namespace L = MotorControlCAN::LICHUAN_C;
namespace {
struct SyntheticValue {
    uint16_t index;
    uint8_t subindex, width;
    uint32_t raw;
};
// Fixture values demonstrate U32 ramp times, including an unqualified raw value.
const SyntheticValue values[] = {{0x6081, 0, 4, 1234}, {0x6083, 0, 4, 250}, {0x6084, 0, 4, 2001}};
L::ReadTarget syntheticTarget() {
    L::ReadTarget t;
    t.channel.binding.logicalAxisId = 9;
    t.channel.binding.endpoint.profile = 1;
    t.channel.binding.endpoint.address = 17;
    t.channel.binding.bindingGeneration = 2;
    t.channel.binding.configurationGeneration = 3;
    t.channel.clientToServerId = 0x651;
    t.channel.serverToClientId = 0x5d1;
    t.nodeGeneration = 4;
    return t;
}
bool checked(M::Status status, const char* operation) {
    if (status)
        return true;
    std::fprintf(stderr, "%s: %s (%" PRId32 "): %s\n", operation, M::errToString(status.code),
                 status.detail, status.msg);
    return false;
}
// Only synthetic evidence is supplied here. Each live action word or 605D upload needs a one-use owner grant.
bool observe(L::DriverContext& context, const L::ReadTarget& target, uint64_t now,
             const SyntheticValue& value) {
    L::PreparedRead work;
    if (!checked(L::nextDriver(context, now, work), "nextDriver"))
        return false;
    if (!work.ready || work.transfer.index != value.index ||
        work.transfer.subindex != value.subindex || work.transfer.size != value.width ||
        work.transfer.direction != C::SdoDirection::UPLOAD)
        return false;
    if ((value.index == 0x605d || value.index == 0x2301 || value.index == 0x2302) &&
        (!work.transfer.requireUploadReview || work.transfer.readEffect != C::SdoReadEffect::UNQUALIFIED))
        return false;
    // Production callers obtain this retained terminal from their sole service owner.
    C::SdoCompletion terminal;
    terminal.transfer = work.transfer;
    terminal.nodeGeneration = target.nodeGeneration;
    terminal.admittedUs = now;
    terminal.completedUs = now + 3;
    terminal.outcome = C::SdoOutcome::SUCCESS;
    terminal.queued = terminal.transmissionPossible = terminal.protocolAcknowledged = true;
    terminal.effectPossible = true;
    terminal.size = value.width;
    for (unsigned i = 0; i < value.width; ++i)
        terminal.data[i] = uint8_t(value.raw >> (8 * i));
    if (!checked(L::advanceDriver(context, terminal, now + 4), "advanceDriver"))
        return false;
    return true;
}
} // namespace
int main() {
    std::puts("Offline synthetic native settings read; no controller, stack or clock is opened.");
    std::puts("Route, generations, values, supplied times and qualified terminals are fixtures.");
    const L::ReadTarget target = syntheticTarget();
    L::ReadOptions options;
    options.responseTimeoutUs = 100;
    L::DriverContext context;
    if (!checked(L::prepareDriverRead(context, target, 1, 0, 1000, options,
                                      L::DriverGroup::MOTION_PARAMETERS),
                 "prepareDriverRead"))
        return 1;
    uint64_t now = 0;
    for (const SyntheticValue& value : values) {
        if (!observe(context, target, now, value))
            return 1;
        now += 10;
    }
    L::PreparedRead done;
    if (!checked(L::nextDriver(context, now, done), "terminal nextDriver") || done.ready)
        return 2;
    L::DriverObservation observed;
    if (!checked(L::getDriver(context, target, now, 1000, observed), "getDriver"))
        return 1;
    std::printf("Raw position speed=%" PRIu32 " rpm, ramp up=%" PRIu32 " ms, ramp down=%" PRIu32
                " ms\n",
                observed.positionSpeedRpm, observed.rampUpTimeMs, observed.rampDownTimeMs);
    std::printf("Acquisition interval=[%" PRIu64 ", %" PRIu64 "] us; skew=%" PRIu64 " us\n",
                observed.window.earliestUs, observed.window.latestUs, observed.window.skewUs);
    std::puts("Raw ramp-down 2001 ms remains observable; this read grants no write permission.");
    std::puts(
        "Upload effects, activation, coordinate scale and firmware applicability remain unknown.");
    if (context.read.state != M::ReadState::SUCCEEDED || observed.interpreted)
        return 2;

    // Separate operation with its own deadline and checked publication.
    const SyntheticValue halt = {0x605d, 0, 2, 0xfffe};
    if (!checked(L::prepareDriverRead(context, target, 2, now, 2000, options,
                                      L::DriverGroup::HALT_OPTION), "halt option") ||
        !observe(context, target, now, halt) ||
        !checked(L::getDriver(context, target, now + 4, 1000, observed), "getDriver"))
        return 1;
    std::printf("Raw halt option=%d (effect unknown)\n", int(observed.haltOptionRaw));
    if (observed.group != L::DriverGroup::HALT_OPTION || observed.haltOptionRaw != -2 ||
        observed.interpreted)
        return 2;

    const SyntheticValue alarm = {0x2301, 0, 2, 1};
    const SyntheticValue position = {0x2302, 0, 2, 0};
    now += 10;
    if (!checked(L::prepareDriverRead(context, target, 3, now, 2000, options,
                                      L::DriverGroup::ALARM_RESET), "alarm reset word") ||
        !observe(context, target, now, alarm) ||
        !checked(L::getDriver(context, target, now + 4, 1000, observed), "getDriver") ||
        observed.group != L::DriverGroup::ALARM_RESET || observed.alarmResetRaw != 1)
        return 1;
    std::printf("Raw alarm reset word=%u (clear unknown)\n", unsigned(observed.alarmResetRaw));
    now += 10;
    if (!checked(L::prepareDriverRead(context, target, 4, now, 2000, options,
                                      L::DriverGroup::POSITION_CLEAR), "position clear word") ||
        !observe(context, target, now, position) ||
        !checked(L::getDriver(context, target, now + 4, 1000, observed), "getDriver") ||
        observed.group != L::DriverGroup::POSITION_CLEAR || observed.positionClearRaw != 0)
        return 1;
    std::printf("Raw position clear word=%u (reference unknown)\n", unsigned(observed.positionClearRaw));
    return 0;
}
