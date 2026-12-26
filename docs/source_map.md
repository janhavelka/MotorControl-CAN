# Live source and responsibility map

## Switch-ready limits and input settings (prompt 77)

`MotionLimits.h/.cpp` joins typed DI, `2101`, raw `60FD` and software-limit
facts for the installed profile. `InputSettings.h/.cpp` adds a same-axis
DI snapshot and one-field edits to the ordinary settings boundary. The shared
`ProbeMotion` and console supply declared wiring and guard settings.
`BenchRoute` and `scripts/s2_bench.py` implement the explicit protocol 18 trials.

## Extension qualification diagnostics (prompt 54)

| Responsibility | Implementation | Actual check / boundary |
| --- | --- | --- |
| Finite SYNC processing metrics | `examples/common/ProbeSync.{h,cpp}`, cached `sync timing` and `sync latency` in `ProbeConsole.cpp`, application SYNC turns (`ProbeConsole::serviceSync`) | `test/probe_sync_console_test.cpp`, `test/firmware_probe_test.cpp`; owner handoff times, not wire timestamps |
| Compact raw receive capture | `examples/s2_bench/PdoWatch.{h,cpp}`, `scripts/sync_watch.py` | Native compact producer plus `test/sync_watch_test.py`; CRC, bounds and explicit loss accounting |
| Explicit moving NMT experiment | `examples/s2_bench/BenchRouteNmt.{h,cpp}`, existing `BenchRoute` | Actual native route transcripts and `scripts/s2_evidence.py`; one owner, original velocity/stop deadlines |
| Raw diagnostic identity continuity | `PdoExperiment::reserveRawExperimentIds`, S2 command dispatch | Real raw/PDO native test and live campaign continuation; no reset of accepted producer history |

The [prompt 54 report](reports/prompt_54.md) owns qualification results and
unavailable measurements. These tools do not supply a second service engine.

## User/package entry points (prompt 49)

| Responsibility | Declaration / implementation | Caller / check |
| --- | --- | --- |
| Offline install and exact preparation | Root README `main.cpp` / `Axis.cpp::preparePosition` | `test/package_test.py` compiles the actual exported README blocks against a relocated install |
| Read, move and stop example | `Reads.h`, `Position.h`, `Actions.h` | `examples/position_preview/main.cpp`, native CTest and independent installed build; supplied fake events only |
| Numeric object metadata | Generated `Types.h` / `Objects.h`; `scripts/generate_lichuan_objects.py` | `test/objects_test.cpp`, read contracts and freshness; development ownership stays in the ledger |
| Core package boundary | `library.json`, root CMake / `scripts/export_package.py` | Actual ZIP/PlatformIO contents, local-link checks, independent consumers; no adapter, vendor material or tools exported |
| Candidate support and migration | [Candidate notes](releases/0.1.0.md) | [Report49](reports/prompt_49.md) and [source audit](reports/prompt_49_sources.json); no release publication |

The [documentation index](README.md) gives the current user reading order.
Entries below retain earlier implementation and evidence ownership.

## Failure and load evidence (prompt 48)

- [Campaign report](reports/prompt_48.md), [source decisions](bench/20261115-p48/source_review.json)
  and [plan](bench/20261115-p48/plan.json): exact image, sibling seams,
  finite workload and physical limits.
- `examples/s2_bench/Soak.cpp::finishPhases` emits final measurements;
  `scripts/s2_evidence.py::SoakChecker` validates duration, explicit-stop boundary,
  both-node final summaries and settlement; `scripts/s2_evidence_test.py`
  mutates retained firmware records. `s2_soak_test.py` exercises the live runner
  against a fake backend. These changes own no new installed API.
- [Experiment-local host-pause helper](bench/20261115-p48/host_pause.py) and its
  fake-backend tests retain a single explicit read workload with no reconnect.

## Finite hardware evidence (prompt 47)

- [Campaign record](bench/20261115-p47/README.md) and
  [stage report](reports/prompt_47.md): image, fixture, source audit, failed
  captures, repeat checks and physical qualification limits.
- [ProbeConsole](../examples/common/ProbeConsole.cpp): bounded diagnostic copies
  and FIFO tail counts; [native tests](../test/probe_device_console_test.cpp)
  exercise blocked output, overflow, reply capacity and complete copied tails.
- [Python Console](../scripts/bench_probe.py) and
  [session owner](../scripts/bench_session.py): explicit trace requests, retained
  loss counters and finite tail capture; [tests](../test/bench_session_test.py)
  cover delayed bytes, deadlines and primary/cleanup failure retention.
- [S2 evidence](../scripts/s2_evidence.py): exact running-image comparison,
  with only the optional SDK `v` prefix normalized on both sides.


## Independent consumers and contrasts (prompt 46)

- [FieldCore-like module](../examples/fieldcore_consumer/README.md): installed
  concrete preparation/next/advance and retained results; no FieldCore dependency.
- [Capabilities.h](../include/MotorControlCAN/Capabilities.h),
  [Native.h](../include/MotorControlCAN/Native.h) and
  [ActionOperation.h](../include/MotorControlCAN/ActionOperation.h): pure production
  value/validation owners for independent capabilities, ramp dimensions, widths
  and optional native response/completion.
- [Production contrast suite](../test/multidrive_contract_test.cpp): C1-C11,
  no proof dependency; [combined headers](../test/combined_contract_test.cpp)
  prevents proof/production type collisions.
- [Operation checker](../scripts/check_lichuan_operations.py) and
  [evidence map](reference/lichuan_operations.json): actual public functions,
  registrations, console bridges and Python plans against the single ledger.
  [Negative tests](../test/lichuan_operations_test.py) reject missing evidence.


The [prompt45 source audit](audit/PROMPT_45_SOURCES.md) refreshes common motion,
owner/health/parser and FieldCore result seams; its [integration report](reports/prompt_45.md)
maps failure scenarios to actual native/Python tests and retained counterexamples.

