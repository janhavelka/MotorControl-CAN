// SPDX-License-Identifier: MIT
// Selected coordinate configurations used by both the numeric and axis session tests.
#pragma once
#include <MotorControlCAN/Axis.h>
#include <MotorControlCAN/Capabilities.h>

namespace AxisContrast {
struct Configuration {
    uint32_t profile;
    MotorControlCAN::MotorKind motor;
    uint32_t commandUnitsPerTurn;
    MotorControlCAN::ScaleSource scaleSource;
};
// N5 manual v3.3.0 pp38,62-64: configured tenths of degrees, 1:1 gearing.
// The EPOS4 rel13740 increment scale is an illustrative selection (pp221,234).
// Profile identifiers belong only to the application fixtures.
constexpr Configuration n5Stepper = {17, MotorControlCAN::MotorKind::STEPPER, 3600,
                                     MotorControlCAN::ScaleSource::DOCUMENTED};
constexpr Configuration n5Bldc = {17, MotorControlCAN::MotorKind::BLDC, 3600,
                                  MotorControlCAN::ScaleSource::DOCUMENTED};
constexpr Configuration epos = {23, MotorControlCAN::MotorKind::UNKNOWN, 8192,
                                MotorControlCAN::ScaleSource::ASSUMED};

inline MotorControlCAN::AxisConfig axis(const Configuration& selected,
                                        const MotorControlCAN::Binding& binding) {
    namespace M = MotorControlCAN;
    M::AxisConfig result;
    result.binding = binding;
    result.binding.endpoint.profile = selected.profile;
    result.originKnown = true;
    result.originSource = M::ScaleSource::ASSUMED;
    result.units.commandStepsPerMotorTurn = M::UnitScale(selected.commandUnitsPerTurn, 1,
                                                        selected.scaleSource);
    result.units.motorTurnsPerLoadTurn = M::UnitScale(1, 1, selected.scaleSource);
    return result;
}
} // namespace AxisContrast
