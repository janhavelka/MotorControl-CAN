// SPDX-License-Identifier: MIT
#include "ApplicationIo.h"
#include "CanRuntimeMotion.h"
#include "HardwareWatchdog.h"
#include <MotorControlCAN/profiles/lichuan_c/State.h>

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace L = M::LICHUAN_C;

bool CanRuntimeMotion::beginBoardPass(uint64_t& now) noexcept {
    if (!console_.platform_.nowUs(now)) {
        if (auto* line = console_.stopLine_)
            line->service(line->status().latestUs, false);
        return false;
    }
    sampleBoardInputs(now);
    return true;
}

void CanRuntimeMotion::serviceBoardOutputs(WatchdogHealth health) noexcept {
    auto* line = console_.stopLine_;
    uint64_t now = line ? line->status().latestUs : 0;
    if (!console_.platform_.nowUs(now))
        health.serviced = false;
    const bool healthy = health.serviced && !health.stuckChannel && !health.unrecoverableAxis;
    if (console_.watchdog_)
        console_.watchdog_->service(now, health);
    else if (line)
        line->serviceOwner(now, health.lastServiceUs, healthy);
    updateBoardLeds(healthy && (!line || line->status().healthy), now);
}

void CanRuntimeMotion::sampleBoardInputs(uint64_t now) noexcept {
    ApplicationIo* io = console_.boardIo_;
    if (!io) return;
    const unsigned edges = io->sample(now);
    for (unsigned i = 0; i < 6; ++i) {
        if (!(edges & (1u << i))) continue;
        const AppInput role = static_cast<AppInput>(i);
        CanCommand command;
        command.id.source = CanSource::BOARD_IO;
        command.id.requestId = i + 1;
        command.fast = true;
        // The application permits up to ten seconds for the request to settle. The
        // physical response budget is a separate measurement from the raw input edge.
        command.deadlineUs = now < uint64_t(INT64_MAX) - 10000000 ? now + 10000000 : uint64_t(INT64_MAX);
        if (role == AppInput::STOP_BUTTON) {
            if (console_.stopLine_) console_.stopLine_->stop(StopLineCause::GROUP_STOP, now);
            for (unsigned slot = 0; slot < 2; ++slot) io->engageBrake(slot, now);
            command.kind = CanCommandKind::GROUP_STOP;
        } else if (i >= 2) {
            io->engageBrake((i - 2) / 2, now);
            command.kind = CanCommandKind::STOP;
            const uint32_t axisId = io->board().logicalAxisId[(i - 2) / 2];
            for (unsigned lane = 0; lane < CAN_RUNTIME_AXES; ++lane) {
                L::ReadTarget target;
                if (boundTarget(lane, target) && target.channel.binding.logicalAxisId == axisId) {
                    command.channel = uint8_t(lane);
                    command.binding = target.channel.binding;
                    command.nodeGeneration = target.nodeGeneration;
                    break;
                }
            }
        } else continue;
        CanIdentity id;
        if (canRuntimeSubmit(ingress_, command, now, id) == CanAdmission::ACCEPTED)
            inputStops_[i] = id;
        io->recordRequest(role, id.token, now);
    }
}

void CanRuntimeMotion::recordInputAttempt(const CanCommand& c, const MotionStopResult& stop) noexcept {
    if (!console_.boardIo_ || !c.id.requestId || c.id.requestId > 6) return;
    const auto role = static_cast<AppInput>(c.id.requestId - 1);
    const StopAttempt* attempts[] = {&stop.sequenced, &stop.firstBestEffort, &stop.bestEffort};
    for (const auto* a : attempts)
        if (a->commandPresent && a->command.transmissionConfirmed)
            console_.boardIo_->recordTx(role, c.id.token, a->command.firstTxReportUs);
    if (c.kind == CanCommandKind::STOP && (stop.result.state == M::ActionState::FAILED ||
                                          stop.result.state == M::ActionState::SUCCEEDED)) {
        const bool observed = stop.result.state == M::ActionState::SUCCEEDED && !stop.result.uncertain &&
            stop.sequenced.present && stop.sequenced.completion == M::ActionCompletion::OBSERVED;
        console_.boardIo_->recordTerminal(role, c.id.token, observed, stop.result.completedUs);
    }
}

