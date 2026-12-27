# Audit findings reviewed on 26 December 2026

[Current backlog](../backlog.md) · [Optional profile reviews](2026-12-26_optional_reviews.md) · [Driver progress](../prompts/driver/PROGRESS.md)

## Disposition after the fixes

The tables retain the 26 December observations and counts. Several rows
cover the same issue. Use the [backlog](../backlog.md) for current work.

- **S03, S61, C-10 and R-09** are closed for the reviewed host paths.
  The [independent audit](../reports/audit_corrections.md#follow-up-audit-from-47e2dbd4)
  also checked the duplicate-axis test, four firmware reports and offline replay.
- **D11 and S25** describe different risks. The [P4 review](../reports/P4.md)
  covers the old identifier, declared peer collisions and delayed frames.
  A strict test receiver rejects a combined disable and identifier change.
  No such rejection was observed on a CL86-C.
- **M02 and M16** concern separate stop paths. Per-axis results cannot qualify
  a shared frame. [M16 remains excluded](../reports/P4.md#stops-and-m16).
  Keep the physical questions in Q17, Q27 and Q28 open.
- **S50 correction.** The [raw capture review](../reports/residual_software_audit.md#route-recovery)
  places the Offline observation in 331. The original attribution to
  330 in the table below combined two runs on image N.

## What reproduced on the reviewed revision

Two host behaviors reproduced on [7dd59092](https://github.com/janhavelka/MotorControl-CAN/commit/7dd590923eb4dbcec178229db965bab4fa8fa60c). **S03** violated the
[axis contract](../axis_contract.md) when an exactly equal wrapped target
rounded away from the reference. **S61** was a console cleanup limitation
after a generation change. The local record API still works. No probe
transmitted a command or measured shaft travel.

Of the 149 [backlog entries](#current-backlog), 59 have a scoped resolution,
52 need qualification of the wording or scope, 33 have work or evidence
outstanding and three document decisions. Those entries include test plans,
evidence gaps and delivered features. The two reproductions have different
consequences. Use the [backlog](../backlog.md) for what to do next.

### What to take off the defect list

- Discard the D-05 headline's blanket exclusion. Its own body lists three manual entries. Discard the D-09 contradiction between power-up holding and subsequent enable. Keep the torque observation requirement.
- Drop the unsupported readings of D-16, R-11, S-05 and X-12. Wording about a layout, trace, a prospective consumer or a brake never establishes the alleged behavior.
- Retire the missing second-stop retest in M02 and the persistent event-queue overflow in S44 for the retested paths. Peer faults, trace loss and mixed endurance have separate evidence requirements.
- Keep the measured word-seven events in S21 and S57. A universal FF05 cause, a travel bound and safe clearance are all unproved.
- The old `rpdoItem` used the requested identifier in the first disable word. Keep the receiver question separate from D11's delayed samples on reused routes.
- The [optional review](2026-12-26_optional_reviews.md) identifies two EPOS4 objections with insufficient detail to reconstruct. It also distinguishes a revised instruction from implemented support.

## How to read the tables

- **Confirmed** means the reported behavior is still reproducible. The row states the affected layer.
- **Open** means a specific question, measurement or integration obligation remains.
- **Narrowed** retains the part supported by the evidence. Only a residual named in the last column should carry forward.
- **Fixed** removes the original item from the active defect list. For work orders this includes a corrected instruction or delivered requirement.
- **Incorrect** rejects a specific contradicted assertion. **Unsupported** drops an inference or allegation without enough evidence.
- **Decision** records an explicit choice of scope or policy.

The third column names the question tested, including implications worth ruling
out. It is not a quotation. A verdict on one assertion does not reject the
rest of its source. Use the last column for the corrected statement.

| Source | Rows | Confirmed | Open | Narrowed | Fixed | Incorrect | Unsupported | Decision |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Current backlog | 149 | 2 | 33 | 52 | 59 | 0 | 0 | 3 |
| November findings | 125 | 0 | 2 | 31 | 83 | 2 | 4 | 3 |
| November decisions | 8 | 0 | 0 | 0 | 0 | 0 | 0 | 8 |
| 17 November plan | 21 | 0 | 0 | 5 | 16 | 0 | 0 | 0 |
| Stage audits | 12 | 0 | 0 | 1 | 10 | 1 | 0 | 0 |
| 18 December topics | 25 | 0 | 6 | 17 | 0 | 1 | 0 | 1 |
| Device questions | 28 | 0 | 15 | 13 | 0 | 0 | 0 | 0 |

The tables cover 368 individually reviewed rows here and 424 in the
[optional plans](2026-12-26_optional_reviews.md). Several rows revisit the
same underlying issue. The 25 December functional finding is S03.
The eight decisions and 28 vendor questions are included to keep them out of
the defect count. Dated surveys, sibling inventories and source manifests
provide evidence. They do not create extra issues for each citation.

### Remaining historical issues

- **C-15 and D-21** remain open. The stack checks leave unmeasured paths, and a documented 607C value alone does not establish when the homing offset applies.
- **C-10** concerned lost read refusal details in [ProbeApp](../../examples/common/ProbeApp.cpp). The broader single-session claim had expired.
- **R-09** concerned test portability. The [position request helper](../../test/position_parameters_test.cpp) now sets the intended frame explicitly.
- **P4 and P6** retain their own evidence requirements. The [driver progress table](../prompts/driver/PROGRESS.md) tracks execution independently from this review.

## Host probes

- **S03** used the [axis test helpers](../../test/axis_test.cpp) and
  [backlog matrix](../backlog.md#s03-equal-wrapped-orientation) with GCC
  C++17 against `Axis.cpp`, `Units.cpp` and `Endpoint.cpp`. Repeat the
  matrix with negated references, adjusting the signed turns to preserve
  orientation. Across 48 binary32 cases, 12 shifted by one increment, 12
  refused with `AMBIGUOUS` and unchanged output and 24 stayed exact.
  All 48 integer controls stayed exact. The [December report](https://github.com/janhavelka/MotorControl-CAN/blob/eb225a40/docs/functional-audit-2026-12-25.md)
  establishes a preparation error. Actual movement is outside that test.
- **S61** used [ConsoleRig](../../test/record_console_test.cpp) with the
  ordinary owner libraries. Load the velocity record and inject a one-byte
  boot frame on `701` containing zero. Service once, read `nodeEpochs`
  and reselect the new target in the app while leaving the attachment at
  the old generation (11 to 12). `record drop velocity` returned
  `axis_id_of_an_attached_axis_required`. The record was still loaded.
  A direct `ProbeMotion::dropRecord` succeeded and sent nothing. This
  isolates a stale selection like the one in [pause005](../bench/20261210-attended/README.md).
  The probe does not establish that every recovery takes this path. Preserve
  generation checks on every operation that can act on the drive.

## Current backlog

Each ID comes from the [ungrouped backlog](https://github.com/janhavelka/MotorControl-CAN/blob/bc831987d20017455f4e78d664fb5f1b3cb282f2/docs/backlog.md).
The [current summary](../backlog.md) retains the source and campaign links.
For quick triage, the open rows are **B04, B05, B06, D02, D03, D07, D08, D10, D12, D16, F13, F16, H02, H04, H05, M08, M12, M15, M16, O1, O2, O3, O4, S10, S18, S31, S32, S41, S54, S55, S56, S57, S58**.
The narrowed rows below state any additional residuals.

### Device evidence

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| D01 | Fixed | The drive catalogue needed a complete documentary inventory | `docs/reference/lichuan_objects.json` contains 99 indexes, 202 entries and 53 manual obligations. The original 21 questions expanded to 28. P7 separates host coverage from physical qualification. |
| D02 | Open | Status and completion bits differ across source tables | EN86 and ZH86 p12 differ on alarms and motion, OP86 p10 mixes both. `State.cpp` function `interpretStatusword` preserves alternatives. The 3 November position traces cannot select one layout for all modes. |
| D03 | Open | The output register map and functions 2 and 3 conflict | EN86 pp8, 18 disagree on functions. ZH86 p19 and EDS differ from both p8 address tables. Trials 608–609 read values only. Verify outputs and polarity independently. Q07 concerns 57C alone. |
| D04 | Fixed | Conflicting access declarations risk incorrect mode traffic | EDS 6040/6060 are WO and 6061 RO. EN86 pp11–12, 16 disagree internally. `test/mode_select_test.cpp` cases `onlyModeTraffic` and `admittedStarts` check 6060 downloads and 6061 observations. The document conflict persists. |
| D05 | Narrowed | Velocity order, direction and target retention lacked evidence | EN86 and ZH86 p13 reverse setup order. Trials 1407/1413 support setup before enable for +6 rpm. Negative feedback has been recorded. P2 still lacks same-run loop, scale, word-seven displacement and stop evidence. |
| D06 | Narrowed | Subdivision, feedback, offsets and limits lack an established scale | P2 run 064 records +100000 counts and about +100 turns on node 2. EN86 pp11, 18 and EDS 2201/2202 still disagree. Offset, other configurations and 607D enforcement need separate measurements. |
| D07 | Open | Time units alone do not define ramps or stopping behavior | EN86 pp11, 13 give milliseconds. P1 added a signed 605D read. EDS lacks 605A and 6085. Runs 700/702 fit triangular profiles. Zero ramps, halt option effects and stopping bounds remain unqualified. |
| D08 | Open | Tuning and filter writes need model-specific limits and units | EN86 pp8, 18–20 and EDS 2401–2407/2500–2520 give partial definitions. Run 841 read 8400 at 2502. `docs/tuning.md` distinguishes 33 reads and a loop selection from phase-current and filter qualification. |
| D09 | Narrowed | Address activation, persistence and alarm rearm were unresolved together | P3 found retained 1017 after save and restart on both drives. A heartbeat at 5 left identity unconfirmed. P5 separates the 2301 return-to-zero policy. Address precedence, durable completion and rearm still need evidence. |
| D10 | Open | Loss of host communication has no established drive-stop guarantee | EDS has producer 1017 and omits 1016. Prompt 69 describes external supervision. The four moving NMT Stop trials on 16 November tested a network command. Cable loss and physical stop-chain response remain separate. |
| D11 | Narrowed | Reusing identifier and length could admit an old PDO despite a new host generation | `adapters/canopennode/Pdo.cpp` requires separate qualification. `test/pdo_observations_test.cpp` case `sameWireNewMapRequiresRetirement` rejects identical bytes before proof. The caller must establish actual producer and ingress retirement. |
| D12 | Open | Generic identity and version widths cannot establish the exact model | Both 3 November identity captures returned one-byte 0C/20 for 1009/100A and count 5 for 1018. EDS declares U16 versions and a maximum count of four. Keep explicit binding and measured widths. |
| D13 | Narrowed | Unproven read effects and an unknown 60FD layout restrict access | Trial 321 showed DI3 inversion in 2101 alone. P7 and P5 distinguish DEC-1, bounded prerequisites and one-use reads including 2301/2302. Stable values establish neither consumption behavior nor a complete input layout. |
| D14 | Narrowed | A stuck SDO route lacked a proven reopening boundary | Prompt 55 recorded 2067 marker reopenings without reboot. Policy accepts server ordering and duplicate-lifetime assumptions. Q18 still needs independent capture. The EDS lists one server record at 1200. |
| D15 | Narrowed | Live PDO maps, timers and sample provenance were largely unknown | The 17 December restoration run 1114 read both nodes. RPDO1 had 6040/6060/6098/607A and TPDO1 had 6041/6061/6064, unlike the EDS templates. Timer defaults differ. A field swap, cycle association and general persistence remain unproven. |
| D16 | Open | Three declared byte counts returned two-byte zeros | The 16 December runs 840 and 842 show 60FE, 607D and 6099 counts of zero alongside readable children. `CountWidths::MEASURED_U16` handles those replies. Storage width and count semantics remain unknown. |
| D17 | Narrowed | No EDS mode bitmap meant accepted modes could not be determined | EDS omits 6502. Trials 52001–52007 showed 2, 4, 7, 8, 9 and 10 in 6061 with the drive disabled, then restored 3. `Actions.cpp` function `prepareModeSelect` admits only 1, 3 and 6. Display alone proves no motion behavior. |
| D18 | Narrowed | A shared identity could direct a CL86-C filter write to a bitrate setting | Step, DS-C and TL-C EDS 1018 vendor/product defaults match at 0x1000/1 despite different object meanings. TL-C EDS names 2402 for bitrate, its manual p9 names 2407. The collision is real. The write effect remains unverified. |

### Software and experiments

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| S01 | Fixed | Stack selection and protocol boundary missing | `decisions/canopen_stack.md`, `src/Axis.cpp` and `adapters/canopennode/SdoClient.cpp` separate common targets from stack traffic. Contrast fixtures add no second production driver. |
| S02 | Fixed | Missing install and verification foundation | `test/package_test.py` checks isolated, relocated consumers. `scripts/verify.py` registers package and documentation gates in full mode. |
| S03 | Confirmed | Equal wrapped turns can prepare a different endpoint | `src/Axis.cpp` lines 246–286 compare rounding direction even at zero distance. The host probe shifted 12 of 48 float targets and none of 48 integers. No TX. |
| S04 | Fixed | Frame, ledger and SDO life cycle absent | `coverage.md` R11 and `sdo_reconciliation` cover envelopes, bounded transfers and cutoff precedence. A timeout still leaves its effect uncertain. See H04 for conditional route reuse. |
| S05 | Narrowed | Network, PDO and typed groups incomplete | `coverage.md` R11, R13–14 and `settings_owner` show typed reads and selected writes. DEC-1 permits the bounded probe. Raw output reads do not deliver output actions or unrestricted tuning. |
| S06 | Fixed | Owner lacks copied results, urgency and diagnostics | `can_bus_owner::otherNodeStormAndUrgentAdmission` and `can_bus_health::statisticsResetPreservesUncertaintyHistoryAndLiveWork` exercise the shared owner under load and reset. |
| S07 | Narrowed | Examples and evidence tooling missing | `ProbeApp`, `s2_evidence.py` and 4 November trials 604–607 cover real paths. Firmware compilation and past campaigns confer no current waiver or electrical qualification. |
| S08 | Narrowed | Common motion and commissioning undelivered | `reports/P1.md`, P2, P3 and P5 cover the measured release table, conversions, configuration and faults. Retain the operation-specific gates for homing, reference validity and recovery. |
| S09 | Fixed | No independent CLI automation | `reports/prompt_44.md` and `bench_session` exercise bounded campaigns and preserve failed operations separately from cleanup. Host correlation cannot identify a firmware reboot. |
| S10 | Open | TPDO configuration beyond the tested subset | `coverage.md` R11 records both timer transitions for TPDO1. P4 still needs evidence per map, activation, SYNC, persistence and retirement boundary. |
| S11 | Fixed | Four core audit repairs have no owner | `Axis.h`, `MotorControlCAN.h`, `PdoState.cpp` and `Pdo.cpp` contain the epoch, umbrella, offset and transmission-type changes. A-17 has its own package review. |
| S12 | Fixed | Alarm and counter clear lack callers | `LichuanAxisSession.h` exposes both requests, retains fences and withdraws coordinates on the counter write. Trial 323 is one outcome. Independent cause removal and shaft position remain unproved. |
| S13 | Narrowed | Read soak behavior with undeclared PDOs | `Soak.cpp` tracks `stats.unmatchedFrames`. On 6 November all SDO reads succeeded but undeclared PDOs drove dumps and refusals. Declare expected traffic or separate workloads. |
| S14 | Fixed | Acknowledged heartbeat write could fail migration | `CommunicationBench.cpp` checks `configurationEligible` before the write. Round 4 on 9 November confirmed migration and readback on both nodes after the pending NMT issue. |
| S15 | Narrowed | Earlier bench work prevents all later grants | `BenchRoute.cpp` and `CommunicationBench.cpp` consult `lastExperiment`. Round 6 verified session closure and K. The `m` plan in `s2_bench/main/main.cpp` still starts at 3000. Check that plan and DeviceEvidence separately. |
| S16 | Fixed | Trial 1009 ended without the run's stop | `AxisSession::requestStop` validates the run's own acknowledged predecessor separately. Trial 1308 sent HALT after the same early 8033 report. Fallback and shaft behavior were not exercised there. |
| S17 | Narrowed | Delayed velocity enable reports | Round 7 on 10 November saw the enabled state after two 8033 cycles. Report latency, actual transition and HALT effect while pending are different questions. |
| S18 | Open | Mode 3 quick stop travel and release | Trials 1742 and 1762 changed reported position by 12 and 5 counts. P1 distinguishes those from HALT and restart. Later release in 1822 cannot settle 1802 or establish torque. |
| S19 | Fixed | Stop polls tied to the run cadence and fence requires reboot | `VelocityOptions::stopPollIntervalUs` and `Tk` separate the two. Trials 284–286 retain the original deadline and demonstrate read-only recovery. A plan with room for two checks can still need three. |
| S20 | Narrowed | Halt latch and withdrawal before stop admission | S0071's 1437/0000 remains outside the release table. `LichuanAxisSession.h::withdrawForStop` expressly requires withdrawal before validation, even on refusal. It makes no standstill claim. |
| S21 | Narrowed | Nonzero speed at word seven and FF05 history | `records/lichuan_c_velocity_forward.md` lists nine attempts and eight FF05 records. Trial 5976 lacks that event. Run 212's mode 1 guard release leaves enable uncertain. No general causal threshold follows. |
| S22 | Narrowed | Minimum usable velocity window and cadence | The 102 traces bound polling observations only. `RecordChecks.cpp::checkForwardVelocityTrial` enforces 2 s and 300 ms for the exact +30 rpm trial. Missing same-run scale and loop evidence still block promotion. |
| S23 | Narrowed | Short moves and the general ramp law | Runs 700 and 702 in `bench/20261210-attended` fit triangular profiles with 82 and 40 rpm camera peaks. Keep the two tested combinations. Zero-valued ramps and other modes remain open. |
| S24 | Decision | Every RPDO configuration requires a released drive | `prepareRpdoConfiguration` requires a scoped review and fresh Pre-operational state. The separate NMT Start and timer reaction need Q17 evidence. This choice establishes no expiry response. |
| S25 | Fixed | Console reuses identifiers after a helper is dropped | `rpdoLiveIdentifiersAreDeclared` and `testRpdoIdentifiersOutliveHelper` check live words and retained collisions. Other nodes still need declarations. P4's disable sequence is a separate issue. |
| S26 | Decision | A missing or nonzero pre-save reading should block the command | `docs/commissioning.md` treats 2300 as diagnostic. `docs/reports/P3.md` records 2 after save and zero before and after restore 489. Neither establishes busy state or durability. `Persistence.cpp` keeps verification separate. |
| S27 | Narrowed | Per-address attempt counts cannot enforce a physical drive budget | `docs/reports/P3.md` S27 confirms RAM counters and a persistent runner ledger keyed by address. No 1018 subindex 04 identifies these drives. The caller must track changes of address and charge uncertain attempts. |
| S28 | Fixed | The console could not check the requested node after the original cutoff | `ProbeConsole.cpp` now accepts the requested candidate. `test/probe_commissioning_app_test.cpp` exercises command 791 after rebind with its own deadline. `docs/reports/P3.md` leaves delayed activation and physical peer identity open. |
| S29 | Narrowed | The S2 bench refused a console and SDO soak together | `examples/s2_bench/main/main.cpp` now shares a record arena. `test/bench_console_test.cpp` checks sequential use in one boot. Concurrent admission remains excluded. Image-specific allocation refusals cannot establish an S2-wide limit. |
| S30 | Decision | The persisted event snapshot has no reader | `EspApplicationStore.cpp` exports through `writeEvents`. `ApplicationEventLog.h` defines RAM history only. An explicit reader would add functionality. Restart does not restore the RAM log. |
| S31 | Open | Checked startup remained pending past the configured budget | `StartupChecks.cpp` reports waits in `wait`. The 10 December campaign records 165 bounded passes in run 734. The cause of the earlier 138-second image A stall in `docs/reports/prompt_66.md` remains unknown. |
| S32 | Open | The bench cannot exercise a task-watchdog panic reset | `examples/common/EspCanRuntime.cpp` requires `CONFIG_ESP_TASK_WDT_PANIC`. The bench defaults omit it and `test/prompt70_console_test.cpp` checks `reset_test_unavailable`. The reset classification still needs a suitably configured image. |
| S33 | Narrowed | Increased pass cost prevented sustained 10 ms SYNC | `docs/bench/20261208-attended/README.md` run 033 records 30 minutes at 10 ms. `test/firmware_probe_test.cpp` covers slot timing. The cause of increased pass cost at equivalent load remains open. |
| S34 | Fixed | Closing bench sessions discarded the stop predecessor | `examples/s2_bench/BenchRoute.cpp` checks `closeDropsStopEvidence` before closing. Prompt 66 trials 1313–1315 preserve the stop. `Tk` now offers standstill acknowledgement. Direct `AxisSession` callers retain responsibility for closure. |
| S35 | Narrowed | Restart or flash could occur without released-and-still evidence | `scripts/s2_flash.py` now checks both axes in `check_released_evidence` and supports an explicit statement in `reset_guard`. This guards deliberate operations. `docs/reports/prompt_66.md` run 115 still has an unexplained restart. |
| S36 | Fixed | Printed ramp names failed when supplied to configuration | `ProbeConsoleStartup.cpp` now accepts `accel_ms` and `decel_ms` as printed. `test/prompt70_console_test.cpp` checks setting and displaying both values. |
| S37 | Fixed | The old soak counted refused stops on released drives as failures | The archived 5 December `mixed.py` issued end stops. In `docs/bench/20261210-attended/soak.zip`, `soak4h.py` checks readiness in `stop_and_release` and skips a released, stationary axis. |
| S38 | Fixed | Two velocity armings failed to fit on early December images | `examples/s2_bench/main/main.cpp` places and releases `RouteWork` on demand. Prompt 66 runs 242 and 261 fit both armings. S65 separately tracks memory on later images. |
| S39 | Fixed | An unparsed PDO terminal left the record held | `scripts/s2_pdo.py` tries a supported reprint and then releases unparsed work via `release_unparsed`. `scripts/s2_pdo_test.py` covers damaged copies. The failed plan still ends and preserves uncertainty. |
| S40 | Narrowed | A SYNC watch required an MCU reset before restoring PDOs | `test/bench_console_test.cpp` covers console closure and same-boot reuse. The 10 December `soak4h.py` calls `close_console`. A standalone watch still needs result release and explicit `u` before restoration. |
| S41 | Open | Some 1 ms SDO attempts expired locally before SDK handoff | `docs/reports/prompt_55.md` item (a) records 9 and 14 local ends with zero `QUEUE_EXPIRED`. Capture SDK queue state and pass timing at each end. A pending earlier TX remains a hypothesis. |
| S42 | Fixed | A refused route after boot left an unusable session open | `examples/s2_bench/BenchRoute.cpp` rejects unresolved routes before opening. `test/bench_route_test.cpp` covers `testBootUpRefusals`. Prompt 66 runs 346–354 resumed after one marker without another close. |
| S43 | Fixed | The old mixed runner retained the absent-node read across cycles | The 10 December archive’s `soak4h.py` uses `release-all` and counts unanswered reads separately. `docs/bench/20261210-attended/README.md` records unanswered node 3 reads in both image R cycles. |
| S44 | Fixed | The console left the event queue full throughout the soak | `examples/s2_bench/main/main.cpp` drains notifications after each pass. `docs/bench/20261210-attended/README.md` lines 160–163 and 215–218 report no event overflow in two phased runs. The bounded trace still overflowed. |
| S45 | Narrowed | Host capture lost UART bytes at 3 Mbaud | `docs/bench/20261208-attended/README.md` run 033 captured the updated bridge at 2 Mbaud without gaps. The original loss location, 3 Mbaud on that firmware and long host stalls remain unverified. |
| S46 | Fixed | PDO plans could send before network output or a watch ended | `scripts/s2_pdo.py` checks listing completion, `preflight`, bounded watch waits and `hold_campaign`. `scripts/s2_pdo_test.py` covers the earlier refusals. Image Z run 800 waited for `END network`. |
| S47 | Fixed | The sanitizer build reached the CI step timeout | `scripts/verify.py` now passes explicit jobs or `usable_cpus()` to the parallel build and retains the 600-second limit. The `bc831987` backlog records later passing runs. These do not predict every future build duration. |
| S48 | Fixed | Console terminals omitted the library diagnostic | `examples/common/ProbeConsole.cpp` carries status text through terminal rendering. `test/probe_console_test.cpp` checks the terminal and later lookup in `terminalsCarryTheStatusMessage`. |
| S49 | Fixed | Inserting a timing row indexed past the queue names | `examples/s2_bench/main/main.cpp` checks the label count against `queueLines` and uses the queue-relative row. `docs/bench/20261207-attended/README.md` image J runs 009 and 024 printed statistics without panic. |
| S50 | Narrowed | A replugged node remained Degraded on an earlier image | `docs/bench/20261210-attended/README.md` records Offline after repeated misses in 330 and Online after explicit reuse in 348. Those outcomes distinguish missing probes from exhausted reuse. Automatic recovery remains unqualified. |
| S51 | Narrowed | A long absence blocked reuse and made explicit recovery unreachable | `ProbeConsoleRuntime.cpp` marks `reuse` as `localPolicyAccess` while Offline. Image O run 348 recovered. Without boot-up, exhausted marker choices may still require explicit acceptance. The threshold and health reporting remain policy questions. |
| S52 | Fixed | No console test at the QUICK interval edge | `bench_console_test.cpp::testVelocityQuickStopIntervalBoundary` exercises 4749 and 4750 ms with the stated response budget. This threshold depends on the plan. |
| S53 | Fixed | JSON result lookup reused human-mode fragments | `test/probe_console_test.cpp` checks JSON retrieval for a read admitted in either mode in `terminalsCarryTheStatusMessage`. The S2 bench accepts only prefixed console requests, so this is a host regression. |
| S54 | Open | Position pass timing and shared-image cache sizing lack measurements | `docs/reports/prompt_56.md` lists both gaps. `examples/s2_bench/sdkconfig.defaults` selects 16 KB instruction cache. `examples/probe_idf/sdkconfig.defaults.esp32s2` lacks that selection. Measure pass timing and RAM on each image. |
| S55 | Open | Firmware verification omits a configured stop-line pin set | `docs/reports/prompt_62.md` distinguishes compiled ESP hooks from a fitted configuration. `scripts/check_firmware.py` and the workflow lack a fitted gate. `test/stop_line_test.cpp` uses fake GPIO. Electrical response remains separate. |
| S56 | Open | Heartbeat changes outside the measured transition remain blocked | `HeartbeatCommunication.cpp` requires a zero baseline and request 1000 ms. `docs/reports/P3.md` confirms retention after cold restart on both specimens. Reverse and other periods need reviewed readback, cadence and restoration evidence. |
| S57 | Open | Displacement before a fresh position target | Node 2 run 098 measured +4.4° from 4050/0014 with zero speed reported. Run 696 was within camera noise. Repeat that specific start with a shaft witness before bounding displacement. |
| S58 | Open | Uncertain release after a mode 3 HALT | Run 088 acknowledged 0006 from 9437/0001 and then reported running at zero speed. A later already-released answer and another node's 0000 in 041 cannot settle that operation. |
| S59 | Narrowed | A latched TX expiry blocked closing the console after recovery | `CanRuntimeMotion.cpp` now checks `restartOwed` in `idle` and preserves an unscheduled episode. The 10 December campaign’s run 593 closed the console. Renewed silence in 592 and 594 leaves the physical cause unknown. |
| S60 | Fixed | An unanswered read fenced the absent node against removal | `CanRuntime.cpp` retains read uncertainty without the motion fence. `test/can_runtime_motion_test.cpp` checks `silentConsoleReadLeavesNoFence`. Image R cycle 2 still required resolving a separate route conflict before removal. |
| S61 | Confirmed | Stale selection prevents a console record drop | After a simulated boot and reselection `ProbeConsole::selectedMotion` refused the mismatched generation. Direct `ProbeMotion::dropRecord` still worked. Keep the binding check and define how to identify a local discard target. |
| S62 | Narrowed | Resynchronization left stale limits and blocked the next move | `ProbeMotion.cpp` requires current `getDriveInputFacts` in `limitPolicy`. The refusal is intentional. The archived 10 December `soak4h.py` retakes limits after TPDO setup but lacks refresh after a later generation change. |
| S63 | Fixed | A retained read silently delayed the startup recheck | `StartupChecks.cpp` reports `read_context`. `test/bench_console_test.cpp` checks `testStartupWaitNamesRetainedRead`. Image X run 735 displayed elapsed waits and continued after release. S73 covers the subsequent marker failure. |
| S64 | Fixed | A boot-up without heartbeat kept markers blocked | `adapters/canopennode/Nmt.cpp` separates boot-up from known Stopped. `test/can_bus_recovery_test.cpp` covers `bootUpWithoutHeartbeatAdmitsMarker`. Runs 765–769 saw an owner marker succeed. Explicit `z` before that marker after power cycling remains untested. |
| S65 | Narrowed | The second console attachment was refused on some S2 images | `docs/bench/20261217-clocked/README.md` runs 1069–1071 fit two stationary witnesses with 1784 bytes free. Checked startup attached one axis in 1060–1064. Measure contiguous memory and service gaps for each selected image and load. |
| S66 | Fixed | TPDO preparation left host selection on a stale configuration | `test/bench_console_test.cpp` checks `testRuntimeLanesAfterRpdoSetting`. The 10 December campaign’s image S runs 548–553 selected both host lanes and addresses after TPDO setup and restored type 255. |
| S67 | Fixed | Peer supervision traffic failed an unrelated route record | `scripts/s2_evidence.py` reports `other_work_failed` and `other_work_unclaimed` for traffic outside participants and observer. `docs/bench/20261211-imgR-enable-n1` retains the interleaved enable example. |
| S68 | Fixed | Seven captures raised missing-key exceptions | `scripts/s2_evidence.py` recognizes `pdo-session` before route parsing and returns `unsupported` via `_unsupported`. `scripts/s2_evidence_test.py` covers the missing tail. Use the PDO analyzer for that record format. |
| S69 | Fixed | Startup used a passive-listening interval as the heartbeat age limit | `test/startup_checks_test.cpp` covers a separate evidence-age policy. `test/bench_console_test.cpp` checks `testStartupAxisModeLateInHeartbeat`. Image T run 650 completed twelve mode requests. Actual heartbeat phase was unmeasured. |
| S70 | Fixed | Checked startup had no exit within the same boot | `test/bench_console_test.cpp` checks `testStartupEnd`. The 10 December campaign’s runs 651–659 show refusal without release evidence, successful end after fresh checks and resumed bench routes without reset. |
| S71 | Fixed | Ending startup left the console allocation held | `examples/s2_bench/main/main.cpp` releases the recipe storage. `test/bench_console_test.cpp` checks `testStartupEndLetsConsoleClose`. Image U runs 666–670 closed it while preserving the separate guard on unsaved configuration. |
| S72 | Fixed | Every stored startup mismatch blocked motion | `ProbeConsoleStartup.cpp` reports mismatch and blocking counts separately. The 10 December campaign’s image V runs 675–683 retained differences under observation policy and rejected a value outside the configured range. |
| S73 | Fixed | Exhausted marker choices prevented recheck even after boot-up | `adapters/canopennode/Network.cpp` uses `retireBootPairs` only with clean local retirement. `test/sdo_reconciliation_test.cpp` checks `bootUpRetiresRetainedPairs`. Without that boundary explicit acceptance can still be necessary. |
| S74 | Narrowed | A silent peer coincided with lane 0 failure and returns were logged as reboots | `StartupChecks.cpp` now distinguishes boot and return. `test/bench_console_test.cpp` covers `testStartupLaneReturned`. Runs 808–810 checked one return per outage. The cause of lane 0 failing in run 727 remains open. |
| S75 | Fixed | A clean boot-up reopening retained an accepted-correlation mark | `SdoClient.cpp` uses `bootBoundary` in `reopenAfterDrain`. `test/sdo_reconciliation_test.cpp` checks `bootUpReopensUnmarked`. Image AB runs 829–835 cleared the mark but preserved the motion fence until reconciliation. |

### Integration

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| I01 | Fixed | Delayed settings and TPDO owner integration | `reports/prompt_45.md` item 3 checks partial writes, mismatches and recovery in `settings_owner` and `pdo_experiment`. Broader remapping keeps its P4 evidence gate. |
| I02 | Narrowed | Independent consumer and drive contrasts | `examples/fieldcore_consumer` and prompt 46 exercise the software boundary. P8 identifies synthetic prerequisites and pending binding, deferred-TX, late-reply and two-drive tests. No deployed FieldCore integration follows. |
| I03 | Fixed | Native package and documentation closure | Prompt 65 and `test/package_test.py` cover install, export and isolated consumers for the supported package. A passing package check gives no release or hardware status. |
| I04 | Fixed | Missing standalone typed reads | P1 covers signed 605D and P5 covers one-use U16 2301 and 2302, including wrong width, abort, timeout and atomic failure. `coverage.md` R13 counts 196 typed reads, 194 compact descriptors and 16 DEC-1 rows. |

### Changes during motion

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| F01 | Fixed | Record the five motion-change gates | `docs/reference/lichuan_objects.json` contains Q22–Q26. `docs/device_conflicts.md` lists the distinct unanswered questions. This closes the documentation task. |
| F02 | Narrowed | Measure a positive velocity change | Trial 52013 `31-velocity-change-node2/rx.txt` records the 60 rpm write and later matching feedback. The 9 December camera runs 082 and 084 also cover node 1. Settled rate accuracy and wider operating bounds remain open. |
| F03 | Fixed | Change a running velocity without extending its stop window | `Velocity.cpp` uses `checkChange` and `prepareVelocityChange` in the same context. `velocity_change_test.cpp` checks the original stop, atomic refusal and loss without replay. Admission still needs evidence. |
| F04 | Fixed | Expose a running velocity change by operation ID | `ProbeConsoleMotion.cpp` uses `motionForChange`. `motion_change_console_test.cpp` exercises valid changes, wrong IDs, a repeated change and zero or negative requests. |
| F05 | Narrowed | Determine the effect of bare writes and a falling trigger edge | `prompt_52_measurements.md` cases 1–4 and 8 and 9 December runs 102, 106, 130 and 134 found no lasting change to the running move. A short transient or later effect remains possible. |
| F06 | Narrowed | Measure same-endpoint immediate speed changes | `prompt_52_measurements.md` trial 52034 recorded 60 rpm after the fresh edge. The 9 December case 110 changed speed and reached the target but took about 1.5 s to decelerate with a 500 ms setting. |
| F07 | Narrowed | Determine whether changed motion can be stopped | `prompt_52_measurements.md` trials 52013 and 52034 show quick-stop settlement after velocity and position-speed changes. The 9 December run 078 ended unconfirmed and 082 later confirmed. Preserve both outcomes and verify timing by case. |
| F08 | Fixed | Implement same-direction absolute replacement with retained identities | `Position.cpp` uses `checkReplacement` and `replacementDirection` to check the original and the proposed extension. `move_change_console_test.cpp` checks both results. The relation cannot prove physical interruption. |
| F09 | Fixed | Expose position speed and retarget routes | `ProbeConsoleMotion.cpp` implements `requestReplacement`. `move_change_console_test.cpp` exercises speed, ramps, immediate and buffered retargets in `replacementRoutesRetainBothResults`. |
| F10 | Narrowed | Determine how new ramps affect an active move | The 10 December campaign record for runs 714 and 717 fits the original acceleration and deceleration despite acknowledged changes. These were mode 1 position tests. The 9 December mode 3 velocity changes address a different question. |
| F11 | Narrowed | Retarget a move to an endpoint ahead of current position | Trials 52028 and 52030 and 9 December runs 122 and 126 tested extensions. `Position.cpp` in `replacementDirection` explicitly excludes a shorter endpoint still ahead of the shaft. |
| F12 | Fixed | Provide bounded motion-change experiments in Python | `scripts/s2_bench.py` registers separate position-change and velocity-change plans, validates the requested case and requires a planned stop. `position_change_test.cpp` exercises each case and stop behavior after failure. |
| F13 | Open | Qualify the finished change routes across the intended range | `prompt_52.md` separates experimental trials from repeatability. The unexplained 1.5 s deceleration is 9 December run 110 in position mode. It is separate from the mode 3 rate tests and from ramp runs 714 and 717. |
| F14 | Narrowed | Determine buffered set-point behavior | `prompt_52_measurements.md` trial 52030 stopped during the second curve. The later 9 December run 126 reached both targets in sequence. Neither trial establishes full-buffer behavior, queue depth or retirement under loss. |
| F15 | Fixed | Reject relative changes, reversal and zero during motion | `Position.cpp` checks relative requests and reversal before replacement. `Velocity.cpp` checks the native direction. `velocity_change_test.cpp` covers atomic refusal and polarity. This restriction applies to changes during a run. |
| F16 | Open | Deliver moving changes by RPDO | `docs/prompts/driver/24_sync.md` still requires remote buffering and withdrawal evidence. In `20261217-clocked/README.md`, Shutdown took effect without another SYNC. Neither trial sent a moving change. |

### Multiple axes

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| M01 | Fixed | Arm two finite moves through one owner | The paired record fixed the two-arming timing problem. `2026-11-16_hil_campaign.md` reports HM1, HM2 and HM5 on b7033c12. `prompt_73.md` records another overlapping pair. Fault injection remains separate. |
| M02 | Narrowed | Qualify group stops with independent outcomes | `group_stop_test.cpp` covers refusal, loss and pressure. The 17 November HM3 retest in `2026-11-16_hil_campaign.md` reports both second stops observed after `db4e5f3e`. `prompt_73.md` confirms another pair. HM4 remains open. |
| M03 | Fixed | Keep console attachments and stop slots independent | `multi_axis_console_test.cpp` checks `independentStopAndSelection`, `groupHasIndependentOutputAndResults` and captured-axis changes, including selection switches while both axes run. |
| M04 | Fixed | Make adapter capacity a compile-time contract | `test/capacity_test.cpp` and `capacity_mismatch.cmake` check configuration compatibility. `prompt_53.md` records native builds for 1, 2, 8 and 32. Board loading is B06. |
| M05 | Fixed | Share session storage without losing earlier operation evidence | `adapters/owner/LichuanAxisSession.h` limits `MotionStorage` to home and velocity. `prompt_53_sessions.md` describes cross-kind lifetime tests and why stop, enable and clear need separate evidence. |
| M06 | Fixed | Prevent registered sessions from sharing producer identities | `examples/common/ProbeApp.cpp` uses `producerFor` to adopt a matching read reservation and exclude producers held by other bindings. `prompt_53.md` records reopen and registration checks. |
| M07 | Narrowed | Measure skew for independently requested starts | `20261217-pair/README.md` distinguishes the 219.108 ms host interval from about 0.23 s between observed shaft starts. One pair includes console and admission delays. Wire timing and synchronous start skew remain unmeasured. |
| M08 | Open | Establish multi-axis TPDO provenance | `20261208-attended/README.md` run 033 counts both node streams. The two identifiers establish separate routes. Reused identifiers need independent retirement under Q17 and cycle association remains unproven under Q27. |
| M09 | Narrowed | Establish controlword-only RPDO behavior | The 10 December campaign records mapping and asynchronous response for node 1. The 17 December clocked trials changed state without another SYNC. Neither establishes pending-command withdrawal, precise processing time or common motion start. |
| M10 | Narrowed | Establish SYNC configuration and specimen response | `prompt_51.md` records the SYNC identifier and eight transmission types plus short type-1 trials. Later two-node captures support those fixtures. The reported counts cannot identify a particular SYNC as the sample source. |
| M11 | Narrowed | Persist paired reservations and enforce campaign limits | `scripts/s2_bench.py` in `reserve_pair` checks trial history and records four effects with a flushed, synced append. Numeric caps depend on `self.caps`. `paired_motion.py` makes `--motion-caps` optional. |
| M12 | Open | Decide group response to one axis fault | `group_stop_test.cpp` exercises `faultAndOrdinaryPressure` and independent results. HM9 still needs fault evidence. Automatic group action is an application decision outside the tested explicit request. |
| M13 | Narrowed | Sustain synchronous TPDO capture at 10 ms | `prompt_54.md` records the missed deadline at 42988 slots. `prompt_56.md` and 8 December run 033 later recorded 180000 reports per node over 30 minutes. Actual wire order and sampling phase remain open. |
| M14 | Narrowed | Measure the effect of NMT Stop during motion | `2026-11-16_hil_campaign.md` M14 reports continued motion in four 6 and 30 rpm trials until a separate SDO stop. These were controller observations on one firmware. They provide no basis for treating NMT Stop as a motor stop. |
| M15 | Open | Qualify a wired stop using DI functions 5 and 6 | `prompt_62.md` stage C and `prompt_69.md` separate host line supervision from physical trips. Fitted pin behavior, polarity, response under load, failed-clock handling and rearm still require verification. |
| M16 | Open | Qualify a shared quick-stop RPDO | The 10 December campaign runs 338–342 cover one enabled stationary node. `24_sync.md` requires a separate decision for shared routing. Moving behavior, per-axis settlement and stop skew remain unmeasured. |

### Storage

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| B01 | Fixed | Apply reviewed S2 memory settings | `examples/s2_bench/sdkconfig.defaults` selects size optimization without PSRAM. `prompt_53_storage.md` B01 compares builds and `prompt_54.md` records observed heap and stack on the tested images. |
| B02 | Fixed | Share mutually exclusive bench records | `examples/s2_bench/BenchHeap.h` tracks one `BenchArena` occupant. `prompt_53_storage.md` B02 describes acquisition and route record placement while keeping controller and fault history alive separately. |
| B03 | Narrowed | Estimate savings from overlapping operation contexts | `prompt_53_sessions.md` B03 measured 3312 bytes saved per Xtensa axis at that revision. `MotionStorage` still shares only home and velocity. The larger projection assumed incompatible lifetimes. |
| B04 | Open | Reduce trace completion copies and PDO allocation | `adapters/owner/CanBusTypes.h` retains terminal completions beyond result release. Compare that lifetime and actual `PdoRoute` allocation before crediting historical savings. The 1784-byte free-heap observation does not measure either change. |
| B05 | Open | Reduce binding and provenance copies | `profiles/lichuan_c/Reads.h` retains the full binding in `ReadProvenance` and a frozen target in `ReadContext`. Any reduction requires stale-evidence and lifetime checks plus measurements against the same build. |
| B06 | Open | Establish usable axis count on the board | `20261217-clocked/README.md` runs 1060–1071 show one startup attachment and two stationary witnesses with 1784 bytes free. Determine contiguous heap, stack and service gaps under the intended load before assigning a maximum. |

### Bench sequence

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| O1 | Open | Fresh two-node baseline | `reports/prompt_77.md` and P6 require a fresh cold baseline with identity, input assignments, limits and release state for each test. Earlier snapshots cannot establish present conditions. |
| O2 | Open | Held-input behavior | P6 separates the DI1, DI2 and DI0 cases. The DI3 inversion result and raw 60FD do not settle travel direction, a mid-run assertion or recovery. |
| O3 | Open | Wiring and broken-wire interpretation | EN86 p. 7 and P6 identify wiring facts to record. A manual drawing and an unused terminal establish neither fixture polarity nor behavior on a broken wire. |
| O4 | Open | Wired limits, home and soft-limit activation | P6 requires separate evidence for methods 17, 18, 24 and 29. Selector 2202 readback in trials 604–607 cannot establish a home or either 607D order. |

### Tooling

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| T01 | Fixed | Native test and packaging infrastructure | `test/CMakeLists.txt`, `scripts/verify.py` and `test/package_test.py` register the proofs and installed consumers. Planning integrity by itself compiles nothing. |
| T02 | Narrowed | Local tools unavailable | The ESP-IDF environment must be activated. The S2 and S3 results below supersede the Windows pipe errors for this checkout. MSVC is outside the required matrix. This run makes no sanitizer claim. |
| T03 | Fixed | Strict documentation version and warnings | `scripts/verify.py::doxygen_matches` checks 1.13.2 and `check_documentation` checks actual XML. The pin is a maintained gate. |
| T04 | Narrowed | S2, S3 and P4 platform coverage | `verification.md` distinguishes S2 IDF bench and S3 IDF/Arduino from S2 Arduino and P4. A silent submission gate or component link cannot establish electrical silence or P4 controller retirement. |
| T05 | Narrowed | Planning validator too slow on Windows | P1 records the timeouts and batched checks in `34eee15a`. The current validator passed in about 79 s with the original 240 s limit. A separate repository fixture timeout is recorded below. |

### Hardware

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| H01 | Narrowed | Two-drive connection qualification | `reports/2026-11-02_s2_live_connection.md` records two 20-upload plans at 1 Mbit/s. That establishes connectivity on that fixture only. H04 and H05 remain independent. |
| H02 | Open | Electrical, load and endurance qualification | Prompt 48 and the November action sessions measured finite loads and stack minima. No sustained worst case, independent stopping response or installation thermal envelope follows. |
| H03 | Narrowed | Packet experiments outstanding | The 4 November record includes counter zero 323 and DI settings. December run 064 adds node 2 shaft evidence. Phase current, DO measurements and the LED around history reads remain separate gaps. |
| H04 | Open | Remote drain and serial-loss attribution | `reports/prompt_55.md` accepts conditional reuse. The S2 cannot independently witness its own transmissions. The 6 November FIFO accounting located loss downstream of acceptance without identifying the failing link. |
| H05 | Open | Fixture record incomplete | `hardware_bench.md` and Q19 still need the exact supply label, board revision, cable and measured termination. Nominal ranges cannot fill in the fixture record. |

## Historical findings

The [2 November audit](PROMPTSET_AUDIT.md) and its
[15 November disposition](2026-11-15_auditor_disposition.md) used
hyphenated IDs. The source skipped D-18. These IDs are independent of
the backlog. The test or report locator in each row is relative to that
source, the checkout or the named sibling.

### Core API

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| A-01 | Fixed | The rate helper only produced increments for an RPM destination | EN86 pp. 11 and 13 give rpm. `src/Axis.cpp` now selects the destination in `rateConversion`. `test/axis_test.cpp` checks 5 rpm versus 16000 increments/min in `nativeRateDestination`. No incorrect wire write was shown. |
| A-02 | Fixed | Sending motion setup through settings invalidated the prepared target | `Settings.cpp` still advances the generation in `noteDriverTransmission`. `Position.cpp` uses `retireMotionParameters` in `noteMoveTransmission` instead. `test/settings_write_test.cpp` checks snapshot withdrawal in `moveParameterRetirement`. |
| A-03 | Fixed | Motion could not decode a statusword independently | `State.cpp` exposes `interpretStatusword` to velocity and homing. `test/drive_state_test.cpp` checks layouts in `statuswordValueDecoder`. The combined getter still requires both observation blocks. |
| A-04 | Fixed | Settings and stop duplicated controlword acknowledgement checks | `ProfileEvidence.h` shares `acknowledgedControlWrite` and `AxisReservation` across operations. `Position.cpp` checks idle evidence in `checkState`. `Actions.cpp` permits running stops in `validateStop`. |
| A-05 | Fixed | Wrapped targets bypassed the selected reference policy | At `c329c7e` only relative requests tested the mask. `src/Axis.cpp` now checks both in `preparePosition`. `test/axis_test.cpp` rejects a queued witness under actual-only policy in `wrappedRequestsHonorBasisPolicy`. |
| A-06 | Fixed | Refused PDO templates returned a null message | `scripts/generate_lichuan_objects.py` and generated `Pdo.h` return static text in `pdoTemplate`. `test/pdo_observations_test.cpp` checks the message and unchanged output in `templateRefusalHasAMessage`. |
| A-07 | Fixed | Losing correlation left earlier read blocks publishable | `Reads.cpp` invalidates the context on `CORRELATION_LOST` in `advanceRead`. `test/reads_test.cpp` checks that the ERRORS getter fails while earlier bytes remain in `lostCorrelationWithdrawsButKeepsHistory`. |
| A-08 | Fixed | Early service timeouts appeared as overall deadlines | `ProfileEvidence.h` maps an early timeout to `SERVICE_TIMEOUT` in `readOutcome`. `test/stop_action_test.cpp` checks unsent, uncertain and at-cutoff action outcomes in `commandServiceTimeoutIsNotTheDeadline`. |
| A-09 | Fixed | A witness beyond a soft limit prevented inward recovery | The axis contract at `c329c7e` required this refusal. Under DEC-6, `src/Axis.cpp` checks native witness bounds and both endpoints. `test/axis_test.cpp` accepts 1005 to 995 and rejects 1005 to 1001 in `softLimitRecovery`. |
| A-10 | Fixed | Multiple operations duplicated SDO terminal validation | `src/canopen/SdoEvidence.h` shares work identity and upload/download checks across reads, settings and actions. `test/sdo_evidence_test.cpp` covers `workIdentity`, `terminalChecks` and empty ranges in `overlapBehavior`. |
| A-11 | Fixed | The old stop preparation frame exceeded the task allocation | The 8608-byte compiler frame exceeded 8192 bytes before firmware called it. `Actions.cpp` now validates before constructing in place in `publishStop`. `scripts/check_stack.py` limits frames to 2048 and known chains to 8192 bytes. The earlier 6144-byte chain limit and runtime records apply to older images. |
| A-12 | Fixed | Driver read groups repeated address plans and getter checks | `DriverReads.cpp` maps groups and kinds through `groupPlan`. `Reads.cpp` and `Tuning.cpp` use `beginGet`. Settings reads also consult the shared plan. Typed field mapping remains operation-specific. |
| A-13 | Fixed | Axis conversion duplicated polarity and endpoint handling | `src/Axis.cpp` shares `mechanicalUnits` for displacement and increment rates and `finishPrepared` for exact and approximate targets. `test/axis_test.cpp` exercises `wrappedRadianIntervals` and `wrappedFloatRoundingReversal`. |
| A-14 | Narrowed | The selected wrapped direction lacked an explicit field | The historical exact nonzero cases retained direction through displacement. `src/Axis.cpp` now stores `nativeDirectionPositive` in `finishPrepared` for both paths. `test/move_angle_test.cpp` checks both polarities. Equal orientation remains a separate S03 defect. |
| A-15 | Fixed | The axis header identified only one epoch writer | `include/MotorControlCAN/Axis.h` now names origin, invalidation and settings effects beside `configureAxis`. `test/axis_test.cpp` exercises the epoch changes in `configurationAndReferenceEpochs`. |
| A-16 | Fixed | The convenience header omitted portable API declarations | `include/MotorControlCAN/MotorControlCAN.h` includes the old omissions, discovery and SYNC and explicitly excludes profile headers. `test/core_test.cpp` uses discovery with only this library include. |
| A-17 | Fixed | Public descriptors and comments exposed prompt assignments | At `c329c7e`, `Types.h` contained `ownerPrompt`. The generator and public `ObjectDescriptor` now omit it. `docs/reports/prompt_49.md` records migration and `test/objects_test.cpp` checks object policy. |
| A-18 | Fixed | Freshness code and a literal readback offset obscured ownership | `src/canopen/PdoState.cpp` defines `pdoFreshness`. `Settings.cpp` derives `READBACK_STEP_OFFSET` from storage and uses it in both `nextDriver` and `advanceDriver`. |
| A-19 | Narrowed | Meaning of transmission types 252 and 253 | [CiA 301 v4.2.0, Table 68](https://blog.mbedded.ninja/misc/can-protocol/cia-301-canopen-specification-document.pdf#page=131) reserves them for RPDO. [Table 72](https://blog.mbedded.ninja/misc/can-protocol/cia-301-canopen-specification-document.pdf#page=138) assigns RTR-only TPDOs. `Pdo.cpp` now reports the supported set. `test/pdo_codec_test.cpp` checks all 256 codes. |
| A-20 | Fixed | A short freshness window could rule out a complete stop observation | `Actions.cpp` checks nonzero limits against five service budgets in `stopOptionsValid`. Velocity standstill needs seven. `test/stop_action_test.cpp` rejects age 1 in `unsupportedPrerequisitesAreAtomic`. Actual scheduling gaps can still expire evidence. |

### Owner and adapter

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| C-01 | Fixed | Losing a trigger reply blocked stop admission on that route | `CanBusOwner.cpp` admits a separate best-effort stop and `SdoClient.cpp` limits it to `6040 = 000B`. `test/can_bus_recovery_test.cpp` preserves both uncertainties in `stopAfterLostTriggerStaysUnqualified`. Local TX must still retire. |
| C-02 | Fixed | Urgent work shared a deadline and result slot across stops | `CanBusOwner.cpp` provides `beginUrgentOperation`, `findSequence` and reuse of idle invalidated reservations. `test/can_bus_recovery_test.cpp` exercises `urgentSlotsBelongToTheirAxes`. Each channel still has one urgent slot. |
| C-03 | Narrowed | Arbitration loss as a possible quarantine trigger | At `c329c7e` a failed TX report could quarantine. The physical arbitration trigger was inferred. `IdfTwaiDriver.cpp` now sets `fail_retry_cnt=-1`. `test/twai_adapter_test.cpp` models one submission in `arbitrationLossThenSuccessIsOneSubmission`. |
| C-04 | Fixed | RX arriving during TX promotion could quarantine an unsent request | `IdfTwaiDriver.cpp` returns `DEFERRED` from `submit` for pending RX. `TwaiAdapter.cpp` restores the queued state in `promote`. The fake exercises `rxInterruptDuringPromotionDefersWithoutQuarantine` in `test/twai_adapter_test.cpp`. |
| C-05 | Narrowed | Matched abort and permanent quarantine | `SdoClient.cpp` exempts clean matched aborts in `finish`. `test/can_bus_recovery_test.cpp` distinguishes `absentObjectAbortLeavesRouteOpen` from `abortOnLiveFrameQuarantines`. Reopening remains conditional on the configured reuse policy and Q18 assumptions. |
| C-06 | Fixed | Diagnostic overflow cancelled an SDO already in flight | `CanBusOwner.h` reserves 24 trace entries. `examples/common/DeviceEvidence.cpp` checks `mayHaveTransmitted` before cancellation. `test/device_evidence_test.cpp` covers both settlement and withdrawal in its two trace overflow cases. |
| C-07 | Narrowed | A reply could arrive before the local TX report and delay urgent work | `FirmwareProbe.cpp` polls before owner service. Completion after that poll still inhibits admission until retirement. `test/twai_adapter_test.cpp` reproduces the one-turn window in `sameTickReplyOvertakesTxDoneAndBlocksUrgentForOneTurn` and preserves the original terminal. |
| C-08 | Fixed | Reusing the bus owner required copying example code | `adapters/owner/CanBusOwner.cpp` now lives outside examples. `packaging/bus/README.md` lists the optional `CanBusOwner` component, its CANopenNode dependency and a consumer. The application still owns setup. |
| C-09 | Fixed | The transport could submit only SDO frames | `adapters/owner/CanBusOwner.cpp` now implements `admitNmt`, `admitSync` and `admitRpdo`. `test/firmware_probe_test.cpp` exercises `dispatchAdmittedHandsOffRpdo` and `dispatchAdmittedHandsOffNmtAndSync`. The November SDO/NMT description is incomplete today. |
| C-10 | Narrowed | The probe serialized operations and collapsed admission reasons | `examples/common/ProbeApp.cpp` registers sessions in `openAxis`. `test/axis_session_test.cpp` covers `twoNodePressure`. The probe read path at lines 560–563 still maps refusals other than `RESULTS_FULL` to `INVALIDATED`. |
| C-11 | Narrowed | Similar owner test fixtures all required the same edits | `test/support/OwnerRig.h` shares routes, budgets and `WireBase`. Recovery and health tests keep distinct fakes. The original line count measured similar setup and did not establish interchangeable behavior. |
| C-12 | Fixed | The owner duplicated peer checks and admission bookkeeping | `CanBusOwner.cpp` shares `peersResolved` and `countAdmission`. `CanBusTypes.h` separates values and `OwnerCounters.h` supplies `EnteredScope`. Similar helper names outside this owner do not establish another defect. |
| C-13 | Fixed | Firmware reported application and evidence failures as clock faults | `examples/common/FirmwareProbe.cpp` distinguishes CLOCK, APPLICATION and EVIDENCE in `service`. `EspProbeMain.cpp` reports the reason. `test/firmware_probe_test.cpp` exercises `failureReportsTheRealReason`. |
| C-14 | Narrowed | Classical DLC 9–15 could trigger RX loss and quarantine | The old callback dropped those codes if presented. `IdfTwaiDriver.cpp` now clamps them to eight in `onRx` and preserves empty RTR payloads. `test/twai_driver_test.cpp` covers all codes in `classicalDlcAndFramingReachOwnerStorage`. SDK FIFO behavior remains unmeasured here. |
| C-15 | Open | The deployed task needs runtime stack measurements | `examples/common/EspProbeMain.h` now allocates 16384 bytes. `examples/common/EspCanRuntime.cpp` samples task minima. S2 trials 213 and 413 recorded 7024 and 6992 bytes free on earlier images. Measure the selected image under load before claiming margin. |
| C-16 | Fixed | The confirmed stop path refused the acknowledged position trigger | `Actions.cpp` admits the four trigger words through `stopPredecessorAllowed` and checks modes in `validateStop`. `test/axis_session_test.cpp` exercises `triggerPollThenStop`. Q12 still limits physical conclusions for unmeasured transitions. |
| C-17 | Fixed | Cancelling every poll before stop could quarantine the route | `docs/stop_actions.md` at `c329c7e` instructed cancellation of all pending work. `CanBusOwner.cpp` now cancels only unsubmitted work in `beginUrgentOperation`. `test/axis_session_test.cpp` exercises lost replies in `lostPollWhileStopWaits`. |
| C-18 | Fixed | An idle interval aged out the acknowledged stop predecessor | `Actions.cpp` checks predecessor identity independently of read age in `validateStop`. `test/stop_action_test.cpp` accepts an old acknowledgement with fresh state and rejects expired state in `freshnessAndStepExhaustion`. |
| C-19 | Narrowed | A copied enable word could pass after an intervening trigger | The pure preparation call relies on caller provenance. `adapters/owner/LichuanAxisSession.cpp` suspends evidence in `admitWork` and checks restoration in `takeTerminal`, including owned parameter writes. `test/axis_session_test.cpp` covers `withdrawnHistoryStaysWithdrawn`. |
| C-20 | Fixed | A stalled frame caused a second unsent axis to be quarantined | `TwaiAdapter.cpp` calls `holdHandoff` until submission and `noteSubmitted` on promotion. `test/twai_adapter_test.cpp` checks an unsent timeout and open second route in `pendingFrameDoesNotQuarantineAHealthyAxis`. The shared bus can still stall. |

### Manuals and profile

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| D-01 | Fixed | Position setup preceded mode and enable checks in prompt 33 | EN86 and ZH86 p12 put setup after enable. In `src/profiles/lichuan_c/Position.cpp`, `checkMove` requires an acknowledged 000F and `checkState` checks fresh mode 1 and enabled status before setup. |
| D-02 | Narrowed | A missing home-to-move sequence would force a hidden enable or a stall | EN86 pp12–15 omit the energized transition. `Homing.cpp` function `check` refuses missing enabled mode 6. `Actions.cpp` function `prepareModeSelect` rejects a direct enabled 6→1 change. A witnessed post-home transition remains open. |
| D-03 | Fixed | Sharing position rearm with homing could interrupt the search | ZH86 pp12, 15 distinguish a position start from a falling-edge homing interrupt. `test/homing_test.cpp` case `methodsAndReference` checks no position rearm. Derived stops still need predecessor-specific evidence. |
| D-04 | Fixed | Proposed initial uploads exceeded the accepted read set | Archived prompt 47 now starts passively. `examples/common/DeviceEvidence.cpp` function `start` checks DEC-1 or separate experiment review. `Reads.cpp` gates probes. Q20 remains open for read effects. |
| D-05 | Incorrect | D-05 headline excludes all communication entries except PDO maps from the manual | EN86 pp15–16 also include 1000, 1009 and 100A. The listed error, heartbeat, identity record, server and PDO communication entries such as 1017 and 1200 are EDS-only. The 6 November NMT traces establish specimen behavior. |
| D-06 | Fixed | All OFF was said to select the 2203 value | EN86 pp. 9–10 and 18 describe a user-defined setting and a stored word. This review corrects the dipState comment in `Communication.h`. P3 saw a heartbeat at 5 without establishing peer identity or switch precedence. |
| D-07 | Narrowed | The supply conflict included a third range in the artwork | C19 lists two textual ranges. The ledger introduction already directs readers to Q19 for the third range in the EN86 and ZH86 p. 4 artwork. The manufacturer page agrees with the panel. None establishes a fixture rating. |
| D-08 | Fixed | OP86 was being counted as independent evidence | OP86 and OP57 pp5–14 rendered identically at 60 dpi. C18 now records the duplication. OP86 p7 describes paired 60FE bits 16–18 for user outputs. The CL86-C mask behavior remains unverified. |
| D-09 | Incorrect | A shaft locked at boot contradicts later software enable | OP86 pp5 and 9 describe holding and enabling separately. The 3 November attended report records holding before any command on both specimens. Archived prompt 47 now distinguishes those facts. Other boot states require observation. |
| D-10 | Fixed | Save, restore and restart shared ambiguous terminology | EN86 p18 gives 2300 values 2 for save and 1 for factory restore. `Persistence.h` separates both intents. `test/persistence_test.cpp` case `postCycleReapplicationIsNotSurvival` distinguishes later host writes from retained values. |
| D-11 | Fixed | The save workflow might assume a restart or automatic return to zero | EN86 p15 specifies a manual zero for 2302. `Persistence.h` keeps 2300 rearm and restart unknown. P3 cold reads confirm selected fields only. Durable completion, the full saved set and endurance remain open. |
| D-12 | Fixed | Permissive parameter ranges might admit zero-speed or zero-ramp motion | EN86 pp11, 13 include zero. `Position.cpp` checks speed and ramps in `checkMove`. `Velocity.cpp` and `Homing.cpp` reject zero rates and ramps before motion. Zero semantics remain unknown. |
| D-13 | Fixed | Mode-specific setup could reuse stale shared ramps | EN86 pp11, 13 share 6083/6084. `noteMoveTransmission`, `noteVelocityTransmission` and `noteHomeTransmission` call `Settings.cpp` function `retireMotionParameters` for supplied retained snapshots. Each operation owns its setup. |
| D-14 | Fixed | The direction setting was absent from homing prerequisites | `Homing.cpp` checks fresh 2200 against `directionRaw`. `test/homing_test.cpp` case `validation` rejects mismatch. EN86 p18 gives no CAN-to-shaft direction rule. Physical direction remains configuration-specific. |
| D-15 | Fixed | Homing lacked concrete switch admission rules | `Homing.cpp` functions `functionFor` and `inputsReady` require one wired, inactive assigned switch and use 2101. Mapping EN86 p8 functions to pp13–14 methods is host policy. The 60FD layout remains unknown. |
| D-16 | Unsupported | A qualified status layout implies that bit 15 varies between manuals | EN86 and ZH86 p12 agree on bit 15 and differ on other fields. `State.cpp` function `interpretStatusword` shares bit 15 and limits bit 12 to EN86. `Position.cpp` function `finishCycle` also requires fresh acceptance and completion. |
| D-17 | Fixed | Missing release instructions and the admission gate | Prompt 57 and `Actions.cpp::prepareRelease` supply the measured table. This review removes the old D-17 gate from `api_cli_mapping.md`. P1 run 088 remains uncertain. |
| D-19 | Fixed | Encoder counts or subdivision could be taken as universal command scale | Archived prompt 34 requires Q04 evidence. EN86 pp3, 11, 18 give encoder and subdivision facts separately. `test/position_parameters_test.cpp` case `nativeRangesAndQuantization` covers the ±1000000 target bound. |
| D-20 | Fixed | The unnamed homing example uses wrong widths and an excessive ramp | Archived prompt 36 identifies `SRT_OpenCan.cpp` lines 146–152. EN86 pp13, 17 and EDS agree on one byte for 6098 despite C22 signedness conflict. `test/homing_test.cpp` rejects two-byte work and 5000 ms. |
| D-21 | Open | The homing offset lacks a documented application sequence | EN86 p13 lists signed 607C within ±1000000. Page 15 omits it from setup. `Homing.cpp` checks an exact qualified offset. Its coordinate basis, application point and resulting physical reference still need P6 evidence. |
| D-22 | Fixed | Motion counterexamples mixed SRT code and manual conflicts | `SRT_OpenCan.cpp` lines 94–109, 131 scale ramp times, request immediate updates and collapse timeout to false. EN86 p12 documents 63/127 as immediate. Archived prompt 45 separates the 6061 translation and generic stop-object assumptions from SRT. |
| D-23 | Fixed | Conflicting output addresses left only trial writes to identify the map | ZH86 p19 agrees with EDS 2400 subindices 0C–0F. EN86 pp8, 18 differ. Trials 608 and 609 read 0,1,0,0 there. Those reads establish neither the electrical mapping nor write permission. |
| D-24 | Fixed | Generic heartbeat and PDO timer units could be treated as vendor measurements | EDS 1017 supplies no unit. P3 runs 247 and 922 show roughly one-second processing intervals for 1000. The 6 November PDO report separately fits event periods to raw plus 1 ms for three settings. Inhibit remains unqualified. |
| D-25 | Decision | Writable EDS flags should be overridden for the default SDO routes | EDS 1200 subindices 1 and 2 say RW. `Reads.cpp` includes them in configuration uploads. `Communication.h` exposes no corresponding setter. Keeping the service path fixed avoids an unverified route change. |
| D-26 | Fixed | The FF05 reset class was described as a documented code match | EN86 p16 gives the code and p20 gives LED classes without codes. `Actions.cpp` now labels the link inferred. `test/alarm_clear_test.cpp` case `staleCodeWithLaterIncident` preserves unresolved incident identity. |
| D-27 | Fixed | A missing final zero could prevent a later 2301 reset | EN86 p18 defines 0 and 1 without an edge condition. `Actions.cpp` function `oneMayRemain` preserves uncertainty. `test/alarm_clear_test.cpp` covers failed prefixes. No evidence establishes what another 1 would do. |
| D-28 | Fixed | Wiring labels were liable to be mistaken for default functions | Q19 separates EN86 p7 from p8. DI3, DO1 and DO2 default to zero in that table. Input functions 4–6 still need independent electrical and drive-response evidence. |
| D-29 | Fixed | Limit wording, error access and creep labels needed correction | Q19 records ZH86 pp8, 19 negative versus reverse, p16 RW for 603F against EDS RO and p13 creep time in rpm versus speed in the procedure. C07 cites only the English RW row. No encoding change follows. |

### Assignments

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| G-01 | Fixed | Q17 blocked the software candidate through prompt 38 | In `c329c7e`, 18 was an ancestor of 49 and 50. Recomputing `docs/prompts/archive/v2/SEQUENCE.json` shows 38 now needs 24 and 37 only. P4 retains the PDO evidence gates. |
| G-02 | Fixed | Starting dependent work and claiming completion used conflicting rules | The old README required satisfied prerequisites while COMMON allowed verified portions. `docs/prompts/COMMON.md` now separates usable artifacts, owned work and inherited gates. Packet 1 records the reassessments. |
| G-03 | Narrowed | Evidence could arrive too late for motion work | Prompt 47 followed 44–46, but `c329c7e` COMMON line 38 already allowed isolated prompt 29 experiments. Archived prompts 31–36 identify that route. Current COMMON keeps evidence acquisition independent. |
| G-04 | Fixed | S3 firmware excluded the S2 fixture | The old `IdfTwaiDriver.cpp` rejected S2 at compile time. `examples/common/EspProbePlatform.cpp` now uses UART0 on S2 and `EspProbeMain.cpp` selects core 0. `docs/firmware_examples.md` retains Arduino S2 and electrical limits. |
| G-05 | Fixed | Stop and enable needed a shared action lifecycle | Already resolved in `1cb0d54` for stop. `src/profiles/lichuan_c/Actions.cpp` now implements `prepareStop`, `prepareEnable` and `prepareRelease` on one `ActionContext`. |
| G-06 | Fixed | Discovery lacked an eligible upload and exhausted unresolved slots | Old `Reads.cpp` rejected the unqualified probe. `docs/commissioning.md` now bounds scans to configured slots and keeps the device-type upload effect unknown. `discovery_scan_test.cpp` tests two silent targets in `permanentSlotsAndSilence`. |
| G-07 | Narrowed | All 101 read rows lacked owners | `docs/reference/lichuan_objects.json` already assigned 101 rows to 38. Its instructions left readback unclear. The ledger moved 12 rows to operations and kept 89 with 38, exercised by `communication_test.cpp` in `allRowsThroughOwner`. |
| G-08 | Fixed | CLI assignment and capability visibility were ambiguous | `docs/api_cli_mapping.md` assigns local diagnostics to 40, selection to 41 and motion intent to 42. `examples/common/ProbeConsole.cpp` shares dispatch. Capability reporting can explain a gate without exposing a callable command. |
| G-09 | Fixed | Exit criteria could erase partial work or demand gated examples | Archived prompt 36 step 6 preserves Partial, 45 lists conditional exits and 49 step 1 checks rejection of gated operations. These changes preserve outstanding evidence requirements. |
| G-10 | Fixed | Coverage checks and home offset had unclear ownership | `docs/reports/prompt_36_coverage.md` assigns the six homing reads including `607C`. Prompt 46 delivered `scripts/check_lichuan_operations.py`, which archived 49 and 50 reuse. |
| G-11 | Fixed | Package checks assumed a selectable Lichuan build | `docs/architecture.md` describes the combined target. `test/installed_consumer/CMakeLists.txt` builds `core.cpp` with common headers and a separate profile consumer. Neither needs a profile selection switch. |
| G-12 | Fixed | Guide and coverage filenames disagreed | `docs/architecture_plan.md` now names `runners.md` and `commissioning.md` and separates `reference/lichuan_generated.md`, `api_cli_mapping.md` and `coverage.md`. All five files exist. |
| G-13 | Fixed | Deadline wording disagreed at equality | `docs/prompts/CONVENTIONS.md` section 3 matches `Reads.cpp` in `advanceRead` and `Actions.cpp` in `advanceAction`. A specified operation deadline expires at processing time when `now >= deadlineUs`, even for earlier capture. |
| G-14 | Fixed | Missing acknowledgement and native completion contrasts straddled two prompts | `docs/prompts/MULTIDRIVE.md` rows 45–46 separate lost CANopen replies from protocols lacking acknowledgement and from native trajectory completion. `docs/reports/prompt_46.md` records the software fixtures. |

### Documentation

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| N-01 | Fixed | Planning-only introductions hid implemented code and verification | `c329c7e` AGENTS line 26 described only a promptset. `docs/architecture.md` and `docs/prompts/CONVENTIONS.md` section 7 now identify the installed driver, examples and verifier. Device qualification is tracked separately. |
| N-02 | Fixed | Old status history, start instructions and damaged text obscured progress | The original README line 106 pointed to prompt 1. `docs/prompts/driver/PROGRESS.md` gives current assignments and `scripts/check_promptset.py` rejects both known misdecoded sequences. Packet 1 records the preserved history. |
| N-03 | Fixed | The service guide assigned network decoding to future work | `docs/canopen_services.md` now matches `adapters/canopennode/SdoClient.cpp`. Its `receiveFrame` dispatches configured PDO and network traffic before SDO matching. |
| N-04 | Fixed | The owner guide overstated NMT routing and reachable streak clearing | The original stack exposed NMT before the owner did. `CanBusOwner.cpp` now has `admitNmt` and `transmitNmt`. `can_bus_health_test.cpp` checks clearing after a matched abort in `abortFailureThenIndependentRead`. |
| N-05 | Fixed | Architecture paths and root target contents were stale | `docs/architecture_plan.md` now places the console in common code, identifies the native entry and assigns the coverage checker. `docs/architecture.md` describes the common and Lichuan sources built together. |

### MotorControl-RS

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| R-01 | Fixed | The velocity brief mixed rate intent, ramps and deadline | RS ESS `Velocity.cpp` uses prerequisites and a deadline argument. CAN `src/profiles/lichuan_c/Velocity.cpp` takes `FiniteVelocityRequest`, `VelocityProfile` and a separate deadline. `velocity_test.cpp` covers duration and poll limits. |
| R-02 | Narrowed | A repeat runner might loop arbitrary mutations | Original prompt 44 requested a named scenario, without expressly authorizing repeated saves. RS `bench_repeat.py` compares setup policies. CAN `scripts/bench_repeat.py` limits `build_scenario` to 1–20 write and verify move pairs with one planned stop. |
| R-03 | Fixed | Campaign imports and cleanup ownership differed from RS | `scripts/bench_session.py` uses `probe.Console` in `run_recorded`. `bench_probe.py` imports the evidence helper. `bench_scenarios.py` preserves the primary failure and handles scenario cleanup in `Scenario.run`. |
| R-04 | Fixed | The shared console was assigned to the Arduino entry directory | Old prompt 40 step 1 named `probe_cli`. `examples/common/CMakeLists.txt` now builds `ProbeConsole.cpp` into the shared application used by native and firmware entries. |
| R-05 | Fixed | Persistence vocabulary omitted a separate verification step | RS ESS and CAN Lichuan `Persistence.h` both expose `prepareSave`, `prepareFactoryRestore`, `nextPersistence`, `advancePersistence` and `verifyPersistence`. CONVENTIONS section 3 separates application restoration from the drive command. |
| R-06 | Fixed | Specific RS additions lacked adoption decisions | `docs/audit/MOTORCONTROL_RS_AUDIT.md` records the November delta. `docs/api_cli_mapping.md` maps velocity and home reads, distinguishes qualification gates, and declines ESS start-speed and interrupt semantics for this drive. |
| R-07 | Narrowed | Discovery could omit checks or place scanning in the core | Prompt 37 already required inventory and a minimal probe. `include/MotorControlCAN/Discovery.h` exposes `discoveryProfileCount` and `examples/common/DiscoveryScan.cpp` calls `checkProbe`. RS enum spellings were never required for CAN. |
| R-08 | Narrowed | The angle brief lacked a concrete zero-distance rule | Prompt 34 depended on 33, which was to define the rule. RS ESS position preparation rejects zero travel after arithmetic. CAN `Position.cpp` checks effective displacement and revalidates the target. `move_angle_test.cpp` covers exact and rounded zero. |
| R-09 | Narrowed | RS parity vectors can inherit different defaults | Prompts 33 and 45 now require explicit fields. In `test/position_parameters_test.cpp`, `request` sets only generation and value. Initial absolute cases in `commonIntentVectorsAndOriginParity` still rely on CAN’s false `relative` default. RS defaults true. Assertions check the results. |
| R-10 | Narrowed | RS port and offline defaults could transfer to CAN | Original prompt 44 already required an explicit live port. `scripts/bench_session.py` and `bench_motion.py` default to quick. `bench_scenarios.py` owns `--list`. CAN `bench_probe.py` also supports its own offline plan and self-test. |
| R-11 | Unsupported | Trace was treated as a literal CLI command | Prompt 41 used a descriptive name and referred to the mapping, which already named the commands. `examples/common/ProbeConsole.cpp` registers `debug` and cached `load`. No missing trace command follows. |
| R-12 | Fixed | The alias rejection list was incomplete | `test/probe_console_test.cpp` rejects `profile ess_rs`, its enable form, `help advanced`, `stop direct` and `motor stop`. CONVENTIONS section 6 distinguishes the never-implemented motor prefix from removed aliases. |
| R-13 | Narrowed | RS wording suggested a later velocity timer start | Original prompt 35 step 3 already anchored duration to preparation. RS ESS and CAN Lichuan `Velocity.cpp` both set `stopDueUs` from the supplied preparation time. The ambiguity concerned RS commentary alone. |
| R-14 | Fixed | Stop recovery, escalation and cancellation lacked an RS comparison | `docs/api_cli_mapping.md` records the differences. RS `ProbeApp.cpp` holds an unsent stop for one recovery. CAN `ProbeMotion.cpp` allows only upward escalation in `requestStop`. `docs/stop_actions.md` distinguishes settlement from replay after an uncertain transmission. |

### Sibling comparisons

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| S-01 | Narrowed | I2C output conventions could conflict with atomic CAN preparation | Prompt 34 requested comparison only. MB85RC `readOnce` allows unspecified bytes and PCA9555 `readObservedState` returns valid pairs on failure. RS `Units.h` and CAN CONVENTIONS section 2 preserve conversion outputs. |
| S-02 | Narrowed | RTC cleanup might authorize motor recovery writes | Original prompts 35–36 requested comparison. Neither prescribed automatic motor writes. Archived 36 retains only separate failures from RV3032 `ConfigurationJobReport`. CAN stop and recovery require independent evidence. |
| S-03 | Narrowed | FieldCore reference publication could be misread as homing | FieldCore `MotorControl.h` lacks Home. `Rs485MotorModule.cpp` lines 582–610 can renew a reference on an opted-in read, contrary to blanket wording in `rs485_devices.md` line 47. `renewReadinessOnState` defaults off. Prompt 36 used this comparison for reference ownership. |
| S-04 | Narrowed | The sibling comparison implied retention of caller buffers | MB85RC `requestWrite` borrows through completion while RV3032 `startWriteUserRamJob` copies. Original prompt 33 asked for comparison. CAN CONVENTIONS section 2 already requires owned admitted data. |
| S-05 | Unsupported | Absence of current integration rules out a CAN need | The files establish no deployed CAN owner. They cannot establish future demand. Prompt 46 asked for a prospective suitability check. `docs/fieldcore_handoff.md` describes the example and the missing integration. |
| S-06 | Narrowed | FieldCore configuration ownership was equated with drive persistence | Original prompt 39 asked about ownership. FieldCore `Rs485MotorModule.cpp` in `applyRuntimeConfig` refuses address and baud changes and nonzero retries. It supplies no save or restore precedent. |
| S-07 | Narrowed | The HIL references implied one sensor framing and verdict model | Original prompt 43 expressly warned that conventions differ. ADS1115 `run_i2c_hil.py` distinguishes fixture evidence, PCA9555 checks dry-run before serial import and SHT3x checks live identity. CAN uses `bench_probe.py` for framing. |
| S-08 | Narrowed | A scanner analogy could confuse ACK with identity | Prompt 37 already excluded copying scan policy. FieldCore `Rs485Cli.cpp` bounds discovery to selected devices. CAN `DiscoveryScan.cpp` checks configured targets, and a probe alone cannot establish the drive model. |
| S-09 | Decision | Some sensor comparisons added little to motion review | Archived prompts 35 and 36 drop the broad analogies. Prompt 38 retains INA228 `invalidateHardwareState` for distinguishing desired and verified settings. This is a choice of reference material. |
| S-10 | Decision | Three CLI stages repeated a similar source review | Archived prompts 41 and 42 reuse prompt 40’s side-effect classes and completion shapes. `docs/prompts/COMMON.md` scopes refreshes to changed seams. The original repetition was a process cost. |
| S-11 | Narrowed | FieldCore lacked angle and velocity commands to copy | Old prompts 34 and 35 asked about snapshots and admission. FieldCore `MotorControl.h` defines Move, ReadState and UrgentStop. `Rs485MotorModule.cpp` in `startMotor` specifies native steps. Neither operation was a prerequisite for the comparison. |
| S-12 | Fixed | Historical sibling revisions and line anchors appeared current | `docs/audit/ECOSYSTEM_CONVENTIONS.md` and `CONVENTIONS_REAUDIT.md` label the old snapshots superseded. The cited FieldCore lines 54–56 are historical. Current `ownership.md` distinguishes ownership and workers at lines 40–52. |

### Design contrasts

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| X-01 | Fixed | Prototype types collided with public action types | In `c329c7e`, `Contracts.h` duplicated both action enums. Public `Capabilities.h`, `Native.h` and `ActionOperation.h` now own shared types. `experiments/api_ownership/Contracts.h` confines proof code to `ProofProfile`. |
| X-02 | Fixed | EPOS4 provenance still labelled remote-only | The EPFW and EPCOM bytes match their local-only entries in `maxon_epos4_canopen/SOURCES.json`. This review corrects `drive_contrasts.md`. Both files remain outside Git. |
| X-03 | Narrowed | Ramp tests compared labels instead of dimensions | The original test compared Lichuan and EPOS4 directly. It never required different default units between N5 and EPOS4. N5 p65 and EP rel13740 p236 support acceleration. `multidrive_contract_test.cpp` now exercises `convertAcceleration` and rejects time substitution. |
| X-04 | Fixed | A wide intent alone did not test narrower native storage | N5 pp349 and 412 distinguish signed 16-bit `6042` and 32-bit `60FF`. EP rel13740 p256 agrees on `60FF`. `independentScalesAndWideIntent` checks ±70000 conversion and narrowing rejection without promising speed. |
| X-05 | Narrowed | Scope of the float-native comparison | Old prompt 34 allowed float only where supported. N5 p370 specifies I32 target position. `move_angle_test.cpp` rejects a BINARY32 target at the finite integer boundary. Ledger C3 uses moteus for float representation. |
| X-06 | Fixed | Homing method contrasts lacked a ledger entry | `docs/reference/drive_contrasts.md` now marks the EPOS4 inference. Rel13740 p232 lists 17 and 18 and omits 24 and 29. N5 p84 uses 35 for current position while EP uses 37. The numbers remain profile-specific. |
| X-07 | Narrowed | Equal object numbers might imply identical persistence | Old prompt 39 already called commands vendor-specific. N5 p283 assigns `2300` to 32-bit NanoJ Control. `multidrive_contract_test.cpp` distinguishes the Lichuan 16-bit object. EP rel13740 supplies no equivalent entry at that index. |
| X-08 | Fixed | The fixture used motor settings as profile identity | N5 pp297–298 show current reduction at bit 3 and BLDC at bit 6. `motorKindsAndOptionalGeometry` now keeps one profile ID across both example bitfields and checks those bits separately. |
| X-09 | Narrowed | Ambiguity about combining extended data and RTR | Original MULTIDRIVE used alternatives and ledger C5–C7 already separated them. `multidrive_contract_test.cpp` covers VESC extended data, ODrive standard RTR and a moteus FD requirement rejected before Classical transmission. |
| X-10 | Fixed | The existing scale test omitted feedback conversion | `independentScalesAndWideIntent` now asserts 1536 feedback counts and `motorKindsAndOptionalGeometry` exercises wrapped preparation. N5 p64 conditions the 3600-unit angular example on 1-to-1 gearing. |
| X-11 | Fixed | EPOS4 was cited for differing command and feedback units | EP rel13740 pp221 and 234 give position units and increments. `docs/reference/drive_contrasts.md` C1b now uses N5 pp360–361 and 370 for encoder increments versus user position units and labels the numerical scales illustrative. |
| X-12 | Unsupported | Brake terminology implied electrical and holding brakes were equivalent | Old prompt 46 mentioned optional brake evidence without equating them. Ledger C11 and `multidrive_contract_test.cpp` now explicitly distinguish electrical braking from the abstract `holdingBrake` capability. |

### Recorded decisions

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| DEC-1 | Decision | Allow polling of a named set despite unknown read effects | `Reads.cpp` propagates `ACCEPTED_UNQUALIFIED` and `SdoClient.cpp` retains possible effects in `finish`. Q20 in `docs/device_conflicts.md` separates polling, bounded enable prerequisites and P5 single-use reads of 2301 and 2302. |
| DEC-2 | Decision | Permit an explicit unqualified stop after correlation loss | `SdoClient.cpp` restricts `validBestEffortStop` to `6040 = 000B` and reports `UNCONFIRMED_SENT`. `test/axis_session_test.cpp` checks `possibleWriteIsNeverResent`. One application submission can involve multiple controller attempts. |
| DEC-3 | Decision | Allow clean aborts and conditional route reopening | `SdoClient.cpp` provides `checkDrain` and `settleWithoutMarker`. `CanBusOwner.cpp` retires old reservations in `reopenSettledRoutes`. `docs/canopen_services.md` now describes automatic, marker-free and disabled reuse. A marker cannot exclude delayed duplicates under Q18. |
| DEC-4 | Decision | Let the CAN controller retry a submitted frame | `IdfTwaiDriver.cpp` selects `fail_retry_cnt=-1` in `start`, matching ESP-IDF 5.5.5 `esp_twai_onchip.h`. `test/twai_adapter_test.cpp` checks `noAckStaysActiveUntilRecoveryRetiresBothSlots`. A timeout cannot establish non-delivery. |
| DEC-5 | Decision | Distribute the owner separately from the portable core | `packaging/bus/README.md` describes the optional `MotorControlCAN::CanBusOwner` target with the pinned stack. The portable core remains independent of the application’s CAN controller. |
| DEC-6 | Decision | Permit recovery from a native witness outside soft limits | `src/Axis.cpp` enforces native witness bounds and requested and effective endpoint limits in `preparePosition` and `finishPrepared`. `test/axis_test.cpp` checks `softLimitRecoveryWrapped`. Physical path clearance remains external. |
| DEC-7 | Decision | Keep the EPOS4 reference outside Git | The 5 December policy in `docs/reference/maxon_epos4_canopen/README.md` supersedes the earlier remote-only wording. The local rel13740 PDF matches the EPFW SHA-256 in `SOURCES.json`, with retention `local_only`. |
| DEC-8 | Decision | Admit reviewed trigger predecessors without first rearming a normal move | EN86 p. 12 gives position stop from 15 and p. 15 gives the homing falling edge. `Actions.cpp` marks derived words in `publishStop`. `Position.cpp` requires observed completion for ordinary `REARM`. Replacement `CLEAR_EDGE` is separate. |

## Subsequent instruction audit

The [17 November review](../prompts/archive/v2/audit.md) and its response
describe version 2. A01 here is distinct from A-01 above.

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| A01 | Narrowed | What an SDO marker establishes | `CanBusTypes.h` names the reuse policy and prompt 55 marks accepted correlation. An old A reply after the intervening B marker remains indistinguishable. Keep Q18 open. |
| A02 | Fixed | Ambiguous release grammar | `ProbeConsole` separates `release OPERATION_ID` and `motor-release AXIS_ID`. Prompt 57 resolved the command collision. See the D-17 wording correction. |
| A03 | Fixed | Lost word-15 reply treated like a word-seven refusal | Prompt 72 and `velocity_owner_test.cpp` distinguish withdrawal, handoff and lost ACK. A possible final-enable transmission excludes automatic use of the earlier report. |
| A04 | Narrowed | Watchdog output as the only stop latch | `reports/prompt_69.md` cites SP706R/S/T Rev 3.0.2 pp. 10, 14–15. The application adds a stop latch. Actual board wiring and electrical behavior remain separate tests. |
| A05 | Fixed | Whole live sessions treated as cold | Archived 76 lines 37–40 keep live contexts internal. `StartupColdStorage.h` addresses cold history. Do not infer a supported axis count from external RAM size. |
| A06 | Fixed | Retry classification lacks an unknown-read default | Prompt 74 defines R/W/M/N, with unqualified reads held out of repeatable work absent a permission. DEC-1 changes admission only. |
| A07 | Fixed | Single-frame motion snapshot assumed | Prompt 73 and `AxisSession` require decision-specific fields, age, binding and component progression with SDO fallback. This does not establish same-instant device sampling. |
| A08 | Narrowed | Unbounded waits without a motion deadline | The original reply wait was bounded. Prompt 73 separates operation lifetime from queue, handoff and response cutoffs. The real gap concerned the first two. |
| A09 | Narrowed | Stop can never be refused | The text addressed optional guards. `AxisSession::requestStop` can still reject invalid policy, unavailable storage or a disallowed predecessor. Pending TX retirement can delay a stop. |
| A10 | Fixed | No deadline rule without known distance | Prompt 73 requires qualified inputs for a derived estimate. Explicit deadline selection covers missing inputs without fabricating a distance. |
| A11 | Fixed | Risk of losing accepted results with notifications | `reports/prompt_68.md` and the owner result slots separate retained completion from lossy events. Trace and event overflow are still observable. |
| A12 | Fixed | Conflicting recovery policy owners | Prompts 68 and 74 separate the supervisor call and inhibit from example repair policy. The portable core does not schedule background retries. |
| A13 | Fixed | Warm silent nodes cannot pass passive startup | Prompt 70 and `StartupChecks.cpp` use explicit configured-target checks after listening. A missing heartbeat alone does not require NMT or a 1017 write. |
| A14 | Narrowed | Switched-on release after a refused enable | Prompt 72 includes the measured predecessor from trial 5991. That much later report also read 1711 and raised an alert. It cannot certify a standstill immediately after refusal. |
| A15 | Fixed | One round trip bounds MCU switch latency | Prompt 69 separates application and service timing. A configurable response budget gives no unconditional physical response bound. |
| A16 | Fixed | Obsolete execution instructions | `prompts/START_HERE.md` and the driver progress table select the current assignment. Archived sequences do not override the root branch policy. |
| A17 | Fixed | Backup guard both mandatory and optional | `coverage.md` prompt 57 rows distinguish optional application guards from guarded bench restore. The comparison covers a recorded subset of fields. |
| A18 | Fixed | Lazy allocation conflicts with the allocation test | Archived 76 lines 80–81 specify a shared startup-reserved diagnostic arena. The plan requires measuring its capacity before claiming a fit. |
| A19 | Fixed | Default identifier ranges assumed immutable | `mixed_protocol_test.cpp` exercises a configured 0x680 route. `IdentifierPlan` and configured COB-IDs govern collisions. Peer declarations remain essential. |
| A20 | Fixed | Moving NMT Stop had never been observed | The 16 November HIL record and M14 retain four moving cases. Network state changed while movement continued until the drive stop. No general firmware guarantee follows. |
| A21 | Fixed | Fallback period metric reversed | Prompt 54 distinguishes the shortest passing period at the same duration. A 20 ms pass preceded later 180,000-slot runs at 10 ms. These do not measure jitter or prove synchronized motion. |

## Stage audits

The numbers after # follow the original table order in
[prompts 50 and 51](../reports/audit_50_51.md) and
[prompts 52 and 54](../reports/audit_52_54.md).

| Source row | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| 50/51 #1 | Fixed | Passive SYNC could swallow native traffic | `sync_owner_test.cpp` uses a conflicting 0x80 boot frame and a synthetic PDO. Native dispatch still runs and invalidates queued work when required. |
| 50/51 #2 | Fixed | Stale cancellation reported success | `ProbeSync.cpp::cancel` checks owner and schedule times before mutation. `helperTimeBoundaries` checks rejection and timely zero-TX cancellation. |
| 50/51 #3 | Fixed | Future terminal consumed too early | `ProbeSync.cpp::service` rejects earlier time. The same test preserves the pending completion for the owner's time. |
| 50/51 #4 | Fixed | Dirty RS checkout labelled clean | `reports/prompt_50.md` line 73 records 14 modified or untracked paths at bbacead. Today's state would not verify that snapshot. |
| 50/51 #5 | Incorrect | EDS omissions prove producer incapability | Missing 1006/1007/1019 leave the producer capability unknown. Prompt 51 limits the experiment to consumption and keeps production off on the drives. |
| 50/51 #6 | Fixed | Unmatched counter omitted passive acceptance | `CanBusTypes.h::unmatchedFrames` now requires rejection by both native dispatch and passive SYNC. |
| 52/54 #1 | Fixed | Late unsent change could lose the scheduled stop | `LichuanAxisSession.cpp` around line 1131 preserves the run after local timing refusal with live provenance. Withdrawal or a generation change still interrupts it. |
| 52/54 #2 | Fixed | Experimental change used the selected axis's arming | `bench_console_test.cpp::testExplicitVelocityChangeArming` tests retained operation ownership across selection and cap differences. |
| 52/54 #3 | Fixed | Contradictory NMT summaries accepted | `scripts/s2_evidence.py` checks the stage, identity, node epoch, full SDO cycle and decoded values. Mutation tests are in `s2_evidence_test.py`. |
| 52/54 #4 | Fixed | Malformed frames counted toward SYNC coverage | `scripts/sync_watch.py` line 186 rejects extended, RTR and wrong-length target frames. `sync_watch_test.py` includes mixed traffic. |
| 52/54 #5 | Narrowed | Ramp-change evidence complete | `reports/prompt_52.md` adds later new-set-point trials. Those combinations address the initial measurement gap only. Keep Q26 open. |
| 52/54 #6 | Fixed | Stop guide omitted two observations | `stop_actions.md` names 52013 and 52034. The reported outcomes apply to those predecessors and modes only. |

## December source audits

The following rows check the topics of the two audits against the current
ledger, campaign records and subsequent reports. The dates and specimens
in the linked reports limit each measurement.

### [Communication and persistence](2026-12-18_cl86_canopen.md)

| Topic | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| Identity | Narrowed | A device tuple identifies a drive | Run 1114 and Q01 retain the anomalous 1018 count of five. Neither the shared vendor/product values nor the count establishes a unique axis. |
| Version width | Open | 1009 and 100A widths | Manual p. 15 and the EDS say U16. The two measured one-byte replies motivate an explicit fixture option. Other firmware remains unqualified. |
| SDO | Decision | Default server changes | The EDS access flags for 1200 conflict with the service definition. Run 1114 verifies the routes used, with no second server or route change proved. |
| NMT and heartbeat | Narrowed | Heartbeat loss or NMT Stop predicts motion | M14 recorded continued motion in four trials. Neither an absent heartbeat nor an NMT state identifies the shaft response to loss of the host. |
| Address | Open | Stored node versus active route | P3 separates the stored word, a heartbeat and independent route confirmation. An isolated old/new address comparison remains necessary. |
| Wiring and rate | Narrowed | Supported switch selections | Runs 415–459 confirm 500 and 1000 kbit/s on this fixture. Manual pp. 9–10 do not establish an accessible selector for the EDS's additional 50 kbit/s. |
| Save | Narrowed | Scope of retention | P3 compares 1017 after cold restart in 303, 530 and 934. That result cannot settle the full field set, power interruption or endurance. |
| Factory restore | Narrowed | Twenty unchanged values establish a full restore | P3 runs 489–510 show heartbeat, mode and state differences outside that comparison. The backup covers a subset. |
| Faults | Narrowed | Empty history rules out an incident | P5 retains FF05 traffic and the related status separately from 1003. An empty history cannot refute EMCY or qualify a history write. |
| Reset | Open | Two alarm-reset methods interchangeable | P5 separates eleven controlword and nine 2301 follow-ups from 5323. State, cause removal and rearm are independent. |
| Communication records | Narrowed | EDS defaults equal live PDO settings | Run 1114 shows live inhibit and event values differing from defaults. Read subindex 04 as raw evidence only. |
| Timers | Open | Timer implies a watchdog action | Q17 has no demonstrated RPDO expiry response. The SDO owner TX lifetime and observed TPDO cadence cannot establish one. |
| Mapping | Narrowed | Default PDO payloads and remapping | Run 1114's RPDO1 contains four mapped words. The [P4 host tests](../reports/P4.md#identifier-change-and-failure-handling) now cover old-ID invalidation and exact readback. Live retirement remains open. |
| SYNC | Narrowed | Counts qualify synchronization | Run 033 has 180,000 slots and as many TPDO1 frames per node. Constant payloads establish neither sampling instants nor simultaneous motion. |
| Controlword | Narrowed | The type-1 test establishes immediate motion | Runs 1074 and 1101 show status 8031 after 0006 and ten prior host SYNC handoffs. No eleventh handoff was seen. These are state transitions, with timing cause unresolved. |

### [Drive functions](2026-12-18_cl86_drive.md)

| Topic | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| Mode and enable | Narrowed | Mode echo and word-seven behavior | P1 and runs 098 and 212 show why echo, enable, displacement and release must be evaluated separately. A zero speed report cannot exclude prior movement. |
| Status | Open | Uniform statusword interpretation | EN86 and ZH86 p. 12 agree on bit 15 but differ elsewhere. Preserve mode, observation history and the qualified layout. |
| Stop | Narrowed | HALT and quick stop are equivalent | Runs 036/039 and 088 have different predecessors and outcomes. The signed 605D read cannot define missing option semantics, travel or torque. |
| Alarm and reference | Narrowed | A successful counter clear re-establishes the axis | Run 067 changed 6064 to zero. P5 separates later enable 070. Neither establishes the mechanical origin or an arbitrary offset. |
| Position | Narrowed | Position updates and start timing | Runs 122, 126 and 130 distinguish replacement, buffering and a bare target write. The paired starts about 0.23 s apart include command sequencing. |
| Speed and ramps | Narrowed | A command or sparse transition proves the settled speed | P2 finds no settled sample before stop in 082/084. Runs 714/717 fit the previous ramps better. The November units review confines its initial formula to starts from rest. |
| Homing | Open | Width, method and physical prerequisites | 6098 uses one byte with conflicting signedness in pp. 13 and 17. December 2 host refusals exercised missing-switch gates only. |
| Limits and inputs | Narrowed | A changed monitor proves limit enforcement | Trial 321 separates 2101 from raw 60FD. Trials 604–607 exercise 2202 reads and writes. P6 still needs physical limit and home evidence. |
| Outputs | Incorrect | No captured reads of 60FE children | Trials 608 and 609 plus 840 and 941 include both children. The ledger already records that correction. Their values do not settle the output assignments. |
| Tuning | Narrowed | The current word measures electrical output | Runs 841/942 read 8400 at 2502. The manual's mA unit explains the reported setting. No phase current was measured. Keep the write gate. |

## Device questions

All 28 questions remain open in the [ledger](../reference/lichuan_objects.json).
The [conflict table](../device_conflicts.md) gives the source claims and
measurement plans. A narrowed question has partial evidence only.

| ID | Verdict | Claim or question checked | Evidence and remaining scope |
| --- | --- | --- | --- |
| Q01 | Open | Can the identity tuple identify a model or individual drive? | The 3 November captures `identity1` and `identity2-b` both returned 0400/0200, one-byte versions 0C/20 and 1018 count 5. EDS 1018 lists three children. No serial is documented there. Retain independent model and specimen evidence. |
| Q02 | Open | Which status bits prove an operation completed? | EN86 and ZH86 p12 agree on home bit 8 and position bit 15. Trials 825, 830 and 831 correlate completion and rearm on one firmware. Alarm and motion layouts differ, and a pre-existing bit cannot establish freshness. |
| Q03 | Narrowed | How much of velocity sign and start order is established? | EN86 and ZH86 p13 disagree. Trials 1407/1413 support setup before enable for +6 rpm. November reverse trials reported negative 606C. The older restriction in the ledger predates those traces. Zero behavior and general reverse response remain open. |
| Q04 | Open | What scale converts commanded counts and observed feedback to travel? | P2 runs 032 and 064 show about 100 turns for +100000 counts at subdivision 1000, with cruise near 297.6 rpm at 300 commanded. Establish scale, direction and feedback for other loop, gear and subdivision settings. |
| Q05 | Narrowed | Which software-limit settings and effects have live evidence? | Trials 604–607 wrote and read 2202 from 0 to 1 and back on both nodes. Run 842 read both signed 607D extremes. These establish values only. Verify the home prerequisite, coordinate basis, boundary and reaction independently. |
| Q06 | Narrowed | How much of the output mapping is established? | Trials 608–609 read 2400 subindices 0C–0F as 0,1,0,0 and both 60FE children as zero. They cannot resolve C01/C02, bit 2 polarity, physical terminal identity or command-mask preservation. |
| Q07 | Open | Which 57C terminals correspond to output bits 16–18? | ZH57 p8 labels DO0–2 and p17 labels DO1–3. Only a 57C terminal map and isolated observations can resolve it. CL86-C qualification does not depend on this question. |
| Q08 | Narrowed | Which filter values and timings have been measured? | Both trials 608–609 read 2401–2407 as 2,1,0,0,0,0,0. These differ from EN86 p8 and EDS defaults. The function of reserved 2400 subindex 0A, coefficient units, rules and timing remain unresolved. |
| Q09 | Narrowed | What do the available tuning observations establish? | The 16 December run 841 returned 8400 at 2502. EN86 p19 names peak mA. A readback cannot establish phase current, RMS conversion or motor limits. The tested 2500 selection does not qualify gains or feedback scales. |
| Q10 | Open | Do mode and homing byte conflicts change documented encodings? | EN86 pp11, 13, 16–17 differ from EDS 6060/6061/6098 on signedness or access. Positive modes 1/3/6 and methods 17/18/24/29 have identical byte representations. High-bit codes and method zero remain uninterpreted. |
| Q11 | Narrowed | Which enable, retained-target and rearm effects have been observed? | The initial 5000/120 matched EDS defaults and cannot alone prove retention. P3 later compared changed targets across restart. Runs 098 and 212 observed travel at word 7. Other starts, zero ramps and home-to-move behavior remain open. |
| Q12 | Open | Can a stop guarantee standstill or a known torque state? | Trials 1109 and 1111 show a latched running indication after quick stop. P1 covers specific stop and release histories. EN86 p16 lists 605D without option meanings. Measure travel, latency and holding independently by mode and predecessor. |
| Q13 | Open | Which fault classes clear, and what rearms each method? | P5 trial 5323 acknowledged both writes yet remained uncertain. Trial 5352 had mixed observations and 5353 reported release later. EN86 pp15, 18, 20 establish no equivalence between bit 7 and 2301 or stale-code protection. |
| Q14 | Open | Does a position clear establish the mechanical reference? | The 9 December run 067 sent 2302 values 0,1,0 and read 6064 from 110000 to zero without visible travel. Run 070 enabled separately. Held-one effects, other counters, offset application and origin validity remain unverified. |
| Q15 | Narrowed | Does the November host-only save and restore status still apply? | The November entry in `docs/device_conflicts.md` predates P3. Runs 303, 530 and 934 read 1017=1000 cold. Run 510 matched 20 backup fields after restore. The complete saved set, durability, interruption and rearm remain unknown. |
| Q16 | Open | Which settings determine the active node, bitrate and routes? | P3 found an old route answering with stored 5 and a later heartbeat at 5 without peer confirmation. Runs 443–459 cover 500 and 1000 kbit/s. Precedence, activation, saved recovery, 125/250 and any 50 kbit/s selector remain unresolved. |
| Q17 | Narrowed | What has been demonstrated after the November remap checkpoint? | Q17’s November checkpoint predates the 17 December RPDO4 trials and restored inventory 1114. Specific map changes and a Shutdown were observed. Timer effects, changed identifiers, partial writes and delayed frame retirement still need evidence. |
| Q18 | Open | What does an answered marker or heartbeat prove after disruption? | Prompt 55 recorded automatic reopenings and a marker transmitted after expiry on reconnect. H04 still needs an independent observer for ordering and duplicates. Heartbeats establish presence under the observed conditions. Drive reaction to host loss remains open. |
| Q19 | Narrowed | How much of the physical fixture follows from drawings and defaults? | EN86 pp3–8 conflict on supply and show functions where DI3 and DO1–2 default to zero. Trial 321 showed 2101 bit 3 set while 60FD stayed zero. Record the nameplate, wiring, termination and independent input layout. |
| Q20 | Open | May readable entries be polled without consuming state? | Ledger `read_acceptance` covers 16 DEC-1 entries. P7 separates two enable prerequisites and P5 adds one-use 2301/2302 reads. Reviewed access and repeated stable values cannot establish absence of read effects. |
| Q21 | Open | Can the drive home and publish a fresh reference? | The 2 December trials 7771–7772 refused methods 17/18/24/29 at DI2/DI1/DI0/DI0. EN86 pp13–15 describe distinct approaches. Physical switch edges, direction, interruption, offset and post-home reference still need P6 evidence. |
| Q22 | Narrowed | Do bare writes or a falling edge alter the active curve? | Trial 52024 cleared bit 12 while motion continued. Run 130 ended at 360140 despite a bare write of 360640. Trials 52017/52020/52022 cover other fields. Next-curve effects and wider firmware scope remain open. |
| Q23 | Narrowed | What effects of an immediate change have been observed? | Trial 52034 recorded a speed change and quick stop. The 9 December run 122 continued through the prior target to 357640 after 003F. Earlier endpoints, acceptance timing and reliable attribution still need checks. |
| Q24 | Narrowed | Did a deferred second target reach its endpoint? | Trial 52030 stopped early. The later 9 December run 126 reached 359140 after 001F, with a speed dip near the prior endpoint. One deferred target establishes neither queue depth nor full-buffer handling. |
| Q25 | Open | Can a positive velocity change settle before its original stop? | Trial 52013 recorded 60 rpm after a 30→60 change and retained the timed quick stop. Runs 082 and 084 sent new rates but their 606C samples never exceeded 30. Wider settling and stop bounds remain unproven. |
| Q26 | Open | Do new ramp times govern a change or subsequent stop? | P2 runs 714 and 717 acknowledged the update, yet trajectory errors were smaller using the old ramps. Prompt 52 records about 1.5 s of deceleration with 6084=500 ms. Verify by change type and stopping method. |
| Q27 | Narrowed | How far does sustained two-node TPDO evidence extend? | The 8 December `sync-033.zip` capture counted 180000 frames each at 181 and 182 in 30 minutes at 10 ms. Neither payload changed. Counts and receipt times cannot establish the producing cycle or simultaneous sampling. |
| Q28 | Open | Do pending RPDO commands wait for SYNC and support withdrawal? | Runs 1074 and 1101 show ten SYNC handoffs followed by one 501 Shutdown and an 8031 report without another host SYNC. Neither tested a rising start edge. Buffering, expiry, replacement, withdrawal and synchronized starts remain unverified. |

## Verification boundary

The host probes and firmware checks used the clean source revision named above.
The first full GCC/Ninja run passed 205 of 206 contracts. `repository_contract`
timed out at 90 s and passed alone in 26.73 s at the unchanged limit. The
cause of the timing variation is unestablished. The separate stock package
check passed. ESP-IDF 5.5.5 compiled and linked the S2 bench and S3 probe.
The strict stack checks used both compile databases at both optimization
levels. Incomplete paths remain lower bounds. No firmware was flashed.

A fresh full GCC/Ninja run on the review tree passed **206/206** contracts,
the stock package checks and Doxygen 1.13.2. The repository test took
19.42 s and the planning validator 54.94 s. Both original limits remained
in force. The only header edit changes a comment. The [P5 verification
note](../reports/P5.md#checks-during-the-audit-review) names the local logs.
Remote verification remains deferred under the driver queue policy.

For ownership, MotorControl-RS at `41128bd` had a clean tree. Its
`examples/common/RtuBusOwner.cpp` separates `admitUrgent` from retained
results in `collect`. Keep that distinction without transferring RTU
framing. FieldCore-node moved from `929a85a7` with documentation edits
to a clean `92f6c4dd` during review. Only documentation changed.
`src/devices/rs485_motor/Rs485MotorModule.cpp` rejects a new start with an
uncollected result in `startMotor` and transfers the result in
`takeMotorResult`. That is a comparison for the consumer, with no change
to either sibling. Earlier sibling, firmware and CI results keep their
original dates and limits.
