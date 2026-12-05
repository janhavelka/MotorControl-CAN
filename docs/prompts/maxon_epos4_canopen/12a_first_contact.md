# 12A — EPOS4 first-contact questions

Execute this stage under the [execution contract](execution_contract.md) only when an exact EPOS4 fixture and
applicable authorization exist. Status: NOT STARTED; hardware NOT TESTED. This stage does not authorize
hardware experiments, does not use the CL86-C bench (COM15) and does not run while COMMON records the owner as
away. It can run before 12B: Q1-Q3 after 03, Q4 after 04, Q5-Q7 after 05-06, and each later question after its
stage's real API and console route exist.

Before first power, record the order number and nameplate, motor and sensor (type, encoder pulses, Hall), gear,
brake wiring, STO wiring or idle connector (EPHW pp36, 66), DIP switches SW1 1-8 (EPHW pp41-43), transceiver and
board, bit rate, free-shaft arrangement and the authorization text. Derive the forbidden-write and allowed-RAM
lists from the ledger and snapshot every setting before changing it; restore and read it back in the same
session. Retain raw traffic, timing bounds, service gaps and restoration results. No automatic replay follows an
uncertain write. Use the production API, the `epos4` console and the normal debug observer only.

## Work

| Question | Work when prerequisites exist | Remaining limit |
| --- | --- | --- |
| Q1 identity and EDS (EP-G02, EP-G03) | Read `1000`, `1008`, `1018:01-04`, `2010`, `2100:01`, `6502`, `60E3`. With the owner-exported EDS for this hardware and firmware, compare object list, access, PDO mapping flags and subindex counts with the ledger; close EP-D01, D02, D08 and D18 where the EDS states them. | An EDS describes a nominal device and a read-out one specimen; neither covers other rows. EPOS Studio is run by the owner, never by an agent. |
| Q2 boot and network | Observe boot-up and heartbeat state bytes, `2000` against the DIP setting, `200A` against the bus rate, and automatic detection if DIP 6 is on. | No `2000`/`2001` write, LSS or Reset Node without restart control (Q12). |
| Q3 configuration snapshot (EP-G04) | Read stage 03's configuration groups, `6076`, inputs `3142`/`3141`/`60FD`, `3202:01`, `603F`, `1001`; preserve the snapshot; no writes. | The default axis configuration fits one maxon EC setup; never enable with a configuration that does not match the motor. |
| Q4 enable and state timing | With matching motor data and a free shaft: `0x0006`, `0x000F` with statusword waits; record transition latencies, the current offset calibration and any brake opening time; then disable. | Never enable to test a stop or a reset; one fixture's latency is not a maximum. |
| Q5 units and relative basis | Small finite PPM moves: compare `6064` deltas with `3000:05` and an independent shaft observation; run relative moves from known commanded and actual positions to identify the relative basis. | Scale and basis apply to this sensor and firmware; a gear reference stays gated. |
| Q6 completion | With `6067` off and then configured in RAM: time bit 12 and bit 10 against `6064` settling and an independent observation. | Bit 10 with the window off remains demand-complete only. |
| Q7 stops and release (EP-G07) | Halt with each `605D` value, quick stop (energized hold, then an explicit Disable voltage), Disable operation with `605C` = 1; the `605B` = 0 coast only at a low bounded speed on a free shaft; independent observation of standstill. | No brake used to stop a load; no high-speed coast test under this stage. |
| Q8 host loss (EP-G05) | In RAM, set `1016` to the host heartbeat; stop the host heartbeat first at standstill, then in a separately reviewed bounded low-speed plan; record 0x8130, the `1029` NMT change and the `6007` reaction; recover by explicit Reset Communication and fault reset, then re-read `1016`, `1017` and PDO records to learn what reverted. | A moving link-loss test needs its own reviewed plan; one firmware's reaction is not the family's. |
| Q9 PDO and SYNC (EP-G06) | In Pre-operational map one TPDO type 1 and one RPDO; host SYNC with DLC 0 at an integer millisecond period; measure SYNC-to-TPDO latency and jitter; try DLC 1 only if the plan allows it. | No `1010` save of a map; latency is a host measurement for this setup. |
| Q10 cyclic modes | CSV at zero, then low velocity with `60C2` equal to the SYNC period; CSP holding position; record 0x8250 when RPDOs stop (EP-D16); SDO-target behavior (EP-D15) only at a hold set value. | CST only with motor data set, `6076` non-zero and a bounded current; no load testing. |
| Q11 homing (EP-G08) | Method 37 with a small `30B1`; switch and index methods only with the actual switches and index; current-threshold methods only with an end stop and a bounded `30B2`. | Never reassign or disable a limit input to make homing pass. |
| Q12 persistence (EP-G09) | With restart control and a full backup: change one named field, save once, restart, compare Backup YES objects; restore only with the off-bus acknowledgement and a known recovery route. | No repeated saves; no restore without a way back onto the bus. |

## Deliver

A dated report under `docs/reports/` of the questions actually run, with exact prerequisites, results and
unresolved measurements; raw evidence retained under `docs/bench/`; ledger, conflict and gate updates for what
the evidence closed; PROGRESS hardware-column entries.

## Acceptance

Each question run has its prerequisites, raw traffic and restoration result; each unrun question keeps its reason.
Only the resulting fixture-specific qualification is applied, through ordinary API and console routes. Software
stays implementable and testable without this stage; release qualification remains with
[12B](12_qualification_and_release.md).
