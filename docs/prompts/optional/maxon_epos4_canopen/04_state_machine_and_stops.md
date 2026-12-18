# 04 — State machine, enable, release, stops and fault reset

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs 03. Item 8 is Blocked until stage 09's NMT admission lands. Owns EP-D21, EP-D26 and
EP-D30, the EPOS4 source-state table, the S3 review and the S8 decision. EP-G05 and EP-G07 gate qualification,
not implementation.

## Work

1. Device control commands from EPFW pp14-16, written as whole words: bits 4-6 clear unless a mode stage owns
   them, bit 8 per item 1a; never read-modify-write a cached controlword. The command is coded by bits 0-3 and 7
   only (Table 2-7 "Controlword LowByte", p16; p215), so 0x010B is the same Quick stop command as 0x000B.
   EP-D21: the command table lists "14, 15" for fault reset, but 14 is the automatic end of the fault reaction;
   use 15.

| Command | Word (bit 8 clear) | Transitions (EPFW p16) |
| --- | --- | --- |
| Shutdown | 0x0006 | 2, 6, 8 |
| Switch on | 0x0007 | 3 |
| Switch on and enable operation | 0x000F from Ready to switch on | 3, then 4 automatically |
| Enable operation | 0x000F | 4, 16 |
| Disable operation | 0x0007 | 5 |
| Disable voltage | 0x0000 | 7, 9, 10, 12 |
| Quick stop | 0x000B | 11 (the transition table, EPFW pp15-16 Table 2-6, also names it for 7 and 10, CP-D10) |
| Fault reset | 0x0080 after a word with bit 7 = 0 | 15, from Fault only (item 7) |

1a. Source-state and intent table (canopen_shared 02 "State transitions"), landed as code and coverage rows
    before any word is sent. It is not a fixed word script.
   - Halt state per binding and reservation. CLEAR only after an acknowledged bit-8-clear word with no later
     possibly sent bit-8-set word, or after a fresh `6040` readback handed off after the last possibly sent
     word, where 02's ledger records `6040` readable with the received value (RW, p215). An acknowledged
     bit-8-set word makes it SET. Anything else is UNKNOWN: attachment without history, a lost reply, or a
     declared external `6040` writer (item 3a).
   - Stop and release words keep bit 8 set when the halt state is SET or UNKNOWN: 0x010B, 0x0107, 0x0106,
     0x0100. EPFW pp15-16 give quick stop no precedence over a halt release, and pp23 and 26 define bit 8 = 0
     as "Execute or continue positioning" and "Execute or continue motion". 0x000B is sent only with the halt
     state CLEAR. A stop is never refused because the halt state is unknown; the result records it.
   - The rule is the same in every mode. In CSP, CSV and CST bit 8 has no listed function (blank cells in
     Table 6-147, p215; these modes do "not use mode-specific controlword bits", pp39, 42, 45). That is not
     another meaning. EP-D30 records this reading, and 12a Q10 asks for the reaction to 0x010B in CSx.
   - HALT (0x010F) is an enable word: transition 4 from Switched on, 3 and 4 from Ready to switch on, 16 from
     Quick stop active. It is admitted only from a fresh Operation-enabled report in PPM, PVM or HMM.
   - Every cell needs a fresh `6041` and `6061`, except one: once item 6's every-state review is recorded,
     `QUICK_STOP` on a resolved route with an aborted, malformed or stale `6041` or `6061` sends 0x010B and
     records the drive state as unknown. Until then it refuses and names the run's declared independent stop
     if one exists. `HALT` then refuses (it needs the state and mode). An unresolved route is item 6's case.
   - Rows cover modes 1, 3 and 6. Modes 8-10 are added after 09b admits them. Each result names the cell, the
     halt state and its evidence, and item 3a's external paths.

