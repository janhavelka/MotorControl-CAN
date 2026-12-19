# Can firmware use every CL86-C feature?

**Driver prompt audit · 19 December 2026 · baseline `04b71ec4`**

**Keep the eight packages. Change what counts as finished.** The
[sequence](SEQUENCE.json) covers the right product and the
[ownership split](../optional/README.md) keeps machine policy with the
consumer. The main risk is that a bench command works, yet the firmware
developer has to copy part of the bench application to use it. A second
risk is asking for hardware evidence that the present software cannot
collect.

This review of [P1–P8](README.md) contains 22 findings and recommendations.
No device support or [progress verdict](PROGRESS.md)
changed. The hardware evidence covers two CL86-C specimens of one firmware.

## Decisions before the next run

| Priority | Where | Recommended change | What would close it |
| --- | --- | --- | --- |
| First | P7 and every package | Track each usable procedure through the installed API | A caller can find the request, prerequisites, result, test and evidence, or see exactly why it is unavailable |
| First | P8 with P1 and P2 | Build one small consumer early and reuse it for qualification | The consumer sends a real request and interprets its result without console code or invented evidence |
| Before the affected trial | P1–P6 | Resolve the specific admission, evidence and restoration gaps below | Host tests exercise both allowed and refused paths before any missing physical measurement |
| At handoff | P7 and P8 | Reconcile the supported subset against the full inventory | Each unimplemented or unmeasured function has a named owner and next decision. A partial product stays labelled partial |

Keep P7 first and P8 last. Use P8's consumer during P1–P6 so that packaging
or missing public calls surface while their owners are working. Do not add
a scheduler, job engine, retry policy, persistent machine settings, trajectory
planner or new board campaign to meet these criteria.

## What should cross the firmware boundary?

| Layer | Responsibility to demonstrate |
| --- | --- |
| Portable core | Exact units and effective native values, profile-specific object semantics, typed requests, step order, validation, result inspection and explicit uncertainty. No hidden I/O, clock, retries or storage. |
| Optional CAN owner and adapter | One receive path, dispatch while an SDO is active, per-axis binding, admission and final transmission checks, withdrawal, completion and invalidation on a changed route or boot. |
| Examples and bench | Supply time, hardware and measured facts, exercise the public calls and retain evidence. A CLI or script may select a procedure. Its driver logic must also be callable without that CLI or script. |
| FieldCore or MachineCore | Map machine axes to drives, choose deadlines and physical limits, schedule calls, own calibration and records, decide recovery and coordinate a machine. |

Use the [common session](../../../include/MotorControlCAN/AxisSession.h)
where it expresses the action. Keep Lichuan configuration and CANopen services
in their existing typed interfaces. A device-specific operation can be
fully reusable without becoming a common axis method.

## Findings and recommended fixes

### P7 · [Coverage and missing functions](P7_coverage.md)

**1. The inventory counts objects but cannot establish working operations.**
The allocation covers all 99 indexes, 202 EDS entries and 53 manual items
exactly once. The [operation checker](../../../scripts/check_lichuan_operations.py)
counts 193 implemented read entries, 15 setting entries and 23 manual
workflows. It also reports 92 blocked setting or workflow rows. Those
overlap with actions such as saving and moving. Counting them as missing
setters would inflate the backlog. All four hardware qualification counters are zero, despite
[retained observations](../../hardware_bench.md). No completion percentage
can be inferred.

Extend the [existing operation map](../../reference/lichuan_operations.json)
using stable [ledger keys](../../reference/lichuan_objects.json). For each
applicable read, write, procedure and effect, record the owning package,
typed entry and checked result, minimal C++ example, registered test, and
fixture or explicit reason for exclusion. Separate supported use, experimental
use, unresolved evidence, and established non-applicability. Keep documentation,
implementation, host testing and physical evidence independent. Include
mode changes, fault edges, discovery, NMT, heartbeat, EMCY, PDO and SYNC
even where one object or no object identifies the whole procedure. Keep the
four reserved and four withheld declarations visible.

