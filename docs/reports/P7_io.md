# P7 review of P6 inputs, outputs, homing and tuning

[P6](../prompts/driver/P6_homing_io.md) owns 51 indexes, 73 entries and
22 manual keys. The table covers 69 implemented reads and four exclusions.
Ten settings have checked writers. Seven homing keys have conditional
workflows. These are separate facets of the [ledger](../reference/lichuan_objects.json).
The other manual keys identify observations, setting semantics or unresolved
physical effects. None of these rows establishes hardware qualification.

I compared the [EDS](../reference/vendor/LC_StepDriverCAN_V1.1.eds) sections
named below with [EN86](../reference/vendor/86C_CANopen_user_manual_en.pdf)
and [ZH86](../reference/vendor/86C_CANopen_user_manual_zh.pdf), §§1.3, 2.2, 3.4
and 3.6, counting the cover. Hex ranges include both ends. Bare indices mean
subindex 00. Counts are RO and excluded from PDO mapping. The other entries
carry the EDS mapping flag, which alone cannot establish a usable route.

## Reads and exclusions

The [console](../../examples/common/ProbeConsole.cpp) names the user routes.
[ProbeApp](../../examples/common/ProbeApp.cpp) checks the entire ordinary plan
against DEC-1 before admission. Only the monitor block below passes that
policy. Other groups need reviewed acquisition, as in the
[S2 routes](../../examples/s2_bench/BenchRoute.cpp). Group reads use
`prepareDriverRead`, `nextDriver` and `advanceDriver` with the checked getter
below. The console can serialize raw fields independently of the getter.

Run numbers refer to the [16 December archive](../bench/20261216-targets/runs.zip),
node 2 on the [OPTAK ESP32-S2 and TJA1051 fixture](../bench/20261216-targets/README.md)
at 1 Mbit/s, CL86-C model 0400, firmware 0200, hardware 0C, software 20.
I matched all 69 nonreserved keys against successful uploads in runs
840–842 plus 852 and again in 939 plus 941–943. Widths and values agreed.
The separate P2 feedback at 6064 changed from 1000 to zero after restart.

| Keys and source | Consumer and checked host behavior | Recorded replies and limits |
| --- | --- | --- |
| `0x2101:00`, `0x2102:00`, `0x60FD:00` (pp. 17–18) | `read state monitors` and `read state inputs` use `prepareState`, `nextRead`, `advanceRead`, `getStateBlock`. [reads](../../test/reads_test.cpp) retains both full U16 monitors and a separate U32 input word, including unknown bits. | 842/943 returned zeros. For `digital_input_observation` and `digital_output_observation`, 2101 bits 0–6 and 2102 bits 0–2 report logical levels. Treat both as RO despite EDS RW. RO 60FD has no verified bit correspondence. |
| `0x2400:00–08` (pp. 8, 18–19) | `io read inputs`, `getIo`. [io_settings](../../test/io_settings_test.cpp) checks ordered U16 uploads, raw polarity, individual bits and unknown function codes. | 840/941 returned count 16, polarity 0 and functions 1, 2, 3, 0, 0, 0, 0. The assignment differs from EDS zeros. |
| `0x2400:09–0B`, `0x2400:10` | EDS rsvd1–4. Excluded from all typed groups and from the 23 fields asserted by `io_settings`. | No transfer claimed. Manual filter at 0A and polarity at 0B conflict with those reservations. |
| `0x2400:0C–0F`, `0x2401–2407`, `0x60FE:00–02` (pp. 8, 17–19) | `io read outputs`, `io read filters`, `io read command` and `getIo`. `io_settings` checks all U16 words and separate U32 value and mask while wiring and mapping stay unknown. `reads` checks strict count failure and explicit `CountWidths::MEASURED_U16`. | 840/941 returned 0, 1, 0, 0 for output configuration and 2, 1, 0, 0, 0, 0, 0 for filters. The two-byte zero count at 60FE preceded two four-byte zeros, also visible on [node 1](../bench/20261104T1851Z-io-node1-608/rx.txt) and [node 2](../bench/20261104T1851Z-io-node2-609/rx.txt) in November. |
| `0x2202:00`, `0x607D:00–02` (pp. 16–18) | `driver read soft-limits`, `getDriver`. [driver_settings](../../test/driver_settings_test.cpp) retains selector 10, unknown count and reversed signed extremes. | 842/943 returned U16 selector 0, count zero, I32 minimum and maximum at full range. The EDS default 10 has no documented meaning. |
| `0x607C:00`, `0x6098:00`, `0x6099:00–02`, `0x609A:00` (pp. 13–17) | `home read`, `getDriver`. `driver_settings` checks signed offset, raw method, both count widths and out-of-range speeds and ramp time. | 842/943 returned I32 zero, method 24, count zero, U32 search/creep 120/60 rpm and U32 100 ms. Counts at 607D, 6099 and 60FE were two bytes against U8 default 2. All children remained readable. |
| `0x2500–2501`, `0x2502–2507`, `0x2508–250D`, `0x250E–2519`, `0x251A–2520` (pp. 19–20, last group EDS only) | [owner_preview](../../examples/owner_preview/main.cpp) calls `prepareControlRead/getControl`. The console names are `control read` and `tuning GROUP read` for `current-holding`, `filter-position`, `loop-gains` and `eds-gains`. [tuning](../../test/tuning_test.cpp) checks `prepareControlRead` / `getControl` and `prepareTuningRead` / `getTuning` across 33 U16 uploads, member values and wrong widths. | 852/939 returned 2 and 4000. 841/942 cover the other 31 words, including 8400 at 2502, ratios 100/40/100/40 and time 200. |

