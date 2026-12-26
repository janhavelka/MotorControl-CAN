# Axis coordinates and reference evidence

## Choosing a motion deadline

The application supplies a finite absolute cutoff in the owner's monotonic microseconds or explicitly selects
`MoveOptions::noDeadline` or `HomeOptions::noDeadline` with a zero cutoff. Handovers and replies always have
finite bounds. Stop, invalidation, service failure and exhaustion of step or request identities can still
end the operation. A replacement inherits the original selection. A bounded replacement must fit the
remaining service budget at the binding's configured timeout.

A console move without a deadline clause uses the prepared native displacement, declared command increments per
revolution, nonzero native rpm, and both ramps. An absolute command also requires current position from a complete
report in the same coordinate basis. The estimate applies the binding's factor and margin to travel and ramps.
The ramp interpretation for deceleration remains inferred under Q11. If an input is missing, choose
`deadline MS` or `deadline none` explicitly. See the [CLI contract](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/cli_contract.md) and [owner guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/can_owner.md).

[Axis.h](../include/MotorControlCAN/Axis.h) implements pure host configuration,
coordinate conversion and target preparation. These functions acquire no time,
perform no device I/O, and establish neither motion permission nor completion.
The caller owns configuration, qualified evidence, time and serialization.
[Units](units_status.md) owns reusable arithmetic; [architecture](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/architecture.md)
and the [owner contract](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/can_owner.md) own integration boundaries.

