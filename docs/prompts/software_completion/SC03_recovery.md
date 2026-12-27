# SC03 Recover a route and refresh motion evidence

Follow the [queue](README.md) and [common rules](../COMMON.md). Use SC01's
dispositions. Exercise the consumer's explicit recovery path with host
fakes and retained evidence only.

## Evidence

Read the [audit](../../reports/residual_software_audit.md),
[route recovery](../../reports/residual_software_audit.md#route-recovery),
[P5 work 4](../driver/P5_faults.md#work) and [runs 330, 348 and pause005](../../bench/20261210-attended/README.md).
For S50 and S51, explicit recovery worked on image O. Marker exhaustion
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
   levels. Respect Q20 and one-use permissions. Neither recovery nor the
   snapshot starts motion.
   In [the console test](../../../test/bench_console_test.cpp) call
   `route.begin` directly as in `testArmingAfterRouteWorkRelease`.
   The rig's `begin` primes the limits on every arm and would conceal
   the stale case. Start with an invalidated snapshot. Check the
   guarded move and transmitted frames, since arming alone need not
   fail. Complete and release the new snapshot record before rearming
   and submitting a distinct simulated move.
3. Prove missing, stale, wrong-axis and interrupted refreshes leave the
   guarded move unsent. With other prerequisites satisfied, only a new
   explicit simulated request may proceed. Preserve unread operations
   and peer results. Test S61 discard on the same unique route and
   refusal across a binding change. Give [P6b](P6b_limits.md) and
   [P8b](P8b_integration.md) the exact evidence and invalidation sequence.

## Exit

Run `node_supervisor`, `supervisor_recovery`, `sdo_reconciliation`,
`owner_self_repair`, `bench_route`, `bench_console`, `record_console`,
`motion_limits`, `s2_bench_contract` and `s2_bench_console_contract` through CTest.
Record commands, handoff counts, counterexamples and the separate
attended replug and pause005 checks under `## SC03` in the audit.
Update [progress](PROGRESS.md) and stop.
