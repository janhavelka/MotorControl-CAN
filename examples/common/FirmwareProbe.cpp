// SPDX-License-Identifier: MIT
#include "FirmwareProbe.h"
#include "ProbeConsole.h"

namespace MotorControlCANExample {
FirmwareConfigCheck checkFirmwareConfig(const FirmwareConfig& config, bool silentDriver) noexcept {
    const TwaiConfig& c = config.controller;
    const TransceiverConfig& t = config.transceiver;
    const bool silent = t.silentLevel != SilentLevel::NONE, pin = t.silentPin >= 0;
    if (!config.configured)
        return FirmwareConfigCheck::NOT_CONFIGURED;
    if (c.txPin < 0 || c.rxPin < 0)
        return FirmwareConfigCheck::MISSING_PIN;
    if (firmwareConsolePin(config.target, c.txPin) || firmwareConsolePin(config.target, c.rxPin) ||
        firmwareConsolePin(config.target, t.silentPin))
        return FirmwareConfigCheck::CONSOLE_PIN;
    if (firmwareSystemPin(config.target, c.txPin) || firmwareSystemPin(config.target, c.rxPin) ||
        firmwareSystemPin(config.target, t.silentPin))
        return FirmwareConfigCheck::SYSTEM_PIN;
    if (c.txPin == c.rxPin || (pin && (t.silentPin == c.txPin || t.silentPin == c.rxPin)))
        return FirmwareConfigCheck::PIN_CONFLICT;
    if (silent != pin || (silent && !silentDriver))
        return FirmwareConfigCheck::SILENT_INCOMPLETE;
    return FirmwareConfigCheck::OK;
}
bool checkFirmwareBoardPins(const FirmwareConfig& cfg, FirmwareTarget target,
                            bool (*capable)(int, bool), bool& hasIo) noexcept {
    if (!capable || (target != FirmwareTarget::ESP32S2 && target != FirmwareTarget::ESP32S3)) return false;
    // Board-header overrides and direct callers cannot select another chip's reservations.
    if (cfg.target != target && (cfg.configured || cfg.target != FirmwareTarget::UNSPECIFIED)) return false;
    const auto& io = cfg.applicationIo;
    const auto& line = cfg.stopLine;
    // A runtime override must not silently turn a fitted readback into an absent one.
    const auto levelMatches = [](int pin, int level) {
        return pin == -1 ? level == -1 : level == 0 || level == 1;
    };
    if (!levelMatches(line.runPin, line.runLevel) || !levelMatches(line.permitPin, line.permitLevel))
        return false;
    if (line.runPin == -1 && (line.permitPin != -1 || line.pulsePin != -1 || line.tripGapUs))
        return false;
    if (line.pulsePin == -1 ? line.pulseHalfPeriodUs != 0
                            : !line.pulseHalfPeriodUs || line.tripGapUs <= line.pulseHalfPeriodUs)
        return false;
    if (cfg.watchdog.wdoReadback && line.permitPin == -1) return false;
    auto valid = [&](int pin, bool output) {
        return pin >= 0 && capable(pin, output) &&
            !firmwareConsolePin(target, pin) && !firmwareSystemPin(target, pin) &&
            pin != cfg.controller.txPin && pin != cfg.controller.rxPin && pin != cfg.transceiver.silentPin;
    };
    const int pins[] = {line.runPin, line.pulsePin, line.permitPin};
    for (unsigned i = 0; i < 3; ++i) {
        if (pins[i] == -1) continue;
        if (!valid(pins[i], i < 2) || firmwareStrappingPin(target, pins[i]) ||
            io.usesPin(pins[i])) return false;
        for (unsigned j = 0; j < i; ++j) if (pins[i] == pins[j]) return false;
    }
    bool fitted = false;
    for (unsigned i = 0; i < 13; ++i) {
        const auto& p = i < 6 ? io.inputs[i] : io.outputs[i-6];
        if (p.gpio == -1 && p.activeLevel == -1) continue;
        fitted = true;
        if (!valid(p.gpio, i >= 6)) return false;
    }
    if (!cfg.ioObservationAgeUs && (io.outputs[1].gpio >= 0 || io.outputs[2].gpio >= 0)) return false;
    hasIo = fitted;
    return true;
}
FirmwareBootStatus firmwareStatus(const FirmwareProbe& firmware, bool platformReady) noexcept {
    if (firmware.progressionFailed())
        return FirmwareBootStatus::PROGRESSION_FAILED;
    if (firmware.stopped())
        return firmware.stopConfirmed() ? FirmwareBootStatus::STOPPED
                                        : FirmwareBootStatus::STOP_FAILED;
    if (firmware.running())
        return FirmwareBootStatus::RUNNING;
    if (firmware.started())
        return firmware.retired() ? FirmwareBootStatus::CONTROLLER_FAILED
                                  : FirmwareBootStatus::CONTROLLER_UNRETIRED;
    // Before start, FAILED comes only from prepare's silent request: the level is unknown,
    // which matters more than a console that cannot report it.
    if (firmware.transceiver() == TransceiverState::FAILED)
        return FirmwareBootStatus::TRANSCEIVER_FAILED;
    if (!platformReady || firmware.lastCheck() == FirmwareConfigCheck::INVALID_PLATFORM)
        return FirmwareBootStatus::PLATFORM_FAILED;
    if (firmware.prepared())
        return FirmwareBootStatus::INACTIVE;
    return firmware.lastCheck() == FirmwareConfigCheck::NOT_CONFIGURED
               ? FirmwareBootStatus::CONFIGURATION_REQUIRED
               : FirmwareBootStatus::CONFIGURATION_REJECTED;
}
FirmwareProbe::FirmwareProbe(MotorControlCAN::CANOPEN::SdoClient& services, TwaiDriver driver,
                             const ProbeCallbacks& callbacks, AcquisitionRecord* storage,
                             const SilentPin& silent) noexcept
    : services_(services), transport_(services, driver), adapter_(transport_.transport()),
      silent_(silent), owner_(services, ownerTransport(), 28), platform_(callbacks),
      app_(owner_, platform_), nodes_(owner_, services, app_), evidence_(app_, owner_, storage),
      callbacksValid_(callbacks.nowUs && !callbacks.idle) {}
MotorControlCANOwner::Transport FirmwareProbe::ownerTransport() noexcept {
    using MotorControlCANOwner::ReceivedFrame;
    using MotorControlCANOwner::TransportTxId;
    MotorControlCANOwner::Transport t;
    t.context = this;
    // A missing adapter callback stays missing: the owner treats absence as a fact.
    if (adapter_.receive)
        t.receive = [](void* p, ReceivedFrame& frame) {
            const auto& a = static_cast<FirmwareProbe*>(p)->adapter_;
            return a.receive(a.context, frame);
        };
    if (adapter_.transmit)
        t.transmit = [](void* p, const MotorControlCAN::Frame& frame, TransportTxId id,
                        uint32_t epoch) {
            const auto& a = static_cast<FirmwareProbe*>(p)->adapter_;
            return a.transmit(a.context, frame, id, epoch);
        };
    if (adapter_.takeTxReport)
        t.takeTxReport = [](void* p, MotorControlCANOwner::TxReport& report) {
            const auto& a = static_cast<FirmwareProbe*>(p)->adapter_;
            return a.takeTxReport(a.context, report);
        };
    if (adapter_.observe)
        t.observe = [](void* p, const ReceivedFrame& frame, uint64_t now) {
            const auto& a = static_cast<FirmwareProbe*>(p)->adapter_;
            a.observe(a.context, frame, now);
        };
    if (adapter_.retire)
        t.retire = [](void* p, TransportTxId id, uint32_t epoch) {
            const auto& a = static_cast<FirmwareProbe*>(p)->adapter_;
            return a.retire(a.context, id, epoch);
        };
    if (adapter_.beginRecovery)
        t.beginRecovery = [](void* p, uint32_t epoch) {
            const auto& self = *static_cast<FirmwareProbe*>(p);
            const auto& a = self.adapter_;
            return (self.running_ || self.recoverableInstall()) && a.beginRecovery(a.context, epoch);
        };
    if (adapter_.pollRecovery)
        t.pollRecovery = [](void* p, uint32_t epoch) {
            auto& self = *static_cast<FirmwareProbe*>(p);
            const auto& a = self.adapter_;
            if (self.running_)
                return a.pollRecovery(a.context, epoch);
            using MotorControlCANOwner::RecoveryProgress;
            if (!self.recoverableInstall())
                return RecoveryProgress::FAILED;
            const RecoveryProgress result = a.pollRecovery(a.context, epoch);
            if (result == RecoveryProgress::FAILED)
                self.retired_ = false; // A partially installed driver can still need retirement.
            if (result != RecoveryProgress::RETIRED)
                return result;
            self.retired_ = false;
            self.installFailed_ = false;
            if (self.controlled() && !self.requestSilent(false)) {
                self.requestSilent(true);
                self.retired_ = self.transport_.shutdown();
                return RecoveryProgress::FAILED;
            }
            self.invalidated_ = false;
            self.running_ = true;
            return RecoveryProgress::RETIRED;
        };
    t.beforeTransmit = [](void* p, MotorControlCANOwner::SequenceId sequence,
                          const MotorControlCAN::CANOPEN::SdoTransfer& transfer, uint64_t now) {
        const auto& self = *static_cast<FirmwareProbe*>(p);
        const auto& a = self.adapter_;
        if (a.beforeTransmit && !a.beforeTransmit(a.context, sequence, transfer, now))
            return false;
        return self.preflight_.check &&
               self.preflight_.check(self.preflight_.context, sequence, transfer, now);
    };
    return t;
}
bool FirmwareProbe::requestSilent(bool silent) noexcept {
    const bool high = (transceiverConfig_.silentLevel == SilentLevel::HIGH) == silent;
    const bool accepted = silent_.drive(silent_.context, transceiverConfig_.silentPin, high);
    transceiver_ = !accepted ? TransceiverState::FAILED
                   : silent  ? TransceiverState::SILENT_REQUESTED
                             : TransceiverState::NORMAL_REQUESTED;
    return accepted;
}
bool FirmwareProbe::prepare(const FirmwareConfig& config) noexcept {
    if (attempted_)
        return false;
    attempted_ = true;
    // A refused board drives no GPIO: a conflicting silent pin may be the console itself.
    check_ = callbacksValid_ ? checkFirmwareConfig(config, silent_.drive != nullptr)
                             : FirmwareConfigCheck::INVALID_PLATFORM;
    if (check_ == FirmwareConfigCheck::OK) {
        controller_ = config.controller;
        transceiverConfig_ = config.transceiver;
        // Silence first, so no later step can make the transceiver drive the bus before the
        // explicit start. Without a silent input the stopped controller is the only inhibitor.
        prepared_ = !controlled() || requestSilent(true);
    }
    // Nothing can start this controller now, so work the owner admitted would never run.
    if (!prepared_)
        invalidate();
    return prepared_;
}
bool FirmwareProbe::start() noexcept {
    if (!prepared_ || started_ || stopped_)
        return false;
    started_ = true;
    retired_ = false; // Even a refused SDK start can leave a partial node to delete.
    running_ = transport_.start(controller_, owner_.controllerEpoch());
    installFailed_ = !running_ && transport_.diagnostics().installFailures != 0;
    if (running_ && (!controlled() || requestSilent(false)))
        return true;
    // A refused start kept the silent level requested. A refused normal level leaves the
    // pin state unknown: ask for silence first, as every failure path does. Then retire as
    // stop does rather than leave a node or admitted work behind.
    if (running_)
        requestSilent(true);
    retire();
    return false;
}
bool FirmwareProbe::invalidate() noexcept {
    // Once per controller retirement. Public app/owner calls can advance time between turns:
    // never report this at an older timestamp or invent a newer one.
    if (!invalidated_) {
        const uint64_t now = owner_.lastTimeUs();
        invalidated_ =
            owner_.reportController(MotorControlCAN::CANOPEN::ControllerState::RECOVERING, now);
        evidence_.interrupt(now);
    }
    return invalidated_;
}
bool FirmwareProbe::retire() noexcept {
    // The single retirement of every path: refused start, progression failure and stop.
    running_ = false;
    const bool invalidated = invalidate();
    // Repeat only a shutdown that is still unconfirmed; one that succeeded is final.
    if (!retired_)
        retired_ = transport_.shutdown();
    return invalidated && retired_;
}
bool FirmwareProbe::stop() noexcept {
    if (!prepared_ || stopped_)
        return false;
    stopped_ = true;
    const bool silenced = !controlled() || requestSilent(true);
    stopConfirmed_ = retire() && silenced;
    return stopConfirmed_;
}
bool FirmwareProbe::service() noexcept {
    if (!running_) {
        // The recovery turn below has no TX budget and can make this assembly run again; the
        // next dispatchAdmitted then dispatches without comparing.
        afterTurnKnown_ = false;
        // Service explicit recovery without granting a device-work budget. An install refusal
        // may recover; an explicitly stopped controller stays stopped.
        if (owner_.recoveryActive()) {
            uint64_t now = 0;
            if (platform_.nowUs(now) && now >= lastUs_ && now >= owner_.lastTimeUs()) {
                MotorControlCANOwner::ServiceBudget budget;
                budget.recovery = 1;
                if (owner_.service(now, budget))
                    lastUs_ = now;
            }
        }
        platform_.service();
        return false;
    }
    uint64_t now = 0;
    FirmwareFailure failure = FirmwareFailure::NONE;
    if (!platform_.nowUs(now) || now < lastUs_) {
        failure = FirmwareFailure::CLOCK;
    } else {
        // Phase costs for the diagnostics only; each sample is one counter read.
        uint32_t mark[FirmwarePhaseTiming::PHASES + 1] = {};
        const bool timed = platform_.cycles(mark[0]);
        unsigned phases = 0;
        transport_.pollEvents(owner_, now);
        phases += timed && platform_.cycles(mark[1]);
        if (!app_.service(now)) {
            failure = FirmwareFailure::APPLICATION;
        } else {
            phases += timed && platform_.cycles(mark[2]);
            lastUs_ = now;
            transport_.promote(owner_, now);
            // Before the collector: what it admits from here on is new for dispatchAdmitted.
            afterTurn_ = owner_.resources();
            afterTurnKnown_ = true;
            nodes_.observe(now);
            publishSelectedBitrate();
            phases += timed && platform_.cycles(mark[3]);
            if (!evidence_.service(now))
                failure = FirmwareFailure::EVIDENCE;
            phases += timed && platform_.cycles(mark[4]);
        }
        if (timed && phases == FirmwarePhaseTiming::PHASES) {
            if (phase_.turns != UINT32_MAX)
                ++phase_.turns;
            for (unsigned p = 0; p < FirmwarePhaseTiming::PHASES; ++p) {
                const uint32_t spent = mark[p + 1] - mark[p]; // Modulo 2^32 within one turn.
                if (phase_.sum[p] <= UINT64_MAX - spent)
                    phase_.sum[p] += spent;
                if (spent > phase_.max[p])
                    phase_.max[p] = spent;
            }
        }
    }
    if (failure != FirmwareFailure::NONE) {
        failure_ = failure;
        if (controlled())
            requestSilent(true); // Before shutdown: inhibit at the transceiver first.
        faultRetired_ = retire();
        return false;
    }
    return true;
}
namespace {
// Whether `now` shows work admitted after the owner turn that left `turn`, which only an owner
// turn hands off. OwnerResources has no admission serial, so this compares counts:
// - SDO: an admission raises queued. A withdrawal of queued work followed by an admission, as a
//   stop does (beginUrgentOperation cancels the sequence's queued work, then admitUrgent),
//   leaves queued equal and raises retained, so either rise counts while work is queued. A
//   release alone lowers retained and runs no turn.
// - NMT, RPDO and SYNC: one owner slot each, which an admission makes pending.
// Known limits, where the work waits for the next service turn as it did before the dispatch:
// a withdrawal, a release and an admission between the turns leave both counts equal; raw
// work has no count here; and an owner turn that another caller runs after
// the service turn (the S2 D line's DiscoveryScan through ProbeApp::service) is not in `turn`.
bool admittedSince(const MotorControlCANOwner::OwnerResources& turn,
                   const MotorControlCANOwner::OwnerResources& now) noexcept {
    if (now.queued && (now.queued > turn.queued || now.retained > turn.retained))
        return true;
    return (now.nmtPending && !turn.nmtPending) || (now.syncPending && !turn.syncPending) ||
           (now.rpdoPending && !turn.rpdoPending);
}
} // namespace
bool FirmwareProbe::dispatchAdmitted() noexcept {
    if (!running_ || failure_ != FirmwareFailure::NONE)
        return false;
    // An idle pass costs one resource count instead of an owner turn (about 76000 cycles on the
    // S2 at 240 MHz, 2026-12-05).
    const auto waiting = owner_.resources();
    if (afterTurnKnown_ && !admittedSince(afterTurn_, waiting))
        return true;
    // RPDO admission does not advance owner time. Sample again so the handoff cannot
    // predate admission or use an earlier pass time to meet the last SYNC slot.
    uint64_t now = owner_.lastTimeUs();
    if (waiting.rpdoPending && (!afterTurnKnown_ || !afterTurn_.rpdoPending) &&
        !platform_.nowUs(now))
        return false;
    uint32_t start = 0, end = 0;
    const bool timed = platform_.cycles(start);
    if (!app_.dispatch(now))
        return false;
    transport_.promote(owner_, now);
    // Work this turn could not start stays queued and is not dispatched again in this pass.
    afterTurn_ = owner_.resources();
    afterTurnKnown_ = true;
    if (timed && platform_.cycles(end)) {
        const uint32_t spent = end - start; // Modulo 2^32 within one call.
        if (phase_.dispatches != UINT32_MAX)
            ++phase_.dispatches;
        if (phase_.dispatchSum <= UINT64_MAX - spent)
            phase_.dispatchSum += spent;
        if (spent > phase_.dispatchMax)
            phase_.dispatchMax = spent;
    }
    return true;
}
namespace {
ConsoleBusState busState(TwaiErrorState state) noexcept {
    switch (state) {
    case TwaiErrorState::ACTIVE: return ConsoleBusState::ACTIVE;
    case TwaiErrorState::WARNING: return ConsoleBusState::WARNING;
    case TwaiErrorState::PASSIVE: return ConsoleBusState::PASSIVE;
    case TwaiErrorState::BUS_OFF: return ConsoleBusState::BUS_OFF;
    case TwaiErrorState::UNKNOWN: break;
    }
    return ConsoleBusState::UNKNOWN;
}
} // namespace
bool FirmwareProbe::selectBitrate(uint32_t bitrate, uint32_t& previous) noexcept {
    const uint32_t before = transport_.bitrate();
    if (!running_ || !transport_.selectRecoveryBitrate(bitrate))
        return false;
    controller_.bitrate = bitrate;
    // The facts change only when the controller runs at it (publishSelectedBitrate).
    selectedBitrate_ = bitrate;
    selectedEpoch_ = transport_.startedEpoch();
    previous = before;
    return true;
}
void FirmwareProbe::publishSelectedBitrate() noexcept {
    const uint32_t epoch = transport_.startedEpoch();
    if (!selectedBitrate_ || !epoch || epoch == selectedEpoch_)
        return;
    HostInterfaceFacts facts = app_.hostInterfaceFacts();
    facts.bitrateKnown = true;
    facts.bitrateBitsPerSecond = transport_.bitrate(); // The latest selection, which that start used.
    app_.setHostInterfaceFacts(facts);
    selectedBitrate_ = 0;
}
bool selectConsoleBitrate(void* firmware, uint32_t bitrate, uint32_t& previous) noexcept {
    return firmware && static_cast<FirmwareProbe*>(firmware)->selectBitrate(bitrate, previous);
}
bool readConsoleBus(void* firmware, uint64_t nowUs, ConsoleBusEvidence& output) noexcept {
    TwaiErrorCounters counters;
    if (!firmware || !static_cast<FirmwareProbe*>(firmware)->readBusCounters(nowUs, counters))
        return false;
    ConsoleBusEvidence value;
    value.readUs = counters.readUs;
    value.statusKnown = counters.statusKnown;
    value.state = busState(counters.state);
    value.transmitErrors = counters.transmitErrors;
    value.receiveErrors = counters.receiveErrors;
    value.busErrors = counters.busErrors;
    value.arbitrationLost = counters.arbitrationLost;
    value.previousKnown = counters.previousKnown;
    value.previousReadUs = counters.previousReadUs;
    value.busErrorsDelta = counters.busErrorsDelta;
    value.arbitrationLostDelta = counters.arbitrationLostDelta;
    value.statusDeltaKnown = counters.statusDeltaKnown;
    value.previousState = busState(counters.previousState);
    value.transmitErrorsDelta = counters.transmitErrorsDelta;
    value.receiveErrorsDelta = counters.receiveErrorsDelta;
    output = value;
    return true;
}
} // namespace MotorControlCANExample