Machine code uses the installed [AxisSession.h](../include/MotorControlCAN/AxisSession.h)
for typed operations on a selected logical axis. It passes the same exact
`MoveRequest` and `FiniteVelocityRequest` to every profile. Firmware supplies
one profile context per axis and services its owner on the application clock.
The [profile contract](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/profile_contract.md#common-axis-operations)
lists the supported entry points, result lifetimes and native evidence.

Wrapped intent can enter the [finite angle API](position_parameters.md#wrapped-angle-moves)
through `prepareMoveAngle`. Pure `preparePosition` remains the single owner of
path, tie, origin, exact conversion and quantization. Exact wrapped endpoints
retain integer precision above `2^53`; nonzero radians are explicitly approximate.
`PreparedTarget::nativeDirectionPositive` records the selected native sign for
wrapped requests, including approximate radians; it is meaningless at zero.

## Identity, scales and origins

`Binding.logicalAxisId` is independent of protocol, bus, profile, address,
channel and subaxis. Common validation requires the documented nonzero identity
and generation fields, without imposing a CANopen node range. Protocol owners
subsequently validate their routes. The offline example uses address 500 and
subaxis 256 as abstract common-contract inputs.

`AxisConfig.units` retains independent command increments per motor turn,
feedback counts per selected encoder basis, motor/load gearing, optional full
steps and configured linear travel. Encoder identity and polarity are explicit.
Missing optional scale is unknown evidence, represented by `0/1` with `UNKNOWN`
provenance. It is legal until a conversion needs it; malformed supplied facts
fail validation. A servo needs no full-step or subdivision geometry. `ASSUMED`
scales are usable caller assumptions, without becoming qualified device facts.

| Frame | Coordinate interpretation |
| --- | --- |
| `NATIVE` | Position: only `STEPS`, meaning command increments; no host origin or polarity adjustment. Rates use the native-rate dimension defined below |
| `MOTOR` | Angles refer to motor turns and need no load gear; millimetres are invalid |
| `LOAD` | Angles refer to load turns; linear travel consumes explicit millimetres per load turn |

Command increments, full steps and feedback counts retain their own explicit
scale/basis semantics in mechanical frames. Non-native command increments follow
command polarity; selected encoder counts follow encoder polarity and basis.

Absolute mechanical targets add the host `originNative`. Absolute encoder-count
targets instead require the independent `encoderOriginNative`: knowing the
mechanical origin does not establish the selected encoder's zero. Relative
displacements consume neither origin. `setAxisOrigin` selects `MECHANICAL` or
`ENCODER`, requires stationary idle native-coordinate evidence, preserves the
other zero, clears soft limits and advances configuration/reference epochs. It
changes no drive counter. Encoder-origin establishment also requires a selected
encoder scale and source identity.

## Checked preparation and quantization

`preparePosition` validates the complete candidate before publishing output.
Ordinary absolute targets retain all turns. Relative and wrapped requests always
require the chosen `ACTUAL`, `COMMANDED` or `QUEUED` reference, admitted by the
configuration's `supportedRelativeBases` policy; an unavailable basis never falls
back to another. Absolute unwrapped requests may omit a witness with
`ReferencePolicy::OPTIONAL`. `REQUIRED` explicitly demands one. A supplied witness
is validated even when it was optional; the basis policy governs displacement
from a witness, so it does not restrict an absolute unwrapped request.

Exact arithmetic uses `Rational` and mixed `NativeQuantity` storage. The latter
retains an integral part and signed proper fraction, avoiding a large
`origin * denominator` product. The Units conversion, addition and quantization
functions check fixed-storage overflow. Exact integers beyond `2^53` remain
distinct because integer conversion does not pass through binary floating point.

Absolute targets add origin before quantization. Relative targets quantize the
displacement before adding the selected integer basis. Both the requested exact
endpoint and effective endpoint must satisfy inclusive native and soft limits;
rounding cannot rescue an out-of-bounds request. Limits constrain absolute
coordinates, so a negative displacement is legal when its endpoint is in range.

A supplied witness must be inside the native limits but may be outside the soft
limits, so an overrun can recover. With a fresh native-known witness, a move from
outside the soft limits is admitted when its requested and effective endpoints
are inside them, which can only be travel toward the permitted range. Zero
displacement, outward travel and an endpoint still outside reject with `LIMIT`,
including a path that crosses the whole range. An unusable witness rejects first:
recovery never relaxes reference validity. A witness outside the native limits
rejects with `LIMIT`, even for an absolute request whose endpoint would pass with
no witness at all.

`INTEGER` produces a checked signed `int64_t`. Selected rounding is exact,
nearest with ties to even, toward zero, floor or ceiling. The caller supplies a
nonnegative exact native-unit error allowance; `quantization` preserves the exact
signed error. `BINARY32` uses nearest-even conversion with an exact error check
and upward absolute error bound. Its active output is `effectiveFloat`;
`endpointFloat` is display data and cannot replace retained exact evidence.
Profiles later check their own wire width and permissions.

Nonzero radians require explicit approximation and a positive finite allowance.
The approximation assumes IEEE round-to-nearest without changing the floating
environment. Outward intervals cover conversion, origin/basis arithmetic and
quantization; a midpoint cannot settle a boundary decision. The interval must
fit the configured allowances and binary64's exact-integer range `[-2^53, 2^53]`.
An interval crossing a limit or rounding boundary rejects. Exact zero radians
uses exact arithmetic after the selected scale requirements are validated.

Wrapped orientation is an absolute motor/load angle with a fresh selected-basis
reference, admitted by the basis policy, and a known mechanical origin. `POSITIVE`, `NEGATIVE` and `SHORTEST`
select physical direction before command polarity. An exact request for the
current orientation must preserve the native reference. For example, with
1000 increments per turn, zero origin and positive polarity, 433/1000 turns
at 33554433 increments means zero displacement. Binary32 would round the
endpoint to 33554432. `preparePosition` returns `AxisError::AMBIGUOUS` and
leaves the output unchanged even with a two-increment allowance. The integer
target stays at 33554433. Exact half-turn ties reject unless explicitly
directed positive or negative. Approximation must resolve the direction; a boundary-crossing interval
rejects. Selected paths fail at limits instead of choosing another turn, and
quantization cannot reverse the selected direction. These are pure target
primitives; the [finite angle lifecycle](position_parameters.md#wrapped-angle-moves)
adds the Lichuan profile's preparation, execution and evidence gates.

## Reference lifetime and configuration changes

An `AxisReference` carries the complete matching binding, configuration and
reference epochs, chosen basis, qualified command-coordinate relation and
original observation time. Microseconds belong to one monotonic application
domain, `0..INT64_MAX`, without wrapping. Future observations reject. A nonzero
`maximumAgeUs` is an inclusive maximum age; zero disables expiry while future
checks remain active. Only a new qualified position observation advances
`observedUs`. Unrelated status observations cannot renew position evidence.

`configureAxis` validates current and candidate configuration plus idle stationary
evidence before advancing epochs. The candidate must retain the current binding,
epochs and origin fields; route rebinding belongs to the owner. Position-scale,
polarity, encoder identity/basis or position-format changes clear origins and
soft limits. Unchanged position interpretation can return retained evidence with
updated epochs and its original observation time and age policy. New or changed
soft limits additionally require a known native-position relation. Rate format,
basis and time do not affect position interpretation: changing them keeps this
evidence, but still advances the configuration epoch and so retires prepared work.

`validatePreparedTarget` rechecks frozen binding/configuration and any consumed
reference before admission. Admission time cannot precede that witness's supplied
preparation/current time. Replacing its observation, basis, native position,
provenance or age policy requires preparation again. Advancing `nowUs` performs
freshness checking and does not renew `observedUs`. Reference age is application
policy, separate from later post-trigger completion evidence.

| Explicit loss | Invalidation and retained dependencies |
| --- | --- |
| `POSITION` | Uncertain movement or release revokes the position witness and advances its epoch; origins and soft limits remain. Reference-free absolute targets retain their valid configuration. |
| `COORDINATES` | Reboot, rebinding, changed dialect/mapping/scale or device counter clear revokes the witness, both origins and soft limits, and advances configuration too. All earlier prepared targets become stale. |

The application selects the loss justified by actual evidence; no event is
inferred automatically. Normal fallible functions leave all outputs unchanged.
`invalidateAxisReference` is the explicit exception: exhaustion still clears
the supplied witness and latches `exhausted`, returning an error. Generations
never wrap or reuse zero. Once exhausted, retire the binding and old work before
constructing fresh provenance; clearing the latch is not recovery. Configuration
and origin changes otherwise reject exhausted generations atomically.

## Signed velocity and the native-rate destination

The Lichuan profile consumes an established absolute command window from
`AxisConfig::softLimitsKnown`, `softMinimum` and `softMaximum`. An application
can explicitly enable the [velocity travel guard](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/velocity.md#admission-and-source-boundary)
with a qualified same-coordinate ACTUAL witness. Host limits and unknown
drive-side `607D` coordinates remain separate. The live console's
`axis config set soft-limits MIN MAX` takes integer command increments and
requires the ordinary idle axis and stationary witness. Changing that window
advances the configuration epoch and requires fresh drive evidence before motion.

`prepareVelocityTarget` consumes exact signed velocity, including zero, and
quantizes it once into the configured destination: `nativeRateBasis` units per
`nativeVelocityTime`. Select the basis from reviewed evidence for the target object.

| `nativeRateBasis` | One native rate unit | `NATIVE` frame source | Scales for mechanical sources |
| --- | --- | --- | --- |
| `COMMAND_INCREMENTS` (default) | One command increment per time | `STEPS` | `commandStepsPerMotorTurn` unless the source is `STEPS` |
| `MOTOR_TURNS` | One motor-shaft turn per time, so `MINUTE` is rpm | `TURNS`, meaning motor turns | `STEPS` needs `commandStepsPerMotorTurn` and no gear; other sources need only their own scales |

The `NATIVE` frame is that exact dimension, with the configured time and no scale
or polarity adjustment. `MOTOR` and `LOAD` sources convert to it and follow command
polarity. A position request's `NATIVE` frame still means command increments.

With 3200 command increments per motor turn and gear 5, one load turn/minute is
5 under `MOTOR_TURNS`/`MINUTE` and 16000 under `COMMAND_INCREMENTS`/`MINUTE`.
3200 steps/minute is 1 rpm at any gear. A native rpm object takes the first form: a
copied `1/1` command scale would misconvert `STEPS` sources.

`PreparedVelocityTarget` freezes the destination as `rateBasis` and `rateTime`.
Allowance, `quantization` and `absoluteErrorBound` are in those units. Before
writing `effectiveNative` to a native object, check them against the unit of that
object: an rpm object needs `MOTOR_TURNS` and `MINUTE`. Do not convert a prepared
rate afterward, which would quantize twice.

No position origin, witness or position limits are consumed. Integer output is
wide signed arithmetic, including values beyond ESS's 16-bit RPM fields. Binary32
uses the same explicit quantization policy. A profile later checks its wire width;
zero here is arithmetic and does not issue a stop. Dimensional acceleration and
millisecond ramp parameters remain separate quantities; `prepareRampTime` below is the
one checked conversion between them.

## Acceleration and ramp time

`AccelerationRequest` carries an exact positive magnitude (`value`), an `AccelerationUnit`
with two time denominators (rpm/s is `TURNS`, `MINUTE`, `SECOND`), a frame, the
configuration epoch, its own `Rounding` for the millisecond result and
`maximumAccelerationError`, an inclusive allowance in the request's own unit. The frame
rules are those of `VelocityRequest`: `NATIVE` is the native-rate dimension with
`velocityTime` equal to `nativeVelocityTime`; `MOTOR` and `LOAD` convert with the axis
scales. Direction belongs to the speed or position request; the magnitude has no sign.
Radians need pi and are refused.

`prepareRampTime(request, speed, axis, minimumMs, maximumMs, output)` computes
T [ms] = 1000 x |`speed.effectiveNative`| / a, with a converted into native-rate units per
second. For a motor-rpm axis that is T = rpm x 1000 / (60 x a [motor turns/s^2]). The speed is
the whole value already prepared by `prepareVelocityTarget` under the same binding, rate basis
and time, not the original request. The arithmetic is exact `Rational` with cancelled checked
products and no floating point. The result holds `exactMs`, the rounded `effectiveMs`, the
millisecond `quantization` (effective minus exact), `effectiveAcceleration` (|speed| over
`effectiveMs`, in the request's unit) and `accelerationError` (effective minus requested).
Refused, never clamped, with outputs unchanged: a stale request or speed, a zero, negative or
malformed acceleration, a binary32 or zero speed, an invalid range (`minimumMs` must be at
least 1), radians, storage overflow, an EXACT fraction, a rounded time outside
`minimumMs..maximumMs` (`LIMIT`) and an acceleration error above the allowance
(`QUANTIZATION_ERROR`), in that order: an exact time too large for fixed storage reports
`ARITHMETIC_OVERFLOW` before it could be found outside the range. The millisecond rounding has no allowance of its own: its error is
below 1 ms, and the allowance applies to the acceleration.

The function claims no drive law: it is the time of a change between rest and the prepared
speed, and a profile states where its native ramp object means that time and which range
applies. With a 5 mm lead at 600 rpm, 500 mm/s^2 is 100 ms; 300 mm/s^2 is 500/3 ms, NEAREST
167 ms with an effective 50000/167 mm/s^2 (error -100/167); 10 mm/s^2 is 5000 ms and outside
a 1..2000 ms range. The Lichuan profile gates it in `LICHUAN_C::prepareAccelerationRamp`
([position guide](position_parameters.md), [velocity guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/velocity.md)).

Names follow MotorControl-RS: `acceleration` and `deceleration` are physical magnitudes in an
`AccelerationUnit` (RS `docs/axis_contract.md` "Velocity, ramps and effort",
`VelocityOperation.h` `VelocityRequest`). The common layer uses one `AccelerationRequest` type
for either; the Lichuan native fields keep `rampUpTimeMs` and `rampDownTimeMs`, and RS's ESS
words `accelerationTime`/`decelerationTime` are not common names.

## An offline example

The [compiled offline preview](https://github.com/janhavelka/MotorControl-CAN/blob/main/examples/units_preview/README.md) supplies
4096 command increments/motor turn, gearing `3/2`, 20 mm/load turn, independent
2048 encoder counts/motor turn, and host origin zero, all explicitly assumed:

`5 mm / 20 mm per load turn * 3/2 motor turns per load turn * 4096 = 1536`

The corresponding illustrative feedback displacement is 768 counts. The example
also shows native binary32 `1/10` with a declared error tolerance and signed
velocity `-70000`, without opening any controller. These values are abstract
common invariants, not installed N5/EPOS4/proprietary profile support. The
[contrast ledger](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reference/drive_contrasts.md) retains vendor applicability.

## Device evidence and the retained proof

The original Lichuan documents distinguish `0x2201` subdivision, `0x607A`
commanded position, `0x6064` observed position, position deviation and a 1000-line
encoder description. They establish no interchangeable command/feedback scale,
quadrature multiplier or qualified live counts/turn. EDS defaults are metadata,
not live scale. `0x2302` is a triggered device counter-clear action, separately
documented as a `0 -> 1` edge with manual return to zero; it cannot implement
arbitrary host origin setting or prove homing. See the source/page details in
[motion evidence](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/audit/LICHUAN_MOTION_FACTS.md).

The retained [ownership proof](https://github.com/janhavelka/MotorControl-CAN/blob/main/experiments/api_ownership/Contracts.h) uses
production `AxisConfig`, requests and `preparePosition`. Its `ProofAxisConfig`
adds synthetic capability facts and I32 profile limits. Synthetic
`prepareMoveAbsolute` continues to prove admission/ownership below that boundary;
it is not installed drive support or a production finite motion implementation.
Public motion sequence vocabulary and ownership remain in the
[profile contract](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/profile_contract.md).

## Intentional differences from MotorControl-RS

| Behavior | RS `src/Axis.cpp` | CAN |
| --- | --- | --- |
| Wrapped basis policy | `:502` applies `supportedRelativeBases` to relative requests only | Also applied to wrapped requests; a queued witness rejects under an `ACTUAL`-only policy |
| Witness outside soft limits | `:508`, pinned by `test/axis_test.cpp:137`, rejects every such move | Inward recovery to an endpoint inside the limits |
| Native rate | `:609-611` fixes motor rpm | `nativeRateBasis` and `nativeVelocityTime` select the destination, which the result records |
| Native-frame sources | `:609-611` accepts turns per minute | Same under `MOTOR_TURNS`/`MINUTE`; other configured dimensions follow their own table row |
| Rate range and zero | `:647-655` limits to signed 16 bits and rejects zero | Wide signed arithmetic; zero is arithmetic and profiles check width and stop semantics |
| Allowances | Binary64 values | Exact `Rational` values |
| Unknown supplied witness | `:505` drops it when no limit needs it | Always checked, never ignored |
| Relative witness | `:510` needs one only with soft limits | Always needed |
| Acceleration | `VelocityRequest` carries `double acceleration, deceleration` with `AccelerationUnit`; the ESS profile refuses `VelocityRamp::ACCELERATION` (`src/profiles/ess_rs/Velocity.cpp:112`) | Exact `AccelerationRequest`; `prepareRampTime` converts a magnitude into the time of a change from rest, and a profile admits it only where its law is measured |

The first two are RS behaviors this library does not copy; they are recorded here
and RS is unchanged.
