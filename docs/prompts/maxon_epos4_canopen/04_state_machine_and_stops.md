# 04 — State machine, enable, release, stops and fault reset

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 03. Owns EP-D21, EP-D26, the EPOS4 S3 shape and the S8 decision. EP-G05 and EP-G07
gate qualification, not implementation.

## Work

1. Device control commands from EPFW pp14-16, written as whole words with mode bits clear unless a mode stage
   owns them; never read-modify-write a cached controlword. EP-D21: the command table lists "14, 15" for fault
   reset, but 14 is the automatic end of the fault reaction; use 15.

| Command | Word | Transitions (EPFW p16) |
| --- | --- | --- |
| Shutdown | 0x0006 | 2, 6, 8 |
| Switch on | 0x0007 | 3 |
| Switch on and enable operation | 0x000F from Ready to switch on | 3, then 4 automatically |
| Enable operation | 0x000F | 4, 16 |
| Disable operation | 0x0007 | 5 |
| Disable voltage | 0x0000 | 7, 9, 10, 12 |
| Quick stop | 0x000B | 11 (the p15 state table also names it for 7 and 10, CP-D10) |
| Fault reset | 0x0080 after a word with bit 7 = 0 | 15 |

2. Sequencing. "A new state transition must not be initiated before the previous one is completed and the
   Statusword is changed accordingly" (p14), and EPAN p141 asks for at least 1 ms between controlword commands and
   before a statusword check. Apply both: the 1 ms is a host minimum, never a completion condition, and neither
   source gives a maximum (EP-D26). State-change latency includes the current offset calibration of transition 3
   (p15), the brake opening time `3158:02` on enable (p194) and standstill waits per `30E0` on transitions out of
   Operation enabled and from Fault reaction active (pp185-187; defaults 30 velocity units, 2 ms, 1000 ms;
   0xFFFFFFFF disables detection). The caller supplies one deadline per operation; no fixed constant is derived.
   Expiry is `DEADLINE` with `UNKNOWN` execution of the last unconfirmed word.
3. Enable (`prepareEnable`): from Switch on disabled send 0x0006, observe Ready to switch on, send 0x000F,
   observe Operation enabled (EPAN pp140-146). Prerequisites in one evidence set: matched row and firmware, no
   fault, `6061` equal to the caller's intended mode, STO inputs powered (`3202:01`; the power stage enables only
   with both STO inputs powered or the idle connector, EPHW pp36, 66; 0x8A88 if STO drops while enabled, p280),
   brake and standstill configuration read, NMT state recorded. Enable never selects a mode: `6060` is Backup YES,
   so the saved mode returns at boot (p220). A controlword write aborted with 0x0F00FFC0 "wrong NMT state" is
   `PROTOCOL_REJECTED`; the profile never sends NMT Start to make it pass (principles CP-D25). Input function 27
   "Drive enable" enables or clears faults from a wired input (p190): report an assignment in `3142` as an
   external control path. Never enable to prepare a stop, reset or homing.
4. Release (`prepareRelease`): read `605B` and `605C` first. Disable voltage from Operation enabled (transition
   9) and Shutdown (transition 8) both stop "according to Shutdown option code" (p15; CP-D26). With `605B` = 0,
   the default, the power stage switches off without a ramp, so a moving axis coasts. Disable operation
   (transition 5) uses `605C` (default 1, slow-down ramp, then disable). With a configured holding brake, torque
   stays until the coupling time `3158:01` passes (p194). The preparation names the read reaction (`COAST` or
   `RAMP_THEN_DISABLE`) in its evidence. Releasing a moving axis needs an explicit, settable caller policy that
   names that reaction; the default refuses without current stationary evidence.
