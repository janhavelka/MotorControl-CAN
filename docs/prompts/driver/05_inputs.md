# 05 Check digital input edits and restoration

Follow the [queue](README.md) for this stage only. Use host tests and
retained evidence. [P6](25_homing_io.md) owns the attended
O1–O3 checks. Do not connect to a controller or change a drive.

## Evidence

Read O1–O3 and H05 in the [claim review](../../audit/2026-12-26_finding_review.md)
and check the [corrections](../../reports/residual_software_audit.md#01) from [stage 01](01_claims.md).
Reopen the P6 manuals on PDF pp. 7–8 and 17–19 and the EDS for `2400:00–08`,
`2101` and `60FD`. Check the [input inventory](../../reports/P7_io.md),
[prompt 77](../../reports/prompt_77.md#deferred-to-owner-return) and
[2 December records](../../bench/20261202-prompt-audit/README.md).
Compare DI3 inversion with `2101` and raw `60FD`. Keep wiring, assigned
function, polarity and observed level distinct. The captures do not
establish DI0–2 behavior or a bit mapping for `60FD`.

## Work

1. Trace [prepareInputEdit](../../../src/profiles/lichuan_c/InputSettings.cpp)
   and [DriveIo::assign](../../../examples/common/DriveIo.cpp). Preserve
   the DI3–DI6 edit restrictions, the undefined-input requirement for
   polarity edits there and the refusal to reverse an assigned motion
   input in `assign`. Check that unknown wiring and an unconnected
   terminal cannot silently erase assignments.
2. With a synthetic, fresh and stationary baseline, examine the full
   [requestIo](../../../examples/common/ProbeSettings.cpp) and
   [prepareIoSettings](../../../src/profiles/lichuan_c/Settings.cpp)
   path for the O2 trial. Test DI1, DI2 and DI0 individually. Preserve
   all seven function codes, other polarity bits and reserved bits on
   the wire. Verify the one changed word at `2400:01`, acknowledgement,
   complete readback and explicit restoration from fresh evidence.
   Exercise `configurationEligible` refusal as well as a synthetic
   eligible baseline. Account separately for Q20 one-use upload grants
   as in [the host test](../../../test/probe_settings_app_test.cpp).
   Record a blocked trial if the baseline cannot be acquired.
   Never broaden the ordinary edit path for this experiment.
3. Inject a stale baseline, an undocumented candidate function and a
   baseline whose assignment cannot be preserved. Refuse all three
   before an O2 download. Keep the ordinary writer's separate
   [repair of 99 to 0](../../../test/settings_owner_test.cpp) working.
   Restore O2 with a separately prepared full candidate. The DI3–DI6
   edit helper `nextInputRestore` cannot restore DI0–DI2.
4. Inject a lost reply and a readback mismatch.
   A lost acknowledgement leaves a possible write uncertain. A confirmed
   write with contradictory readback retains `confirmed` and `effectsPossible`
   and fails with `REPLY_ERROR`. Stop for explicit reconciliation in both
   cases. Do not automatically retry, restore or save.
   Document a bounded attended procedure or the exact missing prerequisite.

## Exit

Run `input_settings`, `io_settings`, `stop_input`, `settings_write`,
`settings_owner` and `probe_settings_app`. Reuse existing assertions and
add missing cases. Record frame counts, before and after values, failures
and O1–O3 prerequisites under `## 05` in `docs/reports/P6.md`, creating
the report if absent.
Update the [progress rows](PROGRESS.md) for stage 05 and P6.
Stop after stage 05.
