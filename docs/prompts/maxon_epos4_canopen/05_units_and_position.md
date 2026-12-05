# 05 — Units and profile position mode

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 03-04 and 07 item 7a (limit admission). Owns EP-D06, EP-D09 and EP-D31. EP-G04 gates
physical unit claims; the rate-scale core change below is a reviewed core change, committed and tested separately
from profile code.

## Work

1. Position units. `60A8` permits only 0x00B50000 increments (EPFW p234): there are no configurable position
   units. Increments belong to the main sensor selected in `3000:02` bits 19-16, its mounting (motor or gear) and
   the "process value reference" (motor or gear) (pp135-136). `3000:05` shows the main-sensor resolution in
   inc/rev (p144). A digital incremental encoder counts 4 increments per pulse (`3010:01`, default 500, range
   16..2,500,000, p152; EPAN p83), SinCos gives periods x 2^interpolation bits (p155), SSI its turn bits (p157).
   No document gives the conversion from gear-mounted increments to motor or load units (review section 7).
2. Common axis mapping, first subset: main sensor on the motor, process value reference on the motor and no gear
   configured (`3000:02` bit 12 = 0, pp135-136). The caller supplies `UnitConfig.commandStepsPerMotorTurn` from
   the read `3000:05` (source READBACK) and an encoder scale with the same increments and a nonzero `sourceId`,
   because EPOS4 commands and reports position in the same main-sensor increments. Drive-side inversions
   `3000:04` bit 0 (axis polarity, p144) and `3003:04` bit 0 (gear direction, p151) are configuration facts bound
   to the reference generation and reported; the host never compensates them silently. A gear-mounted sensor, an
   "on gear" reference or a configured gear (bit 12 = 1; gear support exists from firmware 0x0140, EPRN p7)
   rejects before TX until EP-G04 evidence establishes the relation. With a gear configured, `3000:06` in
   velocity units equals a gear-input speed divided by the absolute gear reduction (p145), which suggests
   gear-output velocity units, and no page states the scale for the "gear configured, reference on motor" rows
   (pp138-140). No stepper full-step geometry is required or used.
3. Velocity units. `60A9` is rpm with a decimal prefix: 0x00B44700 rpm and 0xFF.. to 0xFA.. for 0.1 rpm to 1e-6
   rpm (p235). Prefixes 0xFF, 0xFE and 0xFD (drpm, crpm, mrpm) need firmware 0x0140 (03 item 3; EPRN p7); 0xFC,
   0xFB and 0xFA (1e-4, 1e-5 and 1e-6 rpm) need 0x0150 (EPRN p6). Prefixes 1e-5 and 1e-6 cap the system speed at
   21474.83647 and 2147.483647 rpm (p145). `3000:06` (RO, velocity units) is the drive's derived system limit:
   `6080`, or with a configured gear the lower of `3003:03` and `6080` divided by the absolute gear reduction,
   further capped for prefixes 1e-5 and 1e-6 (p145, Tables 6-111 and 6-112). Velocity-unit requests are compared
   with it and with `607F`. `6080` max motor speed and `3003:03` max gear input speed are always rpm, not velocity
   units (pp151, 229); they are reported as configuration facts and never compared directly with a velocity-unit
   request. Core gap: `NativeRateBasis` offers only `COMMAND_INCREMENTS` and `MOTOR_TURNS` with no decimal scale
   (canopen_shared 01). Decide and record one of: (a) a reviewed core change adding an exact decimal scale of the
   native rate unit, with Lichuan regressions and the multidrive contrast extended; or (b) a first subset
   restricted to a read-back prefix 0 (0x00B44700, motor rpm), rejecting other prefixes before TX. A load-turn
   basis waits for EP-G04.
