# MotorControl-CAN audit findings

Reviewed 26 December 2026 against [7dd59092](https://github.com/janhavelka/MotorControl-CAN/commit/7dd590923eb4dbcec178229db965bab4fa8fa60c).
The [individual review](audit/2026-12-26_finding_review.md) gives a verdict
and evidence for each ID. The [optional profile audits](audit/2026-12-26_optional_reviews.md)
concern future integration plans.
Use this file for current findings and the [driver progress table](prompts/driver/PROGRESS.md)
for execution order. P1, P2 and [P3 configuration](reports/P3.md) passed their host
checks. Physical measurements remain open for all three.

- [Reproduced host defect](#s03-equal-wrapped-orientation)
- [Drive evidence and unresolved behavior](#documentary-and-firmware-questions)
- [Application, tooling and board limits](#application-and-bench-work)
- [Completed changes and bounded results](#completed-and-scoped-results)
- [Historical audit decisions](audit/2026-11-15_auditor_disposition.md)

Each original backlog ID appears once below. Related IDs share a row when
the same evidence would settle them. The [previous backlog](https://github.com/janhavelka/MotorControl-CAN/blob/bc831987d20017455f4e78d664fb5f1b3cb282f2/docs/backlog.md)
retains the request history, intermediate hypotheses and older test instructions.
The November review uses hyphenated IDs such as `D-01`. They are separate from
the backlog IDs in this file.

## S03 Equal wrapped orientation

**Medium · Reproduced at `7dd59092` on 26 December.** A fresh C++17 host
probe repeated all 24 positive-reference cases below. Six shifted by one increment, six were
refused and twelve preserved the reference. The defect requires a binary32
target, an unrepresentable reference and enough tolerance to admit rounding.
It violates the zero-displacement rule in the public preparation API. The
probe exercised no installed drive profile or hardware.

Asking for the current orientation can prepare a
BINARY32 endpoint one increment away. The probe submitted no command and
measured no shaft travel. This case is distinct from the earlier direction
checks for nonzero moves.

The [axis contract](axis_contract.md) requires zero displacement. In
[`preparePosition`](../src/Axis.cpp), both wrapped distances can be zero.
The shortest-path comparison then sets `nativePositive` to false, so the
direction check accepts a downward rounding error. Explicit paths can admit
rounding in their selected native direction.

The [original analysis](https://github.com/janhavelka/MotorControl-CAN/blob/54acbf881a0d8e41f22118415aa1d1ab34fb87bc/src/Axis.cpp#L246-L286)
was checked for this case on [54eea933](https://github.com/janhavelka/MotorControl-CAN/commit/54eea9330a00d888180cd7d97f81f2b63cf7f37c).
Use the [axis test helpers](../test/axis_test.cpp) with known zero origin,
1000 command increments per motor turn, a fresh stationary reference and
a maximum error of two increments. Request a wrapped absolute motor position
of `commandPolarity × (reference % 1000) / 1000` in exact turns. Link
`Axis.cpp`, [`Units.cpp`](../src/Units.cpp) and [`Endpoint.cpp`](../src/Endpoint.cpp)
with GCC in C++17 mode.

| Reference | Polarity | POSITIVE | NEGATIVE | SHORTEST |
| ---: | ---: | ---: | ---: | ---: |
| 33554433 | +1 | refused | 33554432 | 33554432 |
| 33554433 | −1 | 33554432 | refused | 33554432 |
| 33554435 | +1 | 33554436 | refused | refused |
| 33554435 | −1 | refused | 33554436 | refused |

Six of the 24 cases returned the wrong effective endpoint, shown as numbers above.
The exact requested endpoint equalled the reference. The other six cases
in the table refused. The 12 controls at 33554432 and 33554436 preserved
the reference for every path and polarity. Negating all four references
gave the same totals. All 48 integer controls preserved the reference.
Every refusal returned `AMBIGUOUS` with unchanged output.

**Close when** a zero-distance request preserves the exact reference or
returns `AMBIGUOUS` with unchanged output. Handle zero displacement separately
from direction. Extend `wrappedFloatRoundingReversal` with both polarities,
all three paths and representable controls.

## Documentary and firmware questions

The [object ledger](reference/lichuan_objects.json) still marks Q01 through Q28 open.
These are evidence requirements. Each can cover several scenarios even when
one trial passed. The [device conflict table](device_conflicts.md#conflict-and-observation-table)
records the source disagreements. Results below apply to the named CL86-C
specimens, firmware and settings.

### Identity and read coverage

| IDs | What is established | What remains |
| --- | --- | --- |
| D12, D18 · Q01 | Some Lichuan families share vendor and product IDs while assigning different meanings to the same objects. [P7](reports/P7.md) records the observed versions and identity count. | Retain selected-model provenance and observed widths. Require independent model evidence for a new family. |
| D16 | On the fixture, `607D:00`, `60FE:00` and `6099:00` returned two-byte zeros despite U8 declarations. The [fixture option](reports/prompt_77.md) preserves the observed width. | Determine padding versus storage width and the meaning of zero with readable subentries. |
| D13 · Q20 | Ordinary reads and [bounded action prerequisites](reports/P7_effects.md) have different admission rules. A DI3 inversion appeared in `2101` while `60FD` stayed zero. | Establish read side effects, permitted polling and the complete input layout before expanding either policy. |
| I04 | [P1](reports/P1.md) added the signed `605D:00` read. [P5](reports/P5.md) added one-use U16 reads of `2301:00` and `2302:00`. The [inventory](coverage.md) counts 196 host-tested reads. | Software covered, including unchanged output after wrong width, abort or timeout. Keep ordinary console access and polling closed under Q20. |

### Enable, stops and faults

[P1](reports/P1.md) records the release experiments.
[P5](prompts/driver/P5_faults.md) covers fault recovery and loss of communication.

| IDs | Evidence and consequence | What remains |
| --- | --- | --- |
| D02, D04, D17 · Q02, Q10 | Status bits depend on mode and history. The driver writes `6060` and observes `6061`. [Disabled probes](reports/prompt_52.md) accepted additional values. | Preserve the access conflict. Require actual mode and completion evidence before expanding behavior beyond the documented modes 1, 3 and 6. |
| S21 · Q11 | Nine [November velocity attempts](records/lichuan_c_velocity_forward.md) reported speed at word 7. Eight recorded FF05. Open-loop trial 5976 did not. In [run 212](bench/20261210-attended/README.md) the mode 1 guard issued `0000` after 65.7 ms. The camera recorded −15.5°. Release succeeded and the enable remained uncertain. | Verify the physical cancellation case at word 7 and retain both outcomes. The host checks already exercise withdrawal. The 2.5 MHz admission margin is project policy. Neither a device threshold nor a travel bound follows from these runs. |
| S57 | [Node 2 run 098](bench/20261209-attended/README.md) from `4050/0014` moved +4.4° before a new target despite a zero speed report. Run 696 was within camera noise. | Repeat that specific start with a shaft witness, individual samples and all three console positions. A released status alone cannot establish clearance. |
| S18, S19 · Q12 | [Paced stop observations](bench/20261208-attended/README.md) improve coverage. Too few observations can leave a stop uncertain even if a later read shows release. | Measure independent stopping time, travel and holding torque after quick stop and restart. Preserve the original outcome on timeout. |
| S20, S58 | The `1437/0000` halt state lacks a measured release row. In [run 088](bench/20261209-attended/README.md), `0006` from `9437/0001` was acknowledged but the running indication rose at zero speed. | Keep that release uncertain. Check enabled-idle mode 3 separately, including a lost reply. The [session contract](../adapters/owner/LichuanAxisSession.h) explicitly withdraws ordinary work before validating a stop. A refusal does not establish standstill. |
| S08, S12 · Q13, Q14 | [Alarm clear](reports/handoff_19_33/packet_17.md) and [counter zero](reports/handoff_19_33/packet_18.md) have callers and retained observations. [P5](reports/P5.md) separates 5352 from the release report in 5353, December counter clear 067 from enable 070 and a lost single release reply from an observed release. | Preserve the incident. Measure cause, rearm, torque and position validity after clear, offset or reboot. Acknowledgements alone cannot establish them. |

### Motion and changes during a run

[P2](reports/P2.md) covers forward velocity and units.
[Prompt 52](reports/prompt_52.md) records the tested changes and refusals.

| IDs | Evidence and consequence | What remains |
| --- | --- | --- |
| D05, S17, S22 · Q03 | The [velocity record](records/lichuan_c_velocity_forward.md) lacks measured subdivision in its 102 source runs. Runs 019 and 025 measured 1000 separately. The exact +30 rpm trial now checks a 2 s window and 300 ms cadence. | Keep the record closed until the same run confirms loop setting, scale, word-seven travel and stop behavior. Retained-target starts, HALT during enable, reverse and other rate ranges need separate evidence. |
| D06 · Q04 | [Run 064](bench/20261209-attended/README.md) estimated +100.03 turns for +100000 counts on node 2. [Host unit conversions](reports/P2.md) agree for the tested requests. | Compare actual user-unit motion against parameter readback and independent travel. Check direction, offsets and feedback scale for the selected configuration. |
| D07, S23 | [Runs 700 and 702](bench/20261210-attended/README.md) fit triangular profiles. Camera peaks were 82 and 40 rpm for requests of 120 and 60 rpm. | Check other ramp combinations, zero values and mode-specific timing. Two short moves cannot establish a general time law. |
| F05, F06, F10, F11, F14 · Q22, Q23, Q24 | [December trials](bench/20261209-attended/README.md) distinguished bare writes, immediate replacement and one buffered target. | Establish repeatability, shorter-ahead replacements, queue limits and retirement of the previous target. |
| F02, F07, F13 · Q25, Q26 | Trial 52013 observed a 30-to-60 rpm change and stop. [Runs 714 and 717](reports/prompt_52.md#ramp-changes-with-a-new-set-point) fit the old ramps after the drive acknowledged new settings. | Explain the approximately 1.5 s deceleration in **position mode** in [run 110](bench/20261209-attended/README.md) with `6084=500` ms. Keep it separate from mode 3 runs 082 and 084. Verify settled rates, deadlines and physical stops for each supported change. |

### Configuration and persistence

[P3](prompts/driver/P3_configuration.md) needs an attended isolated drive.
The [field comparison](reports/P3.md#field-comparison) distinguishes
readback, activation and retention across a cold restart. Demonstrate
route recovery and verify both 125 and 250 kbit/s before saved-address trials.

| IDs | Evidence and consequence | What remains |
| --- | --- | --- |
| D09, S28 · Q16 | A heartbeat at node 5 left the responding device unidentified. [P3 host tests](reports/P3.md#host-checkpoint-on-26-december) cover confirmation after an explicit same-axis rebind and an independent identity check. The two read-only slots have independent deadlines. An unconfirmed download still prevents route retirement. See [cold readings and the backup](reports/P3.md#field-comparison). | Verify route retirement, peer identity and delayed activation on an isolated drive. Record DIP precedence and saved-address recovery. Bitrate trials covered 500 kbit/s and 1 Mbit/s. |
| S26, S27 · Q15 | Some fields survived save and restart. A pre-write `2300` value and an attempt counter cannot identify the complete saved set. | Compare fields before and after the operation and cold restart, including interrupted save, restore and uncertain replies. The reviewed EDS lists no `1018:04`. The anomalous count does not establish a serial number. RAM counts reset on MCU restart. The campaign ledger tracks attempts by address. The caller tracks each physical drive across addresses under the [commissioning policy](commissioning.md). |
| S56 | The [heartbeat workflow](commissioning.md) admits only the exact `1017:00` transition `0 → 1000` ms. [Both specimens](reports/P3.md#field-comparison) retained 1000 ms after save and restart. The API refuses other periods, repeats and disable requests before download. | Require a reviewed return path before extending support. Verify readback, cadence or cessation and measured restoration. No reverse transition is qualified. |

### Network, synchronization and ownership

| IDs | Evidence and consequence | What remains |
| --- | --- | --- |
| D14, H04 · Q18 | [Prompt 55](reports/prompt_55.md) permits conditional marker reuse. Success depends on accepted server ordering and duplicate-lifetime assumptions. | Independently observe slow writes, overlapping requests, late duplicates and retirement. Retain TWAI questions on failed TX under load, retry cancellation and DLC 9–15. Distinguish application correlation from wire evidence. |
| D11, D15, S10, S24, S25 · Q17 | Live identifier collision checks exist. [`rpdoItem`](../src/profiles/lichuan_c/PdoConfiguration.cpp) can combine a new ID with the disable bit. On a reused route, old traffic can look identical. [Same-route tests](../test/pdo_observations_test.cpp) reject unqualified samples. A new host generation cannot establish remote retirement. | [P4](prompts/driver/P4_sync.md) needs a strict-receiver test, invalidation with the old ID first or refusal, peer allocation and physical collision checks. Verify timer expiry, partial writes and delayed sample retirement. |
| M08, M10, M13 · Q27 | [19 November](reports/prompt_56.md#sync-10-ms-30-minutes) and [8 December](bench/20261208-attended/README.md) recorded 180000 reports per node over 30 minutes at 10 ms. | Establish wire order and which cycle supplied each sample. Frame counts alone cannot settle association. |
| F16, M07, M09 · Q28 | [Shutdown changed state without a further SYNC](bench/20261217-clocked/README.md). [Independent starts](bench/20261217-pair/README.md) were about 0.23 s apart in one pair. | Establish buffering, replacement, withdrawal and measured skew before claiming a common trigger or moving change delivery by RPDO. |
| M16 | A single-node asynchronous controlword was observed at rest. | Assess shared quick-stop routing separately with moving effects, independent per-axis settlement and stop skew. |
| I02 | A FieldCore-like consumer and isolated [package checks](reports/prompt_65.md) exist. | [P8](prompts/driver/P8_handoff.md) needs matching binding and `ownsDownload` before preflight, withdrawal during deferred TWAI submission, preserved stop and motion results, late replies and a two-drive isolated consumer check. |

### Homing, I/O and fixture

| IDs | Evidence and consequence | What remains |
| --- | --- | --- |
| H01, H05, O1, O3 · Q19 | The bench used two drives of one firmware. [Fixture preflight](reports/prompt_77.md#deferred-to-owner-return) covers a subset of the required inputs. | Record labels, board revision, cable, termination and switch wiring. Reacquire identity, inputs and release state for each test. |
| O2, O4 · Q05, Q21 | Host limit checks and admission rules exist. Ordinary homing remains closed. | [P6](prompts/driver/P6_homing_io.md) needs polarity, travel direction, held-limit recovery, both soft-limit orders and a first witnessed method without assuming prior homing success. Cover methods 17, 18, 24 and 29 separately. |
| D03, D08, H03 · Q06, Q07, Q08, Q09 | Output addresses conflict across sources. Q07 concerns 57C only. A setting read does not establish a filter unit or current law. | Verify [output maps and masks](io_settings.md), input filtering, feedback and [tuning](tuning.md) on the selected model. Retain the missing phase-current measurements and LED observations around history reads. |

## Application and bench work

These findings concern example firmware, tests and particular installations.
The [optional plans](prompts/optional/README.md) separate them from the CL86-C
driver milestone. They do not change the order of the driver packages.

### Machine behavior and host loss

| IDs | Remaining question | Evidence and next check |
| --- | --- | --- |
| D10, M15, S55 | What happens when the host, watchdog or wired stop path fails? | [Prompt 62](reports/prompt_62.md#independent-review-stage-c) records pending checks on invalid requests, clock failures, pin selection, stale health and console access. [Prompt 69](reports/prompt_69.md) added supervision. Build the fitted pin configuration and observe the electrical trip, response to DI functions 5 and 6, loaded latency and recovery. No safety rating follows. |
| M14 | Does NMT Stop stop motion? | [Four runs at 6 and 30 rpm](reports/2026-11-16_hil_campaign.md#m14-nmt-stop-during-a-slow-velocity-run-route-velocity-nmt) reported continued travel through Stopped and Pre-operational before a separate SDO stop. Do not rely on NMT for stopping. Shaft observations, physical disconnects and other modes are separate tests. |
| M01, M02, M12 | How does one axis's fault affect its peers? | [Group operations](reports/prompt_53.md) retain independent results. [Trial 56508](reports/2026-11-16_hil_campaign.md) observed HALT and the subsequent quick stop on both axes. [Prompt 73](reports/prompt_73.md) repeated HM1–3. Retain the [HM5 evidence](reports/prompt_54.md). HM4, HM6–9 and the peer fault policy remain open. |
| H02 | Which mechanical loads and electrical conditions are qualified? | [Bench reports](hardware_bench.md) apply to the stated fixtures. Measure loaded motion, thermal and electrical limits, supply behavior and independent stop response for the installation. |

### Recovery and startup

The [December campaign](bench/20261210-attended/README.md) spans several images.
Run numbers below refer to that campaign unless another source is linked.

| IDs | Observation | Remaining work |
| --- | --- | --- |
| S50, S51 | The [7 December replug](bench/20261207-attended/README.md) left a node Degraded. Run 330 reached Offline on image N. On image O, run 348 reached Online after explicit `reuse accept`. | Decide how to expose marker exhaustion and when policy should stop probing. [Automatic recovery and sustained operation](reports/prompt_74.md) remain unproven. |
| S31, S32, S74 | Startup now reports waits. The [5 December image A stall](reports/prompt_66.md) and lane 0 failure in 727 lack a cause. The latter did not recur in 735. The tested watchdog configuration could not demonstrate a panic reset. | Isolate the stalls. Decide reset classification and automatic writes at startup, and verify any configured watchdog path on the selected image. See [prompt 70](reports/prompt_70.md). |
| S35, S59 | Release checks and controller episode handling changed. [5 December runs 080 and 115](reports/prompt_66.md) recorded MCU restarts. The restart in 115 was unexpected. Runs 592 and 594 saw renewed silence. | Retain reset, bus and connector observations. The captures do not identify a cable fault. |
| S61, S62 | A [host probe](audit/2026-12-26_finding_review.md#host-probes) reproduced the console refusal after a generation change. The local API still dropped the record. Stale limits correctly block motion. | Define how to discard only the intended local record without trusting a stale binding. Refresh limits after resync before moves. Retaking them after TPDO setup alone covers a different case. |

### Runners, timing and memory

| IDs | Observation | Remaining work |
| --- | --- | --- |
| S13, S29 | An SDO read soak treats unexpected PDOs as anomalies. [Prompt 66](reports/prompt_66.md) spanned two configurations. Later console and soak phases ran separately. | Declare expected traffic and document the exclusion or qualify concurrent operation. The phases do not establish an uninterrupted eight-hour mixed run on one image. Keep the declared workload and actual losses in each report. |
| S15 | [Bench grant ordering](hardware_bench.md) now covers K/H, raw inventories and PDO R/W/E. The `m` plan still starts at grant 3000. | Verify `m` and `DeviceEvidence` after earlier work in the same boot. Preserve refusal when grant history cannot be reconciled. |
| S33, S41, S54 | A complete 10 ms capture did not explain increased work per pass or local ends before SDK handoff at a 1 ms response budget. | Compare queue state and pass cost at equal loads, including a position trial. Measure the shared S2 image before adopting the bench cache setting. See [timing](reports/prompt_56.md) and [repair](reports/prompt_55.md). |
| S45 | The [updated bridge at 2 Mbaud](bench/20261208-attended/README.md) captured the full run without gaps. Earlier losses occurred after UART FIFO acceptance. | Keep gap detection. The exact drop path, long host stalls and 3 Mbaud on the updated firmware remain unverified. [The earlier comparison](reports/bench_closure_18_33/packet_5.md) did not isolate the component. |
| B04, B05, B06, S65 | Two stationary witnesses fit after a buffer change, with 1784 bytes free in the [17 December test](bench/20261217-clocked/README.md). Checked startup still attached only one axis. | Measure contiguous heap, stack and service gaps per image and load. Review trace, binding and provenance storage before counting any savings. Host capacity builds do not establish board maxima. |
| T02, T04 | [Verification](verification.md) distinguishes native gates, S2/S3 IDF builds and the pinned S2 Arduino limitation. | Report toolchains per run. Qualify new boards, PSRAM, ESP32-P4 firmware and controller retirement separately. |
| T05 | [P1](reports/P1.md) records the planning validator optimization. Windows elapsed times still vary. | Compare representative CI timings before changing the 240 s limit. A timeout alone cannot establish a test result. |

## Completed and scoped results

These rows preserve the original IDs without reopening delivered software.
A measured outcome applies only to its named case. Unresolved extensions appear
in the relevant sections above.

| IDs | Disposition | Evidence |
| --- | --- | --- |
| D01 | Documentary inventory covers 99 indexes, 202 entries and 53 manual obligations. The individual qualification gates remain open. | [P7](reports/P7.md) |
| S01, S02, S04, S05, S06, S07, S09, I01, I03 | Core, owner, typed operations, examples, runners and native packaging delivered for the documented subset. | [Coverage](coverage.md), [integration](reports/prompt_45.md), [package](reports/prompt_65.md) |
| S11 | The original API repair assignments closed. The separate equal-orientation defect remains above. | [Core findings](audit/2026-11-15_auditor_disposition.md#core-and-api) |
| S14, S16, S52 | Heartbeat migration, the trial 1009 stop path and velocity deadline boundary regressions have scoped fixes. | [Migration](reports/2026-11-09_bench_r4.md), [stop retest](reports/2026-11-09_bench_r6.md), [4749/4750 ms boundary](../test/bench_console_test.cpp#L1232) |
| F01, F03, F04, F08, F09, F12, F15 | Source review, typed changes, console commands, runner scenarios and explicit refusals delivered. | [Motion changes](reports/prompt_52.md) |
| M03, M04, M05, M06, M11, B01, B02, B03 | Independent registrations and storage changes implemented. Paired reservations persist in the campaign ledger. Numeric limits apply only with `--motion-caps`. | [Sessions](reports/prompt_53_sessions.md), [S2 storage](reports/prompt_53_storage.md) |
| S30, S34, S42 | The log reader exposes RAM only. An NVS reader would be a separate feature. Session close retains caller responsibilities. The bench now supports explicit standstill acknowledgement. | [Application storage](reports/prompt_70.md), [trial 285](bench/20261208-attended/README.md) |
| S36, S38, S39, S46, S48, S49, S53 | Configuration names, arming cases, PDO cleanup, plan checks, terminal rendering and statistics were addressed. Host checks do not imply a hardware run for every path. | [Campaign](reports/prompt_66.md), [7 December](bench/20261207-attended/README.md) |
| S37, S40, S43 | The later runner skips released, stationary axes and releases retained reads. The standalone watch still needs explicit console close (`u`) before TPDO restoration. The combined runner restored without a reset. The original `mixed.py` failures belong to its archived version. | [Later soak and runner](bench/20261210-attended/soak.zip), [image R](bench/20261210-attended/README.md#image-r-short-soak) |
| S60, S63, S64, S66 | Node removal, visible recheck waits, marker handling and console lane selection have scoped fixes. Explicit `z` before the owner's marker after a power cycle was not separately exercised. | [December runs](bench/20261210-attended/README.md) |
| S67, S68 | Record checks distinguish peer supervision. The checker marks `pdo-session` unsupported and directs that format to `s2_pdo.py analyze`. | [Evidence checker](../scripts/s2_evidence.py) |
| S69, S70, S71, S72, S73, S75 | Heartbeat age, startup end, console close, expectation policies and boot-up marker correlation were addressed. Boot-up recovery and an absence without boot-up remain different cases. | [Startup and marker trials](bench/20261210-attended/README.md), [startup report](reports/prompt_70.md) |
| S44 | The bench drains event notifications after each pass. Two phased runs reported no event overflow. The bounded trace still overflowed. | [December runs](bench/20261210-attended/README.md), [bench loop](../examples/s2_bench/main/main.cpp) |
| S47, T01, T03 | Parallel build controls, registered native checks and strict Doxygen are maintained verification tools. | [Verification](verification.md) |

### Other profiles and sources

The [family review](audit/2026-11-19_family_selection.md) and
[shared profile plan](prompts/optional/canopen_shared/README.md) document
comparisons and optional work. They do not establish installed profiles.
The [maxon pack](reference/maxon_epos4_canopen/review.md) depends on local-only
originals. The [StepperOnline review](reference/stepperonline_dsy_canopen/review.md)
lacks a protocol manual and EDS. The [Lichuan extension](reference/lichuan_c_extensions/review.md)
and [MKS](reference/mks_servo_can/review.md) reviews retain their model and version
limitations. Keep claims within those sources until the missing evidence is available.
