# 21 P2 Position, velocity, ramps and changes during motion

Use the [driver index](README.md) and [common rules](../COMMON.md).
Take the remaining [v2](../archive/v2/README.md) checks from 33, 47, 54,
58, 59 and 60, reusing 35 and 52. Define a range and show how a firmware
caller requests, observes and stops motion. P4 owns synchronized starts.

Case specification for [30](30_hil.md). Follow the
[session rules](README.md#running-one-package) and [progress](PROGRESS.md).
[Host 27](27_drive_host.md) owns all software, examples, source
checks and offline tests below, including the host checks in Exit.
[29](29_campaign_host.md) delivers the rehearsed procedures. Reuse
verified results for unchanged paths. Run only the admitted observations
under the [bench rules](../COMMON.md#current-bench-rules) during 30.

## Evidence

- Recheck 86C English and Chinese manuals, PDF pp. 11–13 and 16–19, with
  EDS `2200`, `2201`, `2500`, `6064`, `606C`, `607A`, `6081`, `6083/6084`
  and `60FF`. On p. 13 the manuals disagree on velocity start order.
  Their unsigned 0–3000 rpm table conflicts with signed `60FF` on p. 17
  and in the EDS. Signed feedback alone cannot qualify reverse travel.
  See [Q03, Q04, Q11 and Q22–Q26](../../device_conflicts.md).
- The [forward velocity record](../../records/lichuan_c_velocity_forward.md)
  remains closed because `2201` was inferred. [5 December run 068](../../bench/20261205-p66/runs.zip)
  read `2201=1000` but began at `8050/0011` and its stop timed out.
  [8 December](../../bench/20261208-attended/README.md) runs 019 and 025
  (trials 281 and 286) each read identity and `2201=1000`, began at the
  record's `C050/0015`, requested +30 rpm for 12 s with 200 ms ramps and
  reported two quick-stop observations without uncertainty. Their plans set
  a 4 s interval, 4.5 s stop interval and 20 s deadline. Neither had a
  shaft witness or its own loop read.
- [9 December](../../bench/20261209-attended/README.md) runs 032 and 064
  measured about 100 turns per +100,000 pulses at `2201=1000`, positive
  counterclockwise from the shaft end, about 297.6 rpm at 300 commanded.
  Runs 078–084 measured velocity changes. Keep the [uncertain stop in 078](20_enable_stop.md#evidence)
  distinct from the camera observation and later runs. Runs 122 and 126 distinguish an
  immediate replacement from one buffered target. Queue depth is unknown.
- [Later runs](../../bench/20261210-attended/README.md) 700 and 702 measured
  short moves with triangular speed profiles. In 714 and 717 the trajectory
  fit the old ramp better after the acknowledged set-point. Check parameter
  readback separately from the effect on the active move. Node 1 at
  `2201=25600` faulted at 4310 and 4375 rpm. Keep these observed failures
  as bounds. There is no need to seek another overspeed fault.

## Work

Host 27 covers items 1–3 and 5. Prepare all mixed items offline.
Take only the observations in items 4–5.
Use campaign groups `P2-travel`, `P2-velocity`, `P2-change`.

1. Review [captures 019 and 025](../../bench/20261208-attended/runs.zip)
   separately against the [record criteria](../../reports/prompt_58.md#remaining).
   Verify identity and configuration continuity before using `2500=2` from
   014. Account for 022's uncertain 2000 rpm stop and 024's separate
   standstill acknowledgement before 025. Investigate the raw `6064`
   changes from word 6 to word 7 (+7 and −663 counts) before word 15.
   Keep the record closed without matching identity, loop, start and scale.
   If the evidence holds, limit any new claim to the tested settings and
   stop kind. Neither trial qualifies a wider range, physical direction or halt.
2. Before opening a revised record, resolve [S22](../../backlog.md).
   Justify and enforce a minimum enable observation window and polling
   schedule for that record. The 2 s window and 300 ms spacing were trial
   enable settings, separate from the run and stop intervals. Version 1
   bounds only the maximum window. Test the accepted boundary and
   reject inadequate schedules (including a zero window with
   zero spacing), stale evidence and out-of-range requests before transmission.
   Retain the inferred-scale refusal and S19's existing budget check for
   the due quick-stop command, two cycles and their interval.

   Exercise the installed caller as well as [the console](../../../examples/common/ProbeMotion.cpp).
   `makeVelocityEvidence` alone does not check the request. Apply
   `checkRecordVelocity` to the same request, ramps, scale, start and
   options passed to the session. Check the current loop separately.
   Test a changed start, rate, duration, stop kind and timing one at a time.
   A maximum duration does not establish shorter trials. Keep the record
   closed if the caller cannot enforce the measured scope.
3. Check [position](../../position_parameters.md), [velocity](../../velocity.md)
   and [user units](../../speed_units.md) through the existing common session
   and console. Cover signed targets, rounding, overflow, wrapped angles,
   stale origin and unknown relative base. Distinguish stored `607A` from
   actual `6064`. The commanded-base cases use synthetic evidence. Reuse
   independent position and velocity calibration and expiry tests. Verify the
   owner invalidates dependent work when `2201` changes. The [typed setter](../../driver_settings.md)
   preserves `2200` despite the manufacturer's RW declaration.
4. With P1 stop evidence, marked free shaft, independent cutoff and
   timestamped camera or encoder, fill only missing low-speed cases.
   Compare one user-unit move and one velocity run with native values,
   feedback and shaft travel. Cover absolute and relative endpoints and
   both directions across the existing and new runs. Bound travel and
   duration independently. End each velocity run with a verified stop.
5. Compare [change traces](../../reports/prompt_52.md) for bare writes,
   trigger edges and one outstanding replacement. For short moves and ramp
   changes compare requested, encoded, read-back and measured values.
   Test lost acknowledgement, stale acceptance and stop during replacement.
   Leave zero ramps, wider ranges and changes lacking a measured effect
   unavailable. Restore mode, scale and ramps explicitly, then verify
   release, standstill and faults.

## Exit

Before freeze, run `move_absolute`, `move_relative`, `move_angle`, `move_commanded`,
`lichuan_motion_parity`, `lichuan_axis_profile`, `velocity`, `velocity_owner`,
`acceleration_ramp`, `velocity_change`, `move_replacement`, `record_checks`,
`reviewed_records` and `record_console`. Reconcile the [P7 assignments](../../reports/P7.md#inventory-at-30b976e4)
in the P2 report. Record the supported range, measured error and stop
outcome per case. Document ignored changes, unsupported requests or missing
instrumentation separately. A successful write alone cannot establish
motion, completion or a new acceleration.
