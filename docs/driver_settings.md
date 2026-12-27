# Lichuan native driver settings

The installed `MotorControlCAN::LICHUAN_C` API in
`MotorControlCAN/profiles/lichuan_c/DriverSettings.h` implements ten finite
typed driver **read** groups. The same `DriverContext` and lifecycle also serve
four [I/O groups](io_settings.md) through checked `getIo` and five
[control/tuning groups](tuning.md) through `getControl/getTuning`.
[Prompt 20](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/prompt_20.md) is complete in software and archived (2026-12-08).
Explicit position parameters and the 2202 selector have typed writes. Prompt 59 added
the volatile `2201` subdivision write (below) and prompt 57 the `6060` mode request
(`prepareModeSelect`). `2200` and `607D` keep the gates listed under Setting decisions.
See [the settings review](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/prompt_21.md#follow-up-review) for the correction to the
earlier blanket write blocker. No generic integer-write substitute is provided.

## Frozen row ownership and read coverage

Every row below is documented, implemented and host tested as a raw read, with
hardware qualification **false**. The canonical [ledger](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reference/lichuan_objects.md)
retains exact EDS lines, PDF pages, model scope and separate whole-object/write
coverage. All ten plans include fields outside DEC-1. The two action word
uploads are API-only. The ordinary console refuses the other groups
under Q20 before transmission. Use a reviewed acquisition on an
established channel. An enable prerequisite grants no standalone read access.

| Group / object | Native observation | Original evidence | Write gate |
| --- | --- | --- | --- |
| DRIVER `2200:00` | U16 `directionRaw` | EDS 1274–1282; EN86/ZH86 p18 | No typed write, see Setting decisions. Q04: labels do not establish physical positive direction/CAN effect. |
| DRIVER `2201:00` | U16 `subdivisionRaw` | EDS 1283–1291; EN86/ZH86 p11/p18 | Q04: default 0 and 0–65535 versus 400–51200 conflict; scale/activation unknown. |
| SOFT_LIMITS `2202:00` | U16 `softLimitSelectorRaw` | EDS 1292–1300; EN86/ZH86 p18 | Typed write of codes 0 and 1 below. Q05: default 10 stays raw; homing and enforcement unqualified. |
| SOFT_LIMITS `607D:00` | EDS U8, raw `softLimitEntries` with `softLimitEntriesWidth` | EDS 1918–1926; two-byte 0 measured on both specimens, see `CountWidths` in [reads](reads.md) | RO count, never a setter or discovery bound. |
| SOFT_LIMITS `607D:01/:02` | I32 `minimumNative/maximumNative` | EDS 1927–1942; EN86 p16/p17, ZH86 p17 | Q05: coordinate basis, operating range, activation and enforcement unresolved. |
| MOTION_PARAMETERS `6081:00` | U32 `positionSpeedRpm` | EDS 1943–1951; EN86/ZH86 p11/p17 | Explicit native 0..3000 rpm settings implemented under the reserved position-mode contract below; no speed-zero stop claim. |
| MOTION_PARAMETERS `6083:00` | U32 `rampUpTimeMs` | EDS 1952–1960; EN86/ZH86 p11/p13 | Explicit native 0..2000 ms settings implemented under the contract below; physical zero behavior remains unqualified. |
| MOTION_PARAMETERS `6084:00` | U32 `rampDownTimeMs` | EDS 1961–1969; EN86/ZH86 p11/p13 | Same guarded setting path; milliseconds are not an acceleration rate or stop guarantee. |
| ALARM_RESET `2301:00` | U16 `alarmResetRaw` | EDS 1319-1327 and EN86 p18. ZH86 p18 omits it. | Raw action code only. No fault, rearm or release evidence. |
| POSITION_CLEAR `2302:00` | U16 `positionClearRaw` | EDS 1328-1336 and both manuals pp15,18 | Raw action code only. No edge, counter, origin or home evidence. |
| HALT_OPTION `605D:00` | I16 `haltOptionRaw` | EDS 1850-1858, EN86 p16 and ZH86 p17 | Reviewed read only. Q12 option behavior and Q20 effects remain unknown. |
| POSITION_TARGET `607A:00` | I32 `positionTargetRaw` in command pulses | EDS 1894–1902, EN86/ZH86 p11 | Requires an exact one-use upload review. The stored word establishes neither the coordinate mode nor the actual position. |
| VELOCITY_TARGET `60FF:00` | I32 `velocityTargetRpm` | EDS 2060, EN86/ZH86 pp. 13, 17 | The signed EDS view preserves the bits. The U32 procedure conflicts with the I32 dictionary. Reverse operation requires separate evidence. |
| HOMING `607C`, `6098`, `6099:00–02`, `609A` | I32 offset, method byte, raw count and width, two U32 speeds in rpm and U32 ramp time in ms | EDS 1903, 1970–2020, EN86/ZH86 pp. 13–17 | See the homing sequence below. Reading the settings cannot establish a home reference. |
| PERSISTENCE `2300:00` | U16 `persistenceRaw` | EDS 1310–1318, EN86/ZH86 p18 | See the separate upload and command restrictions below. |

Use [`prepareModeSelect`](drive_actions.md) for a standalone mode request.
The [velocity sequence](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/velocity.md)
can also write `6060:00=3` from released standstill when the change from
the observed source mode is separately qualified. It checks `6061:00`
before staging velocity parameters. The EDS marks `6060:00` write-only.
Neither path uploads it. Q10 and Q11 still apply.

Current/holding rows `2502..2507`
remain **solely in prompt 22**, alongside loop/motor-rating prerequisites. Their
source units are peak mA, percentages and ms; source RW is distinct from the
reviewed software read-only restriction. No inferred 0–100 percentage range or
base-versus-maximum relationship is introduced here.

## Ordinary lifecycle

For `DriverGroup::ALARM_RESET` and `DriverGroup::POSITION_CLEAR`, use one
`prepareDriverRead` per object. Review the exact `nextDriver` transfer with
`authorizeUploadExperiment` before admission even on a confirmed channel.
Pass the owner's completion to `advanceDriver`, then check `getDriver` and
the returned group before using the field. Wrong width, abort and timeout
leave the getter output unchanged. The full unsigned word is preserved.
The [offline example](https://github.com/janhavelka/MotorControl-CAN/blob/main/examples/driver_settings_preview/README.md) supplies
synthetic replies. Q20 remains open. Do not poll, include in an ordinary
console read or infer that a previous write succeeded.

For `DriverGroup::HALT_OPTION`, call `prepareDriverRead` separately. The one
`nextDriver` upload needs an exact one-use owner review even on a confirmed
channel. Pass its retained completion to `advanceDriver`. Only a successful
`getDriver` publishes `haltOptionRaw` for that group. A wrong width, abort,
timeout or expired observation leaves the getter output unchanged. The EDS
default 1 cannot establish the selected ramp. Never poll, write, add it to
an enable sequence or delay a stop for this read. The ordinary console
recognizes `driver read halt-option` and refuses it before TX under Q20.

`DriverGroup::PERSISTENCE` adds a separate one-field `2300:00` read owned by
prompt 39. `getDriver` publishes its exact U16 in `persistenceRaw`; all values,
including 0, 1, 2 and unknown codes, remain raw. The EDS lines 1310–1318 and
EN86/ZH86 PDF page 18 agree on the U16 wire shape. Q20 stays open: this upload
requires an exact one-use owner review even on a confirmed route and is outside
the DEC-1 accepted list. Readback does not prove a completed save or factory
restore, trigger rearm, restart behavior or persistence across a power cycle.
The read lifecycle performs no write.

`prepareDriverRead` copies the selected `DriverGroup` into a caller-owned
`DriverContext`; `nextDriver` yields one owned upload, and `advanceDriver`
consumes the actual owner's retained matching `SdoCompletion`. Inspect
`context.read.state/outcome/status/evidence/uncertain` for terminal history.
The wrappers reuse the [existing read lifecycle](reads.md), including unsigned
abort evidence, immutable deadline, local termination and invalidation precedence.
Repeated `nextDriver` calls do not authorize repeated admission or retry.

`getDriver` requires successful completion of the whole group, the actual current
binding/configuration/node epochs and supplied monotonic time. The maximum
age is inclusive. Zero disables the age check. The getter publishes one
`DriverObservation` atomically. Wrong kind,
incomplete/stale evidence or invalidation leaves output unchanged. The group
selects meaningful fields; `fieldCount`, per-field provenance and `window` expose
acquisition age/skew. This is not an atomic device snapshot. Time zero is valid.

Unknown selectors, count values and numeric extremes remain raw observations.
Subdivision zero is not a denominator; selector 10 is not converted to true;
reversed limits are not a valid write candidate. Reads of `607D` use only the
three reviewed subentries, regardless of the returned count. A native limit
cannot be assigned motor/load coordinates without independent scale evidence.
Generic velocity and acceleration types retain their separate dimensions.

The [compiled offline caller](https://github.com/janhavelka/MotorControl-CAN/blob/main/examples/driver_settings_preview/README.md)
shows this lifecycle without CLI, controller or SDK. The registered
`test/driver_settings_test.cpp` exercises all 21 driver fields through the SDO
client with synthetic replies and checks partial failures. Isolated installed and
exported consumers use the same public API without ledger, Python, vendor PDFs,
catalogue strings or CANopenNode. The `driver read` commands and the aliases
`velocity read` and `home read` enforce the same Q20 policy.

## Explicit position-parameter settings

`MotorControlCAN/profiles/lichuan_c/Settings.h` implements `DriverSettings`,
`DriverSettingsContext` and `prepareDriverSettings`. The entire candidate and
actual retained prerequisites are checked before yielding any work:

- An explicit caller-established CL86-C or OL86-C model; opaque profile IDs and
  raw `2000` values do not establish that model or firmware qualification.
- A continuous live `AxisReservation` issued by the sole application owner
  before acquisition. The owner excludes other control, mode, target, RPDO and
  settings work, and revokes it on contradictory observations or lifecycle loss.
  Pass the actual live reservation on every call, not a stale retained copy.
- Actual matching acknowledged `6040:00=0x000F` U16 download evidence, followed
  by fresh checked STATUS/MONITORS and native parameter reads on the same epochs.
  Require mode 1, status low bits 7, and monitor running/alarm/disabled bits clear.
  Only these independently agreed source bits are used; no full dialect is guessed.
- Complete native bounds: 6081 0..3000 rpm, 6083/6084 0..2000 ms, service budgets, inclusive evidence age and
  a new nonwrapping configuration generation. No SDK or hidden clock is involved.

EN86/ZH86 PDF p11 give native ranges; p12 separates these parameter writes
from a later controlword bit-4 trigger. Missing retained-control plumbing was a
software gap, not proof that all writes lacked manufacturer support. This API
never emits `6040`, `6060`, a target/trigger, enabling preamble, save or reset.
Zero is accepted as a documented register value. Speed zero is not a stop
command; ramp zero promises no instantaneous acceleration or trajectory.
Candidates default to invalid values until all fields are explicitly selected.

`positionSpeedRpm` is a native rpm register value. A common rate reaches it only
through `prepareVelocityTarget` with `MOTOR_TURNS` and `MINUTE`. A
`COMMAND_INCREMENTS` value may fall inside 0..3000 and still be wrong, and nothing
here can detect that, so this call does not claim to.

The state read must have ended cleanly: a failed or uncertain read is refused even
when its STATUS and MONITORS blocks completed, as a stop refuses it. Those blocks
stay readable as history. A settings call is never urgent, so the cost is one fresh
read rather than an admission from a window with a known service problem.

Use overloaded `nextDriver` and `advanceDriver` with the current live reservation
and actual binding. The sequence writes only changed fields in fixed source
order, awaiting each matching acknowledgement before the next field. It retains
`confirmed`, exact `requested` values, acknowledgement times and the last raw
terminal/abort. Partial failure is not rollback. A no-change candidate succeeds
from fresh prior evidence with no TX or generation change.

After queue admission and application preflight, call `noteDriverTransmission`
**before** `SdoClient::nextTx` or another possible controller handoff. It advances
the actual application/axis binding configuration generation exactly once;
old snapshots and prepared targets then fail their ordinary epoch checks. It
must not alias context/reservation storage. Retire separately admitted work before
local cancel/deadline/invalidation. Cancellation is not motor stop. Unknown
write or unqualified read effects remain retained and never replay automatically.

An explicit settings call advances configuration confidence this way. A move's
own `607A`, `6081`, `6083` and `6084` downloads do not: they are phases of that
move, do not pass through these calls and cannot invalidate its prepared target.
They do make a retained `MOTION_PARAMETERS` observation untrustworthy, because a
later no-change candidate would otherwise succeed with no TX while the drive
holds the move's value. So the move owner calls
`retireMotionParameters(retained, current, work)`, once per retained context and
per own download, after queue admission and preflight and before any possible
transmission. This includes a finished settings context's `readback`. Do not
transmit if it refuses. After that, `getDriver` and `prepareDriverSettings` refuse
the context until a fresh read replaces it; its raw values stay as history. A
copy the owner did not pass is unreachable, so keep one retained context per
axis. The position lifecycle calls it before admitted parameter work may transmit;
velocity setup does the same for `60FF`, `6083` and `6084`. `60FF` now retires the
snapshot conservatively, and either mode's shared ramp writes retire the other
mode's retained parameters. This does not advance the configuration generation
or prove that the write happened. `607A` alone changes no field in this group.
Homing rows use their declared widths by default. An explicit
`CountWidths::MEASURED_U16` request changes only `6099:00` for a fixture
with the measured two-byte reply. Prompt 36
adds the [conditional home lifecycle](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/homing.md) and raw `DriverGroup::HOMING`
readback; `607C` write order, units, sign and final-coordinate effect remain
exact-firmware evidence gates. These operation writes retire retained motion
parameters, without routing through a general driver-settings setter.

The exclusive transaction alone may finish its copied old-epoch downloads.
After releasing all old results, the application explicitly calls
`SdoClient::advanceConfiguration` to update the **idle, healthy same route** to
the new configuration epoch. It cannot reopen quarantine, change identifiers,
rebind a node or renew any timestamp. Cache observers and PDO qualification are
withdrawn without inventing a reboot. Readback then uses the actual new epoch.
Every returned native word must match the full candidate before `getDriver`
publishes a current typed result. Wrong kind, incomplete/failing/mismatched,
stale or revoked work leaves getter output unchanged.

The real fake-controller caller in `test/settings_write_test.cpp` issues and
revokes reservations around the existing SDO owner, acquires prerequisites,
checks literal downloads, releases results, advances the configuration epoch
and consumes matched readback. It also tests partial effects, uncertainty,
late acknowledgement/deadline distinctions and old prepared-target rejection.
This is native software evidence, not an installed enable/motion capability.
`test/settings_owner_test.cpp` runs the same calls through the real `CanBusOwner`
and `SdoClient` against a scripted dictionary holding the values the two specimens
reported. Its answers are scripted, so it establishes the library's behavior only.

A finished transaction keeps its frozen `AxisReservation`. Every `prepare*` settings
call therefore takes the actual current `ReadTarget` beside the reservation, and
refuses with `ReadError::TARGET`, before publishing anything, when the two differ. A
token left from a finished transaction or a lost reply cannot report an unchanged
candidate as success against a drive that may hold another value. Construct a new
value holding the same owner facts and the current target, take fresh evidence and
prepare again. A plan prepared while current still goes stale when the generation
moves: `nextDriver`, `noteDriverTransmission` and `getDriver` refuse it, so read a
result through `getDriver`, not `state`.

## The 2202 selector

The reserved selector, bounds and stopped-state observations must remain
within the inclusive age cap through download handoff. Expiry before TX
refuses the write. A pending reply and readback keep their overall deadline.

Motion preparation uses `getSoftLimitState` with a current `SOFT_LIMITS` read
and a current monitor acquisition. Selector 0 establishes `KNOWN_DISABLED`
when no drive soft-limit bits are set. Selector 1 is `UNKNOWN` by default.
`BOUND` requires a qualified, idle and stationary ACTUAL home reference
observed by the time the application started its acknowledged selector write.
The write must start under its reservation and finish before its deadline.
The requested count and both signed endpoints must match the confirmed
readback. The installed host window and current `607D` endpoints must agree
with that readback. On each start the separate
`SOFT_LIMITS` and monitor reads must still meet the age limit. The earlier
write and its matched readback establish who armed the selector in that
configuration epoch. The `607D` coordinate domain (Q05) and qualified home
remain open evidence gates.
Unknown, stale and changed-epoch evidence refuses starts. Homing requires
`KNOWN_DISABLED`. A successful typed settings write alone cannot open a gate.

`prepareSoftLimitSettings` writes this one selector. The other group fields are
retained and compared at readback, so a write that disturbs `607D` fails rather than
succeeding. It never emits `6040`, `6060`, a target, a save or a reset, and needs no
position-mode evidence.

No source gives a state for this object, so all of these prerequisites are project
policy: a live reservation at the current target, an explicit model, a clean STATUS
and MONITORS read under that reservation, and a fresh complete prior read holding a
documented code. `2100` must report no running or alarm bit and no undocumented bit
7..15. Bit 4 is deliberately unused, because both specimens report it clear with no
enable in any retained record; that observation is raw, not an enabled claim.

`AFTER_HOMING` is refused while `2100` reports homing complete, even when the stored
code is already 1. p18's "effective after homing" defers the effect, and once homing
is reported nothing defers it, so it would be immediate and unqualified. It also
needs observed `607D:01` strictly below `607D:02`, which is project policy too: no
source orders them. Disarming needs neither, so reversed limits can still be turned off.

A matching readback proves the stored code and nothing else. The call reports no
coordinate sign, activation time or protection. It advances the configuration
generation like any explicit setting, so prepared targets and earlier evidence go stale.

## The 2201 subdivision (prompt 59)

`prepareSubdivisionSettings` writes `2201` alone; `2200` is part of the same
`DRIVER` read group, read back and compared, and never written. The candidate must
lie in `SUBDIVISION_MINIMUM`..`SUBDIVISION_MAXIMUM` (400..51200), the range both
manual claims admit (EN86/ZH86 p11 says 0..65535, p18 400..51200); 0..399 and
51201..65535 stay untested. The state rule is project policy and stricter than
`2202`'s: a clean STATUS and MONITORS read with no running, alarm or undocumented
`2100` bit, and `2100` reporting the drive released, so the command scale never
changes under torque. No save is sent.

A matching readback proves the stored word only. [9 December runs 032 and 064](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261209-attended/README.md)
measured about 100 turns for +100,000 pulses on each CL86-C at `2201=1000`.
This extends the 3 November observation on node 1. It leaves the activation
point and scale after other changes open under [Q04](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/device_conflicts.md).
The call advances the
configuration generation like every explicit setting, so prepared targets go stale,
and retained positions are in the old scale. Prompt 59's grid uses five values
inside the overlap (1000, 4000, 10000, 25600, 51200), not a range sweep.

## Setting decisions

`Settled` means a typed write exists for that domain. It does not mean the effect is
physically established. Pages are PDF pages. No value below is hardware-qualified.

| Object | Decision | Evidence | What closes the rest |
| --- | --- | --- | --- |
| `2200` | **Gate kept, no write.** A domain is not enough: effect is needed too | EN86/ZH86 p18 say only `0 Pulse Sign`, `1 Pulse /Sign`, and neither says what the codes do under CAN; EDS `[2200]` U16 RW default 0; both specimens 0 | The same native target at each code, a finite move, independent shaft observation and raw `6064`, plus a power cycle for activation. Motion, so packet 19 or later. A flip with no motion shows only that the code is accepted, so it closes nothing |
| `2201` | **Settled, 400..51200** (prompt 59, 2026-11-13), only while released, volatile, no save. Measured volatile: node 2 written to 51200 without a save read 1000 after a power cycle (2026-11-13, trial 6048) | p11 0..65535 versus p18 400..51200; EDS default 0; both specimens 1000 | Activation and scale: at the baseline and one other in-range value, raw `6064`, `607A`, `607D` after the write, and measured displacement for one fixed native target. The ratio gives the scale; a power cycle between them gives activation. Prompt 59's five-point grid, not a sweep |
| `2202` | **Settled, codes 0 and 1**, from a documented prior code. Code 1 needs `607D:01` below `607D:02` (project policy) and no homing report | EN86/ZH86 p18 `0 noneffective`, `1 effective after homing`; EDS default 10 undocumented, both specimens 0. On 2026-11-04 both specimens accepted codes 1 and 0, each written and read back (trials 604 to 607, [report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-04_bench.md)) | Enforcement, which that readback does not show. See the note below: no test closes this until `607D` has a domain |
| `607D:01/:02` | **Gate kept, no write.** No admissible domain | EDS and EN86 p16/p17, ZH86 p17 give I32 and a name only; both specimens signed extremes. `607A` and `607C` ranges are not its range | **A manufacturer range or coordinate basis.** See the note below. `2100` bits need homing first, so no no-motion test can show the frame |
| `6060` | **Written by prompt 57's `prepareModeSelect`, not by this group.** Codes 1, 3, 6 share U8 and I8 encoding; 0 is undefined | p11, p13; EDS `[6060]` WO U8 versus manual RW I8; both specimens display 0 with `6041` low bits 7, the documentary pattern for `6040=15` | Packet 15's isolated `6060:00=1` with fresh mode, status, monitor, error and feedback evidence and independent shaft observation. Enabling in mode 3 or 6 and changing mode while enabled are separate gates (Q03, Q11, Q21). ZH86 p13 says the motor starts at the end of `6,7,15` in mode 3, with `60FF` reading 120 on both specimens, so code 3 is not a no-motion test |

`2202` and `607D` cannot close each other. `2202` enforcement needs a completed homing
and one finite move toward a limit under independent travel protection, recording
`2100` bits 5 and 6, `6064` at the boundary and the reaction. That move needs a finite
`607D`, `607D` has no typed write, and the only observation that could give it a domain
is that same move. So this needs a manufacturer range or coordinate basis first; no bench
sequence inside the current gates can supply it.

Current/holding remains solely prompt 22. No request writes a native setting merely
because an EDS flag is RW. The position-parameter physical path needs acknowledged
`6040=000F`, which is an enable. Packet 15's gated enable has since run on both
specimens (trials 108, 118, 206, 210, 405, 704 and 712), and the position parameters
were then written by the bench `position` route (110 to 113 on 2026-11-03, where 110
was refused and 112 is its rearm; 211, 406, 709 and 713) and by the library moves in
the [position guide](position_parameters.md). Trial 709 wrote `6081`, `6083` and
`6084` for a 300 rpm move with 500 ms ramps. All of this is judged from drive reports
on one firmware; none of it qualifies a parameter's effect.
