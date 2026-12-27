# Shared console contract

Prompts 40-42 implement the shared console in `examples/common/ProbeConsole.*`.
The native entry is `examples/native_probe`; Arduino and ESP-IDF compile these
same sources. Typed device and motion routes use the existing application/owner
and concrete per-axis session. No route grants missing device evidence.

Commands accept printable ASCII and TAB, with CR, LF or CRLF ending a line.
There are at most 831 text bytes (`CONSOLE_LINE_CAPACITY` 832 with its NUL; 255
before prompt 58) and 32 command tokens, plus an optional `@ID` prefix. After
`record load` the rest of the line is one token, kept byte for byte. An ID is decimal 1..4294967295 without a sign. Invalid, truncated,
overlong or overflow-damaged lines are discarded whole before dispatch. A separate
loss latch remains effective after the diagnostic drop counter saturates.
No quoting or shell escape syntax exists. Exact values use the public
`parseExactNumber` grammar: integers, decimals or fractions; no exponent syntax.

Plain commands produce human text. `@17 version` requests JSONL. Every JSON
record identifies `schema:"motorcontrolcan.console/1"`, `protocol:3` and
`profile:"lichuan_c"`. The version reply additionally identifies
`product:"MotorControl-CAN"` and its generated version. The schema identity is
required: this is not wire-compatible with MotorControl-RS protocol 3.

`id` is a request correlation, `operation_id` identifies admitted asynchronous
work, and `command_id` retains that work's original request. They are independent
uint32 JSON integers. Wide signed/unsigned values, exact fraction components,
timestamps and native coordinates are decimal **strings**. Unknown values are
`null`; known booleans and zero remain `false` and zero. No float round trip is
used for an integer. Binary floating previews are explicitly approximate. Inactive exact-error fractions are `null`, never a default zero-error claim.

Local commands return `type:"reply"`, `command`, `ok` and typed `status` (stable Err label).
`detail` is a signed, route-specific code or acknowledgement mask, as described below.
Asynchronous admission returns `result:"accepted"` and an operation ID. The
terminal `type:"terminal"` retains the original `id`, `command_id`, operation ID,
`outcome`, `status` and `uncertain`. Its last field, `message`, is the library
`Status` text for that status (the `msg` diagnostic, never a machine key), in human
and JSON terminals and in `result ID`. It is `null` when the status has none or the
console made the status itself (for example a recovery, sync or group stop). A text
longer than the record's remaining room is cut before a whole character or escape
and ends in `...`; with no room for even that, the field is omitted and every other
terminal field is kept. Bytes above 127 print as `?`. Each admitted operation freezes its human or
JSON format. Other commands cannot change its terminal format. `result ID`
returns the same retained evidence with a fresh lookup `id`, original
`command_id` and operation ID. A terminal's fields are the same JSON fields in both
modes (a human terminal prints them after `operation N`), so a JSON `result ID` of a
human-mode operation is one JSON line (backlog S53). Pending work returns `result:"pending"`.
Release is explicit and requires that the terminal record has been delivered.
Neither a local ID nor a lookup resolves an ambiguous wire response.
Operation IDs belong to one console instance. The S2 bench's `u` can close its
console, but only while that console retains no operation; the next console's
operation IDs start again at 1.

Help and capability lists stream bounded records followed by a final reply.
The canonical compiled inventory specifies grammar, API, capability, side-effect
class, completion shape and owner. Gated rows appear only in `caps`, with the
reason and owner; they are absent from dispatch and working help.

Each complete output record is at most 511 bytes including newline, queued
atomically. Two ordinary, two reserved local-control and one record for each stop kind bound storage.
The platform's 512-byte ring may write a record over multiple turns, retaining
its suffix. Records are never interleaved. Output pressure can refuse an ordinary
command before mutation; whole refused replies are counted. `cancel` and
`recover` have reserved reply capacity; normal and fast stop each have separate capacity. No command executes when its required
reply capacity is exhausted. Terminal results remain retained under pressure.
Owner service runs before console service and never waits for output.
Release waits for every terminal byte to be accepted by the platform callback;
this is a local delivery boundary, not proof that a remote terminal read it.
Asynchronous request IDs stay reserved through explicit release. Immediate reply
IDs are reserved while held in the console, then become reusable when their
complete record is published to the platform queue. Clients wait for the reply
before reusing an ID. A pressure-refused command is never executed or retried.

`stats.counters` has this fixed positional order: `txFrames`, `rxFrames`,
`txRejected`, `rxDropped`, `rxLost`, `unmatchedFrames`, `queueRejected`,
`resultsRejected`, `cancelled`, `timeouts`, `busOffEvents`, `recoveries`,
`traceOverwritten`, `consoleDropped`. All are uint32 JSON integers. The first
13 and the decimal-string `maxServiceGapUs` come from the owner. Since prompt 55
three named owner totals follow `maxServiceGapUs` outside the array, whose order is
unchanged: `markers`, `reuseStopped` and `txExpired` (uint32 JSON integers; human
`markers=`, `reuseStopped=`, `txExpired=`). The positional `repair` array follows
them (human `repair=a,b,c,d,e,f`): `recoveriesStarted`, `recoveriesFailed`,
`rxOverflows`, `abortsSent`, `abortsReceived`, `resyncs`, all uint32. `stats reset`
clears owner totals/high-water marks with their latest-event times, binding
answered/error/miss/failure totals and the per-node abort and resync counters only;
it preserves health streaks, service and presence timestamps, errors, faults,
generations, history, uncertainty, retained results, live buffers and console
pressure counters.

## Local routes

`help [command]`, `version`, `profile list`, `caps`, `config`, `status`,
`health [link|counts]`, `stats [reset|times]`, `drv [bus]`, `memory`, `result [ID]`,
`release ID`, `cancel [ID]`,
`recover`, `bitrate reopen 125000|250000|500000|1000000`, `wiring [di0..di6|do0..do2 unknown|unconnected|connected]`, `axis` and
`prepare` comprise this increment; the `link`, `counts`, `times` and `bus` forms are
prompt 55's (below). The compiled profile inventory lists Lichuan C
only; it claims no detected model, firmware match or hardware qualification.

Bare `config` inspects host facts. Its application-table subcommands are described in the checked startup section. Interface/bitrate configuration comes from the
application, not guessed board settings. `wiring` records host declarations;
labels do not establish terminal existence, function assignment or electrical
level. `stats reset` clears documented counters only. `result` and `release` cover all
tracked operation kinds. `cancel` withdraws cancellable read, settings, commissioning,
discovery, capture or motion work; NMT uses its owner cancellation boundary. It never
cancels a finite velocity (below), stop or recovery. Ordinary sequenced work settles
in-flight evidence before withdrawal; explicit capture interruption retains its stronger
quarantine boundary. Neither is a motor stop. `recover` requests bounded host recovery, with a caller-console policy of
one second, without stopping/resetting/enabling a drive or replaying work.

The offline axis workspace is separate from selected live bindings. It starts
without geometry, origin or reference evidence. `axis config` inspects it;
`axis config set FIELD VALUE [MAXIMUM]` edits `command`, `gear`, `fullsteps`,
`lead`, `encoder-scale`, `encoder-id`, `encoder-basis`, `encoder-polarity`,
`polarity`, `native-limits`, `soft-limits` or `relative-bases`. Optional scales and
soft limits accept `none`. Encoder basis is `motor`, `load` or `linear`; polarity
is -1 or 1. Limits are inclusive exact integers. Display-unit fields from RS are
absent because this common AxisConfig has no such fields. `axis origin INTEGER`
uses the public origin setter and requires a fresh application-supplied stationary
reference; it never fabricates a position observation or clears a drive counter.

```text
prepare absolute VALUE UNIT FRAME [ROUND [MAX_ERROR [RADIAN_ERROR]]]
prepare relative VALUE UNIT FRAME BASIS [ROUND [MAX_ERROR [RADIAN_ERROR]]]
prepare angle VALUE UNIT FRAME PATH TIE [ROUND [MAX_ERROR [RADIAN_ERROR]]]
```

Units: `steps`, `fullsteps`, `counts`, `turn`, `deg`, `rad`, `mm`. Frames:
`native`, `motor`, `load`. Bases: `actual`, `commanded`, `queued`. Paths:
`positive`, `negative`, `shortest`; ties: `reject`, `positive`, `negative`.
Rounding: `exact`, `nearest` (ties to even), `zero`, `floor`, `ceil`.
Nonzero radians need a positive explicit approximation allowance. All conversion,
limit, rounding and reference decisions use the production public Axis/Units APIs.
Each successful offline configuration edit retires the previous origin, reference
and soft limits. Set the final limits after the scale facts. `axis config` streams
a frozen four-part snapshot (geometry, feedback, limits, provenance), then a final
reply. The geometry key is `command_scale`; it cannot shadow envelope `command`. Scale arrays are `[numerator_string, denominator_string, provenance]`,
where provenance is the public `ScaleSource` numeric enum; unknown scales are
`null`. These are host assumptions unless the application supplies stronger facts.

Build and exercise the real native entry without a controller:

```powershell
cmake -S . -B .build/native -G Ninja -DBUILD_TESTING=OFF -DMOTORCONTROLCAN_BUILD_EXAMPLES=ON -DMOTORCONTROLCAN_BUILD_CANOPENNODE=ON -DMOTORCONTROLCAN_CANOPENNODE_DIR="$PWD/experiments/canopen_service_fit/vendor/CANopenNode"
cmake --build .build/native --target native_probe
@('@1 version','@2 axis config set command 1','@3 prepare absolute 9007199254740993 steps native') | Set-Content -Encoding ascii .build/console.txt
.build/native/examples/native_probe/native_probe.exe --console-fake .build/console.txt
```

On Linux the executable has no `.exe` suffix; use `printf '%s\n'` to create
the same ASCII script. [The native README](../examples/native_probe/README.md)
specifies the 4096-byte batch and 64 KiB capture limits. A nonempty script must
end in CR/LF; EOF never completes a potentially truncated command. File/stdout I/O runs
outside the fake owner service loop. In default Arduino/IDF entries the shared
console runs after the owner turn, even with CAN inactive. An explicit test-only
smoke hook keeps exclusive ownership of its own input protocol and bypasses the
console; the separate S2 evidence parser remains a bench facility.

Bare `reset`, `ping`, `ver`, `?`, `health check`, `help advanced`,
`profile ess_rs`, `profile ess_rs enable`, `stop direct` and `motor ...` are
rejected. No raw object access or placeholder device command is accepted.


## Typed device increment (prompt 41)

The inventory in `ProbeConsole.cpp` is authoritative. `help` lists working route
families; `caps` also lists withheld routes with their owner and exact blocker.
A working conditional route can reject missing prerequisites before admission.
It does not acquire a capability merely because the native API was compiled.
The [source audit](audit/PROMPT_41_SOURCES.md) records the refreshed originals.

| Grammar | Application/public path | Effect and completion |
| --- | --- | --- |
| `host SLOT`; `useaddr NODE [SUBAXIS]` | `ProbeDevice::selectSlot/selectAddress`, `ProbeApp::select` | Host selection only; immediate. Slots must already have an explicitly established route/session. Address validation is CANopen-local, 1..127; zero is not an axis. With the CAN runtime attached the line runs on the lane of the node it names, never on the selection it replaces, which a configuration step outside the console can leave one epoch behind (backlog S66). |
| `probe [TIMEOUT_MS]` | `requestOrdinaryRead(PROBE)`, `checkProbe` | One explicit `1000:00` upload; retained asynchronous result. Effects remain unknown under DEC-1. |
| `read identity [TIMEOUT_MS]` | `requestOrdinaryRead(IDENTITY)`, `getIdentity` | Nine explicit fields, no inferred model/firmware qualification. |
| `read config [TIMEOUT_MS]` | `requestOrdinaryRead(CONFIG)`, `getConfig` | Q20 rejection of the complete six-field plan before reservation or traffic. |
| `read state [BLOCK] [TIMEOUT_MS]` | `requestOrdinaryRead(STATE)`, `getStateBlock` | Default STATUS; blocks `status`, `monitors`, `feedback` are DEC-1 accepted. `errors`, `history`, `inputs` require reviewed acquisition and reject ordinarily. |
| `driver read driver\|soft-limits\|motion-parameters\|position-target\|velocity-target\|halt-option\|homing\|persistence` | Finite DriverGroup plan, `getDriver` | Explicit read, Q20-gated before any first field. The console recognizes `halt-option` and refuses it before TX. |
| `io read inputs\|outputs\|filters\|command`; `control read`; `tuning current-holding\|filter-position\|loop-gains\|eds-gains read` | Existing native group plans and typed getters | Q20-gated acquisition; no inferred write permission or units. |
| `driver set RPM UP_MS DOWN_MS`; `driver limits 0\|1` | `ProbeSettings`, `prepareDriverSettings/prepareSoftLimitSettings` | Explicit settings, complete candidate validation and retained readback/partial effects. RPM 0..3000; ramp times 0..2000 ms, not acceleration. |
| `io set POLARITY F0 F1 F2 F3 F4 F5 F6` | `ProbeSettings`, `prepareIoSettings` | Complete DI0..6 configuration: polarity 0..127; all function codes 0..13 explicitly supplied. Code0 does not prove an input disabled. |
| `io stop-input DI 5\|6 0\|1` | `ProbeSettings::requestStopInput`, `LICHUAN_C::prepareStopInput`, `prepareIoSettings` | Prompt 62: one terminal to stop (5) or emergency stop (6) with its polarity bit, the other six kept from the fresh input-configuration read; same volatile write and readback as `io set`. Refused before work for DI above 6, another function, polarity above 1 (`stop_input_di_0_6_function_5_or_6_polarity_0_or_1_required`), a terminal holding origin, a limit or enable, or any undocumented code. The drive's reaction is unmeasured. |
| `stopline status\|stop\|release` | `StopLine::status/stop/release` | Prompt 62, application-fitted line only (`stop_line_not_fitted` otherwise). `stop` always writes and is never refused for reply pressure; `release` raises RUN only from a written STOP with a healthy recent service, two watchdog edges and the readback at run, else refuses with `detail` = `StopLineRefusal`. The reply carries `state`, `cause`, `changed_us`, `driven`, `last_write`, `trips`, `healthy`, `pulse_run`, `permit`. Release never enables, clears a fault or moves. |
| `control set 0\|1\|2` | `ProbeSettings`, `prepareControlSettings` | Explicit native `2500` loop selection, not `6060` motion mode; model/encoder/state prerequisites retained. |
| `motion-profile read\|inspect\|restore\|forget` | Checked three-field `ConfigurationRecord`, `prepareConfigurationRestore`, `ProbeSettings` | Read remains Q20-gated. Inspect/forget are host-only. Restore consumes an exact externally prepared reconciliation, never save or rollback. |
| `discover passive\|probe\|identity TIMEOUT_MS SLOT [SLOT ...]` | Existing `DiscoveryScan` | Select up to `DiscoveryPlan::CAPACITY` configured slots (default `min(channels, 2)`) at the current bitrate. No automatic selection or slot recycling. |
| `discover inspect [ORDINAL]`; `discover cancel` | Retained scan findings/local withdrawal | Cached inspection or withdrawal only. Use `release ID` for the correlated terminal. A probe timeout can leave its channel unresolved. |
| `nmt start\|stop\|preop\|reset-node\|reset-communication addressed\|broadcast [TIMEOUT_MS]` | `CanBusOwner::admitNmt/nmtResult/releaseNmt` | Explicit CANopen network intent. NMT stop is not motor stop. Local TX is never remote acknowledgement or exact-state promotion. |
| `network`; `heartbeat`; `pdo SLOT` | Cached node/service-eligibility/PDO evidence | Immediate, no upload/configuration. Observed state, requested state, serviceability, map confirmation and sample qualification remain separate. |
| `monitor INTERVAL_MS COUNT [TIMEOUT_MS]`; `monitor off` | `ProbeDevice` finite STATUS reads | 1..16 explicit samples; each is checked and streamed before proceeding. Spacing 1..60000 ms. Fixed total cutoff is not renewed by output pressure; off withdraws later fields. |
| `debug [off\|raw\|decoded]`; `load` | Copied owner diagnostics/cached counters | No RX ownership or workload traffic. Decoded traces use the checked heartbeat/EMCY codec; unmatched frames remain raw. Trace overwrite accounting is visible. |
| `capture-read` | Existing externally configured `DeviceEvidence` | Explicit exact acquisition plan, same DEC-1 gate. No CLI experiment-grant or arbitrary object command. |

