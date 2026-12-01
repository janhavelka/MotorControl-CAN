// SPDX-License-Identifier: MIT
#include <IdfTwaiDriver.h>
#include <LichuanAxisProfile.h>

namespace M = MotorControlCAN;
namespace O = MotorControlCANOwner;
namespace T = MotorControlCANExample;

using Capacity = M::CANOPEN::AdapterCapacity;
static_assert(Capacity::SDO_CHANNELS == 3 && O::CanBusOwner::REQUESTS == 9 &&
              O::CanBusOwner::PRODUCERS == 6 && Capacity::PDO_ROUTES == 11 &&
              Capacity::DISCOVERY_TARGETS == 3, "application capacity differs from selected package layout");

namespace {
// Borrow stationary storage throughout the application. Construction and this
// capability query leave the controller stopped and admit no drive operation.
M::CANOPEN::SdoClient services;
T::IdfTwaiDriver driver;
T::TwaiAdapter adapter(services, driver.driver());
O::CanBusOwner owner(services, adapter.transport(), 1);
O::LichuanAxisSession binding(owner);
O::LichuanAxisInputs inputs;
O::LichuanAxisProfile profile(binding, inputs);
M::AxisSession axis(profile);
volatile M::Err capability;
}

#ifdef ARDUINO
void setup() { capability = axis.supports(M::AxisOperation::READ_MODE).code; }
void loop() {}
#else
extern "C" void app_main() { capability = axis.supports(M::AxisOperation::READ_MODE).code; }
#endif
