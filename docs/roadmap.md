# Implementation roadmap

The [progress table](prompts/PROGRESS.md) owns each numbered prompt's state and report,
and the [backlog](backlog.md) owns individual defects, measurements and wanted features.
This page summarizes what is done, what remains open and what comes next. Dated
implementation and bench history stays in the reports, the [changelog](../CHANGELOG.md)
and the [detailed changelog history](changelog_history.md).

## State on 2026-12-07

The Lichuan C promptset has 78 numbered prompts. By the progress table:

| State | Prompts |
| --- | --- |
| Complete | 1-17, 23-26, 34, 37, 40-44, 49, 53, 55, 56, 68, 75; 45 (software audit), 46 (software scope) and 50 (software review) |
| Software implemented | 64, 65 |
| Partial | 18-22, 27-33, 35, 36, 38, 39, 47, 48, 51, 52, 54, 57-63, 66, 69, 70, 72-74, 77 |
| Pending | 67, 71, 76, 78 |

Prompts 1-16, 23-26, 37, 40-46, 49 and 50 are archived in
[prompts/archive/v2](prompts/archive/v2/) and are not executed again. The other Complete
prompts stay in place because open prompts or the family promptsets cite them as
contracts.

Partial mostly means that the software is implemented and host-tested while bench
trials, firmware questions or physical qualification remain. The installed core, the
optional bus package, the shared example application and the Python runners cover the
scope in the [candidate notes](releases/0.1.0.md) and the [README](../README.md). Lichuan C
on the CL86-C is the only implemented family; observations come from two CL86-C specimens
of one firmware on the ESP32-S2 bench.

## Open work in the Lichuan C promptset

| Area | Remaining work | Owner |
| --- | --- | --- |
| Hardware campaign | An 8 h mixed soak on one image; the policy segment that follows prompt 74; per-prompt bench steps listed in prompt 66's [report](reports/prompt_66.md) | 66 |
| SYNC | 10 ms two-axis SYNC ran 30 minutes on image `65cc7e97` (2026-12-07) after slots were judged at the owner's time, and again on 2026-12-08 with a full-length host wire capture; the pass-time growth remains (backlog S33). Q27 same-cycle sample provenance, Q28 shared RPDO buffering and the M09 map remain open | 51, 54 |
| Two-axis trials | HM4 and HM6 to HM9, wired DI and processing-time skew | 54 |
| PDO | General remapping beyond fixed TPDO1 and the controlword-only RPDO (Q17) | 18 |
| Reads and settings | Standalone reads for `605D`, `2301`/`2302` and `607A`; gated writes keep the closing observations in the guides | 19-22, 31-33 |
| Motion | Release and re-enable bench trials; Q26 ramp-change meaning; deceleration, speed-change and homing ramps; the velocity record's `2201` basis; the timed word-seven release experiment; physical homing | 36, 52, 57-60, 72 |
| Configuration | Node-setting, bitrate, RPDO and save trials; the `1017` save proof after a power cycle; Q13 and Q15-Q17 | 39, 57, 61 |
| Wiring-dependent trials | Stop line and drive reaction to the stop DI (M15), SP706 watchdog, MCU I/O, switch-ready travel witness and owner steps O1-O4 | 62, 69, 71, 77 |
| Startup examples | Task-watchdog reset reason (S32), a natural drive power cycle with the reboot recheck, the startup stall (S31), startup-write opt-ins | 70 |
| Boards and memory | ESP32-S3 boards, PSRAM placement and further MCUs | 67, 76 |
| Throughput | Receive throughput up to the S2's practical limit | 78 |
| Related models | OL86-C, CL57-C and OL57-C fixtures; failure, load and electrical qualification | 47, 48 |

The [owner return table](prompts/README.md) lists steps that need the owner at the bench.
Use the [feature gates](device_conflicts.md) and the current [bench record](hardware_bench.md)
before a new acquisition: an old session does not establish that today's fixture is
powered, wired or in the same state. No evidence gap is resolved by a raw accessor, a
guessed native sequence or a fake. Uncertain commands are never replayed automatically.

## Further drive families

The [multi-drive decision](multidrive_decision.md) keeps one common motion API with
explicit drive profiles. The [family selection](audit/2026-11-19_family_selection.md)
names Nanotec as the next profile. Each family has a prepared promptset; none has
started, and no hardware of these families has been tested:

| Promptset | Scope |
| --- | --- |
| [Shared prerequisites](prompts/canopen_shared/README.md) | Shared CANopen work and the profile integration contract that every new family needs first |
| [Nanotec CANopen](prompts/nanotec_canopen/README.md) | Nanotec FIR-v2213 generation, stepper and BLDC on one interface; the decided next profile |
| [Lichuan C extensions](prompts/lichuan_c_extensions/README.md) | TL-C integrated steppers, CL2 drives and the 57C English manual, extending Lichuan C |
| [Lichuan DS2-C](prompts/lichuan_ds2_canopen/README.md) | DS2-C CANopen servo, including the first profile torque mode |
| [maxon EPOS4](prompts/maxon_epos4_canopen/README.md) | EPOS4 CANopen servo; manuals are kept local only |
| [MOONS' CANopen](prompts/moons_canopen/README.md) | STF-C, SSDC-C and TSM/TXM-C drives |
| [MKS SERVO CAN](prompts/mks_servo_can/README.md) | MKS SERVO42D/57D, the first proprietary non-CANopen backend |

Follow the [new-drive playbook](prompts/ADD_DRIVE.md) when a concrete profile is
selected. A survey or a test-only contrast is not support. Proprietary CAN and CAN FD
need their own protocol and adapter milestones.

## Execution provenance

Promptset version 2 started on `promptset/motorcontrol-can`, base `7878f7c`. After
prompt 42 the user authorized integration and continued work on `main` without new
branches until version 0 is finished. Follow [AGENTS](../AGENTS.md) for explicit
staging, checked commit and sync, and final-commit CI. This work does not authorize
release tags or package publication.

Historical audit and implementation reports remain linked from the
[progress table](prompts/PROGRESS.md) and the [documentation index](README.md). The
former stage numbering is retained in [SPLIT_MAP](prompts/archive/v2/SPLIT_MAP.md); do not
restore its old catch-all assignments.
