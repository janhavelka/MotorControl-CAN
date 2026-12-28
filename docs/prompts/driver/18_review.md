# 18 Audit the integrated software independently

Follow the [queue](README.md) and [COMMON](../COMMON.md) for one host
stage. Inspect [progress](PROGRESS.md), including the exact results
consumed from earlier stages. Verify the [startup](../../reports/residual_software_audit.md#02) and
[stop](../../reports/residual_software_audit.md#04) results, the [P6 review](09_review.md), the
[consumer integration](12_integration.md), the [timing comparison](17_timing.md)
and the [rehearsed campaign](29_campaign_host.md).
Record findings in the [residual audit](../../reports/residual_software_audit.md).

## Evidence

Use the [stage 01 decisions](../../reports/residual_software_audit.md#01), current diff and history, stage reports,
retained raw traces and the [verification guide](../../verification.md). Compare
[P6](25_homing_io.md) and [P8](26_handoff.md) with the
[P7 allocation](../../reports/P7.md#inventory-at-30b976e4). Reconcile the
[backlog](../../backlog.md) against the implementation on the candidate
revision. A new compile cannot update an old physical observation.

## Work

1. Assign two independent reviewers in parallel. Give them the contracts
   and evidence before asking them to compare their findings with stage 01.
   One follows lifecycle, stale limits, input assignment, interruption,
   stop pressure, clock loss and peer service across P6 and the owner.
   The other starts from a clean consumer of the exports and follows
   identity, handoff, deferred submission, retained results, trace loss,
   workload classification and memory claims through P8 and the tools.
   Include scenarios outside the original audits. Check all seven case
   exits against 27–29. One reviewer follows admission, sequencing and
   interrupted restoration. The other traces installed consumers, recorded
   outcomes and evidence integrity. Exercise the combined runner offline.
   Missing code or automation returns to the host owner before freeze.
2. Check interactions. Combine a held result with recovery or a reboot,
   blocked output with a queued release and a later STOP, and a delayed
   reply with renewed traffic on a peer. Check no unrequested write,
   replay, fault clear or enable, preserved uncertainty and visible
   refusal. Reuse earlier passing tests where the composition is covered.
   Distinguish stale evidence from a current-generation observation with
   the same timestamp.
   Recheck [the preparation cases](../../reports/residual_software_audit.md#preparation-checks)
   on the combined revision. Include a reconnect with indistinguishable
   identities, two EMCYs before promotion, overwritten trace output and
   a restart request before the earlier trial has settled. Check that
   an idle reply after a missing end cannot establish a reset. Match each
   stack claim to the actual build capacity and entry points measured.
3. Reproduce each proposed defect on the candidate. Correct confirmed
   in-scope defects with focused regression tests and rerun the affected
   gates. Record rejected or narrowed claims with the contradicting
   source. For substantial new work follow the [rework procedure](README.md#rework).
   Cross-link the affected assignment, owner and required proof. Do not hide
   pending software behind a general hardware blocker.
4. Reconcile what the shipped library, examples and runners each support.
   Check the no-traffic startup paths, the difference between capability
   and admission, and the absence of unsupported physical claims. Update
   the audit, relevant reports, backlog and progress together.

## Exit

Run `python scripts/verify.py --mode full --compiler gcc --build-dir .build/software-review`
and the queue checks in [the execution rules](README.md#work-and-review).
Rerun affected firmware and strict stack gates on changed inputs. For
unchanged inputs cite the exact prior build and why it still applies.
Record the revision, checks, both independent verdicts, resolutions,
remaining physical or policy questions and any deferred CI under `## 18`.
An unresolved software defect or missing required host check keeps this
stage open. Hand the verified scope to [stage 19](19_candidate.md).
