# 06 — Profile velocity mode

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 04-05 (stops, units and the rate-scale decision). This stage broadens no physical
authorization; a host duration is not a drive-enforced bound.

## Work

1. PVM objects and words (EPFW pp25-27; EPAN p143): `6060` = 3, `60FF` target velocity (I32, velocity units of
   `60A9`), `6083`/`6084` profile acceleration and deceleration (rpm/s), `6085` quick-stop deceleration, `6086`
   only 0, limits `607F`, `6080`, `3003:03`, `60C5`. Start is `60FF`, then controlword 0x000F in Operation enabled;
   "a new target velocity is not assumed before the controlword is written" (p26). Halt is 0x010F, quick stop
   0x000B (EPAN p143). Status bit 10 is target velocity reached with halt = 0 and velocity 0 with halt = 1, bit 12
   is speed = 0, bit 11 is speed limited to the max profile velocity, shared with I2t (p27); bit 13 is not used.
2. Finite velocity (`prepareVelocity`, `nextVelocity`, `advanceVelocity`, `serviceVelocity` where the lifecycle
   needs it): convert the common `FiniteVelocityRequest` through `prepareVelocityTarget` to the native unit decided
   in 05 (prefix-0 rpm or the exact decimal scale), with checked I32 width and the read limits. Requests above the
   read `607F`, `6080` or `3003:03` reject before TX by default; a caller may choose the drive's limiting instead
   by an explicit policy, and then bit 11 is reported as limitation evidence. Ramps use rpm/s, never milliseconds.
3. Require a nonzero finite `durationUs`. Zero target velocity is a setting, not a run. At expiry the context
   yields the caller's chosen stop (halt per `605D` from firmware 0x0180, or quick stop with its energized hold);
   it never reports success while the drive may still run. Use distinct dispatch and wire deadlines and the shared
   never-transmitted-stop rule; never repeat a start or an already transmitted stop.
4. Host loss. PVM has no receive watchdog: only the heartbeat consumer (`1016`) with the Abort connection
   reaction (`6007`) and `1029` act when the host goes silent; 0x8250 applies to cyclic modes only (EPFW pp73,
   213, 277, 279; review section 8). Read and report `1016`, `1017`, `1029` and `6007` in the velocity evidence;
   a caller policy may require a configured consumer before admission. Never configure them implicitly (stage 09
   owns the setters), and never claim the drive stops on host loss without EP-G05 evidence.
5. Velocity change for prompt 52: a new `60FF` takes effect only with the following controlword write. Write
   `60FF`, confirm it, then rewrite 0x000F. After an unconfirmed `60FF` write the held value is unknown: read it
   back before any controlword write, because that write would apply whatever value the drive holds. A change
   keeps the run's original deadline and duration; it does not restart the preparation.
6. Direction follows the sign of the native velocity and the polarity facts of 05 (`3000:04`, `3003:04`).
   Direction rules and speed ranges are per-profile measured facts (prompt 59); none is copied from Lichuan.
7. Stop interaction: halt and quick stop from 04 can interrupt the run with explicit queue and terminal-result
   behavior; local cancellation keeps the obligation to send a real stop and reports it. Bit 10 or bit 12 is
   controller evidence, not measured shaft speed or standstill (EP-G07).

## Exact first subset

PVM selected through stage 04 and confirmed by `6061` = 3; the native rate in the unit decided in 05; profile
acceleration and deceleration either `VERIFIED_CONFIGURED` by readback or written in rpm/s; a finite duration
with an expiry halt (firmware 0x0180) or quick stop chosen by the caller; the caller's heartbeat-consumer
admission policy; drive-side limiting only by explicit policy. PPM endless movement (controlword bit 15) is not a
velocity substitute and stays unsupported. Every other combination rejects before TX with its reason.

## Deliver

`Velocity.h/.cpp` with `VelocityContext`; `test/maxon_epos4_velocity_test.cpp` covering lost start, lost poll
and lost stop; owner-backed application and `epos4` console routes with parity tests; coverage and CLI map;
report `maxon_epos4_06.md`. Lichuan's `Velocity` is a structural example for the bounded event pattern only.

## Acceptance

Tests cover the `60FF`-then-controlword order, a start word whose acknowledgement is lost (`UNKNOWN`, no repeat),
limit rejection versus the explicit limiting policy, millisecond-ramp rejection, expiry yielding the selected stop,
missed service, priority stop during the run, a change after an unconfirmed `60FF` refused until readback, the
heartbeat-consumer admission policy, and that bit 10/12 never manufacture a stopped completion. Tests exercise the
production sequence, not a copy of it. Run focused tests, quick verification and exact-commit CI. Hardware NOT
RUN; no unbounded run or moving link-loss test is implied by this stage.
