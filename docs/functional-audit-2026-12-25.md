# MotorControl-CAN functional bug audit

2026-12-25 · [`main` at `54acbf881a0d`](https://github.com/janhavelka/MotorControl-CAN/commit/54acbf881a0d8e41f22118415aa1d1ab34fb87bc)

**Rechecked on 26 December at [54eea933](https://github.com/janhavelka/MotorControl-CAN/commit/54eea9330a00d888180cd7d97f81f2b63cf7f37c).**
One defect reproduced in portable BINARY32 target preparation. The probe
did not submit a command, access a controller or observe shaft travel.

## Scope and evidence

The [original review](https://github.com/janhavelka/MotorControl-CAN/blob/54acbf881a0d8e41f22118415aa1d1ab34fb87bc/src/Axis.cpp#L246-L286)
traced coordinate and rate conversion, parsing, motion requests, CANopen
services, owner recovery, startup, group stops and board I/O. Only the
wrapped-angle finding below was reproduced dynamically. The relevant
[axis code](../src/Axis.cpp), [unit conversion](../src/Units.cpp) and
[existing tests](../test/axis_test.cpp) did not change between the two revisions.

## 1. Equal wrapped orientation can prepare an unintended nonzero move

The [axis contract](axis_contract.md) requires an equal orientation to stay
still. In `preparePosition` both wrapped distances can be zero. In that case
the shortest-path comparison sets `nativePositive` to false. The direction
check then accepts a downward rounding error. An explicitly directed
request can also admit an error in the selected native direction.

**Host reproduction.** Use the [axis test helpers](../test/axis_test.cpp)
with a known zero origin, 1000 command increments per motor turn and a
fresh stationary reference. Select BINARY32, a wrapped absolute motor-turn
request and a maximum error of two increments. Request the reference phase
as `commandPolarity × (reference % 1000) / 1000` in exact turns. Link
`Axis.cpp`, `Units.cpp` and `Endpoint.cpp` with GCC in C++17 mode.

| Reference | Polarity | POSITIVE | NEGATIVE | SHORTEST |
| ---: | ---: | ---: | ---: | ---: |
| 33554433 | +1 | refused | 33554432 | 33554432 |
| 33554433 | −1 | 33554432 | refused | 33554432 |
| 33554435 | +1 | 33554436 | refused | refused |
| 33554435 | −1 | refused | 33554436 | refused |

Each number in a path column is the returned effective endpoint. The exact
requested endpoint equalled the reference in every accepted case. Controls
at 33554432 and 33554436 preserved the exact endpoint on all three paths
with either polarity. This finding alone establishes no error in the
integer target path or a specific CL86-C operation.

**Recommended fix** Retain the zero-displacement decision separately from the positive or negative path. For a zero-displacement wrapped request, require the quantized endpoint to equal the exact current reference, or fail with AMBIGUOUS when that representation cannot express it.

**Regression test** Extend wrappedFloatRoundingReversal with the reference at 33554433 and exact 433/1000 turn orientation. Require refusal with unchanged output for an unrepresentable equal target, under each path and both command polarities with matching orientation. Also check a representable equal-orientation reference succeeds without displacement.
