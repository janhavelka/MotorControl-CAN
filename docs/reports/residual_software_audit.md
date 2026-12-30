# Residual software audit

27 December 2026 · [Backlog](../backlog.md) · [Earlier review](../audit/2026-12-26_finding_review.md) · [Driver progress](../prompts/driver/PROGRESS.md)

The starting revision was `7b106560` on `main`. This report tracks the
remaining application, tooling and integration questions after P4.
Host fault injection, compile checks and observations on a running image
have different scopes.

| Question | Disposition | Remaining evidence |
| --- | --- | --- |
| [S2 startup](#02) | Checked reset diagnostics, attachment, late reads and both flash evidence inputs | Boot the shared images on the selected board |
| [M15 and S55](#04) | Checked deferred release and per-axis results. Fixed clock, health, WDI and final pin validation | Electrical trip, DI functions 5 and 6, loaded latency and rearm |
| [O1–O3, H05 and D13](P6.md#05) | Verified single-bit returns and both failure outcomes. Fixed [reservation, snapshot and delayed download checks](P6.md#input-restoration-and-delayed-handoff) | Cold two-node baseline, reviewed O2 application path, isolated polarity and connected-switch observations |
| [O2, O4 and soft limits](P6.md#06) | Checked selector ordering, retreat, recovery and reference timing. Fixed [selector evidence and move window checks](P6.md#bound-window-and-trigger-handoff) | Independent sign and travel evidence, switch response, home offset and drive enforcement |
| [First homing observation](P6.md#07) | Checked S2 refusals, owner setup and reference invalidation. Fixed [boot-up during settlement and contradictory HALT evidence](P6.md#boot-up-and-stop-evidence-review) | Per-method witnessed edges and bounded travel, mode-6 transition and Q14 offset effects |
| [Combined P6 review](P6.md#09) | Checked 51 indexes, 73 entries and 22 manual keys. Fixed stale input restoration, retained home parameters and stop correlation | [Attended P6 work and P8 exclusions](P6.md#attended-checks-and-p8-exclusions) |
| [I02](#installed-consumer--i02) | The relocated TWAI fixture now refuses a paired emergency at owner handoff and after a deferred SDK attempt. | [Step 11 host evidence](P8.md#11), guarded integration and P8 application on a live pair |
| [Soak](#preparation-checks) | [Step 13](#13) fixed the out-of-range dump. [Step 14](#14) fixed premature reuse and the false reset verdict | Loaded UART delivery, owner service gaps and restored fixture state still need observation |
| [S13](#13) | Verified PDO disposition and per-trial trace accounting with host fakes | Loaded capture and timing remain open |
| [S15](#bench-grants) | Rechecked the high-grant inventory, bounded mapping and typed identity in [step 13](#13) | Same-boot live map and restoration |
| [S50 and S51](#03) | Checked probe eligibility and rejected stale presence, faults and return notifications | Replug, independent CAN ordering and probe policy |
| [S61 and S62](#03) | Verified local discard. Fixed stale arming and snapshot reuse, velocity age and runner checks | Attended pause005 cleanup and refresh after resync or TPDO changes |
| [S31, S32, S35, S59 and S74](#02) | Added lane and worker diagnostics and fixed a missed peer stop during a queued recheck | Original stalls, unexpected restarts, bus silence and watchdog reset classification |
| [B04–B06 and S65](#16) | Rechecked image-specific sizes and static stack limits. Verified placement under pressure and retained evidence in host fixtures. | Loaded heap, stack and service gaps remain open. |

The independent reviews found the queued release, malformed deadline,
unread startup notifications and stale lifecycle evidence while checking
the current behavior. The historical audits did not demonstrate those
sequences. The [bench captures](#two-drive-bench) are the only live tests
from this pass.

## 01

### Review scope and result

On 27 December 2026 the input was clean `main` at `f715fc90`, synchronized
with `origin/main`. I compared the [original claim review](../audit/2026-12-26_finding_review.md),
[backlog](../backlog.md) and [package evidence](../prompts/driver/PROGRESS.md#driver-qualification)
with the checkout. The [implementation sequence](#verification-and-handoff)
is intact. `4729c452` changed the S2 parsers, `4da0d763` extended the
installed consumer, and `9a6b31c9` integrated the stop, grant, startup
and recovery changes. The five subsequent commits changed instructions,
reports and planning checks. No motor, consumer, runner, fixture or
firmware build input at issue changed after `9a6b31c9`.

**Step 01 is complete.** The six confirmed software problems below have
existing owners. This pass changed the evidence and assignments only.
[02](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/02_startup.md) was next at this checkpoint. Earlier measurements and
the P1 host handoff stand. P7 remains inventory evidence only.

- **Independent review A** followed admission through the owner, startup,
  fault handling, stop and explicit recovery. It separated the reproduced
  velocity refusal from the expected stale S62 refusal and traced the
  clock failure boundary in the ESP loop.
- **Independent review B** followed the runners, example consumers, build
  inputs, storage and timing. It challenged the reset inference and the
  scope of the UART capture. The lead reproduced the false reset and
  checked the raw tail. The lead also repeated A's age comparison.
- A third reviewer checked P6 against the ledger, EDS, operation map and
  captures. The lead integrated the reviews, checked the cited pages and
  ran host checks. These reviews ran in parallel with the lead, using
  the inherited model and effort. A final independent review caught
  obsolete reboot-order and `pdo=7` guidance in the [S2 guide](../../examples/s2_bench/README.md).
  The lead checked the raw reservation path and `pdo=8` output in
  `main.cpp` and corrected the guide. Reviewers made no checkout edits.

### Independent recheck at ea60b6c3

The direct review compared both original assignments at `f715fc90` with
the implementation commits and the changes through step 06. Three
read-only reviewers ran in parallel with the lead using the inherited
model and effort. The owner review traced admission, fault, stop and
recovery callers. It reproduced a missed boot during commissioning.
The consumer review checked build inputs, exports, storage, timing and
the P6 allocation against both sets of 69 retained reads. It also
reproduced S29's false reset with a missing end and early idle. The
runner review challenged split boot markers, attachment, accounting
and both release captures. The lead checked the code, retained evidence
and reproductions. [Step 02](#02) owns the startup corrections.

The table below records the original six counterexamples at `f715fc90`.
[Step 03](#03) fixed the unequal velocity age case. The current
`BenchConsole::arm` selects the operation's age and discards rejected
observations. `testLimitAges` covers the boundary. [Step 04](#04)
covered combined stop pressure. I02, S13, both S29 cases and the
capacity mismatch retain their assigned exits in 11, 13, 14 and 15.
The P8 exports still need isolated consumers. No new unassigned
behavior or physical qualification emerged.

MotorControl-RS `da8872b3` and FieldCore-node `b788b398` were clean
local checkouts. In RS, keep explicit position intent against the relative
default in `include/MotorControlRS/Axis.h`, `PositionRequest`, and the
generation check in `src/Axis.cpp`, `preparePosition`. Keep commissioning
exclusion in `examples/common/RtuBusOwner.cpp`, `BusOwner::admit`, and
the pending-work guard in `examples/probe_cli/DiscoveryApp.h`,
`discoverySettle`. In FieldCore-node, `startMotor` and `takeMotorResult`
in `src/devices/rs485_motor/Rs485MotorModule.cpp` still protect unread
results and copy before release. Both rules apply here.

### Confirmed defects and acceptance checks

| ID and owner | Reproduction at f715fc90 | Required result |
| --- | --- | --- |
| S62 follow-up · [03](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/03_recovery.md) | [BenchConsole::arm](../../examples/s2_bench/BenchConsole.cpp) lines 1122–1124 passes `moveAgeUs` even for velocity and ignores failure. [ProbeMotion](../../examples/common/ProbeMotion.cpp) lines 270–283 rejects the copy. Its velocity path at 870–882 then lacks input evidence. See the controlled comparison below. | Apply the operation's age limit. Test equality, one microsecond beyond, failed transfer and previously retained data. Keep the final guard. |
| I02 · [11](../prompts/driver/11_guard.md) | Repeated the [paired-event probe](#preparation-checks) against freshly relocated exports. At the same evaluation time, the nonzero EMCY alone blocked with zero enqueues, attempts or sends. Adding the zero one microsecond later gave count 2, code 0, no block, one enqueue, one SDK attempt and one simulated send. `Motion.cpp` failed the expected terminal check. | [HostBus](../../test/bus_consumer/HostBus.h) lines 131–141 uses only the last code. Track unhandled events per binding and generation. Check both preflight and deferred promotion, saturation, a peer event and a single verified zero. The session consumes the application's decision. A deferred permit test alone misses this case. |
| S13 · [13](../prompts/driver/13_soak.md) | [Soak::formatDump](../../examples/s2_bench/Soak.cpp) lines 1398–1425 checks the end before advancing to the oldest surviving entry. With two and three channels the [same stimuli](#preparation-checks) gave 96 printed and 0 lost, then 61 and 35. With 202 injected frames the indices were 905–907 **and 1075**, loss 167, one end. | Freeze 905–1000. Require only 905–907, 93 losses and one end. Cover exhaustion, abandonment and parsed indices. |
| S29 · [14](../prompts/driver/14_settlement.md) | In both builds [Soak::begin](../../examples/s2_bench/Soak.cpp) accepted trial 6 while 5 was inactive but unsettled after 20,000 blocked turns. After 2,000 unblocked turns there were zero `SOAK_END` lines. [The registered control](../../test/soak_test.cpp) unblocks first. | Refuse reuse until owned work and output settle. Preserve 5 through its single end, then allow an explicit new trial. Verify the command path separately. |
| S29 runner · [14](../prompts/driver/14_settlement.md) | [s2_soak.py](../../scripts/s2_soak.py) lines 280–285, 429–432 and 501–506 turn `PONG soak=0` before an end into `board_reset`. The fake board reported zero resets when only the end line was dropped. An early idle reply could start a second trial. | Preserve incomplete evidence. Never infer a reboot or restart solely from inactivity. Check delayed end, actual boot and port loss separately. |
| B04–B06, S65 · [15](../prompts/driver/15_memory.md) | The retained S2 and S3 `compile_commands.json` files for `CanBusOwner.cpp` and `SdoClient.cpp` specify 3/8 and 2/8 SDO/PDO respectively, both ending in `-std=gnu++2b`. [compile_flags](../../scripts/check_stack.py) supplies neither capacity define to `compile_unit` or `context_sizes`. The comparison strips defines. The default 2/8 misses S2. | Carry actual per-image capacities through both paths and reject mismatches. Recheck stack and sizes at equal capacity. This establishes a checker defect. No overflow was observed in this comparison. |

**Velocity controls.** In a disposable copy of
[testArmingAfterRouteWorkRelease](../../test/bench_console_test.cpp) use
`velocityRig`, set the two timing caps by console, run and release the
node 1 `i1` snapshot, wait 2,000 turns of 1,000 µs, then use `route.begin`
for `velocityArming`. The ordinary rig helper would prime the inputs again.
After two turns declare all seven inputs unconnected in the fake and issue
`@3 velocity 6 rpm native 12000 configured normal` for 30,000 turns.
All armings passed. DI and soft observations were 2,107,000 and 2,057,000 µs
old before the request. A second build logged the setter result at arming,
2,000 µs earlier, with the same outcomes.

| Move / velocity cap, seconds | Setter | Velocity outcome | Requests / downloads / admissions |
| --- | --- | --- | --- |
| off / off and 15 / 15 | Accepted | `OBSERVED` | 47 / 7 / 2 each |
| 1 / 15 | Stale | `INVALID_CONFIG` detail 3, missing DI facts | 0 / 0 / 0 |
| 15 / 1 | Accepted | `INVALID_CONFIG` detail 5, stale for velocity | 0 / 0 / 0 |

Only the 1 / 15 case contradicts the [independent caps](../../examples/s2_bench/README.md).
The experiment shows a false refusal. It provides no evidence of an unsafe send.

**Reset controls.** Use [the runner fake](../../scripts/s2_soak_test.py)
with `Base.run_soak("--summary-s", "5", duration="100")`. The unmodified
case finished by duration. Suppress only the `SOAK_END ` line in
`Board.text`. The board stayed active, the run exited 1 and logged
`board_reset`. Separately set only `soaking=False` in `tick` six seconds
into trial 1. The runner logged the same event and opened trial 2 with
zero simulated resets. The explicit boot control produced one reset.
The [S2 ping](../../examples/s2_bench/main/main.cpp) reports `active()`
for the soak. [Finishing](../../examples/s2_bench/Soak.cpp) can enter
idle with the end still pending. No claim about physical serial loss or
a real restart follows from the fake.

### Earlier fixes and remaining checks

The [correction report](audit_corrections.md) records the original
failures. The following verdicts apply to the inspected host paths.
Retain these controls for [18](../prompts/driver/18_review.md).

| ID | Verdict and current evidence | Next check or limit |
| --- | --- | --- |
| S03 | **Fixed.** [preparePosition](../../src/Axis.cpp) checks the equal wrapped endpoint against the integer witness. [equalWrappedOrientation](../../test/axis_test.cpp) covers 72 combinations including ±2⁵³ and the adjacent integers. All integer controls were exact. Binary32 gave 36 exact and 36 atomic `AMBIGUOUS` refusals. | The original 24/24 counts described only the 48 cases near 2²⁵. Preserve both polarities and all paths. This checks preparation only. |
| R-09 | **Fixed.** [Position comparisons](../../test/position_parameters_test.cpp) set the intent explicitly and check the different endpoints from +7. The RS vector contract passed. | Preserve explicit absolute and relative intent. Zero origin alone hides the default difference. |
| C-10 | **Fixed.** [ProbeApp](../../examples/common/ProbeApp.cpp) retains the refused step and reason. [Owner tests](../../test/probe_app_test.cpp), console, discovery, smoke and offline evidence tests cover terminal reporting and replay. `RESULTS_FULL` waits within the deadline. | Preserve earlier replies as history. No synthetic owner terminal, retry or miss for a refused field. |
| S61 | **Fixed.** [Local discard](../../examples/common/ProbeConsoleRecords.cpp) tolerates a stale node generation only on the unique matching route. Record, multi-axis and bench tests cover duplicate selection and disarm holds. | [03](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/03_recovery.md) keeps both COB-IDs, binding and owner checks. Confirm pause005 cleanup separately on a matching fixture. |
| S2 startup parsers | **Fixed.** [Smoke](../../scripts/s2_smoke.py) and [console](../../scripts/s2_console.py) handle the [single diagnostic](#shared-image-startup). Their tests and console accounting reject lateness, wrong identity, extra output and duplicate diagnostics. | [02](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/02_startup.md) preserves the deadline and quiet interval. Actual boot on the selected shared image remains unmeasured. |
| S31, S74 | **Unmeasured cause.** [StartupChecks](../../examples/common/StartupChecks.cpp) waits for storage before starting the lane budget. A retained discovery explains the synthetic 138 s wait only. In [727](../bench/20261210-attended/runs.zip) `322-p1-show` records reservation refusal. In 735 a held read appears separately. | 02 must identify the owner, worker progress, wait start, last handoff and retained identity. Releasing a fake result cannot establish why image A stalled. |
| S74 notification loss | **Fixed.** `StartupChecks::begin` refuses unread loss, return, reboot and peer-stop masks. [Startup tests](../../test/startup_checks_test.cpp) cover preservation and consumption. | 02 checks expiry, a busy peer and exactly one peer-stop request. |
| S32 | **Unmeasured.** [espCanResetTest](../../examples/common/EspCanRuntime.cpp) checks panic configuration and subscription. The [compile fixture](../../examples/probe_idf/sdkconfig.stopline_compile) and unavailable-path tests cannot show reset behavior. | 02 separates the host guards from a later attended panic, boot classification and no-replay observation. |
| S35, S59 | **Narrowed.** [080 and 115](../bench/20261205-p66/runs.zip) both have `reset=false` and `power_on raw=1`. [592 and 594](../bench/20261210-attended/runs.zip) record renewed silence, with an intervening episode. [CanRuntimeMotion::idle](../../examples/common/CanRuntimeMotion.cpp) checks `restartOwed` and 593 closed the console. A cable cause is unsupported. | 02 keeps the reset and controller cases separate. Correlate supply, connector, reset and bus observations at the next occurrence. |
| M15, S55 | **Fixed** in the [individual stop paths](#wired-stop). [Console dispatch](../../examples/common/ProbeConsoleRuntime.cpp), `StopLine` and watchdog tests cover invalidation, failed writes, permit and age. **Missing test** for the combination under pressure. | [04](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/04_stop.md) must interleave a deferred release with a later trip. [ESP service](../../examples/common/EspProbeMain.cpp) skips console service on a latched clock failure. Check local STOP and withheld WDI separately from live-service group outcomes. Measure polarity, WDO, DI response, loaded latency and rearm independently. |
| S15 | **Fixed.** [The one-shot map](../../examples/s2_bench/main/main.cpp) uses the [bounded reservation](#bench-grants). `pdo_experiment` admits at 10010 after 10009, refuses 23 slots, and `device_evidence` preserves 12000 through typed identity reads. | 13 preserves these tests. [24](../prompts/driver/24_sync.md) retains any same-boot live mapping and restoration proof. |

### Recovery and the S62 workload

- **S50, S51 — narrowed.** [Runs 330, 331 and 348](../bench/20261210-attended/runs.zip)
  support the [corrected replug sequence](#route-recovery).
  [NodeSupervisor](../../examples/common/NodeSupervisor.cpp) and its
  [tests](../../test/node_supervisor_test.cpp) distinguish a frozen
  `notObserved` display from stale presence on resumption. The stale resumption is
  fixed. An eligible probe time cannot guarantee a usable pair. 03 checks
  peer service, strict recovery boundaries, boot and exhausted choices.
  Probe limits and automatic acceptance remain application policy.
- **P5 — narrowed.** [CanRuntimeMotion](../../examples/common/CanRuntimeMotion.cpp)
  refuses a conflicting current emergency during reset in
  [supervisor_recovery](../../test/supervisor_recovery_test.cpp).
  [23](../prompts/driver/23_faults.md) owns invalidation, post-loss
  identity, fault and reference evidence and uncertainty. This result
  cannot establish a multi-event guard in the separate I02 fixture.
- **S62 — expected refusal, missing refresh test.** In
  [soak.zip](../bench/20261210-attended/soak.zip), `soak4h-20261211b`
  logged two resyncs in c003. In c004, 0362 and 0379 armed but refused
  moves 911722 and 911953 for missing fresh DI facts. After pause005,
  resume005's 0526 and 0527 first failed for memory. Snapshots 0539 and
  0541 each completed 38 terminals and were released. In c006 the new
  requests 912494 and 912726 reported `OBSERVED`. This sequence does
  not prove which intervention alone restored admission.
- **Separate PDO case.** On image R, snapshots 0010 and 0012 preceded
  TPDO setup 0016 and `c001/0064` refused a later move. The archived
  `soak4h/soak4h.py` lines 2715–2729 moved snapshots after setup but
  still skips a per-boot flag. A boot flag cannot establish freshness
  across another generation change. Keep that script as evidence.
- **03 acceptance.** Use [the tracked runner](../../scripts/s2_bench.py)
  and [BenchRoute](../../examples/s2_bench/BenchRoute.cpp) through
  `limits-snapshot`, `checkLimitsSnapshot`, `rememberLimits` and
  `copyLimits`. Verify release, current target, epoch, ages, assignments,
  soft limits and effective levels through `arm` and `limitPolicy`.
  Exercise both invalidations without the rig's automatic priming.
  Inspect frames for the explicit new request. For Q20, 03 and 12 must
  check application permission for `2400` and `607D` uploads.
  [Reads](../../src/profiles/lichuan_c/Reads.cpp) does not impose that
  review on every confirmed driver read. Never replay an earlier move.

### Allocation, exports and measurements

The [P7 ranges](P7.md#inventory-at-30b976e4) expand to **51 indexes,
73 EDS entries and 22 manual keys** for P6. The [ledger](../reference/lichuan_objects.json)
and [P7 I/O comparison](P7_io.md) agree on 69 host-tested reads and
four reserved exclusions at `2400:09/0A/0B/10`. Ten settings have
host-tested writers (`2202`, `2400:01–08`, `2500`). Seven manual keys
have conditional homing workflows. These facets overlap. The five setup
downloads in homing do not confer independent write support.
The two [16 December](../bench/20261216-targets/runs.zip) sets
840–842 plus 852 and 939 plus 941–943 agree for the 69 reads.
No hardware count changed.

| IDs | Verdict and evidence | Owner and outstanding proof |
| --- | --- | --- |
| O1–O3, H05, D13 | **Narrowed.** [2 December](../bench/20261202-prompt-audit/records.zip) retained 38 matching replies per node before and after restoration. DI3 inversion affected `2101` while `60FD` remained zero. [Settings tests](../../test/settings_owner_test.cpp) check masks and explicit repair. | [05](P6.md#05) verified preservation, eligibility, readback contradictions and uncertain restoration on the host. [25](../prompts/driver/25_homing_io.md) needs physical input and polarity evidence. |
| O2, O4, Q04/Q05/Q14/Q21 | **Host gap closed.** B4 still lacks travel qualification. [Limit tests](../../test/motion_limits_test.cpp) previously used 90 against 100 µs. | [06](P6.md#06) verified 99/100/101 µs, both selector orders and retreat with qualified or missing witnesses. 25 needs sign, travel and enforcement measurements. Stop inputs are listed in EN86 p. 18 and ZH86 p. 19. |
| O4, Q11/Q14/Q21 | **Narrowed.** [Route tests](../../test/bench_route_test.cpp) reach the gates for methods 17, 18, 24 and 29 with 29 uploads and zero downloads. The 2 December switch refusals concern a different gate. | [07](../prompts/driver/07_homing.md) separates enable, route and owner admission. Verify interruption, lost trigger and reference validity, then identify a first witnessed method or its blocker. `2100`, `2101` and `2200` appear on ZH86 p. 18. |
| D03, D08, D16, H03, Q06–Q09 | **Unsupported** output commands remain closed. [Console tests](../../test/probe_settings_app_test.cpp) show zero transfers. The two-byte count does not resolve output mapping. | [08 evidence](P6.md#08) covers typed reads, restricted writes and the `2500`-only change. 25 needs electrical response, polarity, filter timing and tuning measurements. 23 owns the separate LED observation during fault history. [09](../prompts/driver/09_review.md) reconciles all assigned keys and refusals. |
| I02 exports | **Narrowed.** [Core](../../CMakeLists.txt) and [bus](../../packaging/bus/install.cmake) export the core, stack, CANopenNode, owner and TWAI targets. [Package tests](../../test/package_test.py) run the installed preview inside a larger build. [The IDF gate](../../scripts/check_bus_firmware.py) injects test pins, capacity and an opt-in read. | [10](../prompts/driver/10_consumers.md) must demonstrate a standalone native consumer and link an unmodified passive IDF image separately. Exercise startup with no send. |
| I02 integration, D12, D16, Q20 | **Missing test.** [Motion.cpp](../../test/bus_consumer/Motion.cpp) fabricates requested widths. [BenchRoute](../../examples/s2_bench/BenchRoute.cpp) selects observed widths. Neither the [two tuples](P7.md#identity-and-fixture) nor a route alone proves physical identity. | [12](../prompts/driver/12_integration.md) checks permission, width mismatch, substitution, both guard points, peer service, unread results and lost replies. [19](../prompts/driver/19_candidate.md) verifies a local guide and exclusions after 18. [26](../prompts/driver/26_handoff.md) owns two-drive operation, loss, restoration and exact-commit CI. |
| S13, S29 workload | **Narrowed.** [Soak tests](../../test/soak_test.cpp) count unexpected traffic. [Prompt 66](prompt_66.md) spans distinct configurations. A continuous mixed run is unmeasured. | 13 compares declared, unexpected and ambiguous traffic. Check retained owner data and pretrial `FAILED_UNSENT` attribution. 14 exercises same-arena reuse, explicit and absent-node markers, ticket release and budget restoration. These cases are inspection leads, separate from the reproduced defects. |
| B04, B05 | **Unsupported** savings claim. [Retained completions](../../test/can_bus_health_test.cpp) survive slot reuse. [Provenance tests](../../test/drive_state_test.cpp) reject stale fields. Removing one route changes the [nested size](#storage) by 856 bytes. | 15 measures identical capacity. [16](../prompts/driver/16_storage.md) must preserve ownership and lifetime under any change. |
| B06, S65 | **Narrowed.** [17 December](../bench/20261217-clocked/runs.zip) 1064/1071 attached one axis. In 1069 two stationary witnesses left 1,784 bytes free, largest block 1,152. | 16 checks partial allocation, failed replacement after detachment, `startupPlaced_` and idle transfer guards. Measure loaded heap, stack and gaps per image. No board maximum follows. |
| S33, S45 | **Narrowed.** [033](../bench/20261208-attended/sync-033.zip) ended its watch with 363,598 frames printed and none dropped at the tap. The [summary](../bench/20261208-attended/runs.zip) has 180,000 local completions at 10 ms and a partial line after `PDOW_END` and `STATS`. | [17](../prompts/driver/17_timing.md) compares damaged and intact captures. The 2 Mbaud watch cannot establish drive effect, attribution of earlier losses or 3 Mbaud behavior. |
| S41, S54 | **Unmeasured cause.** [5 December](../bench/20261205-p66/runs.zip) `f05-item-a` and `220-g16-item-a` gave 1,886 + 9 and 1,873 + 14 reply/local timeouts with zero queue expiries. `Soak::recordStep` splits them by `transmissionPossible`. | 17 correlates admission, handoff, SDK promotion and replies. Check equal-load position timing and shared-image cache behavior before changing policy. |
| T05 | **Unmeasured CI duration.** The [planning test](../../test/CMakeLists.txt) retains 240 seconds. | 17 compares representative durations and machine load. A local pass cannot establish CI performance. |

P1–P5 keep their [existing measurements and exclusions](../prompts/driver/PROGRESS.md#driver-qualification).
In particular, keep the P2 velocity record closed, P4 shared quick stop
excluded and P5 uncertain writes unresolved until explicit reconciliation.
No application policy or optional platform work moved into the core.

### Source comparison and verification

- MotorControl-RS `c2fe491`, clean at entry. Later example and test edits
  left the files below unchanged. `src/Axis.cpp`, `preparePosition`
  checks generation and origin. `include/MotorControlRS/Axis.h` defaults
  `PositionRequest` to relative. Keep the explicit R-09 comparison.
  `examples/common/RtuBusOwner.cpp`, `BusOwner::admit` reserves urgent
  capacity. `examples/probe_cli/DiscoveryApp.h`, `discoverySettle` respects
  outstanding ownership. Keep both boundaries without copying retry policy.
- FieldCore-node `5c824ef2`, clean at entry. Later planning edits left
  the owner unchanged since the numbered handoff at `f715fc90`.
  Keep `startMotor` and `takeMotorResult` in
  `src/devices/rs485_motor/Rs485MotorModule.cpp` as the reference for
  unread results and copy before release.
- The configured GCC 15.1 Release build was current after
  `cmake --build BUILD --parallel 4`. With `ctest --test-dir BUILD
  --no-tests=error --output-on-failure -j 4 -R '^(...)$'`, 99/99 passed.
  The selection used the 77 distinct registered test names in host exits
  other than `planning_validator_contract`, plus the 22 below. Substitute
  the configured build directory and join the names with `|`.

```text
alarm_clear axis bench_campaign_adversarial bench_console_adversarial
bench_session communication_bench console_protocol counter_clear discovery
driver_settings driver_settings_preview nmt_services position_parameters
probe_app probe_app_local probe_console prompt70_settings records
reference_action release_action reviewed_records rs_move_vectors_contract
```

- `python test/package_test.py --compiler g++ --work-dir NEW` passed
  using the resolved compiler path, Ninja and a new directory. Separate
  temporary probes used the fresh exports and the registered native
  compile and link inputs. The expected failures above are outside the
  passing suites.
- `python scripts/check_promptset.py`, `python scripts/check_promptset_test.py`
  and `git diff --check` passed, including all 58 validator tests. Repository,
  generated objects and operation checks passed. Read-only AgentCore
  0.8.1 and 0.9.0 checks skipped only 01 among the selectable paths and
  returned `02_startup.md` next. No live activity, firmware build, release,
  CI dispatch or subsequent assignment was performed.

The [step 01 changes](https://github.com/janhavelka/MotorControl-CAN/commit/26aa1f32612b1412ba06d1fcbc80e19282ee813c)
reached `origin/main` at `26aa1f32`. A fresh fetch showed zero commits
ahead or behind. The prompt validator checked all 340 retained artifacts
at `INDEX` and `HEAD`. The repository, documentation and planning CTest
checks passed separately from the 99 focused cases. The verification
workflow remained disabled with no push run for that revision.

## 02

Step 02 covered startup diagnostics and reset evidence on the host. The
input was clean `main` at `2a023fee`, synchronized with `origin/main`.
The source behind [01](#01) still applied. Two independent reviews of the
C++ owner and Python runners found additional reproducible failures.

### Shortest diagnostic sequence

With startup already attached, use a fresh request ID for each line.
Replace 1 with the affected lane. These queries neither start a check
nor release a result.

```text
@11 startup show 1 wait
@12 startup show 1 activity
@13 startup show 1 activity
```

Take the last sample after another service opportunity. Keep the raw
replies and host times. See [field meanings](../cli_contract.md#startup-activity).

- The console requests 500 ms of passive listening. `advance` means the
  window elapsed without the recipe leaving that phase. Compare `now_us`,
  `owner_us` and `advance_us` across samples. If the owner progresses and
  the recipe time does not, check the supervision call. If both lag,
  inspect owner service and time delivery. A silent console cannot report
  its own stall.
- `since_us` dates the current wait. `read_context` and `discovery` wait
  for shared storage outside the 10 s lane budget. A retained result with
  a console `operation_id` can be inspected with `result ID`. Leave release
  to its owner. A native serial alone is never a console handle.
- For `queued`, check `active_axis` and `commissioning`. A peer can be
  executing, or the lane can still belong to commissioning between uploads.
  Only the active lane owns `cutoff_us`. `marker` shows the owner's request
  slot and generation and whether its terminal awaits collection. A
  refused read retains `admission` and the one-based `step` in `wait`.
  `handoff_us` describes the latest SDO enqueue attempt on the route.
  It can predate the wait. Confirm its identity and outcome against traffic.
- Read `log show` for the retained MCU reason. On the [S2 bench](../../examples/s2_bench/README.md),
  save the raw `s` output separately. `CAN_TASK` reports subscription and
  feeds, `CAN_QUEUE` gives queue pressure and the four timing windows
  restart on that command. `watchdog status` concerns the separate external
  watchdog. When the recipe is idle and the repair console is attached,
  read `repair controller` and `repair bus` in the same boot.

### Reproductions and corrections

[StartupChecks](../../examples/common/StartupChecks.cpp) uses the owner
time supplied by [observeApplication](../../examples/common/ProbeConsoleStartup.cpp).
Only accepted advances update the cached worker time and commissioning
reservation. The [owner](../../adapters/owner/CanBusOwner.cpp) keeps the
latest handoff time and callback result without draining diagnostic history.
Unknown timestamps are distinct from zero. The activity query is passive
in the runtime queue and skips lazy S2 placement. Even malformed selectors
leave storage alone. The maximum-width marker and shared-result JSON
records fit in 506 and 494 bytes including LF against a 511-byte limit.

- **S74, additional host defect fixed.** After both lanes passed, an external
  probe of lane 1 missed while a lane 0 boot recheck waited for that
  discovery. At 355 µs the owner counted the miss but the old code still
  reported lane 1 passed, loss mask 0 and stop mask 0. `START_AXIS` was
  busy with no active check and `channel_` still named lane 1. Suppress
  the self-miss only in a running check. In
  [missWhilePeerRecheckQueued](../../test/startup_checks_test.cpp) the
  loss mask is now 2 and the configured peer-stop request 1, each once.
  The external result stays with its caller. The runtime still owns stop
  admission and logs refusal. No physical stop is inferred.
- **S31 and S74, host controls.** `queuedBehindExpiringLane` holds a
  started check until the exact cutoff and gives its peer a fresh budget.
  `configurationDuringStartupSupervision` keeps the pending lane reserved
  through five map reads with just the seven original writes.
  `laneReturnsDuringPeerRead` preserves a peer's state read for 40 simulated
  seconds and reports a single return without a boot-up. `laneOutage`
  preserves an external discovery for 138 simulated seconds. Neither
  wait steals a result or adds a download. Explicit release permits
  rechecking. A successful return still needs acknowledgement.
  [Console tests](../../test/prompt70_console_test.cpp) withhold
  supervision, inject a foreign read during passive scanning, check marker
  settlement and preserve the existing admission refusal. The
  [S2 fake](../../test/bench_console_test.cpp) checks the real console
  result ID and the whole response after the UART drains.
- **S2 runners, additional host defects fixed.** The ordinary single
  diagnostic already worked. An extra CR, a late or duplicate attachment
  reply and wrong-image output could still pass. A reset that interrupted
  a record could leave a later script write enabled. The
  [console](../../scripts/s2_console.py) and [smoke](../../scripts/s2_smoke.py)
  tests now cover the boot sequence, exact deadlines and simulated
  watchdog diagnostic. Observed restart evidence stops further writes.
  A partial record containing a marker can conservatively stop a burst.
  The [accounting tool](../../scripts/s2_console_account.py) excludes
  windows spanning boot output even across chunks or a long damaged line.
- **S35, flash guard fixed.** A timestamp 1 µs in the future or beyond
  120 s could round into range. Raw boot output could pass despite the
  no-restart requirement. [Both simulated nodes](../../scripts/s2_flash_test.py)
  now reject those cases, enabled or turning evidence and accept exact
  endpoints. The age limit and reset policy are unchanged.
- **S32 and S59, guards retained.** [espCanResetTest](../../examples/common/EspCanRuntime.cpp)
  requires enabled task watchdog, panic and subscription before withholding.
  The unavailable path and existing panic compile fixture stand. A temporary
  host probe of the guard functions with fake SDK calls checked 32 flag and
  subscription cases. It did not execute a reset. `testCloseWithControllerEpisode`
  refuses closure before and during restart backoff, then closes once
  without writes or recovery when the schedule is disabled and no restart
  is owed. The fault episode remains visible.

### Unresolved causes and attended evidence

- **S31 and S74.** [Image A](prompt_66.md) reported pending for 138 s
  and again for 40 s. Its records lack worker and holder evidence.
  [727](../bench/20261210-attended/runs.zip) `322-p1-show` records lane 0
  unavailable and a reservation refusal. No read was retained there.
  In 735, `082-C` through `089-C` show `read_context` at 871, 4192 and
  8649 ms. Release of operation 6 preceded a separate unresolved recheck
  (`107-C-recheck`). Neither the fake waits nor 735 explain the first two
  failures.
- **S35 and S59.** [080 and 115](../bench/20261205-p66/runs.zip) both
  requested `start` with `reset=false` and captured `power_on raw=1`.
  [592 and 594](../bench/20261210-attended/README.md) share
  `offlineSince=460665225` and passive TEC 134. Bus errors rose from
  957351 to 1077844. Run 593 showed `episode=true` and closed the console.
  No port-open or cable cause is established.
- On the attended two-drive fixture record firmware hashes and configuration,
  bindings, generations and both axes' initial and final released, stationary
  state. Correlate an independently timed UART stream from before port open,
  EN, DTR/RTS, supply rails and connector state with owner service gaps,
  queue depth and drops, request IDs, handoffs, TX reports, raw CAN,
  heartbeat and boot-up frames, controller errors and recovery. Preserve an
  independent bus and worker witness through silence. Capture waits before
  changing any state.
- **S32.** The intended panic-enabled image still needs subscription and
  panic output, raw next-boot reason and application log, plus a trace of
  both nodes proving no automatic replay or enabling. Record restoration
  of the original image, policy and fixture. No live port, reset, flash,
  drive action or later stage was run here.

### Independent startup recheck at ea60b6c3

- **Passive listening.** With a 5 µs window and the first worker pass
  at 25 µs, a heartbeat processed at 25 µs counted as heard. The later
  scan also counted the cached heartbeat while that lane waited behind
  its peer. `StartupChecks::observe` now applies the exclusive cutoff.
  `finishDiscovery` dates scan evidence from the lane's own probe.
  `passiveHeartbeatWindow` checks 4, 5 and 25 µs, both before and after
  the scan, and a heartbeat during a live probe. Both lanes still answer.
- **S74.** After a configuration generation change, commissioning held
  the recheck in `queued`. A boot on that lane raised the owner's boot
  count but produced neither the reboot event nor the requested peer
  stop. `StartupChecks::reboot` used the acknowledgement flag to infer
  that a loss had already been reported. It now tracks notification
  separately until the lane passes. `bootDuringCommissioningWait`
  checks both policies, a second boot during the wait and another boot
  after `ACK_REQUIRED`. The configuration change alone requests no stop.
  The fake recorded no downloads. No stop effect was measured.
- **S2 console.** A complete reply followed by the first 12 bytes of a
  watchdog line allowed the next script write. The same split could let
  the last accounting query through. The runner now uses the bench
  marker check and existing bounded quiet interval. It stops on an
  unresolved fragment without claiming a reset. A split human version
  reply still works. A stale ID 9 or contradictory error reply no longer
  admits a script. Both runners refuse a damaged reset before the banner.
  Smoke preserves the first terminal and fails a duplicate or partial tail.
- **Accounting and flash guard.** Removing the newline after counter 7
  joined a boot to that record and incorrectly allowed comparison from
  7 to 11. The checker now skips the contaminated baseline and excludes
  3 through 11. Both simulated release captures previously passed with
  reset metadata. The guard checks `reset=false` and replays the bytes
  it hashes. The age limit, attended alternative and reset policy stand.
- MotorControl-RS advanced to clean `ee2a29eb` during the review. The
  owner and motion paths were unchanged since prompt 01. FieldCore-node
  at `b788b398` was also unchanged since prompt 01. In the revised RS
  `scripts/bench_probe.py`, `drain_startup` still rejects unexpected
  structured replies and incomplete input. Keep that exclusion with the
  S2 image's own diagnostic syntax. The original physical questions and
  attended capture requirements above remain open.

#### Recheck verification

The recheck used GCC 15.2, Ninja, Release and `-Werror` in
`BUILD=.build/recheck12`. `cmake --build BUILD --parallel 3` passed.
`ctest --test-dir BUILD/test -N -R '^(...)$'` listed all nine
[required cases](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/02_startup.md#exit). With their names
joined by `|`, `ctest --test-dir BUILD/test -R '^(...)$' --no-tests=error --output-on-failure -j 2`
passed all nine after the passive window fix. The same selection method
covered the following additional cases in `BUILD` or `BUILD/test`.
The 35-case run with `-j 3` timed out on `firmware_build_contract` at
90 s. It passed alone with `-j 1` in 87.65 s. The test creates temporary
SDK fixtures. No assertion failure was observed and the timeout is
unchanged. The final native rebuild and reruns with `-j 2` passed.

```text
axis position_parameters firmware_probe node_supervisor supervisor_recovery
device_evidence pdo_experiment soak soak_transcript bench_route probe_app
settings_owner can_bus_recovery can_bus_health driver_settings motion_limits
firmware_build_contract documentation_contract planning_integrity stack_check_contract
rs_move_vectors_contract s2_evidence_contract s2_soak_contract s2_bench_contract
s2_bench_console_contract discovery records reviewed_records probe_app_local
probe_console console_protocol probe_settings_app record_console stop_line multi_axis_console
storage_placement axis_storage capacity_n1 capacity_n8 capacity_n32 capacity_n3 soak_n3
supervised_transfer probe_commissioning_app hardware_watchdog capacity capacity_mismatch
```

- `python -m unittest discover -s scripts -p 's2_*test.py'` passed 702
  simulated tests during the review. The final nine cases above include
  the affected console, accounting, smoke and flash suites.
- `python scripts/check_repository.py`, `python scripts/generate_version.py check`,
  `python scripts/generate_lichuan_objects.py --check` and
  `python scripts/check_lichuan_operations.py` passed.
  `doxygen Doxyfile` (1.13.2) and `scripts.verify.check_documentation(ROOT)`
  passed with 58 headers, 7308 members and 228 free functions.
- `python scripts/check_promptset.py`, `python scripts/check_promptset_test.py`
  (58 tests) and `git diff --check` passed. No live port, reset, flash
  or motor action was used.

#### Recheck handoff

The [implementation](https://github.com/janhavelka/MotorControl-CAN/commit/0b5baacc4d6219936c7c6b5eef3ec0feb5a1adea)
reached `origin/main` at `0b5baacc4d6219936c7c6b5eef3ec0feb5a1adea`.
A fresh fetch and remote lookup agreed, with zero ahead or behind.
`python scripts/check_promptset.py --check-git-ref` verified 340 artifacts
for both `INDEX` and `HEAD`. The verification workflow remained manually
disabled. Windows GCC, full Linux GCC and Clang with sanitizers, Arduino
and ESP-IDF jobs remain [deferred](../prompts/START_HERE.md#agentcore-in-vs-code).

- A combined rerun on this commit passed 67/67, including
  `firmware_build_contract` in 61.38 s. The same CTest command in
  `BUILD` with `-j 2` used the nine required names and the 47 additional
  names above as prefixes (`-R '^(...)'`). `-N` also selected the driver
  settings and device evidence examples, discovery bench, scan and
  preview, bench route transcript, axis session and change, and the
  native, contract and adversarial bench console tests.
- `python scripts/check_firmware.py --target s2` lacked ESP-IDF 5.5.5.
  The installed 6.0.1 checkout failed the source check at
  `components/esp_driver_twai/esp_twai_onchip.c`. The S2 compiler
  built `StartupChecks.cpp` separately with 3 SDO channels and 8 PDO
  routes. The full S2 image still needs the pinned SDK.
- Initial Arduino checks encountered a missing Python interpreter and a
  compiler outside the build environment's path. With an isolated
  PlatformIO 6.1.19 environment and the pinned compiler, the cold build
  exceeded 600 s. After its compiler jobs finished, the incremental
  `check_firmware.arduino_build` linked the S3 fixture and verified 156
  compiler inputs. A fresh `python scripts/check_firmware.py --target arduino --build-dir .build/recheck12-arduino-verified`
  on `0b5baacc` passed the standard build (349 s) and input check
  (156 entries) with unchanged timeouts. No historical image or capture
  was replaced.

### Step 02 checks and handoff

The [runner fixes](https://github.com/janhavelka/MotorControl-CAN/commit/07adf9a174f08689d414d186183cf062911ec7f0)
and [owner, console and tests](https://github.com/janhavelka/MotorControl-CAN/commit/8e6a0f48493ed5f093d713571b50dd43f11c2962)
reached `origin/main` at `07adf9a1` and `8e6a0f48`. Fresh fetches showed
zero ahead or behind. The verification workflow remained disabled with
no push runs on these commits. Exact-commit CI stays [deferred](../prompts/START_HERE.md#agentcore-in-vs-code).

- MotorControl-RS `c2fe491` had concurrent edits outside the compared
  files. Ownership is unchanged since prompt 01.
  `examples/probe_cli/DiscoveryApp.h`, `discoverySettle` respects outstanding
  work and `examples/common/RtuBusOwner.cpp`, `BusOwner::admit` protects
  commissioning. Keep these boundaries without borrowing retries.
  FieldCore-node advanced from `5c824ef2` with planning edits to clean
  `6b1a566e`. `src/devices/rs485_motor/Rs485MotorModule.cpp` was unchanged.
  Keep `startMotor` refusing unread results and `takeMotorResult` copying
  before release.
- `cmake --build BUILD --parallel 5` and
  `ctest --test-dir BUILD -R '^(...)$' --no-tests=error --output-on-failure -j 3`
  passed on GCC 15.1 Release after the last runner corrections. `-N`
  confirmed all nine [requested cases](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/02_startup.md#exit).
  All 24 tests passed with the additional cases below. Join the names with `|`.

```text
can_bus_health supervisor_recovery console_protocol s2_bench_contract
s2_bench_console_contract s2_evidence_contract s2_pdo_contract
s2_soak_contract s2_uart_compare_contract s2_changes_transcript
s2_soak_transcript s2_trial_transcript probe_console firmware_build_contract discovery
```

- `python scripts/verify.py --mode full --compiler gcc --jobs 8 --build-dir OUT`
  passed repository, generated inputs, registration, 206/206 CTest cases
  and package checks. Its final Doxygen step failed on a same-page
  Markdown link in the new CLI table. Replacing it with the section name
  and rerunning `doxygen Doxyfile` and `scripts.verify.check_documentation(ROOT)`
  passed with 58 headers, 7296 members and 228 free functions. The S2
  fake now drains the long reply before checking its length. The runner
  regression counts isolated ROM output as restart evidence without
  misclassifying it as malformed JSON.
- `python scripts/check_firmware.py --target s2` with the pinned ESP-IDF
  5.5.5 SDK and `--target arduino` with PlatformIO 6.1.19 both compiled,
  linked and checked their inputs. These were local builds before the C++
  commit. The historical bench image did not change.
- `python scripts/check_promptset.py`, `python scripts/check_promptset_test.py`,
  `git diff --check` and `git diff --cached --check` passed. The staged
  and committed artifact checks covered 340 files. Read-only checks of
  the installed AgentCore 0.8.1 and registered 0.9.0 loaders agreed on
  25 selectable files, 01 and 02 complete and `03_recovery.md` next.

**Host step 02 complete.** [03](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/03_recovery.md) is next.
No driver package changed qualification status.

## 03

The [recovery assignment](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/03_recovery.md) started on
clean, synchronized `main` at `dfa9df40`. The velocity refusal in [01](#01) still
reproduced. Step 02 changed startup and owner diagnostics, without changing
the bench's limit copy. All new traffic counts below are host handoffs.
The installed bench image was left untouched.

### Presence and explicit recovery

- **S50 and S51, narrowed.** In [the retained runs](../bench/20261210-attended/runs.zip)
  image N shows node 2 Degraded in `330-unplug/console-10.jsonl`, Offline
  beside an Online peer in `331-unplug2/console-00.jsonl`, then
  `node_unavailable` in `331-reacc`. On O, `348-reaccO` reached Online
  after `reuse accept`. This remains evidence of one explicit recovery.
  [Marker exhaustion](#route-recovery) and the probe limit are separate issues.
- **Capture ordering, fixed.** In [the supervisor fake](../../test/node_supervisor_test.cpp)
  a fault at 1 µs preceded bus-off at 2 and a strict boundary at 3.
  A `581#4345230016000000` reply captured at 3 but processed at 6 could
  restore Online. A matched reply could settle a transfer. Presence requires a separate capture check.
  [Owner diagnostics](../../adapters/owner/CanBusDiagnostics.cpp) keep
  raw history and record eligibility at delivery. [NodeSupervisor](../../examples/common/NodeSupervisor.cpp)
  checks it for managed and ordinary observations. The outage still
  freezes the display with `notObserved`. On resumption an old fault or
  Online indication cannot carry over. A current boot may establish the
  boundary. Service captures at it, intervals touching it and unknown
  capture times cannot qualify. Exact and bounded controls starting
  1 µs later can. A later timeout cannot qualify the earlier abort.
- **Return notification, fixed.** In [laneOutage](../../test/startup_checks_test.cpp)
  a delayed node 2 reply captured at its earlier boot raised return mask
  2 while still unresolved and consumed the next real return. Both
  [startup](../../examples/common/StartupChecks.cpp) and the
  [runtime projection](../../examples/common/CanRuntimeMotion.cpp)
  now reject that evidence. No recheck, stop or upload follows the
  delayed reply. The next fresh heartbeat announces one return.
- **Probe and peer controls.** In [exhaustedProbeSchedule](../../test/supervisor_recovery_test.cpp)
  the read and three lost markers produced eight handoffs including
  four cleanup aborts. Scheduled probes were 40,000 µs apart. Four
  excluded pairs left `reuseStopped=false`. A heartbeat restored
  presence only. Exhaustion and NMT Stopped each suppressed transmission.
  After a boot retired the pairs and eligibility returned, the ninth
  frame was a `1000:00` upload. These timings belong to the fake.
- In [exhaustedMarkerWithUncertainWrite](../../test/owner_self_repair_test.cpp)
  the node 1 write timed out at 1,001 µs. Its only marker also timed
  out. Node 2 answered at 2,005 µs. Explicit acceptance with no eligible
  pair reported `MARKER_UNAVAILABLE` at five handoffs. Quarantine refused
  acceptance. The separate no-marker choice and explicit acceptance
  remained at five with accepted correlation. The observed-boot and
  explicit marker case ended at six without that mark. Both kept the
  original uncertain write and unread peer result. There is no new retry,
  reacceptance, enable, fault clear or motion policy.

### Snapshot and arming evidence for 06 and 12

Follow the [operator sequence](../../examples/s2_bench/README.md#refresh-motion-evidence)
and [P5 ownership](../prompts/driver/23_faults.md#work). On recovery,
preserve outstanding results and resolve the route explicitly. Retire
stale idle reservations. Confirm the physical binding independently,
finish any PDO setup, then acquire and release a checked snapshot on
each affected node. Declare the actual wiring, supply all separate
prerequisites, arm again and submit a new request. An application must
check each step before continuing.

[BenchRoute](../../examples/s2_bench/BenchRoute.cpp) and its
[grant tests](../../test/bench_route_test.cpp) establish the following.

- Changing just the declared model previously allowed all 38 reads and
  published the pair. A mismatch now ends after nine ordinary identity
  uploads with no grant or limit projection. A crossed request or reply
  COB-ID could also pass `rememberLimits`. Both projections must match
  the exact channel, binding and node generation. Failed retention leaves
  the previous pair untouched.
- **Q20.** After identity confirms the fake channel, 22 one-use grants
  cover `2400:00–08`, `1001`, `603F`, `60FD`, six homing reads,
  `2202` and `607D:00–02`. Seven intervening ordinary state fields use
  no grants. Limiting the remaining serials to each value from 0 to 21
  blocks the corresponding upload before handoff and publishes no
  snapshot. With 22 available the record has 38 successful uploads and
  zero downloads. The application supplies this review. A confirmed
  channel alone is insufficient. No polling decision or read-effect
  claim changes.

[Console regressions](../../test/bench_console_test.cpp) call
`route.begin` directly. The rig's usual arming helper would supply fresh
limits. The fake's separate mode and enable prerequisites are outside
the recovery and move counts. The snapshot uses `iN,trial`. After its
release, `BenchRoute::copyLimits` supplies both original projections to
[arm](../../examples/s2_bench/BenchConsole.cpp).
[ProbeMotion::limitPolicy](../../examples/common/ProbeMotion.cpp)
uses the current decision state, including effective `2101`. The
position and velocity armings made 29 and 20 uploads respectively,
with zero downloads.

| Separate host cases | Observable result |
| --- | --- |
| Missing snapshot, node 2 only, unknown selector 10, or DI1 newly active at arming | Guard refused node 1 with zero requests and zero admissions. A complete snapshot alone cannot open a closed guard. |
| Lost `60FD` during refresh | Before repair, an older pair could still authorize 27 requests including six downloads after marker recovery. The interrupted read now publishes no pair. A subsequent successful snapshot cannot revive the old velocity arming. |
| Unrelated readiness read lost at `60FF` | 15 uploads, one cleanup abort and one `1000:00` marker. The route reopened with the same node and configuration generations. `requalifications` advanced. The bench now checks that count on both typed and console paths. Even before closing the session the earlier arming refused a move with zero admissions and zero frames. |
| Independent PDO case | The same owner transition used by [PdoExperiment](../../examples/s2_bench/PdoExperiment.cpp) advances the configuration only. Simulating the transition issued zero frames. No real PDO mapping was attempted. |
| Both independent invalidations above | Old copy refused. Guarded move 4 produced zero frames. Fresh acquisition and release, then rearming, made no motion admission. Only new move 5 produced 27 requests including six downloads and a simulated 16-step result. The peer snapshot kept its original windows. |
| Server abort on `607D:00` | 36 uploads and no drain. The previous arming could still start a move with six downloads. Admitting the snapshot now retires the old pair and arming on this axis. Both the old request path and a new arming without a successful refresh send zero motion frames. |

**Elapsed age is independent of route validity.** At 3 s, move/velocity
caps of 1/15 s previously rejected the transfer with `moveAgeUs` and
the request failed for missing DI facts. It now completes like off/off
with 47 requests, seven downloads, two admissions including the stop
and one HALT. At 15/1 s the velocity cap rejects the transfer. With a
previous good copy, a failed second copy and a cap then set to off,
the old implementation also sent 47 requests. Discarding both projections
on transfer failure now gives zero. The setter itself still publishes
only a successful pair.

With 15/5 s caps the move at 15,000,000 µs and velocity at 5,000,000 µs
from the oldest DI acquisition pass admission. The first service turn
1,000 µs later invalidates each before handoff. At cap + 1 µs
`getDriveInputFacts` rejects each at admission for elapsed age.
All four send zero frames. With caps off a position move completes with
27 requests. No timeout or policy default changed.

### S61, S62 and the tracked runners

[Multi-axis discard](../../test/multi_axis_console_test.cpp) follows a
boot after the trigger. One move remains uncertain and invalidated, the
other observed. A changed binding refuses discard. The unique original
route permits local discard despite the node generation change. Both
results remain byte-identical with zero transmissions. The peer's record
survives. [Single-axis tests](../../test/record_console_test.cpp) cover
the other route and selection refusals.

The [soak archive](../bench/20261210-attended/soak.zip) is evidence only.
In `soak4h-20261211b` the resync counters changed during the cycle 3
interruptions. Cycle 4 captures 0362 and 0379 refused stale limits.
The historical `pause005/s61-arm` workaround, trial 922, made 18 witness
uploads and zero downloads. The local discard alone sends nothing.
On image R, `c000/0016` migrated both TPDO configurations to 2 before
`c001/0064` refused motion. These were expected refusals. The present
host counterexamples above do not identify the sole cause of any
physical run.

Offline replay through [s2_bench](../../scripts/s2_bench.py) and
[the console runner](../../scripts/s2_bench_console.py) matched all six
`resume005` captures. Trials 920 and 921 refused memory (exit 2).
Trials 925 and 926 completed with 38 uploads each (exit 0).
`T!r1,925` and `T!r2,926` matched the addressed releases. Only later
requests 912494 and 912726 in c006 show `OBSERVED`. The examples now
separate acquisition, review and release. A console admission is
insufficient. Review `tailLost` separately even on exit 0.

A fake boot followed by a valid ping previously allowed a trial or
release. Captured boot markers, including split markers, other image
banners and ROM rows, now interrupt the sequence. A partial unresolved
marker blocks sending without asserting a reset. During preflight the
runner sends only the ping and reserves no trial. Ambiguous inventories,
a different held trial, duplicate reply fields and an acknowledgement
already buffered at ping cannot validate an addressed release. This
covers observed bytes only. No causal inference about a real reset follows.

### Separate attended checks still needed

Both checks need the [current bench rules](../prompts/COMMON.md#current-bench-rules).
Record the exact build, drive firmware, wiring, physical node identities,
bitrate, initial settings and an independent cutoff. Start with both
drives released and the marked shafts still. Capture UART, owner time,
traffic from an independent listen-only observer, operation IDs and
service gaps. Verify restoration on both axes at the end.

- **Replug, [23 · P5](../prompts/driver/23_faults.md#work).** Isolate
  node 2 while node 1 remains readable. Record loss, both sides of
  reconnection, heartbeat versus boot, probe times, excluded pairs,
  late or duplicate replies and the exact recovery decision. Correlate
  bus capture order with host delivery for H04/Q18. Re-identify before
  reuse. Check for no implicit acceptance, fault clear, enable or replay.
  Keep any uncertain write unresolved until independently reconciled.
- **pause005, [12](../prompts/driver/12_integration.md) and
  [26 · P8](../prompts/driver/26_handoff.md).** Retain a measured record
  and a peer result across interruption. Compare a node generation change
  on the unique original route with a changed binding. Check local
  `record drop` without the witness arming. Check holds and heap before
  and after `u` separately. Preserve unread operations. Verify the stale
  refusal and the full sequence above after resync and, in a separate
  run, after reviewed TPDO setup. Capture each release, effective levels,
  original windows, stop evidence and zero unintended downloads. Observe
  any separately authorized new request at the shaft and on CAN.
  Check the restored PDO baseline, release and standstill.

### Independent recovery recheck at 3270f90e

Reopened the [original assignment](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/03_recovery.md)
and compared its changes with the current consumers. Rechecked runs
330, 331 and 348 and the pause005, cycle 4 and resume captures in
the [attended archive](../bench/20261210-attended/README.md).
The replug and pause005 checks below still need an attended fixture.

- A reply captured at the strict boundary of 3 µs, processed at 6,
  followed by a valid reply at 8, counted twice. Reversing eligibility
  and leaving the second capture untimed lost both observations. A
  later miss could even supply an earlier abort's time and count a
  second timeout. [Owner history](../../adapters/owner/CanBusDiagnostics.cpp)
  now retains eligible replies by class in the current node generation.
  The [supervisor](../../test/node_supervisor_test.cpp) counts one reply
  in either order. The miss at 18 leaves the last success at 8. A fresh
  heartbeat no longer reissues a boot from before recovery at the same
  clock tick. With the new per-channel history and two channels,
  Linux x86-64 GCC 13.3 measured 352 bytes for `Health` and 18,704
  for `CanBusOwner`. These sizes apply only to that host build.
- Reinstalling a copied pair after a drain produced 47 simulated
  requests including seven downloads and two motion admissions. The
  [route](../../examples/s2_bench/BenchRoute.cpp) now checks the earlier
  acquisition against the last reopening and replacement start. Clearing
  statistics cannot restore the pair. Quarantine still blocks use.
  The [console regression](../../test/bench_console_test.cpp) also
  interrupts the replacement during upload 36 or after all 38 reads
  before the terminal. Both leave zero downloads and no usable copy.
  Steps 06 and 12 must wait for success, review and release the record,
  rearm on the same binding and submit a new request.
- A second inventory could send `Ti1,7` or `T!r1,7` against contradictory
  records. The tracked runners now stop at the ping on that ambiguity,
  a split second inventory or an early response. The extra inventory
  also blocked the request beyond the console's 256-byte read or the
  trial runner's 4096-byte read. The campaign ledger stayed untouched.

MotorControl-RS advanced from clean `ee2a29eb` to `b9151b18` with
concurrent probe and bench edits. FieldCore-node advanced from clean
`b788b398` to clean `12f5d5ea`. The inspected behavior stayed
unchanged since prompt 02. Keep the epoch check in
`src/Axis.cpp` (`preparePosition`), pending work exclusion in
`examples/probe_cli/DiscoveryApp.h` (`discoverySettle`) and the unread
result guard and copy before release in FieldCore-node's
`src/devices/rs485_motor/Rs485MotorModule.cpp` (`startMotor` and
`takeMotorResult`). Rechecked the manual pages and EDS entries listed
below. Q20, the fixture-only width and all device claims are unchanged.

The Release rebuild passed all 164 native executables. The nine
required native cases and both runner contracts passed through CTest.
The runner contracts also passed on Linux. Use the same build for
the [stop checks](#independent-stop-recheck-at-3270f90e).

```powershell
$B = '.build/recheck12'
cmake --build $B --parallel 5
ctest --test-dir $B --no-tests=error --output-on-failure -j 2 -R '^(node_supervisor|supervisor_recovery|sdo_reconciliation|owner_self_repair|bench_route|bench_console|multi_axis_console|record_console|motion_limits)$'
ctest --test-dir $B --no-tests=error --output-on-failure -j 1 -R '^(s2_bench_contract|s2_bench_console_contract)$'
```

The [combined fixes](https://github.com/janhavelka/MotorControl-CAN/commit/17ea1e6bb1ff0f3792dc796814d9105a9e2c354d)
reached `origin/main` at `17ea1e6b`. Fetch and remote inspection showed
zero divergence. The S2 bench image built and linked with the pinned
ESP-IDF using `python scripts/check_firmware.py --target s2` (588
compile entries). See the [combined verification](#independent-stop-recheck-at-3270f90e)
for the remaining host checks and CI status.

### Step 03 checks and handoff

The [owner and return checks](https://github.com/janhavelka/MotorControl-CAN/commit/032bb312589acb4acadc6739fe0df9840bef50e3)
and [refresh changes](https://github.com/janhavelka/MotorControl-CAN/commit/fe9668a6a91465e6b20ce7014229617fced51788)
reached `origin/main` at `032bb312` and `fe9668a6`. Fresh fetches showed
zero divergence. The disabled workflow had no push run for either
revision. [Exact-commit CI](../prompts/START_HERE.md#agentcore-in-vs-code)
remains deferred. The portable core and generated ledger did not change.
The bench keeps one additional 32-bit count per slot. The three eligibility
flags fit existing host padding (`Health` 296 bytes, `CanBusOwner` 18,592).
No target memory or timing qualification follows.

- Rechecked the CL86-C English and Chinese 86C CANopen manuals,
  p. 8 and pp. 16–18 (EN), p. 8 and pp. 17–19 (ZH), and
  `LC_StepDriverCAN_V1.1.eds` sections `2101`, `2202`, `2400`
  and `607D` with their subindices. Keep the
  [I/O comparison](P7_io.md) and [Q20](../device_conflicts.md#could-reading-an-error-erase-evidence-q20)
  open where applicable. The EDS says U8 for `607D:00`. The fixture's
  measured U16 remains fixture-specific. Use `2101` for observation
  only despite EDS write access. No new device claims or writes.
- MotorControl-RS moved from dirty `9099eab` to dirty `268b2d8` with
  concurrent ESS work. The inspected paths had no diff. Keep the
  configuration and reference checks in `src/Axis.cpp`, `preparePosition`,
  and the pending work exclusion in `examples/probe_cli/DiscoveryApp.h`,
  `discoverySettle`. Leave retry policy local. FieldCore-node was clean
  at `6b1a566e`, unchanged since prompt 02. Keep the unread result guard
  in `src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor`, and
  copy before release as in `takeMotorResult`.
- Parallel work separated supervisor and startup changes, discard tests
  and runner checks. Independent reviews challenged delayed returns,
  channel matching, product identity, old arming copies, boot output and
  release attribution. The recovery, grants and limits reviews returned
  partial findings. The lead checked those findings against the combined
  tests. No new S61 discard defect reproduced.

The full verifier passed all 206 registered cases in its CTest selection,
package isolation and relocation, generated inputs, repository checks
and Doxygen. The S2 and Arduino gates built and linked locally. The
focused selection passed 11/11 again after the final runner and test
edits. The extended selection passed 21/21 with `-j 3` on that build, adding
`network_receive_time`, `supervised_transfer`, `can_bus_health`,
`can_bus_recovery`, `startup_checks`, `can_runtime_motion`,
`bench_route_transcript`, `s2_trial_transcript`, `s2_console_contract`
and `s2_smoke_contract`. Commands used with the exported IDF 5.5.5
environment for the S2 build were

```powershell
python scripts/verify.py --mode full --compiler gcc --jobs 8 --build-dir C:/esp/build/can03
python scripts/check_firmware.py --target s2 --idf-path $env:IDF_PATH --idf-python "$env:IDF_PYTHON_ENV_PATH/Scripts/python.exe" --temporary-root C:/esp/build/can03/tmp --build-dir C:/esp/build/can03/fw-s2
python scripts/check_firmware.py --target arduino --build-dir C:/esp/build/can03/fw-arduino
$B = 'C:/esp/build/can03/20261227T132056834632Z-64788-kxvrag3s/native'
$filter = '^(node_supervisor|supervisor_recovery|sdo_reconciliation|owner_self_repair|bench_route|bench_console|multi_axis_console|record_console|motion_limits|s2_bench_contract|s2_bench_console_contract)$'
cmake --build $B --parallel 6
ctest --test-dir $B -N -R $filter
ctest --test-dir $B --no-tests=error --output-on-failure -R $filter
```

The two example commands in [Refresh motion evidence](../../examples/s2_bench/README.md#refresh-motion-evidence)
with `--dry-run` produced `p` followed by `Ti1,503,K519ebd66` and
`p` followed by `T!r1,503,Kaffd4d99` respectively. No live port, reset,
flash, motion or queue launch.

The first check caught a missing direct link from 06 to 03. Restored
the prerequisite link alongside the results. `python scripts/check_promptset.py`,
`python scripts/check_promptset_test.py` (58/58), `git diff --check` and
`git diff --cached --check` passed. After staging,
`python scripts/check_promptset.py --check-git-ref INDEX` checked 340
artifacts. Repeat the same check on `HEAD` after commit.
Read-only checks with AgentCore 0.8.1 and the registered 0.9.0 loader
agreed on order, dependencies, 25 selectable paths, three completion
marks and `04_stop.md` next.

**Host step 03 complete.** [04](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/04_stop.md) is next.
No driver package changed qualification status.

## 04

**M15 and S55 · host verification.** The [step 01 disposition](#01) and
[earlier checks](#wired-stop) still apply to the individual paths at
`29cd76bb`. The fitted compiler gate already existed. Step 04 tested the
combination under pressure and corrected four gaps in the application.
All times below are synthetic. Counts are calls or simulated handoffs.

### From the command to the line

- [Direct dispatch](../../examples/common/ProbeConsole.cpp) handles
  `stopline stop` despite a full ordinary reply queue. An ID already
  in use still reaches [dropRefusedStop](../../examples/common/ProbeConsoleMotion.cpp).
  A parsed `stop all` with malformed arguments drops the attached line
  and starts no new drive operation. The group grammar has no deadline
  suffix. A valid group drops the line before per-member admission.
- [Queued dispatch](../../examples/common/ProbeConsoleRuntime.cpp)
  gives a line STOP the group control slot. Duplicate ID, held slot or
  board refusal still attempts the local write. With output blocked,
  `wiredStopRetainsItsResult` kept the result of the one commanded write
  through a subsequent write with the opposite result. A failed STOP
  reports UNKNOWN and uncertainty even when a later local repair succeeds.
- A release is ordinary work. `submitLine` checks the button and
  captures the eligible STOP generation. `startLine` rechecks after deferral and
  the board guard. Both paths reach `dispatchStopLine` for current button,
  [watchdog](../../examples/common/HardwareWatchdog.cpp) where fitted,
  and [line](../../examples/common/StopLine.cpp) checks. A successful
  release writes RUN. It issues no drive command.
- [Runtime fakes](../../test/can_runtime_motion_test.cpp) blocked output
  with `@6 caps` and queued `@7 stopline release`. From both STOPPED and
  RELEASED the existing cases covered a duplicate stop at the same time,
  a new STOP and lost health. The added watchdog cases used a 500 µs
  half-period and 10,000 µs trip gap. They injected nine interruptions
  from each state. These were `stop all deadline 1` delayed 6,000 µs,
  failed STOP write, backward time, gap equality, failed permit read,
  low permit, stuck channel, blocked axis and failed WDI write.
  All 18 produced zero extra RUN raises during repair and drain, zero
  CAN frames and `stopline_release_superseded` (detail 7). The failed
  write could leave the fake high until STOP succeeded. Each new
  explicit release then raised RUN once. A qualified uninterrupted
  queued release also raised it once.
- [Direct checks](../../test/stop_line_test.cpp) require a healthy
  service at the exact release timestamp with zero gap. With no WDI
  and a 500,000 µs gap, 499,999 passed and 500,000 failed even after a
  later STOP. A new service and release at 500,000 followed by service
  at 1,000,000 tripped at equality. Failed and low permit reads both
  invalidate queued intent. Only the low read is a known value.

### Owner and board corrections

1. **Old watchdog pass.** A lost health report after service at
   400,000 µs allowed the same completion to toggle WDI again at
   500,000. [repeatedPassAfterLoss](../../test/hardware_watchdog_test.cpp)
   failed before the fix. `HardwareWatchdog::service` retains the last
   completed timestamp across failed samples and trials, rejects
   regression and future time and cannot requalify on a repeat.
   No pass, regression, future time, stuck channel and hold/resume
   all kept the original four writes. Fresh passes at 600,000, 700,000
   and 800,000 provided a baseline and two edges. Only an explicit
   release then succeeded. With service at 200,000 and the edge at
   300,000, release passed at 1,199,999 and failed at 1,200,000.
2. **Clock loss.** The [ESP loop](../../examples/common/EspProbeMain.cpp)
   previously cast the raw timer to unsigned before board input sampling.
   In the review fake a pending stop-button edge plus a sample of −1
   replaced the last line time of 11,000 µs with `UINT64_MAX` and
   admitted a board request at that time. The owner now checks the
   platform clock first. Invalid boot time inhibits startup. A failed
   sample skips input sampling, withholds WDI and attempts STOP at the
   last line time. Timed dispatch requires a valid sample.
   [Platform tests](../../test/esp_probe_platform_test.cpp) check
   negative and backward samples and the failure latch. In
   [failedOwnerClock](../../test/board_io_runtime_test.cpp), with and
   without chip metadata and with good or failing GPIO, the pulse count
   stayed at three, trip count at one and group ID at zero. A failed
   output remained UNKNOWN until repair. No frame or stop result was
   inferred. The MCU task watchdog remains a separate facility.
3. **Plain fitted line.** A completed owner turn could keep RUN high
   despite a failed axis. The [board service](../../examples/common/CanRuntimeBoardIo.cpp)
   now uses controller, channel and axis health for both line types.
   The busy-channel test with an unsent stop now drops RUN and blocks
   release. Its line-trip group reports UNCONFIRMED before the separate
   input reply 410. The test originally read just the first line. It
   now checks both records. A second review exposed a delayed GPIO
   service renewing the pass. `delayedOwnerPass` reproduced a release
   at owner age 500 µs with a 500 µs gap and a 100 µs GPIO delay.
   `StopLine::serviceOwner` now bounds release by the older evidence.
   Age 499 passes, 500 refuses. Rechecking a pass adds no WDI edge.
4. **Incomplete board overrides.** On a synthetic S3, TX8/RX9 and
   RUN4 high, declaring permit high with pin −1 could omit the readback
   and allow RUN. The original predicate also accepted a permit without
   RUN. [Final board validation](../../examples/common/FirmwareProbe.cpp)
   now checks the facts after overrides and before GPIO installation.
   [wiredBoardPins](../../test/firmware_probe_test.cpp) failed on the
   missing permit pin before correction. It verifies both target
   mismatches, missing levels or pins, conflicting roles, reserved pins,
   capabilities and pulse timing. The default has no pins, controller
   or declared chip. The wired checks use synthetic host GPIO capabilities
   and the separate SDK compile test below.

### Per-axis results while service continues

[Multi-axis console](../../test/multi_axis_console_test.cpp) blocked
output with both simulated moves running. Health loss tripped the line.
The failed STOP left the fake high, state UNKNOWN, GPIO detail 17.
Before console service there was no group. After 70 turns the group
reported UNCONFIRMED. Axis 101 lacked prerequisites and refused without
a controlword. Axis 102 observed its one quick stop
(`602#2B4060000B000000`). A local repair dropped the output. The
group and both rows survived the next 400 turns unchanged. Forcing
the first move to finish produced its own `000F` rearm on node 1.
That explains the extra word seen during test development. It was
neither another quick stop nor a RUN write.

In [the direct group test](../../test/group_stop_test.cpp) with complete
prerequisites, both axes observed their HALTs, one `010F` each, despite
the failed line write. The successful group result retained the
separate output failure. These tests require running service. They
cannot show that a clock failure will deliver group work.

### Review and sources

- Independent checks split direct watchdog and line behavior, group
  outcomes and owner integration. The initial integration review returned
  the unsigned time, plain line health and missing pin counterexamples
  before ending early. A second reviewer checked the integrated changes
  and identified the delayed owner case. The combined tests above
  resolved these findings. No additional queued STOP ordering defect
  reproduced. The installed library, drive settings, automatic recovery
  policy and MCU watchdog subscription remain unchanged.
- MotorControl-RS moved from dirty `268b2d8` to dirty `a17959b`.
  Rechecked `examples/probe_cli/OwnerWatchdog.h`, `completed`, called
  after the owner's console and output work in `ProbeApp.cpp`. Retain
  completed-pass evidence and the independent member observations in
  `GroupApp.h`, `serviceGroupStop`. FieldCore-node stayed clean at
  `6b1a566e`. Its `src/system/WatchdogRuntime.cpp`, `endLoop`, requires
  a feed decision before `hardwareFeed`. Keep MCU supervision separate
  from external WDI and do not import a machine quorum.
- Reopened the original 86C CANopen manuals (EN pp. 8, 17–18 and ZH
  pp. 8, 18–19) and `LC_StepDriverCAN_V1.1.eds` sections `2101`
  and `2400`. Keep the [prompt 62 interpretation](prompt_62.md).
  The function table names codes 5 and 6. The effective level and
  assignment cannot prove motion response. The EDS allows writes to
  `2101` while the manual lists a monitor. This step only used fakes.
  No drive capability, supervisor part timing or physical wiring was
  inferred from an SDK setting.

### Electrical checks still needed

For [25 · P6 work 2](../prompts/driver/25_homing_io.md#work) on a
separately attended, independently protected fixture, identify the
board, watchdog circuit, drives, firmware, loads and initial settings.
Use an independent cutoff, bounded travel and shaft observation.
Verify the actual terminal assignment and polarity, open wire and
permit behavior before any travel. Test DI functions 5 and 6 separately
on each drive. Capture raw input, RUN, WDI, WDO, permit and reset,
CAN order, measured latency and stopping travel under load. Record
owner service gaps, response on both axes, alarms, final drive state,
holding and standstill. Check a frozen host, lost power, return of
supply and reset with the actual circuit. Determine what each drive
requires for rearm and verify there is no unintended restart or replay.
Retain uncertainty, restore the baseline and confirm both axes released
and still. No safety rating, electrical test, live port, reset or flash
is part of this host result. Never load the synthetic fixture on a board.

### Independent stop recheck at 3270f90e

Replayed the [original cases](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/04_stop.md) on host
fakes. Three more failures reproduced.

- An expired release at 500 µs could be followed by a successful
  release at 499. [StopLine](../../examples/common/StopLine.cpp) now
  checks time against refused releases too. Boot clears qualification
  and allows a new clock starting at zero.
- After health loss or a HOLD trial, delayed completions from before
  the interruption could supply three WDI writes and let RUN rise.
  [HardwareWatchdog](../../examples/common/HardwareWatchdog.cpp) now
  uses the line's owner check. Only passes completed after the loss
  qualify. Rechecking an old pass cannot feed WDI.
- With [output blocked](../../test/can_runtime_motion_test.cpp), owner
  service at 51,900 µs and a pulse at 52,000 previously allowed one
  RUN write at 61,900 with a 10,000 µs gap. Owner expiry now trips at
  equality from either initial state. Draining the queue adds zero
  RUN writes. Recovery still needs qualified pulses, permit where
  fitted and a new release.

MotorControl-RS `b9151b18` (concurrent probe and bench edits) and
FieldCore-node `12f5d5ea` (clean) were unchanged since prompt 03.
Retain the completed-pass condition from
`examples/probe_cli/OwnerWatchdog.h` (`completed`) and member outcomes
from `GroupApp.h` (`serviceGroupStop`). Keep MCU feeding separate as
in FieldCore-node's `src/system/WatchdogRuntime.cpp` (`endLoop`).
The manual definitions of DI 5 and 6 supply no electrical, latency
or rearm measurements. The attended checks above remain open.

All nine CTest cases passed. The Windows firmware contract hit its
90-second timeout during concurrent checks. It passed in 38 seconds
with a separate temporary directory and serial scheduling, and in
8 seconds on Linux. No test or timeout changed.

```powershell
ctest --test-dir .build/recheck12 --no-tests=error --output-on-failure -j 1 -R '^(stop_line|hardware_watchdog|group_stop|board_io_runtime|can_runtime_motion|multi_axis_console|esp_probe_platform|esp_s2_probe_platform|firmware_build_contract)$'
```

The pinned ESP-IDF 5.5.5 build at `b774170f` passed
`python scripts/check_firmware.py --target idf-stopline` on a Linux
source export with the reviewed changes. The first run exceeded
120 seconds in the integrity check across the Windows mount. A second
run using that mount for the build path exceeded 600 seconds in
configuration, with `git describe --dirty` still scanning the checkout.
Using Linux storage for the export and build, the integrity check
took four seconds and the full gate passed. The resolved S3 configuration
set the compile fixture, RUN GPIO4 high, pulse GPIO5 at 100,000 µs
half-period, gap 500,000 µs and permit GPIO6 high. Task watchdog enable,
initialization and panic were on. TX, RX and silent stayed at −1 and
bitrate at zero. No ports, flashing or electrical tests.

For both steps the tested exports used `3270f90e` plus the reviewed
edits. All 27 changed paths outside this report matched the sources
committed at `17ea1e6b`. The stop fixture checked 596 compile entries.
The package check caught a changelog edit during export. With that
file stable, `python3 test/package_test.py` passed, including relocation,
independent headers and consumers. Repository, version, object and
operation checks passed, as did promptset integrity, its 58 tests and
Doxygen 1.13.2 with 58 headers, 7,320 members and 228 free functions.
The verification workflow was disabled with no run for `17ea1e6b`.
Exact-commit CI remains [deferred](../prompts/START_HERE.md#agentcore-in-vs-code).

### Step 04 verification and handoff

The [implementation](https://github.com/janhavelka/MotorControl-CAN/commit/744a11f5b855819462545d9ea4063a0518fee5de)
reached `origin/main` at `744a11f5`. A fresh fetch showed zero divergence.
The disabled verification workflow had no push run for that revision.
[Exact-commit CI](../prompts/START_HERE.md#agentcore-in-vs-code)
remains deferred.

Reused the GCC 15.1 Release verifier build with warnings as errors.
The inventory and focused run selected all nine requested cases.
All passed. The wider run passed 206/206. The separate package check
covered relocation, component installs, independent headers and consumers.
After refining the pin tests, the focused run passed 15/15 with
`firmware_probe`, `application_io`, `stop_input`, `startup_checks`,
`can_runtime` and `probe_console` added. Repository and generated checks
passed. Doxygen and the inventory passed for 58 headers, 7,307 members
and 228 free functions.

```powershell
$B = 'C:/esp/build/can03/20261227T132056834632Z-64788-kxvrag3s/native'
$filter = '^(stop_line|hardware_watchdog|group_stop|board_io_runtime|can_runtime_motion|multi_axis_console|esp_probe_platform|esp_s2_probe_platform|firmware_build_contract)$'
cmake --build $B --parallel 6
ctest --test-dir $B -N -R $filter
ctest --test-dir $B --no-tests=error --output-on-failure -j 3 -R $filter
ctest --test-dir $B --no-tests=error --output-on-failure -j 4 -E '^package_contract$'
python test/package_test.py --cmake (Get-Command cmake).Source --compiler (Get-Command g++).Source --work-dir C:/esp/build/can04/pkg-final
python scripts/check_repository.py
python scripts/generate_lichuan_objects.py --check
python scripts/check_lichuan_operations.py
doxygen Doxyfile
python -c "from scripts.verify import ROOT,check_documentation; print(check_documentation(ROOT))"
```

With the exported ESP-IDF 5.5.5 environment the S3 compile fixture
built and linked. Checked resolved `sdkconfig` in
`fw-stop/20261227T135345862297Z-61088-at0r8ub1/idf-stopline` under the
local build root. RUN was GPIO4 high, pulse GPIO5 with 100,000 µs
half-period and 500,000 µs gap, permit GPIO6 high. Task watchdog
enable, initialization and panic were set. The compile flag stayed on,
TX, RX and silent pins at −1 and bitrate zero.
[FirmwareBoard.h](../../examples/common/FirmwareBoard.h) checks the
macros but does not install these assignments. No panic or external
trip was observed. The Arduino check first failed importing `SCons.Debug`
during a shared tool version change. PlatformIO 6.1.19 passed with an
isolated local package directory, including compiler inputs.

```powershell
python scripts/check_firmware.py --target idf-stopline --idf-path $env:IDF_PATH --idf-python "$env:IDF_PYTHON_ENV_PATH/Scripts/python.exe" --temporary-root C:/esp/build/can04/tmp --build-dir C:/esp/build/can04/fw-stop
$env:PLATFORMIO_CORE_DIR = 'C:/esp/build/can04/pio'
python scripts/check_firmware.py --target arduino --build-dir C:/esp/build/can04/fw-arduino
```

The queue validator `python scripts/check_promptset.py` and all 58
tests in `python scripts/check_promptset_test.py` passed. Read-only
checks of AgentCore 0.8.1 and the registered 0.9.0 loader agreed on
25 selectable files, dependencies, completion marks for 01–04 and
`05_inputs.md` next. Final Git checks use `git diff --check`,
`git diff --cached --check` and
`python scripts/check_promptset.py --check-git-ref INDEX` after staging,
then the same artifact check on `HEAD` after commit.

**Host step 04 complete.** [05](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/05_inputs.md) is next.
No live procedure or runner was started. P6 remains partial.

## Numbered plan handoff

### AgentCore check after retiring 01–06

At `fd3c7724` neither published VSIX detected the documented CI deferral.
In AgentCore 0.8.1 (`7e6fbfd1`) and 0.9.0 (`58758a34`), `src/sets.js`
requires at least one CI entry and every CI entry must be archived.
With the [CI handoff](../prompts/driver/CI.md), both loaders found the
same 19 open prompts. Using Git history and progress, the next selection
was `07_homing.md`. Both versions kept 09 and 18 as audits and selected
deep review for 21–26. A simulated restart skipped a CI-only pause and
preserved an external blocker. These read-only checks used the release
packages locally. They did not inspect the LabPC session or run a step.

MotorControl-RS `69b0427` had concurrent edits, including its
`docs/prompts/ess_driver/README.md`. Follow its “AgentCore handoff”
rule to make a fresh selection after the prior run ends. Keep the CAN
prerequisites and P1 archive specific to this plan.

### Driver runner preflight on 27 December

Two independent reviewers tested the [checker](../../scripts/check_promptset.py)
at `7007bfc1` with synthetic progress rows. It accepted a stale `Next ready`
link after simulated completion of 07. It also accepted archived CI or
audit 09 with 07 and 08 pending.
It now checks the assignment, state and direct inputs. The
[regressions](../../scripts/check_promptset_test.py) cover an independent
selection after a blocker, a partial input and a stop without crossing
into qualification. The reviewer still checks the scope of partial evidence.

The default editor registered 0.9.0. The retained 0.8.1 folder had an
extra local CI override in `src/sets.js`. A separate install from the
0.8.1 release at `7e6fbfd1` matched the published SHA-256 and all 13
source files. Its own `sets.load` found 19 selectable files and the
manifest's CI deferral. With real Git progress and a simulated selection
dialog, `Only the next prompt` offered 07 with pushes enabled. Simulated
restart preserved a blocker and an interrupted review and skipped only
the CI pause. In a disposable copy, simulated completions advanced through
07–19 in order. AgentCore then offered 21, where unattended selection
must stop. The quick GCC verifier passed 205 tests, including all seven
07 baseline tests. All 60 prompt checker tests passed. The actual 07 row
remains Pending. No session started.

MotorControl-RS `171fd85` had concurrent changes outside
`docs/prompts/ess_driver/README.md`. Adopt its “AgentCore handoff” check
for prerequisites on manual selection. AgentCore `58758a3` was clean.
Its `src/extension.js` function `choosePrompts` also permits previously
completed assignments. Keep the [single-step selection](../prompts/START_HERE.md#agentcore-in-vs-code).

### Migration checks

The [single plan](../prompts/driver/PROGRESS.md#next-ready) replaces the
two selections at `bc60d1a9`. [01](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/01_claims.md) was the first assignment.
Steps 01–19 carry forward the host assignments in order. Steps 20–26
retain P1, P2, P3, P5, P4, P6 and P8. P7 stays complete as an inventory.
[Earlier filenames and checkpoints](../prompts/driver/README.md#earlier-paths)
identify the same work in prior reports. No step gained completion or
qualification from the move. Earlier loader counts below describe the
two folders before migration.

The migration review reproduced a false completion in a temporary
`P8.md`. A qualification row linking only to `#19` and a bench capture
cited inside that host review passed the earlier checker. The
[regression tests](../../scripts/check_promptset_test.py) now require
separate qualification evidence for P6 and P8. A reviewer still needs
to verify what the capture proves.

Read-only discovery with the installed AgentCore 0.8.1 and 0.9.0 loaders
found one CL86-C completion folder plus the seven optional plans. Both
loaded 01–19 and 21–26 in order. Progress and prior commits hid no
selectable files. Only 0.8.1 reported the local CI deferral. VS Code
registered 0.9.0 at review time. Follow [START_HERE](../prompts/START_HERE.md#agentcore-in-vs-code)
before unattended use. All 58 validator tests passed. The configured
CTest inventory included all 78 distinct host test names and every named
package test. This comparison checked registration only. No step ran.

| Read-only comparison on 27 December | Decision |
| --- | --- |
| MotorControl-RS `becb0e9`, concurrent prompt and report edits | In `scripts/check_promptset.py`, `check` follows manifest order and `check_archived_homing` preserves an excluded step's status and linked report. Keep both safeguards for this plan and retain P1's own acceptance rule. |
| FieldCore-node `5c824ef2`, clean | Ownership unchanged since the preparation at `bc60d1a9`. Keep `startMotor` and `takeMotorResult` in `src/devices/rs485_motor/Rs485MotorModule.cpp` as the reference for protecting unread P8 results. |
| AgentCore `58758a3`, clean | `src/sets.js`, `load` and `marked`, unchanged since the preparation at `bc60d1a9`. Keep the assignment link first. `src/git.js`, `progress` looks up reviews by path. Consult earlier checkpoints before reviewing renamed steps. |

## Preparation checks

The [19 host assignments](../prompts/driver/PROGRESS.md#host-work)
include separate checks for the consumer guard, trial settlement and
storage. The [package rows](../prompts/driver/PROGRESS.md#driver-qualification)
retain all seven exits and the P1 handoff.

The direct review on 27 December used `f83fd62f`. Source and test inputs
matched the `9a6b31c9` implementation. The lead used temporary copies
outside the checkout with GNU C++ 15.1.0, the retained relocated exports
and native libraries from the 27 December full verification. The existing
consumer and 21 selected CTest cases passed. The following added stimuli
exposed gaps. They used simulated traffic only. No driver implementation
or queue stage was run as an assignment.

| Owner | Reproduction and observation | Required result |
| --- | --- | --- |
| [11](../prompts/driver/11_guard.md) | In [`refuse(FAULT)`](../../test/bus_consumer/Motion.cpp) add a zero-code EMCY one microsecond after the existing nonzero event. Advance the clock one extra microsecond before `turn()` in both cases. One event gave count 1, code 1, fault blocked and zero sends. With both due in that turn the count was 2, the retained code 0, the fault unblocked and one simulated download enqueued and sent. The result was still active where the test expected a refusal. | Fix the [consumer guard](../../test/bus_consumer/HostBus.h) and test both handoff and deferred submission. The application supplies the fault decision to [preflight](../../adapters/owner/LichuanAxisSession.h). This result identifies a fixture error. It establishes no fault in the installed session. |
| [13](../prompts/driver/13_soak.md) | In the [soak rig](../../test/soak_test.cpp), begin the default plan, run 1,000 turns, inject unmatched `0x123` with DLC 2 and wait for the first `SOAK_T`. Block output, inject one `0x701` heartbeat with byte 5 per turn, then unblock for 1,000 turns. With zero added frames the dump covered 905–1000. With 70 frames it printed 61 and lost 35. With 202 frames it printed 905–907 **and 1075** and charged 167 losses. | In [`formatDump`](../../examples/s2_bench/Soak.cpp), account only for the frozen range. The last case should have three printed entries, 93 losses and one end record. Check attribution of pretrial tap and owner data separately. |
| [14](../prompts/driver/14_settlement.md) | In `testSettledAndRebuiltTrialIdentity` keep output blocked for 20,000 turns of trial 5. At `!active() && !settled()` call `begin(plan(6), now)` before unblocking. Trial 6 was accepted and after 2,000 more turns no `SOAK_END` had appeared. | Preserve trial 5 until its output and owned work settle. The [arena](../../examples/s2_bench/BenchHeap.h) can return a same-kind occupant. The command path, pending marker and timeout cases still need their own tests. |
| [15](../prompts/driver/15_memory.md) | The retained S2 and S3 `CanBusOwner.cpp` and `SdoClient.cpp` compile commands use 3 and 2 SDO channels respectively, both with 8 PDO routes and final `-std=gnu++2b`. [`compile_flags`](../../scripts/check_stack.py) supplied neither capacity definition to the stack and size probes. The [default](../../adapters/canopennode/Capacity.h) is 2 channels. `flag_drift` excludes definitions. | Make the checks image-specific. The earlier strict run established bounds for its compiled inputs. It cannot certify the three-channel S2 layout. Keep the separate C++11 [size comparison](#storage) intact. No stack overflow was demonstrated. |

### Other decisions

- `e01d0ac9` corrected [S50](#route-recovery), P5's existing I04 reads,
  P6's trial and restoration boundaries, the startup checks and their
  verification coverage. P1–P5 have host results with separate physical
  limits. Keep the [P2 velocity record](P2.md#host-admission-and-independent-review)
  closed and [P4 shared quick stop](P4.md#stops-and-m16) excluded.
- [03](https://github.com/janhavelka/MotorControl-CAN/blob/ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/03_recovery.md) distinguishes
  generation changes from optional age limits. The console passes the
  move age to the limit setter on both paths. The [step 01 reproduction](#01) now confirms
  a false velocity refusal with unequal ages. [12](../prompts/driver/12_integration.md)
  checks the separate application permissions and physical binding.
  The [two identity tuples](P7.md#identity-and-fixture) cannot distinguish
  exchanged drives.
- [16](../prompts/driver/16_storage.md) tests both
  startup placement and an idle slot left by failed pair placement.
  `yieldStartupAxis` checks arming, budgets and disarm eligibility.
  `startupPlaced_` governs a different cleanup path. Treat a failed
  replacement as an open regression case.
- Three independent source reviews and a runner review challenged the
  assignments. Three separate authors prepared the new files. Reviewers
  checked the integrated instructions independently of their authors.
  Tasks inherited the available model and effort, with up to three
  concurrent workers and one lead on `main`.

| Read-only comparison | Decision for this handoff |
| --- | --- |
| MotorControl-RS `becb0e9`, clean at comparison | `src/Axis.cpp`, `preparePosition` still checks generation. `examples/common/RtuBusOwner.cpp`, `BusOwner::admit` reserves urgent capacity. `examples/probe_cli/DiscoveryApp.h`, `discoverySettle` respects outstanding ownership. Keep these behaviors. These files matched the preceding review at `980fdef`. |
| FieldCore-node `5c824ef2`, clean | `src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor` and `takeMotorResult` preserve an unread result and copy before release. Apply that lifetime to P8. |
| AgentCore `58758a3`, clean | `src/sets.js`, `marked` uses the first plain Markdown filename on any completion row. The [validator](../../scripts/check_promptset.py) compares that selection with both progress tables. VS Code registered 0.9.0. The 0.8.1 loader remains available on disk. Follow [the project version and CI instructions](../prompts/START_HERE.md#select-one-step) before an unattended run. |

Both loaders read every assignment and reported the same 19 software
stages and six selectable driver paths. No selectable path was skipped
by progress or prior runner commits. The checker rejected three simulated
driver skips caused by a completion word in the evidence cell, a misplaced
first link and an unrelated completion row. All 55 validator tests passed.
All 78 distinct CTest names in the software exit sections were registered.
The [verification inventory](../verification.md) describes the gates.
Registration alone does not establish a pass. Neither queue was started.

## Software queue review

The original plan at `f83fd62f` mapped the follow-up work to 16 host
assignments. For the [current steps](../prompts/driver/PROGRESS.md#host-work)
use the [planning prompt](../prompts/SOFTWARE_COMPLETION.md) for revisions
and [START_HERE](../prompts/START_HERE.md#select-one-step) for execution.
The 27 December planning review used `f2e553ce` plus the proposed
instructions. All host stages started Pending. The review added
no firmware, live measurements or driver qualifications.

Three authors split P6, P8 and the application work in parallel. Three
different reviewers checked the claims, package coverage and runner
behavior independently. The lead integrated and checked the two rounds
on one checkout. Both rounds used the available model and default effort
with four concurrent slots including the lead.

| Assignment | What the independent check changed or confirmed |
| --- | --- |
| 03 | [NodeSupervisor](../../examples/common/NodeSupervisor.cpp) and [its regression](../../test/node_supervisor_test.cpp) intentionally freeze the last display under `notObserved`. Check rejection of old evidence at resumption. A boot can establish a boundary. |
| 03, 06, 12 | [S62](../bench/20261210-attended/README.md) refused the cycle 4 move and a fresh snapshot preceded success in cycle 6. A later TPDO configuration change was a separate invalidation. [Rig::begin](../../test/bench_console_test.cpp) primes limits on arm. Bypass that helper and check the guarded move's actual frames. |
| 05 | [Settings readback](../../src/profiles/lichuan_c/Settings.cpp) and [tests](../../test/settings_write_test.cpp) distinguish a lost acknowledgement from confirmed effects followed by contradictory readback. Preserve both outcomes. Check [configuration eligibility and upload permissions](../../test/probe_settings_app_test.cpp) separately. |
| 09 | Retain all 51 indexes, 73 EDS entries and 22 manual keys from the [P7 allocation](P7.md#inventory-at-30b976e4). They describe coverage obligations. |
| 12, 19 | The [I02 fake](../../test/bus_consumer/Motion.cpp) replies with the requested size. [BenchRoute](../../examples/s2_bench/BenchRoute.cpp) selects measured widths for the two specimens. Check the difference and upload permissions before crediting a refresh. [Package tests](../../test/package_test.py) check README links in exported ZIPs too. |
| 13 | [Arena ownership](../../examples/s2_bench/main/main.cpp) excludes conflicting work. [Local queries and stops](../../examples/s2_bench/BenchConsole.cpp) can still run. The older evidence does not establish a continuous mixed soak. |
| 15 | [Console tests](../../test/bench_console_test.cpp) distinguish ordinary allocation refusal from deliberate transfer of idle startup storage. Check the visible state if replacement fails after detachment. |
| Queue | The installed loader reads stage files and completion cells. It does not verify each direct prerequisite or the contents of linked evidence. The [validator tests](../../scripts/check_promptset_test.py) cover missing inputs, misleading progress and empty or misplaced report sections. An earlier runner commit can supersede an edited progress row. Use the [rework procedure](../prompts/driver/README.md#rework). |

| Read-only comparison during planning | Decision |
| --- | --- |
| MotorControl-RS `ceece1c`, dirty outside these files | `src/Axis.cpp`, `preparePosition` checks reference generation before use. `examples/common/RtuBusOwner.cpp`, `BusOwner::admit` preserves urgent capacity. `examples/probe_cli/DiscoveryApp.h`, `discoverySettle` respects outstanding ownership. Keep these checks in the recovery, stop and consumer scenarios. |
| FieldCore-node `c41c7a91`, dirty outside this file | `src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor` and `takeMotorResult` protect unread results and copy before release. Preserve that lifetime in P8. |
| AgentCore `58758a3`, clean, and installed 0.8.1 | The review compared `src/sets.js`, `load` and `marked`, and `src/run.js` resume behavior. The installed 0.8.1 loader's driver folder CI marker did not apply to the former software folder. The documented deferral applied to both. |

Read-only calls to the 0.8.1 and 0.9.0 loaders returned 16 software
stages in manifest order, none marked complete, and six driver prompts
with P1 archived. All 69 distinct CTest names in the new exit sections
matched the configured build. Only `planning_integrity` and
`planning_validator_contract` ran through CTest for this change. Both
passed. The standalone `check_promptset_test.py` run passed 54 tests.
The repository, generated objects and operation checks passed. The
verification workflow remained disabled. Neither runner was started.

## Shared image startup

On the original code a valid `MotorControl-CAN: reset reason=power_on raw=1`
after the inactive banner produced `ready_line_missing` from
[smoke](../../scripts/s2_smoke.py) and `output_after_startup` from
[console](../../scripts/s2_console.py). Both exited with status 2 and zero
bytes sent. The old positive fixtures omitted this line.

The runners accept one exact diagnostic in that position and retain
support for older images. A smoke check still requires the recorded
ELF, SDK and project. A read that finishes at or after the readiness
deadline cannot trigger the image. Console startup now counts JSON as
output too and requires a full quiet interval after the diagnostic.
Tests include split reads, a late read, wrong identity, duplicate,
unknown, out-of-range and partial diagnostics, and stray JSON.
`s2_smoke_test.py` passed 39 tests, `s2_console_test.py` 42 and
`s2_console_account_test.py` 28. No live shared image was booted.

## Two-drive bench

[Raw captures and metadata](../bench/20261227-residual.zip) cover
09:12–09:14 UTC. Windows assigned COM15 to two devices. The ordinary
COM name was ambiguous. Windows listed a unique enabled serial interface
with USB parent `303A:1002`, serial `94A990398B40`. A local transport
adapter supplied that native interface path to the unmodified
[`s2_bench.py`](../../scripts/s2_bench.py) and repeated the identity
check before opening. The archive includes the initial and final
interface records. DTR and RTS stayed deasserted at 2 Mbaud.

The [December fixture](../bench/20261217-clocked/README.md#fixture-and-reproduction)
uses an OPTAK ESP32-S2 and TJA1051, TX17/RX16/S18, 1 Mbit/s, two
CL86-C drives at addresses 1 and 2. The recorded model and firmware
are 0400 and 0200 with versions 0C/20. The running image still identified
itself as `429aa761`, ELF prefix `8a7a81f5bc45f7ab`, protocol 21,
ESP-IDF `v5.5.5-dirty`. These tests check the installed image. They
neither certify new firmware nor independently identify the specimens.

| Capture | Observed result |
| --- | --- |
| 01–04 | Both heartbeats current, both Pre-operational, link available, no pending request. All five runtime queues other than trace reported zero overflow. The bounded trace had already overwritten 1,674,705 records. The network history separately reported 1,670,922 drops. Neither counter describes an RX FIFO overflow. |
| 05 and 07 | `readiness-actions` 271201 and 271202 each returned 22 successful uploads, no lost trial records, no aborts. Both reported `6041=8050`, `2100=0011`, `6061=01`, zero velocity, `1001=00` and `603F=0000`. Actual positions were 0 and 1000. All 44 object, width and raw value tuples matched [1115–1116](../bench/20261217-clocked/restoration.zip). |
| 06, 08 and 09 | Released each retained trial and closed both sessions. The retained masks matched 1117. Node 1 kept the prior motion-write history bit `20`, node 2 kept `00`. |
| 10–11 | Each node gained 22 answered services. No unresolved or pending request, bus error, abort, RX overflow, new boot-up or controller recovery. Same image, no active trial, motion or retained record. |

The two trials recorded maximum service gaps of 6,694 and 6,721 µs,
7,300 bytes of minimum task stack remaining and a largest free block of
49,152 bytes. These measurements apply to the existing image and load.
No drive write, enable, reset, NMT change, SYNC, fault injection, save or
flash was performed. No shaft motion, holding torque, LED or electrical
response was independently observed. No drive setting required restoration.

## Installed consumer · I02

The original relocated owner consumer for I02 checked an unsupported enable
request. Its TWAI companion checked startup and shutdown. Those checks
passed but could not establish the motion handoff. The
[new regression](../../test/bus_consumer/Motion.cpp) runs as part of the
TWAI executable against the relocated exports. It uses synthetic
prerequisites, one simulated moving axis, one peer and one receiver.

- Match the binding and verify ownership of the exact sequence and
  transfer before session preflight. Wrong binding, sequence or bytes,
  stale evidence and one pending nonzero emergency each prevent the download.
  [Step 11](P8.md#11) reproduced and fixed the paired-event bypass at both
  transmission boundaries. The [preparation check](#preparation-checks)
  records the original failure. The [independent review](P8.md#independent-review-of-the-installed-guard)
  also checked that a peer's matching slot and tracker cannot stand in for
  the moving axis's emergency evidence.
  A successful absolute move reaches rearm through the same path.
- After a deferred SDK attempt, withdrawing the board interlock yields
  an unsent result. No later submission occurs. The peer remains
  serviceable. Heartbeats, PDOs and emergency events continue through
  ordinary dispatch during a pending SDO.
- After a possible trigger and a lost reply, keep motion uncertainty
  across a stop, reboot and fresh read. A timely best-effort stop sends
  `000B` and remains unconfirmed. A deliberate service gap instead
  exhausts the queue budget without sending that stop. Both cases
  retain separate results under unread-result pressure.
- An old `582` response cannot settle a new `583` transfer. Identical
  replies on a reused route remain ambiguous. The simulation explicitly
  assumes ordered servers, local retirement and a reviewed marker
  before reopening the route.

The original I02 package check and seven [P8 native tests](../prompts/driver/26_handoff.md#exit)
passed. The isolated build used only the relocated exports. See
[step 11](P8.md#11) for verification of the updated guard.
Live two-drive motion on an installed consumer, its loss case, the
integration guide and final candidate CI remain P8 work.
The [step 10 consumer checks](P8.md#10) record the standalone native preview
and the two minimal ESP-IDF configurations.
[Step 12](P8.md#12) verifies the two-axis example's own command path against
the relocated exports and records its separate compile-only image. See
that result for both guard boundaries, equal-identity substitution,
upload review and width refusals, recovery, and the remaining attended work.

## Wired stop

[Step 04](#04) adds the combined tests, owner corrections and separate electrical checks.

[M15 and S55](../reports/prompt_62.md#independent-review-stage-c) mixed
software defects with physical qualification. The existing `io inputs`
path already exposes checked assignments, polarity, logical levels and
ages through [ProbeConsoleMotion](../../examples/common/ProbeConsoleMotion.cpp).
Missing evidence remains unknown. No extra drive access was needed.

- A duplicate ID, invalid group kind, full control slot or board refusal
  could leave RUN high. Parsed `stop all` requests and exact `stopline stop`
  now attempt the local output even on refusal. An invalid `stop all
  deadline 1` used to expire after a 6 ms queue delay before the parser
  could drop RUN. Group stops have no deadline suffix. Invalid syntax
  still reports an error and issues no drive command.
- With output blocked behind `caps`, an older queued release raised RUN
  after a later STOP. The independent reproduction observed STOP at
  51,000 µs and a new RUN at 64,500 µs without a new release request.
  The runtime now checks eligibility at submission, remembers which
  written STOP the request refers to and checks it after deferral.
  Every intervening STOP attempt or trip invalidates the request, even
  on an already stopped line, a failed write or a timestamp tie.
  The counter saturates. Detail 7 (`stopline_release_superseded`)
  requires fresh intent. The ordinary release checks still run.
- A zero trip gap requires service at the exact release timestamp. A
  configured gap still expires at equality. A failed clock sample forces
  unhealthy service at the last known time and withholds WDI. The board
  rejects overlapping RUN, pulse and permit pins, a target mismatch and
  boot straps. See Espressif's Strapping Pins sections for
  [S2](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s2/schematic-checklist.html#strapping-pins)
  and [S3](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/schematic-checklist.html#strapping-pins).
- The [runtime tests](../../test/can_runtime_motion_test.cpp) and
  [line tests](../../test/stop_line_test.cpp) exercise pressure, failed
  writes, health, WDI edges, permit, timing and deliberate fresh release.
  Separate reproduction covered ten delayed-release cases and three
  delayed group stops with no unintended RUN or frame. The
  [S3 fixture](../../examples/probe_idf/sdkconfig.stopline_compile)
  checks synthetic pins 4, 5 and 6 through Kconfig and the board
  assertions. It leaves CAN disabled and installs no GPIO assignments.

The two-drive fixture supplied no measured wired-stop circuit. Check
physical polarity, open-wire behavior, WDI and WDO, the DI 5 and 6
responses, loaded latency and rearm with independent observation.
Neither a GPIO write nor a group result establishes a physical stop.

## 13

Independent host review covered `e314a4a5c62cd44afdb951366814a5ae16872717`
through `87c7e22d` and checkpoint `6ea46e35884c98d49195bf48232181fbe33f701e`.
The later HIL planning change at `941a5b2b82eb3b324bd709cef48ca4fc8aaf671e`
changed the queue and validators. It left the step 13 assignment, step 14
dependency, soak code and grant checks intact. The review diff adds replay
checks, fake loads, transcripts and documentation. [Step 03](#03) still
requires explicit recovery and fresh evidence. None of these loads exercises
recovery, establishes availability or qualifies motion.

### Workload and accounting

- The [normal owner receive loop](../../adapters/owner/CanBusOwner.cpp) routes
  each frame once. `unmatchedFrames` increments for a current frame that
  neither dispatch nor the configured raw observer accepted. In
  [TwaiAdapter::pollEvents](../../adapters/twai/TwaiAdapter.cpp), driver drops
  increment `twaiDrop`. The same report reaches `CanBusOwner::receiveOverflow`
  and increments both `rxLost` and `rxDropped` on acceptance. Six heartbeats
  in one turn filled four network history slots and lost two copies. One
  wrong-epoch envelope then two reported TWAI drops yielded `rxDrop=3`,
  `rxLost=2`, `twaiDrop=2`, `netDrop=2`, `unmatched=0`, `trOver=0` and
  `trLost=0`. Adding the receive counters would count the same drops repeatedly.
- [Soak::trackInterface](../../examples/s2_bench/Soak.cpp) records a starting
  snapshot and later changes. A counter anomaly is limited to one per signal
  per summary interval. `SOAK_SUM` retains cumulative totals. Use the raw
  copied RX, route and network disposition for a frame diagnosis. The aggregate
  unmatched anomaly can display the latest rejected ID from an owner copy.
  It does not associate every increment with that ID.
- `traceOverwritten`, `networkDropped` and `submitOverwritten` belong to
  the owner diagnostic ring, copied network history and SDK submission tap,
  respectively. A missing copy does not establish a missing receive. `trLost`
  counts unprinted indices from the selected dump. `evFull` and `evLimit`
  concern observation records queued for output. The [runner](../../scripts/s2_soak.py)
  stores raw bytes and offset timestamps before parsing. `Trial.line` feeds
  [SoakChecker](../../scripts/s2_evidence.py) and `verdicts` replays each
  captured trial within the replay size bound. A host line gap or missing
  end leaves the evidence incomplete. [Prompt 66](prompt_66.md#item-2-sustained-mixed-soak)
  ran separate configurations and recorded two lost UART lines in cycle 12.
  One uninterrupted mixed run remains unverified.
- During an active simulated SDO, the test injected a qualified TPDO at the
  distinct route `321`, then a valid-length `321` with interval-only ingress,
  malformed `321` with DLC 7, and undeclared PDO `383`. The valid exact capture
  published value 42. Neither rejected `321` replaced it. All frames passed
  through the normal owner, the SDO completed, and three unmatched receives
  remained visible. The two matched-route rejections produced separate
  `rx` anomalies and there was one aggregate unmatched anomaly. No network
  observation was dropped. Replay of `soak_transcript.bin.pdo` shows those
  four RX dispositions in order, followed by the accepted `581` response.
  All 116 node 1 and 112 node 2 steps succeeded. The verdict was still
  `failed-evidence`. Default undeclared traffic still raises an anomaly.
  The S2 image has no verified declaration path. A request using `READS` bit 2
  is explicitly refused as `background-pdo-unsupported`, before route setup
  or trial storage. The qualified route exists only in the host fixture.

### Frozen range and trial boundary

The [soak rig](../../test/soak_test.cpp) reproduced the original dump failure
with the default two-node state-read plan, 20 ms operation spacing and a
1 ms simulated turn. After 1,000 turns it injects unmatched `123`, DLC 2,
and waits for the first `SOAK_T`. It blocks the console, injects one `701`
heartbeat with data byte 5 per turn, then resumes output. The frozen range
is 905–1000 inclusive. The original 202-frame case printed 905–907 and 1075
with 167 losses and one end. The fix clamps the next available index to the
frozen end before copying. At `87c7e22d`, an early stop could still publish
`trLost=0` before a 92-entry loss, and held output could shift the dump to
indices starting at 1107. The checkpoint freezes on the first service turn
at or after 50 ms regardless of output, retains the abandonment end while
reads resume at five seconds and refreshes the final summary after a late dump.

| Added frames | Emitted indices | Lost entries | End records |
| ---: | --- | ---: | --- |
| 0 | 905–1000 | 0 | 1 normal |
| 70 | 905–907, 943–1000 | 35 | 1 normal |
| 128, first surviving index equals the exclusive end | 905–907 | 93 | 1 normal |
| 202, first surviving index beyond the end | 905–907 | 93 | 1 normal |
| 0, blocked through five seconds | 905–908 | 92 | 1 abandoned, `unprinted=92` |
| 70, 128 and 202, each blocked through five seconds | 905–907 | 93 each | 1 abandoned each, `unprinted=93` |
| 70, block again after seeing 943 | 905–907, 943–946 | 89 | 1 abandoned, 35 already lost plus `unprinted=54` |
| 202, stop requested at anomaly | 905–907 | 93 | 1 normal |
| 202, hold output before collection ends during final summary | none | 96 | 1 normal, followed by updated counters |

Without the first heartbeat transition the stalled console holds one more
trace line. The first expanded test expected three lines in that control.
The isolated traffic comparison showed four, including 908. The fixture
now checks all four and the exact complement. For the last row, request
stop after 1,000 turns, wait for the first `SOAK_CON`, inject `123`, hold
output for 51 turns and all 202 heartbeats, then release for 2,000 turns.

The checkpoint generated the early-stop and held transcripts but skipped
their replay. The transcript test now checks all eleven ordered index lists,
end identities, parsed verdicts and final `trLost`/`dumpAb` counters. Each
abandonment ended at 5,000,000 µs. Removing either the 70-frame case's
unmatched announcement or trace index 943 leaves one numbered host line
missing without charging a new firmware loss.

The earlier checker accepted an orphan trace line as complete and missed
the original index 1075 contradiction. It now checks one announced dump
at a time, increasing indices inside a 96-entry span, one matching end
and subsequent final counters. With continuous line numbers, internal holes
plus abandoned tails bound losses from below. Emitted entries reduce the
maximum possible losses. Unseen edges require the known test load for an
exact check. The original 202-frame replay now reports `soak_dump_index`
and `soak_dump_loss`. The checker keeps constant space for the active dump.
No new receiver, firmware buffer or installed API was needed in review.

The two- and three-channel host builds use the same fixture. Stage 14
can reuse the blocked-console trial and settlement boundary. Stage 17 can
reuse the exact injection counts and 1 ms turns with its timestamped service
and queue checks. These are synthetic inputs rather than measured bus load
or hardware service gaps.

The baseline produced two false TX anomalies on the first service turn
after a pretrial `FAILED_UNSENT`. One came from the owner report and one
from `copySubmission` for `601`. Successful admission now retires and
counts the three queues separately. A rejected workload leaves them intact.

| Before admission | `SOAK_BEGIN.stale` | `SOAK_GAP.staleDiag` | `staleSubmit` | Lifetime TX rejections | Trial TX anomalies |
| --- | ---: | ---: | ---: | ---: | ---: |
| Empty | 0 | 0 | 0 | 0 | 0 |
| Successful upload and heartbeat | 1 | 5 | 1 | 0 | 0 |
| `FAILED_UNSENT` and heartbeat | 1 | 4 | 1 | 1 | 0 |

Both earlier heartbeats remain available as normal node facts. The trial
counts zero new heartbeats in each case.

### Grant and source checks

- `pdo_experiment` runs the inventory at grants 10001–10009, refuses the
  range with room for 23 grants, then completes the 24-transfer mapping
  starting at 10010 with six synthetic downloads. The `m` handler still
  marks its one-shot used and advances counters only on admission.
  `device_evidence` runs nine typed identity reads after the raw grant of
  12000 and checks the raw grant and operation are unchanged. Same-boot
  attended mapping and restoration are still open. Record the initial map
  and communication parameters, capture the one-shot exchange, restore the
  original values explicitly and verify readback before handoff.
- MotorControl-RS advanced from `1d8d339` to `7eab3567`. It was clean at
  intake and had unrelated edits at recheck. In `src/Traffic.cpp`,
  `TrafficCapture::append` counts overwrite separately from invalid input
  drops and `copyAfter` uses a caller cursor. CAN retains the separation
  between copy loss and live dispatch. The S2 soak establishes its own
  evidence boundary at admission.
- FieldCore-node advanced from `e34e1e67` to `b357f608` with unrelated edits. In
  `src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor` still refuses
  active work or an unread result and `takeMotorResult` copies before release.
  Settlement changes remain assigned to step 14. The host fixtures introduce
  no vendor capability, address or timing claim.

### Verification

All nine requested cases passed together on the reviewed tree. The configured
default MinGW Makefiles Release build used GCC 15.1.0, C++11, two channels,
eight PDO routes, the separate three-channel target and console Python 3.12.1.
CTest listed nine before execution. The Python cases ran 176 evidence and
55 soak tests. The three supplemental console and smoke cases also passed.
Repository, version, generated objects, Lichuan operations, promptset
integrity, all 62 planning fixtures and the whitespace check passed.

```powershell
$build = '.build/ac11/native-make'
$cases = '^(soak|soak_n3|soak_transcript|s2_soak_transcript|s2_soak_contract|s2_evidence_contract|bench_console|pdo_experiment|device_evidence)$'
cmake --build $build --parallel 6 --target soak_test soak_n3_test bench_console_test pdo_experiment_test device_evidence_test
ctest --test-dir $build -N -R $cases
ctest --test-dir $build -R $cases --no-tests=error --output-on-failure
ctest --test-dir $build -R '^(s2_console_account_contract|s2_smoke_contract|s2_console_contract)$' --no-tests=error --output-on-failure
python scripts/check_repository.py
python scripts/generate_version.py check
python scripts/generate_lichuan_objects.py --check
python scripts/check_lichuan_operations.py
python scripts/check_promptset.py
python scripts/check_promptset_test.py
git diff --check
```

Local evidence under `.build/ac13/review/` includes `inventory-verified.log`,
`ctest-verified.log`, `details-verified.log`, `console-workspace.log` and
`soak_transcript.bin*`. The review compared the retained rig and soak
sources to the base and first implementation, rebuilt the baseline probe
and repeated the boundary comparison. See `audit-baseline.txt`,
`boundary/baseline.txt`, `boundary/current.txt` and `checker-before.log`.
The original five-case result at `.build/ac13/ctest-final.log` predates
the checkpoint. An earlier maximum-width test caught overflow when the
added counters were in `SOAK_BEGIN`. They now fit in `SOAK_GAP`.

The original contract suites encountered Windows temporary directory ACL
errors. Review reused the local `.build/ac13/python-local/sitecustomize.py`
helper with `MC_CAN_STEP13_TEMP` and the temporary directory variables set
to the absolute `.build/ac13/python-tmp` path. The additional smoke fake
hit the same error in a nested directory. Its rerun used the equivalent
helper under `review/python-local` for descendants of `review/python-tmp`.
Only those disposable directories inherited the workspace permissions.
Assertions, registration and timeouts stayed intact.

The independent review ran solo with the available model. The S2 entry
point was checked in source. No firmware build, equipment access or
attended restoration occurred. Remote CI is deferred and unverified.
The local `main` and `origin/main` references matched at `941a5b2b` during
review. AgentCore owns Git writes and the lead retains final revision,
merge and release checks. These loads feed
[step 14](../prompts/driver/14_settlement.md). The subsequent
[step 11 verification](P8.md#11) cleared the dependency for step 12.
See [Next ready](../prompts/driver/PROGRESS.md#next-ready) for host order.

## 14

Started from `99aba020` on `main`, equal to the local `origin/main`.
The intervening step 12 review changed the separate ESP32-S3 example and
its gates. Its standard Windows package rerun remains open before 28.
The soak, runner and fixtures matched the step 13 review inputs. The
traffic and dump evidence in `.build/ac13/review` remains applicable.
Git could not enumerate the unrelated `.lichuan-candidate-yzxfkyzk`
directory. AgentCore owns Git writes.

### Settlement and admission

The fake blocks the final line both before formatting and after the
formatter fills the retained line buffer. Trial 6 is refused with zero
frames and trial 5's counters intact. Once the queue accepts the end,
exactly one `SOAK_END` for 5 precedes the explicitly admitted `SOAK_BEGIN`
for 6. The same-kind arena lookup still returns the current object. A
different-kind placement refuses while it is unsettled. Rebuilding the
object after replacement carries the high-water trial ID and rejects 4 and 5.

The bench shares its complete `S` line and owner-idle checks with the
console regression. It checks retained records, unread console results,
pinned commissioning and shared read/owner reservations before route setup
or arena placement. Releasing results and closing both sessions permits
the later explicit start. The unsettled soak keeps the ordinary wire gate
held through output and work settlement. The existing console gates for
local queries and independent stops remain applicable.

`active()` follows the scheduling and final-output phase. `settled()`
also requires console queue acceptance, release of the soak's tickets and
reservations, and restoration of its marker budgets. The idle branch
keeps servicing owned work. It launches no new read or marker. A terminal
contributes to the counters once. A rejected typed terminal remains
retained and blocks reuse. The owner performs its own resync separately.

| Fake finish | Checked evidence |
| --- | --- |
| Duration or explicit `X` with a typed read in flight | The one admitted operation finishes its four uploads. Its ticket and reservation are released before the single `settled=1` end. |
| Finish timeout with the typed ticket still outstanding | Hold owner service while the formatter reaches its deadline. The one end keeps `settled=0`, the marker budget remains overridden, and a new trial is refused without a frame. Restored owner service releases the ticket and reservation, restores the old budget and emits no second end. |
| Fixture node after a lost `6041` reply | One owner `1000` resync and one explicit `1018` marker. Stopping during the explicit marker waits through its terminal. The result is released and the budget restored, with the failed route still unresolved. |
| Node 3 stopped during its probe or explicit marker | Both finish-timeout runs emit `settled=0` and retain outstanding work until service resumes. The probe counts one timeout. The owner can still issue its own marker after a late probe terminal. The soak sends no replacement probe or extra marker, releases its reservation and restores the previous budget. |

Queue acceptance permits reuse only when owned work is also settled. It
does not establish UART delivery. A formatted `settled=0` remains an
incomplete capture even after the firmware drains late work. The
`s2_evidence_contract` parser regression checks `soak_not_settled` for
that bit. The two settlement binaries exercise the same implementation
at the two- and three-channel capacities.

### Runner captures

The two same-boot cases fail against `99aba020`'s runner. Dropping only
`SOAK_END` logged `board_reset` even though the fake reset count was zero.
An early idle reply with time left started trials 2 and 3. See
`.build/ac14/baseline-runner.log`.

The repaired runner records `idle_before_end`. It preserves raw bytes,
events and trial identity and uses the existing capture deadline and
one bounded stop request. A missing end remains `missing_end` after an
idle reply. A delayed matching end settles the original capture. A parsed
boot diagnostic still allows bounded restart and leaves the old trial
incomplete. Port loss remains a separate event. On reconnect, idle alone
cannot justify another `S`. A running prior soak can take one explicit `X`,
with its matching settled end required before reuse. The fakes check
command order and counts and preserve the port-truncated bytes.

### Sources and verification

- MotorControl-RS `be3d5be` was clean. In
  `examples/common/RtuBusOwner.cpp`, `BusOwner::result` retains a READY
  terminal until `release` frees that exact slot. The seam is unchanged
  since the last RS inspection. The soak copies outcome evidence and
  releases only its own tickets.
- FieldCore-node `1e46e253` had unrelated restart, persistence and CLI
  edits. Its `src/devices/rs485_motor/Rs485MotorModule.cpp` ownership seam
  is unchanged since step 12. `startMotor` refuses retained work and
  `takeMotorResult` copies it before release. No vendor object, width or
  timing claim changed in this stage.
- The configured GCC Release build in `.build/ac11/native-make` ran all
  ten registered cases together. `soak`, `soak_n3`, both settlement cases,
  `soak_transcript`, `s2_soak_transcript`, `s2_soak_contract`,
  `s2_evidence_contract`, `bench_heap` and `bench_console` passed. The Python
  suites used console CPython 3.12.10 and ran 58 soak and 176 evidence tests.
  See `.build/ac14/inventory.log`, `native-final-build.log`,
  `ctest-final.log` and the build's `Testing/Temporary/LastTest.log`.
- `python scripts/check_firmware.py --target s2 --build-dir
  .build/ac14/firmware` passed the compile/link gate with ESP-IDF 5.5.5
  and Xtensa GCC 14.2.0. It verified 43 SDK source hashes, 588 compiler
  entries and the resolved ESP32-S2 configuration. The final image and its
  inputs are under `.build/ac14/firmware/20261228T221748296418Z-33664-z6dz_u7f/s2`.
  Keep the `motorcontrol_can_s2_bench.elf`, matching `.bin` and `.map`,
  `compile_commands.json` and `sdkconfig` together. The image SHA-256 is
  `f5f7d1d06bf34d97dd84ae6f6b136d3337b24f25264c5a31ffa1861fa4b87b96`.
  The local launcher used
  synchronous ESP-IDF logging, MinGW Makefiles and inherited temporary ACLs
  after the Windows async pipe and nested Python package-export directory
  failed. The compile and input checks remained enabled.
- Repository and CTest inventory, version, generated objects, Lichuan
  operation inventory, promptset integrity and whitespace checks passed.
  All 62 promptset fixtures passed with console Python.
  The focused native build omits unrelated executables, so the complete
  registration inventory was checked in the configured `.build/p8b-native`
  tree without running its other tests.

### Independent review at `444b8a7e`

I reviewed the changes from `99aba020747023bdeb90202d46571bd0d6fd4a58`
through `444b8a7e9741a12cea20979ae72fa33f87a7584e`. At review entry
`main` was one commit ahead of the local `origin/main` reference and
there were no reported working changes. I verified the checkpoint's S2
image hash, SDK hash count and compiler inventory. The step 13 sources
and fixtures matched at the start of step 14. The new tests rerun
settlement and the affected transcript checks.

- Fixture-node tracking could schedule a new explicit marker before
  the scheduler handled a stop or expiry. The test first finds the
  turn when the owner's unsuccessful marker makes the soak marker
  eligible. Stopping just before that turn failed at the checkpoint.
  With the fix, both `X` and duration expiry at that boundary leave two
  uploads, the original `6041` and the owner's `1000` marker. They issue
  zero explicit soak markers and settle the record. The existing
  fixture and node 3 tests still drain explicit markers admitted
  before the boundary.
- A foreign `SOAK_END` sent during a silence ping ended capture before
  the requested trial's real end. The runner now ties live capture and
  boot detection to the matching `SOAK_BEGIN` and matches the trial on
  `SOAK_END`. In the fake, capture continues to the real end, preserves
  both records and reports the inconsistent transcript. A foreign
  begin followed by a boot banner produces `no_begin`. The latter
  case sends only the startup ping, controller request and original
  soak request. The loss, delayed end and genuine reboot cases pass.

MotorControl-RS `be3d5be` and FieldCore-node `1e46e253` had unrelated
local edits at review. I checked `RtuBusOwner.cpp`'s exact-ticket
`result` and `release`, and the RS485 motor module's `startMotor` and
`takeMotorResult` seam. The source matches the earlier review in both
siblings. No drive claim changed.

The review logs are in `.build/ac14/review/`. The failures are in
`baseline-marker.log` and `baseline-foreign-end.log`. I rebuilt the
affected targets in `.build/ac11/native-make`, listed all ten cases
with `ctest -N -R`, then reran that selection with
`--no-tests=error --output-on-failure`. All ten passed. Console Python
3.12.10 ran 60 soak and 176 evidence tests. See `native-build.log`,
`inventory.log`, `ctest-final.log` and `LastTest.log`. The complete
CTest registration check used the configured `.build/p8b-native`
inventory again and passed.

`python scripts/check_firmware.py --target s2 --build-dir
.build/ac14/review/firmware` passed with the pinned SDK and the
local launcher described above. After a temporary-directory access
failure in the nested exporter, the rerun gave its disposable directories
inherited workspace permissions. It verified 43 SDK sources and 588
compile entries. The ELF, binary, map, configuration and compiler database are
in `.build/ac14/review/firmware/20261228T222523048713Z-60952-gi8p1r16/s2`.
The image uses three SDO channels and eight PDO routes. Its binary SHA-256
is `4908f31aa2d3a099b0ff59d494f9adb4936ae7aa491649d542b8c59fdae7b65d`.
The recorded revision is the checkpoint SHA with the review repairs
in the working tree. See `image-verified.txt` for artifact and source hashes.

All 62 promptset fixtures passed with console Python. Promptset integrity,
repository, generated version and objects, operation inventory and
whitespace checks also passed. See the review logs for the current checks.

Loaded UART backpressure, host delivery and timing under real traffic
remain unmeasured. Attended qualification and remote CI are deferred and
unverified. Exact-commit merge and release requirements remain in force.
Step 15 is the next eligible host stage. The step 12 blocker is unchanged.

## 15

The host exit uses checkpoint `399c76680e0638dbc59bb5d7e9e72a4f76e01bd7`
and the stage 15 working diff on `main`. The checkpoint changed the stack
checker, SDK response-file retention and workflow artifact paths. No later
commit or other visible worktree change was present at entry. Git could not
inspect the pre-existing `.lichuan-candidate-yzxfkyzk/` directory. The step 14
reviewed S2 binary and the three source hashes in its `image-verified.txt`
matched. The [preparation finding](#preparation-checks) remains valid for the
old stack results, which used two channels on both targets. The current
measurement below updates the [earlier storage table](#storage) at this
revision. The [placement report](prompt_53_storage.md#b02-record-sharing)
and [17 December observations](../bench/20261217-clocked/README.md) retain
their original image and workload scope.

MotorControl-RS `74d05c4` was clean. In `examples/common/RtuBusOwner.cpp`,
`BusOwner::result` returns the exact READY ticket and `release` frees only
that ticket. FieldCore-node `4745f1a6` had concurrent edits outside the motor
module. In `src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor` guards
the retained result and `takeMotorResult` copies it before clearing the slot.
Both seams matched step 14. Preserve owned evidence after release when a
consumer needs it. No vendor value or device behavior changed.

### Image settings and checks

The workflow's `check_firmware.py --target s2` and `--target idf` compile/link
gates passed using ESP-IDF 5.5.5 at `b774170ff46c393eeb5e495ea37936038d3f4f4f`
and pinned Xtensa GCC 14.2.0 (`esp-14.2.0_20260121`). Each gate verified 43 SDK
source hashes and the resolved configuration. S2 verified 588 compile entries
and S3 verified 596. The Windows SDK reported `v5.5.5-dirty`. Its 42 tracked
paths shown as modified matched the reviewed manifests and were byte-identical
to the pinned Git blobs. See `.build/ac15/sdk-checkout.log`. Local commands
used `--build-dir .build/ac15/firmware`
and `--temporary-root .build/ac15/tmp`, with the SDK's console Python and the
step 14 Windows launcher. Initial configuration failed because the nested
package exporter could not write its temporary archive. An escalation request
could not be processed. The successful in-workspace rerun used MinGW Makefiles,
synchronous IDF logging and inherited directory permissions for disposable
workspace directories. The project input, SDK and link gates stayed enabled.

| Setting | ESP32-S2 `s2` bench | ESP32-S3 `idf` probe |
| --- | --- | --- |
| Retained directory under `.build/ac15/firmware/` | `20261228T233656093616Z-32708-xwhxlvch/s2` | `20261228T233820141620Z-24556-7dz4pn33/idf` |
| Binary SHA-256 | `59b8afb1cdc5ad262c223d461a32f14a912e68df7c22383ec4029eabf95cbe2a` | `5c0a135a58d5f4483f8d6cb2925e3e38f5ef3934d416c3480b1ccd0a5d4b28df` |
| SDO channels / PDO routes | 3 / 8 | 2 / 8 |
| Owner request slots / owner producers / discovery targets | 7 / 5 / 2 | 6 / 4 / 2 |
| Resolved flash / console | 4 MB DIO / bench UART0, SDK console disabled | 8 MB DIO / SDK primary console disabled, secondary USB Serial/JTAG enabled |
| Checked layout consumers | 77 | 63 |

Pass each retained `compile_commands.json` as `--compile-commands TARGET=PATH`
to `python scripts/check_stack.py --require-toolchain --strict --jobs 8
--build-dir .build/ac15/stack-final --report .build/ac15/stack-final/report.json`.
The local run supplied `--toolchain-dir` for the pinned SDK compiler directory.
The strict run passed with S3 first, as in the workflow. The same check with S2
first reports identical layouts, size and alignment values, and stack results
in `.build/ac15/stack-reverse/report.json`. Both measured `-Os` and `-Og`.
The selected SDK `-Os` option checks covered core, CANopenNode C, `SdoClient`
and `CanBusOwner`. The checker reads the capacity definitions from the image,
compares the bus and application commands and propagates the layout to both
probes. Both images derive the three optional settings in `Capacity.h`. The
contract test also passes explicit overrides through both probes, switches
image argument order and rejects missing, mismatched and ambiguous evidence.
The report records the full probe flags and the database, response-file,
compiler and source hashes. Effective SDK modes were `gnu++2b` and `gnu17`.
The separate layout probe uses C++11 at `-Os`. Standalone stack runs are labelled
as estimates with header defaults.

| Target and optimization | Measured functions | Highest frame (bytes) | Highest known chain (bytes) |
| --- | ---: | ---: | ---: |
| S2 `-Os` | 2652 | 2016 | 6688 |
| S2 `-Og` | 3438 | 2016 | 7312 |
| S3 `-Os` | 2649 | 2016 | 6688 |
| S3 `-Og` | 3434 | 2016 | 7328 |

There were zero breaches of the 2048-byte frame and 8192-byte call-chain
budgets. The highest frame is in `ProbeApp.cpp`. The highest chain totals
are lower bounds. The statically checked subset omits SDK-only translations
and leaves unknown and indirect calls, runtime/library frames, task entry and
interrupt cost unresolved. A 16,384-byte configured task stack and its
8192-byte allowance beyond the chain budget give no loaded high-water result.

### Storage comparison

Each pair is `sizeof` / `alignof`, in bytes. The stack checker reads constant
symbols from Xtensa assembly. An independent translation unit read the capacity
flags directly from the retained owner compile command, compiled byte arrays of
length `sizeof(T)` and `alignof(T)` with the matching compiler at `-std=c++11
-Os`, and used `nm -S --defined-only` on the unlinked objects. All 25 sizes and
alignments matched per target. The two strict reports also matched and all 247
stack source hashes rechecked. See `.build/ac15/comparison.log`.
Reproduce the independent check with `python .build/ac15/independent_probe.py
S2_DATABASE S3_DATABASE`. The generated source, commands, symbol output and
`measurements.json` are in `.build/ac15/independent/`.

| Type | S2 3 / 8 | S3 2 / 8 |
| --- | ---: | ---: |
| `CanBusOwner` | 18,312 / 8 | 16,760 / 8 |
| `SdoClient` | 12,752 / 8 | 11,152 / 8 |
| `Diagnostic` | 416 / 8 | 416 / 8 |
| `Completion` | 272 / 8 | 272 / 8 |
| `PdoRoute` | 156 / 4 | 156 / 4 |
| `PdoRecord` | 832 / 8 | 832 / 8 |
| `ReadContext` | 1936 / 8 | 1936 / 8 |
| `ReadValue` | 96 / 8 | 96 / 8 |
| `ReadProvenance` | 80 / 8 | 80 / 8 |
| `ReadTarget` | 44 / 4 | 44 / 4 |
| `Binding` | 32 / 4 | 32 / 4 |

- **Nested.** `FirmwareProbe` contains `CanBusOwner` (23,040 and 21,264 bytes
  for the whole probe). The S2 task separately places the `SdoClient`. The
  owner contains 24 diagnostics (9984 bytes), including their 24 completions
  (6528 bytes within the 9984). `SdoClient::pdos_` owns the PDO records and
  their metadata. Reducing the independent probe from eight to seven routes
  changed `SdoClient` to 11,896 / 10,296 bytes, 856 fewer on each target at
  the same channel count. That comparison sacrifices a route slot. `ReadContext`
  contains 15 values (1440 bytes), including provenance (1200 bytes within
  those values). Each provenance contains a binding. The context also owns
  its frozen target. Count each allocation only once.
- **Shared S2 arena.** The nine record kinds in the bench entry share the
  `ARENA_BYTES` block. `RouteRecord` is the maximum at 39,904 bytes with
  8-byte alignment. For example `PdoExperiment` uses 27,368 bytes and
  `AcquisitionRecord` uses 16,232 in that block. Smaller records can use the
  tail for transient plan placement where the entry's compile-time bounds allow it.
  S3 type sizes are for comparison and imply no S3 bench arena allocation.
- **Concurrent S2 storage.** `reserveBenchHeap` requests distinct blocks for
  the arena, the 10,768-byte `BenchRoute` and up to two 42,904-byte
  `AxisSession` objects according to the controlled node table. With two
  requested sessions those payloads total 136,480 bytes. `RouteWork` (9440)
  and `SaveWork` (11,768) have separate conditional lifetimes. Console axis
  placement also has its own blocks. These payloads exclude allocator overhead,
  fragmentation, other allocations and the owner task stack.

### Host handoff

`cmake --build .build/ac11/native-make --parallel 8 --target capacity_test
capacity_n1 capacity_n3 capacity_n8 capacity_n32` and `ctest --test-dir
.build/ac11/native-make -R '^(capacity(_n[0-9]+|_mismatch)?|stack_check_contract|firmware_build_contract)$'
--no-tests=error --output-on-failure` passed all eight registered cases.
Console Python 3.12.10 ran 64 stack and 54 firmware contract tests. The firmware
contract checks that both response files survive cleanup of the disposable build.
CTest inventory and logs are in `.build/ac15/ctest-inventory.log` and
`.build/ac15/ctest-final.log`. The repository and full CTest registration checks,
generated version and object checks, Lichuan operation inventory, promptset
integrity, all 62 promptset fixtures and `git diff --check` passed.
The independent review below rechecked these inputs.

Use the two image settings above for stages 16 and 17. Stage 16 owns equal-capacity
placement and retained-data tests. Stage 17 owns service-gap and queue evidence.
B04 and B05 still need lifetime-preserving proof for any proposed reduction.
B06 and S65 still need contiguous and minimum internal heap, stack high-water
and service gaps under the intended load. The historical one-axis startup and
two stationary witnesses with 1784 bytes free establish no board maximum.
Step 12's standard package rerun remains open before 28. Remote CI is deferred
and unverified. Exact-commit merge and release requirements still apply.

### Independent review at `ddc65f41`

Reviewed `40250b1394fdba515ebb25aad4a49be014ff51c2` through
`ddc65f41e220e3fe098aab83a66fd3ccf9158104` on `main` and the local repairs
to the checker, tests, workflow and records. There were no later commits
or visible unrelated edits at entry. The existing inaccessible directory
above was untouched. The local tracking ref was two commits behind.
AgentCore owns Git writes and synchronization. This was a solo review with
the available model. The two sibling revisions and ownership functions
above were unchanged. Both siblings had unrelated working edits during
review. Their motor seams still preserve a result until explicit release
or consumption. No sibling or device-facing source changed here.

The original databases passed, but copies with a missing `FirmwareProbe.cpp`
or a `CanBusOwner.cpp` row compiling `SdoClient.cpp` also passed. Adding
`-Wp,-UMOTORCONTROLCAN_SDO_CHANNELS` to the S2 owner command left the
checker reporting three. The pinned preprocessor with `Capacity.h` selected
two. A compiler with an extra name prefix and conflicting `arguments` and
`command` also passed. The checker now verifies the named input and compiler,
requires shared consumers, checks the retained IDF component lists and
rejects ambiguous or indirect options. See `baseline.log`, `undef.log`
and `stack-red.log` under `.build/ac15/review/`.

The workflow previously picked the first database in each directory.
It now passes quoted patterns to the checker. A local Git Bash trial of
an earlier shell guard failed at process initialization with Windows
error 5 and the approval request failed before launch. The Python check
replaces that guard. Reading the workflow arguments and trying six local
directory combinations accepted only one database per target
(`workflow-check.log`). No remote job ran.

The following paths are relative to `.build/ac15/review/`. Rebuilt both
images at `ddc65f41` with the pinned SDK and the Windows setup above.
For each `TARGET` used `python .build/ac14/run_console.py scripts/check_firmware.py
--target TARGET --build-dir .build/ac15/review/firmware --temporary-root
.build/ac15/tmp --idf-path $env:IDF_PATH --idf-python
"$env:IDF_PYTHON_ENV_PATH\Scripts\python.exe"`. Both gates passed. The
SDK source hashes, resolved settings, image capacities, command counts
and consumer counts matched the earlier builds. The SDK's 42 reported
modifications still matched the pinned blobs byte for byte.

| Target | Reviewed build under `firmware/` | Binary SHA-256 |
| --- | --- | --- |
| S2 `s2` | `20261228T235112650422Z-29684-8bdpml52/s2` | `a317e1b1990bc276cdc7346ddb6971acf543c2e22e70bded601afe979476bd3b` |
| S3 `idf` | `20261228T235241521280Z-58312-tdzo6jvi/idf` | `847ecb0903f290cf8b864885a76abd0890c8f81523713ccd2bf49fdea7b66196` |

With `$work=.build/ac15/review` and `$bin` the pinned compiler directory,
ran `python scripts/check_stack.py --require-toolchain --toolchain-dir $bin
--build-dir "$work/strict" --report "$work/strict/report.json" --strict --jobs 8
--compile-commands "esp32s3=$work/firmware/*/idf/compile_commands.json"
--compile-commands "esp32s2=$work/firmware/*/s2/compile_commands.json"`.
Reversing the arguments into `strict-reverse/` produced the same results.
The four rows and storage table above match exactly, with zero breaches,
no baseline allowance and all 247 source hashes rechecked.

The linked ELF symbols from `nm -C -S --defined-only` confirmed each
`CapacityLinkTag`, `services` and `firmwareStorage` (S2) or `firmware` (S3).
In both SDK images, the DWARF `DW_AT_byte_size` attributes for the 11 types
in the storage table matched the C++11 probe (`dwarf-check.log`).
Reran the independent array probe above with the new databases. It used
`-std=c++11 -Os -mlongcalls -fno-exceptions -fno-rtti`, the owner capacity
definitions, the include paths from `examples/common/firmware_sources.json`
plus `include` and `examples/s2_bench`. All 25 sizes and alignments per
target matched. See `comparison.log` and `independent/`. A separate synthetic
S2 override with 3 channels, 7 routes, 9 requests, 6 producers and 3 discovery
targets also matched the adapter object tag and all 25 pairs (`overrides.log`).
Use the two reviewed image settings above for 16 and 17.

Repeated the native build and CTest commands above. All eight selected
cases passed, including the expected mixed-capacity link refusal, 70 stack
tests and 54 firmware tests (`ctest.log`, `LastTest.log`). Repository and
CTest registration checks, version and generated objects, Lichuan operation
inventory, promptset integrity, all 62 promptset fixtures and whitespace
checks passed. See `registration.log`, `promptset.log` and `promptset-tests.log`.
Loaded memory, timing and physical qualification
remain unverified. Step 16 is next.
Step 12 remains partial. Remote CI is deferred and unverified. Final
merge and release checks on the exact commit remain required.

## 16

Started from `87042601`, the independent step 15 review on `main`.
The tracking ref `origin/main` matched at entry. The changes from `ddc65f41`
repair image selection, command validation and completeness of consumer evidence.
Both reviewed compile database hashes matched. The covered firmware inputs for
S3 were unchanged. The S2 console source, header and entry point changed here,
so the S2 artifact and the shared strict stack comparison were refreshed.
Git could not inspect the existing `.lichuan-candidate-yzxfkyzk/` directory.

MotorControl-RS `74d05c4` and FieldCore-node `4745f1a6` had concurrent edits
outside the ownership seam. The source matched step 15. In RS
`examples/common/RtuBusOwner.cpp`, `BusOwner::result` retains the exact READY
ticket until `release`. In FieldCore-node
`src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor` preserves an unread
result and `takeMotorResult` copies it before release. Keep those lifetimes in
the CAN console and trace. No vendor object, timing or device behavior changed.

### Placement and transfer

`reserveBenchHeap` requests separate blocks largest-first for the record arena,
route, and up to two sessions. `startRoute` still ensures the bindings and places
record storage, sessions and route work. Its final arming gate now calls
`BenchConsole::beginRoute`, which shares the firmware path with the host console
fixture. A failed placement returns before `BenchRoute::begin`. Local axis
placement returns the partial blocks for the failed axis. An axis already placed
keeps its storage and existing evidence. The route and session reservations
are separate from those axis blocks and keep their current lifetimes. See the
[placement report](prompt_53_storage.md#b02-record-sharing) and the
[console fixture](../../test/bench_console_test.cpp).

| Host case | Checked result |
| --- | --- |
| Fragmented second axis | Refusal on its record block returned both partial grants. The first motion attachment, arming time and trial, and loaded record still matched. No simulated frame was sent by placement. |
| Failed paired arming placement | The first axis obtained all three blocks. The allocator granted one block of the second axis, refused the remaining blocks and recovered the partial allocation. The route stayed idle with no record or traffic. The first axis had no armed trial or motion attachment from the pair. |
| Startup-owned and pre-existing storage | Startup end returned its own eligible axes in the existing cleanup case. A separate case placed an axis before startup and verified that startup end kept it. A later explicit selection could yield that pre-existing idle axis after the target placement failed. |
| Selection and held work | A pool sized for one axis checked transfer after failed placement and attachment of the selected motion. A retained terminal stayed readable and blocked transfer until explicit `release`. Fixed attachment, loaded record, armed trial, named stop with `armedTrial` cleared, and a busy session with an admitted upload each refused transfer. The guard cases sent no traffic from placement. |
| Failed retry after detachment | The refusal named requested node 2 and detached node 1. Neither motion was attached at the failure boundary. The old node could place again after backoff, and the same selection retried without yielding again. A new selection could transfer the blocks. No simulated frame came from the transfer or retries. |
| Pending events and stop capacity | A failed placement under console heap pressure preserved the owner's pending receive-loss cause and the scheduled recovery obligation. The named stop guard kept the ordinary halt path available under pressure. `group_stop` also stopped both simulated members with all ordinary result slots retained, then verified the ordinary results were still owned. |
| B04 and B05 | `can_bus_health::traceAfterResultSlotReuse` verified both terminal payloads, result and sequence identities, and step numbers after result and sequence release and slot reuse. `drive_state::rejectionAndPartialHistory` rejected stale per-field generation and timestamp evidence and preserved the read context and output byte-for-byte. |

### Layout decision and handoff

Keep the reviewed layouts. The completion in a diagnostic remains readable
after the originating result is released. Field provenance retains the binding,
generation and time needed to reject stale history, even when enclosing evidence
looks current. The S2 arena already shares mutually exclusive records. There was
no demonstrated equal-load duplication to remove without changing those lifetime
contracts. Queue counts, route capacity, storage layout and PSRAM policy did not
change. The [stage 15 measurements](#15) still describe the storage sizes.

The seven required CTest cases are `bench_heap`, `bench_console`, `axis_storage`,
`storage_placement`, `group_stop`, `can_bus_health` and `drive_state`. Built their
`_test` targets with `cmake --build BUILD --parallel 6 --target ...` and ran
`ctest --test-dir BUILD -R '^(bench_heap|bench_console|axis_storage|storage_placement|group_stop|can_bus_health|drive_state)$'
--no-tests=error --output-on-failure`. The default MinGW Release build is
`.build/ac11/native-make` (2 channels, 8 routes). The second build is
`.build/ac16/n3` with `-DMOTORCONTROLCAN_SDO_CHANNELS=3`
and `-DMOTORCONTROLCAN_PDO_ROUTES=8`. The initial new startup fixture lacked
its runtime attachment. The console test exposed the missing setup and the
fixture now uses the same executor setup as the existing startup cases.
All seven cases passed on both capacities. See `default-verified-ctest.log`
and `n3-verified-ctest.log` under `.build/ac16/`. The `s2_bench_console_contract`
and `stack_check_contract` also passed with console Python 3.12.10. Repository
and CTest registration checks, version and generated objects, and the Lichuan
operation inventory passed. Promptset integrity, all 62 promptset fixtures and
`git diff --check` passed. The independent review below rechecked these inputs.

The S2 compile-only gate used `python .build/ac14/run_console.py
scripts/check_firmware.py --target s2 --build-dir .build/ac16/firmware
--temporary-root .build/ac16/tmp` with the reviewed ESP-IDF 5.5.5 Windows
environment and console interpreter. It verified 43 SDK source hashes and
588 compile entries. The retained build is under
`.build/ac16/firmware/20261229T000839115769Z-60784-kxb2pwmy/s2`.
Its binary SHA-256 is `34f9c3e093a89f13a53fe3517f5f01cadd7b1e60f36cf8969db4165466465581`.
The strict stack check used that database and the unchanged stage 15 reviewed
S3 database at `-Os` and `-Og`. The command follows the step 15 invocation,
with `.build/ac16/stack` as its output and only the S2 database replaced.
Both targets passed with zero breaches and the same highest frames and known
chains as stage 15. The known chain totals remain lower bounds. All 247
stack source hashes rechecked and the size and alignment tables matched.
Linked S2 DWARF also matched the reviewed ELF for `BenchConsole` (7528 bytes),
`BenchAxis` (3104), `AxisRecords` (1408), `ProbeMotion` (7520),
`AxisSession` (42,904) and `BenchRoute` (10,768). See `stack/report.json`
and `storage-comparison.log`.

Use S2 3/8 and S3 2/8 for stage 17, together with the workload and settlement
evidence from stages 13–14. The December one-axis checked startup and
two stationary witnesses with 1784 bytes free still leave total free heap,
largest internal block, stack high-water and service gaps under load to attend
and measure. Step 12 remains partial. Remote CI is deferred and unverified.
Exact-commit merge and release requirements remain in force.

### Independent review at `5dba12b8`

Reviewed `870426010fc0db639c3a7b47cd614189426c043d` through
`5dba12b8541a2c34a39d27b9f7e85c7036269fb7` and the local repairs on `main`.
There were no later commits or visible unrelated edits. The existing
inaccessible directory was left alone. The local tracking ref was one
commit behind. AgentCore owns Git writes and synchronization.

MotorControl-RS advanced to `076eebad` with a clean worktree. Its result
and release functions still preserve the exact ticket until explicit release.
FieldCore-node stayed at `4745f1a6` with unrelated edits outside the motor
module. Its motor result still survives until the consumer copies and clears
it. Both source comparisons used the functions above. The review was performed
solo with the available model.

The shared gate accepted a callback that reported success without placing
the second axis. The host case failed at the refusal assertion at the
checkpoint (`.build/ac16/review/red.log`). The gate now checks the actual
placements before calling `BenchRoute::begin`. Both this incomplete placement
and the real partial allocation failure leave the route idle with no record,
new arming evidence or simulated traffic. The same trial can be admitted
after both axes are supplied. The startup transfer, retained results, trace
payloads, and per-field provenance cases above all passed again.

Under `.build/ac16/review/`, `native-make-ctest.log` and `n3-ctest.log`
record all seven required CTest cases passing with 2/8 and 3/8 respectively.
The inventory and build logs are alongside those results. The console and
stack checker contracts also passed (`related-contracts.log`) using
console Python 3.12.10. There was no layout or queue capacity change.

The repeat S2 gate used the same pinned SDK, Windows launcher and temporary
root as above with `--build-dir .build/ac16/review/firmware`. The output is
`.build/ac16/review/firmware/20261229T001721299141Z-68988-lln9q5nh/s2`.
Its binary SHA-256 is `90fd5a165bb73210bf21134f5f912a19a2e68d1564d0b1b475e84299b7f97dc7`.
Verified the retained stage 15 S3 database, response files, configuration
and image hash again. The strict command supplied those S3 and rebuilt S2
databases as `--compile-commands esp32s3=PATH` and
`--compile-commands esp32s2=PATH`, with `--require-toolchain --strict --jobs 8`,
the pinned compiler directory and `--build-dir .build/ac16/review/stack
--report .build/ac16/review/stack/report.json`. Both targets passed with
no allowances. The highest frame was 2,016 bytes on each target at both
optimizations. Known chain maxima were 6,688 bytes at `-Os` and 7,312 on
S2 or 7,328 on S3 at `-Og`. These chains remain lower bounds.

The 247 source hashes, size and alignment tables, and six named linked
S2 DWARF sizes were verified in `image-comparison.log`. Use the reviewed
3/8 and 2/8 image settings for step 17. Repository, CTest registration,
generated-file, operation inventory, promptset integrity, all 62 promptset
fixtures and whitespace checks passed. Step 12's standard package check
remains open before 28. Loaded heap, stack and service gaps, physical
qualification and remote CI remain unverified. Keep exact-commit merge
and release checks.

## 17

Started at `2f72828b` on `main`, matching the local `origin/main` reference.
The diff from `5dba12b8` tightened step 16's pair placement gate and added
a regression for a callback that reports success without placing the peer.
The working tree had no visible unrelated edits. Git could not inspect the
existing `.lichuan-candidate-yzxfkyzk/` directory. The step 13 workload and
step 14 settlement suites were reused, and all 247 stack-source hashes and
both retained database and response-file hashes matched the step 16 review.
Stage 17 changes host fixtures and capture analysis only. The reviewed 3-channel/8-route S2 and
2-channel/8-route S3 compile evidence remains applicable. No cache setting,
device protocol, queue capacity or firmware timing policy changed.

MotorControl-RS `4185055` was clean. In `examples/common/RtuBusOwner.cpp`,
`BusOwner::service` closes queued work at the supplied cutoff before starting
another request. A dispatched transaction has separate runner and retirement
evidence. Retain the distinct boundaries in the CAN comparison. On resumption,
MotorControl-RS matched the checkpoint. FieldCore-node advanced to `f77a098e`
with concurrent changes outside the motor module. Its
`src/devices/rs485_motor/Rs485MotorModule.cpp` `startMotor` and `takeMotorResult`
ownership seam matched the step 16 review and still protects unread results.

### Owner, SDK and reply boundaries

`FirmwarePhaseTiming` counts cycles only when all four running-turn boundaries
are sampled. The owner/application phase is followed by promotion, node
observation and bitrate publication, then evidence collection. The final
`dispatchAdmitted` is a separate dispatch-only owner turn plus promotion when
it detects fresh work. `firmware_probe` checks late admission, an idle skip and
the distinct dispatch timing counter. `PassMeter` measures start-to-start gaps
and work time in microseconds. Its once-per-pass resource sample can miss
transient occupancy and does not measure the SDK queue. The host clock samples
in the test are neither Xtensa cycles nor real wire latency.

`CanBusOwner` copies the request and its operation, step, deadlines and binding
on admission. A queue cutoff can expire while it waits in the owner
(`QUEUE_EXPIRED`). The owner `TX` diagnostic records handoff into local staging
and a frame identity with its controller epoch. The completion's historical
`controllerAccepted` field is set by that transport handoff's callback.
`TwaiAdapter::promote` permits one active frame, checks eligibility before
the SDK and leaves a `DEFERRED` frame queued. The SDO response cutoff starts
at `SdoClient::noteSubmitted`, bounded by the overall deadline. The matching
`TX_REPORT` retires the frame; a positive report confirms controller TX, and
the matching SDO reply is separate. Exact capture time is only available when
the input supplies it. Terminal processing time uses the owner's microseconds.

The added TWAI fixture identifies the operation/step/epoch as 1/1/1 in each
fresh rig. Peer TX occupies promotion when the target is admitted at 10 µs
and handed off at 11 µs. The peer read completes at 29 µs and the first driver
call for the target defers. The fixture checks the same serial on later SDK
acceptance, matches the report to the local frame identity and checks the
retained terminal and qualified receive event. The overall cutoff is 1000 µs,
the held cutoff is 110 µs and the sent response cutoff is 130 µs.

| Fake branch | SDK acceptance / report / reply (µs) | Terminal (µs) and evidence |
| --- | --- | --- |
| Held queue expires at equality | No SDK acceptance. Owner retires the held frame before promotion can report it. | 110, adapter service timeout with no possible TX or effect. Separate firmware fixture reached `QUEUE_EXPIRED` before native promotion. |
| Interlock withdraws before SDK | No SDK acceptance, proved-unsent report processed at 31. | 31, no possible TX or effect. |
| Accepted write, no timely reply | 30 / 35 / late reply after cutoff. Peer heartbeat remains serviced while the write waits. | 130, effect uncertain. No second submission of the write and the late reply leaves its terminal intact. |
| Ordinary success | 30 / 35 / 129, exact fake receive time. | 129, matching acknowledgement and no unresolved effect for this SDO. |

The host fixture observes the SDK callback directly. On the bench,
`SoakTwaiTap` counts deferrals and keeps bounded submission results and driver
serials. Some timestamps describe a turn or later drain. The retained image
captures lack a complete per-request timeline linking the exact SDK acceptance,
queue occupancy and reply for the unexplained local ends. No firmware tracing
was added. Its additional loaded cost and exact target-side timing remain unmeasured.

### Matched load and retained captures

The bench-console fixture used the same ready-axis and relative position request,
20 ms heartbeat spacing and fake UART allowance of 32 bytes per pass with
debug off and raw tracing on. The resumed fixture includes the separate S2
dispatch at the end of each pass. It compares the full sequence of 27 TX
frames, including six writes, and observes 16 steps of fake displacement.
At both capacities and in both modes, the simulated action completed at
228,000 µs, the terminal was emitted within the run window and all 50 peer
heartbeats were processed. The maximum simulated start-to-start gap was
1000 µs over 1000 turns and the sampled owner queue/active/retained peaks
were 0/1/0. Trace output changed from zero to 54 records. Host wall time
was 492/643 µs (off/on) at 2/8 and 591/745 µs at 3/8. The wall samples
include the whole fake pass and console output. Target pass cost, isolated
trace overhead and real position timing remain unmeasured. See
`resume-default-LastTest.log` and `resume-n3-LastTest.log`.

Separately, the stage 13 default two-node state-read load ran at 20 ms
operation spacing on 1 ms turns with the original unmatched-frame and
0/70/128/202-heartbeat pressure cases. The native producer and Python
replay ran in one CTest selection, including the frozen dump and abandonment
cases. `soak_settlement` repeated the pending-output and ticket settlement
cases from stage 14. The ordinary soak excludes declared background PDO
traffic for this image as established in [step 13](#13). The position
comparison uses the bench console path and its own matched heartbeat load.

The two [S41 captures](../bench/20261205-p66/runs.zip) still report 1886/9 and
1873/14 reply timeouts/local ends. The final `SOAK_OUT reason` rows have zero
`QUEUE_EXPIRED`. `SOAK_GAP` sampled zero owner-queued requests and one active
request in each run, while `SOAK_CON` counted 40 and 20 SDK deferrals respectively.
Those totals do not associate any individual local end with a prior pending TX.
The held-expiry fixture demonstrates one possible class, not the cause in either
capture. Historical pass and cache measurements remain scoped to their
[images and workloads](prompt_56.md#measurements).

Run [033](../bench/20261208-attended/sync-033.zip) contains 18,621,214 bytes.
Its 102-byte partial line matches `partial_line_hex` byte for byte in the
[summary archive](../bench/20261208-attended/runs.zip). It starts `TIMING pass`
after `PDOW_END` and `STATS`. The summary reports 180,000 expected sends,
`local_tx_complete=true` and zero watch capture gaps. This is completion of the 2 Mbaud watch, with
no attribution for the incomplete post-watch line.

`python .build/ac17/uart_tail_final.py` called `scripts/s2_uart_compare.py
--format raw --baud 2000000 --host PATH --external PATH --json NEW_PATH`
for four cases. For replay, read `c1208/033-sync10-30min/rx.bin` from
`sync-033.zip` and `summary.json` at the same member prefix in `runs.zip`.
The intact excerpt starts at byte 18,604,399 and ends at the final LF
inclusive. Create the damaged copy by deleting bytes `[12345, 12409)`
relative to the excerpt. The actual tail starts at the same file offset and
includes the 102 bytes after the final LF.
The identical complete excerpts returned 0. Deleting 64 bytes inside one
`PDOW_ID` line in the host copy returned 1 and located the deletion at offset
12,345 in the comparison excerpt. Replaying the same damaged bytes on both
sides returned 0 for byte agreement. For the actual retained host tail no
independent wire capture exists, so the comparator returned 4 and could not
attribute the loss. The first replay attempt hit an existing JSON output
and returned 2. Using fresh output paths preserved the previous results.
The final excerpt results are in `uart-tail-final/` and `uart-tail-final.log`.

`python .build/ac17/uart_replay_final.py` repeated the intact and deletion
cases from the start of the capture through its last LF, including the watch
origin. The initial full replay found that the comparator restarted the
evidence parser on each 1 MiB block. It reported 342,285 malformed lines
in the intact input and counted sequence jumps because it omitted compact
frames from watch numbering. The regression also distinguishes shared
unrecognized text from recognized malformed records. The comparator now
streams the same evidence parser over the complete line index, carries the
origin until watch end or boot, and uses compact sequence numbers without
inventing a print timestamp. The full intact replay had 366,317 parsed
lines, zero malformed lines and zero numbering gaps. The 1,981 unrecognized
diagnostic lines remain visible and contribute no damage count. The damaged
copy yielded one exact 64-byte deletion at file offset 18,616,744. These
copies share one recording. The results in `uart-final/` prove the offline
comparison and give no evidence of where the original UART tail ended.

### Local checks and handoff

The default 2/8 MinGW build in `.build/ac11/native-make` ran `firmware_probe`,
`twai_adapter`, `twai_driver`, `can_bus_owner`, `can_runtime`, `sync_owner`,
`sync_watch_contract`, `s2_uart_compare_contract`, and the two separate
`planning_validator_contract` passes through CTest. The named native and
capture checks ran with `bench_console`, `soak` and `soak_settlement` in
`default-verified.log`. The second 3/8 build in `.build/ac16/n3` repeated
the TWAI comparison, matched position, soak and settlement (`n3-verified.log`).
Build the corresponding `_test` targets including `pdo_watch_test`, then run
`ctest --test-dir BUILD -R '^(NAME1|NAME2|...)$' --no-tests=error --output-on-failure`.
The initial fixture attempts exposed an omitted simulated UART refill, a wrong
expectation of an expiry report after owner retirement, and an unbuilt native
PDO transcript producer. Each was repaired and its failing check passed on
the rerun. No production path or acceptance limit changed.

The resume started at `cd01c485` with no later commits, staged changes or
visible unrelated changes. The inaccessible candidate directory persisted.
The local tracking ref remained at `2f72828b`. The stage 16 placement repair
is in that base. `resume-image-inputs.log` rechecked the 247 current source
hashes, SDK source pins, both databases and response files, configurations,
compilers, artifacts and layout evidence with the step 16 verifier. S2 3/8
and S3 2/8 remain the intended image settings. Work and local review were
solo. The independent review below rechecked these inputs.

Reproduce the resumed test runs from a configured MinGW tree with console
Python 3.12.10. The default tree is `.build/ac11/native-make` (2/8). The
second tree is `.build/ac16/n3` (3/8).

```powershell
$build = '.build/ac11/native-make'
cmake --build $build --parallel 6 --target firmware_probe_test twai_adapter_test twai_driver_test can_bus_owner_test can_runtime_test sync_owner_test pdo_watch_test bench_console_test soak_test soak_n3_test pdo_experiment_test device_evidence_test
$cases = '^(firmware_probe|twai_adapter|twai_driver|can_bus_owner|can_runtime|sync_owner|sync_watch_contract|s2_uart_compare_contract|bench_console|soak|soak_n3|soak_settlement|soak_transcript|s2_soak_transcript|s2_soak_contract|s2_evidence_contract|pdo_experiment|device_evidence)$'
ctest --test-dir $build -N -R $cases
ctest --test-dir $build -j1 -R $cases --no-tests=error --output-on-failure
$build = '.build/ac16/n3'
cmake --build $build --parallel 4 --target twai_adapter_test bench_console_test soak_test
$cases = '^(twai_adapter|bench_console|soak|soak_settlement)$'
ctest --test-dir $build -N -R $cases
ctest --test-dir $build -j1 -R $cases --no-tests=error --output-on-failure
```

All 18 selected checks passed at 2/8 and all four passed at 3/8. See the
`resume-*-inventory.log`, `resume-*-build.log`, `resume-*-ctest.log` and
`resume-*-LastTest.log` files under `.build/ac17`. The default run used
the retained step 13 ACL helper for disposable test directories under
`.build/ac17/tmp` through `PYTHONPATH`, `MC_CAN_STEP13_TEMP`, `TEMP` and
`TMP`. The assertions and test registration were unchanged.

`python .build/ac17/validator_load.py` ran two serial `ctest --test-dir
.build/ac11/native-make -j1 -R '^planning_validator_contract$'
--no-tests=error --output-on-failure` checks with console Python 3.12.10.
On the same 32-logical-processor Windows host they took 61.54 and 62.13 s.
Windows system CPU was 14.35% and 13.17% before launch and averaged 23.22%
and 24.02% during the runs. The highest two-second sample was 91.51% and
35.13% respectively. These are comparable local invocations with different
background peaks. Keep the 240 s timeout. Representative CI duration and
load remain unverified. See `validator-load.json` and `validator-{1,2}.log`.

The resumed pair used `.build/ac17/validator_load_resume.py` with the same
serial CTest command, console interpreter and local machine. CTest measured
59.89 and 56.05 s. System CPU was 7.36% and 8.29% before launch, averaged
13.77% and 11.08% during the sampled windows, and peaked at 39.79% and
22.99% over two-second samples. The helper uses Windows `GetSystemTimes`
and the final sample can include the interval from exit to the next poll.
See `.build/ac17/validator-resume/`. The command's test timeout remains
240 s.

After the comparator repair, reran the default selection above with
`planning_validator_contract` added. All 19 passed, including all nine
step 17 checks. See `handoff-inventory.log`, `handoff-ctest.log` and
`handoff-LastTest.log`. The full and excerpt comparisons were repeated
on the final parser (`handoff-uart-*.json`). The focused native
tree omitted unrelated binaries from the full registration check. Running
that inventory check with the existing complete `.build/p8b-native` tree
passed (`handoff-repository.log`). Promptset integrity, generated version
and objects, operation inventory and whitespace checks passed.

The supplemental `s2_pdo_contract` run found one pre-existing text fixture
error at `scripts/s2_pdo_test.py:1287`. `FirmwareTextTest` still searches for
the literal `soakActive || trialHeld || commissionHeld`. Step 14 changed the
production guard to `soakHeld` and moved the soak line through
`soakLineRefusal`. Both the test and the call site match the stage 17 base.
`pdo-text-baseline.log` reproduces the failure directly. The independent
review below repairs this fixture. Step 28 retains PDO host closure.

Step 27 is next. Step 29 can reuse the host timing and failure cases for
rehearsal. Keep S41 attribution, comparable loaded image service gaps and
position timing, 3 Mbaud behavior, and representative CI durations open.
An owner timeout, a controller loss and a serial gap need separate evidence.
The step 12 package rerun remains open before 28. Remote CI is deferred and
unverified. Exact-commit merge and release requirements remain in force.

### Independent review at `710d53a8`

Reviewed `2f72828b381be25e0805c1b98a95129dd40b2668` through
`710d53a8b249607c2f1f25cf74b233725fab822f` and the local repairs on `main`.
No later commits or unrelated edits were visible. The existing inaccessible
directory was untouched. The local tracking ref remained at `2f72828b`.
The review was solo with the available model. The two sibling revisions
above were unchanged. Both had edits outside the reviewed ownership functions.
The RS owner still distinguishes the queued cutoff from the dispatched
transaction. FieldCore-node still preserves unread motor results.

Two comparator tests reproduced defects at the checkpoint. Identical copies
with known damage printed a wire-loss attribution, and a damaged decimal
`n` field above the signed 64-bit index range raised `OverflowError`.
The comparator now reports parser damage in identical bytes with loss
location unverified. The evidence parser validates the uint32 watch and soak
sequence width before publishing a record. The valid uint32 maximum stays
parseable. See `comparator-red.log` and `comparator-focused.log` under
`.build/ac17/review`. The PDO fixture reproduced its missing substring and
now checks the held-soak gate, the collected command guard and the shared
record refusal used before `startSoak` (`pdo-red.log`, `pdo-focused.log`).
The gate code and registered tests stayed in place.

The replay under `.build/ac17/review/replay.py` verified the archived bytes
and summary, then ran six comparisons through the public offline CLI.
The full intact copy had 366,317 parsed lines, 1,981 unknown lines and zero
malformed lines or gaps. The synthetic 64-byte deletion was found at
18,616,744 in the full capture and 12,345 in the excerpt. Identical damaged
copies agreed and the report left loss location open. The actual full capture
with no external input returned 4 and reported just one malformed record,
the 102-byte unterminated tail. The excerpt has no watch origin, so its
compact rows cannot be decoded even where the comparison aligns bytes.
See `replay.log` and `uart-final/`.

The native commands above were repeated with `s2_pdo_contract` included
in the default selection and the validator run separately. All 19 default
and four 3/8 checks passed. Both capacities reproduced the TWAI boundaries
above. The position test again completed in 228,000 simulated µs with 27 TX
frames, 50 peer heartbeats and a 1,000 µs sampled gap. Host wall measurements
were 682/936 µs (trace off/on) at 2/8 and 563/728 µs at 3/8. See
`default-ctest.log`, `n3-ctest.log` and the matching `*-LastTest.log` files.
The archived S41 raw streams independently confirmed the timeout, local
end and deferral totals, including zero owner queue expiries (`s41.log`).

The two independent validator runs used the serial CTest command above
and `.build/ac17/review/validator_load.py` on the same 32-logical-processor
Windows host. Both passed all 62 fixtures. CTest measured 82.20 and 84.21 s.
System CPU was 42.16% and 40.10% before launch, averaged 52.15% and 66.09%
during the sampled windows, and peaked at 80.69% and 100.00% over
two-second samples. See `validator/validator-load.json` and the CTest logs.
Keep the 240 s timeout pending representative CI measurements.

The step 16 verifier rechecked the 247 current source hashes, both compiled
images, databases, toolchain inputs and storage comparisons
(`image-inputs.log`). Stage 17's diff contains no production firmware or
board settings changes. Repository and CTest registration checks, generated
files, Lichuan operation inventory, promptset integrity and whitespace passed.
Step 27 remains next. The step 12 package rerun stays open before 28. Loaded
service gaps, real position timing, S41 cause, 3 Mbaud behavior and remote
CI remain unverified. Keep exact-commit merge and release requirements.

## 27

Reconciled the drive cases on `2abdeb0e`, with local `main` and its
`origin/main` tracking ref at the same commit at intake. The stage 17 review
since `710d53a8` repaired compact watch bounds and attribution and updated
the stale PDO guard fixture. Its Python code and reports are inputs here.
Git could not enumerate the existing `.lichuan-candidate-yzxfkyzk/` directory.
The host work and local review were solo. AgentCore owns Git and the separate
review. Remote CI is deferred and unverified. Keep exact-commit merge and
release checks.

Reopened the EN86 and ZH86 PDFs (cover counted, pp. 9–13, 15–20) and
the V1.1 EDS from the [source manifest](../reference/SOURCES.json). Their
original bytes matched the manifest (`.build/ac27/source-hashes.log`). The
PDFs have no identified printed revision or firmware match. Rendered pp. 13
and 18 when checking tables. The English velocity sequence enables before
the parameter writes, the Chinese sequence puts the parameters first, and
the unsigned table conflicts with signed `60FF` in the dictionary and EDS.
The EDS I16 `605D` default does not establish a ramp effect. The DIP table
lacks the EDS's 50 kbit/s selection. The U16 `2300` commands have no
documented flash completion delay. EN86 and EDS list `2301` and ZH86 omits
it. Both describe the `2302` rising edge and manual return. The trailing
`2301=0` is software policy. No device claim or qualification changed.
The separately cited DSP 402 and CiA 301 clauses were not re-downloaded in
this offline stage. Retain their cited scope in the case specs.

MotorControl-RS `4185055` had concurrent documentation and runner edits.
`src/profiles/ess_rs/Communication.cpp::prepareCommunicationConfirmation`
retains two exact route candidates and gives each a separate deadline.
`src/profiles/ess_rs/Persistence.cpp::verifyPersistence` checks a separate
post-invocation restart and fresh readback. Keep those evidence boundaries.
The sibling's register commands do not apply here. FieldCore-node `f77a098e`
had unrelated edits. Its `src/devices/rs485_motor/Rs485MotorModule.cpp` still
refuses runtime node and baud changes and nonzero retries in
`applyRuntimeConfig`, and `takeMotorResult` preserves unread results until
copied. Neither sibling was modified.

### Coverage and prior counterexamples

The [P7 key tables](P7_effects.md) reconcile 31 EDS entries and 25 manual
keys for these four cases. Each table maps the exact keys and tested access
to the implementation and keeps unsigned/signed, WO/RW and transient state
conflicts visible. The current checked callers and remaining limits are below.

| Case and allocation | Current caller and checks | Effect and refusal boundaries |
| --- | --- | --- |
| [P1 · 6 EDS / 6 manual](P7_effects.md#p1--enable-mode-and-stops) | [ProbeMotion](../../examples/common/ProbeMotion.cpp), `enable_action`, `release_action`, `stop_action`, `mode_select`, `drive_state`, `probe_motion_actions`, `motion_console`, signed `haltOptionRead` in `driver_settings` and `driver_settings_preview`. | Mode, freshness and binding failures refuse; current already-enabled and already-released answers send no action word. A fresh product match gates new enable and a firmware difference remains explicit. Stop arbitration preserves the interrupted result separately. Q20 permits the checked I16 one-use upload only under its existing grant. Preserve S57 displacement, S58 running indication at zero reported speed and the word-seven cancellation fence. |
| [P2 · 9 EDS / 9 manual](P7_effects.md#p2--position-velocity-and-scale) | [Installed record consumer](../../test/installed_consumer/CMakeLists.txt) builds [record_checks](../../test/record_checks_test.cpp). Also checked `probe_records`, `record_console`, `lichuan_axis_profile` and the move, velocity and replacement suites. | `checkForwardVelocityTrial` checks the request, loop and scale before preparation. The exact +30 rpm case requires the 2 s enable window, 300 ms spacing, 4 s run spacing and 4.5 s stop spacing. The age limit must cover at least seven service budgets for one observation. The overall stop deadline must allow the command and two observations. Tests reject a changed field and stale evidence before TX. Signed position and conversions have host coverage. The forward record remains closed, 2200 remains unchanged and reverse approval, zero ramps and wider rates stay open. |
| [P3 · 6 EDS / 5 manual](P7_effects.md#p3--address-heartbeat-and-retention) | [ProbeCommissioning](../../examples/common/ProbeCommissioning.cpp), [shared console](../../examples/common/ProbeConsole.cpp), `node_setting`, `probe_commissioning_app`, `configuration_restore`, `persistence`, `raw_evidence` and `heartbeat_communication`. | The typed confirmation uses two exact read-only slots and preserves the original write outcome through permitted retirement and rebind. A late reply and another responder cannot establish identity or activation. The 50 kbit/s request refuses before reopen. Save and restore need their own attempt, and their ACK never attests retention. Abort, loss, boot, cap and backup refusals stay explicit. `1017` only admits fresh 0 to 1000 ms, without a verified reverse transition. |
| [P5 · 10 EDS / 5 manual](P7_effects.md#p5--faults-and-coordinate-changes) | [Fault actions](../../src/profiles/lichuan_c/Actions.cpp), `alarm_clear`, `counter_clear`, `reference_action`, `release_action`, `network_events`, `nmt_services`, `sdo_reconciliation`, `can_bus_recovery`, `supervisor_recovery` and the action-word reads in `driver_settings`. | Both clear methods and all counter steps retain abort and lost-reply evidence without replay. The `2302=1` possible-TX notice invalidates coordinates, reference and limits once; cancellation before it preserves them. Separate release loss retains uncertainty. The stage 03 `bench_console` and installed paired-consumer cases reproved S62: the old snapshot and failed refresh cannot arm motion, peer evidence remains usable and a new authorized acquisition is required. |

The first gap was S27's campaign record. The saved attempts were
counted by address, so the count could follow the wrong entity after a
route change. `s2_bench.py` now requires an explicit `--persistence-specimen`
fixture label for save and restore, appends it in the existing synced send
record and applies the same cap across addresses when caps are enabled.
The fake sees the entry before handoff, loses the reply, then verifies a
fifth attempt for that specimen refuses at another address without opening
the backend. The existing per-address caps still apply. The label is a
caller assertion and must remain stable. Older unlabelled attempts need
separate reconciliation against the specimen budget. Stage 29 needs the
fixture label and the remaining approved budget before admitting any save.

### Retained comparisons and handoff to rehearsal

`retained-decisions.log` rechecked 019 / 281 and 025 / 286 separately from their
raw archives. The word 6 to word 7 changes were +7 and −663 counts, and each
had two released zero-speed stop observations. Run 022 / 284's stop remained
uncertain and its retained text lacks a terminal `END trial` record. Run
024 separately acknowledged standstill. A matching identity tuple and run
014's earlier loop reading establish neither physical continuity nor loop
at 019/025. P3 runs 217, 234 op 51, 303 and 304 reproduce cold `6083=200`,
`2201=4000`, `1017=1000` and `2201=1000` respectively. The 373 write at node
1 ended uncertain, 382 refused node 5 locally and the passive heartbeats
cannot identify the drive at 5. The [field comparison](P3.md#field-comparison)
separates changed retained fields, unsaved losses, unchanged backups without
proof, unsupported restores and unknown fields. Rechecked all 190 rows of
1114 against both baselines and all 44 readiness rows against 1095–1096.
Read `1117/1118` with the [restoration record](../bench/20261217-clocked/README.md#second-restoration)
for session closure and peer continuity. These records grant no current
motion or route permission.

`retained-faults.log` matched the 21 archived member hashes in the reviewed
November interval and the 34 requests in the full ladder. The full ladder's
counts and the follow-up clear and release results remain separate in the
[incident report](P5.md#retained-incidents-and-results). In particular,
5352's sequential reads are not 5353's released pair, 5323 remains uncertain
and 067's counter change is distinct from 070's enable. Rechecked archived
unplug/refusal and explicit recovery records. Host reconnection keeps
unconfirmed writes uncertain and sends no implicit recovery write.

| Trial ID | Consumer, test or retained result to carry into 29 | Acceptance and cleanup still to rehearse |
| --- | --- | --- |
| `P1-enable` | `enable_action`, `mode_select`, P1 runs 031, 098 and 819 | Capture request and display, state and independent marked-shaft positions at words 6, 7 and 15. End released, stationary and in the recorded mode. |
| `P1-release` | `release_action`, `velocity_owner` word-seven guard, 036/039 and 088 | Keep definite-unsent word 15 and the complete 8033/0001 cycle with zero speed and errors as distinct prerequisites. Record the single experimental outcome or refusal. Keep mode 3 enabled idle separate and allow no automatic follow-up release. |
| `P1-stop` | `stop_action`, `probe_motion_actions`, 078–087 and 1051–1052 | Record request, ACK, independent braking distance and standstill separately for HALT and quick stop. Holding torque needs a suitable independent fixture. Retain any interrupted operation and inhibit on uncertainty. |
| `P2-travel` | `move_relative`, `move_absolute`, `move_angle`, `move_commanded`, 032/064 and 704 | Verify scale, origin and exact request with calibrated travel, endpoints and direction. Keep commanded-base evidence synthetic. Restore mode and scale and verify release and faults. |
| `P2-velocity` | `record_checks`, `probe_records`, 019, 022, 024 and 025 | Keep the record closed until loop, scale, start and stop evidence match the request. Require independent travel and speed bounds and verify the actual stop. Refuse stale and inadequate schedules before TX. |
| `P2-change` | `move_replacement`, `velocity_change`, 122/126 and 714/717 | Observe one replacement and measure the trajectory after each ramp change. Preserve lost-write uncertainty and original stop. Verify restored ramps independently. |
| `P3-route` | `node_setting`, `probe_commissioning_app`, 373–393 and 443–459 | One isolated released specimen, DIP record, spare route and proven return path. Check CAN identifiers and fresh identity separately. 125/250 kbit/s remain unmeasured, 50 refuses, and the original rate and address must be read back. |
| `P3-retention` | `persistence`, `configuration_restore`, `s2_bench_contract`, S27 ledger, 115/217/234, 246/303/304 and 489 | Bind the specimen and remaining approved budget. Retain the checked backup. Inhibit on damaged evidence or loss and count the attempt. For an approved comparison use distinguishable reversible values, witness restart and read before reapplying. Verify restoration, mode, release, standstill and faults. Do not repeat 489. |
| `P3-heartbeat` | `heartbeat_communication`, 244/247 and 870/934 | Use only the admitted transition, measure cadence with an independent tap and prove a reviewed return before any other transition. Restart does not restore zero. |
| `P5-fault` | `alarm_clear`, `driver_settings`, 5323/5324 and 5352/5353 | Natural scoped incident only. Record LED, EMCY, faults and stationary shaft before clear. Verify clear and release separately. Unknown and restart-only faults remain refused. |
| `P5-counter` | `counter_clear`, `reference_action`, 067 and 070 | Capture independent stationary shaft and before/after coordinate evidence. Retire reference and dependent limits even if zero is observed. No re-enable by inference. |
| `P5-loss` | `can_bus_recovery`, `sdo_reconciliation`, stage 03 refresh tests and 330–348 / 829–835 | Retain peer service, old results and uncertainty. Require independent bus order and identity on reconnect. Acquire fresh limits for the current route before considering a new request. An unresolved route stays inhibited. |

### Initial step 27 verification

Evidence is under `.build/ac27`. `cmake --build .build/p8b-native --parallel 8`
rebuilt the Release MinGW tree. All 41 named exits and 12 supporting native
and application consumer cases passed, selected by `ctest --test-dir
.build/p8b-native -R PATTERN --no-tests=error --output-on-failure` using the
exact names in `native-inventory.log`. The earlier stage 17 review makes
`s2_pdo_contract` applicable again. Run transcript producer
`bench_route_transcript` and `s2_trial_transcript` in the same selection.
The first supplemental run omitted the producer and lacked its fixture file.
The corrected selection passed all 11 runner, transcript, ledger and
operation checks (`final-runner-inventory.log`, `final-runner-ctest.log`).
Repository registration, generated objects, the 202-entry ledger and the
operation inventory passed. Doxygen 1.13.2 passed with 58 headers, 7,322
members and 228 free functions. The package and native checks used console
Python 3.12.10. The final CTest run passed `documentation_contract`,
`planning_integrity` and all 62 planning validator fixtures. The initial
queue stop omitted the eligible partial step 12. The corrected pointer
names its missing check (`final-planning-ctest.log`).

`python -B test/package_test.py --compiler g++ --work-dir
.build/ac27/package-ninja` stalled at the first compiler ABI probe, command
05, under its 90 s limit. The automatic approval request to retry outside
the sandbox failed before launch. With `STAGE12_MAKE=1`,
`python -B .build/p8b-native/run_console.py test/package_test.py --compiler
g++ --work-dir .build/ac27/package-make` ran the same package harness and all 60
commands passed, including nine expected rejections and the relocated TWAI
and installed core consumers. Caches confirm MinGW Makefiles. Re-exported
the final core, verified its 99 member bytes and Markdown links, and confirmed
that only the changelog and commissioning prose changed since the consumer
run. All 19 retained step 12 consumer and image input hashes still match
(`verification-inputs.log`). The standard Ninja gate remains open. The next eligible action is the
[step 12 package rerun](P8.md#12) in a working Ninja shell, before step 28.

### Independent step 27 review at 29193dfd

Reviewed `2abdeb0e..29193dfd` on 29 December, including the first pass
at `d0c3b8e2`. There were no later commits or visible local edits at intake.
Git still could not enumerate the pre-existing candidate directory above.
Solo review used the available model without overrides. AgentCore owns
commits, synchronization and queue advancement. No live access or new
physical result. Remote CI is deferred and unverified. Keep all exact-commit
merge and release gates.

The [P1 handoff](P1.md#26-december-host-acceptance) and steps [01](#01),
[03](#03) and [04](#04) still apply. Rechecked the named host paths,
including the busy stop, retained interruption, two-slot confirmation,
clear prefixes, stale refresh and continued peer service. The original
EN86, ZH86 and V1.1 EDS hashes and cited conflicts still match. No new
device constant, grant or range. MotorControl-RS `ea893bb` and FieldCore-node
`6d43b90b` had unrelated edits. The communication and persistence functions
above and their `examples/probe_cli` callers still require exact confirmation
candidates and a separate restart witness for retention. FieldCore's
`applyRuntimeConfig` and `takeMotorResult` still reject retries and hold
the result for collection. Kept those boundaries without changing siblings.

- **S19 and S22.** The installed caller is `record_consumer`. At the fixed
  20 s deadline, a 12 s run leaves 8 s. The command, two seven-field cycles
  and 4.5 s spacing fit by 20 µs at 116666 µs response timeout and overrun
  by 10 µs at 116667 µs. The second preparation refused without changing
  the context. The console refused exact cutoff equality without TX, then
  accepted one additional microsecond and sent one quick stop. These are
  synthetic boundaries. The [019 and 025 decisions](P2.md#separate-8-december-decisions)
  and 022 uncertainty stand.
- **S27.** The first pass allowed omission of the specimen after a node
  change. The checkpoint closes that path for both commands, with caps on
  and off. The fake board proves refusal before opening and no ledger
  change. Loss after handoff leaves one charge. The label cannot establish
  physical identity or recover historical unlabelled counts.
- **Persistence replay.** Changing the command bytes in copies of 115
  and 489 left the old verdict complete. Repeating `2200` instead of
  `2201` in 489 also passed. A missing raw value or wrong node left the
  metadata marked complete, and a damaged count raised `ValueError`.
  [Replay](../../scripts/s2_evidence.py) now checks the selected node's
  command and terminal against the summary. A prepared restore needs
  the guard and all five groups in order, with each printed value matching
  its pre-write upload. The [runner](../../scripts/s2_bench.py) reuses the
  decoder. The fake keeps raw evidence and one charge on failure. No new
  firmware storage, retry or dependency. The
  [field comparison](P3.md#field-comparison) and [restoration checks](P3.md#final-evidence-and-external-gates)
  stand. A complete print gives no assurance of full factory coverage.

### Step 27 review checks

Evidence in `.build/ac27/audit` uses console Python 3.12.10. Fixture
directories inherited the workspace ACL using the existing local
`.build/ac13/review/python-local` helper and a dedicated temporary root.
The default private temporary directory denied its own write probe.

- `cmake --build .build/p8b-native --parallel 8` and registration via
  `ctest --test-dir .build/p8b-native --show-only=json-v1` and
  `python scripts/check_repository.py --ctest-json .build/ac27/audit/registration.json --build-dir .build/p8b-native`
  passed. For both selections use `ctest --test-dir .build/p8b-native -R PATTERN -N`
  then replace `-N` with `--no-tests=error --output-on-failure`. The anchored
  name lists are in `native-final-inventory.log` and `integrated-inventory.log`.
  All 71 native cases passed, including all 41 distinct names extracted
  from the four exits. The supplemental selection initially omitted
  `position_change_transcript`, leaving no input file for `s2_changes_transcript`.
  The pair passed together. All 24 supplemental cases passed, including
  108 runner and 176 evidence tests. See `integrated-ctest.log` for the
  combined run and `restore-red.log` for the original backup failures.
- `documentation_contract`, `python scripts/check_promptset.py` and
  `git diff --check` passed. `python scripts/check_promptset_test.py` passed
  all 62 fixtures in 254 s with other checks running at startup.
  `ctest --test-dir .build/p8b-native -R '^planning_validator_contract$' --no-tests=error --output-on-failure`
  passed separately in 228.12 s under its unchanged 240 s timeout
  (`planning-ctest.log`).
- `python scripts/generate_lichuan_objects.py --check`,
  `python scripts/check_lichuan_ledger.py` and
  `python scripts/check_lichuan_operations.py` passed with 202 entries,
  53 manual items and 282 overloads. `doxygen Doxyfile` and
  `scripts.verify.check_documentation` passed with the same inventory as
  above. `python scripts/hil.py --plan` matched all 12 drive groups.
- `recheck.log`, `retained.log` and `verification.log` cover source hashes,
  the 34 ladder requests and 21 follow-ups, the two separate velocity
  records, 190 communication entries, 44 readiness reads, five original
  saves, one restore and three refusals. The earlier review probe used
  the archive name as the member directory. Checking the nested member
  paths against the packed manifest resolved that lookup failure.
- The standard package run in `.build/ac27/review/package-ninja` timed
  out in command 05. Ninja 1.12.1 and 1.13.1 each stalled on a single
  echo rule. Automatic approval rejected the retry outside the sandbox
  before launch. With `STAGE12_MAKE=1`, `python -B .build/p8b-native/run_console.py test/package_test.py --compiler g++ --work-dir .build/ac27/audit/package-make`
  passed all 60 commands including nine expected failures. Caches confirm
  MinGW Makefiles. The updated record test passed from source, relocated
  and without catalogue. All 14 installed examples and the two-axis TWAI
  consumer passed. The 19 prior step 12 inputs match. Re-exported the 99
  core files with `python scripts/export_package.py .build/ac27/audit/final-core.zip`
  and checked bytes and links. Only the changelog and commissioning prose
  differed from the consumer run. Keep the standard Ninja check under the
  [partial step 12](P8.md#12) before 28. No physical case advanced.

## 28

Reviewed `607c48e8475d7324f80f7ea03e72fb3f83d5eaba..10546353498b526c2ba916670c94fa75a76da06a`
and the working diff on `main`. The local `origin/main` reference is at
`607c48e8`. At intake Git listed no staged, later tracked or accessible
untracked changes. A pre-existing candidate directory was inaccessible to the
sandbox. A status check with normal local access listed only the task edits.
The source and fixture review was solo. The independent review below
covers both checkpoints. AgentCore owns Git writes and synchronization.

### Source and captured evidence

- **P4.** [P7 assigns 89 reads at 17 indexes](P4.md#source-checks-and-p7-allocation)
  and zero manual keys. `1005:00` and the four communication and four mapping
  records in each direction remain covered. The scope of the 73 general writes
  stays closed. Confirmed the EN86 and ZH86 hash matches and the PDO mapping
  tables on PDF pp. 15–16. The manuals supply no applicable buffer withdrawal
  contract. Both the strict receiver and [CiA 301 v4.2.0 §7.5.2.35](P4.md#identifier-change-and-failure-handling)
  require the first invalid word to keep the valid ID. The strict refusal is
  host evidence. An equivalent refusal by a CL86-C has yet to be captured.
- **P6.** [P7 assigns 73 entries at 51 indexes and 22 manual keys](P6.md#p7-reconciliation).
  Retain 69 typed reads, four reserved exclusions, ten setting fields and seven
  conditional workflows. Rechecked EN86 p. 18, ZH86 p. 19 and EDS V1.1 at
  `2400:0E` (Y2, Y1 and Obj.Do1), and OP86 pp. 6–7 (57C headings,
  `PA_01E` against `PA_02E` and the paired bits 16–18). EN86 pp. 3 and 19
  leave the 8 A/8400 mA conflict unresolved. These facts gate the existing
  output and tuning paths. No device-facing address, unit or condition was added.
- **P8.** All 19 hashes in `.build/p8b-native/audit12/verified-inputs.json`
  match. The [stage 12 repairs](P8.md#independent-review-and-repairs) still
  apply to the exported example and installed tests. `Application::beforeDownload`
  and `Application::promote` check the binding and transfer separately.
  Promotion repeats the example's session preflight, board and fault checks
  for ordinary downloads before each SDK attempt. Once the SDK may
  have transmitted, retain possible effect independently of acknowledgement.

The local comparison in `.build/ac28/replay.py` and `replay.log` read the
tracked captures offline. The December captures used an OPTAK ESP32-S2 with
a TJA1051 at 1 Mbit/s and CL86-C nodes 1 and 2, model 0400, firmware 0200,
hardware/software 0C/20. For P4, 938, 975, 1063, 1094 and 1114 each yielded
190 successful uploads. Per node, index, subindex, width and raw value matched
across the captures. The restored RPDO4 count and entry were zero and type
255. In 1115–1116 both axes read `6041=8050`, `2100=0011`, zero velocity
and clear `603F`. In 956 the second RPDO2 marker was visible by SDO before
SYNC. In 1074 and 1101 ten empty local 080 handoffs preceded `501 0600`,
with subsequent 181 and `581 4B41600031800000` copies. This supports a
released-axis observation and leaves Q27 cycle attribution and Q28 remote
buffer behavior open. Trial 161307 retained two separate `OBSERVED`
group-stop members. The camera comparison dates the starts. For P6, the
two 16 December groups each paired 150 raw
requests and replies. The 69 keys matched on width and value and the reserved
addresses were absent. The 2 December B1 and final sequences matched all 38
uploads per node. These are measurements on the reported specimens only.

MotorControl-RS `e3cb2f988aba1c0e1b2cf41949a383e815f3da5b` was clean.
The position preparation and generation/reference seam is unchanged since
prompt 12. CAN retains the independent reference after reacquisition.
`examples/probe_cli/GroupApp.h` `startGroupStop` and `serviceGroupStop`
keep per-member admission, completion and uncertainty. CAN uses that
distinction with its own transport timing. In
`src/profiles/ess_rs/DriverSettings.cpp`, `prepareInputFunction` and
`validatePriorSettingsAndStandstill` check assignments and fresh stationary
evidence. CAN applies those checks to the separately reviewed CL86-C layout.
FieldCore-node `f71094071a7ac97b8c7f8304f1703970a2bc0295` has unrelated
CO₂, settings-transfer and test edits. Its
`src/devices/rs485_motor/Rs485MotorModule.cpp` `startMotor` and
`takeMotorResult` still reserve unread results and copy before release.
The CAN example keeps that ownership separately for motion and stop.

### Corrections and regression coverage

- The resumed checkpoint tests an interrupted `255 → 1 → 255`
  transmission-type experiment. The fake applies the restoration word and
  drops its reply. The terminal retains the old word, possible effect and
  timeout, withholds map confirmation and leaves the route unresolved.
  Releasing the record and trying again sends no frame. The uninterrupted
  control readback is still available.
- The replay decoder now uses a preceding, complete and correlated TPDO
  readback and its actual COB-ID, including custom IDs. The checkpoint decoded
  delayed bytes against a changed layout on the same ID. The repair withholds
  such decodes and drops cached maps after possible unseen boot-up in a
  truncated or lossy watch. It rejects duplicate headers, inconsistent
  terminals and wrong payload widths. The synthetic and retained November
  tests exercise extended/RTR separation, map retirement, collision,
  boot-up, readback loss, old IDs and a healthy peer. The decoded values
  interpret the recorded bytes. The [owner's sample evidence](P7_services.md#shared-services)
  remains a separate requirement.
- The console regression explicitly attempted filter and tuning writes
  alongside `io do` and `io 60fe`. Each refusal left the wire count
  unchanged. The local verifier exposed a stale synthetic repository fixture
  missing the already-required `scripts/hil.py`. Added the file to the
  fixture, with the production checker, workflow and timeouts intact.

### Trial handoff to 29

The command names below identify tested entry points and future attended
prerequisites. Synthetic fixture records, limit windows, pin values and
switch edges carry no device authority. Pass a new run directory and retain
the first failed or uncertain terminal before settling any follow-up.

| Trial | Rehearsed entry points and acceptance checks | Physical prerequisites, observations and cleanup |
| --- | --- | --- |
| `P4-maps` | `K1`/`K2` and `R<node>,r\|t,<0..3>` cover direction and slot readback. `pdo_configuration`, `communication` and `probe_commissioning_app` cover typed TPDO1 map/timer/type and all four RPDO slots, 254/255, the local/peer collision lists and strict receiver. `rpdo configure` uses type 255 and a controlword-only layout. Stale baseline, unsupported layout and collision give zero downloads. Abort/loss keeps old and requested IDs reserved. `device_evidence --fake-only` exercises `pdoMapFromReadback`, `configurePdo` and `qualifyPdo` across a delayed same-ID copy. | Keep an isolated, released fixture and fresh per-node identifier list and full readback before an edit. Observe `E<node>,0\|100`, `J<node>,1\|255` or the reviewed RPDO route only under its existing grant and scope. Check transmitted IDs and lengths, both timer units and real receiver expiration separately. Disarm, compare standstill and release, and explicitly reconcile before repeating any incomplete restore. Restore all changed communication and mapping words and compare widths and bytes. Preserve uncertain effects and use no save. |
| `P4-sync` | `rpdo target-map`, the [released Shutdown route](../sync.md#ten-millisecond-shutdown-check) and `rpdo send 4 001F` cover target markers, standalone `0006` and refusal of a start edge. `lostMemberKeepsSyncClosed` injects one missing confirmation after possible peer delivery. No pulse follows, including through local recovery and an acknowledged SDO stop request. | Capture 080, 501, 181 and both SDO directions with an independent wire clock on a released axis with no start edge. Keep Q27 open until sample identity is established. Keep common starts and cyclic moving updates excluded while Q28 hold, replacement and withdrawal lack independent confirmation on both specimens. Keep both shafts independently observed if a later qualified common trigger becomes possible. Disarm, confirm release and standstill, and restore the map. A local disarm leaves the remote buffer unresolved. |
| `P4-group-stop` | `stop all fast` and `GroupStop::member/result` exercise per-axis admitted, refused, lost, faulted and observed outcomes through occupied channels and ordinary and urgent result pressure. | Require distinct axes, independent cutoff, two shaft witnesses and simultaneous wire timing. Retain the lost member's uncertainty, including after confirmed peer settlement. Verify both releases, standstill and faults separately. M16 shared quick stop stays excluded. |
| `P6-inputs` | O1/3 use `limits-snapshot` and checked monitor/assignment reads on both bindings. O2 uses `ProbeSettings::requestIo` and `prepareIoSettings` on fakes in DI1, DI2, DI0 order. Each candidate preserves every assignment and all other bits. The stock `input-trial` covers DI3–6. Interruption after restore ACK and before publication retains the ACK while inhibiting reuse. O4's switch preconditions are exercised through the limit and home refusals. | Require both cold baselines, actual DICOM, wiring and switch types. A live O2 path still needs reviewed single-owner one-use grants on an isolated stationary node with open terminals, cutoff and power cycling available. Compare `2101`, raw `60FD`, `2100`, `6041`, `603F` and EMCY per bit, then fresh full restoration before the next bit. Measure connected, broken-wire and functions 5/6 response separately. |
| `P6-home` | S2 `home` refuses first attempts for 17, 18, 24 and 29. `homing`, `homing_owner` and `homing_action` check the qualified fake path including all five setup writes, interrupted triggers, correlated HALT and reference retirement. | Start with the [method-specific observation blockers](P6.md#first-observation-blockers). 17/18 need separate witnessed limit reversals, 24 needs a bounded origin window and 29 must witness active origin before leaving it. A first mode-6 enable and observation path with independent travel, time and cutoff is still required. Q14 requires witnessed coordinate preservation through setup including `607C`. Q11 requires released mode-6 exit and an independently rechecked reference in position mode. On interruption retain stop and motion results and invalidate the reference. |
| `P6-limits` | S2 `move`/`velocity --travel-case` rehearses B4's inside, outside, inward, outward-velocity and crossing cases. `motion_limits`, `settings_owner`, `homing_owner` and `probe_settings_app` exercise each sign, held-limit refusal and both home/arm orders. The inclusive selector boundary accepts a qualified ACTUAL witness at write start and yields UNKNOWN for a later witness. Refusal leaves sends unchanged and the selector write preserves `607D`. | Establish actual travel direction against `2200` and independent hard bounds, position and cutoff before any first retreat. B4 is a host travel relation. Enforcement requires a separate Q05 coordinate/offset and reversible-window decision. Measure held limits, assertion, release and recovery for both signs and motion types. Compare selector and bounds after explicit restore and leave uncertain axes inhibited. |
| `P6-outputs` | `io read outputs\|filters\|command`, `control read` and `tuning GROUP read` expose the typed observations. The output command/mask, filter and tuning write refusals leave CAN idle. The loop-selector writer covers `2500` only and confirms unchanged `2501`. | Establish one firmware map before connecting isolated loads. Measure actual levels against DOCOM, clarify functions 2/3 and command/mask order, and acquire independent filter response and motor limits. Preserve the two conflicting layouts and the current discrepancy until resolved. Any authorized loop experiment needs separate activation and full restoration observations. |
| `P8-consumer` | The isolated `owner_preview` explicitly runs two uploads on a synthetic server and observes passive EMCY traffic. The minimal SDK fake tests passive and opt-in startup. The two-axis consumer takes explicit `start-exclusive` and `mode AXIS`. Both slots exercise separate mode 1 position/release and mode 3 finite velocity admission, guard checks and independent stop outcomes against relocated exports. | Require independently identified bindings even with equal tuples, an approved consumer board, current reads and interlock, independently qualified ranges, cutoff and two shaft witnesses. Use separate mode-1 and mode-3 cases with fresh evidence after each explicit transition. Check releases, speed, faults, position and settings independently. The [compiled consumer](../../examples/two_axis_idf/README.md) is distinct from the retained S2 test board. |
| `P8-interruption` | `two_axis_guard`, `two_axis_recovery`, installed TWAI and `sdo_reconciliation` exercise crossed bindings and transfer identity, fault/zero-code pair at handoff and deferral, proved unsent versus possible TX, stale reply and PDO rejection, unread-result pressure and preserved peer service. The [pause fixture](../bench/20261115-p48/host_pause_test.py) covers retained interruption and bounded cleanup. | Record independent route and specimen identity, wire ordering, peer service and physical effects. Distinguish dropped and possibly accepted work. Resolve/reopen explicitly under the verified exclusive and ordered server premises. Verify release, zero speed and settings, reacquire current inspection and reference, then permit a new request only under fresh approval. Keep the interrupted results and route inhibition where evidence is incomplete. |

### Compile-only consumer evidence

`python scripts/check_bus_firmware.py --target idf --temporary-root C:/esp/build --build-dir .build/firmware-bus-idf`
passed all 14 steps with ESP-IDF 5.5.5 at
`b774170ff46c393eeb5e495ea37936038d3f4f4f`, the SDK console Python
and 33 matching reviewed SDK hashes. The retained summary and images are in
`.build/firmware-bus-idf/20261229T143904235903Z-69652-5523w3_k/`.
The 529-entry original bus example, passive minimal, opt-in minimal and
531-entry two-axis image link against relocated 0.1.0 core and bus exports.
The opt-in build resolves node 1, GPIO 5/6 and 500 kbit/s as compile-fixture
inputs. Both capacity extremes and incompatible layout/core rejections
passed. The two-axis static app-main known chain is 5,328 B and the largest
known chain is 6,560 B against an 8,192 B analysis limit and a 16 KiB task
stack. The driver and application occupy 1,248 B and 148,240 B in internal
DRAM. Verify loaded stack/heap minima, queue saturation and service gaps
on the selected fixture. Static call chains are lower bounds.

| Build directory | Application binary SHA-256 |
| --- | --- |
| `idf` | `d673c5d4bb4496a30b878eac0f7eda31f05319a72f7e223a1a1d23397eb4cbbb` |
| `minimal_idf_passive` | `552f16bf530b6c69b2b3c7b6182816fb751123dbc363e2ef846c935c45846f9b` |
| `minimal_idf` | `f20d8fcf6347930e1b1fb2d57737f788a534f61f542878fbe5590fd6bb666925` |
| `two_axis_idf` | `8b9f8b17629e313a0a6df9fd8b952487df4d96413a8034fd8440fb615cf18c7b` |

`python scripts/check_bus_firmware.py --target arduino --temporary-root C:/pio/t --build-dir .build/firmware-bus-arduino`
also passed. The seven steps checked 108 compile entries and both expected
rejections against cached PlatformIO 6.1.19 and Arduino 3.3.11.
`.build/firmware-bus-arduino/20261229T144958290755Z-26776-032h01fp/firmware.bin`
has SHA-256 `2b2a416b40607ca05cda1cbab7fad00a811d8410a8464c50db81e0f04974c7cd`.

The [step 16 shared S2 and S3 stack builds](#16) remain applicable to their
unchanged inputs. Re-ran `python -B .build/ac16/review/verify_images.py`
against 247 current source hashes, both compiled images, SDK and compiler
hashes, compilation databases and storage layouts. See
`.build/ac28/retained-stack.log`. These are separate from the installed
two-axis build above.

### Local verification

The first full run reproduced four `repository_contract` assertions for
the missing synthetic `hil.py` file. The focused run after the fixture fix
timed out in that test while other compiles and tests were active. The
serial full run passed the repository fixture in 22.62 s with the same
90 s limit. The earlier attempts are retained as `.build/ac28-full.log`
and `.build/ac28-focused.log`.

The exact-test inventory and serial selection are in
`.build/ac28/final-inventory.log` and `.build/ac28/final-focused.log`.
All 43 passed. They include the ten P4, fourteen P6 and seven named P8
cases, the P6 ledger and operation checks and the public device evidence
example. The selection used `ctest --test-dir BUILD -N -R PATTERN` and
`ctest --test-dir BUILD -R PATTERN --no-tests=error --output-on-failure -j 1`.
The host pause fixture passed 10 cases normally and 10 with `python -O`,
as required by that fixture, using console Python in both runs.

With `CTEST_PARALLEL_LEVEL=1`,
`python -B scripts/verify.py --mode full --compiler gcc --jobs 8 --build-dir .build/driver-candidate`
passed all 214 CTest cases and the standard Ninja package run. The latter
passed all 60 command checks, including relocated core, bus and TWAI
consumers, the two-axis exercise and expected rejections. Windows GCC
15.1.0, console Python 3.12.10 and Doxygen 1.13.2 were used. The Doxygen
inventory passed for 58 headers, 7,322 members and 228 free functions.
The verifier retained the generated files, operations and registration
checks in `.build/driver-candidate/20261229T144421453777Z-69812-1cfe902y/`.
Re-exported 99 core and 55 bus members after the final changelog edit
and rechecked their archive links. Only the core changelog differed from
the verified archives.

`python -B scripts/check_promptset.py`, all 62
`python -B scripts/check_promptset_test.py` fixtures, `git diff --check`
and the whitespace check from `607c48e8` passed. The offline
`python -B scripts/hil.py --plan` lists all nine trial groups above.
[Step 29](../prompts/driver/29_campaign_host.md) is next in the host queue.

No live controller, instrument or port was used. The existing bench image
and achieved specimen results retain their original scope. P8 excludes
homing, drive limit enforcement, motion mode changes, fault clear, NMT,
persistence, RPDO/SYNC motion and a shared stop in the installed image.
Remote CI is deferred and unverified. Keep candidate review and freeze
under 18–19, physical qualification under 30 and exact-commit merge and
release verification with the lead.

### Independent review at 78968efc

Reviewed `607c48e8475d7324f80f7ea03e72fb3f83d5eaba` through
`78968efcd432ff4b0af0afc4a3a277ba5dfee2a3` on `main` and tested the
working repairs below. The checkpoint included the decoder, lost restore
reply, console refusals and repository fixture. There were no intervening
tracked edits. The review used the existing fakes and captured bytes only.

**PDO records.** Two new regression tests reproduced 20 failures at the
checkpoint. A fake `W2,0,5,0,100` could report a different original word
or an uncertain transfer and still reach release and the next NMT command.
A watch could decode through mismatched operations, a boot or reset inside
a readback, or inconsistent frame counts. See `.build/ac28/review/before.log`.
Compared `RawEvidence.cpp`, `main.cpp::resultLine` and `PdoWatch.h` with
the runner and decoder. They now correlate admission, node epoch, operation,
ordered owner requests, fields, directions, sizes, times and terminal
evidence. The write requires the exact original word, an acknowledged
download and the requested readback. A contradictory result holds the
record and stops the plan. A local reprint uses the original admission.
A broken watch discards its map evidence. Raw bytes remain available.

The ten focused tests passed, including all eight direction/slot
combinations and the held dump. Replaying all complete successful raw PDO
records in the retained S2 sessions accepted 26 reads and 13 writes.
See `.build/ac28/review/focused.log` and `raw.log`. Offline interpretation
does not qualify a live sample or authorize a write.

**Source and trial review.** Rechecked all 89 P4 and 73 P6 entry fields
against their original EDS sections, the four reserved exclusions and the
22 P6 manual keys. Reviewed the EN86, ZH86 and OP86 pages cited above.
The 8 A figure and the mA unit come from EN86 pp. 3 and 19. The raw
8400 comes from the specimen read of `2502`. The output layout and
current conflicts remain open. The repeated byte comparisons in
`.build/ac28/review/sources.log`, `replay.log` and `retained-stack.log`
support the inventories and image limits above. The strict receiver, lost
SYNC member, per-member stop and interrupted restore checks preserve
Q27/Q28 and M16. Reviewed O1–O4, B4, the four first-home refusals,
selector orders and no-send cases against [09](P6.md#09). Q11 and Q14
still require the separate physical evidence there.

All 19 [step 12](P8.md#12) inputs matched. For the step 19 guide, retain
the [two-axis usage and exclusions](../../examples/two_axis_idf/README.md).
The example repeats its own session and fault checks at promotion. The
adapter alone cannot provide that application guard. Both slots need
separate evidence for each mode and independent identification on reuse.
Rechecked the five image hashes above, all 33 SDK hashes, compile databases,
internal RAM placement and stack analysis from 51 file pairs. All 55 bus
members and all core members except `CHANGELOG.md` match new exports.
See `.build/ac28/review/firmware.log`. No firmware inputs changed.

MotorControl-RS remained at `e3cb2f988aba1c0e1b2cf41949a383e815f3da5b`
with local campaign, test and report changes. Rechecked the settings and
group-stop functions above. In `examples/probe_cli/SimpleMotionApp.h`,
the caller supplies the current generation to `src/Axis.cpp`
`preparePosition`. Keep that check and require independent CAN reference
evidence. FieldCore-node advanced to
`3d37dbb01b128ad613ceaf7d86de0aab0bbb8ad8` with local test and image
check changes. Rechecked `src/devices/rs485_motor/Rs485MotorModule.cpp`.
Keep `startMotor`'s unread-result refusal and `takeMotorResult`'s
copy before release. Both sibling reviews were read-only.

### Resumed independent review at d6cf89f6

Reviewed `607c48e8475d7324f80f7ea03e72fb3f83d5eaba` through
`d6cf89f65b778769c2a47e1f5162bffcd40e660f` on `main` and the working
repairs below. The checkout was clean at intake, three commits ahead of
the local `origin/main`. AgentCore owns synchronization. Local evidence
for this review is in `.build/ac28/audit-d6/`.

**PDO restoration and watch interruption.** At the checkpoint a fake
timer change could proceed despite contradictory acknowledgements,
admission or map data. A configuration restore could accept a crossed
upload or a visible boot. A compact watch spanning a command lost its
time origin. Missing watch starts and dropped diagnostic tails could
leave earlier readbacks usable. See the 16 failing cases in
`reproduced.log` and three further crossed request cases in
`requests-before.log`.

Checked the prints in `examples/s2_bench/main/main.cpp`, the raw and
configuration producers and the public TPDO1 workflow. The S2 runner
checks the selected node, operation and request sequence, success flags
and exact copied SDO requests on `R`, `W`, `E` and `J`. The two typed
changes require the nine original fields, the single requested download
and all nine final fields. The runner retains the original admission for
the local dump. An observed boot of the selected node stops the plan,
including during a compact watch. A peer boot alone allows continuation.
After a missing watch start the analyzer withholds map interpretation.
Both typed changes used to accept a missing tail copy. The header now
sets a lower bound because more copies can arrive while `dumpPdo`
prints and `END PDO` carries no final count. See `tail-before.log` and
`tail-after.log`. For raw records `END raw` supplies the final count.

The stricter replay in `replay-pdo-final.log` accepts 26 raw reads, 12 raw
writes, 14 transmission-type changes and two timer changes. This revises
the earlier 13-write count. In `20261106T1303Z-pdo-node2-timing`,
operation 24 (`W2,0,5,0,10`) retained the ACK and matching readback.
The header had no lost tail, but `END raw` reported 16 tail copies and
`tailLost=1`. The record is incomplete. Keep the write evidence and
stop dependent work without replaying it.

**Unchanged inputs.** `sources.log` and `replay.log` recheck the original
manuals and EDS, the P7 counts and exclusions above, five 190-upload
inventories, both 150-transfer input groups, B1 and final uploads,
released-axis records and all 19 step 12 inputs. The paired log for
161307 reports two observed stop members for operation 3. Rechecked
the strict receiver, inhibited SYNC after local recovery, pressure and
per-axis results, interrupted restore, O1–O4, B4, both selector orders,
the four first-home refusals and the output, filter and tuning refusals.
The installed example repeats its binding, session and interlock checks
at promotion and retains independent outcomes for both slots.
`stack.log` and `images.log` verify the pinned build inputs, five image
hashes above, passive and opt-in configurations, RAM placement and stack
analysis. The 55 bus files and 98 of 99 core files match the retained
exports. Only the changelog changed. No linked firmware input changed.

MotorControl-RS `5957f5d0cde1447ba99cf4003910b3473f0eafdf` had local
bench and test edits at recheck. The reviewed functions were unchanged.
Retain per-axis uncertainty from `examples/probe_cli/GroupApp.h`
`startGroupStop` and `serviceGroupStop`, and the assignment and standstill
checks in `src/profiles/ess_rs/DriverSettings.cpp` `prepareInputFunction`
and `validatePriorSettingsAndStandstill`. As in the call from
`examples/probe_cli/SimpleMotionApp.h` to `src/Axis.cpp` `preparePosition`,
require the current generation. CAN also requires its own reference
evidence. FieldCore-node advanced from `d7f596ca` to
`a8c804842b20f37e7715cea984015d8871c8975b` with unrelated local settings,
test and guide changes. Keep the unread-result refusal in `startMotor` and copy before
release in `takeMotorResult` from
`src/devices/rs485_motor/Rs485MotorModule.cpp`. Both reviews were read-only.

**Local verification.** The previous interrupted verifier has no final
verdict. The fresh `.build/driver-candidate/d6/` build passed registration.
Its suite reached 600 s with `lichuan_operations_contract` outstanding.
`repository_contract`, `planning_validator_contract` and `bench_probe_cli`
had reached their individual limits under sustained CPU load. See
`d6.log` and the retained CTest logs. The repository checker repeatedly
resolved each Python test command for every script and checked required
files individually. It now groups commands by resolved path and reads
each required directory once per scan, with direct checks on misses.
The read-only prompt fixtures reuse the directory list and parsing for
identical Markdown text. They recheck changed text and each link target.
The new regressions cover duplicate aliases, a directory in place of a
file and changed Markdown. Test limits and workflow triggers are unchanged.

The serial selection passed all 43 cases with the inventory and options
above (`named-inventory.log` and `named.log`). With serial imports blocked,
`bench_probe_cli` passed separately in 19.79 s against its 30 s limit (`cli.log`).
The pause fixture again passed 10 cases normally and 10 under `-O`
(`pause.log` and `pause-opt.log`). The offline `scripts/hil.py --plan`
lists the nine handoff groups in `plan.log`.

With `CTEST_PARALLEL_LEVEL=3`, ran
`python -B scripts/verify.py --mode full --compiler gcc --jobs 8 --build-dir .build/driver-candidate/fixed`.
All 214 CTest cases passed in 194 s, including the final missing-tail
regressions. The run covered 80 PDO tests and 63 prompt validator cases.
The repository, prompt validator and CLI tests took 41.52, 119.23 and
16.01 s. The separate `python -B scripts/check_promptset_test.py` run
passed all 63 cases (`planning-final.log`). The generated objects were
current and the operation check reconciled 202 EDS entries, 53 manual
obligations and 282 public overloads (`gen.log` and `ops.log`).
See `.build/driver-candidate/fixed/20261229T200413420318Z-55504-3ji_hdpn/`.
In `package/logs/43.log` the fault followed by a zero-code EMCY still
blocked handoff and deferred submission. Each guard case on each axis
recorded zero downloads. The deferred pair retained proof of no send.

The full verifier passed all 19 steps. All 60 package commands met
expectations, including nine rejection cases, relocated C++11 core and
bus consumers, owner preview and the isolated two-axis application.
Doxygen 1.13.2 passed with 58 headers, 7,322 members and 228 free
functions. The final promptset and whitespace checks cover the report
and progress edits.

Step 29 is next for offline rehearsal. Keep all physical prerequisites
and exclusions in the trial table, including Q27/Q28, M16 and Q11/Q14.
No live preflight, port or hardware was used. Keep the integrated review
and final candidate with 18–19 and attended measurements with 30.
Remote CI remains deferred and unverified. The lead still needs the
required exact-commit checks for merge and release.

## 29

### Campaign runner and evidence boundary

Inspected the full change from `a3146db1` through `52c1ada9` and the
interrupted checkpoint `c4efcc61e86ddc3ca832f2dd249839d71552b687`
on main. No intervening commit or staged edit. The initial sandbox
could not enumerate a leftover candidate directory. The unrestricted
read-only status check found no additional work. AgentCore owns Git
writes and synchronization. The run IDs below describe this working
tree, before the runner's review and final commit.

Rechecked [17](#17), [27](#27) and [28](#28), including the repaired
velocity budget, persistence specimen and backup gates, old-ID invalidation,
interrupted PDO restoration, missing watch tails and the two installed
bindings. No core, vendor snapshot, ledger, allocation or API change.
The [procedure table](../prompts/driver/README.md#package-sources) and
[manifest](../prompts/driver/SEQUENCE.json) keep the original P keys and
case exits. Earlier measurements remain scoped to those fixtures.

The resumed review found that a console commissioning command needed
an attached stationary axis and a free record arena. The station uses TX,
releases the dump and selects the node. It keeps the original node-setting
result through the first confirmation and the RPDO result through the
corresponding submission. Each consumed result is released separately.
It disarms before rebinding and keeps the S28 baseline. The stored return
word cannot identify the active route. The second address save is charged
to the same specimen on the confirmed spare binding before a separate
cold check. Both raw 2300 uploads bracket the single download. No other
action admits this upload. The stock console lacks external prerequisites
for an arbitrary driver settings write. The ramp experiment now requires
a previously evidenced cold baseline, explicit restart approval and
comparison of all three motion parameters after restart. A mismatch
inhibits the run. The idle release uses the stationary mode 3 halt result,
with a separate approval and no enable to obtain an idle row.

The paired session copies both move and both stop terminals and releases
all four handles before the S2 dump. The owner refuses a dump with a
held result. The tap remains independent of the UART. The step evidence
retains each interrupted parent's uncertainty even after stop verification.
Every step checks cleanup to its declared state. Every procedure also
checks the full return target. Replay verifies original station inputs,
session expiry at acquisition, distinct nonces and native artifact digests.
Retained prerequisites bind the complete fixture and observation fields.

The S2 experiments use the ordinary owner and typed settings path.
Cancellation withdraws the queued 000F and a second check blocks it at
handoff. The parent stays cancelled and uncertain. Only a separate exact
stationary 8033/0001 cycle allows the one guard release. O2 preserves the
other bits and every assignment, refuses unknown functions and verifies
return. The ordinary DI3–6 guard is unchanged. See [P1](P1.md) and
[P6](P6.md#attended-checks-and-p8-exclusions).

### Source and owner checks

The private build records `drive-r6.log` and `sources-r6.log` in
`.build/ac29` rechecked the original EN86, ZH86, OP86 and EDS hashes.
Compared EDS sections against the ledger including 2100, 2201/2203,
2300–2302, 2400, 6040/6041, 6060/6061, 607A, 6081/6083/6084 and 60FF.
EN86 and ZH86 PDF pp. 11–13 and 16–19 support the object names,
6/7/15 examples, position targets and ramp units. Preserve the different
velocity orders and signedness, the Chinese halt example, Y1/Y2 conflict
and OP86 pp. 6–7 filter uncertainty. An observation after word seven,
the polarity response and a physical command scale cannot be inferred
from these pages. They remain measurements. No new firmware behavior
was established. Keep S57, S58, Q05, Q11, Q14, Q18, Q20 and Q27/Q28 open.

[P4](P4.md) and the [clocked record](../bench/20261217-clocked/README.md)
identify the specific type-255 TPDO1 with three entries, inhibit 100,
event timer zero, and initially empty RPDO4. The 100 ms timer experiment
and changed-ID 0006 each need their own operational interval, transition
heartbeats and independent evidence. The clocked experiment checks the
ten SYNCs, Shutdown, 8031 and unchanged position against both the mapped
181 payload and a later status read. The cold return must recover the
empty map. These observations cannot establish internal latching or a
common start. The installed mode check uses both 6041 and 6061 from
`LichuanAxisProfile` and the STATUS block in `Reads.cpp`.

Read-only comparison on 30 December, both worktrees clean at inspection.

| Source | Decision |
| --- | --- |
| MotorControl-RS `52bc1eb0027a64c0517e6d3007484fd258f6b8eb` | `scripts/bench_session.py:run_recorded` unchanged since prompt 29 at `cf5cdb00`. Reserve evidence exclusively before access. Preserve the primary error separately from restoration. No serial recovery policy or register numbers transfer. |
| FieldCore-node `7b8ac4a0d6e2a76302b3b7bc4df66dcb53275c2e` | `src/devices/rs485_motor/Rs485MotorModule.cpp` unchanged since prompt 29 at `eafef97a`. Keep the refusal over an unread result in `startMotor` and copy before release as in `takeMotorResult` for both axes. No integration change. |

### Offline transcript and trial coverage

The [runner guide](../runners.md#driver-campaign) specifies the one attended
form, pinned handoff, connections, file interface, units and return codes.
The following are the console Python 3.12.10 offline commands. R12
evidence under `.build/ac29` supersedes the earlier R7 rehearsal.

```text
python -B scripts/hil.py --plan
python -B scripts/hil.py --preflight
python -B scripts/hil.py --rehearse --out .build/ac29/r12
python -B scripts/hil.py --replay .build/ac29/r12
```

Plan returned 0 for seven cases and 21 groups. Preflight returned the
expected 2 with only 18 and 19 pending. See `r13-plan.json` and
`r13-preflight.json`. Rehearsal and replay both returned 0 with
identical JSON values in `rehearsal-r12.json` and `replay-r12.json`.
Manifest and inventory SHA-256 `49b46c94784cf2692f84fec89c895ae2ccff9485697dd2f20a73f8f08a7e0ba9`.
The synthetic plan in `r12/plan.json` has SHA-256
`db03f56f141e2eef470a0d737404fda808ac7072dbf6e51c0f82d80d5c955a91`.
The 37 simulated procedures and 16 exclusions account for 53 dispositions.
The 169 actions include 63 manual holds, 60 S2 steps, 30 console steps,
11 PDO steps, one paired run and four installed steps. The 5,108 synthetic
frames are deterministic protocol examples. They carry no bench authority.
The motion and per-case caps reject taking every synthetic case as one live
plan. A reviewed subset must fit the existing specimen ledger including
return steps and independently evidenced prerequisites.

Each numbered directory contains before/after requests with fresh nonces,
step and image bindings, independent states, readings and timestamped
frames, the pre-dispatch intent and native result. The summary references
each digest, approval, disposition, report, uncertainty and cleanup.
The station additionally captures adapter bytes. Native S2 replay and
the independent tap must agree on ordered SDO data. Retained and excluded
rows cannot carry new steps. No summary grants qualification.

The ranges below are R12 action numbers. CTest `hil_campaign` exercises
the whole CLI, every fixed refusal, both interruption points of every
action, invalid starting and return states, independent witness disagreement,
changed plan, review, image and instruments, missing approvals, disconnection,
stale holds, conflicting frames, missing replies, corruption and failed cleanup.
The named additional checks exercise the underlying public paths.

| Group and report | Actions and other checks | Acceptance and remaining physical observation |
| --- | --- | --- |
| [P3-route](P3.md) | 001–022, `node_setting`, `probe_commissioning_app`, `discovery` | Two identities, isolated DIP and 125/250 kbit/s comparisons, both confirmation slots, retired binding and restored identity and 95 words. No 50 kbit/s. |
| P3-retention | 023–029, 031–055, `persistence`, `configuration_restore` | Compare backup and cold values, two distinct scale saves and saved address return. A lost ACK spends the attempt. Retain the earlier factory result only. |
| P3-heartbeat | 056, `heartbeat_communication` | At least three timestamps within the approved jitter of 1 s intervals. No change or assumed return to zero. |
| [P1-enable](P1.md) | 058–061, `mode_select`, `enable_action` | Match displayed mode, single target reads, exact controlwords and independent positions through each word. |
| P1-release | 062, 065–068, `release_action`, `bench_route`, `s2_trial_transcript` | Separate unsent 000F and guard terminal from halted idle release. Require release, standstill, zero errors and recorded mode. |
| P1-stop | 030, 057, 063–067, 069–072, `stop_action` | Independent stop precedent and cutoff before motion. Measure distance and time for each stop and torque after the P3 restart and quick stop. |
| [P2-travel](P2.md) | 073–076, `move_absolute`, `move_relative`, `move_angle` | Both signs, final 6064 and independent signed shaft millidegrees within calibrated error. Subdivision alone cannot supply calibration. |
| P2-velocity | 077–079, `velocity_owner`, `record_checks` | Bounded speed, travel, stop and mode return. Forward record, reverse and wider ranges stay closed. |
| P2-change | 080–091, `position_change_transcript`, `move_replacement` | Separate replacement and changed ramp with timed trajectory, parameter readback and verified cold return. No claim for an ignored change. |
| [P5-fault](P5.md) | 092–093, `alarm_clear` | Preserve natural FF05 incident, EMCY, LED, one history acquisition, final errors and stationary witness. Never induce or automatically clear a fault. |
| P5-counter | 094, `counter_clear`, `reference_action` | Nonzero before, zero after, no shaft movement, reference retired. No homing claim. |
| P5-loss | 095–099, `can_bus_recovery`, `sdo_reconciliation` | Peer heartbeat, observed loss, retirement, independent identification and fresh limits. Keep late or indistinguishable replies unresolved. |
| [P4-maps](P4.md) | 100–118, `pdo_configuration`, `s2_pdo_contract` | Both complete communication baselines, timer and receiver observations, old-ID disable before change, restore and re-read. |
| P4-sync | 119–126, `sync_owner`, `sync_watch_contract` | Nine independently measured gaps within tolerance of 10 ms across ten pulses, one 501 Shutdown after disarm, 181 and SDO status. Restore after explicit restart. No common start or implied latching. |
| P4-group-stop | 127–131, `paired_motion`, `group_stop` | Verify both maps again. Compare two member stop requests and independent shaft times with wire skew. No shared stop claim. |
| [P6-inputs](P6.md) | 132–153, `input_settings`, `stop_input`, `bench_route` | Both baselines, isolated DI1/2/0 in order, raw and effective inputs, each return, connected and broken levels. Functions 5/6 need separately established wiring and recovery. |
| P6-home | Four refusals, `homing_owner`, `homing_action` | No prior mode 6 enable, coordinate preservation or return evidence. Keep each [method blocker](P6.md#first-observation-blockers). |
| P6-limits | 154–155, `motion_limits`, `settings_owner` | Record sign, independent bounds and coordinates. Refuse first retreat without its witness and enforcement without a valid home and selector order. |
| P6-outputs | 156–159, `probe_settings_app` | Record isolated output levels against DOCOM, filters and ratings. No conflicting assignment, filter or tuning write. |
| [P8-consumer](P8.md) | 160–164, `common_axis_session`, installed consumer regression | Both settings and labels before exclusive handover, passive S3 and two explicit mode reads. Installed motion remains excluded pending separate qualified cases and board interlock. |
| P8-interruption | 165–169, `twai_adapter`, installed consumer regression | Peer-only service, controlled interruption, retired evidence and fresh two-axis checks. Re-identify physically even with identical identity tuples. |

### Image and verification evidence

Compile-only builds used the pinned ESP-IDF 5.5.5
`b774170ff46c393eeb5e495ea37936038d3f4f4f`, Xtensa GCC 14.2.0 and
the side-by-side IDF console interpreter. The Windows sandbox denied access
to verifier temporary directories. The isolated build shell also needed
the pinned compiler bin directory on PATH. The rechecks used
`--idf-path C:/esp/v5.5.5/esp-idf`,
`--idf-python C:/esp/v5.5.5/tools/python_env/idf5.5_py3.12_env/Scripts/python.exe`
and `--temporary-root C:/esp/build`. No global SDK settings changed.

* `python -B scripts/check_firmware.py --target s2 --build-dir .build/ac29/s2r`
  passed all six checks. ELF SHA-256
  `a547e088c5d1009462098b675934363674d3c1ed468f23f9643038eb15903812`,
  BIN `489228f2e65e2a045bd89ef985cf9ba0c715b2a576d3179d06351bc06ed05874`.
* `python -B scripts/check_bus_firmware.py --target idf --build-dir .build/ac29/busr`
  passed all 14 checks including passive, opt-in and two-axis builds,
  placement and both expected build refusals. Two-axis ELF
  `d82d13721ecf0bf891f775ccbbae36bf69690fb8e7d362ca754498693dd3e5b2`,
  BIN `4e38312dd72633f15b4efbb5d36e8081de3b03b174635f726295edf38ac8d8d7`.
  The earlier Arduino build and package inputs matched apart from the
  changelog. See `images-recheck.log` for the export comparison and 33 SDK hashes.
* `python -B scripts/check_stack.py --require-toolchain --strict --build-dir .build/ac29/stackr --report .build/ac29/stackr/report.json`
  with `--compile-commands` for the rebuilt S2 database and unchanged
  step 15 shared S3 database passed. See `stackr.log` for both paths and
  incomplete chain bounds. No loaded timing or runtime memory measurement.

The SDK and stack checks above used `52c1ada9`. Rechecked the source
and SDK hashes, both stack layouts, compile databases and all five ELF
and BIN pairs against `s2r/summary.json`, `busr/summary.json` and the
stack report. See `.build/ac29/r13-images.json` for the rechecked hashes
and compile database counts. No firmware, adapter, installed source or build input
changed between those checks and the resumed work. The separate Arduino
comparison remains applicable.

### Verification after the interrupted checkpoint

The old full run ended after native contracts. Its incomplete package
record gives no package or documentation pass. The earlier CLI timeout
repair in `c4efcc61` keeps separate interpreter processes for invalid
invocations and the existing deadlines. The first resumed full check
(`verifier-r10.log`) exposed two more problems.

* `repository_contract` exceeded 90 s during concurrent tests. An
  isolated profile (`r10-isolated.prof`) passed all 22 tests in 45.16 s
  and showed 10,597 directory creation attempts and 29,798 stat calls.
  The fixture now creates each parent once per test. It retains a fresh
  disposable tree and every individual file deletion check. The next
  full run passed this test in 24.67 s with the same limit.
* `s2_trial_transcript` rejected the actual word-seven supplement after
  upload filtering was tightened. The expected guard read is 2500.
  Normal release reads the CONTROL pair 2500 and 2501. Checked the
  `BenchRoute` steps, `DriverReads.cpp` and the guard decoder. Restricted
  those reads to the matching actions. The focused transcript passed
  (`r12-transcript.log`). It passes the native limits, DI1 and cancellation
  records through capture, replay, independent SDO comparison and release.

The R12 full build used console Python and
`python -B scripts/verify.py --mode full --compiler gcc --jobs 12 --build-dir .build/driver-candidate`
with `CTEST_PARALLEL_LEVEL=2`. The 215 registered contracts passed in
199.97 s. See `.build/driver-candidate/20261230T071621634325Z-54352-8_nqwfjl`
and `.build/ac29/verifier-r12.log`. All 19 checks passed including
the generated inventories, exported packages, isolated and relocated
consumers, example builds, dependency refusals and Doxygen. The XML check
found 58 headers, 7,322 members and 228 free functions. Cross-checked
the trial table's named tests against `ctest_inventory.json`.

In the native change transcripts for cases 6 and 9, 606C was 5 before
000B. Only 2100–2102, 6041 and 6061 followed the stop. The decoder
checks the post-stop order on each route and compares any final feedback
separately. Earlier velocity cannot prove or disprove later standstill.
The independent shaft witness remains mandatory. The final regression
distinguishes an earlier moving sample, a contradictory final velocity
and a missing post-stop mode. Repeated the R12 rehearsal and replay
commands with new directory `.build/ac29/r13`. Both returned 0 with
byte-identical plan and CLI summaries across rehearsals. Each run has
its own synthetic observations and nonces.

The final focused check used the unchanged native producers in
`.build/driver-candidate/20261230T070644185483Z-33896-e87ygghr/native`.
Ran `ctest --test-dir BUILD -N -R TESTS` then the same filter with
`--no-tests=error --output-on-failure` in place of `-N`. All 17 passed,
including all 22 `hil_campaign` tests after the stop-sample change.
The interruption test exercised all 338 before and after points. See the exact
selection and results in `.build/ac29/r13-list.log` and `r13-focus.log`.

### Host handoff

Step 29 met its offline exit on main at `c4efcc61` plus the working diff.
With [18 selected next](../prompts/driver/PROGRESS.md#next-ready),
`python -B scripts/check_promptset.py` and
`python -B scripts/check_promptset_test.py` passed, including 63 fixtures
(`.build/ac29/r13-queue.log` and `r13-queue-tests.log`).
`git diff --check` and `git diff --check a3146db1` passed.

The [independent review](../prompts/driver/18_review.md) should compare
the runner and the host evidence with the actual checkpoint and pending
diff. Review the procedure dependencies, stop evidence, retained-result
lifetimes and exclusions before the scoped freeze. None of the 16
refusals may be filled from the rehearsal.

The compile-only images remain separate from the existing bench installation,
synthetic fixture hashes and future frozen images. No port, discovery,
flash, physical observation or live bus activity. The review below checks
this handoff. Final exact-commit CI remains deferred and unverified.

### Independent review at 66223498

Reviewed `a3146db1d5d82ea716f13b5c790269037c30e04b..66223498135e515b73217e2af28df6f7b54c9351`
and the working changes on main. The review checkpoint and
`2ec79ce758c99274a3335ec78b29186062e45040` have the same tree.
The initial index and working tree were clean, including the unrestricted
untracked-file check. No unrelated edits or new secrets found. The
independent auditor worked alone with the available model. AgentCore
owns commits, synchronization and queue advancement.

Rechecked the seven case exits and the inputs from [17](#17), [27](#27)
and [28](#28). The firmware, stack and build inputs remain unchanged
since `52c1ada9`. Rechecked the six S2 and fourteen installed IDF steps,
the five ELF/BIN pairs and compile databases against `r13-images.json`,
both stack databases, 247 source hashes and 33 TWAI and 10 platform
SDK inputs. See `.build/ac29/audit2-inputs.log` and the image records
above. The compile-only results still apply. No image was installed.

Both sibling worktrees were clean. The relevant behavior is unchanged
since prompt 29 at the earlier revisions in the source table.

| Source checked again | Decision |
| --- | --- |
| MotorControl-RS `4aff18cc786378e68c5ee3864965ccfb155ff3d3` | `scripts/bench_session.py:run_recorded` reserves a new evidence location before access. Preserve failure separately from cleanup. Do not retry commands. |
| FieldCore-node `c74dfdbb7a91d4d27b418f2f7c48390e21ef31fa` | `src/devices/rs485_motor/Rs485MotorModule.cpp` protects unread results in `startMotor`. Keep the copy before release from `takeMotorResult` on both axes. |

#### Reproductions and repairs

* The successful native addressed NMT terminal still has
  `transmissionPossible`. The old runner rejected it. The native
  `bench_console` assertion and Python check require the matched,
  successful `TRANSMITTED` result. Only the subsequent tap heartbeat
  supplies remote state. Missing terminals, a previous heartbeat and
  ordinary uncertain results remain failures.
* Reordered RPDO readback before the edit, moved endpoint feedback before
  the trigger, added an unrelated settings upload, changed the enabling
  drive identity and contradicted the Shutdown mode. These passed the old
  decoder. The new checks bind the acquisitions, routes and ordering
  to the action. Timer reads bracket the edit. The restore baseline must
  survive disarm before rebind. A changed trajectory endpoint must agree
  with the independent observation. The synthetic tap now generates
  these acquisitions in order.
* In the first focused run, the native transcript check rejected B4
  cases 4 and 5, which additionally read 2202, 2400 and 607D. The test
  now requires refusal of those traces for ordinary velocity and checks
  the eight ordinary route types against the native producer. The
  separate B4 tests still apply. The corrected seven-test selection
  passed in `.build/ac29/audit-focus.log`.
* A different EMCY and a one-flash LED record could pass alongside
  FF05. Rechecked EN86 and ZH86 pp. 16 and 20, OP86, all four original
  hashes, the 202 EDS entries, `Actions.cpp` and the [P5 incident
  evidence](P5.md#december-and-coordinates). One to three flashes require
  restart. Four names a memory error. The case now requires the five
  flashes per five seconds observation and an independent review of a
  natural position deviation. FF05 alone cannot identify the incident.
  The clear requires the same axis state and review plus fresh method
  approval. A lost reply still inhibits all continuation.
* Reformatting the same session can no longer bypass one-use admission.
  The disconnected fake exercises this with a newly hashed review.
  Retained observations must respect fixture bounds. The 37 executable
  subsets now have tests with prerequisites and return budgets. The pair
  subset uses independently scoped quick-stop and absolute precedents.
  The full itinerary remains inadmissible under the physical caps.

#### Offline recheck

Used console Python 3.12.10. The plan returned 0 and passive preflight
returned the expected 2 with only 18 and 19 pending. The new rehearsal
and replay both returned 0 with matching summaries.

```text
python -B scripts/hil.py --plan
python -B scripts/hil.py --preflight
python -B scripts/hil.py --rehearse --out .build/ac29/audit1
python -B scripts/hil.py --replay .build/ac29/audit1
```

See `.build/ac29/audit1-*.json` and `audit1/summary.json`.
The inventory digest and all action numbers, exclusions and report
keys in the [trial table](#offline-transcript-and-trial-coverage) are
unchanged. All 39 named tests in the table are registered. Synthetic
plan SHA-256 `eaaa52421c35130183afeed2244a8888f6a5e96e5be8f71d6f1621c69bb32b02`
binds the checkpoint ID and the synthetic images. The 21 groups have
37 observed procedures, 16 exclusions, 169 actions, 338 distinct
requests and 6,362 frames. The [evidence fields](../runners.md#connections-and-holds)
and restoration rules apply on replay. Cleanup verified in simulation.
Hardware qualification remains false.

The first full run (`.build/ac29/audit-full.log`, build
`20261230T121024159261Z-38056-ny8z9i2s`) passed 214 of 215 contracts.
The interruption test isolated the clear without the incident. The
runner correctly inhibited it before the intended interruption.
The test now runs every predecessor within each procedure and checks
all 338 interruption points, including exact dispatch counts and
uncertainty after a partial procedure. The focused interruption and
stale FF05 regressions both passed.

The fresh full build used `CTEST_PARALLEL_LEVEL=2` and
`python -B scripts/verify.py --mode full --compiler gcc --jobs 12 --build-dir .build/driver-candidate`.
All 19 stages passed, including all 215 contracts in 116.90 s, generated
files, exported package consumers, examples and Doxygen. The XML check
found 58 headers, 7,322 members and 228 free functions. See
`.build/ac29/audit2-full.log` and the verifier and package summaries in
`.build/driver-candidate/20261230T121425363401Z-42984-scevf_cx`.
With `BUILD` set to its `native` directory, the following commands
selected and passed 19 tests, including the 27 campaign regressions.
See `.build/ac29/audit2-list.log` and `audit2-focus.log`.

```text
TESTS=^(bench_console|bench_route|bench_route_transcript|s2_trial_transcript|hil_campaign|position_change_transcript|s2_changes_transcript|probe_commissioning_app|s2_pdo_contract|sync_watch_contract|paired_motion|s2_bench_contract|alarm_clear|node_setting|sdo_reconciliation|group_stop|bench_campaign_plans|bench_campaign_adversarial|bench_session)$
ctest --test-dir BUILD -N -R TESTS
ctest --test-dir BUILD -R TESTS --no-tests=error --output-on-failure -j 2
```

With [18 selected next](../prompts/driver/PROGRESS.md#next-ready),
`python -B scripts/check_promptset.py` and
`python -B scripts/check_promptset_test.py` passed, including all 63
fixtures. See `.build/ac29/audit2-queue.log` and `audit2-queue-tests.log`.
Both `git diff --check` and `git diff --check a3146db1` passed.

Step 18 should check these dependencies, holds and exclusions against
the integrated candidate. Step 19 owns the scoped freeze. No discovery,
port, flash, bus activity or physical observation took place. Keep all
seven case exits open for step 30. Remote CI is deferred and unverified.
The lead retains the exact-commit, merge and release requirements.

## Bench grants

The one-shot [S2 `m` handler](../../examples/s2_bench/main/main.cpp)
used grant 3000 even after a higher grant had been consumed. It now
reserves 24 consecutive grants above the channel history and the local
counter, plus room for both operation IDs. A refusal leaves the one-shot
available. Admission advances the counters once.

In the [PDO test](../../test/pdo_experiment_test.cpp), a raw inventory
used grants 10001 through 10009. Space for only 23 grants failed without
traffic. A low proposed starting ID advanced to 10010. With a fresh
heartbeat the simulated mapping completed all 24 transfers, including
six downloads. The [identity test](../../test/device_evidence_test.cpp)
used the measured byte-width option and completed all nine typed reads
after a cleared grant of 12000. The raw grant remained 12000.
These tests exercise the common reservation and execution paths.
No live mapping, setting write or restoration was attempted.

## Route recovery

The [7 December runs](../bench/20261207-attended/README.md) showed a
node staying Degraded after replug. In the [10 December campaign](../bench/20261210-attended/README.md)
the [raw logs](../bench/20261210-attended/runs.zip) separate two runs on
image N. The earlier attribution to 330 alone in S50, the 7 December
follow-up and [prompt 74](prompt_74.md) was too broad.
`330-unplug/console-10.jsonl` shows node 2 Degraded. None of the 32
files in that directory reports Offline. `331-unplug2/console-00.jsonl`
shows node 2 Offline with its peer Online. `331-reacc/console.jsonl`
records five consecutive misses and `node_unavailable`. On image O,
`348-reaccO/console.jsonl` shows Online after explicit `reuse accept`.
A different case
remained obscure. All four configured object pairs could be excluded
without overflowing the retained list, leaving `reuse_stopped=false`.
The [owner](../../adapters/owner/CanBusOwner.cpp) now uses the same
retained and last-completed pair exclusions as drain admission.
`reuse` reports `marker_pairs_exhausted` in JSON and
`markerPairsExhausted` in text. The [console tests](../../test/bench_console_test.cpp)
cover a single excluded choice, an additional usable choice, four
unavailable defaults, an unaffected peer, heartbeat and boot-up.
The query changes no admission, quarantine, probe schedule or retry
policy. Choosing a probe limit remains application work.

Independent review also reproduced stale Online and Degraded states.
The [supervisor](../../examples/common/NodeSupervisor.cpp) keeps the
display frozen during an outage and remembers to invalidate presence
when observation resumes after a lifecycle change. A runtime fault must
match both binding and generation. A boot requires current NMT evidence.
A service observation at a strict recovery boundary cannot belong to
the recovered route. The [regression](../../test/node_supervisor_test.cpp)
covers a fault from the previous generation, frozen sampling, and an
unsampled boot or successful upload before recovery, both ordered and
at the same timestamp. No policy transition clears a drive fault.

## Startup and watchdog

The [image A stall](../reports/prompt_66.md) lasted 138 seconds and
recurred for 40 seconds. Its captures cannot distinguish a passive
wait, missing advancement, ownership of shared storage or a lane
waiting for service. The lane budget starts after the shared workspace
and lane are available. In a separate [host case](../../test/startup_checks_test.cpp)
we kept a completed external discovery result across a node's return
and advanced simulated time by 138 seconds. The wait remained
`discovery` with its original timestamp and no further traffic.
Releasing the external result let the check finish with acknowledgement
required. This demonstrates a visible ownership wait. The original stall
and run 727 still need the lane wait, owner times, last handoff and
retained result identity at failure.

Restarting startup after a loss could erase the unread lane 1 loss
mask (2) and the request to stop its peer (1). `StartupChecks::begin`
now refuses while loss, return, reboot or peer stop notifications
are unread. The existing owner consumes them explicitly.

The bench defaults omit panic on task-watchdog timeout.
`espCanResetTest` also requires a subscribed task. The host checks
exercise the unavailable path. The synthetic S3 compile fixture sets
`CONFIG_ESP_TASK_WDT_EN` and `CONFIG_ESP_TASK_WDT_PANIC` and checks the
resolved values. No deployed board defaults changed. A panic reset, its classification
on the next boot and absence of replay still require an attended
run on the intended image. No reset or deliberate stall was induced.

## Storage

The size check compiled arrays of `sizeof(T)` bytes for each type with
the Xtensa 14.2.0 toolchain (`esp-14.2.0_20260121`, C++11, `-Os`)
and read symbol sizes with `nm -S`. Sizes are bytes. Columns give the
configured SDO channel count and PDO slot count.

| Type | S2, 3 and 8 | S3, 2 and 8 |
| --- | ---: | ---: |
| `CanBusOwner` | 18,120 | 16,632 |
| `SdoClient` | 12,728 | 11,136 |
| `SdoClient` with seven PDO slots | 11,872 | 10,280 |
| `PdoRoute` / `PdoRecord` | 156 / 832 | 156 / 832 |
| 24 `Diagnostic` entries including their completions | 9,984 | 9,984 |
| 24 `Completion` values within those entries | 6,528 | 6,528 |
| `ReadContext` including 15 values | 1,936 | 1,936 |
| `ReadValue` / `ReadProvenance` / `Binding` | 96 / 80 / 32 | 96 / 80 / 32 |
| `ReadTarget` | 44 | 44 |

The [owner regression](../../test/can_bus_health_test.cpp) drains the
trace after two replies reused the same result slot and both results
and their sequence were released. Both payloads, local identities and
step numbers survived. The [state checks](../../test/drive_state_test.cpp)
reject stale field provenance even when the enclosing read still looks
current. Borrowing those objects would change their lifetime.
The seven-slot comparison removes capacity and changes the
client by 856 bytes. These nested sizes cannot be added as savings.
No storage or capacity was removed. B06 and S65 still need stack,
contiguous heap and service gaps on the loaded image.

## Review and sources

The pass used one checkout, one bench owner and three reviewers. All
inherited the available model. The runtime exposed four concurrent
slots and no separate effort selection for these shared-context reviews.

| Responsibility | Scope and check |
| --- | --- |
| Firmware | Stop line, pin and clock checks, startup build profiles and their native and Python tests |
| Evidence | Installed package consumer and independent blocked-output, permit and malformed STOP reproductions |
| Recovery | Marker diagnosis, storage comparison and independent review of startup, supervisor, S15 and I02 |
| Lead | Cross-checks, S2 runners and captures, grant ordering, startup, supervision, delayed deadline regression, trace lifetime, integration and verification |

| Read-only comparison | Behavior checked |
| --- | --- |
| MotorControl-RS `c9a8e40`, 12 documentation paths dirty | `examples/common/RtuBusOwner.cpp`, `BusOwner::admit` and `release` reserve independent urgent result space and keep results until release. `examples/probe_cli/DiscoveryApp.h`, `discoverySettle` drains an outstanding operation once. `scripts/bench_link.py`, `post_boot` selects and probes afresh. Keep those ownership rules. The RS addresses, timing and transport do not apply. |
| FieldCore-node `c41c7a91`, clean | `src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor` and `takeMotorResult` keep unread results and copy before release. Preserve that lifetime in the installed consumer. No FieldCore dependency or integration change. |

## Verification and handoff

The three checkpoints below reached `origin/main`. The lead confirmed
the upstream commit and zero divergence after each push.

| Commit | Scope |
| --- | --- |
| [4729c452](https://github.com/janhavelka/MotorControl-CAN/commit/4729c45216baae165673e070424404c195ac4aea) | S2 startup parsers, runner tests and the two-drive archive |
| [4da0d763](https://github.com/janhavelka/MotorControl-CAN/commit/4da0d7637ad018967a5a7cf7b817a988e7cfedcd) | Relocated TWAI consumer and installed-package checks |
| [9a6b31c9](https://github.com/janhavelka/MotorControl-CAN/commit/9a6b31c9ae4dbb15fcabbd6f9c7ed6ccae76acf1) | Integrated stop, startup, grant, supervision and recovery changes, regression tests and build gates |

Local checks ran on the implementation inputs before commit.
The [verification guide](../verification.md) gives the commands.

- `python scripts/verify.py --mode full --compiler gcc --jobs 12` passed
  with serial CTest. All 206 registered tests passed, including 54
  firmware checker cases. Package isolation, relocation, generated
  objects, operation coverage, repository checks and Doxygen passed.
- `check_firmware.py` passed for `arduino`, `idf`, `idf-stopline`,
  `idf-s2-optak`, `idf-s2-optak-console` and `s2`. An early fitted build
  caught a packaging input mismatch when `SdoClient.cpp` changed after
  staging the firmware copy. Rebuilding with matching inputs passed.
  The final fitted build also verified the panic configuration.
  `check_bus_firmware.py` passed for Arduino and ESP-IDF, including the
  wrong-layout and wrong-core rejection cases.
- `check_stack.py --require-toolchain --strict` used the S2 and S3
  compilation databases at `-Os` and `-Og`. The largest measured frame
  was 2,016 bytes and the largest reported chain was 7,328 bytes,
  below 2,048 and 8,192 respectively. Indirect calls and SDK-only files
  leave incomplete chains. These lower bounds describe the checker layout.
  The [capacity comparison](#01) rules out crediting them to the S2 image.
- `git diff --check` and the staged prompt and reference check passed
  with 340 hashed artifacts. The bench ZIP passed its CRC check.
  Its SHA-256 is `11c8644cd40a7247ed7f1b7f6075ce75ed2d0c377d468d87127f39ab4dfef600`.

The verification workflow was `disabled_manually`. No push runs were
reported for these revisions. Exact-commit CI remains
[deferred](../prompts/START_HERE.md#agentcore-in-vs-code).
No release or qualification status changed.
