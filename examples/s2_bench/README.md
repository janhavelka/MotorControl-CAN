# ESP32-S2 board evidence harness

Protocol 17 acquires DRIVER before position and velocity trials. The host runner accepts
`--allow-pulse-limit-experiment` only for an attended `velocity --range-probe`.
An attended `enable` or `velocity` can request the guard's experimental word zero with
`--word-seven-release-experiment`. Both options are refused under the unattended waiver.
The optional final E/V field is a bit mask (1 for over-limit, 2 for release). In a dump
`TRIAL_GUARD` identifies the original enable, separate release and its outcome. Inspect the
word-seven acknowledgement, `2500` upload and release TX timestamps in the transfer trace to
measure the interval. `TRIAL_ENABLE_FAULT` reports the advisory. The shared console's
`enable-fault AXIS_ID status|ack` accesses the same per-node hold.

This is the OPTAK_FGI_2025 fixture, with ESP-Prog2 UART0 on GPIO43/44,
TJA1051 CAN TX17/RX16 and active-high silent GPIO18. The reported drive nodes
are 1 and 2 at 1 Mbit/s. These are explicit fixture facts, not library defaults.
The normal installed core, application, receive owner and CANopenNode adapter
are shared with the other examples. P4 is not supported by this firmware.

The fixture's single CanTask runs both the evidence routes and the shared console on core 0.
After `s`, the four `TIMING` records (`pass`, `phase`, `twai`, `bench`) are followed by `CAN_TASK` and six `CAN_QUEUE`
records. The task record reports passes, passes per second over the last completed window, last
service time, worst gap and execution time in microseconds, passes over 2 ms, minimum stack in bytes,
driver install attempts/failures and the task watchdog subscription, block code, SDK error and feeds.
The six queues are commands, retained results, event notifications, TWAI TX slots, driver RX frame
copies and owner diagnostic trace. Each reports current depth, capacity, high-water mark and overflow.
The console and headless job use the same runtime after `o`; firmware startup issues no drive command.

Build with the pinned ESP-IDF 5.5.5 tool environment:

```text
python scripts/check_firmware.py --target s2 --idf-path PATH_TO_IDF --idf-python PATH_TO_IDF_PYTHON
```

The shipped bench image has three adapter slots (`CONFIG_MOTORCONTROLCAN_SDO_CHANNELS=3`).
It loads the saved axis declarations before the first CAN command. An empty store declares
controlled nodes 1 and 2 and leaves the third slot free. `nodes` lists the inventory and
`nodes slot S` reports a zero-based slot. Adding an absent node or changing a role sends no
CAN frame. A disabled row remains visible. The legacy absent-node soak requires an enabled
controlled declaration for node 3 in slot 2.

Typed trial lines take CANopen addresses 1?127 and resolve them through the table. The owner
serializes bench execution. Paired arming uses the sole other enabled controlled entry and
refuses an ambiguous pair. An active trial reserves its addressed rows. A separate controlled
row can run console operations and independent stop requests. The historical raw/PDO fixture
recipes retain their recorded addresses and slot assumptions.

Protocol 20 reports enabled controlled addresses in `PONG controlled=` and occupied trials as
`records=NODE:TRIAL,...`; a dash means empty. A new request for another row can move a settled
terminal out of the execution arena after its summaries are sealed. The archive owns an exact
copy of its header, summaries, operation terminals, CAN traffic and tail. The next request is
refused if storage is unavailable or the first route is still settling. Its existing record
is preserved. A node and trial ID together identify a record, so different nodes can use the
same trial ID. Request a dump with `T!dNODE,TRIAL,Kxxxxxxxx` and release with
`T!rNODE,TRIAL,Kxxxxxxxx`. The CRC covers the literal T and all bytes before `,K`.
`END trial` names both identifiers. The first accepted addressed dump seals the complete
export, including the tail count and loss flags. Repeating it yields the same bytes across
later CAN traffic and transfer to the archive. Automatic and single-key dumps can collect
additional tail frames until an addressed dump seals the record. The owner and input recovery
checks continue observing traffic throughout. Use addressed controls whenever several records exist.

The `memory` console command reports the internal and 8-bit heap and task stacks.
`memory node SLOT` reports the row's allocated session, motion, axis, result and archived
evidence bytes. These blocks use internal 8-bit RAM on this S2. The full route arena is
shared. Each archived record stores its actual rows and summary text. At boot the image reserves
up to two session-sized blocks for enabled controlled entries. Any runtime slot can claim an
unused reservation. An additional session requires one contiguous internal heap block when
explicitly requested.

This checks compilation and never flashes. Add `--temporary-root C:/Temp` when
that existing short path is needed for Windows compiler dependency files. For
a retained local build, from an exported IDF shell, use:

```text
idf.py -C examples/s2_bench -B .build/s2-bench-live -DIDF_TARGET=esp32s2 -DSDKCONFIG=ABSOLUTE_BUILD_PATH/sdkconfig build
```

Use the generated flash arguments with esptool, explicitly selecting the
identified board's port, S2 target and 115200 baud. The actual board's faster
460800-baud backup read failed; do not infer that speed is reliable.
No eFuse, full-flash erase or drive reset is part of the upload command.
On the fixture, use `scripts/s2_flash.py --flash` or `--reset`. Supply fresh
evidence that both axes are released and still. The [bench guide](../../docs/hardware_bench.md)
describes the reset guard and the attended procedure when the bench image
cannot supply those reads.

On startup S18 is set high and CAN stays disabled. A console request is one
fixed byte for these evidence controls, alongside the shared CLI described below.
They are not a raw CAN sender. `p` returns image identity, `c` initializes the local controller
once and lowers S18, and `s` returns cached counters and stack headroom. Normal
CAN mode acknowledges received frames after `c`. It sends no device request
until an explicit acquisition command. There is no retry or automatic recovery.

| Control | Explicit finite behavior |
| --- | --- |
| `p` / runner `ping` | Cached image/base/SDK identity and local startup facts |
| `c` / `start` | One local CAN initialization attempt; lower S18 on success, no device request |
| `s` / `stats` | Cached controller/owner counters and task stack high-water mark, then four `TIMING` lines, `CAN_TASK` and six `CAN_QUEUE` records (the timing windows restart) |
| `M` | PONG `pdo=4`: one `HEAP` line, internal heap totals and regions, the boot reservation, the record arena's occupant and the `RouteWork` bytes held (heap plan, below); sends nothing |
| `1`, `2` / `identity1`, `identity2` | Typed nine-field identity plan, selecting `MEASURED_U8` because `DECLARED_U16` fails on these specimens |
| `3`, `4` / `raw1`, `raw2` | Upload-only raw experiment on node 1/2, with the fixed 26-field inventory below |
| `5`, `6` / `persistence-read1`, `persistence-read2` | One reviewed upload of `2300:00` on node 1 or 2. Requires an exact U16 reply. No save or restore. |
| `v`, `b` / `motion-readiness1`, `motion-readiness2` | Separate finite 30-field upload-only readiness inventory on node 1/2; no motion command |
| `h`, `j` / `heartbeat1`, `heartbeat2` | Separate exact1017 experiment: require zero, write1000ms, read back; one attempt per node |
| `q`, `w` / `preop1`, `preop2` | Explicit addressed NMT Pre-operational through the same owner/TWAI result path |
| `n` / `network` | Two cached node snapshots and at most eight copied network events; no traffic |
| `m` / `tpdo1` | Node1 only: wait for qualified Pre-operational, nine exact baseline reads, six fixed mapping writes, nine exact final reads |
| `d` / `dump` | Reprint the retained record, without another upload |
| `r` / `release` | Release after output and local TX/cleanup retirement; never reopen or retry |
| `S...` / `scripts/s2_soak.py` | Finite communication soak, below; the one request longer than a byte |
| `X` / `soak-stop` | Stop a running soak after any started read settles |
| `[` / `]` | Arm one node 1 DEC-1 probe reply omission / inspect its retained record. The arming sends no frame. See the procedure below. |
| `T...` / `scripts/s2_bench.py --command readiness-actions` and the other routes | One named attended route, below |
| `A` / `trial-abort` | Withdraw the active route locally; sends no stop |
| `u` / `disarm` | Give back the heap blocks of every armed node that holds nothing (`BenchConsole::disarmAxis`), then the console's own blocks once no axis is left and it holds nothing (`BenchConsole::close`); one `DISARM` line with the reasons and the heap after it; sends nothing (console phase, below) |
| `x` / `close-sessions` | Close the idle route sessions so that `K`, `H` and the raw and PDO experiments can reserve their nodes again in this boot (backlog S15); sends nothing, no stop or disable; drops only the latest controlwords, keeps every fence, trial identity and cap; refused `reason=stop` while a session's latest word is one a regular stop can follow (backlog S34), so stop or release first |
| `N<node>,<o\|p\|s\|r\|c>` / `scripts/s2_pdo.py` | One addressed NMT Start, Enter Pre-operational or Stop through the owner; from PONG `pdo=5` also Reset Node (`r`, `81`) or Reset Communication (`c`, `82`), attended fault-recovery experiments only, which nothing else in the image sends |
| `P<seconds>`, `P<seconds>,c`, `P0` | Watch received frames for 1..3600 s at the driver tap; PDO protocol 7 adds compact `c` output; `P0` ends the watch; sends nothing |
| `R<node>,<t\|r>,<set>` | Nine uploads of one transmit or receive PDO set 0..3: communication `:01/:02/:03/:05`, mapping `:00..04` |
| `W<node>,<set>,<sub>,<baseline>,<value>` | One TPDO communication entry `1800+set:1/2/3/5`: exact read equal to baseline, one write, exact readback |
| `E<node>,<0\|100>` | The supported TPDO1 event-timer change on node 1 or 2: `1800:05` from raw 100 to raw 0 or from raw 0 to raw 100, through the profile's typed lifecycle (below) |
| `J<node>,<1\|255>` | PONG `pdo=6`: isolated TPDO1 transmission-type experiment or explicit restoration on node 1 or 2; one typed `1800:02` write and exact readback, with no SYNC, NMT, save or motion side effect |
| `C<capture>,<seconds>,<frames>`, `C0` | One bounded silent capture, 1..600 s and 1..128 stored frames, with every transmission refused and S18 requested high; `C0` ends it early (below) |
| `D<o\|p\|i>,<seconds>,<select>,<expect>` | Prompt 37: the library's `DiscoveryScan` over both configured nodes within a 1..60 s window, `o` passive (nothing sent), `p` one accepted `1000:00` probe per node, `i` nine accepted identity uploads per node; then host selection of node 1 or 2 (0 none), which sends nothing; `expect` 1 (with `i` only) compares the raw identity with the retained fixture identity (below) |
| `K<node>` | Prompt 38: all eighteen typed communication read groups of node 1 or 2, 95 uploads with one reviewed grant each, no write (below) |
| `H<node>,1000` | Prompt 38: the guarded `1017:00` commissioning on node 1 or 2, exact baseline raw 0, one write of raw 1000, epoch migration, exact readback; any other value is refused as syntax and no reverse transition exists (below) |
| `o` | The shared console's premise: both nodes' bench routes configured as every command configures its node on first use, and the controller's interface facts (interface 0, the running bitrate: 1 Mbit/s unless `bitrate reopen` changed it) given to the application; sends, selects and grants nothing (shared console, below). Console lines that name the interface need it: without `o` after a reset, `@ID nmt` is refused `nmt_admission_rejected` and `@ID config` shows `interface` and `bitrate_bits_per_second` null (image Y, 2026-12-15, runs 747, 753) |
| `@ID ...` | One JSONL line of the shared console ([cli_contract.md](../../docs/cli_contract.md)), collected whole and judged against the bench's activity before the console sees it (shared console, below) |
| `L` / `scripts/s2_bench.py --command link` | PONG `pdo=8`, prompt 55: `LINK interface` (TX lifetime, NO_LISTENER, pending expired handoffs, markers, reuse refusals, recoveries, the interface `state=available\|offline` with `offlineSince`, and `receiveLost` for an RX overflow episode), one `LINK node=N` line per node (reuse policy, unresolved, reuse stopped, resync pending, accepted correlation, presence observations, the node's counts by evidence class `answered`, `errors`, `misses`, and `notObserved` while a bus-level fault leaves the row at its last state), `LINK bus` (the TWAI error state, TEC and REC read at `t`, the error-callback counts `busErrors` and `arbLost`, and each one's change since the previous reading `prevT` by any reader, the console's `drv bus` included; bus evidence that names no node and locates no node or cable segment, guide rule C5; `known=0` with `state=unknown` while no TWAI node exists) and `LINK counters` (bus-off events, controller restarts started, succeeded and failed, RX overflows, client aborts sent, aborts received, resyncs), one per turn, in every state; sends nothing |
| `U` | PONG `pdo=8`, prompt 55's unplug check ([`LinkWatch`](LinkWatch.h)): a 120 s window, beside a soak at most, in which the image calls `CanBusOwner::recover` itself exactly once when a TX lifetime expires (`LINK_WATCH armed`, `LINK_EVENT` lines, `LINK_WATCH_END`). After that restart it probes each node whose route is still unresolved with an explicit marker (policy form, the binding's marker list), without waiting for NO_LISTENER to end: the owner starts no resync step while NO_LISTENER holds and this fixture sends no heartbeat or PDO, while the marker's ACK ends it. A probe that ends without reopening is followed by another after 1 s, only once its frame is locally retired, at most 4 per node and window (`kind=marker`, `kind=marker-result`). Sends nothing else |
| `y`, `z` / `--command marker1`, `marker2` | PONG `pdo=8`: one explicit drain marker read on node 1 or 2 through `admitDrainMarker` (policy form), for a route that no owner resync step reopens (after a boot-up, including one after `N<node>,r` or `N<node>,c`, a best-effort stop, a client abort, or an owner marker that failed); `MARKER admitted`, then `MARKER node=N ... reopened=` after its terminal, released at once. Until then a route on that node is refused `reason=unresolved` before it opens a session or sends anything. A route session left open across the reopening is refused `reason=reservation` until `x`; with no session open, the next route needs no `x`. Refused while a console operation, capture, trial, D/K/H record, soak or NMT result is held |
| `f` / `--command mixed-frames` | Prompt 63 item 6 ([`MixedFrames`](MixedFrames.h)): five reviewed non-CANopen frames on the CANopen fixture, 29-bit `0x18040601` and 11-bit `0x680`, `0x681`, `0x682` and `0x6DF`, each DLC 8 with payload `40 00 10 00 00 00 00 00`, sent once in order through one shared raw domain (`CanBusOwner::activateRawDomain`) with no retry. `MIXED begin`, owner, TWAI and node counters before and after (`MIXED counters`, `MIXED bus`, `MIXED node=`), one `MIXED frame=` line per frame with its owner result and SDK boundary record, a 200 ms `MIXED window` after each, the received frames listed (`MIXED rx`), then `MIXED end verdict=observed\|incomplete`: an observation, never a qualification. The run releases its results and deactivates the domain before the end line; a result still held is released later and reported once with `MIXED released`, and `f` answers `held` until then. Until `MIXED end` only `p`, `s` and `L` are served (`MIXED_ACTIVE refused`). `MIXED refused reason=...; nothing sent` while other bench work, a record, watch, console axis or request is in flight, without both fixture routes, when CANopen configuration claims a planned identifier, when the owner refuses the domain, or (`memory`) when the run's internal-heap block (5728 bytes on the S2, allocated at `f` and freed after the run, so no static RAM) does not fit |

