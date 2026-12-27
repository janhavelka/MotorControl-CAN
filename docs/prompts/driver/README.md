# CL86-C driver work

The library converts caller intent into bounded operations, validates replies
and reports uncertainty. The optional bus package dispatches frames. Examples
must show how to exercise every supported driver procedure through those
interfaces. Keep clocks, scheduling, retries, sequencing and automatic
recovery in the consumer. Use the existing bench tools as instruments.

## Running one package

For host implementation choose the [software queue](../software_completion/README.md).
It splits [P6](P6_homing_io.md) into five assignments and [P8](P8_handoff.md)
into three. The SC stages cover independent review and application or
tooling work. Their exits leave the package criteria below intact. Use
the [stage results](../software_completion/PROGRESS.md) as evidence when
resuming a parent. Do not run both folders concurrently.

After the [scheduled P1 handoff](../START_HERE.md#scheduled-codex-agentloop),
use [AgentCore](../START_HERE.md#agentcore-in-vs-code) for the remaining
[queue](SEQUENCE.json). The P1 archive flag affects automatic selection
only. Its unresolved measurements still apply to every dependent procedure.

For both work and review, follow [AGENTS.md](../../../AGENTS.md) and
[COMMON](../COMMON.md). Read this package's [progress](PROGRESS.md),
the cited reports and any earlier changes for this assignment. Check the
specific prerequisites before each procedure. Reuse valid evidence and
finish the remaining implementation, examples, tests and documentation.
Run the named CTest tests in a configured build and check the affected
repository gates. Record commands, results, restoration and missing evidence
in `docs/reports/Pn.md`, replacing `Pn` with the package ID. Put the source
and independent review sections in that same report. The `prompt_N.md`
names in older contracts belong to v2. Link the report from the progress
row. For completion, link each bench file cited in the row from the
report as well, including the same section if specified. Use relative
Markdown links. The [prompt checker](../../../scripts/check_promptset.py)
checks these links. Review whether the cited trials support the claim.
P8 must identify its own consumer, image and trials.
Stop after this package.

For P1–P6, check the [P7 allocation](../../reports/P7.md#inventory-at-30b976e4)
and the open issues assigned to the package. In the report, account
for each owned key or group of keys with its result, exclusion or exact
blocker. Update the [operation map](../../reference/lichuan_operations.json)
and [coverage](../../coverage.md) when a claim changes. For a new I04 read,
preserve the original read owner (31 or 32) and DEC-1 list. Limit the
[ledger change](../../../scripts/check_lichuan_ledger.py) to the reviewed
shape. Add the public calls and registered test to `REVIEWED_BINDINGS` in
the [operation checker](../../../scripts/check_lichuan_operations.py).
For a shared call, check the selected variant in its asserted scenario.
Run `ledger_validator_contract` and `lichuan_operations_contract`. Verify
the new totals and the remaining reads in the [operation tests](../../../test/lichuan_operations_test.py).
Use the [P7 report](../../reports/P7.md) for the reviewed consumers, tests,
captures and open measurements for each group of keys.

In AgentCore, leave Git writes and queue advancement to the runner.
Review the diff, run local checks and follow the [review results](../START_HERE.md#review-results).
Mark the progress row `COMPLETE` only when the exit criteria are met and
report and bench evidence are linked. Keep unresolved work Partial or
Blocked with the next concrete test.

A queued session cannot assume attendance from a previous session.
Finish independent work using retained evidence and host checks. Identify
any missing physical step, leave the affected capability unqualified and
report the external blocker. Follow the [bench rules](../COMMON.md#current-bench-rules)
in a separately attended session. A review is no reason to repeat a motor action.

## Execution order

[P7 coverage](../../reports/P7.md) closed the inventory from v2 assignments
47 and 48. The table lists the seven unfinished packages. P1 retains its
physical work outside automatic selection.

| ID | Assignment | Source prompts in v2 | Extra evidence or fixture |
| --- | --- | --- | --- |
| P1 | [Enable, release and stops](P1_enable_stop.md) | 31, 47, 57 | Shaft witness and torque measurement |
| P2 | [Motion, units and ramps](P2_motion.md) | 33, 47, 54, 58, 59, 60 | Independent travel and direction measurement |
| P3 | [Configuration and persistence](P3_configuration.md) | 48, 57, 61, 70 | Isolated commissioning, backup and cold restart |
| P5 | [Faults, reference and communication loss](P5_faults.md) | 32, 48, 66, 70, 74 | Known fault evidence and controlled interruptions |
| P4 | [PDO, SYNC and two drives](P4_sync.md) | 18, 51, 54, 61 | Independent CAN timestamps and both shaft marks |
| P6 | [Homing, limits and I/O](P6_homing_io.md) | 47, 54, 71, 77 | Switches, travel witness and electrical measurements |
| P8 | [Installed-package handoff](P8_handoff.md) | 47, 48, 66, 71 | Selected consumer build and two real drives |

The source column maps previously open assignments. Each package also reuses
completed software and tests. The [archive](../archive/v2/README.md) preserves
old dependencies. [Optional work](../optional/README.md) separates the other
parts of mixed assignments. The [progress table](PROGRESS.md) is the
handoff between sessions.

## When to stop

1. Check the [common rules](../COMMON.md) and the existing record for the
   exact firmware, mode, configuration and initial state. Reuse a matching
   observation. Repeat only for a named gap, a changed condition or a fix.
2. Keep documented, implemented, host-tested and physically observed evidence
   separate. For a live procedure keep a minimal command example, raw traffic,
   an independent physical witness where needed, an outcome and final state.
3. For an unsupported procedure record the scoped reason and verify that the
   public path refuses it before transmission. For missing evidence record
   the next decisive test and keep the affected claim closed. A software
   refusal alone cannot prove device behavior.
4. Close a package only with evidence for its exit criteria. A blocked feature
   can be excluded from a scoped P8 handoff while its package remains partial.
   No application soak, new family or board benchmark expands this milestone.
