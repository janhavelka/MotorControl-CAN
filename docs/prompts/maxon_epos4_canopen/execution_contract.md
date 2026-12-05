# Execution contract for every EPOS4 stage

Binding for every stage of this promptset, together with root [AGENTS.md](../../../AGENTS.md),
[COMMON.md](../COMMON.md) (including the owner-absence section) and the
[profile integration contract](../canopen_shared/02_profile_integration_contract.md). Where this contract is
stricter, it applies; it never relaxes a shared rule.

## Read order

1. Root AGENTS, COMMON, this contract, the [promptset index](README.md) and the selected stage.
2. [CONVENTIONS](../CONVENTIONS.md) sections 1-4 and 6, [DOCUMENTATION](../DOCUMENTATION.md),
   [MAINTAINABILITY](../MAINTAINABILITY.md), [DELEGATION](../DELEGATION.md), the stage's
   [MULTIDRIVE](../MULTIDRIVE.md) rows, [ADD_DRIVE](../ADD_DRIVE.md) and the
   [multi-drive decision](../../multidrive_decision.md).
3. [canopen_shared](../canopen_shared/README.md) 01 and 02, the [owner guide](../../can_owner.md), the
   [communication practice](../../communication_practice.md) and the [CLI contract](../../cli_contract.md).
4. The [pack README](../../reference/maxon_epos4_canopen/README.md), [review](../../reference/maxon_epos4_canopen/review.md),
   [SOURCES.json](../../reference/maxon_epos4_canopen/SOURCES.json), the
   [CANopen principles pack](../../reference/canopen_principles/principles.md) and, once they exist, the family
   ledger, `docs/prompts/maxon_epos4_canopen/PROGRESS.md` and the previous stage report.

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

Family `maxon_epos4` (canopen_shared 02 naming): `include/MotorControlCAN/profiles/maxon_epos4/`,
`src/profiles/maxon_epos4/`, namespace `MotorControlCAN::MAXON_EPOS4`, `DriveProfile::MAXON_EPOS4`,
`Manufacturer::MAXON`, inventory and JSONL `profileId` `maxon_epos4`; ledger
`docs/reference/maxon_epos4_objects.json`, operation map `docs/reference/maxon_epos4_operations.json`,
`scripts/check_maxon_epos4_ledger.py`, `scripts/generate_maxon_epos4_objects.py`,
`scripts/check_maxon_epos4_operations.py`, coverage `docs/maxon_epos4_coverage.md`, reports
`docs/reports/maxon_epos4_<NN>.md`, fake server `test/support/MaxonEpos4Drive.h`, console module
`examples/common/MaxonEpos4Console.{h,cpp}` with the proposed command family `epos4`. Stage 02b confirms these
names before code lands. The pack keeps its recorded path `docs/reference/maxon_epos4_canopen/`; canopen_shared 02
names `docs/reference/<family>/`, so record the difference rather than moving retained evidence.

## Evidence and supported behavior

- Original PDF pages are authoritative for what is documented; check rendered pages where a table, figure or
  formula matters. The extracts and the review are intake aids. Cite `<source id> p<one-based page>`.
- Carry **EP-D01..EP-D27**, and EP-D28 once stage 01 records it, by ID. Close one only with new cited evidence (an exported EDS, a vendor statement or a
  recorded measurement); keep the original claims side by side in the ledger's `conflicts`.
- No generic CiA 402 assumption. In particular: `605A` accepts only 6 and holds torque in Quick stop active;
  `605B` defaults to 0, which switches the power stage off without a ramp; `6007` accepts only 2 and 3; `1029:01`
  accepts only 0 and 1 and has no Stopped reaction; TPDO types are 1, 253 and 255 only and RPDO types 1 and 255;
  there is no TPDO event timer, no `1006`/`1007`/`1019`, no SYNC production and no node guarding object; homing
  method 37 moves by `30B1` when enabled; position, velocity and acceleration units are restricted to the
  `60A8`/`60A9`/`60AA` values of EPFW pp234-236 (review sections 3, 5-8).
