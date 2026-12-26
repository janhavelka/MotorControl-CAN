# Motion capability evidence: speed range, reverse, units, mode, enable and release, firmware lock, records (2026-11-12)

**Historical study.** The code inventory and proposals below predate the [S2 ladder](2026-11-13_velocity_limits_and_fault_recovery.md), [unit review](2026-11-13_units_reaudit.md), [drive actions](prompt_57.md), [record loading](prompt_58.md) and [user units](prompt_60.md). [P2](P2.md) records the current evidence and limits. A readback alone cannot establish motion behavior.

Read-only research on `main` at `2c5d832`. Nothing was built, flashed or sent. This file is the only file written.
The working tree also held another session's untracked prompt drafts (`62`, `64`, `65`, `67`) and a modified `53`;
they were read, not changed. MotorControl-RS was checked for the velocity sign seam only: HEAD `5938f1d`, dirty files
are its bench scripts and their tests, not this seam.

It answers seven user requests, verbatim in each section, and maps them to the prompt set (section h).

## How to read the evidence

- **Reopened**: I rendered the original PDF page to an image this session and read it.
- **Text**: I extracted the text of the original PDF page this session (PyMuPDF), without reading the image.
- **EDS**: I read the section of `docs/reference/vendor/LC_StepDriverCAN_V1.1.eds` directly.
- **Ledger**: taken from `docs/reference/lichuan_objects.json` (the reviewed ledger), not rechecked.
- **Measured**: retained bench records and reports. All are drive reports from two CL86-C specimens (nodes 1 and 2) of
  one firmware identity: `1000=00040192`, `1009=0C`, `100A=20`, `1018:01..03=1000/1/0`, `2000=0400`, `2001=0200`.
  The shaft was observed only where stated. Nothing is qualified.
- **Inferred**: my arithmetic or reasoning. Never a device fact.

Reopened pages: EN86 PDF p11, p12, p13, p17, p18; ZH86 PDF p13, p17. Text pages: EN86 p3, p16, p19, p20; ZH86 p11,
p18, p20; ZH57 p13, p17; OP86 p11; OP57 p11; the CL86-C product page snapshot. Page numbers are one-based PDF pages.

## Summary

| Request | Short answer |
| --- | --- |
| a) Full speed range | The reviewed mode tables list 0–3000 rpm and 0–2000 ms. Storing `60FF=3001` did not establish execution. The later ladder includes above-range observations and faults. Its results do not extend the documented range. |
| b) Negative speed | The EDS and dictionaries list `60FF` as I32, while the mode tables list U32 and 0–3000. Negative feedback under the later probe does not resolve applicability across firmware or establish physical direction. |
| c) User units | The original gaps included acceleration conversion and console units. [Prompt 60](prompt_60.md) covers the subsequent implementation. Exact integer rpm cannot encode 2.5 rpm. |
| d) Typed mode switch | [Prompt 57](prompt_57.md) documents the mode action and its gates. `6061` is the display used to check a requested mode. |
| e) Enable and release | 116 enables succeeded through the night soak. Word 6 gave a release report in power-up enables. The hand check was specific to node 1. See [P1](P1.md) for later displacement and release uncertainty. |
| f) Firmware lock | The original exact match gave way to a product and firmware comparison policy in [prompt 57](prompt_57.md). |
| g) Records from the console | [Prompt 58](prompt_58.md) covers the record codec, console and storage hooks. |
| h) Roadmap | The November proposal was superseded by the [driver plan](../prompts/driver/PROGRESS.md). |

## a) Velocity runs in full range

User: "Velocity runs - do the tests in full range (mind about the drives pulse limit - try all of it and above and
record whats happening)".

### Documented facts

| Object | Claim | Source |
| --- | --- | --- |
| `6081` profile speed | "Target velocity (rpm)", 0 ~ 3000, UNSIGNED32, RW | EN86 p11 (reopened); EDS `[6081]` U32 RW default 60 |
| `60FF` velocity target | "Target velocity (rpm)", 0 ~ 3000, UNSIGNED32, RW | EN86 p13, ZH86 p13 (reopened); ZH57 p13, OP86 p11, OP57 p11 (text) |
| `60FF` in the dictionary | "Target Velocity", I32, RW | EN86 p17, ZH86 p17 (reopened); ZH57 p17 (text); EDS `[60FF]` I32 (0x0004) default 120 |
| `6099:01/:02` homing speeds | 0 ~ 3000 rpm, U32 | EN86 p13 (text) |
| `6083`/`6084` ramps | "Acceleration/Deceleration time (ms)", 0 ~ 2000, U32 | EN86 p11, p13 (reopened); EDS U32 default 100 |
| `2201` subdivision | 0 ~ 65535 (p11) against 400 ~ 51200 (p18) | EN86 p11, p18 (reopened); ZH86 p18 (text); EDS default 0 |
| `2501` encoder resolution | No unit, no range | EN86 p19 (text); EN86 p3: CL86-C has a 1000-line incremental encoder (text) |
| `2500` operation mode | 0 noneffective, 1 open loop, 2 closed loop | EN86 p19 (text) |
| Over-speed | "Position out-of-tolerance alarm", 5 flashes every 5 s, causes include "5. Too fast", resettable | EN86 p20, ZH86 p20 (text: 速度过快) |
| Alarm code | `603F` FF05 "too high position deviation" | EN86 p16 (text) |
| Deviation threshold | `250A` 超差报警阈值, "factory default, no adjustment needed"; both specimens read 4000 (trials 309, 310) | ZH86 p20 (text); [2026-11-04](2026-11-04_bench.md) |

