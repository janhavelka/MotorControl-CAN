// SPDX-License-Identifier: MIT
// Native-only port for examples/minimal_axis. It runs the library on a synthetic server.
#include "Board.h"
#include <cstdio>
#include <cstdlib>
static const bool asyncTraffic = false;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); std::abort(); } } while (false)
#include "MoveRig.h"

namespace Board {
namespace M = MotorControlCAN;
namespace O = MotorControlCANOwner;
namespace L = M::LICHUAN_C;
using Op = M::AxisOperation;
namespace {
struct FakeBoard {
    MoveRig::Rig rig;
    L::ReadContext read;
    L::ReadOptions reads = MoveRig::reads();
    L::ActionOptions action;
    L::EnableEvidence enable;
    L::MoveOptions move;
    L::MoveProfile setup = MoveRig::profile();
    L::MoveEvidence proof = MoveRig::evidence();
    O::LichuanStopPolicy stop;
    O::LichuanAxisInputs inputs;
    O::LichuanAxisProfile axis;
    FakeBoard() : axis(rig.a, inputs) {
        rig.open();
        rig.readIdentity();
        rig.serviceSession = false;
        rig.drive.followEnable = true;
        action.service = reads;
        action.observationIntervalUs = 1000;
        action.maximumAgeUs = (MoveRig::QUEUE + MoveRig::RESPONSE) * 9;
        action.commandIntervalUs = L::ENABLE_WORD_INTERVAL_US;
        stop.options.service = reads;
        stop.options.observationIntervalUs = 1000;
        stop.options.maximumAgeUs = MoveRig::LEAD;
        inputs.readStorage = &read;
        inputs.readOptions = &reads;
        inputs.maximumReadAgeUs = MoveRig::LEAD;
        inputs.actionOptions = &action;
        inputs.state = &rig.state;
        inputs.identity = &rig.identity;
        inputs.axis = &rig.one.coordinates;
        inputs.move = &proof;
        inputs.moveProfile = &setup;
        inputs.moveOptions = &move;
        inputs.stop = &stop;
        inputs.enable = &enable;
    }
};
FakeBoard& board() { static FakeBoard desktop; return desktop; }
}
O::LichuanAxisProfile& profile() { return board().axis; }
uint64_t nowUs() { return board().rig.now; }
uint64_t deadlineUs() { return nowUs() + MoveRig::LEAD; }
M::MoveRequest target() { return MoveRig::moveRequest(); }
void serviceOwner() { board().rig.step(); }
bool acquire(Op operation) {
    auto& b = board();
    auto& rig = b.rig;
    rig.readState(rig.state, operation == Op::MOVE_ABSOLUTE || operation == Op::HALT ?
                              MoveRig::STATE_MASK : MoveRig::ENABLE_MASK);
    if (operation == Op::ENABLE) {
        // These witnesses describe only this synthetic server.
        b.enable.gate = L::EnableGate::ATTENDED_EXPERIMENT;
        b.enable.trial = 1;
        b.enable.start = L::EnableStart::NO_MOTION_WRITE_RECORDED;
        b.enable.powerUpShaft = L::ShaftObservation::FREE;
        b.enable.reviewed = true;
        b.enable.reviewedStatusword = MoveRig::IDLE_STATUS;
        b.enable.reviewedPositionTarget = 5000;
        b.enable.reviewedVelocityTarget = 120;
        b.enable.expiresUs = deadlineUs();
        b.enable.reservation = rig.reservation();
        b.enable.operation = rig.a.nextOperation();
    } else if (operation == Op::MOVE_ABSOLUTE) {
        b.move = rig.moveOptions();
    } else if (operation == Op::HALT) {
        b.stop.deadlineUs = deadlineUs();
    } else if (operation == Op::RELEASE) {
        rig.drive.followEnable = false;
        rig.drive.followRelease = true;
    } else {
        return false;
    }
    return rig.state.state == M::ReadState::SUCCEEDED;
}
}
