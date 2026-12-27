# 06 Check soft limits and retreat admission

Follow the [queue](README.md) for this stage only. Exercise the host
paths in [P6](25_homing_io.md) items 2 and 4. Use synthetic
events and retained records only. Leave travel tests to the attended parent.

## Evidence

Check [P7](../../reports/P7_io.md), the P6 manuals on PDF pp. 13–19,
the EDS for `2100`, `2101`, `2200`, `2202`, `2400:01–08`, `607C` and `607D`, and
[Q04, Q05, Q14 and Q21](../../device_conflicts.md). Compare the
home-relative definition cited in P6 with the actual drive evidence.
The [selector trials](../../reports/P7_io.md#settings-and-physical-effects)
establish readback only. Reuse the [input evidence from stage 05](05_inputs.md)
and the [stage 03](03_recovery.md) [recovery results](../../reports/residual_software_audit.md#03)
where applicable.

## Work

1. Trace [checkMotionLimits](../../../src/profiles/lichuan_c/MotionLimits.cpp)
   through move and velocity admission. With guards enabled test both
   signs, held limits, unknown wiring, and stop functions 5 and 6. A
   retreat from a held limit needs the measured sign and matching
   `awayStartQualified`. In [position admission](../../../src/profiles/lichuan_c/Position.cpp)
   require known displacement from a qualified `ACTUAL` witness. Refuse
   a held-limit retreat with a missing, assumed or commanded witness.
   [Velocity](../../../src/profiles/lichuan_c/Velocity.cpp) uses the sign
   of the effective native rate. Assert the limit after `0006` and
   `0007` too. With `inputGuard` off, verify that active stop functions
   5 and 6 still block a start.
   Give the first independent observation
   procedure or identify the exact blocker. The five B4 host cases
   cannot establish a measured travel relation.
2. Check the stage 03 recovery handoff at the public admission boundary.
   Reject stale evidence after a generation change and verify that
   acquiring fresh evidence alone issues no move or replay. Stage 03 owns
   the application refresh. Use a host fixture if that path is unavailable.
3. Extend the [owner tests](../../../test/settings_owner_test.cpp) and
   [limit tests](../../../test/motion_limits_test.cpp) across both orders.
   With `2100` bit 1 set, reject arming. After an acknowledged selector
   change to 1, check unchanged `607D` and refuse homing until limits are
   `KNOWN_DISABLED`. Make all other prerequisites valid. Count earlier
   writes separately and prove zero downloads for each refused step.
4. Isolate the synthetic `BOUND` proof. For a qualified `ACTUAL` home,
   compare `observedUs` to `write.startedUs` just before, at equality
   and one microsecond later. Expect `BOUND` for the first two and
   `UNKNOWN` for the last. Check a changed binding and a lost acknowledgement.
   Do not infer a physically viable ordering from synthetic timestamps.

## Exit

Run `motion_limits`, `settings_owner`, `probe_settings_app`, `homing_owner`,
`stop_input`, `move_absolute` and `velocity`. Record both orders, refusals and
unresolved coordinate, enforcement and switch checks under `## 06` in
`docs/reports/P6.md`, creating it if absent.
Update the [progress rows](PROGRESS.md) for stage 06 and P6.
Stop after stage 06.
