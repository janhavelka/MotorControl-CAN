// SPDX-License-Identifier: MIT
#include <LichuanAxisProfile.h>

bool capacitiesMatch();
int main() {
    namespace M = MotorControlCAN;
    namespace O = MotorControlCANOwner;
    M::CANOPEN::SdoClient services;
    O::CanBusOwner owner(services, O::Transport{}, 73);
    O::LichuanAxisSession native(owner);
    O::LichuanAxisInputs inputs;
    O::LichuanAxisProfile lichuan(native, inputs);
    M::AxisSession axis(lichuan);
    const M::Status result = axis.prepareEnable(10000, 0);
    return capacitiesMatch() && result.code == M::Err::UNSUPPORTED && !native.isOpen() ? 0 : 1;
}
