# Finite Lichuan velocity

The binding's `TimingPolicy::velocityAgeUs` limits the age of the oldest required observation. Zero, the
default, disables this elapsed-time limit. Command acknowledgement, node generation and capture ordering
still apply. A qualified motion report needs monitor status, statusword, mode, actual position and actual
velocity. Each component keeps its own capture time. The velocity duration, scheduled stop and final
settlement deadline remain finite. Their service reserves use twice the binding's SDO response timeout per exchange.

A finite CL86-C velocity run needs a recent DRIVER upload of `2201:00` under its axis reservation.
The profile compares the absolute effective motor rpm times the observed subdivision against
`60 * COMMAND_PULSE_LIMIT_HZ` before writing. A changed setting, a new reservation or an expired
upload requires another acquisition. In an attended range probe, the caller must set both
`rangeProbe` and `allowPulseLimitExperiment` to request a command above the project margin.
During the same continuously reserved run, an in-run change can reuse the original valid
upload. The profile rechecks its identity and epoch and applies the limit to the new rate. See [speed units](speed_units.md#pulse-rate-and-pulse-limits)
and [enable-fault reporting](fault_reference_actions.md).

The native speed, ramp and position units, their whole-rpm and ramp-time limits and the measured delivered rate are
explained in [Speed, ramp and position units](speed_units.md).

`prepareVelocity`, `nextVelocity`, `advanceVelocity` and `serviceVelocity` operate
on caller-owned `VelocityContext`. `AxisSession::requestVelocity` connects them
to the existing owner and urgent stop. No CLI or second SDO engine is required.
The [offline example](../examples/velocity_preview/README.md) shows exact rate
conversion and the closed capability gate. The native fake-owner tests exercise
the complete sequence; they establish no firmware or physical qualification.

## Admission and source boundary

Finite velocity requires checked DI and drive soft-limit evidence before its
first write. The input guard rejects unknown limit wiring. To start away
from a held limit, the sign of the effective native rate must point away
under the measured `positiveToward` mapping, with `awayStartQualified`
for the same target. Active stop assignments (functions 5 and 6) block
a start even with `inputGuard` off or a terminal declared unconnected.
The retained result records the opt-out. The existing
seven-exchange monitor cycle already includes `2101`, so checking inputs adds
zero wire exchanges. A newly active protective input in the mode, word-six or
word-seven report can still refuse the start before word fifteen. The observed moving-to-stationary transition and effective
input masks stay separate from a conclusion about physical cause.

The optional `VelocityOptions::travelGuard` takes a qualified ACTUAL witness in
the current absolute command domain, a qualified command scale, and a fresh
`6064` report matching the witness. It refuses a command directed out of the
window at or beyond an edge, including when a setup report first reaches that
edge. An inward run may start outside. After word fifteen, feedback crossing
either edge or moving farther outside ends the run with `HOST_TRAVEL_LIMIT`
and requests its own stop. The retained
`travelPollDistance` rounds up requested speed multiplied by the poll delay
plus seven queue and response budgets. This is the distance budget for host
observation latency. Drive speed variation and stop distance require separate
evidence. The guard defaults off and a guarded run refuses rate changes.

`FiniteVelocityRequest` adds a positive `durationUs` to the unchanged pure
`VelocityRequest`. Lichuan `60FF` requires integer motor turns per minute:
`nativeRateBasis=MOTOR_TURNS`, `nativeVelocityTime=MINUTE`, integer representation.
Conversion happens once through `prepareVelocityTarget`; the context retains
the engineering request, effective signed rpm, quantization error and binding.
Binary32, command-increment rates, a stale generation, zero speed, overflow and
unqualified reverse requests fail before work. Positive native range is bounded
by the caller's evidenced range and the documentary 3000 rpm ceiling. Negative
encoding is not evidence of reverse behavior. Ramp times are positive integer
milliseconds, at most 2000; undocumented zero meaning is rejected.

### Speed and acceleration in user units

The rate goes through `prepareVelocityTarget` in any unit the axis scales support. Ramps given
as one acceleration go through `LICHUAN_C::prepareAccelerationRamp` with
`RampUse::VELOCITY_START`: both `6083` and `6084` take the one converted time, the measured
condition. The acceleration form needs a whole-rpm magnitude inside
`VELOCITY_RAMP_LAW_MINIMUM_RPM..VELOCITY_RAMP_LAW_MAXIMUM_RPM` (6..3000) and a rounded time
inside `VELOCITY_RAMP_LAW_MINIMUM_MS..VELOCITY_RAMP_LAW_MAXIMUM_MS` (200..2000 ms): a box
inside the bounding box of the measured points, in which runs at 6 to 10 rpm were measured
only with 200 ms ramps, at 60 to 300 rpm only with 1000 ms and above 1000 rpm almost only
with 2000 ms. The box widens nothing: `prepareVelocity`'s own range, the evidence's and a
bound record's (`checkRecordVelocity`) still apply to the profile. Write the result's
`time.effectiveMs` to both ramps and its `source` to `VelocityProfile::rampSource`.
`prepareVelocity` accepts that source only for this start: `VELOCITY_START`, the current
binding and configuration epoch, the run's effective rate and the time in both ramps;
anything else is refused with `VelocityError::RAMP_SOURCE` before any work, and the frozen
profile keeps it. A separate deceleration (`VELOCITY_DECELERATION`) keeps native
milliseconds. A run whose ramps came from the acceleration form admits no rate change:
`validateVelocityChange` and `prepareVelocityChange` refuse it with
`VelocityError::RAMP_CHANGE` before any frame, because a measured change takes the whole ramp
time and the unchanged ramp would silently give another acceleration. A run with native
milliseconds changes as before. `ProbeMotion::requestVelocity` takes the converted profile for one run;
the console form is `velocity VALUE RATE FRAME DURATION_MS accel VALUE ACCEL FRAME configured
normal|fast` ([CLI contract](cli_contract.md)). For example 120 rpm at 600 rpm/s is 200 ms for
both ramps.

Basis, MEASURED on drive reports of both CL86-C specimens, one firmware
([ramp analysis](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261127-p60-ramp-analysis/README.md)): a start from rest reaches the
rate in the ramp time after a start latency of about 0.465 s from word `000F` (314 runs,
6..4500 rpm, both signs, 200..2000 ms, always `6083` = `6084`, so which object sets it is not
shown). Above 3000 rpm there are 23 runs; 4500 rpm completed once (node 2, 2000 ms), and
4000 rpm faulted FF05 with 200 ms ramps on 2026-11-13, so the box stops at 3000 rpm. The 0.99201 count rate and the ramp about 1 % longer than written are observations,
never compensated ([speed units](speed_units.md)).

`VelocityEvidence` is closed by default. Opening it asserts an actual retained
record for the selected model/raw firmware tuple, status layout, startup, chosen
stop and rate range. Under the [identity policy](drive_actions.md) the
record's product fields (`1000`, `1018:01`, `1018:02`, `2000`) must equal a current identity read, or
the run is refused before any write; firmware fields (`1009`, `100A`, `1018:03`, `2001`) that differ
admit the run, and `VelocityContext::identity` keeps it flagged firmware unqualified with both tuples.
A change record compares itself with the run's observed identity into `VelocityChange::identity`. Mode changes while released and reverse operation require
their separate facts. `modeChangeFromRaw` names the one qualified source mode;
a mode1-to3 record cannot authorize mode0/6-to3. Admission requires a fresh complete MONITORS, STATUS and
FEEDBACK read, released/not enabled, no running or alarm, and raw velocity zero.
Changing mode on an enabled drive is refused, including home-to-move workflows.
Neither power-up nor an earlier position trial establishes these conditions.
The session also requires the admission cycle to follow its latest write: a
recent but contradicted pre-run released sample cannot admit another run after
a halt left the drive enabled.

One exception to "no running" (backlog S18): after a moving quick stop both specimens report
their release with 2100 running still latched, `2100=0015`, `6041=C050`, mode 3, `606C=0` and
`6064` still (reads 1514 and 1608), so without it no second run could start in the same
power-up. Admission takes that latch only in mode 3, only together with the release, 6041 low
bits 000, alarm clear and 606C zero. Word 6's cycle may still show the latch and must then read
the admission's 6064: the second fresh report of one standstill before any enabling word. From
word 7's cycle on the latch must be clear, as word 7 cleared it in mode 1 (trial 308,
`6041=0033`, `2100=0000`); otherwise the prefix fails with the run's stop requested. In mode 3
this was measured once, on node 2 (trial 1742): word 6's cycle still read `2100=0015`, `6041=C031`
at the admission's 8412, and word 7's read `2100=0001`.

