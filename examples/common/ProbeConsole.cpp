// SPDX-License-Identifier: MIT
#include "ProbeConsole.h"
#include "CanRuntimeMotion.h"
#include "ProbeConsoleText.h"
#include <MotorControlCAN/Version.h>
#include <cstdio>
#include <cstring>
#include <limits>

namespace MotorControlCANExample {
namespace M = MotorControlCAN;
namespace O = MotorControlCANOwner;
namespace L = MotorControlCAN::LICHUAN_C;
namespace N = MotorControlCAN::CANOPEN;
namespace {
using E = ConsoleEffect;
using C = ConsoleCompletion;
// Only this prefix of commands[] is dispatched by index. Later rows use names.
enum LocalCommand {
    HELP,
    VERSION,
    PROFILE,
    CAPS,
    STATUS,
    HEALTH,
    STATS,
    DRV,
    RESULT,
    RELEASE,
    CANCEL,
    RECOVER,
    AXIS,
    PREPARE,
    CONFIG,
    WIRING,
    MEMORY
};
const ConsoleCommand commands[] = {
    {"help", "help [command]", "consoleCommands", "compiled inventory", E::CACHE, C::REPLY,
     "Show working commands or one command's grammar.", nullptr, 40},
    {"version", "version", "MotorControlCAN::VERSION", "compiled identity", E::CACHE, C::REPLY,
     "Show package and CAN console schema identity.", nullptr, 40},
    {"profile", "profile list", "compiled profile inventory", "lichuan_c only", E::CACHE, C::REPLY,
     "List compiled profiles without detecting hardware.", nullptr, 40},
    {"caps", "caps", "consoleCommands", "compiled inventory", E::CACHE, C::REPLY,
     "List implemented routes and exact remaining gates.", nullptr, 40},
    {"status", "status", "ProbeApp::selected/readContext; owner.resources", "cached evidence",
     E::CACHE, C::REPLY, "Inspect separate cached application and read facts.", nullptr, 40},
    {"health", "health [link|counts]", "ProbeApp::health", "selected binding", E::CACHE, C::REPLY,
     "Inspect cached health; link: reuse and presence; counts: evidence classes, aborts, resyncs.",
     nullptr, 40},
    {"stats", "stats [reset|times]", "CanBusOwner::stats/clearStats", "interface counters",
     E::HOST_CONFIGURATION, C::REPLY, "Inspect counters; reset clears totals only; times: last events.",
     nullptr, 40},
    {"drv", "drv [bus]", "CanBusOwner::resources; ProbePlatform::stats; board bus source", "cached resources",
     E::CACHE, C::REPLY, "Inspect pressure and interface state; bus: controller error counters, bus evidence.",
     nullptr, 40},
    {"result", "result [ID [timing]]", "ProbeConsole retained operation evidence", "retained operation", E::CACHE,
     C::REPLY, "Inspect without consuming the retained result.", nullptr, 40},
    {"release", "release ID", "tracked operation's public release", "delivered terminal",
     E::HOST_CONFIGURATION, C::REPLY, "Release result storage; never releases a motor.", nullptr,
     40},
    {"cancel", "cancel [ID]", "tracked operation's public cancel", "active cancellable operation", E::LOCAL_CANCEL,
     C::REPLY, "Withdraw local work and settle in-flight evidence; this is not motor stop.", nullptr, 40},
    {"recover", "recover", "CanBusOwner::recover", "explicit host recovery", E::HOST_RECOVERY,
     C::ASYNCHRONOUS, "Attempt bounded host recovery without device commands.", nullptr, 40},
    {"axis", "axis config [set FIELD VALUE [MAXIMUM]] | axis origin INTEGER",
     "ProbeApp::executeHostAxis", "offline workspace; origin needs witness", E::HOST_CONFIGURATION,
     C::REPLY, "Configure offline coordinates without drive traffic.", nullptr, 40},
    {"prepare",
     "prepare absolute|relative|angle VALUE UNIT FRAME [BASIS|PATH TIE] [ROUND [MAX_ERROR "
     "[RADIAN_ERROR]]]",
     "preparePosition via ProbeApp::executeHostAxis", "explicit scales and required reference",
     E::PURE, C::REPLY, "Preview exact checked targets; never executes motion.", nullptr, 40},
    {"config", "config | config show [AXIS [SECTION]] | config set AXIS FIELD VALUE | config save|load|defaults", "ProbeApp::hostInterfaceFacts/AxisSettingsStore", "application settings storage", E::HOST_CONFIGURATION, C::REPLY,
     "Inspect host facts or explicitly manage the startup axis table.", nullptr, 70},
    {"wiring", "wiring [di0..di6|do0..do2 unknown|unconnected|connected]",
     "ProbeApp::setWiring/wiring", "host declarations only", E::HOST_CONFIGURATION, C::REPLY,
     "Declare wiring use without changing terminal functions.", nullptr, 40},
    {"memory", "memory [task INDEX|node SLOT [blocks]]", "ESP heap, task stacks and per-node storage",
     "platform measurement source when attached", E::CACHE, C::REPLY,
     "Show byte counts and measured heap and task high-water marks.", nullptr, 40},
    {"useaddr", "useaddr NODE [SUBAXIS]", "ProbeDevice::selectAddress",
     "existing CANopen binding only", E::HOST_CONFIGURATION, C::REPLY,
     "Select an established endpoint without wire work.", nullptr, 41},
    {"host", "host SLOT", "ProbeDevice::selectSlot", "existing application slot",
     E::HOST_CONFIGURATION, C::REPLY,
     "Select an existing host binding; no controller or drive change.", nullptr, 41},
    {"probe", "probe [TIMEOUT_MS]", "ProbeApp::requestOrdinaryRead/checkProbe",
     "DEC-1 accepted; effects remain unknown", E::DEVICE_READ, C::ASYNCHRONOUS,
     "Explicit minimal 1000 upload; no identity sweep.", nullptr, 41},
    {"read", "read identity|config|state [BLOCK] [TIMEOUT_MS]",
     "ProbeApp::requestOrdinaryRead/typed getters", "DEC-1 whole-plan gate before admission",
     E::DEVICE_READ, C::ASYNCHRONOUS,
     "Read raw typed facts; config and unaccepted blocks are Q20-gated.", nullptr, 41},
    {"discover",
     "discover passive|probe|identity TIMEOUT_MS SLOT [SLOT] | discover inspect [ORDINAL]|cancel",
     "DiscoveryScan", "configured slots/current bitrate/finite budget", E::DEVICE_READ,
     C::ASYNCHRONOUS, "Explicit finite discovery; findings never select a model.", nullptr, 41},
    {"settings", "settings", "typed driver/I/O/control APIs", "per-row evidence", E::DEVICE_SETTING,
     C::ASYNCHRONOUS, "Inspect or request reviewed settings.",
     "No generic settings union; use the typed driver, io, control and tuning groups.", 41},
    {"communication", "communication heartbeat 1000 [TIMEOUT_MS]",
     "ProbeCommissioning/prepareCommunication",
     "exact external typed preparation and one-use service authority", E::DEVICE_SETTING,
     C::ASYNCHRONOUS,
     "Consume the exact externally reviewed heartbeat plan; no arbitrary interval or route change.",
     nullptr, 41},
    {"persistence",
     "persistence save parameters [TIMEOUT_MS] | persistence restore factory settings [without-backup] "
     "[TIMEOUT_MS]",
     "ProbeCommissioning::startPersistence/prepareSave/prepareFactoryRestore",
     "own fresh reads and default guards, or an armed reviewed plan", E::DEVICE_ACTION,
     C::ASYNCHRONOUS, "One explicit intent; ACK is not durability, restart or rollback.",
     nullptr, 41},
    {"rpdo",
     "rpdo {configure 1..4|target-map 2|shutdown-map 4} cobid=ID event=RAW fixture=R firmware=R procedure=R authorization=R "
     "[trial=R] | send 1..4 0006|000B | marker 2 -1|0|1 trial=R | inspect 2 trial=R | shutdown|shutdown10 4 trial=R released8050=R",
     "ProbeCommissioning::startRpdo/prepareRpdoConfiguration/sendRpdo/prepareRpdoControlword/"
     "sendTargetMarker/prepareRpdoTargetMarker/sendShutdownTrial/prepareRpdoShutdownTrial/"
     "CanBusOwner::admitRpdo/ProbeApp::requestRpdoInspection/prepareDriverRead",
     "Pre-operational map. Trials require released standstill, then Operational", E::DEVICE_SETTING,
     C::ASYNCHRONOUS,
     "TIMEOUT_MS last. Trials use event=1000. shutdown10 primes at 10 ms, sends 0006, reads status.",
     nullptr, 61},
    {"bitrate", "bitrate reopen 125000|250000|500000|1000000",
     "ConsoleBitrateSource/TwaiAdapter::selectRecoveryBitrate/CanBusOwner::recover",
     "no retained work; the drive's DIP SW6/SW7 already changed and power cycled", E::HOST_RECOVERY,
     C::ASYNCHRONOUS,
     "Reopen this host's controller at a new bitrate as a new transport epoch; rebind and re-read identity. "
     "Never a drive setting; 50 kbit/s is refused.",
     nullptr, 61},
    {"node-setting",
     "node-setting set NODE|restore VALUE released-state dip=RECORD:STATE route-back=RECORD [TIMEOUT_MS] | "
     "node-setting confirm before|requested [TIMEOUT_MS]",
     "ProbeCommissioning::startNodeSetting/prepareNodeSetting/prepareNodeSettingConfirmation",
     "fresh released state read, DIP record:state (0 all OFF) and route-back records; restore: recorded baseline",
     E::DEVICE_SETTING, C::ASYNCHRONOUS,
     "2203 baseline read, one 2203 write and its readback; ACK is not activation, activation and save stay "
     "unknown; confirm reads one exact candidate.",
     nullptr, 61},
    {"motion", "motion [write|verify]", "setSimpleSetup", "explicit host intent",
     E::HOST_CONFIGURATION, C::REPLY, "Inspect or choose native setup; verify writes differences.",
     nullptr, 42},
    {"move",
     "move {absolute|relative POS MOTION|angle POS PATH TIE MOTION|speed ID RPM [EDGE]|ramps ID UP_MS "
     "DOWN_MS [EDGE]|retarget ID [EDGE] absolute POS SPEED configured [OPTS]}",
     "ProbeMotion::requestMove/requestMoveReplacement/AxisSession",
     "actual axis; explicit ramps, firmware and reference evidence", E::DEVICE_ACTION,
     C::ASYNCHRONOUS, "POS=VALUE UNIT FRAME; MOTION=SPEED [RAMP] configured [OPTS] [deadline MS|none]. SPEED=RPM|speed VALUE "
                      "RATE FRAME. EDGE=immediate|buffered.",
     nullptr, 60},
    {"velocity",
     "velocity read | velocity VALUE RATE FRAME DURATION_MS [RAMP] configured normal|fast [round POLICY "
     "ERROR [approx ERROR]] | velocity change ID VALUE RATE FRAME configured [round POLICY ERROR [approx ERROR]]",
     "makeFiniteVelocity/ProbeMotion::requestVelocity/requestVelocityChange",
     "integer motor rpm; finite duration; native start/reverse/stop gates", E::DEVICE_ACTION,
     C::ASYNCHRONOUS, "Finite velocity; RAMP=accel VALUE ACCEL FRAME sets both ramps; native means the "
                      "configured rate dimension.",
     nullptr, 60},
    {"home", "home methods | home read | home check METHOD | home METHOD SPEED SPEED RAMP_MS zero [deadline MS|none]",
     "ProbeMotion::requestHome/prepareDriverRead/checkHomeInputs",
     "exact method, input, parameter and completion qualification", E::DEVICE_ACTION,
     C::ASYNCHRONOUS, "Inspect methods or request qualified zero-offset homing; SPEED=RPM|speed VALUE RATE "
                      "FRAME [round POLICY ERROR]; a ramp in acceleration form is refused.",
     nullptr, 60},
    {"limits", "limits status | limits guard on|off | limits travel on|off",
     "ProbeMotion::softLimitState/setLimitGuard/setTravelGuard", "selected live host axis",
     E::HOST_CONFIGURATION, C::REPLY, "Inspect drive and host limits, or set a host-only guard.", nullptr, 77},
    {"mode", "mode AXIS_ID 1|3|6", "ProbeMotion::requestModeSelect/prepareModeSelect",
     "named fresh not-enabled or power-up report", E::DEVICE_ACTION, C::ASYNCHRONOUS,
     "Select a documented mode with one 6060 write; never enables.", nullptr, 57},
    {"enable", "enable AXIS_ID", "ProbeMotion::requestEnable/prepareEnable",
     "named fresh report and identity, or explicit trial evidence", E::DEVICE_ACTION, C::ASYNCHRONOUS,
     "Regular measured mode 1 enable from the fresh report; never implied by motion or startup.", nullptr, 57},
    {"stop", "stop normal|fast | stop ID|all [normal|fast]", "ProbeMotion::requestStop/GroupStop",
     "explicit bounded stop policy", E::DEVICE_ACTION, C::ASYNCHRONOUS,
     "Request HALT or QUICK_STOP per axis; ID/all default fast, each result stays independent.", nullptr, 53},
    {"enable-fault", "enable-fault AXIS_ID status|ack", "ProbeMotion::enableFaultHold",
     "explicit attached axis", E::HOST_CONFIGURATION, C::REPLY,
     "Inspect or acknowledge the axis enable-fault hold without any drive traffic.", nullptr, 72},
    {"watchdog", "watchdog status|test|resume|high-z|freeze", "HardwareWatchdog::service/trial",
     "external supervisor, attended trial build for fault injection", E::HOST_CONFIGURATION, C::REPLY,
     "Inspect the fitted chip, wiring and latched STOP or run an attended fault trial.", nullptr, 69},
    {"board-io", "board-io input NAME | output NAME | relay on|off | brake 0|1 engage|release",
     "ApplicationIo", "application-declared pins and polarities", E::HOST_CONFIGURATION, C::REPLY,
     "Inspect MCU pins and stop timing, switch the motor relay or control a fitted brake.", nullptr, 69},
    {"stopline", "stopline status|stop|release", "StopLine::status/stop/release",
     "application-fitted wired stop line; release needs a healthy service and the pulse running",
     E::DEVICE_ACTION, C::REPLY,
     "Inspect, drop or explicitly raise the wired stop line. Release never enables, clears a fault or "
     "moves; a line trip starts a fast group stop. Not safety-rated.",
     nullptr, 62},
    {"motor-release", "motor-release AXIS_ID", "ProbeMotion::requestRelease/prepareRelease",
     "named fresh report; the measured release table", E::DEVICE_ACTION, C::ASYNCHRONOUS,
     "Free the shaft with the table's one word; not a stop, no standstill claim. release ID frees a result.",
     nullptr, 57},
    {"subdivision", "subdivision [INTEGER|options]", "typed driver settings",
     "model/firmware-specific scale", E::DEVICE_SETTING, C::ASYNCHRONOUS,
     "Inspect or request reviewed subdivision.",
     "Prompt 41 route; unresolved 2201 scope/range is not an arbitrary integer setter.", 41},
    {"driver",
     "driver read driver|soft-limits|motion-parameters|position-target|velocity-target|halt-option|homing|persistence | driver "
     "set RPM UP_MS DOWN_MS | driver limits 0|1",
     "prepareDriverRead/ProbeSettings::requestDriver/requestSoftLimits",
     "external fresh prerequisites; Q20 ordinary reads", E::DEVICE_SETTING, C::ASYNCHRONOUS,
     "Typed native groups; writes require an attached reviewed settings session.", nullptr, 41},
    {"io", "io read inputs|outputs|filters|command | io set POLARITY F0 F1 F2 F3 F4 F5 F6 | "
           "io stop-input DI 5|6 0|1 | io inputs | io wiring DI STATE | io snapshot | io di DI CODE | "
           "io polarity DI 0|1 | io restore | io sample configuration|state | io assign DI FUNCTION POLARITY | io do | io 60fe",
     "prepareDriverRead/ProbeSettings::requestIo/requestStopInput/requestInputEdit/requestInputRestore/"
     "ProbeMotion::inputFacts/setInputWiring",
     "full DI candidate; external fresh prerequisites; DO actions gated", E::DEVICE_SETTING,
     C::ASYNCHRONOUS, "Sample live I/O or assign a volatile DI with readback.", nullptr,
     41},
    {"control", "control read | control set 0|1|2",
     "prepareControlRead/ProbeSettings::requestControl",
     "external fresh model/encoder/state prerequisites", E::DEVICE_SETTING, C::ASYNCHRONOUS,
     "Read loop words or explicitly select reviewed 2500 only.", nullptr, 41},
    {"tuning", "tuning current-holding|filter-position|loop-gains|eds-gains read",
     "prepareTuningRead/getTuning", "Q20 acquisition; no reviewed tuning setter", E::DEVICE_SETTING,
     C::ASYNCHRONOUS,
     "Explicit typed read plan; ordinary unaccepted fields are rejected before work.", nullptr, 41},
    {"motion-profile", "motion-profile read|inspect|restore|forget",
     "ConfigurationRecord application storage",
     "recorded three-field snapshot; acquisition Q20-gated", E::DEVICE_SETTING, C::ASYNCHRONOUS,
     "Inspect or forget a host record; no save or factory restore.", nullptr, 41},
    {"monitor", "monitor INTERVAL_MS COUNT [TIMEOUT_MS] | monitor off",
     "ProbeDevice::monitor/nextMonitor", "finite STATUS samples; DEC-1; 1..16 samples",
     E::DEVICE_READ, C::ASYNCHRONOUS,
     "Explicit bounded sampling; output pressure delays new samples without renewing deadline.",
     nullptr, 41},
    {"debug", "debug [off|raw|decoded]", "ProbeDevice::diagnostic",
     "bounded owner copies; capture owns its drain", E::CACHE, C::REPLY,
     "Copy passive trace; never receives CAN or sends requests.", nullptr, 41},
    {"load", "load", "CanBusOwner::stats/resources",
     "cached bounded workload/resource measurements", E::CACHE, C::REPLY,
     "Inspect service load; does not generate device traffic.", nullptr, 41},
    {"capture-read", "capture-read", "DeviceEvidence::request",
     "externally supplied exact finite plan; DEC-1", E::DEVICE_READ, C::ASYNCHRONOUS,
     "Acquire a configured diagnostic read; no raw object access.", nullptr, 41},
    {"nmt", "nmt start|stop|preop|reset-node|reset-communication addressed|broadcast [TIMEOUT_MS]",
     "CanBusOwner::admitNmt/nmtResult/releaseNmt",
     "configured CANopen domain; explicit manager intent", E::DEVICE_ACTION, C::ASYNCHRONOUS,
     "Request network state; controller TX is not remote confirmation or motor stop.", nullptr, 41},
    {"pdo", "pdo SLOT | pdo apply map3-to-map2 [TIMEOUT_MS] | pdo apply timer 0|100 [TIMEOUT_MS]",
     "SdoClient::pdo; ProbeCommissioning::requestPdo",
     "cached evidence or exact externally reviewed TPDO1 plan", E::DEVICE_SETTING, C::ASYNCHRONOUS,
     "Inspect cached maps or explicitly apply the reviewed TPDO1 subset; samples stay unqualified.",
     nullptr, 41},
    {"heartbeat", "heartbeat", "SdoClient::node/heartbeatFreshness",
     "cached producer/receive evidence", E::CACHE, C::REPLY,
     "Inspect heartbeat without enabling/configuring it.", nullptr, 41},
    {"network", "network", "SdoClient::node/serviceEligibility",
     "cached exact state and independent serviceability", E::CACHE, C::REPLY,
     "Inspect CANopen network facts; no state promotion.", nullptr, 41},
    {"repair", "repair status|bus|bus-policy|queue|event|event-status|get|set|apply|transfer|reconcile|incident|controller|schedule [ARGS]",
     "NodeSupervisor/SupervisorRecovery", "worker-owned reference policy", E::HOST_CONFIGURATION, C::REPLY,
     "Inspect presence and evidence, stage node policy or request checked reconciliation.", nullptr, 74},
    {"sync", "sync arm|disarm|inspect|timing|latency|once | sync period MS COUNT | sync resolve EVIDENCE_ID",
     "ProbeSync/prepareSync/CanBusOwner::admitSync",
     "explicit exclusive producer arm; finite count; default 0x80 only", E::DEVICE_ACTION,
     C::ASYNCHRONOUS,
     "Send finite DLC-zero SYNC; local TX is never drive effect. Use result/cancel/release ID.",
     nullptr, 51},
    {"speed", "speed [VALUE [rpm] | VALUE RATE FRAME [round POLICY ERROR]]", "setSimpleSpeed",
     "explicit integer motor-rpm destination", E::HOST_CONFIGURATION, C::REPLY,
     "Inspect/set exact host speed intent and preview its rpm; no device write.", nullptr, 60},
    {"accel", "accel [VALUE [ms] | VALUE ACCEL FRAME [round POLICY ERROR]]",
     "setSimpleRamp/setSimpleAcceleration", "native ramp-up ms, or an acceleration each move converts",
     E::HOST_CONFIGURATION, C::REPLY,
     "Inspect/set host 6083 intent; zero remains unusable for motion.", nullptr, 60},
    {"decel", "decel [VALUE [ms]]", "setSimpleRamp", "native ramp-down milliseconds",
     E::HOST_CONFIGURATION, C::REPLY,
     "Inspect/set host ramp-down time; the acceleration form is refused (unmeasured).", nullptr, 42},
    {"stepsperturn", "stepsperturn POSITIVE_NUMBER",
     "ProbeMotion::configureCommandScale/configureAxis",
     "explicit stationary witness and live host axis", E::HOST_CONFIGURATION, C::REPLY,
     "Set assumed command increments per motor turn; never encoder geometry.", nullptr, 42},
    {"moveby", "moveby VALUE [steps|deg|turn|mm] [deadline MS|none]", "buildSimpleMove/ProbeMotion::requestMove",
     "explicit speed, ramps, scale and actual-position basis", E::DEVICE_ACTION, C::ASYNCHRONOUS,
     "Request relative host intent without boot defaults.", nullptr, 42},
    {"moveto", "moveto VALUE [steps|deg|turn|mm] [deadline MS|none]", "buildSimpleMove/ProbeMotion::requestMove",
     "explicit host origin, speed, ramps and scale", E::DEVICE_ACTION, C::ASYNCHRONOUS,
     "Request an absolute host target; axis origin is required.", nullptr, 42},
    {"alarm-clear", "alarm-clear", "ProbeMotion::requestAlarmClear",
     "fresh acquired state and native action gates", E::DEVICE_ACTION, C::ASYNCHRONOUS,
     "Explicit alarm clear, 6040 0x0080 then 0; success never re-enables motion.", nullptr, 42},
    {"position-clear", "position-clear", "ProbeMotion::requestPositionClear",
     "stationary state and native counter-clear gates", E::DEVICE_ACTION, C::ASYNCHRONOUS,
     "Clear device counter to zero; no save or host-origin shortcut.", nullptr, 42},
    {"motion stored", "motion stored", "no stored-only native setup policy",
     "stored-only lifecycle unavailable", E::HOST_CONFIGURATION, C::REPLY,
     "Use write or verify only with explicit intent.",
     "The native API only offers write-all or verify-and-update; stored-only is not implemented.",
     42},
    {"home qualification", "home qualification", "HomeEvidence/setHomePrerequisites",
     "exact measured native record", E::HOST_CONFIGURATION, C::REPLY,
     "No console-created qualification.",
     "Q04/Q11/Q14/Q21 require exact method, wiring and completion evidence; CLI cannot attest a "
     "measured record.",
     42},
    {"velocity qualification", "velocity qualification",
     "VelocityEvidence/setVelocityPrerequisites", "exact measured native record",
     E::HOST_CONFIGURATION, C::REPLY, "No console-created qualification.",
     "Native start/reverse/stop qualification requires exact firmware evidence supplied by the "
     "application.",
     42},
    {"reuse", "reuse | reuse none|marker|nomarker | reuse budget RESPONSE_US | reuse accept",
     "CanBusOwner::sdoReuse/setSdoReuse/reacceptReuse", "selected binding's SDO route",
     E::HOST_CONFIGURATION, C::REPLY,
     "Inspect or set route reuse and marker budgets (0 inherits); accept lets the owner read one marker.",
     nullptr, 55},
    {"timing", "timing [response|move-age|velocity-age|home-age|stop-age|arming-age|pdo-age|factor|margin VALUE]",
     "CanBusOwner::timing/setTiming", "selected binding", E::HOST_CONFIGURATION, C::REPLY,
     "Microseconds, factor in percent. An age accepts off.", nullptr, 73},
    {"txlifetime", "txlifetime [MICROSECONDS]", "CanBusOwner::txLifetimeUs/setTxLifetime",
     "interface-wide TX lifetime; 0 disables", E::HOST_CONFIGURATION, C::REPLY,
     "Inspect or set when an unreported frame counts as expired; nothing is resent.", nullptr,
     55},
    {"nodes", "nodes [slot SLOT|show NODE|health NODE|add NODE ROLE [VENDOR PRODUCT]|remove NODE|rebind NODE NEW|enable NODE on|off|role NODE ROLE|observe NODE PERIOD_MS STALE_MS]",
     "RuntimeNodeTable", "compiled CI-tested node slots", E::HOST_CONFIGURATION, C::REPLY,
     "Inspect and edit idle host bindings; controlled and monitor-only roles.", nullptr, 75},
    {"job", "job load [TARGET1 RPM1 TARGET2 RPM2 [HALT_DELAY_MS]] | job start|stop | job status [0|1] | job ack RUN STEP",
     "HeadlessJob", "runtime and explicitly configured axes", E::HOST_CONFIGURATION, C::REPLY,
     "Load an explicit two-axis demonstration, start, stop, acknowledge or inspect it.", nullptr, 68},
    {"startup", "startup start [continue|stop] | startup show [AXIS [wait|activity]] | startup identity AXIS | startup mismatch AXIS INDEX | startup ack AXIS | startup age AXIS auto|MS | startup end", "StartupChecks", "application configuration and controller", E::HOST_CONFIGURATION, C::REPLY,
     "Run read-only startup checks, inspect results, acknowledge a checked reboot, set an evidence-age cap, or end checked startup with released axes.", nullptr, 70},
    {"log", "log show [INDEX] | log clear|save | log reset-test software|task-watchdog", "ApplicationEventLog", "application RAM history", E::HOST_CONFIGURATION, C::REPLY,
     "Inspect or clear RAM events; explicitly copy only with release evidence.", nullptr, 70},
    {"record",
     "record load LINE | record show|use|drop|save|restore enable|absolute|relative|velocity",
     "ProbeMotion::loadRecord/showRecord/useRecord/dropRecord; RecordStore save/restore",
     "selected attached axis with record storage; whole-record validation", E::HOST_CONFIGURATION,
     C::REPLY,
     "Load, show, bind, forget, save or restore one measured record; never enables or moves.", nullptr,
     58}};
bool equal(const char* a, const char* b) {
    return !std::strcmp(a, b);
}
const char* reuseLabel(O::SdoReusePolicy policy) {
    switch (policy) {
    case O::SdoReusePolicy::NONE: return "NONE";
    case O::SdoReusePolicy::ACCEPTED_RISK_WITH_MARKER: return "ACCEPTED_RISK_WITH_MARKER";
    case O::SdoReusePolicy::ACCEPTED_RISK_WITHOUT_MARKER: return "ACCEPTED_RISK_WITHOUT_MARKER";
    }
    return "UNKNOWN";
}
// Prompt 55's own class letters, which keep every terminal within its record capacity: N
// NOT_REPEATABLE, R REPEATABLE_READ, W IDEMPOTENT_SETTING, M MOTION_LIKE.
const char* retryLabel(M::RetryClass value) {
    switch (value) {
    case M::RetryClass::NOT_REPEATABLE: return "N";
    case M::RetryClass::REPEATABLE_READ: return "R";
    case M::RetryClass::IDEMPOTENT_SETTING: return "W";
    case M::RetryClass::MOTION_LIKE: return "M";
    }
    return "?";
}
// Prompt 55's evidence classes (guide rule C3). Results carry the letter, within their capacity: A
// ANSWERED, E ANSWERED_WITH_ERROR, N NO_ANSWER, L LOCAL_END; traces and `health counts` spell them.
const char* evidenceLabel(O::EvidenceClass value) {
    switch (value) {
    case O::EvidenceClass::ANSWERED: return "ANSWERED";
    case O::EvidenceClass::ANSWERED_WITH_ERROR: return "ANSWERED_WITH_ERROR";
    case O::EvidenceClass::NO_ANSWER: return "NO_ANSWER";
    case O::EvidenceClass::LOCAL_END: return "LOCAL_END";
    }
    return "UNKNOWN";
}
const char* evidenceLetter(O::EvidenceClass value) {
    switch (value) {
    case O::EvidenceClass::ANSWERED: return "A";
    case O::EvidenceClass::ANSWERED_WITH_ERROR: return "E";
    case O::EvidenceClass::NO_ANSWER: return "N";
    case O::EvidenceClass::LOCAL_END: return "L";
    }
    return "?";
}
const char* busStateLabel(ConsoleBusState value) {
    switch (value) {
    case ConsoleBusState::UNKNOWN: return "UNKNOWN";
    case ConsoleBusState::ACTIVE: return "ACTIVE";
    case ConsoleBusState::WARNING: return "WARNING";
    case ConsoleBusState::PASSIVE: return "PASSIVE";
    case ConsoleBusState::BUS_OFF: return "BUS_OFF";
    }
    return "UNKNOWN";
}
const char* syncOutcomeLabel(N::SyncOutcome outcome) {
    switch (outcome) {
    case N::SyncOutcome::NONE: return "NONE";
    case N::SyncOutcome::LOCAL_TX: return "LOCAL_TX";
    case N::SyncOutcome::REFUSED: return "REFUSED";
    case N::SyncOutcome::BUS_OFF: return "BUS_OFF";
    case N::SyncOutcome::CANCELLED: return "CANCELLED";
    case N::SyncOutcome::MISSED_DEADLINE: return "MISSED_DEADLINE";
    case N::SyncOutcome::PRODUCER_CONFLICT: return "PRODUCER_CONFLICT";
    case N::SyncOutcome::INVALIDATED: return "INVALIDATED";
    case N::SyncOutcome::TRANSPORT_ERROR: return "TRANSPORT_ERROR";
    }
    return "UNKNOWN";
}
bool sameReadTarget(const L::ReadTarget& a, const L::ReadTarget& b) {
    return a.nodeGeneration == b.nodeGeneration &&
           M::sameBinding(a.channel.binding, b.channel.binding) &&
           a.channel.clientToServerId == b.channel.clientToServerId &&
           a.channel.serverToClientId == b.channel.serverToClientId;
}
void increment(uint32_t& value) {
    if (value != UINT32_MAX)
        ++value;
}
template <typename UInt> bool unsignedDecimal(const char* text, UInt& output) {
    if (!*text)
        return false;
    UInt candidate = 0;
    for (; *text; ++text) {
        if (*text < '0' || *text > '9' ||
            candidate > (std::numeric_limits<UInt>::max() - unsigned(*text - '0')) / 10)
            return false;
        candidate = candidate * 10 + unsigned(*text - '0');
    }
    output = candidate;
    return true;
}
// RECORD:STATE, a nonzero record and an unsigned state, as in dip=12:0.
bool recordAndState(const char* text, uint32_t& record, uint32_t& state) {
    char digits[11] = {};
    size_t length = 0;
    for (; text[length] && text[length] != ':'; ++length)
        if (length + 1 >= sizeof digits)
            return false;
    if (text[length] != ':')
        return false;
    std::memcpy(digits, text, length);
    uint32_t first = 0, second = 0;
    if (!unsignedDecimal(digits, first) || !first || !unsignedDecimal(text + length + 1, second))
        return false;
    record = first;
    state = second;
    return true;
}
bool decimal(const char* text, uint32_t& output) {
    uint32_t value = 0;
    if (!*text)
        return false;
    for (; *text; ++text) {
        if (*text < '0' || *text > '9' || value > (UINT32_MAX - unsigned(*text - '0')) / 10)
            return false;
        value = value * 10 + unsigned(*text - '0');
    }
    if (!value)
        return false;
    output = value;
    return true;
}
M::Status invalid() {
    return M::Status(M::Err::ILLEGAL_VALUE, 0, "invalid console input");
}
const char* boolean(bool value) {
    return value ? "true" : "false";
}
// Keep the timing formatter's wide variadic argument area out of dispatchDevice's ordinary
// acquisition path. This helper only inspects cached schedule/timing; it cannot admit work.
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#elif defined(_MSC_VER)
__declspec(noinline)
#endif
void appendSyncTiming(ConsoleText& text, bool json, const ProbeSync& sync) {
    const auto& timing = sync.timing();
    const auto& options = sync.context().options;
    text.add(json ? ",\"generation\":%lu,\"count\":%lu,\"terminals\":%lu,"
            "\"confirmed\":%lu,\"handoffs\":%lu,\"origin_us\":\"%llu\","
            "\"period_us\":\"%llu\",\"handoff_us\":[\"%llu\",\"%llu\",\"%llu\",\"%llu\"],"
            "\"delay_us\":[\"%llu\",\"%llu\"],\"invalid\":%s"
          : "generation=%lu count=%lu terminals=%lu confirmed=%lu handoffs=%lu "
            "origin_us=%llu period_us=%llu handoff_us=%llu,%llu,%llu,%llu "
            "delay_us=%llu,%llu invalid=%s",
             static_cast<unsigned long>(options.generation),
             static_cast<unsigned long>(options.count),
             static_cast<unsigned long>(timing.terminals),
             static_cast<unsigned long>(timing.confirmed),
             static_cast<unsigned long>(timing.handoffs),
             static_cast<unsigned long long>(options.originUs),
             static_cast<unsigned long long>(options.periodUs),
             static_cast<unsigned long long>(timing.firstHandoffUs),
             static_cast<unsigned long long>(timing.lastHandoffUs),
             static_cast<unsigned long long>(timing.minHandoffGapUs),
             static_cast<unsigned long long>(timing.maxHandoffGapUs),
             static_cast<unsigned long long>(timing.maxLatenessUs),
             static_cast<unsigned long long>(timing.maxReportDelayUs),
             boolean(timing.invalid));
}
// `sync latency`: the same cached schedule's slot report consumption, separate from
// `sync timing` because both together exceed one record. Inspection only.
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#elif defined(_MSC_VER)
__declspec(noinline)
#endif
void appendSyncLatency(ConsoleText& text, bool json, const ProbeSync& sync) {
    const auto& timing = sync.timing();
    const auto& options = sync.context().options;
    text.add(json ? ",\"generation\":%lu,\"period_us\":\"%llu\",\"handoffs\":%lu,"
                    "\"consume_us\":\"%llu\",\"age_us\":\"%llu\",\"consume_bins\":["
                  : "generation=%lu period_us=%llu handoffs=%lu consume_us=%llu age_us=%llu "
                    "consume_bins=",
             static_cast<unsigned long>(options.generation),
             static_cast<unsigned long long>(options.periodUs),
             static_cast<unsigned long>(timing.handoffs),
             static_cast<unsigned long long>(timing.maxConsumeDelayUs),
             static_cast<unsigned long long>(timing.maxSlotAgeUs));
    for (unsigned n = 0; n < ProbeSyncTiming::LATENCY_BINS; ++n)
        text.add(n ? ",%lu" : "%lu", static_cast<unsigned long>(timing.consumeDelayBins[n]));
    text.add(json ? "],\"age_bins\":[" : " age_bins=");
    for (unsigned n = 0; n < ProbeSyncTiming::LATENCY_BINS; ++n)
        text.add(n ? ",%lu" : "%lu", static_cast<unsigned long>(timing.slotAgeBins[n]));
    text.add(json ? "],\"invalid\":%s" : " invalid=%s", boolean(timing.invalid));
}

const char* effect(E value) {
    const char* labels[] = {"cache",         "pure",        "host_configuration", "local_cancel",
                            "host_recovery", "device_read", "device_setting",     "device_action"};
    return labels[static_cast<unsigned>(value)];
}
using Text = ConsoleText;
void findingFields(Text& text, bool json, const DiscoveryFinding& finding) {
    text.add(json ? ",\"address\":%lu,\"outcome_code\":%u,\"confidence\":%u,\"binding_current\":%s,"
                    "\"unresolved\":%s,\"suspected_duplicate\":%s,\"raw_identity\":["
                  : "address=%lu outcome=%u confidence=%u binding-current=%s unresolved=%s "
                    "suspected-duplicate=%s raw=[",
             static_cast<unsigned long>(finding.requested.target.channel.binding.endpoint.address),
             unsigned(finding.outcome), unsigned(finding.confidence),
             boolean(finding.bindingCurrent), boolean(finding.unresolved),
             boolean(finding.suspectedDuplicate));
    if (finding.read.kind == L::ReadKind::IDENTITY)
        for (unsigned n = 0; n < finding.read.count; ++n) {
            if (n)
                text.add(",");
            if (finding.read.values[n].valid)
                text.add(json ? "\"%lu\"" : "%lu",
                         static_cast<unsigned long>(finding.read.values[n].raw));
            else
                text.add("null");
        }
    text.add("]");
    text.readRefusal(json, finding.refusal);
}
bool unit(const char* text, M::PositionUnit& result) {
    const char* names[] = {"steps", "fullsteps", "counts", "turn", "deg", "rad", "mm"};
    for (unsigned n = 0; n < 7; ++n)
        if (equal(text, names[n])) {
            result = static_cast<M::PositionUnit>(n);
            return true;
        }
    return false;
}
bool axisCommand(const ConsoleLine& line, HostAxisCommand& request) {
    const size_t count = line.count;
    if (equal(line.token(0), "prepare")) {
        if (count < 5 || count > 10)
            return false;
        request.kind = HostAxisCommandKind::PREPARE;
        M::PositionRequest& p = request.position;
        if (equal(line.token(1), "relative"))
            p.relative = true;
        else if (equal(line.token(1), "angle"))
            p.wrapped = true;
        else if (!equal(line.token(1), "absolute"))
            return false;
        if (!M::parseExactNumber(line.token(2), p.value) || !unit(line.token(3), p.unit))
            return false;
        if (equal(line.token(4), "native"))
            p.frame = M::CoordinateFrame::NATIVE;
        else if (equal(line.token(4), "motor"))
            p.frame = M::CoordinateFrame::MOTOR;
        else if (equal(line.token(4), "load"))
            p.frame = M::CoordinateFrame::LOAD;
        else
            return false;
        size_t next = 5;
        if (p.relative) {
            const char* basis = line.token(next++);
            if (equal(basis, "actual"))
                p.basis = M::RelativeBasis::ACTUAL;
            else if (equal(basis, "commanded"))
                p.basis = M::RelativeBasis::COMMANDED;
            else if (equal(basis, "queued"))
                p.basis = M::RelativeBasis::QUEUED;
            else
                return false;
        }
        if (p.wrapped) {
            const char* path = line.token(next++);
            const char* tie = line.token(next++);
            if (equal(path, "positive"))
                p.path = M::AnglePath::POSITIVE;
            else if (equal(path, "negative"))
                p.path = M::AnglePath::NEGATIVE;
            else if (!equal(path, "shortest"))
                return false;
            if (equal(tie, "positive"))
                p.tie = M::HalfTurnTie::POSITIVE;
            else if (equal(tie, "negative"))
                p.tie = M::HalfTurnTie::NEGATIVE;
            else if (!equal(tie, "reject"))
                return false;
        }
        if (next < count) {
            const char* round = line.token(next++);
            if (equal(round, "exact"))
                p.rounding = M::Rounding::EXACT;
            else if (equal(round, "nearest"))
                p.rounding = M::Rounding::NEAREST;
            else if (equal(round, "zero"))
                p.rounding = M::Rounding::TOWARD_ZERO;
            else if (equal(round, "floor"))
                p.rounding = M::Rounding::FLOOR;
            else if (equal(round, "ceil"))
                p.rounding = M::Rounding::CEIL;
            else
                return false;
        }
        if (next < count && (!M::parseExactNumber(line.token(next++), p.maximumQuantizationError) ||
                             p.maximumQuantizationError.numerator < 0))
            return false;
        if (next < count) {
            M::Rational allowance;
            if (p.unit != M::PositionUnit::RADIANS ||
                !M::parseExactNumber(line.token(next++), allowance) || allowance.numerator <= 0 ||
                !M::rationalToDouble(allowance, p.maximumApproximationError))
                return false;
            p.approximate = true;
        }
        return next == count;
    }
    if (count == 2 && equal(line.token(1), "config"))
        return true;
    if (count == 3 && equal(line.token(1), "origin")) {
        request.kind = HostAxisCommandKind::ORIGIN;
        return M::parseExactNumber(line.token(2), request.value) && request.value.denominator == 1;
    }
    if ((count != 5 && count != 6) || !equal(line.token(1), "config") ||
        !equal(line.token(2), "set"))
        return false;
    const char* fields[] = {"command",       "gear",          "fullsteps",     "lead",
                            "encoder-scale", "encoder-id",    "encoder-basis", "encoder-polarity",
                            "polarity",      "native-limits", "soft-limits",   "relative-bases"};
    size_t field = 0;
    for (; field < sizeof fields / sizeof fields[0] && !equal(line.token(3), fields[field]);
         ++field) {
    }
    if (field == sizeof fields / sizeof fields[0])
        return false;
    request.kind = HostAxisCommandKind::CONFIGURE;
    request.field = static_cast<HostAxisField>(field);
    const bool limits = request.field == HostAxisField::NATIVE_LIMITS ||
                        request.field == HostAxisField::SOFT_LIMITS;
    if (equal(line.token(4), "none")) {
        request.clear = true;
        return count == 5 && (field <= 4 || request.field == HostAxisField::SOFT_LIMITS);
    }
    if (count != (limits ? 6 : 5))
        return false;
    if (request.field == HostAxisField::ENCODER_BASIS) {
        if (equal(line.token(4), "motor"))
            request.encoderBasis = M::EncoderBasis::MOTOR_TURN;
        else if (equal(line.token(4), "load"))
            request.encoderBasis = M::EncoderBasis::LOAD_TURN;
        else if (equal(line.token(4), "linear"))
            request.encoderBasis = M::EncoderBasis::MILLIMETRE;
        else
            return false;
        return true;
    }
    return M::parseExactNumber(line.token(4), request.value) &&
           (!limits || M::parseExactNumber(line.token(5), request.secondValue));
}
} // namespace

void ConsoleText::readRefusal(bool json, const ReadRefusal& refusal) {
    if (refusal.step)
        add(json ? ",\"admission\":\"%s\",\"step\":%u" : " admission=%s step=%u",
            readAdmissionName(refusal.reason), unsigned(refusal.step));
}

const ConsoleCommand* consoleCommands(size_t& count) noexcept {
    count = sizeof commands / sizeof commands[0];
    return commands;
}
M::Status parseConsoleLine(const char* bytes, size_t size, ConsoleLine& output) noexcept {
    if (!bytes || !size || size >= sizeof output.text)
        return invalid();
    ConsoleLine candidate;
    for (size_t n = 0; n < size; ++n) {
        const unsigned char c = static_cast<unsigned char>(bytes[n]);
        if ((c < 32 && c != '\t') || c > 126)
            return invalid();
        candidate.text[n] = static_cast<char>(c);
    }
    size_t next = 0;
    bool first = true;
    while (next < size) {
        while (next < size && (candidate.text[next] == ' ' || candidate.text[next] == '\t'))
            candidate.text[next++] = 0;
        if (next == size)
            break;
        const size_t begin = next;
        // `record load LINE`: the record line is one token, its single spaces kept for its CRC.
        if (candidate.count == 2 && !std::strcmp(candidate.text + candidate.offsets[0], "record") &&
            !std::strcmp(candidate.text + candidate.offsets[1], "load")) {
            candidate.offsets[candidate.count++] = static_cast<uint16_t>(begin);
            break;
        }
        while (next < size && candidate.text[next] != ' ' && candidate.text[next] != '\t')
            ++next;
        if (next < size)
            candidate.text[next++] = 0;
        if (first && candidate.text[begin] == '@') {
            if (!decimal(candidate.text + begin + 1, candidate.id))
                return invalid();
            candidate.json = true;
        } else {
            if (candidate.count == sizeof candidate.offsets / sizeof candidate.offsets[0])
                return invalid();
            candidate.offsets[candidate.count++] = static_cast<uint16_t>(begin);
        }
        first = false;
    }
    if (!candidate.count)
        return invalid();
    output = candidate;
    return M::Ok();
}
bool consoleJsonString(const char* text, char* output, size_t capacity) noexcept {
    if (!text || !output)
        return false;
    size_t size = 2, length = 0;
    for (; length < 512 && text[length]; ++length) {
        const unsigned char c = static_cast<unsigned char>(text[length]);
        if (c > 127)
            return false;
        size += c < 32 ? 6 : (c == '"' || c == '\\' ? 2 : 1);
    }
    if (length == 512 || size >= capacity)
        return false;
    const uintptr_t begin = reinterpret_cast<uintptr_t>(text),
                    destination = reinterpret_cast<uintptr_t>(output);
    if ((destination >= begin && destination - begin <= length) ||
        (begin > destination && begin - destination < size + 1))
        return false;
    size_t at = 0;
    output[at++] = '"';
    const char* hex = "0123456789abcdef";
    for (size_t n = 0; n < length; ++n) {
        const unsigned char c = static_cast<unsigned char>(text[n]);
        if (c < 32) {
            output[at++] = '\\';
            output[at++] = 'u';
            output[at++] = '0';
            output[at++] = '0';
            output[at++] = hex[c >> 4];
            output[at++] = hex[c & 15];
        } else {
            if (c == '"' || c == '\\')
                output[at++] = '\\';
            output[at++] = static_cast<char>(c);
        }
    }
    output[at++] = '"';
    output[at] = 0;
    return true;
}

ProbeConsole::ProbeConsole(ProbeApp& app, CanBusOwner& owner, ProbePlatform& platform) noexcept
    : app_(app), owner_(owner), platform_(platform) {}
ConsoleStats ProbeConsole::stats() const noexcept {
    ConsoleStats result = stats_;
    result.queued = ordinaryCount_ + controlCount_ + unsigned(groupReplyUsed_);
    for (bool used : stopReplyUsed_)
        result.queued += unsigned(used);
    return result;
}
bool ProbeConsole::drained() const noexcept {
    if ((runtime_ && runtime_->pendingConsole()) || used_ || discard_ || listing_.active || recordLine_.active || ordinaryCount_ || controlCount_ ||
        traceCount_ || groupReplyUsed_)
        return false;
    for (bool used : stopReplyUsed_)
        if (used)
            return false;
    for (const Operation& op : operations_)
        if (op.used && (!op.terminal || !op.delivered))
            return false;
    return true;
}
bool ProbeConsole::retainsOperation() const noexcept {
    for (const Operation& op : operations_)
        if (op.used)
            return true;
    return false;
}
unsigned ProbeConsole::motionSlot(const ProbeMotion* motion) const noexcept {
    for (unsigned slot = 0; slot < MOTION_CAPACITY; ++slot)
        if (motions_[slot].motion == motion && motion)
            return slot;
    return MOTION_CAPACITY;
}
ProbeMotion* ProbeConsole::motionForAxis(uint32_t id) const noexcept {
    for (const MotionAttachment& attachment : motions_)
        if (attachment.motion && attachment.motion->target().channel.binding.logicalAxisId == id)
            return attachment.motion;
    return nullptr;
}
ProbeMotion* ProbeConsole::selectedMotion() const noexcept {
    const auto* selected = app_.selected();
    ProbeMotion* motion = selected ? motionForAxis(selected->channel.binding.logicalAxisId) : nullptr;
    if (!selected) {
        for (const MotionAttachment& attachment : motions_)
            if (attachment.motion) {
                if (motion)
                    return nullptr;
                motion = attachment.motion;
            }
        return motion;
    }
    if (!motion)
        return nullptr;
    const auto& actual = motion->target();
    return M::sameBinding(actual.channel.binding, selected->channel.binding) &&
                   actual.nodeGeneration == selected->nodeGeneration &&
                   actual.channel.clientToServerId == selected->channel.clientToServerId &&
                   actual.channel.serverToClientId == selected->channel.serverToClientId ? motion : nullptr;
}
bool ProbeConsole::attachMotion(ProbeMotion& motion) noexcept {
    if (!motion.matches(app_, owner_) || !motion.target().channel.binding.logicalAxisId)
        return false;
    ProbeMotion* existing = motionForAxis(motion.target().channel.binding.logicalAxisId);
    if (existing)
        return existing == &motion;
    for (MotionAttachment& attachment : motions_)
        if (!attachment.motion) {
            motion.setApplicationIo(boardIo_);
            attachment.motion = &motion;
            attachment.intent = intent_;
            return true;
        }
    return false;
}
bool ProbeConsole::selectAxisServices(ProbeCommissioning* commissioning, DriveIo* io) noexcept {
    if (commissioning_ == commissioning && driveIo_ == io) return true;
    if (bool(commissioning) != bool(io) || (commissioning && !commissioning->usesOwner(owner_)) ||
        (io && !io->uses(app_, owner_)) || (commissioning_ && commissioning_->retained()) ||
        (settings_ && settings_->retained())) return false;
    for (const auto& op : operations_)
        if (op.used && (op.commissioning || op.settings || op.ioAssignment || op.ioSample)) return false;
    if (commissioning && pdoIdentifiers_ && !commissioning->attachPdoIdentifiers(*pdoIdentifiers_)) return false;
    if (driveIo_ && settings_ == driveIo_->settings()) settings_ = nullptr;
    commissioning_ = commissioning;
    attachRepairCommissioning();
    driveIo_ = io;
    return true;
}
bool ProbeConsole::forgetAxisServices(DriveIo& io) noexcept {
    return driveIo_ != &io || selectAxisServices(nullptr, nullptr);
}
SimpleMoveIntent& ProbeConsole::motionIntent() noexcept {
    const unsigned slot = motionSlot(selectedMotion());
    return slot < MOTION_CAPACITY ? motions_[slot].intent : intent_;
}
bool ProbeConsole::detachMotion(uint32_t axisId) noexcept {
    ProbeMotion* motion = motionForAxis(axisId);
    if (!motion || (runtime_ && runtime_->holdsMotion(*motion)))
        return false;
    if (groupStop_)
        for (size_t i = 0; i < groupStop_->memberCount(); ++i)
            if (groupStop_->member(i)->motion == motion) return false;
    for (const Operation& op : operations_) {
        if (op.used && op.attachment == motion)
            return false;
    }
    motions_[motionSlot(motion)] = MotionAttachment();
    return true;
}
bool ProbeConsole::detachMotion() noexcept {
    ProbeMotion* motion = selectedMotion();
    if (!motion) {
        for (const MotionAttachment& attachment : motions_)
            if (attachment.motion) {
                if (motion)
                    return false;
                motion = attachment.motion;
            }
    }
    return !motion || detachMotion(motion->target().channel.binding.logicalAxisId);
}
bool ProbeConsole::enqueue(const char* text, bool control, uint32_t request,
                           uint32_t terminal) noexcept {
    Record* records = control ? control_ : ordinary_;
    uint8_t& count = control ? controlCount_ : ordinaryCount_;
    const unsigned limit = control ? CONTROL_REPLIES : ORDINARY_REPLIES;
    const size_t size = std::strlen(text);
    if (!size || size >= RECORD_CAPACITY || text[size - 1] != '\n' || count == limit)
        return false;
    std::memcpy(records[count].text, text, size + 1);
    records[count].length = static_cast<uint16_t>(size);
    records[count].request = request;
    records[count].terminal = terminal;
    ++count;
    return true;
}
void ProbeConsole::error(uint32_t id, bool json, const char* command, const char* reason,
                         bool control, M::Err code, int32_t detail, const char* guard, uint64_t guardUs) noexcept {
    dispatchError_ = true;
    Text text;
    text.start(json, id, "reply", command);
    if (json) {
        text.add(",\"ok\":false,\"status\":\"%s\",\"detail\":%ld,\"error\":", M::errToString(code),
                 static_cast<long>(detail));
        text.string(reason);
    } else
        text.add("rejected (%s)", reason);
    if (guard)
        text.add(json ? ",\"%s\":%llu" : " %s=%llu", guard, static_cast<unsigned long long>(guardUs));
    text.end(json);
    if (!text.valid || !enqueue(text.bytes, control, id))
        increment(stats_.outputDropped);
}
bool ProbeConsole::requestInUse(uint32_t id) const noexcept {
    if (!id)
        return false;
    if (recordLine_.active && recordLine_.json && recordLine_.id == id)
        return true;
    for (const Operation& op : operations_)
        if (op.used && op.request == id)
            return true;
    for (unsigned n = 0; n < ordinaryCount_; ++n)
        if (ordinary_[n].request == id)
            return true;
    for (unsigned n = 0; n < controlCount_; ++n)
        if (control_[n].request == id)
            return true;
    for (unsigned n = 0; n < STOP_REPLY_CAPACITY; ++n)
        if (stopReplyUsed_[n] && stopReplies_[n].request == id)
            return true;
    if (groupReplyUsed_ && groupReply_.request == id)
        return true;
    return listing_.active && listing_.json && listing_.id == id;
}
ProbeConsole::Operation* ProbeConsole::operation(uint32_t id) noexcept {
    Operation* latest = nullptr;
    for (Operation& op : operations_) {
        if (op.used && op.id == id)
            return &op;
        if (op.used && (!latest || op.id > latest->id))
            latest = &op;
    }
    return id ? nullptr : latest;
}
bool ProbeConsole::trackRead(uint32_t requestId, bool json, uint32_t operationId) noexcept {
    const auto& read = app_.readContext();
    if (!operationId || operationId <= nextOperation_ || (json ? !requestId : requestId != 0) ||
        requestInUse(requestId) || read.state != M::ReadState::ACTIVE)
        return false;
    for (const Operation& op : operations_)
        if (op.used && !op.recovery && op.readOperation == read.operation)
            return false;
    Operation* available = nullptr;
    for (unsigned slot = 0; slot < OPERATION_CAPACITY; ++slot)
        if (!operations_[slot].used) {
            available = &operations_[slot];
            break;
        }
    if (!available || ordinaryCount_ == ORDINARY_REPLIES)
        return false;
    Text reply;
    reply.start(json, requestId, "reply", "read");
    reply.add(json ? ",\"ok\":true,\"status\":\"OK\",\"result\":\"accepted\",\"operation_id\":%lu"
                   : "accepted operation %lu",
              static_cast<unsigned long>(operationId));
    reply.end(json);
    if (!reply.valid || !enqueue(reply.bytes, false, requestId))
        return false;
    *available = Operation();
    available->used = true;
    available->json = json;
    available->request = requestId;
    available->id = operationId;
    available->readOperation = read.operation;
    nextOperation_ = operationId;
    return true;
}
void ProbeConsole::feed(uint8_t byte, uint64_t now) noexcept {
    if (now < lastUs_)
        return;
    lastUs_ = now;
    if (byte == '\r' || byte == '\n') {
        if (byte == '\n' && previousCr_) {
            previousCr_ = false;
            return;
        }
        previousCr_ = byte == '\r';
        if (!used_ && !discard_)
            return;
        increment(stats_.lines);
        ConsoleLine& parsed = parsed_;
        if (discard_ || !parseConsoleLine(line_, used_, parsed)) {
            uint32_t id = 0;
            char prefix[12] = {};
            size_t n = 0;
            if (line_[0] == '@') {
                while (n < 10 && n + 1 < used_ && line_[n + 1] >= '0' && line_[n + 1] <= '9') {
                    prefix[n] = line_[n + 1];
                    ++n;
                }
                if (n + 1 == used_ || line_[n + 1] == ' ' || line_[n + 1] == '\t')
                    decimal(prefix, id);
            }
            increment(stats_.invalid);
            error(id, id != 0, "input", "invalid_line");
        } else if (runtime_)
            runtime_->submitLine(parsed, line_, used_, now);
        else
            dispatch(parsed, now);
        used_ = 0;
        discard_ = false;
        line_[0] = 0;
        return;
    }
    previousCr_ = false;
    if (discard_)
        return;
    if ((byte < 32 && byte != '\t') || byte > 126 || used_ == LINE_CAPACITY - 1) {
        discard_ = true;
        return;
    }
    line_[used_++] = static_cast<char>(byte);
    line_[used_] = 0;
}
void ProbeConsole::listNext() noexcept {
    if (!listing_.active || ordinaryCount_ == ORDINARY_REPLIES)
        return;
    if (listing_.axis && listing_.next < 4) {
        const auto& c = listing_.configuration;
        Text text;
        text.start(listing_.json, listing_.id, "axis", "axis");
        const auto scale = [&](const char* name, const M::UnitScale& value) {
            text.add(listing_.json ? ",\"%s\":" : "%s=", name);
            if (value.source == M::ScaleSource::UNKNOWN)
                text.add("null");
            else
                text.add(listing_.json ? "[\"%lu\",\"%lu\",%u]" : "%lu/%lu(source=%u) ",
                         static_cast<unsigned long>(value.numerator),
                         static_cast<unsigned long>(value.denominator), unsigned(value.source));
        };
        if (listing_.next == 0) {
            if (listing_.json)
                text.add(",\"part\":\"geometry\"");
            scale("command_scale", c.units.commandStepsPerMotorTurn);
            scale("gear", c.units.motorTurnsPerLoadTurn);
            scale("fullsteps", c.units.fullStepsPerMotorTurn);
            scale("lead", c.units.millimetresPerLoadTurn);
        } else if (listing_.next == 1) {
            if (listing_.json)
                text.add(",\"part\":\"feedback\"");
            scale("encoder_scale", c.units.encoder.countsPerUnit);
            text.add(listing_.json ? ",\"encoder_id\":%lu,\"encoder_basis\":%u,\"encoder_"
                                     "polarity\":%d,\"polarity\":%d"
                                   : "encoder-id=%lu basis=%u polarity=%d command-polarity=%d",
                     static_cast<unsigned long>(c.units.encoder.sourceId),
                     unsigned(c.units.encoder.basis), int(c.units.encoder.polarity),
                     int(c.units.commandPolarity));
        } else if (listing_.next == 2) {
            text.add(listing_.json ? ",\"part\":\"limits\",\"native_minimum\":\"%lld\",\"native_"
                                     "maximum\":\"%lld\",\"relative_bases\":%u,\"soft_limits\":"
                                   : "native=[%lld,%lld] relative-bases=%u soft=",
                     static_cast<long long>(c.nativeMinimum),
                     static_cast<long long>(c.nativeMaximum), unsigned(c.supportedRelativeBases));
            if (c.softLimitsKnown)
                text.add(listing_.json ? "[\"%lld\",\"%lld\"]" : "[%lld,%lld]",
                         static_cast<long long>(c.softMinimum),
                         static_cast<long long>(c.softMaximum));
            else
                text.add("null");
        } else {
            text.add(
                listing_.json
                    ? ",\"part\":\"provenance\",\"offline\":true,\"configured\":%s,\"configuration_"
                      "generation\":%lu,\"reference_known\":%s,\"origin_native\":"
                    : "offline configured=%s generation=%lu reference=%s origin=",
                boolean(listing_.configured),
                static_cast<unsigned long>(c.binding.configurationGeneration),
                boolean(listing_.referenceKnown));
            if (c.originKnown)
                text.add(listing_.json ? "\"%lld\"" : "%lld",
                         static_cast<long long>(c.originNative));
            else
                text.add("null");
        }
        text.end(listing_.json);
        if (text.valid && enqueue(text.bytes, false, listing_.id))
            ++listing_.next;
        return;
    }
    size_t count = 0;
    consoleCommands(count);
    if (listing_.axis)
        listing_.next = count;
    while (listing_.next < count && !listing_.caps && commands[listing_.next].gate)
        ++listing_.next;
    Text text;
    if (listing_.next == count) {
        text.start(listing_.json, listing_.id, "reply",
                   listing_.axis   ? "axis"
                   : listing_.caps ? "caps"
                                   : "help");
        text.add(listing_.json ? ",\"ok\":true,\"status\":\"OK\",\"result\":\"complete\""
                               : "complete");
        if (listing_.caps && listing_.json) {
            M::DiscoveryCapabilities c;
            if (M::getDiscoveryCapabilities(M::DriveProfile::LICHUAN_C, c))
                text.add(",\"probe\":%s,\"identity\":%s,\"non_changing\":%s,\"can_match_exact_"
                         "model\":%s,"
                         "\"can_match_firmware\":%s,\"model_match\":null,\"firmware_match\":null,"
                         "\"endpoint_range\":[%lu,%lu],\"motor_kind\":null,"
                         "\"feedback\":null,\"hardware_qualified\":false",
                         boolean(c.probe), boolean(c.identity), boolean(c.nonChanging),
                         boolean(c.exactModel), boolean(c.firmware),
                         static_cast<unsigned long>(c.minimumAddress),
                         static_cast<unsigned long>(c.maximumAddress));
        }
        text.end(listing_.json);
        if (text.valid && enqueue(text.bytes, false, listing_.id))
            listing_.active = false;
        return;
    }
    const ConsoleCommand& row = commands[listing_.next];
    text.start(listing_.json, listing_.id, listing_.caps ? "capability" : "help", row.name);
    if (listing_.json) {
        text.add(",\"implemented\":%s,\"owner\":%u,\"effect\":\"%s\",\"completion\":\"%s\",\"%s\":",
                 boolean(!row.gate), unsigned(row.owner), effect(row.effect),
                 row.completion == C::REPLY ? "reply" : "asynchronous",
                 listing_.caps ? "reason" : "grammar");
        text.string(listing_.caps ? (row.gate ? row.gate : row.capability) : row.grammar);
    } else
        text.add("%s%s%s", listing_.caps ? (row.gate ? "gated: " : "implemented: ") : "",
                 listing_.caps ? row.name : row.grammar,
                 row.gate ? " (see caps JSON for reason)" : "");
    text.end(listing_.json);
    if (text.valid && enqueue(text.bytes, false, listing_.id))
        ++listing_.next;
    else if (!text.valid) {
        listing_.active = false;
        error(listing_.id, listing_.json, "help", "record_capacity");
    }
}
// End the clock before the RPDO. Reuse the reviewed one-use path, including its live NMT,
// configuration and node generation checks. A failed stage never schedules another SYNC.
bool ProbeConsole::submitClockedShutdown(Operation& op, uint64_t now) noexcept {
    const auto& result = sync_->context();
    const uint64_t end = result.options.originUs + 100000;
    const bool ready = result.state == N::SyncState::SUCCEEDED && result.transmittedCount == 10 &&
                       owner_.syncArmed() && !owner_.syncConflict() && now < end && now < clocked_.deadline;
    if (!owner_.disarmSync(now) || !ready || !commissioning_ ||
        commissioning_->shutdownPhase_ != ProbeCommissioning::ShutdownPhase::PRIMING ||
        commissioning_->shutdownGeneration_ != op.nativeOperation || !app_.nodeWorkAllowed(0) ||
        !app_.selected() || !sameReadTarget(commissioning_->target(), *app_.selected()) ||
        !sync_->release())
        return false;
    op.sync = false;
    commissioning_->shutdownPhase_ = ProbeCommissioning::ShutdownPhase::PRIMED;
    if (!commissioning_->sendShutdownTrial(clocked_.trial, clocked_.released, now, end, op.rpdoId)) {
        commissioning_->shutdownPhase_ = ProbeCommissioning::ShutdownPhase::FINISHED;
        return false;
    }
    op.rpdo = true;
    return true;
}

bool ProbeConsole::readClockedStatus(Operation& op, uint64_t now) noexcept {
    if (!commissioning_ || !commissioning_->shutdownTrial() || !app_.selected() ||
        !sameReadTarget(commissioning_->target(), *app_.selected()) ||
        !commissioning_->settingReservationCurrent() || !commissioning_->trialOperational(now) ||
        owner_.syncConflict() || owner_.syncArmed() || now >= clocked_.deadline ||
        !owner_.releaseRpdo(op.rpdoId))
        return false;
    op.rpdo = false;
    L::ReadOptions options;
    if (device_)
        options = device_->readOptions(L::ReadKind::STATE);
    const auto mask = uint8_t(1u << unsigned(L::StateBlock::STATUS));
    if (!app_.requestOrdinaryRead(L::ReadKind::STATE, now, clocked_.deadline, options, mask))
        return false;
    op.automatic = true;
    op.readOperation = app_.readContext().operation;
    return true;
}

void ProbeConsole::poll(uint64_t now) noexcept {
    for (Operation& op : operations_) {
        if (!op.used)
            continue;
        if (op.deliveryPending &&
            uint32_t(platform_.stats().outputWritten - op.deliveryEnd) < UINT32_C(0x80000000)) {
            op.delivered = true;
            op.deliveryPending = false;
        }
        if (op.groupStop) {
            groupStopTerminal(op);
            continue;
        }
        if (op.motion) {
            motionTerminal(op);
            continue;
        }
        if (!op.terminal) {
            Text body;
            bool succeeded = false, uncertain = false;
            const char* outcome = nullptr;
            const char* status = "INVALID_CONFIG";
            const char* message = nullptr; // The library Status's text; none for a console-made status.
            int32_t detail = 0;
            uint64_t completed = now;
            uint32_t abortCode = 0;
            bool abortKnown = false;
            bool readFacts = false, accepted = false, evidenceKnown = false;
            ReadRefusal refusal;
            O::EvidenceClass evidence = O::EvidenceClass::LOCAL_END;
            M::RetryClass retry = M::RetryClass::NOT_REPEATABLE;
            if (op.recovery) {
                const O::RecoveryCompletion* terminal = owner_.recoveryResult(op.recoveryId);
                if (!terminal)
                    continue;
                succeeded = terminal->outcome == O::RecoveryOutcome::RETIRED;
                outcome = succeeded                                          ? "RETIRED"
                          : terminal->outcome == O::RecoveryOutcome::TIMEOUT ? "TIMEOUT"
                                                                             : "FAILED";
                status = succeeded ? "OK" : "PROTOCOL_ERROR";
                detail = static_cast<int32_t>(terminal->outcome);
                completed = terminal->completedUs;
            } else if (op.sync) {
                if (!sync_ || !sync_->retained() ||
                    sync_->context().options.generation != op.nativeOperation) {
                    outcome = "INVALIDATED";
                    uncertain = true;
                } else {
                    if (sync_->active())
                        continue;
                    if (clocked_.operation == op.id) {
                        if (submitClockedShutdown(op, now))
                            continue;
                        outcome = "CLOCKED_SHUTDOWN_NOT_SUBMITTED";
                        uncertain = sync_->context().transmissionPossible;
                    } else {
                        const auto& result = sync_->context();
                        succeeded = result.state == N::SyncState::SUCCEEDED;
                        if (commissioning_ && commissioning_->shutdownTrial() &&
                            commissioning_->shutdownPhase_ == ProbeCommissioning::ShutdownPhase::PRIMING &&
                            commissioning_->shutdownGeneration_ == op.nativeOperation && succeeded)
                            commissioning_->shutdownPhase_ = ProbeCommissioning::ShutdownPhase::PRIMED;
                        outcome = syncOutcomeLabel(result.outcome);
                        status = succeeded ? "OK" : "INVALID_CONFIG";
                        detail = static_cast<int32_t>(result.outcome);
                        uncertain = result.transmissionPossible;
                        completed = result.lastNowUs;
                    }
                }
            } else if (op.settings) {
                if (!settings_ || !settings_->retained() ||
                    settings_->context().operation != op.nativeOperation) {
                    outcome = "INVALIDATED";
                    uncertain = true;
                } else {
                    const M::Status progress = settings_->service(now);
                    if (settings_->active())
                        continue;
                    const auto& result = settings_->context();
                    succeeded = result.state == L::SettingsState::SUCCEEDED;
                    outcome = succeeded ? "SETTINGS_READBACK_MATCHED" : "SETTINGS_FAILED";
                    status = M::errToString(result.status.code);
                    message = result.status.msg;
                    detail = result.confirmed;
                    uncertain = result.uncertain;
                    completed = result.servicedUs;
                    abortKnown = result.evidencePresent && result.evidence.abortValid;
                    abortCode = result.evidence.abortCode;
                    if (!progress && settings_->inputSnapshot().operation == op.nativeOperation) {
                        succeeded = false;
                        outcome = "INPUT_EDIT_NOT_CONFIRMED";
                        status = M::errToString(progress.code);
                        message = progress.msg;
                        detail = progress.detail;
                        uncertain = uncertain || result.effectsPossible;
                    }
                    if (op.ioAssignment && succeeded) {
                        const M::Status followed = driveIo_->finish(now);
                        if (!followed) {
                            succeeded = false;
                            outcome = "DI_READBACK_MATCHED_BINDING_UNRESOLVED";
                            status = M::errToString(followed.code);
                            message = followed.msg;
                        }
                    }
                }
            } else if (op.commissioning) {
                if (!commissioning_ || !commissioning_->retained() ||
                    commissioning_->heldOperation() != op.nativeOperation) {
                    outcome = "INVALIDATED";
                    uncertain = true;
                } else {
                    commissioning_->service(now);
                    // A readback that advanced the owner and the helper's session to the next configuration
                    // epoch moves a selection still on the epoch before by exactly that step, as ProbeMotion
                    // moves it after its own advance; otherwise no runtime lane or read matches the selection.
                    L::ReadTarget previous = commissioning_->target();
                    if (app_.selected() && previous.channel.binding.configurationGeneration) {
                        --previous.channel.binding.configurationGeneration;
                        app_.followSelectionConfiguration(previous, commissioning_->target());
                    }
                    if (commissioning_->active())
                        continue;
                    if (const auto* c = commissioning_->communication()) {
                        succeeded = c->state == L::CommunicationState::SUCCEEDED;
                        outcome = succeeded ? "READBACK_MATCHED" : "COMMUNICATION_FAILED";
                        status = M::errToString(c->status.code);
                        message = c->status.msg;
                        detail = static_cast<int32_t>(c->outcome);
                        uncertain = c->uncertain;
                        completed = c->servicedUs;
                    } else if (const auto* c = commissioning_->persistence()) {
                        succeeded = c->state == L::PersistenceState::ACKNOWLEDGED;
                        const bool unprepared = !commissioning_->preparationStatus().isOk();
                        outcome = succeeded     ? "ACKNOWLEDGED"
                                  : unprepared ? "PERSISTENCE_PREPARATION_FAILED"
                                               : "PERSISTENCE_FAILED";
                        status = M::errToString(unprepared ? commissioning_->preparationStatus().code
                                                           : c->status.code);
                        message = unprepared ? commissioning_->preparationStatus().msg : c->status.msg;
                        detail = static_cast<int32_t>(c->outcome);
                        uncertain = c->uncertain;
                        completed = c->servicedUs;
                    } else if (const auto* c = commissioning_->nodeSetting()) {
                        // The write's reply, or the last confirmation slot's. An acknowledgement and an equal
                        // readback on the old route are not activation; activation and save stay unknown.
                        const bool unprepared = !commissioning_->preparationStatus().isOk();
                        if (c->confirmationsUsed) {
                            const L::NodeSettingConfirmation& slot = c->confirmations[c->confirmationsUsed - 1];
                            succeeded = slot.answer == L::NodeSettingAnswer::ANSWERED;
                            outcome = !succeeded ? "NODE_NOT_ANSWERED"
                                      : slot.candidate == L::NodeSettingCandidate::BEFORE ? "NODE_ANSWERED_ON_BEFORE"
                                                                                         : "NODE_ANSWERED_ON_REQUESTED";
                            detail = succeeded ? int32_t(slot.raw) : static_cast<int32_t>(slot.outcome);
                            status = succeeded ? "OK" : "INVALID_CONFIG";
                            message = succeeded ? nullptr : "node-setting confirmation failed";
                            completed = c->servicedUs;
                        } else {
                            succeeded = c->state == L::NodeSettingState::STORED;
                            outcome = succeeded    ? "NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN"
                                      : unprepared ? "NODE_SETTING_PREPARATION_FAILED"
                                                   : "NODE_SETTING_FAILED";
                            detail = c->readbackKnown ? int32_t(c->readbackRaw) : static_cast<int32_t>(c->outcome);
                            status = M::errToString(unprepared ? commissioning_->preparationStatus().code : c->status.code);
                            message = unprepared ? commissioning_->preparationStatus().msg : c->status.msg;
                            completed = c->servicedUs;
                        }
                        uncertain = c->uncertain;
                    } else if (const auto* c = commissioning_->rpdo()) {
                        // Stored on the old route by readback; nothing saved, no frame sent yet. A live COB-ID
                        // read or the check after it can end the setting before its first write (S25).
                        const bool unprepared = !commissioning_->preparationStatus().isOk();
                        succeeded = c->state == L::PdoConfigurationState::SUCCEEDED;
                        outcome = succeeded    ? "RPDO_READBACK_MATCHED"
                                  : unprepared ? "RPDO_PREPARATION_FAILED"
                                               : "RPDO_CONFIGURATION_FAILED";
                        status = M::errToString(unprepared ? commissioning_->preparationStatus().code : c->status.code);
                        message = unprepared ? commissioning_->preparationStatus().msg : c->status.msg;
                        detail = c->acknowledgedMask;
                        uncertain = c->uncertain;
                        completed = c->servicedUs;
                    } else if (const auto* c = commissioning_->pdo()) {
                        succeeded = c->state == L::PdoConfigurationState::SUCCEEDED;
                        outcome = succeeded ? "PDO_READBACK_MATCHED" : "PDO_CONFIGURATION_FAILED";
                        status = M::errToString(c->status.code);
                        message = c->status.msg;
                        detail = c->acknowledgedMask;
                        uncertain = c->uncertain;
                        completed = c->servicedUs;
                    }
                    // A failed prerequisite clears the unused write context, including its timestamp.
                    // This is the service turn that observed preparation end.
                    if (!commissioning_->preparationStatus())
                        completed = now;
                    const auto* terminal = commissioning_->lastCompletion();
                    abortKnown = terminal && terminal->abortValid;
                    abortCode = abortKnown ? terminal->abortCode : 0;
                }
            } else if (op.rpdo) {
                const O::RpdoTerminal* terminal = owner_.rpdoResult(op.rpdoId);
                if (!terminal)
                    continue;
                // A transmission is controller evidence only, never drive acceptance or a state change.
                succeeded = terminal->outcome == O::RpdoOutcome::LOCAL_TX;
                if (commissioning_ && commissioning_->shutdownTrial() &&
                    commissioning_->shutdownPhase_ == ProbeCommissioning::ShutdownPhase::SUBMITTED &&
                    commissioning_->shutdownGeneration_ == terminal->id.generation && succeeded &&
                    terminal->transmissionConfirmed && clocked_.operation != op.id)
                    commissioning_->shutdownPhase_ = ProbeCommissioning::ShutdownPhase::SENT;
                const char* labels[] = {"LOCAL_TX_NOT_DRIVE_ACCEPTANCE", "REFUSED", "TRANSPORT_ERROR",
                                        "MISSED_DEADLINE", "INVALIDATED", "CANCELLED"};
                const unsigned index = static_cast<unsigned>(terminal->outcome);
                outcome = index < sizeof labels / sizeof labels[0] ? labels[index] : "UNKNOWN_RPDO_OUTCOME";
                status = succeeded ? "OK" : "PROTOCOL_ERROR";
                detail = static_cast<int32_t>(terminal->outcome);
                uncertain = terminal->transmissionPossible && !terminal->transmissionConfirmed;
                completed = terminal->completedUs;
                if (clocked_.operation == op.id && succeeded) {
                    if (terminal->transmissionConfirmed && readClockedStatus(op, now))
                        continue;
                    succeeded = false;
                    uncertain = true;
                    status = "INVALID_CONFIG";
                    outcome = "SHUTDOWN_STATUS_UNAVAILABLE";
                }
            } else if (op.nmtId.owner) {
                const auto* terminal = owner_.nmtResult(op.nmtId);
                if (!terminal)
                    continue;
                succeeded = terminal->transmissionConfirmed;
                uncertain = terminal->transmissionPossible;
                const char* labels[] = {"TRANSMITTED",    "QUEUE_REJECTED", "TIMEOUT",
                                        "CANCELLED",      "BUS_OFF",        "INVALIDATED",
                                        "TRANSPORT_ERROR"};
                const unsigned index = static_cast<unsigned>(terminal->outcome);
                outcome = index < sizeof labels / sizeof labels[0] ? labels[index]
                                                                   : "UNKNOWN_NMT_OUTCOME";
                status = succeeded ? "OK" : "PROTOCOL_ERROR";
                detail = static_cast<int32_t>(terminal->outcome);
                completed = terminal->completedUs;
            } else if (op.discovery) {
                if (!device_ || device_->discoveryOperation() != op.nativeOperation ||
                    (!device_->discovery().active() && !device_->discovery().complete())) {
                    outcome = "INVALIDATED";
                    uncertain = true;
                } else {
                    if (!device_->discovery().complete())
                        continue;
                    const auto& summary = device_->discovery().summary();
                    if (op.valueCursor < summary.targets) {
                        if (ordinaryCount_ < ORDINARY_REPLIES) {
                            const auto* finding = device_->discovery().result(op.valueCursor);
                            Text record;
                            record.start(op.json, op.request, "finding", op.command);
                            record.add(op.json ? ",\"operation_id\":%lu,\"ordinal\":%u"
                                               : "operation=%lu ordinal=%u ",
                                       static_cast<unsigned long>(op.id), unsigned(op.valueCursor));
                            if (finding)
                                findingFields(record, op.json, *finding);
                            record.end(op.json);
                            if (record.valid && enqueue(record.bytes, false, op.request))
                                ++op.valueCursor;
                        }
                        continue;
                    }
                    succeeded = !summary.cancelled && !summary.interfaceChanged;
                    outcome = "DISCOVERY_FINISHED";
                    status = "OK";
                    detail = summary.unresolvedSlots;
                }
            } else {
                if (op.monitor && device_ && device_->monitoring() &&
                    app_.readContext().state == M::ReadState::EMPTY)
                    continue;
                if (op.monitor && device_ &&
                    app_.readContext().operation == device_->monitorOperation() &&
                    app_.readContext().operation != op.readOperation &&
                    app_.readContext().state != M::ReadState::EMPTY) {
                    op.readOperation = app_.readContext().operation;
                    op.valueCursor = 0;
                }
                if (op.automatic && app_.readContext().operation == op.readOperation &&
                    app_.pendingRequest().owner)
                    app_.advanceRead(now);
                const auto& read = app_.readContext();
                if (read.operation == op.readOperation && read.state == M::ReadState::ACTIVE)
                    continue;
                if (read.operation != op.readOperation || read.state == M::ReadState::EMPTY) {
                    if (op.monitor && device_ && device_->monitoring())
                        device_->stopMonitor(now);
                    outcome = "INVALIDATED";
                    uncertain = true;
                } else {
                    if (read.state == M::ReadState::SUCCEEDED &&
                        (read.kind == L::ReadKind::IO_INPUT_CONFIGURATION ||
                         read.kind == L::ReadKind::DRIVER_SOFT_LIMITS)) {
                        if (ProbeMotion* axis = selectedMotion())
                            axis->retainLimitRead(now, 1000000);
                    }
                    if ((op.automatic || op.capture) && !readValues(op, now))
                        continue;
                    if (op.monitor && device_ && device_->nextMonitor(now))
                        continue;
                    succeeded = read.state == M::ReadState::SUCCEEDED;
                    const char* labels[] = {"NONE",
                                            "SUCCESS",
                                            "REPLY_ERROR",
                                            "PROTOCOL_REJECTED",
                                            "TRANSPORT_ERROR",
                                            "CANCELLED",
                                            "DEADLINE",
                                            "INVALIDATED",
                                            "SERVICE_TIMEOUT"};
                    const unsigned index = static_cast<unsigned>(read.outcome);
                    outcome = index < sizeof labels / sizeof labels[0] ? labels[index] : "unknown";
                    status = M::errToString(read.status.code);
                    message = read.status.msg;
                    if (succeeded && op.ioSample && !driveIo_->capture(op.readOperation)) {
                        succeeded = false;
                        outcome = "DI_SAMPLE_TARGET_CHANGED";
                        status = "INVALID_CONFIG";
                        message = nullptr;
                    }
                    detail = read.status.detail;
                    uncertain = read.uncertain;
                    completed = read.servicedUs;
                    readFacts = true;
                    retry = read.retryClass;
                    // A refused field has no owner terminal. The last response belongs to a prior step.
                    if (!app_.readRefusal(refusal)) {
                        abortKnown = read.evidencePresent && read.evidence.abortValid;
                        abortCode = read.evidence.abortCode;
                        accepted = read.evidencePresent && read.evidence.acceptedCorrelation;
                        evidenceKnown = app_.readEvidence(evidence);
                    }
                }
            }
            // The final read describes status only. An unsuccessful read cannot rule out the write.
            if (clocked_.operation == op.id && op.automatic) {
                uncertain = uncertain || !succeeded;
                retry = M::RetryClass::NOT_REPEATABLE;
            }
            if (op.monitor && device_ && !device_->monitoring() &&
                device_->monitorOutcome() != M::ReadOutcome::NONE) {
                const auto result = device_->monitorOutcome();
                succeeded = result == M::ReadOutcome::SUCCESS;
                outcome = succeeded                             ? "SUCCESS"
                          : result == M::ReadOutcome::CANCELLED ? "CANCELLED"
                          : result == M::ReadOutcome::DEADLINE  ? "DEADLINE"
                                                                : "MONITOR_FAILED";
                status = succeeded ? "OK" : "PROTOCOL_ERROR";
                message = nullptr;
                detail = device_->monitorSamples();
            }
            body.add(",\"ok\":%s,\"status\":\"%s\",\"detail\":%ld,\"outcome\":\"%s\",\"uncertain\":"
                     "%s,\"command_"
                     "id\":%lu,\"operation_id\":%lu,\"completed_us\":\"%llu\",\"abort_code\":",
                     boolean(succeeded), status, static_cast<long>(detail), outcome,
                     boolean(uncertain), static_cast<unsigned long>(op.request),
                     static_cast<unsigned long>(op.id), static_cast<unsigned long long>(completed));
            if (abortKnown)
                body.add("%lu", static_cast<unsigned long>(abortCode));
            else
                body.add("null");
            if (clocked_.operation == op.id && op.automatic)
                body.add(",\"shutdown_local_tx\":true");
            body.readRefusal(true, refusal);
            if (readFacts && !op.capture) {
                // Prompt 55: the class an application's repeat policy may use (the library never
                // repeats), the binding's reuse policy when this terminal was recorded, and whether
                // the reply's correlation rests on an accepted reopening. A capture's terminal keeps
                // its acquisition fields instead, within the record capacity; its retained record
                // holds every owner terminal with these facts.
                O::SdoReusePolicy policy = O::SdoReusePolicy::ACCEPTED_RISK_WITH_MARKER;
                O::SdoReuse reuse;
                const bool policyKnown = owner_.sdoReuse(app_.readContext().target.channel.binding, reuse);
                if (policyKnown)
                    policy = reuse.policy;
                // JSON fields in either mode, as the rest of the body: `result ID` copies the body into a
                // lookup of either mode (backlog S53: human fields here made a JSON lookup unparsable).
                body.add(",\"retry_class\":\"%s\",\"reuse_policy\":", retryLabel(retry));
                body.add(policyKnown ? "\"%s\"" : "null", reuseLabel(policy));
                body.add(",\"accepted_correlation\":%s", boolean(accepted));
                // The evidence class of the owner terminal that ended the read (guide rule C3).
                body.add(evidenceKnown ? ",\"evidence\":\"%s\"" : ",\"evidence\":null", evidenceLetter(evidence));
            }
            if (op.sync && sync_ && sync_->retained() &&
                sync_->context().options.generation == op.nativeOperation) {
                const auto& result = sync_->context();
                body.add(",\"local_tx_count\":%lu,\"requested_count\":%lu,"
                         "\"transmission_possible\":%s,\"drive_effect_known\":false",
                         static_cast<unsigned long>(result.transmittedCount),
                         static_cast<unsigned long>(result.options.count),
                         boolean(result.transmissionPossible));
            }
            if (op.discovery && device_ && device_->discovery().complete() &&
                device_->discoveryOperation() == op.nativeOperation) {
                const auto& summary = device_->discovery().summary();
                body.add(",\"cancelled\":%s,\"interface_changed\":%s,\"deadline_exhausted\":%s",
                         boolean(summary.cancelled), boolean(summary.interfaceChanged),
                         boolean(summary.deadlineExpired));
            }
            if (op.settings && settings_ && settings_->retained() &&
                settings_->context().operation == op.nativeOperation) {
                const auto& settings = settings_->context();
                body.add(",\"confirmed_mask\":%u,\"changed_mask\":%u,\"effects_possible\":%s,"
                         "\"native_outcome_code\":%u,\"status_detail\":%ld,\"retry_class\":\"%s\"",
                         unsigned(settings.confirmed), unsigned(settings.changed),
                         boolean(settings.effectsPossible), unsigned(settings.outcome),
                         static_cast<long>(settings.status.detail), retryLabel(settings.retryClass));
            }
            if (op.commissioning && commissioning_ && commissioning_->retained() &&
                commissioning_->heldOperation() == op.nativeOperation) {
                if (const auto* c = commissioning_->communication())
                    body.add(",\"write_acknowledged\":%s,\"readback_matched\":%s,\"restart\":null,"
                             "\"persistent\":null,\"native_outcome_code\":%u,\"status_detail\":%ld,"
                             "\"retry_class\":\"%s\"",
                             boolean(c->writeAcknowledged), boolean(c->readbackMatched),
                             unsigned(c->outcome), static_cast<long>(c->status.detail), retryLabel(c->retryClass));
                else if (const auto* c = commissioning_->persistence()) {
                    body.add(",\"execution_code\":%u,\"attempts\":%u,\"durability_known\":false,"
                             "\"restart\":null,\"native_outcome_code\":%u,\"status_detail\":%ld,"
                             "\"retry_class\":\"%s\",\"guards_off\":",
                             unsigned(c->execution), unsigned(c->attempts), unsigned(c->outcome),
                             static_cast<long>(c->status.detail), retryLabel(c->retryClass));
                    // Prompt 57: the guards the command ran without; null when it was never prepared.
                    if (c->state == L::PersistenceState::EMPTY)
                        body.add("null");
                    else
                        body.add("%u", unsigned(c->guardsOff));
                }
                else if (const auto* c = commissioning_->pdo())
                    body.add(",\"acknowledged_mask\":%u,\"map_confirmed\":%s,\"samples_qualified\":"
                             "false,\"native_outcome_code\":%u,\"status_detail\":%ld,\"retry_class\":\"%s\"",
                             unsigned(c->acknowledgedMask), boolean(c->mapConfirmed),
                             unsigned(c->outcome), static_cast<long>(c->status.detail), retryLabel(c->retryClass));
                else if (const auto* c = commissioning_->rpdo())
                    body.add(",\"confirmed_step\":%u,\"failed_step\":%u,\"effects_possible\":%s",
                             unsigned(c->confirmedStep), unsigned(c->failedStep), boolean(c->effectsPossible));
                else if (const auto* c = commissioning_->nodeSetting()) {
                    // The attested DIP state and the 2203 baseline read before the write; null before preparation.
                    if (c->state == L::NodeSettingState::EMPTY)
                        body.add(",\"restore\":null,\"dip_state\":null,\"node\":null,\"baseline_raw\":null");
                    else {
                        body.add(",\"restore\":%s,\"dip_state\":%u,\"node\":%u,\"baseline_raw\":",
                                 boolean(c->request.restore), unsigned(c->review.dipState), unsigned(c->request.node));
                        if (c->baseline.known)
                            body.add("%u", unsigned(c->baseline.raw));
                        else
                            body.add("null");
                    }
                }
            }
            if (op.capture && device_ && device_->evidence() && device_->evidence()->record() &&
                device_->evidence()->record()->plan.id == op.nativeOperation) {
                const auto& record = *device_->evidence()->record();
                body.add(",\"acquisition_id\":%lu,\"evidence_lost\":%s,\"traffic_count\":%u,"
                         "\"dropped_traffic\":%lu",
                         static_cast<unsigned long>(record.plan.id), boolean(record.evidenceLost),
                         unsigned(record.trafficCount),
                         static_cast<unsigned long>(record.droppedTraffic));
            }
            // Last, so that a message without room never costs the terminal its other fields.
            body.message(message, terminalBodyLimit(op.request, op.recovery && !op.command[0] ? "recover" : op.command));
            if (!body.valid)
                continue;
            std::memcpy(op.terminalRecord, body.bytes, body.used + 1);
            op.succeeded = succeeded;
            op.uncertain = uncertain;
            op.terminal = true;
            if (clocked_.operation == op.id) {
                if (succeeded && op.automatic && commissioning_ && commissioning_->shutdownTrial() &&
                    commissioning_->shutdownPhase_ == ProbeCommissioning::ShutdownPhase::SUBMITTED &&
                    commissioning_->shutdownGeneration_ == op.rpdoId.generation)
                    commissioning_->shutdownPhase_ = ProbeCommissioning::ShutdownPhase::SENT;
                clocked_ = ClockedShutdown();
            }
        }
        if (!op.queuedTerminal && !op.delivered && ordinaryCount_ < ORDINARY_REPLIES) {
            // Admission receipt is already queued before polling may enqueue a terminal.
            Text text;
            text.start(op.json, op.request, "terminal", op.recovery && !op.command[0] ? "recover" : op.command);
            if (op.json)
                text.add("%s", op.terminalRecord);
            else
                text.add("operation %lu%s", static_cast<unsigned long>(op.id), op.terminalRecord);
            text.end(op.json);
            if (text.valid && enqueue(text.bytes, false, op.request, op.id))
                op.queuedTerminal = true;
        }
    }
}
bool ProbeConsole::serviceSync(uint64_t now) noexcept {
    if (!sync_ || !sync_->retained())
        return false;
    if (sync_->active() && !app_.nodeWorkAllowed(0))
        sync_->cancel(now);
    sync_->service(now);
    return sync_->active();
}
void ProbeConsole::service(uint64_t now) noexcept {
    if (now < lastUs_)
        return;
    lastUs_ = now;
    if (platform_.takeInputLoss()) {
        increment(stats_.inputLost);
        // Every buffered byte predates the observed loss. An earlier queued newline
        // cannot establish the end of the damaged command: retire that whole prefix,
        // then wait for a terminator received after the loss boundary.
        uint8_t retired = 0;
        for (unsigned n = 0; n < ProbePlatform::INPUT_CAPACITY && platform_.takeInput(retired);
             ++n) {
        }
        used_ = 0;
        line_[0] = 0;
        previousCr_ = false;
        discard_ = true;
    }
    // Device work advances on the owner's completed turn, not this console sample: the
    // owner records its time earlier in the same pass, and the scan refuses any other time.
    if (device_)
        device_->advance(owner_.lastTimeUs());
    for (MotionAttachment& attachment : motions_)
        if (attachment.motion)
            attachment.motion->service(now);
    serviceSync(now);
    if (groupStop_)
        groupStop_->service(now);
    serviceStopLine(now);
    poll(now);
    reportEnableFaults();
    if (runtime_)
        runtime_->deliverConsole();
    else
        diagnostic(now);
    int stopSlot = -1;
    for (unsigned kind = 0; kind < 2 && stopSlot < 0; ++kind)
        for (unsigned n = 0; n < MOTION_CAPACITY; ++n) {
            const unsigned axis = (nextStopReply_ + n) % MOTION_CAPACITY;
            const unsigned slot = 2 * axis + (kind == 0 ? 1 : 0);
            if (stopReplyUsed_[slot]) {
                stopSlot = int(slot);
                break;
            }
        }
    const bool groupOutput = stopSlot < 0 && groupReplyUsed_;
    Record* records = stopSlot >= 0 ? &stopReplies_[stopSlot]
                      : groupOutput ? &groupReply_ : controlCount_ ? control_ : ordinary_;
    uint8_t one = 1;
    uint8_t& count = stopSlot >= 0 || groupOutput ? one : controlCount_ ? controlCount_ : ordinaryCount_;
    if (count && platform_.writeOutput(reinterpret_cast<const uint8_t*>(records[0].text),
                                       records[0].length)) {
        if (records[0].terminal) {
            Operation* op = operation(records[0].terminal);
            if (op) {
                const ProbeIoStats io = platform_.stats();
                op->deliveryEnd = io.outputWritten + io.outputUsed;
                op->deliveryPending = true;
            }
        }
        for (unsigned n = 1; n < count; ++n)
            records[n - 1] = records[n];
        --count;
        if (groupOutput)
            groupReplyUsed_ = false;
        if (stopSlot >= 0) {
            stopReplyUsed_[stopSlot] = false;
            nextStopReply_ = (unsigned(stopSlot) / 2 + 1) % MOTION_CAPACITY;
        }
    }
    if (!runtime_) {
        listNext();
        recordLineNext();
    }
    for (unsigned n = 0; n < INPUT_BUDGET; ++n) {
        uint8_t byte = 0;
        if (!platform_.takeInput(byte))
            break;
        feed(byte, now);
        if (byte == '\n' || byte == '\r') break; // At most one command terminator per turn.
    }
    if (runtime_ && !runtime_->pendingConsole()) {
        listNext();
        recordLineNext();
        diagnostic(now);
    }
}

uint64_t ProbeConsole::lineDeadline(const ConsoleLine& line, uint64_t receivedUs) noexcept {
    const char* name = line.token(0);
    const char* action = line.token(1);
    // Group stops have no deadline argument. Even a bad suffix must reach the wired STOP handler.
    if (equal(name, "stop") && equal(action, "all")) return 0;
    uint64_t ms = 1000;
    size_t token = line.count; // Fixed one-second service window unless the command names another.
    if (line.count >= 3 && equal(line.token(line.count - 2), "deadline")) {
        if (!unsignedDecimal(line.token(line.count - 1), ms) || !ms)
            return 0; // Includes the explicit "none". The dispatcher diagnoses malformed lines.
    } else if (equal(name, "probe")) {
        token = 1;
    } else if (equal(name, "read")) {
        uint32_t timeout = 0;
        token = equal(action, "state") && line.count > 2 && !decimal(line.token(2), timeout) ? 3 : 2;
    } else if (equal(name, "discover") && (equal(action, "probe") || equal(action, "identity") || equal(action, "passive"))) {
        token = 2;
    } else if (equal(name, "nmt") || (equal(name, "monitor") && !equal(action, "off")) || equal(name, "communication")) {
        token = 3;
    } else if (equal(name, "persistence")) {
        token = equal(action, "save") ? 3 : equal(line.token(4), "without-backup") ? 5 : 4;
    } else if (equal(name, "pdo") && equal(action, "apply")) {
        token = equal(line.token(2), "timer") ? 4 : 3;
    } else if (equal(name, "rpdo")) {
        token = equal(action, "send") || equal(action, "inspect") ? 4 :
                equal(action, "marker") || equal(action, "shutdown") || equal(action, "shutdown10") ? 5 :
                equal(action, "target-map") || equal(action, "shutdown-map") ? 10 : 9;
    } else if (equal(name, "node-setting")) {
        token = equal(action, "confirm") ? 3 : 6;
    } else if (equal(name, "enable") || equal(name, "mode") || equal(name, "motor-release") ||
               equal(name, "position-clear") || equal(name, "alarm-clear") ||
               (equal(name, "home") && !equal(action, "methods") && !equal(action, "read") && !equal(action, "check"))) {
        ms = 10000;
    } else if (equal(name, "velocity") && !equal(action, "read")) {
        uint64_t duration = 0;
        if (equal(action, "change") || !unsignedDecimal(line.token(4), duration) || duration > UINT64_MAX - 10000)
            return 0;
        ms = 10000 + duration;
    } else if (!(equal(name, "recover") || equal(name, "bitrate") || equal(name, "driver") ||
                 equal(name, "control") || equal(name, "tuning") ||
                 (equal(name, "io") && !equal(action, "inputs") && !equal(action, "snapshot") && !equal(action, "wiring")) ||
                 (equal(name, "motion-profile") && (equal(action, "read") || equal(action, "restore"))) ||
                 ((equal(name, "home") || equal(name, "velocity")) && equal(action, "read")))) {
        return 0;
    }
    if (token < line.count && (!unsignedDecimal(line.token(token), ms) || !ms || ms > 60000))
        return 0;
    return ms <= (UINT64_MAX - receivedUs) / 1000 ? receivedUs + 1000 * ms : 0;
}

void ProbeConsole::dispatch(ConsoleLine& line, uint64_t now) noexcept {
    const bool json = line.json;
    const uint32_t id = line.id;
    const char* name = line.token(0);
    const bool control = equal(name, "cancel") || equal(name, "recover") ||
                         (equal(name, "sync") && equal(line.token(1), "disarm"));
    if (requestInUse(id)) {
        dropRefusedStop(line, now);
        error(id, json, name, "duplicate_id", control);
        return;
    }
    const bool stop = equal(name, "stop");
    // Keep selection and the retained map fixed through the handoffs. Stops still take priority.
    // A line drop, like a stop, is never refused for reply pressure; only its reply can be lost.
    const bool lineStop = equal(name, "stopline") && line.count == 2 && equal(line.token(1), "stop");
    if (clocked_.operation && !stop && !lineStop && !equal(name, "cancel") &&
        !(equal(name, "sync") && equal(line.token(1), "disarm"))) {
        error(id, json, name, "clocked_shutdown_in_progress", control);
        return;
    }
    if (!stop && !lineStop &&
        (control ? controlCount_ == CONTROL_REPLIES : ordinaryCount_ == ORDINARY_REPLIES)) {
        increment(stats_.outputDropped);
        return;
    }
    size_t index = 0;
    for (; index < sizeof commands / sizeof commands[0] && !equal(name, commands[index].name);
         ++index) {
    }
    if (index == sizeof commands / sizeof commands[0] || commands[index].gate) {
        increment(stats_.invalid);
        error(id, json, name, "unknown_command");
        return;
    }
    if ((equal(name, "home") || equal(name, "velocity")) && line.count == 2 &&
        equal(line.token(1), "read")) {
        dispatchDevice(line, now);
        return;
    }
    if (equal(name, "startup") || equal(name, "log") || (equal(name, "config") && line.count > 1)) {
        dispatchStartup(line, now);
        return;
    }
    if (equal(name, "memory") && (readMemory_ || line.count > 1)) { dispatchMemory(line); return; }
    if (equal(name, "nodes")) { dispatchNodes(line, now); return; }
    if (equal(name, "repair")) { dispatchRepair(line, now); return; }
    if (equal(name, "job")) {
        if (runtime_)
            runtime_->dispatchJob(line, now);
        else
            error(id, json, name, "runtime_not_attached");
        return;
    }
    if (equal(name, "enable-fault")) {
        dispatchEnableFault(line);
        return;
    }
    if (equal(name, "limits") ||
        (equal(name, "io") && (equal(line.token(1), "inputs") || equal(line.token(1), "wiring"))) ||
        (equal(name, "home") && equal(line.token(1), "check"))) {
        dispatchLimits(line, now);
        return;
    }
    if (equal(name, "motion") || equal(name, "move") || equal(name, "moveby") ||
        equal(name, "moveto") || equal(name, "speed") || equal(name, "accel") ||
        equal(name, "decel") || equal(name, "stepsperturn") || equal(name, "velocity") ||
        equal(name, "home") || equal(name, "enable") || equal(name, "alarm-clear") ||
        equal(name, "mode") || equal(name, "motor-release") ||
        equal(name, "position-clear") || stop ||
        (equal(name, "axis") && equal(line.token(1), "origin") && selectedMotion())) {
        dispatchMotion(line, now);
        return;
    }
    if (equal(name, "timing") || (equal(name, "health") && line.count == 2 && equal(line.token(1), "timing"))) {
        dispatchTiming(line, now);
        return;
    }
    if (equal(name, "reuse") || equal(name, "txlifetime")) {
        dispatchLink(line, now);
        return;
    }
    if (equal(name, "record")) {
        dispatchRecord(line, now);
        return;
    }
    if (equal(name, "watchdog") || equal(name, "board-io")) {
        dispatchBoardIo(line, now);
        return;
    }
    if (equal(name, "stopline")) {
        dispatchStopLine(line, now);
        return;
    }
    if (index > MEMORY) {
        dispatchDevice(line, now);
        return;
    }
    dispatchLocal(line, now, index);
}
void ProbeConsole::dispatchTiming(const ConsoleLine& line, uint64_t now) noexcept {
    const auto* target = app_.selected();
    if (!target && selectedMotion())
        target = &selectedMotion()->target();
    M::TimingPolicy policy;
    const char* command = line.token(0);
    if (!target || !owner_.timing(target->channel.binding, policy)) {
        error(line.id, line.json, command, "no_binding");
        return;
    }
    if (equal(command, "timing") && line.count != 1) {
        const char* field = line.token(1);
        uint64_t value = 0;
        const bool off = equal(line.token(2), "off");
        if (line.count != 3 || (!off && !unsignedDecimal(line.token(2), value))) {
            error(line.id, line.json, command, "invalid_timing_value");
            return;
        }
        if (equal(field, "move-age")) policy.moveAgeUs = value;
        else if (equal(field, "velocity-age")) policy.velocityAgeUs = value;
        else if (equal(field, "home-age")) policy.homeAgeUs = value;
        else if (equal(field, "stop-age")) policy.stopAgeUs = value;
        else if (equal(field, "arming-age")) policy.armingAgeUs = value;
        else if (equal(field, "pdo-age")) policy.pdoAgeUs = value;
        else if (equal(field, "response") && value && value <= UINT32_MAX)
            policy.responseTimeoutUs = static_cast<uint32_t>(value);
        else if (equal(field, "factor") && value && value <= UINT32_MAX)
            policy.estimateFactorPercent = static_cast<uint32_t>(value);
        else if (equal(field, "margin") && !off) policy.estimateMarginUs = value;
        else {
            error(line.id, line.json, command, "invalid_timing_setting_or_value");
            return;
        }
        const uint64_t minimum = M::minimumStopAgeUs(policy.responseTimeoutUs);
        if (policy.stopAgeUs && policy.stopAgeUs < minimum) {
            char reason[96];
            std::snprintf(reason, sizeof reason, "stop_age_us=%llu requires at least %llu us",
                          static_cast<unsigned long long>(policy.stopAgeUs), static_cast<unsigned long long>(minimum));
            error(line.id, line.json, command, reason);
            return;
        }
        if (!owner_.setTiming(target->channel.binding, policy, now)) {
            error(line.id, line.json, command, "timing_setting_refused");
            return;
        }
    }
    Text text;
    text.start(line.json, line.id, "reply", command);
    text.add(line.json ? ",\"ok\":true,\"status\":\"OK\",\"response_us\":%lu,\"factor_percent\":%lu"
                       : "response_us=%lu factor_percent=%lu",
             static_cast<unsigned long>(policy.responseTimeoutUs),
             static_cast<unsigned long>(policy.estimateFactorPercent));
    const auto duration = [&](const char* name, uint64_t us) {
        text.add(line.json ? ",\"%s\":\"%llu\"" : " %s=%llu", name, static_cast<unsigned long long>(us));
    };
    duration("margin_us", policy.estimateMarginUs);
    duration("move_age_us", policy.moveAgeUs);
    duration("velocity_age_us", policy.velocityAgeUs);
    duration("home_age_us", policy.homeAgeUs);
    duration("stop_age_us", policy.stopAgeUs);
    duration("arming_age_us", policy.armingAgeUs);
    duration("pdo_age_us", policy.pdoAgeUs);
    text.end(line.json);
    enqueue(text.bytes, false, line.id);
}
// Prompt 55 settings: each calls the owner API only, sends nothing itself and decides nothing.
void ProbeConsole::dispatchLink(const ConsoleLine& line, uint64_t now) noexcept {
    const bool json = line.json;
    const uint32_t id = line.id;
    const char* name = line.token(0);
    const size_t count = line.count;
    const auto reject = [&](const char* reason) {
        increment(stats_.invalid);
        error(id, json, name, reason);
    };
    Text text;
    text.start(json, id, "reply", name);
    if (json)
        text.add(",\"ok\":true,\"status\":\"OK\"");
    else
        text.add("OK ");
    if (equal(name, "txlifetime")) {
        uint32_t lifetime = 0;
        if (count > 2 || (count == 2 && (!unsignedDecimal(line.token(1), lifetime) ||
                                         lifetime > TX_LIFETIME_MAXIMUM_US))) {
            reject("invalid_arguments");
            return;
        }
        if (count == 2 && !owner_.setTxLifetime(lifetime, now)) {
            reject("busy");
            return;
        }
        const O::OwnerResources resources = owner_.resources();
        text.add(json ? ",\"tx_lifetime_us\":\"%llu\",\"no_listener\":%s,\"tx_expired\":%u,"
                        "\"tx_expired_total\":%lu"
                      : "txLifetimeUs=%llu noListener=%s txExpired=%u txExpiredTotal=%lu",
                 static_cast<unsigned long long>(owner_.txLifetimeUs()), boolean(owner_.noListener()),
                 unsigned(resources.txExpired), static_cast<unsigned long>(owner_.stats().txExpired));
    } else {
        const L::ReadTarget* selected = app_.selected();
        O::SdoReuse reuse;
        const bool budget = count == 3 && equal(line.token(1), "budget");
        if ((count > 2 && !budget) || !selected || !owner_.sdoReuse(selected->channel.binding, reuse)) {
            reject(!selected || count <= 2 || budget ? "no_binding" : "invalid_arguments");
            return;
        }
        if (count >= 2) {
            const char* word = line.token(1);
            bool done = false;
            uint32_t response = 0;
            if (budget) {
                // The owner's marker budgets; zero inherits the route's last request's budget.
                if (!unsignedDecimal(line.token(2), response) || response > TX_LIFETIME_MAXIMUM_US) {
                    reject("invalid_arguments");
                    return;
                }
                reuse.markerResponseTimeoutUs = response;
                done = owner_.setSdoReuse(selected->channel.binding, reuse, now);
            } else if (equal(word, "accept")) {
                done = owner_.reacceptReuse(selected->channel.binding, now);
            } else if (equal(word, "none") || equal(word, "marker") || equal(word, "nomarker")) {
                reuse.policy = equal(word, "none")     ? O::SdoReusePolicy::NONE
                               : equal(word, "marker") ? O::SdoReusePolicy::ACCEPTED_RISK_WITH_MARKER
                                                       : O::SdoReusePolicy::ACCEPTED_RISK_WITHOUT_MARKER;
                done = owner_.setSdoReuse(selected->channel.binding, reuse, now);
            } else {
                reject("invalid_arguments");
                return;
            }
            if (!done) {
                reject("refused");
                return;
            }
            owner_.sdoReuse(selected->channel.binding, reuse);
        }
        O::Health health;
        const bool known = owner_.health(selected->channel.binding, health);
        text.add(json ? ",\"reuse_policy\":\"%s\",\"markers\":[" : "reusePolicy=%s markers=",
                 reuseLabel(reuse.policy));
        for (unsigned i = 0; i < reuse.markerCount && i < O::SdoReuse::MARKER_OBJECTS; ++i)
            text.add(json ? "%s\"%04x:%02x\"" : "%s%04x:%02x", i ? "," : "", unsigned(reuse.markers[i].index),
                     unsigned(reuse.markers[i].subindex));
        text.add(json ? "],\"marker_response_us\":\"%lu\",\"reuse_stopped\":%s,"
                        "\"resync_pending\":%s,\"accepted_correlation\":%s,\"marker_pairs_exhausted\":%s"
                      : " markerResponseUs=%lu reuseStopped=%s resyncPending=%s "
                        "acceptedCorrelation=%s markerPairsExhausted=%s",
                 static_cast<unsigned long>(reuse.markerResponseTimeoutUs),
                 boolean(known && health.reuseStopped), boolean(known && health.resyncPending),
                 boolean(known && health.acceptedCorrelation),
                 boolean(owner_.markerPairsExhausted(selected->channel.binding)));
    }
    text.end(json);
    if (text.valid)
        enqueue(text.bytes, false, id);
}
void ProbeConsole::dispatchLocal(const ConsoleLine& line, uint64_t now, size_t index) noexcept {
    const bool json = line.json;
    const uint32_t id = line.id;
    const char* name = line.token(0);
    const bool control = equal(name, "cancel") || equal(name, "recover");
    const LocalCommand command = static_cast<LocalCommand>(index);
    const size_t count = line.count;
    Text text;
    text.start(json, id, "reply", name);
    const auto reject = [&](const char* reason) {
        increment(stats_.invalid);
        error(id, json, name, reason, control);
    };
    const auto ok = [&]() {
        if (json)
            text.add(",\"ok\":true,\"status\":\"OK\"");
        else
            text.add("OK ");
    };
    switch (command) {
    case HELP: {
        if (count > 2) {
            reject("invalid_arguments");
            return;
        }
        if (count == 2) {
            size_t selected = 0;
            for (; selected < sizeof commands / sizeof commands[0] &&
                   !equal(line.token(1), commands[selected].name);
                 ++selected) {
            }
            if (selected == sizeof commands / sizeof commands[0] || commands[selected].gate) {
                reject("unknown_command");
                return;
            }
            ok();
            if (json) {
                text.add(",\"grammar\":");
                text.string(commands[selected].grammar);
                text.add(",\"help\":");
                text.string(commands[selected].help);
            } else
                text.add("%s - %s", commands[selected].grammar, commands[selected].help);
        } else {
            if (listing_.active) {
                reject("listing_busy");
                return;
            }
            listing_.active = true;
            listing_.caps = false;
            listing_.axis = false;
            listing_.json = json;
            listing_.id = id;
            listing_.next = 0;
            return;
        }
        break;
    }
    case CAPS:
        if (count != 1 || listing_.active) {
            reject(count != 1 ? "invalid_arguments" : "listing_busy");
            return;
        }
        listing_.active = true;
        listing_.caps = true;
        listing_.axis = false;
        listing_.json = json;
        listing_.id = id;
        listing_.next = 0;
        return;
    case VERSION:
        if (count != 1) {
            reject("invalid_arguments");
            return;
        }
        ok();
        if (json)
            text.add(
                ",\"product\":\"MotorControl-CAN\",\"version\":\"%s\",\"operation_capacity\":%u",
                M::VERSION, unsigned(OPERATION_CAPACITY));
        else
            text.add("MotorControl-CAN %s; protocol 3; schema motorcontrolcan.console/1",
                     M::VERSION);
        break;
    case PROFILE: {
        if (count != 2 || !equal(line.token(1), "list")) {
            reject("invalid_arguments");
            return;
        }
        M::DiscoveryProfile profile;
        M::DiscoveryCapabilities capabilities;
        if (!M::getDiscoveryProfile(0, profile) ||
            !M::getDiscoveryCapabilities(profile.profile, capabilities)) {
            reject("compiled_inventory_invalid");
            return;
        }
        ok();
        if (json) {
            text.add(",\"profiles\":[{\"name\":\"%s\",\"protocol\":\"canopen\",\"model_match\":"
                     "null,\"firmware_match\":null,\"hardware_qualified\":false}],\"motor_kind\":"
                     "null,\"feedback\":null,\"supported_modes\":null,\"probe\":%s,\"identity\":%s,"
                     "\"selected_protocol\":%s",
                     profile.profileId, boolean(capabilities.probe), boolean(capabilities.identity),
                     app_.selected() ? "\"canopen\"" : "null");
        } else
            text.add("%s (CANopen); raw probe/identity; selected=%s; model/firmware/motor/feedback "
                     "unknown; unqualified",
                     profile.profileId, boolean(app_.selected() != nullptr));
        break;
    }
    case CONFIG: {
        if (count != 1) {
            reject("invalid_arguments");
            return;
        }
        ok();
        const auto& facts = app_.hostInterfaceFacts();
        const auto* selected = app_.selected();
        if (json) {
            text.add(",\"interface\":");
            if (facts.interfaceKnown)
                text.add("%lu", static_cast<unsigned long>(facts.interfaceId));
            else
                text.add("null");
            text.add(",\"bitrate_bits_per_second\":");
            if (facts.bitrateKnown)
                text.add("%lu", static_cast<unsigned long>(facts.bitrateBitsPerSecond));
            else
                text.add("null");
            text.add(",\"selected_node\":");
            if (selected)
                text.add("%lu",
                         static_cast<unsigned long>(selected->channel.binding.endpoint.address));
            else
                text.add("null");
            text.add(",\"bus_traffic\":false");
        } else
            text.add("interface %s; bitrate %s; selected %s; host facts only",
                     facts.interfaceKnown ? "known" : "unknown",
                     facts.bitrateKnown ? "known" : "unknown", selected ? "yes" : "no");
        break;
    }
    case STATUS: {
        if (count != 1) {
            reject("invalid_arguments");
            return;
        }
        ok();
        const auto resources = owner_.resources();
        const char* states[] = {"EMPTY", "ACTIVE", "SUCCEEDED", "FAILED"};
        const auto& read = app_.readContext();
        const unsigned state = static_cast<unsigned>(read.state);
        text.add(json ? ",\"selected\":%s,\"read_state\":\"%s\",\"uncertain\":%s,\"controller_"
                        "inhibited\":%s,\"nmt\":null,\"drive_state\":null,\"mode\":null,\"position_"
                        "valid\":null"
                      : "selected=%s read=%s uncertain=%s controller_inhibited=%s; "
                        "NMT/drive/mode/position not projected",
                 boolean(app_.selected() != nullptr), state < 4 ? states[state] : "UNKNOWN",
                 boolean(read.uncertain), boolean(resources.inhibited));
        break;
    }
    case HEALTH: {
        const bool link = count == 2 && equal(line.token(1), "link");
        const bool counts = count == 2 && equal(line.token(1), "counts");
        if (count != 1 && !link && !counts) {
            reject("invalid_arguments");
            return;
        }
        Health health;
        const bool known = app_.health(health);
        ok();
        if (!known) {
            text.add(json ? ",\"known\":false,\"state\":null"
                          : "unknown binding; health unavailable");
            break;
        }
        // Prompt 55 observations, kept apart so that each record stays within its capacity.
        const auto time = [&](const char* key, bool present, uint64_t value) {
            if (json)
                text.add(present ? ",\"%s\":\"%llu\"" : ",\"%s\":null", key,
                         static_cast<unsigned long long>(value));
            else if (present)
                text.add(" %s=%llu", key, static_cast<unsigned long long>(value));
            else
                text.add(" %s=unknown", key);
        };
        if (counts) {
            // Node counters by evidence class (guide rules C3, C13): node-level evidence of this
            // binding's node only. A time is null while its counter is zero.
            text.add(json ? ",\"known\":true,\"totalSuccess\":%lu,\"totalErrors\":%lu,\"totalMisses\":%lu,"
                            "\"abortsSent\":%lu"
                          : "totalSuccess=%lu totalErrors=%lu totalMisses=%lu abortsSent=%lu",
                     static_cast<unsigned long>(health.totalSuccess),
                     static_cast<unsigned long>(health.totalErrors),
                     static_cast<unsigned long>(health.totalMisses),
                     static_cast<unsigned long>(health.abortsSent));
            time("lastAbortSentUs", health.abortsSent != 0, health.lastAbortSentUs);
            text.add(json ? ",\"abortsReceived\":%lu" : " abortsReceived=%lu",
                     static_cast<unsigned long>(health.abortsReceived));
            time("lastAbortReceivedUs", health.abortsReceived != 0, health.lastAbortReceivedUs);
            text.add(json ? ",\"resyncs\":%lu" : " resyncs=%lu", static_cast<unsigned long>(health.resyncs));
            time("lastResyncUs", health.resyncs != 0, health.lastResyncUs);
            break;
        }
        if (link) {
            // The binding's reuse setting and presence inputs. The owner decides nothing from them.
            text.add(json ? ",\"known\":true,\"reusePolicy\":\"%s\",\"reuseStopped\":%s,\"resyncPending\":"
                            "%s,\"acceptedCorrelation\":%s,\"noListener\":%s"
                          : "reusePolicy=%s reuseStopped=%s resyncPending=%s acceptedCorrelation=%s "
                            "noListener=%s",
                     reuseLabel(health.reusePolicy), boolean(health.reuseStopped),
                     boolean(health.resyncPending), boolean(health.acceptedCorrelation),
                     boolean(health.noListener));
            time("lastResponseUs", health.lastResponseKnown, health.lastResponseUs);
            time("lastHeartbeatUs", health.lastHeartbeatKnown, health.lastHeartbeatUs);
            text.add(json ? ",\"bootUps\":%lu" : " bootUps=%lu", static_cast<unsigned long>(health.bootUps));
            time("lastBootUpUs", health.lastBootUpKnown, health.lastBootUpUs);
            text.add(json ? ",\"consecutiveNoResponse\":%u" : " consecutiveNoResponse=%u",
                     unsigned(health.consecutiveNoResponse));
            break;
        }
        const char* states[] = {"UNINIT", "READY", "DEGRADED", "OFFLINE"};
        const unsigned state = static_cast<unsigned>(health.state);
        text.add(json ? ",\"known\":true,\"state\":\"%s\",\"totalSuccess\":%lu,\"totalFailures\":%"
                        "lu,\"consecutiveFailures\":%u,\"lastError\":\"%s\",\"lastSeenUs\":"
                      : "%s services %lu/%lu streak %u lastError=%s lastSeenUs=",
                 state < 4 ? states[state] : "UNKNOWN",
                 static_cast<unsigned long>(health.totalSuccess),
                 static_cast<unsigned long>(health.totalFailures),
                 unsigned(health.consecutiveFailures), M::errToString(health.lastError.code));
        if (health.lastSeenKnown)
            text.add(json ? "\"%llu\"" : "%llu",
                     static_cast<unsigned long long>(health.lastSeenUs));
        else
            text.add("null");
        if (json) {
            text.add(",\"lastOkUs\":");
            if (health.lastOkKnown)
                text.add("\"%llu\"", static_cast<unsigned long long>(health.lastOkUs));
            else
                text.add("null");
            text.add(",\"lastErrorUs\":");
            if (health.lastErrorKnown)
                text.add("\"%llu\"", static_cast<unsigned long long>(health.lastErrorUs));
            else
                text.add("null");
        }
        // A bus-level fault names no node (guide rule C2): the state above is the last observed one.
        text.add(json ? ",\"notObserved\":%s" : " notObserved=%s", boolean(health.notObserved));
        time("notObservedSinceUs", health.notObserved, health.notObservedSinceUs);
        break;
    }
    case STATS: {
        const bool times = count == 2 && equal(line.token(1), "times");
        if (count > 2 || (count == 2 && !times && !equal(line.token(1), "reset"))) {
            reject("invalid_arguments");
            return;
        }
        if (count == 2 && !times && !owner_.clearStats()) {
            reject("busy");
            return;
        }
        ok();
        const auto& s = owner_.stats();
        if (times) {
            // Each counter's latest event time, null while that counter is zero, in this order:
            // busOff, recoveriesStarted, recoveries, recoveriesFailed, rxOverflows, abortsSent,
            // abortsReceived, resyncs, txExpired.
            const uint32_t counts[] = {s.busOffEvents, s.recoveriesStarted, s.recoveries, s.recoveriesFailed,
                                       s.rxOverflows, s.abortsSent, s.abortsReceived, s.resyncs, s.txExpired};
            const uint64_t at[] = {s.lastBusOffUs, s.lastRecoveryStartedUs, s.lastRecoveryUs,
                                   s.lastRecoveryFailedUs, s.lastRxOverflowUs, s.lastAbortSentUs,
                                   s.lastAbortReceivedUs, s.lastResyncUs, s.lastTxExpiredUs};
            const char* const names[] = {"busOff", "recoveriesStarted", "recoveries", "recoveriesFailed",
                                         "rxOverflows", "abortsSent", "abortsReceived", "resyncs", "txExpired"};
            text.add(json ? ",\"times\":[" : "");
            for (unsigned i = 0; i < sizeof counts / sizeof counts[0]; ++i) {
                if (json)
                    text.add(counts[i] ? "%s\"%llu\"" : "%snull", i ? "," : "",
                             static_cast<unsigned long long>(at[i]));
                else
                    text.add(counts[i] ? "%s%sUs=%llu" : "%s%sUs=unknown", i ? " " : "", names[i],
                             static_cast<unsigned long long>(at[i]));
            }
            text.add(json ? "]" : "");
            break;
        }
        // A positional array keeps the complete named contract within one bounded record.
        text.add(
            json ? ",\"counters\":[%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu],"
                   "\"maxServiceGapUs\":\"%llu\",\"markers\":%lu,\"reuseStopped\":%lu,\"txExpired\":%lu"
                 : "tx=%lu rx=%lu txRejected=%lu rxDropped=%lu rxLost=%lu unmatched=%lu "
                   "queueRejected=%lu resultsRejected=%lu cancelled=%lu timeouts=%lu busOff=%lu "
                   "recoveries=%lu traceOverwritten=%lu consoleDropped=%lu maxGapUs=%llu markers=%lu "
                   "reuseStopped=%lu txExpired=%lu",
            static_cast<unsigned long>(s.txFrames), static_cast<unsigned long>(s.rxFrames),
            static_cast<unsigned long>(s.txRejected), static_cast<unsigned long>(s.rxDropped),
            static_cast<unsigned long>(s.rxLost), static_cast<unsigned long>(s.unmatchedFrames),
            static_cast<unsigned long>(s.queueRejected),
            static_cast<unsigned long>(s.resultsRejected), static_cast<unsigned long>(s.cancelled),
            static_cast<unsigned long>(s.timeouts), static_cast<unsigned long>(s.busOffEvents),
            static_cast<unsigned long>(s.recoveries),
            static_cast<unsigned long>(s.traceOverwritten),
            static_cast<unsigned long>(stats_.outputDropped),
            static_cast<unsigned long long>(s.maxServiceGapUs), static_cast<unsigned long>(s.markers),
            static_cast<unsigned long>(s.reuseStopped), static_cast<unsigned long>(s.txExpired));
        // Prompt 55's counters (guide rule C13), positional in both forms for the same reason, in this
        // order: recoveriesStarted, recoveriesFailed, rxOverflows, abortsSent, abortsReceived, resyncs.
        text.add(json ? ",\"repair\":[%lu,%lu,%lu,%lu,%lu,%lu]" : " repair=%lu,%lu,%lu,%lu,%lu,%lu",
                 static_cast<unsigned long>(s.recoveriesStarted), static_cast<unsigned long>(s.recoveriesFailed),
                 static_cast<unsigned long>(s.rxOverflows), static_cast<unsigned long>(s.abortsSent),
                 static_cast<unsigned long>(s.abortsReceived), static_cast<unsigned long>(s.resyncs));
        break;
    }
    case DRV:
    case MEMORY: {
        const bool busForm = command == DRV && count == 2 && equal(line.token(1), "bus");
        if (count != 1 && !busForm) {
            reject("invalid_arguments");
            return;
        }
        if (busForm) {
            // Controller error counters (guide rule C5): bus evidence that names no node and
            // locates no node or cable segment. Read now, through the board's source.
            ConsoleBusEvidence bus;
            if (bus_.read && !bus_.read(bus_.context, now, bus)) {
                reject("unavailable");
                return;
            }
            ok();
            text.add(json ? ",\"evidence\":\"bus\",\"available\":%s" : "evidence=bus available=%s",
                     boolean(bus_.read != nullptr));
            if (!bus_.read)
                break;
            text.add(json ? ",\"readUs\":\"%llu\",\"statusKnown\":%s,\"state\":\"%s\""
                          : " readUs=%llu statusKnown=%s state=%s",
                     static_cast<unsigned long long>(bus.readUs), boolean(bus.statusKnown),
                     busStateLabel(bus.statusKnown ? bus.state : ConsoleBusState::UNKNOWN));
            if (bus.statusKnown)
                text.add(json ? ",\"tec\":%u,\"rec\":%u" : " tec=%u rec=%u", unsigned(bus.transmitErrors),
                         unsigned(bus.receiveErrors));
            else
                text.add(json ? ",\"tec\":null,\"rec\":null" : " tec=unknown rec=unknown");
            text.add(json ? ",\"busErrors\":%lu,\"arbitrationLost\":%lu" : " busErrors=%lu arbitrationLost=%lu",
                     static_cast<unsigned long>(bus.busErrors), static_cast<unsigned long>(bus.arbitrationLost));
            if (bus.previousKnown)
                text.add(json ? ",\"previousReadUs\":\"%llu\",\"busErrorsDelta\":%lu,\"arbitrationLostDelta\":%lu"
                              : " previousReadUs=%llu busErrorsDelta=%lu arbitrationLostDelta=%lu",
                         static_cast<unsigned long long>(bus.previousReadUs),
                         static_cast<unsigned long>(bus.busErrorsDelta),
                         static_cast<unsigned long>(bus.arbitrationLostDelta));
            else
                text.add(json ? ",\"previousReadUs\":null,\"busErrorsDelta\":null,\"arbitrationLostDelta\":null"
                              : " previousReadUs=unknown busErrorsDelta=unknown arbitrationLostDelta=unknown");
            if (bus.statusDeltaKnown)
                text.add(json ? ",\"previousState\":\"%s\",\"tecDelta\":%ld,\"recDelta\":%ld"
                              : " previousState=%s tecDelta=%ld recDelta=%ld",
                         busStateLabel(bus.previousState), static_cast<long>(bus.transmitErrorsDelta),
                         static_cast<long>(bus.receiveErrorsDelta));
            else
                text.add(json ? ",\"previousState\":null,\"tecDelta\":null,\"recDelta\":null"
                              : " previousState=unknown tecDelta=unknown recDelta=unknown");
            break;
        }
        ok();
        const auto r = owner_.resources();
        if (command == DRV) {
            const auto io = platform_.stats();
            text.add(json ? ",\"queued\":%u,\"active\":%u,\"retained\":%u,\"reservations\":%u,"
                            "\"inputDropped\":%lu,\"outputRejected\":%lu,\"consoleDropped\":%lu,"
                            "\"noListener\":%s,\"txExpired\":%u"
                          : "queued=%u active=%u retained=%u reservations=%u inputDropped=%lu "
                            "outputRejected=%lu consoleDropped=%lu noListener=%s txExpired=%u",
                     unsigned(r.queued), unsigned(r.active), unsigned(r.retained),
                     unsigned(r.reservations), static_cast<unsigned long>(io.inputDropped),
                     static_cast<unsigned long>(io.outputRejected),
                     static_cast<unsigned long>(stats_.outputDropped), boolean(r.noListener),
                     unsigned(r.txExpired));
            // The interface state is a bus fact (guide rule C2): OFFLINE marks no node OFFLINE.
            text.add(json ? ",\"interface\":\"%s\",\"receiveLost\":%s,\"offlineSinceUs\":"
                          : " interface=%s receiveLost=%s offlineSinceUs=",
                     r.interfaceState == O::InterfaceState::OFFLINE ? "OFFLINE" : "AVAILABLE",
                     boolean(r.receiveLost));
            if (r.interfaceState == O::InterfaceState::OFFLINE)
                text.add(json ? "\"%llu\"" : "%llu", static_cast<unsigned long long>(r.offlineSinceUs));
            else
                text.add(json ? "null" : "unknown");
        } else
            text.add(json ? ",\"app_bytes\":\"%llu\",\"owner_bytes\":\"%llu\",\"console_bytes\":\"%"
                            "llu\",\"platform_bytes\":\"%llu\",\"line_capacity\":%u,\"record_"
                            "capacity\":512,\"runtime_stack_high_water\":null,\"free_heap\":null"
                          : "app=%llu owner=%llu console=%llu platform=%llu bytes; line=%u "
                            "record=512; runtime stack/heap unknown",
                     static_cast<unsigned long long>(sizeof app_),
                     static_cast<unsigned long long>(sizeof owner_),
                     static_cast<unsigned long long>(sizeof *this),
                     static_cast<unsigned long long>(sizeof platform_), unsigned(LINE_CAPACITY));
        break;
    }
    case WIRING: {
        if (count != 1 && count != 3) {
            reject("invalid_arguments");
            return;
        }
        if (count == 3) {
            const char* pin = line.token(1);
            unsigned slot = 10;
            if (std::strlen(pin) == 3 && pin[0] == 'd') {
                if (pin[1] == 'i' && pin[2] >= '0' && pin[2] <= '6')
                    slot = unsigned(pin[2] - '0');
                if (pin[1] == 'o' && pin[2] >= '0' && pin[2] <= '2')
                    slot = 7 + unsigned(pin[2] - '0');
            }
            HostWiringUse use = HostWiringUse::UNKNOWN;
            if (equal(line.token(2), "connected"))
                use = HostWiringUse::CONNECTED;
            else if (equal(line.token(2), "unconnected"))
                use = HostWiringUse::UNUSED;
            else if (!equal(line.token(2), "unknown")) {
                reject("invalid_arguments");
                return;
            }
            if (slot == 10 || !app_.setHostWiring(static_cast<uint8_t>(slot), use)) {
                reject("invalid_terminal");
                return;
            }
        }
        ok();
        text.add(json ? ",\"declarations\":[" : "declarations (unknown/unconnected/connected): ");
        for (unsigned n = 0; n < 10; ++n) {
            HostWiringUse use;
            app_.hostWiring(static_cast<uint8_t>(n), use);
            const char* label = use == HostWiringUse::CONNECTED ? "connected"
                                : use == HostWiringUse::UNUSED  ? "unconnected"
                                                                : "unknown";
            text.add(json ? "%s\"%s\"" : "%s%s", n ? "," : "", label);
        }
        if (json)
            text.add("],\"electrical_levels\":null,\"functions\":null,\"bus_traffic\":false");
        break;
    }
    case AXIS:
    case PREPARE: {
        if (command == AXIS && count == 2 && equal(line.token(1), "config") && listing_.active) {
            reject("listing_busy");
            return;
        }
        HostAxisCommand request;
        if (!axisCommand(line, request)) {
            reject("invalid_arguments");
            return;
        }
        if (request.kind == HostAxisCommandKind::CONFIGURE &&
            request.field == HostAxisField::SOFT_LIMITS && selectedMotion()) {
            if (request.value.denominator != 1 || request.secondValue.denominator != 1) {
                reject("integer_absolute_command_limits_required");
                return;
            }
            const M::Status status = selectedMotion()->configureHostLimits(
                !request.clear, request.value.numerator, request.secondValue.numerator, now);
            if (!status) {
                error(id, json, name, status.msg, false, status.code, status.detail);
                return;
            }
            ok();
            break;
        }
        HostAxisView view;
        const M::Status status = app_.executeHostAxis(request, now, view);
        if (status && request.kind == HostAxisCommandKind::QUERY && view.configured) {
            listing_.active = listing_.axis = true;
            listing_.caps = false;
            listing_.json = json;
            listing_.id = id;
            listing_.next = 0;
            listing_.configuration = view.configuration;
            listing_.configured = view.configured;
            listing_.referenceKnown = view.referenceKnown;
            return;
        }
        if (!status) {
            if (json) {
                text.add(",\"ok\":false,\"status\":\"%s\",\"detail\":%ld,\"error\":",
                         M::errToString(status.code), static_cast<long>(status.detail));
                text.string(status.msg ? status.msg : "axis_rejected");
            } else
                text.add("rejected %s (%ld): %s", M::errToString(status.code),
                         static_cast<long>(status.detail),
                         status.msg ? status.msg : "axis_rejected");
        } else {
            ok();
            if (command == PREPARE) {
                const auto& p = view.prepared;
                if (json) {
                    text.add(",\"offline\":true,\"exact_arithmetic\":%s,\"effective_native\":",
                             boolean(p.exactArithmetic));
                    if (p.representation == M::NativeRepresentation::INTEGER)
                        text.add("\"%lld\"", static_cast<long long>(p.effectiveNative));
                    else
                        text.add("null");
                    text.add(",\"effective_float\":");
                    if (p.representation == M::NativeRepresentation::BINARY32)
                        text.add("%.9g", static_cast<double>(p.effectiveFloat));
                    else
                        text.add("null");
                    if (p.exactArithmetic && p.representation == M::NativeRepresentation::INTEGER)
                        text.add(",\"error_numerator\":\"%llu\",\"error_denominator\":\"%llu\","
                                 "\"error_negative\":%s",
                                 static_cast<unsigned long long>(p.quantization.errorNumerator),
                                 static_cast<unsigned long long>(p.quantization.errorDenominator),
                                 boolean(p.quantization.errorNegative));
                    else
                        text.add(",\"error_numerator\":null,\"error_denominator\":null,\"error_"
                                 "negative\":null");
                    text.add(",\"error_bound\":%.17g", p.absoluteErrorBound);
                } else {
                    if (p.representation == M::NativeRepresentation::INTEGER)
                        text.add("offline native=%lld", static_cast<long long>(p.effectiveNative));
                    else
                        text.add("offline binary32=%.9g", static_cast<double>(p.effectiveFloat));
                    if (p.exactArithmetic && p.representation == M::NativeRepresentation::INTEGER)
                        text.add("; quantization %s%llu/%llu",
                                 p.quantization.errorNegative ? "-" : "+",
                                 static_cast<unsigned long long>(p.quantization.errorNumerator),
                                 static_cast<unsigned long long>(p.quantization.errorDenominator));
                    text.add("; bound %.17g", p.absoluteErrorBound);
                }
            } else {
                text.add(
                    json ? ",\"offline\":true,\"configured\":%s,\"reference_known\":%s,"
                           "\"configuration_generation\":%lu,\"origin_native\":"
                         : "offline configured=%s reference=%s generation=%lu origin=",
                    boolean(view.configured), boolean(view.referenceKnown),
                    static_cast<unsigned long>(view.configuration.binding.configurationGeneration));
                if (view.configured && view.configuration.originKnown)
                    text.add(json ? "\"%lld\"" : "%lld",
                             static_cast<long long>(view.configuration.originNative));
                else
                    text.add("null");
            }
        }
        break;
    }
    case RECOVER: {
        if (count != 1) {
            reject("invalid_arguments");
            return;
        }
        if (now - queuedUs_ > UINT64_MAX - 1000000 || nextOperation_ == UINT32_MAX) {
            reject("time_or_id_exhausted");
            return;
        }
        Operation* op = &operations_[TOTAL_OPERATION_CAPACITY - 1];
        if (op->used) {
            reject("retained_results_full");
            return;
        }
        O::RecoveryId recovery;
        if (!owner_.recover(now, now - queuedUs_ + 1000000, recovery)) {
            reject("recovery_rejected");
            return;
        }
        *op = Operation();
        op->used = op->recovery = true;
        op->json = json;
        op->request = id;
        op->recoveryId = recovery;
        op->id = ++nextOperation_;
        ok();
        text.add(json ? ",\"result\":\"accepted\",\"operation_id\":%lu" : "accepted operation %lu",
                 static_cast<unsigned long>(op->id));
        break;
    }
    case RESULT:
    case RELEASE:
    case CANCEL: {
        uint32_t operationId = 0;
        const bool timing = command == RESULT && count == 3 && equal(line.token(2), "timing");
        if ((count > 2 && !timing) || (command == RELEASE && count != 2) ||
            (count >= 2 && !decimal(line.token(1), operationId))) {
            reject("invalid_arguments");
            return;
        }
        Operation* op = operation(operationId);
        if (!op) {
            if (command == RESULT && count == 1) {
                ok();
                text.add(json ? ",\"result\":\"none\"" : "no retained operation");
                break;
            }
            reject("unknown_operation");
            return;
        }
        if (timing) {
            const MotionStopResult* stopped = op->attachment && op->stop ? op->attachment->stopResult(
                op->stop == 1 ? L::StopKind::HALT : L::StopKind::QUICK_STOP) : nullptr;
            const MotionResult* result = stopped ? &stopped->result :
                op->attachment ? op->attachment->normalResult(op->nativeOperation) : nullptr;
            if (!result || result->id != op->nativeOperation) {
                reject("motion_timing_unavailable");
                return;
            }
            ok();
            text.add(json ? ",\"operation_id\":%lu,\"response_timeout_us\":%lu,\"maximum_age_us\":%llu"
                          : "operation=%lu response_timeout_us=%lu maximum_age_us=%llu",
                     static_cast<unsigned long>(op->id), static_cast<unsigned long>(result->responseTimeoutUs),
                     static_cast<unsigned long long>(result->maximumAgeUs));
            if (op->deadlineSource)
                text.add(json ? ",\"deadline_source\":\"%s\"" : " deadline=%s", op->deadlineSource);
            break;
        }
        if (command == RESULT) {
            if (op->terminal) {
                if (json)
                    text.add("%s", op->terminalRecord);
                else
                    text.add("operation %lu%s", static_cast<unsigned long>(op->id),
                             op->terminalRecord);
            } else {
                ok();
                text.add(json ? ",\"result\":\"pending\",\"operation_id\":%lu,\"command_id\":%lu"
                              : "pending operation %lu command %lu",
                         static_cast<unsigned long>(op->id),
                         static_cast<unsigned long>(op->request));
            }
        } else if (command == RELEASE) {
            const MotionStopResult* oldStop =
                op->attachment && op->stop ? op->attachment->stopResult(op->stop == 1 ? L::StopKind::HALT
                                                                        : L::StopKind::QUICK_STOP)
                                    : nullptr;
            const bool originalMotion =
                op->attachment && (op->stop ? oldStop && oldStop->result.id == op->nativeOperation
                                     : op->attachment->normalResult(op->nativeOperation) != nullptr);
            const bool originalGroup = groupStop_ && groupStop_->result().id == op->nativeOperation;
            const bool originalReadStillPresent = app_.readContext().state != M::ReadState::EMPTY &&
                                                  app_.readContext().operation == op->readOperation;
            const bool originalSettings = settings_ && settings_->retained() &&
                                          settings_->context().operation == op->nativeOperation;
            const bool originalSync = sync_ && sync_->retained() &&
                                      sync_->context().options.generation == op->nativeOperation;
            const bool originalCommissioning =
                commissioning_ && commissioning_->retained() &&
                commissioning_->heldOperation() == op->nativeOperation;
            const bool originalDiscovery =
                device_ && device_->discoveryOperation() == op->nativeOperation &&
                (device_->discovery().active() || device_->discovery().complete());
            const bool originalCapture =
                device_ && device_->evidence() && device_->evidence()->record() &&
                device_->evidence()->record()->plan.id == op->nativeOperation;
            if (runtime_) runtime_->rememberTerminal(*op);
            if (!op->terminal || !op->delivered ||
                (op->motion ? originalMotion &&
                                  (op->stop ? !op->attachment->releaseStop(op->stop == 1
                                                                        ? L::StopKind::HALT
                                                                        : L::StopKind::QUICK_STOP)
                                            : !op->attachment->releaseNormal(op->nativeOperation))
                 : op->groupStop     ? originalGroup && !groupStop_->release()
                 : op->recovery      ? !owner_.releaseRecovery(op->recoveryId)
                 : op->sync          ? originalSync && !sync_->release()
                 : op->commissioning ? originalCommissioning &&
                     ((app_.readContext().kind == L::ReadKind::POSITION_TARGET &&
                       app_.readContext().state == M::ReadState::ACTIVE) || !releaseCommissioning())
                 : op->settings      ? originalSettings && !settings_->release()
                 : op->rpdo          ? !owner_.releaseRpdo(op->rpdoId)
                 : op->nmtId.owner   ? !owner_.releaseNmt(op->nmtId)
                 : op->discovery     ? originalDiscovery && !device_->discovery().release()
                 : op->capture       ? originalCapture && !device_->evidence()->release()
                                     : originalReadStillPresent && !app_.releaseRead())) {
                reject("result_not_releasable");
                return;
            }
            *op = Operation();
            ok();
        } else {
            const MotionStopResult* oldStop =
                op->attachment && op->stop ? op->attachment->stopResult(op->stop == 1 ? L::StopKind::HALT
                                                                        : L::StopKind::QUICK_STOP)
                                    : nullptr;
            const bool replacedMotion =
                op->motion &&
                (!op->attachment || (op->stop ? !oldStop || oldStop->result.id != op->nativeOperation
                                       : !op->attachment->normalResult(op->nativeOperation)));
            const bool replacedGroup = op->groupStop &&
                (!groupStop_ || groupStop_->result().id != op->nativeOperation);
            const bool replacedSettings =
                op->settings && (!settings_ || !settings_->retained() ||
                                 settings_->context().operation != op->nativeOperation);
            const bool replacedSync =
                op->sync && (!sync_ || !sync_->retained() ||
                             sync_->context().options.generation != op->nativeOperation);
            const bool replacedCommissioning =
                op->commissioning &&
                (!commissioning_ || !commissioning_->retained() ||
                 commissioning_->heldOperation() != op->nativeOperation);
            const bool replacedDiscovery =
                op->discovery && (!device_ || device_->discoveryOperation() != op->nativeOperation);
            const bool replacedCapture =
                op->capture &&
                (!device_ || !device_->evidence() || !device_->evidence()->record() ||
                 device_->evidence()->record()->plan.id != op->nativeOperation);
            if (replacedMotion || replacedGroup || replacedSync || replacedSettings || replacedCommissioning || replacedDiscovery ||
                replacedCapture) {
                reject("operation_context_replaced");
                return;
            }
            const bool cancelled =
                !op->recovery && !op->groupStop && !op->terminal &&
                (op->motion          ? !op->stop && op->attachment &&
                                       op->attachment->normalResult().id == op->nativeOperation && op->attachment->cancelNormal(now)
                 : op->sync          ? sync_ && sync_->cancel(now)
                 : op->commissioning ? commissioning_ && commissioning_->cancel(now)
                 : op->settings      ? settings_ && settings_->cancel(now)
                 : op->nmtId.owner   ? owner_.cancelNmt(op->nmtId, now)
                 : op->discovery     ? device_ && device_->discovery().cancel(now)
                 : op->capture
                     ? device_ && device_->evidence() && device_->evidence()->interrupt(now)
                 : op->monitor
                     ? device_ && device_->stopMonitor(now)
                     : app_.readContext().operation == op->readOperation && app_.cancelRead(now));
            if (!cancelled) {
                reject("not_cancellable");
                return;
            }
            ok();
            text.add(json ? ",\"motor_stop\":false" : "local only; motor not stopped");
        }
        break;
    }
    default:
        reject("unknown_command");
        return;
    }
    text.end(json);
    if (!text.valid) {
        error(id, json, name, "record_capacity", control);
        return;
    }
    if (!enqueue(text.bytes, control, id))
        increment(stats_.outputDropped);
}

bool ProbeConsole::readValues(Operation& op, uint64_t now) noexcept {
    const auto& read = app_.readContext();
    if (op.valueCursor >= read.count)
        return true;
    if (ordinaryCount_ == ORDINARY_REPLIES)
        return false;
    bool current = false;
    if (read.kind == L::ReadKind::PROBE) {
        L::ProbeObservation value;
        current = app_.getProbe(now, 1000000, value);
    } else if (read.kind == L::ReadKind::IDENTITY) {
        L::IdentityObservation value;
        current = app_.getIdentity(now, 1000000, value);
    } else if (read.kind == L::ReadKind::CONFIG) {
        L::ConfigObservation value;
        current = app_.getConfig(now, 1000000, value);
    } else if (read.kind == L::ReadKind::POSITION_TARGET) {
        L::DriverObservation value;
        current = app_.getDriver(now, 1000000, value) && value.group == L::DriverGroup::POSITION_TARGET;
    } else if (op.ioSample && read.kind == L::ReadKind::IO_INPUT_CONFIGURATION) {
        L::IoObservation value;
        current = app_.getIo(now, 30000000, value);
    } else if (read.kind == L::ReadKind::STATE) {
        current = true;
        for (unsigned b = 0; b < 6; ++b)
            if (read.blockMask & (1u << b)) {
                L::StateObservation value;
                current = app_.getStateBlock(static_cast<L::StateBlock>(b), now, 1000000, value) &&
                          current;
            }
    }
    const auto& value = read.values[op.valueCursor];
    const char* unit = value.object.index == 0x607a   ? "command-pulses"
                       : value.object.index == 0x6064 ? "native-position-scale-unknown"
                       : value.object.index == 0x606C ? "native-velocity-unit-unconfirmed"
                       : value.object.index == 0x2100 ? "raw-bits"
                       : value.object.index == 0x2101 || value.object.index == 0x2102 ||
                               value.object.index == 0x6041
                           ? "raw-bits"
                           : "raw-code";
    Text text;
    text.start(op.json, op.request, "value", op.command);
    text.add(op.json ? ",\"operation_id\":%lu,\"index\":%u,\"subindex\":%u,\"width\":%u,\"raw\":"
                     : "operation=%lu object=%04X:%02X width=%u raw=",
             static_cast<unsigned long>(op.id), unsigned(value.object.index),
             unsigned(value.object.subindex), unsigned(value.object.widthBytes));
    if (value.valid)
        text.add(op.json ? "\"%lu\"" : "%lu", static_cast<unsigned long>(value.raw));
    else
        text.add("null");
    if (op.ioSample && (value.object.index == 0x2101 || value.object.index == 0x2102))
        text.add(op.json ? ",\"signal\":\"%s\"" : " %s",
                 value.object.index == 0x2101 ? "logical_inputs" : "logical_outputs");
    if (op.json || read.kind == L::ReadKind::POSITION_TARGET) {
        text.add(op.json ? ",\"native_signed\":" : " native_signed=");
        if (value.valid && value.object.representation == L::ReadRepresentation::SIGNED &&
            value.object.widthBytes <= 4 && value.object.widthBytes) {
            const unsigned bits = unsigned(value.object.widthBytes) * 8;
            const int64_t signedValue = value.raw & (UINT32_C(1) << (bits - 1))
                                            ? int64_t(value.raw) - (INT64_C(1) << bits)
                                            : int64_t(value.raw);
            text.add(op.json ? "\"%lld\"" : "%lld", static_cast<long long>(signedValue));
        } else
            text.add("null");
    }
    text.add(op.json ? ",\"unit\":\"%s\",\"current\":%s,\"interpretation\":null,\"earliest_us\":\"%"
                       "llu\",\"latest_us\":\"%llu\""
                     : " unit=%s current=%s interpretation=unknown time=[%llu,%llu]",
             unit, boolean(current && value.valid),
             static_cast<unsigned long long>(value.provenance.earliestUs),
             static_cast<unsigned long long>(value.provenance.latestUs));
    text.end(op.json);
    if (text.valid && enqueue(text.bytes, false, op.request))
        ++op.valueCursor;
    return false; // Terminal follows all value records, in order.
}
void ProbeConsole::captureDiagnostics() noexcept {
    static_assert(sizeof(TraceRecord) == 24, "compact application trace RAM budget changed");
    if (!debug_ || !device_)
        return;
    O::Diagnostic copy;
    // Capture is independent of UART pressure and never progresses the CAN owner.
    for (unsigned n = 0; n < O::CanBusOwner::TRACE_CAPACITY && device_->diagnostic(copy); ++n)
        observeDiagnostic(copy);
}
void ProbeConsole::observeDiagnostic(const O::Diagnostic& copy) noexcept {
    if (!debug_) return;
    if (traceCount_ == TRACE_CAPACITY) {
        increment(traceDropped_);
        return;
    }
    TraceRecord& saved = trace_[(unsigned(traceHead_) + traceCount_) % TRACE_CAPACITY];
    saved.processedUs = copy.processedUs;
    saved.id = copy.frame.id;
    std::memcpy(saved.data, copy.frame.data, sizeof saved.data);
    // Kinds without a frame keep their own fields in the unused bytes (prompt 55): the resync
    // step and channel, the NO_LISTENER edge, the recovery outcome and its causes.
    if (copy.kind == O::DiagnosticKind::RESYNC) {
        saved.data[0] = uint8_t(copy.resync);
        saved.data[1] = copy.channel;
    } else if (copy.kind == O::DiagnosticKind::LISTENER) {
        saved.data[0] = copy.noListener ? 1 : 0;
    } else if (copy.kind == O::DiagnosticKind::RECOVERY) {
        saved.data[0] = uint8_t(copy.recovery);
        saved.data[1] = uint8_t(unsigned(copy.recoveryCauses.busOff) |
                                unsigned(copy.recoveryCauses.receiveLost) << 1 |
                                unsigned(copy.recoveryCauses.txExpired) << 2);
    } else if (copy.kind == O::DiagnosticKind::TX_EXPIRED) {
        saved.data[0] = uint8_t(copy.txId.kind);
        saved.data[1] = copy.txId.sdo.request.channel;
    } else if (copy.kind == O::DiagnosticKind::TERMINAL) {
        saved.data[0] = uint8_t(copy.completion.evidence);
        saved.data[1] = uint8_t(copy.completion.service.outcome);
        saved.data[2] = copy.completion.service.transfer.channel.binding.endpoint.address <= 0xff
                            ? uint8_t(copy.completion.service.transfer.channel.binding.endpoint.address)
                            : 0;
    }
    saved.kind = uint8_t(copy.kind);
    saved.dlc = copy.frame.dlc;
    saved.payloadLength = copy.frame.payloadLength;
    saved.flags = uint8_t(unsigned(copy.accepted) | unsigned(copy.frame.extended) << 1 |
                          unsigned(copy.frame.rtr) << 2 | unsigned(copy.frame.fd) << 3 |
                          unsigned(copy.frame.brs) << 4 | unsigned(copy.frame.esi) << 5 |
                          unsigned(debug_ == 2) << 6);
    ++traceCount_;
}
void ProbeConsole::diagnostic(uint64_t) noexcept {
    captureDiagnostics();
    // Explicit off stops capture, but already copied records still follow its FIFO reply.
    // Publish a diagnostic only into idle transport capacity. A slow sink cannot fill the
    // ordinary reply FIFO with trace lines ahead of the next control reply.
    if (!traceCount_ || ordinaryCount_ || controlCount_ || platform_.stats().outputUsed || !diagnosticOutputReady_)
        return;
    const TraceRecord& copy = trace_[traceHead_];
    M::Frame frame;
    frame.id = copy.id;
    frame.dlc = copy.dlc;
    frame.payloadLength = copy.payloadLength;
    frame.extended = (copy.flags & 2) != 0;
    frame.rtr = (copy.flags & 4) != 0;
    frame.fd = (copy.flags & 8) != 0;
    frame.brs = (copy.flags & 16) != 0;
    frame.esi = (copy.flags & 32) != 0;
    std::memcpy(frame.data, copy.data, sizeof frame.data);
    Text text;
    // Debug is unsolicited and independent of any command's frozen output mode.
    text.start(true, 0, "trace", "debug");
    text.add(",\"kind\":%u,\"can_id\":%lu,\"dlc\":%u,\"accepted\":%s,\"processed_us\":\"%llu\","
             "\"extended\":%s,\"rtr\":%s,\"payload\":\"",
             unsigned(copy.kind), static_cast<unsigned long>(frame.id),
             unsigned(frame.dlc), boolean((copy.flags & 1) != 0),
             static_cast<unsigned long long>(copy.processedUs), boolean(frame.extended),
             boolean(frame.rtr));
    if (!frame.rtr)
        for (unsigned n = 0; n < frame.payloadLength && n < 8; ++n)
            text.add("%02X", unsigned(frame.data[n]));
    // Wire format is retained independently of decoding and controller evidence.
    N::NetworkEvent event;
    const auto* selected = device_->node();
    const bool decoded =
        (copy.flags & 64) && selected && copy.kind == unsigned(O::DiagnosticKind::RX) &&
        bool(N::checkNetworkEvent(frame, selected->route, selected->route.binding,
                                  selected->route.generation, event));
    text.add("\",\"decoded\":%s", boolean(decoded));
    if (copy.kind == unsigned(O::DiagnosticKind::RESYNC))
        text.add(",\"resync_step\":%u,\"channel\":%u", unsigned(copy.data[0]), unsigned(copy.data[1]));
    else if (copy.kind == unsigned(O::DiagnosticKind::LISTENER))
        text.add(",\"no_listener\":%s", boolean(copy.data[0] != 0));
    else if (copy.kind == unsigned(O::DiagnosticKind::RECOVERY))
        text.add(",\"recovery\":%u,\"causes\":{\"bus_off\":%s,\"receive_lost\":%s,\"tx_expired\":%s}",
                 unsigned(copy.data[0]), boolean(copy.data[1] & 1), boolean(copy.data[1] & 2),
                 boolean(copy.data[1] & 4));
    else if (copy.kind == unsigned(O::DiagnosticKind::TX_EXPIRED))
        text.add(",\"tx_kind\":%u,\"channel\":%u", unsigned(copy.data[0]), unsigned(copy.data[1]));
    else if (copy.kind == unsigned(O::DiagnosticKind::TERMINAL))
        text.add(",\"evidence\":\"%s\",\"sdo_outcome\":%u,\"address\":%u",
                 evidenceLabel(static_cast<O::EvidenceClass>(copy.data[0])), unsigned(copy.data[1]),
                 unsigned(copy.data[2]));
    if (decoded) {
        text.add(",\"event_kind\":%u", unsigned(event.kind));
        if (event.kind == N::NetworkEventKind::EMCY)
            text.add(",\"emcy_code\":%u,\"error_register\":%u", unsigned(event.errorCode),
                     unsigned(event.errorRegister));
        else
            text.add(",\"raw_nmt\":%u", unsigned(event.state));
    }
    text.end(true);
    if (text.valid && enqueue(text.bytes)) {
        traceHead_ = uint8_t((unsigned(traceHead_) + 1) % TRACE_CAPACITY);
        --traceCount_;
    }
}
void ProbeConsole::dispatchDevice(const ConsoleLine& line, uint64_t now) noexcept {
    const auto responseTimeout = [&]() {
        M::TimingPolicy policy;
        if (const auto* selected = app_.selected())
            owner_.timing(selected->channel.binding, policy);
        return policy.responseTimeoutUs;
    };
    const char* name = line.token(0);
    const size_t count = line.count;
    const bool json = line.json;
    const uint32_t id = line.id;
    const bool control = equal(name, "sync") && equal(line.token(1), "disarm");
    const auto reject = [&](const char* reason) {
        increment(stats_.invalid);
        error(id, json, name, reason, control);
    };
    const auto rejectStatus = [&](const M::Status& status) {
        error(id, json, name, status.msg ? status.msg : M::errToString(status.code), control,
              status.code, status.detail);
    };
    Text text;
    text.start(json, id, "reply", name);
    const auto ok = [&]() { text.add(json ? ",\"ok\":true,\"status\":\"OK\"" : "OK "); };
    const auto available = [&]() -> Operation* {
        if (nextOperation_ == UINT32_MAX)
            return nullptr;
        for (unsigned slot = 0; slot < OPERATION_CAPACITY; ++slot)
            if (!operations_[slot].used)
                return &operations_[slot];
        return nullptr;
    };
    const auto admit = [&](Operation& op) {
        op.used = true;
        op.json = json;
        op.request = id;
        op.id = ++nextOperation_;
        std::snprintf(op.command, sizeof op.command, "%s", name);
        ok();
        text.add(json ? ",\"result\":\"accepted\",\"operation_id\":%lu" : "accepted operation %lu",
                 static_cast<unsigned long>(op.id));
    };
    const auto deadline = [&](uint64_t& result) {
        result = lineDeadline(line, now - queuedUs_);
        return result > now && result <= uint64_t(INT64_MAX);
    };
    if (equal(name, "sync")) {
        if (!sync_) {
            reject("finite_sync_helper_required");
            return;
        }
        const bool shutdownTrial = commissioning_ && commissioning_->shutdownTrial();
        if (shutdownTrial && (equal(line.token(1), "period") ||
            ((equal(line.token(1), "arm") || equal(line.token(1), "once")) &&
             !commissioning_->shutdownSyncAllowed(now)))) {
            reject("shutdown_trial_allows_one_prime_and_one_after_local_tx");
            return;
        }
        if (count == 2 && equal(line.token(1), "inspect")) {
            ok();
            const auto& observation = owner_.syncObservation();
            text.add(json ? ",\"armed\":%s,\"producer_conflict\":%s,\"retained\":%s,"
                            "\"active\":%s,\"foreign_observed\":%s,\"foreign_serial\":%lu"
                          : "armed=%s conflict=%s retained=%s active=%s foreign=%s serial=%lu",
                     boolean(owner_.syncArmed()), boolean(owner_.syncConflict()),
                     boolean(sync_->retained()), boolean(sync_->active()),
                     boolean(observation.present), static_cast<unsigned long>(observation.serial));
        } else if (count == 2 && equal(line.token(1), "timing")) {
            ok();
            appendSyncTiming(text, json, *sync_);
        } else if (count == 2 && equal(line.token(1), "latency")) {
            ok();
            appendSyncLatency(text, json, *sync_);
        } else if (count == 2 && equal(line.token(1), "arm")) {
            if (!app_.nodeWorkAllowed(0)) { reject("node_unavailable"); return; }
            // SYNC has dispatch priority over an RPDO. Never queue it ahead of a trial marker.
            for (const auto& pending : operations_) {
                if (pending.used && pending.rpdo && (!pending.terminal || !pending.succeeded)) {
                    reject("settle_rpdo_before_sync");
                    return;
                }
            }
            const auto* selected = app_.selected();
            const auto facts = app_.hostInterfaceFacts();
            if (!selected || selected->channel.binding.endpoint.protocol != M::Protocol::CANOPEN ||
                !facts.interfaceKnown || !facts.bitrateKnown || !facts.bitrateBitsPerSecond ||
                facts.interfaceId != selected->channel.binding.endpoint.bus ||
                !owner_.armSync(0x80, now)) {
                reject("configured_canopen_interface_and_exclusive_producer_required");
                return;
            }
            ok();
        } else if (count == 2 && equal(line.token(1), "disarm")) {
            if (!owner_.disarmSync(now)) {
                reject("sync_disarm_rejected");
                return;
            }
            if (sync_->active())
                sync_->cancel(now);
            ok();
            text.add(json ? ",\"motor_stop\":false" : "local only; motor not stopped");
        } else if (count == 3 && equal(line.token(1), "resolve")) {
            uint32_t evidence = 0;
            if (!decimal(line.token(2), evidence) || !owner_.resolveSyncConflict(evidence, now)) {
                reject("explicit_exclusive_producer_evidence_and_retirement_required");
                return;
            }
            ok();
            text.add(json ? ",\"evidence_id\":%lu,\"armed\":false" : "evidence=%lu; disarmed",
                     static_cast<unsigned long>(evidence));
        } else {
            uint32_t periodMs = 10, slots = 1;
            const bool once = count == 2 && equal(line.token(1), "once");
            const bool periodic = count == 4 && equal(line.token(1), "period") &&
                                  decimal(line.token(2), periodMs) && decimal(line.token(3), slots);
            const auto* heldMap = commissioning_ ? commissioning_->rpdo() : nullptr;
            if (periodic && heldMap && heldMap->review.targetTrialRecord) {
                reject("target_trial_requires_one_shot_sync");
                return;
            }
            if (!once && !periodic) {
                reject("finite_sync_arguments_required");
                return;
            }
            if (!app_.nodeWorkAllowed(0)) { reject("node_unavailable"); return; }
            Operation* op = available();
            if (!op) {
                reject("retained_results_full");
                return;
            }
            const auto status = sync_->request(uint64_t(periodMs) * 1000, slots, now);
            if (!status) {
                rejectStatus(status);
                return;
            }
            *op = Operation();
            op->sync = true;
            op->nativeOperation = sync_->context().options.generation;
            if (shutdownTrial) {
                using Phase = ProbeCommissioning::ShutdownPhase;
                commissioning_->shutdownPhase_ = commissioning_->shutdownPhase_ == Phase::READY
                    ? Phase::PRIMING : Phase::FINISHED;
                commissioning_->shutdownGeneration_ = op->nativeOperation;
            }
            admit(*op);
        }
    } else if ((settings_ && settings_->active()) || (commissioning_ && commissioning_->active())) {
        if (equal(name, "host") || equal(name, "useaddr") || equal(name, "probe") ||
            equal(name, "read") || equal(name, "discover") || equal(name, "capture-read") ||
            equal(name, "monitor")) {
            reject("typed_workflow_active");
            return;
        }
    }
    const bool applyingPdo = equal(name, "pdo") && equal(line.token(1), "apply");
    if (equal(name, "sync")) {
        // The complete SYNC branch above uses the ordinary retained operation lifecycle.
    } else if (equal(name, "rpdo")) {
        // Keep the experiment separate from normal controlword settings and sends.
        const bool marker = equal(line.token(1), "marker");
        const bool targetMap = equal(line.token(1), "target-map");
        const bool shutdownMap = equal(line.token(1), "shutdown-map");
        const bool clocked = equal(line.token(1), "shutdown10");
        const bool shutdown = clocked || equal(line.token(1), "shutdown");
        const bool inspect = equal(line.token(1), "inspect");
        const bool sending = marker || shutdown || equal(line.token(1), "send");
        const size_t end = (marker || shutdown) ? 5 : (sending || inspect) ? 4 : (targetMap || shutdownMap) ? 10 : 9;
        const auto keyed = [&](size_t token, const char* key, uint32_t& value) {
            const char* text = line.token(token);
            const size_t length = std::strlen(key);
            if (!text || std::strncmp(text, key, length) != 0)
                return false;
            text += length;
            if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
                uint32_t v = 0;
                const char* p = text + 2;
                for (; *p; ++p) {
                    const char c = *p;
                    const uint32_t digit = c >= '0' && c <= '9' ? uint32_t(c - '0')
                                           : c >= 'a' && c <= 'f' ? uint32_t(c - 'a' + 10)
                                           : c >= 'A' && c <= 'F' ? uint32_t(c - 'A' + 10)
                                                                  : 16u;
                    if (digit > 15 || v > 0x0fffffffu)
                        return false;
                    v = v << 4 | digit;
                }
                if (p == text + 2)
                    return false;
                value = v;
                return true;
            }
            return decimal(text, value);
        };
        uint32_t number = 0, cob = 0, event = 0, fixture = 0, firmware = 0, procedure = 0, authorization = 0;
        L::RpdoControlword word = L::RpdoControlword::QUICK_STOP;
        if (!decimal(line.token(2), number) || number < 1 || number > 4) {
            reject("rpdo_number_1_to_4_required");
            return;
        }
        uint32_t trial = 0;
        if ((marker || targetMap || inspect) &&
            (number != 2 || !keyed(end - 1, "trial=", trial) || !trial)) {
            reject("rpdo2_released_trial_record_required");
            return;
        }
        uint32_t released8050 = 0;
        if ((shutdownMap || shutdown) &&
            (number != 4 || !keyed(shutdown ? 3 : 9, "trial=", trial) || !trial ||
             (shutdown && (!keyed(4, "released8050=", released8050) || !released8050)))) {
            reject("rpdo4_trial_and_fresh_8050_release_required");
            return;
        }
        int32_t pulses = 0;
        if (marker) {
            if (equal(line.token(3), "-1"))
                pulses = -1;
            else if (equal(line.token(3), "1"))
                pulses = 1;
            else if (!equal(line.token(3), "0")) {
                reject("target_marker_must_be_minus_one_zero_or_one");
                return;
            }
        } else if (sending && !shutdown) {
            if (equal(line.token(3), "0006"))
                word = L::RpdoControlword::SHUTDOWN;
            else if (!equal(line.token(3), "000B")) {
                reject("rpdo_send_0006_or_000B_only");
                return;
            }
        } else if (!inspect && !shutdown && ((!targetMap && !shutdownMap && !equal(line.token(1), "configure")) ||
                   !keyed(3, "cobid=", cob) || !keyed(4, "event=", event) ||
                   event > 0xffff || !keyed(5, "fixture=", fixture) || !keyed(6, "firmware=", firmware) ||
                   !keyed(7, "procedure=", procedure) || !keyed(8, "authorization=", authorization) || !fixture ||
                   !firmware || !procedure || !authorization || cob > 0xffff)) {
            reject("rpdo_configure_cobid_event_and_four_review_ids_required");
            return;
        }
        uint64_t cutoff = 0;
        if (count < end || count > end + 1 || !deadline(cutoff)) {
            reject("invalid_workflow_deadline");
            return;
        }
        Operation* op = available();
        if (!op) {
            reject("retained_results_full");
            return;
        }
        // A send follows the setting, whose notice moved the helper's target to the next configuration epoch.
        const bool sameRoute =
            app_.selected() && commissioning_ &&
            (sending ? app_.selected()->channel.clientToServerId == commissioning_->target().channel.clientToServerId
                     : sameReadTarget(commissioning_->target(), *app_.selected()));
        if (!sameRoute || app_.readContext().state != M::ReadState::EMPTY || (settings_ && settings_->active()) ||
            (device_ && (device_->monitoring() || device_->discovery().active()))) {
            reject("exact_externally_reviewed_plan_prerequisites_and_handoff_guard_required");
            return;
        }
        if (inspect) {
            L::ReadOptions options;
            options.responseTimeoutUs = responseTimeout();
            const auto status = app_.requestRpdoInspection(*commissioning_, trial, now, cutoff, options);
            if (!status) {
                rejectStatus(status);
                return;
            }
            *op = Operation();
            op->automatic = true;
            op->readOperation = app_.readContext().operation;
            admit(*op);
            text.end(json);
            if (text.valid)
                enqueue(text.bytes, control, id);
            else
                error(id, json, name, "record_capacity");
            return;
        }
        if (clocked) {
            // The final slot ends at origin + 100 ms. Never send a late replacement RPDO.
            using Phase = ProbeCommissioning::ShutdownPhase;
            if (!sync_ || !owner_.syncArmed() || !commissioning_->shutdownSyncAllowed(now) ||
                commissioning_->shutdownPhase_ != Phase::READY ||
                commissioning_->rpdoPlan_.review.shutdownTrialRecord != trial ||
                !sameReadTarget(commissioning_->target(), *app_.selected()) ||
                !app_.nodeWorkAllowed(0) || cutoff - now <= 100000) {
                reject("need_unused_shutdown_map_armed_sync_and_status_budget");
                return;
            }
            const auto prepared = sync_->request(10000, 10, now);
            if (!prepared) {
                rejectStatus(prepared);
                return;
            }
            *op = Operation();
            op->sync = true;
            op->nativeOperation = sync_->context().options.generation;
            commissioning_->shutdownPhase_ = Phase::PRIMING;
            commissioning_->shutdownGeneration_ = op->nativeOperation;
            admit(*op);
            clocked_.operation = op->id;
            clocked_.deadline = cutoff;
            clocked_.trial = trial;
            clocked_.released = released8050;
        } else if (sending) {
            O::RpdoRequestId sent;
            const M::Status status =
                shutdown ? commissioning_->sendShutdownTrial(trial, released8050, now, cutoff, sent) :
                marker ? commissioning_->sendTargetMarker(trial, pulses, now, cutoff, sent) :
                         commissioning_->sendRpdo(uint8_t(number), word, now, cutoff, sent);
            if (!status) {
                rejectStatus(status);
                return;
            }
            *op = Operation();
            op->rpdo = true;
            op->rpdoId = sent;
            admit(*op);
        }
        if (sending) {
            // The accepted reply is enqueued with every other reply at the end of this function; returning here
            // dropped it, so a client waiting for the reply never saw the frame's terminal (bench run 313).
            text.end(json);
            if (text.valid)
                enqueue(text.bytes, control, id);
            else
                error(id, json, name, "record_capacity");
            return;
        }
        RpdoPlan plan;
        plan.review.scope = L::PdoConfigurationScope::ISOLATED_EXPERIMENT;
        plan.review.fixtureRecord = fixture;
        plan.review.firmwareRecord = firmware;
        plan.review.procedureRecord = procedure;
        plan.review.authorizationRecord = authorization;
        plan.request.number = uint8_t(number);
        plan.request.cobId = uint16_t(cob);
        plan.request.count = 1;
        plan.review.targetTrialRecord = targetMap ? trial : 0;
        plan.review.shutdownTrialRecord = shutdownMap ? trial : 0;
        plan.request.words[0] = targetMap ? L::RPDO_TARGET_POSITION_WORD : L::RPDO_CONTROLWORD_WORD;
        plan.request.transmissionType = targetMap || shutdownMap ? 1 : 255;
        plan.request.eventTimer = uint16_t(event);
        plan.write.responseTimeoutUs = responseTimeout();
        plan.maximumAgeUs = cutoff - now;
        const M::Status status = commissioning_->startRpdo(plan, now, cutoff);
        if (!status) {
            rejectStatus(status);
            return;
        }
        *op = Operation();
        op->commissioning = true;
        op->nativeOperation = commissioning_->heldOperation();
        admit(*op);
    } else if (equal(name, "bitrate")) {
        // Prompt 61, decision 5: reopen this host's controller at an explicitly named bitrate through the
        // owner's recovery, a new transport epoch that invalidates every reservation and node freshness. The
        // drive's bitrate is DIP SW6/SW7 only; nothing here assumes it changed.
        uint32_t bits = 0;
        if (count != 3 || !equal(line.token(1), "reopen") || !decimal(line.token(2), bits)) {
            reject("bitrate_reopen_bits_per_second_required");
            return;
        }
        const HostBitrateCheck check = checkHostBitrate(bits);
        if (check != HostBitrateCheck::SUPPORTED) {
            reject(check == HostBitrateCheck::FIFTY_KBIT ? "bitrate_50k_has_no_dip_setting"
                                                         : "bitrate_125k_250k_500k_or_1m_required");
            return;
        }
        for (const Operation& held : operations_)
            if (held.used) {
                reject("bitrate_reopen_refused_while_work_is_retained");
                return;
            }
        if (!bitrate_.select || owner_.recoveryActive() || app_.readContext().state != M::ReadState::EMPTY ||
            (settings_ && settings_->active()) || (commissioning_ && commissioning_->retained()) ||
            now - queuedUs_ > UINT64_MAX - 1000000 || nextOperation_ == UINT32_MAX) {
            reject("bitrate_reopen_unavailable");
            return;
        }
        uint32_t previous = 0;
        if (!bitrate_.select(bitrate_.context, bits, previous)) {
            reject("bitrate_selection_refused");
            return;
        }
        O::RecoveryId recovery;
        if (!owner_.recover(now, now - queuedUs_ + 1000000, recovery)) {
            uint32_t ignored = 0;
            bitrate_.select(bitrate_.context, previous, ignored); // Undone: no later recovery inherits it.
            reject("recovery_rejected");
            return;
        }
        Operation* op = &operations_[TOTAL_OPERATION_CAPACITY - 1];
        *op = Operation();
        op->recovery = true;
        op->recoveryId = recovery;
        admit(*op);
    } else if (equal(name, "node-setting")) {
        // Prompt 61: one explicit 2203 node setting with every prerequisite named, a restore of the recorded
        // baseline, or one confirmation slot on an exact candidate. Nothing is sent before the library admits it.
        const bool confirming = equal(line.token(1), "confirm");
        const bool restoring = equal(line.token(1), "restore");
        const size_t end = confirming ? 3 : 6;
        uint32_t node = 0, dip = 0, dipState = 0, back = 0;
        const auto record = [&](size_t token, const char* key, uint32_t& value) {
            const char* text = line.token(token);
            const size_t length = std::strlen(key);
            return text && std::strncmp(text, key, length) == 0 && decimal(text + length, value) && value;
        };
        L::NodeSettingCandidate which = L::NodeSettingCandidate::BEFORE;
        if (confirming) {
            if (equal(line.token(2), "requested"))
                which = L::NodeSettingCandidate::REQUESTED;
            else if (!equal(line.token(2), "before")) {
                reject("confirm_before_or_requested_required");
                return;
            }
        } else if (!(restoring ? unsignedDecimal(line.token(2), node) && node <= 127
                               : equal(line.token(1), "set") && decimal(line.token(2), node)) ||
                   !equal(line.token(3), "released-state") ||
                   std::strncmp(line.token(4), "dip=", 4) != 0 || !recordAndState(line.token(4) + 4, dip, dipState) ||
                   dipState > 31 || !record(5, "route-back=", back)) {
            reject("set_or_restore_node_released_state_dip_and_route_back_required");
            return;
        }
        uint64_t cutoff = 0;
        if (count < end || count > end + 1 || !deadline(cutoff)) {
            reject("invalid_workflow_deadline");
            return;
        }
        Operation* op = available();
        if (!op) {
            reject("retained_results_full");
            return;
        }
        // A write may have advanced the helper while the selection still names
        // its exact prior configuration. Never extend this exception to a rebind.
        const auto* held = confirming && commissioning_ ? commissioning_->nodeSetting() : nullptr;
        const bool sameRoute = app_.selected() && commissioning_ &&
            (sameReadTarget(commissioning_->target(), *app_.selected()) ||
             (held && !commissioning_->resumedNode_ && held->effectsPossible &&
              sameReadTarget(held->reservation.target, *app_.selected())));
        if (!sameRoute || app_.readContext().state != M::ReadState::EMPTY || (settings_ && settings_->active()) ||
            (device_ && (device_->monitoring() || device_->discovery().active()))) {
            reject("exact_externally_reviewed_plan_prerequisites_and_handoff_guard_required");
            return;
        }
        M::Status status;
        if (confirming) {
            status = confirmNode(which, now, cutoff);
        } else {
            if (nodes_ && node && node != app_.selected()->channel.binding.endpoint.address &&
                nodes_->slotFor(node) >= 0) {
                reject("node_already_declared");
                return;
            }
            NodeSettingPlan plan;
            plan.review.dipAttestationRecord = dip;
            plan.review.dipState = uint8_t(dipState);
            plan.review.routeBackRecord = back;
            plan.request.node = node <= 255 ? uint8_t(node) : 0; // The library refuses anything above 127.
            plan.request.restore = restoring; // The helper supplies its recorded baseline.
            if (device_)
                plan.reads = device_->readOptions(L::ReadKind::STATE);
            else
                plan.reads.responseTimeoutUs = responseTimeout();
            plan.write.responseTimeoutUs = responseTimeout();
            plan.maximumAgeUs = cutoff - now; // The command's own window, console policy.
            status = commissioning_->startNodeSetting(plan, now, cutoff);
            if (status) nodeConfirmationAvailable_ = false;
        }
        if (!status) {
            rejectStatus(status);
            return;
        }
        *op = Operation();
        op->commissioning = true;
        op->nativeOperation = commissioning_->heldOperation();
        admit(*op);
    } else if (equal(name, "communication") || equal(name, "persistence") || applyingPdo) {
        size_t end = 0;
        if (equal(name, "communication")) {
            if (!equal(line.token(1), "heartbeat") || !equal(line.token(2), "1000")) {
                reject("only_reviewed_heartbeat_raw_0_to_1000");
                return;
            }
            end = 3;
        } else if (equal(name, "persistence")) {
            if (equal(line.token(1), "save") && equal(line.token(2), "parameters"))
                end = 3;
            else if (equal(line.token(1), "restore") && equal(line.token(2), "factory") &&
                     equal(line.token(3), "settings"))
                end = equal(line.token(4), "without-backup") ? 5 : 4;
            else {
                reject("explicit_save_parameters_or_restore_factory_settings_required");
                return;
            }
        } else {
            if (equal(line.token(2), "map3-to-map2"))
                end = 3;
            else if (equal(line.token(2), "timer") &&
                     (equal(line.token(3), "0") || equal(line.token(3), "100")))
                end = 4;
            else {
                reject("only_exact_reviewed_tpdo1_transition");
                return;
            }
        }
        uint64_t cutoff = 0;
        if (count < end || count > end + 1 || !deadline(cutoff)) {
            reject("invalid_workflow_deadline");
            return;
        }
        Operation* op = available();
        if (!op) {
            reject("retained_results_full");
            return;
        }
        // Prompt 57: a save or a restore with nothing armed prepares its own context here.
        const bool selfPrepared = equal(name, "persistence") && commissioning_ &&
                                  commissioning_->kind() == CommissioningKind::NONE;
        if (!commissioning_ || (!commissioning_->armed() && !selfPrepared) || !app_.selected() ||
            !sameReadTarget(commissioning_->target(), *app_.selected()) ||
            app_.readContext().state != M::ReadState::EMPTY || (settings_ && settings_->active()) ||
            (device_ && (device_->monitoring() || device_->discovery().active()))) {
            reject("exact_externally_reviewed_plan_prerequisites_and_handoff_guard_required");
            return;
        }
        M::Status status;
        if (equal(name, "communication")) {
            if (!commissioning_->communication()) {
                reject("wrong_armed_workflow");
                return;
            }
            status = commissioning_->requestCommunication(now, cutoff);
        } else if (equal(name, "persistence")) {
            const auto* c = commissioning_->persistence();
            const auto expected =
                end == 3 ? L::PersistenceKind::SAVE : L::PersistenceKind::FACTORY_RESTORE;
            // Prompt 57: `without-backup` clears the restore's backup guard explicitly; the result names it
            // in guards_off. It applies only to a restore this console prepares.
            const bool withoutBackup = end == 5;
            if (withoutBackup && !selfPrepared) {
                reject("without_backup_applies_to_a_console_prepared_restore");
                return;
            }
            // Prompt 61: counted per node, with the optional cap, before anything is prepared or sent.
            const unsigned node = unsigned(commissioning_->target().channel.binding.endpoint.address);
            if (node < 1 || node > 127) {
                reject("persistence_node_unknown");
                return;
            }
            if (persistenceCap_ && persistenceAttempts_[node] >= persistenceCap_) {
                reject("persistence_cap_reached");
                return;
            }
            if (selfPrepared) {
                // The library's default guards: none for a save, the backup guard for a restore, which this
                // console cannot name a record for; `without-backup` clears that guard instead.
                PersistencePlan plan;
                plan.review.target = commissioning_->target();
                plan.review.kind = expected;
                if (withoutBackup)
                    plan.review.guards = uint8_t(plan.review.guards & ~L::PERSISTENCE_GUARD_BACKUP);
                if (device_)
                    plan.reads = device_->readOptions(L::ReadKind::IDENTITY);
                else
                    plan.reads.responseTimeoutUs = responseTimeout();
                plan.write.responseTimeoutUs = responseTimeout();
                plan.maximumAgeUs = cutoff - now; // The command's own window, console policy.
                // Counted once admitted (fix round f2, O-L6): a command refused before any read keeps the count.
                plan.attemptOrdinal = persistenceAttempts_[node] + 1;
                status = commissioning_->startPersistence(plan, now, cutoff);
                if (status)
                    persistenceAttempts_[node] = plan.attemptOrdinal;
            } else if (!c || c->kind != expected) {
                reject("wrong_armed_persistence_intent");
                return;
            } else {
                status = commissioning_->requestPersistence(now, cutoff);
                if (status)
                    ++persistenceAttempts_[node]; // The armed plan names its own attempt number.
            }
        } else {
            const auto* c = commissioning_->pdo();
            const bool map = equal(line.token(2), "map3-to-map2");
            if (!c ||
                c->request.transition !=
                    (map ? L::Tpdo1Transition::MAP3_TO_MAP2 : L::Tpdo1Transition::EVENT_TIMER) ||
                (!map &&
                 unsigned(c->request.eventTimer) != (equal(line.token(3), "100") ? 100u : 0u))) {
                reject("wrong_armed_pdo_intent");
                return;
            }
            status = commissioning_->requestPdo(now, cutoff);
        }
        if (!status) {
            rejectStatus(status);
            return;
        }
        *op = Operation();
        op->commissioning = true;
        op->nativeOperation = commissioning_->heldOperation();
        admit(*op);
    } else if (equal(name, "io") && (equal(line.token(1), "do") || equal(line.token(1), "60fe"))) {
        error(id, json, name, equal(line.token(1), "do")
                  ? "DO_write_gated_terminal_check_function_addresses_and_codes"
                  : "60FE_write_gated_terminal_check_function_addresses_value_and_mask",
              false, M::Err::UNSUPPORTED);
        return;
    } else if (equal(name, "io") && (equal(line.token(1), "sample") || equal(line.token(1), "assign"))) {
        const bool sampling = equal(line.token(1), "sample");
        const bool configuration = equal(line.token(2), "configuration");
        uint32_t input = 0, function = 0, inverted = 0;
        if (sampling ? count != 3 || (!configuration && !equal(line.token(2), "state"))
                     : count != 5 || !unsignedDecimal(line.token(2), input) ||
                           !unsignedDecimal(line.token(3), function) || !unsignedDecimal(line.token(4), inverted)) {
            reject("io_sample_configuration_or_state_or_assign_DI_FUNCTION_POLARITY");
            return;
        }
        uint64_t cutoff = 0;
        Operation* op = available();
        if (!op || !driveIo_ || !deadline(cutoff) || (settings_ && settings_ != driveIo_->settings())) {
            reject("selected_drive_io_workspace_and_available_operation_required");
            return;
        }
        L::ReadOptions options;
        options.responseTimeoutUs = responseTimeout();
        const M::Status prepared = sampling ? driveIo_->sample(configuration, now, cutoff, options)
                                            : driveIo_->assign(input, function, inverted, now, cutoff);
        if (!prepared) {
            rejectStatus(prepared);
            return;
        }
        *op = Operation();
        if (sampling) {
            op->automatic = op->ioSample = true;
            op->readOperation = app_.readContext().operation;
        } else {
            settings_ = driveIo_->settings();
            op->settings = op->ioAssignment = true;
            op->nativeOperation = settings_->context().operation;
        }
        admit(*op);
    } else if (equal(name, "driver") || equal(name, "io") || equal(name, "control") ||
               equal(name, "tuning") || equal(name, "home") || equal(name, "velocity")) {
        L::ReadKind kind = L::ReadKind::PROBE;
        bool reading =
            equal(line.token(1), "read") || (equal(name, "tuning") && equal(line.token(2), "read"));
        if (reading) {
            if (equal(name, "home"))
                kind = L::ReadKind::HOMING;
            else if (equal(name, "velocity"))
                kind = L::ReadKind::VELOCITY_TARGET;
            else if (equal(name, "driver")) {
                const char* group = line.token(2);
                if (equal(group, "driver"))
                    kind = L::ReadKind::DRIVER;
                else if (equal(group, "soft-limits"))
                    kind = L::ReadKind::DRIVER_SOFT_LIMITS;
                else if (equal(group, "motion-parameters"))
                    kind = L::ReadKind::DRIVER_MOTION_PARAMETERS;
                else if (equal(group, "position-target"))
                    kind = L::ReadKind::POSITION_TARGET;
                else if (equal(group, "halt-option"))
                    kind = L::ReadKind::HALT_OPTION;
                else if (equal(group, "velocity-target"))
                    kind = L::ReadKind::VELOCITY_TARGET;
                else if (equal(group, "homing"))
                    kind = L::ReadKind::HOMING;
                else if (equal(group, "persistence"))
                    kind = L::ReadKind::PERSISTENCE;
            } else if (equal(name, "io")) {
                if (equal(line.token(2), "inputs"))
                    kind = L::ReadKind::IO_INPUT_CONFIGURATION;
                else if (equal(line.token(2), "outputs"))
                    kind = L::ReadKind::IO_OUTPUT_CONFIGURATION;
                else if (equal(line.token(2), "filters"))
                    kind = L::ReadKind::IO_INPUT_FILTERS;
                else if (equal(line.token(2), "command"))
                    kind = L::ReadKind::IO_OUTPUT_COMMAND;
            } else if (equal(name, "control"))
                kind = L::ReadKind::CONTROL;
            else {
                if (equal(line.token(1), "current-holding"))
                    kind = L::ReadKind::TUNING_CURRENT_HOLDING;
                else if (equal(line.token(1), "filter-position"))
                    kind = L::ReadKind::TUNING_FILTER_POSITION;
                else if (equal(line.token(1), "loop-gains"))
                    kind = L::ReadKind::TUNING_LOOP_GAINS;
                else if (equal(line.token(1), "eds-gains"))
                    kind = L::ReadKind::TUNING_EDS_GAINS;
            }
            if (count != (equal(name, "control") || equal(name, "home") || equal(name, "velocity")
                              ? 2u
                              : 3u) ||
                kind == L::ReadKind::PROBE || now - queuedUs_ > uint64_t(INT64_MAX) - 1000000) {
                reject("invalid_native_read_group");
                return;
            }
            Operation* op = available();
            if (!op) {
                reject("retained_results_full");
                return;
            }
            L::ReadOptions options;
            if (device_)
                options = device_->readOptions(kind);
            else
                options.responseTimeoutUs = responseTimeout();
            const auto status = app_.requestOrdinaryRead(kind, now, now - queuedUs_ + 1000000, options);
            if (!status) {
                rejectStatus(status);
                return;
            }
            *op = Operation();
            op->automatic = true;
            op->readOperation = app_.readContext().operation;
            admit(*op);
        } else if (equal(name, "io") &&
                   (equal(line.token(1), "snapshot") || equal(line.token(1), "restore") ||
                    equal(line.token(1), "di") || equal(line.token(1), "polarity"))) {
            const char* action = line.token(1);
            const bool snapshot = equal(action, "snapshot"), restore = equal(action, "restore");
            const bool polarity = equal(action, "polarity");
            uint32_t terminal = 0, value = 0;
            if ((snapshot || restore) ? count != 2
                : count != 4 || !unsignedDecimal(line.token(2), terminal) ||
                      !unsignedDecimal(line.token(3), value) || terminal < 3 || terminal > 6 ||
                      value > (polarity ? 1u : 13u)) {
                reject("io_snapshot_restore_or_single_DI3_to_DI6_edit_required");
                return;
            }
            if (!settings_ || !app_.selected() || !sameReadTarget(*app_.selected(), settings_->target()) ||
                now - queuedUs_ > uint64_t(INT64_MAX) - 1000000) {
                reject("Q20_external_fresh_prerequisites_and_handoff_guard_required");
                return;
            }
            if (snapshot) {
                const M::Status captured = settings_->captureInputs(now);
                if (!captured) {
                    rejectStatus(captured);
                    return;
                }
                ok();
                text.add(json ? ",\"input_snapshot\":true,\"configuration_generation\":%lu"
                              : "captured input snapshot generation %lu",
                         static_cast<unsigned long>(settings_->target().channel.binding.configurationGeneration));
            } else {
                Operation* op = available();
                if (!op) {
                    reject("retained_results_full");
                    return;
                }
                L::InputEdit edit;
                edit.input = uint8_t(terminal);
                edit.kind = polarity ? L::InputEditKind::POLARITY : L::InputEditKind::FUNCTION;
                edit.value = uint16_t(value);
                bool started = true;
                const M::Status requested = restore ? settings_->requestInputRestore(now, now - queuedUs_ + 1000000, started)
                                                   : settings_->requestInputEdit(edit, now, now - queuedUs_ + 1000000);
                if (!requested) {
                    rejectStatus(requested);
                    return;
                }
                if (started) {
                    *op = Operation();
                    op->settings = true;
                    op->nativeOperation = settings_->context().operation;
                    admit(*op);
                } else {
                    ok();
                    text.add(json ? ",\"input_snapshot_restored\":true" : "fresh input image matches snapshot");
                }
            }
        } else if (equal(name, "io") && equal(line.token(1), "stop-input")) {
            // Prompt 62: one terminal to stop (5) or emergency stop (6), the others kept from the fresh
            // input-configuration read; the same volatile write and readback as `io set`.
            uint32_t values[3] = {};
            if (count != 5 || !unsignedDecimal(line.token(2), values[0]) ||
                !unsignedDecimal(line.token(3), values[1]) || !unsignedDecimal(line.token(4), values[2]) ||
                values[0] >= L::STOP_INPUT_TERMINALS || (values[1] != 5 && values[1] != 6) || values[2] > 1) {
                reject("stop_input_di_0_6_function_5_or_6_polarity_0_or_1_required");
                return;
            }
            Operation* op = available();
            if (!op) {
                reject("retained_results_full");
                return;
            }
            if (!settings_ || !app_.selected() ||
                !sameReadTarget(*app_.selected(), settings_->target()) ||
                now - queuedUs_ > uint64_t(INT64_MAX) - 1000000) {
                reject("Q20_external_fresh_prerequisites_and_handoff_guard_required");
                return;
            }
            L::StopInput request;
            request.input = uint8_t(values[0]);
            request.function = static_cast<L::InputFunction>(values[1]);
            request.inverted = values[2] == 1;
            const M::Status status = settings_->requestStopInput(request, now, now - queuedUs_ + 1000000);
            if (!status) {
                rejectStatus(status);
                return;
            }
            *op = Operation();
            op->settings = true;
            op->nativeOperation = settings_->context().operation;
            admit(*op);
        } else {
            uint32_t values[8] = {};
            const bool soft = equal(name, "driver") && equal(line.token(1), "limits");
            const unsigned required =
                equal(name, "io") ? 8 : (equal(name, "driver") && !soft ? 3 : 1);
            if ((!equal(line.token(1), "set") && !soft) || equal(name, "tuning") ||
                count != 2 + required) {
                reject("invalid_complete_settings_candidate");
                return;
            }
            for (unsigned n = 0; n < required; ++n)
                if (!unsignedDecimal(line.token(2 + n), values[n])) {
                    reject("invalid_native_integer");
                    return;
                }
            if ((equal(name, "driver") && !soft &&
                 (values[0] > 3000 || values[1] > 2000 || values[2] > 2000)) ||
                (soft && values[0] > 1) || (equal(name, "control") && values[0] > 2) ||
                (equal(name, "io") && values[0] > 127)) {
                reject("native_settings_range");
                return;
            }
            if (equal(name, "io"))
                for (unsigned n = 1; n < 8; ++n)
                    if (values[n] > 13) {
                        reject("input_function_range_0_13");
                        return;
                    }
            Operation* op = available();
            if (!op) {
                reject("retained_results_full");
                return;
            }
            if (!settings_ || !app_.selected() ||
                !sameReadTarget(*app_.selected(), settings_->target()) ||
                now - queuedUs_ > uint64_t(INT64_MAX) - 1000000) {
                reject("Q20_external_fresh_prerequisites_and_handoff_guard_required");
                return;
            }
            M::Status status;
            if (soft) {
                L::SoftLimitSettings candidate;
                candidate.enable = static_cast<L::SoftLimitEnable>(values[0]);
                status = settings_->requestSoftLimits(candidate, now, now - queuedUs_ + 1000000);
            } else if (equal(name, "driver")) {
                L::DriverSettings candidate;
                candidate.positionSpeedRpm = values[0];
                candidate.rampUpTimeMs = values[1];
                candidate.rampDownTimeMs = values[2];
                status = settings_->requestDriver(candidate, now, now - queuedUs_ + 1000000);
            } else if (equal(name, "io")) {
                L::IoSettings candidate;
                candidate.invertedInputs = static_cast<uint16_t>(values[0]);
                for (unsigned n = 0; n < 7; ++n)
                    candidate.functions[n] = static_cast<L::InputFunction>(values[n + 1]);
                status = settings_->requestIo(candidate, now, now - queuedUs_ + 1000000);
            } else {
                L::ControlSettings candidate;
                candidate.loopMode = static_cast<L::LoopMode>(values[0]);
                status = settings_->requestControl(candidate, now, now - queuedUs_ + 1000000);
            }
            if (!status) {
                rejectStatus(status);
                return;
            }
            *op = Operation();
            op->settings = true;
            op->nativeOperation = settings_->context().operation;
            admit(*op);
        }
    } else if (equal(name, "probe") || equal(name, "read")) {
        L::ReadKind kind = L::ReadKind::PROBE;
        uint8_t mask = 0;
        size_t end = 1;
        if (equal(name, "read")) {
            if (equal(line.token(1), "identity"))
                kind = L::ReadKind::IDENTITY;
            else if (equal(line.token(1), "config"))
                kind = L::ReadKind::CONFIG;
            else if (equal(line.token(1), "state")) {
                kind = L::ReadKind::STATE;
                const char* blocks[] = {"errors", "history",  "monitors",
                                        "status", "feedback", "inputs"};
                unsigned b = 0;
                for (; b < 6 && !equal(line.token(2), blocks[b]); ++b) {
                }
                uint32_t timeout = 0;
                if (b == 6 && count > 2 && !decimal(line.token(2), timeout)) {
                    reject("state_block_required");
                    return;
                }
                mask = uint8_t(1u << (b == 6 ? 3 : b));
                if (b != 6)
                    ++end;
            } else {
                reject("invalid_read_kind");
                return;
            }
            ++end;
        }
        uint64_t cutoff = 0;
        if (count < end || count > end + 1 || !deadline(cutoff)) {
            reject("invalid_arguments");
            return;
        }
        Operation* op = available();
        if (!op) {
            reject("retained_results_full");
            return;
        }
        if (device_ && (device_->monitoring() || device_->discovery().active() ||
                        (device_->evidence() && device_->evidence()->record()))) {
            reject("acquisition_busy");
            return;
        }
        L::ReadOptions options;
        if (device_)
            options = device_->readOptions(kind);
        else
            options.responseTimeoutUs = responseTimeout();
        const M::Status prepared = app_.requestOrdinaryRead(kind, now, cutoff, options, mask);
        if (!prepared) {
            rejectStatus(prepared);
            return;
        }
        *op = Operation();
        op->automatic = true;
        op->readOperation = app_.readContext().operation;
        admit(*op);
    } else if (equal(name, "host") || equal(name, "useaddr")) {
        uint32_t address = 0, subaxis = 0;
        if (!device_ || count < 2 || count > (equal(name, "host") ? 2u : 3u) ||
            !unsignedDecimal(line.token(1), address) ||
            (count == 3 && !unsignedDecimal(line.token(2), subaxis))) {
            reject("configured_device_interface_and_valid_target_required");
            return;
        }
        if (nodes_) {
            const int slot = equal(name,"host") && address < RuntimeNodeTable::CAPACITY ? int(address) :
                             equal(name,"useaddr") ? nodes_->slotFor(address) : -1;
            if (slot < 0 || !nodes_->ensure(unsigned(slot),now)) { reject("unknown_or_disabled_node"); return; }
        }
        const M::Status selected = equal(name, "host") ? device_->selectSlot(address)
                                                       : device_->selectAddress(address, subaxis);
        if (!selected) {
            rejectStatus(selected);
            return;
        }
        ok();
        text.add(json ? ",\"wire_work\":false" : "host selection; no wire work");
    } else if (equal(name, "discover")) {
        if (!device_) {
            reject("configured_device_interface_required");
            return;
        }
        auto& scan = device_->discovery();
        if (count == 2 && equal(line.token(1), "cancel")) {
            if (!scan.cancel(now)) {
                reject("no_active_discovery");
                return;
            }
            ok();
        } else if (count == 2 && equal(line.token(1), "release")) {
            // Correlated operations own release through their normal delivery fence.
            reject("use_release_operation_id");
            return;
        } else if ((count == 2 || count == 3) && equal(line.token(1), "inspect")) {
            if (count == 3) {
                uint32_t ordinal = 0;
                if (!unsignedDecimal(line.token(2), ordinal) ||
                    ordinal >= DiscoveryPlan::CAPACITY ||
                    !scan.result(static_cast<uint8_t>(ordinal))) {
                    reject("no_retained_discovery_finding");
                    return;
                }
                ok();
                findingFields(text, json, *scan.result(static_cast<uint8_t>(ordinal)));
                text.end(json);
                if (text.valid)
                    enqueue(text.bytes, false, id);
                else
                    reject("record_capacity");
                return;
            }
            ok();
            const auto& summary = scan.summary();
            text.add(
                json ? ",\"active\":%s,\"complete\":%s,\"targets\":%u,\"completed\":%u,"
                       "\"services\":%u,\"unresolved_slots\":%u"
                     : "active=%s complete=%s targets=%u completed=%u services=%u unresolved=%u",
                boolean(scan.active()), boolean(scan.complete()), unsigned(summary.targets),
                unsigned(summary.completed), unsigned(summary.servicesAdmitted),
                unsigned(summary.unresolvedSlots));
        } else {
            DiscoveryMode mode;
            if (equal(line.token(1), "passive"))
                mode = DiscoveryMode::PASSIVE;
            else if (equal(line.token(1), "probe"))
                mode = DiscoveryMode::PROBE;
            else if (equal(line.token(1), "identity"))
                mode = DiscoveryMode::IDENTITY;
            else {
                reject("invalid_discovery_mode");
                return;
            }
            uint64_t cutoff = 0;
            uint8_t slots[DiscoveryPlan::CAPACITY] = {};
            if (count < 4 || count > 3 + DiscoveryPlan::CAPACITY || !deadline(cutoff)) {
                reject("explicit_targets_and_deadline_required");
                return;
            }
            for (size_t n = 3; n < count; ++n) {
                uint32_t slot = 0;
                // A target is any configured channel slot; CAPACITY bounds only the count.
                if (!unsignedDecimal(line.token(n), slot) || slot >= N::SdoClient::CHANNELS) {
                    reject("invalid_slot");
                    return;
                }
                slots[n - 3] = static_cast<uint8_t>(slot);
            }
            Operation* op = available();
            if (!op) {
                reject("retained_results_full");
                return;
            }
            const auto options = device_->readOptions(
                mode == DiscoveryMode::IDENTITY ? L::ReadKind::IDENTITY : L::ReadKind::PROBE, false);
            const auto status =
                device_->discover(mode, slots, uint8_t(count - 3), now, cutoff, options);
            if (!status) {
                rejectStatus(status);
                return;
            }
            *op = Operation();
            op->discovery = true;
            op->nativeOperation = device_->discoveryOperation();
            admit(*op);
        }
    } else if (equal(name, "nmt")) {
        N::NmtCommand command;
        if (equal(line.token(1), "start"))
            command = N::NmtCommand::START;
        else if (equal(line.token(1), "stop"))
            command = N::NmtCommand::STOP;
        else if (equal(line.token(1), "preop"))
            command = N::NmtCommand::PRE_OPERATIONAL;
        else if (equal(line.token(1), "reset-node"))
            command = N::NmtCommand::RESET_NODE;
        else if (equal(line.token(1), "reset-communication"))
            command = N::NmtCommand::RESET_COMMUNICATION;
        else {
            reject("invalid_nmt_command");
            return;
        }
        const bool broadcast = equal(line.token(2), "broadcast");
        uint64_t cutoff = 0;
        if (!device_ || count < 3 || count > 4 ||
            (!broadcast && !equal(line.token(2), "addressed")) || !deadline(cutoff)) {
            reject("explicit_canopen_target_scope_and_deadline_required");
            return;
        }
        Operation* op = available();
        if (!op) {
            reject("retained_results_full");
            return;
        }
        N::NmtRequestId native;
        if (!device_->requestNmt(command, broadcast, nextOperation_ + 1, now, cutoff, native)) {
            reject("nmt_admission_rejected");
            return;
        }
        *op = Operation();
        op->nmtId = native;
        admit(*op);
    } else if (equal(name, "network") || equal(name, "heartbeat")) {
        const auto* node = device_ ? device_->node() : nullptr;
        if (count != 1 || !node) {
            reject("current_configured_canopen_binding_required");
            return;
        }
        N::ServiceEligibility eligibility;
        if (!N::serviceEligibility(*node, now, eligibility)) {
            reject("invalid_evidence_time");
            return;
        }
        ok();
        text.add(
            json ? ",\"exact_nmt_known\":%s,\"observed_nmt\":%u,\"requested_present\":%s,"
                   "\"requested_command\":%u,\"transition_pending\":%s,\"ordinary_sdo\":%s,"
                   "\"producer_ms\":"
                 : "exact-nmt=%s observed=%u intent=%s requested=%u pending=%s sdo=%s producer-ms=",
            boolean(eligibility.exactNmtKnown), unsigned(node->nmt), boolean(node->intentPresent),
            unsigned(node->requestedCommand), boolean(node->transitionPending),
            boolean(eligibility.ordinarySdo));
        if (node->producerKnown)
            text.add("%u", unsigned(node->producerTimeMs));
        else
            text.add("null");
        text.add(json ? ",\"heartbeat_seen\":%s,\"emcy_count\":%lu" : " heartbeat=%s emcy=%lu",
                 boolean(node->heartbeat.present), static_cast<unsigned long>(node->emcyCount));
    } else if (equal(name, "pdo")) {
        uint32_t slot = 0;
        if (count != 2 || !unsignedDecimal(line.token(1), slot) || slot > UINT8_MAX) {
            reject("invalid_pdo_slot");
            return;
        }
        const auto* record = device_ ? device_->pdo(static_cast<uint8_t>(slot)) : nullptr;
        if (!record) {
            reject("no_configured_pdo_map");
            return;
        }
        ok();
        text.add(json ? ",\"map_confirmed\":%s,\"sample_qualified\":%s,\"sample_present\":%s"
                      : "map=%s qualified=%s sample=%s",
                 boolean(record->confirmed), boolean(record->qualified),
                 boolean(record->samplePresent));
    } else if (equal(name, "debug")) {
        if (!device_ || count > 2) {
            reject("configured_device_interface_required");
            return;
        }
        if (count == 2) {
            if (equal(line.token(1), "off")) {
                captureDiagnostics();
                debug_ = 0;
            } else if (equal(line.token(1), "raw"))
                debug_ = 1;
            else if (equal(line.token(1), "decoded"))
                debug_ = 2;
            else {
                reject("invalid_debug_mode");
                return;
            }
        }
        ok();
        text.add(json ? ",\"mode\":%u,\"trace_overwritten\":%lu,\"trace_pending\":%u,\"trace_dropped\":%lu"
                      : "mode=%u overwritten=%lu pending=%u dropped=%lu",
                 unsigned(debug_), static_cast<unsigned long>(owner_.stats().traceOverwritten),
                 unsigned(traceCount_), static_cast<unsigned long>(traceDropped_));
    } else if (equal(name, "load")) {
        if (count != 1) {
            reject("invalid_arguments");
            return;
        }
        ok();
        const auto stats = owner_.stats();
        text.add(json ? ",\"rx_frames\":%lu,\"tx_frames\":%lu,\"max_service_gap_us\":\"%llu\""
                      : "rx=%lu tx=%lu max-gap-us=%llu",
                 static_cast<unsigned long>(stats.rxFrames),
                 static_cast<unsigned long>(stats.txFrames),
                 static_cast<unsigned long long>(stats.maxServiceGapUs));
    } else if (equal(name, "monitor")) {
        if (count == 2 && equal(line.token(1), "off")) {
            if (!device_ || !device_->stopMonitor(now)) {
                reject("no_active_monitor");
                return;
            }
            ok();
        } else {
            uint32_t interval = 0, samples = 0;
            uint64_t cutoff = 0;
            if (!device_ || count < 3 || count > 4 || !decimal(line.token(1), interval) ||
                !interval || interval > 60000 || !decimal(line.token(2), samples) || !samples ||
                samples > 16 || !deadline(cutoff)) {
                reject("invalid_finite_monitor_bounds");
                return;
            }
            Operation* op = available();
            if (!op) {
                reject("retained_results_full");
                return;
            }
            const auto status = device_->monitor(uint64_t(interval) * 1000,
                                                 static_cast<uint8_t>(samples), now, cutoff);
            if (!status) {
                rejectStatus(status);
                return;
            }
            *op = Operation();
            op->monitor = op->automatic = true;
            op->readOperation = app_.readContext().operation;
            admit(*op);
        }
    } else if (equal(name, "capture-read")) {
        if (count != 1 || !device_) {
            reject("externally_configured_capture_plan_required");
            return;
        }
        Operation* op = available();
        if (!op) {
            reject("retained_results_full");
            return;
        }
        const auto status = device_->capture(now);
        if (status != EvidenceAdmission::ACCEPTED) {
            reject(status == EvidenceAdmission::READ_EFFECT_UNQUALIFIED
                       ? "Q20_read_effect_unqualified"
                       : "capture_plan_busy_invalid_or_missing");
            return;
        }
        *op = Operation();
        op->capture = true;
        op->readOperation = app_.readContext().operation;
        op->nativeOperation = device_->evidence()->record()->plan.id;
        admit(*op);
    } else if (equal(name, "motion-profile")) {
        if (count != 2 || !device_) {
            reject("configured_device_interface_required");
            return;
        }
        if (equal(line.token(1), "read")) {
            if (now - queuedUs_ > uint64_t(INT64_MAX) - 1000000) {
                reject("invalid_time");
                return;
            }
            Operation* op = available();
            if (!op) {
                reject("retained_results_full");
                return;
            }
            L::ReadOptions options;
            options.responseTimeoutUs = responseTimeout();
            const auto status = app_.requestOrdinaryRead(L::ReadKind::DRIVER_MOTION_PARAMETERS, now,
                                                         now - queuedUs_ + 1000000, options);
            if (!status) {
                rejectStatus(status);
                return;
            }
            *op = Operation();
            op->automatic = true;
            op->readOperation = app_.readContext().operation;
            admit(*op);
        } else if (equal(line.token(1), "restore")) {
            if (!settings_ || !app_.selected() ||
                !sameReadTarget(*app_.selected(), settings_->target()) ||
                now - queuedUs_ > uint64_t(INT64_MAX) - 1000000) {
                reject("fresh_external_restore_plan_and_settings_bridge_required");
                return;
            }
            Operation* op = available();
            if (!op) {
                reject("retained_results_full");
                return;
            }
            const auto status = device_->restoreMotionProfile(*settings_, now, now - queuedUs_ + 1000000);
            if (!status) {
                rejectStatus(status);
                return;
            }
            *op = Operation();
            op->settings = true;
            op->nativeOperation = settings_->context().operation;
            admit(*op);
        } else if (equal(line.token(1), "inspect") || equal(line.token(1), "forget")) {
            if (equal(line.token(1), "forget")) {
                if (settings_ && settings_->retained()) {
                    reject("settings_result_retained");
                    return;
                }
                device_->forgetMotionProfile();
            }
            ok();
            const auto* record = device_->motionProfile();
            if (record)
                text.add(
                    json ? ",\"record_id\":%lu,\"captured_us\":\"%llu\",\"complete_backup\":false"
                         : "record=%lu captured-us=%llu partial-three-field-record",
                    static_cast<unsigned long>(record->recordId),
                    static_cast<unsigned long long>(record->capturedUs));
            else
                text.add(json ? ",\"record\":null,\"restore_available\":false"
                              : "no recorded snapshot; acquisition Q20-gated");
        } else {
            reject("invalid_motion_profile_intent");
            return;
        }
    } else {
        reject("unknown_command");
        return;
    }
    text.end(json);
    if (text.valid)
        enqueue(text.bytes, control, id);
    else
        error(id, json, name, "record_capacity");
}
} // namespace MotorControlCANExample