Read/NMT/scan/monitor timeouts are application policy: default 1000 ms where
optional, explicit range 1..60000 ms, exclusive immutable cutoff. Default per-service
queue/response budgets are 100 ms, clamped to that cutoff. There is no retry.
These are not vendor timing guarantees. Native callers can supply their own
reviewed policies outside this console. Identity defaults to the EDS U16 widths;
a measured U8 specimen needs an explicitly established application width policy,
never automatic width guessing. The application can call `ProbeDevice::setReadOptions`
with its established width/timing policy; overrides are scoped to applicable read kinds.

All settings routes require an attached, stationary `ProbeSettings`, an actual
open `AxisSession` on the selected binding, fresh group/state evidence under its
continuous reservation and the exact owner handoff guard. Motion parameters
and re-application additionally require the actual still-latest acknowledged
`6040=000F`, then the fresh prerequisite observations. The console never enables
a drive to obtain them. Whole-candidate range checks precede even local admission;
core APIs recheck model, state, freshness, reservation and cross-field rules.
The generic settings routes still require externally acquired prerequisites and
any exact upload grant required by the channel. The selected firmware axis also
supports the finite DI sampling and assignment commands below. Changing a setting withdraws its
configuration generation at possible TX, migrates the owner only after exact
terminal retirement and retains acknowledged prefixes on failure. `finishBinding`
is explicit application work; result release cannot reconcile an uncertain route.

`2102` bits0..2 are logical monitor evidence, not `60FE` output commands or
measured electrical levels. Observed `6061` is distinct from requested `6060`.
DO address/function/filter conflicts, `60FE` terminal identity, unresolved tuning
units and `2201` scope remain capability gates; there is no raw fallback. Host
selection never writes `2203`. Bitrate changes are physical commissioning work,
not an inferred software object.

Device read JSONL adds `type:"value"` records before its retained terminal:
`operation_id`, decimal `index`/`subindex`, byte `width`, exact decimal-string
`raw` or null, `native_signed` string only for reviewed signed representation,
explicit `unit`, checked `current`, unknown `interpretation:null`, and original
`earliest_us`/`latest_us` strings. Partial/invalidated raw history is labelled
noncurrent. A block is not an atomic multi-object snapshot; its separate bounds
remain visible. `current` uses a one-second original-evidence age policy at output,
so backpressure can make a successful read historical without rewriting success.

Discovery publishes `type:"finding"` with operation/ordinal, address,
`outcome_code` (`DiscoveryOutcome`), `confidence` (`DiscoveryConfidence`),
`binding_current`, `unresolved`, `suspected_duplicate` and the nine raw identity
strings/nulls in typed source order. Currentness describes scan completion, not
future freshness. `discover inspect ORDINAL` retrieves the same retained facts.
If the owner refuses a field, that target keeps `admission` and `step`.
Its classification is `LOCAL_REJECTION` unless a scan stop takes precedence.
The aggregate scan terminal keeps its own disposition.
One valid reply never proves a duplicate-free bus or a supported model.
Discovery preserves the explicit host selection, including an unselected app, throughout
the scan. Its retained `DISCOVERY_FINISHED` terminal and `result ID` include independent
`cancelled`, `interface_changed` and `deadline_exhausted` booleans from the frozen scan
summary. A passive scan normally ends at its finite deadline, so `deadline_exhausted`
alone does not mean failure; each finding retains its own presence/no-response outcome.
Passive discovery also accepts an already configured network-only slot: it needs
no SDO session and invents none. Active discovery and host selection require an
actual configured SDO channel/fresh-session premise.

Capture streams typed values and terminal `acquisition_id`, `evidence_lost`,
`traffic_count`, `dropped_traffic`. Full raw traffic/review metadata stays in the
existing application-owned `AcquisitionRecord`; a short console record does not
replace retained bench evidence. During acquisition it remains the sole diagnostic
drain, so debug cannot steal its copies. Unsolicited debug is always JSONL with
`id:0`, `type:"trace"`; this does not change any operation's frozen output mode.
Only checked heartbeat/EMCY fields are decoded; an unknown frame is
`decoded:false`. These observations never qualify a drive watchdog or motion.

The application copies at most 24 owner diagnostics per console turn into 80
compact records (24 bytes each), independently of UART pressure. Serialization
emits at most one per turn and keeps one ordinary reply slot free. `debug off`
captures the bounded remaining owner tail, stops intake, and continues emitting
copied records. Its ordinary FIFO reply reports `trace_pending` (0..80 copied
records following that reply), cumulative `trace_dropped` for the application
buffer, and the existing owner `trace_overwritten` counter. Already enqueued
trace lines precede the reply. `drained()` includes the copied tail. Counters
expose loss; they do not establish electrical completeness or physical timing.
Previously buffered owner diagnostics can appear after tracing is enabled.
The [runner contract](runners.md) explains bounded tail collection and failures.

Settings terminals include `confirmed_mask`, `changed_mask` and `effects_possible`
independently of `uncertain`, native abort and the original operation outcome.
Settings and communication/persistence/PDO terminals also retain `native_outcome_code`
(the public `ReadOutcome` enum value) and signed `status_detail` (the original
`Status::detail`). These distinguish cancellation, invalidation and service timeout
even when the route's summary outcome and `detail` mask are identical. Both survive
`result ID`; they do not reinterpret the unsigned `abort_code` as a signed detail.
An optional capture collector must belong to the same app/owner graph as `ProbeDevice`;
a mismatched graph refuses attachment and capture before any work is admitted.
Q20 rejection returns `UNSUPPORTED` and the typed read detail, not a protocol abort
or application-health failure. Parsing errors remain `ILLEGAL_VALUE`.

Correlation/result capacity and the two ordinary/two reserved-control reply slots
are checked before admission. Ordinary retained capacity is twice the configured
axis count and is advertised in `version`; no unread
terminal or uncertainty is evicted. While monitoring, the binding and exact sample
operation are frozen; competing read/discovery/selection cannot take the gap
between samples. Local cancellation lets an already transmitted ordinary read
settle, then withdraws the rest. Explicit diagnostic experiment interruption
retains its stronger current-service interruption/quarantine behavior.
Inactive firmware recovery terminates honestly without starting/restarting a
controller or undoing explicit stop.

Native fake invocation (no hardware):

```text
@1 host 0
@2 probe 20
@3 result 1
@4 release 1
@5 read identity 20
@6 release 2
@7 read config 20
```