| Fresh state | Enable | Release: `DISABLE_OPERATION`; `SHUTDOWN`; `DISABLE_VOLTAGE` | `HALT` | `QUICK_STOP` | Fault reset | Mode select |
| --- | --- | --- | --- | --- | --- | --- |
| Not ready to switch on | Refused | Refused | Nothing sent (no torque) | Nothing sent (no torque) | Refused | Refused |
| Switch on disabled | 0x0006 (2), then 0x000F (3, 4) | Already released: nothing sent | Nothing sent (no torque) | Nothing sent (no torque) | Refused | `6060` |
| Ready to switch on | 0x000F (3, 4) | Nothing sent (0x0007 would be transition 3); already reached; 0x0000 (7) | Nothing sent (no torque) | Nothing sent (no torque) | Refused | `6060` |
| Switched on | 0x000F (4) | Already reached; 0x0006 (6); 0x0000 (10) | Nothing sent (no torque) | Nothing sent (no torque) | Refused | `6060` |
| Operation enabled, halt CLEAR | Already enabled: nothing sent, no shutdown, power-stage or brake cycle | 0x0007 (5); 0x0006 (8); 0x0000 (9) | 0x010F in PPM, PVM and HMM; refused in other modes | 0x000B (11) | Refused | Refused (item 9) |
| Operation enabled, halt SET or UNKNOWN | Already enabled: nothing sent; the bit stays | 0x0107 (5); 0x0106 (8); 0x0100 (9) | SET: halt already requested, nothing sent; the result reports bit 10 by the mode's table and claims no standstill. UNKNOWN: 0x010F in PPM, PVM and HMM. Refused in other modes | 0x010B (11) | Refused | Refused (item 9) |
| Quick stop active | Refused, naming Disable voltage (12); resume (16) only per item 3 | Refused; refused; 0x0000 (12), or 0x0100 with halt SET or UNKNOWN | Refused (0x010F is transition 16) | Already reached: nothing sent | Refused | Refused |
| Fault reaction active | Refused | Refused | Nothing sent (fault reaction runs) | Nothing sent (fault reaction runs) | Refused; the result says Fault reaction active | Refused |
| Fault | Refused (reset first, never automatic) | Refused (fault reset is the route) | Nothing sent (no torque) | Nothing sent (no torque) | 0x0000, then 0x0080 (15) | Refused |

2. Sequencing, write preflight and the deadline.
   - "A new state transition must not be initiated before the previous one is completed and the Statusword is
     changed accordingly" (p14). EPAN p141 (footnotes [a] and [b] on the PPM sequence) asks for at least 1 ms
     between controlword commands and before a statusword check; applying it to every device-control word is
     the profile's conservative choice. The 1 ms is a host minimum, never a completion condition, and neither
     source gives a maximum (EP-D26).
   - State-change latency includes the current offset calibration of transition 3 (p15), the brake opening
     time `3158:02` on enable (p194) and standstill waits per `30E0` on transitions out of Operation enabled
     and from Fault reaction active (pp185-187; defaults 30 velocity units, 2 ms, 1000 ms). `30E0:03` is the
     time at which standstill "is supposed to be reached, even if the standstill conditions are not yet
     fulfilled" (p187). On expiry the transition proceeds on a possibly moving shaft, and with output function
     24 so does brake engagement; p193 warns this can damage the brake or the motor. The value 65535 disables
     the timeout and leaves no bound on the drive side. A window of 0xFFFFFFFF switches detection off, and
     standstill "is deemed to be reached at the end of the trajectory" (p185). A completed transition is never
     standstill evidence. Release, stop and fault evidence carry the read `30E0:01-03`.
   - Write preflight and one deadline (canopen_shared 02 "Operation admission"). Before its first changing
     step, an operation checks every word and download it may issue against the ledger's `review.write_policy`
     (encoding, access, row, firmware gate, mode); an unresolved row blocks the operation with zero changing TX.
     One absolute deadline, captured at preparation, bounds every transfer, queue, dispatch and polling deadline.
     Expiry (`now >= deadlineUs`) is checked before each changing step, and an expired operation sends nothing
     further. No fixed constant is derived. Expiry is `DEADLINE` with `UNKNOWN` execution of the last
     unconfirmed word. The coverage rows name the deadline.
