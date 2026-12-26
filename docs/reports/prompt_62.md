# Prompt 62 report: wired stop line and host-loss watchdog

The [archive](../prompts/archive/v2/README.md) records the software
scope as complete on 8 December. Physical wired-stop and watchdog
trials remain open under [M15](../backlog.md).

## Starting point

- Starting revision: `d551c45f` on `main` (equal to `origin/main`).
- Prompt: [62_stop_line.md](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/v2/62_stop_line.md), read in full.
- Consumed artifacts: prompt 21 (Partial; `prepareIoSettings`, `getIo`, the DI path with readback, checked and used on
  the bench 2026-11-04), prompt 42 (Complete; console motion routes and platform parity), prompt 53 (Complete;
  `GroupStop`, `WiredStopOutput`, the console `stop all` route). All three artifacts exist and their checks passed.

## Source audit (stage (a), 2026-12-01)

| Sibling | HEAD and state | Behavior adopted or rejected (path, symbol) |
| --- | --- | --- |
| MotorControl-RS | `1250448` (2026-12-01), clean; I/O and stop seams read here first for this prompt (17 commits since prompt 61's `403eed08`, none in these seams: the last change to `DriverSettings.h` is `282e349`) | Adopted: one-terminal input setter on the checked update engine, bounds failing with the request unchanged (`include/MotorControlRS/profiles/ess_rs/DriverSettings.h:372`, `prepareInputFunction(DriverRequest&, uint8_t terminal, InputFunction)`); stop inputs described per terminal as an assignment mask plus the active level (`Position.h:114-119`, `stopInputMask`, `stopInputActiveLow`, functions 4-6, "a stated before-inversion mapping"); the supervision rule "a controller reset cannot stop the drive, confirm an interrupted operation, or authorize replay" and feeding only after the whole loop returned, never from a separate timer (`examples/probe_cli/OwnerWatchdog.h:10-11, 46-52`, `OwnerWatchdog::completed`). Rejected: RS has no wired stop line or pulse output to copy; its `IoObservation` (`DriverSettings.h:376-388`) is the ESS register layout, not 2400 |
| FieldCore-node | `b5ab02a9` (2026-12-01), clean | Adopted: the application decides whether the watchdog may be fed from the health of its required participants (`include/TunnelMonitor/core/HealthCoordinator.h:28-33`, `WatchdogDecision::feedAllowed`; `contracts/Watchdog.h:30-42`, `WatchdogBlockReason`), so the stop-line pulse toggles only on the application's health decision. FieldCore owns no motor stop output and no CAN integration; board pins stay board facts there as here |

## Evidence (original pages read as images)

| Fact | Source | Status |
| --- | --- | --- |
| DI function codes 0..13; 5 "Signal stop", 6 "Emergency stop signal" | EN86 PDF p8 (printed p6) table "Function command table of DI port"; OP86 PDF p7 (CL57-C header, not independent) | Documented; the reaction of 5 and 6 (ramp, final state, alarm, what running again needs) is not documented anywhere (backlog M15) |
| `2400:01` "Effective level of DI terminal", default 0; `2400:02..08` DI0..DI6 function, defaults 1, 2, 3, 0, 0, 0, 0 | EN86 PDF p8 | Documented address and default; the value meaning of a polarity bit is not stated |
| `2101` U16 RO, bit n "Input status of Xn terminal", 0 noneffective, 1 effective input level | EN86 PDF p17 (printed p15) | Documented as a logical (effective) level; the manual names the terminals X0..X6 here and DI0..DI6 in 2400 |
| Polarity bit 3 set on node 1: `2400:01=0008` read back and `2101` bit 3 went to 1 on the open (unwired) DI3 terminal; cleared again by a power cycle without a save | [I/O guide, specimen readings 2026-11-04](../io_settings.md#specimen-readings-2026-11-04) | Measured, one node, one terminal, one firmware: a set polarity bit makes an open terminal read effective, and 2101 bit 3 follows DI3 |
| Heartbeat consumer `1016`, `1029`, `6007`, `605A`-`605C`, `605E` absent | EDS `LC_StepDriverCAN_V1.1.eds`; [host-loss guide](../host_loss.md) | Documented by absence (backlog D10) |

Inference used by the design (not a drive fact): an optocoupler output that does not conduct leaves the DI terminal
open, so the fail-safe candidate is the set polarity bit (open terminal reads effective). Whether function 5 or 6
acts on that effective level, and how, is the trial's question.

## Stage (a) assessment

Hardest class (stop, fail-safe and release rules), so a Fable 5.2 high agent gave a read-only assessment
(C:\agent_loop\MotorControl-CAN\agents_62.md). The lead checked its cited lines; agreed points are folded into the
decisions below. Additional vendor facts it reported and the lead checked: EN86/ZH86 p7 notes make the DI active
level depend on how DICOM is wired (24 V or 0 V common), and EN86 p18 calls a `2400:01` bit a "level reversal";
the EDS marks `2101` RW against the manual's RO (never written here).

Owner-absence limit: COMMON rule 2 and prompt 77 rule 5 forbid assigning input codes 4 to 6, writing DI0..DI2 and a
function with its polarity bit set, so `io stop-input` runs on host fakes only until the owner returns; every trial is
deferred (wiring is the owner's in any case). Reads stay allowed.

## Lead decisions (stage (a))

1. Library (`profiles/lichuan_c/StopInput.h`): `StopInput` (DI index, function 5 or 6, polarity bit); pure
   `prepareStopInput` builds the complete `IoSettings` candidate from a fresh `IO_INPUT_CONFIGURATION` observation,
   changing one terminal, and the caller applies it through the unchanged `prepareIoSettings` (readback, retained
   effects, state rule). Refusals: DI outside 0..6, function other than 5 or 6, wrong group, any other terminal with
   an undocumented code (it cannot be carried), and a target terminal holding origin, limit or enable (1 to 4):
   reassigning it would silently drop that function (project policy; AGENTS "never silently disable limits, stops
   or input assignments"). `getStopInputs` decodes the stop and emergency-stop terminals and their polarity bits;
   `getStopInputLevels` joins that with a `StateInterpretation`'s `2101` on the same target and configuration epoch,
   with the state read's age. This is the type prompt 77 item 1 shares; 77 extends it with limit and origin terminals.
2. Capability: `Capabilities::stopInput` and `Capability::STOP_INPUT`, a caller fact set from a current
   `getStopInputs` result and withdrawn on boot-up or configuration change, independent of motor kind.
3. Example `StopLine` replaces `WiredStopOutput` (stateless, no boot state); it keeps its uncertain-on-failure rule.
   States STOPPED (at construction and boot), RELEASED and UNKNOWN (a failed output write; only a successful stop
   leaves it). Release only from STOPPED after a successful stop write, with the pulse toggling recently and a
   readback (when fitted) at the run level. `service(now, healthy)` toggles the pulse only when the application
   reports healthy and the half-period is due, and latches STOP on a service gap at least the chip's minimum timeout,
   an unhealthy report, a readback at the stop level or a failed read, a failed pulse write and backward time; it
   never raises RUN. Times are supplied microseconds; pins, levels, half-period and trip gap are board facts with no
   default. One ESP-IDF GPIO hook file serves both the ESP-IDF and Arduino builds through the shared firmware main,
   as the transceiver silent pin does.
4. Group stop: with a line attached, `GroupStop::request` drops the line before validating the member list, so even
   a refused group still drops it, then fans out every per-axis stop as before; success still needs every member's
   own observed stop. The result carries the line's state, cause, status and time. A line trip the application did
   not request starts the same group stop with cause LINE_TRIP, so every axis reports its own stop. A typed
   drive-side stop-input outcome is left to prompt 77.
5. Console: `stopline status|stop|release` and `io stop-input DI 5|6 0|1` (volatile, on the selected axis like
   `io set`; the prompt's `ID` argument was dropped because every other `io` command acts on the selected axis and a
   second axis selector would bypass the Q20 selection guard). The trial procedures are console sequences recorded in the bench scenarios; they are deferred.
6. The prompt ends Partial: all trials wait for the owner's optocoupler wiring and the end of the absence.

## Implementation (stage (b), 2026-12-01)

- Library: `include/MotorControlCAN/profiles/lichuan_c/StopInput.h`, `src/profiles/lichuan_c/StopInput.cpp`
  (`prepareStopInput`, `getStopInputs`, `getStopInputLevels`); `Capabilities::stopInput` and
  `Capability::STOP_INPUT`. Tests: `test/stop_input_test.cpp`, `test/settings_write_test.cpp`.
- Example: `examples/common/StopLine.h/.cpp` (state machine, no I/O) and `EspStopLine.h/.cpp` (ESP-IDF GPIO hooks
  shared by the ESP-IDF and Arduino images through `EspProbeMain.cpp`); board facts `StopLineBoard` from
  `FirmwareBoard.h` macros and the matching Kconfig options, no defaults. `WiredStopOutput` is removed.
  Tests: `test/stop_line_test.cpp` (fake GPIO, supplied time).
- Group stop: `GroupStop::attachLine`, line dropped first, `GroupStopCause::LINE_TRIP`; the result carries the line
  status. Tests: `test/group_stop_test.cpp` (`lineFirst`), `test/multi_axis_console_test.cpp`
  (`stopLineCommandsAndTrip`).
- Console: `stopline status|stop|release` (stop bypasses reply pressure), `io stop-input DI 5|6 0|1` through
  `ProbeSettings::requestStopInput`; a line trip the application did not request starts a fast group stop with cause
  `line-trip`, or emits `stop_line_trip` when none can be admitted. Test:
  `test/probe_settings_app_test.cpp` (`consoleStopInputKeepsOtherTerminals`).
- Timing rule (after review): the trip is on the age of the last pulse edge, so `tripGapUs` no longer than the
  watchdog chip's minimum timeout (1.00 s for SP706R) latches STOP before edges resume after a chip timeout; the half
  period plus the longest normal owner turn must stay below `tripGapUs`.
- Docs: host-loss, I/O, firmware, multi-axis, CLI contract, API/CLI mapping, source map, coverage, backlog M15,
  bench scenarios (deferred trial sequences), example READMEs, roadmap and CHANGELOG.

## Independent review (stage (c))

Two independent reviews of the uncommitted stage (b) tree (base `d551c45f`): OpenAI audit
`aud-20261201-150324-9b3bb3` (gpt-6.2-astra, depth complex, neutral focus; new files in full, diff of modified files)
and a Fable 5.2 high read-only reviewer. Both found the same main gap. The lead checked each finding against the code.

| Finding | Source | Disposition |
| --- | --- | --- |
| UNKNOWN kept feeding the watchdog, so a failed stop write could leave RUN high with the chip fed | both | Fixed: no pulse while UNKNOWN, `pulseRun` reset on any failed RUN write, the stop retry runs before the pulse; tests `requestsAndFailures`, `releasedTripWithFailedStop` |
| Backward time checked only against the last service | OpenAI | Fixed: `latestUs` across every call; `release` refuses earlier times, `service` trips TIME and starts a new time epoch; test `timeAcrossCalls` |
| Trip gap measured between services, not edges, so irregular turns could outlast the chip | OpenAI; Fable (edge written after console work) | Fixed: the trip is on the last edge's age (`tripGapUs` no longer than the chip timeout) and the shared firmware services the line before the console with a fresh time; test `edgeAge` |
| Release used the previous turn's health | Fable | Fixed by the same reordering |
| First pulse write counted as an edge from an unknown level | OpenAI | Fixed: the first write after the pulse stops is a baseline, release needs three writes; `bootAndRelease` starts with the pin high |
| ESP factory left a fitted readback out on a bad level and accepted the pulse on the RUN pin | OpenAI | Fixed: any invalid fitted fact gives no hooks, `fitted` reports it and the firmware prints a boot message; the readback is pulled toward stop (Fable minor 8). Build coverage only |
| A line trip was consumed while an earlier group held the slot; the record could be dropped | both | Fixed: the trip stays pending, one `pending` record is retried until queued, the group starts after the earlier group's release; test `stopLineCommandsAndTrip` |
| Boot comment prescribed a pull-down for every RUN polarity; warm reset keeps output levels | OpenAI; Fable (plausible) | Fixed in comments and guides: bias RUN to its stop level; warm reset noted |
| `lastWrite` overwritten with the raise failure | OpenAI | Fixed: it keeps the stop write; `release` returns the raise failure |
| Trips counted on every service while UNKNOWN | Fable | Fixed: only a released line counts a trip |
| Release sent no traffic was not asserted | both | Fixed: `stopLineCommandsAndTrip` checks the wire count across release |
| `getStopInputLevels` untested | OpenAI | False positive: `settings_write_test.cpp` covers target, epoch, age, zero bound and reboot |
| Duplicate id / bad stop kind refuse before the line drops; clock read failure skips the line; strapping pins; no-gap release accepts old health; typed reads have no console route | Fable minors | Backlog M15, not fixed (audit scope: important findings only) |

Unresolved (not software): a 706-type nWDO is not a latch, so a permit that drops and returns between samples is not
seen by the firmware; the [host-loss guide](../host_loss.md) records that the circuit needs a latch or MCU reset for
that case (prompt 69).

## Stage (d) acceptance (2026-12-01)

The final code is `01b2bd78` (the stage (b) and (c) work, cherry-picked onto `8e25cdc6` from the other PC; the
CHANGELOG and console command table conflicts kept both sides). The following commit changes only this report
and PROGRESS.

Checks:

- On `01b2bd78` in a clean worktree: native build and all 188 registered tests. `repository_contract`,
  `planning_validator_contract` and `bench_probe_cli` timed out under `ctest -j 8` while other work on the machine
  held the CPU near 98 %; each passes when run alone without the ctest limit (186 s, 305 s and 28 s).
  `test/package_test.py` PASS, `check_promptset.py` and `git diff --check` clean.
- In the main checkout on `01b2bd78`: `verify.py --mode full` passed configure, the C++11 GCC build, registration
  and 185 of 187 contract tests. `planning_validator_contract` failed with `361 != 338` because it counts the
  untracked maxon EPOS4 files held for the owner; it fails only in that checkout and passes in the clean worktree
  and in CI. `repository_contract` timed out under the same load and passes alone. The verifier stops at that
  step, so strict `doxygen Doxyfile` (Doxygen 1.13.2) and `test/documentation_test.py` were run separately
  afterwards: 0 warnings, and the documentation test passes.
- Firmware: `check_firmware.py --target all` passed on the stage (c) tree before the rebase (`.build/fw62`); on the
  final commit the firmware is covered by CI.
- CI `verify.yml` run 46696186621 succeeded on `01b2bd78` in every job: quick GCC on Windows, full GCC and clang with
  ASan and UBSan (strict Doxygen 1.13.2), Arduino 3.3.11, ESP-IDF 5.5.5 firmware (S3 and S2 images, the OPTAK S2
  image, isolated component, storage and stack measurement).
- Not compiled by any gate: a firmware image with the stop-line pins set. The default images leave the line unfitted;
  the fitted path is host-tested through `StopLine` and its ESP hooks compile in every image.

Acceptance against "Verify and exit":

| Item | Evidence |
| --- | --- |
| Boot state, explicit release and stop | `stop_line_test` `configuration`, `bootAndRelease`, `requestsAndFailures`, `begunUnknown` |
| A trip whose watchdog output returns to the run level leaves the line STOPPED | `stop_line_test` `trips` (every trip cause, including the permit at stop and a failed permit read; when health, permit and pulse return the line stays STOPPED until an explicit release) |
| Watchdog timing | `stop_line_test` `trips` (gap), `gapBelowLimit`, `edgeAge`, `timeAcrossCalls`, `unhealthyRefusal`, `releasedTripWithFailedStop` |
| Undocumented function or polarity values refused | `stop_input_test` `refusals`, `candidate`, `assignment`, `capability`; `probe_settings_app_test` `consoleStopInputKeepsOtherTerminals` |
| No enable or fault clear on release | `StopLine` reaches no drive; `multi_axis_console_test` `stopLineCommandsAndTrip` checks that `stopline release` sends no frame |
| Group stop under a refused or lost axis | `group_stop_test` `lineFirst` (line drops when the group is refused; a failed line write never blocks the per-axis stops) and the lost-response case; `multi_axis_console_test` `stopLineCommandsAndTrip` (a trip while the group slot is held waits, then starts) |
| Native, firmware (S2, S3, Arduino), stack and documentation gates; CI on the final commit | Above |
| Trials of item 5 per drive and per function | NOT RUN (Remaining) |
| I/O, stop, firmware and CLI guides with wiring; coverage; backlog M15 and D10; CHANGELOG; Doxygen | Stage (b) and the stage (c) fixes |
| A stronger reviewer challenges the fail-safe and release rules | Stage (c): OpenAI (complex) and Fable 5.2 (high); each finding has a disposition above |

## Remaining

- Item 5 trials (per drive and per function 5 and 6: release, line drop while moving and still, watchdog timeout,
  controller reset and power-off, CAN unplug) need the owner's optocoupler and watchdog wiring and DI writes that
  change the drive's input configuration. They are deferred to the owner (README "Deferred to owner return", row
  "62, 69, 71"); bench sequences are in the bench scenarios.
- What CL86-C does when a stop DI drops or returns, and whether functions 5 and 6 differ, stays unmeasured (backlog
  M15).
- Stage (c) minors in backlog M15, not fixed under the relaxed audit scope.
- [Prompt 69](prompt_69.md) added application watchdog supervision.
  Physical wiring and behavior of the latch or reset circuit still need verification.
