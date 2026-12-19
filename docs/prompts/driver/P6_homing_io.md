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
  and `60FD–60FE`. Pages 13–15 describe homing start and interruption on
  rising and falling controlword bit 4 edges respectively. The manuals
  report completion on statusword bit 8. Do not substitute
  [DSP 402 bit 12](AUDIT.md#15-p6-lacks-a-way-to-observe-the-first-physical-home).
  Page 18 describes `2202` codes 0 and 1, with 1 effective
  after homing, but gives no write order. The EDS default is 10.
  See [Q05–Q10, Q14 and Q21](../../device_conflicts.md).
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
   polarity bit from a fresh baseline. Require an attended, isolated stationary
   fixture, cutoff, open terminals and an available power cycle. Check DI1,
   DI2 and DI0 in turn. Compare `2101`, raw `60FD`, `2100`, `6041`, `603F`
   and EMCY. Restore and verify the full baseline before the next edit.
   Stop on uncertain restoration.
2. With real origin and travel switches, independent displacement measurement
   and hard travel bounds, check each level, broken wire and direction first.
   Observe slow toward, away, held-switch and mid-run limit reactions.
   Qualify B4 only for the measured host travel relation. Never bypass a
   limit to start a trial. On an independently protected fixture, test
   [DI functions 5 and 6](../../reports/prompt_62.md) separately for
   physical stop response, latch and recovery. A label gives no safety rating.
3. For each [homing method](../../homing.md#remaining-specimen-evidence)
   (17, 18, 24, 29), provide a reviewed first observation procedure with
   the required switches, independent travel and time bounds, cutoff and
   interruption plan, or name the exact blocker. The S2 [`startHome` route](../../../examples/s2_bench/BenchRoute.cpp)
   supplies closed evidence. Even the separate mode 6 enable experiment
   requires `homingEnableQualified`. Show how the observation can run
   without assuming prior success at either gate. Never mark a first trial
   measured in advance. Keep ordinary homing closed until the method, parameters,
   inputs and prior acknowledged `000F` meet its prerequisites.
   Record direction, reversal, switch edges, interruption, settlement,
   completion and `607C` effect. Invalidate interrupted homes and qualify
   the reference independently. Then demonstrate each qualified case through
   caller-supplied `HomeEvidence`, `inputs.home` and `requestHome`.
4. Test both [soft-limit orders](AUDIT.md#16-the-present-guards-block-both-simple-soft-limit-orders)
   on the host. After home, `prepareSoftLimitSettings` refuses arming while
   `2100` bit 1 is set. After arming, `checkMotionLimits` requires
   `KNOWN_DISABLED` for homing. Assert no download for each refused step
   and account for any earlier write. `BOUND` needs a qualified `ACTUAL`
   reference observed by the start of the selector write. That write
   preserves `607D`. Keep enforcement blocked until evidence establishes
   the coordinate frame and offset, a reversible bounded window and a
   valid sequence for homing, arming and reference invalidation. Only
   then test `2202=1` with independent protection. B4 cannot prove enforcement.
5. Reuse the [output and filter decisions](../../io_settings.md#per-field-decisions-for-do-filters-and-output-commands).
   English p. 18 assigns `2400:0E` to Y2. Chinese p. 19 and the EDS
   assign it to Y1. For the earlier output trial labelled P4, check the
   mapping with isolated loads and meters on all outputs against DOCOM
   before using `60FE`. Never try both layouts.
   Keep output writes gated pending applicable evidence for addressing,
   polarity, conflicting functions 2 and 3 and `60FE` command and mask
   effects. Verify `io do` and `io 60fe` refuse before transmission.
   Filter timing lacks a conversion. Only loop selection has a typed
   write in `2500–2520`. Keep other [tuning](../../tuning.md) and filter
   writes gated pending applicable bounds, motor ratings and measurements.

## Exit

Run `input_settings`, `motion_limits`, `homing_owner`, `stop_input`,
`io_settings`, `tuning`, `homing`, `homing_action`, `settings_write`,
`settings_owner` and `probe_settings_app`. Reconcile each
[P7 assignment](P7_coverage.md) with its evidence or blocker in the P6 report.
Record each method, input and setting as measured, unsupported or blocked
by named evidence or hardware. Explicitly restore and compare all touched
settings without saving. Verify release, standstill, faults and reference
validity. Keep any uncertain axis inhibited.