3. Enable (`prepareEnable`) follows item 1a's enable column: from Switch on disabled 0x0006, observe Ready to
   switch on, then 0x000F; from Ready to switch on 0x000F (transitions 3 and 4); from Switched on 0x000F
   (transition 4). Each word has its statusword wait (EPFW p16; EPAN pp140-146). Operation enabled returns with
   nothing sent. Prerequisites, in one evidence set:
   - an admitting identity outcome (prompt 57 "Identity policy", 03 item 2); enable is a changing request, not
     stop-exempt;
   - no fault, and `6061` equal to the caller's intended mode. Enable never selects a mode: `6060` is Backup YES,
     so the saved mode returns at boot (p220);
   - STO from `3202:01` where the row has it and firmware passes 03 item 3's 0x0160 gate (EPFW p211; absent on
     Disk 60/8, Disk 60/12, Micro 24/1.5 and Micro 24/5). Reading 0x03 "STO Input 1 and STO Input 2 active" as
     both inputs powered (EPAN p167 Table 9-89; EPHW pp36, 66) is unconfirmed until 12a Q3 records it against the
     wiring. On rows without `3202`, STO is reported unavailable, never assumed, and admission follows the
     caller's declared policy. 0x8A88 is raised if STO drops while enabled (p280);
   - brake (`3151`, `3158`) and standstill (`30E0:01-03`) configuration read; NMT state recorded; item 3a's
     external paths and guard settings reported;
   - in PVM, `60FF` read back as 0 (host policy). "A new target velocity is not assumed before the controlword
     is written" (p26). No page states whether transition 4 or 16 assumes a held `60FF` or resumes an
     interrupted PPM positioning, and firmware 0x0180 lists "Target position and target velocity handling in
     disabled state corrected" (EPRN p3). 12a Q7 asks.

   A controlword write aborted with 0x0F00FFC0 "wrong NMT state" is `PROTOCOL_REJECTED`; the profile never sends
   NMT Start to make it pass (principles CP-D25). Never enable to prepare a stop, reset or homing. From Quick stop
   active, enable refuses before TX and names Disable voltage (12) as the explicit way out. The separate resume
   (Enable operation, transition 16) stays refused until a row records what a retained `607A` or `60FF` then does
   (12a Q7 or vendor evidence). Once one does, the resume is admitted only with halt set in the resume word
   (0x010F in PPM, PVM or HMM, EPAN pp142-143) or with the target read back as zero in the same evidence set,
   and its result keeps the uncertainty (EP-G07).

3a. Ownership and vendor command paths (canopen_shared 02 "Ownership premise"), consumed by stages 04-10.
   - EPOS Studio or another master on USB or RS232, including the gateways that forward SDO and NMT to other
     CAN nodes (EPCOM p45; EPFW p62), wired input functions 27 "Drive enable" and 28 "Quick stop" (`3142`,
     EPFW p190), an external RxPDO producer and any other CAN master act outside the owner. An application
     that allows them declares the exception per interface. The dependent evidence (halt state, enable and stop
     records, S3 and S13 approvals, persistence baselines) is then reported unqualified. USB and RS232 writes
     are not visible on CAN, so only the declaration covers them.
   - `3142` assignments of function 27 or 28 appear in every enable, stop, fault-reset and state-row result as
     external control paths. Function 27 enables or disables the drive and clears errors in Fault from a wired
     input (p190).
   - Foreign SDO/NMT detection guard, settable, on by default: a received request on a bound node's SDO request
     COB-ID, or an NMT command naming the node or 0, that this owner did not send marks the dependent evidence
     unqualified. It never blocks a stop, and nothing proves that no foreign writer exists.
   - Single-master guard, settable per binding, on by default. While a valid RxPDO (`1400`-`1403`, `1600`-
     `1603`) maps `6040` or a set value, enable, mode select and motion on the binding are admitted only with
     the application's single-master declaration. Every default RxPDO maps `6040` (09 item 5). Every result
     names the guard setting; with the guard off the result says so.

