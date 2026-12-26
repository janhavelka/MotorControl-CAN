# 12A — EPOS4 first-contact questions

Execute this stage under the [execution contract](execution_contract.md) only when an exact EPOS4 fixture and
applicable authorization exist. Status: NOT STARTED; hardware NOT TESTED. This stage does not authorize
hardware experiments, does not use the CL86-C bench (COM15) and follows [COMMON](../../COMMON.md)'s current bench
rules. It can run before 12B: Q1-Q3 after 03, Q4 after 04, Q5 and Q7 after 05-06, Q6 after 08c, and each later
question after its
evidence path exists.

Before first power, record the order number and nameplate, motor and sensor (type, encoder pulses, Hall), gear,
brake wiring, STO wiring or idle connector (EPHW pp36, 66), the node-ID and bit-rate setting (DIP switch SW1 1-8 on
the Compact 50/5 CAN, EPHW pp41-43; pins B29-B34 on the Module 50/5, EPHW pp23-24, 73-74; other rows need their own
hardware reference), transceiver and board, bit rate, free-shaft arrangement and the authorization text. Derive
the forbidden-write and allowed-RAM lists from the ledger. Each question records its original-value snapshot and
restoration boundary; restore and read back in the same session. Retain raw traffic, timing bounds, service gaps
and restoration results. No automatic replay follows an uncertain write.

Each question names one evidence path: a production route with its prerequisites (the API, the `epos4` console
once stage 11 item 1 unblocks it, and the normal debug observer), or a separately assigned, independently reviewed
experiment. Without one the question is NOT RUN with the evidence it still needs. 12A never opens a gate or a
production refusal: it records evidence, and the owning stage's review closes a qualification-only gate.

## Work

| Question | Work when prerequisites exist | Evidence path | Remaining limit |
| --- | --- | --- | --- |
| Q1 identity and EDS (EP-G02, EP-G03) | Read `1000`, `1008`, `1018:01-04`, `2010`, `2100:01`, `6502`, `60E3`. With the owner-exported EDS for this hardware and firmware, compare object list, access, PDO mapping flags and subindex counts with the ledger; record what the EDS states for EP-D01, D02, D08, D18 and D29. | Stage 03 identity reads; the owner's EDS export (EP-G02) | An EDS describes a nominal device and a read-out one specimen; neither covers other rows. EPOS Studio is run by the owner, never by an agent, and with no live binding on that drive. |
| Q2 boot and network | Observe boot-up and heartbeat state bytes, `2000` against the DIP or pin setting, `200A` against the bus rate, and automatic detection if it is selected. | Stage 03 reads and the debug observer | No `2000`/`2001` write, LSS or Reset Node without restart control (Q12). |
| Q3 configuration snapshot (EP-G04) | Read stage 03's configuration groups, `6076`, inputs `3142`/`3141`/`60FD`, `3202:01`, `603F`, `1001`; preserve the snapshot; no writes. Record what `3202:01` "active" means against the STO wiring. | Stage 03 configuration and state reads | `3202` is absent on Disk 60/8, Disk 60/12, Micro 24/1.5 and Micro 24/5 (EPFW p211). The default axis configuration fits one maxon EC setup; never enable with a configuration that does not match the motor. |
| Q4 enable and state timing | With matching motor data and a free shaft: `0x0006`, `0x000F` with statusword waits; record transition latencies, the current offset calibration and any brake opening time; then disable. | Stage 04 enable and release | Never enable to test a stop or a reset; one fixture's latency is not a maximum. |
| Q5 units and relative basis | Small finite PPM moves: compare `6064` deltas with `3000:05` and an independent shaft observation; check the documented relative basis, position demand value plus target (EPFW p22), against `6062` and `6064` from known commanded and actual positions. | Stages 05-06 PPM routes | Scale and basis apply to this sensor and firmware; a gear reference stays gated. |
| Q6 completion | With `6067` off and then configured in RAM: time bit 12 and bit 10 against `6064` settling and an independent observation. | Stages 05-06 and stage 08c's `6067` setter | Bit 10 with the window off remains demand-complete only. |
| Q7 stops and release (EP-G07) | Halt with each `605D` value, quick stop (observe what the enabled drive does after the ramp, then explicitly request Disable voltage), Disable operation with `605C` = 1; the `605B` = 0 coast only at a low bounded speed on a free shaft; independent observation of standstill. Record whether Enable operation (16) after Quick stop active, or transition 4, re-applies a held `60FF` (first with `60FF` = 0) or resumes an interrupted PPM positioning. The reaction to 0x010B in CSP, CSV and CST (EP-D30) is asked under Q10. | Stage 04 stops and release, stage 06 PVM | No brake used to stop a load; no high-speed coast test under this stage. |
| Q8 host loss (EP-G05) | In RAM, set `1016` to the host heartbeat; stop the host heartbeat first at standstill, then in a separately reviewed bounded low-speed plan; record 0x8130, the `1029` NMT change and the `6007` reaction (with `605B` when `6007` = 2); recover by stage 09's explicit composite (Reset Communication, then fault reset), then re-read `1016`, `1017` and PDO records to learn what reverted. | S11 plus stage 09 item 9's setters; NOT RUN until S11 lands | `1016` is RAM-only here; whether Reset Communication reverts it is EP-G05. A moving link-loss test needs its own reviewed plan; one firmware's reaction is not the family's. |
| Q9 PDO and SYNC (EP-G06) | In Pre-operational map one TPDO type 1 and one RPDO; host SYNC with DLC 0 at an integer millisecond period; measure SYNC-to-TPDO latency and jitter. | S13 plus stage 09's PDO setters, and S14 for the RPDO; NOT RUN until they land. DLC 1 has no production route (`Sync.h` sends DLC 0): NOT RUN unless a separately assigned reviewed experiment names it | The maps are RAM-only; whether Reset Communication reverts them is EP-G05. No `1010` save of a map; latency is a host measurement for this setup. |
| Q10 cyclic modes | CSV at zero, then low velocity with `60C2` equal to the SYNC period; CSP holding position; record 0x8250 when RPDOs stop (EP-D16); SDO-target behavior (EP-D15) only at a hold set value; record the reaction to stop words 0x010B and 0x000B in CSP, CSV and CST (EP-D30). | S14 plus 09b; NOT RUN until S14 lands | CST only with motor data set, `6076` non-zero and a bounded current; no load testing. |
| Q11 homing (EP-G08) | Method 37 with a small `30B1`; switch and index methods only with the actual switches and index; current-threshold methods only with an end stop and a bounded `30B2`. | Stage 07 homing | Never reassign or disable a limit input to make homing pass. |
| Q12 persistence (EP-G09) | With restart control and a full backup: change one named field, save once, restart, compare Backup YES objects; restore only with the off-bus acknowledgement and a known recovery route. | Stage 10 save under its reservation and PDO-persistence guard, restart through stage 09's Reset Node row | No repeated saves; no restore without a way back onto the bus. |

## Deliver

The report `docs/reports/maxon_epos4_canopen_12a.md`, covering the questions
actually run, with exact prerequisites, evidence paths, results and unresolved measurements; raw evidence retained
under `docs/bench/`; ledger and conflict updates for what the evidence shows, as input to the owning stage's
review; PROGRESS hardware-column entries.

## Acceptance

Each question run has its prerequisites, evidence path, raw traffic and restoration result; each unrun question
keeps its reason and the evidence it still needs. Only the resulting fixture-specific qualification is applied,
through ordinary API and console routes, after the owning stage's review. Software stays implementable and
testable without this stage; release qualification remains with [12B](12_qualification_and_release.md).
