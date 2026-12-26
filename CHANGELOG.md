# Changelog

All notable changes are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

`library.json` sets the version. The development candidate is 0.1.0.
No release, tag or package has been published.

Entries are grouped by change type and area for users of the core library, the
optional bus package, the example firmware and the bench tools. "Host-tested"
means native tests through the fake owner and controller. "Observed" means runs
on the ESP32-S2 bench with two CL86-C specimens of one firmware. These results
apply only to the tested specimens. Model, firmware and feature qualification
remain separate. The
[detailed history](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/changelog_history.md)
keeps the original dated entries up to 2026-12-07, with commit IDs, images, trial numbers
and measurements. Repository links describe current `main`.

**Lichuan action word reads**

- `prepareDriverRead` accepts `ALARM_RESET` and `POSITION_CLEAR` separately.
  Each needs a one-use upload review. `getDriver` returns the raw U16 in
  `alarmResetRaw` or `positionClearRaw`. Rebuild consumers for the new
  `DriverObservation` fields. No polling or write permission changed.

**Fault recovery in the example firmware**

- The optional clear policy now refuses a reset when the current axis has
  reported a conflicting nonzero EMCY, even if `603F` still reads FF05.
  The submitted attempt counts against the configured limits.

**Node commissioning**

- `node-setting confirm before` and `confirm requested` now share two
  read-only slots with separate deadlines. After an explicit same-axis
  table rebind, check the isolated peer with `read identity` before using
  a remaining slot. An unconfirmed download still blocks rebinding.
  A stored address does not establish activation.
- `prepareNodeSettingConfirmation` accepts an optional session operation.
  Omitting it keeps the original operation. Rebuild consumers because
  `NodeSettingConfirmation` now stores this ID and the function signature
  changed. Update function pointers for the extra `uint32_t` parameter.
  The application retains the original write and its uncertainty.

**Scope**

- Portable C++11 core (`MotorControlCAN::MotorControlCAN`): exact units, axis and
  reference conversion, Classical CAN frame and CANopen SDO, NMT and PDO values, the
  common axis interface and the Lichuan C profile, with the CL86-C as the first family.
  The core performs no I/O, allocation, clock reads, sleeps or retries.
- Optional MotorControl-CAN-Bus package: pinned CANopenNode adapter, one CAN owner per
  interface, the Lichuan axis binding and the ESP32-S2/S3 TWAI adapter.
- Example application shared by Arduino and ESP-IDF, a native runtime, an S2 bench image,
  one shared console and Python runners.
- Nanotec N5 and maxon EPOS4 remain test-only design contrasts. Proprietary CAN and CAN FD
  are not implemented.

**Known limitations**

- Lichuan C on the CL86-C is the only implemented family. Two specimens of one firmware
  do not establish other firmware or the OL86-C, CL57-C or OL57-C.
- PDO remapping beyond fixed TPDO1 and the controlword-only RPDO (prompt 18, Q17),
  same-cycle sample provenance (Q27), shared RPDO buffering (Q28), route reuse premises
  (Q18) and the full persistence scope (Q15) remain open.
- Sustained 10 ms two-axis SYNC missed on the 2026-12-05 images and on image `89cad59b`
  (996 and 2287 slots, 2026-12-07), where the failing slots were sent in their window and
  read late (backlog S33). With slots judged at the owner's time, image `65cc7e97`
  completed 180,000 of 180,000 slots in 30 minutes on the board, and a repeat on
  2026-12-08 was captured in full by the host after the probe firmware update (S45).
  20 ms ran 30 minutes on the board.
- Homing, wired stop and switch trials, the watchdog, ESP32-S3 and PSRAM boards, the
  Arduino S2 build and related-model fixtures are not qualified.
- Many 2026-12 example and bench changes are host-tested only; their bench checks are
  listed in `docs/backlog.md` and the progress table.
- The example event log's flash copy has no reader (backlog S30). `log show` reads the RAM
  ring only, so after an MCU reset it lists only the new boot; `log save` writes the NVS
  `events` copy, and nothing in the examples reads it back.

