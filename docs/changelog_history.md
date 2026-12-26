# Changelog history

This file keeps the detailed change entries of the unreleased development
candidate as they stood on 2026-12-07, before the [changelog](../CHANGELOG.md)
was regrouped by area. The entries are unchanged and run newest first; only links
to other guides were adjusted for this file's location. Commit IDs, images, runs
and trials refer to the repository history and the retained bench records.
See the [26 December snapshot](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/CHANGELOG.md)
for the subsequent detailed entries and the [current changelog](../CHANGELOG.md)
for the supported migration path.

## Unreleased

### S2 bench stats panic

- Fixed: the S2 bench `s` command no longer panics the MCU once CAN runs.
  `9f9d5c0e` added the `TIMING bench` row and moved the six `CAN_QUEUE` rows
  from index 4 to 5 for the queue table but not for the name table, so the
  last row printed `names[6]`, past the array. Images H (`295a9cb8`) and I
  (`247cb25a`) carry the defect. On image I each `s` restarted the S2 a moment
  after its reply (2026-12-07, runs 025, 031 and 032, `MCU reset
  reason=panic`). Both tables
  now share one row index, and `static_assert`s tie their sizes to
  `TIMING_LINES`.
- `scripts/s2_bench_console.py` echoes undecodable bytes as `\xNN` escapes.
  Panic output at another baud used to stop the tool with
  `UnicodeEncodeError` on the Windows console.

### Repair probes for an unresolved channel

- Fixed: `NodeSupervisor::probeDue` now also schedules the presence probe for a
  row of any presence but Disabled whose SDO route is still unresolved under
  `ACCEPTED_RISK_WITH_MARKER`, once the owner has no resync step pending and
  reuse is not stopped, at most once per `probeIntervalUs`. Only Offline rows
  were probed before. On 2026-12-07 (S2, image G `d05b3787`, CL86-C node 2,
  default policy) an unplug ended a state read `SERVICE_TIMEOUT` with
  `uncertain=true`, the owner's own marker timed out too, and the node became
  Degraded with two misses. Every later read was refused before transmission
  ("owner cannot reserve the selected binding"), so no miss or answer could
  follow, no probe ran and the node stayed Degraded after the replug.
- The probe sends the next object of the binding's marker list that the owner
  still admits (`1018:01` to `1018:03` after the owner's `1000:00`). An answer
  reopens the route and returns the node to Online. An unanswered marker is one
  more miss, so a node that stays absent reaches Offline at the default
  thresholds. The probe never repeats the timed-out read and leaves its
  evidence and uncertainty as they were. Reuse policies 0 and 2 get no marker
  probe; policy 2 reopens the route by itself.
- On a long absence the third probe marker overflows the adapter's four
  retained pairs and stops reuse. Probes then send nothing until `reuse accept`.
  `docs/cli_contract.md` (reference repair policy) states when probes run.
  Host-tested only; the bench check is pending.

### Velocity stop cadence (backlog S19)

- `VelocityOptions::stopPollIntervalUs` sets the interval between the observation
  cycles of a finite velocity run's own stop when that stop is requested at or
  after `stopDueUs`. Zero, the default, keeps `pollIntervalUs`. The new
  `velocityStopIntervalUs(run)` returns the interval the run's stop uses, and
  `AxisSession` passes it as the due stop's `observationIntervalUs`. A stop
  requested before due, after a failure, keeps `pollIntervalUs`. A run read every
  few seconds can now see its quick stop's two released cycles within the reserve
  after due. On 2026-12-05 (trial 1370) the second stop check came 4.05 s after
  the first, no third check fitted the 5000 ms after due, and the run ended
  `DEADLINE` with the drive already stopped and released.
- Changed: `prepareVelocity` refuses a QUICK_STOP run with `VelocityError::TIME`
  before any write unless the time from due to the deadline exceeds the stop
  interval plus 15 service budgets (the stop word and two seven-field cycles). A
  mode 3 released standstill completes only on two such cycles in a row (backlog
  S18), so a shorter reserve could only end at the deadline. HALT runs keep the
  `requiredStopBudgetUs` reserve alone. At the bench's 175 ms response timeout the
  S18 bench plan (interval 4000 ms, deadline 17000 ms for a 12 s run) is now
  refused; the bench guide (`docs/hardware_bench.md`) uses interval 5000 ms, stop
  interval 2700 ms and deadline 20000 ms (2700 + 15 x 350 = 7950 ms < 8000 ms).
  The shared console sets no stop interval and gives `velocity ... fast` its
  duration plus ten seconds, so at that timeout an armed interval of 4750 ms or
  more (the S2 bench `TB`/`Te` lines allow up to 5000 ms) now refuses the run.
- `AxisSession::acknowledgeStandstill(earlier, later, maximumAgeUs, nowUs,
  earliestUs)` clears `moveFenced()`, `velocityNeedsStop()` and `homeNeedsStop()`
  on two complete SDO reads, not TPDO decisions. Both must report `2100` bit 4
  (released) set, `6041` bits 1 and 2 clear and `606C` 0, every block acquired not
  before the session's latest write and `earliestUs`, the later read wholly after
  the earlier one, and the same `6064` in both. Unlike the one-read form it admits
  `2100` running still latched, as both specimens reported after a moving quick
  stop (`2100=0015`, `6041=C050`, reads 1514 and 1608). It sends nothing;
  `faultBlocked()` and `clearBlocked()` stay. See `docs/velocity.md`.
- S2 bench route protocol 21 (`PONG routes=21`). The `TV` and `Tn` lines end in a
  stop interval field after the reverse field, and the `Tv` line has it before its
  two change fields: 0 keeps the run's interval, otherwise 10..10000 ms, sent as
  `VelocityOptions::stopPollIntervalUs`. A quick-stop line whose time after the
  duration does not exceed its stop interval is refused as a plan. The velocity
  `TRIAL_PLAN` ends in `si=`. The record's terminal bound counts the stop's cycles
  at the stop interval, `92 + 7 x max(ceil(T/I), ceil(d/I) - 1 + ceil((T - d)/S))`
  for `TV` (deadline T, duration d, interval I, stop interval S), and the route's
  S16 fallback stop also reads at the stop interval.
- New attended route `Tk<node>,<trial>,1` (`s2_bench.py --command
  acknowledge-standstill`): two fresh full reads, a check that both show `2100`
  released, `6041` bits 1 and 2 clear, `606C` 0 and one `6064` (failure
  PREREQUISITE otherwise), then the two-read `acknowledgeStandstill`. It writes
  nothing and prints `TRIAL_STANDSTILL before=.. acknowledged=.. after=..` with the
  fences as bits (1 move, 2 velocity needs a stop, 4 homing needs a stop; `ff`
  when the check did not pass). Runs 382 to 385 and 395 to 398 each needed a
  guarded MCU reset to retire such a fence.
- `s2_bench.py` adds `--stop-interval-ms` to the velocity routes, checks the
  plan's stop interval, capacity and, with the node's live timeout, the library's
  quick-stop rule before sending, and keeps the value in `request.json`
  (`velocity_scope.stop_interval_ms`). The runner and `s2_evidence.py` still check
  ledgers and captures from protocol 20 and earlier with their older field counts.
- Host-tested only (`velocity`, `velocity_owner`, `move_relative`, `bench_route`
  and the runner tests); neither the stop interval nor `Tk` has run on hardware.

### Console names, terminal messages and the verifier

- Console terminals, human and JSON, and their `result ID` lookups end with
  `message`: the library `Status` text for the terminal's status, or `null` when
  there is none or the console made the status itself. A text without room in the
  511-byte record is cut, ending in `...`, or omitted; the terminal's other fields
  always stay. An enable that ended `INVALID_CONFIG` used to print only its status
  and detail code (backlog S48).
- `config set` takes exactly the names `config show` prints, one snake_case name
  per field and no aliases: `drive_profile`, `steps_per_turn`, `full_steps`,
  `mm_per_turn`, `encoder_scale`, `encoder_source`, `encoder_basis`,
  `encoder_polarity`, `command_polarity`, `accel_ms`, `decel_ms`, `device_type`,
  `expect_*`, `rpdoN_count` and `rpdoN_word1` to `rpdoN_word4` (likewise
  `tpdoN_*`). The former hyphenated names and `accel`/`decel`/`profile` are
  refused. `config show` prints `minimum`/`maximum`, each unit scale by name, `di0`
  to `di6` by name, PDO counts and words by name and a new `expect` section, so
  every settable field can be read back (backlog S36).
- `scripts/verify.py` builds with one job per usable CPU instead of a fixed two and
  records the count as `build_jobs`; `--jobs N` overrides it. The CI GCC sanitizer
  build had grown to about 470 s and reached the 600 s step bound (backlog S47).

### SYNC timing and the bench UART

- The S2 bench and the shared ESP-IDF/Arduino loop progress a finite SYNC schedule
  right after the owner turn and again after the pass's last admission
  (`ProbeConsole::serviceSync`, each followed by `FirmwareProbe::dispatchAdmitted`),
  not only at the console turn. A slot used to wait up to a pass for admission and
  another for its report to be consumed, so 10 ms SYNC missed its processing-time
  cutoff when passes grew to several milliseconds (backlog S33). The slot windows,
  cutoff and `MISSED_DEADLINE` evidence are unchanged. New cached `sync latency`
  reports each schedule's largest report consumption delay and slot age with
  six-bin counts. The S2 `s` command adds a `TIMING bench` line with the mean and
  maximum of each pass phase (firmware turn, both SYNC turns, records, console,
  tail, runtime, final dispatch and `espCanEndPass`).
- `scripts/sync_watch.py` no longer ends a watch at the first damaged compact
  line. A `PC` line that fails or lacks its CRC, holds a non-ASCII byte or repeats
  a sequence number, and a jump in the watch sequence, count as capture gaps:
  the watch runs to its planned end, the damaged line is never decoded, and the
  summary records each gap's rx.bin byte offset and host time and fails with
  "wire capture has N gaps". Counts and intervals exclude the gaps. Run 365 of
  2026-12-05 lost 16 bytes of one line about 740 s into a 30-minute watch and
  the old runner stopped there (backlog S45). A `PC` line whose CRC holds but
  whose fields are invalid, and a damaged `PDOW_` or JSON line, still end the
  capture.
- The S2 application UART0 default and every host tool's `--baud` default move
  from 3,000,000 to 2,000,000 baud (`examples/common/ConsoleBaud.h`), an exact
  divisor of the S2's 80 MHz UART clock. This is the backlog S45 comparison rate,
  not a fix: loss of 16 to 64 bytes after the S2's UART FIFO was also seen at
  115200 baud in November. Images built at 3,000,000 need `--baud 3000000`.

### Startup checks on hardware (prompt 66 campaign)

- The S2 bench soak now lives in the shared record arena instead of its own
  11312-byte heap block, which it took on first use and never gave back. A soak
  and a trial, typed, raw, PDO, `D`, `K` or `H` record already refused each other,
  so they never need the block at once. With the console open on image G
  (`d05b3787`) 27216 bytes were free, and the soak plus both console armings
  (23944 bytes) did not fit; the soak now takes no heap. The arena hands the soak's
  place to another record only once the soak is settled (`SOAK_END` written, no
  started operation left), and a soak rebuilt there keeps refusing the boot's
  earlier trial identities. `M` prints `arena=8` for a soak. `SOAK_REFUSED
  reason=memory` now means that the boot could not reserve the arena (backlog S29).
- The S2 bench takes the CAN runtime's notifications after each runtime pass. The
  image has no notification reader: the console polls its retained terminals and
  the published status, so a lost notification changed no result. Left untaken,
  the eight-entry queue stayed full with the console open, and its overflow and
  `lost_diagnostics` counted every later notification. A native test now shows
  every console reply arriving with the queue overflowing, and no overflow when
  the application takes the notifications each pass (backlog S44).
- The S2 and ESP-IDF probe images read the CAN task's stack high-water mark once
  per 100 ms instead of at the end of every owner pass. The read scans the unused
  stack byte by byte; on the S2 it cost about 0.7 ms per pass. The reported
  minimum stays exact, at most 100 ms late. In a 60 s soak, the pass work mean fell from
  3437 to 2634 us and the SDO step mean from 4439 to 3838 us (backlog S33).
- Fixed the console discovery scan, which never advanced on the S2 and ESP-IDF
  probe images: the console passed its own clock sample, but the scan accepts only
  the owner's completed-turn time. `startup start` stayed busy and `config save`
  and `log reset-test` stayed refused. The prompt 70 console test now also runs
  with the owner serviced one microsecond before the console.
- `s2_bench_console.py` now sends console lines up to the firmware's 831 bytes,
  so record lines can be loaded from the bench console. Lines longer than the S2
  UART's 256-byte receive ring go out in 32-byte pieces 30 ms apart. The runner
  used to refuse any console line over 255 bytes.
- Fixed S2 and ESP-IDF probe work that ended `QUEUE_EXPIRED` unsent when its
  response timeout was shorter than one owner-task pass. The owner's queue cutoff
  counts from admission, and work admitted after the pass's owner turn waited for
  the next one. Each pass now ends with `FirmwareProbe::dispatchAdmitted()`, a
  dispatch-only owner turn and promote at the owner's own last time, and
  `ProbeApp::service` hands off what its sessions and read admitted in the same
  turn (`ProbeApp::dispatch`). The S2 `TIMING phase` line adds `dispatches`,
  `dispatchMean` and `dispatchMax`. The soak's TWAI tap keeps two submission
  records, because the end-of-pass handoff and the next turn can each submit one
  frame before the soak takes them.
- `FirmwareProbe::dispatchAdmitted()` now runs its owner turn only when the owner's
  resource counts show SDO, NMT or SYNC work admitted since the pass's owner turn.
  An idle S2 pass spent about 76000 CPU cycles (317 us at 240 MHz) on it; it now
  costs one resource count. `dispatches` counts only the turns that ran.
- The soak's `SOAK_LINK` line splits `timeouts=` into `replyTimeouts=` (the
  request reached the SDK) and `localEnds=` (it ended before that, at the queue
  cutoff or the deadline). The evidence checker accepts either form, but not a
  mix. `s2_soak.py --response-us` prints an `ITEM_A` verdict per trial and
  records it as `item_a`: prompt 55 item (a) counts as not exercised when any
  read ended locally or nothing reached the SDK.
- `s2_bench.py` refuses a PONG whose `soak`, `active`, `running` or `elf` field
  is missing or malformed as `malformed_ping`. In a 3 Mbaud soak run, a PONG lost
  37 bytes in mid-line. The runner then read the missing `soak=` token as a
  running soak, and a missing `running=` token would have read as a stopped
  controller. Nothing is sent in either case.
- The S2 bench image makes room for two velocity armings in one boot: `TB1` then
  `TB2`, or one pair arming (`Te`). At `fbb506ac` the second arming refused
  `reason=memory`, with 3,824 bytes free after `TB1`. `RouteWork` (9,408 bytes)
  is no longer reserved at boot. It is allocated on the first route that needs
  it, by `routeNeedsWork`, the predicate `BenchRoute::begin` refuses by, and is
  never freed. Without it such a route is refused `reason=memory` before
  anything is sent; an observed move without it now gives that reason instead of
  `observer`. The HEAP reservation mask reads `0f` instead of `1f`. The
  commissioning helper (15,728 bytes) is placed only after every controlled node
  has its axis (`BenchConsole::placeCommissioning`), no longer between a pair
  arming's two placements. The experiment plans moved into the record arena's
  tail, the owner task's line buffers share one buffer and `FirmwareProbe` is
  built in place without atexit tables: 2,160 bytes less static DRAM. Whether
  both armings fit is still to be measured on the bench.
- The S2 bench image now gives `RouteWork` back to the heap once its route's
  record is released and no route session is busy. Prompt 73's HM5 needs a
  limits snapshot of each node, then `o` and two console armings in one boot.
  Each arming takes 11,972 bytes: the 2026-12-05 `HEAP` lines read 27,312 bytes
  free after `o` with no block held, then 15,340 after `TB1` and 3,368 after
  `TB2`. A block kept from the snapshots would leave less than one arming after
  `TB1`. `BenchRoute::detachWork` hands the block back only with no record held
  and every attached session idle; `placeRouteWork` and `releaseRouteWork` place
  and free it through the image's heap allocator. The owner task frees it after
  each route service and before a route that does not need it places anything,
  so a later route allocates it again. The limits snapshot an arming copies
  stays in `BenchRoute`. The `HEAP` line ends with `work=`, the `RouteWork`
  bytes held (0 none); the evidence grammar accepts lines without it from
  earlier images. For HM5, take and release each node's limits snapshot before
  `o`, then arm. The `HEAP` width test now checks the owner's 512-byte response
  buffer instead of the 320 bytes it had before 2026-12-02. Host-tested only.
- The S2 bench's `x` (`close-sessions`) is refused `reason=stop`, closing
  nothing, while a session's latest acknowledged controlword is one a regular
  stop can follow (`000F`, `001F`, `003F`, `005F`, `007F`, or `010F` for a
  quick stop). On 2026-12-05 `x` dropped node 1's `000F` while the drive stood
  enabled, and every regular stop was then refused for missing controlword
  history until an MCU restart. Run a stop or release first. The new const
  `AxisSession::closeDropsStopEvidence()` reports the condition;
  `AxisSession::close()` is unchanged (backlog S34). Host-tested only.
- `s2_flash.py --flash` and the new `--reset` now enforce COMMON rule 4 (backlog S35).
  In this campaign an upload ran while node 1's last read showed it enabled with its
  stop unconfirmed. Both modes need `--released-evidence` with one retained
  `s2_bench.py` read of each node (`motion-readiness1`/`2` or a read-only readiness
  or limits trial) from the recorded fixture. Each must show the node released
  (`6041` bits 1 and 2 clear, `2100` bit 4 set) and still (`606C` 0, `6064`
  unchanged), and must have ended at most 120 s before the start and before
  `read_mac`. A refusal there stops as `reset_guard_refused` with nothing reset or
  written. `--owner-attended` replaces the evidence only with the owner's own
  statement, stored verbatim. `build.json` records the basis and both checks as
  `reset_guard`. `--reset` checks USB and target identity through `read_mac` only,
  with no build and no write.
- `s2_bench.py` now records boot output in a capture opened without a reset
  (`S2_BENCH ready`, `MCU reset reason=`, `ESP-ROM:`, `rst:0x`) as
  `unrequested_restart` in `request.json`. It prints an `ALERT` at once and after
  the dump and exits 5, or 4 when a motion alert applies. In this campaign runs 080
  and 115 held a `power_on` boot that no tool requested, and nothing reported it.
  Runs 183, 190, 212, 223 and f10 opened 135 to 220 ms after an esptool reset run
  by hand and received that boot while it was still running.
- After restarting the bench image, `s2_flash.py --flash` and `--reset` now read
  that boot at `--baud`, with DTR and RTS deasserted, until one complete
  `S2_BENCH ready` line and 1 s of quiet. `boot.bin` and `build.json` `boot`
  keep the bytes, the banner and the printed reset reasons. Without that check,
  an `s2_bench.py` open right after the tool could receive this boot and report it
  as unrequested. No banner, a second banner or output that never pauses ends as
  `boot_unverified`, with nothing retried.
- Fixed `s2_bench.py` ending in `UnicodeEncodeError` when it echoed garbled
  received bytes to a stdout redirected with the cp1252 code page (run 080).
  Characters that code page cannot encode now print as escapes; `rx.bin` is
  unchanged.
- Fixed the regular mode 1 enable from a released start ending
  `OBSERVATION_SCOPE` after word 15 at short intervals. Word 7 moves the drive's
  6064 report, which then settles back. On node 1 on 2026-12-05 (CL86-C, mode 1),
  6064 went from 41160 to 41241 within 42 ms of word 7's acknowledgement and was
  back by 839 ms in trial 1341 and by 1.5 s in trial 1313. At 10 ms the S2
  console enable paired two cycles inside that jump, sent word 15, and word 15's
  rule then ended it. Word 15 now waits for two equal cycles that each begin at
  least `ActionOptions::wordSevenSettleUs` after word 7's acknowledgement.
  Earlier cycles are still judged by every word 7 scope rule. The default,
  `ENABLE_WORD_SEVEN_SETTLE_US`, is 1 s. It is library policy from three trials
  on one firmware in mode 1, not a drive timing. Zero restores the earlier rule,
  and power-up starts are unchanged.
  - Migration: after a released start, `prepareEnable` and `validateEnable` now
    also need the deadline to cover the settle: more than three intervals, the
    settle and `ENABLE_SERVICE_STEPS` budgets. Otherwise they return
    `INVALID_CONFIG` with `ActionError::ARGUMENT`, judged after the start report
    checks. A released enable now takes at least the settle (1 s by default)
    between words 7 and 15. `ActionOptions` (and so `ActionContext` and
    `AxisSession`) grow by one `uint64_t`.
- S2 bench routes refuse `unresolved` while the node's SDO route is unresolved
  (after a boot-up, including one after `N<node>,r` or `N<node>,c`, a
  best-effort stop, a client abort or a failed owner marker), before they open a
  session or send anything. After the explicit marker (`y` or `z`), the next
  route opens a closed session with no `x`. A session left open across a
  reopening is refused `reservation` until `x`. A session that a refused route
  opened without a current reservation is closed again. The observer and
  paired-arming checks report `observer-unresolved`, `observer-reservation`,
  `pair-unresolved` and `pair-reservation` for the other node. Previously each
  case was refused `session`, and the refusal left a session open with no
  reservation, so `x` was needed even after the marker (prompt 70, runs 300 to
  324; backlog S42).

### Application CAN protocol domains (prompt 63)

- Added fixed identifier plans and one-shot raw work to the optional bus
  owner. Shared plans check CANopen claims and require a fixture review.
  Exclusive plans reserve the whole standard identifier space and prevent
  CANopen configuration and TX on the same interface.
- Match raw ingress with capture evidence through the ordinary receive loop.
  Retain local TX and retirement evidence, including possibly transmitted
  work superseded by an exclusive stop, and notify applications of controller
  fault and recovery events.
- Added the S2 bench's `f` command and `s2_bench.py --command mixed-frames`:
  five reviewed non-CANopen frames (29-bit `0x18040601`; 11-bit `0x680`,
  `0x681`, `0x682`, `0x6DF`) sent once each through one shared raw domain on
  the CANopen fixture, with counters before and after, a 200 ms receive
  window per frame and the domain deactivated at the end. The verdict is
  `observed` or `incomplete`, never a qualification. The run's state is
  allocated at `f` and freed after the run (`MIXED refused reason=memory`
  when it does not fit), so the image's static RAM does not grow.
  Host-tested only; not yet run on the bench.

### Reference repair policy

- Added per-node presence, managed read and setting attempts, checked standstill reconciliation, opt-in fault clearing and rate-limited controller recovery to the example worker. The shared `repair` console reports policy, actual attempts, deadlines, transitions and queue pressure.

### Runtime node table and bench console

- Added local inventory edits, persisted per-node roles and expected identities, and passive heartbeat, EMCY and qualified TPDO monitoring.
- Added addressed S2 record dump/release, per-node memory reporting and a configurable S2 UART0 rate. The new application default is 3,000,000 baud. Pass `--baud 115200` for older images configured at that rate.

### Application I/O and external watchdog

- Added shared board GPIO, SP706 supervision, mapped limit and group-stop examples
  with independently recorded stop request, TX report and standstill times.
- Added brake, permit and supply sequencing and explicit volatile drive DI assignment
  with monitor readback. Physical watchdog and switch trials await wiring.

### Checked application startup and storage

- Added the versioned, checksummed two-slot application axis table, guarded ESP NVS/Preferences
  storage, finite read-only startup checks and per-field reports.
- Added reboot invalidation/recheck with explicit operator acknowledgment, retained MCU reset
  reason and bounded application event history.
- Added shared `config`, `startup` and `log` routes, with a release/SYNC guard for flash copies.

### Application CAN task and headless jobs

- Added static command and result storage, independent stop and recovery admission, queue health
  and task watchdog reporting to the ESP examples. The native runtime uses the same service function.
- Added the one-axis common API example and caller-owned job tables for finite motion, input and
  standstill waits, dwell and operator acknowledgement. The console can load and control a two-axis job.
- Job waits now read the drive's qualified input and standstill fields. Queued commands retain their
  original axis and cutoff, and group stops continue on unaffected peers after a member changes.
- A job withdraws its undispatched moves on abort and stops axes where its own motion may have
  started. The shared firmware observes an attached axis's EMCY during job waits.

### Configurable motion timing

- Added binding-specific SDO response timeouts with finite queue, pending transmit and reply cutoffs.
- Added explicit unbounded move and home observation, move deadline estimates, immutable replacement
  deadlines and independent evidence age settings. The console exposes the binding policy through `timing`.
- Qualified TPDO fields can supply decisions with their actual acquisition window. Incomplete evidence
  falls back to SDO. An explicit HALT keeps its own stop kind.
- Homing, velocity and axis-reference checks accept the full unsigned microsecond age range.
  Reused position and homing inputs report which prerequisite failed.

### Switch-ready CL86-C motion (prompt 77)

- Position, finite velocity and homing now require fresh, same-axis DI and drive soft-limit evidence.
  The input guard defaults on. An explicit opt-out is retained with the start, and a stop never needs
  that admission evidence. The existing monitor cycles report protective inputs, drive soft limits
  and early standstill separately.
- Added checked DI configuration snapshots and one-field volatile restoration, and an optional
  host-coordinate velocity travel guard. The console exposes input facts, wiring declarations, limit
  policy and a non-transmitting home check. Homing and the drive soft-limit coordinate domain remain
  qualification-gated.
- The explicit measured-count read option now accepts the observed two-byte `6099:00` response.
  The declared one-byte default and the two child speed widths remain unchanged.
- Move handoff rechecks the input evidence age. Velocity setup rechecks the
  direction-specific blocking inputs before start, and homing compares the complete DI
  assignment and polarity with its fresh configuration. A function edit requires the
  terminal's effective input to be inactive.
- S2 protocol 19 adds qualified host-window cases to the move and velocity routes. An
  unresolved DI edit permits an explicit stop on either node and a snapshot of the
  affected node. Physical host-window and wired-switch trials remain open.

### Wired stop line (prompt 62)

- Added `LICHUAN_C::prepareStopInput`, `getStopInputs` and `getStopInputLevels` (`StopInput.h`): assign one DI to
  stop (5) or emergency stop (6) with its polarity bit while keeping the other terminals, through the ordinary
  volatile DI write and readback, and read the assignment and its `2101` level. Added `Capabilities::stopInput` and
  `Capability::STOP_INPUT`. The drive's reaction to either function is still unmeasured.
- **Changed (examples):** `StopLine` replaces `WiredStopOutput`: boot in STOP, a watchdog pulse toggled only on a
  healthy service with a known RUN level, STOP latched on an old last edge or service gap, unhealthy report,
  readback, pulse failure or time earlier than any previous call, RUN only on an explicit release after two edges,
  UNKNOWN after a failed write (no pulse until a stop write succeeds). The shared firmware drives it from new board macros and
  Kconfig options through `EspStopLine`. `GroupStop::request` writes an attached line to stop before it validates the
  members; its result records the line write and the cause. Console: `stopline status|stop|release`,
  `io stop-input DI 5|6 0|1`, and a line trip starts a fast group stop, waiting while an earlier group holds the
  slot. Host-tested only; the trials wait for the wiring.

### CL86-C enable-fault guards

- Move and finite velocity admission check the measured subdivision against a 2.5 MHz project margin.
- Failed enables retain independent release evidence when word seven was acknowledged and fifteen
  stayed unsent. Applications receive a typed advisory for unexpected speed at seven or an associated
  over-limit FF05. The example holds that axis until acknowledgement or a later boot-up.
- The word-seven follow-up and its bench replay now preserve the measured release word even when an
  experiment was requested. The experimental word applies only to an eligible unmeasured report.
- Bench route protocol 17 adds explicit attended flags for over-limit probes and a word-zero release
  experiment. Existing position and velocity routes collect the DRIVER group before motion.

### Common feedback and firmware package audit (prompts 64?65)

- `AxisSession::getFeedback` returns exact motor turns from the feedback zero
  and motor turns per second. Lichuan applications supply separate position
  and rate calibration for the observed binding. For native 6064/606C values
  use the typed Lichuan state reader or the retained read evidence.
- PlatformIO builds check the bus version against the core header used by
  the compiler, including when both libraries are installed locally.

### Optional bus package (prompt 65)

- ESP-IDF accepts the portable capacity range. ESP32-S2, ESP32-S3 and Linux ELF builds
  retain the link-time capacity check when the linker discards unused sections.
- Added a separately installable, version-matched source package for CANopenNode,
  the CAN owner, the Lichuan axis binding and TWAI. Native CMake consumers select
  components. ESP-IDF and PlatformIO consumers can use the same sources and
  capacity settings without the example application.

### Common axis interface (prompt 64)

- The checked Lichuan mode getter now requires a new display read after the session
  admits a mode write, including the mode change in finite velocity setup.
- Added a portable per-axis interface for enable, release, mode selection,
  absolute/relative/angle moves, finite velocity, homing, stops and typed reads.
  Applications can inspect native operation evidence through the selected profile.
- Moved the existing Lichuan session into the optional owner target. The shared
  firmware application uses common requests with its existing native evidence.
  Lichuan C remains the sole production family.

### Fix round slice f2 (prompt 61, stage (c), 2026-11-30)

- **Fixed (examples):** the factory restore is refused unless the drive's own MONITORS read reports 2100
  released, the evidence report's S5 condition (F-H1): the bench route `Tf` ends `PREREQUISITE released` after
  recording its backup and before `prepareFactoryRestore`, and the console's `persistence restore` (armed or
  self-prepared) is refused with `STATE` "factory restore refused unless 2100 reports released" before any
  download.
- **Added (examples, bench line):** `Tf` prints the backup's typed values (`TRIAL_BACKUP_VALUES`, then one
  `BACKUP_FIELD` per field with index, subindex, raw bits and write class) and holds before the `2300` download
  until the application reports them printed (`BenchRoute::backupPrintPending`, `formatBackupLine`,
  `noteBackupPrinted`); a hold past 2 s ends the route `DEADLINE backup-print` before TX. `TRIAL_BACKUP` gains
  `printed` and `printedUs`. A backup whose restore may have taken effect is replaced only by a `Tf` with the new
  optional last field `replaceBackup` = 1; `begin` refuses any other with `backup` before a read (F-M6, O-L5).
- **Added (examples, bench line):** `Tc`, `RouteKind::BACKUP_COMPARE`: read-only re-read of the backup's five
  groups, `compareBackup` against the node's backup and the `prepareBackupReapply` plan, printed as
  `TRIAL_COMPARE`, `COMPARE_FIELD` and `COMPARE_REAPPLY`. Nothing is written; re-applying stays explicit typed
  writes. Refused `backup` without a backup since the firmware started. The route line protocol stays 16, as for
  `Ts`, `Tr` and `Tf`: an older image refuses the new line or field at parse.
- **Added (runner):** `scripts/s2_bench.py --command backup-compare` and `restore --replace-backup`. A restore
  record whose restore was prepared without its backup values printed whole before the record is not recorded:
  `request.json` keeps `backup` and `backup_unrecorded`, and the exit status is 1.
- **Fixed (examples):** `compareBackup` refuses a re-read of another axis or route with `ReadError::TARGET`
  (same logical axis, endpoint and SDO identifiers required; epochs may differ) (F-L8).
- **Fixed (examples):** the console's persistence counter counts only commands that were admitted; a command
  refused before its first read or request keeps the count (O-L6).
- **Added (adapter API):** `TwaiAdapter::startedEpoch()`, the transport epoch the controller runs at, 0 while
  none runs. **Fixed (examples):** `FirmwareProbe::selectBitrate` no longer reports the selected bitrate as the
  host interface fact; it is published only after a recovery restarted the controller at it (O-L7).
