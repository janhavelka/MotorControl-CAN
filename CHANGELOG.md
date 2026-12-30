# Changelog

All notable changes are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

`library.json` sets the version. The development candidate is 0.1.0.
No release, tag or package has been published.

The checkout includes a seven-case offline campaign rehearsal, record
replay and a separately gated attended entry point. The S2 example adds
isolated DI polarity trials and a released mode 1 word-seven cancellation
experiment. Hardware qualification remains open.

Use the Git revision to match the core, optional bus package and firmware.
Rebuild all consumers together when updating a development snapshot.
The [candidate notes](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/releases/0.1.0.md)
describe the package boundaries. [Coverage](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/coverage.md)
distinguishes host checks from physical observations.

### Added

- Check save and restore captures against the requested command and its
  terminal result. Reject an incomplete or mismatched restore backup even
  when the printed row count agrees.

- Require a stable `--persistence-specimen` label for new bench runner saves
  and restores. The campaign ledger counts attempts across node changes
  even on reply loss. The optional caps check both address and specimen.

- Add an isolated two-axis ESP-IDF example and installed-consumer tests for
  guarded commands, service loss and explicit evidence refresh.

- `startup show AXIS activity` reports cached worker progress, the active
  check, commissioning ownership and shared operation IDs. Owner health
  retains the last SDO handoff time and transport acceptance per route.

- The `reuse` query reports `marker_pairs_exhausted` independently of the
  route's stopped flag. The S3 compile fixture checks fitted stop pins.
- A queued `stopline release` must still refer to the same healthy STOP.
  A later STOP or trip supersedes it. Duplicate and malformed group stops
  still drop the fitted line. Failed clock reads withhold the watchdog pulse.
- Startup preserves unread notifications and peer stop requests. Node
  supervision discards stale presence and fault evidence after recovery.
  A boot while commissioning holds a recheck now reports the reboot and
  requests the configured peer stop once.
  A late worker pass no longer extends the reported passive listening window.
  The one-shot S2 bench mapping now reserves grants above prior work.

- The shared S2 runners accept the firmware reset reason after the inactive
  banner. They retain the diagnostic, enforce the original readiness deadline
  and reject extra output before sending a command.
  The console also rejects stale attachment replies and stops writes on
  unresolved boot fragments. A counter joined to boot output cannot start
  an accounting interval. The flash guard checks both captures for reset
  metadata and replays the same bytes it hashes.

- RPDO configuration now requires the selected `14xx:01` word and its SDO
  provenance in `RpdoConfigurationReview`. Use `checkRpdoConfiguration` for
  preliminary validation. A valid route changes ID in two separate writes
  while entering and staying in the disabled state. Rebuild consumers.
- The optional owner defaults raw RPDOs to `RpdoSyncPolicy::POSSIBLE_START`.
  Possible delivery blocks SYNC until externally verified withdrawal.
  The CL86-C console still refuses synchronized starts. The offline device
  example now exercises delayed feedback across a remap.
- The console retains the confirmed step, failed step and possible write
  effects for RPDO configuration. The owner now reports outstanding RPDO
  handoffs separately from unfinished requests, counts expired handoffs
  and rejects overlapping raw CAN routes. Releasing a local trial result
  cannot permit another trial or SYNC while the frame remains outstanding.

- The portable core provides exact units, axis references, CANopen service
  values and typed Lichuan C operations. Conditional operations include
  settings, position moves, finite velocity, homing, stops and persistence.
- The optional bus package provides one CAN owner per interface, a pinned
  CANopenNode adapter, axis sessions, SYNC scheduling and ESP32-S2/S3 TWAI.
- Native, Arduino and ESP-IDF examples share console and application code.
  The examples include startup checks, bounded event logging, application
  I/O, task scheduling and headless jobs. The S2 bench image and offline
  evidence tools have separate fixture and recording requirements.
- The isolated ESP-IDF consumer builds from matching source packages.
  By default it leaves CAN inactive. Its optional operation reads mode.

**Reviewed driver reads**

- `POSITION_TARGET` and `HALT_OPTION` expose signed `607A` and `605D`
  values through separate one-use uploads. Neither read qualifies motion.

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

### Changed

- Share the S2 bench's arming placement gate with the host console tests.
  Verify both console axes exist before admitting a paired arming.

- The firmware rechecks the cutoff before allowing an RPDO handoff in
  the same service pass. The isolated type-1 RPDO trials cover target
  readback and Shutdown. A common motion start remains unqualified.
- S2 attended sequences accept `--attended` while the operator remains
  present. Firmware builds and offline replay need no live controller.

### Fixed

- The offline S2 PDO analyzer uses the COB-ID from the preceding TPDO
  readback. It withholds decoded values across ambiguous route reuse and
  incomplete watches while retaining the raw capture statistics. The S2
  runner checks the admission, operation, field order, widths and copied
  SDO requests before advancing past a PDO read or write. A write also
  needs the exact baseline, acknowledged download and matching readback.
  A compact watch keeps its origin across these checks.

- The offline UART comparator keeps compact PDO watch context and sequence
  numbers across large captures. Unrecognized diagnostic lines still appear
  in the report without counting as capture damage. Oversized sequence fields
  are reported as malformed. Byte agreement alone leaves the location of loss
  unverified.

- Use each firmware image's SDO, PDO and owner capacity in its stack and
  storage checks. Keep the compiler response files with the retained databases.
  Reject ambiguous image selection, missing consumers and mismatched compile commands.

- Keep S2 soak output and owned work until settlement. An idle console
  reply leaves a missing soak end incomplete and cannot restart the trial.

