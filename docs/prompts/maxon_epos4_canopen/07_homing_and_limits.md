# 07 — Homing, software limits and limit inputs

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 03-05 and the 08b input facts. Owns EP-D10 and EP-D25. Review the original method
figures (EPFW pp31-36), not only the extracted prose. [Prompt 77](../77_switch_ready_homing_limits.md) owns the
protocol-neutral wiring declarations, limit admission and outcome names; this stage supplies EPOS4's facts.

## Work

1. Method table from `6098` (INTEGER8, default 7, Backup YES) and `60E3` (EPFW pp232, 244-249): 37 actual
   position; 34 and 33 index positive/negative; 27 and 23 home switch negative/positive; 18 and 17 positive and
   negative limit switch; 11 and 7 home switch with index; 2 and 1 limit switch with index; -1 to -4 current
   threshold (mechanical end stop) with or without index. Every other value rejects before TX. Method numbers
   are profile-local (principles CP-D13, CP-D14); no common numeric method enum. For each method record
   direction, required inputs, index need (hardware index or a virtual SSI index, pp31, 156), approach and
   departure speeds, the offset move and the final coordinate, from the figure.
2. Homing parameters, read before admission and set only through this stage's typed settings: `6099:01` switch
   search speed (default 100) and `6099:02` zero search speed (default 10) in velocity units; `609A` homing
   acceleration (default 1000 rpm/s); `30B0` home position; `30B1` home offset move distance; `30B2` current
   threshold in mA (default 500); `607C` home offset from firmware 0x0180 (pp181-182, 227, 233-234). `30B0` and
   `607C` hold the same value and writing one changes the other (p227). EP-D10: the sign and meaning of `607C`
   against the CiA 402 home offset are not demonstrated; expose it as the EPOS4 object, not a common offset.
3. HMM sequence (`prepareHome`, `nextHome`, `advanceHome`, `getHomeReference`): `6061` = 6, Operation enabled,
   matched row and firmware, inputs read; controlword 0x001F (bit 4 rising edge) starts and 0x011F halts (EPAN
   p140).
   Status bits 13/12/10 (p30): 0/0/0 in progress, 0/0/1 interrupted or not started, 0/1/x completed, 1/0/x error.
   Only a transition into "completed" after this start counts; a pre-existing attained state never does. A
   `6098` change during homing takes effect at the next start (p232). Halt behavior in homing changed in firmware
   0x0180 (EPRN p3): halt during homing below 0x0180 stays gated.
4. Method 37 hazard (EP-D25): "If the operation is enabled, the axis will move first with the defined Home offset
   move distance and consider then this point as reference" (p35). Admit method 37 as a motion operation with
   `30B1` read and bounded by the caller, never as a motionless set-position. The disabled-state variant ("the Home
   position will be taken immediately") has no documented start sequence in a disabled state; keep it unsupported
   until EP-G08 or a vendor statement establishes one. Methods -1 to -4 drive into a mechanical end stop until the
   averaged current exceeds `30B2`; they need an end-stop fixture and a caller current bound (EP-G08).
5. Reference publication: on completion read `6064`, `30B0` and statusword bit 15 (position referenced) in one
   evidence set; publish a new reference generation with the read home position, never an assumed zero. Bit 15 is
   cleared by a counter overflow or sensor error (p216). A stop, error or uncertain trigger invalidates position
   confidence and keeps any remaining stop obligation; a lost start is never reissued.
6. Interactions: software position limits `607D` are inactive during homing (p227); limit-switch functions raise
   0x8A80/0x8A81 with the fault reaction except during homing, and the "without error" functions 24/25 are for
   homing only (pp190, 280); touch probe and homing cannot run together, and homing clears touch-probe states
   (p238). The position window for HMM needs firmware 0x0170.
7. Limit inputs for prompt 77: default functions DigIn1 negative limit, DigIn2 positive limit, DigIn3 home switch,
   DigIn4 general purpose D, high-speed inputs none (p189); polarity default 0, high active (p188); inputs are
   logic or PLC level by DIP 8 (EPHW pp43, 63-64). An unconnected input does not disable its configured function;
   what an open input reads depends on wiring and the DIP 8 level and stays a fixture fact. Read `3142`, `3141`
   and `60FD` and report the facts; never reassign or disable a limit to make homing pass.
8. Software limits `607D:01/02` (I32, default 0/0 disabled) as typed settings with readback; a violation raises
   0x8A82 (p280). They are drive facts, separate from host soft limits in `AxisConfig`.

## Deliver

`Homing.h/.cpp` with `HomePrerequisites`, `HomeContext` and the method table; `test/maxon_epos4_homing_test.cpp`;
the EPOS4 rows of prompt 77's limit facts; owner-backed application and `epos4 home` console routes with parity
tests; coverage and the homing guide; report `maxon_epos4_07.md`. Lichuan's `Homing` and its method gates are a
sequencing example only.

## Acceptance

Tests cover every method's admission row, rejected methods (3-6, 8-10, 12-16, 19-22, 24-32, 35, 36 and others),
the start edge, a stale attained state, interruption by halt and quick stop, homing error, a lost start without
reissue, method 37 admitted only as motion with a bounded `30B1`, the disabled variant refused, current-threshold
methods refused without an end-stop declaration, `607C` gated before 0x0180, reference publication from read
values only and invalidation after any non-completed outcome. Run focused tests, quick verification and
exact-commit CI. Physical homing needs EP-G08's fixture; hardware NOT RUN.