4. Acceleration: `60AA` permits only 0x00C00300 rpm/s (p236). Profile acceleration and deceleration are a
   `NativeRamp` of kind `ACCELERATION` in motor turns per minute per second, never a millisecond ramp (MULTIDRIVE
   contrast case 2). Defaults are read, never written: `6081` 1000, `6083`/`6084`/`6085` 10,000, `609A` 1000,
   `60C5` 0xFFFFFFFF, `607F` 50,000 (pp228-234, 241). EP-D06: EPAN p140 prints 25,000 for `607F`; record both and
   use the read value.
5. Widths and ranges: `607A` and `60FF` I32 (pp225, 256), profile velocity and ramps U32. Use `checkNativeInteger`
   and the per-object ranges before encoding: `607F` 1..`3000:06` (p228); `6081` 1..`607F` (p229); `6083`,
   `6084` and `6085` 1..`60C5` (p230). There is no documented range for `607A` or `60FF` (pp225, 256). Abort
   0x06090030 is documented only for `607B` (pp225-226); any abort is `PROTOCOL_REJECTED` with its received code.
6. PPM sequence (`prepareMoveAbsolute`, `prepareMoveRelative`, `prepareMoveAngle`, `nextMove`, `advanceMove`).
   Write preflight and one deadline per 04 item 2.
   - Prerequisites: Operation enabled; `6061` = 1; statusword bit 12 = 0 ("a new setpoint may be accepted", p24);
     an admitting identity outcome (prompt 57, 03 item 2) and the operation's firmware gates (03 item 3); a
     configured main sensor; a current reference generation; and an admitting result of 07 item 7a's limit
     predicate.
   - Predecessor: the latest acknowledged `6040` under the current reservation and generations is exactly
     0x000F, then a fresh `6041` with bit 12 = 0 and no earlier move under the reservation still running or
     unresolved. Change set immediately = 0 would otherwise queue the new target behind the running positioning
     (p23). The predecessor is established by 04's enable ending in an acknowledged 0x000F, or by this item's
     acknowledged clear word. A trigger, a stop or an uncertain word removes it. A move never writes 0x000F to
     make one; without a predecessor the move refuses before TX.
   - Sequence: stage `6081`/`6083`/`6084` and `607A` under an EPOS4-local setup policy modelled on Lichuan
     `MoveSetup` (`WRITE_ALL`; `REUSE_STORED`: skip each parameter that a fresh, complete, unretired read under
     this reservation shows equal). Send 0x001F (absolute) or 0x005F (relative); the bit 4 rising edge assumes
     the target (p23). Observe statusword bit 12 = 1 for this setpoint. Send 0x000F. Observe bit 12 return to 0
     before any further setpoint (Figure 3-7, p24; EPAN p141). A bit 12 already 1 before the start rejects before
     TX. The clear word is sent only while no stop has been admitted on the binding since the trigger; a stop
     retires it, because 0x000F from Quick stop active is transition 16 and after a halt it releases the halt.
   - The immediate words 0x003F/0x007F (change set immediately) belong only to prompt 52's change lifecycle.
     `6086` permits only 0, the linear profile (p231).
7. Relative basis: EPFW Figure 3-6 (p22) defines "Relative movement: P_end = Position demand value + Target
   position", that is, relative to the position demand value `6062`, not the actual position `6064`. With
   change set immediately = 0 the drive finishes the actual positioning before it starts the next (p23); "the
   actual positioning is considered as completed as soon as the position demand value reaches the target
   position". Common relative execution on any other basis needs the caller-qualified basis in
   `supportedRelativeBases`; otherwise it returns the unresolved-basis rejection, and native relative intent stays
   acknowledged-only. Which demand value applies with change set immediately = 1 is not shown; that is prompt
   52's case.
8. Completion evidence, kept as separate classes: setpoint acknowledged (bit 12 for this setpoint); native demand
   complete (bit 10 with halt = 0 after that acknowledgement); position-window complete; endpoint verified. With
   `6067` = 0xFFFFFFFF, the default, bit 10 is set when the demand reaches the target, independent of the actual
   position (p222), so it is only demand complete. A position-window claim needs `6067`/`6068` configured and read
   back (from firmware 0x0170 for PPM, EPRN p4), and the common target-arrival contract also needs a fresh `6064`
   comparison. A bit 10 already high before the acknowledgement never counts, and neither does bit 10 after a
   limited target (item 10). A requested contract whose evidence cannot be obtained rejects before the first
   write.
