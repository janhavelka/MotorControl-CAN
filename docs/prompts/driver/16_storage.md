# 16 Check axis placement and retained data

Follow the [queue](README.md) and [common rules](../COMMON.md). Use the
[stage 15](15_memory.md) build settings and measurements. Test placement
with host allocators. Keep board optimization with the application.

## Evidence

Read the [preparation checks](../../reports/residual_software_audit.md#preparation-checks),
[storage table](../../reports/residual_software_audit.md#storage),
[placement report](../../reports/prompt_53_storage.md) and
[17 December observations](../../bench/20261217-clocked/README.md).
For B06 and S65, checked startup attached one axis. Two stationary
witnesses fit in a different workload. Neither establishes a board limit.

## Work

1. Trace the [heap plan and startRoute](../../../examples/s2_bench/main/main.cpp).
   Fail the second axis allocation. Verify partial blocks are returned,
   the first axis and its evidence survive and the route sends nothing.
   Include a failed pair placement that leaves the first slot unarmed.
2. Exercise explicit selection under pressure in
   [BenchConsole](../../../examples/s2_bench/BenchConsole.cpp).
   `startupPlaced_` gates cleanup in `endStartupAxes`. `yieldStartupAxis`
   can also release a pre-existing idle placement. Test both origins.
   Yield only after placement fails, with zero `armedTrial`, no named
   stop budget and successful `disarmAxis`. Test refusal for each guard,
   including fixed attachments, busy axes and held records.
   Show an unread result prevents transfer until explicitly released.
   Check at most one transfer per selection, the new attachment and no
   traffic from placement. Force replacement failure after detachment.
   Before the next attempt, verify both nodes appear in the refusal
   notice and neither motion remains attached.
3. Preserve pending events and reserved stop capacity under pressure.
   Reuse the [console tests](../../../test/bench_console_test.cpp).
   For B04 verify [trace payloads and identities](../../../test/can_bus_health_test.cpp)
   survive result release and slot reuse. For B05 reject
   [stale field provenance](../../../test/drive_state_test.cpp) without
   changing the output. Admitted work and retained results own their bytes.
4. Compare a smaller layout only for demonstrated duplication. Require
   measured savings at equal capacity and load, preserved layout contracts
   and passing consumers. Otherwise document why the storage stays.
   Do not shrink queues or assume PSRAM.

## Exit

Run `bench_heap`, `bench_console`, `axis_storage`, `storage_placement`,
`group_stop`, `can_bus_health` and `drive_state` through CTest on the
default host build. Repeat the stage 15 checks and affected consumer tests for
any layout change. Record the cases and decision under `## 16` in the
[audit](../../reports/residual_software_audit.md). Leave total free heap,
largest block, stack high-water mark and service gaps under load for
attended measurement. Update [progress](PROGRESS.md) and stop.