Not present anywhere:

- No maximum-speed object. The EDS object list has no `6080` (max motor speed), `607F` (max profile velocity), `607E`
  (polarity), `6085` or `605A` (EDS read directly). `2500`..`2520` are loop and tuning words (ledger).
- No pulse or step frequency limit. I searched the text of all five PDFs and the product page for kHz, Hz, 频率, 最高,
  转速 and r/min. The only hits are the vibration rating "10~60 Hz" and the rpm columns. The CL86-C is a bus drive;
  the only pulse wording is `2200`'s labels "Pulse Sign / Pulse /Sign" (EN86 p18, reopened).

Inferred arithmetic (not a drive fact): command pulses per second = rpm × `2201` / 60. With the measured
`2201=1000`, 3000 rpm is 50,000 pulses/s. At `2201=51200` it would be 2,560,000 pulses/s. If the drive has an internal
step-rate ceiling, it would show only at a high subdivision. If `2501=4000` counts quadrature edges (unestablished),
the encoder sees 200,000 counts/s at 3000 rpm.

### Conflicts

- `2201` range: 0..65535 against 400..51200 (C12, Q04). No typed write exists, so the subdivision cannot be varied.
- `60FF` type: I32 against U32 (C11, Q03); see (b).
- Supply range: three different claims (Q19). The top speed of a stepper depends on supply voltage, and the bench
  supply is not recorded.

### Current caps in code

| Cap | Where |
| --- | --- |
| Position speed 1..3000 integer rpm | `src/profiles/lichuan_c/Position.cpp:14` (`MAXIMUM_POSITION_SPEED_RPM`), `:248-273` (`checkSpeed`); `src/profiles/lichuan_c/Settings.cpp:219-220` |
| Ramps 1..2000 ms, zero refused | `include/MotorControlCAN/profiles/lichuan_c/Position.h:199-200`; `src/profiles/lichuan_c/Velocity.cpp:208-211` |
| Velocity `MEASURED` range 1..3000 rpm | `src/profiles/lichuan_c/Velocity.cpp:172-178` |
| Velocity experiment 60 rpm and 20 s | `include/MotorControlCAN/profiles/lichuan_c/Velocity.h:31`, `:34`; `Velocity.cpp:179-184` |
| Homing speeds 1..3000 rpm | `src/profiles/lichuan_c/Homing.cpp:136-147` |
| Bench route rpm 1..3000; `60FF` probe -3000..3001 | `examples/s2_bench/BenchRoute.cpp:173`, `:179` |
| Runner: velocity 60 rpm, 20000 ms | `scripts/s2_bench.py:17-21`, `:219-222` |

So a position-mode ladder up to 3000 rpm needs no code change: the bench `position` and `move` routes take 1..3000
rpm under the measured move record. A velocity ladder above 60 rpm needs a new experiment cap.

### Measured on the bench

- Position mode: highest speed 300 rpm. Trial 709 read `606C=296` during a 300 rpm move; the night soak ran 33 moves at
  300 rpm and a ladder of 6..300 rpm ([2026-11-05](2026-11-05_motion_and_stress.md), [night soak](2026-11-12_night_soak.md)).
- Velocity mode: 6, 15, 30, 45 and 60 rpm in rounds 7 to 9; 163 night-soak runs at 6..60 rpm. *Correction, prompt 58
  (2026-11-26):* this said "6, 30 and 60 rpm only"; round 9 also ran 15 rpm (trials 1706, 1822, 1902) and 45 rpm
  (1726, 1882), `TRIAL_PLAN` line 4 of each `docs/bench/20261110T11*Z-s20-c*-velocity-*` capture.
- `6064` rose 0.992 times the commanded rate at 6, 30 and 60 rpm (99.2, 496.0, 992.0 counts/s at 1000 counts per
  turn). The cause is not established ([round 8](2026-11-10_bench_r8.md)).
- `60FF=3001` was acknowledged and read back as 3001 (trial 2001, [round 9](2026-11-10_bench_r9.md)). The drive does
  not range-check `60FF` at the documented bound. Nothing above 3000 has run.