- **Changed (examples):** the `rpdo` console text says that `0006` by its generic CiA 402 meaning disables and
  is not a stop, and that the drive's reaction is unmeasured (F-L5).
- **Documentation:** the RPDO configuration order is described as the measured TPDO1 order extended by the
  new identifier in the disabling write and the transmission-type and event-timer writes while disabled
  (F-L1); backlog S24 to S28 record F-L2, F-L3, F-L6, F-L7 and F-L9.

### Fix round slice f1 (prompt 61, stage (c), 2026-11-30)

- **Fixed (API):** `LICHUAN_C::prepareRpdoConfiguration` admits only identifiers in the CiA 301 RPDO function
  ranges 0x201..0x27F, 0x301..0x37F, 0x401..0x47F and 0x501..0x57F (F-M1), so EMCY, TIME and TPDO identifiers such
  as 0x083 and 0x183 are refused; the declared-identifier check stays. A declared list longer than
  `RPDO_DECLARED_PDO_IDS` is refused as ARGUMENT instead of being cut (F-M2), in the library and in
  `ProbeCommissioning::startRpdo`.
- **Changed (API):** `prepareRpdoControlword` takes the actual current node epoch, which must equal the setting's
  (O-M1). `ProbeCommissioning::sendRpdo` requires the setting's reservation to be current and passes the node's
  actual epoch, so a boot-up after `rpdo configure` refuses `rpdo send`.
- **Fixed (owner, adapters):** `CanBusOwner::admitRpdo` admits only the four RPDO ranges with a DLC equal to the
  payload length (F-M3, O-L3). The RPDO cutoff and node epoch are enforced until the SDK submission and the TX
  lifetime starts there, as for SYNC (O-L1): new `holdRpdoHandoff` and `noteRpdoSubmitted`, called by the TWAI
  adapter. `RpdoOutcome` and `RpdoTerminal` Doxygen corrected (O-L2). Owner tests for a boot-up while queued, the
  cutoff while queued, the submission lifetime, priority behind an urgent stop, transport refusal and cancel (O-L4).
- **Changed (API):** the node setting reads a 2203 baseline on the original route before its write and keeps it in
  `NodeSettingContext::baseline` and `NodeSettingResult::baseline` (`NodeSettingBaseline`, new state
  `READING_BASELINE`; the steps are now baseline 1, write 2, readback 3, slots 4 and 5) (F-M4). A restore
  (`NodeSettingRequest::restore` with the recorded baseline) writes that value back, 0 included, with the same
  single write and readback; a new setting still refuses 0, the current node and configured nodes.
  `NodeSettingReview::dipState` carries the attested DIP SW1-5 state (0 all OFF, 1..31), refused above 31 and
  reported in the result (F-M5).
- **Changed (console):** `node-setting set NODE released-state dip=RECORD:STATE route-back=RECORD` replaces the
  `dip-off=RECORD` key; new `node-setting restore VALUE ...` writes back the baseline the helper recorded at the
  release of the last new setting (`ProbeCommissioning::recordedNodeBaseline`, RAM only). The terminal reports
  `restore`, `dip_state`, `node` and `baseline_raw`.

### Documents slice b6 (prompt 61, stage (b), 2026-11-28)

- **Docs:** prompt 61's persistence, node-setting and RPDO behavior in `docs/commissioning.md` and
  `docs/canopen_services.md` (what is implemented, what stays unknown, every trial but S0 deferred), coverage rows,
  backlog D09, M09 and T05, device-conflict status lines Q13 and Q15 to Q17 (no device evidence added), R2 in the
  deferred table, and the corrected "no bench route exists" claim in the prompt and the configuration evidence report.

### Host RPDO send slice b5, part (prompt 61, stage (b), 2026-11-28)

- **Added (owner, adapters):** a one-shot RPDO transmission kind (`TransportTxId::Kind::RPDO`, `RpdoWork`,
  `RpdoTerminal`; `CanBusOwner::admitRpdo`, `cancelRpdo`, `rpdoResult`, `releaseRpdo`, `canTransmitRpdo`). It is
  handed to the transport at most once after urgent SDO work and never repeated or produced periodically. It is
  withdrawn unsent on a node epoch, binding or controller change or its cutoff, and retired as possibly sent once
  handed off. It uses the TX lifetime, report and recovery paths of the other kinds; the TWAI adapter admits it.
  `LOCAL_TX` is controller evidence only.
- **Added (API):** `LICHUAN_C::prepareRpdoControlword` builds the one frame (stored COB-ID, length 2, the word
  little-endian). It needs a confirmed controlword-only RPDO readback on the current binding and node epoch, and
  only `0006` or `000B` (`RpdoControlword`). `000B` by RPDO is the trial's word; on any problem the application
  uses the urgent SDO quick stop.
- **Added (console):** `rpdo configure 1..4 cobid=ID event=RAW fixture=R firmware=R procedure=R authorization=R`
  and `rpdo send 1..4 0006|000B` through `ProbeCommissioning::startRpdo` and `sendRpdo`
  (`CommissioningKind::RPDO`, the console result `LOCAL_TX_NOT_DRIVE_ACCEPTANCE`). Every prerequisite is named
  or the line is refused before TX; every identifier the helper knows is declared for the collision check.
  Console tests in `test/probe_commissioning_app_test.cpp`.

### RPDO configuration slice b4 (prompt 61, stage (b), 2026-11-28)

- **Added (API):** `LICHUAN_C::prepareRpdoConfiguration`, `getRpdoConfiguration` and RPDO overloads of
  `nextPdoConfiguration`, `notePdoConfigurationTransmission` and `advancePdoConfiguration` (`PdoConfiguration.h`):
  one explicit RPDO 1..4 setting in Pre-operational. Its map holds exactly one entry, `6040:00` U16
  (`RPDO_CONTROLWORD_WORD`); every other object, every 1xxx and the listed configuration, I/O, tuning and motion
  objects are refused before any work. Types 254 and 255 only. Identifiers restricted by CiA 301, above 0x7FF or
  declared in use (`RpdoInterfaceIdentifiers`: each node's SDO, EMCY and heartbeat, NMT, SYNC, other PDOs) are
  refused. Writes follow the measured TPDO1 order with a readback of every written value; a mismatch fails, a lost
  reply stays uncertain, nothing is resent or saved. No RPDO is sent here (slice b5).

### Bitrate slice b3 (prompt 61, stage (b), 2026-11-28)

- **Added (adapter, examples):** `TwaiAdapter::selectRecoveryBitrate` and `bitrate()`: the bitrate the next owner
  recovery starts the controller at; `start` stays once per adapter lifetime. `FirmwareProbe::selectBitrate` and
  `selectConsoleBitrate` also update the host interface facts. The console gets `ConsoleBitrateSource` and
  `checkHostBitrate`, and the command `bitrate reopen 125000|250000|500000|1000000` (attached in the ESP-IDF and
  Arduino main). The command selects the bitrate and runs the owner's explicit recovery as a new transport
  epoch. It is refused for 50 kbit/s (no DIP setting), for other values and while work is retained.
- **Docs:** the DIP SW6/SW7 bitrate procedure in `docs/commissioning.md` and the CLI contract row. No drive-side
  bitrate setter exists; the bench trial B1 waits for the owner.

### Node setting slice b2 (prompt 61, stage (b), 2026-11-28)

- **Added (API):** `LICHUAN_C::prepareNodeSetting`, `nextNodeSetting`, `noteNodeSettingTransmission`,
  `advanceNodeSetting` (terminal and local withdrawal), `prepareNodeSettingConfirmation` and `getNodeSetting`
  (`Communication.h`, `src/profiles/lichuan_c/NodeSetting.cpp`). They cover one explicit 2203 write for node
  1..127. Node 0, the current node and any node the caller declares configured are refused, as is a request
  without a fresh clean released state read of this boot, the operator's DIP SW1-5 all-OFF attestation record
  or a recorded route back. One 2203 download and one readback on the original route follow, the readback at
  the next configuration epoch. An acknowledgement there is not activation. At most two read-only confirmation
  slots read 2203 on the exact before or requested route, each with its own deadline: no scan, switch or
  replay. A lost reply stays uncertain and is never resent. Activation and persistence stay `UNKNOWN` in
  `NodeSettingResult`. Host tests: `test/node_setting_test.cpp`.
- **Added (console):** `node-setting set NODE released-state dip-off=RECORD route-back=RECORD [TIMEOUT_MS]` and
  `node-setting confirm before|requested [TIMEOUT_MS]`, through `ProbeCommissioning::startNodeSetting` and
  `confirmNodeSetting` (`CommissioningKind::NODE_SETTING`). Every prerequisite is named or the line is refused
  before TX; the terminal reports the write, the readback and that activation and the need for a save are
  unknown. `confirm requested` is refused until a host route switch exists; a slot is bounded by the write's
  cutoff. Console tests in `test/probe_commissioning_app_test.cpp`.

### Persistence slice b1 (prompt 61, stage (b), 2026-11-28)

- **Added (examples):** the backup record a factory restore's guard names (`ConfigurationRestore.h`,
  `PersistenceBackup`, `recordBackupGroup`): the typed groups actually read (DRIVER, SOFT_LIMITS,
  MOTION_PARAMETERS, IO_INPUT_CONFIGURATION, CONTROL), every other group in `groupsUnknown`, the complete
  persistent set, the factory values and every other object in `unknown`, and `complete` always false; its
  `recordId` is what `PersistenceReview::backupRecord` carries (the library is unchanged). `compareBackup`
  compares it with the same groups read after a restore, field by field (`UNCHANGED`, `REAPPLY`, `CHANGED`,
  `NOT_REREAD`), and `prepareBackupReapply` builds typed candidates only for fields with a typed write that can
  name the recorded value; every other changed field stays reported as changed, nothing is written.
- **Changed (examples):** saves are counted per node with an optional settable cap: `RouteCaps::persistencePerNode`
  (`RouteCaps::campaign()` 4) replaces `settingsPerCase` for the S2 `Ts` route, and the console's `persistence`
  route counts per node with `ProbeConsole::setPersistenceCap` (off by default). The library keeps no count.
- **Changed (S2 bench):** `Ts` reads 2300 before its download and again after an acknowledgement, at the new
  epoch (TRIAL_SAVE `r2300a`, `r2300b`, -1 when not held); 2300=0 is never written and nothing is retried.
  `scripts/s2_bench.py` sums saves per node across runs from its ledger; `--motion-caps` refuses a fifth.
- **Added (S2 bench):** the factory-restore route `Tf` (`RouteKind::RESTORE`, runner `restore`). It records the
  node's `PersistenceBackup` from five typed group reads (never complete), reads 2300, and then sends one 2300=1
  through `prepareFactoryRestore` with the backup guard set. The library refuses it before TX unless every
  supported group was recorded. 2300 is read again after an acknowledgement; 2300=0 is never written and nothing
  is retried or re-applied (`compareBackup` and `prepareBackupReapply` stay explicit later steps). It shares the
  per-node cap and ledger sum with `Ts`. The runner refuses it without `--persistent` and `--backup-guard`
  (TRIAL_RESTORE, TRIAL_BACKUP).

### Acceleration-form fix round (prompt 60, stage (c), 2026-11-27)

- **Changed (API):** `LICHUAN_C::prepareAccelerationRamp` writes a `PreparedAccelerationRamp`: `time`, the former
  `PreparedRampTime`, and `source`, a `RampSource` (`Settings.h`, beside `RampUse`, which moves there) that
  `MoveProfile::rampSource` and `VelocityProfile::rampSource` carry. The boxes narrow to the bounding box of the
  measured points: moves keep 2..300 rpm with 6083 100..`MOVE_RAMP_LAW_MAXIMUM_MS` 1000 ms (one run lies above),
  velocity 6..3000 rpm (`VELOCITY_RAMP_LAW_MAXIMUM_RPM`; 4500 rpm completed once, 4000 rpm faulted FF05 with 200 ms
  ramps) with 200..`VELOCITY_RAMP_LAW_MAXIMUM_MS` 2000 ms; `RAMP_LAW_MAXIMUM_MS` is removed. Doxygen and the guides
  list the unmeasured corners. `buildSimpleMove`'s optional ramp output is the new type.
- **Added (checks):** `prepareMoveAbsolute`, `prepareMoveRelative`, `prepareMoveAngle` and `prepareVelocity` accept an
  acceleration-form source only for its own start (use, binding and configuration epoch, effective speed, the time
  in each ramp it fills) and refuse anything else before any work (`MoveError::RAMP_SOURCE`,
  `VelocityError::RAMP_SOURCE`). A move replacement or velocity change of a run whose ramps came from an
  acceleration is refused before any frame (`MoveError::RAMP_CHANGE`, `VelocityError::RAMP_CHANGE`): a measured
  change takes the whole ramp time, so the kept ramp would silently change the acceleration. Native-millisecond
  runs are unaffected.
- **Changed (console):** the home, retarget and deceleration acceleration forms are refused unconditionally, with the
  library's reason, before any operation exists; `move speed`, `move ramps`, `move retarget` and `velocity change`
  of an acceleration-form operation carry the library's refusal. The move help row's retarget takes `SPEED`;
  `docs/cli_contract.md` lists the actual reasons.
- **Analysis (`docs/bench/20261127-p60-ramp-analysis`):** `ramp.py` signs a position start's speed by its
  displacement (comparing the signed `606C` with the unsigned `6081` dropped every reverse start), and `ana.py`
  drops events a cached re-dump repeats (trial 52020 counted twice). The position set grows from 144 to 348 runs
  (205 reverse); the law is 17.25 ms + 0.5042 x T. `runs.csv`, `summary.json` and the README are regenerated;
  `docs/speed_units.md` (which now describes the conversion), the guides, the Q11 row and the re-audit note carry
  the new figures.
- `prepareRampTime`'s Doxygen states its refusal precedence as implemented (storage of the exact time before LIMIT).
- Tests: the boxes' edges (1000/1001/2000/2001 ms for moves, 3000/3001/4500 rpm for velocity) and their ties to
  even; the checked placement on the move and velocity rigs; refused changes and replacements in
  `velocity_change_test`, `move_replacement_test`, `move_change_console_test` and `motion_change_console_test`;
  a held acceleration stale after `stepsperturn`; a reverse run's and the text form's `ramp_value`.

### User-unit guides (prompt 60, slice b5, 2026-11-27)

- Documentation only: `docs/axis_contract.md` and `docs/units_status.md` describe `AccelerationRequest` and
  `prepareRampTime` (rounding, allowance, range, refusals) and the names against MotorControl-RS; the position,
  velocity and homing guides give the user-unit forms, the measured law per mode (moves 2..300 rpm and
  100..2000 ms through 6083 only; velocity 6..4500 rpm and 200..2000 ms for both ramps), what stays native and
  why, and the uncompensated 0.99201 rate and ramp stretch, linking the ramp analysis and `docs/speed_units.md`.
  `docs/coverage.md` gains the prompt 60 rows. Prompt 73's planning text and the ledger's Q26 evidence and
  `6083`/`6084` value policies point at the measured law (`lichuan_generated.md` regenerated).

### Console speeds and ramps in user units (prompt 60, slice b4, 2026-11-27)

- **Added (console):** `speed VALUE RATE FRAME [round POLICY ERROR]` (its reply previews the whole rpm),
  `accel VALUE ACCEL FRAME [round POLICY ERROR]` (kept for 6083 and converted per move), a move's
  `speed VALUE RATE FRAME` in place of the bare rpm and `accel VALUE ACCEL FRAME` before `configured`
  (6083 only; 6084 stays the `decel` milliseconds), a velocity command's `accel ...` before `configured`
  (both ramps, one value) and home speeds as `speed VALUE RATE FRAME`. `RATE` accepts `UNIT/min`; `ACCEL` is
  `rpm/s`, `turns/s2` or `UNIT/s2`. Bare numbers keep their meaning (rpm, ms). The console only parses:
  `LICHUAN_C::prepareAccelerationRamp` converts and gates every acceleration, and `check_repository` now
  refuses `prepareRampTime` or `convertAcceleration` in the console sources. Refused with the library's
  reason before any frame: `decel` in acceleration form, homing ramps in acceleration form, speeds and
  converted times outside the measured law. Bench routes, replacements and velocity changes stay native.
- **Added (record):** `ramp_value`, printed once after the `accepted` reply of an operation that used an
  acceleration: written ms, exact time and its error, the whole rpm, and the effective acceleration and its
  error in the request's unit (`docs/cli_contract.md`). `scripts/console_jsonl.py` validates it
  (`ramp_value_problem`), and the S2 and probe runners accept it.
- **Added (API, examples):** `ProbeMotion::requestVelocity` with an explicit `VelocityProfile`,
  `setSimpleAcceleration` and an optional `PreparedRampTime` output of `buildSimpleMove`.
- Tests: the console's unit forms send the same frames as the equivalent millisecond and rpm forms (simple
  and detailed moves, a velocity run), every refusal sends nothing, and the transcript's `ramp_value` record
  passes the shared Python record rules.

### Lichuan ramps from an acceleration (prompt 60, slice b3, 2026-11-27)

- **Added (API):** `LICHUAN_C::prepareAccelerationRamp`, `RampUse`, `RampError` and the measured-law bounds
  `MOVE_RAMP_LAW_MINIMUM_RPM`/`MAXIMUM_RPM` (2, 300) and `VELOCITY_RAMP_LAW_MINIMUM_RPM`/`MAXIMUM_RPM` (6, 4500)
  in `Position.h`. For a start from rest it prepares the speed exactly as the move or run does and converts an
  acceleration into the native time through `prepareRampTime`, admitting only the measured ramp times
  (`MOVE_RAMP_LAW_MINIMUM_MS` 100 or `VELOCITY_RAMP_LAW_MINIMUM_MS` 200 up to `RAMP_LAW_MAXIMUM_MS` 2000 ms;
  shorter native times stay available in milliseconds): `MOVE_START` gives `MoveProfile::rampUpTimeMs`
  (6083; 6084 stays native), `VELOCITY_START` the one value for both `VelocityProfile` ramps (6083 = 6084,
  the measured condition). The basis is MEASURED: the retained analysis in
  `docs/bench/20261127-p60-ramp-analysis` (drive reports, both CL86-C specimens, one firmware). Refused
  before any work, with the native milliseconds still available: move and separate velocity decelerations,
  velocity changes, move replacements and the homing ramp (609A); speeds outside the measured rpm range
  (moves above 300 rpm) and rounded times outside the measured range. The result only fills the native
  profile: the move and velocity preparations and any bound record (`checkRecordMove`,
  `checkRecordVelocity`) check it as before, so a unit request never widens a library or record limit.
- New native test `acceleration_ramp`: hand-computed times in both modes, every refusal, identical SDO
  traffic for a ramp given as an acceleration and the same milliseconds given natively (a move and a velocity
  run on the fake-drive rigs), and record and library ranges that still refuse converted values.

### Acceleration to ramp time, core arithmetic (prompt 60, slice b2, 2026-11-27)

- **Added (API):** `AccelerationRequest` (exact positive magnitude, `AccelerationUnit`, frame, configuration epoch,
  its own `Rounding` for the millisecond result and `maximumAccelerationError` in the request's unit),
  `PreparedRampTime` and `prepareRampTime` in `Axis.h`. The function converts the acceleration into the time a
  change between rest and an already prepared speed takes, T [ms] = 1000 |`effectiveNative`| / a with a in native
  rate units per second (rpm/s for a motor-rpm axis), in exact `Rational` arithmetic with the axis gear, lead and
  scales, and reports the exact and rounded time, the time error, the effective acceleration in the request's unit
  and its exact error. Zero or negative accelerations, radians, a stale speed, storage overflow, an EXACT fraction,
  an acceleration error above the allowance and a rounded time outside the caller-supplied range are refused, never
  clamped; outputs stay unchanged on failure. It is arithmetic only: no profile uses it yet, and whether a drive's
  ramp object means this time is a profile fact (the Lichuan gate follows in a later slice).
- New native test `ramp_time` with hand-computed tables (5 mm lead at 600 rpm, rpm/s, turns/s², deg/s², mm/s²,
  gear ratios, polarity, ties to even, inclusive range edges, storage edges and every refusal).

### Measured records: stage (c) review fixes (prompt 58, 2026-11-26)

- **Changed (API):** `checkRecordEnable` takes the current `IdentityObservation` and refuses product fields that
  differ from the record's identity (new `RecordCheckError::IDENTITY`). New `EnableEvidence::recordIdentity`, filled
  by `makeEnableEvidence`: under `EnableGate::MEASURED` it replaces `measuredIdentity()` as the enable's reference,
  so `EnableRecord::identity.firmwareUnqualified` now flags a firmware that differs from the loaded record's, not
  from the built-in specimens'. Without a record nothing changes.
- **Behavior change:** a move or velocity run admitted under a bound record refuses `requestMoveReplacement` and
  `requestVelocityChange` (console `move speed`, `move ramps`, `move retarget`, `velocity change`) before any TX;
  attended-experiment runs keep their change rules.
- The S2 bench console holds per-node record slots (`BenchAxis::records`, 1408 bytes per node) and the ESP-IDF NVS
  store, so a bound position record narrows the armed console moves; on the probe consoles only the enable record
  affects a route (they never name move or velocity prerequisites), as the CLI contract and guides now say.
- `EspRecordStore`'s Arduino restore opens Preferences read-only and answers `TOO_LARGE` like the ESP-IDF build;
  `FileRecordStore` documents what an interrupted save leaves; the CLI contract's `record_id` is the CRC-32 of the
  canonical line.
- Reviewed velocity record narrowed and re-encoded: start `C050/0015` only (backlog S21: nine velocity enables from
  `8050/0011` moved at word 7 after an FF05 at `2201=51200`, a state the start report cannot show) and HALT 6..30
  rpm. The enable record keeps `8050/0011` with the S21 hazard stated (prompt 72 owns the guard). The notes add the
  window's measured arrival (no minimum in format v1; new backlog S22), the position record's native ranges at an
  inferred `2201`, and the `main` commits tree-identical to the bench images they cite.

### Reviewed measured records (prompt 58, slice b5, 2026-11-26)

- Three reviewed records in `docs/records`, one canonical line per file, written by `reviewed_records_test --write`
  (`encodeRecord`), each with a review note citing the raw capture lines and ledger rows of every run it rests on
  and of every run excluded: enable mode 1 from five start pairs (177 enables); relative moves with base `ACTUAL`,
  6..300 rpm, ramps 100..1000 ms, at most 38200 counts (217 moves); forward velocity 6..60 rpm, 200 ms ramps, at
  most 12 s, HALT 6..60 and quick stop 6..40 rpm, starts `8050/0011` and `C050/0015` (104 runs). Narrowed from the
  stage (a) decision where the raw records did not support it: position rpm 2 to 6, ramps 2000 to 1000 ms,
  travel 169410 to 38200 counts; quick stop 60 to 40 rpm; velocity starts without `4050/0014`.
- The velocity record's `2201=1000` is INFERRED (no included run read `2201`), so it opens nothing:
  `makeVelocityEvidence` refuses it with `RecordCheckError::BASIS`. The enable and position records open their
  regular routes. No absolute position or homing record exists.
- New registered test `reviewed_records`: decodes every committed record, checks each value against the reviewed
  one, requires the file to equal `encodeRecord`'s line and checks what each record opens.
- Guides: measured-record sections in the position, velocity, homing and drive-actions guides (load, bind, what a
  record narrows, attended precedence, invalidation) and the reviewed records in the CLI contract and coverage.
- Corrections from the raw records: 177 successful enables, not 111 (with the start `0050/0010`), in the
  drive-actions guide, coverage, `EnableGate::MEASURED`'s comment and the prompt 57 documents; the velocity limits
  (FF05 from 4250 rpm on node 1 and 4625 rpm on node 2, both at 4000 rpm with 200 ms ramps; quick stops above
  60 rpm ended `DEADLINE`, not clean); velocity rates 6, 15, 30, 45 and 60 rpm in rounds 7 to 9 (the rounds 8 and
  9 entry below names 30 and 60 only); the night soak's 308 arrivals are 195 library moves and 113 raw `position`
  route moves. Details: [stage report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/prompt_58.md#summary-corrections-slice-b5).

### Console record routes and storage hooks (prompt 58, slice b4, 2026-11-26)

- Console `record load LINE | record show|use|drop|save|restore SLOT` (enable, absolute, relative, velocity) on
  the selected axis, through ProbeMotion's record API only (`check_repository.py` refuses a console source that
  names record storage). `show` prints the state, binding generations and the canonical line in `record_line`
  parts of at most 320 bytes, so every JSONL record stays within 511 bytes. Load refusals name decodeRecord's
  reason and key. Nothing sends a frame, enables or moves.
- **Changed:** the console input line holds 831 text bytes (`CONSOLE_LINE_CAPACITY` 832, was 256), enough for
  `@ID record load` and the longest record line; after `record load` the rest of the line is one token. RAM on
  the host build: `ProbeConsole` grows by about 1.4 KB (576 more line bytes, a 769-byte record line buffer and
  the store hook), `BenchConsole` by 576 line bytes, and each `ConsoleLine` (on the stack of `feed`) by 576;
  estimated, not measured on a board.
- Storage hooks in the examples: `RecordStore` (save and restore one slot's canonical line, bounded buffer,
  explicit status), `FileRecordStore` (native; `native_probe --record-dir DIRECTORY`) and `EspRecordStore`
  (ESP-IDF NVS, Arduino Preferences), attached by `EspProbeMain`. `save` and `restore` run only on their
  command; a restored line is decoded and validated like `load` and stays LOADED, never bound. The IDF builds
  now require `nvs_flash`.

### Measured records through the session API (prompt 58, slice b3, 2026-11-26)

- `ProbeMotion::attachRecords`, `loadRecord` (a record line or a record built in code), `useRecord`, `showRecord`
  and `dropRecord`: one caller-owned `AxisRecords` per axis with four `RecordSlot`s (enable, absolute position,
  relative position, velocity), so at most four records per attached axis, RAM only (about 1.3 KB per axis on the
  host build, estimated). Load validates the whole record before storing it; use binds it to the axis binding,
  configuration generation, node generation and owner controller epoch; show reports LOADED, BOUND or INVALIDATED;
  drop forgets it. None of them sends, enables or moves anything, and nothing is saved or restored.
- A bound record governs the regular path of its slot: `requestMove`, `requestVelocity`, `requestEnable` and
  `startAction`'s enable build their evidence from the record and refuse a request outside it (b2 checks) before
  the session's preparation. An attended experiment the setter named for that operation (velocity or enable
  `ATTENDED_EXPERIMENT`) takes precedence over a bound record, in either order; new
  `MotionResult::attendedExperiment` and `MotionResult::record` say which evidence ran. A record bound to older
  generations (rebinding, configuration change, a boot-up the owner observed, controller recovery) refuses its
  slot's requests until it is used again or dropped. Without a bound record every gate is unchanged.
- `SelectedAxis` holds its axis's `AxisRecords` and gives the motion helper non-const (`motion()`) for them.

### Record checks and record-built evidence (prompt 58, slice b2, 2026-11-25)

- `recordId`: a record's id is the CRC-32 of its canonical line; a record whose CRC is 0 is now refused by
  `validateRecord`, `encodeRecord` and `decodeRecord` (`RecordError::ZERO_CRC`).
- `makeMoveEvidence`, `makeVelocityEvidence` and `makeEnableEvidence` build the library evidence a record opens
  (gate MEASURED, record id from the CRC, model, identity, signals, layout, stop, window bound; for enable the
  `IdentityReference` for `ActionOptions::identityReference`). They refuse a record whose gate facts are not
  MEASURED (`RecordCheckError::BASIS`), a stop kind it does not admit, and a reverse-only velocity record.
- `checkRecordMove`, `checkRecordVelocity` and `checkRecordEnable` check a request against its record before the
  library's preparation: move kind, base, signals, rule, ramps, written rpm and travel (an absolute move needs a
  known witness); velocity ramps, duration, axis command scale against `2201`, sign, rpm and stop ranges, window
  and start report; enable mode and start report. Each refusal has a `RecordCheckError`. The library's own
  preparation still applies afterwards, so a record never widens a library limit.
- **Behavior change:** under `VelocityGate::MEASURED` an enable-report window (`VelocityOptions::enableWindowUs`)
  is admitted up to the new `VelocityEvidence::maximumEnableWindowUs` (prompt 58 decision 3). Its default 0
  keeps the old refusal; `ATTENDED_EXPERIMENT` is unchanged. The refusal message changed to "an enable report
  window needs an attended experiment or a measured record's bound".

### Measured record codec (prompt 58, slice b1, 2026-11-25)

- New `profiles/lichuan_c/Records.h`: `MeasuredRecord` for three kinds (enable, position completion, velocity),
  each with its evidence reference, the basis of every field group (`RecordBasis` MEASURED, DOCUMENTED or
  INFERRED), the identity tuple it was measured on (`IdentityValues`) and its ranges: enable mode and admitted
  6041/2100 start reports; position move kind, relative base, rpm, ramp and distance ranges, acceptance and
  completion signals and rule; velocity layout, rpm range, direction, ramp range, longest duration, 2201 scale,
  HALT and QUICK_STOP rate ranges, enable-report window bound and start reports.
