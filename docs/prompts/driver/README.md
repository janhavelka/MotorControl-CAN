# CL86-C driver work

The library converts caller intent into bounded operations, validates replies
and reports uncertainty. The optional bus package dispatches frames. Examples
must show how to exercise every supported driver procedure through those
interfaces. Keep clocks, scheduling, retries, sequencing and automatic
recovery in the consumer. Use the existing bench tools as instruments.

The [19 December driver audit](AUDIT.md) reviews the gaps in these assignments
and recommends acceptance tests. It is a reference for maintainers.

## Running one package

AgentCore can run any one file or the [queue](SEQUENCE.json). For both
work and review, follow [AGENTS.md](../../../AGENTS.md) and
[COMMON](../COMMON.md). Read this package's [progress](PROGRESS.md),
the cited reports and any earlier changes for this assignment. Check the
specific prerequisites before each procedure. Reuse valid evidence and
finish the remaining implementation, examples, tests and documentation.
Run the named CTest tests in a configured build and check the affected
repository gates. Record commands, results, restoration and missing evidence
in `docs/reports/Pn.md`, replacing `Pn` with the package ID. Link the report
from the progress row. Stop after this package.

In AgentCore the runner owns Git writes and the next prompt. Review the
diff, run local checks and report any required post-push CI separately.
Follow the runner's review format. Use `COMPLETE` only when exit criteria
are met and the report and bench evidence are linked. Keep unresolved work
Partial or Blocked with the next concrete test. Report an incomplete review
if required work remains. A review is no reason to repeat a motor action.

A queued session cannot assume attendance from a previous session. Follow
the current fixture and attendance rules in COMMON. If a necessary physical
step is unavailable, finish independent checks, identify that step and
leave the affected capability unqualified.

## Execution order

| ID | Assignment | Source prompts in v2 | Extra evidence or fixture |
| --- | --- | --- | --- |
| P7 | [Coverage audit](P7_coverage.md) | 47, 48 | Manuals, EDS, code, tests and retained captures |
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
