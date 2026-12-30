# MotorControl-CAN audit findings

The [step 01 reconciliation](reports/residual_software_audit.md#01)
tracks current software findings, earlier fixes, bench captures and open checks.

Original review on 26 December 2026 against [7dd59092](https://github.com/janhavelka/MotorControl-CAN/commit/7dd590923eb4dbcec178229db965bab4fa8fa60c).
The [individual review](audit/2026-12-26_finding_review.md) gives a verdict
and evidence for each ID. The [optional profile audits](audit/2026-12-26_optional_reviews.md)
concern future integration plans. The [host correction report](reports/audit_corrections.md)
records the four follow-up changes, including C-10 and R-09.
Track [host work](prompts/driver/PROGRESS.md#host-work) and
[driver qualification](prompts/driver/PROGRESS.md#driver-qualification)
in the same plan. P1, P2, [P3 configuration](reports/P3.md),
[P5 faults](reports/P5.md) and [P4 synchronization](reports/P4.md)
have host results. All five still need physical measurements.

The 27 December reconciliation counted 368 review rows and 424 optional
plan rows. Exclude the five incorrect and six unsupported claims. Carry
forward only the stated residuals of the 161 narrowed claims. The 530
fixed entries and 28 decisions include documentation and planning work.
The 60 open questions overlap and include measurements. Both reproduced
host issues, S03 and S61, were fixed after that inventory.

- [Corrected wrapped target preparation](#s03-equal-wrapped-orientation)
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

**Fixed in host preparation.** The [26 December probe](audit/2026-12-26_finding_review.md#host-probes)
found 12 binary32 endpoints shifted by one increment. The [original matrix](https://github.com/janhavelka/MotorControl-CAN/blob/1347f9fc/docs/backlog.md#s03-equal-wrapped-orientation)
used an exact wrapped request at the current orientation. At zero distance
a direction check alone could accept a shift in the selected direction.

[Preparation](../src/Axis.cpp) now requires the exact native reference for
this case. The [axis regression](../test/axis_test.cpp) checks both signs,
both polarities and all three paths. In the original 48 binary32 cases
around 2²⁵, 24 preserve the reference and 24 return `AMBIGUOUS` without
changing the output. Including the cases at 2⁵³ and its next integer,
the totals are 36 exact and 36 refused. All 72 integer controls preserve
the reference. This establishes the [axis contract](axis_contract.md)
on the host. The test sends no command and measures no shaft travel.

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
[P5](prompts/driver/23_faults.md) covers fault recovery and loss of communication.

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

[P3](prompts/driver/22_configuration.md) needs an attended isolated drive.
The [field comparison](reports/P3.md#field-comparison) distinguishes
readback, activation and retention across a cold restart. Demonstrate
route recovery and verify both 125 and 250 kbit/s before saved-address trials.

| IDs | Evidence and consequence | What remains |
| --- | --- | --- |
| D09, S28 · Q16 | A heartbeat at node 5 left the responding device unidentified. [P3 host tests](reports/P3.md#host-checkpoint-on-26-december) cover confirmation after an explicit same-axis rebind and an independent identity check. The two read-only slots have independent deadlines. An unconfirmed download still prevents route retirement. See [cold readings and the backup](reports/P3.md#field-comparison). | Verify route retirement, peer identity and delayed activation on an isolated drive. Record DIP precedence and saved-address recovery. Bitrate trials covered 500 kbit/s and 1 Mbit/s. |
| S26, S27 · Q15 | Some fields survived save and restart. A pre-write `2300` value and an attempt counter cannot identify the complete saved set. [Step 27](reports/residual_software_audit.md#27) adds caller-assigned specimen accounting to the campaign ledger. | Compare fields before and after the operation and cold restart, including interrupted save, restore and uncertain replies. The reviewed EDS lists no `1018:04`. The anomalous count does not establish a serial number. RAM counts reset on MCU restart. Reconcile unlabelled attempts against the physical drive's budget under the [commissioning policy](commissioning.md). |
| S56 | The [heartbeat workflow](commissioning.md) admits only the exact `1017:00` transition `0 → 1000` ms. [Both specimens](reports/P3.md#field-comparison) retained 1000 ms after save and restart. The API refuses other periods, repeats and disable requests before download. | Require a reviewed return path before extending support. Verify readback, cadence or cessation and measured restoration. No reverse transition is qualified. |

### Network, synchronization and ownership

| IDs | Evidence and consequence | What remains |
| --- | --- | --- |
| D14, H04 · Q18 | [Prompt 55](reports/prompt_55.md) permits conditional marker reuse. Success depends on accepted server ordering and duplicate-lifetime assumptions. | Independently observe slow writes, overlapping requests, late duplicates and retirement. Retain TWAI questions on failed TX under load, retry cancellation and DLC 9–15. Distinguish application correlation from wire evidence. |
| D11, D15, S10, S24, S25 · Q17 | [P4](reports/P4.md) exercises old-ID invalidation, strict receivers, a declared peer, stale evidence, partial failure and delayed feedback on the host. | Inventory both live peers, confirm the changed-ID procedure and actual timer response, and establish producer and ingress retirement before trusting reused routes. |
| M08, M10, M13 · Q27 | [19 November](reports/prompt_56.md#sync-10-ms-30-minutes) and [8 December](bench/20261208-attended/README.md) recorded 180000 reports per node over 30 minutes at 10 ms. | Establish wire order and which cycle supplied each sample. Frame counts alone cannot settle association. |
| F16, M07, M09 · Q28 | [Shutdown changed state without a further SYNC](bench/20261217-clocked/README.md). [Independent starts](bench/20261217-pair/README.md) were about 0.23 s apart in one pair. | Establish buffering, replacement, withdrawal and measured skew before claiming a common trigger or moving change delivery by RPDO. |
| M16 | [Shared quick stop excluded](reports/P4.md#stops-and-m16). Keep duplicate-ID refusal. Per-axis host stops retain independent success and uncertainty under pressure. | A dedicated shared route needs a separate allocation review, both receivers' confirmed maps and moving tests with independent wire and shaft timing. |
| I02 | The [two-axis consumer](reports/P8.md#12) exercises both download guards, retained motion and stop results, peer dispatch, and explicit reacquisition after loss in the installed application. | [P8](prompts/driver/26_handoff.md) still needs attended two-drive operation, loss and restoration, and the scoped firmware handoff. |

### Homing, I/O and fixture

The [combined P6 review](reports/P6.md#09) closes the host gaps around
boot during input restoration, interrupted setup and unrelated stop
evidence. The following fixture and drive checks remain open.

| IDs | Evidence and consequence | What remains |
| --- | --- | --- |
| H01, H05, O1, O3 · Q19 | The bench used two drives of one firmware. [Fixture preflight](reports/prompt_77.md#deferred-to-owner-return) covers a subset of the required inputs. | Record [H05 and O1–O3 evidence](reports/P6.md#what-p6-still-needs) including labels, board revision, cable, measured termination and switch wiring. Reacquire identity, inputs and release state for each test. |
| O2, O4 · Q05, Q21 | [Single-bit edits and restoration](reports/P6.md#05) passed on host fakes. [Step 29](reports/residual_software_audit.md#29) rehearsed a separate S2 polarity experiment for DI1, DI2 and DI0 with all assignments preserved. The ordinary edit guard still limits changes to DI3 through DI6. [Both selector orders and guarded retreat](reports/P6.md#06) passed host checks. Ordinary homing remains closed. | [P6](prompts/driver/25_homing_io.md) needs measured polarity and travel direction, a first independent retreat observation, held-limit recovery, a viable order for home and limit enforcement, and a first witnessed method without assuming prior homing success. Use the [separate method blockers](reports/P6.md#first-observation-blockers) for 17, 18, 24 and 29, including Q11 return and Q14 setup/offset evidence. |
| D03, D08, H03 · Q06, Q07, Q08, Q09 | Output addresses conflict across sources. Q07 concerns 57C only. A setting read does not establish a filter unit or current law. | Verify [output maps and masks](io_settings.md), input filtering, feedback and [tuning](tuning.md) on the selected model. Retain the missing phase-current measurements and LED observations around history reads. |

## Application and bench work

These findings concern example firmware, tests and particular installations.
The [host steps](prompts/driver/PROGRESS.md#host-work) check existing
software. The [optional plans](prompts/optional/README.md) keep machine
policy, extended campaigns and new platforms outside driver qualification.

### Machine behavior and host loss

| IDs | Remaining question | Evidence and next check |
| --- | --- | --- |
| D10, M15, S55 | What happens when the host, watchdog or wired stop path fails? | [Host step 04](reports/residual_software_audit.md#04) checked deferred release, independent axis results and the fitted compile-only fixture. Fixed delayed and repeated health evidence, failed clock handling and incomplete board overrides. Observe the electrical trip, response to DI functions 5 and 6, loaded latency and recovery. No safety rating follows. |
| M14 | Does NMT Stop stop motion? | [Four runs at 6 and 30 rpm](reports/2026-11-16_hil_campaign.md#m14-nmt-stop-during-a-slow-velocity-run-route-velocity-nmt) reported continued travel through Stopped and Pre-operational before a separate SDO stop. Do not rely on NMT for stopping. Shaft observations, physical disconnects and other modes are separate tests. |
| M01, M02, M12 | How does one axis's fault affect its peers? | [Group operations](reports/prompt_53.md) retain independent results. [Trial 56508](reports/2026-11-16_hil_campaign.md) observed HALT and the subsequent quick stop on both axes. [Prompt 73](reports/prompt_73.md) repeated HM1–3. Retain the [HM5 evidence](reports/prompt_54.md). HM4, HM6–9 and the peer fault policy remain open. |
| H02 | Which mechanical loads and electrical conditions are qualified? | [Bench reports](hardware_bench.md) apply to the stated fixtures. Measure loaded motion, thermal and electrical limits, supply behavior and independent stop response for the installation. |

### Recovery and startup

The [December campaign](bench/20261210-attended/README.md) spans several images.
Run numbers below refer to that campaign unless another source is linked.

| IDs | Observation | Remaining work |
| --- | --- | --- |
| S50, S51 | The [7 December replug](bench/20261207-attended/README.md) left a node Degraded. On image N, 330 showed Degraded and 331 showed Offline. On image O, run 348 reached Online after explicit `reuse accept`. | [Step 03](reports/residual_software_audit.md#03) checked exhaustion and rejected stale returns. Capture replug ordering independently and decide when policy should stop probing. [Automatic recovery and sustained operation](reports/prompt_74.md) remain unproven. |
| S31, S32, S74 | [Startup activity](cli_contract.md#startup-activity) now distinguishes a shared wait from an active check. Fixed loss of a peer-stop request during a queued recheck. The [image A stall](reports/prompt_66.md) and lane 0 failure in 727 remain unexplained. | Capture worker, queue and bus timing at failure. Verify the subscribed panic image, next boot reason and absence of replay under attendance. Startup writes and reset policy are unchanged. See [prompt 70](reports/prompt_70.md). |
| S35, S59 | [5 December runs 080 and 115](bench/20261205-p66/runs.zip) both requested start with `reset=false` and captured a power-on diagnostic. Runs 592 and 594 saw renewed silence. | Correlate UART, supply, reset lines, connector and bus evidence. Neither restart has an established cause. The captures do not identify a cable fault. An active fault episode alone permits console closure when no restart is owed and other owners are idle. |
| S61 | Host fix for the [console refusal](audit/2026-12-26_finding_review.md#host-probes). Only [local record discard](cli_contract.md#measured-records-prompt-58) allows a changed node generation on the same unique axis and route. Other holds still block disarm. | [Step 03](reports/residual_software_audit.md#03) preserved unread results and refused a changed binding. Confirm cleanup in the attended pause005 recovery scenario. |
| S62 | The captured stale refusals were correct. [Step 03](reports/residual_software_audit.md#03) fixed velocity age selection and obsolete evidence after a drain, interrupted refresh or failed transfer. | Verify explicit acquisition, release and new arming on the attended pair after resync and separately after TPDO setup. |

### Runners, timing and memory

**Shared image boot banner.** Both runners now recognize the
[firmware diagnostic](firmware_examples.md#shared-image-smoke-check-test-only).
[Offline tests](reports/residual_software_audit.md#shared-image-startup)
cover refusal and timing. Late boot evidence stops further console writes.
The [flash guard](hardware_bench.md) checks both nodes for raw boot evidence
and exact read age. A live shared-image boot remains separate from the S2 bench.

| IDs | Observation | Remaining work |
| --- | --- | --- |
| S13, S29 | [Step 13](reports/residual_software_audit.md#13) corrected frozen dump loss and pretrial copy attribution. Undeclared PDOs count as anomalies and the S2 image refuses requested background PDO workloads. [Step 14](reports/residual_software_audit.md#14) verifies settlement, arena reuse and restart refusal from incomplete captures. | Loaded UART delivery and continuous mixed workload qualification remain open. [Prompt 66](reports/prompt_66.md) spanned two configurations. |
| S15 | [Bench grant ordering](reports/residual_software_audit.md#bench-grants) now covers `m` after earlier high grants. Typed identity reads do not consume those grants. | Live mapping and restoration on the same boot remain unmeasured. |
| S33, S41, S54 | The 10 ms watch completed. The separate 1 ms response trials recorded 9 and 14 local ends. [Step 17](reports/residual_software_audit.md#17) separated queue and reply expiry in fakes and compared a simulated position request at equal load. | Capture the real dispatch, submission, report and reply boundaries together to explain the local ends. Measure position and pass timing on the intended images before changing shared cache settings. |
| S45 | The [updated bridge at 2 Mbaud](bench/20261208-attended/README.md) captured the watch through `PDOW_END` without gaps. [Step 17](reports/residual_software_audit.md#17) verified that the partial line followed `PDOW_END` and `STATS` and exercised the UART comparator with controlled damage. | The exact drop path, long host stalls and 3 Mbaud on the updated firmware remain unverified. An independent UART capture is required to localize loss relative to the tap. |
| B04, B05, B06, S65 | Two stationary witnesses fit after a buffer change, with 1784 bytes free in the [17 December test](bench/20261217-clocked/README.md). Checked startup still attached only one axis. | [Steps 15 and 16](reports/residual_software_audit.md#16) verified image-specific layouts, placement failures, transfers and retained evidence. Measure total and contiguous internal heap, stack high-water and service gaps under load before assigning board capacity. |
| T02, T04 | [Verification](verification.md) distinguishes native gates, S2/S3 IDF builds and the pinned S2 Arduino limitation. | Report toolchains per run. Qualify new boards, PSRAM, ESP32-P4 firmware and controller retirement separately. |
| T05 | [P1](reports/P1.md) records the planning validator optimization. [Step 17](reports/residual_software_audit.md#17) recorded two local CTest durations and concurrent system CPU load. | Keep the 240 s limit pending representative CI measurements. A host timeout, controller loss and a serial gap require separate evidence. |

## Completed and scoped results

These rows preserve the original IDs without reopening delivered software.
A measured outcome applies only to its named case. Unresolved extensions appear
in the relevant sections above.

| IDs | Disposition | Evidence |
| --- | --- | --- |
| D01 | Documentary inventory covers 99 indexes, 202 entries and 53 manual obligations. The individual qualification gates remain open. | [P7](reports/P7.md) |
| S01, S02, S04, S05, S06, S07, S09, I01, I03 | Core, owner, typed operations, examples, runners and native packaging delivered for the documented subset. | [Coverage](coverage.md), [integration](reports/prompt_45.md), [package](reports/prompt_65.md) |
| S11 | The original API repairs closed. [S03](#s03-equal-wrapped-orientation) also passed the host regression. | [Core findings](audit/2026-11-15_auditor_disposition.md#core-and-api) |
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
