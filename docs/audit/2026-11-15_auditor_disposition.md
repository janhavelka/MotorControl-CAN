# November 2026 audit decisions

[Current findings](../backlog.md) · [Original audit](../prompts/PROMPTSET_AUDIT.md) · [Version 2 assignments](../prompts/archive/v2/README.md)

This archive joins the **125 numbered findings** and **eight design decisions**
from the 15 November review of the 2 November audit. The reviewers compared
the original claims with `efba7186087f57deb0facb771f524633d0778c3f`, its callers,
tests and primary evidence. Later corrections name their own reports.
A verdict applies to its row and revision. A software fix alone cannot
qualify hardware. The separate [driver progress table](../prompts/driver/PROGRESS.md)
tracks today's assignments.

The hyphen distinguishes these historical IDs from backlog IDs.
For example, `S-03` refers to a sibling review and [S03](../backlog.md#s03-equal-wrapped-orientation)
to a wrapped target defect. The original D series skipped D-18.
The [original device review](https://github.com/janhavelka/MotorControl-CAN/blob/bc831987d20017455f4e78d664fb5f1b3cb282f2/docs/audit/2026-11-15_auditor_disposition_device.md)
preserves the path named in [prompt 49's source inventory](../reports/prompt_49_sources.json).

| Review | Findings | Subject |
| --- | ---: | --- |
| [A](#core-and-api) | 20 | Core and public API |
| [C](#owner-and-adapter) | 20 | Bus owner and adapter, with [DEC-1 through DEC-8](#design-decisions) |
| [D](#device-findings) | 28 | Drive evidence |
| [G](#dependency-and-shared-contract-findings) | 14 | Dependencies and shared contracts |
| [N](#documentation-findings) | 5 | Documentation |
| [R](#motorcontrol-rs-findings) | 14 | MotorControl-RS |
| [S](#sibling-and-fieldcore-findings) | 12 | Siblings and FieldCore |
| [X](#drive-contrast-findings) | 12 | Drive contrasts |

The [October planning checks](../prompts/archive/v2/SPLIT_MAP.md#october-2026-planning-checks)
give the earlier context. In these tables, resolved means the cited problem was
addressed. Partial entries can include work that later reports completed.

## Dependency and shared-contract findings

| ID | Current verdict | Evidence and disposition |
| --- | --- | --- |
| G-01 | Resolved | `SEQUENCE.json` and prompt 38 depend on 24/37, not 18. The November `check_promptset.py:ancestors` guard prevented 18 from becoming a candidate prerequisite. Prompts 49/50 explicitly retain Q17 without claiming remapping complete. At review, `PdoConfiguration` handled a subset. See [P4](../prompts/driver/PROGRESS.md) for current PDO work. |
| G-02 | Resolved contract; stale navigation corrected here | COMMON defines usable consumed artifacts and owned completion separately from inherited gates; PROGRESS has an inherited-gates column. Sequence 43 depends on 40; 44 depends on 42/43. Current 23 is Complete with Q20 inherited, while 29 retains conditional acquisition scope. Corrected the stale “23 remains Partial” owner guide, 50/71/72 range disagreement, copyable branch instructions and current resume point. Do not re-run completed prompts merely because README links prompt 1. |
| G-03 | Resolved instructions; evidence obligations remain | Prompts 31-36 explicitly route early evidence through 29 or manufacturer clarification. Prompt 47 depends on 29/44/45, not 46, and separates fixture readiness from software. The current homing/mode/scale gates remain; no host simulation is promoted to firmware evidence. |
| G-04 | Resolved original missing-platform defect | `EspProbePlatform`, `EspProbeMain`, `FirmwareBoard`, `IdfTwaiDriver` and `examples/s2_bench` now implement the S2 path. `IdfTwaiDriver::refreshReceiveBoundary` bounds reception using supplied driver/FIFO evidence; it does not call processing time physical arrival. Pinned S2/S3 compile/stack gates and retained bench records exist. An S2 result is not S3/P4 qualification; prompt 67 owns further MCU qualification. |
| G-05 | Resolved | Shared `ActionOperation.h`, profile `Actions.h` and `Actions.cpp` implement enable/release capability handling and stops in the existing lifecycle. No duplicate action engine or header is needed. Release's evidence-gated scope remains explicit. |
| G-06 | Resolved bounded software, Q18 still open | `Reads.cpp:prepareProbe` prepares the typed PROBE plan; `src/Discovery.cpp:getDiscoveryCapabilities` names `1000:00`, four bytes, without claiming non-changing effects. `DiscoveryScan::start/passive/classify/finish` uses existing configured slots, retains raw findings and counts unresolved/free capacity. `discovery_scan_test.cpp:permanentSlotsAndSilence` covers absent responders. It does not promise a full 1..127 sweep through two permanently reusable slots. Prompt 55 owns conditional repair policy. |
| G-07 | Resolved ownership defect | The canonical ledger has 89 read rows owned by 38, six by 36, two by 32, and one each by 31/33/35/39. `607C` belongs to 36. `Communication.cpp` and `communication_test.cpp:allRowsThroughOwner` implement the 89-row acquisition; assigned motion/persistence reads have their own APIs/gates. Ownership accounting is distinct from completion of every gated read or write. |
| G-08 | Resolved assignment/console location | `api_cli_mapping.md` names owners for host/config/wiring/memory and device/motion routes. Actual `ProbeConsole` lives in `examples/common`; `native_probe` uses the same implementation. `CommandInventory.cpp` and `ProbeConsole` distinguish implemented dispatch from gates. Prompts 40-42 and their tests exist; no unnamed console branch or startup motion defaults are required. |
| G-09 | Resolved acceptance wording | Prompts 45/49/50 distinguish implemented conditional paths, inherited gates and a scoped software candidate. Prompt 36 explicitly keeps unfinished earlier scope Partial. PROGRESS still marks 18/19/30-33/35-36/38-39 Partial. This review does not relabel them Complete to unlock consumers. |
| G-10 | Resolved by prompt46 | Prompt 36's `prompt_36_coverage.md` reconciles its direct rows by hand. Prompt 46 owns `scripts/check_lichuan_operations.py`; 49/50 run it. [Prompt46](../reports/prompt_46.md) now delivers the active checker, including negative tests and retained pending obligations. `607C` is in the homing operation/read assignment. Do not claim mechanical operation coverage exists merely because object generation passes. |
| G-11 | Resolved package description | `CMakeLists.txt` builds common code and Lichuan together; existing options select examples and the optional stack. Core-only means a consumer using only common headers, not a separate profile build. Prompts 33-39 name source/header inventories and 46/49 use the correct consumer distinction. The Discovery umbrella omission found under A-16 is fixed separately in this review. |
| G-12 | Resolved | `docs/runners.md`, `docs/commissioning.md`, `reference/lichuan_generated.md`, `api_cli_mapping.md` and `coverage.md` exist and have distinct responsibilities. The architecture plan names them. No duplicate `lichuan_api_cli_coverage.md` deliverable is needed. |
| G-13 | Resolved | CONVENTIONS section 3 and prompts 33-36 state the operation processing cutoff. `Reads.cpp:nextRead/advanceRead` and `Actions.cpp` preserve `now >= deadlineUs` expiry; read/action boundary tests distinguish it from earlier service receive-time settlement. A timely service response does not revive an expired operation. |
| G-14 | Resolved software contrasts by prompt46 | MULTIDRIVE row 45 covers integrated implemented paths; row 46 and prompt 46 explicitly own the no-device-ack setter and trajectory-done-with-nonzero-velocity contrast. No such production capability is claimed from prompt 45's CANopen tests. [Prompt46](../reports/prompt_46.md) closes X-01/X-03/X-04/X-10 through production-linked cases; surveyed products remain unsupported fixtures. |

## Documentation findings

| ID | Current verdict | Evidence and disposition |
| --- | --- | --- |
| N-01 | Partial at entry; corrected here | AGENTS/CONVENTIONS already distinguish implementation and gates, but `architecture.md` still claimed no installed driver and future CLI/startup; `reference/drive_contrasts.md` still claimed no driver or matched specimen. Updated those introductions to current implemented scope with links to coverage and exact qualification limits. |
| N-02 | Partial at entry; corrected here | PROGRESS had regained a reverse-chronological preamble and its “Next ready” still said 45 after 45 completed. Replaced the preamble/next-work section with current state, retained the table/reports, and shortened the three oversized history rows without removing their obligations. README/COMMON/START_HERE now agree on the then-active 72-file sequence and main-branch override. The existing prompt checker rejects the specified mojibake sequences; no byte conversion of originals was performed. |
| N-03 | Resolved | `canopen_services.md` describes actual `SdoClient::receive` network dispatch, consumed/unmatched semantics, observer history and bus-off/boot invalidation. It no longer claims event decoding awaits prompt 15. Current `CanBusOwner::receive` and `SdoClient::receive` agree with that description. |
| N-04 | Resolved original NMT claim; residual state wording corrected | Owner SDO/NMT paths share transport evidence (`TransportTxId`, `admitNmt`, `transmitNmt`); service abort and healthy streak tests exist. Corrected the obsolete prompt-23 Partial claim. [P4](../prompts/driver/P4_sync.md) separately covers SYNC/RPDO and pending-start requirements. A single receiver alone does not establish them. |
| N-05 | Resolved | `architecture_plan.md` now names common console code, native entry and coverage ownership; `architecture.md` correctly describes the root common-plus-Lichuan target. Corrected its remaining stale implementation introduction in this pass. A planned tree is explicitly not a delivered-file inventory. |

## Core and API

This review closed A-16. [Prompt 49](../reports/prompt_49.md)
subsequently closed A-17. The wrapped-direction checks under A-13 and A-14
cover nonzero moves. The [equal-orientation rounding case](../backlog.md#s03-equal-wrapped-orientation)
is a separate issue.

| ID | Verdict | Implementation and evidence at review | Disposition |
| --- | --- | --- | --- |
| A-01 | Resolved | `src/Axis.cpp:rateConversion` selects `AxisConfig::nativeRateBasis`; native motor-turn requests retain their rpm dimension, while STEPS sources divide by the actual command scale. `prepareVelocityTarget` quantizes the resulting destination once. `test/axis_test.cpp:nativeRateDestination` checks 3200 increments/turn, gear 5, one load turn/min gives 5 rpm, and 3200 increments/min gives 1 rpm; `nativeRateQuantization` checks 4799.6 increments/min becomes 1 rpm with error 3999/8000, rejecting a smaller allowance. `Position.cpp:checkMove`, `Velocity.cpp:check`, and `Homing.cpp:check` call the common rate preparation. The axis, move, velocity and home tests passed in this review. | No defect correction pending. Future unit/velocity work in prompts 59-60 must preserve the basis and destination error semantics. No physical scale was measured here. |
| A-02 | Resolved | `Settings.cpp:retireMotionParameters` withdraws a retained MOTION_PARAMETERS snapshot for operation-owned parameter writes without changing the axis generation. `Position.cpp:noteMoveTransmission`, `Velocity.cpp:noteVelocityTransmission` and `Homing.cpp:noteHomeTransmission` call it; `607A` alone retires no unrelated motion-parameter field. `test/settings_write_test.cpp:moveParameterRetirement` verifies no stale no-op reuse, route checks and active reads; `test/homing_test.cpp` checks the expected generation 7 to 8 coordinate transition and resulting target. Those suites passed. | No correction pending. Explicit settings changes deliberately continue to invalidate their configuration generation. |
| A-03 | Resolved | `State.cpp:interpretStatusword` is public and independently usable; `getStateInterpretation` calls it. Velocity/home consume it directly. `test/drive_state_test.cpp:statuswordValueDecoder` tests invalid layouts atomically and the conflicting documentary masks, independently of the SDO STATUS-plus-MONITORS getter. Passed. | No correction pending. The old getter still has its fuller observation requirements; that is consistent with its current purpose. |
| A-04 | Resolved | `ProfileEvidence.h:acknowledgedControlWrite` contains the shared positive-acknowledgement proof. The small `controlEvidence` wrappers in Settings and Actions intentionally add different word/age predicates; they are no longer copied terminal validators. Public `AxisReservation` names the common exclusion. `Position.cpp:checkState` and settings admission retain caller-supplied predecessor proof; current enable adds an explicit, evidence-gated route. Settings, stop and absolute-move suites passed. | No correction pending; preserve distinct running/age predicates rather than merging the operation-specific admission rules. |
| A-05 | Resolved | `Axis.cpp:preparePosition` checks relative or wrapped requests against `supportedRelativeBases`. `test/axis_test.cpp:wrappedRequestsHonorBasisPolicy` compares ACTUAL-only/other policies and preserved outputs. Passed. | No CAN correction pending. This review did not edit RS. |
| A-06 | Resolved | Generated `profiles/lichuan_c/Pdo.h:pdoTemplate` returns the static nonempty message `invalid PDO direction or set number`; `scripts/generate_lichuan_objects.py` emits it. `test/pdo_observations_test.cpp:templateRefusalHasAMessage` tests zero/high numbers and invalid direction, with unchanged output. Passed; the compiled native consumer also checks this refusal. | No correction pending. Keep generator and output together. |
| A-07 | Resolved | `Reads.cpp:advanceRead` latches `invalidated` on CORRELATION_LOST alongside BUS_OFF, REBOOT and BINDING_INVALIDATED. `test/reads_test.cpp:lostCorrelationWithdrawsButKeepsHistory` completes ERRORS first, loses correlation in STATUS, then rejects current publication while retaining bytes/provenance. Passed. | No correction pending. Retained historical values intentionally remain available in the context. |
| A-08 | Resolved | `ReadOperation.h` and `ActionOperation.h` expose SERVICE_TIMEOUT separately from DEADLINE. `ProfileEvidence.h:readOutcome` and `Actions.cpp` map a service TIMEOUT to it before the overall cutoff. `test/reads_test.cpp` checks a service timeout before the cutoff and the same event at cutoff as DEADLINE; `test/stop_action_test.cpp:commandServiceTimeoutIsNotTheDeadline` preserves possible-transmission/execution distinctions. Passed. | No correction pending; future lifecycles must keep the two outcomes distinct. |
| A-09 | Resolved | `Axis.cpp:preparePosition` checks a witness against native limits, then checks requested/effective endpoints against soft limits. `test/axis_test.cpp:softLimitRecovery` accepts witness 1005 plus -10 to endpoint 995, rejects endpoints still beyond limits and witnesses outside native storage; endpoint/wrapped recovery cases also pass. | No correction pending. This is an explicitly accepted recovery policy, not a guarantee of a safe physical path. |
| A-10 | Resolved | Private `src/canopen/SdoEvidence.h` supplies `sameSdoWork`, `checkUploadTerminal`, `checkDownloadTerminal` and `overlaps`; Reads, Settings, Actions and motion use the common checks, with profile-specific proof in `ProfileEvidence.h`. `test/sdo_evidence_test.cpp:overlapBehavior`, `workIdentity`, `terminalChecks` pin empty ranges and adversarial terminal facts; public read/settings/action suites passed. Exact arithmetic helpers are also shared through `src/ExactArithmetic.h`. | No correction pending. Adapter/example copies remain outside the private installed-core boundary as the accepted repair specified. |
| A-11 | Resolved for the original overflowing implementation; current runtime qualification remains bounded by its evidence | `Actions.cpp:validateStop`/`prepareStop` and other prepare/advance paths validate before in-place publication rather than copying a whole ActionContext. `scripts/check_stack.py` and CI enforce 2048-byte function and 6144-byte known-chain budgets. [Prompt 45](../reports/prompt_45.md) records compiler frames 2000/2016 and largest known chains up to 6064 bytes, explicitly lower bounds with unknown SDK/libc/indirect edges. [The attended November 3 report](../reports/2026-11-03_attended_bench.md#resources-during-the-actions) separately records 8492 bytes free during trial 113 on its 12288-byte stack. These are different images and evidence types. The current stop tests passed, but this review did not rerun the Xtensa stack tool or hardware. | Do not repeat the baseline's unconditional “would overflow” claim, or call static chains a full runtime bound. Exact final-image stack gates remain required; prompt 67 owns S3/PSRAM qualification when the board exists. Historical trial 113 is not a current-image measurement. |
| A-12 | Resolved | `ReadPlan.h:GroupPlan`, `DriverReads.cpp:groupPlan` and `Reads.cpp:beginGet` centralize group planning and getter validation. Typed driver getters live in DriverReads.cpp and tuning in Tuning.cpp. `driver_settings`, `settings_write`, `tuning` and `reads` tests passed against the current implementations. | No correction pending. A new native group still needs its own typed field mapping and evidence; it need not duplicate a second address plan. |
| A-13 | Resolved | `Axis.cpp:mechanicalUnits` handles the shared polarity conversion and `finishPrepared` handles endpoint bounds and wrapped rounding direction for exact/approximate callers. `test/axis_test.cpp` covers polarity, wrapped radians, float reversal and endpoints; the full axis suite passed. | No correction pending; no extra refactor justified by this historical item. |
| A-14 | Resolved; historical exact-path requirement was overstated | `Axis.h:PreparedTarget::nativeDirectionPositive` now explicitly retains the selected native wrapped direction, with validity documented for nonzero travel. `Axis.cpp:finishPrepared` publishes it for both arithmetic paths. `test/move_angle_test.cpp` checks approximate wrapped targets under both polarities (`nativeDirectionPositive == (polarity > 0)`); axis and move_angle suites passed. | No missing field remains. Preserve native direction rather than a mechanical `pathPositive` label. |
| A-15 | Resolved | `Axis.h:configureAxis` documentation explicitly says it is not the only epoch writer and names `setAxisOrigin`, `invalidateAxisReference` and device-setting invalidation. `test/axis_test.cpp:configurationAndReferenceEpochs` exercises these changes. Passed. | No correction pending. The audit's introductory “unowned” list is historical; backlog S11 records its later closure. |
| A-16 | Partial at reviewed HEAD; resolved by this review's small patch | The six old core omissions were already included and family headers explicitly excluded. However, the umbrella promised every installed core header while omitting the newer `Discovery.h`. Added that include; changed `test/core_test.cpp` to include only the umbrella from the library and exercise discovery inventory/capabilities. `core` and `native_consumer` passed. A temporary copy of the umbrella without the include fails to compile that test with `DiscoveryProfile is not a member`, proving the regression. | Integrated with the core regression. No new framework or profile-wide umbrella required. |
| A-17 | Resolved in prompt 49 | The public descriptor formerly exposed `ownerPrompt`. The [generator](../../scripts/generate_lichuan_objects.py) no longer emits that field. [Object tests](../../test/objects_test.cpp) check access, type, width and qualification policy instead. | Ownership remains in the reviewed ledger. [Prompt 49](../reports/prompt_49.md) covers migration and package checks. |
| A-18 | Resolved | `src/canopen/PdoState.cpp:pdoFreshness` now defines the PdoState declaration. `Settings.cpp:READBACK_STEP_OFFSET` derives the reserved readback identity offset from requested storage capacity and is used for both forward/reverse mapping. `test/pdo_observations_test.cpp:actualMapAndAtomicSamples` checks freshness; settings successful/sparse/readback/correlation cases passed. | No correction pending. Keep the step-identity separation when changing fixed capacity. |
| A-19 | Resolved wording; standards classification remains deliberately unasserted | `Pdo.cpp:pdoMapFromReadback` states the permitted set without claiming 252/253 are reserved; its comment explicitly distinguishes unsupported RTR-only behavior from unknown/reserved classification. `test/pdo_codec_test.cpp:checkedReadbackEvidence` tests all 256 transmission types, accepts 0-240/254/255, and pins the neutral refusal message. Passed. | No correction pending. No new CiA 301 source was obtained here, so do not elevate the historical “from memory” classification into source-confirmed evidence. |
| A-20 | Resolved | `Actions.cpp:ageCoversCycle` and `stopOptionsValid` reject a maximum age shorter than the complete declared five-field queue/response budget; action-specific wider cycles check their field count too. `test/stop_action_test.cpp:unsupportedPrerequisitesAreAtomic` rejects an age of 1 without TX or output changes; `runningPollingAndDeadline`, `lateObservationIsHeldBack` and standstill cases exercise completed cycles, running evaluation and retained acknowledgement. Passed. | The basic five-field check alone cannot cover all observations. [P2](../reports/P2.md) tightened the velocity trial to seven service budgets for standstill evidence. Runtime delay can still invalidate freshness. |

Verification performed for this review:

```text
cmake -S . -B .build/auditor-review-core -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build .build/auditor-review-core --target core_test axis_test settings_write_test reads_test drive_state_test stop_action_test sdo_evidence_test pdo_codec_test move_angle_test move_absolute_test move_relative_test velocity_test homing_test objects_test --parallel 6
cmake --build .build/auditor-review-core --target pdo_observations_test driver_settings_test tuning_test native_consumer --parallel 6
ctest --test-dir .build/auditor-review-core --output-on-failure -R '^(core|axis|settings_write|reads|drive_state|stop_action|sdo_evidence|pdo_codec|pdo_observations|move_angle|move_absolute|move_relative|velocity|homing|objects|native_consumer|driver_settings|tuning)$'
python scripts/check_promptset.py
git diff --check
```

GNU 15.1, C++11, Release; **18/18 selected CTests passed**. Promptset integrity and whitespace checks passed. The negative umbrella
compile exited 1 for the intended missing discovery declarations; its output is
`.build/auditor-review-core/umbrella-negative.log`. No sanitizer, package isolation,
Doxygen, firmware, remote CI or hardware gate was run by this reviewer. The first
build invocation named nonexistent `pdo_state_test`, so Ninja refused before
building; the corrected target list above completed. The source native consumer
is not the isolated installed-package check.

Read-only sibling refresh: MotorControl-RS
`19a1a4b48cb2665d0373b750d3d47730344f22fd`, clean; read
`src/Axis.cpp:prepareVelocityTarget` rather than relying on the old audit. It
requires native motor rpm and converts before destination quantization; CAN adopts
the meaning while keeping its explicit configurable rate basis and wider target.
FieldCore-node `c40ea8341edf8d665460b902cafefbe857a7f73f`, clean; read
`src/devices/rs485_motor/Rs485MotorModule.cpp` around `Ess::nextMove` and
`Ess::nextAction`: the application copies yielded work/identity into its owned
transaction. Preserve that ownership separation; no CAN integration is inferred.

## Owner and adapter

The evidence columns start from the November implementation. Later entries link
the specific software changes that superseded the original assignments.
The reviewer inspected the named tests. Separate reports record execution.
Hardware observations apply only to the configurations and revisions tested.

| ID | Verdict | Source evidence | Regression and remaining scope |
| --- | --- | --- | --- |
| C-01 | Resolved | A lost motion reply once prevented every stop. `adapters/owner/CanBusOwner.cpp:admitBestEffortStop` and `adapters/canopennode/SdoClient.cpp:checkBestEffortStop` now admit the exact `6040:00=000B` request outside an ordinary reservation. A matching reply never confirms this path. | `test/can_bus_recovery_test.cpp:stopAfterLostTriggerStaysUnqualified` sends the stop after an uncertain trigger, delivers identical late replies, and retains both uncertainties. `test/axis_session_test.cpp:possibleWriteIsNeverResent` preserves no application replay. Local TX retirement and controller availability remain required; this is no physical stop guarantee. |
| C-02 | Resolved | The seven capacity/deadline/reservation cases are addressed by `CanBusOwner::beginUrgentOperation`, `findSequence`, invalidated-reservation reuse in `beginSequence`, and one urgent slot per configured channel in `placeOutside`/urgent admission. In-flight work settles; queued older work is withdrawn. | `can_bus_recovery_test.cpp:urgentSlotsBelongToTheirAxes`, `ordinaryAndUrgentPressureAreIndependent`, `reusedReservationKeepsOldIdentityDead`, `beginUrgentOperationRetiresOnlyUnsentWork`, `findSequenceServesOtherProducers`; `axis_session_test.cpp:twoNodePressure`. Same-axis unread urgent results and a physically occupied interface still impose finite capacity. [Prompt 53](../reports/prompt_53.md) added independent registrations and group stop. |
| C-03 | Resolved | `adapters/twai/IdfTwaiDriver.cpp:start` sets `fail_retry_cnt=-1`; arbitration loss no longer intentionally selects single-shot failure. `TwaiAdapter::promote` submits once at the application boundary. | `test/twai_adapter_test.cpp:arbitrationLossThenSuccessIsOneSubmission`, `noAckStaysActiveUntilRecoveryRetiresBothSlots`. Hardware retransmission is not an exactly-once delivery guarantee; no ACK can hold the shared interface indefinitely. See [prompt 55](../reports/prompt_55.md) for the TX lifetime and [prompt 74](../reports/prompt_74.md) for application recovery policy. |
| C-04 | Resolved | RX arriving between event polling and SDK submission yields `TwaiSubmit::DEFERRED` in `IdfTwaiDriver::submit`; `TwaiAdapter::promote` restores QUEUED. `FAILED_UNSENT` is separate from uncertain submission. | `twai_adapter_test.cpp:rxInterruptDuringPromotionDefersWithoutQuarantine`, `deferredWithdrawalNeverTouchesTheSdk`. An actual unsolicited same-route response still correctly quarantines; mere deferral does not. |
| C-05 | Partly resolved | Clean matched aborts no longer quarantine in `SdoClient::finish`; controller invalidation distinguishes possible work from untouched routes. `checkDrain`/`reopenAfterDrain` and `CanBusOwner::reopenSettledRoutes` provide a conditional exit and invalidate old reservations before reopening. | `can_bus_recovery_test.cpp:absentObjectAbortLeavesRouteOpen`, `controllerEventsQuarantineOnlyPossibleWork`, `markerSuccessThroughOwner`, `markerReopensOnlyAfterItsTxRetires`; `can_bus_health_test.cpp:abortFailureThenIndependentRead`. Real-fixture Q18 premises remain unestablished. [Prompt 55](../reports/prompt_55.md) added bounded resynchronization. Ordering, a guard delay and stable readback cannot exclude delayed duplicates. See DEC-3 below. |
| C-06 | Resolved | `CanBusOwner::TRACE_CAPACITY` is 24; `examples/common/DeviceEvidence.cpp:service` withdraws later fields while allowing a possibly transmitted request to settle. Diagnostic loss remains visible in the acquisition. | `test/device_evidence_test.cpp:traceOverflowLetsTheSentRequestSettle`, `traceOverflowWithdrawsTheUnstartedField`, `fullTurnFitsTheTrace`; `can_bus_health_test.cpp:fullTraceDoesNotDelayOrdinaryOrUrgentWork`. A full trace can lose diagnostics, but loss itself no longer cancels a sent service. |
| C-07 | Partly resolved | `FirmwareProbe::service` now polls driver events before application/owner service and promotes TX afterwards. This fixes the ordinary ordering, but completion occurring after `pollEvents` can still be observed by RX before its TX report. The owner truthfully holds the local retirement interlock. | `twai_adapter_test.cpp:sameTickReplyOvertakesTxDoneAndBlocksUrgentForOneTurn` deliberately reproduces the remaining window and proves immutable terminal evidence and next-turn admission. The residual window is an accepted bounded scheduling condition, not grounds to manufacture TX confirmation. The regression remains in [the TWAI suite](../../test/twai_adapter_test.cpp) after the [prompt 56 changes](../reports/prompt_56.md). |
| C-08 | Software scope resolved | The scheduler moved to `adapters/owner`. [Prompt 64](../reports/prompt_64.md) added a common axis API and moved the Lichuan session into the owner target. | [Prompt 65](../reports/prompt_65.md) delivered [installable bus components](../../packaging/bus/README.md). Application setup and the console remain examples. |
| C-09 | Resolved | `adapters/owner/CanBusTypes.h:TransportTxId` distinguishes SDO/NMT; `CanBusOwner::admitNmt`/`transmitNmt` and a separate `nmtExternal_` share the physical TX/retirement path. `FirmwareProbe::ownerTransport` composes adapter and application preflight through its own context. | `twai_adapter_test.cpp:explicitNmtUsesTheSameTransportRetirement`, `nmtQueuedBehindAnActiveFrameNeverClaimsTransmission`, `nmtIntentReturnsAtSdkSubmission`; owner guard tests in `can_bus_owner_test.cpp:checkedAbortTxReportsAndGuard`. This establishes SDO/NMT support, not a generic RPDO/SYNC transmitter; P51 owns SYNC. |
| C-10 | Software scope resolved | [Prompt 53](../reports/prompt_53.md) added independent axes, console attachments and per-axis stop results. [LichuanAxisSession](../../adapters/owner/LichuanAxisSession.h) owns the concrete operations. | `axis_session_test.cpp` exercises trigger, stop and multi-node pressure. Logical concurrency still shares one serialized bus. |
| C-11 | Resolved | `test/support/OwnerRig.h` supplies shared route/frame/budget helpers and `WireBase`; owner, recovery, health and stop suites use its shared pieces. Suite-specific behavior remains local. | Read the helper and its consumers, including `stop_action_test.cpp:Wire`. The old numeric duplication estimate is historical, not a present reason to consolidate unlike fakes or build a fixture framework. |
| C-12 | Resolved | `adapters/owner/CanBusTypes.h` separates value types, `CanBusOwner::peersResolved` centralizes the peer check, and `OwnerCounters.h:EnteredScope` restores reentrancy state through scope exit. Owner overlap checks remain private to that implementation. | `can_bus_owner_test.cpp:sharedPeerQuarantineRejectsNewSequenceAtomically`, `boundedCallbacks`, and recovery overlap/identity cases cover behavior preserved by the refactor. The historical list of similar helper names across unrelated files is not independently a defect. |
| C-13 | Resolved | `examples/common/FirmwareProbe.cpp:service` records CLOCK, APPLICATION or EVIDENCE; `EspProbeMain.cpp:ownerTask` emits the corresponding reason. It no longer labels every progression refusal a clock fault. | `test/firmware_probe_test.cpp:failureReportsTheRealReason` distinguishes valid-clock application/evidence failures and tests retirement/latching. Routine admission refusal remains distinct from progression failure. |
| C-14 | Resolved | `IdfTwaiDriver::onRx` clamps Classical DLC 9..15 to eight and preserves data versus RTR; invalid flags/identifiers still count as loss. Core `Frame` remains an eight-byte representation. | `test/twai_driver_test.cpp:classicalDlcAndFramingReachOwnerStorage` exercises all 16 DLC codes through the driver fake, including standard/extended data/RTR and rejected FD flags. Actual S2/S3 FIFO behavior for unusual DLC is not established by the fake; retain the SDK source conflict in `docs/adapters/twai_sdk.md`. |
| C-15 | Partly resolved | `examples/common/EspProbeMain.h:FIRMWARE_STACK_BYTES` was 12,288 bytes at this review and is 16,384 at `54eea933`. `examples/s2_bench/main/main.cpp` records `uxTaskGetStackHighWaterMark`. Raw trial 213 records `stack1=7024`; trial 413 records `stack0=6992 stack1=6992`. | These are retained S2 image/boot measurements, including a moving quick stop, not a bound for today's image, every action or S3. Existing strict compiler stack checks remain lower bounds. See [prompt 56](../reports/prompt_56.md) for S2 results and [prompt 66](../reports/prompt_66.md) for the limits of the combined-image tests. |
| C-16 | Resolved | `src/profiles/lichuan_c/Actions.cpp:stopPredecessorAllowed` admits the reviewed trigger words, `validateStop` handles scoped modes, and `AxisSession::requestStop` retains the trigger predecessor. A running position move no longer needs an undocumented rearm just to stop. | `axis_session_test.cpp:triggerPollThenStop`, `stop_action_test.cpp:capturedQuickStopsDuringMoves`, `velocityModeStopContract`; `Actions.cpp` marks derived predecessors as project decisions. Homing HALT uses the documented bit-4 falling edge; other mode/predecessor combinations are not universal stop guarantees. P57/P59/P66 and the existing homing qualification scope retain their device obligations. |
| C-17 | Resolved | `CanBusOwner::beginUrgentOperation` cancels only unsubmitted queued requests; `AxisSession::requestStop` waits for live service and can fall back to exact best-effort `000B` after lost evidence. Ordinary local cancellation is still correctly allowed to quarantine uncertain work. | `axis_session_test.cpp:triggerPollThenStop`, `lostPollWhileStopWaits`; `can_bus_recovery_test.cpp:beginUrgentOperationRetiresOnlyUnsentWork`. Do not revive the old instruction to cancel every poll before stopping. |
| C-18 | Resolved | `Actions.cpp:controlEvidence` no longer ages out an acknowledged predecessor; fresh observation blocks still obey `maximumAgeUs`. `AxisSession` separately owns currentness. | `stop_action_test.cpp:freshnessAndStepExhaustion` accepts an old acknowledged word with fresh reads and rejects reads one microsecond past their age; `axis_session_test.cpp:idleAtEnableStillStops`. No relaxed read freshness is needed. |
| C-19 | Resolved | `AxisSession::admitWork` withdraws current control evidence on download admission; `takeTerminal` restores only appropriate own current successful control writes, or the predecessor after proof that replacement never transmitted. Epoch changes and unresolved routes withdraw it. | `axis_session_test.cpp:withdrawnHistoryStaysWithdrawn`, `writeSettlingAfterStopDoesNotRestore`, `onlyFreshCurrentStateQualifies`. The pure `prepareStop` cannot observe outside I/O; direct callers still own truthful latest-command provenance. [Prompt 64](../reports/prompt_64.md) moved the session into the library. Copied values alone cannot prove global command history. |
| C-20 | Resolved | `TwaiAdapter::enqueue` calls `SdoClient::holdHandoff`; only actual `promote` submission calls `noteSubmitted`. An adapter-queued second-axis frame retains queue timeout with no possible transmission. | `twai_adapter_test.cpp:pendingFrameDoesNotQuarantineAHealthyAxis`, `responseClockStartsAtSdkSubmission`, `laterFrameProvedUnsentKeepsEarlierEffects`. A no-ACK frame can still physically stall every axis, but does not falsely quarantine an unsent one. P55 owns the stalled-frame lifetime; P53 cannot promise zero physical wait between axes on one transmitter. |

### Design decisions

| Decision | Current disposition |
| --- | --- |
| DEC-1 | Implemented as accepted read risk, not harmlessness. `src/profiles/lichuan_c/Reads.cpp:work` propagates `ACCEPTED_UNQUALIFIED`; `SdoClient::finish` keeps possible effects for uploads outside `REVIEWED_NON_CHANGING`. The current Q20 row includes later bounded action prerequisites, so the original list is not the complete present policy. Successful repetition never closes read-effect qualification. |
| DEC-2 | Implemented as one explicit best-effort `000B` submission whose ACK never qualifies the stop or earlier work. `AxisSession` carries only a proved-unsent stop through at most one explicit recovery; a possibly transmitted stop is never resubmitted automatically. Old wording “one transmission” must mean one application submission, because DEC-4 allows controller retransmission. |
| DEC-3 | Implemented conditionally, but the historical two-premise summary is insufficient by itself. `SdoClient.h:configure` and the class contract require exclusive server ownership and no delayed duplicate response from any completed initiation or segment exchange. `checkDrain` tracks only bounded retained pairs and the last completed pair; it cannot discover every older duplicate. The marker's own local TX must retire before reopening, old reservations are invalidated, and unexpected traffic can block further markers. `CanBusOwner::reacceptReuse` can explicitly restore eligibility under the [reuse policy](../canopen_services.md). A successful distinct-object value is not an independent proof of server ordering, duplicate lifetime or remote retirement. These prerequisites remain conditional under Q18. |
| DEC-4 | The selected SDK setting is present. “No automatic replay” refers to application operation submission, not zero CAN controller retries or exactly-once execution. [Prompt 55](../reports/prompt_55.md) bounds TX lifetime at the host. Late delivery remains possible until retirement. A timeout without node deletion/exact retirement does not prove that the frame can no longer leave. |
| DEC-5 | [Prompt 65](../reports/prompt_65.md) delivered the optional owner package. The stack remains outside the portable installed core. |
| DEC-6 | Axis-limit policy lies outside this owner review; no contrary owner behavior was found. It is not a reason to infer stop or SDO qualification. The independent axis/API disposition should govern its current arithmetic verification. |
| DEC-7 | Reference acquisition lies outside this owner review. No owner change requires replacing the remote-only EPOS4 record or treating its documentation as CL86-C evidence. |
| DEC-8 | Trigger predecessors and no-rearm stop composition are implemented. `Actions.cpp:publishStop` distinguishes documented `000F` predecessors from project-derived ones. The original EN86 p12 text lists position triggers and `15->11`, not an arbitrary-predecessor emergency-stop rule; EN86 p15 describes homing bit 4 rising/falling edges. Software admission is not universal device qualification. |

### Evidence refresh and smallest remaining corrections

The lead applied the prompt-55 and RTR wording corrections below in this review.
The numbered prompts describe the version 2 baseline. See the [driver progress](../prompts/driver/PROGRESS.md)
for present qualification scope.

MotorControl-RS HEAD was `19a1a4b`, with an empty short status. Read
`examples/probe_cli/ProbeApp.cpp:holdStop` and `serviceHeldStop`: adopted the
distinction between a never-sent held stop and a possibly sent operation, its
fixed deadline and one recovery. CAN intentionally converts a held stop to `000B`
after evidence loss; it does not copy the RS wire policy.

FieldCore-node HEAD was `c40ea834`, with an empty short status. Read
`src/devices/rs485_motor/Rs485MotorModule.cpp:applyRuntimeConfig` and `startMotor`:
the current motor module explicitly rejects nonzero configured retries and keeps
motion admission separate from stop preparation. Its sensor retry policy must
not be represented as already established motor replay behavior. No sibling was
modified.

Original retained EDS `[6040]` and `[605D]` were reopened: the former is WO U16,
the latter RW I16 with default 1. EN86 original PDF pages 12 and 15 were reopened
through text extraction for the limited transitions above; this review adds no
new vendor interpretation or rendered-table qualification. Raw S2 trial 213 and
413 `TRIAL_RES` lines were reopened for C-15. No hardware was run.

The follow-up review clarified three boundaries. A marker cannot identify an
older identical reply. A controller may retry a single application submission.
An unsent stop can time out behind another active frame. The SDK guide was also
corrected to describe normalization of RTR DLC 9–15 to eight without a payload
(`classicalDlcAndFramingReachOwnerStorage`).

Reviewed verification entry points were `.github/workflows/verify.yml`,
`scripts/verify.py`, explicit native test registration and the current test
sources. No new runtime, firmware, sanitizer, package, Doxygen or CI pass is
claimed by this review. `python scripts/check_promptset.py` and the report's
`git diff --check` passed. The original reviewer changed only this report.

## Device and sibling evidence

This was source inspection, not a hardware session or a fresh native test run.
Named tests below are inspected regression locations; their existence is not a
claim that this review executed them. The lead owns integrated verification and
Git synchronization. No sibling or reference artifact was edited.

The evidence columns use the 15 November baseline `efba718`. [The review summary](#changes-applied-and-larger-work-retained)
records the D-09 and X-11 corrections. The S-05 and X rows below also account for the later
[prompt 46 work](../reports/prompt_46.md) and [production contrast tests](../../test/multidrive_contract_test.cpp).
The [driver plan](../prompts/driver/PROGRESS.md) supersedes the version 2 prompt assignments.

### Original evidence reopened

EN86, ZH86 and OP86 mean the original PDFs in `docs/reference/vendor`, as in the
historical audit. Reopened EN86 pp3-4, 7-8, 10-13, 15-20; ZH86 pp12, 15-16, 19;
OP86 pp5, 7, 9; and the original EDS sections identified below. EN86 p4 was
rendered and viewed: the panel says VAC20-80 and VDC30-110. Rendering OP86 and
OP57 pp5-14 at 60 dpi produced equal pixel digests for all ten corresponding
pages, independently reproducing the duplication finding. MuPDF emitted
structure-tree warnings but produced the page rasters.

The retained N5 v3.3.0/FIR-v2213 PDF was reopened at pp38, 64-65, 84, 283,
297-298, 349, 360-361, 370 and 412. The official
[EPOS4 Firmware Specification](https://www.maxongroup.com/medias/sys_master/root/9579215585310/EPOS4-Firmware-Specification-En.pdf)
was fetched into memory on this review date: 310 pages, rel13740, SHA-256
`66fe32f15ab0bcbf9a008d0d0da8ffe395064c6716edcb3f3b28907f7160e64f`.
Pages 221, 232, 234, 236 and 256 were read. It remains remote-only; no PDF or
invented manifest artifact was added. This refresh confirms the scoped X-02,
X-03, X-04, X-06 and X-11 documentary claims, not device support.

### Device findings

Paths beginning `L/` below mean `src/profiles/lichuan_c/`; `P33`, etc. mean the
corresponding numbered prompt. Q numbers refer to `docs/device_conflicts.md`.

| ID | Verdict | Current evidence and disposition | Remaining action or gate |
| --- | --- | --- | --- |
| D-01 | Resolved | P33 Implement3 now requires observed mode1 and explicit enable before setup. `L/Position.cpp::checkState/checkMove` enforce that; `prepareMoveAbsolute` uses that check. EN86/ZH86 p12 and OP86 p9 confirm mode, enable, parameters, trigger order. | Keep the separate mode/enable qualification; no extra reorder is needed. |
| D-02 | Partial | P33/P35/P36 explicitly distinguish mode changes, mode6 enable and homing. `L/Homing.cpp::check` rejects anything but enabled stationary mode6; `L/Position.cpp::checkState` rejects wrong mode. EN86 pp12-15 do not specify an energized home-to-position transition. | Q11/Q21 remain; P36 owns explicit mode6 enable, P47 the home-then-move measurement; later P57 owns regular mode/release work. A conditional home engine is not a proven transition. |
| D-03 | Resolved contract; physical scope partial | P33 holds bit4 through motion and makes rearm visible; P36 holds `001F` until terminal/interrupt. `test/homing_test.cpp::methodsAndReference` checks no position-style rearm. `test/velocity_test.cpp::runStopFollowsTheAcknowledgedFinalWord` preserves non-documentary predecessors. EN86/ZH86 p15 explicitly assign falling bit4 to interrupt. | Q11/Q12/Q21 retain unmeasured predecessors and homing stop behavior. Do not relabel derived words as manual arrows. |
| D-04 | Resolved | P47 step2 now starts listen-only, names DEC-1 reads and leaves other objects Q20-gated. `examples/common/DeviceEvidence.cpp`, `L/Reads.cpp` and communication review grants retain explicit acquisition instead of blanket read permission; `test/communication_test.cpp::confirmedAndUnconfirmedReviewGrants` covers the boundary. | General read effects remain Q20; one accepted list/record does not qualify every EDS row. |
| D-05 | Resolved documentary separation | P38 explicitly labels the communication rows EDS-only, unknown restart/persistence and general CiA301 claims. EN86 pp15-16 list the narrow manual table; EDS `[1017]`, `[1200sub1/2]` supply names/defaults without the missing behavior. `Communication.h` retains UNKNOWN requirements. | Q17/Q18 still own service, timer and retirement evidence. Existing measured NMT observations in Q18 are specimen evidence, not a newly discovered manual guarantee. |
| D-06 | Resolved with wording caveat | P38 excludes software bitrate changes; `Communication.h::NODE_SETTING` describes `2203` as stored, not active node/DIP. `test/communication_test.cpp::exactWidthsAndStoredNodeValues` checks that distinction. EN86 pp9-10/18 and EDS `[2203]` provide no software bitrate object. | Q16 activation/precedence remains. Read the prompt's response-route sentence as evidence of the observed SDO endpoint, not proof that no other passive node evidence can exist. |
| D-07 | Resolved conflict recording | Q19, P39/P47 and `LICHUAN_OBJECT_FACTS.md` retain all three ranges. EN86 p4 panel visually confirms30-110VDC/20-80VAC; p3 spec is36-110/18-80; p7 wiring is24-50. | Nameplate/applicable manufacturer evidence controls each fixture. The unretained listing must not silently become an independently verified source. |
| D-08 | Resolved provenance correction | Q19/C18 and P41 retain the duplicated57C-body caveat. OP86/OP57 pp5-14 pixel equality reproduced; OP86 p7 assigns bits16-18 to user-defined DOs. This does not independently corroborate an86C CANopen-manual behavior. | Q06 and prompt21/47 DO qualification remain; no trial-write choice between conflicting addresses. |
| D-09 | Overstated contradiction; safety concern valid | OP86 p5 says shaft-locked at power-up, and p9 describes enable writes. Holding torque and operation-enabled are different facts, so these statements alone do not contradict. Q11 already records attended power-up holding torque on both bench specimens on2026-11-03. | Correct P39/P47/P48's `points the other way` wording; keep duplicated-body applicability and independent boot/restart observation. Do not generalize the two-specimen observation. |
| D-10 | Resolved | P39 names save parameters, restore factory settings and re-apply recorded configuration separately. `Persistence.h::PersistenceKind` and the separate preparation functions have no vendor restart API. EN86 p18/EDS `[2300]` support values 2/1, not a restart object. | Q15/Q18 distinguish power cycle and independently gated NMT effects. |
| D-11 | Resolved software contract; device evidence partial | `Persistence.h` retains UNKNOWN restart/rearm, and documents no generated zero write. `test/persistence_test.cpp::commandsAndKnowledge`, `lostReplyDoesNotBecomeSuccess`, `postCycleReapplicationIsNotSurvival` distinguish ACK/survival/reapplication. EN86/ZH86 p15 give non-exhaustive saved examples and no save rearm. | Q15 complete saved set, durability, restart and rearm remain; P48 counts/caps save actions. |
| D-12 | Resolved admission distinction | `L/Position.cpp::checkMove` rejects zero ramps; `L/Homing.cpp::rateRange/check` reject zero rates/ramps; finite velocity rejects zero. `test/homing_test.cpp::validation`, `test/velocity_test.cpp::preparationBoundaries` exercise these cases. Pure parameter conversion may still represent zero without authorizing motion. | EN86 pp11/13 ranges include zero but do not explain it; retain Q11 until measured. |
| D-13 | Resolved | P35/P36 assign their own setup writes; `L/Velocity.cpp::noteVelocityTransmission` retires motion parameter snapshots, as does `L/Position.cpp::noteMoveTransmission`; `L/Settings.cpp::retireMotionParameters` centralizes invalidation. | EN86 pp11/13 share6083/6084; keep cross-mode invalidation and do not route operation setup through mode1-only driver settings. |
| D-14 | Resolved contract; direction evidence partial | P34/P36/P47 now name2200. `L/Homing.cpp::check` compares `DriverObservation::directionRaw` against the admitted evidence; `test/homing_test.cpp::validation` rejects a mismatch. EDS `[2200]`/EN86 p18 establish the setting, not its CAN/homing effect. | Q04 direction/scale/reference invalidation remains scoped to actual evidence; no method direction inferred from the object's name. |
| D-15 | Resolved conditional implementation | `L/Homing.cpp::inputsReady/check` validates method-specific input configuration and state; `test/homing_test.cpp::validation/observationPolicy` covers admission and changed observations. P36 explicitly calls the1/2/3 method mapping host policy and refuses60FD as a substitute. EN86 p8 lists the function names; p17 gives no60FD map. | Q19/Q21 physical switch, polarity, already-active switch and limit-during-origin behavior remain unqualified. |
| D-16 | Resolved distinction | P33 correctly separates bit15 position completion, EN86-only bit12 acceptance, and EN86 bit10 zero speed. `L/Position.cpp::finishCycle` requires current evidence, not an old done bit. EN86/ZH86 p12 agree on bit15 while differing on other bits. | Q02/Q11 and250B/250C dependence/soft-limit behavior remain; mode3/6 bit15 is not fabricated. |
| D-17 | Resolved prerequisite correction | P47 step4 no longer makes release a prerequisite for every move; P42 keeps `motor-release` visibly gated. EN86 p12's6040=0 row is status correspondence, not a release procedure; p8 DI4 names no behavior. | Regular release remains a distinct later P57 assignment. A measured quick-stop release is not a universal release command. |
| D-19 | Resolved | P34 explicitly says2201 is a candidate requiring Q04, not proved pulses/turn; bounds remain native. `test/move_angle_test.cpp` exercises production conversion/admission and `position_parameters_test.cpp::nativeRangesAndQuantization` rejects unrepresentable targets. | EDS `[2201]` default0 and EN86 p11 subdivision do not establish scale. Physical angles/scale remain Q04. |
| D-20 | Resolved | P36 names the retained SRT source and5000ms violation. `test/homing_test.cpp::validation` rejects5000; `failuresAndCorrelation` rejects malformed two-byte work. EN86 p13 fixes U8 method and U32 speed/ramp. | The SRT example is a negative regression source, not a firmware procedure. |
| D-21 | Partial | P36 and `docs/homing.md` keep607C order/units/sign/reference effect qualified per evidence. `L/Homing.cpp::check` requires the exact offset scope; `test/homing_test.cpp::validation` checks out-of-range and explicitly qualified offsets. EN86 p13 includes607C; p15 omits it from the sequence. | Q14/Q21 offset and resulting reference require source/physical resolution before general home admission. |
| D-22 | Resolved | P45 and `docs/audit/PROMPT_45_SOURCES.md` separate SRT ramp scaling/63-or127/timeout defects from manual6061 mistranslation and generic quick-stop objects; the retained SRT source has not been altered. | Keep origins distinct. Prompt45's host regressions do not qualify vendor behaviors. |
| D-23 | Resolved investigation instruction | P47 step1 calls for reviewed reads2400:00/:0F and comparing:0C/:0D, not competing trial writes. ZH86 p19 and original EDS `[2400subC..F]` support0C..0F; EN86 p8/18 differ. | Q06 remains: register arithmetic is corroboration, not resolution; default comparisons cannot establish live firmware numbering alone. |
| D-24 | Resolved source separation; timing partial | P38 explicitly separates generic1ms heartbeat,100us inhibit and event units from vendor confirmation. `Communication.h` exposes a single measured heartbeat transition, not universal timing. Original `[1017]` has no unit. | Q17/Q18 timing measurement remains; the retained event-period observations already caution against blindly substituting stack defaults. |
| D-25 | Resolved policy | P38 makes1200 read-only in typed workflows; `Communication.h` exposes NETWORK reads, no SDO-route setter. Original `[1200sub1/2]` are RW but their flags do not justify a live route change. | P38/Q16 must establish route-write/recovery mechanics before any setter. No new setter is needed for this audit. |
| D-26 | Resolved inference labeling; fault scope partial | `L/Actions.cpp` now explicitly calls the FF05-to-LED-class link an inference; `docs/fault_reference_actions.md` keeps `incident.codeLink=UNRESOLVED` and the staleFF05 case. EN86 pp16/20 link only by description, not a coded reset table. | Q13 keeps other fault classes and stale-code identification unresolved despite scoped measured clears. |
| D-27 | Resolved uncertainty handling | `docs/fault_reference_actions.md` names missing arming zero and possible held1; `L/Actions.cpp::oneMayRemain`/terminal projection preserve `valueOneMayRemain`. EN86 p18/EDS `[2301]` define values without an edge/rearm promise. | Q13 future-trigger edge behavior stays unknown; no speculative arming write should be added. |
| D-28 | Resolved conflict recording | Q19 now distinguishes EN86 p7 wiring labels from p8 defaults and lists DI4-6 behavior as unqualified. Original pages confirm DI3/default0 and DO1/2/default0 despite illustrative diagram labels. | P62/69 and fixture work must qualify actual stop/release electrical functions; do not disable protection to satisfy tests. |
| D-29 | Resolved editorial notes | Q19 records negative/reverse limit wording, both manuals'603F RW versus EDS RO, and creep-time(rpm) wording. Reopened ZH86 pp16/19 and EN86 p13 confirm the notes. | No type/unit/value change is justified by these editorial differences. |

### Sibling sources at review

HEAD and dirty state were refreshed locally, with no sibling fetch or write.
All ten inspected repositories were clean at intake. MotorControl-RS had
advanced beyond prompt45's recorded revision, so its affected seams were read
again. FieldCore's ownership seam is unchanged since prompt45 at the same clean
revision; its concrete contracts and reference/runtime-config branches were
also spot-checked to evaluate the old section10 claims.

| Repository | HEAD | Relevant inspected behavior adopted or rejected |
| --- | --- | --- |
| MotorControl-RS | `19a1a4b48cb2665d0373b750d3d47730344f22fd` | `VelocityOperation.h`, `ESS_RS::prepareVelocity`, position admission, `Persistence.h`, discovery inventory and `scripts/bench_repeat.py`: adopt finite timing, explicit prerequisites, narrow inventory and bounded comparison; reject native RPM widths/defaults and RTU route rules as universal CAN contracts. |
| FieldCore-node | `c40ea8341edf8d665460b902cafefbe857a7f73f` | `MotorOperation`, `Rs485MotorModule::startMotor/applyRuntimeConfig` and reference publication: adopt identity/generation/owned terminal boundaries; reject claims of CAN, homing, velocity or persistence integration. |
| INA228 | `4de84f2564eb6382835ca9a72d8688377657dcb4` | README output-on-failure rule and `tools/run_i2c_hil.py` dry-run/version checks: adopt explicit verification/identity separation, not sensor retry or framing as motor policy. |
| MB85RC | `3ace168eb01d687ab60e9fe88cc72322e5cae260` | `MB85RC.h::readOnce/requestRead/requestWrite`: retained borrowed buffers and partial failed chunks differ deliberately from CAN's copied admitted work. |
| PCA9555 | `8b461b2afe9910b5b15fe32cc049d52e3b498970` | `readObservedState` publishes valid partial pairs; `tools/run_i2c_hil.py` branches before serial import for dry-run. Adopt the latter, not a universal output rule. |
| RV3032-C7 | `15d7a2782f7d6e136d29ff7339c1bee27bc5b8aa` | `RV3032::startWriteUserRamJob` copies input; `ConfigurationJobReport` separates failures. Reject sensor cleanup/restoration as motor stop policy. |
| ADS1115 | `e07622a99fe9f13c5d6a5a2497a8112a14185b9d` | `tools/run_i2c_hil.py::contract_verdict/evidence_verdict` separate protocol evidence from physical evidence; adopt that distinction. |
| BME280 | `2fed8fff5452bff43e4da50fbe309930e4a8f1ea` | `src/BME280.cpp::_markHardwareConfigDirty` and `mayHaveReachedDeviceAfterDiagnosticWrite` retain possible configuration effects; adopt that distinction, not sensor retry or startup writes. |
| MCP45HVX1 | `abfd749fbc641b9fe29e1eb2d6f6428ec4e9a4e2` | `tools/run_hil_mcp45hvx1.py::verdict` preserves `SKIPPED_UNSAFE` and uncertain restoration; adopt explicit non-pass classification, not automatic restoration. |
| SHT3x-main | `7d04cd1a94a01eb9c144fd95d4ec95cff3d22ec3` | `tools/run_sht3x_hil.py::main` requires exact version/commit for live mode; no I2C framing contract is imported. |

### MotorControl-RS findings

| ID | Verdict | Current evidence and disposition | Remaining action or gate |
| --- | --- | --- | --- |
| R-01 | Resolved | P35 now separates pure `Axis.h::VelocityRequest`, finite request/prerequisites and deadline argument. `L/Velocity.cpp::prepareVelocity/serviceVelocity` and `test/velocity_test.cpp::preparationBoundaries/timingAndRetainedFailure/exactPollCoverageIncludesTheWholeDuration` cover timing. Current RS `prepareVelocity` still anchors `stopDueUs=now+durationUs`, rejects zero and insufficient poll/deadline budgets. | Keep native sign/start-order evidence separate from common timing. |
| R-02 | Resolved | `scripts/bench_repeat.py::build_scenario` accepts1..20 write/verify move pairs, explicit bounds and one planned stop; no arbitrary scenario/save/restore loop. Current RS `bench_repeat.py::campaign` remains a fixed setup comparison with one cleanup. | CAN's intentionally narrower setup policies and no RS restoration sequence are documented; P44 plan/adversarial tests own this. |
| R-03 | Resolved | `bench_session.py::run_recorded` owns Console/session; `bench_scenarios.py::Scenario.run` owns cleanup; only `bench_probe.py` imports `_bench_evidence`. | No ownership rewrite is needed; preserve primary error when cleanup succeeds/fails. |
| R-04 | Resolved | Shared console exists in `examples/common/ProbeConsole.*`; native and platform source inventories consume it. P40 explicitly uses that location. | Keep package/firmware source registration checked when adding files; do not move it into the Arduino entry. |
| R-05 | Resolved | CONVENTIONS section3 and P39 name all five persistence functions, including `verifyPersistence`; current RS header confirms exact names. CAN retains separate save/factory restore and verification semantics. | No vendor reset API follows from the RS names. |
| R-06 | Resolved mapping defect | `docs/api_cli_mapping.md` dated RS additions table has separate adopt/reject rows for reads, auxiliary, qualifications, start-speed and interruption. `MOTORCONTROL_RS_AUDIT.md` has the dated delta; P35/P36/P42 own the mapped implementations/gates. | The old audit is historical, not a current HEAD assertion. This review records the new HEAD separately. |
| R-07 | Resolved | `include/MotorControlCAN/Discovery.h::discoveryProfileCount` and current discovery/scan tests distinguish static inventory, one probe and example scanning; P37 bounds scans to configured slots. Current RS `Discovery.h` contains `ProbeOutcome/ProbeConfidence`, not a core scanner. | Preserve Q01/Q20 response/model/effect distinction and explicit slot bounds. |
| R-08 | Resolved | `L/Position.cpp::checkMove` rejects zero effective displacement; `validateMoveAdmission` checks the prepared target; `test/move_angle_test.cpp` checks ZERO_DISPLACEMENT. Current RS common arithmetic versus operation rejection still differ as described. | An application already-at-target message is not physical standstill. |
| R-09 | Resolved instruction; retained regression discipline | P33/P45 require explicit comparison fields; `test/position_parameters_test.cpp::commonIntentVectorsAndOriginParity` pins intent. Current RS/CAN types still differ in relative/unit/error-budget defaults. | Future vectors must explicitly set all semantically relevant fields; do not normalize public defaults merely for test equality. |
| R-10 | Resolved | `bench_motion.py`/`bench_session.py` default to quick; `bench_scenarios.py` owns `--list`, session arguments own `--plan-only`; no CAN COM/address default was copied. `test/bench_campaign_plans_test.py` and adversarial companion cover offline plans. | Offline plans and parser checks are not live evidence. |
| R-11 | Resolved | P41 step5 and shared console name `debug off/raw/decoded` and `load`; trace describes behavior, not a fabricated route. | None beyond normal inventory/dispatch consistency. |
| R-12 | Resolved | P40 reject list includes `help advanced`, `profile ess_rs enable`, `stop direct`; `motor ...` is explicitly never-implemented grammar. `test/probe_console_test.cpp` is the parser regression seam. | Do not introduce compatibility aliases without a contract change. |
| R-13 | Resolved | P35 explicitly warns that the RS comment's admission means preparation time; current RS `prepareVelocity` assigns the timer from its `now` argument. | CAN must keep setup/queue time inside the supplied duration; see R-01. |
| R-14 | Resolved adopt/reject record; scope remains deliberate | API/CLI mapping now records held-stop recovery, upward-only escalation, settle-on-cancel and the RS comparisons. `docs/stop_actions.md` keeps CAN's `000B` reissue difference. P33/P35/P36 separately name reference, duration and method-input comparisons. | RS stop application now lives under `examples/probe_cli/ProbeApp.cpp`, so old `examples/common` line references are historical. No serial recovery mechanism transfers into CAN without its own retirement evidence. |

### Sibling and FieldCore findings

| ID | Verdict | Current evidence and disposition | Remaining action or gate |
| --- | --- | --- | --- |
| S-01 | Resolved | P34 names RS output-on-failure authority and says I2C libraries differ. Current INA228 README, MB85RC `readOnce` and PCA9555 `readObservedState` independently confirm that difference. | Keep atomic CAN preparation as its own contract. |
| S-02 | Resolved | P35 no longer uses RV3032 cleanup as a stop model; P36 limits the analogy to separate first-operation/stop failures in `ConfigurationJobReport`. | No sensor safe-state or EEPROM restoration writes may become implicit motor cleanup. |
| S-03 | Resolved | P36 now states FieldCore has no homing and names reference generation only. `MotorOperation` is None/Move/ReadState/UrgentStop; `Rs485MotorModule`'s readiness renewal is opt-in and no source/include assignment enables it. | Do not cite the contradictory old prose as homing implementation. |
| S-04 | Resolved | P33 explicitly rejects MB85RC's borrowed-buffer lifetime; current `requestRead/requestWrite` require retained caller storage while `RV3032::startWriteUserRamJob` copies bytes. CAN position contexts copy admitted data. | Use retained-context/borrowed-reply tests for CAN, not sensor API imitation. |
| S-05 | Software scope complete | [Prompt 46](../reports/prompt_46.md) delivered an independent consumer and a [FieldCore handoff](../fieldcore_handoff.md) comparing the RS485 motor module and task lanes. | The handoff describes prospective integration. It establishes no deployed FieldCore CAN owner. |
| S-06 | Resolved | P39 states there is no FieldCore drive persistence precedent; `applyRuntimeConfig` rejects motor address/baud changes and retries. | Only the ownership boundary transfers, not a save/restore procedure. |
| S-07 | Resolved attribution | P43 now attributes ADS1115 verdict split, PCA9555 dry-run guard and INA228/SHT3x version flags separately; original tools confirm those seams. P47/P48 keep evidence/non-pass limits. | CAN uses its RS-derived Console protocol; no I2C runner is an authority for motor framing or replay. |
| S-08 | Resolved instruction | P37 now distinguishes MB85RC AUTO/fixed identity and FieldCore bounded RS discovery from an I2C ACK scan. CAN `test/discovery_scan_test.cpp` exercises explicit configured slots. | ACK/responding address is not a CAN profile/model identity; arbitrary-node scanning remains absent. |
| S-09 | Resolved | P35/P36 omit irrelevant MB85RC/INA228 analogies; P38 keeps only desired-versus-verified hardware state and binding invalidation. | Do not expand this into a broad sensor lifecycle audit. |
| S-10 | Resolved | P40 owns diagnostics/classification review; P41/P42 explicitly reuse it for new routes. | Refresh a changed seam, not every historical sibling audit. |
| S-11 | Resolved | P34/P35 explicitly say FieldCore has no angle/velocity operation; `Rs485MotorModule::startMotor` selects STEPS/NATIVE and `MotorOperation` has neither operation. | Compare identity/admission only. |
| S-12 | Resolved | `ECOSYSTEM_CONVENTIONS.md` and `CONVENTIONS_REAUDIT.md` have historical/superseded headers; ownership anchor is54-56. AGENTS/COMMON now use scoped current-source auditing. | Preserve historical revision provenance; do not rewrite old snapshots as current evidence. |

### Drive-contrast findings

| ID | Verdict | Current evidence and disposition | Remaining action or gate |
| --- | --- | --- | --- |
| X-01 | Resolved in prompt 46 | Production `Capabilities.h`, `Native.h` and `ActionOperation.h` supply the shared capability, ramp and execution contracts. The remaining synthetic work lives in `ProofProfile`. | The production and proof headers can coexist. No additional device profile follows from this test. |
| X-02 | Resolved provenance | `docs/reference/drive_contrasts.md` and P46 now mark EPOS4 remote-only and require a fresh hash. Today's in-memory fetch matched the recorded rel13740 hash and310pages. | Repeat source refresh when P46 executes; no manifest hash for a nonexistent local artifact. |
| X-03 | Resolved in prompt 46 | `rampDimensionsAndCapabilityGuards` calls `convertAcceleration` for EPOS4 and N5. It distinguishes acceleration from Lichuan ramp time. | The N5 p65 and EP p236 fixtures check dimensions only. |
| X-04 | Resolved in prompt 46 | `independentScalesAndWideIntent` tests the I16 narrowing refusal for N5 `6042h`, distinct from I32 `60FF` (N5 pp349, 412 and EP p256). | Wide intent establishes no usable drive speed. |
| X-05 | Resolved | P34 removed the unsupported N5/EP float claim; `test/move_angle_test.cpp` and `position_parameters_test.cpp::representationAndApproximation` reject BINARY32 at the I32 finite-move boundary. | Proprietary float representation remains its own P46 contrast. |
| X-06 | Resolved documentary correction | P36 and the contrast ledger now include the profile-local homing row. Reopened EP p232 lists17/18 and omits24/29; N5 p84 confirms negative block-method convention/current-position35. | EP rejection is explicitly an inference from its list; no common numeric method enum or installed EP profile. |
| X-07 | Contrast covered | The tests distinguish U16 Lichuan `2300` from N5 U32 NanoJ Control (N5 p283) and check PDO map limits. The ledger records the EPOS4 `1010/1011` contrast. | These are contract fixtures. No second persistence implementation was qualified. |
| X-08 | Corrected | The N5 `3202` examples 0x08/0x40 describe a bitfield. `motorKindsAndOptionalGeometry` keeps configuration separate from profile identity. | Preserve the N5 pp297–298 constraints on bit 0 changes while enabled and bit 3 current reduction in open loop. |
| X-09 | Contrast covered | `vescExtendedData`, `odriveRemoteRequest` and `moteusFdRequirement` separate extended data, RTR and CAN FD cases. | Rejection by a Classical CAN frame type provides no FD support. |
| X-10 | Resolved in prompt 46 | `independentScalesAndWideIntent` asserts 1,536 feedback counts for abstract C1b. `motorKindsAndOptionalGeometry` uses production position preparation for the N5 and abstract servo cases. | N5 p64's 3,600 per turn example assumes 1:1 gearing. |
| X-11 | Corrected | [C1b](../reference/drive_contrasts.md) now cites N5 pp62–65, 360–361 and 370 for distinct command and feedback representations. EP pp221 and 234 both use increments. | The scale vector is illustrative. |
| X-12 | Resolved terminology | Ledger C11 and P46 explicitly distinguish electrical braking from holding brakes and label the capability combinations abstract. | Capability/calibration production proof remains part of X-01/P46, not proof of any particular brake hardware. |

### Remaining scope

The historical prompt assignments above do not establish hardware qualification.
Use [P3, P4 and P6](../prompts/driver/PROGRESS.md) for configuration,
synchronization, homing and I/O. The [December drive review](2026-12-18_cl86_drive.md)
and [communication review](2026-12-18_cl86_canopen.md) separate the two CL86-C
specimens from family-wide claims.

## Changes applied and larger work retained

- **A-16:** added `Discovery.h` to the public umbrella. `core_test.cpp` now includes
  only that library umbrella and exercises inventory, capabilities and unchanged
  output on refusal. The negative compile without the include fails, demonstrating
  that another direct include cannot mask this omission.
- **D-09:** the original OP86 PDF p5 note 4 describes power-up lock; p9's 6/7/15
  procedure describes enabling. These do not by themselves contradict one another.
  The lead viewed both rendered pages independently. Updated 39/47/48 and the bench
  source row; family-wide applicability and the observed two-specimen scope stay
  separate. No controlword, state mask or capability flag changed.
- **X-11:** C1b now cites the N5 command/encoder sources, not EPOS4 increments-only
  tables, for distinct representations. Its numeric vector remains illustrative.
- **C-14:** the SDK guide now accurately says RTR DLC 9..15 is normalized to eight
  too, with no payload; actual unusual-DLC hardware behavior remains unmeasured.
- **X-01/X-03/X-04/X-10:** tightened prompt 46 so a prototype-only label cannot
  close its required production cases. It already owns the needed small production
  seams, width/ramp/feedback cases and coverage checker. No second generic engine,
  placeholder profile or duplicate fixture family is requested.
- **A-17** was assigned here and closed by [prompt 49](../reports/prompt_49.md).
  The public descriptors no longer carry `ownerPrompt`. The ledger retains ownership.
- **C-05/DEC-3 and C-20/DEC-4:** extended prompt 55's existing work with actual
  `CanBusOwner::admitDrainMarker` ownership, duplicate/server/bridge premises,
  marker-value validation before reuse, finite no-listener probing, presence versus
  session readiness and no historical-result rewrite. Corrected its stale claim
  that FieldCore motors already retry. Application-accepted premises remain labeled
  assumptions. [Prompt 55](../reports/prompt_55.md) subsequently added conditional
  communication recovery. [Prompt 74](../reports/prompt_74.md) covers the example
  policy. Neither establishes the Q18 route-reuse assumptions on hardware.

The original DEC summaries are historical. In particular, “one transmission”
means one application submission under the selected hardware-retry mode;
neither FIFO ordering nor a marker value proves absence of every delayed duplicate.
See [the recovery report](../reports/prompt_55.md) for the later implementation limits.
No vendor source bytes, EDS, generated device constants or firmware qualification
flags were changed. No hardware was opened, flashed or exercised.

## Review and verification

Three bounded parallel reviewers used `gpt-6-astra` high for owner/correlation
and device/source evidence, and `gpt-6.1-sol` high for core/API findings. The lead
checked integrated diffs, dependency/documentation findings, the core regression,
original rendered D-09 pages and the proposed recovery contract. A second owner
review challenged prompt 55's correction. Workers made no Git mutations.

Source refresh and per-finding locations are in the linked tables. RS advanced
since prompt 45 to clean `19a1a4b48cb2665d0373b750d3d47730344f22fd`; FieldCore
remained clean at `c40ea8341edf8d665460b902cafefbe857a7f73f`. The retained manuals
and EDS were reopened; remote-only EPOS4 rel13740 was fetched into memory and
matched its recorded SHA-256. No downloaded program was executed.

At the final sibling refresh RS had advanced again to clean
`2f41e27f2378c644b1358ed9a6af63c35f817058`. The two intervening commits changed
only standalone audit/report Markdown; the inspected implementation, caller and
runner seams were unchanged. FieldCore remained at the revision above.

| Check | Result |
| --- | --- |
| Finding accounting | All 125 source IDs occur exactly once across these four disposition files; no missing or extra ID |
| Focused native review | 18/18 CTests passed; removing the new umbrella include from a temporary negative compile fails as expected |
| `python scripts/verify.py --mode full --compiler gcc --build-dir .build/auditor-review-full` | Passed: build, registration, 142/142 CTests, generated freshness, package consumers and strict Doxygen |
| Package boundaries | Exported source, independent headers, C++11/C++17/no-RTTI, relocated install, isolated native applications, missing-dependency refusal and IDF CMake boundary passed |
| `python scripts/check_promptset.py --check-git-ref INDEX` | Passed: 72 prompts, 35 requirements, 140 original artifact hashes, 99 indexes/202 entries and 24 ledger conflicts |
| `git diff --check` and staged equivalent | Passed |
| Physical/firmware qualification | Not run; this change adds no device-facing operation or source constant |

The original run recorded its full logs under
`.build/auditor-review-full/20261115T085631798095Z-47904-0w16r0o9/`
and the focused build in `.build/auditor-review-core/`. Those results
apply to the reviewed tree, including the umbrella include and regression.