### Attended experiment scope

`VelocityGate::ATTENDED_EXPERIMENT` admits one finite run whose mode 3 start and
stop are what the run measures, not facts it claims. It follows the existing
experiment gates (`EnableGate::ATTENDED_EXPERIMENT`, the `ISOLATED_EXPERIMENT`
scopes of the PDO and communication settings). Under it `startQualified`,
`stopQualified`, `modeChangeQualified` and `reverseQualified` must all be false,
so the drive must already report released and stationary in mode 3 and only a
positive rate can be prepared, unless the reverse probe below is set. The rate is at most
`VELOCITY_EXPERIMENT_MAXIMUM_RPM` (60 rpm) and the duration at most
`VELOCITY_EXPERIMENT_MAXIMUM_DURATION_US` (20 s). These two bounds are project
policy for an unmeasured start and stop; they say nothing about the drive.
`record` names the experiment's own retained record. Every other check is the
same as for `MEASURED`: the identity rule above and the exact dialect, released stationary mode 3
admission, the ZH86 p13 order, duration coverage and stop reserve, the fixed
deadlines, the run's own stop at due, retained uncertainty after a possible
transmission, no retry and the checked fault path.

A claim inside the experiment (either qualification flag, a mode change or a
reverse range) is refused as `ARGUMENT`; a rate over the bound likewise, and a
longer duration as `TIME`. A `MEASURED` record without both start and stop
facts stays `UNSUPPORTED`/`CAPABILITY`, and `CLOSED` stays the default. The
context keeps the gate it was prepared with: a run under the experiment never
reads as qualified, and a successful terminal qualifies nothing by itself. The
attendant's independent power cutoff is the control the library cannot see.

The S2 bench has an existing, explicit unattended-motion waiver exception,
described in [bench facts](hardware_bench.md). Its historical `attended=1` and
`ATTENDED_EXPERIMENT` labels then mean the host admission gate was satisfied by
that recorded waiver, not that an observer or cutoff operator is present. Record
those absent facts separately and keep every qualification flag false. This does
not change the native scope, rate, duration, stop or uncertainty checks.

**Range probe (prompt 59).** `VelocityEvidence::rangeProbe`, admitted only under
`ATTENDED_EXPERIMENT`, raises the experiment's rate bound from 60 rpm to
`VELOCITY_RANGE_PROBE_MAXIMUM_RPM` (6000 rpm, twice the documented 3000) and
refuses ramps under `VELOCITY_RANGE_PROBE_MINIMUM_RAMP_MS` (200 ms). Both are
project policy for the attended range ladder and say nothing about what the drive
or motor reaches; `60FF=3001` was stored unchecked (trial 2001), so the drive's own
behavior above 3000 is what the probe measures. Any other gate with `rangeProbe` is
refused as `ARGUMENT`, and a probe run qualifies nothing.