The following restrictions apply to bench commands. The shared `@` console
has its own result storage. It can still serve local queries and accept
independent stop requests when their normal prerequisites hold. A stop
request needs an eligible axis and its outcome must be checked separately.

During a soak, `p`, `s`, `X` and the `P` watch have their usual roles.
Check the [command handler](main/main.cpp) for each gate. `L` reads
cached link data. `U` can arm one controller restart on TX expiry during
the unplug watch. The `y`, `z` and `f` commands have their own refusals.
The general soak gate reports `SOAK_REFUSED reason=active`. An `N`,
`R`, `W` or `E` line can report `PDO_LINE refused reason=active`.

At the route gate, while a record is held, only `p`, `s`, `d`, `r` and `A`
are served; anything else answers `TRIAL_REFUSED reason=active`. While a capture collects, its record is held or its
transmit gate stays closed, only `p`, `s`, `n`, `d`, `r` and `C0` are served; any other byte answers `CAP refused reason=active`
(`held`, `closed`), any other line `PDO_LINE refused reason=capture`, and a soak or trial line `reason=capture`. While a
`D`, `K` or `H` record runs or is held, every acquisition, NMT, route, soak and capture is refused (`PDO_LINE refused
reason=active` for a line); `p`, `s`, `d`, `r`, a `P` watch and, once a scan has ended, `n` are served. A bench response that finds the console queue full waits in
one retained buffer. The next bench command waits for that buffer. While the shared console retains an
operation, traces or scans, every bench command that admits owner work is refused with reason `console` (below).

### PDO stream sessions

The `N`, `P`, `R`, `W`, `E` and `J` lines (`PdoCommand.h`) end with a line feed and use decimal numbers. `scripts/s2_pdo.py run` sends a JSON plan of them, with single-byte commands such as `c`, `h`, `j` and `r`, and keeps one capture for the whole session. Each step waits for its expected reply; a refusal or silence ends the plan, and only a running watch is then ended with `P0`, counted from its `PDOW admitted` reply because its `PDOW_BEGIN` line can follow an `n` listing. An `n` step waits for `END network` whether the plan names it or not (5 s unless `end_timeout_s` says otherwise): the image refuses most commands until the listing ends. When a held record's terminal cannot be parsed, the copy is taken as damaged (console loss), not as a device result: the runner sends one `d`, checks the reprinted record instead and continues if it passes. If the reprint cannot be parsed either, or the record has no dump (an NMT result), one `r` releases it and the plan still ends, so the record does not refuse the next session's work. `d` and `r` send nothing on CAN, and a release keeps configuration and uncertainty. `--campaign LEDGER` holds the `s2_bench.py` campaign ledger's lock file for the whole session, refuses a busy, missing or broken ledger before anything is created or sent, and records the ledger's entry count and last digest in `session.json`; it appends no ledger entry. `--watch-wait-s S` (0 to 3600, default 0) lets the preflight wait for a watch an earlier session left running to print its `PDOW_END`, then ping once more; otherwise that session is refused `watch_running`. `scripts/s2_pdo.py analyze DIR` reports each received ID's frames and timing, every NMT request with its TX completion time, the first and last frame of each ID around it, heartbeat states and every PDO record read or write.

- **Watch** (`PdoWatch.h`): the TWAI tap copies every frame the adapter delivers into a 32-frame ring, without taking it from the owner, so the watch runs beside any record, NMT request or soak. SDO frames are only counted. Per ID it keeps count, gaps, mean and deviation, data changes and the last payload, and prints each frame as `PDOW_F` while the console has room. A frame's `hi` is the ISR clock sample at enqueue, an upper bound, so gaps include ISR and service latency. The offline analyzer interprets payloads only with a complete preceding TPDO readback, its actual standard data identifier and a complete watch. A visible edit, boot-up, or changed layout on the same identifier can withhold the decode while preserving raw statistics. Decoded values describe copied bytes. Motion evidence still requires the owner's qualification and a retirement boundary after route reuse.
- **NMT** (`N`): the owner admits one request at a time, with a 250 ms queue budget and a 5 s deadline; release its `NMT request` result with `r` before the next. TX completion is local evidence; the drive's state comes only from its heartbeat or from frames that follow. NMT Stop is not a motor stop, and in Stopped the owner refuses SDO until Pre-operational or Start.
- **NMT resets** (`N<node>,r` and `N<node>,c`, PONG `pdo=5`, 2026-11-13): Reset Node and Reset Communication, admitted exactly as the other `N` commands and sent by no other path. They are attended fault-recovery experiments: a boot-up that follows invalidates every fact about the node (its route epoch, sessions, reservations and evidence), as an unsolicited boot-up does. The boot-up also leaves the node's SDO route unresolved until `y` or `z`: a bench route on that node is refused `reason=unresolved` until then, and one whose session stayed open across the boot-up is refused `reason=reservation` until `x`. `scripts/s2_pdo.py` refuses one unless a `P` watch was started before it in the plan and not ended, so that the boot-up frame (`0x700` + node, one byte `00`) is in the record if one follows; `analyze` reports it under `nmt_resets`. What either reset does to a drive alarm, its parameters or its CiA402 state is not documented for this drive and has not been measured.
- **PDO record and write** (`R`, `W`): raw evidence experiments with one-use grants above the retained history on that slot. Earlier grants alone do not impose an order on `h`/`j`, `m`, `R` and `W`. `W` stays an isolated raw experiment; the supported event-timer change is `E`. A write changes only bit 31 of `:01`, or sets `:02` to 0..240, 254 or 255, or `:03`/`:05` to 0..65535. Each needs its PDO record read first, because an exact read of a different width would be aborted by the client and leave the node's route unresolved until an MCU restart. A write qualifies no sample and establishes no unit, persistence or drive effect.
  The runner checks the admitted node and slot, operation, node generation,
  request sequence, direction, widths, copied request bytes and acknowledgement
  for every field. Missing traffic or a dropped diagnostic tail stops the plan.
  For `W` the first upload must match the requested baseline and the last
  must match the requested value. A contradictory record stops the plan.
  Keep the raw capture and reconcile any possible write before reuse.
  A local dump repeats the held evidence without issuing another write.

  For both `E` and `J`, the runner compares the admitted node and literal,
  all nine original words, the single download and all nine final words.
  Only the requested field may change. A visible boot of the selected node
  interrupts the check, including during a compact watch. A peer boot alone
  leaves the selected node's evidence intact.

