# Prepare the CL86-C completion plan

Copy the block below into a **direct planning session** in MotorControl-CAN
when the plan needs to be reconciled or repaired. It ends with a checked
handoff. For implementation use the [stage list](driver/PROGRESS.md)
and [runner instructions](START_HERE.md#select-one-step).

```text
Prepare the CL86-C software and driver work for the next agents. Stay on
main tracking origin/main. Read the parent and root AGENTS.md, the shared
contracts in docs/prompts/README.md and COMMON.md, driver/PROGRESS.md and
driver/README.md under docs/prompts. Check current Git state,
fetch and inspect incoming changes. Preserve concurrent work. Keep both
runners paused. Do not execute any steps, change live devices, enable
CI, publish releases or modify siblings.

Use docs/reports/residual_software_audit.md as the central record. Read
docs/backlog.md, the individual audit verdicts, P1–P5 reports, P7 allocation,
the actual examples, library paths, tests and build gates. Compare the
last handoff with the current source. Verify fixes before carrying them
forward. Require evidence for each bug claim. Keep a working refusal,
unproven hardware behavior and an application choice distinct.

Use the available parallel slots for independent tasks. Give workers
disjoint files and keep shared integration and all Git changes with the
lead. Assign reviewers who did not write the relevant prompts to challenge
the claims and the final instructions. Require concrete source locations,
a failing scenario or an explicit finding of no defect. Resolve disputes
against actual code, tests and primary evidence.

Maintain docs/prompts/driver as the single completion plan. Reconcile
completed host evidence for 01–06, then host steps 07–17, 27–29 and 18–19
in manifest order. Finish all software and rehearse every trial before
the integrated review and candidate freeze. Keep one final physical
assignment 30. Its case specifications 20–26 preserve the exits for
P1, P2, P3, P5, P4, P6 and P8. Keep package keys stable for reports, allocation
and earlier reviews. Check prior paths in the driver README. Review
each reproduction under “Preparation checks” in the central audit before
handoff. Add missing assignments for confirmed unowned work. Split
oversized work by observable result. Correct incomplete, duplicated or
misleading instructions across both phases. For each step identify inputs,
ownership, exclusions, implementation and negative tests, verification,
report destination, remaining physical evidence and when to stop. Preserve
existing stage paths and history wherever possible. If the order or
membership changes, update the manifest, progress, validator, tests and
affected links together. Preserve completed evidence and reopen only the
work invalidated by a source or scope change.

Keep the seven driver packages, P1 host handoff and completed P7 inventory.
Keep P6 and P8 as package-level acceptance contracts. Host stage completion
cannot qualify hardware or replace exact-commit CI. P5 owns invalidation
and uncertainty. Application policy, workload tools and board optimization
stay outside the portable core. Keep a single owner, fresh binding and
generation checks, and explicit recovery without replay. Do not modify
historical source snapshots or invent device behavior.

Check every numbered file, including the archived P1 handoff. Verify that
the order, input links and report sections agree. Confirm that no pending
work is marked complete or hidden by another row.
Check AgentCore's installed loader read-only when available. Run
python scripts/check_promptset.py
python scripts/check_promptset_test.py
python scripts/hil.py --plan
python scripts/check_promptset.py --check-git-ref INDEX
git diff --check
git diff --cached --check
Run the INDEX check after explicitly staging the reviewed paths. Fix the
cause of failures, commit and sync verified changes, then check HEAD with
the same prompt validator and verify upstream synchronization. Report
changed files, commits, checks, unresolved questions and the next selectable
stage. Stop with the plan prepared. Do not launch it.
```

The [manifest](driver/SEQUENCE.json) defines the steps. The
[previous paths](driver/README.md#earlier-paths) connect their numbers to
earlier reviews. The [audit](../reports/residual_software_audit.md)
records the reasons for the split and remaining live measurements.
