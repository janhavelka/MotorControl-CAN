# P6 Homing, limits, digital I/O and tuning

Use the [driver index](README.md) and [common rules](../COMMON.md).
Take the device checks from [v2](../archive/v2/README.md) 47, 54, 71 and
77, reusing 20–22, 36 and 62. Establish which signals, coordinates and settings
the driver can use. Machine wiring policy and watchdog design stay separate.

Execute only this package. Follow the [session instructions](README.md#running-one-package)
and update [its progress row](PROGRESS.md) with the results.

## Evidence

- Reopen the 86C English and Chinese manuals, PDF pp. 7–8, 13–20, and EDS
  `2101/2102`, `2202`, `2400–2407`, `2500–2520`, `607C/607D`, `6098–609A`
  and `60FE`. The output addresses disagree, DO codes 2 and 3 conflict
  and the filter times lack a conversion. The EDS default for `2202` is
  10 while p. 18 describes 0 and 1. See [Q05–Q10 and Q21](../../device_conflicts.md).
- [2 December](../../bench/20261202-prompt-audit/README.md) covered the
  input baseline, reversible edits and host guards on both drives. The 38
  original values per node matched after restoration. Five B4 cases ran in
  native tests. Physical B4 preflight refused before CAN work because the
  fixture lacked a qualified travel witness.
- [16 December](../../bench/20261216-targets/README.md#cold-readback-after-reseating-the-connector)
  comparisons 840–842 against 941–943 retained node 2 I/O, tuning and limit
  observations. `60FE:00` returned two bytes despite the one-byte declaration.
  Settings readback alone cannot establish electrical behavior.

## Work

1. Follow [77 O1–O4](../../reports/prompt_77.md#deferred-to-owner-return).
   After a cold baseline record identity, DICOM, wiring, active levels and
   assignments. On an isolated stationary fixture with a cutoff, exercise
   the reviewed reversible polarity test one input at a time. Compare
   `2101`, raw `60FD`, `2100`, `6041`, `603F` and EMCY. Restore each edit.
2. With real origin and travel switches, independent displacement measurement
   and hard travel bounds, check each level, broken wire and direction first.
   Observe slow toward, away and mid-run limit reactions. Qualify B4 only
   for the measured travel relation. Never bypass a limit to start a trial.
3. Use [homing](../../homing.md) methods 17, 18, 24 and 29 only with their
   required inputs. Record search direction, reversal, edge, interruption,
   completion and `607C` effect. Invalidate an interrupted home. Test
   `2202=1` against a bounded `607D` window only after proving the coordinate
   frame. Keep host admission separate from drive enforcement.
4. On an independently protected fixture, test [DI functions 5 and 6](../../reports/prompt_62.md)
   separately for physical stop response, latch and recovery. For [DO](../../io_settings.md)
   in the earlier output trial labelled P4, verify the disputed `2400:0E` mapping with isolated loads and meters
   on all outputs against DOCOM before using `60FE`. Never assume a safety
   function from a label. Leave filters and [tuning](../../tuning.md) gated
   without applicable bounds, motor ratings and suitable measurement tools.

## Exit

Run `input_settings`, `motion_limits`, `homing_owner`, `stop_input`,
`io_settings` and `tuning`. Record each method, input and setting as measured,
unsupported or blocked by named evidence or hardware. Explicitly restore
and compare all touched settings without saving. Verify release, standstill,
faults and reference validity. Keep any uncertain axis inhibited.