4. Release (`prepareRelease` with `ReleaseKind` `DISABLE_OPERATION`, `SHUTDOWN` or `DISABLE_VOLTAGE`) follows
   item 1a's release column. A kind whose target is already reached returns with nothing sent, and no kind
   raises the state. Release kinds are not stops and are not exempt under prompt 57's identity policy. Read
   `605B` and `605C` first. Disable voltage from Operation enabled (transition 9) and Shutdown (transition 8)
   both stop "according to Shutdown option code" (p15; CP-D26). With `605B` = 0, the default, the power stage
   switches off without a ramp, so a moving axis coasts. Disable operation (transition 5) uses `605C` (default
   1, slow-down ramp, then disable). The preparation names the read reaction (`COAST` or `RAMP_THEN_DISABLE`) in
   its evidence. Releasing a moving axis needs an explicit, settable caller policy that names that reaction; the
   default refuses without current stationary evidence.
   Brake: with output function 24 (`3151`, drive-controlled holding brake), torque stays until the coupling time
   `3158:01` passes (p194). With function 0 (Set brake GPIO, `60FE` bit 0, p192) the drive operates no brake on
   any transition, and release, stop and fault evidence report "host-operated brake, not engaged by the drive".
   No `60FE` write is part of enable, release, stop or reset. Release, stop and fault evidence carry the brake
   function and the read `30E0:01-03` (item 2).
5. Stops use a profile-local `StopKind` named after the manual, not Lichuan's enum. It has two kinds; their
   words and admitted rows come from item 1a.
   - `HALT` (0x010F): PPM stops "with Profile deceleration" (p23), PVM "Stop axis" (p26), HMM "Stop axis with
     Homing acceleration" (p29). `605D` (values p218; present from firmware 0x0180, EPRN p3, EPFW p288) selects
     the slow-down ramp (1, default) or the quick-stop ramp (2); the drive stays in Operation enabled.
     Controller evidence: bit 10 with halt = 1 means velocity 0 in PPM and PVM (pp24, 27); in HMM the bit
     13/12/10 table (p30). Below 0x0180 (03 item 3), `605D` is neither read nor written, and `HALT` in HMM refuses
     before TX, naming the gate ("Halt state behavior in homing mode corrected", EPRN p3) and `QUICK_STOP`.
   - `QUICK_STOP` (0x000B or 0x010B by item 1a): transition 11 with `605A` = 6, the only allowed value. The drive
     ramps with `6085`, then stays in Quick stop active, enabled, with power applied to the motor (EPFW pp15,
     217); what the controller holds after the ramp is not documented (EP-G07). The result records "enabled in
     Quick stop active". Leaving it is a later explicit Disable voltage (12) or the separate resume of item 3;
     neither is sent automatically.
   - Under prompt 57's identity policy both kinds stay admitted under every refusing outcome; the result carries
     the identity outcome and claims no standstill. Release kinds, enable, fault reset, mode select and every NMT
     command are not exempt. A failed `605A` or `605D` read records the reaction as unknown and refuses neither
     kind.

   Fault reaction `605E` (default 2: quick-stop ramp, then disable), Abort connection `6007` (2 Disable voltage
   or 3 quick-stop ramp then disable) and errors marked "d", which always disable (pp213, 219, 265-267), are drive
   reactions that are reported, never commanded. With `6007` = 2 the reaction is a Disable voltage command
   (p213); from Operation enabled its ramp presumably follows `605B` (p15; inference, EP-G05), so evidence that
   reads `6007` also reads `605B`. `OBSERVED` means the documented statusword evidence was seen after the stop
   word, not physical standstill (EP-G07).
