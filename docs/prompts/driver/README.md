# CL86-C software and driver completion

Use [progress](PROGRESS.md#next-ready) to choose one numbered step.
The [manifest](SEQUENCE.json) orders host work **07–17, 27–29, 18–19**
then one attended campaign **30**. The seven specifications **20–26** live
in `cases` outside the dispatch list. The number in the filename identifies the
assignment. Package IDs such as P5 identify owners and reports across
revisions. See [earlier paths](#earlier-paths) for work before the rename.

The library converts caller intent into bounded operations, validates replies
and reports uncertainty. The optional bus package dispatches frames. Examples
must show how to exercise every supported driver procedure through those
interfaces. Keep clocks, scheduling, retries, sequencing and automatic
recovery in the consumer. Use the existing bench tools as instruments.

## Select one stage

1. Read [AGENTS.md](../../../AGENTS.md), the parent instructions,
   [COMMON](../COMMON.md), [shared contracts](../README.md#shared-contracts)
   and the selected step. Inspect its [progress](PROGRESS.md), the
   [audit](../../reports/residual_software_audit.md), earlier changes and
   reports. Use the [planning prompt](../SOFTWARE_COMPLETION.md) for repairs.
2. Follow [START_HERE](../START_HERE.md#select-one-step). Run one step on
   `main`. Keep the scheduled wrapper stopped. AgentCore owns Git writes
   and advancement in runner sessions. In a direct session the lead commits
   and syncs verified increments under the project Git rules.
3. Check the actual artifact, revision and applicable tests for each
   `depends_on` entry and each [completed input](#earlier-paths).
   The manifest lists dependencies still in the queue. Steps 01–06
   supply their results through the linked reports.
   Use a verified part of a partial assignment where sufficient. A missing
   input blocks only the steps consuming it. Preserve unfinished work and
   select another independent stage with **Choose prompts** after a stop.
   AgentCore checks order but does not add prerequisites to a selection.
   On restart inspect the latest runner commit for that path, even if the
   row says Pending. Check later edits before reusing prior results.
4. Host steps and all unattended sessions use host checks, fakes, builds
   and retained captures only. No port access, flashing, live traffic,
   motion, resets, sibling edits, publication or runner changes. Record the
   required fixture, observation and restoration for a separately attended
   session under [the bench rules](../COMMON.md#current-bench-rules).
   Use the [case rules](#running-one-package) during [30](30_hil.md).

## Boundaries

| Steps | Deliverable and owner |
| --- | --- |
| 01–04 | Review prior claims, startup, recovery and stop handling. [23 · P5](23_faults.md) owns invalidation and uncertainty throughout. |
| 05–09 | Supply the host evidence for [25 · P6](25_homing_io.md). Keep switch evidence, polarity, home and drive enforcement distinct. |
| 10–12 | Verify exports, the consumer fault guard and two-axis use for [26 · P8](26_handoff.md). |
| 13–17 | Check accounting, trial settlement, capacity, placement and timing. [Application and platform decisions](../optional/README.md) stay with their owners. No long soak or board qualification is required here. |
| 27–28 | Complete all source work, examples, tests, capture preparation and offline drills for the seven case specifications. |
| [29](29_campaign_host.md) | Implement the single campaign entry point and rehearse every trial, hold, refusal, interruption and restoration offline. |
| 18–19 | Independently review the integrated revision and prepare the scoped candidate. The final package still requires its own consumer, physical evidence and exact-commit CI. |
| [30](30_hil.md) | Execute only the reviewed physical observations. Apply all seven [package exits](#when-to-stop) and retain exclusions. |

Do not expand an example policy into a library default. Keep the installed
core bounded and portable and keep ownership, traffic, time and decisions
about recovery in the application. An unconfirmed write stays uncertain.
No automatic replay, enabling, fault clearing, reset or motion. Reopen
applicable original sources before changing device claims. Preserve the
[P7 allocation](../../reports/P7.md#inventory-at-30b976e4), the reviewed
ledger and the [version 2 archive](../archive/v2/README.md).

## Work and review

- Check source, caller and registered tests before editing. Reproduce a
  disputed case with the smallest observable example. Fix a confirmed
  defect at its cause and add a regression. If a claim is already covered
  or contradicted, cite the evidence and leave working behavior alone.
  Record an unverified claim with the decisive missing check.
- Apply [delegation](../DELEGATION.md). Use disjoint paths for workers.
  Give independent reviewers the contract, candidate revision and primary
  evidence. Require a counterexample, substantiated concern or an explicit
  finding of no defect. Resolve disagreements against the evidence. The
  lead checks the combined tree. For a new task too large for this stage
  follow [Rework](#rework).
- Run the named checks on a configured build. Verify the selected test
  names with `ctest --test-dir BUILD -N` and use `--no-tests=error` and
  `--output-on-failure`. Replace `BUILD` with the actual directory.
  Follow [verification](../../verification.md) for all affected gates.
  Use the default native capacities for the two-axis tests. For the IDF
  gates in 10, 12 and 19 use the pinned SDK in the build shell or pass
  `--idf-path` and `--idf-python` to `check_bus_firmware.py`. On Windows,
  `--temporary-root` can point to a short, writable directory outside
  the checkout. Keep the SDK environment local to the build.
  Keep timeouts and test registration intact. For prompt changes run
  `python scripts/check_promptset.py`, `python scripts/check_promptset_test.py`
  and `git diff --check`. These checks do not build motor firmware.
- Apply the [temporary CI deferral](../START_HERE.md#agentcore-in-vs-code)
  while the workflow is disabled. Record the revision and
  deferred runs. Leave activation and final post-push verification to the
  lead under the driver handoff. No local result substitutes for required CI.

## Rework

When a finding invalidates a prior stage or has no owner, record its
reproduction, affected paths, proposed assignment and required proof in
the current report. Finish independent work. Leave the dependent stage
open and identify the missing assignment in the review result. Keep
runner Git operations and the active selection untouched.

With the runner stopped, the lead uses the [planning prompt](../SOFTWARE_COMPLETION.md)
to update assignments where needed. A progress edit alone cannot requeue
a completed path. For a retired step, use the [original instructions](PROGRESS.md#host-work)
in a direct session. For a step still listed, use **Choose prompts** to
select that path again and deselect unrelated entries. Add an assignment
for distinct new work. Preserve the earlier evidence and record
which findings it no longer covers. Recheck affected stages and their
dependents before resuming the interrupted review.

## Record the result

Update the matching [progress row](PROGRESS.md) and report together.
For a host handoff, update [Next ready](PROGRESS.md#next-ready) before
running the queue checks. Link one open host file with its two-digit
number first in the label. Skip blocked steps and check the direct inputs.
For a partial input, cite the verified part that suffices. If no host
step is ready, replace the assignment link with `No host step ready.`
and explain the stop. After 19, leave qualification for explicit selection.
For host work use the exact second-level heading `## 01`, replacing `01`
with the two-digit step number. Put evidence below the heading and use
lower-level headings for subsections.

| Host steps | Report |
| --- | --- |
| 01–04, 13–18, 27–29 | [Residual software audit](../../reports/residual_software_audit.md) |
| 05–09 | `docs/reports/P6.md` |
| 10–12, 19 | `docs/reports/P8.md` |

Create a missing package report during its first stage and link it from
[driver progress](PROGRESS.md). Preserve prior evidence. Link
P6 and P8 results from the central audit so it remains the single index.
Update affected backlog rows and parent progress without promoting
hardware, CI or parent status from a host result.

State the inspected commit and diff, source comparison, findings and
dispositions, changes, exact commands and results, independent review,
exclusions and next concrete check. AgentCore reviews precede the push.
Record the input SHA and the reviewed diff. The lead verifies the final
pushed SHA once it exists. Distinguish the existing bench image from a new build.

For host steps keep the assignment link first in its row. Use `Pending`, `In progress`,
`Partial` or `Blocked` with the next action. Use `COMPLETE` only for a
satisfied host exit with a link to the specific report section, for
example `[evidence](../../reports/residual_software_audit.md#01)`.
A documented refusal can close a requested refusal test. Missing host work,
test failures or unavailable required tools cannot be counted as passes.
Use the [review result](../START_HERE.md#review-results) for this stage
alone. Stop after the assigned stage.

## Running one package

Read [qualification progress](PROGRESS.md#driver-qualification), the
corresponding package reports and [earlier checkpoints](#earlier-paths).
The [seven specifications](#package-sources) retain original Work numbers,
checks and exits. They are inputs to [27](27_drive_host.md),
[28](28_bus_host.md), [29](29_campaign_host.md) and [30](30_hil.md).
Never dispatch a specification as a separate assignment. Preserve P1's
archived host handoff and include its outstanding physical observations.

Use `python scripts/hil.py --plan` from the repository root to inspect
the seven packages, their 21 trial groups, required witnesses and open
host checks. Use `python scripts/hil.py --preflight` to check host exits.
Both commands validate the plan offline. Exit 1 means invalid inputs.
Preflight returns 2 for incomplete host work. Neither command authorizes
devices. [Stage 29's runner](../../runners.md#driver-campaign) also
supports offline rehearsal and replay. Only 30 can select attended execution.
Keep 30 outside unattended selections.

Verify each prerequisite at the point of use. For example, P2 uses P1
stops, and part of P1 requires a P3 restart. For P6 and P8 use the linked
host steps as inputs. Complete all implementation, examples, tests,
procedure design, documentation and named host checks before the freeze.
Route invalidated results through [Rework](#rework) outside the live session.
Record commands, results, restoration and missing evidence
in `docs/reports/Pn.md`, replacing `Pn` with the package ID. Put the source
and independent review sections in that same report. The `prompt_N.md`
names in older contracts belong to v2. Link the report from the progress
row. For completion, link each bench file cited in the row from the
report as well, including the same section if specified. For P6 and P8
place qualification evidence under a separate, descriptive heading.
Link the package report or that qualification section. A numbered host
section and the captures cited only there cannot close the package.
Use relative Markdown links. The [prompt checker](../../../scripts/check_promptset.py)
checks these links. Review whether the cited trials support the claim.
P8 must identify its own consumer, image and trials.

Before freeze, for P1–P6, check the [P7 allocation](../../reports/P7.md#inventory-at-30b976e4)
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
Identify any missing physical step, leave the affected capability
unqualified and report the external blocker. Follow the [bench rules](../COMMON.md#current-bench-rules)
in a separately attended session. A review is no reason to repeat a motor action.

## Package sources

[P7 coverage](../../reports/P7.md) closed the inventory from v2 assignments
47 and 48. These keys remain stable for the operation ledger and reports.

| ID | Assignment | Source prompts in v2 | Extra evidence or fixture |
| --- | --- | --- | --- |
| P1 | [Enable, release and stops](20_enable_stop.md) | 31, 47, 57 | Shaft witness and torque measurement |
| P2 | [Motion, units and ramps](21_motion.md) | 33, 47, 54, 58, 59, 60 | Independent travel and direction measurement |
| P3 | [Configuration and persistence](22_configuration.md) | 48, 57, 61, 70 | Isolated commissioning, backup and cold restart |
| P5 | [Faults, reference and communication loss](23_faults.md) | 32, 48, 66, 70, 74 | Known fault evidence and controlled interruptions |
| P4 | [PDO, SYNC and two drives](24_sync.md) | 18, 51, 54, 61 | Independent CAN timestamps and both shaft marks |
| P6 | [Homing, limits and I/O](25_homing_io.md) | 47, 54, 71, 77 | Switches, travel witness and electrical measurements |
| P8 | [Installed-package handoff](26_handoff.md) | 47, 48, 66, 71 | Selected consumer build and two real drives |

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

## Earlier paths

Renumbered from `bc60d1a9`. AgentCore keys a review to the full prompt
path. Renaming starts a new path. Read the report, earlier checkpoint
and intervening changes before resuming. Keep the earlier commits intact.

The former host paths were under `docs/prompts/software_completion/`.
None had an AgentCore checkpoint at migration. Inputs below are direct
requirements. Also check the evidence specified by the step.

| Step | Earlier filename | Direct inputs |
| --- | --- | --- |
| [01](../../reports/residual_software_audit.md#01) | `SC01_claims.md` | Audit and source |
| [02](../../reports/residual_software_audit.md#02) | `SC02_startup.md` | 01 |
| [03](../../reports/residual_software_audit.md#03) | `SC03_recovery.md` | 01 |
| [04](../../reports/residual_software_audit.md#04) | `SC04_stop.md` | 01 |
| [05](../../reports/P6.md#05) | `P6a_inputs.md` | 01 |
| [06](../../reports/P6.md#06) | `P6b_limits.md` | 05, 03 |
| [07](07_homing.md) | `P6c_homing.md` | 06 |
| [08](08_outputs.md) | `P6d_outputs.md` | 01 |
| [09](09_review.md) | `P6e_review.md` | 05, 06, 07, 08 |
| [10](10_consumers.md) | `P8a_consumers.md` | 01 |
| [11](11_guard.md) | `P8a1_guard.md` | 10 |
| [12](12_integration.md) | `P8b_integration.md` | 10, 11, 03 |
| [13](13_soak.md) | `SC05_soak.md` | 03 |
| [14](14_settlement.md) | `SC05a_settlement.md` | 13 |
| [15](15_memory.md) | `SC06_memory.md` | 01 |
| [16](16_storage.md) | `SC06a_storage.md` | 15 |
| [17](17_timing.md) | `SC07_timing.md` | 13, 14, 15, 16 |
| [27](27_drive_host.md) | New | 01, 03, 04 |
| [28](28_bus_host.md) | New | 09, 12 |
| [29](29_campaign_host.md) | New | 17, 27, 28 |
| [18](18_review.md) | `SC08_review.md` | 02, 04, 09, 12, 17, 29 |
| [19](19_candidate.md) | `P8c_handoff.md` | 10, 12, 09, 18 |

The following paths were under `docs/prompts/driver/`. The middle column
records the runner's base and last checkpoint. The reports and
[progress](PROGRESS.md#driver-qualification) account for later work.

| Earlier filename | Base → checkpoint | Result at migration |
| --- | --- | --- |
| `P1_enable_stop.md` | `772e7b89` → `3144ae71` | [20 · P1](20_enable_stop.md) incomplete review superseded by direct host acceptance in `55e6532c`. Physical work remains. |
| `P2_motion.md` | `f9617b7a` → `dbbc5f4c` | [21 · P2](21_motion.md) blocked. |
| `P3_configuration.md` | `54eea933` → `0d44f22f` | [22 · P3](22_configuration.md) blocked. |
| `P5_faults.md` | `0d44f22f` → `8c2bb483` | [23 · P5](23_faults.md) blocked. |
| `P4_sync.md` | `a35d71d2` → `781387cf` | [24 · P4](24_sync.md) interrupted. See later [integrated verification](../../reports/P4.md#integrated-verification). |
| `P6_homing_io.md` | None | [25 · P6](25_homing_io.md) partial. |
| `P8_handoff.md` | None | [26 · P8](26_handoff.md) partial. |
| `P7_coverage.md` | `2df58e70` → `772e7b89` | [P7](../../reports/P7.md) inventory complete. No active step. |