- One-line text form, version 1: `key=value` fields, `v=1` first and `crc=<8 hex>` last (CRC-32 IEEE over the
  text before the CRC field's space). `encodeRecord` writes the canonical line into a caller buffer and changes
  nothing when it is too small; `decodeRecord` validates the whole line (syntax, version, CRC, unknown,
  duplicate, missing or misplaced keys, canonical numbers, ranges, documented device limits, the identity tuple)
  and publishes nothing on failure, reporting a `RecordError` and the offending key in `RecordRefusal`;
  `validateRecord` applies the same rules to a record built in code. `crc32Ieee` is the zlib-compatible bitwise
  CRC-32, which the S2 bench's route-line integrity (`routeLineCrc`) now calls.
- A record is data only: nothing loads, binds, stores or restores one yet, and no gate opens from it. The
  library's own preparations are unchanged.

### Review fixes (prompt 57, stage (c), 2026-11-24)

- **API change:** `prepareModeSelect` and `prepareRelease` take an `IdentityObservation` (after the state read),
  as `AxisSession::requestModeSelect` and `requestRelease` do. Enable's rule applies: product fields that differ
  refuse with `UNSUPPORTED`/`ActionError::TARGET` before any TX, firmware fields only flag
  (`ModeSelectRecord::identity`, `ReleaseRecord::identity`). An already selected mode and release row 4 send
  nothing and need no current identity. `classifyRelease` stays pure.
- `checkIdentity` no longer reports `CONFIRMED` for a documented-only match: that is `UNCONFIRMED` with
  `documentedMatch` set. New `IdentityReference`, a `checkIdentity` overload taking it, `IdentityCheck::applicationMatch`
  and `application`, and `ActionOptions::identityReference`: the application's MEASURED reference for its own
  specimen also confirms enable, mode select and release; `firmwareUnqualified` still compares with
  `measuredIdentity()`.
- Mode select admits the released standstill only (2100 released beside in place, soft limits and undocumented
  bits clear, 6041 bits 0..6 `0x50` or `0x31`), with 2100 running only in the exact latch `0014`/`0015` with
  `4050`/`C050`. The release refuses 6041 bit 3 or bit 7 as `ALARM`, which no experiment overrides
  (`ReleaseDecision::statusAlarm`). A move replacement keeps the original's `firmwareUnqualified`.
- Already enabled: `prepareEnable` and `validateEnable` take an optional `latestControl` (the caller's latest
  acknowledged controlword), and new `alreadyEnabled` tells a caller beforehand. Under `EnableGate::MEASURED`, an
  acknowledged `000F` under the reservation with an enabled-pattern report is answered `SUCCEEDED` at preparation
  with `EnableRecord::alreadyEnabled` and nothing sent; `AxisSession::requestEnable` passes its latest control and
  starts no owner operation for it. `requestRelease` refuses a 2500 read older than the session's latest write.
- Console: with no named report, `mode`, `enable` and `motor-release` read their own identity, CONTROL (release)
  and state through the new `ProbeMotion::startAction`. New header-only `SelectedAxis` attaches an axis session,
  motion and commissioning helper on the first selection; `native_probe --console-fake` and the probe firmware
  (`EspProbeMain`, placed in internal RAM on first selection, with a download preflight) use it, and the S2 bench
  console attaches one `ProbeCommissioning` with its first armed node (`BenchConsole::attachCommissioning`).
  The bench console gates `mode` and `motor-release` as bench work. `without-backup` clears only the backup
  guard bit.
- Bench: the `mode1`, `mode3` and `release` routes read the identity first (9 more terminals each; the runner's
  bounds follow), the release route is a motion route, and the enable route's start 1 is the measured power-up
  start (`EnableStart::POWER_UP`): the runner asks no shaft question and sends shaft 0, which the grammar now
  admits for start 1, and an unattended one needs `--waiver-covers-motion`. `s2_bench.py --command save
  --persistent` sends the `Ts` route and `s2_evidence.py` reads `TRIAL_SAVE`; routes stay protocol 16.
- RAM (estimated from the host build, not measured on a board): `SelectedAxis` about 60 KB on first selection,
  the bench console's commissioning block about 13.5 KB on first console arming, `BenchAxis` about 2 KB more per
  node. When a block cannot be placed, the commands it serves are refused at once and nothing is transmitted.
- Documents: drive actions, CLI contract, API/CLI mapping, commissioning, hardware bench rows, the three probe
  READMEs, coverage, backlog S08 and the source map.

### Console commands and documents (prompt 57, slice b6, 2026-11-24)

- Console: `mode AXIS_ID 1|3|6` (`prepareModeSelect`), `enable AXIS_ID` (the regular measured enable) and
  `motor-release AXIS_ID` (`prepareRelease`, replacing the caps-only row D-17 gated) are regular commands on the
  report the application names with the new `ProbeMotion::setActionPrerequisites` (state, identity, optional
  CONTROL observation, budgets). **Grammar change:** `enable` now takes the axis ID; explicit trial evidence
  (`setEnablePrerequisites`) still selects the attended enable. `release ID` keeps its meaning (frees a
  retained result, no CAN frame); nothing infers one from the other. New `MotionKind::MODE_SELECT` and
  `RELEASE`, `ProbeMotion::requestModeSelect` and `requestRelease`.
- Every console motion terminal carries `firmware_unqualified` (`true`/`false` for a move, velocity, home or
  enable; `null` where nothing is compared); `MotionResult` gains `identityCompared` and `firmwareUnqualified`.
- Console factory restore: `persistence restore factory settings without-backup` clears the backup guard
  explicitly for a console-prepared restore; persistence terminals carry `guards_off`.
- Bench: new route `release` (`Tr<node>,<trial>,1,<experiment>,<word>,<cycles>,<interval>`) for the release
  trials, and `s2_bench.py --command motor-release --cycles N --interval-ms MS [--experiment --word 0x0000|0x0006]`,
  which refuses any other word, or a word without `--experiment`, before anything is sent; `s2_evidence.py`
  reads `TRIAL_RELEASE` and the release plan line. Routes stay protocol 16. The hardware bench table's `mode1`
  and `mode3` rows now state b1's fresh not-enabled / power-up rule.
- Documents: CLI contract, API/CLI mapping, the three probe READMEs, the console script, the hardware bench
  table (enable start 2, release and save routes), the drive actions guide, coverage (prompt 57 section) and
  backlog D04, D17, S20, S21 dispositions.

### Save and restore with optional guards (prompt 57, slice b5, 2026-11-24)

- The four `PersistenceReview` records are optional, settable guards: new `PersistenceReview::guards` with
  `PERSISTENCE_GUARD_FIXTURE`, `_FIRMWARE`, `_PROCEDURE`, `_AUTHORIZATION` (off by default, both commands) and
  `PERSISTENCE_GUARD_BACKUP` (factory restore only, on by default). A set guard with its record zero refuses
  before TX with `UNSUPPORTED`; a guard that is off admits the command and the new
  `PersistenceContext::guardsOff` names it. `routeBackRecord` is deprecated and no longer consulted: the backup
  guard and record cover the recommissioning route plan. New `validatePersistenceReview` answers for the review
  alone, before any read. Behavior change: a save or restore with missing review records is now admitted unless
  its guard is set; a restore without a backup record is still refused by default.
- Unchanged: one 2300 write, acknowledgement is not persistence, a refused or unacknowledged write stays
  uncertain and is never repeated, verification after the owner's power cycle is the evidence, and nothing saves
  implicitly.
- Console: `persistence save parameters` with nothing armed prepares its own context through the new
  `ProbeCommissioning::startPersistence` (its own identity, STATUS/MONITORS and MOTION_PARAMETERS reads) with the
  default guards; a self-prepared restore is refused by its backup guard before any read. New terminal outcome
  `PERSISTENCE_PREPARATION_FAILED`. An armed context works as before.
- Bench: new route `save` (`Ts<node>,<trial>,1`, prompt 57) with its own lazily allocated `SaveWork`; no host
  runner command, and nobody runs it while the owner is away. Routes stay protocol 16.

### Identity policy (prompt 57, slice b4, 2026-11-24)

- The position moves, velocity and homing now refuse only when a product field of their record (`1000`,
  `1018:01`, `1018:02`, `2000`) differs from the current identity read, still before any TX with
  `UNSUPPORTED`. A firmware field (`1009`, `100A`, `1018:03`, `2001`) that differs no longer refuses: the
  operation runs and its context, the terminal result, carries the new `IdentityCheck` with
  `firmwareUnqualified` and both tuples (`expected`, `observed`). New fields `MoveContext::identity`,
  `VelocityContext::identity`, `VelocityChange::identity`, `HomeContext::identity` and
  `EnableRecord::identity`. A move replacement or a velocity change record compares itself with the run's
  observed identity the same way; it no longer has to repeat the run's firmware tuple. Stops compare nothing.
- New in `Reads.h`: `IdentityBasis`, `IdentityOutcome` (`CONFIRMED`, `UNCONFIRMED`; `CONTRADICTED` reserved,
  never produced: this profile takes no candidate set), `IdentityValues`, `IdentityCheck`, `checkIdentity`,
  `documentedIdentity()` (the EDS defaults, reported only: its `2000` default 1 is not what either specimen
  reads) and `measuredIdentity()` (the two CL86-C specimens). The family promptsets extend this comparison.
- **API change:** `prepareEnable` and `validateEnable` take a `const IdentityObservation&` after the state
  read, compared with `measuredIdentity()` under both gates; `AxisSession::requestEnable` and
  `ProbeMotion::setEnablePrerequisites` take it in the same place. Migration: read identity
  (`prepareIdentity`, `getIdentity`, `IdentityWidths::MEASURED_U8` on the bench specimens) in the same boot
  and pass the observation. A call without it no longer compiles: a refusing overload would compile and then
  refuse every enable at run time.
- Bench: the `enable` route reads identity first (nine more terminals), so a start 2 line needs an interval
  above 1250 ms at a 10000 ms deadline (`10000,1300`; `10000,1250` is now `capacity`); `s2_bench.py` counts it.
  Routes stay protocol 16; the line format is unchanged. Console output of the flag comes with slice b6.
- Release (b3 follow-up): new `ReleaseDecision::alarm` and `fault` report a report's `2100` alarm bit and a
  nonzero `1001` or `603F`; the already released row still sends nothing and clears nothing.

### Measured release (prompt 57, slice b3, 2026-11-24)

- New `ActionKind::RELEASE` (appended) and `LICHUAN_C::prepareRelease`, with the release table as one pure
  function, `classifyRelease` (`ReleaseRow`, `ReleaseRefusal`, `ReleaseReport`, `ReleaseDecision`), which
  prompt 72's guard can call. Rows: the power-up report `8437`/`0001` in mode 1 sends `0x0006`; `8033`/`0001`
  in mode 3 with a fresh `2500=1` sends `0x0000`; `8010`/`0001` in mode 3 sends `0x0080` alone; a report with
  `2100` released and low bits 000 or 001 answers already released with nothing sent, reporting its running bit;
  every other report is refused before TX with its reason. Settled only by the row's released report; `606C`
  is recorded and a nonzero value reported (`ReleaseRecord`); never a standstill claim; never resent.
- `ReleaseExperiment`, off by default, admits `0x0000` or `0x0006` from an unmeasured report or with another
  word than the row's, never over an alarm, `2100` running or a released report; the result is `EXPERIMENT`.
- `AxisSession::requestRelease` runs it in the explicit-action slot. No console command or bench route yet.

### Measured enable (prompt 57, slice b2, 2026-11-24)

- New `EnableGate::MEASURED` (appended): the regular mode 1 enable, opened by the reviewed record of 111
  successful enables on two CL86-C specimens, one firmware. Its start is the fresh report alone, classified
  into the new `EnableRecord::start`: the measured power-up report (new `EnableStart::POWER_UP`) or the
  released standstill, whose `6041` bits 0..6 may now be `0x50` or `0x31` (`8031`/`0011`, the report word 6
  leaves). No trial identity, expiry, reservation copy, shaft observation, reviewed value or stop record is
  consulted; `607A`/`60FF` are read and kept, not compared. Mode 6 and unmeasured reports stay with
  `ATTENDED_EXPERIMENT`, which keeps its statements and now also admits the `0x31` released start.
- `EnableStart::RELEASED` replaces `RELEASED_BY_RECORDED_STOP`, which stays as a deprecated alias with the same
  value: the recorded-stop premise is gone. Migration: rename at leisure; behavior is unchanged except the
  `0x31` admission.
- `AxisSession::requestEnable` under `MEASURED` keeps no write history or trial log; it needs a report taken
  after the session's latest write. An acknowledged documented mode select (`6060` = 1, 3 or 6, was 1 or 6) no
  longer counts as a motion write (`motionHistoryWritten()`).
- S2 bench: `ENABLE` start 2 runs under `MEASURED` and no longer refuses after earlier writes of the boot;
  start 1 stays the attended trial. `scripts/s2_bench.py --released-by-recorded-stop` and `check_stop_record`
  are removed; `--released` remains, and request.json's `enable_start` reads `RELEASED`.

### Typed mode select (prompt 57, slice b1, 2026-11-24)

- New `ActionKind::SELECT_MODE` (appended; earlier values keep their numbers) and
  `LICHUAN_C::prepareModeSelect`: one `6060:00` byte of a documented mode, 1, 3 or 6, through the ordinary
  `nextAction`/`advanceAction` lifecycle, settled only when a fresh `6061` reads that mode. Admitted from a
  fresh report of a drive that is not enabled (`2100` released, `6041` low bits 000 or 001) or from the
  measured power-up report (`8037`/`0001`, mode 0) to mode 1; an enabled drive and every undocumented code are
  refused before TX. A request for the mode a not-enabled report already shows is answered as already
  selected (`SUCCEEDED`, `NOT_TRANSMITTED`, `ModeSelectRecord::alreadySelected`) with nothing sent. It never
  reads `6060`, never writes `6061`, never enables and never resends; a lost reply stays `UNKNOWN`. New `ModeSelectStart`, `ModeSelectRecord` and `ActionContext::modeSelect`.
- `AxisSession::requestModeSelect` runs it in the session's explicit-action slot (`clearAction()`), shared with
  the alarm and counter clears.
- S2 bench: `MODE_ONE` and `MODE_THREE` write through the typed mode select. `MODE_ONE` now takes two full reads
  (the second is the one the library judges), the per-boot rule that refused it after any controlword or write
  of the boot is gone (and with it `SessionKept` bit 64), the routes end at the select's terminal with a new
  `TRIAL_MODE` summary, and a failed select ends `ACTION why=mode`. The line grammar is unchanged; the terminal
  and duration bounds changed with `scripts/s2_bench.py` (`plan_bounds`). `MODE_PROBE` keeps its raw D17 write.

### Owner absence plan and prompts 77 and 78 (2026-11-19)

- Promptset only, no code: the owner-absence rules for 2026-11-20 to about 2026-12-04 (COMMON), with the owner's
  unattended-motion waiver, forbidden and allowed writes, the states only a power cycle clears and how to avoid them;
  a deferred-to-owner table in the prompts README (no execution order); AGENTS points to both. Modelled on
  MotorControl-RS decision D15.
- Prompt 77: switch-ready limits and homing (input facts, limit admission, soft-limit state; switch trials deferred).
- Prompt 78: receive throughput up to the S2's practical limit, the owner's request of 2026-11-19.

### Host throughput measurements (prompt 56, 2026-11-19)

- Bench pass timing, example code only: the S2 bench `s` command now also prints `TIMING pass`
  (passes, pass work histogram, longest period, owner queue maxima), `TIMING phase` (CPU cycles of
  `pollEvents`, the app and owner turn, `promote` and the evidence collector) and `TIMING twai`
  (submission to TX done, TX done to the next reception, RX FIFO high-water mark). New optional
  `ProbeCallbacks::cycles`, `FirmwareProbe::takePhaseTiming` and `IdfTwaiDriver::takeTiming`; a null
  cycle callback records nothing. No traffic or timing behavior changed.
- **Owner TX scan (change C):** the scan tries only channels with a staged frame and runs one expiry after
  it, before the resync step, new-request selection and promote; `transmit()` is unchanged. A refused enqueue on
  the last channel the scan tries now ends the invalidated reservation's queued work `INVALIDATED` in that same
  turn, with that turn's time, instead of at the next turn. Best-effort stop eligibility and outcomes are
  unchanged. On the host one `service()` turn at N = 32 fell from about 210 us to about 30 us. Rejected: an early
  return in `transmit()` before its expiry, which delays a refusal's effect on peers by up to one turn.
- **240 MHz:** the shared ESP-IDF images (S2 and S3) and the S2 bench image now run at 240 MHz
  (`CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240`; the IDF default was 160), and the firmware gates check the resolved
  `CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ=240`. On 2026-11-19 an idle owner pass on the S2 bench took about 0.9 ms at
  160 MHz, half of it the owner-and-sessions turn. `-Os` stays: `-O2` conflicts with the S2 memory plan (B01)
  and needs its own measured review.
- **S2 bench instruction cache 16 KB:** the bench image's owner pass is bound by instruction fetch from flash, not
  the clock: at 240 MHz the idle owner turn took 110k cycles against 82k at 160 MHz. A 16 KB instruction cache cut the
  idle pass from 833 to 356 us and the soak read from 5.77 to 4.87 ms; the IDF's 8 KB data cache changed nothing.
  It costs 8 KB of internal RAM (free heap after boot 73284 bytes). The shared S2 image keeps 8 KB until its own
  RAM is measured. `-O2` is not used: it enlarges code on a fetch-bound pass.
- **Event wake:** `IdfTwaiDriver::setOwnerWake(true)` (set by both ESP-IDF mains) makes the TX-done and RX callbacks
  notify the owner task and return the SDK's yield request; errors and state changes never notify.
  `EspProbePlatform::idle` now waits with `ulTaskNotifyTake(pdTRUE, 1)` instead of `vTaskDelay(1)`, and after
  `UNBLOCKED_PASSES` (4) passes in a row without blocking it sleeps one tick, so the idle task still runs. One frame
  in flight and the TWAI proof premises are unchanged.

### Communication practice and PSRAM-first placement (2026-11-18)

- `docs/communication_practice.md`: rules for health, retries, statuses, queues and recovery, mapped to CANopen and
  CAN, at the owner's request (inspired by FieldCore-node's RS485 and I2C handling, paraphrased). Prompts 55, 56,
  68, 73 and 74 and CONVENTIONS sections 4 and 5 follow them. Prompt 55 records a planned revision: a bus-off
  marks the interface offline and freezes node rows instead of marking every binding offline; the delivered
  behavior of prompt 25 and `docs/can_owner.md` stay as they are until prompt 55 changes code, tests and the
  guide together.
- Prompts 76 and 67: memory placement is PSRAM first for everything the board allows, with a sourced prohibited
  list for the ESP32-S3 and ESP32-S2 (cache-off access during flash operations, stacks of tasks that call flash
  APIs, DMA descriptors and buffers, kernel objects, atomics) and a hot set that stays internal until a
  measurement promotes it. The S2 bench board has no PSRAM. Documents only; no code changed.

### Communication self-repair primitives (prompt 55, 2026-11-18)

Library and adapter primitives only; the presence state machine, retry policy, reconciliation,
restart schedule and opt-in fault clear are prompt 74's example module. Host-tested. On the bench
only items (a) and (c) of `docs/hardware_bench.md` have run, once each on image `12130ece`
(2026-11-18); the other trials are pending, and Q18 stays unqualified.

- **Contract change, timeout abort:** a response timeout after a possible transmission stages one
  client abort `80 <index> <subindex> 00 00 04 05` (`0x05040000`, SDO protocol timed out) through the
  existing cleanup path. It is cleanup only: the terminal stays `TIMEOUT` with `clientAbortQueued`, and
  the route stays unresolved. No abort follows when TX was never possible, at the overall deadline,
  for a best-effort stop, or when the late reply is taken in the same turn as the timeout. Tests that
  count frames after a timeout now expect this abort.
- **Contract change, route reuse by default:** `SdoReusePolicy` per binding (`CanBusOwner::setSdoReuse`,
  `sdoReuse`), default `ACCEPTED_RISK_WITH_MARKER`. After a quarantine with possible TX (timeout,
  cancellation of possibly sent work, bus-off, a retired recovery) and local TX retirement, the owner
  sends one marker read itself, the first eligible entry of `1000:00`, `1018:01`, `1018:02`, `1018:03`.
  Its marker budgets default to 0, inheriting the route's last request budgets. A matching reply
  reopens the route. Before, the route stayed quarantined unless the application stated both premises
  for an explicit marker; no real route did, so on the bench it cost an MCU restart (D14). Tests that relied
  on permanent quarantine now set `NONE` explicitly, or expect the marker read and the reopening.
  `ACCEPTED_RISK_WITHOUT_MARKER` reopens after that local retirement alone and keeps the pairs
  retained before it until the route's first success. `NONE` keeps the old quarantine and refuses
  every marker. Both accepted settings state the sole-client and ordered-server premises as accepted,
  not established.
- A reopening invalidates every reservation on the node, an idle open `AxisSession`'s included; the S2
  bench routes then refuse `session` until `x`. Every later result on the binding carries
  `SdoCompletion::acceptedCorrelation`, copied to `Completion::acceptedCorrelation` and kept by profile
  contexts, until a new server session. It marks the accepted risk that a delayed same-object reply
  completed the request; it is not a detection.
- **Contract change, evidence classes and bus-level faults** (communication practice C2 and C3; revises prompt 25's
  delivered health): each owner terminal is classified once, `Completion::evidence`: `ANSWERED`,
  `ANSWERED_WITH_ERROR` (server abort, wrong multiplexer, malformed reply, a timeout after a server frame),
  `NO_ANSWER` or `LOCAL_END`. `NO_ANSWER` needs a timeout whose request frame had a positive TX report, with
  no server frame since and no bus-level fault; everything else that ends without an answer is `LOCAL_END`
  (cancelled, expired, refused, invalidated, unconfirmed TX, ended during a bus fault) and counts nothing.
  `Health` counts answers in `totalSuccess`, errors in `totalErrors` and misses in `totalMisses`;
  `totalFailures` is their sum, and a heartbeat is an answer that ends the miss streak. Bus-off, a
  recovering or unavailable controller, NO_LISTENER and an RX overflow episode take the interface `OFFLINE`
  (`OwnerResources::interfaceState`) and leave each node row in its last state, marked `notObserved`;
  they no longer make every binding `OFFLINE`. A binding is `OFFLINE` only when its evidenced heartbeat
  deadline expires. `can_bus_health` tests changed accordingly: a negative TX report or a refused enqueue
  is no failure, and bus-off keeps the node's state with `notObserved`.
- **Counters** (C13), saturating and cleared only by `clearStats`, each with its last time: in `Stats`,
  `recoveriesStarted`, `recoveriesFailed` (`recoveries` stays the succeeded count), `rxOverflows`,
  `abortsSent` (client aborts with a positive TX report), `abortsReceived`, `resyncs`, plus last times for
  `busOffEvents` and `txExpired`; per node in `Health`, `abortsSent`, `abortsReceived` and `resyncs`.
- **Controller error counters** (C5): `TwaiAdapter::readErrorCounters` returns the controller state, TEC
  and REC from `twai_node_get_info`, the error-callback count and the arbitration-lost count, each with
  its change since the previous read and the read time. They are bus evidence only and never mark a node.
  IDF 5.5.5 has no separate bus-error count, hardware RX overrun count or bus-off count (TWAI SDK guide).
- Controller hardware retransmission (DEC-4) is documented as a link mechanism with no retry class, bounded
  only by the TX lifetime; single-shot transmission stays an option to evaluate on the bench.
- Contradicting traffic (retained-pair overflow, a frame without a multiplexer, an unexpected frame
  after a reopening) stops reuse on that route under either accepted setting (`Health::reuseStopped`,
  `Stats::reuseStopped`, a `RESYNC` diagnostic). On a reopened route a waiting request then ends
  `CORRELATION_LOST`. Only the explicit `reacceptReuse` resumes it.
- **Contract change, stops before repair:** a pending best-effort stop drops an unsent cleanup abort on
  its channel (it settles nothing and is never sent) and cancels the owner's own marker on the node. An
  accepted best-effort stop ends the node's pending resync step, and no marker follows it. A route after
  a stop, a client abort or a failed automatic marker reopens only through an explicit marker: the new
  policy form of `admitDrainMarker`, whose premises the binding's policy states. The form that takes
  `SdoDrainPremises` remains for compatibility.
- TX lifetime: `setTxLifetime`, `txLifetimeUs`, default `DEFAULT_TX_LIFETIME_US` = 100 ms from the SDK
  submission, `0` disables it. A frame with no final report within it is counted once (`Stats::txExpired`,
  `OwnerResources::txExpired`, a `TX_EXPIRED` diagnostic), stays possibly sent and is never resent. The
  interface then enters NO_LISTENER (`noListener`, `LISTENER` diagnostics): ordinary admission returns
  the new `BusAdmission::NO_LISTENER` with nothing sent, while urgent work, best-effort stops and
  explicit markers stay admissible. A received or ACKed frame ends it. `AxisSession` treats
  `NO_LISTENER` as a no-TX refusal for a held stop.
- `recover()` stays the one restart entry point for bus-off, receive overflow and TX expiry, single
  flight. `RecoveryCompletion::causes` and the `RECOVERY` diagnostic keep each cause. Nothing restarts
  by itself. New `DiagnosticKind` values `RESYNC`, `TX_EXPIRED` and `LISTENER`, and `ResyncStep`.
- Presence observations in `Health`: `lastResponseUs`, `lastHeartbeatUs`, `bootUps`, `lastBootUpUs`,
  `consecutiveNoResponse`, with `reusePolicy`, `resyncPending`, `acceptedCorrelation` and `noListener`.
  The owner decides nothing from them. `Stats` adds `markers`.
- `RetryClass` (`ActionOperation.h`): N `NOT_REPEATABLE` (default), R `REPEATABLE_READ`, W
  `IDEMPOTENT_SETTING`, M `MOTION_LIKE`, set on every prepared context. `classifyRead` with caller-owned
  `RepeatPermission` records promotes a named object for an application's policy without changing any
  `readEffect`; `repeatableReadEffect` names the two repeatable effects. `NmtTransfer::retryClass` is M,
  and `admitNmt` refuses any other value. The library never retries; a quick stop is reissued only as a
  new operation, which sends only `000B`.
- Shared console (Arduino, IDF, native): `reuse`, `reuse none|marker|nomarker`, `reuse budget QUEUE_US
  RESPONSE_US`, `reuse accept`, `txlifetime [US]` and `health link`. `stats` adds `markers`,
  `reuseStopped` and `txExpired`, and `drv` adds `noListener` and `txExpired`. Traces add the new
  diagnostic kinds. Terminals add `retry_class` (`N`, `R`, `W`, `M`), and read terminals add
  `reuse_policy` and `accepted_correlation`. See the CLI contract (`docs/cli_contract.md`).
- S2 bench image (PONG `pdo=8`): three SDO channels (`CONFIG_MOTORCONTROLCAN_SDO_CHANNELS=3`; the library
  default stays 2). The `c` line names the reuse policy and TX lifetime. `L` link lines, `U` unplug watch
  (one `recover()` on expiry, bounded explicit marker probes), `y`/`z` explicit markers. The soak gains
  the optional `,RESPONSE_US,NODES,MARKER_MS` tail (`s2_soak.py --response-us --nodes --marker-ms`) with
  `SOAK_LINK` and `SOAK_ABSENT` lines, and position/relative lines an optional trigger response budget
  (`s2_bench.py --trigger-response-us`). The runners and `s2_evidence.py` parse the new lines.
- Console forms for the evidence classes, interface state and counters, each its own record within
  the 511-byte capacity: `health counts` (answered, error and miss totals, node abort and resync
  counters with their times), `stats times` (nine latest-event times) and `drv bus` (the board's
  controller error state, TEC, REC and error-callback counts with their changes, labelled
  `evidence:"bus"`; `available:false` without a board source, `unavailable` when the source refuses).
  `health` adds `notObserved` and `notObservedSinceUs`, `drv` adds `interface`, `receiveLost` and
  `offlineSinceUs`, and `stats` adds the positional `repair` array (recoveries started and failed,
  RX overflows, aborts sent and received, resyncs). Read terminals add the `evidence` letter (`A`,
  `E`, `N`, `L`), and the trace's `TERMINAL` records add `evidence`, `sdo_outcome` and `address`.
  The S2 bench `L` lines add the interface state, `offlineSince` and `receiveLost`, the node's
  `answered`, `errors`, `misses` and `notObserved`, and two lines, `LINK bus` (the same controller
  reading as `drv bus`, sharing its delta base) and `LINK counters`. Fixed: the bench image's
  `SoakTwaiTap` did not pass the new controller status read through to the adapter, so the bench
  would have reported TEC, REC and the error state unknown. The board's real readings are pending.

### Fewer fixed guards, more settable ones (2026-11-17)

- A checked stop (SUCCEEDED, completion OBSERVED) prepared after a move's start now clears that axis's move fence,
  in either completion order. `AxisSession::acknowledgeStandstill` lets the application clear the possible-motion
  fences on its own fresh standstill report (running clear, `606C` 0, read after the latest write). An unconfirmed
  best-effort `000B` still clears nothing.
- `AxisSession::requestStop` uses the freshest complete report it holds: the caller's, the latest motion cycle, or
  the other stop kind's last cycle. A quick stop after a finished HALT is therefore sequenced on the HALT's own
  cycle instead of the unconfirmed `000B` branch (bench HM3, 2026-11-16).
- The S2 bench's per-boot motion and settings caps are an optional guard, off by default (`BenchRoute::setCaps`,
  `RouteCaps::campaign()`). `s2_bench.py` keeps its campaign ledger but applies its caps only with
  `--motion-caps`.
- `s2_bench.py enable --released` starts from the drive's own fresh released report alone, with no stop-record
  directory.
- The firmware task stack is 16384 bytes (was 12288), and `check_stack.py` keeps the known chain within 8192.

### Paired two-axis arming on the S2 bench

- Add the attended paired armings `Ta` and `Te` (route protocol 16): one record
  reads and checks both nodes, then arms each axis exactly as its own `TY` or
  `TB` line would. A retained operation on either axis refuses both. No
  simultaneous or atomic motion is claimed.
- Print one `TRIAL_PAIR` summary instead of the paired record's dump, so neither
  the dump nor a second arming line delays the two axes' motion and stop
  replies. Keep the full record: `d` dumps it once the console's results are
  released, and `r` is refused until that dump.
- Move the image's T-line, console-activity and dump admission rules into
  `BenchConsole.h`. The native console suite drives these functions over a
  115200-baud and an output-blocked UART model.
- Extend `s2_bench_console.py` with `Ta`/`Te`, `d`, `wait ID`, `pause MS` and
  `release-all`. Two axes can then move together, with per-axis and group stops
  sent through the existing console lines.

### Independent motion and qualification audit

- Preserve the original velocity run's stop when a queued, unsent rate change
  loses its time budget or fresh observation; actual provenance invalidation
  remains distinct.
- Check experimental change arming and campaign capacity on the operation's
  axis, independently of the current console selection.
- Validate NMT experiment summaries against their original stage bounds, raw
  transmissions, heartbeat evidence and complete post-transition read cycle.
- Keep raw SYNC-watch traffic separate from valid fixture TPDO counts; RTR,
  extended and wrong-length target frames cannot satisfy qualification coverage.
- Correct prompt52's status to Partial for the missing initial ramp-change
  measurement; retain all existing firmware and hardware qualification limits.

### Extension qualification diagnostics

- Add a bounded compact RX watch and finite 10 ms SYNC runner with loss,
  receive-bound and cached processing-time evidence. Wire timing and same-cycle
  PDO identity remain separate qualification gates.
- Drain up to 64 output bytes per S2 compact-watch turn after the ordinary
  CAN service. Keep normal output at 16 bytes, existing queue sizes and all
  nonblocking callbacks; report sustained output loss rather than hiding it.
- Preserve raw experiment operation/grant identity after typed work. Add
  hardware-failure regressions for continuation and SYNC capture accounting.
- Add the explicit slow-velocity NMT Stop/Pre-operational experiment without
  changing the run's deadline or treating NMT state as motor standstill.
- Allow fresh experimental console change arming without promoting firmware
  qualifications. Ordinary rearming closes the previous change permission.
- Accept reviewed esptool 4.13.0 alongside 4.12.0, retaining exact tool identity
  and rejecting mismatched flash output without replay.

### Independent axes and group stop

- Register multiple motion attachments and distinct owner producers; stop one
  logical axis or an explicit group while preserving every axis's result.
- Reserve per-axis stop and group output under ordinary console pressure. Keep
  bench arming evidence owned by each axis when the acquisition record is reused.
- Add a finite paired runner with shared durable effect caps, separate planned
  stops and retained processing-time trigger skew. It makes no synchrony claim.
- Add an explicit example wired-stop callback and optional startup cold-storage
  allocation with internal fallback. Hot owner/stop/driver storage stays internal.
- Reduce S2 example RAM through reviewed SDK settings, exclusive acquisition/route
  records and a tagged home/velocity context. Preserve contexts needed by stops.
- Keep controlword-only RPDO mapping, physical multi-axis tests and S3/PSRAM
  runtime qualification separately gated.

### Changes during finite motion

- Add explicit evidence-gated positive velocity changes without restarting the
  preparation-time duration or replacing the run's own stop.
- Add retained absolute set-point replacement, speed/ramp changes and original/
  replacement relation through the same owner. One replacement is outstanding;
  relative/reversed/zero/sign-changing requests remain refused.
- Add shared console change commands and finite S2 protocol14 m/p/v experiments,
  including disabled mode-display probes. Fake results never qualify firmware.
- Preserve actual controlword history after exact acknowledged typed parameter
  changes so the scheduled stop remains available. Keep original uncertainty
  when a replacement itself never transmits.
- Bound failed experimental changes by their original stop deadlines and retain
  partial effects, stale-evidence refusals and exact request/record correlation.

- Preserve falling-edge abort codes in terminal/cached console results. Fix
  duplicate bench END markers under growing RX tails and stale PDO experiment
  identities after motion, with native and physical regressions.

### Independent prompts 50 and 51 audit

- Preserve configured heartbeat/PDO dispatch during passive SYNC detection, so a
  boot-up cannot leave old queued work eligible to transmit.
- Reject stale helper time before SYNC cancellation or terminal consumption;
  retain the actual owner request until a timely cancellation retires it.
- Correct the prompt50 sibling dirty-state report and the unsupported inference
  that missing EDS producer objects prove a drive cannot produce SYNC.

### Finite host SYNC and conditional TPDO type

