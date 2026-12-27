# Verify the final candidate on the exact pushed commit

The lead owns this [step 26 exit](26_handoff.md#exit). The archived
`kind: ci` entry in [SEQUENCE.json](SEQUENCE.json) tells AgentCore to
defer remote CI for this folder. It records no pass. Keep running the
required local checks and reviews. Record the SHA, deferred checks and
any known failures in the assigned report.

When the [temporary deferral](../START_HERE.md#agentcore-in-vs-code) ends,
stop the queue and restore normal CI policy in the manifest, instructions
and prompt checks together. Reconcile any earlier CI checkpoints. Verify
the [required jobs](../../../.github/workflows/verify.yml) on the exact
pushed candidate and link the runs in `docs/reports/P8.md` under the
[package reporting rules](README.md#running-one-package).
Recheck if the candidate changes. Keep the [release checks](../../../AGENTS.md#ci-and-local-verification)
in force throughout.