## Settings and physical effects

[settings_owner](../../test/settings_owner_test.cpp) tests the state guards for
DI edits, loop selection and the soft-limit selector. Running, alarm and
unknown upper monitor bits block those edits. The S2 loop trial also
requires release.

- **`input_polarity`, `input_function_assignment`.** `io set` uses
  `ProbeSettings::requestIo` and `prepareIoSettings`. [settings_write](../../test/settings_write_test.cpp)
  checks changed U16 words at 2400:01–08 in order, acknowledgements,
  nine uploads and `getIo` at the new generation. [input_settings](../../test/input_settings_test.cpp)
  checks `prepareInputEdit`, `nextInputRestore` and `checkInputSettings`,
  including reserved bits and stale evidence. [2 December](../bench/20261202-prompt-audit/records.zip)
  trials 7781–7787 changed DI3 polarity on both nodes and function 0 → 7 → 0
  on node 1 DI3–6 and node 2 DI3 (`2400:05–08` and `:05` respectively).
  These trials preserved `:02–04` (DI0–2). No write to those fields is claimed.
  DI3 inversion gave 2101=8 while 60FD
  stayed zero. I compared all 38 original and final replies per node in
  7771/7772 and 7851/7852. P6 O2 still needs an isolated single-bit test
  of DI1, DI2 and DI0 with all assignments preserved. Keep
  [DriveIo::assign](../../examples/common/DriveIo.cpp) protective refusals.
- **`electrical_input_output_contract`.** Verify actual DICOM and active
  levels against p. 7 before testing switch edges. `io stop-input` uses
  `prepareStopInput`. [stop_input](../../test/stop_input_test.cpp) checks
  codes 5 and 6 and refusal to repurpose protected inputs. `settings_write`
  verifies polarity before assignment and rejects a stale level join.
  [motion_limits](../../test/motion_limits_test.cpp) checks both signs,
  held limits and target-specific `awayStartQualified`. P6 needs independent
  travel and broken-wire observations, stop response, latch and recovery
  for each function. Trials 7841/7842 refused B4 before CAN work.
- **`input_filter`, `output_polarity`, `output_function_assignment`,
  `user_output_command_and_mask`, `brake_output_wiring`.** No typed
  writes. [probe_settings_app](../../test/probe_settings_app_test.cpp)
  verifies zero transfers for `io do` and `io 60fe`. EN86 p. 18 assigns
  2400:0E to Y2, ZH86 p. 19 and EDS to Y1. Only two polarity bits are
  described and functions 2/3 conflict with p. 8. The [operating manual](../reference/vendor/CL86C_OL86C_operating_manual_zh.pdf)
  pp. 6–7 has 57C headers, conflicting PA_01E/PA_02E and an unverified
  paired-bit proposal at 16–18. P6 needs the firmware map, isolated output
  measurements relative to DOCOM, command/mask order and clearing behavior,
  and independent filter timing and bounds. Do not try both layouts.
