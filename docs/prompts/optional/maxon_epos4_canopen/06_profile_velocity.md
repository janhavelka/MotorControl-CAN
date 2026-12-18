# 06 — Profile velocity mode

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 04-05 (stops, units and the rate-scale decision), 07 item 7a (limit admission) and a
stop path for both route states (item 3). This stage broadens no physical authorization; a host duration is not a
drive-enforced bound.

## Work

1. PVM objects and words (EPFW pp25-27; EPAN p143): `6060` = 3, `60FF` target velocity (I32, velocity units of
   `60A9`), `6083`/`6084` profile acceleration and deceleration (rpm/s), `6085` quick-stop deceleration, `6086`
   only 0, limits `607F` and `3000:06` (velocity units) and `60C5`; `6080` and `3003:03` (rpm) are reported only
   (05 item 3). Start is `60FF`, then controlword 0x000F in Operation enabled; "a new target velocity is not
   assumed before the controlword is written" (p26). Halt is 0x010F, sent only from a fresh Operation-enabled
   report; quick stop is 0x000B or 0x010B, both per 04 item 1a (EPAN p143 prints 0x010F and 0x000B). Status bit
   10 is target velocity reached with halt = 0 and velocity 0 with halt = 1, and bit 12 is speed = 0. Bit 11 is
   internal limit active: in PVM I2t, current (`30D0` against `3001:02`) or max velocity (`606B` against `607F`)
   (pp27, 216); it does not identify which limit acted. Bit 13 is not used.
2. Finite velocity (`prepareVelocity`, `nextVelocity`, `advanceVelocity`, `serviceVelocity` where the lifecycle
   needs it): convert the common `FiniteVelocityRequest` through `prepareVelocityTarget` to the native unit
   decided in 05 (prefix-0 rpm or the exact decimal scale), with checked I32 width. Requests above the read `607F`
   (velocity units, range 1..`3000:06`, EPFW p228) or the read `3000:06` max system speed (velocity units, RO,
   p145) reject before TX by default; `6080` and `3003:03` are rpm (pp229, 151) and are never compared with a
   velocity-unit request. A caller may choose the drive's limiting instead by an explicit policy, and then bit 11
   is reported as possible limitation evidence. Ramps use rpm/s, never milliseconds. Admission also needs an
   admitting identity outcome (prompt 57, 03 item 2) and an admitting result of 07 item 7a's limit predicate;
   prompt 77's host travel guard for velocity is optional, settable and off by default. Write preflight and one
   deadline per 04 item 2.
3. Timed run per canopen_shared 02 "Timed runs". Require a nonzero finite `durationUs`; zero target velocity is a
   setting, not a run. Reuse `FiniteVelocityRequest::durationUs` and Lichuan's `requiredStopBudgetUs`, `needsStop`
   and phase `STOPPING` design; build no new timer.
   - The duration runs from successful preparation and includes setup and queue delay. Preparation refuses
     unless the duration plus the caller's stop budget fits before the operation deadline. Every later transfer
     of the run has `deadlineUs` at most the stop due time.
   - At stop due the run issues no further work, and the application composes its urgent stop (04's `HALT`, with
     the `605D` ramp from firmware 0x0180, or `QUICK_STOP` with its energized Quick stop active; the caller
     chooses) as a separate `NOT_REPEATABLE` operation with its own deadline. The run's deadline, its identity
     outcome and a missing acknowledgement never bar it. The run never reports success while the drive may still
     run.
   - `needsStop` survives cancellation, failure, recovery, a lost start reply and acknowledgement-only
     completion. An outstanding obligation blocks re-declaration and rebinding of the node.
   - Admission needs a stop path for both route states. On an unresolved route it is the binding's opted-in S3
     shape (04 item 6). On a resolved route whose report is stale, missing or alarmed at stop due it is the
     `QUICK_STOP` row admitted without a fresh report (04 item 1a, after 04 item 6's review). Otherwise it is an
     independent stop the application declares for the run (its own enable, STO or power path, named in the
     result) with a caller-supplied fallback deadline, invoked when the urgent stop is not admitted, misses its
     dispatch window or leaves the effect unconfirmed. Until 04's review opts the binding in, only the declared
     stop qualifies. Without a stop path the run is refused before its first changing TX.
   - Never repeat a start or an already transmitted stop.
4. Host loss. PVM has no receive watchdog: only the heartbeat consumer (`1016`) with the Abort connection reaction
   (`6007`) and `1029` act when the host goes silent; 0x8250 applies to cyclic modes only (EPFW pp73, 213, 277,
   279; review section 8). Read and report `1016`, `1017`, `1029`, `6007` and, when `6007` = 2, `605B` in the
   velocity evidence; with `605B` = 0 that reaction presumably coasts (04 item 5; EP-G05). A caller policy may
   require host-loss supervision before admission. A `1016` entry naming the host counts as that supervision only
   under 09 item 9's S11 rule; until seam S11 lands the policy is not met. Never configure them implicitly (09
   item 9 owns the setters), and never claim the drive stops on host loss without EP-G05 evidence.