- No alarm, EMCY or `603F` code appeared in any motion record.
- Ramp meaning (inferred from mode 1 records): in trial 713 (200 rpm, 2000 ms ramp) the quick stop came at `606C=101`,
  `6064=854`. A linear 0-to-200 rpm ramp over 2000 ms gives 101 rpm at 1.01 s and 850 counts. In trial 709/710 a 300 rpm
  HALT with `6084=500` took 1392 counts; a linear 500 ms ramp from 5000 counts/s gives 1250, plus about 30 ms before the
  drive reacted. Both fit "ramp time is the time from zero to the target speed". In mode 3 the HALT looked like about
  230 ms for a 200 ms ramp (round 8, inferred). No manual states it (Q11).

### Recommendation and test plan

The preliminary high-speed sequence was superseded by the [November 13 ladder](2026-11-13_velocity_limits_and_fault_recovery.md) and [November 16 follow-up](2026-11-16_hil_campaign.md). The earlier proposal assumed a large positive target could bound the result of a misinterpreted negative target. That assumption has no support. The tests observed FF05 and incomplete stop records. They cannot establish a safe upper speed.

### Prompt steps

See [P2](P2.md) for the actual host tests and outstanding measurements.

## b) Negative speed in velocity mode

User: "No negative speed - i see that for velocity mode - this should probably be allowed - check what the datasheet
says and what it allows and how it should be treated properly - if unclear - test it".

### Documented facts

- `60FF` is I32 in the EDS (`[60FF]` DataType 0x0004, default 120) and in the dictionary tables: EN86 p17 and ZH86
  p17 (reopened), ZH57 p17 (text).
- `60FF` is "0 ~ 3000, UNSIGNED32" in the velocity mode tables: EN86 p13 and ZH86 p13 (reopened), ZH57 p13, OP86 p11
  and OP57 p11 (text). The same tables list `6081` the same way (EN86 p11, reopened).
- No page mentions a negative speed, a direction bit or reverse operation for velocity mode. No `607E` polarity object
  exists (EDS).
- `2200` "Default direction 0: Pulse Sign; 1: Pulse /Sign" (EN86 p18 reopened; ZH86 p18 text, 默认方向). No page says
  what it does under CAN. Both specimens read 0.
- The drive does have directions: homing methods 17/18/24/29 run "in the negative direction" and "positive direction"
  (EN86 p13-14, ZH86 p13-14, text), and `607A` is I32 ±1,000,000 (EN86 p11, reopened).
- `606C` "actual speed" is I32 RO (EDS; EN86/ZH86 p17).
- Velocity start order: ZH86 p13 (reopened) and OP86 p11 (text) set mode 3, observe `6061=3`, write `60FF`, `6083`,
  `6084`, then 6, 7, 15 "about 10 ms" apart: "motor enabled, motor starts running". EN86 p13 (reopened) enables first,
  then writes the parameters, then refers to bits 4-6.

### Conflicts

- Q03/C11: I32 against U32 0..3000. The C17 start-order conflict is now settled by measurement for positive rates
  only: the ZH86 order starts the motor (rounds 7 to 12).

### Current code

- `VelocityEvidence::reverseQualified` and `maximumReverseRpm`:
  `include/MotorControlCAN/profiles/lichuan_c/Velocity.h:67-69`.
- The lower bound is 0 unless `reverseQualified`: `src/profiles/lichuan_c/Velocity.cpp:119-147` (line 123).
- The experiment refuses `reverseQualified`: `Velocity.cpp:179-182`. So no negative run can be prepared today.
- The written value would be two's complement (`uint32_t(int32_t(effectiveNative))`): `Velocity.cpp:300-303`.
- Running cycles already require `606C` to have the command's sign once running was seen: `Velocity.cpp:512-520`.
  Before that, a wrong-sign sample does not end the run.
- Bench probe route: `velocity-target` writes one `60FF` value in -3000..3001 without enabling
  (`examples/s2_bench/BenchRoute.cpp:179`, `scripts/s2_bench.py:82-87`).

### Measured on the bench

- `606C` reports signed rpm: -60 during a -60 rpm position move (trial 706), -30 in trials 2106 and 2227.
- `60FF=3001` was stored (trial 2001). `60FF=-6` was deliberately not sent: an unsigned reading is 4,294,967,290 rpm,
  and the released-state readback could not establish a running clamp (round 9).
- A positive `60FF` turns the shaft counter-clockwise, seen facing the shaft end, with `2200=0` (round 7, attendant).
  A positive position target does too (node 1, 2026-11-03).

### Treatment

CiA 402 defines `60FF` as a signed 32-bit target whose sign is the direction. Both the EDS and the dictionary tables of
the 86C manuals say I32. The mode tables' "0 ~ 3000 UNSIGNED32" most likely gives the magnitude, copied from `6081`
(inference). RS takes the same path for its Modbus drive: a signed range -3000..3000 with a separate
`negativeTwosComplementVerified` fact, opened only after a bench check
(`MotorControl-RS/src/profiles/ess_rs/Velocity.cpp:113-132`, `include/MotorControlRS/profiles/ess_rs/Velocity.h:14-17`).

