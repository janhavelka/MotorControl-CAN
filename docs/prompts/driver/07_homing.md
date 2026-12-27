# 07 Establish the first homing observation path

Follow the [queue](README.md) for this stage only. Use host tests and
retained evidence for [P6](25_homing_io.md) item 3.
No live enable, homing, mode change or reset belongs to this stage.

## Evidence

Read [homing](../../homing.md), [P7](../../reports/P7_io.md#homing-workflow)
and [Q11, Q14 and Q21](../../device_conflicts.md). Reopen both P6 manuals
on PDF pp. 13–18 and the EDS for `6040`, `6041`, `6060`, `6061`,
`607C`, `6098–609A`, `2100`, `2101` and `2200`. Compare the prerequisites
and refusals in stages [05](../../reports/P6.md#05) and [06](../../reports/P6.md#06) with the
actual public calls.

## Work

1. For 17, 18, 24 and 29 trace [BenchRoute::startHome](../../../examples/s2_bench/BenchRoute.cpp),
   [mode 6 enable](../../../src/profiles/lichuan_c/Actions.cpp) and
   [ProbeMotion::requestHome](../../../examples/common/ProbeMotion.cpp).
   Keep these paths distinct. The S2 route calls the session directly,
   supplies closed evidence without a limit policy and cancels any
   unexpected admission. Test zero downloads. The enable experiment
   requires `homingEnableQualified`. For each method document a separately reviewed
   way to obtain the first observation without assuming prior success,
   or name its blocker. Include direction, switch polarity and edges,
   independent time and travel bounds, cutoff and interruption.
2. Verify [prepareHome](../../../src/profiles/lichuan_c/Homing.cpp)
   through the owner with synthetic prerequisites only. Check method,
   both speeds, ramp and signed offset. Preserve the difference between
   the manual sequence and the driver's five setup writes. Keep Q14 open
   until coordinate preservation through setup has independent evidence.
3. Inspect withdrawal before trigger and reference invalidation at
   `beginHomeTrigger`. Inject a lost trigger reply, interruption,
   failed stop and boot-up. Keep trigger and stop outcomes separate.
   Never resume automatically. Check stale high status bit 8, missing
   activity and wrong final switch evidence, including method 29's
   earlier active origin. Verify `getHomeReference` refuses an unqualified
   or invalidated reference without modifying its output.
4. Describe the return to position mode, fresh reference check and
   independent offset comparison, or record the Q11 blocker. Keep
   ordinary homing gated by measured evidence and acknowledged `000F`.

## Exit

Run `homing`, `homing_action`, `homing_owner`, `motion_limits`,
`enable_action`, `bench_route` and `probe_motion_actions`. Add regressions where the
existing tests miss a transition. In `docs/reports/P6.md` under `## 07`
list each method, tests, remaining observations and blockers. Create
the report if absent.
Update the [progress rows](PROGRESS.md) for stage 07 and P6.
Stop after stage 07.
