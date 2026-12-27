# 17 Measure service gaps and queue pressure

Follow the [queue](README.md) and [common rules](../COMMON.md). Use the
workload from [13](13_soak.md), settlement checks from [14](14_settlement.md),
capacity settings from [15](15_memory.md) and placement results from
[16](16_storage.md). Work only with host fakes, compile outputs and
retained captures.

## Evidence

Read the [audit](../../reports/residual_software_audit.md),
[prompt 55](../../reports/prompt_55.md), [prompt 56](../../reports/prompt_56.md),
[run 033](../../bench/20261208-attended/README.md) and [P1](../../reports/P1.md).
For S41 the two short-timeout runs reported 9 and 14 local ends with
zero `QUEUE_EXPIRED`. An earlier pending TX is a hypothesis.
For S33 and S45 the 10 ms SYNC watch at 2 Mbaud was complete through
`PDOW_END`. The [raw tail](../../bench/20261208-attended/sync-033.zip)
ends partway through a later `TIMING pass` line. Compare `partial_line_hex`
in the [summary](../../bench/20261208-attended/runs.zip) before attributing loss.
S54 still needs comparable pass timing on the intended images.

## Work

1. Trace [FirmwarePhaseTiming](../../../examples/common/FirmwareProbe.h),
   `dispatchAdmitted` and [TwaiAdapter::promote](../../../adapters/twai/TwaiAdapter.cpp).
   Correlate admission, queue and response deadlines, handoff, SDK
   acceptance, report and reply using operation, step, epoch and units.
   Keep the separate dispatch turn visible. Add bounded diagnostics only
   where an actual distinction is missing. Measure their cost or mark
   unavailable quantities explicitly.
2. Simulate an occupied queue, deferred submission, expiry at equality,
   rejection before the SDK, lost reply after possible TX and an ordinary
   success. Check peer service, no replay and correct uncertainty. Compare
   matched loads with and without tracing, including a simulated position
   request. Separate synthetic timing from image measurements. Keep the
   shared image cache settings unchanged pending measurements.
3. Use [the UART comparator](../../../scripts/s2_uart_compare.py) with
   intact and damaged captures. Show when attribution is impossible.
   For T05 record the planning validator duration and machine load from
   comparable runs. Keep the 240 s test limit. A host timeout, controller
   loss and serial capture gap require separate evidence.

## Exit

Run `firmware_probe`, `twai_adapter`, `twai_driver`, `can_bus_owner`,
`can_runtime`, `sync_owner`, `sync_watch_contract`, `s2_uart_compare_contract`
and `planning_validator_contract` through CTest. Record the comparison
and reproducible commands under `## 17` in the audit. Keep unexplained
local ends, 3 Mbaud behavior, real position timing and representative CI
durations open wherever measurements are missing. Update
[progress](PROGRESS.md) and stop.