The EDS and mode tables disagree. Keep the reverse gate closed without applicable qualification. `commandPolarity` changes host coordinates, not what the drive can execute.

### Measurement that settles it

The [node 1](2026-11-13_velocity_limits_and_fault_recovery.md) and [node 2](2026-11-16_hil_campaign.md) probes observed negative `606C` and decreasing `6064`. Neither had a shaft witness for direction. The node 1 series included unconfirmed quick stops.

### Prompt steps

[P2](P2.md) retains the physical qualification gate. No production reverse record follows from these probes.

## c) Units beyond native

User: "Native units only - extend this (explore the possibilities so its physically achievable, industry standard -
simplest functional)".

### Documented native units

| Object | Native unit | Source |
| --- | --- | --- |
| `607A` target, `607C` home offset | I32 command pulses, ±1,000,000 | EN86 p11, p13 (p11 reopened; the p11 figure labels the target "number of pulses") |
| `6081`, `60FF`, `6099:01/:02` | rpm, 0..3000, whole numbers only (U32/I32 integers) | EN86 p11, p13 (reopened) |
| `6083`, `6084`, `609A` | Ramp time in ms, 0..2000 | EN86 p11, p13 (reopened) |
| `6064` actual position | I32; measured: command pulses, 1000 per turn at `2201=1000` | EDS; Q04 row of `docs/device_conflicts.md` |
| `606C` actual speed | I32; measured: signed rpm, lagging and averaging in ramps | EDS; 2026-11-05 report |
| `2201` | pulses per motor turn; range conflict | EN86 p11, p18 (reopened) |

The EDS has none of the CiA402 factor group: no `6091` gear ratio, `6092` feed constant, `608F` position encoder
resolution, `6096` velocity factor, `6097` acceleration factor, `60A8`/`60A9` SI units (EDS object list read
directly). The drive cannot convert units. Any user unit must be host-side.

Contrast (design evidence only, `docs/reference/drive_contrasts.md`): maxon EPOS4 `6083` is rpm/s; Nanotec N5 uses
configurable user units through `60A8`/`60A9`. Lichuan's `6083` is a time.

### What the library already has

The host layer is already the factor group, exact and checked:

- Exact fractions and strict decimal parsing (`Rational`, `parseExactNumber`): `include/MotorControlCAN/Units.h:16-21`, `:191`.
- Units: steps, full steps, encoder counts, turns, degrees, radians, millimetres (`Units.h:24-32`); rates per second
  or minute and accelerations with two time units (`Units.h:81-98`).
- Factors: command steps per motor turn (like `608F` for the command side), motor turns per load turn (like `6091`),
  millimetres per load turn (like `6092`), encoder scale, command polarity (like `607E`) (`Units.h:72-79`).
- Frames NATIVE, MOTOR, LOAD and a native rate basis (`include/MotorControlCAN/Axis.h:15-20`, `:81-84`, `:89-112`).
- One-time quantization with a chosen rounding (EXACT, NEAREST ties to even, TOWARD_ZERO, FLOOR, CEIL) and an exact
  error limit; the effective value and exact error are reported (`Units.h:116-130`, `:236-241`;
  `Axis.h:180-205`, `:268`).
- Console: positions in steps/fullsteps/counts/turn/deg/rad/mm, rates in rpm, turns/s and UNIT/s, frames and rounding
  (`examples/common/ProbeConsoleMotion.cpp:25-50`); gear, lead, polarity and scales through `axis`
  (`examples/common/ProbeConsole.cpp:439-441`).

What is native-only today:

- Ramps are milliseconds only: `MoveProfile`/`VelocityProfile` and the console `accel`/`decel` commands. By rule no
  millisecond ramp becomes an acceleration (`docs/units_status.md:78`).
- The simple-move `speed` command takes integer motor rpm only (`ProbeConsole.cpp`, `speed` entry).

### Physically achievable

- Speed resolution is 1 motor rpm (whole-number objects). With `2201=1000` that is 16.7 pulses/s. The subdivision
  changes the observed count rate in the later velocity tests. The object still carries an integer value.
- 2.5 rpm at the motor cannot be sent. No other object offers finer speed: the EDS has no `606B`, `6080` or similar.
  Options, simplest first:
  1. Refuse (the default, `Rounding::EXACT` gives `FRACTIONAL_TARGET`).
  2. Round with the error reported. NEAREST with an allowance of at least 1/2 rpm sends 2 (ties go to even) and reports
     an error of -1/2 rpm. The caller chooses the rounding and the allowance.
  3. Gearing. 2.5 rpm at a 10:1 load is exactly 25 motor rpm, so the LOAD frame works exactly.
  Alternating 2 and 3 rpm would change the request over time.
