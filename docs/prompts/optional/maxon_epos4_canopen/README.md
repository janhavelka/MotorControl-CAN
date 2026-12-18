# maxon EPOS4 CANopen profile promptset

Prepared 2026-11-19. **Source collection and prompt preparation complete. All implementation stages are NOT
STARTED; maxon EPOS4 hardware is NOT TESTED.**

Audit round 1 was applied on 2026-12-05, reconciling the set with the current [canopen_shared](../canopen_shared/)
contract and the sibling family sets; see the [audit](audit.md) and the [audit application](audit_application.md).
The pack's original PDFs and extracts are local-only, not in the repository; its README explains how to obtain
them.

Add maxon EPOS4 CAN variants as an independent concrete CANopen/CiA 402 servo profile inside MotorControl-CAN,
beside Lichuan C and any family that lands first. Start from the
[reference pack](../../../reference/maxon_epos4_canopen/README.md), its
[evidence review](../../../reference/maxon_epos4_canopen/review.md) with its discrepancy list (EP-D01..EP-D27, and
EP-D28 onward as recorded there), the
[CANopen principles pack](../../../reference/canopen_principles/principles.md) and the
[execution contract](execution_contract.md). These are required context for every stage. Dispatch one stage at a
time and carry its handoff into the next. Creating this promptset does not execute it.

This family is the servo contrast to the stepper profiles. Its position is in main-sensor increments, its velocity
in rpm with a decimal prefix and its acceleration in rpm/s; it has feedback and motor data that the host must read,
not assume; it adds cyclic synchronous modes that consume a host SYNC. Common operations (reads, enable, release,
mode select, finite position and velocity, homing, stops, fault reset, save) use the common vocabulary of
[CONVENTIONS](../../CONVENTIONS.md) section 3 where the meaning matches the stepper profiles. Servo-only behavior
(sensor and motor configuration, CSP/CSV/CST, torque in per mille of `6076`) stays typed native profile API.

## Scope

- **First target:** EPOS4 Compact 50/5 CAN, order number **541718** (Module 50/5 534130 on the CB 50/5 CAN board
  534133, EPHW p8), hardware version **0x6150** (high word of `1018:02`), standard firmware **0x0180** with
  application number and version 0x0000 (EPRN p1, p3; EPFW p75, p287). Identity compares these documented fields;
  a composed `1018:02`/`1018:03` word such as 0x61500000/0x01800000 appears in no document and is a derived
  illustration only (review section 4).
- **Variant rows**, each identity-gated and needing its own defaults table and exported EDS (EPFC pp2, 8, 15;
  EPRN p1; review 1.2): Micro 24/1.5 CAN 951711 (0x6851, firmware 0x0181), Micro 24/5 CAN 638328 (0x6850),
  Module 24/1.5 536630 and Compact 24/1.5 CAN 546714 (0x6050), Module 50/5 534130 (0x6150), Module 50/8 504384
  and Compact 50/8 CAN 520885 (0x6551), Module 50/15 504383 and Compact 50/15 CAN 520886 (0x6552), Module and
  Compact 60/20 with and without STO 833716/894249/894250/833726 (0x6553, EP-D12), EPOS4 50/5 546047 (0x6350),
  EPOS4 70/15 594385 (0x6450), Disk 60/8 CAN 688770 (0x6A50), Disk 60/12 CAN and CAN SSC 688775/709859 (0x6B50).
  The Module rows apply only on a motherboard with the CAN interface; `1018` cannot tell them from the Compact.
- **Firmware rows:** 0x0180 is the reviewed row. There is no firmware lock: the read software version selects
  only the documented lower-firmware gates, and each refuses only its own operation
  ([03 item 3](03_reads_identity.md); execution contract "Identity and applicability"). The release history
  (EPRN pp3-9; EPFW pp287-294) gives: 0x0130 CSP; 0x0140 CSV, gear, current-threshold homing, the drpm/crpm/mrpm
  prefixes and software limits active when unreferenced; 0x0150 dual loop, the 10^-4..10^-6 rpm prefixes and encoder index
  supervision;
  0x0160 LSS, touch probe, analog set value and STO state display; 0x0170 `1029`, the PPM/HMM position window, the
  node-ID 255 default, `30A1:09`, `30A2:05`, the voltage and thermal limit and PWM duty-cycle objects, SSI homing with a virtual index,
  encoder index type 3 and the
  `30A1:02` unit change (EPRN p4; EPFW p168); 0x0180 `605D`, `607C`, the CSV torque offset and the halt-in-homing
  and disabled-state target fixes (EPRN p3). The first edition for 541718 and 534130 is 0x0110 (EPRN p1). 0x0181
  exists only for the Micro 24/1.5 (EPRN p3); on another row it, like any later release, runs as firmware
  unqualified under the 0x0180 row. A non-zero application number or version is custom firmware and is out of
  scope.