Earlier promptset audits: [24 October](https://github.com/janhavelka/MotorControl-CAN/blob/7183432652e83e40940966e5b1cec863325e39f7/docs/audit/PROMPTSET_REVIEW_2026-10-24.md)
and [28 October](https://github.com/janhavelka/MotorControl-CAN/blob/7183432652e83e40940966e5b1cec863325e39f7/docs/audit/PROMPTSET_REVIEW_2026-10-28.md).

### Added

#### Drive checks, firmware and bench commands

- Added `rpdo shutdown10` to check a released drive after ten SYNCs at 10 ms.
  The console requests status after local Shutdown transmission.
- Added an isolated CL86-C test for the timing of type-1 RPDO4. It sends
  only Shutdown (0006) on a released drive, with separate one-shot SYNC
  commands. Normal controlword sends remain asynchronous.
- Added a reviewed signed target-position read and an isolated CL86-C RPDO2
  experiment. An explicit trial record separates the type-1 target map from
  asynchronous controlword settings. No synchronized start is enabled.
- Added a standalone ESP-IDF example that reads one drive mode with the exported
  core and bus packages. The isolated package check compiles the enabled path.
- Added S2 bench commands `persistence-read1` and `persistence-read2` for one
  reviewed upload of `2300:00` per node per boot. They issue no save or restore.

#### Package, build and verification

- Native C++11 package with a relocatable CMake install, version file, optional ESP-IDF
  component registration and an allowlisted source export (`scripts/export_package.py`).
  `Version.h` is generated from `library.json`.
- `<MotorControlCAN/MotorControlCAN.h>` includes every installed core header, including
  the operation, CANopen and discovery headers. Profile headers are included separately.
- Optional bus source package (`scripts/export_package.py --component bus`), version
  matched to the core, with `CanopenNode`, `CanBusOwner` and `Twai` components for native
  CMake, ESP-IDF and PlatformIO consumers. PlatformIO checks the bus version against the
  core header the compiler uses.
- Configurable adapter capacity in `adapters/canopennode/Capacity.h`:
  `MOTORCONTROLCAN_SDO_CHANNELS` (default 2), `MOTORCONTROLCAN_OWNER_REQUESTS`
  (max(6, channels + 4)), `MOTORCONTROLCAN_OWNER_PRODUCERS` (max(4, channels + 2)),
  `MOTORCONTROLCAN_PDO_ROUTES` (8) and `MOTORCONTROLCAN_DISCOVERY_TARGETS`
  (min(channels, 2)), set through CMake cache variables, `Kconfig.capacity` or PlatformIO
  `build_flags`. `CapacityLinkTag` makes a mixed build fail to link on GCC and Clang,
  including ESP32-S2, ESP32-S3 and Linux ELF builds.
- `scripts/verify.py --mode quick|full` runs the native tests, exported and installed
  consumers, generated-file checks and strict Doxygen 1.13.2. It builds with one job per
  usable CPU; `--jobs N` overrides it.
- The README consumer is self-contained and checked against the exported, relocated
  install. Relative CMake `-D` path arguments are quoted so the commands work in
  PowerShell.

#### Common axis interface and units

- Added a portable per-axis interface for enable, release, mode selection, absolute,
  relative and angle moves, finite velocity, homing, stops and typed reads. Applications
  can inspect native operation evidence through the selected profile. The Lichuan session
  lives in the optional owner target.
- `AxisSession::getFeedback` returns exact motor turns from the feedback zero and motor
  turns per second. Lichuan applications supply separate position and rate calibration.
- Exact rational units, independent command, feedback, gear and lead scales, every integer
  rounding policy and checked quantization (`Units.h`, `Axis.h`).
- `AccelerationRequest`, `PreparedRampTime` and `prepareRampTime` convert an acceleration
  into the ramp time between rest and a prepared speed in exact arithmetic, and refuse
  rather than clamp.
- `NativeRateBasis` and the frozen `PreparedVelocityTarget::rateBasis` and `rateTime`
  make rates quantize once, in the destination unit.
- A fresh native-known witness outside the soft limits may recover toward the range when
  both endpoints land inside (DEC-6). This deliberately differs from MotorControl-RS.

#### Drive state: enable, release and mode

- Added a separately reviewed `DriverGroup::HALT_OPTION` upload. Rebuild consumers
  for the new `DriverObservation::haltOptionRaw` signed field. The ordinary
  console refuses `driver read halt-option` under Q20.
- `ActionKind::SELECT_MODE`, `prepareModeSelect` and `AxisSession::requestModeSelect`
  write `6060` = 1, 3 or 6 and settle on `6061`, from the released standstill only.
- `EnableGate::MEASURED` opens the regular mode 1 enable from the reviewed record (177
  successful enables on two specimens, one firmware). `EnableStart::POWER_UP` and
  `EnableStart::RELEASED` name the admitted starts. With `latestControl`, an already
  enabled drive is answered at preparation with `alreadyEnabled` and nothing sent.
- `ActionKind::RELEASE`, `prepareRelease` and `classifyRelease` release the drive by the
  measured table: `8437`/`0001` in mode 1 sends `0x0006`; `8033`/`0001` in mode 3 with
  `2500=1` sends `0x0000`; `8010`/`0001` in mode 3 sends `0x0080`; a released drive sends
  nothing. `ReleaseExperiment`, off by default, admits `0x0000` or `0x0006` from an
  unmeasured report. A report with `6041` bit 3 or bit 7 is refused as an alarm.
- Identity policy: a product field (`1000`, `1018:01`, `1018:02`, `2000`) that differs
  from the reference refuses with `UNSUPPORTED` before any TX; a firmware field (`1009`,
  `100A`, `1018:03`, `2001`) only sets `firmwareUnqualified`. `checkIdentity`,
  `IdentityCheck`, `IdentityReference`, `documentedIdentity()` and `measuredIdentity()`
  expose the comparison; a documented-only match is `UNCONFIRMED`.
- Enable-fault guards for the CL86-C: moves and finite velocity check the measured
  subdivision against a 2.5 MHz project pulse-rate margin; a failed enable whose word 7
  was acknowledged and word 15 stayed unsent retains release evidence; applications get a
  typed advisory for unexpected speed at word 7 or an associated over-limit `FF05`.

#### Stops

- `prepareStop`, `nextAction` and `advanceAction` accept the DEC-8 mode 1 predecessors
  and the mode 3 `000F` running row. `BestEffortStop` sends only `000B` and reports
  `STOP_SENT_UNCONFIRMED`; a transmitted frame is not a stopped drive.
- `AxisSession::acknowledgeStandstill` clears the move, velocity and homing stop fences
  on one fresh read, or on two complete SDO reads that admit `2100` running still latched
  (as both specimens report after a moving quick stop: `2100=0015`, `6041=C050`). It sends
  nothing. Observed on 2026-12-08: the bench `Tk` route cleared node 1's velocity fence
  after a `DEADLINE` quick stop with SDO uploads only, and the next run needed no MCU reset.
- With `StopPolicy::attendedExperiment`, `validateHaltedVelocityReport` (after an MCU
  restart) and `validateHaltedVelocityQuickStop` (after a velocity run's own HALT) allow
  one unqualified `000B` from a drive halted at `9437`/`0001`. It clears no fence.
- Per-axis stops, and an example group stop (`GroupStop`), keep an independent result for
  every axis.
- Wired stop input: `prepareStopInput`, `getStopInputs` and `getStopInputLevels`
  (`StopInput.h`) assign one DI to stop (function 5) or emergency stop (function 6) with
  its polarity through the ordinary volatile DI write, and read the assignment and the
  `2101` level. `Capabilities::stopInput` and `Capability::STOP_INPUT` report support.
  The drive's reaction to either function is unmeasured.

#### Fault clear and device counter

- `AlarmCodeLink` stays `UNRESOLVED`: the library does not claim which fault a cleared
  code belonged to. `ActionContext::valueOneMayRemain` reports a clear that may have left
  value 1 written.
- `prepareSetDevicePosition` zeroes the device counter only, keeps a `CounterBaseline`
  and withdraws host origins, references and prepared targets first.
- `AxisSession::requestClearAlarm` and `requestCounterZero`; `clearBlocked()` and
  `faultBlocked()` refuse later requests, except a stop, after an uncertain clear or a
  fault withdrawal.
- `AxisSession::acknowledgeFaultCleared` lifts `faultBlocked()` on the application's explicit
  decision, without a new session object or an MCU restart. Before it, every routed drive
  fault (for example an EMCY during a velocity run, bench runs 171 to 209 on 2026-12-10)
  needed an MCU restart. It needs two complete SDO reads taken after the session's
  latest write and after the routed fault. Both must report the drive released at rest, as
  for the two-read `acknowledgeStandstill`, and `1001` 0, `603F` 0, the `2100` alarm bit
  clear and `6041` bits 3 and 7 clear. It sends nothing and clears no fault. It is refused
  while an operation is active and while `clearBlocked()` stands. The possible-motion fences
  keep their own acknowledgment. The reads cannot show a drive-internal state that they do
  not report, such as backlog S21's enable fault after `FF05`; the application takes that
  responsibility. Host-tested; not yet run on the bench.

#### Position moves and homing

- `prepareMoveAbsolute`, `prepareMoveRelative` and `prepareMoveAngle`, with `nextMove`,
  `advanceMove` and `AxisSession::requestMove`, `requestMoveRelative` and
  `requestMoveAngle`. Each move needs supplied acceptance and completion evidence; a
  relative move needs a fresh idle witness of its `RelativeBase`.
- `validateMoveAdmission` rechecks admission without changing state and refuses at
  `now >= deadline`. `AxisSession::preflight` takes the application's `driveFault` fact;
  call it from `Transport::beforeTransmit`.
- `retireMotionParameters` retires retained motion-parameter contexts before a new
  download may transmit.
- Conditional homing: `prepareHome`, `nextHome`, `advanceHome` and `getHomeReference`,
  with explicit mode 6 enable and interrupt. Homing gates stay closed by default; no
  physical homing is qualified.
- Optional move and home observation deadlines, move deadline estimates, immutable
  replacement deadlines and per-kind evidence ages. Qualified TPDO fields can supply
  decisions with their acquisition window; incomplete evidence falls back to SDO.

#### Finite velocity

- Conditional finite velocity lifecycle with exact signed rpm preparation, a duration
  fixed at preparation, bounded polling and its own stop through `AxisSession`.
  `VelocityGate` is `CLOSED` by default, `ATTENDED_EXPERIMENT` (60 rpm, 20 s) or
  `MEASURED`.
- `VelocityOptions::enableWindowUs` and `enableSpacingUs` bound the wait for the enable
  report after word 15. `stopPollIntervalUs` sets the poll interval of the run's own stop
  at or after `stopDueUs`, and `velocityStopIntervalUs(run)` reports it. Observed: at
  30 rpm the run's quick stop confirmed on two checks before the deadline at 1700 ms and
  4500 ms; at 2000 rpm and 4500 ms the first check still read the drive turning and the
  run ended `DEADLINE`, so a stop from speed needs a shorter interval.
- `VelocityEvidence::rangeProbe` (up to 6000 rpm, ramps of at least 200 ms) and
  `reverseProbe` (negative rates as two's complement `60FF`, 2 rpm sign margin) under the
  attended experiment. A probe run qualifies nothing.
- Every run requests its stop when `606C` exceeds the command by more than a fifth plus
  10 rpm.
- After a final enable that may have reached the drive with no confirmation,
  `velocityNeedsStop()` reports the outstanding stop; `validateVelocityStop`,
  `prepareVelocityStop` and `advanceVelocityStop` send it.
- `prepareAccelerationRamp` converts an acceleration into Lichuan ramp times only inside
  the ramp law measured on both specimens (`docs/bench/20261127-p60-ramp-analysis`):
  moves at 2..300 rpm with `6083` 100..1000 ms, velocity at 6..3000 rpm with
  200..2000 ms. Shorter native times stay available in milliseconds. Changes of a run
  whose ramps came from an acceleration are refused (`RAMP_CHANGE`).
- `prepareSubdivisionSettings` writes `2201` alone in 400..51200.

#### Changes during motion

- Explicit, evidence-gated positive velocity changes keep the preparation-time duration
  and the run's own stop.
- Absolute set-point replacement with speed and ramp changes, retaining the original and
  replacement results; one replacement may be outstanding. Relative, reversed, zero and
  sign-changing replacements are refused.
- A run admitted under a bound measured record refuses replacements and velocity changes.

#### Reads and settings

- Lichuan C: `CommunicationGroup::RPDO_COB_ID` and `TPDO_COB_ID` (with `ReadKind`) read one
  `1400..1403:01` or `1800..1803:01` COB-ID word alone, through the same reviewed object row
  and one-use upload review (Q20) as the full communication records. Only
  `CommunicationObservation::communication.cobIdRaw` is published; the other fields stay
  zero. Host-tested.
- Typed Lichuan reads for identity, state, communication, driver, digital I/O, PDO
  configuration, homing, persistence (`2300`) and control/tuning groups, through
  `prepare...Read`, `next...` and `advance...` with checked getters.
  `interpretStatusword`, `StatusIndications` and the reviewed `2100` monitor masks
  decode state without a read context.
- `ReadOptions::countWidths` (`MEASURED_U16` for `607D:00` and `60FE:00`) and
  `identityWidths` (`MEASURED_U8` for `1009` and `100A`) accept the widths the specimens
  return. `ReadEffect::ACCEPTED_UNQUALIFIED` marks DEC-1 accepted reads.
- Typed settings: driver settings (`prepareDriverSettings`), soft limits
  (`prepareSoftLimitSettings`, `2202`), DI function and polarity, the loop selector
  (`2500`), subdivision (`2201`) and position speed and ramps. Each requires a reservation, a fresh clean state read and
  readback, and refuses on a running, alarmed or undocumented `2100` report. The `2500`
  write may act on an energized drive.
- The remaining tuning writes, DO functions and polarity, `2200`, `607D` and `6060`
  writes stay gated, with the closing observation stated in the guides.
- Lichuan object headers are generated from one reviewed ledger: compact `Objects.h`,
  optional descriptive strings in `Catalogue.h`, and reviewed passive layouts with
  unverified EDS templates in `Pdo.h`.

#### Persistence, node setting, bitrate and command RPDO

- `prepareSave` and `prepareFactoryRestore` write `2300` once; an acknowledgement is not
  persistence. `PersistenceReview::guards` makes the fixture, firmware, procedure and
  authorization reviews optional settable guards (off by default) and keeps the backup
  guard on for a factory restore. `validatePersistenceReview` checks them.
- Example backup record (`ConfigurationRestore.h`): `recordBackupGroup`, `compareBackup`
  and `prepareBackupReapply`. A factory restore is refused unless `2100` reports released.
- Node setting (`prepareNodeSetting` and related calls): one explicit `2203` write for
  node 1..127 with a baseline read, readback, bounded confirmation slots and a restore of
  the recorded baseline. An acknowledgement is not activation.
- Bitrate procedure: `TwaiAdapter::selectRecoveryBitrate` and console
  `bitrate reopen 125000|250000|500000|1000000` restart the controller at a new bitrate
  as a new transport epoch. 50 kbit/s has no DIP setting and is refused. The S2 bench
  console accepts the line too (2026-12-11); its `o` line and discovery scan then use the
  running bitrate. Observed on the S2 with both drives, 2026-12-11 (B13): 1 Mbit/s to
  500 kbit/s and back, with identity reads and discovery at 500 kbit/s.
- Command RPDO: `prepareRpdoConfiguration` maps exactly `6040:00` to RPDO 1..4
  (transmission types 254 and 255, CiA 301 identifier ranges only) with readback;
  `prepareRpdoControlword` and `CanBusOwner::admitRpdo` send one `0006` or `000B` frame.
  `0006` by its generic CiA 402 meaning disables and is not a stop; the drive's reaction
  is unmeasured.
- Heartbeat commissioning `1017` raw 0 to 1000 with readback and epoch migration
  (`SdoClient::configurationEligible`). Fixed TPDO1 configuration with the event timer
  `1800:05` raw 0 or 100 (`Tpdo1ConfigurationRequest`).
- Application capture and re-application of recorded `6081`, `6083` and `6084`.

#### Measured records

- Added `checkForwardVelocityTrial` for the CL86-C forward trial and
  applied it to bound velocity records for the bench product in `ProbeMotion`.
  It rejects a different start, firmware, loop, scale, request, stop or
  observation schedule. The evidence age limit must cover all seven
  stop feedback fields before admission. The distributed record still refuses motion.
  `checkRecordVelocity` also rejects an added pulse-limit experiment flag.
- `profiles/lichuan_c/Records.h`: `MeasuredRecord` for enable, position completion and
  velocity, in a one-line `v=1` text form with a CRC-32 (`encodeRecord`, `decodeRecord`,
  `validateRecord`). `checkRecordMove`, `checkRecordVelocity` and `checkRecordEnable`
  check a request; `makeMoveEvidence`, `makeVelocityEvidence` and `makeEnableEvidence`
  build the evidence a record opens.
- Records attach through `ProbeMotion` and the console (`record load|show|use|drop|save|restore`),
  with `RecordStore`, `FileRecordStore` and `EspRecordStore` storage hooks.
- Three reviewed records in `docs/records`: mode 1 enable, relative moves and forward
  velocity. The velocity record's `2201=1000` is INFERRED, so it opens nothing
  (`RecordCheckError::BASIS`). No absolute position or homing record exists.

#### CANopen services and the CAN owner

- Pure CANopen SDO request and reply envelopes, expedited and segmented transfers up to
  32 bytes, abort codes, NMT requests, heartbeat, boot-up and EMCY codecs, and checked PDO
  layouts. Classical CAN framing keeps 11/29-bit identifiers and data/RTR; BRS and ESI
  are rejected.
- Bounded CANopenNode SDO lifecycle with unique channel slots, reconciliation of late
  replies, explicit drain markers and NMT versus SDO service eligibility.
- `CanBusOwner`: one owner per interface with copied admission, per-axis reservations,
  urgent work per channel, best-effort stops, cancellation, recovery, passive health,
  statistics and bounded diagnostics.
- A checked SDO reply received with time bounds qualifies service evidence under the same
  rules as an exact capture.
- Binding-specific SDO response timeouts with finite queue, pending-transmit and reply
  cutoffs; the console `timing` route shows the binding policy.
- Discovery: `Discovery.h` inventory and capability queries for the implemented profile,
  a checked minimal probe, explicit host selection and the example `DiscoveryScan` for
  bounded passive and active scans.
- Protocol domains: fixed identifier plans and one-shot raw work on the owner's
  interface. Shared plans check CANopen claims; an exclusive plan reserves the whole
  standard identifier space and blocks CANopen configuration and TX. On 2026-12-05 both
  specimens ignored the five reviewed non-CANopen test frames; that is one observation,
  not a qualification.
- `TwaiAdapter::startedEpoch()` reports the transport epoch the controller runs at.

#### Communication self-repair and health

- After a response timeout the owner stages one client abort `0x05040000`. The terminal
  stays `TIMEOUT` and the route unresolved.
- `SdoReusePolicy` per binding: `ACCEPTED_RISK_WITH_MARKER` (default; the owner reads
  `1000:00`, then `1018:01` to `1018:03`, as a marker), `ACCEPTED_RISK_WITHOUT_MARKER` or
  `NONE`. Its premises are accepted, not established (Q18). `reuseStopped`,
  `reacceptReuse` and `acceptedCorrelation` report and control it.
- Each owner terminal carries one evidence class: `ANSWERED`, `ANSWERED_WITH_ERROR`,
  `NO_ANSWER` or `LOCAL_END`. Saturating counters, per-node presence observations and
  `TwaiAdapter::readErrorCounters` are bus evidence only.
- TX lifetime (`DEFAULT_TX_LIFETIME_US`, 100 ms): an unreported frame is counted and the
  interface enters NO_LISTENER, which refuses ordinary admission while stops and markers
  stay admissible.
- `recover()` is the single restart entry point for bus-off, receive overflow and TX
  expiry. Nothing retries, replays or restarts by itself.
- `RetryClass` (N, R, W, M) on every prepared operation, for the application's retry
  policy.

#### SYNC and PDO

- Finite host SYNC schedule with a fixed origin, its own owner capacity and the
  conditional TPDO1 transmission type 1 or 255. A slot ends the schedule with
  `MISSED_DEADLINE` when the owner has not finished it before its cutoff; the owner
  stamps each SYNC terminal with its processing time, and the next slot's window is
  never extended (backlog S33).
- Passive PDO observation with qualified delivery time; a confirmed map and a new host
  epoch do not qualify delayed samples on a reused route.

#### TWAI adapter and firmware

- ESP32-S2 and ESP32-S3 TWAI adapter for ESP-IDF 5.5.5 (`TwaiSubmit` results, hardware
  retransmission with `fail_retry_cnt=-1`, a received DLC of 9..15 read as eight bytes).
  `IdfTwaiDriver::setOwnerWake` wakes the owner task on TX done and RX.
- The shared ESP-IDF images run at 240 MHz; the S2 bench image uses a 16 KB instruction
  cache. The firmware task stack is 16384 bytes.
- Thin Arduino and ESP-IDF entry points share one application; Arduino 3.3.11 /
  ESP-IDF 5.5.5 (pioarduino 55.03.311). Arduino for the S2 is blocked by the pinned
  package.

#### Application examples

- One-axis common API example (`examples/minimal_axis`), a dedicated CAN task, static
  command and result storage, independent stop and recovery admission, queue health and
  task watchdog reporting, and caller-owned headless job tables.
- Board GPIO, SP706 watchdog supervision, mapped limits, brake, permit and supply
  sequencing and explicit volatile drive DI assignment. `StopLine` boots in STOP and
  latches STOP on a missed or unhealthy service.
- Versioned, checksummed two-slot axis table in ESP NVS or Preferences, read-only startup
  checks, reboot invalidation with operator acknowledgement and a bounded event history.
- Runtime node table with persisted per-node roles and expected identities, and passive
  heartbeat, EMCY and qualified TPDO monitoring of monitor-only nodes.
- Reference repair policy: per-node presence, managed read and setting attempts, checked
  standstill reconciliation, opt-in fault clearing and rate-limited controller recovery.

#### Console

- One shared bounded console for Arduino, ESP-IDF and native builds, with typed device,
  network, motion, record, persistence, commissioning, SYNC, repair, `config`, `startup`
  and `log` routes. `--console-fake FILE` runs it natively.
- Terminals end with `message`, the library `Status` text or `null`.
- Console lines hold 831 bytes (`CONSOLE_LINE_CAPACITY` 832).
- Speeds and ramps can be given in user units (`speed VALUE RATE FRAME`, acceleration
  forms) and send the same frames as the rpm and millisecond forms.
- An `enable` terminal carries the raw `6064` it observed, in counts and without
  interpretation: `enable_start_position`, `enable_word7_position` and
  `enable_last_position`, each omitted when that observation was never accepted (backlog
  S57). On a released start the shaft can move at word 7 before a new target.
  The terminal records the accepted position and can omit transient changes.
  Host-tested (`motion_console_test`).

#### Python tools and the S2 bench

- Python 3.10+ client and campaigns: `bench_probe.py`, `bench_scenarios.py`,
  `bench_motion.py`, `bench_repeat.py` and `bench_session.py`. Plan and self-test modes
  need no serial package; live use needs pyserial 3.5.
- S2 bench tools: `s2_bench.py`, `s2_flash.py`, `s2_soak.py`, `s2_pdo.py`,
  `s2_evidence.py`, `s2_smoke.py`, `s2_bench_console.py`, `s2_uart_compare.py`,
  `s2_console_account.py` and `sync_watch.py`. The bench route protocol is 21.
- `s2_bench.py --command acknowledge-standstill --acknowledge-fault` sends the `k` line's
  optional last field (`Tk<node>,<trial>,1,1`; still protocol 21; older images refuse the
  line at parse, before anything is sent). The route then also requires fault-free reads
  and calls `acknowledgeFaultCleared` on the same pair. `TRIAL_STANDSTILL` adds `fault=`,
  and its fence byte shows `faultBlocked()` as bit 3 (`08`).
- `s2_bench.py --command position-change --change-case 9|10`: two new `Tp` cases for gate
  Q22 case 2 (does a new set-point apply a changed ramp to the running move). They follow
  case 5 with `6083` (9) or `6084` (10) in place of `6081`: `000F` and its cycle, the ramp
  time from `--change-value` (1..2000 ms), the move's own `607A` again, then `003F`; HALT or
  quick stop as for case 5. Same line fields and protocol 21; older images refuse the case
  at parse, before anything is sent. Like cases 2 and 3, nothing writes the original ramp
  back. Cases 1 to 8 are unchanged. Host-tested; ran on image W (2026-12-15, runs 714 and
  717): node 2 acknowledged both new set-points and kept the running ramp; the new value
  stayed in the object (719).
- Bounded diagnostics: a compact RX watch, a finite 10 ms SYNC runner with loss
  accounting, an explicit NMT Stop/Pre-operational experiment and `s2_bench.py --command
  mixed-frames`. `sync_watch.py` counts damaged compact lines, and `PDOW_SUM`/`PDOW_ID`
  summary lines with broken syntax or a repeated sequence, as capture gaps and runs to its
  planned end; a damaged `PDOW_BEGIN`/`PDOW_END` or an unknown record kind still ends the
  capture.
- `s2_bench.py --command disarm` sends the S2 bench's `u` byte (images from 2026-12-10;
  PONG unchanged, older images answer `UNKNOWN`). For every armed node that holds nothing
  it gives the axis's motion, arming and record blocks (about 12 KB per node) back to the
  heap and detaches it from the console and the runtime lane, so that later `T` routes find
  a `RouteWork` block again in the same MCU boot. It sends nothing. An axis that holds work
  keeps its blocks, and the `DISARM kept` or `DISARM refused` line names the reason. The
  route session, its fences and the enable hold stay with the bench route. Once no axis is
  left and the console holds nothing, `u` also gives the console's own three blocks (about
  35 KB) back and the line reports `console=closed`. Otherwise `console=kept:REASON` names
  what kept it: an axis, a commissioning helper, a kept node-setting baseline, persistence
  attempts, the startup recipe, a held operation, SYNC, a group stop, CAN runtime work, or
  pending input or output. The exit status still follows the axes. The next `o` or `@`
  places a new console; its operation IDs start again at 1, and node supervision pauses
  until then. Image M (`d1877159`) read 21,428 bytes free with a largest block of 8,192
  after `u`, below `RouteWork`'s 9,416, which the close is meant to fix. Host-tested; not
  yet run on the bench.

#### Checked startup

- Checked startup can be left without an MCU reset: `startup end` (backlog S70). It is
  refused with a named reason (`startup_busy`, `owner_busy`, `sync_active`, `runtime_busy`,
  `operation_retained`, `controller_inhibited`, `release_unproven`, `startup_refused`)
  unless every controlled lane has released evidence from the last 10 s and nothing is
  pending; `startup start continue` rechecks. It sends nothing, enables nothing, clears no
  fault, uncertainty or report, gives each lane its earlier evidence-age cap back and logs a
  `STARTUP` event with detail 2. On the S2 the startup-placed axes that no arming named are
  given back (`CONSOLE startup ended; node=N detached, nothing sent`) and the raw letters and
  `T` routes are admitted again. Observed on S2 image T (2026-12-14): refused `release_unproven`
  after `mode` commands; after `startup start continue` it ended checked startup, and `M`,
  `u`, read-only `T` routes on both nodes and a `TX1` arming then ran without a reset. The S2
  console stays open after the end (`console=kept:startup`, backlog S71, fixed in the next entry).
- S2 bench: after `startup end`, `u` gives the placed startup recipe back and closes the
  console (backlog S71). Before, the recipe was never freed and `u` answered
  `console=kept:startup` until the next MCU boot (image T: 20,108 bytes free, largest 7,680,
  against 61,156/47,104 after a plain close). `ProbeConsole::setStartupPlacement` takes an
  optional release callback; `startupKeeps` and `releaseStartup` keep a recipe that is engaged
  or running (`startup`) or holds a `config set`/`config defaults` edit that neither
  `config save` nor `config load` has settled (new close reason `config`). The reports and
  `startup age` settings go with the recipe; the next `startup` or `config` line places a new
  one, which reads the stored table again. Sends nothing. Host-tested
  (`testStartupEndLetsConsoleClose`). Observed on S2 image U (2026-12-15): after `startup end`,
  `u` answered `console=closed` and the heap returned to 61,148 bytes free, largest block
  47,104; a `config set` gave `console=kept:config` until `config load`.
- Checked startup: every flash-write refusal names its cause (backlog S31). `config save`,
  `log save`, `log reset-test` and `record save` share `startup end`'s gate and answer its
  reason (`startup_not_engaged`, `startup_busy`, `owner_busy`, `sync_active`,
  `controller_inhibited`) instead of `refused`, `log_save_refused_or_failed` or
  `flash_write_requires_released_axes_and_no_sync`. `release_unproven` is split by
  `StartupChecks::releaseCheck`: `controller_not_ready`, `release_unchecked`,
  `release_unresolved`, `release_route_changed`, `release_unproven` (no positive released
  observation) and `release_stale` (released evidence only older than the 10 s budget). A
  `release_*` reply names its lane (`"axis"`), and `release_stale` adds `age_ms` and
  `budget_ms`. A failed `log save` answers `log_store_unavailable` or `log_save_failed`. The
  record save now also refuses while the SYNC producer runs. Before, saves refused about
  20 s after a startup (prompt 70 bench runs) gave no reason that told an old witness from
  a missing one. Sends nothing new. Host-tested (`startup_checks_test`,
  `prompt70_console_test`). Seen on image W (2026-12-15, runs 709 to 712): `config save`,
  `log save` and `startup end` answered `release_stale` with `age_ms` and `budget_ms`
  10000, and passed after a fresh released read.
- Checked startup: `startup show AXIS wait` names what a lane waits for (`none`, `passive`,
  `advance`, `read_context`, `discovery`, `queued`, `step`, `marker`, `probe`, `read`) and
  for how long (`wait_ms`), with `passive_ms`, the window that `heard` covers
  (`StartupChecks::wait`, `passiveUs`; backlog S63). Before, a reboot recheck behind a
  retained `read` result waited without a word until `release ID`, and `heard=false` with
  a 1000 ms producer heartbeat (longer than the 500 ms window) looked like a fault. The
  record is separate because the `startup show` record has no room left. No new policy:
  the window and the waits are unchanged. Host-tested (`startup_checks_test`,
  `prompt70_console_test`, `testStartupWaitNamesRetainedRead`). On image W (2026-12-15,
  run 709) the record read `passive` and then `none`. On image X (run 735) a retained read
  of node 1 held node 2's reboot recheck as `read_context` (`wait_ms` 871 to 8649) until
  `release`.

### Changed

#### Firmware and S2 bench

- The example firmware can hand off a new RPDO in the same service pass.
  It checks the time again to avoid dispatching after the cutoff.
- The S2 runner accepts plain-language confirmation or `--attended` for
  commands in an attended sequence. No trial code is required from the
  operator. Missing shaft and wiring observations remain unrecorded.
- The ESP-IDF S3 probe now uses size optimization, as the S2 probe does.
  This keeps the console within the default 1 MiB application partition.

#### Migration from earlier development snapshots

**Core and Lichuan profile**

- `prepareEnable`, `validateEnable`, `prepareModeSelect` and `prepareRelease`, and the
  matching `AxisSession` requests and `ProbeMotion::setEnablePrerequisites`, take a
  `const IdentityObservation&` after the state read. Read identity in the same boot
  (`prepareIdentity`, `getIdentity`; `IdentityWidths::MEASURED_U8` on the CL86-C
  specimens) and pass it. `checkRecordEnable` also takes the current observation.
- After a released start, an enable's deadline must also cover
  `ActionOptions::wordSevenSettleUs` (default `ENABLE_WORD_SEVEN_SETTLE_US`, 1 s), or
  preparation returns `INVALID_CONFIG` with `ActionError::ARGUMENT`. `ActionOptions`,
  `ActionContext` and `AxisSession` grow by one `uint64_t`. Zero restores the earlier rule.
- `prepareClearAlarm` and `AxisSession::requestClearAlarm` default to
  `AlarmClearMethod::CONTROLWORD_BIT7` (`6040` `0x0080`, then `0x0000`). Pass
  `OBJECT_2301` for the earlier `2301` 1-then-0 method.
- `prepareVelocity` refuses a QUICK_STOP run with `VelocityError::TIME` unless the time
  from `stopDueUs` to the deadline exceeds the stop interval plus 15 service budgets.
- `LICHUAN_C::prepareAccelerationRamp` writes a `PreparedAccelerationRamp` (`time`,
  `source`). `RAMP_LAW_MAXIMUM_MS` is removed; use `MOVE_RAMP_LAW_MAXIMUM_MS` (1000 ms)
  or `VELOCITY_RAMP_LAW_MAXIMUM_MS` (2000 ms). `RampUse` moved to `Settings.h`.
- `prepareRpdoControlword` takes the actual current node epoch.
- `DriverObservation::softLimitEntries` and `IoObservation::outputEntries` are
  `uint16_t`, with `softLimitEntriesWidth` and `outputEntriesWidth` giving the reply size.
- `prepareDriverSettings`, `prepareSoftLimitSettings`, `prepareIoSettings` and
  `prepareControlSettings` take the actual current `ReadTarget` after the reservation.
  `prepareIoSettings` and `prepareControlSettings` also take a `const ReadContext& state`
  after `prior`. `prepareDriverSettings` refuses a failed or uncertain state read, and
  `CLOSED_LOOP` is refused while the prior `2501` reads zero.
- `LICHUAN_C::SettingsReservation` is renamed `AxisReservation`, with no alias.
- `NativeRateBasis`: the default `COMMAND_INCREMENTS` keeps the old behavior, so a
  Lichuan rpm caller must set `MOTOR_TURNS` with `MINUTE`. Wrapped angle requests follow
  `supportedRelativeBases`, whose default 0 rejects them.
- An SDO timeout before the overall deadline ends reads, settings, PDO configuration,
  actions and best-effort stops with `SERVICE_TIMEOUT`; `DEADLINE` now means only the
  overall cutoff. `CORRELATION_LOST` withdraws earlier completed state blocks.
- `nextAction` and `nextMove` start no new observation read once one exchange's queue and
  response budgets no longer fit before the deadline.
- `noteMoveTransmission` takes the current `AxisConfig` and witness, and a witness must be
  observed at or after the predecessor `000F` completed. `AxisSession::recheckMove` is
  removed; `validateMoveAdmission` is the nonmutating recheck.
- `prepareSetDevicePosition` needs a fresh FEEDBACK block with `606C` raw zero.
- `ActionContext::originalState` is replaced by `AlarmIncident incident`;
  `errorObservation` and `feedbackObservation` merge into `extraObservation`;
  `commandEvidence` and `commandEvidencePresent` are removed (read `commandHistory`).
  `maximumAgeUs` must cover the field count times queue plus response budgets.
  Stop, alarm-clear and counter-zero options with `identityWidths` other than
  `DECLARED_U16` are refused at admission.
- `NodeSnapshot::sdo` and `serviceQualification` can carry `receiveBoundsKnown`; read
  them through `observationTimeBounds`. `ServiceEligibility::nonChangingProbe` is renamed
  `probeUpload`.
- A consumer that lists core sources by hand must compare its list with `src/`. Private
  sources were added during this release, for example `DriverReads.cpp`, `Tuning.cpp`,
  `NodeSetting.cpp` and `StopInput.cpp` under `src/profiles/lichuan_c/`. The package's
  own build files already include them.
- `CANOPEN::SyncCompletion` gains `completedTimeKnown` and `completedUs`. With the time
  known, `advanceSync` judges the slot cutoff at `completedUs` (which must lie between the
  slot's due time and the call's `nowUs`) instead of at `nowUs`, so a confirmed slot the
  owner finished in its window is no longer `MISSED_DEADLINE` when the application reads
  it late. A completion built without the time keeps the earlier rule.

**Bus package and owner**

- The owner moved from `examples/common` to `adapters/owner`: namespace
  `MotorControlCANOwner`, target `MotorControlCAN::CanBusOwner`.
- `CanBusOwner::URGENT_REQUESTS` holds one slot per channel and `TOTAL_REQUESTS` grows
  with it. `SdoOutcome::UNCONFIRMED_SENT` is new.
- `TwaiDriver::submit` returns `TwaiSubmit`. `TwaiAdapter::service` is replaced by
  `pollEvents` before and `promote` after `owner.service`.
- After a response timeout the owner sends one cleanup abort, and by default it reopens
  a timed-out route with its own marker read (`SdoReusePolicy::ACCEPTED_RISK_WITH_MARKER`).
  Code that counts frames after a timeout sees both.
- Capacity macros are set once per application build; units built with different values
  fail to link.

**Examples, console and tools**

- A configured shared image boots `INACTIVE` and never starts the controller by itself.
  `FirmwareBootStatus` moved to `FirmwareProbe.h` and was renumbered (`RUNNING` is 9).
- `StopLine` replaces `WiredStopOutput`.
- `config set` accepts only the snake_case names `config show` prints.
- `AxisSettings::expectMode`, `expectRamps`, `expectInputs` and `expectHeartbeat` are
  `ExpectPolicy` values, not booleans, and `expectRpdo`/`expectTpdo` hold the map policies
  beside the unchanged masks; `true` becomes `ExpectPolicy::EXACT`. The console's policy
  fields take `off`, `report`, `exact` or `range`, and the map masks moved to
  `expect_rpdo_maps`/`expect_tpdo_maps`. `StartupChecks::compare` and the report's
  `StartupMismatch` carry the policy; `CONFIG_MISMATCH` follows `blockingCount`, not
  `mismatchCount`. Stored schema 1 and 2 tables load unchanged in meaning.
- The S2 UART0 default and every host tool's `--baud` default are 2,000,000 baud. Images
  built at 3,000,000 need `--baud 3000000`; older images at 115200 need `--baud 115200`.
- `node-setting set ... dip=RECORD:STATE` replaces `dip-off=RECORD`.
- `ProbeMotion::cancelNormal` refuses a running velocity run; use `stop normal|fast`.

#### Drive checks and motion

- The enable observation ignores `6041` bit 10 (`STATUS_EN86_ZERO_SPEED`), which word 6
  clears on the specimens.
- QUICK_STOP completes as `OBSERVED` on the measured release (mode 1, `2100` released,
  not running and no alarm, `6041` low bits `000`), or on two consecutive cycles with `606C` zero and `6064` unchanged when
  `2100` still reports running. A mode 3 quick stop settles on the released standstill.
  The standstill rule previously completed on one zero cycle; both cycles must now read
  zero.
- A checked stop that succeeds with completion OBSERVED clears the move fence.
  `AxisSession::requestStop` uses the freshest complete report it holds, and a fresh
  running report or none takes the best-effort `000B`.
- `prepareClearAlarm` supports `AlarmClearMethod::CONTROLWORD_BIT7` (now the default) and
  `OBJECT_2301`, and admits mode 3. On two specimens of one firmware the controlword reset
  had eleven later reports of clear and release in mode 3. After uncertain
  trial 5323, eight of nine later `2301` follow-ups showed clear without
  release and one showed FF05 again. A mode 3 cycle
  completes with low bits `000`, alarm and running clear and `6041` bits 3 and 7 clear.
- Switch-ready motion: position, finite velocity and homing require fresh, same-axis DI
  and drive soft-limit evidence by default, with an explicit opt-out that is retained with
  the start. Added DI configuration snapshots, one-field volatile restoration and an
  optional host-coordinate velocity travel guard. The measured-count read option accepts
  the observed two-byte `6099:00` response.
- `prepareAccelerationRamp` documentation: a move too short to reach its speed is no longer
  called inference. Observed on S2 image V (2026-12-15, node 2, camera): two such moves ran
  as triangles at acceleration = commanded speed / ramp time, `6064` within 1.5 counts RMS
  of that law. Behavior is unchanged.

#### Supervision, SYNC and bench tools

- `NodeSupervisor::probeDue` (example) also probes a row of any presence but Disabled
  whose route is still unresolved, so a replugged node can return to Online. Host-tested
  only.
- Examples progress the SYNC schedule after the owner turn and after the last admission
  of each pass (`ProbeConsole::serviceSync`, `FirmwareProbe::dispatchAdmitted`).
  `sync latency` reports consumption delay and slot age.
- `s2_flash.py --flash` and `--reset` require released-and-still evidence of each node
  (or the owner's attended statement) and verify the boot banner. `s2_bench.py` records
  an unrequested restart as an alert.

#### Checked startup policies

- Checked startup: each configuration group the recipe reads after the identity has an
  `ExpectPolicy`: `off`, `report` (a difference is listed but never blocks), `exact` (blocks
  on any difference) or `range` (6083/6084 ramp times and the 1017 heartbeat word only;
  blocks outside inclusive bounds). Before, every enabled comparison was exact and blocked
  motion, so a test bench whose ramps and heartbeat had changed (S2, 2026-12-14: 6083/6084
  500 against the recipe's 100) could not pass checked startup. The default recipe now
  reports every group; the product identity is still compared exactly. Settings record
  schema 3 stores the policies and the ranges `accel_min_ms`, `accel_max_ms`,
  `decel_min_ms`, `decel_max_ms`, `heartbeat_min` and `heartbeat_max` in the former reserved
  tail (same record size); schema 1 and 2 records load with enabled comparisons as `exact`.
  `startup show` adds `blocking_count`; `startup mismatch` adds `policy` and `maximum`.
  Sends nothing new. Host-tested (`startup_checks_test`, `prompt70_settings_test` with a
  frozen schema 2 record, `prompt70_console_test`). Observed on S2 image V (2026-12-15): the
  stored schema 2 table loaded as `exact` and blocked both lanes; set to `report` and saved
  as schema 3, both lanes passed with the differences listed and `blocking_count` 0; a
  `range` that excluded the drive's 6083 value blocked and a wider one passed.

### Deprecated

- `EnableStart::RELEASED` replaces `RELEASED_BY_RECORDED_STOP`, which remains a
  deprecated alias with the same value.
- `PersistenceReview::routeBackRecord` is deprecated. `backupRecord` covers the
  recommissioning route. `NodeSettingReview::routeBackRecord` remains required.

### Removed

- `prepareDirectionSettings`, `DirectionSettings` and `DefaultDirection` are removed;
  `2200` stays gated and `getDriver` still reads it.
- `LICHUAN_C::ObjectDescriptor.ownerPrompt` is removed. Rebuild the library and every
  consumer together.
- `firmwareStackFreeBytes` is removed from `examples/common/EspProbeMain.h`.
- `scripts/s2_bench.py` needs `--campaign PATH` for motion routes;
  `--released-by-recorded-stop` is removed.

### Fixed

#### Position preparation

- An exact wrapped request for the current orientation could prepare a
  binary32 endpoint one increment away. `preparePosition` now rejects
  that rounding with `AxisError::AMBIGUOUS` and leaves the output unchanged.

#### Startup, drive state and bench tools

- The example application now retains the owner's reason and field number
  when read admission fails. Read terminals and `result ID` preserve both
  without assigning an earlier response to the refused field. Discovery
  distinguishes a local refusal from a changed binding. The firmware's
  `SMOKE`, `SOAK_OP`, `EVIDENCE` and `DISC_T` reports and offline parsers
  also preserve the refusal reason and step.

- After a node restart, `record drop SLOT` can discard the selected axis's
  local record when its binding, configuration and route still match.
  Stored copies and all other generation checks remain intact.

- The attended quick stop after a velocity HALT now checks the binding's
  TPDO age limit and route qualification before accepting a retained report.
  When the report expires, the owner can acquire fresh state by SDO.

- Fixed an RPDO that could remain pending after the transport retired the
  frame and its last possible report. A submitted frame without a report
  now ends with an uncertain transport error.
- Fixed a second-axis memory refusal in the S2 bench console. The owner
  formats replies on its task stack and retains unsent output separately.
- Fixed intermittent startup refusals after reading PDO configuration.
  Each map read now uses a newer operation number than earlier reviewed
  transfers on that channel.
- Fixed a startup check that could interrupt RPDO configuration after all seven
  writes reached a drive. The recheck now waits for the readbacks on that node.
  Motion stays blocked until the new configuration has been reviewed.
- `scripts/s2_evidence.py` gives an `s2_pdo.py` session directory (`session.json` naming
  `pdo-session`, no `request.json`) the verdict `unsupported` and exit status 1 instead of
  judging it as one `s2_bench.py` request; `s2_pdo.py analyze` reads those. An `END comm` or
  `END discovery` line, which prints no tail counts, no longer raises `KeyError` (backlog
  S68: seven retained sessions with a `K` record raised; 78 retained sessions change
  verdict, no `s2_bench.py` capture does).
- `scripts/s2_pdo.py run` waits for `END network` after every `n` step, named in the plan or
  not (5 s by default), and counts a watch as running from its `PDOW admitted` reply, so an
  early end sends `P0` before the watch's `PDOW_BEGIN` has printed. Prompt 66 run 294 sent
  `N2,r` into the listing (refused) and left its 60 s watch running, which refused runs 295
  and 297 (backlog S46). New `--campaign LEDGER` holds the `s2_bench.py` ledger's lock for
  the session and records the ledger's state without appending an entry; new
  `--watch-wait-s S` waits, bounded, for an earlier session's watch to end. On S2 image Z
  (run 800) an `n` step naming no end was followed by `N2,p` only after `END network`, and
  the NMT line was admitted.
- `scripts/s2_pdo.py run` reprints a held record once with `d` when its terminal cannot be
  parsed and lets the reprint decide; when no copy parses, or for an NMT result, it sends
  one `r` and still ends the plan. J1 on `fbb506ac` (prompt 66 g13) lost header bytes on the
  console and left its PDO record held, so the next `J` was refused (backlog S39).
- A measured enable now rejects state acquired before the supplied controlword
  acknowledgement. A fresh enabled report after the last acknowledged 000F
  can still answer without a new identity read or another enable word.
- An expired named stop policy can no longer acquire a new best-effort deadline
  from the board runtime.
- After a released start, word 15 waits for two equal cycles that each begin at least
  `wordSevenSettleUs` after word 7's acknowledgement. This fixed enables ending
  `OBSERVATION_SCOPE` at short intervals, where word 7 moves the `6064` report briefly.

#### Transport, console and commissioning

- The S2 restore example now rejects a backup line buffer smaller than
  128 bytes. A formatting failure can no longer mark the last field as
  printed. The existing print deadline still prevents a restore write if
  the backup has not drained.
- `host N` and `useaddr A` now address the node they name in the CAN runtime, not the
  selection they replace. On the S2 bench image R the TPDO1 preparation (`J2,1`) selected
  node 2 and then moved node 2 to the next configuration epoch, which no selection
  follows; with node 1 armed, the console's `host 0` carried the stale node 2 binding, fell
  to lane 0 and was refused "command binding or lifecycle changed before dispatch"
  (2026-12-11, backlog S66). Observed on S2 image S (2026-12-14): after the same TPDO1
  preparation and a `TX1` arming of node 1, `host 0`, `host 1`, `useaddr 1`, `useaddr 2`
  and `host 0` were all accepted.
- The S2 record checker (`scripts/s2_evidence.py`) treats terminals and requests of nodes
  outside a route record (not its node, a participant or its plan's observer) as other
  work: it warns `other_work_failed` or `other_work_unclaimed` instead of judging the
  record inconsistent. An absent node 3's supervision read inside an image R enable made
  both enables of the short soak inconsistent although the drives reached `8437`
  (backlog S67).
- A read that ends uncertain no longer fences motion on its CAN runtime lane. On the S2
  bench a console `read state` of the declared but absent node 3 ended `DEADLINE` with
  `uncertain:true`; the runtime fenced that lane, only a checked stop or standstill
  acknowledgement from the absent node could retire the fence, and `nodes remove 3`
  answered `node_busy` for the rest of the MCU boot (2026-12-11, backlog S60). The console
  now marks lines of the upload-only commands `probe`, `read`, `discover`, `monitor` and
  `capture-read` from their inventory row (`CanCommand::readOnly`); typed `READ_STATE`
  work implies it. Their uncertain terminals still report `uncertain:true` and count in
  `uncertaintyGeneration`, but only work that can write to a drive sets the fence. While
  another effect fences the lane, such a terminal still renews that fence's generation and
  time. The removal can still be refused: the unanswered request leaves the SDO route
  unresolved, and in a host reproduction `nodes remove 3` was then refused
  `node_busy_or_route_conflict` until `useaddr 3`, `reuse nomarker` and `reuse accept`
  let the owner settle the route without a marker (nothing sent). Observed on S2 image R
  (2026-12-11 short soak): the uncertain read of node 3 left no fence, the removal was
  refused `node_busy_or_route_conflict`, that sequence settled the route, and the removal
  and a 120 s SYNC watch passed.
- `u` closes the S2 bench console again while a controller cause waits only for an
  explicit `recover`. A TX expiry that no controller restart has taken stays pending for
  the next one. With the restart schedule disabled (the default) or its boot budget
  spent, nothing takes it, and its open episode kept the CAN runtime busy: `u` answered
  `console=kept:runtime` for the rest of the MCU boot although both nodes answered (S2
  image P, 2026-12-11, after a 10 s connector unplug and one link-watch restart; backlog
  S59). Now only a restart that the enabled schedule can still make holds the runtime
  (`SupervisorRecovery::restartOwed`, `CanRuntimeMotion::idle`). `repair controller` still
  shows `episode=true` until `recover` retires the cause, and nothing restarts by itself.
  Observed on S2 image S (2026-12-14): after a 15.7 s connector unplug with one link-watch
  restart and three TX expiries, `repair controller` showed `episode=true` and `u` closed
  the console.
- S2 bench, checked startup: once the startup recipe is idle and no longer holds a node,
  the firmware attaches that startup-table node's console axis itself, and again after a
  reboot recheck. Attaching sends nothing and prints `CONSOLE startup axis node=N lane=L
  attached; motion_allowed=0|1, nothing sent`. `mode` and `motor-release` then work
  without a `T` arming or an MCU reset; on image P `motor-release 2` answered
  `runtime_axis_lane_unavailable` in this mode. Enabling and motion still need the lane's
  pass or `startup ack`; moves, `velocity` and console stops still need an arming, which
  checked startup refuses. The selected node is placed first; when the heap holds one
  startup axis, a selection detaches another node's idle axis once, with its own notice.
  Observed on S2 image S (2026-12-14): the attach notice, the detach on `useaddr` and
  `motor-release 2` worked, but `mode` was refused "the owner refused a prerequisite read"
  once the last heartbeat was more than 500 ms old, because `startup start` caps the
  evidence age at 500 ms (backlog S69, fixed in the next two entries).
- TWAI adapter: `IdfTwaiDriver::submit` proves a receive boundary after each successful SDK
  handoff. Before, an S2 console reply's receive interval started at the pass's earlier
  empty check, before its own handoff, so the reply settled its request but never counted as
  service evidence (backlog S69). Replies that complete after their submission now qualify
  ordinary SDO service; the qualification rule is unchanged
  ([receive-time contract](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/adapters/twai_receive_time.md)).
  Observed on S2 image T (2026-12-14): twelve `mode` commands on the two startup axes, sent
  across the 1 s heartbeat period, all ended `OBSERVED`.
- Checked startup: the evidence-age cap is no longer the 500 ms passive window.
  `StartupChecks::begin` takes a separate quiet cap (the console passes 500 ms) for a lane
  whose producer heartbeat is off or unknown; once a lane's check reads a nonzero `1017:00`,
  its cap becomes the larger of the quiet cap and 1.5 times that producer time (CiA 301 only
  requires a consumer time longer than the producer time; 1.5 is a common choice).
  `startup age AXIS auto|MS` sets a lane's cap explicitly (RAM only), and `startup show`
  reports `age_source`, `age_cap_us` and `age_set_ms` (backlog S69). Observed on S2 image T
  (2026-12-14): `auto-heartbeat` 1,500,000 us on both lanes with `1017` 1000, `set` 2,500,000
  after `startup age 0 2500`, and back to `auto-heartbeat` after `startup age 0 auto`.
- Checked startup: a reboot recheck no longer waits out its 10 s budget on a route that no
  reuse marker can reopen. On S2 image X (2026-12-15) node 2 was powered off through a
  `startup start continue`: the recipe's probe (`1000:00`), the owner's marker (`1018:01`)
  and two presence probe markers (`1018:02`, `1018:03`) timed out and filled the four
  retained pairs exactly, so nothing refused reuse and no listed object was left. The
  boot-up keeps retained pairs, so after the power-up every recheck stayed `wait=step`
  until its cutoff, `startup end` stayed `release_unresolved`, and `reuse accept` was
  refused because nothing was refused; only an MCU reset reopened the route. The check
  now ends `unresolved` at once when the policy is `NONE`, reuse is refused, or every
  listed object is a retained or the last completed pair on an otherwise idle route
  (`StartupAxisReport::markerUnavailable`, `marker_unavailable` in `startup show AXIS
  wait`). `CanBusOwner::reacceptReuse` (`reuse accept`) also takes the policy's one step on
  an unresolved route without a refusal when no step waits: under
  `ACCEPTED_RISK_WITH_MARKER` it reports `MARKER_UNAVAILABLE` and sends nothing, under
  `ACCEPTED_RISK_WITHOUT_MARKER` it reopens the route without a marker. Startup stays
  engaged; the way back is `useaddr 2`, `reuse nomarker`, `reuse accept`, `reuse marker`,
  `startup start continue`, `startup ack 1`, `startup end`. No retry, marker or NMT
  command is added. Host-tested (`testStartupMarkersExhausted`, `sdo_reconciliation_test`).
  On S2 image Y (2026-12-15, runs 757 to 764) node 2, silenced by NMT Stop, filled the four
  pairs; its NMT Reset Node boot-up ended the recheck `unresolved` with
  `marker_unavailable=true` at once, the way back reopened the route sending nothing, and
  `startup end` passed after a fresh run, with no MCU reset.
- Checked startup no longer logs a lane's return as `drive_reboot` (backlog S74, item b). On
  S2 image X (2026-12-15, run 727) node 1's first check after the flash ended `unavailable`,
  and its later answer was logged `drive_reboot`, then `self_repair`, with no boot-up seen.
  Only an observed boot-up (a boot-up frame or the owner's boot-up count) now gives
  `drive_reboot`. A lane that checked startup had lost and that answers again with no boot-up
  gives the new event `lane_returned` (`ApplicationEventKind::LANE_RETURNED`, appended so
  that kind numbers in saved snapshots keep their meaning; `StartupChecks::takeReturnMask`),
  and a checked lane's presence miss gives `presence_lost` (`takeLossMask`), once per outage
  of an attached axis. Before, both were logged `drive_reboot`. The recheck, its
  acknowledgement and the stop-others request are unchanged. Host-tested
  (`startup_checks_test`, `application_event_log_test`, `testStartupLaneReturned`).
  On S2 image Z (2026-12-15, runs 792 and 796) node 2, made silent by NMT Stop, ended lane 1
  `unavailable` and returned through NMT Pre-operational with no boot-up: the log showed
  `presence_lost`, `presence_returned` and `self_repair` on channel 1 and no `drive_reboot`,
  but no `lane_returned` either. The owner's timeout marker also missed before node 2
  answered, a second miss in the same outage, and one event is given per new loss; on this
  fixture that is the usual sequence, so the return shows as `presence_returned`. Why node 1's first check ended `unavailable` (item a) was not reproduced
  natively and stays open.
- Console: a JSON `result ID` of a human-mode read prints one JSON line (backlog S53). A read
  terminal's `retry_class`, `reuse_policy`, `accepted_correlation` and `evidence` were
  `key=value` text in a human-mode terminal, and the JSON lookup copies the terminal's
  fields, so that line did not parse. They are now JSON fields in both modes, like the other
  fields after `operation N`: a human read terminal prints `,"retry_class":"R",...` instead
  of ` retry_class=R ...`, and `null` instead of `unknown`. Host-tested (`probe_console_test`).
- Checked startup: an observed boot-up now retires the SDO pairs retained before it (backlog
  S73). Under CiA 301 a node in Initialization processes no SDO and a reset SDO server holds
  no transfer state, so it cannot answer, after its boot-up, a request whose frame left
  before the boot-up and had already timed out. `SdoClient` clears a channel's retained
  pairs at a boot-up of its node when no request or abort frame of that channel is in local
  TX (staged, held, handed off or without a final TX report), because a reply deadline
  starts at the handoff, not at the TX report. A request in flight at the boot-up keeps its
  pair; a reuse refusal and the last completed pair are kept. On S2 images X and Y a
  rebooted node's four timed-out marker objects left the recheck `marker_unavailable` until
  the `reuse` lines; the reboot recheck now sends its own marker (`1000:00`) and ends
  `ack_required` with no `reuse` line. Pairs exhausted without a boot-up still end
  `marker_unavailable` and need `reuse accept`. Host-tested (`bootUpRetiresRetainedPairs`
  and `markerChecks` in `sdo_reconciliation_test`, `testStartupMarkersExhausted`).
- Checked startup: each outage of a checked lane now ends in exactly one event,
  `drive_reboot` when a boot-up was observed during it and `lane_returned` otherwise,
  however many misses it held (backlog S74). Further misses, such as the owner's timeout
  marker after the lane's probe, add nothing and no longer suppress the return, which on
  S2 image Z logged only `presence_returned`. This follows the CiA 301 heartbeat consumer
  (one timeout event, then one start or remote-reset event; CANopenNode `CO_HBconsumer`) and
  the ISA-18.2 / IEC 62682 alarm lifecycle (one activation and one return per episode).
  Host-tested (`laneLostTwice` and `laneOutage` in `startup_checks_test`,
  `testStartupLaneReturned`).
- CANopen adapter: the marker read after an observed boot-up no longer marks the route
  `acceptedCorrelation` (backlog S75). A reopening resting on the accepted-risk premise marks
  it, because an old server session could still answer; a boot-up retires that session (CiA
  301: a reset SDO server holds no transfer state). When the boot-up left no frame of the
  route in local TX, no request in flight, no retained pair and no reuse refusal, the next
  marker reopens the route unmarked. A timeout, unsolicited frame, controller event,
  rebinding or retained pair between the boot-up and the marker restores the mark. On S2
  image AA node 2's reads
  carried `acceptedCorrelation` for the whole session after an NMT Reset Node, so
  `repair reconcile` ended `operation_not_observed` and the motion fence from the uncertain
  NMT commands stayed. Host-tested (`bootUpReopensUnmarked` in `sdo_reconciliation_test`).
  Observed on S2 image AB: after node 2's NMT Reset Node its reads carried no mark,
  `repair reconcile` cleared the fence and node 2 enabled and released.
- Example `StartupChecks::reboot` returns for a lane at or above the axis capacity. Callers
  never pass one, but GCC's UBSan shift check in `bit()` left a path with lane 32 that
  `-O3 -Warray-bounds` reported as an error in the CI sanitizer build.
- CANopen adapter: a boot-up no longer holds a node in Initializing. CiA 301 sends the
  boot-up as the last act of initialization, after which the node enters Pre-operational,
  or Operational if it starts itself, so `serviceEligibility` now treats a current boot-up
  as an unknown exact NMT state (`exactNmtKnown` false). Before, it counted as known
  Initializing: a node without a heartbeat (CL86-C `1017` 0) refused drain markers
  (`MARKER refused ... reason=invalid`), probe reads and the best-effort stop after each
  power cycle until an NMT command such as `N2,p` (S2 bench 2026-12-10/11, backlog S64).
  Now these are admitted, and a reviewed read after the marker qualifies ordinary SDO. The
  boot-up still ends the node's work, routes and evidence and is not a heartbeat; work that
  needs Pre-operational and TPDO receive still wait for a later state report, and known
  Stopped still refuses. The S2 `n` line shows `qualified=0` after a boot-up (before: 1).
  Host-tested (`bootUpWithoutHeartbeatAdmitsMarker`). On image X (2026-12-15, runs 727 and
  728) checked startup's recheck drained and read node 2 after its boot-up with no heartbeat
  and no NMT command. On image Y (run 765) the owner's own marker reopened node 2's route
  6 ms after an NMT Reset Node boot-up with no heartbeat and no `N2,p`; the explicit `z`
  then answered `reason=resolved` (769).
- S2 bench heap: `SaveWork` is placed for each save, restore or backup-compare route and
  given back with `RouteWork` once the record is released. Before, the first such route
  kept it for the MCU boot and split the heap: on image P, after `u`, a restore and a save,
  `M` read `free=44244 largest=26624` and `o` was refused `reason=memory`. Each node's
  backup record and restore flag moved into `BenchRoute` (936 more bytes in its boot
  reservation). `u` also gives back an idle PDO watch. Observed on S2 image R (2026-12-14):
  after a node 1 save route `M` read `free=61156 largest=47104` and `o` was admitted. The
  watch release is only compiled.
- `s2_flash.py` checks a shared ESP-IDF console image against the library's staged package
  copies in the build directory (`published/`), as `check_firmware.py` does. Before, the
  compile database named only the staged copies, so the input check refused a real console
  build `build_invalid` (seen 2026-12-11, the first console image built for the bench
  since staging).
- `u` closes the S2 bench console again after a stored `node-setting restore`. Releasing
  a restore that ended `NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN` (written once and read
  back equal on the original route) now retires the recorded 2203 baseline
  (`ProbeCommissioning::nodeBaselineRetired`), and detaching that helper removes the
  console's kept entry for the node. Before, the baseline stayed recorded after it had been
  written back, so `u` answered `console=kept:baseline` for the rest of the MCU boot. Seen
  on the S2, 2026-12-11: `node-setting set 5` on node 1, a drive power cycle and a new
  arming, then `restore 0` read back 0 and `confirm before` answered 0. A failed or
  uncertain restore keeps the baseline, and a later released `set` records a new one.
  Observed on image P (2026-12-11, runs 478-480): after `set 5` and `restore 0`, `u` answered
  `console=closed`.
- With the CAN runtime attached, the console's `reuse` and `txlifetime` lines reach the
  owner while the selected node is Offline or Disabled. They change host-side link policy
  and send nothing themselves. Before, the runtime's presence gate refused them
  `node_unavailable`. That made `reuse accept`, the documented way back after a long
  absence has stopped reuse (backlog S51), unreachable for exactly the Offline node that
  needs it. Seen on S2 image N, 2026-12-10, with node 2 unplugged; the bench check of the
  recovery itself is still open.
- `ProbeMotion` follows its session's one-step, in-place configuration advance. Each of
  these moves the idle session to the next configuration epoch on its own reservation:
  `rpdo configure`, a node setting's readback, a heartbeat confirmation, a TPDO1 readback.
  The attached motion axis used to stay on the old epoch. It refused `mode`, `enable` and
  `motor-release` with "motion needs the registered session and exact live target" (S2
  image N, 2026-12-10). `ProbeMotion::service` now takes exactly that one step with no
  traffic. Units, origin, soft limits and the reference generation are kept. The position
  witness is cleared and named prerequisites are forgotten, so the next command reads
  again. Retained results and an armed stop keep their old evidence. Still refused: a
  boot-up, a session closed and reopened, a second step, another binding or another node
  epoch. The session's own follow drops its acknowledged controlword history, because an
  RPDO on 6040 can change the word outside SDO. Until a controlword is acknowledged again,
  a normal stop is refused unsent. A fast stop is then only the uncertain best-effort
  000B, which ends the reservation. Host-tested; not yet run on the bench.
- S2 bench `s` no longer panics the MCU once CAN runs (images `295a9cb8` and `247cb25a`
  carried the defect from `9f9d5c0e`).
- The console discovery scan advances on the S2 and ESP-IDF images.
- Work admitted after a pass's owner turn no longer ends `QUEUE_EXPIRED` unsent when its
  response timeout is shorter than one pass.
- Heartbeat commissioning no longer leaves an acknowledged `1017` write uncertain after
  the epoch migration (backlog S14).
- `validateMoveAdmission` no longer accepts an otherwise fresh target at its processing
  deadline; admission refuses at `now >= deadlineUs`.
- Host selection no longer accepts stale node epochs or different COB-IDs.
- The S2 bench `x` command no longer drops stop evidence from an enabled drive
  (`AxisSession::closeDropsStopEvidence()`), and the S2 routes refuse an unresolved route
  before opening a session.
- The S2 bench console's commissioning helper (`persistence`, `communication`, `rpdo`,
  `node-setting`, `pdo apply`) no longer needs a 15,728-byte heap block, which image
  `65cc7e97` never had after `o` and its armings, so `rpdo send` was always refused by the
  console's guard. The first commissioning line places it in the bench's record arena over
  the selected, armed node; it is refused before anything is sent while a bench record holds
  the arena, and while the helper holds work or a node-setting baseline, `T` lines and the
  soak are refused `reason=commissioning`. Host-tested; not yet run on the bench.
- A released `node-setting set` on the S2 bench console no longer keeps the commissioning
  helper, and with it the record arena, for the rest of the MCU boot. When the idle helper is
  detached, the console keeps the 2203 baseline per wire node. The next helper placed for that
  node adopts it (`ProbeCommissioning::adoptNodeBaseline`), so `node-setting restore` still
  works after other records have used the arena. Adoption needs an idle helper and the
  library's own restore facts (the same bus, and the drive at the node the baseline was read
  on or at its requested node). Another node's helper never receives it. Host-tested; not yet
  run on the bench.
- After an RPDO or node setting on the console (`useaddr 1`, `rpdo configure`), `nmt start
  addressed` and `read state` on that node were refused `runtime_axis_lane_unavailable`
  (image L). The setting's readback moved the owner channel and the runtime lanes to the next
  configuration epoch while the console selection stayed behind. The helper's idle session now
  follows the epoch in place, and the console moves the selection by that same step.
  `rpdo send` after a released console read on the same node is no longer refused for the
  shared reservation. Observed on image M (2026-12-10, runs 312-313): after `rpdo configure`
  the console's `nmt start addressed`, `read state` and `rpdo send 4 000B` on node 1 were
  admitted.
- The console's `rpdo send` now prints its `accepted` reply. The reply was built but dropped
  by an early return, so the frame's terminal arrived alone, and `s2_bench_console.py`, which
  waits for the reply, stopped with no answer (image M, run 313). The frame itself was sent
  once. Host-tested.
- `rpdo configure` (`ProbeCommissioning::startRpdo`) no longer forgets earlier RPDO
  settings, and it checks a new identifier against the target node's live PDO identifiers
  (backlog S25, prompt 61 F-L3). The collision list is now the application-owned
  `KeptPdoIdentifiers` (16 fixed entries, no heap), held per CAN interface by the probe
  firmware, the native probe and the S2 image and lent through
  `ProbeCommissioning::attachPdoIdentifiers` and `ProbeConsole::attachPdoIdentifiers`, so a
  helper that the console replaces or re-places still refuses an earlier setting's
  identifier. `startRpdo` first checks the request against the EDS defaults, the list and the
  bound routes, then reads the node's eight live `1400..1403:01` and `1800..1803:01` words
  and declares each one that differs from its EDS default. A collision is refused (terminal
  `RPDO_PREPARATION_FAILED`) before any write. 29-bit words are not declared; an 11-bit word
  with bits 11 to 28 set is refused. The list is published in one copy only when the request
  is admitted, and `startRpdo` without a list refuses `ARGUMENT`. This follows CiA 302-3 and
  CiA 306 practice: the application holds the network's identifier allocation and checks
  the device by reading it. Identifiers that other tools set on other nodes stay the
  application's declaration. `RPDO_SETTINGS_KEPT` is removed. Host-tested; not yet run on
  the bench.
- `s2_evidence.py` accepts a factory-restore capture's printed backup values
  (`TRIAL_BACKUP_VALUES`, `BACKUP_FIELD`) and checks them: one header of the record's trial
  and node, fields numbered from 0 to the stated count, and the same record, count and
  groups as `TRIAL_BACKUP`. Before, a passing `restore` run was replayed `inconsistent`
  (`wrong_response`; S2, 2026-12-11).
- `s2_evidence.py` no longer calls another node's SDO exchange in a single-node record a
  wrong channel when none of the record's own requests is waiting for its reply. A record
  copies every frame on the interface, and the console's supervision reads of an absent
  node fell between a route's exchanges, so a passing enable was replayed `inconsistent`
  and the soak excluded its node (S2, 2026-12-11). Such frames are now reported as the
  warning `foreign_channel_traffic`; inside an open own exchange they stay `wrong_channel`.
- Matched server aborts are no longer ignored while the next SDO segment is staged.
- The directed binary64 conversion checks both neighboring directions.
