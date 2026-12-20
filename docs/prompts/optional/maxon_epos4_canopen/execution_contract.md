# Execution contract for every EPOS4 stage

Binding for every stage of this promptset, together with root [AGENTS.md](../../../../AGENTS.md),
[COMMON.md](../../COMMON.md) (its current bench rules) and the
[profile integration contract](../canopen_shared/02_profile_integration_contract.md). Where this contract is
stricter, it applies; it never relaxes a shared rule.

## Read order

1. Root AGENTS, COMMON, this contract, the [promptset index](README.md) and the selected stage.
2. [CONVENTIONS](../../CONVENTIONS.md) sections 1-4 and 6, [DOCUMENTATION](../../DOCUMENTATION.md),
   [MAINTAINABILITY](../../MAINTAINABILITY.md), [DELEGATION](../../DELEGATION.md), the stage's
   [MULTIDRIVE](../../MULTIDRIVE.md) rows, [ADD_DRIVE](../../ADD_DRIVE.md) and the
   [multi-drive decision](../../../multidrive_decision.md).
3. [canopen_shared](../canopen_shared/README.md) 01 and 02, the [owner guide](../../../can_owner.md), the
   [communication practice](../../../communication_practice.md) and the [CLI contract](../../../cli_contract.md).
4. The [pack README](../../../reference/maxon_epos4_canopen/README.md), [review](../../../reference/maxon_epos4_canopen/review.md),
   [SOURCES.json](../../../reference/maxon_epos4_canopen/SOURCES.json), the
   [CANopen principles pack](../../../reference/canopen_principles/principles.md) and, once they exist, the family
   ledger, `docs/prompts/optional/maxon_epos4_canopen/PROGRESS.md` and the previous stage report.

## Repository and consumer boundaries

