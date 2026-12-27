# Lichuan native position parameters and finite moves

Finite position starts also require same-epoch `MotionLimitOptions` containing
decoded DI assignments, wiring and effective `2101`, plus checked drive
soft-limit evidence. With `inputGuard` enabled, unknown limit wiring
blocks both directions. Retreat from a held limit requires a measured
`positiveToward` and `awayStartQualified` for this target. The sign comes
from the effective displacement relative to a qualified `ACTUAL` witness
observed at or after the latest acknowledged `000F`. A missing, assumed
or commanded witness cannot establish retreat. Active stop assignments
(functions 5 and 6) block admission even with the limit guard off.

For a `BOUND` selector the move axis must carry the qualified home
generation and both signed native bounds. A second configuration with
the same binding can have a different window. The owner checks the live
axis again through trigger handoff, including for an absolute target
without a position witness. A replacement must keep the original window.

The host absolute window remains inclusive. It checks the destination so an
inward target inside the window remains possible from outside it.

Acquire the DRIVER group in the move's current reservation before its final state read.
Absolute, relative and replacement moves use the effective `6081` motor rpm and the observed
`2201` subdivision for pulse-rate admission. A refusal leaves the move unsubmitted.
Position has no over-limit experiment option. The nominal pulse frequency and measured
scope are in the [speed units guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/speed_units.md#pulse-rate-and-pulse-limits).

The native speed, ramp and position units, their whole-rpm and ramp-time limits and the measured delivered rate are
explained in [Speed, ramp and position units](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/speed_units.md).

`LICHUAN_C::preparePositionParameters` prepares an owned numeric candidate for
the documented CL86-C/OL86-C position objects. It performs no I/O and yields no
service work; the gated absolute and relative moves below build on it. The
[native example](https://github.com/janhavelka/MotorControl-CAN/blob/main/examples/position_preview/README.md) uses the installed
C++11 core without a CLI, SDK, CAN controller or stack.

## Read the stored position target

Use `LICHUAN_C::prepareDriverRead` with `DriverGroup::POSITION_TARGET` to
inspect `607A:00` without enabling the drive or sending a controlword. Give
the single upload from `nextDriver` an exact, one-use owner review through
`SdoClient::authorizeUploadExperiment`. Deliver its completion to
`advanceDriver`, then call `getDriver` with the current target, time and age
limit. On success, `DriverObservation::positionTargetRaw` holds the signed
32-bit command-pulse value, including any value outside the documented write
range. Failure leaves the output unchanged.

A retained word can represent an absolute target or a relative displacement.
It cannot establish the current position, acceptance, arrival or which SYNC
applied a target. The standalone upload remains unqualified under Q20.
The ordinary console recognizes `driver read position-target` and refuses
it before transmission. The separate one-read permission during enable
does not authorize this command.

In the reviewed Q28 experiment, retain the successful target-only RPDO2
map and use `rpdo inspect 2 trial=R` with that trial's release and standstill
record. The registered session must still hold the map. SYNC must be disarmed
and idle. Supply fresh Pre-operational or Operational heartbeat evidence.
An Operational heartbeat must follow the map readback. Each request authorizes
one upload. Read `native_signed` in command pulses and release the inspection
operation before continuing. A boot-up invalidates the trial.

## Numeric contract

| Candidate | Source and checked limits |
| --- | --- |
| `targetNative` | `607A`: I32 (EDS), -1,000,000 through +1,000,000 command pulses (EN86/ZH86 PDF p11, OP86 p9). The EDS gives types and defaults, no limits |
| `settings.positionSpeedRpm` | `6081`: U32, 0 through 3000 rpm (p11). EN86/ZH86 p17 name it profile velocity, and the EDS posmode speed; the unit rests on p11 |
| `settings.rampUpTimeMs` | `6083`: U32, 0 through 2000 ms |
| `settings.rampDownTimeMs` | `6084`: U32, 0 through 2000 ms |

The function reuses `preparePosition` for exact units, coordinate origins,
rounding, error allowances, endpoint limits and reference validation. It keeps
the complete `PreparedTarget`, `AxisConfig` and requested `DriverSettings`, plus
explicit model and preparation time. Inputs are borrowed during the call only;
rejection leaves output unchanged, including when output overlaps an input.
Binary32 native output and wrapped intent are outside this interface. Existing
explicit approximate-radian conversion remains available under its checked
error allowance; no implicit approximation is added.

The native object range applies to both requested and effective encoded values.
For a relative request that value is a displacement, not the resulting endpoint.
For example, base 900,000 plus displacement 200,000 gives `targetNative=200000`
and `target.endpointNative=1100000`. This is valid arithmetic if the separately
supplied axis limits allow the endpoint; the `607A` table does not establish an
absolute travel limit for relative moves. A request just beyond the encoded
limit rejects even if its rounding policy would bring the integer back inside.
Approximate requests conservatively require the entire existing error interval
to remain inside that range.

ACTUAL, COMMANDED and QUEUED bases are tested as common host arithmetic with
explicit matching witnesses and axis policy. None is a supported Lichuan
relative execution basis by default: the relative move below needs separate
evidence of the drive's own base, which one specimen has supplied for `ACTUAL`. Current preparation time is used to recheck a
supplied witness without renewing its observation time or age limit. A zero
native target without a witness says nothing about displacement or standstill;
a zero relative displacement is also only arithmetic. Numeric zero speed and
ramp times follow the source table but do not qualify their trajectory effects.

## Speed and acceleration in user units

A move's speed in any unit the axis scales support goes through `prepareVelocityTarget`, as
the move itself prepares it; `6081` receives the whole rpm. A ramp-up given as an
acceleration goes through `LICHUAN_C::prepareAccelerationRamp` with `RampUse::MOVE_START`.
It prepares the speed from the move's own request and axis and refuses the acceleration form
unless that whole rpm is inside `MOVE_RAMP_LAW_MINIMUM_RPM..MOVE_RAMP_LAW_MAXIMUM_RPM` (2..300).
It then converts with `prepareRampTime` ([axis contract](axis_contract.md)) and admits only
rounded times inside `MOVE_RAMP_LAW_MINIMUM_MS..MOVE_RAMP_LAW_MAXIMUM_MS` (100..1000 ms): a
box inside the bounding box of the measured points. Write the result's `time.effectiveMs` to
`MoveProfile::rampUpTimeMs` and its `source` to `MoveProfile::rampSource`; `rampDownTimeMs`
stays native milliseconds. `prepareMoveAbsolute`, `prepareMoveRelative` and `prepareMoveAngle`
accept that source only for this start: `MOVE_START`, the current binding and configuration
epoch, the move's effective speed and its time in `rampUpTimeMs`; anything else is refused
with `MoveError::RAMP_SOURCE` before any work, and the frozen profile keeps it. A move whose
`6083` came from an acceleration is never replaced: `validateMoveReplacement` and
`prepareMoveReplacement` refuse it with `MoveError::RAMP_CHANGE` before any frame, because a
measured change takes the whole ramp time and the kept ramp would silently give another
acceleration; a replacement request takes native milliseconds only (`RAMP_SOURCE`). Moves
with native milliseconds are replaced as before. The move preparation, the identity policy and
a bound record (`checkRecordMove`) then check the profile exactly as a native one, so a unit
request widens no limit. For
example, with a 5 mm lead 25 mm/s is 300 rpm, and 250 mm/s^2 (50 turns/s^2, 3000 rpm/s) is
100 ms.

Basis, MEASURED on drive reports of both CL86-C specimens, one firmware, identity
`measuredIdentity()` ([ramp analysis](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261127-p60-ramp-analysis/README.md)): a move from rest
reaches its commanded speed in the `6083` time (348 runs in both directions, 143 forward and
205 reverse, 2..300 rpm and three reverse runs at 600 rpm, `6083` 100..1000 ms and one run at
2000 ms). In 191 runs with unequal values `6083` set it, not `6084`. A move too short to reach
its speed ran as a triangle at the same acceleration, with its peak below the commanded speed
(2026-12-15, node 2, image V, runs 700 and 702 of the
[attended campaign](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261210-attended/README.md)): 1000 counts at 120 rpm with
`6083`/`6084` 1000 ms peaked near 85 rpm after 0.71 s, and 500 counts at 60 rpm with
2000/500 ms peaked near 38 rpm after 1.26 s; every `6064` poll lay within 1.1 to 1.5 counts
RMS of that law. In the second move the end deceleration followed `6084` (about 120 rpm/s), not
`6083`; that is one run, so `6084` stays native. Native milliseconds
only, and why:
`6084` (deceleration is unresolved: three HALT runs, and arrivals bracketed only by polls about
1 s apart); replacements (`prepareMoveReplacement`, `RampUse::MOVE_REPLACEMENT`; changes were
measured on seven velocity-mode runs only); moves above 300 rpm (three position runs at 600 rpm;
velocity-mode evidence is not position-mode evidence) and `6083` above 1000 ms (one run). The reported count rate, 0.99201 x floor(rpm x `2201` / 60), and a
ramp about 1 % longer than written are observations, never compensated
([speed units](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/speed_units.md)). The console forms are
`move ... speed VALUE RATE FRAME accel VALUE ACCEL FRAME configured` and
`accel VALUE ACCEL FRAME` ([CLI contract](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/cli_contract.md)).

## Snapshots and operation admission

This snapshot is requested intent, not a verified settings cache. A later move
must recheck its current route, binding/configuration/reference generations,
firmware and operation prerequisites. Existing `validatePreparedTarget` checks
the common target against actual current configuration/reference; a stored
snapshot is not a replacement for those live facts. Contradictory observations,
settings changes, reboot and coordinate invalidation revoke dependent prepared
targets under the existing axis/owner contracts.

An explicit settings call advances the configuration epoch at its first
possible download, so a target prepared before it cannot be submitted afterward.
A move's own parameter writes do not move the epoch; see the move section below.

## Finite absolute move (gated)

`prepareMoveAbsolute`, `nextMove`, `beginMoveObservation`, `noteMoveTransmission`,
`noteMoveWithdrawal` and `advanceMove` in the same header run one finite
absolute move through the sole owner. The concrete `MoveContext` is the result.
Common intent and outcome names are in `MotorControlCAN/MoveOperation.h`.
`prepareMoveAbsolute` refuses relative intent; the relative move further down
uses the same calls.

**The move is gated.** No source establishes which report shows that this
trigger was accepted, or that a completion report is new. `MoveEvidence`
therefore carries the caller's reviewed measurement, and its default
`MoveGate::CLOSED` returns `UNSUPPORTED` before anything else is checked.

**One specimen run, 2026-11-03.** With node 1's measured evidence from
[packet 19](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/handoff_19_33/packet_19.md) (acceptance `6041` mask and value
`0x1000`, completion `2100` mask and value `0x0001`, `AFTER_ABSENCE`), the bench
`move` route ran this lifecycle once through `AxisSession::requestMove` on node 2,
unattended: 0 to 250 pulses at 2 rpm, `SUCCEEDED` with completion observed and its
own `000F` rearm acknowledged, the same bits as node 1. Completion was reported at
`6064=251`, and the next read gave 250; whether the drive overshot and returned or
the counter dithers inside the in-place window is not established. No shaft was
observed, and node 2's scale is not measured. That is one specimen and one firmware,
not a qualification ([unattended report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-03_unattended_bench.md)).

**Later runs, 2026-11-04,** judged from drive reports with no shaft observed
([report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-04_bench.md)). The same 0 to 250 at 2 rpm on node 2,
through the application-local `position` route rather than this lifecycle,
completed at exactly 250 and held it for 8 s, so the 251 did not recur; a one-pulse
overshoot is still possible. This lifecycle then ran with a planned quick stop
twice at 30 rpm (250 to 2250 on node 2, 404 to 2404 on node 1): each move ended
interrupted and fenced, its stop with its own result. It refused one plan before
any write, because the deadline did not cover every scheduled service at its
budgets. The relative move below succeeded (trial 411). `606C` reads rpm on this
configuration.

**Later runs, 2026-11-05,** node 1, drive reports only
([report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-05_motion_and_stress.md)). This lifecycle succeeded
at 10 rpm from 0 to 1000 with 200 ms ramps, completing at exactly 1000 (705), and
at 60 rpm from 1000 to -1000 with 1000 ms ramps, where completion was reported at
-999 and a read 40 s later gave -1000 (706, 707). The relative lifecycle succeeded
with +3000 at 120 rpm, completing at exactly 2000 (708). Across the retained moves,
library and `position` route, completion was reported 0 or 1 pulse from the target
(121 and 706: 1; 211, 411, 705 and 708: 0); the in-place window's size is not
measured. Everything else for these lifecycles
is fake-owner evidence.

### Admission, before any write

| Input | Required |
| --- | --- |
| Reservation and current target | The actual live reservation on CL86-C or OL86-C, equal to the current route, binding, configuration and node epochs |
| Predecessor | The actual latest acknowledged `6040:00` under that reservation, exactly `000F`. A move never writes `000F` to make one. After a trigger, a stop or an uncertain word there is none |
| State read | Complete fresh SDO STATUS and MONITORS after that `000F`: mode 1, `6041` low bits 111, `2100` with no running, alarm, released, soft-limit or undocumented bit. Fresh flags cannot show an enable, since the specimens read 111 at power-up, so the `000F` history is the enable evidence (D-01, prompt 30) |
| Identity | A current identity read on the same route and node epoch ([identity policy](drive_actions.md)). Its product fields `1000`, `1018:01`, `1018:02` and `2000` must equal the evidence: another product or boot is `UNSUPPORTED`. Firmware fields `1009`, `100A`, `1018:03` and `2001` that differ admit the move, and `MoveContext::identity` keeps it flagged firmware unqualified with both tuples. A replacement compares its record with the original's observed identity the same way |
| Evidence | `MEASURED`, a nonzero record identity, the reservation's model, two signals with a nonzero mask and a value inside it, and a completion rule. The acceptance report must be absent in the state read |
| Target | Unwrapped absolute intent. `607A` must fit -1,000,000..1,000,000 pulses both as requested and as quantized |
| Speed | Prepared once with `prepareVelocityTarget` and refused unless it comes out integer motor turns per minute, because `6081` is rpm. 1 load turn/min at 3,200 increments per turn and gear 5 is 267 under the default `COMMAND_INCREMENTS` per `SECOND`: inside `0..3000` and wrong, so it is refused. Requested and quantized values must be in 1..3000 rpm |
| Ramps | `6083` and `6084` in 1..2000 ms. Zero is a documentary value with no qualified meaning (Q11) |
| Witness | Optional. A supplied one must be idle, stationary, `ACTUAL`, fresh and observed at or after the predecessor `000F` completed, and then fixes the displacement, which must not be zero (R-08). Without one the displacement stays `UNKNOWN`; an absolute zero is an ordinary target, and nothing manufactures a no-op success |
| Deadline | Explicit none, or an immutable cutoff with room for the required exchanges at twice the configured response timeout per exchange. |
| Refused forms | Immediate update (`003F`), relative or wrapped intent, `MEASURED_U8` or `MEASURED_U16` widths |

Preparation validates everything, then constructs the context in place.
`validateMoveAbsolute` reports the same refusal with nothing written, so an
owner operation can be started only once admission is known to pass.

### Phases and wire order

| Phase | Frames, node 1 | Note |
| --- | --- | --- |
| `PARAMETERS` | `23 7A 60 00 ..`, `23 81 60 00 ..`, `23 83 60 00 ..`, `23 84 60 00 ..` | EN86/ZH86 p11-12, OP86 p9-10 order (OP86 under a CL57-C/OL57-C running header, C18). `REUSE_STORED` skips each of `6081`, `6083`, `6084` that a fresh, unretired MOTION_PARAMETERS read shows already equal |
| `TRIGGER` | `2B 40 60 00 1F 00 00 00` | `000F` to `001F`, held until the move is terminal (DEC-8) |
| `WAITING`, `OBSERVING` | Uploads of `2100`, `2101`, `2102`, `6041`, `6061`, `6064`, `606C` | One cycle per interval, each beginning after the trigger's acknowledgement |
| `REARM` | `2B 40 60 00 0F 00 00 00` | Only after an observed completion, as its own visible step |

No `6060` or `6061` write, enable word, fault clear or stop is ever emitted. Each
download takes `noteMoveTransmission` after owner admission and before any owner
turn could carry it. A parameter or trigger notice is the move's actual
admission, so it first rechecks what preparation checked: `validatePreparedTarget`
against the caller's current `AxisConfig` and witness, a witness still idle and
stationary, and the admission state read within `maximumAgeUs`. A later
`configureAxis`, origin change, `invalidateAxisReference` or replaced, moving or
aged witness therefore refuses the next write, and the download must be
cancelled unsent; the rearm takes no recheck. The owner hands the frame over
only at a later turn. `AxisSession::preflight`, called from the application's
`Transport::beforeTransmit`, reruns the same recheck at that handover, and a
refusal there closes the download provably unsent (`PREFLIGHT_REJECTED`). Both
uses call one nonmutating function, `validateMoveAdmission(context, axis,
reference, nowUs)`, with the same status and detail; mutation stays in
`noteMoveTransmission`.
Without that hook the recheck holds at admission only. For a parameter download the call
then runs `retireMotionParameters` on every retained context; if one refuses,
the download must be cancelled unsent too. The configuration epoch does not
move, so the move's own target stays valid while a later settings call needs a
fresh read. Any explicit settings call, or a device counter zero, does move it,
and the move then refuses every call but its own ending. A target with no
witness survives a `POSITION` loss, as `validatePreparedTarget` defines.

Observations run in a borrowed `ReadContext`, never inside the move context, so
the application can keep the last complete cycle for a stop. Each cycle must
report mode 1, low bits 111, and clear alarm, release and undocumented monitor
bits. A change ends the move with `OBSERVATION_SCOPE`. Either drive soft-limit
bit ends it with `SOFT_LIMIT`. The result retains the raw cycle in both cases.
On a moving-to-stationary transition, an effective connected input identifies an
early stop only when the qualified completion rule is still unmet. A completed
move retains any simultaneously effective inputs in its last sample.

### Acceptance and completion

Both are the caller's measured `MoveSignal`s: present when `(word & mask) ==
value`, from `6041` or `2100`. The library supplies no default mask; EN86 bit 12,
bit 15 and `2100` bit 0 are documentary candidates only. Acceptance counts in
the first post-trigger cycle that reports it. Completion counts only after
acceptance, and only when new under the evidence's rule:

| Rule | Completion counts in |
| --- | --- |
| `AFTER_ABSENCE` | A cycle after an earlier post-trigger cycle reported completion absent. A move shorter than one cycle never completes and ends at its deadline |
| `AFTER_ACCEPTANCE` | Any cycle after the cycle that first reported acceptance. Only valid if the measurement showed that acceptance withdraws an earlier completion |

A successful SDO, an old completion, a completion before acceptance, or a cycle
consumed at or after the cutoff never finishes a move. Completion is a
controller report: no position, standstill or torque is claimed. The rearm's
result never erases it, and a rejected or lost `000F` is never resent.

### Interruption, uncertainty and later motion

`now >= deadlineUs` expires at processing time, even when a reply was received
earlier (G-13). Cancel, an application-routed drive fault, a reboot or rebinding,
and a stop request all end the move; work in flight settles first and its
terminal is kept as evidence. Nothing is resumed or replayed, and a local cancel
is not a motor stop. A trigger that may have reached the drive leaves the move
`uncertain` until a completion is observed.

`AxisSession` closes a move download the owner has not yet handed to the
controller when the move is withdrawn, so a queued parameter or trigger never
leaves after a cancel, fault or stop request, even a refused one. Work that may
have left is never cancelled; it settles. When the owner closes the work of a
withdrawn reservation as `CANCELLED`, the session records `INVALIDATED` first,
so the move does not report a cancel it never made.

`AxisSession` integrates it with one member, one request, one service branch and
one advance. Its two observation reads alternate, so `moveObservation()` holds
the last complete cycle. A stop request ends the move first. From the held `001F`
with such a cycle after it, the stop is sequenced (`predecessorWord` `001F`,
`predecessorDocumented` false, no `000F` preamble); otherwise it takes the
best-effort `000B`. After a trigger whose reply was lost the route stays
unresolved, so only that best-effort stop can follow, and its reply never
qualifies. After any trigger that may have reached the drive without an observed
completion, including one the drive answered with an abort, `AxisSession` refuses
new moves, velocity runs and homing (`moveFenced()`), whatever later idle report or
explicit `000F` arrives, until a checked stop prepared after that move's start
(SUCCEEDED, completion OBSERVED) or the application's own fresh standstill report
(`acknowledgeStandstill`: running clear and `606C` 0, read after the latest write)
lifts it (2026-11-17). An unconfirmed best-effort `000B` does not. A read reused under `REUSE_STORED` must be one the session retires on
every move write, named with `retainSettings`; any other is refused. After a
notice, `nextMove` never offers the same download again, and a partial setup
reports `setup` as `UNKNOWN` with `setupHistory` saying which writes were
acknowledged.

### Evidence packet 19 must supply before the gate can open

All of it per specimen and firmware, with raw traffic and independent shaft
observation:

1. The raw identity values above, read with the width policy the fixture needs.
2. Which word, mask and value report that this trigger was accepted; that it is
   absent at an idle `000F` before the trigger and after the `000F` rearm; when it
   appears after the `001F` acknowledgement; whether it holds while bit 4 stays set.
3. Which word, mask and value report completion; its value at an idle `000F`;
   whether it clears on acceptance or only while moving, including a move shorter
   than one observation cycle and a target equal to the current position.
4. That mode stays 1, low bits stay 111, and `2100` alarm, released, soft-limit and
   undocumented bits stay clear through a move, so the scope check is not a false
   failure.
5. That `607A`, `6081`, `6083` and `6084` written at an idle `000F` cause no motion
   before the edge, and that the shaft moves the commanded direction and distance
   for one native target.
6. What the `001F` to `000F` rearm does after completion: any change in position,
   acceptance or completion.
7. The DEC-8 stop rows from `001F` belong to packet 16.

## Wrapped-angle moves

`prepareMoveAngle` / `validateMoveAngle` compose `preparePosition` with the
existing finite position lifecycle. `AxisSession::requestMoveAngle` uses the same
owner, reservation, `nextMove` / `advanceMove`, stop and uncertainty path as
`requestMove`. The resolved endpoint is written to `607A` and triggered by
`001F`, so no relative `005F` wire-base claim is needed.

Supply `position.wrapped=true`, `relative=false`, an angular unit, a MOTOR or
LOAD frame, path, half-turn tie, rounding and error allowance. Supply the
mechanical origin, command increments per motor turn and, for LOAD, gear ratio.
The fresh multi-turn witness must be ACTUAL, idle, stationary, age-bounded and
observed after the actual latest acknowledged `000F`. Explicitly admit that
host basis with `axis.supportedRelativeBases = 1`; its default zero refuses.
Neither encoder lines nor `2201`'s EDS default establishes a command scale.

| Path | Selection |
| --- | --- |
| `POSITIVE` | Increasing physical orientation, with command polarity applied |
| `NEGATIVE` | Decreasing physical orientation, with command polarity applied |
| `SHORTEST` | The shorter displacement; exact half turns use `REJECT`, `POSITIVE` or `NEGATIVE` tie policy |

The selected turn must satisfy requested and quantized limits. A limit failure
does not choose another turn. The absolute native endpoint must also fit the
86C `607A` interval, even when a small wrapped displacement would fit. For an
illustrative 51200 increments/turn, the interval is only about +/-19.5 turns.
`BINARY32` common targets cannot enter this I32 move path. A request that rounds
to zero displacement rejects without work; it establishes no standstill.

`context.parameters.target` retains the original requested angle and policies,
exact endpoint, selected multi-turn reference and quantization allowance/error.
`context.displacementNative` is effective endpoint minus that witness. Exact
path/turn selection is recoverable from this evidence; there is no duplicate
turn counter. For explicitly approximated nonzero radians,
`nativeDirectionPositive` preserves the resolved native sign, which differs
from physical positive direction under polarity -1 and is meaningless at zero.

The caller retains the typed `DRIVER` observation, including raw `2200`
`directionRaw`, `2201` `subdivisionRaw` and its configuration-generation
provenance, as the baseline for the axis interpretation. The documented `2200`
choices do not establish shaft direction. If either raw value changes, withdraw
coordinates with `invalidateAxisReference(..., COORDINATES)` even when the host
`commandPolarity` value was not changed; rebuild the measured relation before
another angle. No automatic read or detection is implied. Binding, mode, scale
and reference changes must similarly invalidate their dependent epoch/evidence.

`validateMoveAdmission` rechecks the frozen target, original reference, state
age and processing cutoff before parameter/trigger admission and again at
controller handoff. `now >= deadlineUs` is expired. Own move parameter writes
retire retained `MOTION_PARAMETERS` observations through
`retireMotionParameters`, without advancing the configuration epoch and making
their own target stale. They never run through `prepareDriverSettings`.

See [angle_preview](https://github.com/janhavelka/MotorControl-CAN/blob/main/examples/angle_preview/README.md) for an offline caller
that displays effective target and exact error before admission. N5 3600/turn
at 1:1 and abstract independent-scale servo vectors exercise common production
arithmetic in C1; they add no installed driver. Physical angle qualification and
unestablished specimen scales remain separate evidence gates.

## Finite relative move (gated twice)

`prepareMoveRelative` and `validateMoveRelative` run a relative move through the
same `nextMove`, `beginMoveObservation`, `noteMoveTransmission`,
`noteMoveWithdrawal` and `advanceMove`, on the same `MoveContext`. There is no
second engine: the phases, gates, observation rules, rearm and uncertainty above
all apply. The differences:

| Item | Relative move |
| --- | --- |
| `607A` | The quantized displacement, -1,000,000..1,000,000 pulses requested and quantized. Both endpoints must fit the axis's native and soft limits; the `607A` table bounds the displacement only |
| Trigger | `000F` to `005F` (EN86/ZH86 p12, OP86 p10: 15 to 95, bit 6 relative), held until terminal. `007F` immediate update is `UNSUPPORTED` |
| Witness | Required, of the request's basis: known, idle, stationary, within any configured age cap, and observed at or after the predecessor `000F` completed, so a witness from before an earlier move or enable is refused |
| Displacement | Always `KNOWN`; zero, including a request that quantizes to zero, is `ZERO_DISPLACEMENT` before any write (R-08) |
| Snapshot | `parameters.target` keeps the request, the displacement and its exact quantization error, the host endpoint and the exact witness snapshot with its epochs |

**The drive's base is a second gate.** The manuals give the relative trigger
but not what the drive adds the displacement to. `MoveEvidence::relativeBase`
names the caller's measurement of that base on the exact firmware:

| Request basis | `relativeBase` needed | Otherwise |
| --- | --- | --- |
| `ACTUAL` | `ACTUAL` | `UNSUPPORTED`, `RELATIVE_BASIS` |
| `COMMANDED` | `COMMANDED` | `UNSUPPORTED`, `RELATIVE_BASIS` |
| `QUEUED` | None exists | Always `UNSUPPORTED`, `RELATIVE_BASIS`: a queued base needs an edge in a running curve, and this lifecycle starts a move only from an idle drive. The manuals document bit 5 = 0 as updating the parameters after the current curve completes (EN86/ZH86 p12, OP86 p10), but give no capacity, acknowledgement or base for it |

The default is `UNMEASURED`, so a relative request is refused unless the caller
names a measured base. **Node 1 measured `ACTUAL` on 2026-11-04** (trial 409):
after a halted move left it at 104 with target 600, `005F` with +200 ended at
304. With that record, `requestMoveRelative` +100 under `ACTUAL` then
`SUCCEEDED` at 404, its computed endpoint, with its own rearm (trial 411), on
2026-11-05 +3000 at 120 rpm `SUCCEEDED` at 2000 (trial 708), and on 2026-11-09
-100 `SUCCEEDED` at -100 (trial 825). **Node 2 measured `ACTUAL` on 2026-11-09**
(trials 828 to 830, record 830), and +200 under that record `SUCCEEDED` at 200
(trial 1110); see the evidence below. Two specimens, one firmware, judged from
drive reports with no shaft angle measured ([report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-04_bench.md),
[packet 21](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/handoff_19_33/packet_21.md), [packet 8](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/bench_closure_18_33/packet_8.md)). The axis's
`supportedRelativeBases` is a separate host-arithmetic policy and is still checked.

Two bases stay apart in the context. `parameters.target.retainedReference` is
the host arithmetic reference; `evidence.relativeBase` is the drive's measured
base. `parameters.target.endpointNative` is only the host's expected endpoint:
the drive reaches it only if its base equals the witness at the edge. A
completion report never establishes it, nothing writes it back into a witness,
and after a reference change `validatePreparedTarget` refuses the frozen target.
Revalidation is explicit, with a new witness, and starts a new move.

`AxisSession::requestMoveRelative` takes the same path as `requestMove`. Both
borrow the axis configuration and witness until the move is terminal, for the
admission rechecks and their `preflight` repeat. A refused recheck ends the move
`INVALIDATED`, and `AxisSession::moveRefusal` keeps its reason: a changed, aged
or invalidated target or witness, a moving witness, or an aged admission read.
Each call is one explicit edge: identical values twice are
two moves with two witnesses, and nothing retries a trigger, a parameter or a
rearm. After a trigger that may have reached the drive without an observed
completion, new moves stay fenced as for an absolute move, until a checked stop or
`acknowledgeStandstill`.

**Drive faults.** One owner turn receives before it transmits, so an EMCY
received in a turn does not by itself stop a download queued before it from
leaving in that same turn. The application keeps a per-node EMCY baseline and
passes its unhandled-fault fact as `preflight`'s `driveFault`; that node's
queued parameter, trigger or rearm download is then refused unsent and the move
ends `DRIVE_FAULT`. A frame already handed over settles as evidence, with its
possible effect kept. A move or enable withdrawn for a drive fault sets
`AxisSession::faultBlocked()`: across release, close and open, every later
move, relative move, enable and counter zero is refused (`STATE`); a stop and an
alarm clear stay admissible, and a clear's success does not lift it. Resuming
motion is an explicit application decision: `acknowledgeFaultCleared` lifts the
fence on two fresh reads, taken after the fault, that report it gone and the
drive released at rest ([fault reference](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/fault_reference_actions.md)), or a new
session object starts without it. A fault reported only after the move has already
ended withdraws nothing and sets no fence; the next move's fresh admission read
must then show the drive's state.

### Evidence a relative base needs

Per specimen and firmware, with raw traffic and an independent shaft
observation, beside the absolute items above:

1. Whether `000F` to `005F` moves the shaft by the written displacement from
   its actual position, from the last commanded endpoint, or otherwise. The two
   differ only when actual and commanded positions differ, for example after a
   halted move or a stall, so the trial needs such a start.
2. That the absolute acceptance and completion signals behave the same after
   `005F`, or the record must carry measured ones for it.
3. What `005F` does with a zero `607A`, which the library never sends.

The manuals document none of the three (documented: the trigger only). What has
been measured, as drive reports on one firmware identity and without a shaft
observation, is below; none of it is a qualification.

For node 1, items 1 and 2 are answered: the base is the actual position, and
acceptance (`6041` bit 12 from the first cycle) and completion (`2100` bit 0
absent while running, then present) behave as after `001F`. A negative
displacement behaves the same: -100 from 0 read acceptance in cycle 1 and
completion in cycle 2 at -100 (trial 825, 2026-11-09).

For node 2, items 1 and 2 were answered on 2026-11-09 by the same procedure, from
a start where the actual and commanded positions differ. A position move to 600
was halted (828); the read before the next write found `6064` 104, and `000F`
did not resume the halted target (829: 104 before it and in eight cycles after
it). `005F` with +200 from there then ended at 304 (830). The actual position
plus the displacement is 304; the last commanded target plus the displacement
would be 800. So node 2's base is also `ACTUAL`, recorded as record 830. Under
that record node 2's first production relative move, +200 from 0, read
acceptance in cycle 1 (`6041=5037`) and completion in cycle 2 (`2100=0001`,
`6041=9437`) at exactly 200 (trial 1110). For 828 to 830 the attendant could
not confirm the motion or position; 1110 ran unattended.

Open on both nodes: item 3; any other firmware; a start offset by a stall rather
than a halt; and the physical displacement, whose scale and direction need an
independent angle measurement. `move_relative_test.cpp` tests 31 and 33 replay
825, 828 to 830 and 1110 value for value through the real owner and `AxisSession`.

## Measured position records (prompt 58)

A POSITION record ([Records.h](../include/MotorControlCAN/profiles/lichuan_c/Records.h)) states, for one
move kind (absolute or relative) on one identity, the acceptance and completion signals and rule, the
relative base, and the measured ranges: 6081 rate in motor rpm, each of 6083 and 6084 in ms, and the largest
travel in 607A increments. `makeMoveEvidence` builds the `MoveEvidence` above from it (`MoveGate::MEASURED`,
the record id from its CRC), so the application no longer assembles the signals and base by hand.

- **Load and bind.** `ProbeMotion::loadRecord` (console `record load LINE`) decodes and validates the whole
  line into the axis's `absolute` or `relative` slot and stores nothing on any refusal; `useRecord`
  (`record use relative`) binds it to the binding, configuration, node and controller generations. Neither
  sends a frame or moves.
- **Where it applies.** A record narrows the move prerequisites the application named with
  `setMovePrerequisites`. The S2 bench console's arming (`Y`) names them, so there a bound record narrows the
  console's `move`, `moveby` and `moveto`. The probe consoles (`SelectedAxis`) never name them: their move
  routes are refused for that before any record is consulted, so a position record changes nothing there.
- **What it narrows.** While bound, `requestMove` (`moveby`, `moveto`; a wrapped-angle move uses the
  absolute slot) builds the evidence from the record, and `checkRecordMove` refuses, before the move's
  preparation: another move kind or relative basis, other signals or rule, a ramp outside the record's range,
  a written 6081 outside its rpm range (the same `prepareVelocityTarget` conversion the move uses), and a
  travel beyond its bound (the relative displacement, or the absolute endpoint minus a known witness; an
  absolute move without one is refused). `RecordCheckError` is the refusal's detail. The move's own
  preparation then applies every rule of this page, so a record never widens a library limit. A move
  admitted under a bound record refuses `requestMoveReplacement` (console `move speed`, `move ramps`,
  `move retarget`) with ActionError `STATE` before any TX: no record measured a change.
- **Attended precedence.** Moves have no attended gate: a bound record replaces the evidence the application
  set with `setMovePrerequisites` for its slot, and an unbound slot keeps that evidence unchanged.
- **Invalidation.** A rebinding, configuration change, drive boot-up the owner observes or controller recovery
  leaves the record bound to old generations; its moves are refused until it is used again or dropped. A
  restart forgets it; nothing restores a record by itself.

The reviewed record [`lichuan_c_position_relative.record`](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/records/lichuan_c_position_relative.record) covers
relative moves with base `ACTUAL`, 6..300 rpm, ramps 100..1000 ms and at most 38200 counts, acceptance
`6041` `0x1000`, completion `2100` `0x0001`, `AFTER_ABSENCE`, from 217 completed library moves on both nodes.
Its [review note](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/records/lichuan_c_position_relative.md) cites every move and says what was narrowed. Its ranges are native:
6081 in rpm and the travel in 607A increments, measured while `2201` was 1000 (INFERRED: no move of the
record read `2201`). The physical travel of one increment follows the drive's `2201`, which the record does not
state, so the same counts at another subdivision are another physical distance. The ranges are a box, and the
combinations inside it that never ran stay as stated, unmeasured: 38200 counts ran once (trial 3141, at
300 rpm), and at 6 rpm the longest move was 1000 counts. The format has no minimum travel. No absolute record
exists: only three absolute library moves completed.

## Estimating a move deadline

`estimateMoveDeadline` uses the magnitude of the quantized native displacement.
Relative moves supply that displacement directly. An absolute target requires
a complete same-axis position reading in the command coordinate system.
A reported `6064` alone does not establish that relation across enable.
At a declared number of command increments per turn and a nonzero motor speed,
travel time is displacement divided by increments per turn and turns per second.
The estimate adds the two specified ramp durations, multiplies by the configured
percent, rounds up once to a whole microsecond, then adds the margin. The
calculation retains fractional travel time even for large rational scales.
Zero displacement still includes ramps and margin.
The estimate is host policy. Ramp-down time at the requested speed remains an
inference for this use. A missing input or arithmetic overflow returns a named
refusal. Supply an explicit duration or no deadline to use native units without
an estimate. [Ramp measurements](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261127-p60-ramp-analysis/README.md)

## Replacing an active absolute set-point

Prompt52 adds `prepareStoredPositionQualification`, `validateMoveReplacement`
and `prepareMoveReplacement`. They retain per-field acknowledged setup evidence,
the original operation and original deadline. `MoveRelation` links the original
and replacement and identifies which observer was superseded; it does not prove
physical interruption. `AxisSession::requestMoveReplacement` owns the clean
between-service handoff, retaining both contexts in fixed storage. A stop request
wins even if that stop is subsequently refused.

`MoveReplacementRequest` names changed target/speed/ramp fields and an explicit
BARE, FALLING_EDGE, IMMEDIATE or BUFFERED mode. Gates are closed by default.
Experimental replacement preserves raw observations without claiming qualified
completion or automatically rearming. Immediate/buffered paths first clear bit4,
observe fresh absence of the original acceptance bit, then issue003F/001F.
The old latched bit12 cannot accept the new target. At most one replacement is
outstanding; acknowledgements do not establish a set-point queue or consumption.

The initial typed scope requires four acknowledged WRITE_ALL setup fields and
an absolute original. A changed endpoint extends it in the same direction and
requires an independently recorded command/feedback relation tied to binding
and reference generation. Relative, wrapped, reversed and shortened targets stay
refused. This restriction is narrower than an eventual measured ahead-target
capability. Any replacement can leave original motion possible even if its own
trigger never leaves; its retained uncertainty and stop obligation survive.

The [initial prompt52 measurements](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/prompt_52_measurements.md) show why
these fields need separate gates: bare parameter/target acknowledgements did
not observably change the current curve, while a new immediate/deferred edge
did. A fresh bit12 transition was retained after the falling edge. This remains
one specimen's controller evidence; the production gate is not automatically
opened by the bench trial.
