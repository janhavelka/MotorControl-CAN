# 15 Measure capacity and retained storage

Follow the [queue](README.md) and [common rules](../COMMON.md). Use the
[dispositions](../../reports/residual_software_audit.md#01) from [stage 01](01_claims.md).
Measure storage offline with host tests and compile-only
builds. Target-specific optimization belongs to the [platform](../optional/README.md).

## Evidence

Read the [audit](../../reports/residual_software_audit.md),
[storage table](../../reports/residual_software_audit.md#storage),
[placement report](../../reports/prompt_53_storage.md) and
[17 December observations](../../bench/20261217-clocked/README.md).
B04 and B05 measure nested allocations. A smaller route count reduces
capacity. For B06 and S65 two stationary witnesses fit while checked
startup attached one axis. Neither result defines a board maximum.
The [preparation check](../../reports/residual_software_audit.md#preparation-checks)
found different S2 and S3 channel counts in the firmware databases.
[Stage 16](16_storage.md) owns placement, lifetimes and possible layout changes.

## Work

1. Make the table reproducible with the pinned S2 and S3 compilers.
   Record revision, flags, SDO and PDO counts, alignment and method.
   Compare `CanBusOwner`, `SdoClient`, `Diagnostic`, `Completion`,
   `PdoRoute`, `PdoRecord`, `ReadContext`, `ReadValue`, `ReadProvenance`,
   `ReadTarget` and `Binding`. Extend existing size reporting if needed.
   Separate nested bytes, shared arena storage and concurrent allocations.
2. Correct [the stack checker](../../../scripts/check_stack.py). Resolve
   `MOTORCONTROLCAN_SDO_CHANNELS` and `MOTORCONTROLCAN_PDO_ROUTES` for
   each image from its actual owner and adapter compile commands. Check
   consistency across consumers. Account for optional `OWNER_REQUESTS`,
   `OWNER_PRODUCERS` and `DISCOVERY_TARGETS` overrides from
   [capacity.cmake](../../../adapters/canopennode/capacity.cmake)
   or reject the unsupported layout explicitly. Pass the target's capacity to both
   `compile_unit` and `context_sizes`. Report effective flags for each
   target and distinguish the SDK language mode from the C++11 probe.
   Label standalone estimates without an image database explicitly.
3. Test distinct images in the same invocation, reversed order, mismatched
   units and missing evidence. Reject ambiguous image comparisons. Check
   compiled sizes against an independent probe at the same capacity.
   Preserve strict frame, call-chain, source and drift checks. Investigate
   any newly exposed limit failure. Never relax budgets to get a pass.

## Exit

Run `capacity`, all registered channel variants, `capacity_mismatch`,
`stack_check_contract` and `firmware_build_contract` through CTest. Follow the
[firmware gates](../../verification.md#firmware-compile-gates) for S2
and S3 and the [workflow](../../../.github/workflows/verify.yml) for
strict stack checks with both compilation databases. Record the commands,
comparison, limits of static analysis and outstanding loaded measurements
under `## 15` in the audit. Give stages 16 and 17 the image and
capacity settings. Update [progress](PROGRESS.md) and stop.
