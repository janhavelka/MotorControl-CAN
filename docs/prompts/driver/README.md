# CL86-C driver work

The library converts caller intent into bounded operations, validates replies
and reports uncertainty. The optional bus package dispatches frames. Examples
must show how to exercise every supported driver procedure through those
interfaces. Keep clocks, scheduling, retries, sequencing and automatic
recovery in the consumer. Use the existing bench tools as instruments.

The [19 December audit](AUDIT.md) explains the evidence behind the checks
below. The numbers in the assignment column refer to its original findings.
Findings 7 and 10 point to existing motion and persistence contracts to
reuse. The audit is a reference outside the queue.

## Running one package

AgentCore can run any one file or the [queue](SEQUENCE.json). For both
work and review, follow [AGENTS.md](../../../AGENTS.md) and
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
checks these links. Review whether the cited trials support the claim. P7 may reuse
retained captures. P8 must identify its own consumer, image and trials.
Stop after this package.

For P1–P6, check the [P7 allocation](P7_coverage.md#inventory-at-30b976e4)
and any findings already assigned to this package. In the report, account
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
Independent work can use the ledger keys while P7 is partial.

In AgentCore the runner owns Git writes and the next prompt. Review the
diff, run local checks and report any required post-push CI separately.
Follow the runner's review format. Use `COMPLETE` only when exit criteria
are met and the report and bench evidence are linked. Keep unresolved work
Partial or Blocked with the next concrete test. Report an incomplete review
if required work remains. A review is no reason to repeat a motor action.

A queued session cannot assume attendance from a previous session. Follow
the current fixture and attendance rules in COMMON. If a necessary physical
step is unavailable, finish independent checks, identify that step and
leave the affected capability unqualified. If the runner reaches its
incomplete-review limit, [select ready work manually](../START_HERE.md)
and return when the missing evidence is available (finding 22).

## Execution order

| ID | Assignment and audit findings | Source prompts in v2 | Extra evidence or fixture |
| --- | --- | --- | --- |
| P7 | [Coverage audit](P7_coverage.md) · 1–3 | 47, 48 | Manuals, EDS, code, tests and retained captures |
| P1 | [Enable, release and stops](P1_enable_stop.md) · 4–5 | 31, 47, 57 | Shaft witness and torque measurement |
| P2 | [Motion, units and ramps](P2_motion.md) · 6–7 | 33, 47, 54, 58, 59, 60 | Independent travel and direction measurement |
| P3 | [Configuration and persistence](P3_configuration.md) · 8–10 | 48, 57, 61, 70 | Isolated commissioning, backup and cold restart |
| P5 | [Faults, reference and communication loss](P5_faults.md) · 13–14 | 32, 48, 66, 70, 74 | Known fault evidence and controlled interruptions |
| P4 | [PDO, SYNC and two drives](P4_sync.md) · 11–12 | 18, 51, 54, 61 | Independent CAN timestamps and both shaft marks |
| P6 | [Homing, limits and I/O](P6_homing_io.md) · 15–17 | 47, 54, 71, 77 | Switches, travel witness and electrical measurements |
| P8 | [Installed-package handoff](P8_handoff.md) · 18–21 | 47, 48, 66, 71 | Selected consumer build and two real drives |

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
