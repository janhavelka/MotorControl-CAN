# 02 Diagnose startup waits and resets

Follow the [queue](README.md) and [common rules](../COMMON.md). Use the
[dispositions](../../reports/residual_software_audit.md#01) from [stage 01](01_claims.md).
Work offline on startup diagnostics and their tests only.

## Evidence

Read the [audit](../../reports/residual_software_audit.md), especially
[Startup and watchdog](../../reports/residual_software_audit.md#startup-and-watchdog),
[prompt 66](../../reports/prompt_66.md) and [runs 592–594, 727 and 735](../../bench/20261210-attended/README.md).
S31 and S74 leave two historical failures unexplained. A retained discovery
can explain a synthetic 138 s wait. The old capture does not identify that
cause. For S35 compare both [080 and 115](../../bench/20261205-p66/runs.zip).
Both start requests had `reset=false` and both captures contain a power-on
diagnostic. These and S59's renewed silence leave the physical cause open.
S32 has a panic compile check and an unavailable
path, with no reset observation on that image.

## Work

1. Trace `StartupChecks::advance` and `wait` through [startup dispatch](../../../examples/common/ProbeConsoleStartup.cpp).
   Compare the passive window, time waiting for shared storage and the
   per-axis budget. Reuse existing wait and admission fields. Compare a
   busy peer with the pending lane in `configurationDuringStartupSupervision`
   in [startup tests](../../../test/startup_checks_test.cpp). Both may
   appear queued. Correlate commissioning ownership before naming a cause.
2. Give the operator a bounded, read-only way to distinguish a stopped
   worker, a held read or discovery, an outstanding marker and a refused
   step. Correlate owner time, lane, wait start, last handoff and retained
   operation identity where available. Demonstrate the existing commands
   when sufficient. Add only missing evidence. Distinguish unknown values
   from zero. Distinguish a live console reporting a stalled lane from
   total silence, which needs an independent observation. Keep text and
   JSON within their output budgets.
3. Exercise release of the blocking result and expiry of a started check.
   Verify no stolen result, lost peer stop, duplicated return or extra
   download. Feed reset diagnostics through the shared S2 runners. Keep
   malformed, duplicated or late startup output from triggering work.
   Preserve [task watchdog](../../../examples/common/EspCanRuntime.cpp)
   subscription and panic guards. Check both axes in the simulated
   [flash guard](../../../scripts/s2_flash.py) and console closure with
   and without `restartOwed`. Leave startup writes and reset policy unchanged.

## Exit

Run CTest cases `startup_checks`, `prompt70_console`, `application_event_log`,
`bench_console`, `can_runtime_motion`, `s2_console_contract`,
`s2_console_account_contract`, `s2_smoke_contract` and `s2_flash_contract`. Include
a positive return and an unreleased wait. In the audit under `## 02`
record the shortest diagnostic sequence, unresolved causes and required
attended captures of boot, queue, bus and reset evidence. Update
[progress](PROGRESS.md) and stop. No reset, flash or live port access.
