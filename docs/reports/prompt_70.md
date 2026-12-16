# Prompt 70 - checked startup, application storage and reboot handling

Date: 2026-12-02. Execution on `main`, base `0baaed33` (fast-forwarded from
`fcca8db1` after fetch). The two existing VS Code configuration edits belong to
other work and are excluded. Prompt 55 supplies owner reuse and presence, 57
identity and release policy, 61 explicit communication/settings operations, 68
the shared CAN task and bounded runtime. No library persistence is added.

## Source audit

| Sibling | Current revision / state | Seam and adoption |
| --- | --- | --- |
| MotorControl-RS | `42730d58ddd256cc1a693bc5a6d6a3f2c7f8e620`, clean | `examples/probe_idf/main/main.cpp::ownerTask` initializes outputs inactive before `beginApplication`; `examples/probe_cli/ProbeApp.cpp::beginApplication` validates board options. `examples/probe_cli/PersistenceApp.h::persistencePrepareRead/persistenceCaptureFailed` retains typed identity/config/state and failed partial evidence. Adopt explicit safe startup outputs and checked reads; drive save/restore is separate from application storage. |
| FieldCore-node | `fa5b835235c71a37a2c5dd590d8967396e3852be`, clean | `src/app/App.cpp::App::setup` sets safe outputs then early owners/settings, then settings-dependent owners; `src/settings/ProfileSettingsCodec.cpp::decode`, `SettingsPersistenceService.cpp::finishSettingsLoad` and `SettingsPersistence.h::selectSettingsRecords` validate records, choose valid A/B and report defaults. Adopt envelope/CRC, generation and fallback; reject automatic save, FRAM/backup/catalogue machinery. `src/system/SystemRuntime.cpp::resetReasonName` maps `esp_reset_reason()`; retain interpreted and raw reasons. |

Reviewed EN86 original PDF pages 15-16 (printed 13-14) and original EDS
map fields `1600..1603`, `1A00..1A03`, subindex 0 U8, 1..4 U32, RW and
non-mappable. The 40 reviewed ledger rows keep Q20 read effect unestablished.
The two complete 95-field raw terminal sets in
[November 16 retained capture](../bench/20261116-p51-final-communication/rx.txt)
agree on all eight maps. RPDO1 count 4, words `60400010 60600008 60980008
607A0020`; TPDO1 count 3, words `60410010 60610008 60640020 00000000`,
other maps zero. EDS defaults differ. These are compared raw observations; they
do not qualify map activation, map writes or synchronous samples. Startup grants
only exact finite PDO read transfers within the selected fixture's intent.

Cold mode 0 and ramps 100 ms came from `docs/bench/20261102-final-node1/rx.txt`
and node2's equivalent capture, not a promised firmware initial state. The
[November 16 HIL campaign](2026-11-16_hil_campaign.md) found both heartbeat
producer words zero after power cycle; startup never changes 1017. DI0..2 raw
functions 1/2/3, remaining 0 and polarity 0 are the prompt 77 restored baseline.
The identity reference is `measuredIdentity()` for the two CL86-C specimens;
identity width policy is explicitly selected, firmware differences remain reported.

