# Bench continuation 18-33: execution index

**Historical verdicts.** The packet and original-prompt columns record their November scope. For subsequent hardware observations and remaining work use [current driver progress](../../prompts/driver/PROGRESS.md). Archived procedures do not grant present bench authorization.

Execution of the [bench continuation](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/bench_closure_18_33/README.md) on branch `promptset/motorcontrol-can`, assigned on 2026-11-06 by the user pasting packets 1 to 8. Starting revision `89a7eea`; the untracked `.vscode/` editor files belong to the user and stay untouched. Packet completion, original-prompt completion and hardware qualification are separate columns: a finished packet completes only its own scope.

## Packets

| Packet | Report | Packet status | Original prompts | Hardware |
| --- | --- | --- | --- | --- |
| [1](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/bench_closure_18_33/1_evidence_contracts.md) Evidence contracts | [packet_1](packet_1.md) | Complete (`eccba4b`) | 19-22, 29-33 stay Partial | None: host work |
| [2](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/bench_closure_18_33/2_position_regressions.md) Position regressions | [packet_2](packet_2.md) | Complete (`5a664f1`) | 31, 33 stay Partial | None: host work |
| [3](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/bench_closure_18_33/3_s2_shared_firmware.md) Shared S2 firmware | [packet_3](packet_3.md) | Complete (`4df97bc`; checker fix `f28035b`; smoke on `3353ed2`) | 27, 28 stay Partial | Smoke check of the shared OPTAK image passed 2026-11-07; GPIO18 and TXD levels across reset unmeasured |
| [4](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/bench_closure_18_33/4_passive_capture.md) Passive capture | [packet_4](packet_4.md) | Complete (`1805a77`, smoke on that image) | 27-29 stay Partial | Capture smoke ran 2026-11-06 (20 heartbeats, nothing submitted); physical silence, no-ACK and Q18 need an independent observer |
| [5](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/bench_closure_18_33/5_console_diagnostics.md) Console diagnostics | [packet_5](packet_5.md) | Complete (`e8b449d`, `27903cb`; soak fix regression-tested on `f2c90ab`) | 28, 29 | Ran 2026-11-06: loss reproduced at 20 ms and placed after UART FIFO acceptance; attribution needs a GPIO43 capture |
| [6](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/bench_closure_18_33/6_pdo_measurement.md) PDO measurement | [packet_6](packet_6.md) | Complete, with recorded deviations; runner fixes P1-P5 | 18, 29 | Ran 2026-11-06, both specimens ([report](../2026-11-06_pdo_stream.md)); NMT boundary rerun on `f2c90ab` ([record](packet_6.md#nmt-boundary-rerun-2026-11-06-1616z)) |
| [7](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/bench_closure_18_33/7_typed_pdo_subset.md) Typed PDO subset | [packet_7](packet_7.md) | Complete (`f2c90ab`; replay record in the next commit) | 18 stays Partial | Replayed once on node 2 in both directions on `f2c90ab` |
| [8](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/bench_closure_18_33/8_motion_stop_campaign.md) Motion and stop campaign | [packet_8](packet_8.md) | Complete (`18d6c2a` host part; campaigns 2026-11-09 on `18d6c2a` and `627bb42`) | 29, 31-33 stay Partial | Attended campaign 2026-11-09 on `18d6c2a`: node 1 relative -100, node 2 base `ACTUAL`, HALT and quick stop from `005F`. The quick stop from a moving `005F` and node 2's production move followed ([round 4](../2026-11-09_bench_r4.md)); the two-session heap regression is fixed (`757f1cd`) |

## Remote CI

| Commit | Content | Result |
| --- | --- | --- |
| `eccba4b` | Packet 1 | Passed |
| `311b682` | Packet 6 | Passed |
| `e8b449d` | Packet 5, part 1 | Passed |
| `5a664f1` | Packet 2 | Passed |
| `27903cb` | Packet 5, part 2 | Passed |
| `4df97bc`, `f2c90ab`, `5690ecf` | Packets 3 and 7, bench round record | **Failed**, ESP-IDF job only: packet 3's exact checkout-input check counted the SDK, which CI installs inside the checkout (`.build/esp-idf`); local gates, with the SDK outside, passed |
| `980982a` | First checker fix | **Failed**: the shared images passed; the isolated component gate's forbidden-input check still counted the SDK |
| `f28035b` | Second checker fix | Passed, every job |
| `a6e002d` | CI record | Passed |
| `1805a77`, `1abb6aa` | Packet 4 and its smoke record | Passed |
| `3353ed2`, `a04777e` | Smoke runner EN reset; packet 3 smoke record and packet 8 baseline | Passed |
| `18d6c2a`, `b35849d` | Packet 8 host part and campaign record | Passed |
| `757f1cd` | Bench integration of prompts 35 to 38 | Passed |
| `f10fd05` | Unattended bench round record | **Failed**: the repository check found a report link to a misnamed evidence directory |
| `ed8e86d` | Link fix | Passed |
| `627bb42` | Heartbeat commissioning fix (backlog S14) | **Failed**, full gcc ASan job only: the build step exceeded the verifier's 240 s bound at [211/252]. The same library and test code passed on `374ad13`; that step took 165 to 211 s on the passing runs |
| `374ad13`, `316d79b` | Hardware refusal record; attended round 4 record | Passed |
| `28bea3d` | Attended velocity experiment scope (prompt 35) | Passed |
| `061aa6f` | Verifier build-step bound raised to 600 s (a hang guard, not a budget) | Passed; the gcc build step took 182 s |
| `9736e65` | CI and prompt 35-38 record | Passed |
| `9e98ffb` | Native replays of the 2026-11-09 measurements | **Failed**, documentation step of both full jobs: Doxygen could not resolve two in-page heading anchors added to `docs/commissioning.md` (it makes no GitHub-style heading ids); build, contracts and package passed |
| `4247e59` | Anchor fix: plain section references | Passed, every job |
| `4f15ac9` | Bench round 5 record (velocity run, backlog S16) | Passed |
| `d96b646` | Bench session close and per-channel grants (S15) | Passed, every job |
| `f8c4b31` | Velocity stop after an unconfirmed final enable (S16) | Passed |
| `faffa22` | Bench fallback quick stop and runner alert (S16) | Passed |
| `81fc89e` | Bench round 6 record | Passed |
| `a3c5fa4` | Final-enable report window (S17) | Passed |

## Originals: what exists and what is missing

Each row names existing public behavior, then what is missing by kind and who owns it. Prompts 23-26 are delivered and are exercised only as dependencies. A "Partial" status is not itself a missing implementation.

| Original | Existing public behavior | Missing software | Missing device fact | Missing instrument or observation | Owner |
| --- | --- | --- | --- | --- | --- |
| 18 PDO remapping | Fixed TPDO1 map 3 to map 2 lifecycle and the `EVENT_TIMER` `1800:05` raw 0/100 transition (`prepareTpdo1Configuration`, `nextPdoConfiguration`, `notePdoConfigurationTransmission`, `advancePdoConfiguration`, `getTpdo1Configuration`; packet 7); prompt 17's map validation and decoding; bench PDO tools (`N`, `P`, `R`, `W`, `E`) | Broader remapping; commissioning and CLI integration | Inhibit semantics, types other than 255, change-driven sending, valid-bit and persistence behavior, RPDO effects | Hardware-timestamping listen-only observer for exact periods and retirement; a moving source for change-driven tests | Packets 6, 7; prompts 38, 41 |
| 19 Typed reads | Typed read groups, `IdentityWidths::MEASURED_U8`, `CountWidths::MEASURED_U16` for `607D:00`/`60FE:00` | None found (packet 1 verifies) | Q20 read effects for rows outside the DEC-1 accepted list | Manufacturer statement or an observed-effect experiment | Q20 gate; packet 1 |
| 20 Driver settings | Typed reads; `2202` codes 0 and 1 with readback, run on both specimens (trials 604-607) | `2200`, `2201`, `607D`, `6060` setters, deliberately gated | `2202` enforcement, `2201` range and effect, `2200` meaning, `607D` domain and basis | Independent shaft observation; travel protection for a limit test | Later prompts or manufacturer evidence |
| 21 I/O settings | Typed I/O reads; DI function and polarity writes, run on node 1 (trial 403); full `60FE` readback (608, 609) | DO and filter setters, deliberately gated | DO address and function conflict, output truth table, filter domain | Meters on DO0..2 with DOCOM at 0 V; a filter stimulus | Handoff packet 13 P4 (operator) |
| 22 Tuning | 33 typed reads (2502..2520 read on both specimens); `2500` setter, host-tested | Setters for the other 32 rows, deliberately gated | Domains and effects of every tuning row | Phase-current probe and motor rating for `2500` | Handoff packet 14 T1/T2 |
| 27 TWAI adapter | Adapter, SDK evidence, bounded receive times | Explicit passive capture mode | TWAI questions 1, 4, 6; physical TX retirement (Q18) | Verified independent listen-only observer | Packets 3, 4; prompt 47 |
| 28 Firmware examples | S3 firmware; S2 special bench application; shared S2 IDF builds, target pin policy, application-owned silent control (packet 3) | Arduino S2: blocked by the pinned package's UART0 console | None | The S2 smoke check; GPIO18 and TXD levels across reset | Packet 3 |
| 29 Device evidence | Typed and raw collectors, bench routes, soaks, PDO sessions, console-loss characterization | Independent console capture comparison; passive capture | Where console bytes are lost | Independent UART capture at GPIO43 | Packets 4, 5, 6, 8 |
| 30 Enable and release | Gated enable, run on both specimens; documentary decoder | Release API: no reviewed transition | Release transition and its consequences | Independent shaft or torque observation | Outside this continuation |
| 31 Stop operations | HALT and quick stop operations; quick-stop standstill rule; run from `000F`, `010F`, `001F`, moving and no-predecessor states | None found | Velocity and homing stops. Stops from `005F` measured on one firmware: HALT from a moving `005F` (832), quick stop from a moving `005F` (1109, releases the drive: `6041=4050`, `2100=0014`) and from a stationary `005F` (833) | None for drive-report cases | Prompts 35, 36 |
| 32 Fault and reference | Alarm clear and counter zero through `AxisSession`; counter zero ran once on node 2 | None found | An alarm clear on a naturally present alarm | A naturally present alarm | Waits for a natural alarm; packet 8 for counter cases only if justified |
| 33 Finite position | Absolute and relative lifecycles; both nodes' relative base `ACTUAL` (409, 830); negative relative move (825); moves run on both nodes; `validateMoveAdmission`; the drive-fault fence (`faultBlocked`) | None found after packet 2; a fault reported after the move ended sets no fence | None for drive-report cases on this firmware: node 2's base `ACTUAL` (828 to 830, production move 1110), a negative relative move (825) and stops from `005F` (832, 833, 1109) were measured on 2026-11-09; other firmware and related models need their own evidence | None for drive-report cases | Packets 2, 8 (done) |

## Sibling audit

Recorded by the continuation's authoring pass and unchanged at execution start (HEAD and clean state checked 2026-11-06): MotorControl-RS `cd27b12`, FieldCore-node `5ad9292d`, ADS1115 `d613a13`, INA228 `73f9548`, BME280 `48b8214`, MB85RC `1a45e88`; RV3032-C7 `1b74184`, all clean. Each packet report names the seams it read and the behavior it adopted or rejected.
