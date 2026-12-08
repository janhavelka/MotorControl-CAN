# Implementation roadmap

The [progress table](prompts/PROGRESS.md) owns each numbered prompt's state and report,
and the [backlog](backlog.md) owns individual defects, measurements and wanted features.
This page summarizes what is done, what remains open and what comes next. Dated
implementation and bench history stays in the reports, the [changelog](../CHANGELOG.md)
and the [detailed changelog history](changelog_history.md).

## State on 2026-12-08

The Lichuan C promptset has 78 numbered prompts. On 2026-12-08 every active prompt was
checked against the code, tests, reports and backlog. The 25 whose software is complete
were archived: 17, 19-22, 27-30, 34-36, 38, 39, 53, 55, 56, 62, 64, 65, 68, 69, 72, 73
and 75. What they still owe on hardware, from the owner or from the manufacturer is a
named backlog row, a row of the [owner return table](prompts/README.md) or the scope of
an open prompt; each one's [progress row](prompts/PROGRESS.md) names where.

| State | Prompts |
| --- | --- |
| Complete, archived in [prompts/archive/v2](prompts/archive/v2/) | 1-17, 19-30, 34-46, 49, 50, 53, 55, 56, 62, 64, 65, 68, 69, 72, 73, 75 |
| Partial, software work next | 18, 31-33, 51, 58, 59, 61, 70 |
| Partial, bench work next on the current fixture | 52, 54, 57, 60, 63, 66 |
| Partial, waiting for the owner or for hardware | 47, 48, 74, 77 |
| Pending | 67, 71, 76, 78 |

Archived copies carry a do-not-execute banner and are not executed again; open prompts
and the family promptsets link them where they still cite their contracts. Partial means
that the software is implemented and host-tested while the work in the table below
remains. The installed core, the optional bus package, the shared example application
and the Python runners cover the scope in the [candidate notes](releases/0.1.0.md) and
the [README](../README.md). Lichuan C on the CL86-C is the only implemented family;
observations come from two CL86-C specimens of one firmware on the ESP32-S2 bench.

## What comes next

```mermaid
flowchart LR
  subgraph SW["Software, can start now"]
    R["31, 32, 33: standalone reads of 605D, 2301/2302, 607A (I04)"]
    P59["59: report, ledger and Q03/Q04 rows"] --> P58["58: velocity record with a measured 2201"]
    P61["61: reviewed 2300 read route, S28"]
    P70["70: startup write opt-ins, S30, S32"]
    P18["18: TPDO map with 2100, 6041, 6061, 606C"]
    P71S["71: job-soak runner"]
    P76["76: PSRAM placement, stacks, memory report"]
  end
  subgraph BENCH["Bench, current S2 and two CL86-C"]
    B63["63: resend the run 233 frames with TEC/REC reads"]
    B57["57: four experiment-option release trials"]
    B60["60: user-unit move and velocity exit step"]
    B52["52: Q26 ramp change during a move"]
    B54["54: HM6, HM7, HM4 and F13"]
    B70["70: NMT reset node with startup engaged"]
    B66["66: 8 h mixed soak and policy segment"]
  end
  subgraph OWNER["Owner at the bench"]
    O74["74: unplug node 2, short and long (S50)"]
    OPC["Save and power cycle: 61 S1-S5, 57 1017 proof, S21"]
    OSH["Shaft mark or tachometer: Q04, 47, 77 B4"]
  end
  subgraph HW["Hardware not on the fixture"]
    HWW["Switches, stop line, SP706 and I/O wiring: 77 O2-O4, M15"]
    HS3["S3 boards: 67"]
    HPC["Listen-only CAN observer: H04/Q18, 54 HM8"]
    HRM["OL86-C, CL57-C, OL57-C: 48"]
  end
  O74 --> B66
  B66 --> P71["71: application soak and wired trials"]
  P71S --> P71
  HWW --> P71
  P76 --> HS3
  S33["S33 pass-time growth"] --> P78["78: receive throughput levers"]
  M09["M09 drive review"] --> P51["51: target-only and synchronous RPDO"] --> B54
```

| Lane | Work | Owner |
| --- | --- | --- |
| Software | Standalone reads of `605D`, `2301`/`2302` and `607A` (I04); prompt 59's report, ledger value policies and Q03/Q04 rows, then the velocity record with a measured `2201` (58); a reviewed read-only `2300` route and S28 (61); startup write opt-ins, S30 and S32 (70); a TPDO map that carries `2100`, `6041`, `6061` and `606C` (18, D11, S10); the job-soak runner (71); PSRAM placement, stack margins and memory reporting (76); the receive levers after S33 (78); the target-only and synchronous RPDO path after the M09 review (51) | 18, 31-33, 51, 58, 59, 61, 70, 71, 76, 78 |
| Bench, now | Mixed-protocol frames with `6041` and TEC/REC reads (63); experiment-option release trials (57); the user-unit exit step (60); the Q26 ramp change (52); HM6, HM7, HM4 and the F13 change routes (54); a moving HALT and its escalation (31); NMT reset node through acknowledgement (70); the combined-image regression (71 item 1); the 8 h soak (66) | 31, 52, 54, 57, 60, 63, 66, 70, 71 |
| Owner at the bench | Node 2 unplug, short and long (S50), before the policy soak; save and power-cycle trials (61 S1-S5, 57's `1017` proof, S21); a shaft mark or tachometer for Q04 and 77 B4; nameplates and termination (H05) | 47, 57, 61, 74, 77 |
| Hardware not on the fixture | Switch, stop-line, SP706 and I/O wiring (77 O2-O4, M15, D10); ESP32-S3 boards (67, after 76); a listen-only CAN observer (H04, Q18); OL86-C, CL57-C and OL57-C drives (48) | 47, 48, 67, 71, 77 |
| SYNC | 10 ms two-axis SYNC passed 30 minutes on image `65cc7e97` on 2026-12-07 and again on 2026-12-08 with a full host capture; the pass-time growth stays in S33. Q27 sample provenance, Q28 shared RPDO buffering and the M09 map remain open | 51, 54 |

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
