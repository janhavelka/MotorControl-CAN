# P6 Homing, limits, digital I/O and tuning

Use the [driver index](README.md) and [common rules](../COMMON.md).
Take the device checks from [v2](../archive/v2/README.md) 47, 54, 71 and
77, reusing 20–22, 36 and 62. Establish which signals, coordinates and settings
the driver can use. Machine wiring policy and watchdog design stay separate.

## Execution stages

This package owns the device evidence and final acceptance. Its software
work has five separately selectable prompts in the [host queue](../software_completion/README.md).

| Stage | Responsibility | Parent work |
| --- | --- | --- |
| [P6a](../software_completion/P6a_inputs.md) | Input assignments, single-bit experiments and restoration | 1 and input evidence for 2 |
| [P6b](../software_completion/P6b_limits.md) | Held limits, post-recovery admission and both soft-limit orders | 2 and 4 |
| [P6c](../software_completion/P6c_homing.md) | First observation, interruption and reference validity | 3 |
| [P6d](../software_completion/P6d_outputs.md) | Read coverage and write restrictions for outputs, filters and tuning | 5 |
| [P6e](../software_completion/P6e_review.md) | Independent review of the integrated results and P7 inventory | Host checks in Exit |

When assigned a stage, run only that file. When assigned P6 itself, follow
the [session instructions](README.md#running-one-package), inspect the
[stage results](../software_completion/PROGRESS.md) and `docs/reports/P6.md`,
and reconcile the requirements below. Reuse valid checks for unchanged
inputs. Finish missing host work in stage order, recording each result
once in its section. Keep one queue per checkout. A separate attended
session owns all physical steps under the [bench rules](../COMMON.md#current-bench-rules).
Update the [P6 progress row](PROGRESS.md) with the evidence and exact
remaining blockers. Five host passes alone cannot close P6.

## Evidence

- Reopen the 86C English and Chinese manuals, PDF pp. 3, 7–8, 13–20, and EDS
  `2101/2102`, `2202`, `2400–2407`, `2500–2520`, `607C/607D`, `6098–609A`
  and `60FD–60FE`. Pages 13–15 describe homing start and interruption on
  rising and falling controlword bit 4 edges respectively. The manuals
  report completion on statusword bit 8. Do not substitute
  bit 12 from [DSP 402 §13.1.3](https://www.mirari.fr/oBnN?_language=en&_template=tdflunket#page=88).
  Page 18 describes `2202` codes 0 and 1, with 1 effective
  after homing, but gives no write order. The EDS default is 10.
  See [Q04–Q11, Q14 and Q19–Q21](../../device_conflicts.md).
- [2 December](../../bench/20261202-prompt-audit/README.md) covered the
  input baseline, reversible edits and host guards on both drives. The 38
  original values per node matched after restoration. Five B4 cases ran in
  native tests. Physical B4 preflight refused before CAN work because the
  fixture lacked a qualified travel witness. All four homing input checks
  refused before motion.
- [16 December](../../bench/20261216-targets/README.md#cold-readback-after-reseating-the-connector)
  comparisons 840–842 against 941–943 retained node 2 I/O, tuning and limit
  observations. `60FE:00` returned two bytes despite the one-byte declaration.
  Runs 842 and 943 returned the full signed 32-bit range at `607D:01/02`.
  Settings readback alone cannot establish electrical behavior.

## Work

1. Follow [77 O1–O4](../../reports/prompt_77.md#deferred-to-owner-return).
   After a cold baseline record identity, DICOM, wiring, active levels and
   assignments. `prepareInputEdit` restricts edits to DI3–DI6 and polarity
   changes to undefined inputs. [`DriveIo::assign`](../../../examples/common/DriveIo.cpp)
   refuses polarity reversal of an existing motion input. Preserve that guard.
   For O2, review [`ProbeSettings::requestIo`](../../../examples/common/ProbeSettings.cpp)
   and [`prepareIoSettings`](../../../src/profiles/lichuan_c/Settings.cpp).
   Provide a bounded trial or record the blocker. Verify on the host that
   the full candidate keeps every assignment and changes only the selected
   polarity bit from a fresh baseline. A candidate that repairs an
   undocumented assignment is outside O2. Require an attended, isolated stationary
   fixture, cutoff, open terminals and an available power cycle. Check DI1,
   DI2 and DI0 in turn. Compare `2101`, raw `60FD`, `2100`, `6041`, `603F`
   and EMCY. Restore and verify the full baseline before the next edit.
   Stop on uncertain restoration.
2. With real origin and travel switches, independent displacement measurement
   and hard travel bounds, check each level, broken wire and direction first.
   Test refusal before download for starts toward a held limit and
   unqualified starts away. With the guard on, [`checkMotionLimits`](../../../src/profiles/lichuan_c/MotionLimits.cpp)
   needs a measured sign and `awayStartQualified` for the same target
   before retreat. A move needs a qualified actual displacement witness.
   Velocity uses the sign of the effective native rate. Specify how
   to observe the first retreat independently
   or name the blocker. Check slow approaches, mid-run assertion and
   release in both directions for moves and velocity where admitted.
   Qualify B4 only for the measured host travel relation. Never bypass a
   limit to start a trial. On an independently protected fixture, test
   [DI functions 5 and 6](../../reports/prompt_62.md) separately for
   physical stop response, latch and recovery. A label gives no safety rating.
3. For each [homing method](../../homing.md#remaining-specimen-evidence)
   (17, 18, 24, 29), provide a reviewed first observation procedure with
   the required switches, independent travel and time bounds, cutoff and
   interruption plan, or name the exact blocker. The S2 [`startHome` route](../../../examples/s2_bench/BenchRoute.cpp)
   supplies closed evidence, omits the limit policy and cancels unexpected
   admission before service. It tests refusal. The separate mode 6 enable experiment
   requires `homingEnableQualified`. Show how the observation can run
   without assuming prior success at either gate. Never mark a first trial
   measured in advance. Keep ordinary homing closed until the method, parameters,
   inputs and prior acknowledged `000F` meet its prerequisites.
   Check Q14 before using the ordinary sequence. All five setup writes,
   including `607C`, must preserve command coordinates until the trigger.
   Record direction against raw `2200`, reversal, switch edges, interruption,
   settlement, completion and offset effect. Invalidate interrupted homes.
   Qualify the reference independently and recheck it on return to position
   mode. Establish that return path or report the Q11 blocker. Never assume
   mode changes while enabled. Demonstrate each qualified case through
   caller-supplied `HomeEvidence`, `inputs.home` and `requestHome`.
4. Test both soft-limit orders on the host. After home,
   [prepareSoftLimitSettings](../../../src/profiles/lichuan_c/Settings.cpp)
   refuses arming while `2100` bit 1 is set. After arming,
   [checkMotionLimits](../../../src/profiles/lichuan_c/MotionLimits.cpp) requires
   `KNOWN_DISABLED` for homing. Assert no download for each refused step
   and account for any earlier write. `BOUND` needs a qualified `ACTUAL`
   reference observed by the start of the selector write. With all other
   conditions met, test equality at that boundary and `UNKNOWN` for a
   later observation. That write preserves `607D`. Compare the home-relative
   limits in [DSP 402 §12.3.3](https://www.mirari.fr/oBnN?_language=en&_template=tdflunket#page=80).
   Keep enforcement blocked until evidence establishes the coordinate
   frame and offset on this drive, a reversible bounded window and a
   valid sequence for homing, arming and reference invalidation. Only
   then test `2202=1` with independent protection. B4 cannot prove enforcement.
5. Reuse the [output and filter decisions](../../io_settings.md#per-field-decisions-for-do-filters-and-output-commands).
   English p. 18 assigns `2400:0E` to Y2 and Chinese p. 19 to Y1.
   The EDS calls it `Obj.Do1`. The [packet 13 proposal labelled P4](../../reports/handoff_19_33/packet_13.md#the-planned-trials)
   has no live write route. Establish the firmware map first. Compare
   existing settings, `2102` and measurements against DOCOM on all outputs
   with isolated loads. Record what remains ambiguous. Never try both layouts.
   Keep output writes gated pending applicable evidence for addressing,
   polarity, conflicting functions 2 and 3 and `60FE` command and mask
   effects. Verify `io do` and `io 60fe` refuse before transmission.
   Recheck [the operating manual](../../reference/vendor/CL86C_OL86C_operating_manual_zh.pdf)
   pp. 6–7 against the 57C headers and the paired-bit proposal. Keep
   [the current conflict](../../reports/P7_io.md) between pp. 3 and 19
   unresolved. Filter timing lacks a conversion. Only loop selection has a typed
   write in `2500–2520`. Keep other [tuning](../../tuning.md) and filter
   writes gated pending applicable bounds, motor ratings and measurements.

## Exit

Run `input_settings`, `motion_limits`, `homing_owner`, `stop_input`,
`io_settings`, `tuning`, `homing`, `homing_action`, `settings_write`,
`settings_owner`, `probe_settings_app`, `move_absolute`, `velocity`
and `bench_route`. Reconcile each
[P7 assignment](../../reports/P7.md#inventory-at-30b976e4) with its evidence or blocker in the P6 report.
Record each method, input and setting as measured, unsupported or blocked
by named evidence or hardware. Explicitly restore and compare all touched
settings without saving. Verify release, standstill, faults and reference
validity. Keep any uncertain axis inhibited.
