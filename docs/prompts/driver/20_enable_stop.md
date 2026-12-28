# 20 P1 Enable, release, mode selection and stops

Use the [driver index](README.md) and [common rules](../COMMON.md).
Take the remaining [v2](../archive/v2/README.md) checks from 31, 47 and 57,
reusing 30, 35 and 72. Establish which starting states a caller can use on
the tested CL86-C. Keep machine interlocks and recovery policy in the caller.

Case specification for [30](30_hil.md). Follow the
[session rules](README.md#running-one-package) and [progress](PROGRESS.md).
[Host 27](27_drive_host.md) owns all software, examples, source
checks and offline tests below, including the host checks in Exit.
[29](29_campaign_host.md) delivers the rehearsed procedures. Reuse
verified results for unchanged paths. Run only the admitted observations
under the [bench rules](../COMMON.md#current-bench-rules) during 30.

Preserve the [P1 host pass](../../reports/P1.md) and open measurements.

## Evidence

- Reopen the 86C English and Chinese manuals, PDF pp. 11–13 and 16–18,
  and EDS `2100`, `6040`, `6041`, `605D`, `6060` and `6061`. Both manuals
  show decimal 6, 7 and 15 for enable and 15 → 11 for quick stop. The Chinese
  manual also shows 15 → 271 for halt. [DSP 402 §10.3.6](https://www.mirari.fr/oBnN?_language=en&_template=tdflunket#page=54)
  defines halt option 1 as deceleration on the slow-down ramp. The EDS
  default `605D=1` alone cannot establish that response on this drive.
  See [Q02, Q10–Q12 and Q20](../../device_conflicts.md).
- [9 December](../../bench/20261209-attended/README.md) runs 036 and 039
  observed release to `8031/0011` on both drives. In 098, enabling from
  `4050/0014` moved the shaft on camera at word 7, before a new target
  (S57). `6064` rose from 351630 to 351640. Run 086 measured
  a roughly 534 ms halt from 30 rpm. Runs 078–084 observed much shorter
  quick stops within the camera's resolution. In the [raw records](../../bench/20261209-attended/runs.zip)
  078 ended uncertain after two observations. Run 079 acknowledged standstill
  separately. Only 082 and 084 confirmed these stops with three observations.
- The [later campaign](../../bench/20261210-attended/README.md) supersedes
  part of the [57 report](../../reports/prompt_57.md#remaining). From
  `0037/0000`, experimental `0006` yielded `0031/0010` on both drives
  (018–025, 133–142). Run 698 used `0000` and got `0050`. After a mode 3
  halt, experimental `0006` raised the running bit at `C031/0015` despite
  `606C=0` (S58, 9 December run 088). Keep that outcome uncertain.
  The other drive's `0000` yielded `8050/0011` (041–042). Run 819 verified
  reporting of the start, word 7 and final positions from `8031`.
- [17 December](../../bench/20261217-pair/README.md#trial) recorded both
  group quick-stop results and released, stationary readbacks (1051–1052).
  Use the result as final-state evidence. It does not measure braking time.

## Work

Host 27 covers items 1–2. Prepare all mixed items offline.
Take only the observations in items 3–4. Retain the Q20 restrictions
on item 2 and require separate evidence for any one-use read.
Use campaign groups `P1-enable`, `P1-release`, `P1-stop`.

1. Compare [drive actions](../../drive_actions.md) and [stops](../../stop_actions.md)
   with those traces. Test each action by mode, loop and starting report.
   - Refuse enable on stale state, wrong binding or mode, nonzero velocity
     or an earlier velocity run still requiring a checked stop. For a new
     enable write require fresh identity and matching product. Check that
     a firmware-only difference sets `firmwareUnqualified`. Exercise the
     separate `alreadyEnabled` case with measured evidence, a matching
     fresh enabled report and the latest acknowledged `000F`. It needs
     no new identity read and sends no enable word.
     Check `6060` requests against `6061`. A displayed code alone cannot
     qualify an undocumented mode.
   - For `2100` released with `6041` low bits 000 or 001, verify
     `ALREADY_RELEASED` sends no release word and preserves speed and
     fault flags. Prerequisite reads may have run. This answer gives no
     standstill guarantee. Check refusal outside the reviewed release rows
     with experiments off.
   - Test halt and quick stop while moving. For direct mode 3 admission
     require a fresh enabled, running report without alarm or release after
     the latest acknowledged `000F`. Test stop priority on a busy channel
     and after a lost write reply. Preserve the interrupted action's
     uncertainty separately from the stop result. A lost reply cannot
     waive the stop prerequisites. Require explicit policy for a best-effort
     quick stop. Never enable to stop.
2. Resolve [I04](../../backlog.md) for `605D:00` with a standalone typed
   upload and checked signed 16-bit getter, or identify the evidence
   blocker. Test sign, wrong width, abort, timeout and unchanged output on
   failure. Keep [Q20](../../device_conflicts.md) read effects explicit.
   A single approved read grants no polling or write permission.
3. Use an isolated free shaft, camera or encoder and independent cutoff.
   Capture each action's own `6041/2100`, `6061`, `6064/606C` and fault
   evidence. During enable keep the single prerequisite uploads of `607A`
   and `60FF` and the observations through words 6, 7 and 15. Never poll
   targets or delay a stop for another read. Check released mode changes
   with readback.

   For [the missing mode 1 case](../../reports/prompt_57.md#remaining),
   require cancellation after acknowledged `0007`, a definitely unsent
   `000F`, a fresh complete cycle at `8033/0001` and zero `606C` and errors.
   Follow `wordSevenGuard()` to its terminal state. Retain the single
   experimental `0000` result or refusal separately. Never issue a second
   release for this trial. The measured mode 3 open-loop row and the
   [enable fault in 212](../../bench/20261210-attended/README.md) cannot qualify it.
   Check mode 3 enabled idle separately under its own reviewed experiment.
   Never enable to release.
4. For a missing stop case only, use a low-speed run with travel and time
   limits. Record request, reply, standstill, distance and any retained target.
   Check holding torque after quick stop and after a [P3 restart](22_configuration.md)
   only with a suitable fixture. Standstill alone gives no torque measurement.
   End released, stationary and in the recorded mode. On uncertainty inhibit
   motion and report it.

## Exit

Before freeze, run `enable_action`, `release_action`, `stop_action`, `probe_motion_actions`,
`mode_select`, `drive_state`, `motion_console` and `reads`.
Reconcile the [P7 assignments](../../reports/P7.md#inventory-at-30b976e4) in the P1 report. For each
starting state record the measured transition, refusal or missing evidence.
Keep the S57 warning about displacement before a new target and S58
uncertainty in the guides. Keep unproved transitions closed. Never equate
NMT Stop or local cancellation with a motor stop.