For example, split `2300` into standalone upload, save, factory restore and
cold verification. A supported save path can coexist with a restricted read
and an unknown retention set. Give each a separate verdict. For every
confirmed, applicable feature still missing a public call, assign an
implementation and test. A missing call by itself cannot justify exclusion.

**2. A wrong route can pass validation.** In memory, each of these changes
independently passed the current checks.

| Checker | Deliberate change that returned no errors |
| --- | --- |
| `check_lichuan_operations.py` | Bind `save_parameters` to `Actions.prepareStop` |
| Same | Replace the prompt 33 read binding for `607A` with the tuning read binding |
| Same | Remove every EDS operation binding. No EDS entry currently declares an `operation_coverage` facet. |
| [Prompt checker](../../../scripts/check_promptset.py) | Duplicate `1009`, omit `100A` and omit manual item 53 in P7 |
| Same | Mark P7 and P8 complete using the unrelated prompt 31 report and 9 December bench index |

`binding_errors` checks family and function shape. Read bindings use historical
prompt numbers. The progress check looks for directory prefixes. Require
the exact operation and applicable object or procedure, a behavioral test
that observes the expected transfer or refusal, and the matching package
report. Test the five counterexamples above. Derive or validate P7's table
against stable keys so reordering the manual list cannot change ownership.
P7 can close on a reconciled inventory with links to existing observations.
P8 needs evidence from its actual consumer build.

