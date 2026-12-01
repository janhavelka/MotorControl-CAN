// SPDX-License-Identifier: MIT
#include <SdoClient.h>

bool capacitiesMatch();
int main() {
    using namespace MotorControlCAN::CANOPEN;
    SdoClient services;
    SdoChannel route;
    route.binding.logicalAxisId = 41;
    route.binding.endpoint.profile = 2;
    route.binding.endpoint.address = 7;
    route.binding.bindingGeneration = 1;
    route.binding.configurationGeneration = 1;
    route.clientToServerId = 0x607;
    route.serverToClientId = 0x587;
    const unsigned slot = 2; // Third configured slot exceeds the default capacity.
    if (!capacitiesMatch() || !services.configure(slot, route, false, true))
        return 1;
    const SdoChannel* saved = services.channel(slot);
    return saved && saved->binding.logicalAxisId == 41 && saved->serverToClientId == 0x587 ? 0 : 2;
}
