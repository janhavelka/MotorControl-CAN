# MotorControl-CAN driver qualification

Start with the **[eight CL86-C packages](driver/README.md)**. The goal is a
portable driver and CAN adapter with repeatable examples that demonstrate
what the real product does. FieldCore and MachineCore own machine behavior.

- [Progress and next measurements](driver/PROGRESS.md)
- [Copyable assignments](START_HERE.md) and [common rules](COMMON.md)
- [Standalone audit corrections](AUDIT_CORRECTIONS.md) for S03, S61, C-10 and R-09, outside the driver queue
- [Optional platforms, other products and consumer responsibilities](optional/README.md)
- [Version 2 archive](archive/v2/README.md) with all 78 original prompts and verdicts

After the [P1 host handoff](START_HERE.md#scheduled-codex-agentloop),
use [AgentCore](START_HERE.md#agentcore-in-vs-code) for unattended work.
Keep physical procedures in separately attended sessions. See
[direct assignments](START_HERE.md#one-package-in-a-direct-session) for one package.

## Execution order

Follow [SEQUENCE.json](driver/SEQUENCE.json). Start with P7 to identify uncovered
functions. Then work through P1, P2, P3, P5, P4 and P6 as their fixtures
permit. Finish with P8. This is a recommended order. Missing equipment for
one test does not block unrelated work. A request to update plans alone
does not start a bench campaign.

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

## Deferred to owner return

Use the fixture column in the [driver index](driver/README.md) for current
work. The [historical checklist](archive/v2/bench.md) retains the switch
choices, instruments, old campaign constraints and deferred application trials.
Check later [bench results](../hardware_bench.md) before repeating any trial.

## Completion and external blockers

Record each supported procedure, test result, usable range and limitation
in its linked report. Keep a missing measurement visible. A refusal with
an established cause can close an investigation without enabling the feature.
Record status in [progress](driver/PROGRESS.md). Follow the [Git workflow](../../AGENTS.md#git-workflow)
on `main`. The lead commits and syncs verified work in direct sessions.
In AgentCore sessions the runner owns Git writes. No original prompt or optional
family runs as part of this sequence.