The first probe emits one value and SUCCESS; identity emits nine values and
SUCCESS. The last command returns Q20/UNSUPPORTED without traffic. These exact
routes run in `console_protocol_test.py` against the native executable. The fake
supplies one clearly synthetic configured slot; real firmware must establish its
actual route/session and width evidence separately. The optional firmware
[boot recipe](firmware_examples.md#checked-startup-application-settings-and-reset-history)
can open CAN and read drives even before a console command arrives.


## Explicit reviewed commissioning

`communication heartbeat 1000 [TIMEOUT_MS]` consumes an externally armed,
pristine `CommunicationContext`, prepared at the same supplied time and immutable
cutoff. It supports only native raw0 to1000. `persistence save parameters
[TIMEOUT_MS]` and `persistence restore factory settings [without-backup] [TIMEOUT_MS]` consume an
armed matching `PersistenceContext`; a wrong intent rejects before owner
admission. With nothing armed (prompt 57) the console prepares its own context
through `ProbeCommissioning::startPersistence`: fresh identity, STATUS/MONITORS and
`MOTION_PARAMETERS` reads, then the library's preparation with its default guards.
A save is admitted with every review guard off and the result names them; a
restore keeps its backup guard and is refused before any read, unless the explicit
`without-backup` clears it, which the terminal records in `guards_off` (31: every
guard off); the option is refused for an armed context. A factory restore, armed or
self-prepared, is refused before any download unless the context's MONITORS read
reports 2100 released (`STATE`, "factory restore refused unless 2100 reports
released"; fix round f2, the evidence report's S5 condition). A failed read or
preparation is the terminal `PERSISTENCE_PREPARATION_FAILED`, nothing written. The
per-node persistence counter (`ProbeConsole::persistenceAttempts`) counts only
admitted commands: one refused before its first read or request keeps the count. `pdo apply map3-to-map2 [TIMEOUT_MS]` or `pdo apply timer 0|100
[TIMEOUT_MS]` consume only the corresponding exact TPDO1 preparation, not a map
editor. `pdo SLOT` remains cached inspection. All three require an attached
`ProbeCommissioning` sharing the actual axis/session/current target and the exact
owner handoff guard. One armed native plan does not authorize a different route,
value, time, reservation, fixture or persistence intent.

Prompt 61 host bitrate: `bitrate reopen 125000|250000|500000|1000000` reopens this host's controller
through the attached `ConsoleBitrateSource` and the owner's `recover`. The host interface's bitrate fact
changes only after the controller restarted at the new rate (`TwaiAdapter::startedEpoch`); a failed reopen
leaves the old fact. That is a new transport epoch:
reservations, node freshness and bound records from the old one stop matching, so the operator rebinds and
reads identity again. It is refused before any selection or open for 50000 (`bitrate_50k_has_no_dip_setting`),
for any other value, while any operation is retained, or without a source. The terminal is the recovery's
(`RETIRED`, `TIMEOUT`, `FAILED`) under the command `bitrate`. It never sets a drive's bitrate: the drive uses
DIP SW6/SW7 (see [commissioning](commissioning.md#changing-the-can-bitrate-prompt-61)).

Prompt 61 RPDO setting and host RPDO send, through `ProbeCommissioning`:

| Command | API | Contract |
| --- | --- | --- |
| `rpdo configure 1..4 cobid=ID event=RAW fixture=R firmware=R procedure=R authorization=R [TIMEOUT_MS]` | `startRpdo`, `checkRpdoConfiguration`, `prepareRpdoConfiguration` | Name every field. Supply four nonzero review records, a decimal or `0x` identifier and a raw event timer. The console uses type 255 and `6040:00` U16 only. The [identifier check and write sequence](canopen_services.md#lichuan-rpdo-configuration-and-one-host-rpdo-frame-prompt-61) require Pre-operational, the application's peer list and eight live local COB-ID uploads. A collision, stale selected word or unsupported selected ID ends preparation before any write. Disable on the old ID first when changing a valid route. Each of seven or eight downloads and five verification reads gets one grant. `RPDO_READBACK_MATCHED` confirms the current setting. Nothing is saved. After the configuration generation changes, acquire fresh reads and an acknowledged controlword before requesting a normal stop. |
| `rpdo target-map 2 cobid=ID event=1000 fixture=R firmware=R procedure=R authorization=R trial=R [TIMEOUT_MS]` | `prepareRpdoConfiguration` | Isolated released CL86-C only. Same collision checks and full readback as configure, with type 1, identifier 0x300 + node and only 607A. Keep the result held. |
| `rpdo inspect 2 trial=R [TIMEOUT_MS]` | `requestRpdoInspection` | On the held target trial only, grant one reviewed 607A upload and return the signed marker. SYNC must be disarmed. Ordinary polling stays closed under Q20. |
| `rpdo marker 2 -1\|0\|1 trial=R [TIMEOUT_MS]` | `prepareRpdoTargetMarker` | The matching trial and fresh Operational heartbeat are required. No controlword or automatic SYNC. Await the local terminal and inspect the target separately. See the [experiment](sync.md#target-only-experiment). |
| `rpdo shutdown-map 4 cobid=ID event=1000 fixture=R firmware=R procedure=R authorization=R trial=R [TIMEOUT_MS]` | `prepareRpdoConfiguration` | [Isolated Shutdown trial](sync.md#shutdown-trial). Released CL86-C, type 1, 0x500 + node, 6040 only. Hold the confirmed result. |
| `rpdo shutdown 4 trial=R released8050=R [TIMEOUT_MS]` | `sendShutdownTrial`, `prepareRpdoShutdownTrial` | One 0006 on that trial's Operational route. Supply the record of fresh post-map release and standstill. Wait for local TX. No stop, enable, start or automatic SYNC. |
| `rpdo shutdown10 4 trial=R released8050=R [TIMEOUT_MS]` | `ProbeSync`, `sendShutdownTrial`, `requestOrdinaryRead` | [Ten-millisecond Shutdown check](sync.md#ten-millisecond-shutdown-check). Explicitly arm first. Ten confirmed SYNCs, disarm, one 0006, then a status read on local TX. One retained result. No start edge or later automatic SYNC. |
| `rpdo send 1..4 0006\|000B [TIMEOUT_MS]` | `sendRpdo`, `prepareRpdoControlword`, `CanBusOwner::admitRpdo` | One frame on the stored COB-ID, length 2, the word little-endian. It is refused before TX unless the held setting of that number was confirmed controlword-only by readback on this binding and node epoch and its reservation is still current, so a boot-up after `rpdo configure` refuses it; the drive's own RPDO1 motion map is never used. The owner admits only an RPDO-range identifier with a matching length; until the SDK submission a boot-up or the cutoff withdraws the frame unsent. `LOCAL_TX_NOT_DRIVE_ACCEPTANCE` is controller evidence only, never drive acceptance. The frame is never repeated. `000B` is the trial's word; `0006` requests Shutdown. Only the separate [type-1 trial](sync.md#shutdown-trial) observed a response on node 1. Do not rely on Shutdown for stopping motion. On any problem use the urgent SDO quick stop. |

For an RPDO configuration terminal, `detail` retains the download
acknowledgement mask. `confirmed_step` is the last download or matching
verification read accepted in time. An acknowledgement processed at the
deadline can still appear in the mask. `failed_step` identifies where the
sequence failed. Both use one-based steps after the identifier sweep, with zero
for none. `effects_possible` records whether a write could have left.
A matched readback can therefore report possible effects with
`uncertain:false`. Never replay an interrupted configuration automatically.

Prompt 61 node setting, prepared by the console itself through `ProbeCommissioning`:

| Command | API | Contract |
| --- | --- | --- |
| `node-setting set NODE released-state dip=RECORD:STATE route-back=RECORD [TIMEOUT_MS]` | `startNodeSetting`, `prepareNodeSetting` | Every prerequisite is named, or the line is refused before any read: the node 1..127, `released-state` (the helper takes a fresh STATUS/MONITORS read of this boot, which must report released), the operator's DIP attestation (a nonzero record, then the attested SW1-5 state: 0 all OFF, 1..31 the DIP node) and a nonzero route-back record. Node 0, the current node, a node of a configured SDO channel, an enabled or alarmed drive and a stale read end as `NODE_SETTING_PREPARATION_FAILED` before the 2203 workflow begins. Then one 2203 baseline read, one 2203 download and one readback on the original route, the readback at the next configuration epoch; the helper grants each transfer once. A failed baseline read ends it before the write. The terminal adds `restore`, `dip_state`, `node` and `baseline_raw` (null when unread). `NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN` (detail: the raw readback) means the old route stored the value; it is not activation, and whether activation needs a restart or a save is unknown. `NODE_SETTING_FAILED` keeps a lost reply uncertain; nothing is resent. |
| `node-setting restore VALUE released-state dip=RECORD:STATE route-back=RECORD [TIMEOUT_MS]` | `startNodeSetting`, `prepareNodeSetting` (`NodeSettingRequest::restore`) | Writes back the 2203 baseline of the last released `set` (`recordedNodeBaseline`, RAM only; an application may keep it for the same drive and give it to a later idle helper with `adoptNodeBaseline`, as the S2 bench console does after checking the axis and binding generation), VALUE 0..127, 0 included, with the same prerequisites, baseline read, single write and readback. Refused before any read without a baseline for this binding; refused at preparation (`NODE_SETTING_PREPARATION_FAILED`, before any TX) for a VALUE other than the recorded one, another bus, a drive at neither the recorded node nor that setting's requested node, or a nonzero VALUE that is another configured node. A restore never replaces the recorded baseline with another value. Releasing a restore that ended `NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN` (written once and read back equal on the original route) retires it (`nodeBaselineRetired`, 2026-12-11): nothing is left to write back, so a further restore is refused before any read until a released `set` records a new baseline or an idle helper adopts one, and an application that keeps a copy drops it (the S2 bench console removes its entry when the helper is detached). A failed or uncertain restore keeps the baseline. `confirm requested` is refused for a restored 0. |
| `node-setting confirm before\|requested [TIMEOUT_MS]` | `confirmNodeSetting`, `prepareNodeSettingConfirmation` | Each slot has a new operation and deadline. At most two read-only 2203 uploads per write, including timeouts. `before` uses the original route. For `requested`, release the write and any earlier results, explicitly rebind the same table axis, select the candidate and check `read identity` on the isolated peer. Refused on a restored zero or if retirement or identity fails. `NODE_ANSWERED_ON_BEFORE` and `NODE_ANSWERED_ON_REQUESTED` report the raw value in detail. `NODE_NOT_ANSWERED` reports the slot failure. Original write uncertainty survives either result. See [confirmation](commissioning.md#confirming-a-node-setting). |

The ordinary console has no arming/grant command. The application must acquire
Q20 baselines under its separately reviewed finite procedure and run the actual
public preparation with the source/model/NMT/backup prerequisites. The bridge
copies the prepared context, rechecks current owner/native conditions before
starting it, and pauses after each terminal and before next-epoch readback so the
external application can supply exact one-use permissions. It mints none.
Without those premises the command returns an actionable local gate; it does
not transmit a guessed alternative. Construction, selection and recovery never
arm or request these workflows.

Communication completion retains `write_acknowledged`, `readback_matched`,
`restart:null` and `persistent:null`; matching raw readback is not effective timing
or persistence proof. Persistence reports `ACKNOWLEDGED` only for the native SDO
acknowledgement, `execution_code` (`ActionExecution`), `attempts`,
`durability_known:false`, and `restart:null`. Failed intent and uncertainty remain
unchanged by later independent native `verifyPersistence`. No automatic power
cycle, NMT reset, retry, save or factory restore follows any failure. PDO terminals
retain `acknowledged_mask`, `map_confirmed` and `samples_qualified:false`; confirmed
map contents cannot qualify delayed same-route samples or install a live map by
side effect. The application must use the separate reviewed map/provenance API.

The optional bridge has three fixed concrete context members and uses only one
at a time; it is not an installed settings catalogue or controller engine. Source
conflicts still gate DO actions, arbitrary tuning, node/route activation, bitrate,
LSS, general remapping and restart/durability claims. A software-capable native
workflow is distinct from default-console availability and physical qualification.


Inventory effect/completion describes the maximum effect of a route family.
The table distinguishes cached inspection/local withdrawal from explicit wire
variants, for example `pdo SLOT` versus `pdo apply ...`. Conditional capability
errors leave owner admission IDs and queued work unchanged. Helper attachments
validate actual owner/store/session object identity, not just equal numeric binding
fields. Requests additionally match selected node epoch and both configured COB
IDs. Retained operations fence native-context identity even when external host
code releases/replaces a context; an old cancellation never cancels its replacement.


Compiled matching capabilities are `can_match_exact_model` and
`can_match_firmware` booleans. Actual `model_match` and `firmware_match` are
separate nullable observations: unavailable matching capability never means a
measured mismatch. The current compiled family reports both capabilities false
and both observations null.

## Application I/O and watchdog

The Arduino and ESP-IDF examples run these commands on the CAN owner. Board GPIO numbers, levels, timing,
logical axis IDs and fitted peripherals come from the firmware board configuration. Output inspection reports
the last known software-controlled level. Electrical response needs a measurement.

| Command | Result |
| --- | --- |
| `watchdog status` | Shows the configured SP706REN-L/TR minimum timeout, RUN/WDI/WDO pins, RESET-to-EN, WDO-to-MR, WDO readback, reset indication, trial mode and line state. `dip_unobserved` identifies an unobservable dip when the MCU survives without RESET-to-EN or WDO feedback. `frozen_run_pulses` identifies wiring where a frozen MCU can hold RUN high after WDO pulses. |
| `watchdog test` | An attended trial latches STOP and withholds WDI edges while leaving WDI driven. Observe the actual hardware trip. |
| `watchdog high-z` | Drops RUN, then disconnects WDI and its internal pulls. Floating WDI disables the SP706 timer and can raise WDO. |
| `watchdog freeze` | Requires an already released line and a wiring configuration able to hold STOP. Spins the owner task with the output latches unchanged. The operator observes the hardware trip and reset. The frozen task cannot deliver an ordinary terminal reply. |
| `watchdog resume` | Ends an attended hold or high-impedance test. Healthy CAN passes can feed WDI again. Explicitly request `stopline release` to raise RUN after recovery. |
| `board-io input stop\|permit\|limit0\|home0\|limit1\|home1` | Shows fitted, known, raw and debounced active states. The stop button requests a fast group stop and drops RUN. Limit and home switches request a fast stop on their board-mapped logical axis. An open permit blocks enable. |
| `board-io output relay\|brake0\|brake1\|ready\|moving\|fault\|can` | Shows whether the output is fitted and its last known active state. For a brake, active means release energized. Ready, moving, fault and CAN health LEDs follow the owner's observations. |
| `board-io relay on\|off` | Explicitly controls the motor-supply relay. Off at boot. An off request engages fitted brakes first and refuses while the configured engagement interval is still running. |
| `board-io brake SLOT engage\|release` | Slot 0 or 1 maps through the board's logical axis ID. Engage de-energizes the release coil. Release requires a clear stop button and switches, an active permit, the relay on if fitted, and a fresh enabled-axis report. |
| `io sample configuration\|state` | Reads the complete input configuration or the STATUS and MONITORS groups on the selected drive. The state sample labels `2101` logical inputs and `2102` logical outputs. Values include their original acquisition times. |
| `io assign DI FUNCTION POLARITY` | Applies one explicit volatile assignment with full register readback. Use DI 0..6, function 1 (origin), 2/3 (positive/negative limit) or 5/6 (stop/emergency-stop), and polarity 0 (default) or 1 (reversed). |
| `io do`, `io 60fe` | Refuse writes with the gate for terminal verification, function addresses and codes, or output value and mask. Both paths emit zero CAN frames. |

Use the four watchdog trial commands only on the wired, attended fixture with the trial firmware. A reset boots at
STOP. A restored supply, resumed WDI, reclosed permit or relay change never enables the drive, clears a fault or
starts motion. The board's normally closed stop button must be clear before `stopline release`.

For brake release, keep the successful `io sample state` result retained while issuing `board-io brake SLOT release`.
The observed status and monitor fields must be current for the mapped axis and newer than the last controlword
handoff and fitted relay change. Motion waits for the configured brake-release interval. Before removing torque,
use `board-io brake SLOT engage` and allow the configured engagement interval. A refused disable or relay request
can be issued again explicitly after that interval.

For a DI assignment, first sample configuration and state, inspecting and releasing each operation ID. The
configuration age limit is 30 s. The state acquisition must have started within the last second. Each new edit needs
fresh evidence on the same open reservation. The selected terminal cannot silently replace or reverse an existing
origin, limit, enable or stop. Terminal readback describes the stored assignment. The physical response to the
switch remains a separate trial. [DI assignments and readback](io_settings.md#sampling-and-assigning-inputs-from-upper-firmware)

For a mapped switch, `edge_us` records the first sample of its stable assertion. `request_us` records the local stop
request and `token` identifies an admitted request. `tx_report_us` requires a confirmed local transmission.
`terminal_us` can record a refusal or a failed delivery. Only observed standstill supplies `standstill_us` and an
edge-to-standstill `latency_us`. Unknown timestamps appear as null. Each contact shows its latest assertion.
Record the bus/task load with each latency and compare it with the optional board `budget_us`. A busy service,
queued stop, bus arbitration or failed delivery changes the result. [Board configuration and wiring](firmware_examples.md#upper-firmware-inputs-outputs-and-external-watchdog)

## Switch-ready inputs and limits

These routes use the selected attached axis. `io inputs` shows the seven raw
function codes, application wiring (0 unknown, 1 unconnected, 2 connected),
polarity, effective `2101`, raw `60FD` and original ages. Missing or expired
observations appear as null. `io wiring 1 unconnected` declares wiring locally.
`limits status` reports drive state, the host window and both guards.
`limits guard on|off` changes the per-axis input-limit guard, on by default.
`limits travel on|off` changes the optional velocity travel guard, off by default.
Accepted finite motion reports `input_guard_off`; guarded velocity also reports
the exact decimal string `travel_poll_increments`. `home check 17|18|24|29`
checks current switch and soft-limit facts without admitting any work.

`axis config set soft-limits MIN MAX` uses inclusive integer absolute command
increments. With a live attachment it changes the host window under the
stationary axis policy. `axis config set soft-limits none` removes it.
An application supplies reviewed acquisitions through
`ProbeMotion::setLimitPrerequisites` when ordinary Q20 policy gates them.
It must also provide the current typed state. These commands create no
new acquisition permission.

On the S2 bench, [refresh the snapshot](../examples/s2_bench/README.md#refresh-motion-evidence)
after route recovery or a PDO configuration change. Arming uses the
operation's own age cap when copying limits. A failed transfer cannot
revive an old copy. The motion request still needs current effective
levels and soft-limit evidence.

With an attached settings bridge, `io snapshot` captures the current checked
input image. `io di DI CODE` and `io polarity DI 0|1` change a single allowed
DI3–DI6 field. `io restore` advances one differing field and its matching
readback. Release the terminal and supply fresh state and a matching full
configuration before another step. A lost write acknowledgement leaves the
baseline retained for explicit reconciliation. See the [DI rules](io_settings.md#motion-input-facts-and-reversible-di-edits).

On the S2, an unresolved DI edit holds new bench work. `Ti` can read the
affected node's snapshot. An explicit stop on either node still uses its
ordinary prerequisites. Use `Tj` for an unattended single-field edit. The
runner checks the preceding snapshot against its uploaded values and treats
an EMCY from the edited node in the retained post-trial tail as a failed trial.

Bench route protocol 19 adds `--travel-case` and `--travel-window MIN MAX`
to the existing `TG` absolute move and `TV` finite velocity routes. The move
cases are `inside`, `outside` and `inward`. Velocity accepts
`outward-velocity` and `crossing`. Each needs a planned stop, at most 60 rpm
and a current fixture record for the exact route, boot, firmware, subdivision,
command-to-feedback scale and measured service budgets. The route checks two
stationary reports, restricts the distance to a quarter turn and records the
case, window and qualification record ID in `TRIAL_TRAVEL`. A missing
qualification refuses the route before acquisition. An unattended run also
requires the explicit motion waiver. Physical B4 results remain open.

Bench route protocol 21 (`PONG routes=21`, backlog S19) adds a stop interval
field to the velocity lines: last on `TV` and `Tn`, after the reverse field,
and on `Tv` after the reverse field and before `<newPositiveRpm>,<changeAfterMs>`.
A `TV` line with the guard flags or the travel fields keeps those after it. The
field is 0, which keeps the run's `<intervalMs>`, or 10..10000 ms. It sets
`VelocityOptions::stopPollIntervalUs` for the run's own stop at or after its due
time (runner `--stop-interval-ms`). A quick-stop line is refused as a plan unless
deadline minus duration exceeds that interval. The library also refuses, before
any write, a run without room for 15 service budgets beside it. The velocity
`TRIAL_PLAN` ends in `si=`. `Tk<node>,<trial>,1` (runner `--command
acknowledge-standstill`) takes two fresh full reads and passes them to the
two-read `AxisSession::acknowledgeStandstill`. It writes nothing and prints
`TRIAL_STANDSTILL before=<hex> acknowledged=<0|1> after=<hex> fault=<0|1>`: bit 0
the move fence, bit 1 velocity needs a stop, bit 2 homing needs a stop, bit 3 the
fault block, and `ff` when the standstill check did not pass. The optional fourth
field, `Tk<node>,<trial>,1,1` (runner `--acknowledge-fault`, 2026-12-10), also
requires both reads to report `1001` and `603F` 0, the `2100` alarm bit and
`6041` bits 3 and 7 clear, and first calls `AxisSession::acknowledgeFaultCleared`,
which lifts the fault block a routed drive fault left; its refusal ends the route
`why=acknowledge-fault`. Older images refuse that line at parse and print no
`fault=`. The [route table](hardware_bench.md#attended-bench-routes)
gives the checks and failures.

## Finite motion and actions (prompt 42)

The same `ProbeConsole` inventory and parser compile in `native_probe`, Arduino
`probe_cli`, and native-IDF `probe_idf`. The shared S2 IDF console uses UART0 and
the sole CPU; S3 uses USB and owner core1. Arduino S2 remains blocked by the pinned
SDK's console conflict. These are compile/fake results, not physical qualification.

Motion requires an attached `ProbeMotion` over the application's actual registered
`AxisSession`, owner, selected target, live `AxisConfig` and `AxisReference`.
The application supplies acquired typed prerequisites and exact native qualification
through its `set...Prerequisites` methods. Attachment grants nothing. Default native
and firmware console entries acquire no such qualification at startup; a command
without it fails locally with the prerequisite reason. No command arms a fixture,
chooses a status dialect, assumes reverse encoding, enables before a move or repairs
a missing reference. The parser delegates to the same `requestMove`,
`requestMoveRelative`, `requestMoveAngle`, `requestVelocity`, `requestHome` and action
paths as a direct native caller. The installed core has no parser or scheduler.

| Working grammar | Public/application call | Effect and completion |
| --- | --- | --- |
| `speed [VALUE [rpm] \| VALUE RATE FRAME [round POLICY ERROR]]` | `setSimpleSpeed` | Host intent or inspection; immediate; a set reply previews the whole `rpm` and `rpm_error` (`prepareVelocityTarget`) |
| `accel [VALUE [ms] \| VALUE ACCEL FRAME [round POLICY ERROR]]` | `setSimpleRamp` / `setSimpleAcceleration` | Host 6083 intent; immediate; an acceleration is converted per move by `prepareAccelerationRamp` |
| `decel [VALUE [ms]]` | `setSimpleRamp` | Host 6084 time intent; immediate; `decel VALUE ACCEL FRAME` is refused (`prepareAccelerationRamp`, `MOVE_DECELERATION`) |
| `motion [write\|verify]` | `setSimpleSetup` | Host setup policy; immediate |
| `stepsperturn POSITIVE_NUMBER` | `configureCommandScale` / `configureAxis` | Explicit assumed command scale; immediate, no device write |
| `moveby VALUE [steps\|deg\|turn\|mm]` | `buildSimpleMove` / `requestMoveRelative` | Device action; retained asynchronous operation |
| `moveto VALUE [steps\|deg\|turn\|mm]` | `buildSimpleMove` / `requestMove` | Device action; retained asynchronous operation |
| `move relative\|absolute VALUE UNIT FRAME SPEED [RAMP] configured [setup write\|verify] [basis actual\|commanded\|queued] [round POLICY ERROR [approx ERROR]]` | `requestMove` / concrete relative or absolute API; `prepareAccelerationRamp` (`MOVE_START`) for `RAMP` | Device action; retained asynchronous operation |
| `move angle VALUE UNIT FRAME positive\|negative\|shortest reject\|positive\|negative SPEED [RAMP] configured [setup write\|verify] [round POLICY ERROR [approx ERROR]]` | `requestMoveAngle` | Device action; retained asynchronous operation |
| `velocity VALUE RATE FRAME DURATION_MS [RAMP] configured normal\|fast [round POLICY ERROR [approx ERROR]]` | `makeFiniteVelocity` / `requestVelocity`; `prepareAccelerationRamp` (`VELOCITY_START`) for `RAMP` | Finite device action, including its separate stop evidence |
| `home methods` | Documentary method inventory17,18,24,29 | Cached inspection, no qualification claim |
| `velocity read` | Ordinary typed `VELOCITY_TARGET` read | Explicit upload plan; Q20 whole-plan gate applies |
| `home read` | Ordinary typed `HOMING` read | Explicit upload plan; Q20 whole-plan gate applies |
| `home METHOD SPEED SPEED RAMP_MS zero` | `requestHome` | Qualified native method; retained asynchronous operation; a ramp in acceleration form is refused (`HOMING`) |
| `mode AXIS_ID 1\|3\|6` | `ProbeMotion::requestModeSelect` or `startAction` / `prepareModeSelect` (prompt 57) | One `6060` write on the named fresh report, or on the command's own identity and state reads, settled by `6061`; the library refuses every other code, an enabled drive and another product before any write; never enables |
| `enable AXIS_ID` | `ProbeMotion::requestEnable` or `startAction` / `prepareEnable` | The regular measured mode 1 enable from the named fresh report and identity, or from the command's own reads (`EnableGate::MEASURED`), or explicitly named trial evidence; "already enabled" (a terminal success, `alreadyEnabled`, nothing sent) after the session's own acknowledged `000F`; retained asynchronous operation |
| `motor-release AXIS_ID` | `ProbeMotion::requestRelease` or `startAction` / `prepareRelease` (prompt 57) | The release table's one word on the named fresh report, or on the command's own identity, CONTROL and state reads, or nothing for an already released one; not a stop, never a standstill claim, never resent |
| `alarm-clear`, `position-clear` | Native action via `ProbeMotion` / `AxisSession` | Explicit device action; retained asynchronous operation |
| `stop normal`, `stop fast` | `ProbeMotion::requestStop` / `AxisSession::requestStop` | Independent retained stop request; reserved admission/output |

`alarm-clear` takes no options. It calls `AxisSession::requestClearAlarm` with its
default method, `AlarmClearMethod::CONTROLWORD_BIT7` since 2026-11-13: `6040` U16
`0x0080`, then `0x0000` (`2B 40 60 00 80 00 00 00`, `2B 40 60 00 00 00 00 00`).
Before that date it wrote `2301` `1`, then `0`. No console grammar selects
`OBJECT_2301`; an application that needs it names it in its own call. The choice
and its bench evidence are in [fault clearing](fault_reference_actions.md#two-reset-methods).

`UNIT` is `steps`, `fullsteps`, `counts`, `turn`, `deg`, `rad` or `mm`.
`FRAME` is `native`, `motor` or `load`. `RATE` is `rpm`, `turns/s`, or a
`UNIT/s` or `UNIT/min` spelling. `ACCEL` is `rpm/s`, `turns/s2` or a `UNIT/s2` spelling.
`POLICY` is `exact`, `nearest` (ties to even), `zero`, `floor`
or `ceil`. Error allowances are exact nonnegative numbers in the destination unit;
`approx` requires radians and a positive explicit approximation allowance. Trailing
tokens, duplicate/reordered options, overflow and truncated input fail before any
native request. `basis` is valid only for relative moves; its default is explicitly
ACTUAL and cannot fall back to commanded or queued position. No optional address
suffix is accepted: `host`/`useaddr` select an existing target separately.

Speeds and ramps in user units (prompt 60). `SPEED` is a bare number, motor rpm in the native
frame, exact, as before, or `speed VALUE RATE FRAME [round POLICY ERROR]`. `RAMP` is
`accel VALUE ACCEL FRAME [round POLICY ERROR]`, where the rounding applies to the millisecond result
and its allowance is in the acceleration's unit; a speed's or ramp's `round` comes before
`configured`, so it is never taken for the trailing position or rate rounding. The console only
parses: `LICHUAN_C::prepareAccelerationRamp` converts the acceleration with the whole rpm that is
written, inside the measured start-from-rest law, and the repository check refuses any other
conversion in the console sources. A move's `RAMP` (or a held `accel VALUE ACCEL FRAME`, which
`configured` moves and `moveby`/`moveto` use) sets 6083 only; 6084 stays the `decel` milliseconds.
A velocity command's `RAMP` sets both 6083 and 6084 to the one converted time, the measured
condition. Refused before any frame and before any operation exists, always, with the
library's reason (`prepareAccelerationRamp` `UNMEASURED`, status `UNSUPPORTED`): `decel` in
acceleration form, standalone or as a move's `RAMP` ("move deceleration (6084) is unmeasured"),
a velocity command's `decel` `RAMP` ("velocity ramps were measured only with 6083 = 6084"), a
homing `RAMP` ("the homing ramp (609A) is unmeasured") and a retarget's `RAMP` ("a move
replacement in acceleration form is unmeasured"); should the library ever accept one of these,
the console still refuses with `acceleration_form_unmeasured_for_this_use`. Refused with the
library's reason as well: a speed outside the box (`OUTSIDE_LAW`, `UNSUPPORTED`: "measured at
2 to 300 rpm" for moves, "measured at 6 to 3000 rpm" for velocity) and a rounded time outside it
(`ILLEGAL_VALUE`, detail 5000 plus `LIMIT`: 100..1000 ms for moves, 200..2000 ms for velocity).
Each box lies inside the bounding box of the measured points; the speed units guide lists the
unmeasured corners. A `velocity change` takes no `RAMP` (a syntax refusal). On an operation whose
ramps came from an acceleration, a `RAMP` or a held `accel VALUE ACCEL FRAME`, `move speed`,
`move ramps`, `move retarget` and `velocity change` are refused before any frame with the
library's reason (`RAMP_CHANGE`: "a replacement would change it", "a rate change would change
it"), because a measured change takes the whole ramp time and the kept ramp would silently give
another acceleration. On an operation with native milliseconds they work as before. The bench
routes stay native. After the `accepted` reply, an
operation that used an acceleration prints one `ramp_value` record: `field` `ramp_up` (6083) or
`ramps` (6083 and 6084), `unit:"ms"`, `native` (the written time), `exact` `[numerator,denominator]`,
`error` `[numerator,denominator,negative]` (written minus exact), `speed_rpm` (the whole rpm the time
belongs to), `acceleration_unit`, `frame`, `effective` (the written time's acceleration in that unit)
and `acceleration_error` (effective minus requested). The reported 0.992 count rate and the ramp
lasting about 1 % longer are observations in the [speed units guide](speed_units.md), not
compensated. For example `speed 24 turn/min load` then `accel 4 turn/s2 load` on a 5:1 gear is
120 motor rpm and 100 ms, and gives the same frames as `speed 120 rpm` and `accel 100 ms`.

Simple moves use the shared `makeSimplePosition` policy: relative steps are
native displacement, absolute steps and angles use MOTOR coordinates, and mm uses
LOAD coordinates. Absolute simple coordinates include the explicit host origin.
They round to the nearest command increment, ties to even, with exact half-increment
tolerance. Detailed `move` requests keep their explicit frame and rounding policy.

There are no boot speed, ramp or scale values. `moveby`/`moveto` require all three
explicit choices; zero speed or ramp remains inspectable host intent but refuses
motion. `moveto` additionally requires an explicit host origin. An attached motion
axis's `axis origin INTEGER` uses its qualified stationary reference and ordinary
`setAxisOrigin`; it never writes `2302`. `stepsperturn` changes only the declared
command-increment scale, not encoder scale or motor geometry. Both host changes
advance the checked owner/session/selection configuration epoch, withdraw old
prerequisites/controlword currentness, and preserve original observation times.
Reacquire prerequisites and re-enter speed after an epoch change. Without a motion
attachment, `axis`/`prepare` retain their separate offline-workspace meaning.

A commissioning step that moves the idle session in place is followed as well: `rpdo configure`, a
node setting's readback, a heartbeat confirmation or a TPDO1 readback takes the session, on its own
reservation, to the next configuration epoch (`ProbeCommissioning`). Bench image N (prompt 61 R2 step 3)
refused `mode` after `rpdo configure` with "motion needs the registered session and exact live target",
because the attached axis stayed on the old epoch. Now the next `ProbeMotion::service` follows exactly
that one step, sends nothing, and moves the axis configuration, the live target and the matching
selection to the new binding. Units, scale, origin, soft limits and the reference generation are kept.
The position witness (`AxisReference`) was observed on the old epoch and is cleared, not relabelled.
Named prerequisites are forgotten, so `mode`, `enable` and `motor-release` read again; a report named on
the old epoch is refused. Retained results, records and an armed stop keep their old provenance. The
helper never follows a boot-up, a session closed and opened again (a settings or route follow, whose
values may change what the coordinates mean), more than one step, another binding or node epoch, a
preparation in progress or a non-terminal retained result. Motion then stays refused until the
application opens and attaches the axis again. The session's follow drops its acknowledged
controlword history, because an RPDO on `6040` can change the word outside it. Until the session
acknowledges a controlword again (for example `motor-release`), `stop AXIS normal` is refused unsent.
`stop AXIS fast` sends its single best-effort `000B` only when the stop policy names a best-effort
deadline (on the S2 bench, the arming's optional best-effort budget). No reply can confirm that `000B`, so its terminal is uncertain,
and it ends the session's reservation: open the axis again before a later release.

`motion verify` names native `REUSE_STORED`: verify the supplied snapshot and write
differences. `motion stored` is caps-only gated because a stored-only native policy
does not exist, and it does not appear as a working command in help. `motor-release AXIS_ID`
(prompt 57) replaces the caps-only row D-17 gated: it runs `prepareRelease`'s measured table, and no other
word is a release fallback. `mode`, `enable` and `motor-release` take the axis ID; the console never
infers an axis from a retained operation ID or the reverse, and `release ID` keeps its meaning. Their
fresh report is the one the application names with `ProbeMotion::setActionPrerequisites`; explicit
trial evidence (`setEnablePrerequisites`) still selects the attended enable. With nothing named, each
reads its own (fix round c, `ProbeMotion::startAction`): the identity, for `motor-release` CONTROL, then
ERRORS, MONITORS, STATUS and FEEDBACK, each under its own session operation, and requests the action when
the last read completes; a failed read or the library's refusal ends the terminal with nothing written.
The shipped consoles (`native_probe --console-fake`, the probe firmware and the S2 bench console) attach
their axis on the first selection (`SelectedAxis`) or arming, so these commands and the console's own
persistence reach the library without application prerequisites. Every motion terminal
carries `firmware_unqualified`: `true` or `false` for a move, velocity, home or enable (prompt 57's
identity policy), `null` for operations that compare no identity. An `enable` terminal also carries the raw
`6064` it observed, in counts and without scale or interpretation: `enable_start_position` (the admission read),
`enable_word7_position` (word 7's accepted cycle) and `enable_last_position` (the last accepted word's cycle).
A field is omitted when its observation was never accepted (an already-enabled answer carries the start only; a
failed enable carries what it reached). Word 7 energizes the stepper and the report may move by a few counts
(backlog S57); the enable accepts that and these fields only show it. Unknown/home methods,
unqualified reverse velocity, missing enable evidence and contradictory state remain
native refusals rather than console permission switches.

Rates reaching `6081`, `60FF` or homing speed objects must have an INTEGER
destination of MOTOR_TURNS per MINUTE. `native` means the actual configured native
rate dimension, not an RPM alias. The common default COMMAND_INCREMENTS/SECOND
configuration refuses before a write, even when its computed value267 fits the
object. Original exact requests survive preparation; native quantization happens
once and reported rate errors are RPM. Profile speed, velocity mode and homing
remain different workflows. Native ramp values are milliseconds, not acceleration.

Use `result ID timing` to read a retained motion operation's effective `response_timeout_us`,
`maximum_age_us` and deadline source. The snapshot belongs to that operation even after a binding edit.
A positive stop guard must cover five complete service budgets at the selected timeout.
The setter reports the supplied cap and its minimum when it refuses a change.

For `move`, `moveto` and `moveby`, append `deadline MS` for an explicit
positive duration from admission or `deadline none` for completion without
an overall software timer. Without a suffix, the console asks the library
to estimate the move. An estimate needs a declared command scale, native
speed and both ramps. An absolute move also needs a measured current position
in the target coordinate system. If an input is missing, the reply identifies
it and the line sends nothing. `deadline_source` in the admission and terminal
names the choice. A replacement inherits the original choice. Homing accepts
the same two suffixes and otherwise keeps its ten-second console window.
Finite velocity keeps its duration plus ten seconds for preparation and settlement.

`timing` or `health timing` reports the selected node's host policy. Set one
field per line, for example `timing response 20000`, `timing velocity-age 300000`,
`timing arming-age off`, `timing factor 150`, or `timing margin 5000000`.
All durations here are microseconds. The response timeout and the integer
percentage factor each accept 1 through 4,294,967,295. Age caps and the
estimate margin accept the full unsigned 64-bit range.
Age settings are `move-age`, `velocity-age`, `home-age`, `stop-age`, `arming-age`
and `pdo-age`. Zero or `off` disables the individual age check. Route, epoch,
capture ordering and stop predecessor checks still apply. A reply is local to
the selected binding. See the [owner timing contract](can_owner.md#binding-timing).

`cancel` of an admitted finite velocity is refused (`not_cancellable`) for as long as
the run is retained: withdrawing it locally would also withdraw its own stop at the due
time, its only software bound, while the motor may already turn. End a run early with
`stop normal|fast`; its own stop otherwise leaves at the due time.

An example on an explicitly prepared application fixture is:

```text
@10 speed 120 rpm
@11 accel 100 ms
@12 decel 200 ms
@13 move absolute 16000 steps native 120 configured
@14 result 1
@15 stop fast
```

The motion receipt has `result:"accepted"` and a separate `operation_id`.
Before its terminal, `motion_value` records report exact decimal strings for
`native`, mixed `requested` rate or `requested_endpoint` position
`[integral,numerator,denominator,negative]`, and quantization
`error:[numerator,denominator,negative]`. Relative targets additionally identify
`relative:true` and `endpoint_native`: the wire value is displacement, while
requested position is an endpoint. Nonexact radians report `exact:false` with
`error_bound`; no exact fraction is fabricated. Units are `steps` or `rpm`.
Native return code, execution and observed completion stay distinct in terminal
`status`, `outcome`, `execution_code`, `completion_code`, `native_operation` and
`uncertain`. Full unsigned abort evidence remains `abort_code` or null. `message`
is the matched motion result's status text; a group-stop terminal, whose status
the console makes, prints `null`.

Stop has its own stable console/helper identity across sequenced, held and
best-effort native components. Bounded `stop_attempt` records retain each actual
component's `native_operation`, execution/completion, outcome, uncertainty and
abort. A best-effort component always reports `reply_qualifies:false`, including
a matching late reply. `stop_path_code` is the terminal local path, not proof of
physical stopping. `stop fast` can escalate a running `stop normal`; the reverse
is refused. Normal and fast terminals and the earlier motion terminal remain
separately inspectable and releasable. No successful stop, cleanup, recovery or
late reply rewrites an uncertain motion as successful.

There are two ordinary correlations per configured axis, one normal-stop and one
fast-stop correlation per registered axis, plus separate group-stop and
host-recovery correlations. Each stop has one reserved complete output record;
ordinary replies retain two records and local cancel/recover replies another two.
Invalid/refused stop syntax uses ordinary output and cannot fill a stop reserve.
Unread results are never evicted. Each 512-byte record includes its NUL and at most
511 transmitted bytes including newline. Pressure delays complete records and
increments the existing whole-reply drop counter; partial JSON is never published.
Input remains 32 bytes per console turn, output stays bounded by `ProbePlatform`,
and the application services the sole owner before console output. A damaged input
line is discarded through its terminator; it never admits a partial command.
An accepted stop still progresses when ordinary result/reply queues are full.
Recovery has reserved correlation capacity for an explicitly held never-sent stop;
it is never started automatically. Cancellation of ordinary motion withdraws future
steps and settles the in-flight service; it sends no stop. `release ID` frees delivered
history only and never clears a native fence; `motor-release AXIS_ID` is the drive action.

`stop AXIS_ID [normal|fast]` addresses a registered logical axis without changing
selection; its default is fast. `stop all [normal|fast]` uses the separately
attached `GroupStop`. Its reserved `group_stop_axis` records retain every member's
admission/terminal result. One refused member does not stop dispatch to others.
The group succeeds only when every member's own stopped observation qualifies;
an acknowledged command alone does not qualify. See [multi-axis](multi_axis.md).
With a wired stop line attached (prompt 62), `stop all` writes the line to stop
first, even when the group or console storage then refuses, and its accepted
reply adds `cause`, `line`, `line_cause` and `line_status`. With console service
running, a line trip the application did not request (gap, health, readback,
pulse, time) starts the same fast group with request `id` 0 and `cause`
`line-trip`, in the form of the last `stopline` command. While an earlier
group still holds the group slot (until its
`release ID`) the trip waits: one `stop_line_trip` record with `pending` true says
so, nothing is sent, and the group starts once the slot frees. A refusal by the
group itself emits one `stop_line_trip` record with `pending` false and is not
retried. On a latched platform clock failure, the ESP loop attempts a
local STOP using the last known line time and withholds WDI. It cannot
service the console without a valid sample. The local action alone
establishes neither group dispatch nor a drive stop.

For a parsed `stop all` the wired STOP still applies if the ID is held,
the arguments are invalid, or the board refuses dispatch. An invalid
`deadline` suffix cannot expire that request. A rejected request creates
no new drive operation. A duplicate `stopline stop` also drops the line.
An ordinary queued `stopline release` needs a qualified STOP at submission.
Every later STOP attempt or trip supersedes it, including a failed write
or a repeated STOP at the same timestamp. A stale release returns
`stopline_release_superseded` (detail 7). Request a new release only after
checking the cause and restoring health. After a lost pass or watchdog
trial the SP706 path requires a newer completed pass before restarting
WDI qualification. Check the baseline and two subsequent edges. A low
permit or a failed permit read blocks release. Without a configured trip
gap the service timestamp must equal the release timestamp. With a gap,
evidence expires at equality.
`AXIS_ID` is not a retained operation ID or a required CAN node address.

## Finite SYNC commands (prompt 51)

The same console/helper is attached in the native fake, Arduino/ESP-IDF assembly
and S2 bench. Startup is passive. `sync arm` explicitly declares one local
producer on the configured CANopen interface at COB-ID 0x80; establish actual
1005/routes and absence of another producer before this call. It sends no frame.
`sync once` requests one slot with a 10 ms host window. `sync period MS COUNT`
requires positive uint32 decimal fields and a representable finite total duration.
It never accepts an omitted count or creates an unbounded producer.

Both producing commands return an ordinary operation identity. `result ID`,
`cancel ID` and `release ID` use the existing retained lifecycle. Transmission
progress continues under output pressure. `sync inspect` is cached only;
`sync disarm` withdraws local production using reserved control reply capacity
and is not a motor stop. `sync resolve EVIDENCE_ID` explicitly records external
exclusive-producer evidence after conflict and retirement, but does not rearm.
An outstanding isolated RPDO transmission still prevents arming even after
its result is released. Resolving a producer conflict cannot clear a possible
buffered start. See [retirement evidence](sync.md#buffered-rpdo-starts-remain-gated).

`sync timing` is another cached query. It reports the latest schedule's
`generation`, `count`, `terminals`, `confirmed` and `handoffs`; `origin_us` and
`period_us` are decimal strings. `handoff_us` contains first time, last time,
minimum interval and maximum interval, in that order. `delay_us` contains the
maximum handoff lateness relative to its fixed due time and maximum terminal
processing delay after handoff. All array elements are decimal microseconds.
First/last require a nonzero handoff count; intervals require at least two.
`invalid=true` withdraws timing interpretation. These are host measurements,
not exact CAN wire times. A successful new request resets them; release does not.

`sync latency` is a cached query of the same schedule's report consumption. It
reports `generation`, `period_us` and `handoffs`; `consume_us` is the largest time
a finished slot report waited for the helper and `age_us` the largest time from a
slot's due time to that consumption, both decimal-string microseconds.
`consume_bins` counts consumption delays below 250, 500, 1000, 2000 and 5000 us
and longer; `age_bins` counts slot ages below 25, 50, 75, 90 and 100 percent of the
period and at or past it (consumed after its window). A slot is judged at the
owner's terminal time, so a late consumption alone does not end the schedule. Only
terminals with a handoff are measured; `invalid` has the same meaning as in `sync timing`.

An owner deadline/cancel terminal is immutable. TX counts in the operation result
cover confirmation delivered to that result; a later matching hardware report
is separately retained as an owner diagnostic, never rewritten into success.
No console result establishes synchronous sampling, latching or standstill.
See [the protocol and qualification contract](sync.md).

## Changes during a retained motion operation (prompt52)

The attached application's explicit change prerequisites are closed by default.
Parsing a command cannot install a qualification record. These commands use the
same owner and reserve the existing stop capacity:

```text
velocity change ID VALUE RATE FRAME configured [round POLICY ERROR [approx ERROR]]
move speed ID RPM [immediate|buffered]
move ramps ID UP_MS DOWN_MS [immediate|buffered]
move retarget ID [immediate|buffered] absolute VALUE UNIT FRAME SPEED configured [round POLICY ERROR [approx ERROR]]
```

`ID` identifies the retained active operation, not a CAN node or wire token.
Velocity keeps that ID and its original preparation-time stop and deadline.
`velocity_change` records retain the native rate, quantization error, gate/record,
execution, possible/uncertain effects and raw post-change report. An observed
rate match is not physical qualification. Only one change fits the retained slot.

Move replacement reserves a second ordinary result before changing anything.
`move_relation` associates the original and replacement console identities and
records observation supersession. The original terminal remains queryable;
release it before releasing the replacement. Stop result capacity is separate.
A pending stop, busy service boundary, unresolved prior write or stale generation
refuses before admission. Relative/reversed mid-curve targets and zero/sign-changing
velocity refuse. All replacement deadlines inherit the original deadline.

The S2 measurement runner uses protocol14 and explicit `mode-probe`,
`position-change` and `velocity-change` commands. Its plan records and CRC-covered
request must agree. Position bare-write cases select quick stop because their
raw writes cannot establish an acknowledged controlword history for HALT. The
explicit fallback budget authorizes one bounded quick-stop attempt if the planned
stop cannot qualify; this remains best effort and retains the original failure.
Neither recorded mode acceptance nor fake-drive results open Q22-Q26.

## Self-repair settings and observations (prompt 55)

These routes call the owner API only, and `drv bus` the board's controller
counter source. They send nothing on CAN, start no recovery, reopen no route and
decide nothing. The [owner guide](can_owner.md) and the
[services guide](canopen_services.md) own the rules they expose. Each is
`HOST_CONFIGURATION` (or cached inspection) with an immediate reply, from the
same inventory in the native fake, Arduino and IDF builds. `reuse`, `health link`
and `health counts` act on the selected binding; `txlifetime`, `stats times` and
`drv bus` are interface-wide.

| Grammar | Owner API | Reply |
| --- | --- | --- |
| `reuse` | `sdoReuse`, `health` | `reuse_policy`: `NONE`, `ACCEPTED_RISK_WITH_MARKER` (the owner's default) or `ACCEPTED_RISK_WITHOUT_MARKER`. `markers`: the used marker objects in try order, each a hexadecimal `"iiii:ss"` string. `marker_queue_us` and `marker_response_us`: decimal strings, `"0"` inheriting the route's last request budget. `reuse_stopped`, `resync_pending`, `accepted_correlation`: booleans from `Health` |
| `reuse none\|marker\|nomarker` | `setSdoReuse` | Sets the policy and keeps the marker list and budgets; replies as `reuse`. It applies to later resync steps only; `none` drops a pending one |
| `reuse budget RESPONSE_US` | `setSdoReuse` | Sets the marker timeout, 0..60000000 us; replies as `reuse` |
| `reuse accept` | `reacceptReuse` | Re-accepts reuse on a route where contradicting traffic stopped it; the owner then takes the policy's one resync step. Since image X (2026-12-15) it also takes that step, as the explicit decision, on a route that is unresolved without a refusal and has no step waiting, for example when every listed marker object is a retained pair with no boot-up observed since (below). Each line is one step: under `reuse marker` one marker read, or `MARKER_UNAVAILABLE` with nothing sent; under `reuse nomarker` the reopening without a marker. On an open route, while a step waits, or under `reuse none` the owner refuses it (`refused`) |
| `txlifetime [MICROSECONDS]` | `txLifetimeUs`, `setTxLifetime`, `noListener`, `resources`, `stats` | `tx_lifetime_us`: decimal string, `"0"` disabled. `no_listener`: boolean. `tx_expired`: expired handoffs still pending (`OwnerResources::txExpired`). `tx_expired_total`: `Stats::txExpired`. The setting accepts 0..60000000 us, a console bound, not an owner one, and resends nothing |
| `health link` | `health` | `known`, then `reusePolicy`, `reuseStopped`, `resyncPending`, `acceptedCorrelation`, `noListener` and the presence observations `lastResponseUs`, `lastHeartbeatUs`, `bootUps`, `lastBootUpUs`, `consecutiveNoResponse`. Times are decimal owner processing-time strings, `null` while unknown (human `unknown`); counts are integers. Without a selected binding it replies `known:false` as plain `health` does |
| `health counts` | `health` | `known`, then the node's services by evidence class, `totalSuccess` (answered), `totalErrors` (answered with an error) and `totalMisses` (no answer), and its node counters `abortsSent`, `lastAbortSentUs`, `abortsReceived`, `lastAbortReceivedUs`, `resyncs`, `lastResyncUs`. Counts are uint32 integers. Each time is a decimal string while its counter is nonzero and `null` (human `unknown`) while it is zero. Without a selected binding it replies `known:false` as plain `health` does |
| `stats times` | `stats` | `times`: nine latest-event times in this fixed order: `busOff`, `recoveriesStarted`, `recoveries`, `recoveriesFailed`, `rxOverflows`, `abortsSent`, `abortsReceived`, `resyncs`, `txExpired`. Each is a decimal owner processing-time string while its counter is nonzero, `null` while it is zero. Human: `busOffUs=` to `txExpiredUs=`, `unknown` for null |
| `drv bus` | The board's `ConsoleBusSource` (on TWAI, `FirmwareProbe::readBusCounters` over `TwaiAdapter::readErrorCounters`) | Always `evidence:"bus"` and `available`. `available:false` and nothing else when no source is attached (the native fake). Otherwise, read at the command's turn: `readUs`, `statusKnown`, `state` (`ACTIVE`, `WARNING`, `PASSIVE`, `BUS_OFF`, or `UNKNOWN` while the status is unknown), `tec` and `rec` (`null` while the status is unknown), `busErrors` and `arbitrationLost` (cumulative error-callback counts, arbitration loss a subset). Then the change since the previous reading by any reader of the same source, the S2 bench's `L` included: `previousReadUs`, `busErrorsDelta`, `arbitrationLostDelta` (`null` on the first reading), and `previousState`, `tecDelta`, `recDelta` (signed; `null` unless both readings had a known status). A source that refuses the reading answers the error `unavailable` |

Human replies use the same facts as `key=value` pairs: `reusePolicy=`,
`markers=1000:00,1018:01,1018:02,1018:03`, `markerQueueUs=`, `markerResponseUs=`,
`reuseStopped=`, `resyncPending=`, `acceptedCorrelation=`, `markerPairsExhausted=`, and for `txlifetime`
`txLifetimeUs=`, `noListener=`, `txExpired=`, `txExpiredTotal=`. Errors leave
every setting unchanged: `no_binding` (no selected binding, or one the owner does
not know), `invalid_arguments` (grammar, a non-decimal value or a value above
60000000), `refused` (the owner refused the setting or the re-acceptance) and
`busy` (the owner refused `txlifetime`: backward time or reentrancy). `stats
reset` clears `markers`, `reuseStopped`, `txExpired`, the `repair` array, the
`stats times` times and the `health counts` totals with the other owner totals; it
leaves the presence observations, the reuse settings, NO_LISTENER and the interface
state.

`drv bus` is bus evidence (communication practice rule C5): TEC, REC and the error
state name no node and locate no node or cable segment, so the console never turns
them into a node miss or a node state, and applies no threshold. A reading queries
the controller and sends nothing on CAN. Each successful reading becomes the delta
base of the next one, whoever reads. With the controller closed (no TWAI node),
`statusKnown` is false. The board's real values are measured only on the bench.

`drv` adds `noListener` (boolean), `txExpired` (pending expired handoffs),
`interface` (`AVAILABLE`, or `OFFLINE` while a bus-level fault is active: the
recovery interlock, an RX overflow episode or NO_LISTENER), `receiveLost` (an RX
overflow episode, from the overflow report until a recovery closes `RETIRED`) and
`offlineSinceUs` (a decimal string while `OFFLINE`, `null` otherwise). Plain
`health` adds `notObserved` and `notObservedSinceUs`: while the interface is
`OFFLINE` the node row keeps its last `state`, marked not observed since that
time (`null` otherwise). A bus fact never makes a node `OFFLINE`; that takes an
expired evidenced heartbeat deadline. Its `totalSuccess` counts answered services
and `totalFailures` answered-with-error plus no-answer services; a local end is
never counted (owner guide, "Passive communication health").
Terminal records add `retry_class`, one letter for `RetryClass`: `N`
`NOT_REPEATABLE`, `R` `REPEATABLE_READ`, `W` `IDEMPOTENT_SETTING`, `M`
`MOTION_LIKE`. The letter is an application's input; the console and the library
never repeat work. Read terminals carry it with `reuse_policy` (the read binding's
policy when the record is formatted, `null` when the binding is unknown),
`accepted_correlation` (the read's service evidence carried the mark) and
`evidence`, the evidence class of the owner terminal that ended the read as one
letter: `A` `ANSWERED`, `E` `ANSWERED_WITH_ERROR`, `N` `NO_ANSWER`, `L`
`LOCAL_END`. Without a terminal for the refused field, `evidence` is `null`.
These read fields also appear as JSON fields after `operation N` in human
terminals. Settings, communication, persistence, PDO and motion terminals
carry `retry_class` alone.

An accepted command can later fail when the owner refuses a read field.
The terminal and `result ID` then include the exact owner `admission` and
one-based `step`. For example, `"admission":"IDS_EXHAUSTED","step":2`
means the second field received no owner request ID. The ordinary read
outcome stays `INVALIDATED`. The earlier field's answer stays in the read
history. The refused field has `abort_code:null` and, on ordinary reads,
`accepted_correlation:false` and `evidence:null`. Capture terminals retain
the same refusal pair alongside their acquisition fields. A full result
queue waits within the original deadline. A wait, timeout, cancellation
or stale binding alone does not add either field.

Record size decides these shapes, so that each record stays within the 511-byte
capacity:

- The class is one letter, not the enum name, so each terminal that carries it fits.
- `health link` is its own record, apart from the plain `health` record and its
  service history, so that each stays within the capacity.
- A stop terminal carries its stop path instead of a class: every stop is `N`,
  and a reissued stop is a new operation with its own identity.
- A capture terminal keeps its acquisition fields instead of the read facts. Its
  retained application record holds every owner terminal with them.
- The evidence class on a read terminal is one letter as well; the trace spells it.
- `health counts`, `stats times` and `drv bus` are three more separate records,
  apart from `health`, `stats` and `drv`.
- The `repair` counters are positional in both forms, as `counters` is, and the
  `stats times` times are a positional array.
- A terminal's `message` is its last field and takes only the room that the
  terminal envelope and the widest `result ID` lookup envelope leave, so a long
  status text is cut (ending in `...`) or omitted instead of costing the terminal
  its other fields.

The new `stats` totals are named fields after the positional `counters` array,
which keeps its 14 entries and their order.

Unsolicited `type:"trace"` records carry the prompt 55 diagnostic fields in the
compact record's unused data bytes, added after `decoded`. These kinds have no
frame of their own:

| `kind` | Owner `DiagnosticKind` | Added fields |
| --- | --- | --- |
| 3 | `TERMINAL` | `evidence` (`ANSWERED`, `ANSWERED_WITH_ERROR`, `NO_ANSWER` or `LOCAL_END`, the class assigned once by the owner), `sdo_outcome` (`SdoOutcome`: 0 `SUCCESS`, 1 `SERVER_ABORT`, 2 `CLIENT_ABORT`, 3 `TIMEOUT`, 4 `CANCELLED`, 5 `BUS_OFF`, 6 `REBOOT`, 7 `BINDING_INVALIDATED`, 8 `CORRELATION_LOST`, 9 `TRANSPORT_ERROR`, 10 `UNSUPPORTED`, 11 `UNCONFIRMED_SENT`) and `address` (the binding's node address, 0 above 255) |
| 5 | `RECOVERY` | `recovery` (`RecoveryOutcome`: 0 `RETIRED`, 1 `FAILED`, 2 `TIMEOUT`) and `causes` (`bus_off`, `receive_lost`, `tx_expired` booleans: the conditions pending when it began) |
| 6 | `RESYNC` | `resync_step` (`ResyncStep`: 0 `MARKER_ADMITTED`, 1 `MARKER_FAILED`, 2 `MARKER_MISMATCH`, 3 `REOPENED`, 4 `REUSE_STOPPED`, 5 `REUSE_ACCEPTED`, 6 `MARKER_UNAVAILABLE`) and `channel` (the adapter channel slot, not a node ID) |
| 7 | `TX_EXPIRED` | `tx_kind` (`TransportTxId::Kind`: 0 SDO, 1 NMT, 2 SYNC) and `channel` (meaningful for SDO). The frame stays possibly sent |
| 8 | `LISTENER` | `no_listener`: true when NO_LISTENER began, false when it ended |

These are copies of owner diagnostics. They prove neither delivery nor absence on
the wire. `probe_console_test` checks the replies with and without a selected
binding, the refusals, the read terminal facts and their evidence letters, a silent
node's presence miss and miss counts, a synthetic `drv bus` source at its widest
values and its refusal, the interface `OFFLINE` with the node row not observed
during a host recovery, and the widest record of each new form; it sends nothing
for any setting or reading. The S2 console script
`scripts/console_scripts/local_routes.txt` adds the no-binding cases and `drv bus`
with the controller closed for a real image (`s2_console.py --script`). These are
host results; no route here has a hardware result, and the board's TWAI status and
counter values are unmeasured.

## Measured records (prompt 58)

`record` acts on the selected attached axis (or the sole attachment) through
ProbeMotion's record API only (`loadRecord`, `showRecord`, `useRecord`,
`dropRecord`). The caller owns the slots. `save` and `restore` also require an
attached `RecordStore` for the canonical lines. `record` is `HOST_CONFIGURATION` with an
immediate reply, from the same inventory in the native fake, Arduino and IDF
builds. No route sends a frame, enables or moves; the record format is the
[Records.h](../include/MotorControlCAN/profiles/lichuan_c/Records.h) file comment.
`SLOT` is `enable`, `absolute`, `relative` or `velocity`.

| Grammar | API | Reply |
| --- | --- | --- |
| `record load LINE` | `ProbeMotion::loadRecord` (decodeRecord) | `action`, `slot` (the record's own), `state:"loaded"`, `record_id` (8 hex digits: `recordId`, the CRC-32 of the record's canonical line as `encodeRecord` writes it, which differs from the loaded line's own `crc=` when that line orders its fields otherwise). A line decodeRecord refuses answers `error:"record_<reason>"` (`record_crc`, `record_missing_key`, `record_limit` and the other RecordError names in lower case) with `key`, the offending field |
| `record show SLOT` | `showRecord`, `encodeRecord` | `state` (`loaded`, `bound`, `invalidated`), `record_id`, `kind`, `axis_id`, `bound` (`binding_generation`, `configuration_generation`, `node_generation`, `controller_epoch`, `bound_us`, or `null`), `line_bytes`, `line_parts`; then `line_parts` records of `type:"record_line"` with `part`, `parts` and `text`, at most 320 line bytes each so that every record stays within 511 bytes, whose texts concatenate to the canonical line |
| `record use SLOT` | `useRecord` | `state:"bound"`; it binds the current generations and sends nothing |
| `record drop SLOT` | `dropRecord` | `state:"empty"` and the discarded `record_id` |
| `record save SLOT` | `showRecord`, `encodeRecord`, the application's `RecordStore::save` | The record's `state`; the store keeps the canonical line under `r<axis>s<slot>` |
| `record restore SLOT` | `RecordStore::restore`, `decodeRecord`, `loadRecord` | `state:"loaded"`: a restored record is never bound |

After a node restart, `record drop velocity` can still discard a loaded
or invalidated velocity record from RAM. With a selection, exactly one
attachment on this owner must match the logical axis. The complete endpoint,
binding and configuration generations and both SDO COB-IDs must match.
Only the node generation may differ. Without a selection, a sole attachment
is required. An explicit mismatch never falls back to another axis.

The command leaves stored records, other slots, selection and pending work
alone. It sends nothing and does not restore qualification. A second drop
returns `record_slot_empty`. All other record operations and motion retain
their generation checks.

Errors: `invalid_arguments` (grammar), `axis_id_of_an_attached_axis_required`,
`record_slot_empty`, `record_output_busy` (a `show` still printing its parts, or a
`help` listing), `no_record_storage` (no store attached), `record_not_stored`,
`record_store_too_large`, `record_store_failed`, `record_slot_mismatch` (a stored
line of another slot), and ProbeMotion's own refusals as their message (an
occupied slot, another model, a stale axis). With the startup application attached,
`save` is refused first by the flash-write gate with its reason (see the startup
section). `save` and `restore` run only on their
command: nothing is saved on load or use, and nothing is restored at construction,
boot, selection or recovery. The stores are examples: `FileRecordStore` (native,
`native_probe --console-fake FILE --record-dir DIRECTORY`), and `EspRecordStore`,
ESP-IDF NVS in the IDF build and Arduino Preferences in the Arduino build, both in
the NVS namespace `mcc_records`; `restore` opens it read-only and answers
`record_store_too_large` for a stored line that does not fit, in both builds.
`EspProbeMain` attaches it, and the S2 bench console attaches the ESP-IDF NVS store.

Which routes a bound record reaches depends on the console, because a record
narrows prerequisites the application already named:

- **Probe consoles** (`native_probe`, the Arduino and ESP-IDF probe images,
  `SelectedAxis`): only the enable record affects a route. `enable` names its own
  identity and state reads (`ProbeMotion::startAction`), so a bound enable record
  narrows it. These consoles never name move or velocity prerequisites, so
  `moveby`, `moveto` and `velocity` are refused for those missing prerequisites
  before any record is consulted, and a bound position or velocity record changes
  nothing there.
- **S2 bench console**: each node's `BenchAxis` holds its own record slots (1408
  bytes per node), and the arming routes (`Y`, `B`) name the move and velocity
  prerequisites. A bound relative or absolute record then narrows the console's
  `move`, `moveby` and `moveto` and refuses a request outside it before any TX; a
  velocity arming the host marked attended runs as named, so only an unattended
  velocity arming meets a bound velocity record. For the CL86-C bench product
  that path also checks the [exact forward trial](velocity.md#forward-trial-admission).
  The current `B` arming has no separate 4.5 s stop interval. A v1 record
  alone cannot supply it or a current `2500` read. DEC-1 excludes the
  ordinary CONTROL read. The trial also requires an evidence age limit
  covering seven service budgets for stop feedback. An otherwise matching
  record with different trial inputs is refused before TX (`RecordCheckError::TRIAL`).

A bound record's refusals are the motion routes' own; `RecordCheckError` is their
`detail`. A move or velocity run admitted under a bound record refuses
`move speed`, `move ramps`, `move retarget` and `velocity change`
before any TX (no record measured a change), while an attended-experiment run
keeps its own change rules.

The reviewed records are the one-line files in [docs/records](records/): `record load`
followed by a file's line loads it, and `record use SLOT` binds it. The enable
record opens the regular `enable`, and the relative position record the bench
console's armed relative moves; the velocity record loads and binds, but every
`velocity` request under it is refused with `RecordCheckError::BASIS`, because its
`2201` is INFERRED (see its review note). Homing has no record and no `record` slot.
## Headless job control

`job load TARGET1 RPM1 TARGET2 RPM2 [HALT_DELAY_MS]` loads two absolute targets in native
command increments and positive native RPM. The default delay is 1000 ms, and the accepted range
is 1 through 59999 ms. Each axis uses its own selected configuration, arming, ramps and input
evidence. Loading a table sends no CAN command. Bare `job load` reloads the last configured demo.

`job start` starts the loaded table. The runner admits one move per axis, dwells, then requests
HALT on the first axis. If interrupting that move leaves its execution uncertain, the runner
settles the targeted stop, requests a stop on the peer, and waits. `job stop` requests termination
of the job and a stop on each axis it started. `job status` reports state, first reason, run ID,
step and per-axis stop masks. `job status 0` and `job status 1` give the lane's motion and stop
records, including request ID, owner token, native operation, completion time in microseconds,
uncertainty and checked standstill. A zero token means that kind of work was never admitted.
A caller-provided operator wait accepts `job ack RUN STEP` exactly
once. Neither fault clearance nor restored communication restarts a job. [Application guide](native_application.md)

After an admitted job operation fails, `job status` reports its first terminal cause in
`terminal_error` and its guard duration in `guard_us` when applicable. A wired
`stopline stop` retains the outcome of its single output write while the console drains.
Its reply describes the state at that write, including an unknown output state on failure.

The command's time budget starts when the console receives it. A request can therefore report
expiry while the output queue is full, before any CAN frame is sent. Estimated moves retain
the original cutoff. If a queued speed or ramp change invalidates the move intent used for
that estimate, the console reports `move_intent_changed_while_queued`.

## Checked startup and application storage (prompt 70)

With the optional worker-local startup application attached, axis arguments below are
zero-based application lanes, independent of node IDs. Bare `config` still displays
interface facts. The table projection is pending until a checked startup uses it.

| Command | Meaning |
| --- | --- |
| `config show [AXIS [SECTION]]` | Lane 0 by default. Unsectioned output prints `name`, `node`, `drive_profile`, `required`, `rpm`, `minimum`, `maximum`, `mode`, `accel_ms`, `decel_ms` and `heartbeat`, then the read-only A/B load report (`slot`, `generation`, `a`, `b`). Sections give bounded detail: `identity` (`device_type`, `vendor`, `product`, `model`, `hardware`, `software`, `revision`, `firmware`); `units` (`steps_per_turn`, `gear`, `full_steps`, `mm_per_turn` and `encoder_scale` as `[numerator,denominator,source]`, human `NAME=N/D(SOURCE)`, then `command_polarity`, `encoder_basis`, `encoder_source`, `encoder_polarity`); `io` (`polarity`, `di0` through `di6`); `expect` (the policies `expect_mode`, `expect_ramps`, `expect_inputs`, `expect_heartbeat`, `expect_rpdo` and `expect_tpdo` as `off`, `report`, `exact` or `range`, the map selectors `expect_rpdo_maps` and `expect_tpdo_maps` as bit masks, then the inclusive ranges `accel_min_ms`, `accel_max_ms`, `decel_min_ms`, `decel_max_ms`, `heartbeat_min` and `heartbeat_max`); `rpdo1` through `rpdo4` and `tpdo1` through `tpdo4` (`<section>_count`, `<section>_word1` through `<section>_word4`). Every record also carries the read-only `axis` and, with a section, `section`. |
| `config set AXIS FIELD VALUE` | Validated pending-table edit. FIELD is exactly the name `config show` prints for the value, one name per field and no aliases: every printed field above except the read-only `axis`, `section`, `slot`, `generation`, `a` and `b`. `required` takes 0 or 1; a policy takes `off`, `report`, `exact` or `range`, and `range` only for `expect_ramps` and `expect_heartbeat` (below); a scale takes one exact positive number and records its source as assumed; `drive_profile` takes `lichuan_c`. Setting `mode`, `accel_ms`/`decel_ms`, `heartbeat` or an `io` field turns its group from `off` to `exact`, and a range bound turns it from `off` to `range`; a group that has a policy keeps it. A range whose minimum would exceed its maximum is refused, so widen a range before narrowing it. Any other name or value, including the hyphenated forms and `accel`/`decel` of earlier builds and the 0/1 expectation values and mask-valued `expect_rpdo`/`expect_tpdo` of images before 2026-12-15, is refused as `invalid_axis_setting`. |
| `config save` | Explicit guarded A/B store, checked by readback. No drive download. Refused by the flash-write gate with its reason (below), otherwise with the store's status. |
| `config load` / `config defaults` | Change the pending RAM table. No drive or live-route mutation. |
| `startup start [stop\|continue]` | Start the bounded read-only recipe; default stop-other-axis reboot policy. Engages checked startup until `startup end` and sets each controlled lane's host evidence-age cap (below). |
| `startup show [AXIS]` | Ready, busy, per-axis outcome, heard/answered, unresolved/released, heartbeat as found, firmware difference, `mismatch_count` (every listed difference) and `blocking_count` (the `exact` and `range` ones), then `engaged`, `age_source` (`auto-quiet`, `auto-heartbeat`, `set`, or `none` when the startup does not set the lane's cap), `age_cap_us` (the cap the owner applies, a decimal string; 18446744073709551615 is lifecycle-only validity) and `age_set_ms` (the explicit setting, 0 for automatic). |
| `startup show AXIS wait` | What the lane waits for, in a record of its own: `axis`, `section` (`wait`), `busy`, `outcome`, `wait`, `wait_ms` (how long that wait has lasted, 0 for `none`), `passive_ms` (the passive window that `heard` covers), `heard` and `marker_unavailable` (below). A local read refusal adds `admission` and `step` for that lane. Sends nothing. |
| `startup show AXIS activity` | Worker and lane evidence for axis 0 or 1. See Startup activity below. Reads cached state only. Returns `startup_not_attached` if the recipe is absent. |
| `startup age AXIS auto\|MS` | RAM-only evidence-age cap for one lane: MS from 1 to 100000 milliseconds, or `auto` for the derived rule. Kept by later `startup start`, lost at MCU reset. Applies at once while checked startup sets the lane's cap, otherwise at the next `startup start`. Replies `axis`, `age_set_ms`, `age_source` and `age_cap_us`; `invalid_arguments` or `age_refused` otherwise. Sends nothing. |
| `startup end` | Leave checked startup (below). Sends nothing and enables nothing. |
| `startup identity AXIS` | Retained observed product/firmware tuple and comparison. |
| `startup mismatch AXIS INDEX` | One listed raw field difference: `index`, `subindex`, `policy`, `expected` (the table value, or the range minimum), `maximum` (the range maximum, otherwise equal to `expected`) and `observed`. |
| `startup ack AXIS` | Acknowledge a current passed reboot check. Does not enable. |
| `log show [INDEX]` | MCU reset reason, raw code, ring count, overwrite count, one oldest-first event (index 0 by default): `event`, `at_us`, `channel` (the lane, 255 for the bus or application) and `detail`. It reads the RAM ring only, which starts empty at each boot: after an MCU reset it lists only the new boot, beginning with its `reset` event, and a copy written by `log save` is not read back (backlog S30). Events are listed below. |
| `log clear` | Clear RAM events while retaining the MCU reset reason. |
| `log save` | Explicit guarded diagnostic snapshot, write-only: nothing in the example reads it back. Refused by the flash-write gate with its reason (below), then `log_store_unavailable` (no store attached) or `log_save_failed` (the medium failed; its contents may have changed). |
| `log reset-test software\|task-watchdog` | Explicit released-axis/no-SYNC test hook, if attached. Software reset reboots immediately and may interrupt the reply; task-watchdog requires actual SDK panic-on-timeout and subscription. Refused by the flash-write gate with its reason (below), then `reset_test_refused` (no hook, or a test pending) or `reset_test_unavailable`. |

The board must supply reviewed routes, acquisition permissions and a suitable stop-line
configuration. Release proof and absence of active/pending SYNC are required for flash
writes. A check can report a configuration mismatch while retaining independent released
state evidence, permitting a corrected pending-table save. Reboot acknowledgements are
independent of repeated startup checks and do not restore motion qualification.

`log show` names each event (`ApplicationEventKind`): `reset` (MCU reset, `detail` the raw
platform code), `emcy` (`detail` the emergency error code), `alarm` (a drive fault appeared),
`presence_lost` (an owner no-response on an attached axis, once until it answers again, or a
checked startup lane's presence miss), `presence_returned`, `self_repair` (the owner's resync
count rose, `detail` the count), `stop` (a stop terminal, `detail` its outcome), `drive_reboot`,
`startup` (`detail` 1 started, 0 refused, 2 ended) and `lane_returned`. Only an observed
boot-up, a boot-up frame or the owner's boot-up count, is a `drive_reboot`. A lane that checked
startup had lost (a check that ended unavailable or unresolved on a silent lane, or a presence miss) and that
answers again with no boot-up is a `lane_returned`: it is rechecked as after a reboot, and a
passed recheck needs `startup ack`, but no reboot is claimed (backlog S74, 2026-12-15; earlier images logged it as
`drive_reboot`). Each such outage ends in exactly one `drive_reboot` (a boot-up observed during it) or
`lane_returned`, however many misses it held: a further miss, such as the owner's timeout marker, adds no event
and does not suppress the return (2026-12-16; before that, S2 image Z runs 792 and 796 logged only
`presence_returned` there). This follows heartbeat consumer practice (CiA 301; CANopenNode `CO_HBconsumer` reports one timeout, then
one start or remote reset) and alarm practice (ISA-18.2, IEC 62682: one activation and one return to normal per
episode). A configuration change queues a recheck without reporting a
reboot. If a boot-up arrives while commissioning holds that recheck, the
log records it and the selected stop policy still applies. Repeated boots
before the check passes do not request additional peer stops. A passed
check restores notification even when acknowledgement is still due.
Any other value prints `unknown`.

Flash-write gate (backlog S31, 2026-12-15). `config save`, `log save`, `log reset-test`
and `record save SLOT` share one gate with `startup end` and refuse with the
first condition that fails, changing nothing: `startup_not_engaged`, `startup_busy`,
`owner_busy`, `sync_active`, `controller_inhibited`, then the release check:
`controller_not_ready` (the latest runtime status had no ready controller),
`release_unchecked` (a controlled declaration outside the startup lanes has no check),
`release_unresolved` (the lane's check ended quarantined, or its route is quarantined now),
`release_route_changed` (epoch, target, binding or node generation changed since the
check, as after a drive boot-up), `release_unproven` (no positive released observation:
the check did not reach its state read, the drive reported itself not released, or a
command, fault or boot-up withdrew it) and `release_stale` (positive released evidence
read longer ago than the 10 s per-axis budget). A lane that fails for any other reason is
named before one whose evidence is only stale. Each `release_*` refusal names its lane:
JSON `"axis":N` after `"error"`, text ` axis=N`; `release_stale` adds `"age_ms"` and
`"budget_ms"` (text `age_ms=A budget_ms=B`). `startup end` checks `runtime_busy` and
`operation_retained` as well (below). Before these reasons the record save answered
`flash_write_requires_released_axes_and_no_sync`, `config save` `refused` and `log save`
`log_save_refused_or_failed`.

Startup will not begin another pass while a loss, return, reboot or peer
stop notification awaits its owner. Starting a pass cannot acknowledge
any of them. A lifecycle change during a bus outage invalidates the
old presence when observation resumes. A new Online indication requires
evidence from the current node generation. An SDO response captured on
a strict recovery boundary cannot announce a return, even if the worker
processes it later. The [owner history](can_owner.md#application-presence-and-repair)
still shows the frame and any terminal result.

### Startup activity

On a responsive console, take two samples with fresh request IDs. Use the
same lane for both. The following example inspects lane 1.

```text
@11 startup show 1 wait
@12 startup show 1 activity
@13 startup show 1 activity
```

The activity reply contains the current `wait`. Each `_us` field uses the same
monotonic clock and is a decimal string in JSON. Missing values print as
`unknown` in text and `null` in JSON. A known zero is valid.

| Field | How to read it |
| --- | --- |
| `now_us`, `owner_us`, `advance_us` | Console dispatch, the owner's cached time (initially zero) and the last accepted recipe advance since begin. If owner time advances while the recipe time stays behind, check the supervision callback. If only console time advances, check owner service and clock delivery. Equal times in one sample cannot establish a stall. |
| `since_us` | Start of the reported wait. For `advance` this is the end of passive listening. A change between worker passes can be dated one pass early. For `none` the value is `null` in JSON and `unknown` in text. |
| `active_axis`, `cutoff_us` | The lane with a started check and its exclusive deadline. The deadline appears only when a lane is active and belongs to that lane alone. |
| `commissioning` | Whether commissioning reserved the requested lane's node at the last advance. A queued lane can be behind a peer, reserved, or both. A retained reservation can span gaps between uploads. |
| `handoff_us`, `handoff_accepted` | Latest SDO frame offered on the requested route and, if known, the transport's answer. This [history](can_owner.md) can predate the wait or belong to another operation. Correlate with the bus trace for transmission or a response. |
| `read_id` or `discovery_id`, `retained`, `operation_id` | During a shared storage wait, the local operation and whether its result is complete. A scan can own the read. Only a matching console operation supplies `operation_id`. Inspect `result ID` before any explicit `release ID`. Never substitute the native serial. |
| `slot`, `generation`, `marker_done` | For `marker`, the exact owner request and whether its terminal is awaiting collection. A terminal can record failure. Querying the marker leaves it in place. |

Total silence needs an independent clock, UART, reset and bus capture.
A console query needs a running dispatcher. It cannot diagnose a stopped
dispatcher by itself.

`startup show AXIS wait` names what the lane
waits for: `none` (not checked by this startup, its check finished, or nothing is
scheduled), `passive` (the passive window; nothing is sent), `advance` (the window has
ended but the recipe has not been driven since, or the owner time it receives is still
behind the time `startup start` received), `read_context` (the next check waits for the application's
shared read context: another read runs or its retained result has not been released),
`discovery` (the same for a discovery scan or its unreleased result), `queued` (scheduled and waiting for a turn or for commissioning to finish), then the lane's own check stages `step` (a session settles, a
known Stopped state keeps the node from SDO service, or a quarantined route awaits its
resync, another owner's marker or local work), `marker` (the reuse marker's reply), `probe` (probe or identity read) and `read`
(the state or configuration reads). Only the own stages run under the per-axis budget;
the others last as long as their condition holds and are never cleared by the recipe. A
reboot recheck behind a retained `read` result therefore shows
`wait=read_context` with a growing `wait_ms`; `release ID` of that result lets the
recheck proceed. `heard` includes a heartbeat or boot-up processed during
passive listening (`passive_ms`, 500 ms on this console) or the lane's own
probe. The passive window ends at its cutoff even if the worker runs late.
A heartbeat cached while a lane waited for its turn does not count as a
new observation by its probe. A drive whose
producer heartbeat (1017) is 1000 ms can stay silent through the whole window and shows
`heard=false` with `answered=true`; that is not a fault and does not block.

`marker_unavailable=true` (image X, 2026-12-15) means the lane's route was quarantined
and no reuse marker could reopen it, so the check ended `unresolved` at once instead of
waiting out its budget as `wait=step`: the binding's policy is `reuse none`, its reuse
is stopped, or every listed marker object is a retained or the last completed pair on an
otherwise idle route. On the S2 bench a node powered off through a startup check filled
all four retained pairs exactly (below); its boot-up kept them, so each further
`startup start continue` ended the same way and `startup end` stayed refused
`release_unresolved`. Since backlog S73 (2026-12-16) an observed boot-up retires the
pairs retained before it when no frame of the route is in local TX (CiA 301: a reset SDO
server cannot answer a request sent before its boot-up), so the reboot recheck sends a
listed marker and ends `ack_required` with no `reuse` line (host-tested,
`testStartupMarkersExhausted(true)`). The flag remains for pairs exhausted without a boot-up, for
example a node that answers again on heartbeats alone. The way back sends nothing and keeps startup engaged:
`useaddr N`, `reuse nomarker`, `reuse accept` (the owner reopens the route without a
marker, as accepted risk), `reuse marker`, then `startup start continue`,
`startup ack AXIS` and `startup end`. Under `reuse none` with a listed object still
free, `reuse marker` and `reuse accept` send one marker instead. Host-tested (`testStartupMarkersExhausted`,
`sdo_reconciliation_test`). On the S2 bench (image Y, 2026-12-15, runs 757 to 764, before
S73) node 2, silenced by NMT Stop, filled the four pairs; its NMT Reset Node boot-up ended the recheck
with `marker_unavailable=true` at once, and the way back above ended `ack_required` and
`startup end` passed after a fresh `startup start continue`.

The startup gate covers `enable`, moves, `velocity` and every other command the runtime
marks as motion: each answers `startup_check_required` until the lane passed and, after
a reboot recheck, until `startup ack AXIS`. While the recipe runs, ordinary lines other
than the inspection, `startup`, `config`, `log`, `result` and `release` lines answer the
same. `mode` and `motor-release` are not motion to this gate and stay explicit commands,
so once the recipe is idle a drive that powers up enabled can be released before the
acknowledgement. The S2 bench attaches the startup table's console axes itself in this
mode and prints `CONSOLE startup axis node=N lane=L attached; motion_allowed=0|1, nothing
sent`. The selected node goes first. When it does not fit the heap, the bench detaches
another node's idle axis once per selection and prints `CONSOLE startup axis node=N
detached for node=M reason=memory; nothing sent`, or `CONSOLE startup axis node=M refused
reason=memory; node=N detached, nothing sent` when the selected node still does not fit.
Without a detach it prints `CONSOLE startup axis node=M refused reason=memory; nothing
sent` once. See the [S2 bench README](../examples/s2_bench/README.md#shared-console).

Expectation policies (2026-12-15). After the identity, which is always compared exactly,
the recipe reads each lane's mode (6061), producer heartbeat (1017), ramps (6083/6084), DI
configuration (2400) and the selected PDO maps, and treats each group by its policy:
`off` reads nothing for the group (mode and heartbeat are still read for the report),
`report` lists a difference from the table's value but never blocks, `exact` blocks on
any difference and `range` blocks on a value outside the inclusive bounds. A range applies
only to the ramp times and the heartbeat word; mode, DI and map words are codes. A
blocking difference gives `config_mismatch` and `motion_allowed=false`; a reported one
leaves the outcome `passed`. The default recipe reports every group, because a test bench
changes its drives' ramps, mode and heartbeat between runs; a machine with commissioned
values sets `exact` or `range` and saves the table. Records saved before schema 3 load
with each enabled comparison as `exact` and each disabled one as `off`, so a stored table
keeps blocking as before until its policies are changed and saved.

Host evidence-age cap (2026-12-14). Checked startup sets each controlled lane's maximum
host evidence age (`SdoClient::setServiceAge`), which decides how long an NMT or service
observation stays current for SDO admission. The cap is its own setting, not the 500 ms
passive window. `startup start` uses a 500 ms quiet cap for a lane whose producer
heartbeat is disabled (1017:00 = 0) or not yet read, so that an older NMT observation
does not stay current forever. A boot-up no longer needs the cap: since 2026-12-15
(backlog S64) it leaves the exact NMT state unknown and admits probe reads and markers.
Once the lane's check reads a nonzero producer time h
milliseconds, the cap becomes the larger of 500 ms and 1.5 h. CiA 301 only requires a
heartbeat consumer time longer than the producer time; the factor 1.5 is a common
choice, not a number the standard sets. Each new check of a lane starts again from the
quiet cap. `startup age AXIS MS` replaces the rule for that lane and `startup age AXIS
auto` restores it.

`startup end` leaves checked startup and returns the console to its policy without a
startup. It is refused, with nothing changed and nothing sent, as `startup_not_engaged`,
`startup_busy` (the recipe runs), `owner_busy` (owner work active or queued, or an NMT
request pending), `sync_active`, `runtime_busy` (a runtime job or a typed command is
pending), `operation_retained` (release the retained result first),
`controller_inhibited`, a release-check reason (`controller_not_ready` or a `release_*`
reason with its `axis`, above) or `startup_refused` (a reboot's stop request or event not
yet taken). The release-check reasons mean a controlled lane lacks current released
evidence from the recipe's own state read no older than the 10 s per-axis budget, the
same evidence `config save` and `log save` need; `release_stale` means only the age is
over the budget, so a new `startup start continue` renews it. An admitted
`motor-release`, `mode`, stop or motion line withdraws that evidence, so the path after
releasing a drive is `startup start continue`, then `startup end` within 10 s of its
result; a lane whose drive is absent can be taken out of the table with
`nodes enable NODE off`. The end is allowed after a `config_mismatch` outcome. It clears
no fault, execution uncertainty, stop-line state, acknowledgement or report, so
`startup show` stays readable, and gives each lane the evidence-age cap it had before
the startup. The motion gate, the reboot recheck and its stop-other-axis request end
with it: a later drive boot-up is handled as on a console that never engaged startup.
The event log records `startup` with detail 2 (1 for a started check, 0 for a refused
start). A later `startup start` runs every check again. The flash writes (`config save`,
`log save`, record saves) need engaged startup with released evidence, so they are
refused after `startup end` until a new `startup start` provides it. Reply: JSON `"ok":true`, text
`OK startup ended; nothing sent`. On the S2 bench the raw letters and `T` routes are
admitted again, and the bench gives back each startup-placed axis that no arming named,
printing `CONSOLE startup ended; node=N detached, nothing sent` (or `kept reason=R` with
disarmAxis's refusal). Its `u` then gives the placed recipe back with the console
(`console=closed`; backlog S71). A `config set` or `config defaults` edit that neither
`config save` nor `config load` has settled keeps it (`console=kept:config`). The reports and
`startup age` settings go with the recipe; the next `startup` or `config` line places a new
one, which reads the stored table again (`ProbeConsole::startupKeeps`, `releaseStartup`).

## Runtime node table

`nodes` reports occupied slots and compiled capacity. `nodes slot SLOT` accepts a zero-based slot. The remaining node commands address a CANopen wire ID in 1..127. Numeric arguments are decimal.

| Command | Result |
| --- | --- |
| `nodes show NODE` | Slot, profile, role, enabled state, binding generation, product expectation and observation timing |
| `nodes add NODE controlled\|monitor-only [VENDOR PRODUCT]` | Declare a local route up to capacity. A full table returns `requested N, fits M`. |
| `nodes remove NODE`, `nodes rebind NODE NEW` | Retire the idle binding and its dependent evidence. |
| `nodes role NODE controlled\|monitor-only`, `nodes enable NODE on\|off` | Replace an idle declaration. Disabled entries remain visible. |
| `nodes observe NODE PERIOD_MS STALE_MS`, `nodes health NODE` | Set two positive intervals in milliseconds and inspect independently timed passive observations. |
| `memory` | ESP heap capabilities, CanTask stack, measured task pages and live SDK task count. |
| `memory task INDEX` | One live task's name, configured stack bytes and minimum free stack bytes. The first page is 0. |
| `memory node SLOT`, `memory node SLOT blocks` | Compiled and placed per-node bytes, then additional blocks and a placed total that counts composite members once. |

With the CAN runtime attached, an uncertain terminal, or a stop without its own checked standstill, fences motion on its slot. `nodes remove`, `rebind`, `role` and `enable` then answer `node_busy` until a checked stop or an acknowledged standstill (for example through `repair reconcile`) retires the fence. Lines of the upload-only commands `probe`, `read`, `discover`, `monitor` and `capture-read`, and typed `CanCommandKind::READ_STATE` commands, cannot change drive state: an uncertain terminal keeps `uncertain:true` and counts in the slot's uncertainty generation, but sets no fence (backlog S60). While another effect fences the slot, such a terminal renews that fence's generation and time. Sub-commands that read under another command, such as `home read` or `velocity read`, keep their command's classification and still fence. The edit still waits for the owner's SDO route to settle; a route left unresolved by an unanswered request refuses it with `node_busy_or_route_conflict`. That guard keeps late replies apart from a later route on the same identifiers and is not cleared by the removal. On a host reproduction with the node supervisor's probes attached, as on the S2 bench, `useaddr N`, `reuse nomarker` and `reuse accept` after reuse stopped let the owner settle the route without a marker, sending nothing, and `nodes remove N` was then admitted; `reuse nomarker` before the read has the same effect. Without probes reuse never stops; since image X (2026-12-15) `reuse accept` still takes the policy's step on the unresolved route, so the same three lines settle it (host-tested at the owner, `sdo_reconciliation_test`).

Input consumes at most one command per service poll. Deferred S2 route dumps are paged by complete rows through the bounded output path. Stops and retained command replies take precedence at row boundaries. Link backpressure can delay physical delivery of any reply. The runtime keeps admission and terminal identity across that delay. A diagnostic or an unadmitted refusal may be discarded whole, with a counter.

On the S2, UART0 defaults to 2,000,000 baud for the application console (3,000,000 before backlog S45). The host runner's `--baud` must match the image. S3 uses USB Serial/JTAG. [Measured S2 UART rates](bench/20261202-p75-runtime/README.md)

## Reference repair policy

These commands run in the CAN worker. Slots are zero based. Use the same commands in the human and request-ID JSON modes. A JSON time or token is a decimal string. Unknown observation times are null. Policy changes take effect in RAM.

| Command | Result |
| --- | --- |
| `repair status SLOT` | Presence, cause, wire node, supervision generation, bus observation, stale/fault status and accepted-correlation mark. |
| `repair status SLOT counts` or `times` | Operation totals, consecutive misses, repeats, suppressed events, last attempt/success/error/seen and last error. |
| `repair status SLOT repair` or `stop N` | Current repair step, fault-clear accounting, retained repair result or a specific quick-stop attempt. |
| `repair get SLOT FIELD [staged]` | Current or staged field. An absent staged policy returns an error. |
| `repair set SLOT FIELD VALUE`, then `repair apply SLOT` | Validate the complete candidate. A busy application retains the staged policy. Each further set starts from the staged fields. |
| `repair transfer SLOT [N]` | Latest managed transfer and original deadline, or the indexed attempt with actual owner ticket, parent ticket, SDO outcome, read effect and uncertainty. The summary's `permitted` field identifies a per-object override that made the read repeatable. A read already classified R can repeat under the configured count with `permitted=false`. |
| `repair reconcile SLOT` | Request a new checked standstill observation for the current inhibit. Inspect `status SLOT repair` for its terminal. |
| `repair incident SLOT` | Request one reviewed incident acquisition for the selected, faulted and idle slot with automatic fault clear enabled. This can lead to a reset. Withhold it for unidentified or restart-only faults. A conflicting current EMCY blocks the reset at dispatch even with `603F=FF05`. The attempt still consumes clear budget. Inspect `repair status SLOT repair`. Fault and history reads retain their original effects. |
| `repair bus`, `repair queue NAME`, `repair event N` | Interface and aggregate health, queue depth/capacity/high-water/overflow or the Nth retained transition (zero is oldest). Queue names are command, results, events, tx, rx and trace. The interface uses slot 4294967295. |
| `repair bus-policy [ERRORS_PER_SECOND EVENT_INTERVAL_US]` | Read or set the controller error-rate threshold and bus event interval. |
| `repair bus drops`, `repair event-status SLOT\|bus KIND` | Native RX/TX losses or the most recent emission and suppression count. Kinds 0 through 4 denote degraded, offline, returned, boot and EMCY. Kinds 5 through 10 denote bus-off, passive, restart started/succeeded/failed and overflow. |
| `repair controller`, `repair schedule FIELD [VALUE]` | Read the last scheduled restart, next due time and consumed budgets, or inspect/change a validated schedule field. |

All values for set/get are unsigned decimal integers. Flags accept 0 or 1. Role 0 means Required and 1 means Optional. Reuse 0 keeps an unresolved channel quarantined, 1 accepts ordered-server risk with a marker (default), and 2 accepts that risk after local retirement without a marker.

| Node fields | Interpretation |
| --- | --- |
| enabled, role, degraded-after, offline-after | The default consecutive miss thresholds are 2 and 5. Disabled rows remain visible. |
| response-timeout-us, reuse-policy, read-retries, write-retries, motion-retries, other-retries, retry-backoff-us | Response timeout belongs to the binding. R and W limits are 0 through 3. M and N require 0. Counts start at 0. Backoff doubles inside the caller's original deadline. |
| probe-interval-us, event-interval-us, heartbeat-timeout-us, stale-age-us, boot-grace-us | The probe interval is positive. Heartbeat handling needs an observed producer. A zero age or consumer timeout disables that threshold. |
| quick-stop-repeats, automatic-reconcile, standstill-age-us | Zero through three additional quick-stop attempts, opt-in stop/read/reconcile, inclusive maximum age for checked standstill. |
| automatic-fault-clear, fault-clear-window-us, fault-clear-per-window, fault-clear-per-boot | The default disables clearing. Opt-in needs a named, current alarm report on an idle/released drive and positive limits. |

The CAN worker sends at most one presence probe per enabled, controlled slot per probe interval, and only while that slot is idle and no stop is pending. On an open route only an Offline slot is probed, with a `1000:00` read. A route still unresolved after the owner's own resync step under reuse 1, with reuse not stopped, is probed at any presence but Disabled, with the next marker of the binding's list (`1000:00`, `1018:01` to `1018:03`) that the owner still admits. Ordinary work on such a route is refused before it is sent, so this marker is the slot's only way back to Online, and an unanswered one is one more miss toward Offline. It counts as the application's explicit marker, also after a best-effort stop. A probe never repeats the operation that left the route unresolved and changes none of its evidence. Reuse 0 and 2 get no marker probe. Each timed-out request retains its object pair, and the adapter keeps four. With the default list, when the request that left the route unresolved named another object, the third probe marker of a long absence overflows them and stops reuse (`reuse_stopped` in `reuse` and `health link`); from then on probes send nothing until `reuse accept`, whose owner step sends the next eligible marker. When that request named a listed object, as a startup probe of `1000:00` does, the owner's marker and two probe markers fill the four pairs exactly: nothing overflows, reuse is not stopped, and no listed object is left, so probes send nothing (S2 image X, 2026-12-15). Until backlog S73 (2026-12-16) a boot-up kept the pairs; now an observed boot-up with no frame of the route in local TX retires them, and the next probe marker or startup recheck finds a listed object again. Without a boot-up, `reuse accept` then takes the policy's step as the explicit decision: under `reuse marker` it reports `MARKER_UNAVAILABLE` and sends nothing, and after `reuse nomarker` it reopens the route without a marker. With the CAN runtime attached, `reuse` and `txlifetime` lines pass the Offline and Disabled presence gate, as `repair` and `health` do, so `reuse accept` is accepted for the Offline node that needs it.

In the `reuse` reply, `marker_pairs_exhausted` can be true even when
`reuse_stopped` is false. Every configured index and subindex on this
unresolved route then matches a retained or last completed transfer.
False alone gives no permission to transmit. The query leaves the route,
policy and schedule unchanged.

Restart schedule fields are enabled, minimum-interval-us, maximum-backoff-us, window-us, attempts-per-window, attempts-per-boot and operation-budget-us. The default disables scheduling. Check the effective values with `repair schedule FIELD`.

`repair controller` reports `episode=true` while a controller cause (bus-off, RX overflow, TX expiry or a failed install) waits for a retired recovery. A cause reported while a recovery runs stays for the next one. With scheduling disabled, or once `attempts-per-boot` is spent, only an explicit `recover` retires it, and the episode stays shown until then. Such an episode is not runtime work: the S2 bench `u` can close the console (`console=closed`), and a reopened console shows the same episode. While the enabled schedule can still make an attempt, including during its backoff or a spent window, the episode keeps the runtime busy (`console=kept:runtime`) until that attempt's result is taken. Enabling the schedule later waits a full `minimum-interval-us` before the first attempt.
