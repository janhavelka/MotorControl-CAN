// SPDX-License-Identifier: MIT
#include "ApplicationIo.h"
#include "CanRuntimeMotion.h"
#include "HardwareWatchdog.h"
#include "ProbeConsoleText.h"
#include <cstring>

namespace MotorControlCANExample {
namespace {
bool is(const char* x, const char* y) { return std::strcmp(x, y) == 0; }
const char* flag(bool value) { return value ? "true" : "false"; }
const char* const inputs[] = {"stop", "permit", "limit0", "home0", "limit1", "home1"};
const char* const outputs[] = {"relay", "brake0", "brake1", "ready", "moving", "fault", "can"};
template<size_t N> unsigned indexOf(const char* name, const char* const (&names)[N]) {
    unsigned i = 0;
    while (i < N && !is(name, names[i])) ++i;
    return i;
}
}
void ProbeConsole::dispatchBoardIo(const ConsoleLine& line, uint64_t now) noexcept {
    const char* name = line.token(0);
    const char* action = line.token(1);
    const bool json = line.json;
    auto reject = [&](const char* reason) { error(line.id, json, name, reason); };
    ConsoleText text;
    text.start(json, line.id, "reply", name);
    if (is(name, "watchdog")) {
        if (!watchdog_) { reject("external_watchdog_not_fitted"); return; }
        if (line.count != 2) { reject("watchdog_action_required"); return; }
        if (!is(action, "status")) {
            WatchdogTrial trial;
            if (is(action, "test")) trial = WatchdogTrial::HOLD;
            else if (is(action, "resume")) trial = WatchdogTrial::RESUME;
            else if (is(action, "high-z")) trial = WatchdogTrial::HIGH_IMPEDANCE;
            else if (is(action, "freeze")) trial = WatchdogTrial::FREEZE;
            else { reject("unknown_watchdog_trial"); return; }
            const auto accepted = watchdog_->trial(trial, now);
            if (!accepted) { reject(accepted.msg); return; }
        }
        const auto& b = watchdog_->board();
        const auto& pins = watchdog_->lineBoard();
        const auto mode = watchdog_->trialMode();
        const char* trial = mode == WatchdogTrial::RESUME ? "normal" : mode == WatchdogTrial::HOLD ? "held" :
                            mode == WatchdogTrial::FREEZE ? "freeze" : "high-z";
        text.add(json ? ",\"chip\":\"SP706REN-L/TR\",\"configured\":%s,\"run\":%d,\"wdi\":%d,\"wdo\":%d,\"min_us\":%llu"
                      : "SP706REN-L/TR configured=%s RUN=%d WDI=%d WDO=%d timeout-min-us=%llu",
                 flag(watchdog_->configured()), pins.runPin, pins.pulsePin, pins.permitPin, (unsigned long long)b.minimumTimeoutUs);
        text.add(json ? ",\"reset_to_en\":%s,\"wdo_to_mr\":%s,\"wdo_readback\":%s,\"dip_unobserved\":%s,\"frozen_run_pulses\":%s"
                      : " RESET-to-EN=%s WDO-to-MR=%s WDO-readback=%s dip-unobserved=%s frozen-RUN-pulses=%s",
                 flag(b.resetToEn), flag(b.wdoToMr), flag(b.wdoReadback), flag(watchdog_->supplyDipUnobserved()), flag(watchdog_->frozenRunPulse()));
        text.add(json ? ",\"reset_reported\":%s,\"trial\":\"%s\",\"line\":\"%s\""
                      : " reset-reported=%s trial=%s line=%s", flag(watchdog_->resetReported()), trial,
                 stopLine_ ? stopLineStateName(stopLine_->status().state) : "unknown");
    } else if (!boardIo_) { reject("board_io_not_fitted"); return; }
    else if (line.count == 3 && is(action, "input")) {
        const unsigned i = indexOf(line.token(2), inputs);
        if (i >= 6) { reject("unknown_board_input"); return; }
        const auto role = static_cast<AppInput>(i);
        const auto input = boardIo_->input(role);
        const auto& e = boardIo_->evidence(role);
        const uint32_t budget = i < 2 ? 0 : boardIo_->board().responseBudgetUs[(i-2)/2];
        text.add(json ? ",\"fitted\":%s,\"known\":%s,\"active\":%s,\"raw\":%s" : "fitted=%s known=%s active=%s raw=%s",
                 flag(input.fitted), flag(input.known), flag(input.active), flag(input.rawActive));
        auto stamp = [&](const char* key, bool known, uint64_t us) {
            text.add(json ? ",\"%s\":" : " %s=", key);
            if (known) text.add(json ? "\"%llu\"" : "%llu", (unsigned long long)us);
            else text.add("null");
        };
        stamp("edge_us", e.edge, e.edgeUs);
        stamp("request_us", e.requested, e.requestUs);
        stamp("token", e.token != 0, e.token);
        stamp("tx_report_us", e.tx, e.txUs);
        stamp("terminal_us", e.terminal, e.terminalUs);
        stamp("standstill_us", e.standstill, e.terminalUs);
        stamp("latency_us", e.standstill, e.terminalUs - e.edgeUs);
        text.add(json ? ",\"budget_us\":%lu,\"budget_exceeded\":%s" : " budget_us=%lu budget_exceeded=%s",
                 (unsigned long)budget, budget && e.standstill ? flag(e.budgetExceeded) : "null");
    } else if (line.count == 3 && is(action, "output")) {
        const unsigned i = indexOf(line.token(2), outputs);
        if (i >= 7) { reject("unknown_board_output"); return; }
        const auto out = boardIo_->output(static_cast<AppOutput>(i));
        text.add(json ? ",\"fitted\":%s,\"known\":%s,\"active\":%s" : "fitted=%s known=%s active=%s",
                 flag(out.fitted), flag(out.known), flag(out.active));
    } else if (line.count == 3 && is(action, "relay") && (is(line.token(2),"on") || is(line.token(2),"off"))) {
        if (!boardIo_->setRelay(is(line.token(2),"on"))) { reject("relay_absent_failed_or_brake_settling"); return; }
        text.add(json ? ",\"ok\":true" : "OK");
    } else if (line.count == 4 && is(action, "brake") && (is(line.token(2),"0") || is(line.token(2),"1"))) {
        const unsigned slot = unsigned(line.token(2)[0] - '0');
        bool accepted = false;
        if (is(line.token(3),"engage")) accepted = boardIo_->engageBrake(slot, now);
        else if (is(line.token(3),"release")) {
            const auto* axis = motionForAxis(boardIo_->board().logicalAxisId[slot]);
            const bool enabled = axis && (!stopLine_ || stopLine_->status().state == StopLineState::RELEASED) &&
                                 (!runtime_ || runtime_->brakeChannelReady(axis->target())) &&
                                 startupMotionAllowed(axis->target().channel.binding) &&
                                 axis->brakeReleaseEvidence(now, feedbackAgeUs_,
                                     stopLine_ ? stopLine_->status().changedUs : 0);
            accepted = boardIo_->releaseBrake(slot, enabled, now);
        }
        if (!accepted) { reject("brake_requires_fitted_output_and_current_enabled_evidence_for_release"); return; }
        text.add(json ? ",\"ok\":true" : "OK");
    } else { reject("unknown_board_io_command"); return; }
    text.end(json);
    if ((!text.valid || !enqueue(text.bytes, false, line.id)) && stats_.outputDropped != UINT32_MAX)
        ++stats_.outputDropped;
}
} // namespace MotorControlCANExample
