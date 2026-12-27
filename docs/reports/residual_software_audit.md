# Residual software audit

27 December 2026 · [Backlog](../backlog.md) · [Earlier review](../audit/2026-12-26_finding_review.md) · [Driver progress](../prompts/driver/PROGRESS.md)

The starting revision was `7b106560` on `main`. This report tracks the
remaining application, tooling and integration questions after P4.
Host fault injection, compile checks and observations on a running image
have different scopes.

| Question | Disposition | Remaining evidence |
| --- | --- | --- |
| [S2 startup](#shared-image-startup) | Fixed both parsers and the late-read cases | Boot the shared images on the selected board |
| [M15 and S55](#wired-stop) | Fixed refusal, stale release, clock and pin checks. Added a fitted compile fixture | Electrical trip, loaded latency and rearm |
| [I02](#installed-consumer--i02) | Added relocated consumer coverage for motion and loss. A paired emergency still bypasses the fixture guard. | [Step 11 regression](#preparation-checks), P8 application on a live pair |
| [Soak](#preparation-checks) | Reproduced an out-of-range dump and premature reuse of an unsettled trial | Steps 13 and 14 need regressions, loaded capture and restoration |
| [S15](#bench-grants) | Removed the fixed grant range. The general claim about later identity reads was too broad | Same-boot live map and restoration |
| [S50 and S51](#route-recovery) | Exposed exhausted choices. Fixed stale presence and fault indications | Replug policy and sustained operation |
| [S31, S32 and S74](#startup-and-watchdog) | Verified a long explained wait and fixed unread event loss | Original stalls and actual reset classification |
| [B04 and B05](#storage) | Measured size and lifetime. The separate stack checker omits the S2 capacity override. | Steps [15](#preparation-checks) and 16 must compare equal capacity and load |

The independent reviews found the queued release, malformed deadline,
unread startup notifications and stale lifecycle evidence while checking
the current behavior. The historical audits did not demonstrate those
sequences. The [bench captures](#two-drive-bench) are the only live tests
from this pass.

## Numbered plan handoff

The [single plan](../prompts/driver/PROGRESS.md#next-ready) replaces the
two selections at `bc60d1a9`. Start with [01](../prompts/driver/01_claims.md).
Steps 01–19 carry forward the host assignments in order. Steps 20–26
retain P1, P2, P3, P5, P4, P6 and P8. P7 stays complete as an inventory.
[Earlier filenames and checkpoints](../prompts/driver/README.md#earlier-paths)
identify the same work in prior reports. No step gained completion or
qualification from the move. Earlier loader counts below describe the
two folders before migration.

The migration review reproduced a false completion in a temporary
`P8.md`. A qualification row linking only to `#19` and a bench capture
cited inside that host review passed the earlier checker. The
[regression tests](../../scripts/check_promptset_test.py) now require
separate qualification evidence for P6 and P8. A reviewer still needs
to verify what the capture proves.

Read-only discovery with the installed AgentCore 0.8.1 and 0.9.0 loaders
found one CL86-C completion folder plus the seven optional plans. Both
loaded 01–19 and 21–26 in order. Progress and prior commits hid no
selectable files. Only 0.8.1 reported the local CI deferral. VS Code
registered 0.9.0 at review time. Follow [START_HERE](../prompts/START_HERE.md#agentcore-in-vs-code)
before unattended use. All 58 validator tests passed. The configured
CTest inventory included all 78 distinct host test names and every named
package test. This comparison checked registration only. No step ran.

| Read-only comparison on 27 December | Decision |
| --- | --- |
| MotorControl-RS `becb0e9`, concurrent prompt and report edits | In `scripts/check_promptset.py`, `check` follows manifest order and `check_archived_homing` preserves an excluded step's status and linked report. Keep both safeguards for this plan and retain P1's own acceptance rule. |
| FieldCore-node `5c824ef2`, clean | Ownership unchanged since the preparation at `bc60d1a9`. Keep `startMotor` and `takeMotorResult` in `src/devices/rs485_motor/Rs485MotorModule.cpp` as the reference for protecting unread P8 results. |
| AgentCore `58758a3`, clean | `src/sets.js`, `load` and `marked`, unchanged since the preparation at `bc60d1a9`. Keep the assignment link first. `src/git.js`, `progress` looks up reviews by path. Consult earlier checkpoints before reviewing renamed steps. |

## Preparation checks

The [19 host assignments](../prompts/driver/PROGRESS.md#host-work)
include separate checks for the consumer guard, trial settlement and
storage. The [package rows](../prompts/driver/PROGRESS.md#driver-qualification)
retain all seven exits and the P1 handoff.

The direct review on 27 December used `f83fd62f`. Source and test inputs
matched the `9a6b31c9` implementation. The lead used temporary copies
outside the checkout with GNU C++ 15.1.0, the retained relocated exports
and native libraries from the 27 December full verification. The existing
consumer and 21 selected CTest cases passed. The following added stimuli
exposed gaps. They used simulated traffic only. No driver implementation
or queue stage was run as an assignment.

| Owner | Reproduction and observation | Required result |
| --- | --- | --- |
| [11](../prompts/driver/11_guard.md) | In [`refuse(FAULT)`](../../test/bus_consumer/Motion.cpp) add a zero-code EMCY one microsecond after the existing nonzero event. Advance the clock one extra microsecond before `turn()` in both cases. One event gave count 1, code 1, fault blocked and zero sends. With both due in that turn the count was 2, the retained code 0, the fault unblocked and one simulated download enqueued and sent. The result was still active where the test expected a refusal. | Fix the [consumer guard](../../test/bus_consumer/HostBus.h) and test both handoff and deferred submission. The application supplies the fault decision to [preflight](../../adapters/owner/LichuanAxisSession.h). This result identifies a fixture error. It establishes no fault in the installed session. |
| [13](../prompts/driver/13_soak.md) | In the [soak rig](../../test/soak_test.cpp), begin the default plan, run 1,000 turns, inject unmatched `0x123` with DLC 2 and wait for the first `SOAK_T`. Block output, inject one `0x701` heartbeat with byte 5 per turn, then unblock for 1,000 turns. With zero added frames the dump covered 905–1000. With 70 frames it printed 61 and lost 35. With 202 frames it printed 905–907 **and 1075** and charged 167 losses. | In [`formatDump`](../../examples/s2_bench/Soak.cpp), account only for the frozen range. The last case should have three printed entries, 93 losses and one end record. Check attribution of pretrial tap and owner data separately. |
| [14](../prompts/driver/14_settlement.md) | In `testSettledAndRebuiltTrialIdentity` keep output blocked for 20,000 turns of trial 5. At `!active() && !settled()` call `begin(plan(6), now)` before unblocking. Trial 6 was accepted and after 2,000 more turns no `SOAK_END` had appeared. | Preserve trial 5 until its output and owned work settle. The [arena](../../examples/s2_bench/BenchHeap.h) can return a same-kind occupant. The command path, pending marker and timeout cases still need their own tests. |
| [15](../prompts/driver/15_memory.md) | The retained S2 and S3 `CanBusOwner.cpp` and `SdoClient.cpp` compile commands use 3 and 2 SDO channels respectively, both with 8 PDO routes and final `-std=gnu++2b`. [`compile_flags`](../../scripts/check_stack.py) supplied neither capacity definition to the stack and size probes. The [default](../../adapters/canopennode/Capacity.h) is 2 channels. `flag_drift` excludes definitions. | Make the checks image-specific. The earlier strict run established bounds for its compiled inputs. It cannot certify the three-channel S2 layout. Keep the separate C++11 [size comparison](#storage) intact. No stack overflow was demonstrated. |

### Other decisions

- `e01d0ac9` corrected [S50](#route-recovery), P5's existing I04 reads,
  P6's trial and restoration boundaries, the startup checks and their
  verification coverage. P1–P5 have host results with separate physical
  limits. Keep the [P2 velocity record](P2.md#host-admission-and-independent-review)
  closed and [P4 shared quick stop](P4.md#stops-and-m16) excluded.
- [03](../prompts/driver/03_recovery.md) distinguishes
  generation changes from optional age limits. The console passes the
  move age to the limit setter on both paths. A false velocity refusal
  under unequal ages still needs reproduction. [12](../prompts/driver/12_integration.md)
  checks the separate application permissions and physical binding.
  The [two identity tuples](P7.md#identity-and-fixture) cannot distinguish
  exchanged drives.
- [16](../prompts/driver/16_storage.md) tests both
  startup placement and an idle slot left by failed pair placement.
  `yieldStartupAxis` checks arming, budgets and disarm eligibility.
  `startupPlaced_` governs a different cleanup path. Treat a failed
  replacement as an open regression case.
- Three independent source reviews and a runner review challenged the
  assignments. Three separate authors prepared the new files. Reviewers
  checked the integrated instructions independently of their authors.
  Tasks inherited the available model and effort, with up to three
  concurrent workers and one lead on `main`.

| Read-only comparison | Decision for this handoff |
| --- | --- |
| MotorControl-RS `becb0e9`, clean at comparison | `src/Axis.cpp`, `preparePosition` still checks generation. `examples/common/RtuBusOwner.cpp`, `BusOwner::admit` reserves urgent capacity. `examples/probe_cli/DiscoveryApp.h`, `discoverySettle` respects outstanding ownership. Keep these behaviors. These files matched the preceding review at `980fdef`. |
| FieldCore-node `5c824ef2`, clean | `src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor` and `takeMotorResult` preserve an unread result and copy before release. Apply that lifetime to P8. |
| AgentCore `58758a3`, clean | `src/sets.js`, `marked` uses the first plain Markdown filename on any completion row. The [validator](../../scripts/check_promptset.py) compares that selection with both progress tables. VS Code registered 0.9.0. The 0.8.1 loader remains available on disk. Follow [the project version and CI instructions](../prompts/START_HERE.md#select-one-step) before an unattended run. |

Both loaders read every assignment and reported the same 19 software
stages and six selectable driver paths. No selectable path was skipped
by progress or prior runner commits. The checker rejected three simulated
driver skips caused by a completion word in the evidence cell, a misplaced
first link and an unrelated completion row. All 55 validator tests passed.
All 78 distinct CTest names in the software exit sections were registered.
The [verification inventory](../verification.md) describes the gates.
Registration alone does not establish a pass. Neither queue was started.

## Software queue review

The original plan at `f83fd62f` mapped the follow-up work to 16 host
assignments. For the [current steps](../prompts/driver/PROGRESS.md#host-work)
use the [planning prompt](../prompts/SOFTWARE_COMPLETION.md) for revisions
and [START_HERE](../prompts/START_HERE.md#select-one-step) for execution.
The 27 December planning review used `f2e553ce` plus the proposed
instructions. All host stages started Pending. The review added
no firmware, live measurements or driver qualifications.

Three authors split P6, P8 and the application work in parallel. Three
different reviewers checked the claims, package coverage and runner
behavior independently. The lead integrated and checked the two rounds
on one checkout. Both rounds used the available model and default effort
with four concurrent slots including the lead.

| Assignment | What the independent check changed or confirmed |
| --- | --- |
| 03 | [NodeSupervisor](../../examples/common/NodeSupervisor.cpp) and [its regression](../../test/node_supervisor_test.cpp) intentionally freeze the last display under `notObserved`. Check rejection of old evidence at resumption. A boot can establish a boundary. |
| 03, 06, 12 | [S62](../bench/20261210-attended/README.md) refused the cycle 4 move and a fresh snapshot preceded success in cycle 6. A later TPDO configuration change was a separate invalidation. [Rig::begin](../../test/bench_console_test.cpp) primes limits on arm. Bypass that helper and check the guarded move's actual frames. |
| 05 | [Settings readback](../../src/profiles/lichuan_c/Settings.cpp) and [tests](../../test/settings_write_test.cpp) distinguish a lost acknowledgement from confirmed effects followed by contradictory readback. Preserve both outcomes. Check [configuration eligibility and upload permissions](../../test/probe_settings_app_test.cpp) separately. |
| 09 | Retain all 51 indexes, 73 EDS entries and 22 manual keys from the [P7 allocation](P7.md#inventory-at-30b976e4). They describe coverage obligations. |
| 12, 19 | The [I02 fake](../../test/bus_consumer/Motion.cpp) replies with the requested size. [BenchRoute](../../examples/s2_bench/BenchRoute.cpp) selects measured widths for the two specimens. Check the difference and upload permissions before crediting a refresh. [Package tests](../../test/package_test.py) check README links in exported ZIPs too. |
| 13 | [Arena ownership](../../examples/s2_bench/main/main.cpp) excludes conflicting work. [Local queries and stops](../../examples/s2_bench/BenchConsole.cpp) can still run. The older evidence does not establish a continuous mixed soak. |
| 15 | [Console tests](../../test/bench_console_test.cpp) distinguish ordinary allocation refusal from deliberate transfer of idle startup storage. Check the visible state if replacement fails after detachment. |
| Queue | The installed loader reads stage files and completion cells. It does not verify each direct prerequisite or the contents of linked evidence. The [validator tests](../../scripts/check_promptset_test.py) cover missing inputs, misleading progress and empty or misplaced report sections. An earlier runner commit can supersede an edited progress row. Use the [rework procedure](../prompts/driver/README.md#rework). |

| Read-only comparison during planning | Decision |
| --- | --- |
| MotorControl-RS `ceece1c`, dirty outside these files | `src/Axis.cpp`, `preparePosition` checks reference generation before use. `examples/common/RtuBusOwner.cpp`, `BusOwner::admit` preserves urgent capacity. `examples/probe_cli/DiscoveryApp.h`, `discoverySettle` respects outstanding ownership. Keep these checks in the recovery, stop and consumer scenarios. |
| FieldCore-node `c41c7a91`, dirty outside this file | `src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor` and `takeMotorResult` protect unread results and copy before release. Preserve that lifetime in P8. |
| AgentCore `58758a3`, clean, and installed 0.8.1 | The review compared `src/sets.js`, `load` and `marked`, and `src/run.js` resume behavior. The installed 0.8.1 loader's driver folder CI marker did not apply to the former software folder. The documented deferral applied to both. |

Read-only calls to the 0.8.1 and 0.9.0 loaders returned 16 software
stages in manifest order, none marked complete, and six driver prompts
with P1 archived. All 69 distinct CTest names in the new exit sections
matched the configured build. Only `planning_integrity` and
`planning_validator_contract` ran through CTest for this change. Both
passed. The standalone `check_promptset_test.py` run passed 54 tests.
The repository, generated objects and operation checks passed. The
verification workflow remained disabled. Neither runner was started.

## Shared image startup

On the original code a valid `MotorControl-CAN: reset reason=power_on raw=1`
after the inactive banner produced `ready_line_missing` from
[smoke](../../scripts/s2_smoke.py) and `output_after_startup` from
[console](../../scripts/s2_console.py). Both exited with status 2 and zero
bytes sent. The old positive fixtures omitted this line.

The runners accept one exact diagnostic in that position and retain
support for older images. A smoke check still requires the recorded
ELF, SDK and project. A read that finishes at or after the readiness
deadline cannot trigger the image. Console startup now counts JSON as
output too and requires a full quiet interval after the diagnostic.
Tests include split reads, a late read, wrong identity, duplicate,
unknown, out-of-range and partial diagnostics, and stray JSON.
`s2_smoke_test.py` passed 39 tests, `s2_console_test.py` 42 and
`s2_console_account_test.py` 28. No live shared image was booted.

## Two-drive bench

[Raw captures and metadata](../bench/20261227-residual.zip) cover
09:12–09:14 UTC. Windows assigned COM15 to two devices. The ordinary
COM name was ambiguous. Windows listed a unique enabled serial interface
with USB parent `303A:1002`, serial `94A990398B40`. A local transport
adapter supplied that native interface path to the unmodified
[`s2_bench.py`](../../scripts/s2_bench.py) and repeated the identity
check before opening. The archive includes the initial and final
interface records. DTR and RTS stayed deasserted at 2 Mbaud.

The [December fixture](../bench/20261217-clocked/README.md#fixture-and-reproduction)
uses an OPTAK ESP32-S2 and TJA1051, TX17/RX16/S18, 1 Mbit/s, two
CL86-C drives at addresses 1 and 2. The recorded model and firmware
are 0400 and 0200 with versions 0C/20. The running image still identified
itself as `429aa761`, ELF prefix `8a7a81f5bc45f7ab`, protocol 21,
ESP-IDF `v5.5.5-dirty`. These tests check the installed image. They
neither certify new firmware nor independently identify the specimens.

| Capture | Observed result |
| --- | --- |
| 01–04 | Both heartbeats current, both Pre-operational, link available, no pending request. All five runtime queues other than trace reported zero overflow. The bounded trace had already overwritten 1,674,705 records. The network history separately reported 1,670,922 drops. Neither counter describes an RX FIFO overflow. |
| 05 and 07 | `readiness-actions` 271201 and 271202 each returned 22 successful uploads, no lost trial records, no aborts. Both reported `6041=8050`, `2100=0011`, `6061=01`, zero velocity, `1001=00` and `603F=0000`. Actual positions were 0 and 1000. All 44 object, width and raw value tuples matched [1115–1116](../bench/20261217-clocked/restoration.zip). |
| 06, 08 and 09 | Released each retained trial and closed both sessions. The retained masks matched 1117. Node 1 kept the prior motion-write history bit `20`, node 2 kept `00`. |
| 10–11 | Each node gained 22 answered services. No unresolved or pending request, bus error, abort, RX overflow, new boot-up or controller recovery. Same image, no active trial, motion or retained record. |

The two trials recorded maximum service gaps of 6,694 and 6,721 µs,
7,300 bytes of minimum task stack remaining and a largest free block of
49,152 bytes. These measurements apply to the existing image and load.
No drive write, enable, reset, NMT change, SYNC, fault injection, save or
flash was performed. No shaft motion, holding torque, LED or electrical
response was independently observed. No drive setting required restoration.

## Installed consumer · I02

The original relocated owner consumer for I02 checked an unsupported enable
request. Its TWAI companion checked startup and shutdown. Those checks
passed but could not establish the motion handoff. The
[new regression](../../test/bus_consumer/Motion.cpp) runs as part of the
TWAI executable against the relocated exports. It uses synthetic
prerequisites, one simulated moving axis, one peer and one receiver.

- Match the binding and verify ownership of the exact sequence and
  transfer before session preflight. Wrong binding, sequence or bytes,
  stale evidence and one pending nonzero emergency each prevent the download.
  The [paired-event case](#preparation-checks) remains open.
  A successful absolute move reaches rearm through the same path.
- After a deferred SDK attempt, withdrawing the board interlock yields
  an unsent result. No later submission occurs. The peer remains
  serviceable. Heartbeats, PDOs and emergency events continue through
  ordinary dispatch during a pending SDO.
- After a possible trigger and a lost reply, keep motion uncertainty
  across a stop, reboot and fresh read. A timely best-effort stop sends
  `000B` and remains unconfirmed. A deliberate service gap instead
  exhausts the queue budget without sending that stop. Both cases
  retain separate results under unread-result pressure.
- An old `582` response cannot settle a new `583` transfer. Identical
  replies on a reused route remain ambiguous. The simulation explicitly
  assumes ordered servers, local retirement and a reviewed marker
  before reopening the route.

The package check and seven [P8 native tests](../prompts/driver/26_handoff.md#exit)
passed. The isolated build did not import the probe, board or checkout.
Live two-drive motion on an installed consumer, its loss case, the
integration guide and final candidate CI remain P8 work.

## Wired stop

[M15 and S55](../reports/prompt_62.md#independent-review-stage-c) mixed
software defects with physical qualification. The existing `io inputs`
path already exposes checked assignments, polarity, logical levels and
ages through [ProbeConsoleMotion](../../examples/common/ProbeConsoleMotion.cpp).
Missing evidence remains unknown. No extra drive access was needed.

- A duplicate ID, invalid group kind, full control slot or board refusal
  could leave RUN high. Parsed `stop all` requests and exact `stopline stop`
  now attempt the local output even on refusal. An invalid `stop all
  deadline 1` used to expire after a 6 ms queue delay before the parser
  could drop RUN. Group stops have no deadline suffix. Invalid syntax
  still reports an error and issues no drive command.
- With output blocked behind `caps`, an older queued release raised RUN
  after a later STOP. The independent reproduction observed STOP at
  51,000 µs and a new RUN at 64,500 µs without a new release request.
  The runtime now checks eligibility at submission, remembers which
  written STOP the request refers to and checks it after deferral.
  Every intervening STOP attempt or trip invalidates the request, even
  on an already stopped line, a failed write or a timestamp tie.
  The counter saturates. Detail 7 (`stopline_release_superseded`)
  requires fresh intent. The ordinary release checks still run.
- A zero trip gap requires service at the exact release timestamp. A
  configured gap still expires at equality. A failed clock sample forces
  unhealthy service at the last known time and withholds WDI. The board
  rejects overlapping RUN, pulse and permit pins, a target mismatch and
  boot straps. See Espressif's Strapping Pins sections for
  [S2](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s2/schematic-checklist.html#strapping-pins)
  and [S3](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/schematic-checklist.html#strapping-pins).
- The [runtime tests](../../test/can_runtime_motion_test.cpp) and
  [line tests](../../test/stop_line_test.cpp) exercise pressure, failed
  writes, health, WDI edges, permit, timing and deliberate fresh release.
  Separate reproduction covered ten delayed-release cases and three
  delayed group stops with no unintended RUN or frame. The
  [S3 fixture](../../examples/probe_idf/sdkconfig.stopline_compile)
  checks synthetic pins 4, 5 and 6 through Kconfig and the board
  assertions. It leaves CAN disabled and installs no GPIO assignments.

The two-drive fixture supplied no measured wired-stop circuit. Check
physical polarity, open-wire behavior, WDI and WDO, the DI 5 and 6
responses, loaded latency and rearm with independent observation.
Neither a GPIO write nor a group result establishes a physical stop.

## Bench grants

The one-shot [S2 `m` handler](../../examples/s2_bench/main/main.cpp)
used grant 3000 even after a higher grant had been consumed. It now
reserves 24 consecutive grants above the channel history and the local
counter, plus room for both operation IDs. A refusal leaves the one-shot
available. Admission advances the counters once.

In the [PDO test](../../test/pdo_experiment_test.cpp), a raw inventory
used grants 10001 through 10009. Space for only 23 grants failed without
traffic. A low proposed starting ID advanced to 10010. With a fresh
heartbeat the simulated mapping completed all 24 transfers, including
six downloads. The [identity test](../../test/device_evidence_test.cpp)
used the measured byte-width option and completed all nine typed reads
after a cleared grant of 12000. The raw grant remained 12000.
These tests exercise the common reservation and execution paths.
No live mapping, setting write or restoration was attempted.

## Route recovery

The [7 December runs](../bench/20261207-attended/README.md) showed a
node staying Degraded after replug. In the [10 December campaign](../bench/20261210-attended/README.md)
the [raw logs](../bench/20261210-attended/runs.zip) separate two runs on
image N. The earlier attribution to 330 alone in S50, the 7 December
follow-up and [prompt 74](prompt_74.md) was too broad.
`330-unplug/console-10.jsonl` shows node 2 Degraded. None of the 32
files in that directory reports Offline. `331-unplug2/console-00.jsonl`
shows node 2 Offline with its peer Online. `331-reacc/console.jsonl`
records five consecutive misses and `node_unavailable`. On image O,
`348-reaccO/console.jsonl` shows Online after explicit `reuse accept`.
A different case
remained obscure. All four configured object pairs could be excluded
without overflowing the retained list, leaving `reuse_stopped=false`.
The [owner](../../adapters/owner/CanBusOwner.cpp) now uses the same
retained and last-completed pair exclusions as drain admission.
`reuse` reports `marker_pairs_exhausted` in JSON and
`markerPairsExhausted` in text. The [console tests](../../test/bench_console_test.cpp)
cover a single excluded choice, an additional usable choice, four
unavailable defaults, an unaffected peer, heartbeat and boot-up.
The query changes no admission, quarantine, probe schedule or retry
policy. Choosing a probe limit remains application work.

Independent review also reproduced stale Online and Degraded states.
The [supervisor](../../examples/common/NodeSupervisor.cpp) keeps the
display frozen during an outage and remembers to invalidate presence
when observation resumes after a lifecycle change. A runtime fault must
match both binding and generation. A boot requires current NMT evidence.
A service observation at a strict recovery boundary cannot belong to
the recovered route. The [regression](../../test/node_supervisor_test.cpp)
covers a fault from the previous generation, frozen sampling, and an
unsampled boot or successful upload before recovery, both ordered and
at the same timestamp. No policy transition clears a drive fault.

## Startup and watchdog

The [image A stall](../reports/prompt_66.md) lasted 138 seconds and
recurred for 40 seconds. Its captures cannot distinguish a passive
wait, missing advancement, ownership of shared storage or a lane
waiting for service. The lane budget starts after the shared workspace
and lane are available. In a separate [host case](../../test/startup_checks_test.cpp)
we kept a completed external discovery result across a node's return
and advanced simulated time by 138 seconds. The wait remained
`discovery` with its original timestamp and no further traffic.
Releasing the external result let the check finish with acknowledgement
required. This demonstrates a visible ownership wait. The original stall
and run 727 still need the lane wait, owner times, last handoff and
retained result identity at failure.

Restarting startup after a loss could erase the unread lane 1 loss
mask (2) and the request to stop its peer (1). `StartupChecks::begin`
now refuses while loss, return, reboot or peer stop notifications
are unread. The existing owner consumes them explicitly.

The bench defaults omit panic on task-watchdog timeout.
`espCanResetTest` also requires a subscribed task. The host checks
exercise the unavailable path. The synthetic S3 compile fixture sets
`CONFIG_ESP_TASK_WDT_EN` and `CONFIG_ESP_TASK_WDT_PANIC` and checks the
resolved values. No deployed board defaults changed. A panic reset, its classification
on the next boot and absence of replay still require an attended
run on the intended image. No reset or deliberate stall was induced.

## Storage

The size check compiled arrays of `sizeof(T)` bytes for each type with
the Xtensa 14.2.0 toolchain (`esp-14.2.0_20260121`, C++11, `-Os`)
and read symbol sizes with `nm -S`. Sizes are bytes. Columns give the
configured SDO channel count and PDO slot count.

| Type | S2, 3 and 8 | S3, 2 and 8 |
| --- | ---: | ---: |
| `CanBusOwner` | 18,120 | 16,632 |
| `SdoClient` | 12,728 | 11,136 |
| `SdoClient` with seven PDO slots | 11,872 | 10,280 |
| `PdoRoute` / `PdoRecord` | 156 / 832 | 156 / 832 |
| 24 `Diagnostic` entries including their completions | 9,984 | 9,984 |
| 24 `Completion` values within those entries | 6,528 | 6,528 |
| `ReadContext` including 15 values | 1,936 | 1,936 |
| `ReadValue` / `ReadProvenance` / `Binding` | 96 / 80 / 32 | 96 / 80 / 32 |
| `ReadTarget` | 44 | 44 |

The [owner regression](../../test/can_bus_health_test.cpp) drains the
trace after two replies reused the same result slot and both results
and their sequence were released. Both payloads, local identities and
step numbers survived. The [state checks](../../test/drive_state_test.cpp)
reject stale field provenance even when the enclosing read still looks
current. Borrowing those objects would change their lifetime.
The seven-slot comparison removes capacity and changes the
client by 856 bytes. These nested sizes cannot be added as savings.
No storage or capacity was removed. B06 and S65 still need stack,
contiguous heap and service gaps on the loaded image.

## Review and sources

The pass used one checkout, one bench owner and three reviewers. All
inherited the available model. The runtime exposed four concurrent
slots and no separate effort selection for these shared-context reviews.

| Responsibility | Scope and check |
| --- | --- |
| Firmware | Stop line, pin and clock checks, startup build profiles and their native and Python tests |
| Evidence | Installed package consumer and independent blocked-output, permit and malformed STOP reproductions |
| Recovery | Marker diagnosis, storage comparison and independent review of startup, supervisor, S15 and I02 |
| Lead | Cross-checks, S2 runners and captures, grant ordering, startup, supervision, delayed deadline regression, trace lifetime, integration and verification |

| Read-only comparison | Behavior checked |
| --- | --- |
| MotorControl-RS `c9a8e40`, 12 documentation paths dirty | `examples/common/RtuBusOwner.cpp`, `BusOwner::admit` and `release` reserve independent urgent result space and keep results until release. `examples/probe_cli/DiscoveryApp.h`, `discoverySettle` drains an outstanding operation once. `scripts/bench_link.py`, `post_boot` selects and probes afresh. Keep those ownership rules. The RS addresses, timing and transport do not apply. |
| FieldCore-node `c41c7a91`, clean | `src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor` and `takeMotorResult` keep unread results and copy before release. Preserve that lifetime in the installed consumer. No FieldCore dependency or integration change. |

## Verification and handoff

The three checkpoints below reached `origin/main`. The lead confirmed
the upstream commit and zero divergence after each push.

| Commit | Scope |
| --- | --- |
| [4729c452](https://github.com/janhavelka/MotorControl-CAN/commit/4729c45216baae165673e070424404c195ac4aea) | S2 startup parsers, runner tests and the two-drive archive |
| [4da0d763](https://github.com/janhavelka/MotorControl-CAN/commit/4da0d7637ad018967a5a7cf7b817a988e7cfedcd) | Relocated TWAI consumer and installed-package checks |
| [9a6b31c9](https://github.com/janhavelka/MotorControl-CAN/commit/9a6b31c9ae4dbb15fcabbd6f9c7ed6ccae76acf1) | Integrated stop, startup, grant, supervision and recovery changes, regression tests and build gates |

Local checks ran on the implementation inputs before commit.
The [verification guide](../verification.md) gives the commands.

- `python scripts/verify.py --mode full --compiler gcc --jobs 12` passed
  with serial CTest. All 206 registered tests passed, including 54
  firmware checker cases. Package isolation, relocation, generated
  objects, operation coverage, repository checks and Doxygen passed.
- `check_firmware.py` passed for `arduino`, `idf`, `idf-stopline`,
  `idf-s2-optak`, `idf-s2-optak-console` and `s2`. An early fitted build
  caught a packaging input mismatch when `SdoClient.cpp` changed after
  staging the firmware copy. Rebuilding with matching inputs passed.
  The final fitted build also verified the panic configuration.
  `check_bus_firmware.py` passed for Arduino and ESP-IDF, including the
  wrong-layout and wrong-core rejection cases.
- `check_stack.py --require-toolchain --strict` used the S2 and S3
  compilation databases at `-Os` and `-Og`. The largest measured frame
  was 2,016 bytes and the largest reported chain was 7,328 bytes,
  below 2,048 and 8,192 respectively. Indirect calls and SDK-only files
  leave incomplete chains. These are lower bounds.
- `git diff --check` and the staged prompt and reference check passed
  with 340 hashed artifacts. The bench ZIP passed its CRC check.
  Its SHA-256 is `11c8644cd40a7247ed7f1b7f6075ce75ed2d0c377d468d87127f39ab4dfef600`.

The verification workflow was `disabled_manually`. No push runs were
reported for these revisions. Exact-commit CI remains
[deferred](../prompts/START_HERE.md#agentcore-in-vs-code).
No release or qualification status changed.