- **`drive_loop_mode`, `encoder_resolution`.** `control set` uses
  `prepareControlSettings`. `tuning` checks a single 2500 download followed
  by 2500 and unchanged 2501, failed publication on mismatch and uncertain
  cancellation. [56419](../bench/20261116-hil/packed/S0102-n2-loop1.tar.xz)
  showed 2 → 1 without save on node 2. [56428](../bench/20261116-hil/packed/S0105-n2-loop2b.tar.xz)
  read 2 after restart, both with 2501=4000. Measure actual transition time
  and encoder units before treating this as feedback or allowing encoder edits.
- **`current_settings`, `tuning_settings`.** EDS RW permits no inference
  of safe values. No setters for 2502–2520. P6 needs manufacturer limits,
  motor ratings, percentage base, timing event and phase measurements.
  The p. 19 mA interpretation gives 8.4 A against p. 3's 8 A figure.
  Neither is measured current. Verify scaling and stability before gain edits.
- **`software_limit_enable`.** `driver limits` uses `prepareSoftLimitSettings`.
  [settings_owner](../../test/settings_owner_test.cpp) rejects arming after
  home without transmission. `probe_settings_app` asserts one 2202 write,
  four reads and unchanged 607D bounds via `getDriver`. [604](../bench/20261104T1850Z-settings2202-node1-604/rx.txt)
  / [605](../bench/20261104T1850Z-settings2202-node1-605/rx.txt) and
  [606](../bench/20261104T1850Z-settings2202-node2-606/rx.txt) /
  [607](../bench/20261104T1850Z-settings2202-node2-607/rx.txt) read back
  0 → 1 → 0 on nodes 1 and 2. P6 must test both orders end to end.
  `checkMotionLimits` requires disabled limits for home. The synthetic
  `BOUND` case needs a qualified actual reference by write start. Test
  equality and a later sample, then establish a viable order, coordinate
  frame and reversible window before bound writes or enforcement trials.

## Homing workflow

`homing_parameters` uses [ProbeMotion::requestHome](../../examples/common/ProbeMotion.cpp)
and `prepareHome` with measured evidence, mode 6 and acknowledged 000F.
[homing](../../test/homing_test.cpp) exercises `nextHome` and `advanceHome`
through five downloads in order, 6098, 6099:01, 6099:02, 609A and 607C,
checking their bytes including a separate −1,000,000 offset case. The four
positive method bytes agree across the U8 and I8 declarations. Section 3.4.3
(pp. 14–15) lists only the first four fields. The driver places the offset
from §3.4.1 fifth. The manuals do not specify that order.

| Manual key | Documented approach and final switch evidence | Refused input in 7771/7772 |
| --- | --- | --- |
| `homing_negative_limit_17` | Negative, back off, reacquire negative limit | DI2 |
| `homing_positive_limit_18` | Positive, back off, reacquire positive limit | DI1 |
| `homing_positive_origin_24` | Positive, back off, reacquire origin | DI0 |
| `homing_negative_origin_29` | Negative, then leave origin in positive travel | DI0 |

For `homing_trigger_and_interrupt`, `beginHomeTrigger` retires coordinates
before 001F. [homing_owner](../../test/homing_owner_test.cpp) checks queued
withdrawal without a trigger and retains interruption separately from stop.
[homing_action](../../test/homing_action_test.cpp) checks mode 6 HALT
as one falling edge to 000F, seven uploads and no observed stop while moving.
For `homing_status`, `homing` rejects stale high bit 8 or missing activity.
It requires the final switch state, 2100 homed and stationary feedback.
`stationaryStatus` distinguishes EN86 bit 10 set from ZH86 bit 14 clear
(p. 15). Method 29 must previously see an active origin. In
`observationPolicy`, a switch that stays inactive through running and
homed reports leaves completion unobserved and a stop required. Synthetic
switch levels cannot establish the travel or back-off trajectory.
`getHomeReference` separately rejects missing qualification or invalidation.

The two trials checked inputs only. The S2 `startHome` route supplies closed
evidence. P6 needs a first-observation route with independent travel bounds
and cutoff, evidence that setup preserves coordinates, switch and direction
measurements for each method, interruption, offset effect and a verified
return to position mode. See [Q11 and Q14](../device_conflicts.md).