**3. Gaps can fall between packages.** P7 says to fix small gaps and assign
others. The receiving package has no explicit check that it consumed those
assignments. The [coverage guide](../../coverage.md) still gives 191 reads
and 14 settings in R13 and says there were no node-setting trials. The
[December record](../../reports/prompt_61.md#december-results) is newer.
The [backlog](../../backlog.md) still refers to additional fixtures and
historical owners.

Have each package read and return its P7 rows. Reconcile stale summaries,
test the actual identity dialect and reject ambiguous profile selection
(D18). Close I04's standalone signed `605D` read in P1 and unsigned
`2301` and `2302` reads in P5 through typed getters, including wrong width,
abort and timeout cases. An action prerequisite cannot close a missing getter.
Keep any unresolved read effects explicit under Q20. Do not promote an
isolated upload permission to ordinary access.

### P1 · [Enable, mode, release and stops](P1_enable_stop.md)

**4. A single refusal rule gives the wrong result for a stop or release.**
Work item 1 groups nonzero speed and unresolved writes with invalid inputs.
The [release decision](../../../src/profiles/lichuan_c/Actions.cpp) can
return `ALREADY_RELEASED` without sending a frame even with nonzero speed
or a fault. That result cannot establish standstill. A moving axis may
need an explicit stop while another result is uncertain.

Specify expected results per action, mode, loop and start report. Test
stale enable refusal, no-op release, moving halt and quick stop, occupied
channel and lost reply. Preserve the first failure and the independent stop
outcome. Check mode request against displayed mode. A reported mode number
alone grants no torque or cyclic mode support (D17).

**5. Enable movement and release after halt need caller-visible outcomes.**
[Run 098](../../bench/20261209-attended/README.md) showed movement at word 7
from `4050/0014`. Run 088 reached `C031/0015` with zero reported speed and
an unresolved running indication. Test the actual gates for S57 and S58.
Keep the remaining `8033/0001` cancellation and mode 3 idle cases explicit.
Distinguish a normal transition from an experiment, disclose possible
displacement before enable and keep contradictory state unqualified.
Link the post-restart holding measurement to P3. A stationary shaft or
status bit cannot establish holding torque.

### P2 · [Motion, units and records](P2_motion.md)

**6. The chosen velocity capture cannot qualify the whole record.**
[5 December](../../bench/20261205-p66/runs.zip) run `068-n1vel` read
`2201=1000` but began at `8050/0011` and ended with an uncertain stop.
The [reviewed record](../../records/lichuan_c_velocity_forward.md) specifies
`C050/0015`. In [8 December](../../bench/20261208-attended/runs.zip)
`c1208/019-n1-vel-deadline` and `025-n1-vel30-after`, trials 281 and 286
started at that pair, read the same subdivision and finished with
`stop=1 uncertain=0`. Both ran forward at 30 rpm. Neither capture contains
its own loop-setting read.

Review those two runs first. Establish the missing loop and identity
continuity or keep the record closed. Limit any new record to evidenced
conditions and retain the original refusal test. Address S22 before opening
it. [Record checks](../../../src/profiles/lichuan_c/RecordChecks.cpp) bound
the maximum enable window. [Velocity options](../../../src/profiles/lichuan_c/Velocity.cpp)
allow a zero window and spacing. Test too-short observation schedules and
insufficient stop observations against the measured schedule. Keep the
2 s window and 300 ms spacing scoped to the trials.

**7. Native endpoints leave gaps in the firmware API.** Add explicit
absolute, relative and wrapped-angle cases through the common session,
including actual versus commanded base, sign, rounding and stale or changed
reference. Test signed velocity and direction scope separately. Check
`2200` read versus unsupported write, `2201` changes and invalidation of
scale-dependent work. Verify [feedback calibration](../../../adapters/owner/LichuanAxisProfile.h)
independently for position and velocity, including expiry. For short moves,
asymmetric ramps, replacement and buffering, compare requested, encoded,
read-back and measured effects. Keep the acknowledged but unchanged ramps
in [714 and 717](../../bench/20261210-attended/README.md) as regression cases.

### P3 · [Commissioning and persistence](P3_configuration.md)

**8. The address-change claim exceeds the observation.** P3 and the
prompt 61 summary say the active address changed to 5. [Runs 373–383](../../bench/20261210-attended/README.md)
show a timeout, traffic at `705` and a local refusal of `useaddr 5`.
That is candidate activity. No matching SDO response on the new route
identified the drive. The [core](../../../include/MotorControlCAN/profiles/lichuan_c/Communication.h)
already accepts a switched candidate with its own deadline.
[`ProbeCommissioning::confirmNodeSetting`](../../../examples/common/ProbeCommissioning.cpp)
rejects `REQUESTED` and caps `BEFORE` at the original deadline.

Correct the claim. Close S28 by demonstrating explicit route retirement and
a caller-selected new session through the public API. Keep the two confirmation
slots bounded, with separate identity evidence on an isolated peer. Test an
expired original deadline, neither candidate responding, a wrong peer, late
replies and restoration. Keep stored address, active route and cold activation
separate. Never replay the original uncertain write.

**9. Retained heartbeat does not cover heartbeat configuration.**
[`prepareCommunication`](../../../include/MotorControlCAN/profiles/lichuan_c/Communication.h)
supports only raw 0 to 1000. Both drives now retain 1000. Add S56 to P3.
Decide the supported periods, disabling and reverse transition. For each
supported change test typed admission, readback, observed cadence and
restoration. For unverified choices test refusal. Keep host bitrate reopen,
physical switch selection and active communication distinct.

**10. The persistence comparison lacks a per-field completion rule.**
The [factory trial](../../reports/prompt_61.md#december-results) matched
20 backup fields while heartbeat, mode and state changed. The [cold check](../../bench/20261216-targets/README.md)
also showed a retained target with a reset actual position. A save reply,
an unchanged value or a backup match cannot settle all three questions.

For each eligible field or group distinguish volatile write, save,
unsaved cold restart, saved cold restart and factory restore. Record before,
changed readback, first read before reapplication, restored value and
uncertainty. Mark untested cells explicitly. Include map and timer state
with P4 and release, retained targets and reference validity with P1/P2.
Check the attempt budget across address changes and MCU restarts. S27's
address counters do not track a physical unit through either. The caller
owns that budget. Reuse the factory trial and avoid extra flash writes
solely to fill a table.

### P4 · [PDO and synchronization](P4_sync.md)

**11. A PDO inventory can leave configuration unimplemented.** The
[previous remapping assignment](../archive/v2/18_pdo_configuration.md)
called for typed changes. The [current interface](../../../include/MotorControlCAN/profiles/lichuan_c/PdoConfiguration.h)
provides particular TPDO1 transitions and restricted RPDO requests.
For each of the four receive and four transmit records distinguish map
observation, configuration and actual use. Cover identifier collisions
including S25, direction, payload, transmission type, inhibit and event
timers, readback, partial writes and restoration. Require reachable calls
for supported edits and refusal tests for the rest. A receiver timer needs
its own observation before assigning any host-loss behavior.

**12. Three synchronization claims need separate answers.**

| Claim | Existing evidence | Recommended decision test |
| --- | --- | --- |
| Feedback timing | [10 ms TPDO counts](../../reports/prompt_56.md#sync-10-ms-30-minutes) | Report delivery and sample origin separately. Refuse stale same-ID frames after remapping. Require actual mapped fields and qualified timing for same-cycle decisions (Q27). |
| Common start | [Target visibility](../../bench/20261216-targets/README.md#target-only-result) and [Shutdown without another pulse](../../bench/20261217-clocked/README.md) on node 1 | Keep Q28 gated. Independent bus timestamps can settle wire order. They cannot alone establish internal latching or remote withdrawal. Without evidence on both drives, test rejection of start through the existing [RPDO path](../../../src/profiles/lichuan_c/PdoConfiguration.cpp). No raw workaround. |
| Common stop | [Independent move and group stop](../../bench/20261217-pair/README.md), plus a single-drive asynchronous quick stop at rest | Decide M16 shared-frame stop separately from per-axis stop requests. Retain collision refusal unless a specific shared route is proved. Preserve independent stop outcomes under fault, refusal, loss and pressure. |

A defensible unsupported result can finish an investigation. Missing
instrumentation is a blocker. If a common trigger becomes admissible, report
wire skew, both shaft starts, resolution and repeatability separately. A
consumer decides acceptable machine skew. Avoid repeating S2-only timing
runs or turning independent moves into a synchronization claim.

### P5 · [Faults, reference and communication loss](P5_faults.md)

**13. Recovery paths need distinct tests and consistent evidence.**
The [fault inventory](../../reports/prompt_50_fault_evidence.json) separates
failed trial 5323 from nine subsequent `2301` attempts. The
[`AlarmClearMethod` comment](../../../include/MotorControlCAN/profiles/lichuan_c/Actions.h)
and [physical cases](../../fault_reference_actions.md#physical-cases) count
it within nine. Reconcile those summaries. Keep the later observations
scoped to the tested mode and FF05.

Test the [existing sequences](../../../src/profiles/lichuan_c/Actions.cpp)
independently. Controlword reset uses `0080 → 0000`, vendor reset uses
`2301` with `1 → 0`, and counter zero uses `2302` with `0 → 1 → 0`.
The `ALARM_CLEARED` release row uses `0080` alone. Inject a lost reply at
each edge in host tests. Keep register,
history, EMCY, release, actual zero, invalidated reference and permission
to move distinct. A zero counter cannot establish a home. Reuse retained
faults. No deliberate fault induction is needed for these host cases.

**14. A recovered link cannot settle an earlier command.** Include a
two-node test for boot during a write, late or duplicated SDO, one silent
node, bus-off and loss of cached observations. Require unaffected peer
service where the interface remains usable, explicit re-identification and
fresh input, limit, reference and mapping evidence before reuse. Check
[quarantine and reconciliation](../../backlog.md) D14/H04 separately
from injected tests. Keep unresolved writes uncertain. A heartbeat or host
restart alone cannot permit replay or automatic fault clearing.

### P6 · [Homing, limits and I/O](P6_homing_io.md)

**15. The first homing observation has no executable path in P6.**
[`BenchRoute::startHome`](../../../examples/s2_bench/BenchRoute.cpp)
deliberately supplies closed evidence. [Homing preparation](../../../src/profiles/lichuan_c/Homing.cpp)
already requires a measured method, parameters, inputs and prior acknowledged
enable. [Mode 6 enable](../../../src/profiles/lichuan_c/Actions.cpp) has
a separate attended experiment. The [record format](../../../include/MotorControlCAN/profiles/lichuan_c/Records.h)
covers enable, position and velocity only.

Specify how to obtain first evidence for each method without labelling the
trial measured in advance. Reuse the [mode 6 host case](../../../test/homing_action_test.cpp).
Require a reviewed, bounded observation procedure or document the precise
blocker. Keep reference qualification separate from homing completion.
Demonstrate interruption, settlement, offset and return to position mode.
Then prove the ordinary public call can consume the resulting evidence.
Decide how firmware supplies `HomeEvidence` without a console.

**16. The proposed soft-limit sequence has incompatible prerequisites.**
[`prepareSoftLimitSettings`](../../../src/profiles/lichuan_c/Settings.cpp)
refuses arming when the monitor already reports homing complete. Arming
first conflicts with [`checkMotionLimits`](../../../src/profiles/lichuan_c/MotionLimits.cpp),
which requires `KNOWN_DISABLED` for homing. `getSoftLimitState` also
requires a qualified reference observed by the selector write for
`BOUND`. The selector preserves `607D`. It cannot create the proposed
bounded window. [Node 2](../../audit/2026-12-18_cl86_drive.md) returned
the full signed range.

Test both refused orders with zero transmission. Establish the coordinate
domain, how a bounded window can actually be set and restored, and a
source-backed order for arming and invalidating the reference before
changing either guard. Until then keep hardware enforcement blocked.
A passing B4 host travel check only demonstrates host admission.

**17. Inputs, outputs and tuning need individual decisions.** The
[reversible edit helper](../../../src/profiles/lichuan_c/InputSettings.cpp)
accepts DI3–DI6. [O2](../../reports/prompt_77.md#deferred-to-owner-return)
needs DI1, DI2 and DI0. Specify the distinct attended typed route, baseline,
restoration and input-level evidence. Explicitly cover user inputs, assigned
limits, stop inputs, direction, broken-wire observations and held-switch
behavior. Never reassign a protective input just to obtain admission.

The [console](../../../examples/common/ProbeConsole.cpp) refuses both
output writes. A proposed pin test does not implement a public operation.
Separate output addressing, polarity, function codes, effective levels and
`60FE` command and mask semantics. Require electrical evidence or a named
blocker for each. Resolve [filter units](../../io_settings.md) and list
[control and tuning](../../tuning.md) decisions for `2500–2520`. Only
loop selection has a typed write there. Readback does not prove activation.
Keep unknown encoder units, current conventions, factory settings and
undocumented values out of the writable set until supported by evidence.

### P8 · [Installed consumer and handoff](P8_handoff.md)

**18. The pieces exist separately.** [Minimal axis](../../../examples/minimal_axis/CMakeLists.txt)
links the probe app and a test board. [Minimal IDF](../../../examples/minimal_idf/README.md)
demonstrates one mode read. The [FieldCore example](../../../examples/fieldcore_consumer/README.md)
uses synthetic prerequisites and the [bus consumer](../../../test/bus_consumer/CanBusOwner.cpp)
tests an unsupported enable. None of those results proves real motion from
the isolated packages.

Extend one minimal example. Build it outside the checkout against relocated
core and bus exports without `test/`, `examples/common/`, Python or the bench
console at runtime. Start passive. Through explicit caller requests, show
identity and evidence acquisition, a finite move, velocity, stop, release,
two-axis dispatch and one interruption. Use the same calling code for a
host fake and the chosen hardware target. Link short public call examples
for the other procedures. No standalone machine application is needed.

**19. P8 omits the last check before transmission.**
[`TwaiAdapter::transport`](../../../adapters/twai/TwaiAdapter.cpp)
does not wire [`Transport::beforeTransmit`](../../../adapters/owner/CanBusTypes.h)
to [session preflight](../../../adapters/owner/LichuanAxisSession.h).
This matters when extending the read example to writes. Follow the
[existing callback pattern](../../../examples/common/FirmwareProbe.cpp).
Route each guarded download to its owning session. Expire a witness, change
a binding or deliver a relevant fault after admission and before controller
handoff. Assert zero affected transmissions, no replay, continued peer
dispatch and independent stop handling. Reuse the
[handoff tests](../../../test/move_relative_test.cpp).

**20. Firmware needs a stable result after the next command.**
[`AxisOperationResult`](../../../include/MotorControlCAN/AxisSession.h)
borrows native evidence. Have the example copy the needed fields before
context reuse. Verify request ID, binding and reference generations,
requested and effective target, native error, possible execution,
observation age, completion and stop result across success, refusal, lost
reply and reboot. Test an unread result and a late reply from an old
binding. A successful `supports` check alone does not validate live facts.

**21. A green host build and a completed review can precede final evidence.**
[Full verification](../../../scripts/verify.py) covers native, package and
documentation gates. The [workflow](../../../.github/workflows/verify.yml)
runs [bus firmware checks](../../../scripts/check_bus_firmware.py) and
target builds separately. Include `python scripts/check_bus_firmware.py --target idf --build-dir .build/firmware-bus-idf`
and the selected fixture build. Verify both the passive default and the
explicitly enabled consumer path. Record the image revision, trace and
physical result. Record the post-push CI verdict on that exact revision.
Keep a locally reviewed candidate distinct from a verified handoff.

### Execution across packages

**22. One missing fixture can stop the queue.** [AgentCore instructions](../START_HERE.md)
allow individual selection. Three incomplete reviews stop the sequence.
[COMMON](../COMMON.md) permits independent progress, but the runner cannot
skip a blocked package automatically. Select ready work by fixture. Record
host results and the single next discriminating measurement before pausing.
Resume the affected package when the prerequisite changes. Never mark it
complete to advance the queue or repeat a physical action for a review.

## Focused regression additions

Use these existing CTest cases alongside the tests named in the prompts.
New behavior still needs its own positive and negative assertions.

| Package | Cases worth adding to its exit checks |
| --- | --- |
| P7 | `lichuan_operations_contract`, `api_ownership`, `multidrive_contract` |
| P1 | `mode_select`, `drive_state` |
| P2 | `move_angle`, `move_commanded`, `velocity_owner`, `reviewed_records`, `record_console` |
| P3 | `heartbeat_communication`, `discovery` |
| P4 | `pdo_observations`, `pdo_experiment`, `probe_commissioning_app`, `sync_watch_contract` |
| P5 | `reads`, `network_events`, `sdo_reconciliation`, `nmt_services` |
| P6 | `homing`, `homing_action`, `settings_write` |
| P8 | `common_axis_session`, `lichuan_axis_profile`, `fieldcore_consumer`, `minimal_axis`, `twai_adapter` |

## Review basis and limits

A fresh GCC Release build passed 76 focused CTest cases, including all
33 distinct tests named in P1–P6. The inventory and validator probes above
used local data and in-memory changes only. This review used the retained
[drive](../../audit/2026-12-18_cl86_drive.md) and
[CANopen](../../audit/2026-12-18_cl86_canopen.md) audits and the linked
captures. It added no new physical, firmware-build or standards-conformance
evidence.

Read-only consumer comparisons on 19 December informed the acceptance tests.

| Checkout | Evidence and consequence |
| --- | --- |
| MotorControl-RS `34baa1b`, two unrelated untracked example manifests | Unchanged since the 18 December handoff. `examples/common/RtuBusOwner.cpp` separates `BusOwner::admitUrgent` from `collect`. Preserve admission versus terminal uncertainty. |
| FieldCore-node `da73fddf`, clean | `src/devices/rs485_motor/Rs485MotorModule.cpp` checks identity and deadlines in `startMotor` and copies a retained result in `takeMotorResult`. Reuse the caller contract without importing RS485 or automatic retries. |
| MachineCore `1eec899`, clean working tree, two commits ahead of its tracking branch | `docs/motion-and-control.md` distinguishes drive, joint and logical axis. `docs/reuse-and-legacy.md` calls for CANopen ownership, deadlines and independent evidence. Keep transforms and group policy in the consumer. These are design requirements, not an implemented CAN integration. |
| AgentCore `556ff28`, clean | Installed 0.6.1 matches `src/sets.js` and `src/run.js`. `load` follows the manifest and `runPrompts` stops after the review limit. Keep the audit outside the queue. |
