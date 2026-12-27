# 09 Review P6 coverage and unresolved evidence

Follow the [queue](README.md) for this stage only. Audit the combined
host result against [P6](25_homing_io.md). No ports, flashing,
drive commands or live qualification.

## Evidence

Read the [stage rows](PROGRESS.md), `docs/reports/P6.md` and the actual
changes for stages [05](../../reports/P6.md#05), [06](../../reports/P6.md#06),
[07](07_homing.md) and [08](08_outputs.md). Check the
[P7 allocation](../../reports/P7.md#inventory-at-30b976e4),
[P7 I/O evidence](../../reports/P7_io.md), the [ledger](../../reference/lichuan_objects.json)
and [operations](../../reference/lichuan_operations.json). Verify disputed
claims against the applicable original P6 pages, EDS and raw captures.

## Work

1. Reconcile P6's 51 indexes, 73 EDS entries and 22 manual keys. For
   each group give the call or explicit refusal, test and observed
   result, and the remaining physical check or evidence conflict.
   Distinguish the four reserved exclusions from unsupported writes.
   Compare the counts with the current ledger and explain any delta.
2. Assign two independent reviewers in parallel. One checks input
   restoration after partial work, unsupported outputs and P7 coverage.
   The other follows the complete sequence across both selector orders,
   an invalidated direction or home reference and interrupted homing. Inspect actual
   transmitted frames, retained uncertainty and stale getters. Record
   counterexamples or the inspected paths if none are found.
3. Correct confirmed defects with targeted regressions. Reconcile
   the coverage guide, operation map and backlog when claims change.
   Carry unresolved local work in its owning stage and keep this review
   incomplete until it is resolved. Keep a separate list of the P6
   attended checks, their prerequisites, restoration evidence and
   stop conditions. Tell P8 which operations remain excluded.

## Exit

Run all CTest cases in [P6 Exit](25_homing_io.md#exit)
on the combined sources, plus `ledger_validator_contract` and
`lichuan_operations_contract`. Run `python scripts/generate_lichuan_objects.py --check`
and `python scripts/check_lichuan_operations.py`. Apply the shared
verification gates to changes made during review.

Record the reviewed revisions, independent findings, test results and
inventory reconciliation under `## 09` in `docs/reports/P6.md`. If the
report is absent, create it and recover missing stage evidence before
claiming a pass.
Update the [progress rows](PROGRESS.md) for stage 09 and P6.
Keep P6 open while any required physical result is missing.
Stop after stage 09.