- Work on `main` (COMMON's prompt42 instruction); no new branch. Fetch and inspect branch, upstream, staged and
  dirty state before edits; preserve concurrent work; stage explicit owned paths. Only the lead commits and
  pushes, after the stage's checks; workers use disjoint paths or read-only review (DELEGATION).
- Refresh MotorControl-RS HEAD and dirty state each stage and read its profile seam (`docs/profile_contract.md`,
  `docs/prompts/lichuan_shared/`); name each adopted or rejected behavior with path and symbol, or write
  "unchanged since stage N". Inspect FieldCore-node read-only. Sibling repositories stay read-only.
- Core code stays C++11, allocation-free, framework-independent and I/O-free: free functions, fixed value types,
  caller-owned contexts, `prepare...`/`next...`/`advance...` and checked getters. The application owns the CAN
  controller, time, queues, retries, persistence and the one receive owner per interface.
- Preparation and parsing publish atomically on success; document any count-reset exception. Admitted work owns
  its bytes; codec input is borrowed for the call only.

## Profile identity and layout

Profile token `maxon_epos4` (canopen_shared 02 "Names and layout"): `include/MotorControlCAN/profiles/maxon_epos4/`,
`src/profiles/maxon_epos4/`, namespace `MotorControlCAN::MAXON_EPOS4`, `DriveProfile::MAXON_EPOS4`,
`Manufacturer::MAXON`, inventory and JSONL `profileId` `maxon_epos4`; ledger
`docs/reference/maxon_epos4_objects.json`, operation map `docs/reference/maxon_epos4_operations.json`,
`scripts/check_maxon_epos4_ledger.py`, `scripts/generate_maxon_epos4_objects.py`,
`scripts/check_maxon_epos4_operations.py`, coverage `docs/maxon_epos4_coverage.md`, fake server
`test/support/MaxonEpos4Drive.h`, console module `examples/common/MaxonEpos4Console.{h,cpp}` with the proposed
command family `epos4`. The set name `maxon_epos4_canopen` names this directory, the pack
`docs/reference/maxon_epos4_canopen/`, `PROGRESS.md` here and the stage reports
`docs/reports/maxon_epos4_canopen_<NN>.md`. Stage 01 records these names; 02b confirms them before code.

## Evidence and supported behavior

- Original PDF pages are authoritative for what is documented; check rendered pages where a table, figure or
  formula matters. The extracts and the review are intake aids. Cite `<source id> p<one-based page>`.
- Carry every discrepancy of the [review](../../../reference/maxon_epos4_canopen/review.md) by ID (EP-D01..EP-D27 and
  each later entry recorded there, from EP-D28). Close one only with new cited evidence (an exported EDS, a vendor
  statement or a recorded measurement); keep the original claims side by side in the ledger's `conflicts`.
- No generic CiA 402 assumption. In particular: `605A` accepts only 6 and keeps the drive enabled in Quick stop
  active (EPFW pp15, 217); `605B` defaults to 0, which switches the power stage off without a ramp; `6007` accepts
  only 2 and 3; `1029:01` accepts only 0 and 1 and has no Stopped reaction; TPDO types are 1, 253 and 255 only and
  RPDO types 1 and 255, and type 253 is decoded in read-back records but never configured until an owner RTR
  service exists (seam S12 covers node guarding only); there is no TPDO event timer, no `1006`/`1007`/`1019`, no SYNC
  production and no node guarding object; homing method 37 moves by `30B1` when enabled; position, velocity and
  acceleration units are restricted to the `60A8`/`60A9`/`60AA` values of EPFW pp234-236 (review sections 3, 5-8).
- Unsupported or unresolved operations return `UNSUPPORTED` (with the operation's `CAPABILITY` detail) or a
  reviewed rejection before admission or TX. No placeholder API, success stub or raw-object escape hatch counts as
  coverage. An RW flag grants no write; no EDS or documented default is written at initialization.
- The Firmware Specification replaces the missing EDS as the ledger's source. Every EDS-dependent field stays
  null and gated on EP-G02 until an exported, hashed EDS for the matching hardware and firmware is reconciled.

| Gate | Fact needed | Resolved by | Blocks until resolved |
| --- | --- | --- | --- |
| EP-G01 | Pack retention | Closed by the owner decision of 2026-12-05 (`c16add68`): the pack README, review and SOURCES.json are committed; the originals and extracts stay local-only (`retention: local_only`, Git-ignored) | Nothing; no vendor original or extract enters Git (`--check-git-ref INDEX`, then `HEAD`) |
| EP-G02 | Exported EDS | Owner exports it from EPOS Studio for the actual drive or firmware registration, with no live binding on that drive; no agent runs vendor tools | EDS columns, cross-check mode, EP-D01/D02/D08/D18 dispositions |
| EP-G03 | Identity read-out | `1018:01-04`, `2010`, `1008`, `6502`, `60E3` from a real unit plus its nameplate | Product-code and revision layout, EP-D12/D13, exact-row claims |
| EP-G04 | Axis configuration | Readback of `6402`, `3000`, `3001`, `3003`, `60A8`-`60AA`, `6076` with declared motor, sensor and gear data | Physical unit scale, process-value reference, torque, brake and standstill claims |
| EP-G05 | Host-loss reaction | Measured `1016`/`1029`/`6007` behavior, 0x8130 recovery, effect of Reset Communication on unsaved values | Qualified heartbeat and host-loss claims |
| EP-G06 | Cyclic timing | SYNC period against `60C2`, SYNC DLC acceptance, 0x8250 (EP-D16), SDO versus PDO targets (EP-D15) | Qualified CSP, CSV and CST |
| EP-G07 | Stop and brake behavior | Quick-stop hold, shutdown coast, standstill waits and brake timing with independent observation | Qualified stop, release and brake claims |
| EP-G08 | Homing fixture | Real switches, index or end stop; method-specific travel including method 37 | Qualified homing |
| EP-G09 | Persistence and restart | `1010`/`1011` conditions (EP-D08) and node or bit-rate changes with real restart control | Qualified save, restore and communication changes |
| EP-G10 | IDX row | Its own pack, EDS and configuration ID | Any IDX support |

A gate blocks only its dependent claim or feature. Host implementation and tests proceed with the gate visible.

## Identity and applicability

- No universal probe. `1000` = 0x00020192 (EPFW p68) proves a CiA 402 servo-type device, not maxon; `1018:01` =
  0xFB proves the vendor ID, not the model or firmware. Selection performs no I/O; identity is an explicit read.
- Admission follows prompt 57's Identity policy through canopen_shared 02 "Identity and device evidence",
  unchanged: the outcomes CONFIRMED, UNCONFIRMED and CONTRADICTED, admission by outcome, the vendor-object rule
  (downloads to `2000h`..`5FFFh`), the motion rule and the bootstrap Enter Pre-operational. Requested HALT and
  QUICK_STOP stay admitted under every refusal, with route, generation and source-state checks still applied.
  Disable operation and Shutdown are not stop-exempt, and an NMT command never is. Stage 03 supplies the
  references, candidate keys and invalidators.
- References compare documented fields, never a composed 32-bit literal: `1018:01` = 0xFB (EPFW p74); `1018:02`
  high word = the row's hardware version and low word = application number 0x0000; `1018:03` low word =
  application version 0x0000, as for every standard firmware (EPFW p75; EPRN p1; EPEDS); `1000` = 0x00020192;
  `2010` = 1 (CANopen, p127) where the row needs it. The field layout and the EPRN/EPFC values are DOCUMENTED
  references; a composed word such as 0x61500000 is a derived illustration only.
- `1018:02` high word 0x6150 is shared by Module 50/5 534130, Compact 50/5 CAN 541718 and Compact 50/5 EtherCAT
  628094 (EPRN p1; EPFW p75), and `2010` only tells CANopen from EtherCAT. Bindings carry the application's
  declared row; a match among declared candidates is UNCONFIRMED, names every matching row and admits by the
  declaration (as backlog D18 for Lichuan). `exactModel` stays false. IDX hardware words select no EPOS4 row
  (EP-G10).
- `1000` = 0x0000012E or `1018:03` = 0x00000000 is the program-stopped state with the bootloader active (EPAN p48,
  Tables 4-32 and 4-33). It is its own identity state and refuses all dependent work; the profile never writes
  `1F51` to leave it.
- No firmware lock (prompt 57: firmware identity is reported and never refuses). The read `1018:03` high word
  (software version, EPFW p75) selects only the documented lower-firmware gates of [03 item 3](03_reads_identity.md)
  (EPRN pp3-9). Each gate refuses only its own operation before TX and names the gate. Any other value (0x0181 on
  a non-Micro row, a later release such as 0x0190) runs as firmware unqualified under the 0x0180 row, with the
  declared and observed identities in every result. An unread `1018:03` refuses only the gated operations and
  names the missing read. An optional settable "reviewed firmware only" guard, off by default, may refuse
  unqualified firmware; every affected result names its setting.

## Owner, bus and safety rules

- One receive owner per physical interface; heartbeat, PDO and EMCY dispatch continues during SDO work. EPOS4
  frames are 11-bit Classical CAN only (EPCOM p24). A data frame on the drive's own TxPDO COB-ID raises 0x8150
  with the Abort connection reaction (EPFW p277, EP-D18).
- Default to one protocol domain per interface. With a raw domain on the same interface, EPOS4 consumes seam S9
  (prompt 63) and reruns `mixed_protocol`. Until a contract update keys prompt 63's shared-mode refusal by
  profile, this family's write preflight refuses `2000` and `2001` on a SHARED interface, beside prompt 63's own
  refusal of the communication objects (`adapters/canopennode/SdoClient.cpp` `permitsProtocolTransfer`). A shared
  bus with another CANopen family needs stage 11's identifier check, which extends prompt 63's
  `adapters/owner/IdentifierPlan.h` and is never a family copy.
- Ownership premise per canopen_shared 02 "Operation admission". These act outside the owner: EPOS Studio or
  another master on USB or RS232, including the gateway through which a USB/RS232 master reaches every other
  EPOS4, EPOS2 or CiA 301 node on the bus by SDO (EPCOM p45; EPFW p62); a wired input with function 27 "Drive
  enable" or 28 "Quick stop" in `3142` (EPFW p190); any other CAN master. An application that allows them
  declares the exception per interface, and the dependent evidence (S13 approvals, halt and controlword records,
  PDO maps, persistence baselines) is reported unqualified. USB and RS232 writes are invisible on CAN, so only
  that declaration covers them. The EP-G02 export runs with no live binding on that drive.
- Settable guards, each set per binding and named in every result it affects:
  - Foreign SDO/NMT detection, on by default: a CAN-visible SDO request to a bound node or an NMT command that
    this owner did not send marks the dependent evidence unqualified and is reported. It never blocks a stop,
    and nothing proves the absence of foreign traffic.
  - NMT and restart admission without torque, on by default (prompt 77's settable-guard pattern): a targeted
    NMT Stop, Reset Node or Reset Communication, the 0x8120/0x8130 recovery included, needs a fresh `6041` in
    Not ready to switch on, Switch on disabled, Ready to switch on or Fault and no operation of this library
    admitted, in flight or unresolved on the binding. Stage 09 holds the per-command table.
  - Configuration quiescence, on by default: settings that the drive accepts while enabled are written only
    from a quiescent drive (stage 08 defines the states and exemptions).
  - PDO persistence, on by default: a `1010` save is admitted only after a boot-up observed in the current owner
    session, with no PDO communication or mapping write by this library on the binding since then and none
    unresolved (stage 10 item 5).
  - Single-master, on by default: while a valid RxPDO maps `6040` or a set value, enable, mode select and motion
    need the application's single-master declaration (04 item 3a).
  - "Reviewed firmware only", off by default (Identity and applicability).
- No implicit enable, mode change, homing, fault reset, NMT command, LSS command, node-ID or bit-rate change, PDO
  remap, heartbeat consumer change, `1010` save, `1011` restore or `1003` history clear on startup, selection,
  probe, read, recovery or self-repair. `1F51` is never written (it can erase the flash, EPFW pp120-123).
- NMT Stop or Enter Pre-operational is not a motor stop; a host heartbeat does not prove the drive reacts to host
  loss; Quick stop leaves the motor energized; local cancel and recovery are not stops. The documented recovery
  for 0x8120 and 0x8130 sends NMT Reset Communication before the fault reset (EPFW pp276-277); it is an explicit
  user operation under stage 09's NMT admission.
- Write preflight per canopen_shared 02 "Operation admission": before its first changing step, an operation checks
  every download it may issue against the ledger's `review.write_policy` (encoding, access, hardware row,
  firmware gate, mode and, on a SHARED interface, the refusal above). An unresolved or inapplicable row blocks the
  whole operation with zero TX; for example `605D`, `607C` or `60B2` in CSV on firmware below 0x0180.
- One deadline per canopen_shared 02: one immutable operation deadline, captured at preparation, bounds every
  transfer, queue, dispatch and polling deadline; `now >= deadlineUs` expires and is checked before each changing
  step. Coverage rows name the deadline. Stages 04-10 test each withheld write (zero changing TX) and a cumulative
  delay in which every reply meets its own timeout but the deadline arrives before the trigger (no trigger TX).
- CAN TX, SDO confirmation, statusword change, setpoint acknowledge, target reached and physical standstill are
  separate evidence. An unconfirmed write keeps `UNKNOWN` execution; no write is replayed automatically.

## Verification

Inspect `.github/workflows/verify.yml`, [verification.md](../../../verification.md) and
[firmware_examples.md](../../../firmware_examples.md) first and reuse their commands:

```text
python scripts/check_promptset.py                      # links, tables, reference manifests
python scripts/check_promptset.py --check-git-ref INDEX # reference or ledger changes, then HEAD after commit
git diff --check
python scripts/check_repository.py
python scripts/check_maxon_epos4_ledger.py             # from stage 01
python scripts/generate_maxon_epos4_objects.py --check # from stage 02
python scripts/check_maxon_epos4_operations.py         # from stage 02
python scripts/verify.py --mode quick --build-dir .build/epos4-quick
python scripts/verify.py --mode full --compiler gcc --build-dir .build/epos4-gcc
python scripts/check_firmware.py --target arduino
python scripts/check_firmware.py --target idf --idf-path "<ESP-IDF 5.5.5>" --idf-python "<IDF Python>"
python scripts/check_firmware.py --target component --idf-path "<ESP-IDF 5.5.5>" --idf-python "<IDF Python>"
```

Use the pinned ESP-IDF 5.5.5 named by verification.md (side-by-side install per the parent AGENTS); never
install ESP-IDF globally. A new profile, public API, cross-module integration, persistence or check-registration
change is major: verify required CI on the exact final pushed commit and fix confirmed failures without weakening
checks. Documentation-only stage edits need local checks, not a CI dispatch. Report checks not run honestly.

## Hardware

No EPOS4 fixture is established. Follow the
[family bench requirements](../canopen_shared/02_profile_integration_contract.md#family-bench-requirements).
**Never send EPOS4 frames to the CL86-C bench (COM15) or its nodes.**
The standing CL86-C authorization and prior campaign waivers apply only to that
bench. Record owner actions for the EDS export and fixture in this stage's
report and family progress file. Continue independent work. Before any later
EPOS4 bench step, establish board, transceiver, drive order number and firmware, motor, sensor and brake wiring,
STO wiring or idle connector (EPHW pp36, 66), the node-ID and bit-rate setting (DIP switch SW1 on the Compact
50/5 CAN, EPHW pp41-43; motherboard pins B29-B34 on the Module 50/5, EPHW pp23-24, 73-74), node, bit rate, free-shaft
arrangement and applicable authorization, and derive the family's forbidden-write and allowed-RAM lists from the
ledger. These EPHW pages cover the Compact 50/5 CAN and Module 50/5 only; other rows need their own hardware
reference. Software timestamps do not prove electrical timing.

## Handoff and progress

Each stage writes `docs/reports/maxon_epos4_canopen_<NN>.md` and updates `PROGRESS.md` in this directory with:

1. Commits and push result; source and sibling revisions with adopted or rejected behavior.
2. Operations implemented versus gated, by ledger key and EP-G/EP-D identifier.
3. Local checks and exact-commit CI, including those not run or blocked.
4. Hardware NOT RUN, or the exact fixture, firmware, configuration and raw evidence.
5. DOCUMENTATION and MAINTAINABILITY records; seams claimed, landed or extended; public API/CLI and coverage
   changes; next prerequisites and deferred owner actions.

Software states are NOT STARTED, IN PROGRESS, SOFTWARE COMPLETE, PARTIAL or BLOCKED. SOFTWARE COMPLETE is used as
canopen_shared 02 defines it, for the owned software scope only. Hardware evidence has its own column, and a
completed stage never implies that any variant, firmware or mode passed hardware qualification.
