// SPDX-License-Identifier: MIT
// Checked fake uploads for suites whose motion scenario does not test input assignments.
#pragma once
#include <MotorControlCAN/profiles/lichuan_c/MotionLimits.h>

namespace MotionLimitsRig {
namespace M = MotorControlCAN;
namespace C = M::CANOPEN;
namespace L = M::LICHUAN_C;

const M::InputWiring unspecified[7] = {};

inline bool readDefaults(L::DriverContext& read, const L::ReadTarget& target, L::DriverGroup group,
                         uint64_t time, const uint16_t* functions = nullptr) {
    read = L::DriverContext();
    L::ReadOptions budgets;
    budgets.queueTimeoutUs = budgets.responseTimeoutUs = 1;
    if (time > uint64_t(INT64_MAX) - 4 ||
        !L::prepareDriverRead(read, target, 1, time, time + 4, budgets, group))
        return false;
    while (read.read.state == M::ReadState::ACTIVE) {
        L::PreparedRead work;
        if (!L::nextDriver(read, time, work) || !work.ready)
            return false;
        C::SdoCompletion response;
        response.transfer = work.transfer;
        response.nodeGeneration = target.nodeGeneration;
        response.admittedUs = response.completedUs = time;
        response.outcome = C::SdoOutcome::SUCCESS;
        response.queued = response.transmissionPossible = response.protocolAcknowledged =
            response.effectPossible = true;
        response.size = work.transfer.size;
        if (work.transfer.index == 0x2400) {
            if (!work.transfer.subindex) {
                response.data[0] = 15;
            } else if (functions && work.transfer.subindex >= 2 && work.transfer.subindex <= 8) {
                const uint16_t function = functions[work.transfer.subindex - 2];
                response.data[0] = uint8_t(function);
                response.data[1] = uint8_t(function >> 8);
            }
        }
        if (!L::advanceDriver(read, response, time))
            return false;
    }
    return read.read.state == M::ReadState::SUCCEEDED;
}

struct Evidence {
    L::DriveInputFacts inputs;
    L::DriverContext softLimits;
    L::MotionLimitOptions options;

    void capture(const L::ReadContext& state, const L::DriverContext* configuration = nullptr,
                 const M::InputWiring (&wiring)[7] = unspecified) {
        inputs = L::DriveInputFacts();
        options.inputs = &inputs;
        options.softLimits = &softLimits;
        L::DriverContext emptyInputs;
        if (!readDefaults(softLimits, state.target, L::DriverGroup::SOFT_LIMITS, state.startedUs))
            return;
        if (!configuration) {
            if (!readDefaults(emptyInputs, state.target, L::DriverGroup::IO_INPUT_CONFIGURATION,
                              state.startedUs))
                return;
            configuration = &emptyInputs;
        }
        const uint64_t time = state.servicedUs > configuration->read.servicedUs
                                  ? state.servicedUs : configuration->read.servicedUs;
        // A malformed state remains malformed; only a checked projection can produce current facts.
        L::getDriveInputFacts(*configuration, state, state.target, wiring, time,
                              uint64_t(INT64_MAX), inputs);
    }

    template <class Options>
    Options attach(Options policy, const L::ReadContext& state,
                   const L::DriverContext* configuration = nullptr,
                   const M::InputWiring (&wiring)[7] = unspecified) {
        if (!policy.limits) {
            capture(state, configuration, wiring);
            policy.limits = &options;
        }
        return policy;
    }
};
} // namespace MotionLimitsRig
