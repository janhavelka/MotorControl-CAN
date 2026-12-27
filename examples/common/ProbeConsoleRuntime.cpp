// SPDX-License-Identifier: MIT
#include "CanRuntimeMotion.h"
#include "ApplicationIo.h"
#include "HeadlessJob.h"
#include "ProbeConsoleText.h"
#include <cstring>

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace L = M::LICHUAN_C;
namespace {
bool is(const char* x, const char* y) { return !std::strcmp(x, y); }
bool identity(const CanIdentity& a, const CanIdentity& b) {
    return a.token && a.token == b.token && a.source == b.source && a.requestId == b.requestId;
}
bool whole(const char* text, int64_t minimum, int64_t maximum, int64_t& value) {
    M::Rational n;
    if (!M::parseExactNumber(text, n) || n.denominator != 1 || n.numerator < minimum || n.numerator > maximum) return false;
    value = n.numerator;
    return true;
}
const char* admissionName(CanAdmission a) {
    switch (a) {
    case CanAdmission::DUPLICATE: return "duplicate_id";
    case CanAdmission::QUEUE_FULL: return "runtime_queue_full";
    case CanAdmission::RESULTS_FULL: return "runtime_results_full";
    case CanAdmission::STOP_HELD: return "runtime_stop_held";
    case CanAdmission::INHIBITED: return "runtime_motion_inhibited";
    case CanAdmission::UNAVAILABLE: return "node_unavailable";
    case CanAdmission::IDS_EXHAUSTED: return "IDS_EXHAUSTED";
    default: return "runtime_command_invalid";
    }
}
bool usesMotionAttachment(const CanCommand& command, const char* name) {
    return command.motion || command.priority == CanPriority::AXIS_STOP ||
           is(name, "mode") || is(name, "motor-release") || is(name, "alarm-clear") ||
           is(name, "position-clear");
}
}
ProbeMotion* CanRuntimeMotion::lineAxis(const ConsoleLine& line) const noexcept {
    if (auto* change = console_.motionForChange(line)) return change;
    const char* name = line.token(0);
    int64_t axis;
    if (is(name, "enable") || is(name, "motor-release") || is(name,"mode") ||
        (is(name,"stop") && whole(line.token(1), 1, UINT32_MAX, axis))) {
        return whole(line.token(1), 1, UINT32_MAX, axis) ? console_.motionForAxis(uint32_t(axis)) : nullptr;
    }
    return console_.selectedMotion();
}
const L::ReadTarget* CanRuntimeMotion::lineTarget(const ConsoleLine& line, const CanCommand& command,
                                                  L::ReadTarget& named) const noexcept {
    const char* name = line.token(0);
    // `host` and `useaddr` replace the selection, so they address the node they name. The selection they replace
    // can lag the live route by a configuration step taken outside the console (the bench PDO experiment): its
    // binding matched no lane, and the line fell to lane 0 and was refused there whenever lane 0 held an armed
    // motion (S2 image R soak 2026-12-11, c001/0035). A name no lane holds leaves the console's own refusal.
    if (is(name, "host") || is(name, "useaddr")) {
        const bool host = is(name, "host");
        int64_t address = 0, subaxis = 0;
        if (!whole(line.token(1), host ? 0 : 1, host ? CAN_RUNTIME_AXES - 1 : 127, address) ||
            (line.count > 2 && !whole(line.token(2), 0, UINT16_MAX, subaxis)))
            return nullptr;
        for (unsigned i = 0; i < CAN_RUNTIME_AXES; ++i) {
            const auto& endpoint = named.channel.binding.endpoint;
            if (boundTarget(i, named) &&
                (host ? i == unsigned(address)
                      : endpoint.protocol == M::Protocol::CANOPEN && endpoint.address == address &&
                            endpoint.subaxis == subaxis))
                return &named;
        }
        return nullptr;
    }
    // Reads and settings can address a selected node without a motion attachment.
    if (!usesMotionAttachment(command, name)) return console_.app_.selected();
    const auto* attachment = lineAxis(line);
    return attachment ? &attachment->target() : nullptr;
}
CanRuntimeMotion::Line* CanRuntimeMotion::findLine(const CanIdentity& id) noexcept {
    for (auto& line : lines_) if (identity(line.id, id)) return &line;
    return nullptr;
}
bool CanRuntimeMotion::pendingConsole() const noexcept {
    for (const auto owner : textOwners_) if (owner) return true;
    return false;
}
void CanRuntimeMotion::submitLine(const ConsoleLine& line, const char* bytes, size_t size, uint64_t now) noexcept {
    const char* name = line.token(0);
    const char* first = line.token(1);
    CanCommand c;
    c.kind = CanCommandKind::CONSOLE_LINE;
    // Numbered commands retain their caller ID. Human input uses its own producer namespace.
    c.id.source = line.json ? CanSource::CONSOLE : CanSource::CONSOLE_HUMAN;
    c.id.requestId = line.json ? line.id : nextLine_ < UINT32_MAX ? ++nextLine_ : 0;
    c.deadlineUs = console_.lineDeadline(line, now);
    c.noDeadline = !c.deadlineUs;
    c.motion = is(name,"move") || is(name,"moveby") || is(name,"moveto") || is(name,"enable") ||
        (is(name,"home") && !is(first,"methods") && !is(first,"check") && !is(first,"read")) ||
        (is(name,"velocity") && !is(first,"read"));
    c.inspectOnly = is(name,"repair") || (is(name,"watchdog") && is(first,"status")) ||
        (is(name,"board-io") && (is(first,"input") || is(first,"output"))) || is(name,"release") || is(name,"result") || is(name,"cancel") || is(name,"job") ||
        is(name,"help") || is(name,"caps") || is(name,"version") || is(name,"status") || is(name,"health") ||
        is(name,"nodes") || is(name,"startup") || is(name,"config") || is(name,"log") || is(name,"timing") || is(name,"stats") || is(name,"drv") || is(name,"memory") || is(name,"profile");
    // `reuse` and `txlifetime` change the owner's host-side link policy and send nothing themselves. `reuse accept`
    // is the documented way back after a long absence stopped reuse, and it is needed exactly while the node is
    // Offline: gating it closed that path (S2 2026-12-10, node 2 unplugged: refused node_unavailable).
    c.localPolicyAccess = (c.inspectOnly && !is(name,"startup")) || is(name,"host") || is(name,"useaddr") ||
                          is(name,"reuse") || is(name,"txlifetime") ||
                          (is(name,"startup") && (is(first,"show") || is(first,"age")));
    c.passiveQuery = is(name,"status") || is(name,"health") || is(name,"result") ||
        (is(name,"startup") && is(first,"show") && is(line.token(3),"activity")) ||
        (is(name,"job") && is(first,"status")) || (is(name,"log") && is(first,"show")) ||
        (is(name,"repair") && (is(first,"status") || is(first,"queue") || is(first,"bus") ||
         is(first,"event") || is(first,"event-status") || is(first,"get") || is(first,"controller") ||
         is(first,"transfer") || (is(first,"schedule") && line.count == 3) || (is(first,"bus-policy") && line.count == 2)));
    if (is(name,"stop")) {
        c.priority = is(first,"all") ? CanPriority::GROUP_STOP : CanPriority::AXIS_STOP;
        c.fast = !(is(first,"normal") || is(line.token(2),"normal"));
    } else if (is(name,"stopline") && is(first,"stop")) c.priority = CanPriority::GROUP_STOP;
    else if (is(name,"recover") || (is(name,"bitrate") && is(first,"reopen"))) c.priority = CanPriority::RECOVERY;
    size_t count = 0;
    const auto* commands = consoleCommands(count);
    const ConsoleCommand* row = nullptr;
    for (size_t i = 0; i < count && !row; ++i) if (is(name, commands[i].name)) row = &commands[i];
    // The inventory row, not the verb text, decides. DEVICE_READ rows (probe, read, discover, monitor,
    // capture-read) build only SDO uploads through the L::prepare* read contexts, or act locally, so an
    // uncertain end cannot have moved the drive and does not fence motion on the lane (S60). Sub-verbs
    // such as `home read` or `velocity read` belong to setting/action rows and keep the fence.
    c.readOnly = row && row->effect == ConsoleEffect::DEVICE_READ;
    bool laneFound = false;
    L::ReadTarget named;
    const auto* target = lineTarget(line, c, named);
    if (target) {
        c.binding = target->channel.binding;
        c.nodeGeneration = target->nodeGeneration;
        for (unsigned i = 0; i < CAN_RUNTIME_AXES; ++i) {
            L::ReadTarget configured;
            if (boundTarget(i, configured) && M::sameBinding(c.binding, configured.channel.binding)) {
                c.channel = uint8_t(i);
                laneFound = true;
                break;
            }
        }
    }
    const auto reject = [&](const char* reason) {
        if (c.priority == CanPriority::GROUP_STOP)
            console_.dropRefusedStop(line, now);
        const auto drops = console_.stats_.outputDropped;
        console_.error(line.id, line.json, name, reason, c.priority != CanPriority::ORDINARY);
        if (console_.stats_.outputDropped != drops) canRuntimeNoteOutputLoss(ingress_, true);
    };
    if ((!laneFound && (c.priority == CanPriority::AXIS_STOP ||
          (console_.nodes_ && c.priority != CanPriority::GROUP_STOP && usesMotionAttachment(c, name)))) ||
        (target && !laneFound && !c.inspectOnly && c.priority != CanPriority::RECOVERY &&
         c.priority != CanPriority::GROUP_STOP && !is(name, "host") && !is(name, "useaddr"))) {
        reject("runtime_axis_lane_unavailable");
        return;
    }
    if (line.json)
        for (const auto& waiting : lines_)
            if (waiting.id.token && waiting.json && waiting.id.requestId == line.id) { reject("duplicate_id"); return; }
    if (!c.id.requestId) { reject("IDS_EXHAUSTED"); return; }
    unsigned slot;
    if (c.priority == CanPriority::ORDINARY) {
        // Preserve the large record slot for the commands which actually need it.
        slot = size < COMPACT_BYTES && !textOwners_[1] ? 1 : 0;
        if (textOwners_[slot]) { reject("runtime_line_queue_full"); return; }
    } else {
        slot = c.priority == CanPriority::AXIS_STOP ? ORDINARY_LINES + 2 * c.channel + c.fast :
               c.priority == CanPriority::GROUP_STOP ? TEXT_SLOTS - 2 : TEXT_SLOTS - 1;
        if (textOwners_[slot]) { reject("runtime_control_held"); return; }
    }
    Line* receiver = nullptr;
    for (auto& pending : lines_) if (!pending.id.token) { receiver = &pending; break; }
    if (!receiver) { reject("runtime_results_full"); return; }
    const bool newMove = is(name, "moveby") || is(name, "moveto") ||
        (is(name, "move") && (is(first, "absolute") || is(first, "relative") || is(first, "angle")));
    uint8_t estimatedChannel = 0;
    if (newMove && !(line.count >= 3 && is(line.token(line.count - 2), "deadline"))) {
        if (auto* motion = lineAxis(line)) {
            const auto estimate = console_.estimateLineDeadline(line, *motion, now, c.deadlineUs);
            if (!estimate) {
                const auto drops = console_.stats_.outputDropped;
                console_.error(line.id, line.json, name, estimate.msg, false, estimate.code, estimate.detail);
                if (console_.stats_.outputDropped != drops) canRuntimeNoteOutputLoss(ingress_, true);
                return;
            }
            c.noDeadline = false;
            estimatedChannel = uint8_t(c.channel + 1);
        }
    }
    char* text = textBuffer(slot);
    if (slot >= ORDINARY_LINES && size >= SHORT_BYTES) {
        // Keep valid stop/recovery commands with long runs of separator whitespace compact.
        size_t used = 0;
        if (line.json) used = size_t(std::snprintf(text, SHORT_BYTES, "@%lu ", static_cast<unsigned long>(line.id)));
        for (unsigned n = 0; n < line.count; ++n) {
            const size_t length = std::strlen(line.token(n));
            if (used + length + (n != 0) >= SHORT_BYTES) { reject("invalid_arguments"); return; }
            if (n) text[used++] = ' ';
            std::memcpy(text + used, line.token(n), length); used += length;
        }
        text[used] = 0;
    } else {
        std::memcpy(text, bytes, size);
        text[size] = 0;
    }
    c.textSlot = uint16_t(slot);
    CanIdentity assigned;
    const auto admission = canRuntimeSubmit(ingress_, c, now, assigned);
    if (admission != CanAdmission::ACCEPTED) { reject(admissionName(admission)); return; }
    receiver->id = assigned;
    receiver->estimatedChannel = estimatedChannel;
    textOwners_[slot] = assigned.token;
    if (slot < ORDINARY_LINES && is(name, "stopline") && is(first, "release")) {
        // A release cannot acquire a line or wait out failed health or a pressed stop button.
        releaseGeneration_[slot] = console_.stopLine_ && (!console_.boardIo_ || console_.boardIo_->stopButtonClear())
            ? console_.stopLine_->releaseGeneration() : UINT64_MAX;
    }
    receiver->json = line.json;
    if (row) {
        receiver->name = row->name;
        const auto effect = row->effect;
        const bool deviceWork = effect == ConsoleEffect::DEVICE_READ || effect == ConsoleEffect::DEVICE_SETTING ||
                                effect == ConsoleEffect::DEVICE_ACTION;
        const bool independent = is(name, "nodes") || is(name, "memory") || is(name, "discover") || is(name, "sync") || is(name, "stopline") || is(name, "board-io") || is(name, "watchdog") ||
                                 (is(name, "nmt") && is(line.token(2), "broadcast"));
        receiver->checkTarget = !independent && (c.binding.logicalAxisId || deviceWork || is(name, "timing"));
    }
}
void CanRuntimeMotion::rememberTerminal(const ProbeConsole::Operation& op) noexcept {
    for (auto& pending : lines_) {
        if (!pending.id.token || pending.operation != op.id || pending.settled) continue;
        pending.succeeded = op.succeeded;
        pending.uncertain = op.uncertain;
        pending.nativeOperation = op.nativeOperation ? op.nativeOperation : op.readOperation;
        if (op.motion && op.attachment) {
            const auto* stop = op.stop ? op.attachment->stopResult(op.stop == 1 ? L::StopKind::HALT : L::StopKind::QUICK_STOP) : nullptr;
            const auto* result = stop ? &stop->result : op.attachment->normalResult(op.nativeOperation);
            if (result && result->id == op.nativeOperation) {
                if (result->state == M::ActionState::ACTIVE) return;
                pending.succeeded = result->state == M::ActionState::SUCCEEDED;
                pending.uncertain = result->uncertain;
                pending.nativeOperation = result->nativeOperation;
                pending.nativeOutcome = result->outcome;
                pending.execution = result->execution;
                pending.completion = result->completion;
                pending.abortCode = result->abortCode;
                pending.abortKnown = result->abortKnown;
                pending.checked = stop && pending.succeeded && !pending.uncertain && stop->sequenced.present &&
                                  stop->sequenced.completion == M::ActionCompletion::OBSERVED;
                pending.settled = true;
            }
        } else if (op.groupStop && console_.groupStop_ && console_.groupStop_->result().id == op.nativeOperation) {
            const auto& group = console_.groupStop_->result();
            if (group.state == M::ActionState::ACTIVE) return;
            pending.succeeded = group.state == M::ActionState::SUCCEEDED;
            pending.uncertain = group.uncertain;
            pending.settled = true;
            for (unsigned i = 0; i < CAN_RUNTIME_AXES; ++i)
                for (unsigned n = 0; n < console_.groupStop_->memberCount(); ++n) {
                    const auto* member = console_.groupStop_->member(n);
                    if (member->logicalAxisId != ingress_.groupBindings[i].logicalAxisId) continue;
                    pending.affectedMask |= canAxisBit(i);
                    if (member->accepted && member->finished && !member->stop.result.uncertain &&
                        member->stop.sequenced.completion == M::ActionCompletion::OBSERVED)
                        pending.checkedMask |= canAxisBit(i);
                    if (member->accepted && member->stop.result.uncertain) pending.uncertainMask |= canAxisBit(i);
                }
        } else if (!op.monitor && !op.ioSample && op.readOperation) {
            const auto& read = console_.app_.readContext();
            if (read.operation == op.readOperation && read.state != M::ReadState::EMPTY && read.state != M::ReadState::ACTIVE) {
                pending.succeeded = read.state == M::ReadState::SUCCEEDED;
                pending.uncertain = read.uncertain;
                pending.abortKnown = read.evidencePresent && read.evidence.abortValid;
                pending.abortCode = read.evidence.abortCode;
                pending.settled = true;
            }
        }
        pending.settled |= op.terminal;
        break;
    }
}
bool CanRuntimeMotion::dispatchLine(const CanCommand& c, uint64_t now, CanTerminal& out) noexcept {
    Line* pending = findLine(c.id);
    if (!pending) {
        out.outcome = CanOutcome::FAILED;
        out.status = M::Status(M::Err::INVALID_CONFIG, 0, "console_identity_missing");
        return true;
    }
    if (!pending->dispatched)
        return startLine(c, *pending, console_.parsed_, now, out);
    const auto* op = console_.operation(pending->operation);
    if (op) rememberTerminal(*op);
    if (!pending->settled) return false;
    out.nativeOperation = pending->nativeOperation;
    out.nativeOutcome = pending->nativeOutcome;
    out.execution = pending->execution;
    out.completion = pending->completion;
    out.abortKnown = pending->abortKnown;
    out.abortCode = pending->abortCode;
    out.uncertain = pending->uncertain;
    out.checkedStandstill = pending->checked;
    out.checkedMask = pending->checkedMask;
    out.uncertainMask = pending->uncertainMask;
    out.affectedMask = pending->affectedMask;
    out.outcome = pending->succeeded ? CanOutcome::SUCCEEDED :
        pending->nativeOutcome == M::ActionOutcome::CANCELLED ? CanOutcome::CANCELLED : CanOutcome::FAILED;
    if (!pending->succeeded) out.status = M::Status(M::Err::PROTOCOL_ERROR,0,"see_retained_console_terminal");
    return true;
}
bool CanRuntimeMotion::startLine(const CanCommand& c, Line& pending, ConsoleLine& line, uint64_t now, CanTerminal& out) noexcept {
    // Recheck the original reservation after supervision, immediately before dispatch.
    // A deferred command has not yet created a native operation.
    if (!canRuntimeMayDispatch(ingress_, c, now, out)) return true;
    const unsigned slot = c.textSlot;
    if (slot >= TEXT_SLOTS || textOwners_[slot] != c.id.token) {
        out.outcome = CanOutcome::FAILED;
        out.status = M::Status(M::Err::INVALID_CONFIG, 0, "console_text_identity_missing");
        return true;
    }
    if (pending.estimatedChannel == UINT8_MAX) {
        out.outcome = CanOutcome::REFUSED;
        out.status = M::Status(M::Err::INVALID_CONFIG, 0, "move_intent_changed_while_queued");
        return true;
    }
    const char* text = textBuffer(slot);
    if (!parseConsoleLine(text, std::strlen(text), line)) {
        out.outcome = CanOutcome::REFUSED;
        out.status = M::Status(M::Err::ILLEGAL_VALUE, 0, "invalid_line");
        return true;
    }
    const char* name = line.token(0);
    const bool control = is(name,"cancel") || is(name,"recover") || (is(name,"sync") && is(line.token(1),"disarm"));
    if (c.priority != CanPriority::AXIS_STOP && c.priority != CanPriority::GROUP_STOP &&
        (control ? console_.controlCount_ == ProbeConsole::CONTROL_REPLIES : console_.ordinaryCount_ == ProbeConsole::ORDINARY_REPLIES)) {
        if (canRuntimeDeferDispatch(ingress_, c.id)) return false;
        out.outcome = CanOutcome::FAILED;
        out.status = M::Status(M::Err::INVALID_CONFIG, 0, "console_dispatch_reservation_lost");
        return true;
    }
    // A queued device command cannot acquire an axis that was absent at submission.
    if (c.priority != CanPriority::GROUP_STOP && pending.checkTarget) {
        L::ReadTarget named;
        const auto* target = lineTarget(line, c, named);
        const bool same = target ? M::sameBinding(c.binding, target->channel.binding) &&
                                   c.nodeGeneration == target->nodeGeneration : !c.binding.logicalAxisId;
        if (!same) {
            out.outcome = CanOutcome::REFUSED;
            out.status = M::Status(M::Err::INVALID_CONFIG, 0, "console_axis_changed_while_queued");
            return true;
        }
    }
    const char* blocked = !console_.startupAllowsDispatch(c, &line) ? "startup_check_required" :
        board_.check ? board_.check(board_.context, c, &line, now, out.guardUs) : nullptr;
    // Compare after the board guard and any deferral. Ingress and STOP may share a timestamp.
    if (!blocked && console_.stopLine_ && line.count == 2 && is(name, "stopline") && is(line.token(1), "release") &&
        (slot >= ORDINARY_LINES || releaseGeneration_[slot] == UINT64_MAX ||
         releaseGeneration_[slot] != console_.stopLine_->status().stopGeneration)) {
        out.outcome = CanOutcome::REFUSED;
        out.status = M::Status(M::Err::INVALID_CONFIG, int32_t(StopLineRefusal::STALE_REQUEST),
                               "stopline_release_superseded");
        return true;
    }
    const auto drops = console_.stats_.outputDropped;
    pending.dispatched = true;
    textOwners_[slot] = 0;
    console_.dispatchError_ = false;
    lineStopExecuted_ = false;
    const uint32_t previous = console_.nextOperation_;
    if (blocked) {
        console_.dropRefusedStop(line, now);
        console_.error(line.id, line.json, name, blocked, false, M::Err::INVALID_CONFIG, 0,
                       out.guardUs ? blocked : nullptr, out.guardUs);
    } else {
        console_.queuedUs_ = now - c.submittedUs;
        console_.queuedDeadlineUs_ = c.deadlineUs;
        console_.executingLine_ = c.id;
        console_.dispatch(line, now);
        console_.executingLine_ = CanIdentity();
        console_.queuedDeadlineUs_ = 0;
        console_.queuedUs_ = 0;
    }
    pending.responded = console_.stats_.outputDropped == drops;
    if (console_.nextOperation_ != previous) pending.operation = console_.nextOperation_;
    if (!console_.dispatchError_ && line.count > 1 &&
        (is(name, "speed") || is(name, "accel") || is(name, "decel") || is(name, "motion"))) {
        for (auto& waiting : lines_)
            if (waiting.id.token && !waiting.dispatched && waiting.estimatedChannel == c.channel + 1)
                waiting.estimatedChannel = UINT8_MAX;
    }
    if (!console_.dispatchError_ && board_.accepted) board_.accepted(board_.context, c, &line, now);
    if (!pending.operation) {
        if (lineStopExecuted_) {
            pending.lineStopReply = true;
            out.status = lineStopResult_;
            out.outcome = lineStopResult_ ? CanOutcome::SUCCEEDED : CanOutcome::FAILED;
            out.uncertain = lineStopState_.state == StopLineState::UNKNOWN;
            return true;
        }
        out.outcome = console_.dispatchError_ ? CanOutcome::REFUSED : CanOutcome::SUCCEEDED;
        if (console_.dispatchError_) out.status = M::Status(M::Err::INVALID_CONFIG, 0,
                                                            blocked ? blocked : "console_command_refused");
        return true;
    }
    return false;
}
void CanRuntimeMotion::deliverConsole() noexcept {
    for (auto& pending : lines_) {
        if (!pending.id.token) continue;
        CanTerminal result;
        if (!canRuntimeInspect(ingress_, pending.id, result) || result.outcome == CanOutcome::PENDING) continue;
        if (pending.lineStopReply) {
            if (console_.controlCount_ == ProbeConsole::CONTROL_REPLIES ||
                !console_.stopLineReply(pending.json, pending.json ? pending.id.requestId : 0,
                                        lineStopState_, result.status, true)) continue;
        } else if (!pending.responded) {
            if (console_.controlCount_ == ProbeConsole::CONTROL_REPLIES) continue;
            console_.error(pending.json ? pending.id.requestId : 0, pending.json, pending.name, result.status.msg,
                           true, result.status.code, result.status.detail, result.guardUs ? result.status.msg : nullptr,
                           result.guardUs);
            pending.responded = true;
        }
        for (auto& owner : textOwners_) if (owner == pending.id.token) owner = 0;
        if (canRuntimeTake(ingress_, pending.id, result)) pending = Line();
    }
}
void CanRuntimeMotion::dispatchJob(const ConsoleLine& line, uint64_t now) noexcept {
    const char* sub = line.token(1);
    if (is(sub, "status") && line.count == 3) {
        int64_t lane;
        if (!whole(line.token(2), 0, CAN_RUNTIME_AXES - 1, lane)) {
            console_.error(line.id, line.json, "job", "invalid_job_lane");
            return;
        }
        const auto& job = job_.status();
        const JobCommandEvidence& move = job.motion[lane];
        const JobCommandEvidence& stop = job.stop[lane];
        ConsoleText reply;
        reply.start(line.json, line.id, "reply", "job");
        reply.add(line.json ? ",\"ok\":true,\"lane\":%u,\"run_id\":%lu" : "lane=%u run=%lu",
                  unsigned(lane), static_cast<unsigned long>(job.runId));
        const JobCommandEvidence* records[] = {&move, &stop};
        for (const auto* record : records) {
            const char* name = record == &move ? "motion" : "stop";
            reply.add(line.json ? ",\"%s\":{\"id\":%lu,\"token\":\"%llu\",\"native\":%lu,\"outcome\":%u,"
                                  "\"uncertain\":%s,\"standstill\":%s,\"fast\":%s,\"us\":\"%llu\"}"
                                : " %s id=%lu token=%llu native=%lu outcome=%u uncertain=%s standstill=%s fast=%s us=%llu",
                      name, static_cast<unsigned long>(record->id.requestId),
                      static_cast<unsigned long long>(record->id.token), static_cast<unsigned long>(record->nativeOperation),
                      unsigned(record->outcome), record->uncertain ? "true" : "false",
                      record->checkedStandstill ? "true" : "false", record->fast ? "true" : "false",
                      static_cast<unsigned long long>(record->completedUs));
        }
        reply.end(line.json);
        if (reply.valid) console_.enqueue(reply.bytes, false, line.id);
        return;
    }
    bool ok = false;
    if (line.count == 2) {
        if (is(sub,"status")) ok = true;
        else if (is(sub,"load")) ok = job_.reloadDemo();
        else if (is(sub,"start")) ok = job_.start(now);
        else if (is(sub,"stop")) ok = job_.stop(now);
    } else if (is(sub,"load") && (line.count == 6 || line.count == 7)) {
        int64_t p1, p2, rpm1, rpm2, delay = 1000;
        ok = whole(line.token(2), INT32_MIN, INT32_MAX, p1) && whole(line.token(3), 1, INT32_MAX, rpm1) &&
             whole(line.token(4), INT32_MIN, INT32_MAX, p2) && whole(line.token(5), 1, INT32_MAX, rpm2) &&
             (line.count == 6 || whole(line.token(6), 1, UINT32_MAX, delay)) &&
             job_.loadDemo(int32_t(p1), uint32_t(rpm1), int32_t(p2), uint32_t(rpm2), uint32_t(delay));
    } else if (is(sub,"ack") && line.count == 4) {
        int64_t run, step;
        ok = whole(line.token(2),1,UINT32_MAX,run) && whole(line.token(3),0,UINT32_MAX,step) &&
             job_.acknowledge(uint32_t(run), uint32_t(step));
    }
    if (!ok) {
        console_.error(line.id,line.json,"job","job_arguments_configuration_or_state");
        return;
    }
    const auto& job = job_.status();
    ConsoleText reply;
    reply.start(line.json,line.id,"reply","job");
    reply.add(line.json ? ",\"ok\":true,\"job_state\":\"%s\",\"reason\":\"%s\",\"run_id\":%lu,\"step\":%lu"
                        : "state=%s reason=%s run=%lu step=%lu",
              jobStateName(job.state),jobReasonName(job.reason),static_cast<unsigned long>(job.runId),
              static_cast<unsigned long>(job.stepIndex));
    const auto mask = [&](const char* jsonName, const char* humanName, const CanAxisMask& bits) {
        reply.add(line.json ? ",\"%s\":" : " %s=", line.json ? jsonName : humanName);
#if MOTORCONTROLCAN_SDO_CHANNELS > 32
        reply.add(line.json ? "\"0x" : "0x");
        for (unsigned word = (CAN_RUNTIME_AXES + 31) / 32; word > 0; --word)
            reply.add("%08lx", static_cast<unsigned long>(canAxisWord(bits, word - 1)));
        if (line.json) reply.add("\"");
#else
        reply.add("%u", unsigned(bits));
#endif
    };
    mask("started_axes", "started", job.startedAxes);
    mask("stop_attempted", "stop-attempted", job.stopAttempted);
    mask("stop_confirmed", "confirmed", job.stopConfirmed);
    mask("stop_unconfirmed", "unconfirmed", job.stopUnconfirmed);
    if (!job.terminalStatus) {
        if (job.guardUs)
            reply.add(line.json ? ",\"guard_us\":\"%llu\"" : " guard-us=%llu",
                      static_cast<unsigned long long>(job.guardUs));
        reply.add(line.json ? ",\"terminal_error\":" : " terminal-error=");
        const size_t errorStart = reply.used;
        reply.string(job.terminalStatus.msg);
        // A board callback may supply more text than fits alongside the fixed job fields.
        if (!reply.valid || reply.used + 3 > sizeof reply.bytes) {
            reply.used = errorStart;
            reply.valid = true;
            reply.string(M::errToString(job.terminalStatus.code));
        }
    }
    reply.end(line.json);
    if (reply.valid) console_.enqueue(reply.bytes, false, line.id);
}
} // namespace MotorControlCANExample
