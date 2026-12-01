// SPDX-License-Identifier: MIT
#include <MotorControlCAN/AxisSession.h>

namespace MotorControlCAN {
namespace {
Status invalidSelection() noexcept {
    return Status(Err::INVALID_CONFIG, static_cast<int32_t>(ActionError::ARGUMENT),
                  "unrecognized axis operation or selection");
}
} // namespace

Status AxisSession::supports(AxisOperation operation) const noexcept {
    if (operation > AxisOperation::READ_MODE)
        return invalidSelection();
    return table_.supports(profile_, operation);
}
Status AxisSession::start(const AxisInvocation& request) noexcept {
    const Status available = supports(request.operation);
    if (!available)
        return available;
    return table_.prepare(profile_, request);
}
Status AxisSession::prepareEnable(uint64_t deadlineUs, uint64_t nowUs) noexcept {
    return start({AxisOperation::ENABLE, nullptr, nullptr, nullptr, deadlineUs, nowUs});
}
Status AxisSession::prepareRelease(uint64_t deadlineUs, uint64_t nowUs) noexcept {
    return start({AxisOperation::RELEASE, nullptr, nullptr, nullptr, deadlineUs, nowUs});
}
Status AxisSession::prepareMoveAbsolute(const MoveRequest& request,
                                      uint64_t deadlineUs, uint64_t nowUs) noexcept {
    return start({AxisOperation::MOVE_ABSOLUTE, &request, nullptr, nullptr, deadlineUs, nowUs});
}
Status AxisSession::prepareMoveRelative(const MoveRequest& request,
                                      uint64_t deadlineUs, uint64_t nowUs) noexcept {
    return start({AxisOperation::MOVE_RELATIVE, &request, nullptr, nullptr, deadlineUs, nowUs});
}
Status AxisSession::prepareMoveAngle(const MoveRequest& request,
                                   uint64_t deadlineUs, uint64_t nowUs) noexcept {
    return start({AxisOperation::MOVE_ANGLE, &request, nullptr, nullptr, deadlineUs, nowUs});
}
Status AxisSession::prepareVelocity(const FiniteVelocityRequest& request,
                                  uint64_t deadlineUs, uint64_t nowUs) noexcept {
    return start({AxisOperation::VELOCITY, nullptr, &request, nullptr, deadlineUs, nowUs});
}
Status AxisSession::prepareHome(const AxisHomeRequest& request,
                              uint64_t deadlineUs, uint64_t nowUs) noexcept {
    return start({AxisOperation::HOME, nullptr, nullptr, &request, deadlineUs, nowUs});
}
Status AxisSession::prepareReadFeedback(uint64_t deadlineUs, uint64_t nowUs) noexcept {
    return start({AxisOperation::READ_FEEDBACK, nullptr, nullptr, nullptr, deadlineUs, nowUs});
}
Status AxisSession::prepareReadMode(uint64_t deadlineUs, uint64_t nowUs) noexcept {
    return start({AxisOperation::READ_MODE, nullptr, nullptr, nullptr, deadlineUs, nowUs});
}
Status AxisSession::prepareModeSelect(AxisMode mode, uint64_t deadlineUs, uint64_t nowUs) noexcept {
    AxisOperation operation;
    switch (mode) {
    case AxisMode::POSITION: operation = AxisOperation::SELECT_POSITION; break;
    case AxisMode::VELOCITY: operation = AxisOperation::SELECT_VELOCITY; break;
    case AxisMode::HOMING: operation = AxisOperation::SELECT_HOMING; break;
    default: return invalidSelection();
    }
    return start({operation, nullptr, nullptr, nullptr, deadlineUs, nowUs});
}
Status AxisSession::prepareStop(AxisStopKind kind, uint64_t deadlineUs, uint64_t nowUs) noexcept {
    if (kind != AxisStopKind::HALT && kind != AxisStopKind::QUICK_STOP)
        return invalidSelection();
    const AxisOperation operation = kind == AxisStopKind::HALT ? AxisOperation::HALT : AxisOperation::QUICK_STOP;
    return start({operation, nullptr, nullptr, nullptr, deadlineUs, nowUs});
}
Status AxisSession::inspect(AxisOperation operation, AxisOperationResult& output) const noexcept {
    if (operation > AxisOperation::READ_MODE)
        return invalidSelection();
    AxisOperationResult result;
    const Status status = table_.inspect(profile_, operation, result);
    if (status)
        output = result;
    return status;
}
Status AxisSession::getFeedback(AxisFeedback& output) const noexcept {
    AxisFeedback feedback;
    const Status status = table_.getFeedback(profile_, feedback);
    if (status)
        output = feedback;
    return status;
}
Status AxisSession::getMode(AxisMode& output) const noexcept {
    AxisMode mode = AxisMode::UNKNOWN;
    const Status status = table_.getMode(profile_, mode);
    if (status)
        output = mode;
    return status;
}
} // namespace MotorControlCAN