6. Seam S3 EPOS4 review, opt-in per binding (canopen_shared 02 S3). The default deny from 02b stays until this
   review is written: an EPOS4 binding has no shape, and `admitBestEffortStop` returns `INVALID` with no TX. No
   shape is pre-approved. Review the candidate word from every state reachable after an uncertain write (Not
   ready to switch on, Switch on disabled, Ready to switch on, Switched on, Operation enabled, Quick stop active,
   Fault reaction active, Fault), with the halt state set, clear and unknown, in every admitted mode and per
   reviewed firmware row. The halt state is unknown on an unresolved route, so the candidate keeps bit 8 (0x010B,
   item 1a), and the review states how each state treats it, including the CSx reading of EP-D30. By the
   transition table (EPFW pp15-16) Quick stop is transition 11 from Operation enabled and transitions 7 and 10
   from Ready to switch on and Switched on (both to Switch on disabled); it names no transition from the other
   states and never enables. From Operation enabled its EPOS4 result is item 5's energized Quick stop active.
   Opt in only bindings whose declared row and firmware the review covers; other rows keep the explicit no shape.
   Record the review with its ledger review ID, or keep the default deny and record why.
7. Fault reset (`prepareClearAlarm`) is admitted only when the decoded state is Fault (`x00x 1000`, EPFW p15).
   Any other state refuses before TX, and the result reports the decoded state. In Fault reaction active the
   result says so; the caller may retry after Fault is observed, and the edge is never sent early. Read `603F`,
   `1001` and the state in one evidence set, write 0x0000, then 0x0080 (EPAN p147; EPFW p16), and observe Switch
   on disabled. Transition 15 resets only "if no fault is present"; a remaining fault keeps Fault, and the result
   names its recovery class (item 7a). A warning (statusword bit 7, or a `1003` entry with bit 31 set) is not a
   fault, and this operation does not clear it. A reset never re-enables and is not stop-exempt. Errors flagged
   "Position clear" (pp265-267) clear the position: invalidate the axis reference.

7a. The ledger maps each `603F` code to its documented recovery class (EPFW pp267-282): fault reset; fault reset
    once the value is in range (0x4210, 0x4380, 0x5113); NMT Reset Communication, then fault reset (0x8120,
    0x8130, item 8); reset device (0x1080-0x1088, 0x1090, 0x5280, 0x5281, 0x5480-0x5483, 0x8181); clear the
    `1003` history (0x8A8A, 0xFF01); physical check (0x5282 card inserted, 0x8A8B STO signals). Reset device and
    `1003:00` = 0 are never part of `prepareClearAlarm` or of any recovery; they stay separate explicit user
    operations outside this stage.

8. For 0x8120 (CAN passive) and 0x8130 (heartbeat error) the documented recovery is NMT Reset Communication, then
   a fault reset (pp276-277); whether a fault reset alone clears them is not stated (EP-G05). The composite
   recovery consumes stage 09's NMT admission: record it Blocked in 04 and finish it in 09.
   - It is one explicit operation requested by the user, `RetryClass` NOT_REPEATABLE, never started by owner
     recovery or self-repair (prompts 55, 74). It is a changing request under prompt 57's identity policy, never
     stop-exempt.
   - It is admitted only from a fresh Fault report with 0x8120 or 0x8130 in `603F`. Its NMT step passes 09 item
     6's Reset Communication row, including the NMT admission without torque (a settable guard, on by default).
   - It revokes S13 approvals before the 0x82 is sent and is rechecked at hand-off: a binding change, an
     in-flight `1010` save or stale evidence retires it, and a command already handed off is reported possibly
     sent.
   - It sends NMT 0x82 to the bound node only, waits for boot-up (0x700+ID, data 0x00), invalidates the node's
     communication, PDO, heartbeat and configuration evidence, then performs item 7. Reset Communication
     recalculates SDO and PDO COB-IDs and sets up PDO mapping (EPCOM p32); whether unsaved RAM values of `1016`,
     `1017` or PDO records survive is not documented (EP-G05), so they are re-read, never assumed.