void CanRuntimeMotion::collectInputStops(uint64_t now) noexcept {
    if (!console_.boardIo_) return;
    for (unsigned i = 0; i < 6; ++i) {
        CanTerminal terminal;
        if (!inputStops_[i].token || !canRuntimeTake(ingress_, inputStops_[i], terminal)) continue;
        const bool observed = terminal.checkedStandstill || (canAxisAny(terminal.affectedMask) &&
            terminal.checkedMask == terminal.affectedMask && terminal.outcome == CanOutcome::SUCCEEDED);
        console_.boardIo_->recordTerminal(static_cast<AppInput>(i), inputStops_[i].token, observed, now);
        inputStops_[i] = CanIdentity();
    }
}

bool CanRuntimeMotion::boardAxisBlocked() const noexcept {
    // Only the CAN worker writes these terminal fences. Admission also fences an active
    // velocity run or home against another move, which is an expected part of that operation.
    for (const auto pass : ingress_.inhibitAfterPass) if (pass) return true;
    for (const auto& attachment : console_.motions_) {
        const ProbeMotion* m = attachment.motion;
        if (!m) continue;
        const auto& session = m->session();
        // A home can advance the configuration epoch during this owner pass, before the
        // console follows it. Inspect the live reservation and its node at this boundary.
        L::ReadTarget live;
        if (!session.currentReadTarget(live) || !owner_.matchesChannel(live.channel, live.nodeGeneration) ||
            session.faultBlocked() || session.moveFenced() ||
            (session.velocityNeedsStop() && !session.velocityActive()) ||
            (session.homeNeedsStop() && !session.homeActive()) ||
            m->enableFaultHold().signal() != L::EnableFaultSignal::NONE ||
            (board_.fault && board_.fault(board_.context, live.channel.binding))) return true;
    }
    return false;
}

bool CanRuntimeMotion::brakeChannelReady(const L::ReadTarget& target) const noexcept {
    return canRuntimeBrakeReady(ingress_, target.channel.binding, target.nodeGeneration) &&
           (!board_.fault || !board_.fault(board_.context, target.channel.binding));
}

void CanRuntimeMotion::updateBoardLeds(bool healthy, uint64_t now) noexcept {
    ApplicationIo* io = console_.boardIo_;
    if (!io) return;
    bool fault = false, moving = false, ready = false;
    for (unsigned lane = 0; lane < CAN_RUNTIME_AXES; ++lane) {
        ProbeMotion* m = motion(lane);
        if (!m) continue;
        const auto& binding = m->target().channel.binding;
        const bool axisFault = m->session().faultBlocked() || (board_.fault && board_.fault(board_.context, binding));
        const int slot = io->slotForAxis(binding.logicalAxisId);
        if (slot >= 0 && (axisFault || !m->current()))
            io->engageBrake(unsigned(slot), now);
        fault |= axisFault;
        L::StateObservation obs;
        if (m->current() && console_.feedbackAgeUs_ &&
            L::getStateBlock(console_.app_.readContext(), L::StateBlock::MONITORS,
                             m->target(), now, console_.feedbackAgeUs_, obs)) {
            moving |= (obs.monitor & L::MONITOR_RUNNING) != 0;
            fault |= (obs.monitor & L::MONITOR_ALARM) != 0;
            if (slot >= 0 && (obs.monitor & (L::MONITOR_ALARM | L::MONITOR_RELEASED)))
                io->engageBrake(unsigned(slot), now);
            ready |= !(obs.monitor & L::MONITOR_RELEASED);
        }
    }
    io->setLeds(healthy && ready && !fault && io->enablePermitted(), moving, fault, healthy);
}
} // namespace MotorControlCANExample