- Add a pure fixed-origin finite SYNC schedule, independent owner capacity,
  final controller TX results and explicit disarm/conflict resolution.
- Carry SYNC through the existing TWAI path after urgent work, with queued
  retirement, immutable terminal outcomes and no replay after recovery.
- Add shared finite console commands and the isolated TPDO1 type1/255 setting,
  exact readback and retained partial effects. Existing typed communication
  reads cover the requested SYNC/PDO objects.
- Parse interleaved shared-console records in offline S2 evidence using the
  common JSONL rules, without treating console terminals as device evidence.
- Keep same-cycle sample provenance and buffered RPDO starts gated by Q27/Q28;
  correct the assumption that an asynchronous controlword clears a pending RPDO.

### Independent software-candidate review

- Quote relative CMake `-D` path arguments so the README works in PowerShell.
  Package checks now run the actual documented shell commands and verify the
  isolated install and consumer paths before accepting them.
- Correct fault-clear evidence citations, counts and observation ordering:
  retain the initial failed trial separately from later attempts and distinguish
  action evidence from later released-state reads. No runtime behavior or
  firmware qualification changed.
- Reconcile current coverage, single-library build guidance and inherited gaps
  in the final software-candidate handoff. Hardware qualification remains partial.

### Soak capture validation and finite waits

- Reject a soak capture whose recorded request bytes, duration, read interval,
  summary interval, read set or image revision disagree with its admitted plan.
  A matching trial number alone no longer makes a different workload pass.
- Preserve captures without optional historical request metadata and retain
  incomplete/failed evidence separately. This changes host validation only;
  firmware behavior and physical qualification are unchanged.
- Check periodic/final measurement vector shapes and settled final counter
  consistency. Retained diagnostic loss cannot become successful complete evidence.
- Reject invalid reconnect/keepalive timing before opening a port, and keep port
  enumeration and later admission within the finite campaign budget.

### Public descriptor and package documentation

- Remove `LICHUAN_C::ObjectDescriptor.ownerPrompt`. Development ownership remains
  in the reviewed ledger. Remove field access and its positional argument from
  handwritten aggregates, and rebuild the library and consumers together; public
  structure layout/source compatibility changes even if padding masks a size change.
- Keep object values/access/gates unchanged. Generated public comments describe
  operation semantics rather than prompt numbers.
- Add a self-contained README consumer checked against the exported/relocated
  package, and complete the native read/move example with an explicit simulated
  stop. Exported guides now link excluded repository material through repository
  URLs; archive links and README snippets are verified during package checks.
- Correct stale capacity, platform, profile and speed/physical-evidence claims.
  Candidate documentation keeps firmware and physical qualification gates explicit.

### Failure and load evidence (prompt48, 2026-11-15)

- Require settled soak endings and complete final measurements in the offline
  checker. Reject an early duration end and an old periodic summary after an
  observed stop; retain missing measurements and failed outcomes distinctly.
- Add regression cases from retained firmware records and realistic final
  summaries to the fake serial runner. Existing captures remain immutable.
- Correct the UART accounting interleaving hint for unnumbered soak command
  replies. Preserve every measured byte difference and failure exit status.
- Record finite two-node read and console-pressure campaigns on the current S2
  image, including one unresolved 64-byte serial capture loss and its clean
  deliberate repetition. Physical fault/restart and OL86-C/CL57-C/OL57-C qualification remain
  pending; no drive capability or timing guarantee is inferred from these runs.

### Finite bench evidence (prompt47, 2026-11-15)

- Add explicit raw tracing to finite Python campaigns and retain bounded trailing
  records after `debug off`. Observed trace loss fails the requested capture while
  preserving the workload result and any earlier failure.
- Copy burst diagnostics into a fixed 80-record application buffer independently
  of console output pressure. Keep one ordinary reply slot available, report
  local drops separately from owner overwrites, and drain copied records after off.
- Compare one optional SDK version prefix symmetrically during flashed-image
  checks; revision/dirty suffixes and all other identity fields remain exact.
- Allocate the S2 bench console's largest block first after a measured fragmented
  heap refusal. Partial allocation still frees all unconstructed blocks.
- Size the trace buffer for both S2 axis contexts and refine the finite velocity
  record reservation across running, early stop and the existing explicit fallback.
  Runtime timing, stop deadlines and the 128-terminal cap are unchanged.
- Increase the full verifier's aggregate hang guard to cover the measured suite;
  individual test limits and checks are unchanged.
- Retain current-image two-node acquisition and one finite +30 rpm/quick-stop
  experiment per node, including exact traffic and unchanged qualification gates.
  Prompt47 remains Partial for physical motion, electrical and homing evidence.

### Independent prompt46 audit (2026-11-15)

- Retire withdrawn example transfers against their original admitted identity
  after live binding changes, preserving correlation and uncertainty without
  admitting new work under stale facts.
- Reject example timestamps outside the documented monotonic domain before
  changing module, output or fake-owner storage.
- Strengthen operation evidence against wrong-family, unrelated CLI and false
  qualification claims; reconcile current conditional routes and ledger scopes.
- Exercise native protocol acknowledgement/completion without identifiable
  controller TX confirmation. N5/EPOS4 remain fixtures, with no new physical claim.

### Independent consumers and production contrasts (prompt46, 2026-11-15)

- Add a standalone installed-package module example with exact targets, supplied
  asynchronous evidence and retained typed outcomes, without FieldCore or a stack.
- Promote only exercised capability, ramp, width and service-evidence primitives;
  isolate remaining synthetic proof types and remove duplicate outcome definitions.
- Run N5/EPOS4 and other CAN protocol representation contrasts against production
  APIs, retaining wrapped-angle vectors and source/hardware limits.
- Add native/API/CLI/Python reconciliation with negative tests and active quick/full
  gates. Correct stale generated zero-action coverage through a separate conditional
  workflow facet; original source and physical qualification gates remain visible.
- Settle unsent example work at its deadline and reject fake-clock latency overflow.

### Public header and promptset corrections (2026-11-15)

- Expose the common discovery inventory through `MotorControlCAN.h`, with an
  umbrella-only consumer regression.
- Reconcile all 125 findings in the independent November 2 audit against current
  code and original sources. Correct stale implementation and execution guidance,
  the EPOS4 scale citation and the alleged power-up/enable contradiction.
- Make pending production contrasts, public descriptor cleanup and recovery
  prerequisites concrete in prompts 46, 49 and 55. No new device capability or
  hardware qualification is claimed.

### Adversarial ownership and motion integration (prompt 45, 2026-11-15)

- Mark an admitted best-effort stop UNKNOWN with possible effects until the owner
  proves it unsent. Late acknowledgements never qualify this path or rewrite the
  original uncertain move.
- Fence interrupted Python service, startup, write handoff and evidence while preserving
  the original exception and retained outcomes. Damaged framing cannot authorize
  scenario cleanup. Report excessive fixture nesting as a pre-I/O input error.
- Add cross-node event pressure, old-map PDO provenance, same-object late ACK,
  result exhaustion and interrupted session evidence regressions. Explicit common
  velocity vectors avoid sibling-default assumptions. Retain counterexamples and
  resource measurements in the prompt45 report; physical gates remain separate.

### Python client and campaign audit (prompts 43-44, 2026-11-15)

- Preserve pending-result admission and explicit release failures without erasing
  native terminals. Respect configured long waits with finite work bounds and
  reject requests whose deadline expires before handoff.
- Keep completed result retention independent of later commands' byte/turn budgets,
  while preserving bounded trailing-byte drainage and cached waits without I/O.
- Retain interrupted invocations and independent port/log close errors. Fence
  short or failed evidence writes, count complete limit notices and invalidate
  a passing session ZIP independently of failed summary remediation.
- Report summary finalization failure separately from the primary read outcome;
  publish completion only after successful closure and preserve failure exit codes.
- Add adversarial regressions through the actual client/session paths; keep
  no-replay, scenario-owned cleanup and physical qualification boundaries intact.

### Device and motion console audit (prompts 41-42, 2026-11-15)

- Reject capture collectors from a different application/owner before attachment.
  Active discovery now prepares reads on explicit targets without changing host selection.
- Preserve discovery cancellation/interface/deadline flags and typed settings/
  commissioning outcome/status details in terminal records and retained lookups.
  Correct result/release/cancel inventory descriptions and add console driver/control
  parity, pre-admission rejection and ownership regressions. Existing device gates remain.

### Finite Python campaigns and recorded sessions (prompt 44, 2026-11-14)

- Add named read-only, position, stop, finite velocity, homing and settings plans
  in `bench_scenarios.py`, the `bench_motion.py` entry and a position-only
  `bench_repeat.py` comparison of `write`/`verify` through ordinary moves. Plans
  remain hardware-independent; live actions require explicit route/version and
  supplied fixture provenance, with native qualification and Q20 gates unchanged.
- Add `bench_session.py` as the single port/Console/artifact owner, with exclusive
  summary/transcript/report reservations, bounded retained evidence and a
  deterministic report ZIP. Scenario-owned cleanup is a separate planned
  operation; failed or uncertain primary work remains failed even after cleanup.
  There is no reconnect, command replay or automatic save/restore. See
  [the runner guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/runners.md) and [scenario catalogue](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench_scenarios.md).
  Campaign hardware qualification remains pending.

### Disable voltage from a switched-on drive (backlog S21, 2026-11-13)

- The S2 bench `controlword` route (`TT`) also admits word `0000` alone from `6041` low bits `001` or `011`
  (never `111`), with `2100` running clear, `606C` 0 and the other unchanged conditions. Node 2 stayed switched on
  (`8033`, `2100=0001`, no alarm) after the velocity enable refused at word 7 in open loop (trial 5976): the clear
  needs an alarm, the stop refuses a stationary drive and the route needed low bits `000`. Line and protocol
  unchanged (13); every other word keeps the low bits `000` rule.
- Measured with it on node 2 (trial 5991): `0x0000` released `8033` to `8050`/`2100=0011`. The investigation of the
  enable-fault state is in `docs/reports/2026-11-13_enable_fault_state.md`; backlog S21, the fault guide, the
  afternoon report and the drive actions word 7 row are corrected (the `6064` step at word 7 is a counter switch, not
  the cause; only a power cycle cleared the state).

### Loop selector bench route (backlog S21, 2026-11-13)

- S2 bench protocol 13 (`PONG routes=13`): the `loop` route (`Tl`, lowercase because every capital is taken; runner
  `--command loop --value 0|1|2`) writes one volatile `2500` loop selector through `prepareControlSettings`, built
  as `subdivision`: fresh `CONTROL` and state reads, the one `2500` download with the library's readback, one more
  `CONTROL` read, and the configuration epoch before and after. The library's rules apply (no running, alarm or
  undocumented `2100` bit; closed loop only while `2501` reads nonzero), and the route also requires `2100` to
  report released. No `6040`, enable or save; settings class, three per node. Records add `TRIAL_CONTROL_GROUP`
  and `TRIAL_LOOP`, which `s2_evidence.py` reads. For backlog S21 (the enable-fault state); not run on hardware.

### Velocity reverse probe (prompt 59 item 4, 2026-11-13)

- `VelocityEvidence::reverseProbe`, admitted only under `VelocityGate::ATTENDED_EXPERIMENT`, admits a negative
  rate down to `-maximumReverseRpm` within the experiment's magnitude cap (60 rpm, or 6000 with `rangeProbe`) and
  writes `60FF` as its two's complement I32 (-6 is `23 FF 60 00 FA FF FF FF`). Positive rates are unchanged and zero
  stays refused. From the enable report on, before running is observed too, a `606C` against the command by more
  than `VELOCITY_REVERSE_PROBE_SIGN_MARGIN_RPM` (2 rpm) ends the run as `OBSERVATION_SCOPE` with its stop requested.
  `reverseQualified` stays a `MEASURED`-only claim; a probe run qualifies nothing, and Q03 stays open.
- S2 bench protocol 12 (`PONG routes=12`): the `TV` line's last field is the reverse probe (runner `--reverse`;
  `--rpm` stays the magnitude). `TRIAL_PLAN` ends in `reverse=` and `TRIAL_VELOCITY_EVIDENCE` in `reverseProbe=`;
  `request.json` and the send entry record the probe; `s2_evidence` parses the new fields. The runner refuses
  protocol 11 images.

### Alarm clear default: the controlword reset (2026-11-13)

