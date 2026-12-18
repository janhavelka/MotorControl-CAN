# P1 Enable, release, mode selection and stops

Use the [driver index](README.md) and [common rules](../COMMON.md).
Take the remaining [v2](../archive/v2/README.md) checks from 31, 47 and 57,
reusing 30, 35 and 72. Establish which starting states a caller can use on
the tested CL86-C. Keep machine interlocks and recovery policy in the caller.

Execute only this package. Follow the [session instructions](README.md#running-one-package)
and update [its progress row](PROGRESS.md) with the results.

## Evidence

- Reopen the 86C English and Chinese manuals, PDF pp. 11–13 and 16, and
  the EDS entries for `6040`, `6041`, `605D`, `6060` and `6061`. The examples
  show 6, 7 and 15 for enable. Halt and quick stop have different transitions.
  The signed 16-bit `605D` default of 1 has no established option semantics.
  See [Q02, Q10–Q12 and Q20](../../device_conflicts.md).
- [9 December](../../bench/20261209-attended/README.md) runs 036 and 039
  observed release to `8031/0011` on both drives. In run 098, enable from
  `4050/0014` moved the shaft 4.4 degrees at word 7 (S57). Run 086 measured
  a roughly 534 ms halt from 30 rpm. Runs 078–084 observed much shorter
  quick stops within the camera's resolution.
- The [later campaign](../../bench/20261210-attended/README.md) supersedes
  part of the [57 report](../../reports/prompt_57.md#remaining). From
  `0037/0000`, experimental `0006` yielded `0031/0010` on both drives
  (018–025, 133–142). Run 698 used `0000` and got `0050`. After a mode 3
  halt, `0006` left a running indication at `C031/0015` (S58, 9 December
  run 088). On the other drive `0000` yielded `8050/0011` (041–042).
- [17 December](../../bench/20261217-pair/README.md#trial) recorded both
  group quick-stop results and released, stationary readbacks (1051–1052).
  Use the result as final-state evidence. It does not measure braking time.

## Work

1. Compare [drive actions](../../drive_actions.md) and [stops](../../stop_actions.md)
   with those traces. Test refusal on a stale or mismatched state, wrong
   mode, nonzero velocity and unresolved write. Exercise stop priority
   during a busy transfer, with separate evidence for each interrupted action.
2. Resolve the standalone `605D:00` read under [I04](../../backlog.md). Use one reviewed typed
   upload if supported, with sign, width, abort and timeout tests. Never set
   a stop option from the EDS default. Report a source or review blocker.
3. Use an isolated free shaft, camera or encoder and independent cutoff.
   Record `6041/2100`, `6061`, both targets, `6064/606C` and faults before
   each action and through words 6, 7 and 15. Check released mode changes
   with readback. Where still missing, observe one bounded release from
   healthy `8033/0001` after cancelling enable and from mode 3 enabled idle.
   Use only the reviewed experiment for each state. Never enable to release.
4. For a missing stop case only, use a low-speed run with travel and time
   limits. Record request, reply, standstill, distance and any retained target.
   Check holding torque only with a suitable fixture. End released, stationary
   and in the recorded mode. On uncertainty inhibit motion and report it.

## Exit

Run `enable_action`, `release_action`, `stop_action` and `probe_motion_actions`.
For each starting state record the measured transition, observed refusal or
specific missing evidence. Preserve S57 displacement and S58 uncertainty in
the guides. Keep unproved transitions closed. Never equate NMT Stop or local
cancellation with a motor stop.
