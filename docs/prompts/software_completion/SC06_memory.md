# SC06 Measure capacity and retained storage

Follow the [queue](README.md) and [common rules](../COMMON.md). Use SC01's
dispositions. Measure storage offline with host tests and compile-only
builds. Target-specific optimization belongs to the [platform](../optional/README.md).

## Evidence

Read the [audit](../../reports/residual_software_audit.md),
[storage table](../../reports/residual_software_audit.md#storage),
[placement report](../../reports/prompt_53_storage.md) and
[17 December observations](../../bench/20261217-clocked/README.md).
B04 and B05 measure nested allocations. A smaller route count reduces
capacity. For B06 and S65 two stationary witnesses fit while checked
startup attached one axis. Neither result defines a board maximum.

## Work

1. Make the table reproducible with the pinned S2 and S3 compilers.
   Record revision, flags, SDO and PDO counts, alignment and method.
   Compare `CanBusOwner`, `SdoClient`, `Diagnostic`, `Completion`,
   `PdoRoute`, `PdoRecord`, `ReadContext`, `ReadValue`, `ReadProvenance`,
   `ReadTarget` and `Binding`. Extend existing size reporting if needed.
   Separate nested bytes, shared arena storage and concurrent allocations.
2. Trace the [bench allocation plan](../../../examples/s2_bench/main/main.cpp).
   Test ordinary allocation refusal with the first axis still attached.
   Separately test explicit selection under memory pressure in
   [BenchConsole](../../../examples/s2_bench/BenchConsole.cpp). Only an
   idle startup axis can yield its storage. Verify a visible detachment
   if replacement then fails. Preserve pending events, stop capacity and
   unread results, including a result that prevents transfer. Reuse
   [trace lifetime tests](../../../test/can_bus_health_test.cpp) and
   [stale field tests](../../../test/drive_state_test.cpp).
3. Compare a smaller representation only where a concrete redundancy
   survives the lifetime review. Keep it only with measured savings at
   equal capacity, preserved layout contracts and passing consumer tests.
   Otherwise document the retention decision. Do not trade away provenance,
   shrink queues or assume PSRAM. Distinguish total free memory, largest
   block, stack high-water and static size.

## Exit

Run `capacity`, all registered channel variants, `capacity_mismatch`,
`axis_storage`, `storage_placement`, `can_bus_health`, `drive_state`,
`bench_console` and `stack_check_contract` through CTest. Follow the
[firmware gates](../../verification.md#firmware-compile-gates) for S2
and S3 and the [workflow](../../../.github/workflows/verify.yml) for
strict stack checks with both compilation databases. Record the commands,
comparison, limits of static analysis and outstanding loaded measurements
under `## SC06` in the audit. Give SC07 the image and capacity settings.
Update [progress](PROGRESS.md) and stop.