- **Behavior change.** `prepareClearAlarm` and `AxisSession::requestClearAlarm` now default to
  `AlarmClearMethod::CONTROLWORD_BIT7` (`2B 40 60 00 80 00 00 00`, then `2B 40 60 00 00 00 00 00`)
  instead of `OBJECT_2301`, on the user's decision "Alarm clear - pick the best method" and the bench
  evidence of the same day ([report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-13_velocity_limits_and_fault_recovery.md)):
  on two CL86-C specimens of one firmware, `FF05` in mode 3 only, the controlword reset cleared the alarm
  and left the drive released (`6041=8050`, `2100=0011`) 11 of 11 times, while `2301` cleared it 8 of 9
  times but left `6041=8010`, `2100=0001`, which only a following `6040` = `0x0080` released, and once
  (`2201=51200`) the alarm came back right after. **Migration:** `OBJECT_2301` stays selectable, and a
  caller that relied on the default to write `2301` now names it. The console `alarm-clear`, which takes
  no options, and `ProbeMotion::requestAlarmClear` follow the new default; the S2 `clear-alarm` route
  still names its method. Under the default the acknowledged reset words become the session's latest
  controlword, ending at `0x0000`, which is no stop predecessor. Mode 1 clears, other alarms, firmwares
  and models stay unmeasured for either method ([fault clearing](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/fault_reference_actions.md#two-reset-methods)).

### S2 controlword experiment route, protocol 11 (2026-11-13)

- S2 bench route `controlword` (`TT<node>,<trial>,1,<word>,<cycles>,<interval>`, `PONG routes=11`): an
  attended single-word experiment for a drive that reports `6041` low bits `000` and that no other route
  admits (node 1 after trial 5323: `8010`/`0001`, unchanged by an NMT Reset Node). One fresh full read must
  show `6041` bits 0..2 clear, `2100` running clear, `606C` 0 and mode 0, 1, 3 or 6; then exactly one
  `2B 40 60 00 <lo> <hi> 00 00` of a reviewed word only (`0000`, `0006`, `000B`, `0080`; the runner, the
  firmware parser and the write all refuse `0007`, `000F`, `001F`, `010F` and every other word), 1..10
  STATUS/MONITORS/FEEDBACK cycles 100..2000 ms apart and one more full read. A read after the word that
  reports `6041` bit 1 or 2 or `606C` nonzero ends the route there (`why=enabled` or `velocity`), and
  `scripts/s2_bench.py --command controlword --word ...` prints an ALERT to use the cutoff and exits 4.
  Motion class, as every 6040 write. `TRIAL_CONTROLWORD` and `TRIAL_CONTROLWORD_CYCLE` are new record lines
  that `scripts/s2_evidence.py` parses and checks against the record. Nothing has been measured with it yet
  ([fault clearing](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/fault_reference_actions.md#completion-measured-2026-11-13)).

### Two alarm reset methods, the measured mode 3 completion and NMT reset experiments (2026-11-13)

- `AlarmClearMethod` and a defaulted last parameter of `prepareClearAlarm` (and
  `AxisSession::requestClearAlarm`): `OBJECT_2301`, the default and the earlier behavior (`2301`
  1, then 0; EN86 p18, EDS), or `CONTROLWORD_BIT7` (`6040` U16 `0x0080`, then `0x0000`; EN86/ZH86
  p15 and OP86 p13 "Alarm reset", `15->128` in ZH86 p12 and OP86 p10). Both share admission,
  cycles, completion, the one final ERRORS read and `valueOneMayRemain`; each second write waits
  for the first one's acknowledgement, and nothing else is written. `ActionContext::clearMethod`
  keeps the choice; an unknown method is `ActionError::ARGUMENT`. The controlword method has not
  run on a specimen.
- Mode 3 completion changed for both methods. Trial 5323 (node 1, 2026-11-13) cleared `FF05` with
  `2301` and then read `2100=0001`, `6041=8010`, `6061=3`, which the release-in-every-cycle rule
  ended `OBSERVATION_SCOPE`. A mode 3 cycle now completes with `6041` low bits `000`, `2100` alarm
  and running clear and `6041` bits 3 and 7 clear, the release either way; any switched-on low
  bits, running with the alarm clear or a mode change end it, and an alarm still reported keeps it
  polling. Running beside a cleared alarm, which the earlier rule accepted after a latched
  admission, now ends it. Mode 1 is unchanged. What `8010` beside `0001` means for torque is not
  established. See [fault clearing](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/fault_reference_actions.md#completion-measured-2026-11-13).
- S2 bench route protocol 10: the `clear-alarm` line ends in its method (`1` `2301`, `2`
  controlword); `scripts/s2_bench.py --method 2301|controlword` is required for it, and
  request.json and the send entry hold `clear_method`. `TRIAL_PLAN` gains `method=`, `TRIAL_CLEAR`
  the context's `method=`, and `scripts/s2_evidence.py` checks that one method runs through the
  request, the plan, the context, its kept writes and its download terminals.
- S2 PONG `pdo=5`: the `N` line takes `r` (NMT Reset Node, `0x81`) and `c` (Reset Communication,
  `0x82`), attended experiments that no other path sends. `scripts/s2_pdo.py` checks them as every
  `N`, refuses them on an older image or without a watch started before them, and `analyze` lists
  each under `nmt_resets` with the first boot-up frame printed after it. Nothing about either reset's
  effect on this drive is documented or measured.

### Alarm clear in mode 3 (2026-11-13)

- `prepareClearAlarm` also admits mode 3, as project policy: node 1 raised `FF05` in a mode 3
  run and read `2100=001D`, which the mode 1 rule refused, leaving only a power cycle. Mode 3
  needs `2100` released, and running either clear or latched beside the release with `606C`
  zero in the same read's FEEDBACK block. Completion now needs the admission's mode
  (`incident.modeRaw`); mode 3 cycles must keep the release. Writes are unchanged (`2301` 1,
  then 0), with no enable, controlword or mode write. Mode 1 is unchanged.
- The S2 `clear-alarm` route's read adds FEEDBACK, two more terminals; the line and protocol 9
  are unchanged. See [fault clearing](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/fault_reference_actions.md#mode-3-admission-project-policy-2026-11-13).

### Velocity range probe and subdivision setting (prompt 59 preparation, 2026-11-13)

- `VelocityEvidence::rangeProbe`, only under `VelocityGate::ATTENDED_EXPERIMENT`, raises the
  experiment's rate bound from 60 rpm to `VELOCITY_RANGE_PROBE_MAXIMUM_RPM` (6000 rpm) and
  refuses ramps under `VELOCITY_RANGE_PROBE_MINIMUM_RAMP_MS` (200 ms). Both are project policy;
  a probe run qualifies nothing. Any other gate with the flag is refused.
- Every velocity run now ends with its stop requested when an enable-report or running cycle
  reports `606C` above the command by more than a fifth plus `VELOCITY_OVERSPEED_MARGIN_RPM`
  (10 rpm). This is stricter than before for all gates.
- `prepareSubdivisionSettings` writes `2201` alone, 400..51200 (the range both manual claims
  admit), only while `2100` reports the drive released, with `2200` read back and never written,
  readback required and no save. The configuration generation advances as for every setting.
  When the drive applies the value and the resulting pulses per turn are unmeasured (Q04).
- S2 bench route protocol 9: the velocity line's range-probe flag (`--range-probe`) and the new
  `subdivision` route (`K`, `--value`), with record lines `TRIAL_DRIVER` and
  `TRIAL_SUBDIVISION`. The ledger gives `2201` a typed setting scope; host tests cover the
  boundaries, state rules, failed downloads and readbacks, and the over-speed stop.

### Configurable adapter capacity (prompt 53 item 1, 2026-11-12)

- The SDO channel count is no longer fixed at two. One adapter header,
  `adapters/canopennode/Capacity.h`, maps `MOTORCONTROLCAN_SDO_CHANNELS` (default 2),
  `MOTORCONTROLCAN_OWNER_REQUESTS` (max(6, channels + 4)), `MOTORCONTROLCAN_OWNER_PRODUCERS`
  (max(4, channels + 2)), `MOTORCONTROLCAN_PDO_ROUTES` (8) and
  `MOTORCONTROLCAN_DISCOVERY_TARGETS` (min(channels, 2)) into the adapter and example
  constants, checked by `static_assert`. The defaults keep today's layouts and sizes.
  `CanBusOwner::SEQUENCES` and `URGENT_REQUESTS`, `TwaiAdapter::TX_CAPACITY` and the
  `ProbeApp` sessions follow the channel count. The installed core is unchanged: it has no
  axis capacity.
- Set the values for the whole application build: CMake cache variables (PUBLIC definitions
  of `MotorControlCAN::CanopenNode`), the ESP-IDF menu `adapters/canopennode/Kconfig.capacity`
  that both firmware applications source, or PlatformIO `build_flags`. A unit compiled with
  another set fails to link on GCC and Clang (`CapacityLinkTag`).
- Fixed the owner's in-flight index initializer, which was correct only for two channels: with
  more, the extra channels started as if slot 0 were active, and one channel did not compile.
- The console `discover` command accepts any configured slot; the plan size alone is bounded
  by `DiscoveryPlan::CAPACITY`, and larger scans run as several plans.
- New tests `capacity`, `capacity_n1`, `capacity_n8` and `capacity_n32` build the adapters and
  the shared application at each channel count, and `capacity_mismatch` requires a mixed build
  to fail to link. The owner's turn cost grows faster than the channel count (host: 4.7 us at
  8 channels, 183 us at 32, every slot queued); see the owner guide before relying on large
  counts. These are storage and scheduling checks on fakes, not drive, bus or timing evidence.
- The S2 bench keeps its two-drive fixture as `BENCH_NODES` (`BenchNodes.h`), so a build with
  more channels compiles it unchanged.

### Python Console and evidence primitives (prompt 43, 2026-11-12)

- Added a bounded reusable Python Console for the actual CAN JSONL schema,
  explicit identity/capability checks, retained request/operation correlation
  and poisoned sessions after framing loss or disconnect, without replay.
- Added pure exact evidence summaries, bounded transcripts and one explicit
  probe/typed-read invocation with required live fixture facts and optional
  `pyserial==3.5`. Plan and self-test modes need no serial dependency or hardware.
- Kept unknown firmware epochs, DEC-1/Q20 read gates and native uncertainty
  explicit. This increment adds host automation primitives; live campaigns and
  hardware qualification remain separate.

### Console on the bench and night soak (2026-11-11)

- `ProbeMotion::cancelNormal` now refuses while the retained ordinary work is a velocity
  run (`cancel` answers `not_cancellable`): withdrawing a running velocity removed its
  own due-time stop, so nothing was ever sent. Use `stop normal|fast`.
- The S2 bench image services the shared console on `@` lines, with the `o` premise
  command, ProbeDevice reads and per-node ProbeMotion over the bench's own sessions.
  Read-only arming routes `TY`, `TB` and `TX` hand prerequisites built exactly as the
  existing routes build them. A `T` refused by its first byte, or an `@` line hit by
  input loss, is discarded through its terminator instead of leaking bytes as commands.
- Bench tooling: `idf-s2-optak-console` firmware target and `probe-idf-optak-console`
  flash app; `scripts/s2_console.py` (shared-image console runner with JSONL checks);
  `scripts/s2_bench_console.py` (one-step bench console helper); `s2_bench.py
  --waiver-covers-motion` for an unattended waiver that explicitly covers enables and
  velocity runs.
- Bench `MODE_THREE` admits the latched release a moving quick stop leaves, as `MODE_ONE`
  and the velocity route already do. Night soak report: `docs/reports/2026-11-12_night_soak.md`.

### Motion console and platform parity (prompt42, 2026-11-11)

- Connected finite position/angle, velocity, home, enable and clear routes to the
  existing typed operations through one borrowed per-axis application attachment.
- Added explicit exact host speed/ramp/setup/scale intent without boot defaults;
  preserved INTEGER motor-rpm destination checks and single native quantization.
- Reserved normal-stop, fast-stop and host-recovery correlations, plus stop output,
  while retaining the original uncertain motion and all native stop components.
- Guarded cancellation/result release against replaced native contexts and followed
  owned configuration epochs without renewing old prerequisite observations.
- Registered adversarial native/JSONL tests, shared source inventories and isolated
  package consumers. Motor release, stored-only setup and unqualified firmware
  features remain visible gates; no hardware qualification is added.

### Typed device console (prompt 41, 2026-11-11)

- Added explicit typed uploads, existing-slot selection, finite discovery/monitoring,
  NMT intent and cached network/PDO/heartbeat/trace routes to the shared inventory.
- Added conditional typed driver/DI/control and recorded-configuration progression
  with native prerequisites, exact handoff checks, readback and retained partial effects.
- Connected externally prepared heartbeat, save/factory restore and exact TPDO1
  workflows with one-attempt outcomes, explicit grants and separate verification.
- Applied DEC-1 to complete ordinary read plans before admission. Unqualified
  groups, DO conflicts and unsupported tuning setters retain actionable gates.
- Streamed exact raw values, checked currentness, discovery findings and capture
  metadata before correlated retained terminals; preserved bounded backpressure.
- Fixed monitor sample ownership/deadlines, ordinary read withdrawal, pre-service
  discovery invalidation and inactive firmware recovery without hidden startup.
- Kept source/SDK/controller/firmware evidence and physical qualification separate.

### Shared local console (prompt 40, 2026-11-11)

- Added one shared bounded parser, implemented/gated inventory and explicit CAN
  JSONL schema for native, Arduino and IDF local routes. Wide exact values use
  decimal strings; asynchronous request and operation identities remain separate.
- Added cached diagnostics, explicit local cancel/recovery, retained lookup/release,
  host wiring declarations and public exact offline axis previews. No device
  read, setting, network or motion route is enabled by this increment.
- Added whole-line overflow rejection, reserved control output and callback-delivery
  checks before terminal release. Owner service continues under console pressure.
- Added native `--console-fake FILE`, isolated consumer and real-transcript tests.
  Default firmware shares the console; explicit smoke/bench hooks retain their own
  input protocol. No physical qualification is claimed.

### Bench round 12 on `e935f67`: repeatability on powered drives (2026-11-10)

- Four series, both nodes, 6, 30 and 60 rpm: three cycles each of an absolute move to +A and a relative move by -2A, between re-enables from the previous quick stop's release. All 23 completed arrivals landed exactly on target in counts, absolute and relative alike, with no drift; re-energize pulls 0 to -4 counts. `606C` read 5 to 7 while moving at a commanded 6 rpm. Persistence (prompt 39) was not tested: save and factory restore are outside this campaign's authorization. [Report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-10_bench_r12.md).

### Bench round 11 on `e935f67`: no resume after a re-enable, negative moves on both nodes (2026-11-10)

- Measured, drives powered, no power cycle: a re-enable from the latched release a moving quick stop left did **not** resume the interrupted move (node 1, 2201 to 2203: still at -2020 10 s later); the latch cleared at word 7 on both nodes with a -3 count pull. Negative relative (-3000, -4000 at 60 rpm) and absolute (-6000 at 45, -1000 at 60 rpm over 30,740 counts) moves completed exactly; HALT and quick stop while moving negative completed on both nodes with nearly identical counts; a rearm after a HALT did not resume (node 2, 2228). [Report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-10_bench_r11.md).

### Recorded-stop enable from the latched release; the route's own stop after word 15 (2026-11-10)

- **Changed:** `EnableStart::RELEASED_BY_RECORDED_STOP` also admits the latched release a moving quick stop leaves (mode 1, attended experiment): `2100` released with running set or clear and in place either way (alarm, soft limits, undocumented bits clear), `6041` bits 0..6 `0x50` (now required for every released start), `606C` 0. The latch (`2100` running, `6041` bit 14) may stay or clear in word 6's cycles and must be clear from word 7 on (cleared in trials 308 and 1742). `6064` repeats the start in word 6's cycles. Word 15 waits until two cycles after word 7 report `011` with the same `6064`. From word 15 on every cycle must repeat that `6064` with `606C` 0, otherwise `OBSERVATION_SCOPE` with a message telling the caller to stop: the drive retains the interrupted move's target, and whether words 6, 7 and 15 resume it is unmeasured. The in-place bit may not change. `NO_MOTION_WRITE_RECORDED` is unchanged.
- **Bench:** a start 2 `TE` line that fails by itself once word 15 may have reached the drive gets one route `QUICK_STOP` at once (1500 ms, cycles 500 ms, best effort to the same deadline). Every start 2 plan reserves it (31 terminals, 1500 ms), with no motion weight; `10000,800` is now refused as `capacity`, use `10000,1250`. Protocol stays `routes=8`. Runner `ALERT: node N MAY BE MOVING` and exit 4 when no stop left; `s2_evidence.py` accepts that stop work. S2 sizes unchanged. Tests: `enable_action`, `bench_route` (latched start, follow-up stop, lost word 15, latch kept, node 2 chain), runner and transcript; 13 mutants killed. Not run on hardware.

### Conditional persistence workflows (prompt 39, 2026-11-10)

- Added distinct typed save and factory-restore contexts: one explicit `2300`
  write, retained uncertain effects, fixed deadlines, no retry or hidden rearm.
- Added separately reviewed raw U16 `2300` acquisition and explicit readback
  reconciliation. Protocol success does not prove durable flash; independently
  evidenced power-cycle readback records only the three observed matching fields.
- Added application capture/re-application of recorded `6081/6083/6084` using the
  existing settings lifecycle, preserving the original record and partial failures.
  No rollback, guessed defaults or implicit persistence is provided.
- Added native owner/consumer coverage and commissioning guidance. Firmware
  saved scope, restart/rearm, factory effects and physical qualification stay open.

### Bench round 10 on `b3994b9`: negative position moves on powered drives (2026-11-10)

- Node 1, no power cycle: the released 3-to-1 mode change and the recorded-stop enable worked (re-energize pull +1 count); relative -2000 at 30 rpm `SUCCEEDED`, absolute -1000 at 60 rpm exact, HALT and quick stop while moving negative completed, and a rearm after the HALT did not resume the target (as on node 2). `606C` read -30 and -60 while moving negative (signed); the rate factor is 0.992 in both directions. Negative velocity stays excluded. [Report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-10_bench_r10.md).

### Mode 1 again on powered drives: released 3-to-1 change and a recorded-stop enable start (2026-11-10)

- **Added:** attended enable start `EnableStart::RELEASED_BY_RECORDED_STOP`. Under `EnableGate::ATTENDED_EXPERIMENT`, mode 1 only, from the released standstill a recorded stop left (`2100` released and in place, running and alarm clear, `6041` low bits 000, `606C` 0); the application states that it observed the stop's settlement and that nothing but one acknowledged `6060=1` was written since. Words 6, 7 and 15 run as before, except that `6041` bits 5 and 6 may change (`0x50` to `0x31`, trials 1782 and 308) and `6064` must repeat only in word 6's cycles: word 7 moves the position report to the drive's internal command, with no bound known. The record keeps `6064` before word 6 and for each word; success claims no position continuity. `NO_MOTION_WRITE_RECORDED` is unchanged.
- **Bench:** `mode1` (line unchanged) also starts from the released mode 3 standstill: a second full read, both reads released with `6041` bits 0..6 `0x50`, mode 3, `606C` 0, `1001`/`603F` 0 and the same `6064` (running latched admitted); one `6060=1`, never `6040`; cycles until `6061` reads 1. `enable` start 2 carries shaft 1 (FREE), read from the released report and never felt; the parser refuses HOLDING with it. Protocol stays `routes=8`. Runner `--released-by-recorded-stop RECORD`, exclusive with `--no-motion-write-recorded`, checks that RECORD is this node's settled quick stop and records the basis; refused with `--unattended-waiver` or a relayed shaft. S2 sizes unchanged. Tests: `enable_action`, `bench_route` (mode 3 to 1, enable, negative relative move, negative absolute position, refusals before any write), runner and transcript; 16 mutants killed. Not run on hardware.

### Bench `velocity-target` probe for the 60FF encoding (Q03, 2026-11-10)

- **Measured on hardware** (node 2, image `96896a8`): `60FF=3001`, above the documented 0..3000 rpm, was acknowledged and read back 3001, so the drive does not range-check at that bound; `-6` was therefore not sent, and `6` was restored. The encoding stays undecided; reverse stays blocked.
- **Added:** bench route `velocity-target` (`TF<node>,<trial>,1,<value>`, PONG `routes=8`). On a node whose two fresh full reads report the released mode 3 standstill (`2100` released, `6041` low bits 000, `606C` 0, `1001`/`603F` 0, the same `6064`; running latched admitted), it sends one expedited `60FF` download of a signed value -3000..3001 (two's complement) under its own grant; only after its acknowledgement one granted raw `60FF` upload and one more full read that must report the same standstill. An abort or lost reply ends the route at that terminal with its abort code kept. It never writes `6040`, `6060` or another object, never enables or retries, and refuses a fenced session. New record line `TRIAL_VELOCITY_TARGET`, checked by `s2_evidence.py`. Attended, three per node, no motion weight. `s2_bench.py --command velocity-target --value N`; the runner now speaks only `routes=8`, every protocol 7 line unchanged. S2 `BenchRoute` 42688 to 42720 bytes. Tests: `bench_route` (writes, readbacks, abort, lost reply, 14 refusals, no 6040 ever), runner and transcript; seven mutants killed.

### Bench chain on `cb7941c` and `17df4a4` (2026-11-10)

- Velocity runs without power cycles on powered drives, one MCU boot per cycle: after the S18 changes, four runs in a row ending with a quick stop `SUCCEEDED` from the latched release on both nodes at 6, 15, 30 and 60 rpm. Measured: word 7 clears the latched running bit in mode 3 and re-energizing pulls the rotor to the drive's internal command (+12 to −6 counts, 0 after a power-up); a best-effort `000B` from the halted state released the drive; the rate is 0.992 times the command at every rate from 6 to 60 rpm. [Report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-10_bench_r9.md).

### Quick stop in mode 3, latched-release start, halted-state experiment stop (backlog S18, 2026-11-10)

- **Velocity window (S18):** the final-enable window compares `6064` with word 7's cycle, not the admission. On node 2 word 7 pulled the rotor from 8412 and 8419 to 8424 before any observation (trials 1742, 1762), so every run from a release failed at word 15's first cycle. Any change after word 7 still fails; no bound on the pull is claimed. In mode 3 word 7 cleared the running latch (1742).
- **Attended stop after an MCU restart:** `validateHaltedVelocityReport`. With `StopPolicy::attendedExperiment`, no controlword and no write by the session object in the boot, a QUICK_STOP from exactly `9437`/`0001` in mode 3 (`606C` 0 when read) takes the best-effort `000B` where the idle report would refuse; it never succeeds and clears no fence. Tests: library and owner (1742, 1762 replays; restart cases); seven mutants killed.
- **Velocity, quick stop in mode 3:** a QUICK_STOP that followed a running report now settles on a released standstill: the run's own stop when its latest cycle reported running, and one that `prepareStop` admits on a fresh running report after `000F`. It reads `6064`/`606C` from its first cycle and completes after two released cycles in a row with alarm clear, mode 3, `6041` low bits 000, `606C` 0 and `6064` unchanged; running latched is allowed (trials 1513 and 1607, reads 1514 and 1608). HALT, escalation, a stop on the run's `000F` alone and a five-field age budget are unchanged.
- **Velocity admission** accepts, in mode 3 only, the release a moving quick stop leaves: `2100` running latched with the release, low bits 000, `606C` 0. Word 6's cycle must repeat `6064`, and the latch must be clear from word 7's cycle on (fails with the S16 stop otherwise).
- **Attended experiment:** `validateHaltedVelocityQuickStop`/`prepareHaltedVelocityQuickStop` and `StopPolicy::attendedExperiment` allow one unqualified `000B` from a drive a velocity run's own HALT left at `9437`/`0001`, while that `010F` is still the latest word; it completes only on a released standstill and clears no fence (trial 1707 was refused without it).
- **Bench:** `checkVelocity` admits that latch, and attended `stop` lines set the flag. No line-grammar or protocol change. S2 `AxisSession` 35736 to 35744 bytes.
- Tests: `velocity_test`, `velocity_owner` (1513 and 1607 replays settle; a chained second run in one power-up), `bench_route` latched start; 13 mutants killed. Not run on hardware.

### Bench rounds 8 and 9 on `a3c5fa4` (2026-11-10)

- Velocity at 30 and 60 rpm on both nodes, each ended by HALT on one node and by quick stop on the other. The enable report came in the same window cycle at every rate (+0.728 s); `6064` rose 0.992 times the commanded rate at 6, 30 and 60 rpm alike. HALT in mode 3: halted in place 4.04 s later, still enabled, 60 and 121 counts of travel; both HALT runs `SUCCEEDED`. Quick stop in mode 3, first measured: released with running latched 28 ms later, under about 10 ms of travel; the runs end `OBSERVATION_SCOPE` by the library's design (backlog S18). The enables' shaft basis was read from the drive's power-up report at the user's request, not felt. [Report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-10_bench_r8.md).

### Bench round 7 on `a3c5fa4` (2026-11-10)

- S17 measured and the first complete velocity runs: on both nodes the mode 3 enable report came between 0.378 s and 0.728 s after word 15's acknowledgement; both ran at about 99 counts/s (5.95 rpm at 1000 counts per turn; `606C` read 5), counter-clockwise viewed facing the shaft end as the attendant watched, and both stopped with their own HALT at 1131 counts, reported halted (`9437`/`0001`). Node 2's run `SUCCEEDED` with no uncertainty; node 1's ended `DEADLINE` because its plan's 5000 ms interval left its stop one observation (procedure corrected to 4000/17000). The attendant described node 2 as "faster and quite sketchy" (not interpreted). [Report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-10_bench_r7.md).

### Final-enable report window for the attended velocity experiment (backlog S17, 2026-11-09)

- **Added:** `VelocityOptions::enableWindowUs` and `enableSpacingUs` (default 0: today's one-cycle rule), an application-bounded wait for the enable report after word 15, admitted only under `VelocityGate::ATTENDED_EXPERIMENT` and documented as the application's wait, not a device timing. Inside the window a cycle still showing word 7's exact report (mode 3, clean, low bits 011, not released, not running, `606C` 0, `6064` unchanged) schedules another one; any other report, and the last cycle the window admits, fails with the run's own stop as before (S16). The window counts in the setup budget and the observation bound. New context fields `enablePending`, `pendingFirst`, `pendingLast`, `enableReport`.
- **Bench:** every velocity run uses a 2000 ms window with cycles 300 ms apart, the attended experiment's chosen budget; the line grammar stays protocol 7. The record adds `TRIAL_VELOCITY_WINDOW` and samples `which=2..4`. The plan bound adds 42 terminals, so a 2000 ms interval with an 18000 ms deadline no longer fits; the procedure uses 12000/5000/15500 ms (118 terminals) and the duration floor is 11470 ms. `AxisSession` grows 35592 to 35736 bytes and `RouteWork` 8432 to 8448 on the S2.
- Tests: `velocity_test` admission, window, expiry and six contradiction cases; `velocity_owner` replays of the 1308 shape with the window (runs and settles) and to expiry (one HALT); `bench_route` window record and the old plan refused as capacity; runner bound tests. Eleven mutants killed. Host-tested only.

### Bench round 6 on `faffa22` (2026-11-09)

- S15 and S16 checked on hardware in one boot. S15: `K1` refused `reserved` after two history routes, `close-sessions` sent nothing (`tx` unchanged), then `K1` admitted with all 95 grants, and homing after `K` read all 29 objects before its intended `code=1 detail=3`. S16: node 1's velocity start again ended unconfirmed one cycle after word 15 (`8033`), and the run's own HALT left 58 ms after word 15; later reads found the drive enabled, halted and stationary. `1003:00=0` on both nodes with both fault LEDs reported off. The shaft was not watched during the velocity check. [Report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-09_bench_r6.md).

### Velocity stop after an unconfirmed final enable (backlog S16, 2026-11-09)

- **Fixed (safety, bench):** when a velocity run ends needing a stop with none of its own sent (`velocityNeedsStop()`, stop execution NOT_TRANSMITTED, for example after word 15's reply was lost), `BenchRoute` sends one fallback QUICK_STOP (best-effort `000B` allowed) before the record ends, except after a DRIVE_FAULT withdrawal. `s2_bench.py` prints `ALERT: node N MAY BE RUNNING: no stop left; use the cutoff` and exits 4 after any velocity record with `needs=1` (or `fenced=1`) in which no stop left. `s2_evidence.py` accepts only stop terminals after a failed one in a velocity record. Tests: `bench_route` fallback and 1009-shape cases plus a transcript record, runner alert tests; 11 mutants killed.
- **Fixed (safety):** in bench trial 1009 the run asked for its HALT after the first cycle following its acknowledged `000F` still read `6041=8033`, but `AxisSession::requestStop` refused it (an idle mode 3 report, `validateStop`, no HALT best effort) and the session ended the run `INVALIDATED` with nothing sent; the motor then ran until the user opened the drive-power cutoff. Now, once the run's `000F` is acknowledged and still the latest word, that stop leaves at once whatever the drive reports: `010F` or `000B`, once, within the run's deadline (`prepareVelocityStop`). The same applies to a later explicit `requestStop` while `velocityNeedsStop()` holds.
- **Changed:** such a stop is unqualified. `advanceVelocityStop` settles `needsStop` only after a running report, and a stop admitted on the `000F` alone never clears the fence.
- **Changed:** a requested stop that cannot be composed is recorded (`stopOutcome`, `stopOperation` 0, `interruption` NONE), and `velocityNeedsStop()` is the documented signal to act. While it holds, an idle report no longer refuses either stop path.
- **Added:** `validateVelocityStop`, `prepareVelocityStop`, `advanceVelocityStop(context, reason, now)`.
- **Measured:** the first cycle after word 15 read `8033` in all 13 retained records; mode 1 read `8437` about 850 to 880 ms after the acknowledgement. No wait was added (backlog S17).
- Tests: `velocity_owner` replays record 1009 value for value (it fails on the code that ran) and adds the lost, refused and cancelled variants; `velocity_test` library cases; seven mutants killed. `sizeof(AxisSession)` unchanged (35592 bytes on the S2). Not run on hardware.

### Bench session close and per-channel grants (backlog S15, 2026-11-09)

- **Added:** bench console `x` (`s2_bench.py --command close-sessions`): `BenchRoute::closeSessions` closes every open idle route `AxisSession` and returns its owner reservation, so `K`, `H` and the raw and PDO experiments can reserve that node again in the same MCU boot. It sends nothing on CAN and is no stop, release or disable. Refused with nothing changed (`SESSIONS refused reason=record|state|busy|configuration|none`) while any record is held, a session has work in flight or an unread result, local TX has not retired, or a counter zero's or home's configuration-epoch move is still owed. Closing drops each session's latest controlword (later `position`, `relative`, `move` and `rearm` refuse `control`, `home` refuses `code=1 detail=3`, as after an MCU restart); the stationary session objects and `BenchRoute` keep every fence, write history, trial identity and per-boot cap (`kept1`/`kept2`). PONG and the T-line grammar are unchanged (`routes=7`). The runner exits 0 on `SESSIONS closed`, 2 on `SESSIONS refused` and 1 otherwise.
- **Fixed:** after `K` or `H`, a route's first granted upload was refused (`why=grant`, homing's `2400` read, trials 903 to 906). Cause: the adapter grants an experiment only above the channel's last grant, in authorization and in operation identity, whichever producer drew it, and a route session's own operations started below `K`'s. Routes now raise their sessions above the channel's last granted operation at admission and draw grant identities above its last one; the image continues the `K` and `H` counters from the channel's last grant, and `K`/`H` refuse `reason=grant` before reserving anything when a request is not above it. The raw, `R`/`W`/`E`/`m` and `DeviceEvidence` experiments do not follow yet and still fail closed after a route in the same boot.
- **Added:** `SdoClient::lastExperiment`, a read-only report of a channel's last accepted experimental grant.
- Tests: `bench_route` (now with the K and H records on the same owner): close refusals and no frame sent, kept history and caps, a fault fence and an unconfirmed write kept across a close, an owed configuration move refused, K and H after a route and a close, home after K; runner tests for `close-sessions`; six mutants killed. Not yet run on hardware.

### Replays of the 2026-11-09 bench measurements

- Tests: literal replays of the retained captures through the real owner, `AxisSession` and bench code, value for value in captured order; no library change. `move_relative` tests 31 to 33: relative moves 825 and 1110, the HALT 832 and the quick stop 1109 from a moving `005F` with the other node observed, and node 2's base chain 828 to 830. `communication_bench`: `K` and `H` commissioning on both nodes, the pending-transition failure at its captured instants, and the 12:06Z refusals. `discovery_bench`: passive, probe and identity scans, with the captured `1018:00=5`. `bench_route`: home admissions 913, 915, 1107, 1108 and `mode3` 917. `pdo_watch`: heartbeat gaps of about 1.0008 s. Eleven mutants killed.
- **Fixed (test fake):** the move fake's HALT now clears `6041` bit 12 at the `010F` and keeps `2100` running for one more cycle (two with `haltReads`), as 832 and 828 reported, instead of clearing running at once.
- **Fixed (docs):** a heartbeat baseline refused with a running producer ends `detail=2` (the NMT premise is checked before the value), not `detail=6` as `docs/hardware_bench.md` predicted. Packet 8 and the round 2 report no longer call 146 node 1's halted position: 832 read it at `606C=5` just before the `010F`, and the HALT's cycles read no position.
- Records: the ledger's Q02, Q11, Q12, Q16, Q18 and Q21 evidence, `1017:00` and `2400:02..04` carry the 2026-11-09 measurements; every gate stays open. Guides: `position_parameters`, `stop_actions`, `commissioning`, `canopen_services`, `homing`, `velocity`.

### Attended velocity experiment scope (prompt 35, 2026-11-09)

- **Changed:** `VelocityGate::ATTENDED_EXPERIMENT` admits one finite mode 3 run whose start and stop it measures instead of claiming: `startQualified`, `stopQualified`, `modeChangeQualified` and `reverseQualified` must be false, the rate is at most `VELOCITY_EXPERIMENT_MAXIMUM_RPM` (60 rpm) and the duration at most `VELOCITY_EXPERIMENT_MAXIMUM_DURATION_US` (20 s), both project policy; every other preparation, timing, stop, uncertainty and fault check is unchanged. The context keeps the gate, so a run under it is never published as qualification. `CLOSED` stays the default and `MEASURED` still needs both facts.
- **Changed:** bench `velocity` (PONG `routes=7`): the `TV` line no longer carries the host's start and stop flags; the route opens the experiment from its attended flag and prints `gate=2 start=0 stop=0`. `s2_bench.py` speaks `routes=7` (older images are refused for every trial command), refuses `--start-qualified`/`--stop-qualified`, a rate over 60 rpm, a duration over 20000 ms and `--unattended-waiver` for velocity before sending, and records the scope in `request.json` and the send entry.
- Tests: `velocity`, `velocity_owner`, `bench_route` and its transcript, runner tests; ten mutants killed.

### Attended bench round on `627bb42` (2026-11-09)

- After a drive power cycle: heartbeat commissioning `1017` 0 to 1000 succeeded on both nodes with migration, readback and publication (S14 fixed on hardware); homing refused at its CLOSED gate after an enable on both nodes, zero downloads; a quick stop interrupted node 1's moving relative move from `005F` and released it at 259 with node 2 observed stationary; node 2's first production relative move with its own record 830 ended at exactly +200. Packet 8 complete. [Report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-09_bench_r4.md).

### Heartbeat commissioning migration fix (backlog S14, 2026-11-09)

- **Fixed:** on 2026-11-09 bench `H` wrote and got an acknowledgement for `1017=1000` on both nodes, then the owner refused the epoch migration and the write stayed uncertain. Cause: the `N` line's NMT transition was still pending, and `SdoClient::advanceConfiguration` refuses while it is; at producer time 0 nothing observes that transition before the `N` line's 5 s window ends. `H` had checked only ordinary SDO service, which the `D` probe after `N` provided. `H` now checks the migration's node premises at admission, before the baseline and before the write, and refuses with nothing sent (`reason=transition`, `service` or `configuration`), or ends `failure=13` with no write if a premise is lost after the baseline. Run `H` at least 5 s after `N`.
- **Added:** `SdoClient::configurationEligible`, which reports `advanceConfiguration`'s node premises (all but idleness) from the same code. `CanBusOwner::advanceConfiguration`, `prepareCommunication` and `prepareCommunicationConfirmation` now document the premise.
- **Changed:** bench `K` and `H` refuse with `reason=reserved` instead of `busy` while another holder keeps the axis's reservation; on the bench that is an open route session (S15). Tests: `communication_bench` (the hardware sequence reproduced over the real owner, adapter, `ProbeApp` and `DiscoveryBench`) and `nmt_services`; seven mutants killed. Not yet rerun on hardware.

### Bench round on `757f1cd`, unattended (2026-11-09)

- On hardware: the heap fix reserved all five blocks at boot and admitted both nodes' routes; discovery (passive, probe, identity, selection) and the 95 typed communication reads ran on both nodes; the homing admission reads ran and the library refused before any write; `6060=3` was accepted on released node 2.
- Found: the heartbeat commissioning's write is acknowledged and takes effect, but the owner refuses the epoch migration, so the record ends uncertain (backlog S14); route sessions and grant draws impose an ordering within one MCU boot (S15). The drives had not been power-cycled, so nothing was enabled or moved. [Report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-09_bench_r2.md).

### S2 bench integration of prompts 35-38, and the heap fix (2026-11-09)

- **Fixed:** at `8293b3e` a second node's route was refused `reason=memory`: `BenchRoute` (42624 bytes) plus two `AxisSession`s (35592 each) no longer fit the heap region after `.bss`. The raw, PDO, `D`, `K` and `H` collectors now share one 23688-byte arena instead of 46248 bytes of static DRAM, and the route, both sessions, the arena and the work block are reserved at boot, largest first. `M` prints the internal heap regions and `reserved=` (1f when all five were granted).
- Line commands (PONG `pdo=4`): `D<o|p|i>,<seconds>,<select>,<expect>` runs the prompt 37 `DiscoveryScan` over both configured nodes through the firmware's own app and owner, then the requested host selection, which sends nothing; `K<node>` reads all eighteen prompt 38 typed communication groups (95 uploads, one reviewed grant each, no write); `H<node>,1000` runs the guarded `1017:00` raw 0 to raw 1000 commissioning with exact baseline, epoch migration and readback, refused before anything is sent unless the node has ordinary service evidence (the owner's configuration migration needs it; an undocumented precondition recorded for the library).
- Routes (PONG `routes=6`): `mode3` (`TN`), one `6060=3` only on a drive reporting itself released and stationary in mode 0 or 1 on two fresh reads; `velocity` (`TV`), the library's finite velocity run from released mode 3 through `AxisSession::requestVelocity`, whose evidence comes only from the host line as an experiment scope; `home` (`TO`), the reads `requestHome` consumes and its refusal before any write with a CLOSED gate.
- `s2_pdo.py` gates `D`/`K`/`H` on `pdo=4`, holds and releases their records and checks their terminals; `s2_bench.py` speaks `routes=6`, checks the library's velocity minima before sending, and accepts `--relayed-power-up-shaft FREE|HOLDING` with `--relayed-shaft-source TEXT` for an enable under `--unattended-waiver`: an observation the user made and reported, stored as relayed, never inferred from the drive.
- Tests: `discovery_bench`, `communication_bench`, `bench_heap`, extended `bench_route` (mode3, velocity, home), runner and grammar tests; 31 mutants killed across both parts. Procedures: [velocity and homing](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/bench_closure_18_33/velocity_homing_procedure.md); plans for D/K/H in `docs/hardware_bench.md`.

### Packet 8 bench campaign (2026-11-09)

- Attended, after a drive power cycle, on image `18d6c2a`: node 1 relative -100 at 6 rpm ended at -100 (825); node 2 halted at 104, rearmed without resuming, then +200 ended at 304, so its relative base is `ACTUAL` (828-830); a HALT interrupted node 1's moving relative move from `005F` with node 2 observed stationary (832); a quick stop from node 2's stationary `005F` released it (833). 12 of 12 campaign admissions, every record as planned.
- Found: on HEAD `8293b3e` the S2 bench cannot allocate a second `AxisSession` (largest free block 34816 bytes after the first; the session is now about 35 KB), so node 2's route was refused `reason=memory` with nothing sent. Open; being fixed in the bench allocation.

### Explicit communication commissioning

- Added typed raw `2203` and all 88 PDO communication/mapping read rows, with
  complete atomic getters and exact per-upload review even on confirmed channels.
- Added one reviewed CL86-C heartbeat `1017` raw `0 → 1000` workflow with explicit
  confirmation, configuration withdrawal and retained ACK/abort/unknown effects.
  Node/route/bitrate changes, general remapping and persistence remain gated.
- Closed C-09's missing firmware notice path: ordinary downloads require an
  exact pending-work dispatcher; unrelated or missing guards refuse before enqueue.
  Existing raw/PDO experiments and motion callers retain their ordinary owner path.

### Explicit discovery and binding

- Added installed `Discovery.h` inventory/capability queries for the implemented
  Lichuan C family and checked `checkProbe` presence projection. Generic replies
  establish no exact model, firmware, motor/feedback or non-changing-read guarantee.
- Added bounded `DiscoveryScan` and native preview over the existing shared app,
  owner and permanent slots. Explicit probe/identity reads and passive observations
  retain outcomes, original provenance, uncertainty and final slot accounting.
- Fixed host selection accepting stale node epochs or different COB-IDs, and
  guarded discovery against deadline/reboot/stale passive-history promotion.
  Result release does not clear channel quarantine or trigger recovery.

### Conditional homing (prompt 36)

- Added method-specific `prepareHome`, `nextHome`, `advanceHome` and checked
  `getHomeReference`, explicit mode-6 enable/interrupt, retained uncertain effects
  and reference withdrawal through the existing owner. Physical capability gates
  remain closed until the exact firmware/method/fixture evidence exists.
- Added six typed raw homing reads, with source conflicts and Q20 acquisition
  gates retained, and reconciled earlier native coverage without hiding omissions.
- Added direct and owner tests; no physical homing qualification is claimed.
- Independent audit: homing admission and completion now require the selected
  status dialect to report not running as well as the monitor and velocity reads.
  Failed explicit best-effort stops remain recorded after a controller loss
  advances the node epoch, without clearing the interrupted home's uncertainty.

### Prompt 34/35 independent audit

- Finite velocity now keeps setup confirmations separate from its running-poll
  allowance. A valid duration at `maxPolls * pollIntervalUs` no longer stops
  early because enable/mode observations exhausted the budget.
- Added direct and real-owner regressions at the exact duration limit and
  corrected stale velocity support/read-coverage documentation. Firmware
  qualification gates remain unchanged.

### Packet 8 host part (2026-11-07)

- `scripts/s2_bench.py` refuses a `move` line whose `--deadline-ms` is 4550 or less before anything is sent or counted, and `--dry-run` prints it. The library refuses such a deadline (13 services at the routes' 100 + 250 ms budgets) only after the firmware has counted the line and its planned stop.
- New host regressions, no library change: a relative trigger whose reply is lost, then a stop; HALT and quick stop from an acknowledged `005F` beside a node that is only read; a counter zero after a completed relative move (`move_relative_test`); packet 8's planned boot replayed through the real routes (`bench_route_test` `testPacket8Plan`). The move rig's fake now zeroes `6064` on `2302` `0`, `1`, as trial 323 reported once.
- Runnable, dry-run-checked procedure for the attended motion cases: [packet 8 procedure](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/bench_closure_18_33/packet_8_procedure.md). Nothing was run on the bench.

### Packet 3 smoke check passed (2026-11-07)

- The shared OPTAK image at `3353ed2` passed `s2_smoke.py --reset-en`: passive line, ready line matching the upload record, one `G`, `start=ok`, `identity=ok` on nodes 1 and 2, `SMOKE done ... ignored=0`. The bench image was reflashed afterwards.

### Smoke runner: EN reset through the ESP-Prog-2 (2026-11-07)

- `scripts/s2_smoke.py --reset-en`: one EN pulse through RTS after the port is open, DTR held deasserted so the chip boots its application, then the usual wait for the passive and ready lines. Recorded in `request.json` (`reset: en_pulse`, `en_pulse`). Without the option the runner never moves DTR or RTS. Requested by the user so that the shared-image smoke check needs nobody at the EN button.

### Finite velocity (prompt 35)

- Added the conditional Lichuan finite velocity lifecycle, exact signed rpm
  preparation, fixed preparation-time duration, bounded polling and independent
  urgent-stop settlement through `AxisSession`. Closed firmware gates preserve
  unresolved startup, reverse and mode3 stop evidence.
- Added the mode3 DEC-8 `000F` running stop row without an enabling preamble;
  position-mode released/latched-running observations remain mode1-only.
- Added typed raw `60FF` readback with its general Q20 gate, and invalidation of
  retained motion-parameter observations after velocity/ramp writes.
- Added direct/real-owner native tests and an installed offline rate preview.
  No physical velocity trial or new firmware qualification is claimed.

### Wrapped-angle integration

- Added `prepareMoveAngle`, `validateMoveAngle` and `AxisSession::requestMoveAngle`
  through the existing finite position/owner lifecycle. Wrapped path/tie/frame,
  exact endpoint, quantization and frozen reference evidence remain inspectable.
- Added the offline `angle_preview`, installed-consumer coverage and N5/abstract
  servo contract vectors. These fixtures establish no additional driver support
  or physical angle qualification.
- Fixed `validateMoveAdmission` accepting an otherwise fresh target at its
  processing deadline; admission now refuses `now >= deadlineUs`.

### Bench continuation packet 4: bounded silent capture (2026-11-06)

- Bench firmware: `C<capture>,<seconds>,<frames>` starts one bounded receive capture (`SilentCapture`, 1..600 s, 1..128 stored frames); `C0` ends it early. Entry is refused unless the controller runs, nothing ordinary, urgent or NMT is queued or active, and every configured slot, the NMT handoff and the tap prove local TX retirement; unknown retirement refuses. The tap's new transmit gate (`SoakTwaiTap::closeTransmit`) then refuses every submission before the SDK as proved unsent, and only then is GPIO18 requested high. At the end the copies stop, S18 is requested low, and the gate opens only once the owner is idle and retired again; a controller fault or a refused GPIO request keeps it closed for the boot. Records `CAP_REC`, `CAP_TIME`, `CAP_LEVEL`, `CAP_CTRL`, `CAP_OWNER`, `CAP_IMAGE`, `CAP_F`, `END capture`, released with `r`. PONG reports `pdo=3` and `capture`; response buffers are 320 bytes; every GPIO18 request goes through `espSilentPin`.
- The controller stays in normal mode: the pinned SDK fixes listen-only at node creation, and the S2 bench build lacks its listen-only errata workaround (SDK evidence; two Kconfig sources added to `twai_sources.json`). A capture shows what the software refused and received, not that the S2 sent no ACK or error flag; physical silence needs an independent observer.
- `s2_pdo.py` runs `C` lines only on `pdo=3` images, holds the capture record until its own release line, checks its terminal, sends only `C0` when a plan stops while capturing, refuses `capture=1` images and lists captures per identifier in `analyze`; `s2_evidence.py` has a grammar row for every capture line.
- Tests: `silent_capture` (32 scenarios, including a systematic refused-send-path group), the `pdo_command` capture lines, runner and firmware-text fit tests; 16 mutants killed. Smoke on image `1805a77`: a 10 s capture stored 20 heartbeats with nothing submitted, TEC/REC 0, the gate reopened and a following identity read succeeded. [Packet 4 record](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/bench_closure_18_33/packet_4.md).

### Fix: firmware checker with an SDK inside the checkout (2026-11-06)

- `check_firmware.py`: the exact checkout-input check added in packet 3 counted ESP-IDF's own sources as unexpected checkout inputs when the SDK is installed inside the checkout, as CI does (`.build/esp-idf`); the IDF job failed on `4df97bc` and `f2c90ab`. The SDK and tool roots named by the build environment (`IDF_PATH`, `IDF_TOOLS_PATH`, `PLATFORMIO_CORE_DIR`) are now excluded by location; an extra checkout source still fails beside them (`firmware_build_contract`). The first fix (`980982a`) covered the exactness check only; the isolated component gate, which forbids every checkout file, then failed the same way (run 42252710418). `check_inputs` now takes the SDK roots explicitly (`sdk=`), and both its forbidden and its exactness checks exclude them.

### Bench round on image `f2c90ab` (2026-11-06)

- Packet 7 replay: `E2,100` and `E2,0` on node 2 succeeded with exact readback (19 terminals each, confirmed, no uncertainty); about 101 ms TPDO1 periods at raw 100 in Operational; node 1 unchanged.
- Packet 6 NMT boundary rerun with the admission time: the last TPDO1 frame 45.7 ms before Enter Pre-operational was admitted, none between admission and completion or after.
- Packet 5 regression: a soak begun 20 s after another drained `stale=4` observations and measured heartbeat gaps of at most 1.002 s.
- `s2_pdo.py`: plans are refused before anything is sent unless they hold one record at a time and each `r` expects the release line of the record it frees, as the firmware's admission conditions require. Two replay plans had stopped on exactly these errors.

### Bench continuation packet 7: typed TPDO1 event timer (2026-11-06)

- `PdoConfiguration.h`: `Tpdo1Transition` (`NONE`, `MAP3_TO_MAP2`, `EVENT_TIMER`), `Tpdo1EventTimerRaw {RAW_0, RAW_100}` and `Tpdo1ConfigurationRequest`. A request overload of `prepareTpdo1Configuration` adds `EVENT_TIMER`: one `1800:05` write between raw 0 and raw 100 in Pre-operational on CL86-C, with nine exact baseline reads before and nine exact reads after. The value is raw; no unit is established. OL86-C is refused with `UNSUPPORTED` before any work.
- `getTpdo1Configuration` gains an overload returning the confirmed literal. The context gains `request`, `confirmedStep`, `firstEffectStep` and `failedStep`. The map change is unchanged, and its layout is now validated at prepare.
- `examples/pdo_configuration_preview`: an offline native caller of `EVENT_TIMER` (raw 0 to 100 on node 2) using retained bench replies, with two refusals before any write. Built and run in the test tree and the relocated-install consumer.
- Bench firmware: `E<node>,<0|100>`, a `PDO_CONFIG admitted node= raw=` line, new PDO record fields (`node`, `transition`, `raw`, `lastStep`, `effectStep`, `failedStep`), PONG `pdo=2`. `PdoExperiment::beginWithServiceAge` restores the node's age policy when `m` or `E` is refused. Not yet flashed.
- Fix: after the configuration epoch advances, the harness withdraws the node's own TPDO1 route again (at its installed or an earlier epoch) and reads back strictly later, so a confirmed readback can be installed with `configurePdo`. Before, it never could, for the map experiment too.
- `s2_pdo.py` checks `E` terminals and refuses `E` on `pdo=1` images. [Packet 7 record](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/bench_closure_18_33/packet_7.md).

### Bench continuation packet 3: shared S2 firmware build and startup (2026-11-06)

- **Behavior change, startup:** a configured shared image (S3 and S2) now boots `INACTIVE`. `startProbeFirmware` runs `FirmwareProbe::prepare` (board check, then the configured transceiver silent level) before the console and never starts the controller; it previously called `begin` after the console and reported `RUNNING`. The only caller of the explicit `start` is an optional `FirmwareTurnHook` (`startProbeFirmware(config, hook)`), which no production entry passes.
- **API:** `FirmwareProbe::prepare`, `start` and `stop` (`begin` is prepare then start), with `prepared`, `started`, `stopped`, `stopConfirmed`, `retired`, `lastCheck`, `transceiver` and `services`. `FirmwareConfig::target` (`FirmwareTarget` UNSPECIFIED/ESP32S2/ESP32S3) selects the pin policy: `firmwareConsolePin` (S3 GPIO19/20, S2 GPIO43/44) replaces the unconditional GPIO19/20 refusal, and `firmwareSystemPin` refuses the MSPI flash bus GPIO26..32 on both targets and the S3 ROM boot-message pin GPIO43, for every role. `FirmwareBoard.h` checks these numbers against the pinned SDK constants. `checkFirmwareConfig` returns `FirmwareConfigCheck`: OK 0, NOT_CONFIGURED 1, MISSING_PIN 2, CONSOLE_PIN 3, SYSTEM_PIN 4, PIN_CONFLICT 5, SILENT_INCOMPLETE 6, INVALID_PLATFORM 7. `TransceiverConfig`, `SilentLevel` and the application-owned `SilentPin` callback (ESP-IDF: `espSilentPin()` in `EspTransceiverPin.cpp`, which latches the level before enabling the output) control a transceiver silent input; `TransceiverState` reports the requested level, never a measured bus.
- **API change:** `FirmwareBootStatus` moves from `EspProbeMain.h` to `FirmwareProbe.h` and is computed by the pure `firmwareStatus(firmware, platformReady)`. Values: NOT_STARTED 0, TASK_FAILED 1, PLATFORM_FAILED 2, CONFIGURATION_REQUIRED 3, CONFIGURATION_REJECTED 4, TRANSCEIVER_FAILED 5, INACTIVE 6, CONTROLLER_FAILED 7 (was 4), CONTROLLER_UNRETIRED 8, RUNNING 9 (was 5), STOPPED 10, STOP_FAILED 11, PROGRESSION_FAILED 12 (was 6). A refused silent level wins over a failed console. `CONTROLLER_UNRETIRED` means a refused start whose controller shutdown was also refused.
- Every path that leaves the controller closed for the boot (a refused prepare, a refused controller start or normal level, any stop including one before start, a progression failure) goes through one retirement: the owner is invalidated once at its last time and refuses new work, a confirmed shutdown is never repeated, and a refused one is repeated only by an explicit `stop`. A refused start now shuts the controller down at once instead of at `stop`. A `ProbeApp` read admitted before a refused start was never handed over; the application ends it with `cancelRead`.
- Builds: `check_firmware.py --target idf-s2` (shared S2 compile fixture, 4 MB DIO) and `idf-s2-optak` (`sdkconfig.optak_s2`: TX17, RX16, silent GPIO18 at level 1, 1 Mbit/s, plus the test-only smoke hook) join `all` and the IDF CI job. `--target arduino-s2` (PlatformIO `probe_cli_s2_compile`; `probe_cli_s2` for a board) reports `blocked`: the pinned Arduino esp32s2 libraries enable the UART0 console, which the S2 platform's exclusive-UART0 guard refuses; it is not part of `all`. Every gate now refuses any checkout source it did not expect and checks its target, cross compiler and reviewed resolved `sdkconfig` values, where a disabled option must appear as `is not set`; the `s2` and `component` gates gained these checks and `idf` asserts 8 MB flash.
- Test-only `FirmwareSmoke` (`CONFIG_MOTORCONTROLCAN_SMOKE_HOOK`): once per boot it prints `SMOKE ready <identity>` while passive; one `G` then starts the controller and runs one typed identity read on each of two nodes, and nothing more. The controller stays started at the normal level after `SMOKE done` until reset.
- Tools: `s2_flash.py --app probe-idf-optak-smoke` builds and checks the shared OPTAK smoke image before any write (the default bench image is unchanged); `scripts/s2_smoke.py` checks the passive boot and the ready line's identity against the upload record before sending its one `G` (`s2_smoke_contract`).
- Tests: `firmware_probe` (target pin policy, silent-input order and failures, owner invalidation on every closing path, unretired starts, smoke failures and console pressure), `esp_s2_probe_platform` (`espSilentPin`), `firmware_build_contract`. Host fakes and compile/link only; nothing in this entry ran on hardware. [Packet 3 record](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/bench_closure_18_33/packet_3.md).

### Bench continuation packet 5, part 2: comparison tool, reproduction and soak fix (2026-11-06)

- `scripts/s2_uart_compare.py`: offline comparison of an independent capture of the S2's UART TX (GPIO43) with the host's `rx.bin`, in one documented raw format with optional times CSV. It reports the first defensible divergence, deletions, insertions, replacements, reorders, missing tails and corrupt lines, and returns ambiguity or `unalignable` rather than a fabricated location. Input size, line count and time rows are bounded. Registered as `s2_uart_compare_contract`.
- Reproduction on image `e8b449d`, 20 min each, nothing changed but the read interval: at 200 ms no line was lost and every window balanced; at 20 ms 31 lines were lost and 23 windows came up 16 to 64 bytes short (1312 bytes), none long. Every missing byte had been accepted by the UART FIFO, so the loss is after `uart_tx_chars`: line, bridge, USB or host driver, not yet separated. Every CAN read succeeded in both runs.
- Bench soak fix: observation copies queued before `Soak::begin` (heartbeats, boot-ups, EMCYs from between soaks) are drained and counted as `SOAK_BEGIN stale=` (optional in the grammar), never measured as a heartbeat gap or reported as an event of the new soak. Found when a soak begun 40 s after the last one reported 38 to 39 s first heartbeat gaps. Not yet flashed.
- [Packet 5 record](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/bench_closure_18_33/packet_5.md); backlog H04 and a correction table in the 2026-11-05 stress report.

### Bench continuation packet 2: position admission and regression gaps (2026-11-06)

- `validateMoveAdmission(context, axis, reference, nowUs)` (`Position.h`): the move's nonmutating admission recheck. `noteMoveTransmission` and `AxisSession::preflight` both call it, with unchanged status and detail; `AxisSession::recheckMove` is removed.
- `AxisSession::preflight` takes the application's `driveFault` fact. One owner turn receives before it transmits, so an application's `Transport::beforeTransmit` must pass it while a node has an EMCY it has not yet handled that is, or may be, a fault. That node's queued enable, move and clear downloads are then refused unsent, and the action ends `DRIVE_FAULT`. A withdrawn enable's queued word is now refused at handover.
- `AxisSession::faultBlocked()`: once a move or an enable is withdrawn for a drive fault, `requestMove`, `requestMoveRelative`, `requestEnable` and `requestCounterZero` are refused for that session object's life; a stop and `requestClearAlarm` stay admissible, and a clear's success does not lift it.
- S2 bench: `BenchRoute`'s transmit hook passes the route's EMCY policy (a nonzero code is a fault) per node.
- Tests: two-node urgent stops beside queued, adapter-held and handed-off work; faults through real observation cycles and copied EMCYs at rearm; COMMANDED-basis contract tests (`move_commanded`); trial 706 replayed. The RS common-intent vectors are retained with their source revision and blob IDs, and an optional producer (`scripts/rs_move_vectors.py`) checks them. The test fake's `000B` from idle gives the captured `8050`/`0050`.
- [Packet 2 record](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/bench_closure_18_33/packet_2.md).

### Bench continuation packet 5, part 1: console byte accounting (2026-11-06)

- `ProbeIoStats::outputWritten`: the bytes `writeByte` accepted since construction, modulo 2^32. It wraps by design, unlike the saturating totals beside it.
- Bench firmware: `SOAK_CON` ends with `uartBytes=` and `queued=`, taken when the line is formatted (optional in the grammar); the soak line buffer grows from 416 to 448 bytes. Not yet flashed.
- `scripts/s2_console_account.py`: offline comparison, per pair of `SOAK_CON` lines, of the bytes the S2 admitted with the bytes the host received in `rx.bin`. A shortfall places the loss after UART FIFO acceptance without separating the line, bridge, USB and host driver. The native soak transcript must balance in every window (`s2_soak_transcript`); retained captures predate the counters and compare nothing.

### Bench continuation packet 6: PDO measurement record and runner fixes (2026-11-06)

- `scripts/s2_pdo.py`: the terminal check now follows the command letter, and every checked command (`N`, `R`, `W`, `h`, `j`, `3`, `4`) must name its exact admission and end lines, so a plan's expect text cannot loosen it. `q`, `w` and `m` are no longer offered in plans. A step may carry `require`, fail-closed predicates on the latest parsed record (for example a `NETWORK` state or a `RESULT` value), checked before it is sent. Sessions record the SHA-256 of the runner and parser and a tracked-files-only dirty state.
- Bench firmware: the NMT result line prints its admission time (`admitted=`, optional in the grammar), and `s2_pdo.py analyze` counts frames received between admission and TX completion as ambiguous. Not yet flashed.
- The [PDO stream report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-06_pdo_stream.md), device conflicts Q17/Q18 and backlog D15 are narrowed to the measured bounds after an independent review; the ledger's Q17 records the 2026-11-06 observations, regenerated; the [packet 6 record](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/bench_closure_18_33/packet_6.md) lists the deviations and holds the transition record for packet 7.

### Bench continuation packet 1: measured contracts reconciled (2026-11-06)

- **Behavior fix, `QUICK_STOP` standstill rule:** the rule completed on one cycle with `606C` zero after any cycle with `6064` unchanged, whatever that earlier cycle's `606C` was, although `Actions.h`, the stop guide and the 2026-11-04 entry below say two cycles in a row with `606C` zero. Both cycles must now read zero. Test `capturedQuickStopsDuringMoves` replays trials 713 (node 2, `2920479`) and 413 (node 1, `e7f28ac`) from their captures, which complete at their third cycle either way, and a `606C` pair {5, 0} at an unchanged `6064`, which completed early without the fix.
- **Bench runner:** the enable's power-up shaft question now offers `UNOBSERVED`, which refuses the enable before anything is sent. On 2026-11-05 (trials 704, 712) `HOLDING` was typed into that field from the drives' start reports with nobody at the shaft, and on 2026-11-03 (trial 108) it was relayed with no observation of that power-up; each passed the library guard that exists for that observation, and a `NOTE.txt` beside each trial records it. Retained records are unchanged.
- Correction to the 2026-11-03 entry below: "after this quick stop the drive holds no torque" rests on drive reports (`2100` released, `6041` low bits `000`); torque was not observed in those unattended trials.
- Maintained summaries, guides and Doxygen comments now match the retained records of 2026-11-03 to 2026-11-05: the `2202` writes, the `60FE` readback, the enables and moves that ran, and stop claims narrowed to the tested modes, predecessors, rates and specimens. Historical reports carry dated corrections ([packet 1](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/bench_closure_18_33/packet_1.md)).

### Bench continuation prompts for remaining 18-33 scope (2026-11-06)

- Add eight execution packets under `docs/prompts/bench_closure_18_33/` for measured-contract reconciliation, position regressions, shared S2 builds, passive capture, console-loss diagnostics, PDO measurement/typed integration and finite motion/stop cases. Each names existing code, evidence, checks, delegation and commit/sync requirements.
- Separate already implemented typed reads/settings from remaining device facts, phase-current/output measurements, independent UART/CAN capture and release/alarm prerequisites. Reuse the new PDO tooling and keep current specimen observations distinct from general firmware qualification. These are unexecuted assignments, not newly implemented or qualified library features.

### Bench PDO stream sessions: NMT, watch, PDO records and TPDO timing writes (2026-11-06)

- The S2 bench firmware takes four console lines (`examples/s2_bench/PdoCommand.h`): `N<node>,<o|p|s>` sends one addressed NMT Start, Enter Pre-operational or Stop through `CanBusOwner::admitNmt`; `P<seconds>` watches received frames for up to 600 s and `P0` ends the watch; `R<node>,<t|r>,<set>` reads one PDO set's communication and mapping records; `W<node>,<set>,<sub>,<baseline>,<value>` changes one TPDO communication entry after an exact read equal to the baseline, then reads it back. `q` and `w` share the NMT path, unchanged. `PONG` gains `pdo=1 watch=`; the route protocol stays 5.
- `SoakTwaiTap` can copy every received frame into a borrowed 32-frame ring without taking it from the owner (`copyReceives`, `takeReceived`); it is off by default, so the soak is unchanged. `PdoWatch` (heap-placed by the firmware, 5,160 bytes on the host build) keeps per-ID counts, gap statistics and data changes and prints numbered `PDOW_*` lines. `RawEvidence` gains the `PDO_RECORD` (nine uploads) and `PDO_COMM_WRITE` (exact read, write, readback) inventories; a PDO write leaves the adapter's producer facts alone, and a download's correlation now compares every byte.
- `scripts/s2_pdo.py` runs a JSON plan of these lines in one capture and analyzes it offline; `s2_evidence.py` parses every new line. Tests: `pdo_command_test`, `pdo_watch_test`, `raw_evidence_test`, `s2_pdo_test.py`, which also parses every retained session.
- Run on both specimens on 2026-11-06 ([report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-06_pdo_stream.md)). Two defects found there are fixed: the watch now holds its lines while a record dump, a network listing or an NMT result waits (`56e12ae`; a 10 ms stream had starved a write record's dump for 15 s), and the runner ends a plan on any failed firmware terminal, parsed for the step's node and command, not only on a refusal (`05fd03e`). Plans may also run the `3`/`4` identity reads.

### Measured two-byte array counts `607D:00` and `60FE:00` (2026-11-04 bench)

- Add `ReadOptions::countWidths` (`CountWidths::DECLARED_U8` by default, `MEASURED_U16`). The EDS declares both counts RO U8; on 2026-11-04 both CL86-C specimens, one firmware identity, answered each with an expedited two-byte 0 (`4B 7D 60 00 00 00 00 00`, `4B FE 60 00 00 00 00 00`; trials 303, 304, 313, 315). The default typed read then ended in client abort `06070010`, which left the route unresolved and blocked packet 12 T1/T2 and the packet 13 P1 I/O command group. `MEASURED_U16` is an explicit caller choice for `DRIVER_SOFT_LIMITS` and `IO_OUTPUT_COMMAND` reads only; a one-byte reply then fails. Nothing detects the width, no other object's width changes, and the default stays byte-for-byte as before. Every other read kind, the observing actions (`stopOptionsValid`, `prepareStop`, `prepareEscalation`, `prepareEnable`, `prepareClearAlarm`, `prepareSetDevicePosition`) and the moves refuse `MEASURED_U16` at admission, as for `identityWidths`; `AxisSession::requestStop` ignores it, and `prepareBestEffortStop`, which reads nothing, takes only its budgets. `prepareSoftLimitSettings` uses the caller's options for its readback.
- **API change:** `DriverObservation::softLimitEntries` and `IoObservation::outputEntries` are now `uint16_t`, so a two-byte count is kept as read, and the new `softLimitEntriesWidth`/`outputEntriesWidth` report the reply bytes. The count stays raw: 0 is not evidence of an empty array and bounds nothing; its meaning is unresolved.
- The bench firmware's `settings-2202` route (its `SOFT_LIMITS` read and the transaction's readback) and the `readiness-io` route's `IO_OUTPUT_COMMAND` read select `MEASURED_U16`; no record line changes, so the route protocol stays 5. The ledger records the measurement in each entry's value policy and in `semantic_review.count_width_binding`; the EDS is unchanged ([device conflicts](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/device_conflicts.md)). Host tests use the literal replies; not yet run on hardware.

### Settings, I/O, counter, alarm and two-node bench routes (route protocol 5)

- `settings-2202` (`TD`, packet 12 T1/T2) writes 2202 code 0 or 1 through `prepareSoftLimitSettings` after fresh SOFT_LIMITS and STATUS+MONITORS reads, with readback; an unchanged code sends nothing. `io-di3` (`TJ`, packet 13 P2/P3) changes exactly one thing through `prepareIoSettings`: DI3's function `2400:05` between 0 and 7 (USER0), or polarity bit 3 of `2400:01`, each refused unless the prior readback holds the state the case names, then reads `2101` and `60FD` once. Both are attended state-changing routes with their own cap, counted in the ledger as settings, not motion. After the write the route reopens the session on the new configuration epoch.
- `counter-zero` (`TZ`, packet 18) and `clear-alarm` (`TC`, packet 17) call `AxisSession::requestCounterZero` and `requestClearAlarm`; `TC` refuses unless a fresh read reports an alarm. `move` takes an observer node (packet 22 step 6): the other node, which must read stationary, is read through its own route at the move's interval and never written; every `RESULT` carries `node=`, and TX traffic carries `txc=`.
- No route read or write starts once less than queue plus response remains before its operation deadline or the route cutoff; the route then ends at that boundary with nothing in flight. A `000B` is exempt.
- `s2_evidence.py` matches a client-abort cleanup frame to its own TX report, so the 2026-11-04 `60FE:00` width aborts replay as `failed-evidence` instead of `inconsistent`. A route ended while an observer request was in flight could never release its record; that request now settles at the terminal, and a regression fails without the fix.

### Bench routes for the remaining stop, enable and relative experiments (route protocol 4)

- New attended routes, each with its own motion case: `released-quick` (`TQ`, packet 16 step 3) writes `000B` once to a drive whose two fresh reads show it released, low bits `000`, mode 1, no alarm and `606C` zero, with no known predecessor required; `word67` (`TW`, packet 15) writes `0006`, checks low bits `001`, then `0007`, and records 6064 and 606C after each, never writing another word; `relative` (`TL`, packet 21) is `position` with the signed displacement in `607A` and the `005F` trigger, and `TRIAL_BASE` records the 607A read before the writes and the last acknowledged 607A the firmware knows for that node. A `2100` running bit is admitted in the released routes only when two reads show the same 6064.
- `rearm` (`TR`) now names its predecessor: the `001F` of a finished `position`, the acknowledged `010F` of that record's planned HALT, or the `005F` of a finished `relative`; the old line is refused. `move` (`TG`) takes a relative base, 0 absolute, 1 `ACTUAL`, 2 `COMMANDED`, and calls `AxisSession::requestMoveRelative` with that base and a per-node witness.
- Every stop a route requests uses an age cap of seven fields, so a quick stop can take the new standstill rule, and the record bounds count seven fields per stop cycle. `PONG routes=4`; the runner refuses an older image, and computes each plan's terminal and duration bounds before opening the port, so an over-capacity plan is neither sent nor counted.
- `bench_route_test`, `s2_bench_test.py` and `s2_evidence_test.py` cover each check and refusal; the transcript replays all 21 route records. Not run on hardware yet.

### `AxisSession` calls the alarm clear and the counter clear (backlog S12)

- `AxisSession::requestClearAlarm(state, options, deadlineUs, nowUs)` and `requestCounterZero(state, nativePosition, axis, reference, options, deadlineUs, nowUs)` are the first application callers of `prepareClearAlarm` (`2301` `1, 0`) and `prepareSetDevicePosition` (`2302` `0, 1, 0`). They run on the session's reservation through the ordinary owner path and share one context, read with `clearAction()`. `cancelClear` withdraws one locally, with `CANCELLED` or an application-routed `DRIVE_FAULT`; the session keeps no EMCY. A nonzero `nativePosition` is still `UNSUPPORTED` before any other check. No specimen has run either clear; this is fake-owner evidence only, and no bench route calls them yet.
- A stop request ends an active clear first, even when the stop itself is refused. A write the owner has not handed over is cancelled, a request in flight settles into the context as evidence, and `preflight()` refuses a withdrawn clear's write at handover. No write is sent twice.
- `clearBlocked()`: a clear that ends with `valueOneMayRemain` refuses every later request but a stop (both clears, `requestEnable`, `requestMove`, `requestMoveRelative`) for the session object's life, across result release, close and open, as MotorControl-RS `actionConflicts` does. An enable stays refused after any clear anyway, because the session has written.
- The counter clear's `1` withdraws the borrowed axis and witness when the session admits it, once. After the last acknowledgement, or after a definite failure that followed the `1`, the session itself moves its reservation to the new configuration epoch with `CanBusOwner::advanceConfiguration`. That withdraws nothing again, so an application's configuration observer finds the axis already advanced. An unresolved route never moves. A latest controlword from the old epoch is withdrawn.
- `sizeof(AxisSession)` on the pinned ESP32-S2 compiler grows from 23,576 to 28,784 bytes: one `ActionContext` (5,152 bytes), shared by both clears because they exclude each other, plus the clear's target and borrows. The bench firmware allocates one session per node from the internal heap; whether two now fit beside a soak is unmeasured.
- `axis_session_test` adds 11 scenarios, 73,024 to 103,644 checks over its plain and asynchronous runs. They assert exact wire bytes, with no enable, controlword, mode, target, save or resent write, for: success and a persisting alarm, nonzero and busy refusals, a stop in every phase with and without the `000B` branch, a lost `1` or final `0`, a rejected final `0`, the block across close and open and its absence on node 2, a routed fault, a refused notice and an owner closure.

### No observation read at an action's deadline; quick stop completes on standstill (2026-11-04 bench)

- **Contract change, actions and moves:** `nextAction` and `nextMove` no longer yield a new observation read once one exchange's queue and response budgets no longer fit before the deadline. On 2026-11-04 (trial 213) a quick stop's last read began 6 ms before the stop's 2 s deadline and was cut there with its request possibly sent. That left node 2's SDO route unresolved until an MCU restart (Q18). The action or move now ends at its deadline with nothing in flight, and the route takes new work. Commands, downloads, plain reads and settings keep their own cutoff. Tests `lateObservationIsHeldBack` (stop, real owner) and `lateReadIsHeldBack` (move) fail without the fix. `runningPollingAndDeadline` and `nearMaximumTimeAndBackwardCalls` now give their cycles room for the 200 us exchange budget. In `evidence_timeline_test`, the action-observation budget-against-cutoff timeline, which can no longer arise, is replaced by `actionObservationHeldBack`.
- **Contract change, `QUICK_STOP`:** after `000B` during a 30 rpm move (trial 213) the drive released the motor at once and it stopped within about 10 pulses, but `2100` kept running set (`0x0014`) with `6041=4050`, minutes later too, so the stop could never see "not running". When a quick-stop cycle reads released, low bits `000` and running, and `maximumAgeUs` covers seven fields, the new `ActionContext::standstillObserving` is set. Every later cycle then also reads `6064` and `606C`, and two cycles in a row with `606C` zero and `6064` unchanged complete the stop as `OBSERVED`. With a five-field age the rule is not offered. A `HALT` with a release is still outside its scope. Test `latchedRunningQuickStopCompletesOnStandstill` fails without the rule. See the [stop guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/stop_actions.md).

### Soak records survive a lasting bus fault (2026-11-03 A/B soak)

- In the first A/B soak run, both drives stopped acknowledging at 18:13:49 UTC. From then on, `twaiErrors` changed on every pass, and each change raised its own `SOAK_ANOM`: 511,995 lines in run A and 997,649 in run B. With the event queue never empty, no summary printed for 1.5 h in A and 3 h in B. The first bus anomaly's trace dump was never closed, and run B's 86 MB capture was too large to replay. A value or counter signal now raises at most one anomaly per summary window, at its first change in the window. Its other changes stay in its rate-limited `SOAK_TR` chain and in the summary's cumulative counters. Test `testLastingBusFaultKeepsSummaries` fails without the fix.
- At the end of both runs, `SOAK_CON` was longer than the soak's 240-byte line buffer and printed as `OUTPUT_FORMAT_ERROR`. The buffer is now 416 bytes, and `ProbePlatform::OUTPUT_CAPACITY` is 512 bytes, up from 256, so every soak line fits whole with each field at its type's maximum (SOAK_CON can reach 401 bytes). A static assertion ties the two sizes together. Test `test_every_soak_line_fits_its_buffer_at_type_maxima` computes each format's widest output and fails at 240. Needs a reflash.
- Bench evidence: the first measured no-ACK on this fixture, after both drives stopped acknowledging at 18:13:49 UTC for an unobserved reason. One SDO request retried for 4.9 h at about 7,250 `ack_err` per second, with TEC held at 128, REC at 0 and no bus-off. Every request for the other node timed out before transmission. The A/B runs' oversized files are stored losslessly as xz, with the original hashes in each run's `COMPRESSED.json`. See the [unattended report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-03_unattended_bench.md) and the [SDK guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/adapters/twai_sdk.md#retransmission-consequences-dec-4).
- `s2_evidence_test.py` lists `20261103T1642Z-s2-ping-b` with the other retained pings that the booting S2 never answered. Retaining that ping in `065b23e` had broken `s2_evidence_contract`.

### Quick stop completes on the measured release; unattended bench runs (2026-11-03)

- **Contract change:** a `QUICK_STOP` cycle that reads `2100` released, not running and no alarm, with `6041` low bits `000` in mode 1, now ends `OBSERVED`, and `monitorObservation` keeps the released bit: after this quick stop the drive holds no torque. Before, every released report ended a stop `OBSERVATION_SCOPE`, so a quick stop could never complete on these drives. A released report with low bits `000` that still shows running now keeps the quick stop polling. A `HALT` still ends outside its scope on any release, as does a quick stop whose released report has a low bit set or an alarm. Test `quickStopReleaseIsTheMeasuredTerminal` replays trials 124 and 126 and five neighboring reports, and fails without the fix. **Not retested on hardware:** both drives are released, and the next enable needs a power cycle and an attendant. See the [stop guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/stop_actions.md).
- `scripts/s2_bench.py --unattended-waiver TEXT` runs a trial with nobody at the bench, only on the user's own written statement. TEXT is stored verbatim in `request.json` and the ledger's send entry, no attendant question is asked, and every answer only an attendant could give is stored as `unattended: not observed`. It refuses `enable`, whose start report needs the attendant's power-up shaft observation, and `--fault-led prompt`. Test `test_unattended_waiver_replaces_the_attendant_questions_only`.
- Bench route `readiness-history` (`TH<node>,<trial>`, packet 4 and packet 22 step 2): the full `readiness-actions` state read, then `1003` through the typed `ERROR_HISTORY` block (subindex 0, then only the entries its count names), then `1001` and `603F` again, so the record shows the error words before and after the first history read. No write; each upload takes its one-use grant, because `1003` is `UNQUALIFIED` like `1001` and `603F`. `TRIAL_HISTORY count=<n> e1=..` keeps raw hex. It requires `--fault-led`, as `readiness-actions` does. While adding it, `isMotion` now names the motion routes explicitly instead of every kind from `MODE_ONE` up, and a read route no longer indexes the per-route motion counters. Tests `testHistoryReads` and the `TrialHistory` parser cases.
- Bench evidence, [unattended session](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-03_unattended_bench.md), ledger `docs/bench/20261103b-campaign.jsonl`, 3 motion admissions on the attended session's boot (`e17271a`, not reflashed). Trial 121 ran the library's absolute move lifecycle through `AxisSession::requestMove` for the first time on a specimen, node 2, 0 to 250 pulses: `SUCCEEDED` with its own rearm, with packet 19's acceptance and completion bits reproduced; completion read `6064=251` and the next read 250. Trials 124 (node 2, from `000F`) and 126 (node 1, from the halted `010F`) sent a stationary `000B`: each drive left operation and released the motor, and neither moved. One specimen and one firmware each; nothing is qualified.

### Enable observation scope ignores 6041 bit 10 (attended P3, node 1)

- On node 1 the enable's word 6 released the motor and cleared `6041` bit 10 (EN86's zero-speed bit; `8437` to `8031`). The enable rule compared every bit above 0..2, so it ended there with `OBSERVATION_SCOPE` and could never complete on these drives. It now ignores bit 10 (`STATUS_EN86_ZERO_SPEED`, new in `State.h`); `606C` still decides velocity, and every other bit still ends the sequence. Test `zeroSpeedBitFollowsTheEnable` replays the measured bytes.

### Bench route records keep controller error counters

- `TRIAL_RES` adds `tec0 rec0 tec1 rec1`, the TWAI TX and RX error counters at admission and at the terminal, which packet 22 asks every action record to retain. The first attended campaign's records lack them. The parser treats them as optional, so those records still parse. Needs a reflash.

### Soak console loss diagnostics

- `scripts/s2_soak.py --keepalive-s N`, HIL-only and off by default: one bare newline every N seconds while capturing, counted as `host_keepalives`. It tests whether console loss after a long quiet spell follows the idle link.

### Bench route review fixes (closing audit)

An independent review of the bench routes found no unrequested motion or controlword write, and these defects, each fixed with a test that fails without it:

- Lost evidence ends every route `EVIDENCE_LOSS` (`why=lost`), never `NONE`, and withdraws an active enable or move locally (`lossCancel=1`); nothing is sent because of the loss. An EMCY or loss withdrawal uses the later of the route's and the owner's time, so the session cannot refuse it.
- `move` and `position` with a planned stop are refused (`why=deadline`) before their first write unless the stop's span fits the route cutoff; plans that never can are refused at admission (`duration`).
- The check step's predecessor is judged again when the first write is offered; `begin()` applies the parser's range check (`reason=plan`).
- Bench line protocol 3: every `T` line ends in `,K` and a CRC-32 (zlib) of the bytes before it; the firmware refuses `reason=crc`; PONG reports `routes=3`, and the host refuses other images. **An image built before this needs reflashing before any route runs.**
- `s2_bench.py` campaign ledger: an exclusive `PATH.lock` per invocation (`campaign busy`; a stale lock is kept for the operator), a reload and recheck before the send entry, a `seq`/`prev` SHA-256 chain and consistency checks; unchained ledgers are refused. A chain cannot detect a tail cut at a line end or a restored older copy, so commit the ledger with each session's evidence.
- `s2_evidence.py`: separate transition names for enable, stop and move results; a `lost=1` record is no longer accused by traffic matching; header field `lossCancel`.

### Bench routes: rearm, gated move and a host campaign ledger (closing audit of packets 19, 20, 22)

- Add the `rearm` route (`TR`) to `examples/s2_bench/BenchRoute`: exactly one `6040=000F` through the session after the acknowledged `001F` of a finished `position` record on that node, then fresh cycles that are recorded and never judged. A missing, uncertain or other latest word refuses with `control`, so a lost `000F` or `001F` can never be followed by another. It is project policy until the mode 1 falling-edge behavior is measured.
- Add the `move` route (`TG`) over `AxisSession::requestMove`: a fresh identity and full read, the `position` check, then the move with `MoveEvidence` built only from the host's line (record, acceptance and completion signals, rule, raw identity). The session runs it to its own terminal and rearm; an optional named stop after a stated number of move cycles uses the `stop` path with the move's last complete cycle. Abort and EMCY end it through `cancelMove`. Relative moves are not routed.
- Both are motion admissions under the per-boot caps; a planned stop in `move` also counts against `stop`. New summaries `TRIAL_REARM`, `TRIAL_EVIDENCE`, `TRIAL_MOVE` and `TRIAL_MOVE_SAMPLE`; PONG reports `routes=2`. The request buffer is `ROUTE_LINE` (256 bytes), and longer text is refused whole. The parser keeps its field tables in flash.
- **Migration:** `scripts/s2_bench.py` requires `--campaign PATH` for every motion route. It appends a flushed `send` entry before each motion line and a `result` entry after, and refuses across boots at twelve motion admissions, three per route and node, or a reused trial identity. A missing ledger needs `--new-campaign`; a damaged one is refused and never repaired.
- `test/bench_route_test.cpp` now fails `position` at each of `607A`, `6081`, `6083`, `6084` and the `001F` by server abort and by silence, with a mismatched and a late reply, a boot-up, the route cutoff and an EMCY during the cycles, and records missing acceptance and stale completion bits without a claim. It runs `rearm` and `move` through refusals, lost replies, the cutoff, cap exhaustion, a named stop, abort and EMCY. No specimen has run either route.

### SDO service qualification from receive bounds

- **Contract change:** a checked SDO reply received with bounds (`SdoClient::receive(frame, earliestUs, latestUs, nowUs)`) now records service evidence, and so `ServiceEligibility::ordinarySdo`, under the same rule as an exact capture. Its whole interval must be after every boundary: `earliestUs` strictly after the request's handoff, after the node boundary (strictly after an invalidation) and, at eligibility, strictly after a possible NMT transition. `earliestUs` orders it against retained evidence and sets its age, so an interval is never fresher than its oldest possible receive time and a late-delivered older reply cannot replace newer evidence. Before this, an interval-only reply settled its request but never qualified ordinary work, so on the S2 fixture writes, enable words and the sequenced stop were refused `INVALID` without a heartbeat.
- An interval that reaches back to its handoff, straddles a boundary, is inverted or lies in the future records nothing. Exact capture, unknown time, SDO matching, quarantine, settlement and NMT handling are unchanged. An exact capture equal to the handoff still records, because equal timestamps cannot order.
- **Migration:** `NodeSnapshot::sdo` and `serviceQualification` can now carry `receiveBoundsKnown`; read them through `observationTimeBounds`. A bounds reply that does not qualify no longer leaves a timeless `sdo` record.
- Decided from the 2026-11-03 S2 soaks (`docs/bench/20261103-soak-night2`, `docs/bench/20261103-soak-stress1`). Bounds are host processing windows, not wire time; see the [TWAI receive-time note](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/adapters/twai_receive_time.md#sdo-service-qualification). Adds `test/bounded_service_test.cpp` and regressions in `test/network_receive_time_test.cpp`.

### DI state rule and core audit fixes (closing audit, A-10, A-15, A-16, A-18, A-19, G-13)

- **Migration:** `prepareIoSettings` takes a `const ReadContext& state` after `prior`: a clean STATUS and MONITORS read under the reservation, within `maximumAgeUs`. It refuses with `ReadError::STATE` a failed or uncertain read, a missing block, a block older than the reservation or at another target, and any `2100` running, alarm or undocumented bit 7..15 report, as `prepareSoftLimitSettings` and `prepareControlSettings` do. An unchanged candidate is refused the same way, so it cannot report success with no frame while the drive runs. Acquire the state read after the reservation and pass it.
- This is project policy, adopted from MotorControl-RS `validatePriorSettingsAndStandstill`, which requires it for every settings group, I/O included. No source gives a state for `2400`, and a reassignment can change enable, stop and limit inputs at once. A clean report is not evidence of a stopped shaft. An alarm refuses every candidate, so an input cannot be reassigned to get past one. `test/settings_owner_test.cpp` covers it through the real owner.
- `pdoFreshness` moves to `src/canopen/PdoState.cpp`, beside its `PdoState.h` declaration, with no behavior change. A consumer listing core sources by hand must add that file.
- The umbrella `MotorControlCAN.h` now includes every installed core header: `ReadOperation.h`, `ActionOperation.h`, `MoveOperation.h`, `canopen/SdoTransfer.h`, `canopen/Network.h`, `canopen/Pdo.h` and `canopen/PdoState.h` join it. Profile headers stay separate.
- A PDO transmission type outside 0-240, 254 and 255 is still refused, now as `PDO transmission type outside 0-240, 254, 255`. The message no longer calls 241-253 reserved, as no CiA 301 copy is retained to classify them.
- No behavior change: `gcd` and `magnitude` come from one private `src/ExactArithmetic.h`, and settings readback steps use a named offset. `Axis.h` no longer says `configureAxis` is the only epoch writer, and `CanBusOwner.h` states the `now >= deadlineUs` expiry rule.
- The installed consumer also runs `BestEffortStop`, `prepareEscalation` and `validateEscalation`, `NativeRateBasis` through `prepareVelocityTarget`, `pdoFreshness` and the DI state refusal.

### Gated finite relative move and the combined interruption matrix (packet 21)

- Add `prepareMoveRelative` and `validateMoveRelative`, on the same `nextMove`, `beginMoveObservation`, `noteMoveTransmission`, `noteMoveWithdrawal`, `advanceMove` and `MoveContext` as the absolute move: `607A` carries the quantized displacement and the edge is `000F` to `005F`. Never converted to an absolute target, and `007F` immediate update returns `UNSUPPORTED`. **It is gated twice and supported for no specimen:** add `RelativeBase` and `MoveEvidence::relativeBase` (default `UNMEASURED`), the measured base the drive adds a displacement to. A request whose basis it does not name returns `UNSUPPORTED` with the new `MoveError::RELATIVE_BASIS`; a `QUEUED` basis always does, since this lifecycle starts only from an idle drive; bit 5 = 0's deferred update is documented, but with no capacity, acknowledgement or base. See the [move guide](position_parameters.md).
- A relative witness is required: known, idle, stationary, fresh, of the request's basis, with a nonzero age cap. Zero effective displacement is refused before any write (R-08). The displacement must fit `607A` requested and quantized, and both endpoints the axis limits.
- **Contract change:** `noteMoveTransmission` takes the caller's current `AxisConfig` and witness after `current`, and rechecks every parameter and trigger write at its actual admission: `validatePreparedTarget`, a still idle and stationary witness, and the admission read's age. A later `configureAxis`, origin change, `invalidateAxisReference` or changed witness refuses the next write. This applies to absolute moves too; a target with no witness survives a `POSITION` loss.
- **Contract change:** a supplied witness, absolute or relative, must be observed at or after the predecessor `000F` completed, so a witness from before an earlier move or enable is refused with `MoveError::REFERENCE`.
- `AxisSession` gains `requestMoveRelative`. `requestMove` and `requestMoveRelative` borrow the axis and witness until the move is terminal. Withdrawing a move now closes a download the owner has not yet handed to the controller, so a queued parameter or trigger no longer leaves after a cancel, fault or stop request; work that may have left still settles. A `CANCELLED` owner terminal the session did not request, as after `invalidate`, ends the move `INVALIDATED`. `MoveContext` is 3,008 bytes.
- **Review fixes (D1, D2, W1, W2).** Every `AxisSession` member that takes a time refuses one behind the session's or the owner's last time, with nothing changed; a refused stop still withdraws an active enable or move, at the owner's time, so a queued trigger no longer leaves after a stop request. Add `AxisSession::preflight`: it rechecks a move's parameter and trigger downloads when the owner hands them over, and a refusal closes the download unsent with `PREFLIGHT_REJECTED` and ends the move `INVALIDATED`. **Applications must call it from `Transport::beforeTransmit`**; without that, the recheck holds only up to admission. `AxisSession::moveRefusal` keeps why the recheck refused. A download closed provably unsent leaves the previous acknowledged controlword as the latest, so a later stop keeps its sequenced path. `AxisSession` is 23,576 bytes on the S2 and S3 builds.
- `examples/common/FirmwareProbe` gives the owner a forwarding transport whose `beforeTransmit` calls a registered `DownloadPreflight`, and the S2 bench routes register one that asks each attached session's `preflight`. `BenchRoute` aborts at the later of its own and the owner's time.
- Add `test/move_relative_test.cpp`: the matrix of mode confirmation, each parameter, pre-trigger, possible trigger (queued and handed off), protocol confirmation, acceptance, completion and rearm against deadline, cancel, fault, boot, rebind, missing and stale feedback and a real stop, plus queued targets after a stop, poll settlement, urgent stops on two nodes, an ambiguous late ACK, best-effort stop, explicit recovery, repeated values, partial setup, cancellation around handoff, timeout then new motion, a stale completion bit, a completion with a different reference, the rearm and the processing cutoff. Add `test/move_common_test.cpp` (a servo with no full steps, a non-CANopen fixture, and intent vectors matching MotorControl-RS `a13f767`), and `test/support/MoveRig.h`, now shared with `test/move_absolute_test.cpp`. `examples/position_preview` shows the relative refusal; it runs no relative simulation.
- `scripts/check_stack.py` measures `MoveContext`.

### Gated finite absolute move (packet 20)

- Add common `MoveOperation.h` with `MoveRequest` (position and speed intent), `MoveDisplacement`, `MoveInterruption` and `MoveError`, and in `profiles/lichuan_c/Position.h` `prepareMoveAbsolute`, `validateMoveAbsolute`, `nextMove`, `beginMoveObservation`, `noteMoveTransmission`, `noteMoveWithdrawal`, `advanceMove` (terminal and local overloads), `resetMove`, `MoveContext`, `MoveEvidence`, `MoveProfile`, `MoveOptions` and `PreparedMove`. The terminal context is the result. **It is gated: acceptance and completion are not established for any specimen, the default `MoveEvidence` returns `UNSUPPORTED`, and only fake-owner tests have run it.** See the [move guide](position_parameters.md).
- Phase order per D-01: the caller's fresh state read after the actual latest acknowledged `000F` (mode 1, low bits 111, `2100` idle), then `607A`, `6081`, `6083`, `6084`, then `000F` to `001F`, held until the move is terminal (DEC-8), then fresh observation cycles, then `000F` only after an observed completion. Never `6060`, `6061`, an enable, a fault clear or a stop. Immediate update returns `UNSUPPORTED`.
- The speed goes through `prepareVelocityTarget` and is refused unless it comes out integer motor turns per minute: 1 load turn/min at 3,200 increments per turn and gear 5 is 267 under the default basis, and that is refused before any write. Zero ramps, zero speed and a zero known displacement (R-08) are refused before any write; an absolute zero with no witness is an ordinary target.
- Each parameter download calls `retireMotionParameters` on every retained context before it may transmit, and does not transmit if one refuses. The configuration epoch does not move, so the move's own target stays valid while a later settings call needs a fresh read.
- `AxisSession` gains `requestMove`, `cancelMove`, `retainSettings`, `moveAction`, `moveActive`, `moveObservation` and `moveFenced`. **Migration:** `busy()` is also true during a move, `settle` returns false while a move owns the request, and `requestStop` ends an active move first. Observation cycles alternate between two session-owned reads, so the last complete cycle can serve a sequenced stop from the held `001F`. After a trigger that may have reached the drive with no observed completion, an aborted one included, new moves are refused for the object's life. A read reused under `REUSE_STORED` must be named with `retainSettings`. `AxisSession` is now 23,536 bytes on the S2 and S3 builds, of which the move context and its two reads are about 7 KB; no firmware holds one.
- Add `test/move_absolute_test.cpp`, and the gated sequence to `examples/position_preview` with a labelled host simulation.

### Device counter zero: baseline and held value 1 (packet 18)

- **Migration:** `prepareSetDevicePosition` needs a fresh FEEDBACK block in its state read as well as MONITORS and STATUS, and refuses with `ActionError::STATE` unless `606C` reads raw zero. This is project policy beside `2100` running clear, not an observed shaft. Add `StateBlock::FEEDBACK` to the prerequisite read. Nonzero requests still return `UNSUPPORTED` before any other check.
- Add `CounterBaseline` and `ActionContext::baseline`: the admission `6064` and `606C` raw, kept after the cycles replace `extraObservation`, which now holds the admission FEEDBACK until the first cycle. A raw zero after an already-zero baseline shows no change at all.
- Add `ActionContext::valueOneMayRemain`, also used by the alarm clear: set when the action fails after its value-1 write may have reached the drive and the `0` after it has no positive acknowledgement. Nothing clears it or resends a value.
- No wire value, write order, withdrawal point or epoch rule changed. `test/counter_clear_test.cpp` fails each of `0`, `1`, `0` before admission, in the queue, in the controller, after a TX report, on an abort, after an ACK processed at the cutoff and on a reply at the cutoff, and follows each into later reads, target validity and owner admission. See the [guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/fault_reference_actions.md).

### Alarm clear: unresolved fault identity (packet 17)

- Add `AlarmCodeLink` and `AlarmIncident::codeLink`, always `UNRESOLVED` in an alarm clear: `603F=FF05` beside a reported alarm narrows the attempt but does not identify the alarm, since `603F` may keep an earlier code (D-26). The refusal text no longer calls the alarm a documented resettable `FF05`.
- The `2301` writes, the polling of MONITORS and STATUS only, and the single final ERRORS read are unchanged. A failure after a possible `1` without an acknowledged `0` sets `valueOneMayRemain` (D-27).
- Add `test/alarm_clear_test.cpp` and the shared `test/support/ReferenceRig.h`: admission per code and state, a stale `FF05` with a later incident, a persisting alarm, latched error values, the controlword route, every write at every failure stage, a delayed final ACK, boot-up, EMCY during clearing, two-node isolation, cancellation and deadline races, and stale configuration. Each checks the exact frames: no enable, controlword, motion, save, restore or retry.

### Gated enable through the owner; release stays absent (packet 15)

- Add `prepareEnable` and `validateEnable` with `EnableEvidence`, `EnableGate`, `EnableStart` and `ENABLE_WORD_INTERVAL_US` in `Actions.h`, running the documented position-mode words 6, 7, 15 through `nextAction`, `noteActionTransmission` and `advanceAction`. **It is gated: no specimen has run it, the default gate returns `UNSUPPORTED`, and even success is a drive report rather than torque.** See the [transition table](drive_actions.md).
- Refuses mode 3 and every other mode but 1. It never zeroes a target, changes mode, clears a fault, replays a word or issues a stop. `607A` and `60FF` are read once before any word and must equal the reviewed values, zero included, or no word is sent. `2100` decides alarm and running; disputed `6041` bits are compared, never interpreted.
- Add `AxisSession::requestEnable`, `cancelEnable`, `enableAction`, `enableActive` and `motionHistoryWritten`. Its words pass through the session's one path, so an acknowledged `000F` is the latest controlword a stop may follow. The session refuses an enable once it has admitted any write other than an acknowledged `6060=1`, for the object's whole life.
- **Migration:** `AxisSession::busy()` is now also true during an enable, `settle` returns false while the enable owns the request, and `requestStop` ends an active enable even when it refuses the stop. `AxisSession` is one `ActionContext` larger. `ActionKind::ENABLE`, `ActionPhase::TARGETS`, `ActionOptions::commandIntervalUs`, `ActionContext::enable` and `STATUS_LOW_BITS` are additions, with earlier numeric values unmoved.
- Add `examples/action_preview`, a direct consumer of these calls with no console, and `test/enable_action_test.cpp`.
- `prepareRelease` is deliberately absent: `6040=0`, low status bits zero and DI function 4 do not establish a release command. The [guide](drive_actions.md) states what would.
- `EnableEvidence` is bound to one attended trial: a nonzero `trial`, the exact `reservation`, the exact `operation` and `expiresUs`. `AxisSession` consumes each trial once, in rising order, and adds `nextOperation`. A start report of low bits 111 with `2100` released clear, the manual's enabled pattern and the specimens' power-up report, needs `powerUpShaft` (`ShaftObservation`), because word 6 may then drop holding torque.
- The deadline must exceed three intervals plus `ENABLE_SERVICE_STEPS` (26) queue-and-response budgets. That admits only a sequence that can finish when every service answers in budget; a fault or a late report can still leave a partial state.
- Add `noteActionWithdrawal` and `ActionContext::withdrawal`: a withdrawal with work in flight keeps that terminal as evidence, and the outcome is the withdrawal's reason, never success. `AxisSession::cancelEnable` and `requestStop` use it.
- The ledger records one `607A` and one `60FF` upload per enable as an accepted action prerequisite (`read_disposition` `accepted_action_prerequisite`), not a poll. `OBJECT_607A_00.readEffect` becomes `ACCEPTED_UNQUALIFIED`, and the enable's uploads carry that classification. Effects stay unknown.
- **Migration:** `AxisSession::requestStop` no longer refuses after a known word with no stop arrow when there is no fresh idle report: a fresh running report, or none, now takes the best-effort `000B`, as the same word in flight already did. It also ends an active enable when time moved backward.

### Loop selector through the owner; tuning gates per subgroup (packet 14)

- **Migration:** `prepareControlSettings` takes a `const ReadContext& state` after `prior`: a clean STATUS and MONITORS read under the reservation. It refuses a failed or uncertain read and any `2100` running, alarm or undocumented bit 7..15 report, with `ReadError::STATE`, as `prepareSoftLimitSettings` does. This is project policy, since no source gives a state for `2500`, and it is not evidence of a stopped shaft. Acquire the state read after the reservation and pass it.
- **Migration:** `CLOSED_LOOP` is refused with `ReadError::VALUE` while the prior `2501` reads zero. Also project policy. Leaving closed loop is unaffected.
- `test/settings_owner_test.cpp` now runs the `2500` write through the real `CanBusOwner`: literal frames, no-op silence, refusals, lost and failed downloads and readback, cancellation, deadlines, boot-up, bus-off, notice before TX and retirement before epoch migration. 21 hand mutants of the control logic are killed.
- **The `2500` write may act on an energized drive.** Both specimens report `6041=0x8037` and `2100` bit 4 clear with no enable written, and OP86 p5 says the motor is shaft-locked after power-up, so closed to open may snap the rotor or change current. Unlike RS, which needs effects and current-tuple qualification for every control write, this write has no such gate: an attended bench trial is its only evidence gate, and none has run. The manual calls selector 0 noneffective; whether it removes torque is unknown, so it is not a disable, release or stop to rely on.
- `2501..2520` keep their gates with no typed write. Each ledger row now carries `review.next_evidence`, and the checker refuses a Prompt 22 row without it; [the tuning guide](tuning.md#decisions-per-subgroup) gives each subgroup's sources and closing evidence. The ledger keeps the manuals' "locking" label for `2506/2507`, states both `2500` policy rules, and cites every page its prose names, which a test enforces. The guide records that only the product page's Features list calls the 8 A ceiling peak; its spec table does not, and its supply ranges belong to another revision.

### DI proof, per-field output gates and the review of packet 12 (packet 13)

- **Migration:** `prepareDriverSettings`, `prepareSoftLimitSettings`, `prepareIoSettings` and `prepareControlSettings` take the actual current `ReadTarget` after the reservation, and refuse with `ReadError::TARGET` when the reservation's target differs. A frozen token and its old evidence could prepare a no-op reporting `SUCCEEDED` with no frame while the drive held another value, including after a lost reply. Take a new reservation value and fresh evidence.
- **Migration:** remove `prepareDirectionSettings`, `DirectionSettings` and `DefaultDirection`, added earlier in this release. EN86 and ZH86 p18 give `2200` two labels and do not say what the codes do under CAN, so it is a gate with a stated closing observation. `getDriver` still reads it.
- **Migration:** `prepareSoftLimitSettings` refuses `AFTER_HOMING` while `2100` reports homing complete, and refuses on any undocumented `2100` bit 7..15. Bit 4 stays deliberately unused. Ordered `607D` for arming is labelled project policy, and disarming needs no order.
- **Migration:** settings readback now compares the DI group's `2400:00` count too, so a changed count fails with `REPLY_ERROR`. An active DI context refuses a hand-edited code above 13 or word above 16 bits.
- DO polarity and functions, DO codes 2 and 3, `60FE` terminal bits and value/mask semantics, and `2401..2407` keep gates with no typed write; [the I/O guide](io_settings.md#per-field-decisions-for-do-filters-and-output-commands) gives each field's sources and closing evidence.
- `2202` and `607D` cannot close each other at the bench; [the driver guide](driver_settings.md#setting-decisions) says a manufacturer range or coordinate basis is needed first.

### Soft-limit selector, stricter state evidence (packet 12)

- Add `prepareSoftLimitSettings` with `SoftLimitSettings` and `SoftLimitEnable`, a typed write of `2202` codes 0 and 1. They use `DriverSettingsContext`, `nextDriver`, `noteDriverTransmission`, `advanceDriver` and `getDriver`, advance the configuration generation like other explicit settings, and retain and recheck `607D` without writing it. A match proves the stored code only: no physical direction, activation or protection is claimed.
- **Migration:** `prepareDriverSettings` now refuses a failed or uncertain state read even when its STATUS and MONITORS blocks completed, as `prepareStop` does. Take a fresh state read. `getStateBlock` still returns those blocks as history.
- Add `test/settings_owner_test.cpp`, which runs explicit settings through the real `CanBusOwner`.
- `2201`, `607D` and `6060` keep their gates with no typed write; [the guide](driver_settings.md#setting-decisions) gives each one's closing observation.

### S2 bench tools, read-only soak and parser fix (packet 11)

- Add `scripts/s2_flash.py`: it builds the S2 bench image with the pinned tools, requires the recorded USB identity and chip MAC, checks the generated flash arguments and the embedded ELF hash, and retains hashes and logs. `--dry-run` prints the plan only. Identity after a flash comes from `ping` with `--check-ping`.
- Add `scripts/s2_evidence.py`, an offline parser with one record-grammar table. It replays retained captures, extracts a transition log, and preserves and counts unknown lines.
- Add a soak mode in `examples/s2_bench/Soak.h` and `Soak.cpp`, run by `scripts/s2_soak.py`. It uses the ordinary owner and typed reads, one operation at a time on alternating nodes, and reads only accepted objects: `6041`, `6061`, `6064`, `606C`, `2100`, `2101`, `2102` and one identity read per node. It never retries, reopens a route or restarts; an anomaly stops that node's reads and keeps its evidence. It allocates 10,752 bytes of internal heap on first use and never frees them. **A soak is communication evidence on the specimens and image it ran on, not electrical, load, per-family or motion qualification.**
- Add `IdfTwaiDriver::errorCounters(transmit, receive)`, which reads the controller's TX and RX error counters through the SDK for diagnostics. It returns false and leaves both outputs unchanged when no node exists or the SDK call fails. Call it at a diagnostic rate, not per service turn.
- Bench records now separate queue admission, adapter handoff, SDK submission, TX report, receive bounds, terminal and retirement. `END network` is no longer dropped under console pressure, and `TRAFFIC`, `RESULT`, `STATS` and `PONG` carry controller state, epochs and time. Bench identity reads select `IdentityWidths::MEASURED_U8`.
- **Fixed:** the parser read an `EVIDENCE` header's `outcome` with the SDO outcome table. The header reports `ReadOutcome`, where 1 is success, so the first live typed success was marked inconsistent and then failed. A regression on the retained live captures covers it.
- **Migration:** `firmwareStackFreeBytes` is removed from `examples/common/EspProbeMain.h`. The S2 bench reads the owner task's high-water mark itself.
- Add the `s2_flash_contract`, `s2_evidence_contract`, `soak`, `soak_transcript`, `s2_soak_contract` and `s2_soak_transcript` tests. None opens a port. The live baseline and soak results are in the [packet 11 report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/handoff_19_33/packet_11.md).

### Service timeouts and withdrawn blocks (audit A-07, A-08, packet 10)

- Add `ReadOutcome::SERVICE_TIMEOUT` and `ActionOutcome::SERVICE_TIMEOUT`. **Migration:** an SDO `TIMEOUT` that completes before the overall deadline now reports this instead of `DEADLINE`, in reads, settings, PDO configuration, actions and best-effort stops. `DEADLINE` now always means the immutable overall cutoff. Code that treated `DEADLINE` as "the reply was lost" must handle both. Whether a frame could have left stays in `transmissionPossible`, `execution` and `uncertain`: this outcome does not imply it. The new values are appended, so earlier numeric values do not move.
- **Migration:** an SDO `CORRELATION_LOST` terminal now withdraws earlier completed state blocks, as `BUS_OFF` does. `getStateBlock` refuses them with `ReadError::TARGET` even though their raw values, provenance and the terminal stay retained in the context.
- `ReadContext::invalidated` is never cleared by a later terminal on the same context.
- `pdoTemplate` refusals now carry a static message. They returned a null `Status::msg`, which is undefined when printed with `%s`.

### Status decoding and monitor bits (audit A-03, packet 10)

- Add `interpretStatusword` and `StatusIndications`, a value function needing no read context, so a STATUS block or a qualified TPDO sample can be decoded without copying masks. `getStateInterpretation` now uses it and is otherwise unchanged. A decoded word is not admission or completion evidence by itself: each caller proves its own route, freshness and firmware applicability.
- Add the reviewed object 2100 masks, `MONITOR_POSITION_COMPLETE` through `MONITOR_NEGATIVE_SOFT_LIMIT` and `MONITOR_DOCUMENTED_BITS`, in `State.h`.

### Move parameter writes and settings (audit A-02, packet 10)

- Add `retireMotionParameters`. A future move calls it for each retained `MOTION_PARAMETERS` context, before any of its own `6081`, `6083` or `6084` downloads may transmit. `607A` is accepted and retires nothing, and the configuration generation never moves, so a move's own target stays valid. A later settings call then needs a fresh read and cannot report success on old values. Explicit settings calls still advance the generation. No caller exists until the move lifecycle does.

### Shared private evidence checks (audit A-04, A-10, A-12, packet 10)

- Terminal, work and overlap checks move to private `src/canopen/SdoEvidence.h` and `src/profiles/lichuan_c/ProfileEvidence.h`. Read group plans move to one table in `src/profiles/lichuan_c/ReadPlan.h` and `DriverReads.cpp`, and control and tuning reads to `Tuning.cpp`. Package source lists gain these files; a consumer listing core sources by hand must add `DriverReads.cpp` and `Tuning.cpp`.
- An SDO terminal must now also match its work's `requirePreOperational`. An empty range no longer counts as overlapping anything; no current caller passes one. Typed group getters now use one set of refusal messages, and identity and configuration getters also check the read's source. Details are unchanged.
- The settings and stop control evidence checks share one helper and keep their different predicates: settings needs `000F`, a bounded age and a nonrunning report, while a stop works on a running drive with its DEC-8 predecessors and no age limit.

### Axis reservation name (audit A-04, packet 10)

- **Migration:** rename `LICHUAN_C::SettingsReservation` to `LICHUAN_C::AxisReservation`, with the same fields and the same header, `Settings.h`. There is no alias, so code using the old name stops compiling. Settings, stop, action and PDO configuration calls all take it. It means actual continuous exclusion of one axis by the sole owner, not a permission a profile can construct. Behavior is unchanged; one status message now says `axis reservation` where it said `settings reservation`.

### Native rate basis and soft-limit recovery (audit W8, packet 9)

- Add `NativeRateBasis`, `AxisConfig::nativeRateBasis`, and the frozen `PreparedVelocityTarget::rateBasis` and `rateTime`. Rates quantize once, in the destination unit. **Migration:** the default `COMMAND_INCREMENTS` keeps old behavior, so a Lichuan rpm caller must set `MOTOR_TURNS` with `MINUTE` and check both before writing. A wrong basis gives an in-range wrong value, and nothing in the library refuses it.
- Wrapped requests follow `supportedRelativeBases`, as relative ones do. **Migration:** the default of 0 rejects them.
- A fresh native-known witness outside the soft limits may recover toward the range when both endpoints land inside (DEC-6). This deliberately differs from RS.
- `configureAxis` treats a rate basis or time change like other rate settings.

### Action stack and context size (audit W7)

- Action, read and settings calls validate first and then write the caller's context in place. No call copies a context onto the stack, and a refused call still changes nothing. Every frame is now under 2,048 bytes and every known chain under 6,144 on both targets at `-Os` and `-Og`; those totals stay lower bounds where the graph is incomplete. `scripts/check_stack.py` runs with `--strict` in CI and the baseline is empty.
- `ActionContext` shrinks from 7,504 to 4,880 bytes on the pinned Xtensa compiler, and `AxisSession` from 16,152 to 10,904.
- Add `validateStop`, `validateEscalation`, `validateRead` and `validateStateBlock`, which report what the matching call would refuse and change nothing, plus `resetAction`, `resetRead` and `CanBusOwner::canRelease`. Reset with these: `context = ActionContext()` builds the whole temporary on the stack.
- **Migration:** `ActionContext::originalState` is replaced by `AlarmIncident incident`, set for an alarm clear only. It keeps the raw prerequisite values and one earliest/latest bound, not each field's provenance, which is a contract change. A counter clear no longer retains its prerequisite read, and a stop never did. An application that needs the full read keeps its own copy.
- **Migration:** `errorObservation` and `feedbackObservation` merge into `extraObservation`, selected by its `block`: raw ERRORS for an alarm clear, FEEDBACK for a counter clear, unused by a stop.
- **Migration:** `commandEvidence` and `commandEvidencePresent` are removed from `ActionContext`. Read `commandHistory`: the effecting command is slot 0 for a stop or alarm clear and slot 1 for a counter clear, present when its `commandEvidenceMask` bit is set. `BestEffortStop` keeps its own fields.
- **Migration:** action options with `identityWidths` other than `DECLARED_U16` are refused at admission by `stopOptionsValid`, `prepareStop`, `prepareEscalation`, `prepareClearAlarm` and `prepareSetDevicePosition`. They were accepted, then refused at the first observation after the command had been acknowledged.
- `AxisSession::requestStop` validates before the owner moves and writes the stop's context only afterward. A state read held inside the `stopAction(kind)` this request overwrites counts as missing, so the request takes the unsequenced branch.

### Usable stop lifecycle (audit W6)

- `prepareStop` accepts the DEC-8 mode 1 predecessors. `ActionContext` gains `predecessorWord`, `predecessorDocumented`, `predecessorBasis`. Undocumented rows are project decisions. An acknowledged controlword no longer expires by age.
- Add `BestEffortStop` with `prepareBestEffortStop`, `nextBestEffortStop`, `noteBestEffortAdmission`, `advanceBestEffortStop`, and `ActionOutcome::STOP_SENT_UNCONFIRMED`. It yields only `000B` and never succeeds.
- Add `prepareEscalation`, `stopOptionsValid`, `stopPredecessorAllowed`.
- Add `AxisSession`, caller-owned and borrowed through `ProbeApp::openAxis`, `axis`, holding the latest controlword per axis and the pending-stop policy. Add `CanBusOwner::nodeEpochs`, `recoveryActive` and `NodeSnapshot::serverSessions`.
- **Migration:** `maximumAgeUs` must now cover the field count times queue plus response budgets, or preparation rejects it. `CLEAR_ALARM` reads ERRORS once after the alarm clears, not each cycle, so its cycle has five fields, then two. Consumers copying `examples/common` also need `AxisSession.cpp`.

### Per-axis urgent work and best-effort stop route (audit W6, owner half)

- `CanBusOwner::URGENT_REQUESTS` is now one slot per channel, so one axis's unread urgent result no longer blocks another's. **Migration:** `TOTAL_REQUESTS` grows by one and `resources()` reports the new capacity. Code that assumed one urgent slot must not.
- Add `CanBusOwner::beginUrgentOperation` and `findSequence`. Unsubmitted old work ends with explicit no-TX results; in-flight work settles. `beginSequence` reuses the slot of an invalidated reservation with nothing live, and retained results stay readable.
- Add `CanBusOwner::admitBestEffortStop`, `SdoClient::checkBestEffortStop`, `admitBestEffortStop` and `SdoOutcome::UNCONFIRMED_SENT` (DEC-2). Only `6040:00=000B` passes. **Migration:** switches over `SdoOutcome` need the new value. It reports that a frame left the controller, not that a drive stopped. The profile action arrives in packet 7.

### SDO settlement and drain marker (audit W5)

- A matched server abort on a clean exchange no longer quarantines its route. It ends queued steps of its sequence and keeps earlier effects uncertain.
- Bus-off and recovery quarantine only routes with a frame that may have left. Boot-up and rebinding still quarantine.
- Add the explicit drain marker: `CanBusOwner::admitDrainMarker`, `SdoDrainPremises`, `SdoClient::checkDrain`, `admitDrain`, `reopenAfterDrain`. No real fixture can use it yet: remote server ordering is unestablished (Q18).
- Evidence loss lets a frame already on its way settle, then withdraws only unstarted work (C-06). `TRACE_CAPACITY` is 24. Add `CanBusOwner::mayHaveTransmitted`.

### Accepted reads and identity widths (audit W4)

- Add `ReadEffect::ACCEPTED_UNQUALIFIED` and `SdoReadEffect::ACCEPTED_UNQUALIFIED` for the owner's DEC-1 list, driven by the ledger's `read_disposition`. This records risk acceptance, not evidence: `effectPossible` stays true.
- `prepareProbe` on `1000:00` now works. A first accepted upload can confirm a channel without claiming freshness. `DeviceEvidence` admits a plan only when every object is accepted. `603F`, `1001`, `1003` and all unlisted objects keep their gates.
- Add `ReadOptions::identityWidths`. `MEASURED_U8` reads `1009` and `100A` as the one byte two specimens returned; nothing selects it automatically, and the default stays the EDS U16. `IdentityObservation` reports the widths.
- Rename `ServiceEligibility::nonChangingProbe` to `probeUpload`.

### TWAI transport (audit W3)

- `TwaiDriver::submit` returns `TwaiSubmit` instead of `bool`: SENT, DEFERRED, FAILED_UNSENT or FAILED_UNCERTAIN. A receive interrupt during promotion now defers instead of quarantining the route.
- Replace `TwaiAdapter::service` with `pollEvents` before `owner.service` and `promote` after it.
- The adapter holds a queued handoff, so its possible effect and response clock start at actual SDK submission. A frame proved unsent ends without quarantine: `TxReport::provedUnsent`, `SdoClient::holdHandoff`, `noteSubmitted`, `withdrawUnsent`, `withdrawNmtUnsent`.
- Set `fail_retry_cnt=-1` (DEC-4): hardware retransmits, so a no-ACK frame stays pending until an application-started recovery. See [the consequences](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/adapters/twai_sdk.md).
- Accept a received Classical DLC of 9..15 as eight bytes. `FirmwareProbe::clockFailed()` becomes `progressionFailed()` plus `failure()`, which reports the real cause.

### Owner placement (audit W2)

- Move `CanBusOwner`, its diagnostics and counters from `examples/common/` to `adapters/owner/`, in namespace `MotorControlCANOwner`, with optional target `MotorControlCAN::CanBusOwner`. Runtime behavior is unchanged and the target is still not installed.
- Owner value types and the transport boundary are in `CanBusTypes.h`, included by `CanBusOwner.h`. Tests share plumbing through `test/support/OwnerRig.h`.
- Migration: include path `adapters/owner`; replace `MotorControlCANExample::CanBusOwner` and its owner types with `MotorControlCANOwner::`; link `MotorControlCAN::CanBusOwner` instead of `MotorControlCANExampleOwner`. `ProbeApp`, consoles and board code stay in `examples/` under `MotorControlCANExample`.

### Promptset repair (audit W1)

- Remove prompt 18 from prompt 38's prerequisites, make prompt 43 depend on 40, 44 on 42 and 43, and 47 on 29, 44 and 45, so prompts 49-50 can close as a scoped software candidate. New checker guards keep 18 out of 49's ancestors and 41/42 in the ancestors of 44, 45, 47 and 48, and reject mis-decoded UTF-8.
- Adopt the usable-prerequisite rule and an Inherited gates column. Move progress narrative to `docs/reports/progress_history.md`; prompts 23, 25 and 26 become Complete with their gates listed, and no gate closes.
- Reassign 12 read rows from prompt 38 to the prompts that write them, leaving 89 with 38. `607C` moves to prompt 36 for both read and write ownership. The generated `Objects.h` descriptor changes its owner number only.
- Correct the reading of `607A=5000` and `60FF=120`: they equal the EDS defaults, and no retained record shows they were written, so "retained intent" was unsupported. Device conflicts and coverage now carry the November 2 measurements.
- Replace "exclusive" and "inclusive" deadline wording with `now >= deadlineUs` expires. Behavior is unchanged.

### External coder continuation

- Add 22 paste-ready handoff packets for prompts19–22 and29–33, including the
  required architecture repairs, concrete source/test routes, bounded HIL
  diagnostics and deliberate failure reproduction/retesting. Preserve current
  implementation and firmware gates; this documentation performs no hardware test.

### Fixed TPDO1, explicit NMT and honest receive bounds

- Add the fixed reviewed TPDO1 configuration lifecycle, retained per-step effects,
  exact complete readback and same-owner experimental caller; no retry/rollback.
- Add tagged NMT transport and conservative S2/S3 receive intervals without
  claiming exact arrival timestamps or weakening SDO/PDO deadlines.
- Retain node1 heartbeat1000/readback, fresh addressed Pre-operational and all
  24 fixed-map services. Final map2 is confirmed; broader firmware and sample
  qualification remain open. See the [checkpoint](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-02_nmt_pdo_checkpoint.md).
- Retain both boot-up frames after a user power cycle and fresh readback of
  node1 producer0/map3. This is one-cycle reversion, not a persistence guarantee.
  Add finite 30-field readiness uploads per node, preserving nonzero retained
  targets, mode0 and configured input functions without motion or reassignment.
- Keep prompt18 Partial and prompt33 unfinished. No motion/start/reset/save or
  restore was performed. Final integration verification is recorded separately.

### Earlier S2 connection and bounded raw evidence

- Add the pinned IDF 5.5.5 S2 UART/core-0/TWAI port and a separate OPTAK bench
  image with silent startup, explicit controller start and one finite upload-only
  experiment per node. No startup device request, retry or automatic recovery.
- Add exact one-use unknown-effect upload grants and bounded server-indicated
  raw counts without promoting service qualification or changing typed widths.
- Retain 20 successful raw uploads on each of nodes 1/2, 40 RX/40 TX in total,
  zero reported CAN errors/drops and 9852 bytes minimum remaining task stack.
  Both devices indicate one byte for `1009=0x0C` and `100A=0x20`, versus EDS U16.
- Correct the acquisition stack budget/preflight scratch and wait for the
  preceding controller TX report before granting the next raw field. Preserve
  failed attempts and the separate bounded post-terminal traffic tail.
- Add S2 compile/input checks and CI coverage. The [connection report](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-02_s2_live_connection.md)
  separates observations from firmware meaning and qualification; no PDO mutation
  or motor action was performed at that earlier checkpoint; Prompt18 subsequently gains the subset above.

### Native position preparation

- Add pure `preparePositionParameters` with owned exact intent/axis/settings, native target limits, explicit quantization and current reference freshness.
- Keep relative displacement limits separate from endpoint limits; preserve exact and conservative approximate error evidence.
- Add standalone native usage and installed consumers. Finite move lifecycle and firmware qualification remain pending; preparation produces no service work.

### Stop and reference-action audit

- Add real-owner regressions for admission after failed or uncertain device
  counter clears, including retained results, coordinate epochs and attempted
  replacement of a quarantined reservation.
- Name the reviewed monitor masks and make the three action completion checks
  explicit. Wire values, public APIs and firmware gates are unchanged.

### Fault clear and device-position zero

- Add conditional `prepareClearAlarm` and zero-only `prepareSetDevicePosition`
  through the existing action lifecycle, with exact ordered native writes and
  fresh report-based completion. No enable, motion or factory-reset preamble.
- Preserve original errors, raw status and each command terminal, including an
  acknowledged trigger followed by a failed return-to-zero write.
- Withdraw host origins, references and prepared targets before possible counter
  trigger transmission; synchronize owner configuration before new-epoch reads.
- Keep controlword reset, other fault classes and physical home/rearm/internal
  resume semantics explicitly outside the implemented conditional scope.

### Conditional Lichuan stops

- Add finite `prepareStop/nextAction/advanceAction` for the documented position-mode
  `000F -> 010F/000B` transitions, with no enabling preamble or automatic replay.
- Retain command acknowledgement separately from fresh not-running reports,
  interrupted request results and uncertainty after cancellation or failure.
- Exercise real urgent owner admission, old-operation fencing, queue retirement,
  capacity, asynchronous events and channel quarantine with native fakes.
- Keep unsupported predecessor states, braking/torque/queue consequences and
  hardware qualification explicit in the stop guide and prompt 31 report.

### Documentary drive-state interpretation

- Strengthen checked-publication tests for output/current overlap and real
  boot-up invalidation while preserving historical observations.

- Add checked `getStateInterpretation` over existing typed state reads, preserving
  raw values, per-field provenance, unknown bits and status/monitor disagreements.
- Keep EN86, ZH86, ZH57 and OP86 interpretations explicitly separate. Selecting
  a source table does not qualify firmware or establish readiness/completion.
- Record the documented position-enable sequence and its missing admission
  provenance separately from the absent release command. No action stub, hidden
  enable or generic CiA402 fallback is installed.

### Connected S2 board intake

- Record ESP-Prog2 USB identity, duplicate COM15 assignments, inspected board
  power/debug/CAN net mappings and the user's reported DIP settings.
- Verify isolated portable-core builds for S2 and P4; retain the separate
  firmware-adapter, electrical and hardware qualification obligations.
- Resolve the COM15 mapping and verify UART/automatic boot entry with the actual
  S2FH4 ROM. Retain the failed manual-entry attempt; no flash or CAN test performed.

### Finite device evidence readiness

- Add a bounded acquisition collector around the ordinary typed application and
  CAN owner, shared by native and firmware examples. Record exact plans,
  raw traffic, all consumed terminals, controller events, timing and resources.
- Keep ordinary DEVICE acquisition behind Q20. Explicit reviewed unknown-effect
  read experiments retain their exact admission references without granting
  production permission or retrying an uncertain request.
- Interrupt on trace loss or reported RX overflow, distinguish missing ingress
  from captured rejected frames, and preserve prior successful fields on cancel.
- Add offline success/failure demonstrations, adversarial harness and firmware
  regressions, isolated consumers and strict documentation/build registration.
- Recheck original manuals/EDS, retain all conflicts and record user-reported
  fixture facts with precise conditional measurement gates. No live qualification.

### Independent TWAI and firmware audit

- Keep the final captured-RX/fault guard and SDK submission in one critical
  section; a captured boot-up cannot enter between validation and handoff.
- Invalidate backward adapter time using the owner's last accepted timestamp,
  retaining uncertain active effects.
- Bound GPIO numbers before the SDK's shifting macros and match host fixtures
  to the pinned ESP32-S3 pin mask.
- Share SDK virtualenv/source checks between compile gates, reject disabled
  dependency checks, and retain partial IDF diagnostics on failure without
  masking the original error. Add independent interleaving and failure regressions.

### Shared Arduino and ESP-IDF examples

- Add thin ESP32-S3 Arduino and native-IDF startup around the existing application,
  owner and pinned TWAI adapter. No selection or device request occurs at startup.
- Require explicit controller facts; default compile fixtures leave CAN disabled.
  Add a pinned internal owner task, bounded USB byte I/O and signed 64-bit time.
- Latch clock faults, invalidate using authoritative owner time and attempt local
  retirement once. Preserve uncertainty and retained results on failure.
- Add actual firmware and isolated portable-component build gates, compiler-input
  checks, host pressure/fault tests and CI. Core consumers remain SDK-free.
  Compilation and fake evidence do not qualify a physical board or drive.

### Pinned TWAI transport

- Add an application-only ESP32-S3 adapter for ESP-IDF 5.5.5's node API,
  with two owned TX slots, configurable bounded RX storage and exact TX callbacks.
- Retire the old controller before explicit recovery creates a fresh node;
  cancellation and restart never replay queued work or settle unknown effects.
- Keep queued RX ahead of TX promotion, preserve raw error flags and inhibit
  on observable RX loss. Record SDK overflow/timing limitations and source hashes.
- Register host policy and actual-shim callback tests plus a separate pinned SDK
  compile command. No firmware startup, flashing or physical qualification is added.

### Corrected passive PDO delivery history

- Retain checked delivery time for a qualified PDO whose capture is already
  expired. Its stale capture cannot establish READY or change service counters;
  revoked mapping samples and malformed input remain excluded.

### Native application examples

- Shared example-only ProbeApp/ProbePlatform now connect explicit typed reads,
  bounded input/output and retained owner completions. Native fake mode exercises
  the ordinary receive path with interleaved passive traffic and supplied time.
- The existing offline units preview demonstrates a rejected stale target and
  unchanged output. Isolated installed-core consumers build both examples;
  no SDK, sibling checkout or hardware is required. No motion or CLI is added.

### Passive owner health and statistics

- Add cached binding health with explicit timestamp validity, service totals,
  retained prior errors and passive communication-state precedence.
- Count actual controller TX separately from queue acceptance; saturate interface
  counters and preserve live evidence/interlocks/history when clearing totals.
- Add eight bounded copied diagnostics and resource snapshots; slow trace output
  cannot consume normal RX. Keep map/sample provenance and heartbeat policy explicit.
- Extend the offline native consumer and independent health/counter/trace tests.

### Owner cancellation and recovery

- Added reserved urgent admission/results, per-request cancellation, reservation/producer
  invalidation and independently retained finite controller recovery in the example owner.
- Track each external frame through final TX reports or explicit retirement, including
  cleanup frames and uncertain enqueue failures. Controller epochs reject old ingress;
  unknown retirement inhibits reuse without discarding operation results.
- Allow the next operation under the same axis reservation while old terminal results
  remain retained. Live prior work still requires explicit cancellation; no stop or replay
  is implied. The transport enqueue callback now receives the controller epoch.

### Fixed

- Added real application-owner loop-setting failure checks for uncertainty,
  retained acknowledgements, readback failures and unrelated-node progress.
  Removed an unused duplicate generation field from each owner request slot.

### Ordinary application CAN owner

- Add copied admission, per-axis/physical-peer reservations, fair bounded
  two-channel scheduling and immutable results with explicit release.
- Route all ingress through existing passive/SDO storage before observer copies;
  distinguish controller queue acceptance, actual TX and protocol confirmation.
- Preserve initial queue age across dispatch and retire active/queued work on
  peer invalidation; retain uncertainty and permanent SDO quarantine.
- Integrate public reads and confirmed loop settings, including pre-TX
  configuration withdrawal and checked new-epoch readback, plus a native example.
- Keep the owner outside the core package; urgent/cancel/recovery remain 24.

### Control and tuning groups

- Add five finite typed groups covering all 33 U16 tuning/control reads, with
  raw unknowns, per-field provenance, checked atomic getters and bounded work.
- Add explicit model-bound loop-selector settings using the existing reserved
  ACK/readback lifecycle; reject OL86-C closed loop and invalid candidates.
- Harden settings descriptor/mask/cursor validation before yielding work.
- Record exact evidence gates for other tuning writes, independent history/
  communication ownership and 95 generated read descriptors. No new motion API.

### Typed settings audit corrections

- Implement explicit 86C DI function/polarity and position speed/ramp settings;
  correct blanket blockers that confused absent software with missing device facts.
- Validate full candidates, actual control/state evidence and continuous owner
  reservation before work; retain per-write acknowledgements, unknown effects,
  exact readback and unchanged getter outputs on failure.
- Withdraw the actual configuration epoch before possible transmission; add a
  checked idle owner epoch update and explicit PDO-map restoration with sample
  qualification kept independent. No quarantine reopening or automatic commands.
- Add independent real fake-controller write/failure tests, standalone consumers
  and documentation. DO/filter/action and scale/limit/mode gates remain pending.

### Digital I/O reads

- Add four finite I/O groups through `prepareDriverRead/nextDriver/advanceDriver`
  and checked `getIo`, with all 23 raw read rows and documentary DI codes.
- Preserve reserved entries, unknown bits/codes, conflicting output addresses,
  terminal numbering and filter metadata; no electrical-level claim is inferred.
- Add offline usage, 7,230 native checks, installed/exported consumer coverage and
  explicit generated read ownership. Prompt 21 remains Partial: DO/filter writes,
  output actions and their partial-effect/invalidation contracts stay gated by
  the specific source facts in the I/O guide.

This repository contains planning/reference material and native service/API ownership proofs. No CAN library, firmware or hardware qualification is released.

### Added

- Three typed native Lichuan read groups covering nine direction/subdivision,
  software-limit and speed/ramp rows, with checked `getDriver`, per-field age,
  unknown raw values and an offline caller. They reuse the existing finite read
  engine. Prompt 20 remains Partial: no write-state or scale permission is inferred.

- Installed finite raw Lichuan identity, state and communication reads for 30
  explicitly assigned rows, with checked getters, per-field SDO/PDO provenance,
  conservative age/skew, retained aborts and an offline compiled preview.
  Read effects, model matching and disputed state interpretation remain unknown;
  Q20 still blocks a non-consuming probe, so prompt 19 is Partial.
- Independent fake-owner read tests and isolated installed/exported consumers
  cover every owned width/access rule, failure publication and invalidation.

- Added pure checked PDO layouts/decoding, complete SDO map-readback evidence and eight passive routes in the existing owner. Actual map contents, wire-sample provenance and capture freshness remain independent; reused routes require explicit producer/ingress retirement evidence.
- Generated the eight unverified EDS PDO templates and ten reviewed passive layout facts from the single ledger, retaining raw unresolved mode/velocity signedness and all existing SDO/write gates. No PDO configuration write, NMT inference, scaled position or completion is added.
- SDO terminals now retain supplied admission time and node lifecycle epoch so mixed stale readback results cannot certify a newer map.

- Added explicit typed CANopen NMT manager requests through the pinned native producer, with one retained local result, bounded deadlines and addressed/domain-broadcast invalidation. Queue/TX evidence remains separate from observed remote state; nothing starts or resets automatically.
- Added NMT versus SDO service eligibility, heartbeat-disabled reviewed probing/configuration, caller evidence-age policy and separate configured-TPDO receive admission. Known Stopped retires ordinary SDO work while retaining uncertainty and terminals; NMT Stop is not a physical motor stop.

- Added pure configured-route heartbeat/boot-up/EMCY codecs and a single passive projection in the existing optional owner's channel table. Independent capture/processing times, producer interval facts, NMT/SDO/error observations and four copied diagnostic records remain separate from drive state, outcomes and health.
- Added synchronous cache/axis invalidation on reset, binding/dialect/configuration withdrawal and controller recovery, including full-history and generation-exhaustion behavior. No heartbeat configuration, NMT command, drive action or channel reopening is implicit. The passive HB/EM implementation decision now uses checked owner projection with pinned native-consumer parity.

- Added SDO capture/processing precedence, separate retained raw observations, stale/unsolicited-response quarantine, explicit binding withdrawal and copied-TX eligibility checks. Unsupported reopening remains blocked without remote-session and local queue evidence; no reset/retry or device read permission is inferred.
- Added independent adversarial reconciliation tests for duplicate replies, different-value writes, every segmented TX cancellation boundary, delayed processing, clock limits, controller caches, alternate qualified channels and partial effects. Updated retained proofs to fail closed on pre-handoff traffic.

- Added bounded CANopenNode SDO lifecycle with two unique physical channel slots, copied requests, immutable overall/queue/response cutoffs, explicit TX versus protocol evidence and retained results. Unconfirmed failures quarantine channels across release; no automatic retry or controller I/O.
- Added expedited/segmented transfers through 32 bytes, checked unsized scalar normalization, full unsigned abort evidence and bounded unsupported-upload cleanup. Promoted the retained bridge into one optional application adapter; portable service values remain stack-free and independently packaged.

- Added deterministic reviewed Lichuan object generation, 194 compact profile-scoped descriptors, optional descriptive metadata and complete generated source/semantic coverage. Four disputed signed types and four reserved entries remain withheld or excluded; all read effects and write qualifications retain their gates.
- Activated exact object freshness in quick/full verification and CI, with malformed-ledger, deterministic, stale-byte and atomic-publication regressions. Added independent-header, installed/exported and catalogue-free consumers; generated metadata implements no typed operation or device support.

- Added pure checked CANopen SDO request/reply envelopes, explicit channel/binding/width correlation, unsigned and signed little-endian reads, and owned reply evidence. Valid aborts retain every bit; valid segmented initiation remains distinct from malformed input. CANopenNode remains the sole selected encoder/session engine.
- Added Classical BRS/ESI rejection, exhaustive frame/command checks, raw-buffer overlap/atomic-output regressions and actual CANopenNode-generated request tests. Isolated installed consumers and strict API documentation cover the new declarations; no device permission or live exchange is implied.

- Added production pure axis configuration, independent mechanical/encoder origins, exact position/rate preparation, wrapped-angle path primitives and reference-aware admission revalidation. Relative targets require their selected basis; observation age survives unchanged reconfiguration, and exhausted generations fail closed.
- Added offline units preview, installed/native axis consumers and independent coordinate, time, overflow, limit and binary32 regressions. Replaced proof coordinate arithmetic with the production API; synthetic I32 capabilities remain test-only. No device command or motion operation is implemented.

- Added production exact rational parsing/conversion, independent dimensional scales, all integer rounding policies and checked binary32 quantization with exact tolerance tests. Added explicit bounded radians approximation and installed C++11/C++17/no-RTTI consumer coverage.
- Migrated retained proof arithmetic and numeric types to production Units, preserving test-only N5/EPOS4 contrasts and profile-specific coordinate policy.
- Added quick/full verification with bounded commands, retained logs/artifacts, generated-version and actual CTest registration checks. Added Windows GCC quick and Ubuntu GCC/Clang sanitizer full CI with pinned actions and Doxygen source.
- Added strict Doxygen 1.13.2 and installed API extraction checks, deliberate checker/documentation failure tests, contributor/security guidance, formatting policy and a maintained current/planned verification table.

- Added the native C++11 `MotorControlCAN::MotorControlCAN` package with documented status, endpoint identity and Classical CAN validation; relocatable CMake installation, optional IDF registration and explicit source export. Development version 0.1.0 comes only from `library.json`, with checked-in deterministic `Version.h`.
- Registered the retained API/owner and multi-drive proofs under `test/`, plus independent-header, C++11/C++17/no-RTTI source/install consumers, stale-version and missing-public-dependency checks. Synthetic profiles and stack dependencies remain outside installation.
- Completed prompt 6 with concrete C++11 value/operation contracts and one fixed-capacity application owner around the selected CANopenNode client. Added copied read/target-write flows, retained results, deadline/retirement checks, urgent fairness and boot-up invalidation.
- Added core-only N5 stepper/BLDC, EPOS4 and proprietary-binding contrasts, independent scales and capability/ramp-dimension checks. Published five distinct architecture contracts and Doxygen for every public proof declaration; no installed profile or physical completion claim.
- Completed prompt 5 with a pinned CANopenNode C/C++11 fake-controller exchange, retained payload/results, asynchronous events, segmented transfers and failure/retirement checks. Selected one application-side engine while keeping the future installed core independent of stack/SDK dependencies.
- Recorded source-backed cancellation, deadline, callback and TWAI queue limits; preserved uncertain execution after controller handoff. Fixed an expired-frame handoff gap found during independent review.
- Added offline vendor inventory/hash/license validation, CMake hash guards and seven integrity regressions for the retained experiment. Recorded measured host object sizes separately from unmeasured embedded memory/timing.
- Completed prompt 4's source-backed N5 stepper/BLDC and EPOS4 servo contrast ledger, with test-only cases for exact coordinates, native units, frame formats, protocol routing and evidence limits. No additional driver or hardware support is claimed.
- Completed prompt 3 documentary review of every Lichuan entry/function, with per-field policy, four separate model records, source-backed decision tables and 21 bounded qualification gates. No CAN implementation or hardware support is claimed.
- Reviewed-schema guards and regressions retain exact feature owners, manual obligations and original conflict alternatives; reject unconditional writes, false non-consuming reads, erased gates and malformed review data.
- Completed prompt 2 source intake: a traceable Lichuan ledger for all 99 EDS indexes, 202 typed entries, 53 manual semantic claims, 24 unresolved conflicts and the `1018` count anomaly, with independent coverage fields and a source-byte validator.
- Added adversarial ledger-validator tests and integrated ledger accounting into the planning-package check.
- Started promptset execution with a live source/consumer audit, exact responsibility map, requirement coverage, executable backlog/roadmap and an explicit unknown CAN bench record. Original reference verification is separate from future ledger implementation and hardware qualification.
- Complete Lichuan EDS intake: 99 indexes, 202 typed entries, raw fields and original line spans, with a source-comparison integrity check.
- Detailed official-source motion, status, settings, I/O, PDO, commissioning and timing tables; pinned public implementations and 17 synthetic protocol fixtures with provenance and licenses.
- Focused concrete evidence in 40 numbered prompts, a reading map, and an explicit source-check/correction loop in every prompt through COMMON and AGENTS.
- Audits of MotorControl-RS, sibling I2C libraries and the FieldCore consumer boundary, with source revisions and retained verification evidence.
- Manufacturer manuals, EDS and multi-drive protocol research with local provenance and integrity manifests.
- A 20-stage implementation promptset for a portable C++11 stepper/servo library, starting with Lichuan Classical CANopen.
- Concrete API/status/owner/health conventions, continuous documentation and Doxygen requirements, maintainability guidance and task-based subagent/model selection.
- An offline planning validator for prompt structure, requirements, links and reference hashes.

### Changed

- Unified author, copyright and contact metadata: THYMOS Solution s.r.o., Jan Havelka, info@thymos.cz.
- Moved pure PDO evidence/time value types into installed headers, forwarded by
  the existing adapter; shared bounded route comparison avoids duplicate policy.
- Assigned all readable ledger rows separate read owners and read coverage;
  corrected the `2000/2001` ZH86 source citation from PDF page 18 to page 17.
  Whole-object/write coverage and unqualified read effects are unchanged.

- Corrected the PDO blocker rationale: CiA documents the conditional remapping procedure. Q17 now separates Lichuan applicability, changed timing settings and sample qualification so an established narrow subset need not wait for unrelated facts.

- Recorded the Prompt 18 PDO configuration blocker and expanded the reviewed Q17 evidence requirement for edit order, allowed states, readback, timing and persistence. Existing passive PDO support is unchanged; no remap/settings API is claimed.

- Corrected initial network attachment to preserve original SDO service-proof
  time and origin, with independent matching-response history across channels.
  Older or unknown-capture responses no longer erase a valid newer service proof.
- The retained proof facade now forwards processing-only receive timestamps as
  unknown capture; queued passive traffic cannot qualify after a reset through
  a fabricated capture time.

- Clarified that SDO freshness premises cover individual segments during a transfer. Added toggle-wrap ambiguity counterexamples and all segmented-upload cancellation boundaries; corrected a test's caller-time order. No runtime state or device permission changed.
- Split the original 20 implementation stages into 50 complete prompts numbered 1–50, with smaller scopes, explicit prerequisites and focused completion checks. Preserved original obligations in a scope map and historical archive.
- Moved owner/adapters before motion evidence, retained the early conditional experiment path, and separated CLI, runner and qualification work into bounded assignments.
- Added targeted shared-contract reading, single-prompt/range execution instructions, a checked sequence manifest and regression checks for numbering, prerequisites, scope ownership and commit/sync closure.
- Expanded every stage with concrete file/API contracts, failure cases, documentation duties and work splits.
- Refreshed source-backed naming, including RS owner admission/service methods and the distinction between operation results and application health.
- Clarified late SDO reply ambiguity, fixed operation deadlines, explicit stop outcomes and staged native-feature coverage.
- Adapted RS/I2C agent guidance for CAN: one branch for the full promptset, verified commit-and-sync checkpoints during and at the end of each prompt, lead-owned Git operations, proportionate CI, failure investigation and reference maintenance.
- Clarified branch creation: each new promptset execution starts a new dedicated branch, then reuses it across all stages and resumed sessions; maintenance audits do not start implementation.

### Fixed

- Reject missing/null ownership for readable ledger entries, preventing history
  and deferred communication/PDO read obligations from disappearing silently.
  Independent prompt-19 review found no runtime defect; its Q20 probe gate remains.

- Fixed matching server aborts being ignored while the next SDO segment was staged; pending TX is now retired before processing the abort. Delayed controller confirmation for the latest live handoff now remains valid after a nonfinal reply, until the next handoff supersedes its token. Independent upload/download regressions preserve quarantine, deadlines and immutable terminals.

- Fixed object catalogue generation for supplementary Unicode and C++11 trigraph/escape boundaries; invalid UTF-8 surrogates fail before publication. Generated coverage now retains each documentary disposition and all three RPDO1 source mapping words.

- Fresh independent prompts 10-11 audit corrected a stale retained-proof unit/rounding comment and an ADS1115 source citation. Axis/reference arithmetic, CAN/SDO checks and isolated package consumption passed new independent probes and integrated verification; no executable change was needed.

- Independent prompts 7–9 audit made quick-mode omissions explicit in verifier summaries, added a useful failure for empty tool-version output, and corrected stale package inventory and floating-environment documentation. Arithmetic and package consumption passed independent review.
- Corrected the adapted directed binary64 conversion to check both neighboring directions; rare rounded-operand underestimates now return the closest toward-zero value, with independent regression vectors.
- Allocated retained verifier directories atomically so equal Windows clock readings cannot collide; the retention regression now fixes the clock deliberately.
- Preserved arbitrary 32-bit SDO abort words at the experimental C/C++ bridge without an invalid enum load, found by the new GCC/Clang UBSan jobs. Added upload/download high-bit regressions.

- Fresh independent prompt-6 audit clarified the fake owner's fixed per-call RX/TX/event budgets and zero-budget behavior. Additional core/owner probes and all maintained checks passed; no runtime correction was required.
- Fresh independent audit of prompts 4-5 corrected EPOS4 unit configurability, retained N5's already-set-bit4 profile-position entry trigger, and added missing ramp-dimension and optional brake/calibration/missing-mode fixture specifications. The native stack experiment passed fresh ownership/failure/boundary review without a runtime change.
- Corrected fault-reset edge wording, native mode/action ownership and per-entry manual citations. Kept unknown limit/offset/feedback units, peak-current meaning, model-specific output conflicts and raw identity acquisition distinct from qualified behavior.
- Rechecked prompts 1-2 independently: completed the 126-path source-map check record, retained ZH86's same-manual DO contradictions and the separate 57C statusword contrast, and hardened ledger/planning validation for false applicability, missing conflicts and malformed rows.
- Removed the evidence-harness dependency on firmware-gated remapping/settings, preserving unfinished feature and owner-integration obligations; aligned numeric execution order with independent progress after a blocker.
- Clarified that stop/reset controlword arrows never require enabling first; added explicit repeated-stop and fault-reset trace requirements.
- Preserved the 57C manual's conflicting DO0/1/2 versus DO1/2/3 labels, separated SDO access from PDO eligibility, and required qualified provenance for delayed PDOs on reused routes.
- Added planning regressions for transitive evidence deadlocks and README prerequisite drift. Rechecked the five official PDFs and EDS without replacing their identical original bytes.
- Exposed conflicting DO addresses/functions, three status layouts, mode access, velocity sequence/sign, subdivision/soft-limit defaults and undocumented timing instead of treating generic CANopen or example code as firmware truth.
- Documented and rejected public-example SDO command/width errors, shared status, hidden persistence and arbitrary timing assumptions; kept absent following-error/automatic-tuning capabilities out of the new evidence requirements.
- Corrected velocity duration to start at successful preparation, matching RS, with queue/setup time included.
- Corrected SDO upload size/transfer assumptions and scoped non-changing read claims to reviewed objects.
- Clarified service eligibility with disabled heartbeat, first TPDO observations and NMT transition evidence.
- Moved catalogue freshness and console parity gates to the stages that implement their sources; narrowed multi-profile acceptance to the implemented scope and small shared contrast fixtures.
- Removed unnecessary repeated report/audit work while keeping current source inspection and documentation mandatory.
- Preserved original reference/baseline/evidence bytes in Git and added optional HEAD/index artifact checks; line-ending conversion previously broke 52 stored artifact hashes.

The [24 October prompt audit](https://github.com/janhavelka/MotorControl-CAN/blob/7183432652e83e40940966e5b1cec863325e39f7/docs/audit/PROMPTSET_REVIEW_2026-10-24.md) records the findings, fixes, source revisions and validation limits.

The [28 October correction audit](https://github.com/janhavelka/MotorControl-CAN/blob/7183432652e83e40940966e5b1cec863325e39f7/docs/audit/PROMPTSET_REVIEW_2026-10-28.md) records the new source-backed findings, live sibling delta and current prompt measurements.

The multi-drive architecture and test contrasts are plans. Nanotec, maxon and other researched products are not implemented or qualified drivers in this checkout.
