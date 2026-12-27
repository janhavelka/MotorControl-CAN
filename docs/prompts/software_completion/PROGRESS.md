# Software completion progress

[Execution rules](README.md) · [Manifest](SEQUENCE.json) · [Driver status](../driver/PROGRESS.md) · [Findings](../../reports/residual_software_audit.md)

Start a fresh queue with SC01. These rows track the host reviews and their deliverables.
Pending preserves all prior evidence. Follow the [report rule](README.md#record-the-result)
when changing a row. A host result never changes hardware qualification.

| ID | Assignment | State | Next check or evidence |
| --- | --- | --- | --- |
| SC01 | [Reconcile the audit against this revision](SC01_claims.md) | Pending | Classify each claim and assign only verified gaps. |
| SC02 | [Diagnose startup waits and resets](SC02_startup.md) | Pending | S31, S32, S35, S59, S74. Reproduce distinct waits and check what survives a reset. |
| SC03 | [Recover a route and refresh motion evidence](SC03_recovery.md) | Pending | S50, S51, S61, S62. Check re-entry after resync against P5 and P6. |
| SC04 | [Verify wired stop and watchdog behavior](SC04_stop.md) | Pending | M15, S55. Test integration under pressure and failed health checks. |
| P6a | [Check digital input edits and restoration](P6a_inputs.md) | Pending | P6 work 1. Compare complete input candidates with their baseline. |
| P6b | [Check soft limits and retreat admission](P6b_limits.md) | Pending | P6 work 2 and 4. Exercise both orders and the reference time boundary. |
| P6c | [Establish the first homing observation path](P6c_homing.md) | Pending | P6 work 3. Account for all four methods without assuming prior success. |
| P6d | [Review output, filter and tuning restrictions](P6d_outputs.md) | Pending | P6 work 5. Verify the supported subset and every dependent refusal. |
| P6e | [Review P6 coverage and unresolved evidence](P6e_review.md) | Pending | Reconcile the P7 allocation, regressions and physical exclusions for P6. |
| P8a | [Build isolated native and ESP-IDF consumers](P8a_consumers.md) | Pending | P8 work 1. Check exports and a passive firmware build. |
| P8b | [Exercise explicit two-axis operation and loss](P8b_integration.md) | Pending | P8 work 1–3. Reuse I02 and check the remaining example paths. |
| SC05 | [Verify workload and trace accounting](SC05_soak.md) | Pending | S13, S29, S15. Declare expected traffic and test loss accounting offline. |
| SC06 | [Measure capacity and retained storage](SC06_memory.md) | Pending | B04–B06, S65. Compare equivalent workloads and preserve lifetimes. |
| SC07 | [Measure service gaps and queue pressure](SC07_timing.md) | Pending | S33, S41, S54, S45, T05. Separate queue, wire, capture and CI timing. |
| SC08 | [Audit the integrated software independently](SC08_review.md) | Pending | Reconcile cross-module regressions, evidence and unresolved findings. |
| P8c | [Prepare the scoped firmware handoff](P8c_handoff.md) | Pending | P8 work 4–5. Verify the supported subset and identify every deferred check. |