- Measured: the `6064` rate is 0.992 of the command (a). Report it as an unexplained observation, not a correction.
- Acceleration: if the ramp is the time from zero to the target speed (inferred, a), then
  a = (rpm / 60) / (ms / 1000) turns/s². The reachable range depends on the speed. At 3000 rpm: 25 turns/s² (2000 ms)
  to 50,000 turns/s² (1 ms). At 60 rpm: 0.5 to 1000 turns/s². So "3000 rpm at 1 turn/s²" needs a 50 s ramp and must be
  refused. The ramp quantum is 1 ms, so the effective acceleration differs from the request and must be reported.

### Recommendation

Keep the existing exact layer. Add one thing to it: acceleration and deceleration in user units, converted per request
to the Lichuan millisecond ramps.

- `t_ms = target_speed / acceleration`, both in the same units, times 1000, then quantized once with the caller's
  rounding and allowance. The target speed is the prepared integer rpm, so the error of both conversions is known.
- Refuse: zero or negative acceleration; a ramp below 1 ms or above 2000 ms after rounding; fractions under EXACT;
  overflow; radians without an explicit approximation allowance; and any acceleration conversion while the ramp law is
  unmeasured for that mode (a closed gate, as for moves).
- Report the effective acceleration exactly: `rpm × 1000 / (60 × ms)` turns/s².
- Console grammar: `accel VALUE UNIT` and `decel VALUE UNIT` with UNIT ms (as today), rpm/s, turn/s2, deg/s2, mm/s2;
  `speed VALUE UNIT` with rpm, turn/s, deg/s, mm/s, using the axis frame. Show effective values and errors.

### Prompt steps

1. Measure the ramp law in both modes during the (a) ladder: time to 95 % speed and stop distance at several
   (rpm, ms) pairs, including the 0.992 ratio at high speed.
2. Library (Lichuan profile): a pure `prepareRampTimes` (or an optional acceleration field in the move and velocity
   preparations) with a `RampLaw` evidence field, `UNMEASURED` by default and refused.
3. Host tests: 2.5 rpm under EXACT (refused) and NEAREST (2, error -1/2); 2.5 load rpm at gear 10 (25, exact); 10 mm/s
   with a 5 mm lead (120 rpm); a ramp above 2000 ms refused; 1 ms boundary; effective acceleration exact; overflow.
4. Console and docs: the new unit words, `docs/units_status.md`, `docs/cli_contract.md`.

## d) Typed mode switch

User: "No typed mode switch - do it ... (literally a function in the lib to call it, right?)". Yes: one library
function, used like the other actions.

### Rules for writing `6060`

- Codes: 0 undefined, 1 position, 3 velocity, 6 homing (EN86 p11, reopened). Mode 0 is not an operating mode.
- Type and access: manual INTEGER8 RW (EN86 p11, p13, reopened); EDS `[6060]` U8 WO. `6061` is RO in EN86 p11-13
  (reopened), while ZH86 p17 lists it RW (reopened) (C08, C09, C10).
- Order: every procedure sets the mode, then observes `6061`, then enables (EN86 p12, p13; ZH86 p13; reopened). EN86's
  "set the monitoring operating mode (6061h-00)" is a mistranslation; the Chinese says monitor (ledger, motion facts).
  So: never write `6061`, and never read `6060` back (D04: WO commands, RO display).
- Undocumented: changing `6060` while enabled (Q11, D-02), codes other than 0/1/3/6 (D17), and how soon `6061` follows.

### Measured on the bench

- Trial 917 (node 2): released (`2100=0011`, `6041=8050`), mode 1, standstill at -49 on two reads; `6060=3`
  (`2F 60 60 00 03 00 00 00`) acknowledged; `6061=3` on the next reads, still released at -49.
- Mode 0 to 1 at power-up (the P2 step, 23 retained records from 102 to 1722, all succeeded): the drive reports the
  enabled pattern (`8037`, `2100=0001`) and `6061` then reads 1 (`8437`). This is a mode write on a drive that holds
  torque, from mode 0.
- 1 to 3 released: 10 more standalone `mode3` records (1008 to 1725), each from `8050`/`0011` in mode 1, and 48
  night-soak runs; 4 night-soak runs were refused by the bench check before the write ("running").
- 3 to 1 released: records 2101 (from `8050`/`0011`) and 2221 (from the latch `C050`/`0015`), and 47 night-soak runs.
- No mode write while enabled in mode 1 or 3, and no write of 6 or of an undocumented code, has run.

### Shape of the operation

Follow the existing action pattern (`prepareStop`, `prepareEnable` in
`include/MotorControlCAN/profiles/lichuan_c/Actions.h`):

```cpp
Status validateModeSelect(const ActionContext& output, const AxisReservation& reservation,
                          const ReadTarget& current, const ReadContext& state, const ModeEvidence& evidence,
                          uint8_t modeRaw, uint32_t operation, uint64_t nowUs, uint64_t deadlineUs,
                          const ActionOptions& options) noexcept;
Status prepareModeSelect(ActionContext& output, /* same arguments */) noexcept;
// then the existing nextAction, noteActionTransmission and advanceAction
```

