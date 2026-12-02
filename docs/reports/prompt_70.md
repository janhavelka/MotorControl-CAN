# Prompt 70 ? checked startup, application storage and reboot handling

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

Reviewed EN86 original PDF pages 15?16 (printed 13?14) and original EDS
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

The reset test route is explicitly guarded by the same released/no-SYNC evidence.
Software reset can interrupt its own reply. The task-watchdog hook refuses when
SDK panic-on-timeout or subscription is unavailable. No actual resets, flash
settings writes or motor operations were performed on the bench. Prompt 70 remains
Partial for the unavailable physical trials and the startup write opt-in/legacy
bench interpretation gaps stated above.