9. Following error: `6065` window, default 2000 inc, 0xFFFFFFFF off (p221); status bit 13 fails the move with the
   error retained; 0x8611 uses the fault reaction (pp266, 279). EP-D09: `6066` is RW with range 0-0, default 0 and
   Backup NO (p222), so the timeout is fixed and it is unknown whether a following error is immediate; there is no
   `6066` setter and the coverage states the limit.
10. Limits. `607D` software limits (default 0/0 disabled; a demand or actual position beyond them raises 0x8A82
    with the fault reaction; inactive during homing; pp227-228, 280) are drive settings independent of host soft
    limits; `607B` is not implemented (only 0, p225). Bit 15 endless movement is
    unbounded motion and rejects. EP-D31 keeps the conflicting claims side by side: in PPM "the new target
    position is limited to the min/max position limit" (p227), and "a new target position will be checked
    against these limits" (p22), while 0x8A82 "Movement commanded or actual position runs out of software
    position limit" uses the fault reaction (p280). Read `607D:01/02` before admission. When they are not 0/0,
    an absolute target, or a relative end position computed from item 7's basis, outside [min, max] rejects
    before TX. Bit 10 after a limited target is never demand complete for the commanded target. Below firmware
    0x0140 the drive limits are inactive while the axis is unreferenced ("Software position limits are also
    activated in unreferenced state" arrives in 0x0140, EPRN p7); the result reports that, and the host check
    above still applies. 07 item 7a supplies the limit-input and soft-limit facts this move consumes.

## Deliver

`Position.h/.cpp` with `MoveContext`; the rate-scale core change or the recorded prefix-0 restriction with its
tests; `test/maxon_epos4_units_test.cpp`, `test/maxon_epos4_position_test.cpp`; owner-backed application and
`epos4` console routes with parity tests once stage 11 item 1 unblocks the console (Blocked until then);
coverage and axis-contract updates; report
`docs/reports/maxon_epos4_canopen_05.md`.

## Acceptance

Tests cover:

- exact conversion and rounding at I32 boundaries, prefix rejection or exact prefix scaling, the prefix firmware
  gates (0x0140, 0x0150), and velocity-unit requests compared with `607F` and `3000:06`, never with `6080` or
  `3003:03`;
- ramp kind rejection of millisecond input; per-object range checks; an abort reported with its received code;
- rejection of a gear-mounted sensor, a gear reference and a configured gear; polarity facts invalidating the
  reference;
- stage, trigger, acknowledge, clear and bit-12-return ordering; bit 12 already 1 rejecting before TX; a lost
  acknowledgement (`UNKNOWN`, no repeated trigger); no clear word after a stop admitted since the trigger;
- the predecessor: established by enable or an acknowledged clear word, removed by a trigger, a stop or an
  uncertain word, and a move without one refused before TX with no 0x000F written;
- a relative end computed from `6062`, and a target or relative end outside a non-zero `607D` range rejected
  before TX;
- a stale target-reached bit, demand-complete versus window-complete versus endpoint-verified classes, the
  position-window gate below 0x0170, and a limited target never reported as demand complete;
- following error; halt and quick stop interrupting a move with retained results; no hidden restoration or
  replay;
- 07 item 7a refusing a move and an admitted result naming a guard that was off;
- write preflight (each withheld write gives zero changing TX) and cumulative delay in which every reply meets its
  own timeout but the deadline arrives before the trigger (no trigger TX).

Existing Lichuan defaults and vectors stay unchanged. Run focused tests, quick verification and exact-commit CI.
Hardware NOT RUN; physical scale stays gated on EP-G04.