- New `ActionKind::SELECT_MODE` (CANopen-specific name).
- `ModeEvidence`: gate (`CLOSED`, `MEASURED`, attended experiment for the D17 probe), record, model, and the measured
  source-to-target transitions as a small list (0 to 1 at the power-up report; 1 to 3, 3 to 1 released; others closed).
- Admission: a fresh complete ERRORS, MONITORS, STATUS, FEEDBACK read under the reservation; no alarm, `1001` and
  `603F` zero, `606C` zero, `2100` running clear (or the measured latch of a moving quick stop with `6064` unchanged
  over two reads, as the bench `MODE_THREE` check admits); released (`2100` bit 4 set), or the power-up report in mode 0
  with no motion write recorded (the P2 case). Target code 1, 3 or 6 only, different from the current one. Refuse an
  enabled drive in modes 1, 3, 6.
- Work: one download `2F 60 60 00 0M 00 00 00`, then fresh cycles. Success: `6061` equals the code, release and
  `6064` unchanged, `606C` zero. Other `6061`: `OBSERVATION_SCOPE`. Abort: `REJECTED`. Lost reply: `UNKNOWN`,
  uncertain, never resent.
- The session records an acknowledged mode select as the one write the enable admits before its words (the enable
  already accepts "one acknowledged 6060 selecting this mode", `Actions.h:173-222`). It replaces the raw write path
  (`examples/common/AxisSession.cpp:42-45`; bench `MODE_ONE`/`MODE_THREE`, `examples/s2_bench/BenchRoute.cpp:2040-2048`,
  `:2129-2340`). The velocity operation's own mode phase (`src/profiles/lichuan_c/Velocity.cpp:219-226`, `:295-298`)
  can stay for `MEASURED` records or be dropped in favor of the typed select.

### Prompt steps

1. Library: `ActionKind::SELECT_MODE`, `ModeEvidence`, `validateModeSelect`/`prepareModeSelect`, advance handling;
   `AxisSession::requestModeSelect`; console `mode 1|3|6`.
2. Host tests: each refusal (enabled, running, alarm, `606C` nonzero, unknown code, same code), the exact wire bytes,
   abort, lost reply, `6061` mismatch, latch admission, and replays of 917, 2101, 2221 and one P2 record value for value.
3. Bench: the typed select for 0 to 1 at power-up, 1 to 3 and 3 to 1 released (short regression), then 1 to 6 released
   before any homing. A mode change while enabled stays a separate gated question.
4. The D17 probe (`6060` = 2, 4, 7, 8, 9, 10, drive not enabled, write back a documented mode) through the same
   operation under the experiment gate; an accepted code opens nothing.

## e) Enable and release as regular commands

User: "Enable is experiment-only, and there is no 'free the shaft' command - add these to be regular commands".

### Documented facts

- Enable: words 6, 7, 15 "at an interval of about 10ms. After writing, the motor can be enabled" (EN86 p12, reopened;
  ZH86 p12 and OP86 p9 per ledger).
- Status pairs: 6040=0 gives 6041 low bits 000; 6 gives 001; 7 gives 011; 15 gives 111 (EN86 p12, reopened).
- `2100` bit 4: "Motor enabling bit, 0: Enable, 1: Release" (EN86 p17, text; ZH86 p18, text: 0 使能, 1 释放).
- No page says which word frees the shaft. `6040=0` appears only as the status pair above. DI function 4 is labeled
  motor enabling with no behavior (D-28). Quick stop `15->11` is "Emergency stop" (EN86 p12, reopened).

### Current code

- `EnableGate` has only `CLOSED` and `ATTENDED_EXPERIMENT`: `include/MotorControlCAN/profiles/lichuan_c/Actions.h:166-171`.
- `EnableEvidence` needs a one-use trial identity, the exact reservation and operation, an expiry, a start record,
  a power-up shaft observation when the start reads enabled, and exact reviewed `6041`, `607A`, `60FF`
  (`Actions.h:235-258`; checks in `src/profiles/lichuan_c/Actions.cpp:740-816`).
- "Release has no API" (`Actions.h:57`); the console `motor-release` is a gated stub
  (`examples/common/ProbeConsole.cpp:168-171`). The common `ActionKind` has no RELEASE
  (`include/MotorControlCAN/ActionOperation.h:10-15`); RS has `ActionKind::RELEASE` and `prepareRelease`
  (`MotorControl-RS/include/MotorControlRS/ActionOperation.h:10`, `profiles/ess_rs/Actions.h:80`).

### Measured on the bench

