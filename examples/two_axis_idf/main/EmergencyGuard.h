// SPDX-License-Identifier: MIT
#pragma once
#include <TwaiAdapter.h>

namespace TwoAxisExample {
namespace M = MotorControlCAN;
namespace C = M::CANOPEN;

struct EmergencyGuard {
    C::NetworkRoute route;
    uint32_t handledCount = 0;
    uint64_t handledThroughUs = 0;
    bool possibleFault = false;

    bool matches(const C::NetworkRoute& observed) const {
        return route.generation == observed.generation &&
               M::sameBinding(route.binding, observed.binding) &&
               route.heartbeatId == observed.heartbeatId && route.emcyId == observed.emcyId;
    }

    void observe(const C::NodeSnapshot* node, uint64_t at) {
        if (possibleFault)
            return;
        if (!node || !matches(node->route) || node->exhausted ||
            node->emcyCount == UINT32_MAX || node->emcyCount < handledCount) {
            possibleFault = true;
            return;
        }
        if (node->emcyCount == handledCount)
            return;
        // The latest record can account for only one new event. An older
        // event can increase the count without replacing the retained zero.
        const auto& time = node->emcyTime;
        uint64_t first = 0, last = 0;
        if (node->emcyCount - handledCount != 1 || node->emcy.errorCode ||
            node->emcy.kind != C::NetworkEventKind::EMCY || !matches(node->emcy.route) ||
            time.generation != route.generation || time.processedUs > at ||
            !C::observationTimeBounds(time, first, last) || first <= handledThroughUs) {
            possibleFault = true;
            return;
        }
        handledCount = node->emcyCount;
        handledThroughUs = last;
    }
};

} // namespace TwoAxisExample
