# 03 — Typed reads, identity and capabilities

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 02b. EP-G03 and EP-G04 gate interpretations, not the reads themselves. Owns EP-D12,
EP-D13, EP-D23, EP-D24 and EP-D27.

## Work

1. Identity (`prepareIdentity`, `nextRead`, `advanceRead`, `getIdentity`): `1000`, `1008` (segmented, five
   bytes), `1018:01-04`, `2100:01` (UNSIGNED64 full serial, p128; ungenerated until 02's type decision), `2010`
   active fieldbus (0 none, 1 CANopen, 2 EtherCAT; p127), `200A` bit rate in use (p127), `2000` node ID, `6502`
   supported modes (default 0x000003A5, p257) and `60E3` supported homing methods. Publish raw words plus the
   documented split: `1018:02` high word hardware version, low word application number; `1018:03` high word
   software version, low word application version (EPFW p75). The 0x61500000/0x01800000 composition stays
   `inferred` until EP-G03.
2. Row matching. A binding declares its order-number row. Identity checks the read against it: vendor 0xFB,
   hardware word of the row (0x6150 for 541718), application number 0x0000, `2010` = 1. A mismatch refuses
   dependent work; a match never upgrades `exactModel`, because 0x6150 is shared by 534130, 541718 and 628094
   (EPRN p1). Record EP-D12 (60/20 order numbers listed only in EPFC/EPAN) as row applicability inferred from the
   shared hardware word. IDX words 0x6751/0x6650 select no EPOS4 row (EP-D24, EP-G10).
3. Firmware features from the read software word with a matched row, as a small table: `605D`, `607C`, `60B2` in
   CSV and the halt-in-homing and disabled-state target fixes from 0x0180; `1029`, the PPM/HMM position window
   and node-ID 255 default from 0x0170; LSS from 0x0160 (EPRN pp3-4; EPAN p49). EP-D13 (minimum firmware 0x0110 on
   EPAN pp49, 73 versus 0x0140 on p138) does not gate features; EPRN does. Unknown, lower or 0x0181 firmware on a
   0x6150 row keeps the dependent operations gated.
4. Configuration (`prepareConfig`, `getConfig`), raw-preserving, grouped by owner stage: mode `6060`/`6061`
   (`6060` Backup YES, so a saved mode returns at boot, p220); motor type `6402` (1 brushed DC, 10 EC sinusoidal,
   11 EC block, p256); motor data `3001`; axis and sensor configuration `3000` (including `3000:05` main-sensor
   resolution in inc/rev, p144); gear `3003`; units `60A8`-`60AA`; `6076`; speed and acceleration limits `6080`,
   `607F`, `60C5`; following error `6065`-`6068`; software limits `607D`; option codes `605A`-`605E`, `6007`;
   heartbeat `1016`, `1017`, `1029`; I/O `3141`, `3142`, `3151`, `60FD`, `60FE`; brake `3158`; standstill `30E0`;
   homing `6098`, `6099`, `609A`, `30B0`-`30B2`, `607C`; interpolation `60C2`; PDO records. Setters belong to their
   stages; this stage reads only.
5. State (`prepareState`, `getStateBlock`): `6041` through 02's decoder, with bit 7 warning, bit 9 remote (NMT
   Operational, p216), bit 11 internal limit (mode-dependent cause list, p216), bit 15 referenced to home (cleared
   on counter overflow or sensor error); mode bits 10/12/13 interpreted only with a `6061` read in the same
   evidence set. Feedback `6064`, `6062`, `606C`, `30D3:01` (5 Hz average), `6077` and `30D2:01` (per mille of
   `6076`), `30D1:01/02` and `30D0` (mA), `60F4` following error, `2200:01` supply (0.1 V), `3201:01`
   power-stage temperature (0.1 degC), `3202:01` STO input state (p211), `603F` last error, `1001` error
   register. Each value carries acquisition time and node epoch; a stale value is flagged, never zeroed.
6. EP-D27 and feedback validity: `6064` and `606C` read 0 when no main sensor is configured (pp221, 223), and the
   product page's "without sensor" option is not documented per mode. A zero position or velocity is position or
   velocity evidence only with a read sensor configuration that has a main sensor. `6077` has no torque meaning
   while `6076` is 0, its default until motor data are set (pp148, 224).
7. Error history `1003` (five entries, bit 31 marks a warning, p69) is read only through its reviewed read effect;
   writing 0 to `1003:00` is a separate explicit operation named after the manual's object, never part of a
   read, fault reset or recovery.
8. EMCY and network observations: decode EMCY per 02 and attach the EPFW pp265-281 code, reaction letter ("a"
   Abort connection, "d" always disable, position clear) and the documented recovery text from the optional
   catalogue. Boot-up and heartbeat states update `NmtState`; it stays separate from the CiA 402 state and from
   statusword bit 9, and an inconsistency between them is retained, not resolved.
9. Capabilities: the caller supplies `Capabilities` per configuration with readback evidence; the profile infers
   none. `motor` from `6402` (1 BRUSHED_DC, 10/11 BLDC); `feedback` from the configured main sensor (ENCODER) or
   Hall-only (HALL, no position); `position`/`velocity` only with a main sensor; `torque` false until stage 09b
   admits CST with `6076` non-zero; `holdingBrake` only with a `3151` output set to 24 and a declared brake;
   `calibrationRequired` false (transition 3's current offset calibration is automatic, EPFW p15). An unsupported
   request returns `UNSUPPORTED` with the `CAPABILITY` detail before admission.
10. Console routes `epos4 read identity|config|state NODE` through the same APIs, with API/CLI parity tests.

## Deliver

`include/MotorControlCAN/profiles/maxon_epos4/Reads.h`, `State.h` and sources; read plans from the generated
objects; `test/maxon_epos4_reads_test.cpp` and `test/maxon_epos4_identity_test.cpp`; owner-backed application and
console cases; coverage, CLI map and Doxygen updates; report `maxon_epos4_03.md`. Lichuan's `ReadPlan.h`,
`StatusLayout` and `IdentityWidths` are structural examples only (canopen_shared 01 never-reuse list).

## Acceptance

Tests cover exact read plans, the segmented `1008` upload, raw retention of unknown values and reserved bits,
row mismatch refusal (wrong vendor, wrong hardware word, application number non-zero, `2010` = 2, IDX words),
firmware feature gating on every boundary (0x015F, 0x0160, 0x016F, 0x0170, 0x017F, 0x0180, 0x0181 on a 0x6150
row), no publication on malformed or partial sequences, wrong-generation and stale events, deadline cutoff,
zero feedback without a main sensor, and that no read writes anything. Identity never selects a profile or row.
Run focused tests, quick verification and exact-commit CI (public API). Hardware NOT RUN; EP-G03/EP-G04 stay open.