- Unsupported or unresolved operations return `UNSUPPORTED` (with the operation's `CAPABILITY` detail) or a
  reviewed rejection before admission or TX. No placeholder API, success stub or raw-object escape hatch counts as
  coverage. An RW flag grants no write; no EDS or documented default is written at initialization.
- The Firmware Specification replaces the missing EDS as the ledger's source. Every EDS-dependent field stays
  null and gated on EP-G02 until an exported, hashed EDS for the matching hardware and firmware is reconciled.

| Gate | Fact needed | Resolved by | Blocks until resolved |
| --- | --- | --- | --- |
| EP-G01 | Pack retention | Owner keeps the pack, or re-downloads it in a browser with matching hashes; lead commits it with `--check-git-ref INDEX`, then `HEAD` | Committing anything that cites the pack |
| EP-G02 | Exported EDS | Owner exports it from EPOS Studio for the actual drive or firmware registration; no agent runs vendor tools | EDS columns, cross-check mode, EP-D01/D02/D08/D18 dispositions |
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
  0xFB proves the vendor ID, not the model or firmware. Selection performs no I/O; identity is an explicit read;
  a mismatch refuses dependent work.
- `1018:02` high word 0x6150 is shared by Module 50/5, Compact 50/5 CAN and Compact 50/5 EtherCAT (EPRN p1;
  EPFW p75), and `2010` only tells CANopen from EtherCAT. Like backlog D18 for Lichuan, a matching identity does
  not establish the order number: bindings carry the application's declared row, and the profile checks the read
  against that row. `exactModel` stays false. IDX hardware words select no EPOS4 row (EP-G10).
- Firmware features are gated on the read `1018:03` software word with a matched hardware word and application
  number 0x0000 (README scope). Unknown firmware keeps the dependent operations gated even when reads succeed.

## Owner, bus and safety rules

- One receive owner per physical interface; heartbeat, PDO and EMCY dispatch continues during SDO work. EPOS4
  frames are 11-bit Classical CAN only (EPCOM p24). Default to one protocol domain per interface; a shared bus with
  another CANopen family needs stage 11's identifier plan. A data frame on the drive's own TxPDO COB-ID raises
  0x8150 with the Abort connection reaction (EPFW p277, EP-D18).
- No implicit enable, mode change, homing, fault reset, NMT command, LSS command, node-ID or bit-rate change, PDO
  remap, heartbeat consumer change, `1010` save, `1011` restore or `1003` history clear on startup, selection,
  probe, read, recovery or self-repair. `1F51` is never written (it can erase the flash, EPFW pp120-123).
- NMT Stop or Enter Pre-operational is not a motor stop; a host heartbeat does not prove the drive reacts to host
  loss; Quick stop leaves the motor energized; local cancel and recovery are not stops. The NMT Reset
  Communication that 0x8120 and 0x8130 need before a fault reset (EPFW pp276-277) is an explicit user operation.
- CAN TX, SDO confirmation, statusword change, setpoint acknowledge, target reached and physical standstill are
  separate evidence. An unconfirmed write keeps `UNKNOWN` execution; no write is replayed automatically. One
  immutable deadline per operation; `now >= deadlineUs` expires.

## Verification

Inspect `.github/workflows/verify.yml`, [verification.md](../../verification.md) and
[firmware_examples.md](../../firmware_examples.md) first and reuse their commands:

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

No EPOS4 fixture exists and the owner is away (COMMON). **Never send EPOS4 frames to the CL86-C bench (COM15) or
its nodes**; the standing bench authorization and the absence waiver describe that bench only. Owner actions (EDS
export, pack retention, a fixture) go into the [deferred table](../README.md#deferred-to-owner-return) without
waiting. Before any later EPOS4 bench step, establish board, transceiver, drive order number and firmware, motor,
sensor and brake wiring, STO wiring or idle connector (EPHW pp36, 66), DIP switches (EPHW pp41-43), node, bit rate,
free-shaft arrangement and applicable authorization, and derive the family's forbidden-write and allowed-RAM lists
from the ledger. Software timestamps do not prove electrical timing.

## Handoff and progress

Each stage writes `docs/reports/maxon_epos4_<NN>.md` and updates `PROGRESS.md` in this directory with:

1. Commits and push result; source and sibling revisions with adopted or rejected behavior.
2. Operations implemented versus gated, by ledger key and EP-G/EP-D identifier.
3. Local checks and exact-commit CI, including those not run or blocked.
4. Hardware NOT RUN, or the exact fixture, firmware, configuration and raw evidence.
5. DOCUMENTATION and MAINTAINABILITY records; seams landed or extended; public API/CLI and coverage changes;
   next prerequisites and deferred owner actions.

Software states are NOT STARTED, IN PROGRESS, SOFTWARE COMPLETE, PARTIAL or BLOCKED. SOFTWARE COMPLETE is
canopen_shared 02's COMPLETE for the owned software scope only. Hardware evidence has its own column, and a
completed stage never implies that any variant, firmware or mode passed hardware qualification.
