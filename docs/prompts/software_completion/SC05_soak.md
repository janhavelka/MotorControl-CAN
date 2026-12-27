# SC05 Verify workload and trace accounting

Follow the [queue](README.md) and [common rules](../COMMON.md). Use the
SC03 recovery sequence. Work offline on the S2 workload contract and
its evidence. Long runs remain [consumer work](../optional/README.md).

## Evidence

Read the [audit](../../reports/residual_software_audit.md), its
[grant check](../../reports/residual_software_audit.md#bench-grants),
[prompt 66](../../reports/prompt_66.md) and
[the original findings](../../audit/2026-12-26_finding_review.md).
S13 concerns unexpected PDOs even when uploads succeeded. For S29 the
bench records, the console's commissioning helper and the soak share
the arena. The console reserves its own result storage. Conflicting
work must wait for release. Local inspection and the independent stop
path remain available. S15's fixed grant range was corrected.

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
3. Exercise the [actual soak admission path](../../../examples/s2_bench/main/main.cpp).
   Test sequential use, refusal on conflicting wire work, held records,
   reservations and a pinned helper, then recovery after explicit release.
   Preserve held data, local queries and independent stops under pressure.
   Check the earlier high-grant inventory followed by the one-shot map,
   range exhaustion and ordinary typed identity. Preserve one-shot and
   restoration obligations. Use simulated transfers only.

## Exit

Run CTest cases `soak`, `soak_n3`, `soak_transcript`, `s2_soak_transcript`,
`s2_soak_contract`, `s2_evidence_contract`, `bench_console`, `pdo_experiment`
and `device_evidence` on the default host build. Include both transcript
tests in the same selection. Record the workload, expected counts, actual
losses, exclusions and pending attended map restoration under `## SC05` in
the audit. Supply SC07 a reproducible load. Update [progress](PROGRESS.md)
and stop.
