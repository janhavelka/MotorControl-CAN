# 05 — Units and profile position mode

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 03-04. Owns EP-D06 and EP-D09. EP-G04 gates physical unit claims; the rate-scale
core change below is a reviewed core change, committed and tested separately from profile code.

## Work

1. Position units. `60A8` permits only 0x00B50000 increments (EPFW p234): there are no configurable position
   units. Increments belong to the main sensor selected in `3000:02` bits 19-16, its mounting (motor or gear) and
   the "process value reference" (motor or gear) (pp135-136). `3000:05` shows the main-sensor resolution in
   inc/rev (p144). A digital incremental encoder counts 4 increments per pulse (`3010:01`, default 500, range
   16..2,500,000, p152; EPAN p83), SinCos gives periods x 2^interpolation bits (p155), SSI its turn bits (p157).
   No document gives the conversion from gear-mounted increments to motor or load units (review section 7).
2. Common axis mapping, first subset: main sensor on the motor and process value reference on the motor. The
   caller supplies `UnitConfig.commandStepsPerMotorTurn` from the read `3000:05` (source READBACK) and an encoder
   scale with the same increments and a nonzero `sourceId`, because EPOS4 commands and reports position in the
   same main-sensor increments. Drive-side inversions `3000:04` bit 0 (axis polarity, p144) and `3003:04` bit 0
   (gear direction, p151) are configuration facts bound to the reference generation; the host never compensates
   them silently. A gear-mounted sensor or an "on gear" reference rejects before TX until EP-G04 evidence
   establishes the relation; no stepper full-step geometry is required or used.
3. Velocity units. `60A9` is rpm with a decimal prefix: 0x00B44700 rpm and 0xFF.. to 0xFA.. for 0.1 rpm to
   1e-6 rpm (p235); prefixes 1e-5 and 1e-6 cap the system speed at 21474.83647 and 2147.483647 rpm (p145). `6080`
   max motor speed and `3003:03` max gear input speed are always rpm, not velocity units (pp151, 229). Core gap:
   `NativeRateBasis` offers only `COMMAND_INCREMENTS` and `MOTOR_TURNS` with no decimal scale (canopen_shared 01).
   Decide and record one of: (a) a reviewed core change adding an exact decimal scale of the native rate unit,
   with Lichuan regressions and the multidrive contrast extended; or (b) a first subset restricted to a read-back
   prefix 0 (0x00B44700, motor rpm), rejecting other prefixes before TX. A load-turn basis waits for EP-G04.
4. Acceleration: `60AA` permits only 0x00C00300 rpm/s (p236). Profile acceleration and deceleration are a
   `NativeRamp` of kind `ACCELERATION` in motor turns per minute per second, never a millisecond ramp (MULTIDRIVE
   contrast case 2). Defaults are read, never written: `6081` 1000, `6083`/`6084`/`6085` 10,000, `609A` 1000,
   `60C5` 0xFFFFFFFF, `607F` 50,000 (pp228-234, 241). EP-D06: EPAN p140 prints 25,000 for `607F`; record both and
   use the read value.
5. Widths and ranges: `607A` and `60FF` I32 (pp225, 256), profile velocity and ramps U32. Use
   `checkNativeInteger` before encoding; an out-of-range write aborts 0x06090030 (p225) and is `PROTOCOL_REJECTED`.
6. PPM sequence (`prepareMoveAbsolute`, `prepareMoveRelative`, `prepareMoveAngle`, `nextMove`, `advanceMove`):
   prerequisites are Operation enabled, `6061` = 1, a matched row, a configured main sensor and a current reference
   generation. Stage `6081`/`6083`/`6084` (MoveSetup `VERIFIED_CONFIGURED` by readback, or `WRITE_ALL`) and `607A`;
   send 0x001F (absolute) or 0x005F (relative); observe statusword bit 12 setpoint acknowledge; send 0x000F to
   clear the new-setpoint bit (EPFW pp23-24; EPAN p141). The immediate words 0x003F/0x007F (change set
   immediately) belong only to prompt 52's change lifecycle. `6086` permits only 0, the linear profile (p231).
7. Relative basis: the manual says only that the target "will be interpreted as absolute or relative" (p23).
   Common relative execution needs the caller-qualified basis in `supportedRelativeBases`; otherwise it returns
   the unresolved-basis rejection, and native relative intent stays acknowledged-only. With change set immediately
   = 0, "the actual positioning is considered as completed as soon as the position demand value reaches the target
   position" (p23).
8. Completion evidence, kept as separate classes: setpoint acknowledged (bit 12 for this setpoint); native demand
   complete (bit 10 with halt = 0 after that acknowledgement); position-window complete; endpoint verified. With
   `6067` = 0xFFFFFFFF, the default, bit 10 is set when the demand reaches the target, independent of the actual
   position (p222), so it is only demand complete. A position-window claim needs `6067`/`6068` configured and read
   back (from firmware 0x0170 for PPM) and the common target-arrival contract also needs a fresh `6064` comparison.
   A bit 10 already high before the acknowledgement never counts. A requested contract whose evidence cannot be
   obtained rejects before the first write.
9. Following error: `6065` window, default 2000 inc, 0xFFFFFFFF off (p221); status bit 13 fails the move with the
   error retained; 0x8611 uses the fault reaction (pp266, 279). EP-D09: `6066` is RW with range 0-0, default 0 and
   Backup NO (p222), so the timeout is fixed and it is unknown whether a following error is immediate; there is no
   `6066` setter and the coverage states the limit.
10. Limits: `607D` software limits (default 0/0 disabled; demand or actual violation raises 0x8A82 with the fault
    reaction; inactive during homing; pp227-228, 280) are drive settings independent of host soft limits; `607B`
    is not implemented (only 0, p225). Bit 15 endless movement is unbounded motion and rejects.

## Deliver

`Position.h/.cpp` with `MoveContext`; the rate-scale core change or the recorded prefix-0 restriction with its
tests; `test/maxon_epos4_units_test.cpp`, `test/maxon_epos4_position_test.cpp`; owner-backed application and
`epos4` console routes with parity tests; coverage and axis-contract updates; report `maxon_epos4_05.md`.

## Acceptance

Tests cover exact conversion and rounding at I32 boundaries, prefix rejection or exact prefix scaling, ramp kind
rejection of millisecond input, gear-mounted and gear-reference rejection, polarity facts invalidating the
reference, stage/trigger/acknowledge/clear ordering, a lost acknowledgement (`UNKNOWN`, no repeated trigger), a
stale target-reached bit, demand-complete versus window-complete versus endpoint-verified classes, following error,
abort 0x06090030, halt and quick stop interrupting a move with retained results, and no hidden restoration or
replay. Existing Lichuan defaults and vectors stay unchanged. Run focused tests, quick verification and
exact-commit CI. Hardware NOT RUN; physical scale stays gated on EP-G04.