- Enables: 30 retained records, 28 succeeded; 103 and 105 (2026-11-03, node 1) failed before the bit 10 fix and after
  a hand displacement. The night soak added 88 successful enables. So 116 successful enables, two specimens.
  *Correction, prompt 58 (2026-11-26):* this said "83" and "111". The night soak retains 88 enable captures, 83 with a
  `results.jsonl` row and 5 in the console-motion series `S0054`, `S0141`, `S0149`, `S0157` and `S0165`; by 2026-11-19
  the retained total is 177 ([reviewed record note](../records/lichuan_c_enable_mode1.md), which cites every one).
- Reports, power-up start (21 records): `8437`/`0001` in mode 1, then word 6 `8031`/`0011` (released), word 7
  `8033`/`0001`, word 15 `8437`/`0001`.
- Reports, start after a quick stop: from `8050`/`0011`, `4050`/`0014` or `C050`/`0015`; word 6 `x031` with the same
  monitor; word 7 `8033`/`0001` or `0033`/`0000`; word 15 `8437`/`0001` or `0037`/`0000`.
- Word 6 produced a `2100` release report on both drives in the power-up observations. The user
  turned node 1 freely after word 6 on November 3 and node 2 after `000B` on November 5.
- Trial 308 recorded `6064` changing from 1187 to 1194 to 1180. Counts cannot identify a mechanical
  cause or exclude displacement. In [P1](P1.md) a camera later saw +4.4 degrees before a new target (S57).
- S20 recorded node 2 enabled and halted (`1437`/`0000`). A power cycle followed. Later
  [trial 5991](2026-11-13_enable_fault_state.md) sent `6040=0` in open loop from `8033` and recorded `8050`/`0011`.

### Recommendation

Consult [P1](P1.md) and [drive actions](../drive_actions.md) for the controls on enable and release.
The earlier proposal to dispense with shaft evidence on the basis of status alone is withdrawn.
The subsequent uncertain release in S58 remains open. A reported release does not establish torque.

### Prompt steps

The following list was the November proposal. [Prompt 57](prompt_57.md) and [P1](P1.md) supply the later scope and results.

1. Library: `EnableGate::MEASURED`; `ActionKind::RELEASE`; `validateRelease`/`prepareRelease`; an enable start for a
   release this application recorded; `AxisSession::requestRelease`; console `enable` and `motor-release` made real.
2. Host tests: release admission matrix, wire bytes `2B 40 60 00 06 00 00 00`, completion, lost reply, refusal while
   moving or released, reference invalidation, enable after release, fences kept; `MEASURED` enable without trial
   identity; replays of 206, 2102 and 2201.
3. Bench: release from mode 1 idle after a completed move (drive report; one hand check if the user allows); release
   from the halted mode 3 report (`9437`/`0001`) and, if it recurs, from `1437`/`0000` (S20); re-enable after release
   with `6064` before and after word 7.
4. Docs: `docs/drive_actions.md` release section, D-17, prompt 30 report, coverage.

## f) Motion locked to the exact measured firmware

User: "Motion is locked to the exact measured firmware - we dont need this rule".

### Where the lock is

| Operation | Record field | Exact 8-value comparison |
| --- | --- | --- |
| Move | `MoveFirmware`, `include/MotorControlCAN/profiles/lichuan_c/Position.h:146-155`, `:179` | `src/profiles/lichuan_c/Position.cpp:179-184`, refusal `:381-385` |
| Velocity | `VelocityFirmware`, `Velocity.h:40-49`, `:57` | `src/profiles/lichuan_c/Velocity.cpp:54-59`, refusal `:203-207` |
| Homing | `HomeFirmware`, `Homing.h:31-40`, `:50` | `src/profiles/lichuan_c/Homing.cpp:61-66`, refusal `:193-197` |
| Enable | No firmware field; locked to a one-use trial, reservation, operation and expiry instead | `Actions.cpp:740-766` |

The eight values are `1000`, `1009`, `100A`, `1018:01..03`, `2000`, `2001` (`IdentityObservation`,
`include/MotorControlCAN/profiles/lichuan_c/Reads.h:173-189`). The bench arming lines carry them too
(`examples/s2_bench/BenchRoute.cpp:262-343`).

### Recommendation

Key records by model; report firmware; flag a mismatch.

- One helper, for example `compareIdentity(record, identity) -> IdentityMatch { SAME, FIRMWARE_DIFFERS, PRODUCT_DIFFERS }`.
- Product fields must match, or the preparation refuses: device type `1000`, vendor `1018:01`, product `1018:02`, and
  model code `2000` against the selected model. A different product is not a firmware update.
- Firmware fields may differ: `1009`, `100A`, `1018:03`, `2001`. The operation proceeds, the context keeps
  `FIRMWARE_DIFFERS` and the observed identity, and the terminal result and console output say "unqualified firmware".
- What still protects a different firmware: every fresh-state admission, the acceptance-absent rule, the completion
  rule, deadlines, the run's own stop and the uncertainty rules. Risk to state plainly: a firmware with another status
  dialect can make the record's signals wrong; a move then ends at its deadline with completion not observed, and a
  velocity run's running check fails. Both end with a stop request, not silent motion.