**Reverse probe (prompt 59 item 4).** `VelocityEvidence::reverseProbe`, admitted only
under `ATTENDED_EXPERIMENT`, is the run that measures what a negative `60FF` does. No
source states a direction rule: the EDS and the p17 dictionaries declare `60FF` I32,
the EN86/ZH86 p13 mode tables give it as UNSIGNED32 0~3000 ([Q03](device_conflicts.md),
open), and `606C` already reads signed rpm (-60 during a 60 rpm move in the negative
direction, trial 706). With the probe, `maximumReverseRpm` states the experiment's
reverse range, 1 to the experiment's cap (60 rpm, or 6000 with `rangeProbe`), and a
rate down to its negation is admitted and written as its two's complement I32 (-6 is
`23 FF 60 00 FA FF FF FF`); positive rates are unchanged and zero stays refused. From the enable report on, before running is
observed too, a cycle whose `606C` opposes the command by more than
`VELOCITY_REVERSE_PROBE_SIGN_MARGIN_RPM` (2 rpm, one cruise step) ends the run as
`OBSERVATION_SCOPE` (`"reported velocity opposes the command"`) with its stop requested;
without the probe a wrong-sign report before running is only no running evidence. The
margin is project policy, and `606C` is the drive's report, not an independent direction
observation. `reverseQualified` stays a `MEASURED` claim that only a reviewed reverse
record (prompt 58) sets; the probe beside it, or under any other gate, is refused as
`ARGUMENT`, and a probe run qualifies nothing. A sign change during a run stays with
prompt 52's measurements (F15).

**Over-speed stop (every gate).** An enable-report or running cycle whose `606C`
magnitude exceeds the command's by more than a fifth plus
`VELOCITY_OVERSPEED_MARGIN_RPM` (10 rpm) ends the run as `OBSERVATION_SCOPE` with
its stop requested. The bound is project policy; `606C` is the drive's own report
(2 rpm steps at cruise on both specimens), not an independent speed observation.

The selected conditional sequence follows **ZH86 PDF p13**: mode 3, observe mode
3, target/ramp writes, then `6,7,15`. **EN86 PDF p13** enables before parameters
and refers to position trigger bits; the library does not combine those recipes.
EDS `[60FF]` specifies I32/default120, while the mode table says U32/0..3000 rpm.
The signed representation is retained without inferring a negative operating
range; only the reverse probe above sends a negative value, as an experiment.
OP86 p11 agrees with ZH86 but has the retained 57/86 heading conflict.
See [Q03/Q11](device_conflicts.md) and the [original facts](audit/LICHUAN_MOTION_FACTS.md).

## Sequence and timing

| Phase | Work and evidence | Failure consequence |
| --- | --- | --- |
| Prepare | Copy intent, axis/configuration, identity/dialect/range record and fixed budgets | Atomic refusal; no admitted work |
| Optional mode | `6060=3` only from qualified released state; acquire fresh `6061=3` and state | No alternate sequence or silent release |
| Parameters | `60FF` I32, `6083` U32, `6084` U32, each once with its terminal retained | Partial effects remain; no retries |
| Enable | `6040=6`, then7, then15, with fresh observations and at least nominal10 ms between acknowledged words | Unknown or contradictory evidence ends the run; possible effects stay |
| Run | Bounded state/feedback cycles, matching mode/dialect and direction | No inferred physical movement from a successful write |
| Stop due | A separate urgent stop operation through the same owner, original deadline | Occupied/unresolved channel policy remains authoritative |
| Terminal | First run failure, setup/start/stop evidence and stop observation retained separately | Later health/recovery or separate stop cannot rewrite this result |

Preparation at `t0` fixes `stopDueUs=t0+durationUs`. Queue pressure, mode setup,
parameters and enable consume this interval. Neither admission nor an ACK
restarts it. The supplied `deadlineUs` remains fixed and must leave the checked
caller stop reserve after due. Duration must be covered by `maxPolls *
pollIntervalUs`, and all time arithmetic is checked within `0..INT64_MAX`.
`maxPolls` bounds running observation cycles. The three enable confirmation
cycles, the optional mode confirmation and any final-enable window cycles (below)
have their own fixed bound and do not consume that allowance. `observations` retains the total cycle count;
`runningPolls` records the running subset. An accepted duration at the exact
coverage limit must not stop early merely because setup required observations.

Call `serviceVelocity` only after consuming and releasing any admitted service
terminal. At due it requests stop settlement; strictly later than
`stopDueUs+pollIntervalUs` records `SERVICE_TIMEOUT`. Bounded stop work may still
run within the original deadline, while preserving that first failure. At
`nowUs >= deadlineUs`, processing expires even if the response arrived earlier.
Each start/setup download has its own cutoff at stop due and must fit its
queue/response budget before admission and handover. The owner accepts a shorter
service cutoff without changing the operation deadline; expiration retires
queued work or retains uncertainty for work the controller cannot retire.
A later stop is a new explicit action with its own budget, never an extension.
Local cancellation emits no stop.

The application rechecks frozen rate/configuration and time at admission.
Its transport's `beforeTransmit` must call `AxisSession::preflight` for the
same checks at controller handover: a queued write cannot start after due or
after configuration invalidation. One receiver continues to dispatch other
nodes, heartbeat, PDO and EMCY. Fault events must reach the session's checked
fault path as for position operations.

## Stop and retained uncertainty

The mode-3 DEC-8 row accepts the actual latest acknowledged `6040=000F`, fresh
enabled/running mode3, then one `010F` or `000B`. It sets
`predecessorDocumented=false`: the manuals place those arrows in their position
section. This is project policy, not a manufacturer statement or a safety stop.
No enabling preamble is sent. Direct mode3 stop from other words is refused;
explicit running HALT-to-QUICK escalation uses the existing action path.

The position-mode release fallback is reused for mode 3 only for a QUICK_STOP that followed a
running report, and only as its standstill rule (backlog S18, below). Successful mode3
settlement needs its own supported fresh state observation; service ACK alone is insufficient. An unresolved channel can take only the
explicit best-effort `000B` route under DEC-2, only when QUICK_STOP was selected:
one transmission, execution
`UNKNOWN`, no correlated reply, no automatic resend. A HALT request grants no
permission to substitute `000B`; a later explicitly requested QUICK_STOP is
independent. See [stop policy](stop_actions.md).

`needsStop` begins at the first possibly enabling write and survives uncertain
failure or cancellation. `AxisSession::velocityNeedsStop` fences later motion,
enable and counter changes until a new checked stop observation settles the
application fact. The old concrete velocity result stays unchanged. Reopening,
controller recovery, ordinary health and terminal-slot release cannot clear it.
Controller-proved non-transmission of the first enabling word refines its
provisional needs-stop notice; earlier possibly transmitted words still count.
Parameter writes retire retained `MOTION_PARAMETERS`, including the other mode's
shared `6083/6084` snapshot; they do not advance configuration generation.

