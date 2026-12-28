# MotorControl-CAN software and driver qualification

Use **[docs/prompts/driver](driver/README.md)** for all CL86-C host work
and driver qualification. [Select one step](START_HERE.md#select-one-step)
from the [manifest](driver/SEQUENCE.json). Read the
[initial reconciliation](../reports/residual_software_audit.md#01). To resume, check
[next ready](driver/PROGRESS.md#next-ready) and the [earlier paths](driver/README.md#earlier-paths) for that step.

The goal is a portable driver and CAN adapter with repeatable examples
that demonstrate what the real product does. FieldCore and MachineCore
own machine behavior.

## Execution order

- [Host steps 07–17, 27–29 and 18–19](driver/PROGRESS.md#host-work) build on the completed
  results for 01–06. Use local tests,
  compile-only builds and retained evidence. Follow the [stage instructions](driver/README.md#select-one-stage)
  and record each result in [its own report section](driver/README.md#record-the-result).
- [30](driver/30_hil.md) handles all physical qualification after host
  implementation, rehearsal, review and freeze. Cases 20–26 retain their
  [verdicts](driver/PROGRESS.md#driver-qualification) and [acceptance criteria](driver/README.md#running-one-package).
  Include outstanding measurements after the [P1 host handoff](START_HERE.md#scheduled-codex-agentloop).
  [P7](../reports/P7.md) is the completed inventory.

Use [AgentCore](START_HERE.md#agentcore-in-vs-code) for unattended work.
Keep live procedures in separately attended sessions under the
[bench rules](COMMON.md#current-bench-rules). The [planning prompt](SOFTWARE_COMPLETION.md)
repairs assignments without starting them.

See the [host audit results](../reports/audit_corrections.md),
[optional platforms and consumer responsibilities](optional/README.md)
and [version 2 archive](archive/v2/README.md) with 78 earlier verdicts.

## Shared contracts

Apply [COMMON](COMMON.md), [conventions](CONVENTIONS.md),
[documentation](DOCUMENTATION.md), [maintainability](MAINTAINABILITY.md),
[delegation](DELEGATION.md) and [multi-drive rules](MULTIDRIVE.md).
Use [device evidence](DEVICE_EVIDENCE.md) and the [December drive](../audit/2026-12-18_cl86_drive.md)
and [CANopen audits](../audit/2026-12-18_cl86_canopen.md) as guides to original sources.
The [new-drive playbook](ADD_DRIVE.md) applies when another profile is selected.

For earlier design decisions see the [architecture plan](../architecture_plan.md),
[requirements matrix](../requirements_matrix.md) and [audit reports](../audit/).
The driver index defines the current milestone.

## Completion and external blockers

Record each supported procedure, test result, usable range and limitation
in its linked report. Keep a missing measurement visible. A refusal with
an established cause can close an investigation without enabling the feature.
Record status in [progress](driver/PROGRESS.md). Follow the [Git workflow](../../AGENTS.md#git-workflow)
on `main`. The lead commits and syncs verified work in direct sessions.
In AgentCore sessions the runner owns Git writes. No original prompt or optional
family runs as part of this sequence.
