# maxon EPOS4 CANopen profile promptset

Prepared 2026-11-19. **Source collection and prompt preparation complete. All implementation stages are NOT
STARTED; maxon EPOS4 hardware is NOT TESTED.**

Committed 2026-12-05 without an audit round. Unlike the other family sets, it was not reviewed against the
shared-contract revisions made after 2026-11-19 18:40 (see the [shared audit application](../canopen_shared/audit_application.md)).
Recheck it against [canopen_shared](../canopen_shared/) and audit it before any stage is executed. The pack's
original PDFs and extracts are local-only, not in the repository; its README explains how to obtain them.

Add maxon EPOS4 CAN variants as an independent concrete CANopen/CiA 402 servo profile inside MotorControl-CAN,
beside Lichuan C and any family that lands first. Start from the
[reference pack](../../reference/maxon_epos4_canopen/README.md), its
[evidence review](../../reference/maxon_epos4_canopen/review.md) with discrepancies **EP-D01..EP-D27** (stage 01
adds EP-D28, found while preparing this set), the
[CANopen principles pack](../../reference/canopen_principles/principles.md) and the
[execution contract](execution_contract.md). These are required context for every stage. Dispatch one stage at a
time and carry its handoff into the next. Creating this promptset does not execute it.

This family is the servo contrast to the stepper profiles. Its position is in main-sensor increments, its velocity
in rpm with a decimal prefix and its acceleration in rpm/s; it has feedback and motor data that the host must read,
not assume; it adds cyclic synchronous modes that consume a host SYNC. Common operations (reads, enable, release,
mode select, finite position and velocity, homing, stops, fault reset, save) use the common vocabulary of
[CONVENTIONS](../CONVENTIONS.md) section 3 where the meaning matches the stepper profiles. Servo-only behavior
(sensor and motor configuration, CSP/CSV/CST, torque in per mille of `6076`) stays typed native profile API.

## Scope

- **First target:** EPOS4 Compact 50/5 CAN, order number **541718** (Module 50/5 534130 on the CB 50/5 CAN board
  534133, EPHW p8), hardware version **0x6150** (high word of `1018:02`), standard firmware **0x0180** with
  application number and version 0x0000 (EPRN p1, p3; EPFW p75, p287). The expected `1018:02`/`1018:03` values
  0x61500000/0x01800000 are inferred from the field definitions, not shown in any document (review section 4).
- **Variant rows**, each identity-gated and needing its own defaults table and exported EDS (EPFC pp2, 8, 15;
  EPRN p1; review 1.2): Micro 24/1.5 CAN 951711 (0x6851, firmware 0x0181), Micro 24/5 CAN 638328 (0x6850),
  Module 24/1.5 536630 and Compact 24/1.5 CAN 546714 (0x6050), Module 50/5 534130 (0x6150), Module 50/8 504384
  and Compact 50/8 CAN 520885 (0x6551), Module 50/15 504383 and Compact 50/15 CAN 520886 (0x6552), Module and
  Compact 60/20 with and without STO 833716/894249/894250/833726 (0x6553, EP-D12), EPOS4 50/5 546047 (0x6350),
  EPOS4 70/15 594385 (0x6450), Disk 60/8 CAN 688770 (0x6A50), Disk 60/12 CAN and CAN SSC 688775/709859 (0x6B50).
  The Module rows apply only on a motherboard with the CAN interface; `1018` cannot tell them from the Compact.
- **Firmware rows:** 0x0180 is the reviewed row. 0x0170 lacks `605D`, `607C`, the CSV torque offset and the
  halt-in-homing and disabled-state target fixes; below 0x0170 also lacks `1029`, the PPM/HMM position window
  and the node-ID 255 default; below 0x0160 lacks LSS (EPRN pp3-4; EPAN p49). 0x0181 exists only for the Micro
  24/1.5. A non-zero application number is custom firmware and is out of scope.
- **Later row:** maxon IDX 56/70 (hardware 0x6751/0x6650, separate binaries, review 1.3, EP-D24). It is rejected
  by identity until it has its own pack, EDS and configuration ID.
- **Excluded:** EtherCAT-only order numbers and objects (`1C00`-`1C33`, `F000`-`F050`), RS232/USB, firmware
  download and program control (`1F50`, `1F51`), EPOS Studio auto-tuning, analog set values (EPFW pp201-205,
  not reviewed), STO certification, profile torque, velocity and interpolated position modes (absent from `6502`,
  EPFW p257), extended identifiers and CAN FD (EPCOM p24), EPOS2/EPOS3 and ESCON.

## Stages