- S2 soak dumps count missing entries within the frozen range and retain the
  end record through console backpressure. Replay checks dump identity, index
  order, loss counts and final summary order. Pretrial diagnostic and submission
  copies no longer create trial anomalies. The bench explicitly refuses
  requested background PDO workloads it cannot establish.

- Preserve acknowledged settings and raw replies across reservation loss
  without confirming a stale readback or input restoration.
- Retire registered homing reads during setup, including before a cancelled
  trigger. Reject stops that predate home interruption and require an
  observed HALT to follow this home's acknowledged trigger.

- Refuse a changed Lichuan C loop selector before transmission when the
  reserved state or control read has exceeded its maximum age.

#### Homing and stop evidence

- A reservation revoked before session settlement now prevents the final
  upload from completing a home or confirming a stop. The reply remains
  available for diagnosis and possible motion stays unresolved.
- `advanceHomeStop` rejects an observed HALT whose retained `000F` lacks
  acknowledgement or belongs to a different operation, time or node.

#### Input settings and motion limits

- DI and soft-limit selector downloads recheck the age of their prerequisites
  at handoff. Expiry preserves any earlier confirmations.
- Input capture and unchanged restoration reject retired reservations.
  An unchanged edit or cancellation before transmission leaves no pending edit.
- A position move using a qualified soft-limit window now checks the
  selector write against its readback and keeps the move axis tied to the
  same bounds and home generation through trigger handoff and replacement.

#### Motion limit documentation

- Corrected the zero age cap description for input and limit checks.
  Clarified when position and velocity can start away from a held limit
  and which stop inputs still block a start with the limit guard off.

#### Wired stop and external watchdog

- Board input sampling and queued dispatch require a working owner clock.
  A clock failure triggers a local STOP attempt at the last known line time.
  Fitted lines check controller, channel and axis health even without a
  named watchdog chip. Delayed owner reports from before health loss or
  a trial cannot restart the external watchdog pulse. A later GPIO edge
  cannot extend owner freshness. Rewinding a refused release also fails.
- Board overrides with incomplete stop or permit settings now refuse
  startup instead of silently omitting readback.

#### Route recovery

- The supervisor and checked startup no longer report a node back on
  the strength of an SDO response captured at a strict recovery boundary.
  The owner keeps raw processing times and records which observations
  met the boundary. The supervisor counts eligible replies separately
  across mixed batches. A new heartbeat cannot revive an earlier boot.
  An unresolved write still needs explicit review.
- The S2 bench retires motion evidence on route reopening and snapshot
  replacement. Snapshot acquisition stops at a product mismatch. Arming
  checks both channel identifiers and the requested operation's age limit.
  A failed copy can no longer fall back to an earlier one. A snapshot
  stays unavailable through the final check until successful completion.
- The S2 runners stop on boot evidence during the trial or release ping.
  Conflicting inventories and premature replies block a trial or
  addressed record operation.

#### Position preparation

- An exact wrapped request for the current orientation could prepare a
  binary32 endpoint one increment away. `preparePosition` now rejects
  that rounding with `AxisError::AMBIGUOUS` and leaves the output unchanged.

#### Startup, drive state and bench tools

- Startup reports a missed response and requests the configured peer stop
  even when the previous lane's check finished and a new check is waiting
  for shared storage.

- The S2 runners reject malformed and late startup evidence. An observed
  restart stops subsequent console writes and breaks the byte accounting
  window. The flash guard checks raw boot evidence and unrounded read ages
  on both axes.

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

### Migration from earlier development snapshots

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
  sources were added during development, for example `DriverReads.cpp`, `Tuning.cpp`,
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
- After a response timeout, account for a possible cleanup abort and marker
  read under the default `SdoReusePolicy::ACCEPTED_RISK_WITH_MARKER`.
  Route reuse depends on settlement and correlation evidence. A lost
  write reply can leave the drive effect unknown.
- Capacity macros are set once per application build; units built with different values
  fail to link.

**Examples, console and tools**

- Configured probes default to `INACTIVE`. Explicit checked startup can open CAN
  from the console or at boot when enabled in the board configuration.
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
- The S2 application UART0 and matching live runners default to 2,000,000 baud. Images
  built at 3,000,000 need `--baud 3000000`; older images at 115200 need `--baud 115200`.
- `node-setting set ... dip=RECORD:STATE` replaces `dip-off=RECORD`.
- `ProbeMotion::cancelNormal` refuses a running velocity run; use `stop normal|fast`.

### Repository maintenance

- Retired completed and superseded assignments. The [driver plan](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/prompts/driver/README.md)
  lists the remaining work. The [historical index](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/prompts/archive/v2/README.md)
  links each verdict to its report and original instructions.
- Removed unused test helpers, includes and private Python arguments and
  fields. Commands and the installed API are unchanged. Generated VS Code
  launch and include paths stay local.

### Known limits

Only CL86-C has an implemented drive profile. Two specimens on the S2
bench do not qualify other models, firmware, S3 boards or PSRAM layouts.
Wired stop, switch and homing trials, synchronized starts, general PDO
remapping and full persistence behavior remain open. The example event
log exposes the RAM ring only. A saved NVS copy has no reader.

The shared S2 probe prints a reset reason after its passive banner.
`s2_smoke.py` and `s2_console.py` reject this extra line before sending a
command. See the [firmware guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/firmware_examples.md)
and [backlog](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/backlog.md)
for current limitations.

### Earlier development records

The [dated history through 7 December](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/changelog_history.md)
and [detailed entries through 26 December](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/CHANGELOG.md)
preserve individual changes, image revisions and trial numbers. The
[bench record](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/hardware_bench.md)
holds the specimen observations and their limits.