- **Later row:** maxon IDX 56/70 (hardware 0x6751/0x6650, separate binaries, review 1.3, EP-D24). It is rejected
  by identity until it has its own pack, EDS and configuration ID.
- **Excluded:** EtherCAT-only order numbers and objects (`10F3`, `1C00`-`1C33`, `2101`, `F000`-`F050`; EPFW
  pp64-65), RS232/USB, firmware download and program control (`1F50`, `1F51`), EPOS Studio auto-tuning, analog
  set values (`3170`, `3171` and the `3161` values 8 and 9; EPFW pp199, 201-205), touch probe, STO
  certification, profile torque, velocity and interpolated position modes (absent from `6502`, EPFW p257),
  extended identifiers and CAN FD (EPCOM p24), EPOS2/EPOS3 and ESCON.

## Stages

| Stage | Deliverable | Dependencies and gates |
| --- | --- | --- |
| 01 | [Evidence intake, object ledger and coverage](01_evidence_and_coverage.md) | canopen_shared 01 refresh; S7 claim before the checker is registered; EDS fields stay gated on EP-G02 |
| 02 | [Generated tables, native value codecs and operation map](02_object_tables.md) | 01 ledger; seam S7; EDS cross-check mode gated on EP-G02 |
| 02b | [Profile registration and console family](02b_profile_integration.md) | 02; seams S1, S2 with the S3, S10 and S13 default denies, S6 per canopen_shared 02; console Blocked until S4's read path is profile-neutral |
| 03 | [Typed reads, identity and capabilities](03_reads_identity.md) | 02b; EP-G03/EP-G04 gate interpretations, not the reads |
| 04 | [State machine, enable, release, stops and fault reset](04_state_machine_and_stops.md) | 03; S3 per-binding opt-in; S8 decision; 09 for item 8; EP-G05/EP-G07 for qualification |
| 05 | [Units and profile position mode](05_units_and_position.md) | 03-04; 07 item 7a (limit admission); rate-scale core change; EP-G04 |
| 06 | [Profile velocity mode](06_profile_velocity.md) | 04-05; 07 item 7a (limit admission); stop path |
| 07 | [Homing, software limits and limit inputs](07_homing_and_limits.md) | 03-05, 08b input facts; prompt 77; stop path; EP-G08 |
| 08a..08d | [Motor and sensor, I/O and brake, protection, controller settings](08_drive_settings.md) | 03-04; four independently delivered blocks |
| 09 | [PDO, SYNC, EMCY and host-loss settings](09_pdo_sync_emcy.md) | 03-04; prompts 17, 18, 51, 61; S11, S13; 11 item 4 before Start or a COB-ID change; EP-G02, EP-G05 |
| 09b | [Cyclic synchronous position, velocity and torque](09b_cyclic_modes.md) | 05, 06, 08a, 09; S13, S14; EP-G06; no common effort API without a main-sequence decision |
| 10 | [Commissioning, communication and persistence](10_commissioning_and_persistence.md) | 03-04, 08, 09; S13 for Reset Node; EP-G09 |
| 11 | [Console and mixed-profile integration](11_console_and_integration.md) | Implemented subsets of 02b-10; prompts 61, 63, 64, 65, 75; S4 console read path |
| 12A | [First-contact questions](12a_first_contact.md) | Optional when an EPOS4 fixture exists; each question after its stage, with its evidence path |
| 12B | [Qualification and release reconciliation](12_qualification_and_release.md) | Exact EPOS4 fixture for HIL; software closeout can proceed |

Dependencies are semantic prerequisites, not a demand to guess missing behavior or leave independent software
idle. A stage may finish a usable subset while named operations stay gated. Implementation, host tests, firmware
builds and physical qualification are separate columns. Every unimplemented documented function stays in the
coverage denominator. Stage 08 is split into four blocks and stage 09 into network services (09) and cyclic modes
(09b) because each has its own state preconditions, invalidation rules and evidence; stage 12 follows the
MotorControl-RS model with optional first contact (12A) before closeout (12B).

## Prepared artifacts

- The [reference pack](../../../reference/maxon_epos4_canopen/README.md): 13 originals (Firmware Specification
  rel13740, 310 pages; Communication Guide rel13604; Application Notes rel13581; Feature Chart rel13574; Compact
  50/5 Hardware Reference rel12740; Firmware Version Readme rel13566; setup release notes; EDS export guide and
  support article; product page; IDX specification, readme and page), 10 extracts and
  [SOURCES.json](../../../reference/maxon_epos4_canopen/SOURCES.json) with sizes, SHA-256 and retrieval attempts.