5. Stops use a profile-local `StopKind` named after the manual, not Lichuan's enum:
   - `HALT`: controlword bit 8 in PPM, PVM and HMM only; it is reserved in CSP/CSV/CST (p215). PPM halt stops
     "with Profile deceleration" (p23); `605D` selects slow-down or quick-stop ramp from firmware 0x0180 (p218).
     The drive stays in Operation enabled. Controller evidence: bit 10 with halt = 1 means velocity 0 in PPM and
     PVM (pp24, 27); in HMM the bit 13/12/10 table (p30). Before 0x0180, halt outside PPM stays gated.
   - `QUICK_STOP`: transition 11 with `605A` = 6, the only allowed value: quick-stop ramp `6085`, then stay in
     Quick stop active, enabled and holding torque (p217). The result records "energized, holding". Leaving it is
     a later explicit Disable voltage (12) or Enable operation (16); neither is sent automatically.
   - `DISABLE_OPERATION` and `SHUTDOWN`: the release paths of item 4, when requested as stops.
   Fault reaction `605E` (default 2: quick-stop ramp, then disable), Abort connection `6007` (2 Disable voltage
   or 3 quick-stop ramp then disable) and errors marked "d", which always disable (pp213, 219, 265-267), are drive
   reactions that are reported, never commanded. `OBSERVED` means the documented statusword evidence was seen
   after the stop word, not physical standstill (EP-G07).
6. Seam S3 EPOS4 shape: review 0x000B as the best-effort stop on an unresolved route against pp15-16. From
   Operation enabled it is transition 11; from Ready to switch on or Switched on only the state table maps quick
   stop to Switch on disabled (CP-D10); it never enables. On EPOS4 its result is an energized hold. Register the
   reviewed shape for `maxon_epos4` with tests, or keep the entry empty and refusing; record why.
7. Fault reset (`prepareClearAlarm`): read `603F`, `1001` and the state; write a bit-7-clear word (0x0000 unless a
   reviewed current word applies), then 0x0080 (EPAN p147; EPFW p16); observe Switch on disabled. Transition 15
   resets only "if no fault is present"; a remaining fault keeps Fault and the result says so. A reset never
   re-enables. Errors flagged "Position clear" (pp265-267) clear the position: invalidate the axis reference.
8. 0x8120 (CAN passive) and 0x8130 (heartbeat error) are not cleared by a fault reset alone; the documented
   recovery is NMT Reset Communication, then a fault reset (pp276-277). Provide it as one explicit composite
   operation requested by the user, `RetryClass` NOT_REPEATABLE, never started by owner recovery or self-repair
   (prompts 55, 74). It sends NMT 0x82 to the bound node only, waits for boot-up (0x700+ID, data 0x00),
   invalidates the node's communication, PDO, heartbeat and configuration evidence, then performs item 7. Reset
   Communication recalculates SDO and PDO COB-IDs and sets up PDO mapping (EPCOM p32); whether unsaved RAM values
   of `1016`, `1017` or PDO records survive is not documented (EP-G05), so they are re-read, never assumed.
9. Mode select (`6060`) for prompt 57's policy: values 1, 3, 6, 8, 9, 10 only (`6502`, p257), written in a
   reviewed state and confirmed by `6061` (p220). Modes 8-10 stay refused until 09b admits them.
10. Seam S8: compare Lichuan's controlword and statusword handling with this stage. Extract a shared CiA 402
    helper only for identical evidenced semantics (for example 0x004F/0x006F masks without vendor bits); otherwise
    keep both local and record why. Lichuan output stays byte-identical either way.

## Deliver

`Actions.h/.cpp` with `ActionContext`, `StopKind`, enable, release, stops, fault reset, the communication-fault
recovery and mode select; `test/maxon_epos4_actions_test.cpp` and `test/maxon_epos4_recovery_test.cpp`; console
routes under `epos4` with parity tests; the S3 table entry or its recorded refusal; coverage, CLI map, Doxygen;
report `maxon_epos4_04.md`.

## Acceptance

Tests cover every word and statusword wait, the 1 ms spacing as a lower bound only, deadline expiry after each
word, `UNKNOWN` for an unconfirmed final word, a state change caused by a wired input, enable refused for STO
off, fault, mode mismatch or wrong row, release refused while moving under the default policy and accepted only
with the named reaction, quick stop ending energized with no automatic release, halt refused in CSP, `605D`
gated before 0x0180, fault reset with a persisting fault, position-clear invalidation, the 0x8130 recovery only
on explicit request (and never from recovery or self-repair) with boot-up invalidation, and S3 shape tests.
Lichuan regressions pass unchanged. Run focused tests, quick verification and exact-commit CI. Hardware NOT RUN;
EP-G05 and EP-G07 stay open for qualification.
