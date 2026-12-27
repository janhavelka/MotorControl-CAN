// SPDX-License-Identifier: MIT
// HOST_FAKE: real shared console/owner/session paths, synthetic drive evidence only.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
static unsigned checks = 0;
static bool asyncTraffic = false;
#define CHECK(value) do { ++checks; if (!(value)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #value); std::abort(); } } while (false)
#include "ProbeConsole.h"
#include "RuntimeNodeTable.h"
#include "support/MoveRig.h"

namespace {
using namespace MoveRig;
struct Bytes {
    std::string output;
    bool blocked = false;
    static bool write(void* context, uint8_t byte) {
        Bytes& self = *static_cast<Bytes*>(context);
        if (self.blocked) return false;
        self.output += char(byte);
        return true;
    }
    E::ProbeCallbacks callbacks() {
        E::ProbeCallbacks value;
        value.context = this;
        value.writeByte = write;
        return value;
    }
};
struct ConsoleRig : Rig {
    Bytes bytes;
    E::ProbePlatform platform;
    E::ProbeApp app;
    L::ReadTarget first, second;
    E::ProbeMotion motionOne, motionTwo;
    E::GroupStopMember members[2];
    E::GroupStop group;
    E::ProbeConsole console;
    explicit ConsoleRig(bool selected = true)
        : Rig(true), platform(bytes.callbacks()), app(owner, platform), first(current(1)),
          second(current(2)), motionOne(app, owner, one.a, first, one.coordinates, one.witness),
          motionTwo(app, owner, two.a, second, two.coordinates, two.witness),
          group(app, owner, members, 2), console(app, owner, platform) {
        serviceSession = serviceTwo = false;
        CHECK(app.openAxis(one.a, first, L::SettingsModel::CL86_C, now) == &one.a);
        CHECK(app.openAxis(two.a, second, L::SettingsModel::CL86_C, now) == &two.a);
        CHECK(console.attachMotion(motionOne));
        CHECK(console.attachMotion(motionTwo));
        CHECK(console.attachGroupStop(group));
        if (selected)
            CHECK(app.select(first));
        CHECK(!wire.sentCount);
    }
    void prepare() {
        for (unsigned node = 1; node <= 2; ++node) {
            readIdentity(node);
            writeThrough(0x6040, 2, 0x000f, node);
        }
        for (unsigned node = 1; node <= 2; ++node) {
            Axis& x = axis(node);
            readState(x.state, STATE_MASK, node);
            x.coordinates.originKnown = true;
            x.coordinates.originSource = M::ScaleSource::QUALIFIED;
            x.witness = witness(*this, x.drive.position, M::RelativeBasis::ACTUAL, node);
            L::MoveOptions opt = options();
            opt.maximumAgeUs = 100000;
            opt.observationIntervalUs = 10000;
            CHECK((node == 1 ? motionOne : motionTwo).setMovePrerequisites(
                x.state, x.identity, evidence(), profile(), nullptr, moveOptions(opt, node)));
            L::MoveReplacementEvidence replacement;
            replacement.gate = L::MoveChangeGate::MEASURED;
            replacement.record = 5301;
            replacement.model = L::SettingsModel::CL86_C;
            replacement.firmware = evidence().firmware;
            replacement.parameterMask = 15;
            replacement.fallingEdgeQualified = replacement.immediateQualified = true;
            replacement.completionQualified = replacement.stopQualified = true;
            L::MoveFeedbackRelation relation;
            relation.record = 5302;
            relation.binding = x.coordinates.binding;
            relation.nodeGeneration = current(node).nodeGeneration;
            relation.referenceGeneration = x.coordinates.referenceGeneration;
            relation.sameIncrement = true;
            CHECK((node == 1 ? motionOne : motionTwo).setMoveReplacementPrerequisites(replacement, &relation));
            x.drive.travelReads = 1000;
            x.drive.velocity = 30;
        }
    }
    void tick() {
        now += TICK;
        if (wire.rxRead == wire.rxWrite) wire.rxRead = wire.rxWrite = 0;
        for (; served < wire.sentCount; ++served) {
            if (holdTx && wire.pending[served]) break;
            if (dropped[served]) continue;
            M::Frame reply;
            FakeDrive& d = wire.sent[served].id == 0x602 ? two.drive : one.drive;
            if (d.answer && !d.mute && replyTo(wire.sent[served], d, reply))
                wire.push(reply, now, owner.controllerEpoch());
        }
        CHECK(app.service(now));
        console.service(now);
    }
    void turns(unsigned count) { while (count--) tick(); }
    void line(const std::string& text) {
        for (char byte : text) console.feed(uint8_t(byte), now);
        console.feed('\n', now);
    }
    std::string command(const std::string& text) {
        const size_t start = bytes.output.size();
        const std::string identity = "\"id\":" + text.substr(1, text.find(' ') - 1) + ",";
        line(text);
        for (unsigned n = 0; n < 4000; ++n) {
            tick();
            const std::string output = bytes.output.substr(start);
            const size_t reply = output.find(identity);
            if (reply != std::string::npos && output.find('\n', reply) != std::string::npos)
                return output;
        }
        std::fprintf(stderr, "No reply to %s. Output since command: %s\n", text.c_str(), bytes.output.substr(start).c_str());
        CHECK(false);
        return "";
    }
    E::StopPolicy policy() const {
        E::StopPolicy result;
        result.options.service = reads();
        result.options.observationIntervalUs = 1000;
        result.options.maximumAgeUs = 100000;
        result.deadlineUs = result.bestEffortDeadlineUs = now + LEAD;
        return result;
    }
    void startBoth() {
        prepare();
        CHECK(app.select(first));
        command("@1 accel 100 ms");
        command("@2 decel 200 ms");
        CHECK(app.select(second));
        command("@3 accel 100 ms");
        command("@4 decel 200 ms");
        CHECK(app.select(first));
        line("@11 move absolute 16000 steps native 120 configured deadline 10000");
        CHECK(app.select(second));
        line("@12 move absolute 24000 steps native 90 configured deadline 10000");
        for (unsigned n = 0; n < 300 && (!one.drive.edges || !two.drive.edges ||
                one.a.moveObservation().state != M::ReadState::SUCCEEDED ||
                two.a.moveObservation().state != M::ReadState::SUCCEEDED); ++n) tick();
        if (one.drive.edges != 1 || two.drive.edges != 1)
            std::fprintf(stderr, "console output: %s\n", bytes.output.c_str());
        CHECK(one.drive.edges == 1 && two.drive.edges == 1);
        CHECK(one.drive.moving && two.drive.moving);
        CHECK(motionOne.normalResult().state == M::ActionState::ACTIVE);
        CHECK(motionTwo.normalResult().state == M::ActionState::ACTIVE);
    }
};
void contains(const std::string& text, const char* expected) {
    if (text.find(expected) == std::string::npos)
        std::fprintf(stderr, "missing %s in %s\n", expected, text.c_str());
    CHECK(text.find(expected) != std::string::npos);
}
void independentStopAndSelection() {
    ConsoleRig r;
    CHECK(r.console.motionForAxis(101) == &r.motionOne);
    CHECK(r.console.motionForAxis(102) == &r.motionTwo);
    CHECK(r.console.attachMotion(r.motionOne));
    CHECK(r.console.selectedMotion() == &r.motionOne);
    r.startBoth();
    CHECK(r.console.selectedMotion() == &r.motionTwo);
    CHECK(!r.console.detachMotion(101));
    const uint32_t otherId = r.motionTwo.normalResult().id;
    CHECK(r.motionOne.setStopPrerequisites(r.one.a.moveObservation(), r.policy()));
    const unsigned start = r.wire.sentCount;
    // Explicit logical axis ignores the current selection; omitted kind means fast.
    r.line("@13 stop 101");
    CHECK(r.motionOne.stopRetained(L::StopKind::QUICK_STOP));
    CHECK(!r.motionTwo.stopRetained(L::StopKind::QUICK_STOP));
    r.turns(50);
    CHECK(wordsFrom(r, start, 0x000b, 1) == 1);
    CHECK(wordsFrom(r, start, 0x000b, 2) == 0);
    CHECK(r.two.drive.moving && r.motionTwo.normalResult().id == otherId);
    contains(r.bytes.output, "\"command\":\"stop\",\"ok\":true,\"status\":\"OK\",\"result\":\"accepted\",\"operation_id\":3,\"axis_id\":101");
    CHECK(r.app.selected() && r.app.selected()->channel.binding.logicalAxisId == 102);
    // The stop ends axis one's move, whose records fill the two ordinary reply slots. A line
    // fed directly while they are full gets no reply (outputDropped), so let that move's
    // terminal record out first.
    const char* moveTerminal = "\"type\":\"terminal\",\"id\":11,\"command\":\"move\"";
    for (unsigned n = 0; n < 200 && r.bytes.output.find(moveTerminal) == std::string::npos; ++n)
        r.tick();
    contains(r.bytes.output, moveTerminal);
    const std::string pending = r.command("@14 result 2");
    contains(pending, "\"result\":\"pending\"");
    CHECK(!r.console.stats().outputDropped);
    const unsigned sent = r.wire.sentCount;
    contains(r.command("@15 stop 99"), "\"ok\":false");
    CHECK(!downloadsFrom(r, sent, 0x6040, 2));
}
void groupHasIndependentOutputAndResults() {
    ConsoleRig r;
    r.startBoth();
    E::RuntimeNodeTable table(r.owner, r.services, r.app);
    r.console.attachNodeTable(table);
    CHECK(r.motionOne.setStopPrerequisites(r.one.a.moveObservation(), r.policy()));
    // Axis two deliberately lacks stop prerequisites. Its refusal cannot delay axis one.
    r.bytes.blocked = true;
    uint8_t padding[E::ProbePlatform::OUTPUT_CAPACITY];
    std::memset(padding, ' ', sizeof padding);
    CHECK(r.platform.writeOutput(padding, sizeof padding - r.platform.stats().outputUsed));
    r.line("@20 stats");
    r.line("@21 version");
    const unsigned start = r.wire.sentCount;
    r.line("@22 stop all");
    CHECK(r.group.memberCount() == 2);
    CHECK(r.group.member(0)->accepted && !r.group.member(1)->accepted);
    if (E::RuntimeNodeTable::CAPACITY >= 3) {
        auto idle = *table.entry(0);
        idle.nodeId = 37;
        CHECK(r.group.result().state == M::ActionState::ACTIVE);
        CHECK(table.add(idle, r.now) && table.slotFor(37) == 2);
        CHECK(table.setRole(2, E::NodeRole::MONITOR_ONLY, r.now));
        CHECK(table.remove(2, r.now));
    }
    r.turns(50);
    CHECK(wordsFrom(r, start, 0x000b, 1) == 1);
    CHECK(!wordsFrom(r, start, 0x000b, 2));
    CHECK(r.two.drive.moving);
    CHECK(r.group.result().state == M::ActionState::FAILED && r.group.result().uncertain);
    // End the unrelated synthetic curve so the finite wire capture stays bounded while
    // the deliberately blocked byte sink drains all retained records.
    r.two.drive.remaining = 0;
    r.bytes.blocked = false;
    r.turns(400);
    contains(r.bytes.output, "\"type\":\"group_stop_axis\"");
    contains(r.bytes.output, "\"axis_id\":101,\"accepted\":true");
    contains(r.bytes.output, "\"axis_id\":102,\"accepted\":false");
    contains(r.bytes.output, "\"axis_count\":2");
    CHECK(r.motionOne.stopRetained(L::StopKind::QUICK_STOP));
    contains(r.command("@23 release 3"), "\"ok\":true");
    CHECK(!r.motionOne.stopRetained(L::StopKind::QUICK_STOP));
    CHECK(r.motionOne.retained() && r.motionTwo.retained());
}
void changeAndCancelFollowCapturedAxis() {
    ConsoleRig r;
    r.startBoth();
    CHECK(r.console.selectedMotion() == &r.motionTwo);
    const uint32_t oldOne = r.motionOne.normalResult().id;
    const uint32_t oldTwo = r.motionTwo.normalResult().id;
    const unsigned start = r.wire.sentCount;
    // The operation identity, rather than the current selection, chooses the axis.
    r.line("@30 move speed 1 60 immediate");
    CHECK(r.motionOne.normalResult().id != oldOne);
    CHECK(r.motionOne.normalResult(oldOne));
    CHECK(r.motionTwo.normalResult().id == oldTwo);
    r.turns(16);
    CHECK(downloadsFrom(r, start, 0x6081, 1) == 1);
    CHECK(!downloadsFrom(r, start, 0x6081, 2));
    CHECK(r.app.selected()->channel.binding.logicalAxisId == 102);
    // Cancel axis one's replacement while axis two is selected. It is a local
    // withdrawal and cannot overwrite or stop axis two's live result.
    r.line("@31 cancel 3");
    r.turns(2);
    CHECK(r.motionOne.normalResult().state != M::ActionState::ACTIVE);
    CHECK(r.motionTwo.normalResult().id == oldTwo);
    CHECK(r.two.drive.moving);
}
void dropOnlyTheSelectedAxisRecord() {
    ConsoleRig r(false);
    E::AxisRecords first, second;
    r.motionOne.attachRecords(first);
    r.motionTwo.attachRecords(second);
    E::ProbeMotion duplicate(r.app, r.owner, r.one.a, r.first, r.one.coordinates, r.one.witness);
    // Leave room for another attachment so capacity cannot mask a duplicate axis.
    CHECK(r.console.detachMotion(r.second.channel.binding.logicalAxisId));
    CHECK(!r.console.attachMotion(duplicate));
    CHECK(r.console.attachMotion(r.motionTwo));
    // Both axes deliberately hold the same record. Its CRC cannot identify the axis.
    L::MeasuredRecord record;
    record.kind = L::RecordKind::ENABLE;
    std::memcpy(record.evidence, "multi-axis", sizeof "multi-axis");
    record.model = L::SettingsModel::CL86_C;
    record.identity.deviceType = DEVICE_TYPE;
    record.enable.modeRaw = 1;
    record.enable.modeBasis = record.enable.starts.basis = L::RecordBasis::MEASURED;
    record.enable.starts.count = 1;
    record.enable.starts.reports[0].statusword = 0x8437;
    record.enable.starts.reports[0].monitor = 1;
    E::RecordSlot slot;
    L::RecordRefusal refusal;
    CHECK(r.motionOne.loadRecord(record, refusal, slot));
    CHECK(r.motionTwo.loadRecord(record, refusal, slot));
    const char* refused = "axis_id_of_an_attached_axis_required";
    contains(r.command("@50 record drop enable"), refused);
    CHECK(!r.app.selected() && r.app.select(r.first));
    // The borrowed target changed after registration. Reject even if the first route matches.
    r.second.channel.binding.logicalAxisId = r.first.channel.binding.logicalAxisId;
    contains(r.command("@51 record drop enable"), refused);
    r.second = r.current(2);
    E::RecordView view;
    CHECK(r.motionOne.showRecord(slot, view) && r.motionTwo.showRecord(slot, view));
    CHECK(!r.wire.sentCount);

    r.startBoth();
    const auto one = r.motionOne.normalResult().id;
    const auto two = r.motionTwo.normalResult().id;
    const unsigned sent = r.wire.sentCount;
    r.line("@52 record drop enable"); // Inspect before the next turn services either move.
    CHECK(r.motionOne.showRecord(slot, view) && !r.motionTwo.showRecord(slot, view));
    CHECK(r.motionOne.normalResult().id == one && r.motionTwo.normalResult().id == two);
    CHECK(r.motionOne.normalResult().state == M::ActionState::ACTIVE);
    CHECK(r.motionTwo.normalResult().state == M::ActionState::ACTIVE);
    CHECK(r.console.selectedMotion() == &r.motionTwo && r.wire.sentCount == sent);

    // Node 1 boots after the trigger. Keep its uncertain result and the peer's arrival
    // through both a refused discard and a successful one on the old attachment.
    M::Frame boot = frame(0x701, 1);
    boot.data[0] = 0;
    r.wire.push(boot, r.now, r.owner.controllerEpoch());
    r.two.drive.remaining = 0;
    r.two.drive.velocity = 0;
    r.turns(200);
    CHECK(r.motionOne.normalResult().id == one && r.motionOne.normalResult().uncertain);
    CHECK(r.motionOne.normalResult().outcome == M::ActionOutcome::INVALIDATED);
    CHECK(r.motionTwo.normalResult().id == two && !r.motionTwo.normalResult().uncertain);
    CHECK(r.motionTwo.normalResult().outcome == M::ActionOutcome::OBSERVED);
    const Saved<E::MotionResult> lost(r.motionOne.normalResult()), peer(r.motionTwo.normalResult());
    const unsigned beforeDrop = r.wire.sentCount;
    CHECK(r.motionTwo.loadRecord(record, refusal, slot));
    CHECK(r.current(1).nodeGeneration == r.first.nodeGeneration + 1);
    CHECK(r.app.select(r.current(1)) && !r.console.selectedMotion());
    ++r.first.channel.binding.bindingGeneration;
    contains(r.command("@53 record drop enable"), refused);
    --r.first.channel.binding.bindingGeneration;
    CHECK(r.motionOne.showRecord(slot, view) && r.motionTwo.showRecord(slot, view));
    contains(r.command("@54 record drop enable"), "\"state\":\"empty\"");
    CHECK(!r.motionOne.showRecord(slot, view) && r.motionTwo.showRecord(slot, view));
    contains(r.command("@55 result 1"), "\"outcome\":\"INVALIDATED\"");
    contains(r.command("@56 result 2"), "\"outcome\":\"OBSERVED\"");
    lost.unchanged(r.motionOne.normalResult());
    peer.unchanged(r.motionTwo.normalResult());
    CHECK(!r.console.selectedMotion() && r.wire.sentCount == beforeDrop);
}
void ambiguousSelectionNeverChoosesFirstAxis() {
    ConsoleRig r(false);
    r.prepare();
    CHECK(!r.app.selected() && !r.console.selectedMotion());
    const unsigned before = r.wire.sentCount;
    contains(r.command("@40 move absolute 16000 steps native 30 configured"), "\"ok\":false");
    contains(r.command("@41 stop fast"), "\"ok\":false");
    CHECK(r.wire.sentCount == before);
    r.readState(r.one.state, ENABLE_MASK, 1);
    r.readState(r.two.state, ENABLE_MASK, 2);
    CHECK(r.motionOne.setStopPrerequisites(r.one.state, r.policy()));
    CHECK(r.motionTwo.setStopPrerequisites(r.two.state, r.policy()));
    r.line("@42 stop 101");
    CHECK(r.motionOne.stopRetained(L::StopKind::QUICK_STOP));
    r.turns(30);
    r.line("@43 stop all");
    CHECK(r.group.memberCount() == 2);
    CHECK(r.group.member(1)->accepted);
    r.turns(40);
    CHECK(!r.app.selected());
    CHECK(wordsFrom(r, before, 0x000b, 1) == 1);
    CHECK(wordsFrom(r, before, 0x000b, 2) == 1);
}
}
// Prompt 62: `stopline` and a line trip. The console reads, drops or releases the line; a trip
// the application did not ask for starts one fast group stop over every attached axis.
struct FakeLine {
    bool run = false;
    bool fail = false;
    unsigned raises = 0;
    static M::Status write(void* p, bool level) {
        auto& self = *static_cast<FakeLine*>(p);
        if (level) ++self.raises;
        if (self.fail) return M::Status(M::Err::INVALID_CONFIG, 17, "GPIO write failed");
        self.run = level;
        return M::Ok();
    }
};
void failedLineTripUnderPressure() {
    ConsoleRig r;
    FakeLine out;
    E::StopLinePins pins;
    pins.context = &out;
    pins.writeRun = FakeLine::write;
    E::StopLine line(pins, E::StopLineConfig());
    CHECK(r.console.attachStopLine(line) && r.group.attachLine(line));
    CHECK(line.begin(r.now) && line.service(r.now, true) && line.release(r.now));
    r.startBoth();
    // Axis one lacks stop prerequisites. Its refusal cannot block the peer.
    CHECK(r.motionTwo.setStopPrerequisites(r.two.a.moveObservation(), r.policy()));
    r.bytes.blocked = true;
    uint8_t padding[E::ProbePlatform::OUTPUT_CAPACITY];
    std::memset(padding, ' ', sizeof padding);
    CHECK(r.platform.writeOutput(padding, sizeof padding - r.platform.stats().outputUsed));
    const unsigned start = r.wire.sentCount;
    const size_t blockedAt = r.bytes.output.size();
    out.fail = true;
    CHECK(line.service(r.now, false));
    CHECK(line.status().state == E::StopLineState::UNKNOWN && line.status().trips == 1);
    // The failed write leaves this fake high. Console service initiates the group.
    CHECK(out.run && out.raises == 1 && !r.group.result().id && r.wire.sentCount == start);
    r.turns(70);
    const auto& group = r.group.result();
    CHECK(group.cause == E::GroupStopCause::LINE_TRIP && group.kind == L::StopKind::QUICK_STOP);
    CHECK(group.lineAttached && !group.line && group.line.detail == 17);
    CHECK(group.lineState == E::StopLineState::UNKNOWN && group.lineCause == E::StopLineCause::UNHEALTHY);
    CHECK(group.state == M::ActionState::FAILED && group.uncertain);
    CHECK(r.bytes.output.size() == blockedAt && out.run);
    CHECK(r.group.memberCount() == 2);
    const auto& first = *r.group.member(0);
    const auto& second = *r.group.member(1);
    CHECK(first.finished && !first.accepted && first.stop.result.uncertain && !first.stop.result.id);
    CHECK(second.finished && second.accepted && !second.stop.result.uncertain);
    CHECK(second.stop.result.completion == M::ActionCompletion::OBSERVED);
    CHECK(!downloadsFrom(r, start, 0x6040, 1) && wordsFrom(r, start, 0x000b, 2) == 1);
    CHECK(r.one.drive.moving && !r.two.drive.moving);
    // Recover local STOP before draining. Retain the original group and both axis results.
    Saved<E::GroupStopResult> held(group);
    Saved<E::GroupStopMember> refused(first), observed(second);
    out.fail = false;
    CHECK(line.service(r.now, true) && line.status().state == E::StopLineState::STOPPED);
    r.one.drive.remaining = 0; // Finish the first move. Its only remaining word is its own rearm.
    r.bytes.blocked = false;
    r.turns(400);
    CHECK(!out.run && out.raises == 1);
    CHECK(downloadsFrom(r, start, 0x6040, 1) == 1 && wordsFrom(r, start, 0x000f, 1) == 1);
    CHECK(downloadsFrom(r, start, 0x6040, 2) == 1);
    held.unchanged(group);
    refused.unchanged(first);
    observed.unchanged(second);
    const auto output = r.bytes.output.substr(blockedAt);
    contains(output, "\"cause\":\"line-trip\",\"line\":\"unknown\","
                     "\"line_cause\":\"unhealthy\",\"line_status\":\"INVALID_CONFIG\"");
    contains(output, "\"axis_id\":101,\"accepted\":false");
    contains(output, "\"outcome\":\"REFUSED\",\"uncertain\":true,\"native_operation\":0");
    contains(output, "\"axis_id\":102,\"accepted\":true,\"status\":\"OK\",\"detail\":0,"
                     "\"outcome\":\"OBSERVED\",\"uncertain\":false");
    contains(output, "\"outcome\":\"UNCONFIRMED\",\"uncertain\":true");
    CHECK(!r.motionOne.stopRetained(L::StopKind::QUICK_STOP) && r.motionTwo.stopRetained(L::StopKind::QUICK_STOP));
    contains(r.command("@23 release 3"), "\"ok\":true");
    CHECK(!r.motionTwo.stopRetained(L::StopKind::QUICK_STOP));
    CHECK(r.motionOne.retained() && r.motionTwo.retained());
}
void refusedCommandsStillDropTheLine() {
    ConsoleRig r;
    FakeLine out;
    E::StopLinePins pins;
    pins.context = &out;
    pins.writeRun = FakeLine::write;
    E::StopLine line(pins, E::StopLineConfig());
    CHECK(r.console.attachStopLine(line) && r.group.attachLine(line));
    CHECK(line.begin(r.now) && line.service(r.now, true) && line.release(r.now));
    contains(r.command("@40 stop all typo"), "invalid_group_stop_arguments");
    CHECK(!out.run && line.status().cause == E::StopLineCause::GROUP_STOP);
    CHECK(line.service(r.now, true) && line.release(r.now));
    r.line("@41 status");
    r.line("@41 stopline stop");
    CHECK(!out.run && line.status().cause == E::StopLineCause::REQUEST);
    r.turns(200);
    contains(r.bytes.output, "duplicate_id");
    CHECK(line.service(r.now, true) && line.release(r.now));
    r.line("@42 status");
    r.line("@42 stop all fast");
    CHECK(!out.run && line.status().cause == E::StopLineCause::GROUP_STOP);
    CHECK(!r.group.result().id && !r.wire.sentCount);
}
void stopLineCommandsAndTrip() {
    ConsoleRig r;
    contains(r.command("@30 stopline status"), "\"error\":\"stop_line_not_fitted\"");
    FakeLine out;
    E::StopLinePins pins;
    pins.context = &out;
    pins.writeRun = FakeLine::write;
    E::StopLineConfig timing; // No pulse or gap: this rig's moves span many unserviced turns.
    E::StopLine line(pins, timing);
    E::StopLine other(pins, timing);
    CHECK(r.console.attachStopLine(line) && !r.console.attachStopLine(other));
    CHECK(r.group.attachLine(line));
    CHECK(line.begin(r.now));
    contains(r.command("@31 stopline"), "\"error\":\"stopline_status_stop_or_release_required\"");
    contains(r.command("@32 stopline release"), "\"detail\":3"); // UNHEALTHY: never serviced.
    CHECK(!out.run);
    CHECK(line.service(r.now, true));
    const std::string released = r.command("@33 stopline release");
    contains(released, "\"ok\":true");
    contains(released, "\"state\":\"released\"");
    CHECK(out.run);
    contains(r.command("@34 stopline stop"), "\"state\":\"stopped\",\"cause\":\"request\"");
    CHECK(!out.run && !r.group.result().id); // An explicit line stop starts no group.
    CHECK(line.service(r.now, true));
    const unsigned beforeRelease = r.wire.sentCount;
    contains(r.command("@35 stopline release"), "\"ok\":true");
    r.turns(10);
    CHECK(r.wire.sentCount == beforeRelease); // Releasing sends nothing: no enable, clear or motion.
    // Both axes move; axis one has stop prerequisites, axis two deliberately not.
    r.startBoth();
    CHECK(r.motionOne.setStopPrerequisites(r.one.a.moveObservation(), r.policy()));
    CHECK(out.run && line.service(r.now, true));
    const unsigned start = r.wire.sentCount;
    CHECK(line.service(r.now, false)); // The application reports itself unhealthy: a trip.
    CHECK(!out.run && line.status().trips == 1);
    r.turns(50);
    CHECK(r.group.memberCount() == 2 && r.group.result().cause == E::GroupStopCause::LINE_TRIP);
    CHECK(r.group.member(0)->accepted && !r.group.member(1)->accepted);
    CHECK(wordsFrom(r, start, 0x000b, 1) == 1); // Fast stop on axis one only.
    contains(r.bytes.output, "\"cause\":\"line-trip\",\"line\":\"stopped\",\"line_cause\":\"unhealthy\"");
    // The trip is answered once: health returning neither releases nor stops again.
    CHECK(line.service(r.now, true));
    r.turns(20);
    CHECK(!out.run && line.status().state == E::StopLineState::STOPPED);
    CHECK(wordsFrom(r, start, 0x000b, 1) == 1);
    // A second trip while the first group still holds the slot waits, reported once, sends nothing.
    // End axis two's unrelated synthetic curve so the finite wire capture stays bounded.
    r.two.drive.remaining = 0;
    const size_t idAt = r.bytes.output.rfind("\"operation_id\":", r.bytes.output.find("\"cause\":\"line-trip\""));
    CHECK(idAt != std::string::npos);
    const unsigned long groupId = std::strtoul(r.bytes.output.c_str() + idAt + 15, nullptr, 10);
    const auto firstGroup = r.group.result().id;
    for (unsigned n = 0; n < 4000 && !r.console.drained(); ++n) r.tick();
    contains(r.command("@38 stopline release"), "\"detail\":4"); // Stale health, no configured gap.
    CHECK(!out.run && line.service(r.now, true));
    contains(r.command("@36 stopline release"), "\"ok\":true");
    CHECK(line.service(r.now, false) && line.status().trips == 2 && !out.run);
    r.turns(400);
    contains(r.bytes.output, "\"type\":\"stop_line_trip\"");
    contains(r.bytes.output, "\"group_stop\":\"group_stop_storage_unavailable\",\"pending\":true");
    CHECK(r.bytes.output.find("stop_line_trip") == r.bytes.output.rfind("stop_line_trip"));
    CHECK(wordsFrom(r, start, 0x000b, 1) == 1);
    // Releasing the first group lets the pending trip start its own group stop.
    char release[32];
    std::snprintf(release, sizeof release, "@37 release %lu", groupId);
    contains(r.command(release), "\"ok\":true");
    r.turns(50);
    CHECK(r.group.result().cause == E::GroupStopCause::LINE_TRIP && r.group.result().id != firstGroup);
    CHECK(r.group.memberCount() == 2);
}
int main() {
    failedLineTripUnderPressure();
    refusedCommandsStillDropTheLine();
    stopLineCommandsAndTrip();
    independentStopAndSelection();
    groupHasIndependentOutputAndResults();
    changeAndCancelFollowCapturedAxis();
    dropOnlyTheSelectedAxisRecord();
    ambiguousSelectionNeverChoosesFirstAxis();
    std::printf("multi-axis console: %u checks\n", checks);
}
