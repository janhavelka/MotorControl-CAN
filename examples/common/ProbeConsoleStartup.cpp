// SPDX-License-Identifier: MIT
#include "ProbeConsoleText.h"
#include "CanRuntimeMotion.h"
#include <cstring>

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace {
bool is(const char* a, const char* b) { return std::strcmp(a, b) == 0; }
bool integer(const char* text, int64_t minimum, int64_t maximum, int64_t& result) {
    M::Rational number;
    if (!M::parseExactNumber(text, number) || number.denominator != 1 ||
        number.numerator < minimum || number.numerator > maximum) return false;
    result = number.numerator;
    return true;
}
bool scale(const char* text, M::UnitScale& output) {
    M::Rational number;
    if (!M::parseExactNumber(text, number) || number.numerator <= 0 || number.numerator > UINT32_MAX ||
        number.denominator > UINT32_MAX) return false;
    output = M::UnitScale(uint32_t(number.numerator), uint32_t(number.denominator), M::ScaleSource::ASSUMED);
    return true;
}
// A value field turns its OFF group to EXACT and a range bound turns it to RANGE; a group that already
// has a policy keeps it, so a REPORT group stays report-only.
void expectAt(ExpectPolicy& policy, ExpectPolicy chosen) {
    if (policy == ExpectPolicy::OFF) policy = chosen;
}
// FIELD is exactly the name `config show` prints for that value, one name per field.
bool edit(AxisSettings& row, const char* field, const char* value) {
    ExpectPolicy* policies[] = {&row.expectMode, &row.expectRamps, &row.expectInputs, &row.expectHeartbeat,
                                &row.expectRpdo, &row.expectTpdo};
    const char* const policyNames[] = {"expect_mode", "expect_ramps", "expect_inputs", "expect_heartbeat",
                                       "expect_rpdo", "expect_tpdo"};
    for (unsigned i = 0; i < 6; ++i)
        if (is(field, policyNames[i])) return parseExpectPolicy(value, *policies[i]);
    if (is(field, "name")) {
        if (std::strlen(value) >= sizeof row.name) return false;
        std::memset(row.name, 0, sizeof row.name);
        std::strcpy(row.name, value);
        return true;
    }
    if (is(field, "drive_profile")) return is(value, "lichuan_c");
    if (is(field, "full_steps")) return scale(value, row.units.fullStepsPerMotorTurn);
    if (is(field, "encoder_scale")) return scale(value, row.units.encoder.countsPerUnit);
    if (is(field, "steps_per_turn")) return scale(value, row.units.commandStepsPerMotorTurn);
    if (is(field, "gear")) return scale(value, row.units.motorTurnsPerLoadTurn);
    if (is(field, "mm_per_turn")) return scale(value, row.units.millimetresPerLoadTurn);
    int64_t n;
    if (!integer(value, INT32_MIN, UINT32_MAX, n)) return false;
    if (is(field, "node") && n >= 1 && n <= 127) row.nodeId = uint8_t(n);
    else if (is(field, "required") && (n == 0 || n == 1)) row.required = n != 0;
    else if (is(field, "minimum") && n <= INT32_MAX) row.minimumSteps = int32_t(n);
    else if (is(field, "maximum") && n <= INT32_MAX) row.maximumSteps = int32_t(n);
    else if (is(field, "rpm") && n > 0) row.maximumRpm = uint32_t(n);
    else if (is(field, "encoder_source") && n > 0) row.units.encoder.sourceId = uint32_t(n);
    else if (is(field, "encoder_basis") && n >= 0 && n <= 2) row.units.encoder.basis = M::EncoderBasis(n);
    else if (is(field, "encoder_polarity") && (n == -1 || n == 1)) row.units.encoder.polarity = int8_t(n);
    else if (is(field, "command_polarity") && (n == -1 || n == 1)) row.units.commandPolarity = int8_t(n);
    else if (is(field, "expect_rpdo_maps") && n >= 0 && n <= 15) row.expectRpdoMask = uint8_t(n);
    else if (is(field, "expect_tpdo_maps") && n >= 0 && n <= 15) row.expectTpdoMask = uint8_t(n);
    else if (is(field, "mode") && n >= INT8_MIN && n <= INT8_MAX) { row.mode = int8_t(n); expectAt(row.expectMode, ExpectPolicy::EXACT); }
    else if (is(field, "accel_ms") && n >= 0) { row.accelerationMs = uint32_t(n); expectAt(row.expectRamps, ExpectPolicy::EXACT); }
    else if (is(field, "decel_ms") && n >= 0) { row.decelerationMs = uint32_t(n); expectAt(row.expectRamps, ExpectPolicy::EXACT); }
    else if (is(field, "accel_min_ms") && n >= 0) { row.accelerationMinMs = uint32_t(n); expectAt(row.expectRamps, ExpectPolicy::RANGE); }
    else if (is(field, "accel_max_ms") && n >= 0) { row.accelerationMaxMs = uint32_t(n); expectAt(row.expectRamps, ExpectPolicy::RANGE); }
    else if (is(field, "decel_min_ms") && n >= 0) { row.decelerationMinMs = uint32_t(n); expectAt(row.expectRamps, ExpectPolicy::RANGE); }
    else if (is(field, "decel_max_ms") && n >= 0) { row.decelerationMaxMs = uint32_t(n); expectAt(row.expectRamps, ExpectPolicy::RANGE); }
    else if (is(field, "heartbeat") && n >= 0 && n <= UINT16_MAX) { row.heartbeat = uint16_t(n); expectAt(row.expectHeartbeat, ExpectPolicy::EXACT); }
    else if (is(field, "heartbeat_min") && n >= 0 && n <= UINT16_MAX) { row.heartbeatMin = uint16_t(n); expectAt(row.expectHeartbeat, ExpectPolicy::RANGE); }
    else if (is(field, "heartbeat_max") && n >= 0 && n <= UINT16_MAX) { row.heartbeatMax = uint16_t(n); expectAt(row.expectHeartbeat, ExpectPolicy::RANGE); }
    else if (is(field, "polarity") && n >= 0 && n <= UINT16_MAX) { row.inputPolarity = uint16_t(n); expectAt(row.expectInputs, ExpectPolicy::EXACT); }
    else if (std::strlen(field) == 3 && field[0] == 'd' && field[1] == 'i' && field[2] >= '0' && field[2] <= '6' &&
             n >= 0 && n <= UINT16_MAX) { row.inputFunctions[field[2] - '0'] = uint16_t(n); expectAt(row.expectInputs, ExpectPolicy::EXACT); }
    else if (is(field, "device_type") && n >= 0) row.expectedIdentity.deviceType = uint32_t(n);
    else if (is(field, "vendor") && n >= 0) row.expectedIdentity.vendorId = uint32_t(n);
    else if (is(field, "product") && n >= 0) row.expectedIdentity.productCode = uint32_t(n);
    else if (is(field, "hardware") && n >= 0 && n <= UINT16_MAX) row.expectedIdentity.hardwareVersion = uint16_t(n);
    else if (is(field, "software") && n >= 0 && n <= UINT16_MAX) row.expectedIdentity.softwareVersion = uint16_t(n);
    else if (is(field, "revision") && n >= 0) row.expectedIdentity.revision = uint32_t(n);
    else if (is(field, "firmware") && n >= 0 && n <= UINT16_MAX) row.expectedIdentity.firmwareCode = uint16_t(n);
    else if (is(field, "model") && n >= 0 && n <= UINT16_MAX) row.expectedIdentity.modelCode = uint16_t(n);
    else if (std::strlen(field) == 11 && (std::strncmp(field, "rpdo", 4) == 0 || std::strncmp(field, "tpdo", 4) == 0) &&
             field[4] >= '1' && field[4] <= '4' && n >= 0 &&
             (is(field + 5, "_count") || (std::strncmp(field + 5, "_word", 5) == 0 && field[10] >= '1' && field[10] <= '4'))) {
        auto& map = (field[0] == 'r' ? row.rpdo : row.tpdo)[field[4] - '1'];
        if (field[6] == 'c') {
            if (n > UINT8_MAX) return false;
            map.countRaw = uint8_t(n);
        } else map.words[field[10] - '1'] = uint32_t(n);
    } else return false;
    return true;
}
// The pending row is worker-owned. Restore it on failed whole-table validation,
// avoiding a second complete table in the console's bounded formatting frame.
bool editPendingRow(AxisSettingsTable& table, unsigned lane, const char* field, const char* value) {
    AxisSettings& row = table.axes[lane];
    const AxisSettings previous = row;
    if (edit(row, field, value) && validAxisSettings(table)) return true;
    row = previous;
    return false;
}
}
bool ProbeConsole::attachStartup(StartupChecks& checks, AxisSettingsTable& table, AxisSettingsStore& store,
                                 ApplicationEventLog& events, const ApplicationEventStore& eventStore) noexcept {
    if (startup_ || !runtime_) return false;
    startup_ = &checks;
    axisSettings_ = &table;
    axisSettingsStore_ = &store;
    eventLog_ = &events;
    eventStore_ = eventStore;
    startupLoad_ = store.load(table);
    startupTableEdited_ = false;
    if (nodes_) {
        if (!nodes_->edited() && app_.hostInterfaceFacts().interfaceKnown)
            nodes_->loadStartup(table,owner_.lastTimeUs());
        if (nodes_->edited()) {
            for (unsigned i = 0; i < RuntimeNodeTable::CAPACITY; ++i) {
                const auto* row = nodes_->entry(i);
                setAxisSettingsNode(table,i,row ? *row : RuntimeNodeEntry());
            }
        }
    }
    return true;
}
const char* ProbeConsole::startupKeeps() const noexcept {
    if (!startup_)
        return nullptr;
    if (!startupRelease_ || startupEngaged_ || startup_->busy())
        return "startup";
    // The table edit exists only here; dropping it with the recipe would lose it silently.
    return startupTableEdited_ ? "config" : nullptr;
}
bool ProbeConsole::releaseStartup() noexcept {
    if (!startup_)
        return true;
    if (startupKeeps())
        return false;
    startup_ = nullptr;
    axisSettings_ = nullptr;
    axisSettingsStore_ = nullptr;
    startupLoad_ = AxisSettingsLoadReport();
    startupRelease_(startupPlacement_);
    return true;
}
bool ProbeConsole::startupMotionAllowed(const M::Binding& binding) const noexcept {
    return !startupEngaged_ || (startupAxisSettings(binding) && startup_->allowsMotion(binding.logicalAxisId - 1));
}
const AxisSettings* ProbeConsole::startupAxisSettings(const M::Binding& binding) const noexcept {
    if (!startupEngaged_ || !startup_->started() || !binding.logicalAxisId || binding.logicalAxisId > AXIS_SETTINGS_CAPACITY)
        return nullptr;
    const auto& row = startup_->table().axes[binding.logicalAxisId - 1];
    return binding.endpoint.address == row.nodeId ? &row : nullptr;
}
bool ProbeConsole::beginStartup(uint64_t now, uint64_t passive, uint64_t budget, bool stopOthers,
                                uint64_t quietAgeUs) noexcept {
    if (!startup_ || retainsOperation() || (runtime_ && (runtime_->jobActive() || runtime_->pendingTyped())) ||
        owner_.resources().syncArmed || startup_->busy()) return false;
    if (nodes_ && !nodes_->matchesSettings(*axisSettings_)) return false;
    if (stopLine_ && !stopLine_->stop(StopLineCause::REQUEST, now)) return false;
    if (startupOpen_ && !startupOpen_(startupOpenContext_)) return false;
    const bool began = startup_->begin(*axisSettings_, now, passive, budget, stopOthers, quietAgeUs);
    startupEngaged_ = startupEngaged_ || began;
    if (eventLog_) eventLog_->append(ApplicationEventKind::STARTUP, now, APPLICATION_EVENT_BUS, began);
    return began;
}
const char* ProbeConsole::releaseRefusal(bool ending, StartupReleaseCheck& release) const noexcept {
    release = StartupReleaseCheck();
    release.state = StartupRelease::RELEASED; // No lane is named unless releaseCheck below names one.
    if (!startup_ || !startupEngaged_) return "startup_not_engaged";
    if (startup_->busy()) return "startup_busy";
    const auto resources = owner_.resources();
    if (resources.active || resources.queued || resources.nmtPending) return "owner_busy";
    if (resources.syncArmed || resources.syncPending || resources.syncTxPending || (sync_ && sync_->active()))
        return "sync_active";
    if (ending && runtime_ && (runtime_->jobActive() || runtime_->pendingTyped())) return "runtime_busy";
    if (ending && retainsOperation()) return "operation_retained";
    if (resources.inhibited) return "controller_inhibited";
    // Each controlled lane current, released (2100 released and not switched on) and read no longer ago than
    // the per-axis budget. Unknown is not released.
    release = startup_->releaseCheck();
    return release.state == StartupRelease::RELEASED ? nullptr : startupReleaseName(release.state);
}
// error()'s reply, with the lane a releaseCheck reason names and, for release_stale, the evidence age and the
// per-axis budget it exceeds.
void ProbeConsole::refuseRelease(uint32_t id, bool json, const char* command, const char* reason,
                                 const StartupReleaseCheck& release, M::Err code) noexcept {
    const bool lane = release.state == StartupRelease::UNCHECKED || release.state == StartupRelease::UNRESOLVED ||
                      release.state == StartupRelease::ROUTE || release.state == StartupRelease::UNRELEASED ||
                      release.state == StartupRelease::STALE;
    if (!lane) {
        error(id, json, command, reason, false, code);
        return;
    }
    dispatchError_ = true;
    ConsoleText text;
    text.start(json, id, "reply", command);
    if (json) {
        text.add(",\"ok\":false,\"status\":\"%s\",\"detail\":0,\"error\":", M::errToString(code));
        text.string(reason);
    } else
        text.add("rejected (%s)", reason);
    text.add(json ? ",\"axis\":%u" : " axis=%u", unsigned(release.lane));
    if (release.state == StartupRelease::STALE)
        text.add(json ? ",\"age_ms\":%llu,\"budget_ms\":%llu" : " age_ms=%llu budget_ms=%llu",
                 (unsigned long long)(release.ageUs / 1000), (unsigned long long)(release.budgetUs / 1000));
    text.end(json);
    if ((!text.valid || !enqueue(text.bytes, false, id)) && stats_.outputDropped != UINT32_MAX)
        ++stats_.outputDropped;
}
const char* ProbeConsole::endStartup(uint64_t now) noexcept {
    StartupReleaseCheck release;
    return leaveStartup(now, release);
}
const char* ProbeConsole::leaveStartup(uint64_t now, StartupReleaseCheck& release) noexcept {
    // The same gate as a flash write, plus the runtime and retained-operation conditions.
    if (const char* refusal = releaseRefusal(true, release)) return refusal;
    if (!startup_->end(now)) return "startup_refused";
    startupEngaged_ = false;
    if (eventLog_) eventLog_->append(ApplicationEventKind::STARTUP, now, APPLICATION_EVENT_BUS, 2);
    return nullptr;
}
bool ProbeConsole::startupAllowsDispatch(const CanCommand& command, const ConsoleLine* line) noexcept {
    const bool urgentStop = command.kind == CanCommandKind::STOP || command.kind == CanCommandKind::GROUP_STOP ||
        command.priority == CanPriority::AXIS_STOP || command.priority == CanPriority::GROUP_STOP;
    if (resetTestPending_) return urgentStop || (line && is(line->token(0), "log") && is(line->token(1), "show"));
    if (!startupEngaged_) return true;
    const bool motion = command.motion || command.kind == CanCommandKind::ENABLE ||
        command.kind == CanCommandKind::MOVE_ABSOLUTE || command.kind == CanCommandKind::MOVE_RELATIVE ||
        command.kind == CanCommandKind::VELOCITY;
    if (motion && !startup_->allowsMotion(command.channel)) return false;
    if (motion) {
        const auto* row = startupAxisSettings(command.binding);
        if (!row) return false;
        if (auto* axis = motionForAxis(command.binding.logicalAxisId))
            axis->setApplicationLimits(row->minimumSteps, row->maximumSteps, row->maximumRpm);
    }
    if (!line && motion) {
        const auto* row = startupAxisSettings(command.binding);
        const int64_t rpm = command.speedRpm;
        if (!row || rpm > row->maximumRpm || rpm < -int64_t(row->maximumRpm) ||
            (command.kind == CanCommandKind::MOVE_ABSOLUTE &&
             (command.targetSteps < row->minimumSteps || command.targetSteps > row->maximumSteps))) return false;
    }
    if (startup_->busy() && command.priority == CanPriority::ORDINARY && !urgentStop && command.kind != CanCommandKind::RECOVER) {
        if (!line || !(is(line->token(0), "startup") || is(line->token(0), "config") ||
                       is(line->token(0), "log") || is(line->token(0), "help") ||
                       (is(line->token(0), "watchdog") && is(line->token(1), "status")) ||
                       (is(line->token(0), "board-io") && (is(line->token(1), "input") || is(line->token(1), "output"))) ||
                       is(line->token(0), "status") || is(line->token(0), "health") ||
                       is(line->token(0), "job") || is(line->token(0), "result") || is(line->token(0), "release")))
            return false;
    }
    if (line && is(line->token(0), "stopline") && is(line->token(1), "release") && !startup_->ready()) return false;
    // Withdraw a release witness on any potentially changing operation, even when that
    // operation eventually refuses. The inventory also covers commands with multiple forms.
    if (line) {
        size_t count = 0;
        const auto* routes = consoleCommands(count);
        for (size_t i = 0; i < count; ++i) {
            if (is(routes[i].name, line->token(0)) && (routes[i].effect == ConsoleEffect::DEVICE_SETTING ||
                routes[i].effect == ConsoleEffect::DEVICE_ACTION || routes[i].effect == ConsoleEffect::HOST_RECOVERY)) {
                for (unsigned ch = 0; ch < CAN_RUNTIME_AXES; ++ch) startup_->invalidateRelease(ch);
                break;
            }
        }
    } else if (motion || command.kind == CanCommandKind::STOP || command.kind == CanCommandKind::RELEASE) {
        startup_->invalidateRelease(command.channel);
    } else if (command.kind == CanCommandKind::GROUP_STOP || command.kind == CanCommandKind::RECOVER) {
        for (unsigned ch = 0; ch < CAN_RUNTIME_AXES; ++ch) startup_->invalidateRelease(ch);
    }
    return true;
}
void ProbeConsole::observeApplication(const CanRuntimeStatus& status, const CanTerminal* terminals,
                                      unsigned count, uint64_t now) noexcept {
    if (!eventLog_) return;
    // Only an observed boot-up is a drive_reboot; a startup lane's presence miss or return names that instead,
    // and each outage of a checked lane ends in exactly one drive_reboot or lane_returned (backlog S74).
    uint8_t losses = 0, returns = 0;
    if (startupEngaged_) {
        const uint32_t commissioningNode = commissioning_ && commissioning_->active()
            ? commissioning_->target().channel.binding.endpoint.address : 0;
        startup_->advance(owner_.lastTimeUs(), status, commissioningNode);
        const uint8_t reboots = startup_->takeRebootMask();
        losses = startup_->takeLossMask();
        returns = startup_->takeReturnMask();
        for (unsigned i = 0; i < AXIS_SETTINGS_CAPACITY; ++i)
            if (reboots & (1u << i)) eventLog_->append(ApplicationEventKind::DRIVE_REBOOT, now, uint8_t(i));
    }
    for (unsigned i = 0; i < CAN_RUNTIME_AXES; ++i) {
        const auto& axis = status.axes[i];
        auto& previous = eventAxes_[i];
        if (axis.binding.logicalAxisId && M::sameBinding(axis.binding, previous.binding)) {
            if (axis.noResponseGeneration != previous.noResponseGeneration && !eventLost_[i]) {
                eventLost_[i] = true;
                eventLog_->append(ApplicationEventKind::PRESENCE_LOST, now, uint8_t(i));
            }
            if (eventLost_[i] && ((axis.responseKnown && axis.responseUs > axis.noResponseUs) ||
                                  (axis.heartbeatKnown && axis.heartbeatUs > axis.noResponseUs))) {
                eventLost_[i] = false;
                eventLog_->append(ApplicationEventKind::PRESENCE_RETURNED, now, uint8_t(i));
            }
            if (!startupEngaged_ && axis.bootKnown && (!previous.bootKnown || axis.bootUs != previous.bootUs))
                eventLog_->append(ApplicationEventKind::DRIVE_REBOOT, now, uint8_t(i));
            if (axis.fault && !previous.fault) eventLog_->append(ApplicationEventKind::ALARM, now, uint8_t(i));
        }
        if (device_) {
            const auto* node = device_->nodeAt(uint8_t(i));
            if (node && node->emcyCount != eventEmcy_[i]) {
                eventEmcy_[i] = node->emcyCount;
                eventLog_->append(ApplicationEventKind::EMCY, now, uint8_t(i), node->emcy.errorCode);
            }
        }
        MotorControlCANOwner::Health health;
        if (owner_.health(axis.binding, health) && health.resyncs != eventRepair_[i]) {
            eventRepair_[i] = health.resyncs;
            if (health.resyncs) eventLog_->append(ApplicationEventKind::SELF_REPAIR, now, uint8_t(i), health.resyncs);
        }
        previous = axis;
    }
    // An attached axis's loss is already one presence_lost above until it returns, so another miss in that
    // outage adds none.
    for (unsigned i = 0; i < AXIS_SETTINGS_CAPACITY && i < CAN_RUNTIME_AXES; ++i) {
        if ((losses & (1u << i)) && !(eventAxes_[i].binding.logicalAxisId && eventLost_[i]))
            eventLog_->append(ApplicationEventKind::PRESENCE_LOST, now, uint8_t(i));
        if (returns & (1u << i)) eventLog_->append(ApplicationEventKind::LANE_RETURNED, now, uint8_t(i));
    }
    for (unsigned i = 0; i < count; ++i) {
        const auto& terminal = terminals[i];
        if (terminal.kind == CanCommandKind::STOP || terminal.kind == CanCommandKind::GROUP_STOP)
            eventLog_->append(ApplicationEventKind::STOP, now, terminal.channel, unsigned(terminal.outcome));
    }
}
void ProbeConsole::startupActivity(ConsoleText& text, bool json, unsigned lane,
                                   uint64_t now) const noexcept {
    uint64_t since = 0;
    const StartupWait wait = startup_->wait(lane, now, since);
    const auto activity = startup_->activity();
    text.add(json ? ",\"ok\":true,\"axis\":%u,\"section\":\"activity\",\"wait\":\"%s\""
                  : "axis=%u section=activity wait=%s", lane, startupWaitName(wait));
    const auto time = [&](const char* name, bool known, uint64_t value) {
        if (known)
            text.add(json ? ",\"%s\":\"%llu\"" : " %s=%llu", name, (unsigned long long)value);
        else
            text.add(json ? ",\"%s\":null" : " %s=unknown", name);
    };
    const auto number = [&](const char* name, bool known, uint32_t value) {
        if (known)
            text.add(json ? ",\"%s\":%lu" : " %s=%lu", name, (unsigned long)value);
        else
            text.add(json ? ",\"%s\":null" : " %s=unknown", name);
    };
    time("now_us", true, now);
    time("owner_us", true, owner_.lastTimeUs());
    time("advance_us", activity.advanced, activity.lastAdvanceUs);
    time("since_us", wait != StartupWait::NONE, since);
    number("active_axis", activity.activeLane >= 0, uint8_t(activity.activeLane));
    if (activity.activeLane >= 0)
        time("cutoff_us", true, activity.cutoffUs);
    // Sampled by advance(), before a later commissioning completion can hide the reservation.
    const bool reserved = activity.commissioningNode &&
                          startup_->table().axes[lane].nodeId == activity.commissioningNode;
    text.add(json ? ",\"commissioning\":%s" : " commissioning=%s",
             !activity.advanced ? (json ? "null" : "unknown") : reserved ? "true" : "false");

    MotorControlCANOwner::Health health;
    const auto* node = device_ ? device_->nodeAt(uint8_t(lane)) : nullptr;
    const bool handed = node && owner_.health(node->route.binding, health) && health.lastHandoffKnown;
    time("handoff_us", handed, health.lastHandoffUs);
    if (handed)
        text.add(json ? ",\"handoff_accepted\":%s" : " handoff_accepted=%s",
                 health.lastHandoffAccepted ? "true" : "false");

    if (wait == StartupWait::MARKER) {
        number("slot", true, activity.marker.slot);
        number("generation", true, activity.marker.generation);
        text.add(json ? ",\"marker_done\":%s" : " marker_done=%s",
                 owner_.result(activity.marker) ? "true" : "false");
    } else if (wait == StartupWait::READ_CONTEXT || wait == StartupWait::DISCOVERY) {
        // A running discovery can itself own the shared read. Only a matching console
        // operation has a result ID. Never offer the native serial as a release handle.
        const bool scan = wait == StartupWait::DISCOVERY ||
                          (device_ && device_->discovery().ownsRead());
        const auto& read = app_.readContext();
        const uint32_t native = scan ? (device_ ? device_->discoveryOperation() : 0) : read.operation;
        const bool retained = scan ? device_ && device_->discovery().complete()
                                   : read.state != M::ReadState::ACTIVE;
        number(scan ? "discovery_id" : "read_id", native != 0, native);
        if (native)
            text.add(json ? ",\"retained\":%s" : " retained=%s", retained ? "true" : "false");
        uint32_t id = 0;
        for (const auto& op : operations_) {
            if (op.used && native && (scan ? op.discovery && op.nativeOperation == native
                                          : op.readOperation == native)) {
                id = op.id;
                break;
            }
        }
        number("operation_id", id != 0, id);
    }
}
void ProbeConsole::dispatchStartup(const ConsoleLine& line, uint64_t now) noexcept {
    const char* command = line.token(0);
    const char* action = line.token(1);
    const bool show = is(command, "startup") && is(action, "show");
    const bool activity = show && is(line.token(3), "activity");
    int64_t lane = 0;
    // Validate before lazy S2 placement, which can load settings and reserve storage.
    if (show && (line.count > 4 || (line.count >= 3 && !integer(line.token(2), 0, 1, lane)) ||
                 (line.count == 4 && !activity && !is(line.token(3), "wait")))) {
        error(line.id, line.json, command, "invalid_arguments");
        return;
    }
    if (!is(command, "log") && !activity && !startup_ && placeStartup_)
        placeStartup_(startupPlacement_);
    if (!eventLog_ || (!is(command, "log") && (!startup_ || !axisSettings_ || !axisSettingsStore_))) {
        error(line.id, line.json, command, "startup_not_attached"); return;
    }
    ConsoleText text;
    text.start(line.json, line.id, "reply", command);
    const auto reject = [&](const char* reason) { error(line.id, line.json, command, reason); };
    const auto publish = [&]() {
        text.end(line.json);
        if (!text.valid || !enqueue(text.bytes, false, line.id)) {
            if (stats_.outputDropped != UINT32_MAX) ++stats_.outputDropped;
        }
    };
    // A flash write or reset test needs engaged startup, quiet owner work, no SYNC and released evidence on every
    // controlled lane; a refusal names the first missing condition (backlog S31), as `startup end` does.
    StartupReleaseCheck release;
    const char* const flashRefusal = releaseRefusal(false, release);
    const auto refuseFlash = [&]() { refuseRelease(line.id, line.json, command, flashRefusal, release, M::Err::ILLEGAL_VALUE); };
    if (is(command, "config")) {
        if (is(action, "show") && line.count == 4 && integer(line.token(2), 0, 1, lane)) {
            const auto& row = axisSettings_->axes[lane];
            const char* section = line.token(3);
            text.add(line.json ? ",\"ok\":true,\"axis\":%ld,\"section\":\"%s\"" : "axis=%ld section=%s", long(lane), section);
            if (is(section, "identity")) {
                const auto& id = row.expectedIdentity;
                text.add(line.json ? ",\"device_type\":%lu,\"vendor\":%lu,\"product\":%lu,\"model\":%u,\"hardware\":%u,\"software\":%u,\"revision\":%lu,\"firmware\":%u" :
                    " device_type=%lu vendor=%lu product=%lu model=%u hardware=%u software=%u revision=%lu firmware=%u",
                    (unsigned long)id.deviceType, (unsigned long)id.vendorId, (unsigned long)id.productCode, unsigned(id.modelCode),
                    unsigned(id.hardwareVersion), unsigned(id.softwareVersion), (unsigned long)id.revision, unsigned(id.firmwareCode));
            } else if (is(section, "units")) {
                const M::UnitScale scales[] = {row.units.commandStepsPerMotorTurn, row.units.motorTurnsPerLoadTurn,
                    row.units.fullStepsPerMotorTurn, row.units.millimetresPerLoadTurn, row.units.encoder.countsPerUnit};
                const char* const names[] = {"steps_per_turn", "gear", "full_steps", "mm_per_turn", "encoder_scale"};
                for (unsigned i = 0; i < 5; ++i) {
                    const auto& scale = scales[i];
                    text.add(line.json ? ",\"%s\":[%lu,%lu,%u]" : " %s=%lu/%lu(%u)", names[i], (unsigned long)scale.numerator,
                             (unsigned long)scale.denominator, unsigned(scale.source));
                }
                text.add(line.json ? ",\"command_polarity\":%d,\"encoder_basis\":%u,\"encoder_source\":%lu,\"encoder_polarity\":%d" :
                         " command_polarity=%d encoder_basis=%u encoder_source=%lu encoder_polarity=%d", int(row.units.commandPolarity),
                         unsigned(row.units.encoder.basis), (unsigned long)row.units.encoder.sourceId, int(row.units.encoder.polarity));
            } else if (is(section, "io")) {
                text.add(line.json ? ",\"polarity\":%u" : " polarity=%u", unsigned(row.inputPolarity));
                for (unsigned i = 0; i < 7; ++i)
                    text.add(line.json ? ",\"di%u\":%u" : " di%u=%u", i, unsigned(row.inputFunctions[i]));
            } else if (is(section, "expect")) {
                text.add(line.json ? ",\"expect_mode\":\"%s\",\"expect_ramps\":\"%s\",\"expect_inputs\":\"%s\",\"expect_heartbeat\":\"%s\",\"expect_rpdo\":\"%s\",\"expect_tpdo\":\"%s\"" :
                         " expect_mode=%s expect_ramps=%s expect_inputs=%s expect_heartbeat=%s expect_rpdo=%s expect_tpdo=%s",
                         expectPolicyName(row.expectMode), expectPolicyName(row.expectRamps), expectPolicyName(row.expectInputs),
                         expectPolicyName(row.expectHeartbeat), expectPolicyName(row.expectRpdo), expectPolicyName(row.expectTpdo));
                text.add(line.json ? ",\"expect_rpdo_maps\":%u,\"expect_tpdo_maps\":%u,\"accel_min_ms\":%lu,\"accel_max_ms\":%lu,\"decel_min_ms\":%lu,\"decel_max_ms\":%lu,\"heartbeat_min\":%u,\"heartbeat_max\":%u" :
                         " expect_rpdo_maps=%u expect_tpdo_maps=%u accel_min_ms=%lu accel_max_ms=%lu decel_min_ms=%lu decel_max_ms=%lu heartbeat_min=%u heartbeat_max=%u",
                         unsigned(row.expectRpdoMask), unsigned(row.expectTpdoMask), (unsigned long)row.accelerationMinMs,
                         (unsigned long)row.accelerationMaxMs, (unsigned long)row.decelerationMinMs, (unsigned long)row.decelerationMaxMs,
                         unsigned(row.heartbeatMin), unsigned(row.heartbeatMax));
            } else if (std::strlen(section) == 5 && (std::strncmp(section,"rpdo",4) == 0 || std::strncmp(section,"tpdo",4) == 0) && section[4] >= '1' && section[4] <= '4') {
                const auto& map = (section[0] == 'r' ? row.rpdo : row.tpdo)[section[4] - '1'];
                text.add(line.json ? ",\"%s_count\":%u" : " %s_count=%u", section, unsigned(map.countRaw));
                for (unsigned i = 0; i < 4; ++i)
                    text.add(line.json ? ",\"%s_word%u\":%lu" : " %s_word%u=%lu", section, i + 1, (unsigned long)map.words[i]);
            } else { reject("invalid_section"); return; }
        } else if (is(action, "show") && (line.count == 2 || (line.count == 3 && integer(line.token(2), 0, 1, lane)))) {
            const auto& row = axisSettings_->axes[lane];
            text.add(line.json ? ",\"ok\":true,\"axis\":%ld,\"name\":" : "axis=%ld name=", long(lane));
            text.string(row.name);
            text.add(line.json ? ",\"node\":%u,\"drive_profile\":\"%s\",\"required\":%s,\"rpm\":%lu,\"minimum\":%ld,\"maximum\":%ld,\"mode\":%d,\"accel_ms\":%lu,\"decel_ms\":%lu,\"heartbeat\":%u,\"slot\":%d,\"generation\":%lu,\"a\":\"%s\",\"b\":\"%s\"" :
                " node=%u drive_profile=%s required=%s rpm=%lu minimum=%ld maximum=%ld mode=%d accel_ms=%lu decel_ms=%lu heartbeat=%u slot=%d generation=%lu a=%s b=%s",
                unsigned(row.nodeId), row.profile == M::DriveProfile::LICHUAN_C ? "lichuan_c" : "unknown", row.required ? "true" : "false",
                (unsigned long)row.maximumRpm, long(row.minimumSteps), long(row.maximumSteps),
                int(row.mode), (unsigned long)row.accelerationMs, (unsigned long)row.decelerationMs, unsigned(row.heartbeat),
                int(startupLoad_.selectedSlot), (unsigned long)startupLoad_.generation,
                axisSettingsRecordStatusName(startupLoad_.slotStatus[0]), axisSettingsRecordStatusName(startupLoad_.slotStatus[1]));
        } else if (is(action, "set") && line.count == 5 && integer(line.token(2), 0, 1, lane)) {
            if (!editPendingRow(*axisSettings_, unsigned(lane), line.token(3), line.token(4))) {
                reject("invalid_axis_setting"); return;
            }
            startupTableEdited_ = true;
            text.add(line.json ? ",\"ok\":true,\"pending\":true" : "OK pending startup table");
        } else if (line.count == 2 && is(action, "save")) {
            if (flashRefusal) { refuseFlash(); return; }
            const auto result = axisSettingsStore_->save(*axisSettings_, true, false);
            if (result != AxisSettingsSaveStatus::OK) { reject(axisSettingsSaveStatusName(result)); return; }
            startupLoad_ = axisSettingsStore_->load(*axisSettings_);
            startupTableEdited_ = false;
            text.add(line.json ? ",\"ok\":true" : "OK saved");
        } else if (line.count == 2 && is(action, "load")) {
            startupLoad_ = axisSettingsStore_->load(*axisSettings_);
            startupTableEdited_ = false;
            text.add(line.json ? ",\"ok\":true,\"slot\":%d,\"a\":\"%s\",\"b\":\"%s\"" : "OK slot=%d a=%s b=%s", int(startupLoad_.selectedSlot),
                     axisSettingsRecordStatusName(startupLoad_.slotStatus[0]), axisSettingsRecordStatusName(startupLoad_.slotStatus[1]));
        } else if (line.count == 2 && is(action, "defaults")) {
            *axisSettings_ = defaultAxisSettings();
            startupTableEdited_ = true;
            text.add(line.json ? ",\"ok\":true,\"pending\":true" : "OK defaults pending startup");
        } else { reject("invalid_arguments"); return; }
    } else if (is(command, "log")) {
        if (is(action, "reset-test") && line.count == 3 && (is(line.token(2), "software") || is(line.token(2), "task-watchdog"))) {
            if (flashRefusal) { refuseFlash(); return; }
            if (!resetTest_ || resetTestPending_) { reject("reset_test_refused"); return; }
            resetTestPending_ = true;
            if (!resetTest_(is(line.token(2), "task-watchdog"))) {
                resetTestPending_ = false;
                reject("reset_test_unavailable"); return;
            }
            text.add(line.json ? ",\"ok\":true" : "OK reset test armed");
        } else if (is(action, "clear") && line.count == 2) {
            eventLog_->clear(); text.add(line.json ? ",\"ok\":true" : "OK cleared");
        } else if (is(action, "save") && line.count == 2) {
            if (flashRefusal) { refuseFlash(); return; }
            const auto saved = eventLog_->save(eventStore_, true, false);
            if (saved != ApplicationEventSaveStatus::OK) {
                reject(saved == ApplicationEventSaveStatus::UNAVAILABLE ? "log_store_unavailable" : "log_save_failed"); return;
            }
            text.add(line.json ? ",\"ok\":true" : "OK saved");
        } else if (is(action, "show") && (line.count == 2 || (line.count == 3 && integer(line.token(2), 0, APPLICATION_EVENT_CAPACITY - 1, lane)))) {
            text.add(line.json ? ",\"ok\":true,\"reset\":\"%s\",\"raw\":%lu,\"count\":%u,\"overwritten\":%lu" :
                     "reset=%s raw=%lu count=%u overwritten=%lu", mcuResetReasonName(eventLog_->resetReason()),
                     (unsigned long)eventLog_->rawResetReason(), unsigned(eventLog_->size()), (unsigned long)eventLog_->overwritten());
            const auto* event = eventLog_->event(size_t(lane));
            if (event) text.add(line.json ? ",\"event\":\"%s\",\"at_us\":\"%llu\",\"channel\":%u,\"detail\":%lu" :
                     " event=%s at_us=%llu channel=%u detail=%lu", applicationEventName(event->kind), (unsigned long long)event->atUs,
                     unsigned(event->channel), (unsigned long)event->detail);
        } else { reject("invalid_arguments"); return; }
    } else if (is(action, "start") && (line.count == 2 || (line.count == 3 && (is(line.token(2), "continue") || is(line.token(2), "stop"))))) {
        // 500 ms passive window; 500 ms evidence-age cap for a lane whose producer heartbeat is disabled or unknown.
        if (!beginStartup(now, 500000, 10000000, !is(line.token(2), "continue"), 500000)) { reject("startup_refused"); return; }
        text.add(line.json ? ",\"ok\":true" : "OK startup checks started");
    } else if (is(action, "end") && line.count == 2) {
        if (const char* refusal = leaveStartup(now, release)) {
            refuseRelease(line.id, line.json, command, refusal, release, M::Err::ILLEGAL_VALUE); return;
        }
        text.add(line.json ? ",\"ok\":true" : "OK startup ended; nothing sent");
    } else if (is(action, "age") && line.count == 4 && integer(line.token(2), 0, AXIS_SETTINGS_CAPACITY - 1, lane)) {
        int64_t ms = 0;
        if (!is(line.token(3), "auto") && !integer(line.token(3), 1, int64_t(STARTUP_AGE_LIMIT_US / 1000), ms)) {
            reject("invalid_arguments"); return;
        }
        if (!startup_->setAge(unsigned(lane), uint64_t(ms) * 1000, now)) { reject("age_refused"); return; }
        text.add(line.json ? ",\"ok\":true,\"axis\":%ld,\"age_set_ms\":%ld,\"age_source\":\"%s\",\"age_cap_us\":\"%llu\"" :
                 "OK axis=%ld age_set_ms=%ld age_source=%s age_cap_us=%llu", long(lane), long(ms),
                 startupAgeSourceName(startup_->ageSource(unsigned(lane))),
                 (unsigned long long)startup_->serviceAge(unsigned(lane)));
    } else if (is(action, "ack") && line.count == 3 && integer(line.token(2), 0, 1, lane)) {
        if (!startupEngaged_ || !startup_->acknowledge(unsigned(lane))) { reject("ack_refused"); return; }
        text.add(line.json ? ",\"ok\":true" : "OK acknowledged");
    } else if (is(action, "identity") && line.count == 3 && integer(line.token(2), 0, 1, lane)) {
        const auto& check = startup_->report(unsigned(lane)).identity;
        if (check.outcome == M::LICHUAN_C::IdentityOutcome::NONE) { reject("identity_unavailable"); return; }
        const auto& id = check.observed;
        text.add(line.json ? ",\"ok\":true,\"product_match\":%s,\"firmware_unqualified\":%s,\"device\":%lu,\"vendor\":%lu,\"product\":%lu,\"model\":%u,\"hardware\":%u,\"software\":%u,\"revision\":%lu,\"firmware\":%u" :
                 "product_match=%s firmware_unqualified=%s device=%lu vendor=%lu product=%lu model=%u hardware=%u software=%u revision=%lu firmware=%u",
                 check.expectedMatch ? "true" : "false", check.firmwareUnqualified ? "true" : "false",
                 (unsigned long)id.deviceType, (unsigned long)id.vendorId, (unsigned long)id.productCode, unsigned(id.modelCode),
                 unsigned(id.hardwareVersion), unsigned(id.softwareVersion), (unsigned long)id.revision, unsigned(id.firmwareCode));
    } else if (is(action, "mismatch") && line.count == 4 && integer(line.token(2), 0, 1, lane)) {
        int64_t ordinal;
        const auto& r = startup_->report(unsigned(lane));
        if (!integer(line.token(3), 0, r.mismatchCount - 1, ordinal) || !r.mismatchCount) { reject("no_mismatch"); return; }
        const auto& m = r.mismatches[ordinal];
        text.add(line.json ? ",\"ok\":true,\"index\":%u,\"subindex\":%u,\"policy\":\"%s\",\"expected\":%lu,\"maximum\":%lu,\"observed\":%lu" :
                 "index=%04x:%02x policy=%s expected=%lu maximum=%lu observed=%lu", unsigned(m.index), unsigned(m.subindex),
                 expectPolicyName(m.policy), (unsigned long)m.expected, (unsigned long)m.maximum, (unsigned long)m.observed);
    } else if (activity) {
        startupActivity(text, line.json, unsigned(lane), now);
    } else if (show && line.count == 4) {
        // Backlog S63/S31 (2026-12-15): what the lane waits for and since when, the passive window that `heard`
        // covers, and the outcome, in a record of its own: the full `startup show` record has no room left. Since
        // image X (2026-12-15) also whether the check ended because no reuse marker could reopen its route.
        uint64_t since = 0;
        const StartupWait wait = startup_->wait(unsigned(lane), now, since);
        const auto& r = startup_->report(unsigned(lane));
        text.add(line.json ? ",\"ok\":true,\"axis\":%ld,\"section\":\"wait\",\"busy\":%s,\"outcome\":\"%s\",\"wait\":\"%s\",\"wait_ms\":%llu,\"passive_ms\":%llu,\"heard\":%s,\"marker_unavailable\":%s" :
                 "axis=%ld section=wait busy=%s outcome=%s wait=%s wait_ms=%llu passive_ms=%llu heard=%s marker_unavailable=%s",
                 long(lane), startup_->busy() ? "true" : "false", startupOutcomeName(r.outcome), startupWaitName(wait),
                 (unsigned long long)(wait != StartupWait::NONE && now > since ? (now - since) / 1000 : 0),
                 (unsigned long long)(startup_->passiveUs() / 1000), r.heard ? "true" : "false",
                 r.markerUnavailable ? "true" : "false");
        text.readRefusal(line.json, r.refusal);
    } else if (show) {
        text.add(line.json ? ",\"ok\":true,\"ready\":%s,\"busy\":%s,\"axis\":%ld,\"motion_allowed\":%s,\"engaged\":%s" :
                 "ready=%s busy=%s axis=%ld motion_allowed=%s engaged=%s", startup_->ready() ? "true" : "false", startup_->busy() ? "true" : "false", long(lane),
                 startup_->allowsMotion(unsigned(lane)) ? "true" : "false", startupEngaged_ ? "true" : "false");
        const auto& r = startup_->report(unsigned(lane));
        text.add(line.json ? ",\"outcome\":\"%s\",\"heard\":%s,\"answered\":%s,\"unresolved\":%s,\"released\":%s,\"heartbeat_known\":%s,\"heartbeat\":%u,\"firmware_unqualified\":%s,\"mismatch_count\":%u,\"blocking_count\":%u" :
                 " outcome=%s heard=%s answered=%s unresolved=%s released=%s heartbeat_known=%s heartbeat=%u firmware_unqualified=%s mismatch_count=%u blocking_count=%u",
                 startupOutcomeName(r.outcome), r.heard ? "true" : "false", r.answered ? "true" : "false", r.unresolved ? "true" : "false",
                 r.released ? "true" : "false", r.heartbeatKnown ? "true" : "false", unsigned(r.heartbeat),
                 r.identity.firmwareUnqualified ? "true" : "false", unsigned(r.mismatchCount), unsigned(r.blockingCount));
        // The lane's host evidence-age cap: how the startup chose it ("none" once it does not set it), the value the
        // service store holds (18446744073709551615 is lifecycle-only validity) and the explicit setting (0 automatic).
        text.add(line.json ? ",\"age_source\":\"%s\",\"age_cap_us\":\"%llu\",\"age_set_ms\":%lu" :
                 " age_source=%s age_cap_us=%llu age_set_ms=%lu", startupAgeSourceName(startup_->ageSource(unsigned(lane))),
                 (unsigned long long)startup_->serviceAge(unsigned(lane)),
                 (unsigned long)(startup_->ageSetting(unsigned(lane)) / 1000));
    } else { reject("invalid_arguments"); return; }
    publish();
}
} // namespace MotorControlCANExample