### The stop after the run's acknowledged 000F

Once the run's final `000F` is acknowledged, every failure that asks for the
run's stop sends it, within the run's deadline, whatever the drive reports:
`010F` for HALT, `000B` for QUICK_STOP, each exactly once. `AxisSession` first
tries the ordinary mode 3 admission above. When that refuses, and the run's
acknowledged `000F` is still the session's latest controlword, it prepares the
same stop with `prepareVelocityStop`, which needs only that word: a report after
the `000F` need not show its effect yet (see trial 1009 below). Neither stop sets
an enabling bit the `000F` did not already request, so this is the run's own stop
after its own word, not an enable and not a replay. The same path serves a later
explicit `requestStop` while `velocityNeedsStop` holds and that `000F` is still
the latest word, for example after a local cancel.

Such a stop is unqualified. The stop's own context records what it saw, but its
not-running report settles nothing unless the run's latest cycle before the stop
request reported the drive enabled and running (6041 low bits 111, 2100 running
set, no alarm or release, mode 3), the report an ordinary mode 3 admission needs.
Otherwise the drive was not reported running before the stop either.
`advanceVelocityStop` then keeps `needsStop`, `completion` `NOT_OBSERVED` and the
first failure, and the session keeps `velocityNeedsStop`; a stop admitted on the
`000F` alone never clears that fence.

Before the run's final `000F` is acknowledged no such stop exists: from words 6
or 7, `010F` would be the first enable-operation word, and HALT allows no `000B`
substitute. A QUICK_STOP run can still take the DEC-2 `000B` path when the stop
policy allows it. When the requested stop cannot be composed at all, the session
records that with `advanceVelocityStop(context, reason, now)`: the run ends
`FAILED` with its first failure, `phase` `STOPPING`, `stopRequested` set,
`stopOperation` zero, `stopOutcome` `INVALIDATED` (or `DEADLINE` at or after the
deadline) and `stopExecution` `NOT_TRANSMITTED`, and `velocityNeedsStop` stays.
Before this change the same case ended with `interruption` `INVALIDATED`, which
named a lifecycle change that had not happened.

`velocityNeedsStop` is the application's signal and must not be ignored: the
drive may start or keep running. When `velocityAction().stopExecution` is
`NOT_TRANSMITTED`, no stop of the run left (local cancel, withdrawal, deadline,
or a requested stop that could not be composed), and the application must stop
the axis itself: `requestStop`, or the independent cutoff where that refuses.
While the fence stands an idle report no longer refuses either stop path, so an
explicitly chosen QUICK_STOP can take the DEC-2 `000B` after such a run even when
a fresh read reports word 7's state. Local cancellation still sends nothing.

The session alternates two shared state-read buffers so a stop sees the last
complete cycle, not a partial newer cycle. Starting a move or velocity operation
reuses those buffers; retain a copy if an application needs older raw cycles.
The concrete context keeps owned summaries and service terminals.

### Quick stop in mode 3 and the next run (backlog S18)

Measured on 2026-11-10 ([rounds 8 and 9](reports/2026-11-10_bench_r8.md)), drive reports on both
specimens and one firmware: `000B` from a running run at 30 rpm (trial 1513, node 2) and 60 rpm
(trial 1607, node 1) read `2100=0014` (released, running latched), `6041=C050`, `6061=3` 28 ms
later, and the later reads 1514 and 1608 found `2100=0015`, `6041=C050`, `606C=0` with `6064`
unchanged. Those runs ended `OBSERVATION_SCOPE`, uncertain and fenced, because the mode 3 stop
scope refused a release.

Now the run's own QUICK_STOP, when the run's latest cycle before the request was a running report
(the `runningReport` rule above) and the stop's `maximumAgeUs` covers seven fields, reads 6064 and
606C from its first cycle (`ActionContext::standstillObserving`). Two released cycles in a row with
alarm clear, mode 3, low bits 000, 606C zero and 6064 unchanged complete it as `OBSERVED`, running
latched or not, and the run then ends `SUCCEEDED` with `needsStop` clear. One released report never
completes it, and a cycle that moved, read 606C nonzero, an alarm, another mode or other low bits
leaves the run fenced as before. An explicit QUICK_STOP that `prepareStop` admits on a fresh running
report after the run's `000F` follows the same rule and, once observed, clears `velocityNeedsStop`.
A QUICK_STOP on the run's `000F` alone (S16, no running report before it, or after the run ended)
keeps the old scope and never clears the fence, and HALT is unchanged.

**After the release the drive is released:** torque was not observed, so treat a load the motor held
as no longer held. A plan with one stop cycle (such as interval 5000 ms with deadline 15500 ms)
cannot settle a release and ends at its deadline. The S18 bench plan (12 s, interval 4000 ms,
deadline 17000 ms) gave the stop two cycles, at the command and about 4 s later, only because every
exchange answered at once. Since backlog S19 `prepareVelocity` refuses that plan at full 350 ms
service budgets, and a stop interval shorter than the run's gives the second cycle room (below).

A run may start from the latched release described above. After a settled HALT,
`9437/0001` in mode 3 refuses another velocity start and an ordinary direct quick
stop. The [attended stop experiment](stop_actions.md) has two cases. With the run's
own acknowledged HALT still current, `prepareHaltedVelocityQuickStop` can prepare
one `000B`. Trial 1883 observed release in two cycles. After an MCU restart the
session has lost that history. The restart exception requires the attended flag,
explicit best-effort permission, the same fresh halted report and no motion write
in this session. Trial 1802 ended uncertain. The
released report in 1822 leaves that outcome unchanged. Neither path clears a fence.

### Stop interval after due (backlog S19)

