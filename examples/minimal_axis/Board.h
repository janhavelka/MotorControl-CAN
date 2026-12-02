// SPDX-License-Identifier: MIT
#pragma once
#include "LichuanAxisProfile.h"

// Host port in test/support/MinimalAxisBoard.cpp. An embedded port provides the same
// owner turn, clock and binding-specific observations from its configured interface.
namespace Board {
MotorControlCANOwner::LichuanAxisProfile& profile();
bool acquire(MotorControlCAN::AxisOperation operation);
void serviceOwner();
uint64_t nowUs();
uint64_t deadlineUs();
MotorControlCAN::MoveRequest target();
}