9. Mode select (`6060`) for prompt 57's policy: values 1, 3, 6, 8, 9, 10 only (`6502`, p257), written in the rows
   item 1a admits and confirmed by `6061` (p220). Modes 8-10 stay refused until 09b admits them, with 03 item
   3's firmware gates (CSP 0x0130, CSV 0x0140; EPRN pp7-8). No EPFW or EPAN page documents a mode change in
   Operation enabled, so that row refuses until this item records a reviewed mode pair. Mode select is a changing
   request, not stop-exempt.
10. Seam S8: compare Lichuan's controlword and statusword handling with this stage. Extract a shared CiA 402
    helper only for identical evidenced semantics (for example 0x004F/0x006F masks without vendor bits); otherwise
    keep both local and record why. Lichuan output stays byte-identical either way.

## Deliver

`Actions.h/.cpp` with `ActionContext`, `StopKind`, `ReleaseKind`, enable, release, stops, fault reset, the
recovery-class mapping, the Blocked communication-fault recovery and mode select; item 1a's table as code and in
the coverage rows; `test/maxon_epos4_actions_test.cpp` and `test/maxon_epos4_recovery_test.cpp`; console routes
under `epos4` with parity tests once stage 11 item 1 unblocks the console (Blocked until then); the S3 review and opt-in, or the recorded default deny; coverage, CLI map,
Doxygen; report `docs/reports/maxon_epos4_canopen_04.md`.

## Acceptance

Tests use literal frames through the real owner and a fake server and assert the first emitted frame, or none,
for every cell of item 1a's table and each mode in it, halted and unknown-halt predecessors included, with the
result as well as the frame. They cover:

- each word and statusword wait, the 1 ms spacing as a lower bound only, deadline expiry after each word,
  `UNKNOWN` for an unconfirmed final word, and cumulative delay in which every reply meets its own timeout but
  the deadline arrives before the final word (no further TX);
- write preflight: each withheld write gives zero changing TX;
- `QUICK_STOP` sending 0x010B from a halted and from an unknown-halt PPM or PVM predecessor, 0x000B only with the
  halt state CLEAR from acknowledged words or a fresh `6040` readback, and 0x010B in CSx with EP-D30 recorded;
  without a fresh state report, refused before item 6's review and 0x010B with the state unknown after it;
- `HALT` refused outside a fresh Operation enabled report, in CSx and, below 0x0180, in HMM;
- enable already reached sending nothing; enable refused from Quick stop active (naming Disable voltage), for a
  PVM `60FF` not read back as 0, for STO evidence against the policy, a fault, a mode mismatch or a refusing
  identity outcome;
- release refused while moving under the default policy and accepted only with the named reaction; from Quick
  stop active only `DISABLE_VOLTAGE`, with bit 8 kept when set or unknown;
- quick stop ending in Quick stop active with no automatic release;
- `HALT` and `QUICK_STOP` admitted under CONTRADICTED, release kinds, enable and fault reset refused;
- `605D` gated before 0x0180; brake function 0 reported as host-operated with no `60FE` write; `30E0:01-03` in
  release, stop and fault evidence; STO reported unavailable on a row without `3202`;
- fault reset refused without TX in Operation enabled, Quick stop active and Fault reaction active; a persisting
  fault naming its recovery class; reset device and `1003:00` = 0 never sent; position-clear invalidation;
- a state change caused by a wired input; foreign SDO detection marking evidence unqualified without blocking a
  stop; the single-master guard refusing enable with a valid RxPDO mapping `6040` and no declaration, and its
  off setting named in the result;
- item 8 refused with zero NMT TX until 09 lands, then only on explicit request (never from recovery or
  self-repair), with boot-up invalidation;
- the S3 review cases, or the default deny (`INVALID`, no TX) when no review is recorded.

Lichuan regressions pass unchanged. Run focused tests, quick verification and exact-commit CI. Hardware NOT RUN;
EP-G05 and EP-G07 stay open for qualification.
