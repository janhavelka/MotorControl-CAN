// SPDX-License-Identifier: MIT
#include "Board.h"
#include <cstdio>

namespace M = MotorControlCAN;
using Op = M::AxisOperation;

// Called only by the single CAN owner. Admission and observed completion are separate checks.
static bool finish(M::AxisSession& axis, Op op, M::Status admission) {
    if (!admission) {
        std::fprintf(stderr, "operation %u refused before admission\n", unsigned(op));
        return false;
    }
    M::AxisOperationResult result;
    do {
        Board::serviceOwner();
        axis.service(Board::nowUs());
        if (!axis.inspect(op, result))
            return false;
    } while (result.state == M::ActionState::ACTIVE);
    if (result.state == M::ActionState::SUCCEEDED && result.completion == M::ActionCompletion::OBSERVED)
        return true;
    std::fprintf(stderr, "operation %u outcome %u execution %u completion %u\n",
        unsigned(op), unsigned(result.outcome), unsigned(result.execution), unsigned(result.completion));
    return false;
}

int main() {
    M::AxisSession axis(Board::profile());
    M::AxisMode mode;
    if (!finish(axis, Op::READ_MODE, axis.prepareReadMode(Board::deadlineUs(), Board::nowUs())) ||
        !axis.getMode(mode) || mode != M::AxisMode::POSITION)
        return 1;
    if (!Board::acquire(Op::ENABLE) ||
        !finish(axis, Op::ENABLE, axis.prepareEnable(Board::deadlineUs(), Board::nowUs())))
        return 2;
    if (!Board::acquire(Op::MOVE_ABSOLUTE) ||
        !finish(axis, Op::MOVE_ABSOLUTE, axis.prepareMoveAbsolute(Board::target(), Board::deadlineUs(), Board::nowUs())))
        return 3;
    if (!Board::acquire(Op::HALT) ||
        !finish(axis, Op::HALT, axis.prepareStop(M::AxisStopKind::HALT, Board::deadlineUs(), Board::nowUs())))
        return 4;
    if (!Board::acquire(Op::RELEASE) ||
        !finish(axis, Op::RELEASE, axis.prepareRelease(Board::deadlineUs(), Board::nowUs())))
        return 5;
    std::puts("Observed position mode, enable, move, halt and release on the simulated axis.");
    return 0;
}
