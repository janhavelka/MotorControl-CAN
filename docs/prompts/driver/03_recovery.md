# 03 Recover a route and refresh motion evidence

Follow the [queue](README.md) and [common rules](../COMMON.md). Use the
[dispositions](../../reports/residual_software_audit.md#01) from [stage 01](01_claims.md).
Exercise the consumer's explicit recovery path with host
fakes and retained evidence only.

## Evidence

Read the [audit](../../reports/residual_software_audit.md),
[route recovery](../../reports/residual_software_audit.md#route-recovery),
[P5 work 4](23_faults.md#work), [runs 330, 331 and 348](../../bench/20261210-attended/runs.zip)
and [pause005 and the S62 sequences](../../bench/20261210-attended/soak.zip).
For S50 and S51, node 2 was Degraded in 330 and Offline in 331.
Explicit recovery worked on image O in 348. Marker exhaustion
can occur with `reuse_stopped=false`. S61 local record discard has a
host fix. S62 refused stale limits correctly. The old `soak4h.py` is
campaign evidence. Use the tracked [bench runner](../../../scripts/s2_bench.py).

## Work

1. Exercise one node's loss while its peer remains serviceable. Test an
   eligible marker, exhausted pairs, heartbeat alone, observed boot and
   explicit recovery. Check probe spacing and no ineligible transmission.
   Preserve the frozen display marked `notObserved` during an outage.
   When observation resumes, reject prior-generation Online and fault
   evidence and service replies tied to a strict recovery boundary.
   Allow a current boot to establish the boundary itself.
   Show when existing policy requires operator action. Preserve quarantine,
   accepted-risk choices and unresolved writes. Do not select automatic
   reacceptance, fault clearing, retries or re-enable.
2. Reproduce the stale snapshot after resynchronization and separately
   after a PDO configuration change. Provide a tested, explicit refresh
   sequence through `limits-snapshot`, `BenchRoute::copyLimits`,
   [BenchConsole::arm](../../../examples/s2_bench/BenchConsole.cpp) and
   [ProbeMotion::limitPolicy](../../../examples/common/ProbeMotion.cpp).
   Reuse the tracked paths. Correct missing orchestration or guidance.
   Require current binding, identity, assignment, soft limits and effective
   levels. For Q20 test application refusal of unreviewed `2400` and
   `607D` uploads even on a confirmed channel. Check each required grant
   once, separately from ordinary identity reads. Neither recovery nor the
   snapshot starts motion.
   In [the console test](../../../test/bench_console_test.cpp) call
   `route.begin` directly as in `testArmingAfterRouteWorkRelease`.
   The rig's `begin` primes the limits on every arm and would conceal
   the stale case. Start with an invalidated snapshot. Check the
   guarded move and transmitted frames, since arming alone need not
   fail. Complete and release the new snapshot record before rearming
   and submitting a distinct simulated move.
3. Distinguish generation invalidation from elapsed age. Check disabled
   caps and two unequal nonzero move and velocity caps at equality and
   one microsecond beyond. Reproduce the [velocity refusal](../../reports/residual_software_audit.md#01)
   with a 1 s move cap, a 15 s velocity cap and a snapshot about 2 s
   old. Compare the reversed caps and equal or disabled controls.
   `arm` passes `moveAgeUs` on both paths and ignores the setter
   result. Apply the operation's age limit when transferring the
   observations. Keep invalidation and the final admission guard.
   Check the setter result and the emitted frames. A failed transfer
   must never let a previous observation authorize a new request.
4. Prove missing, stale, wrong-axis and interrupted refreshes leave the
   guarded move unsent. With other prerequisites satisfied, only a new
   explicit simulated request may proceed. Preserve unread operations
   and peer results. Test S61 discard on the same unique route and
   refusal across a binding change. Give stages [06](06_limits.md) and
   [12](12_integration.md) the exact evidence and invalidation sequence.

## Exit

Run `node_supervisor`, `supervisor_recovery`, `sdo_reconciliation`,
`owner_self_repair`, `bench_route`, `bench_console`, `multi_axis_console`, `record_console`,
`motion_limits`, `s2_bench_contract` and `s2_bench_console_contract` through CTest.
Record commands, handoff counts, counterexamples and the separate
attended replug and pause005 checks under `## 03` in the audit.
Update [progress](PROGRESS.md) and stop.
