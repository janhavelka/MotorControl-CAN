# 03 — Typed reads, identity and capabilities

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 02b. EP-G03 and EP-G04 gate interpretations, not the reads themselves. Owns EP-D12,
EP-D13, EP-D23, EP-D24, EP-D27 and EP-D33.

## Work

1. Identity (`prepareIdentity`, `nextRead`, `advanceRead`, `getIdentity`): `1000`, `1008` (segmented, five
   bytes; EP-D33: EPAN p59 names only the data recorder as segmented), `1018:01-04`, `2100:01` (UNSIGNED64
   full serial, p128; generated once 02 extends `TYPE_CODES`), `2010`
   active fieldbus (0 none, 1 CANopen, 2 EtherCAT; p127), `200A` bit rate in use (p127), `2000` node ID, `6502`
   supported modes (default 0x000003A5, p257) and `60E3` supported homing methods (p244). Publish raw words plus
   the documented split: `1018:02` high word hardware version, low word application number; `1018:03` high word
   software version, low word application version (EPFW p75). Identity compares these fields; a composed word
   such as 0x61500000 or 0x01800000 is a derived illustration only. In the bootloader state only `1000`, `1008`,
   `1018:01-04`, `1F50`, `1F51` and `1F56` are accessible (EPAN p48); aborts of the other reads in that state are
   reported with that state, not as a mismatch.
2. Identity outcomes. The outcomes CONFIRMED, UNCONFIRMED and CONTRADICTED, admission by outcome, the
   vendor-object rule, the motion rule, the stop exemption and the bootstrap Enter Pre-operational are prompt 57's
   Identity policy, unchanged (execution contract "Identity and applicability"). This stage supplies the
   references per order-number row, each with its DOCUMENTED or MEASURED basis, and the candidate keys:
   - vendor `1018:01` = 0xFB (EPFW p74);
   - `1018:02` high word = the row's hardware version (0x6150 for 541718; EPRN p1) and low word = application
     number 0x0000 (EPFW p75; EPRN p1);
   - `1018:03` low word = application version 0x0000, as for every standard firmware (EPFW p75; EPRN p1; EPEDS).
     A non-zero application number or version is custom firmware and matches no reference;
   - `1000` = 0x00020192 (p68) and `2010` = 1 (p127).
   The software version (`1018:03` high word) is firmware identity: it is reported and selects only item 3's
   gates. An undecided field is never a non-match. 534130, 541718 and 628094 share 0x6150 (EPRN p1), so a match
   among declared candidates is UNCONFIRMED: the result names every matching row and admission follows the
   declaration. A match never upgrades `exactModel`. Requested HALT and QUICK_STOP stay admitted under every
   refusal, with route, generation and source-state checks still applied; Disable operation, Shutdown and every
   NMT command are not exempt. The holder is an application record keyed to binding, generation and server
   session. Invalidators: boot-up, NMT reset, bus-off or controller restart, rebinding, a configuration-generation
   change, a contradicting read. `1000` = 0x0000012E or `1018:03` = 0x00000000 is the program-stopped state with
   the bootloader active (EPAN p48, Tables 4-32 and 4-33): identity reports it as its own state, it refuses all
   dependent work, and the profile never writes `1F51` to leave it. Record EP-D12 (60/20 order numbers listed only
   in EPFC/EPAN) as row applicability inferred from the shared hardware word. IDX words 0x6751/0x6650 select no
   EPOS4 row (EP-D24, EP-G10).
3. Firmware gates (no firmware lock; execution contract "Identity and applicability"). The read software version
   selects only these documented lower-firmware gates. A version at or above a gate passes it (0x0161 and values
   between releases included). Below a gate, only that gate's operations refuse, before TX, naming the gate:

   | Gate | Operations refused below it | Evidence |
   | --- | --- | --- |
   | 0x0130 | CSP | EPRN p8 |
   | 0x0140 | CSV; gear `3003`; current-threshold homing methods; `60A9` prefixes 0xFF..0xFD; software-limit protection claimed while unreferenced (inactive then below 0x0140) | EPRN p7 |
   | 0x0150 | Dual loop; `60A9` prefixes 0xFC..0xFA; encoder index supervision | EPRN p6 |
   | 0x0160 | LSS (stage 10); STO state display, inferred to be `3202` | EPRN p5; EPAN p49 |
   | 0x0170 | `1029`; `6067`/`6068` in PPM/HMM; `30A1:09`; `30A2:05`; `30A1:02` in its current unit; SSI homing with a virtual index; the node-ID 255 default after restore (stage 10); inferred from the wording: `2201`, `3201:04`, `3203:01` and encoder index type 3 | EPRN p4; EPFW pp168, 289 |
   | 0x0180 | `605D`; `607C`; `60B2` in CSV; HALT in HMM and targets staged while disabled (the halt-in-homing and disabled-state target fixes) | EPRN p3; EPFW p288 |

   Touch probe and the analog set value (0x0160) are excluded anyway. Every value other than 0x0180 (0x0181 on a
   non-Micro row and later releases such as 0x0190 included) runs under the 0x0180 row with "firmware unqualified"
   and the declared and observed identities in every result. An unread `1018:03` refuses only gated operations
   and names the missing read. EP-D13 (minimum firmware 0x0110 on EPAN pp49, 73 versus 0x0140 on p138) gates
   nothing; EPRN does, and the first edition for 534130 and 541718 is 0x0110 (EPRN p1).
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
10. Console routes `epos4 read identity|config|state NODE` through the same APIs, with API/CLI parity tests, once
    stage 11 item 1 unblocks the `epos4` console (S4's read path profile-neutral). Until then they stay Blocked; the API and
    owner-backed application tests carry this stage.

## Deliver

`include/MotorControlCAN/profiles/maxon_epos4/Reads.h`, `State.h` and sources; read plans from the generated
objects; `test/maxon_epos4_reads_test.cpp` and `test/maxon_epos4_identity_test.cpp`; owner-backed application
cases (console cases when unblocked); coverage rows naming the consumed identity, holder and invalidators; CLI map
and Doxygen updates; report `docs/reports/maxon_epos4_canopen_03.md`. Lichuan's `ReadPlan.h`, `StatusLayout` and
`IdentityWidths` are structural examples only (canopen_shared 01 never-reuse list).

## Acceptance

Tests cover exact read plans, the segmented `1008` upload and raw retention of unknown values and reserved bits.
Identity tests: the correct label with wrong (another family's server), missing, unmatched and stale (after
boot-up or rebinding) identity refuses vendor-object downloads and every changing request with
nothing sent, stops exempt; each reference field mismatching (wrong
vendor, wrong hardware word, application number non-zero, application version non-zero, `2010` = 2, IDX words);
the 0x6150 collision UNCONFIRMED and admitted by the declaration with every matching row named; the admission
predicate keeps a requested QUICK_STOP and HALT admitted under CONTRADICTED and refuses Disable operation,
Shutdown and an NMT command; the bootloader state refused as its own state. Firmware tests: each gate's value
minus one refused and the gate value admitted for that gate's operations only; 0x0110 and 0x0180; 0x0161 passing
the 0x0160 gate; 0x0181 and 0x0190 on a 0x6150 row admitted as firmware unqualified with both identities and no
gate; an unread `1018:03` refusing only gated operations and naming the missing read. Also no publication on
malformed or partial sequences, wrong-generation and stale events, deadline cutoff, zero feedback without a main
sensor, and that no read writes anything. Identity never selects a profile or row. Run focused tests, quick
verification and exact-commit CI (public API). Hardware NOT RUN; EP-G03/EP-G04 stay open.
