# 04 Verify wired stop and watchdog behavior

Follow the [queue](README.md) and [common rules](../COMMON.md). Use the
[dispositions](../../reports/residual_software_audit.md#01) from [stage 01](01_claims.md).
Review the existing application protections on host fakes
and compile fixtures only.

## Evidence

Read the [audit](../../reports/residual_software_audit.md),
[wired stop findings](../../reports/residual_software_audit.md#wired-stop),
[host loss guide](../../host_loss.md) and [CLI contract](../../cli_contract.md).
The M15 software corrections and S55 synthetic pin build already exist.
[P6 work 2](25_homing_io.md#work) retains the drive input tests.
An external watchdog circuit and physical stop latency need separate evidence.

## Work

1. Trace one STOP and one release from input through
   [runtime submission and dispatch](../../../examples/common/ProbeConsoleRuntime.cpp),
   `StopLine`, `HardwareWatchdog` and [owner service](../../../examples/common/EspProbeMain.cpp).
   Compare direct and queued handling. Reuse existing tests. Add a
   regression for each uncovered failure and fix reproduced defects.
2. With output blocked, interleave a queued release and a later STOP or
   trip from both STOPPED and RELEASED. Include duplicate ID, malformed
   group deadline, a failed GPIO write, tied timestamps, invalid time,
   failed or low permit and lost health. Assert RUN never rises on drain.
   Verify an explicit new release succeeds only with current health,
   qualified pulse edges and permit where fitted. Verify the zero-gap
   service timestamp and expiry at equality with a configured gap.
3. Check a latched clock failure with the last known time, withheld WDI
   and a local STOP attempt. The ESP loop skips console service without
   a valid clock. Never infer group dispatch or a drive stop from that
   attempt. Separately trip the line with service running and check
   independent per-axis outcomes even on a failed GPIO write. Reject conflicting
   pins and wrong targets. Preserve the inactive board defaults.

## Exit

Run `stop_line`, `hardware_watchdog`, `group_stop`, `board_io_runtime`,
`can_runtime_motion`, `multi_axis_console`, `esp_probe_platform`,
`esp_s2_probe_platform` and `firmware_build_contract`
through CTest. Run `python scripts/check_firmware.py --target idf-stopline`
with the [pinned SDK](../../verification.md). Check resolved pin and panic
settings. Never run this fixture on hardware. Record under `## 04` in
the audit what was simulated, compiled and still needs electrical
measurement, including DI functions 5 and 6, loaded latency and rearm.
Update [progress](PROGRESS.md) and stop.