| Stage | Deliverable | Dependencies and gates |
| --- | --- | --- |
| 01 | [Evidence intake, object ledger and coverage](01_evidence_and_coverage.md) | canopen_shared 01 refresh; ledger commit needs EP-G01; EDS fields stay gated on EP-G02 |
| 02 | [Generated tables, native value codecs and operation map](02_object_tables.md) | 01 ledger; seam S7; EDS cross-check mode gated on EP-G02 |
| 02b | [Profile registration and console family](02b_profile_integration.md) | 02; seams S1, S2, S3 mechanism, S6 per canopen_shared 02 |
| 03 | [Typed reads, identity and capabilities](03_reads_identity.md) | 02b; EP-G03/EP-G04 gate interpretations, not the reads |
| 04 | [State machine, enable, release, stops and fault reset](04_state_machine_and_stops.md) | 03; S3 shape, S8 decision; EP-G05/EP-G07 for qualification |
| 05 | [Units and profile position mode](05_units_and_position.md) | 03-04; rate-scale core change; EP-G04 |
| 06 | [Profile velocity mode](06_profile_velocity.md) | 04-05 |
| 07 | [Homing, software limits and limit inputs](07_homing_and_limits.md) | 03-05, 08b input facts; prompt 77; EP-G08 |
| 08a..08d | [Motor and sensor, I/O and brake, protection, controller settings](08_drive_settings.md) | 03-04; four independently delivered blocks |
| 09 | [PDO, SYNC, EMCY and host-loss settings](09_pdo_sync_emcy.md) | 03-04; prompts 17, 18, 51; EP-G02, EP-G05 |
| 09b | [Cyclic synchronous position, velocity and torque](09b_cyclic_modes.md) | 05, 06, 08a, 09; EP-G06; no common effort API without a main-sequence decision |
| 10 | [Commissioning, communication and persistence](10_commissioning_and_persistence.md) | 03-04, 08, 09; EP-G09 |
| 11 | [Console and mixed-profile integration](11_console_and_integration.md) | Implemented subsets of 02b-10; prompts 64, 65, 75 |
| 12A | [First-contact questions](12a_first_contact.md) | Optional when an EPOS4 fixture exists; each question after its stage |
| 12B | [Qualification and release reconciliation](12_qualification_and_release.md) | Exact EPOS4 fixture for HIL; software closeout can proceed |

Dependencies are semantic prerequisites, not a demand to guess missing behavior or leave independent software
idle. A stage may finish a usable subset while named operations stay gated. Implementation, host tests, firmware
builds and physical qualification are separate columns. Every unimplemented documented function stays in the
coverage denominator. Stage 08 is split into four blocks and stage 09 into network services (09) and cyclic modes
(09b) because each has its own state preconditions, invalidation rules and evidence; stage 12 follows the
MotorControl-RS model with optional first contact (12A) before closeout (12B).

## Prepared artifacts

- The [reference pack](../../reference/maxon_epos4_canopen/README.md): 13 stored originals (Firmware Specification
  rel13740, 310 pages; Communication Guide rel13604; Application Notes rel13581; Feature Chart rel13574; Compact
  50/5 Hardware Reference rel12740; Firmware Version Readme rel13566; setup release notes; EDS export guide and
  support article; product page; IDX specification, readme and page), extracts and
  [SOURCES.json](../../reference/maxon_epos4_canopen/SOURCES.json) with sizes, SHA-256 and retrieval attempts.
- **No EDS.** maxon does not publish EPOS4 EDS files; they are exported with EPOS Studio for an exact
  hardware/firmware pair (EPEDS; EPEDSG p1). The inferred export name is
  `maxon_motor_EPOS4_0180h_6150h_0000h_0000h.eds` (EP-D23). Stage 01 builds the ledger from the Firmware
  Specification and gates every EDS-dependent check on the owner exporting it (EP-G02).
- The pack is in the working tree, not committed. The [family selection](../../audit/2026-11-19_family_selection.md)
  keeps it out of the repository until the owner decides whether to keep files fetched with browser-style request
  headers (EP-G01).
- Rights: every maxon document reserves all rights; the files are internal engineering evidence, outside the
  library license and excluded from packages.

These are research inputs, not implemented tables or proof that a drive runs the documented firmware. The
existing EPOS4 test-only contrast fixtures ([profile contract](../../profile_contract.md),
[prompt 46 source review](../../audit/PROMPT_46_CONTRAST_SOURCES.md)) stay test-only and are not profile evidence.

## Preparation verification

Run `python scripts/check_promptset.py` and `git diff --check` for this bundle. They check links, tables and the
reference manifests; they compile nothing. On 2026-11-19 the checker passed with these files present. No source,
firmware, CI or hardware check ran for this preparation, and no product API or runtime behavior changed.

## Relationship to the main sequence and the shared seams

The [shared prerequisites](../canopen_shared/README.md) and the binding
[profile integration contract](../canopen_shared/02_profile_integration_contract.md) apply to every stage from 02b.
This family may land, if it is the first family to reach them: **S1** inventory entry, **S2** profile identity
on a binding and foreign-profile refusal, **S3** per-profile best-effort stop shape, **S6** console family entry
and per-record JSONL profile, **S7** per-family ledger, generator and operation checker. If another family landed
a seam first, this family extends it and never builds a copy. **S8** (shared CiA 402 helpers) is extracted only
if stage 04 shows that Lichuan and EPOS4 need identical, evidenced semantics. **S4** (prompt 64 axis interface),
**S5** (prompt 65 package components) and **S9** (prompt 63 mixed protocols) are consumed from their prompts only;
EPOS4 is CANopen and needs no S9 work, but a shared bus with Lichuan still needs the identifier plan of stage 11.

Main-sequence prompts this family consumes: [17](../17_pdo_observations.md) and [18](../18_pdo_configuration.md)
(PDO observation and configuration), [51](../51_sync_producer.md) (host SYNC producer, needed by 09b),
[53](../53_multi_axis.md) (multi-axis owner), [55](../55_self_repair.md) (retry classes and SDO reuse markers),
[57](../57_regular_drive_operations.md) (enable, release and mode-select policy), [64](../64_common_axis_interface.md),
[65](../65_application_package.md), [73](../73_timing_freshness_guards.md),
[75](../75_runtime_node_table.md) and [77](../77_switch_ready_homing_limits.md). A family stage whose consumed
artifact is missing records that feature Blocked and continues with independent work, as COMMON requires.
