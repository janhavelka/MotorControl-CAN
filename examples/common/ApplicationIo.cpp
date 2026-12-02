// SPDX-License-Identifier: MIT
#include "ApplicationIo.h"

namespace MotorControlCANExample {
namespace {
constexpr unsigned BUTTON = static_cast<unsigned>(AppInput::STOP_BUTTON);
constexpr unsigned PERMIT = static_cast<unsigned>(AppInput::ENABLE_PERMIT);
constexpr unsigned RELAY = static_cast<unsigned>(AppOutput::SUPPLY_RELAY);
constexpr unsigned BRAKE = static_cast<unsigned>(AppOutput::BRAKE_0);
constexpr unsigned LED = static_cast<unsigned>(AppOutput::READY_LED);

bool validBoard(const ApplicationIoBoard& b, const AppIoHooks& h) noexcept {
    for (unsigned i = 0; i < 13; ++i) {
        const bool output = i >= 6;
        const AppIoPin& p = output ? b.outputs[i - 6] : b.inputs[i];
        if (p.gpio == -1 && p.activeLevel == -1) continue;
        if (p.gpio < 0 || (p.activeLevel != 0 && p.activeLevel != 1) ||
            !h.valid || !h.valid(h.context, p.gpio, output)) return false;
        if (output ? !h.write : (!h.read || !h.configureInput || b.debounceUs[i] == UINT32_MAX))
            return false;
        for (unsigned j = 0; j < i; ++j) {
            if ((j < 6 ? b.inputs[j] : b.outputs[j - 6]).gpio == p.gpio) return false;
        }
    }
    for (unsigned slot = 0; slot < 2; ++slot) {
        const bool brake = b.outputs[BRAKE + slot].gpio >= 0;
        if (brake && (b.brakeEngageUs[slot] == UINT32_MAX || b.brakeReleaseUs[slot] == UINT32_MAX))
            return false;
        if ((brake || b.inputs[2 + 2 * slot].gpio >= 0 || b.inputs[3 + 2 * slot].gpio >= 0) &&
            !b.logicalAxisId[slot]) return false;
    }
    return !b.logicalAxisId[0] || b.logicalAxisId[0] != b.logicalAxisId[1];
}
} // namespace

bool ApplicationIoBoard::usesPin(int pin) const noexcept {
    if (pin < 0) return false;
    for (const auto& p : inputs) if (p.gpio == pin) return true;
    for (const auto& p : outputs) if (p.gpio == pin) return true;
    return false;
}

bool ApplicationIo::begin(const ApplicationIoBoard& board, const AppIoHooks& hooks,
                          uint64_t nowUs) noexcept {
    if (initialized_ || !validBoard(board, hooks)) return false;
    board_ = board;
    hooks_ = hooks;
    nowUs_ = nowUs;
    bool ok = true;
    for (unsigned i = 0; i < 7; ++i) {
        outputs_[i] = AppOutputState();
        outputs_[i].fitted = board.outputs[i].gpio >= 0;
        if (outputs_[i].fitted && !drive(i, false, nowUs)) ok = false;
    }
    for (unsigned i = 0; i < 6; ++i) {
        const auto& p = board.inputs[i];
        inputs_[i].fitted = p.gpio >= 0;
        if (inputs_[i].fitted && !hooks.configureInput(hooks.context, p.gpio,
                                                      i == PERMIT ? p.activeLevel == 0 : p.activeLevel == 1))
            ok = false;
    }
    initialized_ = clockOk_ = ok;
    return ok;
}

uint8_t ApplicationIo::sample(uint64_t nowUs) noexcept {
    uint8_t edges = 0;
    if (!initialized_) return edges;
    clockOk_ = nowUs >= nowUs_;
    if (clockOk_) nowUs_ = nowUs;
    for (unsigned i = 0; i < 6; ++i) {
        AppInputState& s = inputs_[i];
        if (!s.fitted) continue;
        bool high = false;
        const auto& p = board_.inputs[i];
        const bool read = clockOk_ && hooks_.read(hooks_.context, p.gpio, high);
        const bool active = read ? high == (p.activeLevel == 1) : i != PERMIT;
        if (!sampled_[i] || active != s.rawActive) {
            s.rawChangedUs = nowUs_;
            s.rawActive = active;
        }
        sampled_[i] = read;
        if (!read) {
            s.known = false;
        } else {
            if (nowUs_ - s.rawChangedUs < board_.debounceUs[i]) continue;
            s.active = active;
            s.known = true;
        }
        if (active && !asserted_[i]) {
            edges |= static_cast<uint8_t>(1u << i);
            if (i != PERMIT) {
                evidence_[i] = AppStopEvidence();
                evidence_[i].edge = true;
                evidence_[i].edgeUs = s.rawChangedUs;
            }
        }
        asserted_[i] = active;
    }
    return edges;
}

bool ApplicationIo::clearSwitch(unsigned i) const noexcept {
    const auto& s = inputs_[i];
    return !s.fitted || (s.known && !s.active && !s.rawActive &&
                          nowUs_ - s.rawChangedUs >= board_.debounceUs[i]);
}
bool ApplicationIo::stopButtonClear() const noexcept {
    return initialized_ && clockOk_ && clearSwitch(BUTTON);
}
bool ApplicationIo::enablePermitted() const noexcept {
    const auto& s = inputs_[PERMIT];
    return stopButtonClear() && s.fitted && s.known && s.active && s.rawActive &&
           nowUs_ - s.rawChangedUs >= board_.debounceUs[PERMIT];
}
int ApplicationIo::slotForAxis(uint32_t id) const noexcept {
    if (!initialized_ || !id) return -1;
    for (unsigned i = 0; i < 2; ++i)
        if (board_.logicalAxisId[i] == id) return static_cast<int>(i);
    return -1;
}
bool ApplicationIo::drive(unsigned i, bool active, uint64_t nowUs) noexcept {
    AppOutputState& s = outputs_[i];
    if (!s.fitted) return false;
    if (s.known && s.active == active) return true;
    const auto& p = board_.outputs[i];
    s.known = hooks_.write(hooks_.context, p.gpio, active == (p.activeLevel == 1));
    if (s.known) {
        s.active = active;
        s.changedUs = nowUs;
    }
    return s.known;
}
bool ApplicationIo::setRelay(bool active) noexcept {
    if (!initialized_ || !clockOk_ || !outputs_[RELAY].fitted) return false;
    if (!active && !(outputs_[RELAY].known && !outputs_[RELAY].active)) {
        const bool first = beforeDisable(0, nowUs_);
        const bool second = beforeDisable(1, nowUs_);
        if (!first || !second) return false;
    }
    return drive(RELAY, active, nowUs_);
}
bool ApplicationIo::engageBrake(unsigned slot, uint64_t nowUs) noexcept {
    if (!initialized_ || slot >= 2 || nowUs < nowUs_) return false;
    nowUs_ = nowUs;
    return drive(BRAKE + slot, false, nowUs);
}
bool ApplicationIo::releaseBrake(unsigned slot, bool operationEnabled, uint64_t nowUs) noexcept {
    if (!operationEnabled || slot >= 2 || !enablePermitted() || nowUs < nowUs_ ||
        !clearSwitch(2 + 2 * slot) || !clearSwitch(3 + 2 * slot)) return false;
    const auto& relay = outputs_[RELAY];
    if (relay.fitted && (!relay.known || !relay.active)) return false;
    nowUs_ = nowUs;
    return drive(BRAKE + slot, true, nowUs);
}
bool ApplicationIo::beforeDisable(unsigned slot, uint64_t nowUs) noexcept {
    if (!initialized_ || slot >= 2 || nowUs < nowUs_) return false;
    const auto& brake = outputs_[BRAKE + slot];
    return !brake.fitted || (engageBrake(slot, nowUs) && nowUs - brake.changedUs >= board_.brakeEngageUs[slot]);
}
bool ApplicationIo::motionPermitted(unsigned slot, uint64_t nowUs) const noexcept {
    if (slot >= 2 || nowUs < nowUs_ || !stopButtonClear() ||
        !clearSwitch(2 + 2 * slot) || !clearSwitch(3 + 2 * slot)) return false;
    const auto& brake = outputs_[BRAKE + slot];
    return !brake.fitted || (brake.known && brake.active && nowUs - brake.changedUs >= board_.brakeReleaseUs[slot]);
}
bool ApplicationIo::setLeds(bool ready, bool moving, bool fault, bool canHealthy) noexcept {
    if (!initialized_) return false;
    const bool state[] = {ready, moving, fault, canHealthy};
    bool ok = true;
    for (unsigned i = 0; i < 4; ++i) {
        if (outputs_[LED + i].fitted && !drive(LED + i, state[i], nowUs_)) ok = false;
    }
    return ok;
}
AppInputState ApplicationIo::input(AppInput role) const noexcept {
    const unsigned i = static_cast<unsigned>(role);
    return i < 6 ? inputs_[i] : AppInputState();
}
AppOutputState ApplicationIo::output(AppOutput role) const noexcept {
    const unsigned i = static_cast<unsigned>(role);
    return i < 7 ? outputs_[i] : AppOutputState();
}
const AppStopEvidence& ApplicationIo::evidence(AppInput role) const noexcept {
    static const AppStopEvidence empty;
    const unsigned i = static_cast<unsigned>(role);
    return i < 6 ? evidence_[i] : empty;
}
void ApplicationIo::recordRequest(AppInput role, uint64_t token, uint64_t nowUs) noexcept {
    const unsigned i = static_cast<unsigned>(role);
    if (i >= 6) return;
    auto& e = evidence_[i];
    if (!e.edge || e.requested || nowUs < e.edgeUs) return;
    e.requested = true;
    e.requestUs = nowUs;
    e.token = token;
    if (!token) {
        e.terminal = true;
        e.terminalUs = nowUs;
    }
}
void ApplicationIo::recordTx(AppInput role, uint64_t token, uint64_t nowUs) noexcept {
    const unsigned i = static_cast<unsigned>(role);
    if (i >= 6) return;
    auto& e = evidence_[i];
    if (!token || e.token != token || (e.tx && nowUs >= e.txUs) || nowUs < e.requestUs ||
        (e.terminal && nowUs > e.terminalUs)) return;
    e.tx = true;
    e.txUs = nowUs;
}
void ApplicationIo::recordTerminal(AppInput role, uint64_t token, bool standstill, uint64_t nowUs) noexcept {
    const unsigned i = static_cast<unsigned>(role);
    if (i >= 6) return;
    auto& e = evidence_[i];
    if (!token || token != e.token || e.terminal || nowUs < e.requestUs ||
        (e.tx && nowUs < e.txUs)) return;
    e.terminal = true;
    e.standstill = standstill;
    e.terminalUs = nowUs;
    const uint32_t budget = i >= 2 ? board_.responseBudgetUs[(i - 2) / 2] : 0;
    e.budgetExceeded = standstill && budget && nowUs - e.edgeUs > budget;
}
} // namespace MotorControlCANExample