- EP-G01 is closed by the owner decision of 2026-12-05 (`c16add68`): the promptset, the pack README, the review and
  SOURCES.json are committed; the originals and extracts are local-only (`retention: local_only`, Git-ignored).
  No vendor original or extract enters Git.
- **No EDS.** maxon does not publish EPOS4 EDS files; they are exported with EPOS Studio for an exact
  hardware/firmware pair (EPEDS; EPEDSG p1). The inferred export name is
  `maxon_motor_EPOS4_0180h_6150h_0000h_0000h.eds` (EP-D23). Stage 01 builds the ledger from the Firmware
  Specification and gates every EDS-dependent check on the owner exporting it (EP-G02).
- Rights: every maxon document reserves all rights; the files are internal engineering evidence, outside the
  library license and excluded from packages.

These are research inputs, not implemented tables or proof that a drive runs the documented firmware. The
existing EPOS4 test-only contrast fixtures ([profile contract](../../../profile_contract.md),
[prompt 46 source review](../../../audit/PROMPT_46_CONTRAST_SOURCES.md)) stay test-only and are not profile evidence.

## Preparation verification

Run `python scripts/check_promptset.py` and `git diff --check` for this bundle. They check links, tables and the
reference manifests; they compile nothing. On 2026-11-19 the checker passed with these files present. No source,
firmware, CI or hardware check ran for this preparation, and no product API or runtime behavior changed.

## Relationship to the main sequence and the shared seams

The [shared prerequisites](../canopen_shared/README.md) and the binding
[profile integration contract](../canopen_shared/02_profile_integration_contract.md) apply to every stage, from 01.
Seams follow the claim protocol of the shared README: recheck its seam table and the Git log; extend or wait for a
claimed or landed seam; otherwise record the claim before the first shared edit. No seam is pre-assigned to this
family. It may claim and land, if first: **S1**; **S2** (with the S3, S10 and S13 default denies in the S2
commit); the **S3** per-binding shape; **S6**; **S7**; the **S10** policy; **S11** host heartbeat; **S12** only if
a node-guarding need is accepted (TxPDO type 253 stays refused, D9);
the full **S13** (first family whose devices act on SYNC); **S14**.
**S8** (shared CiA 402 helpers) is extracted only if stage 04 shows that Lichuan and EPOS4 need identical,
evidenced semantics. **S4** and **S5** are consumed from prompts 64 and 65 (software implemented at `066158a5` and
`ff96e72f`); the console read path (`examples/common/ProbeApp.h`) is still Lichuan-typed, so the `epos4` console
stays Blocked until it is profile-neutral. **S9** landed with prompt 63 (`194fc78b`): a CANopen-only interface
needs no S9 work; an interface shared with a raw domain consumes S9 and reruns `mixed_protocol`, and the execution
contract adds the SHARED-interface refusal of `2000` and `2001`.

Main-sequence prompts this family consumes: [17](../../archive/v2/17_pdo_observations.md) and [18](../../archive/v2/18_pdo_configuration.md)
(PDO observation and configuration), [51](../../archive/v2/51_sync_producer.md) (host SYNC producer, needed by 09b),
[52](../../archive/v2/52_motion_changes.md) (motion changes), [53](../../archive/v2/53_multi_axis.md) (multi-axis owner),
[55](../../archive/v2/55_self_repair.md) (retry classes and SDO reuse markers), [56](../../archive/v2/56_host_throughput.md) (host
throughput), [57](../../archive/v2/57_regular_drive_operations.md) (enable, release, mode-select and identity policy),
[59](../../archive/v2/59_velocity_range_direction.md) (velocity range and direction), [61](../../archive/v2/61_drive_configuration.md)
(one-shot `CanBusOwner::admitRpdo`, which is not S14), [63](../../archive/v2/63_mixed_protocols.md) (protocol domains and
`IdentifierPlan.h`), [64](../../archive/v2/64_common_axis_interface.md), [65](../../archive/v2/65_application_package.md),
[73](../../archive/v2/73_timing_freshness_guards.md), [75](../../archive/v2/75_runtime_node_table.md),
[77](../../archive/v2/77_switch_ready_homing_limits.md) and [78](../../archive/v2/78_receive_throughput.md) (Pending: a planned measurement,
not an existing statistic). A family stage whose consumed artifact is missing records that feature Blocked and
continues with independent work, as COMMON requires.