- **TPDO1 event timer** (`E`), host-tested and replayed once on node 2 in both directions (2026-11-06, [packet 7](../../docs/reports/bench_closure_18_33/packet_7.md#bench-replay-2026-11-06)): the profile's supported production transition, run by `PdoExperiment` through `prepareTpdo1Configuration` with an `EVENT_TIMER` request, `nextPdoConfiguration`, `notePdoConfigurationTransmission`, `advancePdoConfiguration` and `getTpdo1Configuration`. It writes only `1800:05`, from raw 100 to raw 0 or from raw 0 to raw 100, in qualified Pre-operational. It waits for a node heartbeat after its reservation, then makes nine exact baseline reads (`1800:01/02/03/05`, `1A00:00..04`), one acknowledged download (`2B 00 18 05 64 00 00 00` for 100, `2B 00 18 05 00 00 00 00` for 0) and the same nine reads again. The profile refuses before the write unless the drive is a CL86-C and the baseline is COB-ID `0x180+node` valid and standard, type 255, inhibit raw 100, count 3, `60410010 60610008 60640020 0` and the other literal; any other line value (200, 10 and so on) is refused by the parser. Scope is `FIXTURE_QUALIFIED` for these two specimens. Deadline 8 s; an admitted line sets the node's evidence age policy to 3 s for the rest of the boot, as `m` does, and a refused line leaves it as it was. It can repeat after `r`. Its nineteen grants use the increasing `R`/`W` sequence on that slot. A failure ends the record with the confirmed, first-effect and failed step and any uncertainty; nothing is rolled back or retried, and a restoration is a separate `E` line after a known outcome. An unresolved route is refused at the next reservation. The node's own TPDO1 route, if one is installed, is withdrawn before the write and again after the epoch advance, and the readback starts after that boundary, so the confirmed readback can be installed later. The values are raw: on these specimens raw 100 gave periods of about 101 ms on the S2's clock while Operational, and raw 0 sent no periodic frame while stationary; no unit, zero meaning or persistence is claimed. A confirmed change qualifies no PDO sample.

  The expected form of the output, not a retained capture:

  ```text
  E2,100
  PDO_CONFIG admitted node=2 raw=100; TPDO1 1800:05 raw only: nine exact reads, one write, nine exact reads; no retry
  PDO failure=0 lost=0 terminals=19 traffic=... confirmed=1 effects=1 uncertain=0 ackMask=01 cfg=2 migrated=1 gap=... node=2 transition=2 raw=100 lastStep=10 effectStep=1 failedStep=0
  RESULT ... (19 lines, the tenth the 1800:05 download), TRAFFIC ..., END PDO; map readback and sample qualification are separate; r=release
  ```

  `PDO_CONFIG refused; no work` names no reason: an active record, dump, network listing or NMT result, an exhausted identity or grant, or an invalid plan. The `PDO` header carries `node`, `transition` (1 map, 2 event timer, 3 transmission type), `raw` (the requested timer/type literal) and `lastStep`, `effectStep`, `failedStep` (step 1 is the first write, 0 none). Protocol 2 introduced `E`; the current source reports `pdo=8`. The runner refuses `E` on protocol 1 and refuses `J` on protocols 1–5 before sending the line.

- **TPDO1 transmission type** (`J`): `J1,1`, `J2,1` and the explicit reverse requests
  `J1,255`, `J2,255` use `Tpdo1Transition::TRANSMISSION_TYPE` with
  `ISOLATED_EXPERIMENT` scope. The nineteen-service lifecycle and 8 s deadline
  match `E`: fresh qualified Pre-operational heartbeat after reservation, nine
  exact baseline uploads, one U8 `1800:02` download and all nine final uploads.
  The baseline must contain the opposite type, COB-ID `0x180+node`, inhibit raw
  100, event raw 0 and the original count-3 map above. Whole-candidate validation
  refuses other values before writing. The node's configuration/map confidence
  is withdrawn before possible TX; failure retains partial/unknown effects.
  Release the PDO record with `r` before another command. Restoration is a
  separate `J<node>,255`; no save, NMT change or automatic restoration occurs.
  Grants share the increasing per-node `R`/`W`/`E` sequence. The runner requires
  protocol 6 and checks all nineteen identities, widths, baseline/readback values
  and the sole wire write before continuing. Stored readback establishes no
  synchronous sampling or firmware-wide capability; see [prompt51](../../docs/reports/prompt_51.md).

**Finite host SYNC.**

The shared console exposes `sync inspect`, explicit `sync arm`, `sync once`,
`sync period MS COUNT`, cached `sync timing` and `sync latency`, `sync disarm` and `sync resolve EVIDENCE_ID`, each through
an `@ID` line. The [SYNC guide](../../docs/sync.md) owns the fixed-origin timing,
exclusive-producer premise, immutable terminal and local retirement contracts.
Use the actual returned operation ID with `result ID` and `release ID`.
No startup or recovery path arms production. `LOCAL_TX` is local controller
evidence only, and local disarm is not a motor stop or remote RPDO withdrawal.

`J` changes the stored type only; SYNC production is separately requested.
The [clocked Shutdown check](../../docs/sync.md#ten-millisecond-shutdown-check)
uses the isolated controlword map on a released drive. Its 0006 has no
start edge. A synchronized start still needs buffering and withdrawal evidence. Q27 still gates qualified same-cycle
samples. Initial specimen observations and exact captures belong in
[report51](../../docs/reports/prompt_51.md). Prompt54 adds a bounded 30-minute,
10 ms diagnostic runner; its software support does not establish sustained hardware
performance. No flash write may run during production or motion on this S2 image.

PDO protocol 7 adds `P<seconds>,c` and raises the watch limit to 3600 seconds.
`scripts/sync_watch.py` requests one 180000-slot schedule and a compact watch
through the same console and owner. It streams exact received UART bytes to
`rx.bin`, keeps bounded RX metrics and cached aggregate SYNC timing, and uses a
fixed outer deadline without replay. It records no per-frame raw SYNC TX.
At 115200 baud the output margin for two 100 Hz TPDO streams must be measured;
sequence, CRC, queue and controller losses remain visible failures. A `PC` line
that fails or lacks its CRC, holds a non-ASCII byte or repeats a sequence number,
and a jump in the watch sequence, are capture gaps: the watch continues, the
damaged line is never decoded, and the `watch` object in `summary.json` gives `capture_gaps`,
`damaged_lines`, `missing_records`, `lost_frames` and, for the first 64 of
each, `bad_lines` (rx.bin byte offset, host read time, reason, hex) and
`sequence_jumps`. Counts and intervals exclude the gaps, no interval spans
one, and the first error reads "wire capture has N gaps", so the result fails.
A `PC` line with an intact CRC but a bad field, and a damaged `PDOW_` or JSON
line, still end the capture: they carry no CRC that would show damage. A short
10 ms capture exposed print-queue overflow despite complete local SYNC and
native TPDO counts; the compact path now permits up to 48 extra output-only
byte attempts per turn (64 total), with no input, idle, CAN or buffer change.
The native pressure regression passes, while corrected hardware throughput
still requires measurement. See the
[diagnostics procedure](../../docs/bench/20261116-p54/diagnostics.md) for the exact
compact format, runnable commands and timing limits, and
[report54](../../docs/reports/prompt_54.md) for actual qualification status.

The raw inventory is `1000:00`, `1009:00`, `100A:00`, `1018:00..03`,
`2000:00`, `2001:00`, `1800:01/:02/:03/:05`, `1A00:00..04`, `6041:00`
`6061:00`, `1017:00`, `2100:00`, `603F:00`, `6064:00`, `2201:00` and `606C:00`. Each inventory upload has four-byte capacity, server-indicated actual size
and unknown read effects. There is no arbitrary object selector or write sender.
The separate readiness inventory is `1001`, `603F`, `6041`, `6061`, `2100`,
`2101`, `6064`, `606C`, `607A`, `6081`, `6083`, `6084`, `605D`, `60FF`,
`2200`, `2201`, `2202`, `607D:01/:02`, `2500`, `2501`, `2400:01..08` and
`60FD`. It retains exact server-indicated bytes and unknown read effects;
it does not establish a safe enable predecessor, motion scale or physical
input state. It has its own one-attempt latch per node, so it may follow a
released baseline inventory without repeating it.

For the [prompt 61 baseline](../../docs/reports/prompt_61.md), use `persistence-read1` or
`persistence-read2` on a fresh route with the node released, stationary and free of alarms.
Each node has a separate allowance of one admission per MCU boot, consumed even on a failed
read. The ordinary `driver read persistence` command still refuses this object under Q20.
The read effect is unknown. A value of 2 does not prove that flash programming finished.
Check survival through readback of the individual settings after a drive power cycle.

The runner's exit 0 means admission only. Exit 2 means refusal and 1 means no matching reply.
Check the capture with `python scripts/s2_evidence.py --require-complete --expect-terminals 1 CAPTURE_DIRECTORY`.
Inspect the retained `RESULT` for `2300:00` and its two little-endian bytes. Use `dump` to print
the record again without traffic, then `release` after inspection. Neither command grants another read.

Typed identity, each active discovery target, the communication reads and typed heartbeat commissioning
copy the selected node's service timeout at admission. An explicit drain marker uses the node's
marker override when set, otherwise its service timeout.

The fixed raw inventory, raw heartbeat and reviewed PDO experiment plans retain their explicit
250 ms service timeout. They use that interval for the shared TX queue cutoff and for the reply.
The inventory and raw heartbeat deadline is 5 seconds and the PDO deadline is 8 seconds.
These are host policies. The fixture requires exclusive ownership and an externally
established fresh SDO server session. Restarting the MCU does not establish a
fresh remote session after an uncertain transfer.

The raw collector uses the ordinary owner with one exact one-use adapter grant
per field. The typed collector uses `DeviceEvidence::requestExperiment`; both
retain external review references and unknown read effects. Neither changes
the generated read policy or establishes production service qualification.
One accepted inventory consumes the node's inventory latch even on failure, shared
between its typed and raw controls. Heartbeat and PDO experiments have separate
one-attempt latches and increasing exact grant/operation identities. Release does not remove uncertainty,
reopen an SDO channel or permit repetition of that experiment.

For a sequence of attended trials, confirm attendance once with the operator
and pass `--attended` on each command while the independent drive-power
cutoff is in hand and the shaft marks are visible. This skips confirmation
codes and optional observations. Use `--fault-led prompt` for an explicit
LED check. Interactive confirmation also accepts `yes`, `attended` or
`attended for all`. Keep using distinct trial numbers in scripts for the
[campaign ledger](../../docs/hardware_bench.md#attendance-and-trial-records).

The finite serial runner verifies the ESP-Prog2 USB identity, sets neither EN
nor BOOT, sends one byte and saves raw output plus request metadata:

```text
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command ping --seconds 2 --output NEW_EVIDENCE_DIRECTORY
```

For an admitted raw experiment, the operator uses `start`, `raw1`, `release`,
`raw2` and `stats` as separate requests with a new output directory each time.
For example, the already reviewed node-1 request was:

```text
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command raw1 --seconds 5 --output NEW_NODE1_EVIDENCE_DIRECTORY
```

This documents the procedure; another run still needs its actual reviewed
fixture/session and finite experiment. The runner never resets the MCU,
automatically retries a write or interprets captured text as command acceptance.
It opens the port with DTR and RTS deasserted. Boot output in a capture
(`S2_BENCH ready`, `MCU reset reason=`, `ESP-ROM:` or `rst:0x`) is an unrequested
restart: `request.json` keeps it as `unrequested_restart`, the runner prints an
`ALERT` at once and after the dump and exits 5 (4 when a motion alert applies).
Boot output during the initial ping, including a standalone ROM row or
another image's banner, blocks the trial before reservation. An unresolved
boot fragment also prevents sending. Read both nodes again before new work.
An addressed dump or release needs the exact retained node and trial in
the ping and a matching reply after the request.
`s2_flash.py --flash` and `--reset` read the boot of their own restart before
they exit, so the next open does not receive it. An open that catches a boot
from any other reset (EN, power, esptool by hand, `--reset-en` of the probe
runners) reports it.

Use only the confirmed port/USB serial for this fixture. Every output directory
must be new. Capturing bytes is not an assertion that the firmware accepted the
request. Compare the reported ELF hash with the build record. The Git revision
is the build's base commit; retained source hashes identify any working changes.

Output is bounded and does not delay CAN service. Raw history holds 30 terminals,
112 traffic copies and a separate 16-entry post-terminal tail. The collector waits
for each preceding accepted TX's final report before granting another field;
the deadline stays fixed and no refused grant is replayed. Its first terminal
facts remain frozen while the tail can retain later reports/cleanup. The earlier
typed width-mismatch captures have no such tail and are explicitly incomplete
continuous bus captures.

The original 8192-byte stack was insufficient for the compiled typed acquisition
call chain. Preflight now uses owned record scratch, and the task has 16384 bytes (12288 until 2026-11-17;
`scripts/check_stack.py` keeps the known chain within 8192).
The owner task uses 512 bytes of its stack for formatting output. Pending
output has separate static storage so another line cannot overwrite it.
The [two-axis measurement](../../docs/bench/20261216-sync/README.md#restoration-and-s2-memory)
records the heap layout before and after the change on the S2.
The [live report](../../docs/reports/2026-11-02_s2_live_connection.md) retains the
failed reset, compiler stack facts, pacing defect and corrected runs separately.

The earlier connection checkpoint
[node-1](../../docs/bench/20261102-s2-raw-fixed-node1/rx.txt) and
[node-2](../../docs/bench/20261102-s2-raw-fixed-node2/rx.txt) records each contain
20 successful raw uploads. Both indicate one byte for `1009=0x0C` and
`100A=0x20`, versus the retained EDS U16 widths. The default typed identity path
(`DECLARED_U16`) rejects the width mismatch; an application that has established
its fixture selects `IdentityWidths::MEASURED_U8` explicitly, and nothing detects
it. Raw success does not revise the EDS metadata or establish a human firmware
version. On 2026-11-04 both specimens answered the EDS U8 counts `607D:00` and
`60FE:00` with two bytes of 0 ([trial 313](../../docs/bench/20261104T1405Z-settings2202-node1-313/rx.txt),
[trial 303](../../docs/bench/20261104T1309Z-io-node1-303/rx.txt) and their node 2
records), so the `settings-2202` route's `SOFT_LIMITS` reads and the
`readiness-io` route's `IO_OUTPUT_COMMAND` read select
`CountWidths::MEASURED_U16`; every other group keeps its declared widths. Raw `6041/6061` values establish neither
operation-mode meaning nor physical standstill.
The [post-run counters](../../docs/bench/20261102-s2-raw-fixed-stats/rx.txt)
report 40 RX/40 TX, zero errors/drops and 9852 bytes minimum remaining stack.
These runs establish the computer/probe/UART/CAN/two-drive connection, with
unknown read effects. No PDO write or motor action was sent in that earlier
checkpoint. The later [NMT/TPDO checkpoint](../../docs/reports/2026-11-02_nmt_pdo_checkpoint.md)
records heartbeat acquisition, addressed Pre-operational and the fixed TPDO1
map change with complete readback. Prompt18 is Partial; broader PDO and
motor/electrical/sustained qualification remain pending.

The later user physical power cycle and fresh readback found node1 back at
producer0/map3 without save/restore, for that one cycle only. Both nodes then
completed 30 readiness uploads. Nonzero retained `607A=5000`/`60FF=120`, mode0
and configured DI functions remain admission questions; no motion command or
blind enable sequence is implemented. No input assignment was changed.

The heartbeat experiment has three exact U16 services and stops if the baseline
is not zero. Its one download changes producer timing; this does not configure
a drive host-loss response. The effective producer fact becomes unknown before
possible TX and is published only after matching final readback. No automatic
restore or save occurs. The 1000ms value is an explicit experimental choice.

NMT uses a tagged owner transport identity and retains its own result. TX
confirmation does not confirm the remote transition. Release the result with
`r` after retaining it, then inspect `n`; a fresh post-handoff heartbeat is
required. No NMT reset/start/stop is hidden in any command.

The fixed PDO experiment (`m`) is documented in
[the reviewed procedure](../../docs/reports/2026-11-02_pdo_motion_plan.md).
Its scope remains `ISOLATED_EXPERIMENT`; only the `E` event-timer change is the
supported production subset. It preserves COB-ID, type255, raw
inhibit100, event0 and inactive slots, changes the active map from status/mode/
position to status/position, and stops at the first failure. Every queued
service carries a Pre-operational prerequisite rechecked through SDK submission.
Partial or uncertain changes are retained without rollback. Complete readback
confirms contents only; samples remain unqualified. After the epoch advance
that precedes the final reads, the harness withdraws the node's TPDO1 route once
more and reads back strictly after that boundary, so an application can install
the published readback with `configurePdo`; the bench configures no PDO route.
No motion is implemented by this harness.

The S2 reports exact capture as unknown and retains separate conservative
ingress bounds. See [the timing proof](../../docs/adapters/twai_receive_time.md).
A processing timestamp is never relabeled as arrival. A boot-up is recorded
only when an actual matching `00` event is received; absence of such an event
is not proof of a fresh server session. Network history and serial output are
bounded, with loss/truncation reported explicitly.

### Silent capture

`C<capture>,<seconds>,<frames>` ([`SilentCapture.h`](SilentCapture.h), packet 4) records copies of what the ordinary owner
receives for a stated time, into a record of stated capacity, while the tap's transmit gate refuses every submission and
S18 requests the TJA1051 Silent mode. Entry is refused unless the controller runs, nothing is queued or active, and every
slot, the NMT handoff and the tap prove local TX retirement; unknown retirement refuses. The gate closes before the silent
request. At the end the copies stop, S18 is requested low, and the gate opens only once the owner is idle and retired
again. The record (`CAP_REC`, `CAP_TIME`, `CAP_LEVEL`, two `CAP_CTRL`, two `CAP_OWNER`, `CAP_IMAGE`, one `CAP_F` per frame,
`END capture`) is printed after the end and released with `r`. `SilentCapture` is allocated from internal heap on first
use (7608 bytes on S2, measured with the pinned compiler). PONG reports `pdo=3` and `capture`, 1 while a capture
collects, its record is held or its gate is closed. The controller stays in normal mode: the record shows what the
software refused and received, never that the bus saw no ACK or TX from the S2. Lines, refusal reasons and limits are in
[hardware_bench.md](../../docs/hardware_bench.md#silent-capture).

### Discovery, communication reads and heartbeat commissioning

PONG `pdo=4` adds three lines, each one held record released with `r` and printed after its terminal through the same
dump path. [`DiscoveryBench`](DiscoveryBench.h) (`D`) runs the shared `DiscoveryScan` over the firmware's own `ProbeApp`,
owner and service store with a zero owner budget, so the ordinary firmware turn stays the only owner progression; it copies
each upload terminal and then makes the requested host selection through `ProbeApp::select`, which reads cached route facts
only. [`CommunicationReads`](CommunicationBench.h) (`K`) reads `NETWORK`, `NODE_SETTING` and the sixteen PDO records in a
fixed order, each group through `prepareCommunicationRead`, `nextCommunication`, `advanceCommunication` and
`getCommunication`, with one exact reviewed upload grant per unqualified field (Q20) from the same increasing per-slot
sequence as `R`, `W` and `E`. [`HeartbeatCommission`](CommunicationBench.h) (`H`) runs the profile's `CommunicationContext`
for the reviewed `1017:00` raw 0 to raw 1000 transition (scope `ISOLATED_EXPERIMENT`) and is the only one of the three in
the download dispatcher; it refuses before anything is sent unless the node premises of the owner's epoch migration hold
(`SdoClient::configurationEligible`): `reason=service` without ordinary service, which an accepted `D` probe or identity
scan after any `N` line provides, and `reason=transition` while an `N` line's transition is pending, which at producer
time 0 lasts its whole 5 s window. `K` and `H` refuse `reason=reserved` while an open route session keeps the axis's
reservation, until `x` closes it, and `reason=grant` if their identities are not above the channel's last grant, from
which the image continues them. The three records are 5784, 9712 and 10168 bytes
on S2 (pinned compiler, `sizeof`) and live in the shared record arena of the heap plan below.

[Raw admission](main/main.cpp) uses [`reserveRawExperimentIds`](PdoExperiment.cpp)
to raise the starting identifiers for `3`/`4`, `h`/`j` and `v`/`b` above
the channel history. Node 1's one-shot `m` needs space for 24 consecutive
grants and both operation IDs. A high grant from `K`, `H`, `R`, `W` or `E`
alone does not require rebooting. Exhaustion, held records, failed prerequisites
and unresolved routes can still prevent an experiment. Typed identity
`1`/`2` does not consume these raw grants. Same-boot map changes and
restoration still need [live evidence](../../docs/reports/residual_software_audit.md#bench-grants).
Lines, refusal reasons, runner checks and plans are in
[hardware_bench.md](../../docs/hardware_bench.md#discovery-communication-reads-and-heartbeat-commissioning).

### Heap plan

The S2 allocator tries eligible regions in SDK capability-priority order. The region after `.bss` is the only one large enough for the
route or a session. On 2026-11-09 the image at `8293b3e` refused a node-2 route after a node-1 one
(`TRIAL_REFUSED reason=memory`): after `BenchRoute` (42624 bytes) and the first `AxisSession` (35592) the largest free
block was 34816. [`BenchHeap.h`](BenchHeap.h) and `main.cpp` now (1) keep the raw, PDO, `D`, `K` and `H` collectors in one
shared arena of 23688 bytes instead of static DRAM, as only one of them ever holds a record, which moves `_heap_start`
from `0x3FFDDC20` to `0x3FFD2800` (that region from 123872 to 169984 bytes), and (2) reserve `BenchRoute`, both
`AxisSession`s and the arena (and `RouteWork` until 2026-12-05, below) once at the start of the owner task, largest
first, before the console, the controller or any command allocates. The first route then attaches both nodes' sessions
from their reservations; a refused reservation falls back to the ordinary heap on first use, as before. Since
2026-12-07 the soak is an arena occupant too (backlog S29): a soak and any of those records already refused each other,
and its own 11312-byte block, taken on first use and never freed, kept the soak and two console armings from fitting
beside the console. It leaves the arena after final console queue acceptance, release of owned work and restoration of the marker budgets. The watch and
capture stay lazy. Replacing the arena's occupant restarts that collector's own last-identity check; the firmware's
identities still increase. `M` prints the totals and each internal region as `start:size:free:largest` in
heap-walk order, the reservation mask (bits route, session 1, session 2, arena: `0f` when all are granted; images
before 2026-12-05 had a fifth bit, `RouteWork`, and printed `1f`), the arena's occupant
(0 none, 1 raw, 2 PDO, 3 `D`, 4 `K`, 5 `H`, 6 typed acquisition, 7 route, 8 soak, 9 the console's commissioning
helper since 2026-12-10) and last `work=`, the bytes `RouteWork`
holds at that moment (0 when none is placed; earlier images print no `work=`). It sends nothing.

On image `27b439ea` the second independent console arming refused with 18,340 bytes free. The first
arming had left one extent large enough for the motion object (7,424 bytes then, 7,448 at `fbb506ac`). The next largest extent was
4,436 bytes and the combined arming evidence and record slots needed 4,512. Each axis now allocates its
motion object, 3,104-byte arming state and 1,408-byte record storage separately, largest first. An
allocation failure returns every new block before publishing the attachment. Existing per-axis
observations and retained results keep their original storage and lifetime.

On image `fbb506ac` (2026-12-05) the second console arming (`TB1` then `TB2`) still refused `reason=memory`. After `o`
the heap had 15,796 bytes free with a largest block of 7,680, and after `TB1` 3,824 free with a largest block of 1,280.
Each arming places a 7,448-byte motion object, a 3,104-byte arming state and 1,408 bytes of record slots, and a pair
arming (`Te`) places both nodes' blocks at once. The image now makes three changes:

1. `RouteWork` (9,408 bytes) is allocated for each route that needs it instead of at boot. `routeNeedsWork` in
   [`BenchRoute.h`](BenchRoute.h) names those routes: the settings routes, save and restore, the three velocity
   routes, `home`, the limits snapshot, travel cases and an observed move. `BenchRoute::begin` refuses the same set
   by the same predicate. No arming needs the block. When the heap cannot give it, the route is refused
   `reason=memory` before anything is sent. The first image of 2026-12-05 never freed it, so such a route run
   before the armings kept its 9,408 bytes until the next boot. It now goes back to the heap once the route's record
   is released (`r`, `T!r` or an archive) and no route session is busy (`BenchRoute::detachWork`): until then the
   route's contexts point into it, and a session borrows a travel case's axis and witness in it until its move or
   velocity ends. The owner task gives it back after each route service, and before a route that does not need it
   places anything. Nothing kept after the route lives in the block: the limits snapshot an arming copies stays in
   `BenchRoute`.
2. The console's commissioning helper (`ProbeCommissioning`, 15,728 bytes) is placed only once every controlled
   node has its axis, over the first node armed, and is tried once. Before, it was tried right after the first
   axis, between a pair arming's two placements. Without it the console's persistence commands stay refused.
   Superseded on 2026-12-10: the helper now lives in the record arena (below).
3. Static DRAM shrinks by 2,160 bytes, which moves `_heap_start` from `0x3FFCF258` to `0x3FFCE9E8`. The
   reviewed experiment plans (identity, raw evidence and the PDO experiments) live in the record arena's tail,
   past the record that copies them, instead of a 1,016-byte static block. The owner task's four line buffers share one 512-byte
   buffer. `FirmwareProbe` is constructed in place, which drops newlib's atexit tables (408 bytes).

Whether both armings fit after `o` depends on the runtime layout, which only the `M` line after `o`, `TB1` and `TB2`
measures. On the 2026-12-05 image with no route before `o`, the `HEAP` lines read 27,312 bytes free with a largest
block of 13,824 after `o`, 15,340 and 7,680 after `TB1`, and 3,368 and 1,280 after `TB2`: each arming took 11,972
bytes, its three blocks with a 4-byte header each. A `RouteWork` held through the armings leaves less than one
arming's bytes after `TB1`, whatever the layout.

Plan for one armed console node at a time. Two armings fitted on image K, but the second failed on
images O and P ([S65](../../docs/backlog.md)). The `T` routes can use both nodes without console arming.
[Runs 1003 and 1004](../../docs/bench/20261216-sync/README.md#startup-regression) selected each startup axis in turn.

When checking whether two armings fit on a particular image, take each node's limits snapshot (`Ti`) and release its
record (`r`) first, then send `o`, then arm (`TB1`, `TB2`). After each `r` the `M` line reads `work=0`. With nothing
else allocated in between, the freed block merges with its free neighbours, so `o` should meet the heap a fresh boot
gives it. Check `M` after `o`, `TB1` and `TB2`. Each arming copies its node's
snapshot only while it is still within the console's move age. After both armings, a route that needs `RouteWork`,
a new limits snapshot included, can be refused `reason=memory` until the next boot.

On image `65cc7e97` (image K, 2026-12-10) the commissioning helper never fit. The `HEAP` lines read 62,092 bytes
free (largest block 47,104) before `o`, 26,824 (13,312) after it, 14,804 (7,680) after `TB1` and 2,784 (1,280)
after `TB2`, against one 15,728-byte block. Without a helper the console refused `rpdo send 4 000B` with its guard
(`exact_externally_reviewed_plan_prerequisites_and_handoff_guard_required`), before anything was sent. The helper
now shares the record arena (occupant 9). A commissioning line and a bench record never run together, so they
never need the arena at once, and the helper takes no heap:

- The first `persistence`, `communication`, `rpdo`, `node-setting` or `pdo apply` console line places the helper
  over the selected node, just before the console dispatches the line. That node must have been armed (`TY`,
  `TB` or a pair), because the helper uses its route session and its axis target. Without an armed node, or
  with no node selected, nothing is placed and the console refuses the line itself.
- While the arena holds a record (a trial record before `r`, a raw, PDO, `D`, `K` or `H` record, a typed
  acquisition or an unsettled soak), the line is refused `commissioning_needs_record_arena_release_bench_record`
  before anything is sent. Release the record first.
- While the helper holds a context, a retained result or a preparation failure, it keeps the arena: `T` lines
  are refused `TRIAL_REFUSED reason=commissioning`, the soak `SOAK_REFUSED reason=commissioning`, and `D`, `K`,
  `H`, the raw and PDO experiments and typed acquisitions cannot place their records. Releasing the console
  result (`@ID release OP`) frees it.
- A released `node-setting set` records the 2203 baseline that a later `node-setting restore` writes back.
  Since 2026-12-10 this baseline no longer keeps the arena. When the idle helper is detached, the console
  keeps the baseline per wire node (`BenchConsole::keptBaseline`, one entry per route slot). The next helper
  placed for the same node adopts it, so a restore still works after the arena has held another record. A
  replacement declaration at the old address cannot automatically adopt it. Adoption needs an idle helper (no context, retained result or
  baseline of its own) and the library's own restore facts: the same bus, and the drive at the node the
  baseline was read on or at the node its setting requested. The restore checks these again before it
  sends anything. The kept baseline is RAM in the console object. It survives a drive power cycle, a
  boot-up, a configuration change and `u`. A table edit alone leaves the original record in place.
  After an explicit same-slot rebind and a fresh product check on the isolated peer, an answered
  [confirmation](../../docs/commissioning.md#confirming-a-node-setting) moves the entry to the
  confirmed address. Its original read provenance stays intact. A later released `set`
  on that node replaces it. A restore that ends `NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN` (written once and
  read back equal on the original route) retires it when its result is released (2026-12-11): when that
  helper is detached (`u`, or a record taking the arena) the node's entry is removed, so `u` can close the
  console and nothing is left for another restore. A failed or uncertain restore keeps it. Otherwise it is
  lost on an MCU reset only: `u` does not close a console that keeps one (`console=kept:baseline`, below). If
  every entry already holds another node's baseline, the helper keeps the arena as before.
- An idle helper is replaced by the next record like any idle record; the next commissioning line builds a new
  one. When the selection moves to another armed node, an idle helper is rebuilt over that node; one that holds
  something stays, and the console refuses the other node's line for its target.
- The RPDO collision check's identifier list is not the helper's (S25, 2026-12-16). `main.cpp` keeps one
  `KeptPdoIdentifiers` for the TWAI interface, in RAM for the boot, and the console lends it to every helper it
  places. A helper placed again after a record took the arena, or rebuilt over the other node, therefore still
  refuses an identifier an earlier `rpdo configure` left in a PDO record (`already in use`) before anything is
  sent. An admitted `rpdo configure` first reads the selected node's eight live COB-ID words (`1400..1403:01`,
  `1800..1803:01`, eight uploads); an identifier found there that collides ends the line `RPDO_PREPARATION_FAILED`
  before any write. An identifier another tool set on another node is not known. After an MCU reset the list is
  empty; the live reads still find what the configured node holds.

For a node-1 RPDO line (A2): `o`, `TB1` (its record dumps), `r`, `@1 useaddr 1`, `@2 rpdo send 4 000B`. `TB2` is
not needed. Expected heap, from the image K readings: about 14,800 bytes free (largest 7,680) after `TB1`,
unchanged by `r`, `useaddr` and the RPDO line; about 2,780 (1,280) if `TB2` also runs. Without an `rpdo configure`
held for RPDO4 the helper refuses the send (`a held RPDO setting of that number confirmed by readback is
required`) before anything is sent.

The soak after a console phase needs no MCU reset. Release every console result (`@ID release OP`, or
`release-all` in `s2_bench_console.py`), dump and release the bench record (`d`, `r`), close the route sessions
(`x`), then send `S...`. `x` is refused `console` while the console still holds a result, a trace, a monitor or
a scan. Open route sessions (any `T` route, armings included) keep owner reservations, and the soak refuses
them as `busy`. The soak takes the arena and no heap; an idle commissioning helper gives the arena up. Each
armed node's blocks (about 12 KB: `ProbeMotion` 7648, `BenchAxis` 3112 and `AxisRecords` 1408 bytes on the host
build) and then the console's own blocks (about 35 KB after `o`) can be given back with `u`.

`u` (`scripts/s2_bench.py --command disarm`; images from 2026-12-10, with PONG unchanged; older images answer
`UNKNOWN command; no action`) runs `BenchConsole::disarmAxis` for each table node, then `BenchConsole::close`. It
sends nothing. It is refused like the other single bytes while a soak, route record, capture, startup or
mixed-frames run is active. An axis that
holds nothing is detached from the console and the runtime lane, and its three blocks go back to the heap. The
route's session is not part of the axis and stays open with its fences and trial identity; `x` closes it. A
later `T` arming places the axis again. One line answers: `DISARM freed node1=R node2=R console=C free=F largest=B
routeWork=W; nothing sent`. It starts `DISARM kept` when any node keeps its blocks. `R` is `freed`, or one of
these reasons:

- `none`: not armed.
- `fixed`: a static axis.
- `console`: the console holds a result, trace, monitor or scan, or still refers to the axis.
- `axis`: the axis holds motion work or a preparation.
- `records`: an operator record is loaded on the axis (`record load` or `record restore`); `record drop` it
  first, since it lives in the axis's blocks.
- `route`: a route record names the node.
- `commissioning`: the helper over the node holds work.

An idle helper over the node is detached first; its node-setting baseline is kept as above.

`C` is `closed` when the console's own three blocks (`ProbeDevice`, `ProbeConsole` and `BenchConsole`, about
35 KB) went back to the heap as well, or `kept:REASON` when the console stays (images up to `d1877159` print no
`console=`). The console closes only when no axis is left and nothing it holds would be lost. Otherwise REASON
is the first of:

- `axis`: a node still has its axis (its `R` above).
- `commissioning`: a commissioning helper is attached.
- `baseline`: a node-setting baseline is kept (above). Only this console can offer it to a later helper. A
  stored `node-setting restore` of it removes it when the helper is detached (above).
- `persistence`: a `persistence` save or restore was admitted, and its per-node attempt count would restart.
- `startup`: checked startup is engaged or its recipe runs. The recipe borrows the console's device helper. Once
  `startup end` has been granted and the recipe is idle, `u` gives its block back first, then the console's
  (backlog S71, 2026-12-14). The reports and any `startup age` setting go with it. The next `startup` or `config`
  line places a new recipe, which reads the stored table again.
- `config`: a `config set` or `config defaults` edit of the startup table is neither saved nor reloaded. It
  exists only in the recipe. `config load` drops it; `config save` needs engaged startup.
- `console`: the console holds a result, trace, monitor, scan or startup check.
- `sync`: SYNC production is active or a SYNC result is retained.
- `group`: a group stop has members.
- `runtime`: the CAN runtime has a queued or running line, job, stop or command, an untaken result, a busy
  supervised transfer or a repair.
- `input`: a console line is being received.
- `output`: a record, reply or notice is not yet written.

The exit status follows the axes only: `DISARM freed ... console=kept:baseline` exits 0. Before the blocks are
freed, the close withdraws everything that refers to the console: the route's diagnostic tap, the node table's
change observer and edit guard, the application's device attachment, the CAN runtime's executor and the node
supervisor's callback. Until the next console, as before the first `o`, the runtime runs no executor, so node
supervision and supervised-transfer repair pause. Route sessions, fences, holds, the node table and the
firmware's evidence stay. The next `o` or `@` line places a new console. Its operation IDs start again at 1 and
its counters at zero. The node selection is the application's and stays as the closed console left it. An
arming the closed console was handed is not applied again.

`free` and `largest` are the internal heap after the release and the close, and `routeWork` is the block size
a `T` route needs. Without a console the reply is `DISARM refused reason=no-console; nothing sent`. On image K
the S2 had 26,824 bytes free after `o`, 14,804 after `TB1` and 2,784 after `TB2`. On image M (`d1877159`) `o`
took the heap from 56,912 bytes free (largest 43,008) to 21,428 (8,192). After `u` (`node1=freed node2=none`)
it read 21,428 (8,192) again, below `RouteWork`'s 9,416 bytes, so `T` was refused `reason=memory`; that image
had no close. The IDF heap merges a freed block with its free neighbours at once. A close with nothing that was
allocated after `o` still held should therefore return the heap to its layout before `o`. A block allocated
after `o` and kept can split it, so read the `DISARM` or `M` line before the next `T` route.

Since 2026-12-11 two such blocks go back too. `SaveWork` (11,736 bytes on the S2, 12,680 before) is placed for each
save, restore or backup compare route and given back with `RouteWork` once the route's record is released and the
route sessions are idle; each node's backup record and restore flag stay in `BenchRoute`, whose boot reservation
grows by 936 bytes (three route slots of 312 bytes; 9,784 to 10,720 bytes). Before, the first such route kept the
block for the boot: on image P, after `u`, a restore and a save, `M` read `free=44244 largest=26624` and `o` was
refused `CONSOLE refused reason=memory`. An idle watch (5,160 bytes) is given back when `u` closes the console; a
watch still running stays until the next `u`, and the next `PDOW` line places a new one. The silent capture (7,896
bytes) is still kept for the boot, because it holds the boot's TX-gate latch and capture numbering; run its first
`C` line before `o` so that its block lies before the console's. NVS internals are the SDK's. The close and the
`SaveWork` release are host-tested (`testSaveWorkRelease` in `test/bench_route_test.cpp`); the watch's release is
only compiled. None of the three has run on the bench yet.

## Communication soak

`PONG soak=0` reports inactivity. The final line may still be waiting for
console room, and a timed-out finish may retain owned work. The runner
requires the requested trial ID on both `SOAK_BEGIN` and `SOAK_END`.
Other trial IDs stay in the raw capture. A missing end within the capture
and stop bounds leaves an incomplete capture. Restart after a
port interruption needs a settled prior end or boot evidence. See the
[host checks](../../docs/reports/residual_software_audit.md#14).

`S` followed by `TRIAL,DURATION_S,INTERVAL_MS,SUMMARY_S,READS` and a line end starts one
finite soak. Prompt 55 adds an optional tail, `,RESPONSE_US,NODES,MARKER_MS` (all three or none;
`scripts/s2_soak.py --response-us --nodes --marker-ms`): an optional timeout override (100..250000 us,
0 uses each selected binding's timeout at admission), the node mask (1 node 1, 2 node 2, 3 both, plus 4
the absent node 3) and a marker response budget (1..1000 ms, 0 none). `SOAK_BEGIN` records the effective
`resp1Us`, `resp2Us` and `resp3Us` in microseconds, with zero for unselected nodes. Its legacy
`queue` and `resp` fields hold the common timeout, or zero when selected bindings differ.
`READS` bit 2 requests a declared background PDO workload. This image has no
qualified declaration path and responds `SOAK_REFUSED reason=background-pdo-unsupported`
before preparing routes or reserving trial storage. Ordinary trials continue to
count undeclared PDOs as unmatched traffic.
The marker budget applies to the planned nodes for the soak (`SdoReuse::markerResponseTimeoutUs`,
restored at the end), so that the owner's one
marker does not inherit a deliberately short read budget, and the budget of the soak's one explicit marker
after the owner's own resync step ended without reopening. While a resync step or its reopening is
pending, the node's ticks wait (`waits=`) instead of stopping it; every summary adds one `SOAK_LINK` line
per node (reuse policy, reply timeouts `replyTimeouts=` and local ends `localEnds=`, aborts, the owner's
markers, explicit markers, reopenings, failed and other marker steps, reuse refusals, waits, presence
observations). A reply timeout's request reached the SDK; a local end ended before that, at the owner's
queue cutoff or the operation deadline. Images before 2026-12-05 printed both as one `timeouts=`. Mask value 4 (bench item c) configures
node 3's route (0x603/0x583) on the third channel and probes it with one 1000:00 read per second on its own
owner reservation, beside the alternating reads of nodes 1 and 2, whose ticks it does not touch. Nodes 1
and 2 ACK its frames and nothing answers: the probe times out, the owner's marker and the soak's one
explicit marker follow it, and while its route stays unresolved no probe is resent (`held=`). The summary's
last line, `SOAK_ABSENT`, counts the probes and their terminals and carries the owner's presence
observations of node 3 (`noResponse=`, `responded=`, `heartbeat=`, `bootUps=`). An image without a third
channel refuses the mask. [`Soak`](Soak.h) runs in the owner task through the ordinary `ProbeApp` typed
reads and the sole owner, one finite operation at a time, alternating nodes 1 and 2. It sends
no write, NMT command or controlword, and has no raw sender or second receiver. Startup stays
passive: nothing runs before the request, and the routes are configured by the request with the
same exclusive-session premise as the other procedures. Details, record grammar and the runner
are in [hardware_bench.md](../../docs/hardware_bench.md#communication-soak).

`Soak` is placed in the shared record arena on the first request ([heap plan](#heap-plan)), so it
takes no heap of its own. Another record or `S` can reuse it once the console queue has accepted
`SOAK_END`, all owned tickets and reservations have settled, and marker budgets have been restored.
`X` and duration expiry stop admitting new soak reads and markers.
Already owned work can drain, and the owner services its own resync independently.
`SOAK_END settled=` describes work at formatting. An end formatted with `settled=0` stays incomplete
in the capture even if the bench drains that work later. Queue acceptance is separate from UART
delivery. A soak placed again later still refuses the boot's earlier trial identities. `SOAK_REFUSED
reason=memory` reports that the boot could not reserve the arena. Free heap is reported in
`SOAK_BEGIN` and every `SOAK_GAP`.

### One transmitted probe timeout and retry

This S2 bench experiment omits one real response from local SDO dispatch. The
drive still answers. Open the console on the idle fixture before attaching
either motion axis. Select host slot 0, record the current policy and marker
budget, and check that the node 1 route is resolved. Record its historical
server-session and accepted-correlation evidence alongside the new capture.
For a finite trial, configure one read retry, 100000 µs response and
marker budgets and a 10000 µs retry backoff. Send `[`, then an ordinary
`@ID probe 2000` within ten seconds. Wait for its own terminal and send `]`.
The bench accepts one arming per MCU boot. A refused, expired or inconclusive
trial sends no further probe automatically. Restore the saved policy after the
attempt and export the original command's result before releasing it.

The sole TWAI receiver matches the active typed read, its first owner ticket,
the fixture's standard node 1 request (`601 40 00 10 00 00 00 00 00`), its
successful hardware TX report and the controller epoch. Only the exact
four-byte device-type response (`581 43 00 10 00 92 01 04 00`) with a capture
interval strictly after the handoff turn may be omitted. Its eight payload
bytes and original capture time or bounds remain in the bench record. Every
other reception follows the ordinary dispatcher, including heartbeat, EMCY,
the owner's alternate-object marker and the separate retry. No controlword,
drive setting, NMT or recovery operation is requested by the experiment.

The status phases are 0 unused, 1 armed, 2 tracking the original ticket,
3 submitted, 4 TX confirmed, 5 omitted and 6 expired or disqualified. For a
completed trial require `phase=5 excluded=1`, the recorded receive evidence
and matching original ticket in `repair transfer 0 0`. Verify its NO_ANSWER,
the marker and the later successful distinct ticket naming the first in
`repair transfer 0 1`. The latter retains accepted-correlation provenance.
The physical observation establishes a matching captured frame and an induced
application timeout. Attribution to the latest request uses the fixture's
accepted ordering premise (`orderedPremise=1`). `acceptedAtArm` is the route
mark currently known to the MCU. After a reflash it can be zero while an earlier
run recorded accepted correlation on the same drive-server session. Preserve
that earlier evidence. This read-only experiment accepts that ambiguity and
provides no standstill or motion authorization. A physically silent node has
a separate soak fixture.

## Attended bench routes

Before a factory reset, the `restore` route waits for the application to
print the recorded backup fields. Pass at least 128 bytes to
`BenchRoute::formatBackupLine`. Advance the cursor only after a complete
line has been queued. Call `noteBackupPrinted` only after the final line
has drained. A short buffer returns false and clears the last-line flag.
If printing cannot finish within the two-second hold, the route ends
with `backup-print` before sending a restore write.

Prompt 55 adds an optional last field to the `position` and `relative` lines (`TP`, `TL`,
`scripts/s2_bench.py --trigger-response-us`, 100..250000 us, routes protocol unchanged: an older image
refuses the longer line as syntax): the trigger word's own response budget. Below the drive's reply time it
forces that one frame's response timeout; the record's `TRIAL_PLAN` then ends in `trigResp=` and the route's
`reuse=` policy, its traffic holds exactly one trigger frame, and the client's cleanup abort follows it.
A quick-stop reissue is two `stop --kind quick` lines: the second is a new operation that sends only `000B`.

`T` followed by a route letter and its fields starts one finite route of
[`BenchRoute`](BenchRoute.h): the packet 13, 14 and 15 reads, one `6060:00=1`, the session's
enable and stop, the isolated packet 19 position and packet 21 relative experiments, the rearm after
a named predecessor, the packet 20 move (absolute, or relative on a measured base, optionally with
the other node observed), the `000B` and words `0006`/`0007` on an evidenced released drive (packets
16 and 15), the `2202` and DI3 settings transactions (packets 12 and 13), the session's counter
zero and alarm clear (from protocol 10 the `TC` line names its reset, `2301` 1 then 0 or `6040` `0080` then
`0000`), and for prompts 35 and 36 one `6060:00=3` on a drive that reports itself
released (`mode3`), the session's finite velocity run from released mode 3 with its own stop at the
due time (`velocity`, the library's attended experiment scope, which claims no start or stop
qualification, with the rest of its evidence from the host's line only), the reads `requestHome` consumes with
its refusal before any write (`home`, gate always closed), and for ledger gate Q03 one `60FF` write of a
signed value -3000..3001 with its raw readback on a drive that reports itself released in mode 3
(`velocity-target`, attended, no enable). Prompt 59 (protocol 9) adds the `velocity` line's range probe, then its
last field: the library's `VelocityEvidence::rangeProbe`, up to 6000 rpm with ramps of at least 200 ms, still the
attended experiment, qualifying nothing; and `subdivision` (`TK`), one volatile `2201` write of 400..51200
through `prepareSubdivisionSettings` on a drive that reports itself released, with its readback and one more
`2200`/`2201` read, settings class, no enable and no save. Protocol 11 adds `controlword` (`TT`): on a drive
whose fresh full read reports `6041` low bits `000`, exactly one reviewed non-enabling `6040` word (`0000`,
`0006`, `000B` or `0080`), its observation cycles and one more full read, motion class; a read that then
reports switched on, enabled or `606C` nonzero ends it at once. Word `0000` alone is also admitted from low bits
`001` or `011` (never `111`), for a drive left switched on with no alarm and no admitted stop (backlog S21). Protocol 12 adds the `velocity` line's last
field, prompt 59's reverse probe (`VelocityEvidence::reverseProbe`): the rate is the negated `<rpm>`, written as
`60FF`'s two's complement, and a `606C` against it by more than 2 rpm from the enable report on ends the run with its
own stop; it qualifies nothing. Protocol 13 adds `loop` (`Tl`, lowercase because every capital is taken), one
volatile `2500` loop selector write of 0, 1 or 2 through `prepareControlSettings` on a drive that reports itself
released (the route's own rule beside the library's), with its readback and one more `2500`/`2501` read, settings
class, no enable and no save. The settings routes, `velocity`, `home` and
an observed move use one more block, `RouteWork` (9,408 bytes on the S2), allocated for each route that
needs it and given back once its record is released (heap plan, above). The
line is drained whole each turn, because it can be longer than the platform's 64-byte input ring,
and it ends in `,K` and the CRC-32 of every byte before it, which the firmware checks before parsing
(`TRIAL_REFUSED reason=crc`). `BenchRoute` and one `AxisSession` per node are allocated from internal
heap on first use and never freed; `PONG` reports `routes=21` (this line protocol), `trial` and
`motion`. While a velocity runs the firmware refuses `A`: its own stop at the due time is its only
software bound, and the attendant's cutoff is the immediate control. A run that ends needing a stop
with none of its own sent, as when word 15's reply is lost, gets one fallback QUICK_STOP (best-effort
`000B` allowed) from the route before its record ends, unless a drive fault withdrew it; after a
record whose run still needs a stop and in which no stop left, `s2_bench.py` prints
`ALERT: node N MAY BE RUNNING` and exits 4 (backlog S16, trial 1009). Routes, prerequisites, records and the runner are in
[hardware_bench.md](../../docs/hardware_bench.md#attended-bench-routes). `MotionPreview` stays an
offline review artifact, and its `executionReady` stays false.

### Refresh motion evidence

A boot, node or configuration change, including PDO setup, retires the old
snapshot. So does reopening the SDO route, even when both generations
stay the same. An admitted replacement retires the previous snapshot and
motion arming for that axis. Both acquisition windows must start after
the last reopening. Reinstalling an earlier copy cannot restore it.
Wait for a successful terminal even if the bench has printed all 38
reads. Age limits apply separately.

1. Account for the interrupted operation and any peer results. Keep an
   unconfirmed write uncertain. Inspect `reuse` and the link with the
   controller available. Heartbeat alone cannot retire late SDO replies.
   When `marker_pairs_exhausted` is true even `reuse_stopped=false` can
   leave no eligible marker. Stop for an explicit operator decision under
   the [reuse policy](../../docs/cli_contract.md#reference-repair-policy).
   Do not change policy to make a test pass. Once the route has reopened,
   close stale idle reservations with `x` if needed. Respect any refusal,
   stop evidence and outstanding records.
2. Check the physical binding, selected product, controller and node
   again. Complete any independent PDO configuration first. Use the
   [tracked runner](../../scripts/s2_bench.py) separately for each affected
   axis. For example, with the verified port, adapter serial, baud rate and
   a fresh node 1 trial number, the attended command is

   ```text
   python scripts/s2_bench.py --port PORT --serial SERIAL --baud RATE --command limits-snapshot --node 1 --trial 503 --attended --output NEW_DIR
   ```

3. Require exit 0, the right image, node and trial, a complete record,
   no restart, no loss (including `tailLost`), all 38 successful uploads
   and no downloads. Review the identity and original read windows, DI
   assignment and polarity, effective levels, soft limits and
   `TRIAL_LIMIT_CHECK`. The two specimens can share a product identity.
   Check the actual axis independently. A memory refusal, abort, timeout,
   changed target or missing field leaves the refresh unproved. Preserve
   that result and resolve the cause before any new request.
4. Release only that completed trial. Both runners require one clear
   inventory at the ping. If a second inventory or an early response is
   already buffered, inspect the capture and reconcile the retained
   records before sending anything else. With the same example inputs use

   ```text
   python scripts/s2_bench_console.py --port PORT --baud RATE --send "T!r1,503" --output NEW_CAPTURE.bin
   ```

   Require `RELEASED trial node=1 trial=503`. A console `T` admission
   alone does not establish a successful snapshot. `release ID` frees
   a console operation. `record drop` discards a local measured record.
   Neither frees this trial.
5. Check the selection and declare the actual per-axis wiring. Use a
   fresh arming with its own trial, identity, state and effective levels.
   Supply the ordinary motion prerequisites separately. Inspect refusals
   even when arming succeeded. Only a distinct explicit request may
   start motion. Recovery and snapshot acquisition never replay the old
   request, clear a fault or enable the axis.

Protocol 18 adds `Ti<node>,<trial>` with the usual line checksum. Use
`scripts/s2_bench.py --command limits-snapshot` with the selected node and
explicit fixture options. It issues 38 typed uploads of identity,
`2400:00..08`, state including effective `2101` and raw `60FD`,
homing parameters and soft-limit settings. The fixture uses the observed
two-byte `607D:00` and `6099:00` widths. `TRIAL_LIMIT_CHECK` records the local soft-limit and input
admission checks and the switch witness results for methods 17, 18, 24 and 29.
Each switch mask uses bit n for DIn. The fixture declarations name all seven
external DI terminals as unconnected. The snapshot issues no settings download
and does not open the homing gate.

The typed `move`, `velocity`, `velocity-change` and `velocity-nmt` routes
need this snapshot for the same node before their ordinary admission reads.
Those reads provide current effective levels. The original assignment and
soft-limit observation must still be fresh, with matching binding,
configuration and node generations.
The shared console's arming can copy that same snapshot without renewing
its timestamp. Keep the console's per-axis wiring declarations explicit.

### Input trials

Stage 29 adds two attended experiments to the signed routes. The
[campaign runner](../../docs/runners.md#driver-campaign) binds both to
the exact compiled image. The ordinary commands retain their existing
refusals. Neither experiment gives a general release or input permission.

For `TE`, `--cancel-at-seven` needs `--released`, `--attended` and
`--word-seven-release-experiment`. The combined final field is 6. The
owner withdraws the queued 000F and the dispatch check bars transmission.
Only the existing word-seven guard can attempt the experimental zero.
Require acknowledged 0007, unsent 000F and a complete stationary mode 1
8033/0001 cycle with no errors. Keep the cancelled parent and its
uncertainty even when the separate release settles. Never repeat the word.

For the isolated O2 procedure only, `Tj` edit kind 2 corresponds to
`--input-edit isolated-polarity` with value 1 and current attendance.
The isolated open-terminal witness, cutoff, available power cycle,
unmodified functions and zero polarity baseline are prerequisites.
The typed transaction changes the selected DI1, DI2 or DI0 bit and
verifies the entire readback and return before reuse. It cannot change
a function. Keep any unsettled result for review.

The ordinary `Tj` is one volatile input trial on DI3 through DI6. The runner command
`input-trial` takes `--input-baseline` pointing to an earlier complete
`limits-snapshot` capture for this node and image, `--input`, `--input-edit
function|polarity` and `--value`, plus the usual settings campaign options.
Use this route for all DI edits under an unattended waiver. The legacy
`io-di3` route requires an attendant and performs a single edit.
It reads the configuration again and requires the same nine words and a
released standstill. It sends at most one typed edit and one typed restore,
each with a full matched readback. A boot before settlement invalidates
even a matching last upload. The record keeps the write acknowledgement
and requires input review. The three observation cycles start at
100 ms intervals after the edit readback and retain effective `2101` and raw
`60FD` separately. A deadline, changed state or EMCY ends the series.
The 32-frame post-terminal diagnostic tail covers the two 1 Hz producer
heartbeats observed during the roughly ten-second edit record dump. If the
tail fills, the runner retains the incomplete capture and exits with failure.
An EMCY from the edited node in the tail also ends the unattended series.
An uncertain or unverified change blocks further bench work and retains the
original capture for review. A read-only snapshot on the affected node and
an explicit stop on either node remain available under their ordinary prerequisites. No
mutation is retried.

Protocol 21 (backlog S19) adds a stop interval field to the `velocity`, `velocity-change` and
`velocity-nmt` lines (`TV`, `Tv`, `Tn`), after the reverse field and before `Tv`'s change fields.
`--stop-interval-ms` 10..10000 sets it, and 0 keeps `--interval-ms`. The run's own stop at or after
its due time then reads at that interval, which `VelocityOptions::stopPollIntervalUs` carries,
while the run keeps its own; `TRIAL_PLAN` ends in `si=`. A quick stop needs two released checks in
a row, so a quick line must leave more than one stop interval after its duration, and the library
also needs 15 service budgets beside it. For example `--interval-ms 5000 --stop-interval-ms 2700
--deadline-ms 20000` on a 12000 ms run leaves room for three stop checks within 127 terminals. Protocol 21 also adds
`Tk<node>,<trial>,1`, the runner's `acknowledge-standstill`: two fresh full reads that must both show
`2100` released, `6041` bits 1 and 2 clear, `606C` 0 and one `6064`, then the session's two-read
`AxisSession::acknowledgeStandstill`, which retires the move fence and the velocity and homing
needs-stop facts. It writes nothing, needs the attended flag, and prints `TRIAL_STANDSTILL
before=<hex> acknowledged=<0|1> after=<hex>` (bit 0 move, bit 1 velocity, bit 2 homing; `ff` when
the check did not pass). It retires, without an MCU reset, the needs-stop fence a velocity run
leaves when its own quick stop ends `DEADLINE` on a released, still drive; runs 382 to 385 and 395
to 398 of 2026-12-05 each needed a guarded reset for it. Neither addition has run on hardware. The [route table](../../docs/hardware_bench.md#attended-bench-routes) gives the checks
and failures.

`Tk<node>,<trial>,1,1` (2026-12-10, still protocol 21), the runner's `acknowledge-standstill
--acknowledge-fault`, also lifts the session's fault fence (`faultBlocked()`, bit 3 of
`TRIAL_STANDSTILL`, `08`). A routed drive fault leaves that fence, for example an EMCY during
a velocity run. Before this field it needed an MCU restart, as in runs 171 to 209 of
2026-12-10. Both reads must then also show `1001` 0, `603F` 0, the `2100` alarm bit clear and
`6041` bits 3 and 7 clear. A failure ends `PREREQUISITE` `error`, `alarm` or `fault`. The
session's `AxisSession::acknowledgeFaultCleared` judges the same pair first. It refuses reads
from before the routed fault or the latest write, and refuses while `clearBlocked()` stands; such
a refusal ends `REFUSED acknowledge-fault` with every fence unchanged. The route still writes
nothing and clears no fault. Run it after `clear-alarm` on a drive whose reads show the alarm
gone. The attendant takes responsibility for resuming: a drive-internal state such as backlog
S21's enable fault after `FF05` is not in those reads, and the next enable's word-seven guard
reports it. `TRIAL_STANDSTILL` ends in `fault=<0|1>`, the line's own field. An image older than
the field refuses the four-field line at parse, so nothing is sent. Host-tested only.

After a drive power cycle or boot-up with a session still open, every route on that node is refused
`reservation` until `x` closes the session, even reads. The boot-up and the marker that reopens
the route invalidate the session's owner reservation, and `close-sessions` prints the kept facts
(`kept<node>=`, `SessionKept`: 01 move, 02 clear block, 04 fault, 08 velocity stop, 10 home stop,
20 written). With `20` alone, only the next enable from start 1 is refused. The order is: boot-up,
NMT pre-operational, the marker (`y` or `z`), release any held record (`r`), `x`, then a read route
on the node. If the fault bit stays, run `Tk<node>,<trial>,1,1` on reads that show the fault gone.
None of these steps needs an MCU restart.

The `home` route only checks refusal. For an example of a qualified
synthetic start, see [the native owner test](../../test/homing_owner_test.cpp).
It injects boot-up after the final feedback reply and before session service
for both home and HALT. The retained reply cannot clear the home stop flag.

Protocol 19 adds a B4 case and inclusive command-step window to the existing
`move` and `velocity` commands. Take a `limits-snapshot` of each released,
stationary node first. Supply the selected node's capture as `--b4-baseline`,
the owner's `--unattended-waiver` text and `--waiver-covers-motion`. Keep the
ordinary route's explicit identity, timing, evidence, stop and campaign options.

| Route | `--travel-case` | `--travel-window MIN MAX` and observation |
| --- | --- | --- |
| move | inside | Start and endpoint inside, with observed endpoint and owned stop |
| move | outside | Start inside and endpoint outside. The typed preparation must refuse before any motion download |
| move | inward | Start outside and endpoint inside, with observed endpoint and owned stop |
| velocity | outward-velocity | Positive velocity from the upper boundary or beyond must refuse before any motion download |
| velocity | crossing | Start inside. A later 6064 beyond MAX must end the run through its own checked stop |

The firmware acquires the identity, DI configuration, soft-limit registers,
2201 and two stationary state reads. It bounds every requested move and the
distance to the crossing by one quarter motor turn. Each motion phase and its
stop have at most 3000 ms. Velocity also limits rpm times the complete deadline
to one quarter turn at the requested rate. The speed cap is 60 rpm.
Actual stopping distance remains a fixture measurement.

The stock board refuses all five cases before any CAN request. A future
qualified fixture can attach an immutable `TravelQualification` with its exact
binding, firmware, boot, 2201, command steps per turn, validity interval and
measured service budgets. The calibration must demonstrate the sign, origin
and scale relating raw 6064 to the absolute command coordinate across enable.
The physical bench still lacks that record. No runner argument supplies it.

After the final stopped observations, run `limits-snapshot --b4-baseline
ORIGINAL_NODE_CAPTURE` separately on both nodes. The runner compares all 38
raw values, widths and addresses and checks released standstill. A difference
fails verification and retains the captures without issuing a corrective write.

The shared console's arming lines `TY`, `TB` and `TX` are routes of the same object, with no write; they
are described with the console below.

## Shared console

**For passive observation keep the shared console closed.** Use the bench
letters `n`, `L` and `s` for network events, link state and counters. Opening
the console starts supervision of every controlled row. Even when the opening
command itself sends nothing, an offline or unresolved row may cause a
presence probe on another node. In [run 922](../../docs/bench/20261216-targets/README.md#node-2-alone)
the console selected node 2 for diagnostics while supervision requested
1000:00 from node 1. Check the receive timestamp as well as the cached state.

The image also carries the shared JSONL console of prompts 40 to 42
([`ProbeConsole`](../common/ProbeConsole.h), contract in [cli_contract.md](../../docs/cli_contract.md)) as a bench
facility, [`BenchConsole`](BenchConsole.h). It is one `ProbeConsole` with one `ProbeDevice` over the firmware's own
application, owner, service store and `DeviceEvidence`, wired as `EspProbeMain.cpp` wires them, and served after the
firmware turn and every bench record's, before input. It adds no receiver, sender, retry or recovery, and nothing runs
before the first `o` or `@` byte: until then the image is byte for byte the bench image above, and `scripts/s2_bench.py`
never sends either byte. The arming lines below came as new route letters in protocol 8, with no earlier line
changed; protocol 9 changed only the `TV` line and added `TK`, protocol 10 only the `TC`
line, which names its reset method, protocol 11 only added `TT`, the controlword experiment, protocol 12
only the `TV` line's reverse field, and protocol 13 added `Tl`, the loop selector write.
Protocol 14 adds disabled-mode `Tm`, finite position-change `Tp` and velocity-change `Tv`
experiments; protocol 15 adds finite velocity/NMT `Tn` and an optional explicit
change-experiment flag on `TY`/`TB`; protocol 16 adds the paired armings `Ta` and `Te` and `d`'s
`DUMP refused reason=console`. Ordinary `TV` and legacy arming lines keep their grammar.
`Tp` cases 9 and 10 (2026-12-15, still protocol 21, same fields; an older image refuses them at parse,
before anything is sent) ask gate Q22's case 2: whether a new set-point applies a changed ramp to the
running move. They follow case 5's sequence with `6083` (9) or `6084` (10) in place of `6081`: `000F`
and its observation cycle, the ramp time in ms (`--change-value` 1..2000), the move's own `607A` again,
then `003F`, each after the previous acknowledgement, with case 5's stop and uncertainty rules. Like
cases 2 and 3 (and every `TP`), they never write the original `6081`, `6083` or `6084` back; restoring
the ramps is a separate explicit write, and a later `MOTION_PARAMETERS` read shows what the drive holds.
The [diagnostics procedure](../../docs/bench/20261116-p54/diagnostics.md) describes
the new gates, M14 cutoffs and command usage; none promotes an experiment to measured qualification.

**Bitrate.** Since 2026-12-11 the bench console attaches the firmware's bitrate source, so `@ID bitrate reopen
125000|250000|500000|1000000` selects the bitrate that the next owner recovery reopens the controller at, in the
same MCU boot ([commissioning](../../docs/commissioning.md#changing-the-can-bitrate-prompt-61)). It never sets a
drive's bitrate: that is DIP SW6/SW7 and a drive power cycle, an owner step. After the reopen, `o` and the
discovery scan use the running bitrate, and the `CONSOLE open` line prints it. `c` still configures the bench at
1 Mbit/s. Host-tested; not yet run on the bench.

**Checked startup.** In an image built with `CONFIG_MOTORCONTROLCAN_STARTUP_CHECKS`, an admitted `@ID startup start
[stop|continue]` engages checked startup until a granted `@ID startup end` (images before 2026-12-14 have no end, so
it lasts for the rest of the MCU boot there). Raw bench letters other than `p`, `s`, `L` and
`o` then answer `REFUSED reason=startup-policy; use shared console`, and every `T` line, the armings included, is
refused `startup-policy`, because the raw producers would bypass the reboot gate. Since 2026-12-11 the startup table's
drives are operated through the console without an arming and without an MCU reset (image P had no console axis in
this mode, so `motor-release 2` answered `runtime_axis_lane_unavailable`). Once the recipe is idle and no longer holds
a node, the firmware places that node's route session and axis blocks as an arming places them, opens the session
and attaches the axis to the runtime lane (startup lane L is bench slot L, logical axis L + 1). Placing, opening and
attaching send nothing. Each attachment prints one notice:

```text
CONSOLE startup axis node=N lane=L attached; motion_allowed=0|1, nothing sent
```

`motion_allowed` is the lane's startup gate when it attached. After a drive boot-up the recipe checks the node again,
and the axis is then attached to the new session, again with a notice: `motion_allowed=0` until `@ID startup ack L`.
A node is not attached while the recipe runs or holds it, while its route is unresolved, while its binding is not its
startup lane's, while bench wire work (a soak, a bench record, NMT work, a capture or an unsettled route) is active
or a running bench route names it, or while the console retains a result on it. A
placement that does not fit the heap prints `CONSOLE startup axis node=N refused reason=memory; nothing sent` once
and is tried again a second later.

The selected node (`@ID useaddr N`) is placed first. With the startup recipe's own block (5,448 bytes) beside the
console, the S2 heap was estimated to hold one startup axis of about 12 KB, not two; read `@ID memory` or `M` after
the attachments. When the selected node does not fit and another table node's axis holds nothing (no retained
result, no arming and no stop budgets; a startup axis has neither of the last two), the selection detaches that axis
once and places its own:

```text
CONSOLE startup axis node=1 detached for node=2 reason=memory; nothing sent
CONSOLE startup axis node=2 lane=1 attached; motion_allowed=0|1, nothing sent
```

If the selected node still does not fit, the line is `CONSOLE startup axis node=2 refused reason=memory; node=1
detached, nothing sent`. A detach is the same give-back `u` does for an axis: nothing is sent, and the drive, its
route session and its startup gate stay as they are. The detached node is retried each second without another
notice and attaches once the heap has room; it makes another axis give way only when it is selected again (`@ID
useaddr 1`). An axis that retains a result is never detached, so release the result first. A selection tries this
once; the next selection may try again.

The attached axis carries the startup row's units and native limits, no reference, no arming and no stop budgets.

- `mode N MODE` and `motor-release N` are not motion to the startup gate: once the recipe is idle they are admitted
  after a pass and also after a reboot recheck before its acknowledgement, so a drive that powers up enabled can be
  released. While the recipe runs they answer `startup_check_required` like every ordinary action. Each is one
  explicit command. Nothing is released, enabled or reset automatically.
- Node 2 (CL86-C) powers up operation enabled (`8037`) in mode 0. No measured release row covers mode 0, so
  `motor-release 2` there is admitted, reads, ends `INVALIDATED` (`release refused: a measured row's report in
  another mode`) and writes nothing. Select mode 1 first (`mode 2 1`, one `6060` download, the measured power-up
  select), then `motor-release 2` sends the one word `0006`.
- The console retains every ordinary result until `@ID release OPERATION_ID`. A retained result refuses the next
  action on the axis and keeps a rebooted node's axis from being attached again, so release each result after its
  terminal.
- `enable N` and every other motion answer `startup_check_required` until the lane passed, and after a reboot until
  `startup ack L`.
- `moveby`, `moveto` and `velocity` still need an arming's prerequisites, which startup refuses, so they are refused
  before anything is sent (`velocity` answers `arming_reads_replaced_arm_again`). `stop N` needs the stop budgets that
  only a move or velocity arming names and is refused `explicit fresh stop policy and nondecreasing time required`
  before anything is sent, as on an axis whose only arming was an enable. To leave an enabled startup axis use
  `motor-release N`, which writes only from a measured release row.

`u` stays refused in this mode (`startup-policy`). Host-tested in `test/bench_console_test.cpp` (`testStartupAxes`,
and `testStartupAxisSelection` for a heap that holds one axis); not yet run on the bench.

**Evidence-age cap.** On image S (2026-12-14) `mode 2 1` and `mode 1 1` ended `INVALIDATED`, `the owner refused a
prerequisite read`, with nothing sent, whenever the line came more than 500 ms after the node's last producer
heartbeat (one per second). `startup start` had capped the host evidence age at its 500 ms passive window, and on that
image no reply to console work qualified ordinary SDO service, so the service lapsed between heartbeats. Two changes
address it, each enough alone in the host model: the TWAI shim now proves a receive boundary right after each
transmit, so a reply qualifies service again, and the cap is a separate setting that follows the producer time each
lane's check reads: 500 ms while 1017:00 is 0 or unread, otherwise the larger of 500 ms and 1.5 times the producer
time (1.5 s for the bench's 1000 ms). `@ID startup show L` prints `age_source`, `age_cap_us` and `age_set_ms`;
`@ID startup age L MS` (1 to 100000 ms) sets lane L's cap in RAM and `@ID startup age L auto` returns it to the rule.
Host-tested in `testStartupAxisModeLateInHeartbeat`; not yet run on the bench.

**Leaving checked startup.** `@ID startup end` (2026-12-14) is granted only when the recipe is idle, every controlled
lane has released evidence from the recipe's own state read no older than its 10 s budget, and no owner work, SYNC,
runtime job or retained result remains; otherwise it answers its reason (`startup_busy`, `release_unproven`,
`operation_retained`, `owner_busy` and the others in the [CLI contract](../../docs/cli_contract.md)) and changes
nothing. It sends nothing and enables nothing, clears no fault, stop-line state or report, and gives each lane the
evidence-age cap it had before `startup start`. An admitted `motor-release`, `mode` or stop withdraws the released
evidence, so after releasing a drive run `@ID startup start continue` again, then `@ID startup end`. Once it is
granted, the raw bench letters and `T` routes are admitted again, and the bench gives back each axis it placed for
startup that no arming named, one notice each, sending nothing:

```text
CONSOLE startup ended; node=N detached, nothing sent
CONSOLE startup ended; node=N kept reason=R, nothing sent
```

`kept` gives disarmAxis's refusal; `u` gives those blocks back later. The route sessions stay with the bench route as
after `u`. The motion gate, reboot recheck and stop of the other axis end with startup: a later drive boot-up leaves
the node's route unresolved until `y` or `z`, as without startup, and a later `startup start` checks every lane
again. `config save` and `log save` need engaged startup, so they are refused until then. After the end, `u` also
gives the recipe's block back and closes the console (`console=closed`), unless a startup-table edit is pending
(`console=kept:config`, above). Run on the bench on image T (2026-12-14, runs 651 to 659), where `u` still answered
`console=kept:startup` because the image never gave the recipe back (backlog S71). The close after the end is
host-tested in `testStartupEndLetsConsoleClose` and passed on image U (2026-12-15, runs 667 and 668).

**Refusal reasons and waits.** (2026-12-15, backlog S31 and S63) `@ID config save`, `@ID log save`,
`@ID log reset-test` and `@ID record save SLOT` share `startup end`'s gate and answer its reason instead of a bare
`refused`. A lane reason names the lane (`"axis":L`): `release_unproven` (no positive released observation, as after a
`motor-release`), `release_route_changed` (a boot-up since the check), `release_unresolved` and `release_stale`, which
adds `age_ms` and `budget_ms` (10000) for evidence that is only older than the budget; `@ID startup start continue`
renews it. `@ID startup show L wait` prints what lane L waits for and for how long (`wait`, `wait_ms`): after a drive
boot-up a retained `read` result holds the recheck as `wait=read_context` until `@ID release ID` frees it. The same
record prints `passive_ms` (500), the window that `heard` covers: with 1017 = 1000 ms a drive can stay silent through
it, so `heard=false` with `answered=true` is expected. Host-tested in `test/prompt70_console_test.cpp` and
`testStartupWaitNamesRetainedRead`; not yet run on the bench.
For a stalled lane with startup already attached, repeat `@ID startup show L activity`
with fresh IDs. Compare the owner and recipe times, active axis, deadline,
commissioning reservation and last SDO handoff. A shared result shows its
[operation identity](../../docs/cli_contract.md#startup-activity) when available.
The query neither places the recipe nor releases a result. A silent console
requires an independent UART, power and bus capture.

The wait record also prints `marker_unavailable` (image X, 2026-12-15): `true` means the lane's route was quarantined and
no reuse marker could reopen it, so the check ended `unresolved` at once instead of waiting 10 s as `wait=step`. On
image X node 2, powered off through a `@ID startup start continue` and switched on again, had all four marker objects
retained (the recipe's probe, the owner's marker and two presence probes); its boot-up kept them, `startup end` stayed
`release_unresolved`, and `y`, `z` (`startup-policy`) and `nodes enable 2 off` (`node_busy_or_route_conflict`) were
refused. The way back sends nothing until the check: `@ID useaddr 2`, `@ID reuse nomarker`, `@ID reuse accept` (the
owner reopens the route without a marker, as accepted risk), `@ID reuse marker`, `@ID startup start continue`,
`@ID startup ack 1` and `@ID startup end`. Host-tested in `testStartupMarkersExhausted`. On image Y (2026-12-15,
runs 757 to 764) node 2 was made silent with `@ID nmt stop addressed`; after its four timeouts an `@ID nmt reset-node
addressed` boot-up ended the recheck `unresolved` with `marker_unavailable=true` at once, the four lines above reopened
the route sending nothing, the next run ended `ack_required`, and `startup end` passed after a fresh run (no MCU reset).
Since backlog S73 (2026-12-16, host-tested in `testStartupMarkersExhausted(true)`, not yet on the bench) an observed boot-up
retires the pairs retained before it when no frame of the route is still in local TX, so in both sequences the reboot
recheck is expected to send a listed marker and end `ack_required` with no `reuse` line; the four lines remain the way back when the
pairs were exhausted without a boot-up.

**Event log.** `@ID log show N` prints event N of the RAM ring (oldest first) and the MCU reset reason; the event
names are listed in the [CLI contract](../../docs/cli_contract.md). The ring starts empty at each boot, so after an
MCU reset it lists only the new boot, beginning with `reset`. `@ID log save` writes the NVS key `events`, and nothing
in the image reads it back, so the events before a reset cannot be shown (backlog S30). Only an observed boot-up is a
`drive_reboot`: a checked lane whose check ended `unavailable` or `unresolved`, or that missed a presence check, and
that then answers with no boot-up logs `lane_returned` (backlog S74, 2026-12-15). Image X logged it as `drive_reboot`
(run 727, node 1, with no boot-up seen). Each outage of a checked lane ends in exactly one `drive_reboot` or
`lane_returned`, however many misses it held (2026-12-16, host-tested in `testStartupLaneReturned`, not yet on the
bench). On image Z (runs 792 and 796, node 2 stopped by NMT and returned by NMT Pre-operational) the owner's timeout
marker also missed before the lane answered, and that image logged no `lane_returned`, only `presence_returned` and
`self_repair`, with no `drive_reboot`; a further miss no longer suppresses the return.

**Startup expectations.** (2026-12-15) Each group the recipe reads after the identity has a policy: `off`, `report`
(a difference from the table's value is listed by `@ID startup mismatch L N` but never blocks), `exact` (any
difference gives `config_mismatch` and `motion_allowed=0`) or `range` (ramps and heartbeat only: a value outside the
inclusive bounds blocks). The default recipe reports every group, since the bench drives' ramps, mode and heartbeat
change between runs; the product identity is still compared exactly. A machine with commissioned values sets, for
example, `@ID config set L expect_ramps range`, `accel_min_ms 200`, `accel_max_ms 2000`, then saves with
`@ID config save` within 10 s of a `@ID startup start continue` (the save needs fresh released evidence). `@ID startup show L` prints `mismatch_count` and `blocking_count`. A table saved by an earlier
image loads with each enabled comparison as `exact`, so it still blocks until its policies are set to `report` and
saved. Host-tested (`startup_checks_test`, `prompt70_settings_test`) and passed on image V (2026-12-15, runs
675 to 681).

**Allocation.** Console, device and per-axis attachments use bounded cold storage
in internal RAM; they are never allocated from the task stack. `u` gives the axes' blocks and then the
console's own blocks back once they hold nothing, and the next `o` or `@` places a new console. Allocation can
refuse `reason=memory`, so inspect `M` before combining console work with a soak,
watch or capture. The earlier prompt42 block sizes predate the multi-axis
registry and must not be used as current heap measurements. See the
[prompt53 storage report](../../docs/reports/prompt_53_storage.md) for measured
layouts and [report54](../../docs/reports/prompt_54.md) for this image's gates and
physical observations.

**Owner access.** An active typed trial holds its primary node and its arming partner or observer.
The console can work on another enabled controlled row. An explicit stop uses its own admission path.
Raw/PDO and commissioning captures, a soak, NMT work and interface-wide scans also use shared owner
resources. The console reports an occupied resource if the requested operation needs it. Commands
that inspect cached state and explicitly release delivered operations remain available. A console
selection changed by another producer must be selected again. An ordinary operation retains its
admission and terminal until explicit release.

**Output.** The console offers ordinary and reserved stop results before the bench attempts a dump.
The bench queues at most one complete dump line per turn when its UART queue is empty, the console
has no pending bytes and input is clear. Console replies and control results may appear between
dump lines. A blocked or interrupted dump keeps its cursor and its record. The compact trace queue
counts discarded diagnostic records. `s` reports `benchDiscard` for discarded bench notices or
unadmitted refusals. The console reports `trace_dropped` under `debug`.

### Console motion and arming

The console's motion routes act on one `ProbeMotion` per node, over `BenchRoute`'s own `AxisSession` of that node, with
that node's live route, `AxisConfig` and `AxisReference`. Nothing in the console acquires or invents a prerequisite: an
arming route acquires it exactly as the bench's own routes do, and its line carries every evidence value. Five arming
routes, `T` lines with the bench's `,K` integrity field, attended, reads only, no write and no motion weight:

| Line | Reads and check | Hands the console |
| --- | --- | --- |
| `TY<node>,<trial>,1,<startPosition>,<intervalMs>,<record>,<acceptSource>,<acceptMask>,<acceptValue>,<completeSource>,<completeMask>,<completeValue>,<rule>,<1000>,<1009>,<100A>,<1018:01>,<1018:02>,<1018:03>,<2000>,<2001>,<relativeBase>,<base>,<stopDeadlineMs>,<stopBestEffortMs>,<stopIntervalMs>[,<allowChanges>]` | MOVE's: identity, full read (two for a relative base), the move check against the reviewed 6064 after the session's acknowledged `000F` | `setMovePrerequisites` with `MoveEvidence` built as MOVE builds it (gate MEASURED, the line's record, signals, rule, raw identity and base), the node's timeout and move-age policy, the line's interval; a relative base's witness as MOVE's (ACTUAL: the read 6064; COMMANDED: the line's base); the stop budgets |
| `TB<node>,<trial>,1,<rpm>,<upMs>,<downMs>,<intervalMs>,<record>,<layout>,<stopKind>,<1000>,...,<2001>,<stopDeadlineMs>,<stopBestEffortMs>,<stopIntervalMs>[,<allowChanges>]` | VELOCITY's: identity, full read, the released mode 3 standstill check | `setVelocityPrerequisites` with `VelocityEvidence` built as VELOCITY builds it (`VelocityGate::ATTENDED_EXPERIMENT`, no start, stop, reverse or mode change claim, the line's rpm as the forward maximum, at most 60), the line's ramps, VELOCITY's budgets, enable report window and stop reserve, `maxPolls` for the experiment's 20 s maximum; the console's `normal` or `fast` must name the line's stop kind (1 HALT, 2 QUICK_STOP) |
| `TX<node>,<trial>,1,<startPosition>` | two full reads at the reviewed 6064, both idle and enabled as MOVE's relative witness requires or both released as RELEASED_QUICK requires; no `000F` needed | a stationary ACTUAL witness for the console's `stepsperturn` and `axis origin`, which consume it; no motion prerequisite |
| `Ta<node>,...` as `TY` with `relativeBase` 0 and `base` 0 and no `allowChanges`, then `,<otherStartPosition>` | `TY`'s reads and check on `<node>`, then the same on the other node against its own reviewed 6064; both nodes' sessions must be open, eligible and at an acknowledged `000F` before anything is read | both axes, each exactly as from its own `TY` line with the same evidence, interval and stop budgets |
| `Te<node>,...` as `TB` without `allowChanges` | `TB`'s reads and check on `<node>`, then on the other node | both axes, each exactly as from its own `TB` line |

A successful arming record registers that node's `ProbeMotion` and owns a copy of its
arming reads and original timestamps. Both axes can remain registered. For two axes use one paired arming (`Ta`, `Te`;
route protocol 16) before either moves: every later `T` line is refused `reason=console` while the console retains an
operation on any axis, the first axis's move included, and two single armings with their dumps between them outlast the
first arming's age cap at 115200 baud (2026-11-16, [HIL campaign](../../docs/reports/2026-11-16_hil_campaign.md)). A
paired record prints one line, `TRIAL_PAIR id=T nodes=A,B route=... failure=F why=... terminals=N traffic=N lost=L; full
record retained: d dumps it, r only after that`, then `CONSOLE armed pair nodes=A,B trial=T route=...; prerequisites
named for both, nothing sent`. A retained operation on either axis refuses both, and a refusal of the second withdraws
the first's motion prerequisites: `CONSOLE arm refused node=N trial=T reason=...; pair: this trial armed neither node`.
The full record is kept: `d` dumps it once the console retains no operation (`DUMP refused reason=console` before), so
the dump never holds a motion or stop reply, and `r` is refused `reason=undumped` until that dump. The two axes' moves
and stops are then separate console lines with separate admissions and results: paired arming promises no simultaneous
or atomic motion. A single arming prints one notice, `CONSOLE armed node=N trial=T route=arm-move|arm-velocity|arm-witness
relative=R witness=W scale=S origin=O changes=C changeRecord=E; prerequisites named, nothing sent`, or `CONSOLE arm refused node=N trial=T
reason=...; nothing named`. An arming without `o` first is refused `TRIAL_REFUSED reason=console`. The settled arming
record holds only its dump: console work may run before `r`, and `r` may refuse while that work's frames are in flight
or the record is still printed. Every later `T` line, an arming included, needs that `r` first. A refused arming applies
nothing: its reads are not current (the console's motion lines answer `arming_reads_replaced_arm_again`), and the
attachment, the earlier arming and its stop stay as they were. Stop budgets are kept per node: an arming names only its
own node's, and a witness arming names none.
Then select the node (`@ID host 0` for node 1) and send the motion lines; the console accepts `speed`, `accel`, `decel`,
`motion write|verify`, `stepsperturn`, `axis origin`, `moveby`, `moveto`, `move ...`, `velocity ...`, `stop normal|fast`,
`stop ID [normal|fast]`, `stop all [normal|fast]`, `result`, `release` and `cancel`.
Explicit stop IDs are logical axis IDs, separate from wire node IDs. Retained move
and velocity changes name the original operation ID; see the
[CLI contract](../../docs/cli_contract.md) and the explicit experiment gate below. `cancel` never withdraws a running velocity (below).

- **Age.** Each node has independent arming, move and velocity age settings.
  These default to off. Arming copies a [current snapshot](#refresh-motion-evidence)
  using the move cap for position and the velocity cap for velocity. A
  failed copy leaves motion without limit evidence. Widening a cap cannot
  restore an earlier copy. The guard checks the original windows again
  at admission and before transmission. Equality passes the age check,
  but the next service turn may already be too late.
  Two single armings may run before either move begins.
  `Ta` and `Te` also acquire both nodes. Use `timing arming-age MICROSECONDS`
  to impose a limit from the first state field's acquisition. Selection and
  printing an arming record do not refresh it. On a fixture with no qualified
  command scale or absolute coordinate relation, specify `deadline MS` or
  `deadline none` on the console move.
- **One use.** An admitted move or velocity consumes its prerequisites (ProbeMotion).
  Each axis owns its arming copy, so arming the other axis does not replace it.
  Consumed, expired, wrong-kind or changed-generation evidence is still refused;
  arm again for each motion.
- **Changes are explicit experiments.** Ordinary `TY`/`TB` arming closes both change
  gates. `scripts/s2_bench_console.py --allow-changes --send "<complete TY or TB line>"`
  appends the final `,1` before CRC framing. Without the option the omitted flag is
  closed; an explicit flag must agree with the option. The admitted trial ID is the
  change evidence record, with `ATTENDED_EXPERIMENT` scope, never a measured flag.
  It grants no command/feedback scale relation or endpoint-retarget permission.
  Changed endpoints still need the ordinary reviewed relation evidence. See the
  [complete usage and limits](../../docs/bench/20261116-p54/diagnostics.md#explicit-console-change-experiments).
  Arming and campaign caps are checked on the retained operation's axis, even
  when another node is selected; a change never changes that selection.
- **NMT evidence replay.** The finite NMT/velocity experiment's summaries are
  checked against stage/request identity, copied local TX reports, fresh
  heartbeat bounds and the complete seven-field ordinary read cycle behind each
  sample. A successful summary alone cannot replace missing raw evidence.
  Declared capture loss retains the native outcome while limiting correlation.
- **Host coordinates before the enable.** `stepsperturn` and `axis origin` advance the binding's configuration epoch,
  which drops the session's latest controlword, and the session refuses a second enable once it has enabled. So set a
  scale and an origin, each with its own `TX` witness (the scale consumes the witness), before the bench's `TE` enable
  in a boot; afterwards `TY` and the motion. `moveby` and `moveto` need the scale; `moveto` needs the origin;
  `move relative N steps native RPM configured` needs neither.
- **Counts and optional caps.** Each admitted console motion counts as a bench route of its kind (`motion=` in
  `PONG`): a move as MOVE, a velocity as VELOCITY with its own stop as STOP, an enable, alarm clear or position clear as
  their routes. Since 2026-11-17 the per-boot caps on those counts are an optional guard, off in this image
  (`BenchRoute::setCaps`; `RouteCaps::campaign()` restores packet 22's 12 per boot and 3 per route kind and node). With
  caps set, a line they no longer admit answers `bench_motion_budget_spent` before the console sees it. A console
  `stop` is counted as STOP and never refused for the caps. `scripts/s2_bench.py` keeps its campaign ledger as the
  record; its caps apply only with `--motion-caps`.
- **Persistence attempts.** The runner requires `--persistence-specimen` for `save` and `restore`, even with caps off.
  Keep the same case-sensitive fixture label for a physical drive across node changes. The runner records the
  label before passing the command to the image.
  With the caps enabled, an attempt consumes both the address and specimen budget even if the reply is lost.
  The label is a caller assertion. The runner checks each prepared restore's printed fields against the
  typed uploads. A damaged capture leaves the attempt charged. Keep it for review and do not repeat the write.
  See the [commissioning guide](../../docs/commissioning.md#prompt-61-counted-saves-the-backup-record-and-the-bench-routes).
- **Stop.** Before a `stop` reaches the console its prerequisites are named again: the arming line's stop budgets from
  this request (deadline, best-effort deadline, interval, as `BenchRoute::startStop` sets them) and the latest complete
  state: the session's last move or velocity cycle, else the arming's read while it stands, else the session's empty
  read, which leaves only the best-effort `000B` (give `stopBestEffortMs` in the arming line so that a stop stays
  possible on stale state). It keeps its reserved reply under output pressure. Not available while a bench route holds
  the owner (above).
- **Velocity.** A finite console velocity ends with its own stop at the due time, its only software bound. `cancel`
  (with or without its ID) is refused `not_cancellable` while the run is retained, because a local cancel would also
  withdraw that stop while the drive may turn. End a run early with `stop normal|fast`: the session withdraws the run
  and its stop first, then sends the explicit one (`test/bench_console_test.cpp` shows a stop word leaving for an
  accepted HALT and QUICK_STOP, with or without a best-effort budget, and for a refused or unparsed explicit stop).
- **Faults.** The console's motion downloads go to `ProbeMotion::preflight` first in main.cpp's dispatcher, never on to
  the route's more permissive check: more than one EMCY of that node since the arming, or one with a nonzero code,
  holds the next download back unsent and fences the session (`DRIVE_FAULT`). This is stricter than BenchRoute's own
  rule, which applies the same test each service turn and then moves its baseline: the console's baseline is set once,
  at the node's successful move or velocity arming, so two no-error (code 0) EMCYs at any time after it hold every
  later download too. Nothing is cancelled or stopped because of an EMCY between downloads: a stop stays the operator's
  explicit request, and the attendant's cutoff the immediate control.
- **Not armed here.** `enable` (its evidence expires one second after its fresh read, which no console round trip
  meets: use `TE`), `home` (no homing record exists; HOME stays closed), `alarm-clear` and `position-clear` have no
  arming; the console refuses them for missing prerequisites.

Example, node 1 released in mode 1 at 6064 0, scale and origin first (every evidence value below is a placeholder,
never a measurement; take them from the reviewed record):

```text
python scripts/s2_bench_console.py --send c --send o --send "@1 host 0" --send "TX1,501,1,0" --send "@2 stepsperturn 1600" \
    --send r
python scripts/s2_bench_console.py --send "TX1,502,1,0" --send "@3 axis origin 0" --send r
# Follow Refresh motion evidence above. Review and release snapshot 503.
# Declare the actual wiring for the selected axis.
python scripts/s2_bench.py ... enable ...   # Separately authorized TE, trial 504. Check and release it.
python scripts/s2_bench_console.py --send "@4 speed 30" --send "@5 accel 500" --send "@6 decel 500" \
    --send "TY1,505,1,0,100,<record>,...,1,0,2000,3000,100" --send "@7 moveby 800" --send "@8 release 1" --send r
```

Each `r` in this single-node sequence releases the arming record after its `END trial` line.
Protocol 20 can retain another node's record while the selected node takes a new trial.
Use the [addressed record commands](#application-uart-rate-and-route-records) when both nodes have records.

`scripts/s2_bench_console.py` sends each step only after the previous one was answered (a console line's reply and,
when admitted, its terminal; a `T` line's `TRIAL admitted` and, for an arming, its notice; a bench byte's own reply,
and for `r` first the `END trial` of a record it saw admitted),
opens the recorded ESP-Prog2 without driving EN or BOOT, never retries, and stops at the first refusal, `ok:false` or
timeout with the remaining steps unsent. Captured boot output stops the sequence too. `--output` keeps every received byte; `--dry-run` prints the framed bytes.

Host tests: `test/bench_console_test.cpp` (the gate table, collection, held and whole output, the premise, console reads
on bench slots, every exclusion rule above, then the arming routes and console moves through the real firmware assembly,
owner, `BenchRoute`, `AxisSession` and `ProbeMotion` against the bench route suite's synthetic drives
(`test/support/BenchDrive.h`): a relative move, the caps, the replaced arming, a stop during a move, an EMCY holding back
the first download, scale, origin, `moveby` and `moveto` in the order above, and a velocity arming from a released
mode 3 standstill with the console's finite run and its own stop); `scripts/s2_bench_console_test.py`
(the helper offline). Nothing here has run on a drive: console motion on the bench is unqualified until a bench run.

Each axis owns its motion attachment and arming copy, including observation timestamps and generation checks. `stop ID [normal|fast]`
addresses a logical axis independently of selection; `stop all [normal|fast]`
retains separate member results. Both forms default to fast. Existing selected
`stop normal`/`stop fast` remain available.

The native bench test now starts both fake axes, stops one while the other runs,
and tests a group request with a previously retained member stop. This is host
evidence only. The [paired runner](../../docs/runners.md#two-independently-moving-axes)
uses this ordinary console path, the same durable campaign ledger and separately
planned per-axis stops. It does not arm or enable either axis.

Acquisition and route records now share the existing internal-RAM record arena.
Explicit release precedes detachment and replacement; collector identities,
control/fault history and per-axis arming copies remain stationary. Soak, capture
and watch storage remains separate. See the [storage report](../../docs/reports/prompt_53_storage.md)
for measured layouts and runtime checks still assigned to prompt54.

## Pass timing (prompt 56)

After the `STATS` line, `s` prints four `TIMING` lines, one per turn, for the window since the
previous `s`; the window then restarts. They are diagnostics only and change no traffic.

- `TIMING pass`: owner-task passes. `window` (us) and `passes` give passes per second. `workMin`,
  `workMean` and `workMax` are a pass's work from the loop top to the idle call, in us; `periodMax` is
  the longest time between two pass starts. `h1`, `h2`, `h3`, `h5` and `hLong` count passes under 1, 2,
  3 and 5 ms and the rest. `queuedHigh`, `activeHigh` and `retainedHigh` are the owner's
  `OwnerResources` maxima, sampled at each pass end.
- `TIMING phase`: CPU cycles per running `FirmwareProbe::service` turn, mean and maximum, for
  `poll` (TWAI events), `app` (the owner turn and the sessions), `promote` (one SDK submission) and
  `evidence` (the bench collector), at `cpuMhz`. The collectors, soak and console after
  `firmware.service()` are the rest of the pass work. `dispatches`, `dispatchMean` and `dispatchMax`
  count and time (CPU cycles) the pass's last step, `FirmwareProbe::dispatchAdmitted()`: a
  dispatch-only owner turn at the owner's own last time that hands over what the records, soak,
  console and runtime admitted during the pass. It receives nothing and reads no TWAI events. The
  owner's queue cutoff runs from admission, so that work no longer waits a pass for the next
  `firmware.service()`; a cutoff shorter than one pass then no longer ends it unsent. The turn
  runs only when the owner's resource counts show new SDO, NMT or SYNC work since the pass's
  owner turn, so `dispatches` counts those passes and an idle pass adds nothing to these fields.
- `TIMING twai`: from the driver callbacks' ESP timer, in us. `submit*` runs from the SDK submission
  to the TX-done callback; `reply*` from a successful TX done to the next reception's callback, which
  is the SDO reply only when no other frame arrives in between (no PDO, heartbeat or other node).
  `rxHigh` is the most frames held in the driver's RX copy FIFO at once.
- `TIMING bench` (backlog S33): the whole owner pass by phase, as `mean/max` in us (CPU cycles
  divided by the CPU MHz) over `passes`. `fw` is the loop top through `firmware.service()`;
  `sync1` the SYNC turn right after it with its handoff; `records` the bench records, link and
  timing lines, watch, captures and dumps up to the console; `console` is `BenchConsole::service`
  (the shared console turn and its output drain); `tail` the dumps, input-loss handling and
  single-byte commands after it; `runtime` is `espCanService` (`canRuntimeService`); `sync2` the
  SYNC turn after the pass's last admission; `dispatch` the final
  `FirmwareProbe::dispatchAdmitted()`; and `end` the resource sample and `espCanEndPass`. Together
  the phases cover the `TIMING pass` work; the idle wait between passes is not in them. The SYNC
  turns call `ProbeConsole::serviceSync` and are no-ops without a retained `sync period` or
  `sync once` schedule; with one, `sync latency` reports how long its slot reports waited.

## Application UART rate and route records

The S2 and ESP-Prog-2 exchange UART0 bytes at the rate in
[ConsoleBaud.h](../common/ConsoleBaud.h), 8N1. The fixture CAN bitrate is 1 Mbit/s.
The ROM flash tool uses its independently measured 115200 baud. S3 uses USB
Serial/JTAG. ESP-IDF 5.5.5 declares a 5,000,000 bit/s S2 peripheral limit in
`components/soc/esp32s2/include/soc/soc_caps.h` (`SOC_UART_BITRATE_MAX`).
The application defaults to **2,000,000 baud**, an exact UART clock divisor on the S2. The fixture gave two identical long dumps and zero loss or rejection counters at 921600, 2,000,000 and 3,000,000 baud. The default was 3,000,000 until backlog S45 found byte loss in long runs at that rate; the comparison between the two rates is still to be measured. [Recorded measurements](../../docs/bench/20261202-p75-runtime/README.md)
Override the application rate with `--baud` on both the S2 builder
and runner. Direct IDF builds accept `-DMOTORCONTROLCAN_CONSOLE_BAUD=921600`.
The 2026-11-17 campaign recorded the earlier 115200-baud firmware. Preserve the
rate on each capture when comparing it with a new run.

From route protocol 20 the image reports the enabled controlled node IDs in `PONG controlled=`,
and the retained `node:trial` pairs in `records=`. An empty list prints `-`.
Use an addressed dump or release when another record is present. For example,
`--send "T!d37,501"` waits for node 37's trial 501 through its matching END.
`--send "T!r37,501"` releases that exact record. The runner adds the CRC,
checks protocol and baud, and preserves intervening console replies in the raw
capture. Ordinary T routes use the physical node ID from the runtime table.

For the baud matrix, start a fresh bench image at **each** of 921600, 2000000
and 3000000. These PowerShell commands show one rate for the recorded fixture.
Choose fresh output directories for each attempt. A readiness I/O trial uses
typed reads and supplies a long retained record. The ordinary flash, image
identity and controller-start checks still apply. Each flash restarts the MCU,
so it needs one fresh read of each node from the image still running, at that
image's rate and after its controller start (here `readiness-actions`), which
must still be at most 120 s old when `read_mac` runs. Build each rate with
`--build-only` first so the guarded flash is quick; a refusal writes nothing,
so read both nodes again and repeat.

```powershell
$rate = 921600
$trial = 501
$sdk = "C:/esp/v5.5.5"
$idfTools = "$sdk/tools"
$env:PATH = "$idfTools/tools/xtensa-esp-elf/esp-14.2.0_20260121/xtensa-esp-elf/bin;$idfTools/tools/cmake/3.30.2/bin;$idfTools/tools/ninja/1.12.1;$env:PATH"
$idf = @("--idf-path", "$sdk/esp-idf", "--idf-tools-path", $idfTools, "--idf-python", "$idfTools/python_env/idf5.5_py3.12_env/Scripts/python.exe")
$running = 115200  # the rate of the image still running, its controller started
$read = 401        # an unused trial number in that image's boot
python scripts/s2_flash.py @idf --build-only --baud $rate --build-dir "C:/esp/build/mcc75-$rate" --output ".build/p75-build-$rate"
python scripts/s2_bench.py --baud $running --port COM15 --serial 94A990398B40 --command readiness-actions --node 1 --trial $read --fault-led unobserved --seconds 30 --output ".build/p75-before1-$rate"
python scripts/s2_bench.py --baud $running --port COM15 --serial 94A990398B40 --command readiness-actions --node 2 --trial ($read + 1) --fault-led unobserved --seconds 30 --output ".build/p75-before2-$rate"
python scripts/s2_flash.py @idf --flash --baud $rate --port COM15 --serial 94A990398B40 --build-dir "C:/esp/build/mcc75-$rate" --output ".build/p75-flash-$rate" --released-evidence ".build/p75-before1-$rate" ".build/p75-before2-$rate"
python scripts/s2_bench.py --baud $rate --port COM15 --serial 94A990398B40 --command ping --seconds 2 --output ".build/p75-ping-$rate"
python scripts/s2_flash.py --check-ping ".build/p75-ping-$rate" --artifact ".build/p75-flash-$rate"
python scripts/s2_bench_console.py --baud $rate --port COM15 --send c --send o
python scripts/s2_bench.py --baud $rate --port COM15 --serial 94A990398B40 --command readiness-io --node 1 --trial $trial --seconds 45 --output ".build/p75-io-$rate"
python scripts/s2_uart_trial.py --baud $rate --port COM15 --node 1 --trial $trial --output ".build/p75-uart-$rate"
python scripts/s2_bench_console.py --baud $rate --port COM15 --send "T!r1,$trial"
```

Inspect each command's exit status before the next step. The UART trial stores
`rx.bin`, host-timed transcript, request and summary in a new directory. A clean
trial requires two byte-identical complete dumps of at least 4096 bytes with the
expected node, trial and row counts. Use the same quiet retained record for both
dumps. The two cached `drv` replies must show stable input and console loss
counters. The enclosing bench `STATS` snapshots must also agree on
`benchDiscard`. The summary records any rise in `outputRejected`, which counts whole
queue submissions that could not fit at that instant. It also reports the bytes,
time and hash for each dump. Select the highest rate with a clean fixture run.
