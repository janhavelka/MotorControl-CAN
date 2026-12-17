# Implementation roadmap

The [progress table](prompts/PROGRESS.md) owns each numbered prompt's state and report,
and the [backlog](backlog.md) owns individual defects, measurements and wanted features.
This page summarizes what is done, what remains open and what comes next. Dated
implementation and bench history stays in the reports, the [changelog](../CHANGELOG.md)
and the [detailed changelog history](changelog_history.md).

## State on 2026-12-17

The original 50 prompts delivered a scoped software candidate. The extended
[progress table](prompts/PROGRESS.md) has 57 archived, 17 partial and four pending.
The table below assigns each open prompt once according to its main remaining work.
Partial prompts already deliver usable pieces.

| Remaining work | Partial | Pending |
| --- | --- | --- |
| PDO configuration, SYNC, sample provenance and common-start measurements | 18, 51, 54 | |
| Standalone object reads, measured records, velocity evidence and user-unit trials | 31, 32, 33, 58, 59, 60 | |
| Release behavior, persistence, node confirmation and startup | 57, 61, 70 | |
| Hardware, faults, recovery, homing and wired limits | 47, 48, 66, 74, 77 | |
| S3 qualification, application trials, PSRAM placement and receive throughput | | 67, 71, 76, 78 |

## Firmware baseline

Use `c373d1dc` as the development reference for the two packages. The
[bench record](bench/20261216-targets/README.md) ties the S2 sources to
the flashed images, including which tests ran on each. Local verification
covered 206 tests, package consumers, strict Doxygen and the S2 and S3 stack
limits. The updated S2 confirmed the map and both drives passed the final
readbacks. The [startup check](reports/prompt_70.md) now accounts for operation
numbers already used by the inventory. Keep motion inhibited on an
unresolved axis.

The firmware owns one CAN receiver, the monotonic clock, scheduling,
identity checks, limits, fault handling and result storage. After a lost
reply or a reboot, stop admission and check the drive before issuing another
command. A failed operation can leave the drive configured. Never replay a
move, save or enable automatically.

## What comes next

Keep the common motion API stable while checking the two installed packages.
Prioritize findings that change how a firmware caller must use a CL86-C.
Record a reproducible refusal, ignored command or unsupported behavior as a
result and keep that capability closed. Repeat a trial when a fix, changed
configuration or specific missing measurement gives it a new purpose.

1. **Persistence.** The [attended campaign](bench/20261210-attended/README.md)
   already covers node 1 save and power-up (115, 214 to 229, 246, 294 to 307),
   unsaved RPDO4 loss (257, 307), factory restore and recovery (489 to 530).
   A 20-field comparison missed changes in heartbeat, mode and state. Check
   those separately. [Node 2 retained 1017 at 1000 ms](bench/20261216-targets/README.md#cold-readback-after-reseating-the-connector)
   after one save. Its position target stayed at 1000 as actual position
   reset to zero. Re-establish the reference before using a retained target.
   Keep the MCU startup table separate from drive flash. Post-boot torque
   and retention of untested fields remain open.
2. **Synchronized motion.** [Feedback at 10 ms](sync.md#current-two-node-qualification)
   and [concurrent moves](bench/20261202-p73-timing/README.md) have run.
   [Node 1 exposed the second target before SYNC](bench/20261216-targets/README.md#target-only-result)
   with type-1 RPDO2. [Type-1 RPDO4 also changed status early](bench/20261216-sync/README.md).
   In [both 10 ms trials](bench/20261217-clocked/README.md#timing-in-run-1101)
   Shutdown took effect without another SYNC. Keep the one-shot common start
   closed. [Both temporary maps were cleared](bench/20261217-clocked/README.md#second-restoration).
   Use independent timestamps for 080, 501 and 181 to check for a status
   change before the next nominal instant. Require proven buffering and
   remote withdrawal before queuing a start. Require both local transmissions before
   the single SYNC, independent shaft timing and a comparison with [separate SDO
   starts](bench/20261217-pair/README.md), about 0.23 s apart in one console run. Report the measurement resolution. See [Q27 and Q28](device_conflicts.md).
3. **Firmware handoff.** The [standalone ESP-IDF consumer](../examples/minimal_idf/README.md)
   builds from the two exports. Its default configuration leaves CAN inactive.
   Confirm live identification and readback, explicit motion,
   stop, release, loss and recovery on the selected image. No automatic replay.
   Document what the firmware must supply, including wiring, scheduling, limits,
   drive identity and fault policy. Keep unavailable capabilities explicit.
4. **Freeze the candidate.** Record the tested revision, build inputs, fixture,
   regressions and known limitations together before adoption. Keep the
   [remaining work](backlog.md) visible. Additional boards, throughput tuning
   and extended application soaks can proceed separately unless the selected
   firmware depends on them.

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
