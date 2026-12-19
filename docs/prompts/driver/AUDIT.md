# CL86-C driver prompt audit

**19 December 2026 · [P1–P8](README.md) · rechecked at `ea7091ff`**

**Six findings stand and seven need a narrower scope.** The other nine
drop out of the issue list. The numbers refer to the original audit of
`04b71ec4`, committed in `ea7091ff`. This review changes no
[package verdict](PROGRESS.md).

| Disposition | Original findings | What the review found |
| --- | --- | --- |
| [Keep](#confirmed-findings) | 2, 6, 8, 13, 15, 16 | Validators accept wrong links. Velocity and address claims exceed the captures. Reset counts conflict. Homing and soft-limit trials lack a usable path. |
| [Narrow](#findings-with-a-narrower-scope) | 1, 3, 4, 9, 11, 17, 19 | Keep specific gaps in traceability, admission rules, configuration and transmission checks. |
| [Reject the premise](#claims-removed-from-the-issue-list) | 7, 10 | The common calls and the per-field persistence rules already exist. |
| [Already covered or advisory](#existing-requirements-and-advice) | 5, 12, 14, 18, 20, 21, 22 | Reuse the existing assignment or contract. Physical checks can still be open. |

**First correct the evidence for the address change and alarm resets.**
Before relying on a passing inventory, check the exact operation and package
links in finding 2. Keep the velocity record, first homing trial and drive
limit enforcement subject to their own evidence. The [queue](SEQUENCE.json)
can stay in its current order.

## Evidence and scope

The [English 86C manual](../../reference/vendor/86C_CANopen_user_manual_en.pdf)
(EN86), [Chinese manual](../../reference/vendor/86C_CANopen_user_manual_zh.pdf)
(ZH86) and [EDS V1.1](../../reference/vendor/LC_StepDriverCAN_V1.1.eds) describe
the product. Pages count the cover. The [operating manual](../../reference/vendor/CL86C_OL86C_operating_manual_zh.pdf)
(OP86) has 57C headings inside, so it cannot resolve an 86C conflict alone.
The [two bench drives](../../bench/20261217-clocked/README.md) reported
model `0400`, firmware `0200`, hardware `0C` and software `20`. No source
establishes that every manual statement applies to this firmware.

Object indexes, subindexes, CAN identifiers, controlwords and status words
are hexadecimal. A bare scalar index means subindex 00. Paired reports are
`6041/2100`. Counts, times, rates and method numbers are decimal.

The protocol comparisons use [CiA's CANopen CC guidance](https://www.can-cia.org/can-knowledge/canopen)
and [drive profile overview](https://www.can-cia.org/can-knowledge/cia-402-series-canopen-device-profile-for-drives-and-motion-control).
Links to specific clauses use third-party mirrors of CiA 301 v4.2.0 and
historical DSP 402 v2.0. EN86 and ZH86 p. 3 cite 301 and 402 V2. They
give no exact 301 edition or conformance result. The [project rules](../COMMON.md)
govern admission, evidence and recovery. Each finding distinguishes these
rules from device behavior.

## Confirmed findings

### 2. P7 validators accept incorrect evidence links

All five changes below passed independently in memory. The unmodified
files also passed. The first three used `check(mapping=...)` in the
[operation checker](../../../scripts/check_lichuan_operations.py). The last
two used `PromptSequenceTests.check_with` in the
[prompt tests](../../../scripts/check_promptset_test.py).

| Change | What escaped validation |
| --- | --- |
| Replace the manual `save_parameters` binding with the prompt 31 workflow `Actions.prepareStop` | `binding_errors` checks the selected family and function shapes. It cannot tell a save from a stop. |
| Replace `read["33"]` with `read["22"]` | The typed tuning family passes for `607A`, the sole read assigned to 33. |
| Set `ledger_bindings.operation` to an empty object | No EDS entry declares `operation_coverage`. These unused bindings can disappear. The read, setting and manual bindings remain. |
| In the P7 table replace `100A` with a second `1009` and shorten manual items 49–53 to 49–52 | The [prompt checker](../../../scripts/check_promptset.py) checks package and v2 coverage but never expands this allocation. |
| Mark P7 and P8 `COMPLETE` using [report 31](../../reports/prompt_31.md) and the [9 December index](../../bench/20261209-attended/README.md) | Existing links with the two required directory prefixes pass regardless of which package produced the evidence. |

These probes changed metadata only. The operation checker checks source
and test registration. It never executed a save or a stop. Match each
claimed operation to its specific object or procedure and a test of the
transfer or refusal. Validate the allocation against stable ledger keys
and require the corresponding `docs/reports/Pn.md`. A reviewer still needs
to check the report's contents. P7 can cite existing captures for its
inventory. P8 needs results from its actual consumer.

### 6. P2's proposed velocity capture cannot qualify the record

The [reviewed record](../../records/lichuan_c_velocity_forward.md) admits
only `C050/0015` as a start and remains closed because its subdivision
was inferred. [5 December run 068](../../bench/20261205-p66/runs.zip)
read `2201=1000` but began at `8050/0011` and ended with an uncertain
stop. [P2 work item 1](P2_motion.md) already requires a match.

Two [8 December captures](../../bench/20261208-attended/runs.zip) are
better candidates for a **narrower** claim. Each read the identity and
`2201=1000`, started at `C050/0015`, requested +30 rpm for 12 s with
200 ms ramps and reported two quick-stop observations, `stop=1 uncertain=0`.

| Capture under `c1208/` | Trial | Raw `6064` after `0006` and then `0007`, before `000F` |
| --- | ---: | --- |
| `019-n1-vel-deadline` | 281 | 15612 → 15619 (+7) |
| `025-n1-vel30-after` | 286 | 297004 → 296341 (−663) |

Neither capture contains a loop-setting read. Run 014 read `2500=2`. Check continuity
before borrowing that observation. Run 025 followed an uncertain 2000 rpm
stop in 022 and a separate standstill acknowledgement in 024.
[No one watched the shaft](../../bench/20261208-attended/README.md).
The position changes warrant separate review. These captures cannot by
themselves establish physical direction, the wider range or a halt result.

S22 remains open. [RecordChecks.cpp](../../../src/profiles/lichuan_c/RecordChecks.cpp)
caps the enable window. [Velocity.cpp](../../../src/profiles/lichuan_c/Velocity.cpp)
permits zero window with zero spacing. It already rejects a due quick stop
whose budget cannot fit the command, two cycles and their interval (S19).
Check a minimum observation schedule before admitting a revised record.
The 2 s window and 300 ms spacing are trial settings. EN86 and ZH86 p. 13
also differ on start order and give unsigned `60FF`, against signed I32
on p. 17 and in the EDS. Neither sign alone qualifies reverse motion.

### 8. P3 overstates the switch to node 5

[P3](P3_configuration.md), the [report 61 summary](../../reports/prompt_61.md#december-results)
and the [campaign's open items](../../bench/20261210-attended/README.md)
say that the active node changed. The [raw records](../../bench/20261210-attended/runs.zip)
support this wording instead.

> With SW1–5 OFF, the request to set `2203=5` timed out and remained
> uncertain (373). Watches 381 and 383 saw `705 7F`. The console refused
> `useaddr 5` locally (382). No recorded SDO response identified the drive
> on the requested route. After the power cycle, node 1 returned `2203=0`
> (393).

[Heartbeat](https://www.can-cia.org/can-knowledge/error-control-protocols)
shows activity at node 5 in Pre-operational. It carries no product identity
or [SDO confirmation](https://www.can-cia.org/can-knowledge/sdo-protocol).
A missed boot-up remains possible. Runs 356 and 478–479 used DIP node 1
and showed that a stored 5 could coexist with replies at 1. EN86 and ZH86
pp. 9–10, 18 and EDS `2203` give selection and value information without
activation timing.

S28 is already P3 work 1–2. [The core](../../../src/profiles/lichuan_c/NodeSetting.cpp)
permits two exact-candidate `2203` confirmation slots with separate
deadlines. [ProbeCommissioning](../../../examples/common/ProbeCommissioning.cpp)
refuses `REQUESTED` and caps `BEFORE` at the write cutoff. The missing
step is explicit route retirement and a new caller-selected session.
Require an isolated peer and separate identification. Never replay the write.

### 13. The alarm-reset summaries count different trials

[P5](P5_faults.md) correctly follows the [fault inventory](../../reports/prompt_50_fault_evidence.json).
[AlarmClearMethod](../../../include/MotorControlCAN/profiles/lichuan_c/Actions.h)
and [Physical cases](../../fault_reference_actions.md#physical-cases) count
trial 5323 as the first of nine. The archive distinguishes two scopes.

| Scope on 13 November | What the records show |
| --- | --- |
| Report 50, series 54–122 | Trial 5323 acknowledged both `2301` writes but failed its observation rule and remained uncertain. Of **nine later** `2301` attempts, eight follow-ups showed clear without release and one showed FF05 again. Eleven controlword attempts had later clear reports. |
| [Full ladder log](../../bench/20261113-ladder/results.jsonl) and [packed records](../../bench/20261113-ladder/packed/MANIFEST.json) | 34 clear requests. Trials 5203 and 5210 stopped before writes, 11 requests had two acknowledged `2301` writes and 21 had two acknowledged `6040` writes. Trial 5696 was another uncertain `2301` result outside the report interval. These are counts of attempts. |

Keep the mode 3 FF05 observations scoped to their follow-ups. EN86 and
ZH86 p. 15 call for clearing `6040` bit 7 after reset and returning
`2302` to zero after the rising edge. EN86 p. 18 and the EDS list `2301`.
ZH86 p. 18 omits it. The trailing zero for `2301` is library policy.
[Alarm tests](../../../test/alarm_clear_test.cpp) already inject failures
on `6040` (`0080 → 0000`) and `2301` (`1 → 0`).
[Counter tests](../../../test/counter_clear_test.cpp) do the same for
`2302` (`0 → 1 → 0`). The separate
[release test](../../../test/release_action_test.cpp) covers a single
`0080` from the already-cleared state. Its failure loop uses the `0006`
row. A lost reply on the `0080` release row is the focused addition.

### 15. P6 lacks a way to observe the first physical home

[The homing guide](../../homing.md#remaining-specimen-evidence) lists the
evidence to collect. [BenchRoute::startHome](../../../examples/s2_bench/BenchRoute.cpp)
deliberately supplies closed evidence. [Homing preparation](../../../src/profiles/lichuan_c/Homing.cpp)
requires a measured method, matching parameters, switch evidence and a
prior acknowledged `000F`. The separate [mode 6 enable experiment](../../../src/profiles/lichuan_c/Actions.cpp)
requires `homingEnableQualified`. The [2 December checks](../../bench/20261202-prompt-audit/README.md)
refused all four methods at the input checks. No home was measured.

[The profile](../../../adapters/owner/LichuanAxisProfile.cpp) already takes
caller-supplied `HomeEvidence` through `inputs.home` and `requestHome`.
The absence of a home variant in [RecordKind](../../../include/MotorControlCAN/profiles/lichuan_c/Records.h)
does not prevent this. [P6](P6_homing_io.md) needs a reviewed, bounded
first observation procedure or a precise blocker. Keep the ordinary path
closed until the method has evidence. EN86 and ZH86 pp. 13–15 describe
methods 17, 18, 24 and 29, bit 4 edges and homing status bit **8**.
[DSP 402 §13.1.3](https://www.mirari.fr/oBnN?_language=en&_template=tdflunket#page=88)
uses bit **12** for homing attained. Do not substitute that bit or infer
reference accuracy from completion.

### 16. The present guards block both simple soft-limit orders

| Proposed order | Current behavior |
| --- | --- |
| Home, then arm | [prepareSoftLimitSettings](../../../src/profiles/lichuan_c/Settings.cpp) refuses to arm while `2100` bit 1 reports home complete. |
| Arm, then home | [checkMotionLimits](../../../src/profiles/lichuan_c/MotionLimits.cpp) requires `KNOWN_DISABLED` for homing. The earlier arming write may already have taken effect. |

For `BOUND`, `getSoftLimitState` checks a caller-supplied qualified
`ACTUAL` reference observed **no later than** the selector write's start.
The writer preserves the existing `607D` bounds. Node 2 returned the full
signed 32-bit range in [runs 842 and 943](../../bench/20261216-targets/runs.zip).
[Settings tests](../../../test/settings_owner_test.cpp) and [motion-limit tests](../../../test/motion_limits_test.cpp)
exercise the individual guards and synthetic evidence. Assert no download
for the refused step, accounting separately for earlier writes.

EN86 and ZH86 p. 18 describe `2202=1` as effective after homing without
specifying write order. The EDS default is 10. [DSP 402 §12.3.3](https://www.mirari.fr/oBnN?_language=en&_template=tdflunket#page=80)
defines home-relative limits with offset correction. Verify that coordinate
relation, a reversible bounded window and the transition order on this
firmware before claiming enforcement. The conflict is in the current
software. Whether the drive can enforce these limits remains open.

## Findings with a narrower scope

### 1. P7 already has an inventory but needs reliable links to procedures

The [P7 allocation](P7_coverage.md) covers each of 99 indexes, 202 EDS
entries and 53 manual items once. The [operation map](../../reference/lichuan_operations.json)
already links public families to code, tests and console routes. Its checker
counts 193 implemented read entries, 15 setting entries and 23 manual
workflows. The 92 blocked `setting_or_workflow` rows overlap actions.
The four hardware counters are zero, and the checker explicitly rejects
hardware promotion of workflow facets under the current schema. These counts
give neither a number of missing setters nor a completion percentage.

P7 work 2–4 already asks for the API, example or console route, test and
capture per procedure. Finding 2 shows where the matching fails.
Reuse [ledger keys](../../reference/lichuan_objects.json), including
the four withheld declarations and four reserved entries. For example,
distinguish the restricted `2300` upload, save, factory restore and cold
survival. EN86 and ZH86 pp. 15, 18 document the commands. A successful
write cannot identify all retained fields. [The driver index](README.md)
requires usable examples for supported procedures. It does not require
a separate executable for every object.

### 3. Some summaries are stale and the receiving packages lack a cross-check

[Coverage](../../coverage.md) R13 still totals 191 reads and 14 settings,
and the node-setting row lists no trials. Compare the current counts in
finding 1 and the [December results](../../reports/prompt_61.md#december-results).
Cross-check each P7 assignment against the receiving package's report.
Historical ownership in the [backlog](../../backlog.md) alone does not
expand driver scope.

I04's three outstanding standalone reads are **already assigned**. P1
owns signed I16 `605D` (EN86 p. 16, ZH86 p. 17, EDS). P5 owns U16
`2301` and `2302` (finding 13). Preserve [Q20](../../device_conflicts.md)
and allow an explicit evidence blocker. [DSP 402 §10.3.6](https://www.mirari.fr/oBnN?_language=en&_template=tdflunket#page=54)
defines option 1 as deceleration on the slow-down ramp. The EDS default
alone cannot establish that reaction here.

[Identity tests](../../../test/reads_test.cpp) already exercise one-byte
`1009/100A` against the U16 declarations on p. 15 and in the EDS, and
retain [the measured `1018:00=5`](../../bench/20261116-p51-identity-state.txt)
without probing an undeclared serial number. [D18's existing policy](../../../include/MotorControlCAN/profiles/lichuan_c/Reads.h)
uses an explicit model binding. A shared vendor and product tuple cannot
select a profile or uniquely identify a physical unit.

### 4. P1's refusal wording is ambiguous

[P1 work 1](P1_enable_stop.md) groups nonzero velocity and unresolved
writes with stale state. State the expected outcome per action. In
[Actions.cpp](../../../src/profiles/lichuan_c/Actions.cpp), `classifyRelease`
can return `ALREADY_RELEASED` with velocity or fault flags when `2100`
reports release and the low three `6041` bits are 0 or 1. It sends no
release word. Earlier reads may have run. This gives no standstill proof.

`validateStop` can accept a moving mode 3 report with the required running
indication, fresh state and acknowledged `000F`. Uncertainty grants no
blanket exception. The [owner's best-effort quick stop](../../../adapters/owner/LichuanAxisSession.h)
has a separate policy and result. EN86 and ZH86 p. 12 show the quick-stop
transition. ZH86 also shows halt. Neither instructs the caller to enable
before stopping. Keep [NMT state](https://www.can-cia.org/can-knowledge/network-management)
separate from motor state.

### 9. P3 should name the supported heartbeat transition precisely

[prepareCommunication](../../../src/profiles/lichuan_c/HeartbeatCommunication.cpp)
accepts exactly **a fresh zero baseline → 1000 ms** under its other
prerequisites. It rejects intermediate values, a repeat from 1000 and the
reverse write. The EDS declares `1017` U16 RW with default zero.
[CiA 301 §7.5.2.20](https://blog.mbedded.ninja/misc/can-protocol/cia-301-canopen-specification-document.pdf#page=109)
defines milliseconds and zero to disable production. The 1000 restriction
comes from the driver.

[P3](P3_configuration.md) covers cold retention. Both specimens retained
1000 in the [December trials](../../reports/prompt_61.md#december-results).
A restart can no longer be assumed to restore zero. Record the S56 decision
for other periods and disabling, including refusal where unverified.
Any broader claim needs readback, cadence and a verified return path.

### 11. P4 needs a specific check when the RPDO identifier changes

[P4](P4_sync.md) already requires inventory, refusal, readback and
restoration. EN86 and ZH86 pp. 15–16 and EDS `1400–1403`, `1600–1603`,
`1800–1803` and `1A00–1A03` describe four PDOs each way. They do not
guarantee every possible edit. [TPDO1](../../../include/MotorControlCAN/profiles/lichuan_c/PdoConfiguration.h)
has specific map, timer and transmission-type transitions.
[RPDO requests](../../../src/profiles/lichuan_c/PdoConfiguration.cpp)
cover restricted controlword maps and isolated type-1 target or Shutdown
experiments. S25 collision checks already have [host tests](../../../test/probe_commissioning_app_test.cpp)
for live local identifiers and an application-owned list. The application
must declare relevant identifiers on other nodes.

A separate issue arises when a valid RPDO has a **different** identifier.
`rpdoItem` first writes `0x80000000 | request.cobId`, combining disable
and the requested ID. [CiA 301 §7.5.2.35](https://blog.mbedded.ninja/misc/can-protocol/cia-301-canopen-specification-document.pdf#page=130)
prohibits changing bits 0–29 while valid. Check a strict receiver that
requires invalidating the old ID before changing it, including abort and
partial effects. A same-ID remap cannot settle that case. Neither the
[mapping procedure](https://www.can-cia.org/can-knowledge/pdo-protocol)
nor a receiver timer value establishes a CL86-C host-loss stop.

### 17. P6 needs a guarded input procedure and evidence for disputed outputs

[prepareInputEdit](../../../src/profiles/lichuan_c/InputSettings.cpp)
restricts the reversible helper to DI3–DI6.
[prepareIoSettings](../../../src/profiles/lichuan_c/Settings.cpp) already
takes the full DI0–DI6 configuration. For [O2](../../reports/prompt_77.md#deferred-to-owner-return),
identify the reviewed caller, baseline, effective-level checks and restoration
for DI1, DI2 and DI0. A full setter alone does not establish a safe polarity
trial. Preserve existing protection and the switch checks in P6.

The [console](../../../examples/common/ProbeConsole.cpp) explicitly refuses
`io do` and `io 60fe`. EN86 p. 18 assigns `2400:0E` to Y2, while ZH86
p. 19 and EDS `2400subE` assign Y1. Page 8 and the dictionaries disagree
on functions 2 and 3. [DSP 402 §9.3.16](https://www.mirari.fr/oBnN?_language=en&_template=tdflunket#page=43)
describes the `60FE` mask but leaves bits 16–31 vendor-specific. OP86
p. 7 cannot settle the pin mapping. Readback of both children in
[runs 840 and 941](../../bench/20261216-targets/runs.zip) establishes
no electrical effect. Keep these writes gated pending applicable evidence.

[Input and output settings](../../io_settings.md) and [tuning](../../tuning.md)
already list decisions. Of `2500–2520`, only loop selection has a typed
write. No verified time conversion for the filters or unrestricted tuning
range follows from EN86 and ZH86 pp. 18–20 or EDS RW flags.

### 19. P8 must distinguish owner enqueue from later controller submission

The [minimal ESP-IDF example](../../../examples/minimal_idf/main/main.cpp)
only reads. The absent motion callback is appropriate there. For guarded
writes, [CanBusOwner::transmit](../../../adapters/owner/CanBusOwner.cpp)
calls `Transport::beforeTransmit` once before handing an ordinary download
to the transport. [FirmwareProbe](../../../examples/common/FirmwareProbe.cpp)
and [EspProbeMain](../../../examples/common/EspProbeMain.cpp) show how the
application matches binding, sequence and transfer to the owning session
and passes its fault decision to [preflight](../../../adapters/owner/LichuanAxisSession.h).
An unmatched ordinary write must fail closed. Keep best-effort stops separate.

[TWAI](../../../adapters/twai/TwaiAdapter.cpp) can queue the frame and
defer SDK submission. `promote` checks service eligibility and can invoke
the board callback installed by `setDownloadInterlock` on each submission
attempt. It does not rerun session preflight. [Move tests](../../../test/move_relative_test.cpp)
cover stale evidence and faults at owner handoff. [TWAI tests](../../../test/twai_adapter_test.cpp)
cover withdrawal after deferral. In the consumer, verify both boundaries
for the conditions each guard promises, continued peer service and no replay.
A refusal before enqueue and a queued frame proved unsent are distinct.

## Claims removed from the issue list

### 7. Reject the missing common motion API claim

[AxisSession](../../../include/MotorControlCAN/AxisSession.h) exposes
absolute, relative and wrapped-angle moves and finite velocity.
[Motion parity tests](../../../test/lichuan_motion_parity_test.cpp)
compare common and native calls through terminal results, including the
actual-position relative case. [Commanded-base tests](../../../test/move_commanded_test.cpp)
use synthetic evidence. [Profile tests](../../../test/lichuan_axis_profile_test.cpp)
check independent feedback factors, generations and expiry.

[P2](P2_motion.md) still owns physical travel, sign, rounding and ramp
effects. EN86 and ZH86 p. 18 and the EDS declare `2200` RW. The typed
subdivision setter preserves it when changing `2201`. Its write restriction
is a library decision. In [714 and 717](../../bench/20261210-attended/README.md)
the trajectory fit the old ramp better after the acknowledged set-point.
That is an inference from motion, separate from parameter readback.

### 10. Reject the claim that per-field persistence rules are absent

[P3 work 3–5 and exit](P3_configuration.md) already require individual
outcomes and first reads before reapplication. [verifyPersistence](../../commissioning.md)
can record cold survival for `6081`, `6083` and `6084` individually.
The [factory trial](../../reports/prompt_61.md#december-results) matched
20 backup fields despite heartbeat, mode and state changes. [Node 2](../../bench/20261216-targets/README.md)
retained target 1000 while actual position reset to zero. A wider comparison
table is useful, with untested cells left unknown. No extra saves are
justified to populate it.

S27 deliberately keys RAM counts by address. An MCU restart loses those
counts. The [runner's optional campaign cap](../../../scripts/s2_bench.py)
can still count earlier attempts in the same ledger at the same address.
Changing addresses splits the totals. Any physical-unit budget remains
with the caller.

## Existing requirements and advice

### 5. P1 already exposes enable displacement and uncertain release

[Action evidence](../../../include/MotorControlCAN/profiles/lichuan_c/Actions.h)
and the [console test](../../../test/motion_console_test.cpp) cover position
at start, word 7 and last observation. [Run 819](../../bench/20261210-attended/README.md)
printed three values of 3100 from `8031`. That checks reporting only.
[Run 098](../../bench/20261209-attended/README.md) showed movement at word
7 from `4050/0014`. S57's reporting decision is closed. Keep the warning
about displacement before a new target.

S58 remains uncertain. In 088, experimental `0006` after mode 3 halt
gave `C031/0015`, zero reported velocity and a newly asserted running
bit. [Runs 041–042](../../bench/20261210-attended/README.md) used
`0000` on the other drive and cannot qualify the `0006` row. P1
already assigns the remaining cancellation, idle release and holding
checks. A stationary shaft alone cannot measure holding torque.

### 12. P4 already separates feedback, synchronized start and group stop

| Claim | What can be concluded |
| --- | --- |
| Feedback | [180,000 confirmed SYNCs and 180,000 TPDO1 frames per node](../../reports/prompt_56.md#sync-10-ms-30-minutes) show delivery counts. They cannot date each sample. The observed TPDO1 lacks `2100` and `606C`. Keep Q27 and reused-route checks. |
| Common start | [Run 956](../../bench/20261216-targets/README.md#target-only-result) exposed the last target before SYNC. In [1074 and 1101](../../bench/20261217-clocked/README.md), node 1 changed state after `0006` without an eleventh pulse. Compare the next-SYNC rule in [CiA 301 table 68](https://blog.mbedded.ninja/misc/can-protocol/cia-301-canopen-specification-document.pdf#page=131). Neither experiment sent a bit 4 start edge (EN86 and ZH86 p. 12). [The console test](../../../test/probe_commissioning_app_test.cpp) already rejects `001F` without sending it. Keep Q28 closed. |
| Common stop | [Trial 161307](../../bench/20261217-pair/README.md) reports separate member outcomes. [The single-node asynchronous trial](../../reports/prompt_61.md#december-results) tested `000B` at rest. Neither demonstrates M16's shared-frame stop or moving stop skew. |

[P4 work 2–5](P4_sync.md) already requires independent timing, evidence on
both drives, remote withdrawal and separate stop results. Wire order alone
cannot prove internal latching or shaft onset. Keep M16 a separate scope
decision.

### 14. P5 already separates recovery from command settlement

[P5 work 4](P5_faults.md) explicitly covers late replies, boot during a
write, bus-off, stale caches and one silent node. Use duplicate delivery
and peer progress on a still-usable bus as focused integration cases.
[The communication rules](../../communication_practice.md) preserve
uncertainty and prohibit implicit replay or reset. Reacquire the evidence
the next operation consumes. D14's accepted marker policy and host
[reconciliation tests](../../../test/sdo_reconciliation_test.cpp) leave
[H04's independent wire observation](../../backlog.md) open.

### 18. The isolated motion demonstration is P8's existing deliverable

[Minimal axis](../../../examples/minimal_axis/CMakeLists.txt) links the
probe application and a test board. [Minimal IDF](../../../examples/minimal_idf/README.md)
reads mode. [The FieldCore-like example](../../../examples/fieldcore_consumer/README.md)
uses synthetic prerequisites and the [bus consumer](../../../test/bus_consumer/CanBusOwner.cpp)
expects enable refusal. None demonstrates live motion from the two
isolated exports. [P8 work 1–3](P8_handoff.md) already requires that
demonstration, two-axis service and an interruption. Reusing the small
consumer earlier is optional. No extra machine application is required.

### 20. The result lifetime is documented

[AxisOperationResult](../../../include/MotorControlCAN/AxisSession.h)
copies `operationId`, state, outcome, execution and completion. Only
`native` borrows the underlying record. Copy needed native fields before
replacing or retiring that operation. An unrelated command need not
invalidate the view. Keep the caller's request ID and generations alongside
the result and retain interrupted motion separately from the stop.
Test unread-result pressure and a late reply from an old binding under
[the existing contract](../CONVENTIONS.md). `supports` checks availability.
Preparation checks live prerequisites.

### 21. P8 already requires the workflow and exact-commit CI

[Full verification](../../../scripts/verify.py) runs host, package and
documentation checks. The [workflow](../../../.github/workflows/verify.yml)
runs firmware jobs separately. In particular,
`python scripts/check_bus_firmware.py --target idf --build-dir .build/firmware-bus-idf`
[builds the isolated bus fixture and enables the minimal IDF read](../../../scripts/check_bus_firmware.py)
on ESP32-S3. This compile check does not exercise a physical drive.
Distinguish the passive default, enabled consumer, selected fixture build,
live result and CI on the pushed candidate. [P8 work 4–5](P8_handoff.md)
and [COMMON](../COMMON.md) already assign these responsibilities.

### 22. The queue limit is documented

[START_HERE](../START_HERE.md) describes the default three incomplete
reviews and manual selection of independent work. AgentCore 0.6.1
`runPrompts` stops the current queue at that limit. A missing fixture
blocks only dependent qualification. Select a ready package separately,
record the missing measurement and resume when it becomes possible.
No need to mark partial work complete or repeat a physical action for review.

## Verification and boundaries

The [source manifest](../../reference/SOURCES.json) hashes matched EN86,
ZH86, OP86 and the EDS. All 202 EDS scalar sections matched the ledger's
raw fields. The [drive](../../audit/2026-12-18_cl86_drive.md) and
[communication](../../audit/2026-12-18_cl86_canopen.md) audits provide the
earlier evidence trail. Three independent read-only reviews covered P1–P2,
P3–P4 and P5–P6. The integrated review checked the source claims, inventory,
validator probes and consumer paths.

The existing GCC Release build was up to date. **81 focused CTest cases
passed**, including all 33 distinct P1–P6 exit tests. The original 76
were rerun together. The five additional cases were `bench_console`,
`settings_owner`, `ledger_validator_contract`, `probe_settings_app` and
`motion_console`. The promptset, generated objects, operation map and
whitespace checks passed. No new firmware image, live trial or formal
standards-conformance test was part of this review.

The following registered tests supplement the package lists. Reuse their
assertions before proposing more tests for the same behavior.

| Package | Relevant CTest cases |
| --- | --- |
| P7 | `lichuan_operations_contract`, `ledger_validator_contract`, `api_ownership`, `multidrive_contract` |
| P1 | `mode_select`, `drive_state`, `motion_console` |
| P2 | `lichuan_motion_parity`, `move_angle`, `move_commanded`, `velocity_owner`, `reviewed_records`, `record_console` |
| P3 | `heartbeat_communication`, `discovery` |
| P4 | `pdo_observations`, `pdo_experiment`, `probe_commissioning_app`, `sync_watch_contract` |
| P5 | `reads`, `network_events`, `sdo_reconciliation`, `nmt_services` |
| P6 | `homing`, `homing_action`, `settings_write`, `settings_owner`, `probe_settings_app` |
| P8 | `common_axis_session`, `lichuan_axis_profile`, `fieldcore_consumer`, `minimal_axis`, `twai_adapter` |

### Consumer and runner checks

| Read-only comparison | Consequence for this review |
| --- | --- |
| MotorControl-RS `71c7dc6`, unrelated audit edit and two untracked example manifests | `examples/common/RtuBusOwner.cpp` unchanged from `34baa1b`. Keep `BusOwner::admitUrgent` separate from reply validation and uncertainty in `collect`. |
| FieldCore-node `f40862fe`, clean | `src/devices/rs485_motor/Rs485MotorModule.cpp` unchanged from `da73fddf`. `startMotor` checks request identity, deadline and unread results. `takeMotorResult` copies before release. Reuse that ownership rule only. |
| MachineCore `1eec899`, clean, two ahead | Unchanged since the original review. `docs/motion-and-control.md` distinguishes drive, joint and logical axis. Keep transforms and group policy in the [consumer](../optional/README.md). |
| AgentCore `556ff28`, clean | Installed 0.6.1 `src/sets.js` and `src/run.js` match this checkout. `load` follows the manifest and `runPrompts` enforces the review limit. This page stays outside the queue. |
