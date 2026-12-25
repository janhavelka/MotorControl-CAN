// SPDX-License-Identifier: MIT
// HOST_FAKE: shared console/ProbeMotion over the actual owner, SDO engine and AxisSession.
// Qualification and server reports are synthetic; none qualify a drive or a physical movement.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
static unsigned checks = 0;
static const char* scenario = "";
#define CHECK(condition)                                                                           \
    do {                                                                                           \
        ++checks;                                                                                  \
        if (!(condition)) {                                                                        \
            std::fprintf(stderr, "%s:%d: %s [%s]\n", __FILE__, __LINE__, #condition, scenario);    \
            std::abort();                                                                          \
        }                                                                                          \
    } while (false)
#include "ProbeConsole.h"
#include "ProbeMotion.h"
#include "ApplicationIo.h"
#include "CanRuntimeMotion.h"
#include "HeadlessJob.h"
#include "support/VelocityRig.h"

namespace {
using namespace VelocityRig;
struct Bytes {
    std::string text;
    static bool write(void* context, uint8_t value) {
        static_cast<Bytes*>(context)->text += char(value);
        return true;
    }
    E::ProbeCallbacks callbacks() {
        E::ProbeCallbacks c;
        c.context = this;
        c.writeByte = write;
        return c;
    }
};
void contains(const std::string& value, const char* expected) {
    if (value.find(expected) == std::string::npos)
        std::fprintf(stderr, "Missing [%s] in %s\n", expected, value.c_str());
    CHECK(value.find(expected) != std::string::npos);
}
struct ConsoleRig : Rig {
    Bytes bytes;
    E::ProbePlatform platform;
    E::ProbeApp app;
    L::ReadTarget live;
    M::AxisReference reference;
    E::ProbeMotion motion;
    E::ProbeConsole console;
    L::DriverContext inputs, driver;
    MotionLimitsRig::Evidence homeLimits;
    bool home = false, triggered = false, muteTrigger = false;
    unsigned homeCycles = 0;
    bool reportWordSevenSpeed = false;
    ConsoleRig()
        : platform(bytes.callbacks()), app(owner, platform), live(target()),
          motion(app, owner, session, live, axis, reference), console(app, owner, platform) {
        serviceSession = false;
        CHECK(app.select(live));
        CHECK(app.openAxis(session, live, L::SettingsModel::CL86_C, now) == &session);
        CHECK(console.attachMotion(motion));
        CHECK(wire.sentCount == 0);
    }
    // Reuse the velocity server for transport, identity and ordinary observation fields. This
    // finite extension supplies only the method-29 waveform already used by homing_owner_test.
    bool answer(const M::Frame& sent, M::Frame& reply) {
        const uint16_t index = indexOf(sent);
        const unsigned sub = sent.data[3];
        // A client abort (prompt 55's timeout cleanup) is no download: the server counts it, never answers.
        if (reportWordSevenSpeed && sent.data[0] == 0x40 && index == 0x606c && drive.status == 3)
            drive.velocity = 123; // Encoder report after word 7 and before any word 15.
        if (!home && sent.data[0] == 0x40 && index == 0x2500) {
            reply = frame(sent.id - 0x600 + 0x580, 8);
            reply.data[0] = 0x4b;
            reply.data[1] = sent.data[1];
            reply.data[2] = sent.data[2];
            reply.data[3] = sent.data[3];
            reply.data[4] = 1; // Open loop in this synthetic fixture.
            return true;
        }
        if (!home || sent.data[0] == 0x80)
            return drive.respond(sent, reply);
        const bool download = sent.data[0] != 0x40;
        bool custom = false;
        uint32_t raw = 0;
        if (download) {
            if (index == 0x6040) {
                const uint32_t word = valueOf(sent);
                CHECK(sent.data[0] == 0x2b && sub == 0 && (word == 15 || word == 31));
                if (word == 31) {
                    triggered = true;
                    homeCycles = 0;
                    if (muteTrigger)
                        return false;
                }
            } else {
                CHECK(sent.data[0] == (index == 0x6098 ? 0x2f : 0x23));
                CHECK((index == 0x6098 && sub == 0 && valueOf(sent) == 29) ||
                      (index == 0x6099 && sub == 1 && valueOf(sent) == 120) ||
                      (index == 0x6099 && sub == 2 && valueOf(sent) == 60) ||
                      (index == 0x609a && sub == 0 && valueOf(sent) == 100) ||
                      (index == 0x607c && sub == 0 && valueOf(sent) == 0));
            }
            custom = true;
        } else if (index == 0x2400) {
            raw = !sub ? 16 : sub == 2 ? 1 : 0; // DI0 origin function; other configuration zero.
            custom = true;
        } else if (index == 0x2200 || index == 0x2201) {
            raw = index == 0x2201 ? 3200 : 0;
            custom = true;
        } else if (index == 0x2101) {
            raw = triggered && homeCycles < 3 ? 1 : 0;
            custom = true;
        } else if (index == 0x2100 && triggered) {
            ++homeCycles;
            drive.monitor = homeCycles < 3 ? L::MONITOR_RUNNING : L::MONITOR_HOMING_COMPLETE;
            drive.status = homeCycles < 3 ? 7 : 0x107;
            drive.velocity = homeCycles < 3 ? 120 : 0;
        }
        if (!custom)
            return drive.respond(sent, reply);
        reply = frame(sent.id - 0x600 + 0x580, 8);
        reply.data[0] = download ? 0x60 : 0x4b;
        reply.data[1] = sent.data[1];
        reply.data[2] = sent.data[2];
        reply.data[3] = sent.data[3];
        for (unsigned i = 0; i < 4; ++i)
            reply.data[4 + i] = uint8_t(raw >> (8 * i));
        return true;
    }
    void tick() {
        now += TICK;
        if (wire.rxRead == wire.rxWrite)
            wire.rxRead = wire.rxWrite = 0;
        for (; served < wire.sentCount; ++served) {
            if (wire.pending[served])
                break;
            M::Frame reply;
            if (answer(wire.sent[served], reply))
                wire.push(reply, now, owner.controllerEpoch());
        }
        CHECK(app.service(now));
        CHECK(motion.service(now));
        console.service(now);
    }
    void acquire(L::ReadContext& into) {
        for (unsigned i = 0; into.state == M::ReadState::ACTIVE && i < 64; ++i) {
            L::PreparedRead work;
            CHECK(L::nextRead(into, now, work) && work.ready);
            CHECK(session.admitPrepared(work.transfer, now) == O::BusAdmission::ACCEPTED);
            tick();
            tick();
            C::SdoCompletion terminal;
            CHECK(session.settle(terminal) && L::advanceRead(into, terminal, now));
        }
        CHECK(into.state == M::ReadState::SUCCEEDED);
    }
    void acquiredIdentityAndState() {
        uint32_t operation = session.beginOperation(now + DEADLINE, now);
        CHECK(operation &&
              L::prepareIdentity(identityRead, live, operation, now, now + DEADLINE, reads()));
        acquire(identityRead);
        CHECK(L::getIdentity(identityRead, live, now, DEADLINE, identity));
        operation = session.beginOperation(now + DEADLINE, now);
        const uint8_t mask = uint8_t((1u << unsigned(L::StateBlock::MONITORS)) |
                                     (1u << unsigned(L::StateBlock::STATUS)) |
                                     (1u << unsigned(L::StateBlock::FEEDBACK)));
        CHECK(operation &&
              L::prepareState(state, live, operation, now, now + DEADLINE, reads(), mask));
        acquire(state);
    }
    std::string command(const char* line) {
        const size_t first = bytes.text.size();
        for (const char* p = line; *p; ++p)
            console.feed(uint8_t(*p), now);
        console.feed('\n', now);
        for (unsigned i = 0; i < 2000; ++i) {
            tick();
            if (console.drained() && !platform.stats().outputUsed)
                return bytes.text.substr(first);
        }
        CHECK(false);
        return std::string();
    }
    void finish() {
        for (unsigned i = 0; session.busy() && i < 1500; ++i)
            tick();
        CHECK(!session.busy());
        for (unsigned i = 0; i < 300; ++i)
            tick();
    }
    void armVelocity(bool reverse = false) {
        const uint32_t op = session.beginOperation(now + DEADLINE, now);
        CHECK(op && L::prepareDriverRead(driver, live, op, now, now + DEADLINE, reads(), L::DriverGroup::DRIVER));
        acquire(driver.read);
        acquiredIdentityAndState();
        CHECK(motion.setVelocityPrerequisites(state, identity, evidence(reverse), profile(),
                                              velocityOptions()));
        startFrame = wire.sentCount;
    }
    void armHome() {
        home = true;
        drive.mode = 6;
        drive.status = 7;
        drive.monitor = 0;
        uint32_t op = session.beginOperation(now + DEADLINE, now);
        C::SdoTransfer word;
        word.channel = live.channel;
        word.operation = word.request = op;
        word.step = 1;
        word.index = 0x6040;
        word.size = 2;
        word.direction = C::SdoDirection::DOWNLOAD;
        word.data[0] = 15;
        word.deadlineUs = now + DEADLINE;
        word.responseTimeoutUs = 1000;
        CHECK(op && session.admitPrepared(word, now) == O::BusAdmission::ACCEPTED);
        tick();
        tick();
        C::SdoCompletion terminal;
        CHECK(session.settle(terminal));
        for (unsigned i = 0; i < 2; ++i) {
            L::DriverContext& context = i ? driver : inputs;
            op = session.beginOperation(now + DEADLINE, now);
            CHECK(op && L::prepareDriverRead(context, live, op, now, now + DEADLINE, reads(),
                                             i ? L::DriverGroup::DRIVER
                                               : L::DriverGroup::IO_INPUT_CONFIGURATION));
            acquire(context.read);
        }
        acquiredIdentityAndState();
        L::HomeEvidence proof;
        proof.gate = L::HomeGate::MEASURED;
        proof.record = 361;
        proof.model = L::SettingsModel::CL86_C;
        proof.specimen = live;
        proof.method = L::HomingMethod::NEGATIVE_ORIGIN;
        proof.layout = L::StatusLayout::ZH86;
        proof.searchSpeedRpm = 120;
        proof.creepSpeedRpm = 60;
        proof.rampTimeMs = 100;
        proof.inputFunctions[0] = proof.wiredInputs = 1;
        proof.methodQualified = proof.parametersQualified = proof.inputsQualified =
            proof.referenceQualified = true;
        const L::VelocityFirmware fw = evidence().firmware;
        proof.firmware.deviceType = fw.deviceType;
        proof.firmware.hardwareVersion = fw.hardwareVersion;
        proof.firmware.softwareVersion = fw.softwareVersion;
        proof.firmware.vendorId = fw.vendorId;
        proof.firmware.productCode = fw.productCode;
        proof.firmware.revision = fw.revision;
        proof.firmware.modelCode = fw.modelCode;
        proof.firmware.firmwareCode = fw.firmwareCode;
        L::HomeOptions policy;
        policy.service = reads();
        policy.pollIntervalUs = 10000;
        policy.maxPolls = 10;
        policy.maximumAgeUs = DEADLINE;
        const M::InputWiring wiring[7] = {M::InputWiring::CONNECTED};
        CHECK(motion.setHomePrerequisites(state, identity, inputs, driver, proof,
                                           homeLimits.attach(policy, state, &inputs, wiring)));
        startFrame = wire.sentCount;
    }
};
void finiteVelocity() {
    scenario = "finite velocity console native payload and retained terminal";
    for (unsigned reverse = 0; reverse < 2; ++reverse) {
        ConsoleRig r;
        r.armVelocity(reverse != 0);
        contains(r.command(reverse ? "@51 velocity -120 rpm native 120 configured normal"
                                   : "@51 velocity 120 rpm native 120 configured normal"),
                 "\"ok\":true");
        const uint64_t prepared = r.session.velocityAction().startedUs;
        r.finish();
        const E::MotionResult result = r.motion.normalResult();
        CHECK(result.kind == E::MotionKind::VELOCITY && result.state == M::ActionState::SUCCEEDED);
        CHECK(result.execution == M::ActionExecution::ACKNOWLEDGED &&
              result.completion == M::ActionCompletion::OBSERVED);
        CHECK(!result.uncertain && result.rate.native == (reverse ? -120 : 120));
        CHECK(result.rate.rateBasis == M::NativeRateBasis::MOTOR_TURNS &&
              result.rate.rateTime == M::TimeUnit::MINUTE);
        CHECK(r.session.velocityAction().stopDueUs == prepared + 120000);
        CHECK(r.writes(0x60ff, reverse ? uint32_t(-120) : 120) == 1);
        CHECK(r.writes(0x6083, 100) == 1 && r.writes(0x6084, 200) == 1);
        CHECK(r.writes(0x6040, 6) == 1 && r.writes(0x6040, 7) == 1 && r.writes(0x6040, 15) == 1);
        CHECK(r.writes(0x6040, 0x010f) == 1 && !r.writes(0x6081, 0, false) &&
              !r.writes(0x2300, 0, false));
        for (unsigned i = r.startFrame; i < r.wire.sentCount; ++i) {
            const M::Frame& f = r.wire.sent[i];
            if (f.data[0] != 0x40) {
                CHECK(f.data[3] == 0);
                CHECK(f.data[0] == (indexOf(f) == 0x6040 ? 0x2b : 0x23));
            }
        }
        const unsigned sent = r.wire.sentCount;
        contains(r.command("@52 result 1"), "\"ok\":true");
        CHECK(r.wire.sentCount == sent);
        contains(r.command("@53 release 1"), "\"ok\":true");
        CHECK(!r.motion.retained());
    }
}
void enableFaultAdmission() {
    scenario = "word-seven speed reaches the application and holds only the named axis";
    ConsoleRig r;
    r.reportWordSevenSpeed = true;
    r.armVelocity();
    contains(r.command("@51 velocity 120 rpm native 120 configured normal"), "\"ok\":true");
    r.finish();
    CHECK(r.writes(0x6040, 7) == 1);
    CHECK(!r.writes(0x6040, 15) && !r.writes(0x6040, 0));
    CHECK(r.motion.normalResult().enableFault == L::EnableFaultSignal::WORD_SEVEN_SPEED);
    contains(r.bytes.text, "the drive may need a power cycle; verify with a short slow enable");
    contains(r.bytes.text, "\"guard_reason\":");
    contains(r.command("@52 release 1"), "\"ok\":true");
    const unsigned before = r.wire.sentCount;
    contains(r.command("@53 enable-fault 101 status"), "\"enable_fault\":1");
    contains(r.command("@54 enable-fault 102 ack"), "\"ok\":false");
    contains(r.command("@55 enable 101"), "the drive may need a power cycle");
    CHECK(!r.motion.requestVelocity(request(), L::StopKind::HALT, r.now, r.now + DEADLINE));
    CHECK(!r.motion.requestMove(M::MoveRequest(), r.now, r.now + DEADLINE));
    CHECK(!r.motion.requestHome(L::HomeRequest(), r.now, r.now + DEADLINE));
    CHECK(std::strcmp(L::enableFaultMessage(r.motion.enableFaultHold().signal()),
                      "the drive may need a power cycle; verify with a short slow enable") == 0);
    CHECK(r.motion.enableFaultHold().signal() == L::EnableFaultSignal::WORD_SEVEN_SPEED);
    contains(r.command("@56 enable-fault 101 ack"), "\"enable_fault\":0");
    CHECK(r.wire.sentCount == before && !r.motion.retained());
    CHECK(r.motion.enableFaultHold().signal() == L::EnableFaultSignal::NONE);
}
void lateVelocityFaultAdvisesAfterTerminal() {
    scenario = "late 603F pins the advisory to a terminated run even after application result release";
    for (unsigned release = 0; release < 2; ++release) {
        ConsoleRig r;
        r.drive.subdivision = 51200;
        r.armVelocity();
        L::VelocityEvidence e = evidence();
        e.gate = L::VelocityGate::ATTENDED_EXPERIMENT;
        e.startQualified = e.stopQualified = e.modeChangeQualified = false;
        e.rangeProbe = e.allowPulseLimitExperiment = true;
        e.maximumForwardRpm = 3300;
        L::VelocityProfile ramps = profile();
        ramps.rampUpTimeMs = ramps.rampDownTimeMs = 500;
        CHECK(r.motion.setVelocityPrerequisites(r.state, r.identity, e, ramps, r.velocityOptions()));
        CHECK(r.motion.requestVelocity(request(3300), L::StopKind::HALT, r.now, r.now + DEADLINE));
        for (unsigned i = 0; !r.session.velocityAction().runningObserved && i < 300; ++i)
            r.tick();
        CHECK(r.session.velocityAction().runningObserved);
        CHECK(r.session.cancelVelocity(r.now, M::VelocityInterruption::DRIVE_FAULT));
        r.finish();
        CHECK(r.motion.normalResult().enableFault == L::EnableFaultSignal::NONE);
        if (release)
            CHECK(r.motion.releaseNormal());
        r.drive.errorCode = 0xff05;
        const uint32_t op = r.session.beginOperation(r.now + DEADLINE, r.now);
        CHECK(op && L::prepareState(r.state, r.live, op, r.now, r.now + DEADLINE, reads(),
                                    uint8_t(1u << unsigned(L::StateBlock::ERRORS))));
        r.acquire(r.state);
        r.tick();
        CHECK(r.motion.enableFaultHold().signal() == L::EnableFaultSignal::OVER_LIMIT_FF05);
        if (!release)
            CHECK(r.motion.normalResult().enableFault == L::EnableFaultSignal::OVER_LIMIT_FF05);
        const unsigned quiet = r.wire.sentCount;
        contains(r.command("@61 enable-fault 101 ack"), "\"enable_fault\":0");
        contains(r.bytes.text, "\"type\":\"axis_fault\"");
        CHECK(r.wire.sentCount == quiet && r.motion.enableFaultHold().signal() == L::EnableFaultSignal::NONE);
    }
}
void enableFaultReboot() {
    scenario = "only a later boot-up of the affected node clears its hold, with no enable or clear";
    ConsoleRig r;
    r.reportWordSevenSpeed = true;
    r.armVelocity();
    contains(r.command("@51 velocity 120 rpm native 120 configured normal"), "\"ok\":true");
    r.finish();
    CHECK(r.motion.enableFaultHold().signal() == L::EnableFaultSignal::WORD_SEVEN_SPEED);
    const unsigned before = r.wire.sentCount;
    if (RIG_NODES == 2) {
        r.wire.push(frame(0x702, 1), r.now + TICK, r.owner.controllerEpoch());
        r.tick();
        CHECK(r.motion.enableFaultHold().signal() == L::EnableFaultSignal::WORD_SEVEN_SPEED);
    }
    M::Frame heartbeat = frame(0x701, 1);
    heartbeat.data[0] = 5;
    r.wire.push(heartbeat, r.now + TICK, r.owner.controllerEpoch());
    r.tick();
    CHECK(r.motion.enableFaultHold().signal() == L::EnableFaultSignal::WORD_SEVEN_SPEED);
    r.wire.push(frame(0x701, 1), r.now + TICK, r.owner.controllerEpoch());
    r.tick();
    CHECK(r.motion.enableFaultHold().signal() == L::EnableFaultSignal::NONE);
    CHECK(r.wire.sentCount == before);
}
void velocityRejectionAndLostReply() {
    scenario = "velocity preflight, stale source and unconfirmed write";
    for (unsigned item = 0; item < 4; ++item) {
        ConsoleRig r;
        r.armVelocity();
        if (item == 1)
            ++r.state.target.channel.binding.configurationGeneration;
        if (item == 2)
            r.now += DEADLINE + 1;
        const unsigned sent = r.wire.sentCount;
        if (item < 3) {
            contains(r.command(item == 0 ? "@61 velocity -120 rpm native 120 configured normal"
                                         : "@61 velocity 120 rpm native 120 configured normal"),
                     "\"ok\":false");
            CHECK(!r.motion.retained() && r.wire.sentCount == sent);
        } else {
            r.drive.muteIndex = 0x60ff;
            contains(r.command("@62 velocity 120 rpm native 120 configured normal"), "\"ok\":true");
            r.finish();
            const E::MotionResult result = r.motion.normalResult();
            CHECK(result.state == M::ActionState::FAILED && result.uncertain);
            CHECK(r.writes(0x60ff, 120) == 1 && !r.writes(0x6040, 15));
            const unsigned terminalSent = r.wire.sentCount;
            contains(r.command("@63 result 1"), "\"uncertain\":true");
            CHECK(r.wire.sentCount == terminalSent);
        }
    }
}
void typedReadRoutesKeepTheOrdinaryGate() {
    scenario = "native read groups outside DEC-1 keep the Q20 whole-plan gate";
    ConsoleRig r;
    const char* commands[] = {
        "@81 velocity read",
        "@82 home read",
        "@83 driver read position-target",
        "@84 driver read velocity-target",
        "@85 driver read homing",
        "@86 driver read persistence",
        "@87 driver read motion-parameters",
        "@88 driver read driver",
        "@89 driver read soft-limits",
        "@90 io read inputs",
        "@91 io read outputs",
        "@92 io read filters",
        "@93 io read command",
        "@94 control read",
        "@95 tuning current-holding read",
        "@96 tuning filter-position read",
        "@97 tuning loop-gains read",
        "@98 tuning eds-gains read",
        "@99 read state inputs",
        "@100 read state errors",
        "@101 read state history",
        "@102 read config",
        "@103 driver read halt-option"};
    const unsigned before = r.wire.sentCount;
    for (const char* command : commands) {
        contains(r.command(command), "Q20");
        CHECK(r.wire.sentCount == before && !r.motion.retained());
    }
}
void homing() {
    scenario = "homing method29 console route, source gates and terminal evidence";
    for (unsigned lost = 0; lost < 2; ++lost) {
        ConsoleRig r;
        r.armHome();
        const unsigned before = r.wire.sentCount;
        contains(r.command("@71 home 17 120 60 100 zero"), "\"ok\":false");
        CHECK(!r.motion.retained() && r.wire.sentCount == before);
        r.muteTrigger = lost != 0;
        contains(r.command("@72 home 29 120 60 100 zero"), "\"ok\":true");
        r.finish();
        const E::MotionResult result = r.motion.normalResult();
        CHECK(result.kind == E::MotionKind::HOME && result.rate.native == 120 &&
              result.creepRate.native == 60);
        CHECK(r.writes(0x6098, 29) == 1 && r.writes(0x6099, 120) == 1 && r.writes(0x6099, 60) == 1);
        CHECK(r.writes(0x609a, 100) == 1 && r.writes(0x607c, 0) == 1 && r.writes(0x6040, 31) == 1);
        CHECK(!r.writes(0x6040, 15) && !r.writes(0x2300, 0, false) && !r.writes(0x6060, 0, false));
        CHECK(r.axis.binding.configurationGeneration == 8 &&
              r.live.channel.binding.configurationGeneration == 8);
        if (lost) {
            CHECK(result.state == M::ActionState::FAILED && result.uncertain &&
                  result.completion == M::ActionCompletion::NOT_OBSERVED);
            // Prompt 55: the lost trigger's one cleanup abort 0x05040000, naming 6040:00; the trigger
            // itself is never repeated (one 0x001F above).
            CHECK(r.drive.clientAborts == 1 && r.drive.lastClientAbort.data[1] == 0x40 &&
                  r.drive.lastClientAbort.data[2] == 0x60 && r.drive.lastClientAbort.data[3] == 0 &&
                  r.drive.lastClientAbort.data[6] == 4 && r.drive.lastClientAbort.data[7] == 5);
        } else {
            CHECK(result.state == M::ActionState::SUCCEEDED && !result.uncertain &&
                  result.completion == M::ActionCompletion::OBSERVED);
            CHECK(r.session.homeAction().requiredInputObserved &&
                  r.session.homeAction().activity.present);
        }
        const unsigned sent = r.wire.sentCount;
        contains(r.command("@73 result 1"), lost ? "\"uncertain\":true" : "\"ok\":true");
        CHECK(r.wire.sentCount == sent);
    }
}
L::HomeRequest storageHomeRequest(const ConsoleRig& r) {
    L::HomeRequest q;
    q.method = L::HomingMethod::NEGATIVE_ORIGIN;
    q.searchSpeed = request(120).velocity;
    q.creepSpeed = request(60).velocity;
    q.searchSpeed.configurationGeneration = q.creepSpeed.configurationGeneration =
        r.axis.binding.configurationGeneration;
    q.rampTimeMs = 100;
    return q;
}
struct BoardInputs {
    bool permit = false;
    E::ApplicationIo io;
    BoardInputs(ConsoleRig& rig, bool brake) {
        E::ApplicationIoBoard b;
        b.logicalAxisId[0] = rig.live.channel.binding.logicalAxisId;
        b.inputs[1] = E::AppIoPin(10, 1);
        b.debounceUs[1] = 0;
        if (brake) {
            b.outputs[1] = E::AppIoPin(11, 1);
            b.brakeEngageUs[0] = b.brakeReleaseUs[0] = 100;
        }
        E::AppIoHooks h;
        h.context = this;
        h.valid = [](void*, int, bool) { return true; };
        h.configureInput = [](void*, int, bool) { return true; };
        h.read = [](void* p, int, bool& high) { high = static_cast<BoardInputs*>(p)->permit; return true; };
        h.write = [](void*, int, bool) { return true; };
        CHECK(io.begin(b, h, rig.now));
        io.sample(rig.now);
        rig.motion.setApplicationIo(&io);
        rig.wire.boardContext = &rig.motion;
        rig.wire.boardAllowsDownload = [](void* p, const C::SdoTransfer& t, uint64_t now) {
            return static_cast<E::ProbeMotion*>(p)->boardAllowsDownload(t, now);
        };
    }
};
void expiredStopPolicy(bool fittedBrake) {
    scenario = "a board deadline cannot renew an expired explicit stop policy";
    ConsoleRig r;
    BoardInputs inputs(r, fittedBrake);
    if (fittedBrake) {
        inputs.permit = true;
        inputs.io.sample(r.now);
        CHECK(inputs.io.releaseBrake(0, true, r.now));
        CHECK(inputs.io.output(E::AppOutput::BRAKE_0).active);
    }
    E::StopPolicy policy;
    policy.deadlineUs = r.now + 1;
    policy.options.observationIntervalUs = 10000;
    L::ReadContext empty;
    CHECK(r.motion.setStopPrerequisites(empty, policy));
    const unsigned sent = r.wire.sentCount;
    const auto result = r.motion.requestPolicyQuickStop(policy.deadlineUs, r.now + 1000000, 0);
    CHECK(!result && result.detail == int32_t(M::ActionError::TIME));
    CHECK(!r.motion.stopRetained(L::StopKind::QUICK_STOP) && r.wire.sentCount == sent);
    if (fittedBrake) {
        const auto brake = inputs.io.output(E::AppOutput::BRAKE_0);
        CHECK(brake.known && !brake.active && brake.changedUs == policy.deadlineUs);
    }
}
void boardSupervisedRun(bool home, bool lostTrigger) {
    scenario = home ? "home with a board permit and watchdog" : "finite velocity with a board permit and watchdog";
    ConsoleRig r;
    if (home) r.armHome();
    else r.armVelocity();
    BoardInputs inputs(r, false);
    E::CanRuntimeDetail::IngressState ingress;
    E::HeadlessJob job(ingress);
    E::CanRuntimeMotion worker(r.console, r.owner, ingress, job);
    auto admit = [&]() {
        return home ? r.motion.requestHome(storageHomeRequest(r), r.now, r.now + DEADLINE)
                    : r.motion.requestVelocity(request(), L::StopKind::HALT, r.now, r.now + DEADLINE);
    };
    CHECK(!admit() && !r.motion.retained() && r.wire.sentCount == r.startFrame);
    inputs.permit = true;
    inputs.io.sample(r.now);
    r.muteTrigger = lostTrigger;
    CHECK(admit());
    bool activeStopObligation = false;
    for (unsigned i = 0; i < 1500 && r.session.busy(); ++i) {
        r.tick();
        if ((r.session.velocityActive() && r.session.velocityNeedsStop()) ||
            (r.session.homeActive() && r.session.homeNeedsStop())) {
            CHECK(!worker.boardAxisBlocked());
            activeStopObligation = true;
        }
        if (!home && r.session.velocityAction().runningObserved) {
            inputs.permit = false;
            inputs.io.sample(r.now); // Opening the permit cannot obstruct the run's ordinary stop.
        }
    }
    CHECK(activeStopObligation && !r.session.busy());
    CHECK(worker.boardAxisBlocked() == lostTrigger);
    CHECK((r.motion.normalResult().state == M::ActionState::FAILED) == lostTrigger);
    if (!home) CHECK(r.writes(0x6040, 0x010f) == 1);
}
void boardVelocitySetup() {
    scenario = "permit lost during the velocity enable sequence";
    ConsoleRig r;
    r.armVelocity();
    BoardInputs inputs(r, false);
    inputs.permit = true;
    inputs.io.sample(r.now);
    CHECK(r.motion.requestVelocity(request(), L::StopKind::HALT, r.now, r.now + DEADLINE));
    for (unsigned i = 0; i < 300 && !r.writes(0x6040, 6); ++i) r.tick();
    CHECK(r.writes(0x6040, 6) == 1 && !r.writes(0x6040, 7));
    inputs.permit = false;
    inputs.io.sample(r.now);
    r.finish();
    CHECK(r.wire.preflightRefusals && !r.writes(0x6040, 7) && !r.writes(0x6040, 15));
    CHECK(r.motion.normalResult().state == M::ActionState::FAILED);

    ConsoleRig braked;
    braked.armVelocity();
    BoardInputs fitted(braked, true);
    fitted.permit = true;
    fitted.io.sample(braked.now);
    const auto refusal = braked.motion.requestVelocity(request(), L::StopKind::HALT, braked.now, braked.now + DEADLINE);
    CHECK(!refusal && std::strstr(refusal.msg, "cannot_sequence_fitted_brake"));
    CHECK(!braked.motion.retained() && braked.wire.sentCount == braked.startFrame);
}
void permitOpensBeforeHomingTrigger() {
    scenario = "permit lost after the final homing parameter";
    ConsoleRig r;
    r.armHome();
    BoardInputs inputs(r, false);
    inputs.permit = true;
    inputs.io.sample(r.now);
    CHECK(r.motion.requestHome(storageHomeRequest(r), r.now, r.now + DEADLINE));
    for (unsigned i = 0; i < 300 && !r.writes(0x607c, 0); ++i) r.tick();
    CHECK(r.writes(0x607c, 0) == 1 && !r.writes(0x6040, 31));
    inputs.permit = false;
    inputs.io.sample(r.now);
    r.finish();
    CHECK(r.wire.preflightRefusals && !r.writes(0x6040, 31));
    CHECK(r.motion.normalResult().state == M::ActionState::FAILED);
}
void sharedMotionStorage() {
    scenario = "home and velocity share storage only after successful cross-kind admission";
    ConsoleRig r;
    r.armHome();
    CHECK(r.motion.requestHome(storageHomeRequest(r), r.now, r.now + DEADLINE));
    r.finish();
    CHECK(r.session.homeAction().state == M::ActionState::SUCCEEDED);
    CHECK(r.session.velocityAction().state == M::ActionState::EMPTY);
    CHECK(L::getHomeReference(r.session.homeAction(), r.live, r.axis, r.now, DEADLINE, r.reference));
    Saved<M::AxisReference> published(r.reference);
    CHECK(r.motion.releaseNormal());
    CHECK(!r.session.busy() && r.served == r.wire.sentCount);
    CHECK(r.wire.reportRead == r.wire.reportWrite && r.wire.rxRead == r.wire.rxWrite);
    for (unsigned i = 0; i < r.wire.sentCount; ++i)
        CHECK(!r.wire.pending[i]);
    r.wire.sentCount = r.wire.reportRead = r.wire.reportWrite = r.served = r.stamped = 0;
    r.home = false;
    r.drive.mode = 3;
    r.drive.monitor = L::MONITOR_RELEASED;
    r.drive.status = 0;
    r.drive.velocity = 0; // Explicit synthetic released mode-3 report, not a library release.
    r.armVelocity();
    M::FiniteVelocityRequest velocity = request();
    velocity.velocity.configurationGeneration = r.axis.binding.configurationGeneration;
    Saved<L::HomeContext> home(r.session.homeAction());
    M::FiniteVelocityRequest invalid = velocity;
    invalid.durationUs = 0;
    CHECK(!r.motion.requestVelocity(invalid, L::StopKind::HALT, r.now, r.now + DEADLINE));
    home.unchanged(r.session.homeAction());
    CHECK(r.session.velocityAction().state == M::ActionState::EMPTY);
    CHECK(r.motion.requestVelocity(velocity, L::StopKind::HALT, r.now, r.now + DEADLINE));
    CHECK(r.session.homeAction().state == M::ActionState::EMPTY && !r.session.homeActive());
    published.unchanged(r.reference);
    r.finish();
    CHECK(r.session.velocityAction().state == M::ActionState::SUCCEEDED);
    CHECK(r.motion.releaseNormal());
    CHECK(!r.session.busy() && r.served == r.wire.sentCount);
    CHECK(r.wire.reportRead == r.wire.reportWrite && r.wire.rxRead == r.wire.rxWrite);
    for (unsigned i = 0; i < r.wire.sentCount; ++i)
        CHECK(!r.wire.pending[i]);
    r.wire.sentCount = r.wire.reportRead = r.wire.reportWrite = r.served = r.stamped = 0;

    r.triggered = false;
    r.homeCycles = 0;
    r.drive.monitor = 0;
    r.armHome();
    Saved<L::VelocityContext> oldVelocity(r.session.velocityAction());
    L::HomeRequest badHome = storageHomeRequest(r);
    badHome.method = static_cast<L::HomingMethod>(17);
    CHECK(!r.motion.requestHome(badHome, r.now, r.now + DEADLINE));
    oldVelocity.unchanged(r.session.velocityAction());
    CHECK(r.session.homeAction().state == M::ActionState::EMPTY);
    CHECK(r.motion.requestHome(storageHomeRequest(r), r.now, r.now + DEADLINE));
    CHECK(r.session.velocityAction().state == M::ActionState::EMPTY && !r.session.velocityActive());
    r.finish();
    CHECK(r.session.homeAction().state == M::ActionState::SUCCEEDED);
}
} // namespace
int main() {
    expiredStopPolicy(false);
    expiredStopPolicy(true);
    boardSupervisedRun(false, false);
    boardSupervisedRun(true, false);
    boardSupervisedRun(true, true);
    boardVelocitySetup();
    permitOpensBeforeHomingTrigger();
    finiteVelocity();
    enableFaultAdmission();
    enableFaultReboot();
    lateVelocityFaultAdvisesAfterTerminal();
    velocityRejectionAndLostReply();
    homing();
    typedReadRoutesKeepTheOrdinaryGate();
    sharedMotionStorage();
    std::printf("probe_motion_actions_test: %u checks passed\n", checks);
}
