# 01 Reconcile the audit against this revision

Follow the [queue](README.md) for one host stage. Read
[progress](PROGRESS.md) and [COMMON](../COMMON.md). This assignment
checks the plan against the current source before implementation starts.

## Evidence

Start at the [residual audit](../../reports/residual_software_audit.md),
[backlog](../../backlog.md), [claim review](../../audit/2026-12-26_finding_review.md)
and [package status](PROGRESS.md#driver-qualification). Compare the current checkout
with the recorded implementations, including `4729c452`, `4da0d763` and
`9a6b31c9`, and inspect intervening changes. Read the actual caller,
tests and evidence for each disputed case. Use the archived reviews to
locate claims. Do not reopen unrelated product plans.

## Work

1. Have two independent reviewers challenge the scope in parallel. One
   follows motor admission, startup, fault and recovery paths through
   the owner. The other follows the runners, example consumers, build
   inputs, storage and timing. Require a reproducible case or a specific
   missing observation. Include earlier claims that no longer hold.
2. Maintain one disposition per distinct behavior in the audit. Record
   claim IDs, inspected code and test or capture, verdict, owner stage
   and next check. Use fixed, confirmed defect, missing test, narrowed,
   unsupported, policy decision or unmeasured. Deduplicate symptoms
   without losing IDs. Check S03, S61, C-10 and R-09 against their
   fixes. Recheck the S2 startup parsers, M15/S55, I02, S15, S50/S51,
   S31/S32/S74 and B04/B05 against the residual report. Check the
   additional cases named in the [stage list](PROGRESS.md), including
   [the preparation checks](../../reports/residual_software_audit.md#preparation-checks).
   Check the baseline and method before reusing a reproduction. Separate
   host counterexamples from cases identified through inspection alone.
3. Confirm the [P6 allocation](../../reports/P7_io.md), the existing
   P8 exports and the separation between missing host work and live
   tests. Track S62 from the old workload through the current refresh
   path. A stale refusal is expected. Give each genuine gap a bounded
   implementation or regression owner. Correct obsolete active instructions
   and links. Keep implementation with the named stage. For unowned work
   record the scope and missing proof, leave stage 01 open and follow the
   [rework procedure](README.md#rework). Never edit a running selection.

## Exit

Record both reviews and the reconciliation in `## 01` of the audit.
Every action must have an owner and observable exit, or a specific
decision or physical measurement still needed. Run the three queue checks
in the [execution rules](README.md#work-and-review) and the focused host
tests for any disputed executable behavior. Update the stage row. Leave
unverified claims open. Do not run later stages or any live procedure.
