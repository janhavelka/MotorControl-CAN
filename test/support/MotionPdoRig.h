// SPDX-License-Identifier: MIT
// Synthetic qualified motion reports on TPDO1 (state and inputs) and optional TPDO2 (feedback).
#pragma once
#include "SdoClient.h"
#include <MotorControlCAN/profiles/lichuan_c/Pdo.h>
#include <MotorControlCAN/profiles/lichuan_c/Reads.h>

namespace MotionPdoRig {
namespace C = MotorControlCAN::CANOPEN;
namespace L = MotorControlCAN::LICHUAN_C;

inline void install(C::SdoClient& services, const L::ReadTarget& t, uint64_t now, unsigned routeCount) {
    for (unsigned n = 0; n < routeCount; ++n) {
        C::PdoMap map;
        map.number = uint16_t(n + 1);
        map.count = n ? 2 : 4;
        if (n) {
            map.words[0] = 0x60640020;
            map.words[1] = 0x606c0020;
        } else {
            map.words[0] = 0x21000010;
            map.words[1] = 0x21010010;
            map.words[2] = 0x60410010;
            map.words[3] = 0x60610008;
        }
        C::PdoMapEvidence e;
        e.route.binding = t.channel.binding;
        e.route.generation = 1;
        e.route.cobId = n ? 0x281 : 0x181;
        const auto profile = L::pdoProfile(t.channel.binding.endpoint.profile);
        CHECK(C::validatePdoMap(map, profile, e.route.layout));
        e.nodeGeneration = t.nodeGeneration;
        e.startedUs = e.observedUs = now;
        e.source = C::PdoMapSource::REVIEWED_CONFIGURATION;
        e.evidenceId = 51 + n;
        e.communicationKnown = true;
        e.cobIdParameter = e.route.cobId;
        e.transmissionType = 255;
        CHECK(services.configurePdo(uint8_t(n), 0, e, profile, C::PdoObserver(), now));
        C::PdoQualification q;
        q.route = e.route;
        q.nodeGeneration = t.nodeGeneration;
        q.establishedUs = now;
        q.basis = C::PdoSampleBasis::PRODUCER_AND_INGRESS_RETIRED;
        q.evidenceId = 53 + n;
        CHECK(services.qualifyPdo(uint8_t(n), q, now));
    }
}
} // namespace MotionPdoRig
