# 08 Review output, filter and tuning restrictions

Follow the [queue](README.md) for this stage only. Review [P6](25_homing_io.md)
item 5 through existing captures and host tests. No physical output,
filter, current, loop or gain changes belong to this stage.

## Evidence

Read D03, D08 and H03 in the [claim review](../../audit/2026-12-26_finding_review.md)
and check the [corrections](../../reports/residual_software_audit.md#01) from [stage 01](01_claims.md).
Use the [P7 inventory](../../reports/P7_io.md), [I/O decisions](../../io_settings.md#per-field-decisions-for-do-filters-and-output-commands)
and [tuning guide](../../tuning.md). Reopen both P6 manuals on PDF
pp. 3, 7–8 and 17–20 and the EDS for `2102`, `2400:09–10`, `2401–2407`,
`2500–2520` and `60FE`. Compare [16 December](../../bench/20261216-targets/README.md#cold-readback-after-reseating-the-connector)
records with the observations and exclusions in P7. Preserve each
firmware and model boundary.

## Work

1. Check the conflicting `2400:0E` identities, function codes 2 and 3,
   polarity bits and reserved entries. Retain the origin and applicability
   of each claim under [Q06–Q09](../../device_conflicts.md). Do not
   transfer 57C facts to the 86C or try alternative layouts.
   Check the [operating manual](../../reference/vendor/CL86C_OL86C_operating_manual_zh.pdf)
   pp. 6–7 for the 57C headings, PA_01E and PA_02E and the proposed
   paired bits at 16–18. Preserve the unresolved model applicability.
2. Verify ordered typed reads, count-width selection, unknown values
   and unchanged output on errors. Keep the four reserved exclusions
   visible. The observed two-byte `60FE:00` count cannot establish
   a command and mask truth table. Check [console refusals](../../../test/probe_settings_app_test.cpp)
   for `io do` and `io 60fe` with zero transfers.
3. Trace the existing [control writer](../../../src/profiles/lichuan_c/Settings.cpp)
   through [tuning tests](../../../test/tuning_test.cpp). Verify that a
   changed loop selection writes only `2500`, checks `2501` unchanged
   and retains uncertainty on an unconfirmed change. Inspect unsupported
   paths for filter coefficients, encoder resolution, current and gains.
   Fix any confirmed admission or readback defect. Keep unsupported
   writes closed. Compare the S2 loop trial's release requirement
   with the typed writer's distinct state checks. Reconcile the raw
   `2502` value of 8400 in 841 and 942 with the p. 19 mA interpretation
   and p. 3 maximum of 8 A. No measured current or safe setting follows.
4. For the parent handoff specify what would establish the firmware
   output map, polarity, electrical response relative to DOCOM,
   filter timing and motor-specific bounds. Keep each unresolved fact
   separate from read coverage.

## Exit

Run `io_settings`, `reads`, `tuning`, `settings_write`, `settings_owner`,
`probe_settings_app` and `bench_route`. Under `## 08` in `docs/reports/P6.md` record
the source conflicts, test assertions, supported operations and blockers.
Create the report if absent.
Update the [progress rows](PROGRESS.md) for stage 08 and P6.
Stop after stage 08.
