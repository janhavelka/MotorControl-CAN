# MotorControl-CAN driver qualification

For the next host pass, use the **[software completion queue](software_completion/README.md)**
and its [stage list](software_completion/PROGRESS.md). The
[dedicated planning prompt](SOFTWARE_COMPLETION.md) prepares and repairs
the assignments. The [CL86-C driver plan](driver/README.md) defines
the full package exits. The goal is a
portable driver and CAN adapter with repeatable examples that demonstrate
what the real product does. FieldCore and MachineCore own machine behavior.

- [Progress and next measurements](driver/PROGRESS.md)
- [Copyable assignments](START_HERE.md) and [common rules](COMMON.md)
- [Coverage inventory](../reports/P7.md) and [host audit results](../reports/audit_corrections.md)
- [Optional platforms, other products and consumer responsibilities](optional/README.md)
- [Version 2 archive](archive/v2/README.md) with 78 verdicts and links to reports and original sources

After the [P1 host handoff](START_HERE.md#scheduled-codex-agentloop),
use [AgentCore](START_HERE.md#agentcore-in-vs-code) for unattended work.
Keep physical procedures in separately attended sessions. See
[direct assignments](START_HERE.md#one-package-in-a-direct-session) for one package.

## Execution order

[P7](../reports/P7.md) is complete. [P1](../reports/P1.md) passed host
review and still needs attended measurements. The [driver manifest](driver/SEQUENCE.json)
keeps the unfinished packages in order. AgentCore skips P1. Use
[progress](driver/PROGRESS.md) to choose independent work when a fixture
is missing. Use the [software manifest](software_completion/SEQUENCE.json)
for the smaller host assignments. Carry their checked results into P6
and P8. Run only one queue per checkout. Editing plans does not start a bench campaign.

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