`VelocityOptions::stopPollIntervalUs` is the delay between the observation cycles of the run's own
stop when that stop is requested at or after `stopDueUs`. Zero, the default, keeps `pollIntervalUs`.
It may be shorter than the run's interval, so a run read every few seconds can still see two released
cycles within the reserve after due. `velocityStopIntervalUs(run)` returns the interval the run's stop
uses, and `AxisSession` passes it as the due stop's `ActionOptions::observationIntervalUs`. A stop
requested before due, after a failure, keeps `pollIntervalUs`: it has the time left to due as well as
the reserve. The value is the caller's cadence, not a device timing; no record states how soon a CL86-C
reports a standstill after `000B` or `010F`.

With QUICK_STOP, `prepareVelocity` refuses the run before any write (`VelocityError::TIME`, "velocity
deadline lacks a quick stop's second check after due (stop interval)") unless `deadlineUs - stopDueUs`
exceeds the stop interval plus 15 service budgets: the stop word and two seven-field cycles at the full
budget. The budgets are the worst case; when exchanges answer at once a third check may fit, which
nothing guarantees. A HALT completes on one not-running cycle and keeps the `requiredStopBudgetUs`
reserve alone. In trial 1370 (2026-12-05, 4250 rpm) the first stop check, 6 ms after `000B`, still
read `606C` 3616, the next, 4.05 s later, read `2100=0015` with `606C` 0, and no third check fitted the
5000 ms after due, so the run ended `DEADLINE` with `uncertain=1` ([backlog S19](backlog.md)). The S2
bench line's field and plan are in [hardware bench](hardware_bench.md#attended-bench-routes).

Bench, QUICK_STOP on node 1 at 30 rpm: the stop was confirmed by two checks before the deadline with a
stop interval of 1700 ms and 5000 ms after due (trial 224, image H, 2026-12-07) and of 4500 ms and 8000 ms
after due (trials 281 and 286, image K, 2026-12-08, [record](bench/20261208-attended/README.md)). Trial 284
(2000 rpm, 4500 ms, 8000 ms after due) repeated trial 1370 on purpose: the first check, which ended 55 ms
after the stop word was admitted, read `2100=0014`, `6041=C050` and `606C` 980; the next, 4.5 s later,
read `2100=0015` and `606C` 0; no third check fitted, so the run ended `DEADLINE` with `uncertain=1` and
`velocityNeedsStop()`. The admission rule guarantees two checks after due, not that the first sees a
standstill: a stop from speed needs a stop interval short enough for a third.

### Acknowledging a released standstill (backlog S19)

When the run's own quick stop ends without settling on a drive that has released and stands still,
`velocityNeedsStop()` stays. The one-read `AxisSession::acknowledgeStandstill` refuses that drive while
`2100` keeps its running latch, which both specimens kept after a moving quick stop (`2100=0015`,
`6041=C050`, reads 1514 and 1608). The two-read form `acknowledgeStandstill(earlier, later,
maximumAgeUs, nowUs, earliestUs)` takes two complete SDO reads of the axis (MONITORS, STATUS and
FEEDBACK; a TPDO decision substitutes for neither). Every block must be younger than `maximumAgeUs` and
acquired not before the session's latest write and `earliestUs`, and the later read must start after
the earlier one ends. Both must report `2100` bit 4 (released) set, `6041` bits 1 and 2 (switched on,
operation enabled) clear and `606C` 0, with the same `6064`. The call then clears `moveFenced()`,
`velocityNeedsStop()` and `homeNeedsStop()`. Otherwise, or while an operation is active, it returns
false and changes nothing. It sends nothing and claims no position, `faultBlocked()` and
`clearBlocked()` stay, and the caller takes the responsibility a checked stop would carry. The
[session header](../adapters/owner/LichuanAxisSession.h) holds the contract; the S2 bench `Tk` route
uses it ([hardware bench](hardware_bench.md#attended-bench-routes)). Bench, image K, 2026-12-08: after
trial 284, `Tk` (trial 285) read `2100=0015`, `6041=C050`, `606C` 0 and the same `6064` on two complete reads,
cleared the velocity needs-stop fence (`before=02 after=00`) with 18 SDO uploads and no write, and the next
velocity run (trial 286) was admitted and stopped normally without an MCU reset.

A velocity run that the application withdraws with `cancelVelocity(nowUs, DRIVE_FAULT)`, as after an
EMCY, also sets `faultBlocked()`, which `requestVelocity` refuses with the other fences. Until
2026-12-10 only a new session object, on the S2 bench an MCU restart, lifted it. Now, after the alarm
clear (`requestClearAlarm`, which stays admissible), `acknowledgeFaultCleared(earlier, later,
maximumAgeUs, nowUs, earliestUs)` lifts it on a pair judged as above that also reports ERRORS (`1001`
and `603F` 0), the `2100` alarm bit (bit 3) clear and `6041` bits 3 and 7 clear, every block acquired
after the routed fault as well. It sends nothing, never enables, moves or clears a fault, and is
refused while an operation is active or `clearBlocked()` stands. The later read's ERRORS may share a
turn with the earlier read's last reply; only the standstill blocks are ordered. Call
`acknowledgeStandstill` on the same pair for the needs-stop fence the faulted run left. The reads
cannot show a drive-internal state they do not report, such as the enable fault state after `FF05`
above the pulse ceiling (backlog S21), so resuming stays the application's decision. The S2 bench
route is `Tk<node>,<trial>,1,1` (`--acknowledge-fault`). On node 1, image M,
[10 December run 289](bench/20261210-attended/runs.zip) (`289-n1-TkfM/rx.txt`, trial 640)
recorded `TRIAL_STANDSTILL before=0a acknowledged=1 after=00 fault=1`.
The [campaign record](bench/20261210-attended/README.md) describes the preceding
clear and subsequent run. This establishes the host's decision on that specimen.

## Trial 1009 (2026-11-09)

What happened, from the [record](bench/20261109T1446Z-p3536-velocity-node1-1009/)
on image `4247e59`: the attended bench `velocity` route ran node 1 (CL86-C) under
the attended experiment scope, 6 rpm, ramps 200 ms, 12 s, HALT, ZH86 layout, from
mode 3, released and stationary (`6041=8050`, `2100=0011`). `60FF=6`, `6083=200`
and `6084=200` were acknowledged, then word 6 (next cycle `8031`/`0011`), word 7
(`8033`/`0001`) and word 15, acknowledged. The cycle after word 15, read about 4 to
50 ms after its acknowledgement, still reported `8033`/`0001` with `6064=0` and
`606C=0`. The run failed there (`OBSERVATION_SCOPE`, final enable not confirmed)
and asked for its HALT. No stop was sent: the run ended `FAILED` with
`interruption` `INVALIDATED`. A read-only route about 37 s later found node 1
running (`6041=C437`, `2100=0004`, `606C=5`, `6064` about 3600 and rising) until
the attendant opened the drive-power cutoff.

Cause, reproduced on the host by `velocity_owner`'s literal replay: three gates
in `AxisSession::requestStop` each refused that HALT. `stateRefuses` refused both
paths because a fresh report after the velocity word showed an idle drive in mode
3; `validateStop` refused the sequenced path because the report did not show low
bits 111 with 2100 running; and a HALT policy has no best-effort branch. The session
then ended the run with `INVALIDATED`, and the bench route, seeing no active run or
stop, finished the record without acting on `velocityNeedsStop`. The rules behind
the first two gates assume that a report after an acknowledged word shows its
effect. This record contradicts that assumption for word 15.

Fix: the run's own stop after its acknowledged `000F`, and the explicit record of
an uncomposed stop, as described above. The replay now sends `2B 40 60 00 0F 01 00 00`
at once after the failure; the run ends `FAILED` with its first failure, the HALT
acknowledged, `completion` `NOT_OBSERVED` and the fence kept.

The lag, as observed: in all 13 retained records in which word 15 was sent on this
firmware (12 mode 1 enables on both nodes, 2026-11-03 to 2026-11-09, and 1009 in
mode 3), the first cycle after its acknowledgement, with 6041 read about 23 to 28 ms
after it, still reported `6041=8033`. In each mode 1 enable the next cycle, about
850 to 880 ms after the acknowledgement, reported `8437`; the enable action waits
and re-reads, so it passed. In mode 3 nothing was read between about 50 ms and 37 s,
when the drive was running. So in mode 1 the drive reported operation enabled more
than 28 ms and at most about 880 ms after the acknowledgement; in mode 3 the time is
not measured. The velocity sequence accepts only the first cycle after word 15, so
on this firmware a run is expected to fail there, as 1009 did, and now ends with its
own stop. No wait is assumed by default; the explicit window below exists only for
the attended experiment that measures that time.

What is documented, measured and qualified stays separate. Documented: ZH86 p13's
order and the position-section arrows from `000F` to `010F` and `000B`. Measured, on
one specimen and one firmware: the report lag above, and that node 1 ran at about
the commanded rate after 1009's acknowledged `000F` with no stop sent. Not measured:
what `010F` or `000B` does in mode 3, during or after that lag, and whether the drive
honours a HALT sent before it reports operation enabled. Nothing here is qualified.

## Final-enable report window (backlog S17)

`VelocityOptions::enableWindowUs` and `enableSpacingUs` (both default 0) let an
attended experiment wait a bounded time for the enable report after word 15
instead of failing at the first cycle. The window is the application's bounded
wait, not a device timing. Under `MEASURED` it would claim that the report arrives
within it, so preparation admits a nonzero window there only up to
`VelocityEvidence::maximumEnableWindowUs`, the bound a reviewed measured record
states (prompt 58; `makeVelocityEvidence` fills it from the record's `window_max_us`).
Its default 0 refuses every window, and any other gate refuses one too. The rules
below are the same under both gates.

| Field | Rule |
| --- | --- |
| `enableWindowUs` | 0 keeps the one-cycle rule exactly. Otherwise at most `VELOCITY_EXPERIMENT_MAXIMUM_DURATION_US`, measured from word 15's acknowledgement |
| `enableSpacingUs` | 0 without a window; with one, 1 to `enableWindowUs`, and `enableWindowUs / enableSpacingUs` at most `VELOCITY_ENABLE_WINDOW_MAXIMUM_CYCLES` (16) |

Inside the window, a final-enable cycle that still shows word 7's report exactly
(mode 3, clean, `6041` low bits 011, `2100` released and running clear, `606C` 0,
`6064` word 7's cycle's) schedules another cycle `enableSpacingUs` later. The reference was the
admission sample until 2026-11-10: on node 2 word 7 itself moved 6064, from 8412 and from 8419 to
8424 (trials 1742 and 1762; word 6's cycles still read the admission's value), and word 15's first
cycle read 8033 at 8424 with `606C` 0, so both runs failed there and sent their own `000B`. Word 7
re-energizes the drive, which in mode 1 also returned the position report to its last commanded value
(trial 308). No bound on that pull is claimed; any change after word 7's cycle still fails. Word 7's
6064 is in the record's RESULT lines (the run's 6064 read after the second `6040` download) and, once a
window cycle passed, in `pendingFirst` (`TRIAL_VELOCITY_SAMPLE which=2`). It
does so only when that cycle becomes eligible at most `enableWindowUs` after the
acknowledgement and before stop due. Any other report fails as without a window,
with the run's own stop requested (the S16 path), and so does the last such report
the window admits ("final enable not reported within its window"). A cycle that
reports low bits 111 with `2100` released clear continues exactly as before:
running evidence, `maxPolls` and the stop at due. `needsStop`, the session fence and
the run's own stop after its acknowledged `000F` are unchanged.

Bounds: the window adds at most `enableWindowUs / enableSpacingUs` cycles. Cycle `j`
of the window is eligible no earlier than `j` spacings after the acknowledgement. The
context shape check counts them in the setup observation bound, and
`enablePending` is at most one more. The window's last cycle starts at most
`enableWindowUs` after the acknowledgement and has the first enable cycle's
budget, so preparation adds `enableWindowUs` to the setup time the duration must
cover: 27 services (35 with a mode change), plus the window, plus two command
intervals.

Record: `enablePending` counts the cycles that still showed word 7's report;
`pendingFirst` and `pendingLast` keep the first and last of them, and `enableReport`
the cycle that first reported the enable, with or without a window. Together with
word 15's acknowledgement (`commandHistory[2].completedUs`) they bracket the time to
the enable report. The bench velocity route uses a 2000 ms window with cycles
300 ms apart, the experiment's chosen budget ([hardware bench](hardware_bench.md)).

## Remaining specimen evidence

When this section was written, no retained record established mode3 startup, reverse
operation or a mode3 stop on the connected CL86-C specimens. Later runs measured a
subset from drive reports on two specimens of one firmware: the 102 attended forward
runs behind the reviewed record in the next section, starts and stops in prompt 66's
soaks, and reverse runs from -60 to -3000 rpm on both nodes (prompt 59, shaft
direction unobserved). Q03, Q11 and Q12 stay open. Trial 1009 above measured a start
that the library failed and that was stopped only by the attendant's cutoff. One related
fact is measured: on 2026-11-09 the
bench `mode3` route found node 2 released (`2100=0011`, `6041=8050`), mode 1 and
stationary at `6064=-49` on two fresh reads, wrote `6060=3` once
(`2F 60 60 00 03 00 00 00`, acknowledged), and then read `6061=3` twice with the
drive still released and at -49 ([record](bench/20261109T1125Z-r2c-mode3-node2-917/),
[report](reports/2026-11-09_bench_r2.md)). One measurement, one specimen, from a
released state, with no enable and no motion; `bench_route` replays it value for value
(`replayRouteBootR2c`). It qualifies no mode change while enabled, no startup or stop
and no other source mode, and Q11 stays open. The following conditional prompt29 experiment
can establish a narrow positive subset; it is not an automatic production run.
The bench `velocity` route runs it under the attended experiment scope above
([procedure](reports/bench_closure_18_33/velocity_homing_procedure.md)); only a
reviewed record of that run, not the run itself, could later back a `MEASURED`
gate for that firmware tuple:

1. Retain fixture/software/raw identity, actual non-enabled stationary state,
   current mode, target/ramp values, I/O state, independent cutoff and shaft
   observation provisions. An enabled position-mode specimen is not an admissible
   mode-change experiment; no release command is inferred to obtain that state.
2. Independently review one exact positive target-before-enable sequence, its
   nonzero ramps, duration/total deadline and stop word. Set literal experimental
   values and bounds from the actual fixture, rather than treating EDS defaults
   or a host timeout as drive timing evidence. Use the same public codec/service
   and owner through the prompt29 acquisition route.
3. Record every request/response and fresh state before and after mode3 and each
   of6/7/15. Observe the first motion, direction and approximate rate independently;
   test the one selected stop with independent cutoff available. Do not depend on
   the disputed stop/status interpretation for the only termination provision.
4. A failed/unknown command terminates that trial without replay. Establish a new
   externally checked session/state before another explicitly bounded trial.
   Update the record and focused regression if a firmware fact contradicts the
   candidate sequence. A positive trial qualifies neither reverse nor zero,
   all rates, both stop kinds, another specimen or a different firmware tuple.

`60FF` typed readback is `DriverGroup::VELOCITY_TARGET` and
`DriverObservation::velocityTargetRpm`. It retains the I32 bit interpretation;
general acquisition remains Q20 `UNQUALIFIED`. The earlier one-per-enable
accepted prerequisite read does not authorize continuous velocity polling.

## Measured velocity records (prompt 58)

A VELOCITY record ([Records.h](../include/MotorControlCAN/profiles/lichuan_c/Records.h)) states what
reviewed runs on one identity established: the status layout, the `60FF` rate range and direction, the
6083/6084 ramp range, the longest duration, the `2201` subdivision they ran at, the rate range of each
stop kind it admits (HALT, QUICK_STOP), the largest enable-report window and the exact `6041`/`2100` start
pairs. `makeVelocityEvidence` builds `VelocityEvidence` from it for one stop kind
(`VelocityGate::MEASURED`, start and stop qualified, the rpm maximum, and `maximumEnableWindowUs`, the
record's window bound: under MEASURED, `VelocityOptions::enableWindowUs` is admitted up to it).
A record whose rate, direction, ramp, duration, `2201`, stop or start facts are not MEASURED opens nothing
(`RecordCheckError::BASIS`).

- **Load and bind.** `ProbeMotion::loadRecord` (console `record load LINE`) decodes and validates the whole
  line into the axis's `velocity` slot and stores nothing on any refusal; `useRecord` (`record use
  velocity`) binds it to the binding, configuration, node and controller generations. Neither sends a frame.
- **Where it applies.** A record narrows the velocity prerequisites the application named with
  `setVelocityPrerequisites`. The S2 bench console's velocity arming (`B`) names them; an arming the host marked
  attended runs as named, so only an unattended arming meets a bound record there. The probe consoles
  (`SelectedAxis`) never name them: their `velocity` route is refused for that before any record is consulted.
- **What it narrows.** While bound, `requestVelocity` builds the evidence for the run's stop kind and
  `checkRecordVelocity` refuses, before `prepareVelocity`: a ramp outside the range, a duration beyond the
  longest, an axis whose `commandStepsPerMotorTurn` differs from the record's `2201` (SCALE), a written `60FF`
  of the wrong sign or outside the rpm range or the selected stop's range, a window beyond the bound, and a
  fresh start pair the record does not list. `prepareVelocity` then applies every rule of this page. A run
  admitted under a bound record refuses `requestVelocityChange` (console `velocity change`) with ActionError
  `STATE` before any TX: no record measured a rate change. An attended-experiment run keeps its own change rules.
- **Window.** A record states only the largest enable-report window. A shorter window is not refused by the
  record (format version 1 has no minimum), although the measured arrival contradicts it: in the reviewed runs
  the last poll still showing word 7's `8033`/`0001` ended 0.398 to 0.399 s after word 15's acknowledgement and
  the enable report was seen by 0.747 to 0.749 s, and runs 1009 and 1308 without a window failed one cycle after
  word 15. The forward trial check below restricts both.
- **Attended precedence.** A `VelocityGate::ATTENDED_EXPERIMENT` the caller named
  (`ProbeMotion::setVelocityPrerequisites`) runs as named, set before or after a record is bound, so the
  ranges a record does not cover stay under the attended experiment.
- **Invalidation.** A rebinding, configuration change, drive boot-up the owner observes or controller
  recovery leaves the record bound to old generations; its runs are refused until it is used again or
  dropped. A restart forgets it; nothing restores a record by itself.

The reviewed record [`lichuan_c_velocity_forward.record`](records/lichuan_c_velocity_forward.record) states
forward 6..60 rpm, 200 ms ramps, at most 12 s, the ZH86 layout, HALT at 6..30 rpm, quick stop at 6..40 rpm,
a 2 s window and the start `C050/0015` only, from 102 attended runs on both nodes. Its `2201=1000` is INFERRED
(none of those runs read `2201`). The two later reads do not qualify the earlier ranges.
Its [review note](records/lichuan_c_velocity_forward.md)
cites every run and the narrowings: quick stops at 45 to 60 rpm ended unsettled in 6 night-soak runs; HALT above
30 rpm settled only once each at 45 and 60 rpm; the `0014` latch start is excluded (S20), and so is `8050/0011`:
after an FF05 at `2201=51200` (backlog S21) nine velocity enables from exactly that report moved at word 7 and
eight raised FF05, and the start report cannot show that state. HALT from `C050/0015` itself ran once (15 rpm):
the HALT range rests on runs from `8050/0011`, a combination the box states without having measured it.

## Forward trial admission

The [December review](reports/P2.md) leaves the record closed. A v1
maximum does not establish a minimum window or support shorter runs.
For the bench product the console applies an extra restriction even
if a caller supplies a wider record. The S2 console's current `B` arming
does not supply the separate stop interval. The ordinary `control read`
also refuses the 2500/2501 group before transmission under DEC-1 because
its read effects are unqualified. Missing current CONTROL evidence
refuses admission. No motion request initiates that read.

| Input | Exact trial setting |
| --- | --- |
| Current observations under one reservation | Matching product and firmware, 2500 = 2 from `getControl`, 2201 = 1000, mode 3, C050/0015 |
| Native intent | +30 motor rpm without rounding, 200 ms each ramp, 12000000 µs duration, QUICK_STOP |
| Enable | 10000 µs word interval, 2000000 µs window, 300000 µs spacing, no experimental release |
| Run and stop | 4000000 µs run interval, 4500000 µs stop interval, exclusive deadline 20000000 µs from admission |

Use the full tested window. The last pending poll ended near 0.39 s
and the first enabled report near 0.74 s. Neither timestamp bounds
future response time. Keep the ordinary limit observations. Use a
positive response timeout. The owner copies `maximumAgeUs` to the due
stop. It must cover at least seven service budgets for one complete
cycle including position and velocity. At a 100 ms timeout that minimum
is 1,400,000 µs. A smaller cap can prevent stop admission or exclude
the feedback needed to verify standstill. Check each observation's
actual age against the cap. The 4.5 s spacing is between cycles.
The eight seconds after due must exceed 15 service budgets plus that
spacing (S19). Preparation checks this separately.

An installed caller with checked observations and a separately reviewed
record can use this sequence. All arguments remain unchanged between
checking and preparing. The trial check runs `checkRecordVelocity`
first, then checks the additional conditions including the separate
CONTROL observation. Pass null if that read failed.

```cpp
namespace L = MotorControlCAN::LICHUAN_C;
L::VelocityEvidence evidence;
auto status = L::makeVelocityEvidence(evidence, record, options.stopKind);
if (status)
    status = L::checkForwardVelocityTrial(record, evidence, request, ramps, axis,
        state, live, identity, loop, nowUs, deadlineUs, options);
if (status)
    status = L::prepareVelocity(run, live, live.target, state, identity, evidence,
        request, ramps, axis, operation, nowUs, deadlineUs, options);
```

Only service admitted work. With the common session, use the same
inputs in `LichuanAxisInputs` and call `AxisSession::prepareVelocity`
once in place of the last call above. Keep the owner running through
the due stop. Retain the velocity and stop outcomes separately.
Two released stationary cycles are required. If settlement is uncertain,
keep the fence and reconcile standstill separately. Do not retry the run.

## Changing a finite run's positive rate

`validateVelocityChange` and `prepareVelocityChange` use the existing
`VelocityContext`; `nextVelocity`/`advanceVelocity` yield and settle the one
`60FF` download. `AxisSession::requestVelocityChange` requires a complete fresh
running cycle and no pending service. The original request, prepared rate,
`stopDueUs`, deadline and stop reserve are immutable. `change` retains the new
exact request/rate, its service evidence and subsequent raw reports separately.
Only one change is retained per run; refusal sends nothing. Its explicit evidence
record is closed by default (Q25); an experiment claims no qualification.

Both initial and changed native motor rates must be positive and in the admitted scope. A reversed axis polarity can therefore use negative engineering intent while retaining the same positive wire direction.
Zero, reversal, sign changes, stale bindings, pending stops and unresolved earlier
writes refuse. A failed change requests the run's already selected stop within
the original deadline; no write is retried. This also applies when a queued,
provably unsent change loses its remaining time budget or fresh observation.
Actual binding/reference invalidation and explicit cancellation remain separate
interruptions; they do not authorize a stop on an invalid route. An acknowledged change keeps the
actual last controlword available to that stop. The raw first606C report equal
to the requested rate establishes neither convergence nor physical speed.
The observation envelope permits values up to the greater of initial/new rates
while a change settles, avoiding a false overspeed failure during an up/down step.
Ramp changes are separate Q26 experiments; no physical ramp law is inferred. Seven retained
changes between two speeds each took the whole ramp time ([speed units](speed_units.md)); that
is too few for a conversion, so a change in acceleration form is refused.

The [initial30-to60rpm experiment](reports/prompt_52_measurements.md) retained
the original timed quick stop. Its raw `6041=C437` occurred with nonzero `606C`
and running monitor state; bit10 must not be used alone as a mode3 standstill
indication. These sequential samples establish neither a physical rate nor a
change-response deadline.