5. Velocity change for prompt 52: a new `60FF` takes effect only with the following controlword write. Write
   `60FF`, confirm it, then rewrite 0x000F. After an unconfirmed `60FF` write the held value is unknown: read it
   back before any controlword write, because that write would apply whatever value the drive holds. A change
   keeps the run's original deadline, duration and stop due; it does not restart the preparation.
6. Direction follows the sign of the native velocity and the polarity facts of 05 (`3000:04`, `3003:04`).
   Direction rules and speed ranges are per-profile measured facts (prompt 59); none is copied from Lichuan.
7. Stop interaction: halt and quick stop from 04 can interrupt the run with explicit queue and terminal-result
   behavior; local cancellation keeps the obligation to send a real stop (`needsStop`) and reports it. Bit 10 or
   bit 12 is controller evidence, not measured shaft speed or standstill (EP-G07).

## Exact first subset

PVM selected through stage 04 and confirmed by `6061` = 3; the native rate in the unit decided in 05; profile
acceleration and deceleration under an EPOS4-local setup policy modelled on Lichuan `MoveSetup` (`WRITE_ALL`;
`REUSE_STORED`: skip each parameter that a fresh, complete, unretired read under this reservation shows equal),
in rpm/s; a finite duration whose stop due composes the caller's chosen `HALT` or `QUICK_STOP`, with a stop path
for both route states (item 3); 07 item 7a's limit admission; the caller's heartbeat-consumer admission policy
(item 4); drive-side limiting only by explicit policy. PPM endless movement (controlword bit 15) is not a velocity
substitute and stays unsupported. Every other combination rejects before TX with its reason.

## Deliver

`Velocity.h/.cpp` with `VelocityContext`; `test/maxon_epos4_velocity_test.cpp` covering lost start, lost poll and
lost stop; owner-backed application and `epos4` console routes with parity tests once stage 11 item 1
unblocks the console (Blocked until then); coverage and CLI map; report
`docs/reports/maxon_epos4_canopen_06.md`. Reuses Lichuan's finite-velocity design as canopen_shared 02 requires;
only Lichuan types stay local.

## Acceptance

Tests cover the `60FF`-then-controlword order, a start word whose acknowledgement is lost (`UNKNOWN`, no repeat),
limit rejection against `607F` and `3000:06` in velocity units versus the explicit limiting policy, millisecond-ramp
rejection, 07 item 7a refusing a run, missed service, priority stop during the run, a change after an unconfirmed
`60FF` refused until readback, `605B` read when `6007` = 2, a heartbeat-consumer policy that is not met before 09
item 9's S11 rule holds, and that bit 10/12 never manufacture a stopped completion. The timed-run tests of
canopen_shared 02: a duration that no longer fits with the stop budget (refused at preparation), a lost start reply,
an observation in flight near stop due, service resuming after stop due, a queue-pressured stop; also a run refused
without a stop path, `needsStop` surviving cancellation, failure and recovery, and an outstanding obligation
blocking rebinding. Write preflight (each withheld write gives zero changing TX) and cumulative delay in which every
reply meets its own timeout but the deadline arrives before the start word (no start TX). Tests exercise the
production sequence, not a copy of it. Run focused tests, quick verification and exact-commit CI. Hardware NOT RUN;
no unbounded run or moving link-loss test is implied by this stage.
