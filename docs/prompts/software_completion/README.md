# CL86-C software completion

Use this folder for the next software pass. Start a fresh run with [SC01](SC01_claims.md).
Each file assigns **one host stage**. The [progress table](PROGRESS.md)
lists the work and the [manifest](SEQUENCE.json) sets the order.
The [driver plan](../driver/README.md) retains the package exits,
device evidence and live procedures. A completed stage can supply part of
a package. A package can still be Partial or Blocked.

## Select one stage

1. Read [AGENTS.md](../../../AGENTS.md), the applicable parent instructions,
   [COMMON](../COMMON.md), [shared contracts](../README.md#shared-contracts)
   and the stage's evidence. Check the [driver progress](../driver/PROGRESS.md),
   [audit](../../reports/residual_software_audit.md), earlier diffs and reports.
   Use [the dedicated prompt](../SOFTWARE_COMPLETION.md) to review or repair
   the plan without launching it.
2. In AgentCore 0.8.1 select `docs/prompts/software_completion`. Keep the
   scheduled wrapper stopped. Run one queue on one clean synchronized
   `main` checkout. Do not select overlapping P6 or P8 parents in another
   session. Follow the [runner and review rules](../START_HERE.md#agentcore-in-vs-code).
   The runner owns Git writes and advancement. In a direct session the lead
   commits and syncs verified increments under the project Git rules.
3. For each `depends_on` entry check the actual artifact, revision and
   applicable tests. The loader checks order. It does not certify inputs.
   Use a verified part of a partial assignment where sufficient. A missing
   input blocks only the steps consuming it. Preserve unfinished work and
   select another independent stage with **Choose prompts** after a stop.
   On restart inspect the latest runner commit for that path, even if the
   row says Pending. Check later edits before reusing prior results.
4. Work on this stage only. Use local builds, host tests, fakes and retained
   captures. No port access, flashing, live traffic, motion, resets, sibling
   changes, publication or runner configuration changes. Move physical checks
   to a separately attended assignment under [the bench rules](../COMMON.md#current-bench-rules).
   Record the exact fixture, observation and restoration needed.

## Boundaries

| Stage group | Deliverable and owner |
| --- | --- |
| SC01–SC04 | Review prior claims, reproduce disputed behavior and close supported gaps in diagnostics, explicit recovery and stop handling. The P5 contract owns invalidation and uncertainty. |
| P6a–P6e | Run the [P6](../driver/P6_homing_io.md) host work in five stages. Keep switch evidence, polarity, home and drive enforcement distinct. |
| P8a, P8a1, P8b | Verify the exports, correct the installed consumer fault guard and check the [P8](../driver/P8_handoff.md) example within the supported subset. |
| SC05, SC05a, SC06, SC06a, SC07 | Check trace accounting, trial settlement, capacity measurements, placement and timing. [Application and platform decisions](../optional/README.md) stay with their owners. No long soak or board qualification is required here. |
| SC08, P8c | Independently review the integrated revision, then prepare the scoped handoff. Preserve release, physical and exact-commit CI gates. |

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
  Keep timeouts and test registration intact. For prompt changes run
  `python scripts/check_promptset.py`, `python scripts/check_promptset_test.py`
  and `git diff --check`. These checks do not build motor firmware.
- Apply the [temporary CI deferral](../START_HERE.md#agentcore-in-vs-code)
  to both queues while the workflow is disabled. Record the revision and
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
a completed path. For the same scope use **Choose prompts** to explicitly
select that path again and deselect unrelated entries, or use a direct
session. Add an assignment for distinct new work. Preserve the earlier evidence and record
which findings it no longer covers. Recheck affected stages and their
dependents before resuming the interrupted review.

## Record the result

Update the matching [progress row](PROGRESS.md) and its report in the
same checkpoint. Use the exact second-level heading `## SC01`, replacing
SC01 with this stage's case-sensitive ID. Keep evidence under that heading
and use lower-level headings for subsections.

| IDs | Report in this repository |
| --- | --- |
| SC01–SC08 including SC05a and SC06a | [Residual software audit](../../reports/residual_software_audit.md) |
| P6a–P6e | `docs/reports/P6.md` |
| P8a, P8a1, P8b, P8c | `docs/reports/P8.md` |

Create a missing package report during its first stage and link it from
[driver progress](../driver/PROGRESS.md). Preserve prior evidence. Link
P6 and P8 results from the central audit so it remains the single index.
Update affected backlog rows and parent progress without promoting
hardware, CI or parent status from a host result.

State the inspected commit and diff, source comparison, findings and
dispositions, changes, exact commands and results, independent review,
exclusions and next concrete check. Record the final pushed SHA after it
exists. Distinguish the existing bench image from a new build.

Keep the assignment link first in its row. Use `Pending`, `In progress`,
`Partial` or `Blocked` with the next action. Use `COMPLETE` only for a
satisfied host exit with a link to the specific report section, for
example `[evidence](../../reports/residual_software_audit.md#sc01)`.
A documented refusal can close a requested refusal test. Missing host work,
test failures or unavailable required tools cannot be counted as passes.
Use the [review result](../START_HERE.md#review-results) for this stage
alone. Stop after the assigned stage.