ESP-IDF 5.5.5 [NVS documentation](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s2/api-reference/storage/nvs_flash.html)
requires `nvs_commit` after `nvs_set_blob`. The [flash concurrency documentation](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s2/api-reference/peripherals/spi_flash/spi_flash_concurrency.html)
and [TWAI cache-safety guidance](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32s2/api-reference/peripherals/twai.html#cache-safety)
explain non-cache-safe interrupt deferral. The actual S2 default disables
cache-safe TWAI ISR. Initialize storage before CAN installation, no automatic
record write/erase, and guard explicit flash writes using current released
observations, absent SYNC and quiet owner work.

## Implementation

- Stationary `AxisSettingsStore`: canonical fixed 640-byte envelope with magic,
  record/schema versions, generation, CRC-32 and reserved zero tail. Load validates
  A and B independently. Save replaces the inactive slot and verifies it, refusing
  ambiguity, exhausted sequence, uncertain release or SYNC. No automatic repair save.
- `StartupChecks`: bounded passive/read phases use existing discovery, exact typed
  read groups and identity policy. Reports preserve heard vs silent answering,
  unavailable and unresolved, product/firmware comparison, field mismatches and
  released observation. Required axes gate initial READY; optional unavailable
  axes remain excluded. One boot drain marker is permitted only under current
  accepted reuse policy; no automatic reaccept or motion replay.
- Reboot observation retires lane readiness and queued binding evidence. The
  supervisor optionally requests a bounded stop of the other lane, collects its
  real terminal and repeats verification. Acknowledgment is a separate operator
  action; rerunning startup cannot substitute for it. Existing job-owned abort
  policy still applies to its own moves.
- `ApplicationEventLog` keeps sixteen events in RAM, plus MCU reset reason outside
  ring eviction. The ESP backend uses NVS/Preferences and explicit guarded writes.
  Console routes are shared with the worker; S2 bench places larger storage on
  demand and does not expose raw experiment routes once checked startup is selected.
- Board policy opts into checked startup; generic compile fixtures remain inactive.
  The checked startup currently supports readback only. Volatile-write, NMT Start
  and PDO mapping opt-ins remain unimplemented. Runtime table rebind belongs to 75.
  Initial shared selected-axis attachment uses persisted units/native limits; typed
  runtime and shared motion admission apply configured RPM and absolute endpoint bounds.
  Existing legacy bench arming does not consume the persisted unit scales.

## Verification and remaining physical work

Focused Release C++11 fake tests cover A/B corruption, version/CRC, write guard,
ring overwrite, silent powered drives, optional/required missing nodes, no-response
quarantine, product and configuration mismatch, boot/recheck policy and ack. The
console test exercises shared runtime dispatch and fake storage. Combined Release GCC build and the 12 focused tests passed on the final source; prior broader focused run passed 16 tests. The integrated moving fixture exercised 65,544 checks including real boot-up with active native operations, old queued work, peer stop/continue and event observations. Repository, planning integrity, generated version/catalogue and operations checks passed. Pinned Doxygen 1.13.2 and local Arduino S3 compile/link and exact shared inputs passed on the preceding integrated code. Local IDF gate is unavailable because the pinned IDF_PATH is absent. The local package gate and final exact-commit remote results are below.

Bench: no hardware or flash trial was run during this stage. Both Windows PnP and Python serial enumeration showed only Bluetooth COM3/4/10/13; the documented ESP-Prog2 COM15 fixture was absent. Owner absence forbids
persistent changes and requires the owner for NMT Reset Node/power cycle. Startup
with already powered drives, save/load across MCU reset, watchdog/software reset
reason and released drive reboot remain explicitly deferred; physical qualification
requires the corresponding fixture and exact image.

Delegation: normal coding agents owned table/codec tests, event ring/audit and
startup state machine/fake tests on the same main checkout. Independent log-agent
review found ack bypass on recheck, boot-only freshness, incomplete release
invalidation and repeated presence events; these were addressed in the integrated
application. The lead owns shared integration, verification and Git.

## Integration verification correction

The first integrated commit was `b6577bb3`. The local pinned Xtensa 14.2.0
stack gate found a 2080-byte console frame and a worst 8752-byte known call
chain, caused by placing a second complete table in the console and nesting a
communication read context beneath ordinary-read policy validation. The correction
restores only the edited row on validation failure and keeps the reviewed mapping
preparation outside ordinary-read policy preparation. All four local pinned
S2/S3 `-Os`/`-Og` strict configurations then passed with maximum frame 2016 bytes
(2048 limit) and maximum known chain 7248 bytes (8192 limit), no waivers.
The 4 affected native application/console/startup tests and strict pinned Doxygen
passed after this correction. The full native run passed 193 of 198 tests; the
package link to the excluded firmware guide and repository mutation fixture order
were corrected. The four repository, planning, ledger and bench CLI tests passed on sequential isolated reruns (51.75, 112.01, 31.16 and 15.13 seconds). The separate package gate then passed export links, installed consumers, C++11/C++17/no-RTTI, bus package, isolated applications, capacity and IDF CMake boundary.
The repository checker and actual CTest registration inventory passed.

## Final handoff

The exact implementation revision `e9310c4cb0c548f74b79f09e22980e474fe4b2f8`
passed all five jobs of the [verification run 46925414108](https://github.com/janhavelka/MotorControl-CAN/actions/runs/46925414108):
Windows quick GCC, full Linux GCC and Clang with ASan/UBSan, Arduino 3.3.11,
and ESP-IDF 5.5.5 including S2/S3 shared firmware, S2 bench, isolated component
and bus/storage consumers, and strict stack verification using actual compile
commands. Both full native CI jobs include package and pinned Doxygen 1.13.2.
The earlier run 46924364163 on `b6577bb3` failed the repository mutation fixture
and stack gate; the subsequent source/test corrections were verified rather than
waiving those failures. The implementation revision was pushed to `origin/main`
and a fresh fetch showed zero ahead/behind. Documentation handoff follows as a
small separate commit.

## Bench, 2026-12-05 (prompt 66 campaign)

S2 bench, both CL86-C drives released, unattended under the owner's return statement of
2026-12-05. The [prompt 66 report](prompt_66.md) lists the images and the raw-run archive.

**Image `76fa63b3`** (runs 030 to 040). `startup start` was accepted, then every `startup show`
for 138 s answered `busy`, `pending`, `heard=false`, `answered=false`. The startup sent nothing
(TX unchanged), while node 2's heartbeat arrived about once a second. Node 1's `1017` was 0.
The same happened after an MCU reset (039: still pending at +40.5 s). With no released witness:

- `config save` was refused;
- `log reset-test software` was refused;
- `config show` showed no stored copy (slot -1, generation 0).

The cause of the stall is not established (backlog S31).

**Image `736ce271`** (runs 135 to 151):

- Startup first needed `useaddr 1` (`selection_changed_outside_console_select_again`).
- It then reported `config_mismatch` with four fields per axis.
- `config set accel_ms` was refused (`invalid_axis_setting`); the editor accepts `accel`/`decel`
  only, while `config show` prints `accel_ms`/`decel_ms` (backlog S36).
- After the edits the check passed (ready, `motion_allowed`). Axis 0 showed `heard=false`,
  `answered=true` with `1017=1000`. The source's passive window (500 ms) is shorter than that
  heartbeat.
- Saves made about 20 s or more after startup were refused (`config save`, and `log save` with
  `log_save_refused_or_failed`). Saves made 4 s after a fresh startup succeeded (142: slot 0,
  generation 1, copy a ok). This fits the release-witness age cap (S31).
- Save/load across an MCU reset (144): the table survived on both axes. `log show` then listed
  only the new boot (count 1). `log show` reads RAM, and the NVS copy has no reader (backlog S30).
- Software reset (145, 147): the reason read `software`, raw 3.
- Task-watchdog reset: `reset_test_unavailable` (148). The image does not set
  `CONFIG_ESP_TASK_WDT_PANIC` (backlog S32).
- Once the console's startup is engaged, the bench `start` is refused (149, `startup-policy`).

Startup with already powered drives was measured with `1017` = 1000 on both nodes. Node 1's value had
been written (volatile) in prompt 54's SYNC setup that morning, so it is not the power-on value; that
value was 0 (run 041).

**NMT Reset Node of node 2** (image `4dbad890`, runs 289 to 324;
[plan](../bench/20261205-p66/plans/p70-reset-node2-b.json)):

- Before (289, 293): node 2 released and still, `8050`/`0011`. The K2 communication group was read.
- The first attempt (294) was refused before TX: the runner sent `N2,r` while the `n` network dump was
  still printing (`networkDump`). Plan attempt 2 waits for `END network`. Runs 295 and 297 were refused
  `watch_running` until a 60 s PDO watch ended (backlog S46).
- Reset (299): `N2,r` (COB-ID `0x000`, data `81 02`) was sent once and its TX confirmed. The boot-up
  frame `0x702 00` arrived within about 3 ms of admission, and the first heartbeat (`7F`,
  Pre-operational) 1.0 s later. Node 2's network epoch went from 1 to 3.
- Raw read (312): node 2 `C050`/`0015`, mode 1. `6064`, `6081`, `6083`, `6084`, `607A`, `60FF` and
  `2201` were unchanged. The K2 communication group (314) was identical to 293.
- Bench routes after the boot-up (300 to 311) were refused: `COMM reason=unresolved` (306) until the
  explicit marker `z` (308), and route `reason=session` (300, 305, 310).
- Recovery (322 to 324): `L` showed node 2 `unresolved=0`, `bootUps=1`. `x` closed both sessions
  (nothing sent). The node 2 readiness route (trial 1344) was admitted and read `C050`/`0015`, mode 1,
  `6064=29930`.

On these specimens a Reset Node kept the RAM motion values and the communication settings, and the
drive came back Pre-operational and released. This is consistent with 2026-11-13, when an NMT reset
did not clear `FF05`.

The `reason=session` refusals come from the bench, not the library. The boot-up marks the SDO route
unresolved, as the library intends. A bench route on the unresolved node opened an `AxisSession`
without a reservation, was refused `session`, and left that session open. The `x` at 304 came before
the marker, so the next refused route reopened the session, and after `z` the routes stayed refused
until a further `x`. This was reproduced on the host through the real bench route, owner, SDO client,
session and console (backlog S42). Fixed in `d05b3787`: a route on an unresolved node is refused `unresolved`
before it opens anything. Bench check on that image (runs 346 to 354): after `x` and a second Reset Node of node 2,
a node 2 route was refused `unresolved`, and after one `z` the next route was admitted with no further `x`.

No checked-startup command ran in runs 289 to 324, so this reset did not exercise the application's
reboot recheck and acknowledgment. Not run: a natural drive power cycle.

## Reset test guard and remaining work

The reset test route is explicitly guarded by the same released/no-SYNC evidence.
Software reset can interrupt its own reply. The task-watchdog hook refuses when
SDK panic-on-timeout or subscription is unavailable. No actual resets, flash
settings writes or motor operations were performed on the bench during this stage;
the 2026-12-05 bench section above records the later trials, including the NMT
Reset Node of node 2. Prompt 70 remains Partial for the task-watchdog reset reason
(not configured on the image, backlog S32), a natural drive power cycle with the
reboot recheck and acknowledgment, the startup stall seen on image `76fa63b3` with
node 1 at its power-on `1017=0` (S31), and the startup write opt-in/legacy bench
interpretation gaps stated above.

## Configuration readback during startup supervision, 16 December

After seven RPDO2 writes, the new binding queued a startup check while
commissioning still needed its session. Run 862 reported an uncertain local
withdrawal and run 867 independently found the new map on the drive.
The native regression `configurationDuringStartupSupervision` reproduced
the withdrawal after the first readback. The session can briefly be idle
between transfers even though the operation still owns its sequence.

`ProbeConsole::observeApplication` now passes the active commissioning
node into `StartupChecks::advance`. Observations and immediate invalidation
continue. Only that node's queued check waits. The regression requires all
five readbacks, the subsequent startup check and acknowledgement requirement,
and the unaffected peer's availability. The focused startup, probe console,
bench console, commissioning, PDO and prompt 70 checks passed locally.

[Run 949](../bench/20261216-targets/README.md#target-only-result) confirmed
the map on the updated S2 before the startup recheck. Runs 945 to 948
also showed intermittent unresolved startup results despite successful
direct reads. The session ownership fix covered a different failure.

## Startup after a communication inventory, 16 December

The two `K` inventories in run 938 ended their `1603:04` reads at operations
23 and 41. Further reads on node 2 reached operation 59. In runs 945 and
946 neither startup check passed. Run 947 passed only node 1, then 948
passed both. In run 982 the inventory reached operations 200 and 218.
Runs 986, 987, 989 and 990 ended with `outcome=unresolved` on both lanes,
despite successful probes, identities and heartbeat settings. The two
and three reported differences had no blocking entries. The separate
`unresolved=false` field reports the SDO channel's quarantine state.
The trace dropped 177 copies in run 990, so it cannot identify the exact
refusal on the S2.

The native test `startupAfterInventory` retains the last grant on each channel
from the operation numbers in run 982. Before the fix the first reviewed
map request, `1600:00` step 1, was refused locally on each channel. Its
operation was 7 on the first lane and 14 on the second, below 200 and 218.
Both lanes had answered and neither was quarantined. A new serial alone
cannot satisfy `SdoClient::authorizeExperiment`. It also checks the operation
and step against earlier grants, including those from a released session.
Starting more checks advanced the application counter, which explains how
a later check could pass without changing the drive.

`StartupChecks::startStep` now reads the channel's last grant operation
before preparing each PDO map. `ProbeApp::requestAt` selects an operation
above that value and both the application and reservation counters. Exhaustion
still refuses before admission. Each upload needs its own review. The first
startup in the native regression now passes with 40 map grants on each
channel and no writes. The focused `startup_checks`, `node_supervisor`,
`probe_app`, `probe_console` and `probe_commissioning_app` tests passed.
[Runs 1001 and 1002](../bench/20261216-sync/README.md#startup-regression)
repeated both inventories before the first startup on the updated S2.
Both checks passed on that attempt. The console still lacked room to
attach both startup axes together. Run 1003 switched between them.

The source check used MotorControl-RS `535bce57` with two untracked example
manifests. `examples/probe_cli/ProbeApp.cpp::beginApplication` validates
startup options, and `PersistenceApp.h::persistencePrepareRead` uses an
explicit operation and deadline. Keep those bounds. The CAN channel's
one-use grant history has no RTU counterpart here. FieldCore-node
`6cdcfb66` was clean. `src/app/App.cpp::setup` starts the early owners
before loading settings, and `src/settings/SettingsPersistenceService.cpp::finishSettingsLoad`
confirms the selected records before applying them. Keep that ordering
and leave the application's saved settings unchanged during a check.
