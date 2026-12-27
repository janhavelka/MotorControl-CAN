# 14 Preserve soak results until settlement

Follow the [queue](README.md) and [common rules](../COMMON.md). Use the
[stage 13 workload](13_soak.md) and host fakes. This stage owns S2 soak
restart and shared storage. Leave traffic classification with stage 13.

## Evidence

Read the [preparation checks](../../reports/residual_software_audit.md#preparation-checks)
and [bench contract](../../../examples/s2_bench/README.md#communication-soak).
At `f83fd62f`, a temporary change to
[`testSettledAndRebuiltTrialIdentity`](../../../test/soak_test.cpp)
called `begin(plan(6), now)` after 20,000 blocked turns of trial 5, with
`!active() && !settled()`. It accepted trial 6. After 2,000 unblocked
turns the output contained zero `SOAK_END` lines. The checked-in test
unblocks first. The command and marker cases below still need proof.

## Work

1. Make that case a regression. Fix [`Soak::begin`](../../../examples/s2_bench/Soak.cpp)
   to return `BUSY` until settlement. Preserve trial 5, its counters and
   pending output. Verify the refusal sends nothing. Unblock, check exactly
   one `SOAK_END` for 5 in order, then explicitly admit 6. Cover a formatted
   line waiting for room and a final line still to be formatted.
2. Trace `finishPhases`, `serviceMarkers`, `serviceAbsent`, `restoreBudgets`
   and idle service against [`settled()`](../../../examples/s2_bench/Soak.h).
   Test duration, `X` and finish timeout with a read awaiting release,
   an explicit marker on a fixture node, and node 3's probe and marker.
   Distinguish the owner's resync from the soak's own requests. Account
   for each ticket, reservation and restored budget. Drain late results
   once or retain unresolved work visibly. Never replay or force release.
   Check `SOAK_END settled=` against work at formatting and the
   [parser](../../../scripts/s2_evidence.py). Separately require console
   queue acceptance of the final line and settlement of owned work before
   reuse. Queue acceptance alone cannot establish host receipt.
   Match the `active()` and `settled()` comments to the actual idle,
   formatting, queue acceptance and resource boundaries.
3. Exercise the [bench admission path](../../../examples/s2_bench/main/main.cpp)
   on the host. Share production decisions with the test. For S29,
   `prepareArena` and [`BenchArena::acquire`](../../../examples/s2_bench/BenchHeap.h)
   can return the same soak without vacating it. Test another `S` and
   replacement by a different record while output or work is pending.
   Conversely, try `S` with a held record, unread console result, open
   reservation or pinned commissioning helper. Refuse conflicting wire
   work without losing data or sending a frame for the refused request.
   Preserve [local queries and independent stops](../../../examples/s2_bench/BenchConsole.cpp).
   After release and session closure prove sequential use and rejection
   of earlier trial IDs even after rebuilding the soak.
4. Reproduce the [false reset classification](../../reports/residual_software_audit.md#01)
   in the [offline runner tests](../../../scripts/s2_soak_test.py).
   Drop only `SOAK_END` on the same boot. Also simulate an early idle
   reply with time left, a delayed end and a real boot diagnostic.
   [The runner](../../../scripts/s2_soak.py) must keep a missing end
   incomplete. `PONG soak=0` alone cannot prove a reset, settlement or
   permission to start another trial. Preserve the captured bytes and
   identity. Check the reason, event log and every command sent. Retain
   bounded handling of an evidenced reboot and separate port loss.

## Exit

Run `soak`, `soak_n3`, `soak_transcript`, `s2_soak_transcript`,
`s2_soak_contract`, `s2_evidence_contract`, `bench_heap` and `bench_console`
together through CTest. Include new registered regressions. Compile
with `python scripts/check_firmware.py --target s2`. Record the trial
order, remaining resources, refusals and pending loaded UART checks
under `## 14` in the audit. Update [progress](PROGRESS.md) and stop.
