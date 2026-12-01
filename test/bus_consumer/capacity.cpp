// SPDX-License-Identifier: MIT
#ifdef TEST_WRONG_CAPACITY
// Simulate an application translation unit built with an incompatible layout.
#undef MOTORCONTROLCAN_OWNER_REQUESTS
#define MOTORCONTROLCAN_OWNER_REQUESTS 17
#endif
#include <Capacity.h>

bool capacitiesMatch() {
    using MotorControlCAN::CANOPEN::AdapterCapacity;
#if !defined(__GNUC__) && !defined(__clang__)
    // This toolchain does not provide the header's automatic used reference.
    MotorControlCAN::CANOPEN::ConfiguredCapacityTag::check();
#endif
    return AdapterCapacity::SDO_CHANNELS == 3 && AdapterCapacity::OWNER_REQUESTS == 9 &&
           AdapterCapacity::OWNER_PRODUCERS == 8 && AdapterCapacity::PDO_ROUTES == 5 &&
           AdapterCapacity::DISCOVERY_TARGETS == 1;
}
