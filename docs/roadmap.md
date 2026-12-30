# Implementation roadmap

## State on 2026-12-27

The milestone is a tested CL86-C library with a portable core, a CAN
adapter and reproducible hardware procedures. Use the [CL86-C plan](prompts/driver/README.md)
and [progress](prompts/driver/PROGRESS.md) for execution. The [version 2 archive](prompts/archive/v2/README.md)
preserves the previous 57 complete, 17 partial and four pending verdicts.
The [backlog](backlog.md) records issues, including [optional work](prompts/optional/README.md)
outside the milestone.

Use the [P7 inventory](reports/P7.md) to select missing evidence. [P1](reports/P1.md)
host-tested admission and the signed halt option read. Remaining trials
cover interrupted enable, mode 3 idle release, stop travel and torque.
[P2](reports/P2.md) checks the exact forward velocity trial on the host.
The [two 30 rpm runs](reports/P2.md#separate-8-december-decisions) lack
an in-run loop read and a shaft witness during enable. Keep the record
closed pending those measurements and the applicable P1 stop checks.
[P3](reports/P3.md) covers two read-only address checks and the cold
field comparison. Verify isolated recovery before any address save.
The 125 and 250 kbit/s switch positions still need addressed identity reads.
[P5](reports/P5.md) covers the two standalone action word reads on the host.
Correlate a natural fault with the LED and shaft, verify reference effects
and capture ordering and duplicates with an independent CAN observer.
The consuming firmware owns machine sequencing, retry and recovery policy,
job storage, watchdogs and system qualification.

## Firmware baseline

The [17 December timing trial](bench/20261217-clocked/README.md#timing-in-run-1101)
used `429aa761` and the [second cold restart](bench/20261217-clocked/README.md#second-restoration)
restored both baselines. All 190 communication entries and 44 readiness
reads matched. This fixture evidence does not establish support on other
drive variants. P8 records the exact consumer candidate and supported subset.

The firmware owns one CAN receiver, the monotonic clock, scheduling,
identity checks, limits, fault handling and result storage. After a lost
reply or a reboot, stop admission and check the drive before issuing another
command. A failed operation can leave the drive configured. Never replay a
move, save or enable automatically.

## What comes next

Follow the [manifest](prompts/driver/SEQUENCE.json) one step at a time.
The [host work](prompts/driver/PROGRESS.md#host-work) through the
[offline rehearsal](reports/residual_software_audit.md#29) is complete.
Steps 18 and 19 cover independent review and candidate freeze.
[Stage 30](prompts/driver/30_hil.md) covers the seven
[driver qualification cases](prompts/driver/PROGRESS.md#driver-qualification). The following findings affect the firmware interface.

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
   [P4 host tests](reports/P4.md) cover changed identifiers, retirement
   and stop pressure. Shared quick stop remains excluded under M16.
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
3. **Firmware handoff.** The [isolated consumer checks](reports/P8.md#10)
   cover the native preview, both standalone ESP-IDF configurations and
   startup against a fake SDK. The default configuration leaves CAN inactive.
   The [two-axis consumer](reports/P8.md#12) exercises both download guard
   boundaries and explicit reacquisition after loss with host fakes.
   Confirm live identification and readback, explicit motion,
   stop, release, loss and recovery on the selected image. No automatic replay.
   Document what the firmware must supply, including wiring, scheduling, limits,
   drive identity and fault policy. Keep unavailable capabilities explicit.
4. **Freeze the candidate.** Record the tested revision, build inputs, fixture,
   regressions and known limitations together before adoption. Keep the
   [remaining work](backlog.md) visible. Additional boards, throughput tuning
   and extended application soaks can proceed separately unless the selected
   firmware depends on them.

The [driver index](prompts/driver/README.md) lists the equipment for each package.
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
| [Shared prerequisites](prompts/optional/canopen_shared/README.md) | Shared CANopen work and the profile integration contract that every new family needs first |
| [Nanotec CANopen](prompts/optional/nanotec_canopen/README.md) | Nanotec FIR-v2213 generation, stepper and BLDC on one interface; the decided next profile |
| [Lichuan C extensions](prompts/optional/lichuan_c_extensions/README.md) | TL-C integrated steppers, CL2 drives and the 57C English manual, extending Lichuan C |
| [Lichuan DS2-C](prompts/optional/lichuan_ds2_canopen/README.md) | DS2-C CANopen servo, including the first profile torque mode |
| [maxon EPOS4](prompts/optional/maxon_epos4_canopen/README.md) | EPOS4 CANopen servo; manuals are kept local only |
| [MOONS' CANopen](prompts/optional/moons_canopen/README.md) | STF-C, SSDC-C and TSM/TXM-C drives |
| [MKS SERVO CAN](prompts/optional/mks_servo_can/README.md) | MKS SERVO42D/57D, the first proprietary non-CANopen backend |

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
[archive](prompts/archive/v2/README.md) and the [documentation index](README.md). The
former stage numbering is retained in [history](prompts/archive/v2/history.json); do not
restore its old catch-all assignments.
