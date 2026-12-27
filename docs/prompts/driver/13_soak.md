# 13 Verify workload and trace accounting

Follow the [queue](README.md) and [common rules](../COMMON.md). Use the
[stage 03 recovery sequence](../../reports/residual_software_audit.md#03). Work offline on the S2
workload contract and its evidence. Long runs remain [consumer work](../optional/README.md).

## Evidence

Read the [audit](../../reports/residual_software_audit.md), its
[grant check](../../reports/residual_software_audit.md#bench-grants),
[prompt 66](../../reports/prompt_66.md) and
[the original findings](../../audit/2026-12-26_finding_review.md).
S13 concerns unexpected PDOs even when uploads succeeded. S15's fixed
grant range was corrected. [Stage 14](14_settlement.md) owns S29,
admission conflicts and retention through settlement.

## Work

1. Trace [Soak::trackInterface](../../../examples/s2_bench/Soak.cpp)
   through [the runner](../../../scripts/s2_soak.py) and
   [SoakChecker](../../../scripts/s2_evidence.py). Document what the
   counters establish. Keep unmatched frames, trace overwrites, discarded
   network observations, controller loss and host line gaps separate.
2. Provide an offline test with a declared background PDO and an unexpected
   frame during an SDO. Compare a current, distinctly configured route with
   an ambiguous or malformed sample. Require normal dispatch and count every
   rejection. Preserve the default undeclared-traffic anomaly. An aggregate
   counter alone cannot classify a frame. If the image cannot establish
   the declaration, reject that workload explicitly and test the exclusion.
   Never hide a gap, infer uninterrupted operation or consume a second RX stream.
3. Reproduce the [frozen dump failure](../../reports/residual_software_audit.md#preparation-checks)
   through the existing [soak rig](../../../test/soak_test.cpp). Fix
   `formatDump` so it never prints beyond the range frozen for this dump.
   Test no overwrite, partial loss, exact exhaustion and full overwrite
   before the abandonment deadline. Count each missing entry once.
   Check emitted indices, exactly one end record, loss counters and the
   parsed transcript. Repeat with abandonment during a blocked output.
4. At trial start compare an empty tap with a queued pretrial submission,
   including `FAILED_UNSENT`. Check retained owner diagnostics and network
   observations separately. Determine whether `copySubmission` can charge
   earlier traffic to this trial. Fix any confirmed misattribution without
   silently losing history or changing ordinary receive dispatch.
5. Check the earlier high-grant inventory followed by the one-shot map,
   range exhaustion and ordinary typed identity. Preserve one-shot and
   restoration obligations. Use simulated transfers only.

## Exit

Run CTest cases `soak`, `soak_n3`, `soak_transcript`, `s2_soak_transcript`,
`s2_soak_contract`, `s2_evidence_contract`, `bench_console`, `pdo_experiment`
and `device_evidence` on the default host build. Include both transcript
tests in the same selection. Record the workload, expected counts, actual
losses, exclusions and pending attended map restoration under `## 13` in
the audit. Give stages 14 and 17 a reproducible load.
Update [progress](PROGRESS.md) and stop.
