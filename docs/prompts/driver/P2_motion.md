# P2 Position, velocity, ramps and changes during motion

Use the [driver index](README.md) and [common rules](../COMMON.md).
Take the remaining [v2](../archive/v2/README.md) checks from 33, 47, 54,
58, 59 and 60, reusing 35 and 52. Define a range and show how a firmware
caller requests, observes and stops motion. P4 owns synchronized starts.

Execute only this package. Follow the [session instructions](README.md#running-one-package)
and update [its progress row](PROGRESS.md) with the results.

## Evidence

- Recheck 86C English and Chinese manuals, PDF pp. 11–13 and 16–18, with
  EDS `2201`, `6064`, `606C`, `607A`, `6081`, `6083/6084` and `60FF`.
  The p. 13 unsigned 0–3000 rpm table conflicts with signed `60FF` on
  p. 17 and in the EDS. Keep signed feedback distinct from command limits.
  See [Q03, Q04, Q11 and Q22–Q26](../../device_conflicts.md).
- [9 December](../../bench/20261209-attended/README.md) runs 032 and 064
  measured about 100 turns per +100,000 pulses at `2201=1000`, positive
  counterclockwise from the shaft end, about 297.6 rpm at 300 commanded.
  Runs 078–084 measured velocity changes. Runs 122 and 126 distinguish an
  immediate replacement from one buffered target. Queue depth is unknown.
- [Later runs](../../bench/20261210-attended/README.md) 700 and 702 measured
  short moves with triangular speed profiles. In 714 and 717 a new set-point
  was acknowledged but the active move retained the old ramp. Node 1 at
  `2201=25600` faulted at 4310 and 4375 rpm. Keep these observed failures
  as bounds. There is no need to seek another overspeed fault.

## Work

1. Review the [measured record](../../reports/prompt_58.md#remaining)
   against run 068 of 5 December. Its own capture read `2201=1000`, but
   its stop timed out. Use only matching identity, loop, start and scale
   evidence. Test out-of-range and stale records refusing before transmission.
   Keep the velocity record closed if its basis cannot be established.
2. Check [position](../../position_parameters.md), [velocity](../../velocity.md)
   and [user units](../../speed_units.md) through the public API and console.
   Include signed targets, rounding, overflow, unknown relative base, stale
   origin and the distinction between stored `607A` and actual `6064`.
3. With P1 stop evidence, marked free shaft, independent cutoff and
   timestamped camera or encoder, fill only missing low-speed cases.
   Compare one user-unit move and one velocity run with native values,
   feedback and shaft travel. Cover absolute and relative endpoints and
   both directions across the existing and new runs. Bound travel and
   duration independently. End each velocity run with a verified stop.
4. Compare [change traces](../../reports/prompt_52.md) for bare writes,
   trigger edges and one outstanding replacement. Test lost acknowledgement,
   stale acceptance and stop during replacement. Leave zero ramps, wider
   ranges and changes lacking a measured effect unavailable. Restore mode,
   scale and ramps explicitly, then verify release, standstill and faults.

## Exit

Run `move_absolute`, `move_relative`, `velocity`, `acceleration_ramp`,
`velocity_change`, `move_replacement` and `record_checks`. Record the supported
range, measured error and stop outcome per case. Document ignored changes,
unsupported requests or missing instrumentation separately. A successful
write alone cannot establish motion, completion or a new acceleration.