The [2026-11-15 runner audit](reports/prompt_44.md#follow-up-review) verifies client
correlation, bounded waits and failure-retaining evidence/session ownership.

Prompts40-44 implement one shared conditional console, bounded Python client and
finite campaigns. [The CLI contract](cli_contract.md)
owns grammar, exact JSONL, source gates and capacity; [the P42 source audit](audit/PROMPT_42_SOURCES.md)
records current RS and original vendor evidence. No device qualification is inferred
from a native fake or compile result.

## Python Console and evidence primitives (prompt 43)

[The runner guide](runners.md) owns exact offline/live invocation, dependencies,
client limits and evidence interpretation. The [source audit](audit/PROMPT_43_SOURCES.md)
records refreshed sibling runner responsibilities and the distinct CAN schema.

| Responsibility | Implementation / focused test | Boundary |
| --- | --- | --- |
| Stream framing, handshake, request/operation correlation and checked public commands | [bench_probe.py](../scripts/bench_probe.py); [CLI tests](../test/bench_probe_cli_test.py), [adversarial streams](../test/bench_console_adversarial_test.py) | One borrowed stream; explicit route/version; no replay, firmware epoch inference or implicit motion |
| Pure retained evidence projections | [_bench_evidence.py](../scripts/_bench_evidence.py); [summary tests](../test/bench_evidence_test.py) | Bounded owned JSON copies; exact values; caller-supplied evidence kind; no I/O or state inference |
| Client against the real native producer | [bench_console_native_test.py](../test/bench_console_native_test.py) | Probe/identity/state records and Q20 refusal from existing native fixtures; host testing only |
| Shared record schema | [console_jsonl.py](../scripts/console_jsonl.py); [producer transcript tests](../test/console_protocol_test.py) | Same schema validation as existing host tooling; no copied CAN driver |

## Finite Python campaigns and session ownership (prompt 44)

[The runner guide](runners.md) owns shared live arguments, supplied fixture
records, artifact paths and failure semantics. [The scenario catalogue](bench_scenarios.md)
owns finite commands and prerequisites. [The source audit](audit/PROMPT_44_SOURCES.md)
records refreshed sibling campaign behavior and rejected recovery assumptions.

| Responsibility | Implementation / focused test | Boundary |
| --- | --- | --- |
| Named plans, prerequisite validation and scenario-owned cleanup | [bench_scenarios.py](../scripts/bench_scenarios.py), [bench_motion.py](../scripts/bench_motion.py); [plan tests](../test/bench_campaign_plans_test.py) | Public CLI only; fixture declarations grant no native qualification; Q20 remains enforced |
| Position setup comparison | [bench_repeat.py](../scripts/bench_repeat.py); [campaign failure tests](../test/bench_campaign_adversarial_test.py) | 1..20 write/verify pairs and one stop; no arbitrary scenario, save, restore or replay |
| Port, Console and artifact lifetime | [bench_session.py](../scripts/bench_session.py); [session integration tests](../test/bench_session_test.py) | Reserve evidence before port access; scenario callback owns cleanup; bounded summary plus streamed log and deterministic report package |
| Command/cleanup evidence helpers | [bench_probe.py](../scripts/bench_probe.py); [campaign failure tests](../test/bench_campaign_adversarial_test.py) | Preserve primary, cleanup and uncertainty separately; disconnected/evidence-failed sessions send no new work |


## Motion console attachment (prompt42)

- `examples/common/MotionIntent.*`: explicit host speed/ramp/setup, simple coordinate
  policy and checked native-rpm intent, shared with direct application callers.
- `examples/common/ProbeMotion.*`: borrowed native prerequisites, one registered
  `AxisSession`, frozen ordinary projection and separately retained normal/fast stop
  components. It snapshots after the app turn; it does not service an owner again.
- `examples/common/ProbeConsoleMotion.cpp`: strict parsing and bounded formatting
  through that attachment; `ProbeConsoleText.h` shares the complete-record builder.
- `motion_intent_test`, `motion_console_test`, `probe_motion_actions_test` and the
  real Python JSONL transcript gate test arithmetic, payloads, retention and fakes.
  `firmware_sources.json` includes these same application sources in both SDK builds.

## Shared console and device application (prompts 40-41)

`ProbeDevice.h/.cpp` composes the existing DiscoveryScan/DeviceEvidence and cached
network storage; its pre-service hook withdraws stale-interface scans before the
owner runs. `ProbeSettings.h/.cpp` progresses concrete native settings through the
existing AxisSession, with exact beforeTransmit notices and explicit epoch follow.
`ProbeCommissioning.h/.cpp` composes the exact externally prepared heartbeat,
persistence and TPDO1 lifecycles, preserving original outcomes and exact grants.
`probe_device_console_test.cpp`, `probe_settings_app_test.cpp` and
`probe_commissioning_app_test.cpp` exercise actual
owner/fake wire paths, not console-only success stubs. Optional application files
remain excluded from installed core packages.


| Responsibility | Implementation / test | Boundary |
| --- | --- | --- |
| Grammar, inventory and complete JSONL formatting | [ProbeConsole.h](../examples/common/ProbeConsole.h), matching source; [console tests](../test/probe_console_test.cpp), [actual transcript checks](../test/console_protocol_test.py) | One local parser/inventory; typed application device routes, one receiver |
| Host facts and offline arithmetic | [ProbeAppLocal.cpp](../examples/common/ProbeAppLocal.cpp); [local API tests](../test/probe_app_local_test.cpp) | Public exact Axis/Units APIs; live selection unchanged, no fabricated reference |
| Native and firmware entries | [native_probe](../examples/native_probe/README.md), EspProbeMain.cpp, shared firmware source inventory | Same console sources; explicit smoke hooks retain input ownership; SDK-free core |

[The CLI contract](cli_contract.md) defines grammar, schema, capacities and gates.

## Persistence (prompt 39)

| Responsibility | Declaration / implementation | Actual caller / test | Boundary |
| --- | --- | --- | --- |
| Save/factory intent and reconciliation | [Persistence.h](../include/MotorControlCAN/profiles/lichuan_c/Persistence.h), [Persistence.cpp](../src/profiles/lichuan_c/Persistence.cpp) | [Owner and lifecycle tests](../test/persistence_test.cpp), installed consumer | One U16 write, immutable terminal, separate fresh observations and per-field survival; no restart API |
| Raw 2300 read | DriverSettings/Reads, DriverReads; reviewed ledger | [Driver tests](../test/driver_settings_test.cpp) | Exact U16, one-use Q20 review; no read-effect or durability inference |
| Recorded host re-application | [ConfigurationRestore.h](../examples/common/ConfigurationRestore.h), matching source | [Restore tests](../test/configuration_restore_test.cpp) | Original provenance plus existing three-field Settings engine; partial writes, no rollback or save |

## Measured records (prompt 58)

| Responsibility | Declaration / implementation | Actual caller / test | Boundary |
| --- | --- | --- | --- |
| Record types, one-line text codec, CRC-32 | [Records.h](../include/MotorControlCAN/profiles/lichuan_c/Records.h), [Records.cpp](../src/profiles/lichuan_c/Records.cpp) | [Codec tests](../test/records_test.cpp); the S2 bench's `routeLineCrc` | Pure validation and text only; no loading, binding, storage or gate opening |
| Record id, record-built evidence, request checks | Same header, [RecordChecks.cpp](../src/profiles/lichuan_c/RecordChecks.cpp) | [Check tests](../test/record_checks_test.cpp), [velocity window tests](../test/velocity_test.cpp) | Pure; checks run before the library's preparation, which keeps every limit |
| Load, use, show, drop per axis; bound records in the motion requests | [ProbeMotion.h](../examples/common/ProbeMotion.h), matching source, [SelectedAxis.h](../examples/common/SelectedAxis.h) | [Session tests](../test/probe_records_test.cpp) | Caller-owned RAM slots. Rebinding, configuration changes, boot-up and recovery invalidate the binding. |
| Console record commands and optional storage | [ProbeConsoleRecords.cpp](../examples/common/ProbeConsoleRecords.cpp), [record contract](cli_contract.md#measured-records-prompt-58) | [Console tests](../test/record_console_test.cpp) | Explicit save and restore use the application store. Local discard leaves stored bytes unchanged. |
| Reviewed records (deliverable 4) | [docs/records](records/): one canonical line per record and its review note | [Reviewed records test](../test/reviewed_records_test.cpp) decodes each line, checks every value and writes them (`--write DIR`) | Evidence only: the enable and relative position records open their routes when bound; the velocity record's `2201` is INFERRED, so it opens nothing |

## Communication commissioning (prompt 38)

| Responsibility | Declaration / implementation | Actual caller / test | Boundary |
| --- | --- | --- | --- |
| 89 typed read rows | [Communication.h](../include/MotorControlCAN/profiles/lichuan_c/Communication.h), [Communication.cpp](../src/profiles/lichuan_c/Communication.cpp), existing Reads plan | [Communication owner suite](../test/communication_test.cpp), isolated installed consumer | Complete raw records and mandatory one-use Q20 acquisition; no active-node/map proof |
| Conditional heartbeat write and confirmation | Same header, [HeartbeatCommunication.cpp](../src/profiles/lichuan_c/HeartbeatCommunication.cpp) | [Native owner caller](../test/heartbeat_communication_test.cpp) | Exact CL86-C raw 0→1000 with original evidence retained; no node/route/bitrate/persistence workflow |
| Firmware download handoff | FirmwareProbe::ownerTransport, AxisSession::ownsDownload and sameDownload; concrete RawEvidence/PdoExperiment/BenchRoute preflight | s2_bench/main/main.cpp dispatcher and four fake suites | Exact pending-work check and once-only notice before adapter enqueue; no second receiver or SDK-promotion guarantee |

## Explicit discovery (prompt 37)

- Installed inventory: `include/MotorControlCAN/Discovery.h` / `src/Discovery.cpp`;
  `getDiscoveryProfile/getDiscoveryCapabilities`, `test/discovery_test.cpp`.
- Minimal presence: `profiles/lichuan_c/Reads.h/.cpp::prepareProbe/checkProbe`;
  existing typed service matching, unknown read effects and atomic checked output.
- Finite application scan: `examples/common/DiscoveryScan.h/.cpp`, existing
  `ProbeApp` and `CanBusOwner`; `test/discovery_scan_test.cpp` and native
  `examples/discovery_preview`. No second receiver/node registry; findings are copies.
- [Commissioning](commissioning.md) owns slot/timeout/selection and duplicate limits.

## Fixed TPDO1 and observed NMT checkpoint

| Responsibility | Implementation / test | Evidence boundary |
| --- | --- | --- |
| TPDO1 configuration lifecycle | [PdoConfiguration.h](../include/MotorControlCAN/profiles/lichuan_c/PdoConfiguration.h), [implementation](../src/profiles/lichuan_c/PdoConfiguration.cpp), [tests](../test/pdo_configuration_test.cpp), [offline caller](../examples/pdo_configuration_preview/main.cpp) | Two transitions: the map3-to-map2 experiment (six writes) and the `1800:05` event timer raw 0/100 (one write); exact baseline, nine final reads, immutable deadline, retained steps and partial effects; no sample qualification |
| Explicit experiment caller | [PdoExperiment.cpp](../examples/s2_bench/PdoExperiment.cpp), [tests](../test/pdo_experiment_test.cpp) | Same owner/SDO engine, copied exact grants, no rollback/retry |
| Addressed NMT and bounds | [owner](../adapters/owner/CanBusOwner.cpp), [NMT](../adapters/canopennode/Nmt.cpp), [driver proof](adapters/twai_receive_time.md), [interval tests](../test/network_receive_time_test.cpp), [owner tests](../test/nmt_owner_test.cpp) | Tagged TX retirement and conservative receive interval; no exact-arrival claim |
| Post-cycle/readiness acquisition | [RawEvidence.cpp](../examples/s2_bench/RawEvidence.cpp), [S2 controls](../examples/s2_bench/README.md) | 26 baseline plus 30 readiness uploads/node; one-cycle map/heartbeat reversion, 607A/60FF reads equal to EDS defaults and mode0; no motion controller |
| Specimen observation | [checkpoint](reports/2026-11-02_nmt_pdo_checkpoint.md), [raw TPDO trace](bench/20261102-nmt-pdo-tpdo1/rx.txt) | Node1 fixed map2 readback only; broader firmware/settings/persistence/samples remain gated |

| Responsibility | Declaration / implementation | Real caller / test | Boundary |
| --- | --- | --- | --- |
| Shared private evidence | [SdoEvidence.h](../src/canopen/SdoEvidence.h), [ProfileEvidence.h](../src/profiles/lichuan_c/ProfileEvidence.h) | Reads, settings, actions, PDO configuration; [tests](../test/sdo_evidence_test.cpp) | Free functions only; not installed, so adapters and examples keep their own copies. Not admission or completion evidence |
| Read group plans | [ReadPlan.h](../src/profiles/lichuan_c/ReadPlan.h), [DriverReads.cpp](../src/profiles/lichuan_c/DriverReads.cpp), [Tuning.cpp](../src/profiles/lichuan_c/Tuning.cpp) | Settings shape checks, `reads`, `driver_settings`, `io_settings` and `tuning` suites | One table row per group; each getter keeps its own field mapping and native unknowns |
| Native position and angle preparation | `include/MotorControlCAN/profiles/lichuan_c/Position.h`; `src/profiles/lichuan_c/Position.cpp`; `Axis.h` / `Axis.cpp` | `examples/position_preview/main.cpp`, `examples/angle_preview/main.cpp`; `test/position_parameters_test.cpp`, `test/move_angle_test.cpp`, C1 `multidrive_contract_test.cpp`; installed consumer | Common exact path/tie/frame conversion feeds the same finite setup/trigger/completion context; no alternate engine or inferred scale/firmware permission |

## Fault and counter actions (prompt 32)

| Responsibility | Implementation | Caller/test | Boundary |
| --- | --- | --- | --- |
| Explicit clear / zero lifecycle | Existing [Actions.h](../include/MotorControlCAN/profiles/lichuan_c/Actions.h) and [Actions.cpp](../src/profiles/lichuan_c/Actions.cpp) | [Real-owner reference-action suite](../test/reference_action_test.cpp), [installed consumer](../test/installed_consumer/main.cpp) | Ordered 2301 1/0 or 2302 0/1/0; individual retained terminals and new typed reports |
| Counter coordinate withdrawal | Axis-aware transmission notice, existing [Axis.cpp](../src/Axis.cpp) and owner `advanceConfiguration` | Same suite: stale target/cache/reference and exact one epoch advance | No origin/home publication; failure cannot roll back withdrawn confidence |

## Conditional stops (prompt 31)

| Responsibility | Implementation | Caller/test | Boundary |
| --- | --- | --- | --- |
| Native stop lifecycle and retained outcomes | [Actions.h](../include/MotorControlCAN/profiles/lichuan_c/Actions.h), [Actions.cpp](../src/profiles/lichuan_c/Actions.cpp), [common evidence](../include/MotorControlCAN/ActionOperation.h) | [Real-owner fake suite](../test/stop_action_test.cpp), [installed consumer](../test/installed_consumer/main.cpp) | One 010F/000B write from evidenced000F; typed fresh observation cycles; no generic firmware/physical qualification |
| Urgent interruption and retirement | Existing [CanBusOwner](../adapters/owner/CanBusOwner.h) | Same stop suite and [handoff contract](stop_actions.md) | Cancel each old request, retain results, use newer operation; quarantine persists |

## Documentary drive-state interpretation (prompt 30)

| Responsibility | Declaration / implementation | Caller / focused test | Boundary |
| --- | --- | --- | --- |
| Checked source-specific interpretation | [State.h](../include/MotorControlCAN/profiles/lichuan_c/State.h), [State.cpp](../src/profiles/lichuan_c/State.cpp) | [Native preview](../examples/reads_preview/main.cpp), [owner-path tests](../test/drive_state_test.cpp), [installed consumer](../test/installed_consumer/main.cpp) | Reuses `getStateBlock` validity; preserves all five fields/times, unknown meanings and disagreement; no firmware qualification |
| Enable/release transitions | [Reviewed source and transition table](drive_actions.md), [stage report](reports/prompt_30.md) | [Enable](../test/enable_action_test.cpp) and [release](../test/release_action_test.cpp) through the owner | `prepareEnable` and `prepareRelease` require the applicable identity and state evidence. The measured release table does not establish standstill. |

For the connected custom board, [the intake report](reports/2026-11-02_s2_bench_intake.md)
maps actual EasyEDA schematic/PCB nets, USB identity and S2/P4 core compile
evidence to the [firmware boundary](firmware_examples.md). These are fixture and
platform facts, not installed drive operations or motion qualification.

| S2 connection responsibility | Implementation / check | Evidence boundary |
| --- | --- | --- |
| UART/core-0/TWAI board port | [Platform](../examples/common/EspProbePlatform.cpp), [S2 platform tests](../test/esp_s2_probe_platform_test.cpp), [retirement proof](adapters/twai_esp32s2.md) | IDF 5.5.5; UART0 TX43/RX44, same owner; no core SDK dependency |
| Finite raw upload collection | [RawEvidence](../examples/s2_bench/RawEvidence.cpp), [owner-path tests](../test/raw_evidence_test.cpp), [one-use service grants](canopen_services.md#one-use-experimental-upload-grants) | Server-indicated bounded bytes and unknown effects; no typed/production qualification |
| Explicit fixture controls and serial retention | [Bench entry](../examples/s2_bench/main/main.cpp), [runner](../scripts/s2_bench.py), [bench guide](../examples/s2_bench/README.md) | Silent startup; controls 3/4 acquire one finite plan per node without drive writes/retry |
| Earlier two-node connection exchange | [Live report](reports/2026-11-02_s2_live_connection.md), [node 1](bench/20261102-s2-raw-fixed-node1/rx.txt), [node 2](bench/20261102-s2-raw-fixed-node2/rx.txt) | 20 successful uploads per node; observed widths differ from EDS; no PDO mutation or motor qualification |

Audited 2026-10-28 for [prompt 1](reports/prompt_1.md). This is navigation to
current declarations, implementation, real callers and focused tests, not a
directory dump. The original sibling audit remains below; production additions
and their actual callers/tests are recorded in the migration tables. Exact revisions and clean-tree
observations are in [the input record](reports/prompt_1_inputs.json).

Source paths below are relative to the sibling `Projects/` directory. They are
written as code so a standalone clone does not require sibling checkouts merely
to validate its documentation. The audit checks their existence locally.
Target paths are relative to MotorControl-CAN and are **planned**, unless the
row links an existing implementation or documentation file. The numbered prompt owns
implementation and tests; no new public header is created by this audit.

Prompt 6 refreshed the relevant live seams in the
[source review](reports/prompt_6_source_review.md), with no sibling revision or
dirty-state delta. Its concrete proof navigation is separate from planned paths:

| Responsibility | Actual declaration/implementation | Actual caller/test | Migration |
| --- | --- | --- | --- |
| Installed status/identity/frame | [Public headers](../include/MotorControlCAN/MotorControlCAN.h), [Endpoint.cpp](../src/Endpoint.cpp), [Frame.cpp](../src/can/Frame.cpp) | [core_test.cpp](../test/core_test.cpp), [installed consumer](../test/installed_consumer/main.cpp) | 7/9/11 complete the current pure status/frame boundary |
| Prototype units and typed profile contexts | [Contracts.h](../experiments/api_ownership/Contracts.h), [Operations.h](../experiments/api_ownership/Operations.h), [Operations.cpp](../experiments/api_ownership/Operations.cpp) | [api_ownership_test.cpp](../test/api_ownership_test.cpp), [multidrive_contract_test.cpp](../test/multidrive_contract_test.cpp) | Synthetic profile stays test-only; 9/10 replaced prototype math with production Units/Axis; 19/33 implement real operations |
| Physical owner/table | [CanBusOwner.h](../experiments/api_ownership/CanBusOwner.h), [CanBusOwner.cpp](../experiments/api_ownership/CanBusOwner.cpp) | Native main above | 13/15/23 extend the same table/client boundary; 27 implements the checked controller boundary |
| Build/package | [Root CMake](../CMakeLists.txt), [manifest](../library.json), [version helper](../scripts/generate_version.py) | [Registered tests](../test/CMakeLists.txt), [package contract](../test/package_test.py), [version contract](../test/version_test.py) | 7 complete; [verifier](../scripts/verify.py), [checker](../scripts/check_repository.py), [workflow](../.github/workflows/verify.yml) and [Doxyfile](../Doxyfile) implement prompt 8 gates |

## TWAI transport (prompt 27)

| Responsibility | Declaration / implementation | Caller and focused check | Deliberate boundary |
| --- | --- | --- | --- |
| Copied transport queue, TX evidence and explicit retirement | [TwaiAdapter.h](../adapters/twai/TwaiAdapter.h), [TwaiAdapter.cpp](../adapters/twai/TwaiAdapter.cpp) | [Real owner fake integration](../test/twai_adapter_test.cpp) | `CHANNELS + 2` shared CANopen TX slots and separate raw slots. RX precedes promotion. One SDK frame can be active. |
| Pinned SDK callbacks, Classical framing and node destruction | [IdfTwaiDriver.h](../adapters/twai/IdfTwaiDriver.h), [IdfTwaiDriver.cpp](../adapters/twai/IdfTwaiDriver.cpp) | [Actual shim with SDK fakes](../test/twai_driver_test.cpp), [SDK compile target](../test/twai_sdk_compile/main/CMakeLists.txt), [compile command](../scripts/check_twai_sdk.py) | Reviewed S2/S3 IDF 5.5.5; one SDK active frame; ISR copies into internal RAM, no routing; old node never restarted |

[SDK source hashes/evidence](adapters/twai_sdk.md) and [stage report](reports/prompt_27.md)
record scope, sibling revisions and measured capacities. Firmware entry points
are now integrated below; hardware behavior remains unqualified.

The [27/28 audit](reports/prompt_28.md#follow-up-review) traces the final captured-RX
handoff, GPIO bounds, owner-time invalidation and shared SDK checker corrections
to the same driver/adapter and focused tests above.

## Shared firmware (prompt 28)

| Responsibility | Declaration / implementation | Caller / focused check | Boundary |
| --- | --- | --- | --- |
| Shared controller/application assembly | [FirmwareProbe.h](../examples/common/FirmwareProbe.h), [implementation](../examples/common/FirmwareProbe.cpp) | [Firmware fake integration](../test/firmware_probe_test.cpp), common owner task | Borrows sole service store; explicit configuration, owner-first service and clock-fault retirement |
| USB/UART/time callbacks | [EspProbePlatform.h](../examples/common/EspProbePlatform.h), [implementation](../examples/common/EspProbePlatform.cpp) | [S3 SDK fakes](../test/esp_probe_platform_test.cpp), [S2 SDK fakes](../test/esp_s2_probe_platform_test.cpp) | Same-task/core single-byte I/O; S2 exclusive UART0, S3 USB; signed 64-bit time, retained errors |
| Pinned startup / board configuration | [EspProbeMain.h](../examples/common/EspProbeMain.h), [implementation](../examples/common/EspProbeMain.cpp), [FirmwareBoard.h](../examples/common/FirmwareBoard.h) | [Arduino entry](../examples/probe_cli/main.cpp), [IDF entry](../examples/probe_idf/main/main.cpp) | One internal task. Compile fixtures disable CAN. Configured boards default to `INACTIVE` and can opt into [checked startup](firmware_examples.md#checked-startup-application-settings-and-reset-history). |
| Transceiver silent input | [EspTransceiverPin.h](../examples/common/EspTransceiverPin.h), [implementation](../examples/common/EspTransceiverPin.cpp) | [S2 SDK fakes](../test/esp_s2_probe_platform_test.cpp), [firmware fake integration](../test/firmware_probe_test.cpp) | Application-owned GPIO; latches the level before enabling the output; reports the requested level only |
| Test-only smoke hook | [FirmwareSmoke.h](../examples/common/FirmwareSmoke.h), [implementation](../examples/common/FirmwareSmoke.cpp) | [smoke runner](../scripts/s2_smoke.py), [firmware fake integration](../test/firmware_probe_test.cpp) | Only with `CONFIG_MOTORCONTROLCAN_SMOKE_HOOK`; one `G` starts the controller and reads identity on two nodes; no parser |
| Actual source/link proof | [Shared source inventory](../examples/common/firmware_sources.json), [build checker](../scripts/check_firmware.py) | [Negative build-checker tests](../test/firmware_build_test.py), [CI](../.github/workflows/verify.yml) | Arduino/S3 IDF/shared S2 IDF/OPTAK smoke/S2 bench/isolated component builds; exact checkout inputs, target, compiler and reviewed `sdkconfig` values; Arduino S2 blocked by the console guard |
| Portable IDF component | [Root component registration](../CMakeLists.txt) | [Isolated consumer](../test/idf_consumer/README.md) | Staged core only; no shared app/SDK headers in core includes |

[The firmware guide](firmware_examples.md) owns configuration, capacity and timing
semantics; [report 28](reports/prompt_28.md) records actual builds and limitations.

## Device evidence readiness (prompt 29)

| Responsibility | Declaration / implementation | Caller / focused check | Boundary |
| --- | --- | --- | --- |
| Explicit typed acquisition and retained record | [DeviceEvidence.h](../examples/common/DeviceEvidence.h), [implementation](../examples/common/DeviceEvidence.cpp) | [Offline finite procedure](../examples/device_evidence/main.cpp), [harness tests](../test/device_evidence_test.cpp) | Existing typed identity/configuration/state path; up to 15 full terminals and 64 diagnostic copies, no protocol engine or parser |
| State blocks and local read withdrawal | [ProbeApp.h](../examples/common/ProbeApp.h), [implementation](../examples/common/ProbeApp.cpp) | Collector above, existing [application tests](../test/probe_app_test.cpp) | `requestState/getStateBlock/cancelRead`; cancellation does not stop a motor or resolve unknown effects |
| Firmware collection | [FirmwareProbe.h](../examples/common/FirmwareProbe.h), [implementation](../examples/common/FirmwareProbe.cpp) | [Actual assembly tests](../test/firmware_probe_test.cpp), shared Arduino/IDF source inventory above | `evidence()` remains DEVICE; service collects automatically after ordinary application/transport work; clock fault interrupts without replay |
| Evidence-loss classification | [CanBusOwner.h](../adapters/owner/CanBusOwner.h), [owner implementation](../adapters/owner/CanBusOwner.cpp), [diagnostics](../adapters/owner/CanBusDiagnostics.cpp) | Harness and owner tests | `Stats::rxLost` counts reported missing frames separately from retained rejected ingress; collector retains loss, statistics and resource snapshots |
| Source conflicts and live prerequisites | [Conflict gates](device_conflicts.md), [bench record](hardware_bench.md) | [Original source manifest](reference/SOURCES.json), [reviewed ledger](reference/lichuan_objects.json) | No source ambiguity, Q20 permission or physical capability is inferred from a matched fake reply |

The [native guide](native_application.md#finite-acquisition-collector) owns service
order and collection lifetime. The [example README](../examples/device_evidence/README.md)
owns runnable commands and output interpretation. State-changing experiments and
live acquisition remain gated; firmware build success is separate evidence.

## Typed raw reads (prompt 19)

Prompt 26 layers the [shared native application](native_application.md) over these
public reads. The [ProbeApp declaration](../examples/common/ProbeApp.h) and
[implementation](../examples/common/ProbeApp.cpp) own selection and explicit
typed stepping. [ProbePlatform](../examples/common/ProbePlatform.h) and its
[implementation](../examples/common/ProbePlatform.cpp) own bounded byte/time
facilities without a CAN receiver. The [native caller](../examples/native_probe/main.cpp)
and [focused integration suite](../test/probe_app_test.cpp) use the existing owner;
[FakeTransport](../examples/native_probe/FakeTransport.cpp) only supplies synthetic
frames. The existing [units preview](../examples/units_preview/main.cpp) remains
the offline exact-target caller. The [package contract](../test/package_test.py)
copies these applications outside the checkout and compiles against installed
public headers/library only; no sibling/SDK/private core dependency is introduced.

Prompt 20 adds [DriverSettings.h](../include/MotorControlCAN/profiles/lichuan_c/DriverSettings.h)
and three fixed plans in the same [read implementation](../src/profiles/lichuan_c/Reads.cpp).
[Driver tests](../test/driver_settings_test.cpp), the
[offline caller](../examples/driver_settings_preview/main.cpp) and isolated
installed consumer use the actual public wrappers. Matching, deadlines, epochs
and failed-output rules are shared with prompt 19; no second service engine is
introduced. The [group guide](driver_settings.md) owns units and write gates.

Prompt 21 adds [IoSettings.h](../include/MotorControlCAN/profiles/lichuan_c/IoSettings.h)
and four fixed I/O plans in the same read implementation. The
[23-row suite](../test/io_settings_test.cpp), [offline caller](../examples/io_settings_preview/main.cpp)
and isolated consumer exercise `getIo` through the existing driver lifecycle.
RS `DriverSettings.cpp` and its `io_test.cpp` are the naming/caller evidence;
[I/O guidance](io_settings.md) separates exact raw words, documentary DI labels
and still-gated writes/actions. No new receiver or service engine appears.

| Responsibility | Actual declaration/implementation | Actual caller/test | Boundary |
| --- | --- | --- | --- |
| Typed lifecycle and getters | [Common read phases](../include/MotorControlCAN/ReadOperation.h), [profile API](../include/MotorControlCAN/profiles/lichuan_c/Reads.h), [implementation](../src/profiles/lichuan_c/Reads.cpp) | [Independent fake-owner tests](../test/reads_test.cpp), [compiled preview](../examples/reads_preview/main.cpp), isolated installed consumer | 30 raw rows; unknown model/status/scale/effects preserved. Non-consuming probe remains Q20 gated. |
| Shared PDO evidence | [Installed PdoState.h](../include/MotorControlCAN/canopen/PdoState.h), [freshness](../src/canopen/PdoState.cpp), [route comparison/decoder](../src/canopen/Pdo.cpp) | Existing owner routing and read projection tests | Same bounded owner record forwarded by the adapter; no second node/map table or installed stack dependency. |

## RS naming, motion and application ownership

| Responsibility | Current declaration | Implementation | Real caller | Focused test | Planned target / owner / deliberate CAN difference |
| --- | --- | --- | --- | --- | --- |
| Call status | `MotorControl-RS/include/MotorControlRS/Status.h` | Same header: `Status`, free `Ok()`, `errToString()`, `isOk()` and explicit bool | `MotorControl-RS/examples/units_preview/main.cpp` | `MotorControl-RS/test/units_test.cpp` | `include/MotorControlCAN/Status.h`; 9. Keep names, static message lifetime and signed detail; omit RTU CRC/exception, retain raw unsigned SDO abort separately |
| Exact units and axis/reference/configuration | `MotorControl-RS/include/MotorControlRS/Units.h`; `MotorControl-RS/include/MotorControlRS/Axis.h` | `MotorControl-RS/src/Units.cpp`; `MotorControl-RS/src/Axis.cpp` | `MotorControl-RS/examples/probe_cli/ProbeApp.cpp`; units preview above | `MotorControl-RS/test/axis_test.cpp`; units test above | Common units/axis headers and source; 9-10. Logical identity, exact rational arithmetic and generation checks; no mandatory step geometry or native RPM width |
| Typed reads | `MotorControl-RS/include/MotorControlRS/ReadOperation.h`; `MotorControl-RS/include/MotorControlRS/profiles/ess_rs/Reads.h` | `MotorControl-RS/src/profiles/ess_rs/Reads.cpp` | `MotorControl-RS/examples/probe_cli/ProbeApp.cpp` | `MotorControl-RS/test/reads_test.cpp` | `profiles/lichuan_c/Reads.*`; 19. `prepareIdentity/Config/State`, `nextRead/advanceRead`, context `state/outcome/status` and checked `getIdentity/Config/StateBlock`; replace register/serial facts with reviewed objects/services |
| Actions and independent execution/completion evidence | `MotorControl-RS/include/MotorControlRS/ActionOperation.h`; `MotorControl-RS/include/MotorControlRS/profiles/ess_rs/Actions.h` | `MotorControl-RS/src/profiles/ess_rs/Actions.cpp` | `MotorControl-RS/examples/probe_cli/ProbeApp.cpp` | `MotorControl-RS/test/actions_test.cpp` | Concrete action contexts; 30-32. Keep `prepareEnable/Release/ClearAlarm/Stop`, `nextAction/advanceAction` and context `state/outcome/execution/completion/status`; require Lichuan transition evidence |
| Position/angle | `MotorControl-RS/include/MotorControlRS/profiles/ess_rs/Position.h` | `MotorControl-RS/src/profiles/ess_rs/Position.cpp` | `MotorControl-RS/examples/probe_cli/ProbeApp.cpp` | `MotorControl-RS/test/position_test.cpp`; `MotorControl-RS/test/position_command_test.cpp`; `MotorControl-RS/test/move_app_test.cpp` | Profile position and common angle integration; 33-34. `prepareMoveAbsolute/Relative/Angle`, `nextMove/advanceMove`; explicit new completion evidence, no copied ESS masks/widths |
| Finite velocity | `MotorControl-RS/include/MotorControlRS/profiles/ess_rs/Velocity.h` | `MotorControl-RS/src/profiles/ess_rs/Velocity.cpp` | `MotorControl-RS/examples/probe_cli/ProbeApp.cpp` | `MotorControl-RS/test/velocity_test.cpp` | [Velocity.h](../include/MotorControlCAN/profiles/lichuan_c/Velocity.h), [Velocity.cpp](../src/profiles/lichuan_c/Velocity.cpp), `AxisSession::requestVelocity`, `velocity_test` and `velocity_owner_test`; fixed preparation-time duration, retained stop obligation and primary failure. Firmware gate stays closed by default |
| Homing and checked reference | `MotorControl-RS/include/MotorControlRS/profiles/ess_rs/Homing.h` | `MotorControl-RS/src/profiles/ess_rs/Homing.cpp` | `MotorControl-RS/examples/probe_cli/ProbeApp.cpp` | `MotorControl-RS/test/homing_test.cpp` | [Homing.h](../include/MotorControlCAN/profiles/lichuan_c/Homing.h), [Homing.cpp](../src/profiles/lichuan_c/Homing.cpp), `homing_test`, `homing_owner_test`; checked method/firmware/input/reference gates and real owner. See [prompt 36](reports/prompt_36.md) |
| Typed configuration groups | `MotorControl-RS/include/MotorControlRS/profiles/ess_rs/DriverSettings.h` | `MotorControl-RS/src/profiles/ess_rs/DriverSettings.cpp` | `MotorControl-RS/examples/probe_cli/ProbeApp.cpp` | `MotorControl-RS/test/driver_settings_test.cpp` | Reviewed driver/I/O/tuning groups; 20-22. Whole candidate validation, real native units and partial effects; no integer-writer substitute |
| Physical owner and retained results | `MotorControl-RS/examples/common/RtuBusOwner.h` | `MotorControl-RS/examples/common/RtuBusOwner.cpp` | `MotorControl-RS/examples/probe_cli/ProbeApp.cpp`; `MotorControl-RS/examples/probe_cli/MotionProfileApp.h` | `MotorControl-RS/test/bus_owner_test.cpp`; `MotorControl-RS/test/bus_scheduling_test.cpp` | `adapters/owner/CanBusOwner.*` (moved from `examples/common/` by audit W2); 23-25. `admit/admitUrgent/service/result/release/cancel`, explicit recovery, copied admission and reserved terminal slot; one continuous CAN receiver, no UART gap/DE/echo |
| Transport timing and TX/RX evidence | `MotorControl-RS/examples/common/RtuRunner.h` | `MotorControl-RS/examples/common/RtuRunner.cpp` | `MotorControl-RS/examples/common/RtuBusOwner.cpp` calls `Runner::poll` from owner service; `MotorControl-RS/examples/probe_cli/ProbeApp.cpp` services the owner | `MotorControl-RS/test/runner_test.cpp` physical TX and receive-interval uncertainty cases | Example adapter/owner boundary; 23-24/27. Preserve observed physical TX versus queue acceptance and bounded receive evidence; UART character gaps, DE control and echo do not transfer to CAN. CAN controller enqueue, transmission, ACK and service confirmation need separate evidence |
| Passive state versus health | `MotorControl-RS/examples/probe_cli/StateCache.h` | Same header; `MotorControl-RS/examples/probe_cli/ProbeConsole.cpp` formats cached evidence | `MotorControl-RS/examples/probe_cli/ProbeApp.cpp` | `MotorControl-RS/test/probe_app_monitor_control_test.cpp`; `MotorControl-RS/test/probe_console_test.cpp` | Example-owned `Health`, `Stats`, `DriverState`; 25. These are selected CAN additions, not installed RS types; separate heartbeat/NMT/CiA402/fault/outcome |
| One CLI inventory and protocol correlation | `MotorControl-RS/examples/probe_cli/ProbeConsole.h`; `MotorControl-RS/docs/cli_contract.md` | `MotorControl-RS/examples/probe_cli/ProbeConsole.cpp` | `MotorControl-RS/examples/probe_cli/ProbeApp.cpp`; shared Arduino/IDF entry points | `MotorControl-RS/test/human_console_test.cpp`; `MotorControl-RS/test/probe_console_test.cpp` | `examples/common/ProbeConsole.*`, own CAN schema; 40-42. Canonical inventory, `@ID`, asynchronous command/operation correlation and cached/refresh distinction |
| Python sessions and retained evidence | `MotorControl-RS/scripts/bench_probe.py` (`Console`, `Evidence`); `MotorControl-RS/scripts/bench_session.py` | Same files; `MotorControl-RS/scripts/_bench_evidence.py` | `MotorControl-RS/scripts/bench_scenarios.py`; `MotorControl-RS/scripts/bench_motion.py`; `MotorControl-RS/scripts/bench_repeat.py` | `MotorControl-RS/test/bench_probe_test.py`; `MotorControl-RS/test/bench_scenarios_test.py`; `MotorControl-RS/test/motion_campaign_test.py` | `scripts/` and Python tests; 43-44. Explicit CAN identity and native evidence; no hidden retry or implicit serial connection |
| C++11 package and actual verification registration | `MotorControl-RS/CMakeLists.txt`; `MotorControl-RS/library.json`; `MotorControl-RS/platformio.ini` | `MotorControl-RS/scripts/verify.py`; `MotorControl-RS/.github/workflows/verify.yml` | `MotorControl-RS/test/installed_consumer/CMakeLists.txt` | Source/install consumer and codec-symbol gates in verifier | Root CMake/manifests, `test/`, `scripts/`; 7-8. Portable core only; SDK, owner, console and vendor evidence excluded from install; strict Doxygen added from sensor precedent |

The live installed RS profile is ESS-RS only (`MotorControl-RS/src/Discovery.cpp`).
`MotorControl-RS/docs/profile_contract.md` contains the actual Leadshine iEM-RS
design contrast. LC57BK-R/TL57-R references and prompts are research, not installed
profiles. CAN's N5 stepper/BLDC and EPOS4 contrasts likewise do not establish
support. Common motion must stay independent of manufacturer, motor kind and
CANopen state/endpoint representation.

[Prompt 4's contrast ledger](reference/drive_contrasts.md) now records N5
stepper/BLDC, EPOS4 servo and non-CANopen test-only cases for the planned common
units, endpoint, frame and owner paths above. It does not add a source module,
installed profile or qualified device.

The inspected RS owner lives in `examples/common/`, while its ProbeApp,
ProbeConsole and StateCache live in `examples/probe_cli/`. The selected CAN
plan places reusable application/console code in `examples/common/` with thin
framework entry points. That target placement is a deliberate decision, not a
claim that the current RS files already occupy it.

Terminal state is read from the concrete context, not a generic result getter.
`ProbeApp.cpp` checks read/action context state and action execution/completion;
the fields are declared in `Reads.h` and `Actions.h`. RS `getIdentity` and
`getConfig` publish only after whole-operation success, while `getStateBlock`
can publish a successful block even if a later block fails. CAN's checked
getters must specify their own equivalent publication boundary.

## I2C and stateless-codec counterexamples

Each row records a distinct behavior; do not combine these into a fictional
universal sensor lifecycle. Sensor callback, retry and hardware-specific cleanup
semantics are not CAN defaults.

| Seam | Declaration | Implementation | Real caller | Focused test | CAN use / owner |
| --- | --- | --- | --- | --- | --- |
| ADS1115 passive binding and verified profile generation | `ADS1115/include/ADS1115/ADS1115.h`; `ADS1115/include/ADS1115/Status.h` | `ADS1115/src/ADS1115.cpp` | `ADS1115/examples/02_owner_safe_poll/main.cpp`; `FieldCore-node/src/devices/i2c/Ads1115Module.cpp` | `ADS1115/test/test_basic.cpp` owner-safe readback/generation and atomic sample tests | 19-25: verified configuration and retained result; RS free status helpers remain authoritative; no sensor replay |
| INA228 hardware synchronization versus health | `INA228/include/INA228/INA228.h` | `INA228/src/INA228.cpp` | `FieldCore-node/src/devices/i2c/Ina228Module.cpp` | `INA228/test/test_basic.cpp` passive health/hardware validity tests | 19/25: validity independent from communication health; `pollJob/takeJobResult` is not the core motion API |
| SHT3x logical versus physical transport counts | `SHT3x-main/include/SHT3x/SHT3x.h`; `SHT3x-main/include/SHT3x/Config.h` | `SHT3x-main/src/SHT3x.cpp` | `SHT3x-main/examples/common/Sht3xCli.cpp`; `FieldCore-node/src/devices/i2c/Sht3xModule.cpp` | `SHT3x-main/test/test_basic.cpp` CRC/logical outcome/provenance tests | 25: count logical terminal services separately from physical traffic. Poll/cancel returns terminal exactly once; no `takeJobResult` |
| BME280 desired/applied state and sample retention | `BME280/include/BME280/BME280.h` | `BME280/src/BME280.cpp` | `FieldCore-node/src/devices/i2c/Bme280Module.cpp` | `BME280/test/test_basic.cpp` staged apply and uncertain-write tests | 20-22: partial writes keep desired settings with resync required and last good sample; native CAN effects need their own contract |
| MCP45HVX1 explicit output mutation | `MCP45HVX1/include/MCP45HVX1/MCP45HVX1.h` | `MCP45HVX1/src/MCP45HVX1.cpp` | `MCP45HVX1/examples/01_basic_bringup_cli/main.cpp` synchronous path; chunked caller in native test | `MCP45HVX1/test/test_basic.cpp` chunked output/uncertainty tests | 21/30-32: start admission can return `Ok()`; begin can write and clears state before validation, so do not copy as passive bind |
| MB85RC retained borrowed buffers/results | `MB85RC/include/MB85RC/MB85RC.h` | `MB85RC/src/MB85RC.cpp` | `FieldCore-node/src/devices/i2c/Mb85rcModule.cpp` | `MB85RC/test/test_basic.cpp` cancellation, pending result and reconciliation tests | 13-14/23: CAN admitted work owns data; MB intentionally borrows staged buffers. Reconciliation is not write replay |
| PCA9555 effect-aware cancellation cleanup | `PCA9555/include/PCA9555/Config.h`; `PCA9555/include/PCA9555/PCA9555.h` | `PCA9555/src/PCA9555.cpp` | `PCA9555/examples/01_basic_bringup_cli/main.cpp` | `PCA9555/test/test_basic.cpp` pointer-park and retained primary-failure tests | 24/25: cancellation can leave cleanup obligations; successful cleanup does not erase primary failure. No copied I2C pointer work |
| RV3032 persistence ambiguity | `RV3032-C7/include/RV3032/RV3032.h` | `RV3032-C7/src/RV3032.cpp` | `FieldCore-node/src/devices/i2c/Rv3032Module.cpp` | `RV3032-C7/test/test_native/test_datetime.cpp` native persistent-effect tests | 39: retain partial/unknown effects; RTC-specific cleanup/startup exceptions do not permit CAN save/reset |
| SHZK checked stateless parser | `SHZK-PT/include/SHZK_PT/SHZK_PT.h` | `SHZK-PT/src/SHZK_PT.cpp` | `SHZK-PT/examples/01_basic_bringup_cli/main.cpp` | `SHZK-PT/test/test_parsers.cpp` wrong-shape and failure-output tests | 11: borrowed call-only inputs; its checked single-register parser resets the value to zero on failure, and its multi-register parser resets `outCount` while preserving the value array. CAN parsers need their own documented atomic-output contract; no claim to solve identical late response ambiguity |
| VTN count-reset exception and staged publication | `VTN4xx/include/VTN4XX/VTN4XX.h` | `VTN4xx/src/VTN4XX.cpp` | `VTN4xx/examples/01_basic_bringup_cli/src/main.cpp` | `VTN4xx/test/test_codec.cpp` exact-channel/failed-parse tests | 11: document intentional outCount reset; fixed candidate buffer; do not copy its status factory spelling |
| VibWire exact shape/raw uncertainty | `VibWire-108/include/VibWire/VibWire.h` | `VibWire-108/src/VibWire.cpp` | `VibWire-108/examples/espidf_basic/main/main.cpp` | `VibWire-108/test/test_codec.cpp` exact register-count/unchanged-output tests | 11/19: checked exact response; keep unresolved signedness raw and count-reset exceptions explicit |

## FieldCore consumer boundary

| Responsibility | Declaration | Implementation and caller | Focused evidence | CAN target / difference |
| --- | --- | --- | --- | --- |
| Motor identity, intent and retained outcome | `FieldCore-node/include/TunnelMonitor/contracts/MotorControl.h` | `FieldCore-node/src/devices/rs485_motor/Rs485MotorModule.cpp`; `FieldCore-node/src/rs485/Rs485Task.cpp` | `FieldCore-node/test/native/test_owner_rs485/test_rs485_task_fake.cpp`; `FieldCore-node/test/native/test_owner_rs485/suite_main.cpp` | 5-6/23-25/46: framework-neutral IDs/configuration and effect evidence; no FieldCore types or native RPM/ramp widths in installed core |
| Owner/backend settlement | `FieldCore-node/include/TunnelMonitor/rs485/Rs485OwnerTransaction.h`; `FieldCore-node/include/TunnelMonitor/rs485/Rs485Backend.h` | `FieldCore-node/src/rs485/Rs485Task.cpp`; `FieldCore-node/src/rs485/ArduinoRs485Backend.cpp`; motor module above | Same real native owner suite | 23-24/27/45: distinguish acceptance/TX/protocol/effect. UART drain/gap/DE and dequeue timestamps are not CAN transmission proof |
| Passive health and non-consuming diagnostics | `FieldCore-node/include/TunnelMonitor/contracts/Health.h`; `FieldCore-node/include/TunnelMonitor/i2c/I2cDiagnostics.h` | `FieldCore-node/src/system/SystemHealthProjection.h`; `FieldCore-node/src/i2c/I2cDiagnostics.cpp` | `FieldCore-node/test/host/rodtester/production_runtime.cpp` observes actual admission/publication hooks | 25/40-44/46: copy diagnostics at real owner boundaries without consuming results or reentering runtime |

FieldCore's RS motor component is selected through
`FieldCore-node/config/build_profiles.json` and explicit rodtester/calibration
services; it is not universally activated or a CAN integration. Its motor
module rejects automatic retries, freezes operation identity, and refuses
generation reuse on exhaustion. Reconciliation requires qualified matching
evidence; its 500 ms age policy is RS application policy, not a CAN default.

## Decisions and explicit exceptions

- Keep [CONVENTIONS](prompts/CONVENTIONS.md) as the single selected CAN naming
  contract. `Status` reports call validity; `ReadOutcome`/`ActionOutcome`,
  `ActionExecution` and `ActionCompletion` report separate operation facts.
  `advanceRead` may validly return `Ok()` after consuming a failure event.
- Current RS command inventory agrees with protocol 3. Use wire `probe`,
  `stats reset`, `read identity`, `profile list` and `stop fast`. RS root
  guidance still mentions old `reset`/`ping` aliases; actual inventory/tests
  take precedence. Python internal `read-identity`/`profile-list` are dispatch
  names translated to spaced wire commands, not additional wire aliases.
- RS read freshness uses a strict age inequality; cache/axis checks have
  different inclusive boundaries. Specify and test each CAN boundary; do not
  invent a universal sibling rule. RS reference invalidation clears confidence
  even on generation exhaustion, an explicit exception to unchanged output.
- ADS has diagnostic OFFLINE after five passive failures. INA defaults PASSIVE;
  SHT defaults LATCH_OFFLINE while FieldCore selects OBSERVE_ONLY; PCA only has
  UNINIT/READY/DEGRADED. CAN's selected passive `DriverState` and saturating
  Health/Stats are deliberate application contracts. Some MB/RTC totals wrap.
- ADS/INA configuration-generation counters skip zero when wrapping; this is not never-reused safety
  identity. Preserve the stricter CAN exhaustion policy. Do not copy automatic
  sensor retries, profile reapplication or lifecycle writes into motor recovery.
- CAN-specific additions are reviewed object access, SDO abort/ambiguity,
  asynchronous heartbeat/PDO/EMCY dispatch and binding/map provenance. A host
  generation cannot identify delayed same-ID/same-DLC remote PDO bytes.

Original applicability and feature gates are in [the execution report](reports/prompt_1.md),
[backlog](backlog.md) and [bench facts](hardware_bench.md). The
[reviewed dictionary](reference/lichuan_objects.md) and
[decision guide](reference/lichuan_review.md) now own source policy, per-model
scope and feature gates. [Prompt 3's live sibling audit](reports/prompt_3_source_review.md)
refreshes native access/effect/configuration provenance and their real callers.
This map supplies naming/ownership evidence, not firmware qualification.

## Prompt 5 service boundary

The [refreshed source/controller audit](reports/prompt_5_source_review.md) checks
RS owner/operation storage, ADS callback budgets, INA explicit owner expiry and
the FieldCore settlement/effect contract against current implementations,
callers and tests. These are unchanged clean source revisions, not copied API
assumptions. The [stack decision](decisions/canopen_stack.md) is now authoritative
for the service choice; the proposed production tree is still owned by prompt 6.

| Responsibility | Current implementation and focused evidence | Production owner / difference |
| --- | --- | --- |
| Selected SDO engine | [Pinned source inventory](../experiments/canopen_service_fit/UPSTREAM.json), actual client/OD/FIFO C files | 13/14: one CANopenNode application adapter; pure core does not include it |
| Owner/result lifetime and fake retirement | [Proof declarations](../experiments/canopen_service_fit/fit_proof.h), [implementation](../experiments/canopen_service_fit/fit_proof.cpp), [caller/tests](../experiments/canopen_service_fit/main.cpp) | 6 freezes contract; 23/24 integrate existing service storage. Local proof types are not installed ABI |
| Controller port | [Application staging port](../adapters/canopennode/Driver.cpp), [target types](../adapters/canopennode/CO_driver_target.h); retained proof delegates here | 13 promotes bounded software staging; 27 must prove actual SDK retirement and acceptance |
| Build/provenance | [Standalone CMake](../experiments/canopen_service_fit/CMakeLists.txt), [commands and limits](../experiments/canopen_service_fit/README.md) | 7 registers proof and core source/install consumers; 8 establishes repository verification/docs CI |

## Production numeric migration (prompt 9)

| Responsibility | Declaration / implementation | Real caller / focused test | Deliberate difference and next owner |
| --- | --- | --- | --- |
| Call status, static labels and unknown values | [Status.h](../include/MotorControlCAN/Status.h), header-only | [Core tests](../test/core_test.cpp), retained proof operations/abort tests | RS shape retained; CAN service rejection separate from raw U32 abort, faults and health |
| Exact parsing, reduction and directed double | [Units.h](../include/MotorControlCAN/Units.h) / [Units.cpp](../src/Units.cpp) | [Isolated consumer](../test/installed_consumer/main.cpp), [numeric vectors](../test/units_test.cpp) | Reusable arithmetic leaves RS Axis; directed conversion corrects both neighboring directions |
| Dimensional conversion and quantization | Same Units API/implementation | [Proof target conversion](../experiments/api_ownership/Operations.cpp), units tests and N5/EPOS4 contrast tests | Ordinary exact rational overloads; explicit radians/float error budgets, no full-step prerequisite or native RPM width |
| Axis configuration, independent origins and reference policy | [Axis.h](../include/MotorControlCAN/Axis.h) / [Axis.cpp](../src/Axis.cpp) | [Offline preview](../examples/units_preview/main.cpp), [installed consumer](../test/installed_consumer/main.cpp), [axis vectors](../test/axis_test.cpp) and retained proof | Prompt 10 complete: I64/mixed exact endpoints, explicit binary32, required relative basis, independent epochs and preserved observation age. CAN velocity stays wide and permits arithmetic zero; RS narrows to int16 RPM. Finite operations remain 33-36 |

## Production CAN/SDO boundary (prompt 11)

| Responsibility | Declaration / implementation | Real caller / focused test | Deliberate difference and next owner |
| --- | --- | --- | --- |
| Classical identifier, DLC, data/RTR and FD flag validity | [Frame.h](../include/MotorControlCAN/can/Frame.h) / [Frame.cpp](../src/can/Frame.cpp) | [Frame vectors](../test/frame_test.cpp), [installed consumer](../test/installed_consumer/main.cpp) | Extended/RTR remain valid common frames; FD is an unsupported capability, BRS/ESI invalid for Classical; timestamps/controller state are external |
| Explicit SDO channel/binding, request and reply envelopes | [Sdo.h](../include/MotorControlCAN/canopen/Sdo.h) / [Sdo.cpp](../src/canopen/Sdo.cpp) | [Installed consumer](../test/installed_consumer/main.cpp), [independent literal vectors](../test/sdo_codec_test.cpp) | Reviewed width and two explicit COB-IDs, no derived default; no RTU CRC, stream or device permission |
| Authoritative request encoder / checked adapter boundary | Pinned [CO_SDOclient.c](../experiments/canopen_service_fit/vendor/CANopenNode/301/CO_SDOclient.c), installed pure checks above | [Real engine vectors](../test/sdo_adapter_test.cpp) | One optional application-side CANopenNode engine; the production lifecycle below now integrates this boundary; reconciliation remains 14 |
| Little-endian width/sign and protocol evidence | Same Sdo API / implementation | Word/alias/sentinel cases in codec tests; real engine abort tests | Full U32 abort distinct from local Status; valid segmented initiation is evidence, not malformed or completed. Borrow spans only during call, publish owned output atomically |
| Package/header/documentation boundary | [CMake](../CMakeLists.txt), [manifest](../library.json), [service guide](canopen_services.md) | [Isolated package checks](../test/package_test.py), independent header compilation | Installed core needs no stack, SDK, Python, vendor source or research fixture; no driver/profile added |

## Reviewed object generation (prompt 12)

| Responsibility | Declaration / implementation | Caller / focused evidence | Boundary |
| --- | --- | --- | --- |
| Single source and reviewed declaration disposition | [Ledger](reference/lichuan_objects.json), [validator](../scripts/check_lichuan_ledger.py), [guide](reference/lichuan_objects.md) | Full original-source validation before generation; existing ledger and new synthetic generator tests | All 99 indexes / 202 typed entries / 53 manual items retained; semantic coverage stays independent from descriptor presence |
| Compact profile-scoped types and policy | Generated [Types.h](../include/MotorControlCAN/profiles/lichuan_c/Types.h), [Objects.h](../include/MotorControlCAN/profiles/lichuan_c/Objects.h) | [Native source vectors](../test/objects_test.cpp), [installed consumer](../test/installed_consumer/main.cpp) | 194 named constants, no lookup/transaction route; four disputed signed types and four reserved entries have no declaration |
| Optional strings and readable accounting | Generated [Catalogue.h](../include/MotorControlCAN/profiles/lichuan_c/Catalogue.h), [coverage](reference/lichuan_generated.md) | Independent headers/package consumer with Catalogue.h removed; source-row review | Source IDs/pages, raw claims/unknowns, family/model/gates/owners retained; no dictionary dependency in numeric headers |
| Deterministic publication and freshness | [Generator](../scripts/generate_lichuan_objects.py), [negative tests](../scripts/generate_lichuan_objects_test.py) | Quick/full verifier objects gate and explicit CTests | Full validation, in-memory candidates, staged files/rollback; exact bytes in nonmutating check; no consumer Python/ledger/SDK dependency |

## Production SDO lifecycle migration (prompt 13)

| Responsibility | Declaration / implementation | Actual caller / focused evidence | Difference / next owner |
| --- | --- | --- | --- |
| Portable owned intent and terminal | [SdoTransfer.h](../include/MotorControlCAN/canopen/SdoTransfer.h) | [Installed consumer](../test/installed_consumer/main.cpp), independent package headers | No stack, SDK, controller I/O or universal protocol acknowledgement |
| Selected engine, fixed channel/result storage | [SdoClient.h](../adapters/canopennode/SdoClient.h), [implementation](../adapters/canopennode/SdoClient.cpp) | [Fake-node harness](../test/sdo_transfer_test.cpp), retained bridge and outer owner | Two unique routes, one active/retained transfer each; permanent ambiguity quarantine, immutable cutoffs, no replay |
| Controller submission/retirement boundary | [Driver.cpp](../adapters/canopennode/Driver.cpp), [port layout](../adapters/canopennode/CO_driver_target.h) | nextTx/confirmTx and queue/cancel/deadline tests | Software staging only; hardware acceptance may already transmit. SDK evidence remains 27 |
| Original owner/proof migration | [Compatibility facade](../experiments/canopen_service_fit/fit_proof.cpp) | [Retained tests](../experiments/canopen_service_fit/main.cpp), [outer owner](../experiments/api_ownership/CanBusOwner.cpp) | Same selected engine/storage; no duplicate active protocol implementation or second RX dispatcher |
| Optional target and minimal package | [Adapter CMake](../adapters/canopennode/CMakeLists.txt), [commands](../adapters/canopennode/README.md) | Registered native contract and isolated package/header consumers | Core exports only portable values; adapter/stack stay optional and outside installation |

## Passive network evidence (prompt 15)

| Responsibility | Declaration / implementation | Actual caller / focused evidence | Deliberate boundary |
| --- | --- | --- | --- |
| Configured heartbeat/boot-up/EMCY envelopes | [Network.h](../include/MotorControlCAN/canopen/Network.h) / [Network.cpp](../src/canopen/Network.cpp) | [Codec vectors](../test/network_codec_test.cpp), isolated installed consumer and owner projection | Native supported states only; complete raw EMCY and host binding/epoch; no producer, I/O or health state machine |
| Shared node facts, history and routing | [NetworkState.h](../adapters/canopennode/NetworkState.h), [SdoClient](../adapters/canopennode/SdoClient.h) / [projection](../adapters/canopennode/Network.cpp) | [Passive owner vectors](../test/network_events_test.cpp), retained fit/outer owner | Existing Channel[2], one anchor per physical node, four copied history entries; receive time independent of processing and SDO results |
| Synchronous dependent invalidation | Same optional owner API and production `invalidateAxisReference` | Actual axis/reference/scale/prepared fixture, full history and interrupted SDO vectors | Application owns actual configuration/maps/drive/mode caches. Callback revokes their dependencies without clearing raw faults or outcomes; no placeholder cache or channel reopening |
| Passive backend choice and primary parity | [Decision correction](decisions/canopen_stack.md#prompt-15-passive-boundary-correction), [source/results report](reports/prompt_15.md) | Actual pinned HB/EM consumer parity proof | One checked projection replaces planned native passive consumers; active selected SDO/NMT/PDO engine boundaries remain separate |

## Explicit NMT and service eligibility (prompt 16)

| Responsibility | Declaration / implementation | Actual caller / focused evidence | Deliberate boundary |
| --- | --- | --- | --- |
| Pure typed NMT envelope | [Network.h](../include/MotorControlCAN/canopen/Network.h) / [Network.cpp](../src/canopen/Network.cpp) | [Independent literal vectors](../test/nmt_codec_test.cpp), isolated installed consumer | ID-zero domain broadcast is not an ordinary axis; five reviewed generic commands, no device behavior claim |
| One bounded manager request/result | [Nmt.h](../adapters/canopennode/Nmt.h), [SdoClient.h](../adapters/canopennode/SdoClient.h) / [Nmt.cpp](../adapters/canopennode/Nmt.cpp) | [Native producer/owner cases](../test/nmt_services_test.cpp) | Actual selected producer, no local slave process, no synthetic acknowledgement or second receiver; one result independent of SDO capacity |
| Current state versus serviceability | Same optional types and `serviceEligibility`, integrated SDO admission/handoff/enqueue checks | Disabled-heartbeat probe/write, Stopped, finite-age, transition/SDO and TPDO receive-invariant tests | Checked SDO is service evidence only; unknown NMT allows configured TPDO validation without Operational inference |
| Broadcast and lifecycle dependencies | `applyNmt`, `stopSdo`, `invalidateNode`, copied affected binding/epoch records | Shared-node, passive-node, reset/late-event, retained-terminal and uncertainty regressions | Nonreset intent preserves configuration facts; reset revokes them, never reopens SDO or replays a write |

## PDO layouts and qualified observations (prompt 17)

| Responsibility | Declaration / implementation | Actual caller / focused evidence | Deliberate boundary |
| --- | --- | --- | --- |
| Pure layout and exact native decode | [Pdo.h](../include/MotorControlCAN/canopen/Pdo.h) / [Pdo.cpp](../src/canopen/Pdo.cpp) | [Independent vectors](../test/pdo_codec_test.cpp), isolated installed consumer | Standard Classical data, complete byte fields, checked profile counts; RAW conflicts never become guessed signed values |
| Reviewed template/layout facts | [Ledger](reference/lichuan_objects.json), [generator](../scripts/generate_lichuan_objects.py) / [generated profile Pdo.h](../include/MotorControlCAN/profiles/lichuan_c/Pdo.h) | Generator/checker negatives and generated-profile owner tests | Four Lichuan sets/slots are source facts; eight-set contrast is test-only; no live or write permission follows |
| Actual map acquisition | `pdoMapFromReadback`, owned `PdoMapEvidence` and SDO completion admission epoch/time | [Normal bounded SDO acquisition and failure](../test/pdo_observations_test.cpp) | Communication/map records only, including WO payload targets without uploads; all results must share current node provenance and coherent configuration premise |
| Shared routing and sample qualification | [PdoState.h](../adapters/canopennode/PdoState.h), [owner](../adapters/canopennode/SdoClient.h) / [projection](../adapters/canopennode/Pdo.cpp) | Same-ID/same-DLC swapped-map, source timing, reset/collision/capacity and copy-observer regressions | Eight permanently bound routes reference the existing node table; independent map/sample facts, no second receiver, NMT inference or implicit mutation |

## Confirmed native settings (fresh 20/21 audit)

[Settings.h](../include/MotorControlCAN/profiles/lichuan_c/Settings.h) and
[Settings.cpp](../src/profiles/lichuan_c/Settings.cpp) provide explicit parameter
and DI candidates, retained transaction contexts and typed matched readback.
[Settings vectors](../test/settings_write_test.cpp), the
[real-owner suite](../test/settings_owner_test.cpp), the extended offline I/O
preview and isolated consumer exercise direct public calls. The existing SDO
owner has a checked idle `advanceConfiguration` seam; its PDO regression proves
old evidence cannot requalify and explicit new-map installation still requires
independent sample provenance. [Driver](driver_settings.md) and [I/O](io_settings.md)
guides own model/evidence/units/effect contracts. There is no extra receiver,
node table or production motion context.

## Control and tuning (prompt 22)

| Responsibility | Declaration / implementation | Actual caller / focused test | Deliberate CAN difference |
| --- | --- | --- | --- |
| Five finite native groups, exact typed raw output | [Tuning.h](../include/MotorControlCAN/profiles/lichuan_c/Tuning.h), [Tuning.cpp](../src/profiles/lichuan_c/Tuning.cpp) | [Installed consumer](../test/installed_consumer/main.cpp), [literal 33-row vectors](../test/tuning_test.cpp) | Native current/holding/filter/gain words retain unknown domains; no ESS ranges, torque inference or generic object accessor |
| Explicit loop setting and matched readback | Same Tuning header, [Settings.cpp](../src/profiles/lichuan_c/Settings.cpp) | Same consumer and fake-owner tests, existing settings regression | Reuse concrete reservation, possible-TX generation withdrawal and retained ACK/uncertainty; no state-changing preamble, writes to encoder or opaque tail |
| Reviewed read/setting scope and accounting | [Single ledger](reference/lichuan_objects.json), existing checker/generator | [Ledger tests](../scripts/check_lichuan_ledger_test.py), [generator tests](../scripts/generate_lichuan_objects_test.py) | Only 2500 conditional setting scope is added; all generic descriptor writes stay gated; PDO/history/communication owners remain separate |

## Ordinary application owner (prompt 23)

| Responsibility | Declaration / implementation | Actual caller / test | Deliberate boundary |
| --- | --- | --- | --- |
| Copied admission, reservations, fair dispatch and retained results | [CanBusOwner.h](../adapters/owner/CanBusOwner.h) / [CanBusOwner.cpp](../adapters/owner/CanBusOwner.cpp) | [Native consumer](../examples/owner_preview/main.cpp), [independent owner tests](../test/can_bus_owner_test.cpp) | Application-only; no UART, clocks, heap, motion executor or second node table |
| Authoritative route/policy and initial queue cutoff | Existing SdoClient header/implementation, `channel/checkAdmission/admit` | Native SDO and owner queue-age cases | Keep complete transferred intent and actual admission time; outer waiting cannot restart first-frame budget |
| Passive ingress, settings pre-TX and configuration sync | Owner Transport callbacks, existing adapter routing and `advanceConfiguration` | Two-node passive/PDO tests and actual loop write/readback with frozen token | Observers copy after normal dispatch; typed contexts advance outside owner; queue/TX/protocol/effect facts remain separate |

## Urgent work and controller recovery (prompt 24)

| Responsibility | Declaration / implementation | Actual caller / test | Deliberate boundary |
| --- | --- | --- | --- |
| Reserved urgent work, cancellation and producer invalidation | Same CanBusOwner header/implementation | [Adversarial owner suite](../test/can_bus_recovery_test.cpp), existing native consumer | One reserved request/result slot per SDO channel, independent of ordinary work |
| External TX retirement, ingress epochs and finite recovery | Owner Transport callbacks and retained RecoveryCompletion | Same suite's queued-controller fake and two-node timelines | Local retirement cannot establish remote SDO/PDO freshness. See the [TWAI boundary](../adapters/twai/README.md). |

## Passive health and diagnostics (prompt 25)

| Responsibility | Declaration / implementation | Actual caller / test | Deliberate boundary |
| --- | --- | --- | --- |
| Health projection, exact counters and reset lifetime | [Owner declarations](../adapters/owner/CanBusOwner.h), [diagnostics](../adapters/owner/CanBusDiagnostics.cpp), single routing hooks in CanBusOwner.cpp | [Native preview](../examples/owner_preview/main.cpp), [health suite](../test/can_bus_health_test.cpp) | Derived application facts only; no installed lifecycle, retry threshold or drive-state interpretation |
| Saturation and bounded history/resource copies | Private adapters/owner/OwnerCounters.h, owner trace/resources methods | Same suite's extremes, full history and urgent/ordinary interleaving | Current state remains in the existing backend; copies never consume RX or requalify old PDO samples |

## Changes during motion (prompt 52)

| Responsibility | Declaration / implementation | Actual caller / test | Deliberate boundary |
| --- | --- | --- | --- |
| One finite positive-native velocity change | Existing [Velocity.h](../include/MotorControlCAN/profiles/lichuan_c/Velocity.h) / Velocity.cpp | AxisSession, ProbeMotion; velocity_change_test and motion_change_console_test | Original stopDue/deadline retained; closed per-firmware gate, no sign/zero changes or replay |
| Absolute replacement and per-field evidence | Existing [Position.h](../include/MotorControlCAN/profiles/lichuan_c/Position.h) / Position.cpp, common MoveRelation | AxisSession and shared console; move_replacement_test, axis_change_test, move_change_console_test | Original/replacement contexts remain separate; one outstanding; fresh handshake, no guessed queue |
| Explicit initial measurements | [BenchRoute](../examples/s2_bench/BenchRoute.h), scripts/s2_bench.py | mode_probe_test, position_change_test and transcript/Python regressions | m/p/v routes share the owner; retained raw captures in report52, no production qualification from a successful experiment |

## Independent axes and storage (prompt 53)

| Responsibility | Declaration / implementation | Actual caller / test | Deliberate boundary |
| --- | --- | --- | --- |
| Per-axis producers and attachments | ProbeApp / ProbeConsole / BenchConsole | probe_app_test, multi_axis_console_test, bench_console_test | Logical IDs differ from wire nodes; arming copies do not refresh evidence |
| Reserved group stop | [GroupStop.h](../examples/common/GroupStop.h) / GroupStop.cpp | shared console; group_stop_test | Explicit one request/result per member, no NMT or shared-wire success inference |
| Wired stop line | [StopLine.h](../examples/common/StopLine.h) / StopLine.cpp, [EspStopLine.h](../examples/common/EspStopLine.h) / EspStopLine.cpp | stop_line_test, group_stop_test, multi_axis_console_test | Board pins and timing; STOP latched on trips, RUN only on explicit release; no core I/O, drive reaction or standstill claim |
| DI stop input | [StopInput.h](../include/MotorControlCAN/profiles/lichuan_c/StopInput.h) / StopInput.cpp | stop_input_test, settings_write_test, probe_settings_app_test | Candidate for the ordinary DI write; assignment and 2101 level only, reaction unmeasured (M15) |
| Exclusive retained storage | AxisSession; DeviceEvidence / BenchRoute record binding | axis_storage_test, probe_motion_actions_test, device_evidence_test, bench_route_test | Home/velocity context only; record reuse requires explicit release; stop/fault histories stay stationary |
| Optional cold PSRAM | [StartupColdStorage.h](../examples/common/StartupColdStorage.h) | storage_placement fixture and storage_placement_test | Startup only; hot RX/TX/stop/driver storage remains internal |
| Paired finite workload | [paired_motion.py](../scripts/paired_motion.py), s2_bench Campaign | paired_motion_test, multi_axis_client_test | Shared durable caps, no retry, processing-time skew only |