- Record the user's decision of 2026-11-12 in a decision file, because it changes the "per-firmware qualification"
  rule the docs repeat.

### Prompt steps

1. Library: the helper; an `identityMatch` field in move, velocity and home contexts; replace the three refusals.
2. Host tests: each of the eight fields changed alone (four refuse, four flag); the flag reaches the terminal result;
   a flagged success never reads as qualified.
3. Console and docs: a `firmware_match` field in motion results; coverage, `docs/position_parameters.md`,
   `docs/velocity.md`, `docs/homing.md`, Q01 note.
4. Bench: nothing new on this fixture (one firmware). Run the short regression when a second firmware arrives.

## g) Loading measured records from the console

User: "The console can't load the measured records motion needs - add this functionality".

### Today

- Firmware code builds `MoveEvidence`, `VelocityEvidence`, `HomeEvidence` and `EnableEvidence` and calls
  `ProbeMotion::setMovePrerequisites`, `setVelocityPrerequisites`, `setHomePrerequisites`, `setEnablePrerequisites`
  (`examples/common/ProbeMotion.h:136-184`).
- The shared console refuses on purpose: "velocity qualification" and "home qualification" are gated entries, "No
  console-created qualification" (`examples/common/ProbeConsole.cpp:258-268`; prompt 42 report: install/revoke shapes
  stay caps-only).
- The bench image already loads records from text: the `Y` (ARM_MOVE) and `B` (ARM_VELOCITY) lines carry the record
  number, signals, completion rule, base, layout, rpm, ramps and the eight identity values
  (`examples/s2_bench/BenchRoute.cpp:292-343`, `:376-378`). `BenchConsole::arm` turns them into evidence and calls the
  setters (`examples/s2_bench/BenchConsole.cpp:335-470`). This is the precedent.

### Recommendation

Keep the library API primary. Add a pure record codec to the Lichuan profile and thin console routes in the example.

- Library (pure C++11, bounded, no I/O): a `MotionRecord` value type (record id, model, the identity it was measured on,
  and per-capability sections: move signals and rule and base; velocity layout, start/stop facts, stop kind, forward and
  reverse range; enable facts; mode transitions; ramp law), plus `parseMotionRecord`, `formatMotionRecord`,
  `validateMotionRecord` and converters to the existing evidence structs.
- Text format: one ASCII line per capability, `key=value`, at most 255 characters, a CRC-32 at the end against
  transcription errors (not a security check). For example:
  `rec 3 move model=cl86c id=00040192/0C/20/00001000/1/0/0400/0200 accept=sw:1000/1000 done=mon:0001/0001 rule=absence base=actual crc=…`
- Validation on load: grammar, every range (rpm 1..3000, ramps 1..2000, nonzero masks, known enums), known model,
  nonzero and unique id, CRC, a fixed capacity per axis. Loading never moves anything.
- Use: `record use ID` acquires a fresh identity and state read, compares the identity as in (f), and calls the
  existing setters, as `BenchConsole::arm` does.
- Storage: volatile by default. `record save` and `record restore` only on explicit command, through an application
  storage hook: NVS on ESP-IDF, Preferences on Arduino, a file on native. No automatic restore at boot. The core never
  persists anything.
- Reviewed records live in the repository (for example `docs/records/`), produced by a script from retained bench
  evidence and reviewed like the ledger.

### Prompt steps

1. Library: `MotionRecord`, codec, validation, converters; Doxygen.
2. Example: `record load|show|list|forget|use|save|restore`; the storage hook with NVS, Preferences and file versions;
   the same semantics on Arduino, IDF and native.
3. Host tests: round trip; every refusal; CRC mismatch; oversize line; duplicate id; load then use through the fake
   owner; a fake storage hook; identity mismatch flagged.
4. Script: build a record from bench records (move from 121/213/413/411/708; velocity from rounds 7 to 12 and the night
   soak), with review notes.
5. Bench: load a record from the console and run a short move and velocity regression on both nodes.

## h) Roadmap coverage

The November roadmap predated the [archived prompt sequence](../prompts/archive/v2/README.md).
The [driver plan](../prompts/driver/PROGRESS.md) now tracks the remaining evidence.

| Request | Later work and limits |
| --- | --- |
| a, b | [Ladder trials](2026-11-13_velocity_limits_and_fault_recovery.md) measured selected targets. [P2](P2.md) keeps the forward record closed. Reverse remains unqualified. |
| c | [Unit review](2026-11-13_units_reaudit.md) and [prompt 60](prompt_60.md) separate host conversion from measured behavior. |
| d, e, f | [Prompt 57](prompt_57.md) covers drive actions and identity handling. [P1](P1.md) retains the outstanding enable and release observations. |
| g | [Prompt 58](prompt_58.md) covers record handling. Loading a record does not extend its evidence. |
