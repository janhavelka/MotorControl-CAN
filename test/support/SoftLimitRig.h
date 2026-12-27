// SPDX-License-Identifier: MIT
// Synthetic uploads and post-home evidence shared by classification and owner admission tests.
#pragma once
#include <MotorControlCAN/profiles/lichuan_c/MotionLimits.h>

namespace SoftLimitRig {
namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
namespace L = M::LICHUAN_C;

struct Field {
    uint16_t index;
    uint8_t subindex;
    uint8_t width;
    uint32_t raw;
};

inline L::ReadOptions readOptions(bool measuredCount = false) {
    L::ReadOptions options;
    options.responseTimeoutUs = 100;
    if (measuredCount)
        options.countWidths = L::CountWidths::MEASURED_U16;
    return options;
}

inline C::SdoCompletion upload(const L::PreparedRead& work, const Field& field,
                               const L::ReadTarget& t, uint64_t now) {
    CHECK(work.ready && work.transfer.direction == C::SdoDirection::UPLOAD &&
          work.transfer.index == field.index && work.transfer.subindex == field.subindex &&
          work.transfer.size == field.width);
    C::SdoCompletion terminal;
    terminal.transfer = work.transfer;
    terminal.nodeGeneration = t.nodeGeneration;
    terminal.admittedUs = now;
    terminal.completedUs = now + 1;
    terminal.outcome = C::SdoOutcome::SUCCESS;
    terminal.queued = terminal.transmissionPossible = terminal.protocolAcknowledged =
        terminal.effectPossible = true;
    terminal.size = field.width;
    for (unsigned i = 0; i < field.width; ++i)
        terminal.data[i] = uint8_t(field.raw >> (8u * i));
    return terminal;
}

inline L::DriverContext readDriver(const L::ReadTarget& t, L::DriverGroup group, const Field* rows,
                                   unsigned count, uint64_t now, uint32_t operation = 19) {
    L::DriverContext context;
    CHECK(L::prepareDriverRead(context, t, operation, now, now + 1000,
                               readOptions(group == L::DriverGroup::SOFT_LIMITS), group));
    for (unsigned i = 0; i < count; ++i, now += 2) {
        L::PreparedRead work;
        CHECK(L::nextDriver(context, now, work));
        CHECK(L::advanceDriver(context, upload(work, rows[i], t, now), now + 1));
    }
    CHECK(context.read.state == M::ReadState::SUCCEEDED);
    return context;
}

inline L::DriverContext readLimits(const L::ReadTarget& t, uint16_t selector, uint64_t now,
                                   uint32_t operation = 20) {
    const Field rows[] = {{0x2202, 0, 2, selector}, {0x607d, 0, 2, 0},
                          {0x607d, 1, 4, uint32_t(-40)}, {0x607d, 2, 4, 90}};
    return readDriver(t, L::DriverGroup::SOFT_LIMITS, rows, 4, now, operation);
}

inline L::SoftLimitBinding binding(const L::ReadTarget& t, M::AxisConfig& axis,
                                   M::AxisReference& home, L::DriverSettingsContext& write) {
    // Future qualification fixture. The installed writer currently admits no post-home 1.
    // All reads are advanced from individual terminals; the synthetic write is local only.
    write.state = L::SettingsState::SUCCEEDED;
    write.outcome = M::ReadOutcome::SUCCESS;
    write.reservation.target = t;
    --write.reservation.target.channel.binding.configurationGeneration;
    write.reservation.model = L::SettingsModel::CL86_C;
    write.reservation.owner = 3;
    write.reservation.sequence = 5;
    write.reservation.generation = 9;
    write.reservation.acquiredUs = 60;
    write.operation = 27;
    write.requested[0] = 1;
    write.requested[2] = uint32_t(-40);
    write.requested[3] = 90;
    write.changed = write.confirmed = 1;
    write.startedUs = 100;
    write.acknowledgedUs[0] = 103;
    write.effectsPossible = true;
    write.readback = readLimits(t, 1, 110, write.operation);
    write.deadlineUs = write.readback.read.deadlineUs;
    write.servicedUs = write.readback.read.servicedUs;

    axis.binding = t.channel.binding;
    axis.softLimitsKnown = true;
    axis.softMinimum = -40;
    axis.softMaximum = 90;
    home.binding = axis.binding;
    home.referenceGeneration = axis.referenceGeneration;
    home.idle = home.stationary = home.nativeKnown = true;
    home.source = M::ScaleSource::QUALIFIED;
    home.basis = M::RelativeBasis::ACTUAL;
    home.observedUs = 90;
    home.nowUs = 300;
    L::SoftLimitBinding proof;
    proof.write = &write;
    proof.home = &home;
    proof.axis = &axis;
    return proof;
}
} // namespace SoftLimitRig
