# 07 — Homing, software limits and limit inputs

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Item 7a (limit admission) needs only 03 and lands, tested, in its own commit right after 03
and before 05's first move route. Items 1-8 need 03-05, the 08b input facts and a stop path for both route states
(item 3). Owns EP-D10 and EP-D25. Review the original method figures (EPFW pp31-36), not only the extracted prose.
[Prompt 77](../../archive/v2/77_switch_ready_homing_limits.md) owns the protocol-neutral wiring declarations, limit admission
and outcome names; this stage supplies EPOS4's facts.

## Work

1. Method table from `6098` (INTEGER8, default 7, Backup YES) and `60E3` (EPFW pp232, 244-249): 37 actual
   position; 34 and 33 index positive/negative; 27 and 23 home switch negative/positive; 18 and 17 positive and
   negative limit switch; 11 and 7 home switch with index; 2 and 1 limit switch with index; -1 to -4 current
   threshold (mechanical end stop) with or without index. Every other value rejects before TX. Method numbers
   are profile-local (principles CP-D13, CP-D14); no common numeric method enum. For each method record
   direction, required inputs, index need (hardware index or a virtual SSI index, pp31, 156), approach and
   departure speeds, the offset move and the final coordinate, from the figure. Firmware gates (03 item 3):
   current-threshold methods -1 to -4 need 0x0140 (EPRN p7). Index methods 34, 33, 11, 7, 2, 1, -1 and -2 with
   an SSI main sensor use the virtual index (p31, p232 note [a]) and need 0x0170 ("SSI encoder: Homing methods
   with (virtual) index added", EPRN p4); below 0x0170 they reject before TX for an SSI main sensor.
2. Homing parameters, read before admission and set only through this stage's typed settings: `6099:01` switch
   search speed (default 100) and `6099:02` zero search speed (default 10) in velocity units; `609A` homing
   acceleration (default 1000 rpm/s); `30B0` home position; `30B1` home offset move distance; `30B2` current
   threshold in mA (default 500); `607C` home offset from firmware 0x0180 (EPRN p3) (pp181-182, 227, 233-234).
   `30B0` and `607C` hold the same value and writing one changes the other (p227). EP-D10: the sign and meaning
   of `607C` against the CiA 402 home offset are not demonstrated; expose it as the EPOS4 object, not a common
   offset.
3. HMM sequence (`prepareHome`, `nextHome`, `advanceHome`, `getHomeReference`). Write preflight and one deadline
   per 04 item 2.
   - Prerequisites: `6061` = 6, Operation enabled, an admitting identity outcome (prompt 57, 03 item 2), the
     method's firmware gates (03 item 3 and item 1), inputs read, and item 6's input rules.
   - Start edge: 0x001F (bit 4 rising edge, EPFW p29; EPAN p140). The start needs a predecessor: the latest
     acknowledged `6040` under the current reservation is exactly 0x000F (bit 4 = 0, bit 8 clear), then a fresh
     report. 0x011F after 0x001F is no new edge. A homing operation never writes 0x000F to make a predecessor.
     After its own completed or error report, from a fresh Operation-enabled report with the halt state CLEAR and
     no stop admitted since the start, it sends the clear word 0x000F, and that acknowledged word re-establishes a
     predecessor. After a stop no clear word is sent: from Quick stop active 0x000F is transition 16, and after a
     halt it would release the halt. EPAN Table 7-64 also lists 0x000F among the words that stop homing, while
     EPFW p29 defines only the 0 to 1 edge, so 0x000F is never used as the stop.
   - Halt and quick stop words come from 04 item 1a: `HALT` 0x010F from a fresh Operation-enabled report (refused
     below 0x0180, 04 item 5), `QUICK_STOP` 0x000B or 0x010B. EPAN p140 prints 0x011F as "Halt homing"; this
     profile does not send it, because from a bit-4-clear predecessor 0x011F is a rising edge with halt set.
   - Status bits 13/12/10 (p30): 0/0/0 in progress, 0/0/1 interrupted or not started, 0/1/x completed, 1/0/x
     error. Only a transition into "completed" after this start counts; a pre-existing attained state never does.
     A `6098` change during homing takes effect at the next start (p232).
   - Homing, methods 37 and -1 to -4 included, is a host-ended run per canopen_shared 02 "Timed runs". A
     caller-supplied latest interruption time takes the duration's place; a travel bound from observations no
     older than a caller-supplied age may interrupt earlier. The stop budget, the transfer cap at the stop due
     time and the stop path for both route states (as in 06 item 3) are checked before the first changing TX.
     The declared stop's fallback deadline also covers an early interruption with an upload pending.
4. Method 37 hazard (EP-D25): "If the operation is enabled, the axis will move first with the defined Home offset
   move distance and consider then this point as reference" (p35). Admit method 37 as a motion operation with
   `30B1` read and bounded by the caller, never as a motionless set-position. The disabled-state variant ("the Home
   position will be taken immediately") has no documented start sequence in a disabled state; keep it unsupported
   until EP-G08 or a vendor statement establishes one. Methods -1 to -4 drive into a mechanical end stop until the
   averaged current exceeds `30B2`; they need an end-stop fixture and a caller current bound (EP-G08).
5. Reference publication: on completion read `6064`, `30B0` and statusword bit 15 (position referenced) in one
   evidence set; publish a new reference generation with the read home position, never an assumed zero. Bit 15 is
   cleared by a counter overflow or sensor error (p216). A stop, error or uncertain trigger invalidates position
   confidence and keeps any remaining stop obligation (`needsStop`); a lost start is never reissued.
6. Interactions: software position limits `607D` are inactive during homing (p227), and below firmware 0x0140
   also while the axis is unreferenced (EPRN p7); limit-switch functions raise 0x8A80/0x8A81 with the fault
   reaction except during homing, and the "without error" functions 24/25 are for homing only (pp190, 280);
   touch probe and homing cannot run together, and homing clears touch-probe states (p238). The position window
   for HMM needs firmware 0x0170 (EPRN p4). A method's switch must be assigned and declared connected under prompt
   77's homing input rules; never reassign or disable a limit to make homing pass.
7. Limit inputs for prompt 77: default functions DigIn1 negative limit, DigIn2 positive limit, DigIn3 home switch,
   DigIn4 general purpose D, high-speed inputs none (p189); polarity default 0, high active (p188); inputs are
   logic or PLC level by DIP 8 (EPHW pp43, 63-64). An unconnected input does not disable its configured function;
   what an open input reads depends on wiring and the DIP 8 level and stays a fixture fact. Read `3142`, `3141`
   and `60FD` and report the facts; never reassign or disable a limit to make homing pass.

7a. Limit admission: a pure predicate over 03's fresh `3142`, `3141`, `60FD` and `607D:01/02` reads with item 7's
    EPOS4 input facts and prompt 77's policy (prompt 77 item 2). An assigned limit that reads active, a stale
    read or an undecodable assignment refuses before TX with the terminal named; both directions refuse until the
    direction facts are measured. The input guard is on by default and settable per axis; an admitted result
    names a guard that was off. Stops are never refused. Prompt 77's host travel guard for velocity is optional,
    settable and off by default. The predicate performs no I/O and no write. It lands in its own commit right
    after 03 and before 05's first move route; 05, 06 and 09b consume it, and item 3 uses it for homing.

8. Software limits `607D:01/02` (I32, default 0/0 disabled) as typed settings with readback; a violation raises
   0x8A82 (p280). They are drive facts, separate from host soft limits in `AxisConfig`. 05 item 10 applies them
   to PPM targets (EP-D31).

## Deliver

`Limits.h/.cpp` with item 7a's predicate and its test in its own commit; `Homing.h/.cpp` with
`HomePrerequisites`, `HomeContext` and the method table; `test/maxon_epos4_homing_test.cpp`; the EPOS4 rows of
prompt 77's limit facts; owner-backed application and `epos4 home` console routes with parity tests once stage 11
item 1 unblocks the console (Blocked until then); coverage and
the homing guide; report `docs/reports/maxon_epos4_canopen_07.md`. Lichuan's `Homing` and its method gates are a
sequencing example only.

## Acceptance

Item 7a's commit tests an active, stale and undecodable input, both directions refused before the direction facts
exist, guard-off reporting and admitted stops; each consumer (05, 06, 09b, homing) tests its refusal with zero TX.
Homing tests cover every method's admission row, rejected methods (3-6, 8-10, 12-16, 19-22, 24-32, 35, 36 and
others), the firmware gates (-1 to -4 below 0x0140, SSI index methods below 0x0170, `607C` before 0x0180, `HALT`
in HMM before 0x0180), the start edge and its predecessor (no start without an acknowledged 0x000F; the clear word
sent only after a completed or error report with no stop admitted, never after a stop), a stale attained state,
interruption by halt and quick stop, homing error, a lost start without reissue, method 37 admitted only as motion
with a bounded `30B1`, the disabled variant refused, current-threshold methods refused without an end-stop
declaration, reference publication from read values only and invalidation after any non-completed outcome. The
timed-run tests of 06 apply with the latest interruption time in place of the duration: an interruption time that
no longer fits with the stop budget, a lost start reply, an observation in flight near the interruption time,
service resuming after it, a queue-pressured stop, and a homing refused without a stop path. Write preflight (each
withheld write gives zero changing TX) and cumulative delay before the start word (no start TX). Run focused
tests, quick verification and exact-commit CI. Physical homing needs EP-G08's fixture; hardware NOT RUN.
